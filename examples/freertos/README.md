# examples/freertos

The programs, the kernel and the scripts of "The Embedded FreeRTOS Handbook". Build and run from this directory with
the presets `m4`, `m4f` and `m4-stack`, as the README of the repository shows.

| Path | Contents |
|---|---|
| `demos/` | One C file for each program, or for a family of programs that the build file makes from one source with a symbol. The book names the chapter of each in Appendix A |
| `src/` | The helper library `rt` (output, interrupt set up, assertion and hooks), the message manager ITMM, the log task and its sinks, the radio stack of Chapter 25 (`radio_hci`, `radio_host`, `radio_wifi`), the trace buffer, the start-up file with the three kernel exceptions, and the static memory of the idle task and the timer task |
| `FreeRTOSConfig.h` | The base configuration. The directories `config_c`, `config_c2`, `config_i`, `config_l`, `config_mpu`, `config_n`, `config_o`, `config_p`, `config_r`, `config_s`, `config_t`, `config_w`, `config_wl` and `config_x` hold the variants of Appendix B, and each includes the base file |
| `FreeRTOS-Kernel/` | The part of the kernel that the examples build: the six core files, the ports ARM_CM3, ARM_CM4F, ARM_CM3_MPU with `portable/Common/mpu_wrappers_v2.c`, ARM_CM33_NTZ and POSIX, and the memory managers heap_1 to heap_5 |
| `smp/` | The program with two cores of Chapter 3 for the machine `mps2-an521`: configuration, start-up file with a vector table for each core, linker script and the platform functions of the SMP port |
| `third_party/cmsis/` | The files of CMSIS_6 v6.1.0 and CMSIS-FreeRTOS (commit 6173e92) that the CMSIS-RTOS2 layer of Chapter 2 needs, with their licences and `VERSIONS.txt` |
| `third_party/mbedtls/`, `third_party/coreMQTT/`, `third_party/littlefs/` | Mbed TLS 3.6.8, coreMQTT 5.0.2 and littlefs 2.11.3, copied unchanged with their licences and a `VERSION.txt`. Chapter 24 uses the first two and Chapter 27 the third |
| `third_party/coreJSON/` | coreJSON 3.3.1, copied unchanged with its licence and a `VERSION.txt`, for `demos/json_msg.c` of Chapter 24 |
| `FreeRTOS-Plus-TCP/` | The network stack of Chapter 24 with the network interface for the LAN9118 of the QEMU machine, the buffer managers and the headers |
| `tools/` | `net_run.sh` and `net_server.py` (a networking program against a server on the host), `mqtt_certs.sh` and `mqtt_run.sh` (the certificates and the broker of the MQTT over TLS programs), `rta.py` (response times), `stack_depth.py` (stack depth from the call graph), `trace_run.sh` and `trace_decode.py` (the trace), `heap_sizes.sh` (code size of the memory managers), `ring_asm.sh` (machine code of the ring buffer for two cores), `static_check.sh` and `static_analysis.sh` (cppcheck, its MISRA C addon and clang-tidy over ITMM, the block pool and the ring) |
| `host/` | The tests of ITMM and of the log task on the host with the POSIX port: configuration, harness, tests and `build.sh`, and the power cut test of littlefs, `lfs_cut.c`, which `lfs_run.sh` builds and runs. The radio code of Chapter 25 has its files here too: `radio_fake.c` (the fake Bluetooth controller and Wi-Fi chip), `radio_test.c`, the programs `hci_credits.c`, `acl_flow.c` and `wifi_events.c`, and `radio_run.sh`, which builds them, runs the tests and runs each program in both of its modes |
| `skeleton/` | A skeleton application: three tasks, ITMM, the handlers of the kernel and of the processor faults, and `app_config.h` with every priority, stack size and name |
| `crash/` | The bootloader and application with a crash record that survives a reset |
| `CMakeLists.txt`, `CMakePresets.json` | The build. One function makes a program from a kernel library, and each variant of the kernel has a library of its own |
