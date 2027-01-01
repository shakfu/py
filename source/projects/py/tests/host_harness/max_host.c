// SPDX-License-Identifier: MIT
#include "max_host.h"
#include "ext_buffer.h"
#include "ext_dictobj.h"
#include "ext_path.h"
#include "ext_sysfile.h"
#include "ext_systhread.h"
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
double host_now;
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
static entry methods[128];
static int method_count;
static attr* attrs[64];
static int attr_count;
static t_class* py_cls;
static method py_make, py_destroy;
static long py_size;

t_class* class_new(C74_CONST char* name, C74_CONST method mnew, C74_CONST method mfree, long size, C74_CONST method menu, short type, ...)
{
    py_cls = calloc(1, sizeof(t_class) + 4096);
    py_cls->c_sym = gensym(name);
    py_make = mnew; py_destroy = mfree; py_size = size;
    return py_cls;
}
t_max_err class_addmethod(t_class* c, C74_CONST method m, C74_CONST char* name, ...) { methods[method_count++] = (entry){strdup(name), m}; return 0; }
t_max_err class_register(t_symbol* ns, t_class* c) { return 0; }
t_object* attr_offset_new(C74_CONST char* name, C74_CONST t_symbol* type, long flags, C74_CONST method get, C74_CONST method set, long offset)
{
    attr* a = calloc(1, sizeof *a);
    a->name = gensym(name); a->type = (t_symbol*)type; a->offset = offset; a->set = set;
    return (t_object*)a;
}
t_max_err class_addattr(t_class* c, t_object* a) { attrs[attr_count++] = (attr*)a; return 0; }
void* class_attr_get(t_class* c, t_symbol* name)
{
    for (int i = 0; i < attr_count; i++) if (attrs[i]->name == name) return attrs[i];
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
    attr* a = class_attr_get(py_cls, name);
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

void* object_alloc(t_class* c) { void* x = calloc(1, py_size); object_know(x, "py"); return x; }
void* object_register(t_symbol* ns, t_symbol* s, void* x)
{
    for (int i = 0; i < 256; i++) if (!regs[i].x) { regs[i] = (reg){s, x}; break; }
    return x;
}
t_max_err object_unregister(void* x) { for (int i = 0; i < 256; i++) if (regs[i].x == x) regs[i].x = NULL; return 0; }
void* object_findregistered(t_symbol* ns, t_symbol* s) { for (int i = 0; i < 256; i++) if (regs[i].x && regs[i].name == s) return regs[i].x; return NULL; }
static int fake_patcher, fake_box;
t_max_err object_obex_lookup(void* x, t_symbol* s, t_object** v) { *v = (t_object*)(!strcmp(s->s_name, "#P") ? &fake_patcher : &fake_box); return 0; }
t_symbol* object_attr_getsym(void* x, t_symbol* s)
{
    attr* a = class_attr_get(py_cls, s);
    return a ? *(t_symbol**)((char*)x + a->offset) : gensym("");
}
t_max_err object_attr_setchar(void* x, t_symbol* s, char c) { return 0; }
t_max_err object_attr_setsym(void* x, t_symbol* s, t_symbol* v) { if (s == gensym("title")) strncpy_zero(host_window_title, v->s_name, 256); return 0; }
t_max_err jbox_set_varname(t_object* b, t_symbol* s) { return 0; }
t_hashtab* hashtab_new(long n) { return calloc(1, 64); }
void hashtab_flags(t_hashtab* x, long f) {}
t_max_err hashtab_chuck(t_hashtab* x) { free(x); return 0; }
/* a hashtab holds one entry: the patcher has one named box */
t_max_err hashtab_clear(t_hashtab* x) { memset(x, 0, 64); return 0; }
t_max_err hashtab_store(t_hashtab* x, t_symbol* k, t_object* v) { ((void**)x)[0] = k; ((void**)x)[1] = v; return 0; }
t_max_err hashtab_lookup(t_hashtab* x, t_symbol* k, t_object** v) { *v = ((void**)x)[0] == k ? ((void**)x)[1] : NULL; return *v ? 0 : MAX_ERR_GENERIC; }
const char* host_scripting_name = "";
t_symbol* jbox_get_varname(t_object* b) { return gensym(host_scripting_name); }
t_object* jbox_get_object(t_object* b) { return b; }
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

typedef struct { const char* name; int dead; } outlet;
static outlet* made[3];
static int made_count;
static void* outlet_make(void) { outlet* o = calloc(1, sizeof *o); o->name = ((const char*[]){"right", "middle", "left"})[made_count % 3]; made[made_count++ % 3] = o; return o; }
void* bangout(void* x) { return outlet_make(); }
void* outlet_new(void* x, C74_CONST char* s) { return outlet_make(); }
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
void* outlet_float(t_outlet* o, double f) { t_atom a; atom_setfloat(&a, f); return output(o, "float", 1, &a); }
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

typedef struct fclock { char kind; void* obj; method fn; double at; int set; struct fclock* next; } fclock;
static fclock* clocks;
static fclock* make_clock(char kind, void* obj, method fn)
{
    fclock* c = calloc(1, sizeof *c);
    *c = (fclock){kind, obj, fn, 0, 0, clocks};
    object_know(c, kind == 'c' ? "clock" : "qelem");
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

static void run_clocks(double until)
{
    for (;;) {
        pthread_mutex_lock(&host_lock);
        fclock* first = NULL;
        for (fclock* c = clocks; c; c = c->next) if (c->kind == 'c' && c->set && c->at <= until && (!first || c->at < first->at)) first = c;
        if (first) { first->set = 0; if (first->at > host_now) host_now = first->at; }
        pthread_mutex_unlock(&host_lock);
        if (!first) break;
        ((void (*)(void*))first->fn)(first->obj);
    }
    host_now = until;
}
static void* run_thread(void* until) { run_clocks(*(double*)until); return NULL; }
void host_scheduler(double until) { pthread_t t; pthread_create(&t, NULL, run_thread, &until); pthread_join(t, NULL); }
void host_qelems(void)
{
    for (fclock* c = clocks; c;) {
        if (c->kind == 'q' && c->set) { c->set = 0; ((void (*)(void*))c->fn)(c->obj); c = clocks; }
        else c = c->next;
    }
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
void* object_new_imp(void* a, void* b, void* c, void* d, void* e, void* f, void* g, void* h, void* i, void* j) { object_know(calloc(1, 8), "jed"); append(host_errors, sizeof host_errors, "jed opened\n"); return calloc(1, 8); }
t_object* newobject_fromdictionary(t_object* p, t_dictionary* d) { object_know(&fake_editor_box, host_has_py_code ? "py_code" : "juibogus"); return (t_object*)&fake_editor_box; }
t_max_err object_attach_byptr_register(void* x, void* o, t_symbol* ns) { window_owner = x; return 0; }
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
    const char* name = ((t_symbol*)sym)->s_name;
    for (int i = 0; i < attr_count; i++)
        if (attrs[i] == x) {
            if (!strcmp(name, "setmethod") && p1 == gensym("set")) attrs[i]->set = (method)p2;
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
static method find_method(const char* name) { for (int i = 0; i < method_count; i++) if (!strcmp(methods[i].name, name)) return methods[i].fn; return NULL; }
static void notify(void* x, const char* msg, void* sender, void* data) { ((void (*)(void*, t_symbol*, t_symbol*, void*, void*))find_method("notify"))(x, gensym(""), gensym(msg), sender, data); }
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
t_max_err object_free(void* x)
{
    const char* cls;
    if (!x) return 0;
    if (x == &fake_window) { window_open = 0; return 0; }
    cls = object_classname(x)->s_name;
    if (!strcmp(cls, "clock")) { clock_remove(x); return 0; }
    if (!strcmp(cls, "buffer_ref")) buffer_ref_forget(x);
    if (!strcmp(cls, "py")) ((void (*)(void*))py_destroy)(x);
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
    if (s == gensym("sizeinsamps")) { b->frames = atom_getlong(av); b->samples = realloc(b->samples, b->frames * sizeof(float)); }
    if (s == gensym("name") && atom_getsym(av) != b->name) { buffer_tell(b, "globalsymbol_unbinding"); b->name = atom_getsym(av); buffer_tell(b, "globalsymbol_binding"); }
    return 0;
}

/* ---- what the tests call ---- */

void* host_create(const char* args)
{
    t_atom av[64];
    return ((void* (*)(t_symbol*, long, t_atom*))py_make)(gensym("py"), parse(args, av), av);
}
void host_delete(void* x) { object_free(x); }
static void send(void* x, const char* message, long ac, t_atom* av)
{
    static const char* plain[] = {"bang", "run", "preset", "dblclick", "clear_cache", "reload"};
    static const char* symbol[] = {"import", "execfile", "read", "load", "set_function", "cachefile"};
    method fn = find_method(message);
    for (int i = 0; i < 6; i++) if (!strcmp(message, plain[i])) { ((void (*)(void*))fn)(x); return; }
    for (int i = 0; i < 6; i++) if (!strcmp(message, symbol[i])) { ((void (*)(void*, t_symbol*))fn)(x, ac ? atom_getsym(av) : gensym("")); return; }
    if (!strcmp(message, "int")) { ((void (*)(void*, long))fn)(x, atom_getlong(av)); return; }
    if (!strcmp(message, "float")) { ((void (*)(void*, double))fn)(x, atom_getfloat(av)); return; }
    if (class_attr_get(py_cls, gensym(message))) { attr_set(x, gensym(message), ac, av); return; }
    ((void (*)(void*, t_symbol*, long, t_atom*))(fn ? fn : find_method("anything")))(x, gensym(message), ac, av);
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
