#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"
#include "rt_cyc.h"

/* The cost of a task switch when the tasks use the floating point unit and when they do not. Two
   tasks of the same priority call taskYIELD in turn, as in switch_cost.c. With USE_FPU set to 1
   each task also changes a floating point value before each yield, so that its floating point
   registers belong to it. The program also reports how many words of its stack a task has used. */

#ifndef USE_FPU
#define USE_FPU 0
#endif

#define ROUNDS 20u

static volatile float sink;

static void partner(void *arg)
{
    (void)arg;
#if USE_FPU
    float x = 1.0f;
#endif
    for (;;) {
#if USE_FPU
        x = x * 1.0001f + 0.5f;
        sink = x;
#endif
        taskYIELD();
    }
}

static void measure(void *arg)
{
    (void)arg;
#if USE_FPU
    float x = 2.0f;
#endif
    taskYIELD();
    uint32_t best = 0xFFFFFFFFu;
    for (unsigned run = 0; run < 5u; run++) {
        uint32_t start = rt_cyc_now();
        for (unsigned i = 0; i < ROUNDS; i++) {
#if USE_FPU
            x = x * 1.0001f + 0.5f;
            sink = x;
#endif
            taskYIELD();
        }
        uint32_t cycles = rt_cyc_since(start) / (2u * ROUNDS);
        if (cycles < best) {
            best = cycles;
        }
    }
    uint32_t unused =
        (uint32_t)uxTaskGetStackHighWaterMark(NULL); /* before any output uses the stack */
    rt_say_u32("tasks that use the floating point unit", USE_FPU);
    rt_say_u32("cycles for one switch, best of 5 runs", best);
    rt_say_u32("stack words of the task in all", configMINIMAL_STACK_SIZE);
    rt_say_u32("stack words never used", unused);
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(partner, "partner", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    (void)xTaskCreate(measure, "measure", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
