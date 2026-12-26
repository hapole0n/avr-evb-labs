/* debounce.h: one push button. Call button_step every millisecond with the raw level of the contact. */
#ifndef DEBOUNCE_H
#define DEBOUNCE_H

#include <stdbool.h>
#include <stdint.h>

#define DEBOUNCE_MS 20u /* the level must stay the same for this long */
#define LONG_MS 1000u   /* a press of at least this length is a long one */

typedef enum { BUTTON_NONE, BUTTON_PRESSED, BUTTON_SHORT, BUTTON_LONG } button_event_t;

typedef struct {
    bool down;      /* accepted level */
    uint8_t change; /* for how many milliseconds the raw level has been different */
    uint16_t held;  /* length of the press, stops at 65535 */
} button_t;

/* BUTTON_PRESSED comes at once after the bouncing, SHORT or LONG when the button is released. */
button_event_t button_step(button_t *b, bool raw_down);

#endif
