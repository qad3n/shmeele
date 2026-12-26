"""design.toml: the one source of truth for a generated stage, in game units."""

import json
import tomllib
from dataclasses import dataclass
from pathlib import Path

from . import paths


class DesignError(Exception):
    pass


# vanilla layouts measured from the archives, already scaled to game units
SURFACES = {
    "basic": 0,
    "rock": 1,
    "grass": 2,
    "dirt": 3,
    "wood": 4,
    "light_metal": 5,
    "heavy_metal": 6,
    "cloth": 7,
    "felt": 9,
    "glass": 12,
    "snow": 14,
    "ice": 15,
    "cardboard": 18,
}

# theme files under tools/stagegen/themes: the kit, deck and parts of a stage look
DEFAULT_THEME = "temple"


@dataclass
class Platform:
    x: float
    y: float
    width: float

    @property
    def left(self) -> float:
        return self.x - self.width / 2

    @property
    def right(self) -> float:
        return self.x + self.width / 2


@dataclass
class Layout:
    top: list
    hull: list
    platforms: list
    spawns: list
    respawns: list
    items: list
    camera_center: list
    camera: list
    blast: list
    surface: str
    symmetric: bool

    @property
    def edge(self) -> float:
        return self.top[-1][0]


@dataclass
class Design:
    folder: Path
    name: str
    preset: str
    layout: Layout
    data: dict

    @property
    def slug(self) -> str:
        return self.folder.name

    @property
    def src(self) -> Path:
        return self.folder / "src"

    @property
    def generated(self) -> bool:
        """False keeps the model of the base stage, for layout tests."""
        return self.section("model").get("source", "generated") == "generated"

    @property
    def copied(self) -> bool:
        """True when the archive keeps the collision, points and ground param of its base untouched."""
        return "layout" not in self.data

    @property
    def base(self) -> str:
        """Code of the vanilla stage whose code and archive the stage is built on."""
        return require(self.section("kit"), "base", "design.toml [kit]")

    def section(self, name: str) -> dict:
        return self.data.get(name, {})


def require(table: dict, key: str, where: str):
    if key not in table:
        raise DesignError(f"{where}: missing {key}")
    return table[key]


def pair(value, where: str) -> list:
    numbers = isinstance(value, list) and len(value) == 2
    if not numbers or not all(isinstance(item, (int, float)) for item in value):
        raise DesignError(f"{where}: {value!r} is not an [x, y] point")
    return [float(value[0]), float(value[1])]


def pairs(table: dict, key: str, where: str, least: int = 0) -> list:
    rows = require(table, key, where)
    if not isinstance(rows, list) or len(rows) < least:
        raise DesignError(f"{where}: {key} needs at least {least} points")
    result = [pair(row, f"{where} {key}") for row in rows]
    for first, second in zip(result, result[1:]):
        if first == second:
            raise DesignError(f"{where}: {key} repeats the point {first}")
    return result


def parse_layout(table: dict, symmetric: bool) -> Layout:
    where = "design.toml [layout]"
    points = require(table, "points", where)
    platforms = [
        Platform(
            float(require(row, "x", where)),
            float(require(row, "y", where)),
            float(require(row, "width", where)),
        )
        for row in table.get("platforms", [])
    ]
    surface = table.get("surface", "basic")
    if surface not in SURFACES:
        raise DesignError(
            f"{where}: unknown surface {surface}, use one of {sorted(SURFACES)}"
        )
    return Layout(
        top=pairs(table, "top", where, least=1),
        hull=pairs(table, "hull", where, least=1),
        platforms=platforms,
        spawns=pairs(points, "spawns", where),
        respawns=pairs(points, "respawns", where),
        items=pairs(points, "items", where),
        camera_center=pair(require(points, "camera_center", where), where),
        camera=pairs(points, "camera", where, least=2),
        blast=pairs(points, "blast", where, least=2),
        surface=surface,
        symmetric=symmetric,
    )


def load(slug: str) -> Design:
    folder = paths.STAGES / slug
    path = folder / "design.toml"
    if not path.exists():
        raise DesignError(
            f"{path.relative_to(paths.ROOT)} is missing, run: stagegen.py new {slug}"
        )
    data = tomllib.loads(path.read_text(encoding="utf-8"))
    if "layout" in data:
        # a typed layout, kept for stages made before layouts were copied from the archive
        layout = parse_layout(data["layout"], data.get("symmetric", True))
    else:
        from . import layout as archive_layout

        code = require(data.get("kit", {}), "layout", "design.toml [kit]")
        layout = archive_layout.from_archive(code)
    return Design(
        folder, data.get("name", slug), data.get("preset", "custom"), layout, data
    )


def toml_value(value) -> str:
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, (int, float)):
        return repr(float(value)) if isinstance(value, float) else str(value)
    if isinstance(value, str):
        return json.dumps(value, ensure_ascii=False)
    if isinstance(value, list):
        return "[" + ", ".join(toml_value(item) for item in value) + "]"
    if isinstance(value, dict):
        return (
            "{ "
            + ", ".join(f"{key} = {toml_value(item)}" for key, item in value.items())
            + " }"
        )
    raise DesignError(f"cannot write {value!r} to toml")


def themes() -> list:
    return sorted(path.stem for path in paths.THEMES.glob("*.toml"))


def render(name: str, theme: str, source: str = "generated") -> str:
    path = paths.THEMES / f"{theme}.toml"
    if not path.exists():
        raise DesignError(f"unknown theme {theme}, use one of {themes()}")
    header = [
        f"name = {toml_value(name)}",
        "",
        "[model]",
        "# generated: built from this file, base: keep the model of the base stage (layout tests)",
        f"source = {toml_value(source)}",
        "",
    ]
    return "\n".join(header) + path.read_text(encoding="utf-8")
