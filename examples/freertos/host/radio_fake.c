#include "radio_fake.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "queue.h"
#include "task.h"

#include "radio_hci.h"
#include "radio_wifi.h"

void host_assert_failed(const char *file, int line)
{
    printf("configASSERT failed at %s:%d\n", file, line);
    abort();
}

/* ---- The Bluetooth controller ---- */

#define FIFO       16u
#define ACL_HANDLE 0x0040u

static struct {
    fake_ctrl_cfg_t cfg;
    StreamBufferHandle_t from_host;
    StreamBufferHandle_t to_host;
    TaskHandle_t task;
    TickType_t start;
    bool busy;
    uint32_t due_ms;
    uint32_t next_conn_ms;
    uint16_t opcode;
    uint16_t fifo[FIFO]; /* the sequence numbers of the packets in the buffers */
    uint32_t head;
    uint32_t used;
    uint16_t expect_seq;
    fake_ctrl_stats_t stats;
} C;

static uint32_t now_ms(void)
{
    return (uint32_t)((xTaskGetTickCount() - C.start) * 1000u / configTICK_RATE_HZ);
}

static void send_event(uint8_t code, const uint8_t *par, uint8_t length)
{
    uint8_t pkt[HCI_MAX_PACKET];
    pkt[0] = HCI_PKT_EVT;
    pkt[1] = code;
    pkt[2] = length;
    memcpy(&pkt[3], par, length);
    (void)xStreamBufferSend(C.to_host, pkt, (size_t)length + 3u, portMAX_DELAY);
}

static void answer_command(uint16_t opcode)
{
    uint8_t par[16] = {1u, (uint8_t)(opcode & 0xFFu), (uint8_t)(opcode >> 8), 0u};
    uint8_t length = 4u; /* credits, opcode, status */
    switch (opcode) {
    case HCI_OP_READ_BD_ADDR: {
        static const uint8_t addr[6] = {0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
        memcpy(&par[4], addr, sizeof addr);
        length += 6u;
        break;
    }
    case HCI_OP_LE_READ_BUF_SIZE:
        par[4] = 27u; /* LE_ACL_Data_Packet_Length */
        par[5] = 0u;
        par[6] = (uint8_t)C.cfg.acl_slots; /* Total_Num_LE_ACL_Data_Packets */
        length += 3u;
        break;
    case HCI_OP_RESET:
    case HCI_OP_LE_SET_ADV_ENABLE:
        break;
    default:
        par[3] = 0x01u; /* Unknown HCI Command */
        break;
    }
    send_event(HCI_EVT_CMD_COMPLETE, par, length);
}

static void accept_command(const uint8_t *pkt)
{
    if (C.busy) {
        C.stats.cmds_dropped++;
        return;
    }
    C.stats.cmds_seen++;
    C.busy = true;
    C.opcode = (uint16_t)(pkt[1] | (pkt[2] << 8));
    C.due_ms = now_ms() + C.cfg.cmd_ms;
}

static void accept_acl(const uint8_t *pkt)
{
    C.stats.acl_seen++;
    if (C.used == C.cfg.acl_slots) {
        C.stats.acl_overflow++;
        return;
    }
    /* The test puts a sequence number in the first two bytes of the data. */
    C.fifo[(C.head + C.used) % FIFO] = (uint16_t)(pkt[5] | (pkt[6] << 8));
    C.used++;
}

/* One connection event: send what is in the buffers, up to per_event packets, and give the
   buffers back to the host in one Number Of Completed Packets event. */
static void connection_event(void)
{
    uint16_t sent = 0u;
    while (C.used != 0u && sent < C.cfg.per_event) {
        uint16_t seq = C.fifo[C.head];
        C.head = (C.head + 1u) % FIFO;
        C.used--;
        if (C.stats.acl_air < FAKE_AIR_LOG) {
            C.stats.air_ms[C.stats.acl_air] = now_ms();
            C.stats.air_seq[C.stats.acl_air] = seq;
        }
        if (seq < C.expect_seq) {
            C.stats.out_of_order++;
        }
        C.expect_seq = (uint16_t)(seq + 1u);
        C.stats.acl_air++;
        sent++;
    }
    if (sent != 0u) {
        uint8_t par[5] = {1u, ACL_HANDLE & 0xFFu, ACL_HANDLE >> 8, (uint8_t)(sent & 0xFFu),
                          (uint8_t)(sent >> 8)};
        send_event(HCI_EVT_NUM_COMPLETED, par, sizeof par);
    }
}

static void controller_task(void *arg)
{
    (void)arg;
    hci_h4_t parser;
    memset(&parser, 0, sizeof parser);
    uint8_t chunk[16];
    for (;;) {
        size_t n = xStreamBufferReceive(C.from_host, chunk, sizeof chunk, 1);
        for (size_t i = 0; i < n; i++) {
            if (hci_h4_feed(&parser, chunk[i])) {
                if (parser.buf[0] == HCI_PKT_CMD) {
                    accept_command(parser.buf);
                } else if (parser.buf[0] == HCI_PKT_ACL) {
                    accept_acl(parser.buf);
                }
            }
        }
        if (C.busy && now_ms() >= C.due_ms) {
            C.busy = false;
            answer_command(C.opcode);
        }
        if (now_ms() >= C.next_conn_ms) {
            C.next_conn_ms += C.cfg.conn_ms;
            connection_event();
        }
    }
}

void fake_ctrl_start(const fake_ctrl_cfg_t *cfg, StreamBufferHandle_t from_host,
                     StreamBufferHandle_t to_host)
{
    memset(&C, 0, sizeof C);
    C.cfg = *cfg;
    if (C.cfg.acl_slots > FIFO) {
        C.cfg.acl_slots = FIFO;
    }
    C.from_host = from_host;
    C.to_host = to_host;
    C.start = xTaskGetTickCount();
    C.next_conn_ms = cfg->conn_ms;
    (void)xTaskCreate(controller_task, "ctrl", configMINIMAL_STACK_SIZE, NULL, 4, &C.task);
}

void fake_ctrl_stop(void)
{
    vTaskDelete(C.task);
}

void fake_ctrl_get_stats(fake_ctrl_stats_t *out)
{
    *out = C.stats;
}

uint32_t fake_ctrl_ms(void)
{
    return now_ms();
}

/* ---- The access point and the Wi-Fi driver ---- */

static struct {
    fake_wifi_cfg_t cfg;
    QueueHandle_t requests;
    TaskHandle_t task;
    volatile uint32_t attempts;
} A;

static void driver_task(void *arg)
{
    (void)arg;
    uint8_t request;
    for (;;) {
        if (xQueueReceive(A.requests, &request, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        vTaskDelay(pdMS_TO_TICKS(A.cfg.connect_ms));
        A.attempts++;
        if (A.attempts <= A.cfg.refuse_first) {
            (void)wifi_post(WIFI_EVT_DISCONNECTED, 15u); /* 4-way handshake timeout */
            continue;
        }
        (void)wifi_post(WIFI_EVT_CONNECTED, 0u);
        vTaskDelay(pdMS_TO_TICKS(A.cfg.ip_ms));
        (void)wifi_post(WIFI_EVT_GOT_IP, 0u);
    }
}

void fake_wifi_start(const fake_wifi_cfg_t *cfg)
{
    memset(&A, 0, sizeof A);
    A.cfg = *cfg;
    A.requests = xQueueCreate(4, sizeof(uint8_t));
    (void)xTaskCreate(driver_task, "wifi_drv", configMINIMAL_STACK_SIZE, NULL, 4, &A.task);
}

void fake_wifi_stop(void)
{
    vTaskDelete(A.task);
    vQueueDelete(A.requests);
}

void fake_wifi_connect(void)
{
    uint8_t request = 1u;
    (void)xQueueSend(A.requests, &request, 0);
}

uint32_t fake_wifi_attempts(void)
{
    return A.attempts;
}
