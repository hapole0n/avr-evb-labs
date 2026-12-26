#include "tick.h"

volatile uint32_t tick_ms;

void tick_init(void) {
    OCR2 = 249; /* 16 MHz / 64 = 250 steps in a millisecond */
    TCCR2 = (1 << WGM21) | (1 << CS22);
    TIMSK |= (1 << OCIE2);
}

void tick_restart(void) {
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        TCNT2 = 0;
        TIFR = (1 << OCF2); /* a tick that was waiting belongs to the time before */
        tick_ms = 0;
    }
}

uint32_t tick_now(void) {
    uint32_t now;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) now = tick_ms;
    return now;
}
