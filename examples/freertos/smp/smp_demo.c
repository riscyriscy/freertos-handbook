#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* The kernel on two cores. The control task runs three experiments one after the other and
   prints the results.
   1. Two tasks of equal priority each do the same work: free to run on both cores, then
      pinned to core 0 with vTaskCoreAffinitySet. Each records the core it ran on.
   2. A writer of priority 1 fills a record of 16 words with the scheduler suspended, and
      a reader of priority 3 checks the record every tick without a lock. On one core
      that is enough: the reader cannot run while the scheduler is suspended, and the
      writer cannot interrupt the reader. On two cores the reader runs on the other core.
   3. The same record with a critical section in the writer and the reader. The critical
      section of the SMP kernel holds a lock that the other core waits for. */

#define CORE0     (1u << 0)
#define BOTH      ((1u << 0) | (1u << 1))
#define WORDS     16u
#define WORK      400000u
#define RECORDS   20000u

typedef struct {
    volatile uint32_t word[WORDS];
} record_t;

static record_t record;
static TaskHandle_t control, worker[2], writer, reader;
static volatile uint32_t core_of[2], torn, checks, guarded;
static volatile uint32_t sink;

static void work_task(void *arg)
{
    uint32_t n = (uint32_t)arg;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        core_of[n] = portGET_CORE_ID();
        uint32_t x = n;
        for (uint32_t i = 0; i < WORK; i++) {
            x = x * 1664525u + 1013904223u;
        }
        sink = x;
        xTaskNotifyGive(control);
    }
}

static void writer_task(void *arg)
{
    (void)arg;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (uint32_t n = 1; n <= RECORDS; n++) {
            uint32_t lock = guarded; /* read once, so that enter and exit match */
            if (lock != 0u) {
                taskENTER_CRITICAL();
            } else {
                vTaskSuspendAll(); /* on one core: no other task runs */
            }
            for (uint32_t w = 0; w < WORDS; w++) {
                record.word[w] = n;
            }
            if (lock != 0u) {
                taskEXIT_CRITICAL();
            } else {
                (void)xTaskResumeAll();
            }
        }
        xTaskNotifyGive(control);
    }
}

static void reader_task(void *arg)
{
    (void)arg;
    for (;;) {
        for (int i = 0; i < 20; i++) {
            uint32_t lock = guarded;
            if (lock != 0u) {
                taskENTER_CRITICAL();
            }
            uint32_t first = record.word[0], same = 1u;
            for (uint32_t w = 1; w < WORDS; w++) {
                if (record.word[w] != first) {
                    same = 0u;
                }
            }
            if (lock != 0u) {
                taskEXIT_CRITICAL();
            }
            checks++;
            if (same == 0u) {
                torn++;
            }
        }
        vTaskDelay(1);
    }
}

static void run_workers(UBaseType_t affinity)
{
    vTaskCoreAffinitySet(worker[0], affinity);
    vTaskCoreAffinitySet(worker[1], affinity);
    xTaskNotifyGive(worker[0]);
    xTaskNotifyGive(worker[1]);
    (void)ulTaskNotifyTake(pdFALSE, portMAX_DELAY);
    (void)ulTaskNotifyTake(pdFALSE, portMAX_DELAY);
}

static void run_record(UBaseType_t affinity, uint32_t with_lock)
{
    guarded = with_lock;
    vTaskCoreAffinitySet(writer, affinity);
    vTaskCoreAffinitySet(reader, affinity);
    torn = 0;
    checks = 0;
    vTaskResume(reader);
    xTaskNotifyGive(writer);
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    vTaskSuspend(reader);
    vTaskDelay(2); /* the other core leaves the reader before the next experiment */
}

static void control_task(void *arg)
{
    (void)arg;
    rt_say_u32("cores", configNUMBER_OF_CORES);
    rt_say_u32("control task runs on core", portGET_CORE_ID());

    run_workers(BOTH);
    rt_say("two workers free to run on both cores");
    rt_say_u32("  worker 0 ran on core", core_of[0]);
    rt_say_u32("  worker 1 ran on core", core_of[1]);
    run_workers(CORE0);
    rt_say("two workers pinned to core 0");
    rt_say_u32("  worker 0 ran on core", core_of[0]);
    rt_say_u32("  worker 1 ran on core", core_of[1]);

    run_record(BOTH, 0u);
    rt_say_u32("record, both cores, scheduler suspended: torn records seen", torn);
    rt_say_u32("  checks by the reader", checks);
    run_record(CORE0, 0u);
    rt_say_u32("record, pinned to core 0, scheduler suspended: torn records seen", torn);
    rt_say_u32("  checks by the reader", checks);
    run_record(BOTH, 1u);
    rt_say_u32("record, both cores, critical sections: torn records seen", torn);
    rt_say_u32("  checks by the reader", checks);
    rt_finish(0);
}

void smp_platform_init(void);

int main(void)
{
    smp_platform_init();
    (void)xTaskCreate(work_task, "work0", configMINIMAL_STACK_SIZE, (void *)0, 2, &worker[0]);
    (void)xTaskCreate(work_task, "work1", configMINIMAL_STACK_SIZE, (void *)1, 2, &worker[1]);
    (void)xTaskCreate(writer_task, "writer", configMINIMAL_STACK_SIZE, NULL, 1, &writer);
    (void)xTaskCreate(reader_task, "reader", configMINIMAL_STACK_SIZE, NULL, 3, &reader);
    vTaskSuspend(reader);
    (void)xTaskCreate(control_task, "control", configMINIMAL_STACK_SIZE * 2, NULL, 4,
                      &control);
    vTaskCoreAffinitySet(control, CORE0);
    vTaskStartScheduler();
    for (;;) {
    }
}
