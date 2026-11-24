#ifndef FREERTOS_CONFIG_C2_H
#define FREERTOS_CONFIG_C2_H

/* The configuration of the CMSIS-RTOS2 layer of CMSIS-FreeRTOS (Chapter 2). It is the
   configuration of the other programs with 56 priorities, two more INCLUDE options, no
   enumeration of threads, and the SysTick handler of cmsis_os2.c, which calls the tick
   handler of the port. */

#include "../FreeRTOSConfig.h"

/* CMSIS-RTOS2 has 56 priorities, and freertos_os2.h stops the build with any other number. */
#undef configMAX_PRIORITIES
#define configMAX_PRIORITIES 56

/* The layer calls both functions. */
#define INCLUDE_xSemaphoreGetMutexHolder 1
#define INCLUDE_eTaskGetState            1

/* osThreadEnumerate needs the trace facility, which the examples leave off. */
#define configUSE_OS2_THREAD_ENUMERATE 0

/* cmsis_os2.c defines SysTick_Handler and calls xPortSysTickHandler from it. */
#undef xPortSysTickHandler

#endif
