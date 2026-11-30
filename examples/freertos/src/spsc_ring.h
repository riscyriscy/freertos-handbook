#ifndef SPSC_RING_H
#define SPSC_RING_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

/* A ring of 32-bit items with one producer and one consumer and no lock. The producer
   writes only head and the consumer writes only tail. Both are free-running counts, so
   head - tail is the number of items in the ring even after the counts wrap. The size
   must be a power of two. The release store publishes the item before the new count,
   and the acquire load reads the count before the item. On an Armv7-M core (Cortex-M3,
   M4, M7) each one is a plain load or store and a dmb. On an Armv8-M core (Cortex-M33)
   the acquire load is lda and the release store is stl, with no separate dmb. */

#define SPSC_SIZE 8u

typedef struct {
    uint32_t item[SPSC_SIZE];
    _Atomic uint32_t head; /* written by the producer only */
    _Atomic uint32_t tail; /* written by the consumer only */
} spsc_ring_t;

/* Producer side. Returns false when the ring is full and the item was not stored. */
static inline bool spsc_push(spsc_ring_t *r, uint32_t value)
{
    uint32_t head = atomic_load_explicit(&r->head, memory_order_relaxed);
    uint32_t tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    if ((head - tail) == SPSC_SIZE) {
        return false;
    }
    r->item[head % SPSC_SIZE] = value;
    atomic_store_explicit(&r->head, head + 1u, memory_order_release);
    return true;
}

/* Consumer side. Returns false when the ring is empty. */
static inline bool spsc_pop(spsc_ring_t *r, uint32_t *value)
{
    uint32_t tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    uint32_t head = atomic_load_explicit(&r->head, memory_order_acquire);
    if (head == tail) {
        return false;
    }
    *value = r->item[tail % SPSC_SIZE];
    atomic_store_explicit(&r->tail, tail + 1u, memory_order_release);
    return true;
}

#endif
