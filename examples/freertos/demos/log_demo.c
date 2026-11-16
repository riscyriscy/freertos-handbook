#include "FreeRTOS.h"
#include "task.h"

#include "log.h"
#include "rt.h"

/* The log task at work. Two tasks log: the worker at priority 2 and an urgent task at priority 3.
   The log task has priority 1, so it runs only when both of them wait. The program shows the level
   filter, the line format, a long line and a line with a line feed, a burst that overflows the
   queue, the counters, and the flush of a failure handler. */

enum { PRIORITY_LOG = 1, PRIORITY_WORKER = 2, PRIORITY_URGENT = 3 };
enum { BURST_LINES = 40, QUEUE_DEPTH = 16 };

static TaskHandle_t urgent;
static log_console_t console = {.colour = false};
static const log_sink_t sinks[] = {
    {.write = log_console_write, .context = &console, .level = LOG_LEVEL_DEBUG},
};

static void urgent_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(50));
    /* More lines than the queue holds, with no wait: the log task cannot run in between. */
    for (int n = 1; n <= BURST_LINES; n++) {
        LOG_INFO("burst line %d", n);
    }
    vTaskSuspend(NULL);
}

static void worker_task(void *arg)
{
    (void)arg;

    /* The cost of one call is the words of stack that the first call uses below the start. */
    UBaseType_t before = uxTaskGetStackHighWaterMark(NULL);
    LOG_INFO("worker started");
    UBaseType_t after = uxTaskGetStackHighWaterMark(NULL);

    for (int n = 1; n <= 3; n++) {
        LOG_INFO("sample %d is %d", n, 500 + n * 7);
        LOG_DEBUG("raw value of sample %d is %d", n, 4000 + n);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    LOG_WARN("temperature is %d.%d C", 71, 5);
    LOG_ERROR("sensor %d did not answer", 2);

    log_set_level(LOG_LEVEL_DEBUG);
    LOG_DEBUG("debug lines are on now");

    LOG_INFO("one call, two lines\r\nthe second line is joined to the first");
    char text[121];
    for (unsigned i = 0; i < sizeof text - 1u; i++) {
        text[i] = (char)('a' + i % 26u);
    }
    text[sizeof text - 1u] = '\0';
    LOG_WARN("%s", text);
    log_raw("-- a raw line has no prefix and no change --");

    vTaskDelay(
        pdMS_TO_TICKS(100)); /* the urgent task makes its burst, and then the log task runs */

    log_stats_t stats;
    log_get_stats(&stats);
    LOG_INFO("lines written %lu, filtered %lu, dropped %lu, clipped %lu",
             (unsigned long)stats.written, (unsigned long)stats.filtered,
             (unsigned long)stats.dropped, (unsigned long)stats.clipped);
    LOG_INFO("most lines in the queue at once: %lu of %d", (unsigned long)stats.high_water,
             QUEUE_DEPTH);
    LOG_INFO("stack words never used by the log task: %lu", (unsigned long)stats.stack_free);
    LOG_INFO("stack words that the first call used: %lu", (unsigned long)(before - after));
    LOG_INFO("stack words never used by the urgent task: %lu",
             (unsigned long)uxTaskGetStackHighWaterMark(urgent));
    LOG_INFO("stack words never used by the worker: %lu",
             (unsigned long)uxTaskGetStackHighWaterMark(NULL));
    /* What a call costs the task that makes it: a call that the level stops, and a call that
       formats a line and posts it. */
    log_set_level(LOG_LEVEL_INFO);
    uint32_t start = rt_now_us();
    LOG_DEBUG("never written");
    uint32_t stopped_us = rt_now_us() - start;
    start = rt_now_us();
    LOG_INFO("a line that is written");
    uint32_t written_us = rt_now_us() - start;
    LOG_INFO("microseconds in the caller: %lu stopped, %lu written", (unsigned long)stopped_us,
             (unsigned long)written_us);

    if (!log_flush(pdMS_TO_TICKS(100))) {
        rt_finish(1);
    }

    /* A failure handler runs with interrupts off, so the log task cannot run. The lines that it
       logs wait in the queue, and log_panic_flush() writes them from the handler. */
    taskDISABLE_INTERRUPTS();
    LOG_ERROR("fatal: this line waits in the queue");
    LOG_ERROR("fatal: and so does this one");
    log_panic_flush();
    rt_finish(0);
}

int main(void)
{
    const log_config_t config = {
        .sinks = sinks,
        .sink_count = sizeof sinks / sizeof sinks[0],
        .level = LOG_LEVEL_INFO,
        .queue_depth = QUEUE_DEPTH,
        .priority = PRIORITY_LOG,
        .stack_words = 224,
    };
    if (!log_init(&config)) {
        rt_finish(2);
    }
    LOG_INFO("start-up: the scheduler has not started");

    (void)xTaskCreate(worker_task, "worker", 256, NULL, PRIORITY_WORKER, NULL);
    (void)xTaskCreate(urgent_task, "urgent", 200, NULL, PRIORITY_URGENT, &urgent);
    vTaskStartScheduler();
    return 3;
}
