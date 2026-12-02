#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdint.h>

void plat_puts(const char *text);  /* write text and a newline to the console */
void plat_write(const char *text); /* write text to the console, with no newline */
void plat_exit(int status) __attribute__((noreturn));
void plat_say_u32(const char *label, uint32_t value); /* write "label: value" and a newline */

/* Files, for the sinks of the log task. A handle is 0 or more. A call that fails returns -1. */
int plat_file_open(const char *name, int append); /* append is 0: create the file or empty it */
int plat_file_write(int handle, const char *data, unsigned length);
void plat_file_flush(int handle);
void plat_file_close(int handle);

#endif
