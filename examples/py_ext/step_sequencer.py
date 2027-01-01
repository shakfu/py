"""
Step sequencer: [py_ext step_sequencer.py]

1 starts and 0 stops. tempo <bpm> sets the speed, swing <0-0.9> delays every second
step, and follow 1 plays with Max's transport. Outputs pitch, velocity and duration
lists, for [makenote] and [noteout].

The module clocking works out the notes 100 ms early, and they are sent on
time. Turn on Options > Overdrive, so that a busy main thread cannot delay them.
"""

import api
import clocking
from sequencer import Pattern


@api.external
class Sequencer:
    def __init__(self):
        self.inlets = 1
        self.outlets = 1
        self.pattern = Pattern([60, 63, 67, 70, 72, 70, 67, 63], velocity=[110, 80, 80, 80], gate=0.8)
        self.metro = clocking.Metro(self.step, bpm=120, division=4)

    def step(self, n, time):
        self.pattern.play(n, time, self.metro, self._outlets[0])

    def int(self, on):
        """1 starts, 0 stops"""
        if on:
            self.metro.start()
        else:
            self.metro.stop()

    def tempo(self, bpm):
        """Four steps per beat; applies after the notes already scheduled"""
        self.metro.bpm = max(bpm, 1)

    def swing(self, amount):
        self.metro.swing = amount

    def follow(self, on):
        """1: play with the transport, once started"""
        self.metro.transport = api.ITM() if on else None
        if self.metro.running:
            self.metro.start()
