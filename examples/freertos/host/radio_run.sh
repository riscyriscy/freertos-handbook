#!/bin/bash
# Builds and runs the radio tests and programs of Chapter 25 on the host. It first runs build.sh,
# which leaves the kernel objects in the build directory, and then links the radio code with them.
# SAN=address,undefined (or another -fsanitize list) adds a sanitizer. OUT sets the build directory.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
ex=$(cd "$here/.." && pwd)
k=$ex/FreeRTOS-Kernel
port=$k/portable/ThirdParty/GCC/Posix
out=${OUT:-$here/out}
OUT=$out bash "$here/build.sh" > /dev/null

flags=(-std=gnu11 -O1 -g "-fmacro-prefix-map=$ex/=")
if [ -n "${SAN:-}" ]; then
    flags+=("-fsanitize=$SAN" -fno-omit-frame-pointer)
fi
inc=(-I"$here" -I"$ex/src" -I"$k/include" -I"$port" -I"$port/utils")
objects=("$out"/{tasks,queue,list,timers,event_groups,stream_buffer,port,wait_for_event,heap_3}.o)
radio=("$here/radio_fake.c" "$ex/src/radio_hci.c" "$ex/src/radio_host.c" "$ex/src/radio_wifi.c")

for prog in radio_test hci_credits acl_flow wifi_events; do
    gcc "${flags[@]}" -Wall -Wextra -Wshadow "${inc[@]}" "$here/$prog.c" "${radio[@]}" \
        "${objects[@]}" -lpthread -o "$out/$prog"
done

"$out/radio_test"
for mode in nocredits credits; do
    echo "\$ hci_credits $mode"
    "$out/hci_credits" "$mode"
done
for mode in nocredits credits; do
    echo "\$ acl_flow $mode"
    "$out/acl_flow" "$mode"
done
for mode in blocking deferred; do
    echo "\$ wifi_events $mode"
    "$out/wifi_events" "$mode"
done
