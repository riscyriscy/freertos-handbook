#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"
#include "rt_cyc.h"

/* What the interrupt priority numbers of the kernel mean on the processor. The
   program reads back the priority bytes of the interrupt controller to count the
   bits that the machine keeps, reads the priorities that the port gave to PendSV
   and SysTick, and reads BASEPRI in a task, inside a critical section and after
   it. A last part pends an interrupt of priority 160, the limit of the kernel,
   and one of priority 128, the level above it, inside a critical section and
   records which of them ran before the section ended. */

#define NVIC_IPR         ((volatile uint8_t *)0xE000E400u)
#define SCB_SHPR3_PENDSV (*(volatile uint8_t *)0xE000ED22u)
#define SCB_SHPR3_TICK   (*(volatile uint8_t *)0xE000ED23u)
#define SCB_AIRCR        (*(volatile uint32_t *)0xE000ED0Cu)

#define NOT_RUN 2u

static volatile uint32_t in_section;
static volatile uint32_t irq0_inside = NOT_RUN;
static volatile uint32_t irq1_inside = NOT_RUN;

void Irq0_Handler(void)
{
    irq0_inside = in_section;
}

void Irq1_Handler(void)
{
    irq1_inside = in_section;
}

static uint32_t read_basepri(void)
{
    uint32_t value;
    __asm volatile("mrs %0, basepri" : "=r"(value));
    return value;
}

static void priority_bits(void)
{
    NVIC_IPR[2] = 0xFFu; /* interrupt 2 is never enabled in this program */
    uint32_t back = NVIC_IPR[2];
    uint32_t bits = 0;
    for (uint32_t v = back; (v & 0x80u) != 0u; v <<= 1) {
        bits++;
    }
    rt_say_u32("written to a priority byte", 0xFFu);
    rt_say_u32("read back from it", back);
    rt_say_u32("priority bits that the machine keeps", bits);
    rt_say_u32("configPRIO_BITS", configPRIO_BITS);
    rt_say_u32("PRIGROUP field of AIRCR", (SCB_AIRCR >> 8) & 7u);
}

static void kernel_numbers(void)
{
    rt_say_u32("configKERNEL_INTERRUPT_PRIORITY", configKERNEL_INTERRUPT_PRIORITY);
    rt_say_u32("priority byte of PendSV set by the port", SCB_SHPR3_PENDSV);
    rt_say_u32("priority byte of SysTick set by the port", SCB_SHPR3_TICK);
    rt_say_u32("configMAX_SYSCALL_INTERRUPT_PRIORITY",
               configMAX_SYSCALL_INTERRUPT_PRIORITY);
    rt_say_u32("BASEPRI in a task", read_basepri());
    taskENTER_CRITICAL();
    uint32_t inside = read_basepri();
    taskEXIT_CRITICAL();
    rt_say_u32("BASEPRI inside taskENTER_CRITICAL", inside);
    rt_say_u32("BASEPRI after taskEXIT_CRITICAL", read_basepri());
}

static void boundary(void)
{
    rt_irq_setup(0, 160);
    rt_irq_setup(1, 128);
    rt_say_u32("priority byte of interrupt 0", NVIC_IPR[0]);
    rt_say_u32("priority byte of interrupt 1", NVIC_IPR[1]);
    vTaskDelay(pdMS_TO_TICKS(5));
    taskENTER_CRITICAL();
    in_section = 1;
    rt_irq_pend(0);
    rt_irq_pend(1);
    rt_cyc_spin(10000);
    in_section = 0;
    taskEXIT_CRITICAL();
    rt_say_u32("interrupt 0, priority 160, ran inside the section", irq0_inside);
    rt_say_u32("interrupt 1, priority 128, ran inside the section", irq1_inside);
}

static void driver_task(void *arg)
{
    (void)arg;
    priority_bits();
    kernel_numbers();
    boundary();
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(driver_task, "driver", configMINIMAL_STACK_SIZE, NULL, 2,
                      NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
