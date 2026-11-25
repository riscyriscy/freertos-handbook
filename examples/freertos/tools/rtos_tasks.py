"""A gdb command, rtos-tasks, that lists the tasks of FreeRTOS V11.3.3 on a single core.

usage, inside gdb:  source examples/freertos/tools/rtos_tasks.py   then   rtos-tasks

The command reads the lists of the kernel (pxReadyTasksLists, the two delayed lists, the pending
ready list and the suspended list) and the control block of each task. It needs a build with -g, so
that gdb knows the type TCB_t, and it works on a stopped target, such as the gdb stub of QEMU.
"""

import gdb

FILL = 0xA5A5A5A5  # tskSTACK_FILL_BYTE in every byte of a word
LIMIT = 64  # a list longer than this is taken as damaged


def kernel_lists():
    ready = gdb.parse_and_eval("pxReadyTasksLists")
    first, last = ready.type.range()
    for priority in range(first, last + 1):
        yield "ready", ready[priority]
    yield "delayed", gdb.parse_and_eval("*pxDelayedTaskList")
    yield "overflow", gdb.parse_and_eval("*pxOverflowDelayedTaskList")
    yield "pending", gdb.parse_and_eval("xPendingReadyList")
    yield "suspended", gdb.parse_and_eval("xSuspendedTaskList")


def tasks_of(task_list):
    end = task_list["xListEnd"].address
    item = task_list["xListEnd"]["pxNext"]
    tcb_pointer = gdb.lookup_type("TCB_t").pointer()
    for _ in range(LIMIT):
        if item == end:
            return
        yield item["pvOwner"].cast(tcb_pointer)
        item = item["pxNext"]
    gdb.write("a list has more than %d items and is probably damaged\n" % LIMIT)


def unused_words(tcb):
    """Words at the low end of the stack that still hold the fill pattern."""
    address = int(tcb["pxStack"])
    memory = gdb.selected_inferior()
    count = 0
    while int.from_bytes(memory.read_memory(address + 4 * count, 4), "little") == FILL:
        count += 1
    return count


class RtosTasks(gdb.Command):
    """List the tasks of FreeRTOS: name, list, priorities, unused stack and event list."""

    def __init__(self):
        super().__init__("rtos-tasks", gdb.COMMAND_USER)

    def invoke(self, argument, from_tty):
        running = int(gdb.parse_and_eval("pxCurrentTCB"))
        gdb.write("task       list      prio base free event running\n")
        for name, task_list in kernel_lists():
            for tcb in tasks_of(task_list):
                # pxContainer in the source is a macro for pvContainer
                waiting = int(tcb["xEventListItem"]["pvContainer"]) != 0
                gdb.write(
                    "%-10s %-9s %-4d %-4d %-4d %-5s %s\n"
                    % (
                        tcb["pcTaskName"].string(),
                        name,
                        int(tcb["uxPriority"]),
                        int(tcb["uxBasePriority"]),
                        unused_words(tcb),
                        "yes" if waiting else "no",
                        "yes" if int(tcb) == running else "no",
                    )
                )


RtosTasks()
