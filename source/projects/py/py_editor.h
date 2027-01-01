// SPDX-License-Identifier: MIT
// py_editor.h: the window py opens on double-click, with a py_code
// box in it. Main thread only.

#ifndef PY_EDITOR_H
#define PY_EDITOR_H

#include "ext.h"
#include "ext_obex.h"

#include "py_editor_abi.h"

#include <stdbool.h>

// `text` is valid until the handler changes the editor's text.
typedef void (*editor_handler)(void* owner, long event, const char* text, const char* path);

typedef struct t_editor {
    void* owner;
    editor_handler handler;
    t_object* patcher;  // NULL: no window
    t_object* view;
    t_object* box;
    bool cleaning;
    // The file the text belongs to; "" for none. The object may load another file
    // while the window is open, so Save cannot use the object's current one.
    char filename[MAX_PATH_CHARS];
    short path;
    bool modified;      // the text of a closed window is not saved in a file
} t_editor;

void editor_init(t_editor* e, void* owner, editor_handler handler);

// Open the window, or bring it to the front. False if py_code is missing.
bool editor_open(t_editor* e, const char* title, long buttons, const char* text);

// After a load or save: new title bar and text (NULL keeps it), nothing modified.
void editor_update(t_editor* e, long buttons, const char* text);

// Call first in the owner's notify method. True if the editor sent the message.
bool editor_notify(t_editor* e, t_symbol* msg, void* sender, void* data);

// Close the window and discard its edits. Call when the owner is freed.
void editor_free(t_editor* e);

// Also the title of an open window.
void editor_set_file(t_editor* e, const char* filename, short path);

// Write `text` to the text's file.
t_max_err editor_write_file(t_editor* e, const char* text);

#endif
