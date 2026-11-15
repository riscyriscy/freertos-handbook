#include "FreeRTOS.h"
#include "task.h"

#include "app.h"
#include "app_config.h"
#include "rt.h"

/* The exception handlers for the faults of the processor. Each one finds the stack that holds the
   registers of the code that failed and calls app_fault_report(), which names the task, the cause
   and the address. Chapter 22 explains the registers and how to map the address to a line. */

#define SCB_CCR   (*(volatile uint32_t *)0xE000ED14u)
#define SCB_SHCSR (*(volatile uint32_t *)0xE000ED24u)
#define SCB_CFSR  (*(volatile uint32_t *)0xE000ED28u)
#define SCB_HFSR  (*(volatile uint32_t *)0xE000ED2Cu)
#define SCB_MMFAR (*(volatile uint32_t *)0xE000ED34u)
#define SCB_BFAR  (*(volatile uint32_t *)0xE000ED38u)

static const char *const cfsr_names[32] = {
    [0] = "IACCVIOL", [1] = "DACCVIOL",    [3] = "MUNSTKERR",    [4] = "MSTKERR",
    [8] = "IBUSERR",  [9] = "PRECISERR",   [10] = "IMPRECISERR", [11] = "UNSTKERR",
    [12] = "STKERR",  [16] = "UNDEFINSTR", [17] = "INVSTATE",    [18] = "INVPC",
    [19] = "NOCP",    [24] = "UNALIGNED",  [25] = "DIVBYZERO",
};

void app_fault_init(void)
{
    SCB_SHCSR |= (1u << 16) | (1u << 17) | (1u << 18); /* memory management, bus and usage fault */
    SCB_CCR |= (1u << 4) | (1u << 3); /* trap a division by zero and an unaligned access */
}

static void say_hex(const char *label, uint32_t v)
{
    static const char digits[] = "0123456789abcdef";
    char text[11];
    text[0] = '0';
    text[1] = 'x';
    for (unsigned i = 0; i < 8u; i++) {
        text[2u + i] = digits[(v >> (28u - 4u * i)) & 0xFu];
    }
    text[10] = '\0';
    rt_say_str(label, text);
}

void app_fault_report(const uint32_t *frame, uint32_t exc_return)
{
    uint32_t cfsr = SCB_CFSR;
    if ((exc_return & 4u) != 0u) {
        rt_say_str("fault in task", pcTaskGetName(xTaskGetCurrentTaskHandle()));
    } else {
        rt_say("fault in an exception handler or before the scheduler started");
    }
    say_hex("CFSR", cfsr);
    say_hex("HFSR", SCB_HFSR);
    for (unsigned bit = 0; bit < 32u; bit++) {
        if (((cfsr >> bit) & 1u) != 0u && cfsr_names[bit] != NULL) {
            rt_say_str("cause", cfsr_names[bit]);
        }
    }
    if ((cfsr & (1u << 7)) != 0u) {
        say_hex("MMFAR", SCB_MMFAR);
    }
    if ((cfsr & (1u << 15)) != 0u) {
        say_hex("BFAR", SCB_BFAR);
    }
    say_hex("stacked pc", frame[6]);
    say_hex("stacked lr", frame[5]);
    app_fatal(APP_EXIT_FAULT, "processor fault");
}

/* Bit 2 of the exception return value says which stack held the code that failed: set means the
   stack of a task, clear means the main stack. The handler passes that stack to the report. */
#define FAULT_HANDLER(name)                                                                        \
    __attribute__((naked)) void name(void)                                                         \
    {                                                                                              \
        __asm volatile("tst lr, #4\n"                                                              \
                       "ite eq\n"                                                                  \
                       "mrseq r0, msp\n"                                                           \
                       "mrsne r0, psp\n"                                                           \
                       "mov r1, lr\n"                                                              \
                       "b app_fault_report\n");                                                    \
    }

FAULT_HANDLER(HardFault_Handler)
FAULT_HANDLER(MemManage_Handler)
FAULT_HANDLER(BusFault_Handler)
FAULT_HANDLER(UsageFault_Handler)
