# examples/freertos/skeleton

A starting point for an application with three tasks. Chapter 24 of "The Embedded FreeRTOS Handbook" explains
every file. Copy the directory, rename the tasks and keep the structure.

| File | Contents |
|---|---|
| `app_config.h` | The one place for the names, priorities, stack sizes, periods, message queue depths and exit codes of the application, with compile time checks of the relations between them |
| `FreeRTOSConfig.h` | The settings that this application adds to the base file: the idle hook, the handles of the idle task and the timer task, and `configASSERT` routed to the application |
| `app.h` | The functions that the files of the application share |
| `main.c` | The order of start-up: fault handlers, ITMM, tasks, scheduler |
| `app_tasks.c` | The sensor, process and report tasks and the table that creates them |
| `app_hooks.c` | The handlers of the kernel: failed allocation, stack overflow, failed assertion and the idle hook, and `app_fatal()` where they all end |
| `app_fault.c` | The handlers of the four processor faults and the report of the cause |

## Programs

The build file makes five programs from these sources. `APP_SELFTEST` in `app_config.h` selects what the three
tasks do wrong.

| Program | Selftest | What happens |
|---|---|---|
| `skeleton` | none | The tasks run, the report task prints five results and the margins of the run, and the program ends with status 0 |
| `skeleton_malloc` | `APP_SELFTEST_MALLOC` | The report task asks for more memory than the heap holds. Exit status 3 |
| `skeleton_stack` | `APP_SELFTEST_STACK` | The process task uses all of its stack. Exit status 4 |
| `skeleton_assert` | `APP_SELFTEST_ASSERT` | The sensor sends a message of a type that the process task does not handle. Exit status 2 |
| `skeleton_fault` | `APP_SELFTEST_FAULT` | The sensor writes to an address that does not exist. Exit status 5 |

The four failing programs pass in `ctest` when their output holds the line that names the handler.

## What a product changes

The handlers end in `app_fatal()`, which prints the reason and calls `rt_finish()` so that a test run stops and
reports a status. A product replaces the body of `app_fatal()` with what the system needs after a failure: write a
crash record, then reset. Chapter 23 shows a crash record that survives a reset.
