// SPDX-License-Identifier: MIT
// The Max functions py.h links to. Outlets append what they send to
// stub_outlet, and error() to stub_errors. Files are found by absolute path.
#include "ext.h"
#include "ext_obex.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

char stub_outlet[65536];
char stub_errors[65536];
void (*stub_on_outlet)(void); // called for an int output, as a patch cord would

static void append(char* dst, size_t cap, const char* fmt, ...)
{
    size_t n = strlen(dst);
    va_list va;
    va_start(va, fmt);
    vsnprintf(dst + n, cap - n, fmt, va);
    va_end(va);
}
#define OUT(...) append(stub_outlet, sizeof stub_outlet, __VA_ARGS__)

t_symbol* gensym(const char* s)
{
    static t_symbol* table[4096];
    static int n;
    for (int i = 0; i < n; i++)
        if (!strcmp(table[i]->s_name, s)) return table[i];
    t_symbol* sym = calloc(1, sizeof *sym);
    sym->s_name = strdup(s);
    return table[n++] = sym;
}

t_symbol* symbol_unique(void)
{
    static int n;
    char name[32];
    snprintf(name, sizeof name, "u%09d", ++n);
    return gensym(name);
}

void post(C74_CONST char* fmt, ...) { (void)fmt; }
void error(C74_CONST char* fmt, ...)
{
    char line[2048];
    va_list va;
    va_start(va, fmt);
    vsnprintf(line, sizeof line, fmt, va);
    va_end(va);
    append(stub_errors, sizeof stub_errors, "%s\n", line);
}

t_max_err atom_setlong(t_atom* a, t_atom_long b) { a->a_type = A_LONG; a->a_w.w_long = b; return 0; }
t_max_err atom_setfloat(t_atom* a, double b) { a->a_type = A_FLOAT; a->a_w.w_float = b; return 0; }
t_max_err atom_setsym(t_atom* a, t_symbol* b) { a->a_type = A_SYM; a->a_w.w_sym = b; return 0; }
t_atom_long atom_getlong(C74_CONST t_atom* a) { return a->a_w.w_long; }
t_atom_float atom_getfloat(C74_CONST t_atom* a) { return a->a_w.w_float; }
t_symbol* atom_getsym(C74_CONST t_atom* a) { return a->a_w.w_sym; }

static void print_atoms(char* dst, size_t cap, long ac, C74_CONST t_atom* av)
{
    for (long i = 0; i < ac; i++) {
        const char* sep = i ? " " : "";
        if (av[i].a_type == A_LONG) append(dst, cap, "%s%ld", sep, (long)av[i].a_w.w_long);
        else if (av[i].a_type == A_FLOAT) append(dst, cap, "%s%g", sep, av[i].a_w.w_float);
        else append(dst, cap, "%s%s", sep, av[i].a_w.w_sym->s_name);
    }
}

t_max_err atom_gettext(long ac, t_atom* av, long* textsize, char** text, long flags)
{
    (void)flags;
    *text = calloc(1, *textsize = 65536);
    print_atoms(*text, *textsize, ac, av);
    return 0;
}
t_atom* atom_dynamic_start(C74_CONST t_atom* s, long max, long n) { (void)s; (void)max; return calloc(n, sizeof(t_atom)); }
void atom_dynamic_end(C74_CONST t_atom* s, t_atom* a) { (void)s; free(a); }
void sysmem_freeptr(void* p) { free(p); }

void* outlet_int(t_outlet* o, t_atom_long n) { (void)o; OUT("int %ld\n", (long)n); if (stub_on_outlet) stub_on_outlet(); return NULL; }
void* outlet_float(t_outlet* o, double f) { (void)o; OUT("float %g\n", f); return NULL; }
void* outlet_anything(t_outlet* o, t_symbol* s, short ac, t_atom* av) { (void)o; (void)ac; (void)av; OUT("sym %s\n", s->s_name); return NULL; }
void* outlet_list(t_outlet* o, t_symbol* s, short ac, t_atom* av)
{
    (void)o; (void)s;
    OUT("list ");
    print_atoms(stub_outlet, sizeof stub_outlet, ac, av);
    OUT("\n");
    return NULL;
}

int snprintf_zero(char* b, size_t n, C74_CONST char* fmt, ...)
{
    va_list va;
    va_start(va, fmt);
    int r = vsnprintf(b, n, fmt, va);
    va_end(va);
    return r;
}
char* strncpy_zero(char* d, C74_CONST char* s, long n) { snprintf(d, n, "%s", s); return d; }

short class_getpath(t_class* c) { (void)c; return 0; }
short locatefile_extended(char* n, short* p, t_fourcc* t, C74_CONST t_fourcc* l, short k) { (void)p; (void)t; (void)l; (void)k; return access(n, R_OK) != 0; }
short open_dialog(char* n, short* p, t_fourcc* t, t_fourcc* l, short k) { (void)n; (void)p; (void)t; (void)l; (void)k; return 1; }
void path_splitnames(C74_CONST char* p, char* a, char* b) 
{
    const char* slash = strrchr(p, '/');
    int n = slash ? (int)(slash - p) : 0;
    strcpy(b, slash ? slash + 1 : p);
    sprintf(a, "%.*s", n, p);
}
t_max_err path_toabsolutesystempath(C74_CONST short p, C74_CONST char* in, char* out) { (void)p; strcpy(out, in); return 0; }
short path_nameconform(C74_CONST char* a, char* b, long s, long t) { (void)s; (void)t; strcpy(b, a); return 0; }
t_string* string_new(C74_CONST char* s) { char* p = calloc(1, 4096); strcpy(p, s); return (t_string*)p; }
void string_append(t_string* x, C74_CONST char* s) { strcat((char*)x, s); }
const char* string_getptr(t_string* x) { return (const char*)x; }
