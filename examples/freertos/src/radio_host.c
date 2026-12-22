#include "radio_host.h"

#include <string.h>

#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "radio_hci.h"

/* The request slots are the memory of the commands in progress. A caller takes the number of a
   free slot from free_q, which also limits the number of callers that can be inside the stack at
   once, fills the slot, queues its number and waits on the semaphore of the slot. The transmit
   task is the only writer of the transport, because a stream buffer allows one writer. */

#define REQ_SLOTS       4u
#define TX_DEPTH        4u
#define CMD_CREDITS_MAX 8u

enum { KIND_CMD, KIND_ACL };

typedef struct {
    uint16_t opcode;
    uint8_t length;
    uint8_t params[HCI_PARAM_MAX];
    uint8_t status;
    uint8_t ret_length;
    uint8_t ret[HCI_PARAM_MAX];
    volatile bool pending; /* written to the transport, no event yet */
    SemaphoreHandle_t done;
} request_t;

typedef struct {
    uint8_t kind;
    uint8_t slot;
    uint16_t handle;
    uint16_t length;
    uint8_t data[HCI_ACL_MAX];
} tx_item_t;

static struct {
    hci_mode_t mode;
    StreamBufferHandle_t tx;
    StreamBufferHandle_t rx;
    QueueHandle_t free_q;
    QueueHandle_t tx_q;
    SemaphoreHandle_t cmd_credits;
    SemaphoreHandle_t acl_credits;
    TaskHandle_t tx_task;
    TaskHandle_t rx_task;
    request_t req[REQ_SLOTS];
    hci_stats_t stats;
} H;

static void complete_request(uint16_t opcode, const uint8_t *ret, uint8_t length)
{
    for (uint8_t i = 0; i < REQ_SLOTS; i++) {
        request_t *r = &H.req[i];
        if (r->pending && r->opcode == opcode) {
            r->pending = false;
            r->status = (length > 0u) ? ret[0] : 0u;
            r->ret_length = (length > 0u) ? (uint8_t)(length - 1u) : 0u;
            if (r->ret_length > HCI_PARAM_MAX) {
                r->ret_length = HCI_PARAM_MAX;
            }
            memcpy(r->ret, (length > 0u) ? &ret[1] : ret, r->ret_length);
            H.stats.commands_completed++;
            (void)xSemaphoreGive(r->done);
            return;
        }
    }
}

/* The controller states how many commands the host may send now. The credit count is set to
   that number and not increased by it, so that a controller that reports 1 twice gives 1. */
static void set_command_credits(uint8_t allowed)
{
    if (allowed > CMD_CREDITS_MAX) {
        allowed = CMD_CREDITS_MAX; /* the semaphore cannot count further */
    }
    while (uxSemaphoreGetCount(H.cmd_credits) < allowed) {
        (void)xSemaphoreGive(H.cmd_credits);
    }
    while (uxSemaphoreGetCount(H.cmd_credits) > allowed) {
        (void)xSemaphoreTake(H.cmd_credits, 0);
    }
}

static void handle_event(const uint8_t *pkt)
{
    uint8_t code = pkt[1];
    uint8_t length = pkt[2];
    const uint8_t *par = &pkt[3];
    if (code == HCI_EVT_CMD_COMPLETE && length >= 3u) {
        set_command_credits(par[0]);
        uint16_t op = (uint16_t)(par[1] | (par[2] << 8));
        complete_request(op, &par[3], (uint8_t)(length - 3u));
    } else if (code == HCI_EVT_NUM_COMPLETED && length >= 5u) {
        for (uint8_t h = 0; h < par[0] && (uint8_t)(1u + 4u * (h + 1u)) <= length; h++) {
            const uint8_t *e = &par[1u + 4u * h];
            uint16_t count = (uint16_t)(e[2] | (e[3] << 8));
            for (uint16_t i = 0; i < count; i++) {
                (void)xSemaphoreGive(H.acl_credits);
                H.stats.acl_returned++;
            }
        }
    }
}

static void rx_task(void *arg)
{
    (void)arg;
    hci_h4_t parser;
    memset(&parser, 0, sizeof parser);
    uint8_t chunk[16];
    for (;;) {
        size_t n = xStreamBufferReceive(H.rx, chunk, sizeof chunk, portMAX_DELAY);
        for (size_t i = 0; i < n; i++) {
            if (hci_h4_feed(&parser, chunk[i]) && parser.buf[0] == HCI_PKT_EVT) {
                handle_event(parser.buf);
            }
        }
        H.stats.framing_errors = parser.errors;
    }
}

static void tx_task(void *arg)
{
    (void)arg;
    uint8_t pkt[HCI_ACL_MAX + 8u];
    tx_item_t it;
    for (;;) {
        if (xQueueReceive(H.tx_q, &it, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        uint16_t size;
        if (it.kind == KIND_CMD) {
            request_t *r = &H.req[it.slot];
            if (H.mode == HCI_CREDITS) {
                (void)xSemaphoreTake(H.cmd_credits, portMAX_DELAY);
            }
            r->pending = true;
            size = hci_cmd_build(pkt, r->opcode, r->params, r->length);
            H.stats.commands_sent++;
        } else {
            size = hci_acl_build(pkt, it.handle, it.data, it.length);
            H.stats.acl_sent++;
        }
        (void)xStreamBufferSend(H.tx, pkt, size, portMAX_DELAY);
    }
}

void hci_host_start(hci_mode_t mode, StreamBufferHandle_t tx, StreamBufferHandle_t rx)
{
    memset(&H, 0, sizeof H);
    H.mode = mode;
    H.tx = tx;
    H.rx = rx;
    H.free_q = xQueueCreate(REQ_SLOTS, sizeof(uint8_t));
    H.tx_q = xQueueCreate(TX_DEPTH, sizeof(tx_item_t));
    /* the controller is ready for one command */
    H.cmd_credits = xSemaphoreCreateCounting(CMD_CREDITS_MAX, 1);
    H.acl_credits = xSemaphoreCreateCounting(16, 0);
    for (uint8_t i = 0; i < REQ_SLOTS; i++) {
        H.req[i].done = xSemaphoreCreateBinary();
        (void)xQueueSend(H.free_q, &i, 0);
    }
    (void)xTaskCreate(rx_task, "hci_rx", configMINIMAL_STACK_SIZE, NULL, 3, &H.rx_task);
    (void)xTaskCreate(tx_task, "hci_tx", configMINIMAL_STACK_SIZE, NULL, 3, &H.tx_task);
}

void hci_host_stop(void)
{
    vTaskDelete(H.rx_task);
    vTaskDelete(H.tx_task);
    vQueueDelete(H.free_q);
    vQueueDelete(H.tx_q);
    vSemaphoreDelete(H.cmd_credits);
    vSemaphoreDelete(H.acl_credits);
    for (uint8_t i = 0; i < REQ_SLOTS; i++) {
        vSemaphoreDelete(H.req[i].done);
    }
}

int hci_host_command(uint16_t opcode, const uint8_t *params, uint8_t length, uint8_t *ret,
                     uint8_t *ret_length, TickType_t timeout)
{
    uint8_t slot;
    if (length > HCI_PARAM_MAX || (length != 0u && params == NULL)) {
        return HCI_ERR_ARG;
    }
    if (xQueueReceive(H.free_q, &slot, timeout) != pdTRUE) {
        return HCI_ERR_TIMEOUT;
    }
    request_t *r = &H.req[slot];
    r->opcode = opcode;
    r->length = length;
    if (length != 0u) {
        memcpy(r->params, params, length);
    }
    tx_item_t it = {.kind = KIND_CMD, .slot = slot};
    (void)xQueueSend(H.tx_q, &it, portMAX_DELAY);

    int result;
    if (xSemaphoreTake(r->done, timeout) == pdTRUE) {
        result = r->status;
        if (ret != NULL) {
            memcpy(ret, r->ret, r->ret_length);
        }
        if (ret_length != NULL) {
            *ret_length = r->ret_length;
        }
    } else {
        /* This program's controller never answers a command that it dropped, so the slot is not
           touched again. A controller that answers late would need a state for abandoned slots. */
        r->pending = false;
        H.stats.commands_timed_out++;
        result = HCI_ERR_TIMEOUT;
    }
    (void)xQueueSend(H.free_q, &slot, 0);
    return result;
}

void hci_host_acl_credits(uint8_t count)
{
    for (uint8_t i = 0; i < count; i++) {
        (void)xSemaphoreGive(H.acl_credits);
    }
}

int hci_host_acl_send(uint16_t handle, const uint8_t *data, uint16_t length, TickType_t timeout)
{
    if (length > HCI_ACL_MAX || data == NULL) {
        return HCI_ERR_ARG;
    }
    if (H.mode == HCI_CREDITS) {
        if (xSemaphoreTake(H.acl_credits, 0) != pdTRUE) {
            H.stats.acl_credit_waits++;
            if (xSemaphoreTake(H.acl_credits, timeout) != pdTRUE) {
                return HCI_ERR_TIMEOUT;
            }
        }
    }
    tx_item_t it = {.kind = KIND_ACL, .handle = handle, .length = length};
    memcpy(it.data, data, length);
    if (uxQueueSpacesAvailable(H.tx_q) == 0u) {
        H.stats.acl_queue_waits++;
    }
    if (xQueueSend(H.tx_q, &it, timeout) != pdTRUE) {
        return HCI_ERR_TIMEOUT;
    }
    return HCI_OK;
}

void hci_host_get_stats(hci_stats_t *out)
{
    *out = H.stats;
}
