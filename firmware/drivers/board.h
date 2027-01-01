/* board.h: what is connected to which pin of the ATmega32 on the EvB 4.3 board, and the start of every program.
 *
 *   PC7..PC0  segments dp a b c d e f g, lit at 0     PD0, PD1  serial port to the PC
 *   PB2..PB5  digits 1 to 4, on at 0                  PD2..PD6  buttons S1 to S5, pressed = 0
 *   PB6, PB7  LED1, LED2, lit at 0                    PD7       LED3, lit at 0
 *   PA0..PA7  analogue inputs                         PB1 (T1) and PD6 (ICP1)  signal input f/L/T
 */
#ifndef BOARD_H
#define BOARD_H

#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdbool.h>
#include <stdint.h>
#include <util/atomic.h>

#define LED1 (1 << PB6)
#define LED2 (1 << PB7)
#define DIGITS 0x3C /* PB2..PB5 */

enum { S1 = PD2, S2 = PD3, S3 = PD4, S4 = PD5, S5 = PD6 };

/* Ports, pull-ups, unused peripherals off, and a short test of all lamps. Interrupts are still off afterwards. */
void board_init(void);

static inline bool button_down(uint8_t pin) { return !(PIND & (1 << pin)); }

static inline void led3(bool on) {
    if (on) {
        PORTD &= (uint8_t)~(1 << PD7);
    } else {
        PORTD |= (1 << PD7);
    }
}

#endif
