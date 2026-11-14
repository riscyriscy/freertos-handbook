#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "rt.h"

/* The same allocation pattern run against heap_2, heap_4 and heap_5 (the programs heap_frag_2,
   heap_frag_4 and heap_frag_5). The pattern keeps 48 blocks of 32 to 800 bytes alive and replaces a
   random one 3000 times. A pseudo random generator with a fixed seed makes every run, and every
   heap, see the same requests. After the churn the program frees everything that it holds except
   one block in four, and asks the heap for the largest block that it can still give. */

#define SLOTS      48u
#define ROUNDS     3000u
#define MIN_BYTES  32u
#define SIZE_RANGE 769u

static volatile uint32_t failures;
static void *slot[SLOTS];
static uint32_t seed = 12345u;

void vApplicationMallocFailedHook(void)
{
    failures++;
}

static uint32_t next_random(void)
{
    seed = seed * 1664525u + 1013904223u;
    return seed >> 8;
}

/* The largest request that pvPortMalloc grants, found by halving the interval. */
static uint32_t largest_block(void)
{
    uint32_t low = 0;
    uint32_t high = (uint32_t)xPortGetFreeHeapSize() + 16u;
    while (high - low > 8u) {
        uint32_t mid = (low + high) / 2u;
        void *p = pvPortMalloc(mid);
        if (p != NULL) {
            vPortFree(p);
            low = mid;
        } else {
            high = mid;
        }
    }
    return low;
}

static void churn(void *arg)
{
    (void)arg;
    for (uint32_t i = 0; i < ROUNDS; i++) {
        uint32_t n = next_random() % SLOTS;
        if (slot[n] != NULL) {
            vPortFree(slot[n]);
        }
        slot[n] = pvPortMalloc(MIN_BYTES + next_random() % SIZE_RANGE);
    }
    rt_say_u32("free bytes after the churn", (uint32_t)xPortGetFreeHeapSize());
    rt_say_u32("allocations that failed during the churn", failures);
    rt_say_u32("largest block while 48 blocks are held", largest_block());

    for (uint32_t n = 0; n < SLOTS; n++) {
        if (n % 4u != 0u && slot[n] != NULL) {
            vPortFree(slot[n]);
            slot[n] = NULL;
        }
    }
    rt_say_u32("free bytes with 12 blocks held", (uint32_t)xPortGetFreeHeapSize());
    rt_say_u32("largest block with 12 blocks held", largest_block());
#if HEAP_SCHEME != 2
    /* heap_2 has no call for the lowest free size. */
    rt_say_u32("lowest free bytes ever", (uint32_t)xPortGetMinimumEverFreeHeapSize());
#endif
    rt_finish(0);
}

#if HEAP_SCHEME == 5
/* heap_5 starts with no memory at all. The regions must be listed with rising addresses and the
   list ends with a zero entry. The two banks stand for two areas of RAM with a gap between them,
   and the structure fixes their order in memory. */
static struct {
    uint8_t bank_a[16384];
    uint8_t gap[1024];
    uint8_t bank_b[16384];
} ram __attribute__((aligned(8)));
#endif

int main(void)
{
#if HEAP_SCHEME == 5
    static const HeapRegion_t regions[] = {
        {ram.bank_a, sizeof ram.bank_a},
        {ram.bank_b, sizeof ram.bank_b},
        {NULL, 0},
    };
    vPortDefineHeapRegions(regions);
#endif
    (void)xTaskCreate(churn, "churn", configMINIMAL_STACK_SIZE * 2, NULL, 2, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
