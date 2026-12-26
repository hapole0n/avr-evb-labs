#include "counter.h"

#include "flash.h"

static const char keys[SETUPS] FLASH = {'F', 'G', 'H', 'L', 'M', 'N', 'T', 'U', 'V'};
static const uint8_t values[SETUPS] FLASH = {1, 2, 5, 10, 30, 60, 16, 8, 1};

char setup_key(int8_t row) { return (char)flash_byte(&keys[row]); }

uint8_t setup_value(int8_t row) { return flash_byte(&values[row]); }

int8_t setup_find(char key) {
    for (int8_t row = 0; row < SETUPS; row++) {
        if (setup_key(row) == key) return row;
    }
    return -1;
}

int8_t setup_next_kind(int8_t row) {
    if (row < 0) return EVENTS * VARIANTS; /* nothing chosen yet: L-10 */
    return (int8_t)((row / VARIANTS + 1) % 3 * VARIANTS);
}

int8_t setup_next_variant(int8_t row) { return (int8_t)(row / VARIANTS * VARIANTS + (row + 1) % VARIANTS); }

uint32_t join_count(uint16_t overflows, uint16_t low, bool flag) {
    if (flag && low < 0x8000u) overflows++;
    return ((uint32_t)overflows << 16) | low;
}
