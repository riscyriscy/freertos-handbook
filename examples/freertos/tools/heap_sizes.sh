#!/bin/bash
# Compiles the five memory managers of the kernel for the Cortex-M3 with -Os and prints the sizes of
# the object files. The paths are relative, because the kernel puts the name of the file in the text
# of its assertions and so the size depends on it. Usage: tools/heap_sizes.sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/.."
k=./FreeRTOS-Kernel
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for n in 1 2 3 4 5; do
    arm-none-eabi-gcc -mcpu=cortex-m3 -mthumb -Os -w -I. -I"$k/include" -I"$k/portable/GCC/ARM_CM3" \
        -c "$k/portable/MemMang/heap_$n.c" -o "$tmp/heap_$n.o"
done
arm-none-eabi-size "$tmp"/heap_?.o | sed "s|$tmp/||"
