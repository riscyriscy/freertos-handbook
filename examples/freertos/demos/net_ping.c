#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "FreeRTOS_IP.h"

#include "net_rt.h"
#include "rt.h"

/* The network stack of FreeRTOS-Plus-TCP on the machine of the examples. The program is 10.0.2.15.
   It waits for the network, then sends five pings to the gateway 10.0.2.2 and reports the time of
   each round trip. */

#define PINGS 5u

static void app_task(void *arg)
{
    (void)arg;
    net_ping_notify(xTaskGetCurrentTaskHandle());
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
    rt_say("network up");
    for (uint32_t i = 0; i < PINGS; i++) {
        uint32_t before = net_ping_reply_count();
        uint32_t sent = rt_now_us();
        BaseType_t sequence = FreeRTOS_SendPingRequest(NET_GATEWAY_IP, 32, pdMS_TO_TICKS(100));
        rt_say_u32("ping sent, sequence", (uint32_t)sequence);
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
        if (net_ping_reply_count() != before) {
            rt_say_u32("  round trip, microseconds", net_ping_reply_time() - sent);
        } else {
            rt_say("  no reply within 1000 ms");
        }
    }
    rt_say_u32("replies", net_ping_reply_count());
    net_report();
    rt_finish(net_ping_reply_count() == PINGS - 1u ? 0 : 1);
}

int main(void)
{
    TaskHandle_t app;
    (void)xTaskCreate(app_task, "app", configMINIMAL_STACK_SIZE * 2, NULL, 1, &app);
    net_start(app);
    vTaskStartScheduler();
    for (;;) {
    }
}
