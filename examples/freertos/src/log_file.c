#include "log_file.h"

#include "platform.h"

#define NAME_MAX_CHARS 48u

void log_file_init(log_file_t *file, const char *prefix, const char *suffix, uint32_t max_bytes,
                   uint8_t file_count)
{
    file->prefix = prefix;
    file->suffix = suffix;
    file->max_bytes = max_bytes;
    file->file_count = file_count;
    file->handle = -1;
    file->index = 0;
    file->bytes = 0;
    file->rotations = 0;
    file->errors = 0;
    file->retry = 0;
}

static size_t copy(char *to, size_t n, const char *from)
{
    while (*from != '\0' && n < NAME_MAX_CHARS - 1u) {
        to[n++] = *from++;
    }
    return n;
}

/* Opens the file with the number file->index. A new file is emptied, and a file that is opened
   again after a failed write is appended to. */
static int open_current(log_file_t *file)
{
    char name[NAME_MAX_CHARS];
    size_t n = copy(name, 0, file->prefix);
    name[n++] = (char)('0' + file->index);
    n = copy(name, n, file->suffix);
    name[n] = '\0';
    file->handle = plat_file_open(name, file->retry);
    if (file->retry == 0) {
        file->bytes = 0;
    }
    file->retry = 0;
    return file->handle;
}

void log_file_write(void *context, log_level_t level, const char *line, size_t length)
{
    (void)level;
    log_file_t *file = context;
    uint32_t needed = (uint32_t)length + 1u; /* the line and its line feed */

    if (file->handle >= 0 && file->bytes > 0u && file->bytes + needed > file->max_bytes) {
        plat_file_close(file->handle);
        file->handle = -1;
        file->index = (uint8_t)((file->index + 1u) % file->file_count);
        file->rotations++;
    }
    if (file->handle < 0 && open_current(file) < 0) {
        file->errors++;
        return;
    }
    char buffer[LOG_LINE_MAX + 1u];
    for (size_t i = 0; i < length; i++) {
        buffer[i] = line[i];
    }
    buffer[length] = '\n';
    if (plat_file_write(file->handle, buffer, (unsigned)needed) != 0) {
        file->errors++;
        plat_file_close(file->handle);
        file->handle = -1; /* the next line opens the file again, to append */
        file->retry = 1;
        return;
    }
    file->bytes += needed;
}

void log_file_flush(void *context)
{
    const log_file_t *file = context;
    if (file->handle >= 0) {
        plat_file_flush(file->handle);
    }
}

void log_file_close(log_file_t *file)
{
    if (file->handle >= 0) {
        plat_file_close(file->handle);
        file->handle = -1;
    }
}
