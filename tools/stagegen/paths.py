from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
TOOLS = ROOT / "tools"
STAGES = ROOT / "stages"
GAME_FILES = ROOT / "game" / "files"
HSDGEN = TOOLS / "hsdgen"
HSDLIB = HSDGEN / "vendor" / "HSDLib"
HSDGEN_DLL = HSDGEN / "bin" / "Release" / "net8.0" / "hsdgen.dll"
BLENDER_SCRIPTS = TOOLS / "stagegen" / "blender"
THEMES = TOOLS / "stagegen" / "themes"
VENV_PYTHON = ROOT / ".venv" / "bin" / "python"
EXPORTS = ROOT / "build" / "stagegen" / "export"
DUMPS = ROOT / "build" / "stagegen" / "dump"
SCENES = TOOLS / "stagegen" / "vendor" / "scenes"

HSDLIB_URL = "https://github.com/Ploaj/HSDLib.git"
HSDLIB_COMMIT = "85567e40797de3c820a55476eca54c704921a848"
SCENES_URL = "https://github.com/Cjag01/SSBM-Blender-Stage-Scenes.git"
SCENES_COMMIT = "6bebaee2b3b995a1848743d2f4cd8b254460ed4a"
# blender backup copies
SCENES_SPARSE = ["/*", "!*.blend1"]


def archive(code: str) -> Path:
    return GAME_FILES / f"Gr{code}.dat"


def archive_name(code: str) -> str:
    return f"Gr{code}.dat"
