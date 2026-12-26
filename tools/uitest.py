#!/usr/bin/env python3

import argparse
import json
import os
import shlex
import signal
import subprocess
import sys
import time
from pathlib import Path

from dolphin import config_args
from mod import GAME_DOL, LOG_OVERRIDES, ROOT

USER_DIR = ROOT / ".dolphin-test"
PIPES_DIR = USER_DIR / "Pipes"
PAD_PIPE = PIPES_DIR / "pad"
PID_FILE = USER_DIR / "dolphin.pid"

# hidden virtual monitor far from the real screens so the test window never shows up
HEADLESS_OUTPUT = "MELEETEST"
HEADLESS_MODE = "1280x1056@60"
HEADLESS_POSITION = "20000x20000"

TAP_SECONDS = 0.1
PID_TIMEOUT_SECONDS = 5.0
SHOT_SCALE = 0.5

PAD_BUTTONS = {
    "A": "A",
    "B": "B",
    "X": "X",
    "Y": "Y",
    "Z": "Z",
    "START": "Start",
}
PAD_TRIGGERS = {"L": "L", "R": "R"}
PAD_DPAD = {"D_UP": "Up", "D_DOWN": "Down", "D_LEFT": "Left", "D_RIGHT": "Right"}

LAUNCH_OVERRIDES = [
    "Dolphin.DSP.Volume=0",
    "Dolphin.Interface.ConfirmStop=False",
    "Dolphin.Core.SlotA=8",
    *LOG_OVERRIDES,
]


def pad_ini() -> str:
    lines = ["[GCPad1]", "Device = Pipe/0/pad"]
    lines += [
        f"Buttons/{name} = `Button {token}`" for token, name in PAD_BUTTONS.items()
    ]
    lines += [
        f"Triggers/{name} = `Button {token}`" for token, name in PAD_TRIGGERS.items()
    ]
    lines += [f"D-Pad/{name} = `Button {token}`" for token, name in PAD_DPAD.items()]
    lines += [
        "Main Stick/Up = `Axis MAIN Y +`",
        "Main Stick/Down = `Axis MAIN Y -`",
        "Main Stick/Left = `Axis MAIN X -`",
        "Main Stick/Right = `Axis MAIN X +`",
    ]
    return "\n".join(lines) + "\n"


def prepare() -> None:
    config_dir = USER_DIR / "Config"
    config_dir.mkdir(parents=True, exist_ok=True)
    PIPES_DIR.mkdir(parents=True, exist_ok=True)
    (config_dir / "GCPadNew.ini").write_text(pad_ini())
    # pipe input is dropped while the render window is unfocused unless this is set in the ini
    (config_dir / "Dolphin.ini").write_text("[Input]\nBackgroundInput = True\n")
    if not PAD_PIPE.exists():
        os.mkfifo(PAD_PIPE)


def hypr(*args: str) -> str:
    return subprocess.run(
        ["hyprctl", *args], check=True, capture_output=True, text=True
    ).stdout


def headless_workspace() -> int:
    monitors = json.loads(hypr("monitors", "-j"))
    if not any(m["name"] == HEADLESS_OUTPUT for m in monitors):
        hypr("output", "create", "headless", HEADLESS_OUTPUT)
        hypr(
            "eval",
            f'hl.monitor({{output="{HEADLESS_OUTPUT}", mode="{HEADLESS_MODE}", '
            f'position="{HEADLESS_POSITION}", scale=1}})',
        )
        monitors = json.loads(hypr("monitors", "-j"))
    monitor = next(m for m in monitors if m["name"] == HEADLESS_OUTPUT)
    return monitor["activeWorkspace"]["id"]


def running_pid() -> int | None:
    if not PID_FILE.exists():
        return None
    pid = int(PID_FILE.read_text())
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        PID_FILE.unlink()
        return None
    return pid


def start() -> None:
    if running_pid():
        sys.exit("dolphin already running, stop it first")
    prepare()
    PID_FILE.unlink(missing_ok=True)
    options = ["-u", str(USER_DIR), "-b", *config_args(LAUNCH_OVERRIDES)]
    dolphin = shlex.join(["dolphin-emu", *options, "-e", str(GAME_DOL)])
    # exec keeps the shell pid so the workspace rule and the pid file both match dolphin
    command = f"sh -c {shlex.quote(f'echo $$ > {shlex.quote(str(PID_FILE))}; exec {dolphin}')}"
    workspace = headless_workspace()
    hypr(
        "eval",
        f'hl.exec_cmd({json.dumps(command)}, {{ workspace = "{workspace} silent" }})',
    )
    deadline = time.time() + PID_TIMEOUT_SECONDS
    while not PID_FILE.exists():
        if time.time() > deadline:
            sys.exit("dolphin did not start")
        time.sleep(0.1)
    print(f"started dolphin pid {PID_FILE.read_text().strip()} on {HEADLESS_OUTPUT}")


def stop() -> None:
    pid = running_pid()
    if pid is not None:
        os.kill(pid, signal.SIGKILL)
        PID_FILE.unlink()
        print(f"stopped dolphin pid {pid}")
    if any(m["name"] == HEADLESS_OUTPUT for m in json.loads(hypr("monitors", "-j"))):
        hypr("output", "remove", HEADLESS_OUTPUT)


def send(line: str) -> None:
    fd = os.open(PAD_PIPE, os.O_WRONLY | os.O_NONBLOCK)
    try:
        os.write(fd, (line + "\n").encode())
    finally:
        os.close(fd)


def tap(button: str, seconds: float) -> None:
    send(f"PRESS {button}")
    time.sleep(seconds)
    send(f"RELEASE {button}")
    time.sleep(TAP_SECONDS)


def shot(name: str, out_dir: Path) -> None:
    target = out_dir / f"{name}.png"
    subprocess.run(
        ["grim", "-o", HEADLESS_OUTPUT, "-s", str(SHOT_SCALE), str(target)], check=True
    )
    print(target)


def run_steps(steps: list[str], out_dir: Path) -> None:
    if running_pid() is None:
        sys.exit("dolphin not running, use start")
    out_dir.mkdir(parents=True, exist_ok=True)
    for step in steps:
        verb, *args = step.split()
        match verb:
            case "wait":
                time.sleep(float(args[0]))
            case "tap":
                for button in args:
                    tap(button, TAP_SECONDS)
            case "hold":
                tap(args[0], float(args[1]))
            case "stick":
                send(f"SET MAIN {args[0]} {args[1]}")
                time.sleep(float(args[2]))
                send("SET MAIN 0.5 0.5")
                time.sleep(TAP_SECONDS)
            case "shot":
                shot(args[0], out_dir)
            case _:
                sys.exit(f"unknown step {step}")


def main() -> None:
    parser = argparse.ArgumentParser(description="drive dolphin for menu ui checks")
    parser.add_argument("command", choices=["start", "stop", "do"])
    parser.add_argument(
        "steps",
        nargs="*",
        help="wait S | tap BTN.. | hold BTN S | stick X Y S | shot NAME",
    )
    parser.add_argument("--out", type=Path, default=USER_DIR / "shots")
    args = parser.parse_args()
    match args.command:
        case "start":
            start()
        case "stop":
            stop()
        case "do":
            run_steps(args.steps, args.out)


if __name__ == "__main__":
    main()
