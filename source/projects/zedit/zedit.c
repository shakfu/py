/**
 * @defgroup   zedit external
 *
 * @brief      This external borrows from the implementation max-sdk simplethread
 *             example external and embeds an http webserver (zedit_web.c)
 *             using spore. ref: https://github.com/shakfu/spore
 *
 * @author     sa
 * @date       2023
 */

#include "ext.h"
#include "ext_obex.h"
#include "ext_systhread.h"

#include <errno.h>
#include <string.h>

#define PY_IMPLEMENTATION // <-- activate the implementation
#include "py.h"           // <-- include this

#include "zedit_web.h"

#define PY_MAX_ELEMS 1024

// static global constants
#if defined RELEASE
static const char* s_subpath = "/Contents/Resources/public";
#else
static const char* s_subpath = "/source/projects/zedit/webroot";
#endif

typedef struct _zedit {
    t_object x_ob;             // standard max object
    t_systhread_mutex x_mutex; // mutual exclusion lock for threadsafety
    zedit_web* x_web;          // http server, NULL unless running
    int x_abandoned;           // code that could not be stopped still uses py
    void* x_qelem;             // for message passing between threads
    void* x_outlet;            // the only outlet
    long x_foo;                // simple data to pass between threads
    int x_sleeptime;           // how many milliseconds to sleep
    t_string* x_root_dir;      // root path to statically serve from
    t_py* py;                  // python interpreter type instance
    long x_timeout;            // @timeout, in ms
} t_zedit;


// *-structors
void* zedit_new(t_symbol* s, long argc, t_atom* argv);
void zedit_free(t_zedit* x);

// thread
void zedit_start(t_zedit* x);
void zedit_foo(t_zedit* x, long foo);
void zedit_sleeptime(t_zedit* x, long sleeptime);
void zedit_open(t_zedit* x);
void zedit_url(t_zedit* x);
void zedit_stop(t_zedit* x);
void zedit_cancel(t_zedit* x);
void zedit_qfn(t_zedit* x);

// attributes
t_max_err zedit_timeout_set(t_zedit* x, void* attr, long argc, t_atom* argv);

// doc
void zedit_assist(t_zedit* x, void* b, long m, long a, char* s);

// message
void zedit_bang(t_zedit* x);

// core py methods
t_max_err zedit_import(t_zedit* x, t_symbol* s);
t_max_err zedit_eval(t_zedit* x, t_symbol* s);
t_max_err zedit_exec(t_zedit* x, t_symbol* s);
t_max_err zedit_execfile(t_zedit* x, t_symbol* s);

// extra py methods
t_max_err zedit_call(t_zedit* x, t_symbol* s, long argc, t_atom* argv);
t_max_err zedit_assign(t_zedit* x, t_symbol* s, long argc, t_atom* argv);
t_max_err zedit_code(t_zedit* x, t_symbol* s, long argc, t_atom* argv);
t_max_err zedit_anything(t_zedit* x, t_symbol* s, long argc, t_atom* argv);
t_max_err zedit_pipe(t_zedit* x, t_symbol* s, long argc, t_atom* argv);

// code evaluation for the web server
char* zedit_run_code(void* py, const char* code, int repl);
void zedit_interrupt_code(void* py);

// Optional Python sandboxing support
// To enable RestrictedPython sandboxing:
// 1. Install RestrictedPython: pip install RestrictedPython
// 2. Uncomment #define ENABLE_SANDBOXING below
// 3. Recompile
// #define ENABLE_SANDBOXING
#ifdef ENABLE_SANDBOXING
int zedit_init_sandbox(t_zedit* x);
const char* zedit_apply_sandbox(const char* code);
#endif


t_string* get_path_to_webroot(t_class* klass);



// -------------------------------------------------------------------------------------

t_string* get_path_to_webroot(t_class* klass)
{
    char external_path[MAX_PATH_CHARS];
    char external_name[MAX_PATH_CHARS];
    char conform_path[MAX_PATH_CHARS];

    char _dummy[MAX_PATH_CHARS];
    char externals_folder[MAX_PATH_CHARS];
    char package_folder[MAX_PATH_CHARS];

    short path_id = class_getpath(klass);
    t_string* webroot_path;

#ifdef __APPLE__
    const char* ext_filename = "%s.mxo";
#else
    const char* ext_filename = "%s.mxe64";
#endif

    snprintf_zero(external_name, MAX_FILENAME_CHARS, ext_filename, klass->c_sym->s_name);
    path_toabsolutesystempath(path_id, external_name, external_path);
    path_nameconform(external_path, conform_path, PATH_STYLE_NATIVE,
                     PATH_TYPE_TILDE);
#if defined RELEASE
    webroot_path = string_new(external_path);
#else
    path_splitnames(external_path, externals_folder, _dummy); // ignore filename
    path_splitnames(externals_folder, package_folder, _dummy); // ignore filename
    webroot_path = string_new((char*)package_folder);
#endif
    string_append(webroot_path, s_subpath);
    return webroot_path;
}


t_class* zedit_class;

void ext_main(void* r)
{
    t_class* c;

    c = class_new("zedit", (method)zedit_new, (method)zedit_free,
                  sizeof(t_zedit), 0L, A_GIMME, 0);

    class_addmethod(c, (method)zedit_bang,      "bang",                 0);
    class_addmethod(c, (method)zedit_start,     "start",                0);
    class_addmethod(c, (method)zedit_open,      "open",                 0);
    class_addmethod(c, (method)zedit_url,       "url",                  0);
    class_addmethod(c, (method)zedit_foo,       "foo",       A_DEFLONG, 0);
    class_addmethod(c, (method)zedit_sleeptime, "sleeptime", A_DEFLONG, 0);
    class_addmethod(c, (method)zedit_cancel,    "cancel",               0);
    class_addmethod(c, (method)zedit_assist,    "assist",   A_CANT,     0);

    class_addmethod(c, (method)zedit_import,    "import",   A_SYM,      0);
    class_addmethod(c, (method)zedit_eval,      "eval",     A_SYM,      0);
    class_addmethod(c, (method)zedit_exec,      "exec",     A_SYM,      0);
    class_addmethod(c, (method)zedit_execfile,  "execfile", A_SYM,      0);

    class_addmethod(c, (method)zedit_call,      "call",     A_GIMME,    0);
    class_addmethod(c, (method)zedit_code,      "code",     A_GIMME,    0);
    class_addmethod(c, (method)zedit_pipe,      "pipe",     A_GIMME,    0);
    class_addmethod(c, (method)zedit_anything,  "anything", A_GIMME,    0);

    CLASS_ATTR_LONG(c,      "timeout", 0, t_zedit, x_timeout);
    CLASS_ATTR_LABEL(c,     "timeout", 0, "stop code that runs longer (ms, 0 = never)");
    CLASS_ATTR_SAVE(c,      "timeout", 0);
    CLASS_ATTR_ACCESSORS(c, "timeout", NULL, zedit_timeout_set);

    class_register(CLASS_BOX, c);
    zedit_class = c;
}



void zedit_start(t_zedit* x)
{
    zedit_stop(x); // restart if running

    zedit_web* web = zedit_web_new(string_getptr(x->x_root_dir), zedit_run_code, x->py);
    int err = web ? zedit_web_start(web) : errno;
    if (err) {
        object_error((t_object*)x, "could not start webserver: %s", strerror(err));
        zedit_web_free(web);
        return;
    }
    x->x_web = web;
    object_post((t_object*)x, "webserver started: send 'open' to edit in the browser");
}

// open the editor in the browser; the address carries a one-time login code
void zedit_open(t_zedit* x)
{
    t_atom a;

    if (x->x_web == NULL)
        zedit_start(x);
    if (x->x_web == NULL)
        return;
    const char* url = zedit_web_url(x->x_web);
    if (url == NULL) {
        object_error((t_object*)x, "could not make a login code: %s", strerror(errno));
        return;
    }
    atom_setsym(&a, gensym(url));
    object_method_typed(gensym("max")->s_thing, gensym("launchbrowser"), 1, &a, NULL);
}

// post the address only on request, since it grants access once
void zedit_url(t_zedit* x)
{
    const char* url = x->x_web ? zedit_web_url(x->x_web) : NULL;

    if (url)
        object_post((t_object*)x, "%s", url);
    else
        object_error((t_object*)x, "no address: send 'start' first");
}

t_max_err zedit_timeout_set(t_zedit* x, void* attr, long argc, t_atom* argv)
{
    if (argc && argv) {
        x->x_timeout = (long)CLAMP(atom_getlong(argv), 0, 86400000); // a day
        py_set_timeout(x->py, x->x_timeout);
    }
    return MAX_ERR_NONE;
}

void zedit_foo(t_zedit* x, long foo)
{
    systhread_mutex_lock(x->x_mutex);
    x->x_foo = foo; // override our current value
    systhread_mutex_unlock(x->x_mutex);
}

void zedit_sleeptime(t_zedit* x, long sleeptime)
{
    if (sleeptime < 10)
        sleeptime = 10;
    x->x_sleeptime = sleeptime; // no need to lock since we are readonly in
                                // worker thread
}


void zedit_stop(t_zedit* x)
{
    if (x->x_web == NULL)
        return;
    zedit_web* web = x->x_web;
    x->x_web = NULL;

    // called from an outlet of a py message, this thread holds the GIL, and
    // the code being stopped needs it
    PyThreadState* state = py_unlock();
    if (zedit_web_close(web, zedit_interrupt_code, 2000)) {
        x->x_abandoned = 1;
        object_error((t_object*)x, "code from the editor does not stop: it continues in the background");
    }
    py_relock(state);
}


void zedit_cancel(t_zedit* x)
{
    zedit_stop(x); // kill thread if, any
    post("Exiting on message cancel");
    outlet_anything(x->x_outlet, gensym("cancelled"), 0, NULL);
}

// triggered by the helper thread
void zedit_qfn(t_zedit* x)
{
    int myfoo;

    systhread_mutex_lock(x->x_mutex);
    myfoo = x->x_foo; // access shared data
    systhread_mutex_unlock(x->x_mutex);

    // *never* wrap outlet calls with systhread_mutex_lock()
    outlet_int(x->x_outlet, myfoo);
}

void zedit_assist(t_zedit* x, void* b, long m, long a, char* s)
{
    if (m == 1)
        sprintf(s, "start, open, url, cancel, or Python code");
    else if (m == 2)
        sprintf(s, "report when done/cancelled");
}

void zedit_free(t_zedit* x)
{
    // stop our thread if it is still running
    zedit_stop(x);

    // free our qelem
    if (x->x_qelem)
        qelem_free(x->x_qelem);

    // free out mutex
    if (x->x_mutex)
        systhread_mutex_free(x->x_mutex);

    // cleanup python, unless abandoned code still uses it
    if (!x->x_abandoned)
        py_free(x->py);

    object_free(x->x_root_dir);
}


void* zedit_new(t_symbol* s, long argc, t_atom* argv)
{
    t_zedit* x;

    x = (t_zedit*)object_alloc(zedit_class);
    x->x_outlet = outlet_new(x, NULL);
    x->x_qelem = qelem_new(x, (method)zedit_qfn);
    systhread_mutex_new(&x->x_mutex, 0);
    x->x_foo = 0;
    x->x_sleeptime = 1000;
    x->x_web = NULL;
    x->x_abandoned = 0;
    x->x_timeout = 0;
    x->x_root_dir = get_path_to_webroot(zedit_class);

    x->py = py_init(zedit_class); // This is all that is need to init the `py` obj

    if (x->py == NULL) {
        object_free(x);
        return NULL;
    }
    attr_args_process(x, argc, argv);

    return (x);
}

void zedit_bang(t_zedit* x) {
    outlet_bang(x->x_outlet); 
}


t_max_err zedit_import(t_zedit* x, t_symbol* s)
{
    return py_import(x->py, s); // returns t_max_err
}

t_max_err zedit_eval(t_zedit* x, t_symbol* s)
{
    return py_eval(x->py, s, x->x_outlet);
}


t_max_err zedit_exec(t_zedit* x, t_symbol* s)
{
    return py_exec(x->py, s);
}


char* zedit_run_code(void* py, const char* code, int repl)
{
    return repl ? py_exec_single_input_with_output(py, code)
                : py_exec_file_input_with_output(py, code);
}

void zedit_interrupt_code(void* py) { py_interrupt(py); }


t_max_err zedit_execfile(t_zedit* x, t_symbol* s)
{
    return py_execfile(x->py, s);
}


t_max_err zedit_call(t_zedit* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_call(x->py, s, argc, argv, x->x_outlet);
}


t_max_err zedit_assign(t_zedit* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_assign(x->py, s, argc, argv);
}


t_max_err zedit_code(t_zedit* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_code(x->py, s, argc, argv, x->x_outlet);
}


t_max_err zedit_anything(t_zedit* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_anything(x->py, s, argc, argv, x->x_outlet);
}


t_max_err zedit_pipe(t_zedit* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_pipe(x->py, s, argc, argv, x->x_outlet);
}
