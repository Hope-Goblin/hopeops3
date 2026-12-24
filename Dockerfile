# The whole Switch 2 (kaiHEN) toolchain for this port, in one image. Nothing
# from the game is in it. ounce-devkit is pinned to the revision the port was
# compiled with (23 December 2026).
FROM devkitpro/devkita64:latest AS dkp
RUN dkp-pacman -Sy --noconfirm devkitA64 switch-zlib switch-libzstd switch-libexpat switch-mbedtls \
 && git clone -q https://github.com/ouncebrew/ounce-devkit /tmp/od \
 && git -C /tmp/od checkout -q 707bcc9f2ce4042bd34eff03b6d3f7eb2670aa2b \
 && sh /tmp/od/install.sh

FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive DEVKITPRO=/opt/devkitpro
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential git curl ca-certificates cmake ninja-build pkg-config zstd xz-utils \
    clang-20 lld-20 llvm-20 python3 glslang-tools spirv-tools \
 && rm -rf /var/lib/apt/lists/*
COPY --from=dkp /opt/devkitpro /opt/devkitpro
WORKDIR /port
