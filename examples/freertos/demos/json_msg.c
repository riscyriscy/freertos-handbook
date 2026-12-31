#include "FreeRTOS.h"
#include "message_buffer.h"
#include "task.h"

#include <stdio.h>
#include <string.h>

#include "core_json.h"
#include "rt.h"

/* JSON in and out. A command arrives as one message of a message buffer. coreJSON checks it and
   finds the two values that the program needs, without a copy and without the heap. The reply is
   written with snprintf into a fixed buffer. */

#define COMMAND_BYTES 96u
#define PERIOD_MIN_MS 10u
#define PERIOD_MAX_MS 10000u

typedef enum { CMD_OK, CMD_NOT_JSON, CMD_UNKNOWN, CMD_NO_VALUE, CMD_BAD_VALUE } command_result_t;

static const char *const result_text[] = {"accepted", "not a complete JSON text", "unknown command",
                                          "period_ms is missing",
                                          "period_ms is not a whole number from 10 to 10000"};

static MessageBufferHandle_t commands;

/* The length of the text, or -1 when it does not fit in the buffer. The device name goes in
   as it is, so it must hold no quote, no backslash and no control character. */
static int build_status(char *out, size_t size, const char *device, uint32_t period_ms)
{
    int n = snprintf(out, size, "{\"device\":\"%s\",\"period_ms\":%lu}", device,
                     (unsigned long)period_ms);
    return (n < 0 || (size_t)n >= size) ? -1 : n;
}

/* Digits only: a sign, a fraction or an exponent is refused, and the value cannot overflow. */
static int to_period(const char *text, size_t len, uint32_t *value)
{
    uint32_t n = 0;
    for (size_t i = 0; i < len; i++) {
        if (text[i] < '0' || text[i] > '9') {
            return 0;
        }
        n = n * 10u + (uint32_t)(text[i] - '0');
        if (n > PERIOD_MAX_MS) {
            return 0;
        }
    }
    if (n < PERIOD_MIN_MS) {
        return 0;
    }
    *value = n;
    return 1;
}

static command_result_t parse_command(const char *json, size_t len, uint32_t *period_ms)
{
    const char *value = NULL;
    size_t value_len = 0;
    JSONTypes_t type = JSONInvalid;

    if (JSON_Validate(json, len) != JSONSuccess) {
        return CMD_NOT_JSON;
    }
    if (JSON_SearchConst(json, len, "cmd", 3, &value, &value_len, &type) != JSONSuccess ||
        type != JSONString || value_len != 10u || memcmp(value, "set_period", 10) != 0) {
        return CMD_UNKNOWN;
    }
    if (JSON_SearchConst(json, len, "period_ms", 9, &value, &value_len, &type) != JSONSuccess) {
        return CMD_NO_VALUE;
    }
    if (type != JSONNumber || !to_period(value, value_len, period_ms)) {
        return CMD_BAD_VALUE;
    }
    return CMD_OK;
}

static void command_task(void *arg)
{
    (void)arg;
    static char command[COMMAND_BYTES + 1u];
    static char reply[64];
    uint32_t period_ms = 1000;

    for (;;) {
        size_t len = xMessageBufferReceive(commands, command, COMMAND_BYTES, pdMS_TO_TICKS(100));
        if (len == 0u) {
            break;
        }
        command[len] = '\0'; /* for the output line: coreJSON takes the length */
        rt_say_str("rx", command);
        command_result_t result = parse_command(command, len, &period_ms);
        rt_say_str("  result", result_text[result]);
        if (result == CMD_OK && build_status(reply, sizeof reply, "node7", period_ms) > 0) {
            rt_say_str("tx", reply);
        }
    }

    char small[24];
    int n = build_status(small, sizeof small, "node7", period_ms);
    rt_say_str("24 byte buffer", n < 0 ? "the reply does not fit" : small);

    n = build_status(reply, sizeof reply, "pump \"A\"", period_ms);
    rt_say_str("device name with quotes", reply);
    rt_say_str("  result", n > 0 && JSON_Validate(reply, (size_t)n) == JSONSuccess
                               ? "valid JSON"
                               : "not valid JSON");

    rt_say_u32("stack words never used", uxTaskGetStackHighWaterMark(NULL));
    rt_finish(0);
}

static void sender_task(void *arg)
{
    (void)arg;
    static const char *const input[] = {
        "{\"cmd\":\"set_period\",\"period_ms\":250}",
        "{\"cmd\":\"set_period\",\"period_ms\":2",
        "{\"cmd\":\"set_period\",\"period_ms\":\"fast\"}",
        "{\"cmd\":\"set_period\",\"period_ms\":99999999999}",
        "{\"cmd\":\"reboot\"}",
    };
    for (size_t i = 0; i < sizeof input / sizeof input[0]; i++) {
        /* The terminating zero stays behind: the message has its own length. */
        (void)xMessageBufferSend(commands, input[i], strlen(input[i]), portMAX_DELAY);
    }
    vTaskDelete(NULL);
}

int main(void)
{
    commands = xMessageBufferCreate(128);
    configASSERT(commands != NULL);
    (void)xTaskCreate(command_task, "command", 512, NULL, 2, NULL);
    (void)xTaskCreate(sender_task, "sender", configMINIMAL_STACK_SIZE * 2, NULL, 1, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
