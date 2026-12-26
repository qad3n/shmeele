#!/usr/bin/env python3

"""Build the title screen's "ShMelee" logo word from the game's own art.

The word under SUPER SMASH BROS. is three textures: the letters, the same
letters with lit edges and a soft glow. Each one is widened by a drawn S and an h
cut from the vanilla Sudden Death banner, finished like the letters beside them,
which stay as they are. Written to game/files for src/mod/title/logo.c. Nothing from the
disc is stored in the repo.
"""

import argparse
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

import banner
import costumepack
import stagepack
from banner import BannerError

SOURCE_FILE = stagepack.FILES_DIR / "GmTtAll.usd"
JOINT_SYMBOL = "TtlMoji_Top_joint"
MATANIM_SYMBOL = "TtlMoji_Top_matanim_joint"

# names shared with src/mod/title/logo.c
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


@dataclass(frozen=True)
class Letter:
    """A letter cut from a vanilla banner, its width in texture pixels."""

    model: int
    place: int  # position among the letters of that banner
    width: int


@dataclass(frozen=True)
class DrawnLetter:
    """A round letter that reads the same upside down, in texture pixels."""

    notch: tuple  # corners of the upper opening as column and row
    curve: float  # superellipse power of the outline, 2 is an ellipse
    width: int


# the strokes of the Success! banner's S are thinner than the smear
DRAWN_S = DrawnLetter(
    notch=(
        (14, 6.5),
        (21, 6.5),
        (21, 8.5),
        (36, 8.5),
        (36, 17),
        (33, 15.5),
        (28, 14.4),
        (21, 13.4),
        (16, 12.6),
        (14, 11),
    ),
    curve=2.8,
    width=36,
)

# left to right in front of the M
LETTERS = [DRAWN_S, Letter(banner.Model.DEATH, -1, 36)]


class Row:
    """Letter placement in texture pixels, sized against the M."""

    GAP = 4
    TOP = 3
    BOTTOM = 37


ADDED = sum(letter.width + Row.GAP for letter in LETTERS)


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


def cut(look: Letter, ringed: bool) -> np.ndarray:
    """Tight mask of a banner letter, its ring makes it heavier."""
    rgba = banner.texture(banner.Archive(banner.SOURCE_FILE), look.model).rgba()
    body = banner.fill_body(rgba)
    if ringed:
        opaque = rgba[..., 3] == banner.OPAQUE
        body |= opaque & (rgba[..., :3].min(-1) > banner.WHITE_MIN)
    parts, _ = ndimage.label(body)
    sizes = np.bincount(parts.ravel())
    found = sorted(
        (part for part in range(1, len(sizes)) if sizes[part] > banner.HOLE_AREA),
        key=lambda part: np.nonzero(parts == part)[1].min(),
    )
    mask = parts == found[look.place]
    rows, cols = np.nonzero(mask)
    return mask[rows.min() : rows.max() + 1, cols.min() : cols.max() + 1]


def draw(look: DrawnLetter, size: tuple) -> np.ndarray:
    """Supersampled mask of a drawn letter, size is columns then rows."""
    cols, rows = (np.abs(np.linspace(-1, 1, count)) ** look.curve for count in size)
    body = cols + rows[:, None] <= 1
    corners = [
        (col * banner.SUPERSAMPLE, row * banner.SUPERSAMPLE) for col, row in look.notch
    ]
    image = Image.new("L", size)
    ImageDraw.Draw(image).polygon(corners, fill=banner.OPAQUE)
    notch = np.array(image) > 0
    return body & ~notch & ~notch[::-1, ::-1]


def borrow(look: Letter, size: tuple, ringed: bool) -> np.ndarray:
    """Supersampled mask of a banner letter, size is columns then rows."""
    mask = cut(look, ringed).astype(np.uint8) * banner.OPAQUE
    image = Image.fromarray(mask).resize(size, Image.BICUBIC)
    return np.array(image) > banner.OPAQUE // 2


def letters(height: int, ringed: bool) -> np.ndarray:
    """Supersampled new letters on a canvas as high as the word."""
    scale = banner.SUPERSAMPLE
    canvas = np.zeros((height * scale, ADDED * scale), bool)
    left = 0
    for look in LETTERS:
        size = look.width * scale, (Row.BOTTOM - Row.TOP) * scale
        drawn = isinstance(look, DrawnLetter)
        box = slice(Row.TOP * scale, Row.BOTTOM * scale), slice(left, left + size[0])
        canvas[box] = draw(look, size) if drawn else borrow(look, size, ringed)
        left += size[0] + Row.GAP * scale
    return canvas


def smear(values: np.ndarray) -> np.ndarray:
    return ndimage.uniform_filter1d(values, Finish.SMEAR, axis=0, mode="constant")


def widen(vanilla: np.ndarray, added: np.ndarray) -> np.ndarray:
    return np.concatenate([added, vanilla], 1)


def render() -> list:
    """The three textures in the order of Art."""
    plain, lit, glow = vanilla_word()
    # the ring would close the notches of the letters, their glow needs the weight
    mask = letters(plain.shape[0], ringed=False)
    heavy = banner.coverage(letters(plain.shape[0], ringed=True))
    face = banner.coverage(mask)
    core = banner.coverage(banner.inside(mask, Finish.EDGE))
    edges = face * Finish.LIT_EDGE - core * (Finish.LIT_EDGE - Finish.LIT_FACE)

    # the glow is the word blurred, so only what the letters add is laid over vanilla
    pad = Finish.GLOW_PAD
    word = np.pad(smear(heavy), ((0, 0), (pad, plain.shape[1] + pad)))
    halo = ndimage.uniform_filter(word, Finish.GLOW_SPREAD, mode="constant")
    base = np.pad(glow, ((0, 0), (ADDED, 0)))
    shine = np.minimum(base + halo * Finish.GLOW_FACE, banner.OPAQUE)
    return [
        (widen(plain, smear(face) * Finish.FACE), GX_I4),
        (widen(lit, smear(edges)), GX_I4),
        (shine, GX_I8),
    ]


def write_art(path: Path, images: list) -> None:
    """Archive layout mirrors Art in src/mod/title/logo.c."""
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
