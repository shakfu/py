# SPDX-License-Identifier: MIT
"""Tests of modules/music.py."""

import random

import music


def raises(fn, *args):
    try:
        fn(*args)
    except ValueError:
        return True
    return False


def close(a, b):
    return abs(a - b) < 1e-6


def test_note():
    assert music.note('C3') == 60 and music.note('A3') == 69
    assert music.note('C-2') == 0 and music.note('G8') == 127
    assert music.note('eb') == 63 and music.note('Eb', 4) == 75
    assert music.note('B#3') == 72 and music.note('Cb3') == 59 and music.note('F##3') == 67
    for bad in ('', 'H3', 'C3x', 'C-', '3'):
        assert raises(music.note, bad), bad


def test_name():
    assert music.name(60) == 'C3' and music.name(61) == 'C#3' and music.name(61, True) == 'Db3'
    assert music.name(0) == 'C-2' and music.name(127) == 'G8' and music.name(70, True, False) == 'Bb'
    for p in range(128):
        assert music.note(music.name(p)) == p and music.note(music.name(p, True)) == p


def test_frequency():
    assert close(music.mtof(69), 440.0) and close(music.mtof(57), 220.0)
    assert close(music.mtof(60), 261.6255653) and close(music.mtof(69, 432.0), 432.0)
    for p in (0, 60, 60.5, 127):
        assert close(music.ftom(music.mtof(p)), p)


def test_interval():
    assert music.interval(60, 67) == 'perfect 5th' and music.interval('E3', 'C3') == 'major 3rd'
    assert music.interval(60, 60) == 'unison' and music.interval(60, 72) == 'octave'
    assert music.interval(60, 74) == 'major 2nd' and music.interval(60, 84) == 'octave'


def test_tables():
    for table in (music.SCALES, music.CHORDS):
        for key in table:
            steps = list(table[key])
            assert steps[0] == 0 and steps == sorted(set(steps)), key
    for key in music.SCALES:
        assert music.SCALES[key][-1] < 12, key
    for key in music.CHORD_ALIASES:
        assert music.CHORD_ALIASES[key] in music.CHORDS, key


def test_modes():
    """Each mode is the major scale from another step"""
    modes = ('ionian', 'dorian', 'phrygian', 'lydian', 'mixolydian', 'aeolian', 'locrian')
    for i in range(7):
        root = music.step(i, 60)
        assert music.scale(root, modes[i]) == [music.step(i + n, 60) for n in range(8)], modes[i]


def test_scale():
    assert music.scale('C3') == [60, 62, 64, 65, 67, 69, 71, 72]
    assert music.scale('A2', 'minor_pentatonic', 2) == [57, 60, 62, 64, 67, 69, 72, 74, 76, 79, 81]
    assert music.scale(60, [0, 6]) == [60, 66, 72]
    assert raises(music.scale, 60, 'nope')


def test_step():
    assert [music.step(n, 60) for n in (-8, -7, -1, 0, 1, 7, 8)] == [47, 48, 59, 60, 62, 72, 74]


def test_snap():
    assert music.snap(61, 'C') == 60 and music.snap(66, 'C') == 65     # the lower of two
    assert music.snap(60.4, 60) == 60 and music.snap(61.2, 60) == 62
    assert music.snap(0, 'D', 'minor') == 0 and music.snap(-1.5, 60) == -1
    assert music.snap(65, 60, [0]) == 60 and music.snap(67, 60, [0]) == 72
    for p in range(128):
        assert music.in_scale(music.snap(p, 'F#', 'blues'), 'F#', 'blues')


def test_transpose():
    assert [music.transpose(p, 2, 'C') for p in (60, 62, 64)] == [64, 65, 67]
    assert music.transpose(60, -1, 'C') == 59 and music.transpose(48, 7, 'C') == 60
    assert music.transpose(61, 1, 'C') == 62
    for p in music.scale('G2', 'dorian', 3):
        assert music.transpose(music.transpose(p, 5, 'G', 'dorian'), -5, 'G', 'dorian') == p


def test_find_scales():
    found = music.find_scales([60, 62, 64, 65, 67, 69, 71])
    assert ('C', 'major') in found and ('D', 'dorian') in found and ('G', 'major') not in found
    assert music.find_scales([0, 4, 7, 6], ['major']) == [('G', 'major')]


def test_chord():
    assert music.chord('C3') == [60, 64, 67] and music.chord(60, 'm7') == [60, 63, 67, 70]
    assert music.chord(60, 'min') == music.chord(60, 'm')
    assert music.chord(60, '', 1) == [64, 67, 72] and music.chord(60, '', -1) == [55, 60, 64]
    assert music.chord(60, '9', 1) == [64, 67, 70, 74, 84]
    assert raises(music.chord, 60, 'nope')


def test_symbol():
    assert music.symbol('F#m7') == [66, 69, 73, 76] and music.symbol('Bb', 2) == [58, 62, 65]
    assert music.symbol('C/E') == [52, 60, 67] and music.symbol('C/B') == [59, 60, 64, 67]
    assert music.symbol('C/C') == [60, 64, 67]
    assert raises(music.symbol, 'Cnope') and raises(music.symbol, '')


def test_invert():
    assert music.invert([60, 64, 67], 3) == [72, 76, 79] and music.invert([67, 60], 0) == [60, 67]
    assert music.invert(music.invert([60, 64, 67]), -1) == [60, 64, 67]
    assert music.invert([60]) == [72] and music.invert([60], -1) == [48]


def test_stack():
    names = [music.identify(music.stack(n, 'C3')) for n in range(7)]
    assert names == ['C', 'Dm', 'Em', 'F', 'G', 'Am', 'Bdim'], str(names)
    assert music.identify(music.stack(4, 'C3', 'major', 4)) == 'G7'


def test_numeral():
    names = [music.identify(music.numeral(n, 'C')) for n in ('I', 'ii7', 'V7', 'viio', 'bVII', 'IVmaj7', 'vii7b5')]
    assert names == ['C', 'Dm7', 'G7', 'Bdim', 'A#', 'Fmaj7', 'Bm7b5'], str(names)
    assert music.numeral('VI', 'A2', 'minor') == [65, 69, 72]
    for bad in ('', 'IIII', 'iV', 'X', '7'):
        assert raises(music.numeral, bad, 60), bad


def test_progression():
    plain = music.progression('I vi IV V7', 'C3')
    assert plain == [[60, 64, 67], [69, 72, 76], [65, 69, 72], [67, 71, 74, 77]]
    assert music.progression(['I', 'V'], 60) == [[60, 64, 67], [67, 71, 74]]
    smooth = music.progression('I vi IV', 'C3', 'major', True)
    assert smooth == [[60, 64, 67], [60, 64, 69], [60, 65, 69]], str(smooth)


def test_lead():
    assert music.lead([60, 64, 67], [67, 71, 74]) == [59, 62, 67]
    assert music.lead([60, 64, 67], [96, 100, 103]) == [60, 64, 67]


def test_lead_least():
    """No octave or inversion moves less, also with other numbers of voices"""
    random.seed(3)
    for _ in range(200):
        a = sorted([random.randint(20, 110) for _ in range(random.randint(1, 5))])
        b = [random.randint(20, 110) for _ in range(random.randint(1, 5))]
        best = None
        for octave in range(-10, 11):
            for i in range(len(b)):
                v = [p + 12 * octave for p in music.invert(b, i)]
                if len(a) == len(v):
                    cost = sum([abs(a[k] - v[k]) for k in range(len(a))])
                else:
                    cost = sum([min([abs(p - q) for q in a]) for p in v])
                if best is None or cost < best[0]:
                    best = (cost, v)
        assert music.lead(a, b) == best[1], str((a, b))
    assert music.lead([60], []) is None and music.lead([0, 4, 7], [600, 604, 607]) == [0, 4, 7]


def test_find_scales_all():
    random.seed(4)
    for _ in range(20):
        pitches = [random.randint(0, 127) for _ in range(random.randint(0, 5))]
        expected = []
        for name in music.SCALES:
            for root in range(12):
                if all([music.in_scale(p, root, name) for p in pitches]):
                    expected.append((music.SHARPS[root], name))
        assert music.find_scales(pitches) == expected, str(pitches)
    assert raises(music.find_scales, [60], ['nope'])


def test_identify():
    assert music.identify([64, 67, 72]) == 'C/E' and music.identify([57, 60, 64, 67]) == 'Am7'
    assert music.identify([58, 62, 65], True) == 'Bb' and music.identify([60, 61, 62]) is None
    assert music.identify([]) is None and music.identify([60, 60, 64, 79]) == 'C'
    for kind in music.CHORDS:
        assert music.identify(music.chord(62, kind)) == 'D' + kind, kind
