"""Paint a costume as a window into space, for recipes with a [cosmos] table.

Every texel of the vanilla costume gets a color from its place on the model, not
from its place in the texture, so the nebula and the stars run on over texture
seams. Only pixels are repainted: the textures keep their size and format and the
model is never touched. Both halves of the body share textures, so space is
folded at x = 0 and a star on one arm sits on the other arm too.

The painted stars are the dim far ones. The bright ones are a tile of their own,
drift.png in the pack, that costumepack.py puts over the model at install: it hangs
in the world, so the stars slide over the body as it moves.

    [cosmos]
    ramp = ["#120e6e", "#2420a8", "#3b3fe0"]
    line = "#7f8cff"
    low = [29, 30, 31]
    outline = [14]
    plain = [9]
    reflection = [3]
    specular = [24]
    portrait_glints = [[108, 40, 9]]
    stock_glints = [[13, 5, 3]]
"""

from dataclasses import dataclass

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

import costumepack
import portrait
from costumepack import Archive, PackError, TextureFormat

# the extra texture of the installed copy
LAYER = costumepack.DRIFT_NAME
WHITE = np.ones(3)
LUMA = portrait.LUMA


class Nebula:
    WAVES = 24
    # radians per unit, Mario stands about 14 units tall
    PITCH = (0.5, 2.2)
    CONTRAST = 0.3
    # the art is flat, this many pixels stand for one unit
    ART_UNIT = 12.0


class Stars:
    CELL = 0.05
    SPACING = 0.42
    RADIUS = (0.035, 0.1)
    # most stars are small and dim, a high power keeps the big ones rare
    RARITY = 4.0
    GLOW = (0.45, 1.0)
    # the painted ones are far away
    FAR = 0.4
    HALO = 0.35
    # a star smaller than this many texels would vanish between them
    TEXELS = 0.6
    REACH = 4.0
    # units one texel may cover before a star on it smears over the polygon
    SMEAR = 0.3


class Glint:
    CORE = 0.12
    ARM = 0.05
    FADE = 0.3
    HALO = 0.35
    HALO_GLOW = 0.45


class Tile:
    SIZE = 128
    SPACING = 6.5
    RADIUS = (0.55, 1.2)
    GLINTS = 7
    GLINT_SPACING = 40.0
    GLINT_SIZE = (12.0, 26.0)
    # brightness of the haze between the stars
    HAZE = 0.1


class Line:
    REACH = 0.09
    NEIGHBORS = 24
    LOW, HIGH = 0.05, 0.22
    STRENGTH = 0.55
    # color step an outlined part is set apart by
    APART = 0.5


class Art:
    SMOOTH = 7.0
    FOLDS = 0.55
    RIM = 3.0
    RIM_GLOW = 0.4
    SPACING = 9.0
    RADIUS = (0.45, 0.9)
    STOCK_STARS = 4
    TINGE = 0.03


@dataclass
class Cosmos:
    ramp: np.ndarray
    line: np.ndarray
    # material color, white lets the paint glow where the vanilla gray dims it
    material: np.ndarray
    low: frozenset
    outline: frozenset
    # textures whose drawing leaves no lines, like the eyes
    plain: frozenset
    reflection: frozenset
    specular: frozenset
    portrait_glints: list
    stock_glints: list
    seed: int


@dataclass
class Patch:
    """The texels of one texture on the model, a texel may show in many places."""

    texel: np.ndarray
    point: np.ndarray
    size: float
    # texels some polygon stretches so far that they stay free of stars
    smeared: np.ndarray


def load(data: dict, color) -> Cosmos:
    return Cosmos(
        np.stack([color(text) for text in data["ramp"]]),
        color(data["line"]),
        color(data.get("material", "#ffffff")),
        frozenset(data.get("low", [])),
        frozenset(data.get("outline", [])),
        frozenset(data.get("plain", [])),
        frozenset(data.get("reflection", [])),
        frozenset(data.get("specular", [])),
        data.get("portrait_glints", []),
        data.get("stock_glints", []),
        int(data.get("seed", 1)),
    )


def fold(points: np.ndarray) -> np.ndarray:
    return np.concatenate([np.abs(points[:, :1]), points[:, 1:]], 1)


def nebula(points: np.ndarray, seed: int) -> np.ndarray:
    """Smooth clouds from 0 to 1, a sum of plane waves has no seams."""
    random = np.random.default_rng(seed)
    axes = random.normal(size=(Nebula.WAVES, points.shape[1]))
    axes /= np.linalg.norm(axes, axis=1, keepdims=True)
    pitch = np.geomspace(*Nebula.PITCH, Nebula.WAVES)
    phase = random.uniform(0, 2 * np.pi, Nebula.WAVES)
    share = pitch**-0.5
    waves = np.cos(points @ (axes * pitch[:, None]).T + phase) @ share
    return (0.5 + Nebula.CONTRAST * waves / np.sqrt((share**2).sum() / 2)).clip(0, 1)


def scatter(points: np.ndarray, spacing: float, random) -> np.ndarray:
    """Points picked at random that keep their distance from each other."""
    tree = cKDTree(points)
    free = np.ones(len(points), bool)
    found = []
    for index in random.permutation(len(points)):
        if free[index]:
            found.append(index)
            free[tree.query_ball_point(points[index], spacing)] = False
    return points[found]


def thin(points: np.ndarray, colors: np.ndarray, cell: float) -> tuple:
    """One mean point and color per grid cell."""
    _, owner, count = np.unique(
        np.floor(points / cell).astype(np.int64),
        axis=0,
        return_inverse=True,
        return_counts=True,
    )
    owner = owner.reshape(-1)
    mean = [
        np.stack([np.bincount(owner, plane) / count for plane in values.T], -1)
        for values in (points, colors)
    ]
    return mean[0], mean[1]


def shine(points: np.ndarray, stars: list, texel: float) -> tuple:
    """White light and blue halo the stars throw on each point."""
    light, halo = np.zeros(len(points)), np.zeros(len(points))
    tree = cKDTree(points)
    for center, radius, glow in stars:
        size = max(radius, texel * Stars.TEXELS)
        near = tree.query_ball_point(center, size * Stars.REACH)
        if not near:
            continue
        apart = ((points[near] - center) ** 2).sum(1) / size**2
        light[near] = np.maximum(light[near], glow * np.exp(-apart))
        halo[near] = np.maximum(halo[near], Stars.HALO * glow * np.exp(-apart / 4))
    return light, halo


def glint(points: np.ndarray, center: np.ndarray, size: float, texel: float) -> tuple:
    """A four pointed sparkle on a picture, one arm up and one across."""
    offset = points - center
    up = np.abs(offset[:, 1])
    across = np.sqrt(np.maximum((offset**2).sum(1) - up**2, 0))
    apart = np.sqrt((offset**2).sum(1))
    arm = max(size * Glint.ARM, texel * Stars.TEXELS)
    core = max(size * Glint.CORE, texel * Stars.TEXELS)
    fade = size * Glint.FADE
    rays = np.maximum(
        np.exp(-((across / arm) ** 2) - up / fade),
        np.exp(-((up / arm) ** 2) - across / fade),
    )
    light = np.maximum(rays, np.exp(-((apart / core) ** 2)))
    halo = Glint.HALO_GLOW * np.exp(-((apart / (size * Glint.HALO)) ** 2))
    return light, halo


def blend(base: np.ndarray, color: np.ndarray, amount: np.ndarray) -> np.ndarray:
    return base + (color - base) * amount.clip(0, 1)[:, None]


def stretch(corners: np.ndarray, coords: np.ndarray) -> np.ndarray:
    """Most units one texel covers in any direction, for every triangle."""
    edges = corners[:, 1:] - corners[:, :1]
    sides = coords[:, 1:] - coords[:, :1]
    flat = np.abs(np.linalg.det(sides)) < 1e-6
    sides = np.where(flat[:, None, None], np.eye(2), sides)
    widest = np.linalg.svd(np.linalg.inv(sides) @ edges, compute_uv=False)[:, 0]
    return np.where(flat, np.inf, widest)


def touched(coords: np.ndarray, layer: costumepack.Layer) -> np.ndarray:
    """Texels the filter reads along the edges of a triangle."""
    ends = np.roll(coords, 1, 0)
    steps = int(np.ceil(np.abs(coords - ends).max())) * 2 + 1
    share = np.linspace(0, 1, steps)[:, None, None]
    along = (coords + (ends - coords) * share).reshape(-1, 2) - 0.5
    corner = np.floor(along).astype(np.int64)
    found = []
    for right, down in ((0, 0), (0, 1), (1, 0), (1, 1)):
        x = costumepack.wrap(corner[:, 0] + right, layer.width, layer.wrap[0])
        y = costumepack.wrap(corner[:, 1] + down, layer.height, layer.wrap[1])
        found.append(y * layer.width + x)
    return np.unique(np.concatenate(found))


def patches(archive: Archive, numbers: dict) -> dict:
    """Where every texture of the costume sits on the model, by sheet number."""
    grouped = {}
    for surface in costumepack.surfaces(archive, costumepack.meshes(archive)):
        grouped.setdefault(numbers[surface.layer.image], []).append(surface)
    found = {}
    for number, group in grouped.items():
        texels, points, sizes, smeared = [], [], [], []
        for surface in group:
            layer, corners = surface.layer, surface.corners
            texel, point, _ = costumepack.texels(surface)
            texels.append(texel)
            points.append(point)
            coords = surface.coords * (layer.width, layer.height)
            size = stretch(corners, coords)
            sizes.append(size[np.isfinite(size)])
            area = np.linalg.norm(
                np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]),
                axis=1,
            )
            for index in np.nonzero((size > Stars.SMEAR) & (area > 0))[0]:
                smeared.append(touched(coords[index], layer))
                one = slice(index, index + 1)
                smeared.append(
                    costumepack.texels(
                        costumepack.Surface(
                            surface.place, layer, corners[one], surface.coords[one]
                        )
                    )[0]
                )
        found[number] = Patch(
            np.concatenate(texels),
            np.concatenate(points),
            float(np.median(np.concatenate(sizes))) if sizes else 0.0,
            np.unique(np.concatenate(smeared)) if smeared else np.zeros(0, np.int64),
        )
    return found


class Body:
    """The vanilla colors on the model, to find where two of them meet. Low
    names the textures of the low poly model, outline the parts to set apart
    from a neighbor in the same color."""

    def __init__(self, found: dict, pictures: dict, low: frozenset, outline: frozenset):
        self.pictures = pictures
        self.low = low
        self.outline = outline
        self.patches = {number: p for number, p in found.items() if len(p.texel)}
        self.clouds = {kind: self.cloud(kind, pictures) for kind in (False, True)}

    def cloud(self, low: bool, pictures: dict) -> tuple:
        """Vanilla colors over one version of the model, the high or the low
        poly one, to read the borders of its parts from."""
        points, colors = [np.zeros((0, 3))], [np.zeros((0, 3))]
        for number, patch in self.patches.items():
            if (number in self.low) != low:
                continue
            color = pictures[number].reshape(-1, 4)[patch.texel, :3] / 255
            if number in self.outline:
                color = color + Line.APART
            points.append(patch.point)
            colors.append(color)
        return thin(np.concatenate(points), np.concatenate(colors), Stars.CELL)

    def lines(self, number: int, picture: np.ndarray) -> np.ndarray:
        """How close each point is to a border between two vanilla colors, with
        this picture in place of the texture's own."""
        points, colors = self.clouds[number in self.low]
        if picture is not self.pictures[number]:
            swapped = {**self.pictures, number: picture}
            points, colors = self.cloud(number in self.low, swapped)
        patch = self.patches[number]
        reach = max(Line.REACH, patch.size)
        count = min(Line.NEIGHBORS, len(points))
        apart, index = cKDTree(points).query(
            patch.point, k=count, distance_upper_bound=reach
        )
        known = np.isfinite(apart)
        share = known / np.maximum(known.sum(1), 1)[:, None]
        near = colors[np.where(known, index, 0)]
        mean = (near * share[..., None]).sum(1)
        spread = (((near - mean[:, None]) ** 2).sum(-1) * share).sum(1) ** 0.5
        return ((spread - Line.LOW) / (Line.HIGH - Line.LOW)).clip(0, 1)

    def spread(self, number: int, amount: np.ndarray) -> np.ndarray:
        """Mean per texel of an amount per point, 0 where no polygon shows it."""
        texel = self.patches[number].texel
        count = self.pictures[number][..., 0].size
        return np.bincount(texel, amount, count) / np.maximum(
            np.bincount(texel, minlength=count), 1
        )

    def fill(self, number: int, color: np.ndarray) -> np.ndarray:
        """Colors per texel as a picture. Texels no polygon shows take the
        nearest one that is seen, so no old color bleeds in at a seam."""
        shape = self.pictures[number].shape[:2]
        seen = np.bincount(self.patches[number].texel, minlength=len(color))
        hidden = (seen == 0).reshape(shape)
        _, nearest = ndimage.distance_transform_edt(hidden, return_indices=True)
        return color.reshape(*shape, -1)[nearest[0], nearest[1]]


class Painter(Body):
    def __init__(self, cosmos: Cosmos, found: dict, pictures: dict):
        flat = cosmos.specular | cosmos.reflection
        placed = {number: p for number, p in found.items() if number not in flat}
        super().__init__(placed, pictures, cosmos.low, cosmos.outline)
        self.cosmos = cosmos
        self.random = np.random.default_rng(cosmos.seed)
        self.stars = self.scattered()
        self.shines = {}

    def scattered(self) -> list:
        """Stars spread evenly over the model. Parts that share a texel share
        its star, so a new star clears the space around all its copies."""
        chosen = [n for n in self.patches if n not in self.low]
        points = fold(np.concatenate([self.patches[n].point for n in chosen]))
        first = np.cumsum([0] + [self.pictures[n][..., 0].size for n in chosen])
        texel = np.concatenate(
            [self.patches[n].texel + start for n, start in zip(chosen, first)]
        )
        tree = cKDTree(points)
        order = np.argsort(texel, kind="stable")
        ranked = texel[order]
        free = np.ones(len(points), bool)
        # one try per cell of space, so a dense texture draws no more stars
        _, tries = np.unique(
            np.floor(points / Stars.CELL).astype(np.int64), axis=0, return_index=True
        )
        low, high = Stars.RADIUS
        dim, bright = Stars.GLOW
        found = []
        for index in self.random.permutation(tries):
            if not free[index]:
                continue
            start, end = np.searchsorted(ranked, [texel[index], texel[index] + 1])
            for copy in thin(
                points[order[start:end]], np.zeros((end - start, 1)), Stars.SPACING
            )[0]:
                free[tree.query_ball_point(copy, Stars.SPACING)] = False
            rank = self.random.uniform() ** Stars.RARITY
            radius = low + (high - low) * rank
            found.append((points[index], radius, dim + (bright - dim) * rank**0.5))
        return found

    def lights(self, number: int, count: int) -> tuple:
        """Light and halo per texel. One shown in several places keeps every
        star that falls on it."""
        if number not in self.shines:
            patch = self.patches[number]
            point = fold(patch.point)
            light, halo = shine(point, self.stars, patch.size)
            found = []
            for amount in (light, halo):
                most = np.zeros(count)
                np.maximum.at(most, patch.texel, amount)
                most[patch.smeared] = 0
                found.append(most * Stars.FAR)
            self.shines[number] = tuple(found)
        return self.shines[number]

    def paint(self, number: int, picture: np.ndarray) -> np.ndarray:
        """The texture as colors from 0 to 1, drawn over this vanilla picture."""
        patch = self.patches[number]
        mist = self.spread(number, nebula(fold(patch.point), self.cosmos.seed))
        line = self.spread(number, self.lines(number, picture))
        light, halo = self.lights(number, picture[..., 0].size)
        color = portrait.ramp_colors(mist, self.cosmos.ramp)
        color = blend(color, self.cosmos.line, line * Line.STRENGTH)
        color = blend(blend(color, self.cosmos.line, halo), WHITE, light)
        return self.fill(number, color)


def tile(cosmos: Cosmos) -> np.ndarray:
    """The bright stars on black, to be added to the body. Its edges meet, so
    each star is drawn on the nine tiles around it too."""
    size = Tile.SIZE
    random = np.random.default_rng(cosmos.seed)
    ys, xs = np.mgrid[:size, :size]
    spots = np.stack([xs.ravel(), ys.ravel()], -1).astype(np.float64)
    shifts = [np.array([x, y]) * size for x in (-1, 0, 1) for y in (-1, 0, 1)]
    around = cKDTree(spots, boxsize=size)
    free = np.ones(len(spots), bool)
    glints, stars = [], []
    for index in random.permutation(len(spots)):
        big = len(glints) < Tile.GLINTS
        if not free[index]:
            continue
        reach = Tile.GLINT_SPACING if big else Tile.SPACING
        free[around.query_ball_point(spots[index], reach)] = False
        if big:
            glints.append((spots[index], random.uniform(*Tile.GLINT_SIZE)))
            if len(glints) == Tile.GLINTS or not free.any():
                free[:] = True
                for center, _ in glints:
                    free[around.query_ball_point(center, Tile.SPACING)] = False
            continue
        rank = random.uniform() ** Stars.RARITY
        low, high = Tile.RADIUS
        dim, bright = Stars.GLOW
        glow = dim + (bright - dim) * random.uniform()
        stars.append((spots[index], low + (high - low) * rank, glow))
    light, halo = shine(
        spots,
        [(center + s, radius, glow) for center, radius, glow in stars for s in shifts],
        0.0,
    )
    for center, length in glints:
        for shift in shifts:
            sparkle, glow = glint(spots, center + shift, length, 1.0)
            light, halo = np.maximum(light, sparkle), np.maximum(halo, glow)
    turns = spots * 2 * np.pi / size
    haze = sum(
        np.cos(turns @ random.integers(-3, 4, 2) + random.uniform(0, 2 * np.pi))
        for _ in range(Nebula.WAVES)
    )
    haze = (haze / haze.max()).clip(0, 1) * Tile.HAZE
    color = blend(np.zeros((len(spots), 3)), cosmos.line, np.maximum(halo, haze))
    color = blend(color, WHITE, light)
    rgba = np.concatenate([color, np.ones((len(spots), 1))], -1) * 255
    return np.rint(rgba).clip(0, 255).astype(np.uint8).reshape(size, size, 4)


def toned(picture: np.ndarray, ramp: np.ndarray) -> np.ndarray:
    """A texture with no place on the model, a reflection or a highlight, drawn
    by its brightness alone."""
    bright = picture[..., :3] / 255 @ LUMA
    return portrait.ramp_colors(bright.reshape(-1), ramp).reshape(*bright.shape, 3)


def pictures(archive: Archive, textures) -> tuple:
    """Every texture as pixels, and the palette of those that have one, by
    sheet number."""
    palettes = iter(textures.palettes.items())
    looks, tables = {}, {}
    for number, (image, (width, height, texture_format)) in enumerate(
        textures.images.items()
    ):
        colors = None
        if texture_format in costumepack.PALETTED:
            # face frames and their palettes come in the same order
            lut, (tlut_format, count) = next(palettes)
            colors = costumepack.palette_colors(archive.body, lut, tlut_format, count)
            tables[number] = lut, tlut_format, count
        looks[number] = costumepack.decode_texture(
            archive.body, image, texture_format, width, height, colors
        )
    return looks, tables


def write_pictures(
    textures, looks: dict, tables: dict, colors: dict, data: bytearray
) -> None:
    """Stores new colors from 0 to 1 for every texture, its alpha stays."""
    for number, (image, (_, _, texture_format)) in enumerate(textures.images.items()):
        rgba = np.concatenate(
            [np.rint(colors[number] * 255).clip(0, 255), looks[number][..., 3:]], -1
        ).astype(np.uint8)
        if number in tables:
            lut, tlut_format, count = tables[number]
            indices, table = costumepack.quantize(rgba, count, tlut_format)
            costumepack.patch(data, lut, costumepack.encode_palette(table, tlut_format))
            pixels = costumepack.tile_values(indices, texture_format)
        elif texture_format == TextureFormat.CMPR:
            pixels = costumepack.encode_cmpr(rgba)
        else:
            pixels = costumepack.encode_direct(rgba, texture_format)
        costumepack.patch(data, image, pixels)


def write_materials(
    archive: Archive, textures, plain: np.ndarray, painted: np.ndarray, data: bytearray
) -> None:
    """One material color for meshes with no texture, which show it alone, and
    one for the rest."""
    bare = {
        costumepack.material(archive, mesh.dobj)
        for mesh in costumepack.meshes(archive)
        if not mesh.layers
    }
    for material in textures.materials:
        tone = plain if material in bare else painted
        shade = bytes(np.rint(tone * 255).astype(np.uint8))
        # ambient and diffuse, each keeps its alpha
        for offset in (material, material + 4):
            costumepack.patch(data, offset, shade)


def face_frames(tables: dict, found: dict) -> dict:
    """A face frame has no mesh of its own, it shows where the first one does."""
    faces = [number for number in tables if number in found]
    return {number: faces[0] for number in tables if number not in found and faces}


def flattened(look: np.ndarray) -> np.ndarray:
    """A texture in its own middle color, only its borders to others are left."""
    return np.broadcast_to(np.median(look, (0, 1)), look.shape)


def paint_costume(archive: Archive, textures, cosmos: Cosmos, data: bytearray) -> None:
    """Writes every texture of the costume and its material colors into data."""
    looks, tables = pictures(archive, textures)
    numbers = {image: number for number, image in enumerate(textures.images)}
    found = patches(archive, numbers)
    frames = face_frames(tables, found)
    drawings = {
        number: (
            flattened(look)
            if number in cosmos.plain or frames.get(number) in cosmos.plain
            else look
        )
        for number, look in looks.items()
    }
    painter = Painter(cosmos, found, drawings)
    glare = np.stack([np.zeros(3), cosmos.ramp[-1]])
    sheen = np.concatenate([cosmos.ramp, cosmos.line[None], WHITE[None]])
    colors = {}
    for number, look in looks.items():
        if number in cosmos.specular:
            colors[number] = toned(look, glare)
        elif number in cosmos.reflection:
            colors[number] = toned(look, sheen)
        elif number in frames:
            colors[number] = painter.paint(frames[number], drawings[number])
        elif number in painter.patches:
            colors[number] = painter.paint(number, drawings[number])
        else:
            raise PackError(f"texture {number} is on no mesh, name it in reflection")
    write_pictures(textures, looks, tables, colors, data)
    write_materials(archive, textures, cosmos.ramp[0], cosmos.material, data)


def paint_art(rgba: np.ndarray, cosmos: Cosmos, kind: str) -> np.ndarray:
    """The vanilla portrait or stock icon with its own folds and outlines."""
    small = kind == "stock"
    rgb = rgba[..., :3] / 255
    # the drop shadow is black, a dark rim pixel still holds the vanilla hue
    tinged = (rgba[..., 3] > 0) & (np.ptp(rgb, axis=-1) > Art.TINGE)
    solid = portrait.figure(rgba) | tinged
    if not small:
        rgb = ndimage.median_filter(rgb, (3, 3, 1))
    ys, xs = np.nonzero(solid)
    spots = np.stack([xs, ys], -1).astype(np.float64)
    bright = rgb @ LUMA
    weight = ndimage.gaussian_filter(solid.astype(np.float64), Art.SMOOTH)
    around = ndimage.gaussian_filter(bright * solid, Art.SMOOTH) / np.maximum(
        weight, 1e-6
    )
    folds = ((bright - around) / np.maximum(around, 0.15)).clip(-1, 1)[solid]
    cloud = nebula(spots / Nebula.ART_UNIT, cosmos.seed)
    if small:
        # too few pixels for lines, his face reads by brightness alone
        color = portrait.ramp_colors(bright[solid], cosmos.ramp)
    else:
        color = portrait.ramp_colors(cloud + folds * Art.FOLDS, cosmos.ramp)
        steps = np.sqrt(
            sum(
                ndimage.sobel(rgb[..., channel], axis) ** 2
                for channel in range(3)
                for axis in (0, 1)
            )
        )
        line = ((steps[solid] / 8 - Line.LOW) / (Line.HIGH - Line.LOW)).clip(0, 1)
        color = blend(color, cosmos.line, line * Line.STRENGTH)
        depth = ndimage.distance_transform_edt(np.pad(solid, 1, mode="edge"))[
            1:-1, 1:-1
        ]
        rim = np.exp(-((depth[solid] - 1) / Art.RIM))
        color = blend(color, cosmos.line, rim * Art.RIM_GLOW)
    random = np.random.default_rng(cosmos.seed)
    stars = []
    if small:
        for index in random.choice(len(spots), Art.STOCK_STARS, replace=False):
            stars.append((spots[index], Art.RADIUS[0], random.uniform(*Stars.GLOW)))
    else:
        low, high = Art.RADIUS
        for center in scatter(spots, Art.SPACING, random):
            rank = random.uniform() ** 2
            glow = Stars.GLOW[0] + (Stars.GLOW[1] - Stars.GLOW[0]) * rank**0.5
            stars.append((center, low + (high - low) * rank, glow))
    light, halo = shine(spots, stars, 0.0)
    places = cosmos.stock_glints if small else cosmos.portrait_glints
    for x, y, size in places:
        sparkle, glow = glint(spots, np.array([x, y], np.float64), size, 1.0)
        light, halo = np.maximum(light, sparkle), np.maximum(halo, glow)
    color = blend(blend(color, cosmos.line, halo), WHITE, light)
    out = rgba.copy()
    out[solid, :3] = np.rint(color * 255).clip(0, 255)
    return out
