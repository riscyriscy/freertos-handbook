#include "radio_wifi.h"

#include <string.h>

#include "queue.h"
#include "task.h"
#include "timers.h"

#define BACKOFF_BASE_MS 100u
#define BACKOFF_MAX_MS  1600u
#define EVENT_DEPTH     8u

typedef struct {
    uint8_t id;
    uint8_t arg;
    TickType_t stamp;
} event_t;

static struct {
    wifi_handler_t handler;
    wifi_connect_fn connect;
    QueueHandle_t queue;
    EventGroupHandle_t bits;
    TimerHandle_t retry;
    TaskHandle_t task;
    TickType_t start;
    uint32_t failures;
    wifi_stats_t stats;
} W;

uint32_t wifi_backoff_ms(uint32_t failures)
{
    if (failures >= 5u) {
        return BACKOFF_MAX_MS;
    }
    uint32_t ms = BACKOFF_BASE_MS << failures;
    return (ms > BACKOFF_MAX_MS) ? BACKOFF_MAX_MS : ms;
}

static uint32_t ticks_to_ms(TickType_t ticks)
{
    return (uint32_t)(ticks * 1000u / configTICK_RATE_HZ);
}

static uint32_t since_start_ms(void)
{
    return ticks_to_ms(xTaskGetTickCount() - W.start);
}

static void connect_now(void)
{
    if (W.stats.attempts < WIFI_MAX_ATTEMPTS) {
        W.stats.attempt_ms[W.stats.attempts] = since_start_ms();
    }
    W.stats.attempts++;
    W.connect();
}

/* The timer task runs this. It only asks the driver to start an attempt, which returns at once. */
static void retry_expired(TimerHandle_t timer)
{
    (void)timer;
    connect_now();
}

static void on_disconnected(void)
{
    (void)xEventGroupClearBits(W.bits, WIFI_BIT_CONNECTED | WIFI_BIT_GOT_IP);
    uint32_t wait_ms = wifi_backoff_ms(W.failures++);
    if (W.handler == WIFI_HANDLER_BLOCKING) {
        vTaskDelay(pdMS_TO_TICKS(wait_ms));
        connect_now();
    } else {
        (void)xTimerChangePeriod(W.retry, pdMS_TO_TICKS(wait_ms), portMAX_DELAY);
    }
}

static void event_task(void *arg)
{
    (void)arg;
    event_t e;
    for (;;) {
        if (xQueueReceive(W.queue, &e, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        uint32_t late = ticks_to_ms(xTaskGetTickCount() - e.stamp);
        if (late > W.stats.latency_max_ms) {
            W.stats.latency_max_ms = late;
        }
        if (e.id == WIFI_EVT_USER && late > W.stats.user_latency_max_ms) {
            W.stats.user_latency_max_ms = late;
        }
        W.stats.handled++;
        switch (e.id) {
        case WIFI_EVT_START:
            connect_now();
            break;
        case WIFI_EVT_CONNECTED:
            (void)xEventGroupSetBits(W.bits, WIFI_BIT_CONNECTED);
            break;
        case WIFI_EVT_GOT_IP:
            W.failures = 0u;
            if (W.stats.got_ip_ms == 0u) {
                W.stats.got_ip_ms = since_start_ms();
            }
            (void)xEventGroupSetBits(W.bits, WIFI_BIT_GOT_IP);
            break;
        case WIFI_EVT_DISCONNECTED:
            on_disconnected();
            break;
        default:
            break;
        }
    }
}

bool wifi_post(wifi_evt_id_t id, uint8_t arg)
{
    event_t e = {.id = (uint8_t)id, .arg = arg, .stamp = xTaskGetTickCount()};
    if (xQueueSend(W.queue, &e, 0) != pdTRUE) {
        W.stats.dropped++;
        return false;
    }
    W.stats.posted++;
    return true;
}

void wifi_stack_start(wifi_handler_t handler, wifi_connect_fn connect)
{
    memset(&W, 0, sizeof W);
    W.handler = handler;
    W.connect = connect;
    W.start = xTaskGetTickCount();
    W.queue = xQueueCreate(EVENT_DEPTH, sizeof(event_t));
    W.bits = xEventGroupCreate();
    W.retry = xTimerCreate("retry", pdMS_TO_TICKS(BACKOFF_BASE_MS), pdFALSE, NULL, retry_expired);
    (void)xTaskCreate(event_task, "wifi_evt", configMINIMAL_STACK_SIZE, NULL, 2, &W.task);
    (void)wifi_post(WIFI_EVT_START, 0);
}

void wifi_stack_stop(void)
{
    vTaskDelete(W.task);
    (void)xTimerDelete(W.retry, portMAX_DELAY);
    vQueueDelete(W.queue);
    vEventGroupDelete(W.bits);
}

EventGroupHandle_t wifi_bits(void)
{
    return W.bits;
}

void wifi_get_stats(wifi_stats_t *out)
{
    *out = W.stats;
}
