#include "FreeRTOS.h"
#include "task.h"

#include <stdint.h>
#include <string.h>

#include "rt.h"

/* Two tasks run the same floating point calculation on different seeds and yield in the middle of
   it, so that the values that they hold in the registers of the floating point unit have to survive
   a task switch. The result of each run is compared bit for bit with the result of the same
   calculation made before the scheduler started. */

#define STEPS 400u
#define RUNS  10u

#define CPACR (*(volatile uint32_t *)0xE000ED88u)

static float calculate(float seed, int yield)
{
    float a = seed;
    float b = seed * 0.5f;
    float c = seed + 1.0f;
    float d = seed * 2.0f;
    float e = seed - 0.25f;
    for (unsigned i = 0; i < STEPS; i++) {
        a = a * 1.0001f + b;
        b = b * 0.9999f + c * 0.001f;
        c = c * 1.0002f - d * 0.0005f;
        d = d + a * 0.0001f;
        e = e * 0.999f + b * 0.002f;
        if (yield != 0 && (i % 20u) == 0u) {
            taskYIELD();
        }
    }
    return a + b + c + d + e;
}

/* A task that is switched out by a port that does not know about the floating point registers has
   a damaged stack, and the kernel finds it at the next switch. The name in the task control block
   cannot be trusted then, so the hook does not print it. */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    rt_say("stack overflow hook called, the stack of a task is damaged");
    rt_finish(0);
}

static uint32_t bits(float v)
{
    uint32_t u;
    (void)memcpy(&u, &v, sizeof u);
    return u;
}

static TaskHandle_t driver_task;
static volatile uint32_t wrong[2];
static float reference[2];
static const float seeds[2] = {1.0f, 3.0f};

static void worker(void *arg)
{
    unsigned which = (unsigned)(uintptr_t)arg;
    for (unsigned run = 0; run < RUNS; run++) {
        if (bits(calculate(seeds[which], 1)) != bits(reference[which])) {
            wrong[which]++;
        }
    }
    (void)xTaskNotifyGive(driver_task);
    vTaskDelete(NULL);
}

static void driver(void *arg)
{
    (void)arg;
    for (unsigned i = 0; i < 2u; i++) {
        (void)xTaskCreate(worker, "worker", configMINIMAL_STACK_SIZE, (void *)(uintptr_t)i, 2,
                          NULL);
    }
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    rt_say_u32("runs of each task", RUNS);
    rt_say_u32("task 1, runs with a wrong result", wrong[0]);
    rt_say_u32("task 2, runs with a wrong result", wrong[1]);
    rt_finish(0);
}

int main(void)
{
    CPACR |= 0xFu << 20; /* the floating point unit on, for the port that does not turn it on */
    __asm volatile("dsb\n\tisb");
    reference[0] = calculate(seeds[0], 0);
    reference[1] = calculate(seeds[1], 0);
    (void)xTaskCreate(driver, "driver", 2u * configMINIMAL_STACK_SIZE, NULL, 3, &driver_task);
    vTaskStartScheduler();
    for (;;) {
    }
}
