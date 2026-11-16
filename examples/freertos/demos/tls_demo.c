#include <errno.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* State that belongs to one task. The first part sets errno in two tasks of the same priority, and
   switches between them between the write and the read. The second part, when the kernel has
   thread local storage pointers, gives each task its own structure and reads it back through a
   function that has no argument. The program also reports what one task costs in heap. */

typedef struct {
    const char *name;
    uint32_t count;
} task_state_t;

static task_state_t state_a = {"a", 0}, state_b = {"b", 0};
static volatile uint32_t done;

#if configNUM_THREAD_LOCAL_STORAGE_POINTERS > 0
static task_state_t *my_state(void)
{
    return pvTaskGetThreadLocalStoragePointer(NULL, 0);
}
#endif

static void user_task(void *arg)
{
    task_state_t *state = arg;
    int expected = (state == &state_a) ? 11 : 22;
    errno = expected;
    taskYIELD(); /* the other task runs here and writes its own value */
    rt_say_str("task", state->name);
    rt_say_u32("  errno written", (uint32_t)expected);
    rt_say_u32("  errno read after the switch", (uint32_t)errno);
#if configNUM_THREAD_LOCAL_STORAGE_POINTERS > 0
    vTaskSetThreadLocalStoragePointer(NULL, 0, state);
    for (int i = 0; i < 3; i++) {
        my_state()->count++;
        taskYIELD();
    }
    rt_say_u32("  count in the pointer of this task", my_state()->count);
#endif
    done++;
    vTaskDelete(NULL);
}

static void owner(void *arg)
{
    (void)arg;
    size_t before = xPortGetFreeHeapSize();
    TaskHandle_t probe;
    (void)xTaskCreate(user_task, "a", configMINIMAL_STACK_SIZE, &state_a, 1, &probe);
    size_t after = xPortGetFreeHeapSize();
    rt_say_u32("heap bytes taken by one task with a stack of 128 words",
               (uint32_t)(before - after));
    (void)xTaskCreate(user_task, "b", configMINIMAL_STACK_SIZE, &state_b, 1, NULL);
    while (done < 2u) {
        vTaskDelay(1);
    }
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(owner, "owner", configMINIMAL_STACK_SIZE * 2, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
