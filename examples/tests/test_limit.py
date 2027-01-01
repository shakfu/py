"""Code that runs too long, for test_limit.maxpat."""

import api
import time


def spin():
    while True:
        pass


def stubborn():
    """`except Exception` does not catch the limit"""
    while True:
        try:
            spin()
        except Exception:
            pass


def slow(ms):
    """Runs for ms, then returns it"""
    end = time.monotonic() + ms / 1000
    while time.monotonic() < end:
        pass
    return ms


def one_c_call():
    """One call in C: the limit has to wait for its end"""
    start = time.monotonic()
    try:
        sum(range(300_000_000))
    finally:
        api.post(f"sum() returned after {time.monotonic() - start:.1f} s")


clock = api.Clock(spin)
