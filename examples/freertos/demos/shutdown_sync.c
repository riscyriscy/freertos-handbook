#include "FreeRTOS.h"
#include "event_groups.h"
#include "queue.h"
#include "task.h"

#include "rt.h"

/* The system task asks every task to prepare for power off and waits until each one
   has said that it is ready. Each request goes into the queue that the task already
   reads, behind the work that is queued. A task that is not ready when the time out
   ends is named. */

#ifndef COMMS_MS
#define COMMS_MS 20u
#endif
#define TIMEOUT_MS 100u
#define RECORDS    3u

enum { MSG_RECORD, MSG_SHUTDOWN };

typedef struct {
    const char *name;
    const char *label;
    uint32_t bit;
    uint32_t prepare_ms;
    QueueHandle_t inbox;
} worker_t;

static worker_t workers[] = {
    {"sensor", "sensor closed, samples handled", 1u << 0, 5u, NULL},
    {"storage", "storage flushed, records written", 1u << 1, 40u, NULL},
    {"comms", "comms sent its status, frames sent", 1u << 2, COMMS_MS, NULL},
};
#define WORKERS  (sizeof workers / sizeof workers[0])
#define ALL_BITS 0x7u

static EventGroupHandle_t ready;

static void worker_task(void *arg)
{
    worker_t *w = arg;
    uint32_t handled = 0;
    for (;;) {
        uint8_t msg;
        (void)xQueueReceive(w->inbox, &msg, portMAX_DELAY);
        if (msg == MSG_RECORD) {
            handled++;
            rt_busy_us(500);
        } else {
            /* The time of the flash, the link or the device. */
            vTaskDelay(pdMS_TO_TICKS(w->prepare_ms));
            rt_say_u32(w->label, handled);
            (void)xEventGroupSetBits(ready, w->bit);
            vTaskDelay(portMAX_DELAY);
        }
    }
}

static void system_task(void *arg)
{
    (void)arg;
    for (unsigned i = 0; i < WORKERS; i++) {
        for (unsigned r = 0; r < RECORDS; r++) {
            uint8_t msg = MSG_RECORD;
            (void)xQueueSend(workers[i].inbox, &msg, 0);
        }
    }
    rt_say("shutdown requested");
    TickType_t start = xTaskGetTickCount();
    for (unsigned i = 0; i < WORKERS; i++) {
        uint8_t msg = MSG_SHUTDOWN;
        (void)xQueueSend(workers[i].inbox, &msg, 0);
    }
    EventBits_t got = xEventGroupWaitBits(ready, ALL_BITS, pdTRUE, pdTRUE,
                                          pdMS_TO_TICKS(TIMEOUT_MS));
    uint32_t ticks = (uint32_t)(xTaskGetTickCount() - start);
    uint32_t ms = ticks * 1000u / configTICK_RATE_HZ;
    rt_say_u32("milliseconds from the request to the end of the wait", ms);
    for (unsigned i = 0; i < WORKERS; i++) {
        if ((got & workers[i].bit) == 0u) {
            rt_say_str("no answer from", workers[i].name);
        }
    }
    rt_say(got == ALL_BITS ? "all tasks are ready, power off"
                           : "power off, with a task not ready");
    rt_finish(0);
}

int main(void)
{
    ready = xEventGroupCreate();
    for (unsigned i = 0; i < WORKERS; i++) {
        workers[i].inbox = xQueueCreate(8, sizeof(uint8_t));
        (void)xTaskCreate(worker_task, workers[i].name, configMINIMAL_STACK_SIZE,
                          &workers[i], 2, NULL);
    }
    (void)xTaskCreate(system_task, "system", configMINIMAL_STACK_SIZE, NULL, 3,
                      NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
