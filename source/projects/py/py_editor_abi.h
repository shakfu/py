// SPDX-License-Identifier: MIT
// py_editor_abi.h: how py uses a py_code box as its editor.
// Bump PY_EDITOR_ABI on any change.
//
// A_CANT methods of py_code, each with a py_editor_state*:
//   editor_set  the box becomes an editor for its attached client; returns PY_EDITOR_ABI
//   editor_get  fills `text` and `modified`
// py_code sends its clients the notification "editor_event" with a py_editor_event*.

#ifndef PY_EDITOR_ABI_H
#define PY_EDITOR_ABI_H

#define PY_EDITOR_ABI 1

// Buttons (flags) and events. EVAL and EXEC come from Shift-Return and Cmd-Return,
// which need EDITOR_RUN. EDITOR_CLOSE is sent by editor.c, not by the box.
enum {
    EDITOR_SAVE = 1,
    EDITOR_LOAD = 2,
    EDITOR_REVERT = 4,
    EDITOR_RUN = 8,
    EDITOR_EVAL = 16,
    EDITOR_EXEC = 32,
    EDITOR_CLOSE = 64,
    EDITOR_SAVE_AS = 128  // in place of EDITOR_SAVE for text without a file
};

typedef struct py_editor_state {
    long buttons;
    const char* name;  // shown in the title bar
    const char* text;  // UTF-8. set: NULL keeps the text; get: valid until the next edit
    long modified;     // the text has unsaved edits
} py_editor_state;

typedef struct py_editor_event {
    long event;
    const char* text;  // the whole text, or for EVAL and EXEC the code to run
    const char* path;  // SAVE_AS: the absolute path chosen, else NULL
} py_editor_event;

#endif
