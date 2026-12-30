# Merrow Island Railway

A railway management and engine-driving game for the Nintendo 3DS (homebrew).
Run the island's lines, look after the track, and take tired engines out on
jobs to make them **First Rate Engines** that work at 100%.

The island, engines, characters, art and music are all original to this project.

## Play
Copy `merrow-railway.3dsx` to `/3ds/` on the SD card and start it from the
Homebrew Launcher. It also runs in the Azahar emulator. For sound on a console
you need `sdmc:/3ds/dspfirm.cdc` (dump it once with the DSP1 homebrew app);
without it the game is silent.

The main menu has three save slots, kept in `/3ds/merrow-railway/`. A save from
version 0.1.0 becomes slot 1, and older saves are brought up to date when loaded. The version number is beside the gear.
The gear opens the options: music, sounds, and a
helper who looks after the coal and water for you.

## In the cab
Every engine has its own cab, with its own windows, dials and fittings. The needles, the regulator handle and the
glow of the fire all follow what the engine is doing. You are due when the clock strikes the hour: the green slice is
the time in hand. It turns amber for the last minute, and red if you are late.
There is about three times as long as a brisk run needs, and being late costs only a few points.

| Control | Action |
|---|---|
| Touch the desk | Swing the regulator, brake and reverser levers; pull the whistle cord; move coal and water from the tender; tap Fill at a station |
| Hold the folded map | Spread it out; let go to fold it. The train keeps going |
| Hold the job card | Read it up close; let go to put it back. The train waits |
| Hold the red Steam button (or ZL / ZR) | Let off steam |
| D-pad up / down | Regulator |
| B (hold) | Gentle brake |
| D-pad left / right | Reverser (when stopped) |
| Y / X / A | Shovel coal / add water / whistle |
| L / R (hold) | Look out of the left / right side |
| L + R together | Look back along the train |
| Circle Pad | Turn your head |
| SELECT | Hold to see the map; uncouple (shunting) |
| START | Pause, or stop the job |
| START, then SELECT | The Testing page, during a job |

## Coal and water
The tender carries coal for the fire and water for the boiler. Shovel coal across (Y) to make steam, and hold
Water (X) to top up the boiler. Cold water cools the boiler a little, so add it a bit at a time. Each job starts with the
tender about half full. While standing at any station, or on the way in to the yard, tap **Fill** on the tender to load up.
**Testing page** (Options, then Testing): hold the chimney smoke clean or dark, choose the weather, make steam build fast, never run out of coal or water,
and show the frame speed. Nothing here is saved, and "Test" shows on the top screen while anything is on.

Chimney smoke shows how well the engine is kept. Clean, oiled and fit, it burns almost white; neglected, it smokes thick and dark.
Too much is as bad as too little, so each gauge is red at both ends. Heap on coal when the fire is full and it chokes: black smoke
and hardly any steam until it burns through. Overfill the boiler and water gets into the cylinders: the chimney spits and the engine
pulls half as hard until you hold Steam to drain it. You get a warning first, and then each costs a couple of points.
A hot fire while standing or coasting builds more steam than you need. When the gauge reaches the red, hold the Steam button
to let some off by the front wheels. Leave it and the safety valve lifts by itself, which wastes water and costs a few points.
Tank engines carry less than engines with a tender. If you run right out, a signalman brings some along, which takes time.
The helper in the options can do all of this for you.

Every stretch of line has its own tunnels, bridges and level crossings, always in the same
places. Whistle at the yellow W board before a crossing. Some bridges have a lower speed limit.
The map shows what is coming: brown for a tunnel, blue for a bridge, a red cross for a crossing.
Along its foot is the whole trip, with a red arrow for the train.

## Jobs
Every engine has its own job, and gets a new one the morning after it is done. A job that is stopped or goes
badly waits for another go.

Passenger, cargo, shunting, express and special runs, plus **rescues**: some trucks, coaches or a little
engine have rolled off into something soft. Fetch Derrick the crane, push him to the red flag, swing the
hook over, lift each one back on to the rails, then take everyone home. Nobody is ever hurt.

Crane: D-pad or the touch buttons swing the jib and move the hook. A hooks on. Lower gently.

## Milestones
Engines and lines are not bought. They arrive when enough different engines have been First Rate and
enough jobs of the right kinds are finished (a score of 40 or more counts). The Lines tab and each locked engine show what is
left. There is no money: servicing keeps an engine in the workshop for a few hours, and the track gang can
do three tasks a day (relaying track or building signals).

## Weather
| Weather | Fit this | Without it |
|---|---|---|
| Snow | Snow plough | Drifts stop you until the crew dig you out |
| Fog | Fog lamp | You see much less of what is ahead |
| Fallen leaves | Rail brushes | Wheels slip and brakes are weak |

Weather also visits whole lines for a day, with a day's warning on the Lines tab. Engines there run slowly
unless one has the right fitting. On a fine day a fitting is just extra weight.

## Roundhouse

Engines you have not met yet wait in their stalls as shadows with a dashed outline.
The Engines tab shows every engine in its stall. Tap one to bring it out on the turntable, then clean it,
oil it or paint its body, trim and wheels.

On the island: L / R change tab, X changes speed, START saves and returns to the title.

## Build
`./build.sh` uses devkitPro's Docker image. With devkitARM installed, run `make`.
`./build-web.sh` makes the browser version in `build/web` (serve that folder over HTTP).
`./make-docs.sh`, run after both builds, copies the browser version and the 3DS file into `docs` for GitHub Pages.
Browser saves and 3DS saves are not interchangeable.
`./test.sh` runs the rules, driving and scene tests on your computer (needs only gcc).
`python3 tools/gen_assets.py` redraws the art and tune, and `python3 tools/make_detail.py` the surfaces for the
3D views in `gfx/surface` (both need numpy and Pillow).

## Code
| File | What it holds |
|---|---|
| `source/core.c` | Lines, engines, track, jobs, milestones, weekly report |
| `source/drive.c` | Engine physics, signals, stations, shunting, scoring |
| `source/scene.c` | The 3D views: light, surfaces, scenery, engines and cabs, built as triangles |
| `source/ui.c`, `source/synth.c` | Shared widgets and sound effects |
| `source/platform.c` | 3DS graphics, touch, sound and storage |
| `web/` | The same layer for browsers, and the page |
| `source/main.c` | Screens and main loop |

`core`, `drive` and `scene` use no 3DS code. Balance numbers are in the tables
at the top of `core.c`. Fonts are Cabin and Limelight (SIL Open Font License, see `fonts/`).
