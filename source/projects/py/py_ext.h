/* py_ext.h - [py_ext script.py]: a Max object written in Python. SPDX-License-Identifier: MIT
 *
 * Ported from pktpy_ext. The object starts with a t_py, so that the functions for
 * [py], and the api module, work on it. Its script defines a class; messages call
 * the methods of one instance, and self.inlet is the inlet that a message came in on.
 * The class is registered by py.mxo: init/py-objectmappings.txt tells Max the file.
 *
 * The script runs on the main thread. A message from the scheduler thread is
 * deferred: a reload changes the outlets, which must not be in use then.
 *
 * Included by py.c.
 */
#ifndef PY_EXT_H
#define PY_EXT_H

#include "ext_critical.h"
#include "py_ext_support.h"

#define PY_EXT_MAX_IO 16      // MAX_IO in py_ext_support.py
#define PY_EXT_MAX_VALUE 255  // atoms of getvalue()

typedef struct t_py_ext {
    t_py py;              // first

    PyObject* instance;   // NULL: the script did not load
    PyObject* wrappers;   // tuple of api.Outlet: self._outlets

    long num_inlets;
    long num_outlets;
    void* inlets[PY_EXT_MAX_IO];  // proxies; [0] is not used
    void* outlets[PY_EXT_MAX_IO];
    long proxy_inlet;     // written by the proxies
    long inlet;           // self.inlet

    t_symbol* script;     // as in the object box, or the load message
    char filename[MAX_PATH_CHARS];
    char pathname[MAX_PATH_CHARS];
    short path;
    t_symbol* next;       // the script that run_qelem loads; "": script

    long autowatch;
    void* watcher;

    // The last getvalue(), for other threads. The global critical region guards it.
    long value_count;
    t_atom value[PY_EXT_MAX_VALUE];
} t_py_ext;

typedef enum { PY_EXT_CALLED, PY_EXT_MISSING, PY_EXT_FAILED } py_ext_result;

static t_class* py_ext_class = NULL;

/* For api._ext_outlets(). */
void* py_ext_outlet(t_py* x, long i)
{
    t_py_ext* ext = (t_py_ext*)x;
    return object_classname(x) == gensym("py_ext") && i < ext->num_outlets ? ext->outlets[i] : NULL;
}

/*--------------------------------------------------------------------------*/
/* Python, with the GIL */

/* Borrowed, or NULL with an exception set. */
static PyObject* py_ext_support(void)
{
    PyObject* mod = PyDict_GetItemString(PyImport_GetModuleDict(), "_py_ext_support");
    if (mod) {
        return mod;
    }
    PyObject* code = Py_CompileString(PY_EXT_SUPPORT_MODULE, "<py_ext_support>", Py_file_input);
    mod = code ? PyImport_ExecCodeModule("_py_ext_support", code) : NULL; // also kept in sys.modules
    Py_XDECREF(code);
    Py_XDECREF(mod);
    return mod;
}

/* Print the exception with its traceback, and clear it. */
static void py_ext_report(t_py_ext* x, const char* what)
{
    PyObject *type, *value, *tb;
    PyErr_Fetch(&type, &value, &tb);
    PyErr_NormalizeException(&type, &value, &tb);
    if (value && tb) {
        PyException_SetTraceback(value, tb);
    }
    PyObject* mod = value ? py_ext_support() : NULL;
    PyObject* text = mod ? PyObject_CallMethod(mod, "describe", "O", value) : NULL;
    const char* line = text ? PyUnicode_AsUTF8(text) : NULL;
    if (line) {
        object_error((t_object*)x, "%s: %s", x->script->s_name, what);
        while (*line) {
            int n = (int)strcspn(line, "\n");
            object_error((t_object*)x, "%.*s", n, line);
            line += n + (line[n] == '\n');
        }
        Py_XDECREF(type);
        Py_XDECREF(value);
        Py_XDECREF(tb);
    } else {
        PyErr_Clear();
        PyErr_Restore(type, value, tb);
        py_handle_error(&x->py, "%s", what);
    }
    Py_XDECREF(text);
    PyErr_Clear();
}

static void py_ext_set_inlet(t_py_ext* x, PyObject* self, long inlet)
{
    PyObject* n = PyLong_FromLong(inlet);
    if (!n || PyObject_SetAttrString(self, "inlet", n) != 0) {
        py_ext_report(x, "cannot set self.inlet");
    }
    Py_XDECREF(n);
}

/* A method of the class: not an attribute, so the message `inlets` does not find self.inlets. */
static PyObject* py_ext_method(PyObject* self, const char* name)
{
    PyObject* method = NULL;
    if (name[0] != '_' && PyObject_HasAttrString((PyObject*)Py_TYPE(self), name)) {
        method = PyObject_GetAttrString(self, name);
        if (method && !PyCallable_Check(method)) {
            Py_CLEAR(method);
        }
        PyErr_Clear();
    }
    return method;
}

/* Call a method, or anything(name, ...) without it, with self.inlet set. Output can
 * lead to another message to x, so self.inlet is restored. value: for the result, or NULL. */
static py_ext_result py_ext_call(t_py_ext* x, const char* name, int fallback, long inlet,
                                 long argc, t_atom* argv, PyObject** value)
{
    py_scope scope;
    py_begin(&x->py, &scope);
    PyObject* self = x->instance;
    Py_XINCREF(self);
    PyObject* args = NULL;
    PyObject* result = NULL;
    PyObject* method = self ? py_ext_method(self, name) : NULL;
    int missing = !method;
    if (missing && self && fallback && name[0] != '_' && (method = py_ext_method(self, "anything"))) {
        missing = 0;
        args = py_atoms_to_list(&x->py, argc, argv, 0);
        PyObject* selector = PyUnicode_FromString(name);
        if (!args || !selector || PyList_Insert(args, 0, selector) != 0) {
            Py_CLEAR(args);
        }
        Py_XDECREF(selector);
    } else if (method) {
        args = py_atoms_to_list(&x->py, argc, argv, 0);
    }
    PyObject* tuple = args ? PyList_AsTuple(args) : NULL;
    if (tuple) {
        long before = x->inlet;
        x->inlet = inlet;
        py_ext_set_inlet(x, self, inlet);
        result = PyObject_CallObject(method, tuple);
        x->inlet = before;
    }
    if (method && !result) {
        char what[256];
        snprintf(what, sizeof what, "error in %s", name);
        py_ext_report(x, what);
    }
    if (tuple) {
        py_ext_set_inlet(x, self, x->inlet);
    }
    py_ext_result r = missing ? PY_EXT_MISSING : result ? PY_EXT_CALLED : PY_EXT_FAILED;
    if (value) {
        *value = result;
    } else {
        Py_XDECREF(result);
    }
    Py_XDECREF(tuple);
    Py_XDECREF(args);
    Py_XDECREF(method);
    Py_XDECREF(self);
    py_end(&scope);
    return r;
}

/* Run the script at pathname. A new reference to its instance, or NULL after a report. */
static PyObject* py_ext_run(t_py_ext* x, const char* pathname, long* inlets, long* outlets)
{
    PyObject* instance = NULL;
    PyObject* mod = py_ext_support();
    PyObject* loaded = mod ? PyObject_CallMethod(mod, "load", "Os", x->py.python.globals, pathname) : NULL;
    if (loaded && PyArg_ParseTuple(loaded, "Oll", &instance, inlets, outlets)) {
        Py_INCREF(instance);
    } else {
        py_ext_report(x, "the script did not load");
    }
    Py_XDECREF(loaded);
    return instance;
}

/* The Outlets of the instance: a thread or another module can keep them. */
static void py_ext_release_wrappers(t_py_ext* x)
{
    for (Py_ssize_t i = 0; x->wrappers && i < PyTuple_Size(x->wrappers); i++) {
        PyObject* r = PyObject_CallMethod(PyTuple_GetItem(x->wrappers, i), "_release", NULL);
        PyErr_Clear();
        Py_XDECREF(r);
    }
    Py_CLEAR(x->wrappers);
}

/* Set self._outlets and self.inlet. In a scope of x. */
static void py_ext_connect(t_py_ext* x)
{
    PyObject* api = PyImport_ImportModule("api");
    x->wrappers = api ? PyObject_CallMethod(api, "_ext_outlets", NULL) : NULL;
    if (!x->wrappers || PyObject_SetAttrString(x->instance, "_outlets", x->wrappers) != 0) {
        py_ext_report(x, "cannot set self._outlets");
    }
    Py_XDECREF(api);
    py_ext_set_inlet(x, x->instance, x->inlet);
}

/*--------------------------------------------------------------------------*/
/* The script */

/* Watch the script's file, or nothing with @autowatch 0. */
static void py_ext_watch(t_py_ext* x)
{
    if (x->watcher) {
        object_free(x->watcher);
        x->watcher = NULL;
    }
    if (x->autowatch && x->filename[0]) {
        x->watcher = filewatcher_new((t_object*)x, x->path, x->filename);
        if (x->watcher) {
            filewatcher_start(x->watcher);
        }
    }
}

static t_max_err py_ext_autowatch_set(t_py_ext* x, t_object* attr, long argc, t_atom* argv)
{
    x->autowatch = argc && atom_getlong(argv) != 0;
    if (systhread_ismainthread()) {
        py_ext_watch(x);
    } else {
        defer_low(x, (method)py_ext_watch, NULL, 0, NULL);
    }
    return MAX_ERR_NONE;
}

/* The reload can free the watcher, so not inside its callback. */
static void py_ext_filechanged(t_py_ext* x, char* filename, short path)
{
    qelem_set(x->py.editor.run_qelem);
}

typedef struct {
    char filename[MAX_PATH_CHARS];
    char pathname[MAX_PATH_CHARS];
    short path;
} py_ext_file;

static int py_ext_locate(t_py_ext* x, t_symbol* s, py_ext_file* f)
{
    t_fourcc type = FOUR_CHAR_CODE('TEXT');
    t_fourcc outtype = 0;
    strncpy_zero(f->filename, s->s_name, MAX_PATH_CHARS);
    if (locatefile_extended(f->filename, &f->path, &outtype, &type, 1)) {
        py_error(&x->py, "script not found: %s", s->s_name);
        return 0;
    }
    if (path_toabsolutesystempath(f->path, f->filename, f->pathname) != MAX_ERR_NONE) {
        py_error(&x->py, "no absolute path for %s", s->s_name);
        return 0;
    }
    return 1;
}

static void py_ext_use_file(t_py_ext* x, t_symbol* s, const py_ext_file* f)
{
    int same = strcmp(x->pathname, f->pathname) == 0;
    x->script = s;
    x->path = f->path;
    strncpy_zero(x->filename, f->filename, MAX_PATH_CHARS);
    strncpy_zero(x->pathname, f->pathname, MAX_PATH_CHARS);
    if (!same) {
        py_ext_watch(x);
    }
}

/* Add or remove only the difference, at the right: the others keep their patch cords. */
static void py_ext_resize(t_py_ext* x, long inlets, long outlets)
{
    if (inlets == x->num_inlets && outlets == x->num_outlets) {
        return;
    }
    object_method(x->py.obj.box, gensym("dynlet_begin")); // else the box does not show the change
    for (; x->num_outlets < outlets; x->num_outlets++) {
        x->outlets[x->num_outlets] = outlet_append((t_object*)x, NULL, NULL);
    }
    while (x->num_outlets > outlets) {
        void* o = x->outlets[--x->num_outlets];
        x->outlets[x->num_outlets] = NULL;
        py_unschedule(o);
        outlet_delete(o);
    }
    for (; x->num_inlets < inlets; x->num_inlets++) {
        x->inlets[x->num_inlets] = proxy_append((t_object*)x, x->num_inlets, &x->proxy_inlet);
    }
    while (x->num_inlets > inlets) {
        proxy_delete(x->inlets[--x->num_inlets]);
        x->inlets[x->num_inlets] = NULL;
    }
    object_method(x->py.obj.box, gensym("dynlet_end"));
}

/* Load a script. If it fails, the last one stays. */
static void py_ext_swap(t_py_ext* x, t_symbol* s)
{
    py_ext_file file;
    if (!py_ext_locate(x, s, &file)) {
        return;
    }
    if (!x->instance) {
        py_ext_use_file(x, s, &file); // Save reloads it, also if it fails again
    }
    long inlets, outlets;
    py_scope scope;
    py_begin(&x->py, &scope);
    uint64_t last = py_clock_serial;
    PyObject* instance = py_ext_run(x, file.pathname, &inlets, &outlets);
    if (!instance) {
        py_clocks_close(&x->py, last + 1, UINT64_MAX);
        py_end(&scope);
        return;
    }
    // a clock of the last instance would call it for as long as it runs
    py_clocks_close(&x->py, 0, last);
    py_ext_release_wrappers(x);
    PyObject* old = x->instance;
    x->instance = instance;
    Py_XDECREF(old);

    PyThreadState* tstate = py_gil_detach(); // Max can wait for a thread that needs the GIL
    py_ext_resize(x, inlets, outlets);
    py_gil_attach(tstate);
    py_ext_connect(x);
    py_end(&scope);

    py_ext_use_file(x, s, &file);
    object_post((t_object*)x, "loaded %s", s->s_name);
    object_notify(x, gensym("modified"), NULL); // for [pattr]
}

/* Whether code of `owner` is running on this thread. Needs the GIL. */
static int py_scope_active(void* owner)
{
    unsigned long thread = PyThread_get_thread_ident();
    for (py_scope* s = py_scopes; s; s = s->next) {
        if (s->thread == thread && s->owner == owner) {
            return 1;
        }
    }
    return 0;
}

/* Load now, or later if the script is running or this is not the main thread. */
static void py_ext_load(t_py_ext* x, t_symbol* s)
{
    if (!s || s == gensym("")) {
        py_error(&x->py, "load needs a file name");
        return;
    }
    int later = !systhread_ismainthread();
    if (!later) {
        PyGILState_STATE gstate = PyGILState_Ensure();
        later = py_scope_active(x);
        PyGILState_Release(gstate);
    }
    if (later) {
        x->next = s;
        qelem_set(x->py.editor.run_qelem);
    } else {
        py_ext_swap(x, s);
    }
}

static void py_ext_load_next(t_py_ext* x)
{
    t_symbol* s = x->next;
    x->next = gensym("");
    py_ext_load(x, s == gensym("") ? x->script : s);
}

static void py_ext_reload(t_py_ext* x)
{
    if (x->script == gensym("")) {
        py_error(&x->py, "no script: use [py_ext script.py]");
        return;
    }
    py_ext_load(x, x->script);
}

/*--------------------------------------------------------------------------*/
/* Messages */

static void py_ext_message(t_py_ext* x, long inlet, t_symbol* s, long argc, t_atom* argv)
{
    int optional = s == gensym("setvalue"); // [pattr] also sends it to a script without the method
    if (py_ext_call(x, s->s_name, !optional, inlet, argc, argv, NULL) == PY_EXT_MISSING && !optional) {
        if (x->instance) {
            py_error(&x->py, "%s has no method '%s'", x->script->s_name, s->s_name);
        } else {
            py_error(&x->py, "no script is loaded");
        }
    }
}

/* The first atom is the inlet: proxy_getinlet() would tell that of a later message. */
static void py_ext_deferred(t_py_ext* x, t_symbol* s, short argc, t_atom* argv)
{
    py_ext_message(x, (long)atom_getlong(argv), s, argc - 1, argv + 1);
}

static void py_ext_dispatch(t_py_ext* x, long inlet, t_symbol* s, long argc, t_atom* argv)
{
    if (systhread_ismainthread()) {
        py_ext_message(x, inlet, s, argc, argv);
        return;
    }
    if (argc >= 32767) { // defer_low() takes a short
        py_error(&x->py, "too many arguments");
        return;
    }
    t_atom atoms_static[PY_MAX_ELEMS];
    t_atom* atoms = atom_dynamic_start(atoms_static, PY_MAX_ELEMS, argc + 1);
    atom_setlong(atoms, inlet);
    for (long i = 0; i < argc; i++) {
        atoms[i + 1] = argv[i];
    }
    defer_low(x, (method)py_ext_deferred, s, (short)(argc + 1), atoms);
    atom_dynamic_end(atoms_static, atoms);
}

static void py_ext_anything(t_py_ext* x, t_symbol* s, long argc, t_atom* argv)
{
    py_ext_dispatch(x, proxy_getinlet((t_object*)x), s, argc, argv);
}

static void py_ext_list(t_py_ext* x, t_symbol* s, long argc, t_atom* argv)
{
    py_ext_anything(x, gensym("list"), argc, argv);
}

static void py_ext_bang(t_py_ext* x)
{
    py_ext_anything(x, gensym("bang"), 0, NULL);
}

static void py_ext_int(t_py_ext* x, t_atom_long n)
{
    t_atom a;
    atom_setlong(&a, n);
    py_ext_anything(x, gensym("int"), 1, &a);
}

static void py_ext_float(t_py_ext* x, double f)
{
    t_atom a;
    atom_setfloat(&a, f);
    py_ext_anything(x, gensym("float"), 1, &a);
}

static void py_ext_assist(t_py_ext* x, void* b, long io, long i, char* s)
{
    if (io == ASSIST_INLET) {
        snprintf_zero(s, ASSIST_MAX_STRING_LEN, i ? "messages to the script: self.inlet is %ld"
                                                  : "messages to the script, reload, load", i);
    } else {
        snprintf_zero(s, ASSIST_MAX_STRING_LEN, "self._outlets[%ld]", i);
    }
}

/*--------------------------------------------------------------------------*/
/* [preset] and [pattr] */

/* [preset] is storing: the script's preset() answers with api.preset_store(). */
static void py_ext_preset(t_py_ext* x)
{
    if (!systhread_ismainthread()) {
        py_error(&x->py, "preset: store from the main thread");
        return;
    }
    int storing = x->py.preset.storing;
    x->py.preset.storing = 1;
    py_ext_call(x, "preset", 0, 0, 0, NULL, NULL);
    x->py.preset.storing = storing;
}

static int py_ext_to_atom(PyObject* item, t_atom* a)
{
    if (PyLong_Check(item)) { // also bool
        long long n = PyLong_AsLongLong(item);
        atom_setlong(a, (t_atom_long)n);
        return !(n == -1 && PyErr_Occurred());
    }
    if (PyFloat_Check(item)) {
        atom_setfloat(a, PyFloat_AsDouble(item));
        return 1;
    }
    if (PyUnicode_Check(item)) {
        const char* text = PyUnicode_AsUTF8(item);
        atom_setsym(a, text ? gensym(text) : gensym(""));
        return text != NULL;
    }
    PyErr_SetString(PyExc_TypeError, "getvalue: return an int, float, bool or str, or a list of them");
    return 0;
}

/* Returns the number of atoms: 0 for None, -1 with an exception set. */
static long py_ext_to_atoms(PyObject* value, t_atom* out)
{
    if (value == Py_None) {
        return 0;
    }
    if (!PyList_Check(value) && !PyTuple_Check(value)) {
        return py_ext_to_atom(value, out) ? 1 : -1;
    }
    Py_ssize_t n = PySequence_Size(value);
    if (n > PY_EXT_MAX_VALUE) {
        PyErr_Format(PyExc_ValueError, "getvalue: at most %d items, got %zd", PY_EXT_MAX_VALUE, n);
        return -1;
    }
    for (Py_ssize_t i = 0; i < n; i++) {
        PyObject* item = PySequence_GetItem(value, i);
        int ok = item && py_ext_to_atom(item, out + i);
        Py_XDECREF(item);
        if (!ok) {
            return -1;
        }
    }
    return (long)n;
}

/* Ask the script for its value, and keep it. */
static void py_ext_refresh_value(t_py_ext* x)
{
    t_atom atoms[PY_EXT_MAX_VALUE];
    long n = 0;
    PyObject* value = NULL;
    PyGILState_STATE gstate = PyGILState_Ensure(); // for value
    if (py_ext_call(x, "getvalue", 0, x->inlet, 0, NULL, &value) == PY_EXT_CALLED) {
        n = py_ext_to_atoms(value, atoms);
        if (n < 0) {
            py_ext_report(x, "error in getvalue");
            n = 0;
        }
        Py_DECREF(value);
    }
    PyGILState_Release(gstate);
    critical_enter(0);
    x->value_count = n;
    memcpy(x->value, atoms, n * sizeof(t_atom));
    critical_exit(0);
}

static t_max_err py_ext_getvalueof(t_py_ext* x, long* argc, t_atom** argv)
{
    if (!argc || !argv) {
        return MAX_ERR_GENERIC;
    }
    if (systhread_ismainthread()) {
        py_ext_refresh_value(x);
    }
    t_atom atoms[PY_EXT_MAX_VALUE];
    critical_enter(0);
    long n = x->value_count;
    memcpy(atoms, x->value, n * sizeof(t_atom));
    critical_exit(0);
    if (n && (!*argv || *argc < n)) { // the caller can pass its own memory; it frees ours
        *argv = (t_atom*)sysmem_newptr(n * (long)sizeof(t_atom));
    }
    if (!n || !*argv) {
        *argc = 0;
        return n ? MAX_ERR_OUT_OF_MEM : MAX_ERR_GENERIC;
    }
    memcpy(*argv, atoms, n * sizeof(t_atom));
    *argc = n;
    return MAX_ERR_NONE;
}

static t_max_err py_ext_setvalueof(t_py_ext* x, long argc, t_atom* argv)
{
    py_ext_dispatch(x, 0, gensym("setvalue"), argc, argv);
    return MAX_ERR_NONE;
}

/* For api.value_changed(), with the GIL held. Returns 0 if x is not a [py_ext]. */
int py_ext_value_changed(t_py* x)
{
    if (object_classname(x) != gensym("py_ext")) {
        return 0;
    }
    PyThreadState* tstate = py_gil_detach();
    object_notify(x, gensym("modified"), NULL);
    py_gil_attach(tstate);
    return 1;
}

/*--------------------------------------------------------------------------*/
/* The editor */

/* Save the text. Returns whether x runs the saved file. */
static int py_ext_save(t_py_ext* x, const char* text)
{
    t_editor* window = &x->py.editor.window;
    if (!py_save(&x->py, text)) {
        return 0;
    }
    if (window->path != x->path || strcmp(window->filename, x->filename) != 0) {
        object_post((t_object*)x, "saved %s: this object now runs %s", window->filename, x->filename);
        return 0;
    }
    py_ext_watch(x); // a new watcher does not see this change
    return 1;
}

static void py_ext_on_editor(t_py_ext* x, long event, const char* text, const char* path)
{
    switch (event) {
    case EDITOR_SAVE:
        if (py_ext_save(x, text)) {
            py_ext_reload(x);
        }
        break;
    case EDITOR_REVERT:
        py_read_text(&x->py);
        break;
    case EDITOR_CLOSE:
        // A reload resets the script's state: only after an edit. Not now: the window is being freed.
        if (x->py.editor.window.modified && *text && py_ext_save(x, text)) {
            qelem_set(x->py.editor.run_qelem);
        }
        break;
    }
}

static void py_ext_dblclick(t_py_ext* x)
{
    t_editor* window = &x->py.editor.window;
    if (!x->filename[0]) {
        py_error(&x->py, "no script: use [py_ext script.py]");
        return;
    }
    if (!window->patcher) {
        editor_set_file(window, x->filename, x->path);
        if (!py_read_text(&x->py)) {
            return;
        }
        window->modified = false;
    }
    if (!editor_open(window, window->filename, py_editor_buttons(&x->py), py_text(&x->py))) {
        py_error(&x->py, "py_code is missing: edit the script in another editor, with @autowatch 1");
    }
}

/*--------------------------------------------------------------------------*/
/* Class */

static void py_ext_free(t_py_ext* x)
{
    if (x->watcher) {
        object_free(x->watcher);
    }
    if (x->py.python.globals) {
        py_scope scope;
        py_begin(&x->py, &scope);
        py_clocks_close(&x->py, 0, UINT64_MAX);
        py_ext_release_wrappers(x);
        Py_CLEAR(x->instance);
        py_end(&scope);
        atomic_fetch_sub(&py_ext_count, 1);
    }
    for (long i = 1; i < x->num_inlets; i++) {
        object_free(x->inlets[i]);
    }
    for (long i = 0; i < x->num_outlets; i++) {
        py_unschedule(x->outlets[i]);
    }
    py_free(&x->py);
}

static void* py_ext_new(t_symbol* s, long argc, t_atom* argv)
{
    t_py_ext* x = (t_py_ext*)object_alloc(py_ext_class);
    if (!x) {
        return NULL;
    }
    x->py.p_outlet_left = x->py.p_outlet_middle = x->py.p_outlet_right = NULL;
    x->instance = x->wrappers = NULL;
    x->num_inlets = x->num_outlets = 0;
    x->proxy_inlet = x->inlet = 0;
    x->script = x->next = gensym("");
    x->filename[0] = x->pathname[0] = '\0';
    x->autowatch = 0;
    x->watcher = NULL;
    x->value_count = 0;

    t_symbol* name = py_name_arg(argc, argv);
    if (!py_setup(&x->py, name ? name : symbol_unique(), (editor_handler)py_ext_on_editor,
                  (method)py_ext_load_next)) {
        object_free(x);
        return NULL;
    }
    atomic_fetch_add(&py_ext_count, 1);

    t_dictionary* dict = (t_dictionary*)gensym("#D")->s_thing;
    if (dict) {
        attr_dictionary_process(x, dict);
    }
    attr_args_process(x, (short)argc, argv);

    long inlets = 1;
    long outlets = 1;
    py_ext_file file;
    py_scope scope;
    if (attr_args_offset((short)argc, argv) < 1 || atom_gettype(argv) != A_SYM) {
        py_error(&x->py, "no script: use [py_ext script.py]");
    } else if (py_ext_locate(x, atom_getsym(argv), &file)) {
        py_ext_use_file(x, atom_getsym(argv), &file); // also if it fails: Save reloads it
        py_begin(&x->py, &scope);
        x->instance = py_ext_run(x, file.pathname, &inlets, &outlets);
        if (!x->instance) {
            inlets = outlets = 1;
            py_clocks_close(&x->py, 0, UINT64_MAX);
        }
        py_end(&scope);
    } else {
        x->script = atom_getsym(argv); // for reload, once the file exists
    }

    // both are made from right to left
    for (long i = outlets; i-- > 0;) {
        x->outlets[i] = outlet_new(x, NULL);
    }
    for (long i = inlets; i-- > 1;) {
        x->inlets[i] = proxy_new(x, i, &x->proxy_inlet);
    }
    x->num_outlets = outlets;
    x->num_inlets = inlets;
    x->py.p_outlet_left = x->outlets[0];
    if (x->instance) {
        py_begin(&x->py, &scope);
        py_ext_connect(x);
        py_end(&scope);
    }
    return x;
}

static void py_ext_class_init(void)
{
    t_class* c = class_new("py_ext", (method)py_ext_new, (method)py_ext_free, sizeof(t_py_ext), 0L, A_GIMME, 0);

    class_addmethod(c, (method)py_ext_bang,        "bang",        0);
    class_addmethod(c, (method)py_ext_int,         "int",         A_LONG,   0);
    class_addmethod(c, (method)py_ext_float,       "float",       A_FLOAT,  0);
    class_addmethod(c, (method)py_ext_list,        "list",        A_GIMME,  0);
    class_addmethod(c, (method)py_ext_anything,    "anything",    A_GIMME,  0);
    class_addmethod(c, (method)py_ext_reload,      "reload",      0);
    class_addmethod(c, (method)py_ext_load,        "load",        A_DEFSYM, 0);
    class_addmethod(c, (method)py_ext_preset,      "preset",      0);
    class_addmethod(c, (method)py_ext_getvalueof,  "getvalueof",  A_CANT,   0);
    class_addmethod(c, (method)py_ext_setvalueof,  "setvalueof",  A_CANT,   0);
    class_addmethod(c, (method)py_ext_assist,      "assist",      A_CANT,   0);
    class_addmethod(c, (method)py_ext_dblclick,    "dblclick",    A_CANT,   0);
    class_addmethod(c, (method)py_ext_filechanged, "filechanged", A_CANT,   0);
    class_addmethod(c, (method)py_notify,          "notify",      A_CANT,   0);

    // [py_repl @py <name>] works in the script's namespace
    class_addmethod(c, (method)py_repl_abi,        "repl_abi",       A_CANT, 0);
    class_addmethod(c, (method)py_repl_run,        "repl_run",       A_CANT, 0);
    class_addmethod(c, (method)py_repl_complete,   "repl_complete",  A_CANT, 0);
    class_addmethod(c, (method)py_repl_names,      "repl_names",     A_CANT, 0);
    class_addmethod(c, (method)py_repl_interrupt,  "repl_interrupt", A_CANT, 0);

    CLASS_ATTR_SYM(c,       "name", 0, t_py, obj.name);
    CLASS_ATTR_ACCESSORS(c, "name", NULL, py_name_attr_set);

    CLASS_ATTR_LONG(c,        "autowatch", 0, t_py_ext, autowatch);
    CLASS_ATTR_STYLE_LABEL(c, "autowatch", 0, "onoff", "reload when the script's file changes");
    CLASS_ATTR_ACCESSORS(c,   "autowatch", NULL, py_ext_autowatch_set);
    CLASS_ATTR_SAVE(c,        "autowatch", 0);

    CLASS_ATTR_LONG(c,      "max_execution_time", 0, t_py, security.max_execution_time);
    CLASS_ATTR_LABEL(c,     "max_execution_time", 0, "stop code that runs longer (ms, 0 = never)");
    CLASS_ATTR_ACCESSORS(c, "max_execution_time", NULL, py_max_execution_time_set);
    CLASS_ATTR_SAVE(c,      "max_execution_time", 0);

    class_register(CLASS_BOX, c);
    py_ext_class = c;
}

#endif // PY_EXT_H
