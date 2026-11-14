#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "timers.h"

#include "rt.h"

/* The depth of a queue against a burst of messages. A software timer, which runs at a higher
   priority than the consumer and does not wait for it, delivers a burst of 5 messages in each of 4
   consecutive ticks, every 20 ticks. The consumer needs 400 microseconds for a message. Each run
   uses a queue of another length and reports the messages that did not fit, the greatest depth and
   the greatest time that a message waited. */

#define BURST_TICKS  4u
#define PER_TICK     5u
#define PERIOD_TICKS 20u
#define BURSTS       5u
#define SERVICE_US   400u

typedef struct {
    uint32_t sent_at_us;
} message_t;

static QueueHandle_t queue;
static volatile uint32_t sent;
static volatile uint32_t dropped;
static volatile uint32_t deepest;
static volatile uint32_t received;
static volatile uint32_t longest_wait_us;
static volatile uint32_t tick_number;
static TaskHandle_t driver_task;

static void source(TimerHandle_t t)
{
    (void)t;
    uint32_t phase = tick_number % PERIOD_TICKS;
    if (tick_number < BURSTS * PERIOD_TICKS && phase < BURST_TICKS) {
        for (unsigned i = 0; i < PER_TICK; i++) {
            message_t m = {rt_now_us()};
            sent++;
            if (xQueueSend(queue, &m, 0) != pdTRUE) {
                dropped++;
            } else {
                uint32_t depth = (uint32_t)uxQueueMessagesWaiting(queue);
                if (depth > deepest) {
                    deepest = depth;
                }
            }
        }
    }
    tick_number++;
    if (tick_number == BURSTS * PERIOD_TICKS + PERIOD_TICKS) {
        (void)xTaskNotifyGive(driver_task);
    }
}

static void consumer(void *arg)
{
    (void)arg;
    for (;;) {
        message_t m;
        (void)xQueueReceive(queue, &m, portMAX_DELAY);
        uint32_t wait = rt_now_us() - m.sent_at_us;
        if (wait > longest_wait_us) {
            longest_wait_us = wait;
        }
        rt_busy_us(SERVICE_US);
        received++;
    }
}

static void driver(void *arg)
{
    (void)arg;
    static const uint32_t lengths[] = {4, 8, 12, 16, 24};
    rt_say("length  sent  dropped  deepest  wait us");
    for (unsigned k = 0; k < sizeof lengths / sizeof lengths[0]; k++) {
        queue = xQueueCreate(lengths[k], sizeof(message_t));
        sent = dropped = deepest = received = longest_wait_us = 0;
        tick_number = 0;
        TaskHandle_t c;
        (void)xTaskCreate(consumer, "consumer", configMINIMAL_STACK_SIZE, NULL, 2, &c);
        TimerHandle_t tm = xTimerCreate("source", 1, pdTRUE, NULL, source);
        (void)xTimerStart(tm, 0);
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        (void)xTimerStop(tm, portMAX_DELAY);
        (void)xTimerDelete(tm, portMAX_DELAY);
        vTaskDelete(c);
        vQueueDelete(queue);

        char line[64];
        unsigned n = 0;
        uint32_t v[5] = {lengths[k], sent, dropped, deepest, longest_wait_us};
        static const unsigned width[5] = {6, 6, 9, 9, 10};
        for (unsigned f = 0; f < 5u; f++) {
            char digits[11];
            unsigned d = 0;
            uint32_t x = v[f];
            do {
                digits[d++] = (char)('0' + x % 10u);
                x /= 10u;
            } while (x != 0u);
            for (unsigned pad = d; pad < width[f]; pad++) {
                line[n++] = ' ';
            }
            while (d != 0u) {
                line[n++] = digits[--d];
            }
        }
        line[n] = '\0';
        rt_say(line);
    }
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(driver, "driver", 2u * configMINIMAL_STACK_SIZE, NULL, 3, &driver_task);
    vTaskStartScheduler();
    for (;;) {
    }
}
