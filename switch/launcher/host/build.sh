#!/bin/sh
# The launcher on a PC, for its pictures (host.cpp): host/build.sh <program>. Needs libmbedtls-dev.
# ROOTS=<folder>   its ca-certificates.crt is trusted instead of the PC's
set -e
cd "$(dirname "$0")/.."
g++ -std=c++20 -O2 -Wall -Wextra -D__SWITCH2__ -DAW_NX_VERSION="\"$(head -1 ../VERSION)\"" ${DEFINES:-} -Ihost -I. -Wa,-I. -Wa,-I"${ROOTS:-/etc/ssl/certs}" \
    main.cpp canvas.cpp scenery.cpp content.cpp disc.cpp report.cpp update.cpp host/host.cpp fonts.S roots.S -x c third_party/qrcodegen/qrcodegen.c -x none -lmbedtls -lmbedx509 -lmbedcrypto -o "$1"
