#!/bin/bash
# Format and warning checks of the C and Python files of the repository. Needs clang-format, ruff,
# CMake, Ninja and the Arm toolchain. Run it from any directory. It stops at the first failure.
set -eu
root=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$root"

echo "clang-format: every C file except the kernel, the network stack and the third party libraries"
files=$(find examples platform \( -name '*.c' -o -name '*.h' \) -not -path '*/FreeRTOS-Kernel/*' \
    -not -path '*/FreeRTOS-Plus-TCP/*' -not -path '*/third_party/mbedtls/*' \
    -not -path '*/third_party/coreMQTT/*' -not -path '*/third_party/littlefs/*' -not -path '*/third_party/coreJSON/*' \
    -not -path '*/third_party/cmsis/*' -not -path '*/out/*' | sort)
# shellcheck disable=SC2086
clang-format --dry-run -Werror $files

echo "ruff: format and lint of the scripts"
ruff format --check examples/freertos/tools
ruff check examples/freertos/tools

echo "warnings: a clean build of the preset m4 with -Wall -Wextra -Wshadow -Wconversion"
log=$(mktemp)
trap 'rm -f "$log"' EXIT
(cd examples/freertos && cmake --preset m4 > /dev/null 2>&1 && cmake --build --preset m4 --clean-first > "$log" 2>&1)
if grep -q -i 'warning' "$log"; then
    grep -i 'warning' "$log"
    exit 1
fi
echo "all checks passed"
