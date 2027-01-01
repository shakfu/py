"""For patchers/tests/test_features/test_deleted.maxpat: wrappers of objects that Max deletes."""
import api

held = {}


def grab():
    """Keep a wrapper of each object in the patch."""
    p = api.get_patcher()
    held.clear()
    for name in ("the_coll", "the_toggle", "the_sub"):
        held[name + "_box"] = p.get_named_box(name)
        held[name] = p.get_object_in_named_box(name)
    held["cord"] = p.get_firstline()
    while held["cord"].get_box1().varname != "the_toggle":
        held["cord"] = held["cord"].get_nextline()
    held["patcher"] = p
    held["matrix"] = api.Matrix("kept_matrix")
    return check()


def use(wrapper):
    """Call into the Max object, or say why not."""
    try:
        if isinstance(wrapper, api.Matrix):
            return f"{wrapper.get_data()[0]}"
        if isinstance(wrapper, api.Patchline):
            return f"outlet-{wrapper.get_outletnum()}"
        return wrapper.name if isinstance(wrapper, api.Patcher) else wrapper.classname
    except (RuntimeError, ValueError) as e:
        api.post(str(e))
        return "GONE"


def check():
    return "  ".join(f"{name}:{use(w)}" for name, w in held.items())
