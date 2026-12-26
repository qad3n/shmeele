#!/usr/bin/env python3

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MOD_DIR = ROOT / "src" / "mod"
# trees with guarded lines only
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
UPSTREAM = "upstream/master"
DIRECTIVE = re.compile(r"#\s*(ifndef|ifdef|if|elif|else|endif)\b\s*(.*)")
OPENERS = ("if", "ifdef", "ifndef")
# hook names like costume_sync
HOOK = re.compile(r"\b([a-z]+_[a-z]+)\(")
MOD_INCLUDE = re.compile(r"<(mod/[^>]+)>")
HOOKS = "mod/hooks/"
SOURCES = (".c", ".cpp")
HEADERS = (".h",)
OBJECT = re.compile(r'Object\(\s*\w+,\s*"(mod/[^"]+)"')
BANNED = {
    "lbArchive_LoadArchive": "use archive::open, it gives NULL where this asserts",
    "lbArchive_LoadSymbols": "use archive::open, it gives NULL where this asserts",
    "HSD_MemAlloc": "asserts on a full heap, use static storage or heap::alloc",
    "OSAllocFromHeap": "can take the last memory the game needs, use heap::alloc",
    "HSD_Randi": "gameplay rng",
    "HSD_Randf": "gameplay rng",
    "HSD_Rand": "gameplay rng",
    "OSReport": "a log line needs a level, use log::debug, info, warn or error",
}
ALLOWED = {
    # the one allocator
    "core/heap.cpp": {"OSAllocFromHeap"},
    # the one logger
    "core/log.cpp": {"OSReport"},
    # one menu draw
    "stages/page.cpp": {"HSD_Randi"},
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
    """The source the matching build compiles."""
    kept: list[str] = []
    # None for foreign or whether it is live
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
    errors = []
    declared = {
        name
        for path in (ROOT / "src" / HOOKS).glob("*.h")
        for name in HOOK.findall(path.read_text(encoding="utf-8"))
    }
    call = re.compile(rf"\b(?:{'|'.join(sorted(declared))})\b")
    for folder in GAME_DIRS:
        for path in (ROOT / folder).rglob("*.[ch]"):
            text = path.read_text(errors="replace", encoding="utf-8")
            if "<mod/" not in text:
                continue
            errors += [
                f"{path.relative_to(ROOT)}: includes {name}, game files take <{HOOKS}*.h>"
                for name in MOD_INCLUDE.findall(text)
                if not name.startswith(HOOKS)
            ]
            visible = matching_view(text)
            errors += [
                f"{path.relative_to(ROOT)}: {name} is outside #ifndef {GUARD}"
                for name in sorted(set(call.findall(visible)))
            ]
    return errors


def mod_files(*suffixes: str) -> list[Path]:
    return sorted(path for path in MOD_DIR.rglob("*") if path.suffix in suffixes)


def check_registered() -> list[str]:
    registered = set(
        OBJECT.findall((ROOT / "configure.py").read_text(encoding="utf-8"))
    )
    sources = {
        f"mod/{path.relative_to(MOD_DIR).as_posix()}" for path in mod_files(*SOURCES)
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
    errors = []
    for path in mod_files(*SOURCES, *HEADERS):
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
