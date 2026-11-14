#ifndef RT_SNAPSHOT_H
#define RT_SNAPSHOT_H

#include <stdint.h>

/* A view of the kernel state that only the source of the kernel can give: the list that holds each
   task, its priorities and its stack. The kernel side is config_i/freertos_tasks_c_additions.h. */

typedef struct {
    const char *name;
    const char *list;       /* "ready", "delayed", "overflow", "pending", "suspended" */
    uint32_t priority;      /* the priority that the scheduler uses now */
    uint32_t base_priority; /* the priority that the task asked for */
    const uint32_t *base;   /* lowest address of the stack */
    const uint32_t *top;    /* the saved stack pointer, stale for the running task */
    const uint32_t *end;    /* highest address of the stack */
    int on_event_list;      /* the task also waits on the list of a queue or a semaphore */
    int running;
} rt_task_info_t;

typedef void (*rt_task_visit_t)(const rt_task_info_t *info);

/* Calls visit once for each task. Call it from a task with the scheduler running. */
void rt_snapshot(rt_task_visit_t visit);

/* The saved stack pointer and the stack limits of a task that has not run yet. */
void rt_task_stack(void *handle, const uint32_t **top, const uint32_t **base);

/* The sizes of the control block of a task, of a list item and of a list, in bytes. */
uint32_t rt_tcb_size(void);
uint32_t rt_list_item_size(void);
uint32_t rt_list_size(void);

#endif
