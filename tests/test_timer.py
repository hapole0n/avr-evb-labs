"""Project 1 on the simulated board."""

from __future__ import annotations

import re


def running_seconds(text: str) -> int:
    m = re.findall(r"(\d+)min (\d+)sek", text)
    return int(m[-1][0]) * 60 + int(m[-1][1])


def test_start_pause_display_and_led(start):
    b = start("timer")
    assert b.display() == "05 o"
    b.press("S1")
    b.run(100)
    assert b.display() == "05 P"
    b.wait_for("0min 1sek")
    b.run(50)
    assert b.led("LED1")
    b.run(250)
    assert not b.led("LED1")
    b.press("S1")
    b.run(50)
    assert b.display() == '05 "'
    shown = len(b.text)
    b.run(2500)
    assert len(b.text) == shown  # a pause is silent


def test_seconds_come_every_16_million_cycles(start):
    b = start("timer")
    b.type("s")
    b.wait_for("0min 6sek")
    sent = b.events("T")
    text = sent["value"].tobytes()
    ends = [int(sent["cycle"][m.start()]) for m in re.finditer(rb"0min \dsek", text)]
    steps = [b - a for a, b in zip(ends[1:], ends[2:], strict=False)]
    assert all(abs(s - 16_000_000) < 16_000 for s in steps)


def test_twenty_pauses_lose_no_time(start):
    """0.4 s of work and 0.1 s of pause, twenty times: 8 s of work."""
    b = start("timer")
    b.type("s")
    for _ in range(20):
        b.run(400 - 1.04)
        b.type("s")
        b.run(100 - 1.04)
        b.type("s")
    b.run(50)
    b.type("s")
    b.wait_for("Pauza, czas", since=len(b.text) - 30)
    b.run(40)
    assert running_seconds(b.text) == 8


def test_class_version_counts_pauses(start):
    """There the 250 ms steps run on during a pause: 0.2 s of work and 0.05 s of pause make a full step."""
    shown = {}
    for which in ("class", "new"):
        b = start("timer", which)
        b.type("s")
        for _ in range(20):
            b.run(200 - 1.04)
            b.type("s")
            b.run(50 - 1.04)
            b.type("s")
        b.run(100)
        shown[which] = running_seconds(b.text)
    assert shown == {"class": 5, "new": 4}


def test_bouncing_contact_is_one_press(start):
    b = start("timer")
    n = len(b.text)
    b.press("S1", ms=120, bounce=6)
    b.run(200)
    assert b.text[n:].count("S1 - ") == 1


def test_end_signals(start):
    """Up to the maximum: three blinks of LED3, one second on and one second off."""
    b = start("timer")
    b.type("ks")
    b.run(1600)
    b.type("k")
    b.wait_for("osiagnieto maksimum")
    first = len(b.events("D"))
    b.wait_for("gotowy do kolejnego pomiaru")
    d = b.events("D")[max(0, first - 1) :]
    changes = [int(c) for c, before, now in zip(d["cycle"][1:], d["value"], d["value"][1:], strict=False)
               if (before ^ now) & 0x80]  # fmt: skip
    if len(changes) % 2:  # the first lighting may stand before the slice
        changes.insert(0, int(d["cycle"][0]))
    assert len(changes) == 6
    assert all(abs(b - a - 16_000_000) < 200_000 for a, b in zip(changes, changes[1:], strict=False))


def test_pasted_commands_are_kept(start):
    """Twenty commands at full speed. The class version prints while they arrive and loses most of them."""
    answered = {}
    for which in ("class", "new"):
        b = start("timer", which)
        n = len(b.text)
        b.type("4321" * 5)
        b.run(2500)
        answered[which] = b.text[n:].count("wybrano")
        assert b.dropped == 20 - answered[which]
    assert answered["new"] == 20
    assert answered["class"] < 10
