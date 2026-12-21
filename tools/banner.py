#!/usr/bin/env python3

"""Build the mod's end of match banners in the look of the vanilla Game! banner.

Game! in IfAll is one CI8 texture: Impact letters with a streaked gradient fill,
a white ring, a dropped black outline and a soft shadow. Every banner here is
set and layered with the measurements of that texture, borrows the fill and the
palette of a vanilla banner and is written to game/files for
src/mod/match/banner.c. Nothing from the disc is stored in the repo.
"""

import argparse
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import stagepack

try:
    from scipy import ndimage
except ImportError:
    ndimage = None

FONT_FILE = stagepack.ROOT / "tools" / "fonts" / "Impact.TTF"
SOURCE_FILE = stagepack.FILES_DIR / "IfAll.usd"
MODELS_SYMBOL = "ScInfCnt_scene_models"

# names shared with src/mod/match/banner.c
ART_FILE = "IfMod.dat"
ART_SYMBOL = "modBannerArt"


class Model:
    """Rows of ScInfCnt_scene_models."""

    TIME = 0
    GAME = 5


@dataclass(frozen=True)
class Banner:
    word: str
    source: int  # vanilla banner whose fill and palette it borrows


# order mirrors modBanner_Kind in src/mod/match/banner.h
BANNERS = [Banner("Nice!", Model.TIME)]


@dataclass(frozen=True)
class Style:
    scale: tuple  # texture pixels per em, x then y
    base: float  # baseline row


# measured on Game!: lowercase is squashed and round letters sit higher so
# their overshoot meets the flat bottoms
STYLES = {
    "cap": Style((143.0, 133.1), 117.25),
    "flat": Style((139.3, 107.8), 117.5),
    "round": Style((144.7, 104.75), 115.3),
    "bang": Style((147.7, 137.3), 118.4),
}
ROUND = set("abcdegopqs")


class Gap:
    """Closest distance between two letters in texture pixels."""

    CAP = 10.5
    LETTER = 13.0
    BANG = 19.4


class Layer:
    """Distances in texture pixels from the letter edge, outward positive."""

    RING_IN = -1.5
    RING_OUT = 3.0
    OUTLINE = 10.0
    DROP = 3.25
    SHADOW = (11.25, 10.25)  # rows then columns
    SHADOW_ALPHA = 145
    CENTER = 260.0  # ink centre column of Game!


class Offset:
    """HSD struct fields read from IfAll."""

    MODEL_JOINT = 0x0
    JOINT_FLAGS = 0x4
    JOINT_CHILD = 0x8
    JOINT_NEXT = 0xC
    JOINT_DOBJ = 0x10
    DOBJ_NEXT = 0x4
    DOBJ_MOBJ = 0x8
    MOBJ_TOBJ = 0x8
    TOBJ_IMAGE = 0x4C
    TOBJ_TLUT = 0x50
    IMAGE_WIDTH = 0x4
    IMAGE_HEIGHT = 0x6
    IMAGE_FORMAT = 0x8
    TLUT_COUNT = 0xC


SUPERSAMPLE = 4
JOINT_SPLINE = 0x4000
GX_C8 = 9
TILE = (4, 8)  # C8 tile rows then columns
LUT_SIZE = 256
WHITE_MIN = 200  # channel floor of the white ring
HOLE_AREA = 300  # counters are smaller than any letter body
HOLE_REACH = 8
STREAK_REACH = 120  # farthest pixel a streak is followed
RAMP_SMOOTH = 5  # rows averaged into one gradient step
EDGE_MARGIN = 2  # fill pixels this close to the ring carry its anti aliasing
FONT_PAD = 2.0  # em of room around a rendered glyph
OPAQUE = 255
ROW_SIZE = 8
IMAGE_DESC_SIZE = stagepack.IMAGE_DESC_SIZE
IMAGE_ALIGN = stagepack.IMAGE_ALIGN


class BannerError(Exception):
    pass


class Archive:
    def __init__(self, path: Path):
        data = path.read_bytes()
        header = stagepack.ARCHIVE_HEADER
        _, body, relocs, roots, refs = struct.unpack_from(">5I", data)
        table = header + body
        self.body = data[header:table]
        self.relocs = set(struct.unpack_from(f">{relocs}I", data, table))
        entries = table + relocs * 4
        names = entries + (roots + refs) * 8
        self.roots = {}
        for i in range(roots):
            offset, name = struct.unpack_from(">II", data, entries + i * 8)
            end = data.index(b"\0", names + name)
            self.roots[data[names + name : end].decode()] = offset

    def word(self, offset: int) -> int:
        return struct.unpack_from(">I", self.body, offset)[0]

    def half(self, offset: int) -> int:
        return struct.unpack_from(">H", self.body, offset)[0]

    def pointer(self, offset: int) -> int:
        return self.word(offset) if offset in self.relocs else 0


@dataclass
class Texture:
    indices: np.ndarray  # rows by columns
    lut: bytes  # rgb5a3 entries as stored
    colors: np.ndarray  # rgba per entry

    def rgba(self) -> np.ndarray:
        return self.colors[self.indices]


def rgb5a3(value: int) -> tuple:
    if value & 0x8000:
        return tuple((value >> shift & 0x1F) * 255 // 0x1F for shift in (10, 5, 0)) + (
            OPAQUE,
        )
    rgb = tuple((value >> shift & 0xF) * 0x11 for shift in (8, 4, 0))
    return rgb + ((value >> 12 & 0x7) * OPAQUE // 7,)


def tobj(archive: Archive, joint: int) -> int:
    while joint:
        dobj = 0
        if not archive.word(joint + Offset.JOINT_FLAGS) & JOINT_SPLINE:
            dobj = archive.pointer(joint + Offset.JOINT_DOBJ)
        while dobj:
            mobj = archive.pointer(dobj + Offset.DOBJ_MOBJ)
            if mobj and archive.pointer(mobj + Offset.MOBJ_TOBJ):
                return archive.pointer(mobj + Offset.MOBJ_TOBJ)
            dobj = archive.pointer(dobj + Offset.DOBJ_NEXT)
        found = tobj(archive, archive.pointer(joint + Offset.JOINT_CHILD))
        if found:
            return found
        joint = archive.pointer(joint + Offset.JOINT_NEXT)
    return 0


def texture(archive: Archive, model: int) -> Texture:
    models = archive.roots[MODELS_SYMBOL]
    desc = archive.pointer(models + model * 4)
    found = tobj(archive, archive.pointer(desc + Offset.MODEL_JOINT))
    image = archive.pointer(found + Offset.TOBJ_IMAGE)
    tlut = archive.pointer(found + Offset.TOBJ_TLUT)
    if archive.word(image + Offset.IMAGE_FORMAT) != GX_C8 or not tlut:
        raise BannerError(f"banner {model} is not a C8 texture")
    width = archive.half(image + Offset.IMAGE_WIDTH)
    height = archive.half(image + Offset.IMAGE_HEIGHT)
    pixels = archive.pointer(image)
    tiles = np.frombuffer(archive.body, np.uint8, width * height, pixels)
    rows, cols = TILE
    tiles = tiles.reshape(height // rows, width // cols, rows, cols)
    indices = tiles.transpose(0, 2, 1, 3).reshape(height, width)
    table = archive.pointer(tlut)
    lut = archive.body[table : table + archive.half(tlut + Offset.TLUT_COUNT) * 2]
    values = struct.unpack(f">{len(lut) // 2}H", lut)
    colors = np.zeros((LUT_SIZE, 4), np.float32)
    colors[: len(values)] = [rgb5a3(value) for value in values]
    return Texture(indices, lut.ljust(LUT_SIZE * 2, b"\0"), colors)


def known_fill(rgba: np.ndarray) -> np.ndarray:
    """Fill pixels of a vanilla banner clear of its ring and counters."""
    opaque = rgba[..., 3] == OPAQUE
    white = opaque & (rgba[..., :3].min(-1) > WHITE_MIN)
    labels, _ = ndimage.label(~white)
    edges = np.concatenate([labels[0], labels[-1], labels[:, 0], labels[:, -1]])
    body = ~white & ~np.isin(labels, edges)
    parts, count = ndimage.label(body)
    for part in range(1, count + 1):
        mask = parts == part
        reach = ndimage.binary_dilation(mask, iterations=HOLE_REACH)
        if mask.sum() < HOLE_AREA and (reach & body & ~mask).any():
            body &= ~mask
    return ndimage.binary_erosion(body, iterations=EDGE_MARGIN)


def ramp(color: np.ndarray, known: np.ndarray) -> np.ndarray:
    """Mean fill colour of every row, the vertical gradient under the streaks."""
    counts = known.sum(1)
    filled = counts > 0
    sums = (color * known[..., None]).sum(1)
    rows = np.arange(len(counts))
    means = np.empty((len(counts), 3), np.float32)
    for channel in range(3):
        values = sums[filled, channel] / counts[filled]
        means[:, channel] = np.interp(rows, rows[filled], values)
    return ndimage.uniform_filter1d(means, RAMP_SMOOTH, axis=0)


def streak(detail: np.ndarray, known: np.ndarray) -> tuple:
    """One pixel step along the streaks, from the structure tensor of the fill."""
    light = detail.mean(-1)
    across = np.gradient(light, axis=1)[known]
    down = np.gradient(light, axis=0)[known]
    tensor = (across**2).sum() - (down**2).sum(), 2 * (across * down).sum()
    # the light changes fastest across the streaks so they run at a right angle
    angle = np.arctan2(tensor[1], tensor[0]) / 2 + np.pi / 2
    return np.sin(angle), np.cos(angle)


def plate(rgba: np.ndarray, need: np.ndarray) -> np.ndarray:
    """The vanilla fill, extended where the new letters reach past it.

    New pixels take the gradient of their own row and the streak detail of the
    nearest vanilla fill pixel along the streak direction.
    """
    known = known_fill(rgba)
    color = rgba[..., :3]
    gradient = ramp(color, known)
    detail = color - gradient[:, None, :]
    step = streak(detail, known)
    height, width = known.shape
    rows, cols = np.nonzero(need & ~known)
    found = np.zeros(len(rows), bool)
    picked = np.zeros((len(rows), 3), np.float32)
    for distance in range(1, STREAK_REACH):
        for sign in (1, -1):
            row = np.rint(rows + sign * distance * step[0]).astype(int)
            col = np.rint(cols + sign * distance * step[1]).astype(int)
            hit = ~found & (row >= 0) & (row < height) & (col >= 0) & (col < width)
            hit[hit] = known[row[hit], col[hit]]
            picked[hit] = detail[row[hit], col[hit]]
            found |= hit
    _, nearest = ndimage.distance_transform_edt(~known, return_indices=True)
    rest = ~found
    picked[rest] = detail[
        nearest[0][rows[rest], cols[rest]], nearest[1][rows[rest], cols[rest]]
    ]
    out = color.copy()
    out[rows, cols] = gradient[rows] + picked
    return np.clip(out, 0, OPAQUE)


def style(letter: str) -> Style:
    if letter == "!":
        return STYLES["bang"]
    if letter.isupper():
        return STYLES["cap"]
    return STYLES["round" if letter in ROUND else "flat"]


def glyph(letter: str) -> tuple:
    """Supersampled mask of one letter and its baseline row."""
    look = style(letter)
    size = round(look.scale[1] * SUPERSAMPLE)
    font = ImageFont.truetype(str(FONT_FILE), size)
    room = round(size * FONT_PAD)
    image = Image.new("L", (room, room))
    base = room // 2
    ImageDraw.Draw(image).text(
        (size // 2, base), letter, font=font, fill=OPAQUE, anchor="ls"
    )
    left, top, right, bottom = image.getbbox()
    image = image.crop((left, top, right, bottom))
    stretch = round(image.width * look.scale[0] / look.scale[1])
    image = image.resize((stretch, image.height), Image.LANCZOS)
    return np.array(image) > OPAQUE // 2, base - top


def gap(previous: str, letter: str) -> float:
    if letter == "!":
        return Gap.BANG
    if previous.isupper():
        return Gap.CAP
    return Gap.LETTER


def place(field: np.ndarray, mask: np.ndarray, top: int, left: int) -> float:
    rows, cols = np.nonzero(mask)
    return field[rows + top, cols + left].min()


def layout(word: str, size: tuple) -> np.ndarray:
    """Supersampled letter mask of the word, centred like Game!."""
    height, width = size[0] * SUPERSAMPLE, size[1] * SUPERSAMPLE
    wide = width * 2
    canvas = np.zeros((height, wide), bool)
    previous = None
    for letter in word:
        mask, base = glyph(letter)
        top = round(style(letter).base * SUPERSAMPLE) - base
        if previous is None:
            left = 0
        else:
            field = ndimage.distance_transform_edt(~canvas)
            target = gap(previous, letter) * SUPERSAMPLE
            low, high = 0, wide - mask.shape[1]
            while low < high:
                middle = (low + high) // 2
                if place(field, mask, top, middle) < target:
                    low = middle + 1
                else:
                    high = middle
            left = low
        canvas[top : top + mask.shape[0], left : left + mask.shape[1]] |= mask
        previous = letter
    cols = np.nonzero(canvas.any(0))[0]
    offset = round(Layer.CENTER * SUPERSAMPLE - (cols[0] + cols[-1] + 1) / 2)
    if cols[0] + offset < 0 or cols[-1] + offset >= width:
        raise BannerError(f"{word} does not fit the banner")
    return np.roll(canvas, offset, axis=1)[:, :width]


def shift(mask: np.ndarray, rows: float, cols: float) -> np.ndarray:
    down, right = round(rows * SUPERSAMPLE), round(cols * SUPERSAMPLE)
    out = np.zeros_like(mask)
    out[down:, right:] = mask[: mask.shape[0] - down, : mask.shape[1] - right]
    return out


def coverage(mask: np.ndarray) -> np.ndarray:
    rows, cols = mask.shape[0] // SUPERSAMPLE, mask.shape[1] // SUPERSAMPLE
    blocks = mask.reshape(rows, SUPERSAMPLE, cols, SUPERSAMPLE)
    return blocks.mean((1, 3), dtype=np.float32)


def over(below: np.ndarray, color: np.ndarray, alpha: np.ndarray) -> np.ndarray:
    """Premultiplied rgba with a layer of one colour laid on top."""
    alpha = alpha[..., None]
    layer = np.concatenate([color * alpha, alpha * OPAQUE], -1)
    return layer + below * (1 - alpha)


def compose(letters: np.ndarray, fill: np.ndarray) -> np.ndarray:
    """Straight rgba banner from a supersampled letter mask and its fill plate."""
    edge = np.where(
        letters,
        -ndimage.distance_transform_edt(letters),
        ndimage.distance_transform_edt(~letters),
    )
    edge /= SUPERSAMPLE
    inner = edge <= Layer.RING_OUT
    dropped = shift(inner, Layer.DROP, 0)
    outline = ndimage.distance_transform_edt(~dropped) <= Layer.OUTLINE * SUPERSAMPLE
    solid = outline | inner
    black = np.zeros(3, np.float32)
    white = np.full(3, OPAQUE, np.float32)
    image = np.zeros(fill.shape[:2] + (4,), np.float32)
    shadow = coverage(shift(solid, *Layer.SHADOW)) * Layer.SHADOW_ALPHA / OPAQUE
    image = over(image, black, shadow)
    image = over(image, black, coverage(solid))
    image = over(image, white, coverage(inner))
    image = over(image, fill, coverage(edge <= Layer.RING_IN))
    alpha = image[..., 3:]
    rgb = np.divide(
        image[..., :3] * OPAQUE,
        alpha,
        out=np.zeros_like(image[..., :3]),
        where=alpha > 0,
    )
    return np.concatenate([rgb, alpha], -1)


def quantize(rgba: np.ndarray, colors: np.ndarray) -> np.ndarray:
    """Nearest palette entry, compared premultiplied so clear pixels match."""

    def premultiply(values: np.ndarray) -> np.ndarray:
        return np.concatenate(
            [values[..., :3] * values[..., 3:] / OPAQUE, values[..., 3:]], -1
        )

    pixels = premultiply(rgba.reshape(-1, 4))
    entries = premultiply(colors)
    cost = (entries**2).sum(-1)[None, :] - 2 * pixels @ entries.T
    return cost.argmin(-1).astype(np.uint8).reshape(rgba.shape[:2])


def encode(indices: np.ndarray) -> bytes:
    rows, cols = TILE
    height, width = indices.shape
    tiles = indices.reshape(height // rows, rows, width // cols, cols)
    return tiles.transpose(0, 2, 1, 3).tobytes()


def render(banner: Banner, vanilla: Archive) -> tuple:
    """Banner indices on the borrowed palette, plus that palette."""
    source = texture(vanilla, banner.source)
    size = texture(vanilla, Model.GAME).indices.shape
    rgba = source.rgba()
    if rgba.shape[0] < size[0] or rgba.shape[1] != size[1]:
        raise BannerError(f"banner {banner.source} is smaller than Game!")
    letters = layout(banner.word, size)
    need = coverage(letters) > 0
    fill = plate(rgba[: size[0]], need)
    image = compose(letters, fill)
    return quantize(image, source.colors), source


def write_art(path: Path, banners: list) -> None:
    """Archive layout mirrors modBanner_Art in src/mod/match/banner.c."""
    descs = ROW_SIZE * len(banners)
    data = stagepack.align(descs + IMAGE_DESC_SIZE * len(banners), IMAGE_ALIGN)
    body = bytearray(data)
    relocs = []
    for index, (indices, lut) in enumerate(banners):
        row = ROW_SIZE * index
        desc = descs + IMAGE_DESC_SIZE * index
        struct.pack_into(">II", body, row, desc, len(body))
        body += lut
        body += bytes(stagepack.align(len(body), IMAGE_ALIGN) - len(body))
        height, width = indices.shape
        struct.pack_into(">IHHI", body, desc, len(body), width, height, GX_C8)
        relocs += [row, row + 4, desc]
        body += encode(indices)
        body += bytes(stagepack.align(len(body), IMAGE_ALIGN) - len(body))
    stagepack.write_archive(path, body, relocs, ART_SYMBOL)


def check() -> None:
    if ndimage is None:
        raise BannerError("scipy is missing, run .venv/bin/pip install scipy")
    if not FONT_FILE.exists():
        raise BannerError(f"{FONT_FILE.relative_to(stagepack.ROOT)} is missing")
    if not SOURCE_FILE.exists():
        raise BannerError(f"{SOURCE_FILE.relative_to(stagepack.ROOT)} is missing")


def build() -> None:
    target = stagepack.FILES_DIR / ART_FILE
    target.unlink(missing_ok=True)
    check()
    vanilla = Archive(SOURCE_FILE)
    banners = []
    for banner in BANNERS:
        indices, source = render(banner, vanilla)
        banners.append((indices, source.lut))
    write_art(target, banners)
    print(f"built {len(banners)} banners into {target.relative_to(stagepack.ROOT)}")


def installed() -> list:
    target = stagepack.FILES_DIR / ART_FILE
    return [target] if target.exists() else []


def preview(folder: Path) -> None:
    check()
    vanilla = Archive(SOURCE_FILE)
    folder.mkdir(parents=True, exist_ok=True)
    for banner in BANNERS:
        indices, source = render(banner, vanilla)
        path = folder / f"{banner.word.strip('!').lower()}.png"
        Image.fromarray(source.colors[indices].astype(np.uint8), "RGBA").save(path)
        print(f"wrote {path}")


def main() -> None:
    parser = argparse.ArgumentParser(description="end of match banners")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("build", help="write the banners into game/files")
    viewer = commands.add_parser("preview", help="write each banner as a png")
    viewer.add_argument("folder", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "build":
            build()
        else:
            preview(args.folder)
    except BannerError as error:
        sys.exit(f"banner: {error}")


if __name__ == "__main__":
    main()
