#ifndef FREERTOS_CONFIG_W_H
#define FREERTOS_CONFIG_W_H

/* The configuration of the programs that put the processor to sleep in the idle hook: the base
   configuration with the idle hook on. */

#include "../FreeRTOSConfig.h"

#undef configUSE_IDLE_HOOK
#define configUSE_IDLE_HOOK 1

#endif
