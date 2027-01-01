# SPDX-License-Identifier: MIT
"""
sequencer - patterns of notes

    pattern = sequencer.Pattern([60, None, 63, [67, 70]], velocity=[110, 80])

    def step(n, time):
        pattern.play(n, time, metro, outlet)

    metro = clocking.Metro(step)

play() sends pitch, velocity and duration lists for [makenote], which ends the
notes. Pattern does not use Max: at(n) returns the notes of a step.
"""

import random


def _cycle(value, n):
    return value[n % len(value)] if isinstance(value, (list, tuple)) else value


class Pattern:
    """
    steps       a pitch, a list of pitches (a chord) or None (a rest) for each step
    velocity    0 to 127
    gate        length of a note in steps
    chance      probability that a step plays, 0 to 1
    repeat      times a step plays, spread evenly over it

    velocity, gate, chance and repeat are each a number, or a list that repeats at its
    own length. All can be changed while the pattern plays.
    """

    def __init__(self, steps, velocity=100, gate=0.5, chance=1.0, repeat=1):
        self.steps = list(steps)
        self.velocity = velocity
        self.gate = gate
        self.chance = chance
        self.repeat = repeat

    def __len__(self):
        return len(self.steps)

    def at(self, n):
        """The notes of step n, as (offset, pitch, velocity, gate). offset and gate are in
        steps. n can be any int: the pattern repeats"""
        if not self.steps:
            return []
        pitches = self.steps[n % len(self.steps)]
        if pitches is None:
            return []
        chance = _cycle(self.chance, n)
        if chance < 1 and random.random() >= chance:
            return []
        if not isinstance(pitches, (list, tuple)):
            pitches = [pitches]
        velocity, gate, repeat = _cycle(self.velocity, n), _cycle(self.gate, n), _cycle(self.repeat, n)
        notes = []
        for i in range(repeat):
            for pitch in pitches:
                notes.append((i / repeat, pitch, velocity, gate / repeat))
        return notes

    def play(self, n, time, metro, outlet):
        """Send the notes of step n from a clocking.Metro, for the time its step got"""
        length = metro.step_ms
        for offset, pitch, velocity, gate in self.at(n):
            metro.send(time + offset * length, outlet, "list", pitch, velocity, gate * length)

    # Each returns a new Pattern. Only the steps change.

    def _with(self, steps):
        return Pattern(steps, self.velocity, self.gate, self.chance, self.repeat)

    def rotate(self, n=1):
        """Start n steps later; negative: earlier"""
        n = n % len(self.steps) if self.steps else 0
        return self._with(self.steps[n:] + self.steps[:n])

    def reverse(self):
        return self._with(list(reversed(self.steps)))

    def then(self, other):
        """This pattern followed by the steps of another"""
        return self._with(self.steps + other.steps)

    def map(self, fn):
        """fn applied to each pitch: pattern.map(lambda p: music.transpose(p, 2, 'C'))"""
        steps = []
        for pitches in self.steps:
            if isinstance(pitches, (list, tuple)):
                steps.append([fn(p) for p in pitches])
            else:
                steps.append(None if pitches is None else fn(pitches))
        return self._with(steps)

    def transpose(self, semitones):
        return self.map(lambda p: p + semitones)


def euclid(hits, steps, rotation=0):
    """Spread hits evenly over steps: euclid(3, 8) is [1, 0, 0, 1, 0, 0, 1, 0]"""
    return [1 if (i + rotation) * hits % steps < hits else 0 for i in range(steps)]


def rhythm(hits, pitches, velocity=100, gate=0.5, chance=1.0, repeat=1):
    """A Pattern from a list of 1 and 0. Each hit takes the next of pitches, or the one pitch:
    rhythm(euclid(3, 8), [60, 63])"""
    steps = []
    count = 0
    for hit in hits:
        steps.append(_cycle(pitches, count) if hit else None)
        count += 1 if hit else 0
    return Pattern(steps, velocity, gate, chance, repeat)
