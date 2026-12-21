#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "radio_fake.h"
#include "radio_hci.h"
#include "radio_host.h"

/* Three application tasks send four commands each to a controller that takes 5 ms for a command
   and drops a command that arrives while it is busy. The program runs once with the host stack
   that ignores the credits of the controller and once with the stack that follows them:

       hci_credits nocredits
       hci_credits credits                                                                   */

#define APPS     3u
#define COMMANDS 4u
#define TIMEOUT  pdMS_TO_TICKS(100)

typedef struct {
    char name;
    unsigned completed;
    unsigned timed_out;
} app_t;

static app_t apps[APPS] = {{'A', 0, 0}, {'B', 0, 0}, {'C', 0, 0}};
static SemaphoreHandle_t finished;

static void app_task(void *arg)
{
    app_t *a = arg;
    static const uint8_t adv_on[1] = {1u};
    static const uint8_t adv_off[1] = {0u};
    for (unsigned i = 0; i < COMMANDS; i++) {
        int status;
        switch (i) {
        case 0:
            status = hci_host_command(HCI_OP_READ_BD_ADDR, NULL, 0, NULL, NULL, TIMEOUT);
            break;
        case 1:
            status = hci_host_command(HCI_OP_LE_READ_BUF_SIZE, NULL, 0, NULL, NULL, TIMEOUT);
            break;
        case 2:
            status = hci_host_command(HCI_OP_LE_SET_ADV_ENABLE, adv_on, 1, NULL, NULL, TIMEOUT);
            break;
        default:
            status = hci_host_command(HCI_OP_LE_SET_ADV_ENABLE, adv_off, 1, NULL, NULL, TIMEOUT);
            break;
        }
        if (status == HCI_OK) {
            a->completed++;
        } else {
            a->timed_out++;
        }
    }
    (void)xSemaphoreGive(finished);
    vTaskDelete(NULL);
}

static void main_task(void *arg)
{
    hci_mode_t mode = *(hci_mode_t *)arg;
    StreamBufferHandle_t to_ctrl = xStreamBufferCreate(256, 1);
    StreamBufferHandle_t to_host = xStreamBufferCreate(256, 1);
    fake_ctrl_cfg_t cfg = {.cmd_ms = 5, .conn_ms = 1000, .per_event = 2, .acl_slots = 3};
    fake_ctrl_start(&cfg, to_ctrl, to_host);
    hci_host_start(mode, to_ctrl, to_host);
    finished = xSemaphoreCreateCounting(APPS, 0);

    printf("host stack: %s\n", mode == HCI_CREDITS ? "follows the credits" : "ignores the credits");
    TickType_t start = xTaskGetTickCount();
    for (unsigned i = 0; i < APPS; i++) {
        (void)xTaskCreate(app_task, "app", configMINIMAL_STACK_SIZE, &apps[i], 2, NULL);
    }
    for (unsigned i = 0; i < APPS; i++) {
        (void)xSemaphoreTake(finished, portMAX_DELAY);
    }
    unsigned elapsed = (unsigned)((xTaskGetTickCount() - start) * 1000u / configTICK_RATE_HZ);

    for (unsigned i = 0; i < APPS; i++) {
        printf("task %c: %u of %u commands completed, %u timed out\n", apps[i].name,
               apps[i].completed, COMMANDS, apps[i].timed_out);
    }
    hci_stats_t h;
    fake_ctrl_stats_t c;
    hci_host_get_stats(&h);
    fake_ctrl_get_stats(&c);
    printf("host: %u commands sent, %u completed, %u timed out\n", (unsigned)h.commands_sent,
           (unsigned)h.commands_completed, (unsigned)h.commands_timed_out);
    printf("controller: %u accepted, %u dropped while busy\n", (unsigned)c.cmds_seen,
           (unsigned)c.cmds_dropped);
    printf("time to finish: %u ms\n", elapsed);
    fflush(stdout);
    exit(0);
}

int main(int argc, char **argv)
{
    static hci_mode_t mode = HCI_CREDITS;
    if (argc > 1 && strcmp(argv[1], "nocredits") == 0) {
        mode = HCI_NO_CREDITS;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    (void)xTaskCreate(main_task, "main", configMINIMAL_STACK_SIZE, &mode, 1, NULL);
    vTaskStartScheduler();
    return 2;
}
