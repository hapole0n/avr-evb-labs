"""Project 2 on the simulated board."""

from __future__ import annotations

import re


def configure(b, repeats="3", channels="0, 1, 3, 1", spacing="2"):
    b.type("B")
    b.wait_for("(3-11): ")
    b.type(repeats + "\r")
    b.wait_for("0, 7): ")
    b.type(channels + "\r")
    b.wait_for("2.25): ")
    b.type(spacing + "\r")


def samples(text: str) -> list[tuple[int, int, int, float, float]]:
    rows = re.findall(r"nr +(\d+) \| seria +(\d+) \| kanal (\d) \| U = ([\d.]+) V \| t = ([\d.]+) s", text)
    return [(int(a), int(b), int(c), float(u), float(t)) for a, b, c, u, t in rows]


def test_dashes_and_capital_letter(start):
    b = start("recorder")
    assert b.display() == "----"
    b.type("b")
    b.run(100)
    assert b.display() == "----"
    b.type("B")
    b.wait_for("[1/3]")
    assert b.display() == "   1"


def test_whole_recording(start):
    b = start("recorder")
    volts = {0: 5000, 1: 2473, 3: 0}
    for channel, mv in volts.items():
        b.analog(channel, mv)
    configure(b)
    b.wait_for("seria  1 | kanal 1")
    b.run(60)
    assert b.display() == "01-2"
    b.type("B\rB\r")  # typing during the recording changes nothing
    b.wait_for("koniec rejestracji (liczba pomiarow: 12)", 40_000)
    b.run(300)
    rows = samples(b.text)  # simavr rounds down to a step of the converter, the program does it again
    assert [r[0] for r in rows] == list(range(1, 13))
    assert [r[2] for r in rows] == [0, 1, 3, 1] * 3
    assert all(abs(u * 1000 - volts[c]) <= 10 for _, _, c, u, _ in rows)  # two steps of 4.9 mV
    assert [t for *_, t in rows] == [i * 2.0 for i in range(12)]  # printing does not shift the samples
    assert b.display() == "----"
    assert b.text.count("odebrano B") == 1


def test_longest_line_and_too_many_characters(start):
    b = start("recorder")
    b.type("B")
    b.wait_for("(3-11): ")
    b.type("1" * 60 + "\r")
    b.wait_for("blad")
    b.run(100)
    assert '"' + "1" * 40 + '"' in b.text
    b.type("5\r")
    b.wait_for("[2/3]")
