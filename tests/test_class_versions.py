"""The hex files from class: do the sources still give them, and does the new firmware answer in the same words?"""

from __future__ import annotations

import re
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
HEX = sorted(p for p in (ROOT / "coursework").glob("*/*.hex") if p.with_suffix(".c").exists())
FLAGS = ["-mmcu=atmega32", "-Os", "-std=gnu99", "-funsigned-char", "-funsigned-bitfields", "-fpack-struct"]
FLAGS += ["-fshort-enums", "-w"]


@pytest.mark.parametrize("path", HEX, ids=lambda p: f"{p.parent.name}/{p.name}")
def test_source_gives_the_same_hex(path, tmp_path):
    version = subprocess.run(["avr-gcc", "-dumpversion"], capture_output=True, text=True, check=True).stdout.strip()
    if version != "7.3.0":
        pytest.skip(f"avr-gcc {version}, the files were made with 7.3.0")
    elf, out = tmp_path / "x.elf", tmp_path / "x.hex"
    subprocess.run(["avr-gcc", *FLAGS, str(path.with_suffix(".c")), "-o", str(elf)], check=True)
    subprocess.run(["avr-objcopy", "-O", "ihex", "-R", ".eeprom", str(elf), str(out)], check=True)
    assert out.read_text().split() == path.read_text().split()


def key(text):
    return lambda b: b.type(text)


def push(name, ms=80):
    return lambda b: b.press(name, ms)


def wait(ms):
    def step(b):
        b.run(ms)
        return b.display()  # looked at only after a wait: the class version changes it later than the new one

    return step


def until(text):
    return lambda b: b.wait_for(text, 40_000, len(b.text))


SCRIPTS = {
    "timer": [
        key("2"), wait(150), key("4"), wait(150), key("x"), wait(50), push("S3", 1200), wait(150), key("1"), wait(200),
        push("S5", 100), wait(100), push("S5", 1300), wait(100), push("S1"), wait(3300), key("3"), wait(100),
        push("S1"), wait(900), push("S1"), wait(2150), push("S3", 60), until("gotowy"), wait(300), key("k"), wait(150),
        key("s"), wait(2100), key("k"), until("gotowy"), wait(300), key("s"), wait(1600), key("e"), until("gotowy"),
        wait(200),
    ],
    "recorder": [
        key("b"), wait(120), key("q\r"), wait(120), key("B"), wait(250), key("2\r"), wait(200), key("abc\r"), wait(200),
        key("12\b\r"), wait(200), key("3"), wait(3300), key("2,3\r"), wait(250), key("1, 3\r"), wait(200), key("1.9\r"),
        wait(250), key("2.1\r"), wait(250), key("2.25\r"), until("koniec rejestracji"), wait(400),
    ],
    "counter": [
        key("f"), wait(1100), key("S"), wait(200), push("S4"), wait(150), push("S3"), wait(150), push("S3"), wait(150),
        key("U"), wait(150), push("S1"), until("oczekuje"), wait(200), key("Z"), wait(200), push("S2"), wait(200),
        key("L"), wait(150), push("S4"), wait(150), key("L"), wait(150), key("S"), until("oczekuje"), wait(200),
        push("S2"), wait(200),
    ],
}  # fmt: skip


def split_periods(lines):
    """Takes the measured periods out of the lines, because they differ by a tick from run to run."""
    kept, periods = [], []
    for line in lines:
        if m := re.search(r"N = (\d+) okresow", line):
            periods.append(int(m[1]))
            line = line[: m.start()]
        elif line.startswith("Sredni okres"):
            line = "Sredni okres"
        kept.append(line)
    return kept, periods


@pytest.mark.parametrize("app", SCRIPTS)
def test_same_words_and_display(start, app):
    """One script of button presses and typed text runs on both programs. Terminal and display must agree."""
    seen = []
    for which in ("class", "new"):
        board = start(app, which)
        board.analog(0, 5000)
        board.analog(1, 2473)
        board.generator(500.0 if app == "counter" else 0)
        begin, displays = len(board.text), []
        for step in SCRIPTS[app]:
            displays.append(step(board))
        lines, periods = split_periods(board.text[begin:].splitlines())
        seen.append(
            (lines, [d for d in displays if isinstance(d, str)], [board.led(n) for n in ("LED1", "LED2", "LED3")])
        )
        # simavr notices an edge only between two instructions, so periods scatter by a few clock ticks
        assert periods == pytest.approx([16_000] * len(periods), abs=3)
        assert len(periods) == (10 if app == "counter" else 0)
    assert seen[0][0] == seen[1][0]
    assert seen[0][1] == seen[1][1]
    assert seen[0][2] == seen[1][2]
    assert len(seen[0][0]) > 20
