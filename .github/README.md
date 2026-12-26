# shmeele

A Super Smash Bros. Melee mod I make for my friends and me. It adds skins, stages, music selection and training tools, and touches the gameplay as little as possible. Physics, frame data, inputs and RNG stay vanilla.

It is built on the [doldecomp/melee](https://github.com/doldecomp/melee) decompilation and runs offline in Dolphin. Slippi, netplay and Gecko codes are not supported.

## What it adds

- **Skins**: extra costumes, picked with X/Y like the normal ones.
- **Stages**: custom stages on their own stage select page. Press Z to switch pages.
- **Music**: press X on a stage to pick its song.
- **Training and debug display**: inputs, hitboxes, frame data, ledge info, combo counter and frame step. It is on the Deflicker screen in Options.
- **Rules**: turn stage hazards off (all stages or one at a time), or pick the stage before the characters. Both are in Additional Rules and off by default.
- **Small extras**: a random character card that hides the pick, a NICE banner for winning on 69%, and a new title logo.

These work in VS modes and Training. The 1P modes play like vanilla, and your saves still work in the unmodded game.

## Play

It runs on Windows, macOS and Linux. You need [Dolphin](https://dolphin-emu.org/download), [Python 3.9 or newer](https://www.python.org/downloads) and your own NTSC 1.02 Melee disc.

Unzip `meelemod.zip`, then:

- **Windows**: double click `setup.bat`.
- **macOS and Linux**: run `sh setup.sh` inside the folder.

It finds Dolphin and your disc, installs the mod and adds "Melee Mod" to your Start menu, `~/Applications` or app menu. Your disc file is never changed. Run it again to update, or with `--uninstall` to remove it.

For a phone or another device, `--iso MeleeMod.iso` writes a modded disc image to open in Dolphin there.

## Build

1. Set up the toolchain with [upstream's instructions](https://github.com/doldecomp/melee#dependencies) and put the vanilla `main.dol` at `orig/GALE01/sys/main.dol`.
2. Make a venv at `.venv` with the packages in `reqs/` plus `numpy`, `scipy` and `pillow`.
3. Extract your disc with `.venv/bin/python tools/disc.py extract <disc> game` and copy `game/sys/main.dol` to `game/sys/main.vanilla.dol`.
4. Run `./run.sh` (`run.bat` on Windows) to build, install and launch. If Dolphin is not found, set `MEELEMOD_DOLPHIN` to its path.

On Windows the venv's Python is `.venv\Scripts\python.exe` instead of `.venv/bin/python`.

To make `dist/meelemod.zip` for someone else:

```sh
.venv/bin/python tools/mod.py build package
```

## Add stages and skins

Stage and costume packs are not in this repo. Import your own, no rebuild needed:

```sh
.venv/bin/python tools/stagepack.py import <zip or folder>
.venv/bin/python tools/costumepack.py import <zip or folder>
.venv/bin/python tools/mod.py install
```

## Credits

Thanks to the [doldecomp/melee](https://github.com/doldecomp/melee) contributors for the decompilation. Melee belongs to Nintendo and HAL Laboratory. This repo has no game data.
