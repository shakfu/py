"""api.TimeObject, for test_timeobject.maxpat and test_api_timeobject.maxpat."""

import api


def called():
    api.get_outlet().anything("call", round(api.clock_getftime() - started))


def go(value, quantize=None):
    """Call called() after value; it outputs the ms since now"""
    global started
    started = api.clock_getftime()
    timer.quantize = quantize
    timer.delay(value)


def again():
    """A callback that starts the next delay, on the beat"""
    api.out("beat")
    beat.delay()


started = 0.0
timer = api.TimeObject(called)
beat = api.TimeObject(again, "4n", quantize="4n")


def test_timeobject_init():
    t = api.TimeObject(value="4n")
    assert t.value == "4n"
    assert abs(t.ticks - 480) < 0.01
    assert not t.is_fixed


def test_timeobject_is_fixed():
    t = api.TimeObject()
    for value, ms in ((100, 100), ("500 ms", 500), ("2 hz", 500), ("0:0:2", 2000)):
        t.value = value
        assert abs(t.ms - ms) < 0.01, (value, t.ms)
        assert t.is_fixed, value


def test_timeobject_tempo():
    t = api.TimeObject()
    for value, ticks in (("8n", 240), ("4nd", 720), ("4nt", 320), ("0.1.0", 480), ("100 ticks", 100)):
        t.value = value
        assert abs(t.ticks - ticks) < 0.01, (value, t.ticks)
        assert not t.is_fixed, value
        assert abs(t.ms - ticks * 60000 / 480 / t.itm.tempo) < 0.1, (value, t.ms)


def test_timeobject_ms_property():
    t = api.TimeObject()
    t.ms = 250
    assert abs(t.ms - 250) < 0.01


def test_timeobject_ticks_property():
    t = api.TimeObject()
    t.ticks = 480
    assert abs(t.ticks - 480) < 0.01


def test_timeobject_ms_vs_ticks():
    t = api.TimeObject(value="4n")
    assert abs(t.itm.ticks_to_ms(t.ticks) - t.ms) < 0.1


def test_timeobject_itm():
    assert api.TimeObject().itm.tempo > 0


def test_timeobject_invalid():
    t = api.TimeObject(value="4n")
    try:
        t.value = "4q"
    except ValueError:
        pass
    else:
        raise AssertionError("no ValueError")
    assert t.value == "4n"


def test_timeobject_phase():
    phase, slope, ticks = api.TimeObject(value="1n").phase
    assert 0 <= phase <= 1


def test_timeobject_stop():
    t = api.TimeObject(lambda: api.error("stop: should not be called"), 50)
    t.delay()
    t.stop()


def test_timeobject_stop_without_tick():
    api.TimeObject().stop()


def test_timeobject_tick():
    timer.stop()
    timer.tick()


def test_timeobject_multiple_ticks():
    for _ in range(2):
        timer.tick()
        timer.stop()
