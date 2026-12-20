/////////////////////////////////////////////////////////////////////////
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026, jianglijia
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in
//    the documentation and/or other materials provided with the
//    distribution.
// 3. Neither the name of the copyright holder nor the names of its
//    contributors may be used to endorse or promote products derived
//    from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
/////////////////////////////////////////////////////////////////////////
//
//  Minimal RISC-V RV64I + M + Zicsr interpreter.
//
//  This is the first non-x86 backend and exists to validate the ISA /
//  machine abstraction end-to-end.  It implements:
//    - RV64I integer base (no compressed instructions)
//    - M extension (integer multiply/divide)
//    - Zicsr (machine-mode CSRs) and MRET
//    - M-mode only, bare metal (no MMU / no S-mode)
//
//  Memory and MMIO are delegated to bx_machine_c::read_phys/write_phys.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include <math.h>
#include <float.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "cpu/isa.h"
#include "cpu/mmu.h"
#include "cpu/wide_int.h"
#include "machine/machine.h"
#include "pc_system.h"
#if BX_DEBUGGER
#include "bx_debug/debug.h"
#endif

#define LOG_THIS genlog->

#if BX_SUPPORT_GEN_INSN_TABLES
#include "generated/riscv_decode.inc"
#endif

#define RISCV_RESET_VECTOR BX_CONST64(0x80000000)

// mstatus bits
#define MSTATUS_MIE  BX_CONST64(1 << 3)
#define MSTATUS_MPIE BX_CONST64(1 << 7)
#define MSTATUS_MPP  BX_CONST64(3 << 11)
#define MSTATUS_MPRV BX_CONST64(1 << 17)

// exception causes
#define CAUSE_INST_ACCESS   1
#define CAUSE_ILLEGAL_INSN  2
#define CAUSE_LOAD_ACCESS   5
#define CAUSE_STORE_ACCESS  7
#define CAUSE_ECALL_U       8
#define CAUSE_ECALL_S       9
#define CAUSE_ECALL_M       11
#define CAUSE_INST_PAGE     12
#define CAUSE_LOAD_PAGE     13
#define CAUSE_STORE_PAGE    15

// Debugger-visible CSR names.
struct rv_csr_name_t {
  const char *name;
  unsigned addr;
};

static const rv_csr_name_t rv_csr_names[] = {
  { "mstatus", 0x300 }, { "misa", 0x301 },    { "medeleg", 0x302 },
  { "mideleg", 0x303 }, { "mie", 0x304 },     { "mtvec", 0x305 },
  { "mcounteren", 0x306 }, { "menvcfg", 0x30A },
  { "mscratch", 0x340 }, { "mepc", 0x341 },   { "mcause", 0x342 },
  { "mtval", 0x343 },   { "mip", 0x344 },     { "mhartid", 0xF14 },
  { "mseccfg", 0x747 },
  { "sstatus", 0x100 }, { "sie", 0x104 },     { "stvec", 0x105 },
  { "scounteren", 0x106 }, { "senvcfg", 0x10A },
  { "sscratch", 0x140 }, { "sepc", 0x141 },   { "scause", 0x142 },
  { "stval", 0x143 },   { "sip", 0x144 },     { "stimecmp", 0x14D },
  { "satp", 0x180 },
  { "mcycle", 0xB00 },  { "minstret", 0xB02 },
  { "fcsr", 0x003 },    { "fflags", 0x001 },  { "frm", 0x002 },
};

static bool rv_name_eq(const char *a, const char *b)
{
  if (a == NULL || b == NULL) return false;
  if (a[0] == '$') a++;
  while (*a != 0 && *b != 0 &&
         toupper((unsigned char) *a) == toupper((unsigned char) *b)) {
    a++; b++;
  }
  return *a == 0 && *b == 0;
}

static bool rv_csr_lookup(const char *name, unsigned *addr)
{
  if (name == NULL || addr == NULL) return false;
  for (unsigned i = 0; i < sizeof(rv_csr_names) / sizeof(rv_csr_names[0]); i++) {
    if (rv_name_eq(name, rv_csr_names[i].name)) {
      *addr = rv_csr_names[i].addr;
      return true;
    }
  }
  const char *p = (name[0] == '$') ? name + 1 : name;
  if (!strncmp(p, "pmpcfg", 6)) {
    char *end = NULL;
    unsigned long n = strtoul(p + 6, &end, 0);
    if (end != NULL && *end == 0 && n < 16) { *addr = 0x3A0 + (unsigned)n; return true; }
  }
  if (!strncmp(p, "pmpaddr", 7)) {
    char *end = NULL;
    unsigned long n = strtoul(p + 7, &end, 0);
    if (end != NULL && *end == 0 && n < 64) { *addr = 0x3B0 + (unsigned)n; return true; }
  }
  return false;
}

static const char *rv_csr_name_by_addr(unsigned addr)
{
  for (unsigned i = 0; i < sizeof(rv_csr_names) / sizeof(rv_csr_names[0]); i++) {
    if (rv_csr_names[i].addr == addr) return rv_csr_names[i].name;
  }
  return NULL;
}

// Parse f0..f31 debugger FP register names.
static bool rv_fpreg_parse(const char *name, unsigned *idx)
{
  if (name == NULL || idx == NULL) return false;
  const char *p = (name[0] == '$') ? name + 1 : name;
  if (toupper((unsigned char) p[0]) != 'F') return false;
  if (p[1] < '0' || p[1] > '9') return false;
  char *end = NULL;
  unsigned long n = strtoul(p + 1, &end, 10);
  if (end == NULL || *end != 0 || n > 31) return false;
  *idx = (unsigned) n;
  return true;
}

static const char *rv_cause_name(Bit64u cause)
{
  static const char *intr[16] = {
    "?", "supervisor-software", "?", "machine-software",
    "?", "supervisor-timer", "?", "machine-timer",
    "?", "supervisor-external", "?", "machine-external",
    "?", "?", "?", "?"
  };
  static const char *exc[16] = {
    "insn-addr-misaligned", "insn-access", "illegal-insn", "breakpoint",
    "load-addr-misaligned", "load-access", "store-addr-misaligned",
    "store-access", "ecall-u", "ecall-s", "?", "ecall-m",
    "insn-page", "load-page", "?", "store-page"
  };
  unsigned code = (unsigned)(cause & 0x3F);
  if (cause & (BX_CONST64(1) << 63)) return (code < 16) ? intr[code] : "?";
  return (code < 16) ? exc[code] : "?";
}

// supervisor status bits
#define SSTATUS_SIE  BX_CONST64(1 << 1)
#define SSTATUS_SPIE BX_CONST64(1 << 5)
#define SSTATUS_SPP  BX_CONST64(1 << 8)
#define SSTATUS_SUM  BX_CONST64(1 << 18)
#define SSTATUS_MXR  BX_CONST64(1 << 19)

// interrupt bits
#define MIP_SSIP BX_CONST64(1 << 1)
#define MIP_STIP BX_CONST64(1 << 5)
#define MIP_SEIP BX_CONST64(1 << 9)
#define MIP_MTIP BX_CONST64(1 << 7)
#define MIE_MTIE BX_CONST64(1 << 7)
// bits visible through the sip/sie views
#define S_INTERRUPT_MASK (MIP_SSIP | MIP_STIP | MIP_SEIP)

static Bit64s sext64(Bit64u v, unsigned bits)
{
  Bit64u m = BX_CONST64(1) << (bits - 1);
  return (Bit64s)((v ^ m) - m);
}

// Bit-casts between integer and host floating-point formats.
static double f64_from_bits(Bit64u b) { double d; memcpy(&d, &b, 8); return d; }
static Bit64u f64_bits(double d) { Bit64u b; memcpy(&b, &d, 8); return b; }
static float f32_from_bits(Bit32u b) { float f; memcpy(&f, &b, 4); return f; }
static Bit32u f32_bits(float f) { Bit32u b; memcpy(&b, &f, 4); return b; }

static Bit32s sext_small(Bit32u v, unsigned bits)
{
  Bit32u m = 1u << (bits - 1);
  return (Bit32s)((v ^ m) - m);
}

// --- 32-bit instruction encoders (used by the RVC expander) -------------
static Bit32u enc_i(unsigned op, unsigned rd, unsigned f3, unsigned rs1, Bit32s imm)
{
  return (((Bit32u) imm & 0xFFF) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}

static Bit32u enc_s(unsigned op, unsigned f3, unsigned rs1, unsigned rs2, Bit32s imm)
{
  Bit32u u = (Bit32u) imm;
  return (((u >> 5) & 0x7F) << 25) | (rs2 << 20) | (rs1 << 15) |
         (f3 << 12) | ((u & 0x1F) << 7) | op;
}

static Bit32u enc_b(unsigned op, unsigned f3, unsigned rs1, unsigned rs2, Bit32s imm)
{
  Bit32u u = (Bit32u) imm;
  return (((u >> 12) & 1) << 31) | (((u >> 5) & 0x3F) << 25) | (rs2 << 20) |
         (rs1 << 15) | (f3 << 12) | (((u >> 1) & 0xF) << 8) | (((u >> 11) & 1) << 7) | op;
}

static Bit32u enc_u(unsigned op, unsigned rd, Bit32u imm20)
{
  return (imm20 << 12) | (rd << 7) | op;
}

static Bit32u enc_j(unsigned op, unsigned rd, Bit32s imm)
{
  Bit32u u = (Bit32u) imm;
  return (((u >> 20) & 1) << 31) | (((u >> 1) & 0x3FF) << 21) |
         (((u >> 11) & 1) << 20) | (((u >> 12) & 0xFF) << 12) | (rd << 7) | op;
}

static Bit32u enc_r(unsigned op, unsigned rd, unsigned f3, unsigned rs1, unsigned rs2, unsigned f7)
{
  return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}

// Expand a 16-bit RVC instruction to its 32-bit equivalent.
// Returns false for reserved/unsupported (including FP) encodings.
static bool expand_compressed(Bit16u c, Bit32u *out)
{
  unsigned op = c & 3;
  unsigned f3 = (c >> 13) & 7;
  unsigned rd = (c >> 7) & 0x1F;
  unsigned rs2 = (c >> 2) & 0x1F;
  unsigned rdp = 8 + ((c >> 2) & 7);
  unsigned rs1p = 8 + ((c >> 7) & 7);
  unsigned rs2p = 8 + ((c >> 2) & 7);

  Bit32s imm6 = sext_small((((c >> 12) & 1) << 5) | ((c >> 2) & 0x1F), 6);

  if (op == 0) {
    switch (f3) {
      case 0: { // C.ADDI4SPN
        Bit32u nz = (((c >> 11) & 3) << 4) | (((c >> 7) & 0xF) << 6) |
                    (((c >> 6) & 1) << 2) | (((c >> 5) & 1) << 3);
        if (nz == 0) return false;
        *out = enc_i(0x13, rdp, 0, 2, (Bit32s) nz);
        return true;
      }
      case 1: { // C.FLD
        Bit32u u = (((c >> 10) & 7) << 3) | (((c >> 5) & 3) << 6);
        *out = enc_i(0x07, rdp, 3, rs1p, (Bit32s) u);
        return true;
      }
      case 2: { // C.LW
        Bit32u u = (((c >> 10) & 7) << 3) | (((c >> 6) & 1) << 2) | (((c >> 5) & 1) << 6);
        *out = enc_i(0x03, rdp, 2, rs1p, (Bit32s) u);
        return true;
      }
      case 3: { // C.LD
        Bit32u u = (((c >> 10) & 7) << 3) | (((c >> 5) & 3) << 6);
        *out = enc_i(0x03, rdp, 3, rs1p, (Bit32s) u);
        return true;
      }
      case 5: { // C.FSD
        Bit32u u = (((c >> 10) & 7) << 3) | (((c >> 5) & 3) << 6);
        *out = enc_s(0x27, 3, rs1p, rs2p, (Bit32s) u);
        return true;
      }
      case 6: { // C.SW
        Bit32u u = (((c >> 10) & 7) << 3) | (((c >> 6) & 1) << 2) | (((c >> 5) & 1) << 6);
        *out = enc_s(0x23, 2, rs1p, rs2p, (Bit32s) u);
        return true;
      }
      case 7: { // C.SD
        Bit32u u = (((c >> 10) & 7) << 3) | (((c >> 5) & 3) << 6);
        *out = enc_s(0x23, 3, rs1p, rs2p, (Bit32s) u);
        return true;
      }
      default: return false;
    }
  }

  if (op == 1) {
    switch (f3) {
      case 0: // C.NOP / C.ADDI
        *out = enc_i(0x13, rd, 0, rd, imm6);
        return true;
      case 1: // C.ADDIW (RV64)
        *out = enc_i(0x1B, rd, 0, rd, imm6);
        return true;
      case 2: // C.LI
        *out = enc_i(0x13, rd, 0, 0, imm6);
        return true;
      case 3:
        if (rd == 2) { // C.ADDI16SP
          Bit32u u = (((c >> 12) & 1) << 9) | (((c >> 6) & 1) << 4) |
                     (((c >> 5) & 1) << 6) | (((c >> 3) & 3) << 7) | (((c >> 2) & 1) << 5);
          *out = enc_i(0x13, 2, 0, 2, sext_small(u, 10));
          return true;
        } else if (rd != 0) { // C.LUI
          Bit32u u = (((c >> 12) & 1) << 17) | (((c >> 2) & 0x1F) << 12);
          Bit32s v = sext_small(u, 18);
          *out = enc_u(0x37, rd, ((Bit32u)(v >> 12)) & 0xFFFFF);
          return true;
        }
        return false;
      case 4: {
        unsigned sub = (c >> 10) & 3;
        // These forms encode the destination in rd' (bits 9:7), not rd (bits 4:2).
        if (sub == 0) { // C.SRLI
          unsigned sh = (((c >> 12) & 1) << 5) | ((c >> 2) & 0x1F);
          *out = enc_i(0x13, rs1p, 5, rs1p, (Bit32s) sh);
          return true;
        } else if (sub == 1) { // C.SRAI
          unsigned sh = (((c >> 12) & 1) << 5) | ((c >> 2) & 0x1F);
          *out = enc_i(0x13, rs1p, 5, rs1p, (Bit32s)(0x400 | sh));
          return true;
        } else if (sub == 2) { // C.ANDI
          *out = enc_i(0x13, rs1p, 7, rs1p, imm6);
          return true;
        } else {
          unsigned sel = (c >> 5) & 3;
          if (((c >> 12) & 1) == 0) {
            switch (sel) {
              case 0: *out = enc_r(0x33, rs1p, 0, rs1p, rs2p, 0x20); return true; // SUB
              case 1: *out = enc_r(0x33, rs1p, 4, rs1p, rs2p, 0x00); return true; // XOR
              case 2: *out = enc_r(0x33, rs1p, 6, rs1p, rs2p, 0x00); return true; // OR
              case 3: *out = enc_r(0x33, rs1p, 7, rs1p, rs2p, 0x00); return true; // AND
            }
          } else {
            switch (sel) {
              case 0: *out = enc_r(0x3B, rs1p, 0, rs1p, rs2p, 0x20); return true; // SUBW
              case 1: *out = enc_r(0x3B, rs1p, 0, rs1p, rs2p, 0x00); return true; // ADDW
              default: return false;
            }
          }
        }
        return false;
      }
      case 5: { // C.J
        Bit32u u = (((c >> 12) & 1) << 11) | (((c >> 11) & 1) << 4) |
                   (((c >> 9) & 3) << 8) | (((c >> 8) & 1) << 10) |
                   (((c >> 7) & 1) << 6) | (((c >> 6) & 1) << 7) |
                   (((c >> 3) & 7) << 1) | (((c >> 2) & 1) << 5);
        *out = enc_j(0x6F, 0, sext_small(u, 12));
        return true;
      }
      case 6: case 7: { // C.BEQZ / C.BNEZ
        Bit32u u = (((c >> 12) & 1) << 8) | (((c >> 10) & 3) << 3) |
                   (((c >> 5) & 3) << 6) | (((c >> 3) & 3) << 1) | (((c >> 2) & 1) << 5);
        *out = enc_b(0x63, (f3 == 6) ? 0 : 1, rs1p, 0, sext_small(u, 9));
        return true;
      }
    }
    return false;
  }

  if (op == 2) {
    switch (f3) {
      case 0: { // C.SLLI
        unsigned sh = (((c >> 12) & 1) << 5) | ((c >> 2) & 0x1F);
        *out = enc_i(0x13, rd, 1, rd, (Bit32s) sh);
        return true;
      }
      case 1: { // C.FLDSP
        Bit32u u = (((c >> 12) & 1) << 5) | (((c >> 5) & 3) << 3) | (((c >> 2) & 7) << 6);
        if (rd == 0) return false;
        *out = enc_i(0x07, rd, 3, 2, (Bit32s) u);
        return true;
      }
      case 2: { // C.LWSP
        Bit32u u = (((c >> 12) & 1) << 5) | (((c >> 4) & 7) << 2) | (((c >> 2) & 3) << 6);
        if (rd == 0) return false;
        *out = enc_i(0x03, rd, 2, 2, (Bit32s) u);
        return true;
      }
      case 3: { // C.LDSP
        Bit32u u = (((c >> 12) & 1) << 5) | (((c >> 5) & 3) << 3) | (((c >> 2) & 7) << 6);
        if (rd == 0) return false;
        *out = enc_i(0x03, rd, 3, 2, (Bit32s) u);
        return true;
      }
      case 4:
        if (((c >> 12) & 1) == 0) {
          if (rs2 == 0) { // C.JR
            if (rd == 0) return false;
            *out = enc_i(0x67, 0, 0, rd, 0);
          } else { // C.MV
            *out = enc_r(0x33, rd, 0, 0, rs2, 0);
          }
          return true;
        } else {
          if (rd == 0 && rs2 == 0) { // C.EBREAK
            *out = 0x00100073;
          } else if (rs2 == 0) { // C.JALR
            *out = enc_i(0x67, 1, 0, rd, 0);
          } else { // C.ADD
            *out = enc_r(0x33, rd, 0, rd, rs2, 0);
          }
          return true;
        }
      case 5: { // C.FSDSP
        Bit32u u = (((c >> 10) & 7) << 3) | (((c >> 7) & 7) << 6);
        *out = enc_s(0x27, 3, 2, rs2, (Bit32s) u);
        return true;
      }
      case 6: { // C.SWSP
        Bit32u u = (((c >> 9) & 0xF) << 2) | (((c >> 7) & 3) << 6);
        *out = enc_s(0x23, 2, 2, rs2, (Bit32s) u);
        return true;
      }
      case 7: { // C.SDSP
        Bit32u u = (((c >> 10) & 7) << 3) | (((c >> 7) & 7) << 6);
        *out = enc_s(0x23, 3, 2, rs2, (Bit32s) u);
        return true;
      }
      default: return false;
    }
  }

  return false;
}

static Bit32u rv_enc_u(unsigned opcode, unsigned rd, Bit32u imm20)
{
  return (imm20 << 12) | (rd << 7) | opcode;
}

static Bit32u rv_enc_i(unsigned opcode, unsigned rd, unsigned f3, unsigned rs1, Bit32s imm)
{
  return (((Bit32u) imm & 0xFFF) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | opcode;
}

static Bit32u rv_enc_s(unsigned opcode, unsigned f3, unsigned rs1, unsigned rs2, Bit32s imm)
{
  Bit32u u = (Bit32u) imm;
  return (((u >> 5) & 0x7F) << 25) | (rs2 << 20) | (rs1 << 15) |
         (f3 << 12) | ((u & 0x1F) << 7) | opcode;
}

static Bit32u rv_enc_b(unsigned opcode, unsigned f3, unsigned rs1, unsigned rs2, Bit32s imm)
{
  Bit32u u = (Bit32u) imm;
  return (((u >> 12) & 1) << 31) | (((u >> 5) & 0x3F) << 25) | (rs2 << 20) |
         (rs1 << 15) | (f3 << 12) | (((u >> 1) & 0xF) << 8) | (((u >> 11) & 1) << 7) | opcode;
}

class bx_isa_riscv_c : public bx_isa_templ_c<bx_isa_riscv_c> {
  template <class> friend class bx_isa_templ_c;
public:
  bx_isa_riscv_c(bx_machine_c *machine): bx_isa_templ_c<bx_isa_riscv_c>(machine) {
    memset(x, 0, sizeof(x));
    memset(f, 0, sizeof(f));
    fcsr = 0;
    pc = RISCV_RESET_VECTOR;
    csr_mstatus = csr_mtvec = csr_mepc = csr_mcause = csr_mtval = 0;
    csr_mscratch = csr_mie = csr_mip = csr_mhartid = 0;
    csr_satp = csr_sstatus = csr_stvec = csr_sepc = csr_scause = csr_stval = 0;
    csr_sscratch = csr_sie = csr_sip = csr_medeleg = csr_mideleg = 0;
    csr_mcounteren = csr_scounteren = csr_mcountinhibit = 0;
    csr_menvcfg = csr_mseccfg = 0;
    csr_stimecmp = ~BX_CONST64(0);
    stimecmp_used = false;
    csr_senvcfg = 0;
    memset(pmpcfg, 0, sizeof(pmpcfg));
    memset(pmpaddr, 0, sizeof(pmpaddr));
    mcycle = minstret = 0;
    priv = 3;
    reservation_valid = false;
    reservation_addr = 0;
    reservation_value = 0;
    irq_poll_countdown = 0;
    wfi_waiting = false;
    dbg_mem_valid = false;
    dbg_mem_is_store = false;
    dbg_mem_addr = 0;
    dbg_mem_data = 0;
    dbg_mem_size = 0;
    dbg_stop_on_trap = dbg_stop_on_syscall = dbg_stop_on_irq = false;
    dbg_event_pending = false;
    dbg_event_reason = "event";
    dbg_last_cause = dbg_last_tval = dbg_last_epc = 0;
    dbg_syscall_valid = false;
    dbg_syscall_pc = 0;
    dbg_syscall_nr = 0;
    memset(dbg_syscall_args, 0, sizeof(dbg_syscall_args));
    dbg_csr_valid = dbg_csr_is_write = false;
    dbg_csr_addr = 0;
    dbg_csr_val = dbg_csr_pc = 0;
    dbg_csr_watch_valid = false;
    dbg_csr_watch_addr = 0;
    dbg_csr_watch_mode = 1;
    dbg_trap_filter = 0;
    memset(dbg_trap_hist, 0, sizeof(dbg_trap_hist));
    dbg_trap_hist_count = 0;
  }
  virtual ~bx_isa_riscv_c() {}

  static const char *isa_name() { return "riscv64"; }

  const char *mmu_name() const override { return "Sv39/48/57"; }
  bool mmu_translate(Bit64u vaddr, bx_mmu_access_t access,
                     Bit64u *paddr) override {
    int a = (access == BX_MMU_ACCESS_FETCH) ? 2 :
            (access == BX_MMU_ACCESS_STORE) ? 1 : 0;
    return translate_addr(vaddr, a, paddr, false);
  }
  void mmu_flush() override { tlb_flush(); }
  bx_cache_c *mmu_tlb_cache() override { return &tlb; }

  bx_address get_ip_impl() const { return (bx_address) pc; }
  unsigned num_regs() const { return 34; }
  const char *reg_name(unsigned n) const;
  bool get_reg(unsigned n, Bit64u *val) const;
  bool set_reg(unsigned n, Bit64u val);
  bool translate_impl(bx_address vaddr, bx_phy_address *paddr) const {
    Bit64u pa;
    bx_isa_riscv_c *self = const_cast<bx_isa_riscv_c *>(this);
    if (!self->translate_addr((Bit64u) vaddr, 0, &pa, false) &&
        !self->translate_addr((Bit64u) vaddr, 2, &pa, false))
      return false;
    *paddr = (bx_phy_address) pa;
    return true;
  }
  void dump_state() const;
  bool snapshot_supported() const override { return true; }
  void snapshot_state(bx_state_visitor_c &v) override;

#if BX_DEBUGGER
  bool dbg_walk_page(bx_address vaddr);
  bool dbg_walk_tlb(bx_address vaddr);
  void dbg_dump_tlb_all();
  void dbg_dump_sysregs();
  bool dbg_dump_fpu();
  bool dbg_dump_linux();
  bool dbg_get_named_reg(const char *name, Bit64u *val);
  bool dbg_set_named_reg(const char *name, Bit64u val);
  bool dbg_last_mem_access(bool *is_write, bx_address *addr,
                           unsigned *size, Bit64u *data);
  bool dbg_last_sysreg_access(char *name, unsigned name_size,
                              bool *is_write, Bit64u *val, bx_address *pc);
  bool dbg_take_event_stop(const char **reason);
  void dbg_dump_trap_table();
  unsigned dbg_disasm(bx_address pc, const Bit8u *buf, unsigned buflen,
                      char *text, unsigned text_size);
  unsigned decode_opcode_id(bx_address pc, const Bit8u *buf, unsigned len,
                            Bit64u encoding);
#endif

private:
  Bit64u x[32];
  Bit64u f[32];      // FP registers (single values are NaN-boxed)
  Bit32u fcsr;
  Bit64u pc;
  Bit64u csr_mstatus, csr_mtvec, csr_mepc, csr_mcause, csr_mtval;
  Bit64u csr_mscratch, csr_mie, csr_mip, csr_mhartid;
  Bit64u csr_satp, csr_sstatus, csr_stvec, csr_sepc, csr_scause, csr_stval;
  Bit64u csr_sscratch, csr_sie, csr_sip, csr_medeleg, csr_mideleg;
  Bit64u csr_mcounteren, csr_scounteren, csr_mcountinhibit;
  Bit64u csr_menvcfg, csr_mseccfg;
  Bit64u csr_stimecmp;
  bool stimecmp_used;
  Bit64u csr_senvcfg;
  Bit64u pmpcfg[16];
  Bit64u pmpaddr[64];
  Bit64u mcycle, minstret;
  unsigned priv; // 0=U, 1=S, 3=M
  bool reservation_valid;
  Bit64u reservation_addr;
  Bit64u reservation_value;
  Bit32u irq_poll_countdown;
  bool wfi_waiting;

  // Debugger: trace-mem / event-stop / last trap.
  bool dbg_mem_valid, dbg_mem_is_store;
  Bit64u dbg_mem_addr, dbg_mem_data;
  unsigned dbg_mem_size;
  bool dbg_stop_on_trap, dbg_stop_on_syscall, dbg_stop_on_irq;
  bool dbg_event_pending;
  const char *dbg_event_reason;
  Bit64u dbg_last_cause, dbg_last_tval, dbg_last_epc;
  bool dbg_syscall_valid;
  Bit64u dbg_syscall_pc;
  unsigned dbg_syscall_nr;
  Bit64u dbg_syscall_args[6];

  // Debugger: last guest CSR access (for 'sreg').
  bool dbg_csr_valid, dbg_csr_is_write;
  unsigned dbg_csr_addr;
  Bit64u dbg_csr_val, dbg_csr_pc;
  // Stop when the guest writes this CSR (0 = disabled).
  bool dbg_csr_watch_valid;
  unsigned dbg_csr_watch_addr;
  unsigned dbg_csr_watch_mode;   // 1=write, 2=read, 3=both
  // Only stop on traps with this cause code (0 = any trap).
  unsigned dbg_trap_filter;

  // Debugger: ring of recent traps for 'info ivt'.
  struct rv_trap_hist_t {
    Bit64u cause, tval, epc;
  };
  rv_trap_hist_t dbg_trap_hist[8];
  unsigned dbg_trap_hist_count;

  // Direct-mapped translation cache (flushed on satp writes / sfence.vma).
  struct tlb_entry {
    Bit64u tag;      // virtual page number (va >> 12)
    Bit64u pa_page;  // physical page base
    Bit8u perm;      // bit0=R, bit1=W, bit2=X, bit3=U
    bool valid;
  };
  bx_tlb_cache_c<tlb_entry, 256> tlb;
  void tlb_flush();
  bool tlb_perm_ok(Bit8u perm, int access, unsigned priv);



  void set_reg_raw(unsigned n, Bit64u v) { if (n != 0) x[n] = v; }
  double fget_d(unsigned n) const { return f64_from_bits(f[n]); }
  float fget_s(unsigned n) const { return f32_from_bits((Bit32u) f[n]); }
  void fset_d(unsigned n, double d) { f[n] = f64_bits(d); }
  void fset_s(unsigned n, float v) {
    f[n] = BX_CONST64(0xFFFFFFFF00000000) | (Bit64u) f32_bits(v);
  }

  bool mem_read(Bit64u addr, unsigned len, void *buf) {
    return (machine_ != NULL) && machine_->read_phys((bx_phy_address) addr, len, buf);
  }
  bool mem_write(Bit64u addr, unsigned len, const void *buf) {
    return (machine_ != NULL) && machine_->write_phys((bx_phy_address) addr, len, buf);
  }

  Bit64u load_u(Bit64u addr, unsigned len, bool *ok);
  void store_u(Bit64u addr, unsigned len, Bit64u val, bool *ok);
  bool load_virt(Bit64u va, unsigned len, Bit64u *out, bool *page_fault,
                 bool exec = false);
  bool store_virt(Bit64u va, unsigned len, Bit64u val, bool *page_fault);
  bool translate_addr(Bit64u va, int access, Bit64u *pa,
                      bool side_effects = true);

  Bit64u csr_read(unsigned addr, bool *ok);
  void csr_write(unsigned addr, Bit64u val, bool *ok);

  void raise_trap(Bit64u cause, Bit64u tval);
  void update_timer_interrupt();
  void update_ext_interrupt();
  void check_pending_interrupts();
  bool takeable_interrupt() const;
  void reset_backend(unsigned type);
  void step_backend();
  bool must_stop() const {
    return halted || stop_requested || bx_pc_system.kill_bochs_request;
  }
};

#if BX_DEBUGGER
unsigned bx_isa_riscv_c::decode_opcode_id(bx_address pc, const Bit8u *buf,
                                          unsigned len, Bit64u encoding)
{
  (void) pc; (void) buf;
#if BX_SUPPORT_GEN_INSN_TABLES
  if (len >= 4) return riscv_decode_generated_len(encoding, 4);
#else
  (void) len; (void) encoding;
#endif
  return 0;
}
#endif

void bx_isa_riscv_c::reset_backend(unsigned type)
{
  UNUSED(type);
  for (unsigned i = 0; i < 32; i++) { x[i] = 0; f[i] = 0; }
  fcsr = 0;
  pc = RISCV_RESET_VECTOR;
  if (machine_ != NULL) {
    bx_address rv = machine_->get_reset_vector();
    if (rv != bx_machine_c::BX_RESET_VECTOR_UNSET) pc = (Bit64u) rv;
    x[10] = 0;                                // a0 = hartid
    x[11] = (Bit64u) machine_->get_dtb_address(); // a1 = DTB
    BX_INFO(("RISC-V reset: pc=0x" FMT_LL "x a0=0x" FMT_LL "x a1=0x" FMT_LL "x",
             pc, x[10], x[11]));
  }
  csr_mstatus = 0;
  csr_mtvec = 0;
  csr_mepc = 0;
  csr_mcause = 0;
  csr_mtval = 0;
  csr_mscratch = 0;
  csr_mie = 0;
  csr_mip = 0;
  csr_mhartid = 0;
  csr_satp = 0;
  csr_sstatus = 0;
  csr_stvec = 0;
  csr_sepc = 0;
  csr_scause = 0;
  csr_stval = 0;
  csr_sscratch = 0;
  csr_sie = 0;
  csr_sip = 0;
  csr_medeleg = 0;
  csr_mideleg = 0;
  csr_mcounteren = 0;
  csr_scounteren = 0;
  csr_mcountinhibit = 0;
  csr_menvcfg = 0;
  csr_mseccfg = 0;
  csr_stimecmp = ~BX_CONST64(0);
  stimecmp_used = false;
  csr_senvcfg = 0;
  dbg_mem_valid = false;
  dbg_mem_is_store = false;
  dbg_mem_addr = dbg_mem_data = 0;
  dbg_mem_size = 0;
  dbg_stop_on_trap = dbg_stop_on_syscall = dbg_stop_on_irq = false;
  dbg_event_pending = false;
  dbg_event_reason = "event";
  dbg_last_cause = dbg_last_tval = dbg_last_epc = 0;
  dbg_syscall_valid = false;
  dbg_syscall_pc = 0;
  dbg_syscall_nr = 0;
  for (unsigned i = 0; i < 6; i++) dbg_syscall_args[i] = 0;
  dbg_csr_valid = false;
  dbg_csr_is_write = false;
  dbg_csr_addr = 0;
  dbg_csr_val = dbg_csr_pc = 0;
  dbg_csr_watch_valid = false;
  dbg_csr_watch_addr = 0;
  dbg_csr_watch_mode = 1;
  dbg_trap_filter = 0;
  dbg_trap_hist_count = 0;
  memset(dbg_trap_hist, 0, sizeof(dbg_trap_hist));
  for (unsigned i = 0; i < 16; i++) pmpcfg[i] = 0;
  for (unsigned i = 0; i < 64; i++) pmpaddr[i] = 0;
  priv = 3; // reset starts in machine mode
#if BX_SUPPORT_GEN_INSN_TABLES
  if (!riscv_selftest_check()) {
    BX_INFO(("RISC-V: generated instruction table self-test FAILED"));
  } else {
    BX_INFO(("RISC-V: generated instruction table self-test passed"));
  }
#endif
  tlb_flush();
  reservation_valid = false;
  reservation_addr = 0;
  reservation_value = 0;
  irq_poll_countdown = 0;
  wfi_waiting = false;
  mcycle = 0;
  minstret = 0;
}

const char *bx_isa_riscv_c::reg_name(unsigned n) const
{
  static const char *gpr[32] = {
    "x0/zero", "x1/ra", "x2/sp", "x3/gp", "x4/tp", "x5/t0", "x6/t1", "x7/t2",
    "x8/s0", "x9/s1", "x10/a0", "x11/a1", "x12/a2", "x13/a3", "x14/a4", "x15/a5",
    "x16/a6", "x17/a7", "x18/s2", "x19/s3", "x20/s4", "x21/s5", "x22/s6", "x23/s7",
    "x24/s8", "x25/s9", "x26/s10", "x27/s11", "x28/t3", "x29/t4", "x30/t5", "x31/t6"
  };
  if (n < 32) return gpr[n];
  if (n == 32) return "pc";
  if (n == 33) return "flags";
  return NULL;
}

bool bx_isa_riscv_c::get_reg(unsigned n, Bit64u *val) const
{
  if (val == NULL) return false;
  if (n < 32) { *val = x[n]; return true; }
  if (n == 32) { *val = pc; return true; }
  if (n == 33) { *val = csr_mstatus; return true; }
  return false;
}

bool bx_isa_riscv_c::set_reg(unsigned n, Bit64u val)
{
  if (n < 32) { set_reg_raw(n, val); return true; }
  if (n == 32) { pc = val; return true; }
  if (n == 33) { csr_mstatus = val; return true; }
  return false;
}

void bx_isa_riscv_c::dump_state() const
{
  BX_INFO(("RISC-V64 pc=0x" FMT_LL "x", pc));
  for (unsigned i = 1; i < 32; i++) {
    BX_INFO(("  %-8s = 0x" FMT_LL "x", reg_name(i), x[i]));
  }
  BX_INFO(("  mstatus=0x" FMT_LL "x mtvec=0x" FMT_LL "x mepc=0x" FMT_LL "x mcause=0x" FMT_LL "x",
           csr_mstatus, csr_mtvec, csr_mepc, csr_mcause));
}

Bit64u bx_isa_riscv_c::load_u(Bit64u addr, unsigned len, bool *ok)
{
  Bit8u buf[8];
  *ok = mem_read(addr, len, buf);
  if (!*ok) return 0;
  Bit64u v = 0;
  for (unsigned i = 0; i < len; i++) v |= (Bit64u) buf[i] << (8 * i);
  return v;
}

void bx_isa_riscv_c::store_u(Bit64u addr, unsigned len, Bit64u val, bool *ok)
{
  Bit8u buf[8];
  for (unsigned i = 0; i < len; i++) buf[i] = (Bit8u)(val >> (8 * i));
  *ok = mem_write(addr, len, buf);
}

// Byte-wise virtual access.  Each 4K page is translated independently so
// accessors that cross a page boundary do not assume physical contiguity.
// *page_fault is set when translation failed, otherwise the failure (if any)
// is a physical access fault.
bool bx_isa_riscv_c::load_virt(Bit64u va, unsigned len, Bit64u *out,
                               bool *page_fault, bool exec)
{
  Bit64u v = 0;
  unsigned done = 0;
  *page_fault = false;
  dbg_va_watch_check((bx_address) va, len, false);
  const int access = exec ? 2 : 0;
  while (done < len) {
    Bit64u cur = va + done;
    Bit64u pa;
    if (!translate_addr(cur, access, &pa)) { *page_fault = true; return false; }
    unsigned chunk = 4096u - (unsigned)(cur & 0xFFF);
    if (chunk > len - done) chunk = len - done;
    bool ok = true;
    Bit64u part = load_u(pa, chunk, &ok);
    if (!ok) return false;
    v |= part << (8 * done);
    done += chunk;
  }
  *out = v;
  if (!exec) {
    dbg_mem_valid = true;
    dbg_mem_is_store = false;
    dbg_mem_addr = va;
    dbg_mem_size = len;
    dbg_mem_data = v;
  }
  return true;
}

bool bx_isa_riscv_c::store_virt(Bit64u va, unsigned len, Bit64u val, bool *page_fault)
{
  unsigned done = 0;
  *page_fault = false;
  dbg_va_watch_check((bx_address) va, len, true);
  while (done < len) {
    Bit64u cur = va + done;
    Bit64u pa;
    if (!translate_addr(cur, 1, &pa)) { *page_fault = true; return false; }
    unsigned chunk = 4096u - (unsigned)(cur & 0xFFF);
    if (chunk > len - done) chunk = len - done;
    bool ok = true;
    store_u(pa, chunk, val >> (8 * done), &ok);
    if (!ok) return false;
    done += chunk;
  }
  dbg_mem_valid = true;
  dbg_mem_is_store = true;
  dbg_mem_addr = va;
  dbg_mem_size = len;
  dbg_mem_data = val;
  return true;
}

void bx_isa_riscv_c::tlb_flush()
{
  tlb.cache_flush();
}

bool bx_isa_riscv_c::tlb_perm_ok(Bit8u perm, int access, unsigned priv)
{
  bool u = (perm & 8) != 0;
  if (priv == 1 && u && !(csr_sstatus & SSTATUS_SUM)) return false;
  if (priv == 0 && !u) return false;
  if (access == 0) {
    bool r = (perm & 1) != 0;
    bool x = (perm & 4) != 0;
    if (!r && !(x && (csr_sstatus & SSTATUS_MXR))) return false;
  }
  if (access == 1 && !(perm & 2)) return false;
  if (access == 2 && !(perm & 4)) return false;
  return true;
}

// Sv39 / Sv48 / Sv57 page-table walk. access: 0=read, 1=write, 2=execute.
bool bx_isa_riscv_c::translate_addr(Bit64u va, int access, Bit64u *pa,
                                    bool side_effects)
{
  unsigned mode = (unsigned)(csr_satp >> 60);
  if (mode == 0) { *pa = va; return true; } // bare mode

  int top;
  if (mode == 8) top = 2;        // Sv39
  else if (mode == 9) top = 3;   // Sv48
  else if (mode == 10) top = 4;  // Sv57
  else { *pa = va; return true; }

  // MPRV makes data accesses use MPP as the effective privilege while
  // execution continues in M-mode.  Fetch is never affected.
  unsigned eff_priv = priv;
  if (priv == 3 && access != 2 && (csr_mstatus & MSTATUS_MPRV)) {
    eff_priv = (unsigned)((csr_mstatus >> 11) & 3);
  }

  // M-mode bypasses translation unless MPRV routes a data access through
  // the MPP privilege level.
  if (priv == 3 && eff_priv == 3) {
    *pa = va;
    return true;
  }

  // Canonical address check: bits above the virtual address width must
  // replicate the sign bit.
  unsigned vabits = 9 * (top + 1) + 12; // Sv39:39, Sv48:48, Sv57:57
  Bit64u hi = va >> vabits;
  Bit64u upper_mask = (BX_CONST64(1) << (64 - vabits)) - 1;
  if (((va >> (vabits - 1)) & 1) != 0) {
    if (hi != upper_mask) return false;
  } else {
    if (hi != 0) return false;
  }

  Bit64u tag = va >> 12;
  unsigned ti = (unsigned)(tag & 0xFF);
  if (tlb[ti].valid && tlb[ti].tag == tag) {
    if (side_effects) tlb.note_hit();
    if (!tlb_perm_ok(tlb[ti].perm, access, eff_priv)) return false;
    *pa = tlb[ti].pa_page | (va & 0xFFF);
    return true;
  }
  if (side_effects) tlb.note_miss();

  Bit64u table = (csr_satp & BX_CONST64(0xFFFFFFFFFFF)) << 12;
  for (int level = top; level >= 0; level--) {
    Bit64u vpn = (va >> (12 + 9 * level)) & 0x1FF;
    Bit64u pte = 0;
    if (!mem_read(table + vpn * 8, 8, &pte)) return false;
    if (!(pte & 0x1)) return false;                 // V
    if (!(pte & 0x2) && (pte & 0x4)) return false;  // R=0,W=1 illegal
    if (pte & (0x2 | 0x8)) {                        // leaf (R or X)
      Bit64u perm = 0;
      if (pte & 0x2) perm |= 1;
      if (pte & 0x4) perm |= 2;
      if (pte & 0x8) perm |= 4;
      if (pte & 0x10) perm |= 8;
      if (!tlb_perm_ok((Bit8u) perm, access, eff_priv)) return false;
      Bit64u ppn = (pte >> 10) & BX_CONST64(0xFFFFFFFFFFF);
      Bit64u off = va & ((BX_CONST64(1) << (12 + 9 * level)) - 1);
      Bit64u page = (ppn << 12) + off;
      if (side_effects) {
        tlb[ti].valid = true;
        tlb[ti].tag = tag;
        tlb[ti].pa_page = page & ~BX_CONST64(0xFFF);
        tlb[ti].perm = (Bit8u) perm;
      }
      *pa = page;
      return true;
    }
    table = ((pte >> 10) & BX_CONST64(0xFFFFFFFFFFF)) << 12;
  }
  return false;
}

#if BX_DEBUGGER
bool bx_isa_riscv_c::dbg_walk_page(bx_address vaddr)
{
  Bit64u va = (Bit64u) vaddr;
  unsigned mode = (unsigned)(csr_satp >> 60);
  const char *mode_name = "bare";
  int top = -1;
  if (mode == 8) { mode_name = "Sv39"; top = 2; }
  else if (mode == 9) { mode_name = "Sv48"; top = 3; }
  else if (mode == 10) { mode_name = "Sv57"; top = 4; }

  dbg_printf("RISC-V page walk: va=0x%08x_%08x priv=%u satp=0x%08x_%08x (%s)\n",
             GET32H(va), GET32L(va), priv,
             GET32H(csr_satp), GET32L(csr_satp), mode_name);

  if (top < 0) {
    dbg_printf("  paging off: identity pa=0x%08x_%08x\n",
               GET32H(va), GET32L(va));
    return true;
  }
  if (priv == 3) {
    dbg_printf("  M-mode data access bypasses translation: pa=0x%08x_%08x\n",
               GET32H(va), GET32L(va));
    return true;
  }

  unsigned vabits = 9 * (top + 1) + 12;
  Bit64u hi = va >> vabits;
  Bit64u upper_mask = (BX_CONST64(1) << (64 - vabits)) - 1;
  bool canonical = ((va >> (vabits - 1)) & 1) ? (hi == upper_mask) : (hi == 0);
  if (!canonical) {
    dbg_printf("  non-canonical address for %s (va bits %u)\n",
               mode_name, vabits);
    return false;
  }

  Bit64u table = (csr_satp & BX_CONST64(0xFFFFFFFFFFF)) << 12;
  for (int level = top; level >= 0; level--) {
    Bit64u vpn = (va >> (12 + 9 * level)) & 0x1FF;
    Bit64u entry_addr = table + vpn * 8;
    Bit64u pte = 0;
    if (!mem_read(entry_addr, 8, &pte)) {
      dbg_printf("  L%d pte@0x%08x_%08x read error\n",
                 level, GET32H(entry_addr), GET32L(entry_addr));
      return false;
    }
    dbg_printf("  L%d table=0x%08x_%08x idx=%u pte@0x%08x_%08x = 0x%08x_%08x\n",
               level, GET32H(table), GET32L(table), (unsigned) vpn,
               GET32H(entry_addr), GET32L(entry_addr),
               GET32H(pte), GET32L(pte));
    if (!(pte & 0x1)) {
      dbg_printf("  not present (V=0)\n");
      return false;
    }
    if (!(pte & 0x2) && (pte & 0x4)) {
      dbg_printf("  illegal leaf (W=1 R=0)\n");
      return false;
    }
    if (pte & (0x2 | 0x8)) {
      Bit64u ppn = (pte >> 10) & BX_CONST64(0xFFFFFFFFFFF);
      unsigned shift = 12 + 9 * level;
      Bit64u pa = (ppn << 12) |
                  (va & ((BX_CONST64(1) << shift) - 1));
      dbg_printf("  leaf L%d: pa=0x%08x_%08x page_shift=%u perm=%c%c%c%c G=%u\n",
                 level, GET32H(pa), GET32L(pa), shift,
                 (pte & 0x2) ? 'R' : '-', (pte & 0x4) ? 'W' : '-',
                 (pte & 0x8) ? 'X' : '-', (pte & 0x10) ? 'U' : '-',
                 (unsigned)((pte >> 5) & 1));
      return true;
    }
    table = ((pte >> 10) & BX_CONST64(0xFFFFFFFFFFF)) << 12;
  }
  dbg_printf("  walk ended without a leaf\n");
  return false;
}

bool bx_isa_riscv_c::dbg_walk_tlb(bx_address vaddr)
{
  Bit64u va = (Bit64u) vaddr;
  Bit64u tag = va >> 12;
  unsigned ti = (unsigned)(tag & 0xFF);

  dbg_printf("RISC-V TLB lookup: va=0x%08x_%08x satp=0x%08x_%08x\n",
             GET32H(va), GET32L(va),
             GET32H(csr_satp), GET32L(csr_satp));
  if (tlb[ti].valid && tlb[ti].tag == tag) {
    Bit8u perm = tlb[ti].perm;
    dbg_printf("  hit[%u]: pa_page=0x%08x_%08x perm=%c%c%c%c\n",
               ti, GET32H(tlb[ti].pa_page), GET32L(tlb[ti].pa_page),
               (perm & 1) ? 'R' : '-', (perm & 2) ? 'W' : '-',
               (perm & 4) ? 'X' : '-', (perm & 8) ? 'U' : '-');
  } else {
    dbg_printf("  miss\n");
  }
  return dbg_walk_page(vaddr);
}

bool bx_isa_riscv_c::dbg_get_named_reg(const char *name, Bit64u *val)
{
  if (val == NULL) return false;
  if (rv_name_eq(name, "trapstop")) { *val = dbg_stop_on_trap; return true; }
  if (rv_name_eq(name, "syscallstop")) { *val = dbg_stop_on_syscall; return true; }
  if (rv_name_eq(name, "irqstop")) { *val = dbg_stop_on_irq; return true; }
  if (rv_name_eq(name, "eventstop")) {
    *val = dbg_stop_on_trap || dbg_stop_on_syscall || dbg_stop_on_irq;
    return true;
  }
  if (rv_name_eq(name, "sysregwatch") || rv_name_eq(name, "csrwatch") ||
      rv_name_eq(name, "srwatch")) {
    *val = dbg_csr_watch_valid ? dbg_csr_watch_addr : 0;
    return true;
  }
  if (rv_name_eq(name, "trapfilter")) { *val = dbg_trap_filter; return true; }
  if (rv_name_eq(name, "sysregwatchmode")) {
    *val = dbg_csr_watch_mode;
    return true;
  }
  unsigned fidx = 0;
  if (rv_fpreg_parse(name, &fidx)) { *val = f[fidx]; return true; }
  unsigned addr = 0;
  if (!rv_csr_lookup(name, &addr)) return false;
  bool ok = false;
  *val = csr_read(addr, &ok);
  return ok;
}

bool bx_isa_riscv_c::dbg_set_named_reg(const char *name, Bit64u val)
{
  if (rv_name_eq(name, "trapstop")) { dbg_stop_on_trap = (val != 0); return true; }
  if (rv_name_eq(name, "syscallstop")) { dbg_stop_on_syscall = (val != 0); return true; }
  if (rv_name_eq(name, "irqstop")) { dbg_stop_on_irq = (val != 0); return true; }
  if (rv_name_eq(name, "eventstop")) {
    dbg_stop_on_trap = dbg_stop_on_syscall = dbg_stop_on_irq = (val != 0);
    return true;
  }
  if (rv_name_eq(name, "sysregwatch") || rv_name_eq(name, "csrwatch") ||
      rv_name_eq(name, "srwatch")) {
    dbg_csr_watch_addr = (unsigned) val;
    dbg_csr_watch_valid = (val != 0);
    return true;
  }
  if (rv_name_eq(name, "trapfilter")) {
    dbg_trap_filter = (unsigned)(val & 0x3F);
    return true;
  }
  if (rv_name_eq(name, "sysregwatchmode")) {
    unsigned m = (unsigned)(val & 7);
    dbg_csr_watch_mode = (m == 0) ? 1 : m;
    return true;
  }
  unsigned fidx = 0;
  if (rv_fpreg_parse(name, &fidx)) { f[fidx] = val; return true; }
  unsigned addr = 0;
  if (!rv_csr_lookup(name, &addr)) return false;
  bool ok = false;
  csr_write(addr, val, &ok);
  return true;
}

bool bx_isa_riscv_c::dbg_last_mem_access(bool *is_write, bx_address *addr,
                                         unsigned *size, Bit64u *data)
{
  if (!dbg_mem_valid) return false;
  if (is_write != NULL) *is_write = dbg_mem_is_store;
  if (addr != NULL) *addr = (bx_address) dbg_mem_addr;
  if (size != NULL) *size = dbg_mem_size;
  if (data != NULL) *data = dbg_mem_data;
  return true;
}

bool bx_isa_riscv_c::dbg_last_sysreg_access(char *name, unsigned name_size,
                                            bool *is_write, Bit64u *val,
                                            bx_address *pc_out)
{
  if (!dbg_csr_valid) return false;
  const char *cn = rv_csr_name_by_addr(dbg_csr_addr);
  if (cn != NULL) snprintf(name, name_size, "%s", cn);
  else snprintf(name, name_size, "csr0x%03x", dbg_csr_addr);
  if (is_write != NULL) *is_write = dbg_csr_is_write;
  if (val != NULL) *val = dbg_csr_val;
  if (pc_out != NULL) *pc_out = (bx_address) dbg_csr_pc;
  return true;
}

bool bx_isa_riscv_c::dbg_take_event_stop(const char **reason)
{
  if (!dbg_event_pending) return false;
  dbg_event_pending = false;
  if (reason != NULL) *reason = dbg_event_reason;
  return true;
}

bool bx_isa_riscv_c::dbg_dump_linux()
{
  dbg_printf("RISC-V Linux ABI (RV64): priv=%u pc=0x%08x_%08x "
             "sp=0x%08x_%08x ra=0x%08x_%08x\n",
             priv, GET32H(pc), GET32L(pc),
             GET32H(x[2]), GET32L(x[2]),
             GET32H(x[1]), GET32L(x[1]));
  dbg_printf("  pt_regs: a0=0x%08x_%08x a1=0x%08x_%08x "
             "a2=0x%08x_%08x a3=0x%08x_%08x\n",
             GET32H(x[10]), GET32L(x[10]), GET32H(x[11]), GET32L(x[11]),
             GET32H(x[12]), GET32L(x[12]), GET32H(x[13]), GET32L(x[13]));
  dbg_printf("    a4=0x%08x_%08x a5=0x%08x_%08x a6=0x%08x_%08x "
             "a7=0x%08x_%08x\n",
             GET32H(x[14]), GET32L(x[14]), GET32H(x[15]), GET32L(x[15]),
             GET32H(x[16]), GET32L(x[16]), GET32H(x[17]), GET32L(x[17]));
  dbg_printf("    gp=0x%08x_%08x tp=0x%08x_%08x s0/fp=0x%08x_%08x\n",
             GET32H(x[3]), GET32L(x[3]), GET32H(x[4]), GET32L(x[4]),
             GET32H(x[8]), GET32L(x[8]));
  dbg_printf("  sstatus=0x%08x_%08x mstatus=0x%08x_%08x\n",
             GET32H(csr_sstatus), GET32L(csr_sstatus),
             GET32H(csr_mstatus), GET32L(csr_mstatus));
  dbg_printf("  last trap: cause=0x%08x_%08x tval=0x%08x_%08x "
             "epc=0x%08x_%08x\n",
             GET32H(dbg_last_cause), GET32L(dbg_last_cause),
             GET32H(dbg_last_tval), GET32L(dbg_last_tval),
             GET32H(dbg_last_epc), GET32L(dbg_last_epc));
  if (dbg_syscall_valid) {
    dbg_printf("  last ECALL: nr=%u pc=0x%08x_%08x "
               "args=0x%08x_%08x,0x%08x_%08x,0x%08x_%08x\n",
               dbg_syscall_nr, GET32H(dbg_syscall_pc), GET32L(dbg_syscall_pc),
               GET32H(dbg_syscall_args[0]), GET32L(dbg_syscall_args[0]),
               GET32H(dbg_syscall_args[1]), GET32L(dbg_syscall_args[1]),
               GET32H(dbg_syscall_args[2]), GET32L(dbg_syscall_args[2]));
  } else {
    dbg_printf("  no ECALL recorded yet\n");
  }
  return true;
}

void bx_isa_riscv_c::dbg_dump_sysregs()
{
  static const struct { unsigned addr; const char *name; } regs[] = {
    { 0x300, "mstatus" }, { 0x301, "misa" },   { 0x302, "medeleg" },
    { 0x303, "mideleg" }, { 0x304, "mie" },    { 0x305, "mtvec" },
    { 0x340, "mscratch" }, { 0x341, "mepc" },  { 0x342, "mcause" },
    { 0x343, "mtval" },   { 0x344, "mip" },
    { 0x100, "sstatus" }, { 0x104, "sie" },    { 0x105, "stvec" },
    { 0x140, "sscratch" }, { 0x141, "sepc" },  { 0x142, "scause" },
    { 0x143, "stval" },   { 0x144, "sip" },    { 0x180, "satp" },
    { 0x14D, "stimecmp" },
    { 0xB00, "mcycle" },  { 0xB02, "minstret" },
    { 0xC00, "cycle" },   { 0xC01, "time" },   { 0xC02, "instret" },
  };

  dbg_printf("RISC-V system registers (priv=%u, pc=0x%08x_%08x):\n",
             priv, GET32H(pc), GET32L(pc));
  for (unsigned i = 0; i < sizeof(regs) / sizeof(regs[0]); i++) {
    bool ok = false;
    Bit64u v = csr_read(regs[i].addr, &ok);
    if (ok) {
      dbg_printf("  %-9s = 0x%08x_%08x\n",
                 regs[i].name, GET32H(v), GET32L(v));
    }
  }
  dbg_printf("  mstatus: MIE=%u MPIE=%u MPP=%u MPRV=%u "
             "SIE=%u SPIE=%u SPP=%u SUM=%u MXR=%u\n",
             (unsigned)((csr_mstatus >> 3) & 1),
             (unsigned)((csr_mstatus >> 7) & 1),
             (unsigned)((csr_mstatus >> 11) & 3),
             (unsigned)((csr_mstatus >> 17) & 1),
             (unsigned)((csr_sstatus >> 1) & 1),
             (unsigned)((csr_sstatus >> 5) & 1),
             (unsigned)((csr_sstatus >> 8) & 1),
             (unsigned)((csr_sstatus >> 18) & 1),
             (unsigned)((csr_sstatus >> 19) & 1));
  dbg_printf("  satp: mode=%u asid=0x%x ppn=0x%08x_%08x\n",
             (unsigned)(csr_satp >> 60),
             (unsigned)((csr_satp >> 44) & 0xFFFF),
             GET32H((csr_satp & BX_CONST64(0xFFFFFFFFFFF))),
             GET32L((csr_satp & BX_CONST64(0xFFFFFFFFFFF))));
  dbg_printf("  mtvec mode=%u stvec mode=%u mcause.int=%u scause.int=%u\n",
             (unsigned)(csr_mtvec & 3), (unsigned)(csr_stvec & 3),
             (unsigned)(csr_mcause >> 63), (unsigned)(csr_scause >> 63));
  if (dbg_csr_valid) {
    const char *cn = rv_csr_name_by_addr(dbg_csr_addr);
    dbg_printf("  last CSR:  %c %s(0x%03x)=0x%08x_%08x pc=0x%08x_%08x\n",
               dbg_csr_is_write ? 'W' : 'R',
               (cn != NULL) ? cn : "?", dbg_csr_addr,
               GET32H(dbg_csr_val), GET32L(dbg_csr_val),
               GET32H(dbg_csr_pc), GET32L(dbg_csr_pc));
  } else {
    dbg_printf("  last CSR:  none\n");
  }
  if (dbg_csr_watch_valid) {
    const char *wn = rv_csr_name_by_addr(dbg_csr_watch_addr);
    const char *wm = (dbg_csr_watch_mode & 2)
                       ? ((dbg_csr_watch_mode & 1) ? "RW" : "R")
                       : "W";
    dbg_printf("  csrwatch:  %s(0x%03x) %s%s\n",
               (wn != NULL) ? wn : "?", dbg_csr_watch_addr, wm,
               (dbg_csr_watch_mode & 4) ? "+chg" : "");
  } else {
    dbg_printf("  csrwatch:  off\n");
  }
  if (dbg_trap_filter != 0) {
    dbg_printf("  trapfilter: cause=%u\n", dbg_trap_filter);
  } else {
    dbg_printf("  trapfilter: off\n");
  }
}

bool bx_isa_riscv_c::dbg_dump_fpu()
{
  dbg_printf("RISC-V FP registers (fcsr=0x%08x):\n", (unsigned) fcsr);
  for (unsigned i = 0; i < 32; i++) {
    dbg_printf("  f%-2u = 0x%08x_%08x\n", i, GET32H(f[i]), GET32L(f[i]));
  }
  return true;
}

void bx_isa_riscv_c::dbg_dump_trap_table()
{
  dbg_printf("RISC-V trap vectors (priv=%u):\n", priv);
  dbg_printf("  mtvec = 0x%08x_%08x mode=%u\n",
             GET32H(csr_mtvec), GET32L(csr_mtvec),
             (unsigned)(csr_mtvec & 3));
  dbg_printf("  stvec = 0x%08x_%08x mode=%u\n",
             GET32H(csr_stvec), GET32L(csr_stvec),
             (unsigned)(csr_stvec & 3));

  Bit64u base = csr_mtvec & ~BX_CONST64(3);
  for (unsigned i = 0; i < 16; i++) {
    Bit64u va = base + 4 * i;
    Bit64u insn = 0;
    // mtvec is a machine-mode physical handler address.
    if (!mem_read(va, 4, &insn)) {
      dbg_printf("  cause %2u @0x%08x_%08x: <unmapped>\n",
                 i, GET32H(va), GET32L(va));
      continue;
    }
    Bit8u buf[4];
    Bit32u iw = (Bit32u) insn;
    for (unsigned b = 0; b < 4; b++) buf[b] = (Bit8u)(iw >> (8 * b));
    char text[160];
    unsigned ilen = dbg_disasm((bx_address) va, buf, 4, text, sizeof(text));
    dbg_printf("  cause %2u @0x%08x_%08x: %08x  %s\n",
               i, GET32H(va), GET32L(va), iw, ilen ? text : "");
  }

  if (dbg_trap_hist_count == 0) {
    dbg_printf("  Recent traps: none\n");
  } else {
    unsigned n = (dbg_trap_hist_count > 8) ? 8 : dbg_trap_hist_count;
    dbg_printf("  Recent traps (%u total, oldest first):\n",
               dbg_trap_hist_count);
    for (unsigned i = 0; i < n; i++) {
      const rv_trap_hist_t &e =
          dbg_trap_hist[(dbg_trap_hist_count - n + i) & 7];
      dbg_printf("    #%u cause=0x%08x_%08x (%s) tval=0x%08x_%08x "
                 "epc=0x%08x_%08x\n",
                 i, GET32H(e.cause), GET32L(e.cause), rv_cause_name(e.cause),
                 GET32H(e.tval), GET32L(e.tval),
                 GET32H(e.epc), GET32L(e.epc));
    }
  }
}
#endif // BX_DEBUGGER

#if BX_DEBUGGER
static const char *const rv_dbg_regs[32] = {
  "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
  "s0", "s1", "a0", "a1", "a2", "a3", "a4", "a5",
  "a6", "a7", "s2", "s3", "s4", "s5", "s6", "s7",
  "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"
};

#ifdef _MSC_VER
#define RV_DBG_SNPRINTF _snprintf
#else
#define RV_DBG_SNPRINTF snprintf
#endif

unsigned bx_isa_riscv_c::dbg_disasm(bx_address pc, const Bit8u *buf,
                                    unsigned buflen, char *text,
                                    unsigned text_size)
{
  if (buflen < 2) return 0;
  Bit32u insn = (Bit32u) buf[0] | ((Bit32u) buf[1] << 8);
  if ((insn & 3) != 3) {
    RV_DBG_SNPRINTF(text, text_size, ".2byte 0x%04x", (unsigned) insn);
    return 2;
  }
  if (buflen < 4) return 0;
  insn |= ((Bit32u) buf[2] << 16) | ((Bit32u) buf[3] << 24);

  unsigned opcode = insn & 0x7f;
  unsigned rd  = (insn >> 7) & 31;
  unsigned f3  = (insn >> 12) & 7;
  unsigned rs1 = (insn >> 15) & 31;
  unsigned rs2 = (insn >> 20) & 31;
  unsigned f7  = (insn >> 25) & 0x7f;
  Bit64u addr = (Bit64u) pc;

  auto sext = [](Bit64u v, unsigned bits) -> Bit64s {
    Bit64u m = (BX_CONST64(1) << (bits - 1));
    return (Bit64s)((v ^ m) - m);
  };
  auto imm_i = [&]() -> Bit64s { return sext((insn >> 20) & 0xfff, 12); };
  auto imm_s = [&]() -> Bit64s {
    Bit64u v = ((insn >> 25) << 5) | ((insn >> 7) & 0x1f);
    return sext(v, 12);
  };
  auto imm_b = [&]() -> Bit64s {
    Bit64u v = (((Bit64u)(insn >> 31) & 1) << 12) |
               (((Bit64u)(insn >> 7) & 1) << 11) |
               (((Bit64u)(insn >> 25) & 0x3f) << 5) |
               (((Bit64u)(insn >> 8) & 0xf) << 1);
    return sext(v, 13);
  };
  auto imm_j = [&]() -> Bit64s {
    Bit64u v = (((Bit64u)(insn >> 31) & 1) << 20) |
               (((Bit64u)(insn >> 12) & 0xff) << 12) |
               (((Bit64u)(insn >> 20) & 1) << 11) |
               (((Bit64u)(insn >> 21) & 0x3ff) << 1);
    return sext(v, 21);
  };
  auto rn = [](unsigned r) -> const char * { return rv_dbg_regs[r & 31]; };

  switch (opcode) {
    case 0x37:  // LUI
      RV_DBG_SNPRINTF(text, text_size, "lui %s, 0x%05x", rn(rd),
                      (unsigned)((insn >> 12) & 0xfffff));
      return 4;
    case 0x17:  // AUIPC
      RV_DBG_SNPRINTF(text, text_size, "auipc %s, 0x%05x", rn(rd),
                      (unsigned)((insn >> 12) & 0xfffff));
      return 4;
    case 0x6f: { // JAL
      Bit64s off = imm_j();
      RV_DBG_SNPRINTF(text, text_size, "jal %s, 0x%08x_%08x", rn(rd),
                      GET32H((Bit64u)(addr + off)), GET32L((Bit64u)(addr + off)));
      return 4;
    }
    case 0x67:  // JALR
      RV_DBG_SNPRINTF(text, text_size, "jalr %s, %s, %d", rn(rd), rn(rs1),
                      (int) imm_i());
      return 4;
    case 0x63: { // branches
      static const char *br[8] = {
        "beq", "bne", "?", "?", "blt", "bge", "bltu", "bgeu"
      };
      const char *mn = br[f3];
      Bit64s off = imm_b();
      RV_DBG_SNPRINTF(text, text_size, "%s %s, %s, 0x%08x_%08x", mn,
                      rn(rs1), rn(rs2),
                      GET32H((Bit64u)(addr + off)), GET32L((Bit64u)(addr + off)));
      return 4;
    }
    case 0x03: { // loads
      static const char *ld[8] = {
        "lb", "lh", "lw", "ld", "lbu", "lhu", "lwu", "?"
      };
      RV_DBG_SNPRINTF(text, text_size, "%s %s, %d(%s)", ld[f3], rn(rd),
                      (int) imm_i(), rn(rs1));
      return 4;
    }
    case 0x23: { // stores
      static const char *st[8] = {
        "sb", "sh", "sw", "sd", "?", "?", "?", "?"
      };
      RV_DBG_SNPRINTF(text, text_size, "%s %s, %d(%s)", st[f3], rn(rs2),
                      (int) imm_s(), rn(rs1));
      return 4;
    }
    case 0x13: { // OP-IMM
      static const char *iop[8] = {
        "addi", "slli", "slti", "sltiu", "xori", "srli", "ori", "andi"
      };
      if (f3 == 1 || f3 == 5) {
        unsigned sh = (unsigned)((insn >> 20) & 0x3f);
        const char *mn = (f3 == 5 && (f7 & 0x20)) ? "srai" :
                         (f3 == 5) ? "srli" : "slli";
        RV_DBG_SNPRINTF(text, text_size, "%s %s, %s, %u", mn, rn(rd), rn(rs1), sh);
      } else {
        RV_DBG_SNPRINTF(text, text_size, "%s %s, %s, %d", iop[f3], rn(rd),
                        rn(rs1), (int) imm_i());
      }
      return 4;
    }
    case 0x1b: { // OP-IMM-32
      if (f3 == 1) {
        RV_DBG_SNPRINTF(text, text_size, "slliw %s, %s, %u", rn(rd), rn(rs1),
                        (unsigned)((insn >> 20) & 0x1f));
      } else if (f3 == 5) {
        RV_DBG_SNPRINTF(text, text_size, "%s %s, %s, %u",
                        (f7 & 0x20) ? "sraiw" : "srliw",
                        rn(rd), rn(rs1), (unsigned)((insn >> 20) & 0x1f));
      } else if (f3 == 0) {
        RV_DBG_SNPRINTF(text, text_size, "addiw %s, %s, %d", rn(rd), rn(rs1),
                        (int) imm_i());
      } else {
        RV_DBG_SNPRINTF(text, text_size, ".word 0x%08x", (unsigned) insn);
      }
      return 4;
    }
    case 0x33: { // OP
      const char *mn = NULL;
      if (f7 == 0x00) {
        static const char *op[8] = {
          "add", "sll", "slt", "sltu", "xor", "srl", "or", "and"
        };
        mn = op[f3];
      } else if (f7 == 0x20) {
        mn = (f3 == 0) ? "sub" : (f3 == 5) ? "sra" : NULL;
      } else if (f7 == 0x01) {
        static const char *m[8] = {
          "mul", "mulh", "mulhsu", "mulhu", "div", "divu", "rem", "remu"
        };
        mn = m[f3];
      }
      if (mn != NULL) {
        RV_DBG_SNPRINTF(text, text_size, "%s %s, %s, %s", mn, rn(rd),
                        rn(rs1), rn(rs2));
      } else {
        RV_DBG_SNPRINTF(text, text_size, ".word 0x%08x", (unsigned) insn);
      }
      return 4;
    }
    case 0x3b: { // OP-32
      static const char *op[8] = {
        "addw", "sllw", "?", "?", "?", "srlw", "?", "?"
      };
      const char *mn = op[f3];
      if (f7 == 0x20 && f3 == 0) mn = "subw";
      else if (f7 == 0x20 && f3 == 5) mn = "sraw";
      else if (f7 == 0x01) {
        static const char *m[8] = {
          "mulw", "?", "?", "?", "divw", "divuw", "remw", "remuw"
        };
        mn = m[f3];
      }
      if (mn != NULL && mn[0] != '?') {
        RV_DBG_SNPRINTF(text, text_size, "%s %s, %s, %s", mn, rn(rd),
                        rn(rs1), rn(rs2));
      } else {
        RV_DBG_SNPRINTF(text, text_size, ".word 0x%08x", (unsigned) insn);
      }
      return 4;
    }
    case 0x2f: { // AMO
      unsigned f5 = (insn >> 27) & 0x1f;
      static const char *amo[32] = {
        "?", "?", "lr.w", "?", "?", "?", "?", "?",
        "sc.w", "?", "amoswap.w", "?", "?", "?", "?", "?",
        "?", "?", "lr.d", "?", "?", "?", "?", "?",
        "sc.d", "?", "amoswap.d", "?", "?", "?", "?", "?"
      };
      const char *mn = amo[f5];
      if (mn[0] == '?') {
        static const char *amo3[8] = {
          "amoadd", "amoswap", "?", "?", "amoxor", "?", "amoand", "amoor"
        };
        if (f5 == 0x00) mn = "amoadd.w";
        else if (f5 == 0x01) mn = "amoswap.w";
        else if (f5 == 0x04) mn = "amoxor.w";
        else if (f5 == 0x0c) mn = "amoand.w";
        else if (f5 == 0x08) mn = "amoor.w";
        else if (f5 == 0x10) mn = "amomin.w";
        else if (f5 == 0x14) mn = "amomax.w";
        else if (f5 == 0x18) mn = "amominu.w";
        else if (f5 == 0x1c) mn = "amomaxu.w";
        else if (f5 == 0x03) mn = "amoadd.d";
        else if (f5 == 0x05) mn = "amoswap.d";
        else if (f5 == 0x0d) mn = "amoand.d";
        else if (f5 == 0x0f) mn = "amoor.d";
        else if (f5 == 0x09) mn = "amoxor.d";
        else if (f5 == 0x11) mn = "amomin.d";
        else if (f5 == 0x15) mn = "amomax.d";
        else if (f5 == 0x19) mn = "amominu.d";
        else if (f5 == 0x1d) mn = "amomaxu.d";
        (void) amo3;
      }
      RV_DBG_SNPRINTF(text, text_size, "%s %s, %s, (%s)", mn, rn(rd),
                      rn(rs2), rn(rs1));
      return 4;
    }
    case 0x0f: // FENCE / FENCE.I
      RV_DBG_SNPRINTF(text, text_size, "%s", (f3 == 1) ? "fence.i" : "fence");
      return 4;
    case 0x73: { // SYSTEM / CSR
      unsigned csr = (unsigned)((insn >> 20) & 0xfff);
      if (f3 == 0) {
        const char *mn = "?";
        if (insn == 0x00000073) mn = "ecall";
        else if (insn == 0x00100073) mn = "ebreak";
        else if (insn == 0x30200073) mn = "mret";
        else if (insn == 0x10200073) mn = "sret";
        else if (insn == 0x10500073) mn = "wfi";
        else if (f7 == 0x09) mn = "sfence.vma";
        RV_DBG_SNPRINTF(text, text_size, "%s", mn);
      } else {
        static const char *csr_op[8] = {
          "?", "csrrw", "csrrs", "csrrc", "?", "csrrwi", "csrrsi", "csrrci"
        };
        RV_DBG_SNPRINTF(text, text_size, "%s %s, 0x%03x, %s",
                        csr_op[f3], rn(rd), csr, rn(rs1));
      }
      return 4;
    }
    default:
      RV_DBG_SNPRINTF(text, text_size, ".word 0x%08x", (unsigned) insn);
      return 4;
  }
}
#endif // BX_DEBUGGER

Bit64u bx_isa_riscv_c::csr_read(unsigned addr, bool *ok)
{
  *ok = true;

  if (addr >= 0x3A0 && addr <= 0x3AF) return pmpcfg[addr - 0x3A0];
  if (addr >= 0x3B0 && addr <= 0x3EF) return pmpaddr[addr - 0x3B0];

  switch (addr) {
    case 0x001: return fcsr & 0x1F;                 // fflags
    case 0x002: return (fcsr >> 5) & 0x7;           // frm
    case 0x003: return fcsr & 0xFF;                 // fcsr
    case 0x300: return csr_mstatus;
    case 0x301: return BX_CONST64(0x800000000014112D); // misa: RV64 I M A F D C S U
    case 0x302: return csr_medeleg;
    case 0x303: return csr_mideleg;
    case 0x304: return csr_mie;
    case 0x305: return csr_mtvec;
    case 0x340: return csr_mscratch;
    case 0x341: return csr_mepc;
    case 0x342: return csr_mcause;
    case 0x343: return csr_mtval;
    case 0x344: return csr_mip;
    case 0x100: return csr_sstatus;
    case 0x104: return csr_mie & S_INTERRUPT_MASK; // sie view
    case 0x105: return csr_stvec;
    case 0x140: return csr_sscratch;
    case 0x141: return csr_sepc;
    case 0x142: return csr_scause;
    case 0x143: return csr_stval;
    case 0x144: return csr_mip & S_INTERRUPT_MASK; // sip view
    case 0x14D: return csr_stimecmp;
    case 0x15D: return 0;                          // stimecmph
    case 0x10A: return csr_senvcfg;
    case 0x180: return csr_satp;
    case 0x106: return csr_scounteren;
    case 0x306: return csr_mcounteren;
    case 0x320: return csr_mcountinhibit;
    case 0x30A: return csr_menvcfg;
    case 0x747: return csr_mseccfg;
    case 0xB00: return mcycle;
    case 0xB02: return minstret;
    case 0xC00: return mcycle;
    case 0xC02: return minstret;
    case 0xC01: {
      Bit64u mtime = 0, cmp = 0;
      bx_timer_capability_c *timer = timer_capability();
      if (timer != NULL) timer->timer_read(&mtime, &cmp);
      return mtime;
    }
    case 0xF11: return 0; // mvendorid
    case 0xF12: return 0; // marchid
    case 0xF13: return 0; // mimpid
    case 0xF14: return csr_mhartid;
    case 0xF15: return 0; // mconfigptr
    default: {
      static int unk_r = 0;
      if (unk_r < 12) {
        BX_INFO(("RISC-V: unknown CSR read 0x%x -> 0", addr));
        unk_r++;
      }
      return 0;
    }
  }
}

void bx_isa_riscv_c::csr_write(unsigned addr, Bit64u val, bool *ok)
{
  *ok = true;

  if (addr >= 0x3A0 && addr <= 0x3AF) { pmpcfg[addr - 0x3A0] = val; return; }
  if (addr >= 0x3B0 && addr <= 0x3EF) { pmpaddr[addr - 0x3B0] = val; return; }

  switch (addr) {
    case 0x001: fcsr = (fcsr & ~0x1Fu) | (val & 0x1F); break;
    case 0x002: fcsr = (fcsr & ~0xE0u) | ((val & 0x7) << 5); break;
    case 0x003: fcsr = val & 0xFF; break;
    case 0x300: csr_mstatus = val; break;
    case 0x302: csr_medeleg = val; break;
    case 0x303: csr_mideleg = val; break;
    case 0x304: csr_mie = val; csr_sie = val & S_INTERRUPT_MASK; break;
    case 0x305: csr_mtvec = val; break;
    case 0x340: csr_mscratch = val; break;
    case 0x341: csr_mepc = val; break;
    case 0x342: csr_mcause = val; break;
    case 0x343: csr_mtval = val; break;
    case 0x344: csr_mip = val; csr_sip = val & S_INTERRUPT_MASK; break;
    case 0x100: csr_sstatus = val; break;
    case 0x104:
      csr_sie = val & S_INTERRUPT_MASK;
      csr_mie = (csr_mie & ~S_INTERRUPT_MASK) | csr_sie;
      break;
    case 0x105: csr_stvec = val; break;
    case 0x140: csr_sscratch = val; break;
    case 0x141: csr_sepc = val; break;
    case 0x142: csr_scause = val; break;
    case 0x143: csr_stval = val; break;
    case 0x144:
      csr_sip = val & S_INTERRUPT_MASK;
      csr_mip = (csr_mip & ~S_INTERRUPT_MASK) | csr_sip;
      break;
    case 0x14D: csr_stimecmp = val; stimecmp_used = true; break;
    case 0x15D: break;
    case 0x10A: csr_senvcfg = val; break;
    case 0x180: csr_satp = val; tlb_flush(); break;
    case 0x106: csr_scounteren = val; break;
    case 0x306: csr_mcounteren = val; break;
    case 0x320: csr_mcountinhibit = val; break;
    case 0x30A: csr_menvcfg = val; break;
    case 0x747: csr_mseccfg = val; break;
    case 0xB00: mcycle = val; break;
    case 0xB02: minstret = val; break;
    default: {
      static int unk_w = 0;
      if (unk_w < 12) {
        BX_INFO(("RISC-V: unknown CSR write 0x%x ignored", addr));
        unk_w++;
      }
      break;
    }
  }
}

void bx_isa_riscv_c::raise_trap(Bit64u cause, Bit64u tval)
{
  bool is_int = (cause & (BX_CONST64(1) << 63)) != 0;
  unsigned code = (unsigned)(cause & 0x3F);
  bool to_s = false;

  dbg_last_cause = cause;
  dbg_last_tval = tval;
  dbg_last_epc = pc;
  {
    unsigned k = dbg_trap_hist_count & 7;
    dbg_trap_hist[k].cause = cause;
    dbg_trap_hist[k].tval = tval;
    dbg_trap_hist[k].epc = pc;
    dbg_trap_hist_count++;
  }
  if (!is_int && (code == CAUSE_ECALL_U || code == CAUSE_ECALL_S ||
                  code == CAUSE_ECALL_M)) {
    dbg_syscall_valid = true;
    dbg_syscall_pc = pc;
    dbg_syscall_nr = (unsigned) x[17];       // a7
    for (unsigned i = 0; i < 6; i++) dbg_syscall_args[i] = x[10 + i];
  }
  if (dbg_stop_on_syscall && !is_int &&
      (code == CAUSE_ECALL_U || code == CAUSE_ECALL_S ||
       code == CAUSE_ECALL_M)) {
    dbg_event_pending = true;
    dbg_event_reason = "syscall";
  } else if (dbg_stop_on_irq && is_int) {
    dbg_event_pending = true;
    dbg_event_reason = "interrupt";
  } else if (dbg_stop_on_trap && !is_int &&
             (dbg_trap_filter == 0 || code == dbg_trap_filter)) {
    dbg_event_pending = true;
    dbg_event_reason = "trap";
  }

  if (priv <= 1) {
    if (is_int) to_s = ((csr_mideleg >> code) & 1) != 0;
    else        to_s = ((csr_medeleg >> code) & 1) != 0;
  }

  if (to_s) {
    csr_sepc = pc;
    csr_scause = cause;
    csr_stval = tval;

    Bit64u st = csr_sstatus;
    st = (st & ~BX_CONST64(1 << 8)) | ((Bit64u)(priv & 1) << 8); // SPP
    if (st & BX_CONST64(1 << 1)) st |= BX_CONST64(1 << 5); else st &= ~BX_CONST64(1 << 5); // SPIE=SIE
    st &= ~BX_CONST64(1 << 1); // SIE=0
    csr_sstatus = st;

    priv = 1;
    if (csr_stvec == 0) {
      BX_INFO(("RISC-V: unhandled S-trap cause=0x" FMT_LL "x tval=0x" FMT_LL "x at pc=0x" FMT_LL "x, halting",
               cause, tval, csr_sepc));
      halted = true;
      bx_pc_system.kill_bochs_request = 1;
    } else {
      pc = csr_stvec & ~BX_CONST64(3);
    }
    return;
  }

  csr_mepc = pc;
  csr_mcause = cause;
  csr_mtval = tval;

  Bit64u m = csr_mstatus;
  if (m & MSTATUS_MIE) m |= MSTATUS_MPIE; else m &= ~MSTATUS_MPIE;
  m &= ~MSTATUS_MIE;
  m = (m & ~MSTATUS_MPP) | ((Bit64u)(priv & 3) << 11);
  csr_mstatus = m;
  priv = 3;

  if (csr_mtvec == 0) {
    BX_INFO(("RISC-V: unhandled trap cause=0x" FMT_LL "x tval=0x" FMT_LL "x at pc=0x" FMT_LL "x, halting",
             cause, tval, csr_mepc));
    halted = true;
    bx_pc_system.kill_bochs_request = 1;
  } else {
    pc = csr_mtvec & ~BX_CONST64(3);
  }
}

void bx_isa_riscv_c::update_ext_interrupt()
{
  bx_irq_controller_capability_c *irq = irq_capability();
  if (irq == NULL) return;
  // Context 1 is the S-mode PLIC context of this hart.
  if (irq->pending(1)) csr_mip |= MIP_SEIP;
  else csr_mip &= ~MIP_SEIP;
}

bool bx_isa_riscv_c::takeable_interrupt() const
{
  Bit64u pend = csr_mip & csr_mie;
  if (pend == 0) return false;

  for (unsigned bit = 0; bit < 64; bit++) {
    Bit64u mask = BX_CONST64(1) << bit;
    if ((pend & mask) == 0) continue;

    bool delegated = ((csr_mideleg >> bit) & 1) != 0;
    if (delegated) {
      if (priv == 3) continue;
      if (priv == 1 && (csr_sstatus & SSTATUS_SIE) == 0) continue;
    } else {
      if (priv == 3 && (csr_mstatus & MSTATUS_MIE) == 0) continue;
    }
    return true;
  }
  return false;
}

void bx_isa_riscv_c::check_pending_interrupts()
{
  Bit64u pend = csr_mip & csr_mie;
  if (pend == 0) return;

  for (unsigned bit = 0; bit < 64; bit++) {
    Bit64u mask = BX_CONST64(1) << bit;
    if ((pend & mask) == 0) continue;

    bool delegated = ((csr_mideleg >> bit) & 1) != 0;
    if (delegated) {
      // Delegated interrupts are taken by S-mode, never by M-mode.
      if (priv == 3) continue;
      // In U-mode S-targeted interrupts are always enabled; in S-mode
      // they are gated by sstatus.SIE.
      if (priv == 1 && (csr_sstatus & SSTATUS_SIE) == 0) continue;
    } else {
      // M-targeted interrupts are always enabled while running below
      // M-mode; mstatus.MIE only gates execution in M-mode itself.
      if (priv == 3 && (csr_mstatus & MSTATUS_MIE) == 0) continue;
    }

    raise_trap((BX_CONST64(1) << 63) | bit, 0);
    return;
  }
}

void bx_isa_riscv_c::update_timer_interrupt()
{
  bx_timer_capability_c *timer = timer_capability();
  if (timer == NULL) return;

  Bit64u mtime = 0, cmp = 0;
  if (!timer->timer_read(&mtime, &cmp)) return;

  if (mtime >= cmp) csr_mip |= MIP_MTIP; else csr_mip &= ~MIP_MTIP;

  // Sstc: stimecmp raises a supervisor timer interrupt directly.
  if (stimecmp_used) {
    if (mtime >= csr_stimecmp) csr_mip |= MIP_STIP;
    else csr_mip &= ~MIP_STIP;
  }
}

static Bit64u mulh_uu(Bit64u a, Bit64u b)
{
  Bit128u p;
  long_mul(&p, a, b);
  return p.hi;
}

static Bit64u mulh_ss(Bit64s a, Bit64s b)
{
  Bit128s p;
  long_imul(&p, a, b);
  return (Bit64u) p.hi;
}

static Bit64u mulh_su(Bit64s a, Bit64u b)
{
  if (a >= 0) return mulh_uu((Bit64u) a, b);
  Bit128u p;
  long_mul(&p, 0ULL - (Bit64u) a, b);
  // negate 128-bit product
  Bit64u lo = ~p.lo + 1;
  Bit64u hi = ~p.hi + (lo == 0 ? 1 : 0);
  UNUSED(lo);
  return hi;
}

void bx_isa_riscv_c::step_backend()
{
  dbg_mem_valid = false;
  if (wfi_waiting) {
    // WFI: idle on the host until an interrupt becomes takeable.  mtime is
    // host-time based on the virt machine, so timers keep advancing while
    // the host sleeps.
    irq_poll_countdown = 63;
    update_timer_interrupt();
    update_ext_interrupt();
    // WFI wakes on a pending locally-enabled interrupt even when the
    // global enable bit is clear; the normal gating is applied when the
    // trap is actually taken below.
    if ((csr_mip & csr_mie) != 0) {
      wfi_waiting = false;
      check_pending_interrupts();
      if (halted) return;
      // Fall through: execute the first instruction of the handler.
    } else {
      if (machine_ != NULL) machine_->cpu_idle();
      return;
    }
  }

  // The timer/PLIC/trap probe is expensive relative to one instruction and
  // never needs instruction-granular precision, so poll it once per small
  // batch.  With the virt machine's 100 MHz timebase the shortest guest
  // timer period is still hundreds of thousands of instructions.
  if (irq_poll_countdown == 0) {
    irq_poll_countdown = 63;
    update_timer_interrupt();
    update_ext_interrupt();
    check_pending_interrupts();
    if (halted) return;
  } else {
    irq_poll_countdown--;
  }

  Bit16u half;
  Bit32u insn;
  unsigned ilen;
  Bit64u fetch4 = 0;
  bool have4 = false;
  if ((pc & 0xFFF) <= 0xFFC) {
    // One translation + load covers the whole instruction in the common case.
    bool pf = false;
    if (!load_virt(pc, 4, &fetch4, &pf, true)) {
      raise_trap(pf ? CAUSE_INST_PAGE : CAUSE_INST_ACCESS, pc);
      return;
    }
    have4 = true;
    half = (Bit16u) fetch4;
  } else {
    Bit64u hv = 0;
    bool pf = false;
    if (!load_virt(pc, 2, &hv, &pf, true)) {
      raise_trap(pf ? CAUSE_INST_PAGE : CAUSE_INST_ACCESS, pc);
      return;
    }
    half = (Bit16u) hv;
  }
  if ((half & 3) != 3) {
    if (!expand_compressed(half, &insn)) {
      raise_trap(CAUSE_ILLEGAL_INSN, half);
      return;
    }
    ilen = 2;
  } else {
    if (have4) {
      insn = (Bit32u) fetch4;
    } else {
      Bit64u hv = 0;
      bool pf = false;
      if (!load_virt(pc + 2, 2, &hv, &pf, true)) {
        raise_trap(pf ? CAUSE_INST_PAGE : CAUSE_INST_ACCESS, pc + 2);
        return;
      }
      insn = (Bit32u) half | ((Bit32u) hv << 16);
    }
    ilen = 4;
  }

  unsigned opcode = insn & 0x7F;
  unsigned rd     = (insn >> 7) & 0x1F;
  unsigned f3     = (insn >> 12) & 0x7;
  unsigned rs1    = (insn >> 15) & 0x1F;
  unsigned rs2    = (insn >> 20) & 0x1F;
  unsigned f7     = (insn >> 25) & 0x7F;



  Bit64u next_pc = pc + ilen;



  bool ok = true;

  Bit64s imm_i = sext64((insn >> 20) & 0xFFF, 12);
  Bit64s imm_s = sext64(((insn >> 25) << 5) | ((insn >> 7) & 0x1F), 12);
  Bit64s imm_b = sext64((((Bit64u)(insn >> 31) & 1) << 12) |
                        (((insn >> 7) & 1) << 11) |
                        (((insn >> 25) & 0x3F) << 5) |
                        (((insn >> 8) & 0xF) << 1), 13);
  Bit64s imm_u = sext64(insn & 0xFFFFF000, 32);
  Bit64s imm_j = sext64((((Bit64u)(insn >> 31) & 1) << 20) |
                        (((insn >> 12) & 0xFF) << 12) |
                        (((insn >> 20) & 1) << 11) |
                        (((insn >> 21) & 0x3FF) << 1), 21);

  switch (opcode) {
    case 0x37: // LUI
      set_reg_raw(rd, (Bit64u) imm_u);
      break;
    case 0x17: // AUIPC
      set_reg_raw(rd, pc + (Bit64u) imm_u);
      break;
    case 0x6F: // JAL
      set_reg_raw(rd, pc + ilen);
      next_pc = pc + (Bit64u) imm_j;
      break;
    case 0x67: { // JALR
      Bit64u target = (x[rs1] + (Bit64u) imm_i) & ~BX_CONST64(1);
      set_reg_raw(rd, pc + ilen);
      next_pc = target;
      break;
    }
    case 0x63: { // branches
      bool taken = false;
      switch (f3) {
        case 0: taken = (x[rs1] == x[rs2]); break;                     // BEQ
        case 1: taken = (x[rs1] != x[rs2]); break;                     // BNE
        case 4: taken = ((Bit64s) x[rs1] < (Bit64s) x[rs2]); break;    // BLT
        case 5: taken = ((Bit64s) x[rs1] >= (Bit64s) x[rs2]); break;   // BGE
        case 6: taken = (x[rs1] < x[rs2]); break;                      // BLTU
        case 7: taken = (x[rs1] >= x[rs2]); break;                     // BGEU
        default: raise_trap(CAUSE_ILLEGAL_INSN, insn); return;
      }
      if (taken) { next_pc = pc + (Bit64u) imm_b; }
      break;
    }
    case 0x03: { // loads
      Bit64u vaddr = x[rs1] + (Bit64u) imm_i;
      unsigned len;
      switch (f3) {
        case 0: case 4: len = 1; break;
        case 1: case 5: len = 2; break;
        case 2: case 6: len = 4; break;
        case 3: len = 8; break;
        default: raise_trap(CAUSE_ILLEGAL_INSN, insn); return;
      }
      Bit64u v = 0;
      bool pf = false;
      if (!load_virt(vaddr, len, &v, &pf)) {
        raise_trap(pf ? CAUSE_LOAD_PAGE : CAUSE_LOAD_ACCESS, vaddr);
        return;
      }
      switch (f3) {
        case 0: v = (Bit64u)(Bit64s) sext64(v, 8); break;
        case 1: v = (Bit64u)(Bit64s) sext64(v, 16); break;
        case 2: v = (Bit64u)(Bit64s) sext64(v, 32); break;
        default: break;
      }
      set_reg_raw(rd, v);
      break;
    }
    case 0x23: { // stores
      Bit64u vaddr = x[rs1] + (Bit64u) imm_s;
      unsigned len;
      switch (f3) {
        case 0: len = 1; break;
        case 1: len = 2; break;
        case 2: len = 4; break;
        case 3: len = 8; break;
        default: raise_trap(CAUSE_ILLEGAL_INSN, insn); return;
      }
      bool pf = false;
      if (!store_virt(vaddr, len, x[rs2], &pf)) {
        raise_trap(pf ? CAUSE_STORE_PAGE : CAUSE_STORE_ACCESS, vaddr);
        return;
      }
      reservation_valid = false; // any store invalidates an LR/SC reservation
      break;
    }
    case 0x07: { // FP loads
      Bit64u vaddr = x[rs1] + (Bit64u) imm_i;
      Bit64u v = 0;
      bool pf = false;
      if (f3 == 2) {
        if (!load_virt(vaddr, 4, &v, &pf)) {
          raise_trap(pf ? CAUSE_LOAD_PAGE : CAUSE_LOAD_ACCESS, vaddr);
          return;
        }
        f[rd] = BX_CONST64(0xFFFFFFFF00000000) | (Bit32u) v;
      } else if (f3 == 3) {
        if (!load_virt(vaddr, 8, &v, &pf)) {
          raise_trap(pf ? CAUSE_LOAD_PAGE : CAUSE_LOAD_ACCESS, vaddr);
          return;
        }
        f[rd] = v;
      } else {
        raise_trap(CAUSE_ILLEGAL_INSN, insn);
        return;
      }
      break;
    }
    case 0x27: { // FP stores
      Bit64u vaddr = x[rs1] + (Bit64u) imm_s;
      bool pf = false;
      if (f3 == 2) {
        if (!store_virt(vaddr, 4, (Bit32u) f[rs2], &pf)) {
          raise_trap(pf ? CAUSE_STORE_PAGE : CAUSE_STORE_ACCESS, vaddr);
          return;
        }
      } else if (f3 == 3) {
        if (!store_virt(vaddr, 8, f[rs2], &pf)) {
          raise_trap(pf ? CAUSE_STORE_PAGE : CAUSE_STORE_ACCESS, vaddr);
          return;
        }
      } else { raise_trap(CAUSE_ILLEGAL_INSN, insn); return; }
      reservation_valid = false;
      break;
    }
    case 0x43: case 0x47: case 0x4B: case 0x4F: { // FMA
      unsigned fmt = (insn >> 25) & 3;
      unsigned rs3 = (insn >> 27) & 0x1F;
      if (fmt == 0) {
        float a = fget_s(rs1), b = fget_s(rs2), c = fget_s(rs3), r = 0;
        switch (opcode) {
          case 0x43: r = a * b + c; break;   // FMADD
          case 0x47: r = a * b - c; break;   // FMSUB
          case 0x4B: r = -(a * b) + c; break; // FNMSUB
          case 0x4F: r = -(a * b) - c; break; // FNMADD
        }
        fset_s(rd, r);
      } else if (fmt == 1) {
        double a = fget_d(rs1), b = fget_d(rs2), c = fget_d(rs3), r = 0;
        switch (opcode) {
          case 0x43: r = a * b + c; break;
          case 0x47: r = a * b - c; break;
          case 0x4B: r = -(a * b) + c; break;
          case 0x4F: r = -(a * b) - c; break;
        }
        fset_d(rd, r);
      } else {
        raise_trap(CAUSE_ILLEGAL_INSN, insn);
        return;
      }
      break;
    }
    case 0x53: { // OP-FP
      bool dbl = (f7 & 1) != 0;
      unsigned fop = f7 & 0x7E;

      if (fop == 0x00 || fop == 0x04 || fop == 0x08 || fop == 0x0C) {
        if (dbl) {
          double a = fget_d(rs1), b = fget_d(rs2), r = 0;
          if (fop == 0x00) r = a + b;
          else if (fop == 0x04) r = a - b;
          else if (fop == 0x08) r = a * b;
          else r = a / b;
          fset_d(rd, r);
        } else {
          float a = fget_s(rs1), b = fget_s(rs2), r = 0;
          if (fop == 0x00) r = a + b;
          else if (fop == 0x04) r = a - b;
          else if (fop == 0x08) r = a * b;
          else r = a / b;
          fset_s(rd, r);
        }
      } else if (fop == 0x10) { // FSGNJ
        if (dbl) {
          Bit64u a = f[rs1], b = f[rs2];
          Bit64u sm = BX_CONST64(1) << 63;
          Bit64u as = a & sm, bs = b & sm;
          Bit64u r = a & ~sm;
          if (f3 == 0) r |= bs;
          else if (f3 == 1) r |= (bs ^ sm);
          else r |= (as ^ bs);
          f[rd] = r;
        } else {
          Bit32u a = (Bit32u) f[rs1], b = (Bit32u) f[rs2];
          Bit32u sm = 1u << 31;
          Bit32u as = a & sm, bs = b & sm;
          Bit32u r = a & ~sm;
          if (f3 == 0) r |= bs;
          else if (f3 == 1) r |= (bs ^ sm);
          else r |= (as ^ bs);
          f[rd] = BX_CONST64(0xFFFFFFFF00000000) | r;
        }
      } else if (fop == 0x14) { // FMIN / FMAX
        if (dbl) {
          double a = fget_d(rs1), b = fget_d(rs2);
          double r;
          if (f3 == 0) r = (isnan(a) && isnan(b)) ? a : (isnan(a) ? b : (isnan(b) ? a : fmin(a, b)));
          else r = (isnan(a) && isnan(b)) ? a : (isnan(a) ? b : (isnan(b) ? a : fmax(a, b)));
          fset_d(rd, r);
        } else {
          float a = fget_s(rs1), b = fget_s(rs2);
          float r;
          if (f3 == 0) r = (isnan(a) && isnan(b)) ? a : (isnan(a) ? b : (isnan(b) ? a : fminf(a, b)));
          else r = (isnan(a) && isnan(b)) ? a : (isnan(a) ? b : (isnan(b) ? a : fmaxf(a, b)));
          fset_s(rd, r);
        }
      } else if (f7 == 0x20 && rs2 == 1) { // FCVT.S.D
        fset_s(rd, (float) fget_d(rs1));
      } else if (f7 == 0x21 && rs2 == 0) { // FCVT.D.S
        fset_d(rd, (double) fget_s(rs1));
      } else if (fop == 0x2C) { // FSQRT
        if (dbl) fset_d(rd, sqrt(fget_d(rs1)));
        else fset_s(rd, sqrtf(fget_s(rs1)));
      } else if (fop == 0x50) { // FEQ
        bool r = dbl ? (fget_d(rs1) == fget_d(rs2)) : (fget_s(rs1) == fget_s(rs2));
        set_reg_raw(rd, r ? 1 : 0);
      } else if (fop == 0x52) { // FLT
        bool r = dbl ? (fget_d(rs1) < fget_d(rs2)) : (fget_s(rs1) < fget_s(rs2));
        set_reg_raw(rd, r ? 1 : 0);
      } else if (fop == 0x54) { // FLE
        bool r = dbl ? (fget_d(rs1) <= fget_d(rs2)) : (fget_s(rs1) <= fget_s(rs2));
        set_reg_raw(rd, r ? 1 : 0);
      } else if (f7 == 0x60 || f7 == 0x61) { // FCVT to integer
        double d = dbl ? fget_d(rs1) : (double) fget_s(rs1);
        double t = trunc(d);
        switch (rs2) {
          case 0: { // W
            Bit32s res;
            if (isnan(d) || t >= 2147483648.0) {
              fcsr |= 0x10;
              res = 2147483647;
            } else if (t < -2147483648.0) {
              fcsr |= 0x10;
              res = -2147483647 - 1;
            } else {
              res = (Bit32s) t;
            }
            set_reg_raw(rd, (Bit64u)(Bit64s) res);
            break;
          }
          case 1: { // WU
            Bit32u res;
            if (isnan(d) || t >= 4294967296.0) {
              fcsr |= 0x10;
              res = 0xFFFFFFFFu;
            } else if (d < 0.0) {
              fcsr |= (d <= -1.0) ? 0x10 : 0x01;
              res = 0;
            } else {
              res = (Bit32u) t;
            }
            set_reg_raw(rd, (Bit64u)(Bit64s)(Bit32s) res);
            break;
          }
          case 2: { // L
            double p63 = ldexp(1.0, 63);
            Bit64u res;
            if (isnan(d) || t >= p63) {
              fcsr |= 0x10;
              res = BX_CONST64(0x7FFFFFFFFFFFFFFF);
            } else if (t < -p63) {
              fcsr |= 0x10;
              res = BX_CONST64(0x8000000000000000);
            } else {
              res = (Bit64u)(Bit64s) t;
            }
            set_reg_raw(rd, res);
            break;
          }
          case 3: { // LU
            double p63 = ldexp(1.0, 63);
            double p64 = ldexp(1.0, 64);
            Bit64u res;
            if (isnan(d) || t >= p64) {
              fcsr |= 0x10;
              res = ~BX_CONST64(0);
            } else if (t < 0.0) {
              fcsr |= 0x10;
              res = 0;
            } else if (t >= p63) {
              res = (Bit64u)(Bit64s)(t - p63) | (BX_CONST64(1) << 63);
            } else {
              res = (Bit64u)(Bit64s) t;
            }
            set_reg_raw(rd, res);
            break;
          }
          default: raise_trap(CAUSE_ILLEGAL_INSN, insn); return;
        }
      } else if (f7 == 0x68 || f7 == 0x69) { // FCVT from integer
        double d;
        switch (rs2) {
          case 0: d = (double)(Bit32s) x[rs1]; break;
          case 1: d = (double)(Bit32u) x[rs1]; break;
          case 2: d = (double)(Bit64s) x[rs1]; break;
          case 3: d = (double) x[rs1]; break;
          default: raise_trap(CAUSE_ILLEGAL_INSN, insn); return;
        }
        if (f7 == 0x69) fset_d(rd, d); else fset_s(rd, (float) d);
      } else if (f7 == 0x70 && rs2 == 0) { // FMV.X.W
        set_reg_raw(rd, (Bit64u)(Bit64s)(Bit32s)(Bit32u) f[rs1]);
      } else if (f7 == 0x71 && rs2 == 0) { // FMV.X.D
        set_reg_raw(rd, f[rs1]);
      } else if (f7 == 0x70 && rs2 == 1) { // FCLASS.S
        float v = fget_s(rs1);
        Bit64u c = 0;
        if (isnan(v)) c = 1u << 9;
        else if (isinf(v)) c = signbit(v) ? (1u << 0) : (1u << 7);
        else if (v == 0.0f) c = signbit(v) ? (1u << 3) : (1u << 4);
        else if (fabsf(v) < FLT_MIN) c = signbit(v) ? (1u << 2) : (1u << 5);
        else c = signbit(v) ? (1u << 1) : (1u << 6);
        set_reg_raw(rd, c);
      } else if (f7 == 0x71 && rs2 == 1) { // FCLASS.D
        double v = fget_d(rs1);
        Bit64u c = 0;
        if (isnan(v)) c = 1u << 9;
        else if (isinf(v)) c = signbit(v) ? (1u << 0) : (1u << 7);
        else if (v == 0.0) c = signbit(v) ? (1u << 3) : (1u << 4);
        else if (fabs(v) < DBL_MIN) c = signbit(v) ? (1u << 2) : (1u << 5);
        else c = signbit(v) ? (1u << 1) : (1u << 6);
        set_reg_raw(rd, c);
      } else if (f7 == 0x78 && rs2 == 0) { // FMV.W.X
        f[rd] = BX_CONST64(0xFFFFFFFF00000000) | (Bit64u)(Bit32u) x[rs1];
      } else if (f7 == 0x79 && rs2 == 0) { // FMV.D.X
        f[rd] = x[rs1];
      } else {
        raise_trap(CAUSE_ILLEGAL_INSN, insn);
        return;
      }
      break;
    }
    case 0x2F: { // AMO (A extension)
      unsigned funct5 = (insn >> 27) & 0x1F;
      Bit64u vaddr = x[rs1];
      Bit64u paddr;
      if (!translate_addr(vaddr, 1, &paddr)) {
        raise_trap(CAUSE_STORE_PAGE, vaddr);
        return;
      }
      unsigned len = (f3 == 3) ? 8 : 4;
      if (f3 != 2 && f3 != 3) { raise_trap(CAUSE_ILLEGAL_INSN, insn); return; }

      Bit64u old = load_u(paddr, len, &ok);
      if (!ok) { raise_trap(CAUSE_LOAD_ACCESS, vaddr); return; }
      if (len == 4) old = (Bit32u) old;

      if (funct5 == 0x02) { // LR
        reservation_valid = true;
        reservation_addr = paddr;
        reservation_value = old;
        // RV64 LR.W sign-extends the 32-bit result into rd.
        set_reg_raw(rd, (len == 4) ? (Bit64u)(Bit64s)(Bit32s) old : old);
        break;
      }
      if (funct5 == 0x03) { // SC
        // A store to the reserved word (by any context) must make SC fail.
        // Re-check the value as well as the address, so a missed invalidation
        // cannot turn SC into a stale overwrite.
        Bit64u cur = load_u(paddr, len, &ok);
        bool success = reservation_valid && (reservation_addr == paddr) &&
                       ok && (cur == reservation_value);
        if (success) {
          store_u(paddr, len, x[rs2], &ok);
          if (!ok) { raise_trap(CAUSE_STORE_ACCESS, vaddr); return; }
        }
        reservation_valid = false;
        set_reg_raw(rd, success ? 0 : 1);
        break;
      }

      Bit64u val = x[rs2];
      if (len == 4) val = (Bit32u) val;
      Bit64u nv = 0;
      switch (funct5) {
        case 0x01: nv = val; break;                                      // SWAP
        case 0x00: nv = old + val; break;                                // ADD
        case 0x04: nv = old ^ val; break;                                // XOR
        case 0x0C: nv = old & val; break;                                // AND
        case 0x08: nv = old | val; break;                                // OR
        case 0x10: // MIN (signed; .W compares 32-bit signed values)
          nv = (len == 4) ? (((Bit32s) old < (Bit32s) val) ? old : val)
                          : (((Bit64s) old < (Bit64s) val) ? old : val);
          break;
        case 0x14: // MAX
          nv = (len == 4) ? (((Bit32s) old > (Bit32s) val) ? old : val)
                          : (((Bit64s) old > (Bit64s) val) ? old : val);
          break;
        case 0x18: nv = (old < val) ? old : val; break;                  // MINU
        case 0x1C: nv = (old > val) ? old : val; break;                  // MAXU
        default: raise_trap(CAUSE_ILLEGAL_INSN, insn); return;
      }
      if (len == 4) nv = (Bit32u) nv;
      store_u(paddr, len, nv, &ok);
      if (!ok) { raise_trap(CAUSE_STORE_ACCESS, vaddr); return; }
      reservation_valid = false;
      // RV64 AMO*.W sign-extends the original 32-bit value into rd.
      set_reg_raw(rd, (len == 4) ? (Bit64u)(Bit64s)(Bit32s) old : old);
      break;
    }
    case 0x13: { // OP-IMM
      Bit64u a = x[rs1];
      Bit64u v = 0;
      switch (f3) {
        case 0: v = a + (Bit64u) imm_i; break;                                  // ADDI
        case 2: v = ((Bit64s) a < imm_i) ? 1 : 0; break;                        // SLTI
        case 3: v = (a < (Bit64u) imm_i) ? 1 : 0; break;                        // SLTIU
        case 4: v = a ^ (Bit64u) imm_i; break;                                  // XORI
        case 6: v = a | (Bit64u) imm_i; break;                                  // ORI
        case 7: v = a & (Bit64u) imm_i; break;                                  // ANDI
        case 1: { // SLLI (RV64: shamt is 6 bits, funct6 must be 0)
          if ((insn >> 26) != 0) { raise_trap(CAUSE_ILLEGAL_INSN, insn); return; }
          v = a << ((insn >> 20) & 0x3F);
          break;
        }
        case 5: {
          unsigned funct6 = (insn >> 26) & 0x3F;
          unsigned sh = (insn >> 20) & 0x3F;
          if (funct6 == 0x00) v = a >> sh;                                  // SRLI
          else if (funct6 == 0x10) v = (Bit64u)((Bit64s) a >> sh);          // SRAI
          else { raise_trap(CAUSE_ILLEGAL_INSN, insn); return; }
          break;
        }
        default: raise_trap(CAUSE_ILLEGAL_INSN, insn); return;
      }
      set_reg_raw(rd, v);
      break;
    }
    case 0x1B: { // OP-IMM-32
      Bit32u a = (Bit32u) x[rs1];
      Bit32u v = 0;
      switch (f3) {
        case 0: v = a + (Bit32u) imm_i; break;                                  // ADDIW
        case 1: v = a << (rs2 & 0x1F); break;                                   // SLLIW
        case 5:
          if (f7 == 0x00) v = a >> (rs2 & 0x1F);                                // SRLIW
          else if (f7 == 0x20) v = (Bit32u)((Bit32s) a >> (rs2 & 0x1F));        // SRAIW
          else { raise_trap(CAUSE_ILLEGAL_INSN, insn); return; }
          break;
        default: raise_trap(CAUSE_ILLEGAL_INSN, insn); return;
      }
      set_reg_raw(rd, (Bit64u)(Bit64s)(Bit32s) v);
      break;
    }
    case 0x33: { // OP
      Bit64u a = x[rs1], b = x[rs2], v = 0;
      if (f7 == 0x01) { // M extension
        switch (f3) {
          case 0: v = a * b; break;                                             // MUL
          case 1: v = mulh_ss((Bit64s) a, (Bit64s) b); break;                   // MULH
          case 2: v = mulh_su((Bit64s) a, b); break;                            // MULHSU
          case 3: v = mulh_uu(a, b); break;                                     // MULHU
          case 4: // DIV
            if (b == 0) v = ~BX_CONST64(0);
            else if ((Bit64s) a == (Bit64s) BX_CONST64(0x8000000000000000) && (Bit64s) b == -1) v = (Bit64u) BX_CONST64(0x8000000000000000);
            else v = (Bit64u)((Bit64s) a / (Bit64s) b);
            break;
          case 5: v = (b == 0) ? ~BX_CONST64(0) : a / b; break;                 // DIVU
          case 6: // REM
            if (b == 0) v = a;
            else if ((Bit64s) a == (Bit64s) BX_CONST64(0x8000000000000000) && (Bit64s) b == -1) v = 0;
            else v = (Bit64u)((Bit64s) a % (Bit64s) b);
            break;
          case 7: v = (b == 0) ? a : a % b; break;                              // REMU
        }
      } else {
        switch (f3) {
          case 0: v = (f7 == 0x20) ? (a - b) : (a + b); break;                  // ADD/SUB
          case 1: v = a << (b & 0x3F); break;                                   // SLL
          case 2: v = ((Bit64s) a < (Bit64s) b) ? 1 : 0; break;                 // SLT
          case 3: v = (a < b) ? 1 : 0; break;                                   // SLTU
          case 4: v = a ^ b; break;                                             // XOR
          case 5: v = (f7 == 0x20) ? (Bit64u)((Bit64s) a >> (b & 0x3F)) : (a >> (b & 0x3F)); break;
          case 6: v = a | b; break;                                             // OR
          case 7: v = a & b; break;                                             // AND
        }
      }
      set_reg_raw(rd, v);
      break;
    }
    case 0x3B: { // OP-32
      Bit32u a = (Bit32u) x[rs1], b = (Bit32u) x[rs2];
      Bit32u v = 0;
      if (f7 == 0x01) { // M extension W
        switch (f3) {
          case 0: v = a * b; break;                                             // MULW
          case 4: // DIVW
            if (b == 0) v = 0xFFFFFFFFu;
            else if ((Bit32s) a == (Bit32s) 0x80000000 && (Bit32s) b == -1) v = 0x80000000u;
            else v = (Bit32u)((Bit32s) a / (Bit32s) b);
            break;
          case 5: v = (b == 0) ? 0xFFFFFFFFu : (a / b); break;                  // DIVUW
          case 6: // REMW
            if (b == 0) v = a;
            else if ((Bit32s) a == (Bit32s) 0x80000000 && (Bit32s) b == -1) v = 0;
            else v = (Bit32u)((Bit32s) a % (Bit32s) b);
            break;
          case 7: v = (b == 0) ? a : (a % b); break;                            // REMUW
          default: raise_trap(CAUSE_ILLEGAL_INSN, insn); return;
        }
      } else {
        switch (f3) {
          case 0: v = (f7 == 0x20) ? (a - b) : (a + b); break;                  // ADDW/SUBW
          case 1: v = a << (b & 0x1F); break;                                   // SLLW
          case 5: v = (f7 == 0x20) ? (Bit32u)((Bit32s) a >> (b & 0x1F)) : (a >> (b & 0x1F)); break;
          default: raise_trap(CAUSE_ILLEGAL_INSN, insn); return;
        }
      }
      set_reg_raw(rd, (Bit64u)(Bit64s)(Bit32s) v);
      break;
    }
    case 0x0F: // FENCE / FENCE.I
      break;
    case 0x73: { // SYSTEM
      unsigned imm = (insn >> 20) & 0xFFF;
      if (f3 == 0) {
        if (f7 == 0x09) { // SFENCE.VMA (imm == 0, must be checked before ECALL)
          tlb_flush();
          break;
        }
        if (imm == 0x000) { // ECALL
          Bit64u cause = (priv == 3) ? CAUSE_ECALL_M : (priv == 1) ? CAUSE_ECALL_S : CAUSE_ECALL_U;
          raise_trap(cause, 0);
          return;
        } else if (imm == 0x001) { // EBREAK
          raise_trap(3, pc);
          return;
        } else if (imm == 0x302) { // MRET
          priv = (unsigned)((csr_mstatus >> 11) & 3);
          Bit64u m = csr_mstatus;
          if (m & MSTATUS_MPIE) m |= MSTATUS_MIE; else m &= ~MSTATUS_MIE;
          m |= MSTATUS_MPIE;
          m = (m & ~MSTATUS_MPP);
          csr_mstatus = m;
          next_pc = csr_mepc;
          break;
        } else if (imm == 0x102) { // SRET
          unsigned spp = (unsigned)((csr_sstatus >> 8) & 1);
          Bit64u st = csr_sstatus;
          if (st & SSTATUS_SPIE) st |= SSTATUS_SIE; else st &= ~SSTATUS_SIE;
          st |= SSTATUS_SPIE;
          st &= ~SSTATUS_SPP;
          csr_sstatus = st;
          priv = spp;
          next_pc = csr_sepc;
          break;
        } else if (imm == 0x105) { // WFI
          wfi_waiting = true;
          break;
        } else if (f7 == 0x09) { // SFENCE.VMA
          break;
        } else {
          raise_trap(CAUSE_ILLEGAL_INSN, insn);
          return;
        }
      } else {
        unsigned csr = (insn >> 20) & 0xFFF;
        Bit64u src = ((f3 & 4) ? (Bit64u) rs1 : x[rs1]);
        Bit64u old = 0;
        bool csr_ok = true;

        if ((f3 & 3) != 0) {
          old = csr_read(csr, &csr_ok);
          if (!csr_ok && rd != 0) { raise_trap(CAUSE_ILLEGAL_INSN, insn); return; }
        }
        // CSRR[SC] with rs1/zimm == 0 is a pure read, no write side effect.
        if ((f3 & 3) != 1 && rs1 == 0) {
          dbg_csr_valid = true;
          dbg_csr_is_write = false;
          dbg_csr_addr = csr;
          dbg_csr_val = old;
          dbg_csr_pc = pc;
          if (dbg_csr_watch_valid && csr == dbg_csr_watch_addr &&
              (dbg_csr_watch_mode & 2)) {
            dbg_event_pending = true;
            dbg_event_reason = "sysreg watch";
          }
          if (rd != 0) set_reg_raw(rd, old);
          break;
        }
        Bit64u newv = src;
        switch (f3 & 3) {
          case 1: newv = src; break;                                            // CSRRW
          case 2: newv = old | src; break;                                      // CSRRS
          case 3: newv = old & ~src; break;                                     // CSRRC
        }
        dbg_csr_valid = true;
        dbg_csr_is_write = true;
        dbg_csr_addr = csr;
        dbg_csr_val = newv;
        dbg_csr_pc = pc;
        csr_write(csr, newv, &csr_ok);
        if (dbg_csr_watch_valid && csr == dbg_csr_watch_addr &&
            (dbg_csr_watch_mode & 1) &&
            (!(dbg_csr_watch_mode & 4) || old != newv)) {
          dbg_event_pending = true;
          dbg_event_reason = "sysreg watch";
        }
        if (!csr_ok) { raise_trap(CAUSE_ILLEGAL_INSN, insn); return; }
        if (rd != 0) set_reg_raw(rd, old);
      }
      break;
    }
    default:
      raise_trap(CAUSE_ILLEGAL_INSN, insn);
      return;
  }

  pc = next_pc;

  BX_TICKN(1);
  x[0] = 0;
  minstret++;
  mcycle++;
}

void bx_isa_riscv_c::dbg_dump_tlb_all()
{
  dbg_printf("RISC-V TLB: 256 entries (hits=%llu misses=%llu)\n",
             (unsigned long long) tlb.cache_hits(),
             (unsigned long long) tlb.cache_misses());
  unsigned shown = 0;
  for (unsigned i = 0; i < 256; i++) {
    if (!tlb[i].valid) continue;
    Bit64u va = tlb[i].tag << 12;
    Bit64u pa = tlb[i].pa_page;
    dbg_printf("  [%3u] va=0x%08x_%08x pa=0x%08x_%08x perm=%c%c%c%c\n",
               i, GET32H(va), GET32L(va), GET32H(pa), GET32L(pa),
               (tlb[i].perm & 1) ? 'R' : '-',
               (tlb[i].perm & 2) ? 'W' : '-',
               (tlb[i].perm & 4) ? 'X' : '-',
               (tlb[i].perm & 8) ? 'U' : '-');
    shown++;
  }
  if (shown == 0) dbg_printf("  (empty)\n");
}

void bx_isa_riscv_c::snapshot_state(bx_state_visitor_c &v)
{
  char n[32];
  for (unsigned i = 0; i < 32; i++) {
    snprintf(n, sizeof(n), "x%u", i); v.visit_u64(n, x[i]);
    snprintf(n, sizeof(n), "f%u", i); v.visit_u64(n, f[i]);
  }
  v.visit_u32("fcsr", fcsr);
  v.visit_u64("pc", pc);
  v.visit_u64("mstatus", csr_mstatus);
  v.visit_u64("mtvec", csr_mtvec);
  v.visit_u64("mepc", csr_mepc);
  v.visit_u64("mcause", csr_mcause);
  v.visit_u64("mtval", csr_mtval);
  v.visit_u64("mscratch", csr_mscratch);
  v.visit_u64("mie", csr_mie);
  v.visit_u64("mip", csr_mip);
  v.visit_u64("mhartid", csr_mhartid);
  v.visit_u64("satp", csr_satp);
  v.visit_u64("sstatus", csr_sstatus);
  v.visit_u64("stvec", csr_stvec);
  v.visit_u64("sepc", csr_sepc);
  v.visit_u64("scause", csr_scause);
  v.visit_u64("stval", csr_stval);
  v.visit_u64("sscratch", csr_sscratch);
  v.visit_u64("sie", csr_sie);
  v.visit_u64("sip", csr_sip);
  v.visit_u64("medeleg", csr_medeleg);
  v.visit_u64("mideleg", csr_mideleg);
  v.visit_u64("mcounteren", csr_mcounteren);
  v.visit_u64("scounteren", csr_scounteren);
  v.visit_u64("mcountinhibit", csr_mcountinhibit);
  v.visit_u64("menvcfg", csr_menvcfg);
  v.visit_u64("mseccfg", csr_mseccfg);
  v.visit_u64("stimecmp", csr_stimecmp);
  v.visit_flag("stimecmp_used", stimecmp_used);
  v.visit_u64("senvcfg", csr_senvcfg);
  v.visit_bytes("pmpcfg", pmpcfg, sizeof(pmpcfg));
  v.visit_bytes("pmpaddr", pmpaddr, sizeof(pmpaddr));
  v.visit_u64("mcycle", mcycle);
  v.visit_u64("minstret", minstret);
  Bit32u privilege = priv;
  v.visit_u32("priv", privilege);
  priv = privilege;
  v.visit_flag("reservation_valid", reservation_valid);
  v.visit_u64("reservation_addr", reservation_addr);
  v.visit_u64("reservation_value", reservation_value);
  v.visit_u32("irq_poll_countdown", irq_poll_countdown);
  v.visit_flag("wfi_waiting", wfi_waiting);

  for (unsigned i = 0; i < tlb.size(); i++) {
    tlb_entry &e = tlb[i];
    snprintf(n, sizeof(n), "tlb%u_tag", i); v.visit_u64(n, e.tag);
    snprintf(n, sizeof(n), "tlb%u_pa", i); v.visit_u64(n, e.pa_page);
    snprintf(n, sizeof(n), "tlb%u_perm", i); v.visit_u8(n, e.perm);
    snprintf(n, sizeof(n), "tlb%u_valid", i); v.visit_flag(n, e.valid);
  }
  if (v.loading()) x[0] = 0;
}

bx_isa_c *bx_isa_riscv_create(bx_machine_c *machine)
{
  return new bx_isa_riscv_c(machine);
}

