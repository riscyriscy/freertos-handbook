#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* The scheduling policy and what it does to equal tasks and to an urgent one. The same program runs
   with three kernel configurations: preemption and time slicing (the default), preemption without
   time slicing, and no preemption, the cooperative kernel. */

#define WORKERS 3u
#define CHUNKS  8u

static char order[WORKERS * CHUNKS + 1u];
static volatile unsigned next_slot;
static TaskHandle_t driver_task;

/* Experiment 1: three tasks of the same priority each do eight chunks of 1 millisecond of work, and
   record their letter at the start of every chunk. They never block, so only the scheduler can
   switch between them. */
static void worker(void *arg)
{
    char letter = (char)(uintptr_t)arg;
    for (unsigned i = 0; i < CHUNKS; i++) {
        order[next_slot++] = letter;
        rt_busy_us(1000);
    }
    (void)xTaskNotifyGive(driver_task);
    vTaskDelete(NULL);
}

/* Experiment 2: an urgent task of a higher priority sleeps for 5 milliseconds, then reads the
   clock. Three workers keep the processor busy in chunks of 2 milliseconds and yield after each
   chunk. */
static volatile uint32_t wake_late_us;
static volatile uint32_t urgent_done;

static void yielder(void *arg)
{
    (void)arg;
    for (unsigned i = 0; i < 6u; i++) {
        rt_busy_us(2000);
        taskYIELD();
    }
    (void)xTaskNotifyGive(driver_task);
    vTaskDelete(NULL);
}

static void urgent(void *arg)
{
    (void)arg;
    uint32_t target = rt_now_us() / 1000u * 1000u + 5000u; /* the tick that ends the sleep */
    vTaskDelay(pdMS_TO_TICKS(5));
    wake_late_us = rt_now_us() - target;
    urgent_done = 1;
    vTaskDelete(NULL);
}

static void driver(void *arg)
{
    (void)arg;
    rt_say_u32("configUSE_PREEMPTION", configUSE_PREEMPTION);
    rt_say_u32("configUSE_TIME_SLICING", configUSE_TIME_SLICING);

    for (unsigned i = 0; i < WORKERS; i++) {
        (void)xTaskCreate(worker, "w", configMINIMAL_STACK_SIZE, (void *)(uintptr_t)('A' + i), 2,
                          NULL);
    }
    for (unsigned i = 0; i < WORKERS; i++) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
    order[WORKERS * CHUNKS] = '\0';
    rt_say_str("order of the chunks", order);

    (void)xTaskCreate(urgent, "urgent", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    for (unsigned i = 0; i < WORKERS; i++) {
        (void)xTaskCreate(yielder, "y", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    }
    for (unsigned i = 0; i < WORKERS; i++) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
    rt_say_u32("urgent task ran", urgent_done);
    rt_say_u32("microseconds from the end of its sleep to its first line", wake_late_us);
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(driver, "driver", 2u * configMINIMAL_STACK_SIZE, NULL, 4, &driver_task);
    vTaskStartScheduler();
    for (;;) {
    }
}
