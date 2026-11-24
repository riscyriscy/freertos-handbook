#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"
#include "rt_cyc.h"
#include "spsc_ring.h"

/* An interrupt above the limit of the kernel hands samples to a task through a ring with
   no lock. Interrupt 0 has priority 64, so no critical section of the kernel masks it
   and it may not call any function of the kernel. It pushes the sample and pends
   interrupt 1, which has priority 192 and wakes the consumer with a notification. The
   device task pends interrupt 0 every millisecond, then in a burst that the consumer
   cannot follow, then once inside a critical section. */

#define FAST_IRQ_PRIORITY 64u  /* level 2: more urgent than the limit of 160 */
#define WAKE_IRQ_PRIORITY 192u /* level 6: may call FromISR functions */

static spsc_ring_t ring;
static TaskHandle_t consumer;
static volatile uint32_t pushed, dropped, fast_runs;

void Irq0_Handler(void)
{
    fast_runs++;
    if (spsc_push(&ring, ++pushed)) {
        rt_irq_pend(1);
    } else {
        dropped++;
    }
}

void Irq1_Handler(void)
{
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(consumer, &woken);
    portYIELD_FROM_ISR(woken);
}

static void device_task(void *arg)
{
    (void)arg;
    for (int i = 0; i < 30; i++) {
        rt_irq_pend(0);
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    for (int i = 0; i < 12; i++) { /* the consumer has a lower priority */
        rt_irq_pend(0);
    }
    vTaskDelay(pdMS_TO_TICKS(5));

    taskENTER_CRITICAL();
    uint32_t before = fast_runs;
    rt_irq_pend(0);
    uint32_t ran_inside = fast_runs - before;
    taskEXIT_CRITICAL();
    vTaskDelay(pdMS_TO_TICKS(5));
    rt_say_u32("interrupt 0 runs inside a critical section of the kernel", ran_inside);
    vTaskDelete(NULL);
}

static void consumer_task(void *arg)
{
    (void)arg;
    uint32_t received = 0, last = 0, gaps = 0, value;
    while (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50)) != 0u) {
        while (spsc_pop(&ring, &value)) {
            received++;
            if (value != last + 1u) {
                gaps++;
            }
            last = value;
        }
    }
    rt_say_u32("samples pushed by interrupt 0", pushed - dropped);
    rt_say_u32("samples refused because the ring was full", dropped);
    rt_say_u32("samples received by the task", received);
    rt_say_u32("gaps in the sequence", gaps);

    spsc_ring_t local = {0};
    uint32_t best = 0xFFFFFFFFu;
    for (int run = 0; run < 5; run++) {
        uint32_t start = rt_cyc_now();
        (void)spsc_push(&local, 1u);
        (void)spsc_pop(&local, &value);
        uint32_t c = rt_cyc_since(start);
        if (c < best) {
            best = c;
        }
    }
    rt_say_u32("cycles for one push and one pop", best);
    rt_finish(0);
}

int main(void)
{
    rt_irq_setup(0, FAST_IRQ_PRIORITY);
    rt_irq_setup(1, WAKE_IRQ_PRIORITY);
    (void)xTaskCreate(consumer_task, "consumer", configMINIMAL_STACK_SIZE, NULL, 2,
                      &consumer);
    (void)xTaskCreate(device_task, "device", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
