#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "FreeRTOS_IP.h"

#include "net_rt.h"
#include "rt.h"

/* The network stack with DHCP on. The program starts with no address. The DHCP client of the stack
   asks the server of the user mode network of QEMU, and the program reports the answer and the time
   that it took. The address of the server of DNS comes with the answer. */

static void say_address(const char *label, uint32_t address)
{
    char text[20];
    unsigned n = 0;
    for (unsigned i = 0; i < 4u; i++) {
        uint32_t byte = (address >> (8u * i)) & 0xFFu;
        unsigned digits = (byte >= 100u) ? 3u : (byte >= 10u) ? 2u : 1u;
        for (unsigned d = digits; d > 0u; d--) {
            text[n + d - 1u] = (char)('0' + byte % 10u);
            byte /= 10u;
        }
        n += digits;
        text[n++] = (i < 3u) ? '.' : '\0';
    }
    rt_say_str(label, text);
}

static void app_task(void *arg)
{
    (void)arg;
    net_ping_notify(xTaskGetCurrentTaskHandle());
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10000));
    rt_say_u32("network up, microseconds since the scheduler started", rt_now_us());
    uint32_t ip, mask, gateway, dns;
    net_address(&ip, &mask, &gateway, &dns);
    say_address("address", ip);
    say_address("mask", mask);
    say_address("gateway", gateway);
    say_address("dns server", dns);

    net_report();
    rt_finish(0);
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
