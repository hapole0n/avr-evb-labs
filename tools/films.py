"""The moving pictures of the README: the programs run in the simulator, their pins switch on the display in the photo.

python tools/films.py            # all
python tools/films.py banner     # one of: banner counter multiplex
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "sim"), str(ROOT / "tools"), str(ROOT / "tools" / "style")]

import film  # noqa: E402
import ostre  # noqa: E402
from evbsim import Board  # noqa: E402
from evbsim.segments import read_glyph  # noqa: E402
from lit_board import brightness, lit  # noqa: E402
from okna import BLACK, GOLD, GREEN, NAVY, SHADOW, Box, Screen  # noqa: E402

ASSETS = ROOT / "docs" / "assets"
MS = 16_000
CYAN, ORANGE, PINK = (90, 200, 255), (255, 170, 60), (255, 120, 170)
DIGIT_COLOURS = [GREEN, CYAN, GOLD, PINK]


MP4: Path | None = None


def mp4(frames: list, name: str, ms: int) -> None:
    """H.264 without sound and metadata, when a folder for it was given."""
    if MP4 is None:
        return
    MP4.mkdir(parents=True, exist_ok=True)
    arrays = [np.asarray(f.big(2)) if isinstance(f, Screen) and not isinstance(f, ostre.Ostry) else f for f in frames]
    h, w = arrays[0].shape[:2]
    command = (
        f"ffmpeg -v error -y -f rawvideo -pix_fmt rgb24 -s {w}x{h} -r 1000/{ms} -i - -c:v libx264 -crf 18 -preset slow"
    )
    command += " -pix_fmt yuv420p -movflags +faststart -map_metadata -1 -fflags +bitexact"
    target = str(MP4 / f"avr_{name}.mp4")
    subprocess.run([*command.split(), target], input=b"".join(a.tobytes() for a in arrays), check=True)


class Recording:
    """The trace of a finished run, asked for by clock cycle."""

    def __init__(self, board: Board):
        ev = board.events()
        self.ports = ev[np.isin(ev["kind"], [b"B", b"C"])]
        self.cycles = self.ports["cycle"].astype(np.int64)
        sent = ev[ev["kind"] == b"T"]
        self.sent, self.text = sent["cycle"].astype(np.int64), sent["value"].tobytes().decode("latin1")

    def ports_at(self, cycle: int) -> tuple[int, int]:
        """Segments and digit select just before the cycle. A port that does not change leaves no event for long."""
        i = int(np.searchsorted(self.cycles, cycle))
        c, b = (np.flatnonzero(self.ports["kind"][:i] == kind) for kind in (b"C", b"B"))
        value = self.ports["value"]
        return int(value[c[-1]]) if len(c) else 0xFF, int(value[b[-1]]) if len(b) else 0xFF

    def light(self, begin: int, end: int) -> np.ndarray:
        seg, select = self.ports_at(begin)
        i, j = np.searchsorted(self.cycles, [begin, end])
        on, _, _ = brightness(self.ports[i:j], begin, end, seg, select)
        # An eye judges brightness roughly by a root, and an even quarter of the time looks fully lit.
        return np.clip(on * 1.02, 0, 1) ** 0.32

    def lines(self, cycle: int) -> list[str]:
        n = int(np.searchsorted(self.sent, cycle))
        return self.text[:n].replace("\n\r", "\n").replace("\r", "").split("\n")


def picture(light: np.ndarray, w: int, h: int, x: float, y: float, zoom: float):
    return ostre.kadr(lit(light), w, h, x, y, zoom)


def analyser(s: Screen, b: Box, rec: Recording, now: int, span: int) -> None:
    """Digit select lines and the segment bus during the last `span` cycles before `now`."""
    s.scope_grid(b, 8, 5)
    rows = [f"PB{n + 2}" for n in range(4)] + ["PC"]
    left, step = 34, b.h // 5
    begin = now - span
    i, j = np.searchsorted(rec.cycles, [begin, now])
    seg, select = rec.ports_at(begin)
    ev = [(begin, None, 0), *((int(c), k, int(v)) for c, k, v in rec.ports[i:j]), (now, None, 0)]

    def px(cycle: int) -> int:
        return b.x + left + int((cycle - begin) * (b.w - left - 3) / span)

    selects, segs = [], []
    for (c0, kind, value), (c1, _, _) in zip(ev, ev[1:], strict=False):
        if kind == b"C":
            seg = value
        elif kind == b"B":
            select = value
        selects.append((c0, c1, select))
        if segs and segs[-1][2] == seg:
            segs[-1][1] = c1
        else:
            segs.append([c0, c1, seg])
    for n in range(4):
        high, low = b.y + n * step + 5, b.y + (n + 1) * step - 4
        points = []
        for c0, c1, sel in selects:
            y = high if sel >> (n + 2) & 1 else low
            points += [(px(c0), y), (px(c1), y)]
        s.d.line(points, fill=DIGIT_COLOURS[n])
        s.text(b.x + 4, high + (low - high) // 2 - 7, rows[n], "mono", DIGIT_COLOURS[n])
    top, bottom = b.y + 4 * step + 4, b.y + 5 * step - 4
    for c0, c1, seg in segs:
        x0, x1 = px(c0), px(c1)
        if x1 - x0 < 2:
            continue
        s.d.rectangle([x0, top, x1, bottom], outline=ORANGE)
        if x1 - x0 > 14:
            glyph = read_glyph(seg)
            s.text((x0 + x1) // 2 - 3, top + (bottom - top) // 2 - 7, glyph, "monob", ORANGE)
    s.text(b.x + 4, top + (bottom - top) // 2 - 7, rows[4], "mono", ORANGE)


def counter_board() -> Board:
    subprocess.run(["make", "-s", "-C", str(ROOT / "firmware")], check=True, stdout=subprocess.DEVNULL)
    board = Board(ROOT / "firmware" / "build" / "counter.hex")
    board.wait_for("instrukcje.\n")
    board.run(100)
    return board


def banner() -> None:
    board = counter_board()
    board.type("F")
    board.run(400)
    start = int(board.cycle)
    for key in "LTF":
        board.run(1250 if key != "L" else 1700)
        board.type(key)
    board.run(3000)
    rec = Recording(board)
    board.close()
    # begin one digit at the start of its millisecond
    b_events = rec.cycles[(rec.cycles > start) & (rec.ports["kind"] == b"C")]
    now = int(b_events[np.argmax([read_glyph(rec.ports_at(c + 1)[0]) == "C" for c in b_events[:8]])])
    steps = [MS // 7] * 42 + [int(MS / 7 * 1.31**k) for k in range(1, 23)] + [80 * MS] * 50
    base = Screen(840, 280)
    c = base.window(8, 8, 236, 240, "avr-evb-labs", "avr", menu=["File", "View", "Help"], status=["ATmega32", "16 MHz"])
    base.text(c.x + 8, c.y + 2, "AVR on", "h1s", NAVY)
    base.text(c.x + 8, c.y + 33, "EvB 4.3", "h1s", NAVY)
    base.lines(c.x + 9, c.y + 73, ["Timer, voltage recorder,", "frequency counter."], "lead", step=18)
    for i, (icon, text) in enumerate(
        [
            ("avr", "C, no libraries beyond avr-libc"),
            ("chart", "tests press the buttons in simavr"),
            ("term", "answers exactly as in class"),
        ]
    ):
        base.icon(icon, c.x + 9, c.b - 58 + i * 19, 16)
        base.text(c.x + 30, c.b - 56 + i * 19, text, "small")
    frames, shown = [], 0
    for step in steps:
        s = ostre.Ostry(840, 280)
        s.im.paste(base.im)
        light = rec.light(now, now + step)
        now += step
        shown += step
        slow = 80 * MS / step
        speed = "real time" if slow < 1.5 else f"{slow:,.0f} times slower"
        box = Box(0, 0, 306, 205)
        c = s.window(250, 8, box.w + 10, 240, "board.avi", "camera", status=[speed, "photo, light is drawn"])
        s.foto(Box(c.x + 1, c.y + 1, box.w, c.h - 2), picture(light, box.w, c.h - 2, 0.56, 0.37, 1.55))
        c = s.window(572, 8, 260, 240, "pins.vcd", "scope", active=False, status=["8 ms wide", "simulated ATmega32"])
        analyser(s, Box(c.x + 2, c.y + 2, c.w - 4, c.h - 4), rec, now, 8 * MS)
        s.taskbar([("avr", "avr-evb-labs"), ("camera", "board.avi"), ("scope", "pins.vcd")], "17.12.2026", active=1)
        frames.append(s.gotowa())
    mp4(frames, "banner", 80)
    print("banner", len(frames), ostre.zapisz(frames, ASSETS / "banner.webp", 80, quality=80))


def terminal(s: Screen, b: Box, lines: list[str], blink: bool) -> None:
    s.rect(b, BLACK)
    rows = (b.h - 6) // 13
    wrapped: list[str] = []
    for line in lines:
        while len(line) > 57:
            cut = line.rfind(" ", 0, 57)
            wrapped.append(line[:cut])
            line = "  " + line[cut + 1 :]
        wrapped.append(line)
    if blink:
        wrapped[-1] += "_"
    for i, line in enumerate(wrapped[-rows:]):
        s.text(b.x + 5, b.y + 2 + i * 13, line, "term", GREEN)


def counter() -> None:
    """One frequency and one period measured in front of the reader."""
    hertz = 12_345
    board = counter_board()
    symbols = subprocess.check_output(["avr-nm", str(ROOT / "firmware/build/counter.elf")], text=True)
    state = next(int(r.split()[0], 16) - 0x800000 for r in symbols.splitlines() if r.split()[-1] == "t1")
    board.generator(hertz)
    plan: list[tuple[int, int, int, str, int]] = []  # begin, end, gate opened at or 0, note, speed
    opened = 0

    def go(frames: int, note: str, speed: float = 1.0) -> None:
        nonlocal opened
        for _ in range(frames):
            begin, end = board.cycle, board.cycle + int(100 * MS * speed)
            while board.cycle < end:
                board.run(1)
                counting = board.ram(state) in (3, 4)
                opened = (opened or board.cycle) if counting else 0
            plan.append((begin, board.cycle, opened, note, speed))

    go(12, "The board waits. LED2 blinks, the display shows four dashes.")
    board.type("F")
    go(14, "F: count edges for one second. The display shows the code C-01.")
    board.type("S")
    go(34, "S: start. Timer 1 counts the edges while the gate is open.")
    go(20, "Ten gates of one second, here four times faster.", 4)
    while "Srednia" not in board.text:
        go(1, "Ten gates of one second, here four times faster.", 4)
    go(18, "12,345 Hz in, 12,345.00 Hz out.")
    board.type("T")
    go(14, "T: time between two edges, counted with the 16 MHz clock.")
    board.type("S")
    go(26, "Ten periods, about 1296 ticks each. That is 81 microseconds.", 0.5)
    go(18, "Ten periods, about 1296 ticks each. That is 81 microseconds.")
    rec = Recording(board)
    board.close()

    frames = []
    for n, (begin, end, gate, note, speed) in enumerate(plan):
        s = ostre.Ostry(840, 500)
        c = s.window(
            8,
            8,
            412,
            300,
            "board.avi",
            "camera",
            status=["EvB 4.3 with an ATmega32", "photo, light is drawn from the simulation"],
        )
        light = rec.light(max(begin, end - 48 * MS), end)
        s.foto(Box(c.x + 1, c.y + 1, c.w - 2, c.h - 2), picture(light, c.w - 2, c.h - 2, 0.5, 0.42, 1.12))
        c = s.window(
            428,
            8,
            404,
            300,
            "terminal 9600",
            "term",
            active=False,
            status=["real answers of the program, in Polish as in class"],
        )
        terminal(s, Box(c.x + 2, c.y + 2, c.w - 4, c.h - 4), rec.lines(end), n % 8 < 4)
        c = s.window(8, 314, 500, 152, "input f/L/T", "wave", active=False, status=["1 ms of the signal, 12,345 Hz"])
        b = Box(c.x + 2, c.y + 2, c.w - 4, c.h - 4)
        s.scope_grid(b, 10, 4)
        t = np.linspace(0, 1e-3, b.w * 2) + end / 16e6
        s.plot(Box(b.x, b.y + 12, b.w, 40), ((t * hertz) % 1 < 0.5).astype(float), GOLD, 0, 1)
        s.text(b.x + 6, b.b - 34, "gate open " if gate else "gate closed", "term2", GREEN if gate else SHADOW)
        if gate:
            s.text(b.x + 190, b.b - 34, f"{int((end - gate) / 16e6 * hertz):>6} edges", "term2", GOLD)
        c = s.window(
            516,
            314,
            316,
            152,
            "notes.txt",
            "notepad",
            status=["" if speed == 1 else ("4 times faster" if speed > 1 else "2 times slower")],
        )
        s.sunken(Box(c.x + 1, c.y + 1, c.w - 2, c.h - 2))
        words, row = note.split(), ""
        rows = []
        for word in words:
            if s.width(row + word, "lead") > c.w - 26:
                rows.append(row)
                row = ""
            row += word + " "
        s.lines(c.x + 10, c.y + 10, [*rows, row], "lead", step=20)
        s.taskbar(
            [("camera", "board.avi"), ("term", "terminal"), ("wave", "input f/L/T"), ("notepad", "notes.txt")],
            f"{end / 16e6:.1f} s",
            active=0,
        )
        frames.append(s.gotowa())
    mp4(frames, "counter", 100)
    print("counter", len(frames), ostre.zapisz(frames, ASSETS / "counter.webp", 100, quality=76))


def multiplex() -> None:
    """The same millisecond seen by the pins and by the eye, 500 times slower."""
    board = counter_board()
    board.type("F")
    board.run(300)
    start = int(board.cycle)
    board.run(100)
    rec = Recording(board)
    board.close()
    frames = []
    on_colour, off_colour = (255, 60, 40), (52, 14, 14)
    seconds = 8
    memory = np.zeros((4, 7))
    for n in range(seconds * 12):
        now = start + 12 * MS + n * MS // 6
        s = Screen(640, 300)
        c = s.window(8, 8, 300, 250, "display", "avr", status=["500 times slower"])
        s.rect(Box(c.x + 2, c.y + 2, c.w - 4, c.h - 4), BLACK)
        i, j = np.searchsorted(rec.cycles, [now - MS // 6, now])
        seg, select = rec.ports_at(now - MS // 6)
        on, _, _ = brightness(rec.ports[i:j], now - MS // 6, now, seg, select)
        memory = np.maximum(on, memory * 0.0)
        for d in range(4):
            draw_digit(s, c.x + 18 + d * 67, c.y + 48, memory[d], on_colour, off_colour)
            lit_now = bool(on[d].sum() > 0.2)
            s.text(c.x + 30 + d * 67, c.y + 160, f"PB{d + 2}", "monob", DIGIT_COLOURS[d] if lit_now else SHADOW)
        c = s.window(316, 8, 316, 250, "pins", "scope", active=False, status=["12 ms wide", "one digit = 1 ms"])
        analyser(s, Box(c.x + 2, c.y + 2, c.w - 4, c.h - 4), rec, now, 12 * MS)
        s.taskbar([("avr", "display"), ("scope", "pins")], f"{(now - start) / MS - 12:.1f} ms", active=0)
        frames.append(s)
    mp4(frames, "multiplex", 83)
    print("multiplex", len(frames), film.save_gif(frames, ASSETS / "multiplex.gif", 83))


def draw_digit(s: Screen, x: int, y: int, light: np.ndarray, on: tuple, off: tuple) -> None:
    w, h, t = 44, 40, 7
    right, inner, low = x + w - t + 1, x + w - t, y + 2 * h
    boxes = {
        "a": (x + t, y, inner, y + t - 1), "g": (x + t, y + h, inner, y + h + t - 1),
        "d": (x + t, low, inner, low + t - 1),
        "f": (x, y + t, x + t - 1, y + h - 1), "b": (right, y + t, x + w, y + h - 1),
        "e": (x, y + h + t, x + t - 1, low - 1), "c": (right, y + h + t, x + w, low - 1),
    }  # fmt: skip
    for i, name in enumerate("abcdefg"):
        s.d.rectangle(boxes[name], fill=on if light[i] > 0.4 else off)


if __name__ == "__main__":
    arguments = sys.argv[1:]
    if "--mp4" in arguments:
        at = arguments.index("--mp4")
        MP4 = Path(arguments[at + 1])
        del arguments[at : at + 2]
    wanted = arguments or ["banner", "counter", "multiplex"]
    for name in wanted:
        {"banner": banner, "counter": counter, "multiplex": multiplex}[name]()
