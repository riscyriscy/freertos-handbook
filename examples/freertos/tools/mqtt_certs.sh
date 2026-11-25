#!/bin/bash
# Makes the certificates of the MQTT over TLS program: a certificate authority and a certificate for
# the broker, both with ECDSA keys on the curve secp256r1. The name in the certificate of the broker is
# broker.test, which the program checks although it connects to 10.0.2.2. Writes ca.pem, server.pem
# and server.key to the directory, and the header mqtt_certs.h with the authority as a C string and
# the time at which the program clock starts: one hour after the certificates were made, so the dates
# are valid. These keys are for the examples only. Usage: mqtt_certs.sh directory
set -eu
out=$1
mkdir -p "$out"
cd "$out"
openssl ecparam -name prime256v1 -genkey -noout -out ca.key
openssl req -x509 -new -key ca.key -sha256 -days 3650 -subj "/CN=Handbook test authority" -out ca.pem
openssl ecparam -name prime256v1 -genkey -noout -out server.key
openssl req -new -key server.key -subj "/CN=broker.test" -out server.csr
printf 'subjectAltName=DNS:broker.test\nextendedKeyUsage=serverAuth\n' > server.ext
openssl x509 -req -in server.csr -CA ca.pem -CAkey ca.key -CAcreateserial -sha256 -days 3650 \
    -extfile server.ext -out server.pem
{
    echo "/* Written by tools/mqtt_certs.sh. */"
    echo "#define MQTT_CERT_START_TIME $(($(date +%s) + 3600))u"
    echo "static const char mqtt_ca_pem[] ="
    sed 's/.*/    "&\\n"/' ca.pem
    echo ";"
} > mqtt_certs.h
