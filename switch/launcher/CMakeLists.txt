# The launcher: the one homebrew menu entry, which starts the multiplayer
# or the zombies (sdmc:/bo3-nx/bin/*.nro) with the player's settings.
#
#   cmake -S switch/launcher -B out/switch-launcher -G Ninja \
#         -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake
#   ninja -C out/switch-launcher        # out/switch-launcher/bo3-nx.nro
cmake_minimum_required(VERSION 3.20)
project(aw_nx_launcher C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION" AW_NX_VERSION LIMIT_COUNT 1)
# Not cached, and a change to the file configures again: a build folder kept
# from an earlier release takes the new version with the update.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION")

add_executable(launcher main.cpp canvas.cpp scenery.cpp content.cpp disc.cpp report.cpp update.cpp fonts.S roots.S third_party/qrcodegen/qrcodegen.c)
# The picture is drawn by the processor, sixty times a second.
set_source_files_properties(canvas.cpp scenery.cpp main.cpp PROPERTIES COMPILE_OPTIONS "-O3")
set_source_files_properties(fonts.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${CMAKE_CURRENT_SOURCE_DIR}"
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/fonts/ChakraPetch-Bold.ttf")
# Where this build's faults are reported: shown, with a QR code, by Report a
# problem, and where Check for updates looks. Empty: the
# report is only written, and there is no Check for updates. Never an account
# that is gone: whoever takes its name next could hand out the "update".
set(AW_NX_PROJECT_URL "" CACHE STRING "The repository this build comes from")
target_compile_definitions(launcher PRIVATE AW_NX_VERSION="${AW_NX_VERSION}"
    AW_NX_PROJECT_URL="${AW_NX_PROJECT_URL}")
target_compile_options(launcher PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
# Check for updates: mbed TLS, and the certificate authorities of the machine
# that builds.
set(AW_NX_ROOTS "/etc/ssl/certs/ca-certificates.crt" CACHE FILEPATH "Certificate authorities to trust, PEM")
if(NOT EXISTS "${AW_NX_ROOTS}")
    message(FATAL_ERROR "No ${AW_NX_ROOTS}: install ca-certificates, or give AW_NX_ROOTS")
endif()
get_filename_component(AW_NX_ROOTS_FOLDER "${AW_NX_ROOTS}" DIRECTORY)
set_source_files_properties(roots.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${AW_NX_ROOTS_FOLDER}" OBJECT_DEPENDS "${AW_NX_ROOTS}")
# Only the C library is used by it, so the first Switch's (devkitPro's switch-mbedtls) serves both.
find_path(AW_NX_MBEDTLS mbedtls/ssl.h PATHS "$ENV{DEVKITPRO}/portlibs/switch/include" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
set_source_files_properties(update.cpp PROPERTIES COMPILE_OPTIONS "-idirafter;${AW_NX_MBEDTLS}")
target_link_libraries(launcher PRIVATE "${AW_NX_MBEDTLS}/../lib/libmbedtls.a" "${AW_NX_MBEDTLS}/../lib/libmbedx509.a"
    "${AW_NX_MBEDTLS}/../lib/libmbedcrypto.a")
target_link_options(launcher PRIVATE "LINKER:--gc-sections")

# AW_NX_ICON: a 256x256 JPEG of the player's own for the Homebrew Menu
# (switch/windows/build.ps1 -Icon makes one from a PNG); switch/icon.jpg
# otherwise, then devkitPro's.
set(AW_NX_ICON "" CACHE FILEPATH "The launcher's icon: a 256x256 JPEG")
if(AW_NX_ICON AND EXISTS "${AW_NX_ICON}")
    set(NRO_ICON "${AW_NX_ICON}")
else()
    set(NRO_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../icon.jpg")
    if(NOT EXISTS "${NRO_ICON}")
        set(NRO_ICON "${NX_DEFAULT_ICON}")
    endif()
endif()
message(STATUS "bo3-nx launcher icon: ${NRO_ICON}")
# The Switch 2's is bo3-nx2 (sdmc:/switch/bo3-nx2/bo3-nx2.nro, its files in
# sdmc:/bo3-nx2), so one card can carry both builds.
if(NINTENDO_SWITCH2)
    set(AW_NX_NAME bo3-nx2)
else()
    set(AW_NX_NAME bo3-nx)
endif()
nx_generate_nacp(OUTPUT "${CMAKE_BINARY_DIR}/${AW_NX_NAME}.nacp"
    NAME "Black Ops III (unofficial port)" AUTHOR "HopeGoblin" VERSION "${AW_NX_VERSION}")
nx_create_nro(launcher
    OUTPUT "${CMAKE_BINARY_DIR}/${AW_NX_NAME}.nro"
    NACP "${CMAKE_BINARY_DIR}/${AW_NX_NAME}.nacp"
    ICON "${NRO_ICON}")
