#!/usr/bin/env python3

"""Import custom stage packs and install them for the mod's stage select pages.

A pack lives in stages/<folder>/ with stage.toml, one stage archive, optional
icon.png, banner.png and .hps music. Build writes every pack to game/files under
names the mod owns, so no vanilla file is ever replaced.
"""

import argparse
import hashlib
import json
import re
import shutil
import struct
import sys
import tempfile
import tomllib
import unicodedata
import zipfile
import zlib
from dataclasses import dataclass, field
from pathlib import Path

import disc

ROOT = Path(__file__).resolve().parent.parent
STAGES_DIR = ROOT / "stages"
FILES_DIR = ROOT / "game" / "files"
AUDIO_DIR = FILES_DIR / "audio"
SPLITS = ROOT / "config" / "GALE01" / "splits.txt"

# names shared with src/mod/stages
LIST_FILE = "MdList.dat"
LIST_SYMBOL = "modStageList"
ART_FILE = "MnSlMod.dat"
ART_SYMBOL = "modStageArt"
NAME_SIZE = 24
# every stage shares this stage select page
PAGE_NAME = "Custom Stages"
# sort order on that page, a stage.toml group names one
GROUPS = ("Smash Series", "Other Stages")
DEFAULT_GROUP = "Other Stages"
PAGE_MAX = 8
STAGE_FILE = "GrMd{index:02d}.dat"
TRACK_FILE = "md{index:02d}_{track}.hps"
STAGE_GLOB = "GrMd[0-9][0-9].dat"
TRACK_GLOB = "md[0-9][0-9]_[0-9].hps"
STAGE_MAX = 42
TRACK_MAX = 9
FLAG_HAZARDS = 1 << 0
FLAG_RESPAWN = 1 << 1
NO_SET = -1
# ground code reads one Dream Land callback row per archive set, it has 9
GENERIC_SETS = 9
# MdList keeps one collision bit per created set in a byte
COLLISION_SETS = 8
GENERIC_BASE = "Op"
# a base init the mod can wrap to draw one set as the backdrop
SKY_BASE = "TSk"

ICON_SIZE = (64, 56)
BANNER_SIZE = (224, 56)
GX_I4 = 0
GX_RGB5A3 = 5

# archive code, StKind, decomp source file, label
BASES = [
    ("Iz", 2, "grizumi", "Fountain of Dreams"),
    ("Ps", 3, "grpstadium", "Pokemon Stadium"),
    ("Cs", 4, "grcastle", "Princess Peach's Castle"),
    ("Kg", 5, "grkongo", "Kongo Jungle"),
    ("Ze", 6, "grzebes", "Brinstar"),
    ("Cn", 7, "grcorneria", "Corneria"),
    ("St", 8, "grstory", "Yoshi's Story"),
    ("Ot", 9, "gronett", "Onett"),
    ("Mc", 10, "grmutecity", "Mute City"),
    ("Rc", 11, "grrcruise", "Rainbow Cruise"),
    ("Gd", 12, "grgarden", "Jungle Japes"),
    ("Gb", 13, "grgreatbay", "Great Bay"),
    ("Sh", 14, "grshrine", "Temple"),
    ("Kr", 15, "grkraid", "Brinstar Depths"),
    ("Yt", 16, "gryorster", "Yoshi's Island"),
    ("Gr", 17, "grgreens", "Green Greens"),
    ("Fs", 18, "grfourside", "Fourside"),
    ("I1", 19, "grinishie1", "Mushroom Kingdom"),
    ("I2", 20, "grinishie2", "Mushroom Kingdom II"),
    ("Ve", 22, "grvenom", "Venom"),
    ("Pu", 23, "grpura", "Poke Floats"),
    ("Bb", 24, "grbigblue", "Big Blue"),
    ("Im", 25, "gricemt", "Icicle Mountain"),
    ("Fz", 27, "grflatzone", "Flat Zone"),
    ("Op", 28, "groldpupupu", "Dream Land"),
    ("Oy", 29, "groldyoshi", "Yoshi's Island (64)"),
    ("Ok", 30, "groldkongo", "Kongo Jungle (64)"),
    ("NBa", 31, "grbattle", "Battlefield"),
    ("NLa", 32, "grlast", "Final Destination"),
    ("TMr", 33, "grtmario", "Mario's Target Test"),
    ("TCa", 34, "grtcaptain", "Captain Falcon's Target Test"),
    ("TCl", 35, "grtclink", "Young Link's Target Test"),
    ("TDk", 36, "grtdonkey", "Donkey Kong's Target Test"),
    ("TDr", 37, "grtdrmario", "Dr. Mario's Target Test"),
    ("TFc", 38, "grtfalco", "Falco's Target Test"),
    ("TFx", 39, "grtfox", "Fox's Target Test"),
    ("TIc", 40, "grticeclimber", "Ice Climbers' Target Test"),
    ("TKb", 41, "grtkirby", "Kirby's Target Test"),
    ("TKp", 42, "grtkoopa", "Bowser's Target Test"),
    ("TLk", 43, "grtlink", "Link's Target Test"),
    ("TLg", 44, "grtluigi", "Luigi's Target Test"),
    ("TMs", 45, "grtmars", "Marth's Target Test"),
    ("TMt", 46, "grtmewtwo", "Mewtwo's Target Test"),
    ("TNs", 47, "grtness", "Ness's Target Test"),
    ("TPe", 48, "grtpeach", "Peach's Target Test"),
    ("TPc", 49, "grtpichu", "Pichu's Target Test"),
    ("TPk", 50, "grtpikachu", "Pikachu's Target Test"),
    ("TPr", 51, "grtpurin", "Jigglypuff's Target Test"),
    ("TSs", 52, "grtsamus", "Samus's Target Test"),
    ("TSk", 53, "grtseak", "Sheik's Target Test"),
    ("TYs", 54, "grtyoshi", "Yoshi's Target Test"),
    ("TZd", 55, "grtzelda", "Zelda's Target Test"),
    ("TGw", 56, "grtgamewatch", "Mr. Game & Watch's Target Test"),
    ("TFe", 57, "grtemblem", "Roy's Target Test"),
    ("TGn", 58, "grtganon", "Ganondorf's Target Test"),
]
BASE_BY_CODE = {row[0]: row for row in BASES}
BASE_BY_SOURCE = {row[2]: row for row in BASES}

# 5x7 glyphs, one hex byte per row, for art a pack does not ship
FONT = {
    "A": "0E11111F111111",
    "B": "1E11111E11111E",
    "C": "0E11101010110E",
    "D": "1E11111111111E",
    "E": "1F10101E10101F",
    "F": "1F10101E101010",
    "G": "0E11101711110F",
    "H": "1111111F111111",
    "I": "0E04040404040E",
    "J": "0702020202120C",
    "K": "11121418141211",
    "L": "1010101010101F",
    "M": "111B1515111111",
    "N": "11191513111111",
    "O": "0E11111111110E",
    "P": "1E11111E101010",
    "Q": "0E11111115120D",
    "R": "1E11111E141211",
    "S": "0F10100E01011E",
    "T": "1F040404040404",
    "U": "1111111111110E",
    "V": "11111111110A04",
    "W": "1111111515150A",
    "X": "11110A040A1111",
    "Y": "11110A04040404",
    "Z": "1F01020408101F",
    "0": "0E11131519110E",
    "1": "040C040404040E",
    "2": "0E11010204081F",
    "3": "1F02040201110E",
    "4": "02060A121F0202",
    "5": "1F101E0101110E",
    "6": "0608101E11110E",
    "7": "1F010204080808",
    "8": "0E11110E11110E",
    "9": "0E11110F01020C",
    "'": "04040800000000",
    "-": "0000001F000000",
}
GLYPH_WIDTH = 5
GLYPH_HEIGHT = 7
GLYPH_PITCH = 6
BANNER_TEXT_SCALE = 4
ICON_TEXT_SCALE = 3
ICON_FILL = (40, 48, 72, 255)
ICON_EDGE = (150, 160, 190, 255)
WHITE = (255, 255, 255, 255)
CLEAR = (0, 0, 0, 0)


class PackError(Exception):
    pass


@dataclass
class Image:
    width: int
    height: int
    pixels: list  # rgba tuples in row order

    def fit(self, width: int, height: int) -> "Image":
        if (self.width, self.height) == (width, height):
            return self
        pixels = []
        for y in range(height):
            top = y * self.height // height
            bottom = max(top + 1, (y + 1) * self.height // height)
            for x in range(width):
                left = x * self.width // width
                right = max(left + 1, (x + 1) * self.width // width)
                box = [
                    self.pixels[row * self.width + column]
                    for row in range(top, bottom)
                    for column in range(left, right)
                ]
                pixels.append(
                    tuple(sum(pixel[i] for pixel in box) // len(box) for i in range(4))
                )
        return Image(width, height, pixels)


def paeth(left: int, up: int, corner: int) -> int:
    estimate = left + up - corner
    distances = (abs(estimate - left), abs(estimate - up), abs(estimate - corner))
    return (left, up, corner)[distances.index(min(distances))]


def unfilter(raw: bytes, height: int, stride: int, step: int) -> bytearray:
    out = bytearray()
    previous = bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        kind = raw[start]
        line = bytearray(raw[start + 1 : start + 1 + stride])
        for i in range(stride):
            left = line[i - step] if i >= step else 0
            corner = previous[i - step] if i >= step else 0
            predictor = (0, left, previous[i], (left + previous[i]) // 2)
            if kind == 4:
                line[i] = (line[i] + paeth(left, previous[i], corner)) & 0xFF
            else:
                line[i] = (line[i] + predictor[kind]) & 0xFF
        out += line
        previous = line
    return out


# png color type: channel count
PNG_CHANNELS = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"


def read_png(path: Path) -> Image:
    data = path.read_bytes()
    if data[:8] != PNG_MAGIC:
        raise PackError(f"{path.name} is not a png")
    chunks = {}
    idat = bytearray()
    offset = 8
    while offset < len(data):
        length, kind = struct.unpack(">I4s", data[offset : offset + 8])
        body = data[offset + 8 : offset + 8 + length]
        if kind == b"IDAT":
            idat += body
        else:
            chunks[kind] = body
        offset += length + 12
    width, height, depth, color, _, _, interlace = struct.unpack(
        ">IIBBBBB", chunks[b"IHDR"]
    )
    if depth != 8 or interlace != 0 or color not in PNG_CHANNELS:
        raise PackError(f"{path.name} must be an 8 bit non interlaced png")
    channels = PNG_CHANNELS[color]
    rows = unfilter(zlib.decompress(bytes(idat)), height, width * channels, channels)
    palette = chunks.get(b"PLTE", b"")
    alphas = chunks.get(b"tRNS", b"")
    pixels = []
    for i in range(0, len(rows), channels):
        sample = rows[i : i + channels]
        if color == 0:
            pixels.append((sample[0], sample[0], sample[0], 255))
        elif color == 2:
            pixels.append((sample[0], sample[1], sample[2], 255))
        elif color == 3:
            entry = sample[0]
            alpha = alphas[entry] if entry < len(alphas) else 255
            pixels.append((*palette[entry * 3 : entry * 3 + 3], alpha))
        elif color == 4:
            pixels.append((sample[0], sample[0], sample[0], sample[1]))
        else:
            pixels.append(tuple(sample))
    return Image(width, height, pixels)


def write_png(path: Path, image: Image) -> None:
    def chunk(kind: bytes, body: bytes) -> bytes:
        crc = zlib.crc32(kind + body)
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", crc)

    rows = b"".join(
        b"\0" + bytes(sum(image.pixels[y * image.width :][: image.width], ()))
        for y in range(image.height)
    )
    header = struct.pack(">IIBBBBB", image.width, image.height, 8, 6, 0, 0, 0)
    path.write_bytes(
        PNG_MAGIC
        + chunk(b"IHDR", header)
        + chunk(b"IDAT", zlib.compress(rows))
        + chunk(b"IEND", b"")
    )


def draw_text(image: Image, text: str, scale: int, color: tuple) -> None:
    glyphs = [FONT.get(char) for char in text.upper()]
    left = (image.width - len(glyphs) * GLYPH_PITCH * scale + scale) // 2
    top = (image.height - GLYPH_HEIGHT * scale) // 2
    for index, glyph in enumerate(glyphs):
        if glyph is None:
            continue
        for row in range(GLYPH_HEIGHT):
            bits = int(glyph[row * 2 : row * 2 + 2], 16)
            for column in range(GLYPH_WIDTH):
                if not bits & (1 << (GLYPH_WIDTH - 1 - column)):
                    continue
                for y in range(scale):
                    for x in range(scale):
                        px = left + (index * GLYPH_PITCH + column) * scale + x
                        py = top + row * scale + y
                        if 0 <= px < image.width and 0 <= py < image.height:
                            image.pixels[py * image.width + px] = color


def text_scale(text: str, width: int, limit: int) -> int:
    return max(1, min(limit, width // (len(text) * GLYPH_PITCH)))


def placeholder_banner(name: str) -> Image:
    width, height = BANNER_SIZE
    image = Image(width, height, [CLEAR] * (width * height))
    draw_text(image, name, text_scale(name, width, BANNER_TEXT_SCALE), WHITE)
    return image


def placeholder_icon(name: str) -> Image:
    width, height = ICON_SIZE
    image = Image(width, height, [ICON_FILL] * (width * height))
    for y in range(height):
        for x in range(width):
            if x in (0, width - 1) or y in (0, height - 1):
                image.pixels[y * width + x] = ICON_EDGE
    initials = "".join(word[0] for word in name.split()[:3])
    draw_text(image, initials, text_scale(initials, width, ICON_TEXT_SCALE), WHITE)
    return image


def blocks(image: Image, size: int):
    for top in range(0, image.height, size):
        for left in range(0, image.width, size):
            for y in range(top, top + size):
                for x in range(left, left + size):
                    yield image.pixels[y * image.width + x]


def encode_rgb5a3(image: Image) -> bytes:
    out = bytearray()
    for red, green, blue, alpha in blocks(image, 4):
        if alpha >= 0xE0:
            value = 0x8000 | (red >> 3) << 10 | (green >> 3) << 5 | blue >> 3
        else:
            value = (alpha >> 5) << 12 | (red >> 4) << 8 | (green >> 4) << 4 | blue >> 4
        out += struct.pack(">H", value)
    return bytes(out)


def encode_i4(image: Image) -> bytes:
    out = bytearray()
    high = None
    for red, green, blue, alpha in blocks(image, 8):
        level = (red * 299 + green * 587 + blue * 114) * alpha // (1000 * 255) >> 4
        if high is None:
            high = level
        else:
            out.append(high << 4 | level)
            high = None
    return bytes(out)


def align(size: int, step: int) -> int:
    return (size + step - 1) // step * step


ARCHIVE_HEADER = 0x20
IMAGE_ALIGN = 0x20
TABLE_HEAD = 12
TABLE_SIZE = TABLE_HEAD + PAGE_MAX * NAME_SIZE
ROW_SIZE = 8 + NAME_SIZE + 4
ART_SIZE = 8
IMAGE_DESC_SIZE = 0x18


def write_archive(path: Path, body: bytes, relocs: list, symbol: str) -> None:
    """One root symbol at the start of the body."""
    tail = b"".join(struct.pack(">I", offset) for offset in sorted(relocs))
    tail += struct.pack(">II", 0, 0) + symbol.encode() + b"\0"
    size = ARCHIVE_HEADER + len(body) + len(tail)
    header = struct.pack(">5I", size, len(body), len(relocs), 1, 0)
    path.write_bytes(header.ljust(ARCHIVE_HEADER, b"\0") + bytes(body) + tail)


def name_bytes(text: str) -> bytes:
    return text.encode("ascii", "replace")[: NAME_SIZE - 1]


def write_list(path: Path, stages: list) -> None:
    """Archive layout mirrors Table in src/mod/stages/stagelist.c."""
    body = bytearray(TABLE_SIZE + ROW_SIZE * len(stages))
    struct.pack_into(">iIi", body, 0, len(stages), TABLE_SIZE, 1)
    struct.pack_into(f"{NAME_SIZE}s", body, TABLE_HEAD, name_bytes(PAGE_NAME))
    for index, stage in enumerate(stages):
        struct.pack_into(
            f">hBBBbbB{NAME_SIZE}s4x",
            body,
            TABLE_SIZE + ROW_SIZE * index,
            stage.base[1],
            len(stage.tracks),
            stage.flags,
            stage.sets,
            stage.sky,
            stage.lights,
            sum(1 << model for model in stage.collision),
            name_bytes(stage.name),
        )
    write_archive(path, body, [4], LIST_SYMBOL)


def write_art(path: Path, stages: list) -> None:
    """Archive layout mirrors Art in src/mod/stages/stagelist.c."""
    descs = ART_SIZE * len(stages)
    images = align(descs + IMAGE_DESC_SIZE * 2 * len(stages), IMAGE_ALIGN)
    body = bytearray(images)
    relocs = []
    for index, stage in enumerate(stages):
        arts = ((stage.icon, ICON_SIZE, GX_RGB5A3), (stage.banner, BANNER_SIZE, GX_I4))
        for slot, (pixels, (width, height), fmt) in enumerate(arts):
            pointer = ART_SIZE * index + slot * 4
            desc = descs + IMAGE_DESC_SIZE * (index * 2 + slot)
            struct.pack_into(">I", body, pointer, desc)
            struct.pack_into(">IHHI", body, desc, len(body), width, height, fmt)
            relocs += [pointer, desc]
            body += pixels
            body += bytes(align(len(body), IMAGE_ALIGN) - len(body))
    write_archive(path, body, relocs, ART_SYMBOL)


STAGE_PARAM_SIZE = 0x64
GROUND_PARAM_ROWS = 0xB0
REQUIRED_SYMBOLS = ("map_head", "grGroundParam", "coll_data")
MODEL_SET_SIZE = 0x34
MODEL_SET_BINDS = 0x20
MODEL_SET_BIND_COUNT = 0x24
JOINT_ROW_SIZE = 6


class Archive:
    """HSD archive body with its relocations and root symbols."""

    def __init__(self, path: Path):
        data = path.read_bytes()
        size, body_size, relocs, roots, refs = struct.unpack(">5I", data[:20])
        if size != len(data):
            raise PackError(f"{path.name} is not an HSD archive")
        self.name = path.name
        self.header = data[:ARCHIVE_HEADER]
        self.body = bytearray(data[ARCHIVE_HEADER : ARCHIVE_HEADER + body_size])
        table = ARCHIVE_HEADER + body_size
        self.relocs = {
            struct.unpack(">I", data[table + index * 4 :][:4])[0]
            for index in range(relocs)
        }
        nodes = table + relocs * 4
        self.order = [
            struct.unpack(">I", data[table + index * 4 :][:4])[0]
            for index in range(relocs)
        ]
        self.rest = data[nodes:]
        strings = nodes + (roots + refs) * 8
        self.symbols = {}
        for index in range(roots):
            offset, name = struct.unpack(">II", data[nodes + index * 8 :][:8])
            end = data.index(b"\0", strings + name)
            self.symbols[data[strings + name : end].decode("ascii", "replace")] = offset

    def word(self, offset: int) -> int:
        return struct.unpack(">I", self.body[offset : offset + 4])[0]

    def pointer(self, offset: int) -> int | None:
        return self.word(offset) if offset in self.relocs else None

    def follow(self, offset: int) -> int:
        target = self.pointer(offset)
        if target is None:
            raise PackError(f"{self.name}: no pointer at {offset:X}")
        return target

    def text(self, offset: int) -> str:
        end = self.body.index(b"\0", offset)
        return self.body[offset:end].decode("cp932", "replace")

    def append(self, data: bytes) -> int:
        offset = align(len(self.body), 4)
        self.body += bytes(offset - len(self.body)) + data
        return offset

    def point(self, offset: int, target: int) -> None:
        struct.pack_into(">I", self.body, offset, target)
        if offset not in self.relocs:
            self.relocs.add(offset)
            self.order.append(offset)

    def save(self, path: Path) -> None:
        table = b"".join(struct.pack(">I", offset) for offset in self.order)
        size = ARCHIVE_HEADER + len(self.body) + len(table) + len(self.rest)
        header = bytearray(self.header)
        struct.pack_into(">3I", header, 0, size, len(self.body), len(self.order))
        path.write_bytes(bytes(header) + self.body + table + self.rest)


def broken_binds(archive: Archive) -> list:
    """Model sets that count binds but have no bind table."""
    head = archive.symbols["map_head"]
    sets, count = struct.unpack(">Ii", archive.body[head + 8 : head + 16])
    return [
        index
        for index in range(count)
        if archive.word(sets + index * MODEL_SET_SIZE + MODEL_SET_BIND_COUNT)
        and archive.pointer(sets + index * MODEL_SET_SIZE + MODEL_SET_BINDS) is None
    ]


def model_sets(archive: Archive) -> list:
    """Bind count of every model set map_head lists."""
    head = archive.symbols["map_head"]
    sets, count = struct.unpack(">Ii", archive.body[head + 8 : head + 16])
    return [
        (
            archive.word(sets + index * MODEL_SET_SIZE + MODEL_SET_BIND_COUNT)
            if archive.pointer(sets + index * MODEL_SET_SIZE + MODEL_SET_BINDS)
            is not None
            else 0
        )
        for index in range(count)
    ]


def vanilla_sets(base: tuple) -> int:
    path = FILES_DIR / f"Gr{base[0]}.dat"
    if not path.exists():
        raise PackError(f"{path.relative_to(ROOT)} is missing, extract the disc first")
    return len(model_sets(Archive(path)))


def param_rows(archive: Archive) -> tuple:
    """Body offset and count of the per StKind rows of grGroundParam."""
    missing = [name for name in REQUIRED_SYMBOLS if name not in archive.symbols]
    if missing:
        raise PackError(f"{archive.name} has no {', '.join(missing)}")
    param = archive.symbols["grGroundParam"] + GROUND_PARAM_ROWS
    return struct.unpack(">Ii", archive.body[param : param + 8])


def stage_kinds(path: Path) -> list:
    """StKinds the archive carries param rows for."""
    archive = Archive(path)
    rows, count = param_rows(archive)
    return [
        struct.unpack(">i", archive.body[rows + index * STAGE_PARAM_SIZE :][:4])[0]
        for index in range(count)
    ]


def retarget(path: Path, kind: int) -> None:
    """m-ex reads the first param row whatever its StKind, the game looks the row up."""
    archive = Archive(path)
    rows, count = param_rows(archive)
    if count == 0:
        raise PackError(f"{path.name} has no param rows")
    struct.pack_into(">i", archive.body, rows, kind)
    archive.save(path)


@dataclass
class Stage:
    folder: Path
    name: str
    base: tuple
    flags: int
    archive: Path
    tracks: list
    group: int = 0
    sets: int = 0
    sky: int = NO_SET
    lights: int = NO_SET
    collision: list = field(default_factory=list)
    icon: bytes = b""
    banner: bytes = b""


def load_art(folder: Path, file: str, size: tuple, placeholder) -> Image:
    path = folder / file
    if path.exists():
        return read_png(path).fit(*size)
    return placeholder


def load_stage(folder: Path) -> Stage:
    config = tomllib.loads((folder / "stage.toml").read_text(encoding="utf-8"))
    name = config["name"]
    base = BASE_BY_CODE.get(config["base"])
    if base is None:
        raise PackError(f"{folder.name}: unknown base {config['base']}")
    archives = sorted(folder.glob("*.dat"))
    if len(archives) != 1:
        raise PackError(f"{folder.name}: needs exactly one stage archive")
    kinds = stage_kinds(archives[0])
    if base[1] not in kinds:
        raise PackError(
            f"{folder.name}: archive has no rows for {base[3]} (StKind {base[1]}),"
            f" it carries {kinds}"
        )
    group = config.get("group", DEFAULT_GROUP)
    if group not in GROUPS:
        raise PackError(f"{folder.name}: unknown group {group}, groups are {GROUPS}")
    tracks = sorted(folder.glob("*.hps"))
    if len(tracks) > TRACK_MAX:
        print(f"{folder.name}: only the first {TRACK_MAX} tracks are used")
    flags = FLAG_HAZARDS if config.get("hazards", False) else 0
    if config.get("respawn", False):
        flags |= FLAG_RESPAWN
    stage = Stage(
        folder=folder,
        name=name,
        base=base,
        flags=flags,
        archive=archives[0],
        tracks=tracks[:TRACK_MAX],
        group=GROUPS.index(group),
        sets=config.get("sets", 0),
        sky=config.get("sky", NO_SET),
        lights=config.get("lights", NO_SET),
        collision=config.get("collision", []),
    )
    check_init(stage, Archive(archives[0]))
    icon = load_art(folder, "icon.png", ICON_SIZE, placeholder_icon(name))
    banner = load_art(folder, "banner.png", BANNER_SIZE, placeholder_banner(name))
    stage.icon = encode_rgb5a3(icon)
    stage.banner = encode_i4(banner)
    return stage


def check_init(stage: Stage, archive: Archive) -> None:
    """Refuse a pack whose init would touch a model set the archive lacks."""
    name = stage.folder.name
    sets = model_sets(archive)
    if stage.sets == 0:
        if "grFunction" in archive.symbols:
            raise PackError(
                f"{name}: the archive brings its own init code (grFunction),"
                f" it needs sets, sky and lights in stage.toml, reimport it"
            )
        if len(sets) < vanilla_sets(stage.base):
            raise PackError(
                f"{name}: {len(sets)} model sets, the {stage.base[3]} init"
                f" needs {vanilla_sets(stage.base)}"
            )
        if stage.flags & FLAG_RESPAWN or stage.lights != NO_SET or stage.collision:
            raise PackError(
                f"{name}: respawn, lights and collision need a generic init (sets)"
            )
        broken = [model for model in broken_binds(archive) if model < len(sets)]
        if broken:
            raise PackError(
                f"{name}: model sets {broken} count binds with no bind table"
            )
    else:
        if stage.base[0] != GENERIC_BASE:
            raise PackError(f"{name}: a generic init (sets) needs base {GENERIC_BASE}")
        if len(sets) > GENERIC_SETS or not 0 < stage.sets <= len(sets):
            raise PackError(
                f"{name}: sets {stage.sets} with {len(sets)} model sets,"
                f" the generic init takes 1 to {min(len(sets), GENERIC_SETS)}"
            )
        if not NO_SET <= stage.lights < stage.sets:
            raise PackError(f"{name}: lights {stage.lights} is not a created set")
        if stage.sets > COLLISION_SETS or not set(stage.collision) <= set(
            range(stage.sets)
        ):
            raise PackError(
                f"{name}: collision {stage.collision} needs created sets below"
                f" {COLLISION_SETS}"
            )
        broken = sorted(set(stage.collision) & set(broken_binds(archive)))
        if broken:
            raise PackError(f"{name}: collision sets {broken} have no bind table")
        if stage.sky in stage.collision:
            raise PackError(f"{name}: sky set {stage.sky} also binds collision")
    if stage.sky == NO_SET:
        return
    if stage.sets == 0 and stage.base[0] != SKY_BASE:
        raise PackError(f"{name}: sky needs base {SKY_BASE} or a generic init")
    if not 0 <= stage.sky < (stage.sets or len(sets)):
        raise PackError(f"{name}: sky {stage.sky} is not a created set")
    if stage.sets == 0 and sets[stage.sky] != 0:
        raise PackError(f"{name}: sky set {stage.sky} has collision binds")


def load_stages() -> list:
    folders = [path.parent for path in STAGES_DIR.glob("*/stage.toml")]
    # windows paths sort without letter case, which would move save bits
    folders.sort(key=lambda folder: folder.name)
    if len(folders) > STAGE_MAX:
        raise PackError(f"{len(folders)} stages, the mod holds {STAGE_MAX}")
    stages = [load_stage(folder) for folder in folders]
    return sorted(stages, key=lambda stage: stage.group)


def sync(source: Path, target: Path) -> None:
    same = (
        target.exists()
        and target.stat().st_size == source.stat().st_size
        and target.stat().st_mtime_ns == source.stat().st_mtime_ns
    )
    if not same:
        shutil.copy2(source, target)


def build() -> None:
    if not FILES_DIR.is_dir():
        raise PackError("game/files is missing, extract the disc first")
    stages = load_stages()
    kept = set()
    for index, stage in enumerate(stages):
        target = FILES_DIR / STAGE_FILE.format(index=index)
        sync(stage.archive, target)
        kept.add(target)
        for track, source in enumerate(stage.tracks):
            target = AUDIO_DIR / TRACK_FILE.format(index=index, track=track)
            sync(source, target)
            kept.add(target)
        print(
            f"{index:02d} {stage.name}: {STAGE_FILE.format(index=index)},"
            f" base {stage.base[3]}, {len(stage.tracks)} tracks"
        )
    owned = [*FILES_DIR.glob(STAGE_GLOB), *AUDIO_DIR.glob(TRACK_GLOB)]
    for stale in set(owned) - kept:
        stale.unlink()
    writers = ((LIST_FILE, write_list), (ART_FILE, write_art))
    for file, write in writers:
        if stages:
            write(FILES_DIR / file, stages)
        else:
            (FILES_DIR / file).unlink(missing_ok=True)
    print(f"installed {len(stages)} stages into {FILES_DIR.relative_to(ROOT)}")


def installed() -> list:
    """Files the last build put into game/files."""
    tables = [FILES_DIR / LIST_FILE, FILES_DIR / ART_FILE]
    owned = [*FILES_DIR.glob(STAGE_GLOB), *AUDIO_DIR.glob(TRACK_GLOB), *tables]
    return sorted(path for path in owned if path.exists())


def text_ranges() -> list:
    """Code ranges of the stage sources, to find the base a pack points at."""
    ranges = []
    source = None
    for line in SPLITS.read_text(encoding="utf-8").splitlines():
        header = re.match(r"melee/gr/(\w+)\.c:", line)
        if header:
            source = header.group(1)
            continue
        section = re.match(r"\s+\.(text|data)\s+start:0x(\w+) end:0x(\w+)", line)
        if section and source in BASE_BY_SOURCE:
            start, end = (int(section.group(i), 16) for i in (2, 3))
            ranges.append((start, end, BASE_BY_SOURCE[source]))
    return ranges


def base_at(address: int) -> tuple:
    for start, end, base in text_ranges():
        if start <= address < end:
            return base
    raise PackError(f"no stage code at {address & 0xFFFFFFFF:08X}")


def base_from_name(name: str) -> tuple:
    codes = sorted(BASE_BY_CODE, key=len, reverse=True)
    match = re.match(rf"Gr({'|'.join(codes)})(?![A-Za-z0-9])", name)
    if not match:
        raise PackError(f"{name}: cannot tell which stage it is built on")
    return BASE_BY_CODE[match.group(1)]


@dataclass
class Init:
    """What an m-ex in-file init does that the mod's generic init repeats."""

    sets: int = 0
    sky: int = NO_SET
    lights: int = NO_SET
    respawn: bool = False
    # sets whose init binds collision, the others only start their animation
    collision: list = field(default_factory=list)


@dataclass
class Pack:
    name: str
    base: tuple
    hazards: bool
    archive: Path
    icon: Path | None = None
    banner: Path | None = None
    tracks: list = field(default_factory=list)
    init: Init = field(default_factory=Init)
    # model set to the GrJoint rows m-ex binds from the stage descriptor
    joints: dict = field(default_factory=dict)


def extract(archive: Path, target: Path) -> None:
    try:
        with zipfile.ZipFile(archive) as bundle:
            bundle.extractall(target)
    except zipfile.BadZipFile as error:
        raise PackError(f"{archive.name} is not a readable zip") from error


def unpack(source: Path, target: Path) -> None:
    if not source.exists():
        raise PackError(f"{source} does not exist")
    if source.suffix.lower() in disc.SUFFIXES:
        try:
            disc.extract(source, target / "disc")
        except disc.DiscError as error:
            raise PackError(f"{source.name}: {error}") from error
    elif source.is_dir():
        shutil.copytree(source, target, dirs_exist_ok=True)
    elif zipfile.is_zipfile(source):
        extract(source, target)
    else:
        shutil.copy2(source, target / source.name)
    for nested in list(target.rglob("*.zip")):
        inner = nested.with_suffix("")
        inner.mkdir(exist_ok=True)
        extract(nested, inner)
        nested.unlink()


def first(folder: Path, pattern: str) -> Path | None:
    return next(iter(sorted(folder.glob(pattern))), None)


def find_named(root: Path, name: str) -> Path | None:
    return next((path for path in sorted(root.rglob(name)) if path.is_file()), None)


# m-ex stage.json pointers to vanilla stage data or code, most telling first
JSON_POINTERS = ("mapDescPointer", "onStageInit", "onStageLoad")
NO_POINTER = (0, 0xFFFFFFFF, -1)


def json_base(config: dict) -> tuple:
    """Base stage from the first stage.json pointer into vanilla stage code."""
    pointers = [config.get(key, 0) for key in JSON_POINTERS]
    pointers = [pointer for pointer in pointers if pointer not in NO_POINTER]
    if not pointers:
        raise PackError(
            f"{config['name']}: stage code lives in the archive, it needs the m-ex runtime"
        )
    return base_at(pointers[0])


def json_pack(folder: Path, root: Path) -> Pack:
    config = json.loads((folder / "stage.json").read_text(encoding="utf-8"))
    return Pack(
        name=config["name"],
        base=json_base(config),
        hazards=False,
        archive=folder / config["fileName"],
        icon=first(folder, "icon.png"),
        banner=first(folder, "banner.png"),
    )


def yml_pack(folder: Path, root: Path) -> Pack:
    text = (folder / "stage.yml").read_text(encoding="utf-8")
    name = re.search(r"^stageName: (.+)$", text, re.M).group(1).strip()
    file = re.search(r"^fileName: /?(.+)$", text, re.M).group(1).strip()
    init = int(re.search(r"^onStageInit: (-?\d+)$", text, re.M).group(1))
    return Pack(
        name=name,
        base=base_at(init),
        hazards=False,
        archive=folder / file,
        icon=find_named(root, f"{name} Icon.png"),
        banner=find_named(root, f"{name} Name.png"),
    )


def bare_packs(folder: Path, root: Path) -> list:
    packs = []
    for archive in sorted(folder.glob("Gr*.dat")):
        label = re.search(r"\((.+)\)", archive.stem)
        fallback = archive.stem if folder == root else folder.name
        packs.append(
            Pack(
                name=label.group(1) if label else fallback,
                base=base_from_name(archive.name),
                hazards=True,
                archive=archive,
                icon=first(folder, "*.png"),
            )
        )
    return packs


# m-ex build tables, offsets from the MxDt.dat mexData and MnSlMap.usd mexMapData roots
MEX_DATA = "MxDt.dat"
MEX_MAP = "MnSlMap.usd"
VANILLA_GROUNDS = 71
MEX_ICON_STRIDE = 0x20
MEX_KIND_ROW = 12
MEX_PLAYLIST_ROW = 8


class Mex:
    metadata = 0x00
    menu = 0x04
    music = 0x14
    stage = 0x28
    descs = 0x2C
    icon_count = 0x18
    icons = 0x08
    icon_kind = 0x1C
    kinds = 0x00
    names = 0x10
    playlists = 0x14
    desc_callbacks = 0x04
    desc_file = 0x08
    desc_init = 0x0C
    desc_joints = 0x2C
    desc_joint_count = 0x30
    map_icons = 0x08
    map_names = 0x14


GX_C8 = 9
TLUT_IA8 = 0
TLUT_RGB565 = 1
TILES = {GX_I4: (8, 8), GX_C8: (8, 4)}


def color16(value: int, fmt: int) -> tuple:
    match fmt:
        case 0:
            return (value & 0xFF,) * 3 + (value >> 8,)
        case 1:
            red, green, blue = value >> 11, value >> 5 & 0x3F, value & 0x1F
            return (red * 255 // 31, green * 255 // 63, blue * 255 // 31, 255)
    if value & 0x8000:
        red, green, blue = value >> 10 & 0x1F, value >> 5 & 0x1F, value & 0x1F
        return (red * 255 // 31, green * 255 // 31, blue * 255 // 31, 255)
    alpha, red, green, blue = (
        value >> 12 & 7,
        value >> 8 & 0xF,
        value >> 4 & 0xF,
        value & 0xF,
    )
    return (red * 17, green * 17, blue * 17, alpha * 255 // 7)


def decode_tlut(archive: Archive, desc: int) -> list:
    lut = archive.follow(desc)
    fmt = archive.word(desc + 4)
    count = struct.unpack(">H", archive.body[desc + 12 : desc + 14])[0]
    return [
        color16(struct.unpack(">H", archive.body[lut + i * 2 :][:2])[0], fmt)
        for i in range(count)
    ]


def decode_image(archive: Archive, desc: int, tlut: list | None) -> Image:
    width, height, fmt = struct.unpack(">HHI", archive.body[desc + 4 : desc + 12])
    if fmt not in TILES or (fmt == GX_C8) != (tlut is not None):
        raise PackError(f"{archive.name}: image format {fmt} is not read")
    data = archive.body[archive.follow(desc) :]
    tile_width, tile_height = TILES[fmt]
    pixels = [CLEAR] * (width * height)
    index = 0
    for top in range(0, height, tile_height):
        for left in range(0, width, tile_width):
            for y in range(top, top + tile_height):
                for x in range(left, left + tile_width):
                    if fmt == GX_I4:
                        level = (data[index // 2] >> (0 if index % 2 else 4) & 0xF) * 17
                        color = (level, level, level, 255)
                    else:
                        color = tlut[data[index]]
                    index += 1
                    if x < width and y < height:
                        pixels[y * width + x] = color
    return Image(width, height, pixels)


def tex_anim(archive: Archive, joint: int | None) -> int | None:
    """First texture animation under a material animation joint tree."""
    if joint is None:
        return None
    material = archive.pointer(joint + 8)
    while material is not None:
        texture = archive.pointer(material + 8)
        if texture is not None:
            return texture
        material = archive.pointer(material)
    return tex_anim(archive, archive.pointer(joint)) or tex_anim(
        archive, archive.pointer(joint + 4)
    )


def tex_images(archive: Archive, joint: int | None) -> list:
    anim = tex_anim(archive, joint)
    if anim is None:
        raise PackError(f"{archive.name}: no texture animation")
    images = archive.follow(anim + 12)
    tluts = archive.pointer(anim + 16)
    count, tlut_count = struct.unpack(">HH", archive.body[anim + 20 : anim + 24])
    return [
        decode_image(
            archive,
            archive.follow(images + i * 4),
            (
                decode_tlut(archive, archive.follow(tluts + i * 4))
                if tluts is not None and i < tlut_count
                else None
            ),
        )
        for i in range(count)
    ]


def mex_art(files: Path) -> dict:
    """Icon and name tag per StKind from the m-ex stage select icons."""
    data = Archive(files / MEX_DATA)
    root = data.symbols["mexData"]
    count = data.word(data.follow(root + Mex.metadata) + Mex.icon_count)
    records = data.follow(data.follow(root + Mex.menu) + Mex.icons)
    menu = Archive(files / MEX_MAP)
    map_root = menu.symbols["mexMapData"]
    icons = tex_images(menu, menu.pointer(map_root + Mex.map_icons))
    names = tex_images(menu, menu.pointer(map_root + Mex.map_names))
    # the icon list leads with images that have no name tag, the locked and blank icons
    lead = len(icons) - len(names)
    art = {}
    for index in range(min(count, len(names))):
        kind = data.word(records + index * MEX_ICON_STRIDE + Mex.icon_kind)
        art[kind] = (icons[index + lead], names[index])
    return art


def track_file(label: str) -> str:
    text = unicodedata.normalize("NFKC", label).replace("’", "'")
    return re.sub(r'[\\/:*?"<>|]+', " ", text).strip() + ".hps"


def disc_file(folder: Path, name: str) -> Path:
    """The disc file system ignores case."""
    wanted = name.lstrip("/").lower()
    match = next(
        (path for path in folder.iterdir() if path.name.lower() == wanted), None
    )
    if match is None:
        raise PackError(f"{folder.name}/{name} is missing")
    return match


class Code:
    """Vanilla 1.02 addresses m-ex in-file code and descriptors use."""

    sky_init = 0x80211110  # grOldPupupu_80211110
    map_anim = 0x802239F0  # grTSeak stageGObj0_OnInit, animation only
    map_collision = 0x801C2ED0  # Ground_InitMapColl
    # grTSeak stageGObj1_OnInit and stageGObj2_OnInit, collision and animation
    collision_inits = (0x80223ABC, 0x80223A2C)
    map_create = 0x80223908  # grTSeak_80223908, m-ex reads the stage's own table
    material = 0x801C8858  # grMaterial_801C8858
    stage_info_high = 0x8049
    stage_info_low = 0xE6C8
    unk8c = 0x8C
    respawn_bits = 0x0400  # oris value that sets stage_info.unk8C.b5


GR_FUNCTION_SIZE = 20
REPLACE_GAME_CODE = 1 << 31
DESC_CALLBACKS = 1
DESC_INIT = 3
RELOC_LO = 4
RELOC_REL24 = 10
# bctrl and bctr
CALL_CTR = (0x4E800421, 0x4E800420)
CALLBACK_ROW = 0x14
CALLBACK_FLAGS = 0x10
ROW_LIGHTS = 1 << 31
ROW_FOG = 1 << 30
OP_ADDIS = 15
OP_ORI = 24
OP_ORIS = 25
OP_STW = 36
LI_R3 = 0x38600000
HIGH_HALF = 0xFFFF0000


def absolute(target: int) -> bool:
    return target >> 24 & 0xF0 == 0x80


def opcode(word: int) -> int:
    return word >> 26


def immediate(word: int) -> int:
    return word & 0xFFFF


def code_end(archive: Archive, code: int) -> int:
    targets = {archive.word(offset) for offset in archive.relocs} | archive.relocs
    return min(
        (offset for offset in targets if offset > code), default=len(archive.body)
    )


def file_init(archive: Archive) -> Init:
    """Read the in-file init m-ex runs instead of the base stage's (grFunction)."""
    at = archive.symbols["grFunction"]
    code, relocs, count, replaces, replace_count = struct.unpack(
        ">IIiIi", archive.body[at : at + GR_FUNCTION_SIZE]
    )
    words = {}
    for index in range(replace_count):
        slot, offset = struct.unpack(">II", archive.body[replaces + index * 8 :][:8])
        if slot & REPLACE_GAME_CODE:
            raise PackError(f"{archive.name}: grFunction patches game code")
        words[slot] = offset
    if DESC_CALLBACKS not in words or DESC_INIT not in words:
        raise PackError(f"{archive.name}: grFunction has no callback table or init")
    targets = {}
    for index in range(count):
        word, target = struct.unpack(">II", archive.body[relocs + index * 8 :][:8])
        targets[word & 0xFFFFFF] = (word >> 24, target)
    size = code_end(archive, code) - code
    starts = sorted(
        {
            *words.values(),
            *(target for _, target in targets.values() if not absolute(target)),
        }
    )

    def span(start: int) -> range:
        return range(start, next((end for end in starts if end > start), size))

    def word(offset: int) -> int:
        return archive.word(code + offset)

    def calls(start: int, callee: int) -> list:
        """Direct calls, and calls through a pointer word the code loads."""
        found = []
        loaded = None
        for offset in span(start):
            kind, target = targets.get(offset, (0, 0))
            if kind == RELOC_LO and not absolute(target):
                loaded = word(target)
            if kind == RELOC_REL24 and target == callee:
                found.append(offset)
            if offset % 4 == 0 and word(offset) in CALL_CTR and loaded == callee:
                found.append(offset)
        return found

    table, init = words[DESC_CALLBACKS], words[DESC_INIT]
    if (init - table) % CALLBACK_ROW:
        raise PackError(f"{archive.name}: grFunction callback table is not whole rows")
    rows = (init - table) // CALLBACK_ROW
    result = Init()
    lights = fog = NO_SET
    for row in range(rows):
        at = table + row * CALLBACK_ROW
        callback = targets.get(at, (0, word(at)))[1]
        drawn = callback == Code.sky_init or (
            not absolute(callback) and calls(callback, Code.material)
        )
        if drawn and result.sky == NO_SET:
            result.sky = row
        if absolute(callback):
            if callback not in (Code.sky_init, Code.map_anim, *Code.collision_inits):
                raise PackError(
                    f"{archive.name}: grFunction set {row} init {callback:08X} unknown"
                )
            binds = callback in Code.collision_inits
        else:
            binds = any(
                calls(callback, callee)
                for callee in (Code.map_collision, *Code.collision_inits)
            )
        if binds:
            result.collision.append(row)
        flags = word(at + CALLBACK_FLAGS)
        if flags & ROW_LIGHTS and lights == NO_SET:
            lights = row
        if flags & ROW_FOG and fog == NO_SET:
            fog = row
    if lights != fog:
        raise PackError(f"{archive.name}: lights on set {lights} and fog on set {fog}")
    result.lights = lights
    created = []
    for call in calls(init, Code.map_create):
        loads = [
            immediate(word(offset))
            for offset in range(init, call, 4)
            if word(offset) & HIGH_HALF == LI_R3
        ]
        if not loads:
            raise PackError(f"{archive.name}: grFunction init creates an unknown set")
        created.append(loads[-1])
    if not created or created != list(range(len(created))):
        raise PackError(f"{archive.name}: grFunction init creates sets {created}")
    result.sets = len(created)
    result.collision = [model for model in result.collision if model < result.sets]
    body = [word(offset) for offset in span(init) if offset % 4 == 0]
    touches = any(
        opcode(instruction) == OP_ADDIS
        and instruction >> 16 & 0x1F == 0
        and immediate(instruction) == Code.stage_info_high
        for instruction in body
    )
    if touches:
        bits = {immediate(i) for i in body if opcode(i) == OP_ORIS}
        stores = {immediate(i) for i in body if opcode(i) == OP_STW}
        known = Code.stage_info_low in {
            immediate(i) for i in body if opcode(i) == OP_ORI
        }
        if not known or bits != {Code.respawn_bits} or Code.unk8c not in stores:
            raise PackError(
                f"{archive.name}: grFunction init writes stage_info unknown ways"
            )
        result.respawn = True
    return result


def descriptor_sky(data: Archive, desc: int) -> int:
    """A vanilla base table row m-ex points at Dream Land's sky init instead."""
    table = data.pointer(desc + Mex.desc_callbacks)
    if table is None:
        return NO_SET
    for row in range(GENERIC_SETS):
        callback = data.word(table + row * CALLBACK_ROW)
        if callback == 0:
            break
        if callback == Code.sky_init:
            return row
    return NO_SET


def descriptor_joints(data: Archive, desc: int) -> dict:
    count = data.word(desc + Mex.desc_joint_count)
    rows = data.pointer(desc + Mex.desc_joints)
    joints = {}
    for index in range(count if rows is not None else 0):
        row = bytes(data.body[rows + index * JOINT_ROW_SIZE :][:JOINT_ROW_SIZE])
        model = struct.unpack(">hhh", row)[1]
        joints[model] = joints.get(model, b"") + row
    return joints


def bind_joints(path: Path, joints: dict) -> None:
    """Descriptor joints become the model set's own binds, ground code reads both."""
    archive = Archive(path)
    head = archive.symbols["map_head"]
    sets = archive.follow(head + 8)
    current = model_sets(archive)
    for model, rows in sorted(joints.items()):
        if not 0 <= model < len(current) or current[model]:
            raise PackError(f"{path.name}: cannot bind joints to model set {model}")
        at = sets + model * MODEL_SET_SIZE
        archive.point(at + MODEL_SET_BINDS, archive.append(rows))
        struct.pack_into(
            ">I", archive.body, at + MODEL_SET_BIND_COUNT, len(rows) // JOINT_ROW_SIZE
        )
    archive.save(path)


def mex_packs(files: Path, root: Path) -> list:
    """Every stage an m-ex build adds, on the vanilla code its descriptor points at."""
    data = Archive(files / MEX_DATA)
    top = data.symbols["mexData"]
    music = data.follow(top + Mex.music)
    songs, labels = data.follow(music), data.follow(music + 12)
    stage = data.follow(top + Mex.stage)
    kinds = data.follow(stage + Mex.kinds)
    names = data.follow(stage + Mex.names)
    playlists = data.follow(stage + Mex.playlists)
    descs = data.follow(top + Mex.descs)
    art = mex_art(files)
    work = root / "mex"
    packs = []
    for kind, (icon, banner) in sorted(art.items()):
        ground = data.word(kinds + kind * MEX_KIND_ROW)
        if ground < VANILLA_GROUNDS:
            continue
        desc = data.follow(descs + ground * 4)
        name = data.text(data.follow(names + ground * 4))
        folder = work / slug(name)
        folder.mkdir(parents=True)
        write_png(folder / "icon.png", icon)
        write_png(folder / "banner.png", banner)
        count = data.word(playlists + ground * MEX_PLAYLIST_ROW)
        entries = data.pointer(playlists + ground * MEX_PLAYLIST_ROW + 4)
        tracks = []
        for entry in range(count):
            song = data.word(entries + entry * 4) >> 16
            source = disc_file(
                files / "audio", data.text(data.follow(songs + song * 4))
            )
            target = folder / track_file(data.text(data.follow(labels + song * 4)))
            shutil.copy2(source, target)
            tracks.append(target)
        archive = disc_file(files, data.text(data.follow(desc + Mex.desc_file)))
        base = base_at(data.word(desc + Mex.desc_init))
        init = Init()
        if base[0] == SKY_BASE:
            init.sky = descriptor_sky(data, desc)
        if "grFunction" in Archive(archive).symbols:
            init = file_init(Archive(archive))
        packs.append(
            Pack(
                name=name,
                base=base,
                hazards=False,
                archive=archive,
                icon=folder / "icon.png",
                banner=folder / "banner.png",
                tracks=tracks,
                init=init,
                joints=descriptor_joints(data, desc),
            )
        )
    return packs


def find_packs(root: Path) -> list:
    builds = sorted(root.rglob(MEX_DATA))
    if builds:
        return mex_packs(builds[0].parent, root)
    packs = []
    seen = set()
    readers = (("stage.json", json_pack), ("stage.yml", yml_pack))
    folders = [root, *sorted(path for path in root.rglob("*") if path.is_dir())]
    for marker, reader in readers:
        for folder in folders:
            if (folder / marker).exists():
                packs.append(reader(folder, root))
    for folder in folders:
        if not any((folder / marker).exists() for marker, _ in readers):
            packs += bare_packs(folder, root)
    unique = []
    for pack in packs:
        digest = hashlib.sha1(pack.archive.read_bytes()).digest()
        if digest not in seen:
            seen.add(digest)
            unique.append(pack)
    for pack in unique:
        named = [
            path
            for path in sorted(root.rglob("*"))
            if path.is_dir() and path.name == pack.name and any(path.glob("*.hps"))
        ]
        sources = [pack.archive.parent, *named]
        if len(unique) == 1:
            sources.append(root)
        music = (sorted(source.glob("*.hps")) for source in sources)
        pack.tracks = next((tracks for tracks in music if tracks), [])
    return unique


def slug(name: str) -> str:
    return re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")


def toml_string(text: str) -> str:
    return json.dumps(text, ensure_ascii=False)


def init_toml(init: Init) -> str:
    lines = []
    if init.sets:
        lines += [
            "# the archive's own init code cannot run, a generic init creates",
            "# model sets 0 to sets - 1, lights is the set giving lights and fog",
            f"sets = {init.sets}",
            f"lights = {init.lights}",
            "# sets the init binds collision for, the others only animate",
            f"collision = {init.collision}",
        ]
    if init.sky != NO_SET:
        lines += ["# model set drawn as the far backdrop", f"sky = {init.sky}"]
    if init.respawn:
        lines += ["# the archive's init changes respawns", "respawn = true"]
    return "".join(f"{line}\n" for line in lines)


def save_pack(pack: Pack) -> None:
    name = slug(pack.name)
    if not name:
        raise PackError(f"{pack.name!r} gives no folder name, rename the stage")
    folder = STAGES_DIR / name
    folder.mkdir(parents=True, exist_ok=True)
    for stale in [*folder.glob("*.dat"), *folder.glob("*.hps")]:
        stale.unlink()
    shutil.copy2(pack.archive, folder / pack.archive.name)
    if pack.base[1] not in stage_kinds(folder / pack.archive.name):
        retarget(folder / pack.archive.name, pack.base[1])
    if pack.joints:
        bind_joints(folder / pack.archive.name, pack.joints)
    arts = (
        (pack.icon, "icon.png", ICON_SIZE),
        (pack.banner, "banner.png", BANNER_SIZE),
    )
    for source, name, size in arts:
        if source is not None:
            write_png(folder / name, read_png(source).fit(*size))
    for track in pack.tracks:
        shutil.copy2(track, folder / track.name)
    (folder / "stage.toml").write_text(
        f"name = {toml_string(pack.name)}\n"
        f"# stage the archive is built on: {pack.base[3]}\n"
        f"base = {toml_string(pack.base[0])}\n"
        f"# true keeps that stage's hazards\n"
        f"hazards = {str(pack.hazards).lower()}\n"
        f"# sort group on the stage select page, one of {', '.join(GROUPS)}\n"
        f"group = {toml_string(DEFAULT_GROUP)}\n"
        f"{init_toml(pack.init)}",
        encoding="utf-8",
    )
    print(
        f"imported {pack.name} into {folder.relative_to(ROOT)}:"
        f" base {pack.base[3]}, {len(pack.tracks)} tracks"
    )


def import_packs(sources: list) -> None:
    for source in sources:
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            unpack(Path(source).expanduser(), root)
            packs = find_packs(root)
            if not packs:
                raise PackError(f"{source}: no stage archive found")
            for pack in packs:
                save_pack(pack)


def list_stages() -> None:
    for index, stage in enumerate(load_stages()):
        print(
            f"{index:02d} {stage.name}: {stage.folder.name}, group {GROUPS[stage.group]},"
            f" base {stage.base[3]}, {len(stage.tracks)} tracks"
        )


def main() -> None:
    parser = argparse.ArgumentParser(description="custom stage packs")
    commands = parser.add_subparsers(dest="command", required=True)
    importer = commands.add_parser("import", help="copy packs into stages/")
    importer.add_argument("sources", nargs="+")
    commands.add_parser("build", help="install stages/ into game/files")
    commands.add_parser("list", help="show the stage order")
    args = parser.parse_args()
    try:
        if args.command == "import":
            import_packs(args.sources)
        elif args.command == "build":
            build()
        else:
            list_stages()
    except PackError as error:
        sys.exit(f"stagepack: {error}")


if __name__ == "__main__":
    main()
