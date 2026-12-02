#include "platform.h"

/* "label: value" on one line, with no printf. The bare processor programs use it so that the
   listing of a program shows the experiment and not the formatting. */
void plat_say_u32(const char *label, uint32_t value)
{
    char line[80];
    unsigned n = 0;
    while (*label != '\0' && n < 60u) {
        line[n++] = *label++;
    }
    line[n++] = ':';
    line[n++] = ' ';
    char digits[11];
    unsigned d = 0;
    do {
        digits[d++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    while (d > 0u) {
        line[n++] = digits[--d];
    }
    line[n] = '\0';
    plat_puts(line);
}
