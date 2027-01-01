/* recorder.c: project 2, a voltage recorder that is set up from the terminal.
 *
 * It waits for a capital B, asks for the number of series, the channels and the time between the samples (each
 * question again until the answer is allowed), then samples, prints and goes back to waiting.
 * The messages are those of the class version. There are no floating point numbers.
 */
#include "../drivers/adc.h"
#include "../drivers/board.h"
#include "../drivers/display.h"
#include "../drivers/tick.h"
#include "../drivers/uart.h"
#include "../logic/glyph.h"
#include "../logic/recorder.h"

#define SILENCE_MS 3000u /* a line without Enter is taken after this time */

static recorder_settings_t settings;
static char line[LINE_SIZE];

ISR(TIMER2_COMP_vect) { tick_isr(); }

static void show_dashes(void) { display_show(GLYPH_DASH, GLYPH_DASH, GLYPH_DASH, GLYPH_DASH); }

static void show_question(uint8_t n) { display_show(GLYPH_BLANK, GLYPH_BLANK, GLYPH_BLANK, glyph_digit(n)); }

static void print_waiting(void) { PRINT_LINE("tryb oczekiwania - wyslij duza litere B, aby uruchomic rejestrator"); }

static void read_line(void) {
    uint8_t length = 0;
    uint32_t last = tick_now();
    for (;;) {
        char c;
        if (!uart_get(&c)) {
            if (length && tick_now() - last >= SILENCE_MS) break;
            continue;
        }
        last = tick_now();
        if (c == '\r' || c == '\n') {
            if (length) break; /* an empty line, or the second character of CR LF, is skipped */
        } else if (c == 8 || c == 127) {
            if (length) {
                length--;
                PRINT("\b \b");
            }
        } else if (length < LINE_SIZE - 1) {
            line[length++] = c;
            print_char(c);
        }
    }
    line[length] = 0;
    print_newline();
}

static void refuse(const char *hint) {
    PRINT("      blad: \"");
    print_text(line);
    PRINT("\" - ");
    print_flash(hint);
    print_newline();
}

static void ask_repeats(void) {
    show_question(1);
    for (;;) {
        PRINT("[1/3] liczba powtorzen serii pomiarow (3-11): ");
        read_line();
        int16_t n = parse_number(line);
        if (n >= 3 && n <= 11) {
            settings.repeats = (uint8_t)n;
            return;
        }
        refuse(PSTR("wpisz liczbe calkowita od 3 do 11"));
    }
}

static void ask_channels(void) {
    show_question(2);
    for (;;) {
        PRINT("[2/3] seria kanalow 0, 1, 3, 7 - najwyzej 9 (np. 1, 3, 1, 3, 0, 7): ");
        read_line();
        switch (parse_channels(line, &settings)) {
        case CHANNELS_OK: return;
        case BAD_CHARACTER: refuse(PSTR("niedozwolony znak, kanaly oddzielaj przecinkiem albo spacja")); break;
        case BAD_CHANNEL: refuse(PSTR("dozwolone sa tylko kanaly 0, 1, 3 i 7")); break;
        case NO_CHANNEL: refuse(PSTR("pusta seria, wpisz co najmniej 1 kanal")); break;
        case TOO_MANY: refuse(PSTR("za dluga seria, najwyzej 9 kanalow")); break;
        }
    }
}

static void ask_spacing(void) {
    show_question(3);
    for (;;) {
        PRINT("[3/3] czas miedzy pomiarami w sekundach (2-4 co 0.25, np. 2.25): ");
        read_line();
        int32_t ms = parse_milliseconds(line);
        if (ms >= 2000 && ms <= 4000 && ms % 250 == 0) {
            settings.spacing_ms = (uint16_t)ms;
            return;
        }
        refuse(PSTR("wpisz czas od 2 do 4 s co 0,25 s (np. 2, 2.25, 3.5)"));
    }
}

static void print_settings(void) {
    PRINT("ustawienia: powtorzenia ");
    print_number(settings.repeats, 1);
    PRINT(" | kanaly ");
    for (uint8_t i = 0; i < settings.channel_count; i++) {
        if (i) print_char(',');
        print_number(settings.channels[i], 1);
    }
    PRINT(" | odstep ");
    print_fraction(settings.spacing_ms / 1000, settings.spacing_ms % 1000 / 10, 2);
    PRINT(" s | liczba pomiarow ");
    print_number(settings.repeats * settings.channel_count, 1);
    print_newline();
}

static void sample(uint8_t number, uint8_t series, uint8_t channel) {
    uint16_t millivolts = adc_to_millivolts(adc_read(channel));
    uint32_t at = tick_now();
    PRINT("nr ");
    print_padded(number);
    PRINT(" | seria ");
    print_padded(series);
    PRINT(" | kanal ");
    print_number(channel, 1);
    PRINT(" | U = ");
    print_fraction(millivolts / 1000, millivolts % 1000, 3);
    PRINT(" V | t = ");
    print_fraction(at / 1000, at % 1000, 3);
    PRINT_LINE(" s");
}

static void record(void) {
    uint8_t number = 0;
    uint32_t due = 0; /* counted from the start, so printing does not shift the samples */
    PRINT_LINE("start rejestracji - czas t liczony od tej chwili");
    uart_flush();
    tick_restart();
    for (uint8_t series = 1; series <= settings.repeats; series++) {
        for (uint8_t i = 0; i < settings.channel_count; i++) {
            while (tick_now() < due) uart_discard();
            due += settings.spacing_ms;
            display_show(glyph_digit(series / 10), glyph_digit(series % 10), GLYPH_DASH, glyph_digit(i + 1));
            sample(++number, series, settings.channels[i]);
        }
    }
    PRINT("koniec rejestracji (liczba pomiarow: ");
    print_number(number, 1);
    PRINT_LINE(")");
    PRINT_LINE("ponowne przejscie w tryb oczekiwania na kolejne uruchomienie rejestracji");
    show_dashes();
    uart_discard();
    print_waiting();
}

int main(void) {
    board_init();
    uart_init();
    adc_init();
    show_dashes();
    tick_init();
    sei();
    PRINT_LINE("rejestrator napiecia - zadanie projektowe nr 2");
    print_waiting();
    for (;;) {
        char c;
        if (!uart_get(&c) || c == '\r' || c == '\n') continue;
        if (c == 'B') {
            PRINT_LINE("odebrano B - start rejestratora");
            PRINT_LINE("konfiguracja rejestratora - kazda wartosc zatwierdz klawiszem enter");
            ask_repeats();
            ask_channels();
            ask_spacing();
            print_settings();
            record();
        } else if (c == 'b') {
            PRINT_LINE("odebrano male b - start tylko duza litera B");
        } else {
            PRINT_LINE("nieznany znak - wyslij duza litere B");
        }
    }
}
