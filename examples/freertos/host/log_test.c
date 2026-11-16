#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "FreeRTOS.h"
#include "task.h"

#include "log.h"
#include "log_file.h"
#include "test.h"

/* Tests of the log task on the host. The test task has priority 2 and the log task priority 1, so
   the log task runs only when the test task waits, and a test can fill the queue by writing lines
   without a pause. Two sinks keep the lines in memory: one takes every level and one takes only
   errors. */

unsigned test_failures;
unsigned test_checks;

void host_assert_failed(const char *file, int line)
{
    printf("configASSERT failed at %s:%d\n", file, line);
    abort();
}

void test_finish(void)
{
    printf("%u checks, %u failures\n", test_checks, test_failures);
    exit(test_failures == 0u ? 0 : 1);
}

enum { MAX_LINES = 40, QUEUE_DEPTH = 8, FLUSH_MS = 500 };

typedef struct {
    char lines[MAX_LINES][LOG_LINE_MAX];
    unsigned count;
    unsigned flushes;
} memory_sink_t;

static memory_sink_t everything;
static memory_sink_t errors_only;

static void memory_write(void *context, log_level_t level, const char *line, size_t length)
{
    (void)level;
    memory_sink_t *m = context;
    if (m->count < MAX_LINES) {
        memcpy(m->lines[m->count], line, length + 1u);
        m->count++;
    }
}

static void memory_flush(void *context)
{
    ((memory_sink_t *)context)->flushes++;
}

static const log_sink_t sinks[] = {
    {.write = memory_write,
     .flush = memory_flush,
     .context = &everything,
     .level = LOG_LEVEL_DEBUG},
    {.write = memory_write, .context = &errors_only, .level = LOG_LEVEL_ERROR},
};

static void reset(void)
{
    everything.count = 0;
    errors_only.count = 0;
}

static void test_before_the_scheduler(void)
{
    /* main() logged one line before the scheduler started: it went to the sinks at once. */
    CHECK(everything.count == 1u);
    CHECK(strstr(everything.lines[0], " INFO  <init    > before the scheduler") != NULL);
    reset();
}

static void test_format(void)
{
    CHECK(LOG_INFO("value %d", 42) > 0);
    CHECK(log_flush(pdMS_TO_TICKS(FLUSH_MS)));
    CHECK(everything.count == 1u);
    CHECK(strstr(everything.lines[0], " INFO  <main    > value 42") != NULL);
    CHECK(strlen(everything.lines[0]) == 28u + strlen("value 42"));
    CHECK(errors_only.count == 0u);
    CHECK(everything.flushes >= 1u); /* the queue was empty at the end: the sink was flushed */
    reset();
}

static void test_levels(void)
{
    log_stats_t before, after;
    log_get_stats(&before);
    log_set_level(LOG_LEVEL_WARN);
    CHECK(LOG_INFO("not logged") == 0);
    CHECK(LOG_DEBUG("not logged") == 0);
    CHECK(LOG_WARN("logged") > 0);
    CHECK(LOG_ERROR("logged") > 0);
    log_set_level(LOG_LEVEL_NONE);
    CHECK(LOG_ERROR("not logged") == 0);
    CHECK(log_raw("not logged") == 0);
    log_set_level(LOG_LEVEL_DEBUG);
    CHECK(LOG_DEBUG("logged") > 0);
    CHECK(log_get_level() == LOG_LEVEL_DEBUG);
    CHECK(log_flush(pdMS_TO_TICKS(FLUSH_MS)));
    log_get_stats(&after);
    CHECK(after.filtered - before.filtered == 4u);
    CHECK(everything.count == 3u);
    CHECK(errors_only.count == 1u); /* the second sink took only the error */
    log_set_level(LOG_LEVEL_INFO);
    reset();
}

static void test_text(void)
{
    log_stats_t before, after;
    log_get_stats(&before);

    LOG_INFO("a\r\nb");
    char text[200];
    memset(text, 'x', sizeof text - 1u);
    text[sizeof text - 1u] = '\0';
    LOG_INFO("%s", text);
    log_raw("raw %d\nsecond", 7);
    CHECK(log_flush(pdMS_TO_TICKS(FLUSH_MS)));

    CHECK(everything.count == 3u);
    CHECK(strstr(everything.lines[0], "> a  b") != NULL);    /* CR and LF became spaces */
    CHECK(strlen(everything.lines[1]) == LOG_LINE_MAX - 1u); /* cut to fit */
    CHECK(strcmp(everything.lines[1] + LOG_LINE_MAX - 4u, "...") == 0);
    CHECK(strcmp(everything.lines[2], "raw 7\nsecond") == 0); /* raw: no prefix, no change */
    log_get_stats(&after);
    CHECK(after.clipped - before.clipped == 1u);
    CHECK(errors_only.count == 0u);
    reset();
}

static void test_order(void)
{
    for (int i = 1; i <= 5; i++) {
        LOG_INFO("n %d", i);
    }
    CHECK(log_flush(pdMS_TO_TICKS(FLUSH_MS)));
    CHECK(everything.count == 5u);
    for (unsigned i = 0; i < everything.count && i < 5u; i++) {
        char expected[8];
        snprintf(expected, sizeof expected, "> n %u", i + 1u);
        CHECK(strstr(everything.lines[i], expected) != NULL);
    }
    reset();
}

static void test_full_queue(void)
{
    log_stats_t before, after;
    log_get_stats(&before);
    int accepted = 0;
    for (int i = 0; i < QUEUE_DEPTH + 10; i++) {
        if (LOG_INFO("burst %d", i) > 0) {
            accepted++;
        }
    }
    CHECK(accepted == QUEUE_DEPTH); /* the log task could not run in between */
    CHECK(log_flush(pdMS_TO_TICKS(FLUSH_MS)));
    log_get_stats(&after);
    CHECK(after.dropped - before.dropped == 10u);
    CHECK(after.high_water == QUEUE_DEPTH);
    CHECK(everything.count == QUEUE_DEPTH + 1u); /* the lines that fit, and one notice */
    CHECK(strstr(everything.lines[QUEUE_DEPTH], "<log     > 10 lines lost") != NULL);
    reset();
}

static void test_panic_flush(void)
{
    LOG_INFO("one");
    LOG_ERROR("two");
    LOG_INFO("three");
    CHECK(everything.count == 0u); /* the log task has not run */
    log_panic_flush();
    CHECK(everything.count == 3u);
    CHECK(errors_only.count == 1u);
    CHECK(log_flush(pdMS_TO_TICKS(FLUSH_MS))); /* nothing is left to wait for */
    reset();
}

static void test_heartbeat(void)
{
    uint32_t before = log_heartbeat();
    vTaskDelay(pdMS_TO_TICKS(LOG_HEARTBEAT_MS + 100u));
    CHECK(log_heartbeat() > before);
}

static void test_colour(void)
{
    CHECK(strcmp(log_colour(LOG_LEVEL_ERROR), "\x1b[91;1m") == 0);
    CHECK(strcmp(log_colour(LOG_LEVEL_WARN), "\x1b[95;1m") == 0);
    CHECK(strcmp(log_colour(LOG_LEVEL_INFO), "") == 0);
    CHECK(strcmp(LOG_COLOUR_RESET, "\x1b[0m") == 0);
}

/* The file sink is called directly: 20 bytes for each line and 100 bytes for each file, so five
   lines fill a file exactly and the sixth opens the next one. */
static long file_size(const char *name)
{
    struct stat info;
    return stat(name, &info) == 0 ? (long)info.st_size : -1;
}

static void read_file(const char *name, char *text, size_t size)
{
    FILE *f = fopen(name, "r");
    size_t n = f != NULL ? fread(text, 1, size - 1u, f) : 0u;
    text[n] = '\0';
    if (f != NULL) {
        fclose(f);
    }
}

static void test_file_rotation(void)
{
    char dir[] = "/tmp/logtestXXXXXX";
    CHECK(mkdtemp(dir) != NULL);
    char prefix[64];
    snprintf(prefix, sizeof prefix, "%s/log_", dir);

    log_file_t file;
    log_file_init(&file, prefix, ".txt", 100, 3);
    for (int i = 1; i <= 17; i++) {
        char line[24];
        int n = snprintf(line, sizeof line, "line %02d 01234567890", i);
        log_file_write(&file, LOG_LEVEL_INFO, line, (size_t)n);
    }
    log_file_flush(&file);
    log_file_close(&file);

    CHECK(file.rotations == 3u);
    CHECK(file.errors == 0u);
    CHECK(file.index == 0u); /* the ring wrapped to the first file */

    char name[96];
    char text[256];
    snprintf(name, sizeof name, "%s0.txt", prefix);
    CHECK(file_size(name) ==
          40); /* lines 16 and 17: the first file was emptied when it came round */
    read_file(name, text, sizeof text);
    CHECK(strncmp(text, "line 16 01234567890\nline 17", 27) == 0);
    snprintf(name, sizeof name, "%s1.txt", prefix);
    CHECK(file_size(name) == 100);
    read_file(name, text, sizeof text);
    CHECK(strncmp(text, "line 06", 7) == 0);
    snprintf(name, sizeof name, "%s2.txt", prefix);
    CHECK(file_size(name) == 100);
    read_file(name, text, sizeof text);
    CHECK(strncmp(text, "line 11", 7) == 0);

    for (int i = 0; i < 3; i++) {
        snprintf(name, sizeof name, "%s%d.txt", prefix, i);
        unlink(name);
    }
    rmdir(dir);
}

static void test_file_that_cannot_open(void)
{
    log_file_t file;
    log_file_init(&file, "/nonexistent/log_", ".txt", 100, 3);
    log_file_write(&file, LOG_LEVEL_INFO, "lost", 4);
    log_file_write(&file, LOG_LEVEL_INFO, "lost again", 10);
    CHECK(file.errors == 2u);
    CHECK(file.handle < 0);
}

static void main_task(void *arg)
{
    (void)arg;
    RUN(test_before_the_scheduler);
    RUN(test_format);
    RUN(test_levels);
    RUN(test_text);
    RUN(test_order);
    RUN(test_full_queue);
    RUN(test_panic_flush);
    RUN(test_heartbeat);
    RUN(test_colour);
    RUN(test_file_rotation);
    RUN(test_file_that_cannot_open);
    test_finish();
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    const log_config_t config = {
        .sinks = sinks,
        .sink_count = sizeof sinks / sizeof sinks[0],
        .level = LOG_LEVEL_INFO,
        .queue_depth = QUEUE_DEPTH,
        .priority = 1,
        .stack_words = configMINIMAL_STACK_SIZE,
    };
    if (!log_init(&config)) {
        return 2;
    }
    LOG_INFO("before the scheduler");
    (void)xTaskCreate(main_task, "main", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    vTaskStartScheduler();
    return 2;
}
