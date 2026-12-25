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
import modcheck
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
DOLPHIN_LOG = Path.home() / ".local" / "share" / "dolphin-emu" / "Logs" / "dolphin.log"

LOG_OVERRIDES = [
    "Logger.Logs.OSREPORT=True",
    "Logger.Logs.OSREPORT_HLE=True",
    "Logger.Options.WriteToFile=True",
]
# any other configure such as matching smoke or debug builds a different dol
MOD_CONFIGURE = "configure_args = --non-matching"
# without the mmu a bad read is only a dolphin dialog the crash catcher never sees
MMU_OVERRIDE = "Dolphin.Core.MMU=True"
# seconds an old dolphin gets to quit on its own before it is killed
CLOSE_TIMEOUT = 5.0
CLOSE_POLL = 0.1


def config_args(values: list[str]) -> list[str]:
    return [arg for value in values for arg in ("-C", value)]


def require(path: Path, hint: str) -> None:
    if not path.exists():
        sys.exit(f"missing {path.relative_to(ROOT)}: {hint}")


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
        ninja_file.exists() and MOD_CONFIGURE in ninja_file.read_text().splitlines()
    )
    if not configured:
        subprocess.run(
            [sys.executable, "configure.py", "--non-matching"], cwd=ROOT, check=True
        )
    subprocess.run(["ninja"], cwd=ROOT, check=True)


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


# the uitest harness boots the same dol with its own -u user dir and is left alone
def instances() -> list[int]:
    pids: list[int] = []
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue

        try:
            raw: bytes = (entry / "cmdline").read_bytes()
        except OSError:
            continue

        args: list[str] = [
            arg.decode(errors="replace") for arg in raw.split(b"\0") if arg
        ]
        ours: bool = bool(args) and Path(args[0]).name == "dolphin-emu"
        if ours and str(GAME_DOL) in args and "-u" not in args:
            pids.append(int(entry.name))
    return pids


def signal_all(pids: list[int], sig: signal.Signals) -> None:
    for pid in pids:
        try:
            os.kill(pid, sig)
        except ProcessLookupError:
            pass


def close() -> None:
    pids: list[int] = instances()
    if not pids:
        return

    signal_all(pids, signal.SIGTERM)
    deadline: float = time.monotonic() + CLOSE_TIMEOUT
    while time.monotonic() < deadline and any(
        Path(f"/proc/{pid}").exists() for pid in pids
    ):
        time.sleep(CLOSE_POLL)
    signal_all([pid for pid in pids if Path(f"/proc/{pid}").exists()], signal.SIGKILL)
    print(f"closed old dolphin {' '.join(map(str, pids))}")


def run() -> None:
    require(GAME_DOL, "extract the disc into game/")
    close()
    CACHE_DIR.mkdir(exist_ok=True)
    subprocess.run(
        [
            "dolphin-emu",
            *config_args([*LOG_OVERRIDES, MMU_OVERRIDE]),
            "-e",
            str(GAME_DOL),
        ],
        cwd=CACHE_DIR,
        check=True,
    )


def log() -> None:
    require(DOLPHIN_LOG, "run the game once with this tool")
    for line in DOLPHIN_LOG.read_text(errors="replace").splitlines():
        if "mod:" in line:
            print(line)


# file in the bundle, its source and whether it must stay executable
PACKAGE_FILES = [
    ("meelemod.patch", DIST_DIR / "meelemod.patch", False),
    ("install.py", ROOT / "tools" / "dolpatch.py", False),
    ("setup.sh", ROOT / "tools" / "dist_setup.sh", True),
    ("nodtool", ROOT / "tools" / "bin" / "nodtool", True),
    ("README.txt", ROOT / "tools" / "dist_readme.txt", False),
]
PACKAGE_FOLDER = "meelemod"
# mod files go beside the disc files, see tools/dist_setup.sh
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
