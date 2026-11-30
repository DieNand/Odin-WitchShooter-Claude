# Witch Shooter

A small vertical shoot 'em up written in C with raylib, for Windows (and
other desktop systems) and the Sony PSP. A witch on a broom fights six waves
of night creatures and then the boss, Malgrave the Hex Lord.

The game started out in Odin. This C version is a faithful port: same
patterns, same scores, same art and sound. The Odin original is in the git
history (commit `b32c852`).

## Controls

| Action | PC | PSP |
| --- | --- | --- |
| Move | Arrow keys | D-pad or analog stick |
| Shoot (hold) | Z | Cross or Square |
| Start or restart from the end card | Z, Enter or R | START or Cross |
| Change the screen layout | | SELECT |
| Quit | Esc | HOME |

One hit kills you. The glowing dot on the witch is your hitbox. Only that dot
has to avoid bullets.

### PSP screen layouts

The playfield is tall (2:3) and the PSP screen is wide, so SELECT cycles
three layouts:

1. **Normal.** Hold the PSP as usual. The playfield is scaled to the screen
   height in the middle, with score, wave and boss health in side panels.
2. **Vertical, D-pad at the bottom.** Turn the PSP anticlockwise and hold it
   upright. The playfield is half as big again and uses the original layout.
3. **Vertical, D-pad at the top.** The same, turned clockwise.

In the vertical layouts the D-pad and stick turn with the picture: press the
direction you want as seen from where you are holding the PSP.

## Build and run

### Windows

```
build.bat
witch_shooter.exe
```

Needs Visual Studio 2022 or newer with "Desktop development with C++" (it
includes CMake and Ninja). The first build downloads raylib 6.2.

On Linux: `cmake -S . -B build && cmake --build build`, with a C compiler,
CMake and raylib's X11 development packages (on Ubuntu: `libx11-dev
libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev`).
The same commands should work on macOS, but that hasn't been tested.

### PSP

```
build_psp.bat
```

Needs Docker Desktop. It builds inside the [pspdev](https://pspdev.github.io/)
SDK image, which includes the PSP port of raylib, and writes:

- `build-psp\EBOOT.PBP`, the usual homebrew format.
- `build-psp\WitchShooter.cso` and `WitchShooter.iso`, the same game as a
  PSP disc image, for emulators and front-ends that only list `.iso`/`.cso`
  files. `psp/make_cso.py` builds these.

To play on a PSP, copy `EBOOT.PBP` to the memory stick as
`PSP/GAME/WitchShooter/EBOOT.PBP`. Like all homebrew, it needs a PSP running
custom firmware. In the [PPSSPP](https://www.ppsspp.org/) emulator, open any
of the three files.

## The level

1. **Bat Swarm.** Rows of bats drift straight down. Nothing shoots back.
2. **Phantom Serpents.** Ghosts snake down in trains and fire aimed shots.
3. **Pumpkin Bastion.** Pumpkins drop into a V and pulse rings of fire while bats cross the screen.
4. **The Watching Ring.** Two trains of eyes circle on counter-rotating ellipses.
5. **Skull Rain.** Skulls take position, shiver, then dive at where you are. Ghosts strafe across the top.
6. **Witchfire Carousel.** Pumpkin lanterns carried by orbiting bats spray spirals and rings.
7. **Boss: Malgrave, the Hex Lord.** Three phases: rotating rings with aimed fans, a curving spiral galaxy, then an enraged weave with counter-rotating spirals.

Patterns are identical on every run. The game runs on a fixed 60 Hz timestep
and gameplay uses no randomness. Aimed shots still aim at your current position.

## Notes

- There are no asset files. Sprites are pixel-art strings in `src/sprites.c`,
  and the music loop and sound effects are synthesized at startup
  (`src/synth.c`). The PSP menu icon `psp/ICON0.PNG` is rendered from the
  game's own art by `witch_shooter.exe -psp-icon psp/ICON0.PNG`.
- `witch_shooter.exe -autotest` plays the whole level with an invincible
  auto-firing witch and prints wave timings. Add `-shots <dir>` to save a
  screenshot every 5 seconds.
- The PC build was checked against the Odin original: the same `-autotest`
  log, pixel-identical screenshots (gameplay, title, end cards) and
  byte-identical synthesized audio.
- The PSP build was tested in the PPSSPP emulator (1.20.4) with a scripted
  run through the title screen, all three layouts, the controls, a death,
  the end cards and the whole level. It holds 60 fps throughout, the level
  plays out exactly as on PC, and the audio mixer output was checked sample
  by sample. It has not been tried on real PSP hardware.
- On the PSP, startup takes about 3 seconds while the music is synthesized.

## Source layout

| File | Contents |
| --- | --- |
| `src/sim.c` | Simulation: waves, enemies, boss, bullets, player |
| `src/draw.c` | Drawing in 480x720 playfield coordinates |
| `src/sprites.c` | Pixel-art sprites |
| `src/synth.c` | Music and sound effect synthesis |
| `src/gfx.h` | Drawing primitives used by `draw.c` |
| `src/main_desktop.c`, `src/gfx_raylib.c`, `src/audio_raylib.c` | PC entry point, drawing and audio (plain raylib) |
| `src/main_psp.c`, `src/gfx_psp.c`, `src/audio_psp.c` | PSP entry point and screen layouts, batched drawing, audio mixer |
| `psp/make_cso.py` | Packs the PSP build into a disc image (`.iso` and `.cso`) |

The PSP port of raylib has a few gaps that the PSP files work around:

- **Drawing speed.** It draws every quad and text glyph separately, at about
  0.3 ms each on a PSP. A busy frame here has hundreds, so `src/gfx_psp.c`
  collects them into vertex arrays and draws them in a few batches instead
  (about 2 ms per frame in the boss fight).
- **Audio.** It has no audio module, so `src/audio_psp.c` mixes the sound
  itself on the PSP's audio hardware.
- **Textures and render targets.** It needs power-of-two textures, so sprites
  and shapes live in atlases. It has no render textures, so the playfield is
  scaled (and for the vertical layouts rotated) with a camera instead.
