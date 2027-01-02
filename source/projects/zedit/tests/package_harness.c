// SPDX-License-Identifier: MIT
// zedit.c in a package: prints the folder it serves, and checks that Python's
// home is in zedit.mxo. Usage: package_harness PACKAGE
#include "../zedit.c"

int main(int argc, char** argv)
{
    char path[1024], expected[1100];
    t_class c = {0};

    (void)argc;
    // the stub of path_toabsolutesystempath() returns the name as it is
    snprintf(path, sizeof path, "%s/externals/zedit", argv[1]);
    c.c_sym = gensym(path);

    t_py* py = py_init(&c);
    char* home = py ? py_exec_file_input_with_output(py, "import sys, json; print(sys.prefix)") : NULL;
    snprintf(expected, sizeof expected, "%s.mxo/Contents/Resources\n", path);
    if (home == NULL || strcmp(home, expected)) {
        fprintf(stderr, "FAIL Python home is %s, not %s", home ? home : "unset", expected);
        return 1;
    }
    puts(string_getptr(get_path_to_webroot(&c)));
    return 0;
}
