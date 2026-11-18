#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* One set of four periodic activities, run under five ways of giving them priorities. The alarm
   has a deadline of 1 millisecond. The other three have a deadline equal to their period. Each
   layout runs for 995 ms, just short of ten periods of the slowest activity, and every job of every
   activity is released together at the start of the layout, the worst case of Chapter 17. The
   program measures, for each activity, the longest delay from release to the first instruction
   (start), the longest response, both in microseconds, and the number of jobs that missed the
   deadline. */

typedef struct {
    const char *name;
    uint32_t period_ms;
    uint32_t work_us;
    uint32_t deadline_us;
    uint32_t jobs;
    uint32_t worst_start_us;
    uint32_t worst_response_us;
    uint32_t misses;
} activity_t;

static activity_t activities[] = {
    {"alarm", 10, 200, 1000, 0, 0, 0, 0},
    {"sample", 10, 1500, 10000, 0, 0, 0, 0},
    {"filter", 20, 3000, 20000, 0, 0, 0, 0},
    {"stats", 100, 10000, 100000, 0, 0, 0, 0},
};
#define ACTIVITIES (sizeof activities / sizeof activities[0])

typedef struct {
    const char *name;
    UBaseType_t priority[ACTIVITIES];
} layout_t;

static const layout_t layouts[] = {
    {"one level for each activity", {4, 3, 2, 1}},
    {"three levels: the periodic activities share one", {3, 2, 2, 1}},
    {"two levels: the background activity joins them", {2, 1, 1, 1}},
    {"one level for all", {1, 1, 1, 1}},
    {"reverse order: the longest activity first", {1, 2, 3, 4}},
};
#define LAYOUTS (sizeof layouts / sizeof layouts[0])

static volatile TickType_t phase_start;
static volatile uint32_t phase_done;

static void activity_task(void *arg)
{
    activity_t *a = arg;
    TickType_t period = pdMS_TO_TICKS(a->period_ms);
    TickType_t wake = phase_start - period;
    uint32_t release_us = (uint32_t)phase_start * 1000u;
    for (;;) {
        vTaskDelayUntil(&wake, period);
        if (phase_done != 0u) {
            vTaskDelete(NULL);
        }
        uint32_t start = rt_now_us() - release_us;
        if (start > a->worst_start_us) {
            a->worst_start_us = start;
        }
        rt_busy_us(a->work_us);
        uint32_t response = rt_now_us() - release_us;
        if (response > a->worst_response_us) {
            a->worst_response_us = response;
        }
        if (response > a->deadline_us) {
            a->misses++;
        }
        a->jobs++;
        release_us += a->period_ms * 1000u;
    }
}

static char *put_u32(char *out, uint32_t v)
{
    char tmp[11];
    unsigned n = 0;
    do {
        tmp[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v != 0u);
    while (n != 0u) {
        *out++ = tmp[--n];
    }
    return out;
}

static char *put_str(char *out, const char *s)
{
    while (*s != '\0') {
        *out++ = *s++;
    }
    return out;
}

static void say_activity(const activity_t *a, UBaseType_t priority)
{
    char line[64];
    char *p = line;
    p = put_str(p, "priority ");
    p = put_u32(p, (uint32_t)priority);
    p = put_str(p, ", jobs ");
    p = put_u32(p, a->jobs);
    p = put_str(p, ", start ");
    p = put_u32(p, a->worst_start_us);
    p = put_str(p, ", response ");
    p = put_u32(p, a->worst_response_us);
    p = put_str(p, ", missed ");
    p = put_u32(p, a->misses);
    *p = '\0';
    rt_say_str(a->name, line);
}

static void controller(void *arg)
{
    (void)arg;
    for (unsigned l = 0; l < LAYOUTS; l++) {
        for (unsigned i = 0; i < ACTIVITIES; i++) {
            activities[i].jobs = 0;
            activities[i].worst_start_us = 0;
            activities[i].worst_response_us = 0;
            activities[i].misses = 0;
        }
        phase_done = 0;
        phase_start = xTaskGetTickCount() + 5;
        for (unsigned i = 0; i < ACTIVITIES; i++) {
            (void)xTaskCreate(activity_task, activities[i].name, 128, &activities[i],
                              layouts[l].priority[i], NULL);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
        phase_done = 1;
        vTaskDelay(pdMS_TO_TICKS(110));
        rt_say_str("layout", layouts[l].name);
        for (unsigned i = 0; i < ACTIVITIES; i++) {
            say_activity(&activities[i], layouts[l].priority[i]);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(controller, "controller", configMINIMAL_STACK_SIZE * 2, NULL, 4, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
