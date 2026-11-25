#include "wdt.h"

#define WDOG(offset)  (*(volatile uint32_t *)(0x40008000u + (offset)))
#define WDOGLOAD      0x000u
#define WDOGCONTROL   0x008u
#define WDOGINTCLR    0x00Cu /* a write reloads the counter and clears the interrupt */
#define WDOGLOCK      0xC00u
#define CONTROL_INTEN 1u
#define CONTROL_RESEN 2u
#define UNLOCK_KEY    0x1ACCE551u

/* The bits are set and cleared with atomic operations, which are LDREX and STREX on
   the Cortex-M4. A task or an interrupt that runs between the load and the store of a
   plain update would lose its bit. */
static volatile uint32_t seen;

void wdt_start(uint32_t load)
{
    WDOG(WDOGLOCK) = UNLOCK_KEY;
    WDOG(WDOGLOAD) = load;
    WDOG(WDOGCONTROL) = CONTROL_INTEN | CONTROL_RESEN;
}

void wdt_feed(void)
{
    WDOG(WDOGINTCLR) = 1u;
}

void wdt_progress(unsigned bit)
{
    (void)__atomic_fetch_or(&seen, 1u << bit, __ATOMIC_RELAXED);
}

uint32_t wdt_reported(void)
{
    return __atomic_load_n(&seen, __ATOMIC_RELAXED);
}

/* Clears the bits that the test saw, and no others: a report that arrives after
   the test and sets another bit is kept for the next feed. */
void wdt_service(uint32_t required)
{
    uint32_t now = __atomic_load_n(&seen, __ATOMIC_RELAXED);
    if ((now & required) == required) {
        (void)__atomic_fetch_and(&seen, ~now, __ATOMIC_RELAXED);
        wdt_feed();
    }
}
