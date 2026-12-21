#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "event_groups.h"
#include "task.h"

#include "radio_fake.h"
#include "radio_wifi.h"

/* An access point refuses the first four connection attempts. The event task of the stack shares
   its queue with a task that posts an event every 25 ms, as a button or a sensor would. The
   program runs with a handler that sleeps for the back-off time inside the event task and with a
   handler that starts a timer and returns:

       wifi_events blocking
       wifi_events deferred                                                                  */

static volatile bool stop_ticker;

static void ticker_task(void *arg)
{
    (void)arg;
    while (!stop_ticker) {
        (void)wifi_post(WIFI_EVT_USER, 0u);
        vTaskDelay(pdMS_TO_TICKS(25));
    }
    vTaskDelete(NULL);
}

static void main_task(void *arg)
{
    wifi_handler_t handler = *(wifi_handler_t *)arg;
    fake_wifi_cfg_t cfg = {.connect_ms = 30, .ip_ms = 40, .refuse_first = 4};
    fake_wifi_start(&cfg);
    printf("handler of DISCONNECTED: %s\n",
           handler == WIFI_HANDLER_BLOCKING ? "sleeps in the event task" : "starts a timer");
    wifi_stack_start(handler, fake_wifi_connect);
    (void)xTaskCreate(ticker_task, "ticker", configMINIMAL_STACK_SIZE, NULL, 2, NULL);

    EventBits_t bits =
        xEventGroupWaitBits(wifi_bits(), WIFI_BIT_GOT_IP, pdFALSE, pdTRUE, pdMS_TO_TICKS(10000));
    vTaskDelay(pdMS_TO_TICKS(100)); /* let the queue drain */
    stop_ticker = true;
    vTaskDelay(pdMS_TO_TICKS(30));

    wifi_stats_t s;
    wifi_get_stats(&s);
    printf("got an address: %s, %u ms after the start\n",
           (bits & WIFI_BIT_GOT_IP) != 0u ? "yes" : "no", (unsigned)s.got_ip_ms);
    printf("attempt  started at (ms)  after the one before (ms)\n");
    for (unsigned i = 0; i < s.attempts && i < WIFI_MAX_ATTEMPTS; i++) {
        unsigned wait = (i == 0u) ? 0u : (unsigned)(s.attempt_ms[i] - s.attempt_ms[i - 1u]);
        printf("%7u  %15u  %25u\n", i + 1u, (unsigned)s.attempt_ms[i], wait);
    }
    printf("events: %u posted, %u dropped, %u handled\n", (unsigned)s.posted, (unsigned)s.dropped,
           (unsigned)s.handled);
    printf("longest wait of a user event in the queue: %u ms\n", (unsigned)s.user_latency_max_ms);
    fflush(stdout);
    exit(0);
}

int main(int argc, char **argv)
{
    static wifi_handler_t handler = WIFI_HANDLER_DEFERRED;
    if (argc > 1 && strcmp(argv[1], "blocking") == 0) {
        handler = WIFI_HANDLER_BLOCKING;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    (void)xTaskCreate(main_task, "main", configMINIMAL_STACK_SIZE, &handler, 1, NULL);
    vTaskStartScheduler();
    return 2;
}
