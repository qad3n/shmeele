# shmeele

A Super Smash Bros. Melee mod I make for my friends and me. It adds skins, stages, music selection and training tools, and touches the gameplay as little as possible. Physics, frame data, inputs and RNG stay vanilla.

It is built on the [doldecomp/melee](https://github.com/doldecomp/melee) decompilation and runs offline in Dolphin. Slippi, netplay and Gecko codes are not supported.

## Features

- **Extra costumes**: picked with X/Y like the normal ones.
- **Custom stages**: on their own stage select page, press Z to switch. They join random and can be turned off on Random Stage Select. A stage that crashes drops you back to the title screen.
- **Stage music**: press X on a stage to pick its song.
- **Random character card**: on character select, hides the pick until the match.
- **Training display**, on the Deflicker screen in Options:
  - inputs
  - hitboxes and hurtboxes
  - L-cancel and tech timing
  - landing and launch paths
  - frame data
  - ledge info
  - combo counter
  - frame step (Training mode)
- **NICE banner**: ends a match instead of "Game!" when a survivor has 69%.
- **Title logo**: "Melee" reads "ShMelee".

## Changes to the base game

- **Stage hazards** can be turned off, for all stages or one at a time. In Additional Rules, on by default.
- **Stage Select First** picks the stage before the characters. In Additional Rules, off by default.
- **Random stage** never picks the same stage twice in a row. Always on.

These work in VS modes and Training. The 1P modes play like vanilla, and your saves still work in the unmodded game.

## Stages

- Cool Cool Mountain
- Edo Town
- Gerudo Valley
- Great Plateau Tower
- Hyrule Castle 64
- Maple Treeway
- Peach's Castle 64
- Pumpkin Hill
- Shifting Sand Land
- Sky Ruins
- Small Battlefield
- Smashville
- Treasure Hunt
- WarioWare
- Yoshi's Forest

## New models

Extra costumes that play exactly like the character they are on.

| Costume | Character | New voice |
| --- | --- | --- |
| Wolf | Fox | yes |
| Lucina | Marth | yes |
| Daisy | Peach | yes |
| Lucas | Ness | yes |
| Dr. Luigi | Dr. Mario | yes (Luigi's) |
| Shadow Mewtwo | Mewtwo | yes |
| Blastoise | Bowser | yes |
| Raichu | Pikachu | yes |
| Lavender and White, with hats | Jigglypuff | no |
| Cyan and Yellow, with accessories | Pichu | no |

## Skins

105 colors. Metal and Gold are shiny metal, Cosmic is a moving starfield.

- **Bowser**: Glacier, White, Yellow
- **Captain Falcon**: Aqua, Blood Falcon, Phoenix, Yellow
- **Donkey Kong**: Ginger, White, Yellow
- **Dr. Mario**: Lavender, Surgeon, Yellow
- **Falco**: Midnight, Orange, Parrot, Pink, Pink ACE, Shadow
- **Fox**: Midnight, Pink, Purple, Shadow, Yellow
- **Ganondorf**: Gerudo, White, Yellow
- **Ice Climbers**: Berry, Blue, Brown
- **Jigglypuff**: Mint
- **Kirby**: Brown, Lavender, Meta
- **Link**: Cyan, Vio, Yellow
- **Luigi**: Gold, Lavender, Metal, Pumpkin, Yellow
- **Mario**: Aqua, Cosmic, Explorer, Gold, Metal, Pink, White
- **Marth**: Lavender, Rose, Yellow
- **Mewtwo**: Black, Shadow, Yellow
- **Mr. Game & Watch**: Amber, Brown, Cyan, Indigo, Lavender, Lime, Magenta, Orange, Pink, Pink ACE, Purple, Silver, Sky, Teal, White, Yellow
- **Ness**: Black, Pink, Pink ACE, Tangerine
- **Peach**: Black, Red, Rosalina
- **Pichu**: Violet
- **Pikachu**: Black, Detective, White
- **Roy**: Emerald, Obsidian, Pink, Purple
- **Samus**: Aqua, Fusion, White
- **Sheik**: Black, Pink, Snow, Yellow, Zora
- **Yoshi**: Black, Grape, White
- **Young Link**: Fairy, Lavender, Orange
- **Zelda**: Black, Pink, Snow, Yellow, Zora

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
