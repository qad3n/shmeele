"""Side view of a layout, Battlefield's outline drawn behind it for scale."""

from . import layout
from .design import Layout

PADDING = 10.0
SCALE = 2.0
# vanilla stage drawn behind the layout
REFERENCE = "NBa"
COLORS = {
    "blast": "#D9534F",
    "camera": "#5B8DEF",
    "reference": "#9AA0A6",
    "stage": "#3E4A6B",
    "platform": "#C9A227",
    "spawn": "#2E9E5B",
    "respawn": "#8E5BD9",
    "item": "#E8833A",
}


def reference_layout() -> Layout:
    return layout.from_archive(REFERENCE)


def polygon(points: list, attrs: str) -> str:
    text = " ".join(f"{x:.2f},{-y:.2f}" for x, y in points)
    return f'<polygon points="{text}" {attrs}/>'


def rect(corners: list, attrs: str) -> str:
    (left, top), (right, bottom) = corners
    return f'<rect x="{left}" y="{-top}" width="{right - left}" height="{top - bottom}" {attrs}/>'


def platforms(design: Layout, attrs: str) -> list:
    return [
        f'<line x1="{platform.left}" y1="{-platform.y}" x2="{platform.right}" y2="{-platform.y}" {attrs}/>'
        for platform in design.platforms
    ]


def markers(points: list, color: str, radius: float) -> list:
    return [
        f'<circle cx="{x}" cy="{-y}" r="{radius}" fill="{color}"/>' for x, y in points
    ]


def render(design: Layout, title: str) -> str:
    reference = reference_layout()
    (left, top), (right, bottom) = design.blast
    left = min(left, reference.blast[0][0]) - PADDING
    right = max(right, reference.blast[1][0]) + PADDING
    top = max(top, reference.blast[0][1]) + PADDING
    bottom = min(bottom, reference.blast[1][1]) - PADDING
    width, height = right - left, top - bottom
    body = [
        rect(design.blast, f'fill="none" stroke="{COLORS["blast"]}" stroke-width="1"'),
        rect(
            design.camera,
            f'fill="none" stroke="{COLORS["camera"]}" stroke-width="1" stroke-dasharray="4 3"',
        ),
        polygon(
            layout.main_loop(reference),
            f'fill="none" stroke="{COLORS["reference"]}" stroke-dasharray="2 2"',
        ),
        *platforms(
            reference,
            f'stroke="{COLORS["reference"]}" stroke-width="1" stroke-dasharray="2 2"',
        ),
        polygon(
            layout.main_loop(design), f'fill="{COLORS["stage"]}" fill-opacity="0.85"'
        ),
        *platforms(design, f'stroke="{COLORS["platform"]}" stroke-width="2.5"'),
        *markers(design.items, COLORS["item"], 1.2),
        *markers(design.spawns, COLORS["spawn"], 2.2),
        *markers(design.respawns, COLORS["respawn"], 2.2),
    ]
    legend = [
        ("blast zone", COLORS["blast"]),
        ("camera", COLORS["camera"]),
        ("Battlefield", COLORS["reference"]),
        ("spawn", COLORS["spawn"]),
        ("respawn", COLORS["respawn"]),
        ("item", COLORS["item"]),
    ]
    keys = [
        f'<text x="{left + 6}" y="{-top + 14 + 9 * i}" font-size="7" fill="{color}">{label}</text>'
        for i, (label, color) in enumerate(legend)
    ]
    heading = f'<text x="{left + 6}" y="{-top + 6}" font-size="8" font-weight="bold" fill="#222">{title}</text>'
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{left} {-top} {width} {height}"'
        f' width="{width * SCALE:.0f}" height="{height * SCALE:.0f}" font-family="sans-serif">'
        f'<rect x="{left}" y="{-top}" width="{width}" height="{height}" fill="#FAFAF7"/>'
        + "".join(body + keys)
        + heading
        + "</svg>\n"
    )
