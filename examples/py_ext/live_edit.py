"""
A script to change while it plays: [py_ext live_edit.py @autowatch 1]. Save
it in any editor, and the next bang plays the new version.
"""

import api

NOTES = [60, 63, 67, 70, 72]
VELOCITY = 100


@api.external
class LiveEdit:
    def __init__(self):
        self.position = 0

    def bang(self):
        """Play the next note"""
        pitch = NOTES[self.position % len(NOTES)]
        self._outlets[0].list([pitch, VELOCITY])
        self.position += 1
