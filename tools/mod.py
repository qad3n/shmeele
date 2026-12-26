#!/usr/bin/env python3

import argparse
import os
import shutil
import signal
import subprocess
import sys
import time
import zipfile
from pathlib import Path

import banner
import costumepack
import dolphin
import modcheck
import modlog
import skingen
import stagepack
import titlelogo

ROOT = Path(__file__).resolve().parent.parent
GAME_DIR = ROOT / "game"
GAME_DOL = GAME_DIR / "sys" / "main.dol"
VANILLA_DOL = GAME_DIR / "sys" / "main.vanilla.dol"
BUILT_DOL = ROOT / "build" / "GALE01" / "main.dol"
DIST_DIR = ROOT / "dist"
# dolphin can drop broken config files where it starts, so not in the repo
CACHE_DIR = ROOT / ".cache"

LOG_OVERRIDES = [
    "Logger.Logs.OSREPORT=True",
    "Logger.Logs.OSREPORT_HLE=True",
    "Logger.Options.WriteToFile=True",
]
# the run command prints the log itself, in color
QUIET_OVERRIDE = "Logger.Options.WriteToConsole=False"
FOLLOW_POLL = 0.2
# any other configure such as matching smoke or debug builds a different dol
MOD_CONFIGURE = "configure_args = --non-matching"
DOLPHIN_NAMES = ("dolphin-emu", "dolphin")
WINDOWS_PROCESSES = """
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Get-CimInstance Win32_Process -Filter "Name='Dolphin.exe'" |
    ForEach-Object { "$($_.ProcessId) $($_.CommandLine)" }
"""
# seconds an old dolphin gets to quit on its own before it is killed
CLOSE_TIMEOUT = 5.0
CLOSE_POLL = 0.1


def require(path: Path, hint: str) -> None:
    if not path.exists():
        sys.exit(f"missing {path}: {hint}")


def find_dolphin() -> dolphin.Dolphin:
    found = dolphin.find()
    if found is None:
        sys.exit(f"dolphin not found, install it or set {dolphin.PATH_VARIABLE}")
    return found


# a pip ninja sits in the venv, which need not be active
def find_ninja() -> str:
    folders = [str(Path(sys.executable).parent), os.environ.get("PATH", "")]
    ninja = shutil.which("ninja", path=os.pathsep.join(folders))
    if ninja is None:
        sys.exit("ninja not found, install it or add it to the venv")
    return ninja


def require_mod() -> None:
    require(BUILT_DOL, "run build first")
    require(VANILLA_DOL, "vanilla backup missing, re-extract the disc")
    if BUILT_DOL.read_bytes() == VANILLA_DOL.read_bytes():
        sys.exit("built main.dol is vanilla, configure with --non-matching and build")


def check() -> None:
    errors = modcheck.run()
    if errors:
        sys.exit("\n".join(f"modcheck: {error}" for error in errors))
    print("modcheck: ok")


def build() -> None:
    check()
    ninja_file = ROOT / "build.ninja"
    configured: bool = (
        ninja_file.exists()
        and MOD_CONFIGURE in ninja_file.read_text(encoding="utf-8").splitlines()
    )
    if not configured:
        subprocess.run(
            [sys.executable, "configure.py", "--non-matching"], cwd=ROOT, check=True
        )
    subprocess.run([find_ninja()], cwd=ROOT, check=True)


def install() -> None:
    require_mod()
    shutil.copy2(BUILT_DOL, GAME_DOL)
    print(f"installed {GAME_DOL.relative_to(ROOT)}")
    stages()
    costumes()
    banners()
    title()


def stages() -> None:
    try:
        stagepack.build()
    except stagepack.PackError as error:
        sys.exit(f"stagepack: {error}")


def costumes() -> None:
    try:
        skingen.build()
        costumepack.build()
    except costumepack.PackError as error:
        sys.exit(f"costumepack: {error}")


# a failed banner or logo only costs that art, the game keeps its own
def banners() -> None:
    try:
        banner.build()
    except banner.BannerError as error:
        print(f"banner: skipped, {error}")


def title() -> None:
    try:
        titlelogo.build()
    except stagepack.PackError as error:
        print(f"titlelogo: skipped, {error}")


def restore() -> None:
    require(VANILLA_DOL, "vanilla backup missing, re-extract the disc")
    shutil.copy2(VANILLA_DOL, GAME_DOL)
    print(f"restored {GAME_DOL.relative_to(ROOT)}")


def processes() -> list[tuple[int, str]]:
    """Id and command line of the running programs, on Windows only of Dolphin."""
    command = ["ps", "-axww", "-o", "pid=,args="]
    if dolphin.WINDOWS:
        command = ["powershell", "-NoProfile", "-Command", WINDOWS_PROCESSES]
    listed = subprocess.run(
        command, check=True, capture_output=True, encoding="utf-8", errors="replace"
    )
    rows = (line.split(maxsplit=1) for line in listed.stdout.splitlines())
    return [(int(row[0]), row[1]) for row in rows if len(row) == 2]


# the uitest harness boots the same dol with its own -u user dir and is left alone
def instances() -> list[int]:
    pids: list[int] = []
    for pid, line in processes():
        program: str = line.split(" -", 1)[0].strip('" ')
        ours: bool = Path(program).stem.lower() in DOLPHIN_NAMES
        if ours and str(GAME_DOL) in line and " -u " not in line:
            pids.append(pid)
    return pids


def stop(pids: list[int], force: bool) -> None:
    for pid in pids:
        if dolphin.WINDOWS:
            options: list[str] = ["/F"] if force else []
            subprocess.run(
                ["taskkill", *options, "/PID", str(pid)], capture_output=True
            )
            continue

        try:
            os.kill(pid, signal.SIGKILL if force else signal.SIGTERM)
        except ProcessLookupError:
            pass


def close() -> None:
    pids: list[int] = instances()
    if not pids:
        return

    stop(pids, force=False)
    deadline: float = time.monotonic() + CLOSE_TIMEOUT
    left: list[int] = instances()
    while left and time.monotonic() < deadline:
        time.sleep(CLOSE_POLL)
        left = instances()
    stop(left, force=True)
    print(f"closed old dolphin {' '.join(map(str, pids))}")


# prints the whole lines past offset and returns where they end
def follow(path: Path, offset: int) -> int:
    if not path.exists():
        return 0

    if path.stat().st_size < offset:
        offset = 0
    with path.open("rb") as log_file:
        log_file.seek(offset)
        text: bytes = log_file.read()
    end: int = text.rfind(b"\n") + 1
    for line in text[:end].decode(errors="replace").splitlines():
        print(modlog.paint(line), flush=True)
    return offset + end


def run() -> None:
    require(GAME_DOL, "extract the disc into game/")
    emulator = find_dolphin()
    close()
    CACHE_DIR.mkdir(exist_ok=True)
    command: list[str] = emulator.launch(GAME_DOL, (*LOG_OVERRIDES, QUIET_OVERRIDE))
    path: Path = emulator.log
    offset: int = path.stat().st_size if path.exists() else 0
    with subprocess.Popen(command, cwd=CACHE_DIR) as process:
        while process.poll() is None:
            offset = follow(path, offset)
            time.sleep(FOLLOW_POLL)
    follow(path, offset)
    if process.returncode != 0:
        raise subprocess.CalledProcessError(process.returncode, command)


def log() -> None:
    path: Path = find_dolphin().log
    require(path, "run the game once with this tool")
    text: str = modlog.last_session(path.read_text(errors="replace", encoding="utf-8"))
    for line in text.splitlines():
        if modlog.parse(line) is not None:
            print(modlog.paint(line))


# file in the bundle, its source and whether it must stay executable
PACKAGE_FILES = [
    ("README.txt", ROOT / "tools" / "dist_readme.txt", False),
    ("setup.bat", ROOT / "tools" / "dist_setup.bat", False),
    ("setup.sh", ROOT / "tools" / "dist_setup.sh", True),
    ("setup/setup.py", ROOT / "tools" / "dist_setup.py", False),
    ("setup/disc.py", ROOT / "tools" / "disc.py", False),
    ("setup/dolphin.py", ROOT / "tools" / "dolphin.py", False),
    ("setup/dolpatch.py", ROOT / "tools" / "dolpatch.py", False),
    ("setup/meelemod.patch", DIST_DIR / "meelemod.patch", False),
]
PACKAGE_FOLDER = "meelemod"
# mod files go beside the disc files, see tools/dist_setup.py
PACKAGE_FILES_DIR = "files"
EXECUTABLE_MODE = 0o755
FILE_MODE = 0o644


def package() -> None:
    require_mod()
    DIST_DIR.mkdir(exist_ok=True)
    subprocess.run(
        [
            sys.executable,
            str(ROOT / "tools" / "dolpatch.py"),
            "create",
            str(VANILLA_DOL),
            str(BUILT_DOL),
            str(DIST_DIR / "meelemod.patch"),
        ],
        check=True,
    )
    archive = DIST_DIR / "meelemod.zip"
    archive.unlink(missing_ok=True)
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as bundle:
        for name, source, executable in PACKAGE_FILES:
            require(source, "missing package file")
            entry = zipfile.ZipInfo(f"{PACKAGE_FOLDER}/{name}")
            entry.compress_type = zipfile.ZIP_DEFLATED
            mode = EXECUTABLE_MODE if executable else FILE_MODE
            entry.external_attr = mode << 16
            bundle.writestr(entry, source.read_bytes())
        for source in [
            *stagepack.installed(),
            *costumepack.installed(),
            *banner.installed(),
            *titlelogo.installed(),
        ]:
            name = source.relative_to(stagepack.FILES_DIR).as_posix()
            entry = zipfile.ZipInfo(f"{PACKAGE_FOLDER}/{PACKAGE_FILES_DIR}/{name}")
            entry.compress_type = zipfile.ZIP_DEFLATED
            entry.external_attr = FILE_MODE << 16
            bundle.writestr(entry, source.read_bytes())
    print(f"packaged {archive.relative_to(ROOT)}")


COMMANDS = {
    "check": check,
    "build": build,
    "install": install,
    "stages": stages,
    "costumes": costumes,
    "banners": banners,
    "title": title,
    "restore": restore,
    "run": run,
    "log": log,
    "package": package,
}


def main() -> None:
    parser = argparse.ArgumentParser(description="melee mod dev loop")
    parser.add_argument("commands", nargs="+", choices=COMMANDS)
    for command in parser.parse_args().commands:
        COMMANDS[command]()


if __name__ == "__main__":
    main()
