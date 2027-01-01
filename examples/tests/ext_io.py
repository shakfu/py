"""
For test_py_ext.maxpat: each load has other numbers of inlets and outlets.
"""

import api

LOADS = globals().get("LOADS", 0) + 1   # a reload keeps the namespace


@api.external
class InletsOutlets:
    def __init__(self):
        self.inlets = self.outlets = (2, 4, 1)[LOADS % 3 - 1]

    def bang(self):
        """Each outlet sends its number, from right to left"""
        for i in reversed(range(len(self._outlets))):
            self._outlets[i].int(i)

    def int(self, n):
        self._outlets[0].anything("inlet", self.inlet, n)
