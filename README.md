# hopeops3

**Call of Duty: Black Ops III** (the Xbox 360 version) as a native program for the **Nintendo Switch 2**, run as
homebrew under kaiHEN: Multiplayer and Zombies, recompiled from your own disc.

![The launcher](docs/images/launcher.png)

> This repository has **no game files and no game code**. You need your own copy of the game, and you build the
> programs yourself. The programs you build contain the game's code: they are yours alone, so please do not share them.

This is an unofficial fan project. It is not made, approved or supported by Activision, Treyarch, Microsoft or Nintendo.

## State

| | |
| --- | --- |
| Zombies | Shadows of Evil, The Giant, and converted maps play from start to game over |
| Multiplayer | plays with bots; local network and relay play are carried over from the original project |
| Campaign | none: the Xbox 360 version never had one |
| Speed | 57 fps on average in Zombies with Resolution 1080p, Multisampling and Edge smoothing on, and 43 at the lowest: one session, in the converted Kino der Toten, 23 December 2026, before the Enhanced picture. 720p is lighter |
| Picture | the Xbox 360's, or **Enhanced**: soft shade where surfaces meet, sharper floors and walls at a distance, finer detail |
| Split screen | **Zombies for 2 to 4 players on one console**, which the Xbox 360 version never had. Tested on a PC; its speed on the console is not measured yet |
| Known faults | the picture can stop for a moment the first time something new is drawn |

## What you need

- A Switch 2 that runs homebrew through [kaiHEN](https://github.com/ouncebrew).
- **Your own Xbox 360 disc** of the game (USA/Europe, 2015), as an `.iso` or as its files. Other discs are refused.
- From your Xbox 360's drive, the folder `Content\0000000000000000\4156091D` with **title update 8** and
  **Compatibility Packs 1 and 2**. The game does not start without all three. Map packs in it are used too.
- A PC with [Docker](https://www.docker.com/products/docker-desktop/), 16 GB of memory and 60 GB of free space.

Every update for this disc is called `tu00000005_00000000`, whichever it is. The build looks inside the file and says
which one you have.

## Build

**Windows**, in a Command Prompt in this folder:

```bat
build.bat "C:\path\to\disc.iso" "C:\path\to\4156091D"
```

**Linux**, with Docker:

```sh
docker build -t hopeops3 .
docker run --rm -v "$PWD:/port" -v /path/to/disc:/game:ro -v /path/to/4156091D:/dlc:ro \
    -e GAME=/game -e DLC=/dlc hopeops3 bash switch/build_bo3.sh
```

The first build takes hours: it translates and compiles the whole game. Later ones only do what changed. If it stops with
"Killed", there was too little memory: set `JOBS=1` and start it again.

Then copy the two folders in `out\sd` (`switch` and `bo3-nx2`) to the root of the SD card:

```
sdmc:/switch/bo3-nx2/bo3-nx2.nro    the launcher
sdmc:/bo3-nx2/bin/                  bo3.nro (Multiplayer), bo3zm.nro (Zombies)
sdmc:/bo3-nx2/game/                 your disc's files
sdmc:/bo3-nx2/dlc/                  your title update and packs
```

## Play

Hold **R** while starting any game, so that the Homebrew Menu has a game's memory. Choose *Black Ops III*, then
Multiplayer or Zombies. Start the game from its launcher, never `bo3.nro` or `bo3zm.nro` by themselves.

**Do not start homebrew made for the first Switch on a Switch 2.** It can lock the console until a forced restart.

The settings are described in the launcher and in [docs/SETTINGS.md](docs/SETTINGS.md).

## When something goes wrong

Set **Log** to **Detailed** in the launcher's settings, make it happen again, and use **Help and tools > Report a
problem**. Open an issue with `report.txt`, and `bo3.log` if the problem is speed. Never attach game files or the
programs you built.

Please do not take this build's problems to the original project: it does not make or support it.

## How it works

[XenonRecomp](https://github.com/hedge-dev/XenonRecomp) translates the game's PowerPC code into C++. The runtime here
stands in for the console: its system, its sound, and its graphics chip, whose commands and shaders become Vulkan.
What the Switch 2 needed on top is in [docs/BO3-SWITCH2.md](docs/BO3-SWITCH2.md).

| Folder | |
| --- | --- |
| `runtime/` | the console's stand-in, shared with the original project |
| `runtime/switch/` | the console-side parts for Horizon |
| `switch/` | the Switch 2 build, and the launcher in `switch/launcher/` |
| `config/` | where the recompiler finds things in the game |
| `tools/` | the build's own scripts |

Look at the launcher without a console: `switch/launcher/host/build.sh launcher` builds it for Linux, with scripted
buttons and pictures in files (`switch/launcher/host/host.cpp`).

Before a pull request, run `python3 tools/check_clean.py`. It fails on game files, built programs and keys, and runs on
every push.

**Split screen.** The Xbox 360 program is compiled for exactly one player. So the split-screen programs hold the whole
console two or four times over: every symbol of the runtime and of the translated game is copied under another name
(`tools/split_copies.py`), and each copy has its own memory, threads and renderer. They share the graphics device and the
window, and play together over the game's own System Link through a queue in memory (`runtime/split.h`). Each
copy mixes its own sound and the first adds them up; a sound for all, or at a place, is played by one copy only.

## Credits

Made by **HopeGoblin**, on [bo3-recomp](https://github.com/yassinsolim/bo3-recomp) by **yassinsolim** and contributors, at commit
`9655af3`, and on:

- [mw2-recompiled](https://github.com/PaulCombal/mw2-recompiled) by PaulCombal and mw2-android by GuruMachanica, where
  the runtime comes from
- [aw-nx](https://github.com/yassinsolim/aw-nx) by yassinsolim, and aw-nx2, its Switch 2 work by HDErick
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) by hedge-dev, and Xenia's documentation of the console
- [ounce-devkit](https://github.com/ouncebrew/ounce-devkit) by ouncebrew (libounce, OunceVK, libkaihen),
  [devkitPro](https://devkitpro.org) and Mesa's NVK
- the system call check from blur-nx by brendongl

## No donations, please

This port asks for no money and takes none. If you like it, do something kind instead: call your grandma, give an hour
to a food bank, adopt from a shelter. The launcher has thirty such ideas and shows another one each time it opens
(`switch/launcher/kindness.h`). Pull requests with more are welcome, as long as they are things anybody can do and take
no side in politics.

## Licence

GPL-3.0-only ([LICENSE](LICENSE)). Other people's parts keep their own licences ([THIRD_PARTY.md](THIRD_PARTY.md)).
