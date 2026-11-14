#include "FreeRTOS.h"
#include "event_groups.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "rt.h"

/* Three patterns that keep a program of many tasks understandable: a gatekeeper task that owns a
   device, a task that runs a table of states and events, and a supervisor that checks that every
   task is alive. */

/* -- gatekeeper ---------------------------------------------------------------------------- */

/* A device that cannot be used by two tasks at once. A write takes 1500 microseconds, longer than
   a tick, so another task of the same priority runs in the middle of it. */
static volatile uint32_t busy;
static volatile uint32_t overlaps;
static volatile uint32_t written;

static void device_write(void)
{
    if (busy != 0u) {
        overlaps++;
    }
    busy = 1;
    rt_busy_us(1500);
    written++;
    busy = 0;
}

#define LINES 5u
#define USERS 3u

static SemaphoreHandle_t finished;
static QueueHandle_t to_device;

static void direct_user(void *arg)
{
    (void)arg;
    for (unsigned i = 0; i < LINES; i++) {
        device_write();
    }
    (void)xSemaphoreGive(finished);
    vTaskDelete(NULL);
}

static void queue_user(void *arg)
{
    (void)arg;
    for (unsigned i = 0; i < LINES; i++) {
        uint32_t line = i;
        (void)xQueueSend(to_device, &line, portMAX_DELAY);
    }
    (void)xSemaphoreGive(finished);
    vTaskDelete(NULL);
}

static void gatekeeper(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t line;
        (void)xQueueReceive(to_device, &line, portMAX_DELAY);
        device_write();
    }
}

static void part_gatekeeper(void)
{
    for (unsigned i = 0; i < USERS; i++) {
        (void)xTaskCreate(direct_user, "user", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    }
    for (unsigned i = 0; i < USERS; i++) {
        (void)xSemaphoreTake(finished, portMAX_DELAY);
    }
    rt_say_u32("direct: lines written", written);
    rt_say_u32("direct: writes that began while another was running", overlaps);

    written = 0;
    overlaps = 0;
    to_device = xQueueCreate(4, sizeof(uint32_t));
    TaskHandle_t gate;
    (void)xTaskCreate(gatekeeper, "gate", configMINIMAL_STACK_SIZE, NULL, 2, &gate);
    for (unsigned i = 0; i < USERS; i++) {
        (void)xTaskCreate(queue_user, "user", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    }
    for (unsigned i = 0; i < USERS; i++) {
        (void)xSemaphoreTake(finished, portMAX_DELAY);
    }
    while (uxQueueMessagesWaiting(to_device) != 0u) {
        vTaskDelay(1);
    }
    vTaskDelay(pdMS_TO_TICKS(5));
    rt_say_u32("gatekeeper: lines written", written);
    rt_say_u32("gatekeeper: writes that began while another was running", overlaps);
    vTaskDelete(gate);
    vQueueDelete(to_device);
}

/* -- a table of states and events ----------------------------------------------------------- */

typedef enum { ST_IDLE, ST_CONNECTING, ST_UP, ST_FAULT, ST_COUNT } state_t;
typedef enum { EV_START, EV_CONNECTED, EV_LOST, EV_RESET, EV_COUNT } event_t;

/* next[state][event]. A state that is also the entry's own state means that the event is ignored.
 */
static const state_t next[ST_COUNT][EV_COUNT] = {
    /*                START           CONNECTED  LOST      RESET     */
    /* IDLE       */ {ST_CONNECTING, ST_IDLE, ST_IDLE, ST_IDLE},
    /* CONNECTING */ {ST_CONNECTING, ST_UP, ST_FAULT, ST_IDLE},
    /* UP         */ {ST_UP, ST_UP, ST_FAULT, ST_IDLE},
    /* FAULT      */ {ST_FAULT, ST_FAULT, ST_FAULT, ST_IDLE},
};

static const char *const state_name[ST_COUNT] = {"IDLE", "CONNECTING", "UP", "FAULT"};
static const char *const event_name[EV_COUNT] = {"START", "CONNECTED", "LOST", "RESET"};

static QueueHandle_t events;

static void link_task(void *arg)
{
    (void)arg;
    state_t state = ST_IDLE;
    uint32_t changes = 0;
    uint32_t ignored = 0;
    for (;;) {
        uint8_t ev;
        if (xQueueReceive(events, &ev, pdMS_TO_TICKS(100)) != pdTRUE) {
            break;
        }
        state_t to = next[state][ev];
        if (to == state) {
            ignored++;
            rt_say_str(state_name[state], event_name[ev]);
        } else {
            changes++;
            rt_say_str(state_name[state], event_name[ev]);
            rt_say_str("  now", state_name[to]);
            state = to;
        }
    }
    rt_say_u32("link: state changes", changes);
    rt_say_u32("link: events that changed nothing", ignored);
    (void)xSemaphoreGive(finished);
    vTaskDelete(NULL);
}

static void part_states(void)
{
    events = xQueueCreate(8, sizeof(uint8_t));
    (void)xTaskCreate(link_task, "link", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    static const uint8_t script[] = {EV_CONNECTED, EV_START, EV_START, EV_CONNECTED, EV_LOST,
                                     EV_START,     EV_RESET, EV_START, EV_CONNECTED};
    for (unsigned i = 0; i < sizeof script; i++) {
        (void)xQueueSend(events, &script[i], 0);
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    (void)xSemaphoreTake(finished, portMAX_DELAY);
}

/* -- a supervisor ---------------------------------------------------------------------------- */

#define WORKER_BITS 3u
#define STALL_AFTER 3u

static EventGroupHandle_t alive;
static uint32_t kicks;

static void checked_worker(void *arg)
{
    uint32_t bit = (uint32_t)(uintptr_t)arg;
    for (uint32_t period = 1;; period++) {
        vTaskDelay(pdMS_TO_TICKS(40));
        if (bit == 4u && period > STALL_AFTER) {
            vTaskDelay(portMAX_DELAY); /* this task stops reporting */
        }
        (void)xEventGroupSetBits(alive, bit);
    }
}

static void supervisor(void *arg)
{
    (void)arg;
    const EventBits_t all = (1u << WORKER_BITS) - 1u;
    uint32_t missed = 0;
    for (unsigned window = 1; window <= 5u; window++) {
        vTaskDelay(pdMS_TO_TICKS(100));
        /* The call returns the bits as they were before it cleared them. */
        EventBits_t seen = xEventGroupClearBits(alive, all);
        if (seen == all) {
            kicks++;
            rt_say_u32("window ended with all tasks alive, mask", seen);
        } else {
            missed++;
            rt_say_u32("window ended, tasks that did not report, mask", all & ~seen);
        }
    }
    rt_say_u32("supervisor: windows in which the watchdog was kicked", kicks);
    rt_say_u32("supervisor: windows in which it was not", missed);
    (void)xSemaphoreGive(finished);
    vTaskDelete(NULL);
}

static void part_supervisor(void)
{
    alive = xEventGroupCreate();
    for (uint32_t i = 0; i < WORKER_BITS; i++) {
        (void)xTaskCreate(checked_worker, "worker", configMINIMAL_STACK_SIZE,
                          (void *)(uintptr_t)(1u << i), 2, NULL);
    }
    (void)xTaskCreate(supervisor, "super", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    (void)xSemaphoreTake(finished, portMAX_DELAY);
}

static void driver(void *arg)
{
    (void)arg;
    finished = xSemaphoreCreateCounting(USERS, 0);
    part_gatekeeper();
    part_states();
    part_supervisor();
    rt_finish(0);
}

int main(void)
{
    (void)xTaskCreate(driver, "driver", 2u * configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
