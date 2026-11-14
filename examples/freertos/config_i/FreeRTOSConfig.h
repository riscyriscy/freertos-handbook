/* The configuration of the other FreeRTOS examples, with the kernel compiled together with
   freertos_tasks_c_additions.h, which can read the task control blocks. */
#include "../FreeRTOSConfig.h"

#define configINCLUDE_FREERTOS_TASK_C_ADDITIONS_H 1
#define configRECORD_STACK_HIGH_ADDRESS           1
