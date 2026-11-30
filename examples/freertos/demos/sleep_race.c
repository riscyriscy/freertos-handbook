#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* The race between the decision to sleep and the instruction wfi. A task tests a flag,
   finds it clear, and goes to sleep. An interrupt that sets the flag arrives after the
   test and before the wfi. Without a mask the handler runs at once, and the processor
   sleeps on a flag that is already set until the next interrupt, which here is the next
   tick. With the interrupts masked from before the test, the interrupt stays pending,
   wfi returns at once, and the handler runs when the mask is lifted. */

#define SLEEP_IRQ      0u
#define SLEEP_IRQ_PRIO 192u
#define ROUNDS         5u

static volatile uint32_t event_flag;

void Irq0_Handler(void)
{
    event_flag = 1u;
}

/* The interrupt arrives here, between the test and the sleep. */
static void interrupt_arrives(void)
{
    rt_irq_pend(SLEEP_IRQ);
}

/* Microseconds that the sleep took. The round starts at a tick, so a sleep that ends
   only at the next interrupt takes about one tick, 1000 microseconds. */
static uint32_t sleep_round(bool masked, uint32_t *flag_after_wake)
{
    TickType_t start = xTaskGetTickCount();
    while (xTaskGetTickCount() == start) {
    }
    event_flag = 0u;
    uint32_t took = 0u;
    if (masked) {
        __asm volatile("cpsid i" ::: "memory");
    }
    if (event_flag == 0u) {
        interrupt_arrives();
        uint32_t before = rt_now_us();
        __asm volatile("dsb sy\n\twfi\n\tisb" ::: "memory");
        took = rt_now_us() - before;
        *flag_after_wake = event_flag;
    }
    if (masked) {
        __asm volatile("cpsie i" ::: "memory");
    }
    return took;
}

static void report(const char *label, bool masked)
{
    uint32_t longest = 0u;
    uint32_t shortest = UINT32_MAX;
    uint32_t flag_at_wake = 0u;
    for (unsigned i = 0; i < ROUNDS; i++) {
        uint32_t took = sleep_round(masked, &flag_at_wake);
        if (took > longest) {
            longest = took;
        }
        if (took < shortest) {
            shortest = took;
        }
    }
    rt_say_str("sleep", label);
    rt_say_u32("  shortest wfi in microseconds", shortest);
    rt_say_u32("  longest wfi in microseconds", longest);
    rt_say_u32("  flag when wfi returned", flag_at_wake);
    rt_say_u32("  flag after the mask was lifted", event_flag);
}

static void sleeper(void *arg)
{
    (void)arg;
    rt_irq_setup(SLEEP_IRQ, SLEEP_IRQ_PRIO);
    report("test, interrupt, wfi, no mask", false);
    report("mask, test, interrupt, wfi, unmask", true);
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(sleeper, "sleeper", configMINIMAL_STACK_SIZE, NULL, 1, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
