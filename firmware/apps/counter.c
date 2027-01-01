/* counter.c: project 3, a counter for frequency, events and period on the input f/L/T.
 *
 * Terminal: F G H frequency with a gate of 1, 2, 5 s; L M N events for 10, 30, 60 s; T U V period with a clock of
 * 16, 8, 1 MHz; S start, Z store the set-up. Buttons: S1 start, S2 store, S3 kind, S4 variant, S5 test pulses.
 * The messages are those of the class version.
 */
#include "../drivers/board.h"
#include "../drivers/display.h"
#include "../drivers/store.h"
#include "../drivers/t1.h"
#include "../drivers/tick.h"
#include "../drivers/uart.h"
#include "../logic/counter.h"
#include "../logic/debounce.h"
#include "../logic/glyph.h"

#define READINGS 10
#define NO_SIGNAL_MS 10000u

typedef enum { SETTING_UP, MEASURING, FINISHED } phase_t;

static phase_t phase;
static int8_t chosen = -1;
static bool unsaved;
static button_t s1, s2, s3, s4;

ISR(TIMER2_COMP_vect) {
    t1_isr(); /* first, so that the gate opens and closes at the same distance from the timer */
    tick_isr();
}

static void lamps(void) {
    bool blink = (tick_now() / 500) & 1;
    display_led(LED1, phase == MEASURING ? blink : true);
    display_led(LED2, phase == SETTING_UP ? blink : phase == MEASURING);
}

static void while_measuring(void) {
    lamps();
    uart_discard();
}

static void show_dashes(void) { display_show(GLYPH_DASH, GLYPH_DASH, GLYPH_DASH, GLYPH_DASH); }

static void show_code(void) {
    static const uint8_t letters[3] FLASH = {GLYPH_C, GLYPH_L, 0x81};
    uint8_t value = setup_value(chosen);
    display_show(flash_byte(&letters[setup_kind(chosen)]), GLYPH_DASH, glyph_digit(value / 10), glyph_digit(value % 10));
}

static void print_greeting(void) { PRINT_LINE("Inteligentny uklad licznikowy, oczekuje na instrukcje."); }

static void print_setup(int8_t row) {
    measurement_t kind = setup_kind(row);
    if (kind == FREQUENCY) PRINT("pomiar czestotliwosci, czas pomiaru ");
    if (kind == EVENTS) PRINT("liczenie zdarzen, czas pomiaru ");
    if (kind == PERIOD) PRINT("pomiar okresu, czestotliwosc sygnalu zegarowego ");
    print_number(setup_value(row), 1);
    if (kind == PERIOD) {
        PRINT(" MHz");
    } else {
        PRINT("s");
    }
}

static void print_code(int8_t row) {
    static const char letters[3] FLASH = {'C', 'L', 'O'};
    print_char(setup_key(row));
    PRINT(" (");
    print_char((char)flash_byte(&letters[setup_kind(row)]));
    print_char('-');
    print_number(setup_value(row), 2);
    print_char(')');
}

static void print_help(void) {
    PRINT("Niepoprawna instrukcja, przekaz znak z podanej listy:\n\r\n\rS - start pomiaru,\n\r");
    for (int8_t row = 0; row < SETUPS; row++) {
        if (row % VARIANTS == 0) print_newline();
        print_char(setup_key(row));
        PRINT(" - ");
        print_setup(row);
        PRINT_LINE(",");
    }
    PRINT("\n\rZ - zapis nowoustawionej konfiguracji w nieulotnej pamieci mikrokontrolera\n\r");
}

static void choose(int8_t row) {
    chosen = row;
    unsaved = true;
    phase = SETTING_UP;
    show_code();
    PRINT("Ustawiono konfiguracje ");
    print_code(row);
    PRINT(": ");
    print_setup(row);
    print_newline();
}

static void next_variant(void) {
    if (chosen < 0) {
        PRINT_LINE("Najpierw wybierz rodzaj pomiaru (uS3 albo instrukcja z terminala).");
        return;
    }
    choose(setup_next_variant(chosen));
}

static void save(void) {
    if (!unsaved) {
        PRINT_LINE("Zapisu nie dokonano poniewaz nie ustawiono nowej konfiguracji.");
        return;
    }
    store_write((uint8_t)chosen);
    unsaved = false;
    PRINT("Zapisano konfiguracje ");
    print_code(chosen);
    PRINT_LINE(" w nieulotnej pamieci mikrokontrolera (eeprom).");
}

static void restore(void) {
    uint8_t row = store_read();
    if (row >= SETUPS) return;
    chosen = (int8_t)row;
    PRINT("Konfiguracja z pamieci nieulotnej: ");
    print_code(chosen);
    PRINT(": ");
    print_setup(chosen);
    print_newline();
}

static void print_reading(uint8_t i, uint32_t n) {
    PRINT("Pomiar ");
    print_padded(i);
    PRINT(": N = ");
    print_number(n, 1);
}

static void measure_frequency(uint8_t gate_s) {
    uint32_t sum = 0, n;
    for (uint8_t i = 1; i <= READINGS; i++) {
        gate_start(gate_s);
        while (t1.state != GATE_IDLE) while_measuring();
        gate_read(&n);
        sum += n;
        uint32_t tenths = n * 10 / gate_s;
        print_reading(i, n);
        PRINT(" zmian w czasie ");
        print_number(gate_s, 1);
        PRINT(" s, f = ");
        print_fraction(tenths / 10, tenths % 10, 1);
        PRINT_LINE(" Hz");
    }
    uint32_t hundredths = sum * 10 / gate_s;
    PRINT("Srednia czestotliwosc z 10 pomiarow: f = ");
    print_fraction(hundredths / 100, hundredths % 100, 2);
    PRINT_LINE(" Hz");
}

static void count_events(uint8_t gate_s) {
    uint32_t n = 0;
    gate_start(gate_s);
    for (uint8_t second = 0; second < gate_s;) {
        while_measuring();
        uint8_t now = gate_read(&n);
        if (now == second) continue;
        second = now;
        PRINT("Czas pomiaru: ");
        print_padded(second);
        PRINT(" s, liczba zdarzen: ");
        print_number(n, 1);
        print_newline();
    }
    PRINT("Wynik: ");
    print_number(n, 1);
    PRINT(" zdarzen w czasie ");
    print_number(gate_s, 1);
    PRINT_LINE(" s");
}

static void measure_period(uint8_t mhz) {
    uint32_t sum = 0, n;
    period_start(mhz == 1 ? CLOCK_2MHZ : CLOCK_16MHZ);
    for (uint8_t i = 1; i <= READINGS; i++) {
        if (!period_read(&n, NO_SIGNAL_MS, while_measuring)) {
            PRINT_LINE("Brak sygnalu na wejsciu ICP1 (nozka 20) przez 10 s - pomiar przerwany.");
            return;
        }
        if (mhz != 16) n /= 2; /* 8 MHz is every second tick of 16 MHz, 1 MHz every second one of 2 MHz */
        sum += n;
        print_reading(i, n);
        PRINT(" okresow zegara ");
        print_number(mhz, 1);
        PRINT(" MHz, T = ");
        print_fraction(n / mhz, n % mhz * 1000 / mhz, 3);
        PRINT_LINE(" us");
    }
    uint32_t divisor = READINGS * mhz;
    PRINT("Sredni okres z 10 pomiarow: T = ");
    print_fraction(sum / divisor, sum % divisor * 1000 / divisor, 3);
    PRINT(" us (srednio N = ");
    print_fraction(sum / 10, sum % 10, 1);
    PRINT_LINE(")");
}

static void measure(void) {
    if (chosen < 0) {
        PRINT_LINE("Nie wybrano konfiguracji - wybierz ja instrukcja F..V albo mikrowylacznikami uS3, uS4.");
        return;
    }
    phase = MEASURING;
    show_code();
    PRINT("Rozpoczynam ");
    print_setup(chosen);
    PRINT_LINE(".");
    uint8_t value = setup_value(chosen);
    switch (setup_kind(chosen)) {
    case FREQUENCY: measure_frequency(value); break;
    case EVENTS: count_events(value); break;
    case PERIOD: measure_period(value); break;
    }
    t1_stop();
    PRINT_LINE("Pomiar zakonczony");
    phase = FINISHED;
    show_dashes();
    uart_discard();
    print_greeting();
}

static void terminal_step(void) {
    char c;
    if (!uart_get(&c) || c == '\r' || c == '\n') return;
    int8_t row = setup_find(c);
    if (row >= 0) {
        choose(row);
    } else if (c == 'S') {
        measure();
    } else if (c == 'Z') {
        save();
    } else {
        print_help();
    }
}

/* S5 needs no code: it sits on the measured line and makes the edges itself. */
static bool released(button_t *b, uint8_t pin) {
    button_event_t e = button_step(b, button_down(pin));
    return e == BUTTON_SHORT || e == BUTTON_LONG;
}

static void buttons_step(void) {
    if (released(&s1, S1)) measure();
    if (released(&s2, S2)) save();
    if (released(&s3, S3)) choose(setup_next_kind(chosen));
    if (released(&s4, S4)) next_variant();
}

int main(void) {
    board_init();
    uart_init();
    show_dashes();
    tick_init();
    sei();
    print_greeting();
    restore();
    uint32_t done = tick_now();
    for (;;) {
        terminal_step();
        lamps();
        if (tick_now() == done) continue;
        done = tick_now();
        buttons_step();
    }
}
