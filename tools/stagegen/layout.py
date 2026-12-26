"""Collision lines and general points from a design layout."""

import json
import math
from dataclasses import dataclass, field

from . import geometry, paths, source, toolchain
from .design import SURFACES, Layout, Platform

# line kinds in the order the archive groups them, values are the file's physics bits
KINDS = [("top", 1), ("bottom", 2), ("right", 4), ("left", 8)]
PROPERTY_PLATFORM = 1
PROPERTY_LEDGE = 2
NO_LINE = -1
# vanilla treats an underside line as a ceiling up to about 30 degrees from down
CEILING_COS = math.cos(math.radians(30))
# vanilla walls lean up to 45 degrees so floors stop at 40
FLOOR_COS = math.cos(math.radians(40))
# vanilla group bounds sit this far outside the vertices, in stage units
GROUP_MARGIN = 8.0

# general point types the stage archives share
SPAWN_TYPES = range(0, 4)
RESPAWN_TYPES = range(4, 8)
ITEM_TYPE = 127
CAMERA_CENTER = 148
CAMERA_TOP_LEFT = 149
CAMERA_BOTTOM_RIGHT = 150
BLAST_TOP_LEFT = 151
BLAST_BOTTOM_RIGHT = 152
BASE_ITEM_COUNT = 8
TOP = dict(KINDS)["top"]


@dataclass
class Line:
    start: int
    end: int
    kind: str
    platform: bool = False
    ledge: bool = False
    previous: int = NO_LINE
    next: int = NO_LINE


@dataclass
class Collision:
    vertices: list
    lines: list = field(default_factory=list)
    loop: list = field(default_factory=list)

    def points(self, line: Line) -> tuple:
        return self.vertices[line.start], self.vertices[line.end]


def main_loop(layout: Layout) -> list:
    """Clockwise outline of the main platform with y up, starting at the left ledge."""
    top = [list(point) for point in layout.top]
    hull = [list(point) for point in layout.hull]
    left_hull = [geometry.mirror(point) for point in reversed(hull)]
    if hull and hull[-1][0] == 0:
        left_hull = left_hull[1:]
    left_top = [geometry.mirror(point) for point in reversed(top)]
    return left_top + top + hull + left_hull


def classify(start: list, end: list) -> str:
    nx, ny = geometry.outward_normal(start, end)
    if ny >= FLOOR_COS:
        return "top"
    if -ny >= CEILING_COS:
        return "bottom"
    return "right" if nx > 0 else "left"


def build(layout: Layout) -> Collision:
    """Lines in game units, ordered and linked the way the Battlefield archive orders them."""
    loop = main_loop(layout)
    vertices = [list(point) for point in loop]
    count = len(loop)
    ledges = {0, len(layout.top) * 2 - 1}
    raw = []
    for i in range(count):
        line = Line(i, (i + 1) % count, classify(loop[i], loop[(i + 1) % count]))
        is_ledge_end = line.start in ledges or line.end in ledges
        line.ledge = line.kind == "top" and is_ledge_end
        raw.append(line)
    for platform in layout.platforms:
        vertices += [[platform.left, platform.y], [platform.right, platform.y]]
        raw.append(Line(len(vertices) - 2, len(vertices) - 1, "top", platform=True))

    ordered = [line for kind, _ in KINDS for line in raw if line.kind == kind]
    index = {id(line): position for position, line in enumerate(ordered)}
    by_start = {line.start: line for line in raw if not line.platform}
    by_end = {line.end: line for line in raw if not line.platform}
    for line in ordered:
        if line.platform:
            continue
        line.previous = index[id(by_end[line.start])]
        line.next = index[id(by_start[line.end])]
    return Collision(vertices, ordered, loop)


def ranges(collision: Collision) -> dict:
    result = {}
    position = 0
    for kind, _ in KINDS:
        count = sum(1 for line in collision.lines if line.kind == kind)
        result[kind] = [position if count else 0, count]
        position += count
    result["dynamic"] = [0, 0]
    return result


def stage_point(point: list, scale: float) -> list:
    """A game unit point in the archive units of a stage with that scale."""
    return [round(point[0] / scale, 4), round(point[1] / scale, 4)]


def scene_collision(collision: Collision, surface: str, scale: float) -> dict:
    """coll_data contents in stage units for hsdgen."""
    physics = dict(KINDS)
    vertices = [stage_point(point, scale) for point in collision.vertices]
    xs = [point[0] for point in vertices]
    ys = [point[1] for point in vertices]
    links = []
    for line in collision.lines:
        prop = (PROPERTY_PLATFORM if line.platform else 0) | (
            PROPERTY_LEDGE if line.ledge else 0
        )
        links.append(
            {
                "vertices": [line.start, line.end],
                "previous": line.previous,
                "next": line.next,
                "physics": physics[line.kind],
                "property": prop,
                "material": SURFACES[surface],
            }
        )
    spans = ranges(collision)
    group = {
        **spans,
        "min": [min(xs) - GROUP_MARGIN, min(ys) - GROUP_MARGIN],
        "max": [max(xs) + GROUP_MARGIN, max(ys) + GROUP_MARGIN],
        "vertex_range": [0, len(vertices)],
    }
    return {"vertices": vertices, "links": links, "ranges": spans, "groups": [group]}


def scene_points(layout: Layout, scale: float) -> list:
    """General point positions in stage units, keyed by point type."""
    rows = []
    rows += [(kind, point) for kind, point in zip(SPAWN_TYPES, layout.spawns)]
    rows += [(kind, point) for kind, point in zip(RESPAWN_TYPES, layout.respawns)]
    rows += [(ITEM_TYPE + i, point) for i, point in enumerate(layout.items)]
    rows += [
        (CAMERA_CENTER, layout.camera_center),
        (CAMERA_TOP_LEFT, layout.camera[0]),
        (CAMERA_BOTTOM_RIGHT, layout.camera[1]),
        (BLAST_TOP_LEFT, layout.blast[0]),
        (BLAST_BOTTOM_RIGHT, layout.blast[1]),
    ]
    return [
        {"type": kind, "position": stage_point(point, scale)} for kind, point in rows
    ]


def vanilla_dump(code: str) -> dict:
    """The hsdgen dump of a vanilla stage archive, cached beside its export."""
    source.scene(code)
    path = paths.EXPORTS / code / "dump.json"
    if not path.exists():
        toolchain.hsdgen("dump", paths.archive(code), path)
    return json.loads(path.read_text(encoding="utf-8"))


def from_archive(code: str) -> Layout:
    """The layout of a vanilla stage read from its archive, in game units."""
    data = vanilla_dump(code)
    scale = data["ground_param"]["stage_scale"]
    collision = data["coll_data"]
    vertices = [[x * scale, y * scale] for x, y in collision["vertices"]]
    lines = [
        ([vertices[i] for i in link["vertices"]], link) for link in collision["links"]
    ]
    platforms = []
    floor = []
    for (start, end), link in lines:
        if link["physics"] != TOP:
            continue
        left, right = sorted((start, end))
        if link["property"] == PROPERTY_PLATFORM:
            platforms.append(
                Platform((left[0] + right[0]) / 2, left[1], right[0] - left[0])
            )
        else:
            floor += [left, right]
    edge = max(floor)
    top = sorted({tuple(point) for point in floor if point[0] > 0})
    hull = walk_hull(lines, edge)
    points = {
        point["type"]: [point["position"][0] * scale, point["position"][1] * scale]
        for group in data["map_head"]["general_points"]
        for point in group["points"]
    }
    return Layout(
        top=[list(point) for point in top],
        hull=hull,
        platforms=sorted(platforms, key=lambda platform: (platform.y, platform.x)),
        spawns=[points[kind] for kind in SPAWN_TYPES if kind in points],
        respawns=[points[kind] for kind in RESPAWN_TYPES if kind in points],
        items=[
            points[kind] for kind in range(ITEM_TYPE, CAMERA_CENTER) if kind in points
        ],
        camera_center=points[CAMERA_CENTER],
        camera=[points[CAMERA_TOP_LEFT], points[CAMERA_BOTTOM_RIGHT]],
        blast=[points[BLAST_TOP_LEFT], points[BLAST_BOTTOM_RIGHT]],
        surface="basic",
        symmetric=True,
    )


def walk_hull(lines: list, edge: list) -> list:
    """The outline below the right ledge, walked line by line down to the middle of the stage."""
    hull = []
    point = edge
    used = set()
    while True:
        step = None
        for index, ((start, end), link) in enumerate(lines):
            if index in used or link["physics"] == TOP or point not in (start, end):
                continue
            step = (index, end if start == point else start)
            break
        if step is None or step[1][0] < 0:
            return hull
        used.add(step[0])
        point = step[1]
        hull.append(list(point))
