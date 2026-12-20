#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Verify generated instruction tables against existing hand-written decoders
and debugger disassembly logs."""
import json
import os
import random
import re
import sys

import yaml

HERE = os.path.dirname(os.path.abspath(__file__))
DESC = os.path.join(HERE, "isa_desc")
LA_SRC = os.path.join(HERE, "..", "bochs-3.1", "cpu", "loongarch", "generated",
                      "la_decode.inc")
LOG_DIR = os.environ.get(
    "INSN_VERIFY_LOG_DIR", os.path.abspath(os.path.join(HERE, "..", "logs"))
)

LOG_FILES = {
    "loongarch64": [
        os.path.join(LOG_DIR, "loongarch-internal-debugger-full.log"),
        os.path.join(LOG_DIR, "loongarch-internal-debugger-linux.log"),
    ],
    "riscv64": [
        os.path.join(LOG_DIR, "riscv-internal-debugger-full.log"),
        os.path.join(LOG_DIR, "riscv-internal-debugger-linux.log"),
    ],
    "arm64": [
        os.path.join(LOG_DIR, "arm64-internal-debugger-full.log"),
        os.path.join(LOG_DIR, "arm64-internal-debugger-linux.log"),
    ],
    "linx": [
        os.path.join(LOG_DIR, "linx-internal-debugger-full.log"),
        os.path.join(LOG_DIR, "linx-internal-debugger-linux.log"),
    ],
}

ARM64_COND = ["eq", "ne", "cs", "cc", "mi", "pl", "vs", "vc",
              "hi", "ls", "ge", "lt", "gt", "le", "al", "nv"]


def parse_la_original():
    text = open(LA_SRC, encoding="utf-8").read()
    body = re.search(r"enum\s+la_op_t\s*\{(.*?)\};", text, re.S).group(1)
    enum_names = {}
    for m in re.finditer(r"LA_([A-Z0-9_]+)\s*=\s*(\d+)", body):
        enum_names[int(m.group(2))] = m.group(1).lower()
    names_body = re.search(r"static const char \*const la_op_names\[\]\s*=\s*\{(.*?)\};",
                           text, re.S).group(1)
    op_names = re.findall(r'"([^"]*)"', names_body)
    buckets = {}
    for m in re.finditer(r"static const bx_insn_entry\s+la_gen_bucket_(\w+)\[\]\s*=\s*\{(.*?)\};",
                         text, re.S):
        bucket = m.group(1)
        entries = []
        for e in re.finditer(r"\{\s*(0x[0-9a-fA-F]+)(?:ULL|u|U)?\s*,\s*(0x[0-9a-fA-F]+)(?:ULL|u|U)?\s*,\s*(\d+)\s*\}",
                             m.group(2)):
            mask = int(e.group(1), 16) & 0xFFFFFFFF
            match = int(e.group(2), 16) & 0xFFFFFFFF
            entries.append((mask, match, int(e.group(3))))
        buckets[bucket] = entries
    return buckets, op_names


def load_yaml(isa):
    path = os.path.join(DESC, isa, "insns.yaml")
    with open(path, encoding="utf-8") as f:
        doc = yaml.safe_load(f)
    for idx, ins in enumerate(doc["instructions"]):
        if "opcode_id" not in ins:
            ins["opcode_id"] = idx + 1
    return doc


def length_cfg(doc, length):
    dec = doc["decode"]
    lengths = dec.get("lengths")
    if lengths:
        return lengths[str(length)]
    return dec


def generated_groups(doc):
    groups = {}
    for ins in doc["instructions"]:
        cfg = length_cfg(doc, ins["length"])
        b = ins.get("bucket")
        if not b:
            cov = cfg["bucket_coverage_mask"]
            if (ins["mask"] & cov) == cov:
                b = "%02x" % ((ins["match"] >> cfg["bucket_shift"]) & cfg["bucket_mask"])
            else:
                b = cfg.get("fallback_bucket", "any")
        b = b.replace("la_bucket_", "")
        groups.setdefault(ins["length"], {}).setdefault(b, []).append(
            (ins["mask"], ins["match"], ins["opcode_id"]))
    return groups


def decode(insn, length, groups, doc):
    cfg = length_cfg(doc, length)
    by_len = groups.get(length, {})
    key = "%02x" % ((insn >> cfg["bucket_shift"]) & cfg["bucket_mask"])
    for mask, match, op in by_len.get(key, []):
        if (insn & mask) == match:
            return op
    fb = cfg.get("fallback_bucket", "any")
    if key != fb:
        for mask, match, op in by_len.get(fb, []):
            if (insn & mask) == match:
                return op
    return 0


def bits_value(insn, spec):
    bits = spec if isinstance(spec, list) else [spec]
    width_total = 0
    v = 0
    for item in bits:
        if ":" in item:
            hi, lo = (int(x) for x in item.split(":"))
        else:
            hi = lo = int(item)
        width = hi - lo + 1
        v = (v << width) | ((insn >> lo) & ((1 << width) - 1))
        width_total += width
    return v, width_total


def field_value(insn, field):
    v, width = bits_value(insn, field["bits"])
    if field.get("signed") and width > 0 and (v & (1 << (width - 1))):
        v -= (1 << width)
    if field.get("scale"):
        v *= field["scale"]
    return v


def format_mnemonic(ins, insn):
    text = ins["mnemonic"]
    for name, field in (ins.get("fields") or {}).items():
        if "{" + name + "}" not in text:
            continue
        v = field_value(insn, field)
        if field.get("type") == "enum":
            text = text.replace("{%s}" % name, str(field.get("enum", {}).get(v, v)))
        else:
            text = text.replace("{%s}" % name, str(v))
    return text.split()[0] if text else text


def format_disasm(ins, insn, pc=0):
    text = ins.get("disasm") or ins["mnemonic"]
    for name, field in (ins.get("fields") or {}).items():
        if "{" + name + "}" not in text:
            continue
        v = field_value(insn, field)
        ftype = field.get("type")
        if ftype == "enum":
            rep = str(field.get("enum", {}).get(v, v))
        elif ftype == "gpr_x":
            rep = "x%u" % v
        elif ftype == "gpr_w":
            rep = "w%u" % v
        elif ftype == "pc_rel":
            target = pc + v
            rep = "0x%08x_%08x" % ((target >> 32) & 0xFFFFFFFF, target & 0xFFFFFFFF)
        else:
            rep = str(v)
        text = text.replace("{%s}" % name, rep)
    return text


def parse_log_vectors(paths, widths):
    vectors = []
    pat = re.compile(r"^([0-9a-fA-F]+):\s+([^\s;]+).*;\s*([0-9a-fA-F]+)\s*$")
    for path in paths:
        if not os.path.exists(path):
            continue
        for line in open(path, encoding="utf-8", errors="ignore"):
            m = pat.match(line.strip())
            if not m:
                continue
            mn = m.group(2)
            hx = m.group(3)
            if len(hx) not in widths:
                continue
            raw = int.from_bytes(bytes.fromhex(hx), "little")
            vectors.append((raw, len(hx) // 2, mn, os.path.basename(path)))
    return vectors


def verify_loongarch():
    orig, op_names = parse_la_original()
    doc = load_yaml("loongarch")
    gen = generated_groups(doc)[4]
    ok = True
    if set(orig) != set(gen):
        print("LA bucket set mismatch: only-orig=%s only-gen=%s" %
              (sorted(set(orig) - set(gen)), sorted(set(gen) - set(orig))))
        ok = False
    for b in sorted(set(orig) & set(gen)):
        if orig[b] != gen[b]:
            print("LA bucket %s mismatch: orig %d entries, gen %d entries" %
                  (b, len(orig[b]), len(gen[b])))
            for i, (a, c) in enumerate(zip(orig[b], gen[b])):
                if a != c:
                    print("  first diff at %d: orig=%r gen=%r" % (i, a, c))
                    break
            ok = False
    print("LA table equality: %s (%d entries, %d buckets)" %
          ("PASS" if ok else "FAIL", sum(len(v) for v in orig.values()), len(orig)))

    roundtrip = 0
    for ins in doc["instructions"]:
        op = decode(ins.get("test_encoding", ins["match"]), 4, {4: gen}, doc)
        if op == ins["opcode_id"]:
            roundtrip += 1
        else:
            print("LA round-trip mismatch: %s match=0x%x -> %u" %
                  (ins["name"], ins.get("test_encoding", ins["match"]), op))
            ok = False
    print("LA round-trip: %d/%d" % (roundtrip, len(doc["instructions"])))
    rng = random.Random(20261213)
    corpus = []
    for entries in orig.values():
        for mask, match, _ in entries:
            corpus.append(match)
            free = (~mask) & 0xFFFFFFFF
            for _ in range(3):
                corpus.append((match | (rng.getrandbits(32) & free)) & 0xFFFFFFFF)
    corpus.extend(rng.getrandbits(32) for _ in range(100000))
    mismatches = 0
    for insn in corpus:
        a = decode(insn, 4, {4: orig}, doc)
        b = decode(insn, 4, {4: gen}, doc)
        if a != b:
            if mismatches < 5:
                print("LA decode mismatch insn=0x%08x orig=%u gen=%u" % (insn, a, b))
            mismatches += 1
    print("LA decode corpus: %d cases, %d mismatches" % (len(corpus), mismatches))
    return ok and mismatches == 0


def verify_riscv():
    doc = load_yaml("riscv")
    groups = generated_groups(doc)
    dec = length_cfg(doc, 4)
    by_id = {ins["opcode_id"]: ins["mnemonic"] for ins in doc["instructions"]}

    roundtrip = 0
    for ins in doc["instructions"]:
        op = decode(ins["match"], 4, groups, doc)
        if op == ins["opcode_id"]:
            roundtrip += 1
        else:
            print("RV round-trip mismatch: %s match=0x%x -> %u" %
                  (ins["mnemonic"], ins["match"], op))
    print("RV round-trip: %d/%d" % (roundtrip, len(doc["instructions"])))

    vectors = parse_log_vectors(LOG_FILES["riscv64"], (8,))
    matched = 0
    outside = 0
    bad = 0
    for insn, length, mn, src in vectors:
        op = decode(insn, length, groups, doc)
        if op == 0:
            outside += 1
            continue
        gen_mn = by_id.get(op, "?")
        if gen_mn == mn:
            matched += 1
        else:
            if bad < 10:
                print("RV disasm mismatch: 0x%08x log=%s gen=%s (%s)" %
                      (insn, mn, gen_mn, src))
            bad += 1
    print("RV log vectors: %d total, %d matched, %d outside subset, %d mismatched" %
          (len(vectors), matched, outside, bad))
    return roundtrip == len(doc["instructions"]) and bad == 0


def arm64_hand(insn):
    if insn == 0xD503201F:
        return "nop"
    if (insn & 0x7C000000) == 0x14000000:
        return "bl" if (insn & 0x80000000) else "b"
    if (insn & 0xFF000010) == 0x54000000:
        return "b." + ARM64_COND[insn & 15]
    if (insn & 0x7E000000) == 0x34000000:
        return "cbnz" if (insn & 0x01000000) else "cbz"
    if (insn & 0x7E000000) == 0x36000000:
        return "tbnz" if (insn & 0x01000000) else "tbz"
    if (insn & 0x3A000000) == 0x28000000:
        load = (insn >> 22) & 1
        opc = (insn >> 30) & 3
        if load:
            return "ldpsw" if opc == 1 else "ldp"
        return "stp"
    if (insn & 0xFFFFFC1F) == 0xD61F0000:
        return "br"
    if (insn & 0xFFFFFC1F) == 0xD63F0000:
        return "blr"
    if (insn & 0xFFFFFC1F) == 0xD65F0000:
        return "ret"
    if (insn & 0x1F000000) == 0x10000000:
        return "adrp" if (insn & 0x80000000) else "adr"
    if (insn & 0x1F000000) == 0x11000000:
        sf = (insn >> 31) & 1
        sub = (insn >> 30) & 1
        setflags = (insn >> 29) & 1
        if (insn >> 22) & 3:
            return None
        if sub:
            return "subs" if setflags else "sub"
        return "adds" if setflags else "add"
    if (insn & 0x7F800000) in (0x52800000, 0x72800000):
        return "movk" if (insn & 0x20000000) else "movz"
    if (insn & 0x3B000000) == 0x39000000:
        size = (insn >> 30) & 3
        opc = (insn >> 22) & 3
        if opc == 2 and size == 2:
            return "ldrsw"
        return "ldr" if opc == 1 else "str"
    if (insn & 0xFFE0001F) == 0xD4000001:
        return "svc"
    if (insn & 0xFFE0001F) == 0xD4000002:
        return "hvc"
    if (insn & 0xFFE0001F) == 0xD4000003:
        return "smc"
    return None


def verify_arm64():
    doc = load_yaml("arm64")
    groups = generated_groups(doc)
    by_id = {ins["opcode_id"]: ins for ins in doc["instructions"]}
    ok = True

    roundtrip = 0
    for ins in doc["instructions"]:
        op = decode(ins["match"], ins["length"], groups, doc)
        if op == ins["opcode_id"]:
            roundtrip += 1
        else:
            print("ARM64 round-trip mismatch: %s match=0x%08x -> %u" %
                  (ins["name"], ins["match"], op))
            ok = False
    print("ARM64 round-trip: %d/%d" % (roundtrip, len(doc["instructions"])))

    rng = random.Random(20261214)
    cases = 0
    bad = 0
    for ins in doc["instructions"]:
        free = (~ins["mask"]) & 0xFFFFFFFF
        corpus = [ins["match"]]
        for _ in range(16):
            corpus.append((ins["match"] | (rng.getrandbits(32) & free)) & 0xFFFFFFFF)
        for enc in corpus:
            op = decode(enc, 4, groups, doc)
            if op == 0:
                continue
            gen_mn = format_mnemonic(by_id[op], enc)
            hand = arm64_hand(enc)
            cases += 1
            if hand != gen_mn:
                if bad < 10:
                    print("ARM64 hand mismatch: 0x%08x gen=%s hand=%s" %
                          (enc, gen_mn, hand))
                bad += 1
    print("ARM64 hand corpus: %d cases, %d mismatches" % (cases, bad))

    vectors = parse_log_vectors(LOG_FILES["arm64"], (8,))
    matched = 0
    outside = 0
    vbad = 0
    for insn, length, mn, src in vectors:
        op = decode(insn, length, groups, doc)
        if op == 0:
            outside += 1
            continue
        gen_mn = format_mnemonic(by_id[op], insn)
        if gen_mn == mn:
            matched += 1
        else:
            if vbad < 10:
                print("ARM64 disasm mismatch: 0x%08x log=%s gen=%s (%s)" %
                      (insn, mn, gen_mn, src))
            vbad += 1
    print("ARM64 log vectors: %d total, %d matched, %d outside subset, %d mismatched" %
          (len(vectors), matched, outside, vbad))
    return ok and bad == 0 and vbad == 0


LINX_COND = ["eq", "ne", "and", "or", "lt", "ge", "ltu", "geu"]


def linx_hand(raw, length):
    if length == 2:
        hw = raw & 0xFFFF
        low4 = hw & 0xF
        inner = (hw >> 4) & 3
        if hw == 0:
            return "c.bstop"
        if low4 == 2:
            return "c.bstart.direct"
        if low4 == 4:
            return "c.bstart.cond"
        if low4 == 6:
            rd = (hw >> 11) & 31
            if inner == 0:
                return "c.mov"
            if inner == 1:
                return "c.setret" if rd == 10 else "c.movi"
            return "c.setc.eq" if inner == 2 else "c.setc.ne"
        if low4 == 8:
            return ["c.add", "c.sub", "c.and", "c.or"][inner]
        if low4 == 0xA:
            return ["c.lwi", "c.ldi", "c.swi", "c.sdi"][inner]
        if low4 == 0xC:
            hi = (hw >> 12) & 0xF
            if inner == 0:
                return "c.addi"
            if inner == 2 and hi == 1:
                return "c.srli" if (hw & 0x800) else "c.slli"
        return None

    if length == 4:
        w = raw & 0xFFFFFFFF
        low7 = w & 0x7F
        funct = (w >> 12) & 7
        if w == 1:
            return "bstop"
        if (w & 0x000FFFFF) == 0x0302B and (w >> 24) == 0:
            return "acrc"
        if (w & 0x000FFFFF) == 0x0302B and (w >> 24) == 1:
            return "acre"
        if (w & 0x0FFFFFFF) == 0x010102B:
            return "ebreak"
        if low7 == 0x11:
            return "bstart.split.direct"
        if low7 == 0x21:
            return "bstart.split.cond"
        if low7 == 0x01:
            b8 = (w >> 8) & 0xF
            b4 = (w >> 4) & 0xF
            if funct == 1 and b8 == 0 and b4 == 8:
                return "bstart.sys"
            if funct == 1 and b8 == 0 and b4 == 0:
                return "bstart.fall"
            if b8 == 0 and b4 == 0:
                return {2: "bstart.direct", 3: "bstart.cond", 4: "bstart.call",
                        5: "bstart.ind", 7: "bstart.ret"}.get(funct)
            return None
        if low7 == 0x41:
            return {0: "fentry", 1: "fexit", 2: "fret.ra", 3: "fret.stk"}.get(funct)
        if low7 == 0x07:
            return "addtpc"
        if low7 == 0x17:
            return "lui"
        if low7 == 0x05:
            return ["add", "sub", "and", "or", "xor", "srl", "sra", "sll"][funct]
        if low7 == 0x15:
            return ["addi", "subi", "andi", "ori", "xori", "srli", "srai", "slli"][funct]
        if low7 == 0x39:
            return {0: "lb.pcr", 2: "lw.pcr", 3: "ld.pcr"}.get(funct)
        if low7 == 0x45:
            return "cmp." + LINX_COND[funct]
        if low7 == 0x55:
            return "cmp." + LINX_COND[funct] + "i"
        if low7 == 0x47:
            return {0: "mul", 2: "mulw"}.get(funct)
        if low7 == 0x57:
            return "div"
        return None

    if length == 6:
        if (raw & 0x00000000707FFFFF) == 0x000000003039001E:
            return "hl.ld.pcr"
        return None

    return None


def verify_linx():
    doc = load_yaml("linx")
    groups = generated_groups(doc)
    by_id = {ins["opcode_id"]: ins for ins in doc["instructions"]}
    ok = True

    roundtrip = 0
    for ins in doc["instructions"]:
        op = decode(ins["match"], ins["length"], groups, doc)
        if op == ins["opcode_id"]:
            roundtrip += 1
        else:
            print("Linx round-trip mismatch: %s match=0x%x -> %u" %
                  (ins["name"], ins["match"], op))
            ok = False
    print("Linx round-trip: %d/%d" % (roundtrip, len(doc["instructions"])))

    rng = random.Random(20261215)
    cases = 0
    bad = 0
    for ins in doc["instructions"]:
        bits = 8 * ins["length"]
        free = ((1 << bits) - 1) & ~ins["mask"]
        corpus = [ins["match"]]
        for _ in range(16):
            corpus.append((ins["match"] | (rng.getrandbits(bits) & free)) & ((1 << bits) - 1))
        for enc in corpus:
            op = decode(enc, ins["length"], groups, doc)
            if op == 0:
                continue
            gen_mn = format_mnemonic(by_id[op], enc)
            hand = linx_hand(enc, ins["length"])
            cases += 1
            if hand != gen_mn:
                if bad < 10:
                    print("Linx hand mismatch: len=%u 0x%x gen=%s hand=%s" %
                          (ins["length"], enc, gen_mn, hand))
                bad += 1
    print("Linx hand corpus: %d cases, %d mismatches" % (cases, bad))

    vectors = parse_log_vectors(LOG_FILES["linx"], (4, 8, 12, 16))
    matched = 0
    outside = 0
    vbad = 0
    for insn, length, mn, src in vectors:
        op = decode(insn, length, groups, doc)
        if op == 0:
            outside += 1
            continue
        gen_mn = format_mnemonic(by_id[op], insn)
        if gen_mn == mn:
            matched += 1
        else:
            if vbad < 10:
                print("Linx disasm mismatch: len=%u 0x%x log=%s gen=%s (%s)" %
                      (length, insn, mn, gen_mn, src))
            vbad += 1
    print("Linx log vectors: %d total, %d matched, %d outside subset, %d mismatched" %
          (len(vectors), matched, outside, vbad))
    return ok and bad == 0 and vbad == 0


def verify_x86():
    import import_x86 as x86
    path = os.path.join(DESC, "x86", "opcodes.yaml")
    with open(path, encoding="utf-8") as f:
        doc = yaml.safe_load(f)
    expected = []
    for label, src in x86.SOURCES:
        expected.extend(x86.parse_file(label, src))
    got = doc.get("instructions", [])
    counts = doc.get("record_counts", {})
    ok = True
    if len(got) != len(expected):
        print("x86 catalog count mismatch: catalog=%d defs=%d" % (len(got), len(expected)))
        ok = False
    for i, (a, b) in enumerate(zip(got, expected)):
        for key in ("name", "intel", "gas", "source", "line"):
            if a.get(key) != b.get(key):
                if ok:
                    print("x86 catalog mismatch at %d: %s catalog=%r defs=%r" %
                          (i, key, a.get(key), b.get(key)))
                ok = False
                break
    by_name = {r["name"]: r for r in got}
    for name in ("ADC_EbGb", "ADD_EbIb", "MOV_EwGw", "VADDPS_VpsHpsWps"):
        if name not in by_name:
            print("x86 catalog missing " + name)
            ok = False
    print("x86 catalog: %d records (%d + %d), %d real, %s" %
          (len(got), counts.get("ia_opcodes.def", 0),
           counts.get("ia_opcodes_evex.def", 0),
           counts.get("real_instructions", 0), "PASS" if ok else "FAIL"))
    return ok


def main():
    ok_la = verify_loongarch()
    ok_rv = verify_riscv()
    ok_arm = verify_arm64()
    ok_linx = verify_linx()
    ok_x86 = verify_x86()
    print("RESULT: %s" % ("PASS" if all((ok_la, ok_rv, ok_arm, ok_linx, ok_x86)) else "FAIL"))
    return 0 if all((ok_la, ok_rv, ok_arm, ok_linx, ok_x86)) else 1


if __name__ == "__main__":
    sys.exit(main())
