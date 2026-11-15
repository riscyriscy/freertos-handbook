#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include "FreeRTOS.h"
#include "task.h"

/* Every number that decides how the application runs is in this file: the tasks with their names,
   priorities, stacks and rates, the numbers and queue depths of ITMM, the message types, the exit
   codes of the failure handlers and the length of a test run. A change to the design is a change
   here and nowhere else, and the checks at the end of the file stop a build that breaks a rule.

   A higher priority number is more urgent. The idle task has priority 0, the tasks of the
   application have 1 to 3, and the timer task has configMAX_PRIORITIES - 1. The order follows the
   deadlines: the sensor has the nearest. Stacks are in words of 4 bytes. A name has at most
   configMAX_TASK_NAME_LEN - 1 characters. */

/* The task number is the index in the table of tasks and the number that ITMM uses. */
enum { APP_SENSOR, APP_PROCESS, APP_REPORT, APP_TASK_COUNT };

#define APP_SENSOR_NAME        "sensor"
#define APP_SENSOR_PRIORITY    3
#define APP_SENSOR_STACK_WORDS 64
#define APP_SENSOR_PERIOD_MS   10 /* the period of a sample */

#define APP_PROCESS_NAME        "process"
#define APP_PROCESS_PRIORITY    2
#define APP_PROCESS_STACK_WORDS 80
#define APP_PROCESS_WAIT_MS     50 /* longest wait for a message before a time out is counted */
#define APP_PROCESS_WINDOW      4  /* samples that make one result */

#define APP_REPORT_NAME        "report"
#define APP_REPORT_PRIORITY    1
#define APP_REPORT_STACK_WORDS 96
#define APP_REPORT_WAIT_MS     200
#define APP_REPORT_RESULTS     5 /* results of a test run. A product has no end. */

/* The kernel creates the idle task and the timer task. Their numbers come from FreeRTOSConfig.h
   and are named here so that the whole table is in one place. */
#define APP_IDLE_PRIORITY     tskIDLE_PRIORITY
#define APP_IDLE_STACK_WORDS  configMINIMAL_STACK_SIZE
#define APP_TIMER_PRIORITY    configTIMER_TASK_PRIORITY
#define APP_TIMER_STACK_WORDS configTIMER_TASK_STACK_DEPTH

/* ITMM: the messages that each task can hold. The sensor receives nothing yet, and ITMM needs at
   least 1. */
#define APP_QUEUE_DEPTH_SENSOR  1
#define APP_QUEUE_DEPTH_PROCESS 8
#define APP_QUEUE_DEPTH_REPORT  4

/* Message types. The value field of a sample is the reading, the value field of a result is the
   mean of a window. */
enum { APP_MSG_SAMPLE = 1, APP_MSG_RESULT = 2 };

/* The exit status of a run that ends in a failure handler. A product resets instead. */
#define APP_EXIT_FATAL  1
#define APP_EXIT_ASSERT 2
#define APP_EXIT_MALLOC 3
#define APP_EXIT_STACK  4
#define APP_EXIT_FAULT  5

/* Failures on purpose, to show each handler at work. 0 is the normal program. The build file makes
   one program for each value. */
#define APP_SELFTEST_NONE   0
#define APP_SELFTEST_MALLOC 1 /* the report task asks for more memory than the heap has */
#define APP_SELFTEST_STACK  2 /* the process task uses its whole stack */
#define APP_SELFTEST_ASSERT 3 /* the sensor sends a message type that nobody handles */
#define APP_SELFTEST_FAULT  4 /* the sensor writes to memory that does not exist */
#ifndef APP_SELFTEST
#define APP_SELFTEST APP_SELFTEST_NONE
#endif

/* Rules that the build checks. */
_Static_assert(APP_SENSOR_PRIORITY > APP_PROCESS_PRIORITY &&
                   APP_PROCESS_PRIORITY > APP_REPORT_PRIORITY &&
                   APP_REPORT_PRIORITY > APP_IDLE_PRIORITY,
               "the priorities follow the deadlines, and every task is above the idle task");
_Static_assert(APP_SENSOR_PRIORITY < APP_TIMER_PRIORITY,
               "the timer task must be more urgent than every task that uses a timer");
_Static_assert(APP_TIMER_PRIORITY < configMAX_PRIORITIES, "the priority must exist");
_Static_assert(sizeof APP_SENSOR_NAME <= configMAX_TASK_NAME_LEN &&
                   sizeof APP_PROCESS_NAME <= configMAX_TASK_NAME_LEN &&
                   sizeof APP_REPORT_NAME <= configMAX_TASK_NAME_LEN,
               "a task name is longer than configMAX_TASK_NAME_LEN");
_Static_assert(APP_TASK_COUNT <= 8, "ITMM serves 8 tasks at most");

#endif
