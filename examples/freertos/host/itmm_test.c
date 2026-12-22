#include <stdio.h>
#include <stdlib.h>

#include "FreeRTOS.h"
#include "task.h"

#include "itmm.h"
#include "test.h"

/* Tests of ITMM on the host. The tests run in one task. Each test that needs a second task creates
   it and waits for its result, so the order of events is the one that the priorities give. */

enum { T_MAIN, T_PEER, TASKS };
enum { MSG_NOTE = 1 };

unsigned test_failures;
unsigned test_checks;

void host_assert_failed(const char *file, int line)
{
    printf("configASSERT failed at %s:%d\n", file, line);
    abort();
}

void test_finish(void)
{
    printf("%u checks, %u failures\n", test_checks, test_failures);
    exit(test_failures == 0u ? 0 : 1);
}

static void test_queue_order_and_limit(void)
{
    itmm_msg_t m = {.sender = T_MAIN, .type = MSG_NOTE};
    for (uint32_t i = 1; i <= 4; i++) {
        m.value = i;
        CHECK(itmm_send(T_PEER, &m, 0) == ITMM_OK);
    }
    m.value = 5;
    CHECK(itmm_send(T_PEER, &m, 0) == ITMM_ERR_FULL);
    CHECK((itmm_event_get(T_PEER) & ITMM_EVT_MESSAGE) != 0u);

    itmm_msg_t got;
    for (uint32_t i = 1; i <= 4; i++) {
        CHECK(itmm_receive(T_PEER, &got) == ITMM_OK);
        CHECK(got.value == i);
        CHECK(got.sender == T_MAIN);
    }
    CHECK(itmm_receive(T_PEER, &got) == ITMM_ERR_EMPTY);
    CHECK((itmm_event_get(T_PEER) & ITMM_EVT_MESSAGE) == 0u);
}

static void test_arguments(void)
{
    itmm_msg_t m = {0};
    CHECK(itmm_send(TASKS + 5, &m, 0) == ITMM_ERR_ARG);
    CHECK(itmm_send(T_PEER, NULL, 0) == ITMM_ERR_ARG);
    CHECK(itmm_event_set(T_PEER, ITMM_EVT_MESSAGE) == ITMM_ERR_ARG);
    CHECK(itmm_receive(TASKS + 5, &m) == ITMM_ERR_ARG);
}

static void test_events_any_and_all(void)
{
    CHECK(itmm_event_set(T_MAIN, 0x3u) == ITMM_OK);
    /* Any flag of the mask returns at once, and the flags that it returned are cleared. */
    CHECK(itmm_wait(T_MAIN, 0x1u, 0, 0) == 0x1u);
    CHECK(itmm_event_get(T_MAIN) == 0x2u);
    /* All flags: only one of the two is set, so the wait runs out. */
    CHECK(itmm_wait(T_MAIN, 0x3u, ITMM_WAIT_ALL, 0) == 0u);
    CHECK(itmm_event_set(T_MAIN, 0x1u) == ITMM_OK);
    CHECK(itmm_wait(T_MAIN, 0x3u, ITMM_WAIT_ALL | ITMM_NO_CLEAR, 0) == 0x3u);
    CHECK(itmm_event_get(T_MAIN) == 0x3u);
    CHECK(itmm_event_clear(T_MAIN, 0x3u) == ITMM_OK);
}

static void test_wait_times_out(void)
{
    TickType_t start = xTaskGetTickCount();
    CHECK(itmm_wait(T_MAIN, 0x4u, 0, pdMS_TO_TICKS(30)) == 0u);
    TickType_t took = xTaskGetTickCount() - start;
    CHECK(took >= pdMS_TO_TICKS(30));
    CHECK(took < pdMS_TO_TICKS(200)); /* a loose limit: the host clock is not exact */
}

static volatile uint32_t peer_delay_ms;
static volatile uint32_t peer_jobs;

/* The peer takes messages and finishes each one after the delay that the test set. */
static void peer_task(void *arg)
{
    (void)arg;
    for (;;) {
        if (itmm_wait(T_PEER, ITMM_EVT_MESSAGE, 0, portMAX_DELAY) != 0u) {
            itmm_msg_t m;
            while (itmm_receive(T_PEER, &m) == ITMM_OK) {
                vTaskDelay(pdMS_TO_TICKS(peer_delay_ms));
                peer_jobs++;
                (void)itmm_done(&m);
            }
        }
    }
}

static void test_blocking_send(void)
{
    itmm_msg_t m = {.sender = T_MAIN, .type = MSG_NOTE, .value = 1};
    peer_delay_ms = 10;
    CHECK(itmm_send_wait(T_PEER, &m, 0, pdMS_TO_TICKS(500)) == ITMM_OK);
    CHECK(peer_jobs == 1u);

    peer_delay_ms = 150; /* the sender gives up after 40 ms, and the peer finishes later */
    CHECK(itmm_send_wait(T_PEER, &m, 0, pdMS_TO_TICKS(40)) == ITMM_ERR_TIMEOUT);
    vTaskDelay(pdMS_TO_TICKS(300)); /* itmm_done of the peer finds that nobody waits: no harm */
    CHECK(peer_jobs == 2u);
    peer_delay_ms = 1;
    CHECK(itmm_send_wait(T_PEER, &m, 0, pdMS_TO_TICKS(500)) == ITMM_OK);

    peer_delay_ms = 100; /* the first message outlives the wait of its sender */
    CHECK(itmm_send_wait(T_PEER, &m, 0, pdMS_TO_TICKS(40)) == ITMM_ERR_TIMEOUT);
    /* the late itmm_done of that message must not end the wait for the next one */
    CHECK(itmm_send_wait(T_PEER, &m, 0, pdMS_TO_TICKS(500)) == ITMM_OK);
    CHECK(peer_jobs == 5u);
}

static void main_task(void *arg)
{
    (void)arg;
    RUN(test_arguments);
    RUN(test_queue_order_and_limit);
    RUN(test_events_any_and_all);
    RUN(test_wait_times_out);
    (void)xTaskCreate(peer_task, "peer", configMINIMAL_STACK_SIZE, NULL, 3, NULL);
    RUN(test_blocking_send);
    test_finish();
}

int main(void)
{
    /* One line at a time, so that the lines written before a hang are not lost. */
    setvbuf(stdout, NULL, _IOLBF, 0);
    itmm_config_t cfg = {.task_count = TASKS, .queue_depth = {4, 4}};
    if (itmm_init(&cfg) != ITMM_OK) {
        return 2;
    }
    (void)xTaskCreate(main_task, "main", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    vTaskStartScheduler();
    return 2;
}
