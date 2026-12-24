#!/usr/bin/env bash
# Recompiles Black Ops III's two executables to C++ for the Switch 2 build, from
# the player's own disc and title update, as the Android app does on the phone
# (docs/BO3-BRINGUP.md):
#   GAME=<file or folder>   the disc's .iso, or a folder with its files
#                           (default.xex and default_zm.xex)
#   DLC=<folder>            the console's Content/0000000000000000/4156091D, with
#                           title update 8's package anywhere below it
#   TITLES="bo3 bo3zm"      which (default: both)
#   JOBS=<n>  CLANG=<clang++>
# Writes bo3/, XenonRecomp/ and ppc_bo3/, ppc_bo3_zm/, all git-ignored. The code
# it makes is compared with the code this repository's runtime is written for
# (config/abi/<title>/generated_code.sha256) before anything is compiled.
set -euo pipefail
REPO=$(cd "$(dirname "$0")/.." && pwd)
cd "$REPO"
TITLES=${TITLES:-bo3 bo3zm}
JOBS=${JOBS:-$(nproc)}
CLANG=${CLANG:-clang++-20}
XENON=$REPO/XenonRecomp
XENON_COMMIT=ddd128bcca99fe8bfbb99bea583c972351fa6ace
XENON_EXE=$XENON/build/XenonRecomp/XenonRecomp
ANALYSE_EXE=$XENON/build/XenonAnalyse/XenonAnalyse
PATCHER=$XENON/build/xexpatch
LOGS=$REPO/out/logs
mkdir -p "$LOGS" bo3/tu0 bo3/tu5
step() { printf '\n==> %s\n' "$*"; }
fail() { echo "ERROR: $*" >&2; exit 1; }

if [ ! -x "$XENON_EXE" ] || [ ! -x "$ANALYSE_EXE" ] || [ ! -x "$PATCHER" ]; then
    if [ ! -f "$XENON/CMakeLists.txt" ]; then
        step "XenonRecomp at ${XENON_COMMIT:0:12}, patched"
        rm -rf "$XENON"
        git clone -q -c core.autocrlf=false https://github.com/hedge-dev/XenonRecomp.git "$XENON.part"
        git -C "$XENON.part" checkout -q "$XENON_COMMIT"
        git -C "$XENON.part" submodule update -q --init --recursive
        git -C "$XENON.part" apply "$REPO/patches/xenonrecomp-mw2.patch"
        mv "$XENON.part" "$XENON"
    fi
    step "build the recompiler"
    cmake -S "$XENON" -B "$XENON/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        "-DCMAKE_C_COMPILER=${CLANG/++/}" "-DCMAKE_CXX_COMPILER=$CLANG" > "$LOGS/xenon_configure.log" 2>&1 || { tail -20 "$LOGS/xenon_configure.log"; exit 1; }
    cmake --build "$XENON/build" --target XenonAnalyse XenonRecomp -j "$JOBS" > "$LOGS/xenon_build.log" 2>&1 || { tail -20 "$LOGS/xenon_build.log"; exit 1; }
    "${CLANG/++/}" -O1 -w -c "$XENON/thirdparty/libmspack/libmspack/mspack/lzxd.c" -o "$XENON/build/lzxd.o" 2>/dev/null || true
    "$CLANG" -std=c++20 -O1 -w -DMW2_HAVE_XEX_PATCHER \
        "-I$XENON/XenonUtils" "-I$XENON/thirdparty/simde" "-I$XENON/thirdparty/libmspack/libmspack/mspack" \
        "-I$XENON/thirdparty/tiny-AES-c" "-I$XENON/thirdparty/TinySHA1" \
        tools/xexpatch.cpp runtime/install/xex_patcher_moves.cpp \
        "$XENON/build/XenonUtils/libXenonUtils.a" "$XENON/build/thirdparty/disasm/libdisasm.a" -o "$PATCHER"
fi
[ -n "${TOOLS_ONLY:-}" ] && exit 0

step "the disc's executables and the title update's patches"
[ -e "${GAME:-}" ] || fail "GAME is not there: '${GAME:-}'"
[ -d "${DLC:-}" ] || fail "DLC is not a folder: '${DLC:-}'"
python3 switch/bo3_files.py executables "$GAME" "$DLC" bo3
for x in default default_zm; do
    if [ bo3/tu5/$x.xexp -nt bo3/tu5/$x.xex ] || [ ! -f bo3/tu5/$x.xex ]; then
        "$PATCHER" bo3/tu0/$x.xex bo3/tu5/$x.xexp bo3/tu5/$x.xex.part > "$LOGS/${x}_xexpatch.log" 2>&1 || { tail -5 "$LOGS/${x}_xexpatch.log"; fail "the title update does not apply to this disc's $x.xex"; }
        mv -f bo3/tu5/$x.xex.part bo3/tu5/$x.xex
    fi
done

for t in $TITLES; do
    case "$t" in
        bo3)   XEX=default;    PPC=ppc_bo3;    TOML=BO3.toml;   TABLES=bo3_switch_tables.toml ;;
        bo3zm) XEX=default_zm; PPC=ppc_bo3_zm; TOML=BO3ZM.toml; TABLES=bo3zm_switch_tables.toml ;;
        *) fail "TITLES: bo3 and bo3zm, not $t" ;;
    esac
    python3 switch/bo3_files.py patched bo3/tu5/$XEX.xex config/$TOML
    export MW2_TITLE=$t MW2_VERSION=tu0
    WANT=$(cat bo3/tu5/$XEX.xex patches/xenonrecomp-mw2.patch config/$TOML switch/mark_stores.sh | sha256sum | cut -d' ' -f1)
    [ "$(cat "$PPC/made.sha256" 2>/dev/null)" = "$WANT" ] && { echo "$PPC is up to date"; continue; }
    step "recompile $XEX.xex ($t) into $PPC/"
    python3 tools/xexdump.py bo3/tu5/$XEX.xex bo3/tu5/$XEX.pe > "$LOGS/${t}_xexdump.log" 2>&1
    "$ANALYSE_EXE" bo3/tu5/$XEX.xex config/$TABLES > "$LOGS/${t}_analyse.log" 2>&1
    python3 tools/intext_switch_tables.py > "$LOGS/${t}_intext_tables.log" 2>&1
    rm -rf "$PPC" && mkdir "$PPC"
    (cd config && "$XENON_EXE" "$TOML" ../XenonRecomp/XenonUtils/ppc_context.h) > "$LOGS/${t}_recomp.log" 2>&1 || { tail -5 "$LOGS/${t}_recomp.log"; fail "the recompiler stopped"; }
    python3 tools/genshared.py > "$LOGS/${t}_genshared.log" 2>&1
    python3 switch/bo3_files.py check "$PPC" "config/abi/$t/generated_code.sha256"
    bash switch/mark_stores.sh "$PPC"
    left=$(cat "$PPC"/ppc_recomp.*.cpp | grep -E '\(base \+ |[^A-Za-z_]base \+ ' | grep -cvE 'PPC_GB' || true)
    [ "$left" = 0 ] || echo "WARNING: $left lines of $PPC still reach guest memory without the Switch 2's redirect; report this."
    python3 tools/gen_kernel_stubs.py > "$LOGS/${t}_stubs.log" 2>&1
    echo "$WANT" > "$PPC/made.sha256"
done
step "recompiled"
