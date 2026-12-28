#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "rt.h"

/* Publish and subscribe. A publisher sends a message by topic and does not know who reads it. Each
   subscriber has its own queue and a mask of the topics that it wants. A full queue loses the
   message for that subscriber only, and the loss is counted. */

typedef enum { TOPIC_READING, TOPIC_ALARM } topic_t;

typedef struct {
    topic_t topic;
    uint32_t value;
} message_t;

typedef struct {
    const char *name;
    uint32_t topics;    /* one bit for each topic */
    uint32_t handle_ms; /* time that the subscriber spends on a message */
    QueueHandle_t inbox;
    uint32_t received;
    uint32_t dropped;
} subscriber_t;

#define TOPIC_BIT(t)    (1u << (t))
#define MAX_SUBSCRIBERS 4u

static subscriber_t *subscribers[MAX_SUBSCRIBERS];
static unsigned subscriber_count;

/* Called before the scheduler starts, so the list needs no lock. */
static void subscribe(subscriber_t *s)
{
    configASSERT(subscriber_count < MAX_SUBSCRIBERS);
    s->inbox = xQueueCreate(4, sizeof(message_t));
    configASSERT(s->inbox != NULL);
    subscribers[subscriber_count++] = s;
}

static void publish(const message_t *m)
{
    for (unsigned i = 0; i < subscriber_count; i++) {
        subscriber_t *s = subscribers[i];
        if ((s->topics & TOPIC_BIT(m->topic)) == 0u) {
            continue;
        }
        if (xQueueSend(s->inbox, m, 0) != pdTRUE) {
            taskENTER_CRITICAL();
            s->dropped++;
            taskEXIT_CRITICAL();
        }
    }
}

static void subscriber_task(void *arg)
{
    subscriber_t *s = arg;
    for (;;) {
        message_t m;
        (void)xQueueReceive(s->inbox, &m, portMAX_DELAY);
        s->received++;
        vTaskDelay(pdMS_TO_TICKS(s->handle_ms));
    }
}

static subscriber_t display = {
    .name = "display", .topics = TOPIC_BIT(TOPIC_READING), .handle_ms = 1};
static subscriber_t logger = {
    .name = "logger", .topics = TOPIC_BIT(TOPIC_READING) | TOPIC_BIT(TOPIC_ALARM), .handle_ms = 25};
static subscriber_t siren = {.name = "siren", .topics = TOPIC_BIT(TOPIC_ALARM), .handle_ms = 1};

/* 20 readings, one every 10 ms. Every fifth is above the limit and raises an alarm too. */
static void sensor_task(void *arg)
{
    (void)arg;
    TickType_t wake = xTaskGetTickCount();
    for (uint32_t i = 1; i <= 20u; i++) {
        message_t m = {.topic = TOPIC_READING, .value = i};
        publish(&m);
        if (i % 5u == 0u) {
            m.topic = TOPIC_ALARM;
            publish(&m);
        }
        (void)xTaskDelayUntil(&wake, pdMS_TO_TICKS(10));
    }
    rt_say("publisher done, never blocked");
    vTaskDelay(pdMS_TO_TICKS(200)); /* the subscribers empty their queues */
    for (unsigned i = 0; i < subscriber_count; i++) {
        rt_say_str("subscriber", subscribers[i]->name);
        rt_say_u32("  received", subscribers[i]->received);
        rt_say_u32("  dropped", subscribers[i]->dropped);
    }
    rt_finish(0);
}

int main(void)
{
    subscriber_t *const all[] = {&display, &logger, &siren};
    for (unsigned i = 0; i < 3u; i++) {
        subscribe(all[i]);
        (void)xTaskCreate(subscriber_task, all[i]->name, configMINIMAL_STACK_SIZE, all[i], 2, NULL);
    }
    (void)xTaskCreate(sensor_task, "sensor", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
