"""State for [preset], for test_preset.maxpat: @fn change and @onpreset save()."""

import api

value = 0
words = "none"


def change(n):
    """A number changes the state"""
    global value, words
    value = n
    words = f"n is {n}, half is {n / 2}"
    return show()


def show():
    return [value, words]


def save():
    """[preset] is storing: recall sends these messages back"""
    api.preset_store("exec", f"value, words = {value!r}, {words!r}")
    api.preset_store("eval", "show()")
