#!/bin/bash
# Static analysis of the library code of the book: itmm.c, block_pool.c and the ring buffer header
# spsc_ring.h, which ring_spsc.c includes. Three checks run:
#   cppcheck with its general checks,
#   the MISRA C:2012 addon of cppcheck, which counts the findings for each rule,
#   clang-tidy with the groups bugprone, cert and clang-analyzer.
# Needs cppcheck 2.13 or later with its addons, clang-tidy and the Arm toolchain headers. Run it
# from any directory. The rule texts of MISRA are not free, so the addon gives the numbers only.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
cd "$here"
kernel=$here/FreeRTOS-Kernel
platform=$(cd "$here/../../platform/include" && pwd)
inc="-I src -I . -I $kernel/include -I $kernel/portable/GCC/ARM_CM3 -I $platform"
addons=${CPPCHECK_ADDONS:-}
for dir in /usr/lib/x86_64-linux-gnu/cppcheck/addons /usr/lib/cppcheck/addons /usr/share/cppcheck/addons; do
    if [ -z "$addons" ] && [ -f "$dir/misra.py" ]; then
        addons=$dir
    fi
done
files="src/itmm.c src/block_pool.c demos/ring_spsc.c"

echo "cppcheck, general checks"
# shellcheck disable=SC2086
found=$(cppcheck --std=c11 --platform=unix32 --max-configs=1 --quiet \
    --enable=warning,style,performance,portability --inconclusive \
    --suppress=missingIncludeSystem --suppress=toomanyconfigs \
    --template='{file}:{line}: {severity} {id}: {message}' $inc $files 2>&1 | grep -E '^(src|demos)/' || true)
echo "${found:-  no findings}"

echo "cppcheck, MISRA C:2012 addon: findings for each rule"
for f in $files; do
    # shellcheck disable=SC2086
    cppcheck --std=c11 --platform=unix32 --max-configs=1 --dump --quiet \
        --suppress=missingIncludeSystem --suppress=toomanyconfigs $inc "$f" > /dev/null 2>&1
    python3 "$addons/misra.py" "$f.dump" 2>&1 | grep -E '^\[(src|demos)/' || true
    rm -f "$f.dump" "$f.ctu-info"
done | sed -E 's/^\[([^:]+):([0-9]+)\].*\[misra-c2012-([0-9.]+)\]$/\1 \2 \3/' | sort -u |
    grep -E '^src/(itmm.c|block_pool.c|spsc_ring.h) ' |
    awk '{count[$1 " " $3]++} END {for (k in count) print k, count[k]}' | sort -k1,1 -k2,2V |
    awk '{printf "  %-18s rule %-5s %3d\n", $1, $2, $3}'

echo "clang-tidy: bugprone, cert, clang-analyzer"
# shellcheck disable=SC2086
clang-tidy --quiet -checks='-*,bugprone-*,cert-*,clang-analyzer-*,-bugprone-easily-swappable-parameters' \
    --header-filter='src/.*' src/itmm.c src/block_pool.c demos/ring_spsc.c -- \
    --target=arm-none-eabi -mcpu=cortex-m4 -mthumb -std=gnu11 -isystem /usr/lib/arm-none-eabi/include \
    $inc 2>&1 | grep -E 'warning:|error:' | sed -E "s#$here/##" |
    sed -E 's/^([^ ]+): (warning|error): .*\[([^]]+)\]$/  \1 \3/' || echo "  no findings"
