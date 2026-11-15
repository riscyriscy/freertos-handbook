#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"

#include "app.h"
#include "app_config.h"
#include "itmm.h"
#include "rt.h"

/* The three tasks. The sensor produces a reading every period and sends it to the process task.
   The process task averages a window of readings and sends the mean to the report task. The report
   task prints the results and, at the end of a test run, the margins that the run measured.

   Every task has the same shape: a loop that waits in one place, with a time out, and a check of
   every status that a call returns. */

static TaskHandle_t handles[APP_TASK_COUNT];
static volatile uint32_t dropped_samples;
static volatile uint32_t dropped_results;
static volatile uint32_t wait_timeouts;

/* A stand in for a read of the device. */
static uint32_t read_sensor(uint32_t n)
{
    return 500u + (n * 37u) % 100u;
}

static void sensor_task(void *arg)
{
    (void)arg;
    TickType_t wake = xTaskGetTickCount();
    for (uint32_t n = 1;; n++) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(APP_SENSOR_PERIOD_MS));
        itmm_msg_t m = {.sender = APP_SENSOR, .type = APP_MSG_SAMPLE, .value = read_sensor(n)};
#if APP_SELFTEST == APP_SELFTEST_ASSERT
        if (n == 3u) {
            m.type = 99; /* a type that the process task does not handle */
        }
#elif APP_SELFTEST == APP_SELFTEST_FAULT
        if (n == 3u) {
            *(volatile uint32_t *)0xA0000000u = n; /* memory that does not exist */
        }
#endif
        if (itmm_send(APP_PROCESS, &m, 0) != ITMM_OK) {
            dropped_samples++;
        }
    }
}

#if APP_SELFTEST == APP_SELFTEST_STACK
/* Uses the stack to the end, then switches to another task so that the kernel looks at it. The
   fill byte of the kernel is 0xA5, so the pad is written with another value. */
static void use_all_of_the_stack(void)
{
    volatile uint8_t pad[16];
    for (unsigned i = 0; i < sizeof pad; i++) {
        pad[i] = 0x5Au;
    }
    if (uxTaskGetStackHighWaterMark(NULL) > 2u) {
        use_all_of_the_stack();
    } else {
        vTaskDelay(1);
    }
    pad[0] = 0;
}
#endif

static void process_task(void *arg)
{
    (void)arg;
    uint32_t sum = 0;
    uint32_t count = 0;
    for (;;) {
        itmm_events_t ev =
            itmm_wait(APP_PROCESS, ITMM_EVT_MESSAGE, 0, pdMS_TO_TICKS(APP_PROCESS_WAIT_MS));
        if (ev == 0u) {
            wait_timeouts++; /* the sensor is late or stopped */
            continue;
        }
        itmm_msg_t m;
        while (itmm_receive(APP_PROCESS, &m) == ITMM_OK) {
            configASSERT(m.type == APP_MSG_SAMPLE);
            sum += m.value;
            count++;
#if APP_SELFTEST == APP_SELFTEST_STACK
            if (count == 3u) {
                use_all_of_the_stack();
            }
#endif
            if (count == APP_PROCESS_WINDOW) {
                itmm_msg_t r = {
                    .sender = APP_PROCESS, .type = APP_MSG_RESULT, .value = sum / count};
                if (itmm_send(APP_REPORT, &r, 0) != ITMM_OK) {
                    dropped_results++;
                }
                sum = 0;
                count = 0;
            }
        }
    }
}

static void say_margin(const char *name, TaskHandle_t task)
{
    rt_say_u32(name, (uint32_t)uxTaskGetStackHighWaterMark(task));
}

/* The margins of the run: the words that no task used, the heap and the counters of trouble. */
static void say_summary(void)
{
    rt_say("stack words that were never used, by task");
    say_margin(APP_SENSOR_NAME, handles[APP_SENSOR]);
    say_margin(APP_PROCESS_NAME, handles[APP_PROCESS]);
    say_margin(APP_REPORT_NAME, handles[APP_REPORT]);
    say_margin("idle", xTaskGetIdleTaskHandle());
    say_margin("timer", xTimerGetTimerDaemonTaskHandle());
    rt_say_u32("heap bytes free", (uint32_t)xPortGetFreeHeapSize());
    rt_say_u32("heap bytes free at the lowest", (uint32_t)xPortGetMinimumEverFreeHeapSize());
    rt_say_u32("samples dropped", dropped_samples);
    rt_say_u32("results dropped", dropped_results);
    rt_say_u32("waits of the process task that timed out", wait_timeouts);
    rt_say_u32("calls of the idle hook", app_idle_calls);
}

static void report_task(void *arg)
{
    (void)arg;
    uint32_t results = 0;
    for (;;) {
        itmm_events_t ev =
            itmm_wait(APP_REPORT, ITMM_EVT_MESSAGE, 0, pdMS_TO_TICKS(APP_REPORT_WAIT_MS));
        if (ev == 0u) {
            rt_say("no result for a long time");
            continue;
        }
        itmm_msg_t m;
        while (itmm_receive(APP_REPORT, &m) == ITMM_OK) {
            results++;
            rt_say_u32("mean of the window", m.value);
#if APP_SELFTEST == APP_SELFTEST_MALLOC
            if (results == 2u) {
                (void)pvPortMalloc(configTOTAL_HEAP_SIZE); /* more than the heap can ever hold */
            }
#endif
        }
        if (results >= APP_REPORT_RESULTS) {
            say_summary();
            rt_finish(0); /* the test run ends here; a product keeps running */
        }
    }
}

typedef struct {
    TaskFunction_t entry;
    const char *name;
    uint16_t stack_words;
    UBaseType_t priority;
} task_def_t;

/* One row for each task, in the order of the task numbers of app_config.h. */
static const task_def_t table[APP_TASK_COUNT] = {
    [APP_SENSOR] = {sensor_task, APP_SENSOR_NAME, APP_SENSOR_STACK_WORDS, APP_SENSOR_PRIORITY},
    [APP_PROCESS] = {process_task, APP_PROCESS_NAME, APP_PROCESS_STACK_WORDS, APP_PROCESS_PRIORITY},
    [APP_REPORT] = {report_task, APP_REPORT_NAME, APP_REPORT_STACK_WORDS, APP_REPORT_PRIORITY},
};

void app_tasks_create(void)
{
    for (unsigned i = 0; i < APP_TASK_COUNT; i++) {
        if (xTaskCreate(table[i].entry, table[i].name, table[i].stack_words, NULL,
                        table[i].priority, &handles[i]) != pdPASS) {
            app_fatal(APP_EXIT_FATAL, "a task could not be created: the heap is too small");
        }
    }
}
