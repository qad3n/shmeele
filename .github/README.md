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

## How it works

Melee is played competitively, and a lot of its tech comes from quirks in the exact code: frame timing, the order things run in, every RNG call. So the mod doesn't rewrite game logic. Game files get one-line calls into `src/mod/`, and each feature checks its own mode and setting before it does anything. With a feature off, the game runs the same code path, makes the same RNG calls and holds the same state as vanilla.

### Hooks and guards

All mod code lives in `src/mod/`, one folder per system (`core`, `rules`, `stages`, `costumes`, `training`, `css`, `match`). A game file gets at most a guarded call, a condition, or a `#define` that redirects one lookup:

```c
#ifndef MUST_MATCH
    if (modHazards_IsActive(St_Kind_Corneria))
#endif
        grCorneria_801E1348(gobj);
```

Every one of these is wrapped in `#ifndef MUST_MATCH`, so the matching build compiles upstream's code untouched and still produces the vanilla `main.dol`, byte for byte. That also keeps upstream merges small: the decomp changes underneath and the hooks move with it.

`tools/mod.py check` runs before every build. It strips the guarded blocks out of every game file and compares what's left to upstream, so a single stray token fails the build. It also fails on mod code that calls the game's RNG, calls the file loader that asserts on a missing file, or isn't registered in the build.

### Custom stages

A custom stage gets its own stage id (286 and up, past the game's own stage table) but runs on the code of a vanilla base stage. Melee already maps several stage ids onto one piece of stage code, so this follows the game's own pattern. Stage code only ever sees the base id, and only the menus and match rules see the new one.

`tools/stagepack.py` writes everything under file names the mod owns:

- `GrMdNN.dat`: the stage archive
- `audio/mdNN_K.hps`: its music
- `MdList.dat`: one row per stage with its base, flags, track count and name
- `MnSlMod.dat`: icons and name tags

Nothing vanilla is replaced. At runtime:

- The stage list is read once per session into static memory and checked row by row. A bad row turns custom stages off and the menus stay vanilla.
- Three guarded lines in `stage.c` translate the id, one `#define` in `ground.c` swaps the archive name, and one line in `lbaudio_ax.c` swaps the music file.
- m-ex stages that shipped their own setup code get a generic setup instead, built from what the importer read out of that code (which model sets to create, which one has collision, which one is the sky). It swaps a few words of the base stage's descriptor and puts them back at the next stage load. Ground code itself is never patched.
- Stage select pages borrow the 22 vanilla icon slots and swap art in and out, so the cursor, confirm and loading are still vanilla code.
- Music tracks take turns instead of being drawn at random, so no RNG call is added.
- If a custom stage asserts, crashes or hangs while loading or playing, a recovery handler backs out to the title screen instead of freezing. It is only armed on custom stages.

Every pack is checked at build time, and `tools/smoke.py` boots each stage into a match and runs 300 frames.

### Extra costumes

An extra costume is a recolor of a vanilla costume: same skeleton, same mesh layout, new paint. `tools/costumepack.py` compares every pack against its base costume and refuses any change to bones, transforms, constraints or engine flags, since hurtboxes ride those bones. Packs exported with a different mesh get baked onto the vanilla file, so only textures and materials differ. The written file is checked a second time before install. Moves, hitboxes and attributes live in a different file that a costume never touches.

At runtime:

- The game sizes its costume tables for the vanilla colors. The mod builds longer copies in a static pool and swaps them in only for VS modes and Training. At the start of any other mode it puts the game's own tables back, so 1P modes load and count costumes exactly like vanilla.
- Characters that keep per costume tables of their own (Kirby's copy hats, Peach and Pichu parts, Jigglypuff's hat, Game & Watch's color) read them through `modCostumeList_Base`, which answers with the vanilla costume the recolor is built on.
- Portraits are read from disc one at a time when a player changes color, straight into memory reserved per door. Memory use stays the same however many costumes are installed.
- Portrait and stock icon art is swapped in for the draw call only and put back right after, so no animation or free ever touches mod data.

### Loading files

Every file the mod owns loads through `modArchive_Open` in `src/mod/core/archive.c`. The game's own loader stops the game with an assert on a missing file or a full heap. `modArchive_Open` returns NULL instead, logs why, and the feature stays off. Files load when a scene starts, never mid frame.

### Settings

Settings are stored in padding bytes inside vanilla save structures. Zero means vanilla, so an old save loads with everything off, and a save written by the mod still works in the unmodded game. `src/mod/core/savelayout.c` fails the build if any of those offsets move.

## Credits

The decompilation is the work of the [doldecomp/melee](https://github.com/doldecomp/melee) contributors. Melee belongs to Nintendo and HAL Laboratory. This repo has no game data; you need your own disc.
