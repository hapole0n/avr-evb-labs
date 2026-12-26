/* tick.h: an interrupt every millisecond from timer 2. Timer 1 stays free for measurements.
 *
 * The application writes ISR(TIMER2_COMP_vect) itself and puts tick_isr() in it, together with whatever else must
 * happen every millisecond. ISR_PAD_US makes this interrupt longer on purpose, for the experiment in the README.
 */
#ifndef TICK_H
#define TICK_H

#include <util/delay.h>

#include "board.h"
#include "display.h"

#ifndef ISR_PAD_US
#define ISR_PAD_US 0
#endif

extern volatile uint32_t tick_ms;

void tick_init(void);    /* starts the timer, interrupts must be enabled by the caller */
void tick_restart(void); /* time zero is now, to one clock step of the timer (4 us) */
uint32_t tick_now(void);

static inline __attribute__((always_inline)) void tick_isr(void) {
    display_scan();
    tick_ms++;
    if (ISR_PAD_US) _delay_us(ISR_PAD_US);
}

#endif
