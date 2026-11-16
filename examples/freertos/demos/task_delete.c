#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* A task that deletes itself leaves its stack and its control block to the idle task. The program
   shows the heap and the number of tasks at each step, first for one worker, then for a loop that
   creates 20 workers without ever waiting, and then for the same loop with a wait of 1 tick. */

#define WORKER_STACK_WORDS 512u
#define WORKERS            20u

static volatile uint32_t malloc_failures;

void vApplicationMallocFailedHook(void)
{
    malloc_failures++;
}

static void worker(void *arg)
{
    (void)arg;
    vTaskDelete(NULL);
}

static void stats(const char *label)
{
    rt_say(label);
    rt_say_u32("  heap bytes free", (uint32_t)xPortGetFreeHeapSize());
    rt_say_u32("  tasks, uxTaskGetNumberOfTasks", (uint32_t)uxTaskGetNumberOfTasks());
}

/* Creates WORKERS workers, each of a priority above the caller, so that each runs and deletes
   itself before xTaskCreate returns. Returns the number of creations that failed. */
static uint32_t create_workers(TickType_t wait)
{
    uint32_t failed = 0;
    for (uint32_t i = 0; i < WORKERS; i++) {
        if (xTaskCreate(worker, "worker", WORKER_STACK_WORDS, NULL, 3, NULL) != pdPASS) {
            failed++;
        }
        if (wait != 0) {
            vTaskDelay(wait);
        }
    }
    return failed;
}

static void owner(void *arg)
{
    (void)arg;
    stats("at the start");

    (void)xTaskCreate(worker, "worker", WORKER_STACK_WORDS, NULL, 3, NULL);
    stats("after one worker created itself, ran and deleted itself");
    vTaskDelay(1);
    stats("after the owner waited 1 tick, so that the idle task ran");

    uint32_t failed = create_workers(0);
    stats("after 20 workers created without a wait");
    rt_say_u32("  creations that failed", failed);
    rt_say_u32("  malloc failed hook calls", malloc_failures);
    vTaskDelay(1);
    stats("after the owner waited 1 tick");

    failed = create_workers(1);
    stats("after 20 workers created with a wait of 1 tick each");
    rt_say_u32("  creations that failed", failed);
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(owner, "owner", configMINIMAL_STACK_SIZE * 2, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
