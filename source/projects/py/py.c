/* py.c */

/*--------------------------------------------------------------------------*/
/* Includes */

/* py external api */
#include "py.h"

/* user configuration */
#include "py_config.h"

/* function cache */
#include "py_cache.h"

/* max/msp api */
#include "api.h"

/* interface for py_repl, and its embedded python support module */
#include "py_repl_abi.h"
#include "py_repl_support.h"

/* time limit for python code */
#include "py_timeout.h"

/* code editor window */
#include "jpatcher_api.h"
#include "py_editor.h"

/* [preset] */
#include "py_preset_call.h"

/*--------------------------------------------------------------------------*/
/* Globals */

t_class* py_class; // global pointer to object class

static atomic_long py_global_obj_count = 0; // when 0 then free interpreter (atomic)
static atomic_long py_ext_count = 0; // the [py_ext] objects among them

static t_hashtab* py_global_registry = NULL; // global object lookups
static t_systhread_mutex py_global_registry_mutex = NULL; // mutex for registry access

// thread state of the initializing thread, detached so other threads can take the GIL
#if PY_FINALIZE_ON_LAST_FREE
static PyThreadState* py_main_tstate = NULL;
#endif

// active repl_run calls, on any object: a queued interrupt is dropped at 0
static atomic_int py_repl_depth = 0;

/*--------------------------------------------------------------------------*/
/* Datastructures */


struct t_py {
    /* object header */
    t_object p_ob;                /*!< object header */

    /* object attributes */
    struct {
        t_symbol* name;           /*!< unique object name */
        t_patcher* patcher;       /*!< to send msgs to objects */
        t_box* box;               /*!< the ui box of the py instance? */
    } obj;

    /* python-related */
    struct {
        t_symbol* pythonpath;    /*!< path to python directory */
        long debug;              /*!< bool to switch per-object debug state */
        PyObject* globals;       /*!< per object 'globals' python namespace */
        psc_instance_t* cache;   /*!< python function / code object cache */
        atomic_int repl_running; /*!< a repl_run is active on this object */
        PyObject* outlet;        /*!< api.Outlet of the left outlet, once asked for */
        t_symbol* fn;            /*!< function to call with numbers, or "" */
    } python;

    /* time-based ops */
    struct {
        void* clock;              /*!< a clock in case of scheduled ops */
        t_atomarray* sched_data;  /*!< atomarray for scheduled python function call */
    } scheduler;

    /* [preset] */
    struct {
        t_symbol* code;           /*!< code to run when [preset] stores, or "" */
        int storing;              /*!< that code is running */
    } preset;

    /* text editor attrs */
    struct {
        t_editor window;         /*!< editor window with a py_code box */
        void* run_qelem;         /*!< runs the code after that window closes */
        int ran;                 /*!< the code has run since it last changed */
        t_object* code_editor;   /*!< jed, if py_code is missing */
        char** code;             /*!< handle to code buffer for code editor */
        long code_size;          /*!< length of code buffer */
        t_fourcc code_filetype;  /*!< filetype four char code of 'TEXT' */
        t_fourcc code_outtype;   /*!< savetype four char code of 'TEXT' */
        char code_filename[MAX_PATH_CHARS]; /*!< file name field */
        char code_pathname[MAX_PATH_CHARS]; /*!< file path field */
        short code_path;         /*!< short code for max file system */
        long run_on_save;        /*!< evaluate/run code in editor on save */
        long run_on_close;       /*!< evaluate/run code in editor on close */
        t_symbol* code_filepath; /*!< default python filepath to load into
                                 the code editor and 'globals' namespace */
        long autoload;           /*!< bool to autoload of code_filepath  */
    } editor;

    /* security settings */
    struct {
        long security_mode;          /*!< enable enhanced security checks */
        long restrict_imports;       /*!< restrict module imports */
        long restrict_file_access;   /*!< restrict file system access */
        long max_execution_time;     /*!< max execution time in ms */
    } security;

    /* outlet creation */
    void* p_outlet_right;       /*!< right outlet to bang success */
    void* p_outlet_middle;      /*!< middle outleet to bang error */
    void* p_outlet_left;        /*!< left outleet for msg output  */
};


/*--------------------------------------------------------------------------*/
/* Entry into Python */

/* Take the GIL to run code of x, for at most @max_execution_time. */
static void py_begin(t_py* x, py_scope* scope)
{
    if (py_scope_begin(scope, x, x->security.max_execution_time) != 0) {
        py_error(x, "could not start the timeout thread: code runs without a limit");
    }
}

static void py_end(py_scope* scope)
{
    py_scope_end(scope);
}

/* api.schedule, api.Clock and api.TimeObject */
#include "py_schedule.h"

/* api.Buffer */
#include "ext_buffer.h"
#include "py_buffers.h"

/* objects that the api wrappers borrow */
#include "py_objref.h"

/* the reload message */
#include "py_reload.h"

static t_max_err py_max_execution_time_set(t_py* x, t_object* attr, long argc, t_atom* argv);
static t_max_err py_fn_set(t_py* x, t_object* attr, long argc, t_atom* argv);
static t_max_err py_onpreset_set(t_py* x, t_object* attr, long argc, t_atom* argv);
static t_max_err py_list(t_py* x, t_symbol* s, long argc, t_atom* argv);
static int py_attr_assignment(t_py* x, const char* name, long argc, t_atom* argv);
static void py_add_modules_path(t_py* x);
static void py_preset(t_py* x);
static void py_reload(t_py* x);
static void py_quit(void* unused);
static t_max_err py_notify(t_py* x, t_symbol* s, t_symbol* msg, void* sender, void* data);
static void py_ext_class_init(void); // py_ext.h
static void py_on_editor(t_py* x, long event, const char* text, const char* path);

/*--------------------------------------------------------------------------*/
/* External main */

/**
 * @brief Main external function / entrypoint.
 *
 * @param module_ref used to obtain metadata
 *
 * The sole parameter `module_ref` can be used to obtain a reference
 * to the macOS bundle itself, which is needed for the `py_get_path_to_external`
 * function.
 *
 * @note This function is called when the external is loaded.
 */
void ext_main(void* module_ref)
{
    t_class* c;

    c = class_new("py", (method)py_new, (method)py_free, (long)sizeof(t_py),
                  0L, A_GIMME, 0);

    // class flags
#if PY_ATTRS_WITH_DEFAULTS
    c->c_flags |= CLASS_FLAG_NEWDICTIONARY;
#endif

    // object methods
    //------------------------------------------------------------------------
    // clang-format off

    // core python code handlers
    class_addmethod(c, (method)py_import,     "import",     A_SYM,     0);
    class_addmethod(c, (method)py_eval,       "eval",       A_GIMME,   0);
    class_addmethod(c, (method)py_exec,       "exec",       A_GIMME,   0);
    class_addmethod(c, (method)py_execfile,   "execfile",   A_DEFSYM,  0);
    class_addmethod(c, (method)py_reload,     "reload",     A_NOTHING, 0);

    // caching python code handlers
    class_addmethod(c, (method)py_cache,       "cache",        A_GIMME,   0);
    class_addmethod(c, (method)py_cachefile,   "cachefile",    A_DEFSYM,  0);
    class_addmethod(c, (method)py_clear_cache, "clear_cache",  A_NOTHING, 0);
    class_addmethod(c, (method)py_set_function, "set_function", A_SYM,     0);

    // extra python code handlers
    class_addmethod(c, (method)py_apply,      "apply",      A_GIMME,   0);
    class_addmethod(c, (method)py_assign,     "assign",     A_GIMME,   0);
    class_addmethod(c, (method)py_call,       "call",       A_GIMME,   0);
    class_addmethod(c, (method)py_code,       "code",       A_GIMME,   0);
    class_addmethod(c, (method)py_pipe,       "pipe",       A_GIMME,   0);
    class_addmethod(c, (method)py_product,    "product",    A_GIMME,   0);
    class_addmethod(c, (method)py_fold,       "fold",       A_GIMME,   0);
    class_addmethod(c, (method)py_shell,      "shell",      A_GIMME,   0);

    // general type handlers
    class_addmethod(c, (method)py_bang,       "bang",                  0);
    class_addmethod(c, (method)py_int,        "int",        A_LONG,    0);
    class_addmethod(c, (method)py_float,      "float",      A_FLOAT,   0);
    class_addmethod(c, (method)py_list,       "list",       A_GIMME,   0);
    class_addmethod(c, (method)py_anything,   "anything",   A_GIMME,   0);

    // time-based
    class_addmethod(c, (method)py_sched,      "sched",      A_GIMME,   0);

    // meta
    class_addmethod(c, (method)py_assist,     "assist",     A_CANT,    0);
    class_addmethod(c, (method)py_metadata,   "info",                  0);
    class_addmethod(c, (method)py_count,      "count",      A_NOTHING, 0);
    class_addmethod(c, (method)py_get,        "get",        A_DEFSYM,  0);

    // interobject
    class_addmethod(c, (method)py_scan,       "scan",       A_NOTHING, 0);
    class_addmethod(c, (method)py_send,       "send",       A_GIMME,   0);

    class_addmethod(c, (method)py_preset,     "preset",                0);

    // code editor
    class_addmethod(c, (method)py_notify,     "notify",     A_CANT,    0);
    class_addmethod(c, (method)py_read,       "read",       A_DEFSYM,  0);
    class_addmethod(c, (method)py_dblclick,   "dblclick",   A_CANT,    0);
    class_addmethod(c, (method)py_edclose,    "edclose",    A_CANT,    0);
    class_addmethod(c, (method)py_edsave,     "edsave",     A_CANT,    0);
    class_addmethod(c, (method)py_load,       "load",       A_DEFSYM,  0);
    class_addmethod(c, (method)py_run,        "run",        A_NOTHING, 0);
    class_addmethod(c, (method)py_okclose,    "okclose",    A_CANT,    0);

    // datastructure helpers
    class_addmethod(c, (method)py_appendtodict, "appendtodictionary",  A_CANT, 0);

    // py_repl interface: py_repl_abi.h
    class_addmethod(c, (method)py_repl_abi,       "repl_abi",       A_CANT, 0);
    class_addmethod(c, (method)py_repl_run,       "repl_run",       A_CANT, 0);
    class_addmethod(c, (method)py_repl_complete,  "repl_complete",  A_CANT, 0);
    class_addmethod(c, (method)py_repl_names,     "repl_names",     A_CANT, 0);
    class_addmethod(c, (method)py_repl_interrupt, "repl_interrupt", A_CANT, 0);

    // class attributes
    //------------------------------------------------------------------------

    CLASS_ATTR_SYM(c,       "name", 0,      t_py, obj.name);
    CLASS_ATTR_ACCESSORS(c, "name", NULL,   py_name_attr_set);
    CLASS_ATTR_BASIC(c,     "name", 0);

    CLASS_ATTR_SYM(c,       "file", 0,     t_py,  editor.code_filepath);
    CLASS_ATTR_STYLE(c,     "file", 0,     "file");
    CLASS_ATTR_BASIC(c,     "file", 0);
    CLASS_ATTR_SAVE(c,      "file", 0);

    CLASS_ATTR_LONG(c,      "autoload", 0,     t_py, editor.autoload);
    CLASS_ATTR_STYLE(c,     "autoload", 0,     "onoff");
    CLASS_ATTR_BASIC(c,     "autoload", 0);
    CLASS_ATTR_SAVE(c,      "autoload", 0);

    CLASS_ATTR_LONG(c,      "run_on_save", 0,  t_py, editor.run_on_save);
    CLASS_ATTR_STYLE(c,     "run_on_save", 0, "onoff");
    CLASS_ATTR_DEFAULT(c,   "run_on_save", 0, "0");
    CLASS_ATTR_BASIC(c,     "run_on_save", 0);
    CLASS_ATTR_SAVE(c,      "run_on_save", 0);

    CLASS_ATTR_LONG(c,      "run_on_close", 0,  t_py, editor.run_on_close);
    CLASS_ATTR_STYLE(c,     "run_on_close", 0, "onoff");
    CLASS_ATTR_DEFAULT(c,   "run_on_close", 0, "1");
    CLASS_ATTR_BASIC(c,     "run_on_close", 0);
    CLASS_ATTR_SAVE(c,      "run_on_close", 0);

    CLASS_ATTR_SYM(c,       "pythonpath", 0,  t_py, python.pythonpath);
    CLASS_ATTR_BASIC(c,     "pythonpath", 0);
    CLASS_ATTR_SAVE(c,      "pythonpath", 0);
    CLASS_ATTR_ACCESSORS(c, "pythonpath", py_pythonpath_attr_get, py_pythonpath_attr_set);

    CLASS_ATTR_LONG(c,      "debug", 0,  t_py, python.debug);
    CLASS_ATTR_STYLE(c,     "debug", 0, "onoff");
    CLASS_ATTR_DEFAULT(c,   "debug", 0,     "0");
    CLASS_ATTR_BASIC(c,     "debug", 0);
    CLASS_ATTR_SAVE(c,      "debug", 0);

    CLASS_ATTR_LONG(c,      "security_mode", 0,  t_py, security.security_mode);
    CLASS_ATTR_STYLE(c,     "security_mode", 0, "onoff");
    CLASS_ATTR_DEFAULT(c,   "security_mode", 0,     STR(PY_DEFAULT_SECURITY_MODE));
    CLASS_ATTR_BASIC(c,     "security_mode", 0);
    CLASS_ATTR_SAVE(c,      "security_mode", 0);

    CLASS_ATTR_LONG(c,      "restrict_imports", 0,  t_py, security.restrict_imports);
    CLASS_ATTR_STYLE(c,     "restrict_imports", 0, "onoff");
    CLASS_ATTR_DEFAULT(c,   "restrict_imports", 0,     STR(PY_DEFAULT_RESTRICT_IMPORTS));
    CLASS_ATTR_BASIC(c,     "restrict_imports", 0);
    CLASS_ATTR_SAVE(c,      "restrict_imports", 0);

    CLASS_ATTR_LONG(c,      "restrict_file_access", 0,  t_py, security.restrict_file_access);
    CLASS_ATTR_STYLE(c,     "restrict_file_access", 0, "onoff");
    CLASS_ATTR_DEFAULT(c,   "restrict_file_access", 0,     STR(PY_DEFAULT_RESTRICT_FILE_ACCESS));
    CLASS_ATTR_BASIC(c,     "restrict_file_access", 0);
    CLASS_ATTR_SAVE(c,      "restrict_file_access", 0);

    CLASS_ATTR_LONG(c,      "max_execution_time", 0,  t_py, security.max_execution_time);
    CLASS_ATTR_DEFAULT(c,   "max_execution_time", 0,     STR(PY_DEFAULT_MAX_EXECUTION_TIME));
    CLASS_ATTR_LABEL(c,     "max_execution_time", 0, "stop code that runs longer (ms, 0 = never)");
    CLASS_ATTR_ACCESSORS(c, "max_execution_time", NULL, py_max_execution_time_set);
    CLASS_ATTR_BASIC(c,     "max_execution_time", 0);
    CLASS_ATTR_SAVE(c,      "max_execution_time", 0);

    CLASS_ATTR_SYM(c,       "fn", 0,  t_py, python.fn);
    CLASS_ATTR_LABEL(c,     "fn", 0,  "function to call with numbers");
    CLASS_ATTR_ACCESSORS(c, "fn",       NULL, py_fn_set);
    CLASS_ATTR_BASIC(c,     "fn", 0);
    CLASS_ATTR_SAVE(c,      "fn", 0);

    CLASS_ATTR_SYM(c,       "onpreset", 0,  t_py, preset.code);
    CLASS_ATTR_LABEL(c,     "onpreset", 0,  "code to run when [preset] stores");
    CLASS_ATTR_ACCESSORS(c, "onpreset", NULL, py_onpreset_set);
    CLASS_ATTR_BASIC(c,     "onpreset", 0);
    CLASS_ATTR_SAVE(c,      "onpreset", 0);

    CLASS_ATTR_ORDER(c,     "name",                 0,  "1");
    CLASS_ATTR_ORDER(c,     "file",                 0,  "2");
    CLASS_ATTR_ORDER(c,     "autoload",             0,  "3");
    CLASS_ATTR_ORDER(c,     "run_on_save",          0,  "4");
    CLASS_ATTR_ORDER(c,     "run_on_close",         0,  "5");
    CLASS_ATTR_ORDER(c,     "pythonpath",           0,  "6");
    CLASS_ATTR_ORDER(c,     "debug",                0,  "7");
    CLASS_ATTR_ORDER(c,     "security_mode",        0,  "8");
    CLASS_ATTR_ORDER(c,     "restrict_imports",     0,  "9");
    CLASS_ATTR_ORDER(c,     "restrict_file_access", 0,  "10");
    CLASS_ATTR_ORDER(c,     "max_execution_time",   0,  "11");
    CLASS_ATTR_ORDER(c,     "fn",                   0,  "12");
    CLASS_ATTR_ORDER(c,     "onpreset",             0,  "13");

    // clang-format on
    //------------------------------------------------------------------------

    class_register(CLASS_BOX, c);

    py_class = c;
    quittask_install((method)py_quit, NULL);
    py_objref_init();
    py_timer_init();
    py_ext_class_init();

#if defined(INCLUDE_COMMONSYMS)
    common_symbols_init(); // otherwise will crash!
#endif

}

/*--------------------------------------------------------------------------*/
/* Object name */

/* Return the last @name symbol in the creation arguments, else NULL. */
static t_symbol* py_name_arg(long argc, t_atom* argv)
{
    t_symbol* name = NULL;
    for (long i = attr_args_offset((short)argc, argv); i + 1 < argc; i++) {
        if (atom_getsym(argv + i) == gensym("@name") && atom_gettype(argv + i + 1) == A_SYM) {
            name = atom_getsym(argv + i + 1);
        }
    }
    return name;
}

/* Free: nothing is registered under it, and no module other than __main__ uses it. Needs the GIL. */
static int py_name_available(t_symbol* name)
{
    if (name == gensym("") || object_findregistered(CLASS_BOX, name)) {
        return 0;
    }
    if (name == gensym("__main__")) {
        return 1;
    }
    return PyDict_GetItemString(PyImport_GetModuleDict(), name->s_name) == NULL;
}

/* Drop the module key `name`. __main__ gets an empty module: CPython needs one. Needs the GIL. */
static int py_module_release(t_symbol* name)
{
    PyObject* modules = PyImport_GetModuleDict(); // borrowed
    if (name != gensym("__main__")) {
        return PyDict_DelItemString(modules, name->s_name);
    }
    PyObject* fresh = PyModule_New("__main__");
    if (fresh == NULL) {
        return -1;
    }
    int err = PyDict_SetItemString(modules, "__main__", fresh);
    Py_DECREF(fresh);
    return err;
}

/**
 * @brief Refuse any change to the name, which py_new fixes at creation.
 *
 * Also reports a creation-time @name that py_init replaced because it was taken.
 */
t_max_err py_name_attr_set(t_py* x, t_object* attr, long argc, t_atom* argv)
{
    t_symbol* name = (argc > 0 && atom_gettype(argv) == A_SYM) ? atom_getsym(argv) : gensym("");
    if (name == x->obj.name) {
        return MAX_ERR_NONE;
    }

    PyGILState_STATE gstate = PyGILState_Ensure();
    int available = py_name_available(name);
    PyGILState_Release(gstate);

    if (available) {
        py_error(x, "name is fixed at creation: cannot rename '%s' to '%s'",
                 x->obj.name->s_name, name->s_name);
    } else {
        py_error(x, "name '%s' is empty or taken by another object or module", name->s_name);
    }
    return MAX_ERR_GENERIC;
}

/*--------------------------------------------------------------------------*/
/* Object new, init and free */

/* What [py] and [py_ext] share. Returns 0 if Python did not start: free x then. */
static int py_setup(t_py* x, t_symbol* name, editor_handler on_editor, method run)
{
    x->obj.name = name;

    // communication
    x->obj.patcher = NULL;
    x->obj.box = NULL;

    // python-related
    x->python.pythonpath = gensym("");

    // text editor
    x->editor.code = (t_handle)sysmem_newhandleclear(1); // valid empty string
    x->editor.code_size = 0;
    editor_init(&x->editor.window, x, on_editor);
    x->editor.run_qelem = qelem_new(x, run);
    x->editor.ran = 0;
    x->editor.code_editor = NULL;
    x->editor.code_filetype = FOUR_CHAR_CODE('TEXT');
    x->editor.code_outtype = 0;
    x->editor.code_filename[0] = 0;
    x->editor.code_pathname[0] = 0;
    x->editor.code_filepath = gensym("");
    x->editor.autoload = 0;
    x->editor.run_on_save = 0;
    x->editor.run_on_close = 1;

    // set default debug level
    x->python.debug = 0;
    atomic_init(&x->python.repl_running, 0);
    x->python.outlet = NULL;
    x->python.fn = gensym("");
    x->preset.code = gensym("");
    x->preset.storing = 0;

    // set default security settings from config
    x->security.security_mode = PY_DEFAULT_SECURITY_MODE;
    x->security.restrict_imports = PY_DEFAULT_RESTRICT_IMPORTS;
    x->security.restrict_file_access = PY_DEFAULT_RESTRICT_FILE_ACCESS;
    x->security.max_execution_time = PY_DEFAULT_MAX_EXECUTION_TIME;

    // clocked tasks
    x->scheduler.clock = clock_new((t_object*)x, (method)py_task);
    x->scheduler.sched_data = NULL;

    // set patcher object
    object_obex_lookup(x, gensym("#P"), &x->obj.patcher);
    if (x->obj.patcher == NULL) {
        error("py: failed to create patcher object");
    }

    // set box object
    object_obex_lookup(x, gensym("#B"), &x->obj.box);
    if (x->obj.box == NULL) {
        error("py: failed to create box object");
    }

    // initialize python interpreter
    py_init(x);
    return x->python.globals != NULL;
}

/**
 * @brief Create new external object with optional arguments.
 *
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return void*
 *
 * @note the `attr_args_process` function should be called at the end
 *       of `py_new` to process any attributes passed to the external.
 *
 */
void* py_new(t_symbol* s, long argc, t_atom* argv)
{
    t_py* x = NULL;

    x = (t_py*)object_alloc(py_class);

    if (x) {

        // @name must apply before py_init registers the object and names its module
        t_symbol* name = py_name_arg(argc, argv);
        if (!name) {
            // the first py object is called '__main__' by default
            name = atomic_load(&py_global_obj_count) == atomic_load(&py_ext_count)
                ? gensym("__main__") : symbol_unique();
        }

        // create outlet(s)
        x->p_outlet_right = bangout((t_object*)x);
        x->p_outlet_middle = bangout((t_object*)x);
        x->p_outlet_left = outlet_new(x, NULL);

        if (!py_setup(x, name, (editor_handler)py_on_editor, (method)py_run)) {
            object_free(x);
            return NULL;
        }

        // create scripting name: py_init may have replaced a taken name
        if (x->obj.box && jbox_set_varname(x->obj.box, x->obj.name) != MAX_ERR_NONE) {
            error("py: failed to set scripting name to box");
        }

        post("initialized python version: %s", PY_VERSION);

        py_debug(x, "object created");
        for (int i = 0; i < argc; i++) {
            py_debug(x, "%d: %s", i, atom_getsym(argv + i)->s_name);
        }

        t_dictionary* dict = (t_dictionary*)gensym("#D")->s_thing;
        if (dict) {
            dictionary_getsym(dict, gensym("file"), &x->editor.code_filepath);
            dictionary_getsym(dict, gensym("pythonpath"), &x->python.pythonpath);
            t_atom_long autoload = 0;
            if (dictionary_getlong(dict, gensym("autoload"), &autoload) == MAX_ERR_NONE) {
                x->editor.autoload = (long)autoload;
            }
            t_atom_long limit = 0; // applies to autoload too
            if (dictionary_getlong(dict, gensym("max_execution_time"), &limit) == MAX_ERR_NONE) {
                x->security.max_execution_time = (long)CLAMP(limit, 0, PY_MAX_TIME_LIMIT);
            }
        }

        // process autoload
        py_debug(x, "checking autoload / code_filepath / pythonpath");
        py_debug(x, "autoload: %ld\ncode_filepath: %s\npythonpath: %s",
                 x->editor.autoload, x->editor.code_filepath->s_name,
                 x->python.pythonpath->s_name);
        py_debug(x, "via object_attr_getsym: %s",
                 object_attr_getsym(x, gensym("file"))->s_name);

        // if pythonpath is set, add it to sys.path before autoload can import
        if (x->python.pythonpath != gensym("")) {
            py_pythonpath_add(x, x->python.pythonpath);
        }

        if ((x->editor.autoload == 1) && (x->editor.code_filepath != gensym(""))) {
            py_debug(x, "autoloading: %s", x->editor.code_filepath->s_name);
            py_load(x, x->editor.code_filepath);
        }

        // process @arg attributes
        attr_args_process(x, argc, argv);
    }
    return (x);
}


/* Append the folder of clocking, sequencer and music to sys.path: last, so that
 * a user's module of the same name is found first. Needs the GIL. */
static void py_add_modules_path(t_py* x)
{
    t_string* path = py_get_path_to_external(py_class, "/Contents/Resources/modules");
    PyObject* entry = path ? PyUnicode_FromString(string_getptr(path)) : NULL;
    PyObject* sys_path = PySys_GetObject("path"); // borrowed
    if (entry && sys_path && PySequence_Contains(sys_path, entry) == 0) {
        PyList_Append(sys_path, entry);
    }
    if (PyErr_Occurred()) {
        py_handle_error(x, "could not add the modules folder to sys.path");
    }
    Py_XDECREF(entry);
    if (path) {
        object_free(path);
    }
}

#if PY_WITH_API
static int py_api_builtin; // api is in the table of built-in modules

/* Python reads that table when it starts. If another external started it, add
 * api to sys.modules instead. Needs the GIL. */
static void py_add_api(t_py* x)
{
    if (py_api_builtin) {
        return;
    }
    PyObject* modules = PyImport_GetModuleDict(); // borrowed
    PyModuleDef* def = (PyModuleDef*)PyInit_api(); // borrowed: a static definition
    PyObject* module = PyDict_GetItemString(modules, "api"); // borrowed
    if (module) {
        if (!PyModule_Check(module) || PyModule_GetDef(module) != def) {
            PyErr_Clear();
            py_error(x, "another module named 'api' is loaded: py's own is not available");
        }
        return;
    }

    PyObject* machinery = PyImport_ImportModule("importlib.machinery");
    PyObject* spec = machinery ? PyObject_CallMethod(machinery, "ModuleSpec", "sO", "api", Py_None) : NULL;
    module = spec && def ? PyModule_FromDefAndSpec(def, spec) : NULL;
    if (!module || PyDict_SetItemString(modules, "api", module) != 0
        || PyModule_ExecDef(module, def) != 0) {
        py_handle_error(x, "could not create the api module");
        PyDict_DelItemString(modules, "api"); // not half made
        PyErr_Clear();
    }
    Py_XDECREF(module);
    Py_XDECREF(spec);
    Py_XDECREF(machinery);
}
#endif

/**
 * @brief main init function called within body of `py_new`
 *
 * @param x object instance
 */
void py_init(t_py* x)
{
    if (!Py_IsInitialized()) {
        wchar_t* python_home = NULL;

#if defined(__APPLE__) && defined(PY_STATIC_EXT)
        t_string* home_path = py_get_path_to_external(py_class, "/Contents/Resources");
        python_home = Py_DecodeLocale(string_getptr(home_path), NULL);
        object_free(home_path);
#endif

#if PY_WITH_API
        /* Add the cythonized 'api' built-in module, before Py_Initialize */
        if (PyImport_AppendInittab("api", PyInit_api) == -1) {
            py_error(x, "failed to add API module to builtin modules table");
        } else {
            py_api_builtin = 1;
        }
#endif

        PyConfig config;
        PyConfig_InitPythonConfig(&config);
        config.parse_argv = 0; // Disable parsing command line arguments
        config.isolated = PY_CFG_ISOLATED;
        config.install_signal_handlers = 0; // signals belong to the Max process
        config.configure_c_stdio = 0; // stdio belongs to the Max process
        config.home = python_home; // owned by config: freed by PyConfig_Clear

        PyStatus status = Py_InitializeFromConfig(&config);
        PyConfig_Clear(&config);
        if (PyStatus_Exception(status)) {
            py_error(x, "failed to initialize Python interpreter");
            return;
        }
        // held between messages, the GIL starves Python threads and deadlocks the scheduler
#if PY_FINALIZE_ON_LAST_FREE
        py_main_tstate = PyEval_SaveThread();
#else
        PyEval_SaveThread(); // Python runs until Max quits: api and NumPy cannot start twice
#endif
    }

    PyGILState_STATE gstate = PyGILState_Ensure();
    if (py_sched_init() != MAX_ERR_NONE || py_buffers_init() != MAX_ERR_NONE) {
        py_error(x, "failed to create a mutex");
        PyGILState_Release(gstate);
        return;
    }
    py_add_modules_path(x);
#if PY_WITH_API
    py_add_api(x);
#endif

    // a taken @name falls back here; the name setter then reports it once
    if (!py_name_available(x->obj.name)) {
        x->obj.name = symbol_unique();
    }

    // python init
    PyObject* main_mod = PyImport_AddModule(x->obj.name->s_name); // borrowed
    if (main_mod == NULL) {
        py_handle_error(x, "could not create module %s", x->obj.name->s_name);
        PyGILState_Release(gstate);
        return;
    }
    x->python.globals = PyModule_GetDict(main_mod); // borrowed reference
    py_init_builtins(x); // does this have to be a separate function?
    x->python.cache = psc_create_instance(NULL);
    x->python.cache->config.debug_mode = 0;
    psc_init(x->python.cache); // init cache
    PyGILState_Release(gstate);

    // register the object
    object_register(CLASS_BOX, x->obj.name, x);

    // increment global object counter (atomic)
    // atomic_fetch_add returns the value BEFORE the increment
    atomic_long old_count = atomic_fetch_add_explicit(&py_global_obj_count, 1, memory_order_relaxed);
    atomic_long new_count = old_count + 1;

    if (new_count == 1) {
        // if first py object create the py_global_registry and mutexes
        if (systhread_mutex_new(&py_global_registry_mutex, SYSTHREAD_MUTEX_NORMAL) != MAX_ERR_NONE) {
            py_error(x, "failed to create global registry mutex");
            return;
        }
        py_global_registry = hashtab_new(0);
        hashtab_flags(py_global_registry, OBJ_FLAG_REF);
    }

}


/**
 * @brief Free object memory when deleted.
 *
 * @param x pointer to object struct.
 */
void py_free(t_py* x)
{
    // code editor cleanup; jed can call edclose
    x->editor.run_on_close = 0;
    editor_free(&x->editor.window);
    qelem_free(x->editor.run_qelem);
    object_free(x->editor.code_editor);
    object_free(x->scheduler.clock);
    if (x->scheduler.sched_data) {
        object_free(x->scheduler.sched_data);
    }
    
    if (x->editor.code) {
        sysmem_freehandle(x->editor.code);
    }

    // python init failed: this object was never counted and has no cache
    if (x->python.globals == NULL) {
        return;
    }

    // NOTE: x->python.globals is a borrowed reference from PyModule_GetDict()
    // and should NOT be decremented. Removed: Py_XDECREF(x->python.globals);
    // python objects cleanup
    py_debug(x, "will be deleted");

    // release the name so a new [py @name ...] can take it
    object_unregister(x);
    PyGILState_STATE gstate = PyGILState_Ensure();
    // scripts can outlive x: stop their clocks, make their api.Outlet null
    py_sched_release(x);
    if (x->python.outlet) {
        Py_XDECREF(PyObject_CallMethod(x->python.outlet, "_release", NULL));
        PyErr_Clear();
        Py_CLEAR(x->python.outlet);
    }
    py_unschedule(x->p_outlet_left);
    if (py_module_release(x->obj.name) != 0) {
        PyErr_Clear();
    }

    // destroy python cache: its entries hold Python references
    psc_destroy_instance(x->python.cache);
    x->python.cache = NULL;
    py_buffers_release(x);
    PyGILState_Release(gstate);

    // decrement global object counter (atomic)
    // atomic_fetch_sub returns the value BEFORE the decrement
    atomic_long old_count = atomic_fetch_sub_explicit(&py_global_obj_count, 1, memory_order_relaxed);
    atomic_long new_count = old_count - 1;

    if (new_count == 0) {
        /* WARNING: don't call x here or max will crash */
        // thread-safe cleanup of global resources
        if (py_global_registry_mutex) {
            systhread_mutex_lock(py_global_registry_mutex);
            if (py_global_registry) {
                hashtab_chuck(py_global_registry);
                py_global_registry = NULL;
            }
            systhread_mutex_unlock(py_global_registry_mutex);
            systhread_mutex_free(py_global_registry_mutex);
            py_global_registry_mutex = NULL;
        }

        gstate = PyGILState_Ensure();
        py_watch_stop();
        PyGILState_Release(gstate);

#if PY_FINALIZE_ON_LAST_FREE
        // only an interpreter that py created
        if (py_main_tstate) {
            PyEval_RestoreThread(py_main_tstate);
            py_main_tstate = NULL;
            if (Py_FinalizeEx()) {
                error("py: failed to finalize Python interpreter");
            }
        }
#endif
    }
}


/*--------------------------------------------------------------------------*/
/* Attribute Accessors and Helpers */

/**
 * @brief      Getter for 'pythonpath' attribute
 *
 * @param      x     pointer to object struct
 * @param      attr  The attribute
 * @param      argc  The count of arguments
 * @param      argv  The atom arguments array
 *
 * @return     t_max_err value
 */
t_max_err py_pythonpath_attr_get(t_py* x, t_object* attr, long* argc,t_atom** argv)
{
    char alloc;

    if (argc && argv) {
        if (atom_alloc(argc, argv, &alloc)) {
            return MAX_ERR_OUT_OF_MEM;
        }
        if (alloc) {
            atom_setsym(*argv, x->python.pythonpath);
            // py_debug(x, "py_pythonpath_attr_get: %s", x->python.pythonpath->s_name);
        }
    }
    return MAX_ERR_NONE;
}

/**
 * @brief      Setter for 'pythonpath' attribute
 *
 * @param      x     pointer to object struct
 * @param      attr  The attribute
 * @param[in]  argc  The count of arguments
 * @param      argv  The atom arguments array
 *
 * @return     t_max_err value
 */
t_max_err py_pythonpath_attr_set(t_py* x, t_object* attr, long argc, t_atom* argv)
{
    char conform_path[MAX_PATH_CHARS];

    if (argc && argv) {

        if (atom_getsym(argv) == gensym("")) {
            goto finally;
        }

        // expand path vars like $HOME
        path_nameconform(atom_getsym(argv)->s_name, conform_path,
                         PATH_STYLE_MAX, PATH_TYPE_BOOT);

        if (x->python.pythonpath != gensym(conform_path)) {
            x->python.pythonpath = gensym(conform_path);
            py_pythonpath_add(x, x->python.pythonpath);
        }
        py_debug(x, "py_pythonpath_attr_set: %s", x->python.pythonpath->s_name);
    }

finally:
    return MAX_ERR_NONE;
}

/**
 * @brief      Add path to pythonpath
 *
 * @param      x     pointer to object struct
 * @param      path  The path
 *
 * @return     t_max_err value
 */
t_max_err py_pythonpath_add(t_py* x, t_symbol* path)
{
    t_max_err err = MAX_ERR_GENERIC;
    PyGILState_STATE gstate = PyGILState_Ensure();

    PyObject* sys_path = PySys_GetObject((char*)"path"); // borrowed
    if (!sys_path) {
        py_error(x, "failed to obtain sys.path");
        goto finally;
    }

    PyObject* py_path = PyUnicode_FromString(path->s_name);
    if (!py_path) {
        py_error(x, "failed to set Python path");
        goto finally;
    }
    int res = PyList_Append(sys_path, py_path);
    Py_DECREF(py_path); // Release our reference to prevent memory leak
    if (res != 0) {
        py_handle_error(x, "failed to add to pythonpath: %s", path->s_name);
        goto finally;
    }
    py_info(x, "added to pythonpath: %s", path->s_name);
    err = MAX_ERR_NONE;

finally:
    PyGILState_Release(gstate);
    return err;
}

/**
 * @brief      Get attribute values
 *
 * @param      x     pointer to object struct
 * @param      s     name of attribute
 *
 * @return     The t maximum error.
 *
 */
t_max_err py_get(t_py* x, t_symbol* s)
{
    if (s == gensym("pythonpath")) {
        outlet_anything(x->p_outlet_left, x->python.pythonpath, 0, NULL);
    } else if (s == gensym("name")) {
        outlet_anything(x->p_outlet_left, x->obj.name, 0, NULL);
    } else if (s == gensym("file")) {
        outlet_anything(x->p_outlet_left, gensym(x->editor.code_filename), 0, NULL);
    }
    return MAX_ERR_NONE;
}

/*--------------------------------------------------------------------------*/
/* Helpers */

/**
 * @brief Print the contents of an array of atoms to the Max window.
 *
 * @param argc The count of atoms in argv.
 * @param argv The address to the first of an array of atoms.
 * @return void*
 *
 * Thanks to Luigi Castelli for original code in this post
 * https://cycling74.com/forums/is-the-sdk's-postargs-function-really-accessible
 */
void py_postargs(t_symbol* s, long argc, t_atom* argv)
{
    long textsize = 0;
    char* text = NULL;
    t_max_err err;

    err = atom_gettext(argc, argv, &textsize, &text,
                       OBEX_UTIL_ATOM_GETTEXT_DEFAULT);
    if (err == MAX_ERR_NONE && textsize && text) {
        post("<%s> %s", s->s_name, text);
    }
    if (text) {
        sysmem_freeptr(text);
    }
}

/**
 * @brief Get the outlet object
 *
 * @param x pointer to object struct
 * @return void*
 *
 * Returns a reference to the main object outlet
 */
void* get_outlet(t_py* x) { return x->p_outlet_left; }

/**
 * @brief Post INFO msg to Max console.
 *
 * @param x pointer to object struct
 * @param fmt character string with format codes
 * @param ... other arguments
 *
 * This log function is a variadic function to post 'info' to the user
 * in the console.
 *
 * WARNING: if PY_MAX_ELEMS is less than
 * the length of the log or err message, Max will crash.
 */
void py_info(t_py* x, char* fmt, ...)
{
    char msg[PY_MAX_ELEMS];

    va_list va;
    va_start(va, fmt);
    vsnprintf(msg, PY_MAX_ELEMS, fmt, va);
    va_end(va);

    object_post((t_object*)x, "[INFO] (%s) %s", x->obj.name->s_name, msg);
}

/**
 * @brief Post DEBUG msg to Max console.
 *
 * @param x pointer to object struct
 * @param fmt character string with format codes
 * @param ... other arguments
 *
 * This log function is a variadic function which does not `post` its message
 * if the object struct member `x->python.debug` is 0.
 *
 * WARNING: if PY_MAX_ELEMS is less than
 * the length of the log or err message, Max will crash.
 */
void py_debug(t_py* x, char* fmt, ...)
{
    if (x->python.debug) {
        char msg[PY_MAX_ELEMS];

        va_list va;
        va_start(va, fmt);
        vsnprintf(msg, PY_MAX_ELEMS, fmt, va);
        va_end(va);

        object_post((t_object*)x, "[DEBUG] (%s) %s", x->obj.name->s_name, msg);
    }
}

/**
 * @brief Post ERROR message to Max console.
 *
 * @param x pointer to object struct
 * @param fmt character string with format codes
 * @param ... other arguments
 */
void py_error(t_py* x, char* fmt, ...)
{
    char msg[PY_MAX_ELEMS];

    va_list va;
    va_start(va, fmt);
    vsnprintf(msg, PY_MAX_ELEMS, fmt, va);
    va_end(va);

    object_error((t_object*)x, "[ERROR] (%s) %s", x->obj.name->s_name, msg);
}

/**
 * @brief Initialize python builtins
 *
 * @param x pointer to object struct
 *
 * Collects python builtin initialization steps. Meant to be called in
 * `py_init` which itself should be called inside `py_new`.
 */
void py_init_builtins(t_py* x)
{
    PyObject* builtins = NULL;
    PyObject* p_code_obj = NULL;
    int err = -1;

    builtins = PyEval_GetBuiltins(); // borrowed, deprecated since 3.13: use PyEval_GetFrameBuiltins (new ref)
    if (builtins == NULL) {
        goto error;
    }

    err = PyDict_SetItemString(x->python.globals, "__builtins__", builtins);
    if (err == -1) {
        goto error;
    }

    p_code_obj = PyRun_String(PY_PRELUDE_MODULE, Py_file_input, x->python.globals,
                              x->python.globals);

    if (p_code_obj == NULL) {
        py_error(x, "failed to import PY_PRELUDE_MODULE");
        goto error;
    }

    Py_XDECREF(p_code_obj);
    return;

error:
    py_handle_error(x, "failed to initialize Python builtins");
}


/**
 * @brief Get the global registry object
 *
 * @return t_hashtab*
 *
 * This is only used in the api module
 */
t_hashtab* py_get_global_registry(void)
{
    t_hashtab* registry = NULL;
    if (py_global_registry_mutex) {
        systhread_mutex_lock(py_global_registry_mutex);
        registry = py_global_registry;
        systhread_mutex_unlock(py_global_registry_mutex);
    } else {
        // Mutex not initialized - this should only happen during shutdown
        // Return NULL to indicate registry is not available
        error("py_get_global_registry: mutex not initialized, registry unavailable");
        registry = NULL;
    }
    return registry;
}

/* For the api module, with the GIL. */

/* The object whose code runs on this thread, or NULL. */
t_py* py_running_object(void)
{
    return (t_py*)py_scope_owner();
}

/* Borrowed, or NULL. */
PyObject* py_get_outlet_object(t_py* x)
{
    return x->python.outlet;
}

/* py_free calls its _release(). */
void py_set_outlet_object(t_py* x, PyObject* outlet)
{
    Py_INCREF(outlet);
    Py_XSETREF(x->python.outlet, outlet);
}

/*--------------------------------------------------------------------------*/
/* [preset] */

static t_max_err py_onpreset_set(t_py* x, t_object* attr, long argc, t_atom* argv)
{
    if (!py_attr_assignment(x, "onpreset", argc, argv)) {
        x->preset.code = argc ? atom_getsym(argv) : gensym("");
    }
    return MAX_ERR_NONE;
}

/* [preset] is storing: the @onpreset code answers with api.preset_store(). */
static void py_preset(t_py* x)
{
    const char* code = x->preset.code->s_name;
    if (*code == '\0') {
        return;
    }
    if (!systhread_ismainthread()) {
        py_error(x, "preset: store from the main thread");
        return;
    }
    if (py_validate_code(x, code) != MAX_ERR_NONE) {
        py_error(x, "@onpreset failed security validation");
        py_bang_failure(x);
        return;
    }
    py_scope scope;
    py_begin(x, &scope);
    int storing = x->preset.storing;
    x->preset.storing = 1;
    PyObject* result = py_safe_run_string(x, code, Py_file_input);
    x->preset.storing = storing;
    if (result == NULL) {
        py_handle_error(x, "@onpreset failed");
    }
    Py_XDECREF(result);
    py_end(&scope);
    if (result == NULL) {
        py_bang_failure(x);
    }
}

/**
 * @brief Give [preset] a message that recall sends back to x
 *
 * @return 0; -1 outside the @onpreset code, where Max ignores it; -2 for too many atoms
 */
int py_preset_store(t_py* x, t_symbol* message, long ac, t_atom* av)
{
    char fmt[PRESET_MAX_ATOMS + 1] = "oss";
    int64_t slots[PRESET_MAX_ATOMS] = {(int64_t)x, (int64_t)object_classname(x), (int64_t)message};
    if (!x->preset.storing || !systhread_ismainthread()) {
        return -1;
    }
    if (ac > PRESET_MAX_ATOMS - 3) {
        return -2;
    }
    for (long i = 0; i < ac; i++) {
        double f;
        switch (atom_gettype(av + i)) {
        case A_LONG:
            fmt[i + 3] = 'l';
            slots[i + 3] = atom_getlong(av + i);
            break;
        case A_FLOAT:
            fmt[i + 3] = 'f';
            f = atom_getfloat(av + i);
            memcpy(&slots[i + 3], &f, sizeof(f));
            break;
        default:
            fmt[i + 3] = 's';
            slots[i + 3] = (int64_t)atom_getsym(av + i);
        }
    }
    preset_call((preset_store_fn)preset_store, fmt, slots);
    return 0;
}

/*--------------------------------------------------------------------------*/
/* Security Functions */

/**
 * @brief Validate Python code before execution
 *
 * @param x pointer to object struct
 * @param code code string to validate
 * @return t_max_err validation result
 */
t_max_err py_validate_code(t_py* x, const char* code)
{
    if (!code) {
        return MAX_ERR_GENERIC;
    }

    // Check for dangerous patterns from configuration
    if (x->security.security_mode) {
        for (int i = 0; PY_DANGEROUS_PATTERNS[i]; i++) {
            if (strstr(code, PY_DANGEROUS_PATTERNS[i])) {
                py_error(x, "dangerous code pattern detected: %s",
                         PY_DANGEROUS_PATTERNS[i]);
                return MAX_ERR_GENERIC;
            }
        }
    }

    return MAX_ERR_NONE;
}

/**
 * @brief Safely execute Python code with validation
 *
 * @param x pointer to object struct
 * @param code Python code string to execute
 * @param mode Py_eval_input or Py_file_input
 * @return PyObject* result or NULL on error
 */
PyObject* py_safe_run_string(t_py* x, const char* code, int mode)
{
    if (!code || strlen(code) == 0) {
        py_error(x, "code string cannot be empty");
        return NULL;
    }

    // Length check to prevent excessive memory usage
    size_t code_len = strlen(code);
    size_t max_len = (mode == Py_eval_input) ? PY_MAX_EVAL_LENGTH : PY_MAX_CODE_LENGTH;

    if (code_len > max_len) {
        py_error(x, "code string exceeds maximum length (%zu characters)", max_len);
        return NULL;
    }

    // Basic syntax validation using compile()
    PyObject* compiled = Py_CompileString(code, "<py_external>", mode);
    if (!compiled) {
        py_error(x, "failed to compile Python code");
        return NULL;
    }

    // Execute the compiled code
    PyObject* result = PyEval_EvalCode(compiled, x->python.globals, x->python.globals);
    Py_DECREF(compiled);

    return result;
}

/**
 * @brief      Return path to external with optional subpath
 *
 * @param      c        t_class instance
 * @param      subpath  The subpath or NULL (if not)
 *
 * @return     path to external + (optional subpath)
 */
t_string* py_get_path_to_external(t_class* c, const char* subpath)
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
 * @brief      Return path to package with optional subpath
 *
 * @param      c        t_class instance
 * @param      subpath  The subpath or NULL (if not)
 *
 * @return     path to package + (optional subpath)
 */
t_string* py_get_path_to_package(t_class* c, const char* subpath)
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

    object_free(external_path);

    result = string_new((char*)package_folder);

    if (subpath != NULL) {
        string_append(result, subpath);
    }

    return result;
}


/**
 * @brief Searches the Max filesystem context for a file given by a symbol
 *
 * @param x pointer to object struct
 * @param s symbol to be searched
 * @return t_max_err
 *
 * If successful, this function will set `x->editor.code_filepath` with
 * the Max readable path of the found file.
 */
t_max_err py_locate_path_from_symbol(t_py* x, t_symbol* s)
{
    t_max_err ret = MAX_ERR_NONE;

    if (s == gensym("")) {
        x->editor.code_filename[0] = 0;

        if (open_dialog(x->editor.code_filename, &x->editor.code_path,
                        &x->editor.code_outtype, &x->editor.code_filetype, 1)) {
                /* non-zero: cancelled */
                ret = MAX_ERR_GENERIC;
                goto finally;
        }
    } else {

        strncpy_zero(x->editor.code_filename, s->s_name, MAX_PATH_CHARS);

        if (locatefile_extended(x->editor.code_filename, &x->editor.code_path,
                                &x->editor.code_outtype, &x->editor.code_filetype, 1)) {
            // nozero: not found
            py_error(x, "file not found: %s", s->s_name);
            ret = MAX_ERR_GENERIC;
            goto finally;
        } else {
            x->editor.code_pathname[0] = 0;
            ret = path_toabsolutesystempath(x->editor.code_path, x->editor.code_filename,
                                            x->editor.code_pathname);
            if (ret != MAX_ERR_NONE) {
                py_error(x, "failed to convert '%s' to absolute path", s->s_name);
                goto finally;
            }
        }

        // success: set attribute from pathname symbol
        x->editor.code_filepath = gensym(x->editor.code_pathname);
        assert(ret == MAX_ERR_NONE);
    }

finally:
    return ret;
}


/**
 * @brief Update the dict with the filepath and autoload option.
 *
 * @param x pointer to object struct
 * @param dict pointer to dict instance
 */
void py_appendtodict(t_py* x, t_dictionary* dict)
{
    if (dict) {
        dictionary_appendsym(dict, gensym("file"), x->editor.code_filepath);
        dictionary_appendlong(dict, gensym("autoload"), x->editor.autoload);
    }
}


/**
 * @brief      replace part of a target string with another string
 *
 * @param      s     target string
 * @param      old   substring to be replaced
 * @param      new   replacement string
 *
 * @return     a new string with replaced strings
 *
 * NOTE: Must free the result if result is non-NULL.
 *
 */
char* str_replace(const char* s, const char* old, const char* new)
{
    char* result;
    int i = 0;
    int cnt = 0;
    size_t new_len = strlen(new);
    size_t old_len = strlen(old);

    // Counting the number of times old word occurs in the string
    for (i = 0; s[i] != '\0'; i++) {
        if (strstr(&s[i], old) == &s[i]) {
            cnt++;

            // Jumping to index after the old word.
            i += old_len - 1;
        }
    }

    // Making new string of enough length
    size_t maxlen = (i + cnt * (new_len - old_len)) + 1;
    result = (char*)sysmem_newptr(maxlen);

    i = 0;
    while (*s) {
        // compare the substring with the result
        if (strstr(s, old) == s) {
            strncpy_zero(&result[i], new, maxlen);
            i += new_len;
            s += old_len;
        } else {
            result[i++] = *s++;
        }
    }

    result[i] = '\0';
    return result;
}


/*--------------------------------------------------------------------------*/
/* Documentation */

/**
 * @brief Sets tool tips for external object inlets.
 *
 * @param x object instance
 * @param b not used (historical)
 * @param io can be 0 (ASSIST_INLET) or 1 (ASSIST_OUTLET) 
 *           of type t_assist_function enum
 * @param idx index of inlet or outlet
 * @param s destination string buffer of max length ASSIST_MAX_STRING_LEN
 */
void py_assist(t_py* x, void* b, long io, long idx, char* s)
{
    /* Document inlet functions */
    if (io == ASSIST_INLET) {
        switch (idx) {
        case I_INPUT:
            snprintf_zero(s, ASSIST_MAX_STRING_LEN, "%ld: input", idx);
            break;
        }
    } 

    /* Document outlet functions */
    else if (io == ASSIST_OUTLET) {
        switch (idx) {
        case O_OUTPUT:
            snprintf_zero(s, ASSIST_MAX_STRING_LEN, "%ld: output", idx);
            break;
        case O_FAILURE:
            snprintf_zero(s, ASSIST_MAX_STRING_LEN, "%ld: (bang) failure", idx);
            break;
        case O_SUCCESS:
            snprintf_zero(s, ASSIST_MAX_STRING_LEN, "%ld: (bang) success", idx);
            break;
        }
    }
}


/**
 * @brief Output global object count.
 *
 * @param x pointer to object struct.
 */
void py_count(t_py* x) {
    // read current object count atomically
    atomic_long current_count = py_global_obj_count;
    outlet_int(x->p_outlet_left, current_count);
}


/**
 * @brief      join parent path to child subpath
 *
 * @param[out] destination  output destination path
 * @param[in]  path1        parent path
 * @param[in]  path2        child subpath
 */
void path_join(char* destination, const char* path1, const char* path2)
{
    if (path1 == NULL && path2 == NULL) {
        strncpy_zero(destination, "", MAX_PATH_CHARS);
    } else if (path2 == NULL || strlen(path2) == 0) {
        strncpy_zero(destination, path1, MAX_PATH_CHARS);
    } else if (path1 == NULL || strlen(path1) == 0) {
        strncpy_zero(destination, path2, MAX_PATH_CHARS);
    } else {
        char directory_separator[] = "/";
#ifdef WIN32
        directory_separator[0] = '\\';
#endif
        int append_directory_separator = path1[strlen(path1) - 1] != directory_separator[0];
        strncpy_zero(destination, path1, MAX_PATH_CHARS);
        if (append_directory_separator) {
            strncat_zero(destination, directory_separator, MAX_PATH_CHARS);
        }
        strncat_zero(destination, path2, MAX_PATH_CHARS);
    }
}


/**
 * @brief  Displays metadata about the external
 *
 * @param  x     pointer to object struct.
 */
void py_metadata(t_py* x)
{
    char output_path[MAX_PATH_CHARS];

    short supportpath_id = path_getsupportpath();
    short tempfolder_id = path_tempfolder();
    short desktopfolder_id = path_desktopfolder();
    short userdocfolder_id = path_userdocfolder();
    short usermaxfolder_id = path_usermaxfolder();
    short defaultpath_id = path_getdefault();

    // patcher info
    t_object* patcher;

    object_obex_lookup(x, gensym("#P"), &patcher);
    post("this patcher is at address %lx", patcher);
    t_symbol* name = object_attr_getsym(patcher, gensym("name"));
    t_symbol* path = object_attr_getsym(patcher, gensym("filepath"));
    post("patcher.name: %s", name->s_name);
    post("patcher.path: %s", path->s_name);

    // path info

    path_toabsolutesystempath(supportpath_id, "", output_path);
    post("supportpath: %s", output_path);

    path_toabsolutesystempath(tempfolder_id, "", output_path);
    post("tempfolder: %s", output_path);

    path_toabsolutesystempath(desktopfolder_id, "", output_path);
    post("desktopfolder: %s", output_path);

    path_toabsolutesystempath(userdocfolder_id, "", output_path);
    post("userdocfolder: %s", output_path);

    path_toabsolutesystempath(usermaxfolder_id, "", output_path);
    post("usermaxfolder: %s", output_path);

    path_toabsolutesystempath(defaultpath_id, "", output_path);
    post("defaultpath: %s", output_path);

    t_string* external_str = py_get_path_to_external(py_class, NULL);
    const char* external_path = string_getptr(external_str);

    post("externalpath: %s", external_path);

    // test new path finding
    char package_path[MAX_PATH_CHARS];
    char package_externals_path[MAX_PATH_CHARS];
    char external_name[MAX_PATH_CHARS];
    char externals_folder[MAX_PATH_CHARS];

    path_splitnames(external_path, package_externals_path, external_name);
    post("package_externals_path: %s", package_externals_path);
    post("external_name: %s", external_name);

    path_splitnames(package_externals_path, package_path, externals_folder);
    post("package_path: %s", package_path);
    post("externals_folder: %s", externals_folder);

    // package mode
    const char* support_python_path = "support/python" PY_VER;

    char external_contents_path[MAX_PATH_CHARS];
    char external_resources_path[MAX_PATH_CHARS];
    char python_path[MAX_PATH_CHARS];

    path_join(external_contents_path, external_path, "Contents");
    path_join(external_resources_path, external_contents_path, "Resources");
    path_join(python_path, package_path, support_python_path);

    post("external_resources_path: %s", external_resources_path);
    post("python_path: %s", python_path);

    object_free(external_str);
}

/*--------------------------------------------------------------------------*/
/* Side-effects */

/**
 * @brief Release the GIL, if this thread holds it, before calling other Max objects.
 *
 * A downstream object can wait on a thread that needs the GIL: holding it deadlocks both.
 * Do not touch Python objects until py_gil_attach.
 *
 * @return the detached thread state for py_gil_attach, or NULL
 */
static PyThreadState* py_gil_detach(void)
{
    return (Py_IsInitialized() && PyGILState_Check()) ? PyEval_SaveThread() : NULL;
}

/** @brief Retake the GIL released by py_gil_detach. */
static void py_gil_attach(PyThreadState* tstate)
{
    if (tstate) {
        PyEval_RestoreThread(tstate);
    }
}

/**
 * @brief Output bang from left outlet.
 *
 * @param x pointer to object struct.
 */
void py_bang(t_py* x)
{
    // just a passthrough: bang out the left outlet; api calls it with the GIL held
    PyThreadState* tstate = py_gil_detach();
    if (x->p_outlet_left) { // not while the script of a [py_ext] loads
        outlet_bang(x->p_outlet_left);
    }
    py_gil_attach(tstate);
}

/**
 * @brief Output bang from right outlet.
 *
 * @param x pointer to object struct.
 */
void py_bang_success(t_py* x)
{
    PyThreadState* tstate = py_gil_detach();
    if (x->p_outlet_right) { // not in [py_ext]
        outlet_bang(x->p_outlet_right);
    }
    py_gil_attach(tstate);
}

/**
 * @brief Output bang from middle outlet.
 *
 * @param x pointer to object struct.
 */
void py_bang_failure(t_py* x)
{
    PyThreadState* tstate = py_gil_detach();
    if (x->p_outlet_middle) { // not in [py_ext]
        outlet_bang(x->p_outlet_middle);
    }
    py_gil_attach(tstate);
}

/*--------------------------------------------------------------------------*/
/* Time-based */

/**
 * @brief Schedule a python function call
 *
 * @param x pointer to object struct
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_sched(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    t_max_err ret = 0;

    // schedule a python call
    // [sched <time> func arg1 arg2 ... argN]
    double time = 0.0;

    if (argc < 2) {
        py_error(x, "scheduler requires at least 2 arguments");
        goto error;
    }

    if ((argv + 0)->a_type != A_FLOAT) {
        py_error(x, "scheduler first argument must be float time in milliseconds");
        goto error;
    }

    // argv+0 is the object name to send to
    time = atom_getfloat(argv);
    if (time < 0.0) {
        py_error(x, "scheduling time must not be negative");
        goto error;
    }

    // atom after the name of the time
    if ((argv + 1)->a_type != A_SYM) {
        py_error(x, "scheduler second argument must be callable name");
        goto error;
    }

    // address the minimum case: e.g a bang
    argc = argc - 1;
    argv = argv + 1;

    // success
    // reset it
    if (x->scheduler.sched_data != NULL) {
        object_free(x->scheduler.sched_data);
        x->scheduler.sched_data = NULL;
    }

    x->scheduler.sched_data = atomarray_new(argc, argv);
    if (x->scheduler.sched_data == NULL) {
        py_error(x, "scheduler data not found");
        goto error;
    }
    clock_fdelay(x->scheduler.clock, time);
    ret = MAX_ERR_NONE;
    goto finally;

error:
    py_error(x, "failed to schedule call");
    ret = MAX_ERR_GENERIC;

finally:
    return ret;
}

/**
 * @brief Wraps a scheduled python function call.
 *
 * @param x pointer to object struct
 * @return t_max_err error code
 */
t_max_err py_task(t_py* x)
{
    double time;
    long argc = 0;
    t_atom* argv = NULL;

    clock_getftime(&time);
    // also scheduler_gettime(&time);
    t_max_err err = atomarray_getatoms(x->scheduler.sched_data, &argc, &argv);
    if (err != MAX_ERR_NONE) {
        py_error(x, "failed to initialize argument array");
        return MAX_ERR_GENERIC;
    }
    py_debug(x, "%lx instance is executing at time %.2f", x, time);
    return py_call(x, gensym(""), argc, argv); // py_call bangs its own result
}


/*--------------------------------------------------------------------------*/
/* Handlers */

/**
 * @brief Generic python error handler
 *
 * @param x pointer to object struct
 * @param fmt format string
 * @param ... other args
 *
 */
void py_handle_error(t_py* x, char* fmt, ...)
{
    if (!PyErr_Occurred()) { // borrowed 
        return;
    }

    char msg[PY_MAX_ELEMS];

    va_list va;
    va_start(va, fmt);
    vsnprintf(msg, PY_MAX_ELEMS, fmt, va);
    va_end(va);

    // get error info
    PyObject *ptype = NULL;
    PyObject *pvalue = NULL;
    PyObject *ptraceback = NULL;
    PyErr_Fetch(&ptype, &pvalue, &ptraceback);
    PyErr_NormalizeException(&ptype, &pvalue, &ptraceback);
    Py_XDECREF(ptype);

    // pvalue_str points into pvalue_pstr: keep it alive until after logging
    PyObject* pvalue_pstr = pvalue ? PyObject_Repr(pvalue) : NULL;
    const char* pvalue_str = pvalue_pstr ? PyUnicode_AsUTF8(pvalue_pstr) : NULL;
    if (pvalue_str == NULL) {
        PyErr_Clear(); // the repr itself failed
        pvalue_str = "<unprintable exception>";
    }

    object_error((t_object*)x, "[ERROR] (%s) %s: %s", x->obj.name->s_name, msg,
                 pvalue_str);
    Py_XDECREF(pvalue_pstr);
    Py_XDECREF(pvalue);
    Py_XDECREF(ptraceback);
}


/**
 * @brief Handler to output python float as max float
 *
 * @param x pointer to object struct
 * @param pfloat python float
 * @return t_max_err error code
 *
 */
t_max_err py_handle_float_output(t_py* x, PyObject* pfloat)
{
    if (pfloat == NULL) {
        goto error;
    }

    if (PyFloat_Check(pfloat)) {
        double float_result = PyFloat_AsDouble(pfloat);
        if (PyErr_Occurred()) {
            goto error;
        }

        PyThreadState* tstate = py_gil_detach();
        outlet_float(x->p_outlet_left, float_result);
        py_gil_attach(tstate);
        py_bang_success(x);
    }
    Py_XDECREF(pfloat);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "failed to handle float output");
    Py_XDECREF(pfloat);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Handler to output python long as max int
 *
 * @param x pointer to object struct
 * @param plong python long
 * @return t_max_err error code
 */
t_max_err py_handle_long_output(t_py* x, PyObject* plong)
{
    if (plong == NULL) {
        goto error;
    }

    if (PyLong_Check(plong)) {
        t_atom_long long_result = PyLong_AsLongLong(plong); // long is 32-bit on windows
        if (PyErr_Occurred()) {
            goto error;
        }

        PyThreadState* tstate = py_gil_detach();
        outlet_int(x->p_outlet_left, long_result);
        py_gil_attach(tstate);
        py_bang_success(x);
    }

    Py_XDECREF(plong);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "failed to handle long output");
    Py_XDECREF(plong);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Handler to output python string as max symbol
 *
 * @param x pointer to object struct
 * @param pstring python string
 * @return t_max_err error code
 */
t_max_err py_handle_string_output(t_py* x, PyObject* pstring)
{
    if (pstring == NULL) {
        goto error;
    }

    if (PyUnicode_Check(pstring)) {
        const char* unicode_result = PyUnicode_AsUTF8(pstring);
        if (unicode_result == NULL) {
            goto error;
        }
        t_symbol* sym = gensym(unicode_result); // reads pstring: needs the GIL
        PyThreadState* tstate = py_gil_detach();
        outlet_anything(x->p_outlet_left, sym, 0, NIL);
        py_gil_attach(tstate);
        py_bang_success(x);
    }

    Py_XDECREF(pstring);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "failed to handle string output");
    Py_XDECREF(pstring);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Handler to output python list as max list
 *
 * @param x pointer to object struct
 * @param plist python list
 * @return t_max_err error code
 */
t_max_err py_handle_list_output(t_py* x, PyObject* plist)
{
    if (plist == NULL) {
        goto error;
    }

    if (PySequence_Check(plist) && !PyUnicode_Check(plist)
        && !PyBytes_Check(plist) && !PyByteArray_Check(plist)) {
        PyObject* iter = NULL;
        PyObject* item = NULL;
        long i = 0;

        t_atom atoms_static[PY_MAX_ELEMS];
        t_atom* atoms = NULL;
        int failed = 0;

        Py_ssize_t seq_size = PySequence_Length(plist);
        py_debug(x, "seq_size: %ld", (long)seq_size);

        if (seq_size < 0) {
            goto error;
        }

        if (seq_size == 0) {
            py_error(x, "cannot convert empty Python list to atoms");
            goto error;
        }

        if ((iter = PyObject_GetIter(plist)) == NULL) {
            goto error;
        }

        // __iter__ can yield more items than __len__ reports: bound writes by capacity
        long capacity = seq_size > PY_MAX_ELEMS ? (long)seq_size + 1 : PY_MAX_ELEMS;
        atoms = atom_dynamic_start(atoms_static, PY_MAX_ELEMS, capacity);

        while (!failed && (item = PyIter_Next(iter)) != NULL) {
            if (i >= capacity) {
                py_error(x, "sequence yielded more items than its length");
                failed = 1;
            } else if (PyLong_Check(item)) {
                t_atom_long long_item = PyLong_AsLongLong(item);
                if (long_item == -1 && PyErr_Occurred()) {
                    failed = 1;
                } else {
                    atom_setlong(atoms + i, long_item);
                    i++;
                }
            } else if (PyFloat_Check(item)) {
                double float_item = PyFloat_AsDouble(item);
                if (float_item == -1.0 && PyErr_Occurred()) {
                    failed = 1;
                } else {
                    atom_setfloat(atoms + i, float_item);
                    i++;
                }
            } else if (PyUnicode_Check(item)) {
                const char* unicode_item = PyUnicode_AsUTF8(item);
                if (unicode_item == NULL) {
                    failed = 1;
                } else {
                    atom_setsym(atoms + i, gensym(unicode_item));
                    i++;
                }
            }
            Py_DECREF(item);
        }
        Py_DECREF(iter);

        if (failed || PyErr_Occurred()) {
            atom_dynamic_end(atoms_static, atoms);
            goto error;
        }

        PyThreadState* tstate = py_gil_detach();
        outlet_list(x->p_outlet_left, NULL, i, atoms);
        py_gil_attach(tstate);
        atom_dynamic_end(atoms_static, atoms);
        py_bang_success(x);
    }

    Py_XDECREF(plist);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "failed to handle list output");
    Py_XDECREF(plist);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Handler to output python dict as max list
 *
 * @param x pointer to object struct
 * @param pdict python dict
 * @return t_max_err error code
 */
t_max_err py_handle_dict_output(t_py* x, PyObject* pdict)
{
    PyObject* pfun = NULL;
    PyObject* pval = NULL;

    if (pdict == NULL) {
        goto error;
    }

    if (PyDict_Check(pdict)) {

        // depends on definition in py_prelude.h
        pfun = PyDict_GetItemString(x->python.globals, "dict_to_list"); // borrowed
        if (pfun == NULL) {
            py_error(x, "failed to retrieve 'dict_to_list' function from globals");
            goto error;
        }

        pval = PyObject_CallFunctionObjArgs(pfun, pdict, NULL); // new
        if (pval == NULL) {
            py_error(x, "'dict_to_list' function call failed to retrieve result");
            goto error;
        }

        if (PyList_Check(pval)) {           // expecting a python list
            Py_DECREF(pdict);
            return py_handle_list_output(x, pval); // decrefs pval, bangs result
        }

        py_error(x, "expected list output, got different type");
        goto error;
    }

error:
    py_handle_error(x, "failed to handle dictionary output");
    Py_XDECREF(pval);
    Py_XDECREF(pdict);
    // fail bang
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Generic handler to output arbitrarily-typed python object as max
 * object
 *
 * @param x pointer to object struct
 * @param pval python object
 * @return t_max_err error code
 */
t_max_err py_handle_output(t_py* x, PyObject* pval)
{
    if (pval == NULL) {
        py_error(x, "cannot handle NULL Python value");
        return MAX_ERR_GENERIC;
    }
    if (!x->p_outlet_left) {
        py_error(x, "no outlets yet: use them after __init__");
        Py_DECREF(pval);
        return MAX_ERR_GENERIC;
    }

    if (pval == Py_None) {
        /* not an error */
        Py_DECREF(pval);
        return MAX_ERR_NONE;
    }

    if (PyFloat_Check(pval)) {
        return py_handle_float_output(x, pval);
    }

    if (PyLong_Check(pval)) {
        return py_handle_long_output(x, pval);
    }

    if (PyUnicode_Check(pval)) {
        return py_handle_string_output(x, pval);
    }

    if (PySequence_Check(pval) && !PyBytes_Check(pval)
             && !PyByteArray_Check(pval)) {
        return py_handle_list_output(x, pval);
    }

    if (PyDict_Check(pval)) {
        return py_handle_dict_output(x, pval);
    }

    if (PyFunction_Check(pval)) {
        t_max_err err = py_func_to_pyobj(x, "sig", pval); // borrows pval
        Py_DECREF(pval);
        return err;
    }

    // try to convert it repr(pval) string
    PyObject * rep = PyObject_Repr(pval);
    Py_CLEAR(pval);

    if (rep != NULL ) {
        return py_handle_string_output(x, rep);
    }

    py_handle_error(x, "cannot handle this Python value type");
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Output a python call result and bang exactly once.
 *
 * @param x pointer to object struct
 * @param pval python object: reference is consumed
 * @return t_max_err error code
 *
 * py_handle_output bangs success or failure, except for None.
 */
static t_max_err py_handle_call_result(t_py* x, PyObject* pval)
{
    if (pval == Py_None) {
        Py_DECREF(pval);
        py_bang_success(x);
        return MAX_ERR_NONE;
    }
    if (!PyUnicode_Check(pval)) {
        return py_handle_output(x, pval);
    }
    // special case strings, which will cause crash if handled
    // out of this methods's scope. (huge PITA to debug!)
    const char* unicode_result = PyUnicode_AsUTF8(pval);
    if (unicode_result == NULL) {
        py_handle_error(x, "failed to convert result to utf-8");
        Py_DECREF(pval);
        py_bang_failure(x);
        return MAX_ERR_GENERIC;
    }
    t_symbol* sym = gensym(unicode_result); // reads pval: needs the GIL
    PyThreadState* tstate = py_gil_detach();
    outlet_anything(x->p_outlet_left, sym, 0, NIL);
    py_gil_attach(tstate);
    Py_DECREF(pval);
    py_bang_success(x);
    return MAX_ERR_NONE;
}

/*--------------------------------------------------------------------------*/
/* Translators */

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
        py_error(x, "failed to create empty Python list");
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
            PyObject* p_long = PyLong_FromLongLong(atom_getlong(argv + i));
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
            py_debug(x, "cannot process unknown type");
            break;
        }
    }
    return plist;

error:
    py_error(x, "failed to convert atoms to Python list");
    Py_XDECREF(plist);
    return NULL;
}

/*--------------------------------------------------------------------------*/
/* Core Methods */

/**
 * @brief Import a python module
 *
 * @param x pointer to object structure
 * @param s symbol of module to be imported
 * @return t_max_err error code
 */
/**
 * @brief Check if a module is safe to import
 *
 * @param module_name name of the module to check
 * @return t_bool true if module is safe, false otherwise
 */
static t_bool py_is_module_safe(const char* module_name)
{
    if (!module_name) return false;

    // Check if module is in safe list
    for (int i = 0; PY_SAFE_MODULES[i]; i++) {
        if (strcmp(module_name, PY_SAFE_MODULES[i]) == 0) {
            return true;
        }
    }

    // Always allow api module
    if (strcmp(module_name, "api") == 0) {
        return true;
    }

    return false;
}

/**
 * @brief Check if a module is explicitly unsafe
 *
 * @param module_name name of the module to check
 * @return t_bool true if module is unsafe, false otherwise
 */
static t_bool py_is_module_unsafe(const char* module_name)
{
    if (!module_name) return false;

    // Check if module is in unsafe list
    for (int i = 0; PY_UNSAFE_MODULES[i]; i++) {
        if (strcmp(module_name, PY_UNSAFE_MODULES[i]) == 0) {
            return true;
        }
    }

    return false;
}

t_max_err py_import(t_py* x, t_symbol* s)
{
    if (s == gensym("")) {
        return MAX_ERR_NONE;
    }

    if (x->security.restrict_imports) {
        const char* module_name = s->s_name;

        // Check if module is explicitly unsafe
        if (py_is_module_unsafe(module_name)) {
            py_error(x, "module '%s' is not allowed (unsafe module)", module_name);
            return MAX_ERR_GENERIC;
        }

        // Check if module is in safe list
        if (!py_is_module_safe(module_name)) {
            py_error(x, "module '%s' is not allowed (not in safe module list)", module_name);
            return MAX_ERR_GENERIC;
        }
    }

    py_scope scope;
    py_begin(x, &scope);

    PyObject* x_module = PyImport_ImportModule(s->s_name); // new
    if (x_module == NULL) {
        goto error;
    }
    int res = PyDict_SetItemString(x->python.globals, s->s_name, x_module);
    Py_DECREF(x_module);
    if (res != 0) {
        goto error;
    }
    py_end(&scope);
    py_bang_success(x);
    py_debug(x, "imported: %s", s->s_name);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "failed to import module '%s'", s->s_name);
    py_end(&scope);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Run the user's imported .py files again: py_reload.h
 *
 * @param x pointer to object struct
 */
static void py_reload(t_py* x)
{
    py_scope scope;
    py_begin(x, &scope);

    PyObject* names = NULL;
    PyObject* globals = PyDict_New();
    if (globals && PyDict_SetItemString(globals, "__builtins__", PyEval_GetBuiltins()) == 0) {
        PyObject* res = PyRun_String(PY_RELOAD_CODE, Py_file_input, globals, globals);
        Py_XDECREF(res);
        if (res) {
            names = PyObject_CallNoArgs(PyDict_GetItemString(globals, "reload"));
        }
    }
    const char* text = names ? PyUnicode_AsUTF8(names) : NULL;
    if (text) {
        object_post((t_object*)x, "reloaded: %s", *text ? text : "no modules");
    } else {
        py_handle_error(x, "reload failed");
    }
    Py_XDECREF(names);
    Py_XDECREF(globals);
    py_end(&scope);
    if (text) {
        py_bang_success(x);
    } else {
        py_bang_failure(x);
    }
}

/* Max quits: run the atexit handlers, which Py_FinalizeEx would have run. */
static void py_quit(void* unused)
{
    if (!Py_IsInitialized()) {
        return;
    }
    PyGILState_STATE gstate = PyGILState_Ensure();
    PyObject* atexit = PyImport_ImportModule("atexit");
    PyObject* res = atexit ? PyObject_CallMethod(atexit, "_run_exitfuncs", NULL) : NULL;
    Py_XDECREF(res);
    Py_XDECREF(atexit);
    PyErr_Clear();
    PyGILState_Release(gstate);
}

/**
 * @brief Return the code text of a message's arguments.
 *
 * One symbol is used verbatim, as py_code sends it. Anything else, such as
 * `eval 1` or `eval x + 1`, is all atoms joined with spaces.
 *
 * @param owned set to the text to free with sysmem_freeptr, or NULL
 * @return the code, or NULL if conversion failed
 */
static const char* py_code_text(long argc, t_atom* argv, char** owned)
{
    *owned = NULL;
    if (argc == 1 && atom_gettype(argv) == A_SYM) {
        return atom_getsym(argv)->s_name;
    }
    long size = 0;
    long flags = OBEX_UTIL_ATOM_GETTEXT_SYM_NO_QUOTE | OBEX_UTIL_ATOM_GETTEXT_NOESCAPE
               | OBEX_UTIL_ATOM_GETTEXT_NUM_HI_RES;
    if (atom_gettext(argc, argv, &size, owned, flags) != MAX_ERR_NONE || *owned == NULL) {
        if (*owned) {
            sysmem_freeptr(*owned);
            *owned = NULL;
        }
        return NULL;
    }
    return *owned;
}

/**
 * @brief Evaluate the message arguments as a python expression
 *
 * @param x pointer to object structure
 * @param s symbol of object to be evaluated
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_eval(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    if (argc < 1) {
        py_error(x, "eval needs an expression");
        py_bang_failure(x);
        return MAX_ERR_GENERIC;
    }

    py_scope scope;
    py_begin(x, &scope);

    char* owned = NULL;
    const char* py_argv = py_code_text(argc, argv, &owned);
    PyObject* pval = NULL;
    if (py_argv == NULL) {
        py_error(x, "eval failed to convert its arguments to text");
        goto error;
    }
    py_debug(x, "%s %s", s->s_name, py_argv);

    // Input validation
    if (py_validate_code(x, py_argv) != MAX_ERR_NONE) {
        py_error(x, "eval input failed security validation");
        goto error;
    }

    pval = py_safe_run_string(x, py_argv, Py_eval_input);

    if (pval != NULL) {
        py_handle_output(x, pval);
        py_end(&scope);
        if (owned) {
            sysmem_freeptr(owned);
        }
        return MAX_ERR_NONE;
    }
    py_handle_error(x, "failed to evaluate: %s", py_argv);

error:
    py_end(&scope);
    if (owned) {
        sysmem_freeptr(owned);
    }
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Execute the message arguments as one to many lines of python code
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_exec(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    if (argc < 1) {
        py_error(x, "exec needs code to run");
        py_bang_failure(x);
        return MAX_ERR_GENERIC;
    }

    py_scope scope;
    py_begin(x, &scope);

    char* owned = NULL;
    const char* py_argv = NULL;
    PyObject* pval = NULL;

    py_argv = py_code_text(argc, argv, &owned);
    if (py_argv == NULL) {
        py_error(x, "exec failed to convert its arguments to text");
        py_argv = "";
        goto error;
    }

    // Input validation
    if (py_validate_code(x, py_argv) != MAX_ERR_NONE) {
        py_error(x, "exec input failed security validation");
        goto error;
    }

    pval = py_safe_run_string(x, py_argv, Py_file_input);
    if (pval == NULL) {
        goto error;
    }
    Py_DECREF(pval);
    py_end(&scope);

    py_bang_success(x);
    py_debug(x, "exec %s", py_argv);
    if (owned) {
        sysmem_freeptr(owned);
    }
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "failed to execute: %s", py_argv);
    Py_XDECREF(pval);
    py_end(&scope);
    if (owned) {
        sysmem_freeptr(owned);
    }
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Execute contents of a file (filename obtained from symbol) as python
 * code
 *
 * @param x pointer to object structure
 * @param s symbol
 * @return t_max_err error code
 */
t_max_err py_execfile(t_py* x, t_symbol* s)
{
    py_scope scope;
    py_begin(x, &scope);

    PyObject* pval = NULL;
    FILE* fhandle = NULL;

    if (s != gensym("")) {
        // set x->editor.code_filepath
        t_max_err err = py_locate_path_from_symbol(x, s);
        if (err != MAX_ERR_NONE) {
            py_error(x, "failed to locate path from symbol");
            goto error;
        }
    }

    if (x->editor.code_filepath == gensym("")) {
        py_error(x, "failed to set file path");
        goto error;
    }

    // assume x->editor.code_filepath has be been set without errors

    py_debug(x, "pathname: %s", x->editor.code_filepath->s_name);
    fhandle = fopen(x->editor.code_filepath->s_name, "r");

    if (fhandle == NULL) {
        py_error(x, "failed to open file");
        goto error;
    }

    pval = PyRun_File(fhandle, x->editor.code_filepath->s_name, Py_file_input,
                      x->python.globals, x->python.globals);
    if (pval == NULL) {
        fclose(fhandle);
        goto error;
    }

    // success cleanup
    fclose(fhandle);
    Py_DECREF(pval);
    py_end(&scope);
    py_bang_success(x);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "failed to execute file");
    Py_XDECREF(pval);
    py_end(&scope);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/*--------------------------------------------------------------------------*/
/* Cache Methods */

/**
 * @brief Execute and cache the message arguments as one to many lines of python code
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_cache(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    if (argc < 1) {
        py_error(x, "cache needs code to run");
        py_bang_failure(x);
        return MAX_ERR_GENERIC;
    }

    py_scope scope;
    py_begin(x, &scope);

    char* owned = NULL;
    const char* py_argv = NULL;
    PyObject* pval = NULL;

    py_argv = py_code_text(argc, argv, &owned);
    if (py_argv == NULL) {
        py_error(x, "cache failed to convert its arguments to text");
        py_argv = "";
        goto error;
    }

    // try to add function to cache if it looks like a python function
    psc_validate_result_t validate_result = psc_check_is_python_function(
        x->python.cache, py_argv);

    if (validate_result == PSC_VALIDATE_SUCCESS) {
        psc_result_t cache_result = psc_add_function(
            x->python.cache, py_argv, "<pyfunc>");

        if (cache_result == PSC_SUCCESS) {
            py_debug(x, "cached function");
        } else {
            py_error(x, "Failed to cache function, error code: %d", cache_result);
            if (x->python.cache->state.last_validation_error[0] != '\0') {
                py_error(x, "Validation error: %s",
                         x->python.cache->state.last_validation_error);
            }
        }
    } else {
        py_error(x, "Function validation failed, code: %d", validate_result);
        if (x->python.cache->state.last_validation_error[0] != '\0') {
            py_error(x, "Validation error: %s",
                     x->python.cache->state.last_validation_error);
        }
    }

    // Input validation
    if (py_validate_code(x, py_argv) != MAX_ERR_NONE) {
        py_error(x, "exec input failed security validation");
        goto error;
    }

    pval = py_safe_run_string(x, py_argv, Py_file_input);
    if (pval == NULL) {
        goto error;
    }
    Py_DECREF(pval);
    py_end(&scope);

    py_bang_success(x);
    py_debug(x, "exec %s", py_argv);
    if (owned) {
        sysmem_freeptr(owned);
    }
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "failed to execute: %s", py_argv);
    Py_XDECREF(pval);
    py_end(&scope);
    if (owned) {
        sysmem_freeptr(owned);
    }
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Execute and cache contents of a file (filename obtained from symbol) as python
 * code
 *
 * @param x pointer to object structure
 * @param s symbol
 * @return t_max_err error code
 */
t_max_err py_cachefile(t_py* x, t_symbol* s)
{
    py_scope scope;
    py_begin(x, &scope);

    PyObject* pval = NULL;
    FILE* fhandle = NULL;

    if (s != gensym("")) {
        // set x->editor.code_filepath
        t_max_err err = py_locate_path_from_symbol(x, s);
        if (err != MAX_ERR_NONE) {
            py_error(x, "failed to locate path from symbol");
            goto error;
        }
    }

    if (x->editor.code_filepath == gensym("")) {
        py_error(x, "failed to set file path");
        goto error;
    }

    // assume x->editor.code_filepath has be been set without errors

    py_debug(x, "pathname: %s", x->editor.code_filepath->s_name);
    fhandle = fopen(x->editor.code_filepath->s_name, "r");

    if (fhandle == NULL) {
        py_error(x, "failed to open file");
        goto error;
    }

    pval = PyRun_File(fhandle, x->editor.code_filepath->s_name, Py_file_input,
                      x->python.globals, x->python.globals);

    fclose(fhandle);

    if (pval == NULL) {
        goto error;
    }

    // Try to cache any function definitions from the file
    // Read the file content to scan for functions
    FILE* scan_fhandle = fopen(x->editor.code_filepath->s_name, "r");
    if (scan_fhandle != NULL) {
        fseek(scan_fhandle, 0, SEEK_END);
        long file_size = ftell(scan_fhandle);
        fseek(scan_fhandle, 0, SEEK_SET);

        if (file_size > 0 && file_size < PSC_MAX_SOURCE_LENGTH) {
            char* file_content = (char*)malloc(file_size + 1);
            if (file_content != NULL) {
                size_t read_size = fread(file_content, 1, file_size, scan_fhandle);
                file_content[read_size] = '\0';

                // Cache all top-level functions from the file
                int cached_count = psc_add_functions_from_executed_code(
                    x->python.cache, file_content, x->python.globals,
                    x->editor.code_filepath->s_name);

                if (cached_count > 0) {
                    py_debug(x, "cached %d function(s) from file: %s",
                            cached_count, x->editor.code_filepath->s_name);
                } else {
                    py_debug(x, "no functions found to cache in file: %s",
                            x->editor.code_filepath->s_name);
                }

                free(file_content);
            }
        }
        fclose(scan_fhandle);
    }

    // success cleanup
    Py_DECREF(pval);
    py_end(&scope);
    py_bang_success(x);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "failed to execute file");
    Py_XDECREF(pval);
    py_end(&scope);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief Clear all cached functions and reset cache statistics
 *
 * @param x pointer to object structure
 * @return t_max_err error code
 */
t_max_err py_clear_cache(t_py* x)
{
    if (!x || !x->python.cache) {
        py_error(x, "invalid cache instance");
        py_bang_failure(x);
        return MAX_ERR_GENERIC;
    }

    PyGILState_STATE gstate = PyGILState_Ensure(); // entries hold Python references
    psc_result_t result = psc_reset(x->python.cache);
    PyGILState_Release(gstate);

    if (result == PSC_SUCCESS) {
        post("cache cleared successfully");
        py_bang_success(x);
        return MAX_ERR_NONE;
    } else {
        py_error(x, "failed to clear cache, error code: %d", result);
        py_bang_failure(x);
        return MAX_ERR_GENERIC;
    }
}

/**
 * @brief Set the active cached function by name (for int/float handlers)
 *
 * @param x pointer to object structure
 * @param s symbol containing the function name
 * @return t_max_err error code
 */
t_max_err py_set_function(t_py* x, t_symbol* s)
{
    if (!x || !x->python.cache) {
        py_error(x, "invalid cache instance");
        py_bang_failure(x);
        return MAX_ERR_GENERIC;
    }

    if (!s || s == gensym("")) {
        py_error(x, "function name required");
        py_bang_failure(x);
        return MAX_ERR_GENERIC;
    }

    const char *function_name = s->s_name;
    psc_result_t result = psc_set_active_function(x->python.cache, function_name);

    if (result == PSC_SUCCESS) {
        x->python.fn = gensym(""); // the latest choice applies
        py_debug(x, "active function set to '%s'", function_name);
        py_bang_success(x);
        return MAX_ERR_NONE;
    } else {
        py_error(x, "failed to set active function to '%s', error code: %d", function_name, result);
        py_bang_failure(x);
        return MAX_ERR_GENERIC;
    }
}

/*--------------------------------------------------------------------------*/
/* Extra Methods */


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
    int res = 0;

    if (s != gensym("")) {
        py_debug(x, "s: %s", s->s_name);
    }

    // first atom in argv must be a symbol
    if (argc < 1 || argv->a_type != A_SYM) {
        py_error(x, "first argument must be a symbol");
        goto error;

    } else {
        varname = atom_getsym(argv)->s_name;
        py_debug(x, "varname: %s", varname);
    }

    list = py_atoms_to_list(x, argc, argv, 1);
    if (list == NULL) {
        py_error(x, "failed to convert atoms to Python list");
        goto error;
    }

    if (PyList_Size(list) != argc - 1) {
        py_error(x, "argument count mismatch in list conversion");
        goto error;
    } else {
        py_debug(x, "length of list: %d", PyList_Size(list));
    }

    // finally, assign list to varname in object namespace
    py_debug(x, "setting %s to list in namespace", varname);
    // following does not steal ref to list
    res = PyDict_SetItemString(x->python.globals, varname, list);
    if (res != 0) {
        py_error(x, "failed to assign variable to list");
        goto error;
    }
    // PyDict_SetItemString does NOT steal reference, so we must decrement it
    Py_DECREF(list);
    PyGILState_Release(gstate);
    py_bang_success(x);
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "failed to assign variable '%s'", s->s_name);
    Py_XDECREF(list);
    PyGILState_Release(gstate);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}


/**
 * @brief Evaluate atoms converted to a string as a Python expression.
 *
 * @param x pointer to object structure
 * @param argc atom argument count
 * @param argv atom argument vector
 * @param flags Sets the rules by which atoms are translated into text.
 *              Values are bit masked as defined by e_max_atom_gettext_flags.
 *              default: OBEX_UTIL_ATOM_GETTEXT_DEFAULT
 *
 * @return t_max_err error code
 */
t_max_err py_eval_text(t_py* x, long argc, t_atom* argv, long flags)
{
    py_scope scope;
    py_begin(x, &scope);

    long textsize = 0;
    char* text = NULL;
    int is_eval = 1;
    PyObject* co = NULL;
    PyObject* pval = NULL;

    t_max_err err = atom_gettext(argc, argv, &textsize, &text, flags);
    if (err == MAX_ERR_NONE && textsize && text) {
        py_debug(x, ">>> %s", text);
    } else {
        goto error;
    }

    char* new_text = str_replace(text, "\\", "");

    co = Py_CompileString(new_text, x->obj.name->s_name, Py_eval_input);

    if (co == NULL && PyErr_ExceptionMatches(PyExc_SyntaxError)) {
        PyErr_Clear();
        // co = Py_CompileString(new_text, x->obj.name->s_name, Py_single_input);
        co = Py_CompileString(new_text, x->obj.name->s_name, Py_file_input);
        is_eval = 0;
    }

    sysmem_freeptr(new_text);
    sysmem_freeptr(text);

    if (co == NULL) { // can be eval-co or exec-co or NULL here
        goto error;
    }

    pval = PyEval_EvalCode(co, x->python.globals, x->python.globals);
    Py_DECREF(co);
    if (pval == NULL) {
        goto error;
    }

    if (!is_eval) {
        // bang for exec-type op
        Py_DECREF(pval);
        py_end(&scope);
        py_bang_success(x);
    } else {
        py_handle_output(x, pval);
        py_end(&scope);
    }
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "Python code evaluation failed");

    // fail bang
    py_end(&scope);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}


/**
 * @brief Converts all of the atom to text and evaluate as python code.
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_code(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_eval_text(x, argc, argv, OBEX_UTIL_ATOM_GETTEXT_DEFAULT);
}

/* "x = 1" with the name of an attribute goes to its setter: run it as code. */
static int py_attr_assignment(t_py* x, const char* name, long argc, t_atom* argv)
{
    if (argc < 2 || atom_gettype(argv) != A_SYM || atom_getsym(argv) != gensym("=")) {
        return 0;
    }
    py_anything(x, gensym(name), argc, argv);
    return 1;
}

static t_max_err py_fn_set(t_py* x, t_object* attr, long argc, t_atom* argv)
{
    if (!py_attr_assignment(x, "fn", argc, argv)) {
        x->python.fn = argc ? atom_getsym(argv) : gensym("");
    }
    return MAX_ERR_NONE;
}

static t_max_err py_max_execution_time_set(t_py* x, t_object* attr, long argc, t_atom* argv)
{
    if (argc) {
        x->security.max_execution_time = (long)CLAMP(atom_getlong(argv), 0, PY_MAX_TIME_LIMIT);
    }
    return MAX_ERR_NONE;
}

/**
 * @brief Call the @fn function, or else the active cached one, with numbers
 *
 * @fn is looked up by name at each call, so it can be redefined.
 *
 * @return 0 if the object has neither, else 1
 */
static int py_call_numbers(t_py* x, long argc, t_atom* argv)
{
    t_symbol* function = x->python.fn;
    int named = function != gensym("");
    const char* name = named ? function->s_name : psc_get_last_cached_function_name(x->python.cache);
    if (!name) {
        return 0;
    }

    py_scope scope;
    py_begin(x, &scope);

    PyObject* result = NULL;
    PyObject* list = py_atoms_to_list(x, argc, argv, 0);
    PyObject* args = list ? PyList_AsTuple(list) : NULL;
    Py_XDECREF(list);
    if (args == NULL) {
        goto error;
    }

    if (named) {
        PyObject* callable = PyDict_GetItemString(x->python.globals, name); // borrowed
        if (callable == NULL) {
            py_error(x, "@fn '%s' is not defined", name);
            goto error;
        }
        Py_INCREF(callable); // it can redefine itself
        result = PyObject_Call(callable, args, NULL);
        Py_DECREF(callable);
    } else {
        int arg_count = 0;
        int has_varargs = 0;
        if (psc_get_function_signature(x->python.cache, name, &arg_count, NULL,
                                       &has_varargs, NULL) != PSC_SUCCESS) {
            py_error(x, "could not get signature for cached function '%s'", name);
            goto error;
        }
        if (arg_count != argc && !has_varargs) {
            py_error(x, "cached function '%s' expects %d args, got %ld", name, arg_count, argc);
            goto error;
        }
        result = psc_call_function(x->python.cache, name, args, NULL);
    }
    if (result == NULL) {
        goto error;
    }
    Py_DECREF(args);
    py_handle_call_result(x, result); // bangs its own result
    py_end(&scope);
    return 1;

error:
    py_handle_error(x, "could not call '%s'", name);
    Py_XDECREF(args);
    py_end(&scope);
    py_bang_failure(x);
    return 1;
}

/* An int or float alone. */
static void py_number(t_py* x, t_atom* number)
{
    if (!py_call_numbers(x, 1, number)) {
        py_error(x, "no function to call with a number: set @fn, or cache one");
        py_bang_failure(x);
    }
}

/**
 * @brief Handle an int being received.
 *
 * @param      x pointer to object structure
 * @param[in]  value int value
 */
void py_int(t_py* x, long value)
{
    t_atom a;
    atom_setlong(&a, value);
    py_number(x, &a);
}

/**
 * @brief Handle a float being received.
 *
 * @param      x pointer to object structure
 * @param[in]  value float value
 */
void py_float(t_py* x, double value)
{
    t_atom a;
    atom_setfloat(&a, value);
    py_number(x, &a);
}

/* A list of numbers goes to the function for numbers, if any. Other lists are code. */
static t_max_err py_list(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    int numbers = argc > 0;
    for (long i = 0; i < argc; i++) {
        long type = atom_gettype(argv + i);
        if (type != A_LONG && type != A_FLOAT) {
            numbers = 0;
        }
    }
    if (numbers && py_call_numbers(x, argc, argv)) {
        return MAX_ERR_NONE;
    }
    return py_anything(x, gensym("list"), argc, argv);
}


/**
 * @brief Anything method converting all atoms to text and evaluate as
 * python code.
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_anything(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    t_atom atoms_static[PY_MAX_ELEMS];
    int offset = 0;

    if (s == gensym("")) {
        return MAX_ERR_GENERIC;
    }

    // set '=' as shorthand for assign method
    if (s == gensym("=")) {
        py_assign(x, gensym(""), argc, argv);
        return MAX_ERR_NONE;
    }

    // handle quoted single symbol case
    if (argc == 0) {
        atom_setsym(atoms_static, s);
        return py_eval_text(x, 1, atoms_static,
            OBEX_UTIL_ATOM_GETTEXT_SYM_NO_QUOTE |
            OBEX_UTIL_ATOM_GETTEXT_NOESCAPE
        );
    }

    if (s != gensym("list")) {
        // if not list the symbol becomes the first atom
        offset = 1;
    }

    t_atom* atoms = atom_dynamic_start(atoms_static, PY_MAX_ELEMS, argc + offset);

    if (offset) {
        atom_setsym(atoms, s);
    }
    for (long i = 0; i < argc; i++) {
        atoms[i + offset] = argv[i];
    }

    t_max_err err = py_eval_text(x, argc + offset, atoms, OBEX_UTIL_ATOM_GETTEXT_DEFAULT);
    atom_dynamic_end(atoms_static, atoms);
    return err;
}

/*--------------------------------------------------------------------------*/
/* Generic Wrappers for Python Methods */

/**
 * @brief      Apply a pure python function to a python list
 *
 * @param      x            pointer to object structure
 * @param      pyfunc_name  python function name
 * @param      s            symbol
 * @param[in]  argc         atom argument count
 * @param      argv         atom argument vector
 *
 * @return     t_max_err error code
 */
t_max_err py_func_to_list(t_py* x, const char* pyfunc_name, t_symbol* s, long argc, t_atom* argv)
{
    py_scope scope;
    py_begin(x, &scope);

    PyObject* pyfunc = NULL;
    PyObject* plist = NULL;
    PyObject* pval = NULL;

    // convert atoms to python list
    plist = py_atoms_to_list(x, argc, argv, 0);
    if (plist == NULL) {
         py_error(x, "failed to convert atoms to list");
         goto error;
    }

    // depends on definition in py_prelude.h
    pyfunc = PyDict_GetItemString(x->python.globals, pyfunc_name);
    if (pyfunc == NULL) {
        py_error(x, "failed to retrieve Python function '%s' from globals",
                 pyfunc_name);
        goto error;
    }

    pval = PyObject_CallFunctionObjArgs(pyfunc, plist, NULL);

    if (pval == NULL) {
        goto error;
    }

    Py_DECREF(plist);

    t_max_err err = py_handle_call_result(x, pval);
    py_end(&scope);
    return err;

error:
    py_handle_error(x, "Python function '%s' call failed", pyfunc_name);
    Py_XDECREF(plist);
    Py_XDECREF(pval);
    // fail bang
    py_end(&scope);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}


/**
 * @brief      Apply a pure python function to strongly typed atoms
 *
 * @param      x            pointer to object structure
 * @param      pyfunc_name  python function name
 * @param      s            symbol
 * @param[in]  argc         atom argument count
 * @param      argv         atom argument vector
 *
 * @return     t_max_err error code
 */
t_max_err py_func_to_atoms(t_py* x, const char* pyfunc_name, t_symbol* s, long argc, t_atom* argv)
{
    py_scope scope;
    py_begin(x, &scope);

    PyObject* pyfunc = NULL;
    PyObject* plist = NULL;
    PyObject* ptuple = NULL;
    PyObject* pval = NULL;

    // convert atoms to python list
    plist = py_atoms_to_list(x, argc, argv, 0);
    if (plist == NULL) {
         py_error(x, "failed to convert atoms to list");
         goto error;
    }

    // convert list to tuple
    ptuple = PySequence_Tuple(plist);
    if (ptuple == NULL) {
         py_error(x, "failed to convert Python list to tuple");
         goto error;
    }
    Py_CLEAR(plist);

    // depends on definition in py_prelude.h
    pyfunc = PyDict_GetItemString(x->python.globals, pyfunc_name);
    if (pyfunc == NULL) {
        py_error(x, "failed to retrieve Python function '%s' from globals",
                 pyfunc_name);
        goto error;
    }

    pval = PyObject_Call(pyfunc, ptuple, NULL);

    if (pval == NULL) {
        goto error;
    }

    Py_DECREF(ptuple);
    t_max_err err = py_handle_call_result(x, pval);
    py_end(&scope);
    return err;

error:
    py_handle_error(x, "Python function '%s' call failed", pyfunc_name);
    Py_XDECREF(plist);
    Py_XDECREF(ptuple);
    Py_XDECREF(pval);
    // fail bang
    py_end(&scope);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}

/**
 * @brief      Apply a pure python function to a pyobject
 *
 * @param      x            pointer to object structure
 * @param      pyfunc_name  The pyfunc name
 * @param      obj          The object
 *
 * @return     The t maximum error.
 */
t_max_err py_func_to_pyobj(t_py* x, const char* pyfunc_name, PyObject* obj)
{
    py_scope scope;
    py_begin(x, &scope);

    PyObject* pyfunc = NULL;
    PyObject* pval = NULL;

    // depends on definition in py_prelude.h
    pyfunc = PyDict_GetItemString(x->python.globals, pyfunc_name);
    if (pyfunc == NULL) {
        py_error(x, "failed to retrieve Python function '%s' from globals",
                 pyfunc_name);
        goto error;
    }

    pval = PyObject_CallFunctionObjArgs(pyfunc, obj, NULL);

    if (pval == NULL) {
        goto error;
    }

    t_max_err err = py_handle_call_result(x, pval);
    py_end(&scope);
    return err;

error:
    py_handle_error(x, "Python function '%s' call failed", pyfunc_name);
    Py_XDECREF(pval);
    py_end(&scope);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}


/**
 * @brief      Apply a pure python function to atoms as text
 *
 * @param      x            pointer to object structure
 * @param      pyfunc_name  python function name
 * @param      s            symbol
 * @param[in]  argc         atom argument count
 * @param      argv         atom argument vector
 *
 * @return     t_max_err error code
 */
t_max_err py_func_to_text(t_py* x, const char* pyfunc_name, t_symbol* s, long argc,
                          t_atom* argv)
{
    py_scope scope;
    py_begin(x, &scope);

    long textsize = 0;
    char* text = NULL;
    PyObject* pyfunc = NULL;
    PyObject* pval = NULL;
    PyObject* pstr = NULL;

    t_max_err text_err = atom_gettext(argc, argv, &textsize, &text,
                                      OBEX_UTIL_ATOM_GETTEXT_DEFAULT);
    if (text_err != MAX_ERR_NONE || !textsize || !text) {
        py_error(x, "failed to convert atom to text");
        if (text) {
            sysmem_freeptr(text);
        }
        goto error;
    }

    pstr = PyUnicode_FromString(text);
    sysmem_freeptr(text);
    if (pstr == NULL) {
        py_error(x, "failed to convert C string to Python unicode");
        goto error;
    }

    // depends on definition in py_prelude.h
    pyfunc = PyDict_GetItemString(x->python.globals, pyfunc_name);
    if (pyfunc == NULL) {
        py_error(x, "failed to retrieve Python function '%s' from globals",
                 pyfunc_name);
        goto error;
    }

    pval = PyObject_CallFunctionObjArgs(pyfunc, pstr, NULL);

    if (pval == NULL) {
        goto error;
    }

    Py_DECREF(pstr);
    t_max_err err = py_handle_call_result(x, pval);
    py_end(&scope);
    return err;

error:
    py_handle_error(x, "Python function '%s' call failed", pyfunc_name);
    Py_XDECREF(pstr);
    Py_XDECREF(pval);
    // fail bang
    py_end(&scope);
    py_bang_failure(x);
    return MAX_ERR_GENERIC;
}


/*--------------------------------------------------------------------------*/
/*  Python Wrapper Methods Implementations */

/**
 * @brief Convert atoms to a list, then to func params and apply the function
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_apply(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_func_to_text(x, "apply", s, argc, argv);
}


/**
 * @brief multiply the arguments and return result
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_product(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_func_to_atoms(x, "product", s, argc, argv);
}


/**
 * @brief Pipe a max list through a functional pipeline
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_pipe(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_func_to_text(x, "pipe", s, argc, argv);
}


/**
 * @brief Applies a max list to a set of left fold functions
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 *
 * The first elem in the list is treated as the accumulator
 */
t_max_err py_fold(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_func_to_text(x, "fold", s, argc, argv);
}


/**
 * @brief Run shell command from Max list
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_shell(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    return py_func_to_text(x, "shell", s, argc, argv);
}


/**
 * @brief Converts a Max list to call a python function with arguments
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_call(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    // Need at least function name
    if (argc < 1) {
        py_error(x, "call requires at least a function name");
        py_bang_failure(x);
        return MAX_ERR_GENERIC;
    }

    // First argument should be the function name
    if (argv[0].a_type != A_SYM) {
        // Not a symbol, fall back to original behavior
        return py_func_to_text(x, "call", s, argc, argv);
    }

    const char* func_name = atom_getsym(argv)->s_name;

    // Check if this function is in the cache
    const char* last_func = psc_get_last_cached_function_name(x->python.cache);

    // Try to call from cache if the function name matches the last cached function
    // or if we can find it in the cache
    if (last_func && strcmp(last_func, func_name) == 0) {
        py_scope scope;
    py_begin(x, &scope);

        PyObject* args = NULL;
        PyObject* result = NULL;
        int arg_count = 0;
        int has_varargs = 0;

        // Get function signature
        psc_result_t sig_result = psc_get_function_signature(
            x->python.cache, func_name, &arg_count, NULL, &has_varargs, NULL);

        if (sig_result != PSC_SUCCESS) {
            py_end(&scope);
            // Fall back to original behavior if we can't get signature
            return py_func_to_text(x, "call", s, argc, argv);
        }

        // Check if argument count matches (argc-1 because first is function name)
        int provided_args = argc - 1;
        if (arg_count != provided_args && !has_varargs) {
            py_error(x, "Cached function '%s' expects %d args, got %d",
                     func_name, arg_count, provided_args);
            py_end(&scope);
            py_bang_failure(x);
            return MAX_ERR_GENERIC;
        }

        py_debug(x, "Calling cached function '%s' with %d arguments", func_name, provided_args);

        // Convert remaining atoms to Python tuple
        PyObject* arg_list = py_atoms_to_list(x, argc, argv, 1);
        if (arg_list == NULL) {
            py_end(&scope);
            py_bang_failure(x);
            return MAX_ERR_GENERIC;
        }

        // Convert list to tuple for function call
        args = PyList_AsTuple(arg_list);
        Py_DECREF(arg_list);

        if (args == NULL) {
            py_error(x, "Failed to convert arguments to tuple");
            py_end(&scope);
            py_bang_failure(x);
            return MAX_ERR_GENERIC;
        }

        // Call the cached function
        result = psc_call_function(x->python.cache, func_name, args, NULL);
        Py_DECREF(args);

        if (result == NULL) {
            py_handle_error(x, "Could not run cached function: %s", func_name);
            py_end(&scope);
            py_bang_failure(x);
            return MAX_ERR_GENERIC;
        }

        t_max_err err = py_handle_call_result(x, result); // bangs its own result
        py_end(&scope);

        if (err != MAX_ERR_NONE) {
            py_error(x, "Could not output %s result to outlet", func_name);
            return MAX_ERR_GENERIC;
        }

        return MAX_ERR_NONE;
    }

    // Fall back to original behavior if not in cache
    return py_func_to_text(x, "call", s, argc, argv);
}


/*--------------------------------------------------------------------------*/
/* Interobject Methods */

/**
 * @brief Scan object registry and populate object IDs.
 *
 * @param x object instance
 *
 * PI_WANTBOX flag means pass iterator function to box, rather than
 * the object contained in the box.
 *
 * PI_DEEP flag means that the iteration will descend, depth
 * first, into subpatchers.
 *
 * The result parameter is returns the last value returned by the iterator.
 *
 * For example, if the iterator terminates early by returning a non-zero
 * value, it will contain that value.
 *
 * If the iterator function does not terminate early, result will be 0.
 */
void py_scan(t_py* x)
{
    long result = 0;

    hashtab_clear(py_global_registry);

    if (x->obj.patcher) {
        object_method(x->obj.patcher, gensym("iterate"),
                      (method)py_scan_callback, x, PI_DEEP | PI_WANTBOX,
                      &result);
    } else {
        py_error(x, "object scan failed");
    }
    py_debug(x, "scan result: %d", result);
}

/**
 * @brief A help function used by scan to scan registry and retrieve object
 * IDs.
 *
 * @param x object instance
 * @param box box type instance
 * @return long
 */
long py_scan_callback(t_py* x, t_object* box)
{
    t_rect jr;
    t_object* p;
    t_symbol* s;
    t_symbol* varname;
    t_object* obj;
    t_symbol* obj_id;

    jbox_get_patching_rect(box, &jr);
    p = jbox_get_patcher(box);
    varname = jbox_get_varname(box);
    obj = jbox_get_object(box);

    // STRANGE BUG: single quotes in py_debug cause a crash but not with post!!
    // perhaps because post is a macro for object_post?
    if (varname && varname != gensym("")) {
        py_debug(x, "storing object %s in the global registry",
                 varname->s_name);
        hashtab_store(py_global_registry, varname, obj);

        obj_id = jbox_get_id(box);
        s = jpatcher_get_name(p);

        py_debug(x,
            "in patcher:%s, varname:%s id:%s box @ x %ld y %ld, w %ld, h %ld",
            s->s_name, varname->s_name, obj_id->s_name, (long)jr.x, (long)jr.y,
            (long)jr.width, (long)jr.height);
    }

    return 0;
}

/**
 * @brief Send a named object an arbitrary message.
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 * @return t_max_err error code
 */
t_max_err py_send(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    t_object* obj = NULL;
    char* obj_name = NULL;
    t_symbol* msg_sym = NULL;
    t_max_err err = 0;

    if (argc < 2) {
        py_error(x, "send requires at least 2 arguments");
        goto error;
    }

    if ((argv + 0)->a_type != A_SYM) {
        py_error(x, "send first argument must be receiver object symbol name");
        goto error;
    }

    // argv+0 is the object name to send to
    obj_name = atom_getsym(argv)->s_name;
    if (obj_name == NULL) {
        goto error;
    }

    // rescan on every send: stored pointers go stale when boxes are deleted
    py_scan(x);

    // // lookup name in registry
    err = hashtab_lookup(py_global_registry, gensym(obj_name), &obj);
    if (err != MAX_ERR_NONE || obj == NULL) {
        py_error(x, "object not found in registry");
        goto error;
    }

    // atom after the name of the receiver
    switch ((argv + 1)->a_type) {
    case A_SYM: {
        msg_sym = atom_getsym(argv + 1);
        if (msg_sym == NULL) { // should check type here
            goto error;
        }
        // address the minimum case: e.g a bang
        if (argc - 2 == 0) { //
            argc = 0;
            argv = NULL;
        } else {
            argc = argc - 2;
            argv = argv + 2;
        }
        break;
    }
    case A_FLOAT: {
        msg_sym = gensym("float");
        if (msg_sym == NULL) { // should check type here
            goto error;
        }

        argc = argc - 1;
        argv = argv + 1;

        break;
    }
    case A_LONG: {
        msg_sym = gensym("int");
        if (msg_sym == NULL) { // should check type here
            goto error;
        }

        argc = argc - 1;
        argv = argv + 1;

        break;
    }
    default:
        py_error(x, "cannot process unknown type");
        goto error;
    }

    PyThreadState* tstate = py_gil_detach(); // held when called from api
    err = object_method_typed(obj, msg_sym, argc, argv, NULL);
    py_gil_attach(tstate);
    if (err) {
        py_error(x, "failed to send message to object '%s'", obj_name);
        goto error;
    }

    // success
    return MAX_ERR_NONE;

error:
    py_error(x, "failed to send message");
    return MAX_ERR_GENERIC;
}

/*--------------------------------------------------------------------------*/
/* Code-editor Methods */

/* The code in the editor buffer, "" if there is none. */
static const char* py_text(t_py* x)
{
    return x->editor.code && *x->editor.code ? *x->editor.code : "";
}

static void py_set_text(t_py* x, const char* text)
{
    long size = (long)strlen(text) + 1;
    if (strcmp(text, py_text(x)) == 0) {
        return;
    }
    t_handle code = sysmem_newhandleclear(size);
    if (!code) {
        py_error(x, "out of memory");
        return;
    }
    sysmem_copyptr(text, *code, size);
    sysmem_freehandle(x->editor.code);
    x->editor.code = code;
    x->editor.code_size = size;
    x->editor.ran = 0;
}

static long py_editor_buttons(t_py* x)
{
    if (object_classname(x) == gensym("py_ext")) {
        return EDITOR_SAVE | EDITOR_REVERT;
    }
    return EDITOR_LOAD | EDITOR_RUN |
           (x->editor.window.filename[0] ? EDITOR_SAVE | EDITOR_REVERT : EDITOR_SAVE_AS);
}

/* Read the file the editor's text belongs to. */
static int py_read_text(t_py* x)
{
    t_editor* window = &x->editor.window;
    t_filehandle fh;
    if (path_opensysfile(window->filename, window->path, &fh, READ_PERM) != MAX_ERR_NONE) {
        py_error(x, "cannot read %s", window->filename);
        return 0;
    }
    sysfile_readtextfile(fh, x->editor.code, 0, TEXT_LB_UNIX | TEXT_NULL_TERMINATE);
    sysfile_close(fh);
    x->editor.code_size = sysmem_handlesize(x->editor.code);
    x->editor.ran = 0;
    editor_update(window, py_editor_buttons(x), py_text(x));
    return 1;
}

/* Read a file into the editor; "" asks for one. */
static int py_read_file(t_py* x, t_symbol* s)
{
    if (py_locate_path_from_symbol(x, s) != MAX_ERR_NONE) {
        return 0;
    }
    editor_set_file(&x->editor.window, x->editor.code_filename, x->editor.code_path);
    return py_read_text(x);
}

/* Keep the text, and write it to the file it was read from, if any. Returns 0 if it cannot. */
static int py_save(t_py* x, const char* text)
{
    t_editor* window = &x->editor.window;
    py_set_text(x, text);
    if (window->filename[0] && editor_write_file(window, py_text(x)) != MAX_ERR_NONE) {
        return 0;
    }
    editor_update(window, py_editor_buttons(x), NULL);
    return 1;
}

/* Make the editor's file @file, and mark the patch as unsaved. For a file the user chose. */
static void py_keep_file(t_py* x)
{
    t_editor* window = &x->editor.window;
    char name[MAX_PATH_CHARS];
    char pathname[MAX_PATH_CHARS];
    short path;
    t_fourcc type = FOUR_CHAR_CODE('TEXT');
    t_fourcc outtype = 0;
    // the name alone if Max finds this file by it, so that the patch can be moved
    strncpy_zero(name, window->filename, MAX_PATH_CHARS);
    if (locatefile_extended(name, &path, &outtype, &type, 1) == 0 && path == window->path) {
        strncpy_zero(pathname, window->filename, MAX_PATH_CHARS);
    } else if (path_toabsolutesystempath(window->path, window->filename, name) != MAX_ERR_NONE
               // "/Volumes/<startup disk>/..." to "/..."
               || path_nameconform(name, pathname, PATH_STYLE_SLASH, PATH_TYPE_BOOT) != 0) {
        py_error(x, "cannot set @file to %s", window->filename);
        return;
    }
    if (x->editor.code_filepath == gensym(pathname)) {
        return;
    }
    x->editor.code_filepath = gensym(pathname);
    object_attr_touch((t_object*)x, gensym("file"));
    if (x->obj.patcher) {
        jpatcher_set_dirty((t_object*)x->obj.patcher, 1);
    }
}

/* Save text that has no file yet. The file becomes the editor's file. */
static void py_save_as(t_py* x, const char* text, const char* pathname)
{
    t_editor* window = &x->editor.window;
    char folder[MAX_PATH_CHARS];
    char unused[MAX_PATH_CHARS];
    short path;
    py_set_text(x, text);
    // path_frompathname fails for a file that does not exist, so give it the folder
    strncpy_zero(folder, pathname, MAX_PATH_CHARS);
    char* name = folder;
    for (char* p = folder; *p; p++) {
        if (*p == '/' || *p == '\\') {
            name = p + 1;
        }
    }
    const char* filename = pathname + (name - folder);
    if (name - folder > 1 && name[-2] != ':') {
        name[-1] = '\0'; // but keep the slash of "/" and "C:/"
    } else {
        *name = '\0';
    }
    if (path_frompathname(folder, &path, unused) != MAX_ERR_NONE) {
        py_error(x, "cannot write %s", pathname);
        return;
    }
    editor_set_file(window, filename, path);
    if (editor_write_file(window, py_text(x)) != MAX_ERR_NONE) {
        editor_set_file(window, "", 0);
        return;
    }
    py_keep_file(x);
    editor_update(window, py_editor_buttons(x), NULL);
}

static void py_on_editor(t_py* x, long event, const char* text, const char* path)
{
    t_atom code;
    switch (event) {
    case EDITOR_SAVE:
    case EDITOR_SAVE_AS:
        if (event == EDITOR_SAVE) {
            py_save(x, text);
        } else {
            py_save_as(x, text, path);
        }
        if (x->editor.run_on_save && py_validate_code(x, py_text(x)) == MAX_ERR_NONE) {
            py_run(x);
        }
        break;
    case EDITOR_LOAD:
        if (py_read_file(x, gensym(""))) {
            py_keep_file(x);
        }
        break;
    case EDITOR_REVERT:
        py_read_text(x);
        break;
    case EDITOR_RUN:
        py_set_text(x, text);
        py_run(x);
        break;
    case EDITOR_EVAL:
    case EDITOR_EXEC:
        atom_setsym(&code, gensym(text));
        if (event == EDITOR_EVAL) {
            py_eval(x, gensym("eval"), 1, &code);
        } else {
            py_exec(x, gensym("exec"), 1, &code);
        }
        break;
    case EDITOR_CLOSE:
        py_set_text(x, text);
        // Python must not run while the window is being freed
        if (x->editor.run_on_close && !x->editor.ran && *py_text(x)) {
            qelem_set(x->editor.run_qelem);
        }
        break;
    }
}

static t_max_err py_notify(t_py* x, t_symbol* s, t_symbol* msg, void* sender, void* data)
{
    editor_notify(&x->editor.window, msg, sender, data);
    py_buffers_notify(x, s, msg, sender, data);
    return MAX_ERR_NONE;
}

/**
 * @brief Open the code editor: a window with a py_code box, or jed without py_code
 *
 * @param x pointer to object structure
 */
void py_dblclick(t_py* x)
{
    t_editor* window = &x->editor.window;
    if (x->editor.code_editor) {
        object_attr_setchar(x->editor.code_editor, gensym("visible"), 1);
        return;
    }
    if (!window->patcher) {
        if (!*py_text(x) && !window->filename[0] && x->editor.code_filepath != gensym("")) {
            py_read_file(x, x->editor.code_filepath); // @file, not read before
        }
        x->editor.ran = 0;
    }
    const char* title = window->filename[0] ? window->filename : "py";
    if (editor_open(window, title, py_editor_buttons(x), py_text(x))) {
        return;
    }
    x->editor.code_editor = (t_object*)object_new(CLASS_NOBOX, gensym("jed"), x, 0);
    object_method(x->editor.code_editor, gensym("settext"), py_text(x), gensym("utf-8"));
    object_attr_setchar(x->editor.code_editor, gensym("scratch"), 1);
    object_attr_setsym(x->editor.code_editor, gensym("title"), gensym("py-editor"));
}

/**
 * @brief Read text file into code-editor.
 *
 * @param x pointer to object structure
 * @param s path to text file
 */
void py_read(t_py* x, t_symbol* s)
{
    defer((t_object*)x, (method)py_doread, s, 0, NULL);
}

/**
 * @brief Read function callback
 *
 * @param x pointer to object structure
 * @param s symbol
 * @param argc atom argument count
 * @param argv atom argument vector
 */
void py_doread(t_py* x, t_symbol* s, long argc, t_atom* argv)
{
    py_read_file(x, s);
}


/**
 * @brief Run python code stored in editor buffer
 *
 * @param x pointer to object structure
 */
void py_run(t_py* x)
{
    x->editor.ran = 1;
    py_scope scope;
    py_begin(x, &scope);

    PyObject* pval = NULL;

    if (*(x->editor.code) == NULL || (*(x->editor.code))[0] == '\0') {
        py_error(x, "no code to run");
        goto error;
    }

    pval = PyRun_String(*(x->editor.code), Py_file_input, x->python.globals,
                        x->python.globals);
    if (pval == NULL) {
        goto error;
    }

    // success cleanup
    Py_DECREF(pval);
    py_end(&scope);
    py_bang_success(x);
    return;

error:
    py_handle_error(x, "failed to run code from editor");
    Py_XDECREF(pval);
    py_end(&scope);
    py_bang_failure(x);
}


/**
 * @brief Event function to preserve text in buffer after editor is closed
 *
 * @param x pointer to object structure
 * @param text text to be saved to buffer
 * @param size size of text to be saved to buffer
 */
void py_edclose(t_py* x, char** text, long size)
{
    if (x->editor.code) {
        sysmem_freehandle(x->editor.code);
    }

    x->editor.code = (t_handle)sysmem_newhandleclear(size + 1);
    sysmem_copyptr(*text, *x->editor.code, size);
    x->editor.code_size = size + 1;
    x->editor.code_editor = NULL;
    if (x->editor.run_on_close) {
        py_run(x);
    }
}


/**
 * @brief Cnfigures behavior of system responding to editor window close
 *
 * @param x       pointer to object structure
 * @param s       custom save text (optional)
 * @param result  set values [0-4] to adjust what happens
 *                     how the system responds when the editor
 *                     window is closed.
 */
void py_okclose(t_py* x, char* s, short* result)
{
    // see: https://cycling74.com/forums/text-editor-without-dirty-bit
    py_debug(x, "okclose: called -- run-on-close: %d", x->editor.run_on_close);
    *result = 3; // don't put up a dialog
    // const char *string = "custom save text";
    // memcpy(s, string, strlen(string)+1);
}

/**
 * @brief Provides run-code-on-save functionality to code-editor
 *
 * @param x pointer to object structure
 * @param text text to be run and saved
 * @param size size of text to be run and saved
 * @return t_max_err error code
 */
t_max_err py_edsave(t_py* x, char** text, long size)
{
    if (!x || !text || !*text) {
        py_error(x, "editor save: invalid parameters");
        return MAX_ERR_GENERIC;
    }

    py_scope scope;
    py_begin(x, &scope);

    PyObject* pval = NULL;

    if (x->editor.run_on_save) {
        py_debug(x, "run-on-save activated");

        // Input validation before execution
        if (py_validate_code(x, *text) != MAX_ERR_NONE) {
            py_error(x, "editor save: code validation failed");
            goto error;
        }

        // Use safe execution instead of PyRun_String
        pval = py_safe_run_string(x, *text, Py_file_input);
        if (pval == NULL) {
            py_error(x, "editor save: code execution failed");
            goto error;
        }

        // success cleanup
        Py_DECREF(pval);
    }
    py_end(&scope);
    py_debug(x, "py_edsave: returning 0");
    return MAX_ERR_NONE;

error:
    py_handle_error(x, "editor save with code execution failed");
    Py_XDECREF(pval);
    py_end(&scope);
    py_debug(x, "py_edsave: returning 1");
    return MAX_ERR_GENERIC;
}

/**
 * @brief Combo function of `py_read <path> -> py_execfile <path>`
 *
 * @param x pointer to object structure
 * @param s path as symbol
 */
void py_load(t_py* x, t_symbol* s)
{
    py_read(x, s);
    py_execfile(x, s);
}


/*--------------------------------------------------------------------------*/
/* py_repl interface (py_repl_abi.h, docs/dev/py_repl-spec.md section 1) */

#define PY_REPL_RET(v) ((void*)(intptr_t)(v))

/* Emit a C string to a sink. */
static void py_repl_say(py_repl_sink* sink, long kind, const char* text)
{
    sink->emit(sink->ctx, kind, text, (long)strlen(text));
}

/* True when the sink is usable: callers pass it across a bundle boundary. */
static int py_repl_sink_ok(py_repl_sink* sink)
{
    return sink && sink->size >= (long)sizeof(py_repl_sink) && sink->emit;
}

/**
 * @brief Return the _py_repl_support module, executing the embedded source on first use.
 *
 * Kept in sys.modules. Needs the GIL.
 *
 * @return borrowed reference, or NULL with an exception set
 */
static PyObject* py_repl_module(void)
{
    PyObject* mod = PyDict_GetItemString(PyImport_GetModuleDict(), "_py_repl_support");
    if (mod) {
        return mod;
    }
    PyObject* code = Py_CompileString(PY_REPL_SUPPORT_MODULE, "<py_repl_support>", Py_file_input);
    if (code == NULL) {
        return NULL;
    }
    mod = PyImport_ExecCodeModule("_py_repl_support", code); // also stored in sys.modules
    Py_DECREF(code);
    Py_XDECREF(mod);
    return mod;
}

/* The sink a Python emitter writes to; cleared when its run ends. */
typedef struct {
    py_repl_sink* sink;
} py_repl_slot;

static void py_repl_slot_free(PyObject* capsule)
{
    sysmem_freeptr(PyCapsule_GetPointer(capsule, "py_repl_slot"));
}

/* emit(kind, data: bytes): forward to the sink; dropped once the run has ended. */
static PyObject* py_repl_emit(PyObject* self, PyObject* args)
{
    long kind = 0;
    const char* data = NULL;
    Py_ssize_t len = 0;
    if (!PyArg_ParseTuple(args, "ly#", &kind, &data, &len)) {
        return NULL;
    }
    py_repl_slot* slot = (py_repl_slot*)PyCapsule_GetPointer(self, "py_repl_slot");
    if (slot == NULL) {
        return NULL;
    }
    if (slot->sink) {
        slot->sink->emit(slot->sink->ctx, kind, data, (long)len);
    }
    Py_RETURN_NONE;
}

static PyMethodDef py_repl_emit_def = {"emit", py_repl_emit, METH_VARARGS, NULL};

/**
 * @brief Return a Python callable that forwards to `sink`. Needs the GIL.
 *
 * User code can keep the redirected stream after the run, so the caller clears
 * `*slot_out` when the run ends.
 */
static PyObject* py_repl_emitter(py_repl_sink* sink, py_repl_slot** slot_out)
{
    py_repl_slot* slot = (py_repl_slot*)sysmem_newptrclear(sizeof(py_repl_slot));
    if (slot == NULL) {
        PyErr_NoMemory();
        return NULL;
    }
    PyObject* capsule = PyCapsule_New(slot, "py_repl_slot", py_repl_slot_free);
    if (capsule == NULL) {
        sysmem_freeptr(slot);
        return NULL;
    }
    slot->sink = sink;
    PyObject* fn = PyCFunction_New(&py_repl_emit_def, capsule);
    Py_DECREF(capsule);
    if (fn) {
        *slot_out = slot;
    }
    return fn;
}

/* Pending call queued by repl_interrupt: raise KeyboardInterrupt only inside a run. */
static int py_repl_raise(void* arg)
{
    if (atomic_load(&py_repl_depth) == 0) {
        return 0;
    }
    PyErr_SetNone(PyExc_KeyboardInterrupt);
    return -1;
}

/** @brief A_CANT repl_abi: the interface version, PY_REPL_ABI. */
void* py_repl_abi(t_py* x)
{
    return PY_REPL_RET(PY_REPL_ABI);
}

/**
 * @brief A_CANT repl_run: run `code` in this object's namespace on the calling thread.
 *
 * Output goes to `sink` as it is produced. Main thread only.
 *
 * @return PY_REPL_OK, _EXCEPTION, _INTERRUPTED, _BUSY or _REFUSED
 */
void* py_repl_run(t_py* x, const char* code, py_repl_sink* sink)
{
    if (!py_repl_sink_ok(sink) || code == NULL) {
        return PY_REPL_RET(PY_REPL_REFUSED);
    }
    if (strlen(code) > PY_MAX_CODE_LENGTH) {
        py_repl_say(sink, PY_REPL_ERR, "refused: code exceeds PY_MAX_CODE_LENGTH\n");
        return PY_REPL_RET(PY_REPL_REFUSED);
    }
    if (py_validate_code(x, code) != MAX_ERR_NONE) {
        py_repl_say(sink, PY_REPL_ERR, "refused by security_mode\n");
        return PY_REPL_RET(PY_REPL_REFUSED);
    }
    int idle = 0;
    if (!atomic_compare_exchange_strong(&x->python.repl_running, &idle, 1)) {
        return PY_REPL_RET(PY_REPL_BUSY); // re-entered through an outlet
    }
    atomic_fetch_add(&py_repl_depth, 1);

    py_scope scope;
    py_begin(x, &scope);
    long status = PY_REPL_EXCEPTION;
    py_repl_slot* slot = NULL;
    PyObject* emit = NULL;
    PyObject* result = NULL;

    // run() restores these too; an interrupt during its cleanup could skip that
    const char* streams[] = {"stdout", "stderr", "displayhook"};
    PyObject* saved[3];
    for (int i = 0; i < 3; i++) {
        saved[i] = PySys_GetObject(streams[i]); // borrowed
        Py_XINCREF(saved[i]);
    }

    PyObject* mod = py_repl_module();
    if (mod) {
        emit = py_repl_emitter(sink, &slot);
    }
    if (emit) {
        result = PyObject_CallMethod(mod, "run", "sOO", code, x->python.globals, emit);
    }
    if (result) {
        status = PyLong_AsLong(result);
        if (status == -1 && PyErr_Occurred()) {
            PyErr_Clear();
            status = PY_REPL_EXCEPTION;
        }
    } else if (PyErr_ExceptionMatches(PyExc_KeyboardInterrupt)) {
        PyErr_Clear();
        py_repl_say(sink, PY_REPL_TRACEBACK, "KeyboardInterrupt\n");
        status = PY_REPL_INTERRUPTED;
    } else {
        py_handle_error(x, "repl_run failed");
        py_repl_say(sink, PY_REPL_ERR, "internal error: see the Max console\n");
    }

    for (int i = 0; i < 3; i++) {
        if (saved[i]) {
            PySys_SetObject(streams[i], saved[i]);
            Py_DECREF(saved[i]);
        }
    }
    if (slot) {
        slot->sink = NULL; // a kept sys.stdout now writes nowhere
    }
    Py_XDECREF(result);
    Py_XDECREF(emit);

    // still holding the GIL: a queued interrupt runs after this and is dropped
    atomic_fetch_sub(&py_repl_depth, 1);
    atomic_store(&x->python.repl_running, 0);
    py_end(&scope);
    return PY_REPL_RET(status);
}

/**
 * @brief A_CANT repl_complete: whether Return should submit `code`. Main thread only.
 *
 * @return PY_REPL_COMPLETE, _INCOMPLETE or _INVALID
 */
void* py_repl_complete(t_py* x, const char* code)
{
    if (code == NULL) {
        return PY_REPL_RET(PY_REPL_INVALID);
    }
    long state = PY_REPL_INVALID;
    PyGILState_STATE gstate = PyGILState_Ensure();
    PyObject* mod = py_repl_module();
    PyObject* result = mod ? PyObject_CallMethod(mod, "is_complete", "s", code) : NULL;
    if (result) {
        state = PyLong_AsLong(result);
        Py_DECREF(result);
    }
    if (PyErr_Occurred()) {
        py_handle_error(x, "repl_complete failed");
        state = PY_REPL_INVALID;
    }
    PyGILState_Release(gstate);
    return PY_REPL_RET(state);
}

/**
 * @brief A_CANT repl_names: emit completions of `text` as PY_REPL_NAME. Main thread only.
 *
 * @return the number of names emitted
 */
void* py_repl_names(t_py* x, const char* text, py_repl_sink* sink)
{
    if (!py_repl_sink_ok(sink) || text == NULL) {
        return PY_REPL_RET(0);
    }
    long count = 0;
    PyGILState_STATE gstate = PyGILState_Ensure();
    PyObject* mod = py_repl_module();
    PyObject* result = mod ? PyObject_CallMethod(mod, "names", "sO", text, x->python.globals) : NULL;
    if (result && PyList_Check(result)) {
        for (Py_ssize_t i = 0; i < PyList_GET_SIZE(result); i++) {
            Py_ssize_t len = 0;
            const char* name = PyUnicode_AsUTF8AndSize(PyList_GET_ITEM(result, i), &len);
            if (name == NULL) {
                PyErr_Clear();
                continue;
            }
            sink->emit(sink->ctx, PY_REPL_NAME, name, (long)len);
            count++;
        }
    }
    Py_XDECREF(result);
    if (PyErr_Occurred()) {
        py_handle_error(x, "repl_names failed");
    }
    PyGILState_Release(gstate);
    return PY_REPL_RET(count);
}

/**
 * @brief A_CANT repl_interrupt: raise KeyboardInterrupt in the active run. Any thread.
 *
 * Needs no GIL: Py_AddPendingCall queues py_repl_raise for the main thread.
 *
 * @return 0 when queued, -1 when no run is active or the queue is full
 */
void* py_repl_interrupt(t_py* x)
{
    if (atomic_load(&py_repl_depth) == 0) {
        return PY_REPL_RET(-1);
    }
    return PY_REPL_RET(Py_AddPendingCall(py_repl_raise, NULL) == 0 ? 0 : -1);
}

/* end py_repl interface: tests/repl_harness extracts the lines between the markers */

/*--------------------------------------------------------------------------*/
/* [py_ext] */

#include "py_ext.h"
