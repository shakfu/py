"""What the objects around test_features.py need: see test_features.maxpat."""

import api

GOT = []
x = 0


def got(value):
    GOT.append((value, api.clock_getftime()))


def total(*numbers):
    return sum(numbers)


def save():
    api.preset_store("exec", f"x = {x!r}")
