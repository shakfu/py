// SPDX-License-Identifier: MIT
// py.h against embedded CPython with the Max API stubbed (max_stubs.c): the
// messages of a [zedit], code from its web page, and several instances in one
// process. Built by run.sh.
#define PY_IMPLEMENTATION
#include "py.h"
#include <pthread.h>
#include <unistd.h>

extern char stub_outlet[], stub_errors[];

static int fails;
#define CHECK(c, msg) do { int ok_ = (c); fails += !ok_; printf("%s %s\n", ok_ ? "ok  " : "FAIL", msg); } while (0)

// ---- code from the web page

static char* repl(t_py* x, const char* code) { return py_exec_single_input_with_output(x, code); }
static char* file(t_py* x, const char* code) { return py_exec_file_input_with_output(x, code); }

static int is(char* out, const char* want)
{
    int ok = out && !strcmp(out, want);
    if (!ok) printf("  got: %s\n", out ? out : "(null)");
    free(out);
    return ok;
}

static int has(char* out, const char* want)
{
    int ok = out && strstr(out, want);
    if (!ok) printf("  got: %s\n", out ? out : "(null)");
    free(out);
    return ok;
}

// ---- messages

typedef t_max_err (*message)(t_py*, t_symbol*, long, t_atom*, void*);

// Send `text`, split at spaces into atoms, and compare the outlet's output.
// Each message must also return without the GIL, or the webserver stops.
static int sends(t_py* x, message fn, const char* text, const char* want)
{
    t_atom av[32];
    long ac = 0;
    char copy[256], *end;
    strcpy(copy, text);
    for (char* w = strtok(copy, " "); w; w = strtok(NULL, " ")) {
        long n = strtol(w, &end, 10);
        if (*end) atom_setsym(av + ac++, gensym(w));
        else atom_setlong(av + ac++, n);
    }
    stub_outlet[0] = stub_errors[0] = 0;
    if (fn == py_anything) fn(x, atom_getsym(av), ac - 1, av + 1, NULL);
    else fn(x, gensym("message"), ac, av, NULL);

    int held = PyGILState_Check();
    if (held) PyEval_SaveThread();
    int ok = !strcmp(stub_outlet, want) && !held;
    if (!ok) printf("  %s: got: %s errors: %s%s\n", text, stub_outlet, stub_errors, held ? "GIL still held" : "");
    return ok;
}

static t_max_err eval_msg(t_py* x, t_symbol* s, long ac, t_atom* av, void* o) { (void)s; (void)ac; return py_eval(x, atom_getsym(av), o); }
static t_max_err import_msg(t_py* x, t_symbol* s, long ac, t_atom* av, void* o) { (void)s; (void)o; return py_import(x, ac ? atom_getsym(av) : gensym("")); }

static void test_messages(t_py* x)
{
    CHECK(sends(x, py_code, "1 + 1", "int 2\n"), "code: expression");
    CHECK(sends(x, py_code, "a = 5", ""), "code: statement");
    CHECK(sends(x, py_code, "1 +", "") && strstr(stub_errors, "SyntaxError"), "code: syntax error");
    CHECK(sends(x, py_code, "1 / 0", "") && strstr(stub_errors, "ZeroDivisionError"), "code: exception");
    CHECK(sends(x, py_anything, "a * 2", "int 10\n"), "anything: expression");
    CHECK(sends(x, py_anything, "= lst 1 2", "") && sends(x, py_code, "lst", "list 1 2\n"), "anything: assignment");
    CHECK(sends(x, py_anything, "=", "") && strstr(stub_errors, "symbol"), "anything: empty assignment");
    CHECK(sends(x, eval_msg, "a", "int 5\n"), "eval: int");
    CHECK(sends(x, eval_msg, "'s'", "sym s\n"), "eval: string");
    CHECK(sends(x, eval_msg, "{'k':1}", "list k : 1\n"), "eval: dict");
    CHECK(sends(x, eval_msg, "None", ""), "eval: None");
    CHECK(sends(x, eval_msg, "{1}", ""), "eval: unsupported type");
    CHECK(sends(x, eval_msg, "range(40000)", "") && strstr(stub_errors, "too large"), "eval: list too long for an outlet");
    CHECK(sends(x, eval_msg, "nope", "") && strstr(stub_errors, "NameError"), "eval: exception");
    CHECK(sends(x, import_msg, "", ""), "import: nothing");
    CHECK(sends(x, import_msg, "string", "") && sends(x, eval_msg, "string.digits", "sym 0123456789\n"), "import: module");
    CHECK(sends(x, import_msg, "os", "") && strstr(stub_errors, "not allowed"), "import: refused module");
    free(file(x, "f = lambda v: v + 1\ng = lambda v: v * 2\n"));
    CHECK(sends(x, py_call, "f 30", "int 31\n"), "call");
    CHECK(sends(x, py_call, "sum 1 2 3", "int 6\n"), "call: list as one argument");
    CHECK(sends(x, py_call, "", "") && strstr(stub_errors, "symbol"), "call: nothing");
    CHECK(sends(x, py_pipe, "5 g f", "int 11\n"), "pipe");
    CHECK(sends(x, py_pipe, "5 range sum", "int 10\n"), "pipe: builtins");
    CHECK(sends(x, py_pipe, "5 nope", "") && strstr(stub_errors, "NameError"), "pipe: exception");

    char path[] = "/tmp/zedit_XXXXXX";
    int fd = mkstemp(path);
    const char* src = "import math\nfrom_file = math.floor(2.5)\n";
    CHECK(write(fd, src, strlen(src)) > 0, "file written");
    close(fd);
    CHECK(py_execfile(x, gensym(path)) == 0 && sends(x, eval_msg, "from_file", "int 2\n"), "execfile");
    unlink(path);
    CHECK(py_execfile(x, gensym("/nonexistent")) != 0 && !PyGILState_Check(), "execfile: missing file");
}

static void test_web_code(t_py* x)
{
    CHECK(is(repl(x, "1 + 1"), "2\n"), "expression is displayed");
    CHECK(is(file(x, "1 + 1\nprint('p')"), "p\n"), "file shows only what it prints");
    CHECK(is(repl(x, "import math"), "") && is(repl(x, "math.floor(2.5)"), "2\n"), "import");
    CHECK(is(file(x, "from collections.abc import Mapping\nimport json as j\nprint(j.dumps([1]))"), "[1]\n"), "from and dotted imports");
    CHECK(has(repl(x, "import os"), "not allowed"), "refused import");
    CHECK(has(file(x, "print('before')\n\n1/0"), "before\nTraceback"), "output before an error is kept");
    CHECK(has(file(x, "\n\n1/0"), "line 3"), "error has the line number");
    CHECK(has(repl(x, "1/0"), "ZeroDivisionError: division by zero"), "exception");
    CHECK(has(repl(x, "1 +"), "SyntaxError"), "syntax error");
    CHECK(has(repl(x, "raise SystemExit"), "SystemExit"), "SystemExit");
    CHECK(is(repl(x, "print('\\ud800\\0|')"), "?\xef\xbf\xbd|\n"), "unprintable output");
}

// ---- threads

struct run { t_py* x; const char* code; char* out; };
static void* run_thread(void* arg)
{
    struct run* r = arg;
    r->out = file(r->x, r->code);
    return NULL;
}

static void test_threads(t_py* a, t_py* b)
{
    struct run ra = {a, "for i in range(20000): print('a')", NULL}, rb = {b, "for i in range(20000): print('b')", NULL};
    pthread_t ta, tb;
    pthread_create(&ta, NULL, run_thread, &ra);
    pthread_create(&tb, NULL, run_thread, &rb);
    pthread_join(ta, NULL);
    pthread_join(tb, NULL);
    CHECK(strlen(ra.out) == 40000 && !strchr(ra.out, 'b') && strlen(rb.out) == 40000 && !strchr(rb.out, 'a'),
          "two instances do not mix output");
    free(ra.out);
    free(rb.out);

    struct run loop = {a, "while True: pass", NULL};
    pthread_create(&ta, NULL, run_thread, &loop);
    usleep(200000);
    py_interrupt(a);
    pthread_join(ta, NULL);
    CHECK(has(loop.out, "KeyboardInterrupt"), "interrupt");
    py_interrupt(a);
    CHECK(is(repl(a, "1"), "1\n"), "interrupt without running code does nothing");
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    t_py* a = py_init(NULL);
    t_py* b = py_init(NULL); // the first has released the GIL
    CHECK(is(repl(a, "v = 'a'"), "") && is(repl(b, "v = 'b'"), "") && is(repl(a, "v"), "'a'\n"), "two instances, two namespaces");
    test_web_code(a);
    test_messages(a);
    test_threads(a, b);

    for (int i = 0; i < 50; i++) py_free(py_init(NULL));
    py_free(b);
    CHECK(is(repl(a, "v"), "'a'\n"), "survives other instances being freed");
    py_free(a);

    PyGILState_Ensure();
    PyGC_Collect();
    CHECK(Py_FinalizeEx() == 0, "interpreter finalizes");
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
