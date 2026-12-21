#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "radio_fake.h"
#include "radio_hci.h"
#include "radio_host.h"

/* One task produces 20 ACL packets as fast as the stack takes them. The controller has 3 buffers
   and sends 2 packets in each connection event, every 20 ms. The program runs with the host stack
   that ignores the buffer credits and with the stack that follows them:

       acl_flow nocredits
       acl_flow credits                                                                      */

#define PACKETS 20u
#define SHOWN   8u

static uint32_t accepted_ms[PACKETS];

static void main_task(void *arg)
{
    hci_mode_t mode = *(hci_mode_t *)arg;
    StreamBufferHandle_t to_ctrl = xStreamBufferCreate(256, 1);
    StreamBufferHandle_t to_host = xStreamBufferCreate(256, 1);
    fake_ctrl_cfg_t cfg = {.cmd_ms = 2, .conn_ms = 20, .per_event = 2, .acl_slots = 3};
    fake_ctrl_start(&cfg, to_ctrl, to_host);
    hci_host_start(mode, to_ctrl, to_host);
    printf("host stack: %s\n", mode == HCI_CREDITS ? "follows the credits" : "ignores the credits");

    /* The controller states its buffers: the size of a packet and the number of packets. */
    uint8_t ret[HCI_PARAM_MAX];
    uint8_t ret_length = 0;
    int status =
        hci_host_command(HCI_OP_LE_READ_BUF_SIZE, NULL, 0, ret, &ret_length, pdMS_TO_TICKS(100));
    unsigned size = (unsigned)(ret[0] | (ret[1] << 8));
    unsigned count = ret[2];
    printf("LE Read Buffer Size: status %d, %u bytes, %u buffers\n", status, size, count);
    hci_host_acl_credits((uint8_t)count);

    uint8_t payload[27] = {0};
    for (unsigned seq = 0; seq < PACKETS; seq++) {
        payload[0] = (uint8_t)(seq & 0xFFu);
        payload[1] = (uint8_t)(seq >> 8);
        (void)hci_host_acl_send(0x0040u, payload, sizeof payload, pdMS_TO_TICKS(1000));
        accepted_ms[seq] = fake_ctrl_ms();
    }
    uint32_t producer_ms = fake_ctrl_ms();
    hci_stats_t h;
    if (mode == HCI_CREDITS) {
        do {
            vTaskDelay(1);
            hci_host_get_stats(&h);
        } while (h.acl_returned < PACKETS);
    } else {
        vTaskDelay(pdMS_TO_TICKS(300));
    }

    fake_ctrl_stats_t c;
    hci_host_get_stats(&h);
    fake_ctrl_get_stats(&c);
    printf("packet  accepted by the stack (ms)  sent over the air (ms)\n");
    for (unsigned i = 0; i < SHOWN; i++) {
        if (i < c.acl_air) {
            printf("%6u  %26u  %23u\n", i, (unsigned)accepted_ms[i], (unsigned)c.air_ms[i]);
        } else {
            printf("%6u  %26u  %23s\n", i, (unsigned)accepted_ms[i], "lost");
        }
    }
    printf("producer finished at %u ms, last packet over the air at %u ms\n", (unsigned)producer_ms,
           (unsigned)c.air_ms[c.acl_air - 1u]);
    printf("host: %u sent, %u waits for a credit, %u waits for the queue, %u buffers returned\n",
           (unsigned)h.acl_sent, (unsigned)h.acl_credit_waits, (unsigned)h.acl_queue_waits,
           (unsigned)h.acl_returned);
    printf("controller: %u arrived, %u sent over the air, %u lost for lack of a buffer\n",
           (unsigned)c.acl_seen, (unsigned)c.acl_air, (unsigned)c.acl_overflow);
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
    (void)xTaskCreate(main_task, "main", configMINIMAL_STACK_SIZE, &mode, 2, NULL);
    vTaskStartScheduler();
    return 2;
}
