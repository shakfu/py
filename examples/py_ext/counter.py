"""
A counter: [py_ext counter.py]. [preset] and [pattr] save the count.
"""

import api


@api.external
class Counter:
    def __init__(self):
        self.inlets = 1
        self.outlets = 1
        self.count = 0

    def bang(self):
        """Count, and send the count"""
        self.set(self.count + 1)

    def reset(self):
        self.set(0)

    def set(self, n):
        self.count = n
        self._outlets[0].int(n)
        api.value_changed()     # [pattr] reads getvalue()

    def preset(self):
        """[preset] is storing: recall sends the message `set <count>`"""
        api.preset_store("set", self.count)

    def getvalue(self):
        """What [pattr] stores"""
        return self.count

    def setvalue(self, n):
        """What [pattr] recalls"""
        self.count = int(n)
        self._outlets[0].int(self.count)
