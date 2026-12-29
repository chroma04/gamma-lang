# Gloomreach

A first-person shooter in the early-nineties style, written in Gamma on top of
[`etc/sdl`](../../sdl). Everything in it is made by code when it starts: the textures, the
sky, the creatures, the weapons, the font and the sound. It has three levels.

![Four views from the game](screenshot.png)

## Playing

You need SDL 2 (`sudo apt install libsdl2-dev` or `brew install sdl2`). Then:

```sh
cd examples/gloomreach
gamma build . -o gloomreach --mode=fast
./gloomreach
```

| Key | Action |
|---|---|
| W A S D, arrow keys | move, strafe, turn |
| mouse | turn |
| left click, Ctrl, Space | fire |
| E | open a door, press a switch |
| 1, 2 | pulse pistol, scattergun |
| Shift | run |
| Tab | map |
| F11 | full screen |
| Esc | pause (Q then quits) |

Find the red-lit switch on each level to leave it; it turns green when pressed.
Husks claw, gunners shoot from a distance, brutes do both. Green barrels burst when shot, and acid burns.

## How it works

| File | What it holds |
|---|---|
| `world.gm` | The map: a grid of cells, each with its own floor and ceiling height, light and textures; doors; collision and line of sight |
| `levels.gm` | The three levels, as text |
| `game.gm` | The rules: the player, the creatures and their AI, weapons, items, one step of time |
| `render.gm` | The renderer, the status bar, the map and the screens between levels |
| `art.gm` | The textures, sprites, weapons and font, drawn by code |
| `audio.gm` | The sounds, synthesized, and a mixer |
| `main.gm` | The window, input and the main loop |

The renderer casts one ray per column of the 320 by 200 picture through the grid. As the
ray crosses from cell to cell, it draws the floor and ceiling of the cell it leaves, then
any step up to the next cell's floor or down to its ceiling, and narrows the rows still
open in the column. That gives rooms of different heights, stairs, ledges, pits and open
sky. Every pixel's distance is kept, so creatures and items are hidden by whatever stands
in front of them. It draws about a thousand frames a second on one core.

`./gloomreach --shot frame.ppm --level 2 --at 12,10 --turn 20` saves a frame without
opening a window, and `--bench 500` times the renderer.

### Level format

A level is a `name` line, an optional `facing DEGREES` line (0 faces east, 90 south), then
`map` and the rows of the map, all the same length:

| Character | Cell |
|---|---|
| `#` `%` `=` `T` `W` | walls of brick, stone, metal, machinery, wood |
| `E` | the switch that ends the level (a wall) |
| `.` `,` | room, dark room |
| `:` `;` | open sky, open sky a little higher |
| `_` `^` | low passage, high hall |
| `1` to `5` | steps, 0.15 units each |
| `~` | acid |
| `D` | door |
| `P` | where the player starts |
| `h` `g` `b` | husk, gunner, brute |
| `x` | barrel |
| `+` `a` `s` `r` `S` | medkit, energy cells, shells, armor, scattergun |
| `L` `o` | lamp, pillar |

A thing stands on the terrain to its left, or failing that above it or to its right. `gamma test` checks that each
level parses and that its switch can be reached from the start.
