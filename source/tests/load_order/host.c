// A fake Max that loads two built externals and checks that they share Python.
// Usage: host <first.mxo> <second.mxo>. Built and run by run.sh.
#include "ext.h"
#include "ext_obex.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#undef gensym
#undef object_new
#undef object_method

static char out[65536];    // what outlets send and pyjs returns
static char errors[65536]; // error() and object_error()
static int fails;

static void append(char* dst, const char* fmt, va_list va) { size_t n = strlen(dst); vsnprintf(dst + n, 65536 - n, fmt, va); }
static void sent(const char* fmt, ...) { va_list va; va_start(va, fmt); append(out, fmt, va); va_end(va); }
static void sent_atoms(long ac, const t_atom* av)
{
    for (long i = 0; i < ac; i++) {
        if (av[i].a_type == A_LONG) sent("%ld ", (long)av[i].a_w.w_long);
        else if (av[i].a_type == A_FLOAT) sent("%g ", av[i].a_w.w_float);
        else if (av[i].a_type == A_SYM) sent("%s ", av[i].a_w.w_sym->s_name);
    }
}

/* ---- the Max functions that matter here; run.sh generates the others ---- */

t_symbol* gensym(C74_CONST char* s)
{
    static t_symbol* table[8192];
    static int n;
    for (int i = 0; i < n; i++) if (!strcmp(table[i]->s_name, s)) return table[i];
    table[n] = calloc(1, sizeof(t_symbol));
    table[n]->s_name = strdup(s);
    return table[n++];
}
t_symbol* gensym_tr(C74_CONST char* s) { return gensym(s); }
t_symbol* symbol_unique(void) { static int n; char name[32]; snprintf(name, sizeof name, "u%09d", ++n); return gensym(name); }

t_max_err atom_setlong(t_atom* a, t_atom_long b) { a->a_type = A_LONG; a->a_w.w_long = b; return 0; }
t_max_err atom_setfloat(t_atom* a, double b) { a->a_type = A_FLOAT; a->a_w.w_float = b; return 0; }
t_max_err atom_setsym(t_atom* a, t_symbol* b) { a->a_type = A_SYM; a->a_w.w_sym = b; return 0; }
t_max_err atom_setobj(t_atom* a, void* b) { a->a_type = A_OBJ; a->a_w.w_obj = b; return 0; }
long atom_gettype(C74_CONST t_atom* a) { return a->a_type; }
t_atom_long atom_getlong(C74_CONST t_atom* a) { return a->a_type == A_FLOAT ? (t_atom_long)a->a_w.w_float : a->a_w.w_long; }
t_atom_float atom_getfloat(C74_CONST t_atom* a) { return a->a_type == A_LONG ? (double)a->a_w.w_long : a->a_w.w_float; }
t_symbol* atom_getsym(C74_CONST t_atom* a) { return a->a_type == A_SYM ? a->a_w.w_sym : gensym(""); }
t_max_err atom_gettext(long ac, t_atom* av, long* size, char** text, long flags)
{
    char saved[65536];
    strcpy(saved, out); out[0] = 0;
    sent_atoms(ac, av);
    *text = strdup(out); *size = (long)strlen(out) + 1;
    strcpy(out, saved);
    return 0;
}
t_atom* atom_dynamic_start(C74_CONST t_atom* s, long max, long n) { return calloc(n, sizeof(t_atom)); }
void atom_dynamic_end(C74_CONST t_atom* s, t_atom* a) { free(a); }
t_ptr sysmem_newptr(t_ptr_size n) { return malloc(n); }
t_ptr sysmem_newptrclear(t_ptr_size n) { return calloc(1, n); }
void sysmem_freeptr(void* p) { free(p); }
int snprintf_zero(char* b, size_t n, C74_CONST char* f, ...) { va_list v; va_start(v, f); int r = vsnprintf(b, n, f, v); va_end(v); return r; }
char* strncpy_zero(char* d, C74_CONST char* s, long n) { snprintf(d, n, "%s", s); return d; }
t_string* string_new(C74_CONST char* s) { char* p = calloc(1, 8192); strcpy(p, s); return (t_string*)p; }
void string_append(t_string* x, C74_CONST char* s) { strcat((char*)x, s); }
const char* string_getptr(t_string* x) { return (const char*)x; }
static char folder[2048]; // of the externals
t_max_err path_toabsolutesystempath(C74_CONST short p, C74_CONST char* in, char* o) { snprintf(o, MAX_PATH_CHARS, "%s%s", *in == '/' ? "" : folder, in); return 0; }
void path_splitnames(C74_CONST char* p, char* a, char* b) { *a = *b = 0; }

t_symbol* object_attr_getsym(void* x, t_symbol* s) { return gensym(""); }
t_max_err object_obex_lookup(void* x, t_symbol* s, t_object** v) { static char storage[4096]; *v = (t_object*)storage; return 0; }
short systhread_ismainthread(void) { return 1; }
long systhread_mutex_new(void** m, long flags) { *m = calloc(1, 64); return 0; }
// registered names, which [py] looks up
static struct { t_symbol* name; void* x; } registered[256];
void* object_register(t_symbol* ns, t_symbol* s, void* x) { for (int i = 0; i < 256; i++) if (!registered[i].x) { registered[i].name = s; registered[i].x = x; break; } return x; }
void* object_findregistered(t_symbol* ns, t_symbol* s) { for (int i = 0; i < 256; i++) if (registered[i].x && registered[i].name == s) return registered[i].x; return NULL; }
t_max_err object_unregister(void* x) { for (int i = 0; i < 256; i++) if (registered[i].x == x) registered[i].x = NULL; return 0; }

void post(C74_CONST char* f, ...) {}
void object_post(t_object* x, C74_CONST char* f, ...) {}
void error(C74_CONST char* f, ...) { va_list va; va_start(va, f); append(errors, f, va); va_end(va); }
void object_error(t_object* x, C74_CONST char* f, ...) { va_list va; va_start(va, f); append(errors, f, va); va_end(va); }

void* outlet_bang(t_outlet* o) { return o; }
void* outlet_int(t_outlet* o, t_atom_long n) { sent("%ld ", (long)n); return o; }
void* outlet_float(t_outlet* o, double f) { sent("%g ", f); return o; }
void* outlet_anything(t_outlet* o, t_symbol* s, short ac, t_atom* av) { sent("%s ", s->s_name); sent_atoms(ac, av); return o; }
void* outlet_list(t_outlet* o, t_symbol* s, short ac, t_atom* av) { sent_atoms(ac, av); return o; }

/* ---- classes ---- */

typedef struct { const char* name; method fn; short type; } entry;
typedef struct { t_class* c; const char* name; void* (*make)(t_symbol*, long, t_atom*); void (*destroy)(void*); long size; entry methods[128]; int count; } cls;
static cls classes[64];
static int class_count;
static cls* class_rec(C74_CONST t_class* c) { for (int i = 0; i < class_count; i++) if (classes[i].c == c) return &classes[i]; return NULL; }
static cls* class_named(const char* name) { for (int i = 0; i < class_count; i++) if (!strcmp(classes[i].name, name)) return &classes[i]; return NULL; }

t_class* class_new(C74_CONST char* name, C74_CONST method mnew, C74_CONST method mfree, long size, C74_CONST method menu, short type, ...)
{
    cls* c = &classes[class_count++];
    c->c = calloc(1, sizeof(t_class) + 4096);
    c->c->c_sym = gensym(name);
    c->name = strdup(name); c->make = (void*)mnew; c->destroy = (void*)mfree; c->size = size;
    return c->c;
}
t_max_err class_addmethod(t_class* k, C74_CONST method m, C74_CONST char* name, ...)
{
    va_list va; va_start(va, name);
    cls* c = class_rec(k);
    c->methods[c->count++] = (entry){strdup(name), m, (short)va_arg(va, int)};
    va_end(va);
    return 0;
}
static cls* owner[256]; static void* objects[256];
void* object_alloc(t_class* c)
{
    cls* k = class_rec(c);
    void* x = calloc(1, k->size);
    for (int i = 0; i < 256; i++) if (!objects[i]) { objects[i] = x; owner[i] = k; break; }
    return x;
}
static cls* class_of(void* x) { for (int i = 0; i < 256; i++) if (x && objects[i] == x) return owner[i]; return NULL; }
t_max_err object_free(void* x)
{
    cls* k = class_of(x);
    if (!k) return 0;
    if (k->destroy) k->destroy(x);
    for (int i = 0; i < 256; i++) if (objects[i] == x) objects[i] = NULL;
    free(x);
    return 0;
}
// pyjs returns its results in an atomarray
void* object_new_imp(void* ns, void* name, void* a, void* b, void* c, void* d, void* e, void* f, void* g, void* h)
{
    if (name == gensym("atomarray")) sent_atoms((long)a, b);
    return calloc(1, 4096);
}

/* ---- checks ---- */

static const char *first, *second, *step = "";
static void check(int ok, const char* what)
{
    if (ok) return;
    fails++;
    printf("FAIL %s + %s: %s: %s\n  sent: %s\n  errors: %s\n", first, second, step, what, out, errors);
}

static struct { const char* name; void* lib; } loaded[2];
static int loaded_count;
// a function of the Python that an external uses: self-contained builds have their own
static void* python(const char* external, const char* function)
{
    for (int i = 0; i < loaded_count; i++)
        if (!strcmp(loaded[i].name, external)) return dlsym(loaded[i].lib, function);
    return NULL;
}

static void* take_gil(void* done)
{
    for (int i = 0; i < loaded_count; i++) {
        int (*initialized)(void) = (int (*)(void))python(loaded[i].name, "Py_IsInitialized");
        int (*ensure)(void) = (int (*)(void))python(loaded[i].name, "PyGILState_Ensure");
        void (*release)(int) = (void (*)(int))python(loaded[i].name, "PyGILState_Release");
        if (!initialized) continue; // zedit's static-ext build hides its Python
        if (initialized()) release(ensure());
    }
    __atomic_store_n((int*)done, 1, __ATOMIC_SEQ_CST);
    return NULL;
}
// another thread gets the GIL: nothing kept it
static void check_gil(void)
{
    static int done;
    pthread_t t;
    done = 0;
    pthread_create(&t, NULL, take_gil, &done);
    for (int i = 0; i < 300 && !__atomic_load_n(&done, __ATOMIC_SEQ_CST); i++) usleep(10000);
    if (!done) { check(0, "the GIL was not released"); exit(1); }
    pthread_join(t, NULL);
}

static int send(void* x, const char* message, const char* text)
{
    t_atom a, rv = {0};
    cls* c = class_of(x);
    atom_setsym(&a, gensym(text));
    out[0] = errors[0] = 0;
    for (int i = 0; i < c->count; i++) if (!strcmp(c->methods[i].name, message)) {
        void* f = (void*)c->methods[i].fn;
        if (c->methods[i].type == A_SYM) ((void (*)(void*, t_symbol*))f)(x, gensym(text));
        else ((void (*)(void*, t_symbol*, long, t_atom*, t_atom*))f)(x, gensym(message), 1, &a, &rv);
        check_gil();
        return 1;
    }
    return 0;
}

static void use(void* x, const char* when)
{
    step = when;
    send(x, "exec", "v = 6 * 7"); check(!errors[0], "exec");
    send(x, "eval", "v");         check(strstr(out, "42") && !errors[0], "eval");
    if (send(x, "code", "v + 1")) check(strstr(out, "43") && !errors[0], "code");
    send(x, "eval", "1 / 0");     check(strstr(errors, "division by zero") != NULL, "an error is reported");
    send(x, "import", "json");    check(!errors[0], "import");
    send(x, "eval", "len(json.dumps([1]))"); check(strchr(out, '3') && !errors[0], "the imported module");
}

// pyjs has no api, and does not see the one that py imported
static void refuses_api(void* x)
{
    if (strcmp(class_of(x)->name, "pyjs")) return;
    step = "pyjs";
    const char* code[][2] = {{"exec", "import api"}, {"exec", "from api import out"}, {"import", "api"}, {"exec", "__import__(name='api')"}};
    int shared = python("py", "Py_IsInitialized") == python("pyjs", "Py_IsInitialized");
    for (int i = 0; i < 4; i++) { send(x, code[i][0], code[i][1]); check(strstr(errors, shared ? "only for py" : "No module named 'api'") != NULL, code[i][1]); }
    send(x, "eval", "int('api' in globals())"); check(strchr(out, '0') && !errors[0], "no api in the namespace");
    send(x, "exec", "import os.path, xml.dom as d"); check(!errors[0], "other imports");
    if (class_named("py")) return;
    send(x, "exec", "import sys, tempfile; t = tempfile.TemporaryDirectory(); sys.path.insert(0, t.name); f = open(t.name + '/api.py', 'w'); n = f.write('mine = 7'); f.close()");
    send(x, "exec", "import api; from api import mine"); check(!errors[0], "a user's api.py");
    send(x, "import", "api"); check(!errors[0], "a user's api.py, by message");
    send(x, "eval", "api.mine + mine"); check(strstr(out, "14") && !errors[0], "its contents");
    send(x, "exec", "del sys.modules['api'], sys.path[0], api, mine; t.cleanup()"); check(!errors[0], "clean up");
}

static void* create(const char* name, const char* when)
{
    step = when;
    errors[0] = 0;
    void* x = class_named(name)->make(gensym(name), 0, NULL);
    if (!x) { check(0, "create"); exit(1); }
    check(!errors[0], "create without errors");
    check_gil();
    return x;
}

static char* load(const char* path)
{
    char file[4096], *name = strdup(strrchr(path, '/') + 1);
    *strrchr(name, '.') = 0;
    if (class_named(name)) return name;
    snprintf(file, sizeof file, "%s/Contents/MacOS/%s", path, name);
    void* lib = dlopen(file, RTLD_NOW | RTLD_LOCAL);
    if (!lib) { printf("FAIL %s\n", dlerror()); exit(1); }
    loaded[loaded_count].name = name;
    loaded[loaded_count++].lib = lib;
    ((void (*)(void*))dlsym(lib, "ext_main"))(NULL);
    return name;
}

int main(int argc, char** argv)
{
    if (argc != 3) return 2;
    alarm(60);
    first = second = "";
    snprintf(folder, sizeof folder, "%.*s", (int)(strrchr(argv[1], '/') + 1 - argv[1]), argv[1]);
    first = load(argv[1]);
    void* a = create(first, "first"); use(a, "first");
    second = load(argv[2]);
    void* b = create(second, "second"); use(b, "second"); use(a, "first, beside second");
    if (!strcmp(first, "py"))  { step = "py"; send(a, "exec", "import api"); check(!errors[0], "import api"); }
    if (!strcmp(second, "py")) { step = "py"; send(b, "exec", "import api"); check(!errors[0], "import api"); }
    refuses_api(a); refuses_api(b);
    if (!strcmp(first, "py"))  { step = "py, after pyjs refused"; send(a, "exec", "import api"); check(!errors[0], "import api"); }
    object_free(a); check_gil(); use(b, "second, first deleted");
    a = create(first, "first again"); use(a, "first again");
    object_free(b); check_gil(); use(a, "first again, second deleted");
    object_free(a); check_gil();
    b = create(second, "second again, after all were deleted"); use(b, "second again, after all were deleted");
    object_free(b); check_gil();
    fflush(stdout);
    _exit(fails != 0);
}
