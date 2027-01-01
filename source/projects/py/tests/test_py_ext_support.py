"""Tests for py_ext_support.py. Run with pytest, or directly."""

import os
import sys
import tempfile
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
PYDIR = os.path.dirname(HERE)
sys.path.insert(0, PYDIR)
sys.path.insert(0, os.path.join(PYDIR, "scripts"))

import py_ext_support as es  # noqa: E402

MARKED = "def external(c):\n    c.__max_external__ = True\n    return c\n"


def load(text, ns=None):
    """Load a script from a file."""
    ns = {"__name__": "u1"} if ns is None else ns
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "script.py")
        with open(path, "w") as f:
            f.write(text)
        try:
            return es.load(ns, path)
        finally:
            sys.path.remove(folder)


def error(text, ns=None):
    try:
        load(text, ns)
    except BaseException as e:
        return e
    raise AssertionError("no error")


def name_of(text, ns=None):
    return type(load(text, ns)[0]).__name__


def test_class_named_external():
    instance, inlets, outlets = load("class External: pass")
    assert type(instance).__name__ == "External" and (inlets, outlets) == (1, 1)


def test_marked_class_comes_first():
    assert name_of(MARKED + "class External: pass\n@external\nclass A: pass\nclass B: pass") == "A"
    assert name_of(MARKED + "@external\nclass A: pass\n@external\nclass B: pass") == "B"


def test_subclass_of_a_marked_class_is_not_marked():
    assert name_of(MARKED + "@external\nclass A: pass\nclass B(A): pass") == "A"


def test_own_class_before_an_imported_one():
    imported = MARKED + "import types\n@external\nclass Other: pass\nOther.__module__ = 'lib'\n"
    assert name_of(imported) == "Other"
    assert name_of(MARKED + "@external\nclass A: pass\n" + imported) == "A"


def test_counts():
    assert load("class External:\n  def __init__(self): self.inlets, self.outlets = 3, 16")[1:] == (3, 16)
    for bad in ("0", "17", "'2'", "True", "2.0"):
        e = error(f"class External:\n  def __init__(self): self.outlets = {bad}")
        assert isinstance(e, ValueError) and "self.outlets" in str(e)


def test_no_class():
    for text in ("x = 1", "External = 5"):
        assert "no class marked" in str(error(text))


def test_reload_finds_only_new_classes():
    ns = {"__name__": "u1"}
    load(MARKED + "n = 1\n@external\nclass A: pass", ns)
    assert name_of("class External: pass", ns) == "External" and ns["n"] == 1
    assert "no class marked" in str(error("x = 1", ns))


def test_failed_reload_leaves_the_namespace():
    ns = {"__name__": "u1"}
    instance = load("n = 1\nclass External:\n  def get(self): return n", ns)[0]
    before = dict(ns)
    for text in ("n = 2\n1/0", "n = (", "n = 2\nclass External:\n  def __init__(self): 1/0",
                 "n = 2\nclass External: inlets = 0"):
        error(text, ns)
        assert ns == before and instance.get() == 1


def test_module_beside_the_script():
    with tempfile.TemporaryDirectory() as folder:
        for name, text in (("pyext_beside.py", "n = 7"), ("s.py", "from pyext_beside import n\nclass External: inlets = n")):
            with open(os.path.join(folder, name), "w") as f:
                f.write(text)
        for _ in range(2):
            assert es.load({"__name__": "u1"}, os.path.join(folder, "s.py"))[1] == 7
        assert sys.path.count(folder) == 1
        sys.path.remove(folder)
        del sys.modules["pyext_beside"]


def test_describe_names_the_line():
    text = es.describe(error("class External:\n  def __init__(self):\n    1/0"))
    assert "line 3, in __init__" in text and text.endswith("ZeroDivisionError: division by zero")
    assert "/py_ext_support.py" not in text
    assert "line 1" in es.describe(error("x = ("))


def test_header_is_current():
    import py2c
    with open(os.path.join(PYDIR, "py_ext_support.py")) as f:
        expected = py2c.support_header("py_ext_support", f.read())
    with open(os.path.join(PYDIR, "py_ext_support.h")) as f:
        assert f.read() == expected, "run scripts/py2c.py in source/projects/py"


if __name__ == "__main__":
    tests = [(name, fn) for name, fn in sorted(globals().items()) if name.startswith("test_")]
    failed = 0
    for name, fn in tests:
        try:
            fn()
        except Exception:
            failed += 1
            print(f"FAIL {name}")
            traceback.print_exc()
    print(f"{len(tests) - failed}/{len(tests)} passed")
    sys.exit(1 if failed else 0)
