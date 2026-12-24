# Black Ops III for the Nintendo Switch 2 (kaiHEN). switch/build_bo3.sh runs it:
#   cmake -S switch -B out/switch2-bo3zm -G Ninja -DAW_NX_TITLE=bo3zm \
#         -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/libounce/cmake/Switch2.cmake
# The runtime is compiled here, by devkitA64's GCC. The recompiled code is a
# separate clang build (switch/ppc -> libppc_<title>.a), linked in prebuilt:
# GCC cannot compile it (clang-only builtins). The Vulkan driver is
# ounce-devkit's OunceVK. The names (AW_NX_...) are those of the project this
# build came from, Advanced Warfare's.
cmake_minimum_required(VERSION 3.20)
project(aw_nx C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
if(NOT NINTENDO_SWITCH AND NOT CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch")
    message(FATAL_ERROR "Configure with -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake")
endif()

get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

# The Nintendo Switch 2: configured with the ounce-devkit's
# $DEVKITPRO/libounce/cmake/Switch2.cmake, which sets NINTENDO_SWITCH2 and
# links libounce for -lnx. NVK is the Switch 2 Horizon Mesa SDK's
# (AW_NX_MESA_SDK: its portlibs/switch2), and the recompiled code is built
# for its cores (switch/ppc with -DAW_NX_SWITCH2=ON). switch/windows/build.ps1
# builds it all under Windows.
if(NINTENDO_SWITCH2)
    set(AW_NX_PPC_FOLDER "switch2-ppc")
    set(AW_NX_MESA_DEFAULT "${DEVKITPRO}/portlibs/switch2")
else()
    set(AW_NX_PPC_FOLDER "switch-ppc")
    set(AW_NX_MESA_DEFAULT "/root/nx/mesa/mesa-unified-install/opt/devkitpro/portlibs/switch")
endif()
set(AW_NX_TITLE "bo3" CACHE STRING "bo3 (the multiplayer) or bo3zm (the zombies)")
set(AW_NX_PPC_LIBRARY "${ROOT}/out/${AW_NX_PPC_FOLDER}-${AW_NX_TITLE}/libppc_${AW_NX_TITLE}.a"
    CACHE FILEPATH "The recompiled code, from switch/build_ppc.sh")
set(AW_NX_MESA_SDK "${AW_NX_MESA_DEFAULT}"
    CACHE PATH "Static NVK, from switch/build_mesa.sh (the Switch 2's: its Horizon Mesa SDK)")
# devkitA64's tools are MSYS programs under Windows: MSYS turns the POSIX
# paths on their command line into Windows ones, but not those inside an
# @file. The objects, a list longer than Windows takes, go through one; the
# libraries, given by absolute path, stay on the command line.
if(CMAKE_HOST_SYSTEM_NAME MATCHES "MSYS|MINGW|Windows")
    set(CMAKE_C_USE_RESPONSE_FILE_FOR_OBJECTS 1)
    set(CMAKE_CXX_USE_RESPONSE_FILE_FOR_OBJECTS 1)
    set(CMAKE_C_USE_RESPONSE_FILE_FOR_LIBRARIES 0)
    set(CMAKE_CXX_USE_RESPONSE_FILE_FOR_LIBRARIES 0)
endif()
set(AW_NX_MESA_SOURCE "/root/nx/mesa" CACHE PATH "Mesa's checkout, for the Vulkan headers")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" AW_NX_VERSION LIMIT_COUNT 1)
# Not cached, and a change to the file configures again: a build folder kept
# from an earlier release takes the new version with the update.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
option(AW_NX_DIAGNOSTICS "Build the runtime's traces, dumps and reports (runtime/diagnostics.h)" ON)

if(AW_NX_TITLE STREQUAL "bo3")
    # Black Ops III: default.xex is its multiplayer, default_zm.xex its
    # zombies, each as title update 5 makes it (docs/BO3-BRINGUP.md).
    set(PPC_DIR "${ROOT}/ppc_bo3")
    set(TITLE_DEFINITIONS MW3_TITLE=1 BO3_TITLE=1)
    set(PLAYLISTS "${ROOT}/relay/playlists_bo3.info")
    set(NRO_NAME "Call of Duty: Black Ops III")
elseif(AW_NX_TITLE STREQUAL "bo3zm")
    set(PPC_DIR "${ROOT}/ppc_bo3_zm")
    set(TITLE_DEFINITIONS MW3_TITLE=1 BO3_TITLE=1 BO3_TITLE_ZM=1)
    set(PLAYLISTS "${ROOT}/relay/playlists_bo3.info")
    set(NRO_NAME "Call of Duty: Black Ops III Zombies")
else()
    message(FATAL_ERROR "AW_NX_TITLE must be bo3 or bo3zm, not '${AW_NX_TITLE}'")
endif()
# Titles whose executable a title update's patch makes at every start.
set(AW_NX_PATCHED ON)
foreach(required "${PPC_DIR}/ppc_config.h" "${PPC_DIR}/stubs_generated.cpp")
    if(NOT EXISTS "${required}")
        message(FATAL_ERROR "${required} is missing -- run switch/recomp_bo3.sh first")
    endif()
endforeach()

# ---- the runtime -----------------------------------------------------------
file(GLOB RUNTIME_SOURCES CONFIGURE_DEPENDS
     "${ROOT}/runtime/*.cpp"
     "${ROOT}/runtime/kernel/*.cpp"
     "${ROOT}/runtime/gpu/*.cpp"
     "${ROOT}/runtime/apu/*.cpp"
     "${ROOT}/runtime/install/*.cpp"
     "${ROOT}/runtime/gpu/vulkan/*.cpp"
     "${ROOT}/runtime/switch/*.cpp"
     "${ROOT}/runtime/switch/*.c"
     "${ROOT}/runtime/switch/*.S")
# x86 only (__builtin_cpu_supports).
list(REMOVE_ITEM RUNTIME_SOURCES "${ROOT}/runtime/cpu_level.cpp")
list(APPEND RUNTIME_SOURCES
     "${ROOT}/launcher/disc.cpp"
     "${ROOT}/runtime/online/service.cpp"
     "${ROOT}/runtime/online/players.cpp"
     "${ROOT}/runtime/online/lan.cpp"
     "${ROOT}/runtime/online/server.cpp"
     "${ROOT}/runtime/online/demonware.cpp"
     "${PPC_DIR}/stubs_generated.cpp")

# awmp17's patcher (runtime/install/xex_patcher_moves.cpp and XenonRecomp's
# sources it takes) is in its libppc_awmp17.a, compiled by clang
# (switch/ppc/CMakeLists.txt); install.cpp sees only its header.
set(XENON "${ROOT}/XenonRecomp")
list(REMOVE_ITEM RUNTIME_SOURCES "${ROOT}/runtime/install/xex_patcher_moves.cpp")

# The key every retail executable is encrypted with, which this repository does
# not carry: XenonRecomp, which the build downloads, has it.
file(READ "${XENON}/XenonUtils/xex.h" xenon_xex)
string(REGEX MATCH "Xex2RetailKey\\[16\\] = {([^}]*)}" xenon_key "${xenon_xex}")
if(NOT xenon_key)
    message(FATAL_ERROR "${XENON}/XenonUtils/xex.h does not say Xex2RetailKey -- run switch/recomp_bo3.sh first")
endif()
file(WRITE "${CMAKE_BINARY_DIR}/generated/xex_retail_key.h.new" "#pragma once\n#define MW2_XEX_RETAIL_KEY ${CMAKE_MATCH_1}\n")
configure_file("${CMAKE_BINARY_DIR}/generated/xex_retail_key.h.new" "${CMAKE_BINARY_DIR}/generated/xex_retail_key.h" COPYONLY)

add_executable(aw_nx ${RUNTIME_SOURCES})
set_target_properties(aw_nx PROPERTIES OUTPUT_NAME "${AW_NX_TITLE}" SUFFIX ".elf")

# What this build's shaders come out as (runtime/gpu/vulkan/shader_build.h),
# hashed from the same inputs as the desktop build's.
file(GLOB SHADER_BUILD_INPUTS RELATIVE "${ROOT}" CONFIGURE_DEPENDS
     "${ROOT}/runtime/gpu/vulkan/shader_translator.*"
     "${ROOT}/runtime/gpu/vulkan/spirv.*"
     "${ROOT}/runtime/gpu/vulkan/bindings.h"
     "${ROOT}/runtime/gpu/vulkan/xenos_ucode.h"
     "${ROOT}/runtime/gpu/vulkan/shader_build.*"
     "${ROOT}/runtime/gpu/vulkan/pipeline.*"
     "${ROOT}/launcher/precompile.*"
     "${ROOT}/launcher/zone/*.cpp"
     "${ROOT}/launcher/zone/*.h"
     "${ROOT}/launcher/zone/defs/*.h"
     "${ROOT}/launcher/zone/defs/*.txt"
     "${ROOT}/launcher/zone/defs/assets/*.txt")
list(SORT SHADER_BUILD_INPUTS)
set(shader_build_text "")
foreach(input ${SHADER_BUILD_INPUTS})
    file(SHA256 "${ROOT}/${input}" input_hash)
    string(APPEND shader_build_text "${input} ${input_hash}\n")
endforeach()
string(SHA256 SHADER_BUILD "${shader_build_text}")
set_source_files_properties("${ROOT}/runtime/gpu/vulkan/shader_build.cpp" PROPERTIES
    COMPILE_DEFINITIONS "MW2_SHADER_BUILD=\"${SHADER_BUILD}\"")
# Only copies of one release meet online: the network version is a hash of
# this tag, or of "dev" when it is empty (runtime/version.cpp). The Android
# app's releases are built without one (.github/workflows/android-release-aw.yml),
# so the Switch leaves it empty too and plays with them.
set(AW_NX_RELEASE_TAG "" CACHE STRING "The release tag the network version is made from; empty as the Android app's")
set_source_files_properties("${ROOT}/runtime/version.cpp" PROPERTIES
    COMPILE_DEFINITIONS "MW2_RELEASE_TAG=\"${AW_NX_RELEASE_TAG}\"")

file(READ "${PLAYLISTS}" playlists_hex HEX)
string(LENGTH "${playlists_hex}" playlists_length)
math(EXPR playlists_size "${playlists_length} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," playlists_bytes "${playlists_hex}")
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/generated/playlists_data.h" CONTENT
     "// Generated by CMake from ${PLAYLISTS}.\nstatic const unsigned char kPlaylists[] = { ${playlists_bytes} };\nstatic constexpr unsigned kPlaylistsSize = ${playlists_size};\n")

# The disc's executables the runtime agrees to run, as the desktop build reads them.
set(xex_hash_SP "e64ed5fa25ca8c97d3970efc9b0d17bc32253cc43dbf9f5f96637aada064d8bb")
set(xex_hash_MP "d0eb63c97f69cf14ecaf5171429fa4afcce6f0fd5ca3d774c7a0af343f33fe4e")
set(xex_file_SP "${ROOT}/bo3/tu0/default.xex")
set(xex_file_MP "${ROOT}/bo3/tu0/default_zm.xex")
foreach(which SP MP)
    if(EXISTS "${xex_file_${which}}")
        file(SHA256 "${xex_file_${which}}" xex_hash_${which})
    endif()
endforeach()

target_compile_definitions(aw_nx PRIVATE
    ${TITLE_DEFINITIONS}
    MW2_SWITCH=1
    MW2_HAVE_VULKAN=1
    VK_USE_PLATFORM_VI_NN=1
    MW2_TRACE_INDIRECT=1
    MW2_DIAGNOSTICS=$<IF:$<BOOL:${AW_NX_DIAGNOSTICS}>,1,0>
    MW2_XEX_SHA256_SP="${xex_hash_SP}" MW2_XEX_SHA256_MP="${xex_hash_MP}"
    MW2_DISC_SHA256_SP="${xex_hash_SP}" MW2_DISC_SHA256_MP="${xex_hash_MP}"
    $<$<BOOL:${NINTENDO_SWITCH2}>:MW2_SWITCH2=1>)
set(SIMDE_DIR "${ROOT}/XenonRecomp/thirdparty/simde")
if(NOT EXISTS "${SIMDE_DIR}/simde/simde-common.h" AND EXISTS "${ROOT}/third_party/simde/simde/simde-common.h")
    set(SIMDE_DIR "${ROOT}/third_party/simde")
endif()
set(VULKAN_INCLUDE "${AW_NX_MESA_SDK}/include")
if(NOT EXISTS "${VULKAN_INCLUDE}/vulkan/vulkan.h")
    set(VULKAN_INCLUDE "${AW_NX_MESA_SOURCE}/include")
endif()
target_include_directories(aw_nx PRIVATE
    "${ROOT}/runtime"
    "${PPC_DIR}"
    "${SIMDE_DIR}" "${SIMDE_DIR}/simde"
    "${CMAKE_BINARY_DIR}/generated"
    "${VULKAN_INCLUDE}")
if(AW_NX_PATCHED)
    target_compile_definitions(aw_nx PRIVATE MW2_HAVE_XEX_PATCHER=1)
    # After the system's: XenonUtils has an elf.h of its own, older than the
    # one libounce's headers need.
    target_compile_options(aw_nx PRIVATE
        "SHELL:-idirafter ${XENON}/XenonUtils"
        "SHELL:-idirafter ${XENON}/thirdparty/libmspack/libmspack/mspack"
        "SHELL:-idirafter ${XENON}/thirdparty/tiny-AES-c"
        "SHELL:-idirafter ${XENON}/thirdparty/TinySHA1")
endif()
target_compile_options(aw_nx PRIVATE -fwrapv
    # The crash report walks the frame-pointer chain (runtime/switch/crash_switch.cpp).
    -fno-omit-frame-pointer
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-psabi -Wno-attributes>)

# ---- the XMA decoder ---------------------------------------------------------
add_subdirectory("${ROOT}/third_party/ffmpeg-xenia" ffmpeg-xenia)
target_link_libraries(aw_nx PRIVATE ffmpeg_xma)

# ---- linking -----------------------------------------------------------------
if(NOT EXISTS "${AW_NX_PPC_LIBRARY}")
    message(WARNING "${AW_NX_PPC_LIBRARY} is missing -- switch/build_ppc.sh makes it; the link will fail until then")
endif()
if(NOT EXISTS "${AW_NX_MESA_SDK}/lib/libvulkan.a")
    message(WARNING "${AW_NX_MESA_SDK}/lib/libvulkan.a is missing -- switch/build_mesa.sh makes it")
endif()
if(NINTENDO_SWITCH2)
    set(AW_NX_PLATFORM_LIB "${NX_ROOT}/lib")   # libounce
else()
    set(AW_NX_PLATFORM_LIB "${DEVKITPRO}/libnx/lib")
endif()
target_link_directories(aw_nx PRIVATE
    "${AW_NX_MESA_SDK}/lib"
    "${DEVKITPRO}/portlibs/switch/lib"
    "${AW_NX_PLATFORM_LIB}")
# NVK's archives are listed twice for the rescan, as Mesa's own pkg-config
# does (the link order kyokoxdev/mw2nx uses).
if(NINTENDO_SWITCH2)
    # The Switch 2 Horizon Mesa SDK's archive by its path where that SDK is
    # given (AW_NX_MESA_SDK); otherwise the ounce-devkit's own NVK, OunceVK,
    # whose libvulkan.a Switch2.cmake puts ahead of every -L.
    set(AW_NX_VULKAN "${AW_NX_MESA_SDK}/lib/libmesa_vulkan.a")
    if(NOT EXISTS "${AW_NX_VULKAN}")
        set(AW_NX_VULKAN "${AW_NX_MESA_SDK}/lib/libouncevk.a")
    endif()
    if(NOT EXISTS "${AW_NX_VULKAN}")
        message(FATAL_ERROR "No NVK in ${AW_NX_MESA_SDK}/lib: install the ounce-devkit (OunceVK), or -DAW_NX_MESA_SDK=<the Switch 2 Horizon Mesa SDK's portlibs/switch2>")
    endif()
    message(STATUS "Vulkan driver: ${AW_NX_VULKAN}")
else()
    set(AW_NX_VULKAN vulkan)
endif()
target_link_libraries(aw_nx PRIVATE
    "${AW_NX_PPC_LIBRARY}"
    "${AW_NX_VULKAN}" expat zstd z nx
    "${AW_NX_VULKAN}" expat zstd z nx
    stdc++ m)
target_link_options(aw_nx PRIVATE -pthread
    "LINKER:--gc-sections"
    # Every thread libnx makes goes through runtime/switch/platform_switch.cpp,
    # for a priority and a stack the runtime's threads can live with.
    "LINKER:--wrap=threadCreate"
    "LINKER:--wrap=diagAbortWithResult"
    "LINKER:--wrap=svcBreak"
    "LINKER:--wrap=svcExitProcess"
    "LINKER:-Map=${CMAKE_BINARY_DIR}/${AW_NX_TITLE}.map")
set_property(TARGET aw_nx APPEND PROPERTY LINK_DEPENDS "${AW_NX_PPC_LIBRARY}")

# ---- split screen ------------------------------------------------------------
# Black Ops III's zombies once more for 2 and for 4 players on this console: the same
# objects, and a copy of them all under other names for every player after the first
# (runtime/split.h, tools/split_copies.py). The launcher starts the one that is asked for.
if(AW_NX_TITLE STREQUAL "bo3zm")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    foreach(player 2 3 4)
        add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/split_p${player}.o"
            COMMAND Python3::Interpreter "${ROOT}/tools/split_copies.py" "${CMAKE_BINARY_DIR}/split_p${player}.o" ${player}
                    "${CMAKE_LINKER}" "${CMAKE_NM}" "${CMAKE_OBJCOPY}" "$<TARGET_OBJECTS:aw_nx>" "${AW_NX_PPC_LIBRARY}"
            DEPENDS "$<TARGET_OBJECTS:aw_nx>" "${AW_NX_PPC_LIBRARY}" "${ROOT}/tools/split_copies.py"
            COMMAND_EXPAND_LISTS VERBATIM)
    endforeach()
    foreach(players 2 4)
        set(copies "${CMAKE_BINARY_DIR}/split_p2.o")
        if(players EQUAL 4)
            list(APPEND copies "${CMAKE_BINARY_DIR}/split_p3.o" "${CMAKE_BINARY_DIR}/split_p4.o")
        endif()
        add_executable(aw_nx_split${players} "$<TARGET_OBJECTS:aw_nx>" ${copies})
        set_target_properties(aw_nx_split${players} PROPERTIES OUTPUT_NAME "bo3zm${players}" SUFFIX ".elf" LINKER_LANGUAGE CXX)
        target_link_directories(aw_nx_split${players} PRIVATE "$<TARGET_PROPERTY:aw_nx,LINK_DIRECTORIES>")
        target_link_options(aw_nx_split${players} PRIVATE -pthread LINKER:--gc-sections LINKER:--wrap=threadCreate
            LINKER:--wrap=diagAbortWithResult LINKER:--wrap=svcBreak LINKER:--wrap=svcExitProcess)
        target_link_libraries(aw_nx_split${players} PRIVATE "$<TARGET_PROPERTY:aw_nx,LINK_LIBRARIES>")
    endforeach()
endif()

# ---- the homebrew ------------------------------------------------------------
set(NRO_ICON "${CMAKE_CURRENT_SOURCE_DIR}/icon.jpg")
if(NOT EXISTS "${NRO_ICON}")
    set(NRO_ICON "${NX_DEFAULT_ICON}")
endif()
if(NINTENDO_SWITCH2)
    set(AW_NX_AUTHOR HopeGoblin)
else()
    set(AW_NX_AUTHOR bo3-nx)
endif()
nx_generate_nacp(OUTPUT "${CMAKE_BINARY_DIR}/${AW_NX_TITLE}.nacp"
    NAME "${NRO_NAME}" AUTHOR "${AW_NX_AUTHOR}" VERSION "${AW_NX_VERSION}")
nx_create_nro(aw_nx
    OUTPUT "${CMAKE_BINARY_DIR}/${AW_NX_TITLE}.nro"
    NACP "${CMAKE_BINARY_DIR}/${AW_NX_TITLE}.nacp"
    ICON "${NRO_ICON}")
if(AW_NX_TITLE STREQUAL "bo3zm")
    foreach(players 2 4)
        nx_create_nro(aw_nx_split${players} OUTPUT "${CMAKE_BINARY_DIR}/bo3zm${players}.nro"
            NACP "${CMAKE_BINARY_DIR}/${AW_NX_TITLE}.nacp" ICON "${NRO_ICON}")
    endforeach()
endif()
