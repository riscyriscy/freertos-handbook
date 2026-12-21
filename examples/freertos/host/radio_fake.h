#ifndef RADIO_FAKE_H
#define RADIO_FAKE_H

#include <stdint.h>

#include "FreeRTOS.h"
#include "stream_buffer.h"

/* Stand-ins for the radio chips, for the host programs of Chapter 25. They behave as the
   documents say a chip behaves where that matters to the tasks around it, and they take time
   with vTaskDelay, so that the order of events is the one that a real link would give. */

/* A Bluetooth controller behind an H4 transport. It handles one command at a time, takes
   cmd_ms to answer it, and drops a command that arrives while it is busy. Its ACL buffer holds
   acl_slots packets. Once every conn_ms it has a connection event, in which it sends up to
   per_event packets over the air and then reports them with Number Of Completed Packets. A
   packet that arrives when every buffer is full is lost. */
typedef struct {
    uint32_t cmd_ms;
    uint32_t conn_ms;
    uint32_t per_event;
    uint32_t acl_slots;
} fake_ctrl_cfg_t;

#define FAKE_AIR_LOG 64u

typedef struct {
    uint32_t cmds_seen;             /* commands that the controller accepted */
    uint32_t cmds_dropped;          /* commands that arrived while it was busy */
    uint32_t acl_seen;              /* ACL packets that arrived */
    uint32_t acl_overflow;          /* ACL packets lost for lack of a buffer */
    uint32_t acl_air;               /* ACL packets sent over the air */
    uint32_t out_of_order;          /* packets sent over the air out of sequence */
    uint32_t air_ms[FAKE_AIR_LOG];  /* the time of each packet over the air */
    uint16_t air_seq[FAKE_AIR_LOG]; /* the sequence number in each packet */
} fake_ctrl_stats_t;

void fake_ctrl_start(const fake_ctrl_cfg_t *cfg, StreamBufferHandle_t from_host,
                     StreamBufferHandle_t to_host);
void fake_ctrl_stop(void);
void fake_ctrl_get_stats(fake_ctrl_stats_t *out);
uint32_t fake_ctrl_ms(void); /* milliseconds since fake_ctrl_start(), the clock of air_ms */

/* An access point and a Wi-Fi driver. A connection attempt takes connect_ms. The first
   refuse_first attempts fail with a disconnection, and a later one succeeds. The address
   arrives ip_ms after the connection. The driver reports through wifi_post(). */
typedef struct {
    uint32_t connect_ms;
    uint32_t ip_ms;
    uint32_t refuse_first;
} fake_wifi_cfg_t;

void fake_wifi_start(const fake_wifi_cfg_t *cfg);
void fake_wifi_stop(void);
void fake_wifi_connect(void); /* the connect function of the stack: queues the attempt, returns */
uint32_t fake_wifi_attempts(void);

void host_assert_failed(const char *file, int line);

#endif
