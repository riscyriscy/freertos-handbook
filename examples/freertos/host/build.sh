#!/bin/bash
# Builds the host tests with the POSIX port of FreeRTOS and runs them.
# SAN=address,undefined (or another -fsanitize list) adds a sanitizer. OUT sets the build directory.
# ITMM names another copy of itmm.c, for example one with a seeded defect.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
ex=$(cd "$here/.." && pwd)
k=$ex/FreeRTOS-Kernel
port=$k/portable/ThirdParty/GCC/Posix
out=${OUT:-$here/out}
itmm=${ITMM:-$ex/src/itmm.c}
mkdir -p "$out"
flags=(-std=gnu11 -O1 -g "-fmacro-prefix-map=$ex/=")
if [ -n "${SAN:-}" ]; then
    flags+=("-fsanitize=$SAN" -fno-omit-frame-pointer)
fi
inc=(-I"$here" -I"$ex/src" -I"$k/include" -I"$port" -I"$port/utils")

# The kernel is third party code: its warnings are not ours to fix.
kernel=("$k/tasks.c" "$k/queue.c" "$k/list.c" "$k/timers.c" "$k/event_groups.c" "$k/stream_buffer.c"
        "$port/port.c" "$port/utils/wait_for_event.c" "$k/portable/MemMang/heap_3.c")
objects=()
for src in "${kernel[@]}"; do
    obj=$out/$(basename "$src" .c).o
    gcc "${flags[@]}" -w "${inc[@]}" -c "$src" -o "$obj"
    objects+=("$obj")
done

plat=$ex/../../platform
for test in itmm_test log_test; do
    case $test in
    itmm_test) sources=("$itmm") ;;
    log_test) sources=("$ex/src/log.c" "$ex/src/log_file.c" "$plat/host/platform_host.c") ;;
    esac
    gcc "${flags[@]}" -Wall -Wextra -Wshadow "${inc[@]}" -I"$plat/include" "$here/$test.c" "${sources[@]}" \
        "${objects[@]}" -lpthread -o "$out/$test"
    "$out/$test"
done
