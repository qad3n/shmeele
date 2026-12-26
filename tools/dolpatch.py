#!/usr/bin/env python3
"""Make and apply main.dol patches. Standard library only, so the installer ships it."""

import argparse
import hashlib
import lzma
import shutil
import struct
import sys
from pathlib import Path

MAGIC = b"MMOD1"
HEADER = struct.Struct(">5s20s20s")
VANILLA_SHA1 = "08e0bf20134dfcb260699671004527b2d6bb1a45"
KEY_SIZE = 16
INDEX_STEP = 4
EXTEND_BLOCK = 256
COPY = b"C"
INSERT = b"I"
DOL_POINTER_OFFSET = 0x420
DOL_SECTION_COUNT = 18
DOL_SIZES_OFFSET = 0x90
DOL_ALIGN = 0x20
ISO_SIZE = 0x57058000
CHUNK = 1 << 20


def sha1(data: bytes) -> bytes:
    return hashlib.sha1(data).digest()


def extend_match(old: bytes, new: bytes, old_pos: int, new_pos: int) -> int:
    length = 0
    limit = min(len(old) - old_pos, len(new) - new_pos)
    while length + EXTEND_BLOCK <= limit and (
        old[old_pos + length : old_pos + length + EXTEND_BLOCK]
        == new[new_pos + length : new_pos + length + EXTEND_BLOCK]
    ):
        length += EXTEND_BLOCK
    while length < limit and old[old_pos + length] == new[new_pos + length]:
        length += 1
    return length


def make_ops(old: bytes, new: bytes) -> bytes:
    index: dict[bytes, int] = {}
    for pos in range(0, len(old) - KEY_SIZE + 1, INDEX_STEP):
        index.setdefault(old[pos : pos + KEY_SIZE], pos)
    ops = bytearray()
    literal_start = 0
    pos = 0
    while pos <= len(new) - KEY_SIZE:
        old_pos = index.get(new[pos : pos + KEY_SIZE])
        if old_pos is None:
            pos += 1
            continue
        length = extend_match(old, new, old_pos, pos)
        if pos > literal_start:
            ops += (
                INSERT + struct.pack(">I", pos - literal_start) + new[literal_start:pos]
            )
        ops += COPY + struct.pack(">II", old_pos, length)
        pos += length
        literal_start = pos
    if literal_start < len(new):
        ops += (
            INSERT + struct.pack(">I", len(new) - literal_start) + new[literal_start:]
        )
    return bytes(ops)


def create_patch(old: bytes, new: bytes) -> bytes:
    payload = lzma.compress(make_ops(old, new), preset=9 | lzma.PRESET_EXTREME)
    return HEADER.pack(MAGIC, sha1(old), sha1(new)) + payload


def apply_patch(old: bytes, patch: bytes) -> bytes:
    magic, old_hash, new_hash = HEADER.unpack_from(patch)
    if magic != MAGIC:
        sys.exit("not a meelemod patch")
    if sha1(old) != old_hash:
        sys.exit("wrong base main.dol, need vanilla NTSC 1.02 (GALE01)")
    ops = lzma.decompress(patch[HEADER.size :])
    out = bytearray()
    pos = 0
    while pos < len(ops):
        kind = ops[pos : pos + 1]
        if kind == COPY:
            old_pos, length = struct.unpack_from(">II", ops, pos + 1)
            out += old[old_pos : old_pos + length]
            pos += 9
        elif kind == INSERT:
            (length,) = struct.unpack_from(">I", ops, pos + 1)
            out += ops[pos + 5 : pos + 5 + length]
            pos += 5 + length
        else:
            sys.exit("corrupt patch")
    if sha1(bytes(out)) != new_hash:
        sys.exit("patched main.dol hash mismatch, corrupt patch")
    return bytes(out)


def dol_size(header: bytes) -> int:
    offsets = struct.unpack_from(">%dI" % DOL_SECTION_COUNT, header, 0)
    sizes = struct.unpack_from(">%dI" % DOL_SECTION_COUNT, header, DOL_SIZES_OFFSET)
    return max(offset + size for offset, size in zip(offsets, sizes))


def read_iso_dol(iso: Path) -> bytes:
    with iso.open("rb") as file:
        file.seek(0)
        if file.read(6) != b"GALE01":
            sys.exit("not an NTSC 1.02 GALE01 iso, convert other formats to iso first")
        file.seek(DOL_POINTER_OFFSET)
        (dol_offset,) = struct.unpack(">I", file.read(4))
        file.seek(dol_offset)
        header = file.read(0x100)
        file.seek(dol_offset)
        return file.read(dol_size(header))


def write_iso(src: Path, dst: Path, new_dol: bytes) -> None:
    shutil.copyfile(src, dst)
    with dst.open("r+b") as file:
        file.seek(0, 2)
        end = max(file.tell(), ISO_SIZE)
        dol_offset = -(-end // DOL_ALIGN) * DOL_ALIGN
        file.seek(dol_offset)
        file.write(new_dol)
        file.seek(DOL_POINTER_OFFSET)
        file.write(struct.pack(">I", dol_offset))


def read_patch(path: Path) -> bytes:
    if not path.exists():
        sys.exit(f"missing {path}")
    return path.read_bytes()


def cmd_create(args: argparse.Namespace) -> None:
    old = Path(args.vanilla).read_bytes()
    if hashlib.sha1(old).hexdigest() != VANILLA_SHA1:
        sys.exit("vanilla dol sha1 mismatch")
    patch = create_patch(old, Path(args.built).read_bytes())
    Path(args.out).write_bytes(patch)
    print(f"wrote {args.out} ({len(patch)} bytes)")


def cmd_install(args: argparse.Namespace) -> None:
    patch = read_patch(Path(args.patch))
    source = Path(args.source)
    if args.dol:
        new_dol = apply_patch(source.read_bytes(), patch)
        Path(args.out).write_bytes(new_dol)
    else:
        new_dol = apply_patch(read_iso_dol(source), patch)
        write_iso(source, Path(args.out), new_dol)
    print(f"wrote {args.out}")


def main() -> None:
    parser = argparse.ArgumentParser(description="meelemod patcher")
    sub = parser.add_subparsers(dest="command", required=True)
    create = sub.add_parser("create", help="make a patch from vanilla and built dol")
    create.add_argument("vanilla")
    create.add_argument("built")
    create.add_argument("out")
    create.set_defaults(func=cmd_create)
    install = sub.add_parser("install", help="patch your own vanilla iso or main.dol")
    install.add_argument("source", help="vanilla NTSC 1.02 iso, or main.dol with --dol")
    install.add_argument("out", help="output iso, or main.dol with --dol")
    install.add_argument("--dol", action="store_true", help="patch a bare main.dol")
    install.add_argument(
        "--patch", default=str(Path(__file__).with_name("meelemod.patch"))
    )
    install.set_defaults(func=cmd_install)
    args = parser.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
