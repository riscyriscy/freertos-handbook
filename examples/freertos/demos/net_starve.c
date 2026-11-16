#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "FreeRTOS_IP.h"

#include "net_rt.h"
#include "rt.h"

/* A ping to the gateway sent by a task that then computes for 300 ms. The task runs at two
   priorities. The IP task has priority 3 and the task of the Ethernet driver has priority 2, so a
   computing task at priority 1 lets the stack run, and a computing task at priority 4 does not. */

#define BUSY_US 300000u

static TaskHandle_t app, worker;
static volatile uint32_t sent_at;

/* The worker sends the ping and then computes. At priority 4 it holds the processor for 300 ms, and
   the IP task cannot even send the request until it has finished. */
static void worker_task(void *arg)
{
    (void)arg;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        sent_at = rt_now_us();
        (void)FreeRTOS_SendPingRequest(NET_GATEWAY_IP, 32, pdMS_TO_TICKS(100));
        rt_busy_us(BUSY_US);
    }
}

/* Sends one ping and returns the time from the call to the processing of the reply, in
   microseconds, or 0 if no reply came within 2000 ms. A worker priority of 0 means that the
   application sends the ping itself and nothing else runs. */
static uint32_t ping_with_load(UBaseType_t worker_priority)
{
    uint32_t before = net_ping_reply_count();
    if (worker_priority == 0u) {
        sent_at = rt_now_us();
        (void)FreeRTOS_SendPingRequest(NET_GATEWAY_IP, 32, pdMS_TO_TICKS(100));
    } else {
        vTaskPrioritySet(worker, worker_priority);
        xTaskNotifyGive(worker);
    }
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(2000));
    return net_ping_reply_count() != before ? net_ping_reply_time() - sent_at : 0u;
}

static void app_task(void *arg)
{
    (void)arg;
    net_ping_notify(xTaskGetCurrentTaskHandle());
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
    /* The first ping meets an empty ARP cache and gets no reply: it only fills the cache. */
    (void)ping_with_load(0u);
    rt_say_u32("round trip, no other task, microseconds", ping_with_load(0u));
    rt_say_u32("round trip, then 300 ms of work at priority 1, microseconds", ping_with_load(1u));
    vTaskDelay(pdMS_TO_TICKS(400));
    rt_say_u32("round trip, then 300 ms of work at priority 4, microseconds", ping_with_load(4u));
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(worker_task, "worker", configMINIMAL_STACK_SIZE, NULL, 1, &worker);
    (void)xTaskCreate(app_task, "app", configMINIMAL_STACK_SIZE * 2, NULL, 1, &app);
    net_start(app);
    vTaskStartScheduler();
    for (;;) {
    }
}
