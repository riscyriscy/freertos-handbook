#ifndef LOG_FILE_H
#define LOG_FILE_H

#include <stddef.h>
#include <stdint.h>

#include "log.h"

/* A sink that writes lines to files and rotates them. It fills a file until the next line would
   make it longer than max_bytes, closes it, and opens the next of a ring of file_count files,
   emptying that file if it exists. The oldest lines are lost when the ring wraps, and the files
   together never hold more than file_count * max_bytes. The files are named
   <prefix><number><suffix>, with a number from 0 to file_count - 1, for example log_0.txt. */

typedef struct {
    const char *prefix;
    const char *suffix;
    uint32_t max_bytes;
    uint8_t file_count; /* 1 to 10 */
    /* The state below belongs to the sink. log_file_init() sets it. */
    int handle;     /* -1 while no file is open */
    uint8_t index;  /* the file that is open or the next to open */
    uint32_t bytes; /* bytes in the open file */
    uint32_t rotations;
    uint32_t errors; /* lines that could not be written */
    int retry;       /* 1 after a failed write: the next open appends and keeps the count */
} log_file_t;

void log_file_init(log_file_t *file, const char *prefix, const char *suffix, uint32_t max_bytes,
                   uint8_t file_count);
void log_file_write(void *context, log_level_t level, const char *line, size_t length);
void log_file_flush(void *context);
void log_file_close(log_file_t *file);

#endif
