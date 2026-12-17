#ifndef LOG_CDC_H
#define LOG_CDC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "log.h"

/* A sink for a USB CDC port, where the host can be absent, can stop reading, or can go away while
   the program runs. The device writes into a FIFO that the host empties, so a line can find no room
   for as long as the host does not read. The sink waits a bounded time for room, then drops the
   line and counts it. It does not wait for the host without a limit, because the log task would
   stop with it, and the heartbeat that the supervisor reads would stop too.

   The port is a table of four functions that have the signatures of the TinyUSB calls
   tud_cdc_connected(), tud_cdc_write_available(), tud_cdc_write() and tud_cdc_write_flush(). A
   program for a device fills the table with those four functions. The demonstration program of the
   repository fills it with a model of a port, because QEMU has no USB device controller. */

typedef struct {
    bool (*connected)(void);                            /* a terminal has the port open */
    uint32_t (*write_available)(void);                  /* free bytes in the transmit FIFO */
    uint32_t (*write)(const void *data, uint32_t size); /* bytes that were taken */
    uint32_t (*flush)(void);                            /* asks for the FIFO to be sent */
} log_cdc_port_t;

/* A wait time of this value has no limit. It is here to show what the sink does without a limit,
   and no program of a product should use it. */
#define LOG_CDC_WAIT_FOREVER UINT32_MAX

typedef struct {
    log_cdc_port_t port;
    uint32_t wait_ms;         /* how long a line waits for room, in milliseconds */
    uint32_t sent;            /* lines that went into the FIFO */
    uint32_t lost_no_host;    /* lines that came while no terminal had the port open */
    uint32_t lost_full;       /* lines that found no room within the wait time */
    uint32_t notices;         /* lines that told the host about lost lines */
    uint32_t pending_lost;    /* lost lines that no notice has reported yet */
    uint32_t longest_wait_ms; /* the longest wait for room of any line, in milliseconds */
} log_cdc_t;

void log_cdc_init(log_cdc_t *cdc, const log_cdc_port_t *port, uint32_t wait_ms);
void log_cdc_write(void *context, log_level_t level, const char *line, size_t length);
void log_cdc_flush(void *context);

#endif
