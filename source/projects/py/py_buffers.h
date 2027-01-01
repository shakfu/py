/* py_buffers.h - buffer~ references of api.Buffer. SPDX-License-Identifier: MIT
 *
 * Ported from api_buffer.h in pktpy. A t_buffer_ref learns that its buffer~ was
 * deleted or replaced only through the notify method of its owner, a py object,
 * which must also outlive it. So py_notify calls py_buffers_notify(), and py_free
 * calls py_buffers_release().
 *
 * Included by py.c. Functions need the GIL, except py_buffers_notify() and the lock
 * functions: a buffer~ can notify from any thread, so the mutex guards the list and
 * the locks. No
 * buffer~ function that can wait is called with the mutex held.
 */
#ifndef PY_BUFFERS_H
#define PY_BUFFERS_H

typedef struct py_buffer {
    t_buffer_ref* ref;     // NULL: the py object was deleted
    t_py* owner;
    t_symbol* name;
    t_buffer_obj* locked;  // the buffer~ that the locks are on
    long locks;
    long views;            // the locks that are for a view of the samples
    long epoch;            // changes when the locks are dropped: older ones are void
    struct py_buffer* next;
} py_buffer;

static py_buffer* py_buffers = NULL; // those with a ref
static t_systhread_mutex py_buffers_mutex = NULL;

static t_max_err py_buffers_init(void)
{
    return py_buffers_mutex ? MAX_ERR_NONE : systhread_mutex_new(&py_buffers_mutex, SYSTHREAD_MUTEX_NORMAL);
}

/* Python cannot revoke a view. Not with the mutex. */
static void py_buffer_report(t_symbol* name, const char* what)
{
    error("py: %s '%s' while a view of its samples was in use: do not use the view. "
          "numpy.array(buf) makes a copy that is safe to keep", what, name->s_name);
}

/* With the mutex, while the locked buffer~ still exists. Returns the number of views. */
static long py_buffer_drop_locks(py_buffer* b)
{
    long views = b->views;
    b->views = 0;
    for (; b->locks > 0; b->locks--) {
        buffer_unlocksamples(b->locked);
    }
    b->locked = NULL;
    b->epoch++;
    return views;
}

static void py_buffer_close(py_buffer* b)
{
    if (!b->ref) {
        return;
    }
    systhread_mutex_lock(py_buffers_mutex);
    py_buffer** p = &py_buffers;
    while (*p != b) {
        p = &(*p)->next;
    }
    *p = b->next;
    if (buffer_ref_getobject(b->ref) != b->locked) {
        b->locks = 0; // gone without a notification: nothing to unlock
    }
    long views = py_buffer_drop_locks(b);
    t_buffer_ref* ref = b->ref;
    b->ref = NULL;
    systhread_mutex_unlock(py_buffers_mutex);
    object_free(ref);
    if (views) {
        py_buffer_report(b->name, "the py object was deleted that refers to buffer~");
    }
}

static int py_buffer_open(py_buffer* b)
{
    b->ref = buffer_ref_new((t_object*)b->owner, b->name);
    if (!b->ref) {
        return -1;
    }
    systhread_mutex_lock(py_buffers_mutex);
    b->next = py_buffers;
    py_buffers = b;
    systhread_mutex_unlock(py_buffers_mutex);
    return 0;
}

struct py_buffer* py_buffer_new(t_py* x, t_symbol* name)
{
    py_buffer* b = (py_buffer*)sysmem_newptrclear(sizeof(py_buffer));
    if (!b) {
        return NULL;
    }
    b->owner = x;
    b->name = name;
    if (py_buffer_open(b) != 0) {
        sysmem_freeptr(b);
        return NULL;
    }
    return b;
}

/* For the destructor of api.Buffer. */
void py_buffer_free(struct py_buffer* b)
{
    py_buffer_close(b);
    sysmem_freeptr(b);
}

/* Whether the py object exists. */
int py_buffer_owned(struct py_buffer* b)
{
    return b->ref != NULL;
}

/* The buffer~ of this name, or NULL. */
t_buffer_obj* py_buffer_get(struct py_buffer* b)
{
    t_buffer_obj* obj = b->ref ? buffer_ref_getobject(b->ref) : NULL;
    if (b->ref && !obj) {
        // a ref that lost its buffer~ stays empty when one of that name returns, as
        // after an undo. The old ref goes first: both subscribe b->owner to the name.
        py_buffer_close(b);
        if (py_buffer_open(b) == 0) {
            obj = buffer_ref_getobject(b->ref);
        }
    }
    return obj;
}

/* Lock obj, the buffer~ of b. Returns the samples, or NULL. view: whether Python
 * gets a pointer to them. epoch: for py_buffer_unlock(). Call without the GIL: it can wait. */
float* py_buffer_lock(struct py_buffer* b, t_buffer_obj* obj, int view, long* epoch)
{
    float* samples = buffer_locksamples(obj);
    if (!samples) {
        return NULL;
    }
    systhread_mutex_lock(py_buffers_mutex);
    if (!b->ref) { // the py object was deleted meanwhile
        buffer_unlocksamples(obj);
        samples = NULL;
    } else {
        if (b->locked != obj) {
            b->locks = b->views = 0;
            b->epoch++;
            b->locked = obj;
        }
        b->locks++;
        b->views += view;
        *epoch = b->epoch;
    }
    systhread_mutex_unlock(py_buffers_mutex);
    return samples;
}

/* Undo one lock of this epoch. Does nothing if it was dropped. */
void py_buffer_unlock(struct py_buffer* b, int view, long epoch)
{
    systhread_mutex_lock(py_buffers_mutex);
    if (b->locks > 0 && b->epoch == epoch) {
        if (buffer_ref_getobject(b->ref) == b->locked) {
            buffer_unlocksamples(b->locked);
        }
        b->locks--;
        b->views -= view;
    }
    systhread_mutex_unlock(py_buffers_mutex);
}

/* Refer to another buffer~. */
void py_buffer_set(struct py_buffer* b, t_symbol* name)
{
    systhread_mutex_lock(py_buffers_mutex);
    long views = py_buffer_drop_locks(b);
    systhread_mutex_unlock(py_buffers_mutex);
    if (views) {
        py_buffer_report(b->name, "a Buffer left buffer~");
    }
    b->name = name;
    buffer_ref_set(b->ref, name);
}

static void py_buffers_notify(t_py* x, t_symbol* s, t_symbol* msg, void* sender, void* data)
{
    if (!py_buffers_mutex) {
        return;
    }
    t_symbol* stale = NULL;
    systhread_mutex_lock(py_buffers_mutex);
    for (py_buffer* b = py_buffers; b; b = b->next) {
        if (b->owner == x) {
            buffer_ref_notify(b->ref, s, msg, sender, data);
            // a NumPy view can hold a lock for long: drop it before the buffer~ is freed
            if (b->locks > 0 && buffer_ref_getobject(b->ref) != b->locked
                && py_buffer_drop_locks(b)) {
                stale = b->name;
            }
        }
    }
    systhread_mutex_unlock(py_buffers_mutex);
    if (stale) {
        py_buffer_report(stale, "Max deleted or renamed buffer~");
    }
}

/* Call after the namespace of x is released: its views are not in use any more. */
static void py_buffers_release(t_py* x)
{
    for (py_buffer* b = py_buffers; b; b = b->next) {
        if (b->owner == x && b->views) {
            PyGC_Collect(); // functions keep their namespace alive until then
            break;
        }
    }
    for (py_buffer *b = py_buffers, *next; b; b = next) {
        next = b->next;
        if (b->owner == x) {
            py_buffer_close(b);
        }
    }
}

#endif // PY_BUFFERS_H
