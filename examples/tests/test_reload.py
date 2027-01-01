"""Edits a module that two others use, for test_reload.maxpat."""

import os
import sys
import tempfile

FOLDER = os.path.join(tempfile.gettempdir(), "py_test_reload")


def write(name, text):
    with open(os.path.join(FOLDER, name + ".py"), "w") as f:
        f.write(text)


def edit(number):
    """As saving the module in an editor"""
    write("reload_number", f"def number(): return {number}\n")


os.makedirs(FOLDER, exist_ok=True)
if FOLDER not in sys.path:
    sys.path.append(FOLDER)
edit(1)
write("reload_user", "from reload_number import number\ndef show(): return number()\n")

import reload_user


def show():
    return reload_user.show()
