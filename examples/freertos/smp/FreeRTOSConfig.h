#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* The configuration of the SMP example (Chapter 3). The target is the pair of Cortex-M33
   cores of the QEMU machine mps2-an521, which run the port ARM_CM33_NTZ in the secure
   state, without TrustZone, the MPU or the floating point unit. The other settings are
   those of the main examples. */

#include <stdint.h>

extern void rt_assert_failed(const char *file, int line);

#define configUSE_PREEMPTION                    1
#define configUSE_TIME_SLICING                  1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configCPU_CLOCK_HZ                      20000000u
#define configTICK_RATE_HZ                      1000u
#define configMAX_PRIORITIES                    5
#define configMINIMAL_STACK_SIZE                128
#define configMAX_TASK_NAME_LEN                 12
#define configTICK_TYPE_WIDTH_IN_BITS           TICK_TYPE_WIDTH_32_BITS
#define configIDLE_SHOULD_YIELD                 1

#define configUSE_MUTEXES                     1
#define configUSE_RECURSIVE_MUTEXES           0
#define configUSE_COUNTING_SEMAPHORES         1
#define configQUEUE_REGISTRY_SIZE             0
#define configUSE_QUEUE_SETS                  0
#define configUSE_TASK_NOTIFICATIONS          1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES 1

#define configSUPPORT_STATIC_ALLOCATION  0
#define configSUPPORT_DYNAMIC_ALLOCATION 1
#define configTOTAL_HEAP_SIZE            ((size_t)(32 * 1024))
#define configAPPLICATION_ALLOCATED_HEAP 0

#define configUSE_IDLE_HOOK                  0
#define configUSE_TICK_HOOK                  0
#define configUSE_MALLOC_FAILED_HOOK         1
#define configCHECK_FOR_STACK_OVERFLOW       2
#define configUSE_TRACE_FACILITY             0
#define configGENERATE_RUN_TIME_STATS        0
#define configUSE_STATS_FORMATTING_FUNCTIONS 0

#define configUSE_TIMERS             1
#define configTIMER_TASK_PRIORITY    (configMAX_PRIORITIES - 1)
#define configTIMER_QUEUE_LENGTH     8
#define configTIMER_TASK_STACK_DEPTH (configMINIMAL_STACK_SIZE * 2)

#define configUSE_EVENT_GROUPS   1
#define configUSE_STREAM_BUFFERS 1

/* Interrupt priorities, written for a chip that implements the top three bits of a priority byte
   (the emulator keeps all eight). The kernel runs at the lowest priority. Interrupts that call the
   FromISR functions must not be more urgent than configMAX_SYSCALL_INTERRUPT_PRIORITY. */
#define configPRIO_BITS                              3
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY      7
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5
#define configKERNEL_INTERRUPT_PRIORITY                                                            \
    (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY                                                       \
    (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

#define configASSERT(x)                                                                            \
    do {                                                                                           \
        if ((x) == 0) {                                                                            \
            rt_assert_failed(__FILE__, __LINE__);                                                  \
        }                                                                                          \
    } while (0)

#define INCLUDE_vTaskPrioritySet            1
#define INCLUDE_uxTaskPriorityGet           1
#define INCLUDE_vTaskDelete                 1
#define INCLUDE_vTaskSuspend                1
#define INCLUDE_xTaskDelayUntil             1
#define INCLUDE_vTaskDelay                  1
#define INCLUDE_xTaskGetSchedulerState      1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_xTaskGetCurrentTaskHandle   1
#define INCLUDE_pcTaskGetName               1
#define INCLUDE_xTimerPendFunctionCall      1

/* Two cores. Tasks of different priorities may run at the same time, and a task may be
   pinned to a set of cores. */
#define configNUMBER_OF_CORES           2
#define configRUN_MULTIPLE_PRIORITIES   1
#define configUSE_CORE_AFFINITY         1
#define configUSE_PASSIVE_IDLE_HOOK     0
#define configUSE_TASK_PREEMPTION_DISABLE 0
/* The SSE-200 subsystem of the machine: the register that gives the number of the core,
   and the function in smp_platform.c that releases the second core. */
#define configCORE_ID_REGISTER          0x4001F000u
#define configWAKE_SECONDARY_CORES      smp_wake_secondary
/* The Armv8-M port: secure state only, no TrustZone, no MPU, no FPU. */
#define configENABLE_FPU                0
#define configENABLE_MPU                0
#define configENABLE_TRUSTZONE          0
#define configRUN_FREERTOS_SECURE_ONLY  1

#endif
