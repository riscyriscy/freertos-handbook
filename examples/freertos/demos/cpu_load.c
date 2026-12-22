#include <stdint.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* The run time of each task, from the run time statistics of the kernel. The kernel of config_x
   counts the microseconds that each task runs. The worker takes 3 ms of every 10 ms, the logger 1
   ms of every 10 ms, and the monitor reads the counters after 200 ms. The rest of the time belongs
   to the idle task. */

#define MAX_TASKS 8u

static void periodic_work(uint32_t microseconds, uint32_t period_ms)
{
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        rt_busy_us(microseconds);
        (void)xTaskDelayUntil(&last, pdMS_TO_TICKS(period_ms));
    }
}

static void worker_task(void *arg)
{
    (void)arg;
    periodic_work(3000u, 10u);
}

static void logger_task(void *arg)
{
    (void)arg;
    periodic_work(1000u, 10u);
}

static void monitor_task(void *arg)
{
    static TaskStatus_t status[MAX_TASKS];
    char label[32];
    (void)arg;

    vTaskDelay(pdMS_TO_TICKS(200));
    UBaseType_t n = uxTaskGetSystemState(status, MAX_TASKS, NULL);
    uint32_t sum = 0;
    for (UBaseType_t i = 0; i < n; i++) {
        sum += status[i].ulRunTimeCounter;
    }
    rt_say_u32("tasks reported", (uint32_t)n);
    rt_say_u32("sum of the run time counters, microseconds", sum);
    for (UBaseType_t i = 0; i < n; i++) {
        uint32_t us = status[i].ulRunTimeCounter;
        (void)strcpy(label, status[i].pcTaskName);
        (void)strcat(label, ", microseconds");
        rt_say_u32(label, us);
        (void)strcpy(label, status[i].pcTaskName);
        (void)strcat(label, ", percent of the sum");
        rt_say_u32(label, (uint32_t)(((uint64_t)us * 100u + sum / 2u) / sum));
    }
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(worker_task, "worker", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    (void)xTaskCreate(logger_task, "logger", configMINIMAL_STACK_SIZE, NULL, 1, NULL);
    (void)xTaskCreate(monitor_task, "monitor", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
