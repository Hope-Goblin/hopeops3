# Third-party software

This repository is licensed under the GPL-3.0-only ([LICENSE](LICENSE)), as are the projects it derives from:
[bo3-recomp](https://github.com/yassinsolim/bo3-recomp), [aw-nx](https://github.com/yassinsolim/aw-nx),
[mw2-recompiled](https://github.com/PaulCombal/mw2-recompiled), [mw3recomp](https://github.com/the-drk/mw3recomp) and
[mw2-android](https://github.com/OpenPort-Labs/mw2-android). The parts below keep their own licences. Those marked
*fetched* are downloaded by the build and are not stored here.

| Part | Where | Licence |
|---|---|---|
| [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) and its submodules | fetched into `XenonRecomp/`; the changes to it are `patches/xenonrecomp-mw2.patch` | MIT; its submodules have licences of their own |
| FFmpeg, [has207's branch](https://github.com/has207/FFmpeg) with Xenia's XMA decoder | fetched by `third_party/ffmpeg-xenia/CMakeLists.txt`; the configuration headers and codec lists there are Xenia's | LGPL-2.1-or-later (FFmpeg); BSD-3-Clause (Xenia's files) |
| [FidelityFX Super Resolution 1.0](https://github.com/GPUOpen-Effects/FidelityFX-FSR) by Advanced Micro Devices: its RCAS sharpening filter, written out as GLSL | `runtime/gpu/vulkan/shaders/sharpen.frag` and its SPIR-V | MIT (in the file) |
| [Chakra Petch](https://github.com/m4rc1e/Chakra-Petch) fonts, cut to the letters used | `switch/launcher/fonts/ChakraPetch-*.ttf` | SIL OFL 1.1 (`OFL-ChakraPetch.txt`) |
| [Barlow](https://github.com/jpt/barlow) fonts, cut to the letters used | `switch/launcher/fonts/Barlow-*.ttf` | SIL OFL 1.1 (`OFL-Barlow.txt`) |
| [stb_truetype](https://github.com/nothings/stb) by Sean Barrett | `switch/launcher/third_party/stb/` | public domain or MIT (in the file) |
| [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) by Project Nayuki | `switch/launcher/third_party/qrcodegen/` | MIT (in the file) |
| [libnx](https://github.com/switchbrew/libnx), and libounce and libkaihen from [ounce-devkit](https://github.com/ouncebrew/ounce-devkit) | fetched into the toolchain's image | see ounce-devkit and libnx (ISC) |
| Mesa's NVK, as OunceVK in ounce-devkit | fetched into the toolchain's image | MIT |
| [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 2.28 from devkitPro's portlibs: the launcher's connection to GitHub | fetched into the toolchain's image | Apache-2.0 or GPL-2.0-or-later |
| Mozilla's list of certificate authorities, from Ubuntu's ca-certificates | fetched into the toolchain's image, and built into the launcher | MPL-2.0 |
| zlib, zstd, expat from devkitPro's portlibs | fetched into the toolchain's image | zlib; BSD-3-Clause; MIT |

The launcher's pictures and icon are made by `switch/launcher/scenery.cpp` and are this project's own.
