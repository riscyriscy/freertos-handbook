#include "platform.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

void plat_puts(const char *text)
{
    puts(text);
}

void plat_write(const char *text)
{
    fputs(text, stdout);
}

void plat_exit(int status)
{
    exit(status);
}

int plat_file_open(const char *name, int append)
{
    return open(name, O_WRONLY | O_CREAT | (append != 0 ? O_APPEND : O_TRUNC), 0644);
}

int plat_file_write(int handle, const char *data, unsigned length)
{
    return write(handle, data, length) == (ssize_t)length ? 0 : -1;
}

void plat_file_flush(int handle)
{
    (void)fsync(handle);
}

void plat_file_close(int handle)
{
    (void)close(handle);
}
