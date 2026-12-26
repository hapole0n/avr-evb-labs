/* store.h: the chosen set-up of the counter in EEPROM. Same two bytes as the class version: 0xA5 and the row. */
#ifndef STORE_H
#define STORE_H

#include <avr/eeprom.h>

#define STORE_MARK 0xA5

static inline void store_write(uint8_t row) {
    eeprom_update_byte((uint8_t *)1, row);
    eeprom_update_byte((uint8_t *)0, STORE_MARK);
}

static inline uint8_t store_read(void) { /* 0xFF when nothing was stored */
    return eeprom_read_byte((const uint8_t *)0) == STORE_MARK ? eeprom_read_byte((const uint8_t *)1) : 0xFF;
}

#endif
