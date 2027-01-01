"""The photo of the board with its display switched on by the simulation.

The photo was taken with the display dark. Every segment is found in it as a grey area inside a rough outline, so the
wires that lie over the display also cover the light. The colour and the glow are drawn, the pattern is not: it
comes from the trace of ports B and C.
"""

from __future__ import annotations

from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
PHOTO = ROOT / "docs" / "photos" / "board.webp"
ORIGIN, SCALE = (505, 135), 4  # the outlines below were read from this part of the photo, enlarged four times
SEGMENTS = {  # digit 2
    "a": [(612, 136), (787, 141), (783, 198), (607, 193)],
    "b": [(797, 138), (842, 160), (812, 382), (795, 402), (757, 374)],
    "c": [(800, 402), (770, 642), (714, 658), (748, 428)],
    "d": [(541, 592), (716, 596), (711, 656), (535, 650)],
    "e": [(524, 396), (566, 428), (534, 654), (486, 636)],
    "f": [(562, 142), (608, 131), (582, 366), (545, 396), (520, 388)],
    "g": [(552, 394), (582, 365), (755, 368), (778, 398), (752, 428), (572, 425)],
}
SHIFT = [((-433, -9), (-428, -9)), ((0, 0), (0, 0)), ((441, 11), (431, 11)), ((884, 22), (866, 24))]  # top, bottom
LIGHT = np.array([255, 38, 22], float)


@lru_cache(1)
def photo() -> Image.Image:
    return Image.open(PHOTO).convert("RGB")


@lru_cache(1)
def masks() -> np.ndarray:
    """(digit, segment a..g, height, width), 0 to 1."""
    im = photo()
    rgb = np.asarray(im).astype(int)
    grey = (np.ptp(rgb, axis=2) < 62) & (rgb.max(2) > 96) & (rgb.max(2) < 222)
    out = np.zeros((4, 7, im.height, im.width), np.float32)
    for digit, (top, bottom) in enumerate(SHIFT):
        for n, points in enumerate(SEGMENTS.values()):
            shifted = []
            for x, y in points:
                t = (y - 136) / 515
                dx, dy = (a + (b - a) * t for a, b in zip(top, bottom, strict=True))
                shifted.append((ORIGIN[0] + (x + dx) / SCALE, ORIGIN[1] + (y + dy) / SCALE))
            area = Image.new("L", im.size, 0)
            ImageDraw.Draw(area).polygon(shifted, fill=255)
            seg = Image.fromarray(((np.asarray(area) > 0) & grey).astype(np.uint8) * 255)
            seg = seg.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.GaussianBlur(0.8))
            out[digit, n] = np.asarray(seg, np.float32) / 255
    return out


def lit(brightness: np.ndarray, dim: float = 0.72) -> Image.Image:
    """The photo with segment (digit, a..g) lit at the given brightness, 0 to 1."""
    base = np.asarray(photo()).astype(float) * dim
    light = np.tensordot(brightness, masks(), axes=([0, 1], [0, 1]))
    if light.max() > 0:
        im = Image.fromarray(np.clip(light * 255, 0, 255).astype(np.uint8))
        near = np.asarray(im.filter(ImageFilter.GaussianBlur(5)), float) / 255
        far = np.asarray(im.filter(ImageFilter.GaussianBlur(26)), float) / 255
        k = np.clip(light, 0, 1)[..., None]
        base = base * (1 - k) + (LIGHT + 58 * k * np.array([0, 1, 0.75])) * k
        base += (near[..., None] * 0.75 + far[..., None] * 1.1) * LIGHT * (1 - 0.6 * k)
    return Image.fromarray(np.clip(base, 0, 255).astype(np.uint8))


def brightness(events: np.ndarray, begin: int, end: int, segments: int, select: int) -> tuple[np.ndarray, int, int]:
    """Part of the time from begin to end in which every segment was lit. Returns also the last values of the ports."""
    on = np.zeros((4, 7))
    at = begin

    def add(until: int) -> None:
        for digit in range(4):
            if not select >> (digit + 2) & 1:
                for s in range(7):
                    if not segments >> (6 - s) & 1:
                        on[digit, s] += until - at

    for cycle, kind, value in events:
        add(int(cycle))
        at = int(cycle)
        if kind == b"C":
            segments = int(value)
        elif kind == b"B":
            select = int(value)
    add(end)
    return on / max(1, end - begin), segments, select
