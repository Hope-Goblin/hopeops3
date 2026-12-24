#!/usr/bin/env bash
# Run in the image by build.bat. The sources are copied into a volume of
# Docker's (/port), which a build reads many times faster than a folder of
# Windows'; what was built there before is kept, and used again.
set -euo pipefail
cd /port
rm -rf runtime switch tools launcher relay third_party patches docs
tar -C /source --exclude=./out --exclude=./.git --exclude=./XenonRecomp --exclude='./ppc_bo3*' --exclude=./bo3 -cf - . | tar -xf -
SD=/result/sd bash switch/build_bo3.sh
echo
bash switch/dev/svc_audit.sh out/switch2-*/bo3*.elf || true
