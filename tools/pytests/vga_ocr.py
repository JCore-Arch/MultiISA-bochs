# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Decode Bochs VGA text-mode screenshots with the built-in VGA font.

The X11/SDL2 backends render text with the 8x16 VGA font.  For the machine
text console the cell width is 8; the x86 VGA text mode uses 9-dot cells.
This module builds an exact glyph lookup from gui/font/vga.bitmap.h and
decodes a screenshot back to 80x25 text.  It is pure Python (Pillow only)
and avoids external OCR binaries.
"""

from __future__ import annotations

import re
from functools import lru_cache
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FONT_HEADER = ROOT / "bochs-3.1" / "gui" / "font" / "vga.bitmap.h"


@lru_cache(maxsize=1)
def load_font() -> tuple[dict[tuple[int, ...], int], dict[tuple[int, ...], int]]:
    text = FONT_HEADER.read_text(encoding="utf-8", errors="replace")
    head = text[text.index("bx_vgafont[256]") :]
    glyphs: list[tuple[int, ...]] = []
    for block in re.findall(r"\{\{([^}]*)\}\}", head)[:256]:
        values = [int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]{2})", block)]
        if len(values) != 16:
            raise ValueError(f"bad VGA glyph: {block!r}")
        glyphs.append(tuple(values))

    def rev8(value: int) -> int:
        return int(f"{value:08b}"[::-1], 2)

    normal: dict[tuple[int, ...], int] = {}
    inverse: dict[tuple[int, ...], int] = {}
    for ch, glyph in enumerate(glyphs):
        for variant in (
            glyph,
            tuple(rev8(v) for v in glyph),
        ):
            normal[variant] = ch
            inverse[tuple((~v) & 0xFF for v in variant)] = ch
    return normal, inverse


def _cell_bits(image: Image.Image, x0: int, y0: int, threshold: int = 80) -> tuple[int, ...]:
    rows: list[int] = []
    for y in range(16):
        row = 0
        for x in range(8):
            row = (row << 1) | (1 if image.getpixel((x0 + x, y0 + y)) > threshold else 0)
        rows.append(row)
    return tuple(rows)


def _best_match(
    bits: tuple[int, ...],
    normal: dict[tuple[int, ...], int],
    inverse: dict[tuple[int, ...], int],
) -> int:
    best_error = 1 << 30
    best_ch = 32
    for table in (normal, inverse):
        for pattern, ch in table.items():
            error = sum((a ^ b).bit_count() for a, b in zip(bits, pattern))
            if error < best_error:
                best_error = error
                best_ch = ch
    return best_ch


def decode_vga_text(
    image_path: str | Path,
    y0: int = 32,
    cols: int = 80,
    rows: int = 25,
    cell_w: int | None = None,
    cell_h: int = 16,
    threshold: int = 80,
) -> list[str]:
    from PIL import Image

    image = Image.open(image_path).convert("L")
    if cell_w is None:
        # The machine text console is 640 px wide (8-dot cells); the x86 VGA
        # text mode is 720 px wide (9-dot cells).
        if image.width >= cols * 9:
            cell_w = 9
        else:
            cell_w = 8
    normal, inverse = load_font()
    lines: list[str] = []
    for row in range(rows):
        chars: list[str] = []
        for col in range(cols):
            x0 = col * cell_w
            offsets = (0, 1) if cell_w == 9 else (0,)
            ch = None
            for offset in offsets:
                bits = _cell_bits(image, x0 + offset, y0 + row * cell_h, threshold)
                ch = normal.get(bits)
                if ch is None:
                    ch = inverse.get(bits)
                if ch is not None:
                    break
            if ch is None:
                bits = _cell_bits(image, x0, y0 + row * cell_h, threshold)
                ch = _best_match(bits, normal, inverse)
            chars.append(chr(ch) if 32 <= ch < 127 else " ")
        lines.append("".join(chars).rstrip())
    return lines


def find_text(image_path: str | Path, needle: str) -> bool:
    return any(needle in line for line in decode_vga_text(image_path))
