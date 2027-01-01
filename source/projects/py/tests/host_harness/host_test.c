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
#if PY_FINALIZE_ON_LAST_FREE
    CHECK(!Py_IsInitialized(), "the interpreter ends with the watchdog running");
#else
    CHECK(Py_IsInitialized(), "the interpreter outlives the last object");
#endif
    void* x = host_create("@max_execution_time 100");
    code(x, "while True: pass");
    CHECK(err_has("CodeTimeout"), "a new object has a new watchdog");
#if !PY_FINALIZE_ON_LAST_FREE
    code(x, "import api\napi.get_outlet().int(5)");
    CHECK(out_is("left int 5\nright bang\n"), "and api works in it");
    char text[1200]; snprintf(text, sizeof text, "import atexit\natexit.register(lambda: open('%s/quit.txt', 'w').write('bye'))", host_root);
    code(x, text);
    host_delete(x);
    snprintf(text, sizeof text, "%s/quit.txt", host_root); unlink(text);
    host_quit(NULL);
    CHECK(file_is(text, "bye"), "atexit handlers run when Max quits");
    return;
#endif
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

/* ---- reload ---- */

static void mod(const char* name, const char* text)
{
    char path[1200]; snprintf(path, sizeof path, "%s/%s.py", host_root, name);
    file_write(path, text);
}

static void test_reload(void)
{
    char text[1300];
    void* x = host_create("@name __main__");
    void* y = host_create("@name other");
    // rl_c takes f from rl_b, which rl_a imports first
    mod("rl_a", "import rl_b, rl_c\n"); mod("rl_b", "def f(): return 1\n"); mod("rl_c", "from rl_b import f\n");
    snprintf(text, sizeof text, "import sys\nsys.path.insert(0, '%s')\nimport rl_a, rl_b, rl_c, json, music\nold = json.loads, music.note\nraw = rl_b", host_root);
    code(x, text); CHECK(ran(), "import the modules");
    code(y, "import rl_c");
    mod("rl_b", "def f(): return 1000\n");
    clear(); host_send(x, "reload", "");
    CHECK(ran() && truth(x, "rl_b.f() == rl_c.f() == rl_a.rl_c.f() == 1000"), "reload, in the order of the imports");
    CHECK(truth(y, "rl_c.f() == 1000"), "the other objects see the new code");
    CHECK(truth(x, "raw is rl_b is sys.modules['rl_b'] and old == (json.loads, music.note)"), "modules keep their identity; Python's and py's own stay");
    mod("rl_b", "def f(: return 20000\n"); // the same size: a .pyc would match
    clear(); host_send(x, "reload", "");
    CHECK(err_has("reload failed: SyntaxError") && !strcmp(host_out, "middle bang\n"), "an error in a module");
    CHECK(truth(x, "sys.modules['rl_b'] is rl_b and sys.modules['rl_a'] is rl_a and rl_b.f() == 1000 and len([f for f in sys.meta_path if type(f).__name__ == 'Finder']) == 0"), "leaves the old modules");
    mod("rl_b", "def f(): return 300000\n");
    clear(); host_send(x, "reload", ""); CHECK(ran() && truth(x, "rl_c.f() == 300000"), "and the next reload works");
    code(x, "for n in 'rl_a', 'rl_b', 'rl_c': del sys.modules[n]\nsys.path.pop(0)");
    clear(); host_send(x, "reload", ""); CHECK(ran(), "nothing to reload");
    host_delete(x); host_delete(y);
}

/* ---- api holds and guesses no object ---- */

static void test_api_owner(void)
{
    void* x = host_create("@name __main__");
    code(x, "import sys, types\nm = sys.modules['helper'] = types.ModuleType('helper')\n"
            "exec('import api, threading\\next = api.PyExternal(); alt = api.PyMxObject()\\ndef err(f, *a):\\n    try: f(*a)\\n    except RuntimeError as e: return str(e)\\n"
            "def thread(f, *a):\\n    r = []\\n    t = threading.Thread(target=lambda: r.append(err(f, *a))); t.start(); t.join(); return r[0]', m.__dict__)\nimport helper");
    CHECK(ran(), "a module that saves its object");
    code(x, "helper.ext.out(1); helper.alt.bang_failure()"); CHECK(out_is("left int 1\nmiddle bang\nright bang\n"), "can use it");
    CHECK(truth(x, "repr(helper.ext) == \"<PyExternal '__main__'>\" and repr(helper.alt) == \"<PyMxObject '__main__'>\""), "repr");

    void* y = host_create("@name newest");
    CHECK(truth(x, "'no py object' in helper.thread(helper.api.out, 1)"), "a thread in a module has no object");
    code(x, "import api, threading\no = api.get_outlet()\nhelper.thread(o.int, 2)\nt = threading.Thread(target=lambda: api.out(3)); t.start(); t.join()");
    CHECK(out_is("left int 2\nleft int 3\nright bang\n"), "but can use a saved Outlet, or a function of the py object");
    CHECK(truth(x, "not hasattr(__import__('builtins'), 'PY_OBJ_NAME')"), "no object's name is in builtins");

    host_scripting_name = "one"; host_send(y, "scan", "");
    host_scripting_name = "two";
    CHECK(truth(x, "api.lookup('two') is True"), "lookup scans first");
    code(x, "assert api.lookup('one') is False"); CHECK(err_has("no object found") && !strcmp(host_out, "right bang\n"), "and drops names that are gone");
    host_scripting_name = "";

    host_delete(x); x = host_create("@name other");
    code(x, "import helper");
    CHECK(truth(x, "all('was deleted' in helper.err(f) for f in (helper.ext.bang, helper.ext.get_patcher, helper.alt.bang)) and 'was deleted' in helper.err(helper.ext.out, 1)"), "a deleted object raises");
    code(x, "del sys.modules['helper']") ; host_delete(x); host_delete(y);
}

/* ---- api.Buffer ---- */

static void test_buffer(void)
{
    void* x = host_create("@name __main__");
    void* y = host_create("@name other");
    host_buffer_new("b1", 4);
    code(x, "import api, sys, types\nb = api.get_buffer('b1')\n"
            "def err(f, *a):\n    try: f(*a)\n    except Exception as e: return type(e).__name__ + ': ' + str(e)\n"
            "def dead(b, name):\n    fs = [lambda: b.framecount, lambda: b.n_samples, lambda: memoryview(b), b.locksamples, b.setdirty, b.view, b.clear, b.get_samples, lambda: b.fill('sin', 2), lambda: b.change('crop', 1, 2)]\n"
            "    return not b.exists() and {err(f) for f in fs} == {name}\n"
            "b.set_samples(__import__('array').array('f', [1, 2, 3, 4, 5]))");
    CHECK(ran() && truth(x, "b.framecount == 5 and list(b.get_samples()) == [1, 2, 3, 4, 5] and b.exists()") && !host_buffer_locks, "Buffer");
    code(x, "v = memoryview(b); v[0] = 9.0"); CHECK(host_buffer_locks == 1 && truth(x, "b.get_samples()[0] == 9.0"), "a view locks the buffer~");

    clear(); host_buffer_delete("b1");
    CHECK(err_has("deleted or renamed buffer~ 'b1' while a view"), "a view in use is reported");
    CHECK(!host_buffer_locks && !host_buffer_locked_frees, "a deleted buffer~ is unlocked first");
    CHECK(truth(x, "dead(b, \"ValueError: no buffer~ named 'b1'\")"), "then each method raises");
    CHECK(truth(x, "repr(b) == \"<Buffer 'b1' (no buffer~)>\""), "and repr works");
    host_buffer_new("b1", 3);
    CHECK(truth(x, "b.exists() and b.framecount == 3"), "a new buffer~ of that name is used");
    for (int i = 0; i < 2; i++) { host_buffer_delete("b1"); if (i) truth(x, "err(lambda: b.framecount)"); host_buffer_new("b1", 3); CHECK(truth(x, "b.framecount == 3") && host_buffer_refs == 1, "after each undo"); }
    code(x, "w = memoryview(b); v.release()"); CHECK(ran() && host_buffer_locks == 1, "the end of an old view keeps the lock of a new one");
    code(x, "w.release(); b.unlocksamples()"); CHECK(ran() && !host_buffer_locks, "locks are released once");

    code(x, "b.locksamples(); b.rename('b2')"); CHECK(ran() && truth(x, "b.name == 'b2' and b.framecount == 3"), "rename");
    host_buffer_new("b3", 7);
    code(x, "v = memoryview(b); b.change_reference('b3'); v.release()"); CHECK(err_has("a Buffer left buffer~ 'b2' while a view") && !strcmp(host_out, "right bang\n") && !host_buffer_locks && truth(x, "b.framecount == 7"), "change_reference");
    CHECK(truth(x, "'none' in err(b.change_reference, 'none') and 'none' in err(api.get_buffer, 'none')"), "a missing buffer~");

    code(x, "b.change_reference('b3')\nsys.modules['helper'] = m = types.ModuleType('helper')\nm.b, m.dead, m.v = b, dead, memoryview(b)");
    code(y, "import api\nmine = api.get_buffer('b3')"); CHECK(ran(), "a second owner");
    clear(); host_delete(x);
    CHECK(err_has("the py object was deleted that refers to buffer~ 'b3' while a view"), "a view in a module is reported");
    CHECK(!host_buffer_locks && host_buffer_refs == 1, "deleting the py object frees its refs and locks");
    host_buffer_delete("b3"); host_buffer_new("b3", 2);
    CHECK(truth(y, "mine.framecount == 2"), "the refs of other objects stay");
    CHECK(truth(y, "(h := __import__('helper')).dead(h.b, \"RuntimeError: Buffer 'b3': its py object was deleted\")"), "its Buffers raise");
    code(y, "h.v.release(); del h.b, h.v, h, __import__('sys').modules['helper']\nmine = None\nimport gc; gc.collect()"); CHECK(ran() && !host_buffer_refs && !host_buffer_locks, "a collected Buffer frees its ref");
    code(y, "def f(): return keep\nkeep = memoryview(api.get_buffer('b3'))"); CHECK(ran() && host_buffer_locks == 1, "a view in the namespace");
    clear(); host_delete(y); CHECK(!host_errors[0] && !host_buffer_locks && !host_buffer_refs, "goes with the object, without a report");
    host_buffer_delete("b3"); host_buffer_delete("b2");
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
    test_timeout(); test_schedule(); test_clock(); test_modules(); test_reload(); test_api_owner(); test_buffer(); test_function(); test_preset(); test_editor();
    test_end(last);
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
