#!/usr/bin/env python3

"""Design, model and build stages from vanilla stage parts on a vanilla base.

setup, new, layout, model, build, diff, preview, all, dump and locate. design.toml in
stages/<slug>/ is the one source of truth.
"""

import argparse
import sys

from stagegen import (
    build,
    checks,
    design,
    layoutdiff,
    model,
    paths,
    scenes,
    source,
    svg,
    toolchain,
)

sys.path.insert(0, str(paths.TOOLS))
import stagepack  # noqa: E402


def stage_toml(name: str, base: str) -> str:
    return (
        f"name = {design.toml_value(name)}\n"
        f"# stage the archive is built on: {stagepack.BASE_BY_CODE[base][3]}\n"
        f'base = "{base}"\n'
        f"# true keeps that stage's hazards\n"
        f"hazards = false\n"
        f"# sort group on the stage select page\n"
        f"group = {design.toml_value(stagepack.DEFAULT_GROUP)}\n"
    )


def write_stage_toml(stage: design.Design) -> None:
    """Keeps the pack's base in step with the design."""
    if stage.base not in stagepack.BASE_BY_CODE:
        raise build.BuildError(f"stagepack has no base stage {stage.base}")
    (stage.folder / "stage.toml").write_text(
        stage_toml(stage.name, stage.base), encoding="utf-8"
    )


def new(args) -> None:
    folder = paths.STAGES / args.slug
    if (folder / "design.toml").exists():
        raise design.DesignError(
            f"{folder.relative_to(paths.ROOT)} already has a design.toml"
        )
    (folder / "ref").mkdir(parents=True, exist_ok=True)
    (folder / "src").mkdir(exist_ok=True)
    (folder / "design.toml").write_text(
        design.render(args.name, args.theme, args.source), encoding="utf-8"
    )
    write_stage_toml(design.load(args.slug))
    print(f"created {folder.relative_to(paths.ROOT)} from the {args.theme} theme")
    print(
        f"next: put reference images in {(folder / 'ref').relative_to(paths.ROOT)}, then stagegen.py layout {args.slug}"
    )


def layout(args) -> None:
    stage = design.load(args.slug)
    stage.src.mkdir(parents=True, exist_ok=True)
    target = stage.src / "layout.svg"
    target.write_text(svg.render(stage.layout, stage.name), encoding="utf-8")
    print(f"wrote {target.relative_to(paths.ROOT)}")
    if not stage.copied:
        report = checks.check_layout(stage.layout)
        print(report.text())
        if report.errors:
            raise build.BuildError("fix the layout in design.toml")
    print(f"next: stagegen.py model {args.slug}")


def model_stage(args) -> None:
    stage = design.load(args.slug)
    output = model.build(stage)
    print(f"wrote {output.relative_to(paths.ROOT)}")
    print(f"next: stagegen.py build {args.slug}")


def preview(args) -> None:
    stage = design.load(args.slug)
    folder = model.preview(stage)
    print(f"wrote {folder.relative_to(paths.ROOT)}, icon.png and banner.png")
    print("next: stagegen.py install")


def diff(args) -> None:
    stage = design.load(args.slug)
    code = layoutdiff.layout_code(stage)
    lines = layoutdiff.differences(stage)
    shown = 40
    for line in lines[:shown]:
        print(line)
    if len(lines) > shown:
        print(f"... {len(lines) - shown} more")
    print(f"layout diff against {paths.archive_name(code)}: {len(lines)} differences")
    if lines:
        raise build.BuildError("the layout is not a value for value copy")
    print(f"next: stagegen.py preview {args.slug}")


def everything(args) -> None:
    layout(args)
    model_stage(args)
    build_stage(args)
    diff(args)
    preview(args)
    install(args)


def build_stage(args) -> None:
    stage = design.load(args.slug)
    write_stage_toml(stage)
    archive = build.build(stage)
    print(f"built {archive.relative_to(paths.ROOT)}")
    print(f"next: stagegen.py diff {args.slug}")


def install(args) -> None:
    stagepack.build()


def dump(args) -> None:
    toolchain.hsdgen(
        "dump",
        args.archive,
        args.output,
        *(["--textures", args.textures] if args.textures else []),
    )
    print(f"wrote {args.output}")


def locate(args) -> None:
    scenes.locate(args.folder)


def main() -> None:
    parser = argparse.ArgumentParser(
        description="stages built from vanilla stage parts"
    )
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser(
        "setup", help="HSDLib, stage scenes, pillow and numpy, hsdgen, Blender check"
    )
    creator = commands.add_parser("new", help="create stages/<slug> from a theme")
    creator.add_argument("slug")
    creator.add_argument("--name", required=True)
    creator.add_argument("--theme", default=design.DEFAULT_THEME)
    creator.add_argument("--source", choices=("generated", "base"), default="generated")
    for name, help_text in (
        ("layout", "write src/layout.svg, the layout read from the vanilla archive"),
        ("model", "assemble the kit parts and the deck into src/kit.json"),
        ("build", "build the stage archive in stages/<slug> and check it"),
        ("diff", "diff every gameplay value against the vanilla layout archive"),
        ("preview", "render the built archive beside its vanilla references"),
        ("all", "layout, model, build, diff, preview and install"),
    ):
        commands.add_parser(name, help=help_text).add_argument("slug")
    commands.add_parser("install", help="install stages/ into game/files")
    dumper = commands.add_parser("dump", help="dump an archive to json")
    dumper.add_argument("archive")
    dumper.add_argument("output")
    dumper.add_argument("--textures")
    commands.add_parser(
        "locate", help="archive joints that draw a stage scene object"
    ).add_argument("folder")
    args = parser.parse_args()
    handlers = {
        "setup": lambda _: toolchain.setup(),
        "new": new,
        "layout": layout,
        "model": model_stage,
        "preview": preview,
        "build": build_stage,
        "diff": diff,
        "all": everything,
        "install": install,
        "dump": dump,
        "locate": locate,
    }
    try:
        handlers[args.command](args)
    except (
        design.DesignError,
        build.BuildError,
        model.ModelError,
        scenes.SceneError,
        source.SourceError,
        toolchain.ToolError,
        stagepack.PackError,
    ) as error:
        sys.exit(f"stagegen: {error}")


if __name__ == "__main__":
    main()
