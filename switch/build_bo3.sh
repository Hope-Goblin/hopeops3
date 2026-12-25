#!/usr/bin/env bash
# Black Ops III for the Switch 2 (kaiHEN), from the player's own disc: out/sd/,
# to be copied to the root of the SD card.
#   GAME=<disc .iso or folder> DLC=<Content/0000000000000000/4156091D> switch/build_bo3.sh
#   TITLES="bo3 bo3zm"   the multiplayer, the zombies (default: both)
#   PROJECT_URL=<url>    a fork's own page: where problems are reported, and updates looked for
#   COPY_GAME=1          the game's files too (several GB), instead of installing them on the console
#   JOBS=<n>             parallel compiles (default 2: a recompiled file takes 1-2 GB)
# Needs devkitPro with ouncebrew/ounce-devkit, clang 20, CMake, Ninja, Python 3.
# The programs hold the game's code: they are the player's, never to be shared.
set -euo pipefail
cd "$(dirname "$0")/.."
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro} JOBS=${JOBS:-2} TITLES=${TITLES:-bo3 bo3zm}
SW2=$DEVKITPRO/libounce/cmake/Switch2.cmake
SD=${SD:-out/sd}
[ -f "$SW2" ] || { echo "No $SW2: install ouncebrew/ounce-devkit" >&2; exit 1; }
[ "${SKIP_RECOMP:-0}" = 1 ] || bash switch/recomp_bo3.sh   # SKIP_RECOMP=1: ppc_bo3/ and ppc_bo3_zm/ as they are
for t in $TITLES; do
    echo; echo "==> compile the recompiled code: $t (long the first time)"
    cmake -S switch/ppc -B out/switch2-ppc-$t -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/switch/cmake/switch-clang.cmake" \
        -DAW_NX_TITLE=$t -DAW_NX_SWITCH2=ON -DAW_NX_CLANG_VERSION=20 > /dev/null
    ninja -C out/switch2-ppc-$t -j "$JOBS"
    echo; echo "==> the runtime: $t"
    cmake -S switch -B out/switch2-$t -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$SW2" -DAW_NX_TITLE=$t > /dev/null
    ninja -C out/switch2-$t -j "$JOBS"
done
echo; echo "==> the launcher"
cmake -S switch/launcher -B out/switch2-launcher -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$SW2" \
    ${PROJECT_URL:+-DAW_NX_PROJECT_URL="$PROJECT_URL"} > /dev/null
ninja -C out/switch2-launcher -j "$JOBS"
mkdir -p "$SD/switch/bo3-nx2/bin" "$SD/bo3-game"
cp out/switch2-launcher/bo3-nx2.nro "$SD/switch/"
printf 'Paste here: your Black Ops III disc image (.iso) and your 4156091D folder\r\n(title update 8, Compatibility Packs 1 and 2). Then press X in the launcher.\r\n' > "$SD/bo3-game/PASTE YOUR GAME HERE.txt"
for t in $TITLES; do cp out/switch2-$t/$t*.nro "$SD/switch/bo3-nx2/bin/"; done   # bo3zm2 and bo3zm4: split screen
if [ "${COPY_GAME:-0}" = 1 ]; then
    echo; echo "==> the disc's files and the packages (several GB; only what is missing)"
    python3 switch/bo3_files.py card "$GAME" "$DLC" "$SD/switch/bo3-nx2"
fi
echo; echo "==> done: $SD"
