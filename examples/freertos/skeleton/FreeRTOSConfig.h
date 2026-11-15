#ifndef FREERTOS_CONFIG_K_H
#define FREERTOS_CONFIG_K_H

/* The kernel configuration of the skeleton application. It is the configuration of the other
   programs with the idle hook on, the handles of the idle task and the timer task available, and
   configASSERT routed to the failure handler of the application. A kernel with these settings is a
   different build of the kernel, so the skeleton links the library freertos_k. */

#include "../FreeRTOSConfig.h"

#undef configUSE_IDLE_HOOK
#define configUSE_IDLE_HOOK 1

#define INCLUDE_xTaskGetIdleTaskHandle         1
#define INCLUDE_xTimerGetTimerDaemonTaskHandle 1

void app_assert_failed(const char *file, int line);

#undef configASSERT
#define configASSERT(x)                                                                            \
    do {                                                                                           \
        if ((x) == 0) {                                                                            \
            app_assert_failed(__FILE__, __LINE__);                                                 \
        }                                                                                          \
    } while (0)

#endif
