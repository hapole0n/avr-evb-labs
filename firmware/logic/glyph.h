/* glyph.h: patterns of the seven segment display. Bits dp a b c d e f g, a segment is lit at 0. */
#ifndef GLYPH_H
#define GLYPH_H

#include <stdint.h>

#define GLYPH_BLANK 0xFF
#define GLYPH_DASH 0xFE  /* g */
#define GLYPH_P 0x98     /* a b e f g, the timer counts up */
#define GLYPH_R 0xFA     /* e g, the timer counts down */
#define GLYPH_PAUSE 0xC9 /* b c e f, two bars */
#define GLYPH_O 0xE2     /* c d e g, stop */
#define GLYPH_C 0xB1
#define GLYPH_L 0xF1

uint8_t glyph_digit(uint8_t digit);

#endif
