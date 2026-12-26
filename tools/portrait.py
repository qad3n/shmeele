"""Redraw a vanilla portrait part by part.

HAL drew every costume of a character in one pose, so its portraits line up
pixel for pixel and a pixel's colors across all of them tell its part. Strokes
in skins/parts/<character>.toml name the parts, segment grows them over the
picture, and paint gives each part one color under the light, folds and dither
of the vanilla costume closest to it.

    glove = [[52, 30, 60, 44], [110, 150]]
"""

import heapq
import tomllib
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage, sparse
from scipy.sparse import linalg
from scipy.spatial import cKDTree

LUMA = np.array([0.299, 0.587, 0.114])
# a part border is a change of color, shading inside a part a change of brightness
LUMA_WEIGHT = 0.45
STEP_COST = 1e-4
# weight of a pixel's color against the nearest stroke color of a part
LIKENESS = 0.6
# alpha from which a pixel is the figure, below it is the drop shadow or its rim
FIGURE_ALPHA = 200
RIM_LUMA = 0.08
# a hole is filled from pixels brighter than this
FILL_LUMA = 0.25
SHADE_ENDS = (0.5, 99.5)
RANK_SHARE = 0.4
SHADE_BINS = 64
SHADE_BLUR = 5
# a part with less brightness range than this has no shading, only noise
FLAT = 0.03
# pixels this far from another part hold its color unmixed
PURE_REACH = 1
MIX_REACH = 3
MIX_LEAST = 3
DEPTH_FLOOR = 0.12
DEPTH_TOP = 1.2
KEEP = "keep"
# golden ratio, so neighbors in the list land far apart on the color wheel
MAP_STEP = 0.618
# a part's own color is the middle of its brightness, clear of folds and glints
MIDDLE = (35, 65)
# keeps the ratio of two near black pixels from blowing up
LIGHT_FLOOR = 0.06
GRAY = 0.15
# share of the light above a full color that turns white on plain cloth
CLOTH_GLINT = 0.4
# percentile of a part's light its folds reach, glints lie above it
LIT_SHARE = 90
LIT_ROOM = 1.15
# a border blend is pulled toward its nearer part, so two strong colors do not
# meet in a third one
MIX_SHARPEN = 2.0
# costumes of one pose share this much of their outline
POSE_MATCH = 0.995
INTERIOR_DEPTHS = (2, 1)
INTERIOR_LEAST = 60


def luma(rgb: np.ndarray) -> np.ndarray:
    return rgb @ LUMA


def load_strokes(path: Path) -> dict:
    return tomllib.loads(path.read_text(encoding="utf-8"))


def aligned(arts: list, base: int) -> list:
    """The base costume's portrait first, then every one drawn in its pose. One
    with a hat of its own cannot tell parts apart here."""
    outline = arts[base][..., 3]
    others = [
        art
        for index, art in enumerate(arts)
        if index != base and (art[..., 3] == outline).mean() > POSE_MATCH
    ]
    return [arts[base], *others]


def stroke_pixels(stroke: list) -> list:
    points = list(zip(stroke[::2], stroke[1::2]))
    found = [points[0]]
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        steps = max(abs(x1 - x0), abs(y1 - y0), 1)
        found += [
            (round(x0 + (x1 - x0) * i / steps), round(y0 + (y1 - y0) * i / steps))
            for i in range(1, steps + 1)
        ]
    return found


def figure(art: np.ndarray) -> np.ndarray:
    """The drawn pixels, without the black drop shadow under them."""
    drawn = (art[..., 3] > 0) & (luma(art[..., :3] / 255) > RIM_LUMA)
    return (art[..., 3] >= FIGURE_ALPHA) | drawn


def load_eyes(path: Path, code: str) -> dict:
    """The brows and eyes of a character, as portrait outlines and stock boxes."""
    return tomllib.loads(path.read_text(encoding="utf-8")).get(code, {})


def outlined(shape: tuple, outlines: list) -> np.ndarray:
    """The pixels inside outlines and on them."""
    canvas = Image.new("1", shape[::-1])
    for outline in outlines:
        ImageDraw.Draw(canvas).polygon(outline, fill=1, outline=1)
    return np.array(canvas)


def closed(art: np.ndarray, hole: np.ndarray, vanilla: np.ndarray = None) -> np.ndarray:
    """The picture with a hole filled by the smoothest skin that meets its rim,
    never by hair or a shaded brim, which the vanilla art tells apart."""
    look = art if vanilla is None else vanilla
    ground = figure(look) & ~hole & (luma(look[..., :3] / 255) > FILL_LUMA)
    count = int(hole.sum())
    index = np.full(hole.shape, -1)
    index[hole] = np.arange(count)
    ys, xs = np.nonzero(hole)
    rows, columns = [], []
    # a pixel with no skin next to it still leans on the hole around it
    degree, known = np.full(count, 1e-6), np.zeros((count, 3))
    for down, right in ((0, 1), (1, 0), (0, -1), (-1, 0)):
        y = (ys + down).clip(0, hole.shape[0] - 1)
        x = (xs + right).clip(0, hole.shape[1] - 1)
        rim, inner = ground[y, x], hole[y, x]
        known[rim] += art[y[rim], x[rim], :3]
        degree += rim | inner
        rows.append(np.nonzero(inner)[0])
        columns.append(index[y[inner], x[inner]])
    spots = (np.concatenate(rows), np.concatenate(columns))
    links = sparse.csc_matrix((np.ones(len(spots[0])), spots), (count, count))
    system = sparse.diags(degree, format="csc") - links
    out = art.copy()
    out[hole, :3] = np.rint(linalg.spsolve(system, known)).clip(0, 255)
    return out


def features(arts: list) -> np.ndarray:
    planes = []
    for art in arts:
        rgb = ndimage.median_filter(art[..., :3] / 255, (3, 3, 1)) * 0.5
        rgb += art[..., :3] / 255 * 0.5
        bright = luma(rgb)[..., None]
        planes += [bright * LUMA_WEIGHT, rgb - bright]
    return np.concatenate(planes, -1) / np.sqrt(len(arts))


def unlikeness(look: np.ndarray, lines: list, solid: np.ndarray) -> np.ndarray:
    """How far each pixel's color is from the closest color under a stroke."""
    height, width = solid.shape
    spots = {spot for line in lines for spot in stroke_pixels(line)}
    seeds = [
        look[y, x]
        for x, y in spots
        if 0 <= x < width and 0 <= y < height and solid[y, x]
    ]
    if not seeds:
        return np.zeros(solid.shape)
    near, _ = cKDTree(np.array(seeds)).query(look)
    return near**2


def segment(arts: list, strokes: dict) -> np.ndarray:
    """The part number of each pixel in strokes order, -1 off the figure. Every
    pixel joins the stroke it reaches over the smallest color steps."""
    solid = figure(arts[0])
    height, width = solid.shape
    look = features(arts)
    cost = np.full(solid.shape, np.inf)
    labels = np.full(solid.shape, -1)
    queue = []
    alien = [unlikeness(look, lines, solid) for lines in strokes.values()]
    for number, lines in enumerate(strokes.values()):
        for line in lines:
            for x, y in stroke_pixels(line):
                if 0 <= x < width and 0 <= y < height and solid[y, x]:
                    cost[y, x] = 0
                    labels[y, x] = number
                    queue.append((0.0, y, x))
    heapq.heapify(queue)
    around = [(0, 1), (1, 0), (0, -1), (-1, 0)]
    while queue:
        spent, y, x = heapq.heappop(queue)
        if spent > cost[y, x]:
            continue
        for down, right in around:
            row, column = y + down, x + right
            if not (0 <= row < height and 0 <= column < width):
                continue
            if not solid[row, column]:
                continue
            gap = look[row, column] - look[y, x]
            total = spent + float(gap @ gap) + STEP_COST
            total += LIKENESS * alien[labels[y, x]][row, column]
            if total < cost[row, column]:
                cost[row, column] = total
                labels[row, column] = labels[y, x]
                heapq.heappush(queue, (total, row, column))
    return labels


def shade(arts: list, part: np.ndarray) -> np.ndarray:
    """Brightness of a part's pixels from 0 to 1, read from every costume at
    once: the direction their brightness shares, so a costume that is nearly
    black there adds little and the dither of single ones averages out."""
    bright = np.stack([luma(art[part][:, :3] / 255) for art in arts], -1)
    centered = bright - bright.mean(0)
    _, _, axes = np.linalg.svd(centered, full_matrices=False)
    axis = axes[0] * np.sign(axes[0].sum() or 1)
    value = centered @ axis
    low, high = np.percentile(value, SHADE_ENDS)
    if high - low < FLAT:
        return np.ones(len(value))
    value = ((value - low) / (high - low)).clip(0, 1)
    # a part that is mostly one brightness keeps its folds once ranks weigh in
    count, edges = np.histogram(value, SHADE_BINS, (0, 1))
    count = ndimage.gaussian_filter1d(count.astype(float), SHADE_BLUR)
    rank = np.interp(value, edges, np.append(0, count.cumsum()) / count.sum())
    return value * (1 - RANK_SHARE) + rank * RANK_SHARE


def ramp_colors(value: np.ndarray, ramp: np.ndarray) -> np.ndarray:
    stops = np.linspace(0, 1, len(ramp))
    return np.stack([np.interp(value, stops, ramp[:, c]) for c in range(3)], -1)


def middle(rgb: np.ndarray) -> np.ndarray:
    """The color of a part's pixels between its shadows and its highlights."""
    bright = luma(rgb)
    low, high = np.percentile(bright, MIDDLE)
    return np.median(rgb[(bright >= low) & (bright <= high)], 0)


def tint(arts: list, part: np.ndarray, color: np.ndarray) -> np.ndarray:
    """A part's pixels in one color, lit pixel for pixel like the vanilla costume
    whose part is closest to it in brightness. A brighter part shows less
    contrast, the way HAL's own light costumes do next to dark ones."""
    looks = [art[part][:, :3] / 255 for art in arts]
    middles = [middle(look) for look in looks]
    levels = np.array([float(luma(look)) + LIGHT_FLOOR for look in middles])
    target = float(luma(color)) + LIGHT_FLOOR
    nearest = int(np.argmin(np.abs(np.log(levels / target))))
    look, level = looks[nearest], levels[nearest]
    ratio = (luma(look) + LIGHT_FLOOR) / level
    ratio = ratio ** min(np.sqrt(level / target), 1)
    # a few rim pixels far above the rest would turn into white specks
    ratio = ratio.clip(None, np.percentile(ratio, SHADE_ENDS[1]))
    # a nearly full color leaves its lit folds no room, so it steps down for them
    top = max(np.percentile(ratio, LIT_SHARE), 1)
    full = (1 + LIGHT_FLOOR) / min(top, LIT_ROOM) - LIGHT_FLOOR
    color = color * min(full / max(color.max(), 1 / 255), 1)
    target = float(luma(color)) + LIGHT_FLOOR
    room = (1 + LIGHT_FLOOR) / (color.max() + LIGHT_FLOOR)
    if top > room:
        ratio = np.where(ratio > 1, ratio ** (np.log(room) / np.log(top)), ratio)
    bright = target * ratio
    # stops at the first full channel, past it the color would change its hue
    gain = ratio.clip(0, room)
    lit = ((color + LIGHT_FLOOR) * gain[:, None] - LIGHT_FLOOR).clip(0, 1)
    missing = (bright - LIGHT_FLOOR - luma(lit)).clip(0, 1)
    return lit + (1 - lit) * (missing * glints(look, middles[nearest]))[:, None]


def glints(look: np.ndarray, own: np.ndarray) -> np.ndarray:
    """How far each pixel lost the part's own color to white light. A gray part
    cannot tell, so it counts as cloth."""
    if saturation(own) < GRAY:
        return np.full(len(look), CLOTH_GLINT)
    return (1 - saturation(look) / saturation(own)).clip(CLOTH_GLINT, 1)


def saturation(rgb: np.ndarray) -> np.ndarray:
    return 1 - rgb.min(-1) / rgb.max(-1).clip(1 / 255)


def paint(arts: list, labels: np.ndarray, ramps: dict) -> np.ndarray:
    """The first portrait with every part number in ramps drawn in its color, or
    along its colors from dark to light where it has several."""
    old = arts[0][..., :3] / 255
    new = old.copy()
    for number, ramp in ramps.items():
        part = labels == number
        if not part.any():
            continue
        if len(ramp) == 1:
            new[part] = tint(arts, part, ramp[0])
        else:
            new[part] = ramp_colors(shade(arts, part), ramp)
    new = unmix(arts, old, new, labels, ramps)
    out = arts[0].copy()
    out[..., :3] = np.rint(new * 255).clip(0, 255)
    return out


def holders(pure: np.ndarray, part: np.ndarray) -> np.ndarray:
    """The pixels that show a part's own color. A thin part has no inside, so
    all of it stands in."""
    inside = pure & part
    return inside if inside.sum() >= MIX_LEAST else part


def unmix(
    arts: list, old: np.ndarray, new: np.ndarray, labels: np.ndarray, ramps: dict
) -> np.ndarray:
    """A pixel on the border of two parts is a blend of both. Its share of each
    is solved from all costumes and the blend redone with the new colors, so no
    old color stays on an outline."""
    look = np.concatenate([art[..., :3] / 255 for art in arts], -1)
    size = 2 * PURE_REACH + 1
    low = ndimage.minimum_filter(labels, size)
    high = ndimage.maximum_filter(labels, size)
    pure = (low == high) & (labels >= 0)
    mixed = np.zeros(labels.shape, bool)
    for number in np.unique(labels[labels >= 0]):
        near = ndimage.binary_dilation(labels == number, np.ones((size, size)))
        mixed |= near & (labels != number) & (labels >= 0)
    out = new.copy()
    for y, x in np.argwhere(mixed):
        window = (
            slice(max(y - MIX_REACH, 0), y + MIX_REACH + 1),
            slice(max(x - MIX_REACH, 0), x + MIX_REACH + 1),
        )
        beside = labels[max(y - 1, 0) : y + 2, max(x - 1, 0) : x + 2]
        own = labels[y, x]
        others = [n for n in np.unique(beside) if n >= 0 and n != own]
        if own not in ramps and not any(n in ramps for n in others):
            continue
        best = None
        mine = holders(pure[window], labels[window] == own)
        for other in others:
            theirs = holders(pure[window], labels[window] == other)
            a, b = look[window][mine].mean(0), look[window][theirs].mean(0)
            span = a - b
            share = float(
                np.clip((look[y, x] - b) @ span / max(span @ span, 1e-6), 0, 1)
            )
            miss = np.abs(look[y, x] - (b + span * share)).mean()
            if best is None or miss < best[0]:
                best = miss, share, mine, theirs
        if best is None or best[1] > 0.95:
            continue
        _, share, mine, theirs = best
        crisp = float(np.clip((share - 0.5) * MIX_SHARPEN + 0.5, 0, 1))
        before = old[window][mine].mean(0) * share + old[window][theirs].mean(0) * (
            1 - share
        )
        after = new[window][mine].mean(0) * crisp + new[window][theirs].mean(0) * (
            1 - crisp
        )
        # an outline is darker than both parts and stays that much darker
        depth = (luma(old[y, x]) + DEPTH_FLOOR) / (luma(before) + DEPTH_FLOOR)
        out[y, x] = after * min(depth, DEPTH_TOP)
    return out.clip(0, 1)


def part_color(number: int, name: str) -> np.ndarray:
    """A color of its own for each part on the map, gray for one that stays."""
    if name == KEEP:
        return np.full(3, 115.0)
    hue = number * MAP_STEP % 1 * 6
    wheel = [abs(hue - 3) - 1, 2 - abs(hue - 2), 2 - abs(hue - 4)]
    return 60 + np.clip(wheel, 0, 1) * 195 * (1 - 0.35 * (number % 2))


def overlay(art: np.ndarray, labels: np.ndarray, names: list) -> np.ndarray:
    light = 0.35 + 0.65 * luma(art[..., :3] / 255)
    out = np.zeros(art.shape[:2] + (3,), np.uint8)
    for number, name in enumerate(names):
        mask = labels == number
        out[mask] = part_color(number, name) * light[mask][:, None]
    return out


def interior(part: np.ndarray) -> np.ndarray:
    """The part without its border, as deep as leaves enough pixels to read."""
    for depth in INTERIOR_DEPTHS:
        core = ndimage.binary_erosion(part, iterations=depth)
        if core.sum() >= INTERIOR_LEAST:
            return core
    return part


def measure(labels: np.ndarray, number: int, art: np.ndarray) -> np.ndarray:
    """The color a part wears on another drawing of the same pose."""
    core = interior(labels == number) & (art[..., 3] >= FIGURE_ALPHA)
    return middle(art[core][:, :3] / 255)
