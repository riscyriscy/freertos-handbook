# freertos-handbook: companion code for The Embedded FreeRTOS Handbook

Source code of the examples of "The Embedded FreeRTOS Handbook" (C. Paul Gordon, Embedded Think, November 2026).
Every listing in the book is a file of this repository or a range of lines of one, and every output in the book is
what the program printed in a run of this repository.

The programs run on the Cortex-M4 of the QEMU machine `mps2-an386`, and `smp_demo` on the two Cortex-M33 cores of the machine `mps2-an521`, with a virtual clock that follows the
instructions that execute, so the numbers are the same in every run. The exceptions are the timing of `net_sockets`, which talks to a server on the host, and the radio programs of Chapter 25, which run on the build machine and read its clock, so their times can differ by a millisecond or two. The kernel is FreeRTOS V11.3.3, in the
subset that the examples build. The host tests of Chapter 20 run on the build machine with the POSIX port.

## Quick start

```
git clone https://github.com/riscyriscy/freertos-handbook
cd freertos-handbook/examples/freertos
cmake --preset m4
cmake --build --preset m4
ctest --preset m4                 # 87 programs in QEMU
```

The four floating point programs of Chapter 13 need the hard float toolchain file and have their own preset:
`cmake --preset m4f`, `cmake --build --preset m4f` and `ctest --preset m4f`. The preset `m4-stack` builds the
programs with the files that `tools/stack_depth.py` reads. The host tests run with
`bash host/build.sh`, the power cut test of littlefs with `bash host/lfs_run.sh`, and the radio tests and programs of Chapter 25 with `bash host/radio_run.sh`. The two MQTT over TLS programs need `mosquitto` and `openssl` on the host, and the build leaves them out when either is missing. `tools/static_check.sh` checks the format and the warnings of every C and Python file. `tools/static_analysis.sh` runs cppcheck with its MISRA C addon and clang-tidy over the ITMM, block pool and ring code (Appendix E).

The tools and versions that checked the examples are in appendix E of the book: arm-none-eabi-gcc 13.2.1,
QEMU 8.2.2, CMake 3.28.3, Ninja 1.11.1, gcc 13.3.0, clang-format 18.1.3, Python 3.13 and Ruff 0.16.9.

## Layout

| Path | Contents |
|---|---|
| `examples/freertos/` | The programs, the kernel, the configurations, the helper library and the scripts of the book. See its README |
| `examples/freertos/crash/` | The bootloader and the application of the crash record (Chapter 23) |
| `examples/freertos/skeleton/` | The skeleton of an application with three tasks, its handlers and `app_config.h` (Chapter 26) |
| `examples/freertos/src/radio_*`, `examples/freertos/host/radio_*` | The HCI parser, the host stack with command and buffer credits, the Wi-Fi event task and the fake chips of Chapter 25, with the tests and the programs `hci_credits.c`, `acl_flow.c` and `wifi_events.c` |
| `examples/freertos/FreeRTOS-Plus-TCP/` | The network stack of Chapter 24, version 4.4.2, with the files that the networking examples build. `VERSION.txt` names the tag and the commit |
| `examples/watchdog/` | The watchdog programs and the reset reason module (Chapter 23). `examples/run.sh` builds and runs one of them |
| `platform/` | The board support: `platform.h`, an `arm-m4` implementation with start-up code and a linker script, and a `host` implementation |
| `cmake/` | The toolchain files for the soft float and the hard float builds, and the build helpers |
| `ruff.toml`, `.clang-format` | The settings of the Python lint and of the C format |

The kernel in `examples/freertos/FreeRTOS-Kernel` and the network stack in `examples/freertos/FreeRTOS-Plus-TCP` are
third party code under the MIT licence of their authors. The file `VERSION.txt` in each names the tag and the commit.

## Licence

MIT, copyright 2026 C. Paul Gordon. See `LICENSE`.
