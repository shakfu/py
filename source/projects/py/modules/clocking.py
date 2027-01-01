# SPDX-License-Identifier: MIT
"""
clocking - call a function at each step of a beat, early enough to send on time

    outlet = api.get_outlet()

    def step(n, time):
        metro.send(time, outlet, "bang")

    metro = clocking.Metro(step, bpm=120, division=4)
    metro.start()

step(n, time) runs up to `lookahead` ms before the step's scheduler time, and
api.schedule sends its messages on time. Turn on Options > Overdrive.

Note values are written as in Max: '4n' is a quarter note, '8nd' dotted, '8nt' a triplet.
"""

try:
    import api
except ImportError:
    api = None          # outside Max: beats() and ms() only

POLL = 20.0             # ms between looks at the transport
TOLERANCE = 10.0        # ms the transport can differ from its expected position
TICKS_PER_BEAT = 480


def beats(value):
    """The length of a note value in beats: '8n' is 0.5. A number is returned as it is"""
    if not isinstance(value, str):
        return value
    parts = value.split('n')
    if len(parts) != 2 or parts[1] not in ('', 'd', 't') or parts[0] not in _NOTES:
        raise ValueError(f"not a note value: {value!r}")
    length = 4.0 / int(parts[0])
    if parts[1] == 'd':
        return length * 1.5
    return length * 2 / 3 if parts[1] == 't' else length


_NOTES = ('1', '2', '4', '8', '16', '32', '64', '128')


def ms(value, bpm):
    """The length of a note value, or of a number of beats, in ms: ms('8n', 120) is 250.0"""
    return beats(value) * 60000.0 / bpm


class Metro:
    """
    Calls step(n, time) for steps n = 0, 1, 2...

    bpm, division, swing and lookahead can be set at any time. They apply from the
    next step that is not yet scheduled.

    division    steps per beat, or the note value of a step, such as '16n'
    swing       how late every second step is, from 0 to 0.9 of a step; 0.33 is a triplet feel
    lookahead   ms; longer than other scripts block Max. New input is heard this much later
    transport   an api.ITM to follow: its tempo, position, start and stop. n then counts
                from the start of the transport. If the transport jumps or its tempo
                changes, scheduled messages are dropped and step runs again for them.
    """

    def __init__(self, step, bpm=120.0, division=4, swing=0.0, lookahead=100.0, transport=None):
        if api is None:
            raise RuntimeError("Metro needs api, which exists only in Max")
        self.step = step
        self.bpm = bpm
        self.division = division
        self.swing = swing
        self.lookahead = lookahead
        self.transport = transport
        self.running = False
        self.n = 0              # the next step
        self._next = 0.0        # its time, without swing
        self._anchor = None     # transport: (time, ticks, bpm, step_ms) that _next is based on
        self._parked = None     # ticks at which the transport was last seen stopped
        self._outlets = []      # used by send()
        self._clock = api.Clock(0, self._refill)

    @property
    def step_ms(self):
        """The length of a step in ms"""
        length = beats(self.division) if isinstance(self.division, str) else 1.0 / self.division
        if not (length > 0 and self.bpm > 0):
            raise ValueError("bpm and division must be above 0")
        return max(length * 60000.0 / self.bpm, 1.0)

    def start(self, n=0):
        """Start at step n, now. With a transport, wait for it and take n from it"""
        self.stop()
        self.step_ms            # raises if bpm or division is wrong
        self.running = True
        self.n = n
        self._next = api.clock_getftime()
        self._anchor = None
        self._parked = None
        self._refill()

    def stop(self):
        """Stop, and drop what send() scheduled"""
        self.running = False
        self._clock.unset()
        self._drop()

    def send(self, time, outlet, message, *args):
        """api.schedule(), but stop() drops the message"""
        if not any([o is outlet for o in self._outlets]):
            self._outlets.append(outlet)
        api.schedule(time, outlet, message, *args)

    def _drop(self):
        for outlet in self._outlets:
            if outlet.pointer():
                api.unschedule(outlet)
        self._outlets = []

    def _swing(self, n):
        return self.step_ms * min(max(self.swing, 0.0), 0.9) if n % 2 else 0.0

    def _refill(self):
        """Run the steps due before the lookahead ends"""
        if any([o.pointer() == 0 for o in self._outlets]):
            self.stop()         # the object was deleted, or its script reloaded
            return
        try:
            now = api.clock_getftime()
            if self.transport is not None and not self._follow(now):
                self._clock.fdelay(POLL)
                return
            while self.running and self._next < now + self.lookahead + 0.5:
                n, time, length = self.n, self._next, self.step_ms
                self.n += 1
                self._next += length
                if time + length < now:
                    continue    # Max was blocked for longer than the lookahead: skip it
                self.step(n, time + self._swing(n))
        except Exception:
            self.stop()
            raise
        if self.running:
            delay = max(self._next - self.lookahead - api.clock_getftime(), 0.0)
            self._clock.fdelay(delay if self.transport is None else min(delay, POLL))

    def _follow(self, now):
        """Set n and _next from the transport if it moved. False if it is stopped"""
        if not self.transport.getstate():
            if self._anchor is not None:
                self._anchor = None
                self._drop()
            self._parked = self.transport.getticks()
            return False
        self.bpm = self.transport.tempo
        ticks = self.transport.getticks()
        length = self.step_ms
        ticks_per_ms = self.bpm * TICKS_PER_BEAT / 60000.0
        earliest = now
        if self._anchor is None:
            # It started up to POLL ago: play the steps since then late, not never.
            if self._parked is not None and 0 <= ticks - self._parked <= 2 * POLL * ticks_per_ms:
                earliest -= (ticks - self._parked) / ticks_per_ms
        else:
            time0, ticks0, bpm0, length0 = self._anchor
            expected = ticks0 + (now - time0) * ticks_per_ms
            if (bpm0 == self.bpm and length0 == length
                    and abs(ticks - expected) < TOLERANCE * ticks_per_ms):
                return True
            self._drop()
        self._anchor = (now, ticks, self.bpm, length)
        zero = now - ticks / ticks_per_ms
        self.n = max(int((earliest - zero) // length), 0)
        while zero + self.n * length + self._swing(self.n) < earliest - 0.001:
            self.n += 1
        self._next = zero + self.n * length
        return True
