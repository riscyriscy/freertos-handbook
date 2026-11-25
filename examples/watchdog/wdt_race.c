/* The race in a progress flag. The main loop reports its own bit over and over, and a SysTick
 * interrupt reports one bit of its own on each of its first 16 runs. The interrupt can run between
 * the load and the store of the main loop's update. The program does this twice: with the plain
 * update |= of a variable, and with wdt_progress, which is atomic. A bit of the interrupt that is
 * missing at the end was lost. */
#include <stdint.h>

#include "platform.h"
#include "wdt.h"

#define SYST_CSR (*(volatile uint32_t *)0xE000E010u)
#define SYST_RVR (*(volatile uint32_t *)0xE000E014u)
#define REPORTS  16u /* bits 0 to 15 are the interrupt's, bit 31 is the main loop's */

static volatile uint32_t plain;
static volatile unsigned runs;
static volatile unsigned use_atomic;

void SysTick_Handler(void)
{
    if (runs < REPORTS) {
        if (use_atomic != 0u) {
            wdt_progress(runs);
        } else {
            plain |= 1u << runs;
        }
        runs++;
    }
}

static void say(const char *text, unsigned number)
{
    char line[96];
    unsigned i = 0;
    for (; *text != '\0'; i++, text++) {
        line[i] = *text;
    }
    if (number >= 10u) {
        line[i++] = (char)('0' + number / 10u);
    }
    line[i++] = (char)('0' + number % 10u);
    line[i] = '\0';
    plat_puts(line);
}

static unsigned lost(uint32_t bits)
{
    unsigned n = 0;
    for (unsigned b = 0; b < REPORTS; b++) {
        n += (bits >> b & 1u) == 0u;
    }
    return n;
}

static unsigned trial(unsigned atomic)
{
    use_atomic = atomic;
    runs = 0;
    plain = 0;
    SYST_RVR = 40u - 1u; /* an interrupt every 40 cycles */
    SYST_CSR = 7u;
    while (runs < REPORTS) {
        if (atomic != 0u) {
            wdt_progress(31u);
        } else {
            plain |= 1u << 31;
        }
    }
    SYST_CSR = 0u;
    return lost(atomic != 0u ? wdt_reported() : plain);
}

int main(void)
{
    say("plain |=, reports lost out of 16: ", trial(0u));
    say("wdt_progress, reports lost out of 16: ", trial(1u));
    plat_exit(0);
}
