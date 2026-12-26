"""Blender scenes of the vanilla stages, matched to the archive joints that draw them."""

import hashlib
import json
from functools import lru_cache
from pathlib import Path

from PIL import Image

from . import paths, toolchain

# scene folder of the reference repo, stage code of its archive on the disc
SCENES = [
    ("Battlefield", "NBa"),
    ("Brinstar", "Ze"),
    ("Dreamland", "Op"),
    ("Final Destination", "NLa"),
    ("Fountain of Dreams", "Iz"),
    ("F-Zero Grand Prix", "Mc"),
    ("Great Bay", "Gb"),
    ("Green Greens", "Gr"),
    ("Hyrule Temple", "Sh"),
    ("Kongo Jungle", "Kg"),
    ("Peach's Castle", "Cs"),
    ("Poke Floats", "Pu"),
    ("Pokemon Stadium", "Ps"),
    ("Yoshi's Story", "St"),
    ("Other/Home Run Stadium", "Hr"),
    ("Other/Sheik Target Test", "TSk"),
]
CODE_BY_SCENE = dict(SCENES)


class SceneError(Exception):
    pass


def code(folder: Path) -> str:
    relative = folder.relative_to(paths.SCENES.resolve())
    for depth in (2, 1):
        scene = "/".join(relative.parts[:depth])
        if scene in CODE_BY_SCENE:
            return CODE_BY_SCENE[scene]
    raise SceneError(f"{relative} is not a scene with a stage archive")


@lru_cache(maxsize=None)
def dump(stage: str) -> Path:
    """Dump json and textures of a vanilla archive, made once and cached."""
    folder = paths.DUMPS / stage
    output = folder / "dump.json"
    if not output.exists():
        toolchain.hsdgen(
            "dump", paths.archive(stage), output, "--textures", folder / "textures"
        )
    return folder


def pixels(image: Path) -> str:
    with Image.open(image) as picture:
        rgba = picture.convert("RGBA")
        return hashlib.sha1(rgba.tobytes() + repr(rgba.size).encode()).hexdigest()


def users(stage: str, data: dict) -> dict:
    """Texture file of the dump to the joints whose meshes sample it."""
    result = {}
    for gobj in data["map_head"]["gobjs"]:
        for joint in gobj["joints"]:
            for dobj in joint.get("dobjs", []):
                for texture in (dobj.get("mobj") or {}).get("textures", []):
                    key = f"{stage}:{gobj['index']}:{joint['index']}"
                    result.setdefault(texture["file"], set()).add(key)
    return result


def joint_order(key: str) -> list:
    return [int(part) for part in key.split(":")[1:]]


def find(name: str) -> Path:
    """A scene folder given as a path or relative to the scene checkout."""
    if not paths.SCENES.exists():
        raise SceneError("the stage scenes are missing, run: tools/stagegen.py setup")
    for folder in (Path(name), paths.SCENES / name):
        if folder.is_dir():
            return folder.resolve()
    raise SceneError(f"no scene folder {name}")


def locate(name: str) -> None:
    folder = find(name)
    stage = code(folder)
    dumped = dump(stage)
    joints = users(
        stage, json.loads((dumped / "dump.json").read_text(encoding="utf-8"))
    )
    files = {pixels(image): image.name for image in (dumped / "textures").glob("*.png")}
    objects = {}
    for image in sorted(folder.rglob("*.png")):
        found = objects.setdefault(image.parent, [set(), 0, 0])
        found[2] += 1
        file = files.get(pixels(image))
        if file is None:
            continue
        found[0] |= joints.get(file, set())
        found[1] += 1
    for parent, (keys, matched, total) in objects.items():
        scene = parent.relative_to(paths.SCENES.resolve())
        listed = ", ".join(sorted(keys, key=joint_order)) or "no joint"
        print(f"{scene}: {listed} ({matched} of {total} textures matched)")
