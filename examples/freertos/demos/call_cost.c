#include "FreeRTOS.h"
#include "event_groups.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"
#include "timers.h"

#include "rt.h"
#include "rt_cyc.h"

/* The cost of the common kernel calls, in cycles of the 25 MHz clock. Each call, or each pair of
   calls that undo each other, runs N times between two readings of the SysTick counter. The cost of
   an empty loop is subtracted. Five runs give the best and the worst. */

#define N    16u
#define RUNS 5u

static uint32_t base;

static void report(const char *label, uint32_t best, uint32_t worst)
{
    char line[RT_FMT_MAX + 1];
    unsigned n = rt_fmt_pad(line, rt_fmt_str(line, 0, label), 52);
    n = rt_fmt_u32(line, n, best, 6);
    n = rt_fmt_u32(line, n, worst, 6);
    line[n] = '\0';
    rt_say(line);
}

#define MEASURE(label, body)                                                                       \
    do {                                                                                           \
        uint32_t low = 0xFFFFFFFFu;                                                                \
        uint32_t high = 0;                                                                         \
        for (unsigned run = 0; run < RUNS; run++) {                                                \
            uint32_t start = rt_cyc_now();                                                         \
            for (unsigned i = 0; i < N; i++) {                                                     \
                body;                                                                              \
            }                                                                                      \
            uint32_t c = rt_cyc_since(start) / N;                                                  \
            c = (c > base) ? c - base : 0u;                                                        \
            if (c < low) {                                                                         \
                low = c;                                                                           \
            }                                                                                      \
            if (c > high) {                                                                        \
                high = c;                                                                          \
            }                                                                                      \
        }                                                                                          \
        report(label, low, high);                                                                  \
    } while (0)

static QueueHandle_t q_plain;
static QueueHandle_t q_wake;
static SemaphoreHandle_t sem;
static SemaphoreHandle_t mtx;
static EventGroupHandle_t eg;
static TimerHandle_t tmr;

static void nothing(TimerHandle_t t)
{
    (void)t;
}

/* A task above the measuring task. It waits on q_wake, so a send makes it run at once. */
static void receiver(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t item;
        (void)xQueueReceive(q_wake, &item, portMAX_DELAY);
    }
}

static void measure(void *arg)
{
    (void)arg;
    uint32_t floor_cycles = 0xFFFFFFFFu;
    for (unsigned run = 0; run < RUNS; run++) {
        uint32_t start = rt_cyc_now();
        for (unsigned i = 0; i < N; i++) {
            __asm volatile("" ::: "memory");
        }
        uint32_t c = rt_cyc_since(start) / N;
        if (c < floor_cycles) {
            floor_cycles = c;
        }
    }
    base = floor_cycles;
    rt_say_u32("cycles of the empty loop that every line below has subtracted", base);
    rt_say("operation                                            best worst");
    uint32_t item = 7;
    uint32_t out;
    void *block;

    MEASURE("xTaskGetTickCount", (void)xTaskGetTickCount());
    MEASURE("taskENTER_CRITICAL and taskEXIT_CRITICAL", {
        taskENTER_CRITICAL();
        taskEXIT_CRITICAL();
    });
    MEASURE("vTaskSuspendAll and xTaskResumeAll", {
        vTaskSuspendAll();
        (void)xTaskResumeAll();
    });
    MEASURE("xQueueSend and xQueueReceive, no waiter", {
        (void)xQueueSend(q_plain, &item, 0);
        (void)xQueueReceive(q_plain, &out, 0);
    });
    MEASURE("xSemaphoreGive and xSemaphoreTake, binary", {
        (void)xSemaphoreGive(sem);
        (void)xSemaphoreTake(sem, 0);
    });
    MEASURE("xSemaphoreTake and xSemaphoreGive, mutex", {
        (void)xSemaphoreTake(mtx, 0);
        (void)xSemaphoreGive(mtx);
    });
    MEASURE("xTaskNotifyGive and ulTaskNotifyTake, to itself", {
        (void)xTaskNotifyGive(xTaskGetCurrentTaskHandle());
        (void)ulTaskNotifyTake(pdTRUE, 0);
    });
    MEASURE("xEventGroupSetBits and xEventGroupClearBits", {
        (void)xEventGroupSetBits(eg, 1u);
        (void)xEventGroupClearBits(eg, 1u);
    });
    MEASURE("pvPortMalloc(64) and vPortFree", {
        block = pvPortMalloc(64);
        vPortFree(block);
    });
    MEASURE("xQueueSend that wakes a higher task, with receive",
            (void)xQueueSend(q_wake, &item, 0));
    MEASURE("xTimerReset, the timer task runs", (void)xTimerReset(tmr, 0));
    rt_finish(0);
}

int main(void)
{
    q_plain = xQueueCreate(4, sizeof(uint32_t));
    q_wake = xQueueCreate(4, sizeof(uint32_t));
    sem = xSemaphoreCreateBinary();
    mtx = xSemaphoreCreateMutex();
    eg = xEventGroupCreate();
    tmr = xTimerCreate("t", pdMS_TO_TICKS(1000), pdFALSE, NULL, nothing);
    (void)xTaskCreate(receiver, "recv", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    (void)xTaskCreate(measure, "measure", 2u * configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
