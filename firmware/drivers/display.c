#include "display.h"

volatile uint8_t display_digits[4] = {0xFF, 0xFF, 0xFF, 0xFF};
volatile uint8_t display_leds;

void display_show(uint8_t d1, uint8_t d2, uint8_t d3, uint8_t d4) {
    display_digits[0] = d1;
    display_digits[1] = d2;
    display_digits[2] = d3;
    display_digits[3] = d4;
}
