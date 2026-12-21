"""Checks every build runs. Ranges come from the vanilla Battlefield, Yoshi's Story and Dream Land dumps."""

from dataclasses import dataclass, field

from . import geometry, layout
from .design import Layout

# measured vanilla ranges in game units, with a little room on each side
LEDGE_X = (50.0, 90.0)
PLATFORM_HEIGHT = (18.0, 60.0)
PLATFORM_WIDTH = (20.0, 50.0)
# a fighter needs this much room to stand between two platform layers
LAYER_GAP = 14.0
MAX_FLOOR_SLOPE = 20.0
SPAWN_DROP = 20.0
CAMERA_X = (120.0, 175.0)
CAMERA_TOP = (110.0, 200.0)
CAMERA_BOTTOM = (-90.0, -40.0)
BLAST_X = (170.0, 260.0)
BLAST_TOP = (165.0, 255.0)
BLAST_BOTTOM = (-145.0, -88.0)
BLAST_MARGIN = 35.0
CAMERA_LEDGE_MARGIN = 50.0
CAMERA_PLATFORM_MARGIN = 55.0
SYMMETRY_TOLERANCE = 2.0
SPAWN_COUNT = 4
LEDGE_COUNT = 2


@dataclass
class Report:
    errors: list = field(default_factory=list)
    warnings: list = field(default_factory=list)

    def check(self, ok: bool, message: str) -> None:
        if not ok:
            self.errors.append(message)

    def warn(self, ok: bool, message: str) -> None:
        if not ok:
            self.warnings.append(message)

    def extend(self, other: "Report") -> None:
        self.errors += other.errors
        self.warnings += other.warnings

    def text(self) -> str:
        lines = [f"error: {message}" for message in self.errors]
        lines += [f"warning: {message}" for message in self.warnings]
        return "\n".join(lines) if lines else "all checks pass"


def inside(value: float, bounds: tuple) -> bool:
    return bounds[0] <= value <= bounds[1]


def check_outline(collision: layout.Collision, report: Report) -> None:
    loop = collision.loop
    report.check(geometry.simple(loop), "main platform outline crosses itself")
    report.check(
        geometry.signed_area(loop) < 0, "main platform outline must wind clockwise"
    )
    lines = [line for line in collision.lines if not line.platform]
    for line in lines:
        linked = line.previous != layout.NO_LINE and line.next != layout.NO_LINE
        report.check(
            linked,
            f"main platform line {line.start}-{line.end} is not linked into a closed loop",
        )
    ledges = sum(1 for line in collision.lines if line.ledge)
    report.check(
        ledges == LEDGE_COUNT, f"{ledges} ledge lines, a stage needs {LEDGE_COUNT}"
    )
    for line in collision.lines:
        if line.kind != "top" or line.platform:
            continue
        start, end = collision.points(line)
        report.check(
            geometry.slope_degrees(start, end) <= MAX_FLOOR_SLOPE,
            f"floor {start}-{end} is steeper than {MAX_FLOOR_SLOPE} degrees",
        )
        report.check(end[0] > start[0], f"floor {start}-{end} must run left to right")


def check_platforms(design: Layout, report: Report) -> None:
    edge = design.edge
    report.check(inside(edge, LEDGE_X), f"ledges at x {edge} are outside {LEDGE_X}")
    for platform in design.platforms:
        name = f"platform at x {platform.x} y {platform.y}"
        report.check(
            inside(platform.y, PLATFORM_HEIGHT),
            f"{name} height outside {PLATFORM_HEIGHT}",
        )
        report.check(
            inside(platform.width, PLATFORM_WIDTH),
            f"{name} width outside {PLATFORM_WIDTH}",
        )
        report.check(
            abs(platform.x) + platform.width / 2 < edge + platform.width,
            f"{name} hangs far past the ledge",
        )
    platforms = design.platforms
    for i, first in enumerate(platforms):
        for second in platforms[i + 1 :]:
            overlap = first.left < second.right and second.left < first.right
            gap = abs(first.y - second.y)
            report.check(
                not overlap or gap >= LAYER_GAP,
                f"platforms at y {first.y} and {second.y} overlap with less than {LAYER_GAP} between them",
            )


def check_symmetry(design: Layout, report: Report) -> None:
    if not design.symmetric:
        return

    def mirrored(points: list) -> bool:
        return all(
            any(
                abs(-x - u) <= SYMMETRY_TOLERANCE and abs(y - v) <= SYMMETRY_TOLERANCE
                for u, v in points
            )
            for x, y in points
        )

    centers = [[platform.x, platform.y] for platform in design.platforms]
    report.check(mirrored(centers), "platforms are not symmetric")
    report.check(mirrored(design.spawns), "spawns are not symmetric")
    report.check(
        all(
            any(
                abs(a.width - b.width) <= SYMMETRY_TOLERANCE
                and abs(a.x + b.x) <= SYMMETRY_TOLERANCE
                for b in design.platforms
            )
            for a in design.platforms
        ),
        "mirrored platforms differ in width",
    )


def check_points(design: Layout, collision: layout.Collision, report: Report) -> None:
    floors = [collision.points(line) for line in collision.lines if line.kind == "top"]
    report.check(
        len(design.spawns) == SPAWN_COUNT,
        f"{len(design.spawns)} spawns, needs {SPAWN_COUNT}",
    )
    report.check(
        len(design.respawns) == SPAWN_COUNT,
        f"{len(design.respawns)} respawns, needs {SPAWN_COUNT}",
    )
    report.check(
        len(design.items) == layout.BASE_ITEM_COUNT,
        f"{len(design.items)} item points, the base has {layout.BASE_ITEM_COUNT}",
    )
    for x, y in design.spawns:
        height = geometry.floor_below(x, y, floors)
        report.check(
            height is not None and y - height <= SPAWN_DROP,
            f"spawn {x}, {y} is not within {SPAWN_DROP} above a floor",
        )
    highest = max([0.0] + [platform.y for platform in design.platforms])
    for x, y in design.respawns:
        report.check(y > highest, f"respawn {x}, {y} is below the highest platform")

    (camera_left, camera_top), (camera_right, camera_bottom) = design.camera
    (blast_left, blast_top), (blast_right, blast_bottom) = design.blast
    report.check(
        inside(-camera_left, CAMERA_X) and inside(camera_right, CAMERA_X),
        f"camera x outside {CAMERA_X}",
    )
    report.check(
        inside(camera_top, CAMERA_TOP), f"camera top {camera_top} outside {CAMERA_TOP}"
    )
    report.check(
        inside(camera_bottom, CAMERA_BOTTOM),
        f"camera bottom {camera_bottom} outside {CAMERA_BOTTOM}",
    )
    report.check(
        inside(-blast_left, BLAST_X) and inside(blast_right, BLAST_X),
        f"blast zone x outside {BLAST_X}",
    )
    report.check(
        inside(blast_top, BLAST_TOP), f"blast zone top {blast_top} outside {BLAST_TOP}"
    )
    report.check(
        inside(blast_bottom, BLAST_BOTTOM),
        f"blast zone bottom {blast_bottom} outside {BLAST_BOTTOM}",
    )
    margins = (
        camera_left - blast_left,
        blast_right - camera_right,
        blast_top - camera_top,
        camera_bottom - blast_bottom,
    )
    report.check(
        min(margins) >= BLAST_MARGIN,
        f"blast zones sit closer than {BLAST_MARGIN} to the camera box",
    )
    report.check(
        camera_right - design.edge >= CAMERA_LEDGE_MARGIN
        and design.edge + camera_left <= -CAMERA_LEDGE_MARGIN,
        f"camera box is closer than {CAMERA_LEDGE_MARGIN} to a ledge",
    )
    report.check(
        camera_top - highest >= CAMERA_PLATFORM_MARGIN,
        f"camera top is closer than {CAMERA_PLATFORM_MARGIN} to the highest platform",
    )
    points = design.spawns + design.respawns + design.items + [design.camera_center]
    for x, y in points:
        report.check(
            camera_left < x < camera_right and camera_bottom < y < camera_top,
            f"point {x}, {y} lies outside the camera box",
        )


def check_layout(design: Layout) -> Report:
    report = Report()
    collision = layout.build(design)
    check_outline(collision, report)
    check_platforms(design, report)
    check_symmetry(design, report)
    check_points(design, collision, report)
    return report
