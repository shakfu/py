// SPDX-License-Identifier: MIT
// The real py.c and api.c in a fake Max (max_host.c). Built and run by run.sh.
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include "max_host.h"
#include "../../py_version.h"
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
static const char* examples; // examples/py_ext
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

static void test_time_object(void)
{
    long idle = host_clock_count(), refs = host_itm_refs;
    void* x = host_create("@name __main__");
    host_transport(0, 120);
    code(x, "import api\nn = []\nt = api.TimeObject(lambda: n.append(api.clock_getftime()))");
    CHECK(ran() && !host_errors[0], "TimeObject(callback)");
    CHECK(truth(x, "[(setattr(t, 'value', v), round(t.ms, 3), t.is_fixed)[1:] for v in ('4n', '8nd', '4nt', '1.2.0', '480 ticks', 250, 2.5, '500 ms', '2 hz', '44100 samples', '0:1:2')]"
        " == [(500, False), (375, False), (333.333, False), (3000, False), (500, False), (250, True), (2.5, True), (500, True), (500, True), (1000, True), (62000, True)]"), "values and units");
    code(x, "t.ms = 100; a = (t.ms, t.value, t.is_fixed)\nt.ticks = 240; b = (round(t.ms, 6), t.ticks, t.is_fixed)");
    CHECK(truth(x, "a == (100, 100, True) and b == (250, 240, False)"), "ms and ticks can be set");
    code(x, "for bad in ('4q', '3n', 'abc', '', '1.2', '4n 3', '5 apples', '-1 ms', -1, float('nan'), float('inf')):\n    try: t.value = bad\n    except ValueError: pass\n    else: raise AssertionError(bad)\n"
            "for bad in (100, '100 ms'):\n    try: t.quantize = bad\n    except ValueError: pass\n    else: raise AssertionError(bad)\n"
            "try: api.TimeObject(3)\nexcept TypeError: pass\nelse: raise AssertionError\n"
            "try: api.TimeObject().delay(5)\nexcept TypeError: pass\nelse: raise AssertionError");
    CHECK(ran() && truth(x, "t.ticks == 240"), "bad values are refused, and change nothing");

    code(x, "t.delay(10)"); host_run(host_now + 9, 0); CHECK(truth(x, "n == []"), "ms: waits");
    host_run(host_now + 2, 0); CHECK(truth(x, "len(n) == 1"), "and calls once, without the transport");
    code(x, "t.delay('4n')"); host_run(host_now + 2000, 0); CHECK(truth(x, "len(n) == 1"), "note values wait for the transport");
    host_transport(1, 120); host_run(host_now + 250, 0); host_transport(1, 60); host_run(host_now + 490, 0);
    CHECK(truth(x, "len(n) == 1"), "and follow the tempo");
    host_run(host_now + 20, 0); CHECK(truth(x, "len(n) == 2"), "to the new time");
    host_transport(0, 120); code(x, "t.quantize = '4n'; t.delay('8n')");
    code(x, "itm = t.itm; start = itm.getticks()"); host_transport(1, 120); host_run(host_now + 600, 0);
    CHECK(truth(x, "len(n) == 3 and itm.getticks() > start"), "quantize");
    code(x, "t.quantize = None; t.delay(2)"); host_scheduler(host_now + 5);
    CHECK(truth(x, "len(n) == 3"), "a tick on the scheduler thread runs no Python");
    code(x, "t.stop()"); host_qelems(); CHECK(truth(x, "len(n) == 3"), "stop drops a waiting call");
    code(x, "t.delay(5); t.stop()"); host_run(host_now + 10, 1); CHECK(truth(x, "len(n) == 3"), "stop");
    code(x, "t.tick()"); host_qelems(); CHECK(truth(x, "len(n) == 4"), "tick");
    code(x, "e = api.TimeObject(lambda: 1/0, transport='other'); e.delay(0)"); clear(); host_run(host_now + 1, 0);
    CHECK(err_has("TimeObject callback failed: ZeroDivisionError") && !strcmp(host_time_transport, "other"), "an error is reported; a named transport");

    long before = host_clock_count();
    code(x, "import gc\nfor i in range(200): api.TimeObject(print).delay(50)\nclass Loop:\n    def __init__(self): self.t = api.TimeObject(self.go); self.t.delay(1)\n    def go(self): pass\nfor i in range(50): Loop()\ngc.collect()\nNone");
    CHECK(ran() && host_clock_count() == before, "unused ones are freed, also in cycles");
    for (int thread = 0; thread < 2; thread++) {
        code(x, "class Once:\n    def __init__(self): self.t = api.TimeObject(self.go); self.t.delay(1)\n    def go(self): del self.t, holder[:]\nholder = [Once()]");
        clear(); host_run(host_now + 3, thread);
        CHECK(out_is("") && host_clock_count() == before && truth(x, "holder == []"), "one can be freed in its callback");
    }

    void* y = host_create("@name other");
    code(y, "import api, __main__\n__main__.left = []\n__main__.theirs = api.TimeObject(lambda: __main__.left.append(1))\n__main__.theirs.delay(5)");
    host_delete(y); host_run(host_now + 10, 1);
    CHECK(truth(x, "left == [] and theirs.stop() is None"), "a TimeObject stops with its object");
    code(x, "for f in (lambda: theirs.delay(1), lambda: theirs.ms, lambda: theirs.itm, lambda: theirs.tick(), lambda: setattr(theirs, 'quantize', '4n')):\n    try: f()\n    except RuntimeError: pass\n    else: raise AssertionError");
    CHECK(ran(), "and then refuses to work");
    code(x, "del t, e; still = itm.getticks(); del itm"); CHECK(ran() && host_itm_refs == refs, "its ITM can outlive it, and is released");
    code(x, "k = api.TimeObject(print); k.delay(5)"); host_delete(x);
    clear(); host_run(host_now + 20, 1); host_transport(0, 120);
    CHECK(out_is("") && host_clock_count() == idle, "deleting the object frees its time objects");

    x = host_create("@name __main__");
    char text[2048]; snprintf(text, sizeof text, "%s/../tests/test_api_timeobject.py", examples);
    FILE* f = fopen(text, "r"); CHECK(f != NULL, "the example exists"); if (f) fclose(f);
    code(x, ""); clear(); host_send(x, "execfile", text);
    CHECK(!host_errors[0], "the example loads");
    code(x, "for name, f in list(globals().items()):\n    if name.startswith('test_'): f()");
    CHECK(!host_errors[0], "and its tests pass"); if (host_errors[0]) puts(host_errors);
    // the messages of test_timeobject.maxpat
    const char* calls[] = {"go(500)", "go('500 ms')"};
    for (int i = 0; i < 2; i++) { code(x, calls[i]); clear(); host_run(host_now + 510, 1); CHECK(out_is("left call 500\n"), calls[i]); }
    host_transport(1, 120);
    code(x, "go('1n')"); clear(); host_run(host_now + 2010, 1); CHECK(out_is("left call 2000\n"), "go('1n')");
    code(x, "go('4n', '1n')"); clear(); host_run(host_now + 4000, 1); CHECK(!strncmp(host_out, "left call ", 10) && !host_errors[0], "go('4n', '1n')");
    code(x, "beat.delay()"); clear();
    for (int i = 0; i < 60; i++) host_run(host_now + 20, 1);
    CHECK(strstr(host_out, "beat") && strstr(strstr(host_out, "beat") + 1, "beat") && !host_errors[0], "beat.delay() repeats");
    code(x, "beat.stop()"); clear(); host_run(host_now + 2000, 1); CHECK(out_is(""), "beat.stop()");
    host_transport(0, 120);
    host_delete(x);
}

static void test_out(void)
{
    void* x = host_create("");
    code(x, "import api\nfor n in (2**40, -2**63): api.out(n); api.get_outlet().int(n)");
    CHECK(out_is("left int 1099511627776\nleft int 1099511627776\nleft int -9223372036854775808\nleft int -9223372036854775808\nright bang\n"), "64-bit ints");
    code(x, "try: api.out(2**63)\nexcept OverflowError: pass\nelse: raise AssertionError");
    CHECK(ran(), "and no larger");
    code(x, "api.out(0.1)"); CHECK(out_is("left float 0.1\nright bang\n") && host_float == 0.1, "api.out sends 64-bit floats");
    host_float = 0; code(x, "api.get_outlet().float(0.1)"); CHECK(host_float == 0.1, "and Outlet.float");
    CHECK(truth(x, "api.__version__ == '" PY_MXO_VERSION "'"), "__version__");
    CHECK(truth(x, "isinstance(api.get_max(), api.Max)"), "get_max()");
    host_delete(x);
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

/* ---- objects that Max deletes ---- */

static const char* const DEAD = "def err(f, *a):\n    try: f(*a)\n    except Exception as e: return type(e).__name__ + ': ' + str(e)\n"
                                "def dead(w, *fs):\n    return not w.exists() and all('deleted: get it again' in (err(f) or '') for f in fs)\n";

static void test_deleted(void)
{
    void* x = host_create("@name __main__");
    host_object_new("coll", "c1"); host_object_new("toggle", "t1");
    long before = host_attached;
    code(x, DEAD);
    code(x, "import api, gc\np = api.get_patcher()\nc = api.Coll('c1')\no = p.get_object_in_named_box('c1')\nb = p.get_named_box('c1')\nt = p.get_named_box('t1')\nc2 = b.object\nc.call('clear')");
    CHECK(ran() && truth(x, "all(w.exists() for w in (p, c, o, b, t, c2)) and o.classname == 'coll' and b.classname == 'coll'"), "wrappers of live objects");
    CHECK(host_attached - before == 4, "the watcher attaches once to each object");
    code(x, "l = api.List(); l.append(o); h = api.Hashtab(); h.store('k', o)"); CHECK(ran() && truth(x, "l.get(0) is o and h.lookup('k') is o"), "containers return the wrapper");

    clear(); host_object_delete("c1");
    CHECK(!host_errors[0] && host_attached - before == 2, "a deleted box");
    CHECK(truth(x, "dead(c, lambda: c.call('clear'), lambda: c.classname, lambda: c.box, lambda: c.patcher) and dead(o, lambda: o.classname, lambda: o.get_attr_sym('name')) and dead(c2)"), "each wrapper of its object raises");
    CHECK(truth(x, "dead(b, lambda: b.object, lambda: b.classname, b.get_nextobject, lambda: b.rect)"), "the Box raises");
    CHECK(truth(x, "'Box' in repr(b) and 'Coll' in repr(c) and 'deleted' in repr(b)"), "repr does not");
    CHECK(truth(x, "dead(o, lambda: l.get(0), lambda: h.lookup('k'), lambda: api.List().append(o))"), "a container does not return it");
    CHECK(truth(x, "t.exists() and p.exists() and t.classname == 'toggle'"), "other objects stay");

    host_object_new("coll", "c1"); // as after an undo
    CHECK(truth(x, "dead(c) and dead(b) and api.Coll('c1').exists() and p.get_named_box('c1').exists()"), "an undo makes a new object");
    for (int i = 0; i < 20; i++) { code(x, "c = api.Coll('c1'); b = c.box; c.call('clear')"); host_object_delete("c1"); host_object_new("coll", "c1"); CHECK(ran() && truth(x, "dead(c) and dead(b)"), "an address that Max uses again"); }

    code(x, "c = api.Coll('c1'); u = api.Coll('c1'); u.unregister()"); CHECK(ran() && truth(x, "u.exists() and not c.exists()"), "unregister ends the watch");
    code(x, "del c, o, c2, u, l, h, b; gc.collect()"); CHECK(ran(), "wrappers are freed");
    clear(); host_object_delete("c1"); CHECK(!host_errors[0], "an object without wrappers");

    host_patcher_delete(); CHECK(truth(x, "dead(p, lambda: p.name, lambda: p.get_named_box('t1')) and 'deleted' in repr(p)"), "Patcher");
    code(x, "p = api.get_patcher()"); CHECK(ran() && truth(x, "p.exists()"), "Patcher again");

    code(x, "__import__('builtins').kept = p.get_named_box('t1')"); clear(); host_delete(x);
    x = host_create("@name __main__"); code(x, DEAD);
    CHECK(truth(x, "kept.exists() and kept.classname == 'toggle'"), "a wrapper outlives its py object");
    clear(); host_object_delete("t1"); CHECK(truth(x, "dead(kept, lambda: kept.classname)"), "and still learns of the deletion");
    code(x, "del __import__('builtins').kept");

    host_attach_fails = 1; host_object_new("coll", "c2");
    code(x, "import api\nc = api.Coll('c2'); c.call('clear')"); CHECK(ran() && truth(x, "c.exists()"), "without a watcher, as before");
    host_attach_fails = 0; code(x, "del c"); host_object_delete("c2");
    host_delete(x);
}

static void test_matrix(int reuse)
{
    host_matrix_reuse = reuse;
    void* x = host_create("@name __main__");
    host_matrix_new("m", "float32", 4, 2);
    code(x, DEAD); code(x, "import api\nm = api.Matrix('m')\nm.set_data([float(i) for i in range(8)])");
    CHECK(ran() && truth(x, "m.get_data() == list(range(8)) and m.dim == [4, 2]") && !host_matrix_locks(), "Matrix");
    CHECK(truth(x, "err(api.Matrix, 'none') == \"ValueError: no matrix named 'none'\""), "a missing matrix");
    code(x, "v = memoryview(m); w = memoryview(m); v.release()"); CHECK(ran() && host_matrix_locks() == 1, "views lock it");
    host_matrix_rename("m", "n"); code(x, "w.release()"); CHECK(ran() && !host_matrix_locks(), "a renamed one is unlocked");
    host_matrix_new("m", "float32", 1, 1); code(x, "v = memoryview(m); m.name = 'n'");
    CHECK(ran() && truth(x, "'another matrix' in err(memoryview, m)") && host_matrix_locks() == 1, "one matrix at a time has views");
    code(x, "v.release(); m.name = 'm'; w = memoryview(m)"); CHECK(ran() && host_matrix_locks() == 1, "then the next");

    host_matrix_delete("m");
    CHECK(truth(x, "{err(f) for f in (m.get_data, m.clear, m.refresh, m.myfill2d, m.lock, lambda: memoryview(m), lambda: m.set_data([1.0]), lambda: m.unlock(0))} == {\"ValueError: no matrix named 'm'\"}"), "each method raises after it is deleted");
    CHECK(truth(x, "not m.is_matrix() and m.dim == [1, 1]"), "the last info stays");
    host_matrix_new("m", "char", 3, 2);
    CHECK(truth(x, "m.is_matrix() and m.get_data() == [0] * 6 and m.type == 'char'"), "a new matrix of that name is used");
    code(x, "u = memoryview(m); w.release()"); CHECK(ran() && host_matrix_locks() == 1, "the end of an old view keeps the lock of a new one");
    code(x, "u.release()"); CHECK(ran() && !host_matrix_locks(), "the new view unlocks");
    code(x, "w = memoryview(m)"); host_matrix_delete("m"); host_matrix_new("m", "char", 1, 1);
    code(x, "u = memoryview(m); u.release()"); CHECK(ran() && !host_matrix_locks(), "an old view does not keep the lock of a new one");
    code(x, "w.release()"); CHECK(ran() && !host_matrix_locks(), "a view that outlives its matrix"); host_matrix_delete("m");
    host_matrix_delete("n"); host_delete(x);
}

static void test_database(void)
{
    void* x = host_create("@name __main__");
    code(x, DEAD); code(x, "import api, gc\nd = api.Database('d', ':memory:')\nfs = [lambda: d.query_table_new('t'), lambda: d.query_table_addcolumn('t', 'c', 'x', ''), d.transaction_start, d.transaction_end, d.transaction_flush, lambda: d.query_direct('x'), lambda: d.view_create('x')]\nshut = lambda: {err(f) for f in fs} == {\"RuntimeError: database 'd' is not open\"}");
    CHECK(ran() && truth(x, "shut()"), "a Database before open");
    code(x, "d.open(); v = d.view_create('q'); r = v.getresult()"); CHECK(ran() && truth(x, "d.query_table_new('t') == 0 and r.numrecords() == 3"), "an open Database");
    CHECK(truth(x, "'could not create view' in err(d.view_create, 'bad')"), "a view that fails");
    code(x, "d.close()");
    CHECK(truth(x, "shut() and all('closed' in err(f) for f in (v.getresult, lambda: v.setquery('q'), r.numrecords, r.reset))"), "after close, with its views and results");
    code(x, "d.open(); w = d.view_create('q')"); CHECK(ran() && truth(x, "'closed' in err(v.getresult) and 'closed' in err(d.view_remove, v)"), "a view of an earlier session");
    code(x, "del v, r; gc.collect()"); CHECK(ran() && host_db_views == 1, "its destructor leaves the new session alone");
    code(x, "d.view_remove(w)"); CHECK(ran() && !host_db_views && truth(x, "'removed' in err(w.getresult)"), "a removed view");
    code(x, "w = d.view_create('q'); del w; gc.collect()"); CHECK(ran() && !host_db_views, "a collected view is removed");
    host_delete(x);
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

/* ---- [py_ext] ---- */

static char ext_path[1200];
static const char* script(const char* name, const char* text) { snprintf(ext_path, sizeof ext_path, "%s/%s", host_root, name); file_write(ext_path, text); return ext_path; }
static void* ext(const char* name, const char* text, const char* attrs)
{
    char args[1400];
    snprintf(args, sizeof args, "%s %s", script(name, text), attrs);
    clear();
    return host_create_ext(args);
}
static int said(const char* s) { int same = out_is(s); if (same) clear(); return same; }
static void sent(void* x, long inlet, const char* message, const char* args) { clear(); host_send_inlet(x, inlet, message, args); }

static const char* ECHO =
    "import api\n"
    "@api.external\n"
    "class Echo:\n"
    "    def __init__(self):\n"
    "        self.inlets = 3\n"
    "        self.outlets = 2\n"
    "    def show(self, *a): self._outlets[0].anything('got', self.inlet, *[str(v) for v in a])\n"
    "    def bang(self): self.show('bang')\n"
    "    def int(self, n): self.show('int', n)\n"
    "    def float(self, n): self.show('float', n)\n"
    "    def list(self, *a): self.show('list', *a)\n"
    "    def note(self, pitch, velocity=64): self._outlets[1].list((pitch, velocity))\n"
    "    def nest(self):\n"
    "        self._outlets[1].bang()\n"
    "        self.show('after')\n"
    "    def fail(self): 1/0\n"
    "    def _hidden(self): self.show('hidden')\n"
    "    def busy(self):\n"
    "        while True: pass\n"
    "    def later(self, ms): api.schedule(ms, self._outlets[1], 'int', 9)\n"
    "    def plain(self): api.out(7)\n";

static void* nested;
static void nest(void* outlet) { if (strstr(host_out, "o1 bang")) { host_on_output = NULL; host_send_inlet(nested, 2, "int", "5"); } }

static void test_ext_messages(void)
{
    void* x = ext("echo.py", ECHO, "@name echo");
    CHECK(said("") && host_inlets(x) == 3 && host_outlets(x) == 2, "__init__ sets the inlets and outlets");
    sent(x, 0, "bang", ""); CHECK(said("o0 got 0 bang\n"), "bang");
    sent(x, 1, "int", "5"); CHECK(said("o0 got 1 int 5\n"), "int, with self.inlet");
    sent(x, 2, "float", "1.5"); CHECK(said("o0 got 2 float 1.5\n"), "float");
    sent(x, 0, "list", "1 2.5 a"); CHECK(said("o0 got 0 list 1 2.5 a\n"), "list");
    sent(x, 0, "note", "60"); CHECK(said("o1 list 60 64\n"), "any other message, with a default argument");
    sent(x, 0, "plain", ""); CHECK(said("o0 int 7\n"), "api.out uses the first outlet");
    nested = x; clear(); host_on_output = nest; host_send_inlet(x, 1, "nest", "");
    CHECK(said("o1 bang\no0 got 2 int 5\no0 got 1 after\n"), "self.inlet survives a message during output");
    sent(x, 0, "nothing", "1"); CHECK(err_has("has no method 'nothing'") && !host_out[0], "a message without a method");
    sent(x, 0, "inlets", "1"); CHECK(err_has("has no method 'inlets'"), "an attribute is not a method");
    sent(x, 0, "_hidden", ""); CHECK(err_has("has no method '_hidden'"), "nor is a name with _");
    sent(x, 0, "fail", ""); CHECK(err_has("error in fail") && err_has("echo.py\", line") && err_has("ZeroDivisionError"), "an error has a traceback");
    sent(x, 0, "note", ""); CHECK(err_has("TypeError"), "a wrong number of arguments");
    sent(x, 0, "bang", ""); CHECK(said("o0 got 0 bang\n"), "the object works after an error");

    clear(); host_send_scheduler(x, 2, "note", "61 1"); CHECK(said(""), "nothing runs on the scheduler thread");
    host_send_scheduler(x, 1, "int", "4"); host_qelems();
    CHECK(said("o1 list 61 1\no0 got 1 int 4\n"), "its messages run later, in order, with their inlet");
    sent(x, 0, "later", "10"); CHECK(said(""), "api.schedule");
    host_run(host_now + 20, 1); CHECK(said("o1 int 9\n"), "on self._outlets");

    host_attr(x, "max_execution_time", "100");
    sent(x, 0, "busy", ""); CHECK(err_has("CodeTimeout"), "@max_execution_time");
    host_send_scheduler(x, 1, "bang", "");
    host_delete(x); clear(); host_qelems(); CHECK(said(""), "deleted with a message waiting");

    x = ext("any.py", "class External:\n    def anything(self, *a): self._outlets[0].list(list(a))\n    def real(self): self._outlets[0].bang()\n", "");
    CHECK(said("") && host_inlets(x) == 1 && host_outlets(x) == 1, "a class named External, 1 inlet and outlet");
    sent(x, 0, "foo", "1 b"); CHECK(said("o0 list foo 1 b\n"), "anything() gets the name and the arguments");
    sent(x, 0, "int", "3"); CHECK(said("o0 list int 3\n"), "also of int");
    sent(x, 0, "real", ""); CHECK(said("o0 bang\n"), "only without a method");
    host_delete(x);
}

static void test_ext_load(void)
{
    clear();
    void* x = host_create_ext("");
    CHECK(x && err_has("no script: use [py_ext script.py]") && host_outlets(x) == 1, "no script");
    sent(x, 0, "bang", ""); CHECK(err_has("no script is loaded"), "a message without a script");
    sent(x, 0, "reload", ""); CHECK(err_has("no script: use"), "reload without one");
    clear(); host_send_symbol(x, "load", script("echo.py", ECHO)); CHECK(said("") && host_inlets(x) == 3 && host_outlets(x) == 2, "load");
    sent(x, 0, "bang", ""); CHECK(said("o0 got 0 bang\n"), "and it runs");
    clear(); host_send_symbol(x, "load", "missing.py"); CHECK(err_has("script not found: missing.py"), "load of a missing file");
    sent(x, 0, "bang", ""); CHECK(said("o0 got 0 bang\n"), "keeps the last script");
    host_delete(x);

    char later[1200]; snprintf(later, sizeof later, "%s/later.py", host_root); unlink(later); clear();
    x = host_create_ext(later);
    CHECK(err_has("script not found"), "a missing script");
    script("later.py", "class External:\n    def bang(self): self._outlets[0].int(1)\n");
    sent(x, 0, "reload", ""); host_send(x, "bang", ""); CHECK(said("o0 int 1\n"), "reload once it exists");
    host_delete(x);

    x = ext("bad.py", "import api\napi.schedule\nclass External:\n    def bang(self) 1\n", "");
    CHECK(x && err_has("the script did not load") && err_has("SyntaxError") && host_outlets(x) == 1, "a syntax error");
    host_delete(x);
    x = ext("none.py", "x = 1\n", ""); CHECK(err_has("no class marked @api.external"), "no class"); host_delete(x);
    x = ext("many.py", "class External:\n    def __init__(self): self.inlets = 17\n", ""); CHECK(err_has("self.inlets must be an int from 1 to 16, not 17") && host_inlets(x) == 1, "too many inlets"); host_delete(x);
    x = ext("early.py", "import api\nclass External:\n    def __init__(self): api.out(1)\n", ""); CHECK(err_has("no outlets yet"), "output in __init__"); host_delete(x);
    x = ext("early.py", "import api\nclass External:\n    def __init__(self): api.get_outlet()\n", ""); CHECK(err_has("no outlets yet"), "get_outlet in __init__"); host_delete(x);
    x = ext("clocks.py", "import api\nc = api.Clock(print)\nc.delay(5)\n1/0\n", ""); host_run(host_now + 20, 0);
    CHECK(err_has("ZeroDivisionError") && !err_has("Clock"), "a script that fails stops its clocks"); host_delete(x);
    host_run(host_now + 20, 0);
}

#define VERSION(n, in, out, body) "import api\nclass V" n ":\n    def __init__(self): self.inlets = " in "; self.outlets = " out "\n    def bang(self): self._outlets[-1].int(" n ")\n" body "V = api.external(V" n ")\n"

static void test_ext_reload(void)
{
    void* x = ext("v.py", VERSION("1", "2", "2", "    def keep(self):\n        global kept\n        kept = self._outlets\n        self.c = api.Clock(self.tick)\n        self.c.delay(10)\n    def tick(self): api.out('tick')\n"), "@name v");
    void* other = host_create("@name other");
    sent(x, 0, "bang", ""); CHECK(said("o1 int 1\n"), "version 1");
    host_send(x, "keep", ""); host_run(host_now + 20, 0); CHECK(said("o0 tick\n"), "a clock of the script");

    host_send(x, "keep", ""); script("v.py", VERSION("2", "4", "4", "    def old(self): kept[1].int(5)\n"));
    sent(x, 0, "reload", ""); CHECK(said("") && host_inlets(x) == 4 && host_outlets(x) == 4, "reload adds inlets and outlets");
    host_run(host_now + 20, 0); CHECK(said(""), "the clocks of the last version are closed");
    sent(x, 0, "bang", ""); CHECK(said("o3 int 2\n"), "version 2");
    sent(x, 0, "old", ""); CHECK(err_has("ValueError: Outlet is null") && !host_out[0], "an outlet of the last version raises");
    sent(x, 0, "keep", ""); CHECK(err_has("no method 'keep'"), "its methods are gone");

    script("v.py", "import api\nV2 = 0\napi.Clock(print).delay(5)\nbroken(\n");
    sent(x, 0, "reload", ""); CHECK(err_has("SyntaxError") && host_outlets(x) == 4, "a version that does not load");
    sent(x, 0, "bang", ""); CHECK(said("o3 int 2\n"), "keeps the last one");
    script("v.py", "import api\nclass External:\n    def __init__(self):\n        self.c = api.Clock(self.tick)\n        self.c.delay(5)\n        1/0\n    def tick(self): api.out('bad')\n");
    sent(x, 0, "reload", ""); CHECK(err_has("ZeroDivisionError"), "an error in __init__");
    clear(); host_run(host_now + 20, 0); host_send(x, "bang", ""); CHECK(said("o3 int 2\n"), "also, without the clocks of the new one");

    script("v.py", VERSION("3", "1", "1", "")); host_send_symbol(other, "exec", "pass");
    sent(x, 0, "reload", ""); CHECK(said("") && host_inlets(x) == 1 && host_outlets(x) == 1, "reload removes them");
    sent(x, 0, "bang", ""); CHECK(said("o0 int 3\n"), "version 3");
    host_send_scheduler(x, 0, "reload", ""); CHECK(said(""), "reload from the scheduler thread");
    script("v.py", VERSION("4", "1", "2", "")); host_qelems(); host_send(x, "bang", ""); CHECK(said("o1 int 4\n"), "runs on the main thread");

    CHECK(host_file_changed("v.py") == 0, "no file is watched");
    host_attr(x, "autowatch", "1"); script("v.py", VERSION("5", "1", "1", ""));
    clear(); CHECK(host_file_changed("v.py") == 1, "@autowatch 1"); host_send(x, "bang", ""); CHECK(said("o1 int 4\n"), "not in the callback");
    host_qelems(); host_send(x, "bang", ""); CHECK(said("o0 int 5\n"), "then it reloads");
    clear(); host_send_symbol(x, "load", script("w.py", VERSION("6", "1", "1", "")));
    CHECK(host_file_changed("v.py") == 0 && host_file_changed("w.py") == 1, "load watches the new file");
    host_attr(x, "autowatch", "0"); CHECK(host_file_changed("w.py") == 0, "@autowatch 0");
    host_delete(x); host_delete(other); host_qelems();

    x = ext("echo.py", ECHO, "@name echo @autowatch 1"); CHECK(host_file_changed("echo.py") == 1, "@autowatch in the box");
    host_delete(x);
}

static void nest_reload(void* outlet) { host_on_output = NULL; script("v.py", VERSION("2", "1", "1", "")); host_send(nested, "reload", ""); }
static void test_ext_reload_inside(void)
{
    void* x = nested = ext("v.py", VERSION("1", "1", "3", ""), "");
    clear(); host_on_output = nest_reload; host_send(x, "bang", "");
    CHECK(said("o2 int 1\n") && host_outlets(x) == 3, "a reload that its own output causes waits");
    host_qelems(); host_send(x, "bang", ""); CHECK(said("o0 int 2\n") && host_outlets(x) == 1, "until the script returns");
    host_delete(x);
}

static void read_back(void* x) { strcat(host_out, host_getvalue(x)); }
static void test_ext_state(void)
{
    void* x = ext("state.py", "import api\n@api.external\nclass S:\n    v = [1, 0.5, 'a']\n    def getvalue(self): return self.v\n    def setvalue(self, *v): self.v = list(v)\n"
        "    def set(self, *v):\n        self.v = list(v)\n        api.value_changed()\n    def one(self): self.v = 3\n    def none(self): self.v = None\n    def big(self): self.v = [0] * 256\n    def bad(self): self.v = {}\n"
        "    def preset(self): api.preset_store('set', *self.v)\n    def store(self): api.preset_store('set', 1)\n", "");
    CHECK(said("") && !strcmp(host_getvalue(x), "1 0.5 a"), "getvalue");
    clear(); host_setvalue(x, "4 5"); CHECK(said("") && !strcmp(host_getvalue(x), "4 5"), "setvalue");
    clear(); host_modified = 0; host_on_modified = read_back; host_send(x, "set", "7"); host_on_modified = NULL;
    CHECK(host_modified == 1 && said("7"), "api.value_changed tells [pattr], which reads the value");
    CHECK(!strcmp(host_getvalue_scheduler(x), "7"), "another thread reads the last value");
    host_send(x, "one", ""); CHECK(!strcmp(host_getvalue(x), "3"), "a value that is not a list");
    host_send(x, "none", ""); clear(); CHECK(!strcmp(host_getvalue(x), "none") && said(""), "None is no value");
    host_send(x, "big", ""); clear(); CHECK(!strcmp(host_getvalue(x), "none") && err_has("at most 255 items, got 256"), "too many items");
    host_send(x, "bad", ""); clear(); CHECK(!strcmp(host_getvalue(x), "none") && err_has("TypeError: getvalue"), "another type");
    host_setvalue(x, "4 5"); clear(); host_send(x, "preset", ""); CHECK(out_is("") && !strcmp(host_preset, "py_ext set 4 5 "), "preset");
    sent(x, 0, "store", ""); CHECK(err_has("preset_store: only valid"), "preset_store outside preset()");
    host_modified = 0; sent(x, 0, "reload", ""); CHECK(host_modified == 1, "a reload tells [pattr]");
    host_delete(x);

    x = ext("any.py", "class External:\n    def anything(self, *a): self._outlets[0].list(list(a))\n", "");
    clear(); host_setvalue(x, "1"); host_send(x, "preset", ""); host_getvalue(x); CHECK(said(""), "a script without these methods is left alone");
    host_delete(x);
    x = host_create("@name plain"); code(x, "import api\napi.value_changed()"); CHECK(err_has("only valid in the script of a [py_ext]"), "value_changed in [py]"); host_delete(x);
}

static void test_ext_editor(void)
{
    void* x = ext("v.py", VERSION("1", "1", "1", ""), "@autowatch 1");
    char path[1200]; strcpy(path, ext_path);
    host_send(x, "dblclick", "");
    CHECK(host_window_open() && host_box_buttons == (EDITOR_SAVE | EDITOR_REVERT) && !strcmp(host_window_title, "v.py") && strstr(host_box_text, "class V1"), "double-click opens the script");
    clear(); host_box_event(EDITOR_SAVE, VERSION("2", "1", "2", ""), NULL); host_send(x, "bang", "");
    CHECK(said("o1 int 2\n") && file_is(path, VERSION("2", "1", "2", "")), "Save writes and reloads");
    host_box_event(EDITOR_SAVE, "broken(", NULL); CHECK(err_has("SyntaxError") && file_is(path, "broken("), "Save of a broken script");
    clear(); host_send(x, "bang", ""); CHECK(said("o1 int 2\n"), "keeps the last one");
    script("v.py", VERSION("3", "1", "1", "")); host_box_event(EDITOR_REVERT, "x", NULL); CHECK(strstr(host_box_text, "class V3") != NULL, "Revert");
    clear(); host_window_close(VERSION("4", "1", "1", ""), 1); host_send(x, "bang", ""); CHECK(said("o1 int 2\n"), "no Python during the close");
    host_qelems(); host_send(x, "bang", ""); CHECK(said("o0 int 4\n"), "then it reloads");
    host_send(x, "dblclick", ""); host_window_close(VERSION("4", "1", "1", ""), 0); script("v.py", VERSION("5", "1", "1", "")); clear(); host_qelems(); host_send(x, "bang", "");
    CHECK(said("o0 int 4\n"), "a close without an edit does not reload");
    host_send(x, "dblclick", ""); CHECK(strstr(host_box_text, "class V5") != NULL, "the window shows the file as it is");
    host_delete(x); CHECK(!host_window_open(), "deleting the object closes the window");

    x = ext("bad.py", "broken(", ""); host_send(x, "dblclick", "");
    clear(); host_box_event(EDITOR_SAVE, VERSION("1", "1", "2", ""), NULL); host_send(x, "bang", ""); CHECK(said("o1 int 1\n"), "a script that never loaded can be repaired in the editor");
    host_delete(x);
    host_has_py_code = 0;
    x = ext("v.py", VERSION("1", "1", "1", ""), ""); host_send(x, "dblclick", ""); CHECK(err_has("py_code is missing") && !err_has("jed"), "without py_code");
    host_delete(x); host_has_py_code = 1;
}

static void test_ext_leaks(void)
{
    void* py = host_create("@name leak");
    code(py, "import gc, sys\ndef live(): gc.collect(); return sum(type(o).__name__ == 'Leaky' for o in gc.get_objects())");
    const char* text = "import api\n@api.external\nclass Leaky:\n    def __init__(self): self.outlets = 2; self.c = api.Clock(self.bang)\n    def bang(self): self._outlets[0].bang()\n";
    for (int i = 0; i < 5; i++) { void* x = ext("leak.py", text, ""); host_send(x, "bang", ""); host_send(x, "reload", ""); host_send(x, "reload", ""); host_delete(x); }
    CHECK(truth(py, "live() == 0"), "no instance is left after reload and delete");
    host_delete(py);
}

static void* example(const char* name) { char args[1400]; snprintf(args, sizeof args, "%s/%s", examples, name); clear(); return host_create_ext(args); }
static void test_ext_examples(void)
{
    void* x = example("simple.py"); host_send(x, "int", "5"); host_send(x, "set_value", "6"); host_send(x, "bang", ""); host_send(x, "float", "0.5");
    CHECK(said("o0 int 5\no0 int 6\no1 float 0.5\n"), "simple.py"); host_delete(x);
    x = example("scale.py"); host_send_inlet(x, 1, "float", "3"); host_send(x, "int", "2"); CHECK(said("o0 float 6\n"), "scale.py"); host_delete(x);
    x = example("counter.py"); host_send(x, "bang", ""); host_send(x, "bang", ""); CHECK(said("o0 int 1\no0 int 2\n") && !strcmp(host_getvalue(x), "2"), "counter.py");
    host_send(x, "preset", ""); CHECK(!strcmp(host_preset, "py_ext set 2 "), "saves in [preset]");
    clear(); host_modified = 0; host_setvalue(x, "9"); CHECK(said("o0 int 9\n") && host_modified == 0, "and [pattr]"); host_delete(x);
    x = example("live_edit.py"); host_send(x, "bang", ""); CHECK(said("o0 list 60 100\n"), "live_edit.py"); host_delete(x);
    x = example("arpeggiator.py"); host_send(x, "list", "60 90"); host_send(x, "list", "64 80"); host_send(x, "bang", ""); host_send(x, "bang", ""); host_send(x, "list", "64 0"); host_send(x, "bang", "");
    CHECK(said("o0 list 60 90\no0 list 64 80\no0 list 60 90\n"), "arpeggiator.py"); host_delete(x);
    x = example("euclidean.py"); for (int i = 0; i < 4; i++) host_send(x, "bang", ""); CHECK(said("o0 bang\no0 bang\n"), "euclidean.py"); host_delete(x);
    x = example("life.py"); host_send(x, "fill", "1."); host_send(x, "bang", ""); CHECK(strstr(host_out, "o0 list 62 110\no0 list 65 110\n") == host_out && !host_errors[0], "life.py");
    for (int i = 0; i < 40; i++) host_send(x, "bang", ""); CHECK(!host_errors[0], "over generations"); host_delete(x);
    x = example("../tests/ext_io.py"); CHECK(said("") && host_inlets(x) == 2, "ext_io.py of the test patch");
    host_send(x, "reload", ""); host_send_inlet(x, 3, "int", "5"); CHECK(said("o0 inlet 3 5\n") && host_outlets(x) == 4, "changes its inlets and outlets");
    host_send(x, "reload", ""); host_send(x, "bang", ""); CHECK(said("o0 int 0\n") && host_outlets(x) == 1, "at each reload"); host_delete(x);
    x = example("step_sequencer.py"); clear(); host_send(x, "int", "1"); host_run(host_now + 300, 1); host_send(x, "int", "0");
    CHECK(strstr(host_out, "o0 list 60 110 100\no0 list 63 80 100\n") == host_out && !host_errors[0], "step_sequencer.py"); host_delete(x);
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
    void* first = ext("echo.py", ECHO, "");
    x = host_create(""); CHECK(truth(x, "__name__ == '__main__'"), "the first [py] is __main__, also after a [py_ext]");
    host_delete(x); host_delete(first);
    snprintf(text, sizeof text, "%s/quit.txt", host_root); unlink(text);
    host_quit(NULL);
    CHECK(file_is(text, "bye"), "atexit handlers run when Max quits");
    return;
#endif
    host_delete(x);
}

int main(int argc, char** argv)
{
    snprintf(host_root, sizeof host_root, "%s", argv[1]);
    examples = argv[2];
    ext_main(NULL);
    void* last = host_create("@name last"); // keeps the interpreter
    test_timeout(); test_schedule(); test_clock(); test_time_object(); test_out(); test_modules(); test_reload(); test_api_owner(); test_buffer(); test_deleted(); test_matrix(0); test_matrix(1); test_database(); test_function(); test_preset(); test_editor();
    test_ext_messages(); test_ext_load(); test_ext_reload(); test_ext_reload_inside(); test_ext_state(); test_ext_editor(); test_ext_leaks(); test_ext_examples();
    test_end(last);
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
