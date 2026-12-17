#include "FreeRTOS.h"
#include "task.h"

#include <stdio.h>

#include "log.h"
#include "log_cdc.h"
#include "rt.h"

/* The log task with a sink for a USB CDC port. QEMU has no USB device controller, so the port is a
   model that has the behaviour that matters here: a transmit FIFO of 256 bytes that the host
   empties by up to 64 bytes in every millisecond frame, but only while a terminal has the port open
   and reads. The scenario of the host, in milliseconds after the start:

       0 to 200     no terminal has the port open
       200 to 600   a terminal reads
       600 to 1700  the terminal is open and does not read (a stalled window, a paused scroll)
       1700 to 2000 the terminal reads again
       2000 to 2400 the terminal is closed

   The worker logs one line of about 50 bytes every 10 ms. The program is built twice from this
   file: with a wait of 2 ms for room (log_cdc_bounded) and with no limit (log_cdc_blocking). */

#ifndef CDC_WAIT_MS
#define CDC_WAIT_MS 2u
#endif

enum { PRIORITY_LOG = 1, PRIORITY_WORKER = 2, PRIORITY_MONITOR = 3, PRIORITY_HOST = 4 };
enum { FIFO_BYTES = 256, FRAME_BYTES = 64, END_MS = 2400 };

static volatile uint32_t fifo_used;
static volatile bool terminal_open;
static volatile bool terminal_reads;
static volatile uint32_t bytes_received;
static volatile uint32_t lines_logged;

static bool model_connected(void)
{
    return terminal_open;
}

static uint32_t model_write_available(void)
{
    return FIFO_BYTES - fifo_used;
}

/* The model shows the notices of the sink, which are the lines that start with "log: ". */
static void show_notice(const char *text, uint32_t size)
{
    char notice[LOG_LINE_MAX];
    if (size > 7u && size - 2u < sizeof notice && text[0] == 'l' && text[1] == 'o' &&
        text[2] == 'g' && text[3] == ':') {
        for (uint32_t i = 0; i < size - 2u; i++) {
            notice[i] = text[i];
        }
        notice[size - 2u] = '\0';
        rt_say_str("the terminal got", notice);
    }
}

static uint32_t model_write(const void *data, uint32_t size)
{
    uint32_t taken = 0;
    taskENTER_CRITICAL();
    uint32_t room = FIFO_BYTES - fifo_used;
    taken = size < room ? size : room;
    fifo_used += taken;
    taskEXIT_CRITICAL();
    if (taken == size) {
        show_notice(data, size);
    }
    return taken;
}

static uint32_t model_flush(void)
{
    return 0;
}

static const log_cdc_port_t model_port = {
    .connected = model_connected,
    .write_available = model_write_available,
    .write = model_write,
    .flush = model_flush,
};

static log_cdc_t cdc;
static const log_sink_t sinks[] = {
    {.write = log_cdc_write, .flush = log_cdc_flush, .context = &cdc, .level = LOG_LEVEL_DEBUG},
};

/* The host: one frame every millisecond. It takes bytes out of the FIFO only while it reads. */
static void host_task(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, 1);
        uint32_t ms = (uint32_t)(xTaskGetTickCount() * 1000u / configTICK_RATE_HZ);
        terminal_open = ms >= 200u && ms < 2000u;
        terminal_reads = (ms >= 200u && ms < 600u) || (ms >= 1700u && ms < 2000u);
        if (!terminal_open) {
            fifo_used = 0; /* a closed port discards what the device held */
        } else if (terminal_reads) {
            taskENTER_CRITICAL();
            uint32_t n = fifo_used < FRAME_BYTES ? fifo_used : FRAME_BYTES;
            fifo_used -= n;
            taskEXIT_CRITICAL();
            bytes_received += n;
        }
    }
}

static void worker_task(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    for (uint32_t n = 1;; n++) {
        lines_logged++;
        LOG_INFO("sample %04lu temperature 21.5 C supply 3.30 V", (unsigned long)n);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(10));
    }
}

static void monitor_task(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    uint32_t beat = log_heartbeat();
    rt_say(" host     fifo  beats  written  queue-full  sent  no-host  no-room");
    while (xTaskGetTickCount() * 1000u / configTICK_RATE_HZ < END_MS) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(100));
        if ((xTaskGetTickCount() % 200u) != 0u) {
            continue;
        }
        log_stats_t stats;
        log_get_stats(&stats);
        uint32_t moved = log_heartbeat() - beat; /* beats in the last 200 ms */
        beat = log_heartbeat();
        const char *state = !terminal_open ? "closed" : terminal_reads ? "reads" : "stalled";
        /* The time that rt_say puts in front is one character wider from 1000 ms on. */
        const char *pad = xTaskGetTickCount() < 1000u ? " " : "";
        char row[96];
        (void)snprintf(row, sizeof row, "%s%-7s %4lu  %5lu  %7lu  %10lu  %4lu  %7lu  %7lu", pad,
                       state, (unsigned long)fifo_used, (unsigned long)moved,
                       (unsigned long)stats.written, (unsigned long)stats.dropped,
                       (unsigned long)cdc.sent, (unsigned long)cdc.lost_no_host,
                       (unsigned long)cdc.lost_full);
        rt_say(row);
    }
    log_stats_t stats;
    log_get_stats(&stats);
    rt_say_u32("lines the worker logged", lines_logged);
    rt_say_u32("lines the queue dropped", stats.dropped);
    rt_say_u32("lines into the FIFO", cdc.sent);
    rt_say_u32("lines lost, no terminal", cdc.lost_no_host);
    rt_say_u32("lines lost, no room", cdc.lost_full);
    rt_say_u32("notices about lost lines", cdc.notices);
    rt_say_u32("longest wait for room in ms", cdc.longest_wait_ms);
    rt_say_u32("bytes the terminal received", bytes_received);
    rt_say_u32("stack words never used by the log task", stats.stack_free);
    rt_finish(0);
}

int main(void)
{
    log_cdc_init(&cdc, &model_port, CDC_WAIT_MS);
    const log_config_t config = {
        .sinks = sinks,
        .sink_count = sizeof sinks / sizeof sinks[0],
        .level = LOG_LEVEL_DEBUG,
        .queue_depth = 8,
        .priority = PRIORITY_LOG,
        .stack_words = 256,
    };
    if (!log_init(&config)) {
        rt_finish(2);
    }
    (void)xTaskCreate(host_task, "host", 128, NULL, PRIORITY_HOST, NULL);
    (void)xTaskCreate(worker_task, "worker", 160, NULL, PRIORITY_WORKER, NULL);
    (void)xTaskCreate(monitor_task, "monitor", 320, NULL, PRIORITY_MONITOR, NULL);
    vTaskStartScheduler();
    return 3;
}
