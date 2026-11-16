#include "log.h"

#include <stdarg.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "platform.h"

/* One line on its way from a task to the log task. The text has no end of line characters. */
typedef struct {
    uint8_t level;
    uint8_t length;
    char text[LOG_LINE_MAX];
} log_record_t;

static const char *const level_names[] = {
    [LOG_LEVEL_NONE] = "NONE", [LOG_LEVEL_ERROR] = "ERROR", [LOG_LEVEL_WARN] = "WARN",
    [LOG_LEVEL_INFO] = "INFO", [LOG_LEVEL_DEBUG] = "DEBUG",
};

static log_config_t config;
static QueueHandle_t queue;
static TaskHandle_t log_task_handle;
static volatile log_level_t current_level;

/* Counters that tasks of every priority and the log task change. A short critical section keeps
   each change whole. */
static log_stats_t stats;
static volatile uint32_t posted; /* lines that were put in the queue */
static volatile uint32_t done;   /* lines that the log task has finished */
static volatile uint32_t lost_reported;
static volatile uint32_t heartbeat;

static void count(volatile uint32_t *counter)
{
    taskENTER_CRITICAL();
    (*counter)++;
    taskEXIT_CRITICAL();
}

const char *log_colour(log_level_t level)
{
    switch (level) {
    case LOG_LEVEL_ERROR:
        return "\x1b[91;1m"; /* bright red */
    case LOG_LEVEL_WARN:
        return "\x1b[95;1m"; /* bright magenta */
    default:
        return "";
    }
}

void log_console_write(void *context, log_level_t level, const char *line, size_t length)
{
    (void)length;
    const log_console_t *console = context;
    const char *colour = console->colour ? log_colour(level) : "";
    if (colour[0] != '\0') {
        plat_write(colour);
    }
    plat_write(line);
    if (colour[0] != '\0') {
        plat_write(LOG_COLOUR_RESET);
    }
    plat_write("\n"); /* a UART sink ends the line with "\r\n" */
}

static void dispatch(log_level_t level, const char *line, size_t length)
{
    for (size_t i = 0; i < config.sink_count; i++) {
        if (level <= config.sinks[i].level) {
            config.sinks[i].write(config.sinks[i].context, level, line, length);
        }
    }
    count(&stats.written);
}

static void flush_sinks(void)
{
    for (size_t i = 0; i < config.sink_count; i++) {
        if (config.sinks[i].flush != NULL) {
            config.sinks[i].flush(config.sinks[i].context);
        }
    }
}

/* Writes the line into text, which holds LOG_LINE_MAX bytes, and returns its length. */
static size_t format_line(char *text, log_level_t level, bool raw, const char *format, va_list args)
{
    size_t n = 0;
    if (!raw) {
        /* Before the scheduler starts there is no current task to name. */
        const char *who =
            xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED ? "init" : pcTaskGetName(NULL);
        uint64_t ms = (uint64_t)xTaskGetTickCount() * 1000u / configTICK_RATE_HZ;
        int r = snprintf(text, LOG_LINE_MAX, "%10lu %-5s <%-8s> ", (unsigned long)ms,
                         level_names[level], who);
        n = r < 0 ? 0u : (size_t)r;
        if (n >= LOG_LINE_MAX) {
            n = LOG_LINE_MAX - 1u;
        }
    }
    int r = vsnprintf(text + n, LOG_LINE_MAX - n, format, args);
    if (r < 0) {
        text[n] = '\0';
    } else if ((size_t)r >= LOG_LINE_MAX - n) {
        n = LOG_LINE_MAX - 1u; /* the text was cut: end it with three dots */
        text[n - 3u] = '.';
        text[n - 2u] = '.';
        text[n - 1u] = '.';
        count(&stats.clipped);
    } else {
        n += (size_t)r;
    }
    if (!raw) {
        for (size_t i = 0; i < n; i++) {
            if (text[i] == '\r' || text[i] == '\n') {
                text[i] = ' ';
            }
        }
    }
    return n;
}

static int write_line(log_level_t level, bool raw, const char *format, va_list args)
{
    /* A raw line passes at every level except none, and the sinks treat it as an information line.
     */
    if (raw ? current_level == LOG_LEVEL_NONE
            : (level == LOG_LEVEL_NONE || level > current_level)) {
        count(&stats.filtered);
        return 0;
    }
    log_record_t record;
    size_t n = format_line(record.text, level, raw, format, args);
    record.level = (uint8_t)level;
    record.length = (uint8_t)n;

    if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED) {
        /* Nothing runs yet that could take the line from a queue: write it from here. */
        if (config.sinks != NULL) {
            dispatch(level, record.text, n);
        }
        return (int)n;
    }
    if (queue == NULL) {
        count(&stats.dropped);
        return 0;
    }
    taskENTER_CRITICAL();
    posted++;
    taskEXIT_CRITICAL();
    if (xQueueSend(queue, &record, 0) != pdTRUE) {
        taskENTER_CRITICAL();
        posted--;
        stats.dropped++;
        taskEXIT_CRITICAL();
        return 0;
    }
    uint32_t waiting = (uint32_t)uxQueueMessagesWaiting(queue);
    taskENTER_CRITICAL();
    if (waiting > stats.high_water) {
        stats.high_water = waiting;
    }
    taskEXIT_CRITICAL();
    return (int)n;
}

int log_write(log_level_t level, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int n = write_line(level, false, format, args);
    va_end(args);
    return n;
}

int log_raw(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int n = write_line(LOG_LEVEL_INFO, true, format, args);
    va_end(args);
    return n;
}

/* One line that tells the sinks how many lines found the queue full since the last notice. */
static void report_lost(void)
{
    uint32_t lost = stats.dropped;
    if (lost == lost_reported) {
        return;
    }
    uint32_t more = lost - lost_reported;
    lost_reported = lost;
    log_record_t record;
    int r = snprintf(record.text, LOG_LINE_MAX, "%10lu %-5s <%-8s> %lu lines lost",
                     (unsigned long)((uint64_t)xTaskGetTickCount() * 1000u / configTICK_RATE_HZ),
                     level_names[LOG_LEVEL_WARN], pcTaskGetName(NULL), (unsigned long)more);
    if (r > 0 && (size_t)r < LOG_LINE_MAX) {
        dispatch(LOG_LEVEL_WARN, record.text, (size_t)r);
    }
}

static void log_task(void *arg)
{
    (void)arg;
    log_record_t record;
    for (;;) {
        if (xQueueReceive(queue, &record, pdMS_TO_TICKS(LOG_HEARTBEAT_MS)) == pdTRUE) {
            dispatch((log_level_t)record.level, record.text, record.length);
            if (uxQueueMessagesWaiting(queue) == 0u) {
                /* No more lines wait. The lines that were lost came after the last one that was
                   kept, so the notice goes here, and the devices write what they hold. */
                report_lost();
                flush_sinks();
            }
            taskENTER_CRITICAL();
            done++;
            taskEXIT_CRITICAL();
        }
        heartbeat++;
    }
}

bool log_init(const log_config_t *cfg)
{
    if (cfg == NULL || cfg->sinks == NULL || cfg->sink_count == 0u || cfg->queue_depth == 0u) {
        return false;
    }
    config = *cfg;
    current_level = cfg->level;
    queue = xQueueCreate((UBaseType_t)cfg->queue_depth, sizeof(log_record_t));
    if (queue == NULL) {
        return false;
    }
    return xTaskCreate(log_task, "log", cfg->stack_words, NULL, cfg->priority, &log_task_handle) ==
           pdPASS;
}

void log_set_level(log_level_t level)
{
    current_level = level;
}

log_level_t log_get_level(void)
{
    return current_level;
}

bool log_flush(TickType_t timeout)
{
    TickType_t start = xTaskGetTickCount();
    while (posted != done) {
        if ((TickType_t)(xTaskGetTickCount() - start) >= timeout) {
            return false;
        }
        vTaskDelay(1);
    }
    return true;
}

void log_panic_flush(void)
{
    log_record_t record;
    BaseType_t woken = pdFALSE;
    while (queue != NULL && xQueueReceiveFromISR(queue, &record, &woken) == pdTRUE) {
        dispatch((log_level_t)record.level, record.text, record.length);
        done++; /* log_flush() must not wait for a line that was written here */
    }
    flush_sinks();
}

void log_get_stats(log_stats_t *out)
{
    taskENTER_CRITICAL();
    *out = stats;
    taskEXIT_CRITICAL();
    out->stack_free =
        log_task_handle != NULL ? (uint32_t)uxTaskGetStackHighWaterMark(log_task_handle) : 0u;
}

uint32_t log_heartbeat(void)
{
    return heartbeat;
}
