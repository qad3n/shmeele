"""External tools: HSDLib and stage scene checkouts, hsdgen, Blender."""

import shutil
import subprocess
import sys
from pathlib import Path

from . import paths


class ToolError(Exception):
    pass


def run(command: list, what: str) -> subprocess.CompletedProcess:
    result = subprocess.run(
        [str(part) for part in command],
        capture_output=True,
        text=True,
        encoding="utf-8",
    )
    if result.returncode != 0:
        tail = (result.stdout + result.stderr).strip().splitlines()[-30:]
        raise ToolError(
            f"{what} failed with exit {result.returncode}:\n" + "\n".join(tail)
        )
    return result


def require_hsdgen() -> None:
    if not paths.HSDGEN_DLL.exists():
        raise ToolError("hsdgen is not built, run: tools/stagegen.py setup")


def hsdgen(*args) -> str:
    require_hsdgen()
    return run(["dotnet", paths.HSDGEN_DLL, *args], f"hsdgen {args[0]}").stdout


def blender(script: Path, *args, blend: Path | None = None) -> str:
    if shutil.which("blender") is None:
        raise ToolError("blender is not on PATH, install it with pacman -S blender")
    opened = [blend] if blend is not None else []
    command = [
        "blender",
        "-b",
        *opened,
        "--factory-startup",
        "-noaudio",
        "--python-exit-code",
        "1",
        "-P",
        script,
        "--",
        *args,
    ]
    output = run(command, f"blender {Path(script).name}").stdout
    for line in output.splitlines():
        if line.startswith("stagegen:"):
            print(line)
    return output


def checkout(
    url: str, folder: Path, commit: str, what: str, sparse: list | None = None
) -> None:
    if (folder / ".git").exists():
        head = run(["git", "-C", folder, "rev-parse", "HEAD"], "git rev-parse").stdout
        if head.strip() == commit:
            print(f"{what} at {commit[:7]}")
            return
        run(["git", "-C", folder, "fetch", "--quiet", "origin"], f"git fetch {what}")
    else:
        folder.parent.mkdir(parents=True, exist_ok=True)
        partial = ["--filter=blob:none", "--no-checkout"] if sparse else []
        run(["git", "clone", "--quiet", *partial, url, folder], f"git clone {what}")
        if sparse:
            run(
                ["git", "-C", folder, "sparse-checkout", "set", "--no-cone", *sparse],
                f"git sparse-checkout {what}",
            )
    run(["git", "-C", folder, "checkout", "--quiet", commit], f"git checkout {what}")
    print(f"{what} checked out at {commit[:7]}")


def setup() -> None:
    checkout(paths.HSDLIB_URL, paths.HSDLIB, paths.HSDLIB_COMMIT, "HSDLib")
    checkout(
        paths.SCENES_URL,
        paths.SCENES,
        paths.SCENES_COMMIT,
        "stage scenes",
        paths.SCENES_SPARSE,
    )
    run(
        [paths.VENV_PYTHON, "-m", "pip", "install", "--quiet", "pillow", "numpy"],
        "pip install",
    )
    print("pillow and numpy installed in .venv")
    run(
        ["dotnet", "build", paths.HSDGEN, "-c", "Release", "-v", "q"],
        "dotnet build hsdgen",
    )
    print(f"built {paths.HSDGEN_DLL.relative_to(paths.ROOT)}")
    version = run(
        ["blender", "-b", "--factory-startup", "--version"], "blender --version"
    ).stdout
    print(version.strip().splitlines()[0])
    if not any(paths.GAME_FILES.glob("Gr*.dat")):
        raise ToolError(
            f"{paths.GAME_FILES.relative_to(paths.ROOT)} has no stage archives, extract the disc first"
        )
    print(f"python {sys.version.split()[0]}, vanilla stage archives found")
