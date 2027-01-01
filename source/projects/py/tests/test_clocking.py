# SPDX-License-Identifier: MIT
"""Tests of modules/clocking.py with a fake api: time moves only in run()."""

import clocking


class FakeOutlet:
    def __init__(self):
        self.dead = False

    def pointer(self):
        return 0 if self.dead else 1


class FakeClock:
    def __init__(self, owner, fn):
        self.fn = fn
        self.at = None
        clocking.api.clocks.append(self)

    def fdelay(self, delay):
        assert delay >= 0
        self.at = clocking.api.now + delay

    def unset(self):
        self.at = None


class FakeApi:
    def __init__(self):
        self.now = 1000.0
        self.clocks = []
        self.pending = []       # (time, outlet, args)
        self.sent = []
        self.Clock = FakeClock

    def clock_getftime(self):
        return self.now

    def schedule(self, time, outlet, *args):
        self.pending.append((time, outlet, args))

    def unschedule(self, outlet):
        self.pending = [e for e in self.pending if e[1] is not outlet]

    def run(self, until, on_ms=None):
        """Move time in steps of 1 ms: run clocks and send what is due"""
        while self.now < until:
            self.now += 1.0
            if on_ms is not None:
                on_ms(self.now)
            for c in list(self.clocks):
                if c.at is not None and c.at <= self.now:
                    c.at = None
                    c.fn()
            for e in [e for e in self.pending if e[0] <= self.now]:
                self.sent.append((e[0], e[2]))
            self.pending = [e for e in self.pending if e[0] > self.now]


class FakeTransport:
    """Plays from `ticks` at `tempo`; call tick() for each ms"""
    def __init__(self):
        self.tempo = 120.0
        self.ticks = 0.0
        self.playing = False

    def tick(self, now):
        if self.playing:
            self.ticks += self.tempo * 480 / 60000

    def getstate(self):
        return 1 if self.playing else 0

    def getticks(self):
        return self.ticks


def raises(error, fn, *args):
    try:
        fn(*args)
    except error:
        return True
    return False


def setup(**options):
    """A fake api and a Metro that sends its step numbers to one outlet"""
    clocking.api = FakeApi()
    out = FakeOutlet()
    calls = []
    metros = []

    def step(n, time):
        calls.append((n, time, clocking.api.now))
        metros[0].send(time, out, n)

    metros.append(clocking.Metro(step, **options))
    return clocking.api, metros[0], out, calls


def sent(api):
    return [(round(t, 3), args[0]) for t, args in api.sent]


def test_beats():
    assert clocking.beats('4n') == 1 and clocking.beats('16n') == 0.25 and clocking.beats('1n') == 4
    assert clocking.beats('8nd') == 0.75 and abs(clocking.beats('8nt') - 1 / 3) < 1e-9
    assert clocking.beats(2) == 2 and clocking.ms('8n', 120) == 250.0 and clocking.ms(2, 60) == 2000.0
    for bad in ('', 'n', '4', '3n', '4nx', '4n.', 'nn'):
        assert raises(ValueError, clocking.beats, bad), bad


def test_no_api():
    """Outside Max"""
    clocking.api = None
    assert clocking.ms('8n', 120) == 250.0
    assert raises(RuntimeError, clocking.Metro, print)


def test_steps_on_time():
    api, metro, out, calls = setup()
    assert not metro.running and metro.step_ms == 125.0
    metro.start()
    assert calls[0][:2] == (0, 1000.0) and metro.running
    api.run(1600)
    assert sent(api) == [(1000.0, 0), (1125.0, 1), (1250.0, 2), (1375.0, 3), (1500.0, 4)]
    for n, time, now in calls[1:]:
        assert 98 <= time - now <= 101, str((n, time, now))     # once for each step


def test_division():
    api, metro, out, calls = setup(division='8nt', bpm=100)
    assert abs(metro.step_ms - 200) < 1e-9
    metro.division = 1
    assert metro.step_ms == 600.0


def test_swing():
    api, metro, out, calls = setup(swing=0.2)
    metro.start()
    api.run(1550)
    assert sent(api) == [(1000.0, 0), (1150.0, 1), (1250.0, 2), (1400.0, 3), (1500.0, 4)]


def test_no_lookahead():
    api, metro, out, calls = setup(lookahead=0)
    metro.start()
    api.run(1300)
    assert sent(api) == [(1000.0, 0), (1125.0, 1), (1250.0, 2)]


def test_tempo_change():
    """Steps already scheduled keep their time; the count goes on"""
    api, metro, out, calls = setup()
    metro.start()
    api.run(1030)           # step 1, at 1125, is scheduled
    metro.bpm = 60
    api.run(1700)
    assert sent(api) == [(1000.0, 0), (1125.0, 1), (1250.0, 2), (1500.0, 3)]


def test_stop_and_start():
    api, metro, out, calls = setup()
    metro.start()
    api.run(1030)
    metro.stop()
    assert not metro.running and api.pending == []
    api.run(1500)
    assert sent(api) == [(1000.0, 0)]
    metro.start(8)
    api.run(1650)
    assert sent(api)[1:] == [(1500.0, 8), (1625.0, 9)]


def test_stop_in_step():
    api, metro, out, calls = setup()
    seen = []

    def step(n, time):
        seen.append(n)
        if n == 2:
            metro.stop()
    metro.step = step
    metro.start()
    api.run(2000)
    assert seen == [0, 1, 2] and not metro.running


def test_blocked():
    """After a long block, missed steps are skipped and the rest stay on the beat"""
    api, metro, out, calls = setup()
    metro.start()
    api.run(1010)
    api.now = 2010.0
    api.run(2300)
    late = [e for e in sent(api) if e[0] > 1125]
    assert late == [(2000.0, 8), (2125.0, 9), (2250.0, 10)], str(late)


def test_error_stops():
    api, metro, out, calls = setup()

    def step(n, time):
        raise KeyError('x')
    metro.step = step
    assert raises(KeyError, metro.start) and not metro.running
    metro.bpm = 0
    assert raises(ValueError, metro.start) and not metro.running


class Slow(clocking.Metro):
    stops = 0

    @property
    def step_ms(self):
        return 200.0

    def stop(self):
        self.stops += 1
        super().stop()


def test_override():
    """start() and errors call an overridden stop(), and the steps use step_ms"""
    api, metro, out, calls = setup()
    slow = Slow(None)

    def step(n, time):
        if n == 3:
            raise KeyError('x')
        slow.send(time, out, n)
    slow.step = step
    slow.start()
    assert slow.stops == 1
    assert raises(KeyError, api.run, 1700)
    assert slow.stops == 2 and not slow.running
    assert sent(api) == [(1000.0, 0), (1200.0, 1), (1400.0, 2)], str(sent(api))


def test_outlet_gone():
    """A reloaded script's old Metro stops without an error"""
    api, metro, out, calls = setup()
    metro.start()
    api.run(1200)
    out.dead = True
    count = len(calls)
    api.run(1600)
    assert len(calls) == count and not metro.running


def follow(ticks=0.0, **options):
    transport = FakeTransport()
    transport.ticks = ticks
    api, metro, out, calls = setup(transport=transport, **options)
    metro.start()
    return api, metro, transport


def test_transport_start_and_stop():
    api, metro, transport = follow()
    api.run(1100, transport.tick)
    assert api.sent == [] and metro.running
    transport.playing = True
    api.run(1500, transport.tick)
    assert sent(api) == [(1100.0, 0), (1225.0, 1), (1350.0, 2), (1475.0, 3)], str(sent(api))
    transport.playing = False
    api.run(2000, transport.tick)
    assert len(api.sent) == 4 and api.pending == [] and metro.running
    transport.playing = True            # goes on from where it stopped
    api.run(2250, transport.tick)
    assert [e[1] for e in sent(api)[4:]] == [4, 5], str(sent(api))


def test_transport_resume():
    """A step played just before a pause is not played again"""
    api, metro, transport = follow()
    transport.playing = True
    api.run(1135, transport.tick)
    transport.playing = False
    api.run(1500, transport.tick)
    transport.playing = True
    api.run(1700, transport.tick)
    assert [e[1] for e in sent(api)] == [0, 1, 2], str(sent(api))


def test_transport_position():
    """n counts from the start of the transport, also when Metro starts later"""
    api, metro, transport = follow(480 * 4 + 60.0)
    transport.playing = True
    api.run(1200, transport.tick)
    assert sent(api) == [(1062.5, 17), (1187.5, 18)], str(sent(api))


def test_transport_jump():
    api, metro, transport = follow()
    transport.playing = True
    api.run(1300, transport.tick)
    transport.ticks = 480 * 8.0         # to the start of a bar
    api.run(1500, transport.tick)
    steps = [e[1] for e in sent(api)]
    assert steps[:3] == [0, 1, 2] and steps[-1] == 33 and 3 not in steps, str(steps)
    transport.ticks = 0.0               # a loop
    api.run(1800, transport.tick)
    assert [e[1] for e in sent(api)[-2:]] == [1, 2], str(sent(api))


def test_transport_tempo():
    """No step is lost or played twice, and the new ones are on the transport's beat"""
    api, metro, transport = follow()
    transport.playing = True
    api.run(1300, transport.tick)
    transport.tempo = 60.0
    api.run(2500, transport.tick)
    got = sent(api)
    assert [e[1] for e in got] == list(range(len(got))), str(got)
    assert metro.bpm == 60.0
    for i in range(4, len(got)):
        assert abs(got[i][0] - got[i - 1][0] - 250.0) < 1, str(got)
