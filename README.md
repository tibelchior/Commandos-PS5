# Commandos: Behind Enemy Lines on PS5

A PS5 homebrew port of Pyro Studios' Commandos: Behind Enemy Lines (1998), built from your own GOG copy on top of
[Norther85's static recompilation](https://github.com/Norther85/Commandos-Ammo-Pack-recompilation-win11-mac)
and sp00nz's [pcrecomp](https://github.com/sp00nznet/pcrecomp). The game's x86 program is translated to C on your
computer and compiled for the console.

**No game files or recompiled game code are in this repository.**

## Status

Runs on a console: missions, speech and the 1280x720 picture work. The game has not been played from start to
finish. Network play is not offered. Beyond the Call of Duty is not part of this port yet.

## You need

- A PS5 able to run homebrew from `/data/homebrew`.
- The GOG installer of *Commandos: Behind Enemy Lines* (its language is the game's). The port is made for the
  `comandos.exe` with SHA-256 starting `349fab97`.
- To build: macOS or Linux with Docker, `git`, `python3`, `curl`, `rsync` and `innoextract`, and about 20 GB free.

## Build

    ./build.sh toolchain   # once, 1-2 hours: PS5 SDK, RADV and signing tool, in a Docker volume
    GOG_DIR=/path/to/installer ./build.sh lift
    ./build.sh title
    ./build.sh package

Copy `dist/PPSA94100` to `/data/homebrew/PPSA94100`. The log is `data/commandos.log`.

## Controls

| Pad | Game |
| --- | --- |
| Left stick | Move the pointer |
| Right stick | Scroll the map |
| Cross / Circle | Left / right click |
| Circle held + left stick | Draw a box to select several commandos |
| Triangle | Stand up / crawl |
| Square | Next thing in the knapsack (weapons, tools) |
| L2 / R2 | Previous / next commando, round and round |
| D-pad up / down / right | Hand (H) / knife (X) / pistol (G) |
| D-pad left | His speciality: rifle, uniform, harpoon, decoy, bomb ... or first aid |
| L1 held | Ctrl (fire from a vehicle) |
| R1 held | Shift (see an enemy's view) |
| L3 / R3 | Zoom in / out |
| Options | Menu (Esc) |
| Touchpad click | Picture settings (F10) |
| L1 + Options / L1 + touchpad | Quick save / quick load |
| L1 + R2 | Game speed: 20 (the game's own), 25 or 30 frames a second |
| L1 + D-pad left / right | Help (F1) / knapsack side (Tab) |
| L3 + R3 | Performance panel |

Clicking the name of a saved game or of a player with Cross opens an on-screen keyboard: Cross types, Square
deletes, Triangle is a space, L1 changes case, R1 or Options is OK, Circle cancels.

A USB mouse and keyboard work as on a PC (create `data/no-kbm` to turn that off).

## What is here

| Path | Is |
| --- | --- |
| `build.sh`, `tools/`, `docker/` | The build: unpack, recompile, cross-compile, package |
| `ps5/glue/` | Console code: display, sound, pad, keyboard, guest memory |
| `ps5/glue/ps5_game.c` | What the pad reads from the game and asks of it (addresses of `comandos.exe`) |
| `ps5/shim/` | A small SDL_ttf stand-in on stb_truetype |
| `patches/commandos-ps5.patch` | Changes to the recompilation project's runtime, applied to the pinned commit |

See [LICENSING.md](LICENSING.md) and [NOTICE.md](NOTICE.md).
