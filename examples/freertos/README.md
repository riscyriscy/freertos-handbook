# examples/freertos

The programs, the kernel and the scripts of "The Embedded FreeRTOS Handbook". Build and run from this directory with
the presets `m4`, `m4f` and `m4-stack`, as the README of the repository shows.

| Path | Contents |
|---|---|
| `demos/` | One C file for each program, or for a family of programs that the build file makes from one source with a symbol. The book names the chapter of each in Appendix A |
| `src/` | The helper library `rt` (output, interrupt set up, assertion and hooks), the message manager ITMM, the log task and its sinks, the trace buffer, the start-up file with the three kernel exceptions, and the static memory of the idle task and the timer task |
| `FreeRTOSConfig.h` | The base configuration. The directories `config_c`, `config_i`, `config_l`, `config_n`, `config_o`, `config_r`, `config_s`, `config_t`, `config_w`, `config_wl` and `config_x` hold the variants of Appendix B, and each includes the base file |
| `FreeRTOS-Kernel/` | The part of the kernel that the examples build: the six core files, the ports ARM_CM3, ARM_CM4F and POSIX, and the memory managers heap_1 to heap_5 |
| `FreeRTOS-Plus-TCP/` | The network stack of Chapter 24 with the network interface for the LAN9118 of the QEMU machine, the buffer managers and the headers |
| `tools/` | `net_run.sh` and `net_server.py` (a networking program against a server on the host), `rta.py` (response times), `stack_depth.py` (stack depth from the call graph), `trace_run.sh` and `trace_decode.py` (the trace), `heap_sizes.sh` (code size of the memory managers) and `static_check.sh` |
| `host/` | The tests of ITMM on the host with the POSIX port: configuration, harness, tests and `build.sh` |
| `skeleton/` | A skeleton application: three tasks, ITMM, the handlers of the kernel and of the processor faults, and `app_config.h` with every priority, stack size and name |
| `crash/` | The bootloader and application with a crash record that survives a reset |
| `CMakeLists.txt`, `CMakePresets.json` | The build. One function makes a program from a kernel library, and each variant of the kernel has a library of its own |
