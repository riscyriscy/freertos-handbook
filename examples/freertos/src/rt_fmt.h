#ifndef RT_FMT_H
#define RT_FMT_H

#include <stdint.h>

/* Builds a line of output without the C library, for rt_say or for plat_puts on the bare
   processor. Each function appends to line at position n and returns the new length. The line
   holds at most RT_FMT_MAX characters, so a buffer of RT_FMT_MAX + 1 takes it and the 0. */

#define RT_FMT_MAX 90u

/* Appends the text. */
static inline unsigned rt_fmt_str(char *line, unsigned n, const char *text)
{
    while (*text != '\0' && n < RT_FMT_MAX) {
        line[n++] = *text++;
    }
    return n;
}

/* Appends the value in decimal, right aligned in a field of width characters (0: no field). */
static inline unsigned rt_fmt_u32(char *line, unsigned n, uint32_t value, unsigned width)
{
    char digits[10];
    unsigned d = 0;
    do {
        digits[d++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    for (unsigned pad = d; pad < width && n < RT_FMT_MAX; pad++) {
        line[n++] = ' ';
    }
    while (d > 0u && n < RT_FMT_MAX) {
        line[n++] = digits[--d];
    }
    return n;
}

/* Appends "0x" and the value as eight hexadecimal digits. */
static inline unsigned rt_fmt_hex(char *line, unsigned n, uint32_t value)
{
    n = rt_fmt_str(line, n, "0x");
    for (unsigned i = 0; i < 8u && n < RT_FMT_MAX; i++) {
        line[n++] = "0123456789abcdef"[(value >> (28u - 4u * i)) & 0xFu];
    }
    return n;
}

/* Appends spaces up to the column. */
static inline unsigned rt_fmt_pad(char *line, unsigned n, unsigned column)
{
    while (n < column && n < RT_FMT_MAX) {
        line[n++] = ' ';
    }
    return n;
}

#endif
