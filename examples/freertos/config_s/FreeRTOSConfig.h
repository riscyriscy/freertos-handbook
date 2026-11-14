#ifndef FREERTOS_CONFIG_S_H
#define FREERTOS_CONFIG_S_H

/* The configuration of the programs that use recursive mutexes and queue sets. It is the
   configuration of the other programs with two settings changed and one function added. A kernel
   with these options is a different build of the kernel, so these programs link the library
   freertos_s. */

#include "../FreeRTOSConfig.h"

#undef configUSE_RECURSIVE_MUTEXES
#define configUSE_RECURSIVE_MUTEXES 1
#undef configUSE_QUEUE_SETS
#define configUSE_QUEUE_SETS             1
#define INCLUDE_xSemaphoreGetMutexHolder 1

#endif
