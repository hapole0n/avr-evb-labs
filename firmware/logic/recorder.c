#include "recorder.h"

#include <stdbool.h>

static bool is_digit(char c) { return c >= '0' && c <= '9'; }

static const char *skip_spaces(const char *p) {
    while (*p == ' ') p++;
    return p;
}

int16_t parse_number(const char *line) {
    const char *p = skip_spaces(line);
    int16_t number = 0;
    uint8_t digits = 0;
    for (; is_digit(*p); p++, digits++) {
        if (digits < 4) number = number * 10 + (*p - '0');
    }
    if (digits == 0 || *skip_spaces(p) != 0) return -1;
    return digits > 4 ? 10000 : number;
}

int32_t parse_milliseconds(const char *line) {
    const char *p = skip_spaces(line);
    int32_t ms = 0;
    uint8_t whole = 0, part = 0;
    for (; is_digit(*p); p++, whole++) {
        if (whole < 3) ms = ms * 10 + (*p - '0');
    }
    if (*p == '.' || *p == ',') {
        for (p++; is_digit(*p); p++, part++) {
            if (part < 3) {
                ms = ms * 10 + (*p - '0');
            } else if (*p != '0') {
                return -1; /* finer than a millisecond */
            }
        }
    }
    if (whole + part == 0) return -1;
    for (uint8_t i = part; i < 3; i++) ms *= 10;
    p = skip_spaces(p);
    if (*p == 's') p++;
    return *skip_spaces(p) == 0 ? ms : -1;
}

channels_result_t parse_channels(const char *line, recorder_settings_t *s) {
    uint8_t found[MAX_CHANNELS], count = 0;
    bool after_digit = false;
    for (const char *p = line; *p; p++) {
        if (is_digit(*p)) {
            if (after_digit || (*p != '0' && *p != '1' && *p != '3' && *p != '7')) return BAD_CHANNEL;
            if (count < MAX_CHANNELS) found[count] = (uint8_t)(*p - '0');
            count++;
        } else if (*p != ' ' && *p != ',') {
            return BAD_CHARACTER;
        }
        after_digit = is_digit(*p);
    }
    if (count == 0) return NO_CHANNEL;
    if (count > MAX_CHANNELS) return TOO_MANY;
    for (uint8_t i = 0; i < count; i++) s->channels[i] = found[i];
    s->channel_count = count;
    return CHANNELS_OK;
}

uint16_t adc_to_millivolts(uint16_t raw) { return (uint16_t)((uint32_t)raw * 5000u / 1024u); }
