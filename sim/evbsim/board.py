"""Board: load a hex file, press buttons, type into the terminal, feed a signal, read the display.

board = Board("firmware/build/counter.hex")
board.generator(1000.0)          # 1 kHz on the f/L/T input
board.type("F")                  # frequency, gate of 1 s
board.type("S")
board.wait_for("Pomiar zakonczony")
print(board.text, board.display())
"""

from __future__ import annotations

import ctypes
import os
import subprocess
from pathlib import Path

import numpy as np

from .segments import read_glyph

F_CPU = 16_000_000
CYCLES_PER_MS = F_CPU // 1000
CHAR_CYCLES = F_CPU // 960  # one character at 9600 bit/s, 10 bits
SOURCE = Path(__file__).resolve().parents[1] / "evb.c"
LIBRARY = Path(os.environ.get("EVBSIM_BUILD", SOURCE.parent / "build")) / "libevb.so"
EVENT = np.dtype([("cycle", "<u8"), ("kind", "S1"), ("value", "u1")], align=True)
BUTTONS = {"S1": 2, "S2": 3, "S3": 4, "S4": 5, "S5": 6}  # pins of port D, pressed = 0
LEDS = {"LED1": ("B", 6), "LED2": ("B", 7), "LED3": ("D", 7)}  # lit = 0


def build_library() -> Path:
    """Compiles sim/evb.c against libsimavr when the library is missing or older than its source."""
    if not LIBRARY.exists() or LIBRARY.stat().st_mtime < SOURCE.stat().st_mtime:
        LIBRARY.parent.mkdir(parents=True, exist_ok=True)
        fresh = LIBRARY.with_suffix(f".{os.getpid()}")
        cc = os.environ.get("CC", "cc")
        subprocess.run([cc, "-O2", "-fPIC", "-shared", str(SOURCE), "-o", str(fresh), "-lsimavr"], check=True)
        fresh.replace(LIBRARY)
    return LIBRARY


def _load() -> ctypes.CDLL:
    lib = ctypes.CDLL(str(build_library()))
    p, u64, i, d = ctypes.c_void_p, ctypes.c_uint64, ctypes.c_int, ctypes.c_double
    signatures = {
        "evb_new": (p, [ctypes.c_char_p]),
        "evb_free": (None, [p]),
        "evb_cycle": (u64, [p]),
        "evb_trace": (None, [p, i]),
        "evb_run": (i, [p, u64]),
        "evb_button": (None, [p, i, i]),
        "evb_receive": (i, [p, ctypes.c_uint8]),
        "evb_dropped": (ctypes.c_uint32, [p]),
        "evb_adc": (None, [p, i, i]),
        "evb_generator": (None, [p, d]),
        "evb_eeprom": (None, [p, i, i, p, i]),
        "evb_ram": (i, [p, i]),
        "evb_reset": (None, [p]),
        "evb_count": (ctypes.c_size_t, [p]),
        "evb_events": (p, [p]),
    }
    for name, (result, arguments) in signatures.items():
        function = getattr(lib, name)
        function.restype, function.argtypes = result, arguments
    return lib


class Board:
    """One simulated board with one program in its flash."""

    _lib: ctypes.CDLL | None = None

    def __init__(self, hex_path: str | Path, trace_interrupts: bool = False):
        if Board._lib is None:
            Board._lib = _load()
        self.lib = Board._lib
        self._b = self.lib.evb_new(str(hex_path).encode())
        if not self._b:
            raise FileNotFoundError(f"no usable hex file: {hex_path}")
        self.lib.evb_trace(self._b, 3 if trace_interrupts else 1)

    def close(self) -> None:
        if self._b:
            self.lib.evb_free(self._b)
            self._b = None

    def __enter__(self) -> Board:
        return self

    def __exit__(self, *_: object) -> None:
        self.close()

    # time -----------------------------------------------------------------
    @property
    def cycle(self) -> int:
        return self.lib.evb_cycle(self._b)

    @property
    def ms(self) -> float:
        return self.cycle / CYCLES_PER_MS

    def run_cycles(self, cycles: int) -> None:
        if not self.lib.evb_run(self._b, self.cycle + int(cycles)):
            raise RuntimeError("the program stopped or crashed")

    def run(self, ms: float) -> None:
        self.run_cycles(round(ms * CYCLES_PER_MS))

    def wait_for(self, text: str, timeout_ms: float = 30_000, since: int = 0) -> int:
        """Runs until the terminal shows the text (after position `since`) and returns the position behind it."""
        end = self.cycle + int(timeout_ms * CYCLES_PER_MS)
        while (at := self.text.find(text, since)) < 0:
            if self.cycle >= end:
                raise TimeoutError(f"{text!r} did not come, last lines: {self.text[-300:]!r}")
            self.run(5)
        return at + len(text)

    # inputs ---------------------------------------------------------------
    def button(self, name: str, pressed: bool) -> None:
        self.lib.evb_button(self._b, BUTTONS[name], 0 if pressed else 1)

    def press(self, name: str, ms: float = 80, bounce: int = 0) -> None:
        """Presses a button for `ms`. With bounce=n the contact opens and closes n times first, 1 ms each."""
        for _ in range(bounce):
            self.button(name, True)
            self.run(1)
            self.button(name, False)
            self.run(1)
        self.button(name, True)
        self.run(ms)
        for _ in range(bounce):
            self.button(name, False)
            self.run(1)
            self.button(name, True)
            self.run(1)
        self.button(name, False)
        self.run(40)

    def type(self, text: str) -> None:
        """Sends text at 9600 bit/s without a pause between the characters."""
        for byte in text.encode("ascii"):
            self.run_cycles(CHAR_CYCLES)
            self.lib.evb_receive(self._b, byte)

    def analog(self, channel: int, millivolts: int) -> None:
        self.lib.evb_adc(self._b, channel, millivolts)

    def generator(self, hertz: float) -> None:
        self.lib.evb_generator(self._b, F_CPU / hertz if hertz else 0.0)

    def eeprom(self, address: int = 0, size: int = 8) -> bytes:
        data = ctypes.create_string_buffer(size)
        self.lib.evb_eeprom(self._b, 0, address, data, size)
        return data.raw

    def set_eeprom(self, address: int, data: bytes) -> None:
        self.lib.evb_eeprom(self._b, 1, address, ctypes.create_string_buffer(data, len(data)), len(data))

    def ram(self, address: int) -> int:
        """One byte of the data memory, the address as avr-nm prints it (without 0x800000)."""
        return self.lib.evb_ram(self._b, address)

    def reset(self) -> None:
        self.lib.evb_reset(self._b)

    # outputs --------------------------------------------------------------
    @property
    def dropped(self) -> int:
        """Characters that the serial hardware lost because the program did not read them in time."""
        return self.lib.evb_dropped(self._b)

    def events(self, kinds: str | None = None) -> np.ndarray:
        """Copy of the trace: cycle, kind, value."""
        n = self.lib.evb_count(self._b)
        if n == 0:
            return np.zeros(0, EVENT)
        raw = ctypes.string_at(self.lib.evb_events(self._b), n * EVENT.itemsize)
        ev = np.frombuffer(raw, EVENT)
        return ev if kinds is None else ev[np.isin(ev["kind"], [k.encode() for k in kinds])]

    @property
    def text(self) -> str:
        """Everything the board sent to the terminal, LF CR turned into a newline."""
        return self.events("T")["value"].tobytes().decode("latin1").replace("\n\r", "\n")

    def port(self, name: str) -> int:
        ev = self.events(name)
        return int(ev["value"][-1]) if len(ev) else 0

    def led(self, name: str) -> bool:
        port, bit = LEDS[name]
        return not self.port(port) >> bit & 1

    def display(self, ms: float = 8) -> str:
        """What an eye would read: runs for a moment and collects which segments every digit shows."""
        start, segments = len(self.events("BC")), self.port("C")
        self.run(ms)
        return decode_display(self.events("BC")[start:], segments)


def decode_display(ev: np.ndarray, segments: int) -> str:
    """Text of the four digits from events of ports B (digit select) and C (segments, given for the beginning)."""
    digits = [" "] * 4
    for kind, value in zip(ev["kind"], ev["value"], strict=True):
        if kind == b"C":
            segments = int(value)
            continue
        lit = [d for d in range(4) if not value >> (d + 2) & 1]
        if len(lit) == 1:
            digits[lit[0]] = read_glyph(segments)
    return "".join(digits)
