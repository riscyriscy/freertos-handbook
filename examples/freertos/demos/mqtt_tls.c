#include <stdint.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "core_mqtt.h"

#include "mqtt_certs.h"
#include "net_rt.h"
#include "rt.h"
#include "tls_net.h"

/* An MQTT client over TLS. coreMQTT runs above Mbed TLS, and Mbed TLS runs above a socket of
   FreeRTOS-Plus-TCP. The broker is mosquitto on the host (tools/mqtt_run.sh), behind the user mode
   network of QEMU at 10.0.2.2 port 8883. The program connects, subscribes to a topic, publishes
   five messages with QoS 1 to the same topic, waits for each to come back, and disconnects. At each
   step it reports the free heap and the lowest free heap so far, and at the end the stack that the
   task used. */

#define BROKER_PORT 8883u
#define TOPIC       "handbook/echo"
#define MESSAGES    5u
#define RECORDS     4u

struct NetworkContext {
    tls_net_t *tls;
};

static tls_net_t tls;
static NetworkContext_t network = {&tls};
static MQTTContext_t mqtt;
static uint8_t mqtt_buffer[512];
static MQTTPubAckInfo_t outgoing[RECORDS], incoming[RECORDS];
static uint8_t ack_properties[32];

static volatile uint32_t received;
static volatile uint32_t received_at;
static volatile uint32_t received_bytes;

static uint32_t clock_ms(void)
{
    return rt_now_us() / 1000u;
}

static int32_t transport_send(NetworkContext_t *context, const void *data, size_t size)
{
    return tls_net_send(context->tls, data, size);
}

static int32_t transport_recv(NetworkContext_t *context, void *data, size_t size)
{
    return tls_net_recv(context->tls, data, size);
}

/* Called by the library for every packet that it has processed. Only a PUBLISH matters here. */
static bool on_event(MQTTContext_t *context, MQTTPacketInfo_t *packet, MQTTDeserializedInfo_t *info,
                     MQTTSuccessFailReasonCode_t *reason, MQTTPropBuilder_t *send_properties,
                     MQTTPropBuilder_t *get_properties)
{
    (void)context;
    (void)reason;
    (void)send_properties;
    (void)get_properties;
    if ((packet->type & 0xF0u) == MQTT_PACKET_TYPE_PUBLISH && info->pPublishInfo != NULL) {
        received_bytes = (uint32_t)info->pPublishInfo->payloadLength;
        received_at = rt_now_us();
        received++;
    }
    return true;
}

static void heap_line(const char *when)
{
    char label[48];
    unsigned n = 0;
    while (when[n] != '\0' && n < 30u) {
        label[n] = when[n];
        n++;
    }
    label[n] = '\0';
    rt_say_str("heap, at", label);
    rt_say_u32("  free bytes now", (uint32_t)xPortGetFreeHeapSize());
    rt_say_u32("  free bytes, the lowest so far", (uint32_t)xPortGetMinimumEverFreeHeapSize());
}

static int fail(const char *what, int code)
{
    rt_say_str("failed", what);
    rt_say_u32("  minus the code, the library error when it is above 0x1000",
               (uint32_t)(code < 0 ? -code : code));
    return 1;
}

static int run(void)
{
    TransportInterface_t transport = {transport_recv, transport_send, NULL, &network};
    MQTTFixedBuffer_t fixed = {mqtt_buffer, sizeof mqtt_buffer};
    uint32_t start;
    int rc;

    heap_line("the network is up");
    tls_net_setup(MQTT_CERT_START_TIME);

    start = rt_now_us();
    rc = tls_net_open(&tls, NET_GATEWAY_IP, BROKER_PORT, 5000u);
    if (rc != 0) {
        return fail("TCP connect", rc);
    }
    rt_say_u32("TCP connect, microseconds", rt_now_us() - start);
    heap_line("the TCP connection is open");

    uint32_t run_before = ulTaskGetRunTimeCounter(xTaskGetCurrentTaskHandle());
    start = rt_now_us();
    rc = tls_net_handshake(&tls, mqtt_ca_pem, "broker.test", 20000u);
    if (rc != 0) {
        return fail("TLS handshake", rc);
    }
    rt_say_str("TLS version", tls_net_version(&tls));
    rt_say_str("cipher suite", tls_net_cipher(&tls));
    rt_say_u32("TLS handshake, microseconds", rt_now_us() - start);
    rt_say_u32("  of which this task ran, microseconds",
               ulTaskGetRunTimeCounter(xTaskGetCurrentTaskHandle()) - run_before);
    rt_say_u32("  bytes sent", tls.bytes_sent);
    rt_say_u32("  bytes received", tls.bytes_received);
    rt_say_u32("  stack words never used, so far", (uint32_t)uxTaskGetStackHighWaterMark(NULL));
    heap_line("the handshake is done");

    if (MQTT_Init(&mqtt, &transport, clock_ms, on_event, &fixed) != MQTTSuccess ||
        MQTT_InitStatefulQoS(&mqtt, outgoing, RECORDS, incoming, RECORDS, ack_properties,
                             sizeof ack_properties) != MQTTSuccess) {
        return fail("MQTT_Init", 0);
    }
    MQTTConnectInfo_t connect = {0};
    connect.cleanSession = true;
    connect.keepAliveSeconds = 60u;
    connect.pClientIdentifier = "freertos-handbook";
    connect.clientIdentifierLength = (uint16_t)strlen(connect.pClientIdentifier);
    bool session_present = false;
    start = rt_now_us();
    MQTTStatus_t status = MQTT_Connect(&mqtt, &connect, NULL, 5000u, &session_present, NULL, NULL);
    if (status != MQTTSuccess) {
        return fail("MQTT_Connect", (int)status);
    }
    rt_say_u32("MQTT CONNECT to CONNACK, microseconds", rt_now_us() - start);

    MQTTSubscribeInfo_t subscription = {0};
    subscription.qos = MQTTQoS1;
    subscription.pTopicFilter = TOPIC;
    subscription.topicFilterLength = (uint16_t)strlen(TOPIC);
    start = rt_now_us();
    status = MQTT_Subscribe(&mqtt, &subscription, 1u, MQTT_GetPacketId(&mqtt), NULL);
    for (uint32_t i = 0; status == MQTTSuccess && i < 20u; i++) {
        status = MQTT_ProcessLoop(&mqtt);
    }
    if (status != MQTTSuccess) {
        return fail("MQTT_Subscribe", (int)status);
    }
    rt_say_u32("SUBSCRIBE and wait, microseconds", rt_now_us() - start);
    heap_line("the client is subscribed");

    for (uint32_t i = 1; i <= MESSAGES; i++) {
        static const char text[] = "message of 32 bytes, number 0000";
        char payload[sizeof text];
        (void)memcpy(payload, text, sizeof text);
        payload[sizeof text - 5u] = (char)('0' + (i / 1000u) % 10u);
        payload[sizeof text - 4u] = (char)('0' + (i / 100u) % 10u);
        payload[sizeof text - 3u] = (char)('0' + (i / 10u) % 10u);
        payload[sizeof text - 2u] = (char)('0' + i % 10u);
        MQTTPublishInfo_t publish = {0};
        publish.qos = MQTTQoS1;
        publish.pTopicName = TOPIC;
        publish.topicNameLength = (uint16_t)strlen(TOPIC);
        publish.pPayload = payload;
        publish.payloadLength = sizeof payload - 1u;
        uint32_t before = received;
        start = rt_now_us();
        status = MQTT_Publish(&mqtt, &publish, MQTT_GetPacketId(&mqtt), NULL);
        for (uint32_t k = 0; status == MQTTSuccess && received == before && k < 100u; k++) {
            status = MQTT_ProcessLoop(&mqtt);
        }
        if (status != MQTTSuccess || received == before) {
            return fail("publish and receive", (int)status);
        }
        rt_say_u32("message, round trip in microseconds", received_at - start);
    }
    rt_say_u32("messages sent and received back", received);
    rt_say_u32("  payload bytes of the last", received_bytes);
    rt_say_u32("  bytes sent in all", tls.bytes_sent);
    rt_say_u32("  bytes received in all", tls.bytes_received);
    heap_line("the messages are done");

    (void)MQTT_Disconnect(&mqtt, NULL, NULL);
    tls_net_close(&tls);
    heap_line("the connection is closed");
    vTaskDelay(pdMS_TO_TICKS(3000));
    heap_line("3 seconds after the close");
    rt_say_u32("stack words never used, at the end", (uint32_t)uxTaskGetStackHighWaterMark(NULL));
    return 0;
}

static void app_task(void *arg)
{
    (void)arg;
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
    rt_say("network up");
    int failed = run();
    net_report();
    rt_finish(failed);
}

int main(void)
{
    TaskHandle_t app;
    (void)xTaskCreate(app_task, "app", 3072, NULL, 1, &app);
    net_start(app);
    vTaskStartScheduler();
    for (;;) {
    }
}
