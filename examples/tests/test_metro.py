"""A step sequencer with clocking, sequencer and music, for test_metro.maxpat.

Ported from pktpy's sequencer.py example. Numbers set the tempo: @fn tempo.
"""

import api
import clocking
import music
import sequencer

if "metro" in globals():
    metro.stop()        # of the script loaded before

OUT = api.get_outlet()


def arpeggio(chord):
    """A chord symbol, such as 'Cm7', up and down with a rest"""
    notes = music.symbol(chord)
    return sequencer.Pattern(notes + [notes[0] + 12] + notes[:0:-1], velocity=[110, 80, 80, 80], gate=0.8)


def euclid(hits, steps, scale="minor_pentatonic"):
    """hits spread over steps, on the notes of a scale"""
    return sequencer.rhythm(sequencer.euclid(hits, steps), music.scale("C3", scale), velocity=[110, 80])


def step(n, time):
    pattern.play(n, time, metro, OUT)


def tempo(bpm):
    """Applies after the notes already scheduled"""
    metro.bpm = max(bpm, 20)


def follow(on):
    """1: play with Max's transport, once started"""
    metro.transport = api.ITM() if on else None
    if metro.running:
        metro.start()


pattern = arpeggio("Cm7")
metro = clocking.Metro(step, bpm=120, division=4)
