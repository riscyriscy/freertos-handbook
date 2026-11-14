/* The configuration of the other FreeRTOS examples, with tickless idle: when every task waits for
   at least 2 more ticks, the idle task stops the tick, sleeps with the instruction wfi and starts
   the tick again, counting the ticks that it skipped. */
#include "../FreeRTOSConfig.h"

#include <stdint.h>

#define configUSE_TICKLESS_IDLE               1
#define configEXPECTED_IDLE_TIME_BEFORE_SLEEP 2

/* Called by the idle task around the sleep, with the number of ticks that it expects to sleep. */
void rt_before_sleep(uint32_t expected_ticks);
void rt_after_sleep(uint32_t expected_ticks);
#define configPRE_SLEEP_PROCESSING(x)  rt_before_sleep(x)
#define configPOST_SLEEP_PROCESSING(x) rt_after_sleep(x)
