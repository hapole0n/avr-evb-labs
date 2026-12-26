/* recorder.h: reading the settings of the voltage recorder (project 2) and the arithmetic of its samples. */
#ifndef RECORDER_H
#define RECORDER_H

#include <stdint.h>

#define MAX_CHANNELS 9u
#define LINE_SIZE 41u /* 40 characters and the end */

typedef enum { CHANNELS_OK, BAD_CHARACTER, BAD_CHANNEL, NO_CHANNEL, TOO_MANY } channels_result_t;

typedef struct {
    uint8_t repeats;                /* 3 to 11 */
    uint8_t channels[MAX_CHANNELS]; /* each 0, 1, 3 or 7, in any order */
    uint8_t channel_count;          /* 1 to 9 */
    uint16_t spacing_ms;            /* 2000 to 4000 in steps of 250 */
} recorder_settings_t;

/* A whole number with spaces around it, -1 for anything else, 10000 for more than four digits. */
int16_t parse_number(const char *line);
/* Seconds with a point or a comma, "2.25" -> 2250. -1 for anything else. */
int32_t parse_milliseconds(const char *line);
channels_result_t parse_channels(const char *line, recorder_settings_t *s);

/* Result of the 10 bit converter (reference 5 V) in millivolts, integers only. */
uint16_t adc_to_millivolts(uint16_t raw);

#endif
