"""The floor and the soft platforms: slabs that follow the collision outline and
take materials, texture scale and vertex colours from a vanilla slab recipe."""

import random
from dataclasses import dataclass

import numpy as np

from . import geometry, kit, source
from .design import DesignError, Layout, require

# vanilla slabs split the floor into strips this wide and this many rows deep
SPAN = 36.0
ROWS = 4
# the joint sits just under the floor so fighters above it cast shadows on it
ORIGIN_DROP = 0.5
# v where the trim texture starts so the first texel row never bleeds in
TRIM_START = 0.01
CULL = "front"
# outline walls whose normal points further down than this are undersides
UNDER_NORMAL = -0.7
ROLES = ("top", "trim", "under")


@dataclass
class Recipe:
    """How one face kind of a slab is textured and tinted."""

    material: dict
    tile: list
    colors: list

    def pick(self, rng: random.Random) -> np.ndarray:
        return self.colors[rng.randrange(len(self.colors))]


class Faces:
    """Triangles of one material, wound for front face culling."""

    def __init__(self, recipe: Recipe):
        self.recipe = recipe
        self.positions = []
        self.colors = []
        self.uvs = []

    def quad(self, corners: list, colors: list, uvs: list, outward) -> None:
        """Two triangles whose winding normal points into the slab, the way vanilla CULLFRONT meshes wind."""
        a, b, c = (np.array(corners[i], dtype=np.float32) for i in range(3))
        order = (0, 1, 2, 0, 2, 3)
        if np.dot(np.cross(b - a, c - a), outward) > 0:
            order = (0, 2, 1, 0, 3, 2)
        for index in order:
            self.positions.append(corners[index])
            self.colors.append(colors[index])
            self.uvs.append(uvs[index])

    def json(self) -> dict | None:
        if not self.positions:
            return None
        return {
            "material": self.recipe.material,
            "cull": CULL,
            "positions": source.pack(np.array(self.positions)),
            "colors": source.pack(np.array(self.colors)),
            "uv0": source.pack(np.array(self.uvs)),
        }


def recipe(table: dict, role: str, scale: float, where: str) -> Recipe:
    entry = require(table, role, where)
    tile = require(entry, "tile", f"{where} {role}")
    colors = [kit.color(text) for text in require(entry, "colors", f"{where} {role}")]
    if not colors:
        raise DesignError(f"{where} {role}: colors is empty")
    return Recipe(
        kit.material(require(entry, "material", f"{where} {role}"), f"{where} {role}"),
        [float(tile[0]) / scale, float(tile[1]) / scale],
        colors,
    )


def chain_height(chain: list, x: float) -> float:
    """Height of a left to right chain of points at x."""
    for start, end in zip(chain, chain[1:]):
        if start[0] <= x <= end[0]:
            if end[0] == start[0]:
                return min(start[1], end[1])
            t = (x - start[0]) / (end[0] - start[0])
            return start[1] + t * (end[1] - start[1])
    raise DesignError(f"slab outline has no point at x {x}")


def columns(upper: list, lower: list) -> list:
    """Cuts along x: every outline corner plus even strips between them."""
    corners = sorted({point[0] for point in upper + lower})
    result = [corners[0]]
    for start, end in zip(corners, corners[1:]):
        steps = max(1, round((end - start) / SPAN))
        result += [start + (end - start) * step / steps for step in range(1, steps + 1)]
    return result


class Slab:
    """A slab between an upper and a lower chain of points, extruded from back to front."""

    def __init__(
        self, upper: list, lower: list, depth: list, recipes: dict, rng: random.Random
    ):
        self.upper = upper
        self.lower = lower
        # the lower chain reaches the floor ends along the end walls
        self.bottom = upper[:1] + lower + upper[-1:]
        self.back, self.front = depth
        self.faces = {role: Faces(recipes[role]) for role in ROLES}
        self.rng = rng
        self.cuts = columns(upper, lower)

    def top(self) -> None:
        faces = self.faces["top"]
        tile = faces.recipe.tile
        rows = [
            self.back + (self.front - self.back) * row / ROWS for row in range(ROWS + 1)
        ]
        tint = {(x, z): faces.recipe.pick(self.rng) for x in self.cuts for z in rows}
        for x0, x1 in zip(self.cuts, self.cuts[1:]):
            for z0, z1 in zip(rows, rows[1:]):
                grid = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
                corners = [[x, chain_height(self.upper, x), z] for x, z in grid]
                uvs = [[x / tile[0], (z - self.back) / tile[1]] for x, z in grid]
                faces.quad(corners, [tint[key] for key in grid], uvs, (0, 1, 0))

    def side(self, z: float, facing: float) -> None:
        """The front or back face: trim along the floor edge, wall below it."""
        faces = self.faces["trim"]
        tile = faces.recipe.tile
        high = {x: faces.recipe.pick(self.rng) for x in self.cuts}
        low = {x: faces.recipe.pick(self.rng) for x in self.cuts}
        for x0, x1 in zip(self.cuts, self.cuts[1:]):
            corners = []
            uvs = []
            for x, upper in ((x0, True), (x1, True), (x1, False), (x0, False)):
                top = chain_height(self.upper, x)
                y = top if upper else chain_height(self.bottom, x)
                corners.append([x, y, z])
                uvs.append([x * facing / tile[0], TRIM_START + (top - y) / tile[1]])
            colors = [high[x0], high[x1], low[x1], low[x0]]
            faces.quad(corners, colors, uvs, (0, 0, facing))

    def ends(self) -> None:
        """The walls that close the outline at its ends and underneath."""
        outline = self.upper[-1:] + self.lower[::-1] + self.upper[:1]
        for start, end in zip(outline, outline[1:]):
            if start == end:
                continue
            normal = geometry.outward_normal(start, end)
            if normal[1] < UNDER_NORMAL:
                self.under(start, end, normal)
            else:
                self.end_wall(start, end, normal)

    def wall_corners(self, start: list, end: list) -> list:
        return [
            [start[0], start[1], self.front],
            [start[0], start[1], self.back],
            [end[0], end[1], self.back],
            [end[0], end[1], self.front],
        ]

    def under(self, start: list, end: list, normal: tuple) -> None:
        """An underside face, darker toward the middle of the stage."""
        faces = self.faces["under"]
        tile = faces.recipe.tile
        corners = self.wall_corners(start, end)
        uvs = [[x / tile[0], (z - self.back) / tile[1]] for x, _, z in corners]
        outer, inner = faces.recipe.colors[0], faces.recipe.colors[-1]
        tints = [
            outer if abs(x) >= max(abs(start[0]), abs(end[0])) else inner
            for x, _, _ in corners
        ]
        faces.quad(corners, tints, uvs, (normal[0], normal[1], 0))

    def end_wall(self, start: list, end: list, normal: tuple) -> None:
        """A ledge face, the trim runs around the corner onto it."""
        faces = self.faces["trim"]
        tile = faces.recipe.tile
        run = (self.front - self.back) / tile[0]
        drop = (
            TRIM_START + float(np.hypot(end[0] - start[0], end[1] - start[1])) / tile[1]
        )
        uvs = [[0.0, TRIM_START], [run, TRIM_START], [run, drop], [0.0, drop]]
        colors = [faces.recipe.pick(self.rng) for _ in uvs]
        faces.quad(
            self.wall_corners(start, end), colors, uvs, (normal[0], normal[1], 0)
        )

    def meshes(self) -> list:
        self.top()
        self.side(self.front, 1.0)
        self.side(self.back, -1.0)
        self.ends()
        built = (self.faces[role].json() for role in ROLES)
        return [mesh for mesh in built if mesh is not None]


def shifted(points: list, dx: float, dy: float, scale: float) -> list:
    return [[(x - dx) / scale, (y - dy) / scale] for x, y in points]


def node(name: str, origin: list, meshes: list, scale: float) -> dict:
    return {
        "name": name,
        "translate": [origin[0] / scale, origin[1] / scale, 0.0],
        "rotate": kit.IDENTITY,
        "scale": [1.0, 1.0, 1.0],
        # fighters stand on it, so its materials take their shadows
        "shadow": True,
        "meshes": meshes,
    }


def nodes(table: dict, layout: Layout, scale: float, seed: int) -> list:
    """The floor and one node per soft platform, in base archive units."""
    where = "design.toml [deck]"
    rng = random.Random(seed)
    recipes = {role: recipe(table, role, scale, where) for role in ROLES}
    hull = int(require(table, "hull_points", where))
    if not 1 <= hull <= len(layout.hull):
        raise DesignError(
            f"{where}: hull_points {hull} is outside the {len(layout.hull)} hull points"
        )
    right = [list(point) for point in layout.hull[:hull]]
    upper = [geometry.mirror(point) for point in reversed(layout.top)] + [
        list(point) for point in layout.top
    ]
    lower = [geometry.mirror(point) for point in right] + right[::-1]
    depth = [float(value) / scale for value in require(table, "depth", where)]
    origin = [0.0, -ORIGIN_DROP]
    floor = Slab(
        shifted(upper, *origin, scale),
        shifted(lower, *origin, scale),
        depth,
        recipes,
        rng,
    )
    result = [node("floor", origin, floor.meshes(), scale)]

    soft = require(table, "platform", where)
    soft_where = f"{where} platform"
    soft_recipes = {
        role: recipe(soft, role, scale, soft_where) if role in soft else recipes[role]
        for role in ROLES
    }
    soft_depth = [float(value) / scale for value in require(soft, "depth", soft_where)]
    band = float(require(soft, "band", soft_where))
    inset = float(require(soft, "inset", soft_where))
    for index, platform in enumerate(layout.platforms):
        half = platform.width / 2
        origin = [platform.x, platform.y - ORIGIN_DROP]
        top = [[platform.left, platform.y], [platform.right, platform.y]]
        bottom = [
            [platform.x - half + inset, platform.y - band],
            [platform.x + half - inset, platform.y - band],
        ]
        slab = Slab(
            shifted(top, *origin, scale),
            shifted(bottom, *origin, scale),
            soft_depth,
            soft_recipes,
            rng,
        )
        result.append(node(f"platform{index}", origin, slab.meshes(), scale))
    return result
