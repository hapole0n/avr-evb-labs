/* counter.h: the nine set-ups of the counter (project 3) and its arithmetic. */
#ifndef COUNTER_H
#define COUNTER_H

#include <stdbool.h>
#include <stdint.h>

#define SETUPS 9
#define VARIANTS 3

typedef enum { FREQUENCY, EVENTS, PERIOD } measurement_t;

/* Row 0 to 8 stands for F G H L M N T U V. Three rows belong to each kind of measurement. */
static inline measurement_t setup_kind(int8_t row) { return (measurement_t)(row / VARIANTS); }
char setup_key(int8_t row);
uint8_t setup_value(int8_t row); /* gate in seconds or clock in MHz */
int8_t setup_find(char key);     /* -1 when no row has this key */
int8_t setup_next_kind(int8_t row);
int8_t setup_next_variant(int8_t row);

/* A 16 bit counter with its overflows as one 32 bit number. `flag` says that an overflow has happened but its
 * interrupt has not run yet. It belongs to this reading only when the low part is still small. */
uint32_t join_count(uint16_t overflows, uint16_t low, bool flag);

#endif
