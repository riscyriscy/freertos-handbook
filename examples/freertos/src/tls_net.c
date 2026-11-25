#include "tls_net.h"

#include <string.h>
#include <time.h>

#include "FreeRTOS.h"
#include "task.h"

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/platform.h"
#include "mbedtls/platform_time.h"

#include "rt.h"

/* Errors of the socket, which the library does not define because it has no network layer here. */
#define TLS_NET_ERR_SOCKET  (-0x7001)
#define TLS_NET_ERR_CONNECT (-0x7002)
#define TLS_NET_ERR_IO      (-0x7003)

static uint32_t start_time; /* seconds since 1970 at the start of the program */
static mbedtls_entropy_context entropy;
static mbedtls_ctr_drbg_context drbg;

static void *tls_calloc(size_t n, size_t size)
{
    size_t bytes = n * size;
    void *p = pvPortMalloc(bytes);
    if (p != NULL) {
        (void)memset(p, 0, bytes);
    }
    return p;
}

static void tls_free(void *p)
{
    vPortFree(p);
}

static mbedtls_time_t tls_time(mbedtls_time_t *out)
{
    mbedtls_time_t now = (mbedtls_time_t)start_time + (mbedtls_time_t)(rt_now_us() / 1000000u);
    if (out != NULL) {
        *out = now;
    }
    return now;
}

mbedtls_ms_time_t mbedtls_ms_time(void)
{
    return (mbedtls_ms_time_t)rt_now_us() / 1000;
}

/* The date of a count of seconds since 1970, with the civil calendar of days from the epoch. */
struct tm *mbedtls_platform_gmtime_r(const mbedtls_time_t *tt, struct tm *tm_buf)
{
    int64_t t = (int64_t)*tt;
    int64_t days = t / 86400, secs = t % 86400;
    if (secs < 0) {
        secs += 86400;
        days--;
    }
    int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    int64_t doe = z - era * 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int64_t mp = (5 * doy + 2) / 153;
    int64_t d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    int64_t y = yoe + era * 400 + (m <= 2 ? 1 : 0);
    (void)memset(tm_buf, 0, sizeof *tm_buf);
    tm_buf->tm_year = (int)(y - 1900);
    tm_buf->tm_mon = (int)(m - 1);
    tm_buf->tm_mday = (int)d;
    tm_buf->tm_hour = (int)(secs / 3600);
    tm_buf->tm_min = (int)(secs % 3600 / 60);
    tm_buf->tm_sec = (int)(secs % 60);
    return tm_buf;
}

/* The source of entropy of the library. The machine has no generator of random numbers, so this one
   repeats the same sequence at every start. A product must read a hardware generator here. */
int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
    static uint32_t state = 0x2545F491u;
    (void)data;
    for (size_t i = 0; i < len; i++) {
        state = state * 1664525u + 1013904223u;
        output[i] = (unsigned char)(state >> 24);
    }
    *olen = len;
    return 0;
}

void tls_net_setup(uint32_t start_time_seconds)
{
    start_time = start_time_seconds;
    (void)mbedtls_platform_set_calloc_free(tls_calloc, tls_free);
    (void)mbedtls_platform_set_time(tls_time);
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    (void)mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
                                (const unsigned char *)"rtos", 4);
}

static int bio_send(void *ctx, const unsigned char *buf, size_t len)
{
    tls_net_t *tls = ctx;
    BaseType_t n = FreeRTOS_send(tls->socket, buf, len, 0);
    if (n > 0) {
        tls->bytes_sent += (uint32_t)n;
        return (int)n;
    }
    return n == 0 ? MBEDTLS_ERR_SSL_WANT_WRITE : TLS_NET_ERR_IO;
}

static int bio_recv(void *ctx, unsigned char *buf, size_t len)
{
    tls_net_t *tls = ctx;
    BaseType_t n = FreeRTOS_recv(tls->socket, buf, len, 0);
    if (n > 0) {
        tls->bytes_received += (uint32_t)n;
        return (int)n;
    }
    return n == 0 || n == -pdFREERTOS_ERRNO_EAGAIN ? MBEDTLS_ERR_SSL_WANT_READ : TLS_NET_ERR_IO;
}

int tls_net_open(tls_net_t *tls, uint32_t ip, uint16_t port, uint32_t timeout_ms)
{
    struct freertos_sockaddr to;
    TickType_t wait = pdMS_TO_TICKS(timeout_ms);
    (void)memset(tls, 0, sizeof *tls);
    tls->socket = FreeRTOS_socket(FREERTOS_AF_INET4, FREERTOS_SOCK_STREAM, FREERTOS_IPPROTO_TCP);
    if (tls->socket == FREERTOS_INVALID_SOCKET) {
        return TLS_NET_ERR_SOCKET;
    }
    (void)FreeRTOS_setsockopt(tls->socket, 0, FREERTOS_SO_RCVTIMEO, &wait, sizeof wait);
    (void)FreeRTOS_setsockopt(tls->socket, 0, FREERTOS_SO_SNDTIMEO, &wait, sizeof wait);
    (void)memset(&to, 0, sizeof to);
    to.sin_len = (uint8_t)sizeof to;
    to.sin_family = FREERTOS_AF_INET4;
    to.sin_port = FreeRTOS_htons(port);
    to.sin_address.ulIP_IPv4 = ip;
    if (FreeRTOS_connect(tls->socket, &to, sizeof to) != 0) {
        return TLS_NET_ERR_CONNECT;
    }
    /* From here on a read waits 50 ms at most, so that the loop of coreMQTT does not spin. */
    wait = pdMS_TO_TICKS(50u);
    (void)FreeRTOS_setsockopt(tls->socket, 0, FREERTOS_SO_RCVTIMEO, &wait, sizeof wait);
    return 0;
}

int tls_net_handshake(tls_net_t *tls, const char *ca_pem, const char *host_name,
                      uint32_t timeout_ms)
{
    mbedtls_ssl_init(&tls->ssl);
    mbedtls_ssl_config_init(&tls->conf);
    mbedtls_x509_crt_init(&tls->ca);
    int rc = mbedtls_x509_crt_parse(&tls->ca, (const unsigned char *)ca_pem, strlen(ca_pem) + 1u);
    if (rc == 0) {
        rc = mbedtls_ssl_config_defaults(&tls->conf, MBEDTLS_SSL_IS_CLIENT,
                                         MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    }
    if (rc != 0) {
        return rc;
    }
    mbedtls_ssl_conf_authmode(&tls->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&tls->conf, &tls->ca, NULL);
    mbedtls_ssl_conf_rng(&tls->conf, mbedtls_ctr_drbg_random, &drbg);
    rc = mbedtls_ssl_setup(&tls->ssl, &tls->conf);
    if (rc == 0) {
        rc = mbedtls_ssl_set_hostname(&tls->ssl, host_name);
    }
    if (rc != 0) {
        return rc;
    }
    mbedtls_ssl_set_bio(&tls->ssl, tls, bio_send, bio_recv, NULL);
    uint32_t start = rt_now_us();
    do {
        rc = mbedtls_ssl_handshake(&tls->ssl);
    } while ((rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) &&
             (rt_now_us() - start) / 1000u < timeout_ms);
    return rc;
}

void tls_net_close(tls_net_t *tls)
{
    (void)mbedtls_ssl_close_notify(&tls->ssl);
    mbedtls_ssl_free(&tls->ssl);
    mbedtls_ssl_config_free(&tls->conf);
    mbedtls_x509_crt_free(&tls->ca);
    (void)FreeRTOS_shutdown(tls->socket, FREERTOS_SHUT_RDWR);
    (void)FreeRTOS_closesocket(tls->socket);
}

int32_t tls_net_send(tls_net_t *tls, const void *data, size_t size)
{
    int rc = mbedtls_ssl_write(&tls->ssl, data, size);
    if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) {
        return 0;
    }
    return rc;
}

int32_t tls_net_recv(tls_net_t *tls, void *data, size_t size)
{
    int rc = mbedtls_ssl_read(&tls->ssl, data, size);
    if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) {
        return 0;
    }
    return rc;
}

const char *tls_net_version(tls_net_t *tls)
{
    return mbedtls_ssl_get_version(&tls->ssl);
}

const char *tls_net_cipher(tls_net_t *tls)
{
    return mbedtls_ssl_get_ciphersuite(&tls->ssl);
}
