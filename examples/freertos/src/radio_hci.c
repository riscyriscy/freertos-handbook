#include "radio_hci.h"

#include <string.h>

/* The size of the header of a packet, with the packet indicator, up to and including the length
   field: 4 bytes for a command (indicator, opcode, length), 5 for ACL data (indicator, handle,
   length) and 3 for an event (indicator, event code, length). Zero means no such type. */
static uint16_t header_size(uint8_t type)
{
    switch (type) {
    case HCI_PKT_CMD:
        return 4u;
    case HCI_PKT_ACL:
        return 5u;
    case HCI_PKT_EVT:
        return 3u;
    default:
        return 0u;
    }
}

static uint16_t payload_size(const uint8_t *buf)
{
    if (buf[0] == HCI_PKT_ACL) {
        return (uint16_t)(buf[3] | (buf[4] << 8));
    }
    return buf[(buf[0] == HCI_PKT_CMD) ? 3 : 2];
}

bool hci_h4_feed(hci_h4_t *p, uint8_t byte)
{
    if (p->complete) {
        p->have = 0u;
        p->total = 0u;
        p->complete = false;
    }
    if (p->have == 0u && header_size(byte) == 0u) {
        p->errors++; /* the stream is out of step: skip bytes until a packet indicator */
        return false;
    }
    p->buf[p->have++] = byte;
    if (p->total == 0u && p->have == header_size(p->buf[0])) {
        p->total = (uint16_t)(p->have + payload_size(p->buf));
        if (p->total > HCI_MAX_PACKET) {
            p->errors++;
            p->have = 0u;
            p->total = 0u;
            return false;
        }
    }
    if (p->total != 0u && p->have == p->total) {
        p->complete = true;
        return true;
    }
    return false;
}

uint16_t hci_cmd_build(uint8_t *out, uint16_t opcode, const uint8_t *params, uint8_t length)
{
    out[0] = HCI_PKT_CMD;
    out[1] = (uint8_t)(opcode & 0xFFu);
    out[2] = (uint8_t)(opcode >> 8);
    out[3] = length;
    if (length != 0u) {
        memcpy(&out[4], params, length);
    }
    return (uint16_t)(4u + length);
}

uint16_t hci_acl_build(uint8_t *out, uint16_t handle, const uint8_t *data, uint16_t length)
{
    out[0] = HCI_PKT_ACL;
    out[1] = (uint8_t)(handle & 0xFFu);
    out[2] = (uint8_t)(handle >> 8);
    out[3] = (uint8_t)(length & 0xFFu);
    out[4] = (uint8_t)(length >> 8);
    memcpy(&out[5], data, length);
    return (uint16_t)(5u + length);
}
