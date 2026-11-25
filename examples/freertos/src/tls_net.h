#ifndef TLS_NET_H
#define TLS_NET_H

#include <stdint.h>

#include "FreeRTOS_IP.h"
#include "FreeRTOS_Sockets.h"

#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"

/* A TLS client over a socket of FreeRTOS-Plus-TCP, with the Mbed TLS settings of
   config_q/mbedtls_config_q.h. The memory comes from the heap of the kernel, the clock from the
   program, and the random numbers from a generator that is not random: see tls_net.c. */

typedef struct {
    Socket_t socket;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_x509_crt ca;
    uint32_t bytes_sent;     /* bytes written to the socket, the handshake and the data */
    uint32_t bytes_received; /* bytes read from the socket */
} tls_net_t;

/* Gives the library the heap, the clock and the generator. The clock starts at start_time_seconds,
   in seconds since 1970, and counts the time of the program from there. Call once, before the first
   context. */
void tls_net_setup(uint32_t start_time_seconds);

/* Opens the TCP connection to the address and the port, in the byte order of the network. Returns 0
   or a negative error. */
int tls_net_open(tls_net_t *tls, uint32_t ip, uint16_t port, uint32_t timeout_ms);

/* Sets up the context and runs the TLS handshake over the open connection, with the certificate
   chain checked against the authority in ca_pem and the host name. Returns 0 or a negative Mbed TLS
   error. */
int tls_net_handshake(tls_net_t *tls, const char *ca_pem, const char *host_name,
                      uint32_t timeout_ms);

/* Sends close_notify, frees the context and closes the socket. */
void tls_net_close(tls_net_t *tls);

/* The transport interface of coreMQTT, over the context in tls. Both functions return the bytes
   moved, 0 when nothing could move before the time out of the socket, or a negative error. */
int32_t tls_net_send(tls_net_t *tls, const void *data, size_t size);
int32_t tls_net_recv(tls_net_t *tls, void *data, size_t size);

/* The name of the version and of the cipher suite that were negotiated. */
const char *tls_net_version(tls_net_t *tls);
const char *tls_net_cipher(tls_net_t *tls);

#endif
