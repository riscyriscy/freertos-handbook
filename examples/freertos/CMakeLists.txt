cmake_minimum_required(VERSION 3.25)
project(rtos_examples VERSION 0.1.0 LANGUAGES C)

# The examples of the handbook build for the Cortex-M4 of QEMU, with the toolchain file of
# the running project. They run with: ctest --preset m4  or  cmake --build --preset m4 --target run_<name>
get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
list(APPEND CMAKE_MODULE_PATH "${REPO}/cmake")
include(Firmware)

# RTOS_STACK_ANALYSIS asks the compiler for the stack use of each function and for the call graph, which
# tools/stack_depth.py reads (preset m4-stack). The code that the compiler generates does not change.
option(RTOS_STACK_ANALYSIS "Write .su and .ci files for the stack analysis" OFF)
if(RTOS_STACK_ANALYSIS)
    add_compile_options(-fstack-usage -fcallgraph-info=su)
endif()

add_library(project_warnings INTERFACE)
target_compile_options(project_warnings INTERFACE -Wall -Wextra -Wshadow -Wconversion)

# A virtual clock that follows the instructions that run, not the wall clock (32 ns for each instruction, about a 31 MHz processor): the tick count and the
# times in the output are the same in every run. The idle task does not sleep, so the run is fast.
set(CMAKE_CROSSCOMPILING_EMULATOR
    qemu-system-arm -machine mps2-an386 -nographic -icount shift=5,sleep=off
    -semihosting-config enable=on,target=native -kernel)

enable_testing()
add_subdirectory("${REPO}/platform" platform)

# The kernel: six source files, the port for Cortex-M3 and Cortex-M4 without a floating point unit,
# and the heap implementation that merges freed blocks.
set(KERNEL "${CMAKE_CURRENT_SOURCE_DIR}/FreeRTOS-Kernel")
add_library(freertos STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
# The kernel is third party code: its warnings are not ours to fix.
target_compile_options(freertos PRIVATE -w)

add_library(rt STATIC src/rt.c)
target_include_directories(rt PUBLIC src)
target_link_libraries(rt PUBLIC freertos platform PRIVATE project_warnings)

# ITMM, the Inter-Task Message Manager of Chapter 6: a message queue, event flags and a reply semaphore for each task.
add_library(itmm STATIC src/itmm.c)
target_include_directories(itmm PUBLIC src)
target_link_libraries(itmm PUBLIC freertos PRIVATE project_warnings)

# The kernel again, built with the configuration of config_x: static allocation, the trace facility,
# run time statistics and two notification indexes. The programs that need those options link
# freertos_x and rt_x instead of freertos and rt.
add_library(freertos_x STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_x PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_x" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
target_compile_options(freertos_x PRIVATE -w)

add_library(rt_x STATIC src/rt.c)
target_include_directories(rt_x PUBLIC src)
target_link_libraries(rt_x PUBLIC freertos_x platform PRIVATE project_warnings)

# The kernel a third time, with freertos_tasks_c_additions.h of config_i: the program can read the
# lists and the task control blocks (Chapter 12).
add_library(freertos_i STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_i PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_i" "${CMAKE_CURRENT_SOURCE_DIR}/src" "${KERNEL}/include"
    "${KERNEL}/portable/GCC/ARM_CM3")
target_compile_options(freertos_i PRIVATE -w)

add_library(rt_i STATIC src/rt.c)
target_include_directories(rt_i PUBLIC src)
target_link_libraries(rt_i PUBLIC freertos_i platform PRIVATE project_warnings)

# The kernel a fourth time, with the trace macros of config_t connected to src/trace.c.
add_library(trace STATIC src/trace.c)
target_include_directories(trace PUBLIC src)
target_link_libraries(trace PUBLIC platform PRIVATE project_warnings)
add_library(freertos_t STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_t PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_t" "${CMAKE_CURRENT_SOURCE_DIR}/src" "${KERNEL}/include"
    "${KERNEL}/portable/GCC/ARM_CM3")
target_compile_options(freertos_t PRIVATE -w)
target_link_libraries(trace PRIVATE freertos_t)

add_library(rt_t STATIC src/rt.c)
target_include_directories(rt_t PUBLIC src)
target_link_libraries(rt_t PUBLIC freertos_t platform trace PRIVATE project_warnings)

# The kernel a fifth time, with tickless idle (config_l).
add_library(freertos_l STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_l PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_l" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
target_compile_options(freertos_l PRIVATE -w)

add_library(rt_l STATIC src/rt.c)
target_include_directories(rt_l PUBLIC src)
target_link_libraries(rt_l PUBLIC freertos_l platform PRIVATE project_warnings)

# The kernel a sixth time, with recursive mutexes and queue sets (config_s).
add_library(freertos_s STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_s PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_s" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
target_compile_options(freertos_s PRIVATE -w)

add_library(rt_s STATIC src/rt.c)
target_include_directories(rt_s PUBLIC src)
target_link_libraries(rt_s PUBLIC freertos_s platform PRIVATE project_warnings)

# The kernel a seventh time, for the skeleton application: the idle hook, and configASSERT routed to the
# application (skeleton/FreeRTOSConfig.h). ITMM is built again against this configuration.
add_library(freertos_k STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_k PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/skeleton" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
target_compile_options(freertos_k PRIVATE -w)
# app_fault_init() turns on the trap for an unaligned access. GCC merges small stores into unaligned
# ones by default, so every library of this configuration is compiled to keep its accesses aligned.
target_compile_options(freertos_k PUBLIC -mno-unaligned-access)

add_library(rt_k STATIC src/rt.c)
target_include_directories(rt_k PUBLIC src)
target_link_libraries(rt_k PUBLIC freertos_k platform PRIVATE project_warnings)

add_library(itmm_k STATIC src/itmm.c)
target_include_directories(itmm_k PUBLIC src)
target_link_libraries(itmm_k PUBLIC freertos_k PRIVATE project_warnings)

# The kernel with another scheduling policy: no time slicing, and no preemption (config_c).
foreach(mode IN ITEMS NO_SLICING COOPERATIVE)
    string(TOLOWER ${mode} suffix)
    add_library(freertos_c_${suffix} STATIC
        "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
        "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
        "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
    target_include_directories(freertos_c_${suffix} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/config_c" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
    target_compile_definitions(freertos_c_${suffix} PUBLIC SCHED_${mode})
    target_compile_options(freertos_c_${suffix} PRIVATE -w)
    add_library(rt_c_${suffix} STATIC src/rt.c)
    target_include_directories(rt_c_${suffix} PUBLIC src)
    target_link_libraries(rt_c_${suffix} PUBLIC freertos_c_${suffix} platform PRIVATE project_warnings)
endforeach()

# The kernel with heap_2 and with heap_5, for the heap experiment of Chapter 10.
foreach(scheme 2 5)
    add_library(freertos_h${scheme} STATIC
        "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
        "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
        "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_${scheme}.c")
    target_include_directories(freertos_h${scheme} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
    target_compile_options(freertos_h${scheme} PRIVATE -w)
    add_library(rt_h${scheme} STATIC src/rt.c)
    target_include_directories(rt_h${scheme} PUBLIC src)
    target_link_libraries(rt_h${scheme} PUBLIC freertos_h${scheme} platform PRIVATE project_warnings)
endforeach()

# The kernel with six priorities (config_p), for the lock order program of Chapter 4.
add_library(freertos_p STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_p PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_p" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
target_compile_options(freertos_p PRIVATE -w)
add_library(rt_p STATIC src/rt.c)
target_include_directories(rt_p PUBLIC src)
target_link_libraries(rt_p PUBLIC freertos_p platform PRIVATE project_warnings)

# add_demo_with(<rt library> <name> <sources>...): one program, run by CTest in QEMU with a virtual clock.
function(add_demo_with rtlib name)
    add_executable(${name} ${ARGN} src/startup_rtos.c)
    target_link_libraries(${name} PRIVATE ${rtlib} firmware_link project_warnings)
    target_compile_options(${name} PRIVATE -fno-tree-loop-distribute-patterns)
    # The start-up code of these programs has more vectors than the one of the platform layer, so the
    # post build steps of firmware_finish() are written out here.
    target_link_options(${name} PRIVATE "-Wl,-Map=$<TARGET_FILE:${name}>.map")
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND arm-none-eabi-size $<TARGET_FILE:${name}> VERBATIM)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

function(add_demo_i name)
    add_demo_with(rt_i ${name} ${ARGN})
endfunction()

function(add_demo_t name)
    add_demo_with(rt_t ${name} ${ARGN})
endfunction()

function(add_demo_l name)
    add_demo_with(rt_l ${name} ${ARGN})
endfunction()

function(add_demo_s name)
    add_demo_with(rt_s ${name} ${ARGN})
endfunction()

function(add_demo name)
    add_demo_with(rt ${name} ${ARGN})
endfunction()

function(add_demo_x name)
    # The memory of the idle task and the timer task is part of each program, so that the linker keeps it.
    add_demo_with(rt_x ${name} ${ARGN} src/static_mem.c)
endfunction()

add_demo(tasks demos/tasks.c)
add_demo(queue_isr demos/queue_isr.c)
add_demo(sync demos/sync.c)
add_demo(itmm_demo demos/itmm_demo.c)
target_link_libraries(itmm_demo PRIVATE itmm)
add_demo(itmm_isr demos/itmm_isr.c)
target_link_libraries(itmm_isr PRIVATE itmm)
add_demo(crit_sections demos/crit_sections.c)
add_demo(defer_isr demos/defer_isr.c)
target_link_libraries(defer_isr PRIVATE itmm)
add_demo_x(notify_flags demos/notify_flags.c)
add_demo(queue_patterns demos/queue_patterns.c)
add_demo(heap_stats demos/heap_stats.c)
add_demo(period_miss demos/period_miss.c)
add_demo_x(cpu_load demos/cpu_load.c)
add_demo(timer_timeout demos/timer_timeout.c)
add_demo(uart_stream demos/uart_stream.c)
add_demo_x(static_alloc demos/static_alloc.c)
add_demo(stackcheck demos/stackcheck.c)
add_demo(stack_blind demos/stack_blind.c)
add_demo(inversion_semaphore demos/inversion.c)
target_compile_definitions(inversion_semaphore PRIVATE USE_MUTEX=0)
add_demo(inversion_mutex demos/inversion.c)
target_compile_definitions(inversion_mutex PRIVATE USE_MUTEX=1)
add_demo_with(rt_p lock_order demos/lock_order.c)
set_tests_properties(lock_order PROPERTIES PASS_REGULAR_EXPRESSION
    "task one got its second lock: 0.*task two got its second lock: 1")
add_demo(preempt demos/preempt.c)
add_demo(periodic demos/periodic.c)
add_demo(latency demos/latency.c)
add_demo_i(internals demos/internals.c)
add_demo(switch_cost demos/switch_cost.c)
add_demo_t(trace_demo demos/trace_demo.c)
add_demo(gateway demos/gateway.c)
add_demo(prio_layout demos/prio_layout.c)
add_demo(sleep_race demos/sleep_race.c)
set_tests_properties(sleep_race PROPERTIES PASS_REGULAR_EXPRESSION
    "flag when wfi returned: 1.*flag when wfi returned: 0")
add_demo(tickless_off demos/tickless.c)
add_demo_l(tickless_on demos/tickless.c)
add_demo_s(objects demos/objects.c)
add_demo(patterns demos/patterns.c)
# Chapter 18: a gatekeeper that answers, publish and subscribe, and a pipeline of buffers.
add_demo(gate_reply demos/gate_reply.c)
add_demo(gate_reply_unchecked demos/gate_reply.c)
target_compile_definitions(gate_reply_unchecked PRIVATE CHECK_SEQUENCE=0)
add_demo(pubsub demos/pubsub.c)
add_demo(pipeline demos/pipeline.c)
add_demo(pipeline_deep demos/pipeline.c)
target_compile_definitions(pipeline_deep PRIVATE BUFFERS=7u)
add_demo(pipeline_reuse demos/pipeline.c)
target_compile_definitions(pipeline_reuse PRIVATE REUSE_EARLY=1)
add_demo(backlog demos/backlog.c)
foreach(fault bus=1 divide=2 unaligned=3 state=4)
    string(REPLACE "=" ";" parts ${fault})
    list(GET parts 0 fname)
    list(GET parts 1 fnum)
    add_demo(faults_${fname} demos/faults.c)
    target_compile_definitions(faults_${fname} PRIVATE FAULT=${fnum})
    target_compile_options(faults_${fname} PRIVATE -g1)
endforeach()
add_demo(sched_default demos/sched.c)
add_demo_with(rt_c_no_slicing sched_no_slicing demos/sched.c)
add_demo_with(rt_c_cooperative sched_cooperative demos/sched.c)
add_demo(call_cost demos/call_cost.c)

# The skeleton application, and one program for each failure handler (APP_SELFTEST in app_config.h).
function(add_skeleton name selftest expected)
    add_demo_with(rt_k ${name} skeleton/main.c skeleton/app_tasks.c skeleton/app_hooks.c
                  skeleton/app_fault.c)
    target_link_libraries(${name} PRIVATE itmm_k)
    target_compile_definitions(${name} PRIVATE APP_SELFTEST=${selftest})
    target_compile_options(${name} PRIVATE -g1)
    if(NOT "${expected}" STREQUAL "")
        # These programs end on purpose in a failure handler, with a nonzero exit status.
        set_tests_properties(${name} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}")
    endif()
endfunction()
add_skeleton(skeleton 0 "")
add_skeleton(skeleton_malloc 1 "fatal: pvPortMalloc returned NULL")
add_skeleton(skeleton_stack 2 "fatal: stack overflow")
add_skeleton(skeleton_assert 3 "fatal: configASSERT")
add_skeleton(skeleton_fault 4 "fatal: processor fault")

# The log task: the queue, the task and the sinks, as a library, and two programs that use it.
add_library(logger STATIC src/log.c src/log_file.c src/log_cdc.c)
target_include_directories(logger PUBLIC src)
target_link_libraries(logger PUBLIC freertos platform PRIVATE project_warnings)
add_demo_with(rt log_demo demos/log_demo.c)
target_link_libraries(log_demo PRIVATE logger)
target_compile_definitions(log_demo PRIVATE LOG_DEBUG_ENABLED=1)
add_demo_with(rt log_direct demos/log_direct.c)
target_link_libraries(log_direct PRIVATE logger)
add_demo_with(rt log_file_demo demos/log_file_demo.c)
target_link_libraries(log_file_demo PRIVATE logger)
# The sink for a USB CDC port, with a model of the port, built twice: a wait of 2 ms for room in the
# transmit FIFO, and a wait without a limit.
add_demo_with(rt log_cdc_bounded demos/log_cdc_demo.c)
target_link_libraries(log_cdc_bounded PRIVATE logger)
target_compile_definitions(log_cdc_bounded PRIVATE CDC_WAIT_MS=2u)
add_demo_with(rt log_cdc_blocking demos/log_cdc_demo.c)
target_link_libraries(log_cdc_blocking PRIVATE logger)
target_compile_definitions(log_cdc_blocking PRIVATE CDC_WAIT_MS=LOG_CDC_WAIT_FOREVER)

# The kernel a sixth and a seventh time, with the idle hook on: config_w, and config_wl with tickless idle.
foreach(scheme w wl)
    add_library(freertos_${scheme} STATIC
        "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
        "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
        "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
    target_include_directories(freertos_${scheme} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/config_${scheme}" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
    target_compile_options(freertos_${scheme} PRIVATE -w)
    add_library(rt_${scheme} STATIC src/rt.c)
    target_include_directories(rt_${scheme} PUBLIC src)
    target_link_libraries(rt_${scheme} PUBLIC freertos_${scheme} platform PRIVATE project_warnings)
endforeach()

# The kernel with a tick count that starts 50 ticks below the wrap (config_o), for tick_wrap and timeout_budget.
add_library(freertos_o STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_o PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_o" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
target_compile_options(freertos_o PRIVATE -w)
add_library(rt_o STATIC src/rt.c)
target_include_directories(rt_o PUBLIC src)
target_link_libraries(rt_o PUBLIC freertos_o platform PRIVATE project_warnings)
add_demo_with(rt_o tick_wrap demos/tick_wrap.c)
add_demo_with(rt_o timeout_budget demos/timeout_budget.c)

# The kernel with thread local storage pointers and a block of C library state in every task (config_r).
add_library(freertos_r STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_r PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_r" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3")
target_compile_options(freertos_r PRIVATE -w)
# The kernel and the program must see the headers of the library that is linked. The toolchain file
# links newlib-nano, so the compile step uses --specs=nano.specs too: the structure _reent has 76
# bytes in the headers of newlib-nano and 288 bytes in the full headers.
target_compile_options(freertos_r PUBLIC --specs=nano.specs)
add_library(rt_r STATIC src/rt.c)
target_include_directories(rt_r PUBLIC src)
target_link_libraries(rt_r PUBLIC freertos_r platform PRIVATE project_warnings)
add_demo(task_delete demos/task_delete.c)
add_demo(tls_off demos/tls_demo.c)
add_demo_with(rt_r tls_on demos/tls_demo.c)

# The kernel a eighth time, with the configuration of config_n, and the network stack
# FreeRTOS-Plus-TCP with the network interface for the Ethernet controller (LAN9118) of the machine.
add_library(freertos_n STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_n PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_n" "${CMAKE_CURRENT_SOURCE_DIR}/src" "${KERNEL}/include"
    "${KERNEL}/portable/GCC/ARM_CM3")
target_compile_options(freertos_n PRIVATE -w)

set(TCP "${CMAKE_CURRENT_SOURCE_DIR}/FreeRTOS-Plus-TCP/source")
set(NIC "${TCP}/portable/NetworkInterface/MPS2_AN385")
file(GLOB TCP_SOURCES "${TCP}/*.c")
add_library(plustcp STATIC ${TCP_SOURCES}
    "${TCP}/portable/BufferManagement/BufferAllocation_2.c"
    "${NIC}/NetworkInterface.c" "${NIC}/ether_lan9118/smsc9220_eth_drv.c")
target_include_directories(plustcp PUBLIC "${TCP}/include" "${TCP}/portable/Compiler/GCC"
    "${TCP}/portable/NetworkInterface/include" "${NIC}" "${NIC}/ether_lan9118")
target_link_libraries(plustcp PUBLIC freertos_n)
target_compile_options(plustcp PRIVATE -w)

# The stack again with DHCP on (NET_DHCP), for net_dhcp.
add_library(plustcp_d STATIC ${TCP_SOURCES}
    "${TCP}/portable/BufferManagement/BufferAllocation_2.c"
    "${NIC}/NetworkInterface.c" "${NIC}/ether_lan9118/smsc9220_eth_drv.c")
target_include_directories(plustcp_d PUBLIC "${TCP}/include" "${TCP}/portable/Compiler/GCC"
    "${TCP}/portable/NetworkInterface/include" "${NIC}" "${NIC}/ether_lan9118")
target_link_libraries(plustcp_d PUBLIC freertos_n)
target_compile_definitions(plustcp_d PUBLIC NET_DHCP=1)
target_compile_options(plustcp_d PRIVATE -w)
add_library(net_rt_d STATIC src/net_rt.c)
target_include_directories(net_rt_d PUBLIC src)
target_link_libraries(net_rt_d PUBLIC plustcp_d PRIVATE rt_n project_warnings)

add_library(net_rt STATIC src/net_rt.c)
target_include_directories(net_rt PUBLIC src)
target_link_libraries(net_rt PUBLIC plustcp PRIVATE rt_n project_warnings)

# The same file with the interrupt of the controller left at priority 0, for net_irq_priority.
add_library(net_rt_irq0 STATIC src/net_rt.c)
target_include_directories(net_rt_irq0 PUBLIC src)
target_compile_definitions(net_rt_irq0 PRIVATE NET_IRQ_PRIORITY=0)
target_link_libraries(net_rt_irq0 PUBLIC plustcp PRIVATE rt_n project_warnings)

add_library(rt_n STATIC src/rt.c)
target_include_directories(rt_n PUBLIC src)
target_link_libraries(rt_n PUBLIC freertos_n platform PRIVATE project_warnings)

# The same jobs on the bare processor, without the kernel: only the platform layer and the start-up code.
add_executable(superloop demos/superloop.c src/startup_rtos.c)
target_link_libraries(superloop PRIVATE platform firmware_link project_warnings)
target_compile_options(superloop PRIVATE -fno-tree-loop-distribute-patterns)
target_link_options(superloop PRIVATE "-Wl,-Map=$<TARGET_FILE:superloop>.map")
add_custom_command(TARGET superloop POST_BUILD COMMAND arm-none-eabi-size $<TARGET_FILE:superloop> VERBATIM)
add_test(NAME superloop COMMAND superloop)
set_tests_properties(superloop PROPERTIES TIMEOUT 60)
add_executable(bare_latency demos/bare_latency.c src/startup_rtos.c)
target_link_libraries(bare_latency PRIVATE platform firmware_link project_warnings)
target_compile_options(bare_latency PRIVATE -fno-tree-loop-distribute-patterns)
target_link_options(bare_latency PRIVATE "-Wl,-Map=$<TARGET_FILE:bare_latency>.map")
add_custom_command(TARGET bare_latency POST_BUILD COMMAND arm-none-eabi-size $<TARGET_FILE:bare_latency> VERBATIM)
add_test(NAME bare_latency COMMAND bare_latency)
set_tests_properties(bare_latency PROPERTIES TIMEOUT 60)

# This program ends on purpose with the stack overflow hook, which exits with status 4.
set_tests_properties(stackcheck PROPERTIES PASS_REGULAR_EXPRESSION "stack overflow in task: hungry")

add_demo_with(rt_h2 heap_frag_2 demos/heap_frag.c)
target_compile_definitions(heap_frag_2 PRIVATE HEAP_SCHEME=2)
add_demo(heap_frag_4 demos/heap_frag.c)
target_compile_definitions(heap_frag_4 PRIVATE HEAP_SCHEME=4)
add_demo_with(rt_h5 heap_frag_5 demos/heap_frag.c)
target_compile_definitions(heap_frag_5 PRIVATE HEAP_SCHEME=5)

# The floating point examples build only for the hard float toolchain of the preset m4f. The first
# kernel uses the port for the Cortex-M4F, which saves the floating point registers of a task. The
# second uses the port of the Cortex-M3, which does not, to show what that costs.
if(CMAKE_C_FLAGS MATCHES "mfloat-abi=hard")
    foreach(variant IN ITEMS f=ARM_CM4F f3=ARM_CM3)
        string(REPLACE "=" ";" parts ${variant})
        list(GET parts 0 suffix)
        list(GET parts 1 port)
        add_library(freertos_${suffix} STATIC
            "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
            "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
            "${KERNEL}/portable/GCC/${port}/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
        target_include_directories(freertos_${suffix} PUBLIC
            "${CMAKE_CURRENT_SOURCE_DIR}" "${KERNEL}/include" "${KERNEL}/portable/GCC/${port}")
        target_compile_options(freertos_${suffix} PRIVATE -w)
        add_library(rt_${suffix} STATIC src/rt.c)
        target_include_directories(rt_${suffix} PUBLIC src)
        target_link_libraries(rt_${suffix} PUBLIC freertos_${suffix} platform PRIVATE project_warnings)
    endforeach()
    add_demo_with(rt_f fpu_check demos/fpu_check.c)
    add_demo_with(rt_f3 fpu_check_cm3 demos/fpu_check.c)
    add_demo_with(rt_f fpu_cost_off demos/fpu_cost.c)
    add_demo_with(rt_f fpu_cost_on demos/fpu_cost.c)
    target_compile_definitions(fpu_cost_on PRIVATE USE_FPU=1)
endif()

# The networking programs: QEMU adds a LAN9118 controller on its user mode network, and the programs
# have the start-up file with the vector of the Ethernet interrupt.
set(NET_RT_LIB net_rt)
function(add_net_exe name)
    add_executable(${name} ${ARGN} src/startup_net.c src/static_mem.c)
    target_link_libraries(${name} PRIVATE rt_n ${NET_RT_LIB} firmware_link project_warnings)
    target_compile_options(${name} PRIVATE -fno-tree-loop-distribute-patterns)
    target_link_options(${name} PRIVATE "-Wl,-Map=$<TARGET_FILE:${name}>.map")
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND arm-none-eabi-size $<TARGET_FILE:${name}> VERBATIM)
endfunction()

# A program that needs only the network of QEMU.
function(add_net_demo name)
    add_net_exe(${name} ${ARGN})
    add_test(NAME ${name} COMMAND qemu-system-arm -machine mps2-an386 -nographic -icount shift=5,sleep=off
        -semihosting-config enable=on,target=native -nic user,model=lan9118 -kernel $<TARGET_FILE:${name}>)
    set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

# A program that needs the server of the host: tools/net_run.sh starts the server and QEMU.
function(add_net_demo_with_server name)
    add_net_exe(${name} ${ARGN})
    add_test(NAME ${name} COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/net_run.sh $<TARGET_FILE:${name}>)
    set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

add_net_demo(net_ping demos/net_ping.c)
add_net_demo_with_server(net_sockets demos/net_sockets.c)
add_net_demo(net_starve demos/net_starve.c)
set(NET_RT_LIB net_rt_d)
add_net_demo(net_dhcp demos/net_dhcp.c)
set(NET_RT_LIB net_rt)

# net_ping with the priority of the interrupt of the controller left at 0. The kernel stops the
# program at its first check of the priority, and the test expects that.
set(NET_RT_LIB net_rt_irq0)
add_net_exe(net_irq_priority demos/net_ping.c)
set(NET_RT_LIB net_rt)
add_test(NAME net_irq_priority COMMAND qemu-system-arm -machine mps2-an386 -nographic -icount shift=5,sleep=off
    -semihosting-config enable=on,target=native -nic user,model=lan9118 -kernel $<TARGET_FILE:net_irq_priority>)
set_tests_properties(net_irq_priority PROPERTIES TIMEOUT 60 PASS_REGULAR_EXPRESSION "assert")

# MQTT over TLS: coreMQTT 5.0.2 and Mbed TLS 3.6.8 above FreeRTOS-Plus-TCP. The programs need openssl
# to make the certificates and mosquitto for the broker, and are left out when either is missing.
find_program(OPENSSL_EXE openssl)
find_program(MOSQUITTO_EXE mosquitto)
if(OPENSSL_EXE AND MOSQUITTO_EXE)
    set(MQTT_CERT_DIR "${CMAKE_CURRENT_BINARY_DIR}/mqtt_certs")
    add_custom_command(OUTPUT "${MQTT_CERT_DIR}/mqtt_certs.h"
        COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/mqtt_certs.sh" "${MQTT_CERT_DIR}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/mqtt_certs.sh" VERBATIM)
    add_custom_target(mqtt_certs DEPENDS "${MQTT_CERT_DIR}/mqtt_certs.h")

    # The kernel, the stack and the helpers once more, with the larger heap of config_q.
    add_library(freertos_q STATIC
        "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
        "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
        "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c")
    target_include_directories(freertos_q PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/config_q" "${CMAKE_CURRENT_SOURCE_DIR}/src" "${KERNEL}/include"
        "${KERNEL}/portable/GCC/ARM_CM3")
    target_compile_options(freertos_q PRIVATE -w)
    add_library(plustcp_q STATIC ${TCP_SOURCES}
        "${TCP}/portable/BufferManagement/BufferAllocation_2.c"
        "${NIC}/NetworkInterface.c" "${NIC}/ether_lan9118/smsc9220_eth_drv.c")
    target_include_directories(plustcp_q PUBLIC "${TCP}/include" "${TCP}/portable/Compiler/GCC"
        "${TCP}/portable/NetworkInterface/include" "${NIC}" "${NIC}/ether_lan9118")
    target_link_libraries(plustcp_q PUBLIC freertos_q)
    target_compile_options(plustcp_q PRIVATE -w)
    add_library(rt_q STATIC src/rt.c)
    target_include_directories(rt_q PUBLIC src)
    target_link_libraries(rt_q PUBLIC freertos_q platform PRIVATE project_warnings)
    add_library(net_rt_q STATIC src/net_rt.c)
    target_include_directories(net_rt_q PUBLIC src)
    target_link_libraries(net_rt_q PUBLIC plustcp_q PRIVATE rt_q project_warnings)

    # coreMQTT: the library, with the settings in config_q/core_mqtt_config.h.
    set(MQTT_SRC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/coreMQTT/source")
    file(GLOB MQTT_SOURCES "${MQTT_SRC}/*.c")
    add_library(coremqtt STATIC ${MQTT_SOURCES})
    target_include_directories(coremqtt PUBLIC "${MQTT_SRC}/include" "${MQTT_SRC}/interface"
        "${CMAKE_CURRENT_SOURCE_DIR}/config_q")
    target_compile_options(coremqtt PRIVATE -w)

    # Mbed TLS twice: with record buffers of 4096 bytes, and with the library default of 16384.
    set(MBED "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mbedtls")
    file(GLOB MBED_SOURCES "${MBED}/library/*.c")
    foreach(variant IN ITEMS 4k=4096 16k=16384)
        string(REPLACE "=" ";" parts ${variant})
        list(GET parts 0 suffix)
        list(GET parts 1 bytes)
        add_library(mbedtls_${suffix} STATIC ${MBED_SOURCES})
        target_include_directories(mbedtls_${suffix} PUBLIC "${MBED}/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/config_q")
        target_compile_definitions(mbedtls_${suffix} PUBLIC
            "MBEDTLS_CONFIG_FILE=\"mbedtls_config_q.h\"" TLS_BUFFER_BYTES=${bytes})
        target_compile_options(mbedtls_${suffix} PRIVATE -w)

        add_executable(mqtt_tls_${suffix} demos/mqtt_tls.c src/tls_net.c src/startup_net.c
            src/static_mem.c)
        add_dependencies(mqtt_tls_${suffix} mqtt_certs)
        target_include_directories(mqtt_tls_${suffix} PRIVATE "${MQTT_CERT_DIR}")
        target_link_libraries(mqtt_tls_${suffix} PRIVATE rt_q net_rt_q coremqtt mbedtls_${suffix}
            firmware_link_big project_warnings)
        target_compile_options(mqtt_tls_${suffix} PRIVATE -fno-tree-loop-distribute-patterns)
        target_link_options(mqtt_tls_${suffix} PRIVATE "-Wl,-Map=$<TARGET_FILE:mqtt_tls_${suffix}>.map")
        add_custom_command(TARGET mqtt_tls_${suffix} POST_BUILD
            COMMAND arm-none-eabi-size $<TARGET_FILE:mqtt_tls_${suffix}> VERBATIM)
        add_test(NAME mqtt_tls_${suffix} COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/mqtt_run.sh
            $<TARGET_FILE:mqtt_tls_${suffix}> "${MQTT_CERT_DIR}")
        set_tests_properties(mqtt_tls_${suffix} PROPERTIES TIMEOUT 120 RESOURCE_LOCK mqtt_broker)
    endforeach()
endif()

# The idle hook that sleeps: with the tick running and with tickless idle.
function(add_idle_demo name rtlib mode)
    add_demo_with(${rtlib} ${name} demos/idle_sleep.c)
    target_compile_definitions(${name} PRIVATE IDLE_MODE=${mode})
endfunction()

add_idle_demo(idle_spin rt_w 0)
add_idle_demo(idle_wfi rt_w 1)
add_idle_demo(idle_wfe rt_w 2)
add_idle_demo(idle_tickless_spin rt_wl 0)
add_idle_demo(idle_tickless_wfi rt_wl 1)

# The interrupt priorities of the kernel: the bits of the controller, PendSV and SysTick, BASEPRI,
# and the priority grouping PRIGROUP. The last part ends in the assertion of the port on purpose.
add_demo(irq_priority demos/irq_priority.c)
set_tests_properties(irq_priority PROPERTIES PASS_REGULAR_EXPRESSION
    "PRIGROUP 6, group bit 7: neither ran.*assertion failed at line: 819")

# Every task stops for a shutdown, and for a change of the clock: the system task asks and the tasks answer.
add_demo(shutdown_sync demos/shutdown_sync.c)
add_demo(shutdown_late demos/shutdown_sync.c)
target_compile_definitions(shutdown_late PRIVATE COMMS_MS=300u)
add_demo(clock_boost demos/clock_boost.c)
add_demo(clock_unsynced demos/clock_boost.c)
target_compile_definitions(clock_unsynced PRIVATE COORDINATE=0)

# Blocks of fixed size that tasks share, taken from a pool and given back, with no malloc and no free.
add_demo(pool_cost demos/pool_cost.c src/block_pool.c)
foreach(blocks 3 2 1)
    add_demo(pool_share_${blocks} demos/pool_share.c src/block_pool.c)
    target_compile_definitions(pool_share_${blocks} PRIVATE POOL_BLOCKS=${blocks}u)
endforeach()
add_demo(ring_spsc demos/ring_spsc.c)

# The kernel with the configuration of config_c2 and the CMSIS-RTOS2 layer of CMSIS-FreeRTOS
# (Chapter 2). third_party/cmsis holds the files of CMSIS_6 and CMSIS-FreeRTOS that it needs.
set(CMSIS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cmsis")
add_library(freertos_c2 STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3/port.c" "${KERNEL}/portable/MemMang/heap_4.c"
    "${CMSIS}/FreeRTOS/Source/cmsis_os2.c" "${CMSIS}/RTOS2/Source/os_systick.c"
    config_c2/system_mps2.c)
target_include_directories(freertos_c2 PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_c2" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3"
    "${CMSIS}/FreeRTOS/Include" "${CMSIS}/RTOS2/Include" "${CMSIS}/Core/Include")
target_compile_options(freertos_c2 PRIVATE -w)
# _RTE_ makes the CMSIS files read RTE_Components.h, which names the device header.
target_compile_definitions(freertos_c2 PUBLIC _RTE_)
add_library(rt_c2 STATIC src/rt.c)
target_include_directories(rt_c2 PUBLIC src)
target_link_libraries(rt_c2 PUBLIC freertos_c2 platform PRIVATE project_warnings)
add_demo_with(rt_c2 os2_demo demos/os2_demo.c)

# The kernel with the port ARM_CM3_MPU and the MPU wrappers of version 2 (Chapter 22), and the
# memory map of config_mpu/link_mpu.ld, which places the code and the data of the kernel in
# regions that only privileged code may use.
add_library(freertos_mpu STATIC
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c"
    "${KERNEL}/portable/GCC/ARM_CM3_MPU/port.c"
    "${KERNEL}/portable/GCC/ARM_CM3_MPU/mpu_wrappers_v2_asm.c"
    "${KERNEL}/portable/Common/mpu_wrappers_v2.c" "${KERNEL}/portable/MemMang/heap_4.c")
target_include_directories(freertos_mpu PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config_mpu" "${KERNEL}/include" "${KERNEL}/portable/GCC/ARM_CM3_MPU")
target_compile_options(freertos_mpu PRIVATE -w)
add_library(rt_mpu STATIC src/rt.c)
target_include_directories(rt_mpu PUBLIC src)
target_link_libraries(rt_mpu PUBLIC freertos_mpu platform PRIVATE project_warnings)
add_executable(mpu_demo demos/mpu_demo.c src/startup_rtos.c)
target_link_libraries(mpu_demo PRIVATE rt_mpu project_warnings)
target_compile_options(mpu_demo PRIVATE -fno-tree-loop-distribute-patterns)
target_link_options(mpu_demo PRIVATE -T${CMAKE_CURRENT_SOURCE_DIR}/config_mpu/link_mpu.ld
    "-Wl,-Map=$<TARGET_FILE:mpu_demo>.map")
set_property(TARGET mpu_demo APPEND PROPERTY LINK_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/config_mpu/link_mpu.ld)
add_custom_command(TARGET mpu_demo POST_BUILD COMMAND arm-none-eabi-size $<TARGET_FILE:mpu_demo> VERBATIM)
add_test(NAME mpu_demo COMMAND mpu_demo)
set_tests_properties(mpu_demo PROPERTIES TIMEOUT 60)

# The SMP example (Chapter 3): the kernel with the port ARM_CM33_NTZ on the two Cortex-M33 cores
# of the QEMU machine mps2-an521. Every file is compiled for the Cortex-M33 here, including rt.c
# and the semihosting code of the platform layer.
add_executable(smp_demo smp/smp_demo.c smp/smp_platform.c smp/startup_an521.c src/rt.c
    "${REPO}/platform/arm-m4/platform_semihost.c"
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c" "${KERNEL}/portable/MemMang/heap_4.c"
    "${KERNEL}/portable/GCC/ARM_CM33_NTZ/non_secure/port.c"
    "${KERNEL}/portable/GCC/ARM_CM33_NTZ/non_secure/portasm.c")
target_include_directories(smp_demo PRIVATE smp src "${REPO}/platform/include" "${KERNEL}/include"
    "${KERNEL}/portable/GCC/ARM_CM33_NTZ/non_secure")
target_compile_options(smp_demo PRIVATE -mcpu=cortex-m33 -fno-tree-loop-distribute-patterns)
set_source_files_properties(
    "${KERNEL}/tasks.c" "${KERNEL}/queue.c" "${KERNEL}/list.c" "${KERNEL}/timers.c"
    "${KERNEL}/event_groups.c" "${KERNEL}/stream_buffer.c" "${KERNEL}/portable/MemMang/heap_4.c"
    "${KERNEL}/portable/GCC/ARM_CM33_NTZ/non_secure/port.c"
    "${KERNEL}/portable/GCC/ARM_CM33_NTZ/non_secure/portasm.c"
    TARGET_DIRECTORY smp_demo PROPERTIES COMPILE_OPTIONS -w)
target_link_options(smp_demo PRIVATE -mcpu=cortex-m33 -T${CMAKE_CURRENT_SOURCE_DIR}/smp/link_an521.ld
    "-Wl,-Map=$<TARGET_FILE:smp_demo>.map")
set_property(TARGET smp_demo APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/smp/link_an521.ld)
add_custom_command(TARGET smp_demo POST_BUILD COMMAND arm-none-eabi-size $<TARGET_FILE:smp_demo> VERBATIM)
add_test(NAME smp_demo COMMAND qemu-system-arm -machine mps2-an521 -nographic -icount shift=5,sleep=off
    -semihosting-config enable=on,target=native -kernel $<TARGET_FILE:smp_demo>)
set_tests_properties(smp_demo PROPERTIES TIMEOUT 60)

# Chapter 24: JSON messages with coreJSON 3.3.1 and snprintf.
set(COREJSON "${CMAKE_CURRENT_SOURCE_DIR}/third_party/coreJSON/source")
add_demo(json_msg demos/json_msg.c "${COREJSON}/core_json.c")
target_include_directories(json_msg PRIVATE "${COREJSON}/include")
