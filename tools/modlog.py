#!/usr/bin/env python3
"""Reads the mod's log lines out of a Dolphin log and colors them by level."""

import os
import re
import sys

LEVELS = ("debug", "info", "warn", "error")
# src/mod/core/log.c writes the level names, a line without one predates them
MOD_LINE = re.compile(rf"mod: (?:({'|'.join(LEVELS)}): )?(.*)")
# time, source file, dolphin's own level letter, channel and text
DOLPHIN_LINE = re.compile(r"(\d+:\d+:\d+) \S+ ([A-Z])\[[^\]]*\]: ?(.*)")
# the first line the game's os prints, dolphin appends every session to one file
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
    # an empty command turns on color codes in the old windows console
    os.system("")


def parse(line: str) -> tuple[str, str] | None:
    """Level and text of a mod line, None for any other line."""
    match = MOD_LINE.search(line)
    if match is None:
        return None
    return match[1] or "info", match[2]


def last_session(text: str) -> str:
    return text[max(text.rfind(BOOT), 0) :]


def colored() -> bool:
    return sys.stdout.isatty() and "NO_COLOR" not in os.environ


def paint(line: str) -> str:
    """A log line without dolphin's source path, in the color of its level."""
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
