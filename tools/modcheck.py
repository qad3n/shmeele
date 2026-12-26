#!/usr/bin/env python3
"""Checks that keep mod code apart from the game's code. Run by tools/mod.py build."""

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MOD_DIR = ROOT / "src" / "mod"
# trees the mod may only reach through guarded lines
GAME_DIRS = [
    "src/melee",
    "src/sysdolphin",
    "src/MSL",
    "src/Runtime",
    "src/dolphin",
    "libs",
    "extern",
]
GUARD = "MUST_MATCH"
# the game code as upstream has it, the mod commits sit on top
UPSTREAM = "upstream/master"
DIRECTIVE = re.compile(r"#\s*(ifndef|ifdef|if|elif|else|endif)\b\s*(.*)")
OPENERS = ("if", "ifdef", "ifndef")
MOD_CALL = re.compile(r"\bmod[A-Z]\w*")
OBJECT = re.compile(r'Object\(\s*\w+,\s*"(mod/[^"]+)"')
# calls that stop the game on a missing file or a full heap, draw from the gameplay rng
# or log without a level
BANNED = {
    "lbArchive_LoadArchive": "use modArchiveOpen, it gives NULL where this asserts",
    "lbArchive_LoadSymbols": "use modArchiveOpen, it gives NULL where this asserts",
    "HSD_MemAlloc": "asserts on a full heap, use static storage or modHeapAlloc",
    "OSAllocFromHeap": "can take the last memory the game needs, use modHeapAlloc",
    "HSD_Randi": "gameplay rng",
    "HSD_Randf": "gameplay rng",
    "HSD_Rand": "gameplay rng",
    "OSReport": "a log line needs a level, use modLogDebug, Info, Warn or Error",
}
# reviewed uses of a banned call: file -> calls
ALLOWED = {
    # the one allocator, it leaves the game its reserve
    "core/heap.c": {"OSAllocFromHeap"},
    # the one logger
    "core/log.c": {"OSReport"},
    # one menu draw over vanilla and mod stages, only with a mod stage in random
    "stages/stagepage.c": {"HSD_Randi"},
}


def git(*args: str) -> str:
    return subprocess.run(
        ["git", *args],
        cwd=ROOT,
        check=True,
        capture_output=True,
        text=True,
        encoding="utf-8",
    ).stdout


def matching_view(text: str) -> str:
    """The source the matching build compiles: guard blocks resolved with the guard defined."""
    kept: list[str] = []
    # one entry per open conditional: None for a foreign one, else whether its lines are live
    stack: list[bool | None] = []
    for line in text.splitlines():
        match = DIRECTIVE.match(line.strip())
        if match:
            directive, argument = match.group(1), match.group(2).split("//")[0].strip()
            if directive in ("ifdef", "ifndef") and argument == GUARD:
                stack.append(directive == "ifdef")
                continue
            if directive in OPENERS:
                stack.append(None)
            elif directive == "else" and stack and stack[-1] is not None:
                stack[-1] = not stack[-1]
                continue
            elif directive == "endif" and stack and stack.pop() is not None:
                continue
        if all(live is not False for live in stack):
            kept.append(line)
    return re.sub(r"\s+", "", "\n".join(kept))


def upstream_base() -> str:
    result = subprocess.run(
        ["git", "merge-base", "HEAD", UPSTREAM],
        cwd=ROOT,
        capture_output=True,
        text=True,
        encoding="utf-8",
    )
    if result.returncode != 0:
        sys.exit(f"modcheck: no {UPSTREAM}, add the doldecomp/melee remote as upstream")
    return result.stdout.strip()


def check_guards() -> list[str]:
    """Every edit to a game file since upstream sits inside a guard block, so the matching build sees upstream code."""
    errors = []
    base = upstream_base()
    diff = git("diff", "--name-status", "--no-renames", base, "--", *GAME_DIRS)
    for line in diff.splitlines():
        status, name = line.split("\t", 1)
        if status == "A":
            errors.append(
                f"{name}: new file in a game folder, mod code lives in src/mod"
            )
        elif status == "D":
            errors.append(f"{name}: game file deleted")
        elif matching_view(git("show", f"{base}:{name}")) != matching_view(
            (ROOT / name).read_text(encoding="utf-8")
        ):
            errors.append(f"{name}: an edit sits outside #ifndef {GUARD}")
    added = git(
        "ls-files", "--others", "--exclude-standard", "--", *GAME_DIRS
    ).splitlines()
    errors += [
        f"{name}: new file in a game folder, mod code lives in src/mod"
        for name in added
    ]
    return errors


def check_hooks() -> list[str]:
    """A game file names mod code only inside a guard block."""
    errors = []
    for folder in GAME_DIRS:
        for path in (ROOT / folder).rglob("*.[ch]"):
            text = path.read_text(errors="replace", encoding="utf-8")
            if "mod" not in text:
                continue
            visible = matching_view(text)
            for call in sorted(set(MOD_CALL.findall(text))):
                if call in visible:
                    errors.append(
                        f"{path.relative_to(ROOT)}: {call} is outside #ifndef {GUARD}"
                    )
    return errors


def check_registered() -> list[str]:
    """Every mod source builds, and every registered mod object exists."""
    registered = set(
        OBJECT.findall((ROOT / "configure.py").read_text(encoding="utf-8"))
    )
    sources = {
        f"mod/{path.relative_to(MOD_DIR).as_posix()}" for path in MOD_DIR.rglob("*.c")
    }
    errors = [
        f"src/{name}: not registered in configure.py"
        for name in sorted(sources - registered)
    ]
    errors += [
        f"configure.py: {name} has no source file"
        for name in sorted(registered - sources)
    ]
    return errors


def check_banned() -> list[str]:
    """Mod code stays off the calls that hang the game or move the gameplay rng."""
    errors = []
    for path in sorted(MOD_DIR.rglob("*.[ch]")):
        name = path.relative_to(MOD_DIR).as_posix()
        code = re.sub(
            r"/\*.*?\*/|//[^\n]*", "", path.read_text(encoding="utf-8"), flags=re.S
        )
        for call, reason in BANNED.items():
            if re.search(rf"\b{call}\s*\(", code) and call not in ALLOWED.get(
                name, set()
            ):
                errors.append(f"src/mod/{name}: {call}, {reason}")
    return errors


CHECKS = [check_guards, check_hooks, check_registered, check_banned]


def run() -> list[str]:
    return [error for check in CHECKS for error in check()]


def main() -> None:
    errors = run()
    for error in errors:
        print(f"modcheck: {error}", file=sys.stderr)
    if errors:
        sys.exit(1)
    print("modcheck: ok")


if __name__ == "__main__":
    main()
