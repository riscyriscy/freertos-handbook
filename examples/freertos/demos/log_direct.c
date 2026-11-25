#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "log.h"
#include "platform.h"
#include "rt.h"

/* What a line costs the task that prints it, with and without the log task. The console is a model
   of a UART at 115200 baud with a polled transmitter: a line goes out at 10 bits for each
   character, which is 86.8 microseconds, and the function that writes it returns when the last
   character has gone. QEMU has no such delay of its own, so the model waits on the clock.

   The same worker prints the same two lines in two ways. log_write() formats the line, posts it to
   the queue, and the log task writes it to the model. direct_print() formats the line in the same
   way and writes it to the model from the worker itself. The program prints the time that each
   call took in the worker, and the time that the model needed for the line. */

enum { PRIORITY_LOG = 1, PRIORITY_WORKER = 2 };
enum { QUEUE_DEPTH = 8 };

/* One character of 10 bits at 115200 baud, in tenths of a microsecond. */
#define CHAR_TENTHS_US 868u

typedef struct {
    uint32_t last_us; /* time that the last line took in the model */
} uart_model_t;

static uart_model_t uart;

static void uart_write(void *context, log_level_t level, const char *line, size_t length)
{
    (void)level;
    uart_model_t *model = context;
    uint32_t start = rt_now_us();
    plat_write(line); /* the text appears on the console of QEMU as well */
    plat_write("\n");
    uint32_t chars = (uint32_t)length + 2u; /* the line and "\r\n" */
    while ((rt_now_us() - start) * 10u < chars * CHAR_TENTHS_US) {
    }
    model->last_us = rt_now_us() - start;
}

static const log_sink_t sinks[] = {
    {.write = uart_write, .context = &uart, .level = LOG_LEVEL_DEBUG},
};

/* The time in a line, converted in the same way as in log.c. */
static unsigned long now_ms(void)
{
    return (unsigned long)((uint64_t)xTaskGetTickCount() * 1000u / configTICK_RATE_HZ);
}

/* The line of log_write(), formatted in the same way, and written from the caller. */
static void direct_print(const char *format, ...)
{
    char line[LOG_LINE_MAX];
    const char *who = pcTaskGetName(NULL);
    int n = snprintf(line, sizeof line, "%10lu %-5s <%-8s> ", now_ms(), "INFO", who);
    va_list args;
    va_start(args, format);
    (void)vsnprintf(line + n, sizeof line - (size_t)n, format, args);
    va_end(args);
    uart_write(&uart, LOG_LEVEL_INFO, line, strlen(line));
}

/* The texts are literals, so each call has a format with no argument, as in log_demo.c. The line
   has a prefix of 28 characters, so a text of 22 makes a line of 50 and a text of 52 makes a line
   of 80. */
#define SHORT_TEXT "a line that is written"
#define LONG_TEXT  "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz"

/* Evaluates to the microseconds that the call took in the caller. */
#define TIME_LOG(text)                                                                             \
    ({                                                                                             \
        uint32_t start_ = rt_now_us();                                                             \
        LOG_INFO(text);                                                                            \
        rt_now_us() - start_;                                                                      \
    })
#define TIME_DIRECT(text)                                                                          \
    ({                                                                                             \
        uint32_t start_ = rt_now_us();                                                             \
        direct_print(text);                                                                        \
        rt_now_us() - start_;                                                                      \
    })

static void worker_task(void *arg)
{
    (void)arg;
    /* One line each way first, so that the first call of the C library is not in the figures. */
    (void)TIME_LOG(SHORT_TEXT);
    (void)log_flush(pdMS_TO_TICKS(100));
    (void)TIME_DIRECT(SHORT_TEXT);

    /* The flush after each call lets the log task write the line, and uart.last_us is then the
       time that the model needed for it. */
    uint32_t log_short = TIME_LOG(SHORT_TEXT);
    (void)log_flush(pdMS_TO_TICKS(100));
    uint32_t log_short_device = uart.last_us;
    uint32_t log_long = TIME_LOG(LONG_TEXT);
    (void)log_flush(pdMS_TO_TICKS(100));
    uint32_t log_long_device = uart.last_us;

    uint32_t direct_short = TIME_DIRECT(SHORT_TEXT);
    uint32_t direct_short_device = uart.last_us;
    uint32_t direct_long = TIME_DIRECT(LONG_TEXT);
    uint32_t direct_long_device = uart.last_us;

    rt_say_u32("50 characters: us in the caller, log task", log_short);
    rt_say_u32("50 characters: us in the caller, direct", direct_short);
    rt_say_u32("50 characters: us of the log task on the model", log_short_device);
    rt_say_u32("50 characters: us of the caller on the model", direct_short_device);
    rt_say_u32("80 characters: us in the caller, log task", log_long);
    rt_say_u32("80 characters: us in the caller, direct", direct_long);
    rt_say_u32("80 characters: us of the log task on the model", log_long_device);
    rt_say_u32("80 characters: us of the caller on the model", direct_long_device);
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
    (void)xTaskCreate(worker_task, "worker", 256, NULL, PRIORITY_WORKER, NULL);
    vTaskStartScheduler();
    return 3;
}
