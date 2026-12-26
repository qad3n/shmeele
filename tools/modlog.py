#!/usr/bin/env python3

import os
import re
import sys

LEVELS = ("debug", "info", "warn", "error")
# level names of src/mod/core/log.cpp
MOD_LINE = re.compile(rf"mod: (?:({'|'.join(LEVELS)}): )?(.*)")
# time and file and level and channel
DOLPHIN_LINE = re.compile(r"(\d+:\d+:\d+) \S+ ([A-Z])\[[^\]]*\]: ?(.*)")
BOOT = "Dolphin OS $Revision"

DOLPHIN_LEVELS = {"E": "error", "W": "warn"}
COLORS = {
    "debug": "\033[90m",
    "info": "\033[36m",
    "warn": "\033[33m",
    "error": "\033[1;31m",
}
RESET = "\033[0m"

if os.name == "nt":
    # turns on color codes in windows consoles
    os.system("")


def parse(line: str) -> tuple[str, str] | None:
    match = MOD_LINE.search(line)
    if match is None:
        return None
    return match[1] or "info", match[2]


def last_session(text: str) -> str:
    return text[max(text.rfind(BOOT), 0) :]


def colored() -> bool:
    return sys.stdout.isatty() and "NO_COLOR" not in os.environ


def paint(line: str) -> str:
    match = DOLPHIN_LINE.match(line)
    short = f"{match[1]} {match[3]}" if match else line
    if not colored():
        return short
    found = parse(line)
    if found is not None:
        level = found[0]
    else:
        level = DOLPHIN_LEVELS.get(match[2], "debug") if match else "debug"
    return f"{COLORS[level]}{short}{RESET}"
