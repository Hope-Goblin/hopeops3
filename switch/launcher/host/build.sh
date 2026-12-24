#!/bin/sh
# The launcher on a PC, for its pictures (host.cpp): host/build.sh <program>
set -e
cd "$(dirname "$0")/.."
g++ -std=c++20 -O2 -Wall -Wextra -D__SWITCH2__ -DAW_NX_VERSION="\"$(head -1 ../VERSION)\"" ${DEFINES:-} -Ihost -I. -Wa,-I. \
    main.cpp canvas.cpp scenery.cpp content.cpp disc.cpp report.cpp host/host.cpp fonts.S -x c third_party/qrcodegen/qrcodegen.c -x none -o "$1"
