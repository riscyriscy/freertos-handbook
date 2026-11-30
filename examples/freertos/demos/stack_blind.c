#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* What the stack analysis of Chapter 11 does not add up. A task that calls a handler
   from a table by pointer, and two interrupt handlers that nest on the main stack. The
   program measures both, so that the figure of tools/stack_depth.py can be checked
   against a run. */

#define TASK_STACK_WORDS 160u
#define PAINT_WORDS      256u
#define PAINT            0xA5A5A5A5u
#define LOW_IRQ          0u
#define HIGH_IRQ         1u
#define LOW_IRQ_PRIO     192u
#define HIGH_IRQ_PRIO    128u

extern uint32_t _estack;

/* The handler is chosen at run time, as a table of callbacks is, so the compiler cannot
   see which function runs. */
static volatile uint32_t selector;
static volatile uint32_t sink;

static uint32_t small_handler(uint32_t value)
{
    volatile uint8_t scratch[32];
    for (uint32_t i = 0; i < sizeof scratch; i++) {
        scratch[i] = (uint8_t)(value + i);
    }
    return scratch[value % sizeof scratch];
}

static uint32_t large_handler(uint32_t value)
{
    volatile uint8_t scratch[300];
    for (uint32_t i = 0; i < sizeof scratch; i++) {
        scratch[i] = (uint8_t)(value + i);
    }
    return scratch[value % sizeof scratch];
}

typedef uint32_t (*handler_t)(uint32_t);
static const handler_t table[] = {small_handler, large_handler};

static uint32_t dispatch(uint32_t index, uint32_t value)
{
    return table[index % 2u](value);
}

void Irq0_Handler(void)
{
    volatile uint8_t scratch[200];
    scratch[0] = 1u;
    rt_irq_pend(HIGH_IRQ);
    sink += scratch[0];
}

void Irq1_Handler(void)
{
    volatile uint8_t scratch[100];
    scratch[0] = 2u;
    sink += scratch[0];
}

/* The word that lies this many words below the top of the main stack. */
static volatile uint32_t *main_stack_word(uint32_t back)
{
    return (volatile uint32_t *)((uintptr_t)&_estack - (back * 4u));
}

static void paint_main_stack(void)
{
    for (uint32_t back = 1u; back <= PAINT_WORDS; back++) {
        *main_stack_word(back) = PAINT;
    }
}

static uint32_t main_stack_used(void)
{
    uint32_t words = PAINT_WORDS;
    while ((words > 0u) && (*main_stack_word(words) == PAINT)) {
        words--;
    }
    return words * 4u;
}

static uint32_t task_stack_used(void)
{
    return (TASK_STACK_WORDS - (uint32_t)uxTaskGetStackHighWaterMark(NULL)) * 4u;
}

static void worker(void *arg)
{
    (void)arg;
    selector = 0u;
    sink += dispatch(selector, 1u);
    rt_say_u32("task stack used after the small handler, bytes", task_stack_used());
    selector = 1u;
    sink += dispatch(selector, 2u);
    rt_say_u32("task stack used after the large handler, bytes", task_stack_used());

    rt_irq_setup(LOW_IRQ, LOW_IRQ_PRIO);
    rt_irq_setup(HIGH_IRQ, HIGH_IRQ_PRIO);
    paint_main_stack();
    rt_irq_pend(LOW_IRQ);
    vTaskDelay(pdMS_TO_TICKS(2));
    rt_say_u32("main stack used by the two nested handlers, bytes", main_stack_used());
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(worker, "worker", TASK_STACK_WORDS, NULL, 1, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
