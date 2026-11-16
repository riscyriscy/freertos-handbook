#ifndef FREERTOS_CONFIG_WL_H
#define FREERTOS_CONFIG_WL_H

/* The configuration of tickless idle (config_l) with the idle hook on, for the programs that show
   what a hook that sleeps does to tickless idle. */

#include "../config_l/FreeRTOSConfig.h"

#undef configUSE_IDLE_HOOK
#define configUSE_IDLE_HOOK 1

#endif
