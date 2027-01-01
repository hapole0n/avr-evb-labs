#include "debounce.h"

button_event_t button_step(button_t *b, bool raw_down) {
    if (b->down && b->held < UINT16_MAX) b->held++;
    if (raw_down == b->down) {
        b->change = 0;
        return BUTTON_NONE;
    }
    if (++b->change < DEBOUNCE_MS) return BUTTON_NONE;
    b->change = 0;
    b->down = raw_down;
    if (raw_down) {
        b->held = DEBOUNCE_MS;
        return BUTTON_PRESSED;
    }
    /* held also counted the time in which the release was checked */
    return b->held - DEBOUNCE_MS >= LONG_MS ? BUTTON_LONG : BUTTON_SHORT;
}
