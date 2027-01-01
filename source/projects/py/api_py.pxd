# api_py.pxd

from cpython.ref cimport PyObject
cimport api_max as mx
cimport api_msp as mp

from libc.stdint cimport uintptr_t


cdef extern from "py_version.h":
    const char* PY_MXO_VERSION

cdef extern from "py.h":

    cdef int PY_MAX_ERROR
    cdef int PY_MAX_ELEMS
    cdef int PY_ATTRS_WITH_DEFAULTS
    cdef int PY_CHECK_REFS

    # Globals

    cdef mx.t_class* py_class                # global pointer to object class
    cdef int py_global_obj_count             # when 0 then free interpreter
    cdef mx.t_hashtab* py_global_registry    # global object lookups

    # Datastructures

    ctypedef struct t_py

    # Object creation and destruction Methods

    void* py_new(mx.t_symbol* s, long argc, mx.t_atom* argv)
    void py_free(t_py* x)
    void py_init(t_py* x)

    # Attribute Getters / Setters and Helpers

    mx.t_max_err py_pythonpath_attr_get(t_py *x, mx.t_object *attr, long *argc, mx.t_atom **argv)
    mx.t_max_err py_pythonpath_attr_set(t_py *x, mx.t_object *attr, long argc, mx.t_atom *argv)
    mx.t_max_err py_pythonpath_add(t_py* x, mx.t_symbol* path)
    mx.t_max_err py_get(t_py* x, mx.t_symbol* s)

    # Logging

    void py_info(t_py* x, char* fmt, ...)
    void py_debug(t_py* x, char* fmt, ...)
    void py_error(t_py* x, char* fmt, ...)
    void py_postargs(mx.t_symbol *s, long argc, mx.t_atom *argv)

    # Helpers

    void py_init_builtins(t_py* x)
    mx.t_max_err py_eval_text(t_py* x, long argc, mx.t_atom* argv)

    # api module helpers 

    mx.t_hashtab* py_get_global_registry()
    t_py* py_running_object()
    PyObject* py_get_outlet_object(t_py* x)
    void py_set_outlet_object(t_py* x, PyObject* outlet)
    int py_preset_store(t_py* x, mx.t_symbol* message, long ac, mx.t_atom* av)

    # api.schedule, api.Clock and api.TimeObject

    cdef struct py_clock:
        pass
    int py_schedule(double at, void* outlet, mx.t_symbol* message, long ac, mx.t_atom* av)
    long py_unschedule(void* outlet)
    py_clock* py_clock_new(t_py* x, PyObject* obj)
    void py_clock_free(py_clock* c)
    int py_clock_delay(py_clock* c, double ms)
    void py_clock_unset(py_clock* c)
    py_clock* py_timer_new(t_py* x, PyObject* obj, mx.t_symbol* transport)
    mx.t_timeobject* py_timer_time(py_clock* c)
    mx.t_timeobject* py_timer_quantize(py_clock* c)

    # api.Buffer

    cdef struct py_buffer:
        pass
    py_buffer* py_buffer_new(t_py* x, mx.t_symbol* name)
    void py_buffer_free(py_buffer* b)
    bint py_buffer_owned(py_buffer* b)
    mp.t_buffer_obj* py_buffer_get(py_buffer* b)
    float* py_buffer_lock(py_buffer* b, mp.t_buffer_obj* obj, int view, long* epoch) nogil
    void py_buffer_unlock(py_buffer* b, int view, long epoch) nogil
    void py_buffer_set(py_buffer* b, mx.t_symbol* name)

    # objects that wrappers borrow

    cdef struct py_objref:
        pass
    py_objref* py_objref_new(void* obj)
    void* py_objref_get(py_objref* r)
    void py_objref_release(py_objref* r)
    void py_objref_forget(void* obj)

    # Path helpers

    mx.t_string* py_get_path_to_external(mx.t_class* c, char* subpath)
    mx.t_string* py_get_path_to_package(mx.t_class* c, char* subpath)
    mx.t_max_err py_locate_path_from_symbol(t_py* x, mx.t_symbol* s)
    void path_join(char* destination, const char* path1, const char* path2)

    # Side-effect helpers

    void py_bang(t_py* x)
    void py_bang_success(t_py* x)
    void py_bang_failure(t_py* x)
    void* get_outlet(t_py* x)
    void* py_ext_outlet(t_py* x, long i)
    int py_ext_value_changed(t_py* x)

    # Common handlers

    void py_handle_error(t_py* x, char* fmt, ...)
    mx.t_max_err py_handle_float_output(t_py* x, PyObject* pval)
    mx.t_max_err py_handle_long_output(t_py* x, PyObject* pval)
    mx.t_max_err py_handle_string_output(t_py* x, PyObject* pval)
    mx.t_max_err py_handle_list_output(t_py* x, PyObject* pval)
    mx.t_max_err py_handle_dict_output(t_py* x, PyObject* pval)
    mx.t_max_err py_handle_output(t_py* x, PyObject* pval)

    # Core Python Methods

    mx.t_max_err py_import(t_py* x, mx.t_symbol* s)
    mx.t_max_err py_eval(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)
    mx.t_max_err py_exec(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)
    mx.t_max_err py_execfile(t_py* x, mx.t_symbol* s)

    # Extra Python Methods

    mx.t_max_err py_assign(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)
    mx.t_max_err py_call(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)
    mx.t_max_err py_code(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)
    mx.t_max_err py_pipe(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)
    mx.t_max_err py_fold(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)
    mx.t_max_err py_shell(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)
    mx.t_max_err py_anything(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)

    # Information Methods 

    void py_count(t_py* x)
    void py_metadata(t_py* x)
    void py_assist(t_py* x, void* b, long m, long a, char* s)

    # Time-based Methods

    mx.t_max_err py_task(t_py* x)
    mx.t_max_err py_sched(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)

    # Interobject Methods

    mx.t_max_err py_send(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)
    void py_scan(t_py* x)
    long py_scan_callback(t_py* x, mx.t_object* obj)

    # Code editor Methods

    void py_read(t_py* x, mx.t_symbol* s)
    void py_load(t_py* x, mx.t_symbol* s) # read(f) -> execfile(f)
    void py_doread(t_py* x, mx.t_symbol* s, long argc, mx.t_atom* argv)
    void py_dblclick(t_py* x)
    void py_run(t_py* x)
    void py_edclose(t_py* x, char** text, long size)
    mx.t_max_err py_edsave(t_py* x, char** text, long size)
    void py_okclose(t_py* x, char *s, short *result)

    # max datastructure support methods

    # dict
    void py_appendtodict(t_py* x, mx.t_dictionary* dict)


