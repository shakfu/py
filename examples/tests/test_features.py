"""One-click checks of the new py features, for test_features.maxpat.

run() works through the test_ functions from a Clock, so each runs on the main
thread. A test that waits is a generator: `yield ms`. The outlet goes to [route],
which passes a message on to the object under test; [py @name feat_rx] records
what comes back. Each object's namespace is the module with its name.
"""

import api
import sys
import time

OUT = api.get_outlet()
STATE = {}


def rx():
    """What feat_rx got, as (value, scheduler time)"""
    return sys.modules["feat_rx"].GOT


def values():
    return [value for value, _ in rx()]


def raises(error, fn, *args):
    try:
        fn(*args)
    except error:
        return True
    return False


def test_fn_numbers():
    OUT.anything("fn", [5])
    OUT.anything("fn", [0.5])
    OUT.anything("fn", [1, 2, 3.5])
    assert values() == [5, 0.5, 6.5], values()


def test_fn_code():
    """A list with a symbol in it is still code"""
    OUT.anything("fn", [2, "+", 3])
    assert values() == [5], values()


def test_fn_redefined():
    OUT.anything("fn", ["exec", "def total(*n): return max(n)"])
    OUT.anything("fn", [1, 7, 3])
    OUT.anything("fn", ["exec", "def total(*n): return sum(n)"])
    OUT.anything("fn", [1, 7, 3])
    assert values() == [7, 11], values()


def test_limit():
    """feat_limit has @max_execution_time 200"""
    start = time.monotonic()
    OUT.anything("limit", ["exec", "while True: pass"])
    took = time.monotonic() - start
    assert 0.15 < took < 1.0, took
    OUT.anything("limit", ["exec", "after = 1"])
    assert sys.modules["feat_limit"].after == 1


def test_schedule():
    now = api.clock_getftime() + 50
    for i in (3, 1, 2, 0):
        api.schedule(now + i * 20, OUT, "rx", i)
    assert values() == []
    yield 250
    assert values() == [0, 1, 2, 3], values()
    late = [t - (now + i * 20) for i, t in rx()]
    assert max(late) < 15 and min(late) > -1, late


def test_unschedule():
    for i in range(3):
        api.schedule(api.clock_getftime() + 50, OUT, "rx", i)
    assert api.unschedule(OUT) == 3
    yield 100
    assert values() == []


def test_schedule_arguments():
    assert raises(ValueError, api.schedule, float("nan"), OUT, "bang")
    assert raises(TypeError, api.schedule, 0, None, "bang")


def test_clock():
    calls = []
    clock = api.Clock(lambda: calls.append(api.SysThread.ismainthread()))
    clock.delay(20)
    yield 100
    assert calls == [True], calls
    clock.delay(20)
    clock.unset()
    yield 100
    assert calls == [True], calls
    assert raises(TypeError, api.Clock)


def test_metro():
    import clocking
    import sequencer
    pattern = sequencer.Pattern([60, None, 63])
    times = []

    def step(n, at):
        times.append(at)
        for _, pitch, _, _ in pattern.at(n):
            metro.send(at, OUT, "rx", pitch)

    metro = clocking.Metro(step, bpm=240, division=4)     # 62.5 ms a step
    metro.start()
    yield 300
    metro.stop()
    assert values()[:3] == [60, 63, 60], values()
    assert all(abs(b - a - 62.5) < 0.01 for a, b in zip(times, times[1:])), times


def test_music():
    import music
    assert music.chord("C3", "m7") == [60, 63, 67, 70]


def test_preset():
    """feat_state stores x in [preset] and sends it here on recall"""
    state = sys.modules["feat_state"]
    for slot, x in ((1, 11), (2, 22)):
        state.x = x
        OUT.anything("preset", ["store", slot])
    state.x = 0
    OUT.anything("preset", [1])
    assert state.x == 11, state.x
    OUT.anything("preset", [2])
    assert state.x == 22, state.x
    assert raises(RuntimeError, api.preset_store, "bang")


def step():
    """Run one test, or the rest of one that waited"""
    delay = 1
    try:
        if STATE["waiting"] is None:
            if not STATE["names"]:
                text = f"{STATE['passed']} passed, {len(STATE['failed'])} failed"
                api.post("py features: " + text)
                OUT.anything("result", [text + "".join(" " + n for n in STATE["failed"])])
                return
            STATE["name"] = STATE["names"].pop(0)
            rx().clear()
            STATE["waiting"] = globals()[STATE["name"]]() or iter(())
        delay = next(STATE["waiting"])
    except StopIteration:
        STATE["passed"] += 1
        STATE["waiting"] = None
    except Exception as e:
        STATE["failed"].append(STATE["name"])
        STATE["waiting"] = None
        api.error(f"FAIL {STATE['name']}: {type(e).__name__}: {e}")
    CLOCK.delay(delay)


def run():
    STATE.update(names=[k for k in globals() if k.startswith("test_")],
                 waiting=None, passed=0, failed=[])
    OUT.anything("result", ["running"])
    CLOCK.delay(1)


CLOCK = api.Clock(step)
