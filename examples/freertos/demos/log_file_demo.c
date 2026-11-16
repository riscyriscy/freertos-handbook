#include "FreeRTOS.h"
#include "task.h"

#include "log.h"
#include "log_file.h"
#include "rt.h"

/* The log task with two sinks. The console takes the warnings and the errors. The file sink takes
   every line, and rotates through three files of at most 400 bytes. The worker logs 30 lines, which
   are more than the three files can hold, so the oldest lines are replaced. */

enum { PRIORITY_LOG = 1, PRIORITY_WORKER = 2 };
enum { RECORDS = 30, FILE_BYTES = 400, FILE_COUNT = 3 };

static log_console_t console = {.colour = false};
static log_file_t file;
static const log_sink_t sinks[] = {
    {.write = log_console_write, .context = &console, .level = LOG_LEVEL_WARN},
    {.write = log_file_write, .flush = log_file_flush, .context = &file, .level = LOG_LEVEL_DEBUG},
};

static void worker_task(void *arg)
{
    (void)arg;
    for (int n = 1; n <= RECORDS; n++) {
        LOG_INFO("record %02d of the run", n);
        if (n == 12) {
            LOG_WARN("temperature is high: %d C", 81);
        }
        if (n == 29) {
            LOG_ERROR("sensor %d did not answer", 2);
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    if (!log_flush(pdMS_TO_TICKS(100))) {
        rt_finish(1);
    }
    log_file_close(&file);
    rt_say_u32("files rotated", file.rotations);
    rt_say_u32("lines the file sink could not write", file.errors);
    log_stats_t stats;
    log_get_stats(&stats);
    rt_say_u32("lines dropped", stats.dropped);
    rt_say_u32("stack words never used by the log task", stats.stack_free);
    rt_finish(file.errors == 0u ? 0 : 1);
}

int main(void)
{
    log_file_init(&file, "log_", ".txt", FILE_BYTES, FILE_COUNT);
    const log_config_t config = {
        .sinks = sinks,
        .sink_count = sizeof sinks / sizeof sinks[0],
        .level = LOG_LEVEL_DEBUG,
        .queue_depth = 8,
        .priority = PRIORITY_LOG,
        .stack_words = 160,
    };
    if (!log_init(&config)) {
        rt_finish(2);
    }
    (void)xTaskCreate(worker_task, "worker", 256, NULL, PRIORITY_WORKER, NULL);
    vTaskStartScheduler();
    return 3;
}
