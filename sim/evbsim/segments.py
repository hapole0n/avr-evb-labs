"""Seven segment glyphs. Bit order on port C: dp a b c d e f g, a segment is lit at 0."""

from __future__ import annotations

GLYPHS = {
    "0": "abcdef", "1": "bc", "2": "abdeg", "3": "abcdg", "4": "bcfg", "5": "acdfg", "6": "acdefg", "7": "abc",
    "8": "abcdefg", "9": "abcdfg", "-": "g", " ": "", "P": "abefg", "r": "eg", "o": "cdeg", '"': "bcef",
    "C": "adef", "L": "def",
}  # fmt: skip
# '"' stands for the two vertical bars of the pause. The O of the period codes looks like 0.


def pattern(segments: str) -> int:
    """Byte for port C that lights the given segments."""
    value = 0xFF
    for s in segments:
        value &= ~(1 << "gfedcba".index(s)) if s != "p" else 0x7F
    return value & 0xFF


_READ = {pattern(v): k for k, v in GLYPHS.items()}


def read_glyph(value: int) -> str:
    return _READ.get(value | 0x80, "?")


def lit_segments(value: int) -> str:
    return "".join(s for s in "abcdefg" if not value >> "gfedcba".index(s) & 1)
