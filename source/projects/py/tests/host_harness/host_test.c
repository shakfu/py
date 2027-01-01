// SPDX-License-Identifier: MIT
// The real py.c and api.c in a fake Max (max_host.c). Built and run by run.sh.
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include "max_host.h"
#include "../../py_editor_abi.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

void ext_main(void* r);

static int fails;
#define CHECK(c, msg) do { if (!(c)) { fails++; printf("FAIL %s (line %d)\n  out:\n%s  errors:\n%s", msg, __LINE__, host_out, host_errors); } else printf("ok   %s\n", msg); fflush(stdout); } while (0)

static void clear(void) { host_out[0] = host_errors[0] = host_preset[0] = 0; }
static void code(void* x, const char* text) { clear(); host_send_symbol(x, "exec", text); }
static int out_is(const char* s) { return !strcmp(host_out, s) && !host_errors[0]; }
static int err_has(const char* s) { return strstr(host_errors, s) != NULL; }
static int ran(void) { return out_is("right bang\n"); }
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
// `expr` is true in x's namespace
static int truth(void* x, const char* expr)
{
    char text[1024];
    snprintf(text, sizeof text, "assert (%s), 'not true'", expr);
    code(x, text);
    return ran();
}

/* ---- @max_execution_time ---- */

static void *A, *B;
static void send_to_b(void* outlet)
{
    if (strstr(host_out, "left go")) { host_on_output = NULL; host_send_symbol(B, "exec", "while True: pass"); }
}

static void test_timeout(void)
{
    void* x = host_create("@name __main__ @max_execution_time 150");
    double t = ms();
    code(x, "while True: pass");
    t = ms() - t;
    CHECK(err_has("CodeTimeout('stopped by @max_execution_time')") && !strcmp(host_out, "middle bang\n"), "a loop is stopped");
    CHECK(t >= 145 && t < 1000, "after the limit");
    code(x, "n = 0\nwhile True:\n    try:\n        n += 1\n    except Exception: pass");
    CHECK(err_has("CodeTimeout"), "`except Exception` does not catch it");
    code(x, "sum(range(1000))");
    CHECK(ran(), "the next message is not affected");
    for (int i = 0; i < 3000; i++) host_send_symbol(x, "exec", "pass");
    clear(); usleep(250000);
    code(x, "pass");
    CHECK(ran(), "messages that end in time leave nothing behind");

    code(x, "def loop(*a):\n    while True: pass");
    host_attr(x, "fn", "loop");
    clear(); host_send(x, "int", "1");
    CHECK(err_has("CodeTimeout"), "int");
    clear(); host_send(x, "loop()", "");
    CHECK(err_has("CodeTimeout"), "any message");
    clear(); host_send(x, "call", "loop 1");
    CHECK(err_has("CodeTimeout"), "call");
    code(x, "import api\nc = api.Clock(loop)\nc.delay(1)");
    clear(); host_run(host_now + 5, 1);
    CHECK(err_has("Clock callback failed: CodeTimeout"), "a Clock callback");

    A = x; B = host_create("");
    clear();
    host_on_output = send_to_b;
    host_send_symbol(A, "exec", "import api\napi.out('go')\nwhile True: pass");
    CHECK(err_has("CodeTimeout") && strstr(strstr(host_errors, "CodeTimeout") + 1, "CodeTimeout"), "the limit includes other objects, and still stops the caller");
    host_on_output = NULL;
    host_attr(x, "max_execution_time", "-5");
    code(x, "import time\nt = time.time()\nwhile time.time() - t < 0.3: pass");
    CHECK(ran(), "a negative limit is no limit");
    host_delete(B); host_delete(x);
}

// `import api` fails after the interpreter has ended once, so this runs last.
static void test_end(void* last)
{
    host_attr(last, "max_execution_time", "100");
    code(last, "while True: pass");
    host_delete(last);
    CHECK(!Py_IsInitialized(), "the interpreter ends with the watchdog running");
    void* x = host_create("@max_execution_time 100");
    code(x, "while True: pass");
    CHECK(err_has("CodeTimeout"), "and starts again with a new watchdog");
    host_delete(x);
}

/* ---- schedule and Clock ---- */

static void test_schedule(void)
{
    void* x = host_create("@name __main__");
    code(x, "import api\no = api.get_outlet()\nassert o is api.get_outlet()\nt = api.clock_getftime()\n"
            "api.schedule(t + 30, o, 'list', 60, 0.5, 'a')\napi.schedule(t + 10, o, 'bang')\n"
            "api.schedule(t + 20, o, 'int', 3)\napi.schedule(t + 20, o, 'float', 3)\napi.schedule(t + 20, o, 'hi', 1)\n");
    CHECK(ran(), "schedule");
    clear();
    PyGILState_STATE g = PyGILState_Ensure(); // as a script that never lets go
    host_scheduler(host_now + 15);
    CHECK(out_is("left bang\n"), "sends while the main thread holds the GIL");
    host_scheduler(host_now + 20);
    PyGILState_Release(g);
    CHECK(out_is("left bang\nleft int 3\nleft float 3\nleft hi 1\nleft list 60 0.5 a\n"), "by time, then in order");
    CHECK(truth(x, "[api.schedule(1e9, o, 'bang') for i in range(3)] and api.unschedule(o) == 3 and api.unschedule(o) == 0"), "unschedule");
    code(x, "def bad(f, *a):\n    try: f(*a)\n    except (TypeError, ValueError): return True\n");
    CHECK(truth(x, "bad(api.schedule, float('nan'), o, 'bang') and bad(api.schedule, 0, None, 'bang') and bad(api.schedule, 0, o, 'x', object())"), "bad arguments raise");

    void* y = host_create("@name other");
    code(y, "import api, __main__\n__main__.theirs = o = api.get_outlet()\napi.schedule(api.clock_getftime() + 5, o, 'bang')");
    host_delete(y); clear();
    host_run(host_now + 10, 1);
    CHECK(out_is(""), "nothing is sent for a deleted object");
    CHECK(truth(x, "theirs.pointer() == 0 and bad(api.schedule, 0, theirs, 'bang') and bad(theirs.bang)"), "its Outlet is null");
    host_delete(x);
}

static void test_clock(void)
{
    long idle = host_clock_count();
    void* x = host_create("@name __main__");
    code(x, "import api, threading\ncalls = []\nc = api.Clock(lambda: calls.append((api.clock_getftime(), threading.current_thread() is threading.main_thread())))\nc.delay(10)");
    host_run(host_now + 9, 0);
    CHECK(truth(x, "calls == []"), "Clock waits");
    host_run(host_now + 2, 0);
    CHECK(truth(x, "len(calls) == 1"), "Clock calls once");
    code(x, "c.delay(2)");
    host_scheduler(host_now + 5);
    CHECK(truth(x, "len(calls) == 1"), "a tick on the scheduler thread runs no Python");
    host_qelems();
    CHECK(truth(x, "len(calls) == 2"), "the main thread does");
    code(x, "c.delay(2)"); host_scheduler(host_now + 5); code(x, "c.unset()"); host_qelems();
    CHECK(truth(x, "len(calls) == 2"), "unset drops a waiting call");
    code(x, "k = api.Clock(0, lambda: api.out(7)); k.fdelay(1.5)"); clear();
    host_run(host_now + 2, 0);
    CHECK(out_is("left int 7\nright bang\n") || out_is("left int 7\n"), "Clock(owner, callback)");
    code(x, "e = api.Clock(lambda: 1/0); e.delay(0)"); clear(); host_run(host_now + 1, 0);
    CHECK(err_has("Clock callback failed: ZeroDivisionError"), "an error is reported");
    code(x, "try: api.Clock()\nexcept TypeError: ok = 1\nassert ok"); CHECK(ran(), "a callback is required");

    long before = host_clock_count();
    code(x, "import gc\nfor i in range(200): api.Clock(print).delay(50)\nclass Loop:\n    def __init__(self): self.c = api.Clock(self.go); self.c.delay(1)\n    def go(self): pass\nfor i in range(50): Loop()\ngc.collect()\nNone");
    CHECK(ran() && host_clock_count() == before, "unused clocks are freed, also in cycles");
    code(x, "class Once:\n    def __init__(self): self.c = api.Clock(self.go); self.c.delay(1)\n    def go(self): del self.c, holder[:]\nholder = [Once()]");
    clear(); host_run(host_now + 3, 1);
    CHECK(out_is("") && host_clock_count() == before, "a clock can be freed in its callback");

    void* y = host_create("@name other");
    code(y, "import api, __main__\n__main__.left = []\n__main__.theirs = api.Clock(lambda: __main__.left.append(1))\n__main__.theirs.delay(5)");
    host_delete(y);
    host_run(host_now + 10, 1);
    CHECK(truth(x, "left == [] and theirs.unset() is None"), "a Clock stops with its object");
    code(x, "try: theirs.delay(1)\nexcept RuntimeError: ok = 2\nassert ok == 2");
    CHECK(ran(), "and then refuses a delay");
    code(x, "c.delay(5)");
    host_delete(x);
    clear(); host_run(host_now + 20, 1);
    CHECK(out_is("") && host_clock_count() == idle, "deleting the object frees its clocks");
}

static void test_modules(void)
{
    void* x = host_create("@name __main__");
    void* y = host_create("@name other"); // the newest: not the owner of x's Metro
    code(x, "import clocking, sequencer, music, api\no = api.get_outlet()\n"
            "p = sequencer.Pattern([music.note('C3'), None, [63, 67]])\n"
            "m = clocking.Metro(lambda n, t: p.play(n, t, m, o), bpm=120, division=4)\nm.start()");
    CHECK(ran(), "import clocking, sequencer and music");
    host_delete(y); clear();
    host_run(host_now + 380, 1);
    CHECK(out_is("left list 60 100 62.5\nleft list 63 100 62.5\nleft list 67 100 62.5\nleft list 60 100 62.5\n"), "a Metro plays a Pattern, and belongs to its caller");
    host_delete(x); clear();
    host_run(host_now + 1000, 1);
    CHECK(out_is(""), "the Metro stops with its object");
}

/* ---- @fn ---- */

static void test_function(void)
{
    void* x = host_create("@name __main__");
    host_send(x, "int", "1");
    CHECK(err_has("no function to call"), "a number without a function is an error");
    clear(); host_attr(x, "fn", "f"); host_send(x, "int", "1");
    CHECK(err_has("'f' is not defined"), "an undefined function is an error");
    code(x, "def f(*a): return sum(a)"); clear();
    host_send(x, "int", "4"); host_send(x, "float", "1.5"); host_send(x, "list", "1 2 3.5");
    CHECK(out_is("left int 4\nright bang\nleft float 1.5\nright bang\nleft float 6.5\nright bang\n"), "int, float and list");
    code(x, "def f(a, b): return a * b"); clear(); host_send(x, "list", "6 7");
    CHECK(out_is("left int 42\nright bang\n"), "a new definition is used");
    clear(); host_send(x, "list", "1 2 3");
    CHECK(err_has("TypeError") && !strcmp(host_out, "middle bang\n"), "wrong number of arguments");
    clear(); host_send(x, "list", "1 + 2");
    CHECK(out_is("left int 3\nright bang\n"), "a list with a symbol is still code");
    clear(); host_send(x, "fn", "= 9");
    CHECK(truth(x, "fn == 9"), "`fn = 9` is an assignment");
    clear(); host_send(x, "int", "1"); CHECK(err_has("TypeError"), "and keeps the attribute");

    host_send_symbol(x, "cache", "def g(a, b):\n    c = a - b\n    return c\n");
    clear(); host_send(x, "list", "6 7"); CHECK(out_is("left int 42\nright bang\n"), "@fn comes before the cache");
    host_send(x, "set_function", "g"); clear(); host_send(x, "list", "6 7");
    CHECK(out_is("left int -1\nright bang\n"), "set_function replaces @fn");
    clear(); host_send(x, "int", "1"); CHECK(err_has("expects 2 args, got 1"), "a cached function checks its arguments");
    host_delete(x);
}

/* ---- @onpreset ---- */

static void test_preset(void)
{
    void* x = host_create("@name __main__");
    clear(); host_send(x, "preset", ""); CHECK(out_is("") && !host_preset[0], "no @onpreset: nothing happens");
    code(x, "import api\nv = 5\ndef save(): api.preset_store('exec', f'v = {v}', 2, 0.5)");
    host_send_symbol(x, "onpreset", "save()");
    clear(); host_send(x, "preset", "");
    CHECK(!strcmp(host_preset, "py exec v = 5 2 0.5 ") && out_is(""), "preset_store");
    code(x, "try: save()\nexcept RuntimeError: ok = 1\nassert ok"); CHECK(ran(), "only while storing");
    host_send_symbol(x, "onpreset", "api.preset_store('x', 2**31)"); clear(); host_send(x, "preset", "");
    CHECK(err_has("32-bit"), "large integers are refused");
    host_send_symbol(x, "onpreset", "api.preset_store('x', *range(30))"); clear(); host_send(x, "preset", "");
    CHECK(err_has("at most 29"), "too many arguments are refused");
    host_send_symbol(x, "onpreset", "1/0"); clear(); host_send(x, "preset", "");
    CHECK(err_has("@onpreset failed: ZeroDivisionError") && !strcmp(host_out, "middle bang\n"), "an error is reported");
    code(x, "ok = 0\ntry: save()\nexcept RuntimeError: ok = 1\nassert ok"); CHECK(ran(), "and storing ends");
    host_delete(x);
}

/* ---- the editor ---- */

static int file_is(const char* path, const char* text)
{
    char buf[1024] = {0};
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    return !strcmp(buf, text);
}
static void file_write(const char* path, const char* text) { FILE* f = fopen(path, "w"); fputs(text, f); fclose(f); }

static void test_editor(void)
{
    char a[1100], b[1100], c[1100];
    snprintf(a, sizeof a, "%s/a.py", host_root); snprintf(b, sizeof b, "%s/b.py", host_root); snprintf(c, sizeof c, "%s/new.py", host_root);
    file_write(a, "x = 1\n"); file_write(b, "y = 2\n"); unlink(c);

    void* x = host_create("@name __main__");
    host_send(x, "dblclick", "");
    CHECK(host_window_open() && host_box_buttons == (EDITOR_LOAD | EDITOR_RUN | EDITOR_SAVE_AS) && !strcmp(host_window_title, "py"), "double-click opens py_code");
    clear(); host_box_event(EDITOR_RUN, "x = 5", NULL); CHECK(ran() && truth(x, "x == 5"), "Run");
    clear(); host_box_event(EDITOR_EVAL, "x + 1", NULL); CHECK(out_is("left int 6\nright bang\n"), "evaluate a line");
    clear(); host_box_event(EDITOR_SAVE_AS, "x = 6", c);
    CHECK(file_is(c, "x = 6") && out_is("") && (host_box_buttons & EDITOR_SAVE) && !strcmp(host_window_title, "new.py"), "Save As writes the file, and does not run it");
    host_attr(x, "run_on_save", "1");
    clear(); host_box_event(EDITOR_SAVE, "x = 7", NULL); CHECK(file_is(c, "x = 7") && ran() && truth(x, "x == 7"), "Save, with @run_on_save");
    host_send_symbol(x, "execfile", a);
    host_box_event(EDITOR_SAVE, "x = 8\n", NULL); CHECK(file_is(a, "x = 1\n") && file_is(c, "x = 8\n"), "Save after execfile keeps to its own file");
    clear(); host_window_close("x = 8\n", 0); host_qelems(); CHECK(out_is(""), "code that has run does not run again on close");
    host_send(x, "dblclick", ""); clear(); host_window_close("x = 9\n", 1); CHECK(out_is(""), "no Python during the close");
    host_qelems(); CHECK(ran() && truth(x, "x == 9"), "@run_on_close");
    host_attr(x, "run_on_close", "0");
    host_send(x, "dblclick", ""); CHECK(!strcmp(host_box_text, "x = 9\n"), "the text is kept");
    strcpy(host_dialog, b); host_box_event(EDITOR_LOAD, "x = 9\n", NULL);
    CHECK(!strcmp(host_box_text, "y = 2\n") && !strcmp(host_window_title, "b.py"), "Load");
    strcpy(host_dialog, ""); host_box_event(EDITOR_LOAD, "y = 2\n", NULL); CHECK(!strcmp(host_box_text, "y = 2\n"), "a cancelled Load changes nothing");
    file_write(b, "y = 3\n"); host_box_event(EDITOR_REVERT, "edited", NULL); CHECK(!strcmp(host_box_text, "y = 3\n"), "Revert");
    clear(); host_window_close("y = 4\n", 1); host_qelems(); CHECK(out_is(""), "@run_on_close 0");
    host_send(x, "dblclick", ""); host_box_event(EDITOR_SAVE, "y = 4\n", NULL);
    clear(); host_delete(x); CHECK(!host_window_open() && out_is(""), "deleting the object closes the window");

    char args[1200]; snprintf(args, sizeof args, "@name __main__ @file %s", a);
    x = host_create(args); host_send(x, "dblclick", "");
    CHECK(!strcmp(host_box_text, "x = 1\n") && !strcmp(host_window_title, "a.py"), "@file is read on double-click");
    clear(); strcpy(host_box_text, "x = 2\n"); host_delete(x);
    host_has_py_code = 0;
    x = host_create("@name __main__"); clear(); host_send(x, "dblclick", "");
    CHECK(err_has("jed opened") && !host_window_open(), "jed opens without py_code");
    host_delete(x); host_has_py_code = 1;
}

int main(int argc, char** argv)
{
    snprintf(host_root, sizeof host_root, "%s", argv[1]);
    ext_main(NULL);
    void* last = host_create("@name last"); // keeps the interpreter
    test_timeout(); test_schedule(); test_clock(); test_modules(); test_function(); test_preset(); test_editor();
    test_end(last);
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
