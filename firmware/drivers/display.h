/* display.h: four digits on shared segment lines. One digit is lit for 1 ms, the whole display in 4 ms.
 *
 * LED1 and LED2 sit on the same port as the digits. Only display_scan writes this port, so the program and the
 * interrupt never change it at the same time.
 */
#ifndef DISPLAY_H
#define DISPLAY_H

#include "board.h"

extern volatile uint8_t display_digits[4]; /* patterns from glyph.h */
extern volatile uint8_t display_leds;      /* bits LED1 and LED2, 1 = lit */

void display_show(uint8_t d1, uint8_t d2, uint8_t d3, uint8_t d4);

static inline void display_led(uint8_t led, bool on) {
    uint8_t leds = display_leds; /* only the program writes this byte */
    display_leds = on ? (leds | led) : (leds & (uint8_t)~led);
}

/* One step, called from the 1 ms interrupt. */
static inline __attribute__((always_inline)) void display_scan(void) {
    static uint8_t index, select = 1 << PB2;
    uint8_t port = (uint8_t)~display_leds;
    PORTB = port | DIGITS; /* all digits dark while the segments change, otherwise the old digit shines through */
    PORTC = display_digits[index];
    PORTB = port & (uint8_t)~select;
    index = (index + 1) & 3;
    select = index ? (uint8_t)(select << 1) : (1 << PB2);
}

#endif
