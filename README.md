# Merrow Island Railway

A railway management and engine-driving game for the Nintendo 3DS (homebrew).
Run the island's lines, look after the track, and take tired engines out on
quests to make them **First Rate Engines** that work at 100%.

The island, engines, characters, art and music are all original to this project.

## Play
Copy `merrow-railway.3dsx` to `/3ds/` on the SD card and start it from the
Homebrew Launcher. It also runs in the Azahar emulator. For sound on a console
you need `sdmc:/3ds/dspfirm.cdc` (dump it once with the DSP1 homebrew app);
without it the game is silent. Saves live in `/3ds/merrow-railway/`.

## In the cab
| Control | Action |
|---|---|
| Touch levers | Regulator, brake, reverser |
| D-pad up / down | Regulator |
| B (hold) | Gentle brake |
| D-pad left / right | Reverser (when stopped) |
| Y / X / A | Shovel coal / add water / whistle |
| L / R (hold) | Look out of the left / right side |
| Circle Pad | Turn your head |
| SELECT | Uncouple (shunting) |
| START | Pause |

On the island: L / R change tab, X changes speed, START saves and returns to the title.

## Build
`./build.sh` uses devkitPro's Docker image. With devkitARM installed, run `make`.
`./test.sh` runs the rules, driving and scene tests on your computer (needs only gcc).
`python3 tools/gen_assets.py` redraws the art and tune (needs numpy and Pillow).

## Code
| File | What it holds |
|---|---|
| `source/core.c` | Lines, engines, track, money, quests, weekly report |
| `source/drive.c` | Engine physics, signals, stations, shunting, scoring |
| `source/scene.c` | The 3D view, built as triangles |
| `source/platform.c` | 3DS graphics, touch and sound |
| `source/main.c` | Screens and main loop |

`core`, `drive` and `scene` use no 3DS code. Balance numbers are in the tables
at the top of `core.c`. Fonts are Cabin and Limelight (SIL Open Font License, see `fonts/`).
