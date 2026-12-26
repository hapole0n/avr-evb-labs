/* adc.h: the 10 bit converter with the supply voltage (AVcc, 5 V) as its reference. */
#ifndef ADC_H
#define ADC_H

#include "board.h"

void adc_init(void);
uint16_t adc_read(uint8_t channel); /* about 0.1 ms */

#endif
