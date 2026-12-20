#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Attach the LinxISA PTO ISA identity ELF note to a Linx userland binary.

The official LinxISA Linux ELF loader refuses to execute an EM_LINXISA image
unless one of its PT_NOTE segments carries the canonical PTO identity note
(name "PTO\\0", type 1, 165-byte compact JSON descriptor).  This script
appends a new PT_NOTE program header and note record to an ELF64 image.
"""
import argparse
import json
import struct
import sys

EM_LINXISA = 233
PT_NOTE = 4
PF_R = 4
PTO_NOTE_TYPE = 1
PTO_NOTE_NAME = b"PTO\0"
PTO_NAMESZ = len(PTO_NOTE_NAME)
PTO_ALIGN = 4

DEFAULT_RELEASE = "0.58.6"
DEFAULT_ABI = "pto-isa-0.58.6-mode-function-v1"
DEFAULT_SHA256 = (
    "a757f2e50ec8050d2131b6b9ad38657511df80cf3f9424d5f009ea6e0cc35839"
)


def build_descriptor(release, abi, sha256):
    desc = json.dumps(
        {
            "encoding_abi": abi,
            "encoding_projection_sha256": sha256,
            "release": release,
        },
        sort_keys=True,
        separators=(",", ":"),
    ).encode("ascii")
    if len(desc) != 165:
        raise ValueError("PTO descriptor must be 165 bytes, got %d" % len(desc))
    return desc


def build_note(release, abi, sha256):
    desc = build_descriptor(release, abi, sha256)
    note = struct.pack(
        "<III", PTO_NAMESZ, len(desc), PTO_NOTE_TYPE
    ) + PTO_NOTE_NAME + desc
    pad = (-len(note)) % PTO_ALIGN
    return note + b"\0" * pad


def patch_elf(data, note):
    if len(data) < 64 or data[:4] != b"\x7fELF":
        raise ValueError("not an ELF file")
    if data[4] != 2 or data[5] != 1:
        raise ValueError("expected little-endian ELF64")
    phoff = struct.unpack_from("<Q", data, 0x20)[0]
    phentsize = struct.unpack_from("<H", data, 0x36)[0]
    phnum = struct.unpack_from("<H", data, 0x38)[0]
    if phentsize < 56:
        raise ValueError("invalid e_phentsize %d" % phentsize)
    if phoff + phentsize * phnum > len(data):
        raise ValueError("program header table out of bounds")
    if phnum >= 0xFFFF:
        raise ValueError("no spare program header slot")

    image = bytearray(data)
    struct.pack_into("<H", image, 0x12, EM_LINXISA)

    old_phdrs = bytes(image[phoff:phoff + phentsize * phnum])
    new_phoff = (len(image) + 7) & ~7
    image.extend(b"\0" * (new_phoff - len(image)))

    table_end = new_phoff + phentsize * (phnum + 1)
    note_off = (table_end + 3) & ~3
    new_phdr = struct.pack(
        "<IIQQQQQQ",
        PT_NOTE,
        PF_R,
        note_off,
        note_off,
        note_off,
        len(note),
        len(note),
        PTO_ALIGN,
    )
    new_phdr += b"\0" * (phentsize - len(new_phdr))

    image.extend(old_phdrs)
    image.extend(new_phdr)
    image.extend(b"\0" * (note_off - len(image)))
    image.extend(note)

    struct.pack_into("<Q", image, 0x20, new_phoff)
    struct.pack_into("<H", image, 0x38, phnum + 1)
    return bytes(image), new_phoff, note_off


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", help="input ELF64 little-endian image")
    parser.add_argument("output", nargs="?", help="output path (default: in-place)")
    parser.add_argument("--release", default=DEFAULT_RELEASE)
    parser.add_argument("--encoding-abi", default=DEFAULT_ABI)
    parser.add_argument("--sha256", default=DEFAULT_SHA256)
    args = parser.parse_args(argv)

    note = build_note(args.release, args.encoding_abi, args.sha256)
    desc_len = len(build_descriptor(args.release, args.encoding_abi, args.sha256))
    with open(args.input, "rb") as f:
        data = f.read()
    image, phoff, note_off = patch_elf(data, note)
    dst = args.output or args.input
    with open(dst, "wb") as f:
        f.write(image)
    print(
        "patched %s: EM_LINXISA, PT_NOTE at %#x (phdr %#x), note=%d bytes, "
        "desc=%d bytes" % (dst, note_off, phoff, len(note), desc_len)
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
