"""
Game of Life as a melody: [py_ext life.py]

Each bang from a [metro] plays one column of a grid: a live cell is a note, the
bottom row the lowest. After the last column the grid moves one generation on.
Sends note and velocity lists. The notes get softer towards the end of the grid.

    fill 0.35           start again with 35% of the cells alive
    scale D dorian      any name in music.SCALES
    clear               all cells dead
"""

import random

import api
import music

WIDTH, HEIGHT = 16, 8


@api.external
class Life:
    def __init__(self):
        self.inlets = 1
        self.outlets = 1
        self.scale('D', 'minor_pentatonic')
        self.fill()

    def scale(self, root, name='major'):
        """Set the notes of the rows; root is a note name or a MIDI number"""
        self.notes = [music.step(row, root, name) for row in range(HEIGHT)]

    def fill(self, density=0.35):
        """Fill the grid at random and start at the first column"""
        self.live = {(x, y) for x in range(WIDTH) for y in range(HEIGHT) if random.random() < density}
        self.column = 0

    def clear(self):
        self.live = set()

    def neighbours(self, x, y):
        return sum((x + dx, y + dy) in self.live
                   for dx in (-1, 0, 1) for dy in (-1, 0, 1) if dx or dy)

    def generation(self):
        """A cell lives on with 2 or 3 live neighbours, and is born with 3"""
        self.live = {(x, y) for x in range(WIDTH) for y in range(HEIGHT)
                     if self.neighbours(x, y) == 3
                     or (self.neighbours(x, y) == 2 and (x, y) in self.live)}

    def bang(self):
        """Play a column"""
        velocity = round(110 - 60 * (self.column / WIDTH) ** 2)
        for row in range(HEIGHT):
            if (self.column, row) in self.live:
                self._outlets[0].list([self.notes[row], velocity])
        self.column += 1
        if self.column == WIDTH:
            self.column = 0
            self.generation()
