#ifndef FREERTOS_CONFIG_MPU_H
#define FREERTOS_CONFIG_MPU_H

/* The configuration of the restricted task of Chapter 22, for the port ARM_CM3_MPU and the
   MPU wrappers of version 2. It is the configuration of the other programs without the tick
   hook, with eTaskGetState, and with the settings of the MPU. */

#include "../FreeRTOSConfig.h"

/* The program has no use for the tick hook. monitor_task reads the state of the worker. */
#undef configUSE_TICK_HOOK
#define configUSE_TICK_HOOK   0
#define INCLUDE_eTaskGetState 1

/* The memory protection unit: 8 regions on the Cortex-M4, the wrappers of version 2, kernel
   calls only through the system call entry points, no critical sections in unprivileged
   tasks, and a list of the kernel objects that each unprivileged task may use. */
#define configTOTAL_MPU_REGIONS                     8
#define configUSE_MPU_WRAPPERS_V1                   0
#define configPROTECTED_KERNEL_OBJECT_POOL_SIZE     10
#define configSYSTEM_CALL_STACK_SIZE                128
#define configENFORCE_SYSTEM_CALLS_FROM_KERNEL_ONLY 1
#define configALLOW_UNPRIVILEGED_CRITICAL_SECTIONS  0
/* An unprivileged task may use only the kernel objects that it was granted. */
#define configENABLE_ACCESS_CONTROL_LIST                       1
#define configINCLUDE_APPLICATION_DEFINED_PRIVILEGED_FUNCTIONS 0

#endif
