#ifndef FREERTOS_CONFIG_C_H
#define FREERTOS_CONFIG_C_H

/* The configurations of the scheduling experiment. The settings of the other programs, with the
   scheduling policy changed by one of two symbols that the build file defines for the library:
   SCHED_NO_SLICING turns time slicing off, SCHED_COOPERATIVE turns preemption off. */

#include "../FreeRTOSConfig.h"

#ifdef SCHED_NO_SLICING
#undef configUSE_TIME_SLICING
#define configUSE_TIME_SLICING 0
#endif

#ifdef SCHED_COOPERATIVE
#undef configUSE_PREEMPTION
#define configUSE_PREEMPTION 0
#endif

#endif
