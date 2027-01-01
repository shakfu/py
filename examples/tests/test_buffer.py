"""A Buffer that outlives its buffer~, for test_buffer.maxpat."""

import api

NAME = "py_test_buffer"
buf = None
view = None


def frames():
    """The number of frames, looked up in the buffer~ that exists now"""
    global buf
    if buf is None:
        buf = api.get_buffer(NAME)
    return buf.framecount


def hold():
    """Lock the samples, as numpy.asarray(buf) does"""
    global view
    frames()
    view = memoryview(buf)
    api.post(f"holding {view.shape[0]} frames")


def drop():
    global view
    view = None
    api.post("released")
