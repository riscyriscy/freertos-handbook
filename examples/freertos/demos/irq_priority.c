#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"
#include "rt_cyc.h"

/* What the interrupt priority numbers of the kernel mean on the processor. The
   program reads back the priority bytes of the interrupt controller to count the
   bits that the machine keeps, reads the priorities that the port gave to PendSV
   and SysTick, and reads BASEPRI in a task, inside a critical section and after
   it. A fourth part pends an interrupt of priority 160, the limit of the kernel,
   and one of priority 128, the level above it, inside a critical section and
   records which of them ran before the section ended. The last three parts change
   the priority grouping, PRIGROUP in AIRCR, which splits each priority byte into a
   group priority and a sub-priority. The machine keeps all eight bits of a byte, so
   every split can be tried. The fifth part pends an interrupt of priority 192 and,
   from its handler, one of priority 128, and records whether the second ran before
   the first returned. The sixth part repeats the critical section of the fourth under
   three splits. The last part leaves PRIGROUP at 4, the value that a chip with three
   bits needs, and calls a FromISR function from an interrupt, where the check of
   the port stops the program. */

#define NVIC_IPR         ((volatile uint8_t *)0xE000E400u)
#define SCB_SHPR3_PENDSV (*(volatile uint8_t *)0xE000ED22u)
#define SCB_SHPR3_TICK   (*(volatile uint8_t *)0xE000ED23u)
#define SCB_AIRCR        (*(volatile uint32_t *)0xE000ED0Cu)

#define AIRCR_VECTKEY  0x05FA0000u
#define AIRCR_KEEP     0x0000F800u /* the bits of AIRCR that a write must keep */
#define PRIGROUP_SHIFT 8u

#define NOT_RUN 2u

enum { MODE_SECTION, MODE_NEST, MODE_NOTIFY };

static volatile uint32_t mode = MODE_SECTION;
static volatile uint32_t in_section;
static volatile uint32_t irq0_inside = NOT_RUN;
static volatile uint32_t irq1_inside = NOT_RUN;
static volatile uint32_t irq1_ran;
static volatile uint32_t irq1_ran_in_irq0;
static TaskHandle_t drv;

void Irq0_Handler(void)
{
    if (mode == MODE_NEST) {
        rt_irq_pend(1);
        __asm volatile("dsb\n\tisb" ::: "memory");
        rt_cyc_spin(500);
        irq1_ran_in_irq0 = irq1_ran;
    } else if (mode == MODE_NOTIFY) {
        BaseType_t woken = pdFALSE;
        vTaskNotifyGiveFromISR(drv, &woken);
        portYIELD_FROM_ISR(woken);
    } else {
        irq0_inside = in_section;
    }
}

void Irq1_Handler(void)
{
    irq1_ran = 1;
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
    uint32_t limit = configMAX_SYSCALL_INTERRUPT_PRIORITY;
    rt_say_u32("configMAX_SYSCALL_INTERRUPT_PRIORITY", limit);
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

static void set_prigroup(uint32_t group)
{
    uint32_t value = SCB_AIRCR & AIRCR_KEEP;
    SCB_AIRCR = AIRCR_VECTKEY | value | (group << PRIGROUP_SHIFT);
    __asm volatile("dsb\n\tisb" ::: "memory");
}

static const struct {
    uint32_t group;
    const char *name;
} splits[] = {
    {0u, "PRIGROUP 0, group bits 7:1"},
    {4u, "PRIGROUP 4, group bits 7:5"},
    {6u, "PRIGROUP 6, group bit 7"},
    {7u, "PRIGROUP 7, no group bits"},
};
#define N_SPLITS (sizeof(splits) / sizeof(splits[0]))

static void preemption(void)
{
    rt_irq_setup(0, 192);
    rt_irq_setup(1, 128);
    mode = MODE_NEST;
    for (uint32_t i = 0; i < N_SPLITS; i++) {
        set_prigroup(splits[i].group);
        irq1_ran = 0;
        irq1_ran_in_irq0 = 0;
        rt_irq_pend(0);
        vTaskDelay(pdMS_TO_TICKS(2));
        const char *what = irq1_ran_in_irq0 != 0u ? "128 preempted the handler at 192"
                                                  : "128 waited for the handler at 192";
        rt_say_str(splits[i].name, what);
    }
    set_prigroup(0);
    mode = MODE_SECTION;
}

static void grouped_section(void)
{
    static const char *const result[] = {
        "neither ran",
        "160 ran, 128 held",
        "128 ran, 160 held",
        "both ran",
    };
    rt_irq_setup(0, 160);
    rt_irq_setup(1, 128);
    for (uint32_t i = 0; i < 3u; i++) {
        set_prigroup(splits[i].group);
        irq0_inside = NOT_RUN;
        irq1_inside = NOT_RUN;
        taskENTER_CRITICAL();
        in_section = 1;
        rt_irq_pend(0);
        rt_irq_pend(1);
        rt_cyc_spin(10000);
        in_section = 0;
        taskEXIT_CRITICAL();
        vTaskDelay(pdMS_TO_TICKS(2));
        uint32_t ran = (irq1_inside == 1u ? 2u : 0u) | (irq0_inside == 1u ? 1u : 0u);
        rt_say_str(splits[i].name, result[ran]);
    }
    set_prigroup(0);
}

static void checked_split(void)
{
    set_prigroup(4);
    rt_irq_setup(0, 192);
    mode = MODE_NOTIFY;
    rt_say_u32("PRIGROUP field of AIRCR", (SCB_AIRCR >> PRIGROUP_SHIFT) & 7u);
    rt_say("interrupt 0 calls vTaskNotifyGiveFromISR");
    rt_irq_pend(0);
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
    rt_say("the task was woken and no assertion fired");
}

static void driver_task(void *arg)
{
    (void)arg;
    priority_bits();
    kernel_numbers();
    boundary();
    rt_say("an interrupt at 128 pended from the handler of an interrupt at 192");
    preemption();
    rt_say("interrupts at 160 and 128 pended inside a critical section, BASEPRI 160");
    grouped_section();
    checked_split();
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(driver_task, "driver", configMINIMAL_STACK_SIZE, NULL, 2, &drv);
    vTaskStartScheduler();
    for (;;) {
    }
}
