#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "rt.h"

#include <string.h>

/* A pipeline of three stages that hands buffers on by pointer. A buffer has one owner at a time:
   the task that took its pointer from a queue. The last stage returns it to the queue of free
   buffers. REUSE_EARLY 1 is the mistake: the source takes the buffers in turn, free or not. */

#ifndef BUFFERS
#define BUFFERS 3u
#endif
#ifndef REUSE_EARLY
#define REUSE_EARLY 0
#endif

#define BLOCKS      40u
#define BLOCK_BYTES 64u
#define KEY         0x5Au

typedef struct {
    uint32_t number;
    uint8_t data[BLOCK_BYTES];
} block_t;

static block_t pool[BUFFERS];
static QueueHandle_t free_q, filter_q, send_q;
static uint32_t lost, delivered, damaged;

/* A block is ready every 5 ms, as from a DMA channel. The source never waits for a buffer. */
static void source_task(void *arg)
{
    (void)arg;
    TickType_t wake = xTaskGetTickCount();
    for (uint32_t n = 0; n < BLOCKS; n++) {
        block_t *b = NULL;
#if REUSE_EARLY
        b = &pool[n % BUFFERS];
#else
        (void)xQueueReceive(free_q, &b, 0);
#endif
        if (b == NULL) {
            lost++;
        } else {
            b->number = n;
            memset(b->data, (int)n, BLOCK_BYTES);
            (void)xQueueSend(filter_q, &b, portMAX_DELAY);
        }
        (void)xTaskDelayUntil(&wake, pdMS_TO_TICKS(5));
    }
    vTaskDelay(pdMS_TO_TICKS(200)); /* the later stages finish */
    rt_say_u32("blocks produced", BLOCKS);
    rt_say_u32("blocks delivered", delivered);
    rt_say_u32("lost for want of a free buffer", lost);
    rt_say_u32("delivered damaged", damaged);
    rt_finish(0);
}

/* Changes the block where it lies. */
static void filter_task(void *arg)
{
    (void)arg;
    for (;;) {
        block_t *b;
        (void)xQueueReceive(filter_q, &b, portMAX_DELAY);
        rt_busy_us(1000);
        for (unsigned i = 0; i < BLOCK_BYTES; i++) {
            b->data[i] ^= KEY;
        }
        (void)xQueueSend(send_q, &b, portMAX_DELAY);
    }
}

/* Sends over a link that takes 3 ms for a block and stalls once for 30 ms. */
static void sink_task(void *arg)
{
    (void)arg;
    for (;;) {
        block_t *b;
        (void)xQueueReceive(send_q, &b, portMAX_DELAY);
        uint32_t number = b->number;
        vTaskDelay(pdMS_TO_TICKS(number == 10u ? 30u : 3u));
        for (unsigned i = 0; i < BLOCK_BYTES; i++) {
            if (b->data[i] != (uint8_t)(number ^ KEY)) {
                damaged++;
                break;
            }
        }
        delivered++;
#if !REUSE_EARLY
        (void)xQueueSend(free_q, &b, 0); /* the last use: give the buffer back */
#endif
    }
}

int main(void)
{
    free_q = xQueueCreate(BUFFERS, sizeof(block_t *));
    filter_q = xQueueCreate(BUFFERS, sizeof(block_t *));
    send_q = xQueueCreate(BUFFERS, sizeof(block_t *));
    for (unsigned i = 0; i < BUFFERS; i++) {
        block_t *b = &pool[i];
        (void)xQueueSend(free_q, &b, 0);
    }
    (void)xTaskCreate(source_task, "source", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    (void)xTaskCreate(filter_task, "filter", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    (void)xTaskCreate(sink_task, "sink", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
