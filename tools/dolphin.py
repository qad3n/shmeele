"""Finds Dolphin and its folders on Windows, macOS and Linux. Standard library only, so the installer ships it."""

from __future__ import annotations

import os
import re
import shutil
import string
import subprocess
import sys
from pathlib import Path
from typing import Iterator, NamedTuple

WINDOWS = os.name == "nt"
MACOS = sys.platform == "darwin"

HOME = Path.home()
PATH_VARIABLE = "MEELEMOD_DOLPHIN"
FLATPAK_ID = "org.DolphinEmu.dolphin-emu"
APP_PROGRAM = Path("Contents", "MacOS", "Dolphin")
WINDOWS_PROGRAM = "Dolphin.exe"
LINUX_PROGRAM = "dolphin-emu"
# its old dolphin forks take no -C option
FOREIGN_BUILD = "slippi"

# without the mmu a bad read is only a dolphin dialog the crash catcher never sees
MMU_OVERRIDE = "Dolphin.Core.MMU=True"

USER_FOLDERS = ("Games", "ROMs", "Emulation", "Downloads", "Documents", "Desktop")
SEARCH_DEPTH = 4
PROGRAMS_DEPTH = 2
ISO_PATH = re.compile(r"^ISOPath\d+\s*=\s*(.+?)\s*$", re.MULTILINE)


class Dolphin(NamedTuple):
    command: list[str]
    # holds Dolphin.ini
    config: Path
    log: Path

    def launch(self, dol: Path, overrides: tuple[str, ...] = ()) -> list[str]:
        options = config_args([*overrides, MMU_OVERRIDE])
        return [*self.command, *options, "-e", str(dol)]

    def tool_folders(self) -> list[Path]:
        """Where a release keeps its command line disc tool."""
        return [Path(self.command[0]).parent]

    def game_folders(self) -> list[Path]:
        ini = self.config / "Dolphin.ini"
        if not ini.is_file():
            return []
        text = ini.read_text(encoding="utf-8", errors="replace")
        return [Path(found) for found in ISO_PATH.findall(text)]


def config_args(values: list[str]) -> list[str]:
    return [arg for value in values for arg in ("-C", value)]


def walk(root: Path, depth: int) -> Iterator[Path]:
    """Files under root, at most depth folders down."""
    top = len(root.parts)
    for folder, folders, files in os.walk(root, followlinks=True):
        if len(Path(folder).parts) - top >= depth - 1:
            folders.clear()
        yield from (Path(folder, name) for name in files)


def user_folders() -> list[Path]:
    """Places people keep games in, any letter case and on every Windows drive."""
    roots = [HOME, HOME / "OneDrive"]
    if WINDOWS:
        roots += [Path(f"{letter}:\\") for letter in string.ascii_uppercase]
    wanted = {name.lower(): rank for rank, name in enumerate(USER_FOLDERS)}
    found = []
    for root in roots:
        try:
            names = [path for path in root.iterdir() if path.name.lower() in wanted]
        except OSError:
            # no such drive or an empty one
            continue
        found += sorted(names, key=lambda path: wanted[path.name.lower()])
    return found


def windows_value(key: str, name: str) -> str | None:
    import winreg

    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as handle:
            return str(winreg.QueryValueEx(handle, name)[0])
    except OSError:
        return None


# same order as SetUserDirectory in dolphin's UICommon.cpp
def windows_user_folder(program: Path) -> Path:
    settings = r"Software\Dolphin Emulator"
    shell = r"Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders"
    local = windows_value(settings, "LocalUserConfig") not in (None, "0")
    if local or (program.parent / "portable.txt").exists():
        return program.parent / "User"
    configured = windows_value(settings, "UserConfigPath")
    if configured:
        return Path(configured)
    personal = windows_value(shell, "Personal") or str(HOME / "Documents")
    documents = Path(os.path.expandvars(personal), "Dolphin Emulator")
    if documents.exists():
        return documents
    return Path(os.environ["APPDATA"], "Dolphin Emulator")


def xdg(name: str, default: str) -> Path:
    value = os.environ.get(name, "")
    return Path(value) if value.startswith("/") else HOME / default


def at(program: Path) -> Dolphin:
    """The Dolphin of a program file, with the user folder it picks itself."""
    command = [str(program)]
    if WINDOWS:
        user = windows_user_folder(program)
    elif (program.parent / "portable.txt").exists():
        user = program.parent / "User"
    elif "DOLPHIN_EMU_USERPATH" in os.environ:
        user = Path(os.environ["DOLPHIN_EMU_USERPATH"])
    elif MACOS:
        user = HOME / "Library" / "Application Support" / "Dolphin"
    elif (HOME / ".dolphin-emu").exists():
        user = HOME / ".dolphin-emu"
    else:
        config = xdg("XDG_CONFIG_HOME", ".config") / "dolphin-emu"
        data = xdg("XDG_DATA_HOME", ".local/share") / "dolphin-emu"
        return Dolphin(command, config, data / "Logs" / "dolphin.log")
    return Dolphin(command, user / "Config", user / "Logs" / "dolphin.log")


def flatpak() -> Dolphin | None:
    if not shutil.which("flatpak"):
        return None
    info = subprocess.run(["flatpak", "info", FLATPAK_ID], capture_output=True)
    if info.returncode != 0:
        return None
    root = HOME / ".var" / "app" / FLATPAK_ID
    log = root / "data" / "dolphin-emu" / "Logs" / "dolphin.log"
    return Dolphin(["flatpak", "run", FLATPAK_ID], root / "config" / "dolphin-emu", log)


def program_at(path: Path) -> Path | None:
    """The program behind a file, a release folder or a macOS app."""
    choices = (path, path / APP_PROGRAM, path / WINDOWS_PROGRAM, path / LINUX_PROGRAM)
    return next((choice for choice in choices if choice.is_file()), None)


def is_emulator(program: Path) -> bool:
    """Tells the emulator from KDE's file manager, which has the same name."""
    foreign = FOREIGN_BUILD in str(program).lower()
    return (program.parent / "Sys").is_dir() and not foreign


def windows_programs() -> Iterator[Path]:
    on_path = shutil.which(WINDOWS_PROGRAM)
    if on_path:
        yield Path(on_path)
    variables = ("ProgramFiles", "ProgramFiles(x86)", "LOCALAPPDATA")
    installs = [Path(os.environ[name]) for name in variables if name in os.environ]
    places = [(folder, PROGRAMS_DEPTH) for folder in installs]
    places += [(folder, SEARCH_DEPTH) for folder in user_folders()]
    for folder, depth in places:
        for path in walk(folder, depth):
            if path.name.lower() == WINDOWS_PROGRAM.lower():
                yield path


def find(chosen: str | None = None) -> Dolphin | None:
    """The chosen Dolphin, the one MEELEMOD_DOLPHIN names, or the first installed one."""
    chosen = chosen or os.environ.get(PATH_VARIABLE)
    if chosen:
        program = program_at(Path(chosen).expanduser())
        return at(program) if program else None
    if WINDOWS:
        program = next(filter(is_emulator, windows_programs()), None)
        return at(program) if program else None
    if MACOS:
        apps = (Path("/Applications"), HOME / "Applications")
        program = next(
            filter(None, (program_at(app / "Dolphin.app") for app in apps)), None
        )
        if program:
            return at(program)
    on_path = shutil.which(LINUX_PROGRAM)
    return at(Path(on_path)) if on_path else flatpak()
