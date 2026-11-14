#ifndef TRACE_H
#define TRACE_H

#include <stdint.h>

/* A trace buffer in RAM. The kernel calls trace_event through the trace macros of
   config_t/FreeRTOSConfig.h, and the application can add its own events. A record holds the time
   in cycles of the 25 MHz clock, the kind of event and the identity of the task or queue. When the
   buffer is full the oldest record is overwritten. */

enum trace_kind {
    TRACE_IN = 1,    /* a task starts to run */
    TRACE_OUT,       /* a task stops running */
    TRACE_SEND,      /* a task puts an item in a queue */
    TRACE_SEND_ISR,  /* an interrupt handler puts an item in a queue */
    TRACE_RECEIVE,   /* a task takes an item from a queue */
    TRACE_DELAY,     /* a task starts to wait for a time */
    TRACE_ISR_ENTER, /* the application marks the start of an interrupt handler */
    TRACE_ISR_EXIT,  /* and its end */
    TRACE_MARK,      /* a mark of the application */
};

#define TRACE_RECORDS 512u

void trace_event(uint32_t kind, uint32_t id);
/* Remembers the name of a task so that the dump can show it. */
void trace_name(uint32_t id, const char *name);
/* Forgets the records and starts to record. */
void trace_reset(void);
/* Stops recording, so that the buffer can be read while the system runs. */
void trace_stop(void);
/* Number of records now in the buffer. */
uint32_t trace_count(void);
/* Writes the names and the records, oldest first, as lines of text for tools/trace_decode.py. */
void trace_dump(void);

#endif
