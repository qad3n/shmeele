#!/usr/bin/env python3

import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

import modlog
import uitest

ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / ".cache" / "smoke"
MIRROR = WORK / "repo"
GAME = WORK / "game"
HEADLESS = WORK / "headless"
GAME_DIR = ROOT / "game"
TOOLS = ROOT / "build" / "tools"
REPORTS = ROOT / ".cache" / "stagefix"
LOG = uitest.USER_DIR / "Logs" / "dolphin.log"

# the smoke dol is built from a copy so the shared build.ninja and build/ stay put
MIRROR_DIRS = ["src", "libs", "config", "orig"]
MIRROR_FILES = ["configure.py", "flake.lock"]
MAGIC = b"SMOK"
WORD = 4

DOLPHIN_OVERRIDES = [
    "Dolphin.DSP.Volume=0",
    "Dolphin.Interface.ConfirmStop=False",
    "Dolphin.Interface.UsePanicHandlers=False",
    "Dolphin.Core.EmulationSpeed=0",
    "Dolphin.Core.SlotA=8",
    "Logger.Logs.OSREPORT=True",
    "Logger.Logs.OSREPORT_HLE=True",
    "Logger.Options.WriteToFile=True",
]

COMPOSITOR = """#!/bin/sh
sway -c "{config}" &
sleep 2
WAYLAND_DISPLAY=wayland-1 Xwayland :78 -geometry 800x600 -noreset &
sleep 2
cd "{home}"
echo $$ > "{pid}"
exec env QT_QPA_PLATFORM=xcb DISPLAY=:78 {command}
"""
SWAY_CONFIG = "output HEADLESS-1 mode 800x600\ndefault_border none\n"


@dataclass
class Options:
    fault: int
    first: int
    last: int
    boot: float
    timeout: float
    mmu: bool


@dataclass
class Row:
    stage: int
    verdict: str = "hang"
    lines: list[str] = field(default_factory=list)


def build_dir(fault: int) -> str:
    return f"build/smoke{fault}"


def dol_path(fault: int) -> Path:
    return MIRROR / build_dir(fault) / "GALE01" / "main.dol"


def mirror() -> None:
    MIRROR.mkdir(parents=True, exist_ok=True)
    sources = [str(ROOT / name) for name in MIRROR_DIRS]
    subprocess.run(["rsync", "-a", "--delete", *sources, str(MIRROR)], check=True)
    (MIRROR / "tools").mkdir(exist_ok=True)
    scripts = [str(path) for path in (ROOT / "tools").glob("*.py")]
    files = [str(ROOT / name) for name in MIRROR_FILES]
    subprocess.run(["rsync", "-a", *files, str(MIRROR)], check=True)
    subprocess.run(["rsync", "-a", *scripts, str(MIRROR / "tools")], check=True)


def build(fault: int) -> Path:
    mirror()
    subprocess.run(
        [
            sys.executable,
            "configure.py",
            "--non-matching",
            "--smoke",
            str(fault),
            "--build-dir",
            build_dir(fault),
            "--binutils",
            str(ROOT / "build" / "binutils"),
            "--compilers",
            str(ROOT / "build" / "compilers"),
            "--dtk",
            str(TOOLS / "dtk"),
            "--objdiff",
            str(TOOLS / "objdiff-cli"),
            "--sjiswrap",
            str(TOOLS / "sjiswrap.exe"),
            "--wrapper",
            str(TOOLS / "wibo"),
            "--no-progress",
            "--no-compile-commands",
        ],
        cwd=MIRROR,
        check=True,
    )
    # configure.py includes generated files from build/GALE01/include whatever the build dir
    include = MIRROR / "build" / "GALE01"
    include.mkdir(parents=True, exist_ok=True)
    generated = ROOT / "build" / "GALE01" / "include"
    subprocess.run(
        ["rsync", "-a", "--delete", str(generated), str(include)], check=True
    )
    dol = dol_path(fault)
    subprocess.run(["ninja", str(dol.relative_to(MIRROR))], cwd=MIRROR, check=True)
    return dol


def dolphins() -> list[str]:
    result = subprocess.run(
        ["pgrep", "-a", "dolphin-emu"], capture_output=True, text=True
    )
    return result.stdout.splitlines()


def check_idle() -> None:
    running = dolphins()
    if not running:
        return
    if any(str(uitest.USER_DIR) not in line for line in running):
        sys.exit("a dolphin outside .dolphin-test runs: the user is playing")
    sys.exit("the test dolphin already runs")


# dolphin boots a dol from an extracted disc when sys/ sits beside files/
def prepare_game(dol: Path, first: int) -> Path:
    sys_dir = GAME / "sys"
    sys_dir.mkdir(parents=True, exist_ok=True)
    for path in (GAME_DIR / "sys").iterdir():
        if path.is_file() and path.suffix != ".dol":
            shutil.copy2(path, sys_dir / path.name)
    files = GAME / "files"
    if not files.is_symlink():
        files.symlink_to(GAME_DIR / "files")
    data = bytearray(dol.read_bytes())
    at = data.find(MAGIC)
    if at < 0 or data.find(MAGIC, at + 1) >= 0:
        sys.exit(f"{dol}: smoke start word not found exactly once")
    data[at + WORD : at + 2 * WORD] = first.to_bytes(WORD, "big", signed=True)
    target = sys_dir / "main.dol"
    target.write_bytes(data)
    return target


def launch(dol: Path, mmu: bool) -> subprocess.Popen:
    uitest.prepare()
    run_dir = HEADLESS / "run"
    for name in ("run", "config/sway", "state", "data", "cache"):
        (HEADLESS / name).mkdir(parents=True, exist_ok=True)
    run_dir.chmod(0o700)
    sway = HEADLESS / "config" / "sway" / "config"
    sway.write_text(SWAY_CONFIG)
    command = " ".join(
        [
            "dolphin-emu",
            "-u",
            f'"{uitest.USER_DIR}"',
            "-b",
            *uitest.config_args(DOLPHIN_OVERRIDES),
            *uitest.config_args([f"Dolphin.Core.MMU={mmu}"]),
            "-e",
            f'"{dol}"',
        ]
    )
    inner = HEADLESS / "inner.sh"
    inner.write_text(
        COMPOSITOR.format(
            config=sway, home=HEADLESS, pid=uitest.PID_FILE, command=command
        )
    )
    inner.chmod(0o755)
    env = {
        "HOME": os.environ["HOME"],
        "PATH": os.environ["PATH"],
        "XDG_RUNTIME_DIR": str(run_dir),
        "XDG_CONFIG_HOME": str(HEADLESS / "config"),
        "XDG_STATE_HOME": str(HEADLESS / "state"),
        "XDG_DATA_HOME": str(HEADLESS / "data"),
        "XDG_CACHE_HOME": str(HEADLESS / "cache"),
        "WLR_BACKENDS": "headless",
        "WLR_LIBINPUT_NO_DEVICES": "1",
    }
    return subprocess.Popen(
        ["dbus-run-session", str(inner)],
        env=env,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        start_new_session=True,
    )


def stop(process: subprocess.Popen) -> None:
    for sig, wait in ((signal.SIGTERM, 3.0), (signal.SIGKILL, 1.0)):
        try:
            os.killpg(process.pid, sig)
        except ProcessLookupError:
            break
        time.sleep(wait)
    process.wait()


class Tail:
    def __init__(self) -> None:
        self.offset = LOG.stat().st_size if LOG.exists() else 0

    def lines(self) -> list[str]:
        if not LOG.exists():
            return []
        if LOG.stat().st_size < self.offset:
            self.offset = 0
        with LOG.open("rb") as log:
            log.seek(self.offset)
            text = log.read()
        end = text.rfind(b"\n") + 1
        self.offset += end
        found = []
        for line in text[:end].decode("utf-8", "replace").splitlines():
            parsed = modlog.parse(line)
            if parsed is not None:
                found.append(parsed[1])
            elif "Invalid read" in line or "Invalid write" in line:
                found.append(line.split(": ", 1)[-1])
        return found


def note(row: Row, line: str) -> None:
    if line.startswith("recover caught "):
        row.verdict = "recovered " + line.removeprefix("recover caught ")
    elif line.startswith("smoke stage") and line.endswith("ready"):
        if not row.verdict.startswith("recovered"):
            row.verdict = "ready"
    if not line.startswith("smoke stage"):
        row.lines.append(line)


# one dolphin session, returns the stage it hung on or None when the list ended
def session(dol: Path, rows: dict[int, Row], options: Options) -> int | None:
    tail = Tail()
    process = launch(dol, options.mmu)
    row = None
    deadline = time.time() + options.boot
    try:
        while True:
            for line in tail.lines():
                match = re.match(r"smoke stage (\d+) start", line)
                if match and int(match[1]) > options.last:
                    return None
                if match:
                    row = rows.setdefault(int(match[1]), Row(int(match[1])))
                    deadline = time.time() + options.timeout
                    print(f"stage {row.stage} start", flush=True)
                    continue
                if line == "smoke done":
                    return None
                if row is not None:
                    note(row, line)
            if time.time() > deadline:
                if row is None:
                    sys.exit("smoke did not start: no 'smoke stage' line after boot")
                return row.stage
            time.sleep(0.2)
    finally:
        stop(process)


def report(rows: dict[int, Row], seconds: float, fault: int) -> None:
    out = [
        "| # | verdict | lines |",
        "|---|---|---|",
    ]
    for stage in sorted(rows):
        row = rows[stage]
        lines = "; ".join(row.lines).replace("|", "/")
        out.append(f"| {stage} | {row.verdict} | {lines} |")
    out.append("")
    out.append(f"wall time {seconds:.0f} s")
    text = "\n".join(out)
    print(text)
    name = f"smoke-fault{fault}.md" if fault else "smoke.md"
    REPORTS.mkdir(parents=True, exist_ok=True)
    (REPORTS / name).write_text("# Smoke run\n\n" + text + "\n")


def run(dol: Path, options: Options) -> None:
    rows: dict[int, Row] = {}
    first = options.first
    started = time.time()
    while True:
        check_idle()
        game_dol = prepare_game(dol, first)
        hung = session(game_dol, rows, options)
        if hung is None:
            break
        shutil.copy2(LOG, WORK / f"hang{hung}.log")
        if hung >= options.last:
            break
        print(f"stage {hung} hang, restarting at {hung + 1}", flush=True)
        first = hung + 1
    report(rows, time.time() - started, options.fault)


def main() -> None:
    parser = argparse.ArgumentParser(
        description="load every mod stage in a test dolphin"
    )
    parser.add_argument("command", choices=["build", "run", "all"])
    parser.add_argument(
        "--fault",
        type=int,
        default=0,
        help="1 assert, 2 null read, 3 endless loop on stage 0",
    )
    parser.add_argument("--first", type=int, default=0, help="first stage index")
    parser.add_argument(
        "--boot", type=float, default=60.0, help="seconds to the first stage"
    )
    parser.add_argument("--timeout", type=float, default=45.0, help="seconds per stage")
    parser.add_argument("--last", type=int, default=999, help="last stage index")
    parser.add_argument(
        "--mmu",
        action=argparse.BooleanOptionalAction,
        default=True,
        help="emulate the mmu so bad reads raise exceptions",
    )
    args = parser.parse_args()

    dol = dol_path(args.fault)
    if args.command in ("build", "all"):
        dol = build(args.fault)
    if args.command in ("run", "all"):
        if not dol.exists():
            sys.exit(f"missing {dol}: run build first")
        options = Options(
            args.fault, args.first, args.last, args.boot, args.timeout, args.mmu
        )
        run(dol, options)


if __name__ == "__main__":
    main()
