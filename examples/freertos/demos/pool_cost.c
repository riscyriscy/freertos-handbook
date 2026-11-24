#include "FreeRTOS.h"
#include "task.h"

#include <string.h>

#include "block_pool.h"
#include "rt.h"
#include "rt_cyc.h"

/* What a pool costs and what it refuses. Part 1 times a take and a give, and the
   clearing of a block, which the pool does not do. Part 2 shows a task that waits
   for a block until another task gives one back, and the checks of
   block_pool_free. Part 3 sends requests of different sizes to the smallest of two
   pools that holds them. */

#define SMALL_SIZE  256u
#define SMALL_COUNT 8u
#define LARGE_SIZE  2048u
#define LARGE_COUNT 2u

static uint8_t small_storage[SMALL_COUNT * SMALL_SIZE] __attribute__((aligned(8)));
static uint8_t large_storage[LARGE_COUNT * LARGE_SIZE] __attribute__((aligned(8)));
static block_info_t small_info[SMALL_COUNT];
static block_info_t large_info[LARGE_COUNT];
static block_pool_t small_pool;
static block_pool_t large_pool;
static uint8_t scratch[32768] __attribute__((aligned(8)));

static uint32_t ms_since(TickType_t start)
{
    return (uint32_t)(xTaskGetTickCount() - start) * 1000u / configTICK_RATE_HZ;
}

static void part_cost(void)
{
    uint32_t best = 0xFFFFFFFFu;
    for (unsigned run = 0; run < 5u; run++) {
        uint32_t start = rt_cyc_now();
        for (unsigned i = 0; i < 16u; i++) {
            void *block = block_pool_alloc(&small_pool, 0);
            (void)block_pool_free(&small_pool, block);
        }
        uint32_t cycles = rt_cyc_since(start) / 16u;
        if (cycles < best) {
            best = cycles;
        }
    }
    rt_say_u32("cycles for one take and one give", best);
    void *(*volatile clear)(void *, int, size_t) = memset;
    const size_t sizes[3] = {1024u, 4096u, 32768u};
    const char *const labels[3] = {"microseconds to clear 1024 bytes",
                                   "microseconds to clear 4096 bytes",
                                   "microseconds to clear 32768 bytes"};
    for (unsigned i = 0; i < 3u; i++) {
        uint32_t start = rt_now_us();
        (void)clear(scratch, 0, sizes[i]);
        rt_say_u32(labels[i], rt_now_us() - start);
    }
}

static void waiter_task(void *arg)
{
    (void)arg;
    TickType_t asked = xTaskGetTickCount();
    void *block = block_pool_alloc(&large_pool, pdMS_TO_TICKS(100));
    rt_say_u32("waiter got a block after milliseconds", ms_since(asked));
    (void)block_pool_free(&large_pool, block);
    vTaskDelete(NULL);
}

static void part_wait_and_misuse(void)
{
    void *first = block_pool_alloc(&large_pool, 0);
    void *second = block_pool_alloc(&large_pool, 0);
    void *third = block_pool_alloc(&large_pool, 0);
    rt_say_u32("third block with no wait, got one", third != NULL);
    TickType_t asked = xTaskGetTickCount();
    third = block_pool_alloc(&large_pool, pdMS_TO_TICKS(10));
    rt_say_u32("third block with a time out of 10 ms, got one", third != NULL);
    rt_say_u32("  milliseconds that the call took", ms_since(asked));
    (void)xTaskCreate(waiter_task, "waiter", configMINIMAL_STACK_SIZE, NULL, 3,
                      NULL);
    vTaskDelay(pdMS_TO_TICKS(5));
    (void)block_pool_free(&large_pool, first);
    vTaskDelay(pdMS_TO_TICKS(2));
    rt_say_u32("free of a block that was taken, accepted",
               block_pool_free(&large_pool, second));
    rt_say_u32("free of the same block again, accepted",
               block_pool_free(&large_pool, second));
    rt_say_u32("free of an address inside a block, accepted",
               block_pool_free(&large_pool, (uint8_t *)first + 1));
    rt_say_u32("free of an address outside the pool, accepted",
               block_pool_free(&large_pool, &first));
    rt_say_u32("free of NULL, accepted", block_pool_free(&large_pool, NULL));
    rt_say_u32("frees that were refused", large_pool.bad_frees);
}

static void request(size_t bytes)
{
    block_pool_t *pool = (bytes <= SMALL_SIZE) ? &small_pool : &large_pool;
    void *block = (bytes <= LARGE_SIZE) ? block_pool_alloc(pool, 0) : NULL;
    if (block == NULL) {
        rt_say_u32("request of this many bytes cannot be served", (uint32_t)bytes);
        return;
    }
    rt_say_u32("request of this many bytes", (uint32_t)bytes);
    rt_say_u32("  block size of the class", (uint32_t)pool->block_size);
    rt_say_u32("  bytes reserved and not used",
               (uint32_t)(pool->block_size - bytes));
    (void)block_pool_free(pool, block);
}

static void driver_task(void *arg)
{
    (void)arg;
    part_cost();
    part_wait_and_misuse();
    const size_t requests[] = {64u, 200u, 256u, 257u, 1500u, 2048u, 2049u};
    for (unsigned i = 0; i < sizeof requests / sizeof requests[0]; i++) {
        request(requests[i]);
    }
    rt_finish(0);
}

int main(void)
{
    block_pool_init(&small_pool, small_storage, small_info, SMALL_SIZE,
                    SMALL_COUNT);
    block_pool_init(&large_pool, large_storage, large_info, LARGE_SIZE,
                    LARGE_COUNT);
    (void)xTaskCreate(driver_task, "driver", 2u * configMINIMAL_STACK_SIZE, NULL, 2,
                      NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
