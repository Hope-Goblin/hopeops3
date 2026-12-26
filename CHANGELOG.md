# Changes

## 0.7.0

- After the disc is copied out of its image, the launcher asks whether to delete the image from the SD card. Nothing is
  deleted unless you choose it, and only an image that was copied whole is offered.
- README: how to unpack the disc on a computer.
- The shaders compiled at the first start are saved at once. Before, a game closed in its first two minutes compiled them
  all again at the next start, about 30 seconds of black screen.
- Dynamic resolution: where the graphics chip is late, the 3D scene is drawn smaller for as long as it is, at 720p and
  at 1080p, with Multisampling or without. The HUD and the menus keep their size. On by default; **Settings** turns it
  off. Split screen is as it was.
- Multiplayer at 1080p draws the sun's shadow maps at the game's own size. **Settings** has the finer ones.
- Multiplayer prepares the shaders of a list of its own before a map, where there is one: `cache/more-mp.bin`, which
  `tools/shader_list.py` makes out of your own runs. No list keeps one twice.
- The game's render thread sleeps while it waits for the graphics chip, where it held a processor core before.
- The game's recompiled code can be compiled by a profile of real matches (docs/BO3-SWITCH2.md, "The profile").
- The log says every ten seconds how much of a processor core each thread took (`MW2_REPORT_SECONDS=1`).
- A crash leaves a line on the SD card before anything else (`crash-first.txt`).
- A game that stands still leaves where every part of it was (`stopped.txt`).
- A new icon, three plain bars, in the Homebrew Menu and at the top of the launcher.

## 0.6.0

- One folder to paste into: `bo3-game`, at the root of the SD card. Put your disc image (`.iso`), title update 8 and the
  packs there, start the launcher and press **X**. It copies the disc out of the image, and moves the update and the packs.
- The launcher is `switch/bo3-nx2.nro`, and what it keeps is in `switch/bo3-nx2`. A card that has the game in `bo3-nx2`
  at the root still works as it is.
- The build makes the programs alone. `COPY_GAME=1` still puts the game's files beside them.

## 0.5.8

- Three and four players: the program ran out of memory as it started. What no player's console uses of the shared block
  goes back to the heap now, about 3 GB with four. Their matches run at an even 30 frames a second (`MW2_SPLIT_FPS`).
- The Enhanced picture's shade where surfaces meet reads less for the same picture.
- `exit.txt` is written before the program ends, whichever player's console ended it.

## 0.5.7

- Split screen: `where1.txt` and `where2.txt` are only kept with `MW2_RECORDER=1`. Keeping them cost a few frames in the
  first minute of a match.
- Check for updates is only in the launcher when the build was given a project page (`PROJECT_URL`).

## 0.5.6

- Split screen stopped on the console as a match began: the linker had dropped the destructors of every player's copy
  but the first. `tools/split_copies.py` gives them names of their own, and stops the build if any is left without.

## 0.5.5

- Split screen on the console: another player's graphics and sound registers lay in the first player's memory. Each
  console has a place of its own for them now.
- Until a split-screen match has run for a minute, `where1.txt` and `where2.txt` beside the log keep where the threads
  were, for a program that ends without a word (`MW2_RECORDER=0` leaves it out).

## 0.5.4

- 0.5.3 stopped at start in split screen on the console. Another player's identity is now worked out without the
  system's random numbers and without rewriting his profile.

## 0.5.3

- Split screen: the other players join on the console too. The Switch's random numbers were the same in every run, so
  every player had the same identity and nobody heard the others. The same kept two consoles from meeting on a network.

## 0.5.2

- Split screen goes to the Zombies lobby by itself. Before, choosing Multiplayer in the menu there ended the session.

## 0.5.1

- The launcher can look for a newer version of itself on GitHub and install it (Help and tools > Check for updates). It
  goes online only when asked, trusts only a checked connection to GitHub, and replaces the launcher only when the
  download matches the checksum GitHub gives. The game's programs still come from your own build.
- Report a problem shows this project's page.

## 0.5.0

The first public version, on bo3-recomp `9655af3`.

- Multiplayer and Zombies run natively on the Switch 2 under kaiHEN.
- A new launcher: 1080p, with the state of your files, grouped settings, installation from a disc image, a problem
  report and credits.
- The graphics chip moves less memory: surfaces are compressed, copies nobody reads are skipped, and the colour table,
  edge smoothing and scaling to the window are one step.
- Pixel shaders without an alpha test no longer discard, so hidden pixels are not shaded.
- Shaders seen in earlier play are prepared behind the menus. A second list can be read from `cache/more.bin`.
- The green squares in the menu films are gone, in Zombies and in Multiplayer.
- Converted Zombies maps in `game/mods/maps` have their own entry in the map list, beside The Giant.
- The Enhanced picture (`MW2_PICTURE`), all of it computed here and none of it added artwork: shade where surfaces meet,
  worked out of the scene's depth; textures filtered eight ways; detail, contrast and a finer end to dark gradients in the
  last step. Original is one setting away.
- Copies the driver gave to its copy engine are drawn instead, above all the shadow map's (`MW2_COPY_DRAWN`).
- A converted map can bring its textures at their full size, outside the console's memory (`MW2_FINE_TEXTURES`).
- Split screen in Zombies for 2 to 4 players on one console (`MW2_SPLIT`, the launcher's Zombies players).
  Every player's own sounds are heard, and shared ones once.
- A converted map can be joined over the network as well as hosted.
- The launcher has something kind for you to do, a different one each time.
- The log times each part of the picture.
