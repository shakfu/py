# SPDX-License-Identifier: MIT
"""
music - scales and chords for Max

A pitch is a MIDI note number. Note names follow Max: C3 is 60, middle C.
A root is a pitch or a name; a name without an octave, such as 'Eb', is in octave 3.
A scale or chord is a name in SCALES or CHORDS, or a list of semitones above the
root. Steps count from 0, the root; negative steps go below it.
"""

import math

SHARPS = ('C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B')
FLATS = ('C', 'Db', 'D', 'Eb', 'E', 'F', 'Gb', 'G', 'Ab', 'A', 'Bb', 'B')
LETTERS = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}

INTERVALS = ('unison', 'minor 2nd', 'major 2nd', 'minor 3rd', 'major 3rd', 'perfect 4th',
             'tritone', 'perfect 5th', 'minor 6th', 'major 6th', 'minor 7th', 'major 7th',
             'octave')

SCALES = {
    'major': (0, 2, 4, 5, 7, 9, 11),
    'minor': (0, 2, 3, 5, 7, 8, 10),
    'harmonic_minor': (0, 2, 3, 5, 7, 8, 11),
    'melodic_minor': (0, 2, 3, 5, 7, 9, 11),
    'harmonic_major': (0, 2, 4, 5, 7, 8, 11),
    # modes
    'ionian': (0, 2, 4, 5, 7, 9, 11),
    'dorian': (0, 2, 3, 5, 7, 9, 10),
    'phrygian': (0, 1, 3, 5, 7, 8, 10),
    'lydian': (0, 2, 4, 6, 7, 9, 11),
    'mixolydian': (0, 2, 4, 5, 7, 9, 10),
    'aeolian': (0, 2, 3, 5, 7, 8, 10),
    'locrian': (0, 1, 3, 5, 6, 8, 10),
    'lydian_dominant': (0, 2, 4, 6, 7, 9, 10),
    'phrygian_dominant': (0, 1, 4, 5, 7, 8, 10),
    'altered': (0, 1, 3, 4, 6, 8, 10),
    # five and six notes
    'major_pentatonic': (0, 2, 4, 7, 9),
    'minor_pentatonic': (0, 3, 5, 7, 10),
    'blues': (0, 3, 5, 6, 7, 10),
    'hirajoshi': (0, 2, 3, 7, 8),
    'in_sen': (0, 1, 5, 7, 10),
    'iwato': (0, 1, 5, 6, 10),
    # symmetric
    'whole_tone': (0, 2, 4, 6, 8, 10),
    'augmented': (0, 3, 4, 7, 8, 11),
    'whole_half': (0, 2, 3, 5, 6, 8, 9, 11),
    'half_whole': (0, 1, 3, 4, 6, 7, 9, 10),
    'chromatic': (0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11),
    # others
    'bebop_dominant': (0, 2, 4, 5, 7, 9, 10, 11),
    'double_harmonic': (0, 1, 4, 5, 7, 8, 11),
    'hungarian_minor': (0, 2, 3, 6, 7, 8, 11),
}

# Keys are written as after the root in a chord symbol: Cm7, Cmaj7, C.
CHORDS = {
    '': (0, 4, 7),
    'm': (0, 3, 7),
    'dim': (0, 3, 6),
    'aug': (0, 4, 8),
    'sus2': (0, 2, 7),
    'sus4': (0, 5, 7),
    '5': (0, 7),
    '6': (0, 4, 7, 9),
    'm6': (0, 3, 7, 9),
    '7': (0, 4, 7, 10),
    'maj7': (0, 4, 7, 11),
    'm7': (0, 3, 7, 10),
    'mmaj7': (0, 3, 7, 11),
    'dim7': (0, 3, 6, 9),
    'm7b5': (0, 3, 6, 10),
    'aug7': (0, 4, 8, 10),
    '7sus4': (0, 5, 7, 10),
    '7b9': (0, 4, 7, 10, 13),
    '7#9': (0, 4, 7, 10, 15),
    'add9': (0, 4, 7, 14),
    'madd9': (0, 3, 7, 14),
    '9': (0, 4, 7, 10, 14),
    'maj9': (0, 4, 7, 11, 14),
    'm9': (0, 3, 7, 10, 14),
    '11': (0, 4, 7, 10, 14, 17),
    'm11': (0, 3, 7, 10, 14, 17),
    '13': (0, 4, 7, 10, 14, 21),
}

CHORD_ALIASES = {'maj': '', 'major': '', 'min': 'm', 'minor': 'm', 'min7': 'm7',
                 'o': 'dim', 'o7': 'dim7', '+': 'aug', 'sus': 'sus4'}

NUMERALS = ['i', 'ii', 'iii', 'iv', 'v', 'vi', 'vii']


# ----------------------------------------------------------------------------
# Notes

def _split_note(text):
    """'Eb2' -> (3, '2'): the semitone above C, which can be -1 or 12, and the rest"""
    if not text or text[0].upper() not in LETTERS:
        raise ValueError(f"not a note name: {text!r}")
    semitone = LETTERS[text[0].upper()]
    i = 1
    while i < len(text) and text[i] in '#b':
        semitone += 1 if text[i] == '#' else -1
        i += 1
    return semitone, text[i:]


def note(name, octave=3):
    """The pitch of a note name: note('C3') is 60. octave is used if the name has none"""
    semitone, rest = _split_note(name)
    if rest:
        digits = rest[1:] if rest[0] == '-' else rest
        if not digits or any([c not in '0123456789' for c in digits]):
            raise ValueError(f"not a note name: {name!r}")
        octave = int(rest)
    return (octave + 2) * 12 + semitone


def name(pitch, flats=False, octave=True):
    """The name of a pitch: name(61) is 'C#3', name(61, True) is 'Db3'"""
    text = (FLATS if flats else SHARPS)[pitch % 12]
    return text + str(pitch // 12 - 2) if octave else text


def mtof(pitch, a4=440.0):
    """The frequency in Hz of a pitch, which may be a float"""
    return a4 * 2.0 ** ((pitch - 69) / 12)


def ftom(freq, a4=440.0):
    """The pitch of a frequency in Hz, as a float"""
    return 69 + 12 * math.log2(freq / a4)


def interval(low, high):
    """The name of the interval between two pitches; above an octave, within one"""
    n = abs(_root(high) - _root(low))
    return INTERVALS[n if n <= 12 else (n - 1) % 12 + 1]


def _root(root):
    return note(root) if isinstance(root, str) else root


# ----------------------------------------------------------------------------
# Scales

def _scale(scale):
    if not isinstance(scale, str):
        return scale
    if scale not in SCALES:
        raise ValueError(f"unknown scale {scale!r}: see music.SCALES")
    return SCALES[scale]


def scale(root, scale='major', octaves=1):
    """The pitches of a scale, up to and including the root above"""
    root, steps = _root(root), _scale(scale)
    return [step(i, root, steps) for i in range(octaves * len(steps) + 1)]


def step(n, root, scale='major'):
    """The pitch n scale steps from the root: step(7, 'C3') is 72, step(-1, 'C3') is 59"""
    steps = _scale(scale)
    return _root(root) + 12 * (n // len(steps)) + steps[n % len(steps)]


def in_scale(pitch, root, scale='major'):
    """Whether a pitch, in any octave, is in the scale"""
    return (pitch - _root(root)) % 12 in _scale(scale)


def snap(pitch, root, scale='major'):
    """The pitch of the scale nearest to pitch, an int or a float; the lower of two"""
    root, steps = _root(root), _scale(scale)
    below = math.floor(pitch)
    best = None
    for p in range(below - 12, below + 13):
        if (p - root) % 12 in steps and (best is None or abs(p - pitch) < abs(best - pitch)):
            best = p
    return best


def transpose(pitch, n, root, scale='major'):
    """Move a pitch by n steps of the scale. A pitch outside it is snapped first"""
    root, steps = _root(root), _scale(scale)
    offset = snap(pitch, root, steps) - root
    return step(offset // 12 * len(steps) + list(steps).index(offset % 12) + n, root, steps)


def find_scales(pitches, names=None):
    """The (root, scale) pairs that contain all the pitches, such as ('D', 'dorian').
    names: the scales to try; all of SCALES if None"""
    classes = list(set([p % 12 for p in pitches]))
    found = []
    for scale in names or list(SCALES.keys()):
        steps = _scale(scale)
        for root in range(12):
            for c in classes:
                if (c - root) % 12 not in steps:
                    break
            else:
                found.append((SHARPS[root], scale))
    return found


# ----------------------------------------------------------------------------
# Chords

def _chord(kind):
    if not isinstance(kind, str):
        return kind
    kind = CHORD_ALIASES.get(kind, kind)
    if kind not in CHORDS:
        raise ValueError(f"unknown chord {kind!r}: see music.CHORDS")
    return CHORDS[kind]


def chord(root, kind='', inversion=0):
    """The pitches of a chord: chord('C3', 'm7') is [60, 63, 67, 70]"""
    root = _root(root)
    return invert([root + s for s in _chord(kind)], inversion)


def symbol(text, octave=3):
    """The pitches of a chord symbol: 'F#m7', 'Bbmaj7', or 'C/E' with E in the bass"""
    parts = text.split('/')
    semitone, kind = _split_note(parts[0])
    pitches = chord((octave + 2) * 12 + semitone, kind)
    if len(parts) == 1:
        return pitches
    bass = pitches[0] - (pitches[0] - note(parts[1])) % 12
    return [bass] + [p for p in pitches if (p - bass) % 12]


def invert(pitches, n=1):
    """Move the lowest pitch up an octave, n times; if n is negative, the highest down"""
    pitches = sorted(pitches)
    for _ in range(abs(n)):
        if n > 0:
            p = pitches[0]
            while p <= pitches[-1]:
                p += 12
            pitches = pitches[1:] + [p]
        else:
            p = pitches[-1]
            while p >= pitches[0]:
                p -= 12
            pitches = [p] + pitches[:-1]
    return pitches


def stack(n, root, scale='major', size=3):
    """The chord on scale step n, made of every other step: stack(1, 'C3') is D minor"""
    return [step(n + 2 * i, root, scale) for i in range(size)]


def numeral(text, root, scale='major'):
    """The pitches of a roman numeral: 'V7', 'ii', 'viio', 'bVII', 'IVmaj7'.
    Upper case is a major chord and lower case a minor one; the scale places the root"""
    shift = 0
    while text and text[0] in '#b':
        shift += 1 if text[0] == '#' else -1
        text = text[1:]
    i = 0
    while i < len(text) and text[i] in 'ivIV':
        i += 1
    roman, kind = text[:i], text[i:]
    if roman.lower() not in NUMERALS or roman not in (roman.lower(), roman.upper()):
        raise ValueError(f"not a roman numeral: {text!r}")
    if roman == roman.lower() and 'm' + kind in CHORDS:
        kind = 'm' + kind
    return chord(step(NUMERALS.index(roman.lower()), root, scale) + shift, kind)


def progression(numerals, root, scale='major', smooth=False):
    """The chords of 'I vi IV V7' or a list of numerals. smooth: voice each one near the last"""
    if isinstance(numerals, str):
        numerals = numerals.split()
    chords = []
    for text in numerals:
        pitches = numeral(text, root, scale)
        chords.append(lead(chords[-1], pitches) if smooth and chords else pitches)
    return chords


def _movement(a, b):
    """How far the voices of sorted chords a and b move, in semitones"""
    if len(a) == len(b):
        return sum([abs(a[i] - b[i]) for i in range(len(a))])
    return sum([min([abs(p - q) for q in a]) for p in b])


def lead(previous, pitches):
    """The inversion of a chord, in any octave, that moves least from the previous chord"""
    if not pitches:
        return None
    previous = sorted(previous)
    voicings = [invert(pitches, i) for i in range(len(pitches))]
    # Beyond an octave from the previous chord, every voice only moves further.
    low = int((previous[0] - 12 - voicings[-1][-1]) // 12)
    high = int((previous[-1] + 12 - voicings[0][0]) // 12) + 1
    best, best_cost = None, None
    for octave in range(low, high + 1):
        for v in voicings:
            voicing = [p + 12 * octave for p in v]
            cost = _movement(previous, voicing)
            if best is None or cost < best_cost:
                best, best_cost = voicing, cost
    return best


def identify(pitches, flats=False):
    """The symbol of a chord in any inversion, such as 'Am7' or 'C/E'; None if unknown"""
    pitches = list(pitches)
    if not pitches:
        return None
    bass = min(pitches) % 12
    classes = sorted(set([p % 12 for p in pitches]))
    names = FLATS if flats else SHARPS
    for root in [bass] + [c for c in classes if c != bass]:
        shape = sorted([(c - root) % 12 for c in classes])
        for kind in CHORDS:
            if sorted([s % 12 for s in CHORDS[kind]]) == shape:
                text = names[root] + kind
                return text if root == bass else text + '/' + names[bass]
    return None
