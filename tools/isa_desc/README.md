# Unified instruction metadata

This directory holds the unified instruction encoding schema and the
per-ISA generators.  It covers:

- **LoongArch64**: the `la_gen_bucket_*` mask/match table in
  `tools/isa_desc/loongarch/insns.yaml` (239 entries), from which
  `tools/insn_gen.py` generates `bochs-3.1/cpu/loongarch/generated/la_decode.inc`.
- **RISC-V64**: a 55-instruction base integer + M + Zicsr subset.
- **ARM64**: a 38-instruction fixed 4-byte subset (branches, conditions,
  TBZ/TBNZ, ADR/ADRP, ADD/SUB immediate, MOVZ/MOVK, LDP/STP/LDPSW,
  LDR/STR, SVC/HVC/SMC).
- **LinxISA**: a 63-instruction 16/32/48-bit variable-length subset
  (compressed ALU/load-store, block heads, FENTRY/FEXIT, PCR loads,
  CMP/ALU/MUL/DIV, one HL form).
- **x86-64**: a metadata-only catalog imported from
  `ia_opcodes.def` + `ia_opcodes_evex.def` (3,686 records).  Execution
  remains on `fetchdecode`; no x86 decode table is generated.

The schema is a build-time metadata format.  Generated tables are
validated against the existing hand-written decoders before being used
by the optional runtime self-check.

## Layout

```text
tools/isa_desc/
  schema/insn.schema.json       JSON Schema for one ISA description
  loongarch/insns.yaml          LoongArch64 base decoder table
  riscv/insns.yaml              RISC-V subset
  arm64/insns.yaml              ARM64 fixed 4-byte subset
  linx/insns.yaml               LinxISA 16/32/48-bit subset
  x86/opcodes.yaml              x86 metadata-only catalog
  generated/                    local generator staging output (untracked)

bochs-3.1/cpu/<isa>/generated/  installed C++ headers/tables consumed by the build
```

Generated files:

- `<isa>_decode.inc`: `{mask, match, op}` buckets and a generated decode
  function.
- `<isa>_disasm.inc`: opcode -> mnemonic/format table.
- `<isa>_tests.json`: per-instruction encode/decode/disasm expectations.

## Commands

From the repository root (Python 3 + PyYAML):

```bash
python3 tools/import_x86.py         # refresh x86 metadata-only catalog
python3 tools/insn_gen.py           # regenerate and install decode/disasm/tests
python3 tools/insn_verify.py        # verify tables against decoders and test corpora
```

On Windows with WSL:

```powershell
wsl python3 tools/import_x86.py
wsl python3 tools/insn_gen.py
wsl python3 tools/insn_verify.py
```

`insn_verify.py` also checks optional debugger disassembly logs under `logs/`
(or `$INSN_VERIFY_LOG_DIR`) named `<isa>-internal-debugger-*.log` when present;
missing log files are skipped cleanly.

## Adding an instruction

1. Add a record to `<isa>/insns.yaml`:

```yaml
- name: add
  mnemonic: add
  opcode_id: 31
  length: 4
  mask: 0xfe00707f
  match: 0x33
  extension: I
  semantics: riscv_add
  fields:
    rd: { bits: "11:7", type: gpr }
    rs1: { bits: "19:15", type: gpr }
    rs2: { bits: "24:20", type: gpr }
  operands: [rd, rs1, rs2]
  disasm: "add {rd}, {rs1}, {rs2}"
```

2. Run `python3 tools/insn_gen.py`.
3. Implement the `semantics` handler in the ISA backend (or reuse an
   existing one).
4. Run `python3 tools/insn_verify.py` and the normal regression.

The generator checks:

- required fields and unique `opcode_id`;
- `match & ~mask == 0`;
- supported lengths (2/4/6/8 bytes);
- bucket coverage (`mask` must pin all bucket bits, otherwise the record
  goes to the fallback bucket).

## Verification result

```text
LA table equality: PASS (239 entries, 20 buckets)
LA round-trip: 239/239
LA decode corpus: 100956 cases, 0 mismatches
RV round-trip: 55/55
RV log vectors: 0 total, 0 matched, 0 outside subset, 0 mismatched
ARM64 round-trip: 38/38
ARM64 hand corpus: 646 cases, 0 mismatches
ARM64 log vectors: 0 total, 0 matched, 0 outside subset, 0 mismatched
Linx round-trip: 63/63
Linx hand corpus: 1071 cases, 0 mismatches
Linx log vectors: 0 total, 0 matched, 0 outside subset, 0 mismatched
x86 catalog: 3686 records (2353 + 1333), 3684 real, PASS
RESULT: PASS
```

LoongArch bucket tables parsed from
`bochs-3.1/cpu/loongarch/generated/la_decode.inc` are compared entry-for-entry
against the YAML records and tested across 100,956 encodings.  ARM64 and
LinxISA are verified against reference mask rules and round-trip vectors
(plus optional debugger log vectors when present).  x86 compares the catalog
against a fresh parse of `ia_opcodes*.def`.

## Runtime build flag

Set `BX_SUPPORT_GEN_INSN_TABLES` to `1` (MSVC: in `bochs-3.1/config-win.h`;
autotools: `--enable-gen-insn-tables`).  The generator installs
`<isa>_decode.inc` and `<isa>_disasm.inc` under
`bochs-3.1/cpu/<isa>/generated/`.

With the flag enabled:

- each backend runs the generated decoder self-test once at reset;
- ARM64 `dbg_disasm` uses `arm64_format_generated()` for its 38-record
  subset and falls back to the hand path for everything else;
- LinxISA `dbg_disasm` uses `linx_format_generated()` for all 63 records,
  including 16/32/48-bit length selection, FENTRY/FEXIT stack size,
  CMP source modifiers and HL PC-relative targets.

The generated formatter produces byte-identical text to the hand
disassembler for all 38 ARM64 and 63 LinxISA subset vectors.  Execution
semantics remain in the hand-written backends.

### Performance (Release x64)

`u` over repeated vector blobs, output redirected to NUL, median of 5:

| ISA | instructions | generated | hand | delta |
|---|---:|---:|---:|---:|
| ARM64 | 7,600 | 84.1 ms | 102.5 ms | -18.0% |
| LinxISA | 12,600 | 1,166.6 ms | 1,132.4 ms | +3.0% |

The formatter is performance-neutral within noise.  The generated
decoder is therefore **not** replacing the runtime execution decoders:
the metadata covers a subset, opcode ids do not carry semantics, and a
table lookup before the existing hand handler would add work.  The flag
remains a validation/disassembly integration with hand fallbacks.

## Scope / next steps

- ARM64 is a fixed 4-byte subset; LinxISA covers 16/32/48-bit common
  forms; RISC-V compressed forms and more LinxISA HL forms need
  additional records.
- x86 remains on `ia_opcodes.def`/`fetchdecode`; the catalog is for
  documentation, tests and tooling.
- Next: expand the ARM64/LinxISA formatter coverage and consider using
  the generated decoder only where a full instruction table can replace
  the hand decoder without dual-maintenance overhead.
