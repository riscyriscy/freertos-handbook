#include "platform.h"

#include <stdint.h>

#define SYS_OPEN                     0x01
#define SYS_CLOSE                    0x02
#define SYS_WRITE                    0x05
#define SYS_WRITE0                   0x04
#define SYS_EXIT_EXTENDED            0x20
#define ADP_STOPPED_APPLICATION_EXIT 0x20026u

static int semihost(int op, const void *arg)
{
    register int r0 __asm__("r0") = op;
    register const void *r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xAB" : "+r"(r0) : "r"(r1) : "memory");
    return r0;
}

void plat_puts(const char *text)
{
    (void)semihost(SYS_WRITE0, text);
    (void)semihost(SYS_WRITE0, "\n");
}

void plat_write(const char *text)
{
    (void)semihost(SYS_WRITE0, text);
}

/* The semihosting file calls pass a block of words. The mode 4 is "w" and the mode 8 is "a". */
int plat_file_open(const char *name, int append)
{
    uint32_t length = 0;
    while (name[length] != '\0') {
        length++;
    }
    const uint32_t block[3] = {(uint32_t)name, append != 0 ? 8u : 4u, length};
    return semihost(SYS_OPEN, block);
}

/* SYS_WRITE returns the number of bytes that were not written. */
int plat_file_write(int handle, const char *data, unsigned length)
{
    const uint32_t block[3] = {(uint32_t)handle, (uint32_t)data, length};
    return semihost(SYS_WRITE, block) == 0 ? 0 : -1;
}

void plat_file_flush(int handle)
{
    (void)handle; /* the host writes each call at once */
}

void plat_file_close(int handle)
{
    const uint32_t block[1] = {(uint32_t)handle};
    (void)semihost(SYS_CLOSE, block);
}

/* The printf family of newlib references _sbrk, which its malloc calls to grow the heap. The kernel
   owns the heap of these programs and nothing here calls the malloc of newlib, so the call fails.
 */
void *_sbrk(int increment)
{
    (void)increment;
    return (void *)-1;
}

void plat_exit(int status)
{
    const uint32_t block[2] = {ADP_STOPPED_APPLICATION_EXIT, (uint32_t)status};
    (void)semihost(SYS_EXIT_EXTENDED, block);
    for (;;) {
    }
}
