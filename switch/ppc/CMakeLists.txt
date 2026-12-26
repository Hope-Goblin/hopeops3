# The recompiled guest code of one title as a static library, built by clang
# for Horizon (switch/cmake/switch-clang.cmake). The top-level CMakeLists.txt
# links it into the Switch executable with -DAW_NX_PPC_LIBRARY=<this .a>.
#
#   cmake -S switch/ppc -B out/switch2-ppc-bo3 -G Ninja \
#     -DCMAKE_TOOLCHAIN_FILE=switch/cmake/switch-clang.cmake -DAW_NX_TITLE=bo3 -DAW_NX_SWITCH2=ON
cmake_minimum_required(VERSION 3.20)
project(aw_nx_ppc C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

get_filename_component(AW_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(AW_NX_TITLE "bo3" CACHE STRING "bo3 or bo3zm")
if(AW_NX_TITLE STREQUAL "bo3")
    set(PPC_DIR "${AW_ROOT}/ppc_bo3")
    set(TITLE_DEFINITIONS MW3_TITLE=1 BO3_TITLE=1)
elseif(AW_NX_TITLE STREQUAL "bo3zm")
    set(PPC_DIR "${AW_ROOT}/ppc_bo3_zm")
    set(TITLE_DEFINITIONS MW3_TITLE=1 BO3_TITLE=1 BO3_TITLE_ZM=1)
else()
    message(FATAL_ERROR "AW_NX_TITLE must be bo3 or bo3zm")
endif()

file(GLOB PPC_SOURCES CONFIGURE_DEPENDS "${PPC_DIR}/ppc_recomp.*.cpp")
if(NOT PPC_SOURCES)
    message(FATAL_ERROR "${PPC_DIR} is empty -- run switch/recomp_bo3.sh first")
endif()
# The stores keep the memory watch on the Switch (runtime/mmio_hook.h).
if(NOT EXISTS "${PPC_DIR}/ppc_stores_marked.cpp")
    message(FATAL_ERROR "${PPC_DIR}'s stores are not marked -- run switch/mark_stores.sh ${PPC_DIR}")
endif()
# And their addresses fold the second window of the bank on the Switch 2.
if(NOT EXISTS "${PPC_DIR}/ppc_guest_folded.cpp")
    message(FATAL_ERROR "${PPC_DIR}'s addresses are not marked -- run switch/mark_stores.sh ${PPC_DIR}")
endif()
list(APPEND PPC_SOURCES
    "${PPC_DIR}/ppc_func_mapping.cpp"
    "${PPC_DIR}/ppc_stores_marked.cpp"
    "${PPC_DIR}/ppc_guest_folded.cpp"
    "${AW_ROOT}/runtime/recomp/ppc_extra_instructions.cpp")

set(SIMDE "${AW_ROOT}/XenonRecomp/thirdparty/simde")
add_library(ppc_recomp STATIC ${PPC_SOURCES})
target_include_directories(ppc_recomp PRIVATE "${PPC_DIR}" "${SIMDE}" "${SIMDE}/simde")
target_compile_definitions(ppc_recomp PRIVATE ${TITLE_DEFINITIONS})
# As the top-level build: machine output, guest arithmetic wraps, and the
# hardware-register stores go through the XMA hook.
target_compile_options(ppc_recomp PRIVATE -w -fwrapv
    -include "${AW_ROOT}/runtime/mmio_hook.h")
set_target_properties(ppc_recomp PROPERTIES OUTPUT_NAME "ppc_${AW_NX_TITLE}")
# How often each part of the code ran in matches played in a test build: counts,
# by function, and nothing of the game's own. With them clang puts what play runs
# together and keeps what it never does out of its way, which matters in 40 MB of
# code (docs/BO3-SWITCH2.md, "The profile"). Without the file: as before.
set(AW_NX_PROFILE "${CMAKE_CURRENT_SOURCE_DIR}/../profile/${AW_NX_TITLE}.profdata" CACHE FILEPATH "clang's profile of the recompiled code")
if(EXISTS "${AW_NX_PROFILE}")
    message(STATUS "The recompiled code is compiled by its profile: ${AW_NX_PROFILE}")
    target_compile_options(ppc_recomp PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fprofile-use=${AW_NX_PROFILE}>
        "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-mllvm -disable-preinline>"
        # What the matches never ran is not made small and slow for it: another map runs other code.
        "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-mllvm -pgso=false>")
    set_source_files_properties(${PPC_SOURCES} PROPERTIES OBJECT_DEPENDS "${AW_NX_PROFILE}")
endif()

# awmp17 makes its executable from the disc's and the title update's patch at
# every start (runtime/install/install.cpp), with XenonRecomp's patcher. It is
# clang's to compile too: XenonUtils/xbox.h has big-endian members, which have
# constructors, in anonymous structs, and GCC refuses those. The objects go
# into this library, which the runtime is linked with.
if(AW_NX_TITLE STREQUAL "awmp17" OR AW_NX_TITLE MATCHES "^bo3")
    set(XENON "${AW_ROOT}/XenonRecomp")
    if(NOT EXISTS "${XENON}/XenonUtils/xex_patcher.cpp")
        message(FATAL_ERROR "${AW_NX_TITLE} needs XenonRecomp/ for its patcher -- run switch/recomp_bo3.sh first")
    endif()
    add_library(xex_patcher OBJECT
        "${AW_ROOT}/runtime/install/xex_patcher_moves.cpp"
        "${XENON}/XenonUtils/memory_mapped_file.cpp"
        "${XENON}/thirdparty/libmspack/libmspack/mspack/lzxd.c"
        "${XENON}/thirdparty/tiny-AES-c/aes.c")
    # Horizon has no <sys/mman.h>: compat/ has one (runtime/switch/mman_switch.cpp).
    target_include_directories(xex_patcher PRIVATE
        "${AW_ROOT}/runtime/switch/compat"
        "${XENON}/XenonUtils"
        "${XENON}/thirdparty/libmspack/libmspack/mspack"
        "${XENON}/thirdparty/tiny-AES-c"
        "${XENON}/thirdparty/TinySHA1"
        "${SIMDE}" "${SIMDE}/simde")
    target_compile_definitions(xex_patcher PRIVATE MW2_HAVE_XEX_PATCHER=1)
    target_compile_options(xex_patcher PRIVATE -w)
    target_sources(ppc_recomp PRIVATE $<TARGET_OBJECTS:xex_patcher>)
endif()
