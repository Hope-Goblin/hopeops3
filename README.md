# hopeops3

**Call of Duty: Black Ops III** for Nintendo Switch 2 with kaiHEN. Play multiplayer with bots or
team up in Zombies with up to four players in local split screen.

> [!TIP]
> **[Open the latest release](https://github.com/Hope-Goblin/hopeops3/releases/latest)** and download **`hopeops3-0.7.0-SD.zip`** under **Assets**.
> The SD ZIP includes the launcher and all four game programs. **No compilation required.** The standalone `bo3-nx2.nro` only updates the launcher.

## Install from the SD ZIP

Allow about **20 GB free** on an exFAT SD card. If you're updating, [back up your saves and settings](#a-clean-sd-card-later) first.

1. **Extract the SD ZIP to the root of the card.** You should see `/switch/` and `/bo3-game/` side by side. Merge the `switch` folders if prompted.
2. **Copy your own Xbox 360 disc image** (USA or Europe) **and the entire `4156091D` folder into `/bo3-game/`**, next to `GAME FILES GO HERE.txt`. Keep the folder structure shown below.
3. **Hold R** while starting an installed game to open the Homebrew Menu. Choose **Black Ops III** and press **X** to install. Once the disc is copied, you can keep the ISO or remove it from the card.
4. When the launcher says **READY TO PLAY**, choose **Multiplayer** or **Zombies**.

### Which folder do I use?

| Path on the SD card before installation | What goes there |
| --- | --- |
| `/bo3-game/disc.iso` | Your Black Ops III disc image. The filename can vary. |
| `/bo3-game/4156091D/000B0000/` | **Title Update 8** |
| `/bo3-game/4156091D/00000002/` | **Compatibility Packs 1 and 2** and any optional map packs you own |
| `/switch/` | The SD ZIP puts `bo3-nx2.nro` and the `bo3-nx2/` folder here. Leave them as extracted. |

The installer moves the update and packs into place. Keep a backup of your original files. If you already have an [unpacked disc](#unpack-the-disc-yourself), you can use its folder in place of the ISO.

![The launcher](docs/images/launcher.png)

**Jump to:** [Which version of the game?](#which-version-of-the-game) · [Unpack the disc yourself](#unpack-the-disc-yourself) · [Optional source build](#tutorial) ·
[Split screen](#split-screen) · [Something went wrong](#something-went-wrong) · [Questions](#questions) ·
[For developers](#for-developers)

## Which version of the game?

This matters most, so check it first. It has to be the **Xbox 360** version. PC, PlayStation and Xbox One copies do not
work.

| | What | Exact version | How to recognise it |
| --- | --- | --- | --- |
| **Needed** | The game disc | Xbox 360, **USA/Europe**, 2015 | Has both `default.xex` and `default_zm.xex` |
| **Needed** | Title update | **Title update 8** (version 0.0.8.5) | `tu00000005_00000000`, 116,740,096 bytes |
| **Needed** | Compatibility Pack 1 | the only one | `A92CACF8DF6D9DB1C32970035A6B8B63B09C2F1641`, 1.93 GB |
| **Needed** | Compatibility Pack 2 | the only one | `4FD64D1A99FF002F54CEE0FE922808E1D2D21A5341`, 35 MB |
| Optional | The Giant (Zombies map). Kino der Toten needs it too | | `2CCE693B22906AC3DC61772C3A0CABCCD1DA0C8F41`, 639 MB |
| Optional | Other map packs | | Put them in too. The game reads them, but they are less tested |

The long names and sizes are from one USA/Europe console. If your packs have other names, go by their titles in the Xbox
360's storage settings; the launcher also shows which packs it found.

**Careful with the title update.** Every update for this disc has the same file name, `tu00000005_00000000`, whichever
one it is. The "5" does not mean update 5. Check the size against the table above.

You find the update and the packs on the drive of the Xbox 360 you play the game on:

```
Content\0000000000000000\4156091D\
    000B0000\   the title update
    00000002\   the Compatibility Packs and map packs
```

### In which form?

| You have | Accepted | What to do with it |
| --- | --- | --- |
| **A disc image** (`.iso`) | **Yes** | Copy it directly into `/bo3-game/` on the SD card |
| **The disc's files in a folder** (`default.xex`, `default_zm.xex`, many `.ff` and `.xpak`) | **Yes** | Copy the folder into `/bo3-game/` on the SD card |
| The disc as a `.7z`, `.zip` or `.rar` | After unpacking | Unpack it first. What comes out is one of the two above |
| **The update and the packs**, as the Xbox 360 keeps them (long names without an ending) | **Yes, as they are** | Keep them in the `4156091D` folder, and paste that into `bo3-game` on the SD card |
| The update or packs as `.zip` | After unpacking | Unpack the `.zip`, but not the file inside it |
| A game installed on, or downloaded to, an Xbox 360 (a folder with `.data` files) | No | Only the disc works |

<details>
<summary>Check your disc's files exactly (SHA-256)</summary>

| File | SHA-256 |
| --- | --- |
| `default.xex` | `e64ed5fa25ca8c97d3970efc9b0d17bc32253cc43dbf9f5f96637aada064d8bb` |
| `default_zm.xex` | `d0eb63c97f69cf14ecaf5171429fa4afcce6f0fd5ca3d774c7a0af343f33fe4e` |

In PowerShell: `Get-FileHash default.xex`. Title ID `4156091D`, media ID `33B8D0AD`. The optional source build also checks these files.
</details>

## Unpack the disc yourself

You do not have to: the launcher unpacks the `.iso` on the console. Doing it on your computer instead means that the
image never goes on the SD card. The disc's files are about 4 GB, the image about 8.7 GB, and installing them only moves
them, which is quick.

7-Zip and Windows' own **Mount** do not show the game's files, because an Xbox 360 disc has a file system of its own.
This project has a small script that reads it. It only needs [Python 3](https://www.python.org/downloads/).

1. Press the green **Code** button at the top of this page, then **Download ZIP**, and unpack it.
2. Open the unpacked folder, click its address bar, type `cmd` and press Enter.
3. Type this with your own paths. The second one is a new folder for the files:

   ```bat
   py tools\xdvdfs.py "C:\bo3\disc.iso" "C:\bo3\disc"
   ```

   On Linux: `python3 tools/xdvdfs.py disc.iso disc`. If it stops, run the same line again: it keeps the files that are whole.
4. Check that `default.xex` and `default_zm.xex` are directly in the new folder.
5. Copy that folder into `bo3-game` on the SD card, beside your `4156091D` folder:

   ```
   SD card
   └── bo3-game\
       ├── disc\                    default.xex, default_zm.xex, many .ff and .xpak
       └── 4156091D\                your update and packs
   ```
6. Start the launcher and press **X**.

Do not unpack the title update or the packs. The game reads them as they are.

<a id="tutorial"></a>

## Optional source build

The [SD ZIP](#install-from-the-sd-zip) is ready to play with your own game files. Expand this section only if you want to build the port yourself.

<details>
<summary>Optional build from source on Windows or Linux</summary>

### Before you start

- [ ] A Switch 2 that already runs homebrew through [kaiHEN](https://github.com/ouncebrew)
- [ ] About 20 GB free on its SD card, which has to be exFAT (10 GB once the disc image is deleted again)
- [ ] A Windows PC with 16 GB of memory and 60 GB free (Linux works too, see step 4)
- [ ] The files from the table above

### Step 1. Install Docker Desktop

Get it from [docker.com](https://www.docker.com/products/docker-desktop/), install it and **start it**. It holds all the
tools the build needs, so you do not have to install anything else.

### Step 2. Download this project

Press the green **Code** button at the top of this page, then **Download ZIP**. Unpack it somewhere simple, such as
`C:\hopeops3`.

### Step 3. Put your files together

For example:

```
C:\bo3\disc.iso          your disc's image (a folder with the disc's files is fine too)
C:\bo3\4156091D\         the folder from your Xbox 360, with the update and both packs
```

### Step 4. Build

Open the project's folder, click its address bar, type `cmd` and press Enter. In the black window, type this with your
own paths:

```bat
build.bat "C:\bo3\disc.iso" "C:\bo3\4156091D"
```

First it sets up its tools. Then it checks your files, and stops with a message if one is the wrong version. After that
**it works for hours the first time**, because it translates and compiles the whole game. Leave it running. If it stops, run the same line again: it
goes on from where it was.

<details>
<summary>On Linux</summary>

```sh
docker build -t hopeops3 .
docker run --rm -v "$PWD:/port" -v /path/to/disc:/game:ro -v /path/to/4156091D:/dlc:ro \
    -e GAME=/game -e DLC=/dlc hopeops3 bash switch/build_bo3.sh
```
</details>

### Step 5. Copy to the SD card

1. In `out\sd` are two folders, `switch` and `bo3-game`. Copy both to the **root** of the SD card.
2. Paste your disc image and your `4156091D` folder into `bo3-game` on the card.

```
SD card
├── switch\
│   ├── bo3-nx2.nro               the launcher
│   └── bo3-nx2\bin\              the game programs you built
└── bo3-game\
    ├── disc.iso                  your disc's image
    └── 4156091D\                 your update and packs
```

### Step 6. Play

1. On the Switch 2, **hold R while you start any game**. The Homebrew Menu opens. Holding R is important: without it there
   is not enough memory.
2. Choose **Black Ops III**.
3. Press **X** to install what is in `bo3-game`. That takes some minutes, and only happens once. The launcher then asks
   whether to delete the disc image from the card. **Keep it** is chosen until you move to **Delete it**.
4. The bar at the bottom should say **READY TO PLAY**. If not, it shows what is missing.
5. Choose **Multiplayer** or **Zombies**. Have fun!

The picture can stop for a moment the first time something new appears. That gets better as you play.

> **Never start homebrew made for the first Switch on a Switch 2.** It can lock the console until you force a restart.

</details>

### A clean SD card later

Extract the SD ZIP again and repeat the installation steps at the top of this page. If you built from source,
use your saved `out\sd` folder instead of the ZIP.

Your progress is in `switch\bo3-nx2\saves` and your settings in `switch\bo3-nx2\.env`. Copy both before you wipe a card.
Copy `switch\bo3-nx2\cache` too: it holds the shaders compiled for your console. Without it they are compiled again as
you play, and the game loads slower until that is done.

**Upgrading from before 0.6.0?** If your game is in `/bo3-nx2/` at the root of the card, it still works there.
Back up `saves/` and `.env` in that folder. To update only the launcher, copy `bo3-nx2.nro` to `/switch/`.

## Split screen

Zombies for 2 to 4 players on one console, which the Xbox 360 version never had.

1. Give each player a full controller: a Pro Controller or a pair of Joy-Con. One Joy-Con on its side has too few buttons.
2. In the launcher: **Settings > Zombies players**, then 2, 3 or 4.
3. Start **Zombies** and wait. The lobby opens and the others join it **by themselves**. When every name is there, player 1
   picks the map and starts.

Do not choose **Multiplayer** in the game's menu here: that is the other game mode, which has no split screen.

It is new. In a first test on a Switch 2, two players ran at about 60 fps. Three and four have not been measured.

## Something went wrong

The Docker and build messages apply only to the [optional source build](#tutorial).

| What you see | What to do |
| --- | --- |
| A program in `bin/` is missing | Extract the full SD ZIP again. Keep all four `.nro` files in `/switch/bo3-nx2/bin/`. |
| The launcher says something is still missing | Check [the paths on your card](#which-folder-do-i-use), add the missing files to `/bo3-game/` and press **X**. |
| `Start Docker Desktop first.` | Open Docker Desktop, wait until it is running, and build again |
| `This disc's default.xex is not the USA/Europe disc's` | Your disc is another version. This port cannot use it |
| `This is title update …, and the port is made for title update 8` | Wrong update with the right name. See [the table](#which-version-of-the-game) |
| `has no title update package` | Point the build at the `4156091D` folder itself |
| The build stops with `Killed` | Not enough memory. Type `set JOBS=1`, press Enter, and build again |
| Launcher: `Not enough memory` | Close it, then hold **R** while starting a game to open the Homebrew Menu |
| It is slow | **Settings**: leave Dynamic resolution on, turn Multisampling off, then choose 720p |

Still stuck? In the launcher, set **Settings > Log** to **Detailed**, make it happen again, then use **Help and tools >
Report a problem**. Open an issue here with `report.txt`, and `bo3.log` if it is about speed. Never attach game files or
the programs you built.

Please do not take this port's problems to the original projects: they do not make or support it.

## Questions

**Do I need to compile anything?** No. The [latest SD ZIP](https://github.com/Hope-Goblin/hopeops3/releases/latest) includes the launcher and the game programs for multiplayer and Zombies. You supply your [Xbox 360 disc, update and packs](#which-version-of-the-game).

**How do I update?** Back up your saves and settings, then copy the `switch` folder from the latest SD ZIP to the root of the card. If you built from source, use the `switch` folder in `out\sd`.
Merge the folders and replace the older program files. For a launcher-only update, copy `bo3-nx2.nro` to `/switch/`
or choose **Help and tools > Check for updates** if your launcher offers it.

**Does it have the campaign?** No. The Xbox 360 version never had one.

**How well does it run?** One measured Zombies session averaged 57 fps, with 43 at the lowest, at 1080p with Multisampling
and Edge smoothing on. That was before the Enhanced picture was added. 720p is lighter.

**Which maps work?** Shadows of Evil and The Giant play from start to game over. Multiplayer plays with bots.

**Can we play over a network?** There are settings for the local network and for a relay server, carried over from the
original project.

**What do the settings do?** The launcher explains each one, and [docs/SETTINGS.md](docs/SETTINGS.md) lists them all.

## For developers

<details>
<summary>How it works, and what is where</summary>

To enable launcher updates in a local build, run `set PROJECT_URL=https://github.com/Hope-Goblin/hopeops3`
before `build.bat` in the same Command Prompt.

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
</details>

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

## Licence and legal

GPL-3.0-only ([LICENSE](LICENSE)). Other people's parts keep their own licences ([THIRD_PARTY.md](THIRD_PARTY.md)).

This is an unofficial fan project. It is not made, approved or supported by Activision, Treyarch, Microsoft or Nintendo,
and the names belong to their owners.
