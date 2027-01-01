"""
Arpeggiator: [py_ext arpeggiator.py]

Hold notes by sending pitch and velocity lists, e.g. from [notein] through
[pack 0 0]. Each bang plays the next held note, from low to high, as a pitch and
velocity list for [makenote]. Send the bangs from a [metro]; [metro 16n] follows
Max's transport.

A new note is heard at the next bang. The script runs on the main thread, so a busy
main thread delays it. step_sequencer.py looks ahead instead, which keeps the time but
would delay a new note.
"""

import api


@api.external
class Arpeggiator:
    def __init__(self):
        self.inlets = 1
        self.outlets = 1
        self.held = {}          # pitch: velocity
        self.position = 0
        self.octave_count = 1

    def list(self, pitch, velocity):
        """Hold a note, or release it if velocity is 0"""
        if velocity > 0:
            if not self.held:
                self.position = 0
            self.held[pitch] = velocity
        elif pitch in self.held:
            del self.held[pitch]

    def octaves(self, count):
        """Repeat the held notes over this many octaves"""
        self.octave_count = max(count, 1)

    def clear(self):
        """Release all notes"""
        self.held.clear()

    def bang(self):
        """Play the next note"""
        if not self.held:
            return
        pitches = sorted(self.held.keys())
        step = self.position % (len(pitches) * self.octave_count)
        pitch = pitches[step % len(pitches)]
        octave = step // len(pitches)
        self._outlets[0].list([pitch + 12 * octave, self.held[pitch]])
        self.position = step + 1
