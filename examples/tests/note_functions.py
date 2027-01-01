"""Functions for [py @fn <name>], which calls one with the numbers it receives.
See patchers/tests/test_features/test_fn.maxpat."""

SCALE = [0, 2, 4, 5, 7, 9, 11]      # semitones above C


def snap(pitch):
    """The nearest note of SCALE; the lower one of two"""
    for distance in range(12):
        for p in (pitch - distance, pitch + distance):
            if p % 12 in SCALE:
                return p
    return pitch


def soften(pitch, velocity):
    """The same note with a softer velocity curve"""
    return [pitch, round(127 * (velocity / 127) ** 2)]


def average(*values):
    """The mean of any count of numbers"""
    return sum(values) / len(values)
