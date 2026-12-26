# Black Ops III on the Switch 2 (kaiHEN)

bo3-recomp's runtime with the Switch 2 layer of its author's Advanced Warfare port
([aw-nx](https://github.com/yassinsolim/aw-nx)), as HDErick measured it on a console.

## The programs

- `bo3.nro` is the multiplayer, `bo3zm.nro` the zombies, `bo3-nx2.nro` the launcher. The first two are made from title
  update 8's executables, which each makes in memory from the disc's at every start.
- The code is made from version 0.0.8.5, title update 8. The original project's documents call it title update 5, the
  number in every update's header and file name for this disc: that is the disc's version, not the update's. The real
  title update 5 makes 0.0.5.5, and is refused.
- A program cannot start another while it runs. The launcher tells the loader what comes next, and returns.

## Memory

- kaiHEN lets homebrew use only the system calls its loader names, and ends the process at any other with no message.
  `switch/dev/svc_audit.sh` lists the ones a program holds.
- None of them maps one memory at two addresses, which the Xbox 360 does with its physical memory. Every address in
  `0xC0000000..0xDFFFFFFF` is moved to `0xA0000000` where it is used: `switch/mark_stores.sh` and `runtime/mmio_hook.h`
  for the recompiled code, `guest::Fold` for the runtime.
- The game's 4 GB are one block of the heap (`runtime/switch/guest_memory_switch.cpp`).

## The picture

Vulkan is OunceVK, ounce-devkit's build of Mesa's NVK. In play the time goes to the graphics chip, and a large part of it
is the same for every frame whatever is drawn. The Xbox 360 draws in a small, very fast memory and copies each result
out of it; done as it is, that is a lot of memory traffic for this console. So:

- a surface of 2 MB or more has memory of its own, which the driver then compresses (`vk::util::AllocateForSurface`);
- the rectangle the game clears its scene with is a real clear;
- a copy that has not been read for a hundred frames is left out until something reads it (`UnreadResolve`);
- the finished picture is drawn to the window from the surface it was made in (`FrontStands`);
- the display's colour table, the edge smoothing and the scaling to the window are one step (`frame_smooth.frag`);
- a surface with one sample a pixel is copied by drawing it: the driver's copy engine took about half a millisecond for
  each and five for the shadow map (`DrawDepthCopy`, and a blit for colour);
- a draw whose alpha test is off takes its pixel shader without the test, so that hidden pixels are not shaded
  (`vk::shaders::AlphaTestVariants`).

On recorded frames all but the one-step finish give the same picture to the bit; that one differs by less than half a step
of 255 on average.

Pipelines are compiled ahead, behind the menus: the ones of earlier play (`cache/shaders.bin`), a list in the source
(`known_bo3zm.inc`, hashes only), and a second file in the format of the first: `cache/more.bin` for Zombies,
`cache/more-mp.bin` for multiplayer. `tools/shader_list.py` makes one out of the lists several runs left. All of these
files hold the game's shaders, so none can be shared.

Where the chip is late the 3D scene is drawn in a part of its surface and stretched when the game copies it out
(`renderer_scene.cpp`, `MW2_SCENE_DYNAMIC`): down to 58% of its width, 50% at 1080p. The picture stays where it is when
the share changes, but for some pixels at the right and bottom edge, which are stretched a little more
(`scene_share::CutNearEdge`). The HUD and the menus keep every pixel.

The Enhanced picture is added on top (`MW2_PICTURE`, [SETTINGS.md](SETTINGS.md)). `renderer_ambient.cpp` works out how
closed in each point is from the depth the game copies out after its solid things are drawn, at half the scene's size, and
multiplies the scene by it before smoke, glass and fire. `frame_smooth.frag` draws out fine detail with the four texels it
has already read. Neither needs anything of the game's but that depth, and neither uses motion or a network: there is no
DLSS here, whose library is not open to homebrew.

With the log on, `bo3.log` has a table of the chip's time for each part of the picture.

## The profile

The recompiled code is some 40 MB, most of which a match never runs. If `switch/profile/bo3.profdata` (multiplayer) or
`switch/profile/bo3zm.profdata` (Zombies) exists, clang 20 compiles that program's code by it: what play runs lies
together, and its branches fall the way they mostly go. It is a profile of `-fprofile-generate -mllvm
-disable-preinline`, taken from a build of the same `ppc_bo3` code for a PC, with `llvm-profdata merge`. No profile is
part of this repository; without one the code is compiled as before.

## Converted maps

`runtime/bo3_extra_map.cpp` puts a second entry in the list of The Giant's pack. The files are the player's own, in
`game/mods/maps`: `zm_factory.ff` and `zm_factory_patch.ff`, a map made over in The Giant's zone, and
`zm_kino.pictures` for its two pictures. `zm_kino.textures`, if there, holds the map's textures at full size
(`gpu::replace::OpenPack`): the runtime puts each in place of the small one the console's memory has room for. To the game it is The Giant, by a hundred names; the files are used only when
the new entry was the one started. The entry's words are Kino der Toten's, the one map made this way so far. No
converter and no map are part of this repository.

## Without the game

`switch/dev/placeholder_ppc.py` writes stand-in code, and `SKIP_RECOMP=1 COPY_GAME=0 switch/build_bo3.sh` builds with it.
The program links and does not run.
