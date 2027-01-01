/* flash.h: constant tables stay in program memory on the AVR and are ordinary memory on a PC. */
#ifndef FLASH_H
#define FLASH_H

#include <stdint.h>

#ifdef __AVR__
#include <avr/pgmspace.h>
#define FLASH PROGMEM
#define flash_byte(address) pgm_read_byte(address)
#else
#define FLASH
#define PSTR(text) (text)
#define flash_byte(address) (*(const uint8_t *)(address))
#endif

#endif
