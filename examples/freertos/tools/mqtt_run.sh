#!/bin/bash
# Runs the MQTT over TLS program in QEMU with a mosquitto broker on the host behind its user mode
# network, and returns the exit status of the program. The broker listens on port 8883 with the
# certificate that tools/mqtt_certs.sh made. Usage: mqtt_run.sh program.elf certificate-directory
set -eu
elf=$1
certs=$2
work=$(mktemp -d)
cat > "$work/mosquitto.conf" << CONF
listener 8883 127.0.0.1
cafile $certs/ca.pem
certfile $certs/server.pem
keyfile $certs/server.key
tls_version tlsv1.2
allow_anonymous true
user root
CONF
mosquitto -c "$work/mosquitto.conf" > "$work/broker.log" 2>&1 &
broker=$!
trap 'kill "$broker" 2> /dev/null || true; rm -rf "$work"' EXIT
for _ in $(seq 1 50); do
    if (echo > /dev/tcp/127.0.0.1/8883) 2> /dev/null; then
        break
    fi
    sleep 0.1
done
qemu-system-arm -machine mps2-an386 -nographic -icount shift=5,sleep=off \
    -semihosting-config enable=on,target=native -nic user,model=lan9118 -kernel "$elf"
