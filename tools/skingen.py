#!/usr/bin/env python3

"""Design recolor skins from recipe files and turn them into costume packs.

A recipe in skins/<name>.toml names a character, the vanilla costume to start
from, a list of color swaps and the portrait colors of each part. Build copies
that vanilla costume, moves the colors of its textures, palettes and materials,
swaps the vanilla stock icon the same way, repaints the vanilla portrait part by
part (tools/portrait.py) and writes costumes/<Character> - <Name>/ as a pack that
tools/costumepack.py installs like any other. Only colors change, so the pack
passes the recolor check byte for byte.

    character = "Fox"
    base = "Nr"
    name = "Pink"

    [[swap]]
    from = "#4a5a8c"
    to = "#e070b0"
    range = 30

    [parts]
    shirt = "#e070b0"
    pants = "#5a1838"

A Popo recipe may dress Nana too: a [partner] table names her base costume and
holds [[partner.swap]] entries, and both archives go in one Ice Climbers pack.
"""

import argparse
import colorsys
import shutil
import struct
import sys
import tomllib
from dataclasses import dataclass
from functools import cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

import cosmos
import costumepack
import metal
import portrait
from costumepack import (
    CHARACTERS,
    COSTUMES_DIR,
    CSP_NAME,
    FILES_DIR,
    ROOT,
    STOCK_NAME,
    TINT_NAME,
    TextureFormat,
    Archive,
    Offset,
    PackError,
    MATERIAL_COLORS,
    decode_texture,
    encode_direct,
    encode_palette,
    palette_colors,
    texel_values,
    expand,
    squeeze,
)

SKINS_DIR = ROOT / "skins"
PARTS_DIR = SKINS_DIR / "parts"
EYES_FILE = PARTS_DIR / "eyes.toml"
PREVIEW_DIR = SKINS_DIR / "preview"
# a generated pack keeps its recipe name here so build only touches its own
MARKER = ".skin"
CSP_ARCHIVE = "MnSlChr.usd"
STOCK_ARCHIVE = "IfAll.usd"
CSP_SIZE = (136, 188)
STOCK_SIZE = (24, 24)
# finishes painted over a whole costume in place of swaps, by recipe table
FINISHES = {"cosmos": cosmos, "metal": metal}
# portrait and stock frames run base + costume * this, see gm_80168B34
ART = (
    (CSP_NAME, CSP_ARCHIVE, CSP_SIZE, TextureFormat.C8, "portrait"),
    (STOCK_NAME, STOCK_ARCHIVE, STOCK_SIZE, TextureFormat.C4, "stock"),
)
ART_COLORS = {
    "portrait": costumepack.CSP_ART.colors,
    "stock": costumepack.STOCK_ART.colors,
}
FRAMES_PER_COSTUME = 30
# pack folder name of a recipe with a [partner], only popo and nana share a slot
PAIR_NAME = "Ice Climbers"
CKIND_ZELDA = 0x12
CKIND_SEAK = 0x13
FT_KIND_SEAK = 0x07
FRAME_ZELDA = 0x12
FRAME_SEAK = 0x19

# textures that hold colors, the rest are paletted or gray masks
COLOR_FORMATS = (
    TextureFormat.CMPR,
    TextureFormat.RGB565,
    TextureFormat.RGB5A3,
    TextureFormat.RGBA8,
)
HSD_A_T_TIMG = 1
HSD_A_T_TCLT = 10
HSD_A_OP_CON = 1
HSD_A_OP_SPL = 4
HSD_A_OP_SLP = 5
HSD_A_FRAC_FLOAT = 0
FRAC_CODES = {1 << 5: "<h", 2 << 5: "<H", 3 << 5: "<b", 4 << 5: "<B"}


class Anim:
    TEXANIM_NEXT = 0x00
    TEXANIM_AOBJ = 0x08
    TEXANIM_IMAGES = 0x0C
    TEXANIM_TLUTS = 0x10
    TEXANIM_COUNTS = 0x14
    AOBJ_FOBJ = 0x08
    FOBJ_NEXT = 0x00
    FOBJ_LENGTH = 0x04
    FOBJ_START = 0x08
    FOBJ_TYPE = 0x0C
    FOBJ_DATA = 0x10
    MATANIM_JOINT_CHILD = 0x00
    MATANIM_JOINT_NEXT = 0x04
    MATANIM_JOINT_MATANIM = 0x08
    MATANIM_NEXT = 0x00
    MATANIM_TEXANIM = 0x08


# a swap only moves colors this saturated, grays need a gray source color
GRAY = 0.15
FEATHER = 0.5
# a gray swap also takes pixels this much more saturated than its source
GRAY_SPREAD = 0.06
LIGHT_FEATHER = 0.04
# a pixel joins a swap fully at this share of its source's saturation
SHARE_KEEP = 0.45
SHARE_DROP = 0.25
# a stock icon pixel is swapped where the swap reaches this strength, one it
# misses inside the part is taken along
SOLID = 0.5
DARK = 0.25
RAGGED_SHARE = 0.05
DEFAULT_HUE_RANGE = 25.0
DEFAULT_VALUE_RANGE = 0.25
PALETTE_SAMPLE = 200000
REPORT_COLORS = 12
CATCH_REPORT = 0.2
# a fitted part this close to the vanilla one is printed as a comment
SAME_COLOR = 0.04


class Zoom:
    PORTRAIT = 3
    STOCK = 8
    PARTS = 5
    LEGEND = 90
    MARGIN = 22
    TICK_PIXELS = 60


@dataclass
class Swap:
    source: np.ndarray
    target: np.ndarray
    reach: float
    # brightness window for parts that share a hue with another part
    light: tuple = (0.0, 1.0)
    # model textures by preview sheet number, None for all
    textures: frozenset = None
    # degrees around the source hue a gray swap keeps to, None for any hue
    tint: float = None
    # false keeps a model only swap off the stock icon
    art: bool = True
    # repaint every pixel in reach with the target color, keeping only brightness
    paint: bool = False
    # boxes (left, top, right, bottom) on the stock icon a swap keeps to, None
    # for the whole picture, empty for none of it
    stock: tuple = None


@dataclass
class Recipe:
    path: Path
    character: costumepack.Character
    base: int
    name: str
    swaps: list
    # an imported pack folder whose portrait and stock this recipe draws,
    # leaving its model alone
    pack: str = None
    # the imported pack's own stock icon stays, only its portrait is redrawn
    own_stock: bool = False
    # the table and module of the FINISHES row that paints this costume
    finish: object = None
    painter: object = None
    # dark to light portrait colors by part name, a part not named stays vanilla
    parts: dict = None
    # the other climber's own base and swaps, both archives go in one pack
    partner: object = None

    @property
    def folder(self) -> str:
        owner = PAIR_NAME if self.partner else self.character.name
        return self.pack or f"{owner} - {self.name}"


def hex_color(text: str) -> np.ndarray:
    text = text.lstrip("#")
    if len(text) != 6:
        raise PackError(f"{text}: colors are written #rrggbb")
    return np.array([int(text[i : i + 2], 16) for i in (0, 2, 4)]) / 255


def find_character(text: str) -> costumepack.Character:
    for character in CHARACTERS:
        if text.lower() in (character.code.lower(), character.name.lower()):
            return character
    raise PackError(f"unknown character {text}")


def load_wearer(path: Path, data: dict) -> tuple:
    """The character and base costume a table names."""
    character = find_character(str(data.get("character", "")))
    base = str(data.get("base", character.colors[0]))
    if base not in character.colors:
        raise PackError(f"{path.name}: {character.name} has no {base} costume")
    return character, character.colors.index(base)


def load_swaps(path: Path, tables: list) -> list:
    swaps = []
    for swap in tables:
        source = hex_color(swap["from"])
        gray = rgb_to_hsv(source[None])[0, 1] < GRAY
        default = DEFAULT_VALUE_RANGE if gray else DEFAULT_HUE_RANGE
        low, high = swap.get("value", (0.0, 1.0))
        paint = bool(swap.get("paint", False))
        # a painted swap with no range takes every pixel it is allowed to see
        whole = paint and "range" not in swap
        reach = None if whole else float(swap.get("range", default))
        textures = frozenset(swap["textures"]) if "textures" in swap else None
        tint = float(swap["hue_range"]) if "hue_range" in swap else None
        target = hex_color(swap["to"])
        art = bool(swap.get("art", True))
        swaps.append(
            Swap(
                source,
                target,
                reach,
                (low, high),
                textures,
                tint,
                art,
                paint,
                boxes(path, swap),
            )
        )
    return swaps


def load_partner(path: Path, character: costumepack.Character, data: dict) -> Recipe:
    """The second fighter behind the same select icon."""
    other, base = load_wearer(path, data)
    if other.ckind != character.ckind or other.kind == character.kind:
        raise PackError(f"{path.name}: {other.name} is no partner of {character.name}")
    name = str(data.get("name", path.stem))
    return Recipe(path, other, base, name, load_swaps(path, data.get("swap", [])))


def load_recipe(path: Path) -> Recipe:
    try:
        data = tomllib.loads(path.read_text(encoding="utf-8"))
    except (OSError, tomllib.TOMLDecodeError) as error:
        raise PackError(f"{path.name}: {error}") from error
    character, base = load_wearer(path, data)
    swaps = load_swaps(path, data.get("swap", []))
    partner = None
    if "partner" in data:
        partner = load_partner(path, character, data["partner"])
    tables = [name for name in FINISHES if name in data]
    painter = FINISHES[tables[0]] if tables else None
    finish = painter.load(data[tables[0]], hex_color) if painter else None
    parts = load_parts(path, character, data.get("parts", {}))
    if bool(swaps or parts) + len(tables) != 1:
        raise PackError(
            f"{path.name}: needs [[swap]] and [parts] entries or one table of"
            f" {', '.join(FINISHES)}"
        )
    if finish and "pack" in data:
        raise PackError(f"{path.name}: [{tables[0]}] paints a model, it takes no pack")
    own_stock = bool(data.get("own_stock", False))
    if own_stock and "pack" not in data:
        raise PackError(f"{path.name}: own_stock needs a pack")
    return Recipe(
        path,
        character,
        base,
        str(data.get("name", path.stem)),
        swaps,
        data.get("pack"),
        own_stock,
        finish,
        painter,
        parts,
        partner,
    )


def parts_file(character: costumepack.Character) -> Path:
    """The strokes of a portrait, which Popo and Nana share."""
    codes = [other.code for other in CHARACTERS if other.ckind == character.ckind]
    paths = [PARTS_DIR / f"{code}.toml" for code in codes]
    return next((path for path in paths if path.exists()), paths[0])


def load_parts(path: Path, character: costumepack.Character, table: dict) -> dict:
    if not table:
        return {}
    strokes = parts_file(character)
    if not strokes.exists():
        raise PackError(f"{path.name}: {strokes.relative_to(ROOT)} is missing")
    known = [name for name in portrait.load_strokes(strokes) if name != portrait.KEEP]
    found = {}
    for name, value in table.items():
        if name not in known:
            raise PackError(
                f"{path.name}: {character.name} has no part {name}, only"
                f" {', '.join(known)}"
            )
        texts = [value] if isinstance(value, str) else value
        if not texts:
            raise PackError(f"{path.name}: {name} has no color")
        found[name] = np.array([hex_color(text) for text in texts])
    return found


def boxes(path: Path, swap: dict) -> tuple:
    if "stock" not in swap:
        return None
    width, height = STOCK_SIZE
    found = []
    for box in swap["stock"]:
        if len(box) != 4:
            raise PackError(f"{path.name}: a stock box is [left, top, right, bottom]")
        left, top, right, bottom = (int(edge) for edge in box)
        if not (0 <= left < right <= width and 0 <= top < bottom <= height):
            raise PackError(f"{path.name}: stock box {box} is off the {width}x{height}")
        found.append((left, top, right, bottom))
    return tuple(found)


def rgb_to_hsv(rgb: np.ndarray) -> np.ndarray:
    high, low = rgb.max(-1), rgb.min(-1)
    spread = high - low
    safe = np.where(spread > 0, spread, 1)
    red, green, blue = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    hue = np.select(
        [high == red, high == green],
        [((green - blue) / safe) % 6, (blue - red) / safe + 2],
        (red - green) / safe + 4,
    )
    hue = np.where(spread > 0, hue / 6, 0)
    saturation = np.where(high > 0, spread / np.where(high > 0, high, 1), 0)
    return np.stack([hue, saturation, high], -1)


def hsv_to_rgb(hsv: np.ndarray) -> np.ndarray:
    hue, saturation, value = hsv[..., 0] % 1 * 6, hsv[..., 1], hsv[..., 2]
    sector = np.floor(hue).astype(int) % 6
    part = hue - np.floor(hue)
    p, q, t = (
        value * (1 - saturation),
        value * (1 - saturation * part),
        value * (1 - saturation * (1 - part)),
    )
    table = [
        (value, t, p),
        (q, value, p),
        (p, value, t),
        (p, q, value),
        (t, p, value),
        (value, p, q),
    ]
    rgb = np.zeros(hsv.shape)
    for index, channels in enumerate(table):
        chosen = sector == index
        for channel, plane in enumerate(channels):
            rgb[..., channel] = np.where(chosen, plane, rgb[..., channel])
    return rgb


def falloff(distance: np.ndarray, reach: float) -> np.ndarray:
    return np.clip(1 - (distance - reach) / max(reach * FEATHER, 1e-6), 0, 1)


def weight(hsv: np.ndarray, swap: Swap) -> np.ndarray:
    low, high = swap.light
    outside = np.maximum(low - hsv[..., 2], hsv[..., 2] - high)
    return falloff(np.maximum(outside, 0), LIGHT_FEATHER) * match(hsv, swap)


def match(hsv: np.ndarray, swap: Swap) -> np.ndarray:
    if swap.reach is None:
        return np.ones(hsv.shape[:-1])
    source = rgb_to_hsv(swap.source[None])[0]
    colorful = np.clip((hsv[..., 1] - GRAY / 3) / (GRAY * 2 / 3), 0, 1)
    distance = np.abs((hsv[..., 0] - source[0] + 0.5) % 1 - 0.5) * 360
    if source[1] < GRAY:
        tint = falloff(np.maximum(hsv[..., 1] - source[1], 0), GRAY_SPREAD)
        if swap.tint is not None:
            tint = tint * falloff(distance, swap.tint)
        return tint * falloff(np.abs(hsv[..., 2] - source[2]), swap.reach)
    # pale pixels near the hue belong to another part such as cream fur
    share = hsv[..., 1] / source[1]
    vivid = np.clip((share - SHARE_DROP) / (SHARE_KEEP - SHARE_DROP), 0, 1)
    return colorful * vivid * falloff(distance, swap.reach)


def recolor(rgb: np.ndarray, swaps: list) -> np.ndarray:
    """Each pixel follows the swap that matches it best, shading kept. A weak
    match blends toward the swapped color so no half turned hue shows up."""
    if not swaps:
        return rgb.astype(np.float64)
    hsv = rgb_to_hsv(rgb)
    return blend(rgb, np.stack([weight(hsv, swap) for swap in swaps], -1), swaps)


def blend(rgb: np.ndarray, weights: np.ndarray, swaps: list) -> np.ndarray:
    hsv = rgb_to_hsv(rgb)
    best = weights.argmax(-1)
    strength = weights.max(-1)
    result = rgb.astype(np.float64).copy()
    for index, swap in enumerate(swaps):
        chosen = (best == index) & (strength > 0)
        if not chosen.any():
            continue
        amount = strength[chosen][:, None]
        swapped = hsv_to_rgb(shift(hsv[chosen], swap))
        result[chosen] = rgb[chosen] + (swapped - rgb[chosen]) * amount
    return result


def shift(color: np.ndarray, swap: Swap) -> np.ndarray:
    """The full swap: source hue onto target hue, saturation and brightness
    scaled by the target over the source."""
    source = rgb_to_hsv(swap.source[None])[0]
    target = rgb_to_hsv(swap.target[None])[0]
    if swap.paint or source[1] < GRAY:
        hue = np.full(len(color), target[0])
        saturation = np.full(len(color), target[1])
    else:
        hue = color[:, 0] + (target[0] - source[0] + 0.5) % 1 - 0.5
        saturation = color[:, 1] * target[1] / max(source[1], 1e-6)
    value = color[:, 2] * target[2] / max(source[2], 1e-6)
    return np.stack([hue, np.clip(saturation, 0, 1), np.clip(value, 0, 1)], -1)


def keys(archive: Archive, fobj: int) -> list:
    """Stepped values of one animation track as (start frame, value) pairs."""
    data = archive.pointer(fobj + Anim.FOBJ_DATA)
    end = data + archive.word(fobj + Anim.FOBJ_LENGTH)
    frac_value, frac_slope = (
        archive.body[fobj + Anim.FOBJ_TYPE + 1],
        archive.body[fobj + Anim.FOBJ_TYPE + 2],
    )
    frame = struct.unpack_from(">f", archive.body, fobj + Anim.FOBJ_START)[0]
    cursor, found = data, []

    def number(frac: int) -> float:
        nonlocal cursor
        if frac & 0xE0 == HSD_A_FRAC_FLOAT:
            value = struct.unpack_from("<f", archive.body, cursor)[0]
            cursor += 4
            return value
        code = FRAC_CODES[frac & 0xE0]
        value = struct.unpack_from(code, archive.body, cursor)[0]
        cursor += struct.calcsize(code)
        return value / (1 << (frac & 0x1F))

    def varint(first: int, shift: int) -> int:
        nonlocal cursor
        total, byte = first, archive.body[cursor - 1]
        while byte & 0x80:
            byte = archive.body[cursor]
            cursor += 1
            total += (byte & 0x7F) << shift
            shift += 7
        return total

    while cursor < end:
        op = archive.body[cursor] & 0xF
        cursor += 1
        count = varint((archive.body[cursor - 1] >> 4 & 7) + 1, 3)
        for _ in range(count):
            if op == HSD_A_OP_SLP:
                number(frac_slope)
                continue
            value = number(frac_value)
            if op == HSD_A_OP_SPL:
                number(frac_slope)
            cursor += 1
            wait = varint(archive.body[cursor - 1] & 0x7F, 7)
            found.append((frame, value))
            frame += wait
    return found


def track(archive: Archive, texanim: int, kind: int) -> list:
    aobj = archive.pointer(texanim + Anim.TEXANIM_AOBJ)
    fobj = archive.pointer(aobj + Anim.AOBJ_FOBJ) if aobj else 0
    while fobj:
        if archive.body[fobj + Anim.FOBJ_TYPE] == kind:
            return keys(archive, fobj)
        fobj = archive.pointer(fobj + Anim.FOBJ_NEXT)
    return []


def at(found: list, frame: float) -> int:
    value = found[0][1]
    for start, key in found:
        if start > frame:
            break
        value = key
    return int(round(value))


def texanims(archive: Archive, size: tuple, texture_format: int) -> int:
    """The first texture animation whose images have this size and format."""
    for offset in sorted(archive.relocs):
        texanim = offset - Anim.TEXANIM_IMAGES
        images = archive.pointer(offset)
        tluts = texanim + Anim.TEXANIM_TLUTS
        if texanim < 0 or not images or tluts not in archive.relocs:
            continue
        first = archive.pointer(images)
        if not first or first + 12 > len(archive.body):
            continue
        width, height, kind = struct.unpack_from(">HHI", archive.body, first + 4)
        if (
            (width, height) == size
            and kind == texture_format
            and archive.pointer(tluts)
        ):
            return texanim
    raise PackError(f"no {size[0]}x{size[1]} texture animation found")


def art_frame(character: costumepack.Character, costume: int, portrait: bool) -> int:
    """Portrait and stock frame, the same math as gm_80168B34. The select
    screen has no Sheik portrait, its door shows Zelda in that color."""
    if character.kind == FT_KIND_SEAK and portrait:
        base = FRAME_ZELDA
    elif character.kind == FT_KIND_SEAK:
        base = FRAME_SEAK
    elif character.ckind == CKIND_ZELDA:
        base = FRAME_ZELDA
    elif character.ckind > CKIND_SEAK:
        base = character.ckind - 1
    else:
        base = character.ckind
    return base + costume * FRAMES_PER_COSTUME


def vanilla_art(
    character: costumepack.Character,
    costume: int,
    file: str,
    size: tuple,
    texture_format: int,
) -> np.ndarray:
    archive = Archive(FILES_DIR / file)
    texanim = texanims(archive, size, texture_format)
    frame = art_frame(character, costume, file == CSP_ARCHIVE)
    image = at(track(archive, texanim, HSD_A_T_TIMG), frame)
    palettes = track(archive, texanim, HSD_A_T_TCLT)
    # with no palette track every image keeps the palette of its own index
    tlut = at(palettes, frame) if palettes else image
    descriptor = archive.pointer(
        archive.pointer(texanim + Anim.TEXANIM_IMAGES) + image * 4
    )
    table = archive.pointer(archive.pointer(texanim + Anim.TEXANIM_TLUTS) + tlut * 4)
    colors = palette_colors(
        archive.body,
        archive.pointer(table),
        archive.word(table + Offset.TLUT_FORMAT),
        archive.half(table + Offset.TLUT_COUNT),
    )
    width, height = size
    data = archive.pointer(descriptor)
    return colors[texel_values(archive.body, data, texture_format, width, height)]


def loose(hsv: np.ndarray, swap: Swap) -> np.ndarray:
    """Pixels a swap may take to close a gap: its hue at any saturation and
    brightness, plus dark outline pixels that carry no hue of their own."""
    if swap.reach is None:
        return np.ones(hsv.shape[:-1], bool)
    source = rgb_to_hsv(swap.source[None])[0]
    if source[1] < GRAY:
        return hsv[..., 1] <= source[1] + GRAY_SPREAD * 3
    distance = np.abs((hsv[..., 0] - source[0] + 0.5) % 1 - 0.5) * 360
    dark = (hsv[..., 2] < DARK) & (hsv[..., 1] < GRAY)
    return (falloff(distance, swap.reach) > 0) | dark


def inside(shape: tuple, found: tuple) -> np.ndarray:
    if found is None:
        return np.ones(shape, bool)
    mask = np.zeros(shape, bool)
    for left, top, right, bottom in found:
        mask[top:bottom, left:right] = True
    return mask


def fill(amount: np.ndarray, allowed: np.ndarray) -> np.ndarray:
    """Take single pixels a swap misses inside its part."""
    gaps, _ = ndimage.label(amount < SOLID)
    small = np.bincount(gaps.ravel()) == 1
    small[0] = False
    return np.where(small[gaps] & allowed, 1.0, amount)


def stock_weights(rgba: np.ndarray, swaps: list) -> np.ndarray:
    hsv = rgb_to_hsv(rgba[..., :3] / 255)
    planes = []
    for swap in swaps:
        mask = inside(hsv.shape[:2], swap.stock) & (rgba[..., 3] > 0)
        planes.append(fill(weight(hsv, swap) * mask, mask & loose(hsv, swap)))
    return np.stack(planes, -1)


def stock_swaps(swaps: list) -> list:
    """The swaps that reach the stock icon with their recipe number."""
    return [
        (number, swap)
        for number, swap in enumerate(swaps, 1)
        if swap.art and swap.stock != ()
    ]


def recolor_stock(rgba: np.ndarray, recipe: Recipe) -> np.ndarray:
    swaps = [swap for _, swap in stock_swaps(recipe.swaps)]
    if not swaps:
        return rgba
    rgb = blend(rgba[..., :3] / 255, stock_weights(rgba, swaps), swaps)
    out = rgba.copy()
    out[..., :3] = np.rint(rgb * 255).clip(0, 255)
    return stored_art(out, "stock")


def stored_art(rgba: np.ndarray, kind: str) -> np.ndarray:
    """The game holds the art as a palette, so the sheet shows what it will."""
    indices, table = costumepack.quantize(
        rgba, ART_COLORS[kind], costumepack.TlutFormat.RGB5A3
    )
    return table[indices]


@cache
def portrait_parts(code: str, base: int) -> tuple:
    """Portraits of a character in one pose, base first, and the part names and
    part numbers their pixels have."""
    character = find_character(code)
    arts = [
        vanilla_art(character, costume, CSP_ARCHIVE, CSP_SIZE, TextureFormat.C8)
        for costume in range(len(character.colors))
    ]
    arts = portrait.aligned(arts, base)
    strokes = portrait.load_strokes(parts_file(character))
    return arts, list(strokes), portrait.segment(arts, strokes)


def load_eyes(recipe: Recipe) -> dict:
    """Where the art has eyes and brows. Nintendo's metal and cosmic fighters
    are one material all over, their eyes are at most a shape in it."""
    eyes = portrait.load_eyes(EYES_FILE, recipe.character.code)
    if not eyes:
        raise PackError(
            f"{recipe.path.name}: {recipe.character.name} has no eyes in"
            f" {EYES_FILE.relative_to(ROOT)}"
        )
    return eyes


def finish_art(rgba: np.ndarray, recipe: Recipe, kind: str) -> np.ndarray:
    eyes = load_eyes(recipe)
    shape = rgba.shape[:2]
    if kind == "stock":
        blank = portrait.closed(rgba, inside(shape, eyes["stock"]))
        if recipe.painter is cosmos:
            return cosmos.paint_art(blank, recipe.finish, kind)
        return metal.paint_stock(blank, recipe.finish)
    balls = portrait.outlined(shape, eyes["eyes"])
    # the soft edge around the drawing goes with it
    hole = ndimage.binary_dilation(balls | portrait.outlined(shape, eyes["brows"]))
    if recipe.painter is cosmos:
        return cosmos.paint_art(portrait.closed(rgba, hole), recipe.finish, kind)
    arts, names, labels = portrait_parts(recipe.character.code, recipe.base)
    unknown = [name for name in recipe.finish.cut if name not in names]
    if unknown:
        raise PackError(f"{recipe.path.name}: no part {unknown[0]}, use {names}")
    face = metal.Face(hole, balls)
    return metal.paint_portrait(arts, names, labels, face, recipe.finish)


def draw_portrait(rgba: np.ndarray, recipe: Recipe) -> np.ndarray:
    """Sheik's door shows the Zelda portrait, which wears none of her colors
    and stays vanilla like the Zelda costume in that slot."""
    if not recipe.parts:
        return rgba
    arts, names, labels = portrait_parts(recipe.character.code, recipe.base)
    ramps = {names.index(name): ramp for name, ramp in recipe.parts.items()}
    return stored_art(portrait.paint(arts, labels, ramps), "portrait")


def ragged(rgba: np.ndarray, swaps: list) -> list:
    """Swaps that leave their own hue behind on the stock icon next to what they
    moved, as (recipe number, share of the moved part)."""
    kept = stock_swaps(swaps)
    if not kept:
        return []
    weights = stock_weights(rgba, [swap for _, swap in kept])
    hsv = rgb_to_hsv(rgba[..., :3] / 255)
    moved = weights.max(-1) >= SOLID
    found = []
    for index, (number, swap) in enumerate(kept):
        solid = weights[..., index] >= SOLID
        hued = loose(hsv, swap) & (hsv[..., 1] >= GRAY) & (hsv[..., 2] >= DARK)
        allowed = inside(solid.shape, swap.stock)
        left, _ = ndimage.label(hued & allowed & ~moved & (rgba[..., 3] > 0))
        touching = np.unique(left[ndimage.binary_dilation(solid)])
        share = np.isin(left, touching[touching > 0]).sum() / max(solid.sum(), 1)
        if share > RAGGED_SHARE:
            found.append((number, share))
    return found


def recolor_rgba(rgba: np.ndarray, swaps: list) -> np.ndarray:
    flat = rgba.reshape(-1, 4)
    rgb = recolor(flat[:, :3] / 255, swaps)
    out = np.concatenate([np.rint(rgb * 255), flat[:, 3:]], -1)
    return out.clip(0, 255).astype(np.uint8).reshape(rgba.shape)


class Textures:
    """Every color the engine draws a costume with, found once per archive."""

    def __init__(self, archive: Archive):
        self.archive = archive
        self.images = {}
        self.palettes = {}
        self.materials = set()
        root = archive.roots[archive.joint()]
        for joint in archive.joints(root, []):
            if archive.word(joint + Offset.JOINT_FLAGS) & (
                costumepack.JOINT_SPLINE | costumepack.JOINT_PTCL
            ):
                continue
            dobj = archive.pointer(joint + Offset.JOINT_DOBJ)
            while dobj:
                self.mobj(archive.pointer(dobj + Offset.DOBJ_MOBJ))
                dobj = archive.pointer(dobj + Offset.DOBJ_NEXT)
        for name, offset in archive.roots.items():
            if name.endswith("_matanim_joint"):
                self.matanim_joint(offset)

    def mobj(self, mobj: int) -> None:
        if not mobj:
            return
        material = self.archive.pointer(mobj + Offset.MOBJ_MATERIAL)
        if material:
            self.materials.add(material)
        tobj = self.archive.pointer(mobj + Offset.MOBJ_TOBJ)
        while tobj:
            self.image(self.archive.pointer(tobj + Offset.TOBJ_IMAGE))
            self.palette(self.archive.pointer(tobj + Offset.TOBJ_TLUT))
            tobj = self.archive.pointer(tobj + Offset.TOBJ_NEXT)

    def image(self, descriptor: int) -> None:
        if not descriptor:
            return
        data = self.archive.pointer(descriptor)
        width, height = struct.unpack_from(
            ">HH", self.archive.body, descriptor + Offset.IMAGE_SIZE
        )
        self.images[data] = (
            width,
            height,
            self.archive.word(descriptor + Offset.IMAGE_FORMAT),
        )

    def palette(self, descriptor: int) -> None:
        if not descriptor:
            return
        lut = self.archive.pointer(descriptor)
        self.palettes[lut] = (
            self.archive.word(descriptor + Offset.TLUT_FORMAT),
            self.archive.half(descriptor + Offset.TLUT_COUNT),
        )

    def matanim_joint(self, offset: int) -> None:
        while offset:
            matanim = self.archive.pointer(offset + Anim.MATANIM_JOINT_MATANIM)
            while matanim:
                texanim = self.archive.pointer(matanim + Anim.MATANIM_TEXANIM)
                while texanim:
                    self.texanim(texanim)
                    texanim = self.archive.pointer(texanim + Anim.TEXANIM_NEXT)
                matanim = self.archive.pointer(matanim + Anim.MATANIM_NEXT)
            self.matanim_joint(self.archive.pointer(offset + Anim.MATANIM_JOINT_CHILD))
            offset = self.archive.pointer(offset + Anim.MATANIM_JOINT_NEXT)

    def texanim(self, texanim: int) -> None:
        images, tluts = struct.unpack_from(
            ">HH", self.archive.body, texanim + Anim.TEXANIM_COUNTS
        )
        table = self.archive.pointer(texanim + Anim.TEXANIM_IMAGES)
        for i in range(images if table else 0):
            self.image(self.archive.pointer(table + i * 4))
        table = self.archive.pointer(texanim + Anim.TEXANIM_TLUTS)
        for i in range(tluts if table else 0):
            self.palette(self.archive.pointer(table + i * 4))

    def pixels(self) -> np.ndarray:
        """Decoded color pixels of every color texture, for the color report."""
        found = []
        for data, (width, height, texture_format) in self.images.items():
            if texture_format in COLOR_FORMATS:
                rgba = decode_texture(
                    self.archive.body, data, texture_format, width, height
                )
                found.append(rgba.reshape(-1, 4))
        for lut, (tlut_format, count) in self.palettes.items():
            found.append(palette_colors(self.archive.body, lut, tlut_format, count))
        return np.concatenate(found) if found else np.zeros((0, 4), np.uint8)

    def material_colors(self) -> np.ndarray:
        rows = [
            np.frombuffer(self.archive.body, np.uint8, 4 * MATERIAL_COLORS, material)
            for material in sorted(self.materials)
        ]
        return (
            np.concatenate(rows).reshape(-1, 4) if rows else np.zeros((0, 4), np.uint8)
        )


def recolor_cmpr(
    data: bytearray, start: int, width: int, height: int, swaps: list
) -> None:
    """Moves only the two end colors of every block, its detail stays as is."""
    rows, cols = costumepack.cmpr_blocks(width, height)
    count = rows * cols * 4
    raw = (
        np.frombuffer(bytes(data[start : start + count * 8]), np.uint8)
        .reshape(count, 8)
        .astype(np.int64)
    )
    first, second = raw[:, 0] << 8 | raw[:, 1], raw[:, 2] << 8 | raw[:, 3]
    colors = recolor(np.concatenate([expand(first), expand(second)]) / 255, swaps)
    new_first, new_second = np.split(squeeze(colors * 255), 2)
    four = first > second
    indices = np.stack([raw[:, 4:8] >> shift & 3 for shift in (6, 4, 2, 0)], -1)
    flip = np.where(four, new_first < new_second, new_first > new_second)
    swapped_four = np.array([1, 0, 3, 2])[indices]
    swapped_three = np.array([1, 0, 2, 3])[indices]
    indices = np.where(
        flip[:, None, None],
        np.where(four[:, None, None], swapped_four, swapped_three),
        indices,
    )
    low, high = np.minimum(new_first, new_second), np.maximum(new_first, new_second)
    new_first, new_second = np.where(four, high, low), np.where(four, low, high)
    # equal ends read as a cutout block where index 3 is see through
    collapsed = four & (new_first == new_second)
    indices = np.where(collapsed[:, None, None] & (indices == 3), 0, indices)
    raw[:, 0], raw[:, 1] = new_first >> 8, new_first & 0xFF
    raw[:, 2], raw[:, 3] = new_second >> 8, new_second & 0xFF
    raw[:, 4:8] = (indices << np.array([6, 4, 2, 0])).sum(-1)
    data[start : start + count * 8] = raw.astype(np.uint8).tobytes()


def recolor_costume(path: Path, recipe: Recipe) -> bytes:
    archive = Archive(path)
    textures = Textures(archive)
    data = bytearray(path.read_bytes())
    if recipe.finish:
        recipe.painter.paint_costume(archive, textures, recipe.finish, data)
        return bytes(data)
    swaps = recipe.swaps
    header = costumepack.stagepack.ARCHIVE_HEADER
    shared = [swap for swap in swaps if swap.textures is None]
    for number, (image, (width, height, texture_format)) in enumerate(
        textures.images.items()
    ):
        start = header + image
        chosen = [
            swap for swap in swaps if swap.textures is None or number in swap.textures
        ]
        match texture_format:
            case TextureFormat.CMPR:
                recolor_cmpr(data, start, width, height, chosen)
            case TextureFormat.RGB565 | TextureFormat.RGB5A3 | TextureFormat.RGBA8:
                rgba = decode_texture(
                    archive.body, image, texture_format, width, height
                )
                encoded = encode_direct(recolor_rgba(rgba, chosen), texture_format)
                data[start : start + len(encoded)] = encoded
    # palettes and materials have no sheet number so they take unlimited swaps
    for lut, (tlut_format, count) in textures.palettes.items():
        colors = palette_colors(archive.body, lut, tlut_format, count)
        encoded = encode_palette(recolor_rgba(colors, shared), tlut_format)
        data[header + lut : header + lut + len(encoded)] = encoded
    for material in textures.materials:
        start = header + material
        colors = np.frombuffer(
            bytes(data[start : start + 4 * MATERIAL_COLORS]), np.uint8
        ).reshape(-1, 4)
        data[start : start + 4 * MATERIAL_COLORS] = recolor_rgba(
            colors, shared
        ).tobytes()
    return bytes(data)


def tint(recipe: Recipe) -> np.ndarray:
    """The body color a tinted character wears, the vanilla one swapped."""
    vanilla = np.frombuffer(costumepack.vanilla_tint(recipe.base), np.uint8)
    return recolor_rgba(vanilla[None], recipe.swaps)[0, :3]


def recipes(names: list) -> list:
    paths = sorted(SKINS_DIR.glob("*.toml"))
    if names:
        paths = [SKINS_DIR / f"{Path(name).stem}.toml" for name in names]
    return [load_recipe(path) for path in paths]


def generated() -> dict:
    """Generated pack folders by the recipe file that made them."""
    if not COSTUMES_DIR.is_dir():
        return {}
    found = {}
    for marker in COSTUMES_DIR.glob(f"*/{MARKER}"):
        found[marker.read_text(encoding="utf-8").strip()] = marker.parent
    return found


def write_art(recipe: Recipe, target: Path) -> None:
    for name, file, size, texture_format, kind in ART:
        if kind == "stock" and recipe.own_stock:
            continue
        art = vanilla_art(recipe.character, recipe.base, file, size, texture_format)
        if recipe.finish:
            drawn = stored_art(finish_art(art, recipe, kind), kind)
        elif kind == "portrait":
            drawn = draw_portrait(art, recipe)
        else:
            drawn = recolor_stock(art, recipe)
        Image.fromarray(drawn, "RGBA").save(target / name)


def write_pack_art(recipe: Recipe) -> Path:
    """Redraws an imported pack's portrait and stock from the vanilla art so
    they match the generated skins, its model stays as imported."""
    target = COSTUMES_DIR / recipe.pack
    if (target / MARKER).exists() or not any(target.glob("Pl*.dat")):
        raise PackError(
            f"{recipe.path.name}: pack {recipe.pack} is not an imported pack"
        )
    write_art(recipe, target)
    return target


def write_pack(recipe: Recipe) -> Path:
    if recipe.pack:
        return write_pack_art(recipe)
    owned = generated()
    target = COSTUMES_DIR / recipe.folder
    old = owned.get(recipe.path.name)
    if old is not None and old != target:
        shutil.rmtree(old)
    if target.exists() and not (target / MARKER).exists():
        raise PackError(
            f"{target.relative_to(ROOT)} is an imported pack, rename the skin"
        )
    wearers = [recipe, recipe.partner] if recipe.partner else [recipe]
    bases = [costumepack.vanilla_file(one.character, one.base) for one in wearers]
    for base in bases:
        if not base.exists():
            raise PackError(
                f"{base.relative_to(ROOT)} is missing, extract the disc first"
            )
    target.mkdir(parents=True, exist_ok=True)
    for stale in target.glob("Pl*.dat"):
        stale.unlink()
    for wearer, base in zip(wearers, bases):
        name = costumepack.costume_name(wearer.character, wearer.base)
        (target / name).write_bytes(recolor_costume(base, wearer))
    (target / TINT_NAME).unlink(missing_ok=True)
    if recipe.character.tinted:
        (target / TINT_NAME).write_text(
            f"#{bytes(tint(recipe)).hex()}\n", encoding="utf-8"
        )
    for overlay in costumepack.OVERLAYS:
        (target / overlay.name).unlink(missing_ok=True)
    if recipe.finish:
        tile = recipe.painter.tile(recipe.finish)
        Image.fromarray(tile, "RGBA").save(target / recipe.painter.LAYER)
    write_art(recipe, target)
    (target / MARKER).write_text(recipe.path.name + "\n", encoding="utf-8")
    return target


def build(names: list = None) -> None:
    """Writes a pack for every recipe and drops packs whose recipe is gone."""
    chosen = recipes(names or [])
    if not names:
        keep = {recipe.path.name for recipe in chosen}
        for source, folder in generated().items():
            if source not in keep:
                shutil.rmtree(folder)
                print(f"removed {folder.relative_to(ROOT)}, its recipe is gone")
    for recipe in chosen:
        target = write_pack(recipe)
        print(f"built {target.relative_to(ROOT)} from {recipe.path.name}")


def clusters(textures: Textures) -> tuple:
    """The main texture colors of a costume and their share of its pixels."""
    pixels = textures.pixels()
    pixels = pixels[pixels[:, 3] >= costumepack.ALPHA_CUT][:, :3]
    if len(pixels) > PALETTE_SAMPLE:
        pixels = pixels[np.linspace(0, len(pixels) - 1, PALETTE_SAMPLE).astype(int)]
    strip = Image.fromarray(pixels.reshape(1, -1, 3).astype(np.uint8), "RGB")
    quantized = strip.quantize(REPORT_COLORS, method=Image.Quantize.MEDIANCUT)
    counts = np.bincount(np.asarray(quantized).reshape(-1), minlength=REPORT_COLORS)
    palette = np.array(quantized.getpalette()[: REPORT_COLORS * 3]).reshape(-1, 3)
    order = [index for index in np.argsort(-counts) if counts[index]]
    return palette[order], counts[order] / counts.sum()


def colors(character_name: str, costume_name: str) -> None:
    """Prints the main colors of a vanilla costume to pick swap sources from."""
    character = find_character(character_name)
    costume = costume_name or character.colors[0]
    if costume not in character.colors:
        raise PackError(f"{character.name} has no {costume} costume")
    path = costumepack.vanilla_file(character, character.colors.index(costume))
    textures = Textures(Archive(path))
    palette, shares = clusters(textures)
    print(f"{character.name} {costume}, texture colors by share:")
    for color, share in zip(palette, shares):
        print(f"  #{describe(color)}  {share:5.1%}")
    print("material colors (ambient, diffuse, specular):")
    for row in sorted({describe(color[:3]) for color in textures.material_colors()}):
        print(f"  #{row}")
    if character.tinted:
        index = character.colors.index(costume)
        print(f"body tint: #{describe(costumepack.vanilla_tint(index))}")


def catches(recipe: Recipe) -> None:
    """Which main colors each swap moves, to tune ranges against."""
    path = costumepack.vanilla_file(recipe.character, recipe.base)
    palette, shares = clusters(Textures(Archive(path)))
    hsv = rgb_to_hsv(palette / 255)
    for number, swap in enumerate(recipe.swaps, 1):
        if swap.textures is None:
            where = ""
        else:
            where = f" on textures {sorted(swap.textures)}" if swap.textures else ""
        where += "" if swap.art else ", model only"
        where += "" if swap.textures != frozenset() else " stock only"
        if swap.reach is None:
            print(f"   swap {number} paints{where}")
            continue
        strength = weight(hsv, swap)
        caught = [
            f"#{describe(color)[:6]} {share:.0%} x{amount:.1f}"
            for color, share, amount in zip(palette, shares, strength)
            if amount >= CATCH_REPORT
        ]
        moved = ", ".join(caught) or "no main color"
        print(f"   swap {number}{where} moves {moved}")
    if recipe.own_stock:
        return
    art = vanilla_art(
        recipe.character, recipe.base, STOCK_ARCHIVE, STOCK_SIZE, TextureFormat.C4
    )
    for number, share in ragged(art, recipe.swaps):
        print(
            f"   WARNING swap {number} leaves {share:.0%} of its part on the stock"
            " unmoved: box it with stock or change its range"
        )


def parts(character_name: str, costume_name: str) -> None:
    """The part map of a portrait beside it, to place strokes against."""
    character = find_character(character_name)
    base = character.colors.index(costume_name or character.colors[0])
    arts, names, labels = portrait_parts(character.code, base)
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    path = PREVIEW_DIR / f"parts-{character.code}.png"
    size = CSP_SIZE[0] * Zoom.PARTS, CSP_SIZE[1] * Zoom.PARTS
    canvas = Image.new(
        "RGB", (size[0] * 2 + 40 + Zoom.LEGEND, size[1] + 30), (40, 40, 40)
    )
    draw = ImageDraw.Draw(canvas)
    painted = portrait.overlay(arts[0], labels, names)
    pair = Image.fromarray(arts[0][..., :3]), Image.fromarray(painted)
    enlarged(canvas, draw, (Zoom.MARGIN, Zoom.MARGIN), *pair, Zoom.PARTS)
    for index, name in enumerate(names):
        color = tuple(int(value) for value in portrait.part_color(index, name))
        spot = size[0] * 2 + 40, Zoom.MARGIN + index * 16
        draw.text(spot, name, fill=color)
    canvas.save(path)
    print(f"wrote {path.relative_to(ROOT)}")


def fit(name: str, picture: str) -> None:
    """Prints the [parts] a drawing of the same pose wears."""
    recipe = recipes([name])[0]
    with Image.open(picture) as image:
        art = np.asarray(image.convert("RGBA"))
    if art.shape[1::-1] != CSP_SIZE:
        raise PackError(f"{picture}: a portrait is {CSP_SIZE[0]}x{CSP_SIZE[1]}")
    arts, names, labels = portrait_parts(recipe.character.code, recipe.base)
    print("[parts]")
    for number, part in enumerate(names):
        if part == portrait.KEEP or not (labels == number).any():
            continue
        color = portrait.measure(labels, number, art)
        own = portrait.measure(labels, number, arts[0])
        same = np.abs(color - own).mean() < SAME_COLOR
        print(f"{'# ' if same else ''}{part} = \"#{describe(color * 255)[:6]}\"")


def describe(color: np.ndarray) -> str:
    red, green, blue = (int(value) for value in color[:3])
    hue, saturation, value = colorsys.rgb_to_hsv(red / 255, green / 255, blue / 255)
    return f"{red:02x}{green:02x}{blue:02x}  hue {hue * 360:3.0f} sat {saturation:.2f} val {value:.2f}"


def preview(names: list) -> None:
    """A before and after sheet per recipe in skins/preview/."""
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    for recipe in recipes(names):
        target = write_pack(recipe)
        before = Archive(costumepack.vanilla_file(recipe.character, recipe.base))
        # an imported pack's model is not this recipe's, the sheet shows art only
        after = None
        if not recipe.pack:
            after = Archive(
                target / costumepack.costume_name(recipe.character, recipe.base)
            )
        path = PREVIEW_DIR / f"{recipe.path.stem}.png"
        sheet(recipe, before, after, target).save(path)
        print(f"wrote {path.relative_to(ROOT)}")
        if recipe.swaps:
            catches(recipe)
        if not (recipe.parts or recipe.finish or recipe.character.kind == FT_KIND_SEAK):
            print("   WARNING no [parts], the portrait stays vanilla")
        if recipe.character.tinted:
            print(f"body tint #{describe(tint(recipe))}")


def sheet(
    recipe: Recipe, before: Archive, after: Archive | None, target: Path
) -> Image.Image:
    cell = CSP_SIZE[0]
    csp = vanilla_art(
        recipe.character, recipe.base, CSP_ARCHIVE, CSP_SIZE, TextureFormat.C8
    )
    stock = vanilla_art(
        recipe.character, recipe.base, STOCK_ARCHIVE, STOCK_SIZE, TextureFormat.C4
    )
    art = [
        (
            Image.fromarray(csp, "RGBA"),
            Image.open(target / CSP_NAME),
            Zoom.PORTRAIT,
        ),
        (Image.fromarray(stock, "RGBA"), Image.open(target / STOCK_NAME), Zoom.STOCK),
    ]
    tiles, labels = [], []
    textures = Textures(before)
    for number, (data, (width, height, texture_format)) in enumerate(
        textures.images.items()
    ):
        if after is None:
            break
        if texture_format not in COLOR_FORMATS:
            continue
        labels.append(f"texture {number}")
        pair = []
        for archive in (before, after):
            rgba = decode_texture(archive.body, data, texture_format, width, height)
            pair.append(Image.fromarray(rgba[..., :3], "RGB").resize((cell, cell)))
        tiles.append(tuple(pair))
    columns = 4
    width = columns * (cell * 2 + 8) + 8
    rows = (len(tiles) + columns - 1) // columns
    row_height = CSP_SIZE[1] + 22
    top = 30 + Zoom.MARGIN + CSP_SIZE[1] * Zoom.PORTRAIT + 8
    canvas = Image.new("RGB", (width, top + rows * row_height), (40, 40, 40))
    draw = ImageDraw.Draw(canvas)
    x = 8 + Zoom.MARGIN
    for before_art, after_art, zoom in art:
        x = enlarged(canvas, draw, (x, 30 + Zoom.MARGIN), before_art, after_art, zoom)
    draw.text(
        (8, 8),
        f"{recipe.folder}: vanilla {recipe.character.colors[recipe.base]} left, skin right",
        fill=(255, 255, 255),
    )
    for index, (left, right) in enumerate(tiles):
        x = 8 + index % columns * (cell * 2 + 8)
        y = top + index // columns * row_height
        draw.text((x, y), labels[index], fill=(255, 255, 255))
        y += 14
        canvas.paste(left.convert("RGB"), (x, y))
        canvas.paste(right.convert("RGB"), (x + left.width, y))
    return canvas


def enlarged(
    canvas: Image.Image,
    draw: ImageDraw.ImageDraw,
    origin: tuple,
    before: Image.Image,
    after: Image.Image,
    zoom: int,
) -> int:
    """Vanilla and skin art side by side, big enough to show a stray pixel,
    with pixel coordinates along the vanilla one for box keys."""
    x, y = origin
    width, height = before.width * zoom, before.height * zoom
    step = Zoom.TICK_PIXELS // zoom
    for pixel in range(0, before.width, step):
        draw.text((x + pixel * zoom, y - 12), str(pixel), fill=(200, 200, 200))
    for pixel in range(0, before.height, step):
        draw.text((x - Zoom.MARGIN, y + pixel * zoom), str(pixel), fill=(200, 200, 200))
    for index, picture in enumerate((before, after)):
        big = picture.convert("RGB").resize((width, height), Image.NEAREST)
        canvas.paste(big, (x + index * (width + 4), y))
    return x + 2 * width + 4 + Zoom.MARGIN + 8


def main() -> None:
    parser = argparse.ArgumentParser(description="recolor skins from recipes")
    commands = parser.add_subparsers(dest="command", required=True)
    builder = commands.add_parser(
        "build", help="write costumes/ packs from skins/*.toml"
    )
    builder.add_argument("names", nargs="*")
    viewer = commands.add_parser(
        "preview", help="build and write skins/preview/<name>.png"
    )
    viewer.add_argument("names", nargs="*")
    reporter = commands.add_parser("colors", help="main colors of a vanilla costume")
    reporter.add_argument("character")
    reporter.add_argument("costume", nargs="?", default="")
    mapper = commands.add_parser("parts", help="write a portrait's part map")
    mapper.add_argument("character")
    mapper.add_argument("costume", nargs="?", default="")
    fitter = commands.add_parser("fit", help="read [parts] from a drawn portrait")
    fitter.add_argument("name")
    fitter.add_argument("picture")
    args = parser.parse_args()
    try:
        match args.command:
            case "build":
                build(args.names)
            case "preview":
                preview(args.names)
            case "colors":
                colors(args.character, args.costume)
            case "parts":
                parts(args.character, args.costume)
            case "fit":
                fit(args.name, args.picture)
    except PackError as error:
        sys.exit(f"skingen: {error}")


if __name__ == "__main__":
    main()
