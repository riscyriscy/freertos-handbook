#ifndef RADIO_WIFI_H
#define RADIO_WIFI_H

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "event_groups.h"

/* The application side of a Wi-Fi driver, as it appears in most vendor SDKs: the driver reports
   what happens to the link as events, the application owns a queue and a task that takes them,
   and the state that other tasks wait for is a group of event bits. The driver is reached
   through one function that starts a connection attempt and returns at once. */

typedef enum {
    WIFI_EVT_START = 1,
    WIFI_EVT_CONNECTED,
    WIFI_EVT_GOT_IP,
    WIFI_EVT_DISCONNECTED,
    WIFI_EVT_USER, /* any other event that shares the queue, such as a button */
} wifi_evt_id_t;

#define WIFI_BIT_CONNECTED (1u << 0)
#define WIFI_BIT_GOT_IP    (1u << 1)

/* What the handler of a DISCONNECTED event does before it tries again: sleep in the event task,
   or start a one-shot software timer and return. */
typedef enum { WIFI_HANDLER_BLOCKING, WIFI_HANDLER_DEFERRED } wifi_handler_t;

#define WIFI_MAX_ATTEMPTS 8u

typedef struct {
    uint32_t posted;                        /* events that went into the queue */
    uint32_t dropped;                       /* events that found the queue full */
    uint32_t handled;                       /* events that the event task took */
    uint32_t latency_max_ms;                /* the longest time between post and take, all events */
    uint32_t user_latency_max_ms;           /* the same for WIFI_EVT_USER */
    uint32_t attempts;                      /* connection attempts */
    uint32_t attempt_ms[WIFI_MAX_ATTEMPTS]; /* time of each attempt since wifi_stack_start() */
    uint32_t got_ip_ms;                     /* time of the first GOT_IP, or 0 */
} wifi_stats_t;

typedef void (*wifi_connect_fn)(void);

/* Creates the queue, the event group, the timer and the event task, and posts START. */
void wifi_stack_start(wifi_handler_t handler, wifi_connect_fn connect);
void wifi_stack_stop(void);

/* Called by the driver, and by anything else that shares the queue. Never blocks. Returns false
   when the queue was full and the event was lost. */
bool wifi_post(wifi_evt_id_t id, uint8_t arg);

EventGroupHandle_t wifi_bits(void);
void wifi_get_stats(wifi_stats_t *out);

/* The time to wait after the given number of failures in a row: 100 ms, doubled for each
   further failure, up to 1600 ms. */
uint32_t wifi_backoff_ms(uint32_t failures);

#endif
