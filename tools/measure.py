"""Measures every number of the README on the simulated board and writes results.json (three to six minutes).

python tools/measure.py
"""

from __future__ import annotations

import json
import re
import subprocess
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sim"))

from evbsim import Board  # noqa: E402

CLASS = {"timer": "project_1_timer", "recorder": "project_2_recorder", "counter": "project_3_counter"}
READY = {"timer": "do przodu\n", "recorder": "rejestrator\n", "counter": "oczekuje na instrukcje.\n"}
FLASH, RAM = 32768, 2048
# A hex file does not hold the RAM. These come from avr-size of the ELF files that AVR Studio wrote in class. They are
# not in the repository, because they contain folders of the computer there.
CLASS_RAM = {"timer": 789, "recorder": 1222, "counter": 85}
FLAGS = ["-mmcu=atmega32", "-Os", "-std=gnu99", "-funsigned-char", "-funsigned-bitfields", "-fpack-struct"]
FLAGS += ["-fshort-enums", "-w"]
PADS = [0, 100, 250, 500, 750, 900, 950, 1000, 1200, 1500, 2000]
SWEEP = [1000, 10_000, 50_000, 80_000, 100_000, 125_000, 150_000, 200_000, 250_000, 300_000, 400_000, 500_000]
SWEEP += [650_000, 800_000, 1_000_000]


def build(name: str = "build", defs: str = "") -> Path:
    subprocess.run(["make", "-s", "-C", str(ROOT / "firmware"), f"BUILD={name}", f"DEFS={defs}"], check=True,
                   stdout=subprocess.DEVNULL)  # fmt: skip
    return ROOT / "firmware" / name


def ready(path: Path, app: str, trace: bool = False) -> Board:
    board = Board(path, trace)
    board.wait_for(READY[app], 20_000)
    board.run(60)
    return board


def class_hex(app: str) -> Path:
    """The file that AVR Studio built on the computer in class."""
    return ROOT / "coursework" / CLASS[app] / "final_avr_studio.hex"


def hex_flash(path: Path) -> int:
    """Bytes of program in an Intel hex file."""
    records = [bytes.fromhex(line[1:]) for line in path.read_text().split() if line.startswith(":")]
    return sum(r[0] for r in records if r[3] == 0)


def size(elf: Path) -> dict[str, int]:
    text, data, bss = map(int, subprocess.check_output(["avr-size", str(elf)], text=True).splitlines()[1].split()[:3])
    return {"flash": text + data, "ram": data + bss}


def sizes(new: Path) -> dict:
    out = {}
    elf = ROOT / "firmware" / "build" / "class.elf"
    for source in sorted((ROOT / "coursework").glob("project_*/*.c")):
        subprocess.run(["avr-gcc", *FLAGS, str(source), "-o", str(elf)], check=True)
        out[f"{source.parent.name}/{source.stem}"] = size(elf)
    elf.unlink()
    built = {app: {"flash": hex_flash(class_hex(app)), "ram": CLASS_RAM[app]} for app in CLASS}
    return {
        "class_sources": out,
        "class_built": built,
        "new": {app: size(new / f"{app}.elf") for app in CLASS},
        "chip": {"flash": FLASH, "ram": RAM},
    }


def tick(board: Board, ms: float = 1000) -> dict[str, float]:
    """Length of the 1 ms interrupt. The vector is the one that comes most often while nothing is sent."""
    n = len(board.events())
    board.run(ms)
    ev = board.events()[n:]
    ev = ev[np.isin(ev["kind"], [b"I", b"i"])]
    vector = np.bincount(ev["value"]).argmax()
    ev = ev[ev["value"] == vector]
    ev = ev[np.argmax(ev["kind"] == b"I") :]
    begin, end = ev["cycle"][ev["kind"] == b"I"], ev["cycle"][ev["kind"] == b"i"]
    k = min(len(begin), len(end))
    length = (end[:k] - begin[:k]).astype(int)
    span = int(begin[k - 1] - begin[0]) / 16e6
    return {
        "mean": round(float(length.mean()), 1),
        "max": int(length.max()),
        "load_percent": round(float(length[:-1].sum()) / 16e6 / span * 100, 2),
        "ticks_per_second": round((k - 1) / span, 1),
    }


def periods(path: Path, hertz: float, board: Board) -> list[int]:
    board.generator(hertz)
    n = len(board.text)
    board.type("S")
    board.wait_for("oczekuje", 40_000, n)
    board.run(100)
    return [int(x) for x in re.findall(r"N = (\d+) okresow", board.text[n:])]


def sweep(path: Path) -> dict[str, list[int]]:
    board = ready(path, "counter")
    board.type("T")
    board.run(150)
    out = {str(f): periods(path, f, board) for f in SWEEP}
    board.close()
    return out


def wrong_periods(path: Path, hertz: list[int], runs: int = 12) -> dict[str, dict[str, int]]:
    """120 readings around each frequency. Wrong = at least 1.3 periods, so an edge was missed."""
    board = ready(path, "counter")
    board.type("T")
    board.run(150)
    out = {}
    for f in hertz:
        wrong = total = 0
        for k in range(runs):
            exact = f * (1 + k * 0.0013)  # a slightly different signal every time, so the phase is not always the same
            values = periods(path, exact, board)
            total += len(values)
            wrong += sum(v > 1.3 * 16e6 / exact for v in values)
        out[str(f)] = {"readings": total, "wrong": wrong}
    board.close()
    return out


def gate(path: Path) -> list[int]:
    board = ready(path, "counter")
    board.type("F")
    board.run(150)
    board.generator(1e6)
    n = len(board.text)
    board.type("S")
    board.wait_for("oczekuje", 40_000, n)
    out = [int(x) for x in re.findall(r"N = (\d+) zmian", board.text[n:])]
    board.close()
    return out


def pauses(path: Path, work_ms: int = 200, pause_ms: int = 50, times: int = 40) -> float:
    """Work and pause in turn, 8 s of work altogether. Returns the seconds that the timer counted."""
    board = ready(path, "timer")
    board.type("s")
    for _ in range(times):
        board.run(work_ms - 1000 / 960)
        board.type("s")
        board.run(pause_ms - 1000 / 960)
        board.type("s")
    board.run(300)
    last = re.findall(r"(\d+)min (\d+)sek", board.text)
    board.close()
    return int(last[-1][0]) * 60 + int(last[-1][1]) if last else 0


def paste(path: Path, commands: str = "1234" * 10) -> dict[str, int]:
    board = ready(path, "timer")
    n = len(board.text)
    board.type(commands)
    board.run(4000)
    out = {"sent": len(commands), "answered": board.text[n:].count("wybrano"), "lost_by_hardware": board.dropped}
    board.close()
    return out


def padded() -> list[dict]:
    """The timer with an interrupt that is made longer on purpose. Five seconds of the crystal for each."""
    rows = []
    for pad in PADS:
        path = build("build_pad", f"-DISR_PAD_US={pad}") / "timer.hex"
        for old in path.parent.glob("*"):
            keep = old.rename(old.with_name("keep.hex")) if old.name == "timer.hex" else old.unlink()
            path = keep or path
        board = Board(path, trace_interrupts=True)
        board.run(3000)
        board.type("s")
        board.run(100)
        row = {"pad_us": pad, **tick(board, 5000)}
        row["refresh_hz"] = round(row["ticks_per_second"] / 4, 1)
        seconds = re.findall(r"(\d+)min (\d+)sek", board.text)
        row["seconds_shown_after_5"] = int(seconds[-1][1]) if seconds else 0
        rows.append(row)
        print(row, flush=True)
        board.close()
        path.unlink()
    return rows


def main() -> None:
    new = build()
    results = {"clock_hz": 16_000_000, "sizes": sizes(new)}
    results["tick_interrupt_cycles"] = {
        which: {
            app: tick(ready(class_hex(app) if which == "class" else new / f"{app}.hex", app, True)) for app in CLASS
        }
        for which in ("class", "new")
    }
    print(json.dumps(results, indent=1), flush=True)
    results["pasted_commands"] = {"class": paste(class_hex("timer")), "new": paste(new / "timer.hex")}
    results["pasted_commands_new"] = {str(n): paste(new / "timer.hex", ("1234" * 50)[:n]) for n in (60, 100, 200)}
    results["forty_pauses_8_s_of_work"] = {"class": pauses(class_hex("timer")), "new": pauses(new / "timer.hex")}
    print(results["pasted_commands"], results["forty_pauses_8_s_of_work"], flush=True)
    results["gate_1_s_at_1_mhz"] = {"class": gate(class_hex("counter")), "new": gate(new / "counter.hex")}
    results["period_ticks"] = {"class": sweep(class_hex("counter")), "new": sweep(new / "counter.hex")}
    results["missed_edges"] = {
        "class": wrong_periods(
            class_hex("counter"), [50_000, 80_000, 100_000, 150_000, 200_000, 250_000, 300_000, 400_000]
        ),
        "new": wrong_periods(new / "counter.hex", [100_000, 200_000, 500_000, 575_000, 650_000, 800_000]),
    }
    print(results["missed_edges"], flush=True)
    results["longer_interrupt"] = padded()
    (ROOT / "results.json").write_text(json.dumps(results, indent=1) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
