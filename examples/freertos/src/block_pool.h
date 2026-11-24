#ifndef BLOCK_POOL_H
#define BLOCK_POOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/* A pool of equal blocks that tasks borrow and give back, with no malloc and no
   free. The free blocks wait in a queue as pointers, so a task that finds the pool
   empty blocks, with a time out, and the kernel wakes the waiting task of the
   highest priority when a block comes back. */

typedef struct {
    TaskHandle_t owner; /* the task that holds the block, NULL when it is free */
} block_info_t;

typedef struct {
    uint8_t *storage;
    block_info_t *info;
    size_t block_size;
    size_t count;
    QueueHandle_t free_blocks;
    UBaseType_t in_use;
    UBaseType_t most_in_use;
    uint32_t bad_frees;
} block_pool_t;

/* The caller provides count blocks of block_size bytes in storage and count entries
   in info. */
void block_pool_init(block_pool_t *pool, void *storage, block_info_t *info,
                     size_t block_size, size_t count);

/* A block, or NULL when none came back within the time out. A time out of 0 never
   blocks. */
void *block_pool_alloc(block_pool_t *pool, TickType_t timeout);

/* False, and the block stays as it was, when the pointer is not the start of a
   block of this pool or when the block is already free. */
bool block_pool_free(block_pool_t *pool, void *block);

#endif
