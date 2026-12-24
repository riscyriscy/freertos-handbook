#include <stdint.h>

/* Start-up code for the two Cortex-M33 cores of mps2-an521. Core 0 runs Reset_Handler,
   which prepares memory and calls main. Core 1 runs Reset1_Handler when core 0 releases
   it, and joins the scheduler through smp_secondary_main. Both tables send SVCall, PendSV
   and SysTick to the handlers of the port and interrupt 6, the MHU, to the handler of
   smp_platform.c. */

extern uint32_t _estack0, _estack1, _sidata, _sdata, _edata, _sbss, _ebss;
int main(void);
void smp_secondary_main(void);

void Default_Handler(void)
{
    for (;;) {
    }
}

void HardFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void) __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void) __attribute__((weak, alias("Default_Handler")));
void Mhu0_Handler(void) __attribute__((weak, alias("Default_Handler")));

void Reset_Handler(void)
{
    const uint32_t *src = &_sidata;
    for (uint32_t *dst = &_sdata; dst < &_edata;) {
        *dst++ = *src++;
    }
    for (uint32_t *dst = &_sbss; dst < &_ebss;) {
        *dst++ = 0;
    }
    (void)main();
    Default_Handler();
}

void Reset1_Handler(void)
{
    smp_secondary_main();
    Default_Handler();
}

typedef void (*vector_t)(void);

#define SYSTEM_VECTORS(stack, reset)                                                               \
    (vector_t) & (stack), reset, Default_Handler, HardFault_Handler, Default_Handler,              \
        Default_Handler, Default_Handler, Default_Handler, 0, 0, 0, SVC_Handler, Default_Handler,  \
        0, PendSV_Handler, SysTick_Handler

/* Sixteen system entries and seven device interrupts, of which the MHU is the last. */
__attribute__((section(".isr_vector0"), used)) const vector_t vector_table0[23] = {
    SYSTEM_VECTORS(_estack0, Reset_Handler),
    Default_Handler,
    Default_Handler,
    Default_Handler,
    Default_Handler,
    Default_Handler,
    Default_Handler,
    Mhu0_Handler,
};
__attribute__((section(".isr_vector1"), used)) const vector_t vector_table1[23] = {
    SYSTEM_VECTORS(_estack1, Reset1_Handler),
    Default_Handler,
    Default_Handler,
    Default_Handler,
    Default_Handler,
    Default_Handler,
    Default_Handler,
    Mhu0_Handler,
};
