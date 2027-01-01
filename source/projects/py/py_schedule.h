// SPDX-License-Identifier: MIT
// py_schedule.h: the C side of api.schedule(), api.Clock and api.TimeObject, for py.c.
//
// api.schedule(): Python fills a queue, and a C clock sends each message at its
// time, on the scheduler thread with Overdrive on. No Python runs then.
//
// api.Clock: the callback runs on the main thread. A tick on the scheduler thread
// sets a qelem, so that thread never waits for the GIL, which would delay the queue.
//
// api.TimeObject: a py_clock with Max time objects in place of the clock. They need an
// owner whose class has their attributes: the hidden object py_timer.
//
// Lock order: GIL, then py_sched_mutex. The mutex is never held during output.

#ifndef PY_SCHEDULE_H
#define PY_SCHEDULE_H

#include "ext_time.h"

#include <stdbool.h>
#include <stdint.h>

static t_systhread_mutex py_sched_mutex = NULL;

/*--------------------------------------------------------------------------*/
/* Scheduled output */

typedef struct py_event {
    double at;             // scheduler time in ms
    uint64_t serial;
    void* outlet;
    t_symbol* message;
    short ac;
    t_atom* av;
    struct py_event* next;
} py_event;

static py_event* py_events = NULL; // by time, then by order of schedule()
static uint64_t py_event_serial = 0;
static void* py_event_clock = NULL;

static void py_event_free(py_event* e)
{
    sysmem_freeptr(e->av);
    sysmem_freeptr(e);
}

/* Set the clock for the first event. Needs the mutex. */
static void py_events_arm(void)
{
    if (py_events) {
        double now;
        clock_getftime(&now);
        clock_fdelay(py_event_clock, py_events->at > now ? py_events->at - now : 0.0);
    } else if (py_event_clock) {
        clock_unset(py_event_clock);
    }
}

static void py_event_send(const py_event* e)
{
    long type = e->ac == 1 ? atom_gettype(e->av) : A_NOTHING;
    bool number = type == A_LONG || type == A_FLOAT;

    if (e->message == gensym("bang") && e->ac == 0) {
        outlet_bang(e->outlet);
    } else if (e->message == gensym("int") && number) {
        outlet_int(e->outlet, atom_getlong(e->av));
    } else if (e->message == gensym("float") && number) {
        outlet_float(e->outlet, atom_getfloat(e->av));
    } else if (e->message == gensym("list")) {
        outlet_list(e->outlet, NULL, e->ac, e->av);
    } else {
        outlet_anything(e->outlet, e->message, e->ac, e->av);
    }
}

/* Clock function: send what is due. Output can lead to schedule(): events added
 * meanwhile wait for the next tick, so an event that repeats itself cannot loop here. */
static void py_events_tick(void* unused)
{
    systhread_mutex_lock(py_sched_mutex);
    uint64_t last = py_event_serial;
    double now;
    clock_getftime(&now);
    // the clock can round to just before the event
    while (py_events && py_events->at <= now + 0.001 && py_events->serial <= last) {
        py_event* e = py_events;
        py_events = e->next;
        systhread_mutex_unlock(py_sched_mutex);
        py_event_send(e);
        py_event_free(e);
        systhread_mutex_lock(py_sched_mutex);
    }
    py_events_arm();
    systhread_mutex_unlock(py_sched_mutex);
}

/* Queue a copy of the message. Returns -1 without memory. */
int py_schedule(double at, void* outlet, t_symbol* message, long ac, t_atom* av)
{
    py_event* e = (py_event*)sysmem_newptrclear(sizeof(py_event));
    t_atom* copy = (t_atom*)sysmem_newptr((long)sizeof(t_atom) * (ac + 1));
    if (!e || !copy) {
        sysmem_freeptr(e);
        sysmem_freeptr(copy);
        return -1;
    }
    for (long i = 0; i < ac; i++) {
        copy[i] = av[i];
    }
    e->at = at;
    e->outlet = outlet;
    e->message = message;
    e->ac = (short)ac;
    e->av = copy;

    systhread_mutex_lock(py_sched_mutex);
    if (!py_event_clock) {
        py_event_clock = clock_new(NULL, (method)py_events_tick);
    }
    e->serial = ++py_event_serial;
    py_event** p = &py_events;
    while (*p && (*p)->at <= at) {
        p = &(*p)->next;
    }
    e->next = *p;
    *p = e;
    if (py_events == e) {
        py_events_arm();
    }
    systhread_mutex_unlock(py_sched_mutex);
    return 0;
}

/* Drop the events of an outlet. Returns how many. */
long py_unschedule(void* outlet)
{
    long n = 0;
    systhread_mutex_lock(py_sched_mutex);
    for (py_event** p = &py_events; *p;) {
        py_event* e = *p;
        if (e->outlet == outlet) {
            *p = e->next;
            py_event_free(e);
            n++;
        } else {
            p = &e->next;
        }
    }
    if (n) {
        py_events_arm();
    }
    systhread_mutex_unlock(py_sched_mutex);
    return n;
}

/*--------------------------------------------------------------------------*/
/* Clocks. The GIL guards the lists. */

/* Owns the time objects of an api.TimeObject. */
typedef struct py_timer {
    t_object ob;
    struct py_clock* c;
    t_timeobject* time;    // these two are NULL when closed
    t_timeobject* quantize;
} py_timer;

static t_class* py_timer_class = NULL;

typedef struct py_clock {
    PyObject* obj;         // the api.Clock or api.TimeObject, borrowed; NULL: closed
    t_py* owner;
    void* clock;           // NULL in a TimeObject
    struct py_timer* timer; // NULL in a Clock
    void* qelem;           // the mutex guards it, for the tick
    uint64_t serial;       // counts the clocks made
    struct py_clock* next;
} py_clock;

#define PY_RETIRED_CLOCKS 64

static py_clock* py_clocks = NULL;
static py_clock* py_retired = NULL; // oldest first: a tick in flight may still read them
static long py_retired_count = 0;
static uint64_t py_clock_serial = 0;

/* Main thread: run the callback. */
static void py_clock_run(py_clock* c)
{
    PyGILState_STATE gstate = PyGILState_Ensure();
    PyObject* obj = c->obj;
    if (obj) {
        t_py* x = c->owner;
        py_scope scope;
        Py_INCREF(obj);
        py_begin(x, &scope);
        PyObject* callback = PyObject_GetAttrString(obj, "callback");
        PyObject* result = callback ? PyObject_CallNoArgs(callback) : NULL;
        if (!result) {
            if (c->obj) { // else the callback deleted x
                py_handle_error(x, c->timer ? "TimeObject callback failed" : "Clock callback failed");
            }
            PyErr_Clear();
        }
        Py_XDECREF(result);
        Py_XDECREF(callback);
        py_end(&scope);
        Py_DECREF(obj);
    }
    PyGILState_Release(gstate);
}

static void py_clock_defer(py_clock* c)
{
    systhread_mutex_lock(py_sched_mutex); // the main thread may be closing it
    if (c->qelem) {
        qelem_set(c->qelem);
    }
    systhread_mutex_unlock(py_sched_mutex);
}

static void py_clock_tick(py_clock* c)
{
    if (systhread_ismainthread()) {
        py_clock_run(c);
    } else {
        py_clock_defer(c);
    }
}

/* Never runs the callback here: it could free the time object that Max is executing. */
static void py_timer_tick(py_timer* t)
{
    py_clock_defer(t->c);
}

static void py_clock_close(py_clock* c)
{
    if (!c->obj) {
        return;
    }
    c->obj = NULL;
    systhread_mutex_lock(py_sched_mutex);
    void* qelem = c->qelem;
    c->qelem = NULL;
    systhread_mutex_unlock(py_sched_mutex);
    if (c->timer) {
        time_stop(c->timer->time);
        object_free(c->timer->time);
        object_free(c->timer->quantize);
        c->timer->time = c->timer->quantize = NULL;
    } else {
        clock_unset(c->clock);
        object_free(c->clock);
        c->clock = NULL;
    }
    qelem_free(qelem);
}

static void py_clock_add(py_clock* c, t_py* x, PyObject* obj)
{
    c->obj = obj;
    c->owner = x;
    c->serial = ++py_clock_serial;
    c->qelem = qelem_new(c, (method)py_clock_run);
    c->next = py_clocks;
    py_clocks = c;
}

struct py_clock* py_clock_new(t_py* x, PyObject* obj)
{
    py_clock* c = (py_clock*)sysmem_newptrclear(sizeof(py_clock));
    if (c) {
        c->clock = clock_new(c, (method)py_clock_tick);
        py_clock_add(c, x, obj);
    }
    return c;
}

/* A py_clock for an api.TimeObject. transport: NULL for the global one. */
struct py_clock* py_timer_new(t_py* x, PyObject* obj, t_symbol* transport)
{
    py_clock* c = (py_clock*)sysmem_newptrclear(sizeof(py_clock));
    py_timer* t = c ? (py_timer*)object_alloc(py_timer_class) : NULL;
    if (t) {
        t->c = c;
        t->time = (t_timeobject*)time_new(&t->ob, gensym("delaytime"), (method)py_timer_tick, TIME_FLAGS_USECLOCK);
        t->quantize = (t_timeobject*)time_new(&t->ob, gensym("quantize"), NULL, TIME_FLAGS_TICKSONLY);
    }
    if (!t || !t->time || !t->quantize) {
        if (t) {
            object_free(t->time);
            object_free(t->quantize);
            object_free(t);
        }
        sysmem_freeptr(c);
        return NULL;
    }
    if (transport) {
        object_attr_setsym(t, gensym("transport"), transport);
    }
    c->timer = t;
    py_clock_add(c, x, obj);
    return c;
}

/* The time object, or its quantization interval. NULL: closed. */
t_timeobject* py_timer_time(struct py_clock* c)
{
    return c->timer->time;
}

t_timeobject* py_timer_quantize(struct py_clock* c)
{
    return c->timer->quantize;
}

/* For the destructors of api.Clock and api.TimeObject. */
void py_clock_free(struct py_clock* c)
{
    py_clock_close(c);
    py_clock** p = &py_clocks;
    while (*p != c) {
        p = &(*p)->next;
    }
    *p = c->next;
    c->next = NULL;
    for (p = &py_retired; *p; p = &(*p)->next) {
    }
    *p = c;
    if (++py_retired_count > PY_RETIRED_CLOCKS) {
        py_clock* oldest = py_retired;
        py_retired = oldest->next;
        py_retired_count--;
        if (oldest->timer) {
            object_free(oldest->timer);
        }
        sysmem_freeptr(oldest);
    }
}

/* Returns -1 if the clock is closed: its py object was deleted. */
int py_clock_delay(struct py_clock* c, double ms)
{
    if (!c->obj) {
        return -1;
    }
    clock_fdelay(c->clock, ms);
    return 0;
}

/* Also drops a callback that waits for the main thread. */
void py_clock_unset(struct py_clock* c)
{
    if (c->obj) {
        if (c->timer) {
            time_stop(c->timer->time);
        } else {
            clock_unset(c->clock);
        }
        qelem_unset(c->qelem);
    }
}

/*--------------------------------------------------------------------------*/

static void* py_timer_alloc(void)
{
    return object_alloc(py_timer_class);
}

/* Called by ext_main. */
static void py_timer_init(void)
{
    t_class* c = class_new("py_timer", (method)py_timer_alloc, NULL, sizeof(py_timer), NULL, 0);
    class_time_addattr(c, "delaytime", "Delay Time", TIME_FLAGS_USECLOCK | TIME_FLAGS_TRANSPORT);
    class_time_addattr(c, "quantize", "Quantization", TIME_FLAGS_TICKSONLY);
    class_register(CLASS_NOBOX, c);
    py_timer_class = c;
}

/* For the first py object, and after the last. */
static t_max_err py_sched_init(void)
{
    return py_sched_mutex ? MAX_ERR_NONE : systhread_mutex_new(&py_sched_mutex, SYSTHREAD_MUTEX_NORMAL);
}

/* Close the clocks of x with first <= serial <= last. */
static void py_clocks_close(t_py* x, uint64_t first, uint64_t last)
{
    for (py_clock* c = py_clocks; c; c = c->next) {
        if (c->owner == x && first <= c->serial && c->serial <= last) {
            py_clock_close(c);
        }
    }
}

static void py_sched_release(t_py* x)
{
    py_clocks_close(x, 0, UINT64_MAX);
}

#endif // PY_SCHEDULE_H
