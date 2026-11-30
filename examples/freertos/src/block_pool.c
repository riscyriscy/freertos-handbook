#include "block_pool.h"

void block_pool_init(block_pool_t *pool, void *storage, block_info_t *info, size_t block_size,
                     size_t count)
{
    pool->storage = storage;
    pool->info = info;
    pool->block_size = block_size;
    pool->count = count;
    pool->in_use = 0;
    pool->most_in_use = 0;
    pool->bad_frees = 0;
    pool->free_blocks = xQueueCreate((UBaseType_t)count, sizeof(uint8_t *));
    for (size_t i = 0; i < count; i++) {
        uint8_t *block = &pool->storage[i * block_size];
        info[i].owner = NULL;
        (void)xQueueSend(pool->free_blocks, (const void *)&block, 0);
    }
}

/* The index of the block that starts at this address, or false for another one. */
static bool block_index(const block_pool_t *pool, const void *block, size_t *index)
{
    const uint8_t *address = block;
    if (address < pool->storage) {
        return false;
    }
    ptrdiff_t distance = address - pool->storage;
    size_t offset = (size_t)distance;
    if ((offset >= (pool->block_size * pool->count)) || ((offset % pool->block_size) != 0u)) {
        return false;
    }
    *index = offset / pool->block_size;
    return true;
}

void *block_pool_alloc(block_pool_t *pool, TickType_t timeout)
{
    uint8_t *block;
    if (xQueueReceive(pool->free_blocks, (void *)&block, timeout) != pdTRUE) {
        return NULL;
    }
    size_t index = 0;
    (void)block_index(pool, block, &index);
    taskENTER_CRITICAL();
    pool->info[index].owner = xTaskGetCurrentTaskHandle();
    pool->in_use++;
    if (pool->in_use > pool->most_in_use) {
        pool->most_in_use = pool->in_use;
    }
    taskEXIT_CRITICAL();
    return block;
}

bool block_pool_free(block_pool_t *pool, void *block)
{
    size_t index = 0;
    bool valid = block_index(pool, block, &index);
    taskENTER_CRITICAL();
    if (valid && (pool->info[index].owner != NULL)) {
        pool->info[index].owner = NULL;
        pool->in_use--;
    } else {
        valid = false;
        pool->bad_frees++;
    }
    taskEXIT_CRITICAL();
    if (valid) {
        (void)xQueueSend(pool->free_blocks, (const void *)&block, 0);
    }
    return valid;
}
