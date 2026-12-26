"""Turn a costume into polished metal, for recipes with a [metal] table.

The game draws its own metal fighters with one picture of a room, looked up by
the way each vertex faces the camera and multiplied with the lit color. A metal
costume wears that same picture: shine.png in the pack holds it, and
costumepack.py puts it over the model at install, so it slides over the body as
it turns. The vanilla textures go plain white under it, so skin, hair and clothes
are one cast like the game's metal model, and only the shape shows. The eyes are
only their sockets, like on the game's own metal mario trophy, and a drawing the
shape does not have, like the letter on a cap, can stay as lines cut into the
metal.

    [metal]
    ramp = ["#000000", "#ffffff"]
    engrave = [10]
    cut = ["letter"]
    smooth = true

The ramp runs from the darkest reflection to the brightest light. Engrave
names textures by their number on the preview sheet. The portrait is HAL's own
light on every part, read through skins/parts, on the same ramp, with the eyes
closed over (skins/parts/eyes.toml). Cut names the parts of it that are engraved, for a letter that has no color step left
in gray, and smooth takes out the grain of dark cloth, which turns into specks
once the cloth is as bright as the rest.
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
    # the game's own metal material, a row of the common fighter data
    FILE = "PlCo.dat"
    SYMBOL = "ftLoadCommonData"
    ROW = 20


class Relief:
    # color step across two texels a cut starts at and is full from
    STEP = (0.03, 0.14)
    BLUR = 0.7
    DEPTH = 0.65


class Material:
    AMBIENT = 0.5
    DIFFUSE = 1.0


class Art:
    # brightness steps and pixels the dither is smoothed over, folds stay
    STEP = 0.075
    REACH = 1.5
    # window a smooth portrait takes its grain out with
    GRAIN = 3
    # one mid tone for every part, only HAL's light is left of it
    TONE = 0.45
    # pixels the parts swell and the reflection blur by, and its share
    SWELL = 6.0
    BLUR = 3.0
    SHINE = 0.4
    # color step a border starts at, and how hard one creases the surface
    EDGE = 0.06
    CREASE = 2.0
    CALM = 1.2
    # share of the pixels in percent below each brightness, polished metal goes
    # from black to white with little in between
    SHARES = (0, 2, 10, 25, 50, 75, 90, 98, 100)
    LEVELS = (0.0, 0.02, 0.07, 0.17, 0.4, 0.68, 0.93, 1.0, 1.0)
    STOCK_GAMMA = 1.2


class Socket:
    # where the light on a portrait comes from, right, down and out of it
    LIGHT = (-0.35, -0.6, 0.72)
    BULGE = 0.8
    ROUND = 0.45
    GAIN = 1.3
    # how dark the crease around an eyeball is, and its width in pixels
    RIM = 0.28
    WIDTH = 1.1


@dataclass
class Face:
    """Pixels of the portrait whose drawing goes, and the eyeballs among them."""

    hole: np.ndarray
    balls: np.ndarray


@dataclass
class Metal:
    ramp: np.ndarray
    engrave: frozenset
    cut: tuple
    smooth: bool


def load(data: dict, color) -> Metal:
    return Metal(
        np.stack([color(text) for text in data["ramp"]]),
        frozenset(data.get("engrave", [])),
        tuple(data.get("cut", [])),
        data.get("smooth", False),
    )


def rise(value: np.ndarray, low: float, high: float) -> np.ndarray:
    share = ((value - low) / (high - low)).clip(0, 1)
    return share * share * (3 - 2 * share)


@cache
def room() -> np.ndarray:
    """The game's own metal reflection as brightness from 0 to 1."""
    archive = Archive(costumepack.FILES_DIR / Room.FILE)
    joint = archive.pointer(archive.roots[Room.SYMBOL] + Room.ROW * 4)
    dobj = archive.pointer(joint + costumepack.Offset.JOINT_DOBJ)
    mobj = archive.pointer(dobj + costumepack.Offset.DOBJ_MOBJ)
    picture = costumepack.picture(archive, costumepack.layers(archive, mobj)[0])
    return portrait.luma(picture[..., :3] / 255)


def reflection(metal: Metal) -> np.ndarray:
    return portrait.ramp_colors(room(), metal.ramp)


def tile(metal: Metal) -> np.ndarray:
    rgb = np.rint(reflection(metal) * 255).astype(np.uint8)
    return np.dstack([rgb, np.full(rgb.shape[:2], 255, np.uint8)])


def engraved(rgb: np.ndarray) -> np.ndarray:
    """White metal with a dark line where two colors of the drawing meet."""
    calm = ndimage.gaussian_filter(rgb, (Relief.BLUR, Relief.BLUR, 0), mode="nearest")
    steps = np.sqrt(sum((np.gradient(calm, axis=axis) ** 2).sum(-1) for axis in (0, 1)))
    return 1 - Relief.DEPTH * rise(steps, *Relief.STEP)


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
    shiny = Image.fromarray(tile(metal)[..., :3], "RGB")
    colors = {}
    for number, look in looks.items():
        height, width = look.shape[:2]
        if number in mirrors:
            colors[number] = np.asarray(shiny.resize((width, height), Image.BOX)) / 255
        elif number in glares:
            colors[number] = np.zeros((height, width, 3))
        elif number in metal.engrave:
            level = engraved(look[..., :3] / 255)
            colors[number] = np.repeat(level[..., None], 3, -1)
        else:
            colors[number] = np.ones((height, width, 3))
    cosmos.write_pictures(textures, looks, tables, colors, data)
    write_materials(archive, textures, metal, data)


def write_materials(archive: Archive, textures, metal: Metal, data: bytearray) -> None:
    """Every material the way the game lights metal. A mesh with no texture gets
    no reflection either, so it takes the room's mean color."""
    bare = {
        costumepack.material(archive, mesh.dobj)
        for mesh in costumepack.meshes(archive)
        if not mesh.layers
    }
    mean = reflection(metal).mean((0, 1))
    for material in textures.materials:
        color = mean if material in bare else cosmos.WHITE
        for offset, level in ((0, Material.AMBIENT), (4, Material.DIFFUSE)):
            shade = bytes(np.rint(color * level * 255).astype(np.uint8))
            costumepack.patch(data, material + offset, shade)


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


def socketed(light: np.ndarray, balls: np.ndarray) -> np.ndarray:
    """Blank eyeballs in the light of a face, each a ball in a shallow socket."""
    out = light.copy()
    numbers, count = ndimage.label(balls)
    for number in range(1, count + 1):
        ys, xs = np.nonzero(numbers == number)
        spots = np.stack([xs, ys])
        low, high = spots.min(1)[:, None], spots.max(1)[:, None]
        across, down = (2 * spots - low - high) / (high - low + 1)
        toward = np.sqrt((1 - Socket.BULGE * (across**2 + down**2)).clip(0))
        lit = np.stack([across, down, toward]).T @ np.array(Socket.LIGHT)
        out[ys, xs] *= 1 + Socket.ROUND * (Socket.GAIN * lit - 1)
    apart = ndimage.distance_transform_edt(balls)
    apart += ndimage.distance_transform_edt(~balls)
    return out * (1 - Socket.RIM * np.exp(-(((apart - 0.5) / Socket.WIDTH) ** 2)))


def paint_portrait(
    arts: list, names: list, labels: np.ndarray, face: Face, metal: Metal
) -> np.ndarray:
    """The vanilla portrait as if cast in the metal. Each part keeps HAL's own
    light on one shared gray, so dark denim shines as much as the cap, with a
    soft reflection of the room over it. His eyes are blank, like nintendo's."""
    solid = portrait.figure(arts[0])
    gray = np.full((1, 3), Art.TONE)
    parts = {number: gray for number in np.unique(labels[labels >= 0])}
    lit = portrait.closed(portrait.paint(arts, labels, parts), face.hole, arts[0])
    light = socketed(portrait.luma(lit[..., :3] / 255), face.balls)
    if metal.smooth:
        light = np.where(solid, ndimage.median_filter(light, Art.GRAIN), light)
    light = polish(light, solid)
    shape = portrait.closed(arts[0], face.hole)
    # a color of their own gives the eyeballs a border to bulge from
    shape[face.balls, :3] = 255
    rgb = ndimage.median_filter(shape[..., :3] / 255, (3, 3, 1))
    mirror = ndimage.gaussian_filter(room(), Art.BLUR)[..., None]
    coords = swell(rgb, solid)[solid][:, :2] * (0.5, -0.5) + 0.5
    shine = costumepack.sample(mirror, coords, (0, 0))[..., 0]
    level = light[solid] * (1 - Art.SHINE + Art.SHINE * shine / shine.mean())
    level = np.interp(level, np.percentile(level, Art.SHARES), Art.LEVELS)
    engraved_parts = [names.index(name) for name in metal.cut]
    level[np.isin(labels[solid], engraved_parts)] *= 1 - Relief.DEPTH
    out = drained(arts[0])
    out[solid, :3] = np.rint(portrait.ramp_colors(level, metal.ramp) * 255)
    return out


def paint_stock(rgba: np.ndarray, metal: Metal) -> np.ndarray:
    solid = portrait.figure(rgba)
    rgb = rgba[solid][:, :3] / 255
    bright = ((rgb.max(-1) + portrait.luma(rgb)) / 2) ** Art.STOCK_GAMMA
    out = drained(rgba)
    color = portrait.ramp_colors(bright / bright.max(), metal.ramp)
    out[solid, :3] = np.rint(color * 255)
    return out
