// SPDX-License-Identifier: MIT
// py_timeout.h: entry into Python for py.c, with a time limit for the code.
//
// A watchdog thread raises CodeTimeout in the thread whose code is past its limit.
// It arrives between two Python instructions, so not during one long call in C.
// The GIL guards everything here except the three atomics.
//
// zedit has its own version in zedit/py.h.

#ifndef PY_TIMEOUT_H
#define PY_TIMEOUT_H

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <stdatomic.h>
#include <stdint.h>
#include <time.h>

/* One entry into Python, on the C stack. A thread can have several: an outlet can lead to another message. */
typedef struct py_scope {
    PyGILState_STATE gstate;
    unsigned long thread;
    void* owner;           // the t_py whose code runs
    int64_t deadline;      // ms; 0: no limit
    int expired;           // CodeTimeout has been raised
    struct py_scope* next; // entered before, by any thread
} py_scope;

static py_scope* py_scopes = NULL;
static PyObject* py_timeout_exc = NULL;

static PyThread_type_lock py_watch_wake = NULL; // held, except to wake the watchdog
static PyThread_type_lock py_watch_done = NULL; // held while the watchdog runs
static int py_watching = 0;
static atomic_int py_watch_signaled = 0;
static atomic_int py_watch_quit = 0;
static _Atomic int64_t py_watch_next = 0; // when to look at the scopes; 0: never

static int64_t py_now_ms(void)
{
    struct timespec t;
#if defined(_WIN32)
    timespec_get(&t, TIME_UTC);
#else
    clock_gettime(CLOCK_MONOTONIC, &t);
#endif
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void py_watch_signal(void)
{
    if (!atomic_exchange(&py_watch_signaled, 1)) {
        PyThread_release_lock(py_watch_wake);
    }
}

/* Raise CodeTimeout where it is due, and set py_watch_next. Needs the GIL. */
static void py_watch_scan(void)
{
    int64_t now = py_now_ms();
    int64_t next = 0;
    for (py_scope* s = py_scopes; s; s = s->next) {
        if (!s->deadline || s->expired) {
            continue;
        }
        if (s->deadline <= now) {
            s->expired = 1;
            PyThreadState_SetAsyncExc(s->thread, py_timeout_exc ? py_timeout_exc : PyExc_TimeoutError);
        } else if (next == 0 || s->deadline < next) {
            next = s->deadline;
        }
    }
    atomic_store(&py_watch_next, next);
}

static void py_watch(void* unused)
{
    (void)unused;
    while (!atomic_load(&py_watch_quit)) {
        int64_t next = atomic_load(&py_watch_next);
        int64_t wait = next ? next - py_now_ms() : 3600000;
        if (wait <= 0) {
            PyGILState_STATE gstate = PyGILState_Ensure();
            py_watch_scan();
            PyGILState_Release(gstate);
            continue;
        }
        if (wait > 3600000) {
            wait = 3600000;
        }
        if (PyThread_acquire_lock_timed(py_watch_wake, (PY_TIMEOUT_T)wait * 1000, 0) == PY_LOCK_ACQUIRED) {
            atomic_store(&py_watch_signaled, 0);
        }
    }
    PyThread_release_lock(py_watch_done);
}

/* Start the watchdog on first use. Returns 0 if it runs. */
static int py_watch_start(void)
{
    if (py_watching) {
        return 0;
    }
    if (!py_watch_wake) {
        py_watch_wake = PyThread_allocate_lock();
        py_watch_done = PyThread_allocate_lock();
        if (!py_watch_wake || !py_watch_done) {
            return -1;
        }
        PyThread_acquire_lock(py_watch_wake, WAIT_LOCK);
    }
    if (!py_timeout_exc) {
        PyObject* ns = PyDict_New();
        PyObject* res = NULL;
        if (ns && PyDict_SetItemString(ns, "__builtins__", PyEval_GetBuiltins()) == 0) {
            res = PyRun_String(
                "class CodeTimeout(BaseException):  # not caught by `except Exception`\n"
                "    __module__ = 'py'\n"
                "    def __init__(self, text='stopped by @max_execution_time'):\n"
                "        super().__init__(text)\n",
                Py_file_input, ns, ns);
        }
        if (res) {
            py_timeout_exc = PyDict_GetItemString(ns, "CodeTimeout");
            Py_XINCREF(py_timeout_exc);
        }
        PyErr_Clear(); // without the class, TimeoutError is raised
        Py_XDECREF(res);
        Py_XDECREF(ns);
    }
    atomic_store(&py_watch_quit, 0);
    PyThread_acquire_lock(py_watch_done, WAIT_LOCK);
    if (PyThread_start_new_thread(py_watch, NULL) == PYTHREAD_INVALID_THREAD_ID) {
        PyThread_release_lock(py_watch_done);
        return -1;
    }
    py_watching = 1;
    return 0;
}

/* Stop the watchdog and wait for it. Needs the GIL. Call before Py_FinalizeEx. */
static void py_watch_stop(void)
{
    if (py_watching) {
        atomic_store(&py_watch_quit, 1);
        py_watch_signal();
        Py_BEGIN_ALLOW_THREADS // it may be waiting for the GIL
        PyThread_acquire_lock(py_watch_done, WAIT_LOCK);
        Py_END_ALLOW_THREADS
        PyThread_release_lock(py_watch_done);
        py_watching = 0;
        atomic_store(&py_watch_next, 0);
    }
    Py_CLEAR(py_timeout_exc);
}

static void py_watch_until(int64_t deadline)
{
    int64_t next = atomic_load(&py_watch_next);
    if (next == 0 || deadline < next) {
        atomic_store(&py_watch_next, deadline);
        py_watch_signal();
    }
}

/**
 * @brief Take the GIL to run code of `owner` for at most `ms` (0: no limit)
 *
 * @return 0, or -1 if the watchdog could not start: the code then has no limit
 */
static int py_scope_begin(py_scope* s, void* owner, long ms)
{
    int err = 0;
    s->gstate = PyGILState_Ensure();
    s->thread = PyThread_get_thread_ident();
    s->owner = owner;
    s->deadline = 0;
    s->expired = 0;
    if (ms > 0) {
        err = py_watch_start();
        s->deadline = err ? 0 : py_now_ms() + ms;
    }
    s->next = py_scopes;
    py_scopes = s;
    if (s->deadline) {
        py_watch_until(s->deadline);
    }
    return err;
}

/* Release the GIL. Every py_scope_begin() needs one, on the same thread. */
static void py_scope_end(py_scope* s)
{
    int expired = s->expired;
    py_scope** link = &py_scopes;
    while (*link != s) {
        link = &(*link)->next;
    }
    *link = s->next;
    for (py_scope* r = py_scopes; r; r = r->next) {
        if (r->thread == s->thread && r->expired) {
            // raised in this inner scope instead: raise it again in the outer one
            r->expired = 0;
            expired = 1;
            py_watch_until(r->deadline);
        }
    }
    if (expired) { // it may not have arrived: keep it from the thread's next scope
        PyThreadState_SetAsyncExc(s->thread, NULL);
    }
    PyGILState_Release(s->gstate);
}

/* The owner of this thread's innermost scope, or NULL. Needs the GIL. */
static void* py_scope_owner(void)
{
    unsigned long thread = PyThread_get_thread_ident();
    for (py_scope* s = py_scopes; s; s = s->next) {
        if (s->thread == thread) {
            return s->owner;
        }
    }
    return NULL;
}

#endif // PY_TIMEOUT_H
