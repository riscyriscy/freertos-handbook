#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "rt.h"
#include "rt_cyc.h"
#include "trace.h"

/* Four tasks and an interrupt, recorded in the trace buffer for 100 ms and written out as text.
   The interrupt stands for a sensor that delivers a sample every 10 ms. The filter task takes
   each sample and works on it for 1.5 ms. Every fifth sample it sends a report to the comms task,
   which works on it for 6 ms. The logger has the lowest priority. tools/trace_decode.py turns the
   output into a timeline. */

typedef struct {
    uint32_t seq;
} sample_t;

static QueueHandle_t samples;
static QueueHandle_t reports;
static volatile uint32_t produced;

void vApplicationTickHook(void)
{
    static uint32_t ticks;
    if (++ticks % 10u == 0u) {
        rt_irq_pend(0);
    }
}

void Irq0_Handler(void)
{
    trace_event(TRACE_ISR_ENTER, 0);
    BaseType_t woken = pdFALSE;
    sample_t s = {++produced};
    (void)xQueueSendFromISR(samples, &s, &woken);
    trace_event(TRACE_ISR_EXIT, 0);
    portYIELD_FROM_ISR(woken);
}

static void filter_task(void *arg)
{
    (void)arg;
    sample_t s;
    for (;;) {
        (void)xQueueReceive(samples, &s, portMAX_DELAY);
        rt_busy_us(1500);
        if (s.seq % 5u == 0u) {
            (void)xQueueSend(reports, &s, 0);
        }
    }
}

static void comms_task(void *arg)
{
    (void)arg;
    sample_t s;
    for (;;) {
        (void)xQueueReceive(reports, &s, portMAX_DELAY);
        rt_busy_us(6000);
    }
}

static void logger_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(20));
        rt_busy_us(3000);
    }
}

static void monitor_task(void *arg)
{
    (void)arg;
    /* The cost of one record: 100 calls, read from the SysTick counter. */
    uint32_t start = rt_cyc_now();
    for (unsigned i = 0; i < 100u; i++) {
        trace_event(TRACE_MARK, i);
    }
    uint32_t per_event = rt_cyc_since(start) / 100u;
    trace_reset();

    vTaskDelay(pdMS_TO_TICKS(100));
    trace_stop();
    rt_say_u32("cycles for one trace record", per_event);
    rt_say_u32("records in the buffer", trace_count());
    rt_say_u32("bytes in the buffer", TRACE_RECORDS * 12u);
    rt_say_u32("samples produced", produced);
    trace_dump();
    rt_finish(0);
}

int main(void)
{
    samples = xQueueCreate(4, sizeof(sample_t));
    reports = xQueueCreate(2, sizeof(sample_t));
    rt_irq_setup(0, 192);
    (void)xTaskCreate(filter_task, "filter", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    (void)xTaskCreate(comms_task, "comms", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    (void)xTaskCreate(logger_task, "logger", configMINIMAL_STACK_SIZE, NULL, 1, NULL);
    (void)xTaskCreate(monitor_task, "monitor", configMINIMAL_STACK_SIZE, NULL, 4, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
