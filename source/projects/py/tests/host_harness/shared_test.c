// SPDX-License-Identifier: MIT
// py in a Python that another external started: `import api` still works.
// Usage: shared_test WORK [other-api]: a module of that name is loaded before.
#include "Python.h"
#include "max_host.h"

#include <stdio.h>
#include <string.h>

void ext_main(void*);

static int fails;
#define CHECK(c, msg) do { int ok_ = (c); fails += !ok_; printf("%s shared: %s\n", ok_ ? "ok  " : "FAIL", msg); if (!ok_) printf("%s", host_errors); } while (0)

static void run(void* x, const char* code)
{
    host_out[0] = host_errors[0] = 0;
    host_send_symbol(x, "exec", code);
}

int main(int argc, char** argv)
{
    int other_api = argc > 2;
    setvbuf(stdout, NULL, _IONBF, 0);
    snprintf(host_root, sizeof host_root, "%s", argv[1]);

    Py_Initialize(); // as zedit or mamba does
    if (other_api)
        PyRun_SimpleString("import sys, types\nsys.modules['api'] = types.ModuleType('api')");
    PyEval_SaveThread();

    ext_main(NULL);
    void* x = host_create("@name one");
    if (other_api) {
        CHECK(strstr(host_errors, "another module named 'api'") != NULL, "another api is reported");
        run(x, "import api\nassert not hasattr(api, 'out')");
        CHECK(!host_errors[0], "and is left alone");
        return fails != 0;
    }
    CHECK(!host_errors[0], "first object");
    run(x, "import api\napi.out(5)\napi.get_outlet().int(6)");
    CHECK(!host_errors[0] && strstr(host_out, "left int 5\nleft int 6"), "api reaches the object");
    run(x, "import clocking\nassert clocking.api is api");
    CHECK(!host_errors[0], "py's modules find it");
    run(x, "n = []\nc = api.Clock(lambda: n.append(1))\nc.delay(5)");
    host_run(host_now + 10, 0);
    run(x, "assert n == [1]");
    CHECK(!host_errors[0], "a clock runs");

    void* y = host_create("@name two");
    run(y, "import api, __main__\n__main__.first = api\napi.out(7)");
    CHECK(!host_errors[0] && strstr(host_out, "left int 7"), "second object");
    host_delete(x);
    host_delete(y);
    x = host_create("@name three");
    run(x, "import api, __main__\nassert api is __main__.first\napi.out(8)");
    CHECK(!host_errors[0] && strstr(host_out, "left int 8"), "an object after the last was deleted");
    return fails != 0;
}
