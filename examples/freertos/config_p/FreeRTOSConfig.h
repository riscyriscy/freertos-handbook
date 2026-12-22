#ifndef FREERTOS_CONFIG_P_H
#define FREERTOS_CONFIG_P_H

/* The configuration of the lock order program. The ceiling of its run 4 is one priority
   above its highest task, so the settings of the other programs get one more priority. */

#include "../FreeRTOSConfig.h"

#undef configMAX_PRIORITIES
#define configMAX_PRIORITIES 6

#endif
