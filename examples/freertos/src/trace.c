#include "trace.h"

#include "FreeRTOS.h"
#include "task.h"

#include "platform.h"

/* Timer 0 of the MPS2 board counts down at the 25 MHz of the processor clock. */
#define TIMER_CTRL   (*(volatile uint32_t *)0x40000000u)
#define TIMER_VALUE  (*(volatile uint32_t *)0x40000004u)
#define TIMER_RELOAD (*(volatile uint32_t *)0x40000008u)
#define NAMES        8u

struct record {
    uint32_t time;
    uint32_t kind;
    uint32_t id;
};

static struct record records[TRACE_RECORDS];
static uint32_t head;
static volatile uint32_t stopped;

static struct {
    uint32_t id;
    char name[12];
} names[NAMES];
static uint32_t name_count;

/* Cycles since the first record. The timer runs free, so the value is right with
   interrupts masked and with the scheduler suspended, when the tick count stands still. */
static uint32_t clock_cycles(void)
{
    if ((TIMER_CTRL & 1u) == 0u) {
        TIMER_RELOAD = 0xFFFFFFFFu;
        TIMER_VALUE = 0xFFFFFFFFu;
        TIMER_CTRL = 1u;
    }
    return 0xFFFFFFFFu - TIMER_VALUE;
}

void trace_event(uint32_t kind, uint32_t id)
{
    uint32_t primask;
    __asm volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask)::"memory");
    if (stopped == 0u) {
        struct record *r = &records[head % TRACE_RECORDS];
        r->time = clock_cycles();
        r->kind = kind;
        r->id = id;
        head++;
    }
    __asm volatile("msr primask, %0" ::"r"(primask) : "memory");
}

void trace_name(uint32_t id, const char *name)
{
    if (name_count >= NAMES) {
        return;
    }
    names[name_count].id = id;
    unsigned i = 0;
    for (; name[i] != '\0' && i < sizeof names[0].name - 1u; i++) {
        names[name_count].name[i] = name[i];
    }
    names[name_count].name[i] = '\0';
    name_count++;
}

void trace_reset(void)
{
    head = 0;
    stopped = 0;
}

void trace_stop(void)
{
    stopped = 1;
}

uint32_t trace_count(void)
{
    return head < TRACE_RECORDS ? head : TRACE_RECORDS;
}

static void put_hex(char *out, uint32_t value, unsigned digits)
{
    static const char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < digits; i++) {
        out[i] = hex[(value >> (4 * (digits - 1u - i))) & 0xFu];
    }
}

void trace_dump(void)
{
    char line[40];
    for (uint32_t n = 0; n < name_count; n++) {
        unsigned p = 0;
        line[p++] = 'N';
        line[p++] = ' ';
        put_hex(line + p, names[n].id, 8);
        p += 8u;
        line[p++] = ' ';
        for (const char *s = names[n].name; *s != '\0'; s++) {
            line[p++] = *s;
        }
        line[p] = '\0';
        plat_puts(line);
    }
    uint32_t count = trace_count();
    uint32_t first = head - count;
    for (uint32_t n = 0; n < count; n++) {
        const struct record *r = &records[(first + n) % TRACE_RECORDS];
        unsigned p = 0;
        line[p++] = 'E';
        line[p++] = ' ';
        put_hex(line + p, r->time, 8);
        p += 8u;
        line[p++] = ' ';
        put_hex(line + p, r->kind, 2);
        p += 2u;
        line[p++] = ' ';
        put_hex(line + p, r->id, 8);
        p += 8u;
        line[p] = '\0';
        plat_puts(line);
    }
}
