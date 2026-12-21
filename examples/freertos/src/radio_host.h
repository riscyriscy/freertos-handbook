#ifndef RADIO_HOST_H
#define RADIO_HOST_H

#include <stdint.h>

#include "FreeRTOS.h"
#include "stream_buffer.h"

/* The host side of a Bluetooth HCI link, as three kinds of task: any number of application tasks
   that call hci_host_command() and hci_host_acl_send(), one task that owns the transmit side of
   the transport, and one task that owns the receive side. The controller grants the host
   credits: the Num_HCI_Command_Packets field of the command events says how many commands the
   host may send, and the Number Of Completed Packets event returns data buffers. In the mode
   HCI_NO_CREDITS the host ignores both, which is the defect that the chapter shows. */

typedef enum { HCI_NO_CREDITS, HCI_CREDITS } hci_mode_t;

enum {
    HCI_OK = 0,
    HCI_ERR_TIMEOUT = -1,
    HCI_ERR_ARG = -2,
};

#define HCI_PARAM_MAX 16u
#define HCI_ACL_MAX   32u

typedef struct {
    uint32_t commands_sent;      /* commands written to the transport */
    uint32_t commands_completed; /* Command Complete events matched to a command */
    uint32_t commands_timed_out; /* callers that gave up */
    uint32_t acl_sent;           /* ACL packets written to the transport */
    uint32_t acl_credit_waits;   /* sends that had to wait for a buffer credit */
    uint32_t acl_queue_waits;    /* sends that found the transmit queue full */
    uint32_t acl_returned;       /* buffers that the controller returned */
    uint32_t framing_errors;     /* bytes of the receive stream that the parser skipped */
} hci_stats_t;

/* Creates the two tasks and the objects. tx carries bytes from the host to the controller, and rx
   the bytes of the other direction. */
void hci_host_start(hci_mode_t mode, StreamBufferHandle_t tx, StreamBufferHandle_t rx);

/* Deletes the tasks and the objects, so that a program can run another mode. */
void hci_host_stop(void);

/* Sends one command and waits for its Command Complete event. The return parameters of the event
   after the status byte are copied to ret, and their number to *ret_length. The result is the
   status byte of the controller, or a negative HCI_ERR value. */
int hci_host_command(uint16_t opcode, const uint8_t *params, uint8_t length, uint8_t *ret,
                     uint8_t *ret_length, TickType_t timeout);

/* Gives the host a number of ACL buffer credits. The caller learns the number from the
   LE Read Buffer Size command. */
void hci_host_acl_credits(uint8_t count);

/* Sends one ACL packet. In the mode HCI_CREDITS it first takes a buffer credit, and it waits for
   the credit at most for timeout. */
int hci_host_acl_send(uint16_t handle, const uint8_t *data, uint16_t length, TickType_t timeout);

void hci_host_get_stats(hci_stats_t *out);

#endif
