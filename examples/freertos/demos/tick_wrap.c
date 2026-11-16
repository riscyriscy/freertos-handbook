#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "timers.h"

#include "rt.h"

/* The tick count wraps. The kernel starts the count at 4294967246 (configINITIAL_TICK_COUNT in
   config_o), which is 50 ticks below 2 to the power of 32, so the wrap comes 50 ms after the
   scheduler starts. Five jobs cross it: a periodic task, a delay, a software timer, a receive with
   a time out, and a wait that compares the tick count with a deadline in the wrong way and in the
   right way. */

static volatile uint32_t finished;

static void periodic_task(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    for (int i = 0; i < 8; i++) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(20));
        rt_say_u32("periodic, tick count", (uint32_t)xTaskGetTickCount());
    }
    finished++;
    vTaskDelete(NULL);
}

static void delay_task(void *arg)
{
    (void)arg;
    TickType_t before = xTaskGetTickCount();
    vTaskDelay(pdMS_TO_TICKS(100));
    TickType_t after = xTaskGetTickCount();
    rt_say_u32("vTaskDelay(100), tick count before", (uint32_t)before);
    rt_say_u32("vTaskDelay(100), tick count after", (uint32_t)after);
    rt_say_u32("vTaskDelay(100), ticks that passed", (uint32_t)(after - before));
    finished++;
    vTaskDelete(NULL);
}

static void queue_task(void *arg)
{
    QueueHandle_t q = arg;
    uint32_t item;
    TickType_t before = xTaskGetTickCount();
    BaseType_t got = xQueueReceive(q, &item, pdMS_TO_TICKS(70));
    rt_say_u32("xQueueReceive(70) got an item, 1 means yes", (uint32_t)(got == pdTRUE));
    rt_say_u32("xQueueReceive(70), ticks that passed", (uint32_t)(xTaskGetTickCount() - before));
    finished++;
    vTaskDelete(NULL);
}

/* The wrong way: a deadline in ticks and a comparison of two counts. The deadline is 4294967346,
   which does not fit in 32 bits and becomes 50. The count is above 50 at the start, so the loop
   ends at once. */
static void wrong_wait_task(void *arg)
{
    (void)arg;
    TickType_t start = xTaskGetTickCount();
    TickType_t deadline = start + pdMS_TO_TICKS(100);
    while (xTaskGetTickCount() < deadline) {
        vTaskDelay(1);
    }
    rt_say_u32("wait with count < deadline, deadline", (uint32_t)deadline);
    rt_say_u32("wait with count < deadline, ticks that passed",
               (uint32_t)(xTaskGetTickCount() - start));
    finished++;
    vTaskDelete(NULL);
}

/* The right way: the difference of two counts, in the type of the count. */
static void right_wait_task(void *arg)
{
    (void)arg;
    TickType_t start = xTaskGetTickCount();
    while ((TickType_t)(xTaskGetTickCount() - start) < pdMS_TO_TICKS(100)) {
        vTaskDelay(1);
    }
    rt_say_u32("wait with count - start, ticks that passed",
               (uint32_t)(xTaskGetTickCount() - start));
    finished++;
    vTaskDelete(NULL);
}

static volatile uint32_t timer_calls;

static void timer_callback(TimerHandle_t t)
{
    (void)t;
    timer_calls++;
    rt_say_u32("timer of 30 ms, tick count", (uint32_t)xTaskGetTickCount());
}

static void supervisor(void *arg)
{
    (void)arg;
    rt_say_u32("tick count at the start", (uint32_t)xTaskGetTickCount());
    TimerHandle_t timer = xTimerCreate("t30", pdMS_TO_TICKS(30), pdTRUE, NULL, timer_callback);
    (void)xTimerStart(timer, 0);
    QueueHandle_t q = xQueueCreate(1, sizeof(uint32_t));
    (void)xTaskCreate(periodic_task, "periodic", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    (void)xTaskCreate(delay_task, "delay", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    (void)xTaskCreate(queue_task, "queue", configMINIMAL_STACK_SIZE, q, 3, NULL);
    (void)xTaskCreate(wrong_wait_task, "wrong", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    (void)xTaskCreate(right_wait_task, "right", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    while (finished < 5u) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    rt_say_u32("tick count at the end", (uint32_t)xTaskGetTickCount());
    rt_say_u32("timer callbacks", timer_calls);
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(supervisor, "super", configMINIMAL_STACK_SIZE * 2, NULL, 4, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
