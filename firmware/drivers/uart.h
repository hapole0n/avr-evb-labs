/* uart.h: serial port, 9600 bit/s, 8 data bits, no parity. Both directions go through a ring buffer and an
 * interrupt, so the program neither waits for a character to leave nor loses one that arrives. */
#ifndef UART_H
#define UART_H

#include "board.h"
#include "../logic/flash.h"

void uart_init(void);
bool uart_get(char *c); /* false when nothing has arrived */
void uart_discard(void);
void uart_flush(void); /* waits until the last character has left the buffer */

void print_char(char c); /* waits only when the buffer is full */
void print_flash(const char *text);
void print_text(const char *text);
void print_number(uint32_t number, uint8_t min_digits); /* zeros in front up to min_digits */
void print_padded(uint8_t number);                      /* two places, a space in front */
void print_fraction(uint32_t whole, uint32_t part, uint8_t places);
void print_newline(void);

#define PRINT(text) print_flash(PSTR(text))
#define PRINT_LINE(text) print_flash(PSTR(text "\n\r"))

#endif
