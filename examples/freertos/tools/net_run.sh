#!/bin/bash
# Runs a networking program in QEMU with the server of the host behind its user mode network,
# and returns the exit status of the program. Usage: net_run.sh program.elf
set -eu
elf=$1
here=$(cd "$(dirname "$0")" && pwd)
python3 "$here/net_server.py" > /dev/null &
server=$!
trap 'kill "$server" 2> /dev/null || true' EXIT
for _ in $(seq 1 50); do
    if (echo > /dev/tcp/127.0.0.1/7778) 2> /dev/null; then
        break
    fi
    sleep 0.1
done
qemu-system-arm -machine mps2-an386 -nographic -icount shift=5,sleep=off \
    -semihosting-config enable=on,target=native -nic user,model=lan9118 -kernel "$elf"
