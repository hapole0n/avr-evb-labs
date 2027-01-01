/* evb.c: the EvB 4.3 board around simavr, as a small shared library for Python (sim/evbsim/board.py).
 *
 * It loads an Intel hex file into a simulated ATmega32 at 16 MHz and gives the outside world of the board:
 * a trace of ports B, C and D and of every interrupt with its clock cycle, a serial terminal, the
 * potentiometer inputs, and a square wave generator on the f/L/T input (pins T1 and ICP1 together).
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <simavr/avr_adc.h>
#include <simavr/avr_eeprom.h>
#include <simavr/avr_ioport.h>
#include <simavr/avr_uart.h>
#include <simavr/sim_avr.h>
#include <simavr/sim_hex.h>
#include <simavr/sim_interrupts.h>

#define F_CPU 16000000UL
#define HW_RX_DEPTH 3             /* two bytes of buffer and the shift register, as in the data sheet */

typedef struct {
    uint64_t cycle;
    uint8_t kind; /* 'B', 'C', 'D' new value of a port, 'I' interrupt starts, 'i' interrupt ends, 'T' byte sent */
    uint8_t value;
} event_t;

typedef struct {
    avr_t *avr;
    avr_uart_t *uart;
    event_t *events;
    size_t count, room;
    uint32_t dropped;
    int trace;
    double half, next; /* generator: half a period and the next edge, in cycles */
    int level;
} evb_t;

static void quiet(avr_t *avr, const int level, const char *format, va_list ap) {
    (void)avr, (void)level, (void)format, (void)ap;
}

static void push(evb_t *b, uint8_t kind, uint8_t value) {
    if (b->count == b->room) {
        b->room = b->room ? b->room * 2 : 4096;
        b->events = realloc(b->events, b->room * sizeof *b->events);
    }
    b->events[b->count++] = (event_t){b->avr->cycle, kind, value};
}

static void on_port(struct avr_irq_t *irq, uint32_t value, void *param) {
    evb_t *b = param;
    if (b->trace) push(b, "BCD"[irq->irq], (uint8_t)value);
}

static void on_interrupt(struct avr_irq_t *irq, uint32_t value, void *param) {
    (void)irq;
    evb_t *b = param;
    static uint8_t last; /* the board runs one interrupt at a time */
    if (!(b->trace & 2)) return;
    if (value) {
        last = (uint8_t)value;
        push(b, 'I', last);
    } else {
        push(b, 'i', last);
    }
}

static void on_byte(struct avr_irq_t *irq, uint32_t value, void *param) {
    (void)irq;
    push(param, 'T', (uint8_t)value);
}

static void pin(evb_t *b, char port, int bit, int level) {
    avr_raise_irq(avr_io_getirq(b->avr, AVR_IOCTL_IOPORT_GETIRQ(port), bit), level);
}

/* A level on the input f/L/T, which goes to T1 (PB1) and to ICP1 (PD6).
 * simavr 1.6 goes on counting edges of T1 after the program has stopped timer 1, the chip does not. So the edge
 * is kept away from T1 while the clock of the timer is switched off (bits CS12..CS10 of TCCR1B). */
#define TCCR1B_ADDRESS 0x4E

static void signal_input(evb_t *b, int level) {
    if (b->avr->data[TCCR1B_ADDRESS] & 7) pin(b, 'B', 1, level);
    pin(b, 'D', 6, level);
}

static avr_cycle_count_t generator(avr_t *avr, avr_cycle_count_t when, void *param) {
    evb_t *b = param;
    (void)avr, (void)when;
    b->level = !b->level;
    signal_input(b, b->level);
    b->next += b->half;
    return (avr_cycle_count_t)b->next;
}

evb_t *evb_new(const char *hex_path) {
    ihex_chunk_p chunk = NULL;
    int n = read_ihex_chunks(hex_path, &chunk);
    if (n <= 0) return NULL;
    evb_t *b = calloc(1, sizeof *b);
    avr_global_logger_set(quiet);
    b->avr = avr_make_mcu_by_name("atmega32");
    avr_init(b->avr);
    b->avr->frequency = F_CPU;
    b->avr->vcc = b->avr->avcc = b->avr->aref = 5000;
    for (int i = 0; i < n; i++) {
        if (chunk[i].baseaddr < b->avr->flashend) avr_loadcode(b->avr, chunk[i].data, chunk[i].size, chunk[i].baseaddr);
    }
    b->avr->codeend = b->avr->flashend;
    for (int i = 0; i < 3; i++) {
        static const char *names[] = {"evb.portb", "evb.portc", "evb.portd"};
        avr_irq_t *irq = avr_alloc_irq(&b->avr->irq_pool, i, 1, &names[i]);
        avr_irq_register_notify(irq, on_port, b);
        avr_connect_irq(avr_io_getirq(b->avr, AVR_IOCTL_IOPORT_GETIRQ("BCD"[i]), IOPORT_IRQ_REG_PORT), irq);
    }
    avr_irq_register_notify(avr_get_interrupt_irq(b->avr, AVR_INT_ANY) + AVR_INT_IRQ_RUNNING, on_interrupt, b);
    avr_irq_register_notify(avr_io_getirq(b->avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_OUTPUT), on_byte, b);
    uint32_t flags = 0;
    avr_ioctl(b->avr, AVR_IOCTL_UART_SET_FLAGS('0'), &flags);
    for (avr_io_t *io = b->avr->io_port; io; io = io->next) {
        if (io->kind && !strcmp(io->kind, "uart")) b->uart = (avr_uart_t *)io;
    }
    pin(b, 'B', 1, 1);
    for (int i = 2; i < 7; i++) pin(b, 'D', i, 1); /* released buttons are pulled up */
    b->level = 1;
    b->trace = 1;
    return b;
}

void evb_free(evb_t *b) {
    avr_terminate(b->avr);
    free(b->events);
    free(b);
}

uint64_t evb_cycle(evb_t *b) { return b->avr->cycle; }

/* 0 ports off, 1 ports, 3 ports and interrupts. The terminal is always recorded. */
void evb_trace(evb_t *b, int what) { b->trace = what; }

/* Runs until the given cycle. Returns 0 when the program crashed or stopped. */
int evb_run(evb_t *b, uint64_t until) {
    while (b->avr->cycle < until) {
        /* UBRRH and UCSRC share one address on this chip (bit URSEL chooses). simavr 1.6 does not know that and
         * computes a wrong bit rate, so it is set here from UBRRL. All programs use UBRRH = 0 and 10 bits. */
        b->uart->cycles_per_byte = 160u * (b->avr->data[b->uart->ubrrl.reg] + 1u);
        int state = avr_run(b->avr);
        if (state == cpu_Done || state == cpu_Crashed) return 0;
    }
    return 1;
}

/* Button on port D, pressed = 0. S5 (PD6) sits on the signal input. */
void evb_button(evb_t *b, int bit, int level) {
    if (bit == 6) {
        signal_input(b, level);
    } else {
        pin(b, 'D', bit, level);
    }
}

/* One byte arrives on the line now. It is lost when the hardware still holds three unread ones. */
int evb_receive(evb_t *b, uint8_t byte) {
    if (((b->uart->input.write - b->uart->input.read) & 63) >= HW_RX_DEPTH) {
        b->dropped++;
        return 0;
    }
    avr_raise_irq(avr_io_getirq(b->avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_INPUT), byte);
    return 1;
}

uint32_t evb_dropped(evb_t *b) { return b->dropped; }

void evb_adc(evb_t *b, int channel, int millivolts) {
    avr_raise_irq(avr_io_getirq(b->avr, AVR_IOCTL_ADC_GETIRQ, channel), millivolts);
}

/* Square wave on f/L/T. The period is given in clock cycles and may have a fraction, 0 switches it off. */
void evb_generator(evb_t *b, double period) {
    avr_cycle_timer_cancel(b->avr, generator, b);
    if (period <= 0) return;
    b->half = period / 2;
    b->next = (double)b->avr->cycle + b->half;
    avr_cycle_timer_register(b->avr, (avr_cycle_count_t)b->half, generator, b);
}

void evb_eeprom(evb_t *b, int write, int address, uint8_t *data, int size) {
    avr_eeprom_desc_t d = {.ee = data, .offset = (uint16_t)address, .size = (uint32_t)size};
    if (write) {
        avr_ioctl(b->avr, AVR_IOCTL_EEPROM_SET, &d);
    } else {
        d.ee = NULL; /* simavr hands out its own memory */
        avr_ioctl(b->avr, AVR_IOCTL_EEPROM_GET, &d);
        if (d.ee) memcpy(data, d.ee, size);
    }
}

int evb_ram(evb_t *b, int address) { return b->avr->data[address]; }

void evb_reset(evb_t *b) { avr_reset(b->avr); }

size_t evb_count(evb_t *b) { return b->count; }

const event_t *evb_events(evb_t *b) { return b->events; }
