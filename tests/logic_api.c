/* Flat functions around firmware/logic for ctypes. Compiled by tests/test_logic.py on the PC. */
#include "../firmware/logic/counter.h"
#include "../firmware/logic/debounce.h"
#include "../firmware/logic/glyph.h"
#include "../firmware/logic/recorder.h"
#include "../firmware/logic/ring.h"
#include "../firmware/logic/stopwatch.h"

static recorder_settings_t settings;
static button_t button;
static stopwatch_t watch;
static ring_t ring;

int api_number(const char *s) { return parse_number(s); }
int api_ms(const char *s) { return parse_milliseconds(s); }
int api_channels(const char *s, uint8_t *out) {
    channels_result_t r = parse_channels(s, &settings);
    if (r != CHANNELS_OK) return -(int)r;
    for (int i = 0; i < settings.channel_count; i++) out[i] = settings.channels[i];
    return settings.channel_count;
}
int api_mv(int raw) { return adc_to_millivolts((uint16_t)raw); }
int api_glyph(int d) { return glyph_digit((uint8_t)d); }
uint32_t api_join(int overflows, int low, int flag) { return join_count((uint16_t)overflows, (uint16_t)low, flag); }
int api_find(char key) { return setup_find(key); }
int api_next(int row, int what) { return what ? setup_next_kind((int8_t)row) : setup_next_variant((int8_t)row); }
int api_value(int row) { return setup_value((int8_t)row); }

void api_button_reset(void) { button = (button_t){0}; }
int api_button(int down) { return button_step(&button, down); }

void api_watch_reset(int down, int interval) { watch = (stopwatch_t){.down = down, .interval = (uint8_t)interval}; }
void api_watch_toggle(void) { stopwatch_start_or_pause(&watch); }
void api_watch_turn(void) { watch.down = !watch.down; }
int api_watch_state(void) { return watch.state; }
int api_watch_run(int ms) { /* returns the measured quarters */
    while (ms--) stopwatch_step_ms(&watch);
    return watch.quarters;
}
int api_watch_choose(int i) { return stopwatch_choose(&watch, (uint8_t)i); }

int api_ring_put(int byte) { return ring_put(&ring, (uint8_t)byte); }
int api_ring_get(void) {
    uint8_t byte;
    return ring_get(&ring, &byte) ? byte : -1;
}
