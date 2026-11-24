#include "FreeRTOS.h"
#include "event_groups.h"
#include "task.h"

#include "rt.h"

/* A job of 2.5 million cycles runs at 25 MHz and then at 100 MHz. Before the clock
   changes, every task that owns a device stops it and says so. After the change
   each task writes the registers of its device for the new clock. The emulator
   cannot change its clock, so the clock is a variable that the devices of the
   program read, and a device is wrong when its registers were written for another
   clock. COORDINATE 0 changes the clock without waiting for the tasks. */

#ifndef COORDINATE
#define COORDINATE 1
#endif
#ifndef CHANGE_AT_MS
#define CHANGE_AT_MS 3u
#endif

#define NORMAL_HZ  25000000u
#define RAISED_HZ  100000000u
#define BAUD       115200u
#define SAMPLE_US  10000u
#define JOB_CYCLES 2500000u
#define BIT_GO     (1u << 7)

static volatile uint32_t clock_hz = NORMAL_HZ;
static volatile uint32_t uart_divisor;
static volatile uint32_t timer_reload;
static uint32_t uart_frames, uart_bad, samples, samples_bad;

static uint32_t timer_period_us(void)
{
    return (uint32_t)((uint64_t)timer_reload * 1000000u / clock_hz);
}

static void uart_configure(void)
{
    uart_divisor = clock_hz / BAUD;
}

static void uart_work(void)
{
    for (unsigned i = 0; i < 16; i++) {
        uint32_t hz = clock_hz;
        rt_busy_us((uint32_t)(10ull * uart_divisor * 1000000u / hz));
        uart_frames++;
        if (hz != clock_hz || uart_divisor != hz / BAUD) {
            uart_bad++;
        }
    }
}

static void timer_configure(void)
{
    timer_reload = SAMPLE_US * (clock_hz / 1000000u);
}

static void timer_work(void)
{
    for (unsigned i = 0; i < 4; i++) {
        rt_busy_us(500);
        samples++;
        if (timer_period_us() != SAMPLE_US) {
            samples_bad++;
        }
    }
}

typedef struct {
    const char *name;
    uint32_t bit;
    uint32_t period_ms;
    void (*configure)(void);
    void (*work)(void);
    TaskHandle_t handle;
} device_t;

static device_t devices[] = {
    {"uart", 1u << 0, 8u, uart_configure, uart_work, NULL},
    {"sampler", 1u << 1, 10u, timer_configure, timer_work, NULL},
};
#define DEVICES  (sizeof devices / sizeof devices[0])
#define ALL_STOPPED 0x3u
#define ALL_RUNNING 0x300u

static EventGroupHandle_t state;
static TaskHandle_t system_handle;
static TaskHandle_t compress_handle;

static void device_task(void *arg)
{
    device_t *d = arg;
    for (;;) {
        if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(d->period_ms)) != 0u) {
            (void)xEventGroupSetBits(state, d->bit);
            (void)xEventGroupWaitBits(state, BIT_GO, pdFALSE, pdFALSE,
                                      portMAX_DELAY);
            d->configure();
            (void)xEventGroupSetBits(state, d->bit << 8);
        } else {
            d->work();
        }
    }
}

static void compress_task(void *arg)
{
    (void)arg;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        rt_busy_us((uint32_t)((uint64_t)JOB_CYCLES * 1000000u / clock_hz));
        (void)xTaskNotifyGive(system_handle);
    }
}

static uint32_t ms_since(TickType_t start)
{
    return (uint32_t)(xTaskGetTickCount() - start) * 1000u / configTICK_RATE_HZ;
}

static uint32_t run_job(void)
{
    TickType_t start = xTaskGetTickCount();
    (void)xTaskNotifyGive(compress_handle);
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    return ms_since(start);
}

static void change_clock(uint32_t hz)
{
    TickType_t start = xTaskGetTickCount();
    (void)xEventGroupClearBits(state, BIT_GO | ALL_STOPPED | ALL_RUNNING);
    for (unsigned i = 0; i < DEVICES; i++) {
        (void)xTaskNotifyGive(devices[i].handle);
    }
#if COORDINATE
    EventBits_t got =
        xEventGroupWaitBits(state, ALL_STOPPED, pdTRUE, pdTRUE, pdMS_TO_TICKS(50));
    if (got != ALL_STOPPED) {
        rt_say("a task did not stop, the clock stays");
        (void)xEventGroupSetBits(state, BIT_GO);
        return;
    }
#endif
    clock_hz = hz;
    rt_say_u32("clock in Hz", hz);
    rt_say_u32("SysTick reload that a chip needs for it",
               hz / configTICK_RATE_HZ - 1u);
    (void)xEventGroupSetBits(state, BIT_GO);
#if COORDINATE
    (void)xEventGroupWaitBits(state, ALL_RUNNING, pdTRUE, pdTRUE,
                              pdMS_TO_TICKS(50));
#endif
    rt_say_u32("milliseconds that the change took", ms_since(start));
}

static void show(const char *when)
{
    rt_say_str("state", when);
    rt_say_u32("  baud rate of the UART", clock_hz / uart_divisor);
    rt_say_u32("  period of the sample timer, microseconds", timer_period_us());
}

static void system_task(void *arg)
{
    (void)arg;
    show("normal clock");
    rt_say_u32("job at the normal clock, milliseconds", run_job());
    vTaskDelay(pdMS_TO_TICKS(CHANGE_AT_MS));
    TickType_t start = xTaskGetTickCount();
    change_clock(RAISED_HZ);
    show("raised clock");
    rt_say_u32("job at the raised clock, milliseconds", run_job());
    change_clock(NORMAL_HZ);
    rt_say_u32("raise, job and return, milliseconds", ms_since(start));
    vTaskDelay(pdMS_TO_TICKS(30));
    show("normal clock again");
    rt_say_u32("UART frames", uart_frames);
    rt_say_u32("UART frames at the wrong rate", uart_bad);
    rt_say_u32("samples", samples);
    rt_say_u32("samples at the wrong period", samples_bad);
    rt_finish(0);
}

int main(void)
{
    state = xEventGroupCreate();
    for (unsigned i = 0; i < DEVICES; i++) {
        devices[i].configure();
        (void)xTaskCreate(device_task, devices[i].name, configMINIMAL_STACK_SIZE,
                          &devices[i], 2, &devices[i].handle);
    }
    (void)xTaskCreate(compress_task, "compress", configMINIMAL_STACK_SIZE, NULL, 1,
                      &compress_handle);
    (void)xTaskCreate(system_task, "system", configMINIMAL_STACK_SIZE, NULL, 3,
                      &system_handle);
    vTaskStartScheduler();
    for (;;) {
    }
}
