# SPDX-License-Identifier: MIT
"""Tests of modules/sequencer.py."""

import music
import sequencer
from sequencer import Pattern


def pitches(pattern, count):
    return [[note[1] for note in pattern.at(n)] for n in range(count)]


def test_steps():
    p = Pattern([60, None, [67, 70]])
    assert len(p) == 3
    assert pitches(p, 4) == [[60], [], [67, 70], [60]] and pitches(p, 0) == []
    assert p.at(0) == [(0.0, 60, 100, 0.5)] and p.at(300) == p.at(0) and p.at(-1) == p.at(2)
    assert Pattern([]).at(5) == []


def test_parameters_cycle():
    """Each at its own length"""
    p = Pattern([60, 62], velocity=[110, 80, 90], gate=[0.5, 1.0])
    assert [p.at(n)[0][2] for n in range(6)] == [110, 80, 90, 110, 80, 90]
    assert [p.at(n)[0][3] for n in range(4)] == [0.5, 1.0, 0.5, 1.0]
    p.velocity = 64
    p.steps[0] = 72
    assert p.at(0) == [(0.0, 72, 64, 0.5)]


def test_repeat():
    p = Pattern([60], gate=0.8, repeat=4)
    assert [note[0] for note in p.at(0)] == [0.0, 0.25, 0.5, 0.75]
    assert p.at(0)[0][3] == 0.2
    assert len(Pattern([[60, 64]], repeat=[1, 2]).at(1)) == 4 and Pattern([60], repeat=0).at(0) == []


def test_chance():
    assert pitches(Pattern([60], chance=0), 50) == [[]] * 50
    assert pitches(Pattern([60], chance=1), 50) == [[60]] * 50
    played = sum([len(Pattern([60], chance=0.5).at(n)) for n in range(2000)])
    assert 800 < played < 1200, played
    # all of a chord or none of it
    assert set([len(Pattern([[60, 64, 67]], chance=0.5).at(n)) for n in range(200)]) == {0, 3}


def test_new_patterns():
    p = Pattern([60, None, [64, 67]], velocity=[1, 2], gate=0.3, chance=0.9, repeat=2)
    assert p.rotate().steps == [None, [64, 67], 60] and p.rotate(-1).steps == [[64, 67], 60, None]
    assert p.reverse().steps == [[64, 67], None, 60] and p.rotate(3).steps == p.steps
    assert p.transpose(12).steps == [72, None, [76, 79]]
    assert p.map(lambda x: music.transpose(x, 1, 'C')).steps == [62, None, [65, 69]]
    q = p.then(Pattern([1]))
    assert q.steps == [60, None, [64, 67], 1]
    assert (q.velocity, q.gate, q.chance, q.repeat) == ([1, 2], 0.3, 0.9, 2)
    assert p.steps == [60, None, [64, 67]] and Pattern([]).rotate().steps == []


def test_rhythm():
    p = sequencer.rhythm(sequencer.euclid(3, 8), [60, 63], velocity=90)
    assert p.steps == [60, None, None, 63, None, None, 60, None] and p.velocity == 90
    assert sequencer.rhythm([1, 0, 1], 36).steps == [36, None, 36]


class FakeMetro:
    step_ms = 100.0

    def __init__(self):
        self.sent = []

    def send(self, *args):
        self.sent.append(args)


def test_play():
    metro = FakeMetro()
    Pattern([[60, 64]], gate=0.5, repeat=2).play(4, 1000.0, metro, 'out')
    assert metro.sent == [(1000.0, 'out', 'list', 60, 100, 25.0), (1000.0, 'out', 'list', 64, 100, 25.0),
                          (1050.0, 'out', 'list', 60, 100, 25.0), (1050.0, 'out', 'list', 64, 100, 25.0)]


def test_euclid():
    assert sequencer.euclid(3, 8) == [1, 0, 0, 1, 0, 0, 1, 0]
    assert sequencer.euclid(3, 8, 3) == [1, 0, 0, 1, 0, 1, 0, 0]
    assert sequencer.euclid(0, 4) == [0, 0, 0, 0]
    for steps in range(1, 17):
        for hits in range(steps + 1):
            assert sum(sequencer.euclid(hits, steps, 3)) == hits


class Echo(Pattern):
    """Each note again, half a step later"""
    def at(self, n):
        notes = super().at(n)
        return notes + [(o + 0.5, p + 12, v // 2, g) for o, p, v, g in notes]


class Given(Pattern):
    def at(self, n):
        return self.notes


def test_override_at():
    metro = FakeMetro()
    echo = Echo([60, None])
    echo.play(0, 1000.0, metro, 'out')
    echo.play(1, 1100.0, metro, 'out')
    expected = [(1000.0, 'out', 'list', 60, 100, 50.0), (1050.0, 'out', 'list', 72, 50, 50.0)]
    assert metro.sent == expected, str(metro.sent)
    p = Given([])
    p.notes = [[0, 7, 1, 2]]
    p.play(7, 1000.0, metro, 'out')
    assert metro.sent[2:] == [(1000.0, 'out', 'list', 7, 1, 200.0)], str(metro.sent)
    p.notes = [(0, 60)]
    try:
        p.play(0, 0.0, metro, 'out')
        assert False
    except ValueError:
        pass
    p.notes = []
    p.play(0, 0.0, metro, 'out')
    assert len(metro.sent) == 3


class Low(Pattern):
    def map(self, fn):
        return super().map(lambda p: min(fn(p), 64))


def test_override_map():
    assert Low([60, None, [55, 62]]).transpose(5).steps == [64, None, [60, 64]]
