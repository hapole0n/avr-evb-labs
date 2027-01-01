"""The logic of firmware/logic compiled for the PC and compared with short models in Python."""

from __future__ import annotations

import ctypes
import random
import re
import subprocess
from decimal import Decimal
from pathlib import Path

import pytest
from evbsim.segments import GLYPHS, pattern, read_glyph

ROOT = Path(__file__).resolve().parents[1]
NONE, PRESSED, SHORT, LONG = range(4)


@pytest.fixture(scope="module")
def api(tmp_path_factory) -> ctypes.CDLL:
    out = tmp_path_factory.mktemp("logic") / "logic.so"
    sources = [str(ROOT / "tests" / "logic_api.c"), *map(str, sorted((ROOT / "firmware" / "logic").glob("*.c")))]
    flags = ["-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror", "-fPIC", "-shared"]
    subprocess.run(["cc", *flags, *sources, "-o", str(out)], check=True)
    lib = ctypes.CDLL(str(out))
    lib.api_join.restype = ctypes.c_uint32
    lib.api_find.argtypes = [ctypes.c_char]
    return lib


@pytest.mark.parametrize(
    ("text", "value"),
    [("3", 3), (" 11 ", 11), ("0", 0), ("0007", 7), ("9999", 9999), ("12345", 10000), ("", -1), ("  ", -1),
     ("abc", -1), ("3.5", -1), ("1 1", -1), ("-3", -1), ("3x", -1)],
)  # fmt: skip
def test_number(api, text, value):
    assert api.api_number(text.encode()) == value


def model_ms(text: str) -> int:
    m = re.fullmatch(r" *(\d*)(?:[.,](\d*))? *s? *", text)
    if not m or not (m[1] or m[2]):
        return -1
    if (m[2] or "")[3:].strip("0"):
        return -1
    return int(Decimal((m[1] or "0")[:3] + "." + (m[2] or "0")) * 1000)


def test_time_against_model(api):
    rng = random.Random(2026)
    texts = ["2", "2.25", "2,5", " 3.500 s", ".5", "4.0000", "2.0001", "2.", ".", "s", "2.2.2", "2 5", "1234"]
    texts += ["".join(rng.choice("0123456789., s-") for _ in range(rng.randrange(1, 8))) for _ in range(20_000)]
    good = 0
    for text in texts:
        assert api.api_ms(text.encode()) == model_ms(text), text
        good += model_ms(text) >= 0
    assert good > 1000


@pytest.mark.parametrize(
    ("text", "result"),
    [("1, 3, 1, 3, 0, 7", [1, 3, 1, 3, 0, 7]), ("0", [0]), ("7 7 7", [7, 7, 7]), ("1,,3", [1, 3]),
     ("0 1 3 7 0 1 3 7 0", [0, 1, 3, 7, 0, 1, 3, 7, 0]), ("1;3", -1), ("x", -1), ("13", -2), ("2", -2), ("1, 8", -2),
     ("", -3), (" , ", -3), ("0 0 0 0 0 0 0 0 0 0", -4)],
)  # fmt: skip
def test_channels(api, text, result):
    out = (ctypes.c_uint8 * 9)()
    n = api.api_channels(text.encode(), out)
    assert (n if n < 0 else list(out[:n])) == result


def test_millivolts_for_every_result(api):
    assert all(api.api_mv(raw) == raw * 5000 // 1024 for raw in range(1024))


def test_glyphs(api):
    for d in range(10):
        assert api.api_glyph(d) == pattern(GLYPHS[str(d)])
        assert read_glyph(api.api_glyph(d)) == str(d)
    assert api.api_glyph(10) == 0xFF


def test_join_count_around_an_overflow(api):
    """The counter runs over 65535 while the program is 0 to 30000 counts late with noticing it."""
    for true in [*range(65_000, 66_200), *range(130_900, 131_300)]:
        for noticed_after in (0, 1, 100, 30_000):
            overflows = max(0, true - noticed_after) >> 16
            flag = (true >> 16) != overflows
            assert api.api_join(overflows, true & 0xFFFF, flag) == true
    # the flag was set after the low part had been read: the overflow must not be added
    assert api.api_join(4, 0xFFFF, 1) == 4 * 65536 + 0xFFFF


def test_setups(api):
    assert [api.api_find(k.encode()) for k in "FGHLMNTUV"] == list(range(9))
    assert all(api.api_find(k.encode()) == -1 for k in "fSZ x")
    assert [api.api_value(r) for r in range(9)] == [1, 2, 5, 10, 30, 60, 16, 8, 1]
    assert [api.api_next(r, 1) for r in (-1, 0, 2, 3, 5, 6, 8)] == [3, 3, 3, 6, 6, 0, 0]
    assert [api.api_next(r, 0) for r in range(9)] == [1, 2, 0, 4, 5, 3, 7, 8, 6]


def button_events(api, levels) -> list[int]:
    api.api_button_reset()
    return [e for e in map(api.api_button, levels) if e]


def test_button_short_long_and_bounce(api):
    noisy = [1, 0, 1, 1, 0, 1, 0, 0]
    assert button_events(api, noisy + [1] * 200 + noisy + [0] * 100) == [PRESSED, SHORT]
    assert button_events(api, noisy + [1] * 1500 + noisy + [0] * 100) == [PRESSED, LONG]
    assert button_events(api, ([1] * 19 + [0]) * 50) == []  # never stable for 20 ms
    assert button_events(api, [1] * 999 + [0] * 50) == [PRESSED, SHORT]
    assert button_events(api, [1] * 1000 + [0] * 50) == [PRESSED, LONG]
    assert button_events(api, [1] * 70_000 + [0] * 50) == [PRESSED, LONG]  # the 16 bit length does not wrap


@pytest.mark.parametrize(("interval", "minutes"), [(0, 5), (1, 10), (2, 35), (3, 42)])
@pytest.mark.parametrize("down", [0, 1])
def test_stopwatch_whole_interval(api, interval, minutes, down):
    api.api_watch_reset(down, interval)
    api.api_watch_toggle()
    total = minutes * 60_000
    assert api.api_watch_run(total - 1) == (1 if down else minutes * 240 - 1)
    assert api.api_watch_state() == 1
    assert not api.api_watch_choose(1)  # not while running
    assert api.api_watch_run(1) == (0 if down else minutes * 240)
    assert api.api_watch_state() == 0
    assert api.api_watch_choose(1)


def test_stopwatch_pauses_lose_nothing(api):
    rng = random.Random(7)
    api.api_watch_reset(0, 3)
    api.api_watch_toggle()
    running = 0
    for _ in range(500):
        part = rng.randrange(1, 900)
        running += part
        assert api.api_watch_run(part) == running // 250
        api.api_watch_toggle()
        assert api.api_watch_run(rng.randrange(1, 900)) == running // 250
        api.api_watch_toggle()


def test_ring_is_a_queue(api):
    rng, model = random.Random(1), []
    for _ in range(20_000):
        if rng.random() < 0.55:
            byte = rng.randrange(256)
            assert api.api_ring_put(byte) == (len(model) < 63)
            if len(model) < 63:
                model.append(byte)
        else:
            assert api.api_ring_get() == (model.pop(0) if model else -1)
