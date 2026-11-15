#include "FreeRTOS.h"
#include "task.h"

#include "app.h"
#include "app_config.h"
#include "itmm.h"
#include "rt.h"

/* The order of start-up: the fault handlers, the message manager, the tasks, the scheduler. ITMM
   comes before the tasks because a task may send a message the moment that it runs. */

int main(void)
{
    app_fault_init();

    static const itmm_config_t messages = {
        .task_count = APP_TASK_COUNT,
        .queue_depth = {[APP_SENSOR] = APP_QUEUE_DEPTH_SENSOR,
                        [APP_PROCESS] = APP_QUEUE_DEPTH_PROCESS,
                        [APP_REPORT] = APP_QUEUE_DEPTH_REPORT},
    };
    if (itmm_init(&messages) != ITMM_OK) {
        app_fatal(APP_EXIT_FATAL, "itmm_init failed: the heap is too small");
    }

    app_tasks_create();

    /* The scheduler creates the idle task, with the stack of configMINIMAL_STACK_SIZE words, and
       the timer task, because configUSE_TIMERS is 1, and then it starts the tasks. It returns only
       when the heap has no room for the idle task or the timer task. */
    vTaskStartScheduler();
    app_fatal(APP_EXIT_FATAL,
              "the scheduler returned: no memory for the idle task or the timer task");
}
