#ifndef FREERTOS_CONFIG_N_H
#define FREERTOS_CONFIG_N_H

/* The configuration of the networking programs: the configuration of config_x (run time
   statistics and the trace facility, static allocation of the idle and timer tasks) with a larger
   heap, because the network stack allocates the stacks of its tasks, its sockets and its queues
   there. */

#include "../config_x/FreeRTOSConfig.h"

#undef configTOTAL_HEAP_SIZE
#define configTOTAL_HEAP_SIZE ((size_t)(64 * 1024))

#endif
