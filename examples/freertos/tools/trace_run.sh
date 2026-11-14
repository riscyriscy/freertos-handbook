#!/bin/bash
# Runs a program that writes a trace, and decodes the trace. Usage: tools/trace_run.sh [decoder options]
# Build first: cmake --preset m4 && cmake --build --preset m4
set -eu
here=$(cd "$(dirname "$0")" && pwd)
elf=${ELF:-$here/../../../build/rtos-m4/trace_demo}
qemu-system-arm -machine mps2-an386 -nographic -icount shift=5,sleep=off \
    -semihosting-config enable=on,target=native -kernel "$elf" < /dev/null 2>&1 |
    grep -E '^(N|E) ' | python3 "$here/trace_decode.py" "$@"
