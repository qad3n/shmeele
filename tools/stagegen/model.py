"""The kit scene of a design, renders of the built archive, icon and name tag."""

import json
import shutil
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from . import deck, kit, paths, source, toolchain
from .design import Design, require

BANNER_FONT = "sans:bold"
ICON_SIZE = (64, 56)
BANNER_SIZE = (224, 56)
BANNER_MARGIN = 6
BANNER_TEXT_SIZES = range(40, 7, -1)
WHITE = (255, 255, 255, 255)
CLEAR = (0, 0, 0, 0)
PREVIEW_SIZE = [640, 480]
# the icon keeps the 64 by 56 shape of the stage select art
ICON_RENDER_SIZE = [256, 224]
# view width as a share of the camera limits, and the camera pitch in degrees
GAMEPLAY_FIT = 0.92
GAMEPLAY_PITCH = 6.0
CLOSEUP_FIT = 0.42
CLOSEUP_PITCH = 12.0
WIDE_FIT = 2.4
ICON_FIT = 0.6
# inspection views at the edges of what the game camera reaches: share of the limits, pitch and yaw in degrees
EDGE_FIT = 0.6
EDGE_YAW = 18.0
LOW_PITCH = -14.0
HIGH_PITCH = 20.0
COMPARE_GAP = 8


class ModelError(Exception):
    pass


def scene(design: Design) -> dict:
    """Every node of the stage gobj: floor, soft platforms, then the kit parts."""
    table = design.section("kit")
    scale = source.stage_scale(design.base)
    seed = sum(design.slug.encode())
    nodes = deck.nodes(design.section("deck"), design.layout, scale, seed)
    nodes += [kit.node(part, scale) for part in design.data.get("part", [])]
    stage = int(require(table, "stage_gobj", "design.toml [kit]"))
    cleared = [
        {"index": int(index), "nodes": []} for index in table.get("clear_gobjs", [])
    ]
    return {
        "sources": {code: str(paths.archive(code)) for code in kit.sources(nodes)},
        "gobjs": [{"index": stage, "nodes": nodes}, *cleared],
        "strip": [int(index) for index in table.get("strip_gobjs", [])],
    }


def build(design: Design) -> Path:
    """Writes src/kit.json from the design."""
    design.src.mkdir(parents=True, exist_ok=True)
    path = design.src / "kit.json"
    path.write_text(json.dumps(scene(design)), encoding="utf-8")
    return path


def view(
    design: Design,
    fit: float,
    pitch: float,
    size: list,
    yaw: float = 0.0,
    at: tuple = (0.5, 0.5),
) -> dict:
    """A camera on a point of the camera limits, in base archive units. at is the share from left and from the top."""
    scale = source.stage_scale(design.base)
    (left, top), (right, bottom) = design.layout.camera
    return {
        "camera": {
            "x": (left + (right - left) * at[0]) / scale,
            "y": (top + (bottom - top) * at[1]) / scale,
            "width": (right - left) * fit / scale,
            "pitch": pitch,
            "yaw": yaw,
        },
        "size": size,
    }


def shots(design: Design, folder: Path) -> list:
    closeup = view(design, CLOSEUP_FIT, CLOSEUP_PITCH, PREVIEW_SIZE)
    closeup["camera"]["y"] = (
        design.layout.platforms[0].y / 2 if design.layout.platforms else 0.0
    )
    plans = {
        "gameplay": view(design, GAMEPLAY_FIT, GAMEPLAY_PITCH, PREVIEW_SIZE),
        "closeup": closeup,
        "wide": view(design, WIDE_FIT, GAMEPLAY_PITCH, PREVIEW_SIZE),
        "icon_render": view(design, ICON_FIT, GAMEPLAY_PITCH, ICON_RENDER_SIZE),
        "edge_left": view(
            design, EDGE_FIT, GAMEPLAY_PITCH, PREVIEW_SIZE, -EDGE_YAW, (0.0, 0.5)
        ),
        "edge_right": view(
            design, EDGE_FIT, GAMEPLAY_PITCH, PREVIEW_SIZE, EDGE_YAW, (1.0, 0.5)
        ),
        "edge_low": view(design, EDGE_FIT, LOW_PITCH, PREVIEW_SIZE, 0.0, (0.5, 1.0)),
        "edge_high": view(design, EDGE_FIT, HIGH_PITCH, PREVIEW_SIZE, 0.0, (0.5, 0.0)),
    }
    return [
        {"out": str(folder / f"{name}.png"), **plan} for name, plan in plans.items()
    ]


def render(scene_folder: Path, plans: list, job: Path) -> None:
    job.write_text(
        json.dumps({"scene": str(scene_folder), "shots": plans}), encoding="utf-8"
    )
    toolchain.blender(paths.BLENDER_SCRIPTS / "render.py", job)


def references(design: Design, folder: Path) -> list:
    """Renders of the vanilla stages the design names as its style reference."""
    result = []
    for index, entry in enumerate(design.section("preview").get("reference", [])):
        where = "design.toml [preview] reference"
        code = require(entry, "source", where)
        source.scene(code)
        output = folder / f"reference{index}_{code}.png"
        camera = {key: float(require(entry, key, where)) for key in ("x", "y", "width")}
        camera["pitch"] = float(entry.get("pitch", GAMEPLAY_PITCH))
        plan = {"out": str(output), "camera": camera, "size": PREVIEW_SIZE}
        if "gobjs" in entry:
            plan["gobjs"] = entry["gobjs"]
        render(paths.EXPORTS / code, [plan], folder / f"reference{index}.json")
        result.append(output)
    return result


def compare(images: list, output: Path) -> None:
    """The stage beside its vanilla references, left to right."""
    opened = [Image.open(path).convert("RGB") for path in images]
    width = sum(image.width for image in opened) + COMPARE_GAP * (len(opened) - 1)
    sheet = Image.new("RGB", (width, max(image.height for image in opened)))
    x = 0
    for image in opened:
        sheet.paste(image, (x, 0))
        x += image.width + COMPARE_GAP
    sheet.save(output)


def preview(design: Design) -> Path:
    """Renders the built archive and its vanilla references into src/preview."""
    archive = design.folder / paths.archive_name(design.base)
    if not archive.exists():
        raise ModelError(
            f"{archive.relative_to(paths.ROOT)} is missing, run: stagegen.py build {design.slug}"
        )
    folder = design.src / "preview"
    exported = design.src / "export"
    for stale in (folder, exported):
        shutil.rmtree(stale, ignore_errors=True)
        stale.mkdir(parents=True)
    toolchain.hsdgen("export", archive, exported)
    render(exported, shots(design, folder), folder / "job.json")
    compare(
        [folder / "gameplay.png", *references(design, folder)], folder / "compare.png"
    )
    write_icon(folder / "icon_render.png", design.folder / "icon.png")
    write_banner(design.name, design.folder / "banner.png")
    return folder


def write_icon(render_path: Path, output: Path) -> None:
    image = Image.open(render_path).convert("RGBA")
    image.resize(ICON_SIZE, Image.LANCZOS).save(output)


def banner_font() -> str:
    if shutil.which("fc-match") is None:
        raise ModelError("fc-match is not on PATH, install fontconfig for the name tag")
    path = toolchain.run(
        ["fc-match", "-f", "%{file}", BANNER_FONT], "fc-match"
    ).stdout.strip()
    if not Path(path).is_file():
        raise ModelError(f"fontconfig has no font for {BANNER_FONT}")
    return path


def write_banner(name: str, output: Path) -> None:
    """White bold name on a clear tag, like the vanilla stage name art."""
    width, height = BANNER_SIZE
    text = name.upper()
    path = banner_font()
    for size in BANNER_TEXT_SIZES:
        font = ImageFont.truetype(path, size)
        left, top, right, bottom = font.getbbox(text)
        fits_width = right - left <= width - BANNER_MARGIN * 2
        if fits_width and bottom - top <= height - BANNER_MARGIN * 2:
            break
    image = Image.new("RGBA", BANNER_SIZE, CLEAR)
    draw = ImageDraw.Draw(image)
    x = (width - (right - left)) / 2 - left
    y = (height - (bottom - top)) / 2 - top
    draw.text((x, y), text, font=font, fill=WHITE)
    image.save(output)
