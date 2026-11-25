#include <stdint.h>

#include "FreeRTOS.h"
#include "event_groups.h"
#include "semphr.h"
#include "task.h"

#include "rt.h"

/* A driver call that waits three times: for the device to be ready (a semaphore), for the transfer
   (a task notification) and for the end flag (an event group bit). The caller allows 100 ms in all.
   The device task needs 30, 40 and 50 ms for its three steps, which is 120 ms. The tick count of
   config_o starts 50 ticks below the wrap, so the first call crosses the wrap at 50 ms. */

#define BUDGET   pdMS_TO_TICKS(100)
#define END_FLAG 1u

static SemaphoreHandle_t ready_sem;
static EventGroupHandle_t flags;
static TaskHandle_t caller;
static volatile uint32_t device_done;

static void device_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(30));
    (void)xSemaphoreGive(ready_sem);
    vTaskDelay(pdMS_TO_TICKS(40));
    (void)xTaskNotifyGive(caller);
    vTaskDelay(pdMS_TO_TICKS(50));
    (void)xEventGroupSetBits(flags, END_FLAG);
    device_done = 1;
    vTaskDelete(NULL);
}

/* Each wait gets the whole time out, so the call can take three times as long as
   the caller allows. */
static int read_separate(TickType_t total)
{
    if (xSemaphoreTake(ready_sem, total) != pdTRUE) {
        return 1;
    }
    if (ulTaskNotifyTake(pdTRUE, total) == 0u) {
        return 2;
    }
    if ((xEventGroupWaitBits(flags, END_FLAG, pdTRUE, pdFALSE, total) & END_FLAG) == 0u) {
        return 3;
    }
    return 0;
}

/* One time out for the call. xTaskCheckForTimeOut subtracts the time that has passed
   from the time that is left, and says when nothing is left. */
static int read_budget(TickType_t total)
{
    TimeOut_t limit;
    TickType_t left = total;
    vTaskSetTimeOutState(&limit);
    if (xSemaphoreTake(ready_sem, left) != pdTRUE) {
        return 1;
    }
    if (xTaskCheckForTimeOut(&limit, &left) == pdTRUE) {
        return 1;
    }
    rt_say_u32("budget, left after step 1", (uint32_t)left);
    if (ulTaskNotifyTake(pdTRUE, left) == 0u) {
        return 2;
    }
    if (xTaskCheckForTimeOut(&limit, &left) == pdTRUE) {
        return 2;
    }
    rt_say_u32("budget, left after step 2", (uint32_t)left);
    if ((xEventGroupWaitBits(flags, END_FLAG, pdTRUE, pdFALSE, left) & END_FLAG) == 0u) {
        return 3;
    }
    return 0;
}

static void trial(const char *name, int (*read)(TickType_t))
{
    device_done = 0;
    (void)xTaskCreate(device_task, "device", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    TickType_t start = xTaskGetTickCount();
    int step = read(BUDGET);
    rt_say_u32(name, (uint32_t)step);
    rt_say_u32("ticks that passed", (uint32_t)(xTaskGetTickCount() - start));
    while (device_done == 0u) {
        vTaskDelay(1);
    }
    (void)xSemaphoreTake(ready_sem, 0);
    (void)ulTaskNotifyTake(pdTRUE, 0);
    (void)xEventGroupClearBits(flags, END_FLAG);
}

static void driver(void *arg)
{
    (void)arg;
    caller = xTaskGetCurrentTaskHandle();
    ready_sem = xSemaphoreCreateBinary();
    flags = xEventGroupCreate();
    trial("one time out, step that timed out, 0 for none", read_budget);
    trial("a time out for each wait, step that timed out, 0 for none", read_separate);
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(driver, "driver", configMINIMAL_STACK_SIZE * 2, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
