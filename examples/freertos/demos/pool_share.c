#include "FreeRTOS.h"
#include "task.h"

#include <string.h>

#include "block_pool.h"
#include "rt.h"

/* Three tasks each borrow a block of 4096 bytes for a few milliseconds, at
   different times, the way a task borrows a buffer for a transfer that waits for a
   slow device. The program is built for a pool of 3, 2 and 1 blocks. Each task
   fills its block with a tag before the wait and checks the tag after it, so that
   two tasks that held the same block would be caught. */

#ifndef POOL_BLOCKS
#define POOL_BLOCKS 2u
#endif
#define BLOCK_SIZE 4096u
#define RUN_MS     400u

typedef struct {
    const char *name;
    uint32_t period_ms;
    uint32_t offset_ms;
    uint32_t hold_ms;
    uint32_t cycles;
    uint32_t waits;
    uint32_t longest_wait_ms;
    uint32_t damaged;
} user_t;

static user_t users[] = {
    {"decode", 20u, 0u, 6u, 0u, 0u, 0u, 0u},
    {"report", 25u, 4u, 4u, 0u, 0u, 0u, 0u},
    {"update", 50u, 7u, 10u, 0u, 0u, 0u, 0u},
};
#define USERS (sizeof users / sizeof users[0])

static uint8_t storage[POOL_BLOCKS * BLOCK_SIZE] __attribute__((aligned(8)));
static block_info_t info[POOL_BLOCKS];
static block_pool_t pool;

static uint32_t ms_since(TickType_t start)
{
    return (uint32_t)(xTaskGetTickCount() - start) * 1000u / configTICK_RATE_HZ;
}

static void user_task(void *arg)
{
    user_t *user = arg;
    uint8_t tag = (uint8_t)user->name[0];
    vTaskDelay(pdMS_TO_TICKS(user->offset_ms));
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        TickType_t asked = xTaskGetTickCount();
        uint8_t *block = block_pool_alloc(&pool, pdMS_TO_TICKS(500));
        uint32_t waited = ms_since(asked);
        if (block != NULL) {
            user->cycles++;
            if (waited > 0u) {
                user->waits++;
            }
            if (waited > user->longest_wait_ms) {
                user->longest_wait_ms = waited;
            }
            memset(block, tag, BLOCK_SIZE);
            /* The slow device that the block is for. */
            vTaskDelay(pdMS_TO_TICKS(user->hold_ms));
            for (size_t i = 0; i < BLOCK_SIZE; i += 64u) {
                if (block[i] != tag) {
                    user->damaged++;
                }
            }
            (void)block_pool_free(&pool, block);
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(user->period_ms));
    }
}

static void show_owners(void)
{
    for (size_t i = 0; i < POOL_BLOCKS; i++) {
        TaskHandle_t owner = info[i].owner;
        rt_say_str("  block held by",
                   owner != NULL ? pcTaskGetName(owner) : "nobody");
    }
}

static void monitor_task(void *arg)
{
    (void)arg;
    rt_say_u32("bytes in the pool", POOL_BLOCKS * BLOCK_SIZE);
    rt_say_u32("bytes if each task had its own block", USERS * BLOCK_SIZE);
    vTaskDelay(pdMS_TO_TICKS(9));
    rt_say("blocks at 9 ms:");
    show_owners();
    vTaskDelay(pdMS_TO_TICKS(RUN_MS - 9u));
    for (size_t i = 0; i < USERS; i++) {
        rt_say_str("task", users[i].name);
        rt_say_u32("  uses of a block", users[i].cycles);
        rt_say_u32("  uses that had to wait", users[i].waits);
        rt_say_u32("  longest wait in milliseconds", users[i].longest_wait_ms);
        rt_say_u32("  blocks found damaged", users[i].damaged);
    }
    rt_say_u32("most blocks in use at one time", (uint32_t)pool.most_in_use);
    rt_say_u32("frees that were refused", pool.bad_frees);
    rt_finish(0);
}

int main(void)
{
    block_pool_init(&pool, storage, info, BLOCK_SIZE, POOL_BLOCKS);
    for (size_t i = 0; i < USERS; i++) {
        (void)xTaskCreate(user_task, users[i].name, configMINIMAL_STACK_SIZE,
                          &users[i], (UBaseType_t)(3u - i), NULL);
    }
    (void)xTaskCreate(monitor_task, "monitor", configMINIMAL_STACK_SIZE, NULL, 4,
                      NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
