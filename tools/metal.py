"""Turn a costume into polished metal, for recipes with a [metal] table.

The game draws its own metal fighters with one picture of a room, looked up by
the way each vertex faces the camera and multiplied with the lit color. A metal
costume does the same: shine.png in the pack is a chrome ball in a photo studio,
and costumepack.py puts it over the model at install, so the lights slide over
the body as it turns. The game's metal model has no textures at all. Here the
vanilla ones stay under the reflection without their hue, so the face, letters,
folds and seams all read, and a dark line parts two pieces of clothing as on the
cosmic skin.

    [metal]
    ramp = ["#05080d", "#182b3a", "#56718a", "#b6c5d8", "#ffffff"]
    tints = ["#5aa8ff", "#e87fae", "#f2e08a"]
    low = [29, 30, 31]
    outline = [14]

The ramp runs from the darkest reflection to the brightest light, tints color
the lights in between. Low and outline name textures like in a [cosmos] table.
The portrait needs nothing: it is HAL's own light on every part, read through
skins/parts, on the same ramp.
"""

from dataclasses import dataclass
from functools import cache

import numpy as np
from PIL import Image
from scipy import ndimage, sparse
from scipy.sparse import linalg

import cosmos
import costumepack
import portrait
from costumepack import Archive

# the extra texture of the installed copy
LAYER = costumepack.SHINE_NAME


class Room:
    SIZE = 128
    # the unlit room, and the thin bright edge every chrome ball shows
    DARK = 0.2
    RIM = (0.84, 0.97)
    RIM_LEVEL = 0.8
    # studio lights as x, y, half width, half height, turn, level and softness
    # on a ball from -1 to 1, right and up
    LIGHTS = (
        (0.16, 0.56, 0.50, 0.21, -0.25, 1.0, 0.35),
        (-0.56, 0.24, 0.17, 0.40, 0.2, 0.86, 0.5),
        (0.60, -0.02, 0.15, 0.44, 0.1, 0.92, 0.5),
        (0.10, -0.62, 0.60, 0.20, 0.1, 0.82, 0.5),
        (-0.42, -0.48, 0.18, 0.15, 0.0, 1.0, 0.7),
        (0.15, 0.02, 0.17, 0.34, 0.0, 0.9, 0.7),
        (-0.18, -0.02, 0.13, 0.30, 0.0, 0.85, 0.8),
    )
    SQUARE = 2.6
    # how far the lights bend, and the noise that bends and tints them
    BEND = 0.2
    PITCH = 2.2
    SEED = 5
    TINT = 0.6
    HUES = 1.8
    # the game's own metal reflection shows faintly between the lights
    FILE = "PlCo.dat"
    SYMBOL = "ftLoadCommonData"
    ROW = 20
    SWIRLS = 0.35


class Relief:
    # how much of the reflection a vanilla brightness throws back: hair and
    # pupils stay dark, all clothes and skin become one metal, white shines
    BRIGHT = (0.0, 0.1, 0.24, 0.6, 1.0)
    LEVEL = (0.12, 0.3, 0.8, 0.94, 1.0)
    # share of the strongest channel, it keeps a red shirt from going black
    CHANNEL = 0.35
    # share of a texture's width a cut is wide, and its depth
    WIDTH = 0.03
    DEPTH = 1.2
    LEAST = 0.08
    # how dark a line between two parts is
    LINE = 0.55


class Art:
    # brightness steps and pixels the dither is smoothed over, folds stay
    STEP = 0.075
    REACH = 1.5
    # pixels around one its light is measured against, and how much it gains
    AROUND = 10.0
    GAIN = 1.35
    # metal by HAL's light, steel is dark and only its highlights are bright
    CURVE = (0.0, 0.18, 0.42, 0.67, 0.95)
    # pixels the parts swell and the reflection blur by, and its share
    SWELL = 6.0
    BLUR = 6.0
    SHINE = 0.45
    # color step a border starts at, and how hard one creases the surface
    EDGE = 0.06
    CREASE = 2.0
    CALM = 1.2
    # light along the outline, as distance, width and strength in pixels
    RIM = (2.2, 1.1, 0.25)
    # parts darker than this take no rim
    RIM_LEAST = 0.12
    SEAM = 0.35
    STOCK_GAMMA = 1.2


@dataclass
class Metal:
    ramp: np.ndarray
    tints: np.ndarray
    low: frozenset
    outline: frozenset


def load(data: dict, color) -> Metal:
    tints = data.get("tints", ["#ffffff"])
    return Metal(
        np.stack([color(text) for text in data["ramp"]]),
        np.stack([color(text) for text in tints]),
        frozenset(data.get("low", [])),
        frozenset(data.get("outline", [])),
    )


def rise(value: np.ndarray, low: float, high: float) -> np.ndarray:
    share = ((value - low) / (high - low)).clip(0, 1)
    return share * share * (3 - 2 * share)


def swirls() -> np.ndarray:
    """The game's own metal reflection as brightness."""
    archive = Archive(costumepack.FILES_DIR / Room.FILE)
    joint = archive.pointer(archive.roots[Room.SYMBOL] + Room.ROW * 4)
    dobj = archive.pointer(joint + costumepack.Offset.JOINT_DOBJ)
    mobj = archive.pointer(dobj + costumepack.Offset.DOBJ_MOBJ)
    picture = costumepack.picture(archive, costumepack.layers(archive, mobj)[0])
    return portrait.luma(picture[..., :3] / 255)


@cache
def room() -> tuple:
    """Brightness of the ball from 0 to 1, and which tint colors each spot."""
    ys, xs = np.mgrid[: Room.SIZE, : Room.SIZE]
    across = (xs + 0.5) / Room.SIZE * 2 - 1
    up = 1 - (ys + 0.5) / Room.SIZE * 2
    spots = np.stack([across.ravel(), up.ravel()], -1) * Room.PITCH
    noise = [
        cosmos.nebula(spots, Room.SEED + index).reshape(across.shape)
        for index in range(3)
    ]
    bent = across + (noise[0] - 0.5) * 2 * Room.BEND
    risen = up + (noise[1] - 0.5) * 2 * Room.BEND
    bright = np.full(across.shape, Room.DARK)
    for x, y, width, height, turn, level, soft in Room.LIGHTS:
        cos, sin = np.cos(turn), np.sin(turn)
        along = np.abs((bent - x) * cos + (risen - y) * sin) / width
        beside = np.abs((risen - y) * cos - (bent - x) * sin) / height
        apart = (along**Room.SQUARE + beside**Room.SQUARE) ** (1 / Room.SQUARE)
        light = level * (1 - rise(apart, 1 - soft, 1 + soft))
        bright = np.maximum(bright, light)
    faint = swirls()
    bright = bright + (faint - faint.mean()) * Room.SWIRLS
    rim = rise(np.hypot(across, up), *Room.RIM) * Room.RIM_LEVEL
    return np.maximum(bright, rim).clip(0, 1), noise[2]


def reflection(metal: Metal) -> np.ndarray:
    bright, place = room()
    color = portrait.ramp_colors(bright, metal.ramp)
    level = portrait.luma(color)
    place = (0.5 + (place - 0.5) * Room.HUES).clip(0, 1)
    tint = portrait.ramp_colors(place, metal.tints)
    tint = tint * (level / portrait.luma(tint))[..., None]
    # black and white stay clean
    share = Room.TINT * 4 * level * (1 - level)
    return (color + (tint - color) * share[..., None]).clip(0, 1)


def tile(metal: Metal) -> np.ndarray:
    rgb = np.rint(reflection(metal) * 255).astype(np.uint8)
    return np.dstack([rgb, np.full(rgb.shape[:2], 255, np.uint8)])


def relief(rgb: np.ndarray) -> np.ndarray:
    """How much of the reflection each texel throws back, the vanilla drawing
    without its hue."""
    value = rgb.max(-1) * Relief.CHANNEL + portrait.luma(rgb) * (1 - Relief.CHANNEL)
    width = min(value.shape) * Relief.WIDTH
    around = ndimage.gaussian_filter(value, width, mode="nearest")
    level = np.interp(value, Relief.BRIGHT, Relief.LEVEL)
    return (level + (value - around) * Relief.DEPTH).clip(Relief.LEAST, 1)


def paint_costume(archive: Archive, textures, metal: Metal, data: bytearray) -> None:
    """Writes every texture of the costume and its material colors into data."""
    looks, tables = cosmos.pictures(archive, textures)
    numbers = {image: number for number, image in enumerate(textures.images)}
    layers = [layer for mesh in costumepack.meshes(archive) for layer in mesh.layers]
    # a texture that already is a reflection becomes the room itself, it gets no
    # second one
    mirrors = {
        numbers[layer.image]
        for layer in layers
        if layer.flags & costumepack.TEX_COORD_MASK == costumepack.TEX_REFLECTION
    }
    glares = {
        numbers[layer.image] for layer in layers if layer.flags & costumepack.TEX_GLARE
    }
    flat = mirrors | glares
    patches = cosmos.patches(archive, numbers)
    placed = {number: patch for number, patch in patches.items() if number not in flat}
    body = cosmos.Body(placed, looks, metal.low, metal.outline)
    shiny = Image.fromarray(tile(metal)[..., :3], "RGB")
    colors = {}
    for number, look in looks.items():
        rgb = look[..., :3] / 255
        if number in mirrors:
            size = look.shape[1], look.shape[0]
            colors[number] = np.asarray(shiny.resize(size, Image.BOX)) / 255
            continue
        level = portrait.luma(rgb) if number in glares else relief(rgb)
        # a face is drawn with its own outlines, more would blacken the eyes
        if number in body.patches and number not in tables:
            line = body.spread(number, body.lines(number, look))
            level = level * (1 - Relief.LINE * body.fill(number, line)[..., 0])
        colors[number] = np.repeat(level[..., None], 3, -1)
    cosmos.write_pictures(textures, looks, tables, colors, data)
    cosmos.write_materials(archive, textures, metal.ramp[0], cosmos.WHITE, data)


def swell(rgb: np.ndarray, solid: np.ndarray) -> np.ndarray:
    """The parts of the flat picture as soft pillows, down at the outline and at
    every border between two colors, as the way each pixel faces."""
    calm = ndimage.gaussian_filter(rgb, (Art.CALM, Art.CALM, 0))
    steps = np.sqrt(sum((np.gradient(calm, axis=axis) ** 2).sum(-1) for axis in (0, 1)))
    crease = Art.CREASE * (steps / Art.EDGE - 1).clip(0) ** 2
    count = int(solid.sum())
    index = np.full(solid.shape, -1)
    index[solid] = np.arange(count)
    pairs = [
        np.stack([first.ravel(), second.ravel()])
        for first, second in ((index[:-1], index[1:]), (index[:, :-1], index[:, 1:]))
    ]
    pairs = np.concatenate(pairs, 1)
    pairs = pairs[:, (pairs >= 0).all(0)]
    pairs = np.concatenate([pairs, pairs[::-1]], 1)
    links = sparse.csc_matrix((np.ones(pairs.shape[1]), pairs), (count, count))
    system = sparse.diags(4 + crease[solid], format="csc") - links
    level = np.zeros(solid.shape)
    # a round part of any size comes out as half a ball
    level[solid] = np.sqrt(linalg.spsolve(system, np.full(count, 4.0)).clip(0))
    down, right = np.gradient(ndimage.gaussian_filter(level, Art.SWELL))
    facing = np.dstack([-right, down, np.ones(solid.shape)])
    return facing / np.linalg.norm(facing, axis=-1, keepdims=True)


def polish(value: np.ndarray, solid: np.ndarray) -> np.ndarray:
    """The picture without its dither, every border and fold in place."""
    reach = int(2 * Art.REACH)
    total, weight = np.zeros(value.shape), np.zeros(value.shape)
    for down in range(-reach, reach + 1):
        for right in range(-reach, reach + 1):
            near = np.roll(value, (down, right), (0, 1))
            apart = (down**2 + right**2) / Art.REACH**2
            apart = apart + ((near - value) / Art.STEP) ** 2
            share = np.exp(-apart / 2) * np.roll(solid, (down, right), (0, 1))
            total += near * share
            weight += share
    return np.where(solid, total / np.maximum(weight, 1e-6), value)


def drained(rgba: np.ndarray) -> np.ndarray:
    """The art in gray, the soft rim of its drop shadow holds a vanilla hue."""
    out = rgba.copy()
    out[..., :3] = np.rint(portrait.luma(rgba[..., :3]))[..., None]
    return out


def paint_portrait(arts: list, labels: np.ndarray, metal: Metal) -> np.ndarray:
    """The vanilla portrait as if cast in the metal. Each part keeps HAL's own
    light, every costume of the pose weighs in, so dark denim shows as much of
    it as the cap. A soft reflection of the room lies over it."""
    solid = portrait.figure(arts[0])
    gray = np.stack([np.zeros(3), np.ones(3)])
    parts = {number: gray for number in np.unique(labels[labels >= 0])}
    lit = portrait.paint(arts, labels, parts)[..., :3] / 255
    light = polish(portrait.luma(lit), solid)
    share = ndimage.gaussian_filter(solid.astype(np.float64), Art.AROUND)
    around = ndimage.gaussian_filter(light * solid, Art.AROUND) / np.maximum(
        share, 1e-6
    )
    light = (around + (light - around) * Art.GAIN).clip(0, 1)
    level = np.interp(light, np.linspace(0, 1, len(Art.CURVE)), Art.CURVE)
    rgb = ndimage.median_filter(arts[0][..., :3] / 255, (3, 3, 1))
    mirror = ndimage.gaussian_filter(reflection(metal), (Art.BLUR, Art.BLUR, 0))
    coords = swell(rgb, solid)[solid][:, :2] * (0.5, -0.5) + 0.5
    shine = portrait.luma(costumepack.sample(mirror, coords, (0, 0)))
    level[solid] *= 1 - Art.SHINE + Art.SHINE * shine / shine.mean()
    depth = ndimage.distance_transform_edt(np.pad(solid, 1, mode="edge"))[1:-1, 1:-1]
    place, width, glow = Art.RIM
    rim = glow * np.exp(-(((depth - place) / width) ** 2)) * (light > Art.RIM_LEAST)
    level += (1 - level) * rim
    border = ndimage.maximum_filter(labels, 3) != ndimage.minimum_filter(labels, 3)
    level *= 1 - Art.SEAM * border
    out = drained(arts[0])
    color = portrait.ramp_colors(level[solid].clip(0, 1), metal.ramp)
    out[solid, :3] = np.rint(color * 255)
    return out


def paint_stock(rgba: np.ndarray, metal: Metal) -> np.ndarray:
    solid = portrait.figure(rgba)
    rgb = rgba[solid][:, :3] / 255
    bright = ((rgb.max(-1) + portrait.luma(rgb)) / 2) ** Art.STOCK_GAMMA
    out = drained(rgba)
    color = portrait.ramp_colors(bright / bright.max(), metal.ramp)
    out[solid, :3] = np.rint(color * 255)
    return out
