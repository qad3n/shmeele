# shmeele

A Super Smash Bros. Melee mod built on the [doldecomp/melee](https://github.com/doldecomp/melee) decompilation. With every setting off it plays exactly like vanilla NTSC 1.02. The extras are opt-in and live in the game's own menus, drawn with the game's own font and art.

It runs offline in Dolphin. Slippi, netplay and Gecko codes are not supported.

## Features

- **Stage hazards on or off**, for all stages or one stage at a time. New row in Additional Rules.
- **Stage Select First**: pick the stage before the characters in VS.
- **Custom stages**: extra stage select pages on Z, each stage with its own icon, name and music. Vanilla stages are never replaced.
- **Stage music picker**: press X on a stage to choose its song.
- **Extra costumes**: more colors per character, picked with X/Y like the normal ones. Recolors only, so hurtboxes and moves stay vanilla.
- **Random character card** on the character select screen that keeps the pick hidden until the match.
- **Training display**, a new row on the Deflicker screen in Options: input display, hitboxes, frame data, ledge info, combo counter and frame step.
- **Custom end of match banner**: a match won on exactly 69% says NICE instead of GAME!

Settings save in padding bytes that vanilla saves already have, so your memory card stays compatible with the unmodded game.

Features only apply to VS modes and Training. Classic, Adventure, All-Star, Events and the other 1P modes stay vanilla.

## Play it

You need Linux, Python 3, Dolphin and your own NTSC 1.02 Melee disc (`GALE01`, revision 2). Any Dolphin format works.

Build `dist/meelemod.zip` (see below), copy it to the PC you play on, unzip it and run:

```sh
sh setup.sh
```

It finds your disc, checks it is 1.02, extracts it once to `~/.local/share/meelemod`, applies the mod and adds "Melee Mod" to your app menu. Your disc file is never changed. Run it again to update, or with `--uninstall` to remove it.

## Build it

Set up the decomp first: follow [upstream's instructions](https://github.com/doldecomp/melee#dependencies) for the toolchain and put the vanilla `main.dol` at `orig/GALE01/sys/main.dol`.

Then:

1. Make a venv at `.venv` with the packages in `reqs/` plus `numpy`, `scipy` and `pillow`.
2. Extract your disc to `game/` (`sys/` and `files/` inside it) and copy `game/sys/main.dol` to `game/sys/main.vanilla.dol`.
3. Build, install and launch:

```sh
.venv/bin/python tools/mod.py build install run
```

`./run.sh` does the same thing. Other commands:

| Command | Does |
|-|-|
| `tools/mod.py check` | checks that mod code stays out of the game's code |
| `tools/mod.py restore` | puts the vanilla `main.dol` back |
| `tools/mod.py log` | prints the `mod:` lines from the last Dolphin session |
| `tools/mod.py build package` | writes `dist/meelemod.zip` |

## Adding stages and costumes

Stages and costume packs are third party assets, so they are not in this repo.

```sh
.venv/bin/python tools/stagepack.py import <zip or folder>
.venv/bin/python tools/costumepack.py import <zip or folder>
.venv/bin/python tools/mod.py install
```

`stagepack.py` takes m-ex stage packs, bare `Gr*.dat` reskins and whole m-ex builds. `costumepack.py` takes Nucleus style costume packs and refuses any pack that changes a character's skeleton. `tools/skingen.py` makes new recolors from a small recipe in `skins/`. No rebuild is needed for new stages or costumes.

## How it stays vanilla

All mod code lives in `src/mod/`. Game files only get short calls into it, each wrapped in `#ifndef MUST_MATCH`, so the matching build still produces the exact vanilla `main.dol`. `tools/mod.py check` runs before every build and fails if anything leaks outside those guards, or if mod code calls the game's RNG or its asserting file loader.

## Credits

The decompilation is the work of the [doldecomp/melee](https://github.com/doldecomp/melee) contributors. Melee belongs to Nintendo and HAL Laboratory. This repo has no game data; you need your own disc.
