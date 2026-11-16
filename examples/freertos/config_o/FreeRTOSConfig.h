/* The configuration of the other FreeRTOS examples, with a tick count that starts 50 ticks before
   it wraps. With the tick of 1 millisecond and the 32-bit tick type, the count wraps after 49 days,
   17 hours, 2 minutes and 47 seconds. Starting at 4294967246 shows the wrap in the first 50 ms. */
#include "../FreeRTOSConfig.h"

#define configINITIAL_TICK_COUNT 0xFFFFFFCEu
