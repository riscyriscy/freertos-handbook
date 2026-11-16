#include "net_rt.h"

#include <stdint.h>

#include "FreeRTOS_IP.h"
#include "FreeRTOS_Sockets.h"
#include "NetworkBufferManagement.h"
#include "rt.h"

#define NVIC_IPR     ((volatile uint8_t *)0xE000E400u)
#define ETHERNET_IRQ 13u
#define MAX_TASKS    8u

/* The priority of the interrupt of the controller. 192 is below
   configMAX_SYSCALL_INTERRUPT_PRIORITY, so the handler may call the FromISR functions. The program
   net_irq_priority builds this file with the value 0 to show what the kernel does with the value
   that the driver leaves. */
#ifndef NET_IRQ_PRIORITY
#define NET_IRQ_PRIORITY 192
#endif

static NetworkInterface_t network_interface;
static NetworkEndPoint_t end_point;
static TaskHandle_t up_waiter;
static TaskHandle_t ping_waiter;
static volatile uint32_t replies, reply_time;

NetworkInterface_t *pxMPS2_FillInterfaceDescriptor(BaseType_t index, NetworkInterface_t *iface);

/* The driver enables interrupt 13 but leaves its priority at 0, the most urgent. The kernel asserts
   when a handler above configMAX_SYSCALL_INTERRUPT_PRIORITY calls a FromISR function, so the
   program sets the priority before the first packet arrives. */
void net_start(TaskHandle_t waiter)
{
    static const uint8_t ip[4] = {10, 0, 2, 15}, mask[4] = {255, 255, 255, 0},
                         gateway[4] = {10, 0, 2, 2}, dns[4] = {10, 0, 2, 3},
                         mac[6] = {0x52, 0x54, 0x00, 0x12, 0x34, 0x56};
    up_waiter = waiter;
    NVIC_IPR[ETHERNET_IRQ] = NET_IRQ_PRIORITY;
    (void)pxMPS2_FillInterfaceDescriptor(0, &network_interface);
#ifdef NET_DHCP
    /* The address, the mask, the gateway and the server of DNS come from the answer of DHCP. */
    static const uint8_t none[4] = {0, 0, 0, 0};
    FreeRTOS_FillEndPoint(&network_interface, &end_point, none, none, none, none, mac);
    end_point.bits.bWantDHCP = pdTRUE_UNSIGNED;
    (void)ip;
    (void)mask;
    (void)gateway;
    (void)dns;
#else
    FreeRTOS_FillEndPoint(&network_interface, &end_point, ip, mask, gateway, dns, mac);
#endif
    (void)FreeRTOS_IPInit_Multi();
}

#ifdef NET_DHCP
void net_address(uint32_t *ip, uint32_t *mask, uint32_t *gateway, uint32_t *dns)
{
    FreeRTOS_GetEndPointConfiguration(ip, mask, gateway, dns, &end_point);
}
#endif

/* Called by the IP task when the interface changes state. */
void vApplicationIPNetworkEventHook_Multi(eIPCallbackEvent_t event, struct xNetworkEndPoint *ep)
{
    (void)ep;
    if (event == eNetworkUp && up_waiter != NULL) {
        xTaskNotifyGive(up_waiter);
    }
}

/* Called by the IP task for every reply to a ping that the program sent. */
void vApplicationPingReplyHook(ePingReplyStatus_t status, uint16_t identifier)
{
    (void)identifier;
    if (status == eSuccess) {
        reply_time = rt_now_us();
        replies++;
        if (ping_waiter != NULL) {
            xTaskNotifyGive(ping_waiter);
        }
    }
}

uint32_t net_ping_reply_count(void)
{
    return replies;
}

uint32_t net_ping_reply_time(void)
{
    return reply_time;
}

void net_ping_notify(TaskHandle_t waiter)
{
    ping_waiter = waiter;
}

/* The stack asks for a random number for the sequence numbers of TCP and the identifiers of ARP.
   A generator that repeats is enough for a program that runs in an emulator. */
BaseType_t xApplicationGetRandomNumber(uint32_t *number)
{
    static uint32_t state = 12345u;
    state = state * 1664525u + 1013904223u;
    *number = state;
    return pdTRUE;
}

uint32_t ulApplicationGetNextSequenceNumber(uint32_t src, uint16_t sport, uint32_t dst,
                                            uint16_t dport)
{
    return src ^ dst ^ ((uint32_t)sport << 16) ^ dport ^ 0x1234u;
}

static unsigned put(char *line, unsigned n, const char *text)
{
    while (*text != '\0' && n < 90u) {
        line[n++] = *text++;
    }
    return n;
}

static unsigned put_u32(char *line, unsigned n, uint32_t value)
{
    char digits[11];
    unsigned d = 0;
    do {
        digits[d++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    while (d > 0u) {
        line[n++] = digits[--d];
    }
    return n;
}

void net_report(void)
{
    static TaskStatus_t status[MAX_TASKS];
    char line[100];
    UBaseType_t n = uxTaskGetSystemState(status, MAX_TASKS, NULL);
    uint32_t total = 0;
    for (UBaseType_t i = 0; i < n; i++) {
        total += status[i].ulRunTimeCounter;
    }
    for (UBaseType_t i = 0; i < n; i++) {
        unsigned k = put(line, 0, status[i].pcTaskName);
        k = put(line, k, ": priority ");
        k = put_u32(line, k, (uint32_t)status[i].uxCurrentPriority);
        k = put(line, k, ", stack words never used ");
        k = put_u32(line, k, (uint32_t)status[i].usStackHighWaterMark);
        k = put(line, k, ", run time ");
        k = put_u32(line, k, status[i].ulRunTimeCounter);
        k = put(line, k, " us, ");
        k = put_u32(line, k, (status[i].ulRunTimeCounter * 100u + total / 2u) / total);
        k = put(line, k, " percent");
        line[k] = '\0';
        rt_say(line);
    }
    rt_say_u32("heap bytes free now", (uint32_t)xPortGetFreeHeapSize());
    rt_say_u32("heap bytes free at the least", (uint32_t)xPortGetMinimumEverFreeHeapSize());
    rt_say_u32("network buffers free now", (uint32_t)uxGetNumberOfFreeNetworkBuffers());
    rt_say_u32("network buffers free at the least", (uint32_t)uxGetMinimumFreeNetworkBuffers());
}
