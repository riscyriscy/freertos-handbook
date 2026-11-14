/* Compiled into tasks.c: reads the lists and the control blocks of the kernel. */
#include "rt_snapshot.h"

static void rt_visit_list(const List_t *list, const char *name, rt_task_visit_t visit)
{
    const ListItem_t *end = (const ListItem_t *)&list->xListEnd;
    for (const ListItem_t *item = list->xListEnd.pxNext; item != end; item = item->pxNext) {
        const TCB_t *tcb = item->pvOwner;
        rt_task_info_t info = {
            .name = tcb->pcTaskName,
            .list = name,
            .priority = tcb->uxPriority,
            .base_priority = tcb->uxBasePriority,
            .base = (const uint32_t *)tcb->pxStack,
            .top = (const uint32_t *)tcb->pxTopOfStack,
            .end = (const uint32_t *)tcb->pxEndOfStack,
            .on_event_list = listLIST_ITEM_CONTAINER(&tcb->xEventListItem) != NULL,
            .running = tcb == pxCurrentTCB,
        };
        visit(&info);
    }
}

void rt_snapshot(rt_task_visit_t visit)
{
    taskENTER_CRITICAL();
    for (UBaseType_t p = 0; p < configMAX_PRIORITIES; p++) {
        rt_visit_list(&pxReadyTasksLists[p], "ready", visit);
    }
    rt_visit_list(pxDelayedTaskList, "delayed", visit);
    rt_visit_list(pxOverflowDelayedTaskList, "overflow", visit);
    rt_visit_list(&xPendingReadyList, "pending", visit);
    rt_visit_list(&xSuspendedTaskList, "suspended", visit);
    taskEXIT_CRITICAL();
}

void rt_task_stack(void *handle, const uint32_t **top, const uint32_t **base)
{
    const TCB_t *tcb = handle;
    *top = (const uint32_t *)tcb->pxTopOfStack;
    *base = (const uint32_t *)tcb->pxStack;
}

uint32_t rt_tcb_size(void)
{
    return sizeof(TCB_t);
}

uint32_t rt_list_item_size(void)
{
    return sizeof(ListItem_t);
}

uint32_t rt_list_size(void)
{
    return sizeof(List_t);
}
