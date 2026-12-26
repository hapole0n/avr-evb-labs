"""What the multiplexing looks like on the pins, clock cycle by clock cycle."""

from __future__ import annotations

import numpy as np
import pytest


@pytest.mark.parametrize("app", ["timer", "recorder", "counter"])
def test_one_digit_at_a_time_and_no_ghosts(start, app):
    b = start(app, trace=True)
    n = len(b.events())
    b.run(400)
    ev = b.events()[n:]
    select, order, lit_at, times = 0xFF, [], None, []
    for e in ev:
        if e["kind"] == b"B":
            select = int(e["value"])
            lit = [d for d in range(4) if not select >> (d + 2) & 1]
            assert len(lit) <= 1
            if lit:
                order.append(lit[0])
                lit_at = int(e["cycle"])
            elif lit_at is not None:
                times.append(int(e["cycle"]) - lit_at)
                lit_at = None
        elif e["kind"] == b"C":  # segments change only while every digit is dark
            assert select & 0x3C == 0x3C
    assert len(order) > 390
    assert all((b - a) % 4 == 1 for a, b in zip(order, order[1:], strict=False))
    assert np.ptp(times) < 200  # all digits are lit for the same time, to 12 us
    assert np.mean(times) > 15_900  # of the 16000 cycles of a millisecond


@pytest.mark.parametrize("app", ["timer", "recorder", "counter"])
def test_interrupt_load(start, app):
    """The tick interrupt stays under 200 cycles, 1.25 percent of the processor."""
    b = start(app, trace=True)
    n = len(b.events())
    b.run(300)
    ev = b.events("Ii")
    ev = ev[ev["cycle"] > b.events()[n]["cycle"]]
    begin = ev[(ev["kind"] == b"I") & (ev["value"] == 4)]["cycle"]
    end = ev[(ev["kind"] == b"i") & (ev["value"] == 4)]["cycle"]
    k = min(len(begin), len(end)) - 1
    assert k > 250
    assert (end[-k:] - begin[-k:]).max() < 200
    steps = np.diff(begin.astype(np.int64))
    assert steps.min() > 15_900 and steps.max() < 16_100
