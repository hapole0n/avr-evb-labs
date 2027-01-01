#include "board.h"

#include <util/delay.h>

#ifndef LAMP_TEST_MS
#define LAMP_TEST_MS 200
#endif

void board_init(void) {
    cli();
    /* The programs are loaded by a bootloader. It may leave the interrupt vectors in its own section and
     * peripherals switched on, so everything that shares a pin or an interrupt is put back. */
    GICR = (1 << IVCE);
    GICR = 0;
    TIMSK = 0;
    TCCR0 = TCCR1A = TCCR1B = TCCR2 = 0;
    SPCR = TWCR = ADCSRA = SFIOR = 0;
    /* JTAG holds PC2..PC5, which are segments here. JTD has to be written twice within four cycles. */
    uint8_t mcucsr = MCUCSR | (1 << JTD);
    MCUCSR = mcucsr;
    MCUCSR = mcucsr;

    PORTC = 0xFF;
    DDRC = 0xFF;
    PORTB = 0xFF;
    DDRB = 0xFC; /* PB1 is the input T1 */
    PORTD = 0xFF;
    DDRD = 0x80; /* only LED3, S5 must never be an output: it shorts the pin to ground */

    PORTB = (uint8_t)~LED1;
    _delay_ms(LAMP_TEST_MS);
    PORTB = (uint8_t)~(LED1 | LED2);
    _delay_ms(LAMP_TEST_MS);
    PORTC = 0x00;
    PORTB = (uint8_t)~(LED1 | LED2 | DIGITS);
    _delay_ms(LAMP_TEST_MS);
    led3(true);
    _delay_ms(LAMP_TEST_MS);
    PORTB = PORTC = PORTD = 0xFF;
}
