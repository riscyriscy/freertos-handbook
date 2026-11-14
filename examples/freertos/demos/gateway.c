#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "rt.h"

/* A small gateway with four periodic activities, designed in the order of Chapter 17: the rates
   decide the priorities, the work of each activity and the rates give the predicted response time
   (tools/rta.py), and a run of 995 ms, just short of ten hyperperiods, gives the measured response
   times, the stack use, the depth of the queue and the heap that the design needs. All four
   activities are released together at tick 0, the worst case that the analysis assumes. */

typedef struct {
    const char *name;
    uint32_t period_ms;
    uint32_t work_us;
    UBaseType_t priority;
    uint32_t stack_words;
    uint32_t jobs;
    uint32_t worst_us;
    TaskHandle_t handle;
} activity_t;

static activity_t activities[] = {
    {"control", 10, 1000, 4, 128, 0, 0, NULL},
    {"filter", 20, 4000, 3, 128, 0, 0, NULL},
    {"comms", 50, 10000, 2, 192, 0, 0, NULL},
    {"logger", 100, 20000, 1, 128, 0, 0, NULL},
};
#define ACTIVITIES (sizeof activities / sizeof activities[0])

static QueueHandle_t results;
static volatile uint32_t queue_deepest;

static void activity_task(void *arg)
{
    activity_t *a = arg;
    TickType_t wake = 0;
    uint32_t release_us = 0;
    for (;;) {
        rt_busy_us(a->work_us);
        if (a->priority == 3) {
            uint32_t value = a->jobs;
            (void)xQueueSend(results, &value, 0);
            uint32_t waiting = (uint32_t)uxQueueMessagesWaiting(results);
            if (waiting > queue_deepest) {
                queue_deepest = waiting;
            }
        } else if (a->priority == 2) {
            uint32_t value;
            while (xQueueReceive(results, &value, 0) == pdTRUE) {
            }
        }
        uint32_t response = rt_now_us() - release_us;
        if (response > a->worst_us) {
            a->worst_us = response;
        }
        a->jobs++;
        release_us += a->period_ms * 1000u;
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(a->period_ms));
    }
}

static void report_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(995));
    rt_say("activity, jobs, worst response in microseconds, stack words, words never used");
    for (unsigned i = 0; i < ACTIVITIES; i++) {
        activity_t *a = &activities[i];
        rt_say(a->name);
        rt_say_u32("  jobs", a->jobs);
        rt_say_u32("  worst response, microseconds", a->worst_us);
        rt_say_u32("  stack words", a->stack_words);
        rt_say_u32("  words never used", (uint32_t)uxTaskGetStackHighWaterMark(a->handle));
    }
    rt_say_u32("deepest the results queue got", queue_deepest);
    rt_say_u32("heap used by the whole design, bytes",
               (uint32_t)(configTOTAL_HEAP_SIZE - xPortGetMinimumEverFreeHeapSize()));
    rt_finish(0);
}

int main(void)
{
    results = xQueueCreate(4, sizeof(uint32_t));
    for (unsigned i = 0; i < ACTIVITIES; i++) {
        activity_t *a = &activities[i];
        (void)xTaskCreate(activity_task, a->name, (configSTACK_DEPTH_TYPE)a->stack_words, a,
                          a->priority, &a->handle);
    }
    (void)xTaskCreate(report_task, "report", configMINIMAL_STACK_SIZE * 2, NULL, 4, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
