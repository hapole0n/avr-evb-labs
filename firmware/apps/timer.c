/* timer.c: project 1, a timer for 5, 10, 35 or 42 minutes that counts up or down in steps of 250 ms.
 *
 * S1 start, pause, go on. S3 short: direction, long: next interval. S5 long: end.
 * The same from the terminal: s, k, 1 2 3 4, e. The messages are those of the class version.
 */
#include "../drivers/board.h"
#include "../drivers/display.h"
#include "../drivers/tick.h"
#include "../drivers/uart.h"
#include "../logic/debounce.h"
#include "../logic/glyph.h"
#include "../logic/stopwatch.h"

static stopwatch_t watch;
static button_t s1, s3, s5;
static uint8_t signals;    /* how many times LED3 still has to blink */
static uint16_t signal_ms; /* position in the present blink: 1 s on, 1 s off */

ISR(TIMER2_COMP_vect) { tick_isr(); }

static void show(void) {
    uint8_t minutes = stopwatch_minutes(&watch), sign = GLYPH_O;
    if (watch.state == RUNNING) sign = watch.down ? GLYPH_R : GLYPH_P;
    if (watch.state == PAUSED) sign = GLYPH_PAUSE;
    display_show(glyph_digit(minutes / 10), glyph_digit(minutes % 10), GLYPH_BLANK, sign);
}

static void print_time(void) {
    uint16_t seconds = watch.quarters / 4;
    print_number(seconds / 60, 1);
    PRINT("min ");
    print_number(seconds % 60, 1);
    PRINT_LINE("sek");
}

static void print_direction(void) {
    if (watch.down) {
        PRINT_LINE("do tylu");
    } else {
        PRINT_LINE("do przodu");
    }
}

static void print_setup(void) {
    PRINT("interwal: ");
    print_number(stopwatch_minutes(&watch), 1);
    PRINT(" min, kierunek: ");
    print_direction();
}

static void finish(const char *reason, uint8_t blinks) {
    watch.state = STOPPED;
    display_led(LED1, false);
    show();
    print_flash(reason);
    print_newline();
    PRINT("zmierzony czas: ");
    print_time();
    signals = blinks;
    signal_ms = 0;
}

static void start_or_pause(const char *source) {
    print_flash(source);
    run_state_t before = watch.state;
    stopwatch_start_or_pause(&watch);
    if (before == STOPPED) {
        display_led(LED2, false);
        PRINT(" - Start, ");
        print_setup();
    } else if (before == RUNNING) {
        PRINT(" - Pauza, czas: ");
        print_time();
    } else {
        PRINT_LINE(" - Dalej");
    }
}

static void turn(const char *source) {
    watch.down = !watch.down;
    print_flash(source);
    PRINT(" - Kierunek: ");
    print_direction();
}

static void end(const char *source) {
    print_flash(source);
    if (watch.state == STOPPED) {
        PRINT_LINE(" - nie ma pomiaru");
        return;
    }
    PRINT_LINE(" - Koniec pomiaru");
    finish(PSTR("pomiar zakonczony przyciskiem"), 1);
}

static void choose(const char *source, uint8_t interval) {
    print_flash(source);
    if (stopwatch_choose(&watch, interval)) {
        PRINT(" - wybrano ");
        print_setup();
    } else {
        PRINT_LINE(" - interwal mozna zmienic tylko w stopie");
    }
}

static void buttons_step(void) {
    if (button_step(&s1, button_down(S1)) == BUTTON_PRESSED) start_or_pause(PSTR("S1"));
    button_event_t e = button_step(&s3, button_down(S3));
    if (e == BUTTON_SHORT) turn(PSTR("S3"));
    if (e == BUTTON_LONG) choose(PSTR("S3 dlugo"), (watch.interval + 1) % INTERVALS);
    e = button_step(&s5, button_down(S5));
    if (e == BUTTON_LONG) end(PSTR("S5"));
    if (e == BUTTON_SHORT) PRINT_LINE("S5 - trzeba przytrzymac 1 s");
}

static void terminal_step(void) {
    char c;
    if (!uart_get(&c)) return;
    static const char source[] FLASH = "terminal";
    if (c >= '1' && c <= '4') choose(source, (uint8_t)(c - '1'));
    if (c == 's') start_or_pause(source);
    if (c == 'k') turn(source);
    if (c == 'e') end(source);
}

static void time_step(void) {
    stopwatch_event_t e = stopwatch_step_ms(&watch);
    if (!e.quarter) return;
    display_led(LED1, e.second);
    if (e.second) print_time();
    if (e.minute) display_led(LED2, !(display_leds & LED2));
    if (e.finish == REACHED_MAXIMUM) finish(PSTR("Koniec pomiaru - osiagnieto maksimum"), 3);
    if (e.finish == REACHED_ZERO) finish(PSTR("Koniec pomiaru - osiagnieto minimum"), 5);
}

static void signal_step(void) {
    led3(signal_ms < 1000);
    if (++signal_ms < 2000) return;
    signal_ms = 0;
    if (--signals) return;
    PRINT("gotowy do kolejnego pomiaru, ");
    print_setup();
}

int main(void) {
    board_init();
    uart_init();
    show();
    tick_init();
    sei();
    PRINT_LINE(" 5min ");
    PRINT_LINE("timer / synchronizator - zadanie projektowe nr 1");
    PRINT_LINE("S1 - start/pauza, S3 - kierunek, S3 dlugo - interwal, S5 dlugo - koniec");
    PRINT_LINE("terminal: 1=5min 2=10min 3=35min 4=42min s=start/pauza k=kierunek e=koniec");
    print_setup();

    uint32_t done = tick_now();
    for (;;) {
        if (!signals) terminal_step(); /* during the end signal the commands wait in the buffer */
        if (tick_now() == done) continue;
        done++; /* every millisecond is worked off, also when the program was late */
        if (signals) {
            signal_step();
        } else {
            buttons_step();
            time_step();
        }
        show();
    }
}
