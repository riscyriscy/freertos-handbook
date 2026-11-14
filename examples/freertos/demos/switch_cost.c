#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"
#include "rt_cyc.h"

/* The cost of a task switch. Two tasks of the same priority call taskYIELD in turn. The first
   reads the SysTick counter before and after 20 round trips, so 40 switches. */

#define ROUNDS 20u

static volatile uint32_t stop;

static void partner(void *arg)
{
    (void)arg;
    for (;;) {
        taskYIELD();
    }
}

static void measure(void *arg)
{
    (void)arg;
    taskYIELD(); /* start in step with the partner */
    uint32_t best = 0xFFFFFFFFu;
    uint32_t worst = 0;
    uint32_t total = 0;
    for (unsigned run = 0; run < 5u; run++) {
        uint32_t start = rt_cyc_now();
        for (unsigned i = 0; i < ROUNDS; i++) {
            taskYIELD();
        }
        uint32_t cycles = rt_cyc_since(start) / (2u * ROUNDS);
        total += cycles;
        if (cycles < best) {
            best = cycles;
        }
        if (cycles > worst) {
            worst = cycles;
        }
    }
    rt_say_u32("cycles for one switch, best of 5 runs", best);
    rt_say_u32("cycles for one switch, worst of 5 runs", worst);
    rt_say_u32("cycles for one switch, mean of 5 runs", total / 5u);
    rt_say_u32("tick period in cycles", RT_CYC_PER_TICK);
    stop = 1;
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
