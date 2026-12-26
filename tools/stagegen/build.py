"""Scene assembly, hsdgen build and the checks on the built archive."""

import fnmatch
import json
import sys
from pathlib import Path

from . import checks, layout, paths, source, toolchain
from .design import Design, require

sys.path.insert(0, str(paths.TOOLS))
import stagepack  # noqa: E402

# gx texture formats a stage archive may carry
GX_FORMATS = {
    "I4",
    "I8",
    "IA4",
    "IA8",
    "RGB565",
    "RGB5A3",
    "RGBA8",
    "CMP",
    "CI4",
    "CI8",
}
COORD_TOLERANCE = 0.01
# link fields the dump and the scene share
LINK_KEYS = ("vertices", "previous", "next", "physics", "property", "material")


class BuildError(Exception):
    pass


def scene(design: Design) -> dict:
    result = {}
    if not design.copied:
        scale = source.stage_scale(design.base)
        collision = layout.build(design.layout)
        result["collision"] = layout.scene_collision(
            collision, design.layout.surface, scale
        )
        result["points"] = layout.scene_points(design.layout, scale)
        camera = design.section("kit").get("camera")
        if camera is not None:
            result["camera"] = str(paths.archive(camera))
    lights = design.section("kit").get("lights")
    if lights is not None:
        code, _, gobj = lights.partition(":")
        result["lights"] = {
            "source": str(paths.archive(code)),
            "donor_gobj": int(gobj),
            "gobj": int(
                require(design.section("kit"), "stage_gobj", "design.toml [kit]")
            ),
        }
    if design.generated:
        kit = design.src / "kit.json"
        if not kit.exists():
            raise BuildError(
                f"{kit.relative_to(paths.ROOT)} is missing, run: stagegen.py model {design.slug}"
            )
        result["kit"] = json.loads(kit.read_text(encoding="utf-8"))
    return result


def write_scene(design: Design) -> Path:
    design.src.mkdir(parents=True, exist_ok=True)
    path = design.src / "scene.json"
    path.write_text(json.dumps(scene(design)), encoding="utf-8")
    return path


def is_power_of_two(value: int) -> bool:
    return value > 0 and value & (value - 1) == 0


def check_collision(built: dict, wanted: dict, report: checks.Report) -> None:
    same_vertices = len(built["vertices"]) == len(wanted["vertices"]) and all(
        abs(a - b) <= COORD_TOLERANCE
        for left, right in zip(built["vertices"], wanted["vertices"])
        for a, b in zip(left, right)
    )
    report.check(same_vertices, "built collision vertices differ from the scene")
    links = [{key: link[key] for key in LINK_KEYS} for link in built["links"]]
    report.check(
        links == wanted["links"], "built collision lines differ from the scene"
    )
    report.check(
        built["ranges"] == wanted["ranges"], "built line ranges differ from the scene"
    )


def check_textures(gobjs: list, report: checks.Report) -> None:
    for gobj in gobjs:
        for joint in gobj["joints"]:
            for dobj in joint["dobjs"]:
                for texture in dobj.get("mobj", {}).get("textures", []):
                    if "size" not in texture:
                        continue
                    report.check(
                        texture["format"] in GX_FORMATS,
                        f"texture {texture['file']} has format {texture['format']}",
                    )


def check_model(design: Design, dump: dict, report: checks.Report) -> None:
    """The stage gobj holds every node of the kit and draws triangles."""
    index = int(require(design.section("kit"), "stage_gobj", "design.toml [kit]"))
    gobj = dump["map_head"]["gobjs"][index]
    wanted = json.loads((design.src / "kit.json").read_text(encoding="utf-8"))["gobjs"][
        0
    ]["nodes"]
    roots = [joint for joint in gobj["joints"] if joint["parent"] == 0]
    report.check(
        len(roots) == len(wanted),
        f"stage gobj has {len(roots)} nodes, the kit has {len(wanted)}",
    )
    triangles = sum(
        polygon["triangles"]
        for joint in gobj["joints"]
        for dobj in joint["dobjs"]
        for polygon in dobj["pobjs"]
    )
    report.check(triangles > 0, "stage gobj draws no triangles")
    print(f"stage gobj {index}: {len(gobj['joints'])} joints, {triangles} triangles")


def check_archive(design: Design, archive: Path, expected: dict) -> checks.Report:
    report = checks.Report()
    size = archive.stat().st_size
    # the game loads every stage archive into one heap, so the largest vanilla one bounds what fits
    vanilla = (
        path
        for path in paths.GAME_FILES.glob("Gr*.dat")
        if not fnmatch.fnmatch(path.name, stagepack.STAGE_GLOB)
    )
    budget = max(path.stat().st_size for path in vanilla)
    report.check(
        size <= budget,
        f"archive is {size} bytes, the largest vanilla stage is {budget}",
    )
    kinds = stagepack.stage_kinds(archive)
    base_kind = stagepack.BASE_BY_CODE[design.base][1]
    report.check(
        base_kind in kinds, f"archive lost the {design.base} param row {base_kind}"
    )

    dump_path = design.src / "built.json"
    toolchain.hsdgen("dump", archive, dump_path)
    dump = json.loads(dump_path.read_text(encoding="utf-8"))
    if "collision" in expected:
        check_collision(dump["coll_data"], expected["collision"], report)
    check_textures(dump["map_head"]["gobjs"], report)
    if design.generated:
        check_model(design, dump, report)
    print(f"archive {size} bytes, param rows {kinds[:3]}...")
    return report


def build(design: Design) -> Path:
    if design.base not in stagepack.BASE_BY_CODE:
        raise BuildError(f"stagepack has no base stage {design.base}")
    report = checks.Report()
    if not design.copied:
        report = checks.check_layout(design.layout)
        if report.errors:
            raise BuildError("layout checks failed:\n" + report.text())
    path = write_scene(design)
    for stale in design.folder.glob("*.dat"):
        stale.unlink()
    archive = design.folder / paths.archive_name(design.base)
    toolchain.hsdgen("build", paths.archive(design.base), path, archive)
    report.extend(
        check_archive(design, archive, json.loads(path.read_text(encoding="utf-8")))
    )
    print(report.text())
    if report.errors:
        raise BuildError(f"{archive.relative_to(paths.ROOT)} failed its checks")
    return archive
