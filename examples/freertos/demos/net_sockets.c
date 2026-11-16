#include <stdint.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "FreeRTOS_IP.h"
#include "FreeRTOS_Sockets.h"

#include "net_rt.h"
#include "rt.h"

/* A UDP exchange and a TCP exchange with the server of the host (tools/net_server.py, run by
   tools/net_run.sh). The program sends 20 datagrams of 100 bytes and reads each one back. Then it
   opens a connection, sends a request for 4096 bytes and reads the reply. The times are from the
   virtual clock of the run. */

#define UDP_PORT  7777u
#define TCP_PORT  7778u
#define DATAGRAMS 20u
#define PAYLOAD   100u
#define STREAM    4096u

static uint8_t data[STREAM];

static void address(struct freertos_sockaddr *to, uint16_t port)
{
    (void)memset(to, 0, sizeof *to);
    to->sin_len = (uint8_t)sizeof *to;
    to->sin_family = FREERTOS_AF_INET4;
    to->sin_port = FreeRTOS_htons(port);
    to->sin_address.ulIP_IPv4 = NET_GATEWAY_IP;
}

static void set_timeouts(Socket_t s, uint32_t ms)
{
    TickType_t t = pdMS_TO_TICKS(ms);
    (void)FreeRTOS_setsockopt(s, 0, FREERTOS_SO_RCVTIMEO, &t, sizeof t);
    (void)FreeRTOS_setsockopt(s, 0, FREERTOS_SO_SNDTIMEO, &t, sizeof t);
}

/* One datagram out and back. Returns the round trip in microseconds, or 0 if it did not return. */
static uint32_t udp_round_trip(Socket_t s, uint8_t fill)
{
    struct freertos_sockaddr to, from;
    socklen_t from_length = sizeof from;
    uint8_t out[PAYLOAD], in[PAYLOAD];
    (void)memset(out, fill, sizeof out);
    address(&to, UDP_PORT);
    uint32_t t0 = rt_now_us();
    if (FreeRTOS_sendto(s, out, sizeof out, 0, &to, sizeof to) != (int32_t)sizeof out) {
        return 0;
    }
    int32_t n = FreeRTOS_recvfrom(s, in, sizeof in, 0, &from, &from_length);
    if (n != (int32_t)sizeof in || memcmp(in, out, sizeof out) != 0) {
        return 0;
    }
    return rt_now_us() - t0;
}

static int udp_exchange(void)
{
    Socket_t s = FreeRTOS_socket(FREERTOS_AF_INET4, FREERTOS_SOCK_DGRAM, FREERTOS_IPPROTO_UDP);
    uint32_t lowest = 0xFFFFFFFFu, highest = 0, sum = 0, attempts = 0, rt;
    set_timeouts(s, 200u);
    rt_say_u32("heap bytes free, UDP socket open", (uint32_t)xPortGetFreeHeapSize());
    do {
        attempts++;
        rt = udp_round_trip(s, 0u);
    } while (rt == 0u && attempts < 5u);
    rt_say_u32("first datagram, attempts needed", attempts);
    if (rt == 0u) {
        return 1;
    }
    for (uint32_t i = 1; i <= DATAGRAMS; i++) {
        rt = udp_round_trip(s, (uint8_t)i);
        if (rt == 0u) {
            return 1;
        }
        lowest = rt < lowest ? rt : lowest;
        highest = rt > highest ? rt : highest;
        sum += rt;
    }
    rt_say_u32("datagrams returned", DATAGRAMS);
    rt_say_u32("  round trip, lowest, microseconds", lowest);
    rt_say_u32("  round trip, highest, microseconds", highest);
    rt_say_u32("  round trip, mean, microseconds", sum / DATAGRAMS);
    (void)FreeRTOS_closesocket(s);
    return 0;
}

static int tcp_exchange(void)
{
    struct freertos_sockaddr to;
    Socket_t s = FreeRTOS_socket(FREERTOS_AF_INET4, FREERTOS_SOCK_STREAM, FREERTOS_IPPROTO_TCP);
    uint32_t t0 = rt_now_us();
    set_timeouts(s, 3000u);
    address(&to, TCP_PORT);
    if (FreeRTOS_connect(s, &to, sizeof to) != 0) {
        rt_say("connect failed");
        return 1;
    }
    uint32_t connected = rt_now_us();
    rt_say_u32("connection open, microseconds after the call", connected - t0);
    rt_say_u32("heap bytes free, TCP connection open", (uint32_t)xPortGetFreeHeapSize());
    /* The request is the number of bytes that the server sends back. */
    static const uint8_t request[4] = {0, 0, STREAM >> 8, STREAM & 0xFFu};
    if (FreeRTOS_send(s, request, sizeof request, 0) != (BaseType_t)sizeof request) {
        rt_say("send failed");
        return 1;
    }
    uint32_t got = 0;
    while (got < STREAM) {
        BaseType_t n = FreeRTOS_recv(s, &data[got], STREAM - got, 0);
        if (n <= 0) {
            rt_say("receive failed");
            return 1;
        }
        got += (uint32_t)n;
    }
    uint32_t done = rt_now_us();
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < STREAM; i++) {
        wrong += data[i] != (uint8_t)(i * 7u + 3u) ? 1u : 0u;
    }
    rt_say_u32("bytes received", got);
    rt_say_u32("  microseconds from the request to the last byte", done - connected);
    rt_say_u32("  bytes with the wrong value", wrong);
    (void)FreeRTOS_shutdown(s, FREERTOS_SHUT_RDWR);
    (void)FreeRTOS_closesocket(s);
    return wrong == 0u ? 0 : 1;
}

static void app_task(void *arg)
{
    (void)arg;
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
    rt_say("network up");
    rt_say_u32("heap bytes free, network up", (uint32_t)xPortGetFreeHeapSize());
    int failed = udp_exchange();
    if (failed == 0) {
        failed = tcp_exchange();
    }
    net_report();
    rt_finish(failed);
}

int main(void)
{
    TaskHandle_t app;
    (void)xTaskCreate(app_task, "app", configMINIMAL_STACK_SIZE * 4, NULL, 1, &app);
    net_start(app);
    vTaskStartScheduler();
    for (;;) {
    }
}
