#include "glyph.h"

#include "flash.h"

static const uint8_t digits[10] FLASH = {0x81, 0xCF, 0x92, 0x86, 0xCC, 0xA4, 0xA0, 0x8F, 0x80, 0x84};

uint8_t glyph_digit(uint8_t digit) { return digit < 10 ? flash_byte(&digits[digit]) : GLYPH_BLANK; }
