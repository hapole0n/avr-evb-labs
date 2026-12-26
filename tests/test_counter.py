"""Project 3 on the simulated board: known signals on the input f/L/T."""

from __future__ import annotations

import re

import pytest


def measure(b, key: str, timeout_ms: float = 40_000) -> list[int]:
    b.type(key)
    b.wait_for("Ustawiono", since=len(b.text))
    b.run(150)
    n = len(b.text)
    b.type("S")
    b.wait_for("oczekuje", timeout_ms, n)
    b.run(100)
    return [int(x) for x in re.findall(r"N = (\d+) ", b.text[n:])]


@pytest.mark.parametrize("hertz", [1, 50, 12_345, 1_000_000])
def test_frequency(start, hertz):
    b = start("counter")
    b.generator(hertz)
    readings = measure(b, "F")
    assert len(readings) == 10
    assert all(abs(n - hertz) <= 1 for n in readings)


def test_typing_does_not_move_the_gate(start):
    """1 MHz: one clock step of the serial interrupt more or less in the gate would be seen."""
    b = start("counter")
    b.generator(1e6)
    b.type("F")
    b.run(200)
    n = len(b.text)
    b.type("S")
    while "Srednia" not in b.text[n:]:
        b.type("x" * 50)
    readings = [int(x) for x in re.findall(r"N = (\d+) ", b.text[n:])]
    assert all(abs(r - 1_000_000) <= 1 for r in readings)


@pytest.mark.parametrize("hertz", [40, 1000, 20_000, 60_000, 62_500, 100_000, 250_000, 500_000])
def test_period(start, hertz):
    b = start("counter")
    b.generator(hertz)
    ticks = 16e6 / hertz
    readings = measure(b, "T")
    # simavr notices an edge between two instructions only, that is the scatter of up to four ticks
    assert readings == pytest.approx([ticks] * 10, abs=4)
    assert measure(b, "V") == pytest.approx([ticks / 16] * 10, abs=1.1)


def test_events_every_second(start):
    b = start("counter")
    b.generator(777)
    b.type("L")
    b.run(200)
    b.type("S")
    b.wait_for("Pomiar zakonczony", 15_000)
    counts = [int(x) for x in re.findall(r"liczba zdarzen: (\d+)", b.text)]
    assert len(counts) == 10
    assert all(abs(n - 777 * (i + 1)) <= 1 for i, n in enumerate(counts))


def test_button_s5_makes_events(start):
    b = start("counter")
    b.type("L")
    b.run(200)
    b.type("S")
    b.run(700)
    for _ in range(7):
        b.press("S5", 100)
        b.run(100)
    b.wait_for("Wynik: ", 15_000)
    b.run(40)
    assert "Wynik: 7 zdarzen w czasie 10 s" in b.text


def test_no_signal(start):
    b = start("counter")
    assert measure(b, "T") == []
    assert "Brak sygnalu" in b.text
    assert b.led("LED1") and not b.led("LED2")
    assert b.display() == "----"


def test_store_survives_a_reset_and_old_boards_are_read(start):
    b = start("counter")
    b.type("Z")
    b.wait_for("Zapisu nie dokonano")
    b.type("N")
    b.run(200)
    assert b.display() == "L-60"
    b.type("Z")
    b.wait_for("Zapisano")
    assert b.eeprom(0, 2) == bytes([0xA5, 5])
    n = len(b.text)
    b.reset()
    b.wait_for("Konfiguracja z pamieci nieulotnej: N (L-60)", since=n)
    # the same two bytes as the class version writes
    old = start("counter", "class", eeprom=bytes([0xA5, 7]))
    new = start("counter", "new", eeprom=bytes([0xA5, 7]))
    line = "Konfiguracja z pamieci nieulotnej: U (O-08)"
    for board in (old, new):
        board.wait_for(line)


def test_garbage_in_eeprom_is_ignored(start):
    b = start("counter", eeprom=bytes([0xA5, 200]))
    b.type("S")
    b.wait_for("Nie wybrano konfiguracji")


def test_class_version_misreads_short_periods(start):
    """The reason for the loop in drivers/t1.c: at 300 kHz the class version sees every second edge."""
    b = start("counter", "class")
    b.generator(300_000)
    readings = measure(b, "T")
    assert min(readings) > 1.9 * 16e6 / 300_000
