/* ring.h: byte queue between one writer and one reader, for example an interrupt and the main loop.
 *
 * Head is written only by the writer and tail only by the reader, both are one byte, so an AVR reads and
 * writes them in one instruction and no interrupt has to be switched off. The size is a power of two up to
 * 128 and one place stays empty.
 */
#ifndef RING_H
#define RING_H

#include <stdbool.h>
#include <stdint.h>

#define RING_SIZE 64u
#define RING_MASK (RING_SIZE - 1u)

typedef struct {
    volatile uint8_t head, tail;
    uint8_t data[RING_SIZE];
} ring_t;

static inline bool ring_put(ring_t *r, uint8_t byte) {
    uint8_t head = r->head, next = (uint8_t)((head + 1u) & RING_MASK);
    if (next == r->tail) return false; /* full: the new byte is refused, the old ones stay */
    r->data[head] = byte;
    r->head = next;
    return true;
}

static inline bool ring_get(ring_t *r, uint8_t *byte) {
    uint8_t tail = r->tail;
    if (tail == r->head) return false;
    *byte = r->data[tail];
    r->tail = (uint8_t)((tail + 1u) & RING_MASK);
    return true;
}

static inline bool ring_empty(const ring_t *r) { return r->head == r->tail; }

#endif
