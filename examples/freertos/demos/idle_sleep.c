#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* The idle hook of a program that works for 1 ms in every 100 ms, five times. The hook counts its
   calls and does what IDLE_MODE says: nothing, or a data synchronization barrier and then the
   instruction wfi or the instruction wfe. The tick hook counts the tick interrupts. With tickless
   idle the idle task also counts its sleeps. */

#define IDLE_SPIN 0
#define IDLE_WFI  1
#define IDLE_WFE  2

#ifndef IDLE_MODE
#error IDLE_MODE must be IDLE_SPIN, IDLE_WFI or IDLE_WFE
#endif

static volatile uint32_t tick_interrupts;
static volatile uint32_t idle_calls;
static volatile uint32_t sleeps;

void vApplicationTickHook(void)
{
    tick_interrupts++;
}

void vApplicationIdleHook(void)
{
    idle_calls++;
#if IDLE_MODE == IDLE_WFI
    __asm volatile("dsb sy\n\twfi" ::: "memory");
#elif IDLE_MODE == IDLE_WFE
    __asm volatile("dsb sy\n\twfe" ::: "memory");
#endif
}

#if configUSE_TICKLESS_IDLE
void rt_before_sleep(uint32_t expected_ticks)
{
    (void)expected_ticks;
    sleeps++;
}

void rt_after_sleep(uint32_t expected_ticks)
{
    (void)expected_ticks;
}
#endif

static void worker(void *arg)
{
    (void)arg;
    TickType_t wake = xTaskGetTickCount();
    for (unsigned i = 0; i < 5u; i++) {
        rt_busy_us(1000);
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(100));
    }
    rt_say_u32("tick interrupts", tick_interrupts);
    rt_say_u32("calls of the idle hook", idle_calls);
#if configUSE_TICKLESS_IDLE
    rt_say_u32("sleeps of the idle task", sleeps);
#endif
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(worker, "worker", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
