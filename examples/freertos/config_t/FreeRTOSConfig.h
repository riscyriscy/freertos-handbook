/* The configuration of the other FreeRTOS examples, with the trace macros of the kernel connected
   to the trace buffer in src/trace.c. The macros expand inside tasks.c and queue.c. */
#include "../FreeRTOSConfig.h"

#include "trace.h"

#define traceTASK_SWITCHED_IN()           trace_event(TRACE_IN, (uint32_t)pxCurrentTCB)
#define traceTASK_SWITCHED_OUT()          trace_event(TRACE_OUT, (uint32_t)pxCurrentTCB)
#define traceTASK_CREATE(pxNewTCB)        trace_name((uint32_t)(pxNewTCB), (pxNewTCB)->pcTaskName)
#define traceTASK_DELAY()                 trace_event(TRACE_DELAY, (uint32_t)pxCurrentTCB)
#define traceQUEUE_SEND(pxQueue)          trace_event(TRACE_SEND, (uint32_t)(pxQueue))
#define traceQUEUE_SEND_FROM_ISR(pxQueue) trace_event(TRACE_SEND_ISR, (uint32_t)(pxQueue))
#define traceQUEUE_RECEIVE(pxQueue)       trace_event(TRACE_RECEIVE, (uint32_t)(pxQueue))
