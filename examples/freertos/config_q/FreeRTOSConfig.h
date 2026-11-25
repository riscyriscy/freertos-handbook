#ifndef FREERTOS_CONFIG_Q_H
#define FREERTOS_CONFIG_Q_H

/* The configuration of the MQTT over TLS program: the configuration of the networking programs
   (config_n) with a heap of 160 KB, because the TLS library keeps its buffers, its certificates and
   the state of the handshake there. The program is linked for 512 KB of RAM (platform/arm-m4/
   link_q.ld). */

#include "../config_n/FreeRTOSConfig.h"

#undef configTOTAL_HEAP_SIZE
#define configTOTAL_HEAP_SIZE ((size_t)(160 * 1024))

#endif
