// SPDX-License-Identifier: MIT
#include "max_host.h"
#include "ext_buffer.h"
#include "ext_critical.h"
#include "ext_dictobj.h"
#include "ext_path.h"
#include "ext_sysfile.h"
#include "ext_systhread.h"
#include "ext_time.h"
#include "jpatcher_api.h"
#include "../../py_editor_abi.h"

#include <limits.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#undef gensym
#undef clock_new
#undef object_method
#undef object_new

char host_out[65536], host_errors[65536], host_preset[4096], host_root[1024], host_dialog[1024];
double host_now, host_float;
int host_has_py_code = 1;
void (*host_on_output)(void*);

static pthread_mutex_t host_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;

static void append(char* dst, size_t cap, const char* fmt, ...)
{
    size_t n = strlen(dst);
    va_list va;
    va_start(va, fmt);
    vsnprintf(dst + n, cap - n, fmt, va);
    va_end(va);
}

/* ---- symbols, atoms, memory ---- */

t_symbol* gensym(const char* s)
{
    static t_symbol* table[8192];
    static int n;
    pthread_mutex_lock(&host_lock);
    int i = 0;
    while (i < n && strcmp(table[i]->s_name, s)) i++;
    if (i == n) {
        table[n] = calloc(1, sizeof(t_symbol));
        table[n++]->s_name = strdup(s);
    }
    pthread_mutex_unlock(&host_lock);
    return table[i];
}
t_symbol* gensym_tr(const char* s) { return gensym(s); }
t_symbol* symbol_unique(void)
{
    static int n;
    char name[32];
    snprintf(name, sizeof name, "u%09d", ++n);
    return gensym(name);
}

t_max_err atom_setlong(t_atom* a, t_atom_long b) { a->a_type = A_LONG; a->a_w.w_long = b; return 0; }
t_max_err atom_setfloat(t_atom* a, double b) { a->a_type = A_FLOAT; a->a_w.w_float = b; return 0; }
t_max_err atom_setsym(t_atom* a, t_symbol* b) { a->a_type = A_SYM; a->a_w.w_sym = b; return 0; }
t_max_err atom_setobj(t_atom* a, void* b) { a->a_type = A_OBJ; a->a_w.w_obj = b; return 0; }
long atom_gettype(C74_CONST t_atom* a) { return a->a_type; }
t_atom_long atom_getlong(C74_CONST t_atom* a) { return a->a_type == A_FLOAT ? (t_atom_long)a->a_w.w_float : a->a_type == A_LONG ? a->a_w.w_long : 0; }
t_atom_float atom_getfloat(C74_CONST t_atom* a) { return a->a_type == A_LONG ? (double)a->a_w.w_long : a->a_type == A_FLOAT ? a->a_w.w_float : 0; }
t_symbol* atom_getsym(C74_CONST t_atom* a) { return a->a_type == A_SYM ? a->a_w.w_sym : gensym(""); }

static void print_atoms(char* dst, size_t cap, long ac, const t_atom* av)
{
    for (long i = 0; i < ac; i++) {
        const char* sep = i ? " " : "";
        if (av[i].a_type == A_LONG) append(dst, cap, "%s%ld", sep, (long)av[i].a_w.w_long);
        else if (av[i].a_type == A_FLOAT) append(dst, cap, "%s%g", sep, av[i].a_w.w_float);
        else append(dst, cap, "%s%s", sep, av[i].a_w.w_sym->s_name);
    }
}
t_max_err atom_gettext(long ac, t_atom* av, long* size, char** text, long flags)
{
    *text = calloc(1, *size = 65536);
    print_atoms(*text, *size, ac, av);
    return 0;
}
t_atom* atom_dynamic_start(C74_CONST t_atom* s, long max, long n) { return calloc(n, sizeof(t_atom)); }
void atom_dynamic_end(C74_CONST t_atom* s, t_atom* a) { free(a); }

t_ptr sysmem_newptr(t_ptr_size n) { return malloc(n); }
t_ptr sysmem_newptrclear(t_ptr_size n) { return calloc(1, n); }
void sysmem_freeptr(void* p) { free(p); }
void sysmem_copyptr(const void* a, void* b, t_ptr_size n) { memcpy(b, a, n); }
typedef struct { char* p; long size; } handle;
t_handle sysmem_newhandleclear(t_ptr_uint n) { handle* h = malloc(sizeof *h); h->p = calloc(1, n ? n : 1); h->size = n; return (t_handle)h; }
void sysmem_freehandle(t_handle h) { free(((handle*)h)->p); free(h); }
t_ptr_size sysmem_handlesize(t_handle h) { return ((handle*)h)->size; }

int snprintf_zero(char* b, size_t n, C74_CONST char* f, ...) { va_list v; va_start(v, f); int r = vsnprintf(b, n, f, v); va_end(v); return r; }
char* strncpy_zero(char* d, C74_CONST char* s, long n) { snprintf(d, n, "%s", s); return d; }

/* ---- classes and attributes ---- */

typedef struct { const char* name; method fn; } entry;
typedef struct { t_object ob; t_symbol *name, *type; long offset; method set; } attr;
typedef struct { t_class* c; const char* name; method make, destroy; long size; entry methods[96]; int method_count; attr* attrs[32]; int attr_count; } cls;
static cls classes[5]; // py, py_ext, py_watcher of py_objref.h, and py_timer of py_schedule.h
static int class_count;
static cls* class_named(const char* name) { for (int i = 0; i < class_count; i++) if (!strcmp(classes[i].name, name)) return &classes[i]; return NULL; }
static cls* class_rec(t_class* c) { for (int i = 0; i < class_count; i++) if (classes[i].c == c) return &classes[i]; return NULL; }
t_symbol* object_classname(void* x);
static cls* class_of(void* x) { return class_named(object_classname(x)->s_name); }
static method find_method(cls* c, const char* name) { for (int i = 0; i < c->method_count; i++) if (!strcmp(c->methods[i].name, name)) return c->methods[i].fn; return NULL; }

t_class* class_new(C74_CONST char* name, C74_CONST method mnew, C74_CONST method mfree, long size, C74_CONST method menu, short type, ...)
{
    cls* c = &classes[class_count++];
    *c = (cls){calloc(1, sizeof(t_class) + 4096), strdup(name), mnew, mfree, size};
    c->c->c_sym = gensym(name);
    return c->c;
}
t_max_err class_addmethod(t_class* k, C74_CONST method m, C74_CONST char* name, ...) { cls* c = class_rec(k); c->methods[c->method_count++] = (entry){strdup(name), m}; return 0; }
t_max_err class_register(t_symbol* ns, t_class* c) { return 0; }
t_object* attr_offset_new(C74_CONST char* name, C74_CONST t_symbol* type, long flags, C74_CONST method get, C74_CONST method set, long offset)
{
    attr* a = calloc(1, sizeof *a);
    a->name = gensym(name); a->type = (t_symbol*)type; a->offset = offset; a->set = set;
    return (t_object*)a;
}
t_max_err class_addattr(t_class* k, t_object* a) { cls* c = class_rec(k); c->attrs[c->attr_count++] = (attr*)a; return 0; }
void* class_attr_get(t_class* k, t_symbol* name)
{
    cls* c = class_rec(k);
    for (int i = 0; i < c->attr_count; i++) if (c->attrs[i]->name == name) return c->attrs[i];
    return NULL;
}
t_max_err class_attr_addattr_parse(t_class* c, C74_CONST char* a, C74_CONST char* b, t_symbol* t, long f, C74_CONST char* p) { return 0; }
t_max_err class_attr_addattr_format(t_class* c, C74_CONST char* a, C74_CONST char* b, C74_CONST t_symbol* t, long f, C74_CONST char* p, ...) { return 0; }
t_max_err object_attr_touch(t_object* x, t_symbol* n) { return 0; }

static long parse(const char* text, t_atom* av)
{
    char* copy = strdup(text);
    long n = 0;
    for (char* w = strtok(copy, " "); w; w = strtok(NULL, " ")) {
        char* end;
        long i = strtol(w, &end, 10);
        if (!*end) { atom_setlong(av + n++, i); continue; }
        double d = strtod(w, &end);
        if (!*end) atom_setfloat(av + n++, d); else atom_setsym(av + n++, gensym(w));
    }
    free(copy);
    return n;
}
static void attr_set(void* x, t_symbol* name, long ac, t_atom* av)
{
    attr* a = class_attr_get(class_of(x)->c, name);
    if (!a) { append(host_errors, sizeof host_errors, "no attribute %s\n", name->s_name); return; }
    if (a->set) { ((t_max_err (*)(void*, void*, long, t_atom*))a->set)(x, a, ac, av); return; }
    if (a->type == gensym("symbol")) *(t_symbol**)((char*)x + a->offset) = atom_getsym(av);
    else *(long*)((char*)x + a->offset) = atom_getlong(av);
}
void host_attr(void* x, const char* name, const char* args)
{
    t_atom av[64];
    attr_set(x, gensym(name), parse(args, av), av);
}
long attr_args_offset(short ac, t_atom* av)
{
    short i = 0;
    while (i < ac && atom_getsym(av + i)->s_name[0] != '@') i++;
    return i;
}
void attr_args_process(void* x, short ac, t_atom* av)
{
    for (long i = attr_args_offset(ac, av); i < ac;) {
        long j = i + 1;
        while (j < ac && atom_getsym(av + j)->s_name[0] != '@') j++;
        attr_set(x, gensym(atom_getsym(av + i)->s_name + 1), j - i - 1, av + i + 1);
        i = j;
    }
}

/* ---- objects ---- */

typedef struct { t_symbol* name; void* x; } reg;
static reg regs[256];
typedef struct { void* x; t_symbol* cls; } known;
static known objects[1024];
static int object_count;
static void object_know(void* x, const char* cls)
{
    for (int i = 0; i < object_count; i++) if (!objects[i].x || objects[i].x == x) { objects[i] = (known){x, gensym(cls)}; return; }
    objects[object_count++] = (known){x, gensym(cls)};
}
t_symbol* object_classname(void* x)
{
    for (int i = 0; i < object_count; i++) if (objects[i].x == x) return objects[i].cls;
    return gensym("");
}
static void object_forget(void* x) { for (int i = 0; i < object_count; i++) if (objects[i].x == x) objects[i].x = NULL; }

void* object_alloc(t_class* c) { cls* k = class_rec(c); void* x = calloc(1, k->size); object_know(x, k->name); return x; }
void* object_register(t_symbol* ns, t_symbol* s, void* x)
{
    for (int i = 0; i < 256; i++) if (!regs[i].x) { regs[i] = (reg){s, x}; break; }
    return x;
}
/* clients attached to registered objects */
static struct { void *client, *x; } attached[1024];
long host_attached;
static void detach_all(void* x) { for (int i = 0; i < 1024; i++) if (attached[i].x == x) { attached[i].x = NULL; host_attached--; } }
t_max_err object_unregister(void* x) { detach_all(x); for (int i = 0; i < 256; i++) if (regs[i].x == x) regs[i].x = NULL; return 0; }
void* object_findregistered(t_symbol* ns, t_symbol* s) { for (int i = 0; i < 256; i++) if (regs[i].x && regs[i].name == s) return regs[i].x; return NULL; }
static t_object fake_patcher, fake_box;

/* objects of a patcher that a test can delete */
typedef struct { t_object ob; t_symbol* name; long calls; } fake_object;
typedef struct { t_object ob; fake_object* object; } fake_boxed;
static fake_boxed* boxes[8]; // Max registers a box itself, but not the object in it
static fake_boxed* boxed(void* x) { for (int i = 0; i < 8; i++) if (boxes[i] && (boxes[i] == x || boxes[i]->object == x)) return boxes[i]; return NULL; }
void host_object_new(const char* cls, const char* name)
{
    fake_boxed* b = calloc(1, sizeof *b);
    b->object = calloc(1, sizeof *b->object);
    b->object->name = gensym(name);
    object_know(b, "box"); object_know(b->object, cls);
    for (int i = 0; i < 8; i++) if (!boxes[i]) { boxes[i] = b; break; }
    object_register(NULL, gensym("box"), b);
}
static void tell_free(void* x)
{
    for (int i = 0; i < 1024; i++) if (attached[i].x == x) ((t_max_err (*)(void*, t_symbol*, t_symbol*, void*, void*))find_method(class_of(attached[i].client), "notify"))(attached[i].client, gensym(""), gensym("free"), x, NULL);
    object_unregister(x);
}
void host_object_delete(const char* name)
{
    for (int i = 0; i < 8; i++) if (boxes[i] && boxes[i]->object->name == gensym(name)) {
        fake_boxed* b = boxes[i];
        tell_free(b->object); tell_free(b);
        boxes[i] = NULL;
        object_forget(b->object); object_forget(b); free(b->object); free(b);
        return;
    }
}
void host_patcher_delete(void) { tell_free(&fake_patcher); }
static int is_registered(void* x) { for (int i = 0; i < 256; i++) if (regs[i].x == x) return 1; return 0; }
t_max_err object_findregisteredbyptr(t_symbol** ns, t_symbol** s, void* x)
{
    for (int i = 0; i < 256; i++) if (regs[i].x == x) { *s = regs[i].name; return 0; }
    return MAX_ERR_GENERIC;
}
int host_attach_fails;
t_max_err object_attach_byptr(void* client, void* x)
{
    volatile char touched = *(char*)x; // a freed object is a use after free
    if (host_attach_fails || !is_registered(x)) return MAX_ERR_GENERIC;
    for (int i = 0; i < 1024; i++) if (!attached[i].x) { attached[i].client = client; attached[i].x = x; host_attached++; break; }
    return 0;
}
t_object* jpatcher_get_firstobject(t_object* p) { for (int i = 0; i < 8; i++) if (boxes[i]) return (t_object*)boxes[i]; return NULL; }
t_object* jbox_get_nextobject(t_object* b) { int i = 0; while ((void*)boxes[i] != b) i++; while (++i < 8) if (boxes[i]) return (t_object*)boxes[i]; return NULL; }
t_symbol* jbox_get_maxclass(t_object* b) { return object_classname(((fake_boxed*)b)->object); }
t_max_err object_obex_lookup(void* x, t_symbol* s, t_object** v)
{
    *v = !strcmp(s->s_name, "#P") ? &fake_patcher : boxed(x) ? (t_object*)boxed(x) : &fake_box;
    return 0;
}
t_symbol* object_attr_getsym(void* x, t_symbol* s)
{
    if (boxed(x)) return ((fake_object*)x)->name;
    attr* a = class_of(x) ? class_attr_get(class_of(x)->c, s) : NULL;
    return a ? *(t_symbol**)((char*)x + a->offset) : gensym("");
}
t_max_err object_attr_setchar(void* x, t_symbol* s, char c) { return 0; }
const char* host_time_transport;
t_max_err object_attr_setsym(void* x, t_symbol* s, t_symbol* v) { if (s == gensym("transport")) host_time_transport = v->s_name; if (s == gensym("title")) strncpy_zero(host_window_title, v->s_name, 256); return 0; }
t_max_err jbox_set_varname(t_object* b, t_symbol* s) { return 0; }
t_hashtab* hashtab_new(long n) { return calloc(1, 64); }
void hashtab_flags(t_hashtab* x, long f) {}
t_max_err hashtab_chuck(t_hashtab* x) { free(x); return 0; }
/* a hashtab holds one entry: the patcher has one named box */
t_max_err hashtab_clear(t_hashtab* x) { memset(x, 0, 64); return 0; }
t_max_err hashtab_store(t_hashtab* x, t_symbol* k, t_object* v) { ((void**)x)[0] = k; ((void**)x)[1] = v; return 0; }
t_max_err hashtab_lookup(t_hashtab* x, t_symbol* k, t_object** v) { *v = ((void**)x)[0] == k ? ((void**)x)[1] : NULL; return *v ? 0 : MAX_ERR_GENERIC; }
/* a linklist holds 7 items */
t_linklist* linklist_new(void) { return calloc(8, sizeof(void*)); }
void linklist_flags(t_linklist* x, long f) {}
void linklist_chuck(t_linklist* x) { free(x); }
t_atom_long linklist_getsize(t_linklist* x) { return ((long*)x)[0]; }
t_atom_long linklist_append(t_linklist* x, void* o) { long n = ((long*)x)[0]++; ((void**)x)[n + 1] = o; return n; }
void* linklist_getindex(t_linklist* x, long i) { return ((void**)x)[i + 1]; }
const char* host_scripting_name = "";
t_symbol* jbox_get_varname(t_object* b) { return gensym(host_scripting_name); }
t_object* jbox_get_object(t_object* b) { return boxed(b) ? (t_object*)((fake_boxed*)b)->object : b; }
t_object* jbox_get_patcher(t_object* b) { return (t_object*)&fake_patcher; }
t_symbol* jbox_get_id(t_object* b) { return gensym("obj-1"); }
t_max_err jbox_get_patching_rect(t_object* b, t_rect* r) { memset(r, 0, sizeof *r); return 0; }
t_symbol* jpatcher_get_name(t_object* p) { return gensym("patcher"); }
t_string* string_new(C74_CONST char* s) { char* p = calloc(1, 4096); strcpy(p, s); return (t_string*)p; }
void string_append(t_string* x, C74_CONST char* s) { strcat((char*)x, s); }
const char* string_getptr(t_string* x) { return (const char*)x; }

void post(C74_CONST char* f, ...) {}
void (*host_quit)(void*);
void quittask_install(method m, void* a) { host_quit = (void (*)(void*))m; }
void object_post(t_object* x, C74_CONST char* f, ...) {}
#define LOG_ERROR(f) { char line[4096]; va_list va; va_start(va, f); vsnprintf(line, sizeof line, f, va); va_end(va); append(host_errors, sizeof host_errors, "%s\n", line); }
void error(C74_CONST char* f, ...) LOG_ERROR(f)
void object_error(t_object* x, C74_CONST char* f, ...) LOG_ERROR(f)
void object_warn(t_object* x, C74_CONST char* f, ...) LOG_ERROR(f)

/* ---- outlets: py_new makes right, middle, left ---- */

typedef struct { char name[8]; void* owner; int index; } outlet; // [py_ext]: o0, o1, ...
static outlet* outlets[256];
static int made_count;
static outlet* outlet_know(void* x) { outlet* o = calloc(1, sizeof *o); o->owner = x; for (int i = 0; i < 256; i++) if (!outlets[i]) { outlets[i] = o; break; } return o; }
long host_outlets(void* x) { long n = 0; for (int i = 0; i < 256; i++) n += outlets[i] && outlets[i]->owner == x; return n; }
static void* outlet_make(void* x)
{
    outlet* o = outlet_know(x);
    if (!strcmp(object_classname(x)->s_name, "py")) { strcpy(o->name, ((const char*[]){"right", "middle", "left"})[made_count++ % 3]); return o; }
    for (int i = 0; i < 256; i++) if (outlets[i] && outlets[i]->owner == x && outlets[i] != o) snprintf(outlets[i]->name, 8, "o%d", ++outlets[i]->index);
    strcpy(o->name, "o0");
    return o;
}
void* bangout(void* x) { return outlet_make(x); }
void* outlet_new(void* x, C74_CONST char* s) { return outlet_make(x); }
void* outlet_append(t_object* x, t_symbol* s, t_symbol* c) { outlet* o = outlet_know(x); o->index = host_outlets(x) - 1; snprintf(o->name, 8, "o%d", o->index); return o; }
static void outlet_free(outlet* o) { for (int i = 0; i < 256; i++) if (outlets[i] == o) outlets[i] = NULL; free(o); }
void outlet_delete(void* o) { outlet_free(o); }
static void* output(void* o, const char* what, long ac, const t_atom* av)
{
    pthread_mutex_lock(&host_lock);
    append(host_out, sizeof host_out, "%s %s%s", ((outlet*)o)->name, what, ac ? " " : "");
    print_atoms(host_out, sizeof host_out, ac, av);
    append(host_out, sizeof host_out, "\n");
    pthread_mutex_unlock(&host_lock);
    if (host_on_output) host_on_output(o);
    return o;
}
void* outlet_bang(t_outlet* o) { return output(o, "bang", 0, NULL); }
void* outlet_int(t_outlet* o, t_atom_long n) { t_atom a; atom_setlong(&a, n); return output(o, "int", 1, &a); }
void* outlet_float(t_outlet* o, double f) { host_float = f; t_atom a; atom_setfloat(&a, f); return output(o, "float", 1, &a); }
void* outlet_list(t_outlet* o, t_symbol* s, short ac, t_atom* av) { return output(o, "list", ac, av); }
void* outlet_anything(t_outlet* o, t_symbol* s, short ac, t_atom* av) { return output(o, s->s_name, ac, av); }

void preset_store(char* fmt, ...)
{
    va_list va;
    va_start(va, fmt);
    host_preset[0] = 0;
    va_arg(va, void*);
    for (char* f = fmt + 1; *f; f++) {
        if (*f == 'f') append(host_preset, sizeof host_preset, "%g ", va_arg(va, double));
        else if (*f == 'l') append(host_preset, sizeof host_preset, "%d ", va_arg(va, int));
        else append(host_preset, sizeof host_preset, "%s ", va_arg(va, t_symbol*)->s_name);
    }
    va_end(va);
}

/* ---- threads, clocks, qelems ---- */

short systhread_ismainthread(void) { return pthread_main_np(); }
long systhread_mutex_new(t_systhread_mutex* m, long flags) { pthread_mutex_t* p = malloc(sizeof *p); pthread_mutex_init(p, NULL); *m = (t_systhread_mutex)p; return 0; }
long systhread_mutex_free(t_systhread_mutex m) { free(m); return 0; }
long systhread_mutex_lock(t_systhread_mutex m) { return pthread_mutex_lock((pthread_mutex_t*)m); }
long systhread_mutex_unlock(t_systhread_mutex m) { return pthread_mutex_unlock((pthread_mutex_t*)m); }

typedef struct fclock { char kind; void* obj; method fn; double at; int set; struct fclock* next;
    double value, at_ticks; int fixed, by_ticks; } fclock; // the second line: time objects, kind 't'
static fclock* clocks;
static fclock* make_clock(char kind, void* obj, method fn)
{
    fclock* c = calloc(1, sizeof *c);
    *c = (fclock){kind, obj, fn, 0, 0, clocks};
    object_know(c, kind == 'q' ? "qelem" : "clock");
    pthread_mutex_lock(&host_lock); c->next = clocks; clocks = c; pthread_mutex_unlock(&host_lock);
    return c;
}
t_clock* clock_new(void* obj, method fn) { return (t_clock*)make_clock('c', obj, fn); }
void* qelem_new(void* obj, method fn) { return make_clock('q', obj, fn); }
void clock_fdelay(void* c, double ms) { pthread_mutex_lock(&host_lock); ((fclock*)c)->at = host_now + ms; ((fclock*)c)->set = 1; pthread_mutex_unlock(&host_lock); }
void clock_unset(void* c) { ((fclock*)c)->set = 0; }
void clock_getftime(double* t) { *t = host_now; }
void qelem_set(t_qelem* q) { ((fclock*)q)->set = 1; }
void qelem_unset(t_qelem* q) { ((fclock*)q)->set = 0; }
static void clock_remove(void* c)
{
    pthread_mutex_lock(&host_lock);
    for (fclock** p = &clocks; *p; p = &(*p)->next) if (*p == c) { *p = (*p)->next; break; }
    pthread_mutex_unlock(&host_lock);
    object_forget(c);
    free(c);
}
void qelem_free(t_qelem* q) { clock_remove(q); }
long host_clock_count(void) { long n = 0; for (fclock* c = clocks; c; c = c->next) n++; return n; }

/* ---- transport and time objects ---- */

static double tempo = 120, tick_base, tick_since; // position tick_base at host time tick_since
static int running;
static double tick_ms(void) { return 60000 / tempo / 480; }
static double tick_now(void) { return tick_base + (running ? (host_now - tick_since) / tick_ms() : 0); }
static double tick_due(fclock* c) { return running ? host_now + (c->at_ticks - tick_now()) * tick_ms() : 1e300; }
void host_transport(int run, double bpm)
{
    tick_base = tick_now(); tick_since = host_now; running = run; tempo = bpm;
    for (fclock* c = clocks; c; c = c->next) if (c->by_ticks) c->at = tick_due(c);
}
long host_itm_refs;
static int the_itm;
void* itm_getglobal(void) { return &the_itm; }
void* itm_getnamed(t_symbol* s, void* scheduler, t_symbol* source, long create) { return &the_itm; }
t_symbol* itm_getname(t_itm* x) { return gensym("internal"); }
void itm_reference(t_itm* x) { host_itm_refs++; }
void itm_dereference(t_itm* x) { host_itm_refs--; }
double itm_gettempo(t_itm* x) { return tempo; }
double itm_getticks(t_itm* x) { return tick_now(); }
double itm_tickstoms(t_itm* x, double n) { return n * tick_ms(); }
void itm_pause(t_itm* x) { host_transport(0, tempo); }
void itm_resume(t_itm* x) { host_transport(1, tempo); }
long itm_getstate(t_itm* x) { return running; }

void class_time_addattr(t_class* c, const char* name, const char* label, long flags) { class_addattr(c, attr_offset_new(name, gensym("time"), 0, NULL, NULL, 0)); }
void* time_new(t_object* owner, t_symbol* name, method tick, long flags)
{
    if (!class_attr_get(class_of(owner)->c, name)) { append(host_errors, sizeof host_errors, "time_new: no attribute %s\n", name->s_name); return NULL; }
    return make_clock('t', owner, tick);
}
void time_setvalue(t_timeobject* o, t_symbol* s, long ac, t_atom* av)
{
    fclock* c = (fclock*)o;
    const char* unit = ac > 1 ? atom_getsym(av + 1)->s_name : "ms";
    int a, b, d, n = 0;
    c->value = atom_getfloat(av); c->fixed = strcmp(unit, "ticks") != 0;
    if (!strcmp(unit, "hz")) c->value = 1000 / c->value;
    if (!strcmp(unit, "samples")) c->value /= 44.1;
    if (atom_gettype(av) != A_SYM) return;
    const char* text = atom_getsym(av)->s_name;
    c->fixed = 0;
    if (sscanf(text, "%d.%d.%d", &a, &b, &d) == 3) c->value = (a * 4 + b) * 480 + d;
    else if (sscanf(text, "%dn%n", &a, &n) == 1 && n) c->value = 1920.0 / a * (text[n] == 'd' ? 1.5 : text[n] == 't' ? 2.0 / 3 : 1);
    else if (sscanf(text, "%d:%d:%d", &a, &b, &d) == 3) { c->value = ((a * 60 + b) * 60 + d) * 1000; c->fixed = 1; }
}
double time_getms(t_timeobject* o) { fclock* c = (fclock*)o; return c->fixed ? c->value : c->value * tick_ms(); }
double time_getticks(t_timeobject* o) { fclock* c = (fclock*)o; return c->fixed ? c->value / tick_ms() : c->value; }
long time_isfixedunit(t_timeobject* o) { return ((fclock*)o)->fixed; }
void* time_getitm(t_timeobject* o) { return &the_itm; }
void time_getphase(t_timeobject* o, double* phase, double* slope, double* ticks)
{
    double n = time_getticks(o) > 0 ? time_getticks(o) : 1, t = tick_now();
    *ticks = t; *slope = 0; *phase = t / n - (long)(t / n);
}
void time_schedule(t_timeobject* o, t_timeobject* quantize)
{
    fclock* c = (fclock*)o;
    pthread_mutex_lock(&host_lock);
    c->by_ticks = !c->fixed;
    c->at = host_now + c->value;
    if (c->by_ticks) {
        double grid = quantize ? ((fclock*)quantize)->value : 0;
        c->at_ticks = tick_now() + c->value;
        if (grid > 0) c->at_ticks = (long)(c->at_ticks / grid + 0.5) * grid;
        c->at = tick_due(c);
    }
    c->set = 1;
    pthread_mutex_unlock(&host_lock);
}
void time_stop(t_timeobject* o) { pthread_mutex_lock(&host_lock); ((fclock*)o)->set = 0; pthread_mutex_unlock(&host_lock); }
void time_tick(t_timeobject* o) { fclock* c = (fclock*)o; int set = c->set; ((void (*)(void*))c->fn)(c->obj); if (set) time_schedule(o, NULL); }

static void run_clocks(double until)
{
    for (;;) {
        pthread_mutex_lock(&host_lock);
        fclock* first = NULL;
        for (fclock* c = clocks; c; c = c->next) if (c->kind != 'q' && c->set && c->at <= until && (!first || c->at < first->at)) first = c;
        if (first) { first->set = 0; if (first->at > host_now) host_now = first->at; }
        pthread_mutex_unlock(&host_lock);
        if (!first) break;
        ((void (*)(void*))first->fn)(first->obj);
    }
    host_now = until;
}
static void* run_thread(void* until) { run_clocks(*(double*)until); return NULL; }
void host_scheduler(double until) { pthread_t t; pthread_create(&t, NULL, run_thread, &until); pthread_join(t, NULL); }
typedef struct deferred { void* x; method fn; t_symbol* s; short ac; t_atom* av; struct deferred* next; } deferred;
static deferred* queue;
void* defer_low(void* x, method fn, t_symbol* s, short ac, t_atom* av)
{
    deferred* d = calloc(1, sizeof *d);
    *d = (deferred){x, fn, s, ac, calloc(ac + 1, sizeof(t_atom))};
    if (ac) memcpy(d->av, av, ac * sizeof(t_atom));
    pthread_mutex_lock(&host_lock);
    deferred** p = &queue;
    while (*p) p = &(*p)->next;
    *p = d;
    pthread_mutex_unlock(&host_lock);
    return NULL;
}
static void run_deferred(void)
{
    while (queue) {
        deferred* d = queue;
        queue = d->next;
        if (d->x) ((void (*)(void*, t_symbol*, short, t_atom*))d->fn)(d->x, d->s, d->ac, d->av);
        free(d->av); free(d);
    }
}
void host_qelems(void)
{
    for (fclock* c = clocks; c;) {
        if (c->kind == 'q' && c->set) { c->set = 0; ((void (*)(void*))c->fn)(c->obj); c = clocks; }
        else c = c->next;
    }
    run_deferred();
}
void host_run(double until, int overdrive)
{
    if (!overdrive) { run_clocks(until); host_qelems(); return; }
    while (host_now < until) { host_scheduler(host_now + 1); host_qelems(); }
}
void* defer(void* x, method fn, t_symbol* s, short ac, t_atom* av) { ((void (*)(void*, t_symbol*, long, t_atom*))fn)(x, s, ac, av); return NULL; }

/* ---- files: a short names a folder ---- */

static char folders[64][1024];
static short folder_count = 1;
static short folder_id(const char* f) { for (short i = 1; i < folder_count; i++) if (!strcmp(folders[i], f)) return i; strcpy(folders[folder_count], f); return folder_count++; }
static short split(char* path) { char* s = strrchr(path, '/'); if (!s) return 0; *s = 0; short id = folder_id(path); memmove(path, s + 1, strlen(s + 1) + 1); return id; }
short class_getpath(t_class* c) { return folder_id(host_root); }
short locatefile_extended(char* n, short* p, t_fourcc* t, C74_CONST t_fourcc* l, short k) { if (access(n, R_OK)) return 1; *p = split(n); return 0; }
short open_dialog(char* n, short* p, t_fourcc* t, t_fourcc* l, short k) { if (!host_dialog[0]) return 1; strcpy(n, host_dialog); *p = split(n); return 0; }
t_max_err path_toabsolutesystempath(C74_CONST short p, C74_CONST char* in, char* out) { if (in[0] == '/') strcpy(out, in); else sprintf(out, "%s/%s", folders[p], in); return 0; }
short path_nameconform(C74_CONST char* a, char* b, long s, long t) { strcpy(b, a); return 0; }
short path_frompathname(C74_CONST char* n, short* p, char* f) { struct stat st; *f = 0; if (stat(n, &st)) return 1; *p = folder_id(n); return 0; }
static short file_open(const char* n, short p, const char* mode, t_filehandle* f) { char path[2048]; path_toabsolutesystempath(p, n, path); *f = (t_filehandle)fopen(path, mode); return *f ? 0 : 1; }
short path_opensysfile(C74_CONST char* n, C74_CONST short p, t_filehandle* f, short perm) { return file_open(n, p, "r", f); }
short path_createsysfile(C74_CONST char* n, short p, t_fourcc t, t_filehandle* f) { return file_open(n, p, "r+", f) ? file_open(n, p, "w", f) : 0; }
t_max_err sysfile_write(t_filehandle f, t_ptr_size* n, const void* b) { *n = fwrite(b, 1, *n, (FILE*)f); return 0; }
t_max_err sysfile_seteof(t_filehandle f, t_ptr_size n) { fflush((FILE*)f); return ftruncate(fileno((FILE*)f), n); }
t_max_err sysfile_close(t_filehandle f) { fclose((FILE*)f); return 0; }
t_max_err sysfile_readtextfile(t_filehandle f, t_handle h, t_ptr_size max, t_sysfile_text_flags flags)
{
    handle* o = (handle*)h;
    free(o->p);
    o->p = calloc(1, 65536);
    o->size = fread(o->p, 1, 65535, (FILE*)f) + 1;
    return 0;
}

/* ---- the editor window ---- */

char host_box_text[65536], host_window_title[256];
long host_box_buttons;
static int fake_window, fake_view, fake_editor_box, window_open, box_modified;
static void* window_owner;

t_dictionary* dictionary_new(void) { void* d = calloc(1, 64); object_know(d, "dictionary"); return d; }
t_max_err dictionary_appendatoms(t_dictionary* d, t_symbol* k, long ac, t_atom* av) { return 0; }
t_max_err dictionary_appendlong(t_dictionary* d, t_symbol* k, t_atom_long v) { return 0; }
t_max_err dictionary_appendsym(t_dictionary* d, t_symbol* k, t_symbol* v) { if (k == gensym("title")) strncpy_zero(host_window_title, v->s_name, 256); return 0; }
void* object_new_typed(t_symbol* ns, t_symbol* c, long ac, t_atom* av) { window_open = 1; return &fake_window; }
void* object_new_imp(void* a, void* b, void* c, void* d, void* e, void* f, void* g, void* h, void* i, void* j)
{
    static char app[64];
    if (b == gensym("max")) return app;
    object_know(calloc(1, 8), "jed"); append(host_errors, sizeof host_errors, "jed opened\n");
    return calloc(1, 8);
}
t_object* newobject_fromdictionary(t_object* p, t_dictionary* d) { object_know(&fake_editor_box, host_has_py_code ? "py_code" : "juibogus"); return (t_object*)&fake_editor_box; }
t_max_err object_attach_byptr_register(void* x, void* o, t_symbol* ns)
{
    if (strcmp(object_classname(x)->s_name, "py_watcher")) { window_owner = x; return 0; }
    if (is_registered(o)) append(host_errors, sizeof host_errors, "registered twice\n");
    if (host_attach_fails) return MAX_ERR_GENERIC;
    object_register(ns, gensym("unique"), o);
    return object_attach_byptr(x, o);
}
t_max_err object_detach_byptr(void* x, void* o) { return 0; }
t_object* jpatcher_get_firstview(t_object* p) { return (t_object*)&fake_view; }
t_max_err patcherview_set_locked(t_object* p, char c) { return 0; }
t_max_err object_attr_get_rect(t_object* o, t_symbol* n, t_rect* r) { *r = (t_rect){0, 0, 1, 1}; return 0; }
t_max_err jbox_set_patching_rect(t_object* b, t_rect* r) { return 0; }
t_max_err jpatcher_set_dirty(t_object* p, char c) { return 0; }
char jpatcher_get_dirty(t_object* p) { return 0; }
void jbox_grabfocus(t_jbox* b) {}
int host_window_open(void) { return window_open; }

void* object_method_imp(void* x, void* sym, void* p1, void* p2, void* p3, void* p4, void* p5, void* p6, void* p7, void* p8)
{
    if (x == &fake_patcher && sym == gensym("iterate")) { ((long (*)(void*, void*))p1)(p2, &fake_box); return NULL; }
    if (x == &fake_patcher && sym == gensym("getnamedbox")) { for (int i = 0; i < 8; i++) if (boxes[i] && boxes[i]->object->name == p1) return boxes[i]; return NULL; }
    const char* name = ((t_symbol*)sym)->s_name;
    for (int k = 0; k < class_count; k++)
        for (int i = 0; i < classes[k].attr_count; i++)
            if (classes[k].attrs[i] == x) {
                if (!strcmp(name, "setmethod") && p1 == gensym("set")) classes[k].attrs[i]->set = (method)p2;
                return NULL;
            }
    if (x == &fake_editor_box) {
        py_editor_state* s = p1;
        if (!strcmp(name, "editor_set")) {
            host_box_buttons = s->buttons;
            if (s->text) strcpy(host_box_text, s->text);
            box_modified = s->modified != 0;
            return (void*)(intptr_t)PY_EDITOR_ABI;
        }
        if (!strcmp(name, "editor_get")) { s->text = host_box_text; s->modified = box_modified; }
    }
    return NULL;
}
static void notify(void* x, const char* msg, void* sender, void* data) { ((void (*)(void*, t_symbol*, t_symbol*, void*, void*))find_method(class_of(x), "notify"))(x, gensym(""), gensym(msg), sender, data); }
void host_box_event(long event, const char* text, const char* path)
{
    py_editor_event e = {event, text, path};
    strcpy(host_box_text, text);
    notify(window_owner, "editor_event", &fake_editor_box, &e);
}
void host_window_close(const char* text, int modified)
{
    strcpy(host_box_text, text);
    box_modified = modified;
    window_open = 0;
    notify(window_owner, "free", &fake_window, NULL);
}

static void buffer_ref_forget(void* r);
static void proxy_forget(void* p);
static void watcher_forget(void* w);
static void object_gone(void* x);
t_max_err object_free(void* x)
{
    const char* name;
    if (!x) return 0;
    if (x == &fake_window) { window_open = 0; return 0; }
    name = object_classname(x)->s_name;
    if (!strcmp(name, "clock")) { clock_remove(x); return 0; }
    if (!strcmp(name, "buffer_ref")) buffer_ref_forget(x);
    if (!strcmp(name, "proxy")) proxy_forget(x);
    if (!strcmp(name, "filewatcher")) watcher_forget(x);
    if (class_named(name)) { if (class_named(name)->destroy) ((void (*)(void*))class_named(name)->destroy)(x); object_gone(x); }
    object_forget(x);
    free(x);
    return 0;
}

/* ---- buffer~ ---- */

typedef struct { t_symbol* name; long frames, locks; float* samples; } fake_buffer;
struct _buffer_ref { void* owner; t_symbol* name; fake_buffer* obj; };
static fake_buffer* buffers[8];
static t_buffer_ref* buffer_refs[64];
long host_buffer_locks, host_buffer_refs, host_buffer_locked_frees;

static fake_buffer* buffer_find(t_symbol* name) { for (int i = 0; i < 8; i++) if (buffers[i] && buffers[i]->name == name) return buffers[i]; return NULL; }
/* tell the owner of each ref to this name: a freed owner or ref is a use after free */
static void buffer_tell(fake_buffer* b, const char* msg)
{
    for (int i = 0; i < 64; i++) if (buffer_refs[i] && buffer_refs[i]->name == b->name) notify(buffer_refs[i]->owner, msg, b, NULL);
}
void host_buffer_new(const char* name, long frames)
{
    fake_buffer* b = calloc(1, sizeof *b);
    *b = (fake_buffer){gensym(name), frames, 0, calloc(frames, sizeof(float))};
    for (int i = 0; i < 8; i++) if (!buffers[i]) { buffers[i] = b; break; }
    buffer_tell(b, "globalsymbol_binding");
}
void host_buffer_delete(const char* name)
{
    fake_buffer* b = buffer_find(gensym(name));
    buffer_tell(b, "globalsymbol_unbinding");
    for (int i = 0; i < 8; i++) if (buffers[i] == b) buffers[i] = NULL;
    if (b->locks) host_buffer_locked_frees++;
    free(b->samples); free(b);
}
t_buffer_ref* buffer_ref_new(t_object* x, t_symbol* name)
{
    t_buffer_ref* r = calloc(1, sizeof *r);
    *r = (t_buffer_ref){x, name, buffer_find(name)};
    object_know(r, "buffer_ref"); host_buffer_refs++;
    for (int i = 0; i < 64; i++) if (!buffer_refs[i]) { buffer_refs[i] = r; break; }
    return r;
}
static void buffer_ref_forget(void* r) { host_buffer_refs--; for (int i = 0; i < 64; i++) if (buffer_refs[i] == r) buffer_refs[i] = NULL; }
void buffer_ref_set(t_buffer_ref* r, t_symbol* name) { if (r->name != name) { r->name = name; r->obj = buffer_find(name); } }
t_buffer_obj* buffer_ref_getobject(t_buffer_ref* r) { return (t_buffer_obj*)r->obj; }
t_max_err buffer_ref_notify(t_buffer_ref* r, t_symbol* s, t_symbol* msg, void* sender, void* data)
{
    if (msg == gensym("globalsymbol_unbinding") && sender == r->obj) r->obj = NULL;
    // as in Max: a ref that lost its buffer~ does not find a new one of that name
    return 0;
}
t_atom_long buffer_getframecount(t_buffer_obj* b) { return ((fake_buffer*)b)->frames; }
t_atom_long buffer_getchannelcount(t_buffer_obj* b) { return 1; }
float* buffer_locksamples(t_buffer_obj* b) { ((fake_buffer*)b)->locks++; host_buffer_locks++; return ((fake_buffer*)b)->samples; }
void buffer_unlocksamples(t_buffer_obj* b) { ((fake_buffer*)b)->locks--; host_buffer_locks--; }
t_max_err buffer_edit_begin(t_buffer_obj* b) { return 0; }
t_max_err buffer_edit_end(t_buffer_obj* b, long valid) { return 0; }
t_max_err buffer_setdirty(t_buffer_obj* b) { return ((fake_buffer*)b)->frames < 0; }
t_max_err object_method_typed(void* x, t_symbol* s, long ac, t_atom* av, t_atom* rv)
{
    fake_buffer* b = x;
    if (boxed(x)) { ((fake_object*)x)->calls++; return 0; }
    if (s == gensym("sizeinsamps")) { b->frames = atom_getlong(av); b->samples = realloc(b->samples, b->frames * sizeof(float)); }
    if (s == gensym("name") && atom_getsym(av) != b->name) { buffer_tell(b, "globalsymbol_unbinding"); b->name = atom_getsym(av); buffer_tell(b, "globalsymbol_binding"); }
    return 0;
}

/* ---- jit.matrix: a name can go, and come back as another matrix ---- */

#include "jit.common.h"
#undef jit_object_method
t_symbol *_jit_sym_class_jit_matrix, *_jit_sym_clear, *_jit_sym_getdata, *_jit_sym_getinfo, *_jit_sym_lock;
typedef struct { t_symbol* name; t_jit_matrix_info info; char* data; long lock; } fake_matrix;
int host_matrix_reuse;
static fake_matrix *matrices[8], *host_matrix_freed; // a new matrix can get the address of a deleted one
void host_matrix_new(const char* name, const char* type, long width, long height)
{
    long size = !strcmp(type, "char") ? 1 : 4;
    fake_matrix* m = host_matrix_freed ? host_matrix_freed : calloc(1, sizeof *m);
    host_matrix_freed = NULL;
    _jit_sym_class_jit_matrix = gensym("class_jit_matrix"); _jit_sym_clear = gensym("clear"); _jit_sym_getdata = gensym("getdata");
    _jit_sym_getinfo = gensym("getinfo"); _jit_sym_lock = gensym("lock");
    m->name = gensym(name);
    m->info.type = gensym(type); m->info.dimcount = 2; m->info.planecount = 1;
    m->info.dim[0] = width; m->info.dim[1] = height; m->info.dimstride[0] = size; m->info.dimstride[1] = size * width;
    m->data = calloc(width * height, size);
    for (int i = 0; i < 8; i++) if (!matrices[i]) { matrices[i] = m; break; }
}
void* jit_object_findregistered(t_symbol* s) { for (int i = 0; i < 8; i++) if (matrices[i] && matrices[i]->name == s) return matrices[i]; return NULL; }
t_symbol* jit_object_findregisteredbyptr(void* x) { for (int i = 0; i < 8; i++) if (matrices[i] && matrices[i] == x) return matrices[i]->name; return NULL; }
void host_matrix_delete(const char* name)
{
    fake_matrix* m = jit_object_findregistered(gensym(name));
    for (int i = 0; i < 8; i++) if (matrices[i] == m) matrices[i] = NULL;
    free(m->data); memset(m, 0, sizeof *m);
    if (host_matrix_reuse) host_matrix_freed = m; else free(m);
}
void host_matrix_rename(const char* name, const char* to) { ((fake_matrix*)jit_object_findregistered(gensym(name)))->name = gensym(to); }
long host_matrix_locks(void) { long n = 0; for (int i = 0; i < 8; i++) if (matrices[i]) n += matrices[i]->lock; return n; }
void* jit_object_method_imp(void* x, void* s, void* p1, void* p2, void* p3, void* p4, void* p5, void* p6, void* p7, void* p8)
{
    fake_matrix* m = x;
    if (s == _jit_sym_getinfo) *(t_jit_matrix_info*)p1 = m->info;
    if (s == _jit_sym_getdata) *(char**)p1 = m->data;
    if (s == _jit_sym_clear) m->data[0] = 0;
    if (s == _jit_sym_lock) { long old = m->lock; m->lock = (long)p1; return (void*)old; }
    return (void*)(intptr_t)(s == _jit_sym_class_jit_matrix && m->name != gensym("not_a_matrix"));
}

/* ---- databases: closing one frees its views ---- */

#include "ext_database.h"
typedef struct { void* views[8]; } fake_db;
long host_db_views;
t_max_err db_open(t_symbol* name, const char* path, t_database** db) { *db = calloc(1, sizeof(fake_db)); return 0; }
t_max_err db_view_create(t_database* db, const char* sql, t_db_view** v)
{
    void** views = ((fake_db*)db)->views;
    if (!strcmp(sql, "bad")) return MAX_ERR_GENERIC;
    while (*views) views++;
    *views = *v = calloc(1, 64); host_db_views++;
    return 0;
}
t_max_err db_view_remove(t_database* db, t_db_view** v)
{
    for (int i = 0; i < 8; i++) if (((fake_db*)db)->views[i] == *v) { ((fake_db*)db)->views[i] = NULL; free(*v); *v = NULL; host_db_views--; return 0; }
    append(host_errors, sizeof host_errors, "a view of another database\n");
    return MAX_ERR_GENERIC;
}
t_max_err db_close(t_database** db)
{
    for (int i = 0; i < 8; i++) if (((fake_db*)*db)->views[i]) { free(((fake_db*)*db)->views[i]); host_db_views--; }
    free(*db); *db = NULL;
    return 0;
}
t_max_err db_view_getresult(t_db_view* v, t_db_result** r) { *(long*)v = 3; *r = (t_db_result*)v; return 0; }
long db_result_numrecords(t_db_result* r) { return *(long*)r; }
t_max_err db_query_table_new(t_database* db, const char* name) { return ((fake_db*)db)->views[7] != NULL; }

/* ---- what the tests call ---- */

void* host_create(const char* args)
{
    t_atom av[64];
    return ((void* (*)(t_symbol*, long, t_atom*))class_named("py")->make)(gensym("py"), parse(args, av), av);
}
void* host_create_ext(const char* args)
{
    t_atom av[64];
    return ((void* (*)(t_symbol*, long, t_atom*))class_named("py_ext")->make)(gensym("py_ext"), parse(args, av), av);
}
void host_delete(void* x) { object_free(x); }
static void send(void* x, const char* message, long ac, t_atom* av)
{
    static const char* plain[] = {"bang", "run", "preset", "dblclick", "clear_cache", "reload"};
    static const char* symbol[] = {"import", "execfile", "read", "load", "set_function", "cachefile"};
    cls* c = class_of(x);
    method fn = find_method(c, message);
    for (int i = 0; fn && i < 6; i++) if (!strcmp(message, plain[i])) { ((void (*)(void*))fn)(x); return; }
    for (int i = 0; fn && i < 6; i++) if (!strcmp(message, symbol[i])) { ((void (*)(void*, t_symbol*))fn)(x, ac ? atom_getsym(av) : gensym("")); return; }
    if (!strcmp(message, "int")) { ((void (*)(void*, long))fn)(x, atom_getlong(av)); return; }
    if (!strcmp(message, "float")) { ((void (*)(void*, double))fn)(x, atom_getfloat(av)); return; }
    if (class_attr_get(c->c, gensym(message))) { attr_set(x, gensym(message), ac, av); return; }
    ((void (*)(void*, t_symbol*, long, t_atom*))(fn ? fn : find_method(c, "anything")))(x, gensym(message), ac, av);
}
void host_send(void* x, const char* message, const char* args)
{
    t_atom av[64];
    send(x, message, parse(args, av), av);
}
void host_send_symbol(void* x, const char* message, const char* text)
{
    t_atom a;
    atom_setsym(&a, gensym(text));
    send(x, message, 1, &a);
}

/* ---- what only [py_ext] uses: proxies, filewatcher, notifications, the value for [pattr] ---- */

typedef struct { void* x; long id; } proxy;
static proxy* proxies[64];
static _Thread_local long current_inlet;
void* proxy_new(void* x, long id, long* stuff)
{
    proxy* p = calloc(1, sizeof *p);
    *p = (proxy){x, id};
    object_know(p, "proxy");
    for (int i = 0; i < 64; i++) if (!proxies[i]) { proxies[i] = p; break; }
    return p;
}
void* proxy_append(t_object* x, long id, long* stuff) { return proxy_new(x, id, stuff); }
void proxy_delete(void* p) { object_free(p); }
long proxy_getinlet(t_object* x) { return current_inlet; }
static void proxy_forget(void* p) { for (int i = 0; i < 64; i++) if (proxies[i] == p) proxies[i] = NULL; }
long host_inlets(void* x) { long n = 1; for (int i = 0; i < 64; i++) n += proxies[i] && proxies[i]->x == x; return n; }
void host_send_inlet(void* x, long inlet, const char* message, const char* args)
{
    long before = current_inlet;
    current_inlet = inlet;
    host_send(x, message, args);
    current_inlet = before;
}
typedef struct { void* x; long inlet; const char *message, *args; } sent;
static void* send_thread(void* p) { sent* s = p; host_send_inlet(s->x, s->inlet, s->message, s->args); return NULL; }
void host_send_scheduler(void* x, long inlet, const char* message, const char* args)
{
    sent s = {x, inlet, message, args};
    pthread_t t;
    pthread_create(&t, NULL, send_thread, &s);
    pthread_join(t, NULL);
}

typedef struct { void* x; char name[1024]; short path; int on; } watcher;
static watcher* watchers[8];
void* filewatcher_new(t_object* x, C74_CONST short path, C74_CONST char* name)
{
    watcher* w = calloc(1, sizeof *w);
    w->x = x; w->path = path; strcpy(w->name, name);
    object_know(w, "filewatcher");
    for (int i = 0; i < 8; i++) if (!watchers[i]) { watchers[i] = w; break; }
    return w;
}
void filewatcher_start(void* w) { ((watcher*)w)->on = 1; }
static void watcher_forget(void* w) { for (int i = 0; i < 8; i++) if (watchers[i] == w) watchers[i] = NULL; }
long host_file_changed(const char* name) // the number of objects told
{
    long n = 0;
    for (int i = 0; i < 8; i++) if (watchers[i] && watchers[i]->on && !strcmp(watchers[i]->name, name)) {
        n++;
        ((void (*)(void*, char*, short))find_method(class_of(watchers[i]->x), "filechanged"))(watchers[i]->x, watchers[i]->name, watchers[i]->path);
    }
    return n;
}

/* Max frees the outlets, and drops deferred calls, of a deleted object */
static void object_gone(void* x)
{
    for (int i = 0; i < 256; i++) if (outlets[i] && outlets[i]->owner == x) { free(outlets[i]); outlets[i] = NULL; }
    for (deferred* d = queue; d; d = d->next) if (d->x == x) d->x = NULL;
    if (host_inlets(x) != 1) append(host_errors, sizeof host_errors, "a proxy is left\n");
    for (int i = 0; i < 8; i++) if (watchers[i] && watchers[i]->x == x) append(host_errors, sizeof host_errors, "a filewatcher is left\n");
}

static pthread_mutex_t critical = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
void critical_enter(t_critical c) { pthread_mutex_lock(&critical); }
void critical_exit(t_critical c) { pthread_mutex_unlock(&critical); }
void (*host_on_modified)(void*);
long host_modified;
t_max_err object_notify(void* x, t_symbol* s, void* data) { host_modified += s == gensym("modified"); if (host_on_modified) host_on_modified(x); return 0; }

const char* host_getvalue(void* x)
{
    static char text[8192];
    long ac = 0;
    t_atom* av = NULL;
    text[0] = 0;
    if (((t_max_err (*)(void*, long*, t_atom**))find_method(class_of(x), "getvalueof"))(x, &ac, &av)) return "none";
    print_atoms(text, sizeof text, ac, av);
    sysmem_freeptr(av);
    return text;
}
static void* getvalue_thread(void* x) { return (void*)host_getvalue(x); }
const char* host_getvalue_scheduler(void* x) { pthread_t t; void* r; pthread_create(&t, NULL, getvalue_thread, x); pthread_join(t, &r); return r; }
void host_setvalue(void* x, const char* args)
{
    t_atom av[64];
    long ac = parse(args, av);
    ((t_max_err (*)(void*, long, t_atom*))find_method(class_of(x), "setvalueof"))(x, ac, av);
}

void* atombuf_new(long ac, t_atom* av)
{
    t_atombuf* b = calloc(1, sizeof *b + (ac + 1) * sizeof(t_atom));
    b->a_argc = ac;
    if (ac) memcpy(b->a_argv, av, ac * sizeof(t_atom));
    return b;
}
void atombuf_free(t_atombuf* b) { free(b); }
