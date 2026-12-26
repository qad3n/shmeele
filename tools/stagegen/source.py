"""Vanilla stage archives as triangle meshes, exported once by hsdgen and cached."""

import base64
import json
from dataclasses import dataclass, replace
from functools import lru_cache

import numpy as np

from . import paths, toolchain

# vertices closer than this belong to one connected piece, archive units
PIECE_TOLERANCE = 0.05
CORNERS = 3


class SourceError(Exception):
    pass


@dataclass
class Mesh:
    """Triangles that share one vanilla material, three corners per triangle."""

    source: str
    gobj: int
    joint: int
    order: int
    cull: str
    positions: np.ndarray
    normals: np.ndarray | None = None
    colors: np.ndarray | None = None
    uv0: np.ndarray | None = None
    uv1: np.ndarray | None = None

    def take(self, triangles: np.ndarray) -> "Mesh":
        """The mesh cut down to the triangles a mask selects."""
        corners = np.repeat(triangles, CORNERS)
        fields = {
            name: None if getattr(self, name) is None else getattr(self, name)[corners]
            for name in ("positions", "normals", "colors", "uv0", "uv1")
        }
        return replace(self, **fields)

    @property
    def material(self) -> dict:
        return {
            "source": self.source,
            "gobj": self.gobj,
            "joint": self.joint,
            "order": self.order,
        }


def unpack(text: str, width: int) -> np.ndarray:
    return np.frombuffer(base64.b64decode(text), dtype=np.float32).reshape(-1, width)


def pack(values: np.ndarray) -> str:
    return base64.b64encode(
        np.ascontiguousarray(values, dtype=np.float32).tobytes()
    ).decode()


@lru_cache(maxsize=None)
def scene(code: str) -> dict:
    """The export of a vanilla archive, written again when the archive or hsdgen is newer."""
    archive = paths.archive(code)
    if not archive.exists():
        raise SourceError(f"{archive.relative_to(paths.ROOT)} is missing")
    folder = paths.EXPORTS / code
    path = folder / "scene.json"
    toolchain.require_hsdgen()
    newest = max(archive.stat().st_mtime, paths.HSDGEN_DLL.stat().st_mtime)
    if not path.exists() or path.stat().st_mtime < newest:
        folder.mkdir(parents=True, exist_ok=True)
        toolchain.hsdgen("export", archive, folder)
    return json.loads(path.read_text(encoding="utf-8"))


def stage_scale(code: str) -> float:
    return scene(code)["stage_scale"]


def cull_mode(entry: dict) -> str:
    if entry["cull_front"]:
        return "front"
    return "back" if entry["cull_back"] else "none"


def to_mesh(code: str, gobj: int, entry: dict) -> Mesh:
    attributes = set(entry["attributes"])
    return Mesh(
        source=code,
        gobj=gobj,
        joint=entry["joint"],
        order=entry["order"],
        cull=cull_mode(entry),
        positions=unpack(entry["positions"], 3),
        normals=unpack(entry["normals"], 3) if "GX_VA_NRM" in attributes else None,
        colors=unpack(entry["colors"], 4) if "GX_VA_CLR0" in attributes else None,
        uv0=unpack(entry["raw_uv0"], 2) if "GX_VA_TEX0" in attributes else None,
        uv1=unpack(entry["raw_uv1"], 2) if "GX_VA_TEX1" in attributes else None,
    )


@lru_cache(maxsize=None)
def meshes(code: str, gobj: int, joint: int) -> tuple:
    groups = scene(code)["gobjs"]
    if not 0 <= gobj < len(groups):
        raise SourceError(f"{code} has no gobj {gobj}")
    found = [entry for entry in groups[gobj]["meshes"] if entry["joint"] == joint]
    if not found:
        raise SourceError(f"{code} gobj {gobj} joint {joint} has no meshes")
    return tuple(to_mesh(code, gobj, entry) for entry in found)


def labels(positions: np.ndarray) -> np.ndarray:
    """A piece number per triangle, triangles that share a vertex share a piece."""
    keys = np.round(positions / PIECE_TOLERANCE).astype(np.int64)
    _, vertex = np.unique(keys, axis=0, return_inverse=True)
    corners = vertex.ravel().reshape(-1, CORNERS)
    parent = np.arange(corners.max() + 1)

    def find(node: int) -> int:
        while parent[node] != node:
            parent[node] = parent[parent[node]]
            node = parent[node]
        return node

    for a, b, c in corners:
        root = find(a)
        parent[find(b)] = root
        parent[find(c)] = root
    return np.array([find(a) for a in corners[:, 0]])


@lru_cache(maxsize=None)
def pieces(code: str, gobj: int, joint: int) -> tuple:
    """The connected pieces of a joint, most triangles first, ties by position."""
    parts = meshes(code, gobj, joint)
    positions = np.concatenate([mesh.positions for mesh in parts])
    piece = labels(positions)
    order = []
    for root in np.unique(piece):
        chosen = piece == root
        low = positions[np.repeat(chosen, CORNERS)].min(axis=0)
        order.append((-int(chosen.sum()), *np.round(low, 1).tolist(), int(root)))
    result = []
    for *_, root in sorted(order):
        chosen = piece == root
        cut = []
        start = 0
        for mesh in parts:
            count = len(mesh.positions) // CORNERS
            mask = chosen[start : start + count]
            start += count
            if mask.any():
                cut.append(mesh.take(mask))
        result.append(tuple(cut))
    return tuple(result)
