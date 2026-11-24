#include "FreeRTOS.h"
#include "task.h"

/* What the SMP port asks of the platform, for the SSE-200 subsystem of mps2-an521: release
   the second core, interrupt a core so that it reschedules, and bring the second core
   into the scheduler. The registers are those of the secure address map. */

#define SYSCTL_INITSVTOR1 (*(volatile uint32_t *)0x50021114u)
#define SYSCTL_CPUWAIT    (*(volatile uint32_t *)0x50021118u)
#define MHU0_CPU0INTR_SET (*(volatile uint32_t *)0x50003004u)
#define MHU0_CPU0INTR_CLR (*(volatile uint32_t *)0x50003008u)
#define MHU0_CPU1INTR_SET (*(volatile uint32_t *)0x50003014u)
#define MHU0_CPU1INTR_CLR (*(volatile uint32_t *)0x50003018u)
#define NVIC_ISER0        (*(volatile uint32_t *)0xE000E100u)
#define NVIC_IPR          ((volatile uint8_t *)0xE000E400u)
#define SCB_ICSR          (*(volatile uint32_t *)0xE000ED04u)
#define MHU_IRQ           6u

extern const void *const vector_table1[];
extern volatile uint8_t ucPrimaryCoreInitDoneFlag;
extern volatile uint8_t ucSecondaryCoresReadyFlags[];
void vPortConfigureInterruptPriorities(void);
void vStartFirstTask(void);

/* Each core enables the interrupt of the MHU in its own NVIC, at the priority of the
   kernel. */
static void enable_mhu_interrupt(void)
{
    NVIC_IPR[MHU_IRQ] = configKERNEL_INTERRUPT_PRIORITY;
    NVIC_ISER0 = 1u << MHU_IRQ;
}

void smp_platform_init(void)
{
    enable_mhu_interrupt();
}

/* configWAKE_SECONDARY_CORES: core 1 waits in reset until CPUWAIT bit 1 is cleared. */
BaseType_t smp_wake_secondary(void)
{
    SYSCTL_INITSVTOR1 = (uint32_t)vector_table1;
    SYSCTL_CPUWAIT &= ~2u;
    return pdTRUE;
}

/* portYIELD_CORE: a doorbell of the MHU raises interrupt 6 on the other core. */
void vInterruptCore(uint8_t core)
{
    if (core == 0u) {
        MHU0_CPU0INTR_SET = 1u;
    } else {
        MHU0_CPU1INTR_SET = 1u;
    }
}

void Mhu0_Handler(void)
{
    if (portGET_CORE_ID() == 0u) {
        MHU0_CPU0INTR_CLR = 1u;
    } else {
        MHU0_CPU1INTR_CLR = 1u;
    }
    SCB_ICSR = 1u << 28; /* pend PendSV: reschedule on this core */
}

void smp_secondary_main(void)
{
    while (ucPrimaryCoreInitDoneFlag == 0u) {
    }
    vPortConfigureInterruptPriorities();
    enable_mhu_interrupt();
    ucSecondaryCoresReadyFlags[0] = 1u;
    vStartFirstTask();
}
