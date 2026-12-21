#ifndef RADIO_HCI_H
#define RADIO_HCI_H

#include <stdbool.h>
#include <stdint.h>

/* The parts of the Bluetooth HCI that a host stack needs to talk to a controller over a UART:
   the packet indicators of the H4 transport, the opcodes of four commands, the three events that
   carry credits, and a parser that turns a stream of bytes into packets. The numbers come from
   the Bluetooth Core Specification, version 5.4, Volume 4 Part A (the UART transport) and
   Volume 4 Part E (the commands and events). */

#define HCI_PKT_CMD 0x01u
#define HCI_PKT_ACL 0x02u
#define HCI_PKT_EVT 0x04u

/* An opcode holds the OpCode Group Field in its top 6 bits and the OpCode Command Field in the
   low 10 bits. */
#define HCI_OPCODE(ogf, ocf) ((uint16_t)(((ogf) << 10) | (ocf)))

#define HCI_OP_RESET             HCI_OPCODE(0x03u, 0x003u)
#define HCI_OP_READ_BD_ADDR      HCI_OPCODE(0x04u, 0x009u)
#define HCI_OP_LE_READ_BUF_SIZE  HCI_OPCODE(0x08u, 0x002u)
#define HCI_OP_LE_SET_ADV_ENABLE HCI_OPCODE(0x08u, 0x00Au)

#define HCI_EVT_CMD_COMPLETE  0x0Eu
#define HCI_EVT_CMD_STATUS    0x0Fu
#define HCI_EVT_NUM_COMPLETED 0x13u

/* The largest packet that the parser holds: a command or an event with 255 bytes of parameters
   needs 4 bytes more than that. */
#define HCI_MAX_PACKET 260u

typedef struct {
    uint8_t buf[HCI_MAX_PACKET]; /* the packet so far, starting with the packet indicator */
    uint16_t have;               /* bytes in buf */
    uint16_t total;              /* the size of the whole packet, or 0 until the header is in */
    bool complete;               /* the packet in buf is whole */
    uint32_t errors;             /* bytes that were not a packet indicator, and packets too long */
} hci_h4_t;

/* Takes the next byte of the stream. Returns true when buf holds a whole packet, which is
   hci_h4->have bytes long. The packet stays valid until the next call. */
bool hci_h4_feed(hci_h4_t *p, uint8_t byte);

/* Writes a command packet and returns its size. */
uint16_t hci_cmd_build(uint8_t *out, uint16_t opcode, const uint8_t *params, uint8_t length);

/* Writes an ACL data packet and returns its size. */
uint16_t hci_acl_build(uint8_t *out, uint16_t handle, const uint8_t *data, uint16_t length);

#endif
