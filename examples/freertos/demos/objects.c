#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "rt.h"

/* Three uses of the synchronization objects that the earlier chapters do not show: a counting
   semaphore that guards a pool of buffers, a recursive mutex, and a queue set that lets one task
   wait for a queue and a semaphore at the same time. */

#define POOL_SIZE 3u
#define WORKERS   5u
#define ROUNDS    4u

static SemaphoreHandle_t pool;
static SemaphoreHandle_t finished;
static volatile uint32_t in_use;
static volatile uint32_t most_in_use;
static volatile uint32_t uses;

static void pool_worker(void *arg)
{
    (void)arg;
    for (unsigned i = 0; i < ROUNDS; i++) {
        (void)xSemaphoreTake(pool, portMAX_DELAY);
        taskENTER_CRITICAL();
        in_use++;
        uses++;
        if (in_use > most_in_use) {
            most_in_use = in_use;
        }
        taskEXIT_CRITICAL();
        vTaskDelay(pdMS_TO_TICKS(20)); /* work with the buffer */
        taskENTER_CRITICAL();
        in_use--;
        taskEXIT_CRITICAL();
        (void)xSemaphoreGive(pool);
        vTaskDelay(pdMS_TO_TICKS(3));
    }
    (void)xSemaphoreGive(finished);
    vTaskDelete(NULL);
}

static void part_pool(void)
{
    pool = xSemaphoreCreateCounting(POOL_SIZE, POOL_SIZE);
    for (unsigned i = 0; i < WORKERS; i++) {
        (void)xTaskCreate(pool_worker, "worker", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    }
    for (unsigned i = 0; i < WORKERS; i++) {
        (void)xSemaphoreTake(finished, portMAX_DELAY);
    }
    rt_say_u32("pool: buffers", POOL_SIZE);
    rt_say_u32("pool: workers", WORKERS);
    rt_say_u32("pool: uses of a buffer in all", uses);
    rt_say_u32("pool: most buffers in use at once", most_in_use);
    rt_say_u32("pool: count of the semaphore at the end", uxSemaphoreGetCount(pool));
    vSemaphoreDelete(pool);
}

static SemaphoreHandle_t recursive;
static SemaphoreHandle_t plain;

static uint32_t walk(uint32_t depth)
{
    uint32_t result = (xSemaphoreTakeRecursive(recursive, 0) == pdTRUE) ? 1u : 0u;
    if (depth > 0u) {
        result += walk(depth - 1u);
    }
    (void)xSemaphoreGiveRecursive(recursive);
    return result;
}

static void part_recursive(void)
{
    recursive = xSemaphoreCreateRecursiveMutex();
    rt_say_u32("recursive: takes that succeeded in 4 nested calls", walk(3));
    rt_say_u32("recursive: holder after the last give",
               (uint32_t)(xSemaphoreGetMutexHolder(recursive) != NULL));
    plain = xSemaphoreCreateMutex();
    (void)xSemaphoreTake(plain, 0);
    uint32_t start = rt_now_us() / 1000u;
    BaseType_t second = xSemaphoreTake(plain, pdMS_TO_TICKS(50));
    rt_say_u32("plain: result of the second take by the owner", (uint32_t)second);
    rt_say_u32("plain: milliseconds spent waiting", rt_now_us() / 1000u - start);
    (void)xSemaphoreGive(plain);
}

static QueueHandle_t commands;
static QueueHandle_t samples;
static SemaphoreHandle_t shutdown;
static QueueSetHandle_t set;

static void producer(void *arg)
{
    (void)arg;
    uint32_t value = 0;
    vTaskDelay(pdMS_TO_TICKS(10));
    value = 1;
    (void)xQueueSend(samples, &value, 0);
    vTaskDelay(pdMS_TO_TICKS(15));
    value = 100;
    (void)xQueueSend(commands, &value, 0);
    vTaskDelay(pdMS_TO_TICKS(15));
    value = 2;
    (void)xQueueSend(samples, &value, 0);
    value = 3;
    (void)xQueueSend(samples, &value, 0);
    vTaskDelay(pdMS_TO_TICKS(15));
    (void)xSemaphoreGive(shutdown);
    vTaskDelete(NULL);
}

static void part_set(void)
{
    commands = xQueueCreate(2, sizeof(uint32_t));
    samples = xQueueCreate(4, sizeof(uint32_t));
    shutdown = xSemaphoreCreateBinary();
    /* The set holds one entry for each item that the members can hold: 2 + 4 + 1. */
    set = xQueueCreateSet(2 + 4 + 1);
    (void)xQueueAddToSet(commands, set);
    (void)xQueueAddToSet(samples, set);
    (void)xQueueAddToSet(shutdown, set);
    (void)xTaskCreate(producer, "producer", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    for (;;) {
        QueueSetMemberHandle_t member = xQueueSelectFromSet(set, pdMS_TO_TICKS(200));
        uint32_t value;
        if (member == (QueueSetMemberHandle_t)commands) {
            (void)xQueueReceive(commands, &value, 0);
            rt_say_u32("set: command", value);
        } else if (member == (QueueSetMemberHandle_t)samples) {
            (void)xQueueReceive(samples, &value, 0);
            rt_say_u32("set: sample", value);
        } else if (member == (QueueSetMemberHandle_t)shutdown) {
            (void)xSemaphoreTake(shutdown, 0);
            rt_say("set: shutdown");
            break;
        } else {
            rt_say("set: time out");
            break;
        }
    }
}

static void driver(void *arg)
{
    (void)arg;
    finished = xSemaphoreCreateCounting(WORKERS, 0);
    part_pool();
    part_recursive();
    part_set();
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(driver, "driver", 2u * configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
