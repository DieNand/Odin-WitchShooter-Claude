# Witch Shooter

A small vertical shoot 'em up made with Odin and raylib. A witch on a broom
fights six waves of night creatures and then the boss, Malgrave the Hex Lord.

## Controls

| Key | Action |
| --- | --- |
| Arrow keys | Move |
| Z (hold) | Shoot |
| Z / Enter | Start or restart from the end card |
| Esc | Quit |

One hit kills you. The glowing dot on the witch is your hitbox. Only that dot
has to avoid bullets.

## Build and run

```
odin run .
```

or `build.bat` to produce an optimized `witch_shooter.exe`.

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

- There are no asset files. Sprites are pixel-art strings in `main.odin`, and
  the music loop and sound effects are synthesized at startup.
- `witch_shooter.exe -autotest` plays the whole level with an invincible
  auto-firing witch and prints wave timings. Add `-shots <dir>` to save a
  screenshot every 5 seconds.
