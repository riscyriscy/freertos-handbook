#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "rt.h"

/* Four runs with two mutexes, A and B.
   1. Two tasks take the two mutexes in opposite orders and wait for the second one with
      a time out.
   2. The same two tasks take them in the same order.
   3. A chain: high waits for B, which medium holds while it waits for A, which low
      holds, and a task of a priority in between keeps the processor busy. The kernel
      lends the priority of a waiter to the holder one step only: low, which holds A,
      gets the priority of medium and not the priority of high.
   4. The same chain with a ceiling: before it takes a lock, a task raises itself one level
      above every user of the locks, so that time slicing cannot run a second user. The
      kernel has no mutex with a ceiling, and the program does the raise. */

#define PRIO_LOW      1
#define PRIO_MEDIUM   2
#define PRIO_BUSY     3
#define PRIO_HIGH     4
#define PRIO_CONTROL  4
#define CEILING       (PRIO_HIGH + 1) /* one above every user of the locks */
#define WAIT_LIMIT_MS 50
#define LOW_WORK_US   20000u
#define BUSY_WORK_US  100000u

typedef struct {
    SemaphoreHandle_t first;
    SemaphoreHandle_t second;
    volatile int got_second; /* -1 not yet, 0 time out, 1 taken */
    volatile uint32_t waited_us;
} pair_t;

static SemaphoreHandle_t lock_a;
static SemaphoreHandle_t lock_b;
static SemaphoreHandle_t finished;
static volatile uint32_t high_waited_us;
static bool use_ceiling;

static void take(SemaphoreHandle_t lock)
{
    if (use_ceiling) {
        vTaskPrioritySet(NULL, CEILING);
    }
    (void)xSemaphoreTake(lock, portMAX_DELAY);
}

static void give(SemaphoreHandle_t lock, UBaseType_t base)
{
    (void)xSemaphoreGive(lock);
    if (use_ceiling) {
        vTaskPrioritySet(NULL, base);
    }
}

/* Runs 1 and 2. The task takes its first lock, waits 5 ms so that the other task has
   its first lock too, and then asks for the second one with a time out. */
static void pair_task(void *arg)
{
    pair_t *pair = arg;
    (void)xSemaphoreTake(pair->first, portMAX_DELAY);
    vTaskDelay(pdMS_TO_TICKS(5));
    uint32_t asked = rt_now_us();
    BaseType_t got = xSemaphoreTake(pair->second, pdMS_TO_TICKS(WAIT_LIMIT_MS));
    pair->waited_us = rt_now_us() - asked;
    if (got == pdTRUE) {
        pair->got_second = 1;
        (void)xSemaphoreGive(pair->second);
    } else {
        pair->got_second = 0;
    }
    (void)xSemaphoreGive(pair->first);
    (void)xSemaphoreGive(finished);
    vTaskDelete(NULL);
}

static void low_task(void *arg)
{
    (void)arg;
    take(lock_a);
    rt_busy_us(LOW_WORK_US);
    give(lock_a, PRIO_LOW);
    vTaskDelete(NULL);
}

static void medium_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(2));
    take(lock_b);
    take(lock_a);
    give(lock_a, PRIO_MEDIUM);
    give(lock_b, PRIO_MEDIUM);
    vTaskDelete(NULL);
}

static void busy_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(6));
    rt_busy_us(BUSY_WORK_US);
    vTaskDelete(NULL);
}

static void high_task(void *arg)
{
    (void)arg;
    const TickType_t due = xTaskGetTickCount() + pdMS_TO_TICKS(4);
    vTaskDelay(pdMS_TO_TICKS(4));
    take(lock_b);
    high_waited_us = rt_now_us() - (uint32_t)due * 1000u; /* since its wake time */
    give(lock_b, PRIO_HIGH);
    (void)xSemaphoreGive(finished);
    vTaskDelete(NULL);
}

static void new_locks(void)
{
    lock_a = xSemaphoreCreateMutex();
    lock_b = xSemaphoreCreateMutex();
}

static void pair_run(const char *label, bool same_order)
{
    new_locks();
    pair_t one = {lock_a, lock_b, -1, 0};
    pair_t two = {same_order ? lock_a : lock_b, same_order ? lock_b : lock_a, -1, 0};
    (void)xTaskCreate(pair_task, "one", configMINIMAL_STACK_SIZE, &one, PRIO_HIGH, NULL);
    (void)xTaskCreate(pair_task, "two", configMINIMAL_STACK_SIZE, &two, PRIO_HIGH, NULL);
    (void)xSemaphoreTake(finished, portMAX_DELAY);
    (void)xSemaphoreTake(finished, portMAX_DELAY);
    rt_say(label);
    rt_say_u32("  task one got its second lock", (uint32_t)one.got_second);
    rt_say_u32("  task two got its second lock", (uint32_t)two.got_second);
    rt_say_u32("  task one waited, microseconds", one.waited_us);
    rt_say_u32("  task two waited, microseconds", two.waited_us);
}

static void chain_run(const char *label, bool ceiling)
{
    new_locks();
    use_ceiling = ceiling;
    high_waited_us = 0;
    (void)xTaskCreate(low_task, "low", configMINIMAL_STACK_SIZE, NULL, PRIO_LOW, NULL);
    (void)xTaskCreate(medium_task, "medium", configMINIMAL_STACK_SIZE, NULL, PRIO_MEDIUM, NULL);
    (void)xTaskCreate(busy_task, "busy", configMINIMAL_STACK_SIZE, NULL, PRIO_BUSY, NULL);
    (void)xTaskCreate(high_task, "high", configMINIMAL_STACK_SIZE, NULL, PRIO_HIGH, NULL);
    (void)xSemaphoreTake(finished, portMAX_DELAY);
    vTaskDelay(pdMS_TO_TICKS(150));
    rt_say(label);
    rt_say_u32("  high: from its wake time to lock B, microseconds", high_waited_us);
}

static void control_task(void *arg)
{
    (void)arg;
    finished = xSemaphoreCreateCounting(2, 0);
    pair_run("opposite order, time out 50 ms", false);
    pair_run("same order", true);
    chain_run("chain, inheritance of the kernel", false);
    chain_run("chain, ceiling of the program", true);
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(control_task, "control", 2 * configMINIMAL_STACK_SIZE, NULL, PRIO_CONTROL,
                      NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
