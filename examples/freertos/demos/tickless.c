#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* A task that works for 1 ms and then sleeps for 100 ms, five times. The tick hook counts the tick
   interrupts. With tickless idle (the program tickless_on) the idle task also counts the sleeps
   and the ticks that it skipped. */

static volatile uint32_t tick_interrupts;
static volatile uint32_t sleeps;
static volatile uint32_t ticks_slept;

void vApplicationTickHook(void)
{
    tick_interrupts++;
}

#if configUSE_TICKLESS_IDLE
void rt_before_sleep(uint32_t expected_ticks)
{
    sleeps++;
    ticks_slept += expected_ticks;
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
    rt_say_u32("tick count at the end", (uint32_t)xTaskGetTickCount());
    rt_say_u32("tick interrupts", tick_interrupts);
#if configUSE_TICKLESS_IDLE
    rt_say_u32("sleeps of the idle task", sleeps);
    rt_say_u32("ticks that the idle task expected to sleep through", ticks_slept);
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
