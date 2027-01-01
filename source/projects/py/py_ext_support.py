"""Loads the script of a [py_ext] object, run inside the py external.

py embeds this file as py_ext_support.h (scripts/py2c.py) and executes it once into
the module `_py_ext_support`.
"""

import os
import sys
import traceback

MAX_IO = 16  # PY_EXT_MAX_IO in py_ext.h
MARK = "__max_external__"  # set by api.external
NAME = "External"  # the class of a script without the decorator


def is_marked(value):
    return isinstance(value, type) and MARK in vars(value)


def find_class(namespace):
    """The last class marked @api.external, else the one named External.

    A class of the script itself comes before one that it imports.
    """
    marked = [v for v in namespace.values() if is_marked(v)]
    own = [c for c in marked if c.__module__ == namespace.get("__name__")]
    cls = (own or marked or [namespace.get(NAME)])[-1]
    if not isinstance(cls, type):
        raise TypeError("the script has no class marked @api.external, or named External")
    return cls


def count(instance, name):
    n = getattr(instance, name, 1)
    if type(n) is not int or not 1 <= n <= MAX_IO:
        raise ValueError(f"self.{name} must be an int from 1 to {MAX_IO}, not {n!r}")
    return n


def load(namespace, path):
    """Run the script in `namespace`. Return (instance, inlets, outlets).

    A reload uses the same namespace, so the classes of the last run are taken out:
    else a renamed class would leave the old one to be found. After an error the
    namespace is as before: the instance of the last run still uses it.
    """
    folder = os.path.dirname(path)
    if folder not in sys.path:
        sys.path.append(folder)  # for modules beside the script
    with open(path, "rb") as f:
        code = compile(f.read(), path, "exec")
    before = dict(namespace)
    for key, value in before.items():
        if key == NAME or is_marked(value):
            del namespace[key]
    namespace["__file__"] = path
    try:
        exec(code, namespace)
        instance = find_class(namespace)()
        return instance, count(instance, "inlets"), count(instance, "outlets")
    except BaseException:
        namespace.clear()
        namespace.update(before)
        raise


def describe(exc):
    """The traceback, without the frames of this file."""
    here = describe.__code__.co_filename
    text = traceback.TracebackException.from_exception(exc)
    text.stack[:] = [f for f in text.stack if f.filename != here]
    return "".join(text.format()).rstrip()
