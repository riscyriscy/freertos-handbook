#include "cmsis_os2.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "rt.h"
#include "rt_cyc.h"

/* The CMSIS-RTOS2 layer of CMSIS-FreeRTOS over the kernel of the book. The program starts
   through osKernelInitialize and osKernelStart, creates its thread with osThreadNew, and
   compares four pairs of calls with the native calls that they wrap. An interrupt calls
   osMessageQueuePut, the same function that a thread calls. */

static osMessageQueueId_t os2_queue;
static QueueHandle_t native_queue;
static volatile osStatus_t isr_put_no_wait, isr_put_with_wait;

void Irq0_Handler(void)
{
    uint32_t v = 7u;
    isr_put_no_wait = osMessageQueuePut(os2_queue, &v, 0u, 0u);
    isr_put_with_wait = osMessageQueuePut(os2_queue, &v, 0u, 10u);
}

#define BEST_OF(expr)                                                                \
    ({                                                                               \
        uint32_t best_ = 0xFFFFFFFFu;                                                \
        for (int run_ = 0; run_ < 5; run_++) {                                       \
            uint32_t start_ = rt_cyc_now();                                          \
            expr;                                                                    \
            uint32_t c_ = rt_cyc_since(start_);                                      \
            best_ = c_ < best_ ? c_ : best_;                                         \
        }                                                                            \
        best_;                                                                       \
    })

static void main_thread(void *arg)
{
    (void)arg;
    uint32_t v = 1u, out;
    rt_say_u32("CMSIS priority of this thread", (uint32_t)osThreadGetPriority(
                                                    osThreadGetId()));
    rt_say_u32("FreeRTOS priority of the same task", uxTaskPriorityGet(NULL));
    rt_say_u32("configMAX_PRIORITIES", configMAX_PRIORITIES);
    rt_say_u32("bytes of the ready lists", configMAX_PRIORITIES * sizeof(List_t));
    rt_say_u32("tick frequency in Hz", osKernelGetTickFreq());

    osMutexId_t os2_mutex = osMutexNew(NULL);
    SemaphoreHandle_t native_mutex = xSemaphoreCreateMutex();
    TaskHandle_t self = xTaskGetCurrentTaskHandle();

    rt_say_u32("cycles, osMessageQueuePut and osMessageQueueGet",
               BEST_OF((void)osMessageQueuePut(os2_queue, &v, 0u, 0u);
                       (void)osMessageQueueGet(os2_queue, &out, NULL, 0u)));
    rt_say_u32("cycles, xQueueSend and xQueueReceive",
               BEST_OF((void)xQueueSend(native_queue, &v, 0);
                       (void)xQueueReceive(native_queue, &out, 0)));
    rt_say_u32("cycles, osThreadFlagsSet and osThreadFlagsWait",
               BEST_OF((void)osThreadFlagsSet(osThreadGetId(), 1u);
                       (void)osThreadFlagsWait(1u, osFlagsWaitAny, 0u)));
    rt_say_u32("cycles, xTaskNotify and xTaskNotifyWait",
               BEST_OF((void)xTaskNotify(self, 1u, eSetBits);
                       (void)xTaskNotifyWait(0u, 1u, &out, 0)));
    rt_say_u32("cycles, osMutexAcquire and osMutexRelease",
               BEST_OF((void)osMutexAcquire(os2_mutex, 0u);
                       (void)osMutexRelease(os2_mutex)));
    rt_say_u32("cycles, xSemaphoreTake and xSemaphoreGive",
               BEST_OF((void)xSemaphoreTake(native_mutex, 0);
                       (void)xSemaphoreGive(native_mutex)));
    rt_say_u32("cycles, osDelay(0)", BEST_OF(osDelay(0u)));
    rt_say_u32("cycles, vTaskDelay(0)", BEST_OF(vTaskDelay(0)));

    rt_irq_setup(0, 192);
    rt_irq_pend(0);
    rt_say_str("osMessageQueuePut in an interrupt, no wait",
               isr_put_no_wait == osOK ? "osOK" : "another status");
    rt_say_str("osMessageQueuePut in an interrupt, wait of 10",
               isr_put_with_wait == osErrorParameter ? "osErrorParameter"
                                                     : "another status");
    rt_say_u32("messages in the queue", osMessageQueueGetCount(os2_queue));
    rt_finish(0);
}

int main(void)
{
    (void)osKernelInitialize();
    os2_queue = osMessageQueueNew(4u, sizeof(uint32_t), NULL);
    native_queue = xQueueCreate(4, sizeof(uint32_t));
    const osThreadAttr_t attr = {.name = "main", .stack_size = 1024u,
                                 .priority = osPriorityNormal};
    (void)osThreadNew(main_thread, NULL, &attr);
    (void)osKernelStart();
    for (;;) {
    }
}
