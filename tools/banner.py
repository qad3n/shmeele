#!/usr/bin/env python3

"""Build the mod's end of match banners in the look of the vanilla Game! banner.

Game! in IfAll is one CI8 texture: heavy letters with a streaked gradient fill,
a white ring, a dropped black outline and a soft shadow. Every banner here cuts
its letters out of the vanilla banners, is layered with the measurements of
Game!, borrows the fill and the palette of a vanilla banner and is written to
game/files for src/mod/match/banner.c. Nothing from the disc is stored in the
repo.
"""

import argparse
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

import stagepack

SOURCE_FILE = stagepack.FILES_DIR / "IfAll.usd"
MODELS_SYMBOL = "ScInfCnt_scene_models"

# names shared with src/mod/match/banner.c
ART_FILE = "IfMod.dat"
ART_SYMBOL = "modBannerArt"


class Model:
    """Rows of ScInfCnt_scene_models."""

    TIME = 0
    SUCCESS = 2
    GAME = 5


@dataclass(frozen=True)
class Banner:
    word: str
    source: int  # vanilla banner whose fill and palette it borrows


# order mirrors modBanner_Kind in src/mod/match/banner.h
BANNERS = [Banner("Nice!", Model.TIME)]


@dataclass(frozen=True)
class Glyph:
    """A letter cut from a vanilla banner, or drawn when none has it.

    Boxes are the outer edge of the white ring in texture pixels.
    """

    bottom: int  # row under the letter on the new banner
    sharp: bool  # the outline keeps square corners
    model: int = Model.GAME
    box: tuple = ()  # top, bottom, left, right in that banner
    scale: tuple = (1.0, 1.0)  # rows then columns, brings its e to the size of Game!
    shape: tuple = ()  # column and row corners of a drawn letter
    slit: bool = False  # its own ring shows a slit a redrawn one would close


FLAT = 121  # Game! sets flat letters one row under round ones
ROUND = 120
CAP = FLAT - 8

GLYPHS = {
    "N": Glyph(
        FLAT,
        True,
        shape=(
            (0, 0),
            (36, 0),
            (53, 54),
            (53, 0),
            (84, 0),
            (84, CAP),
            (48, CAP),
            (31, 59),
            (31, CAP),
            (0, CAP),
        ),
    ),
    "i": Glyph(FLAT, True, Model.TIME, (18, 121, 181, 209), (77 / 74, 73 / 65)),
    "c": Glyph(ROUND, False, Model.SUCCESS, (52, 151, 157, 215), (77 / 99, 73 / 62)),
    "e": Glyph(ROUND, False, Model.GAME, (43, 120, 341, 414), slit=True),
    "!": Glyph(FLAT, True, Model.GAME, (7, 121, 424, 462)),
}


class Gap:
    """Closest distance between two rings in texture pixels, between Time! and Game!."""

    LETTER = 10.0
    BANG = 16.0


class Layer:
    """Distances in texture pixels from the outer edge of the white ring."""

    RING = 4.5  # inward
    OUTLINE = 10.0
    DROP = 3.0
    SHADOW = (10.0, 10.0)  # rows then columns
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
STREAK_REACH = 60  # farthest pixel a streak is followed
STREAK_BLEND = 0.7  # pixels mixed across a streak
STREAK_FALLOFF = 3  # power of the distance a followed pixel loses weight by
RAMP_SMOOTH = 5  # rows averaged into one gradient step
EDGE_MARGIN = 2  # fill pixels this close to the ring carry its anti aliasing
TINT_WEIGHT = 4  # how fast a tinted highlight stops counting as ring white
DARK_FLOOR = 24.0  # keeps streaks from lighting up the black rows
GLYPH_PAD = 2  # clear pixels around a cut letter
OPAQUE = 255
ROW_SIZE = 8
IMAGE_DESC_SIZE = stagepack.IMAGE_DESC_SIZE
IMAGE_ALIGN = stagepack.IMAGE_ALIGN


class BannerError(stagepack.PackError):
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
    rows, cols = TILE
    down, across = -(-height // rows), -(-width // cols)
    tiles = np.frombuffer(archive.body, np.uint8, down * across * rows * cols, pixels)
    tiles = tiles.reshape(down, across, rows, cols).transpose(0, 2, 1, 3)
    indices = tiles.reshape(down * rows, across * cols)[:height, :width]
    table = archive.pointer(tlut)
    lut = archive.body[table : table + archive.half(tlut + Offset.TLUT_COUNT) * 2]
    values = struct.unpack(f">{len(lut) // 2}H", lut)
    colors = np.zeros((LUT_SIZE, 4), np.float32)
    colors[: len(values)] = [rgb5a3(value) for value in values]
    return Texture(indices, lut.ljust(LUT_SIZE * 2, b"\0"), colors)


def fill_body(rgba: np.ndarray) -> np.ndarray:
    """Pixels of a vanilla banner inside its rings, without the counters."""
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
    return body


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


def slide(values: np.ndarray, cols: int) -> np.ndarray:
    """Columns moved to the right, the ones that open up are empty."""
    out = np.zeros_like(values)
    width = values.shape[1]
    out[:, max(cols, 0) : width + min(cols, 0)] = values[
        :, max(-cols, 0) : width - max(cols, 0)
    ]
    return out


def follow(
    detail: np.ndarray, known: np.ndarray, step: tuple, spots: tuple
) -> np.ndarray:
    """Detail carried along the streaks to some pixels, near ones outweigh far ones."""
    blend = (STREAK_BLEND, STREAK_BLEND, 0)
    layers = np.dstack([detail * known[..., None], known]).astype(np.float32)
    layers = np.moveaxis(ndimage.gaussian_filter(layers, blend), -1, 0)
    sums = np.zeros((len(layers), len(spots[0])))
    for distance in range(1, STREAK_REACH):
        share = distance**-STREAK_FALLOFF
        for sign in (1, -1):
            at = [spots[axis] - sign * distance * step[axis] for axis in (0, 1)]
            sums += share * np.stack(
                [ndimage.map_coordinates(layer, at, order=1) for layer in layers]
            )
    total, weight = sums[:-1].T, sums[-1][:, None]
    return np.divide(total, weight, out=np.zeros_like(total), where=weight > 0)


def best_slide(light: np.ndarray, mask: np.ndarray) -> int:
    """Columns to move the fill by so its bright rows cover most of the mask."""
    scores = sum(
        np.correlate(wanted.astype(light.dtype), row, "full")
        for wanted, row in zip(mask, light)
    )
    return int(scores.argmax()) - (light.shape[1] - 1)


def plate(rgba: np.ndarray, need: np.ndarray) -> np.ndarray:
    """The vanilla fill under every new letter.

    Each letter takes the stretch of vanilla fill that covers most of its bright
    rows, on the same rows. What is left takes the gradient of its row and the
    streaks that run into it.
    """
    known = ndimage.binary_erosion(fill_body(rgba), iterations=EDGE_MARGIN)
    color = rgba[..., :3]
    gradient = ramp(color, known)[:, None, :]
    detail = color - gradient
    step = streak(detail, known)
    detail /= gradient + DARK_FLOOR
    light = known * gradient.mean(-1)
    out = np.zeros_like(color)
    parts, count = ndimage.label(need)
    for part in range(1, count + 1):
        mask = parts == part
        best = best_slide(light, mask)
        source = slide(known, best)
        picked = slide(detail, best)
        spots = np.nonzero(mask & ~source)
        picked[spots] = follow(picked, source, step, spots)
        filled = gradient + picked * (gradient + DARK_FLOOR)
        out[mask] = filled[mask]
    return np.clip(out, 0, OPAQUE)


def inside(letter: np.ndarray, reach: float) -> np.ndarray:
    """The part of a supersampled letter deeper than reach texture pixels."""
    depth = ndimage.distance_transform_edt(np.pad(letter, 1))[1:-1, 1:-1]
    return depth > reach * SUPERSAMPLE


def cut(look: Glyph, vanilla: Archive) -> tuple:
    """Supersampled masks of a vanilla letter out to its ring, and of its white."""
    top, bottom, left, right = look.box
    rgba = texture(vanilla, look.model).rgba()
    solid = rgba[..., :3] * (rgba[..., 3:] == OPAQUE)
    low, high = solid.min(-1), solid.max(-1)
    ring = np.clip(low - TINT_WEIGHT * (high - low), 0, OPAQUE)
    masks = []
    for values in (np.where(fill_body(rgba), OPAQUE, low), ring):
        values = np.pad(values[top:bottom, left:right], GLYPH_PAD)
        rows = round(values.shape[0] * look.scale[0] * SUPERSAMPLE)
        cols = round(values.shape[1] * look.scale[1] * SUPERSAMPLE)
        image = Image.fromarray(values.astype(np.uint8))
        image = image.resize((cols, rows), Image.BICUBIC)
        masks.append(np.array(image) > OPAQUE // 2)
    return tuple(masks)


def draw(look: Glyph) -> np.ndarray:
    """Supersampled mask of a letter no vanilla banner has."""
    corners = [(col * SUPERSAMPLE, row * SUPERSAMPLE) for col, row in look.shape]
    size = tuple(max(axis) for axis in zip(*corners))
    image = Image.new("L", size)
    ImageDraw.Draw(image).polygon(corners, fill=OPAQUE)
    return np.array(image) > 0


def glyph(letter: str, vanilla: Archive) -> tuple:
    """Supersampled masks of a letter out to its ring, and of its fill."""
    look = GLYPHS[letter]
    if look.shape:
        outer = draw(look)
    else:
        outer, white = cut(look, vanilla)
    # a redrawn ring keeps its width on a scaled letter
    fill = outer & ~white if look.slit else inside(outer, Layer.RING)
    rows, cols = np.nonzero(outer.any(1))[0], np.nonzero(outer.any(0))[0]
    box = slice(rows[0], rows[-1] + 1), slice(cols[0], cols[-1] + 1)
    return outer[box], fill[box]


def place(field: np.ndarray, mask: np.ndarray, top: int, left: int) -> float:
    rows, cols = np.nonzero(mask)
    return field[rows + top, cols + left].min()


def layout(word: str, size: tuple, vanilla: Archive) -> tuple:
    """Supersampled masks of the round letters, the sharp ones and their fill."""
    height, width = size[0] * SUPERSAMPLE, size[1] * SUPERSAMPLE
    wide = width * 2
    canvas, rounded, sharp, fill = np.zeros((4, height, wide), bool)
    for letter in word:
        mask, body = glyph(letter, vanilla)
        look = GLYPHS[letter]
        top = look.bottom * SUPERSAMPLE - mask.shape[0]
        left = 0
        if canvas.any():
            field = ndimage.distance_transform_edt(~canvas)
            target = (Gap.BANG if letter == "!" else Gap.LETTER) * SUPERSAMPLE
            low, high = 0, wide - mask.shape[1]
            while low < high:
                middle = (low + high) // 2
                if place(field, mask, top, middle) < target:
                    low = middle + 1
                else:
                    high = middle
            left = low
        box = slice(top, top + mask.shape[0]), slice(left, left + mask.shape[1])
        canvas[box] |= mask
        (sharp if look.sharp else rounded)[box] |= mask
        fill[box] |= body
    cols = np.nonzero(canvas.any(0))[0]
    offset = round(Layer.CENTER * SUPERSAMPLE - (cols[0] + cols[-1] + 1) / 2)
    if cols[0] + offset < 0 or cols[-1] + offset >= width:
        raise BannerError(f"{word} does not fit the banner")
    return tuple(
        np.roll(mask, offset, axis=1)[:, :width] for mask in (rounded, sharp, fill)
    )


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


def grow(rounded: np.ndarray, sharp: np.ndarray) -> np.ndarray:
    """Outline around the letters, square at the corners of the sharp ones."""
    reach = round(Layer.OUTLINE * SUPERSAMPLE)
    around = ndimage.distance_transform_edt(~rounded) <= reach
    return around | ndimage.maximum_filter(sharp, reach * 2 + 1)


def compose(
    rounded: np.ndarray, sharp: np.ndarray, fill: np.ndarray, plate: np.ndarray
) -> np.ndarray:
    """Straight rgba banner from its supersampled letter masks and fill plate."""
    letters = rounded | sharp
    solid = letters | shift(grow(rounded, sharp), Layer.DROP, 0)
    black = np.zeros(3, np.float32)
    white = np.full(3, OPAQUE, np.float32)
    image = np.zeros(plate.shape[:2] + (4,), np.float32)
    shadow = coverage(shift(solid, *Layer.SHADOW)) * Layer.SHADOW_ALPHA / OPAQUE
    image = over(image, black, shadow)
    image = over(image, black, coverage(solid))
    image = over(image, white, coverage(letters))
    image = over(image, plate, coverage(fill))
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
    rounded, sharp, fill = layout(banner.word, size, vanilla)
    painted = plate(rgba[: size[0]], coverage(fill) > 0)
    image = compose(rounded, sharp, fill, painted)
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
