// SPDX-License-Identifier: MIT
#include "py_editor.h"

#include "ext_dictobj.h"
#include "ext_path.h"
#include "ext_sysfile.h"
#include "jpatcher_api.h"

#include <string.h>

#define EDITOR_WIDTH 560
#define EDITOR_HEIGHT 420

void editor_init(t_editor* e, void* owner, editor_handler handler)
{
    memset(e, 0, sizeof(*e));
    e->owner = owner;
    e->handler = handler;
}

void editor_set_file(t_editor* e, const char* filename, short path)
{
    strncpy_zero(e->filename, filename, MAX_PATH_CHARS);
    e->path = path;
    if (e->patcher) {
        object_attr_setsym(e->patcher, gensym("title"), gensym(filename));
    }
}

t_max_err editor_write_file(t_editor* e, const char* text)
{
    t_filehandle fh;
    t_ptr_size size = (t_ptr_size)strlen(text);
    t_ptr_size written = size;
    t_max_err err = path_createsysfile(e->filename, e->path, FOUR_CHAR_CODE('TEXT'), &fh);
    if (err == MAX_ERR_NONE) {
        err = sysfile_write(fh, &written, text);
        if (err == MAX_ERR_NONE) {
            err = sysfile_seteof(fh, size);  // an existing file may be longer
        }
        sysfile_close(fh);
    }
    if (err != MAX_ERR_NONE || written != size) {
        object_error((t_object*)e->owner, "cannot write %s", e->filename);
        return MAX_ERR_GENERIC;
    }
    e->modified = false;
    return MAX_ERR_NONE;
}

// False if the box is not a py_code of this version.
static bool editor_set(t_editor* e, long buttons, const char* text)
{
    py_editor_state state = {buttons, e->filename, text, e->modified};
    return (t_ptr_int)object_method(e->box, gensym("editor_set"), &state) == PY_EDITOR_ABI;
}

static void editor_get(t_editor* e, py_editor_state* state)
{
    memset(state, 0, sizeof(*state));
    object_method(e->box, gensym("editor_get"), state);
    if (!state->text) {
        state->text = "";
    }
}

static void editor_fit(t_editor* e)
{
    t_rect r;
    if (object_attr_get_rect((t_object*)e->view, gensym("rect"), &r) == MAX_ERR_NONE) {
        r.x = r.y = 0;
        jbox_set_patching_rect(e->box, &r);
    }
}

bool editor_open(t_editor* e, const char* title, long buttons, const char* text)
{
    if (e->patcher) {
        object_method(e->patcher, gensym("front"));
        return true;
    }

    t_atom a;
    t_dictionary* d = dictionary_new();
    t_atom rect[4];
    atom_setfloat(rect, 200);
    atom_setfloat(rect + 1, 200);
    atom_setfloat(rect + 2, EDITOR_WIDTH);
    atom_setfloat(rect + 3, EDITOR_HEIGHT);
    dictionary_appendatoms(d, gensym("rect"), 4, rect);
    dictionary_appendatoms(d, gensym("defrect"), 4, rect);
    dictionary_appendsym(d, gensym("title"), gensym(title));
    dictionary_appendlong(d, gensym("enablehscroll"), 0);
    dictionary_appendlong(d, gensym("enablevscroll"), 0);
    dictionary_appendlong(d, gensym("toolbarvisible"), 0);
    dictionary_appendlong(d, gensym("statusbarvisible"), 0);
    dictionary_appendlong(d, gensym("noedit"), 1);
    atom_setobj(&a, d);
    t_object* patcher = (t_object*)object_new_typed(CLASS_NOBOX, gensym("jpatcher"), 1, &a);
    object_free(d);
    if (!patcher) {
        return false;
    }

    atom_setfloat(rect, 0);
    atom_setfloat(rect + 1, 0);
    d = dictionary_new();
    dictionary_appendsym(d, gensym("maxclass"), gensym("py_code"));
    dictionary_appendatoms(d, gensym("patching_rect"), 4, rect);
    e->box = (t_object*)newobject_fromdictionary(patcher, d);
    object_free(d);
    // A missing class gives a box of another class, not NULL.
    if (!e->box || object_classname(e->box) != gensym("py_code") || !editor_set(e, buttons, text)) {
        e->box = NULL;
        object_free(patcher);
        return false;
    }

    e->patcher = patcher;
    object_attach_byptr_register(e->owner, e->patcher, CLASS_NOBOX);
    object_attach_byptr_register(e->owner, e->box, CLASS_BOX);
    object_method(e->patcher, gensym("vis"));
    e->view = jpatcher_get_firstview(e->patcher);  // NULL before "vis"
    if (e->view) {
        object_attach_byptr_register(e->owner, e->view, CLASS_NOBOX);
        patcherview_set_locked(e->view, 1);
        editor_fit(e);
    }
    jpatcher_set_dirty(e->patcher, 0);
    jbox_grabfocus((t_jbox*)e->box);
    return true;
}

void editor_update(t_editor* e, long buttons, const char* text)
{
    e->modified = false;
    if (e->patcher) {
        editor_set(e, buttons, text);
    }
}

bool editor_notify(t_editor* e, t_symbol* msg, void* sender, void* data)
{
    if (!e->patcher || (sender != e->patcher && sender != e->box && sender != e->view)) {
        return false;
    }
    if (sender == e->box) {
        if (msg == gensym("editor_event")) {
            py_editor_event* event = (py_editor_event*)data;
            e->handler(e->owner, event->event, event->text, event->path);
        }
    } else if (sender == e->view) {
        if (msg == gensym("free")) {
            e->view = NULL;
        } else if (msg == gensym("attr_modified")) {
            editor_fit(e);
        }
    } else if (msg == gensym("free")) {
        // The patcher is freed before the box: its text is still readable.
        py_editor_state state;
        editor_get(e, &state);
        e->modified = state.modified;
        e->patcher = e->view = e->box = NULL;
        e->handler(e->owner, EDITOR_CLOSE, state.text, NULL);
    } else if (msg == gensym("attr_modified") && !e->cleaning && jpatcher_get_dirty(e->patcher)) {
        // Else closing the window asks to save a patcher.
        e->cleaning = true;
        jpatcher_set_dirty(e->patcher, 0);
        e->cleaning = false;
    }
    return true;
}

void editor_free(t_editor* e)
{
    t_object* patcher = e->patcher;
    if (!patcher) {
        return;
    }
    py_editor_state state;
    editor_get(e, &state);
    if (state.modified) {
        object_warn((t_object*)e->owner, "deleted with unsaved edits in its editor");
    }
    if (e->view) {
        object_detach_byptr(e->owner, e->view);
    }
    object_detach_byptr(e->owner, e->box);
    object_detach_byptr(e->owner, patcher);
    e->patcher = e->view = e->box = NULL;
    object_free(patcher);
}
