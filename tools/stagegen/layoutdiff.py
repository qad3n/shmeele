import json

from . import paths, source, toolchain
from .design import Design

# layout a stage copies when design.toml names none
DEFAULT_LAYOUT = "NBa"
# dump keys of grGroundParam values
PARAM_KEYS = ("raw", "rows")
# padded byte size of the struct
COLLISION_SKIPPED = ("struct_size",)


def dump(archive, folder, name: str) -> dict:
    path = folder / name
    toolchain.hsdgen("dump", archive, path)
    return json.loads(path.read_text(encoding="utf-8"))


def flatten(value, where: str, out: dict) -> None:
    if isinstance(value, dict):
        for key, item in value.items():
            flatten(item, f"{where}.{key}", out)
    elif isinstance(value, list):
        out[f"{where}.count"] = len(value)
        for index, item in enumerate(value):
            flatten(item, f"{where}[{index}]", out)
    else:
        out[where] = value


def gameplay(data: dict) -> dict:
    out = {}
    collision = {
        key: value
        for key, value in data["coll_data"].items()
        if key not in COLLISION_SKIPPED
    }
    flatten(collision, "coll_data", out)
    points = [
        {"type": point["type"], "position": point["position"]}
        for group in data["map_head"]["general_points"]
        for point in group["points"]
    ]
    flatten(sorted(points, key=lambda point: point["type"]), "points", out)
    param = {key: data["ground_param"][key] for key in PARAM_KEYS}
    flatten(param, "grGroundParam", out)
    return out


def layout_code(design: Design) -> str:
    return design.section("kit").get("layout", DEFAULT_LAYOUT)


def differences(design: Design) -> list:
    code = layout_code(design)
    archive = design.folder / paths.archive_name(design.base)
    design.src.mkdir(parents=True, exist_ok=True)
    built = gameplay(dump(archive, design.src, "built.json"))
    source.scene(code)
    vanilla = gameplay(dump(paths.archive(code), paths.EXPORTS / code, "dump.json"))
    lines = []
    if design.base != code:
        lines.append(f"base: stage code {design.base}, layout {code}")
    for key in sorted(set(built) | set(vanilla)):
        ours, theirs = built.get(key), vanilla.get(key)
        if ours != theirs:
            lines.append(f"{key}: built {ours}, vanilla {theirs}")
    return lines
