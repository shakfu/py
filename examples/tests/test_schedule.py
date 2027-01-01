"""How late is output, with the main thread idle and busy? For test_schedule.maxpat.

Sends 41 bangs, 25 ms apart, by api.schedule or from an api.Clock callback. Max
objects time them with [cpuclock], and report() gets the times. In the busy cases
another Clock blocks the main thread for 40 ms, then releases it for 20 ms.
"""

import api
import time

COUNT, STEP = 41, 25.0
OUT = api.get_outlet()
state = {"name": "", "end": 0.0, "left": 0, "next": 0.0}


def block():
    end = time.perf_counter() + 0.04
    while time.perf_counter() < end:
        pass
    if api.clock_getftime() < state["end"]:
        blocker.delay(20)


def tick():
    OUT.bang()
    state["left"] -= 1
    state["next"] += STEP
    if state["left"]:
        ticker.delay(max(state["next"] - api.clock_getftime(), 0))


blocker = api.Clock(block)
ticker = api.Clock(tick)


def run(how, busy):
    """how: 'schedule' or 'clock'"""
    stop()
    now = api.clock_getftime()
    state.update(name=f"{how}, {'busy' if busy else 'idle'}", end=now + 150 + COUNT * STEP)
    if how == "schedule":
        for i in range(COUNT):
            api.schedule(now + 100 + i * STEP, OUT, "bang")
    else:
        state.update(left=COUNT, next=now + 100)
        ticker.delay(100)
    if busy:
        blocker.delay(50)


def stop():
    """Messages and clocks that wait are dropped"""
    ticker.unset()
    blocker.unset()
    api.unschedule(OUT)
    OUT.symbol("clear")


def report(*times):
    """Called with the times of all bangs"""
    errors = sorted(abs(b - a - STEP) for a, b in zip(times, times[1:]))
    text = f"{state['name']}: interval error {errors[len(errors) // 2]:.2f} ms median, {errors[-1]:.2f} ms max"
    api.post(text)
    OUT.anything("result", [text])
