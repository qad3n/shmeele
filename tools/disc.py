#!/usr/bin/env python3
"""Reads, extracts and builds GameCube disc images. Standard library only, so the installer ships it."""

from __future__ import annotations

import argparse
import hashlib
import os
import shutil
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path
from typing import BinaryIO, Callable, Iterator, NamedTuple

GAME_ID = b"GALE01"
# ntsc 1.02
GAME_REVISION = 2
REVISION_OFFSET = 7
SUFFIXES = (".iso", ".gcm", ".ciso", ".gcz", ".rvz", ".wia")

DISC_SIZE = 0x57058000
BOOT_SIZE = 0x440
BI2_SIZE = 0x2000
APPLOADER_OFFSET = BOOT_SIZE + BI2_SIZE
APPLOADER_HEADER = 0x20
APPLOADER_SIZES = 0x14
# main.dol offset, file table offset, its size and its largest size in boot.bin
LAYOUT = struct.Struct(">4I")
LAYOUT_OFFSET = 0x420
ALIGN = 0x800

DOL_HEADER = 0x100
DOL_SECTIONS = 18
DOL_SIZES_OFFSET = 0x90

# kind and name offset, data offset or parent, size or end index
ENTRY = struct.Struct(">3I")
FOLDER_FLAG = 1 << 24
NAME_MASK = FOLDER_FLAG - 1
NAME_ENCODING = "shift_jis"

CISO_MAGIC = b"CISO"
CISO_HEADER = 0x8000
CISO_MAP = 8
GCZ_MAGIC = b"\x01\xc0\x0b\xb1"
GCZ_HEADER = struct.Struct("<IIQQII")
GCZ_RAW = 1 << 63
WIA_MAGICS = (b"WIA\x01", b"RVZ\x01")
# the first 0x80 disc bytes sit uncompressed in the wia and rvz headers
WIA_DISC_HEADER = 0x58
MAGIC_SIZE = 4
CHUNK = 1 << 20

BIN_DIR = Path(__file__).resolve().parent / "bin"
NODTOOL_URL = "https://github.com/encounter/nod/releases"


class DiscError(Exception):
    pass


class Entry(NamedTuple):
    path: str
    offset: int
    size: int


class Blocks(NamedTuple):
    """A disc stored as equal blocks, read gives one block by its index."""

    size: int
    read: Callable[[int], bytes]


def ciso_blocks(file: BinaryIO) -> Blocks:
    header = file.read(CISO_HEADER)
    (size,) = struct.unpack_from("<I", header, MAGIC_SIZE)
    places: dict[int, int] = {}
    for index, used in enumerate(header[CISO_MAP:]):
        if used:
            places[index] = CISO_HEADER + len(places) * size

    def read(index: int) -> bytes:
        if index not in places:
            return bytes(size)
        file.seek(places[index])
        return file.read(size).ljust(size, b"\0")

    return Blocks(size, read)


def gcz_blocks(file: BinaryIO) -> Blocks:
    header = GCZ_HEADER.unpack(file.read(GCZ_HEADER.size))
    size, count = header[4:]
    pointers = struct.unpack(f"<{count}Q", file.read(8 * count))
    # a 32 bit hash per block follows the pointers
    data = GCZ_HEADER.size + 12 * count
    ends = [pointer & ~GCZ_RAW for pointer in pointers[1:]] + [header[2]]

    def read(index: int) -> bytes:
        if index >= count:
            return bytes(size)
        start = pointers[index] & ~GCZ_RAW
        file.seek(data + start)
        block = file.read(ends[index] - start)
        if not pointers[index] & GCZ_RAW:
            block = zlib.decompress(block)
        return block.ljust(size, b"\0")

    return Blocks(size, read)


class Disc:
    def __init__(self, file: BinaryIO):
        self.file = file
        magic = file.read(MAGIC_SIZE)
        file.seek(0)
        self.blocks: Blocks | None = None
        if magic == CISO_MAGIC:
            self.blocks = ciso_blocks(file)
        elif magic == GCZ_MAGIC:
            self.blocks = gcz_blocks(file)

    def read(self, offset: int, size: int) -> bytes:
        if self.blocks is None:
            self.file.seek(offset)
            data = self.file.read(size)
        else:
            first, skip = divmod(offset, self.blocks.size)
            last = -(-(offset + size) // self.blocks.size)
            joined = b"".join(self.blocks.read(index) for index in range(first, last))
            data = joined[skip : skip + size]
        if len(data) != size:
            raise DiscError("the disc image is cut short")
        return data

    def copy(self, offset: int, size: int, target: Path) -> None:
        with target.open("wb") as out:
            for start in range(0, size, CHUNK):
                out.write(self.read(offset + start, min(CHUNK, size - start)))

    def dol_size(self, offset: int) -> int:
        header = self.read(offset, DOL_HEADER)
        offsets = struct.unpack_from(f">{DOL_SECTIONS}I", header)
        sizes = struct.unpack_from(f">{DOL_SECTIONS}I", header, DOL_SIZES_OFFSET)
        return max(start + size for start, size in zip(offsets, sizes))

    def apploader_size(self) -> int:
        header = self.read(APPLOADER_OFFSET, APPLOADER_HEADER)
        return APPLOADER_HEADER + sum(
            struct.unpack_from(">2I", header, APPLOADER_SIZES)
        )


def is_melee(path: Path) -> bool:
    """NTSC 1.02 is the only version the patch fits."""
    try:
        with path.open("rb") as file:
            if file.read(MAGIC_SIZE) in WIA_MAGICS:
                file.seek(WIA_DISC_HEADER)
                header = file.read(REVISION_OFFSET + 1)
            else:
                file.seek(0)
                header = Disc(file).read(0, REVISION_OFFSET + 1)
    except (OSError, DiscError, struct.error, zlib.error):
        return False
    return header.startswith(GAME_ID) and header[
        REVISION_OFFSET : REVISION_OFFSET + 1
    ] == bytes([GAME_REVISION])


def dol_sha1(path: Path) -> str | None:
    """Tells a clean disc from another mod's. None for wia and rvz, which need a tool to read."""
    with path.open("rb") as file:
        if file.read(MAGIC_SIZE) in WIA_MAGICS:
            return None
        file.seek(0)
        disc = Disc(file)
        (offset,) = struct.unpack(">I", disc.read(LAYOUT_OFFSET, 4))
        return hashlib.sha1(disc.read(offset, disc.dol_size(offset))).hexdigest()


def read_table(table: bytes) -> Iterator[tuple[str, int, int, bool]]:
    """Path, offset and size of every file and folder, folders first."""
    count = ENTRY.unpack_from(table)[2]
    names = count * ENTRY.size
    # open folders as path prefix and the index they end at
    folders = [("", count)]
    for index in range(1, count):
        while index >= folders[-1][1]:
            folders.pop()
        head, offset, size = ENTRY.unpack_from(table, index * ENTRY.size)
        start = names + (head & NAME_MASK)
        name = table[start : table.index(b"\0", start)].decode(NAME_ENCODING)
        if name in ("", ".", "..") or any(mark in name for mark in "/\\:"):
            raise DiscError(f"bad file name {name!r} on the disc")
        path = folders[-1][0] + name
        is_folder = bool(head & FOLDER_FLAG)
        if is_folder:
            folders.append((path + "/", size))
        yield path, offset, size, is_folder


def converters(source: Path, target: Path, beside: list[Path]) -> Iterator[list[str]]:
    """Commands that write the source as a plain iso."""
    folders = [BIN_DIR, *beside]
    search = os.pathsep.join([*map(str, folders), os.environ.get("PATH", "")])
    nodtool = shutil.which("nodtool", path=search)
    if nodtool:
        yield [nodtool, "convert", str(source), str(target)]
    for name in ("dolphin-tool", "DolphinTool"):
        tool = shutil.which(name, path=search)
        if tool:
            paths = ["-i", str(source), "-o", str(target)]
            yield [tool, "convert", "-f", "iso", *paths]


def convert(source: Path, target: Path, beside: list[Path]) -> None:
    for command in converters(source, target, beside):
        try:
            result = subprocess.run(command, stdout=subprocess.DEVNULL)
        except OSError:
            # built for another machine
            continue
        if result.returncode == 0 and target.exists():
            return
    raise DiscError(
        f"cannot unpack {source.name}. In Dolphin, right click the game, pick "
        f"Convert File, choose ISO, then use that file. Or put nodtool from "
        f"{NODTOOL_URL} on your PATH"
    )


def extract(source: Path, target: Path, beside: list[Path] | None = None) -> None:
    """Writes sys/ and files/ like Dolphin's Extract Entire Disc. Tools beside unpack wia and rvz."""
    with source.open("rb") as file:
        compressed = file.read(MAGIC_SIZE) in WIA_MAGICS
    if compressed:
        target.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=target.parent) as folder:
            plain = Path(folder) / "disc.iso"
            convert(source, plain, beside or [])
            extract(plain, target)
        return

    system = target / "sys"
    files = target / "files"
    system.mkdir(parents=True, exist_ok=True)
    files.mkdir(exist_ok=True)
    with source.open("rb") as file:
        disc = Disc(file)
        boot = disc.read(0, BOOT_SIZE)
        dol, table_offset, table_size, _ = LAYOUT.unpack_from(boot, LAYOUT_OFFSET)
        table = disc.read(table_offset, table_size)
        (system / "boot.bin").write_bytes(boot)
        (system / "fst.bin").write_bytes(table)
        disc.copy(BOOT_SIZE, BI2_SIZE, system / "bi2.bin")
        disc.copy(APPLOADER_OFFSET, disc.apploader_size(), system / "apploader.img")
        disc.copy(dol, disc.dol_size(dol), system / "main.dol")
        for path, offset, size, is_folder in read_table(table):
            if is_folder:
                (files / path).mkdir(exist_ok=True)
            else:
                disc.copy(offset, size, files / path)


def align(offset: int) -> int:
    return -(-offset // ALIGN) * ALIGN


class Table:
    """The file table of a folder, files placed one after another from start."""

    def __init__(self, folder: Path):
        self.rows: list[list[int]] = []
        self.names = bytearray()
        self.files: list[tuple[int, Path]] = []
        self.add_folder(folder, 0)

    def add_folder(self, folder: Path, parent: int) -> None:
        index = len(self.rows)
        self.rows.append([FOLDER_FLAG, parent, 0])
        for path in sorted(folder.iterdir(), key=lambda path: path.name.upper()):
            start = len(self.names)
            self.names += path.name.encode(NAME_ENCODING) + b"\0"
            if path.is_dir():
                child = len(self.rows)
                self.add_folder(path, index)
                self.rows[child][0] |= start
            else:
                self.files.append((len(self.rows), path))
                self.rows.append([start, 0, path.stat().st_size])
        self.rows[index][2] = len(self.rows)

    def size(self) -> int:
        return len(self.rows) * ENTRY.size + len(self.names)

    def place(self, start: int) -> int:
        for index, _ in self.files:
            self.rows[index][1] = start
            start = align(start + self.rows[index][2])
        return start

    def pack(self) -> bytes:
        return b"".join(ENTRY.pack(*row) for row in self.rows) + self.names


def build(game: Path, target: Path) -> None:
    """Writes an extracted game back into one plain iso."""
    system = game / "sys"
    dol = (system / "main.dol").read_bytes()
    apploader = (system / "apploader.img").read_bytes()
    table = Table(game / "files")
    dol_offset = align(APPLOADER_OFFSET + len(apploader))
    table_offset = align(dol_offset + len(dol))
    end = table.place(align(table_offset + table.size()))
    boot = bytearray((system / "boot.bin").read_bytes())
    size = table.size()
    LAYOUT.pack_into(boot, LAYOUT_OFFSET, dol_offset, table_offset, size, size)
    with target.open("wb") as out:
        out.write(boot)
        out.write((system / "bi2.bin").read_bytes())
        out.write(apploader)
        out.seek(dol_offset)
        out.write(dol)
        out.seek(table_offset)
        out.write(table.pack())
        for index, path in table.files:
            out.seek(table.rows[index][1])
            with path.open("rb") as file:
                shutil.copyfileobj(file, out, CHUNK)
        out.truncate(max(end, DISC_SIZE))


def main() -> None:
    parser = argparse.ArgumentParser(description="gamecube disc images")
    commands = parser.add_subparsers(dest="command", required=True)
    unpack = commands.add_parser("extract", help="disc image to a folder")
    pack = commands.add_parser("build", help="extracted folder to an iso")
    for command, run in ((unpack, extract), (pack, build)):
        command.add_argument("source", type=Path)
        command.add_argument("target", type=Path)
        command.set_defaults(run=run)
    args = parser.parse_args()
    try:
        args.run(args.source, args.target)
    except (DiscError, OSError) as error:
        parser.exit(1, f"disc: {error}\n")


if __name__ == "__main__":
    main()
