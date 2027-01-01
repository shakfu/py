/* py_objref.h - tells the api wrappers when Max frees their object. SPDX-License-Identifier: MIT
 *
 * One hidden object, the watcher, attaches to each Max object that a wrapper borrows,
 * and gets "free" from it. It lives until Max quits. The py object of the script
 * could do this, but then its wrappers would end with it, and those made on a Python
 * thread have no such object.
 *
 * Included by py.c. Functions need the GIL, except the notify method: Max can free an
 * object on any thread, so the mutex guards the table and the entries.
 */
#ifndef PY_OBJREF_H
#define PY_OBJREF_H

typedef struct py_objref {
    void* obj;             // NULL: Max freed it
    long refs;             // the wrappers that use this entry
    struct py_objref* next;
} py_objref;

#define PY_OBJREF_BUCKETS 1024 // scan_objects() wraps every object of a patcher

static py_objref* py_objrefs[PY_OBJREF_BUCKETS]; // stays until the object is freed
static t_systhread_mutex py_objref_mutex = NULL;
static t_class* py_watcher_class = NULL;
static t_object* py_watcher = NULL;

/* With the mutex. The link to the entry of obj, or to the NULL at the end. */
static py_objref** py_objref_find(void* obj)
{
    py_objref** p = &py_objrefs[((t_ptr_uint)obj >> 4) % PY_OBJREF_BUCKETS];
    while (*p && (*p)->obj != obj) {
        p = &(*p)->next;
    }
    return p;
}

/* obj is freed, or its clients are detached: the watcher hears no more of it. */
void py_objref_forget(void* obj)
{
    if (!py_objref_mutex) {
        return;
    }
    systhread_mutex_lock(py_objref_mutex);
    py_objref** p = py_objref_find(obj);
    py_objref* r = *p;
    if (r) {
        *p = r->next;
        r->obj = NULL;
        if (r->refs == 0) {
            sysmem_freeptr(r);
        }
    }
    systhread_mutex_unlock(py_objref_mutex);
}

static t_max_err py_watcher_notify(t_object* x, t_symbol* s, t_symbol* msg, void* sender, void* data)
{
    if (msg == gensym("free")) {
        py_objref_forget(sender);
    }
    return MAX_ERR_NONE;
}

static void* py_watcher_new(void)
{
    return object_alloc(py_watcher_class);
}

/* Called by ext_main. */
static void py_objref_init(void)
{
    if (systhread_mutex_new(&py_objref_mutex, SYSTHREAD_MUTEX_NORMAL) != MAX_ERR_NONE) {
        py_objref_mutex = NULL;
        return;
    }
    py_watcher_class = class_new("py_watcher", (method)py_watcher_new, NULL, sizeof(t_object), NULL, 0);
    class_addmethod(py_watcher_class, (method)py_watcher_notify, "notify", A_CANT, 0);
    class_register(CLASS_NOBOX, py_watcher_class);
}

static int py_objref_attach(void* obj)
{
    t_symbol *space = NULL, *name = NULL;
    if (object_findregisteredbyptr(&space, &name, obj) == MAX_ERR_NONE && name) {
        return object_attach_byptr(py_watcher, obj) == MAX_ERR_NONE;
    }
    return object_attach_byptr_register(py_watcher, obj, CLASS_NOBOX) == MAX_ERR_NONE;
}

/* NULL: Max cannot tell when obj is freed. */
struct py_objref* py_objref_new(void* obj)
{
    if (!py_objref_mutex || (!py_watcher && !(py_watcher = (t_object*)py_watcher_new()))) {
        return NULL;
    }
    systhread_mutex_lock(py_objref_mutex);
    py_objref* r = *py_objref_find(obj);
    if (r) {
        r->refs++;
    }
    systhread_mutex_unlock(py_objref_mutex);
    if (r) {
        return r;
    }

    r = (py_objref*)sysmem_newptrclear(sizeof(py_objref));
    if (!r) {
        return NULL;
    }
    r->obj = obj;
    r->refs = 1;
    systhread_mutex_lock(py_objref_mutex);
    *py_objref_find(obj) = r; // the GIL is held: still no entry
    systhread_mutex_unlock(py_objref_mutex);
    if (!py_objref_attach(obj)) { // without the mutex: it can notify
        r->refs = 0;
        py_objref_forget(obj);
        return NULL;
    }
    return r;
}

/* The object, or NULL if Max freed it. */
void* py_objref_get(struct py_objref* r)
{
    systhread_mutex_lock(py_objref_mutex);
    void* obj = r->obj;
    systhread_mutex_unlock(py_objref_mutex);
    return obj;
}

/* For the destructor of a wrapper. */
void py_objref_release(struct py_objref* r)
{
    systhread_mutex_lock(py_objref_mutex);
    if (--r->refs == 0 && !r->obj) {
        sysmem_freeptr(r);
    }
    systhread_mutex_unlock(py_objref_mutex);
}

#endif // PY_OBJREF_H
