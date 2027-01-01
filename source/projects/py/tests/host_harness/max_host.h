// SPDX-License-Identifier: MIT
// A fake Max for the tests of py.c and api.c: objects, attributes, outlets, a
// scheduler with its own time, files and the editor's patcher window.
#ifndef MAX_HOST_H
#define MAX_HOST_H

#include "ext.h"
#include "ext_obex.h"

extern char host_out[65536];    // "left int 5\n" for each output
extern char host_errors[65536]; // object_error() and error()
extern char host_preset[4096];  // what preset_store() received
extern char host_root[1024];    // folder with py.mxo
extern char host_dialog[1024];  // the file that open_dialog() returns, or ""
extern void (*host_quit)(void*); // what Max calls when it quits
extern double host_float;       // the last one sent from an outlet
extern double host_now;         // scheduler time in ms
extern int host_has_py_code;    // 0: [py_code] is missing
extern void (*host_on_output)(void* outlet);

void* host_create(const char* args); // [py args]
void* host_create_ext(const char* args); // [py_ext args]: its outlets are o0, o1, ...
void host_delete(void* x);
void host_send(void* x, const char* message, const char* args); // args as typed in Max
void host_send_symbol(void* x, const char* message, const char* symbol);
void host_attr(void* x, const char* name, const char* args);
// Run clocks until `until`; overdrive: on another thread. Then run qelems.
void host_run(double until, int overdrive);
void host_scheduler(double until); // clocks only, on another thread
void host_qelems(void);
void host_buffer_new(const char* name, long frames); // a mono buffer~
void host_buffer_delete(const char* name);
extern long host_buffer_locks, host_buffer_refs;     // not released yet
extern long host_buffer_locked_frees;                // buffer~ freed while locked
void host_object_new(const char* cls, const char* name); // an object in a box of the patcher
void host_object_delete(const char* name);
void host_patcher_delete(void);      // only tells it: the fake patcher stays
extern long host_attached;           // clients attached to objects
extern int host_attach_fails;        // 1: Max refuses to attach
void host_matrix_new(const char* name, const char* type, long width, long height); // float32 or char
void host_matrix_delete(const char* name);
void host_matrix_rename(const char* name, const char* to);
long host_matrix_locks(void);
extern int host_matrix_reuse;        // 1: a new matrix gets the address of the deleted one
extern long host_db_views;
extern const char* host_scripting_name; // of the one named box in the patcher
long host_clock_count(void);         // also time objects
// The one transport, "internal" or any other name: 480 ticks per beat, 4 beats per bar.
void host_transport(int run, double tempo);
extern const char* host_time_transport; // the name set on the last time object
extern long host_itm_refs;

// [py_ext]
long host_inlets(void* x);
long host_outlets(void* x);
void host_send_inlet(void* x, long inlet, const char* message, const char* args);
void host_send_scheduler(void* x, long inlet, const char* message, const char* args); // on another thread
long host_file_changed(const char* name); // returns the number of objects that watch it
extern long host_modified;                // notifications for [pattr]
extern void (*host_on_modified)(void* x);
const char* host_getvalue(void* x);       // what [pattr] reads, or "none"
const char* host_getvalue_scheduler(void* x);
void host_setvalue(void* x, const char* args);

// The editor window.
extern char host_box_text[65536];
extern long host_box_buttons;
extern char host_window_title[256];
void host_box_event(long event, const char* text, const char* path);
void host_window_close(const char* text, int modified);
int host_window_open(void);
#endif
