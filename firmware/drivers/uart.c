#include "uart.h"

#include "../logic/ring.h"

#define BAUD_REGISTER (F_CPU / (16UL * 9600UL) - 1) /* 103, 0.16 percent too fast */

static ring_t received, waiting;

ISR(USART_RXC_vect) { ring_put(&received, UDR); }

ISR(USART_UDRE_vect) {
    uint8_t byte;
    if (ring_get(&waiting, &byte)) {
        UDR = byte;
    } else {
        UCSRB &= (uint8_t)~(1 << UDRIE);
    }
}

void uart_init(void) {
    UBRRH = 0;
    UBRRL = BAUD_REGISTER;
    UCSRC = (1 << URSEL) | (1 << UCSZ1) | (1 << UCSZ0);
    UCSRB = (1 << RXEN) | (1 << TXEN) | (1 << RXCIE);
}

bool uart_get(char *c) { return ring_get(&received, (uint8_t *)c); }

void uart_discard(void) {
    char c;
    while (uart_get(&c)) {}
}

void uart_flush(void) {
    while (!ring_empty(&waiting)) {}
}

void print_char(char c) {
    while (!ring_put(&waiting, (uint8_t)c)) {}
    UCSRB |= (1 << UDRIE); /* one instruction (sbi), safe against the interrupt */
}

void print_flash(const char *text) {
    for (char c; (c = (char)flash_byte(text)) != 0; text++) print_char(c);
}

void print_text(const char *text) {
    while (*text) print_char(*text++);
}

void print_number(uint32_t number, uint8_t min_digits) {
    char digits[10];
    uint8_t n = 0;
    do {
        digits[n++] = (char)('0' + number % 10);
        number /= 10;
    } while (number || n < min_digits);
    while (n) print_char(digits[--n]);
}

void print_padded(uint8_t number) {
    if (number < 10) print_char(' ');
    print_number(number, 1);
}

void print_fraction(uint32_t whole, uint32_t part, uint8_t places) {
    print_number(whole, 1);
    print_char('.');
    print_number(part, places);
}

void print_newline(void) { PRINT("\n\r"); }
