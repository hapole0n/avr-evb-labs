/* t1.h: timer 1 as a measuring counter. It counts edges on pin T1 while a gate is open, or it measures the time
 * between two edges on pin ICP1.
 *
 * The gate is opened and closed inside the 1 ms interrupt, always at the same place, so its length is a whole
 * number of milliseconds of the crystal. The program only asks for it and reads the result.
 */
#ifndef T1_H
#define T1_H

#include "board.h"

/* 1: the receive interrupt is off in the millisecond before the gate opens or closes. A character that comes in
 * this moment waits in the hardware. Without it the interrupt of the character moves the edge of the gate. */
#ifndef GATE_QUIET
#define GATE_QUIET 1
#endif

typedef enum { GATE_IDLE, GATE_ASKED, GATE_ARMED, GATE_OPEN, GATE_CLOSING } gate_state_t;

typedef struct {
    volatile gate_state_t state;
    volatile uint16_t ms_left;
    uint16_t ms_of_second;
    volatile uint8_t seconds;     /* full seconds since the gate was opened */
    volatile uint32_t count;      /* edges up to the end of the last full second */
    volatile uint16_t overflows;  /* of the counter, also used for the period */
} t1_t;

extern t1_t t1;

void gate_start(uint8_t seconds);
void t1_stop(void);
uint8_t gate_read(uint32_t *count); /* returns the full seconds, count belongs to them */

typedef enum { CLOCK_16MHZ = 1 << CS10, CLOCK_2MHZ = 1 << CS11 } t1_clock_t;
void period_start(t1_clock_t clock);
bool period_read(uint32_t *ticks, uint16_t timeout_ms, void (*idle)(void)); /* false: no signal */

uint32_t t1_joined(void);

/* Every millisecond, first thing in the interrupt. */
static inline __attribute__((always_inline)) void t1_isr(void) {
    /* Opening and closing are the first two decisions, a few clock cycles apart. */
    if (t1.state == GATE_ARMED) {
        TCCR1B = (1 << CS12) | (1 << CS11); /* falling edges of T1 */
        t1.state = GATE_OPEN;
        if (GATE_QUIET) UCSRB |= (1 << RXCIE);
        return;
    }
    bool closing = t1.state == GATE_CLOSING;
    if (closing) {
        TCCR1B = 0;
        t1.state = GATE_IDLE;
        if (GATE_QUIET) UCSRB |= (1 << RXCIE);
    }
    if (closing || t1.state == GATE_OPEN) {
        if (--t1.ms_left == 1) {
            t1.state = GATE_CLOSING;
            if (GATE_QUIET) UCSRB &= (uint8_t)~(1 << RXCIE);
        }
        if (++t1.ms_of_second == 1000) {
            t1.ms_of_second = 0;
            t1.count = t1_joined();
            t1.seconds++;
        }
    }
    if (t1.state == GATE_ASKED) {
        t1.state = GATE_ARMED;
        if (GATE_QUIET) UCSRB &= (uint8_t)~(1 << RXCIE);
    }
    /* At most 6.4 million edges or 16 million ticks come in a second, so the counter cannot overflow twice within a
     * millisecond. Looking at the flag here replaces the overflow interrupt. */
    if (TIFR & (1 << TOV1)) {
        TIFR = (1 << TOV1);
        t1.overflows++;
    }
}

#endif
