#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "rt.h"

#include <stdbool.h>

/* A gatekeeper that returns a result. One task owns a device with registers. A caller sends a
   request that names the caller and carries a sequence number, then waits for a notification with
   that number and the value. CHECK_SEQUENCE 0 takes any notification as the answer. */

#ifndef CHECK_SEQUENCE
#define CHECK_SEQUENCE 1
#endif

typedef struct {
    TaskHandle_t caller;
    uint16_t seq;
    uint8_t reg;
} request_t;

static QueueHandle_t requests;
static uint32_t late_answers;

/* Register n holds n * 111. Register 2 takes 30 ms, the others take 2 ms. */
static uint16_t device_read(uint8_t reg)
{
    vTaskDelay(pdMS_TO_TICKS(reg == 2u ? 30u : 2u));
    return (uint16_t)(reg * 111u);
}

static void gatekeeper(void *arg)
{
    (void)arg;
    for (;;) {
        request_t r;
        (void)xQueueReceive(requests, &r, portMAX_DELAY);
        uint32_t word = ((uint32_t)r.seq << 16) | device_read(r.reg);
        (void)xTaskNotify(r.caller, word, eSetValueWithOverwrite);
    }
}

/* Returns false when no answer came within the timeout. */
static bool read_register(uint8_t reg, uint16_t *value, TickType_t timeout)
{
    static uint16_t last_seq;
    request_t r = {.caller = xTaskGetCurrentTaskHandle(), .reg = reg};
    taskENTER_CRITICAL();
    r.seq = ++last_seq;
    taskEXIT_CRITICAL();

    TimeOut_t start;
    vTaskSetTimeOutState(&start);
    if (xQueueSend(requests, &r, timeout) != pdTRUE) {
        return false;
    }
    while (xTaskCheckForTimeOut(&start, &timeout) == pdFALSE) {
        uint32_t word;
        if (xTaskNotifyWait(0, UINT32_MAX, &word, timeout) != pdTRUE) {
            break;
        }
        if (CHECK_SEQUENCE == 0 || (uint16_t)(word >> 16) == r.seq) {
            *value = (uint16_t)word;
            return true;
        }
        late_answers++; /* the answer to a request that was given up */
    }
    return false;
}

static void show(const char *label, uint8_t reg)
{
    uint16_t value;
    if (read_register(reg, &value, pdMS_TO_TICKS(10))) {
        rt_say_u32(label, value);
    } else {
        rt_say_str(label, "no answer in time");
    }
}

static void caller_task(void *arg)
{
    (void)arg;
    show("register 1", 1);
    show("register 2", 2);
    vTaskDelay(pdMS_TO_TICKS(30)); /* other work: the late answer arrives meanwhile */
    show("register 3", 3);
    rt_say_u32("late answers discarded", late_answers);
    rt_finish(0);
}

int main(void)
{
    requests = xQueueCreate(4, sizeof(request_t));
    (void)xTaskCreate(gatekeeper, "gate", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    (void)xTaskCreate(caller_task, "caller", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
