#include "FreeRTOS.h"
#include "task.h"

#include "app.h"
#include "app_config.h"
#include "rt.h"

/* The functions that the kernel calls when something goes wrong or when nothing is ready. Each
   failure ends in app_fatal() with its own exit status. */

volatile uint32_t app_idle_calls;

void app_fatal(int status, const char *reason)
{
    rt_say_str("fatal", reason);
    /* Interrupts go off after the message, because the message is written inside a critical
       section that turns them back on when it ends. */
    taskDISABLE_INTERRUPTS();
    /* A product writes the crash record and resets here. The test run ends with a status. */
    rt_finish(status);
}

void app_assert_failed(const char *file, int line)
{
    rt_say_str("assertion failed in", file);
    rt_say_u32("assertion failed at line", (uint32_t)line);
    app_fatal(APP_EXIT_ASSERT, "configASSERT");
}

/* A request of pvPortMalloc, pvPortCalloc or a call that creates a kernel object failed. The hook
   runs in the task that asked, after the heap was unlocked. The largest free block is the number
   that tells a full heap from a fragmented one. */
void vApplicationMallocFailedHook(void)
{
    HeapStats_t heap;
    vPortGetHeapStats(&heap);
    rt_say_u32("heap bytes free", (uint32_t)heap.xAvailableHeapSpaceInBytes);
    rt_say_u32("largest free block", (uint32_t)heap.xSizeOfLargestFreeBlockInBytes);
    rt_say_u32("free bytes at the lowest", (uint32_t)heap.xMinimumEverFreeBytesRemaining);
    app_fatal(APP_EXIT_MALLOC, "pvPortMalloc returned NULL");
}

/* The kernel found the end of the stack of a task damaged when it switched the task out. The hook
   runs in the switch, so it must not block, and the stack of the task cannot be trusted. */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    rt_say_str("stack overflow in task", name);
    app_fatal(APP_EXIT_STACK, "stack overflow");
}

/* Runs in the idle task, again and again, whenever no other task is ready. It must not block or
   call a function that can. A product sleeps here, or lets tickless idle do it. */
void vApplicationIdleHook(void)
{
    app_idle_calls++;
}
