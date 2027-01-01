"""
Two inlets: [py_ext scale.py]. The right one sets the factor.
"""

import api


@api.external
class ScaleValue:
    """
    self.inlet tells which inlet a message came in on.
    """

    def __init__(self):
        # Configure inlets and outlets
        self.inlets = 2
        self.outlets = 1

        # Instance variables
        self.value = 0.0
        self.scale_factor = 1.0

    def float(self, f):
        """Left inlet: scale f and output. Right inlet: set the scale factor."""
        if self.inlet == 1:
            self.set_scale(f)
            return
        self.value = f
        scaled = self.value * self.scale_factor
        self._outlets[0].float(scaled)

    def int(self, n):
        """Scale the incoming int value"""
        self.float(float(n))

    def set_scale(self, factor):
        """Set the scaling factor"""
        self.scale_factor = factor

    def bang(self):
        """Output the last scaled value"""
        scaled = self.value * self.scale_factor
        self._outlets[0].float(scaled)
