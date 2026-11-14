#ifndef TEST_H
#define TEST_H

#include <stdio.h>

/* A test harness with no library behind it: CHECK counts a failure and prints the line, and
   test_finish ends the process with the number of failures as the exit status. */

extern unsigned test_failures;
extern unsigned test_checks;

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        test_checks++;                                                                             \
        if (!(condition)) {                                                                        \
            test_failures++;                                                                       \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                          \
        }                                                                                          \
    } while (0)

#define RUN(test)                                                                                  \
    do {                                                                                           \
        unsigned before = test_failures;                                                           \
        test();                                                                                    \
        printf("%s %s\n", test_failures == before ? "PASS" : "FAIL", #test);                       \
    } while (0)

void test_finish(void) __attribute__((noreturn));

#endif
