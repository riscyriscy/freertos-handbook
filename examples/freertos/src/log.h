#ifndef LOG_H
#define LOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

/* A log task. Every task calls log_write(), which formats the line in the context of the caller
   and posts the finished line to a queue. One low priority task takes the lines from the queue and
   writes them to the sinks: the console, a file, or anything with a write function. The task that
   logs never waits for a slow device, and never holds interrupts off while a line goes out at the
   speed of a UART.

   Do not call log_write() from an interrupt handler. Defer the work to a task, as Chapter 7 shows,
   and log from the task. */

/* The levels run from the most urgent to the least. A line is logged when its level is this or
   more urgent than the level that log_set_level() chose. */
typedef enum {
    LOG_LEVEL_NONE, /* nothing is logged */
    LOG_LEVEL_ERROR,
    LOG_LEVEL_WARN,
    LOG_LEVEL_INFO,
    LOG_LEVEL_DEBUG,
} log_level_t;

/* The size of one line with its terminating nul. A longer line is cut and ends with "...". The
   queue holds this many bytes, plus two, for every line that it has room for. */
#define LOG_LINE_MAX 96u

/* How often the log task wakes up with no line to write, in milliseconds. Each wake counts as a
   heartbeat that a supervisor can read. */
#define LOG_HEARTBEAT_MS 500u

/* A destination. The write function gets one line without its end of line characters, and the sink
   adds the ending that its device needs. The flush function runs when the queue is empty, so a
   device with a buffer writes it out when no more lines wait. It may be NULL. A sink takes the
   lines of its level or a more urgent level. */
typedef struct {
    void (*write)(void *context, log_level_t level, const char *line, size_t length);
    void (*flush)(void *context);
    void *context;
    log_level_t level;
} log_sink_t;

typedef struct {
    const log_sink_t *sinks; /* an array that stays valid for as long as the program runs */
    size_t sink_count;
    log_level_t level;    /* the level at start-up */
    size_t queue_depth;   /* lines that wait for the log task */
    UBaseType_t priority; /* of the log task: below every task that logs */
    uint16_t stack_words; /* of the log task */
} log_config_t;

typedef struct {
    uint32_t written;    /* lines that the log task wrote to the sinks */
    uint32_t filtered;   /* calls that the level stopped */
    uint32_t dropped;    /* lines that found the queue full */
    uint32_t clipped;    /* lines that were cut to fit */
    uint32_t high_water; /* the most lines that waited in the queue at once */
    uint32_t stack_free; /* words of the stack of the log task that were never used */
} log_stats_t;

/* Creates the queue and the log task. Call once, before the scheduler starts or after. Lines that
   are logged before the scheduler starts go to the sinks at once, from the caller. Returns false
   if the heap has no room or the configuration is wrong. */
bool log_init(const log_config_t *config);

void log_set_level(log_level_t level);
log_level_t log_get_level(void);

/* Logs a line in printf style: "<ms> <LEVEL> <task> text". Returns the characters of the line, or
   0 if the level or a full queue stopped it. A carriage return or a line feed in the text becomes
   a space, so that one call is one line. */
int log_write(log_level_t level, const char *format, ...) __attribute__((format(printf, 2, 3)));

/* The same with the text as it is: no time, level or task, and no change of the text. It passes
   at every level but none, and the sinks take it as a line of level information. */
int log_raw(const char *format, ...) __attribute__((format(printf, 1, 2)));

/* Waits until every line that was posted is written and the sinks are flushed, or the time out
   ends. For the end of a test, and before a planned reset. Returns false on a time out. */
bool log_flush(TickType_t timeout);

/* For a failure handler or a hook, where the log task cannot run. Writes the lines that wait in the
   queue to the sinks from the caller, and flushes the sinks. */
void log_panic_flush(void);

void log_get_stats(log_stats_t *stats);

/* Increases about every LOG_HEARTBEAT_MS while the log task runs. */
uint32_t log_heartbeat(void);

/* The escape sequence that sets the colour of a line of this level on a terminal, and the one that
   ends it. The first is empty for the levels that keep the colour of the terminal. */
const char *log_colour(log_level_t level);
#define LOG_COLOUR_RESET "\x1b[0m"

/* The console sink. The context is a log_console_t. */
typedef struct {
    bool colour;
} log_console_t;
void log_console_write(void *context, log_level_t level, const char *line, size_t length);

#define LOG_ERROR(...) log_write(LOG_LEVEL_ERROR, __VA_ARGS__)
#define LOG_WARN(...)  log_write(LOG_LEVEL_WARN, __VA_ARGS__)
#define LOG_INFO(...)  log_write(LOG_LEVEL_INFO, __VA_ARGS__)
/* The debug calls are compiled out of a release build, and their arguments are not evaluated.
   Define LOG_DEBUG_ENABLED as 1 or 0 to choose another way. */
#ifndef LOG_DEBUG_ENABLED
#ifdef NDEBUG
#define LOG_DEBUG_ENABLED 0
#else
#define LOG_DEBUG_ENABLED 1
#endif
#endif
#if LOG_DEBUG_ENABLED
#define LOG_DEBUG(...) log_write(LOG_LEVEL_DEBUG, __VA_ARGS__)
#else
#define LOG_DEBUG(...) ((void)0)
#endif

#endif
