#!/bin/sh
# Prints the machine code that the compiler makes of spsc_push for an Armv7-M core (Cortex-M4) and
# for an Armv8-M core (Cortex-M33), built the way the project builds: -Os. Needs arm-none-eabi-gcc
# and arm-none-eabi-objdump. Run it from any directory: sh ring_asm.sh [cortex-m4] [cortex-m33]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cat > "$tmp/push.c" <<'SRC'
#include "spsc_ring.h"

bool push(spsc_ring_t *r, uint32_t v)
{
    return spsc_push(r, v);
}
SRC
[ $# -gt 0 ] || set -- cortex-m4 cortex-m33
for cpu in "$@"; do
    arm-none-eabi-gcc -mcpu="$cpu" -mthumb -Os -I"$here/../src" -c "$tmp/push.c" -o "$tmp/$cpu.o"
    [ $# -eq 1 ] || echo "$cpu"
    arm-none-eabi-objdump -d --no-show-raw-insn "$tmp/$cpu.o" | sed -n '/<push>:/,$p'
done
