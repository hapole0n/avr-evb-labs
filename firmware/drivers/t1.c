#include "t1.h"

#include "../logic/counter.h"
#include "tick.h"
#include "uart.h"

t1_t t1;

/* Two falling edges as time stamps, filled by the capture interrupt. */
static volatile uint8_t edges;
static volatile uint32_t stamp[2];

ISR(TIMER1_CAPT_vect) {
    uint16_t low = ICR1;
    stamp[edges] = join_count(t1.overflows, low, TIFR & (1 << TOV1));
    if (++edges == 2) TIMSK &= (uint8_t)~(1 << TICIE1);
}

uint32_t t1_joined(void) {
    uint16_t low = TCNT1;
    return join_count(t1.overflows, low, TIFR & (1 << TOV1));
}

static void clear(void) {
    TCCR1A = 0;
    TCCR1B = 0;
    TCNT1 = 0;
    TIFR = (1 << TOV1) | (1 << ICF1);
    t1.overflows = 0;
}

void gate_start(uint8_t seconds) {
    uart_flush(); /* no transmit interrupt while the gate opens */
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        clear();
        t1.ms_left = seconds * 1000u;
        t1.ms_of_second = 0;
        t1.seconds = 0;
        t1.count = 0;
        t1.state = GATE_ASKED;
    }
}

uint8_t gate_read(uint32_t *count) {
    uint8_t seconds;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        *count = t1.count;
        seconds = t1.seconds;
    }
    return seconds;
}

void t1_stop(void) {
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        TIMSK &= (uint8_t)~(1 << TICIE1);
        clear();
        t1.state = GATE_IDLE;
        UCSRB |= (1 << RXCIE);
    }
}

void period_start(t1_clock_t clock) {
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        clear();
        TCCR1B = (1 << ICNC1) | clock; /* falling edge, noise filter of four clock cycles */
    }
}

/* Short periods are caught in a loop with the interrupts off: the capture interrupt takes longer than such a
 * period and would see only every second or third edge. The loop gives up after some 20 us per edge, then the
 * period is long enough for the interrupt. */
#define FAST_TRIES 45

static bool wait_edge(uint16_t *at) {
    uint8_t tries = FAST_TRIES;
    while (!(TIFR & (1 << ICF1))) {
        if (--tries == 0) return false;
    }
    *at = ICR1;
    TIFR = (1 << ICF1);
    return true;
}

static bool fast_period(uint32_t *ticks) {
    uint16_t first, second;
    bool ok;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        TIFR = (1 << ICF1);
        ok = wait_edge(&first) && wait_edge(&second);
    }
    if (ok) *ticks = (uint16_t)(second - first);
    return ok;
}

bool period_read(uint32_t *ticks, uint16_t timeout_ms, void (*idle)(void)) {
    if (fast_period(ticks)) return true;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        edges = 0;
        TIFR = (1 << ICF1);
        TIMSK |= (1 << TICIE1);
    }
    uint32_t start = tick_now();
    while (edges < 2) {
        if (tick_now() - start > timeout_ms) return false;
        idle();
    }
    *ticks = stamp[1] - stamp[0]; /* the interrupt is off now */
    return true;
}
