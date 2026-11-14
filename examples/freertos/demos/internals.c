#include <stddef.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "platform.h"
#include "rt.h"
#include "rt_snapshot.h"

/* Looks inside the kernel: the stack frame that a new task starts with, and the list that holds
   each task when every task is in a different state. The inspector has the highest priority and
   looks twice: at once, before any other task has run, and after 5 ms. */

static TaskHandle_t fresh;
static QueueHandle_t never;

static void spin(void *arg)
{
    (void)arg;
    for (;;) {
    }
}

static void blocker(void *arg)
{
    (void)arg;
    uint32_t item;
    (void)xQueueReceive(never, &item, portMAX_DELAY);
}

static void sleeper(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

static void parked(void *arg)
{
    (void)arg;
    vTaskSuspend(NULL);
}

static void hex(char *out, uint32_t value)
{
    static const char digits[] = "0123456789abcdef";
    out[0] = '0';
    out[1] = 'x';
    for (unsigned i = 0; i < 8; i++) {
        out[2 + i] = digits[(value >> (28 - 4 * i)) & 0xFu];
    }
    out[10] = '\0';
}

static void show_word(const char *label, const uint32_t *address)
{
    char text[16];
    hex(text, *address);
    rt_say_str(label, text);
}

static void show_frame(void)
{
    static const char *const labels[16] = {"r4", "r5", "r6", "r7", "r8",  "r9", "r10", "r11",
                                           "r0", "r1", "r2", "r3", "r12", "lr", "pc",  "xpsr"};
    const uint32_t *top;
    const uint32_t *base;
    rt_task_stack(fresh, &top, &base);
    rt_say_u32("words between the base of the stack and the saved pointer", (uint32_t)(top - base));
    for (unsigned i = 0; i < 16; i++) {
        show_word(labels[i], top + i);
    }
}

static uint32_t order(const rt_task_info_t *info)
{
    return info->priority;
}

static rt_task_info_t seen[8];
static unsigned seen_count;

static void collect(const rt_task_info_t *info)
{
    if (seen_count < 8u) {
        seen[seen_count++] = *info;
    }
}

static unsigned put_text(char *line, unsigned n, const char *text)
{
    while (*text != '\0' && n < 90u) {
        line[n++] = *text++;
    }
    return n;
}

static unsigned put_number(char *line, unsigned n, uint32_t value)
{
    char digits[11];
    unsigned d = 0;
    do {
        digits[d++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    while (d > 0u) {
        line[n++] = digits[--d];
    }
    return n;
}

static unsigned pad_to(char *line, unsigned n, unsigned column)
{
    while (n < column) {
        line[n++] = ' ';
    }
    return n;
}

static void print_row(const rt_task_info_t *t)
{
    char line[96];
    unsigned n = pad_to(line, put_text(line, 0, t->name), 11);
    n = pad_to(line, put_text(line, n, t->list), 21);
    n = pad_to(line, put_number(line, n, t->priority), 26);
    n = pad_to(line, put_number(line, n, t->base_priority), 31);
    n = pad_to(line, put_number(line, n, (uint32_t)(t->end - t->top + 1)), 37);
    n = put_text(line, n, t->on_event_list != 0 ? "yes" : "no");
    line[n] = '\0';
    rt_say(line);
}

static void inspector(void *arg)
{
    (void)arg;
    rt_say_u32("bytes in the control block of a task", rt_tcb_size());
    rt_say_u32("bytes in a list item", rt_list_item_size());
    rt_say_u32("bytes in a list", rt_list_size());
    show_frame();
    vTaskDelay(pdMS_TO_TICKS(5));
    rt_snapshot(collect);
    for (unsigned i = 1; i < seen_count; i++) {
        for (unsigned j = i; j > 0 && order(&seen[j]) > order(&seen[j - 1]); j--) {
            rt_task_info_t t = seen[j];
            seen[j] = seen[j - 1];
            seen[j - 1] = t;
        }
    }
    rt_say_u32("tasks found", seen_count);
    rt_say("task       list      prio base words event list");
    for (unsigned i = 0; i < seen_count; i++) {
        print_row(&seen[i]);
    }
    rt_finish(0);
}

int main(void)
{
    never = xQueueCreate(1, sizeof(uint32_t));
    (void)xTaskCreate(inspector, "inspector", configMINIMAL_STACK_SIZE, NULL, 4, NULL);
    (void)xTaskCreate(blocker, "blocker", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    (void)xTaskCreate(spin, "spinner", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    (void)xTaskCreate(sleeper, "sleeper", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    (void)xTaskCreate(parked, "parked", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    (void)xTaskCreate(spin, "fresh", configMINIMAL_STACK_SIZE, (void *)0x1234ABCDu, 1, &fresh);
    vTaskStartScheduler();
    for (;;) {
    }
}
