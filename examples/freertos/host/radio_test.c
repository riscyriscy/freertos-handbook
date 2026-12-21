#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "radio_fake.h"
#include "radio_hci.h"
#include "radio_host.h"
#include "radio_wifi.h"
#include "test.h"

/* Tests of the radio code of Chapter 25 on the host: the H4 parser, the command and buffer
   credits of the host stack against the fake controller, and the event path of the Wi-Fi stack
   against the fake access point. A test that must fail without a rule (a host that ignores the
   credits loses commands and packets, a handler that sleeps loses events) runs the code without
   the rule and checks that the loss shows. */

unsigned test_failures;
unsigned test_checks;

void test_finish(void)
{
    printf("%u checks, %u failures\n", test_checks, test_failures);
    exit(test_failures == 0u ? 0 : 1);
}

static void feed_all(hci_h4_t *p, const uint8_t *bytes, unsigned n, unsigned *packets)
{
    for (unsigned i = 0; i < n; i++) {
        if (hci_h4_feed(p, bytes[i])) {
            (*packets)++;
        }
    }
}

static void test_opcodes(void)
{
    CHECK(HCI_OP_RESET == 0x0C03u);
    CHECK(HCI_OP_READ_BD_ADDR == 0x1009u);
    CHECK(HCI_OP_LE_READ_BUF_SIZE == 0x2002u);
    CHECK(HCI_OP_LE_SET_ADV_ENABLE == 0x200Au);
    uint8_t pkt[8];
    CHECK(hci_cmd_build(pkt, HCI_OP_RESET, NULL, 0) == 4u);
    CHECK(pkt[0] == 0x01u && pkt[1] == 0x03u && pkt[2] == 0x0Cu && pkt[3] == 0u);
    const uint8_t on = 1u;
    CHECK(hci_cmd_build(pkt, HCI_OP_LE_SET_ADV_ENABLE, &on, 1) == 5u);
    CHECK(pkt[1] == 0x0Au && pkt[2] == 0x20u && pkt[3] == 1u && pkt[4] == 1u);
}

static void test_parser_whole_and_split(void)
{
    static const uint8_t stream[] = {
        0x04, 0x0E, 0x04, 0x01, 0x03, 0x0C, 0x00,       /* Command Complete for Reset */
        0x04, 0x13, 0x05, 0x01, 0x40, 0x00, 0x02, 0x00, /* Number Of Completed Packets: 2 */
        0x02, 0x40, 0x00, 0x03, 0x00, 0xAA, 0xBB, 0xCC, /* ACL data, 3 bytes */
    };
    hci_h4_t p;
    memset(&p, 0, sizeof p);
    unsigned packets = 0;
    feed_all(&p, stream, sizeof stream, &packets);
    CHECK(packets == 3u);
    CHECK(p.errors == 0u);

    /* The same stream in pieces of every size from 1 to 7 bytes gives the same packets. */
    for (unsigned piece = 1; piece <= 7; piece++) {
        memset(&p, 0, sizeof p);
        packets = 0;
        for (unsigned at = 0; at < sizeof stream; at += piece) {
            unsigned n = (sizeof stream - at < piece) ? (unsigned)sizeof stream - at : piece;
            feed_all(&p, &stream[at], n, &packets);
        }
        CHECK(packets == 3u);
    }

    /* A packet with no parameters is complete at the end of its header. */
    static const uint8_t empty[] = {0x04, 0x05, 0x00};
    memset(&p, 0, sizeof p);
    packets = 0;
    feed_all(&p, empty, sizeof empty, &packets);
    CHECK(packets == 1u && p.have == 3u);
}

static void test_parser_errors(void)
{
    hci_h4_t p;
    memset(&p, 0, sizeof p);
    unsigned packets = 0;
    static const uint8_t noise[] = {0xFF, 0x00, 0x04, 0x13, 0x05, 0x01, 0x40, 0x00, 0x01, 0x00};
    feed_all(&p, noise, sizeof noise, &packets);
    CHECK(packets == 1u); /* the bytes before the packet indicator were skipped */
    CHECK(p.errors == 2u);

    /* An ACL packet that claims 400 bytes does not fit the buffer: the parser drops it. */
    memset(&p, 0, sizeof p);
    packets = 0;
    static const uint8_t huge[] = {0x02, 0x40, 0x00, 0x90, 0x01};
    feed_all(&p, huge, sizeof huge, &packets);
    CHECK(packets == 0u && p.errors == 1u);
}

static void test_backoff(void)
{
    static const uint32_t want[] = {100, 200, 400, 800, 1600, 1600, 1600};
    for (uint32_t i = 0; i < sizeof want / sizeof want[0]; i++) {
        CHECK(wifi_backoff_ms(i) == want[i]);
    }
    CHECK(wifi_backoff_ms(0xFFFFFFFFu) == 1600u);
}

/* ---- the Bluetooth link ---- */

static StreamBufferHandle_t to_ctrl;
static StreamBufferHandle_t to_host;

static void link_up(hci_mode_t mode, const fake_ctrl_cfg_t *cfg)
{
    to_ctrl = xStreamBufferCreate(256, 1);
    to_host = xStreamBufferCreate(256, 1);
    fake_ctrl_start(cfg, to_ctrl, to_host);
    hci_host_start(mode, to_ctrl, to_host);
}

static void link_down(void)
{
    hci_host_stop();
    fake_ctrl_stop();
    vStreamBufferDelete(to_ctrl);
    vStreamBufferDelete(to_host);
}

static void test_command_results(void)
{
    fake_ctrl_cfg_t cfg = {.cmd_ms = 2, .conn_ms = 1000, .per_event = 2, .acl_slots = 3};
    link_up(HCI_CREDITS, &cfg);
    uint8_t ret[HCI_PARAM_MAX];
    uint8_t n = 0;
    CHECK(hci_host_command(HCI_OP_READ_BD_ADDR, NULL, 0, ret, &n, pdMS_TO_TICKS(100)) == 0);
    CHECK(n == 6u && ret[0] == 0x66u && ret[5] == 0x11u);
    CHECK(hci_host_command(HCI_OP_LE_READ_BUF_SIZE, NULL, 0, ret, &n, pdMS_TO_TICKS(100)) == 0);
    CHECK(n == 3u && ret[0] == 27u && ret[2] == 3u);
    CHECK(hci_host_command(0x1234u, NULL, 0, ret, &n, pdMS_TO_TICKS(100)) == 1); /* unknown */
    CHECK(hci_host_command(HCI_OP_RESET, NULL, 1, NULL, NULL, 0) == HCI_ERR_ARG);
    link_down();
}

static SemaphoreHandle_t helpers_done;
static volatile unsigned helper_ok;

static void command_helper(void *arg)
{
    (void)arg;
    for (unsigned i = 0; i < 3u; i++) {
        if (hci_host_command(HCI_OP_READ_BD_ADDR, NULL, 0, NULL, NULL, pdMS_TO_TICKS(100)) == 0) {
            helper_ok++;
        }
    }
    (void)xSemaphoreGive(helpers_done);
    vTaskDelete(NULL);
}

static void run_helpers(void)
{
    helper_ok = 0;
    helpers_done = xSemaphoreCreateCounting(3, 0);
    for (unsigned i = 0; i < 3u; i++) {
        (void)xTaskCreate(command_helper, "helper", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    }
    for (unsigned i = 0; i < 3u; i++) {
        (void)xSemaphoreTake(helpers_done, portMAX_DELAY);
    }
    vSemaphoreDelete(helpers_done);
}

static void test_commands_follow_credits(void)
{
    fake_ctrl_cfg_t cfg = {.cmd_ms = 5, .conn_ms = 1000, .per_event = 2, .acl_slots = 3};
    link_up(HCI_CREDITS, &cfg);
    run_helpers();
    fake_ctrl_stats_t c;
    hci_stats_t h;
    fake_ctrl_get_stats(&c);
    hci_host_get_stats(&h);
    CHECK(helper_ok == 9u);
    CHECK(c.cmds_dropped == 0u && c.cmds_seen == 9u);
    CHECK(h.commands_completed == 9u && h.commands_timed_out == 0u);
    link_down();
}

static void test_commands_without_credits_are_lost(void)
{
    fake_ctrl_cfg_t cfg = {.cmd_ms = 5, .conn_ms = 1000, .per_event = 2, .acl_slots = 3};
    link_up(HCI_NO_CREDITS, &cfg);
    run_helpers();
    fake_ctrl_stats_t c;
    fake_ctrl_get_stats(&c);
    CHECK(c.cmds_dropped > 0u);
    CHECK(helper_ok < 9u);
    link_down();
}

static void send_packets(unsigned count)
{
    uint8_t payload[27] = {0};
    for (unsigned seq = 0; seq < count; seq++) {
        payload[0] = (uint8_t)seq;
        payload[1] = 0u;
        CHECK(hci_host_acl_send(0x40u, payload, sizeof payload, pdMS_TO_TICKS(1000)) == 0);
    }
}

static void test_acl_follows_credits(void)
{
    fake_ctrl_cfg_t cfg = {.cmd_ms = 1, .conn_ms = 10, .per_event = 2, .acl_slots = 3};
    link_up(HCI_CREDITS, &cfg);
    uint8_t ret[HCI_PARAM_MAX];
    uint8_t n = 0;
    CHECK(hci_host_command(HCI_OP_LE_READ_BUF_SIZE, NULL, 0, ret, &n, pdMS_TO_TICKS(100)) == 0);
    hci_host_acl_credits(ret[2]);
    send_packets(14);
    vTaskDelay(pdMS_TO_TICKS(40));
    fake_ctrl_stats_t c;
    hci_stats_t h;
    fake_ctrl_get_stats(&c);
    hci_host_get_stats(&h);
    CHECK(c.acl_seen == 14u && c.acl_air == 14u);
    CHECK(c.acl_overflow == 0u && c.out_of_order == 0u);
    CHECK(h.acl_returned == 14u);
    CHECK(h.acl_credit_waits > 0u); /* the sender was held back by the credits */
    for (unsigned i = 0; i < 14u; i++) {
        CHECK(c.air_seq[i] == i);
    }
    link_down();
}

static void test_acl_without_credits_overflows(void)
{
    fake_ctrl_cfg_t cfg = {.cmd_ms = 1, .conn_ms = 10, .per_event = 2, .acl_slots = 3};
    link_up(HCI_NO_CREDITS, &cfg);
    send_packets(14);
    vTaskDelay(pdMS_TO_TICKS(60));
    fake_ctrl_stats_t c;
    fake_ctrl_get_stats(&c);
    CHECK(c.acl_seen == 14u);
    CHECK(c.acl_overflow > 0u);
    CHECK(c.acl_air + c.acl_overflow == 14u);
    link_down();
}

static void test_acl_send_times_out_without_credit(void)
{
    fake_ctrl_cfg_t cfg = {.cmd_ms = 1, .conn_ms = 1000, .per_event = 2, .acl_slots = 1};
    link_up(HCI_CREDITS, &cfg);
    hci_host_acl_credits(1);
    uint8_t payload[4] = {0};
    CHECK(hci_host_acl_send(0x40u, payload, sizeof payload, pdMS_TO_TICKS(50)) == 0);
    CHECK(hci_host_acl_send(0x40u, payload, sizeof payload, pdMS_TO_TICKS(50)) == HCI_ERR_TIMEOUT);
    link_down();
}

/* ---- the Wi-Fi event path ---- */

static volatile bool ticker_stop;

static void ticker(void *arg)
{
    (void)arg;
    while (!ticker_stop) {
        (void)wifi_post(WIFI_EVT_USER, 0u);
        vTaskDelay(pdMS_TO_TICKS(25));
    }
    vTaskDelete(NULL);
}

static void run_wifi(wifi_handler_t handler, wifi_stats_t *out, bool *got_ip)
{
    fake_wifi_cfg_t cfg = {.connect_ms = 30, .ip_ms = 40, .refuse_first = 4};
    fake_wifi_start(&cfg);
    wifi_stack_start(handler, fake_wifi_connect);
    ticker_stop = false;
    (void)xTaskCreate(ticker, "ticker", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    EventBits_t bits =
        xEventGroupWaitBits(wifi_bits(), WIFI_BIT_GOT_IP, pdFALSE, pdTRUE, pdMS_TO_TICKS(10000));
    *got_ip = (bits & WIFI_BIT_GOT_IP) != 0u;
    vTaskDelay(pdMS_TO_TICKS(100));
    ticker_stop = true;
    vTaskDelay(pdMS_TO_TICKS(30));
    wifi_get_stats(out);
    wifi_stack_stop();
    fake_wifi_stop();
}

static void test_wifi_deferred_handler(void)
{
    wifi_stats_t s;
    bool got_ip;
    run_wifi(WIFI_HANDLER_DEFERRED, &s, &got_ip);
    CHECK(got_ip);
    CHECK(s.attempts == 5u);
    CHECK(s.dropped == 0u);
    CHECK(s.user_latency_max_ms < 20u);
    /* Waits between the starts of the attempts: the back-off plus the 30 ms of the attempt. */
    static const uint32_t gap[] = {130, 230, 430, 830};
    for (unsigned i = 1; i < 5u; i++) {
        uint32_t d = s.attempt_ms[i] - s.attempt_ms[i - 1u];
        CHECK(d >= gap[i - 1u] && d < gap[i - 1u] + 30u);
    }
}

static void test_wifi_blocking_handler_loses_events(void)
{
    wifi_stats_t s;
    bool got_ip;
    run_wifi(WIFI_HANDLER_BLOCKING, &s, &got_ip);
    CHECK(got_ip);
    CHECK(s.attempts == 5u);
    CHECK(s.dropped > 0u);
    CHECK(s.user_latency_max_ms >= 700u);
}

static void main_task(void *arg)
{
    (void)arg;
    RUN(test_opcodes);
    RUN(test_parser_whole_and_split);
    RUN(test_parser_errors);
    RUN(test_backoff);
    RUN(test_command_results);
    RUN(test_commands_follow_credits);
    RUN(test_commands_without_credits_are_lost);
    RUN(test_acl_follows_credits);
    RUN(test_acl_without_credits_overflows);
    RUN(test_acl_send_times_out_without_credit);
    RUN(test_wifi_deferred_handler);
    RUN(test_wifi_blocking_handler_loses_events);
    test_finish();
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    (void)xTaskCreate(main_task, "main", configMINIMAL_STACK_SIZE, NULL, 1, NULL);
    vTaskStartScheduler();
    return 2;
}
