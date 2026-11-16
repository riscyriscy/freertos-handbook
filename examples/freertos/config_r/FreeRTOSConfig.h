/* The configuration of the other FreeRTOS examples, with two thread local storage pointers in every
   task and a block of state of the C library in every task. The library of the toolchain is newlib,
   which keeps errno and the state of its functions in a structure that _impure_ptr points to. With
   configUSE_NEWLIB_REENTRANT the header newlib-freertos.h of the kernel gives every task its own
   structure and makes the kernel change _impure_ptr at every task switch. */
#include "../FreeRTOSConfig.h"

#define configNUM_THREAD_LOCAL_STORAGE_POINTERS 2
#define configUSE_NEWLIB_REENTRANT              1
