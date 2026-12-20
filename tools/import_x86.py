#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Import x86 ia_opcodes*.def metadata into a unified catalog.

This is metadata only: x86 execution continues to use fetchdecode.  Opcode
map/ModRM/prefix attributes are not present in ia_opcodes.def and are not
invented here.
"""
import os
import re
import sys

import yaml

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, ".."))
OUT = os.path.join(HERE, "isa_desc", "x86", "opcodes.yaml")

SOURCES = [
    ("ia_opcodes.def", os.path.join(ROOT, "bochs-3.1", "cpu", "decoder", "ia_opcodes.def")),
    ("ia_opcodes_evex.def", os.path.join(ROOT, "bochs-3.1", "cpu", "decoder", "ia_opcodes_evex.def")),
]

SENTINELS = {"BX_IA_ERROR", "BX_INSERTED_OPCODE"}


def strip_comments(line):
    line = re.sub(r"/\*.*?\*/", "", line)
    pos = line.find("//")
    if pos >= 0:
        line = line[:pos]
    return line


def split_args(text):
    args = []
    cur = []
    depth = 0
    in_str = False
    for ch in text:
        if ch == '"':
            in_str = not in_str
        if not in_str:
            if ch in "([":
                depth += 1
            elif ch in ")]":
                depth -= 1
            elif ch == "," and depth == 0:
                args.append("".join(cur).strip())
                cur = []
                continue
        cur.append(ch)
    if cur:
        args.append("".join(cur).strip())
    return args


def unquote(s):
    s = s.strip()
    if len(s) >= 2 and s[0] == '"' and s[-1] == '"':
        return s[1:-1]
    return s


def parse_file(label, path):
    records = []
    cond_stack = []
    lines = open(path, encoding="utf-8", errors="ignore").read().splitlines()
    for lineno, raw in enumerate(lines, 1):
        stripped = raw.strip()
        if stripped.startswith("#if"):
            cond_stack.append(stripped[1:].strip())
            continue
        if stripped.startswith("#else"):
            if cond_stack:
                cond_stack[-1] = "!(" + cond_stack[-1] + ")"
            continue
        if stripped.startswith("#elif"):
            if cond_stack:
                cond_stack[-1] = "(" + cond_stack[-1] + ") || (" + stripped[5:].strip() + ")"
            continue
        if stripped.startswith("#endif"):
            if cond_stack:
                cond_stack.pop()
            continue
        line = strip_comments(raw)
        m = re.search(r"bx_define_opcode\s*\((.*)\)", line)
        if not m:
            continue
        args = split_args(m.group(1))
        if len(args) != 11:
            print("WARN: %s:%d expected 11 args, got %d" % (label, lineno, len(args)))
            continue
        name = args[0].strip()
        rec = {
            "name": name[6:] if name.startswith("BX_IA_") else name,
            "intel": unquote(args[1]),
            "gas": unquote(args[2]),
            "execute_mem": args[3].strip(),
            "execute_reg": args[4].strip(),
            "isa": args[5].strip(),
            "operands": [a.strip() for a in args[6:10]],
            "flags": args[10].strip(),
            "source": label,
            "line": lineno,
            "condition": " && ".join(cond_stack),
            "sentinel": name in SENTINELS,
        }
        records.append(rec)
    return records


def main():
    all_records = []
    counts = {}
    for label, path in SOURCES:
        if not os.path.exists(path):
            print("ERROR: missing " + path)
            return 1
        recs = parse_file(label, path)
        counts[label] = len(recs)
        all_records.extend(recs)
        print("%s: %d records" % (label, len(recs)))
    real = [r for r in all_records if not r["sentinel"]]
    doc = {
        "isa": "x86-64",
        "display_name": "x86-64 metadata catalog (execution remains fetchdecode)",
        "length_policy": {"kind": "variable", "units": [1]},
        "decode": {
            "bucket_shift": 0,
            "bucket_mask": 0xff,
            "bucket_coverage_mask": 0,
            "fallback_bucket": "any",
            "note": "encoding lives in fetchdecode_opmap*.h; this catalog is metadata only",
        },
        "record_counts": {
            "ia_opcodes.def": counts.get("ia_opcodes.def", 0),
            "ia_opcodes_evex.def": counts.get("ia_opcodes_evex.def", 0),
            "total": len(all_records),
            "real_instructions": len(real),
        },
        "instructions": all_records,
    }
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("# SPDX-License-Identifier: LGPL-2.1-or-later\n")
        f.write("# Derived from upstream Bochs bochs-3.1/cpu/decoder/ia_opcodes*.def\n")
        yaml.safe_dump(doc, f, sort_keys=False, allow_unicode=True, width=120)
    print("wrote %s: %d records (%d real)" % (OUT, len(all_records), len(real)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
