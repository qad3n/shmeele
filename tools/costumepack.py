#!/usr/bin/env python3

"""Import costume packs and install them as extra costume slots.

A pack lives in costumes/<folder>/ with one costume archive named after the
vanilla costume it recolors (PlFxNr.dat or Nucleus style PlFxNrMod.dat), plus
csp.png (136x188 portrait) and stc.png (24x24 stock icon). Build checks that the
archive keeps its base costume's bones, mesh, weights and display lists byte for
byte, so only textures and colors can differ, then writes it to game/files under
a name the mod owns. No vanilla file is replaced.
"""

import argparse
import bisect
import math
import re
import shutil
import struct
import sys
import tempfile
from dataclasses import dataclass, replace
from pathlib import Path
from typing import ClassVar

import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

import stagepack

ROOT = Path(__file__).resolve().parent.parent
COSTUMES_DIR = ROOT / "costumes"
FILES_DIR = stagepack.FILES_DIR
AUDIO_DIR = stagepack.AUDIO_DIR

LIST_FILE = "MdCoList.dat"
LIST_SYMBOL = "modCostumeList"
CSP_FILE = "MnSlCoMd.dat"
STOCK_FILE = "IfCoMd.dat"
COSTUME_FILE = "Pl{code}Md{index:04d}.dat"
COSTUME_GLOB = "Pl[A-Z][a-z]Md[0-9]*.dat"
COSTUME_NAME = re.compile(r"^Pl([A-Z][a-z])([A-Z][a-z])(?:Mod)?\.dat$")
CSP_NAME = "csp.png"
STOCK_NAME = "stc.png"
TINT_NAME = "tint.txt"
OUTLINE_NAME = "outline.txt"
VOICE_NAME = "voice.txt"
# sound bank a voice.txt names for a fighter, rows in kPairs
VOICES = {
    ("Dr", "Luigi"): 17,
    ("Fx", "Wolf"): 55,
    ("Ms", "Lucina"): 56,
    ("Pe", "Daisy"): 57,
    ("Ns", "Lucas"): 58,
    ("Mt", "Shadow Mewtwo"): 59,
    ("Kp", "Blastoise"): 60,
    ("Pk", "Raichu"): 61,
}
# the sound bank a voice with clips of its own is cut from
VOICE_BANK = "voice.ssm"
# stars that hang in the world and slide over the costume, see add_layer
DRIFT_NAME = "drift.png"
# a metal reflection that turns with the costume, see add_layer
SHINE_NAME = "shine.png"
# the result screen keeps a costume id in 6 bits
SLOT_LIMIT = 64
FILE_SIZE = 16
# root symbol count in an archive header
ROOT_COUNT = 0x0C


@dataclass(frozen=True)
class Character:
    code: str
    name: str
    ckind: int  # CharacterKind of the select screen icon
    kind: int  # FighterKind
    colors: tuple  # vanilla costume codes in costume id order
    # every costume wears the first one's file and only a body color differs
    tinted: bool = False


CHARACTERS = [
    Character("Mr", "Mario", 0x08, 0x00, ("Nr", "Ye", "Bk", "Bu", "Gr")),
    Character("Fx", "Fox", 0x02, 0x01, ("Nr", "Or", "La", "Gr")),
    Character("Ca", "Captain Falcon", 0x00, 0x02, ("Nr", "Gy", "Re", "Wh", "Gr", "Bu")),
    Character("Dk", "Donkey Kong", 0x01, 0x03, ("Nr", "Bk", "Re", "Bu", "Gr")),
    Character("Kb", "Kirby", 0x04, 0x04, ("Nr", "Ye", "Bu", "Re", "Gr", "Wh")),
    Character("Kp", "Bowser", 0x05, 0x05, ("Nr", "Re", "Bu", "Bk")),
    Character("Lk", "Link", 0x06, 0x06, ("Nr", "Re", "Bu", "Bk", "Wh")),
    Character("Sk", "Sheik", 0x12, 0x07, ("Nr", "Re", "Bu", "Gr", "Wh")),
    Character("Ns", "Ness", 0x0B, 0x08, ("Nr", "Ye", "Bu", "Gr")),
    Character("Pe", "Peach", 0x0C, 0x09, ("Nr", "Ye", "Wh", "Bu", "Gr")),
    Character("Pp", "Popo", 0x0E, 0x0A, ("Nr", "Gr", "Or", "Re")),
    Character("Nn", "Nana", 0x0E, 0x0B, ("Nr", "Ye", "Aq", "Wh")),
    Character("Pk", "Pikachu", 0x0D, 0x0C, ("Nr", "Re", "Bu", "Gr")),
    Character("Ss", "Samus", 0x10, 0x0D, ("Nr", "Pi", "Bk", "Gr", "La")),
    Character("Ys", "Yoshi", 0x11, 0x0E, ("Nr", "Re", "Bu", "Ye", "Pi", "Aq")),
    Character("Pr", "Jigglypuff", 0x0F, 0x0F, ("Nr", "Re", "Bu", "Gr", "Ye")),
    Character("Mt", "Mewtwo", 0x0A, 0x10, ("Nr", "Re", "Bu", "Gr")),
    Character("Lg", "Luigi", 0x07, 0x11, ("Nr", "Wh", "Aq", "Pi")),
    Character("Ms", "Marth", 0x09, 0x12, ("Nr", "Re", "Gr", "Bk", "Wh")),
    Character("Zd", "Zelda", 0x12, 0x13, ("Nr", "Re", "Bu", "Gr", "Wh")),
    Character("Cl", "Young Link", 0x15, 0x14, ("Nr", "Re", "Bu", "Wh", "Bk")),
    Character("Dr", "Dr. Mario", 0x16, 0x15, ("Nr", "Re", "Bu", "Gr", "Bk")),
    Character("Fc", "Falco", 0x14, 0x16, ("Nr", "Re", "Bu", "Gr")),
    Character("Pc", "Pichu", 0x18, 0x17, ("Nr", "Re", "Bu", "Gr")),
    Character("Gw", "Mr. Game & Watch", 0x03, 0x18, ("Nr", "Re", "Bu", "Gr"), True),
    Character("Gn", "Ganondorf", 0x19, 0x19, ("Nr", "Re", "Bu", "Gr", "La")),
    Character("Fe", "Roy", 0x17, 0x1A, ("Nr", "Re", "Bu", "Gr", "Ye")),
]
CHARACTER_BY_CODE = {character.code: character for character in CHARACTERS}
# fighter an icon shows on the select screen when two share it: zelda, popo
ICON_FACES = {0x12: 0x13, 0x0E: 0x0A}


@dataclass(frozen=True)
class Art:
    name: str
    size: tuple
    colors: int
    texture_format: int


class TextureFormat:
    I4 = 0
    I8 = 1
    IA4 = 2
    IA8 = 3
    RGB565 = 4
    RGB5A3 = 5
    RGBA8 = 6
    C4 = 8
    C8 = 9
    C14X2 = 10
    CMPR = 14


class TlutFormat:
    IA8 = 0
    RGB565 = 1
    RGB5A3 = 2


# block width, block height and bits per texel by texture format
TEXTURE_TILES = {
    TextureFormat.I4: (8, 8, 4),
    TextureFormat.I8: (8, 4, 8),
    TextureFormat.IA4: (8, 4, 8),
    TextureFormat.IA8: (4, 4, 16),
    TextureFormat.RGB565: (4, 4, 16),
    TextureFormat.RGB5A3: (4, 4, 16),
    TextureFormat.RGBA8: (4, 4, 32),
    TextureFormat.C4: (8, 8, 4),
    TextureFormat.C8: (8, 4, 8),
    TextureFormat.C14X2: (4, 4, 16),
    TextureFormat.CMPR: (8, 8, 4),
}
GX_C14X2_MASK = 0x3FFF
RGB5A3_OPAQUE = 0x8000
QUANTIZE_PASSES = 8
CSP_ART = Art(CSP_NAME, (136, 188), 256, TextureFormat.C8)
STOCK_ART = Art(STOCK_NAME, (24, 24), 16, TextureFormat.C4)
# asterisk stamped on every installed portrait, # is its face and o its outline
MARK = (
    "...oooo...",
    "...o##o...",
    "oooo##oooo",
    "o##o##o##o",
    "o########o",
    "oo######oo",
    ".oo####oo.",
    "oo######oo",
    "o########o",
    "o##o##o##o",
    "oooo##oooo",
    "...o##o...",
    "...oooo...",
)
MARK_COLORS = {"#": (255, 255, 255, 255), "o": (24, 24, 24, 255)}
# top right corner of the door, the team button covers it in team battle
MARK_PLACE = (123, 3)
TINT_SIZE = 4
ROW_SIZE = 4 + FILE_SIZE + TINT_SIZE * 2 + 4
TABLE_SIZE = 8


# game and watch's body colors by costume and his one outline color,
# x4_GAMEWATCH_COLOR and x14_GAMEWATCH_OUTLINE in his fighter attributes
class Tint:
    FILE = "PlGw.dat"
    SYMBOL = "ftDataGamewatch"
    EXT_ATTR = 0x04
    COLORS = 0x04
    OUTLINE = 0x14


class Offset:
    JOINT_FLAGS = 0x04
    JOINT_CHILD = 0x08
    JOINT_NEXT = 0x0C
    JOINT_DOBJ = 0x10
    JOINT_SRT = 0x14
    JOINT_MTX = 0x38
    JOINT_ROBJ = 0x3C
    DOBJ_NEXT = 0x04
    DOBJ_POBJ = 0x0C
    POBJ_NEXT = 0x04
    POBJ_VTX = 0x08
    POBJ_FLAGS = 0x0C
    POBJ_DISPLAY_COUNT = 0x0E
    POBJ_DISPLAY = 0x10
    POBJ_UNION = 0x14
    VTX_TYPE = 0x04
    VTX_ARRAY = 0x14
    DOBJ_MOBJ = 0x08
    MOBJ_TOBJ = 0x08
    TOBJ_NEXT = 0x04
    TOBJ_SRC = 0x0C
    TOBJ_SRT = 0x10
    TOBJ_WRAP = 0x34
    TOBJ_REPEAT = 0x3C
    TOBJ_FLAGS = 0x40
    TOBJ_IMAGE = 0x4C
    TOBJ_TLUT = 0x50
    IMAGE_SIZE = 0x04
    IMAGE_FORMAT = 0x08
    TLUT_FORMAT = 0x04
    TLUT_COUNT = 0x0C
    MOBJ_MATERIAL = 0x0C


JOINT_SIZE = 0x40
DOBJ_SIZE = 0x10
SRT_SIZE = 0x24
MTX_SIZE = 0x30
VTX_SIZE = 0x18
VTX_DESC = 0x10
DISPLAY_BLOCK = 0x20
WEIGHT_SIZE = 8
SRT_DRIFT = 1e-4
JOINT_SPLINE = 1 << 14
# lighting, texgen, specular and the opaque, translucent and cutout render
# passes only change how a bone's meshes draw, every other bit drives the engine
JOINT_LOOK = 1 << 7 | 1 << 8 | 1 << 16 | 7 << 18 | 7 << 28
JOINT_PTCL = 1 << 5
TEX_COORD_MASK = 0xF
TEX_REFLECTION = 1
# a layer the light adds as a highlight
TEX_GLARE = 1 << 5
POBJ_SHAPEANIM = 1 << 12
POBJ_ENVELOPE = 1 << 13
GX_VA_NULL = 0xFF
GX_VA_PNMTXIDX = 0
JOINT_SKELETON_ROOT = 1 << 1
# SetupEnvelopeModelMtx treats a weight within float epsilon of 1 as whole
WHOLE_WEIGHT = 1.0 - 1.2e-7
# a vertex's matrix index counts rows of matrix memory, three per matrix
GX_MTX_ROWS = 3
# vertex colors are paint, every other attribute is shape
GX_VA_COLORS = (11, 12)
OPAQUE = 0xE0
# ambient, diffuse and specular rgba, alpha and shininess follow
MATERIAL_COLORS = 3
GX_TG_TEX0 = 4
GX_TEX_COORDS = 8
GX_VA_TEXMTX_LAST = 8
GX_VA_POS = 9
GX_VA_NRM = 10
GX_VA_TEX0 = 13
GX_VA_TEX = tuple(range(GX_VA_TEX0, GX_VA_TEX0 + GX_TEX_COORDS))
GX_DIRECT = 1
GX_MIRROR = 2
GX_INDEX8 = 2
GX_INDEX16 = 3
GX_INDEX_SIZES = {GX_INDEX8: 1, GX_INDEX16: 2}
GX_F32 = 4
GX_PRIMITIVE_MASK = 0xF8
GX_COMPONENT_CODES = "BbHhf"
GX_COMPONENT_SIZES = (1, 1, 2, 2, 4)
GX_COLOR_SIZES = (2, 3, 4, 2, 3, 4)
GX_COMPONENTS = {
    GX_VA_POS: (2, 3),
    GX_VA_NRM: (3, 9, 9),
    **{attr: (1, 2) for attr in GX_VA_TEX},
}
# texture bake tuning, distances are a fraction of the model's size
SAMPLE_SPACING = 0.003
SAMPLE_STEPS_MAX = 32
NEAREST = 8
FACING_DOT = -0.2
FACING_PENALTY = 10
EDGE_SLACK = 0.01
ALPHA_CUT = 128
PCA_STEPS = 8
REFINE_STEPS = 2
CMPR_WEIGHTS = (1.0, 0.0, 5 / 8, 3 / 8)
TWIN_MATCH = 0.85
LOCAL_GAP = 4
# a part a re-export remodelled, like a reshaped hat, still pairs on any bone
REMODEL_REACH = 4
OWN_SHARE = 0.5
TWIN_SLOT_BONUS = 0.05


# an m-ex costume's extras under its mexCostume root: its own body parts
# table and accessory models drawn on a bone, mirrored in dress.c
class Dress:
    ROOT = "mexCostume"
    PARTS = 0x00
    MATERIALS = 0x04
    COUNT = 0x08
    ACCESSORIES = 0x0C
    JOINT = 0x00
    BONE = 0x04
    DYNAMICS_COUNT = 0x08
    DYNAMICS = 0x0C
    ACCESSORY_PARTS = 0x10
    HITS_COUNT = 0x18
    # mirrors kAccessories and kDynamics
    ACCESSORY_MAX = 2
    DYNAMICS_MAX = 4
    # ftParts_8007487C asserts past 11 models, fighter and accessory dobj lists
    # hold 124 and 32
    MODELS_MAX = 11
    BODY_DOBJS = 124
    ACCESSORY_DOBJS = 32
    LOOKUPS = 4
    LOOKUP_SIZE = 8


# one more texture at the end of each mesh's own, only in the installed copy
class Extra:
    # matches no texture animation and no texture of a costume
    ID = 7
    # mirrors kLayer in drift.c, the game numbers a costume's
    # textures to find the animated ones and must not count this one
    MARK = 1 << 30
    DESC = ">4I9f2I2B2xIfI4I"
    IMAGE = ">I2H2I2f"
    ALIGN = 0x20
    FTDATA_PARTS = 0x08
    GX_VA_TEX0MTXIDX = 1
    GX_REPEAT = 1
    GX_LINEAR = 1


@dataclass(frozen=True)
class Overlay:
    name: str
    # texture coordinate source, light stage and color operation
    flags: int
    # rotation, scale and translation
    transform: tuple
    wrap: int
    # matrix memory row its first bone matrix sits in
    matrix: int
    # rows of the fighter's parts table that wear it, high poly 0 and low poly 1
    models: tuple
    says: str


# side of the star tile in world units
DRIFT_TILE = 14.0
# the projection divides by depth, from this far away that does nothing
DRIFT_DEPTH = 1e5
OVERLAYS = (
    # projected from the world position of each vertex, added over the lit color
    # and moved a little every frame by drift.c
    Overlay(
        DRIFT_NAME,
        3 | 1 << 7 | 7 << 16,
        (0.0, 0.0, 0.0, DRIFT_TILE, DRIFT_TILE, 1 / DRIFT_DEPTH, 0.0, 0.0, DRIFT_DEPTH),
        Extra.GX_REPEAT,
        0,
        (0,),
        "wears drifting stars",
    ),
    # looked up by the normal of each vertex as the camera sees it and multiplied
    # with the lit color, like the game's own metal material but with no specular
    # light, which would wash out the dark swirls
    Overlay(
        SHINE_NAME,
        TEX_REFLECTION | 1 << 7 | 4 << 16,
        (0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0),
        0,
        30,
        (0, 1),
        "wears a reflection",
    ),
)


# the tables of a fighter's Pl<Ch>.dat that name its costumes' meshes
class FighterData:
    MODEL = 0x08
    PARTS = 0x04
    TOBJ_COUNT = 0x08
    TOBJS = 0x0C
    METAL_LOOKUP = 2


MATANIM_JOINT = ">3I"
MATANIM_JOINT_LIST = 0x08
MATANIM_SIZE = 0x10
MATANIM_LINKS = (0x04, 0x08, 0x0C)
MATANIM_TEXANIM = 0x08
TEXANIM_IMAGES = 0x0C
TEXANIM_COUNT = 0x14
# farthest a rigged vertex may land from where the pack drew it, bind matrices
# in shipped costumes are off their own bones by up to 0.04
RIG_DRIFT = 0.05
# diffuse color in a material, and the one nearly every vanilla fighter mesh has
DIFFUSE = 0x04
SPECULAR = 0x08
FIGHTER_DIFFUSE = 0xB3B3B3FF


@dataclass(frozen=True)
class Tone:
    """New colors for one mesh's texture, every texel in reach takes the color
    its own brightness has on the ramp, so the drawing stays."""

    mesh: int
    ramp: tuple  # brightness and color rows, dark to light
    box: tuple = ()  # left, top, right, bottom in texels, empty takes all
    vivid: tuple = (0.0, 1.0)  # saturation the texels must have
    light: tuple = (0, 255)  # brightness the texels must have


@dataclass(frozen=True)
class Rig:
    """How a model built on another fighter's skeleton moves onto the base's.
    Mesh numbers are the pack's own."""

    bones: tuple  # base bone each pack bone's vertices ride
    # mesh order that puts the eyes on the base's texture numbers, empty finds it
    order: tuple = ()
    # empty for a pack that kept the base's mesh numbers, it takes the base's
    # table, otherwise a mesh in no row is left out
    high: tuple = ()
    low: tuple = ()
    kept: tuple = ()  # stays visible over the metal model
    # pack meshes with the textures the base animates, in the order it lists them,
    # empty when they already have the base's texture numbers
    eyes: tuple = ()
    # pack bone whose shift onto the base's bone each pack bone's vertices take,
    # for a pack built to other proportions, empty leaves the model as drawn
    fit: tuple = ()
    # whether the base's metal model draws, off when the kept meshes are the
    # whole body, which the game shades as metal by itself
    metal: bool = True
    # meshes that look washed out under a full white diffuse color, they take
    # the one vanilla fighters have
    dim: tuple = ()
    # parts whose colors the pack got wrong, in pack mesh numbers
    tones: tuple = ()
    # highlight color and the pack meshes that take it
    shines: tuple = ()


# wolf as star fox assault draws him, read off its official render
WOLF_FUR = (
    (0, "#000000"),
    (26, "#22232e"),
    (55, "#4c4e61"),
    (100, "#77798c"),
    (160, "#a9a8b6"),
    (205, "#d2d0da"),
    (255, "#f0eef6"),
)
WOLF_VEST = ((0, "#0d1016"), (20, "#24304a"), (41, "#425676"), (60, "#6f8cb8"))
WOLF_SUIT = ((0, "#0b0b0d"), (12, "#1c1d22"), (24, "#2c2e36"), (45, "#484a55"))
WOLF_BOOTS = (
    (0, "#08080a"),
    (45, "#19191d"),
    (90, "#2d2d33"),
    (140, "#53545e"),
    (220, "#85868f"),
)
WOLF_PANTS = ((0, "#0e0e10"), (15, "#1a1b1e"), (33, "#2d2f34"), (60, "#50525b"))
WOLF_TONES = (
    # the mouth is the only vivid part of the head
    Tone(3, WOLF_FUR, vivid=(0.0, 0.2)),
    Tone(9, WOLF_FUR),
    # iris, then the white of the eye and the fur around it
    Tone(
        7,
        ((0, "#08080a"), (12, "#4b3a52"), (28, "#7d6184"), (60, "#a487aa")),
        vivid=(0.62, 1.0),
    ),
    Tone(7, WOLF_FUR, vivid=(0.0, 0.62)),
    # the vest, its lining and its zipper, then the sleeves
    Tone(54, WOLF_VEST, box=(0, 0, 256, 128)),
    Tone(54, WOLF_VEST, box=(128, 128, 256, 256)),
    Tone(
        54,
        ((0, "#0a0a0c"), (90, "#4a5268"), (160, "#8a90a4"), (255, "#e2e4ec")),
        box=(0, 128, 64, 256),
    ),
    Tone(54, WOLF_SUIT, box=(64, 128, 128, 256)),
    Tone(4, ((0, "#0c0d11"), (16, "#212a37"), (30, "#2f3d51")), box=(0, 0, 128, 128)),
    Tone(6, ((0, "#241c40"), (128, "#7b66cf"), (200, "#ae8dfe"), (255, "#e6dcff"))),
    Tone(10, ((0, "#08080a"), (13, "#21201f"), (45, "#4c4858"), (90, "#8d85a8"))),
    Tone(11, WOLF_PANTS),
    Tone(12, WOLF_PANTS),
    *(Tone(mesh, WOLF_BOOTS) for mesh in (13, 15, 17, 19)),
    *(
        Tone(mesh, ((0, "#08080a"), (50, "#2a2b31"), (75, "#4a4c58"), (190, "#c5c3d0")))
        for mesh in (23, 25)
    ),
    Tone(27, WOLF_SUIT),
    Tone(
        52,
        ((0, "#1a1916"), (60, "#5c5846"), (105, "#a39d7c"), (140, "#cfc89c")),
        box=(106, 106, 128, 128),
    ),
)
# the pack's highlights are tan on the boots and gold on the shoulder pads
WOLF_SHINES = (
    ("#40414a", (*range(13, 21), 31, 32, 33, 50, 51)),
    ("#a09a78", (52,)),
)
# bowser's moves bare the openings of the shell and the pack paints those black
BLASTOISE_TONES = tuple(
    Tone(7, ((0, "#3a82b8"),), box, light=(0, 45))
    for box in ((100, 0, 119, 34), (214, 0, 250, 40))
)

# dr. mario's moves never turn bones 21, 24 and 45, luigi's cuffs and head top,
# so those ride the hands and the head like dr. mario's own
RIGS = {
    ("Dr", "PlyLuigi5K_Share_joint"): Rig(
        bones=(
            *range(21),
            10,
            22,
            23,
            23,
            *range(25, 45),
            33,
            51,
            *range(52, 58),
            *range(68, 74),
            84,
            85,
        ),
        order=(*range(10), 12, 11, 13, 14, 15, 10, *range(16, 53)),
        high=(*range(31), *range(47, 53)),
        low=tuple(range(31, 47)),
        kept=tuple(range(49, 53)),
    ),
    # wolf is fox with longer limbs and a collar bone, 71, that rides the chest.
    # his eye bones sit higher in the head than fox's, so they shift with it
    ("Fx", "PlyWolf5K_Share_joint"): Rig(
        bones=(*range(71), 22, 71, 72),
        order=(*range(7), *range(8, 15), 7, *range(15, 23), 35)
        + (*range(23, 35), *range(36, 55)),
        high=(*range(29), *range(51, 55)),
        low=tuple(range(29, 51)),
        # fox's metal head is open where his headset sits
        kept=(*range(29), *range(51, 55)),
        metal=False,
        # the jacket and its sleeves
        dim=(4, 21, 22, 29, 38, 39, 42, 43, 53, 54),
        fit=(*range(47), 41, 41, 41, *range(50, 71), 22, 0, 0),
        tones=WOLF_TONES,
        shines=WOLF_SHINES,
    ),
    # these three were built on the base's own bones and mesh numbers
    ("Ca", "PlyBloodFalcon5K_Share_joint"): Rig(bones=tuple(range(63)), metal=False),
    ("Ms", "PlyLucina5K_Share_joint"): Rig(bones=tuple(range(90)), metal=False),
    ("Pe", "PlyDaisy5K_Share_joint"): Rig(bones=tuple(range(114)), metal=False),
    # lucas has a hair bone, 29, its tip and two neck marks ness lacks, and no
    # backpack bone
    ("Ns", "PlyLucas5K_Share_joint"): Rig(
        bones=(*range(29), 24, 24, *range(29, 46), 5, 5, *range(47, 63)),
        eyes=(7, 6),
        high=tuple(range(32)),
        low=tuple(range(32, 61)),
        metal=False,
        fit=(*range(29), 24, 24, *range(31, 48), 5, 5, *range(50, 66)),
    ),
    # meshes 26 to 37 are the armor of his mega form
    ("Mt", "PlyShadowMewtwo5K_Share_joint"): Rig(
        bones=tuple(range(68)),
        eyes=(1, 10, 0, 11),
        high=tuple(range(26)),
        low=tuple(range(38, 58)),
        metal=False,
        fit=tuple(range(68)),
    ),
    # the lower jaw, 54, stays on the head or the mouth would tear
    ("Kp", "PlyBlastoise5K_Share_joint"): Rig(
        bones=tuple(range(76)),
        metal=False,
        fit=(*range(54), 48, *range(55, 76)),
        tones=BLASTOISE_TONES,
    ),
    # the ears, 17, 18, 20 and 21, stay where raichu's head has them
    ("Pk", "PlyRaichu5K_Share_joint"): Rig(
        bones=tuple(range(53)),
        eyes=(2, 3),
        high=tuple(range(10)),
        low=tuple(range(10, 17)),
        metal=False,
        fit=(*range(17), 14, 14, 19, 14, 14, *range(22, 53)),
    ),
}


# one error for every pack tool, the shared stagepack helpers raise it too
PackError = stagepack.PackError


@dataclass
class Costume:
    folder: Path
    archive: Path
    character: Character
    base: int
    tint: bytes = bytes(TINT_SIZE)
    outline: bytes = bytes(TINT_SIZE)
    voice: int = 0
    slot: int = 0

    @property
    def bank(self) -> Path:
        return self.folder / VOICE_BANK


class Archive:
    def __init__(self, path: Path):
        data = path.read_bytes()
        try:
            _, body, relocs, roots, refs = struct.unpack_from(">5I", data)
            table = stagepack.ARCHIVE_HEADER + body
            self.body = data[stagepack.ARCHIVE_HEADER : table]
            self.relocs = set(struct.unpack_from(f">{relocs}I", data, table))
            entries = table + relocs * 4
            names = entries + (roots + refs) * 8
            self.roots = {}
            for i in range(roots):
                offset, name = struct.unpack_from(">II", data, entries + i * 8)
                end = data.index(b"\0", names + name)
                self.roots[data[names + name : end].decode()] = offset
        except (struct.error, ValueError, UnicodeDecodeError) as error:
            raise PackError(f"{path.name}: not an HSD archive ({error})") from error
        targets = {self.word(offset) for offset in self.relocs}
        self.ends = sorted(targets | set(self.roots.values()) | {len(self.body)})
        self.bind = {}

    def word(self, offset: int) -> int:
        return struct.unpack_from(">I", self.body, offset)[0]

    def half(self, offset: int) -> int:
        return struct.unpack_from(">H", self.body, offset)[0]

    def pointer(self, offset: int) -> int:
        return self.word(offset) if offset in self.relocs else 0

    def raw(self, offset: int, size: int) -> bytes:
        return self.body[offset : offset + size]

    # a block runs to the next address anything points at
    def extent(self, offset: int) -> int:
        return self.ends[bisect.bisect_right(self.ends, offset)] - offset

    def joint(self) -> str:
        found = [name for name in self.roots if name.endswith("_Share_joint")]
        if len(found) != 1:
            raise PackError(f"expected one *_Share_joint root, found {found}")
        return found[0]

    def worlds(self) -> dict:
        """Bind pose world matrix of every bone, by joint offset."""
        if not self.bind:
            self.bind = dict(placed(self, self.roots[self.joint()], np.eye(4), []))
        return self.bind

    def joints(self, offset: int, found: list) -> list:
        while offset:
            found.append(offset)
            self.joints(self.pointer(offset + Offset.JOINT_CHILD), found)
            offset = self.pointer(offset + Offset.JOINT_NEXT)
        return found


class Shape:
    """Walks a vanilla costume and a recolor side by side, any shape change raises."""

    def __init__(self, vanilla: Archive, costume: Archive, meshes: bool = True):
        self.vanilla = vanilla
        # a dressed costume brings its own meshes and only its skeleton must match
        self.with_meshes = meshes
        self.costume = costume
        self.vanilla_joints = vanilla.joints(vanilla.roots[vanilla.joint()], [])
        self.costume_joints = costume.joints(costume.roots[costume.joint()], [])
        if len(self.vanilla_joints) != len(self.costume_joints):
            raise PackError("bone count differs from the base costume")
        self.vanilla_index = {offset: i for i, offset in enumerate(self.vanilla_joints)}
        self.costume_index = {offset: i for i, offset in enumerate(self.costume_joints)}
        # costume offsets and the base's bytes that put its engine bits and,
        # for a dressed costume, its exact bone transforms back
        self.repairs = []

    def check(self) -> None:
        for index, (left, right) in enumerate(
            zip(self.vanilla_joints, self.costume_joints)
        ):
            self.joint(index, left, right)

    def same(self, left: int, right: int, size: int, what: str) -> None:
        if self.vanilla.raw(left, size) != self.costume.raw(right, size):
            raise PackError(f"{what} differs from the base costume")

    def pair(self, left: int, right: int, what: str) -> tuple:
        if bool(left) != bool(right):
            raise PackError(f"{what} count differs from the base costume")
        return left, right

    def joint(self, index: int, left: int, right: int) -> None:
        bone = f"bone {index}"
        engine = self.vanilla.word(left + Offset.JOINT_FLAGS) & ~JOINT_LOOK
        flags = self.costume.word(right + Offset.JOINT_FLAGS)
        if flags & ~JOINT_LOOK != engine:
            word = struct.pack(">I", engine | flags & JOINT_LOOK)
            self.repairs.append((right + Offset.JOINT_FLAGS, word))
        if self.with_meshes:
            self.same(left + Offset.JOINT_SRT, right + Offset.JOINT_SRT, SRT_SIZE, bone)
        else:
            self.transform(left + Offset.JOINT_SRT, right + Offset.JOINT_SRT, bone)
        self.pair(
            self.vanilla.pointer(left + Offset.JOINT_ROBJ),
            self.costume.pointer(right + Offset.JOINT_ROBJ),
            f"{bone} constraint",
        )
        if not self.with_meshes:
            return
        matrices = self.pair(
            self.vanilla.pointer(left + Offset.JOINT_MTX),
            self.costume.pointer(right + Offset.JOINT_MTX),
            f"{bone} bind matrix",
        )
        if matrices[0]:
            self.same(*matrices, MTX_SIZE, f"{bone} bind matrix")
        if self.vanilla.word(left + Offset.JOINT_FLAGS) & (JOINT_SPLINE | JOINT_PTCL):
            return
        left = self.vanilla.pointer(left + Offset.JOINT_DOBJ)
        right = self.costume.pointer(right + Offset.JOINT_DOBJ)
        while left or right:
            self.pair(left, right, f"{bone} mesh")
            self.meshes(
                self.vanilla.pointer(left + Offset.DOBJ_POBJ),
                self.costume.pointer(right + Offset.DOBJ_POBJ),
                bone,
            )
            left = self.vanilla.pointer(left + Offset.DOBJ_NEXT)
            right = self.costume.pointer(right + Offset.DOBJ_NEXT)

    # re-exports round bone transforms, the base's exact ones go back in
    # because the hurtboxes ride them
    def transform(self, left: int, right: int, bone: str) -> None:
        vanilla = self.vanilla.raw(left, SRT_SIZE)
        costume = self.costume.raw(right, SRT_SIZE)
        if vanilla == costume:
            return
        drift = max(
            abs(a - b)
            for a, b in zip(
                struct.unpack(">9f", vanilla), struct.unpack(">9f", costume)
            )
        )
        if drift > SRT_DRIFT:
            raise PackError(f"{bone} transform differs from the base costume")
        self.repairs.append((right, vanilla))

    def meshes(self, left: int, right: int, bone: str) -> None:
        while left or right:
            self.pair(left, right, f"{bone} polygon")
            flags = self.vanilla.half(left + Offset.POBJ_FLAGS)
            self.same(left + Offset.POBJ_FLAGS, right + Offset.POBJ_FLAGS, 4, bone)
            count = self.vanilla.half(left + Offset.POBJ_DISPLAY_COUNT)
            self.same(
                self.vanilla.pointer(left + Offset.POBJ_DISPLAY),
                self.costume.pointer(right + Offset.POBJ_DISPLAY),
                count * DISPLAY_BLOCK,
                f"{bone} display list",
            )
            self.vertices(
                self.vanilla.pointer(left + Offset.POBJ_VTX),
                self.costume.pointer(right + Offset.POBJ_VTX),
                bone,
            )
            self.skin(
                flags,
                self.vanilla.pointer(left + Offset.POBJ_UNION),
                self.costume.pointer(right + Offset.POBJ_UNION),
                bone,
            )
            left = self.vanilla.pointer(left + Offset.POBJ_NEXT)
            right = self.costume.pointer(right + Offset.POBJ_NEXT)

    def vertices(self, left: int, right: int, bone: str) -> None:
        while True:
            attribute = self.vanilla.word(left)
            self.same(left, right, 4, f"{bone} vertex format")
            if attribute == GX_VA_NULL:
                return
            self.same(left + 4, right + 4, VTX_DESC, f"{bone} vertex format")
            if attribute not in GX_VA_COLORS:
                data = (
                    self.vanilla.pointer(left + Offset.VTX_ARRAY),
                    self.costume.pointer(right + Offset.VTX_ARRAY),
                )
                size = min(self.vanilla.extent(data[0]), self.costume.extent(data[1]))
                self.same(*data, size, f"{bone} vertices")
            left += VTX_SIZE
            right += VTX_SIZE

    def skin(self, flags: int, left: int, right: int, bone: str) -> None:
        if flags & POBJ_SHAPEANIM:
            raise PackError(f"{bone} uses shape animation, not supported")
        if not flags & POBJ_ENVELOPE:
            self.pair(left, right, f"{bone} skin")
            if self.vanilla_index.get(left) != self.costume_index.get(right):
                raise PackError(f"{bone} skin differs from the base costume")
            return
        while True:
            envelopes = self.pair(
                self.vanilla.pointer(left),
                self.costume.pointer(right),
                f"{bone} envelope",
            )
            if not envelopes[0]:
                return
            self.weights(*envelopes, bone)
            left += 4
            right += 4

    def weights(self, left: int, right: int, bone: str) -> None:
        while True:
            joints = self.pair(
                self.vanilla.pointer(left),
                self.costume.pointer(right),
                f"{bone} weight",
            )
            if not joints[0]:
                return
            moved = self.vanilla_index[joints[0]] != self.costume_index[joints[1]]
            if moved:
                raise PackError(f"{bone} weights differ from the base costume")
            self.same(left + 4, right + 4, 4, f"{bone} weights")
            left += WEIGHT_SIZE
            right += WEIGHT_SIZE


@dataclass
class Layer:
    """One texture of a material, coord is the vertex attribute holding its uvs."""

    image: int
    texture_format: int
    width: int
    height: int
    wrap: tuple
    coord: int
    slot: int
    shift: tuple
    scale: tuple
    tlut: int = 0
    flags: int = 0


@dataclass
class Mesh:
    place: tuple
    dobj: int
    world: np.ndarray
    layers: list
    joint: int = 0


@dataclass
class Surface:
    """Triangles drawn with one layer, corners in model space."""

    place: tuple
    layer: Layer
    corners: np.ndarray
    coords: np.ndarray


def rotation(angles: tuple) -> np.ndarray:
    (cx, cy, cz), (sx, sy, sz) = np.cos(angles), np.sin(angles)
    x = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    y = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    z = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return z @ y @ x


def placed(archive: Archive, offset: int, parent: np.ndarray, found: list) -> list:
    """Joints in tree order with their bind pose world matrix."""
    while offset:
        values = struct.unpack_from(">9f", archive.body, offset + Offset.JOINT_SRT)
        local = np.eye(4)
        local[:3, :3] = rotation(values[0:3]) * np.array(values[3:6])
        local[:3, 3] = values[6:9]
        world = parent @ local
        found.append((offset, world))
        placed(archive, archive.pointer(offset + Offset.JOINT_CHILD), world, found)
        offset = archive.pointer(offset + Offset.JOINT_NEXT)
    return found


def layers(archive: Archive, material: int) -> list:
    found = []
    tobj = archive.pointer(material + Offset.MOBJ_TOBJ) if material else 0
    while tobj:
        transform = struct.unpack_from(">9f", archive.body, tobj + Offset.TOBJ_SRT)
        if any(transform[0:3]):
            raise PackError("a rotated texture is not supported")
        source = archive.word(tobj + Offset.TOBJ_SRC) - GX_TG_TEX0
        image = archive.pointer(tobj + Offset.TOBJ_IMAGE)
        width, height = struct.unpack_from(
            ">HH", archive.body, image + Offset.IMAGE_SIZE
        )
        texture_format = archive.word(image + Offset.IMAGE_FORMAT)
        wraps = struct.unpack_from(">II", archive.body, tobj + Offset.TOBJ_WRAP)
        found.append(
            Layer(
                archive.pointer(image),
                texture_format,
                width,
                height,
                wraps,
                GX_VA_TEX0 + source if 0 <= source < GX_TEX_COORDS else None,
                len(found),
                *texture_matrix(
                    transform, archive.raw(tobj + Offset.TOBJ_REPEAT, 2), wraps
                ),
                archive.pointer(tobj + Offset.TOBJ_TLUT),
                archive.word(tobj + Offset.TOBJ_FLAGS),
            )
        )
        tobj = archive.pointer(tobj + Offset.TOBJ_NEXT)
    return found


def texture_matrix(transform: tuple, repeat: bytes, wraps: tuple) -> tuple:
    """Shift and scale MakeTextureMtx in tobj.c puts on a layer's uvs."""
    scale = [
        0.0 if abs(size) < np.finfo(np.float32).eps else count / size
        for count, size in zip(repeat, transform[3:5])
    ]
    shift = [transform[6], transform[7]]
    if wraps[1] == GX_MIRROR and scale[1]:
        shift[1] += 1 / scale[1]
    return tuple(shift), tuple(scale)


def descriptors(archive: Archive, offset: int) -> list:
    found = []
    while archive.word(offset) != GX_VA_NULL:
        found.append(
            (archive.word(offset),)
            + struct.unpack_from(">IIIBxHI", archive.body, offset + Offset.VTX_TYPE)
        )
        offset += VTX_SIZE
    return found


def direct_size(descriptor: tuple) -> int:
    attribute, _, count, kind, *_ = descriptor
    if attribute <= GX_VA_TEXMTX_LAST:
        return 1
    if attribute in GX_VA_COLORS:
        return GX_COLOR_SIZES[kind]
    return GX_COMPONENTS[attribute][count] * GX_COMPONENT_SIZES[kind]


def vertex_size(descriptor: tuple) -> int:
    """Bytes one attribute takes per vertex in a display list."""
    return GX_INDEX_SIZES.get(descriptor[1]) or direct_size(descriptor)


def read_array(archive: Archive, descriptor: tuple, indices: np.ndarray) -> np.ndarray:
    attribute, _, count, kind, frac, stride, data = descriptor
    width = GX_COMPONENTS[attribute][count]
    code = GX_COMPONENT_CODES[kind] * width
    unique, inverse = np.unique(indices, return_inverse=True)
    values = np.array(
        [
            struct.unpack_from(f">{code}", archive.body, data + i * stride)
            for i in unique
        ],
        np.float64,
    ).reshape(-1, width)[inverse]
    return values if kind == GX_F32 else values / (1 << frac)


def triangles(archive: Archive, pobj: int) -> dict:
    """Corner values of every triangle in a polygon, by vertex attribute."""
    formats = descriptors(archive, archive.pointer(pobj + Offset.POBJ_VTX))
    cursor = archive.pointer(pobj + Offset.POBJ_DISPLAY)
    end = cursor + archive.half(pobj + Offset.POBJ_DISPLAY_COUNT) * DISPLAY_BLOCK
    corners = []
    while cursor < end and archive.body[cursor] != 0:
        primitive = archive.body[cursor] & GX_PRIMITIVE_MASK
        count = archive.half(cursor + 1)
        cursor += 3
        vertices = []
        for _ in range(count):
            vertex = []
            for descriptor in formats:
                if descriptor[1] == GX_INDEX8:
                    vertex.append(archive.body[cursor])
                    cursor += 1
                elif descriptor[1] == GX_INDEX16:
                    vertex.append(archive.half(cursor))
                    cursor += 2
                else:
                    vertex.append(archive.body[cursor])
                    cursor += direct_size(descriptor)
            vertices.append(vertex)
        corners += corner_list(primitive, vertices)
    found = {}
    if not corners:
        return found
    rows = np.array(corners)
    for column, descriptor in enumerate(formats):
        if descriptor[0] == GX_VA_PNMTXIDX:
            found[GX_VA_PNMTXIDX] = rows[:, :, column] // GX_MTX_ROWS
        elif descriptor[0] in (GX_VA_POS, *GX_VA_TEX) and descriptor[1] != GX_DIRECT:
            values = read_array(archive, descriptor, rows[:, :, column].reshape(-1))
            found[descriptor[0]] = values.reshape(len(rows), 3, -1)
    return found


def corner_list(primitive: int, vertices: list) -> list:
    match primitive:
        case 0x90:
            return [vertices[i : i + 3] for i in range(0, len(vertices) - 2, 3)]
        case 0x98:
            strip = [vertices[i : i + 3] for i in range(len(vertices) - 2)]
            # every other strip triangle winds the other way
            return [
                corners if i % 2 == 0 else corners[1::-1] + corners[2:]
                for i, corners in enumerate(strip)
            ]
        case 0xA0:
            return [
                [vertices[0], vertices[i], vertices[i + 1]]
                for i in range(1, len(vertices) - 1)
            ]
        case 0x80:
            quads = [vertices[i : i + 4] for i in range(0, len(vertices) - 3, 4)]
            return [
                half
                for quad in quads
                for half in ([quad[0], quad[1], quad[2]], [quad[0], quad[2], quad[3]])
            ]
    return []


def meshes(archive: Archive) -> list:
    """Meshes with their place in the tree, bind pose and texture layers."""
    found = []
    root = archive.roots[archive.joint()]
    for index, (joint, world) in enumerate(placed(archive, root, np.eye(4), [])):
        if archive.word(joint + Offset.JOINT_FLAGS) & (JOINT_SPLINE | JOINT_PTCL):
            continue
        dobj = archive.pointer(joint + Offset.JOINT_DOBJ)
        position = 0
        while dobj:
            textures = layers(archive, archive.pointer(dobj + Offset.DOBJ_MOBJ))
            found.append(Mesh((index, position), dobj, world, textures, joint))
            dobj = archive.pointer(dobj + Offset.DOBJ_NEXT)
            position += 1
    return found


def surfaces(archive: Archive, found: list) -> list:
    result = []
    for mesh in found:
        pobj = archive.pointer(mesh.dobj + Offset.DOBJ_POBJ)
        while pobj:
            flags = archive.half(pobj + Offset.POBJ_FLAGS)
            if flags & POBJ_SHAPEANIM:
                raise PackError("a mesh with shape animation is not supported")
            values = triangles(archive, pobj)
            if GX_VA_POS in values:
                corners = model_corners(archive, pobj, values, mesh)
                for layer in mesh.layers:
                    if layer.coord in values:
                        coords = (values[layer.coord] - layer.shift) * layer.scale
                        result.append(Surface(mesh.place, layer, corners, coords))
            pobj = archive.pointer(pobj + Offset.POBJ_NEXT)
    return result


def model_corners(archive: Archive, pobj: int, values: dict, mesh: Mesh) -> np.ndarray:
    position = values[GX_VA_POS]
    if not archive.half(pobj + Offset.POBJ_FLAGS) & POBJ_ENVELOPE:
        return position @ mesh.world[:3, :3].T + mesh.world[:3, 3]
    root = archive.word(mesh.joint + Offset.JOINT_FLAGS) & JOINT_SKELETON_ROOT
    spaces = np.stack(envelopes(archive, pobj, bool(root)))
    slots = values.get(GX_VA_PNMTXIDX, np.zeros(position.shape[:2], int))
    space = spaces[np.clip(slots, 0, len(spaces) - 1)]
    return np.einsum("tcij,tcj->tci", space[..., :3, :3], position) + space[..., :3, 3]


def envelopes(archive: Archive, pobj: int, root: bool) -> list:
    """Model matrix of each envelope of a polygon, as SetupEnvelopeModelMtx
    builds it in bind pose: each weighted bone's world times its inverse bind,
    except that under a skeleton root a whole weight on one bone uses that
    bone's world alone, so its vertices sit in the bone's own space."""
    worlds = archive.worlds()
    found = []
    table = archive.pointer(pobj + Offset.POBJ_UNION)
    while table and archive.pointer(table):
        weight = archive.pointer(table)
        share = struct.unpack_from(">f", archive.body, weight + 4)[0]
        single = not archive.pointer(weight + WEIGHT_SIZE) and share >= WHOLE_WEIGHT
        space = np.zeros((4, 4))
        while archive.pointer(weight):
            joint = archive.pointer(weight)
            share = struct.unpack_from(">f", archive.body, weight + 4)[0]
            bind = np.eye(4) if root and single else inverse_bind(archive, joint)
            space += share * worlds[joint] @ bind
            weight += WEIGHT_SIZE
        found.append(space)
        table += 4
    return found or [np.eye(4)]


def inverse_bind(archive: Archive, joint: int) -> np.ndarray:
    matrix = np.eye(4)
    data = archive.pointer(joint + Offset.JOINT_MTX)
    if data:
        matrix[:3] = np.array(struct.unpack_from(">12f", archive.body, data)).reshape(
            3, 4
        )
    return matrix


def unposed(archive: Archive, joint: int) -> np.ndarray:
    """Takes the pose a model was skinned in to a bone's own space, shipped
    models have bones that moved since."""
    if archive.pointer(joint + Offset.JOINT_MTX):
        return inverse_bind(archive, joint)
    return np.linalg.inv(archive.worlds()[joint])


def points(archive: Archive, mesh: Mesh) -> np.ndarray:
    found = []
    pobj = archive.pointer(mesh.dobj + Offset.DOBJ_POBJ)
    while pobj:
        values = triangles(archive, pobj)
        if GX_VA_POS in values:
            corners = model_corners(archive, pobj, values, mesh)
            found.append(corners.reshape(-1, 3))
        pobj = archive.pointer(pobj + Offset.POBJ_NEXT)
    return np.unique(np.concatenate(found), axis=0) if found else np.zeros((0, 3))


def pair(
    vanilla: Archive, costume: Archive, targets: list, sources: list, reach: float
) -> tuple:
    """Base mesh place to the place of the pack mesh that draws the same part,
    a re-export may reorder, split or drop meshes, or skin a rigid part to
    another bone, so the same bone is tried first and then any bone with a
    looser reach for a remodelled part, whose places come back too."""
    clouds = [points(costume, mesh) for mesh in sources]
    trees = [cKDTree(cloud) if len(cloud) else None for cloud in clouds]
    found = {}
    remodeled = set()
    for mesh in targets:
        cloud = points(vanilla, mesh)
        if not len(cloud):
            continue
        own = cKDTree(cloud)
        best = counterpart(mesh, cloud, own, sources, trees, clouds, reach, True)
        if best is None:
            loose = reach * REMODEL_REACH
            best = counterpart(mesh, cloud, own, sources, trees, clouds, loose, False)
            if best is not None:
                remodeled.add(mesh.place)
        if best is not None:
            found[mesh.place] = best
    return found, remodeled


def counterpart(
    mesh: Mesh,
    cloud: np.ndarray,
    own: cKDTree,
    sources: list,
    trees: list,
    clouds: list,
    reach: float,
    same_bone: bool,
) -> tuple:
    best, score = None, reach
    for other, tree, outline in zip(sources, trees, clouds):
        if tree is None or same_bone and other.place[0] != mesh.place[0]:
            continue
        # both ways so a small part never pairs with the body around it
        gap = max(np.median(tree.query(cloud)[0]), np.median(own.query(outline)[0]))
        if gap <= score:
            best, score = other.place, gap
    return best


def material(archive: Archive, dobj: int) -> int:
    mobj = archive.pointer(dobj + Offset.DOBJ_MOBJ)
    return archive.pointer(mobj + Offset.MOBJ_MATERIAL) if mobj else 0


def expand(color: np.ndarray) -> np.ndarray:
    red, green, blue = color >> 11 & 31, color >> 5 & 63, color & 31
    return np.stack(
        [red << 3 | red >> 2, green << 2 | green >> 4, blue << 3 | blue >> 2], -1
    )


def squeeze(color: np.ndarray) -> np.ndarray:
    levels = np.rint(np.clip(color, 0, 255) * np.array([31, 63, 31]) / 255).astype(
        np.int64
    )
    return levels[..., 0] << 11 | levels[..., 1] << 5 | levels[..., 2]


def cmpr_palette(first: np.ndarray, second: np.ndarray) -> np.ndarray:
    """Four colors per block, the hardware blends 5 to 3 eighths."""
    low, high = expand(first), expand(second)
    four = (first > second)[:, None]
    third = np.where(four, (low * 5 + high * 3) >> 3, (low + high) >> 1)
    fourth = np.where(four, (low * 3 + high * 5) >> 3, (low + high) >> 1)
    return np.stack([low, high, third, fourth], 1)


def cmpr_blocks(width: int, height: int) -> tuple:
    return (height + 7) // 8, (width + 7) // 8


def decode_cmpr(body: bytes, offset: int, width: int, height: int) -> np.ndarray:
    rows, cols = cmpr_blocks(width, height)
    raw = (
        np.frombuffer(body, np.uint8, rows * cols * 4 * 8, offset)
        .reshape(-1, 8)
        .astype(np.int64)
    )
    first, second = raw[:, 0] << 8 | raw[:, 1], raw[:, 2] << 8 | raw[:, 3]
    colors = cmpr_palette(first, second)
    shifts = np.array([6, 4, 2, 0])
    indices = (raw[:, 4:8, None] >> shifts & 3).reshape(-1, 16)
    pixels = np.take_along_axis(colors, indices[..., None], 1)
    alpha = np.where((indices == 3) & (first <= second)[:, None], 0, 255)
    block = np.concatenate([pixels, alpha[..., None]], -1).reshape(
        rows, cols, 2, 2, 4, 4, 4
    )
    image = block.transpose(0, 2, 4, 1, 3, 5, 6).reshape(rows * 8, cols * 8, 4)
    return image[:height, :width].astype(np.uint8)


def tile_counts(texture_format: int, width: int, height: int) -> tuple:
    block_width, block_height, _ = TEXTURE_TILES[texture_format]
    return -(-height // block_height), -(-width // block_width)


def texture_size(texture_format: int, width: int, height: int) -> int:
    block_width, block_height, bits = TEXTURE_TILES[texture_format]
    rows, cols = tile_counts(texture_format, width, height)
    return rows * cols * block_width * block_height * bits // 8


def texel_values(
    body: bytes, offset: int, texture_format: int, width: int, height: int
) -> np.ndarray:
    """Texel words of a tiled texture in row order."""
    block_width, block_height, bits = TEXTURE_TILES[texture_format]
    rows, cols = tile_counts(texture_format, width, height)
    count = rows * cols * block_width * block_height
    match bits:
        case 4:
            raw = np.frombuffer(body, np.uint8, count // 2, offset)
            values = np.stack([raw >> 4, raw & 15], 1).reshape(-1)
        case 8:
            values = np.frombuffer(body, np.uint8, count, offset)
        case 16:
            values = np.frombuffer(body, ">u2", count, offset)
        case _:
            # an rgba8 block holds 16 alpha red pairs then 16 green blue pairs
            raw = np.frombuffer(body, np.uint8, count * 4, offset)
            raw = raw.reshape(-1, 2, 16, 2).astype(np.int64)
            values = (
                raw[:, 0, :, 1] << 24
                | raw[:, 1, :, 0] << 16
                | raw[:, 1, :, 1] << 8
                | raw[:, 0, :, 0]
            ).reshape(-1)
    grid = values.astype(np.int64).reshape(rows, cols, block_height, block_width)
    grid = grid.transpose(0, 2, 1, 3).reshape(rows * block_height, cols * block_width)
    return grid[:height, :width]


def tile_values(values: np.ndarray, texture_format: int) -> bytes:
    block_width, block_height, bits = TEXTURE_TILES[texture_format]
    height, width = values.shape
    rows, cols = tile_counts(texture_format, width, height)
    padded = np.zeros((rows * block_height, cols * block_width), np.int64)
    padded[:height, :width] = values
    ordered = padded.reshape(rows, block_height, cols, block_width)
    ordered = ordered.transpose(0, 2, 1, 3).reshape(-1)
    match bits:
        case 4:
            return (ordered[0::2] << 4 | ordered[1::2]).astype(np.uint8).tobytes()
        case 8:
            return ordered.astype(np.uint8).tobytes()
        case 16:
            return ordered.astype(">u2").tobytes()
    blocks = ordered.reshape(-1, 16)
    channels = [blocks >> shift & 0xFF for shift in (24, 16, 8, 0)]
    red, green, blue, alpha = channels
    halves = [np.stack([alpha, red], -1), np.stack([green, blue], -1)]
    return np.stack(halves, 1).astype(np.uint8).tobytes()


def gray(level: np.ndarray, alpha: np.ndarray) -> np.ndarray:
    return np.stack([level, level, level, alpha], -1)


def intensity(colors: np.ndarray) -> np.ndarray:
    return colors[..., :3].astype(np.int64).mean(-1).astype(np.int64)


def from_i4(values: np.ndarray) -> np.ndarray:
    return gray(values * 17, values * 17)


def to_i4(colors: np.ndarray) -> np.ndarray:
    return intensity(colors) >> 4


def from_i8(values: np.ndarray) -> np.ndarray:
    return gray(values, values)


def from_ia4(values: np.ndarray) -> np.ndarray:
    return gray((values & 15) * 17, (values >> 4) * 17)


def to_ia4(colors: np.ndarray) -> np.ndarray:
    return colors[..., 3].astype(np.int64) >> 4 << 4 | intensity(colors) >> 4


def from_ia8(values: np.ndarray) -> np.ndarray:
    return gray(values & 0xFF, values >> 8)


def to_ia8(colors: np.ndarray) -> np.ndarray:
    return colors[..., 3].astype(np.int64) << 8 | intensity(colors)


def from_rgb565(values: np.ndarray) -> np.ndarray:
    return np.concatenate([expand(values), np.full(values.shape + (1,), 255)], -1)


def to_rgb565(colors: np.ndarray) -> np.ndarray:
    return squeeze(colors[..., :3].astype(np.int64))


def from_rgb5a3(values: np.ndarray) -> np.ndarray:
    five = np.stack([values >> 10 & 31, values >> 5 & 31, values & 31], -1)
    four = np.stack([values >> 8 & 15, values >> 4 & 15, values & 15], -1)
    alpha = values >> 12 & 7
    opaque = (values & RGB5A3_OPAQUE != 0)[..., None]
    rgb = np.where(opaque, five << 3 | five >> 2, four << 4 | four)
    clear = alpha << 5 | alpha << 2 | alpha >> 1
    return np.concatenate([rgb, np.where(opaque, 255, clear[..., None])], -1)


def levels(channel: np.ndarray, top: int) -> np.ndarray:
    return (channel * top + 127) // 255


def rgb5a3(colors: np.ndarray) -> np.ndarray:
    red, green, blue, alpha = np.moveaxis(colors.astype(np.int64), -1, 0)
    opaque = (
        RGB5A3_OPAQUE
        | levels(red, 31) << 10
        | levels(green, 31) << 5
        | levels(blue, 31)
    )
    clear = (
        (alpha >> 5) << 12
        | levels(red, 15) << 8
        | levels(green, 15) << 4
        | levels(blue, 15)
    )
    return np.where(alpha >= OPAQUE, opaque, clear)


def from_rgba8(values: np.ndarray) -> np.ndarray:
    return np.stack([values >> shift & 0xFF for shift in (24, 16, 8, 0)], -1)


def to_rgba8(colors: np.ndarray) -> np.ndarray:
    red, green, blue, alpha = np.moveaxis(colors.astype(np.int64), -1, 0)
    return red << 24 | green << 16 | blue << 8 | alpha


# palette word readers and writers by tlut format
PALETTE_FORMATS = {
    TlutFormat.IA8: (from_ia8, to_ia8),
    TlutFormat.RGB565: (from_rgb565, to_rgb565),
    TlutFormat.RGB5A3: (from_rgb5a3, rgb5a3),
}
# texel word readers and writers of formats with no palette
DIRECT_FORMATS = {
    TextureFormat.I4: (from_i4, to_i4),
    TextureFormat.I8: (from_i8, intensity),
    TextureFormat.IA4: (from_ia4, to_ia4),
    TextureFormat.IA8: (from_ia8, to_ia8),
    TextureFormat.RGB565: (from_rgb565, to_rgb565),
    TextureFormat.RGB5A3: (from_rgb5a3, rgb5a3),
    TextureFormat.RGBA8: (from_rgba8, to_rgba8),
}
PALETTED = (TextureFormat.C4, TextureFormat.C8, TextureFormat.C14X2)


def palette_colors(body: bytes, data: int, tlut_format: int, count: int) -> np.ndarray:
    reader, _ = PALETTE_FORMATS[tlut_format]
    words = np.frombuffer(body, ">u2", count, data).astype(np.int64)
    return reader(words).astype(np.uint8)


def encode_palette(colors: np.ndarray, tlut_format: int) -> bytes:
    _, writer = PALETTE_FORMATS[tlut_format]
    return writer(colors).astype(">u2").tobytes()


def lut(archive: Archive, layer: Layer) -> np.ndarray:
    return palette_colors(
        archive.body,
        archive.pointer(layer.tlut),
        archive.word(layer.tlut + Offset.TLUT_FORMAT),
        archive.half(layer.tlut + Offset.TLUT_COUNT),
    )


def decode_texture(
    body: bytes,
    offset: int,
    texture_format: int,
    width: int,
    height: int,
    colors: np.ndarray = None,
) -> np.ndarray:
    """Any texture as rgba, a paletted one needs its palette colors."""
    if texture_format == TextureFormat.CMPR:
        return decode_cmpr(body, offset, width, height)
    if texture_format not in TEXTURE_TILES:
        raise PackError(f"texture format {texture_format} is not supported")
    values = texel_values(body, offset, texture_format, width, height)
    if texture_format in PALETTED:
        return colors[np.minimum(values & GX_C14X2_MASK, len(colors) - 1)]
    reader, _ = DIRECT_FORMATS[texture_format]
    return reader(values).astype(np.uint8)


def encode_direct(rgba: np.ndarray, texture_format: int) -> bytes:
    if texture_format not in DIRECT_FORMATS:
        raise PackError(f"texture format {texture_format} cannot be written")
    _, writer = DIRECT_FORMATS[texture_format]
    return tile_values(writer(rgba), texture_format)


def picture(archive: Archive, layer: Layer) -> np.ndarray:
    colors = lut(archive, layer) if layer.tlut else None
    return decode_texture(
        archive.body,
        layer.image,
        layer.texture_format,
        layer.width,
        layer.height,
        colors,
    )


def nearest(colors: np.ndarray, table: np.ndarray) -> tuple:
    """Closest table row of each color and its squared distance."""
    apart = (colors**2).sum(1)[:, None] + (table**2).sum(1)[None] - 2 * colors @ table.T
    return apart.argmin(1), apart.min(1)


def cluster(colors: np.ndarray, uses: np.ndarray, count: int) -> np.ndarray:
    """Palette of count colors. Each seed is the color the palette so far fits
    worst, counting a rare color for less but never for nothing, so an edge or
    an eye keeps a color of its own. K-means then settles them by use."""
    table = np.zeros((count, 4))
    table[0] = colors[uses.argmax()]
    apart = ((colors - table[0]) ** 2).sum(1)
    for entry in range(1, count):
        seed = (apart * np.sqrt(uses)).argmax()
        table[entry] = colors[seed]
        apart = np.minimum(apart, ((colors - colors[seed]) ** 2).sum(1))
    for _ in range(QUANTIZE_PASSES):
        index, _ = nearest(colors, table)
        totals = np.bincount(index, uses, count)
        sums = np.zeros((count, 4))
        np.add.at(sums, index, colors * uses[:, None])
        used = totals > 0
        table[used] = sums[used] / totals[used, None]
    return table


def quantize(rgba: np.ndarray, count: int, tlut_format: int) -> tuple:
    """Palette indices and table, colors first rounded to what the palette holds."""
    reader, writer = PALETTE_FORMATS[tlut_format]
    stored = reader(writer(rgba.reshape(-1, 4)))
    colors, inverse, uses = np.unique(
        stored, axis=0, return_inverse=True, return_counts=True
    )
    table = np.zeros((count, 4), np.uint8)
    if len(colors) <= count:
        table[: len(colors)] = colors
        return inverse.reshape(rgba.shape[:2]).astype(np.uint8), table
    centers = cluster(colors.astype(np.float64), uses.astype(np.float64), count)
    table[:] = reader(writer(np.rint(centers)))
    index, _ = nearest(colors.astype(np.float64), table.astype(np.float64))
    return index[inverse.reshape(-1)].reshape(rgba.shape[:2]).astype(np.uint8), table


def encode_texture(rgba: np.ndarray, archive: Archive, layer: Layer) -> tuple:
    """Pixels in the layer's own format, plus its palette for paletted ones."""
    texture_format = layer.texture_format
    if texture_format == TextureFormat.CMPR:
        return encode_cmpr(rgba), None
    if texture_format not in (TextureFormat.C4, TextureFormat.C8):
        return encode_direct(rgba, texture_format), None
    count = archive.half(layer.tlut + Offset.TLUT_COUNT)
    tlut_format = archive.word(layer.tlut + Offset.TLUT_FORMAT)
    indices, table = quantize(rgba, count, tlut_format)
    return tile_values(indices, texture_format), encode_palette(table, tlut_format)


def encode_cmpr(image: np.ndarray) -> bytes:
    height, width = image.shape[:2]
    rows, cols = cmpr_blocks(width, height)
    padded = np.pad(
        image, ((0, rows * 8 - height), (0, cols * 8 - width), (0, 0)), mode="edge"
    )
    blocks = (
        padded.reshape(rows, 2, 4, cols, 2, 4, 4)
        .transpose(0, 3, 1, 4, 2, 5, 6)
        .reshape(-1, 16, 4)
    )
    pixels = blocks[..., :3].astype(np.float64)
    opaque = blocks[..., 3] >= ALPHA_CUT
    cutout = ~opaque.all(1)
    weight = opaque.astype(np.float64)
    count = np.maximum(weight.sum(1), 1)[:, None]
    mean = (pixels * weight[..., None]).sum(1) / count
    offsets = (pixels - mean[:, None]) * weight[..., None]
    covariance = np.einsum("nki,nkj->nij", offsets, offsets)
    axis = np.ones((len(blocks), 3))
    for _ in range(PCA_STEPS):
        axis = np.einsum("nij,nj->ni", covariance, axis)
        axis /= np.maximum(np.linalg.norm(axis, axis=1, keepdims=True), 1e-9)
    spread = np.einsum("nki,ni->nk", pixels - mean[:, None], axis)
    low = np.where(opaque, spread, np.inf).min(1)
    high = np.where(opaque, spread, -np.inf).max(1)
    low, high = np.where(np.isfinite(low), low, 0), np.where(np.isfinite(high), high, 0)
    ends = [squeeze(mean + axis * low[:, None]), squeeze(mean + axis * high[:, None])]
    for _ in range(REFINE_STEPS):
        indices = cmpr_indices(ends, pixels, opaque, cutout)
        ends = refine(ends, indices, pixels, cutout)
    indices = cmpr_indices(ends, pixels, opaque, cutout)
    first, second = cmpr_order(ends, cutout)
    out = np.zeros((len(blocks), 8), np.uint8)
    out[:, 0], out[:, 1] = first >> 8, first & 0xFF
    out[:, 2], out[:, 3] = second >> 8, second & 0xFF
    packed = indices.reshape(-1, 4, 4) << np.array([6, 4, 2, 0])
    out[:, 4:8] = packed.sum(2)
    return out.tobytes()


def cmpr_order(ends: list, cutout: np.ndarray) -> tuple:
    """Opaque blocks need first above second, cutout blocks the reverse."""
    low, high = np.minimum(*ends), np.maximum(*ends)
    return np.where(cutout, low, high), np.where(cutout, high, low)


def cmpr_indices(
    ends: list, pixels: np.ndarray, opaque: np.ndarray, cutout: np.ndarray
) -> np.ndarray:
    first, second = cmpr_order(ends, cutout)
    colors = cmpr_palette(first, second).astype(np.float64)
    usable = np.where(cutout[:, None], [True, True, True, False], True)
    # equal ends read as a cutout block so only the first two entries are safe
    usable &= np.where((first == second)[:, None], [True, False, False, False], True)
    error = ((pixels[:, :, None] - colors[:, None]) ** 2).sum(-1)
    error = np.where(usable[:, None], error, np.inf)
    return np.where(opaque, error.argmin(2), 3)


def refine(
    ends: list, indices: np.ndarray, pixels: np.ndarray, cutout: np.ndarray
) -> list:
    """Least squares end colors for the chosen indices of opaque blocks."""
    first, second = cmpr_order(ends, cutout)
    weights = np.array(CMPR_WEIGHTS)[indices]
    other = 1 - weights
    a, b, c = (weights**2).sum(1), (weights * other).sum(1), (other**2).sum(1)
    determinant = a * c - b * b
    solvable = (np.abs(determinant) > 1e-9) & ~cutout
    safe = np.where(solvable, determinant, 1)[:, None]
    left = np.einsum("nk,nki->ni", weights, pixels)
    right = np.einsum("nk,nki->ni", other, pixels)
    start = (c[:, None] * left - b[:, None] * right) / safe
    finish = (a[:, None] * right - b[:, None] * left) / safe
    return [
        np.where(solvable, squeeze(start), first),
        np.where(solvable, squeeze(finish), second),
    ]


def wrap(index: np.ndarray, size: int, mode: int) -> np.ndarray:
    match mode:
        case 1:
            return np.mod(index, size)
        case 2:
            folded = np.mod(index, size * 2)
            return np.where(folded >= size, size * 2 - 1 - folded, folded)
    return np.clip(index, 0, size - 1)


def sample(image: np.ndarray, coords: np.ndarray, modes: tuple) -> np.ndarray:
    """Bilinear lookup of uvs, texel centers sit at half steps."""
    height, width = image.shape[:2]
    x = coords[:, 0] * width - 0.5
    y = coords[:, 1] * height - 0.5
    left, top = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    fx, fy = (x - left)[:, None], (y - top)[:, None]
    columns = [wrap(left + i, width, modes[0]) for i in (0, 1)]
    lines = [wrap(top + i, height, modes[1]) for i in (0, 1)]
    pixel = image.astype(np.float64)
    upper = pixel[lines[0], columns[0]] * (1 - fx) + pixel[lines[0], columns[1]] * fx
    lower = pixel[lines[1], columns[0]] * (1 - fx) + pixel[lines[1], columns[1]] * fx
    return upper * (1 - fy) + lower * fy


def closest(point: np.ndarray, corners: np.ndarray) -> tuple:
    """Closest point on each triangle as distance and barycentric weights."""
    a, b, c = corners[..., 0, :], corners[..., 1, :], corners[..., 2, :]
    ab, ac, ap = b - a, c - a, point - a
    d00, d01, d11 = (ab * ab).sum(-1), (ab * ac).sum(-1), (ac * ac).sum(-1)
    d20, d21 = (ap * ab).sum(-1), (ap * ac).sum(-1)
    determinant = d00 * d11 - d01 * d01
    safe = np.where(np.abs(determinant) > 1e-12, determinant, 1)
    v = (d11 * d20 - d01 * d21) / safe
    w = (d00 * d21 - d01 * d20) / safe
    inside = (v >= 0) & (w >= 0) & (v + w <= 1) & (np.abs(determinant) > 1e-12)
    options = [np.stack([1 - v - w, v, w], -1)]
    for start, end in ((0, 1), (1, 2), (2, 0)):
        edge = corners[..., end, :] - corners[..., start, :]
        length = np.maximum((edge * edge).sum(-1), 1e-12)
        t = np.clip(((point - corners[..., start, :]) * edge).sum(-1) / length, 0, 1)
        weights = np.zeros(t.shape + (3,))
        weights[..., start], weights[..., end] = 1 - t, t
        options.append(weights)
    gaps = []
    for i, weights in enumerate(options):
        spot = (weights[..., :, None] * corners).sum(-2)
        gap = np.linalg.norm(spot - point, axis=-1)
        gaps.append(np.where(inside | (i > 0), gap, np.inf))
    best = np.argmin(gaps, 0)
    gap = np.take_along_axis(np.stack(gaps, -1), best[..., None], -1)[..., 0]
    weights = np.take_along_axis(np.stack(options, -2), best[..., None, None], -2)[
        ..., 0, :
    ]
    return gap, weights


def normals(corners: np.ndarray) -> np.ndarray:
    normal = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    return normal / np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-12)


class Finder:
    """The pack's surface for one texture slot, looked up by model space point."""

    def __init__(self, archive: Archive, found: list, spacing: float):
        self.corners = np.concatenate([surface.corners for surface in found])
        self.coords = np.concatenate([surface.coords for surface in found])
        self.normals = normals(self.corners)
        self.penalty = spacing * FACING_PENALTY
        self.layers = np.concatenate(
            [np.full(len(surface.corners), i) for i, surface in enumerate(found)]
        )
        self.wraps = [surface.layer.wrap for surface in found]
        self.images = {}
        self.textures = []
        for surface in found:
            layer = surface.layer
            if layer.image not in self.images:
                self.images[layer.image] = picture(archive, layer)
            self.textures.append(layer.image)
        points, owners = [], []
        edges = np.linalg.norm(self.corners - np.roll(self.corners, 1, 1), axis=2).max(
            1
        )
        steps = np.clip(np.ceil(edges / spacing), 1, SAMPLE_STEPS_MAX).astype(np.int64)
        for step in np.unique(steps):
            chosen = np.nonzero(steps == step)[0]
            grid = [
                (i / step, j / step)
                for i in range(step + 1)
                for j in range(step + 1 - i)
            ]
            weights = np.array([(1 - v - w, v, w) for v, w in grid])
            points.append(
                np.einsum("gk,nki->ngi", weights, self.corners[chosen]).reshape(-1, 3)
            )
            owners.append(np.repeat(chosen, len(grid)))
        self.owners = np.concatenate(owners)
        self.tree = cKDTree(np.concatenate(points))

    def find(self, points: np.ndarray, facing: np.ndarray) -> tuple:
        _, nearest = self.tree.query(points, k=NEAREST)
        candidates = self.owners[nearest]
        gap, weights = closest(points[:, None], self.corners[candidates])
        turned = (self.normals[candidates] * facing[:, None]).sum(-1) < FACING_DOT
        best = np.argmin(gap + turned * self.penalty, 1)
        triangle = np.take_along_axis(candidates, best[:, None], 1)[:, 0]
        weight = np.take_along_axis(weights, best[:, None, None], 1)[:, 0]
        coords = (weight[..., None] * self.coords[triangle]).sum(1)
        colors = np.zeros((len(points), 3))
        for index, image in enumerate(self.textures):
            chosen = self.layers[triangle] == index
            if chosen.any():
                colors[chosen] = sample(
                    self.images[image], coords[chosen], self.wraps[index]
                )[:, :3]
        return colors, np.take_along_axis(gap, best[:, None], 1)[:, 0]


def texels(surface: Surface) -> tuple:
    """Texel indices a surface covers with their model space point and facing."""
    layer = surface.layer
    size = np.array([layer.width, layer.height])
    found, points, facing = [], [], []
    planes = normals(surface.corners)
    for corners, coords, plane in zip(
        surface.corners, surface.coords * size - 0.5, planes
    ):
        low, high = np.floor(coords.min(0)).astype(int), np.ceil(coords.max(0)).astype(
            int
        )
        xs, ys = np.meshgrid(
            np.arange(low[0], high[0] + 1), np.arange(low[1], high[1] + 1)
        )
        grid = np.stack([xs.ravel(), ys.ravel()], 1).astype(np.float64)
        ab, ac = coords[1] - coords[0], coords[2] - coords[0]
        determinant = ab[0] * ac[1] - ab[1] * ac[0]
        if abs(determinant) < 1e-9:
            continue
        offset = grid - coords[0]
        v = (offset[:, 0] * ac[1] - offset[:, 1] * ac[0]) / determinant
        w = (ab[0] * offset[:, 1] - ab[1] * offset[:, 0]) / determinant
        inside = (v >= -EDGE_SLACK) & (w >= -EDGE_SLACK) & (v + w <= 1 + EDGE_SLACK)
        if not inside.any():
            continue
        weights = np.stack([1 - v - w, v, w], 1)[inside]
        x = wrap(grid[inside, 0].astype(np.int64), layer.width, layer.wrap[0])
        y = wrap(grid[inside, 1].astype(np.int64), layer.height, layer.wrap[1])
        found.append(y * layer.width + x)
        points.append(weights @ corners)
        facing.append(np.repeat(plane[None], len(x), 0))
    if not found:
        return np.zeros(0, np.int64), np.zeros((0, 3)), np.zeros((0, 3))
    return np.concatenate(found), np.concatenate(points), np.concatenate(facing)


def bake(base: Path, pack: Path) -> bytes:
    """The base costume with only its paint taken from the pack, so bones,
    mesh, weights and flags stay the base's byte for byte. Meshes pair up by
    shape since a re-export may reorder them. A texture the pack only
    recolored is copied, the rest are redrawn from the pack's surface, a
    texture with no uvs takes the pack's one in its slot, and material colors
    come from the paired mesh."""
    vanilla, costume = Archive(base), Archive(pack)
    baker = Baker(vanilla, costume, meshes(vanilla), meshes(costume))
    data = bytearray(base.read_bytes())
    for image, layer in baker.images.items():
        texture = baker.texture(image, layer)
        if texture is None:
            continue
        pixels, table = texture
        patch(data, image, pixels)
        if table is not None:
            patch(data, vanilla.pointer(layer.tlut), table)
    colors = baker.materials()
    for offset, color in colors.items():
        patch(data, offset, color)
    if not baker.copied and not baker.gaps and not colors:
        raise PackError("no paint of the base costume could be taken from the pack")
    print(
        f"   copied {baker.copied} recolored textures, kept {baker.kept} vanilla ones,"
        f" took {len(colors)} material colors"
    )
    if baker.gaps:
        gap = np.concatenate(baker.gaps)
        print(
            f"   redrew {len(baker.gaps)} textures from the pack's surface, texels sit"
            f" {np.median(gap):.3f} from it at the median and"
            f" {np.percentile(gap, 95):.3f} at 95%"
        )
    return bytes(data)


def patch(data: bytearray, offset: int, chunk: bytes) -> None:
    start = stagepack.ARCHIVE_HEADER + offset
    data[start : start + len(chunk)] = chunk


class Baker:
    def __init__(
        self, vanilla: Archive, costume: Archive, targets: list, sources: list
    ):
        self.vanilla = vanilla
        self.costume = costume
        self.targets = targets
        self.sources = {mesh.place: mesh for mesh in sources}
        self.users = {}
        for surface in surfaces(vanilla, targets):
            self.users.setdefault(surface.layer.image, []).append(surface)
        found = surfaces(costume, sources)
        every = np.concatenate(
            [
                surface.corners.reshape(-1, 3)
                for users in self.users.values()
                for surface in users
            ]
        )
        spacing = np.linalg.norm(every.max(0) - every.min(0)) * SAMPLE_SPACING
        self.spacing = spacing
        reach = spacing * LOCAL_GAP
        self.pairs, self.remodeled = pair(vanilla, costume, targets, sources, reach)
        self.images = {}
        self.places = {}
        self.tables = {}
        for mesh in targets:
            for layer in mesh.layers:
                self.images.setdefault(layer.image, layer)
                self.places.setdefault(layer.image, set()).add(
                    (self.partner(mesh.place), layer.slot)
                )
                self.tables.setdefault(layer.image, set()).add(
                    vanilla.pointer(layer.tlut) if layer.tlut else 0
                )
        self.slots = {}
        self.pictures = {}
        for mesh in sources:
            for layer in mesh.layers:
                self.slots[(mesh.place, layer.slot)] = layer
                if layer.image not in self.pictures:
                    self.pictures[layer.image] = (layer, picture(costume, layer))
        self.finders = {}
        for slot in sorted({surface.layer.slot for surface in found}):
            chosen = [surface for surface in found if surface.layer.slot == slot]
            self.finders[slot] = Finder(costume, chosen, spacing)
        groups = {}
        for surface in found:
            groups.setdefault((surface.place, surface.layer.slot), []).append(surface)
        self.locals = {
            key: Finder(costume, chosen, spacing) for key, chosen in groups.items()
        }
        self.copied = 0
        self.kept = 0
        self.gaps = []

    # a mesh no pack mesh matches in shape keeps its own place
    def partner(self, place: tuple) -> tuple:
        return self.pairs.get(place, place)

    def texture(self, image: int, layer: Layer) -> tuple:
        """Pixels and palette for one base texture, None keeps it vanilla."""
        if len(self.tables[image]) > 1:
            # one picture read through several palettes cannot take a new one
            self.kept += 1
            return None
        original = picture(self.vanilla, layer)
        twin = self.twin(image, layer, original)
        if twin is None and image in self.users and layer.slot in self.finders:
            redrawn = self.redraw(image, layer, original)
            if redrawn is None:
                return None
            return encode_texture(redrawn, self.vanilla, layer)
        if twin is None:
            twin = self.slot(image, layer)
        if twin is None:
            self.kept += 1
            return None
        self.copied += 1
        if self.same(twin, layer):
            return self.copy(twin)
        return encode_texture(self.pictures[twin.image][1], self.vanilla, layer)

    def same(self, other: Layer, layer: Layer) -> bool:
        """The pack's texture fits the base's bytes as they are."""
        size = (other.width, other.height) == (layer.width, layer.height)
        if not size or other.texture_format != layer.texture_format:
            return False
        if not layer.tlut:
            return True
        return self.costume.raw(other.tlut + Offset.TLUT_FORMAT, 4) == self.vanilla.raw(
            layer.tlut + Offset.TLUT_FORMAT, 4
        ) and self.costume.half(other.tlut + Offset.TLUT_COUNT) == self.vanilla.half(
            layer.tlut + Offset.TLUT_COUNT
        )

    def copy(self, other: Layer) -> tuple:
        size = texture_size(other.texture_format, other.width, other.height)
        pixels = self.costume.raw(other.image, size)
        if not other.tlut:
            return pixels, None
        count = self.costume.half(other.tlut + Offset.TLUT_COUNT)
        return pixels, self.costume.raw(self.costume.pointer(other.tlut), count * 2)

    def materials(self) -> dict:
        """Pack material colors by base material, only for meshes paired by shape."""
        found = {}
        for mesh in self.targets:
            place = self.pairs.get(mesh.place)
            target = material(self.vanilla, mesh.dobj)
            if place is None or not target:
                continue
            source = material(self.costume, self.sources[place].dobj)
            if not source:
                continue
            color = self.costume.raw(source, 4 * MATERIAL_COLORS)
            if color != self.vanilla.raw(target, 4 * MATERIAL_COLORS):
                found.setdefault(target, color)
        return found

    def twin(self, image: int, layer: Layer, original: np.ndarray) -> Layer:
        """The pack's texture that is this one recolored, its own slot first."""
        shape = structure(original)
        best, score = None, 0.0
        for other, drawn in self.pictures.values():
            if (other.width, other.height) != (layer.width, layer.height):
                continue
            match = float((shape * structure(drawn)).sum())
            if match < TWIN_MATCH:
                continue
            if any(self.slots.get(place) is other for place in self.places[image]):
                match += TWIN_SLOT_BONUS
            if match >= score:
                best, score = other, match
        return best

    def slot(self, image: int, layer: Layer) -> Layer:
        for place in sorted(self.places[image]):
            other = self.slots.get(place)
            same = other is not None and other.texture_format == layer.texture_format
            if same and (other.width, other.height) == (layer.width, layer.height):
                return other
        return None

    def redraw(self, image: int, layer: Layer, original: np.ndarray) -> np.ndarray:
        finder = self.finders[layer.slot]
        color = np.zeros((layer.height * layer.width, 3))
        best = np.full(layer.height * layer.width, np.inf)
        owned = total = 0
        for surface in self.users[image]:
            found, points, facing = texels(surface)
            if not len(found):
                continue
            colors, gap = finder.find(points, facing)
            total += len(found)
            local = self.locals.get((self.partner(surface.place), layer.slot))
            if local is not None:
                # overlapping meshes share space so the pack's mesh in the
                # same place wins unless it moved away
                near, distance = local.find(points, facing)
                reach = self.spacing * LOCAL_GAP
                if surface.place in self.remodeled:
                    reach *= REMODEL_REACH
                own = distance <= reach
                colors[own], gap[own] = near[own], distance[own]
                owned += int(own.sum())
            # duplicate texels keep the last write so the closest goes last
            order = np.argsort(-gap)
            better = gap[order] < best[found[order]]
            color[found[order][better]] = colors[order][better]
            best[found[order][better]] = gap[order][better]
        covered = np.isfinite(best).reshape(layer.height, layer.width)
        # a part the pack dropped would only pick up colors of its neighbours
        if not covered.any() or owned < total * OWN_SHARE:
            self.kept += 1
            return None
        self.gaps.append(best[np.isfinite(best)])
        _, nearest = ndimage.distance_transform_edt(~covered, return_indices=True)
        filled = color.reshape(layer.height, layer.width, 3)[nearest[0], nearest[1]]
        # the vanilla mesh keeps its own cutout edges
        rgba = np.concatenate([np.rint(filled).clip(0, 255), original[..., 3:]], -1)
        return rgba.astype(np.uint8)


def shade(original: np.ndarray, painted: np.ndarray, tone: Tone) -> None:
    left, top, right, bottom = tone.box or (0, 0, *original.shape[1::-1])
    source = original[top:bottom, left:right, :3].astype(np.float64)
    high, low = source.max(-1), source.min(-1)
    saturation = (high - low) / np.maximum(high, 1)
    light = source.mean(-1)
    reach = (saturation >= tone.vivid[0]) & (saturation <= tone.vivid[1])
    reach &= (light >= tone.light[0]) & (light <= tone.light[1])
    levels = [level for level, _ in tone.ramp]
    colors = np.array([list(bytes.fromhex(color[1:])) for _, color in tone.ramp])
    ramp = np.stack([np.interp(light, levels, row) for row in colors.T], -1)
    target = painted[top:bottom, left:right, :3]
    target[reach] = np.rint(ramp[reach]).astype(np.uint8)


class Rigger:
    """Puts a pack's own model on the base costume's exact skeleton."""

    # an empty mesh in the order, it only takes up a texture number
    FILLER: ClassVar[None] = None

    def __init__(self, rig: Rig, base: Path, pack: Path, data: Path):
        self.rig = rig
        self.data = Archive(data)
        self.vanilla = Archive(base)
        self.costume = Archive(pack)
        self.out = stagepack.Archive(pack)
        self.bones = self.vanilla.joints(self.vanilla.roots[self.vanilla.joint()], [])
        self.sources = self.costume.joints(self.costume.roots[self.costume.joint()], [])
        self.meshes = meshes(self.costume)
        if len(self.sources) != len(rig.bones):
            raise PackError(f"{pack.name}: model does not fit its rig")
        self.order = rig.order or self.arrange()
        if rig.order and len(self.meshes) != len(rig.order):
            raise PackError(f"{pack.name}: model does not fit its rig")
        if not rig.high and len(self.meshes) != len(meshes(self.vanilla)):
            raise PackError(f"{pack.name}: model does not have the base's meshes")
        self.index = {offset: i for i, offset in enumerate(self.sources)}
        self.shifts = self.shift()
        self.lists = set()

    def arrange(self) -> tuple:
        """The pack's own mesh order with its eyes moved to the texture numbers
        the base animates."""
        worn = {*self.rig.high, *self.rig.low, *self.rig.kept}
        rest = [i for i in range(len(self.meshes)) if not worn or i in worn]
        if not self.rig.eyes:
            return tuple(rest)
        eyes = dict(zip(animated_textures(self.data), self.rig.eyes, strict=True))
        rest = [i for i in rest if i not in self.rig.eyes]
        found = []
        texture = 0
        while eyes or rest:
            if texture in eyes:
                number = eyes.pop(texture)
            else:
                room = min(eyes, default=math.inf) - texture
                fits = (i for i in rest if len(self.meshes[i].layers) <= room)
                number = next(fits, self.FILLER)
                if number is not self.FILLER:
                    rest.remove(number)
            found.append(number)
            filled = number is not self.FILLER
            texture += len(self.meshes[number].layers) if filled else 1
        return tuple(found)

    def shift(self) -> list:
        """What moves each pack bone's vertices from the pose the pack was
        skinned in to the one the base was."""
        if not self.rig.fit:
            return [np.eye(4)] * len(self.sources)
        found = []
        for source in self.rig.fit:
            bone = self.bones[self.rig.bones[source]]
            own = unposed(self.costume, self.sources[source])
            found.append(np.linalg.inv(unposed(self.vanilla, bone)) @ own)
        return found

    def fitted(self, source: int) -> np.ndarray:
        """Where a pack bone sits once its vertices ride the base's."""
        bone = self.bones[self.rig.bones[source]]
        posed = self.vanilla.worlds()[bone] @ unposed(self.vanilla, bone)
        own = np.linalg.inv(unposed(self.costume, self.sources[source]))
        return posed @ self.shifts[source] @ own

    def build(self) -> bytes:
        joints = [
            self.out.append(self.vanilla.raw(bone, JOINT_SIZE)) for bone in self.bones
        ]
        self.link(joints)
        for mesh in self.meshes:
            pobj = self.costume.pointer(mesh.dobj + Offset.DOBJ_POBJ)
            while pobj:
                self.skin(mesh, pobj, joints)
                pobj = self.costume.pointer(pobj + Offset.POBJ_NEXT)
        for number in self.rig.dim:
            color = material(self.costume, self.meshes[number].dobj) + DIFFUSE
            self.put(color, FIGHTER_DIFFUSE)
        for shine, numbers in self.rig.shines:
            for number in numbers:
                color = material(self.costume, self.meshes[number].dobj) + SPECULAR
                self.put(color, int(shine[1:] + "ff", 16))
        self.paint()
        self.attach(joints)
        roots = {self.vanilla.joint(): joints[0]}
        if matanim_root(self.vanilla) is not None:
            roots[matanim_root(self.vanilla)] = self.matanims()
        roots[Dress.ROOT] = self.dress()
        with tempfile.TemporaryDirectory() as scratch:
            target = Path(scratch) / "rigged.dat"
            self.save(target, roots)
            self.check(Archive(target))
            return target.read_bytes()

    def paint(self) -> None:
        """Puts the rig's tones on the pack's textures and their anim frames."""
        found = {}
        for tone in self.rig.tones:
            for layer in self.drawn(tone.mesh):
                found.setdefault(layer.image, (layer, []))[1].append(tone)
        for layer, tones in found.values():
            original = picture(self.costume, layer)
            painted = original.copy()
            for tone in tones:
                shade(original, painted, tone)
            data, _ = encode_texture(painted, self.costume, layer)
            self.out.body[layer.image : layer.image + len(data)] = data

    def drawn(self, number: int) -> list:
        """The texture of a mesh and every frame that can take its place."""
        layer = self.meshes[number].layers[0]
        frames = [layer]
        anim = self.costume.roots[matanim_root(self.costume)]
        entry = self.costume.pointer(anim + MATANIM_JOINT_LIST)
        for _ in range(number):
            entry = self.costume.pointer(entry) if entry else 0
        texanim = self.costume.pointer(entry + MATANIM_TEXANIM) if entry else 0
        if not texanim:
            return frames
        table = self.costume.pointer(texanim + TEXANIM_IMAGES)
        for i in range(self.costume.half(texanim + TEXANIM_COUNT)):
            image = self.costume.pointer(self.costume.pointer(table + i * 4))
            frames.append(replace(layer, image=image))
        return frames

    def link(self, joints: list) -> None:
        index = {offset: i for i, offset in enumerate(self.bones)}
        looks = {}
        for source, bone in enumerate(self.rig.bones):
            flags = self.costume.word(self.sources[source] + Offset.JOINT_FLAGS)
            looks.setdefault(bone, flags & JOINT_LOOK)
        for i, (bone, joint) in enumerate(zip(self.bones, joints)):
            if self.vanilla.pointer(bone + Offset.JOINT_ROBJ):
                raise PackError(f"bone {i} has a constraint, not supported by a rig")
            for field in (Offset.JOINT_CHILD, Offset.JOINT_NEXT):
                target = self.vanilla.pointer(bone + field)
                if target:
                    self.out.point(joint + field, joints[index[target]])
            matrix = self.vanilla.pointer(bone + Offset.JOINT_MTX)
            if matrix:
                data = self.out.append(self.vanilla.raw(matrix, MTX_SIZE))
                self.out.point(joint + Offset.JOINT_MTX, data)
            flags = self.vanilla.word(bone + Offset.JOINT_FLAGS) & ~JOINT_LOOK
            self.put(joint + Offset.JOINT_FLAGS, flags | looks.get(i, 0))
            self.put(joint + Offset.JOINT_DOBJ, 0)

    def put(self, offset: int, word: int) -> None:
        struct.pack_into(">I", self.out.body, offset, word)

    def clear(self, offset: int) -> None:
        self.put(offset, 0)
        if offset in self.out.relocs:
            self.out.relocs.remove(offset)
            self.out.order.remove(offset)

    def skin(self, mesh: Mesh, pobj: int, joints: list) -> None:
        table = self.costume.pointer(pobj + Offset.POBJ_UNION)
        if not self.costume.half(pobj + Offset.POBJ_FLAGS) & POBJ_ENVELOPE:
            if table:
                raise PackError("a mesh skinned to one bone is not supported by a rig")
            return
        root = self.costume.word(mesh.joint + Offset.JOINT_FLAGS) & JOINT_SKELETON_ROOT
        spaces = []
        while self.costume.pointer(table):
            weight = self.costume.pointer(table)
            share = struct.unpack_from(">f", self.costume.body, weight + 4)[0]
            joint = self.costume.pointer(weight)
            space = np.zeros((4, 4))
            total = 0.0
            while self.costume.pointer(weight):
                source = self.index[self.costume.pointer(weight)]
                part = struct.unpack_from(">f", self.costume.body, weight + 4)[0]
                space += part * self.shifts[source]
                total += part
                self.out.point(weight, joints[self.rig.bones[source]])
                weight += WEIGHT_SIZE
            space /= total
            if root and share >= WHOLE_WEIGHT:
                # these vertices sit in the bone's own space, the bind matrices
                # keep them in line with the blended ones
                source = self.index[joint]
                bone = self.bones[self.rig.bones[source]]
                space = (
                    inverse_bind(self.vanilla, bone)
                    @ self.shifts[source]
                    @ np.linalg.inv(inverse_bind(self.costume, joint))
                )
            if abs(space - np.eye(4)).max() < SRT_DRIFT:
                space = None
            spaces.append(space)
            table += 4
        if any(space is not None for space in spaces):
            self.move(pobj, spaces)

    def move(self, pobj: int, spaces: list) -> None:
        """Rewrites the vertices of the envelopes that change bone space into
        arrays of the polygon's own, since other envelopes may share the old
        entries."""
        table = self.costume.pointer(pobj + Offset.POBJ_VTX)
        formats = descriptors(self.costume, table)
        display = self.costume.pointer(pobj + Offset.POBJ_DISPLAY)
        if display in self.lists:
            raise PackError("two meshes share a display list, not supported by a rig")
        self.lists.add(display)
        columns = {}
        size = 0
        for descriptor in formats:
            columns[descriptor[0]] = size
            size += vertex_size(descriptor)
        corners = vertex_offsets(self.costume, pobj, size)
        slots = [
            self.costume.body[corner + columns[GX_VA_PNMTXIDX]] // GX_MTX_ROWS
            for corner in corners
        ]
        copy = self.out.append(self.costume.raw(table, (len(formats) + 1) * VTX_SIZE))
        self.out.point(pobj + Offset.POBJ_VTX, copy)
        for row, descriptor in enumerate(formats):
            array = copy + row * VTX_SIZE + Offset.VTX_ARRAY
            if descriptor[0] not in (GX_VA_POS, GX_VA_NRM):
                if array - copy + table in self.costume.relocs:
                    self.out.point(array, descriptor[-1])
                continue
            fields = [corner + columns[descriptor[0]] for corner in corners]
            data = self.moved(descriptor, fields, slots, spaces)
            self.out.point(array, self.out.append(data))

    def moved(
        self, descriptor: tuple, fields: list, slots: list, spaces: list
    ) -> bytes:
        attribute, access, count, kind, frac, stride, data = descriptor
        normal = attribute == GX_VA_NRM
        if access != GX_INDEX16 or GX_COMPONENTS[attribute][count] != 3:
            raise PackError("vertex format not supported by a rig")
        real = kind == GX_F32
        code = f">3{GX_COMPONENT_CODES[kind]}"
        scale = 1 if real else 1 << frac
        indices = [self.costume.half(field) for field in fields]
        array = bytearray()
        found = {}
        for field, slot, index in zip(fields, slots, indices):
            space = spaces[slot]
            key = index if space is None else (slot, index)
            if key not in found:
                found[key] = len(array) // stride
                entry = self.costume.raw(data + index * stride, stride)
                if space is not None:
                    value = np.array(struct.unpack_from(code, entry))
                    value = space[:3, :3] @ (value / scale)
                    if normal:
                        value /= np.linalg.norm(value) or 1
                    else:
                        value += space[:3, 3]
                    if not real:
                        value = np.rint(value * scale).astype(int)
                    try:
                        entry = struct.pack(code, *value).ljust(stride, b"\0")
                    except struct.error as error:
                        raise PackError("a rigged vertex leaves its range") from error
                array += entry
            struct.pack_into(">H", self.out.body, field, found[key])
        return bytes(array)

    def attach(self, joints: list) -> None:
        """Chains the meshes of each bone in the rig's order."""
        last = {}
        bone = 0
        for number in self.order:
            if number is self.FILLER:
                dobj = self.filler()
            else:
                mesh = self.meshes[number]
                bone = self.rig.bones[mesh.place[0]]
                dobj = mesh.dobj
                self.clear(dobj + Offset.DOBJ_NEXT)
            slot = last.get(bone, joints[bone] + Offset.JOINT_DOBJ)
            self.out.point(slot, dobj)
            last[bone] = dobj + Offset.DOBJ_NEXT
        if list(last) != sorted(last):
            raise PackError("the rig's mesh order leaves the bone order")

    def filler(self) -> int:
        """A mesh with no polygon and the material of one that has one texture."""
        mesh = next(mesh for mesh in self.meshes if len(mesh.layers) == 1)
        dobj = self.out.append(bytes(DOBJ_SIZE))
        mobj = self.costume.pointer(mesh.dobj + Offset.DOBJ_MOBJ)
        self.out.point(dobj + Offset.DOBJ_MOBJ, mobj)
        return dobj

    def matanims(self) -> int:
        """Material anims of the root's meshes, the only ones that carry any."""
        joint = self.costume.roots[matanim_root(self.costume)]
        found = []
        entry = self.costume.pointer(joint + MATANIM_JOINT_LIST)
        while entry:
            found.append(entry)
            entry = self.costume.pointer(entry)
        root = self.out.append(struct.pack(MATANIM_JOINT, 0, 0, 0))
        slot = root + MATANIM_JOINT_LIST
        for number in self.order:
            filled = number is not self.FILLER
            if filled and self.meshes[number].place[0]:
                continue
            entry = self.out.append(bytes(MATANIM_SIZE))
            # the base's moves only drive the eyes, any other would run by itself
            moves = filled and number < len(found)
            moves = moves and (not self.rig.eyes or number in self.rig.eyes)
            for field in MATANIM_LINKS if moves else ():
                target = self.costume.pointer(found[number] + field)
                if target:
                    self.out.point(entry + field, target)
            self.out.point(slot, entry)
            slot = entry
        return root

    def dress(self) -> int:
        """A mexCostume root with only a parts table, high poly, low poly,
        the base's metal model and what stays over it."""
        place = {number: i for i, number in enumerate(self.order)}
        count = self.data.word(fighter_model(self.data))

        # a fighter wears group 0 of a model unless a move switches it
        def shown(numbers: tuple) -> list:
            groups = [bytes(place[number] for number in numbers)]
            return [groups, *([] for _ in range(count - 1))]

        high = shown(self.rig.high) if self.rig.high else parts(self.data, 0)
        low = shown(self.rig.low) if self.rig.high else parts(self.data, 1)
        metal = parts(self.data, FighterData.METAL_LOOKUP)
        kept = shown(self.rig.kept)
        if not self.rig.metal:
            # meshes in a group no move picks stay hidden
            unused = b"".join(shown for groups in metal for shown in groups)
            metal = [[*(b"" for _ in high[0]), unused], *([] for _ in high[1:])]
            kept = high if not self.rig.kept else kept
        lookups = [high, low, metal, kept]
        row = self.out.append(bytes(4 * Dress.LOOKUPS))
        for i, models in enumerate(lookups):
            lookup = self.out.append(
                b"".join(struct.pack(">II", len(groups), 0) for groups in models)
            )
            self.out.point(row + i * 4, lookup)
            for model, groups in enumerate(models):
                if groups:
                    slot = lookup + model * Dress.LOOKUP_SIZE + 4
                    self.out.point(slot, self.groups(groups))
        desc = self.out.append(struct.pack(">II", count, 0))
        self.out.point(desc + 4, row)
        root = self.out.append(bytes(Dress.ACCESSORIES + 4))
        self.out.point(root + Dress.PARTS, desc)
        return root

    def groups(self, groups: list) -> int:
        indices = [self.out.append(shown) for shown in groups]
        table = self.out.append(
            b"".join(struct.pack(">II", len(shown), 0) for shown in groups)
        )
        for group, target in enumerate(indices):
            self.out.point(table + group * Dress.LOOKUP_SIZE + 4, target)
        return table

    def save(self, target: Path, roots: dict) -> None:
        nodes = names = b""
        for name, offset in roots.items():
            nodes += struct.pack(">II", offset, len(names))
            names += name.encode() + b"\0"
        self.out.rest = nodes + names
        header = bytearray(self.out.header)
        struct.pack_into(">2I", header, ROOT_COUNT, len(roots), 0)
        self.out.header = bytes(header)
        self.out.save(target)

    def check(self, rigged: Archive) -> None:
        """In bind pose every vertex must stay where the pack drew it, or where
        its bones' shifts put it, and the texture numbers the fighter animates
        must be the pack's animated ones."""
        worlds = self.costume.worlds()
        for source, joint in enumerate(self.sources if self.rig.fit else ()):
            worlds[joint] = self.fitted(source)
        found = meshes(rigged)
        drift = 0.0
        for mesh, number in zip(found, self.order, strict=True):
            if number is self.FILLER:
                continue
            pairs = zip(
                corners(rigged, mesh), corners(self.costume, self.meshes[number])
            )
            drift = max([drift, *(abs(a - b).max() for a, b in pairs)])
        if drift > RIG_DRIFT:
            raise PackError(f"rigged model is {drift:.4f} off the pack's")
        anims = rigged.roots.get(matanim_root(rigged), 0)
        entry = rigged.pointer(anims + MATANIM_JOINT_LIST) if anims else 0
        animated = []
        for mesh in found:
            textures = [False] * len(mesh.layers)
            if entry and textures:
                textures[0] = bool(rigged.pointer(entry + MATANIM_LINKS[1]))
            animated += textures
            entry = rigged.pointer(entry) if entry else 0
        if not all(animated[number] for number in animated_textures(self.data)):
            raise PackError("the fighter animates a texture the pack holds still")
        print(f"   rigged {len(found)} meshes, vertices at most {drift:.4f} off")


def corners(archive: Archive, mesh: Mesh) -> list:
    """Model space triangle corners of each polygon of a mesh."""
    found = []
    pobj = archive.pointer(mesh.dobj + Offset.DOBJ_POBJ)
    while pobj:
        found.append(model_corners(archive, pobj, triangles(archive, pobj), mesh))
        pobj = archive.pointer(pobj + Offset.POBJ_NEXT)
    return found


def vertex_offsets(archive: Archive, pobj: int, size: int) -> list:
    """Where each vertex of a polygon starts in its display list."""
    cursor = archive.pointer(pobj + Offset.POBJ_DISPLAY)
    end = cursor + archive.half(pobj + Offset.POBJ_DISPLAY_COUNT) * DISPLAY_BLOCK
    found = []
    while cursor < end and archive.body[cursor] != 0:
        count = archive.half(cursor + 1)
        cursor += 3
        found += range(cursor, cursor + count * size, size)
        cursor += count * size
    return found


def matanim_root(archive: Archive) -> str | None:
    names = (name for name in archive.roots if name.endswith("_matanim_joint"))
    return next(names, None)


def fighter_model(data: Archive) -> int:
    root = next(offset for name, offset in data.roots.items() if "ftData" in name)
    return data.pointer(root + FighterData.MODEL)


def parts(data: Archive, lookup: int) -> list:
    """Meshes of one row of the parts table, by model and group."""
    model = fighter_model(data)
    row = data.pointer(model + FighterData.PARTS)
    table = data.pointer(row + lookup * 4)
    step = Dress.LOOKUP_SIZE
    found = []
    for entry in range(table, table + data.word(model) * step, step):
        groups = data.pointer(entry + 4)
        found.append(
            [
                data.raw(data.pointer(group + 4), data.word(group))
                for group in range(groups, groups + data.word(entry) * step, step)
            ]
        )
    return found


def animated_textures(data: Archive) -> tuple:
    model = fighter_model(data)
    row = data.pointer(data.pointer(model + FighterData.TOBJS))
    count = data.word(model + FighterData.TOBJ_COUNT)
    return struct.unpack_from(f">{count}H", data.body, row)


def structure(image: np.ndarray) -> np.ndarray:
    """Brightness with mean and scale removed, recolors of one picture correlate."""
    gray = image[..., :3].astype(np.float64).mean(-1)
    gray -= gray.mean()
    norm = np.linalg.norm(gray)
    return gray / norm if norm else gray


def costume_name(character: Character, color: int) -> str:
    return f"Pl{character.code}{character.colors[color]}.dat"


def vanilla_file(character: Character, color: int) -> Path:
    return FILES_DIR / costume_name(character, 0 if character.tinted else color)


def gamewatch_color(offset: int) -> bytes:
    path = FILES_DIR / Tint.FILE
    if not path.exists():
        raise PackError(f"{path.relative_to(ROOT)} is missing, extract the disc first")
    archive = Archive(path)
    attrs = archive.pointer(archive.roots[Tint.SYMBOL] + Tint.EXT_ATTR)
    return archive.raw(attrs + offset, TINT_SIZE)


def vanilla_tint(color: int) -> bytes:
    return gamewatch_color(Tint.COLORS + TINT_SIZE * color)


def read_color(path: Path, vanilla: bytes) -> bytes:
    """A pack's #rrggbb file, alpha stays vanilla."""
    if not path.exists():
        return vanilla
    text = path.read_text(encoding="utf-8").strip().lstrip("#")
    try:
        color = bytes.fromhex(text)
    except ValueError as error:
        raise PackError(f"{path}: expected #rrggbb") from error
    if len(color) != TINT_SIZE - 1:
        raise PackError(f"{path}: expected #rrggbb")
    return color + vanilla[TINT_SIZE - 1 :]


def read_tint(costume: Costume) -> bytes:
    return read_color(costume.folder / TINT_NAME, vanilla_tint(costume.base))


def parse_archive(path: Path) -> tuple:
    match = COSTUME_NAME.match(path.name)
    if match is None:
        raise PackError(
            f"{path.name}: expected a name like PlFxNr.dat or PlFxNrMod.dat"
        )
    code, color = match.groups()
    if code not in CHARACTER_BY_CODE:
        raise PackError(f"{path.name}: unknown character code {code}")
    character = CHARACTER_BY_CODE[code]
    if color not in character.colors:
        raise PackError(f"{path.name}: {character.name} has no vanilla {color} costume")
    return character, character.colors.index(color)


def check_shape(costume: Costume) -> list:
    """Joint flag repairs the archive needs, any other shape change raises.
    A dressed costume keeps its own meshes, but its skeleton carries the
    hurtboxes, so bones, transforms and constraints must still match."""
    base = vanilla_file(costume.character, costume.base)
    if not base.exists():
        raise PackError(f"{base.relative_to(ROOT)} is missing, extract the disc first")
    vanilla = Archive(base)
    archive = Archive(costume.archive)
    dressed = Dress.ROOT in archive.roots
    expected = set(vanilla.roots) | ({Dress.ROOT} if dressed else set())
    if set(archive.roots) != expected:
        raise PackError(f"root symbols {sorted(archive.roots)} differ from {base.name}")
    shape = Shape(vanilla, archive, meshes=not dressed)
    shape.check()
    if dressed:
        check_dress(archive, shape.costume_joints)
    return shape.repairs


def dobjs(archive: Archive, joints: list) -> int:
    count = 0
    for joint in joints:
        dobj = archive.pointer(joint + Offset.JOINT_DOBJ)
        while dobj:
            count += 1
            dobj = archive.pointer(dobj + Offset.DOBJ_NEXT)
    return count


def check_parts(archive: Archive, desc: int, limit: int, what: str) -> None:
    """Row 0 of a parts visibility table, the only row a dressed costume uses."""
    models = archive.word(desc)
    if models > Dress.MODELS_MAX:
        raise PackError(f"{what} has {models} parts models, at most {Dress.MODELS_MAX}")
    row = archive.pointer(desc + 4)
    for lookup in range(Dress.LOOKUPS):
        table = archive.pointer(row + lookup * 4) if row else 0
        for model in range(models if table else 0):
            entry = table + model * Dress.LOOKUP_SIZE
            groups = archive.pointer(entry + 4)
            for group in range(archive.word(entry)):
                count = archive.word(groups + group * Dress.LOOKUP_SIZE)
                indices = archive.pointer(groups + group * Dress.LOOKUP_SIZE + 4)
                if max(archive.raw(indices, count), default=0) >= limit:
                    raise PackError(f"{what} shows a mesh it does not have")


def check_dress(archive: Archive, joints: list) -> None:
    dress = archive.roots[Dress.ROOT]
    if archive.pointer(dress + Dress.MATERIALS):
        raise PackError("mexCostume material lookup is not supported")
    body = dobjs(archive, joints)
    if body > Dress.BODY_DOBJS:
        raise PackError(f"body has {body} meshes, at most {Dress.BODY_DOBJS}")
    parts = archive.pointer(dress + Dress.PARTS)
    if parts:
        check_parts(archive, parts, body, "body")
    count = archive.word(dress + Dress.COUNT)
    if count > Dress.ACCESSORY_MAX:
        raise PackError(f"{count} accessories, at most {Dress.ACCESSORY_MAX}")
    table = archive.pointer(dress + Dress.ACCESSORIES)
    for i in range(count):
        check_accessory(archive, archive.pointer(table + i * 4), len(joints))


def check_accessory(archive: Archive, accessory: int, bones: int) -> None:
    root = archive.pointer(accessory + Dress.JOINT)
    if not root:
        raise PackError("accessory has no model")
    if archive.word(accessory + Dress.BONE) >= bones:
        raise PackError("accessory sits on a bone the fighter does not have")
    if archive.word(accessory + Dress.HITS_COUNT):
        raise PackError("accessory dynamics hits are not supported")
    joints = archive.joints(root, [])
    meshes = dobjs(archive, joints)
    if meshes > Dress.ACCESSORY_DOBJS:
        raise PackError(
            f"accessory has {meshes} meshes, at most {Dress.ACCESSORY_DOBJS}"
        )
    count = archive.word(accessory + Dress.DYNAMICS_COUNT)
    if count > Dress.DYNAMICS_MAX:
        raise PackError(f"accessory has {count} dynamics, at most {Dress.DYNAMICS_MAX}")
    dynamics = archive.pointer(accessory + Dress.DYNAMICS)
    for i in range(count):
        if archive.word(archive.pointer(dynamics + i * 4)) >= len(joints):
            raise PackError("accessory dynamics name a bone it does not have")
    if archive.word(accessory + Dress.ACCESSORY_PARTS):
        check_parts(archive, accessory + Dress.ACCESSORY_PARTS, meshes, "accessory")


def model_meshes(costume: Costume, row: int) -> set:
    """Meshes of one row of the fighter's parts table, the high poly body in 0
    and the low poly one in 1. The game's own metal one stays as it is."""
    path = FILES_DIR / f"Pl{costume.character.code}.dat"
    archive = Archive(path)
    root = next(at for name, at in archive.roots.items() if name.startswith("ftData"))
    desc = archive.pointer(root + Extra.FTDATA_PARTS)
    rows = archive.pointer(desc + 4)
    own = rows + costume.base * Dress.LOOKUPS * 4
    table = archive.pointer(own + row * 4) or archive.pointer(rows + row * 4)
    found = set()
    for model in range(archive.word(desc)):
        entry = table + model * Dress.LOOKUP_SIZE
        groups = archive.pointer(entry + 4)
        for group in range(archive.word(entry)):
            at = groups + group * Dress.LOOKUP_SIZE
            found |= set(archive.raw(archive.pointer(at + 4), archive.word(at)))
    return found


def with_matrix(archive: Archive, pobj: int, formats: list, first: int) -> bytes:
    """The display list with each vertex's matrix named once more for the extra
    texture, counted from row first, or it would ignore the bones."""
    cursor = archive.pointer(pobj + Offset.POBJ_DISPLAY)
    end = cursor + archive.half(pobj + Offset.POBJ_DISPLAY_COUNT) * DISPLAY_BLOCK
    sizes = [vertex_size(descriptor) for descriptor in formats]
    stride = sum(sizes)
    out = bytearray()
    while cursor < end and archive.body[cursor] != 0:
        count = archive.half(cursor + 1)
        out += archive.raw(cursor, 3)
        cursor += 3
        for _ in range(count):
            vertex = archive.raw(cursor, stride)
            out += vertex[:1] + bytes([vertex[0] + first]) + vertex[1:]
            cursor += stride
    return bytes(out) + bytes(-len(out) % DISPLAY_BLOCK)


def add_layer(costume: Costume, target: Path, overlay: Overlay) -> None:
    """Draws one more texture of the pack over the body. Only how the installed
    copy is drawn changes, bones and vertices stay."""
    archive = Archive(target)
    edit = stagepack.Archive(target)

    def append(data: bytes) -> int:
        edit.body += bytes(-len(edit.body) % Extra.ALIGN)
        return edit.append(data)

    picture = np.asarray(Image.open(costume.folder / overlay.name).convert("RGBA"))
    height, width = picture.shape[:2]
    pixels = append(encode_cmpr(picture))
    size = (width, height, TextureFormat.CMPR, 0, 0.0, 0.0)
    image = append(struct.pack(Extra.IMAGE, 0, *size))
    edit.point(image, pixels)
    wraps = (overlay.wrap, overlay.wrap, 1, 1)
    head = (0, 0, Extra.ID, GX_TG_TEX0)
    tail = (overlay.flags | Extra.MARK, 1.0, Extra.GX_LINEAR, 0, 0, 0, 0)
    desc = struct.pack(Extra.DESC, *head, *overlay.transform, *wraps, *tail)
    texture = append(desc)
    edit.point(texture + Offset.TOBJ_IMAGE, image)
    formats = {}
    wearers = set().union(*(model_meshes(costume, row) for row in overlay.models))
    for index, mesh in enumerate(meshes(archive)):
        if index not in wearers or not mesh.layers:
            continue
        pobjs = []
        pobj = archive.pointer(mesh.dobj + Offset.DOBJ_POBJ)
        while pobj:
            vertex = archive.pointer(pobj + Offset.POBJ_VTX)
            pobjs.append((pobj, vertex, descriptors(archive, vertex)))
            pobj = archive.pointer(pobj + Offset.POBJ_NEXT)
        names = {row[0] for _, _, found in pobjs for row in found}
        # a reflection already names a matrix of its own there
        if Extra.GX_VA_TEX0MTXIDX in names:
            continue
        for pobj, vertex, found in pobjs:
            if found[0][0] != GX_VA_PNMTXIDX:
                continue
            if vertex not in formats:
                rows = archive.raw(vertex, (len(found) + 1) * VTX_SIZE)
                extra = struct.pack(">I", Extra.GX_VA_TEX0MTXIDX) + rows[4:VTX_SIZE]
                formats[vertex] = append(rows[:VTX_SIZE] + extra + rows[VTX_SIZE:])
                for row in range(1, len(found)):
                    source = vertex + row * VTX_SIZE + Offset.VTX_ARRAY
                    place = formats[vertex] + (row + 1) * VTX_SIZE + Offset.VTX_ARRAY
                    # mario's position array sits at offset 0, still a pointer
                    if source in archive.relocs:
                        edit.point(place, archive.word(source))
            display = with_matrix(archive, pobj, found, overlay.matrix)
            edit.point(pobj + Offset.POBJ_VTX, formats[vertex])
            edit.point(pobj + Offset.POBJ_DISPLAY, append(display))
            struct.pack_into(
                ">H",
                edit.body,
                pobj + Offset.POBJ_DISPLAY_COUNT,
                len(display) // DISPLAY_BLOCK,
            )
        mobj = archive.pointer(mesh.dobj + Offset.DOBJ_MOBJ)
        tobj = archive.pointer(mobj + Offset.MOBJ_TOBJ)
        while archive.pointer(tobj + Offset.TOBJ_NEXT):
            tobj = archive.pointer(tobj + Offset.TOBJ_NEXT)
        if tobj + Offset.TOBJ_NEXT not in edit.relocs:
            edit.point(tobj + Offset.TOBJ_NEXT, texture)
    edit.save(target)


def write_costume(costume: Costume, target: Path) -> None:
    repairs = check_shape(costume)
    if repairs:
        data = bytearray(costume.archive.read_bytes())
        for offset, chunk in repairs:
            patch(data, offset, chunk)
        if not target.exists() or target.read_bytes() != data:
            target.write_bytes(data)
        print(f"   {len(repairs)} bone flags or transforms restored from the base")
    else:
        stagepack.sync(costume.archive, target)
    for overlay in OVERLAYS:
        if (costume.folder / overlay.name).exists():
            add_layer(costume, target, overlay)
            print(f"   {costume.folder.name} {overlay.says}")
    check_gameplay(target, vanilla_file(costume.character, costume.base))


def skeleton(archive: Archive) -> list:
    """What the engine reads from a costume's bones: tree shape, engine flag
    bits, transforms and constraints, which place hurtboxes and drive moves."""
    joints = archive.joints(archive.roots[archive.joint()], [])
    index = {offset: i for i, offset in enumerate(joints)}
    rows = []
    for joint in joints:
        child = archive.pointer(joint + Offset.JOINT_CHILD)
        sibling = archive.pointer(joint + Offset.JOINT_NEXT)
        rows.append(
            (
                index.get(child, -1),
                index.get(sibling, -1),
                archive.word(joint + Offset.JOINT_FLAGS) & ~JOINT_LOOK,
                archive.raw(joint + Offset.JOINT_SRT, SRT_SIZE),
                bool(archive.pointer(joint + Offset.JOINT_ROBJ)),
            )
        )
    return rows


def check_gameplay(target: Path, base: Path) -> None:
    """Last check on the bytes the game will load: moves, hitboxes and
    attributes live in Pl<Ch>.dat, which no costume touches, so a costume
    plays like its base exactly when its skeleton matches the base's."""
    archive = Archive(target)
    vanilla = Archive(base)
    extra = set(archive.roots) - set(vanilla.roots) - {Dress.ROOT}
    if extra or not set(vanilla.roots) <= set(archive.roots):
        raise PackError(f"{target.name}: root symbols differ from {base.name}")
    bones = skeleton(vanilla)
    costume = skeleton(archive)
    if len(bones) != len(costume):
        raise PackError(f"{target.name}: bone count differs from {base.name}")
    for bone, (left, right) in enumerate(zip(bones, costume)):
        if left != right:
            raise PackError(f"{target.name}: bone {bone} differs from {base.name}")


@dataclass(frozen=True)
class VoiceFile:
    """Clips of a voice the game has no bank for, cut from a pack's voice.ssm."""

    name: str
    # places in the pack's bank, their order is the one of the ranges in
    # src/mod/costumes/voice.c
    clips: tuple

    # mirror kFirst, kSpan and BankCount in src/mod/costumes/voice.c
    FIRST: ClassVar[int] = 0x1000
    SPAN: ClassVar[int] = 0x40
    BANKS: ClassVar[int] = 55
    HEADER: ClassVar[struct.Struct] = struct.Struct(">4I")
    SOUND: ClassVar[struct.Struct] = struct.Struct(">2I")
    # loop flag, format, loop start, end and start in nibbles, decoder state
    CHANNEL: ClassVar[struct.Struct] = struct.Struct(">2H3I48s")
    FRAME: ClassVar[int] = 8
    ALIGN: ClassVar[int] = 32

    def build(self, source: Path, voice: int) -> bytes:
        if not source.is_file():
            raise PackError(f"{source}: the voice needs this sound bank")
        bank = source.read_bytes()
        try:
            return self.cut(bank, self.FIRST + self.SPAN * (voice - self.BANKS))
        except (struct.error, IndexError) as error:
            raise PackError(f"{source}: not a usable sound bank, {error}") from error

    def cut(self, bank: bytes, start: int) -> bytes:
        size, _, count, _ = self.HEADER.unpack_from(bank)
        sounds = []
        offset = self.HEADER.size
        for _ in range(count):
            channels, rate = self.SOUND.unpack_from(bank, offset)
            sounds.append((channels, rate, offset + self.SOUND.size))
            offset += self.SOUND.size + channels * self.CHANNEL.size
        samples = bank[self.HEADER.size + size :]
        table, data = bytearray(), bytearray()
        for clip in self.clips:
            channels, rate, offset = sounds[clip]
            table += self.SOUND.pack(channels, rate)
            for channel in range(channels):
                loop, form, *marks, state = self.CHANNEL.unpack_from(
                    bank, offset + channel * self.CHANNEL.size
                )
                first = marks[2] // 2 // self.FRAME * self.FRAME
                sound = samples[first : marks[1] // 2 + 1]
                if len(sound) != marks[1] // 2 + 1 - first:
                    raise IndexError(f"sound {clip} runs past the end")
                moved = [mark + (len(data) - first) * 2 for mark in marks]
                table += self.CHANNEL.pack(loop, form, *moved, state)
                data += pad(sound, self.ALIGN)
        header = self.HEADER.pack(len(table), len(data), len(self.clips), start)
        return pad(header + bytes(table), self.ALIGN) + bytes(data)


VOICE_FILES = {
    55: VoiceFile(
        "mdwolf.ssm",
        (0, *range(5, 7), *range(8, 17), 18, *range(20, 25), 33, 34),
    ),
    56: VoiceFile("mdlucina.ssm", (0, *range(7, 16), *range(17, 32))),
    57: VoiceFile("mddaisy.ssm", (*range(0, 11), 13, *range(15, 19))),
    58: VoiceFile("mdlucas.ssm", (*range(0, 16), *range(17, 20))),
    59: VoiceFile("mdshadow.ssm", tuple(range(7, 26))),
    60: VoiceFile("mdblastoise.ssm", (0, *range(4, 10), *range(11, 16))),
    61: VoiceFile("mdraichu.ssm", (0, 4, *range(6, 26), 27)),
}


def pad(data: bytes, align: int) -> bytes:
    return data + bytes(-len(data) % align)


def write_voices(costumes: list) -> None:
    for voice, file in VOICE_FILES.items():
        target = AUDIO_DIR / file.name
        banks = [costume.bank for costume in costumes if costume.voice == voice]
        if banks:
            target.write_bytes(file.build(banks[0], voice))
        else:
            target.unlink(missing_ok=True)


def read_voice(costume: Costume) -> int:
    """Sound bank of the fighter a pack's voice.txt names, 0 keeps its own."""
    path = costume.folder / VOICE_NAME
    if not path.exists():
        return 0
    name = path.read_text(encoding="utf-8").strip()
    voice = VOICES.get((costume.character.code, name))
    if voice is None:
        raise PackError(f"{path}: no {name} voice for {costume.character.name}")
    return voice


def load_costume(folder: Path, archive: Path) -> Costume:
    character, base = parse_archive(archive)
    costume = Costume(folder, archive, character, base)
    costume.voice = read_voice(costume)
    if character.tinted:
        costume.tint = read_tint(costume)
        outline = gamewatch_color(Tint.OUTLINE)
        costume.outline = read_color(folder / OUTLINE_NAME, outline)
    try:
        check_shape(costume)
    except PackError as error:
        raise PackError(f"{folder.name}: {error}") from error
    return costume


def load_pack(folder: Path) -> list:
    """One archive per fighter behind one select icon, all fill one slot,
    so popo and nana come as a pair."""
    archives = sorted(path for path in folder.glob("Pl*.dat") if path.is_file())
    if not archives:
        raise PackError(f"{folder.name}: expected a costume archive")
    for art in (CSP_ART, STOCK_ART):
        if not (folder / art.name).is_file():
            raise PackError(f"{folder.name}: {art.name} is missing")
    costumes = [load_costume(folder, archive) for archive in archives]
    kinds = [costume.character.kind for costume in costumes]
    icons = {group(costume.character) for costume in costumes}
    if len(set(kinds)) != len(kinds) or len(icons) != 1:
        raise PackError(
            f"{folder.name}: expected one costume archive per fighter of one icon"
        )
    return costumes


def group(character: Character) -> int:
    return character.ckind


def color_name(folder: Path) -> str:
    return folder.name.split(" - ", 1)[-1]


def assign_slots(packs: list) -> None:
    """Zelda and Sheik share one select icon and so one slot list: packs of
    one color name for different fighters of an icon fill one slot, so a pick
    dresses both and the portrait shows what the icon's fighter wears."""
    used = {}
    named = {}
    for pack in packs:
        key = group(pack[0].character)
        kinds = {costume.character.kind for costume in pack}
        shared = named.get((key, color_name(pack[0].folder)))
        if shared is not None and not kinds & shared[1]:
            slot = shared[0]
            shared[1].update(kinds)
        else:
            slot = len(pack[0].character.colors) + used.get(key, 0)
            used[key] = used.get(key, 0) + 1
            named[(key, color_name(pack[0].folder))] = (slot, kinds)
        if slot >= SLOT_LIMIT:
            raise PackError(f"{pack[0].folder.name}: too many costumes for one icon")
        for costume in pack:
            costume.slot = slot


def order_rows(costumes: list) -> list:
    """Folder order, except a slot's rows sit together with the icon's own
    fighter first, since the select screen portrait is a slot's first row."""
    first = {}
    for index, costume in enumerate(costumes):
        first.setdefault((group(costume.character), costume.slot), index)

    def key(costume: Costume) -> tuple:
        icon = group(costume.character)
        face = ICON_FACES.get(icon, costume.character.kind)
        return (first[(icon, costume.slot)], costume.character.kind != face)

    return sorted(costumes, key=key)


def load_costumes() -> list:
    if not COSTUMES_DIR.is_dir():
        return []
    folders = [path for path in COSTUMES_DIR.iterdir() if path.is_dir()]
    # windows paths sort without letter case
    folders.sort(key=lambda folder: folder.name)
    packs = [load_pack(folder) for folder in folders]
    costumes = [costume for pack in packs for costume in pack]
    assign_slots(packs)
    return order_rows(costumes)


def stamp(indices: np.ndarray, table: np.ndarray) -> None:
    """Draw MARK with the last palette entries, which the art left free."""
    left, top = MARK_PLACE
    first = len(table) - len(MARK_COLORS)
    table[first:] = list(MARK_COLORS.values())
    cells = np.array([list(row) for row in MARK])
    height, width = cells.shape
    area = indices[top : top + height, left : left + width]
    for entry, symbol in enumerate(MARK_COLORS, first):
        area[cells == symbol] = entry


def encode(path: Path, art: Art, mark: bool = False) -> tuple:
    try:
        image = Image.open(path)
        image.load()
    except OSError as error:
        raise PackError(f"{path}: {error}") from error
    rgba = image.convert("RGBA")
    if rgba.size != art.size:
        raise PackError(f"{art.name} is {rgba.size}, expected {art.size}")
    free = len(MARK_COLORS) if mark else 0
    indices, table = quantize(np.asarray(rgba), art.colors - free, TlutFormat.RGB5A3)
    if mark:
        table = np.pad(table, ((0, free), (0, 0)))
        stamp(indices, table)
    return (
        tile_values(indices, art.texture_format),
        encode_palette(table, TlutFormat.RGB5A3),
    )


def write_list(path: Path, costumes: list) -> None:
    """Archive layout mirrors Table in src/mod/costumes/costume.c."""
    body = bytearray(TABLE_SIZE + ROW_SIZE * len(costumes))
    struct.pack_into(">iI", body, 0, len(costumes), TABLE_SIZE)
    for index, costume in enumerate(costumes):
        name = COSTUME_FILE.format(code=costume.character.code, index=index)
        struct.pack_into(
            f">BBBB{FILE_SIZE}s{TINT_SIZE}s{TINT_SIZE}sB",
            body,
            TABLE_SIZE + ROW_SIZE * index,
            group(costume.character),
            costume.character.kind,
            costume.base,
            costume.slot,
            name.encode(),
            costume.tint,
            costume.outline,
            costume.voice,
        )
    stagepack.write_archive(path, body, [4], LIST_SYMBOL)


def write_art(path: Path, costumes: list, art: Art, mark: bool = False) -> None:
    """Fixed size records the game reads one at a time, layout mirrors Sheet
    in src/mod/costumes/art.c."""
    body = bytearray()
    for costume in costumes:
        pixels, table = encode(costume.folder / art.name, art, mark)
        body += pixels + table
    path.write_bytes(body)


def build() -> None:
    if not FILES_DIR.is_dir():
        raise PackError("game/files is missing, extract the disc first")
    costumes = load_costumes()
    kept = set()
    for index, costume in enumerate(costumes):
        target = FILES_DIR / COSTUME_FILE.format(
            code=costume.character.code, index=index
        )
        write_costume(costume, target)
        kept.add(target)
        print(
            f"{index:03d} {costume.folder.name}: {target.name}, {costume.character.name}"
            f" slot {costume.slot} on {costume.character.colors[costume.base]}"
        )
    for stale in set(FILES_DIR.glob(COSTUME_GLOB)) - kept:
        stale.unlink()
    writers = (
        (LIST_FILE, write_list),
        (CSP_FILE, lambda path, rows: write_art(path, rows, CSP_ART, mark=True)),
        (STOCK_FILE, lambda path, rows: write_art(path, rows, STOCK_ART)),
    )
    for file, write in writers:
        if costumes:
            write(FILES_DIR / file, costumes)
        else:
            (FILES_DIR / file).unlink(missing_ok=True)
    write_voices(costumes)
    print(f"installed {len(costumes)} costumes into {FILES_DIR.relative_to(ROOT)}")


def installed() -> list:
    """Files the last build put into game/files."""
    tables = [FILES_DIR / name for name in (LIST_FILE, CSP_FILE, STOCK_FILE)]
    voices = [AUDIO_DIR / file.name for file in VOICE_FILES.values()]
    owned = [*FILES_DIR.glob(COSTUME_GLOB), *tables, *voices]
    return sorted(path for path in owned if path.exists())


def find_packs(root: Path) -> list:
    """Folders with art and at least one costume archive."""
    folders = {}
    for archive in sorted(root.rglob("Pl*.dat")):
        folder = archive.parent
        complete = (folder / CSP_NAME).is_file() and (folder / STOCK_NAME).is_file()
        if COSTUME_NAME.match(archive.name) and complete:
            folders.setdefault(folder, []).append(archive)
    return list(folders.values())


def pick(archives: list) -> tuple:
    """Some packs ship one archive per slot, the first that keeps its base's
    shape wins, in vanilla costume order. A model on a skeleton with a rig
    moves onto the base's, any other pack that reshapes the model is baked
    onto its first base, so the result is a pure recolor."""
    candidates = []
    for archive in archives:
        character, base = parse_archive(archive)
        candidates.append(Costume(archive.parent, archive, character, base))
    candidates.sort(key=lambda costume: costume.base)
    errors = []
    for costume in candidates:
        try:
            check_shape(costume)
            return costume, costume.archive.read_bytes()
        except PackError as error:
            errors.append(f"{costume.archive.name}: {error}")
    costume = candidates[0]
    model = Archive(costume.archive)
    rig = RIGS.get((costume.character.code, model.joint()))
    if rig is not None:
        base = vanilla_file(costume.character, costume.base)
        print(f"   rigging {model.joint()} onto {base.name}")
        data = FILES_DIR / f"Pl{costume.character.code}.dat"
        return costume, Rigger(rig, base, costume.archive, data).build()
    if Dress.ROOT in model.roots:
        raise PackError(f"{errors[0]}, a dressed costume cannot be baked")
    base = vanilla_file(costume.character, costume.base)
    print(f"   {errors[0]}, baking its look onto {base.name}")
    return costume, bake(base, costume.archive)


def save_pack(archives: list, name: str) -> None:
    target = COSTUMES_DIR / name
    if target.exists():
        raise PackError(f"{target.relative_to(ROOT)} already exists")
    fighters = {}
    for archive in archives:
        fighters.setdefault(parse_archive(archive)[0].code, []).append(archive)
    chosen = [pick(found) for found in fighters.values()]
    target.mkdir(parents=True)
    for costume, data in chosen:
        (target / costume.archive.name).write_bytes(data)
        color = costume.character.colors[costume.base]
        print(
            f"imported {target.relative_to(ROOT)}: {costume.character.name} on {color}"
        )
    folder = chosen[0][0].folder
    for art in (CSP_NAME, STOCK_NAME):
        shutil.copy2(folder / art, target / art)
    for extra in (TINT_NAME, OUTLINE_NAME, VOICE_NAME, VOICE_BANK):
        if (folder / extra).is_file():
            shutil.copy2(folder / extra, target / extra)


def import_packs(sources: list) -> None:
    for source in sources:
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            stagepack.unpack(Path(source).expanduser(), root)
            packs = find_packs(root)
            if not packs:
                raise PackError(
                    f"{source}: no costume archive with csp.png and stc.png"
                )
            for pack in packs:
                folder = pack[0].parent
                save_pack(pack, Path(source).stem if folder == root else folder.name)


def list_costumes() -> None:
    for index, costume in enumerate(load_costumes()):
        print(
            f"{index:03d} {costume.folder.name}: {costume.character.name}"
            f" slot {costume.slot} on {costume.character.colors[costume.base]}"
        )


def main() -> None:
    parser = argparse.ArgumentParser(description="custom costume packs")
    commands = parser.add_subparsers(dest="command", required=True)
    importer = commands.add_parser("import", help="copy packs into costumes/")
    importer.add_argument("sources", nargs="+")
    commands.add_parser("build", help="install costumes/ into game/files")
    commands.add_parser("list", help="show the costume order")
    args = parser.parse_args()
    try:
        if args.command == "import":
            import_packs(args.sources)
        elif args.command == "build":
            build()
        else:
            list_costumes()
    except PackError as error:
        sys.exit(f"costumepack: {error}")


if __name__ == "__main__":
    main()
