"""Turn a costume into polished metal, for recipes with a [metal] table.

The game draws its own metal fighters with one picture of a room, looked up by
the way each vertex faces the camera and multiplied with the lit color. A metal
costume wears that same picture with harder light: shine.png in the pack holds
it, and costumepack.py puts it over the model at install, so it slides over the
body as it turns. The vanilla textures go plain white under it, so skin, hair and
clothes are one cast. What gives him his look stays as tones of the metal: the
eyes and brows with every blink, the hair, and the letter on the cap as lines cut
into it.

    [metal]
    ramp = ["#000000", "#ffffff"]
    engrave = [10]
    face = [9, 31, 32]
    hair = [22]

The ramp runs from the darkest reflection to the brightest light. Engrave, face
and hair name textures by their number on the preview sheet. The portrait keeps
HAL's own light and folds. Every solid shape on it (skins/parts, relief.toml and
eyes.toml) bulges and catches a highlight of its own.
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
    AMBIENT = 0.75
    DIFFUSE = 1.0


class Shine:
    # share of the room's pixels in percent below each brightness, polished metal
    # goes from black to white with little in between
    SHARES = (0, 5, 25, 50, 75, 92, 100)
    LEVELS = (0.0, 0.04, 0.17, 0.37, 0.65, 0.94, 1.0)


class Drawing:
    # red over blue a texel is skin from, eyes and brows have none
    SKIN = (0.12, 0.3)
    # shaded skin around a closed lid keeps this much of its light at least
    LID = 0.45
    # tone of the hair on the model against the rest
    HAIR = 0.5


class Eye:
    WHITE = 0.8
    IRIS = 0.4
    PUPIL = 0.03
    # iris of an eye drawn from outlines
    RING = 0.3
    # least iris light, and how much its own shading adds
    IRIS_LIGHT = (0.55, 0.9)
    BLUE = (0.15, 0.6)
    PALE = (0.45, 0.9)
    BLACK = (0.03, 0.2)
    BLACK_BLUE = (0.3, 0.6)
    # pixels of pupil that call for a glint, its size and its place in percent
    PUPIL_LEAST = 25
    GLINT_LEAST = 3
    GLINT = 2
    GLINT_PLACE = (55, 22)
    # shadow of the lid on the first rows of the eyeball
    LID = (0.45, 0.3, 0.15)
    LID_ROWS = 8


class Art:
    # brightness steps and pixels the dither is smoothed over, folds stay
    STEP = 0.075
    REACH = 1.5
    # one mid tone for every part, only HAL's light is left of it
    TONE = 0.45
    # blur that takes the grain out of a part named in GRAINY
    GRAIN = 1.7
    GRAINY = ("overalls", "shoe")
    # blur of the skin around the eyes, and how far it reaches from them
    BROW = 3.0
    BROW_REACH = 4.0
    BROW_FULL = 0.12
    # color step a border starts at, and how hard one creases the surface
    EDGE = 0.06
    CREASE = 2.0
    CALM = 1.2
    # percentiles a shape's shadow, middle and light are read at
    SPREAD = (4, 50, 96)
    # how round a shape is, less depth is rounder, and its blur by size
    DEPTH = 0.75
    SWELL = 0.11
    SWELL_ENDS = (0.9, 5.5)
    # pixels from which a part is lit by its shape too, by this share, and by
    # more of it where the art is one flat color
    LARGE = 250
    SHAPE = 0.25
    FLAT_SHAPE = 0.4
    FLAT_STEP = 0.12
    # scraps of a part smaller than this join the part around them
    SCRAP = 40
    # tone of the cut letter and the blur of its border
    LETTER = 0.09
    CUT = 0.45
    # blur between two shapes
    BLEND = 0.55
    STOCK_GAMMA = 1.2


class Light:
    # right, up and out of the picture
    KEY = (-0.38, 0.62, 0.69)
    BOUNCE = (0.35, -0.72, 0.60)
    # facing from which each light starts and is full, and its strength
    GLOW = (0.80, 0.985, 0.24)
    HOT = (0.95, 0.995, 0.75)
    RETURN = (0.80, 1.0, 0.16)
    # dark band of the ground under a shape's middle
    GROUND = (0.05, 0.35, 0.7, 0.45)
    # HAL's own highlights turn into glints
    GLINT = (0.55, 1.1, 0.7)


@dataclass(frozen=True)
class Look:
    """How a shape on the portrait shines: its middle tone, how far its light
    and shadow go from it, its highlights, the width and depth of the dark line
    where it meets what is behind it, and whether only its shape lights it, for
    one the art draws too small to read."""

    tone: float = 0.42
    contrast: float = 1.35
    gloss: float = 0.6
    line: tuple = (0.7, 0.0)
    round: bool = False


# parts of skins/parts that differ from a plain Look
PARTS = {
    "cap": Look(0.46, 1.25, 1.1),
    "shirt": Look(gloss=0.7),
    "overalls": Look(0.40, gloss=0.75),
    "shoe": Look(0.40, gloss=0.9),
    "glove": Look(0.5, 1.2, 0.7),
    # the face, whose shadows would hide the brows
    "skin": Look(0.46, 0.8, 0.7),
    "keep": Look(0.47, 0.9, 1.0),
}
# parts the skin of the face is in
FACE = ("skin", "keep")
# outlines of an eye too small to read off the art
SMALL_EYE = ("iris", "pupil", "glint")
# shapes of relief.toml and eyes.toml, a later one covers an earlier one
SOLIDS = {
    "disc": Look(0.62, 0.3, 0.4, (0.6, 0.75), round=True),
    "brim": Look(0.33, 0.65, 0.6, (0.8, 0.35)),
    "ear": Look(0.42, 1.4, 0.35, (0.7, 0.25)),
    "hair": Look(0.17, 1.0, 0.5),
    "mouth": Look(0.05, 0.6, 0.0),
    "mustache": Look(0.14, 1.0, 0.65, (0.6, 0.8)),
    "eyes": Look(0.66, 0.0, 0.5, (0.8, 0.6)),
    "nose": Look(0.42, 1.3, 1.1, (1.0, 0.45)),
    "brows": Look(0.07, 0.4, 0.28),
    "buttons": Look(0.45, 1.0, 1.0, (0.8, 0.6), round=True),
}


@dataclass
class Metal:
    ramp: np.ndarray
    engrave: frozenset
    face: frozenset
    hair: frozenset


def load(data: dict, color) -> Metal:
    return Metal(
        np.stack([color(text) for text in data["ramp"]]),
        *(frozenset(data.get(key, [])) for key in ("engrave", "face", "hair")),
    )


# the pixels beside one, without and with the corners
CROSS = np.array([[0, 1, 0], [1, 0, 1], [0, 1, 0]])
AROUND = np.array([[1, 1, 1], [1, 0, 1], [1, 1, 1]])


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
    bright = np.interp(room(), np.percentile(room(), Shine.SHARES), Shine.LEVELS)
    return portrait.ramp_colors(bright, metal.ramp)


def tile(metal: Metal) -> np.ndarray:
    rgb = np.rint(reflection(metal) * 255).astype(np.uint8)
    return np.dstack([rgb, np.full(rgb.shape[:2], 255, np.uint8)])


def engraved(rgb: np.ndarray) -> np.ndarray:
    """White metal with a dark line where two colors of the drawing meet."""
    calm = ndimage.gaussian_filter(rgb, (Relief.BLUR, Relief.BLUR, 0), mode="nearest")
    steps = np.sqrt(sum((np.gradient(calm, axis=axis) ** 2).sum(-1) for axis in (0, 1)))
    return 1 - Relief.DEPTH * rise(steps, *Relief.STEP)


def eye_tones(rgb: np.ndarray) -> np.ndarray:
    """A drawn eye as tones of the metal: polished white, a darker iris, a black
    pupil and its glint."""
    bright = portrait.luma(rgb)
    red, blue = rgb[..., 0], rgb[..., 2]
    iris = rise(portrait.saturation(rgb) * (blue > red), *Eye.BLUE)
    white = rise(rgb.min(-1), *Eye.PALE)
    pupil = (1 - rise(bright, *Eye.BLACK)) * (1 - rise(blue, *Eye.BLACK_BLUE))
    least, own = Eye.IRIS_LIGHT
    tone = Eye.WHITE * white
    # a blend at the rim of the iris is iris too, or it would turn black
    tone += (1 - white) * Eye.IRIS * (least + own * bright)
    tone = tone * (1 - pupil) + Eye.PUPIL * pupil
    inner = ndimage.binary_fill_holes((iris > 0.5) | (pupil > 0.4))
    tone[ndimage.binary_erosion(inner) & (white > 0.5)] = 1
    return tone


def drawn(rgb: np.ndarray) -> np.ndarray:
    """A face texture with plain metal for skin and its eye and brow as tones."""
    skin = rise(rgb[..., 0] - rgb[..., 2], *Drawing.SKIN)
    bright = portrait.luma(rgb)
    # only the shading of a lid, the shadow under the cap is far wider
    around = ndimage.gaussian_filter(bright, rgb.shape[0] / 12, mode="nearest")
    lid = (bright / around.clip(0.05)).clip(Drawing.LID, 1)
    return skin * lid + (1 - skin) * eye_tones(rgb)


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
        elif number in metal.face:
            level = drawn(look[..., :3] / 255)
            colors[number] = np.repeat(level[..., None], 3, -1)
        elif number in metal.hair:
            colors[number] = np.full((height, width, 3), Drawing.HAIR)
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


def swell(shape: np.ndarray, crease: np.ndarray) -> np.ndarray:
    """A flat shape as a soft pillow, down at its outline and at every crease,
    as the way each of its pixels faces."""
    count = int(shape.sum())
    index = np.full(shape.shape, -1)
    index[shape] = np.arange(count)
    pairs = [
        np.stack([first.ravel(), second.ravel()])
        for first, second in ((index[:-1], index[1:]), (index[:, :-1], index[:, 1:]))
    ]
    pairs = np.concatenate(pairs, 1)
    pairs = pairs[:, (pairs >= 0).all(0)]
    pairs = np.concatenate([pairs, pairs[::-1]], 1)
    links = sparse.csc_matrix((np.ones(pairs.shape[1]), pairs), (count, count))
    # the edge of the picture cuts a shape off, it does not end there
    sides = ndimage.convolve(np.ones(shape.shape), CROSS, mode="constant")
    system = sparse.diags(sides[shape] + crease[shape], format="csc") - links
    level = np.zeros(shape.shape)
    # a round part of any size comes out as half a ball
    level[shape] = np.sqrt(linalg.spsolve(system, np.full(count, 4.0)).clip(0))
    level = soft(level, shape, float(np.clip(Art.SWELL * count**0.5, *Art.SWELL_ENDS)))
    down, right = np.gradient(level)
    facing = np.dstack([-right, down, np.full(shape.shape, Art.DEPTH)])[shape]
    return facing / np.linalg.norm(facing, axis=-1, keepdims=True)


def soft(value: np.ndarray, shape: np.ndarray, reach: float) -> np.ndarray:
    """A blur that takes nothing in from outside the shape."""
    total = ndimage.gaussian_filter(value * shape, reach)
    weight = ndimage.gaussian_filter(shape.astype(float), reach)
    return np.where(weight > 0.05, total / weight.clip(1e-3), 0)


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


def creases(rgb: np.ndarray) -> np.ndarray:
    """Where two colors of the art meet, the surface dips."""
    calm = ndimage.gaussian_filter(
        ndimage.median_filter(rgb, (3, 3, 1)), (Art.CALM, Art.CALM, 0)
    )
    steps = np.sqrt(sum((np.gradient(calm, axis=axis) ** 2).sum(-1) for axis in (0, 1)))
    return Art.CREASE * (steps / Art.EDGE - 1).clip(0) ** 2


def tidied(shapes: np.ndarray, first_solid: int, solid: np.ndarray) -> np.ndarray:
    """Shape numbers without scraps and slivers, which a part leaves around the
    solids cut out of it. They join the shape beside them."""
    box = np.ones((3, 3), bool)
    stray = np.zeros(shapes.shape, bool)
    for number in np.unique(shapes[(shapes >= 0) & (shapes < first_solid)]):
        part = shapes == number
        # the picture's edge cuts a part off, it is no border of it
        wide = np.pad(part, 2, mode="edge")
        core = ndimage.binary_opening(wide, box)[2:-2, 2:-2] & part
        pieces, count = ndimage.label(core)
        sizes = ndimage.sum(core, pieces, range(count + 1))
        stray |= part & ~(core & (sizes[pieces] >= Art.SCRAP))
    nearest = ndimage.distance_transform_edt(
        stray | ~solid, return_distances=False, return_indices=True
    )
    return np.where(stray, shapes[tuple(nearest)], shapes)


def spread(value: np.ndarray, sample: np.ndarray, least: float) -> np.ndarray:
    """A value from -1 in the sample's shadow over its middle to 1 in its light."""
    low, middle, high = np.percentile(sample, Art.SPREAD)
    span = np.where(value < middle, middle - low, high - middle)
    return ((value - middle) / span.clip(least)).clip(-1.3, 1.1)


def lit(light: np.ndarray, shape: np.ndarray, look: Look, crease) -> np.ndarray:
    """One shape in HAL's light, with the highlights of polished metal."""
    core = ndimage.binary_erosion(shape)
    sample = light[core if core.sum() > Art.SCRAP else shape]
    value = spread(light[shape], sample, 0.05)
    facing = swell(shape, crease)
    key, bounce = facing @ np.array(Light.KEY), facing @ np.array(Light.BOUNCE)
    if look.round:
        value = spread(key, key, 0.05)
    large = crease.any() and shape.sum() > Art.LARGE
    if large:
        _, middle, high = np.percentile(sample, Art.SPREAD)
        flat = 1 - min((high - middle) / Art.FLAT_STEP, 1)
        share = Art.SHAPE + Art.FLAT_SHAPE * flat
        value = value * (1 - share) + spread(key, key, 0.05) * share * 1.2
        value = value.clip(-1.3, 1.1)
    # shadows run deeper than lights rise
    tone = look.tone * np.exp(
        look.contrast * np.where(value < 0, 1.15 * value, 0.6 * value)
    )
    start, full, end, depth = Light.GROUND
    down = -facing[:, 1]
    tone *= 1 - depth * look.gloss * rise(down, start, full) * (
        1 - rise(down, full, end)
    )
    glow, hot, back = (
        strength * rise(toward, low, high)
        for toward, (low, high, strength) in (
            (key, Light.GLOW),
            (key, Light.HOT),
            (bounce, Light.RETURN),
        )
    )
    shine = (glow + hot) * (1.15 + value).clip(0.1, 1) + back
    tone += (1 - tone) * (look.gloss * shine).clip(0, 1)
    if large:
        low, high, strength = Light.GLINT
        tone += (1 - tone) * (strength * look.gloss * rise(value, low, high)).clip(0, 1)
    return tone


def gazing(rgb: np.ndarray, eyes: np.ndarray, small: dict) -> np.ndarray:
    """HAL's own eyes in the metal, so he still looks somewhere. One that is only
    a few pixels large is drawn anew from the outlines in small."""
    tone = eye_tones(rgb)
    pieces, count = ndimage.label(eyes)
    for number in range(1, count + 1):
        eye = pieces == number
        if (eye & small["iris"]).any():
            tone[eye] = Eye.WHITE
            for name, level in (("iris", Eye.RING), ("pupil", Eye.PUPIL), ("glint", 1)):
                tone[eye & small[name]] = level
            continue
        pupil = eye & (tone < Eye.IRIS / 3)
        glint = eye & (tone == 1)
        if pupil.sum() < Eye.PUPIL_LEAST or glint.sum() >= Eye.GLINT_LEAST:
            continue
        ys, xs = np.nonzero(pupil)
        x = int(np.percentile(xs, Eye.GLINT_PLACE[0]))
        y = int(np.percentile(ys, Eye.GLINT_PLACE[1]))
        tone[y : y + Eye.GLINT, x : x + Eye.GLINT] = 1
    for number in range(1, count + 1):
        covered = eye = pieces == number
        # a small eye has no room for the whole shadow
        rows = int(np.ptp(np.nonzero(eye)[0])) // Eye.LID_ROWS
        for row, depth in enumerate(Eye.LID[:rows], 1):
            below = np.roll(eye, row, 0)
            tone[covered & ~below] *= 1 - depth
            covered = covered & below
    return tone


def borders(shapes: np.ndarray) -> np.ndarray:
    """Pixels next to another shape. The picture's empty ones do not count."""
    solid = shapes >= 0
    low = ndimage.minimum_filter(np.where(solid, shapes, shapes.max() + 1), 3)
    return solid & (low != ndimage.maximum_filter(shapes, 3))


def own_light(light: np.ndarray, shapes: np.ndarray) -> np.ndarray:
    """HAL blended the pixels between two colors, so a border pixel holds half of
    its neighbor. It takes the light of the closest pixel inside its shape."""
    edge = borders(shapes)
    out = light.copy()
    for number in np.unique(shapes[shapes >= 0]):
        shape = shapes == number
        inside = shape & ~edge
        if inside.any():
            nearest = ndimage.distance_transform_edt(
                ~inside, return_distances=False, return_indices=True
            )
            rim = shape & edge
            out[rim] = light[tuple(nearest)][rim]
    return out


def unspecked(tone: np.ndarray, solid: np.ndarray, keep: np.ndarray) -> np.ndarray:
    """No pixel is lighter or darker than everything around it."""
    low = ndimage.minimum_filter(np.where(solid, tone, np.inf), footprint=AROUND)
    high = ndimage.maximum_filter(np.where(solid, tone, -np.inf), footprint=AROUND)
    return np.where(solid & ~keep & (low <= high), tone.clip(low, high), tone)


def paint_portrait(
    arts: list, names: list, labels: np.ndarray, masks: dict, metal: Metal
) -> np.ndarray:
    """The vanilla portrait as if cast in the metal. Each shape keeps HAL's own
    light on one shared gray and gets the highlights its relief would catch."""
    solid = portrait.figure(arts[0])
    first = len(names)
    letter = (labels == names.index("letter")) & ndimage.binary_dilation(masks["disc"])
    small = {name: masks[name] for name in SMALL_EYE}
    masks = {name: masks[name] & solid for name in SOLIDS}
    hole = ndimage.binary_dilation(masks["eyes"] | masks["brows"])
    # these outlines are drawn wide, the art tells brow and brim from lit skin
    dark = portrait.luma(arts[0][..., :3] / 255) < portrait.FILL_LUMA
    masks["brows"] &= dark
    rgb = arts[0][..., :3] / 255
    skin = rise(rgb[..., 0] - rgb[..., 2], *Drawing.SKIN) > 0.5
    pieces, _ = ndimage.label(masks["eyes"])
    redrawn = np.isin(pieces, np.unique(pieces[small["iris"] & masks["eyes"]]))
    masks["eyes"] &= redrawn | ~skin
    # the shaded underside of a brim belongs to it
    under = masks["brim"].copy()
    for row in range(1, 4):
        under |= np.roll(masks["brim"], row, 0) & dark
    masks["brim"] = under & (labels == names.index("cap"))
    shapes = np.where(letter, first, labels)
    for number, name in enumerate(SOLIDS, first):
        shapes[masks[name]] = number
    shapes = tidied(np.where(solid, shapes, -1), first, solid)

    gray = np.full((1, 3), Art.TONE)
    parts = {number: gray for number in np.unique(labels[labels >= 0])}
    even = portrait.closed(portrait.paint(arts, labels, parts), hole, arts[0])
    light = own_light(portrait.luma(even[..., :3] / 255), shapes)
    light = polish(light, solid)
    crease = creases(portrait.closed(arts[0], hole)[..., :3] / 255)
    looks = [PARTS.get(name, Look()) for name in names] + list(SOLIDS.values())
    tone = np.zeros(solid.shape)
    for number in np.unique(shapes[shapes >= 0]):
        shape = shapes == number
        grainy = number < first and names[number] in Art.GRAINY
        pieces, count = ndimage.label(shape, np.ones((3, 3)))
        for piece in (pieces == index for index in range(1, count + 1)):
            source = soft(light, piece, Art.GRAIN) if grainy else light
            bent = crease if number < first else np.zeros(solid.shape)
            tone[piece] = lit(source, piece, looks[number], bent)
    # between and around the eyes folds and grain of the skin look like wrinkles
    face = np.isin(shapes, [names.index(name) for name in FACE if name in names])
    share = ndimage.gaussian_filter(hole.astype(float), Art.BROW_REACH)
    share = rise(share, 0.0, Art.BROW_FULL) * face
    tone += (soft(tone, face, Art.BROW) - tone) * share
    eyes = shapes == first + list(SOLIDS).index("eyes")
    tone = np.where(eyes, gazing(rgb, eyes, small), tone)
    blended = borders(shapes) & ~eyes
    tone = np.where(blended, soft(tone, solid, Art.BLEND), tone)
    for number, look in enumerate(SOLIDS.values(), first):
        reach, depth = look.line
        shape = shapes == number
        # the corners of a slanted border too, or its line comes out dotted
        ring = ndimage.binary_dilation(shape, np.ones((3, 3))) & ~shape
        near = ndimage.gaussian_filter(ring.astype(float), reach)
        # a shape in front keeps its own light
        behind = (shapes >= 0) & (shapes < number)
        tone = np.where(behind, tone * (1 - depth * near), tone)
    cut = ndimage.gaussian_filter(letter.astype(float), Art.CUT)
    tone += (Art.LETTER - tone) * rise(cut, 0.15, 0.65)
    tone = unspecked(tone, solid, eyes)
    out = drained(arts[0])
    color = portrait.ramp_colors(tone[solid].clip(0, 1), metal.ramp)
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
