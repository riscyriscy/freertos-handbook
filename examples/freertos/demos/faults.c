#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* A fault in a task, reported with the name of the task, the cause and the address of the failing
   instruction. FAULT selects the mistake: 1 a write to memory that does not exist, 2 a division by
   zero, 3 an unaligned word access, 4 a call through a pointer with the Thumb bit clear. */

#ifndef FAULT
#define FAULT 1
#endif

#define SCB_CCR   (*(volatile uint32_t *)0xE000ED14u)
#define SCB_SHCSR (*(volatile uint32_t *)0xE000ED24u)
#define SCB_CFSR  (*(volatile uint32_t *)0xE000ED28u)
#define SCB_HFSR  (*(volatile uint32_t *)0xE000ED2Cu)
#define SCB_BFAR  (*(volatile uint32_t *)0xE000ED38u)

static const char *const cfsr_names[32] = {
    [0] = "IACCVIOL", [1] = "DACCVIOL",    [3] = "MUNSTKERR",    [4] = "MSTKERR",
    [8] = "IBUSERR",  [9] = "PRECISERR",   [10] = "IMPRECISERR", [11] = "UNSTKERR",
    [12] = "STKERR",  [16] = "UNDEFINSTR", [17] = "INVSTATE",    [18] = "INVPC",
    [19] = "NOCP",    [24] = "UNALIGNED",  [25] = "DIVBYZERO",
};

static void hex(char *out, uint32_t v)
{
    static const char digits[] = "0123456789abcdef";
    out[0] = '0';
    out[1] = 'x';
    for (unsigned i = 0; i < 8u; i++) {
        out[2u + i] = digits[(v >> (28u - 4u * i)) & 0xFu];
    }
    out[10] = '\0';
}

static void say_hex(const char *label, uint32_t v)
{
    char text[11];
    hex(text, v);
    rt_say_str(label, text);
}

void fault_report(const uint32_t *frame, uint32_t exc_return)
{
    uint32_t cfsr = SCB_CFSR;
    if ((exc_return & 4u) != 0u) {
        rt_say_str("fault in task", pcTaskGetName(xTaskGetCurrentTaskHandle()));
    } else {
        rt_say("fault in an exception handler or before the scheduler started");
    }
    say_hex("exception return", exc_return);
    say_hex("CFSR", cfsr);
    say_hex("HFSR", SCB_HFSR);
    for (unsigned bit = 0; bit < 32u; bit++) {
        if (((cfsr >> bit) & 1u) != 0u && cfsr_names[bit] != NULL) {
            rt_say_str("cause", cfsr_names[bit]);
        }
    }
    if ((cfsr & (1u << 15)) != 0u) {
        say_hex("BFAR", SCB_BFAR);
    }
    say_hex("stacked pc", frame[6]);
    say_hex("stacked lr", frame[5]);
    say_hex("stacked xpsr", frame[7]);
    rt_finish(0);
}

/* The stack that holds the frame is the one that the exception return value names: bit 2 set means
   the process stack, which is the stack of a task. */
#define FAULT_HANDLER(name)                                                                        \
    __attribute__((naked)) void name(void)                                                         \
    {                                                                                              \
        __asm volatile("tst lr, #4\n"                                                              \
                       "ite eq\n"                                                                  \
                       "mrseq r0, msp\n"                                                           \
                       "mrsne r0, psp\n"                                                           \
                       "mov r1, lr\n"                                                              \
                       "b fault_report\n");                                                        \
    }

FAULT_HANDLER(HardFault_Handler)
FAULT_HANDLER(BusFault_Handler)
FAULT_HANDLER(UsageFault_Handler)

static uint32_t buffer[4] __attribute__((unused));

__attribute__((noinline)) static uint32_t convert(uint32_t raw, uint32_t divisor)
{
#if FAULT == 1
    (void)divisor;
    *(volatile uint32_t *)0xA0000000u = raw;
    return raw;
#elif FAULT == 2
    uint32_t quotient = raw / divisor;
    return quotient * 3u + 1u;
#elif FAULT == 3
    (void)raw;
    (void)divisor;
    return *(volatile uint32_t *)((uintptr_t)&buffer[0] + 1u);
#else
    (void)divisor;
    /* An even address has the Thumb bit clear, so the processor would switch to the ARM state. */
    __asm volatile("blx %0" ::"r"(&buffer[0])
                   : "r0", "r1", "r2", "r3", "r12", "lr", "cc", "memory");
    return raw;
#endif
}

static void sensor_task(void *arg)
{
    (void)arg;
    volatile uint32_t zero = 0;
    for (uint32_t sample = 1;; sample++) {
        vTaskDelay(pdMS_TO_TICKS(10));
        rt_say_u32("sample", sample);
        if (sample == 3u) {
            rt_say_u32("converted value", convert(sample, zero));
        }
    }
}

int main(void)
{
    SCB_SHCSR |= (1u << 17) | (1u << 18); /* enable the bus fault and the usage fault */
    SCB_CCR |= (1u << 4) | (1u << 3);     /* trap a division by zero and an unaligned access */
    (void)xTaskCreate(sensor_task, "sensor", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
