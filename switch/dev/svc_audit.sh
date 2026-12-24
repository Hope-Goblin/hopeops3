#!/bin/bash
# From blur-nx: list every `svc #imm` in the ELF and fail on one kaiHEN does not allow (0x01-0x29, 0x2C-0x2D,
# 0x32-0x36, 0x80: any other kills the process), and on a read of cntvct_el0 (also fatal under kaiHEN). For each
# refused SVC it names the functions that contain it and the functions that call those.
#   switch/dev/svc_audit.sh <elf> [<elf> ...]
set -u
OBJDUMP="${DEVKITPRO:-/opt/devkitpro}/devkitA64/bin/aarch64-none-elf-objdump"
for ELF in "$@"; do
    echo "== $ELF"
    "$OBJDUMP" -d --no-show-raw-insn "$ELF" | python3 "$(dirname "$0")/svc_audit.py"
done
