#include "log_cdc.h"

#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"

void log_cdc_init(log_cdc_t *cdc, const log_cdc_port_t *port, uint32_t wait_ms)
{
    *cdc = (log_cdc_t){.port = *port, .wait_ms = wait_ms};
}

/* Waits for the FIFO to have this many free bytes. Each step is one tick, so the wait is a delay
   and the processor runs other tasks. A host that closes the port ends the wait at once. Returns
   true when there is room. */
static bool wait_for_room(log_cdc_t *cdc, uint32_t needed)
{
    TickType_t start = xTaskGetTickCount();
    bool room = cdc->port.write_available() >= needed;
    while (!room && cdc->port.connected()) {
        uint32_t waited = (uint32_t)(xTaskGetTickCount() - start) * 1000u / configTICK_RATE_HZ;
        if (cdc->wait_ms != LOG_CDC_WAIT_FOREVER && waited >= cdc->wait_ms) {
            break;
        }
        vTaskDelay(1);
        room = cdc->port.write_available() >= needed;
    }
    uint32_t waited = (uint32_t)(xTaskGetTickCount() - start) * 1000u / configTICK_RATE_HZ;
    if (waited > cdc->longest_wait_ms) {
        cdc->longest_wait_ms = waited;
    }
    return room;
}

/* A line goes into the FIFO whole or not at all, so the host never sees half of a line. */
static bool put_line(log_cdc_t *cdc, const char *line, size_t length)
{
    char buffer[LOG_LINE_MAX + 2u];
    for (size_t i = 0; i < length; i++) {
        buffer[i] = line[i];
    }
    buffer[length] = '\r';
    buffer[length + 1u] = '\n';
    uint32_t size = (uint32_t)length + 2u;
    if (!wait_for_room(cdc, size)) {
        return false;
    }
    return cdc->port.write(buffer, size) == size;
}

void log_cdc_write(void *context, log_level_t level, const char *line, size_t length)
{
    (void)level;
    log_cdc_t *cdc = context;
    if (!cdc->port.connected()) {
        cdc->lost_no_host++;
        cdc->pending_lost++;
        return;
    }
    if (cdc->pending_lost > 0u) {
        /* The first line after a gap tells the host how many lines the gap took. */
        char notice[LOG_LINE_MAX];
        int n = snprintf(notice, sizeof notice, "log: %lu lines lost on the USB port",
                         (unsigned long)cdc->pending_lost);
        if (n > 0 && (size_t)n < sizeof notice && put_line(cdc, notice, (size_t)n)) {
            cdc->pending_lost = 0u;
            cdc->notices++;
        }
    }
    if (put_line(cdc, line, length)) {
        cdc->sent++;
    } else {
        cdc->lost_full++;
        cdc->pending_lost++;
    }
}

void log_cdc_flush(void *context)
{
    const log_cdc_t *cdc = context;
    if (cdc->port.connected()) {
        (void)cdc->port.flush();
    }
}
