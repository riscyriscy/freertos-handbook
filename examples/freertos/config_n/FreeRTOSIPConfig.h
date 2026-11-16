#ifndef FREERTOS_IP_CONFIG_H
#define FREERTOS_IP_CONFIG_H

/* The configuration of FreeRTOS-Plus-TCP for the networking programs: IPv4 only, a fixed address
   (an address from DHCP when NET_DHCP is defined), ICMP and UDP and TCP, and 12 network buffers
   that the buffer manager takes from the heap. */

#define ipconfigBYTE_ORDER pdFREERTOS_LITTLE_ENDIAN
#define ipconfigUSE_IPv4   1
#define ipconfigUSE_IPv6   0
#ifdef NET_DHCP
/* The program that asks for an address (net_dhcp). */
#define ipconfigUSE_DHCP      1
#define ipconfigUSE_DHCP_HOOK 0
#define ipconfigUSE_DNS       0
#else
#define ipconfigUSE_DHCP 0
#define ipconfigUSE_DNS  0
#endif
#define ipconfigUSE_TCP                 1
#define ipconfigUSE_NETWORK_EVENT_HOOK  1
#define ipconfigSUPPORT_OUTGOING_PINGS  1
#define ipconfigREPLY_TO_INCOMING_PINGS 1

#define ipconfigIP_TASK_PRIORITY               (configMAX_PRIORITIES - 2)
#define ipconfigIP_TASK_STACK_SIZE_WORDS       (configMINIMAL_STACK_SIZE * 4)
#define ipconfigEVENT_QUEUE_LENGTH             (ipconfigNUM_NETWORK_BUFFER_DESCRIPTORS + 5)
#define ipconfigNUM_NETWORK_BUFFER_DESCRIPTORS 12
#define ipconfigNETWORK_MTU                    1500
#define ipconfigTCP_MSS                        1460
#define ipconfigTCP_RX_BUFFER_LENGTH           (4 * ipconfigTCP_MSS)
#define ipconfigTCP_TX_BUFFER_LENGTH           (4 * ipconfigTCP_MSS)
#define ipconfigUSE_TCP_WIN                    1
#define ipconfigUSE_LLMNR                      0
#define ipconfigUSE_NBNS                       0
#define ipconfigZERO_COPY_RX_DRIVER            0
#define ipconfigZERO_COPY_TX_DRIVER            0

#endif
