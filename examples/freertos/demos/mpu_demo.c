#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "rt.h"

/* A restricted task under FreeRTOS-MPU. The worker runs unprivileged. It may touch its
   stack, one region of 32 bytes that its parameters grant, the peripherals and the queue
   that it was granted. It writes its region, sends two reports, and then writes a
   counter of the monitor, which no region grants. The memory management fault stops that
   store. The handler records the address and the instruction and resumes the worker in a
   function that suspends it. The privileged monitor keeps counting and reports. */

#define SCB_CFSR  (*(volatile uint32_t *)0xE000ED28u)
#define SCB_MMFAR (*(volatile uint32_t *)0xE000ED34u)

extern uint32_t __privileged_functions_start__[], __privileged_functions_used__[];
extern uint32_t __privileged_functions_end__[];
extern uint32_t __privileged_data_start__[], __privileged_data_used__[];
extern uint32_t __privileged_data_end__[];

static StackType_t worker_stack[256] __attribute__((aligned(1024)));
static uint32_t worker_data[8] __attribute__((aligned(32)));
static volatile uint32_t monitor_count;
static QueueHandle_t reports;
static TaskHandle_t worker;

static volatile uint32_t fault_address, fault_pc, fault_status, faults;

static void worker_parked(void)
{
    vTaskSuspend(NULL);
    for (;;) {
    }
}

/* Called by the assembly entry below with the stack frame of the faulting task. */
void mem_fault(uint32_t *frame)
{
    fault_status = SCB_CFSR & 0xFFu;
    fault_address = SCB_MMFAR;
    fault_pc = frame[6];
    faults++;
    SCB_CFSR = 0xFFu;                   /* clear the status bits by writing ones */
    frame[6] = (uint32_t)worker_parked & ~1u; /* the task resumes here */
}

__attribute__((naked)) void MemManage_Handler(void)
{
    __asm volatile("tst lr, #4\n"
                   "ite eq\n"
                   "mrseq r0, msp\n"
                   "mrsne r0, psp\n"
                   "b mem_fault\n");
}

static void worker_task(void *arg)
{
    QueueHandle_t q = arg; /* a global outside the regions of the task would fault */
    uint32_t step;
    for (uint32_t i = 0; i < 8u; i++) {
        worker_data[i] = i;
    }
    step = 1u; /* its own region: allowed */
    (void)xQueueSend(q, &step, portMAX_DELAY);
    step = 2u; /* a kernel call through the system call entry: allowed */
    (void)xQueueSend(q, &step, portMAX_DELAY);
    monitor_count = 0u; /* no region grants this address */
    step = 3u;
    (void)xQueueSend(q, &step, portMAX_DELAY);
    for (;;) {
    }
}

static void say_hex(const char *label, uint32_t v)
{
    char text[11] = "0x";
    for (int i = 0; i < 8; i++) {
        text[2 + i] = "0123456789ABCDEF"[(v >> (28 - 4 * i)) & 0xFu];
    }
    text[10] = '\0';
    rt_say_str(label, text);
}

static void monitor_task(void *arg)
{
    (void)arg;
    uint32_t step;
    rt_say_u32("kernel code in the privileged flash region, bytes",
               (uint32_t)(__privileged_functions_used__ - __privileged_functions_start__) *
                   4u);
    rt_say_u32("size of that region, bytes",
               (uint32_t)(__privileged_functions_end__ - __privileged_functions_start__) *
                   4u);
    rt_say_u32("kernel data in the privileged RAM region, bytes",
               (uint32_t)(__privileged_data_used__ - __privileged_data_start__) * 4u);
    rt_say_u32("size of that region, bytes",
               (uint32_t)(__privileged_data_end__ - __privileged_data_start__) * 4u);
    while (xQueueReceive(reports, &step, pdMS_TO_TICKS(20)) == pdTRUE) {
        rt_say_u32("worker reached step", step);
    }
    for (int i = 0; i < 1000; i++) {
        monitor_count++;
    }
    rt_say_u32("memory management faults", faults);
    say_hex("address of the access that faulted", fault_address);
    say_hex("address of monitor_count", (uint32_t)&monitor_count);
    rt_say_u32("instruction inside worker_task",
               fault_pc - ((uint32_t)worker_task & ~1u) < 0x80u);
    rt_say_u32("fault status: data access violation (bit 1)", (fault_status >> 1) & 1u);
    rt_say_u32("fault status: address valid (bit 7)", (fault_status >> 7) & 1u);
    rt_say_u32("worker suspended", eTaskGetState(worker) == eSuspended);
    rt_say_u32("monitor_count after the fault", monitor_count);
    rt_finish(0);
}

int main(void)
{
    reports = xQueueCreate(4, sizeof(uint32_t));
    TaskParameters_t worker_params = {
        .pvTaskCode = worker_task,
        .pcName = "worker",
        .usStackDepth = 256,
        .pvParameters = reports,
        .uxPriority = 2, /* no portPRIVILEGE_BIT: the task runs unprivileged */
        .puxStackBuffer = worker_stack,
        .xRegions = {{worker_data, sizeof worker_data,
                      portMPU_REGION_READ_WRITE | portMPU_REGION_EXECUTE_NEVER},
                     {0, 0, 0},
                     {0, 0, 0}},
    };
    (void)xTaskCreateRestricted(&worker_params, &worker);
    vGrantAccessToQueue(worker, reports);
    (void)xTaskCreate(monitor_task, "monitor", 256, NULL, 1 | portPRIVILEGE_BIT, NULL);
    vTaskStartScheduler();
    for (;;) {
    }
}
