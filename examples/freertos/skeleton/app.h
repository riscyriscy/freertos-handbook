#ifndef APP_H
#define APP_H

#include <stdint.h>

/* The parts of the application. main.c creates ITMM and the tasks, app_tasks.c holds the tasks,
   app_hooks.c the handlers that the kernel calls, and app_fault.c the exception handlers. */

/* Creates the three tasks from the table of app_config.h. Stops the program if one cannot be
   created. */
void app_tasks_create(void);

/* Prints the reason and stops. The only exit of every failure handler: the one place to change
   when a product resets and keeps a crash record instead. */
void app_fatal(int status, const char *reason) __attribute__((noreturn));

/* Called by configASSERT. */
void app_assert_failed(const char *file, int line) __attribute__((noreturn));

/* Called by the idle hook. Counts how often the idle task ran. */
extern volatile uint32_t app_idle_calls;

/* Enables the bus fault, the usage fault and the memory management fault, and the traps for a
   division by zero and an unaligned access. Call once, first thing in main. */
void app_fault_init(void);

#endif
