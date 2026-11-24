#ifndef MPS2_AN386_H
#define MPS2_AN386_H
/* A minimal CMSIS device header for the Cortex-M4 of the QEMU machine mps2-an386:
   the exception numbers, two device interrupts and the options of core_cm4.h. */

typedef enum {
    NonMaskableInt_IRQn = -14,
    HardFault_IRQn = -13,
    MemoryManagement_IRQn = -12,
    BusFault_IRQn = -11,
    UsageFault_IRQn = -10,
    SVCall_IRQn = -5,
    DebugMonitor_IRQn = -4,
    PendSV_IRQn = -2,
    SysTick_IRQn = -1,
    Irq0_IRQn = 0,
    Irq1_IRQn = 1
} IRQn_Type;

#define __CM4_REV              0x0001U
#define __MPU_PRESENT          1U
#define __VTOR_PRESENT         1U
#define __NVIC_PRIO_BITS       3U
#define __Vendor_SysTickConfig 0U
#define __FPU_PRESENT          0U

#include <stdint.h>

#include "core_cm4.h"

/* The processor clock, which os_systick.c reads. */
extern uint32_t SystemCoreClock;

#endif
