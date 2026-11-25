/* The CMSDK watchdog counts down twice before it resets. The first zero raises the interrupt, which
 * the machine mps2-an386 wires to the non-maskable interrupt, and the counter reloads. The second
 * zero resets the system if nobody cleared the interrupt in between. The program starts the
 * watchdog and feeds it never. The handler of the first expiry samples the counter and SysTick,
 * and the sampled values survive the reset in a .noinit record. */
#include <stdint.h>

#include "platform.h"
#include "wdt.h"

#define SYST_CSR  (*(volatile uint32_t *)0xE000E010u)
#define SYST_RVR  (*(volatile uint32_t *)0xE000E014u)
#define SYST_CVR  (*(volatile uint32_t *)0xE000E018u)
#define WDOGVALUE (*(volatile uint32_t *)0x40008004u)
#define LOAD      0x00100000u
#define MAGIC     0x57445432u /* "WDT2" */

struct trace {
    uint32_t magic;
    uint32_t start; /* SysTick when the watchdog was started */
    uint32_t nmi;   /* SysTick at the first expiry */
    uint32_t value; /* the watchdog counter on entry to the handler */
    uint32_t last;  /* SysTick at the last sample before the reset */
};

static struct trace trace __attribute__((section(".noinit")));

void NMI_Handler(void)
{
    trace.nmi = SYST_CVR;
    trace.value = WDOGVALUE;
    for (;;) {
        trace.last = SYST_CVR; /* the last value stored before the reset */
    }
}

/* Prints a text and a number. SysTick counts down 24 bits, so a difference is taken modulo 2^24. */
static void say(const char *text, uint32_t number)
{
    char line[96];
    unsigned i = 0;
    for (; *text != '\0'; i++, text++) {
        line[i] = *text;
    }
    char digits[12];
    unsigned n = 0;
    do {
        digits[n++] = (char)('0' + number % 10u);
        number /= 10u;
    } while (number != 0u);
    while (n != 0u) {
        line[i++] = digits[--n];
    }
    line[i] = '\0';
    plat_puts(line);
}

int main(void)
{
    if (trace.magic == MAGIC) {
        say("counts from the start to the first expiry: ", (trace.start - trace.nmi) & 0xFFFFFFu);
        say("counter value on entry to the handler: ", trace.value);
        say("counts from the first expiry to the last sample before the reset: ",
            (trace.nmi - trace.last) & 0xFFFFFFu);
        plat_exit(0);
    }
    trace.magic = MAGIC;
    SYST_RVR = 0x00FFFFFFu;
    SYST_CVR = 0u;
    SYST_CSR = 5u; /* processor clock, no interrupt, enable */
    trace.start = SYST_CVR;
    wdt_start(LOAD);
    for (;;) {
    }
}
