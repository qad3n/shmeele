"""Kit parts: vanilla meshes and joints placed by design.toml, as nodes for hsdgen."""

import math
import re
from dataclasses import dataclass, replace

import numpy as np

from . import source
from .design import DesignError, require

REFERENCE = re.compile(r"^(\w+):(\d+):(\d+)(?:#(\d+))?$")
MATERIAL = re.compile(r"^(\w+):(\d+):(\d+):(\d+)$")
# origin keeps a piece where its own archive has it
ANCHORS = ("top", "bottom", "center", "origin")
AXES = 3
WHITE = "#FFFFFF"
IDENTITY = [0.0, 0.0, 0.0]


@dataclass
class Reference:
    """A vanilla joint, or one connected piece of its meshes."""

    code: str
    gobj: int
    joint: int
    piece: int | None

    @property
    def graft(self) -> dict:
        return {"source": self.code, "gobj": self.gobj, "joint": self.joint}


def reference(text: str, where: str) -> Reference:
    match = REFERENCE.match(text)
    if match is None:
        raise DesignError(
            f"{where}: {text!r} is not code:gobj:joint or code:gobj:joint#piece"
        )
    code, gobj, joint, piece = match.groups()
    return Reference(code, int(gobj), int(joint), None if piece is None else int(piece))


def material(text: str, where: str) -> dict:
    match = MATERIAL.match(text)
    if match is None:
        raise DesignError(f"{where}: {text!r} is not code:gobj:joint:dobj")
    code, gobj, joint, order = match.groups()
    return {"source": code, "gobj": int(gobj), "joint": int(joint), "order": int(order)}


def color(text: str) -> np.ndarray:
    text = text.lstrip("#")
    return np.array([int(text[i : i + 2], 16) / 255 for i in (0, 2, 4)] + [1.0])


def vector(value, where: str) -> list:
    if isinstance(value, (int, float)):
        return [float(value)] * AXES
    if isinstance(value, list) and len(value) == AXES:
        return [float(item) for item in value]
    raise DesignError(f"{where}: {value!r} is not a number or [x, y, z]")


def selected(entry, where: str) -> list:
    """The meshes of one from entry: a reference, or a table with a piece and a move in its archive units."""
    move = np.zeros(AXES, dtype=np.float32)
    if isinstance(entry, dict):
        move = np.array(vector(entry.get("move", 0.0), where), dtype=np.float32)
        entry = require(entry, "piece", where)
    item = reference(entry, where)
    if item.piece is None:
        meshes = source.meshes(item.code, item.gobj, item.joint)
    else:
        pieces = source.pieces(item.code, item.gobj, item.joint)
        if item.piece >= len(pieces):
            raise DesignError(
                f"{where}: joint {item.joint} of {item.code} has {len(pieces)} pieces"
            )
        meshes = pieces[item.piece]
    return [replace(mesh, positions=mesh.positions + move) for mesh in meshes]


def anchor_point(meshes: list, anchor: str) -> np.ndarray:
    if anchor == "origin":
        return np.zeros(AXES, dtype=np.float32)
    points = np.concatenate([mesh.positions for mesh in meshes])
    low, high = points.min(axis=0), points.max(axis=0)
    middle = (low + high) / 2
    height = {"top": high[1], "bottom": low[1], "center": middle[1]}[anchor]
    return np.array([middle[0], height, middle[2]], dtype=np.float32)


def mesh_json(
    mesh: source.Mesh, positions: np.ndarray, colors: np.ndarray | None
) -> dict:
    result = {
        "material": mesh.material,
        "cull": mesh.cull,
        "positions": source.pack(positions),
    }
    packed = {
        "normals": mesh.normals,
        "colors": colors,
        "uv0": mesh.uv0,
        "uv1": mesh.uv1,
    }
    result.update(
        {
            name: source.pack(values)
            for name, values in packed.items()
            if values is not None
        }
    )
    return result


def bob(table: dict, rest: float, scale: float, where: str) -> dict:
    """A slow rise and fall about the rest height, eased at both ends."""
    height = float(require(table, "height", where)) / scale
    frames = float(require(table, "frames", where))
    low, high = rest - height, rest + height
    if table.get("phase", 0.0) >= 0.5:
        low, high = high, low
    keys = [[0.0, low], [frames / 2, high], [frames, low]]
    return {"frames": frames, "tracks": [{"type": "translate_y", "keys": keys}]}


def node(table: dict, base_scale: float) -> dict:
    """One part of design.toml as a joint for hsdgen, positions in base archive units."""
    name = require(table, "name", "design.toml [[part]]")
    where = f"design.toml [[part]] {name}"
    place = vector(require(table, "at", where), where)
    translate = [value / base_scale for value in place]
    size = vector(table.get("scale", 1.0), where)
    result = {
        "name": name,
        "translate": translate,
        "rotate": [0.0, math.radians(float(table.get("turn", 0.0))), 0.0],
    }
    turn = math.radians(float(table.get("turn", 0.0)))
    if "graft" in table:
        item = reference(table["graft"], where)
        ratio = source.stage_scale(item.code) / base_scale
        result["scale"] = [value * ratio for value in size]
        result["graft"] = item.graft
        # a grafted joint keeps its vertices, so the node moves its anchor to the place
        meshes = list(source.meshes(item.code, item.gobj, item.joint))
        offset = anchor_point(meshes, anchor(table, where)) * result["scale"]
        swung = [
            offset[0] * math.cos(turn) + offset[2] * math.sin(turn),
            offset[1],
            offset[2] * math.cos(turn) - offset[0] * math.sin(turn),
        ]
        translate = [value - shift for value, shift in zip(translate, swung)]
        result["translate"] = translate
    else:
        meshes = [
            mesh
            for entry in require(table, "from", where)
            for mesh in selected(entry, where)
        ]
        codes = {mesh.source for mesh in meshes}
        if len(codes) != 1:
            raise DesignError(
                f"{where}: pieces come from {sorted(codes)}, use one source per part"
            )
        ratio = source.stage_scale(codes.pop()) / base_scale
        result["scale"] = [value * ratio for value in size]
        result["meshes"] = part_meshes(table, meshes, where)
    if "bob" in table:
        result["anim"] = bob(table["bob"], translate[1], base_scale, where)
    return result


def anchor(table: dict, where: str) -> str:
    name = table.get("anchor", "bottom")
    if name not in ANCHORS:
        raise DesignError(f"{where}: unknown anchor {name}, use one of {ANCHORS}")
    return name


def flipped(values: np.ndarray | None, sign: np.ndarray | None = None):
    """Corner data of a mirrored mesh: second and third corners swap to keep the winding."""
    if values is None:
        return None
    swapped = values.reshape(-1, source.CORNERS, values.shape[1])[:, ::-1]
    result = swapped.reshape(values.shape)
    return result if sign is None else result * sign


def part_meshes(table: dict, meshes: list, where: str) -> list:
    origin = anchor_point(meshes, anchor(table, where))
    tint = color(table.get("tint", WHITE)).astype(np.float32)
    mirror = bool(table.get("mirror", False))
    side = np.array([-1.0, 1.0, 1.0], dtype=np.float32)
    result = []
    for mesh in meshes:
        colors = None if mesh.colors is None else mesh.colors * tint
        positions = mesh.positions - origin
        if mirror:
            mesh = replace(
                mesh,
                normals=flipped(mesh.normals, side),
                uv0=flipped(mesh.uv0),
                uv1=flipped(mesh.uv1),
            )
            positions = flipped(positions, side)
            colors = flipped(colors)
        result.append(mesh_json(mesh, positions, colors))
    return result


def sources(nodes: list) -> list:
    """Stage codes the nodes take materials or joints from."""
    codes = set()
    for item in nodes:
        codes.update(mesh["material"]["source"] for mesh in item.get("meshes", []))
        if "graft" in item:
            codes.add(item["graft"]["source"])
    return sorted(codes)
