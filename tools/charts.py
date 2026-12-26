"""Still pictures of the README, from results.json and from one interrupt of the simulator.

python tools/charts.py
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "sim"), str(ROOT / "tools"), str(ROOT / "tools" / "style")]

import ostre  # noqa: E402
from films import counter_board  # noqa: E402
from okna import Box  # noqa: E402
from wykres import GOLD, GRAY, NAVY, RED, TEAL, okno, plt  # noqa: E402

ASSETS = ROOT / "docs" / "assets"
RESULTS = json.loads((ROOT / "results.json").read_text(encoding="utf-8"))


def interrupt() -> None:
    """One tick interrupt of the counter, every change of the pins at its clock cycle."""
    board = counter_board()
    board.lib.evb_trace(board._b, 3)
    board.type("F")
    board.run(200)
    ev = board.events()[-60:]
    board.close()
    first = np.flatnonzero((ev["kind"] == b"I") & (ev["value"] == 4))[1]
    part = ev[first : first + 5]
    zero = int(part["cycle"][0])
    at = [int(c) - zero for c in part["cycle"]]
    assert [k.decode() for k in part["kind"]] == ["I", "B", "C", "B", "i"], part
    end = at[4]
    fig, ax = plt.subplots(figsize=(8.2, 2.9))
    x = np.array([-25, at[1], at[1], at[3], at[3], end + 25])
    ax.plot(x, [3, 3, 2.2, 2.2, 3, 3], color=TEAL)
    ax.text(-24, 3.12, "a digit is lit", color=TEAL)
    ax.text((at[1] + at[3]) / 2, 1.88, "all dark", color=TEAL, ha="center")
    ax.plot([at[2], at[2]], [0.15, 1.65], color=GOLD, lw=3)
    ax.text(at[2] + 4, 0.75, "new segments\non port C", color="#8a5a10", va="center")
    ax.axvspan(0, end, color=NAVY, alpha=0.08)
    ax.text(
        end / 2,
        3.62,
        f"tick interrupt, {end} cycles = {end / 16:.1f} microseconds",
        color=NAVY,
        ha="center",
        weight="bold",
    )
    for c in at:
        ax.text(c, -0.42, str(c), ha="center", va="top", fontsize=9)
        ax.plot([c, c], [-0.3, -0.12], color="black", lw=1)
    ax.set(
        xlim=(-25, end + 25),
        ylim=(-0.3, 4),
        yticks=[],
        xticks=[],
        xlabel="\nclock cycles after the interrupt has started",
    )
    ax.grid(False)
    okno(
        fig,
        ASSETS / "interrupt.png",
        "interrupt.vcd",
        "scope",
        ["program counter", "one of 1000 per second, from the simulator"],
    )


def longer() -> None:
    rows = RESULTS["longer_interrupt"]
    x = [r["mean"] / 16 for r in rows]
    fig, (a, b) = plt.subplots(1, 2, figsize=(9.2, 3.5))
    a.plot(x, [100 - r["load_percent"] for r in rows], "o-", color=NAVY)
    a.set(
        title="Time left for the program",
        xlabel="length of the interrupt, microseconds",
        ylabel="percent",
        ylim=(-4, 104),
    )
    b.plot(x, [r["refresh_hz"] for r in rows], "o-", color=TEAL, label="refresh of the display, Hz")
    b.set(
        title="The display does not show the fault",
        xlabel="length of the interrupt, microseconds",
        ylabel="Hz",
        ylim=(0, 270),
    )
    for ax in (a, b):
        ax.axvline(1000, color=RED, lw=1.2, ls="--")
    a.text(1040, 60, "one tick\n= 1000", color=RED)
    b.text(1040, 90, "from here on the\nterminal is dead", color=RED)
    okno(
        fig,
        ASSETS / "longer_interrupt.png",
        "longer_interrupt.csv",
        "chart",
        ["timer.c with a delay in the interrupt", "5 s of the crystal per point"],
    )


def period() -> None:
    fig, ax = plt.subplots(figsize=(8.6, 3.7))
    for which, colour, marker, shift, label in (
        ("class", RED, "x", 0.985, "class version"),
        ("new", NAVY, "o", 1.015, "now"),
    ):
        for f, values in RESULTS["period_ticks"][which].items():
            true = 16e6 / int(f)
            ratio = [v / true for v in values]
            ax.plot([int(f) / 1000 * shift] * len(ratio), ratio, marker, color=colour, ms=6, mfc="none", mew=1.4,
                    label=label if f == "1000" else None)  # fmt: skip
    ax.axhline(1, color=GRAY, lw=1)
    ax.set(xscale="log", xlabel="signal on the input, kHz", ylabel="measured period / true period", ylim=(0, 9.6))
    ax.set_xticks([1, 10, 50, 100, 250, 500, 1000], ["1", "10", "50", "100", "250", "500", "1000"])
    ax.minorticks_off()
    ax.legend(loc="upper left")
    ax.text(1.05, 3.4, "1 = right, 2 = every second edge was missed")
    status = ["10 readings per point", "class: the hex file that AVR Studio built in class"]
    okno(fig, ASSETS / "period.png", "period_sweep.csv", "chart", status)


def memory() -> None:
    sizes = RESULTS["sizes"]
    old, built, new = sizes["class_sources"], sizes["class_built"], sizes["new"]
    rows = [
        ("timer, class", built["timer"], RED), ("timer, now", new["timer"], NAVY),
        ("recorder, class", built["recorder"], RED), ("recorder, now", new["recorder"], NAVY),
        ("counter, first version", old["project_3_counter/stage2_2026-12-17"], GOLD),
        ("counter, class", built["counter"], RED), ("counter, now", new["counter"], NAVY),
    ]  # fmt: skip
    fig, axes = plt.subplots(1, 2, figsize=(9.2, 3.5), sharey=True, width_ratios=[1.6, 1])
    for ax, kind, total in zip(axes, ("flash", "ram"), (32768, 2048), strict=True):
        ax.barh(range(len(rows)), [r[1][kind] for r in rows], color=[r[2] for r in rows], height=0.66)
        for i, r in enumerate(rows):
            ax.text(
                r[1][kind] + total * 0.012,
                i,
                f"{r[1][kind]:,}",
                va="center",
                zorder=3,
                bbox={"fc": "white", "ec": "none", "pad": 1},
            )
        ax.set(xlim=(0, total), title=f"{'Flash' if kind == 'flash' else 'RAM'}, bytes of {total:,}")
        ax.grid(axis="y", visible=False)
    axes[0].set_yticks(range(len(rows)), [r[0] for r in rows])
    axes[0].invert_yaxis()
    axes[0].axvline(8192, color="black", ls=":", lw=1.2)
    axes[0].text(
        8700,
        5.5,
        "8,192 bytes: not a limit of this chip,\nbut the first version is just above it",
        fontsize=9,
        va="center",
    )
    okno(
        fig,
        ASSETS / "memory.png",
        "avr-size",
        "chart",
        [
            "class: built by AVR Studio in class, the others: avr-gcc 7.3.0",
            "the axis is the whole memory of the ATmega32",
        ],
    )


def photos() -> None:
    """Photos from class in windows."""
    s = ostre.Ostry(840, 420)
    im = Image.open(ROOT / "docs" / "photos" / "board_and_terminal_2026-12-17.webp")
    c = s.window(8, 8, 330, 404, "in_class.jpg", "camera_photo", status=["17.12.2026", "S1 - Pauza, czas: 0min 36sek"])
    s.foto(Box(c.x + 1, c.y + 1, c.w - 2, c.h - 2), ostre.kadr(im, c.w - 2, c.h - 2, 0.42, 0.75, 1.0))
    c = s.window(
        346,
        8,
        486,
        236,
        "display.jpg",
        "camera_photo",
        status=["the same photo", "interval 05 and the two bars of the pause"],
    )
    s.foto(Box(c.x + 1, c.y + 1, c.w - 2, c.h - 2), ostre.kadr(im, c.w - 2, c.h - 2, 0.375, 0.895, 2.35))
    im = Image.open(ROOT / "docs" / "photos" / "avr_studio_message.webp")
    status = ["17.12.2026", "8,286 bytes in a chip with 32,768"]
    c = s.window(346, 252, 486, 160, "avr_studio.jpg", "camera_photo", active=False, status=status)
    s.foto(Box(c.x + 1, c.y + 1, c.w - 2, c.h - 2), ostre.kadr(im, c.w - 2, c.h - 2, 0.0, 1.0, 1.0))
    Image.fromarray(s.gotowa()).save(ASSETS / "class.webp", quality=88, method=6)


if __name__ == "__main__":
    interrupt()
    longer()
    period()
    memory()
    photos()
