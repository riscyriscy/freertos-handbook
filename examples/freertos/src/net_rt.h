#ifndef NET_RT_H
#define NET_RT_H

#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

/* The part of the networking programs that they share: the address of the program, the start of the
   network stack, the hooks that the stack calls, and a report of what the stack costs. */

/* The gateway of the user mode network of QEMU. It answers pings and forwards datagrams and
   connections to the host. */
#define NET_GATEWAY_IP                                                                             \
    0x0202000Au /* 10.0.2.2 in the byte order of the network, read on a little endian processor */

/* Starts the stack with the address 10.0.2.15. The task waiter receives one notification when the
   network is up. */
void net_start(TaskHandle_t waiter);

/* With NET_DHCP defined: the address, mask, gateway and DNS server that DHCP gave, in the byte
   order of the network, read on a little endian processor. */
void net_address(uint32_t *ip, uint32_t *mask, uint32_t *gateway, uint32_t *dns);

/* Time of the last notification of a ping reply, in microseconds of rt_now_us(), and the number of
   replies so far. A task that sends a ping reads these. */
uint32_t net_ping_reply_count(void);
uint32_t net_ping_reply_time(void);
/* The task that receives one notification for every reply to a ping. */
void net_ping_notify(TaskHandle_t waiter);

/* Writes what the stack uses: for each task the priority, the stack words that were never used
   and the run time, then the heap and the network buffers. */
void net_report(void);

#endif
