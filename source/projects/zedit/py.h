/** \file py.h
    \brief A single-header python3 library for Max externals.

    This library is supposed to enable nested py objects in a given
    Max external. This library is in the public domain.

    The latest code can be found in [py-js](https://github.com/shakfu/py-js)

    If PY_IMPLEMENTATION isdefined before including the header,
    it will activate the implementation, otherwise the implementation
    will not be included.

    Usage example:

        #define PY_IMPLEMENTATION // <-- activate the implementation
        #include "py.h"

        typedef struct myobj {
            t_object obj;
            t_py* py; // <-- this is the key opaque type and instance
            void* outlet;
        } t_myobj;

*/
// ---------------------------------------------------------------------------------------
// HEADER

#ifndef PY_H
#define PY_H

#ifdef __cplusplus
extern "C" {
#endif

#include "ext.h"
#include "ext_obex.h"

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include <pthread.h>
#include <stdatomic.h>
#include <time.h>


// data structure declaration
typedef struct t_py t_py;

// init / free methods
t_py* py_init(t_class* c);
void py_free(t_py* x);

// core methods
t_max_err py_import(t_py* x, t_symbol* s);
t_max_err py_eval(t_py* x, t_symbol* s, void* outlet);
t_max_err py_exec(t_py* x, t_symbol* s);
t_max_err py_execfile(t_py* x, t_symbol* s);

// extra methods
t_max_err py_call(t_py* x, t_symbol* s, long argc, t_atom* argv, void* outlet);
t_max_err py_assign(t_py* x, t_symbol* s, long argc, t_atom* argv);
t_max_err py_code(t_py* x, t_symbol* s, long argc, t_atom* argv, void* outlet);
t_max_err py_anything(t_py* x, t_symbol* s, long argc, t_atom* argv,void* outlet);
t_max_err py_pipe(t_py* x, t_symbol* s, long argc, t_atom* argv, void* outlet);

// code execution methods
t_max_err py_exec_file_input(t_py* x, const char* code);
t_max_err py_exec_single_input(t_py* x, const char* code);

// code execution methods with output capture
char* py_exec_file_input_with_output(t_py* x, const char* code);
char* py_exec_single_input_with_output(t_py* x, const char* code);

// raise KeyboardInterrupt in code run by the two functions above
void py_interrupt(t_py* x);

// Stop code run by any function here after `ms`, with the exception CodeTimeout.
// 0: never, the default. Code run from an outlet also obeys the caller's limit.
// One long call in C is not interrupted.
void py_set_timeout(t_py* x, long ms);

// before the main thread waits for a thread that may run Python
PyThreadState* py_unlock(void);
void py_relock(PyThreadState* state);

// get runtime python version
#define _STR(x) #x
#define STR(x) _STR(x)
#define PY_VER STR(PY_MAJOR_VERSION) "." STR(PY_MINOR_VERSION)

#ifdef __cplusplus
}
#endif
#endif /* PY_H */

// ---------------------------------------------------------------------------------------
// END HEADER


// ---------------------------------------------------------------------------------------
// IMPLEMENTATION

#ifdef PY_IMPLEMENTATION

/*
    py.h -- single-header library providing minimal python3 services for Max
   externals.
*/

#define PY_MAX_ELEMS 1024
#define PY_DEBUG 1
#define PY_MAX_CODE_SIZE 1048576  // 1MB maximum code size for exec/eval

// Sandboxing configuration
// Set PY_ENABLE_SANDBOX to 0 to disable Python code sandboxing (not recommended)
// Sandboxing restricts dangerous builtins and limits module imports
#ifndef PY_ENABLE_SANDBOX
#define PY_ENABLE_SANDBOX 1  // Enabled by default for security
#endif

// ---------------------------------------------------------------------------------------
// Datastructure
// clang-format off

struct t_py
{
    t_symbol* p_name;                       /*!< unique python object name */
    t_symbol* p_pythonpath;                 /*!< path to python directory */
    t_bool p_debug;                         /*!< bool to switch per-object debug state */
    t_fourcc p_code_filetype;               /*!< filetype four char code of 'TEXT' */
    t_fourcc p_code_outtype;                /*!< filetype four char code of 'TEXT' */
    char p_code_filename[MAX_PATH_CHARS];   /*!< file name field */
    char p_code_pathname[MAX_PATH_CHARS];   /*!< file path field */
    short p_code_path;                      /*!< short code for max file system */
    t_symbol* p_code_filepath;              /*!< filepath to python file to execfile */
    PyObject* p_globals;                    /*!< per object 'globals' python namespace */
    unsigned long p_running;                /*!< thread running captured code, or 0; guarded by the GIL */
    atomic_long p_timeout;                  /*!< limit for code in ms, or 0 */
};

// clang-format on
// ---------------------------------------------------------------------------------------
// Forward Declarations not in header

void py_log(t_py* x, char* fmt, ...);
void py_error(t_py* x, char* fmt, ...);
void py_handle_error(t_py* x, char* fmt, ...);

t_string* py_get_path_to_package(t_class* c, char* subpath);
t_string* py_get_path_to_external(t_class* c, char* subpath);
t_max_err py_locate_path_from_symbol(t_py* x, t_symbol* s);

t_max_err py_handle_float_output(t_py* x, void* outlet, PyObject* pval);
t_max_err py_handle_long_output(t_py* x, void* outlet, PyObject* pval);
t_max_err py_handle_string_output(t_py* x, void* outlet, PyObject* pval);
t_max_err py_handle_list_output(t_py* x, void* outlet, PyObject* pval);
t_max_err py_handle_dict_output(t_py* x, void* outlet, PyObject* pval);
t_max_err py_handle_output(t_py* x, void* outlet, PyObject* pval);
t_max_err py_eval_text(t_py* x, long argc, t_atom* argv, int offset, void* outlet);

PyObject* py_atoms_to_list(t_py* x, long argc, t_atom* argv, int start_from);


// ---------------------------------------------------------------------------------------
// HELPERS

/**
 * @brief Post msg to Max console.
 *
 * @param x pointer to object struct
 * @param fmt character string with format codes
 * @param ... other arguments
 *
 * This log function is a variadic function which does not `post` its message
 * if the object struct member `x->p_debug` is 0.
 *
 * SECURITY: Messages exceeding PY_MAX_ELEMS are truncated with warning.
 */
void py_log(t_py* x, char* fmt, ...)
{
    if (x->p_debug) {
        char msg[PY_MAX_ELEMS];

        va_list va;
        va_start(va, fmt);
        int written = vsnprintf(msg, PY_MAX_ELEMS, fmt, va);
        va_end(va);

        // Check for buffer truncation
        if (written >= PY_MAX_ELEMS) {
            error("[py %s]: Log message truncated (%d bytes, max %d)",
                  x->p_name->s_name, written, PY_MAX_ELEMS - 1);
            return;
        }

        post("[py %s]: %s", x->p_name->s_name, msg);
    }
}

/**
 * @brief Post error message to Max console.
 *
 * @param x pointer to object struct
 * @param fmt character string with format codes
 * @param ... other arguments
 *
 * SECURITY: Messages exceeding PY_MAX_ELEMS are truncated safely.
 */
void py_error(t_py* x, char* fmt, ...)
{
    char msg[PY_MAX_ELEMS];

    va_list va;
    va_start(va, fmt);
    int written = vsnprintf(msg, PY_MAX_ELEMS, fmt, va);
    va_end(va);

    // Check for buffer truncation
    if (written >= PY_MAX_ELEMS) {
        error("[py %s]: Error message truncated (%d bytes, max %d)",
              x->p_name->s_name, written, PY_MAX_ELEMS - 1);
        // Still show the truncated message
        error("[py %s]: %s [TRUNCATED]", x->p_name->s_name, msg);
        return;
    }

    error("[py %s]: %s", x->p_name->s_name, msg);
}

// ---------------------------------------------------------------------------------------
// SANDBOXING

#if PY_ENABLE_SANDBOX

/**
 * @brief Module import whitelist for sandboxed environment
 * Only these modules can be imported when sandboxing is enabled
 */
static const char* py_allowed_modules[] = {
    // Safe standard library modules
    "math",
    "random",
    "collections",
    "itertools",
    "functools",
    "operator",
    "string",
    "re",
    "datetime",
    "time",
    "json",
    "decimal",
    "fractions",
    // Required for internal output capture
    "sys",       // Needed for stdout/stderr redirection
    "io",        // Needed for StringIO
    // Max-specific modules (if needed)
    NULL  // Sentinel
};

/**
 * @brief Check if a module is in the import whitelist
 *
 * @param module_name The name of the module; a submodule follows its package
 * @return 1 if allowed, 0 if not allowed
 */
int py_is_module_allowed(const char* module_name)
{
    if (module_name == NULL) {
        return 0;
    }

    size_t len = strcspn(module_name, ".");
    for (int i = 0; py_allowed_modules[i] != NULL; i++) {
        if (strlen(py_allowed_modules[i]) == len
            && strncmp(module_name, py_allowed_modules[i], len) == 0) {
            return 1;
        }
    }
    return 0;
}

/**
 * @brief Custom __import__ function that enforces whitelist
 */
static PyObject* py_restricted_import(PyObject* self, PyObject* args, PyObject* kwargs)
{
    static char* keywords[] = {"name", "globals", "locals", "fromlist", "level", NULL};
    PyObject* name = NULL;
    PyObject* globals = NULL;
    PyObject* locals = NULL;
    PyObject* fromlist = NULL;
    int level = 0;

    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "U|OOOi:__import__", keywords,
                                     &name, &globals, &locals, &fromlist, &level)) {
        return NULL;
    }

    const char* module_name = PyUnicode_AsUTF8(name);
    if (module_name == NULL) {
        return NULL;
    }
    if (level != 0 || !py_is_module_allowed(module_name)) {
        PyErr_Format(PyExc_ImportError,
                     "Module '%s' is not allowed in sandboxed environment", module_name);
        return NULL;
    }

    // not the builtin __import__: in sandboxed code that is this function
    return PyImport_ImportModuleLevelObject(name, globals, locals, fromlist, level);
}

/**
 * @brief Set up restricted builtins for sandboxed environment
 *
 * @param globals The globals dictionary to restrict
 * @return 0 on success, -1 on error
 */
int py_setup_sandbox(PyObject* globals)
{
    if (globals == NULL) {
        return -1;
    }

    PyObject* builtins = PyEval_GetBuiltins();
    if (builtins == NULL) {
        return -1;
    }

    // Create a copy of builtins to modify
    PyObject* restricted_builtins = PyDict_Copy(builtins);
    if (restricted_builtins == NULL) {
        return -1;
    }

    // Remove dangerous builtins
    const char* dangerous_builtins[] = {
        "eval",       // Allows arbitrary code execution
        "exec",       // Allows arbitrary code execution
        "compile",    // Can bypass restrictions
        "open",       // File system access
        "__import__", // We'll replace with restricted version
        "input",      // User input can be dangerous
        "help",       // Can reveal system info
        "breakpoint", // Debugging
        "exit",       // Process control
        "quit",       // Process control
        "copyright",  // System info
        "credits",    // System info
        "license",    // System info
        NULL
    };

    for (int i = 0; dangerous_builtins[i] != NULL; i++) {
        if (PyDict_DelItemString(restricted_builtins, dangerous_builtins[i]) < 0) {
            // Ignore if item doesn't exist
            PyErr_Clear();
        }
    }

    // Add restricted __import__
    static PyMethodDef import_method = {
        "__import__",
        (PyCFunction)py_restricted_import,
        METH_VARARGS | METH_KEYWORDS,
        "Restricted import"
    };

    PyObject* import_func = PyCFunction_New(&import_method, NULL);

    if (import_func != NULL) {
        PyDict_SetItemString(restricted_builtins, "__import__", import_func);
        Py_DECREF(import_func);
    }

    // Set the restricted builtins in the globals
    PyDict_SetItemString(globals, "__builtins__", restricted_builtins);
    Py_DECREF(restricted_builtins);

    return 0;
}

#endif  // PY_ENABLE_SANDBOX

// ---------------------------------------------------------------------------------------
// HELPERS IN PYTHON

/**
 * @brief Python side of captured execution and of the `pipe` message
 *
 * Output is captured per thread. Replacing sys.stdout for the length of a run
 * would mix the output of instances running at the same time.
 */
static const char* py_support_source =
    "import io, sys, threading, traceback\n"
    "_local = threading.local()\n"
    "\n"
    "class CodeTimeout(BaseException):  # not caught by `except Exception`\n"
    "    def __init__(self, text='stopped by @timeout'):\n"
    "        super().__init__(text)\n"
    "\n"
    "class _Stream:\n"
    "    def __init__(self, base):\n"
    "        self._base = base\n"
    "    def write(self, text):\n"
    "        out = getattr(_local, 'out', None)\n"
    "        if out is None:\n"
    "            out = self._base\n"
    "        return len(text) if out is None else out.write(text)\n"
    "    def flush(self):\n"
    "        if self._base is not None:\n"
    "            self._base.flush()\n"
    "    def __getattr__(self, name):\n"
    "        return getattr(self._base, name)\n"
    "\n"
    "def run(code, mode, namespace):\n"
    "    for name in ('stdout', 'stderr'):\n"
    "        stream = getattr(sys, name, None)\n"
    "        if not isinstance(stream, _Stream):\n"
    "            setattr(sys, name, _Stream(stream))\n"
    "    out = _local.out = io.StringIO()\n"
    "    try:\n"
    "        exec(compile(code, '<zedit>', mode, dont_inherit=True), namespace)\n"
    "    except BaseException as e:\n"
    "        traceback.print_exception(type(e), e, e.__traceback__.tb_next, file=out)\n"
    "    finally:\n"
    "        _local.out = None\n"
    "    return out.getvalue().replace('\\0', '\\ufffd').encode('utf-8', 'replace')\n"
    "\n"
    "def pipe(text, namespace):\n"
    "    value, *functions = text.split()\n"
    "    value = eval(value, namespace)\n"
    "    for f in functions:\n"
    "        value = eval(f, namespace)(value)\n"
    "    return value\n";

static PyObject* py_support = NULL; // namespace of py_support_source

/**
 * @brief Load py_support on first use. Needs the GIL.
 *
 * @return 0 on success, -1 with a Python error set
 */
static int py_load_support(void)
{
    if (py_support != NULL)
        return 0;

    PyObject* ns = PyDict_New();
    if (ns == NULL)
        return -1;
    PyObject* res = NULL;
    if (PyDict_SetItemString(ns, "__builtins__", PyEval_GetBuiltins()) == 0)
        res = PyRun_String(py_support_source, Py_file_input, ns, ns);
    if (res == NULL) {
        Py_DECREF(ns);
        return -1;
    }
    Py_DECREF(res);
    py_support = ns;
    return 0;
}

// ---------------------------------------------------------------------------------------
// TIMEOUT

/**
 * @brief One entry into Python, on the stack between py_begin() and py_end()
 *
 * A thread can have several: an outlet can lead to another message.
 */
typedef struct py_run {
    PyGILState_STATE gstate;
    unsigned long thread;
    int64_t deadline;    // ms; 0: no limit
    int expired;         // CodeTimeout has been raised
    struct py_run* next; // the run entered before, of any thread
} py_run;

// Lock order: GIL, then py_runs_lock.
static pthread_mutex_t py_runs_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t py_runs_changed = PTHREAD_COND_INITIALIZER;
static py_run* py_runs = NULL;
static int py_watching = 0;

static int64_t py_now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/**
 * @brief Thread that raises CodeTimeout in runs past their deadline
 */
static void* py_watch(void* unused)
{
    (void)unused;
    pthread_mutex_lock(&py_runs_lock);
    for (;;) {
        int64_t now = py_now_ms();
        int64_t next = 0;
        for (py_run* run = py_runs; run; run = run->next) {
            if (run->deadline && !run->expired && (next == 0 || run->deadline < next))
                next = run->deadline;
        }
        if (next == 0) {
            pthread_cond_wait(&py_runs_changed, &py_runs_lock);
        } else if (next > now) {
            struct timespec until;
            clock_gettime(CLOCK_REALTIME, &until);
            int64_t ns = until.tv_nsec + (next - now) % 1000 * 1000000;
            until.tv_sec += (time_t)((next - now) / 1000 + ns / 1000000000);
            until.tv_nsec = (long)(ns % 1000000000);
            pthread_cond_timedwait(&py_runs_changed, &py_runs_lock, &until);
        } else {
            pthread_mutex_unlock(&py_runs_lock);
            PyGILState_STATE gstate = PyGILState_Ensure();
            pthread_mutex_lock(&py_runs_lock);
            PyObject* exc = py_support ? PyDict_GetItemString(py_support, "CodeTimeout") : NULL;
            now = py_now_ms();
            for (py_run* run = py_runs; run; run = run->next) { // those still there
                if (run->deadline && !run->expired && run->deadline <= now) {
                    run->expired = 1;
                    PyThreadState_SetAsyncExc(run->thread, exc ? exc : PyExc_TimeoutError);
                }
            }
            pthread_mutex_unlock(&py_runs_lock);
            PyGILState_Release(gstate);
            pthread_mutex_lock(&py_runs_lock);
        }
    }
    return NULL;
}

/**
 * @brief Take the GIL to run code of x, under its time limit
 */
static void py_begin(t_py* x, py_run* run)
{
    long ms = atomic_load(&x->p_timeout);

    run->gstate = PyGILState_Ensure();
    run->thread = PyThread_get_thread_ident();
    run->deadline = ms > 0 ? py_now_ms() + ms : 0;
    run->expired = 0;

    pthread_mutex_lock(&py_runs_lock);
    if (run->deadline && !py_watching) {
        pthread_t thread;
        if (pthread_create(&thread, NULL, py_watch, NULL) == 0) {
            pthread_detach(thread);
            py_watching = 1;
        }
    }
    run->next = py_runs;
    py_runs = run;
    if (run->deadline)
        pthread_cond_signal(&py_runs_changed);
    int unlimited = run->deadline && !py_watching;
    pthread_mutex_unlock(&py_runs_lock);

    if (unlimited)
        py_error(x, (char*)"could not start the timeout thread: code runs without a limit");
}

/**
 * @brief Release the GIL. Every py_begin() needs one, on the same thread.
 */
static void py_end(py_run* run)
{
    int expired = run->expired;

    pthread_mutex_lock(&py_runs_lock);
    py_run** link = &py_runs;
    while (*link != run)
        link = &(*link)->next;
    *link = run->next;
    for (py_run* r = py_runs; r; r = r->next) {
        if (r->thread == run->thread && r->expired) {
            // raised in this inner run instead: raise it again in the outer one
            r->expired = 0;
            expired = 1;
            pthread_cond_signal(&py_runs_changed);
        }
    }
    pthread_mutex_unlock(&py_runs_lock);

    if (expired) // it may not have arrived: keep it from the thread's next run
        PyThreadState_SetAsyncExc(run->thread, NULL);
    PyGILState_Release(run->gstate);
}

void py_set_timeout(t_py* x, long ms)
{
    atomic_store(&x->p_timeout, ms > 0 ? ms : 0);
}

// ---------------------------------------------------------------------------------------
// OBJECT INIT / FREE

/**
 * @brief Initializes and allocate t_py object instance
 *
 * The first instance initializes the interpreter and releases the GIL. Later
 * ones only add a namespace: another external may also have initialized it.
 *
 * @return t_py*  pointer to object structure, or NULL on failure
 */
t_py* py_init(t_class* c)
{
    wchar_t* python_home = NULL;
    int initialize = !Py_IsInitialized();

    if (c && initialize) { // special-case pythonhome config, only makes sense if c not NULL

#if defined(__APPLE__) && (defined(BUILD_STATIC) || defined(PY_STATIC_EXT)) // static-ext, shared-ext
    const char* resources_path = string_getptr(
        py_get_path_to_external(c, "/Contents/Resources"));
    python_home = Py_DecodeLocale(resources_path, NULL);
#endif

#if defined(__APPLE__) && defined(BUILD_SHARED_PKG)
    const char* package_path = string_getptr(
        py_get_path_to_package(c, "/support/python" PY_VER));
    python_home = Py_DecodeLocale(package_path, NULL);
#endif

    } // end special-case python-home config

    t_py* x = (t_py*)malloc(sizeof(struct t_py));
    if (x == NULL) {
        error("py_init: malloc failed - out of memory");
        if (python_home != NULL) {
            PyMem_RawFree(python_home);
        }
        return NULL;
    }

    x->p_name = symbol_unique();
    x->p_pythonpath = gensym("");
    x->p_debug = PY_DEBUG;

    x->p_code_filetype = FOUR_CHAR_CODE('TEXT');
    x->p_code_outtype = 0;
    x->p_code_filename[0] = 0;
    x->p_code_pathname[0] = 0;
    x->p_code_path = 0;
    x->p_code_filepath = gensym("");
    x->p_running = 0;
    atomic_init(&x->p_timeout, 0);

    if (initialize) {
#if PY_VERSION_HEX < 0x0308000
        if (python_home != NULL) {
            Py_SetPythonHome(python_home);
            PyMem_RawFree(python_home);
        }
        Py_Initialize();
#else
        PyConfig config;
        PyConfig_InitPythonConfig(&config);
        config.parse_argv = 0; // Disable parsing command line arguments
        config.isolated = 0;   // default is disabled
        config.home = python_home;

        PyStatus status = Py_InitializeFromConfig(&config);
        if (PyStatus_Exception(status)) {
            PyConfig_Clear(&config);
            py_error(x, "could not initialize python");
            free(x);
            return NULL;
        }
        PyConfig_Clear(&config);
#endif
        PyEval_SaveThread(); // release the GIL so that other threads can run code
    }

    PyGILState_STATE gstate = PyGILState_Ensure();

    // python init
    PyObject* main_mod = PyImport_AddModule(x->p_name->s_name); // borrowed
    x->p_globals = PyModule_GetDict(main_mod); // borrowed reference

    PyObject* p_name = NULL;
    PyObject* builtins = NULL;

    p_name = PyUnicode_FromString(x->p_name->s_name);
    builtins = PyEval_GetBuiltins();
    PyDict_SetItemString(builtins, "PY_OBJ_NAME", p_name);

#if PY_ENABLE_SANDBOX
    // Set up sandboxed environment with restricted builtins
    if (py_setup_sandbox(x->p_globals) < 0) {
        py_error(x, "Failed to set up sandbox environment");
        // Continue anyway - sandboxing is a security enhancement, not required
    }
    post("[py %s]: Sandboxing ENABLED - restricted builtins and import whitelist active",
         x->p_name->s_name);
#else
    // Normal (unsandboxed) environment
    PyDict_SetItemString(x->p_globals, "__builtins__", builtins);
#endif

    Py_XDECREF(p_name);

    if (py_load_support() < 0) {
        py_handle_error(x, (char*)"could not load python helpers");
    }

    PyGILState_Release(gstate);

    py_log(x, (char*)"Python initialized");

    return x;
}

/**
 * @brief Free t_py object
 *
 * @param x  pointer to object structure
 */
void py_free(t_py* x)
{
    if (x == NULL)
        return;

    py_log(x, (char*)"deleting object %s", x->p_name->s_name);

    // p_globals is borrowed from the module: drop the module instead
    PyGILState_STATE gstate = PyGILState_Ensure();
    if (PyDict_DelItemString(PyImport_GetModuleDict(), x->p_name->s_name) < 0)
        PyErr_Clear();
    PyGILState_Release(gstate);

    // Note: Do NOT call Py_FinalizeEx() here - it shuts down the entire
    // Python interpreter, not just this object's namespace. This would
    // corrupt the interpreter if multiple py objects exist.
    free(x);
}


// ---------------------------------------------------------------------------------------
// HELPERS


/**
 * @brief  Return path to external with optional subpath
 *
 * @param  c        t_class instance
 * @param  subpath  The subpath or NULL (if not)
 *
 * @return path to external + (optional subpath)
 */
t_string* py_get_path_to_external(t_class* c, char* subpath)
{
    char external_path[MAX_PATH_CHARS];
    char external_name[MAX_PATH_CHARS];
    short path_id = class_getpath(c);
    t_string* result;

#ifdef __APPLE__
    const char* ext_filename = "%s.mxo";
#else
    const char* ext_filename = "%s.mxe64";
#endif
    snprintf_zero(external_name, MAX_FILENAME_CHARS, ext_filename,
                  c->c_sym->s_name);
    path_toabsolutesystempath(path_id, external_name, external_path);
    result = string_new(external_path);
    if (subpath != NULL) {
        string_append(result, subpath);
    }
    return result;
}

/**
 * @brief  Return path to package with optional subpath
 *
 * @param  c        t_class instance
 * @param  subpath  The subpath or NULL (if not)
 *
 * @return path to package + (optional subpath)
 */
t_string* py_get_path_to_package(t_class* c, char* subpath)
{
    char _dummy[MAX_PATH_CHARS];
    char externals_folder[MAX_PATH_CHARS];
    char package_folder[MAX_PATH_CHARS];

    t_string* result;
    t_string* external_path = py_get_path_to_external(c, NULL);

    const char* ext_path_c = string_getptr(external_path);

    path_splitnames(ext_path_c, externals_folder, _dummy); // ignore filename
    path_splitnames(externals_folder, package_folder,
                    _dummy); // ignore filename

    result = string_new((char*)package_folder);

    if (subpath != NULL) {
        string_append(result, subpath);
    }

    return result;
}


/**
 * @brief Validates file path to prevent path traversal attacks
 *
 * @param path The file path to validate
 * @return 1 if path is safe, 0 if path is potentially malicious
 */
int py_validate_path(const char* path)
{
    if (path == NULL) {
        return 0;
    }

    // Check for path traversal patterns
    // Note: ".." is dangerous in paths like "../../../etc/passwd"
    const char* pos = path;
    while (*pos != '\0') {
        if (pos[0] == '.' && pos[1] == '.') {
            // Found ".." - check if it's a directory traversal
            // Allow ".." only if preceded by path separator and followed by path separator or end
            if ((pos == path || pos[-1] == '/' || pos[-1] == '\\') &&
                (pos[2] == '\0' || pos[2] == '/' || pos[2] == '\\')) {
                return 0;  // Reject path traversal
            }
        }
        pos++;
    }

    return 1;  // Path is safe
}

/**
 * @brief Searches the Max filesystem context for a file given by a symbol
 *
 * @param x pointer to object struct
 * @param s symbol to be searched
 * @return t_max_err
 *
 * If successful, this function will set `x->p_code_filepath` with
 * the Max readable path of the found file.
 */
t_max_err py_locate_path_from_symbol(t_py* x, t_symbol* s)
{
    t_max_err ret = 0;

    if (s == gensym("")) { // if no arg supplied ask for file
        x->p_code_filename[0] = 0;

        if (open_dialog(x->p_code_filename, &x->p_code_path,
                        &x->p_code_outtype, &x->p_code_filetype, 1))
            // non-zero: cancelled
            ret = MAX_ERR_GENERIC;
        goto finally;

    } else {
        // must copy symbol before calling locatefile_extended
        strncpy_zero(x->p_code_filename, s->s_name, MAX_PATH_CHARS);
        if (locatefile_extended(x->p_code_filename, &x->p_code_path,
                                &x->p_code_outtype, &x->p_code_filetype, 1)) {
            // nozero: not found
            py_error(x, (char*)"can't find file %s", s->s_name);
            ret = MAX_ERR_GENERIC;
            goto finally;
        } else {
            x->p_code_pathname[0] = 0;
            ret = path_toabsolutesystempath(x->p_code_path, x->p_code_filename,
                                            x->p_code_pathname);
            if (ret != MAX_ERR_NONE) {
                py_error(x, (char*)"can't convert %s to absolutepath",
                         s->s_name);
                goto finally;
            }

            // Validate path for security (check for path traversal)
            if (!py_validate_path(x->p_code_pathname)) {
                py_error(x, (char*)"invalid path: potential path traversal detected");
                ret = MAX_ERR_GENERIC;
                goto finally;
            }
        }

        // success
        // set attribute from pathname symbol
        x->p_code_filepath = gensym(x->p_code_pathname);
        assert(ret == MAX_ERR_NONE);
    }

finally:
    return ret;
}


// ---------------------------------------------------------------------------------------
// TYPE HANDLERS

/**
 * @brief Generic python error handler
 *
 * @param x pointer to object struct
 * @param fmt format string
 * @param ... other args
 *
 * SECURITY: Messages exceeding PY_MAX_ELEMS are truncated safely.
 */
void py_handle_error(t_py* x, char* fmt, ...)
{
    if (PyErr_Occurred()) {

        // build custom msg
        char msg[PY_MAX_ELEMS];

        va_list va;
        va_start(va, fmt);
        int written = vsnprintf(msg, PY_MAX_ELEMS, fmt, va);
        va_end(va);

        // Check for buffer truncation
        if (written >= PY_MAX_ELEMS) {
            error("[py %s]: Error context truncated (%d bytes, max %d)",
                  x->p_name->s_name, written, PY_MAX_ELEMS - 1);
            // Continue with truncated message
        }

        // get error info
        PyObject *ptype, *pvalue, *ptraceback;
        PyErr_Fetch(&ptype, &pvalue, &ptraceback);
        PyErr_NormalizeException(&ptype, &pvalue, &ptraceback);

        PyObject* pvalue_pstr = pvalue ? PyObject_Repr(pvalue) : NULL;
        const char* pvalue_str = pvalue_pstr ? PyUnicode_AsUTF8(pvalue_pstr) : NULL;

        error("[py %s] %s: %s", x->p_name->s_name, msg, pvalue_str ? pvalue_str : "(unknown)");

        PyErr_Clear(); // repr() or the conversion may have failed
        Py_XDECREF(pvalue_pstr);
        Py_XDECREF(ptype);
        Py_XDECREF(pvalue);
        Py_XDECREF(ptraceback);
    }
}


/**
 * @brief Handler to output python float as max float
 *
 * @param x pointer to object struct
 * @param pfloat python float
 * @return t_max_err error code
 */
t_max_err py_handle_float_output(t_py* x, void* outlet, PyObject* pfloat)
{
    if (pfloat == NULL) {
        goto error;
    }

    if (PyFloat_Check(pfloat)) {
        float float_result = (float)PyFloat_AsDouble(pfloat);
        if (float_result == -1.0 && PyErr_Occurred()) {
            goto error;
        }
        outlet_float(outlet, float_result);
    }
    Py_XDECREF(pfloat);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"py_handle_float_output failed");
    Py_XDECREF(pfloat);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Handler to output python long as max int
 *
 * @param x pointer to object struct
 * @param plong python long
 * @return t_max_err error code
 */
t_max_err py_handle_long_output(t_py* x, void* outlet, PyObject* plong)
{
    if (plong == NULL) {
        goto error;
    }

    if (PyLong_Check(plong)) {
        long long_result = PyLong_AsLong(plong);
        if (long_result == -1 && PyErr_Occurred()) {
            goto error;
        }
        outlet_int(outlet, long_result);
    }

    Py_XDECREF(plong);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"py_handle_long_output failed");
    Py_XDECREF(plong);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Handler to output python string as max symbol
 *
 * @param x pointer to object struct
 * @param pstring python string
 * @return t_max_err error code
 */
t_max_err py_handle_string_output(t_py* x, void* outlet, PyObject* pstring)
{
    if (pstring == NULL) {
        goto error;
    }

    if (PyUnicode_Check(pstring)) {
        const char* unicode_result = PyUnicode_AsUTF8(pstring);
        if (unicode_result == NULL) {
            goto error;
        }
        outlet_anything(outlet, gensym(unicode_result), 0, (t_atom*)NIL);
    }

    Py_XDECREF(pstring);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"py_handle_string_output failed");
    Py_XDECREF(pstring);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Handler to output python list as max list
 *
 * @param x pointer to object struct
 * @param plist python list
 * @return t_max_err error code
 */
t_max_err py_handle_list_output(t_py* x, void* outlet, PyObject* plist)
{
    if (plist == NULL) {
        goto error;
    }

    if (PySequence_Check(plist) && !PyUnicode_Check(plist)
        && !PyBytes_Check(plist) && !PyByteArray_Check(plist)) {
        PyObject* iter = NULL;
        PyObject* item = NULL;
        int i = 0;

        t_atom atoms_static[PY_MAX_ELEMS];
        t_atom* atoms = NULL;
        int is_dynamic = 0;

        Py_ssize_t seq_size = PySequence_Length(plist);
        py_log(x, (char*)"seq_size: %d", seq_size);

        if (seq_size == 0) {
            py_error(x, (char*)"cannot convert py list of length 0 to atoms");
            goto error;
        }

        // Larger sequences would overflow the count
        #define PY_MAX_SEQUENCE_SIZE 32767  // outlet_list() takes a short
        if (seq_size > PY_MAX_SEQUENCE_SIZE) {
            py_error(x, (char*)"sequence too large (%d elements, max %d)",
                     seq_size, PY_MAX_SEQUENCE_SIZE);
            goto error;
        }

        if (seq_size > PY_MAX_ELEMS) {
            py_log(x, (char*)"dynamically increasing size of atom array");
            atoms = atom_dynamic_start(atoms_static, PY_MAX_ELEMS,
                                       seq_size + 1);
            if (atoms == NULL) {
                py_error(x, (char*)"failed to allocate memory for %d atoms", seq_size);
                goto error;
            }
            is_dynamic = 1;

        } else {
            atoms = atoms_static;
        }

        if ((iter = PyObject_GetIter(plist)) == NULL) {
            if (is_dynamic && atoms != NULL) {
                atom_dynamic_end(atoms_static, atoms);
            }
            goto error;
        }
        py_log(x, (char*)"seq_size2: %d", seq_size);

        while ((item = PyIter_Next(iter)) != NULL) {
            // Bounds check to prevent overflow if sequence size changed
            if (i >= seq_size) {
                py_error(x, (char*)"sequence size changed during iteration (i=%d, seq_size=%d)", i, seq_size);
                Py_DECREF(item);
                Py_DECREF(iter);
                if (is_dynamic && atoms != NULL) {
                    atom_dynamic_end(atoms_static, atoms);
                }
                goto error;
            }

            // Use else-if to prevent type confusion and ensure each item is processed once
            if (PyLong_Check(item)) {
                long long_item = PyLong_AsLong(item);
                if (long_item == -1 && PyErr_Occurred()) {
                    Py_DECREF(item);
                    Py_DECREF(iter);
                    if (is_dynamic && atoms != NULL) {
                        atom_dynamic_end(atoms_static, atoms);
                    }
                    goto error;
                }
                atom_setlong(atoms + i, long_item);
                py_log(x, (char*)"%d long: %ld\n", i, long_item);
                i++;
            } else if (PyFloat_Check(item)) {
                float float_item = PyFloat_AsDouble(item);
                if (float_item == -1.0 && PyErr_Occurred()) {
                    Py_DECREF(item);
                    Py_DECREF(iter);
                    if (is_dynamic && atoms != NULL) {
                        atom_dynamic_end(atoms_static, atoms);
                    }
                    goto error;
                }
                atom_setfloat(atoms + i, float_item);
                py_log(x, (char*)"%d float: %f\n", i, float_item);
                i++;
            } else if (PyUnicode_Check(item)) {
                const char* unicode_item = PyUnicode_AsUTF8(item);
                if (unicode_item == NULL) {
                    Py_DECREF(item);
                    Py_DECREF(iter);
                    if (is_dynamic && atoms != NULL) {
                        atom_dynamic_end(atoms_static, atoms);
                    }
                    goto error;
                }
                atom_setsym(atoms + i, gensym(unicode_item));
                py_log(x, (char*)"%d unicode: %s\n", i, unicode_item);
                i++;
            } else {
                // Unrecognized type - log warning and skip
                py_log(x, (char*)"warning: skipping unsupported type at index %d", i);
                // Don't increment i since we're not adding this item
            }
            Py_DECREF(item);
        }

        // Clean up iterator after loop completion
        Py_XDECREF(iter);

        outlet_list(outlet, NULL, i, atoms);
        py_log(x, (char*)"end iter op: %d", i);

        if (is_dynamic) {
            py_log(x, (char*)"restoring to static atom array");
            atom_dynamic_end(atoms_static, atoms);
        }
    }

    Py_XDECREF(plist);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"py_handle_list_output failed");
    Py_XDECREF(plist);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Handler to output python dict as max list
 *
 * @param x pointer to object struct
 * @param pdict python dict
 * @return t_max_err error code
 */
t_max_err py_handle_dict_output(t_py* x, void* outlet, PyObject* pdict)
{
    PyObject* pfun_co = NULL;
    PyObject* pfun = NULL;
    PyObject* pval = NULL;

    if (pdict == NULL) {
        goto error;
    }

    if (PyDict_Check(pdict)) {

        pfun_co = PyRun_String("def __py_maxmsp_out_dict(arg):\n"
                               "\tres = []\n"
                               "\tfor k,v in arg.items():\n"
                               "\t\tres.append(k)\n"
                               "\t\tres.append(':')\n"
                               "\t\tif type(v) in [list, set, tuple]:\n"
                               "\t\t\tfor i in v:\n"
                               "\t\t\t\tres.append(i)\n"
                               "\t\telse:\n"
                               "\t\t\tres.append(v)\n"
                               "\treturn res\n",
                               Py_single_input, x->p_globals, x->p_globals);

        if (pfun_co == NULL) {
            py_error(x, (char*)"out_dict function code object is NULL");
            goto error;
        }

        pfun = PyDict_GetItemString(x->p_globals, "__py_maxmsp_out_dict");
        if (pfun == NULL) {
            py_error(x, (char*)"retrieving out_dict func from globals failed");
            goto error;
        }

        pval = PyObject_CallFunctionObjArgs(pfun, pdict, NULL);
        if (pval == NULL) {
            py_error(x, (char*)"out_dict call failed to retrieve result");
            goto error;
        }

        if (PyList_Check(pval)) {                   // expecting a python list
            py_handle_list_output(x, outlet, pval); // this decrefs pval
            Py_XDECREF(pfun_co);
            Py_DECREF(pdict);
            return MAX_ERR_NONE;
        } else {
            py_error(x, (char*)"expected list output got something else");
            goto error;
        }
    }

error:
    py_handle_error(x, (char*)"py_handle_dict_output failed");
    Py_XDECREF(pfun_co);
    Py_XDECREF(pdict);
    Py_XDECREF(pval);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Generic handler to output arbitrarily-typed python object as max
 * object
 *
 * @param x pointer to object struct
 * @param pval python object; its reference is released
 * @return t_max_err error code
 */
t_max_err py_handle_output(t_py* x, void* outlet, PyObject* pval)
{
    if (pval == NULL) {
        py_error(x, (char*)"cannot handle NULL value");
        return MAX_ERR_GENERIC;
    }

    if (PyFloat_Check(pval)) {
        return py_handle_float_output(x, outlet, pval);
    }

    else if (PyLong_Check(pval)) {
        return py_handle_long_output(x, outlet, pval);
    }

    else if (PyUnicode_Check(pval)) {
        return py_handle_string_output(x, outlet, pval);
    }

    else if (PySequence_Check(pval) && !PyBytes_Check(pval)
             && !PyByteArray_Check(pval)) {
        return py_handle_list_output(x, outlet, pval);
    }

    else if (PyDict_Check(pval)) {
        return py_handle_dict_output(x, outlet, pval);
    }

    else if (pval == Py_None) {
        Py_DECREF(pval);
        return MAX_ERR_GENERIC;
    }

    else {
        py_error(x, (char*)"cannot handle this type of value");
        Py_DECREF(pval);
        return MAX_ERR_GENERIC;
    }
}


// ---------------------------------------------------------------------------------------
// CORE METHODS


/**
 * @brief Import a python module
 *
 * @param x pointer to object structure
 * @param s symbol of module to be imported
 * @return t_max_err error code
 */
t_max_err py_import(t_py* x, t_symbol* s)
{
    py_run run;
    py_begin(x, &run);

    PyObject* x_module = NULL;

    if (s != gensym("")) {

#if PY_ENABLE_SANDBOX
        // Validate module against whitelist when sandboxing is enabled
        if (!py_is_module_allowed(s->s_name)) {
            py_error(x, (char*)"Module '%s' not allowed in sandboxed environment", s->s_name);
            py_end(&run);
            return MAX_ERR_GENERIC;
        }
#endif

        x_module = PyImport_ImportModule(s->s_name);
        if (x_module == NULL) {
            goto error;
        }
        PyDict_SetItemString(x->p_globals, s->s_name, x_module);
        Py_DECREF(x_module);
        py_log(x, (char*)"imported: %s", s->s_name);
    }
    py_end(&run);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"import %s", s->s_name);
    py_end(&run);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Evaluate a max symbol as a python expression
 *
 * @param x pointer to object structure
 * @param s symbol of code to be evaluated
 * @param outlet object outlet
 *
 * @return t_max_err error code
 */
t_max_err py_eval(t_py* x, t_symbol* s, void* outlet)
{
    // Validate input size
    size_t code_len = strlen(s->s_name);
    if (code_len > PY_MAX_CODE_SIZE) {
        py_error(x, "code too large (%zu bytes, max %d)", code_len, PY_MAX_CODE_SIZE);
        return MAX_ERR_GENERIC;
    }

    py_run run;
    py_begin(x, &run);

    py_log(x, (char*)"eval %s", s->s_name);

    PyObject* pval = PyRun_String(s->s_name, Py_eval_input, x->p_globals,
                                  x->p_globals);

    if (pval != NULL) {
        py_handle_output(x, outlet, pval);
        py_end(&run);
        return MAX_ERR_NONE;
    } else {
        py_handle_error(x, (char*)"eval %s", s->s_name);
        py_end(&run);
        return MAX_ERR_GENERIC;
    }
}


/**
 * @brief Execute a c string as a file-length block of python code
 *
 * @param x pointer to object structure
 * @param code char* python code
 * @return t_max_err error code
 */
t_max_err py_exec_file_input(t_py* x, const char* code)
{
    // Validate input size
    size_t code_len = strlen(code);
    if (code_len > PY_MAX_CODE_SIZE) {
        py_error(x, "code too large (%zu bytes, max %d)", code_len, PY_MAX_CODE_SIZE);
        return MAX_ERR_GENERIC;
    }

    py_run run;
    py_begin(x, &run);

    PyObject* pval = NULL;

    pval = PyRun_String(code, Py_file_input, x->p_globals, x->p_globals);
    if (pval == NULL) {
        goto error;
    }
    Py_DECREF(pval);
    py_end(&run);

    py_log(x, (char*)"py_exec_file_input");
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"py_exec_file_input");
    Py_XDECREF(pval);
    py_end(&run);
    return MAX_ERR_GENERIC;
}


/**
 * @brief Execute a c string as a statement-length block of python code
 *
 * @param x pointer to object structure
 * @param code char* python code
 * @return t_max_err error code
 */
t_max_err py_exec_single_input(t_py* x, const char* code)
{
    // Validate input size
    size_t code_len = strlen(code);
    if (code_len > PY_MAX_CODE_SIZE) {
        py_error(x, "code too large (%zu bytes, max %d)", code_len, PY_MAX_CODE_SIZE);
        return MAX_ERR_GENERIC;
    }

    py_run run;
    py_begin(x, &run);

    PyObject* pval = NULL;

    pval = PyRun_String(code, Py_single_input, x->p_globals, x->p_globals);
    if (pval == NULL) {
        goto error;
    }
    Py_DECREF(pval);
    py_end(&run);

    py_log(x, (char*)"py_exec_single_input");
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"py_exec_single_input");
    Py_XDECREF(pval);
    py_end(&run);
    return MAX_ERR_GENERIC;
}


/**
 * @brief Execute code and return what it prints, including any traceback
 *
 * @param x pointer to object structure
 * @param code char* python code
 * @param mode "exec" for a file, "single" for an interactive statement
 * @return char* output (caller must free), or NULL if out of memory
 */
static char* py_run_captured(t_py* x, const char* code, const char* mode)
{
    if (strlen(code) > PY_MAX_CODE_SIZE) {
        return strdup("Error: code too large\n");
    }

    py_run run;
    py_begin(x, &run);

    char* output = NULL;
    unsigned long thread = PyThread_get_thread_ident();
    PyObject* func = py_support ? PyDict_GetItemString(py_support, "run") : NULL; // borrowed

    x->p_running = thread;
    PyObject* pval = func ? PyObject_CallFunction(func, "ssO", code, mode, x->p_globals) : NULL;
    if (x->p_running == thread) {
        x->p_running = 0;
    }

    if (pval != NULL && PyBytes_Check(pval)) {
        output = strdup(PyBytes_AsString(pval));
    } else {
        // an interrupt outside the code itself, or no memory
        py_handle_error(x, (char*)"run");
        output = strdup("Error: interrupted\n");
    }
    Py_XDECREF(pval);
    py_end(&run);
    return output;
}

/**
 * @brief Execute a file-length block of python code with output capture
 *
 * See py_run_captured().
 */
char* py_exec_file_input_with_output(t_py* x, const char* code)
{
    return py_run_captured(x, code, "exec");
}

/**
 * @brief Execute an interactive statement with output capture
 *
 * See py_run_captured(). Displays the value of an expression.
 */
char* py_exec_single_input_with_output(t_py* x, const char* code)
{
    return py_run_captured(x, code, "single");
}

/**
 * @brief Raise KeyboardInterrupt in running captured code, from any thread
 *
 * It arrives at the next Python instruction, so not during a blocking call.
 */
void py_interrupt(t_py* x)
{
    PyGILState_STATE gstate = PyGILState_Ensure();
    if (x->p_running) {
        PyThreadState_SetAsyncExc(x->p_running, PyExc_KeyboardInterrupt);
    }
    PyGILState_Release(gstate);
}

/**
 * @brief Release the GIL if this thread holds it, as inside an outlet call
 *
 * @return state for py_relock(), or NULL
 */
PyThreadState* py_unlock(void)
{
    return (Py_IsInitialized() && PyGILState_Check()) ? PyEval_SaveThread() : NULL;
}

void py_relock(PyThreadState* state)
{
    if (state) {
        PyEval_RestoreThread(state);
    }
}


/**
 * @brief Execute a max symbol as a line of python code
 *
 * @param x pointer to object structure
 * @param s symbol of code string to exec
 * @return t_max_err error code
 */
t_max_err py_exec(t_py* x, t_symbol* s)
{
    // Validate input size
    size_t code_len = strlen(s->s_name);
    if (code_len > PY_MAX_CODE_SIZE) {
        py_error(x, "code too large (%zu bytes, max %d)", code_len, PY_MAX_CODE_SIZE);
        return MAX_ERR_GENERIC;
    }

    py_run run;
    py_begin(x, &run);

    PyObject* pval = NULL;

    pval = PyRun_String(s->s_name, Py_file_input, x->p_globals, x->p_globals);
    if (pval == NULL) {
        goto error;
    }
    Py_DECREF(pval);
    py_end(&run);

    py_log(x, (char*)"exec %s", s->s_name);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"exec %s", s->s_name);
    Py_XDECREF(pval);
    py_end(&run);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Execute contents of a file (obtained from symbol) as python code
 *
 * @param x pointer to object structure
 * @param s symbol
 * @return t_max_err error code
 */
t_max_err py_execfile(t_py* x, t_symbol* s)
{
    py_run run;
    py_begin(x, &run);

    PyObject* pval = NULL;
    FILE* fhandle = NULL;

    if (s != gensym("")) {
        // set x->p_code_filepath
        t_max_err err = py_locate_path_from_symbol(x, s);
        if (err != MAX_ERR_NONE) {
            py_error(x, (char*)"could not locate path from symbol");
            goto error;
        }
    }

    if (s == gensym("") || x->p_code_filepath == gensym("")) {
        py_error(x, (char*)"could not set filepath");
        goto error;
    }

    // assume x->p_code_filepath has be been set without errors

    py_log(x, (char*)"pathname: %s", x->p_code_filepath->s_name);
    // Use read-only mode for security - no need to write when executing
    fhandle = fopen(x->p_code_filepath->s_name, "r");

    if (fhandle == NULL) {
        py_error(x, (char*)"could not open file");
        goto error;
    }

    pval = PyRun_File(fhandle, x->p_code_filepath->s_name, Py_file_input,
                      x->p_globals, x->p_globals);
    if (pval == NULL) {
        fclose(fhandle);
        goto error;
    }

    // success cleanup
    fclose(fhandle);
    Py_DECREF(pval);
    py_end(&run);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"execfile");
    Py_XDECREF(pval);
    py_end(&run);
    return MAX_ERR_GENERIC;
}

// ---------------------------------------------------------------------------------------
// EXTRA METHODS HELPERS

/**
 * @brief Translates atom vector to python list
 *
 * @param x pointer to object struct
 * @param argc atom argument count
 * @param argv atom argument vector
 * @param start_from index of vector to start from
 * @return PyObject* python list
 */
PyObject* py_atoms_to_list(t_py* x, long argc, t_atom* argv, int start_from)
{

    PyObject* plist = NULL; // python list

    if ((plist = PyList_New(0)) == NULL) {
        py_error(x, (char*)"could not create an empty python list");
        goto error;
    }

    for (int i = start_from; i < argc; i++) {
        switch ((argv + i)->a_type) {
        case A_FLOAT: {
            double c_float = atom_getfloat(argv + i);
            PyObject* p_float = PyFloat_FromDouble(c_float);
            if (p_float == NULL) {
                goto error;
            }
            PyList_Append(plist, p_float);
            Py_DECREF(p_float);
            break;
        }
        case A_LONG: {
            PyObject* p_long = PyLong_FromLong(atom_getlong(argv + i));
            if (p_long == NULL) {
                goto error;
            }
            PyList_Append(plist, p_long);
            Py_DECREF(p_long);
            break;
        }
        case A_SYM: {
            PyObject* p_str = PyUnicode_FromString(
                atom_getsym(argv + i)->s_name);
            if (p_str == NULL) {
                goto error;
            }
            PyList_Append(plist, p_str);
            Py_DECREF(p_str);
            break;
        }
        default:
            py_log(x, (char*)"cannot process unknown type");
            break;
        }
    }
    return plist;

error:
    py_error(x, (char*)"atom to list conversion failed");
    return NULL;
}


/**
 * @brief A helper function to evaluate Max text as a Python expression.
 *
 * @param x pointer to object structure
 * @param argc atom argument count
 * @param argv atom argument vector
 * @param offset offset of atom vector from which to evaluate
 * @param outlet object outlet
 *
 * @return t_max_err error code
 */
t_max_err py_eval_text(t_py* x, long argc, t_atom* argv, int offset,
                       void* outlet)
{
    py_run run;
    py_begin(x, &run);

    long textsize = 0;
    char* text = NULL;
    int is_eval = 1;
    PyObject* co = NULL;
    PyObject* pval = NULL;


    t_max_err err = atom_gettext(argc + offset, argv, &textsize, &text,
                                 OBEX_UTIL_ATOM_GETTEXT_DEFAULT);
    if (err == MAX_ERR_NONE && textsize && text) {
        py_log(x, (char*)">>> %s", text);
    } else {
        goto error;
    }

    co = Py_CompileString(text, x->p_name->s_name, Py_eval_input);

    if (co == NULL && PyErr_ExceptionMatches(PyExc_SyntaxError)) {
        PyErr_Clear();
        // not Py_single_input: it needs a newline after `for ...: ...`
        co = Py_CompileString(text, x->p_name->s_name, Py_file_input);
        is_eval = 0;
    }
    sysmem_freeptr(text);
    if (co == NULL) {
        goto error;
    }

    pval = PyEval_EvalCode(co, x->p_globals, x->p_globals);
    Py_DECREF(co);
    if (pval == NULL) {
        goto error;
    }

    if (is_eval) {
        py_handle_output(x, outlet, pval); // this decrefs pval
    } else {
        Py_DECREF(pval);
    }
    py_end(&run);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"python code evaluation failed");
    py_end(&run);
    return MAX_ERR_GENERIC;
}


// ---------------------------------------------------------------------------------------
// EXTRA METHODS

/**
 * @brief Converts a Max list to call a python function with arguments
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @param outlet object outlet
 *
 * @return t_max_err error code
 */
t_max_err py_call(t_py* x, t_symbol* s, long argc, t_atom* argv, void* outlet)
{
    py_run run;
    py_begin(x, &run);

    char* callable_name = NULL;
    PyObject* py_argslist = NULL;
    PyObject* pval = NULL;
    PyObject* py_callable = NULL;
    // python list
    PyObject* py_args = NULL; // python tuple

    // first atom in argv must be a symbol
    if (argc < 1 || argv->a_type != A_SYM) {
        py_error(x, (char*)"first atom must be a symbol!");
        goto error;

    } else {
        callable_name = atom_getsym(argv)->s_name;
        py_log(x, (char*)"callable_name: %s", callable_name);
    }

    py_callable = PyRun_String(callable_name, Py_eval_input, x->p_globals,
                               x->p_globals);
    if (py_callable == NULL) {
        py_error(x, (char*)"could not evaluate %s", callable_name);
        goto error;
    }

    py_argslist = py_atoms_to_list(x, argc, argv, 1);
    if (py_argslist == NULL) {
        py_error(x, (char*)"atom to py list conversion failed");
        goto error;
    }

    py_log(x, (char*)"length of argc:%ld list: %d", argc,
           PyList_Size(py_argslist));

    // convert py_args to tuple
    py_args = PyList_AsTuple(py_argslist);
    if (py_args == NULL) {
        py_error(x, (char*)"unable to convert args list to tuple");
        goto error;
    }

    pval = PyObject_CallObject(py_callable, py_args);
    if (pval != NULL) {
        goto handle_output;
    }
    if (!PyErr_ExceptionMatches(PyExc_TypeError)) {
        py_error(x, (char*)"unable to apply callable(*args)");
        goto error;
    }
    PyErr_Clear();

    pval = PyObject_CallFunctionObjArgs(py_callable, py_argslist, NULL);
    if (pval == NULL) {
        py_error(x, (char*)"could not retrieve result of callable(list)");
        goto error;
    }
    goto handle_output; // this is redundant but safer in case code is added

handle_output:
    py_handle_output(x, outlet, pval);
    // success cleanup
    Py_XDECREF(py_callable);
    Py_XDECREF(py_argslist);
    Py_XDECREF(py_args);
    py_end(&run);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"method %s", s->s_name);
    // cleanup
    Py_XDECREF(py_callable);
    Py_XDECREF(py_argslist);
    Py_XDECREF(py_args);
    Py_XDECREF(pval);
    py_end(&run);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Converts an atom list to a python assignment
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 *
 * The first item of the Max list must be a symbol. This is converted into a
 * python variable and the rest of the list is assignment to this variable in
 * the object's python namespace.
 */
t_max_err py_assign(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    PyGILState_STATE gstate;
    gstate = PyGILState_Ensure();

    char* varname = NULL;
    PyObject* list = NULL;
    int res;

    if (s != gensym(""))
        py_log(x, (char*)"s: %s", s->s_name);

    // first atom in argv must be a symbol
    if (argc < 1 || argv->a_type != A_SYM) {
        py_error(x, (char*)"first atom must be a symbol!");
        goto error;

    } else {
        varname = atom_getsym(argv)->s_name;
        py_log(x, (char*)"varname: %s", varname);
    }

    list = py_atoms_to_list(x, argc, argv, 1);
    if (list == NULL) {
        py_error(x, (char*)"atom to py list conversion failed");
        goto error;
    }

    if (PyList_Size(list) != argc - 1) {
        py_error(x, (char*)"PyList_Size(list) != argc - 1");
        goto error;
    } else {
        py_log(x, (char*)"length of list: %d", PyList_Size(list));
    }

    // finally, assign list to varname in object namespace
    py_log(x, (char*)"setting %s to list in namespace", varname);
    // following does not steal ref to list
    res = PyDict_SetItemString(x->p_globals, varname, list);
    if (res != 0) {
        py_error(x, (char*)"assign varname to list failed");
        goto error;
    }
    Py_DECREF(list);
    PyGILState_Release(gstate);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, (char*)"assign %s", s->s_name);
    Py_XDECREF(list);
    PyGILState_Release(gstate);
    return MAX_ERR_GENERIC;
}


/**
 * @brief Converts all of the atom to text and evaluate as python code.
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @param outlet object outlet
 *
 * @return t_max_err error code
 */
t_max_err py_code(t_py* x, t_symbol* s, long argc, t_atom* argv, void* outlet)
{
    return py_eval_text(x, argc, argv, 0, outlet);
}


/**
 * @brief Anything method converting all of the atom to text and evaluate as
 * python code.
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @param outlet object outlet
 *
 * @return t_max_err error code
 */
t_max_err py_anything(t_py* x, t_symbol* s, long argc, t_atom* argv,
                      void* outlet)
{
    t_atom atoms[PY_MAX_ELEMS];

    if (s == gensym("")) {
        return MAX_ERR_GENERIC;
    }

    // set '=' as shorthand for assign method
    if (s == gensym("=")) {
        py_assign(x, gensym(""), argc, argv);
        return MAX_ERR_NONE;
    }

    // Check bounds to prevent buffer overflow
    // We need space for the symbol (1 element) + all args
    if (argc >= PY_MAX_ELEMS) {
        py_error(x, (char*)"too many arguments (%d args, max %d)",
                 argc, PY_MAX_ELEMS - 1);
        return MAX_ERR_GENERIC;
    }

    // set symbol as first atom in new atoms array
    atom_setsym(atoms, s);

    for (int i = 0; i < argc; i++) {
        switch ((argv + i)->a_type) {
        case A_FLOAT: {
            atom_setfloat((atoms + (i + 1)), atom_getfloat(argv + i));
            break;
        }
        case A_LONG: {
            atom_setlong((atoms + (i + 1)), atom_getlong(argv + i));
            break;
        }
        case A_SYM: {
            atom_setsym((atoms + (i + 1)), atom_getsym(argv + i));
            break;
        }
        default:
            py_log(x, (char*)"cannot process unknown type");
            break;
        }
    }

    return py_eval_text(x, argc, atoms, 1, outlet);
}

/**
 * @brief Create a function python pipeline from a Max list
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @param outlet object outlet
 *
 * @return t_max_err error code
 */
t_max_err py_pipe(t_py* x, t_symbol* s, long argc, t_atom* argv, void* outlet)
{
    py_run run;
    py_begin(x, &run);

    long textsize = 0;
    char* text = NULL;
    t_max_err err;
    PyObject* pipe_fun = NULL; // borrowed
    PyObject* pval = NULL;

    err = atom_gettext(argc, argv, &textsize, &text,
                       OBEX_UTIL_ATOM_GETTEXT_DEFAULT);
    if (err != MAX_ERR_NONE || !textsize || !text) {
        py_error(x, (char*)"atom -> text conversion failed");
        goto error;
    }

    // not defined in p_globals, where the sandbox removes eval
    pipe_fun = py_support ? PyDict_GetItemString(py_support, "pipe") : NULL;
    if (pipe_fun == NULL) {
        sysmem_freeptr(text);
        py_error(x, (char*)"pipe function not available");
        goto error;
    }

    pval = PyObject_CallFunction(pipe_fun, "sO", text, x->p_globals);
    sysmem_freeptr(text);

    if (pval != NULL) {

        if (!PyUnicode_Check(pval)) {
            py_handle_output(x, outlet, pval); // this decrefs pval
        } else {
            // special case strings, which will cause crash if handled
            // out of this methods's scope. (huge PITA to debug!)
            const char* unicode_result = PyUnicode_AsUTF8(pval);
            if (unicode_result == NULL) {
                goto error;
            }
            outlet_anything(outlet, gensym(unicode_result), 0, (t_atom*)NIL);
            Py_XDECREF(pval);
        }

        py_end(&run);
        return MAX_ERR_NONE;
    } else {
        goto error;
    }

error:
    py_handle_error(x, (char*)"pipe failed");
    Py_XDECREF(pval);
    py_end(&run);
    return MAX_ERR_GENERIC;
}

#endif

// ---------------------------------------------------------------------------------------
// END IMPLEMENTATION
