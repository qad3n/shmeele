#!/usr/bin/env python3
"""Installs meelemod from your own Melee disc and starts it in Dolphin."""

from __future__ import annotations

import argparse
import hashlib
import os
import shlex
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Callable, NoReturn, TypeVar

import disc
import dolphin
import dolpatch

HERE = Path(__file__).resolve().parent
PACKAGE = HERE.parent
PATCH = HERE / "meelemod.patch"
MOD_FILES = PACKAGE / "files"
TITLE = "Melee Mod"
DISC_KIND = "NTSC 1.02 Melee disc (GALE01, revision 2)"

# every file name the mod owns, removed first so dropped stages and costumes leave
OWNED = (
    "GrMd[0-9][0-9].dat",
    "MdList.dat",
    "MnSlMod.dat",
    "IfMod.dat",
    "GmTtMod.dat",
    "Pl[A-Z][a-z]Md[0-9]*.dat",
    "MdCoList.dat",
    "MnSlCoMd.dat",
    "IfCoMd.dat",
    "audio/md[0-9][0-9]_[0-9].hps",
    "audio/mdwolf.ssm",
)

DESKTOP_ENTRY = """[Desktop Entry]
Type=Application
Name={title}
Comment=Super Smash Bros. Melee with meelemod
Exec=sh "{script}"
Icon=dolphin-emu
Categories=Game;
"""

# values come in as environment variables, so no path needs quoting
SHORTCUT_SCRIPT = """
$ErrorActionPreference = 'Stop'
$link = (New-Object -ComObject WScript.Shell).CreateShortcut($env:MOD_LINK)
$link.TargetPath = $env:MOD_PROGRAM
$link.Arguments = $env:MOD_ARGUMENTS
$link.WorkingDirectory = $env:MOD_FOLDER
$link.Save()
"""

Found = TypeVar("Found")


def data_folder() -> Path:
    if dolphin.WINDOWS:
        return Path(os.environ["LOCALAPPDATA"])
    if dolphin.MACOS:
        return dolphin.HOME / "Library" / "Application Support"
    return dolphin.xdg("XDG_DATA_HOME", ".local/share")


def launcher_path() -> Path:
    if dolphin.WINDOWS:
        menu = Path(os.environ["APPDATA"], "Microsoft", "Windows", "Start Menu")
        return menu / "Programs" / f"{TITLE}.lnk"
    if dolphin.MACOS:
        return dolphin.HOME / "Applications" / f"{TITLE}.command"
    return data_folder() / "applications" / "meelemod.desktop"


DEST = data_folder() / "meelemod"
GAME = DEST / "game"
GAME_DOL = GAME / "sys" / "main.dol"
VANILLA_DOL = GAME / "sys" / "main.vanilla.dol"


def say(text: str) -> None:
    print(f"meelemod: {text}", flush=True)


def die(text: str) -> NoReturn:
    sys.exit(f"meelemod: {text}")


def unquote(answer: str) -> str:
    """The path of a file dragged into the window, which comes quoted or escaped."""
    if dolphin.WINDOWS:
        return answer.strip('"')
    try:
        return " ".join(shlex.split(answer))
    except ValueError:
        # a typed name with an apostrophe
        return answer


def ask(question: str, accept: Callable[[str], Found | None]) -> Found | None:
    """Asks until an answer fits. An empty one, or no one to ask, gives None."""
    while sys.stdin.isatty():
        answer = unquote(input(f"{question}, or press Enter to stop: ").strip())
        if not answer:
            break
        found = accept(answer)
        if found is not None:
            return found
        say(f"that does not work: {answer}")
    return None


def is_clean(path: Path) -> bool:
    """Other mods keep the game id, so a readable disc is checked by its main.dol."""
    return disc.is_melee(path) and disc.dol_sha1(path) in (None, dolpatch.VANILLA_SHA1)


def disc_at(text: str) -> Path | None:
    path = Path(text).expanduser()
    return path if is_clean(path) else None


def pick_dolphin(chosen: str | None) -> dolphin.Dolphin:
    found = dolphin.find(chosen)
    if found is None and chosen is None:
        say("Dolphin not found, get it from https://dolphin-emu.org/download")
        found = ask("Drag the Dolphin program here", dolphin.find)
    if found is None:
        die("Dolphin not found, install it or pass --dolphin PATH")
    return found


def pick_disc(chosen: str | None, emulator: dolphin.Dolphin | None) -> Path:
    if chosen:
        return disc_at(chosen) or die(f"{chosen} is not a clean {DISC_KIND}")
    say("looking for your Melee disc...")
    listed = emulator.game_folders() if emulator else []
    for folder in [PACKAGE, *listed, *dolphin.user_folders()]:
        for path in dolphin.walk(folder, dolphin.SEARCH_DEPTH):
            if path.suffix.lower() in disc.SUFFIXES and is_clean(path):
                return path
    say(f"found no clean {DISC_KIND}")
    return ask("Drag your disc file here", disc_at) or die("no disc, pass its path")


def is_vanilla(dol: Path) -> bool:
    if not dol.is_file():
        return False
    return hashlib.sha1(dol.read_bytes()).hexdigest() == dolpatch.VANILLA_SHA1


# the game is extracted once, later runs only patch it again
def extract(source: Path, emulator: dolphin.Dolphin | None) -> None:
    say(f"using {source}")
    say(f"extracting the game to {GAME}, about 1.4 GB...")
    partial = DEST / "game.tmp"
    if partial.exists():
        shutil.rmtree(partial)
    disc.extract(source, partial, emulator.tool_folders() if emulator else [])
    dol = partial / "sys" / GAME_DOL.name
    if not is_vanilla(dol):
        shutil.rmtree(partial)
        die(f"{source} is not a clean {DISC_KIND}")
    shutil.copyfile(dol, dol.with_name(VANILLA_DOL.name))
    if GAME.exists():
        shutil.rmtree(GAME)
    partial.rename(GAME)


def install_mod() -> None:
    say("installing the mod...")
    patch = dolpatch.read_patch(PATCH)
    GAME_DOL.write_bytes(dolpatch.apply_patch(VANILLA_DOL.read_bytes(), patch))
    files = GAME / "files"
    for pattern in OWNED:
        for old in files.glob(pattern):
            old.unlink()
    if MOD_FILES.is_dir():
        shutil.copytree(MOD_FILES, files, dirs_exist_ok=True)


def write_script(path: Path, command: list[str]) -> None:
    line = f"cd {shlex.quote(str(DEST))} && exec {shlex.join(command)}"
    path.write_text(f"#!/bin/sh\n{line}\n", encoding="utf-8")
    path.chmod(0o755)


def write_launcher(command: list[str]) -> None:
    launcher = launcher_path()
    launcher.parent.mkdir(parents=True, exist_ok=True)
    if dolphin.WINDOWS:
        values = {
            "MOD_LINK": str(launcher),
            "MOD_PROGRAM": command[0],
            "MOD_ARGUMENTS": subprocess.list2cmdline(command[1:]),
            "MOD_FOLDER": str(DEST),
        }
        subprocess.run(
            ["powershell", "-NoProfile", "-Command", SHORTCUT_SCRIPT],
            env={**os.environ, **values},
            check=True,
        )
    elif dolphin.MACOS:
        write_script(launcher, command)
    else:
        script = DEST / "play.sh"
        write_script(script, command)
        launcher.write_text(
            DESKTOP_ENTRY.format(title=TITLE, script=script), encoding="utf-8"
        )


def uninstall() -> None:
    if DEST.exists():
        shutil.rmtree(DEST)
    launcher_path().unlink(missing_ok=True)
    say(f"removed {DEST} and the menu entry, your disc and saves are untouched")


def prepare(source: str | None, emulator: dolphin.Dolphin | None) -> None:
    if not is_vanilla(VANILLA_DOL):
        extract(pick_disc(source, emulator), emulator)
    install_mod()


def write_iso(args: argparse.Namespace) -> None:
    if args.iso.exists():
        die(f"{args.iso} exists, pick a new name or delete it first")
    # the iso is for another device, so dolphin may be missing here
    prepare(args.disc, dolphin.find(args.dolphin))
    say(f"writing {args.iso}, about 1.6 GB...")
    disc.build(GAME, args.iso)
    say("done, open that file in Dolphin on the other device")


def install(args: argparse.Namespace) -> None:
    emulator = pick_dolphin(args.dolphin)
    prepare(args.disc, emulator)
    command = emulator.launch(GAME_DOL)
    write_launcher(command)
    say(f"installed for {emulator.command[0]}")
    say(f"start it next time with {TITLE}: {launcher_path()}")
    if not args.no_launch:
        say("starting Dolphin...")
        # dolphin can drop broken config files where it starts
        subprocess.Popen(
            command,
            cwd=DEST,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            start_new_session=True,
        )


def main() -> None:
    parser = argparse.ArgumentParser(prog="setup", description=__doc__)
    parser.add_argument("disc", nargs="?", help="NTSC 1.02 disc, found when left out")
    parser.add_argument("--dolphin", metavar="PATH", help="the Dolphin to use")
    parser.add_argument(
        "--iso", type=Path, metavar="FILE", help="write a modded iso for another device"
    )
    parser.add_argument("--no-launch", action="store_true", help="only install")
    parser.add_argument("--uninstall", action="store_true", help="remove the mod")
    args = parser.parse_args()
    try:
        if args.uninstall:
            uninstall()
        elif args.iso:
            write_iso(args)
        else:
            install(args)
    except (disc.DiscError, OSError, subprocess.CalledProcessError) as error:
        die(str(error))
    except KeyboardInterrupt:
        die("stopped")


if __name__ == "__main__":
    main()
