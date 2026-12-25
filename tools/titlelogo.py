#!/usr/bin/env python3

"""Build the title screen's "SMelee" logo word from the game's own art.

The word under SUPER SMASH BROS. is three textures: the letters, the same
letters with lit edges and a soft glow. Each one is widened by an S cut from the
vanilla Success! banner and finished like the letters beside it, which stay as
they are. Written to game/files for src/mod/title/titlelogo.c. Nothing from the
disc is stored in the repo.
"""

import argparse
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

import banner
import costumepack
import stagepack
from banner import BannerError

SOURCE_FILE = stagepack.FILES_DIR / "GmTtAll.usd"
JOINT_SYMBOL = "TtlMoji_Top_joint"
MATANIM_SYMBOL = "TtlMoji_Top_matanim_joint"

# names shared with src/mod/title/titlelogo.c
ART_FILE = "GmTtMod.dat"
ART_SYMBOL = "modTitleLogoArt"

GX_I4 = 0
GX_I8 = 1
WORD_JOINT = 23  # tree order, the glow follows it
GLOW_JOINT = 24


class Offset:
    """HSD struct fields the banner tool does not read."""

    ANIM_CHILD = 0x0
    ANIM_NEXT = 0x4
    ANIM_MATANIM = 0x8
    MATANIM_TEXANIM = 0x8
    TEXANIM_IMAGES = 0xC


class Letter:
    """The S in texture pixels, sized against the M."""

    WIDTH = 36
    GAP = 4
    TOP = 3
    BOTTOM = 37
    ADDED = WIDTH + GAP


class Finish:
    """Look of the vanilla letters, measured on GmTtAll.usd."""

    SMEAR = 7  # rows the letters are blurred over, up and down only
    FACE = 238
    LIT_FACE = 170
    LIT_EDGE = 255
    EDGE = 2.0
    GLOW_SPREAD = (5, 19)  # rows then columns
    GLOW_FACE = 241
    GLOW_PAD = 8  # columns the glow reaches past the word on each side


def joints(archive: banner.Archive, joint: int, anim: int):
    """Joints in tree order with the material anim node beside each."""
    while joint:
        yield joint, anim
        child = archive.pointer(anim + Offset.ANIM_CHILD) if anim else 0
        yield from joints(
            archive, archive.pointer(joint + banner.Offset.JOINT_CHILD), child
        )
        joint = archive.pointer(joint + banner.Offset.JOINT_NEXT)
        anim = archive.pointer(anim + Offset.ANIM_NEXT) if anim else 0


def read_image(archive: banner.Archive, desc: int, wanted: int) -> np.ndarray:
    texture_format = archive.word(desc + banner.Offset.IMAGE_FORMAT)
    if texture_format != wanted:
        raise BannerError(f"title texture has format {texture_format}, not {wanted}")
    width = archive.half(desc + banner.Offset.IMAGE_WIDTH)
    height = archive.half(desc + banner.Offset.IMAGE_HEIGHT)
    rgba = costumepack.decode_texture(
        archive.body, archive.pointer(desc), texture_format, width, height
    )
    return rgba[..., 0].astype(np.float32)


def vanilla_word() -> tuple:
    """The letters, the lit letters and the glow."""
    archive = banner.Archive(SOURCE_FILE)
    tree = list(
        joints(archive, archive.roots[JOINT_SYMBOL], archive.roots[MATANIM_SYMBOL])
    )
    matanim = archive.pointer(tree[WORD_JOINT][1] + Offset.ANIM_MATANIM)
    texanim = archive.pointer(matanim + Offset.MATANIM_TEXANIM)
    images = archive.pointer(texanim + Offset.TEXANIM_IMAGES)
    glow = banner.tobj(archive, tree[GLOW_JOINT][0])
    return (
        read_image(archive, archive.pointer(images), GX_I4),
        read_image(archive, archive.pointer(images + 4), GX_I4),
        read_image(archive, archive.pointer(glow + banner.Offset.TOBJ_IMAGE), GX_I8),
    )


def letter(height: int, ringed: bool) -> np.ndarray:
    """Supersampled S on a canvas as high as the word, its ring makes it heavier."""
    rgba = banner.texture(
        banner.Archive(banner.SOURCE_FILE), banner.Model.SUCCESS
    ).rgba()
    body = banner.fill_body(rgba)
    if ringed:
        opaque = rgba[..., 3] == banner.OPAQUE
        body |= opaque & (rgba[..., :3].min(-1) > banner.WHITE_MIN)
    parts, _ = ndimage.label(body)
    sizes = np.bincount(parts.ravel())
    first = min(
        (part for part in range(1, len(sizes)) if sizes[part] > banner.HOLE_AREA),
        key=lambda part: np.nonzero(parts == part)[1].min(),
    )
    rows, cols = np.nonzero(parts == first)
    mask = (parts == first)[rows.min() : rows.max() + 1, cols.min() : cols.max() + 1]
    scale = banner.SUPERSAMPLE
    size = Letter.WIDTH * scale, (Letter.BOTTOM - Letter.TOP) * scale
    image = Image.fromarray(mask.astype(np.uint8) * banner.OPAQUE)
    canvas = np.zeros((height * scale, Letter.ADDED * scale), bool)
    canvas[Letter.TOP * scale : Letter.BOTTOM * scale, : size[0]] = (
        np.array(image.resize(size, Image.BICUBIC)) > banner.OPAQUE // 2
    )
    return canvas


def smear(values: np.ndarray) -> np.ndarray:
    return ndimage.uniform_filter1d(values, Finish.SMEAR, axis=0, mode="constant")


def widen(vanilla: np.ndarray, added: np.ndarray) -> np.ndarray:
    return np.concatenate([added, vanilla], 1)


def render() -> list:
    """The three textures in the order of modTitleLogo_Art."""
    plain, lit, glow = vanilla_word()
    # the ring would close the notches of the letter, its glow needs the weight
    mask = letter(plain.shape[0], ringed=False)
    heavy = banner.coverage(letter(plain.shape[0], ringed=True))
    face = banner.coverage(mask)
    core = banner.coverage(banner.inside(mask, Finish.EDGE))
    edges = face * Finish.LIT_EDGE - core * (Finish.LIT_EDGE - Finish.LIT_FACE)

    # the glow is the word blurred, so only what the S adds is laid over vanilla
    pad = Finish.GLOW_PAD
    word = np.pad(smear(heavy), ((0, 0), (pad, plain.shape[1] + pad)))
    halo = ndimage.uniform_filter(word, Finish.GLOW_SPREAD, mode="constant")
    base = np.pad(glow, ((0, 0), (Letter.ADDED, 0)))
    shine = np.minimum(base + halo * Finish.GLOW_FACE, banner.OPAQUE)
    return [
        (widen(plain, smear(face) * Finish.FACE), GX_I4),
        (widen(lit, smear(edges)), GX_I4),
        (shine, GX_I8),
    ]


def write_art(path: Path, images: list) -> None:
    """Archive layout mirrors modTitleLogo_Art in src/mod/title/titlelogo.c."""
    descs = 4 * len(images)
    size = descs + stagepack.IMAGE_DESC_SIZE * len(images)
    body = bytearray(stagepack.align(size, stagepack.IMAGE_ALIGN))
    relocs = []
    for index, (pixels, texture_format) in enumerate(images):
        desc = descs + stagepack.IMAGE_DESC_SIZE * index
        height, width = pixels.shape
        struct.pack_into(">I", body, index * 4, desc)
        struct.pack_into(">IHHI", body, desc, len(body), width, height, texture_format)
        relocs += [index * 4, desc]
        rgba = np.repeat(np.rint(pixels).astype(np.uint8)[..., None], 4, -1)
        body += costumepack.encode_direct(rgba, texture_format)
        body += bytes(stagepack.align(len(body), stagepack.IMAGE_ALIGN) - len(body))
    stagepack.write_archive(path, body, relocs, ART_SYMBOL)


def check() -> None:
    banner.check()
    if not SOURCE_FILE.exists():
        raise BannerError(f"{SOURCE_FILE.relative_to(stagepack.ROOT)} is missing")


def build() -> None:
    target = stagepack.FILES_DIR / ART_FILE
    target.unlink(missing_ok=True)
    check()
    write_art(target, render())
    print(f"built the title logo into {target.relative_to(stagepack.ROOT)}")


def installed() -> list:
    target = stagepack.FILES_DIR / ART_FILE
    return [target] if target.exists() else []


def preview(path: Path) -> None:
    check()
    images = [pixels for pixels, _ in render()]
    width = max(image.shape[1] for image in images)
    rows = [np.pad(image, ((0, 4), (0, width - image.shape[1]))) for image in images]
    Image.fromarray(np.concatenate(rows).astype(np.uint8)).save(path)
    print(f"wrote {path}")


def main() -> None:
    parser = argparse.ArgumentParser(description="title screen logo")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("build", help="write the logo into game/files")
    viewer = commands.add_parser("preview", help="write the textures as one png")
    viewer.add_argument("path", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "build":
            build()
        else:
            preview(args.path)
    except stagepack.PackError as error:
        sys.exit(f"titlelogo: {error}")


if __name__ == "__main__":
    main()
