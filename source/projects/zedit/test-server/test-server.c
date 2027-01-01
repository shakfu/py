/**
 * @file test-server.c
 * @brief Standalone test server for zedit web interface
 *
 * Tests web app <-> server communication without Max/MSP dependencies.
 * Uses Python C API directly for code execution with output capture.
 */

#include <Python.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include "zedit_web.h"

static zedit_web* s_web = NULL;

// Python globals dictionary
static PyObject* py_globals = NULL;

/**
 * Execute Python code and capture stdout/stderr
 * Returns captured output (caller must free)
 */
static char* execute_python_with_output(void* ctx, const char* code, int is_repl_mode) {
    (void)ctx;
    PyGILState_STATE gstate = PyGILState_Ensure();

    PyObject *sys_module = NULL;
    PyObject *io_module = NULL;
    PyObject *string_io = NULL;
    PyObject *old_stdout = NULL;
    PyObject *old_stderr = NULL;
    PyObject *result = NULL;
    char *output_str = NULL;

    printf("[DEBUG] Executing code (mode=%s):\n%s\n", is_repl_mode ? "REPL" : "FILE", code);

    // Import sys and io modules
    sys_module = PyImport_ImportModule("sys");
    if (!sys_module) {
        printf("[ERROR] Failed to import sys module\n");
        PyErr_Print();
        PyGILState_Release(gstate);
        return strdup("ERROR: Failed to import sys");
    }

    io_module = PyImport_ImportModule("io");
    if (!io_module) {
        printf("[ERROR] Failed to import io module\n");
        PyErr_Print();
        Py_DECREF(sys_module);
        PyGILState_Release(gstate);
        return strdup("ERROR: Failed to import io");
    }

    // Create StringIO
    PyObject* string_io_class = PyObject_GetAttrString(io_module, "StringIO");
    string_io = PyObject_CallObject(string_io_class, NULL);
    Py_DECREF(string_io_class);

    if (!string_io) {
        printf("[ERROR] Failed to create StringIO\n");
        PyErr_Print();
        Py_DECREF(sys_module);
        Py_DECREF(io_module);
        PyGILState_Release(gstate);
        return strdup("ERROR: Failed to create StringIO");
    }

    // Save old stdout/stderr
    old_stdout = PyObject_GetAttrString(sys_module, "stdout");
    old_stderr = PyObject_GetAttrString(sys_module, "stderr");

    // Redirect stdout/stderr to StringIO
    PyObject_SetAttrString(sys_module, "stdout", string_io);
    PyObject_SetAttrString(sys_module, "stderr", string_io);

    // Execute code
    // Py_single_input: for REPL - shows expression results, interactive interpreter loop
    // Py_file_input: for editor - doesn't show expression results, runs as script
    int exec_mode = is_repl_mode ? Py_single_input : Py_file_input;
    result = PyRun_String(code, exec_mode, py_globals, py_globals);

    // Restore stdout/stderr immediately
    if (old_stdout) PyObject_SetAttrString(sys_module, "stdout", old_stdout);
    if (old_stderr) PyObject_SetAttrString(sys_module, "stderr", old_stderr);

    // Check for execution errors
    if (!result) {
        printf("[ERROR] Code execution failed\n");
        // Capture error from StringIO
        PyObject* getvalue = PyObject_GetAttrString(string_io, "getvalue");
        if (getvalue) {
            PyObject* output_obj = PyObject_CallObject(getvalue, NULL);
            if (output_obj && PyUnicode_Check(output_obj)) {
                const char* temp = PyUnicode_AsUTF8(output_obj);
                if (temp && strlen(temp) > 0) {
                    output_str = strdup(temp);
                }
                Py_DECREF(output_obj);
            }
            Py_DECREF(getvalue);
        }

        // Also print to stderr for debugging
        PyErr_Print();
    } else {
        // Get output from StringIO
        PyObject* getvalue = PyObject_GetAttrString(string_io, "getvalue");
        if (getvalue) {
            PyObject* output_obj = PyObject_CallObject(getvalue, NULL);
            if (output_obj && PyUnicode_Check(output_obj)) {
                const char* temp = PyUnicode_AsUTF8(output_obj);
                if (temp) {
                    output_str = strdup(temp);
                    printf("[DEBUG] Captured output (%zu bytes): %s\n",
                           strlen(output_str), output_str);
                }
                Py_DECREF(output_obj);
            }
            Py_DECREF(getvalue);
        }
    }

    // Cleanup
    Py_XDECREF(result);
    Py_XDECREF(string_io);
    Py_XDECREF(old_stdout);
    Py_XDECREF(old_stderr);
    Py_DECREF(sys_module);
    Py_DECREF(io_module);

    PyGILState_Release(gstate);

    return output_str ? output_str : strdup("");
}

static void signal_handler(int signo) {
    (void)signo;
    zedit_web_stop(s_web);
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);

    Py_Initialize();
    py_globals = PyDict_New();
    PyDict_SetItemString(py_globals, "__builtins__", PyEval_GetBuiltins());

    s_web = zedit_web_new(argc > 1 ? argv[1] : "../web/public",
                          execute_python_with_output, NULL);
    if (s_web == NULL) {
        perror("could not start server");
        return 1;
    }
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    const char* url = zedit_web_url(s_web);
    if (url == NULL) {
        perror("could not make a login code");
        return 1;
    }
    printf("open %s\n", url);
    int err = zedit_web_run(s_web);

    zedit_web_free(s_web);
    Py_XDECREF(py_globals);
    Py_Finalize();
    return err != 0;
}
