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
//  LinxISA v0.58 scalar interpreter.
//
//  Decode contract follows the LinxISA v0.58 specification: the
//  instruction encodings, linx_insn_len classification and the operand
//  field definitions.  All immediate extractions below are annotated with
//  the specification field they implement.
//
//  Length classification (reference model linx_insn_len):
//    hw[0] == 0 -> (hw & 0xf) == 0xe ? 6 : 2
//    hw[0] == 1 -> (hw & 0xf) == 0xf ? 8 : 4
//
//  Instruction raw layout:
//    len 2: 16 bits, hw.
//    len 4: 32 bits, w = hw | word(pc0+2) << 16.
//    len 6: 48 bits, raw = hw | word(pc0+2) << 16 (head + 32-bit main;
//           there is NO tail halfword - 48-bit encodings are
//           zero-padded into a 64-bit container).
//    len 8: 64-bit forms (not implemented).
//
//  Block model (reference model linx_block_begin / linx_gen_block_end):
//    A BSTART-family head opens a block (brtype 1..7).  The body is the
//    linear code that follows; the block COMMITS when the next head or a
//    BSTOP terminator is reached:
//      FALL/SYS  -> fall through
//      DIRECT    -> jump to the head's pcrel target
//      COND      -> flags ? target : fall through
//      CALL      -> ra = fallthrough (unless SETRET ran in the body),
//                   jump to target
//      IND/ICALL -> jump to the SETC.TGT target
//      RET       -> tgt set: flags-gated jump to it; else empty-wrapper
//                   return to ra
//    Opening a block clears the T/U-hand queues and the condition flag
//    (BSTART.SYS preserves the queues).
//
//  Register model (reference model linx_get_reg / linx_set_dest):
//    x[0..23]  general registers (zero, sp, a0-a7, ra, s0-s8, x0-x3)
//    x[24..27] T-hand queue tq[0..3] (push shifts 27<-26<-25<-24<-v)
//    x[28..31] U-hand queue uq[0..3] (dest 30 = push_u, 31 = push_t)
//
//  PC-relative targets are halfword-scaled (linx_pcrel_target: pc + simm*2)
//  for branches; the *pcr load/store forms use byte-scaled offsets.
//
//  Register file (registers/gpr_reg5.json): x[0]=zero, x[1]=sp,
//  x[2..9]=a0..a7, x[10]=ra, x[11..19]=s0..s8, x[20..23]=x0..x3.
//  ACRC passes the syscall number in x[9] and arguments in x[2..7];
//  the result is written to x[2].
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "cpu/isa.h"
#include "cpu/mmu.h"
#include "machine/machine.h"
#include "gui/siminterface.h"
#include "pc_system.h"
#if BX_DEBUGGER
#include "bx_debug/debug.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>

#define LOG_THIS genlog->

#if BX_SUPPORT_GEN_INSN_TABLES
#include "generated/linx_decode.inc"
#endif

// ---- 4-byte opcode field values (bits 6..0) --------------------------
#define LX_OP_BSTART  0x01  // block heads + bstop + tile markers
#define LX_OP_ALU_R   0x05  // ADD SUB AND OR XOR SLL SRL SRA
#define LX_OP_ALU_I   0x15  // ADDI SUBI ANDI ORI XORI SLLI SRLI SRAI
#define LX_OP_LUI     0x17
#define LX_OP_LOAD_R  0x09  // LB..LD (indexed)
#define LX_OP_LOAD_I  0x19  // LBI..LDI (immediate, scaled)
#define LX_OP_LOAD_U  0x29  // LBI.U..LDI.U (immediate, unscaled)
#define LX_OP_STORE_I 0x59  // SBI..SDI
#define LX_OP_JR      0x27
#define LX_OP_J       0x37
#define LX_OP_CMP_R   0x45
#define LX_OP_CMP_I   0x55
#define LX_OP_MUL     0x47
#define LX_OP_DIV     0x57
#define LX_OP_SETC_I  0x75
#define LX_OP_PCR_L   0x39  // LB_PCR..LD_PCR
#define LX_OP_PCR_S   0x69  // SB_PCR..SD_PCR
#define LX_OP_FENTRY  0x41  // FENTRY / FEXIT / FRET.RA / FRET.STK
#define LX_OP_MTMPL   0x31  // MCOPY / MSET / ESAVE / ERCOV templates
#define LX_OP_ADDTPC  0x07
#define LX_OP_SYSOP   0x2b  // ACRC / EBREAK / BWI / TLB.iall

// ---- low 15-bit tails for register-store forms -----------------------
#define LX_ST_SB 0x0049
#define LX_ST_SH 0x1049
#define LX_ST_SW 0x2049
#define LX_ST_SD 0x3049
#define LX_ST_SHU 0x5049
#define LX_ST_SWU 0x6049
#define LX_ST_SDU 0x7049

// ---- low 15-bit tails for SETC register forms ------------------------
#define LX_SETC_EQ  0x0065
#define LX_SETC_NE  0x1065
#define LX_SETC_AND 0x2065
#define LX_SETC_OR  0x3065
#define LX_SETC_LT  0x4065
#define LX_SETC_GE  0x5065
#define LX_SETC_LTU 0x6065
#define LX_SETC_GEU 0x7065

// ---- block types (reference model LINX_BR_*) ------------------------------------
#define LX_BR_NONE   0
#define LX_BR_FALL   1
#define LX_BR_DIRECT 2
#define LX_BR_COND   3
#define LX_BR_CALL   4
#define LX_BR_IND    5
#define LX_BR_ICALL  6
#define LX_BR_RET    7

#define LX_ACRC_LOW20   0x0302B
#define LX_EBREAK_LOW24 0x10102B

// ---- SSR indices (Linux arch/linx/include/asm/ssr.h, ACR1 bank) ------
// The interpreter keeps the low 12 bits of the ACR index (the A1 bank at
// 0x1f00 aliases the A0 bank at 0x0f00 through ssrset/ssrget).
#define LX_SSR_TP        0x0000
#define LX_SSR_GP        0x0001
#define LX_SSR_TIME      0x0010
#define LX_SSR_CYCLE     0x0011
#define LX_SSR_CSTATE    0x0020
#define LX_SSR_ECSTATE   0x0F00
#define LX_SSR_EVBASE    0x0F01
#define LX_SSR_TRAPNO    0x0F02
#define LX_SSR_TRAPARG0  0x0F03
#define LX_SSR_ETEMP     0x0F05
#define LX_SSR_ETEMP0    0x0F06
#define LX_SSR_FUTO      0x0F06
#define LX_SSR_ECONFIG   0x0F07
#define LX_SSR_IPENDING  0x0F08
#define LX_SSR_TOPEI     0x0F09
#define LX_SSR_EOIEI     0x0F0A
#define LX_SSR_EBPC      0x0F0B
#define LX_SSR_EBARG     0x0F0C
#define LX_SSR_ETPC      0x0F0D
#define LX_SSR_EBPCN     0x0F0E
#define LX_SSR_MMTBASE   0x0F10
#define LX_SSR_MMCONFIG  0x0F11
#define LX_SSR_TCR       0x0F12   // simulator-only legacy selector
#define LX_SSR_TIMER_TIME    0x0F20
#define LX_SSR_TIMER_TIMECMP 0x0F21
#define LX_SSR_XBINFO    0x0F30
#define LX_SSR_ACR_PARAM 0x0F31
// Reference-model BARG snapshot storage (not architectural ELPR indices).
#define LX_SSR_BARG_TQ0  0x0F45
#define LX_SSR_BARG_UQ0  0x0F49
#define LX_SSR_TTBR0     LX_SSR_MMTBASE
#define LX_SSR_TTBR1     LX_SSR_MMCONFIG

// Debugger-visible names for the SSR file (official ACR1 names).
struct lx_ssr_name_t {
  unsigned idx;
  const char *name;
};

static const lx_ssr_name_t lx_ssr_names[] = {
  { LX_SSR_TP, "TP" },
  { LX_SSR_GP, "GP" },
  { LX_SSR_TIME, "TIME" },
  { LX_SSR_CYCLE, "CYCLE" },
  { LX_SSR_CSTATE, "CSTATE" },
  { LX_SSR_ECSTATE, "ECSTATE" },
  { LX_SSR_EVBASE, "EVBASE" },
  { LX_SSR_TRAPNO, "TRAPNO" },
  { LX_SSR_TRAPARG0, "TRAPARG0" },
  { LX_SSR_ETEMP, "ETEMP" },
  { LX_SSR_ETEMP0, "ETEMP0" },
  { LX_SSR_FUTO, "FUTO" },
  { LX_SSR_ECONFIG, "ECONFIG" },
  { LX_SSR_IPENDING, "IPENDING" },
  { LX_SSR_TOPEI, "TOPEI" },
  { LX_SSR_EOIEI, "EOIEI" },
  { LX_SSR_EBPC, "EBPC" },
  { LX_SSR_EBARG, "EBARG" },
  { LX_SSR_ETPC, "ETPC" },
  { LX_SSR_EBPCN, "EBPCN" },
  { LX_SSR_EBPCN, "BPCN" },
  { LX_SSR_MMTBASE, "MMTBASE" },
  { LX_SSR_MMTBASE, "TTBR0" },
  { LX_SSR_MMCONFIG, "MMCONFIG" },
  { LX_SSR_MMCONFIG, "TTBR1" },
  { LX_SSR_TCR, "TCR" },
  { LX_SSR_TIMER_TIME, "TIMER_TIME" },
  { LX_SSR_TIMER_TIMECMP, "TIMER_TIMECMP" },
  { LX_SSR_XBINFO, "XBINFO" },
  { LX_SSR_ACR_PARAM, "ACR_PARAM" },
};

static bool lx_name_is(const char *a, const char *b)
{
  if (a == NULL || b == NULL) return false;
  if (a[0] == '$') a++;
  while (*a != 0 && *b != 0 &&
         toupper((unsigned char) *a) == toupper((unsigned char) *b)) {
    a++; b++;
  }
  return *a == 0 && *b == 0;
}

static bool lx_ssr_lookup(const char *name, unsigned *idx)
{
  if (name == NULL || idx == NULL) return false;
  for (unsigned i = 0; i < sizeof(lx_ssr_names) / sizeof(lx_ssr_names[0]); i++) {
    if (lx_name_is(name, lx_ssr_names[i].name)) {
      *idx = lx_ssr_names[i].idx;
      return true;
    }
  }
  return false;
}

// Canonical display name for an SSR index (first table entry wins).
static const char *lx_ssr_name_by_idx(unsigned idx)
{
  for (unsigned i = 0; i < sizeof(lx_ssr_names) / sizeof(lx_ssr_names[0]); i++) {
    if (lx_ssr_names[i].idx == idx) return lx_ssr_names[i].name;
  }
  return NULL;
}

// TRAPNO layout (reference model linx_trapno_make).
#define LX_TRAPNO_E_BIT     (BX_CONST64(1) << 63)
#define LX_TRAPNO_ARGV_BIT  (BX_CONST64(1) << 62)
#define LX_ECSTATE_BI_BIT   (BX_CONST64(1) << 62)
#define LX_TRAPNUM_INSN_EXP 0
#define LX_TRAPNUM_DATA_EXP 1
#define LX_TRAPNUM_BLOCK_TRAP 5
#define LX_TRAPNUM_SYSCALL  16
#define LX_TRAPNUM_SW_BREAKPOINT 17
#define LX_TRAPNUM_INTERRUPT 44
// SSR_IPENDING bits (arch/linx/include/asm/ssr.h):
//   0 = external, 1 = timer, 2 = software.
#define LX_IRQ_EXTERNAL     0
#define LX_IRQ_TIMER0       1
#define LX_IRQ_SOFTWARE     2
// CSTATE/ECSTATE/EVBASE/MMCONFIG fields (arch/linx/include/asm/ssr.h).
#define LX_CSTATE_ACR_MASK  BX_CONST64(0xF)
#define LX_CSTATE_I         BX_CONST64(0x10)
#define LX_CSTATE_E         BX_CONST64(0x20)
#define LX_CSTATE_BI        BX_CONST64(0x40)
#define LX_CSTATE_P         BX_CONST64(0x200)
#define LX_EVBASE_ADDR_MASK BX_CONST64(0xFFFFFFFFFFFFF000)
#define LX_MMCONFIG_ENABLE  (BX_CONST64(1) << 63)
#define LX_MMCONFIG_Q_SHIFT 7
#define LX_MMTBASE_ASID_SHIFT 40
#define LX_MMTBASE_ASID_MASK  BX_CONST64(0xFFFFFF)
#define LX_MMTBASE_PPN_MASK   BX_CONST64(0x000000FFFFFFFFFC)

static const char *lx_trap_name(unsigned trapnum)
{
  switch (trapnum) {
    case LX_TRAPNUM_INSN_EXP: return "insn-exp";
    case LX_TRAPNUM_DATA_EXP: return "data-exp";
    case LX_TRAPNUM_BLOCK_TRAP: return "block-trap";
    case LX_TRAPNUM_SYSCALL: return "syscall";
    case LX_TRAPNUM_SW_BREAKPOINT: return "breakpoint";
    case LX_TRAPNUM_INTERRUPT: return "interrupt";
    default: return "?";
  }
}

static const char *lx_acr_name(Bit64u state)
{
  switch ((unsigned)(state & 0xF)) {
    case 0: return "ACR0";
    case 1: return "ACR1";
    case 2: return "ACR2";
    default: return "ACR?";
  }
}

static const char *lx_syscall_name(unsigned nr)
{
  switch (nr) {
    case 56: return "openat";
    case 57: return "close";
    case 63: return "read";
    case 64: return "write";
    case 80: return "fstat";
    case 93: return "exit";
    case 94: return "exit_group";
    case 160: return "uname";
    case 214: return "brk";
    case 215: return "munmap";
    case 222: return "mmap";
    case 226: return "mprotect";
    default: return "?";
  }
}

// Linux-generic syscall numbers used by the LinxISA bring-up ABI.
#define LX_SYS_EXIT      93
#define LX_SYS_EXIT_GROUP 94

static Bit64s lx_sext(Bit64u v, unsigned bits)
{
  Bit64u m = BX_CONST64(1) << (bits - 1);
  return (Bit64s)((v ^ m) - m);
}

// Source-register bit-width transformation (reference model):
//   addsub/addr (linx_srcR_addsub / linx_addr_add_reg):
//     rtype 0 = .sw sext32, 1 = .uw zext32, 2 = .neg, 3 = plain.
//   logic (linx_srcR_logic - and/or/xor/shifts):
//     rtype 0 = .sw sext32, 1 = .uw zext32, 2 = .not, 3 = plain.
//   compare (linx_srcR_compare):
//     rtype 1 = .sw sext32, 2 = .uw zext32, 0/3 = plain.
static Bit64u lx_srcr(Bit64u v, unsigned rtype, unsigned family)
{
  if (family == 1) {
    if (rtype == 1) return (Bit64u)(Bit64s)(Bit32s) v;
    if (rtype == 2) return (Bit64u)(Bit32u) v;
    return v;
  }
  if (family == 4) {                  // compare_logic: 3 = .not
    if (rtype == 1) return (Bit64u)(Bit64s)(Bit32s) v;
    if (rtype == 2) return (Bit64u)(Bit32u) v;
    if (rtype == 3) return ~v;
    return v;
  }
  switch (rtype & 3) {
    case 0: return (Bit64u)(Bit64s)(Bit32s) v;
    case 1: return (Bit64u)(Bit32u) v;
    case 2: return (family == 3) ? ~v                        // .not
                                 : (Bit64u)(-((Bit64s) v));  // .neg
    default: return v;
  }
}

static bool lx_cond(unsigned funct, Bit64u a, Bit64u b)
{
  switch (funct & 7) {
    case 0: return a == b;
    case 1: return a != b;
    case 2: return (a & b) != 0;
    case 3: return (a | b) != 0;
    case 4: return (Bit64s) a < (Bit64s) b;
    case 5: return (Bit64s) a >= (Bit64s) b;
    case 6: return a < b;
    default: return a >= b;
  }
}

// 64x64 -> 128 product (lo/hi).  Portable 32-bit half decomposition.
static void lx_mul128(Bit64u a, Bit64u b, bool sgn, Bit64u *lo, Bit64u *hi)
{
  Bit64u a0 = a & 0xFFFFFFFFu, a1 = a >> 32;
  Bit64u b0 = b & 0xFFFFFFFFu, b1 = b >> 32;
  Bit64u p00 = a0 * b0;
  Bit64u p01 = a0 * b1;
  Bit64u p10 = a1 * b0;
  Bit64u p11 = a1 * b1;
  Bit64u mid = (p00 >> 32) + (p01 & 0xFFFFFFFFu) + (p10 & 0xFFFFFFFFu);
  *lo = (p00 & 0xFFFFFFFFu) | (mid << 32);
  *hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
  if (sgn) {
    if ((Bit64s) a < 0) *hi -= b;
    if ((Bit64s) b < 0) *hi -= a;
  }
}

// ---------------------------------------------------------------------
// Textual disassembler helpers (used by the internal debugger).
// The decoder mirrors the field extraction in step(); unknown encodings
// are reported by the caller as .2byte/.word/.6byte/.8byte.
// ---------------------------------------------------------------------
static const char *lx_d_reg_names[32] = {
  "zero", "sp", "a0", "a1", "a2", "a3", "a4", "a5",
  "a6", "a7", "ra", "s0", "s1", "s2", "s3", "s4",
  "s5", "s6", "s7", "s8", "x0", "x1", "x2", "x3",
  "t1", "t2", "t3", "t4", "u1", "u2", "u3", "u4"
};

#if BX_SUPPORT_GEN_INSN_TABLES
#include "generated/linx_disasm.inc"
#endif

static const char *lx_d_cond_names[8] = {
  "eq", "ne", "and", "or", "lt", "ge", "ltu", "geu"
};

static void lx_d_emit(char *text, unsigned size, bool hl,
                      const char *mn, const char *fmt, ...)
{
  char body[192];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(body, sizeof(body), fmt, ap);
  va_end(ap);
  body[sizeof(body) - 1] = 0;
  if (hl) snprintf(text, size, "hl.%s%s", mn, body);
  else    snprintf(text, size, "%s%s", mn, body);
  if (size != 0) text[size - 1] = 0;
}

// Source-register modifier: add/sub -> .sw/.uw/.neg, logic -> .sw/.uw/.not.
static const char *lx_d_srcr(unsigned r, unsigned rtype, bool logic,
                             char *buf, unsigned bufsz)
{
  const char *suf = "";
  if (rtype == 0) suf = ".sw";
  else if (rtype == 1) suf = ".uw";
  else if (rtype == 2) suf = logic ? ".not" : ".neg";
  snprintf(buf, bufsz, "%s%s", lx_d_reg_names[r & 31], suf);
  if (bufsz != 0) buf[bufsz - 1] = 0;
  return buf;
}

// " (CSTATE)" suffix for SSR operands, or "" for unnamed indices.
static const char *lx_d_ssr_suffix(unsigned idx, char *buf, unsigned bufsz)
{
  const char *nm = lx_ssr_name_by_idx(idx);
  if (nm == NULL) {
    if (bufsz != 0) buf[0] = 0;
    return buf;
  }
  snprintf(buf, bufsz, " (%s)", nm);
  if (bufsz != 0) buf[bufsz - 1] = 0;
  return buf;
}

static void lx_d_disasm16(Bit16u hw, bx_address pc, char *text, unsigned size)
{
  unsigned low4 = hw & 0xf;
  char s1[32], s2[32];

  if (hw == 0x0000) {
    lx_d_emit(text, size, false, "c.bstop", "");
    return;
  }
  if (low4 == 0x0) {
    unsigned b8 = (hw >> 8) & 0xf;
    unsigned b4 = (hw >> 4) & 0xf;
    unsigned b12 = (hw >> 12) & 0xf;
    if (b8 == 8 && b4 == 0) {
      const char *nm = (b12 == 0) ? "c.bstart.fall"
                     : (b12 == 2) ? "c.bstart.ind"
                     : (b12 == 3) ? "c.bstart.ret" : "c.bstart.?";
      lx_d_emit(text, size, false, nm, "");
      return;
    }
    if (b8 == 8 && b4 == 4) {
      lx_d_emit(text, size, false, "c.bstart.sys", "");
      return;
    }
    if (b8 == 8 && b4 == 8) {
      unsigned bt = (hw >> 11) & 0x7;
      lx_d_emit(text, size, false, "c.bstart.fp", " type=%u", bt);
      return;
    }
    if (b8 == 0xc && b4 == 8) {
      lx_d_emit(text, size, false, "c.bstart.par", "");
      return;
    }
    lx_d_emit(text, size, false, "c.bstart.?", " 0x%04x", hw);
    return;
  }
  if (low4 == 0x2 || low4 == 0x4) {
    Bit64s imm = lx_sext((hw >> 4) & 0xfff, 12);
    lx_d_emit(text, size, false,
              (low4 == 0x2) ? "c.bstart.direct" : "c.bstart.cond",
              " 0x%llx", (unsigned long long)(pc + (Bit64u)(imm * 2)));
    return;
  }
  if (low4 == 0x6) {
    unsigned inner = (hw >> 4) & 3;
    unsigned rd = (hw >> 11) & 31;
    unsigned sl = (hw >> 6) & 31;
    if (inner == 0) {
      lx_d_emit(text, size, false, "c.mov", " %s, %s",
                lx_d_reg_names[rd], lx_d_reg_names[sl]);
      return;
    }
    if (inner == 1) {
      if (rd == 10) {
        lx_d_emit(text, size, false, "c.setret", " 0x%llx",
                  (unsigned long long)(pc + ((Bit64u)((hw >> 6) & 31) << 1)));
      } else {
        lx_d_emit(text, size, false, "c.movi", " %s, %lld",
                  lx_d_reg_names[rd], (long long)lx_sext((hw >> 6) & 31, 5));
      }
      return;
    }
    {
      unsigned rl = (hw >> 6) & 31;
      unsigned rr = (hw >> 11) & 31;
      lx_d_emit(text, size, false,
                (inner == 2) ? "c.setc.eq" : "c.setc.ne",
                " %s, %s", lx_d_reg_names[rl], lx_d_reg_names[rr]);
    }
    return;
  }
  if (low4 == 0x8) {
    unsigned inner = (hw >> 4) & 3;
    unsigned rl = (hw >> 6) & 31;
    unsigned rr = (hw >> 11) & 31;
    static const char *nm[4] = { "c.add", "c.sub", "c.and", "c.or" };
    lx_d_emit(text, size, false, nm[inner], " t, %s, %s",
              lx_d_reg_names[rl], lx_d_reg_names[rr]);
    return;
  }
  if (low4 == 0xa) {
    unsigned inner = (hw >> 4) & 3;
    unsigned sl = (hw >> 6) & 31;
    Bit64s off = lx_sext((hw >> 11) & 31, 5);
    if (inner == 0 || inner == 1) {
      lx_d_emit(text, size, false,
                (inner == 0) ? "c.lwi" : "c.ldi",
                " t, [%s + %lld]", lx_d_reg_names[sl],
                (long long)(off * ((inner == 0) ? 4 : 8)));
    } else {
      lx_d_emit(text, size, false,
                (inner == 2) ? "c.swi" : "c.sdi",
                " [%s + %lld], x24", lx_d_reg_names[sl],
                (long long)(off * ((inner == 2) ? 4 : 8)));
    }
    return;
  }
  if (low4 == 0xc) {
    unsigned inner = (hw >> 4) & 3;
    unsigned rd = (hw >> 11) & 31;
    unsigned sl = (hw >> 6) & 31;
    if (inner == 0) {
      lx_d_emit(text, size, false, "c.addi", " t, %s, %lld",
                lx_d_reg_names[sl], (long long)lx_sext(rd, 5));
      return;
    }
    if (inner == 1) {
      unsigned hi = (hw >> 12) & 0xf;
      const char *nm = NULL;
      if (hi == 0) { lx_d_emit(text, size, false, "c.setc.tgt", " %s", lx_d_reg_names[sl]); return; }
      if (hi == 4) nm = (hw & 0x800) ? "c.sext.h" : "c.sext.b";
      else if (hi == 5) nm = (hw & 0x800) ? "c.zext.b" : "c.sext.w";
      else if (hi == 6) nm = (hw & 0x800) ? "c.zext.w" : "c.zext.h";
      if (nm != NULL) {
        lx_d_emit(text, size, false, nm, " t, %s", lx_d_reg_names[sl]);
      } else {
        lx_d_emit(text, size, false, "c.ext.?", " 0x%04x", hw);
      }
      return;
    }
    if (inner == 2) {
      unsigned hi = (hw >> 12) & 0xf;
      if (hi == 0) {
        lx_d_emit(text, size, false,
                  (hw & 0x800) ? "c.cmp.nei" : "c.cmp.eqi",
                  " t, %lld", (long long)lx_sext(sl, 5));
        return;
      }
      if (hi == 1) {
        lx_d_emit(text, size, false,
                  (hw & 0x800) ? "c.srli" : "c.slli",
                  " t, %s, %u", lx_d_reg_names[24], sl & 63);
        return;
      }
      if (hi == 8 && !(hw & 0x800)) {
        char s3[24];
        lx_d_emit(text, size, false, "c.ssrget", " t, 0x%x%s", sl & 0x1f,
                  lx_d_ssr_suffix(sl & 0x1f, s3, sizeof(s3)));
        return;
      }
      if (hi == 12 && !(hw & 0x800)) {
        lx_d_emit(text, size, false, "c.ebreak", " %u", sl);
        return;
      }
      lx_d_emit(text, size, false, "c.alu.?", " 0x%04x", hw);
      return;
    }
    lx_d_emit(text, size, false, "c.b.dimi", " 0x%04x", hw);
    return;
  }
  (void)s1; (void)s2;
  lx_d_emit(text, size, false, ".2byte", " 0x%04x", hw);
}

static bool lx_d_disasm32(Bit32u w, bx_address pc, char *text, unsigned size,
                          bool hl)
{
  unsigned rd = (w >> 7) & 31;
  unsigned funct = (w >> 12) & 7;
  unsigned ls = (w >> 15) & 31;
  unsigned rs = (w >> 20) & 31;
  unsigned rtype = (w >> 25) & 3;
  unsigned shamt = (w >> 27) & 31;
  Bit32u low7 = w & 0x7f;
  Bit32u low12 = w & 0xfff;
  Bit32u low15 = w & 0x7fff;
  char s1[40], s2[40];

  if (w == 0x00000001) {
    lx_d_emit(text, size, hl, "bstop", "");
    return true;
  }
  if ((w & 0x000fffff) == LX_ACRC_LOW20 && (w >> 24) == 0) {
    lx_d_emit(text, size, hl, "acrc", " %u", (w >> 20) & 0xf);
    return true;
  }
  if ((w & 0x000fffff) == LX_ACRC_LOW20 && (w >> 24) == 1) {
    lx_d_emit(text, size, hl, "acre", " %u", (w >> 20) & 0xf);
    return true;
  }
  if ((w & 0x0fffffff) == LX_EBREAK_LOW24) {
    lx_d_emit(text, size, hl, "ebreak", "");
    return true;
  }

  if (low7 == LX_OP_BSTART) {
    unsigned b8 = (w >> 8) & 0xf;
    unsigned b4 = (w >> 4) & 0xf;
    if ((w & 0xF83FFFFF) == 0x50166001) {
      lx_d_emit(text, size, hl, "start.icall", " ra, 0x%llx",
                (unsigned long long)(pc + 2 + ((Bit64u)((w >> 22) & 31) << 1)));
      return true;
    }
    if (funct == 1 && b8 == 0 && b4 == 8) {
      lx_d_emit(text, size, hl, "bstart.sys", "");
      return true;
    }
    if (funct == 1 && b8 == 0 && b4 == 0) {
      lx_d_emit(text, size, hl, "bstart.fall", "");
      return true;
    }
    if (funct == 1 && b8 == 1 && b4 == 0) {
      unsigned b16 = (w >> 16) & 0xf;
      const char *nm = (b16 == 1) ? "bstart.fp.fall"
                     : (b16 == 5) ? "bstart.fp.ind"
                     : (b16 == 7) ? "bstart.fp.ret" : "bstart.fp.?";
      lx_d_emit(text, size, hl, nm, "");
      return true;
    }
    if ((funct == 2 || funct == 3) && b8 == 1 && b4 == 1) {
      Bit64s fs = lx_sext((w >> 15) & 0x1ffff, 17);
      lx_d_emit(text, size, hl,
                (funct == 2) ? "bstart.fp.direct" : "bstart.fp.cond",
                " 0x%llx", (unsigned long long)(pc + (Bit64u)(fs * 2)));
      return true;
    }
    if (b8 == 0 && b4 == 0 &&
        (funct == 2 || funct == 3 || funct == 4 || funct == 5 || funct == 7)) {
      static const char *nm[8] = { "bstart.?", "bstart.fall", "bstart.direct",
                                   "bstart.cond", "bstart.call", "bstart.ind",
                                   "bstart.icall", "bstart.ret" };
      Bit64s simm17 = lx_sext((w >> 15) & 0x1ffff, 17);
      lx_d_emit(text, size, hl, nm[funct], " 0x%llx",
                (unsigned long long)(pc + (Bit64u)(simm17 * 2)));
      return true;
    }
    lx_d_emit(text, size, hl, "bstart.?", " 0x%08x", w);
    return true;
  }
  if (low7 == 0x11 || low7 == 0x21) {
    Bit64s simm25 = lx_sext((w >> 7) & 0x1ffffff, 25);
    lx_d_emit(text, size, hl,
              (low7 == 0x11) ? "bstart.split.direct" : "bstart.split.cond",
              " 0x%llx", (unsigned long long)(pc + (Bit64u)(simm25 * 2)));
    return true;
  }
  if (low7 == LX_OP_FENTRY) {
    Bit64u stacksize = (((Bit64u)((w >> 7) & 31)) << 10) |
                       (((Bit64u)((w >> 25) & 0x7f)) << 3);
    if (funct == 0) {
      lx_d_emit(text, size, hl, "fentry", " sp, 0x%llx, %s, %s",
                (unsigned long long)stacksize,
                lx_d_reg_names[ls], lx_d_reg_names[rs]);
    } else if (funct == 1) {
      lx_d_emit(text, size, hl, "fexit", " sp, 0x%llx, %s, %s",
                (unsigned long long)stacksize,
                lx_d_reg_names[ls], lx_d_reg_names[rs]);
    } else if (funct == 2) {
      lx_d_emit(text, size, hl, "fret.ra", "");
    } else if (funct == 3) {
      lx_d_emit(text, size, hl, "fret.stk", "");
    } else {
      lx_d_emit(text, size, hl, "fentry.?", " 0x%08x", w);
    }
    return true;
  }
  if (low7 == LX_OP_MTMPL) {
    lx_d_emit(text, size, hl, (funct == 0) ? "mcopy" : "mset", "");
    return true;
  }
  if (low12 == 0x507) {
    Bit32u uimm = (w >> 12) & 0xfffff;
    lx_d_emit(text, size, hl, "setret", " 0x%llx",
              (unsigned long long)(pc + ((Bit64u)uimm << 1)));
    return true;
  }
  if (low7 == LX_OP_ADDTPC) {
    Bit64s po = lx_sext((w >> 12) & 0xfffff, 20);
    lx_d_emit(text, size, hl, "addtpc", " %s, 0x%llx",
              lx_d_reg_names[rd],
              (unsigned long long)(pc + ((Bit64u) po << 12)));
    return true;
  }
  if (low7 == LX_OP_SYSOP) {
    if (funct == 7 && rs == 3) {
      lx_d_emit(text, size, hl, "tlb.iall", "");
      return true;
    }
    if (funct == 7 || funct == 0) {
      lx_d_emit(text, size, hl, "bwi", " 0x%08x", w);
      return true;
    }
    lx_d_emit(text, size, hl, "sysop", " 0x%08x", w);
    return true;
  }
  if (low7 == LX_OP_PCR_L) {
    static const char *nm[7] = { "lb.pcr", "lh.pcr", "lw.pcr", "ld.pcr",
                                 "lbu.pcr", "lhu.pcr", "lwu.pcr" };
    Bit64s simm17 = lx_sext((w >> 15) & 0x1ffff, 17);
    lx_d_emit(text, size, hl, (funct < 7) ? nm[funct] : "ld.pcr", " %s, 0x%llx",
              lx_d_reg_names[rd],
              (unsigned long long)(pc + (Bit64u)simm17));
    return true;
  }
  if (low7 == LX_OP_PCR_S) {
    static const char *nm[4] = { "sb.pcr", "sh.pcr", "sw.pcr", "sd.pcr" };
    Bit64u enc = (((Bit64u)((w >> 7) & 31)) << 12) | ((w >> 20) & 0xfff);
    Bit64s simm17 = lx_sext(enc, 17);
    lx_d_emit(text, size, hl, (funct < 4) ? nm[funct] : "sd.pcr", " %s, 0x%llx",
              lx_d_reg_names[ls],
              (unsigned long long)(pc + (Bit64u)simm17));
    return true;
  }
  if (low7 == 0x3b) {
    unsigned idx = (w >> 20) & 0xfff;
    const char *suf = lx_d_ssr_suffix(idx, s1, sizeof(s1));
    if (funct == 0) {
      lx_d_emit(text, size, hl, "ssrget", " %s, 0x%x%s",
                lx_d_reg_names[rd], idx, suf);
    } else if (funct == 1) {
      lx_d_emit(text, size, hl, "ssrset", " 0x%x%s, %s",
                idx, suf, lx_d_reg_names[ls]);
    } else if (funct == 2) {
      lx_d_emit(text, size, hl, "ssrswap", " %s, %s, 0x%x%s",
                lx_d_reg_names[rd], lx_d_reg_names[ls], idx, suf);
    } else if (funct == 4) {
      lx_d_emit(text, size, hl, "setc.tgt", " %s", lx_d_reg_names[ls]);
    } else {
      lx_d_emit(text, size, hl, "ssr.?", " 0x%08x", w);
    }
    return true;
  }
  if (low7 == 0x77 && funct == 0) {
    lx_d_emit(text, size, hl, "csel", " %s, %s, %s, %s",
              lx_d_reg_names[rd], lx_d_reg_names[ls],
              lx_d_reg_names[rs], lx_d_reg_names[shamt]);
    return true;
  }
  if (low7 == 0x23 && (w & 0xf8f070ff) == 0x23) {
    lx_d_emit(text, size, hl, "b.catr", " 0x%08x", w);
    return true;
  }
  if (low7 == 0x0b) {
    static const char *fop[8] = { "add", "and", "or", "xor",
                                  "smax", "smin", "umax", "umin" };
    unsigned f3 = funct;
    unsigned op = (w >> 28) & 0xf;
    const char *s = (op == 0) ? "b" : (op == 1) ? "h"
                   : (op == 2) ? "w" : "d";
    if (f3 == 0) {
      lx_d_emit(text, size, hl, "lr", ".%s %s, [%s]", s,
                lx_d_reg_names[rd], lx_d_reg_names[ls]);
    } else if (f3 == 1) {
      lx_d_emit(text, size, hl, "sc", ".%s %s, %s, [%s]", s,
                lx_d_reg_names[rd], lx_d_reg_names[ls], lx_d_reg_names[rs]);
    } else if (f3 == 6) {
      lx_d_emit(text, size, hl, "swap", ".%s %s, %s, %s", s,
                lx_d_reg_names[rd], lx_d_reg_names[ls], lx_d_reg_names[rs]);
    } else if (f3 == 2 || f3 == 4) {
      const char *wsz = (f3 == 2) ? "w" : "d";
      lx_d_emit(text, size, hl, "fetch", "-%s.%s %s, %s, %s",
                fop[op & 7], wsz, lx_d_reg_names[rd],
                lx_d_reg_names[ls], lx_d_reg_names[rs]);
    } else {
      lx_d_emit(text, size, hl, "amo.?", " 0x%08x", w);
    }
    return true;
  }
  if (low7 == LX_OP_J) {
    Bit64u off = (Bit64u)((w >> 15) & 0x1ffff) |
                 (((Bit64u)((w >> 7) & 0x1f)) << 17);
    lx_d_emit(text, size, hl, "j", " 0x%llx",
              (unsigned long long)(pc + (Bit64u)(lx_sext(off, 22) * 2)));
    return true;
  }
  if (low7 == LX_OP_JR && funct == 6) {
    Bit64u imm = (Bit64u)((w >> 25) & 0x7f) |
                 (((Bit64u)((w >> 7) & 0x1f)) << 7);
    lx_d_emit(text, size, hl, "jr", " %s, 0x%llx", lx_d_reg_names[ls],
              (unsigned long long)(lx_sext(imm, 12) * 2));
    return true;
  }
  if (low7 == LX_OP_LUI) {
    Bit64s imm20 = lx_sext((w >> 12) & 0xfffff, 20);
    lx_d_emit(text, size, hl, "lui", " %s, 0x%llx", lx_d_reg_names[rd],
              (unsigned long long)((Bit64u) imm20 << 12));
    return true;
  }
  if (low7 == LX_OP_CMP_R) {
    unsigned c = funct & 7;
    bool logic = (c == 2 || c == 3);
    lx_d_emit(text, size, hl, "cmp.", "%s %s, %s, %s",
              lx_d_cond_names[c], lx_d_reg_names[rd], lx_d_reg_names[ls],
              lx_d_srcr(rs, rtype, logic, s1, sizeof(s1)));
    return true;
  }
  if (low7 == LX_OP_CMP_I) {
    unsigned c = funct & 7;
    Bit64u imm = (c == 6 || c == 7) ? ((w >> 20) & 0xfff)
                                    : (Bit64u)lx_sext((w >> 20) & 0xfff, 12);
    lx_d_emit(text, size, hl, "cmp.", "%si %s, %s, 0x%llx",
              lx_d_cond_names[c], lx_d_reg_names[rd], lx_d_reg_names[ls],
              (unsigned long long)imm);
    return true;
  }
  if (low7 == LX_OP_SETC_I) {
    unsigned c = funct & 7;
    Bit64u imm12 = (w >> 20) & 0xfff;
    lx_d_emit(text, size, hl, "setc.", "%si %s, 0x%llx << %u",
              lx_d_cond_names[c], lx_d_reg_names[ls],
              (unsigned long long)imm12, rd);
    return true;
  }
  if (low15 == LX_SETC_EQ || low15 == LX_SETC_NE ||
      low15 == LX_SETC_AND || low15 == LX_SETC_OR ||
      low15 == LX_SETC_LT || low15 == LX_SETC_GE ||
      low15 == LX_SETC_LTU || low15 == LX_SETC_GEU) {
    unsigned c = (low15 == LX_SETC_EQ) ? 0 : (low15 == LX_SETC_NE) ? 1
              : (low15 == LX_SETC_AND) ? 2 : (low15 == LX_SETC_OR) ? 3
              : (low15 == LX_SETC_LT) ? 4 : (low15 == LX_SETC_GE) ? 5
              : (low15 == LX_SETC_LTU) ? 6 : 7;
    bool logic = (c == 2 || c == 3);
    lx_d_emit(text, size, hl, "setc.", "%s %s, %s",
              lx_d_cond_names[c], lx_d_reg_names[ls],
              lx_d_srcr(rs, rtype, logic, s1, sizeof(s1)));
    return true;
  }
  if (low7 == LX_OP_ALU_R) {
    static const char *nm[8] = { "add", "sub", "and", "or",
                                 "xor", "srl", "sra", "sll" };
    bool logic = (funct >= 2);
    const char *bn = lx_d_srcr(rs, rtype, logic, s1, sizeof(s1));
    if (shamt != 0) {
      snprintf(s2, sizeof(s2), "%s << %u", bn, shamt);
      bn = s2;
    }
    lx_d_emit(text, size, hl, nm[funct], " %s, %s, %s",
              lx_d_reg_names[rd], lx_d_reg_names[ls], bn);
    return true;
  }
  if (low7 == LX_OP_MUL) {
    unsigned sd = (w >> 27) & 31;
    if (funct == 0 || funct == 2) {
      lx_d_emit(text, size, hl, (funct == 0) ? "mul" : "mulw",
                " %s, %s, %s", lx_d_reg_names[rd],
                lx_d_reg_names[ls], lx_d_reg_names[rs]);
    } else if (funct == 6 || funct == 7) {
      lx_d_emit(text, size, hl, (funct == 6) ? "madd" : "maddw",
                " %s, %s, %s, %s", lx_d_reg_names[rd],
                lx_d_reg_names[ls], lx_d_reg_names[rs], lx_d_reg_names[sd]);
    } else {
      lx_d_emit(text, size, hl, "mul.?", " 0x%08x", w);
    }
    return true;
  }
  if (low7 == LX_OP_DIV) {
    static const char *nm[8] = { "div", "divu", "divw", "divuw",
                                 "rem", "remu", "remw", "remuw" };
    lx_d_emit(text, size, hl, nm[funct], " %s, %s, %s",
              lx_d_reg_names[rd], lx_d_reg_names[ls], lx_d_reg_names[rs]);
    return true;
  }
  if (low7 == 0x67) {
    static const char *nm[8] = { "bxs", "bxu", "bic", "bis",
                                 "ctz", "clz", "bcnt", "rev" };
    unsigned imms = (w >> 26) & 0x3f;
    unsigned imml = (w >> 20) & 0x3f;
    lx_d_emit(text, size, hl, nm[funct], " %s, %s, %u, %u",
              lx_d_reg_names[rd], lx_d_reg_names[ls], imms, imml + 1);
    return true;
  }
  if (low7 == LX_OP_ALU_I) {
    static const char *nm[8] = { "addi", "subi", "andi", "ori",
                                 "xori", "srli", "srai", "slli" };
    Bit64u imm = (w >> 20) & 0xfff;
    lx_d_emit(text, size, hl, nm[funct], " %s, %s, 0x%llx",
              lx_d_reg_names[rd], lx_d_reg_names[ls],
              (unsigned long long)imm);
    return true;
  }
  if (low7 == 0x25 || low7 == 0x35) {
    static const char *nm[8] = { "add", "sub", "and", "or",
                                 "xor", "srl", "sra", "sll" };
    char mn[16];
    snprintf(mn, sizeof(mn), "%s%s", nm[funct],
             (low7 == 0x35) ? "iw" : "w");
    if (low7 == 0x35) {
      Bit64u imm = (w >> 20) & 0xfff;
      lx_d_emit(text, size, hl, mn, " %s, %s, 0x%llx",
                lx_d_reg_names[rd], lx_d_reg_names[ls],
                (unsigned long long)imm);
    } else {
      bool logic = (funct >= 2);
      const char *bn = lx_d_srcr(rs, rtype, logic, s1, sizeof(s1));
      if (shamt != 0) {
        snprintf(s2, sizeof(s2), "%s << %u", bn, shamt);
        bn = s2;
      }
      lx_d_emit(text, size, hl, mn, " %s, %s, %s",
                lx_d_reg_names[rd], lx_d_reg_names[ls], bn);
    }
    return true;
  }
  if (low7 == LX_OP_LOAD_R) {
    static const char *nm[7] = { "lb", "lh", "lw", "ld",
                                 "lbu", "lhu", "lwu" };
    const char *bn = lx_d_srcr(rs, rtype, false, s1, sizeof(s1));
    if (shamt != 0) {
      snprintf(s2, sizeof(s2), "%s << %u", bn, shamt);
      bn = s2;
    }
    lx_d_emit(text, size, hl, (funct < 7) ? nm[funct] : "ld",
              " %s, [%s + %s]", lx_d_reg_names[rd],
              lx_d_reg_names[ls], bn);
    return true;
  }
  if (low7 == LX_OP_LOAD_I || low7 == LX_OP_LOAD_U) {
    static const char *nm[8] = { "lbi", "lhi", "lwi", "ldi",
                                 "lbi.u", "lhi.u", "lwui", "ldi.u" };
    Bit64s imm = lx_sext((w >> 20) & 0xfff, 12);
    unsigned scale = (low7 == LX_OP_LOAD_U) ? 1
                     : (funct & 3) == 1 ? 2
                     : (funct & 3) == 2 ? 4 : (funct & 3) == 3 ? 8 : 1;
    lx_d_emit(text, size, hl, nm[funct & 7], " %s, [%s + %lld]",
              lx_d_reg_names[rd], lx_d_reg_names[ls],
              (long long)(imm * scale));
    return true;
  }
  if (low15 == LX_ST_SB || low15 == LX_ST_SH || low15 == LX_ST_SW ||
      low15 == LX_ST_SD || low15 == LX_ST_SHU || low15 == LX_ST_SWU ||
      low15 == LX_ST_SDU) {
    const char *nm = (low15 == LX_ST_SB) ? "sb"
                   : (low15 == LX_ST_SH) ? "sh"
                   : (low15 == LX_ST_SW) ? "sw"
                   : (low15 == LX_ST_SD) ? "sd"
                   : (low15 == LX_ST_SHU) ? "sh.u"
                   : (low15 == LX_ST_SWU) ? "sw.u" : "sd.u";
    unsigned src_d = (w >> 27) & 31;
    unsigned ishift = (low15 >= LX_ST_SHU) ? 0
                      : low15 == LX_ST_SH ? 1
                      : low15 == LX_ST_SW ? 2
                      : low15 == LX_ST_SD ? 3 : 0;
    const char *bn = lx_d_srcr(rs, rtype, false, s1, sizeof(s1));
    if (ishift != 0) {
      snprintf(s2, sizeof(s2), "%s << %u", bn, ishift);
      bn = s2;
    }
    lx_d_emit(text, size, hl, nm, " %s, [%s + %s]",
              lx_d_reg_names[src_d], lx_d_reg_names[ls], bn);
    return true;
  }
  if (low7 == LX_OP_STORE_I) {
    static const char *nm[8] = { "sbi", "shi", "swi", "sdi",
                                 "sdi", "shi.u", "swi.u", "sdi.u" };
    Bit64s imm = (Bit64s)((w >> 25) & 0x7f) |
                 ((Bit64s)((w >> 7) & 0x1f) << 7);
    imm = lx_sext((Bit64u)imm, 12);
    unsigned scale = funct == 3 ? 8 : funct == 2 ? 4 : funct == 1 ? 2 : 1;
    if (funct == 5 || funct == 6 || funct == 7) scale = 1;
    lx_d_emit(text, size, hl, nm[funct & 7], " %s, [%s + %lld]",
              lx_d_reg_names[ls], lx_d_reg_names[rs],
              (long long)(imm * scale));
    return true;
  }
  return false;
}

static bool lx_d_disasm_hl6(const Bit8u *buf, bx_address pc,
                            char *text, unsigned size)
{
  Bit16u hw = (Bit16u)(buf[0] | (buf[1] << 8));
  Bit32u w = (Bit32u)buf[2] | ((Bit32u)buf[3] << 8) |
             ((Bit32u)buf[4] << 16) | ((Bit32u)buf[5] << 24);
  Bit64u raw = (Bit64u)hw | ((Bit64u)w << 16);
  unsigned low7 = w & 0x7f;
  Bit32u low12 = w & 0xfff;
  unsigned funct = (w >> 12) & 7;
  unsigned rd = (w >> 7) & 31;
  unsigned ls = (w >> 15) & 31;
  unsigned rs = (w >> 20) & 31;
  char s1[40], s2[40];

  {
    const Bit64u cas_mask = (BX_CONST64(0x7) << 28) |
                            (BX_CONST64(0x7) << 20) |
                            (BX_CONST64(0xf) << 16) |
                            (BX_CONST64(0xf) << 12) |
                            (BX_CONST64(1) << 11) |
                            (BX_CONST64(3) << 4) |
                            BX_CONST64(0xf);
    if ((raw & cas_mask) == ((BX_CONST64(6) << 28) |
                             (BX_CONST64(0xb) << 16) | 0xe)) {
      unsigned sz = (unsigned)((raw >> 44) & 0xf);
      if (sz <= 3) {
        static const char *nm[4] = { "casb", "cash", "casw", "casd" };
        unsigned sl = (unsigned)((raw >> 31) & 31);
        unsigned sr = (unsigned)((raw >> 36) & 31);
        unsigned sd = (unsigned)((raw >> 6) & 31);
        unsigned dd = (unsigned)((raw >> 23) & 31);
        lx_d_emit(text, size, false, "hl.", "%s %s, [%s], %s, %s",
                  nm[sz], lx_d_reg_names[dd], lx_d_reg_names[sl],
                  lx_d_reg_names[sr], lx_d_reg_names[sd]);
        return true;
      }
    }
  }

  if ((raw & BX_CONST64(0x0000FFFF0000707F07FF)) ==
          BX_CONST64(0x00000000003009001E) ||
      (raw & BX_CONST64(0x0000FFFF0000707F07FF)) ==
          BX_CONST64(0x00000000002009001E) ||
      (raw & BX_CONST64(0x0000FFFF0000707F07FF)) ==
          BX_CONST64(0x00000000006009001E)) {
    Bit64u lm = raw & BX_CONST64(0x0000FFFF0000707F07FF);
    unsigned d0 = (unsigned)((raw >> 23) & 31);
    unsigned d1 = (unsigned)((raw >> 11) & 31);
    unsigned base = (unsigned)((raw >> 31) & 31);
    unsigned idx = (unsigned)((raw >> 36) & 31);
    unsigned rtype = (unsigned)((raw >> 41) & 3);
    unsigned shamt = (unsigned)((raw >> 43) & 31);
    const char *nm = (lm == BX_CONST64(0x00000000003009001E)) ? "ldp"
                   : (lm == BX_CONST64(0x00000000002009001E)) ? "lwp" : "lwup";
    const char *bn = lx_d_srcr(idx, rtype, false, s1, sizeof(s1));
    if (shamt != 0) {
      snprintf(s2, sizeof(s2), "%s << %u", bn, shamt);
      bn = s2;
    }
    lx_d_emit(text, size, false, nm, " %s, %s, [%s + %s]",
              lx_d_reg_names[d0], lx_d_reg_names[d1],
              lx_d_reg_names[base], bn);
    return true;
  }
  {
    Bit64u sm = raw & BX_CONST64(0x0000FFFF00007FFFF83F);
    if (sm == BX_CONST64(0x00000000002049001E) ||
        sm == BX_CONST64(0x00000000006049001E) ||
        sm == BX_CONST64(0x00000000003049001E) ||
        sm == BX_CONST64(0x00000000007049001E)) {
      unsigned sd = (unsigned)((raw >> 43) & 31);
      unsigned sd1 = (unsigned)((raw >> 6) & 31);
      unsigned base = (unsigned)((raw >> 31) & 31);
      unsigned idx = (unsigned)((raw >> 36) & 31);
      unsigned rtype = (unsigned)((raw >> 41) & 3);
      unsigned shamt = (unsigned)((raw >> 43) & 31);
      const char *nm = (sm == BX_CONST64(0x00000000003049001E) ||
                        sm == BX_CONST64(0x00000000007049001E)) ? "sdp" : "swp";
      if (sm == BX_CONST64(0x00000000006049001E) ||
          sm == BX_CONST64(0x00000000007049001E)) {
        snprintf(s1, sizeof(s1), "%s.u", nm);
      } else {
        snprintf(s1, sizeof(s1), "%s", nm);
      }
      const char *bn = lx_d_srcr(idx, rtype, false, s2, sizeof(s2));
      lx_d_emit(text, size, false, s1, " %s, %s, [%s + %s << %u]",
                lx_d_reg_names[sd], lx_d_reg_names[sd1],
                lx_d_reg_names[base], bn, shamt);
      return true;
    }
  }
  {
    // HL single loads: lb/lh/lw/ld/lbu/lhu/lwu, plain or pre/post writeback.
    unsigned code = (unsigned)((raw >> 28) & 7);
    unsigned sub = (unsigned)((raw >> 20) & 7);
    unsigned tail = (unsigned)(raw & 0x3f);
    if (code <= 6 && (sub == 1 || sub == 2) &&
        (tail == 0x0e || tail == 0x2e || tail == 0x3e)) {
      static const char *nm[7] = { "lb", "lh", "lw", "ld",
                                   "lbu", "lhu", "lwu" };
      bool wb = (tail != 0x0e);
      unsigned d0 = wb ? (unsigned)((raw >> 23) & 31) : rd;
      unsigned d1 = wb ? (unsigned)((raw >> 11) & 31) : 0;
      unsigned base = ls;
      Bit64s simm = wb
          ? (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 6) & 0x1f, 5)) << 12) |
                     ((raw >> 36) & 0xfff))
          : (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 6) & 0x3ff, 10)) << 12) |
                     ((raw >> 36) & 0xfff));
      unsigned shift = code & 3;
      Bit64u off = ((Bit64u) simm << ((sub == 2) ? 0 : shift));
      char mn[24];
      snprintf(mn, sizeof(mn), "hl.%s%s", nm[code],
               (tail == 0x2e) ? ".pr" : (tail == 0x3e) ? ".po" : "");
      if (wb) {
        lx_d_emit(text, size, false, mn, " %s, %s, [%s + 0x%llx]",
                  lx_d_reg_names[d0], lx_d_reg_names[d1],
                  lx_d_reg_names[base], (unsigned long long)off);
      } else {
        lx_d_emit(text, size, false, mn, " %s, [%s + 0x%llx]",
                  lx_d_reg_names[d0], lx_d_reg_names[base],
                  (unsigned long long)off);
      }
      return true;
    }
  }
  if (low7 == LX_OP_STORE_I && ((hw >> 4) & 3) >= 2) {
    // HL store immediate with pre/post-index writeback.
    unsigned form = (hw >> 4) & 3;
    unsigned wbreg = (hw >> 11) & 31;
    bool unscaled = (funct & 4) != 0;
    unsigned width = 1u << (funct & 3);
    Bit64s simm17 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 6) & 0x1f, 5)) << 12) |
                             (((raw >> 23) & 0x1f) << 7) |
                             ((raw >> 41) & 0x7f));
    Bit64u off = ((Bit64u) simm17 << (unscaled ? 0 : (funct & 3)));
    const char *nm = (width == 1) ? "sbi" : (width == 2) ? "shi"
                   : (width == 4) ? "swi" : "sdi";
    char mn[32];
    snprintf(mn, sizeof(mn), "hl.%s%s.%s", nm, unscaled ? ".u" : "",
             (form == 2) ? "pre" : "post");
    lx_d_emit(text, size, false, mn, " %s, [%s + 0x%llx], %s",
              lx_d_reg_names[ls], lx_d_reg_names[rs],
              (unsigned long long)off, lx_d_reg_names[wbreg]);
    return true;
  }
  if (((raw >> 16) & 0xf) == 0x9) {
    unsigned code = (unsigned)((raw >> 28) & 7);
    unsigned sub = (unsigned)((raw >> 20) & 7);
    if ((sub == 1 || sub == 2) && code <= 6 && (raw & 0x3f) == 0x1e) {
      static const char *nm[7] = { "lbip", "lhip", "lwip", "ldip",
                                   "lbuip", "lhuip", "lwuip" };
      unsigned d0 = (unsigned)((raw >> 23) & 31);
      unsigned d1 = (unsigned)((raw >> 11) & 31);
      unsigned base = (unsigned)((raw >> 31) & 31);
      Bit64s simm17 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 6) & 0x1f, 5)) << 12) |
                               ((raw >> 36) & 0xfff));
      lx_d_emit(text, size, false, nm[code],
                " %s, %s, [%s + %lld]", lx_d_reg_names[d0],
                lx_d_reg_names[d1], lx_d_reg_names[base],
                (long long)(Bit64s)((Bit64u) simm17 << ((sub == 2) ? 0 : (code & 3))));
      return true;
    }
    if (sub == 5 && code <= 7 && (raw & 0x3f) == 0x1e) {
      static const char *nm[8] = { "sbip", "ship", "swip", "sdip",
                                   "sbip.u", "ship.u", "swip.u", "sdip.u" };
      unsigned sd = (unsigned)((raw >> 31) & 31);
      unsigned sd1 = (unsigned)((raw >> 6) & 31);
      unsigned base = (unsigned)((raw >> 36) & 31);
      Bit64s simm17 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 11) & 0x1f, 5)) << 12) |
                               (((raw >> 23) & 31) << 7) |
                               ((raw >> 41) & 0x7f));
      lx_d_emit(text, size, false, nm[code],
                " %s, %s, [%s + %lld]", lx_d_reg_names[sd],
                lx_d_reg_names[sd1], lx_d_reg_names[base],
                (long long)(Bit64s)((Bit64u) simm17 << ((code & 4) ? 0 : (code & 3))));
      return true;
    }
  }
  if (low7 == LX_OP_BSTART) {
    unsigned grp = (w >> 8) & 0xf;
    unsigned b4 = (w >> 4) & 0xf;
    if (grp == 0 && funct == 1 && b4 == 8) {
      lx_d_emit(text, size, false, "hl.bstart.sys", "");
      return true;
    }
    if ((grp == 0 || grp == 1) && funct >= 1 && funct <= 4) {
      static const char *nm[5] = { "hl.bstart.?", "hl.bstart.fall",
                                   "hl.bstart.direct", "hl.bstart.cond",
                                   "hl.bstart.call" };
      Bit64s simm29 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 4) & 0xfff, 12)) << 17) |
                                ((raw >> 31) & 0x1ffff));
      lx_d_emit(text, size, false, nm[funct], " 0x%llx",
                (unsigned long long)(pc + (Bit64u)(simm29 * 2)));
      return true;
    }
    lx_d_emit(text, size, false, "hl.bstart.?", " 0x%08x", w);
    return true;
  }
  if (low7 == 0x17) {
    Bit64u imm32 = (((raw >> 4) & 0xfff) << 20) | ((raw >> 28) & 0xfffff);
    lx_d_emit(text, size, false, "hl.lui", " %s, 0x%llx",
              lx_d_reg_names[rd], (unsigned long long)(imm32 << 32));
    return true;
  }
  if (low7 == 0x3b) {
    unsigned idx = (unsigned)((raw >> 36) & 0xfff);
    const char *suf = lx_d_ssr_suffix(idx, s1, sizeof(s1));
    if (funct == 0) {
      lx_d_emit(text, size, false, "hl.ssrget", " %s, 0x%x%s",
                lx_d_reg_names[rd], idx, suf);
    } else if (funct == 1) {
      lx_d_emit(text, size, false, "hl.ssrset", " 0x%x%s, %s",
                idx, suf, lx_d_reg_names[ls]);
    } else {
      lx_d_emit(text, size, false, "hl.ssr.?", " 0x%08x", w);
    }
    return true;
  }
  if (low7 == 0x15 || low7 == 0x35) {
    static const char *nm[5] = { "addi", "subi", "andi", "ori", "xori" };
    Bit64u uimm24 = (((raw >> 4) & 0xfff) << 12) | ((raw >> 36) & 0xfff);
    Bit64s simm24 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 4) & 0xfff, 12)) << 12) |
                             ((raw >> 36) & 0xfff));
    char mn[24];
    if (funct < 5) {
      snprintf(mn, sizeof(mn), "hl.%s%s", nm[funct],
               (low7 == 0x35) ? "w" : "");
      lx_d_emit(text, size, false, mn, " %s, %s, 0x%llx",
                lx_d_reg_names[rd], lx_d_reg_names[ls],
                (unsigned long long)((funct <= 1) ? uimm24 : (Bit64u)simm24));
      return true;
    }
  }
  if (low7 == 0x55) {
    unsigned c = funct & 7;
    Bit64u b = (c == 6 || c == 7)
                 ? ((((raw >> 4) & 0xfff) << 12) | ((raw >> 36) & 0xfff))
                 : (Bit64u)((Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 4) & 0xfff, 12)) << 12) |
                                     ((raw >> 36) & 0xfff)));
    lx_d_emit(text, size, false, "hl.cmp.", "%si %s, %s, 0x%llx",
              lx_d_cond_names[c], lx_d_reg_names[rd], lx_d_reg_names[ls],
              (unsigned long long)b);
    return true;
  }
  if (low7 == LX_OP_MUL || low7 == LX_OP_DIV) {
    static const char *dvn[8] = { "div", "divu", "divw", "divuw",
                                  "rem", "remu", "remw", "remuw" };
    unsigned rd1 = (unsigned)((raw >> 11) & 31);
    if (low7 == LX_OP_MUL) {
      lx_d_emit(text, size, false, "hl.mul", " %s, %s, %s, %s",
                lx_d_reg_names[rd], lx_d_reg_names[rd1],
                lx_d_reg_names[ls], lx_d_reg_names[rs]);
    } else {
      lx_d_emit(text, size, false, "hl.", "%s %s, %s, %s, %s",
                dvn[funct], lx_d_reg_names[rd], lx_d_reg_names[rd1],
                lx_d_reg_names[ls], lx_d_reg_names[rs]);
    }
    return true;
  }
  if (low7 == LX_OP_PCR_L) {
    static const char *nm[7] = { "lb.pcr", "lh.pcr", "lw.pcr", "ld.pcr",
                                 "lbu.pcr", "lhu.pcr", "lwu.pcr" };
    Bit64s simm29 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 4) & 0xfff, 12)) << 17) |
                             ((raw >> 31) & 0x1ffff));
    lx_d_emit(text, size, false, "hl.", "%s %s, 0x%llx",
              (funct < 7) ? nm[funct] : "ld.pcr", lx_d_reg_names[rd],
              (unsigned long long)(pc + (Bit64u)simm29));
    return true;
  }
  if (low7 == LX_OP_PCR_S) {
    static const char *nm[4] = { "sb.pcr", "sh.pcr", "sw.pcr", "sd.pcr" };
    Bit64s simm29 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 4) & 0xfff, 12)) << 17) |
                             (((raw >> 23) & 31) << 12) |
                             ((raw >> 36) & 0xfff));
    lx_d_emit(text, size, false, "hl.", "%s %s, 0x%llx",
              (funct < 4) ? nm[funct] : "sd.pcr", lx_d_reg_names[ls],
              (unsigned long long)(pc + (Bit64u)simm29));
    return true;
  }
  if (low12 == 0x507) {
    Bit64u imm32 = (((raw >> 4) & 0xfff) << 20) | ((raw >> 28) & 0xfffff);
    lx_d_emit(text, size, false, "hl.setret", " 0x%llx",
              (unsigned long long)(pc + (imm32 << 1)));
    return true;
  }
  if (low7 == LX_OP_ADDTPC) {
    Bit64u imm32 = (((raw >> 4) & 0xfff) << 20) | ((raw >> 28) & 0xfffff);
    lx_d_emit(text, size, false, "hl.addtpc", " %s, 0x%llx",
              lx_d_reg_names[rd],
              (unsigned long long)(pc + (Bit64u)((Bit64s)(Bit32s)imm32 << 12)));
    return true;
  }
  if ((raw & BX_CONST64(0x0000FFFF0000707F07FF)) ==
      BX_CONST64(0x00000000003009001E)) {
    return true;
  }
  // Scalar instructions in HL form: reuse the 32-bit decoder with the
  // main part at pc+2 (the executor does the same fall-through).
  return lx_d_disasm32(w, pc, text, size, true);
}

class bx_isa_linx_c : public bx_isa_templ_c<bx_isa_linx_c> {
  template <class> friend class bx_isa_templ_c;
public:
  bx_isa_linx_c(bx_machine_c *machine): bx_isa_templ_c<bx_isa_linx_c>(machine) {
    for (unsigned i = 0; i < 32; i++) x[i] = 0;
    for (unsigned i = 0; i < 4096; i++) ssr[i] = 0;
    pc = 0;
    bstart_target = 0;
    fused_icall_target = 0;
    fused_icall_valid = false;
    flags = 0;
    cur_brtype = LX_BR_NONE;
    cur_brtarget = 0;
    cur_block_pc = 0;
    cur_ilen = 4;
    tgt_modified = false;
    ra_set = false;
    tmpl_active = false;
    tmpl_pc = 0;
    tmpl_kind = 0;
    tmpl_dst = tmpl_src = tmpl_value = tmpl_remaining = 0;
    brk_ptr = 0;
    heap_base = 0;
    heap_computed = false;
    exit_code = 0;
    syscall_count = 0;
    last_syscall_valid = false;
    last_syscall_pc = 0;
    last_syscall_nr = 0;
    last_syscall_ret = 0;
    last_syscall_handled = false;
    for (unsigned i = 0; i < 6; i++) last_syscall_args[i] = 0;
    dbg_stop_on_trap = false;
    dbg_stop_on_syscall = false;
    dbg_stop_on_irq = false;
    dbg_event_pending = false;
    dbg_event_reason = "event";
    dbg_ssr_valid = false;
    dbg_ssr_is_write = false;
    dbg_ssr_idx = 0;
    dbg_ssr_val = 0;
    dbg_ssr_pc = 0;
    dbg_ssr_watch_valid = false;
    dbg_ssr_watch_idx = 0;
    dbg_ssr_watch_mode = 1;
    dbg_trap_filter = 0;
    trap_hist_count = 0;
    trap_hist_next = 0;
    for (unsigned i = 0; i < 8; i++) {
      trap_hist_pc[i] = trap_hist_tpc[i] = trap_hist_arg0[i] = 0;
      trap_hist_num[i] = 0;
      trap_hist_trapno[i] = 0;
      trap_hist_cstate[i] = 0;
    }
    unknown_logged = 0;
    trace_count = 0;
    text_watch_count = 0;
    trap_dump_count = 0;
    reg15_watch = 0;
    mmu_watch = 0;
    tcr_watch = 0;
    cstate_watch = 0;
    for (unsigned i = 0; i < MMU_TLB_SZ; i++) mmu_tlb[i].valid = false;
    ctrace_fp = NULL;
    ctrace_cycle = 0;
    ctrace_start = 0;
    ctrace_max = 120000000ULL;
    mmu_dbg_count = 0;
    lowmap_count = 0;
    entry_probe_count = 0;
    mmu_fault_cause = 0;
    cur_access = 0;
    timer_cmp = 0;
    timer_armed = false;
    irq_kicked = false;
    timer_poll_div = 0;
    timer_irq_enabled = false;
    if (SIM != NULL) {
      bx_param_bool_c *p = SIM->get_param_bool("platform.linx_timer_irq");
      if (p != NULL && p->get()) timer_irq_enabled = true;
    }
    {
      const char *v = getenv("LINX_BOCHS_TIMER_IRQ");
      if (v != NULL && v[0] != '\0' && strcmp(v, "0") != 0)
        timer_irq_enabled = true;
    }
    lr_valid = false;
    lr_addr = 0;
    lr_size = 0;
    {
      const char *ct = getenv("LINX_BOCHS_CTRACE");
      if (ct != NULL && ct[0] != '\0')
        ctrace_fp = fopen(ct, "w");
      const char *cm = getenv("LINX_BOCHS_CTRACE_MAX");
      if (cm != NULL && cm[0] != '\0')
        ctrace_max = strtoull(cm, NULL, 0);
      const char *cs = getenv("LINX_BOCHS_CTRACE_START");
      if (cs != NULL && cs[0] != '\0')
        ctrace_start = strtoull(cs, NULL, 0);
    }
    commit_wb_valid = false;
    commit_wb_rd = 0;
    commit_wb_val = 0;
    reg15_save = 0;
    reg15_touched = false;
    cur_pc0 = 0;
    cur_raw = 0;
    head_commit_fell_through = false;
    ctrace_skip = false;
    cur_tb_exit = false;
    last_tb_exit = false;
    wb_valid = false;
    wb_rd = 0;
    wb_val = 0;
    mem_valid = false;
    mem_is_store = false;
    mem_addr = 0;
    mem_size = 0;
    mem_data = 0;
    memset(trace_pc, 0, sizeof(trace_pc));
    memset(trace_hw, 0, sizeof(trace_hw));
    memset(trace_len, 0, sizeof(trace_len));
    memset(trace_br, 0, sizeof(trace_br));
    memset(trace_fl, 0, sizeof(trace_fl));
    cur_insn = 0;
  }
  virtual ~bx_isa_linx_c() {}

  static const char *isa_name() { return "linxisa"; }

  const char *mmu_name() const override { return "LinxISA legacy/MME"; }
  bool mmu_translate(Bit64u vaddr, bx_mmu_access_t access,
                     Bit64u *paddr) override {
    unsigned acc = (access == BX_MMU_ACCESS_FETCH) ? 2 :
                   (access == BX_MMU_ACCESS_STORE) ? 1 : 0;
    return translate_mmu((bx_address) vaddr, acc, (bx_phy_address *) paddr,
                         false);
  }
  void mmu_flush() override { mmu_tlb_flush(); }
  bx_cache_c *mmu_tlb_cache() override { return &mmu_tlb; }

  bx_address get_ip_impl() const { return (bx_address) pc; }
  unsigned num_regs() const { return 35; }

  const char *reg_name(unsigned n) const {
    static const char *gpr[32] = {
      "zero", "sp", "a0", "a1", "a2", "a3", "a4", "a5",
      "a6", "a7", "ra", "s0", "s1", "s2", "s3", "s4",
      "s5", "s6", "s7", "s8", "x0", "x1", "x2", "x3",
      "t1", "t2", "t3", "t4", "u1", "u2", "u3", "u4"
    };
    if (n < 32) return gpr[n];
    if (n == 32) return "pc";
    if (n == 33) return "flags";
    if (n == 34) return "btarget";
    return "?";
  }

  bool get_reg(unsigned n, Bit64u *val) const {
    if (n < 32) { *val = (n != 0) ? x[n] : 0; return true; }
    if (n == 32) { *val = pc; return true; }
    if (n == 33) { *val = flags; return true; }
    if (n == 34) { *val = bstart_target; return true; }
    return false;
  }

  bool set_reg(unsigned n, Bit64u val) {
    if (n < 32) { if (n != 0) x[n] = val; return true; }
    if (n == 32) { pc = val; return true; }
    if (n == 33) { flags = val; return true; }
    if (n == 34) { bstart_target = val; return true; }
    return false;
  }

  bool translate_mmu(bx_address vaddr, unsigned acc, bx_phy_address *paddr,
                     bool side_effects) const;
  bool translate_impl(bx_address vaddr, bx_phy_address *paddr) const;
  void dump_state() const;
  bool snapshot_supported() const override { return true; }
  void snapshot_state(bx_state_visitor_c &v) override;

  // Named SSR access used by the debugger ("sreg", "set $CSTATE = ...").
  bool dbg_get_named_reg(const char *name, Bit64u *val);
  bool dbg_set_named_reg(const char *name, Bit64u val);
  // 'info linux' view: guest ABI (ACRC) syscall state.
  bool dbg_dump_linux();
  // 'trace-mem' view: last load/store of the current instruction.
  bool dbg_last_mem_access(bool *is_write, bx_address *addr,
                           unsigned *size, Bit64u *data);
  bool dbg_last_sysreg_access(char *name, unsigned name_size,
                              bool *is_write, Bit64u *val, bx_address *pc);
  // Event breakpoints: trap/syscall/interrupt.
  bool dbg_take_event_stop(const char **reason);

#if BX_DEBUGGER
  bool dbg_walk_page(bx_address vaddr);
  bool dbg_walk_tlb(bx_address vaddr);
  void dbg_dump_tlb_all();
  void dbg_dump_sysregs();
  void dbg_dump_trap_table();
  unsigned dbg_disasm(bx_address pc, const Bit8u *buf, unsigned buflen,
                      char *text, unsigned text_size);
  unsigned decode_opcode_id(bx_address pc, const Bit8u *buf, unsigned len,
                            Bit64u encoding);
#endif

private:
  Bit64u x[32];
  Bit64u pc;
  Bit64u bstart_target;         // SETC.TGT / BSTART.RET/IND target
  Bit64u fused_icall_target;    // start_icall_32: durable BARG snapshot
  bool fused_icall_valid;
  Bit64u flags;                 // bit 0: SETC condition (cpu_cond)

  // Open block state (reference model DisasContext brtype/brtarget).
  unsigned cur_brtype;
  Bit64u cur_brtarget;
  Bit64u cur_block_pc;          // head pc of the open block (env->bpc)
  unsigned cur_ilen;            // length of the executing instruction
  bool tgt_modified;            // SETC.TGT diverted the target (cpu_tgt)
  bool ra_set;                  // SETRET/fused call already wrote ra

  // LR/SC reservation (reference model linx_lr_set / linx_lr_clear).
  bool lr_valid;
  Bit64u lr_addr;
  unsigned lr_size;
  // MMU access type for the current translate (0=load 1=store 2=fetch)
  // and the resulting fault cause (linux fault syndrome, 0 = none).
  unsigned cur_access;
  mutable unsigned mmu_fault_cause;
  mutable unsigned mmu_dbg_count;
  mutable unsigned lowmap_count;
  unsigned entry_probe_count;

  // Restartable memory template state (mcopy/mset; reference model tmpl_*).
  bool tmpl_active;
  Bit64u tmpl_pc;
  unsigned tmpl_kind;           // 0 = mcopy, 1 = mset
  Bit64u tmpl_dst, tmpl_src, tmpl_value, tmpl_remaining;

  // SSR (system register) file, indexed by the 12-bit ACR index used by
  // ssrset/ssrget (reference model linx_ssr_low12).
  Bit64u ssr[4096];

  // brk heap for the guest syscall shim (managed by the machine)
  Bit64u brk_ptr;
  Bit64u heap_base;
  bool heap_computed;

  Bit64u exit_code;
  unsigned syscall_count;
  bool last_syscall_valid;
  Bit64u last_syscall_pc;
  unsigned last_syscall_nr;
  Bit64u last_syscall_args[6];
  Bit64u last_syscall_ret;
  bool last_syscall_handled;
  // Debugger event-stop knobs (set $trapstop / $syscallstop / $irqstop).
  bool dbg_stop_on_trap;
  bool dbg_stop_on_syscall;
  bool dbg_stop_on_irq;
  bool dbg_event_pending;
  const char *dbg_event_reason;
  // Last guest SSR read/write (microscope view for 'sreg').
  bool dbg_ssr_valid;
  bool dbg_ssr_is_write;
  unsigned dbg_ssr_idx;
  Bit64u dbg_ssr_val;
  Bit64u dbg_ssr_pc;
  // Stop when the guest writes this SSR index (0 = disabled).
  bool dbg_ssr_watch_valid;
  unsigned dbg_ssr_watch_idx;
  unsigned dbg_ssr_watch_mode;   // 1=write, 2=read, 3=both
  // Only stop on traps with this trapnum (0 = any trap).
  unsigned dbg_trap_filter;

  void dbg_note_ssr_access(unsigned idx, Bit64u val, Bit64u at_pc, bool wr) {
    bool changed = (ssr[idx] != val);
    dbg_ssr_valid = true;
    dbg_ssr_is_write = wr;
    dbg_ssr_idx = idx;
    dbg_ssr_val = val;
    dbg_ssr_pc = at_pc;
    if (wr && dbg_ssr_watch_valid && idx == dbg_ssr_watch_idx) {
      if ((dbg_ssr_watch_mode & 1) &&
          (!(dbg_ssr_watch_mode & 4) || changed)) {
        dbg_event_pending = true;
        dbg_event_reason = "sysreg watch";
      }
    } else if (!wr && dbg_ssr_watch_valid && idx == dbg_ssr_watch_idx) {
      if (dbg_ssr_watch_mode & 2) {
        dbg_event_pending = true;
        dbg_event_reason = "sysreg watch";
      }
    }
  }
  // Ring of the most recent traps (oldest..newest via trap_hist_count).
  Bit64u trap_hist_pc[8];
  Bit64u trap_hist_tpc[8];
  Bit64u trap_hist_arg0[8];
  Bit64u trap_hist_trapno[8];
  Bit64u trap_hist_cstate[8];
  unsigned trap_hist_num[8];
  unsigned trap_hist_count;
  unsigned trap_hist_next;
  unsigned unknown_logged;
  unsigned trace_count;
  unsigned text_watch_count;
  unsigned trap_dump_count;
  unsigned reg15_watch;
  unsigned mmu_watch;
  unsigned tcr_watch;
  unsigned cstate_watch;
  // Virtual timer (SSR_TIMER_TIMECMP -> IPENDING.TIMER -> async trap 44).
  Bit64u timer_cmp;
  bool timer_armed;
  bool irq_kicked;              // CPU_INTERRUPT_HARD latch
  bool timer_irq_enabled;       // LINX_BOCHS_TIMER_IRQ opt-in
  unsigned timer_poll_div;
  bool commit_wb_valid;         // commit-time RA write snapshot
  unsigned commit_wb_rd;
  Bit64u commit_wb_val;
  Bit64u reg15_save;
  bool reg15_touched;
  Bit64u cur_pc0;
  // Commit trace (LINX_BOCHS_CTRACE=<path>): one JSON line per executed
  // instruction, matching the reference model LINX_COMMIT_TRACE format.
  FILE *ctrace_fp;
  Bit64u ctrace_cycle;
  Bit64u ctrace_start;
  Bit64u ctrace_max;
  Bit64u cur_raw;
  bool head_commit_fell_through;
  bool ctrace_skip;
  bool cur_tb_exit;             // this step ends the translation block
  bool last_tb_exit;            // previous step ended the block
  bool wb_valid;
  unsigned wb_rd;
  Bit64u wb_val;
  bool mem_valid;
  bool mem_is_store;
  Bit64u mem_addr;
  unsigned mem_size;
  Bit64u mem_data;
  Bit64u trace_pc[64];
  Bit16u trace_hw[64];
  unsigned trace_len[64];
  unsigned trace_br[64];
  Bit64u trace_fl[64];
  Bit32u cur_insn;

  void reset_backend(unsigned type);
  void step_backend();
  void step_impl();
  bool must_stop() const {
    return halted || stop_requested || bx_pc_system.kill_bochs_request;
  }

  // ---- register model -------------------------------------------------
  // push_t/push_u do not record a writeback (matching the reference model, whose
  // trans_c_* helpers call linx_push_t directly without trace_wb).
  void push_t(Bit64u v) {
    x[27] = x[26]; x[26] = x[25]; x[25] = x[24]; x[24] = v;
  }
  void push_u(Bit64u v) {
    x[31] = x[30]; x[30] = x[29]; x[29] = x[28]; x[28] = v;
  }
  // Dynamic SSR reads (reference model linx_ssr_read): SSR_TIME and the manager
  // bank's TIMER_TIME report the virtual clock in nanoseconds; SSR_CYCLE
  // reports the dynamic instruction counter.  extract_entropy() reads
  // TIMER_TIME 32 times, so a static zero starves the RNG.
  Bit64u ssr_read_val(unsigned idx) const {
    if (idx == LX_SSR_TIME || idx == LX_SSR_TIMER_TIME)
      return (Bit64u) bx_pc_system.time_usec() * 1000;
    if (idx == LX_SSR_CYCLE)
      return ctrace_cycle;
    return ssr[idx];
  }

  // ---- virtual timer and asynchronous interrupts -----------------------
  // Reference model: a TIMER_TIMECMP write arms a one-shot virtual-ns timer;
  // expiry sets IPENDING.TIMER (bit 1); the CPU takes trapnum 44 (E=0) at an
  // instruction boundary when the target ACR allows it; EOIEI clears the
  // pending bit.  Bochs' time_usec advances with executed instructions at
  // the configured IPS, so the guest clock stays deterministic.
  void timer_poll() {
    if (!timer_armed) return;
    if ((Bit64u) bx_pc_system.time_usec() * 1000 >= timer_cmp) {
      timer_armed = false;
      ssr[LX_SSR_IPENDING] |= (BX_CONST64(1) << LX_IRQ_TIMER0);
      irq_kicked = true;          // reference model linx_irq_kick_if_allowed
      if (machine_ != NULL)
        machine_->debug_irq_record("timer", LX_IRQ_TIMER0, 0, true);
      static unsigned fire_logged = 0;
      if (fire_logged < 8) {
        fire_logged++;
        BX_INFO(("LinxISA timer fire #%u now=%llu cmp=%llu cyc=%llu",
                 fire_logged,
                 (unsigned long long) bx_pc_system.time_usec() * 1000,
                 (unsigned long long) timer_cmp,
                 (unsigned long long) ctrace_cycle));
      }
    }
  }
  void ssr_wrote(unsigned idx) {
    if (idx == LX_SSR_TIMER_TIMECMP) {
      timer_cmp = ssr[idx];
      timer_armed = (timer_cmp != 0);
      if (timer_cmp == 0) {
        ssr[LX_SSR_IPENDING] &= ~(BX_CONST64(1) << LX_IRQ_TIMER0);
        if (machine_ != NULL)
          machine_->debug_irq_record("timer", LX_IRQ_TIMER0, 0, false);
      }
      static unsigned cmp_logged = 0;
      if (cmp_logged < 8) {
        cmp_logged++;
        BX_INFO(("LinxISA TIMECMP #%u <- 0x" FMT_LL "x now=%llu pc=0x"
                 FMT_LL "x cyc=%llu", cmp_logged, timer_cmp,
                 (unsigned long long) bx_pc_system.time_usec() * 1000,
                 cur_pc0, (unsigned long long) ctrace_cycle));
      }
    } else if (idx == LX_SSR_EOIEI) {
      unsigned irq = (unsigned)(ssr[idx] & 0xFFFF);   // INTID_MASK
      if (irq < 64) ssr[LX_SSR_IPENDING] &= ~(BX_CONST64(1) << irq);
      // reference model: re-kick while other sources remain pending.
      if (ssr[LX_SSR_IPENDING] != 0)
        irq_kicked = true;
    }
  }
  bool deliver_irq() {
    if (!irq_kicked) return false;
    dbg_event_pending = dbg_stop_on_irq || dbg_event_pending;
    if (dbg_stop_on_irq) dbg_event_reason = "interrupt";
    Bit64u ip = ssr[LX_SSR_IPENDING];
    if (ip == 0) return false;
    Bit64u evbase = ssr[LX_SSR_EVBASE];
    if (evbase == 0) return false;
    Bit64u cs = ssr[LX_SSR_CSTATE];
    unsigned src_acr = (unsigned)(cs & 0xF);
    // reference model linx_irq_allowed(env, 1): a more privileged ring preempts
    // unconditionally, otherwise CSTATE.I gates delivery.
    if (!(src_acr > 1 || (cs & BX_CONST64(0x10)))) return false;
    unsigned irq = 0;
    while (irq < 63 && ((ip >> irq) & 1) == 0) irq++;
    Bit64u resume_pc = pc;
    Bit64u resume_bpc =
        (cur_brtype != LX_BR_NONE) ? cur_block_pc : resume_pc;
    ssr[LX_SSR_ECSTATE] = cs | LX_ECSTATE_BI_BIT;
    ssr[LX_SSR_EBPC] = resume_bpc;
    ssr[LX_SSR_EBPCN] = resume_pc;
    ssr[LX_SSR_ETPC] = resume_pc;
    for (unsigned i = 0; i < 4; i++) {
      ssr[LX_SSR_BARG_TQ0 + i] = x[24 + i];
      ssr[LX_SSR_BARG_UQ0 + i] = x[28 + i];
    }
    ssr[LX_SSR_EBARG] = (Bit64u)(cur_brtype & 0x1f) << 32;
    ssr[LX_SSR_TRAPNO] = LX_TRAPNO_ARGV_BIT |
                         (Bit64u)(LX_TRAPNUM_INTERRUPT & 0x3F);
    ssr[LX_SSR_TRAPARG0] = irq;
    {
      unsigned hi = trap_hist_next & 7;
      trap_hist_pc[hi] = resume_pc;
      trap_hist_tpc[hi] = resume_pc;
      trap_hist_arg0[hi] = irq;
      trap_hist_num[hi] = LX_TRAPNUM_INTERRUPT;
      trap_hist_trapno[hi] = ssr[LX_SSR_TRAPNO];
      trap_hist_cstate[hi] = ssr[LX_SSR_CSTATE];
      trap_hist_next++;
      if (trap_hist_count < 8) trap_hist_count++;
    }
    if (src_acr == 2) {
      Bit64u user_tp = ssr[LX_SSR_TP];
      ssr[LX_SSR_TP] = ssr[LX_SSR_ETEMP];
      ssr[LX_SSR_ETEMP0] = user_tp;
    } else {
      ssr[LX_SSR_ETEMP] = x[21];
      x[21] = 0;
    }
    cs &= ~(BX_CONST64(0x10) | BX_CONST64(0xF));
    cs |= 1;
    ssr[LX_SSR_CSTATE] = cs;
    cur_brtype = LX_BR_NONE;
    tgt_modified = false;
    ra_set = false;
    fused_icall_valid = false;
    mmu_fault_cause = 0;
    tmpl_active = false;
    pc = evbase;
    irq_kicked = false;           // reference model cpu_reset_interrupt
    {
      static unsigned irq_logged = 0;
      if (irq_logged < 16) {
        irq_logged++;
        BX_INFO(("LinxISA irq #%u: irq=%u src_acr=%u cyc=%llu resume=0x"
                 FMT_LL "x ipending=0x" FMT_LL "x",
                 irq_logged, irq, src_acr,
                 (unsigned long long) ctrace_cycle, resume_pc, ip));
      }
    }
    return true;
  }
  // the reference model's AMO helpers (linx_lr_*/sc_*/swap*/ld_*_add/cas*) do not call
  // linx_trace_mem: atomic rows carry no mem fields in the commit trace.
  void amo_clear_mem() {
    mem_valid = false; mem_is_store = false;
    mem_addr = 0; mem_size = 0; mem_data = 0;
  }
  void set_dest(unsigned d, Bit64u v) {
    if (d == 0) return;
    if (d == 31) { push_t(v); }
    else if (d == 30) { push_u(v); }
    else if (d < 32) x[d] = v;
    else return;
    if (d == 15 && reg15_watch < 24) {
      BX_INFO(("LinxISA: s5 <- 0x" FMT_LL "x at pc=0x" FMT_LL "x (#%u)",
               v, cur_pc0, ++reg15_watch));
    }
    if (d == 15) reg15_touched = true;
    wb_valid = true; wb_rd = d; wb_val = v;
  }

  // ---- block engine ----------------------------------------------------
  void open_block(unsigned brtype, Bit64u target) {
    cur_brtype = brtype;
    cur_brtarget = target;
    cur_block_pc = cur_pc0;
    tgt_modified = false;
    ra_set = false;
    fused_icall_valid = false;
    flags &= ~BX_CONST64(1);
    for (unsigned i = 24; i < 32; i++) x[i] = 0;
  }
  void open_block_preserve(unsigned brtype, Bit64u target) {
    cur_brtype = brtype;
    cur_brtarget = target;
    cur_block_pc = cur_pc0;
    tgt_modified = false;
    ra_set = false;
    fused_icall_valid = false;
    flags &= ~BX_CONST64(1);
  }

  // ---- header dispatch (reference model linx_begin_header_target) ---------
  // Shared header open with the Linux-specific special cases:
  //  - in-body FALL header followed by B.CATR: annotation pair, the
  //    current block continues (pending branch must not commit before
  //    the annotated memory side effect);
  //  - in-body FALL header followed by a scalar load/store: uaccess
  //    internal fixup header - a new block opens at the header with the
  //    scalar T/U queues preserved so exception delivery reports this
  //    header as BPC (the exception-table fixup key);
  //  - any header inside an open CALL/ICALL prelude before the recorded
  //    SETRET continuation keeps translating through the marker.
  static bool is_scalar_mem_low7(Bit32u low7) {
    // ld/lw/lwu/lb/lbu/lhu (0x09), l*i (0x19), l*_u (0x29), *_pcr (0x39),
    // sb/sw/sd (0x49), s*i (0x59), s*_pcr (0x69).
    return low7 == 0x09 || low7 == 0x19 || low7 == 0x29 ||
           low7 == 0x39 || low7 == 0x49 || low7 == 0x59 || low7 == 0x69;
  }
  // Fault-free next-instruction peek (reference model linx_try_fetch_code_insn
  // without the trap delivery): returns false when the fetch fails.
  bool peek_next_insn(Bit64u addr, Bit32u *w4, unsigned *nlen) {
    Bit8u buf[4];
    bx_phy_address pa;
    if (!translate_mmu((bx_address) addr, 2, &pa, false)) return false;
    if (machine_ == NULL || !machine_->read_phys(pa, 2, buf)) return false;
    Bit16u h = (Bit16u)(buf[0] | (buf[1] << 8));
    unsigned l = ((h & 1) == 0) ? (((h & 0xf) == 0xe) ? 6 : 2)
                                : (((h & 0xf) == 0xf) ? 8 : 4);
    if (l != 4) {
      *w4 = 0;
      *nlen = l;
      return true;
    }
    if (!machine_->read_phys(pa, 4, buf)) return false;
    *w4 = (Bit32u) buf[0] | ((Bit32u) buf[1] << 8) |
          ((Bit32u) buf[2] << 16) | ((Bit32u) buf[3] << 24);
    *nlen = 4;
    return true;
  }
  void begin_header(Bit64u pc0, unsigned ilen, unsigned bt, Bit64u target) {
    if (cur_brtype == LX_BR_NONE) {
      open_block(bt, target);
      return;
    }
    if (bt == LX_BR_FALL) {
      Bit32u nw = 0;
      unsigned nlen = 0;
      if (peek_next_insn(pc0 + ilen, &nw, &nlen)) {
        if (nlen == 4 && (nw & 0x707f) == 0x23) {
          return;                       // BSTART.STD + B.CATR annotation
        }
        // uaccess fixup header: L.BSTART.STD FALL,<lbl> (target != 0)
        // directly before the protected scalar load/store.  A plain
        // C.BSTART.STD (target == 0) is a block separator: the pending
        // block commits with its own semantics and the head only re-opens
        // a block when control falls back to it (reference model: gen_block_end).
        if (nlen == 4 && is_scalar_mem_low7(nw & 0x7f) && target != 0) {
          open_block_preserve(LX_BR_FALL, target);   // uaccess fixup header
          return;
        }
      }
    }
    if ((cur_brtype == LX_BR_CALL || cur_brtype == LX_BR_ICALL) &&
        bt != LX_BR_CALL && bt != LX_BR_ICALL &&
        ra_set && x[10] != 0 &&
        x[10] > cur_block_pc && pc0 > cur_block_pc && pc0 < x[10]) {
      return;                           // header inside a CALL prelude
    }
    if (!head_entry(pc0, ilen)) return;
    open_block(bt, target);
  }
  // Commit the open block.  Returns true when control continues at
  // fallthrough; false when the commit transferred control elsewhere.
  bool commit_block(Bit64u fallthrough) {
    unsigned bt = cur_brtype;
    bool tmod = tgt_modified;
    bool raset = ra_set;
    Bit64u target = cur_brtarget;
    cur_brtype = LX_BR_NONE;
    tgt_modified = false;
    ra_set = false;
    // Commit-time RA write (reference model gen_block_end CALL/ICALL:
    // linx_set_dest(RA, fallthrough) before commit_trace).  The write is
    // snapshotted separately because a head that both commits and opens
    // overwrites the per-instruction wb with its own writes.
    auto ra_write = [&]() {
      x[10] = fallthrough;
      wb_valid = true; wb_rd = 10; wb_val = fallthrough;
      commit_wb_valid = true; commit_wb_rd = 10; commit_wb_val = fallthrough;
    };
    switch (bt) {
      case LX_BR_NONE:
        pc = fallthrough;
        return true;
      case LX_BR_FALL:
        pc = fallthrough;
        return true;
      case LX_BR_DIRECT:
        pc = tmod ? bstart_target : target;
        return false;
      case LX_BR_COND:
        if (flags & 1) {
          pc = tmod ? bstart_target : target;
          return false;
        }
        pc = fallthrough;
        return true;
      case LX_BR_CALL:
        if (!raset) ra_write();
        pc = tmod ? bstart_target : target;
        return false;
      case LX_BR_IND:
      case LX_BR_ICALL:
        // Fused 0.58.1 ICALL commits to the durable BARG snapshot taken
        // at block open; legacy ICALL consumes the live target.
        // reference model: ICALL commit also sets RA = fallthrough when !ra_set.
        if (bt == LX_BR_ICALL && !raset) ra_write();
        pc = (bt == LX_BR_ICALL && fused_icall_valid)
               ? fused_icall_target : bstart_target;
        fused_icall_valid = false;
        return false;
      case LX_BR_RET:
        if (tmod) {
          if (flags & 1) { pc = bstart_target; return false; }
          pc = fallthrough;
          return true;
        }
        // Empty wrapper (BSTART.RET without SETC.TGT): return to ra.
        pc = x[10];
        return false;
      default:
        pc = fallthrough;
        return true;
    }
  }
  // Commit the open block before a head at pc0 executes.  Returns false
  // when the commit jumped away (the head is then skipped).  On success
  // pc is left at pc0 + ilen (the head itself executes next).
  bool head_entry(Bit64u pc0, unsigned ilen) {
    head_commit_fell_through = false;
    if (cur_brtype == LX_BR_NONE) {
      pc = pc0 + ilen;
      return true;
    }
    commit_block(pc0);
    if (pc != pc0) return false;   // jumped elsewhere
    // The head both terminates the previous block and opens its own;
    // the reference model's commit trace records this as two visits.
    head_commit_fell_through = true;
    pc = pc0 + ilen;
    return true;
  }

  // ---- synchronous trap delivery (cpu.c linx_deliver_sync_trap) -------
  // Delivers an exception through the bring-up SSRs: TRAPNO/TRAPARG0,
  // the EBARG group and ECSTATE, then dispatches to EVBASE.  Returns
  // false when no vector is installed (caller keeps the clean halt).
  bool deliver_trap(unsigned trapnum, bool argv, Bit64u arg0,
                    Bit64u tpc, Bit64u tpc_next, bool is_trap, bool bi) {
    Bit64u evbase = ssr[LX_SSR_EVBASE];
    if (dbg_stop_on_syscall && trapnum == LX_TRAPNUM_SYSCALL) {
      dbg_event_pending = true;
      dbg_event_reason = "syscall trap";
    } else if (dbg_stop_on_trap &&
               (dbg_trap_filter == 0 || trapnum == dbg_trap_filter)) {
      dbg_event_pending = true;
      dbg_event_reason = "trap";
    }
    BX_INFO(("LinxISA: trap trapnum=%u tpc=0x" FMT_LL "x next=0x" FMT_LL "x "
             "arg0=0x" FMT_LL "x bpc=0x" FMT_LL "x evbase=0x" FMT_LL "x "
             "cstate=0x" FMT_LL "x",
             trapnum, tpc, tpc_next, arg0,
             (cur_brtype != LX_BR_NONE) ? cur_block_pc : tpc, evbase,
             (Bit64u) ssr[LX_SSR_CSTATE]));
    {
      unsigned hi = trap_hist_next & 7;
      Bit64u hist_trapno = LX_TRAPNO_E_BIT |
                           (argv ? LX_TRAPNO_ARGV_BIT : 0) |
                           ((Bit64u)(mmu_fault_cause & 0xFFFFFF) << 24) |
                           (Bit64u)(trapnum & 0x3F);
      trap_hist_pc[hi] = (Bit64u) pc;
      trap_hist_tpc[hi] = tpc;
      trap_hist_arg0[hi] = arg0;
      trap_hist_num[hi] = trapnum;
      trap_hist_trapno[hi] = hist_trapno;
      trap_hist_cstate[hi] = ssr[LX_SSR_CSTATE];
      trap_hist_next++;
      if (trap_hist_count < 8) trap_hist_count++;
    }
    if (trap_dump_count < 6) {
      trap_dump_count++;
      for (unsigned i = 0; i < 32; i += 4) {
        BX_INFO(("  r%-2d=%016llx r%-2d=%016llx r%-2d=%016llx r%-2d=%016llx",
                 i, (unsigned long long) x[i],
                 i + 1, (unsigned long long) x[i + 1],
                 i + 2, (unsigned long long) x[i + 2],
                 i + 3, (unsigned long long) x[i + 3]));
      }
      BX_INFO(("  sp=0x%016llx ra=0x%016llx a0=%016llx a1=%016llx",
               (unsigned long long) x[1], (unsigned long long) x[10],
               (unsigned long long) x[2], (unsigned long long) x[3]));
      dump_state();
    }
    if (evbase == 0) return false;
    if ((Bit64u) tpc == 0) {
      static bool nullpc_dumped = false;
      if (!nullpc_dumped && machine_ != NULL) {
        nullpc_dumped = true;
        BX_INFO(("LinxISA nullpc: cycle=%llu ring:",
                 (unsigned long long) ctrace_cycle));
        unsigned rn2 = trace_count < 64 ? trace_count : 64;
        for (unsigned i = 0; i < rn2; i++) {
          unsigned idx = (trace_count - rn2 + i) % 64;
          BX_INFO(("  pc=0x" FMT_LL "x len=%u hw=0x%04x br=%u fl=%u",
                   trace_pc[idx], trace_len[idx], trace_hw[idx],
                   trace_br[idx], (unsigned) trace_fl[idx]));
        }
        dump_state();
        BX_INFO(("LinxISA nullpc: cur_pc0=0x" FMT_LL "x cur_raw=0x%010llx "
                 "bstart_target=0x" FMT_LL "x tgt_modified=%u ra_set=%u "
                 "fused_icall=%d/0x" FMT_LL "x",
                 cur_pc0, (unsigned long long) cur_raw, bstart_target,
                 tgt_modified ? 1u : 0u, ra_set ? 1u : 0u,
                 fused_icall_valid ? 1 : 0, fused_icall_target));
        fflush(NULL);
        static Bit8u logbuf[0x20000];
        if (diag_probes_enabled() &&
            diag_read_phys((bx_phy_address) BX_CONST64(0xcb0168),
                           (unsigned) sizeof logbuf, logbuf)) {
          static char all[60000];
          unsigned an = 0;
          char run[256];
          unsigned rn = 0, printed = 0;
          for (unsigned i = 0; i < sizeof logbuf && printed < 400; i++) {
            Bit8u c = logbuf[i];
            bool pr = (c >= 32 && c < 127);
            if (pr) {
              if (rn < sizeof(run) - 1) run[rn++] = (char) c;
            } else if (c == 10 && rn > 0) {
              run[rn++] = ' ';
            } else {
              if (rn >= 24) {
                if (an + rn + 2 < sizeof(all)) {
                  for (unsigned j = 0; j < rn; j++) all[an++] = run[j];
                  all[an++] = '|';
                }
                printed++;
              }
              rn = 0;
            }
          }
          all[an] = 0;
          BX_INFO(("LinxISA nullpc logbuf[%u]:", printed));
          for (unsigned off = 0; off < an; off += 400) {
            char piece[401];
            unsigned pn = (an - off > 400) ? 400 : (an - off);
            for (unsigned j = 0; j < pn; j++) piece[j] = all[off + j];
            piece[pn] = 0;
            BX_INFO(("LinxISA nullpc logbuf[%u]: %s", off, piece));
          }
          fflush(NULL);
        }
      }
    }
    Bit64u bpc = (cur_brtype != LX_BR_NONE) ? cur_block_pc : tpc;
    // TRAPNO = E | argv | cause<<24 | trapnum (cpu.c linx_trapno_make);
    // the cause is the MMU fault category consumed by the fault handler.
    ssr[LX_SSR_TRAPNO] = LX_TRAPNO_E_BIT |
                         (argv ? LX_TRAPNO_ARGV_BIT : 0) |
                         ((Bit64u)(mmu_fault_cause & 0xFFFFFF) << 24) |
                         (Bit64u)(trapnum & 0x3F);
    ssr[LX_SSR_TRAPARG0] = argv ? arg0 : 0;
    ssr[LX_SSR_EBPC] = bpc;
    ssr[LX_SSR_EBPCN] = tpc_next;
    ssr[LX_SSR_ETPC] = is_trap ? tpc_next : tpc;
    for (unsigned i = 0; i < 4; i++) {
      ssr[LX_SSR_BARG_TQ0 + i] = x[24 + i];
      ssr[LX_SSR_BARG_UQ0 + i] = x[28 + i];
    }
    ssr[LX_SSR_EBARG] = (Bit64u)(cur_brtype & 0x1f) << 32;
    Bit64u cs = ssr[LX_SSR_CSTATE];
    ssr[LX_SSR_ECSTATE] = bi ? (cs | LX_ECSTATE_BI_BIT)
                             : (cs & ~LX_ECSTATE_BI_BIT);
    // cpu.c linx_cpu_prepare_same_acr_exception_frame vs the user-origin
    // TP/ETEMP handoff:
    //  - kernel-origin traps zero x1 (reg 21) and park the interrupted
    //    value in the manager bank's ETEMP; _save_context swaps it back;
    //  - user-origin traps (ACR2) must expose the kernel thread_info via
    //    SSR_TP, keeping the user TLS pointer in ETEMP0 (entry.S
    //    from_user reads SSR_TP and stores the user sp through it).
    unsigned src_acr = (unsigned)(cs & 0xF);
    unsigned dst_acr = (src_acr == 0) ? 0u : 1u;
    if (src_acr == 2) {
      Bit64u user_tp = ssr[LX_SSR_TP];
      ssr[LX_SSR_TP] = ssr[LX_SSR_ETEMP];
      ssr[LX_SSR_ETEMP0] = user_tp;
    } else {
      ssr[LX_SSR_ETEMP] = x[21];
      x[21] = 0;
    }
    // cpu.c linx_deliver_sync_trap: interrupts off, switch to the
    // managing ring (dst ACR 0 for ACR0-origin, else ACR1).
    cs &= ~(BX_CONST64(0x10) | BX_CONST64(0xF));
    cs |= dst_acr;
    ssr[LX_SSR_CSTATE] = cs;
    cur_brtype = LX_BR_NONE;
    tgt_modified = false;
    ra_set = false;
    fused_icall_valid = false;
    mmu_fault_cause = 0;
    tmpl_active = false;
    if (trapnum == LX_TRAPNUM_SW_BREAKPOINT) {
      static int warn_trace = -1;
      if (warn_trace < 0) {
        const char *v = getenv("LINX_BOCHS_WARN_TRACE");
        warn_trace = (v != NULL && v[0] != '\0' &&
                      strcmp(v, "0") != 0) ? 1 : 0;
      }
      if (warn_trace) {
        static unsigned wn = 0;
        if (wn < 24) {
          wn++;
          BX_INFO(("LinxISA warn-in #%u tpc=0x" FMT_LL "x next=0x" FMT_LL
                   "x bpc=0x" FMT_LL "x ebpc=0x" FMT_LL "x etpc=0x" FMT_LL
                   "x ebpcn=0x" FMT_LL "x cstate=0x" FMT_LL "x",
                   wn, tpc, tpc_next, bpc,
                   (Bit64u) ssr[LX_SSR_EBPC],
                   (Bit64u) ssr[LX_SSR_ETPC],
                   (Bit64u) ssr[LX_SSR_EBPCN],
                   (Bit64u) ssr[LX_SSR_CSTATE]));
        }
      }
    }
    pc = evbase;
    return true;
  }

  // ---- memory --------------------------------------------------------
  bool rd_mem(Bit64u addr, unsigned len, Bit64u *val);
  bool wr_mem(Bit64u addr, unsigned len, Bit64u val);
  bool fetch(Bit64u addr, Bit32u *insn);
  bool fetch16(Bit64u addr, Bit16u *insn);
  bool peek_bstop(Bit64u addr);

  void halt_clean(Bit64u code) {
    if (trace_count > 0) {
      unsigned n = trace_count < 64 ? trace_count : 64;
      BX_INFO(("LinxISA: last %u instructions before halt (code=%d):", n,
               (int)(Bit64s) code));
      for (unsigned i = 0; i < n; i++) {
        unsigned idx = (trace_count - n + i) % 64;
        BX_INFO(("  pc=0x" FMT_LL "x len=%u hw=0x%04x br=%u fl=%u",
                 trace_pc[idx], trace_len[idx], trace_hw[idx],
                 trace_br[idx], (unsigned) trace_fl[idx]));
      }
    }
    exit_code = code;
    halted = true;
    bx_pc_system.kill_bochs_request = 1;
  }

  void halt_unknown(Bit64u raw, unsigned len, Bit64u at_pc) {
    if (unknown_logged < 32) {
      BX_INFO(("LinxISA: unknown instruction raw=0x%010llx len=%u at pc=0x" FMT_LL "x",
               (unsigned long long) raw, len, at_pc));
      unknown_logged++;
    }
    // Illegal instruction trap; without an EVBASE the boot cannot
    // continue and we halt.
    if (deliver_trap(LX_TRAPNUM_INSN_EXP, false, 0, at_pc, at_pc + len,
                     false, cur_brtype != LX_BR_NONE))
      return;
    halt_clean(125);
  }
  void log_noop(Bit64u raw, unsigned len, Bit64u at_pc) {
    if (unknown_logged < 32) {
      BX_INFO(("LinxISA: unimplemented (no-op) raw=0x%010llx len=%u at pc=0x" FMT_LL "x",
               (unsigned long long) raw, len, at_pc));
      unknown_logged++;
    }
  }

  void do_syscall(Bit64u pc0);
  Bit64u syscall_brk(Bit64s a0);

  // FENTRY/FEXIT register walk (reference model linx_next_fentry_reg).
  unsigned fentry_next_reg(unsigned r) const {
    r++;
    if (r > 23) r = 2;
    return r;
  }
  bool fentry_save(unsigned begin, unsigned end, Bit64u stacksize);
  bool frame_restore(unsigned begin, unsigned end, Bit64u new_sp);

  // MCOPY/MSET template step.  Returns false on memory fault.
  bool template_step(Bit64u pc0);

  // Translation cache (reference model linx_mmu_cache_*): successful legacy-walk
  // results are reused until a TLB invalidate (tlb_ia/iv/iall) or an
  // MMTBASE/MMCONFIG write.  This matches the reference model, whose walks hit the cache
  // while the kernel is mid-update on its own page tables.
  struct LxTlbE {
    Bit64u va;
    Bit64u ttbr;
    Bit64u pa;
    Bit8u acc;
    Bit8u xwr;      // bit0 X, bit1 W, bit2 R
    Bit32u blk;
    bool valid;
  };
  static const unsigned MMU_TLB_SZ = 8192;
  mutable bx_tlb_cache_c<LxTlbE, 8192> mmu_tlb;
  void mmu_tlb_flush() const {
    mmu_tlb.cache_flush();
  }
};

bool bx_isa_linx_c::translate_impl(bx_address vaddr,
                                   bx_phy_address *paddr) const
{
  if (translate_mmu(vaddr, 0, paddr, false)) return true;
  return translate_mmu(vaddr, 2, paddr, false);
}

bool bx_isa_linx_c::translate_mmu(bx_address vaddr, unsigned acc,
                                  bx_phy_address *paddr,
                                  bool side_effects) const
{
  // cpu.c linx_mmu_translate: NOMMU identity + high-half fold while the
  // MMU is off; legacy 3..5-level page-table walk (TTBR1 = MMCONFIG with
  // the enable bit, TTBR0 = MMTBASE, TCR = 0) once the kernel installs
  // its tables.
  if (side_effects) mmu_fault_cause = 0;
  Bit64u tcr = ssr[LX_SSR_TCR];
  Bit64u mmconfig = ssr[LX_SSR_TTBR1];
  bool legacy_mmu = (tcr == 0) && ((mmconfig >> 63) != 0);
  bool mme = (tcr & 1) != 0;

  if (!legacy_mmu && !mme) {
    Bit64u raw = vaddr;
    if ((raw & ~(Bit64u) 0x7fffffff) == ~(Bit64u) 0x7fffffff)
      raw &= 0x7fffffff;   // nommu_phys_addr high-half fold
    *paddr = (bx_phy_address) raw;
    return true;
  }

  // Linux fault syndrome for the current access (cpu.c
  // linx_linux_fault_syndrome): load PF=2, store=3/5, insn PF=5/perm=4.
  auto set_fault = [&](unsigned cat) {
    if (!side_effects) return;
    if (acc == 2) mmu_fault_cause = (cat == 2) ? 4 : (cat == 0) ? 0 : 5;
    else if (acc == 1) mmu_fault_cause = (cat == 0) ? 3 : 5;
    else mmu_fault_cause = (cat == 0) ? 0 : 2;
  };

  if (legacy_mmu) {
    bool qpte = ((mmconfig >> 7) & 1) != 0;
    unsigned mode = (unsigned) (mmconfig & 3);
    unsigned levels = 3u + mode;
    unsigned va_bits = qpte ? (36u + mode * 8u) : (39u + mode * 9u);
    if (qpte || levels < 3u || levels > 5u) {
      if (side_effects && mmu_dbg_count < 8) {
        BX_INFO(("LinxISA MMU: bad config tcr=0x%016llx mmconfig=0x%016llx "
                 "va=0x%016llx", tcr, mmconfig, (Bit64u) vaddr));
        mmu_dbg_count++;
      }
      set_fault(1);
      return false;
    }
    // Canonical check: bits above va_bits-1 must replicate bit va_bits-1.
    Bit64u top = (Bit64u) vaddr >> (va_bits - 1);
    if (top != 0 && top != ~(Bit64u) 0 >> (va_bits - 1)) {
      set_fault(1);
      return false;
    }
    Bit64u ttbr0 = ssr[LX_SSR_TTBR0];
    // TLB cache lookup: exact va + access type + active MMTBASE tag
    // (reference model linx_mmu_cache_lookup).
    LxTlbE &e = mmu_tlb[((vaddr >> 12) ^ ((Bit64u) acc << 20)) & (MMU_TLB_SZ - 1)];
    if (e.valid && e.va == (Bit64u) vaddr && e.acc == acc && e.ttbr == ttbr0) {
      if (side_effects) mmu_tlb.note_hit();
      bool cx = (e.xwr >> 0) & 1;
      bool cwr = (e.xwr >> 1) & 1;
      bool crd = (e.xwr >> 2) & 1;
      if ((acc == 2 && !cx) || (acc == 0 && !crd) || (acc == 1 && !cwr)) {
        set_fault(2);
        return false;
      }
      *paddr = e.pa;
      return true;
    }
    if (side_effects) mmu_tlb.note_miss();
    Bit64u table = (ttbr0 & BX_CONST64(0x000000fffffffffc)) << 10;
    for (unsigned level = 0; level < levels; level++) {
      unsigned shift = 12u + 9u * (levels - 1u - level);
      Bit64u idx = ((Bit64u) vaddr >> shift) & 0x1ff;
      Bit64u desc_addr = table + idx * 8;
      Bit8u buf[8];
      if (machine_ == NULL ||
          !machine_->read_phys((bx_phy_address) desc_addr, 8, buf)) {
        if (side_effects && mmu_dbg_count < 8) {
          BX_INFO(("LinxISA MMU: desc read fail va=0x%016llx ttbr0=0x%016llx "
                   "table=0x%016llx level=%u", vaddr, ssr[LX_SSR_TTBR0],
                   table, level));
          mmu_dbg_count++;
        }
        set_fault(1);
        return false;
      }
      Bit64u desc = 0;
      for (unsigned i = 0; i < 8; i++)
        desc |= (Bit64u) buf[i] << (8 * i);
      if (side_effects && diag_probes_enabled() &&
          (Bit64u) vaddr == BX_CONST64(0x10000001cfa50)) {
        static unsigned probe_n = 0;
        if (probe_n < 16) {
          BX_INFO(("LinxISA MMU probe va=0x" FMT_LL "x level=%u idx=%u "
                   "table=0x" FMT_LL "x desc=0x" FMT_LL "x",
                   (Bit64u) vaddr, level, (unsigned) idx,
                   (Bit64u) table, desc));
          probe_n++;
        }
      }
      if ((desc & 1) == 0) {
        if (side_effects && mmu_dbg_count < 12) {
          BX_INFO(("LinxISA MMU: not-present va=0x%016llx ttbr0=0x%016llx "
                   "level=%u desc@%llx=%016llx acc=%u",
                   vaddr, ssr[LX_SSR_TTBR0], level, desc_addr, desc, acc));
          mmu_dbg_count++;
        }
        set_fault(1);   // type0: not present
        return false;
      }
      bool leaf = (desc & 0xE) != 0;
      if (!leaf) {
        if ((desc & 0xffe) != 0) {
          set_fault(1);
          return false;
        }
        table = (desc >> 32) << 12;
        continue;
      }
      if (level == 0) {
        set_fault(1);
        return false;
      }
      Bit64u block_size = (Bit64u) 1 << shift;
      Bit64u out_base = (desc >> 32) << 12;
      if ((out_base & (block_size - 1)) != 0) {
        set_fault(1);
        return false;
      }
      bool x = (desc >> 1) & 1;
      bool wr = (desc >> 2) & 1;
      bool rd = (desc >> 3) & 1;
      // Bring-up: single privilege, the U bit (bit4) is not enforced.
      if ((acc == 2 && !x) || (acc == 0 && !rd) || (acc == 1 && !wr)) {
        set_fault(2);   // permission fault
        return false;
      }
      *paddr = (bx_phy_address) (out_base |
                                 ((Bit64u) vaddr & (block_size - 1)));
      if (side_effects && diag_probes_enabled() &&
          (Bit64u) vaddr == BX_CONST64(0x10000001cfa50)) {
        static unsigned probe2_n = 0;
        if (probe2_n < 8) {
          BX_INFO(("LinxISA MMU probe pa=0x" FMT_LL "x (desc=0x" FMT_LL
                   "x shift=%u acc=%u)", (Bit64u) *paddr, desc, shift, acc));
          probe2_n++;
        }
      }
      // Suspicious translation: a kernel/high-half VA mapping into the
      // first megabyte (where the kernel image lives) usually means the
      // wrong page-table entry was consumed.
      if (side_effects && diag_probes_enabled() &&
          (((Bit64u) vaddr >> 48) == 0xffff) && (*paddr < 0x100000) &&
          lowmap_count < 24) {
        BX_INFO(("LinxISA MMU: high->low va=0x" FMT_LL "x pa=0x" FMT_LL
                 "x level=%u desc@0x" FMT_LL "x desc=0x" FMT_LL "x "
                 "out_base=0x" FMT_LL "x shift=%u ttbr0=0x" FMT_LL
                 "x mmconfig=0x" FMT_LL "x",
                 (Bit64u) vaddr, (Bit64u) *paddr, level, desc_addr, desc,
                 out_base, shift, ssr[LX_SSR_TTBR0], ssr[LX_SSR_TTBR1]));
        lowmap_count++;
      }
      if (side_effects) {
        e.va = vaddr;
        e.ttbr = ttbr0;
        e.pa = *paddr;
        e.acc = (Bit8u) acc;
        e.xwr = (Bit8u) ((x ? 1 : 0) | (wr ? 2 : 0) | (rd ? 4 : 0));
        e.blk = (Bit32u) block_size;
        e.valid = true;
      }
      return true;
    }
    set_fault(1);
    return false;
  }

  // v0.2 TCR-based walk (MME=1): 48-bit VA, L0..L3, TTBR0/TTBR1 select.
  if (((Bit64u) vaddr >> 47) == 0) {
    // low half: TTBR0 walk would go here; not exercised by the kernel
    // bring-up path.
  }
  set_fault(1);
  return false;
}

#if BX_DEBUGGER
bool bx_isa_linx_c::dbg_walk_page(bx_address vaddr)
{
  Bit64u va = (Bit64u) vaddr;
  Bit64u tcr = ssr[LX_SSR_TCR];
  Bit64u mmconfig = ssr[LX_SSR_TTBR1];
  bool legacy_mmu = (tcr == 0) && ((mmconfig >> 63) != 0);
  bool mme = (tcr & 1) != 0;

  dbg_printf("LinxISA translation: va=0x%08x_%08x CSTATE=0x%08x_%08x\n",
             GET32H(va), GET32L(va),
             GET32H(ssr[LX_SSR_CSTATE]), GET32L(ssr[LX_SSR_CSTATE]));
  dbg_printf("  MMTBASE=0x%08x_%08x MMCONFIG=0x%08x_%08x TCR(sim)=0x%08x_%08x\n",
             GET32H(ssr[LX_SSR_MMTBASE]), GET32L(ssr[LX_SSR_MMTBASE]),
             GET32H(ssr[LX_SSR_MMCONFIG]), GET32L(ssr[LX_SSR_MMCONFIG]),
             GET32H(tcr), GET32L(tcr));

  if (!legacy_mmu && !mme) {
    Bit64u raw = va;
    if ((raw & ~(Bit64u) 0x7fffffff) == ~(Bit64u) 0x7fffffff)
      raw &= 0x7fffffff;
    dbg_printf("  MMU off: identity%s pa=0x%08x_%08x\n",
               (raw != va) ? " (high-half fold)" : "",
               GET32H(raw), GET32L(raw));
    return true;
  }
  if (!legacy_mmu) {
    dbg_printf("  v0.2 MME (TCR=0x%08x_%08x): MMTBASE/MMCONFIG walk not implemented\n",
               GET32H(tcr), GET32L(tcr));
    return false;
  }

  bool qpte = ((mmconfig >> 7) & 1) != 0;
  unsigned mode = (unsigned)(mmconfig & 3);
  unsigned levels = 3u + mode;
  unsigned va_bits = qpte ? (36u + mode * 8u) : (39u + mode * 9u);
  dbg_printf("  legacy MMU: mode=%u levels=%u va_bits=%u qpte=%u\n",
             mode, levels, va_bits, (unsigned) qpte);
  if (qpte || levels < 3u || levels > 5u) {
    dbg_printf("  unsupported legacy configuration\n");
    return false;
  }

  Bit64u top = va >> (va_bits - 1);
  if (top != 0 && top != ~(Bit64u) 0 >> (va_bits - 1)) {
    dbg_printf("  non-canonical address for va_bits=%u\n", va_bits);
    return false;
  }

  Bit64u ttbr0 = ssr[LX_SSR_TTBR0];
  Bit64u table = (ttbr0 & BX_CONST64(0x000000fffffffffc)) << 10;
  for (unsigned level = 0; level < levels; level++) {
    unsigned shift = 12u + 9u * (levels - 1u - level);
    Bit64u idx = (va >> shift) & 0x1ff;
    Bit64u desc_addr = table + idx * 8;
    Bit8u buf[8];
    if (machine_ == NULL ||
        !machine_->read_phys((bx_phy_address) desc_addr, 8, buf)) {
      dbg_printf("  L%u desc@0x%08x_%08x read error\n",
                 level, GET32H(desc_addr), GET32L(desc_addr));
      return false;
    }
    Bit64u desc = 0;
    for (unsigned i = 0; i < 8; i++) desc |= (Bit64u) buf[i] << (8 * i);
    dbg_printf("  L%u table=0x%08x_%08x idx=0x%x desc@0x%08x_%08x = 0x%08x_%08x\n",
               level, GET32H(table), GET32L(table), (unsigned) idx,
               GET32H(desc_addr), GET32L(desc_addr),
               GET32H(desc), GET32L(desc));
    if ((desc & 1) == 0) {
      dbg_printf("  not present\n");
      return false;
    }
    bool leaf = (desc & 0xE) != 0;
    if (!leaf) {
      if ((desc & 0xffe) != 0) {
        dbg_printf("  invalid table descriptor\n");
        return false;
      }
      table = (desc >> 32) << 12;
      continue;
    }
    if (level == 0) {
      dbg_printf("  invalid leaf at level 0\n");
      return false;
    }
    Bit64u block_size = (Bit64u) 1 << shift;
    Bit64u out_base = (desc >> 32) << 12;
    Bit64u pa = out_base | (va & (block_size - 1));
    dbg_printf("  leaf L%u: pa=0x%08x_%08x page_shift=%u perm=%c%c%c%c U=%u\n",
               level, GET32H(pa), GET32L(pa), shift,
               (desc & 0x2) ? 'X' : '-', (desc & 0x4) ? 'W' : '-',
               (desc & 0x8) ? 'R' : '-', (desc & 0x10) ? 'D' : '-',
               (unsigned)((desc >> 4) & 1));
    return true;
  }
  dbg_printf("  walk ended without a leaf\n");
  return false;
}

bool bx_isa_linx_c::dbg_walk_tlb(bx_address vaddr)
{
  Bit64u va = (Bit64u) vaddr;
  static const char *acc_name[3] = { "load", "store", "fetch" };

  dbg_printf("LinxISA TLB lookup: va=0x%08x_%08x\n",
             GET32H(va), GET32L(va));
  for (unsigned acc = 0; acc < 3; acc++) {
    unsigned index = (unsigned)(((va >> 12) ^ ((Bit64u) acc << 20)) &
                                (MMU_TLB_SZ - 1));
    LxTlbE &e = mmu_tlb[index];
    if (e.valid && e.va == va && e.acc == acc) {
      dbg_printf("  %s hit[%u]: pa=0x%08x_%08x blk=%u X=%u W=%u R=%u ttbr=0x%08x_%08x\n",
                 acc_name[acc], index,
                 GET32H(e.pa), GET32L(e.pa), e.blk,
                 (unsigned)(e.xwr & 1), (unsigned)((e.xwr >> 1) & 1),
                 (unsigned)((e.xwr >> 2) & 1),
                 GET32H(e.ttbr), GET32L(e.ttbr));
    } else {
      dbg_printf("  %s miss[%u]\n", acc_name[acc], index);
    }
  }
  return dbg_walk_page(vaddr);
}

void bx_isa_linx_c::dbg_dump_sysregs()
{
  dbg_printf("LinxISA system registers (pc=0x%08x_%08x flags=0x%08x_%08x):\n",
             GET32H(pc), GET32L(pc), GET32H(flags), GET32L(flags));
  for (unsigned i = 0; i < sizeof(lx_ssr_names) / sizeof(lx_ssr_names[0]); i++) {
    Bit64u v = ssr_read_val(lx_ssr_names[i].idx);
    dbg_printf("  %-13s = 0x%08x_%08x\n",
               lx_ssr_names[i].name, GET32H(v), GET32L(v));
  }
  dbg_printf("  ELPR0..3 (t1..t4) = 0x%08x_%08x 0x%08x_%08x 0x%08x_%08x 0x%08x_%08x\n",
             GET32H(x[24]), GET32L(x[24]), GET32H(x[25]), GET32L(x[25]),
             GET32H(x[26]), GET32L(x[26]), GET32H(x[27]), GET32L(x[27]));
  dbg_printf("  ELPR4..7 (u1..u4) = 0x%08x_%08x 0x%08x_%08x 0x%08x_%08x 0x%08x_%08x\n",
             GET32H(x[28]), GET32L(x[28]), GET32H(x[29]), GET32L(x[29]),
             GET32H(x[30]), GET32L(x[30]), GET32H(x[31]), GET32L(x[31]));

  Bit64u cs = ssr[LX_SSR_CSTATE];
  Bit64u ecs = ssr[LX_SSR_ECSTATE];
  Bit64u tn = ssr[LX_SSR_TRAPNO];
  Bit64u ev = ssr[LX_SSR_EVBASE];
  Bit64u mmt = ssr[LX_SSR_MMTBASE];
  Bit64u mmc = ssr[LX_SSR_MMCONFIG];
  Bit64u ip = ssr[LX_SSR_IPENDING];
  Bit64u ecfg = ssr[LX_SSR_ECONFIG];
  const char *tkind = (tn == 0) ? "none"
                     : (tn & LX_TRAPNO_E_BIT) ? "exception" : "interrupt";

  dbg_printf("  CSTATE:    %s I=%u E=%u BI=%u P=%u\n",
             lx_acr_name(cs),
             (unsigned)((cs & LX_CSTATE_I) != 0),
             (unsigned)((cs & LX_CSTATE_E) != 0),
             (unsigned)((cs & LX_CSTATE_BI) != 0),
             (unsigned)((cs & LX_CSTATE_P) != 0));
  dbg_printf("  ECSTATE:   %s BI=%u\n", lx_acr_name(ecs),
             (unsigned)((ecs & LX_CSTATE_BI) != 0));
  dbg_printf("  TRAPNO:    %s E=%u ARGV=%u cause=0x%x trapnum=%u(%s)\n",
             tkind,
             (unsigned)((tn & LX_TRAPNO_E_BIT) != 0),
             (unsigned)((tn & LX_TRAPNO_ARGV_BIT) != 0),
             (unsigned)((tn >> 24) & 0xFFFFFF),
             (unsigned)(tn & 0x3F),
             lx_trap_name((unsigned)(tn & 0x3F)));
  dbg_printf("  EVBASE:    base=0x%08x_%08x low=0x%x\n",
             GET32H(ev & LX_EVBASE_ADDR_MASK),
             GET32L(ev & LX_EVBASE_ADDR_MASK), (unsigned)(ev & 0xFFF));
  dbg_printf("  MMTBASE:   pbyp=%u asid=0x%x ppn=0x%08x_%08x\n",
             (unsigned)(mmt & 1),
             (unsigned)((mmt >> LX_MMTBASE_ASID_SHIFT) & LX_MMTBASE_ASID_MASK),
             GET32H(mmt & LX_MMTBASE_PPN_MASK),
             GET32L(mmt & LX_MMTBASE_PPN_MASK));
  dbg_printf("  MMCONFIG:  enable=%u mode=%u q=%u va_bits=%u\n",
             (unsigned)((mmc & LX_MMCONFIG_ENABLE) != 0),
             (unsigned)(mmc & 3),
             (unsigned)((mmc >> LX_MMCONFIG_Q_SHIFT) & 1),
             (unsigned)(((mmc >> LX_MMCONFIG_Q_SHIFT) & 1)
                        ? 36 + (mmc & 3) * 8 : 39 + (mmc & 3) * 9));
  dbg_printf("  IPENDING:  external=%u timer=%u software=%u raw=0x%08x_%08x\n",
             (unsigned)((ip >> LX_IRQ_EXTERNAL) & 1),
             (unsigned)((ip >> LX_IRQ_TIMER0) & 1),
             (unsigned)((ip >> LX_IRQ_SOFTWARE) & 1),
             GET32H(ip), GET32L(ip));
  dbg_printf("  ECONFIG:   mode=%u vector=%u cube=%u raw=0x%08x_%08x\n",
             (unsigned)(ecfg & 3),
             (unsigned)((ecfg >> 32) & 1),
             (unsigned)((ecfg >> 33) & 1),
             GET32H(ecfg), GET32L(ecfg));
  dbg_printf("  brtype=%u brtgt=0x%08x_%08x lr_valid=%u lr_addr=0x%08x_%08x\n",
             cur_brtype, GET32H(cur_brtarget), GET32L(cur_brtarget),
             (unsigned) lr_valid, GET32H(lr_addr), GET32L(lr_addr));
  dbg_printf("  timer_armed=%u timer_cmp=0x%08x_%08x syscalls=%u exit=%d\n",
             (unsigned) timer_armed, GET32H(timer_cmp), GET32L(timer_cmp),
             syscall_count, (int) (Bit64s) exit_code);
  if (dbg_ssr_valid) {
    const char *nm = lx_ssr_name_by_idx(dbg_ssr_idx);
    dbg_printf("  last SSR:  %c %s(0x%x)=0x%08x_%08x pc=0x%08x_%08x\n",
               dbg_ssr_is_write ? 'W' : 'R',
               (nm != NULL) ? nm : "?", dbg_ssr_idx,
               GET32H(dbg_ssr_val), GET32L(dbg_ssr_val),
               GET32H(dbg_ssr_pc), GET32L(dbg_ssr_pc));
  } else {
    dbg_printf("  last SSR:  none\n");
  }
  if (dbg_ssr_watch_valid) {
    const char *wn = lx_ssr_name_by_idx(dbg_ssr_watch_idx);
    const char *wm = (dbg_ssr_watch_mode & 2)
                       ? ((dbg_ssr_watch_mode & 1) ? "RW" : "R")
                       : "W";
    dbg_printf("  ssrwatch:  %s(0x%x) %s%s\n",
               (wn != NULL) ? wn : "?", dbg_ssr_watch_idx, wm,
               (dbg_ssr_watch_mode & 4) ? "+chg" : "");
  } else {
    dbg_printf("  ssrwatch:  off\n");
  }
  if (dbg_trap_filter != 0) {
    dbg_printf("  trapfilter: trapnum=%u (%s)\n", dbg_trap_filter,
               lx_trap_name(dbg_trap_filter));
  } else {
    dbg_printf("  trapfilter: off\n");
  }
}

bool bx_isa_linx_c::dbg_get_named_reg(const char *name, Bit64u *val)
{
  if (val == NULL) return false;
  // Event-stop knobs.
  if (lx_name_is(name, "trapstop")) { *val = dbg_stop_on_trap; return true; }
  if (lx_name_is(name, "syscallstop")) { *val = dbg_stop_on_syscall; return true; }
  if (lx_name_is(name, "irqstop")) { *val = dbg_stop_on_irq; return true; }
  if (lx_name_is(name, "eventstop")) {
    *val = dbg_stop_on_trap || dbg_stop_on_syscall || dbg_stop_on_irq;
    return true;
  }
  if (lx_name_is(name, "sysregwatch") || lx_name_is(name, "ssrwatch") ||
      lx_name_is(name, "srwatch")) {
    *val = dbg_ssr_watch_valid ? dbg_ssr_watch_idx : 0;
    return true;
  }
  if (lx_name_is(name, "trapfilter")) { *val = dbg_trap_filter; return true; }
  if (lx_name_is(name, "sysregwatchmode")) {
    *val = dbg_ssr_watch_mode;
    return true;
  }
  // pt_regs-style aliases (arch/linx/include/uapi/asm/ptrace.h).
  if (lx_name_is(name, "tpc")) { *val = pc; return true; }
  if (lx_name_is(name, "bpc")) {
    *val = (cur_brtype != LX_BR_NONE) ? cur_block_pc : pc;
    return true;
  }
  if (lx_name_is(name, "brtype")) { *val = cur_brtype; return true; }
  if (lx_name_is(name, "brtarget")) { *val = cur_brtarget; return true; }
  if (lx_name_is(name, "lra")) { *val = x[10]; return true; }
  if (lx_name_is(name, "flag")) { *val = flags; return true; }
  unsigned idx = 0;
  if (!lx_ssr_lookup(name, &idx)) return false;
  *val = ssr_read_val(idx);
  return true;
}

bool bx_isa_linx_c::dbg_set_named_reg(const char *name, Bit64u val)
{
  if (lx_name_is(name, "trapstop")) { dbg_stop_on_trap = (val != 0); return true; }
  if (lx_name_is(name, "syscallstop")) { dbg_stop_on_syscall = (val != 0); return true; }
  if (lx_name_is(name, "irqstop")) { dbg_stop_on_irq = (val != 0); return true; }
  if (lx_name_is(name, "eventstop")) {
    dbg_stop_on_trap = dbg_stop_on_syscall = dbg_stop_on_irq = (val != 0);
    return true;
  }
  if (lx_name_is(name, "sysregwatch") || lx_name_is(name, "ssrwatch") ||
      lx_name_is(name, "srwatch")) {
    dbg_ssr_watch_idx = (unsigned)(val & 0xFFF);
    dbg_ssr_watch_valid = (val != 0);
    return true;
  }
  if (lx_name_is(name, "trapfilter")) {
    dbg_trap_filter = (unsigned)(val & 0x3F);
    return true;
  }
  if (lx_name_is(name, "sysregwatchmode")) {
    unsigned m = (unsigned)(val & 7);
    dbg_ssr_watch_mode = (m == 0) ? 1 : m;
    return true;
  }
  if (lx_name_is(name, "tpc")) { pc = val; return true; }
  if (lx_name_is(name, "bpc")) { cur_block_pc = val; return true; }
  if (lx_name_is(name, "brtype")) {
    cur_brtype = (unsigned)(val & 0x1F);
    return true;
  }
  if (lx_name_is(name, "brtarget")) { cur_brtarget = val; return true; }
  if (lx_name_is(name, "lra")) { x[10] = val; return true; }
  if (lx_name_is(name, "flag")) { flags = val; return true; }

  unsigned idx = 0;
  if (!lx_ssr_lookup(name, &idx)) return false;
  // TIME / CYCLE / TIMER_TIME are synthesized from the virtual clock.
  if (idx == LX_SSR_TIME || idx == LX_SSR_CYCLE ||
      idx == LX_SSR_TIMER_TIME) {
    return false;
  }
  ssr[idx] = val;
  ssr_wrote(idx);
  if (idx == LX_SSR_TTBR0 || idx == LX_SSR_TTBR1 ||
      idx == LX_SSR_TCR || idx == LX_SSR_CSTATE) {
    mmu_tlb_flush();
  }
  return true;
}

bool bx_isa_linx_c::dbg_dump_linux()
{
  Bit64u tp = ssr_read_val(LX_SSR_TP);
  Bit64u gp = ssr_read_val(LX_SSR_GP);
  dbg_printf("LinxISA Linux ABI (ACRC): TP=0x%08x_%08x GP=0x%08x_%08x\n",
             GET32H(tp), GET32L(tp), GET32H(gp), GET32L(gp));
  dbg_printf("  pc=0x%08x_%08x syscalls=%u exit=%d halted=%u\n",
             GET32H(pc), GET32L(pc), syscall_count,
             (int) (Bit64s) exit_code, (unsigned) halted);
  Bit64u bpc = (cur_brtype != LX_BR_NONE) ? cur_block_pc : pc;
  Bit64u cstate = ssr[LX_SSR_CSTATE];
  dbg_printf("  pt_regs: tpc=0x%08x_%08x bpc=0x%08x_%08x "
             "bpcn=0x%08x_%08x lra=0x%08x_%08x flag=0x%08x_%08x\n",
             GET32H(pc), GET32L(pc), GET32H(bpc), GET32L(bpc),
             GET32H(ssr[LX_SSR_EBPCN]), GET32L(ssr[LX_SSR_EBPCN]),
             GET32H(x[10]), GET32L(x[10]),
             GET32H(flags), GET32L(flags));
  dbg_printf("    sp=0x%08x_%08x ra=0x%08x_%08x s0=0x%08x_%08x "
             "a0=0x%08x_%08x\n",
             GET32H(x[1]), GET32L(x[1]), GET32H(x[10]), GET32L(x[10]),
             GET32H(x[11]), GET32L(x[11]), GET32H(x[2]), GET32L(x[2]));
  dbg_printf("    gp=0x%08x_%08x tp=0x%08x_%08x cstate=0x%08x_%08x "
             "traparg0=0x%08x_%08x trapno=0x%08x_%08x\n",
             GET32H(gp), GET32L(gp), GET32H(tp), GET32L(tp),
             GET32H(cstate), GET32L(cstate),
             GET32H(ssr[LX_SSR_TRAPARG0]), GET32L(ssr[LX_SSR_TRAPARG0]),
             GET32H(ssr[LX_SSR_TRAPNO]), GET32L(ssr[LX_SSR_TRAPNO]));
  dbg_printf("    mode=%s I=%u P=%u trap=%s\n", lx_acr_name(cstate),
             (unsigned)((cstate & LX_CSTATE_I) != 0),
             (unsigned)((cstate & LX_CSTATE_P) != 0),
             (ssr[LX_SSR_TRAPNO] == 0) ? "none"
               : (ssr[LX_SSR_TRAPNO] & LX_TRAPNO_E_BIT)
                   ? "exception" : "interrupt");
  {
    Bit64u tn = ssr[LX_SSR_TRAPNO];
    unsigned tnum = (unsigned)(tn & 0x3F);
    if (tn == 0) {
      dbg_printf("  last trap: none\n");
    } else {
      dbg_printf("  last trap: %s trapnum=%u(%s) cause=0x%x argv=%u "
                 "arg0=0x%08x_%08x\n",
                 (tn & LX_TRAPNO_E_BIT) ? "exception" : "interrupt",
                 tnum, lx_trap_name(tnum),
                 (unsigned)((tn >> 24) & 0xFFFFFF),
                 (unsigned)((tn & LX_TRAPNO_ARGV_BIT) != 0),
                 GET32H(ssr[LX_SSR_TRAPARG0]),
                 GET32L(ssr[LX_SSR_TRAPARG0]));
    }
  }
  if (!last_syscall_valid) {
    dbg_printf("  no ACRC syscall recorded yet\n");
    return true;
  }
  dbg_printf("  last syscall nr=%u (%s) pc=0x%08x_%08x handled=%u\n",
             last_syscall_nr, lx_syscall_name(last_syscall_nr),
             GET32H(last_syscall_pc), GET32L(last_syscall_pc),
             (unsigned) last_syscall_handled);
  dbg_printf("    a0=0x%08x_%08x a1=0x%08x_%08x a2=0x%08x_%08x\n",
             GET32H(last_syscall_args[0]), GET32L(last_syscall_args[0]),
             GET32H(last_syscall_args[1]), GET32L(last_syscall_args[1]),
             GET32H(last_syscall_args[2]), GET32L(last_syscall_args[2]));
  dbg_printf("    a3=0x%08x_%08x a4=0x%08x_%08x a5=0x%08x_%08x\n",
             GET32H(last_syscall_args[3]), GET32L(last_syscall_args[3]),
             GET32H(last_syscall_args[4]), GET32L(last_syscall_args[4]),
             GET32H(last_syscall_args[5]), GET32L(last_syscall_args[5]));
  dbg_printf("    ret=0x%08x_%08x\n",
             GET32H(last_syscall_ret), GET32L(last_syscall_ret));
  return true;
}

bool bx_isa_linx_c::dbg_last_mem_access(bool *is_write, bx_address *addr,
                                        unsigned *size, Bit64u *data)
{
  if (!mem_valid) return false;
  if (is_write != NULL) *is_write = mem_is_store;
  if (addr != NULL) *addr = (bx_address) mem_addr;
  if (size != NULL) *size = mem_size;
  if (data != NULL) *data = mem_data;
  return true;
}

bool bx_isa_linx_c::dbg_last_sysreg_access(char *name, unsigned name_size,
                                           bool *is_write, Bit64u *val,
                                           bx_address *pc_out)
{
  if (!dbg_ssr_valid) return false;
  const char *nm = lx_ssr_name_by_idx(dbg_ssr_idx);
  if (nm != NULL) snprintf(name, name_size, "%s", nm);
  else snprintf(name, name_size, "SSR0x%x", dbg_ssr_idx);
  if (is_write != NULL) *is_write = dbg_ssr_is_write;
  if (val != NULL) *val = dbg_ssr_val;
  if (pc_out != NULL) *pc_out = (bx_address) dbg_ssr_pc;
  return true;
}

bool bx_isa_linx_c::dbg_take_event_stop(const char **reason)
{
  if (!dbg_event_pending) return false;
  dbg_event_pending = false;
  if (reason != NULL) *reason = dbg_event_reason;
  return true;
}

void bx_isa_linx_c::dbg_dump_trap_table()
{
  Bit64u evraw = ssr[LX_SSR_EVBASE];
  Bit64u evbase = evraw & LX_EVBASE_ADDR_MASK;

  dbg_printf("LinxISA trap vector (EVBASE=0x%08x_%08x base=0x%08x_%08x "
             "low=0x%x TRAPNO=0x%08x_%08x ECSTATE=0x%08x_%08x "
             "IPENDING=0x%08x_%08x):\n",
             GET32H(evraw), GET32L(evraw),
             GET32H(evbase), GET32L(evbase), (unsigned)(evraw & 0xFFF),
             GET32H(ssr[LX_SSR_TRAPNO]), GET32L(ssr[LX_SSR_TRAPNO]),
             GET32H(ssr[LX_SSR_ECSTATE]), GET32L(ssr[LX_SSR_ECSTATE]),
             GET32H(ssr[LX_SSR_IPENDING]), GET32L(ssr[LX_SSR_IPENDING]));

  unsigned saved_access = cur_access;
  cur_access = 2;   // fetch
  for (unsigned i = 0; i < 64; i++) {
    Bit64u va = evbase + 4 * i;
    bx_phy_address pa = 0;
    Bit8u buf[8];
    unsigned got = 0;
    if (evbase != 0 && machine_ != NULL &&
        translate((bx_address) va, &pa)) {
      if (machine_->read_phys(pa, 8, buf)) got = 8;
      else if (machine_->read_phys(pa, 4, buf)) got = 4;
    }
    if (got == 0) {
      dbg_printf("  word %2u trap=%2u(%-9s) @0x%08x_%08x: <unmapped>\n",
                 i, i, lx_trap_name(i), GET32H(va), GET32L(va));
      continue;
    }
    Bit32u insn = (Bit32u) buf[0] | ((Bit32u) buf[1] << 8) |
                  ((Bit32u) buf[2] << 16) | ((Bit32u) buf[3] << 24);
    char text[160];
    unsigned ilen = dbg_disasm((bx_address) va, buf, got, text, sizeof(text));
    dbg_printf("  word %2u trap=%2u(%-9s) @0x%08x_%08x: %08x  %s\n",
               i, i, lx_trap_name(i), GET32H(va), GET32L(va),
               (unsigned) insn, ilen ? text : "");
  }
  cur_access = saved_access;

  if (trap_hist_count == 0) {
    dbg_printf("LinxISA recent traps: none\n");
  } else {
    dbg_printf("LinxISA recent traps (%u, oldest first):\n",
               trap_hist_count);
    unsigned start = (trap_hist_next + 8 - trap_hist_count) & 7;
    for (unsigned i = 0; i < trap_hist_count; i++) {
      unsigned idx = (start + i) & 7;
      Bit64u tn = trap_hist_trapno[idx];
      unsigned tnum = (unsigned)(tn & 0x3F);
      dbg_printf("  #%u %s trapnum=%u(%s) cause=0x%x argv=%u "
                 "cstate=%s pc=0x%08x_%08x tpc=0x%08x_%08x "
                 "arg0=0x%08x_%08x\n",
                 i, (tn & LX_TRAPNO_E_BIT) ? "exception" : "interrupt",
                 tnum, lx_trap_name(tnum),
                 (unsigned)((tn >> 24) & 0xFFFFFF),
                 (unsigned)((tn & LX_TRAPNO_ARGV_BIT) != 0),
                 lx_acr_name(trap_hist_cstate[idx]),
                 GET32H(trap_hist_pc[idx]), GET32L(trap_hist_pc[idx]),
                 GET32H(trap_hist_tpc[idx]), GET32L(trap_hist_tpc[idx]),
                 GET32H(trap_hist_arg0[idx]), GET32L(trap_hist_arg0[idx]));
    }
  }
}
#endif // BX_DEBUGGER

void bx_isa_linx_c::dump_state() const
{
  BX_INFO(("LinxISA state: pc=0x" FMT_LL "x flags=0x" FMT_LL "x "
           "btarget=0x" FMT_LL "x brtype=%u brtgt=0x" FMT_LL "x",
           pc, flags, bstart_target, cur_brtype, cur_brtarget));
  for (unsigned i = 0; i < 32; i += 4) {
    BX_INFO(("  %-5s=0x%016llx %-5s=0x%016llx %-5s=0x%016llx %-5s=0x%016llx",
             reg_name(i),   (unsigned long long) x[i],
             reg_name(i+1), (unsigned long long) x[i+1],
             reg_name(i+2), (unsigned long long) x[i+2],
             reg_name(i+3), (unsigned long long) x[i+3]));
  }
}

// Translate a guest address through the active MMU (translate() sets
// mmu_fault_cause on failure).
bool bx_isa_linx_c::rd_mem(Bit64u addr, unsigned len, Bit64u *val)
{
  dbg_va_watch_check((bx_address) addr, len, false);
  cur_access = 0;
  Bit64u v = 0;
  unsigned done = 0;
  while (done < len) {
    Bit64u cur = addr + done;
    bx_phy_address pa;
    if (!translate_mmu(cur, cur_access, &pa, true)) {
      BX_INFO(("LinxISA: translate fault at 0x" FMT_LL "x", cur));
      if (deliver_trap(LX_TRAPNUM_DATA_EXP, true, cur, cur_pc0,
                       cur_pc0 + cur_ilen, false, false))
        return false;
      halt_clean(126);
      return false;
    }
    unsigned chunk = 0x1000u - (unsigned)(cur & 0xFFF);
    if (chunk > len - done) chunk = len - done;
    if (chunk > 8) chunk = 8;
    Bit8u buf[8];
    if (machine_ == NULL ||
        !machine_->read_phys(pa, chunk, buf)) {
      BX_INFO(("LinxISA: read fault at 0x" FMT_LL "x (len=%u)", pa, chunk));
      // Data exception; the handler resumes at the faulting instruction.
      if (deliver_trap(LX_TRAPNUM_DATA_EXP, true, cur, cur_pc0,
                       cur_pc0 + cur_ilen, false, false))
        return false;
      halt_clean(126);
      return false;
    }
    for (unsigned i = 0; i < chunk; i++) {
      if (done + i < 8) v |= (Bit64u) buf[i] << (8 * (done + i));
    }
    done += chunk;
  }
  *val = v;
  mem_valid = true; mem_is_store = false;
  mem_addr = addr; mem_size = len; mem_data = v;
  return true;
}

bool bx_isa_linx_c::wr_mem(Bit64u addr, unsigned len, Bit64u val)
{
  dbg_va_watch_check((bx_address) addr, len, true);
  cur_access = 1;
  bx_phy_address first_pa = 0;
  bool got_first = false;
  unsigned done = 0;
  while (done < len) {
    Bit64u cur = addr + done;
    bx_phy_address pa;
    if (!translate_mmu(cur, cur_access, &pa, true)) {
      BX_INFO(("LinxISA: translate fault at 0x" FMT_LL "x", cur));
      if (deliver_trap(LX_TRAPNUM_DATA_EXP, true, cur, cur_pc0,
                       cur_pc0 + cur_ilen, false, false))
        return false;
      halt_clean(126);
      return false;
    }
    if (!got_first) { first_pa = pa; got_first = true; }
    unsigned chunk = 0x1000u - (unsigned)(cur & 0xFFF);
    if (chunk > len - done) chunk = len - done;
    if (chunk > 8) chunk = 8;
    Bit8u buf[8];
    Bit64u shifted = (done >= 8) ? 0 : (val >> (8 * done));
    for (unsigned i = 0; i < chunk; i++) {
      buf[i] = (Bit8u)(shifted & 0xFF);
      shifted >>= 8;
    }
    if (machine_ == NULL ||
        !machine_->write_phys(pa, chunk, buf)) {
      BX_INFO(("LinxISA: write fault at 0x" FMT_LL "x (len=%u)", pa, chunk));
      if (deliver_trap(LX_TRAPNUM_DATA_EXP, true, cur, cur_pc0,
                       cur_pc0 + cur_ilen, false, false))
        return false;
      halt_clean(126);
      return false;
    }
    done += chunk;
  }
  bx_phy_address pa = first_pa;
  // Kernel text watch: the boot must not write into the executable
  // segments; log the first offenders with the offending pc.
  if (diag_probes_enabled() &&
      ((pa < 0x404100) || (pa >= 0x600000 && pa < 0x62ae10)) &&
      text_watch_count < 48) {
    BX_INFO(("LinxISA: TEXT WRITE pc=0x" FMT_LL "x va=0x" FMT_LL "x pa=0x"
             FMT_LL "x len=%u val=0x" FMT_LL "x a0=0x" FMT_LL "x a1=0x"
             FMT_LL "x a2=0x" FMT_LL "x ra=0x" FMT_LL "x (#%u)",
             cur_pc0, addr, pa, len, val, x[2], x[3], x[4], x[10],
             ++text_watch_count));
  }
  if (diag_probes_enabled() &&
      (Bit64u) pa >= BX_CONST64(0x1fff6c30) &&
      (Bit64u) pa <= BX_CONST64(0x1fff6c40)) {
    static unsigned chunk_watch = 0;
    if (chunk_watch < 24) {
      BX_INFO(("LinxISA chunkwatch pc=0x" FMT_LL "x va=0x" FMT_LL
               "x pa=0x" FMT_LL "x len=%u val=0x" FMT_LL "x (#%u)",
               cur_pc0, addr, (Bit64u) pa, len, val, ++chunk_watch));
    }
  }
  mem_valid = true; mem_is_store = true;
  mem_addr = addr; mem_size = len; mem_data = val;
  lr_valid = false;   // any store clears the LR reservation
  return true;
}

bool bx_isa_linx_c::fetch(Bit64u addr, Bit32u *insn)
{
  Bit8u buf[4];
  dbg_va_watch_check((bx_address) addr, 4, false);
  cur_access = 2;
  unsigned done = 0;
  while (done < 4) {
    Bit64u cur = addr + done;
    bx_phy_address pa;
    if (!translate_mmu(cur, cur_access, &pa, true)) {
      BX_INFO(("LinxISA: instruction fetch translate fault at 0x" FMT_LL "x",
               cur));
      if (deliver_trap(LX_TRAPNUM_INSN_EXP, true, cur, cur_pc0,
                       cur_pc0 + cur_ilen, false, false))
        return false;
      halt_clean(126);
      return false;
    }
    unsigned chunk = 0x1000u - (unsigned)(cur & 0xFFF);
    if (chunk > 4 - done) chunk = 4 - done;
    if (machine_ == NULL ||
        !machine_->read_phys(pa, chunk, buf + done)) {
      BX_INFO(("LinxISA: instruction fetch fault at 0x" FMT_LL "x", pa));
      if (deliver_trap(LX_TRAPNUM_INSN_EXP, true, cur, cur_pc0,
                       cur_pc0 + cur_ilen, false, false))
        return false;
      halt_clean(126);
      return false;
    }
    done += chunk;
  }
  *insn = (Bit32u) buf[0] | ((Bit32u) buf[1] << 8) |
          ((Bit32u) buf[2] << 16) | ((Bit32u) buf[3] << 24);
  return true;
}

bool bx_isa_linx_c::fetch16(Bit64u addr, Bit16u *insn)
{
  Bit8u buf[2];
  dbg_va_watch_check((bx_address) addr, 2, false);
  cur_access = 2;
  unsigned done = 0;
  while (done < 2) {
    Bit64u cur = addr + done;
    bx_phy_address pa;
    if (!translate_mmu(cur, cur_access, &pa, true)) {
      BX_INFO(("LinxISA: instruction fetch translate fault at 0x" FMT_LL "x",
               cur));
      if (deliver_trap(LX_TRAPNUM_INSN_EXP, true, cur, cur_pc0,
                       cur_pc0 + cur_ilen, false, false))
        return false;
      halt_clean(126);
      return false;
    }
    unsigned chunk = 0x1000u - (unsigned)(cur & 0xFFF);
    if (chunk > 2 - done) chunk = 2 - done;
    if (machine_ == NULL ||
        !machine_->read_phys(pa, chunk, buf + done)) {
      BX_INFO(("LinxISA: instruction fetch fault at 0x" FMT_LL "x", pa));
      if (deliver_trap(LX_TRAPNUM_INSN_EXP, true, cur, cur_pc0,
                       cur_pc0 + cur_ilen, false, false))
        return false;
      halt_clean(126);
      return false;
    }
    done += chunk;
  }
  *insn = (Bit16u)(buf[0] | (buf[1] << 8));
  return true;
}

bool bx_isa_linx_c::peek_bstop(Bit64u addr)
{
  Bit16u h;
  if (!fetch16(addr, &h)) return false;
  return h == 0x0000;
}

// ---------------------------------------------------------------------
// Reset
// ---------------------------------------------------------------------
#if BX_DEBUGGER
unsigned bx_isa_linx_c::decode_opcode_id(bx_address pc, const Bit8u *buf,
                                         unsigned len, Bit64u encoding)
{
  (void) pc; (void) buf;
#if BX_SUPPORT_GEN_INSN_TABLES
  return linx_decode_generated_len(encoding, len);
#else
  (void) len; (void) encoding;
#endif
  return 0;
}
#endif

void bx_isa_linx_c::reset_backend(unsigned type)
{
  UNUSED(type);
  for (unsigned i = 0; i < 32; i++) x[i] = 0;
  mmu_tlb_flush();
  pc = 0;
  bstart_target = 0;
  flags = 0;
  cur_brtype = LX_BR_NONE;
  cur_block_pc = 0;
  cur_ilen = 4;
  tgt_modified = false;
  ra_set = false;
  tmpl_active = false;
  brk_ptr = 0;
  heap_computed = false;
  exit_code = 0;
  syscall_count = 0;
  last_syscall_valid = false;
  last_syscall_pc = 0;
  last_syscall_nr = 0;
  last_syscall_ret = 0;
  last_syscall_handled = false;
  for (unsigned i = 0; i < 6; i++) last_syscall_args[i] = 0;
  dbg_ssr_valid = false;
  trap_hist_count = 0;
  trap_hist_next = 0;

  if (machine_ != NULL) {
    bx_address rv = machine_->get_reset_vector();
    if (rv != bx_machine_c::BX_RESET_VECTOR_UNSET) pc = (Bit64u) rv;
    Bit64u sp = (Bit64u) machine_->get_initial_sp();
    if (sp != 0) x[1] = sp;
    // Kernel boot protocol (LinxISA v0.58 specification): a0 = hart id, a1 = DTB.
    // Register map: a0 = x[2], a1 = x[3].  A DTB address switches the
    // backend into kernel mode; without one the Scrt1 userspace ABI applies.
    Bit64u dtb = (Bit64u) machine_->get_dtb_address();
    if (dtb != 0) {
      x[2] = 0;
      x[3] = dtb;
    }
  }
  BX_INFO(("LinxISA reset: pc=0x" FMT_LL "x", pc));
#if BX_SUPPORT_GEN_INSN_TABLES
  if (!linx_selftest_check()) {
    BX_INFO(("LinxISA: generated instruction table self-test FAILED"));
  } else {
    BX_INFO(("LinxISA: generated instruction table self-test passed"));
  }
#endif
}

// ---------------------------------------------------------------------
// ACRC syscall trap -> machine syscall-shim capability
// ---------------------------------------------------------------------
Bit64u bx_isa_linx_c::syscall_brk(Bit64s a0)
{
  if (!heap_computed) {
    // Heap sits halfway through RAM (64K aligned).  The machine service
    // clamps it, this is only the initial request.
    heap_base = 0;
    heap_computed = true;
    brk_ptr = 0;
  }
  if (a0 == 0) return brk_ptr;
  brk_ptr = (Bit64u) a0;
  return brk_ptr;
}

void bx_isa_linx_c::do_syscall(Bit64u pc0)
{
  UNUSED(pc0);
  if (dbg_stop_on_syscall) {
    dbg_event_pending = true;
    dbg_event_reason = "syscall";
  }
  Bit64u nr = x[9];
  Bit64u ret = 0;
  bool handled = false;

  syscall_count++;
  last_syscall_valid = true;
  last_syscall_pc = pc0;
  last_syscall_nr = (unsigned) nr;
  for (unsigned i = 0; i < 6; i++) last_syscall_args[i] = x[2 + i];
  if (nr == LX_SYS_EXIT || nr == LX_SYS_EXIT_GROUP) {
    last_syscall_ret = x[2];
    last_syscall_handled = true;
    BX_INFO(("LinxISA: exit(%d) after %u syscalls at pc=0x" FMT_LL "x",
             (int)(Bit64s) x[2], syscall_count, pc));
    halt_clean((Bit64u)(Bit64s) x[2]);
    return;
  }

  bx_syscall_shim_capability_c *shim = syscall_capability();
  if (shim != NULL) {
    handled = shim->invoke((unsigned) nr, x[2], x[3], x[4],
                           x[5], x[6], x[7], &ret);
  }
  if (!handled) {
    static unsigned last_bad = 0xFFFFFFFF;
    if (nr != last_bad) {
      BX_INFO(("LinxISA: unhandled syscall %u at pc=0x" FMT_LL "x",
               (unsigned) nr, pc));
      last_bad = (unsigned) nr;
    }
    ret = (Bit64u) -1;
  }
  last_syscall_ret = ret;
  last_syscall_handled = handled;
  x[2] = ret;
}

// ---------------------------------------------------------------------
// FENTRY/FEXIT register walk
// ---------------------------------------------------------------------
bool bx_isa_linx_c::fentry_save(unsigned begin, unsigned end, Bit64u stacksize)
{
  // reference model linx_template_fentry_impl: slots at new_sp + stacksize - i*8,
  // walk begin..end (wrapping 23 -> 2), stop when the offset goes negative.
  Bit64u nsp = x[1] - stacksize;
  unsigned reg = begin;
  unsigned stp = 1;
  for (;;) {
    Bit64s off = (Bit64s) stacksize - (Bit64s)(stp * 8);
    if (off < 0) break;
    if (reg != 0 && reg < 24) {
      if (!wr_mem(nsp + (Bit64u) off, 8, x[reg])) return false;
    }
    if (reg == end) break;
    reg = fentry_next_reg(reg);
    stp++;
  }
  set_dest(1, nsp);   // reference model fentry_impl: linx_trace_wb(SP) on the frame write
  return true;
}

bool bx_isa_linx_c::frame_restore(unsigned begin, unsigned end, Bit64u new_sp)
{
  // reference model linx_frame_restore_prepare: addr = new_sp - i*8, full
  // begin..end walk (no offset cutoff).
  unsigned reg = begin;
  unsigned stp = 1;
  for (;;) {
    if (reg != 0 && reg < 24) {
      Bit64u v;
      if (!rd_mem(new_sp - (Bit64u)(stp * 8), 8, &v)) return false;
      set_dest(reg, v);
    }
    if (reg == end) break;
    reg = fentry_next_reg(reg);
    stp++;
  }
  return true;
}

// ---------------------------------------------------------------------
// MCOPY/MSET template step (reference model HELPER(linx_template_step))
// ---------------------------------------------------------------------
bool bx_isa_linx_c::template_step(Bit64u pc0)
{
  if (!tmpl_active || tmpl_pc != pc0) {
    // Fresh template: latch the operands from the current registers.
    // (The instruction re-executes in place until the transfer ends.)
    Bit32u w;
    if (!fetch(pc0, &w)) return false;
    unsigned funct = (w >> 12) & 7;
    unsigned dstreg = (w >> 15) & 31;   // op0
    unsigned srcreg = (w >> 20) & 31;   // op1
    unsigned sizereg = (w >> 27) & 31;  // op2
    tmpl_active = true;
    tmpl_pc = pc0;
    tmpl_kind = funct;
    tmpl_dst = x[dstreg];
    if (funct == 0) {
      tmpl_src = x[srcreg];
      tmpl_value = 0;
    } else {
      tmpl_src = 0;
      tmpl_value = x[srcreg] & 0xff;
    }
    tmpl_remaining = x[sizereg];
  }

  if (tmpl_remaining == 0) {
    tmpl_active = false;
    pc = tmpl_pc + 4;
    return true;
  }
  unsigned sz = (tmpl_remaining >= 8) ? 8
                : (tmpl_remaining >= 4) ? 4
                : (tmpl_remaining >= 2) ? 2 : 1;
  if (tmpl_kind == 0) {
    Bit64u v;
    if (!rd_mem(tmpl_src, sz, &v)) return false;
    if (!wr_mem(tmpl_dst, sz, v)) return false;
    tmpl_src += sz;
  } else {
    Bit64u v = 0;
    for (unsigned i = 0; i < sz; i++)
      v |= (tmpl_value & 0xff) << (8 * i);
    if (!wr_mem(tmpl_dst, sz, v)) return false;
  }
  tmpl_dst += sz;
  tmpl_remaining -= sz;
  if (tmpl_remaining == 0) {
    tmpl_active = false;
    pc = tmpl_pc + 4;
  } else {
    pc = tmpl_pc;   // re-execute the template instruction
  }
  return true;
}

// ---------------------------------------------------------------------
// Step: one prefixed instruction (2/4/6/8 bytes per linx_insn_len).
// ---------------------------------------------------------------------
void bx_isa_linx_c::step_backend()
{
  // Advance the pc-system countdown so SSR_TIME/TIMER_TIME and scheduled
  // timers see a real virtual clock (each step is one instruction slot).
  BX_TICKN(1);
  // Timer expiry and asynchronous interrupt recognition happen at
  // instruction boundaries; no commit-trace row is produced for the
  // interrupt itself (matches the reference model).  Async IRQ delivery is opt-in until
  // the kernel's idle/scheduler interaction is fully validated.
  if (timer_irq_enabled) {
    if (++timer_poll_div >= 4096) {
      timer_poll_div = 0;
      timer_poll();
    }
    if (ssr[LX_SSR_IPENDING] != 0 && deliver_irq()) {
      last_tb_exit = true;
      return;
    }
  }
  Bit64u s5_before = x[15];
  bool touched0 = reg15_touched;
  reg15_touched = false;
  wb_valid = false; wb_rd = 0; wb_val = 0;
  commit_wb_valid = false; commit_wb_rd = 0; commit_wb_val = 0;
  mem_valid = false; mem_is_store = false;
  mem_addr = 0; mem_size = 0; mem_data = 0;
  head_commit_fell_through = false;
  ctrace_skip = false;
  cur_tb_exit = false;
  step_impl();
  if (pc != cur_pc0 + cur_ilen) cur_tb_exit = true;
  if (x[15] != s5_before && !reg15_touched && reg15_watch < 48) {
    BX_INFO(("LinxISA: s5 CHANGED 0x" FMT_LL "x -> 0x" FMT_LL "x "
             "at pc=0x" FMT_LL "x (#%u)",
             s5_before, x[15], cur_pc0, ++reg15_watch));
  }
  if (reg15_touched) touched0 = true;
  reg15_touched = touched0;
  reg15_save = x[15];
  if ((ctrace_cycle & 0x3FFFFFF) == 0 && ctrace_cycle != 0) {
    BX_INFO(("LinxISA heartbeat: pc=0x" FMT_LL "x cycle=%llu br=%u "
             "s0=%016llx s1=%016llx s2=%016llx a0=%016llx a2=%016llx a4=%016llx",
             pc, (unsigned long long) ctrace_cycle, cur_brtype,
             x[11], x[12], x[13], x[2], x[4], x[6]));
  }
  if (ctrace_fp != NULL && ctrace_cycle != 0 && !ctrace_skip &&
      ctrace_cycle > ctrace_start) {
    if (head_commit_fell_through && !last_tb_exit) {
      // The head terminated the previous block and re-executes as its
      // own opener; the reference model's commit trace records this as two visits.
      // The commit row carries the commit's RA write when present
      // (reference model: linx_set_dest(RA, ...) before commit_trace).
      fprintf(ctrace_fp,
              "{\"cycle\":%llu,\"pc\":%llu,\"insn\":%llu,\"len\":%u,"
              "\"wb_valid\":%d,\"wb_rd\":%u,\"wb_data\":%llu,"
              "\"mem_valid\":0,\"mem_is_store\":0,\"mem_addr\":0,"
              "\"mem_size\":0,\"mem_wdata\":0,\"mem_rdata\":0}\n",
              (unsigned long long) (ctrace_cycle - 1),
              (unsigned long long) cur_pc0,
              (unsigned long long) cur_raw, cur_ilen,
              commit_wb_valid ? 1 : 0, commit_wb_rd,
              (unsigned long long) commit_wb_val);
      ctrace_cycle++;
    }
    fprintf(ctrace_fp,
            "{\"cycle\":%llu,\"pc\":%llu,\"insn\":%llu,\"len\":%u,"
            "\"br\":%u,"
            "\"wb_valid\":%d,\"wb_rd\":%u,\"wb_data\":%llu,"
            "\"mem_valid\":%d,\"mem_is_store\":%d,\"mem_addr\":%llu,"
            "\"mem_size\":%u,\"mem_wdata\":%llu,\"mem_rdata\":%llu}\n",
            (unsigned long long) (ctrace_cycle - 1),
            (unsigned long long) cur_pc0,
            (unsigned long long) cur_raw, cur_ilen,
            cur_brtype,
            wb_valid ? 1 : 0, wb_rd, (unsigned long long) wb_val,
            mem_valid ? 1 : 0, mem_is_store ? 1 : 0,
            (unsigned long long) mem_addr, mem_size,
            (unsigned long long) (mem_is_store ? mem_data : 0),
            (unsigned long long) (mem_is_store ? 0 : mem_data));
    if (ctrace_cycle >= ctrace_max) {
      fclose(ctrace_fp);
      ctrace_fp = NULL;
      BX_INFO(("LinxISA: commit trace capped at %llu rows",
               (unsigned long long) ctrace_max));
    }
  }
  last_tb_exit = cur_tb_exit;
}

void bx_isa_linx_c::step_impl()
{
  Bit64u pc0 = pc;
  cur_pc0 = pc0;
  // Bring-up call probe: vsnprintf / memcpy / vprintk entries in the
  // official Linux image (the first bad caller becomes visible here).
  if (diag_probes_enabled() && entry_probe_count < 120 &&
      (pc0 == BX_CONST64(0xffffffff803ee788) ||
       pc0 == BX_CONST64(0xffffffff803edb3e) ||
       pc0 == BX_CONST64(0xffffffff8006b45e))) {
    BX_INFO(("LinxISA ENTRY pc=0x" FMT_LL "x cyc=" FMT_LL "u a0=0x" FMT_LL
             "x a1=0x" FMT_LL "x a2=0x" FMT_LL "x a3=0x" FMT_LL "x ra=0x"
             FMT_LL "x sp=0x" FMT_LL "x br=%u (#%u)",
             pc0, ctrace_cycle, x[2], x[3], x[4], x[5], x[10], x[1],
             cur_brtype, ++entry_probe_count));
  }
  Bit16u hw;
  if (!fetch16(pc0, &hw)) return;
  cur_insn = hw;

  // ---- length classification (reference model linx_insn_len) ----------------
  unsigned len;
  if ((hw & 1) == 0)
    len = ((hw & 0xf) == 0xe) ? 6 : 2;
  else
    len = ((hw & 0xf) == 0xf) ? 8 : 4;
  cur_ilen = len;

  // ---- HL.BSTART.CALL fused call probe (reference model
  //      linx_probe_hl_fused_call; 4-byte-classified head, 6 bytes) ----
  if (len == 4 && (hw & 0x7f) == 0x11) {
    Bit8u buf[2];
    Bit16u hw1, hw2;
    if (machine_ != NULL &&
        machine_->read_phys((bx_phy_address)(pc0 + 2), 2, buf)) {
      hw1 = (Bit16u)(buf[0] | (buf[1] << 8));
      if (machine_->read_phys((bx_phy_address)(pc0 + 4), 2, buf)) {
        hw2 = (Bit16u)(buf[0] | (buf[1] << 8));
        Bit64u raw = (Bit64u) hw | ((Bit64u) hw1 << 16) |
                     ((Bit64u) hw2 << 32);
        if ((raw & BX_CONST64(0xf83f0000007f)) ==
            BX_CONST64(0x501600000011)) {
          // simm25 = raw[31:7] (fused_call_simm25 7:s25),
          // uimm5  = raw[42:38] (fused_call_uimm5 38:5).
          Bit64s simm25 = lx_sext((raw >> 7) & 0x1FFFFFF, 25);
          unsigned uimm5 = (unsigned)((raw >> 38) & 31);
          if (!head_entry(pc0, 6)) return;
          open_block(LX_BR_CALL, pc0 + (Bit64u)(simm25 * 2));
          // Embedded compact SETRET: ra = pc + 4 + uimm5 * 2.
          set_dest(10, pc0 + 4 + ((Bit64u) uimm5 << 1));
          ra_set = true;
          pc = pc0 + 6;
          cur_raw = raw; cur_ilen = 6;
          wb_valid = true; wb_rd = 10; wb_val = x[10];
          ctrace_cycle++;
          return;
        }
      }
    }
  }

  {
    unsigned ti = trace_count++ % 64;
    trace_pc[ti] = pc0;
    trace_hw[ti] = hw;
    trace_len[ti] = len;
    trace_br[ti] = cur_brtype;
    trace_fl[ti] = flags & 1;
  }
  {
    Bit64u raw = hw;
    if (len >= 4) {
      Bit32u wt;
      if (fetch(len == 4 ? pc0 : pc0 + 2, &wt)) {
        if (len == 4)
          raw = wt;
        else
          raw |= (Bit64u) wt << 16;
      }
    }
    if (len >= 8) {
      Bit8u t3[2];
      if (machine_ != NULL &&
          machine_->read_phys((bx_phy_address)(pc0 + 4), 2, t3)) {
        raw |= (Bit64u)((Bit32u)(t3[0] | (t3[1] << 8))) << 32;
      }
    }
    cur_raw = raw;
  }
  ctrace_cycle++;
  reg15_save = x[15];
  reg15_touched = false;

  // Advance pc past the instruction up front: every decode path either
  // leaves this value or overrides it.  Earlier versions only assigned
  // pc after the 8-byte block, so an 8-byte L.BSTART head whose handler
  // opened a preserved block (no head_entry) spun on the same pc forever.
  pc = pc0 + len;



  // ---- 16-bit compressed instruction ---------------------------------
  if (len == 2) {
    pc = pc0 + 2;
    unsigned low4 = hw & 0xf;

    if (hw == 0x0000) {                       // c_bstop: block terminator
      commit_block(pc0 + 2);
      cur_tb_exit = true;
      return;
    }
    if (low4 == 0x0) {
      // C.BSTART head family (LinxISA v0.58 specification block headers).
      unsigned b8 = (hw >> 8) & 0xF;
      unsigned b4 = (hw >> 4) & 0xF;
      unsigned b12 = (hw >> 12) & 0xF;
      if (b8 == 8 && b4 == 0) {
        // c_bstart_std_fall/ind/ret -> linx_begin_header_target.
        unsigned bt = (b12 == 0) ? LX_BR_FALL
                    : (b12 == 2) ? LX_BR_IND
                    : (b12 == 3) ? LX_BR_RET : 0;
        if (bt == 0) { halt_unknown(hw, 2, pc0); return; }
        begin_header(pc0, 2, bt, 0);
        return;
      }
      if (b8 == 8 && b4 == 4) {
        // c_bstart_sys: mid-block marker (no-op) / preserved FALL begin.
        if (cur_brtype != LX_BR_NONE) return;
        open_block_preserve(LX_BR_FALL, 0);
        return;
      }
      if (b8 == 8 && b4 == 8) {
        // c_bstart_fp: brtype from bits[13:11]
        // (trans_c_bstart_fp) -> linx_begin_header_target.
        unsigned bt = (hw >> 11) & 0x7;
        if (bt == 0) { halt_unknown(hw, 2, pc0); return; }
        begin_header(pc0, 2, bt, 0);
        return;
      }
      if (b8 == 0xC && b4 == 8) {
        // mpar/mseq/vpar/vseq decoupled headers: FALL block.
        if (!head_entry(pc0, 2)) return;
        open_block(LX_BR_FALL, 0);
        return;
      }
      halt_unknown(hw, 2, pc0);
      return;
    }
    if (low4 == 0x2) {                        // c_bstart_direct
      Bit64s imm = lx_sext((hw >> 4) & 0xFFF, 12);
      begin_header(pc0, 2, LX_BR_DIRECT, pc0 + (Bit64u)(imm * 2));
      return;
    }
    if (low4 == 0x4) {                        // c_bstart_cond
      Bit64s imm = lx_sext((hw >> 4) & 0xFFF, 12);
      begin_header(pc0, 2, LX_BR_COND, pc0 + (Bit64u)(imm * 2));
      return;
    }

    unsigned inner = (hw >> 4) & 3;           // bits [5:4]
    if (low4 == 0x6) {
      unsigned rd = (hw >> 11) & 31;          // %RegDst 11:5
      unsigned sl = (hw >> 6) & 31;           // %SrcL 6:5
      if (inner == 0) {                       // c_movr
        set_dest(rd, x[sl]);
        return;
      }
      if (inner == 1) {                       // c_setret / c_movi
        if (rd == 10) {                       // RegDst == RA -> SETRET
          // linx_setret_common: ra = pc + uimm * 2 (records ra_set).
          set_dest(10, pc0 + (((Bit64u)((hw >> 6) & 31)) << 1));
          ra_set = true;
        } else {
          set_dest(rd, (Bit64u) lx_sext((hw >> 6) & 31, 5));
        }
        return;
      }
      // c_setc_eq (inner 2) / c_setc_ne (inner 3): SrcL=[10:6] SrcR=[15:11]
      unsigned rl = (hw >> 6) & 31;
      unsigned rr = (hw >> 11) & 31;
      bool eq = x[rl] == x[rr];
      flags = (flags & ~BX_CONST64(1)) |
              (Bit64u)(inner == 2 ? eq : !eq);
      return;
    }
    if (low4 == 0x8) {                        // c_add/sub/and/or -> T-hand
      unsigned rl = (hw >> 6) & 31;
      unsigned rr = (hw >> 11) & 31;
      switch (inner) {
        case 0: push_t(x[rl] + x[rr]); break;
        case 1: push_t(x[rl] - x[rr]); break;
        case 2: push_t(x[rl] & x[rr]); break;
        default: push_t(x[rl] | x[rr]); break;
      }
      return;
    }
    if (low4 == 0xa) {                        // c_lwi/ldi/swi/sdi
      unsigned sl = (hw >> 6) & 31;           // %SrcL 6:5
      Bit64s off = lx_sext((hw >> 11) & 31, 5); // %simm5_11_s5
      if (inner == 0 || inner == 1) {
        unsigned scale = (inner == 0) ? 4 : 8;
        Bit64u v;
        if (!rd_mem(x[sl] + (Bit64u)(off * scale), inner == 0 ? 4 : 8, &v))
          return;
        if (inner == 0) v = (Bit64u)(Bit64s)(Bit32s) v;
        // reference model linx_load_to_dest(31) = linx_set_dest(31): push AND wb.
        set_dest(31, v);
      } else {
        unsigned scale = (inner == 2) ? 4 : 8;
        if (!wr_mem(x[sl] + (Bit64u)(off * scale), inner == 2 ? 4 : 8, x[24]))
          return;
      }
      return;
    }
    if (low4 == 0xc) {
      unsigned rd = (hw >> 11) & 31;          // bit11 + bits[10:6]
      unsigned sl = (hw >> 6) & 31;           // %SrcL 6:5
      if (inner == 0) {                       // c_addi -> T-hand
        // reference model trans_c_addi uses linx_push_t (no trace wb).  The wb seen on
        // some reference model c_addi rows comes from sys-block commit-row inheritance,
        // not from this instruction (verified via clean 2-byte opcode survey).
        push_t(x[sl] + (Bit64u) lx_sext(rd, 5));
        return;
      }
      if (inner == 1) {
        unsigned hi = (hw >> 12) & 0xF;
        Bit64u v = x[sl];
        Bit64u out;
        if (hi == 0) {                        // c_setc_tgt
          bstart_target = v;
          flags |= 1;                         // trans_c_setc_tgt: cond = 1
          return;
        }
        // sext/zext family (LinxISA v0.58 specification): result to T-hand.
        //   0100 0... sext.b   0100 1... sext.h
        //   0101 0... sext.w   0101 1... zext.b
        //   0110 0... zext.h   0110 1... zext.w
        if (hi == 4) out = (hw & 0x800) ? (Bit64u)(Bit64s)(Bit16s) v
                                        : (Bit64u)(Bit64s)(Bit8s) v;
        else if (hi == 5) out = (hw & 0x800) ? (v & 0xff)
                                             : (Bit64u)(Bit64s)(Bit32s) v;
        else if (hi == 6) out = (hw & 0x800) ? (v & 0xffffffff)
                                             : (v & 0xffff);
        else { halt_unknown(hw, 2, pc0); return; }
        // reference model trans_c_sext_*/c_zext_* use linx_set_dest(31): push + wb.
        set_dest(31, out);
        return;
      }
      if (inner == 2) {
        unsigned hi = (hw >> 12) & 0xF;
        if (hi == 0) {                        // c_cmp_eqi / c_cmp_nei
          // (T-hand == sext5 imm) -> T-hand
          Bit64u v = x[24];
          Bit64s imm = lx_sext(sl, 5);
          bool eq = v == (Bit64u) imm;
          push_t((Bit64u)((hw & 0x800) ? !eq : eq));
          return;
        }
        if (hi == 1) {                        // c_slli / c_srli
          if (hw & 0x800) push_t(x[24] >> (sl & 63));
          else push_t(x[24] << (sl & 63));
          return;
        }
        if (hi == 8 && !(hw & 0x800)) {       // c_ssrget (ssrid = [10:6])
          unsigned ssridx = sl & 0x1f;
          Bit64u v = ssr_read_val(ssridx);
          dbg_note_ssr_access(ssridx, v, pc0, false);
          push_t(v);
          return;
        }
        if (hi == 12 && !(hw & 0x800)) {      // c_ebreak
          BX_INFO(("LinxISA: c.ebreak(%u) at pc=0x" FMT_LL "x", sl, pc0));
          halt_clean(0);
          return;
        }
        halt_unknown(hw, 2, pc0);
        return;
      }
      // inner == 3: c_b_dimi block dimension - no-op for bring-up.
      return;
    }
    halt_unknown(hw, 2, pc0);
    return;
  }

  // ---- 8-byte L.BSTART (64-bit large-range block headers) -------------
  if (len == 8) {
    Bit32u w8 = 0;
    if (!fetch(pc0 + 2, &w8)) return;
    Bit64u raw64 = (Bit64u) hw | ((Bit64u) w8 << 16);
    Bit16u w2 = 0;
    if (!fetch16(pc0 + 6, &w2)) return;
    raw64 |= (Bit64u) w2 << 48;
    // linx_decode_l_bstart_simm42: high17 = raw[63:47] sign-extended,
    // low25 = raw[31:7]; simm = high17 << 25 + low25.  brtype = raw[46:44].
    Bit64u hi17 = (raw64 >> 47) & 0x1FFFF;
    Bit64s simm42;
    if (hi17 & (1ULL << 16))
      simm42 = (Bit64s) (hi17 | ~(Bit64u) 0x1FFFF) * 0x2000000 +
               (Bit64s) ((raw64 >> 7) & 0x1FFFFFF);
    else
      simm42 = (Bit64s) hi17 * 0x2000000 +
               (Bit64s) ((raw64 >> 7) & 0x1FFFFFF);
    unsigned brtype = (unsigned)((raw64 >> 44) & 0x7);
    unsigned b8 = (unsigned)((raw64 >> 8) & 0xF);
    if (b8 == 1) {
      // l_bstart_sys: mid-block marker / FALL header, queues preserved
      // (trans_l_bstart_sys -> linx_begin_sys_header_target).
      if (cur_brtype != LX_BR_NONE) return;
      open_block_preserve(LX_BR_FALL, pc0 + (Bit64u)(simm42 * 2));
      return;
    }
    if (brtype == 0 || brtype == 5 || brtype == 6 || brtype == 7) {
      log_noop(raw64, 8, pc0);
      return;
    }
    unsigned bt;
    switch (brtype) {
      case 1: bt = LX_BR_FALL; break;
      case 2: bt = LX_BR_DIRECT; break;
      case 3: bt = LX_BR_COND; break;
      case 4: bt = LX_BR_CALL; break;
      default:
        log_noop(raw64, 8, pc0);
        return;
    }
    // l_bstart_std / l_bstart_fp: linx_begin_header_target semantics
    // (uaccess FALL-header special case matters for the kernel probes).
    begin_header(pc0, 8, bt, pc0 + (Bit64u)(simm42 * 2));
    return;
  }

  // ---- fetch the 32-bit main part ------------------------------------
  Bit32u w;
  if (!fetch(len == 4 ? pc0 : pc0 + 2, &w)) return;
  cur_insn = w;

  unsigned rd    = (w >> 7)  & 31;   // %RegDst 7:5
  unsigned funct = (w >> 12) & 7;    // bits [14:12]
  unsigned ls    = (w >> 15) & 31;   // %SrcL 15:5
  unsigned rs    = (w >> 20) & 31;   // %SrcR 20:5
  unsigned rtype = (w >> 25) & 3;    // %SrcRType 25:2
  unsigned shamt = (w >> 27) & 31;   // %shamt_27_5
  Bit32u low15 = w & 0x7fff;
  Bit32u low7  = w & 0x7f;
  Bit32u low12 = w & 0xfff;

  // ---- 6-byte HL forms (prefix low nibble 0xE) ------------------------
  if (len == 6) {
    Bit64u raw = (Bit64u) hw | ((Bit64u) w << 16);
    // Format simm29 (simm_4_s12_31_17): sext12(raw[15:4]) << 17 | raw[47:31]
    Bit64s simm29 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 4) & 0xFFF, 12)) << 17) |
                             ((raw >> 31) & 0x1FFFF));

    // hl.cas{b,h,w,d}[.aq][.rl] compare-and-swap (LinxISA v0.58 specification 295-298;
    // reference model linx_cas{b,h,w,d}).  The Linux printk ringbuffer cmpxchg
    // lowers to hl.casd.aqrl, so this must work for boot progress.
    {
      const Bit64u cas_mask = (BX_CONST64(0x7) << 28) |
                              (BX_CONST64(0x7) << 20) |
                              (BX_CONST64(0xF) << 16) |
                              (BX_CONST64(0xF) << 12) |
                              (BX_CONST64(1) << 11) |
                              (BX_CONST64(3) << 4) |
                              BX_CONST64(0xF);
      if ((raw & cas_mask) == ((BX_CONST64(6) << 28) |
                               (BX_CONST64(0xB) << 16) | 0xE)) {
        unsigned sz = (unsigned)((raw >> 44) & 0xF);
        if (sz <= 3) {
          unsigned width = 1u << sz;
          unsigned sl = (unsigned)((raw >> 31) & 31);   // %SrcL addr
          unsigned sr = (unsigned)((raw >> 36) & 31);   // %SrcR cmp
          unsigned sd = (unsigned)((raw >> 6) & 31);    // %SrcD1 new
          unsigned dd = (unsigned)((raw >> 23) & 31);   // %RegDst old
          Bit64u old = 0;
          if (!rd_mem(x[sl], width, &old)) return;
          Bit64u cmp = x[sr];
          Bit64u newv = x[sd];
          bool eq;
          if (width == 1) {
            old &= 0xff;
            eq = old == (cmp & 0xff);
            newv &= 0xff;
          } else if (width == 2) {
            old &= 0xffff;
            eq = old == (cmp & 0xffff);
            newv &= 0xffff;
          } else if (width == 4) {
            old = (Bit64u)(Bit64s)(Bit32s) old;
            eq = (Bit32u) old == (Bit32u) cmp;
            newv &= 0xffffffff;
          } else {
            eq = old == cmp;
          }
          if (eq) {
            if (!wr_mem(x[sl], width, newv)) return;
          }
          // the reference model's CAS helpers do not emit trace mem rows.
          amo_clear_mem();
          set_dest(dd, old);
          return;
        }
      }
    }

    // ---- HL pair load/store forms (LinxISA v0.58 specification; exact masks from
    // linx_opcode_meta_gen.h) -------------------------------------------
    if (((raw >> 16) & 0xF) == 0x9) {
      unsigned code = (unsigned)((raw >> 28) & 7);
      unsigned sub = (unsigned)((raw >> 20) & 7);
      // Immediate pair loads: lbip/lbuip/lhip/lhuip/lwip/lwuip/ldip (+_u).
      // sub=1 scaled, sub=2 unscaled; code = b/h/w/d, code+4 = zero-ext.
      if ((sub == 1 || sub == 2) && code <= 6 && (raw & 0x3F) == 0x1E) {
        unsigned shift = code & 3;
        bool zext = code >= 4;
        unsigned width = 1u << shift;
        unsigned d0 = (unsigned)((raw >> 23) & 31);   // %RegDst0
        unsigned d1 = (unsigned)((raw >> 11) & 31);   // %RegDst1
        unsigned base = (unsigned)((raw >> 31) & 31); // %SrcL
        Bit64s simm17 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 6) & 0x1F, 5)) << 12) |
                                 ((raw >> 36) & 0xFFF));
        Bit64u addr0 = x[base] + ((Bit64u) simm17 << ((sub == 2) ? 0 : shift));
        Bit64u v0 = 0, v1 = 0;
        if (!rd_mem(addr0, width, &v0)) return;
        if (!rd_mem(addr0 + width, width, &v1)) return;
        if (width == 1) {
          if (zext) { v0 &= 0xff; v1 &= 0xff; }
          else { v0 = (Bit64u)(Bit64s)(Bit8s) v0; v1 = (Bit64u)(Bit64s)(Bit8s) v1; }
        } else if (width == 2) {
          if (zext) { v0 &= 0xffff; v1 &= 0xffff; }
          else { v0 = (Bit64u)(Bit64s)(Bit16s) v0; v1 = (Bit64u)(Bit64s)(Bit16s) v1; }
        } else if (width == 4) {
          if (zext) { v0 &= 0xffffffff; v1 &= 0xffffffff; }
          else { v0 = (Bit64u)(Bit64s)(Bit32s) v0; v1 = (Bit64u)(Bit64s)(Bit32s) v1; }
        }
        mem_data = v1;
        set_dest(d0, v0);
        set_dest(d1, v1);
        return;
      }
      // Immediate pair stores: sbip/ship/swip/sdip (+_u), sub=5.
      if (sub == 5 && code <= 7 && (raw & 0x3F) == 0x1E) {
        bool unscaled = (code & 4) != 0;
        unsigned shift = code & 3;
        unsigned width = 1u << shift;
        unsigned sd = (unsigned)((raw >> 31) & 31);   // %SrcD
        unsigned sd1 = (unsigned)((raw >> 6) & 31);   // %SrcD1
        unsigned base = (unsigned)((raw >> 36) & 31); // %SrcR
        Bit64s simm17 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 11) & 0x1F, 5)) << 12) |
                                 (((raw >> 23) & 31) << 7) |
                                 ((raw >> 41) & 0x7F));
        Bit64u addr0 = x[base] + ((Bit64u) simm17 << (unscaled ? 0 : shift));
        if (!wr_mem(addr0, width, x[sd])) return;
        if (!wr_mem(addr0 + width, width, x[sd1])) return;
        mem_data = x[sd1];
        return;
      }
    }
    {
      // Register pair loads ldp/lwp/lwup (mask per opcode meta table).
      const Bit64u lreg_mask = BX_CONST64(0x0000FFFF0000707F07FF);
      Bit64u lm = raw & lreg_mask;
      if (lm == BX_CONST64(0x00000000003009001E) ||
          lm == BX_CONST64(0x00000000002009001E) ||
          lm == BX_CONST64(0x00000000006009001E)) {
        unsigned d0 = (unsigned)((raw >> 23) & 31);
        unsigned d1 = (unsigned)((raw >> 11) & 31);
        unsigned base = (unsigned)((raw >> 31) & 31);
        unsigned idx = (unsigned)((raw >> 36) & 31);
        unsigned rtype = (unsigned)((raw >> 41) & 3);
        unsigned shamt = (unsigned)((raw >> 43) & 31);
        unsigned width = (lm == BX_CONST64(0x00000000003009001E)) ? 8 : 4;
        Bit64u addr0 = x[base] + (lx_srcr(x[idx], rtype, 0) << shamt);
        Bit64u v0 = 0, v1 = 0;
        if (!rd_mem(addr0, width, &v0)) return;
        if (!rd_mem(addr0 + width, width, &v1)) return;
        if (width == 4) {
          if (lm == BX_CONST64(0x00000000002009001E)) {   // lwp: signed
            v0 = (Bit64u)(Bit64s)(Bit32s) v0;
            v1 = (Bit64u)(Bit64s)(Bit32s) v1;
          } else {                                        // lwup: unsigned
            v0 &= 0xffffffff;
            v1 &= 0xffffffff;
          }
        }
        mem_data = v1;
        set_dest(d0, v0);
        set_dest(d1, v1);
        return;
      }
      // Register pair stores swp/sdp (+_u).
      const Bit64u sreg_mask = BX_CONST64(0x0000FFFF00007FFFF83F);
      Bit64u sm = raw & sreg_mask;
      if (sm == BX_CONST64(0x00000000002049001E) ||
          sm == BX_CONST64(0x00000000006049001E) ||
          sm == BX_CONST64(0x00000000003049001E) ||
          sm == BX_CONST64(0x00000000007049001E)) {
        unsigned sd = (unsigned)((raw >> 43) & 31);   // %SrcD_43_5
        unsigned sd1 = (unsigned)((raw >> 6) & 31);   // %SrcD1
        unsigned base = (unsigned)((raw >> 31) & 31); // %SrcL
        unsigned idx = (unsigned)((raw >> 36) & 31);  // %SrcR
        unsigned rtype = (unsigned)((raw >> 41) & 3);
        unsigned shamt = (unsigned)((raw >> 43) & 31); // overlaps SrcD
        unsigned width =
            ((sm & BX_CONST64(0x30000000)) == BX_CONST64(0x30000000)) ? 8 : 4;
        Bit64u addr0 = x[base] + (lx_srcr(x[idx], rtype, 0) << shamt);
        if (!wr_mem(addr0, width, x[sd])) return;
        if (!wr_mem(addr0 + width, width, x[sd1])) return;
        mem_data = x[sd1];
        return;
      }
    }



    if (low7 == LX_OP_BSTART) {
      unsigned grp = (w >> 8) & 0xF;
      unsigned b4 = (w >> 4) & 0xF;
      if (grp == 0 && funct == 1 && b4 == 8) {
        // hl_bstart_sys: mid-block marker / FALL header, queues preserved
        // (trans_hl_bstart_sys -> linx_begin_sys_header_target).
        if (cur_brtype != LX_BR_NONE) return;
        open_block_preserve(LX_BR_FALL, pc0 + (Bit64u)(simm29 * 2));
        return;
      }
      if (grp == 0 || grp == 1) {
        // std / fp families: funct 1=FALL 2=DIRECT 3=COND 4=CALL; all
        // route through linx_begin_header_target (trans_hl_bstart_std_*).
        unsigned bt;
        switch (funct) {
          case 1: bt = LX_BR_FALL; break;
          case 2: bt = LX_BR_DIRECT; break;
          case 3: bt = LX_BR_COND; break;
          case 4: bt = LX_BR_CALL; break;
          default:
            log_noop(raw, 6, pc0);
            return;
        }
        begin_header(pc0, 6, bt, pc0 + (Bit64u)(simm29 * 2));
        return;
      }
      log_noop(raw, 6, pc0);
      return;
    }
    if (low7 == 0x17) {
      // hl_lui: imm32 = raw[15:4] << 20 | raw[47:28] (%imm32 4:12 28:20);
      // the value is the immediate shifted into the HIGH 32 bits
      // (insn_numeric_058.h linx_hl_lui_value: imm32 << 32).
      Bit64u imm32 = (((raw >> 4) & 0xFFF) << 20) | ((raw >> 28) & 0xFFFFF);
      set_dest(rd, imm32 << 32);
      return;
    }
    if (low7 == 0x3b) {
      // hl.ssrget (funct 0, main[11:8] = 0) / hl.ssrset (funct 1).
      // ssrid = %ssr_id 4:12 36:12; index = low 12 bits (linx_ssr_low12).
      // The head bits[15:4] piece carries the manager-SSR bank nibble
      // (ignored in this flat bring-up model).  Legacy trapsave aliases
      // apply just like the 32-bit form - the kernel trap entry/exit
      // moves BPC/TPC through them (hl.ssrset 0xF0B before ACRE).
      unsigned ssrid = (raw >> 36) & 0xFFF;
      if (ssrid == 0xF0B) ssrid = LX_SSR_EBPC;
      else if (ssrid == 0xF0C) ssrid = LX_SSR_EBARG;
      else if (ssrid == 0xF0D) ssrid = LX_SSR_ETPC;
      else if (ssrid == 0xF0E) ssrid = LX_SSR_EBPCN;
      if (funct == 0) {
        if (ssrid == LX_SSR_CSTATE && cstate_watch < 48) {
          BX_INFO(("LinxISA: CSTATE get -> 0x" FMT_LL "x at pc=0x" FMT_LL "x (#%u)",
                   ssr[ssrid], pc0, ++cstate_watch));
        }
        Bit64u v = ssr_read_val(ssrid);
        dbg_note_ssr_access(ssrid, v, pc0, false);
        set_dest(rd, v);
        return;
      }
      if (funct == 1) {
        dbg_note_ssr_access(ssrid, x[ls], pc0, true);
        if (ssrid == LX_SSR_TTBR0 || ssrid == LX_SSR_TTBR1) {
          mmu_tlb_flush();
          if (ssrid == LX_SSR_TTBR0 && mmu_watch < 24) {
            BX_INFO(("LinxISA: TTBR0 <- 0x" FMT_LL "x at pc=0x" FMT_LL "x (#%u)",
                     x[ls], pc0, ++mmu_watch));
          }
          if (ssrid == LX_SSR_TTBR1 && mmu_watch < 24) {
            BX_INFO(("LinxISA: TTBR1/MMCONFIG <- 0x" FMT_LL "x at pc=0x" FMT_LL "x (#%u)",
                     x[ls], pc0, ++mmu_watch));
          }
        }
        if (ssrid == LX_SSR_TCR && tcr_watch < 24) {
          BX_INFO(("LinxISA: TCR <- 0x" FMT_LL "x at pc=0x" FMT_LL "x (#%u)",
                   x[ls], pc0, ++tcr_watch));
        }
        if (ssrid == LX_SSR_CSTATE && cstate_watch < 48) {
          BX_INFO(("LinxISA: CSTATE HLset <- 0x" FMT_LL "x (x[%u]=0x" FMT_LL "x) at pc=0x" FMT_LL "x (#%u)",
                   x[ls], ls, x[ls], pc0, ++cstate_watch));
        }
        ssr[ssrid] = x[ls];
        ssr_wrote(ssrid);
        return;
      }
      log_noop(raw, 6, pc0);
      return;
    }
    if (low7 == 0x15 || low7 == 0x35) {
      // HL ALU immediate (hl_addi/subi/andi/ori/xori + word forms).
      Bit64u uimm24 = (((raw >> 4) & 0xFFF) << 12) | ((raw >> 36) & 0xFFF);
      Bit64s simm24 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 4) & 0xFFF, 12)) << 12) |
                               ((raw >> 36) & 0xFFF));
      Bit64u r = 0;
      switch (funct) {
        case 0: r = x[ls] + uimm24; break;               // addi
        case 1: r = x[ls] - uimm24; break;               // subi
        case 2: r = x[ls] & (Bit64u) simm24; break;      // andi
        case 3: r = x[ls] | (Bit64u) simm24; break;      // ori
        case 4: r = x[ls] ^ (Bit64u) simm24; break;      // xori
        default:
          log_noop(raw, 6, pc0);
          return;
      }
      if (low7 == 0x35) r = (Bit64u)(Bit64s)(Bit32s) r;
      set_dest(rd, r);
      return;
    }
    if (low7 == 0x55) {
      // HL CMP immediate (hl_cmp_eqi..geui); result 0/1 to RegDst.
      Bit64u b = (funct == 6 || funct == 7)
                   ? ((((raw >> 4) & 0xFFF) << 12) | ((raw >> 36) & 0xFFF))
                   : (Bit64u)((Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 4) & 0xFFF, 12)) << 12) |
                                       ((raw >> 36) & 0xFFF)));
      set_dest(rd, (Bit64u) lx_cond(funct, x[ls], b));
      return;
    }
    if (low7 == LX_OP_MUL) {
      // hl_mul/mulu: dst0 = low, dst1 = high (%RegDst0 main[11:7],
      // %RegDst1 = raw[15:11]).
      Bit64u lo, hi;
      lx_mul128(x[ls], x[rs], funct == 0, &lo, &hi);
      set_dest(rd, lo);
      set_dest((raw >> 11) & 31, hi);
      return;
    }
    if (low7 == LX_OP_DIV) {
      // hl_div/divu/divw/divuw/rem/remu/remw/remuw:
      // dst0 = quotient, dst1 = remainder; div0 -> quot 0, rem lhs;
      // overflow -> quot lhs, rem 0.
      Bit64s a = (Bit64s) x[ls], b = (Bit64s) x[rs];
      bool word = (funct == 2 || funct == 3 || funct == 6 || funct == 7);
      bool uns = (funct == 1 || funct == 3 || funct == 5 || funct == 7);
      Bit64s qv = 0, rv = word ? (Bit64s)(Bit32s) x[ls] : a;
      if (uns) {
        Bit64u au = x[ls], bu = x[rs];
        if (word) { au = (Bit32u) au; bu = (Bit32u) bu; }
        if (bu != 0) {
          qv = (Bit64s)(au / bu);
          rv = (Bit64s)(au % bu);
        }
      } else {
        Bit64s al = word ? (Bit64s)(Bit32s) x[ls] : (Bit64s) x[ls];
        Bit64s bl = word ? (Bit64s)(Bit32s) x[rs] : (Bit64s) x[rs];
        if (bl != 0) {
          if (al == (word ? (Bit64s)(Bit32s) 0x80000000 : (Bit64s) 0x8000000000000000LL) &&
              bl == -1) {
            qv = al;
            rv = 0;
          } else {
            qv = al / bl;
            rv = al % bl;
          }
        }
      }
      if (word) {
        qv = (Bit64s)(Bit32s) qv;
        rv = (Bit64s)(Bit32s) rv;
      }
      set_dest(rd, (Bit64u) qv);
      set_dest((raw >> 11) & 31, (Bit64u) rv);
      return;
    }
    if (low7 == LX_OP_PCR_L) {
      // HL PC-relative loads (hl_lb_pcr..hl_ld_pcr): byte-scaled offset.
      // Load the funct-selected width (lb/lh/lw/ld + .u forms).
      Bit64u v = 0;
      unsigned w2 = (funct == 0 || funct == 4) ? 1
                    : (funct == 1 || funct == 5) ? 2
                    : (funct == 2 || funct == 6) ? 4 : 8;
      if (!rd_mem(pc0 + (Bit64u) simm29, w2, &v)) return;
      switch (funct) {
        case 0: v = (Bit64u)(Bit64s)(Bit8s) v; break;
        case 1: v = (Bit64u)(Bit64s)(Bit16s) v; break;
        case 2: v = (Bit64u)(Bit64s)(Bit32s) v; break;
        case 3: break;
        case 4: v &= 0xff; break;
        case 5: v &= 0xffff; break;
        case 6: v &= 0xffffffff; break;
        default:
          log_noop(raw, 6, pc0);
          return;
      }
      mem_data = v;     // trace records the architectural (extended) value
      set_dest(rd, v);
      return;
    }
    if (low7 == LX_OP_PCR_S) {
      // HL PC-relative stores (hl_sb_pcr..hl_sd_pcr): simm29s =
      // sext12(raw[15:4])<<17 | raw[27:23]<<12 | raw[47:36]
      // (simm_4_s12_23_5_36_12).  SrcL = raw[35:31].
      Bit64s simm29s = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 4) & 0xFFF, 12)) << 17) |
                                (((raw >> 23) & 31) << 12) |
                                ((raw >> 36) & 0xFFF));
      unsigned width = (funct == 0) ? 1 : (funct == 1) ? 2
                       : (funct == 2) ? 4 : 8;
      if (funct > 3) { log_noop(raw, 6, pc0); return; }
      if (!wr_mem(pc0 + (Bit64u) simm29s, width, x[ls])) return;
      return;
    }
    if (low12 == 0x507) {
      // hl_setret: ra = pc + imm32 * 2 (records ra_set like
      // linx_setret_common).
      Bit64u imm32 = (((raw >> 4) & 0xFFF) << 20) | ((raw >> 28) & 0xFFFFF);
      set_dest(10, pc0 + (imm32 << 1));
      ra_set = true;
      return;
    }
    if (low7 == LX_OP_ADDTPC) {
      // hl_addtpc: page_offset = sext32(imm32) << 12; RegDst == RA
      // re-routes to SETRET (ra = pc + imm32 * 2).
      Bit64u imm32 = (((raw >> 4) & 0xFFF) << 20) | ((raw >> 28) & 0xFFFFF);
      if (rd == 10) {
        set_dest(10, pc0 + (imm32 << 1));
        ra_set = true;
        return;
      }
      Bit64s po = (Bit64s)(Bit32s) imm32;
      set_dest(rd, pc0 + ((Bit64u) po << 12));
      return;
    }
    {
      // HL single loads (LinxISA v0.58 specification / opcode meta): match
      // (code<<28)|(sub<<20)|0x9<<16 with tail 0x0e plain, 0x2e pr,
      // 0x3e po.  code 0..3 = b/h/w/d, 4..6 = lbu/lhu/lwu; sub 1 =
      // scaled, 2 = unscaled.  Plain loads carry a 22-bit immediate;
      // pr/po carry simm17 plus a RegDst1 writeback address.
      unsigned code = (unsigned)((raw >> 28) & 7);
      unsigned sub = (unsigned)((raw >> 20) & 7);
      unsigned tail = (unsigned)(raw & 0x3F);
      if (code <= 6 && (sub == 1 || sub == 2) &&
          (tail == 0x0E || tail == 0x2E || tail == 0x3E)) {
        unsigned shift = code & 3;
        unsigned width = 1u << shift;
        bool zext = code >= 4;
        bool unscaled = (sub == 2);
        bool wb = (tail != 0x0E);
        bool pre = (tail == 0x2E);
        unsigned d0 = wb ? (unsigned)((raw >> 23) & 31) : rd;
        unsigned d1 = wb ? (unsigned)((raw >> 11) & 31) : 0;
        unsigned base = ls;                        // %SrcL bits35..31
        Bit64s simm = wb
            ? (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 6) & 0x1F, 5)) << 12) |
                       ((raw >> 36) & 0xFFF))
            : (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 6) & 0x3FF, 10)) << 12) |
                       ((raw >> 36) & 0xFFF));
        Bit64u off = ((Bit64u) simm << (unscaled ? 0 : shift));
        Bit64u wbv = x[base] + off;
        Bit64u addr = pre ? wbv : x[base];
        Bit64u v = 0;
        if (!rd_mem(addr, width, &v)) return;
        if (width == 1) v = zext ? (v & 0xff) : (Bit64u)(Bit64s)(Bit8s) v;
        else if (width == 2) v = zext ? (v & 0xffff) : (Bit64u)(Bit64s)(Bit16s) v;
        else if (width == 4) v = zext ? (v & 0xffffffff) : (Bit64u)(Bit64s)(Bit32s) v;
        mem_data = v;     // trace records the architectural (extended) value
        set_dest(d0, v);
        if (wb) set_dest(d1, wbv);
        return;
      }
    }
    if (low7 == LX_OP_STORE_I && ((hw >> 4) & 3) >= 2) {
      // HL store immediate with pre/post-index writeback (v0.58 forms
      // hl_sbi/shi/swi/sdi[_u]_po/pr).  reference model:
      //   wb  = SrcR + sext(simm17) << shift
      //   mem = pre ? wb : SrcR
      //   RegDst1 = wb            (queue destinations 30/31 push)
      unsigned form = (hw >> 4) & 3;          // 2 = pre, 3 = post
      unsigned wbreg = (hw >> 11) & 31;       // %RegDst1 11:5
      bool unscaled = (funct & 4) != 0;
      unsigned width = 1u << (funct & 3);
      unsigned shift = unscaled ? 0u : (funct & 3);
      Bit64s simm17 = (Bit64s)((((Bit64u)(Bit64s) lx_sext((raw >> 6) & 0x1F, 5)) << 12) |
                               (((raw >> 23) & 0x1F) << 7) |
                               ((raw >> 41) & 0x7F));
      Bit64u off = ((Bit64u) simm17 << shift);
      Bit64u base = x[rs];
      Bit64u wbv = base + off;
      Bit64u addr = (form == 2) ? wbv : base;
      if (!wr_mem(addr, width, x[ls])) return;
      mem_data = x[ls];
      set_dest(wbreg, wbv);
      return;
    }
    // Any other 6-byte main part is a plain scalar instruction in HL
    // form (hl.sdi, hl.swapd, hl.fentry...): fall through to the scalar
    // decoder below, which dispatches on the same main-part fields.
    // pc has already advanced past the full 6-byte instruction.
  }

  // ---- 4-byte scalar instruction --------------------------------------
  if ((w & 0x000fffff) == LX_ACRC_LOW20 && (w >> 24) == 0) {
    // ACRC service request (trans_acrc / reference model linx_service_request).
    // With a kernel EVBASE installed this must be delivered as a SYSCALL
    // trap (ACR2 -> ACR1) for the Linux trap handler; the bring-up
    // syscall shim only applies to firmware self-tests.
    unsigned req = (w >> 20) & 0xF;       // %acr_type 20:4
    if (ssr[LX_SSR_EVBASE] == 0) {
      cur_tb_exit = true;
      do_syscall(pc0);
      x[0] = 0;
      return;
    }
    unsigned src_acr = (unsigned)(ssr[LX_SSR_CSTATE] & 0xF);
    bool req_ok = (src_acr == 2) ? (req <= 2)
                : (src_acr == 1) ? (req == 0 || req == 2)
                : false;
    if (!req_ok) {
      halt_unknown(w, 4, pc0);
      return;
    }
    // Bring-up rule: ACRC must be followed by BSTOP/C.BSTOP (0x0000).
    Bit16u nh = 0;
    if (!fetch16(pc0 + 4, &nh) || nh != 0) {
      BX_INFO(("LinxISA: ACRC without BSTOP at pc=0x" FMT_LL "x next=0x%04x",
               pc0, nh));
    }
    cur_tb_exit = true;
    mmu_fault_cause = req;                // TRAPNO cause = request type
    if (!deliver_trap(LX_TRAPNUM_SYSCALL, true, req, pc0, pc0 + 4,
                      true, true))        // is_trap, BI
      halt_clean(125);
    return;
  }
  if ((w & 0x000fffff) == LX_ACRC_LOW20 && (w >> 24) == 1) {
    // ACRE (reference model linx_acr_enter): trap return / ACR handoff.
    // resume = BPC for breakpoints, else (BI ? TPC : BPC); the handler
    // rewrites BPC/TPC through the trapsave aliases to divert the resume
    // (exception-table fixup).  RRA 0 resets block state, RRA 1 restores
    // the queues from EBARG.  Same-ACR returns (bring-up) only restore.
    unsigned rra = (w >> 20) & 0xF;
    Bit64u trapno = ssr[LX_SSR_TRAPNO];
    Bit64u ecstate = ssr[LX_SSR_ECSTATE];
    bool bi = (ecstate & LX_ECSTATE_BI_BIT) != 0;
    Bit64u resume_bpc = ssr[LX_SSR_EBPC];
    Bit64u resume_tpc = ssr[LX_SSR_ETPC];
    Bit64u resume_pc = ((trapno & 0x3F) == LX_TRAPNUM_SW_BREAKPOINT)
                         ? resume_bpc
                         : (bi ? resume_tpc : resume_bpc);
    {
      static int warn_trace = -1;
      if (warn_trace < 0) {
        const char *v = getenv("LINX_BOCHS_WARN_TRACE");
        warn_trace = (v != NULL && v[0] != '\0' &&
                      strcmp(v, "0") != 0) ? 1 : 0;
      }
      if (warn_trace && (trapno & 0x3F) == LX_TRAPNUM_SW_BREAKPOINT) {
        static unsigned wn = 0;
        if (wn < 24) {
          wn++;
          BX_INFO(("LinxISA warn-out #%u ecstate=0x" FMT_LL "x bi=%u "
                   "bpc=0x" FMT_LL "x tpc=0x" FMT_LL "x bpcn=0x" FMT_LL
                   "x resume=0x" FMT_LL "x cstate=0x" FMT_LL "x",
                   wn, ecstate, bi ? 1u : 0u, resume_bpc, resume_tpc,
                   (Bit64u) ssr[LX_SSR_EBPCN], resume_pc,
                   (Bit64u) ssr[LX_SSR_CSTATE]));
        }
      }
    }
    {
      // Opt-in user syscall return trace (LINX_BOCHS_SYSCALL_TRACE=1):
      // a7 = syscall number, a0 = kernel return value (restored GPR).
      static int syscall_trace = -1;
      if (syscall_trace < 0) {
        const char *v = getenv("LINX_BOCHS_SYSCALL_TRACE");
        syscall_trace = (v != NULL && v[0] != '\0' &&
                         strcmp(v, "0") != 0) ? 1 : 0;
      }
      if (syscall_trace && (trapno & 0x3F) == LX_TRAPNUM_SYSCALL &&
          (ecstate & 0xF) == 2) {
        static unsigned stn = 0;
        unsigned nr = (unsigned) x[9];
        bool interesting = (nr == 220 || nr == 221 || nr == 281 || nr == 435);
        if (stn < 2500 || interesting) {
          if (!interesting || stn < 2540) {
            BX_INFO(("LinxISA sysret #%u pc=0x" FMT_LL "x a7=%u a0=0x"
                     FMT_LL "x a1=0x" FMT_LL "x a2=0x" FMT_LL "x%s",
                     ++stn, resume_pc, nr, x[2], x[3], x[4],
                     interesting ? " <exec>" : ""));
          } else {
            stn++;
          }
        }
      }
    }
    if (rra == 0) {
      for (unsigned i = 24; i < 32; i++) x[i] = 0;
      bstart_target = 0;
      flags &= ~BX_CONST64(1);
      tgt_modified = false;
      ra_set = false;
      fused_icall_valid = false;
    } else if (rra == 1) {
      // linx_restore_bstate_from_ebarg: T/U queues (blocktype/lb/lc are
      // annotation-only in this model).
      for (unsigned i = 0; i < 4; i++) {
        x[24 + i] = ssr[LX_SSR_BARG_TQ0 + i];
        x[28 + i] = ssr[LX_SSR_BARG_UQ0 + i];
      }
    }
    // reference model linx_acr_enter: the return path installs the saved
    // ECSTATE (PT_CSTATE) before ACRE; ACRE makes it the live CSTATE.
    ssr[LX_SSR_CSTATE] = ecstate & ~LX_ECSTATE_BI_BIT;
    cur_brtype = LX_BR_NONE;
    cur_tb_exit = true;         // NORETURN in the reference model: ends the block
    pc = resume_pc;
    return;
  }
  if ((w & 0x0fffffff) == LX_EBREAK_LOW24) {
    // EBREAK: software breakpoint trap (do_trap_break).  Firmware
    // self-tests (no EVBASE installed) still halt cleanly.
    if (!deliver_trap(LX_TRAPNUM_SW_BREAKPOINT, true, pc0, pc0, pc0 + 4,
                      false, false)) {
      BX_INFO(("LinxISA: ebreak at pc=0x" FMT_LL "x (self-test complete, "
               "syscalls=%u)", pc0, syscall_count));
      halt_clean(0);
    }
    return;
  }
  if (w == 0x00000001) {
    // bstop: block terminator (LinxISA v0.58 specification line 210).
    commit_block(pc0 + 4);
    cur_tb_exit = true;
    return;
  }

  if (low7 == LX_OP_BSTART) {
    // 4-byte block heads (LinxISA v0.58 specification lines 115-131).  The SYS marker
    // is bits[7:4] == 8 (bstart_sys = 0x00001081); FALL is 0x1001.
    unsigned b8 = (w >> 8) & 0xF;
    unsigned b4 = (w >> 4) & 0xF;
    if ((w & 0xF83FFFFF) == 0x50166001) {
      // start_icall_32 (LinxISA v0.58 specification line 120): fused BSTART.ICALL.
      // Durable snapshot of the retiring BARG target; RA = pc+2+uimm5*2
      // (reference model trans_start_icall_32).  uimm5 = bits[26:22].
      if (!head_entry(pc0, 4)) return;
      open_block(LX_BR_ICALL, 0);
      fused_icall_target = bstart_target;
      fused_icall_valid = true;
      tgt_modified = true;              // block_begin(ICALL) marks snapshot
      set_dest(10, pc0 + 2 + (Bit64u)(((w >> 22) & 0x1F) << 1));
      ra_set = true;
      return;
    }
    if (funct == 1 && b8 == 0 && b4 == 8) {
      // bstart_sys: mid-block marker / FALL header, queues preserved.
      if (cur_brtype != LX_BR_NONE) return;
      open_block_preserve(LX_BR_FALL, 0);
      return;
    }
    unsigned bt;
    if (funct == 1 && b8 == 0 && b4 == 0) {
      // bstart_fall (0x1001): shared linx_begin_header_target semantics
      // (B.CATR annotation / uaccess fixup-header special cases).
      begin_header(pc0, 4, LX_BR_FALL, 0);
      return;
    }
    if (funct == 1 && b8 == 1 && b4 == 0) {
      // bstart_fp_fall (0x1101, b16=1) / bstart_fp_ind (0x5101, b16=5) /
      // bstart_fp_ret (0x7101, b16=7) - all route through
      // linx_begin_header_target.
      unsigned b16 = (w >> 16) & 0xF;
      if (b16 == 1) { begin_header(pc0, 4, LX_BR_FALL, 0); return; }
      if (b16 == 5) { begin_header(pc0, 4, LX_BR_IND, 0); return; }
      if (b16 == 7) { begin_header(pc0, 4, LX_BR_RET, 0); return; }
      log_noop(w, 4, pc0);
      return;
    }
    if (funct == 1 && b8 == 1 && b4 == 8) {
      // Tile markers (bstart_tadd etc.): annotation-only markers.
      return;
    }
    if (funct == 2 && b8 == 1 && b4 == 1) {
      // bstart_fp_direct.
      Bit64s fs = lx_sext((w >> 15) & 0x1FFFF, 17);
      begin_header(pc0, 4, LX_BR_DIRECT, pc0 + (Bit64u)(fs * 2));
      return;
    }
    if (funct == 3 && b8 == 1 && b4 == 1) {
      // bstart_fp_cond.
      Bit64s fs = lx_sext((w >> 15) & 0x1FFFF, 17);
      begin_header(pc0, 4, LX_BR_COND, pc0 + (Bit64u)(fs * 2));
      return;
    }
    if (funct == 2 && b8 == 0 && b4 == 0) bt = LX_BR_DIRECT; // bstart_direct
    else if (funct == 3 && b8 == 0 && b4 == 0) bt = LX_BR_COND; // bstart_cond
    else if (funct == 4 && b8 == 0 && b4 == 0) bt = LX_BR_CALL; // (no scalar
                                                            //  pattern; like
                                                            //  CALL)
    else if (funct == 5 && b8 == 0 && b4 == 0) bt = LX_BR_IND;  // bstart_ind
    else if (funct == 7 && b8 == 0 && b4 == 0) bt = LX_BR_RET;  // bstart_ret
    else {
      // Other funct-0 heads: no-op.
      if (funct == 0) return;
      log_noop(w, 4, pc0);
      return;
    }
    Bit64s simm17 = lx_sext((w >> 15) & 0x1FFFF, 17); // %simm17 15:s17
    if (!head_entry(pc0, 4)) return;
    open_block(bt, pc0 + (Bit64u)(simm17 * 2));
    return;
  }
  if (low7 == 0x11) {
    // bstart_split_direct: 25-bit halfword-scaled target in bits[31:7].
    // (The fused-call probe above intercepts the HL.BSTART.CALL form.)
    // A following setret reclassifies the block as CALL
    // (reference model trans_bstart_split_direct / linx_is_setret_at_pc).
    Bit64s simm25 = lx_sext((w >> 7) & 0x1FFFFFF, 25);
    Bit32u nw = 0;
    unsigned nlen = 0;
    unsigned bt = LX_BR_DIRECT;
    if (peek_next_insn(pc0 + 4, &nw, &nlen)) {
      if (nlen == 4 && (nw & 0xFFF) == 0x507) bt = LX_BR_CALL;
    }
    begin_header(pc0, 4, bt, pc0 + (Bit64u)(simm25 * 2));
    return;
  }
  if (low7 == 0x21) {
    // bstart_split_cond.
    Bit64s simm25 = lx_sext((w >> 7) & 0x1FFFFFF, 25);
    begin_header(pc0, 4, LX_BR_COND, pc0 + (Bit64u)(simm25 * 2));
    return;
  }
  if (low7 == LX_OP_FENTRY) {
    // Function entry/exit macro instructions (LinxISA v0.58 specification lines
    // 366-375; reference model linx_template_fentry_impl / fret_*).
    Bit64u stacksize = (((Bit64u)((w >> 7) & 31)) << 10) |
                       (((Bit64u)((w >> 25) & 0x7f)) << 3);
    unsigned begin = ls;              // %fentry_begin 15:5
    unsigned end = rs;                // %fentry_end 20:5
    if (!head_entry(pc0, 4)) return;
    if (funct == 0) {                 // fentry
      if (diag_probes_enabled() &&
          ((Bit64u) pc0 & BX_CONST64(0xffffffff)) == BX_CONST64(0x801f9362)) {
        static unsigned bs_probe = 0;
        if (bs_probe < 64) {
          BX_INFO(("LinxISA probe __bitmap_set map=0x" FMT_LL "x start=0x"
                   FMT_LL "x len=0x" FMT_LL "x ra=0x" FMT_LL "x sp=0x"
                   FMT_LL "x (#%u)",
                   x[2], x[3], x[4], x[10], x[1], ++bs_probe));
        }
      }
      if (diag_probes_enabled() &&
          ((Bit64u) pc0 & BX_CONST64(0xffffffff)) == BX_CONST64(0x8000a718)) {
        static bool restart_dumped = false;
        if (!restart_dumped) {
          restart_dumped = true;
          BX_INFO(("LinxISA restart: cycle=%llu instr=%llu pc=0x" FMT_LL "x "
                   "ra=0x" FMT_LL "x sp=0x" FMT_LL "x a0=0x" FMT_LL "x "
                   "a1=0x" FMT_LL "x",
                   (unsigned long long) ctrace_cycle,
                   (unsigned long long) cur_insn, pc0, x[10], x[1], x[2], x[3]));
          dump_state();
          {
            unsigned rn2 = trace_count < 64 ? trace_count : 64;
            BX_INFO(("LinxISA restart ring (%u):", rn2));
            for (unsigned i = 0; i < rn2; i++) {
              unsigned idx = (trace_count - rn2 + i) % 64;
              BX_INFO(("  pc=0x" FMT_LL "x len=%u hw=0x%04x br=%u fl=%u",
                       trace_pc[idx], trace_len[idx], trace_hw[idx],
                       trace_br[idx], (unsigned) trace_fl[idx]));
            }
            unsigned sa = cur_access;
            cur_access = 0;
            for (unsigned i = 0; i < 32; i += 4) {
              Bit64u v0 = 0, v1 = 0, v2 = 0, v3 = 0;
              bx_phy_address p0 = 0, p1 = 0, p2 = 0, p3 = 0;
              translate(x[1] + i * 8, &p0);
              translate(x[1] + (i + 1) * 8, &p1);
              translate(x[1] + (i + 2) * 8, &p2);
              translate(x[1] + (i + 3) * 8, &p3);
              if (machine_ != NULL) {
                diag_read_phys(p0, 8, (Bit8u *) &v0);
                diag_read_phys(p1, 8, (Bit8u *) &v1);
                diag_read_phys(p2, 8, (Bit8u *) &v2);
                diag_read_phys(p3, 8, (Bit8u *) &v3);
              }
              BX_INFO(("  stk[%02u]=%016llx %016llx %016llx %016llx",
                       i, (unsigned long long) v0, (unsigned long long) v1,
                       (unsigned long long) v2, (unsigned long long) v3));
            }
            cur_access = sa;
            mmu_fault_cause = 0;
          }
          fflush(NULL);
          static Bit8u scanbuf[1 << 20];
          static const char *keys[] = {
            "Kernel panic", "No working init", "Attempted to kill init",
            "not syncing", "Run /init as init", "Freeing unused kernel",
            "exitcode=0x", "initramfs", "Linux version", "Machine model"
          };
          unsigned hits = 0;
          for (Bit64u base = 0; base < BX_CONST64(0x20000000) && hits < 10;
               base += sizeof scanbuf) {
            if (machine_ == NULL ||
                !diag_read_phys((bx_phy_address) base,
                                (unsigned) sizeof scanbuf, scanbuf))
              continue;
            for (unsigned k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
              const char *key = keys[k];
              unsigned klen = (unsigned) strlen(key);
              for (unsigned i = 0; i + klen < sizeof scanbuf && hits < 10; i++) {
                bool hit = true;
                for (unsigned j = 0; j < klen; j++) {
                  if (scanbuf[i + j] != (Bit8u) key[j]) { hit = false; break; }
                }
                if (!hit) continue;
                char txt[257];
                unsigned start = (i > 128) ? i - 128 : 0;
                unsigned n = 0;
                for (; n < 256 && start + n < sizeof scanbuf; n++) {
                  Bit8u c = scanbuf[start + n];
                  txt[n] = (c >= 32 && c < 127) ? (char) c : '.';
                }
                txt[n] = 0;
                BX_INFO(("LinxISA panic-scan '%s' @pa=0x" FMT_LL "x: %s",
                         key, base + start, txt));
                hits++;
              }
            }
          }
          if (hits == 0)
            BX_INFO(("LinxISA panic-scan: no message found"));
          {
            Bit8u gb[8];
            Bit64u ibp = 0, ibp_pa = 0;
            if (machine_ != NULL &&
                diag_read_phys((bx_phy_address) BX_CONST64(0xaa47f0),
                               8, gb)) {
              for (unsigned bi = 0; bi < 8; bi++)
                ibp |= (Bit64u) gb[bi] << (8 * bi);
            }
            if (machine_ != NULL &&
                diag_read_phys((bx_phy_address) BX_CONST64(0xaa47f8),
                               8, gb)) {
              for (unsigned bi = 0; bi < 8; bi++)
                ibp_pa |= (Bit64u) gb[bi] << (8 * bi);
            }
            BX_INFO(("LinxISA dtb: initial_boot_params=0x" FMT_LL "x pa=0x"
                     FMT_LL "x", ibp, ibp_pa));
            if (ibp != 0) {
              bx_phy_address pa;
              Bit8u db[32];
              cur_access = 0;
              if (translate(ibp, &pa) && machine_ != NULL &&
                  diag_read_phys(pa, 32, db)) {
                BX_INFO(("LinxISA dtb: va=0x" FMT_LL "x pa=0x" FMT_LL
                         "x bytes=%02x%02x%02x%02x %02x%02x%02x%02x "
                         "%02x%02x%02x%02x %02x%02x%02x%02x",
                         ibp, (Bit64u) pa, db[0], db[1], db[2], db[3],
                         db[4], db[5], db[6], db[7], db[8], db[9], db[10],
                         db[11], db[12], db[13], db[14], db[15]));
              } else {
                BX_INFO(("LinxISA dtb: translate/read failed for 0x" FMT_LL
                         "x", ibp));
              }
              cur_access = 0;
              if (translate(ibp_pa, &pa) && machine_ != NULL &&
                  diag_read_phys(pa, 32, db)) {
                BX_INFO(("LinxISA dtb: pa-va=0x" FMT_LL "x pa=0x" FMT_LL
                         "x bytes=%02x%02x%02x%02x %02x%02x%02x%02x "
                         "%02x%02x%02x%02x %02x%02x%02x%02x",
                         ibp_pa, (Bit64u) pa, db[0], db[1], db[2], db[3],
                         db[4], db[5], db[6], db[7], db[8], db[9], db[10],
                         db[11], db[12], db[13], db[14], db[15]));
              }
            }
          }
          // Dump printable runs from the static printk buffer
          // (__log_buf @VA 0xffffffff80cb0168, 0x20000 bytes).
          {
            BX_INFO(("LinxISA logbuf: read start"));
            static Bit8u logbuf[0x20000];
            bool ok = (machine_ != NULL &&
                diag_read_phys((bx_phy_address) BX_CONST64(0xcb0168),
                               (unsigned) sizeof logbuf, logbuf));
            BX_INFO(("LinxISA logbuf: read done ok=%u b0=%02x b1=%02x",
                     ok ? 1u : 0u, ok ? logbuf[0] : 0, ok ? logbuf[1] : 0));
            if (ok) {
              BX_INFO(("LinxISA logbuf: scan begin"));
              static char all[60000];
              unsigned an = 0;
              char run[256];
              unsigned rn = 0, printed = 0;
              for (unsigned i = 0; i < sizeof logbuf && printed < 4000; i++) {
                Bit8u c = logbuf[i];
                bool pr = (c >= 32 && c < 127);
                if (pr) {
                  if (rn < sizeof(run) - 1) run[rn++] = (char) c;
                } else if (c == 10 && rn > 0) {
                  run[rn++] = ' ';
                } else {
                  if (rn >= 24) {
                    if (an + rn + 2 >= sizeof(all)) {
                      unsigned drop = 16384;
                      if (drop > an) drop = an;
                      memmove(all, all + drop, an - drop);
                      an -= drop;
                    }
                    for (unsigned j = 0; j < rn; j++) all[an++] = run[j];
                    all[an++] = '|';
                    printed++;
                  }
                  rn = 0;
                }
              }
              all[an] = 0;
              BX_INFO(("LinxISA logbuf[%u]:", printed));
              for (unsigned off = 0; off < an; off += 400) {
                char piece[401];
                unsigned pn = (an - off > 400) ? 400 : (an - off);
                for (unsigned j = 0; j < pn; j++) piece[j] = all[off + j];
                piece[pn] = 0;
                BX_INFO(("LinxISA logbuf[%u]: %s", off, piece));
              }
              fflush(NULL);
            }
          }
        }
      }
      if (diag_probes_enabled() &&
          ((Bit64u) pc0 & BX_CONST64(0xffffffff)) == BX_CONST64(0x800cc0c6)) {
        static unsigned sb_probe = 0;
        if (sb_probe < 64) {
          Bit64u ptrv = 0, bmv = 0;
          bx_phy_address pa;
          Bit8u pb[8];
          cur_access = 0;
          if (translate(x[1] + 104, &pa) && machine_ != NULL &&
              diag_read_phys(pa, 8, pb)) {
            for (unsigned bi = 0; bi < 8; bi++)
              ptrv |= (Bit64u) pb[bi] << (8 * bi);
            cur_access = 0;
            if (translate(ptrv + 56, &pa) && machine_ != NULL &&
                diag_read_phys(pa, 8, pb)) {
              for (unsigned bi = 0; bi < 8; bi++)
                bmv |= (Bit64u) pb[bi] << (8 * bi);
            }
          }
          BX_INFO(("LinxISA probe set_bit nr=0x" FMT_LL "x addr=0x" FMT_LL
                   "x ra=0x" FMT_LL "x sp=0x" FMT_LL "x ptr=0x" FMT_LL
                   "x bm=0x" FMT_LL "x (#%u)",
                   x[2], x[3], x[10], x[1], ptrv, bmv, ++sb_probe));
        }
      }
      if (stacksize != 0) {
        if (!fentry_save(begin, end, stacksize)) return;
      }
      open_block(LX_BR_FALL, 0);
      cur_tb_exit = true;
      return;
    }
    if (funct == 1) {                 // fexit
      Bit64u old_sp = x[1];
      // reference model fexit order: SP write (trace_wb) first, then register
      // restores from the frame below the restored SP (each traces wb;
      // the last restored register wins).
      if (stacksize != 0) {
        set_dest(1, old_sp + stacksize);
        if (!frame_restore(begin, end, old_sp + stacksize)) return;
      }
      open_block(LX_BR_FALL, 0);
      cur_tb_exit = true;
      return;
    }
    if (funct == 2) {                 // fret_ra: restore, sp +=, pc = ra
      Bit64u retRa = x[10];
      Bit64u old_sp = x[1];
      if (stacksize != 0) {
        set_dest(1, old_sp + stacksize);
        if (!frame_restore(begin, end, old_sp + stacksize)) return;
      }
      cur_brtype = LX_BR_NONE;
      pc = retRa;
      cur_tb_exit = true;
      return;
    }
    if (funct == 3) {                 // fret_stk: restore (begin=10), pc = ra
      Bit64u old_sp = x[1];
      if (stacksize != 0) {
        set_dest(1, old_sp + stacksize);
        if (!frame_restore(begin, end, old_sp + stacksize)) return;
      }
      cur_brtype = LX_BR_NONE;
      pc = x[10];
      cur_tb_exit = true;
      return;
    }
    log_noop(w, 4, pc0);
    return;
  }
  if (low7 == LX_OP_MTMPL) {
    // Restartable memory templates (mcopy/mset; esave/ercov skipped).
    if (funct <= 1) {
      if (!head_entry(pc0, 4)) return;
      cur_tb_exit = true;
      if (!template_step(pc0)) return;
      x[0] = 0;
      return;
    }
    log_noop(w, 4, pc0);
    return;
  }
  if (low12 == 0x507) {
    // setret (addtpc alias with RegDst=RA): ra = pc + uimm20 * 2.
    // linx_setret_common also records the call continuation (ra_set).
    Bit32u uimm = (w >> 12) & 0xfffff;
    set_dest(10, pc0 + ((Bit64u) uimm << 1));
    ra_set = true;
    return;
  }
  if (low7 == LX_OP_ADDTPC) {
    // addtpc: page_offset = sext20(imm20) << 12 (trans_addtpc).
    Bit64s po = lx_sext((w >> 12) & 0xfffff, 20);
    set_dest(rd, pc0 + ((Bit64u) po << 12));
    return;
  }
  if (low7 == LX_OP_SYSOP) {
    // System/block ops sharing low7 = 0x2b.
    if (funct == 7 && rs == 3) {
      // tlb_iall: flush the whole translation cache (reference model
      // linx_tlb_iall -> linx_mmu_cache_flush).
      mmu_tlb_flush();
      ctrace_skip = true;
      return;
    }
    if (funct == 7 || funct == 0) {
      // bwi / tlb_ia / tlb_iv / tlb_iav / tile markers: tlb_ia/iv/iav
      // flush the translation cache too (linx_tlb_ia/iv/iav).
      mmu_tlb_flush();
      ctrace_skip = true;
      return;
    }
    log_noop(w, 4, pc0);
    return;
  }
  if (low7 == LX_OP_PCR_L) {
    // 4-byte PC-relative loads (lb_pcr..ld_pcr): simm17 = sext17(w[31:15]),
    // byte-scaled offset (trans_ld_pcr).  Width follows funct.
    Bit64s simm17 = lx_sext((w >> 15) & 0x1FFFF, 17);
    Bit64u v = 0;
    unsigned w2 = (funct == 0 || funct == 4) ? 1
                  : (funct == 1 || funct == 5) ? 2
                  : (funct == 2 || funct == 6) ? 4 : 8;
    if (!rd_mem(pc0 + (Bit64u) simm17, w2, &v)) return;
    switch (funct) {
      case 0: v = (Bit64u)(Bit64s)(Bit8s) v; break;
      case 1: v = (Bit64u)(Bit64s)(Bit16s) v; break;
      case 2: v = (Bit64u)(Bit64s)(Bit32s) v; break;
      case 3: break;
      case 4: v &= 0xff; break;
      case 5: v &= 0xffff; break;
      case 6: v &= 0xffffffff; break;
      default:
        halt_unknown(w, 4, pc0);
        return;
    }
    mem_data = v;     // trace records the architectural (extended) value
    set_dest(rd, v);
    return;
  }
  if (low7 == LX_OP_PCR_S) {
    // 4-byte PC-relative stores (sb_pcr..sd_pcr): simm17 = sext17 of
    // ((w[11:7] << 12) | w[31:20]) after the encodePcr17Store remap
    // (linx_decode_pcr17_store_imm).  SrcL = w[19:15].
    Bit64u enc = (((Bit64u)((w >> 7) & 31)) << 12) | ((w >> 20) & 0xFFF);
    Bit64s simm17 = lx_sext(enc, 17);
    unsigned width = (funct == 0) ? 1 : (funct == 1) ? 2
                     : (funct == 2) ? 4 : 8;
    if (funct > 3) { halt_unknown(w, 4, pc0); return; }
    if (!wr_mem(pc0 + (Bit64u) simm17, width, x[ls])) return;
    return;
  }
  if (low7 == 0x3b) {
    // 4-byte SSR access (LinxISA v0.58 specification lines 308-310, 394):
    // ssrget (funct 0) / ssrset (funct 1) / ssrswap (funct 2) /
    // setc_tgt (funct 4); ssrid = %ssr_id 20:12 = w[31:20].
    // Legacy trapsave aliases (reference model linx_legacy_trapsave_alias_*):
    // 0xF0B->EBPC, 0xF0C->EBARG, 0xF0D->ETPC, 0xF0E->EBPCN.
    unsigned idx = (w >> 20) & 0xFFF;
    if (idx == 0xF0B) idx = LX_SSR_EBPC;
    else if (idx == 0xF0C) idx = LX_SSR_EBARG;
    else if (idx == 0xF0D) idx = LX_SSR_ETPC;
    else if (idx == 0xF0E) idx = LX_SSR_EBPCN;
    if (funct == 0) {
      Bit64u v = ssr_read_val(idx);
      dbg_note_ssr_access(idx, v, pc0, false);
      set_dest(rd, v);
      return;
    }
    if (funct == 1) {
      dbg_note_ssr_access(idx, x[ls], pc0, true);
      if (idx == LX_SSR_TTBR0 || idx == LX_SSR_TTBR1) {
        // MMTBASE/MMCONFIG write: translation cache must be flushed
        // (reference model flushes on the same ssr_write paths).
        mmu_tlb_flush();
        if (idx == LX_SSR_TTBR0 && mmu_watch < 24) {
          BX_INFO(("LinxISA: TTBR0 <- 0x" FMT_LL "x at pc=0x" FMT_LL "x (#%u)",
                   x[ls], pc0, ++mmu_watch));
        }
        if (idx == LX_SSR_TTBR1 && mmu_watch < 24) {
          BX_INFO(("LinxISA: TTBR1/MMCONFIG <- 0x" FMT_LL "x at pc=0x" FMT_LL "x (#%u)",
                   x[ls], pc0, ++mmu_watch));
        }
      }
      if (idx == LX_SSR_TCR && tcr_watch < 24) {
        BX_INFO(("LinxISA: TCR <- 0x" FMT_LL "x at pc=0x" FMT_LL "x (#%u)",
                 x[ls], pc0, ++tcr_watch));
      }
      if (idx == LX_SSR_CSTATE && cstate_watch < 48) {
        BX_INFO(("LinxISA: CSTATE set <- 0x" FMT_LL "x (x[%u]=0x" FMT_LL "x) at pc=0x" FMT_LL "x (#%u)",
                 x[ls], ls, x[ls], pc0, ++cstate_watch));
      }
      ssr[idx] = x[ls];
      ssr_wrote(idx);
      return;
    }
    if (funct == 2) {
      // ssrswap (reference model linx_ssr_swap): old = ssr[ssrid];
      // ssr[ssrid] = x[SrcL]; RegDst <- old.
      Bit64u old = ssr[idx];
      dbg_note_ssr_access(idx, x[ls], pc0, true);
      ssr[idx] = x[ls];
      ssr_wrote(idx);
      set_dest(rd, old);
      return;
    }
    if (funct == 4) {
      bstart_target = x[ls];
      flags |= 1;                       // trans_setc_tgt: cond = 1
      return;
    }
    log_noop(w, 4, pc0);
    return;
  }

  if (low7 == 0x77 && funct == 0) {
    // csel: out = SrcP != 0 ? SrcL : SrcR (SrcR negated when
    // SrcRType & 3 == 2; reference model trans_csel).
    Bit64u pred = x[shamt];                 // %SrcP 27:5
    Bit64u tval = x[ls];
    Bit64u fval = (rtype & 3) == 2 ? (Bit64u)(-((Bit64s) x[rs])) : x[rs];
    set_dest(rd, (pred != 0) ? tval : fval);
    return;
  }
  if (low7 == 0x23 && (w & BX_CONST64(0xF8F070FF)) == 0x00000023) {
    // b_catr: block annotation descriptor (LinxISA v0.58 specification line 294,
    // bit15 and bits[19:16] are fields); annotation only - the scalar
    // state is unaffected for bring-up.
    return;
  }
  if (low7 == 0x0b) {
    // Atomic memory operations (LinxISA v0.58 specification lines 318-335, 650-680):
    // funct3 = bits[15:12]; op selector = bits[31:28].
    unsigned f3 = funct;
    unsigned op = (w >> 28) & 0xF;
    cur_tb_exit = false;
    if (f3 == 0) {
      // lr.b/h/w/d: load reserved.  addr = x[SrcL].
      Bit64u addr = x[ls];
      unsigned size = (op == 0) ? 1 : (op == 1) ? 2 : (op == 2) ? 4 : 8;
      Bit64u v;
      if (!rd_mem(addr, size, &v)) return;
      if (size == 1) v &= 0xff;
      else if (size == 2) v = (Bit64u)(Bit64s)(Bit16s) v;
      else if (size == 4) v = (Bit64u)(Bit64s)(Bit32s) v;
      lr_valid = true; lr_addr = addr; lr_size = size;
    cur_access = 0;
      set_dest(rd, v);
      amo_clear_mem();
      return;
    }
    if (f3 == 1) {
      // sc.b/h/w/d: store conditional.  addr = x[SrcR], val = x[SrcL]
      // (trans_sc_w: the operands are swapped).  rd = 0 on success.
      Bit64u addr = x[rs];
      unsigned size = (op == 0) ? 1 : (op == 1) ? 2 : (op == 2) ? 4 : 8;
      Bit64u ok;
      if (lr_valid && lr_addr == addr && lr_size == size) {
        if (!wr_mem(addr, size, x[ls] & (size == 8 ? ~BX_CONST64(0)
                                                   : (BX_CONST64(1) << (8 * size)) - 1)))
          return;
        ok = 0;
      } else {
        ok = 1;
      }
      lr_valid = false;
      set_dest(rd, ok);
      amo_clear_mem();
      return;
    }
    if (f3 == 6) {
      // swap.b/h/w/d: atomic exchange.  addr = x[SrcL], val = x[SrcR].
      Bit64u addr = x[ls];
      unsigned size = (op == 0) ? 1 : (op == 1) ? 2 : (op == 2) ? 4 : 8;
      Bit64u v;
      if (!rd_mem(addr, size, &v)) return;
      if (!wr_mem(addr, size, x[rs])) return;
      if (size == 1) v &= 0xff;
      else if (size == 2) v &= 0xffff;
      else if (size == 4) v &= 0xffffffff;
      lr_valid = false;
      set_dest(rd, v);
      amo_clear_mem();
      return;
    }
    if (f3 == 2 || f3 == 4) {
      // fetch-op word (f3=2) / dword (f3=4).  addr = x[SrcL],
      // val = x[SrcR]; rd = the OLD value (zero-extended for word).
      // op: 0=add 1=and 2=or 3=xor 4=smax 5=smin 6=umax 7=umin.
      bool dword = (f3 == 4);
      unsigned size = dword ? 8 : 4;
      Bit64u addr = x[ls];
      Bit64u val = x[rs];
      Bit64u oldv;
      if (!rd_mem(addr, size, &oldv)) return;
      Bit64u newv;
      switch (op) {
        case 0: newv = oldv + val; break;
        case 1: newv = oldv & val; break;
        case 2: newv = oldv | val; break;
        case 3: newv = oldv ^ val; break;
        case 4: newv = ((Bit64s) oldv > (Bit64s) val) ? oldv : val; break;
        case 5: newv = ((Bit64s) oldv < (Bit64s) val) ? oldv : val; break;
        case 6: newv = (oldv > val) ? oldv : val; break;
        default: newv = (oldv < val) ? oldv : val; break;
      }
      if (!dword) {
        newv &= 0xffffffff;
        oldv &= 0xffffffff;
      }
      if (newv != oldv) {
        if (!wr_mem(addr, size, newv)) return;
      } else {
        lr_valid = false;
      }
      set_dest(rd, oldv);
      amo_clear_mem();
      return;
    }
    if (f3 == 3 || f3 == 5) {
      // store-op word (f3=3) / dword (f3=5): no result register.
      // val = x[SrcL], addr = x[SrcR] (LINX_DEFINE_STORE32).
      bool dword = (f3 == 5);
      unsigned size = dword ? 8 : 4;
      Bit64u addr = x[rs];
      Bit64u val = x[ls];
      Bit64u oldv;
      if (!rd_mem(addr, size, &oldv)) return;
      Bit64u newv;
      switch (op) {
        case 0: newv = oldv + val; break;
        case 1: newv = oldv & val; break;
        case 2: newv = oldv | val; break;
        case 3: newv = oldv ^ val; break;
        case 4: newv = ((Bit64s) oldv > (Bit64s) val) ? oldv : val; break;
        case 5: newv = ((Bit64s) oldv < (Bit64s) val) ? oldv : val; break;
        case 6: newv = (oldv > val) ? oldv : val; break;
        default: newv = (oldv < val) ? oldv : val; break;
      }
      if (!dword) newv &= 0xffffffff;
      if (newv != oldv) {
        if (!wr_mem(addr, size, newv)) return;
      } else {
        lr_valid = false;
      }
      amo_clear_mem();
      return;
    }
    log_noop(w, 4, pc0);
    return;
  }
  if (low7 == 0x23 && (w & BX_CONST64(0xF8F070FF)) == 0x00000023) {
    // b_catr: block annotation descriptor (LinxISA v0.58 specification line 294,
    // bit15 and bits[19:16] are fields); annotation only - the scalar
    // state is unaffected for bring-up.
    return;
  }
  if (low7 == LX_OP_J) {
    // j: simm22 = sext5(w[11:7]) << 17 | w[31:15]; target = pc + simm*2.
    Bit64u off = (Bit64u)((w >> 15) & 0x1ffff) |
                 (((Bit64u)((w >> 7) & 0x1f)) << 17);
    pc = pc0 + (Bit64u)(lx_sext(off, 22) * 2);
    cur_brtype = LX_BR_NONE;
    cur_tb_exit = true;
    return;
  }
  if (low7 == LX_OP_JR) {
    // jr (funct 6): target = x[SrcL] + sext12(w[31:25] | w[11:7]<<7) * 2.
    if (funct == 6) {
      Bit64u imm = (Bit64u)((w >> 25) & 0x7f) |
                   (((Bit64u)((w >> 7) & 0x1f)) << 7);
      pc = x[ls] + (Bit64u)(lx_sext(imm, 12) * 2);
      cur_brtype = LX_BR_NONE;
      cur_tb_exit = true;
      return;
    }
    halt_unknown(w, 4, pc0);
    return;
  }
  if (low7 == LX_OP_LUI) {
    // lui: out = sext20(imm20) << 12 (trans_lui).
    Bit64s imm20 = lx_sext((w >> 12) & 0xfffff, 20);
    set_dest(rd, ((Bit64u) imm20 << 12));
    return;
  }
  if (low7 == LX_OP_CMP_R) {
    Bit64u a = x[ls];
    Bit64u b = lx_srcr(x[rs], rtype, (funct == 2 || funct == 3) ? 4 : 1);
    set_dest(rd, (Bit64u) lx_cond(funct, a, b));
    return;
  }
  if (low7 == LX_OP_CMP_I) {
    Bit64u a = x[ls];
    Bit64u b = (funct == 6 || funct == 7)
                 ? (Bit64u)((w >> 20) & 0xfff)
                 : (Bit64u) lx_sext((w >> 20) & 0xfff, 12);
    set_dest(rd, (Bit64u) lx_cond(funct, a, b));
    return;
  }
  if (low7 == LX_OP_SETC_I) {
    Bit64u a = x[ls];
    // setc.*i (LinxISA v0.58 specification 417-431): the immediate is shifted left by
    // %RegDst (shamt=%RegDst); ltu/geu take uimm12, the rest simm12
    // (reference model trans_setc_*i: simm12 << shamt).
    Bit64u imm12 = (w >> 20) & 0xfff;
    Bit64u b = (funct == 6 || funct == 7)
                 ? (imm12 << rd)
                 : ((Bit64u)((Bit64s) lx_sext(imm12, 12)) << rd);
    flags = (flags & ~BX_CONST64(1)) | (Bit64u) lx_cond(funct, a, b);
    return;
  }
  if (low15 == LX_SETC_EQ || low15 == LX_SETC_NE ||
      low15 == LX_SETC_AND || low15 == LX_SETC_OR ||
      low15 == LX_SETC_LT || low15 == LX_SETC_GE ||
      low15 == LX_SETC_LTU || low15 == LX_SETC_GEU) {
    unsigned cond = low15 == LX_SETC_EQ ? 0 : low15 == LX_SETC_NE ? 1
                    : low15 == LX_SETC_AND ? 2 : low15 == LX_SETC_OR ? 3
                    : low15 == LX_SETC_LT ? 4 : low15 == LX_SETC_GE ? 5
                    : low15 == LX_SETC_LTU ? 6 : 7;
    Bit64u a = x[ls];
    Bit64u b = lx_srcr(x[rs], rtype, (cond == 2 || cond == 3) ? 4 : 1);
    flags = (flags & ~BX_CONST64(1)) | (Bit64u) lx_cond(cond, a, b);
    return;
  }
  if (low7 == LX_OP_ALU_R) {
    // reference model: add/sub use linx_srcR_addsub (.neg); and/or/xor/shifts use
    // linx_srcR_logic (.not).
    Bit64u a = x[ls];
    Bit64u b = lx_srcr(x[rs], rtype, (funct >= 2) ? 3 : 0);
    if (shamt) b <<= shamt;
    Bit64u r = 0;
    switch (funct) {
      case 0: r = a + b; break;
      case 1: r = a - b; break;
      case 2: r = a & b; break;
      case 3: r = a | b; break;
      case 4: r = a ^ b; break;
      case 5: r = a >> (b & 63); break;
      case 6: r = (Bit64u)((Bit64s) a >> (b & 63)); break;
      default: r = a << (b & 63); break;
    }
    set_dest(rd, r);
    return;
  }
  if (low7 == LX_OP_MUL) {
    // mul (0) / mulw (2) / madd (6) / maddw (7): reference model trans_mul,
    // trans_mulw, trans_madd, trans_maddw.  madd* accumulate %SrcD
    // (bits31..27) onto the full-width product; *w variants then
    // sign-extend the low 32 bits (linx_binop_w).
    Bit64u a = x[ls], b = x[rs], r;
    unsigned sd = (unsigned)((w >> 27) & 31);   // %SrcD
    switch (funct) {
      case 0: r = a * b; break;
      case 2: r = (Bit64u)(Bit64s)(Bit32s)(a * b); break;
      case 6: r = x[sd] + a * b; break;
      case 7: r = (Bit64u)(Bit64s)(Bit32s)(x[sd] + a * b); break;
      default:
        halt_unknown(w, 4, pc0);
        return;
    }
    set_dest(rd, r);
    return;
  }
  if (low7 == LX_OP_DIV) {
    Bit64u a = x[ls], b = x[rs], r = ~(Bit64u) 0;
    switch (funct) {
      case 0:
        if (b == 0) r = ~(Bit64u) 0;
        else if (a == BX_CONST64(0x8000000000000000) && b == ~(Bit64u) 0) r = a;
        else r = (Bit64u)((Bit64s) a / (Bit64s) b);
        break;
      case 1:
        if (b == 0) r = ~(Bit64u) 0;
        else r = a / b;
        break;
      case 2:
        if ((Bit32u) b == 0) r = ~(Bit64u) 0;
        else if ((Bit32u) a == 0x80000000u && (Bit32u) b == 0xffffffffu)
          r = (Bit64u)(Bit64s)(Bit32s) a;
        else r = (Bit64u)(Bit64s)(Bit32s)((Bit32s) a / (Bit32s) b);
        break;
      case 3:
        if ((Bit32u) b == 0) r = ~(Bit64u) 0;
        else r = (Bit64u)(Bit64s)(Bit32s)((Bit32u) a / (Bit32u) b);
        break;
      case 4:
        if (b == 0) r = a;
        else if (a == BX_CONST64(0x8000000000000000) && b == ~(Bit64u) 0) r = 0;
        else r = (Bit64u)((Bit64s) a % (Bit64s) b);
        break;
      case 5:
        if (b == 0) r = a;
        else r = a % b;
        break;
      case 6:
        if ((Bit32u) b == 0) r = (Bit64u)(Bit64s)(Bit32s) a;
        else if ((Bit32u) a == 0x80000000u && (Bit32u) b == 0xffffffffu) r = 0;
        else r = (Bit64u)(Bit64s)(Bit32s)((Bit32s) a % (Bit32s) b);
        break;
      default:
        if ((Bit32u) b == 0) r = (Bit64u)(Bit64s)(Bit32s) a;
        else r = (Bit64u)(Bit64s)(Bit32s)((Bit32u) a % (Bit32u) b);
        break;
    }
    set_dest(rd, r);
    return;
  }
  if (low7 == 0x67) {
    // Bit manipulation group (LinxISA v0.58 specification lines 580-587):
    // clz(5) / ctz(4) / bcnt(6) / rev(7) / bxs(0) / bxu(1) / bic(2) /
    // bis(3).  Fields: M = imms = w[31:26], N = imml+1 = w[25:20]+1.
    Bit64u src = x[ls];
    unsigned imms = (w >> 26) & 0x3f;
    unsigned imml = (w >> 20) & 0x3f;
    unsigned lsb = imms;
    unsigned width = imml + 1;
    Bit64u r = 0;
    switch (funct) {
      case 0:                                     // bxs: sign-extract
      case 1:                                     // bxu: zero-extract
        if (lsb < 64 && lsb + width <= 64) {
          Bit64u field = (lsb == 0) ? src : (src >> lsb);
          if (width < 64) field &= ((Bit64u) 1 << width) - 1;
          if (width < 64 && funct == 0 && (field & ((Bit64u) 1 << (width - 1))))
            field |= ~(((Bit64u) 1 << width) - 1);
          r = field;
        } else {
          r = 0;
        }
        break;
      case 2:                                     // bic: bit clear
        if (lsb < 64 && lsb + width <= 64) {
          if (lsb == 0 && width == 64) r = 0;
          else {
            Bit64u mask = ~((((Bit64u) 1 << width) - 1) << lsb);
            r = src & mask;
          }
        } else r = src;
        break;
      case 3:                                     // bis: bit set
        if (lsb < 64 && lsb + width <= 64) {
          if (lsb == 0 && width == 64) r = ~(Bit64u) 0;
          else {
            Bit64u mask = (((Bit64u) 1 << width) - 1) << lsb;
            r = src | mask;
          }
        } else r = src;
        break;
      case 4: {                                   // ctz in field
        if (width == 0 || lsb >= 64 || lsb + width > 64) { r = 0; break; }
        Bit64u field = (lsb != 0) ? (src >> lsb) : src;
        if (width != 64) field &= ((Bit64u) 1 << width) - 1;
        unsigned c = 0;
        if (field == 0) r = width;
        else {
          while ((field & 1) == 0) { field >>= 1; c++; }
          r = c;
        }
        break;
      }
      case 5: {                                   // clz in field
        if (width == 0 || lsb >= 64 || lsb + width > 64) { r = 0; break; }
        Bit64u field = (lsb != 0) ? (src >> lsb) : src;
        if (width != 64) field &= ((Bit64u) 1 << width) - 1;
        if (field == 0) r = width;
        else {
          unsigned c = 0;
          Bit64u t = field;
          while (!(t & ((Bit64u) 1 << (width - 1)))) { t <<= 1; c++; }
          r = c;
        }
        break;
      }
      case 6: {                                   // bcnt: popcount in field
        if (width == 0 || lsb >= 64 || lsb + width > 64) { r = 0; break; }
        Bit64u field = (lsb != 0) ? (src >> lsb) : src;
        if (width != 64) field &= ((Bit64u) 1 << width) - 1;
        unsigned c = 0;
        while (field) { field &= field - 1; c++; }
        r = c;
        break;
      }
      case 7:                                     // rev: bswap (reference model bring-up)
        r = ((src & 0x00000000000000ffULL) << 56) |
            ((src & 0x000000000000ff00ULL) << 40) |
            ((src & 0x0000000000ff0000ULL) << 24) |
            ((src & 0x00000000ff000000ULL) << 8) |
            ((src & 0x000000ff00000000ULL) >> 8) |
            ((src & 0x0000ff0000000000ULL) >> 24) |
            ((src & 0x00ff000000000000ULL) >> 40) |
            ((src & 0xff00000000000000ULL) >> 56);
        break;
      default:
        halt_unknown(w, 4, pc0);
        return;
    }
    set_dest(rd, r);
    return;
  }
  if (low7 == LX_OP_ALU_I) {
    Bit64u a = x[ls];
    Bit64u imm = (Bit64u)((w >> 20) & 0xfff);
    Bit64u r = 0;
    switch (funct) {
      case 0: r = a + imm; break;
      case 1: r = a - imm; break;
      case 2: r = a & (Bit64u)(Bit64s) lx_sext(imm, 12); break;
      case 3: r = a | (Bit64u)(Bit64s) lx_sext(imm, 12); break;
      case 4: r = a ^ (Bit64u)(Bit64s) lx_sext(imm, 12); break;
      case 5: r = a >> (imm & 63); break;
      case 6: r = (Bit64u)((Bit64s) a >> (imm & 63)); break;
      default: r = a << (imm & 63); break;
    }
    set_dest(rd, r);
    return;
  }
  if (low7 == 0x25 || low7 == 0x35) {
    // 32-bit word ALU (register / immediate forms)
    Bit32u av = (Bit32u) x[ls];
    Bit64u r = 0;
    if (low7 == 0x35) {
      Bit32u imm = (w >> 20) & 0xfff;
      // addiw/subiw use uimm12, andiw/oriw/xoriw use simm12
      // (LinxISA v0.58 specification 463-471); srliw/sraiw/slliw use shamt.
      Bit32u simm = (Bit32u)(Bit32s) lx_sext(imm, 12);
      switch (funct) {
        case 0: r = (Bit64u)(Bit64s)(Bit32s)(av + imm); break;
        case 1: r = (Bit64u)(Bit64s)(Bit32s)(av - imm); break;
        case 2: r = (Bit64u)(Bit64s)(Bit32s)(av & simm); break;
        case 3: r = (Bit64u)(Bit64s)(Bit32s)(av | simm); break;
        case 4: r = (Bit64u)(Bit64s)(Bit32s)(av ^ simm); break;
        case 5: r = (Bit64u)(Bit64s)(Bit32s)(av >> (imm & 31)); break;
        case 6: r = (Bit64u)(Bit64s)((Bit32s) av >> (imm & 31)); break;
        default: r = (Bit64u)(Bit64s)(Bit32s)(av << (imm & 31)); break;
      }
    } else {
      // reference model trans_*w use linx_srcR_logic(..., shamt): the modifier and
      // the shift both apply before the 32-bit op (orw u,t<<24).
      Bit64u bsrc = lx_srcr(x[rs], rtype, (funct >= 2) ? 3 : 0);
      if (shamt) bsrc <<= shamt;
      Bit32u bv = (Bit32u) bsrc;
      switch (funct) {
        case 0: r = (Bit64u)(Bit64s)(Bit32s)(av + bv); break;
        case 1: r = (Bit64u)(Bit64s)(Bit32s)(av - bv); break;
        case 2: r = (Bit64u)(Bit64s)(Bit32s)(av & bv); break;
        case 3: r = (Bit64u)(Bit64s)(Bit32s)(av | bv); break;
        case 4: r = (Bit64u)(Bit64s)(Bit32s)(av ^ bv); break;
        case 5: r = (Bit64u)(Bit64s)(Bit32s)(av >> (bv & 31)); break;
        case 6: r = (Bit64u)(Bit64s)((Bit32s) av >> (bv & 31)); break;
        default: r = (Bit64u)(Bit64s)(Bit32s)(av << (bv & 31)); break;
      }
    }
    set_dest(rd, r);
    return;
  }
  if (low7 == LX_OP_LOAD_R) {
    // Address index uses linx_addr_add_reg semantics (.sw/.uw/.neg/plain).
    Bit64u addr = x[ls] + (lx_srcr(x[rs], rtype, 0) << shamt);
    Bit64u r = 0;
    if (funct == 0)      { if (!rd_mem(addr, 1, &r)) return; r = (Bit64u)(Bit64s)(Bit8s) r; }
    else if (funct == 1) { if (!rd_mem(addr, 2, &r)) return; r = (Bit64u)(Bit64s)(Bit16s) r; }
    else if (funct == 2) { if (!rd_mem(addr, 4, &r)) return; r = (Bit64u)(Bit64s)(Bit32s) r; }
    else if (funct == 3) { if (!rd_mem(addr, 8, &r)) return; }
    else if (funct == 4) { if (!rd_mem(addr, 1, &r)) return; }
    else if (funct == 5) { if (!rd_mem(addr, 2, &r)) return; }
    else if (funct == 6) { if (!rd_mem(addr, 4, &r)) return; }
    else { halt_unknown(w, 4, pc0); return; }
    mem_data = r;     // trace records the architectural (extended) value
    set_dest(rd, r);
    return;
  }
  if (low7 == LX_OP_LOAD_I || low7 == LX_OP_LOAD_U) {
    Bit64s imm = lx_sext((w >> 20) & 0xfff, 12);
    // Scaled loads (reference model trans_lbi/lhi/lwi/ldi/lbi.u/lhi.u/lwui/ldi.u):
    // the offset is simm12 * width for ALL funct variants of LOAD_I
    // (funct 6 = lwui scales by 4).  LOAD_U is byte-unscaled.
    unsigned scale = (low7 == LX_OP_LOAD_U) ? 1
                     : (funct & 3) == 1 ? 2
                     : (funct & 3) == 2 ? 4 : (funct & 3) == 3 ? 8 : 1;
    Bit64u addr = x[ls] + (Bit64u)(imm * scale);
    Bit64u r = 0;
    if (funct == 0)      { if (!rd_mem(addr, 1, &r)) return; r = (Bit64u)(Bit64s)(Bit8s) r; }
    else if (funct == 1) { if (!rd_mem(addr, 2, &r)) return; r = (Bit64u)(Bit64s)(Bit16s) r; }
    else if (funct == 2) { if (!rd_mem(addr, 4, &r)) return; r = (Bit64u)(Bit64s)(Bit32s) r; }
    else if (funct == 3) { if (!rd_mem(addr, 8, &r)) return; }
    else if (funct == 4) { if (!rd_mem(addr, 1, &r)) return; }
    else if (funct == 5) { if (!rd_mem(addr, 2, &r)) return; }
    else                 { if (!rd_mem(addr, 4, &r)) return; }
    mem_data = r;     // trace records the architectural (extended) value
    set_dest(rd, r);
    return;
  }
  if (low15 == LX_ST_SB || low15 == LX_ST_SH ||
      low15 == LX_ST_SW || low15 == LX_ST_SD ||
      low15 == LX_ST_SHU || low15 == LX_ST_SWU ||
      low15 == LX_ST_SDU) {
    unsigned width = low15 == LX_ST_SB ? 1 : low15 == LX_ST_SH ? 2
                     : low15 == LX_ST_SW ? 4 : 8;
    bool unscaled = (low15 >= LX_ST_SHU);
    // Plain stores carry the data register in %SrcD (bits[31:27]), not a
    // shamt; trans_sb/sh/sw/sd hard-code the index shift 0/1/2/3 and the
    // *_u forms pass 0.  (Using the field as a shift made sb t#1,[a2,a3]
    // with SrcD=t#1 compute a2 + (a3 << 24).)
    unsigned src_d = (w >> 27) & 31;
    unsigned ishift = unscaled ? 0
                      : low15 == LX_ST_SH ? 1
                      : low15 == LX_ST_SW ? 2
                      : low15 == LX_ST_SD ? 3 : 0;
    // Address index uses linx_addr_add_reg semantics (.sw/.uw/.neg/plain).
    Bit64u addr = x[ls] + (lx_srcr(x[rs], rtype, 0) << ishift);
    if (!wr_mem(addr, width, x[src_d])) return;
    return;
  }
  if (low7 == LX_OP_STORE_I) {
    Bit64s imm = (Bit64s)((w >> 25) & 0x7f) |
                 ((Bit64s)((w >> 7) & 0x1f) << 7);
    imm = lx_sext((Bit64u) imm, 12);
    unsigned scale = funct == 3 ? 8 : funct == 2 ? 4 : funct == 1 ? 2 : 1;
    if (funct == 5 || funct == 6 || funct == 7) scale = 1;
    Bit64u addr = x[rs] + (Bit64u)(imm * scale);
    if (funct == 0)                    { if (!wr_mem(addr, 1, x[ls])) return; }
    else if (funct == 1 || funct == 5) { if (!wr_mem(addr, 2, x[ls])) return; }
    else if (funct == 2 || funct == 6) { if (!wr_mem(addr, 4, x[ls])) return; }
    else                               { if (!wr_mem(addr, 8, x[ls])) return; }
    return;
  }

  halt_unknown(((Bit64u) hw << 32) | w, 4, pc0);
  x[0] = 0;
}

unsigned bx_isa_linx_c::dbg_disasm(bx_address pc, const Bit8u *buf,
                                   unsigned buflen, char *text,
                                   unsigned text_size)
{
  if (buf == NULL || text == NULL || text_size == 0 || buflen < 2)
    return 0;

  Bit16u hw = (Bit16u)(buf[0] | (buf[1] << 8));
  unsigned len;
  if ((hw & 1) == 0)
    len = ((hw & 0xf) == 0xe) ? 6 : 2;
  else
    len = ((hw & 0xf) == 0xf) ? 8 : 4;
  if (len > buflen) return 0;

  text[0] = 0;
#if BX_SUPPORT_GEN_INSN_TABLES
  {
    Bit64u raw = hw;
    if (len == 4) {
      raw = (Bit64u)((Bit32u)buf[0] | ((Bit32u)buf[1] << 8) |
                     ((Bit32u)buf[2] << 16) | ((Bit32u)buf[3] << 24));
    } else if (len == 6) {
      Bit32u w = (Bit32u)buf[2] | ((Bit32u)buf[3] << 8) |
                 ((Bit32u)buf[4] << 16) | ((Bit32u)buf[5] << 24);
      raw |= (Bit64u)w << 16;
    }
    unsigned gen_len = linx_format_generated(raw, len, (Bit64u)pc, text, text_size);
    if (gen_len != 0) return gen_len;
  }
#endif

  if (len == 2) {
    lx_d_disasm16(hw, pc, text, text_size);
    return 2;
  }
  if (len == 4) {
    Bit32u w = (Bit32u)buf[0] | ((Bit32u)buf[1] << 8) |
               ((Bit32u)buf[2] << 16) | ((Bit32u)buf[3] << 24);
    if (!lx_d_disasm32(w, pc, text, text_size, false)) {
      snprintf(text, text_size, ".word 0x%08x", w);
    }
    return 4;
  }
  if (len == 6) {
    if (!lx_d_disasm_hl6(buf, pc, text, text_size)) {
      Bit32u w = (Bit32u)buf[2] | ((Bit32u)buf[3] << 8) |
                 ((Bit32u)buf[4] << 16) | ((Bit32u)buf[5] << 24);
      snprintf(text, text_size, ".6byte 0x%04x_%08x", hw, w);
    }
    return 6;
  }

  // 8-byte L.BSTART forms.
  Bit32u w = (Bit32u)buf[2] | ((Bit32u)buf[3] << 8) |
             ((Bit32u)buf[4] << 16) | ((Bit32u)buf[5] << 24);
  Bit16u t2 = (Bit16u)(buf[6] | (buf[7] << 8));
  Bit64u raw64 = (Bit64u)hw | ((Bit64u)w << 16) |
                 ((Bit64u)t2 << 48);
  Bit64u hi17 = (raw64 >> 47) & 0x1ffff;
  Bit64s simm42;
  if (hi17 & (BX_CONST64(1) << 16))
    simm42 = (Bit64s)(hi17 | ~(Bit64u)0x1ffff) * 0x2000000 +
             (Bit64s)((raw64 >> 7) & 0x1ffffff);
  else
    simm42 = (Bit64s)hi17 * 0x2000000 +
             (Bit64s)((raw64 >> 7) & 0x1ffffff);
  unsigned brtype = (unsigned)((raw64 >> 44) & 7);
  unsigned b8 = (unsigned)((raw64 >> 8) & 0xf);
  const char *nm = NULL;
  if (b8 == 1) nm = "l.bstart.sys";
  else if (brtype == 1) nm = "l.bstart.fall";
  else if (brtype == 2) nm = "l.bstart.direct";
  else if (brtype == 3) nm = "l.bstart.cond";
  else if (brtype == 4) nm = "l.bstart.call";
  if (nm != NULL) {
    if (brtype == 0 || b8 == 1)
      snprintf(text, text_size, "%s", nm);
    else
      snprintf(text, text_size, "%s 0x%llx", nm,
               (unsigned long long)(pc + (Bit64u)(simm42 * 2)));
  } else {
    snprintf(text, text_size, ".8byte 0x%04x_%08x_%04x", hw, w, t2);
  }
  return 8;
}

void bx_isa_linx_c::dbg_dump_tlb_all()
{
  dbg_printf("LinxISA TLB: %u entries (showing up to 64 valid; "
             "hits=%llu misses=%llu)\n",
             (unsigned)MMU_TLB_SZ,
             (unsigned long long) mmu_tlb.cache_hits(),
             (unsigned long long) mmu_tlb.cache_misses());
  unsigned valid = 0, shown = 0;
  for (unsigned i = 0; i < MMU_TLB_SZ; i++) {
    if (!mmu_tlb[i].valid) continue;
    valid++;
    if (shown >= 64) continue;
    dbg_printf("  [%4u] va=0x%08x_%08x pa=0x%08x_%08x acc=%u "
               "xwr=%c%c%c blk=0x%x\n",
               i, GET32H(mmu_tlb[i].va), GET32L(mmu_tlb[i].va),
               GET32H(mmu_tlb[i].pa), GET32L(mmu_tlb[i].pa),
               (unsigned)mmu_tlb[i].acc,
               (mmu_tlb[i].xwr & 1) ? 'X' : '-',
               (mmu_tlb[i].xwr & 2) ? 'W' : '-',
               (mmu_tlb[i].xwr & 4) ? 'R' : '-',
               (unsigned)mmu_tlb[i].blk);
    shown++;
  }
  if (valid == 0) dbg_printf("  (empty)\n");
  else if (valid > shown) dbg_printf("  ... (%u more valid entries)\n",
                                     valid - shown);
}

void bx_isa_linx_c::snapshot_state(bx_state_visitor_c &v)
{
  char n[40];
  for (unsigned i = 0; i < 32; i++) {
    snprintf(n, sizeof(n), "x%u", i); v.visit_u64(n, x[i]);
  }
  v.visit_u64("pc", pc);
  v.visit_u64("bstart_target", bstart_target);
  v.visit_u64("fused_icall_target", fused_icall_target);
  v.visit_flag("fused_icall_valid", fused_icall_valid);
  v.visit_u64("flags", flags);
  Bit32u brtype = cur_brtype, ilen = cur_ilen, lrsize = lr_size;
  v.visit_u32("cur_brtype", brtype);
  v.visit_u64("cur_brtarget", cur_brtarget);
  v.visit_u64("cur_block_pc", cur_block_pc);
  v.visit_u32("cur_ilen", ilen);
  cur_brtype = brtype;
  cur_ilen = ilen;
  v.visit_flag("tgt_modified", tgt_modified);
  v.visit_flag("ra_set", ra_set);
  v.visit_flag("lr_valid", lr_valid);
  v.visit_u64("lr_addr", lr_addr);
  v.visit_u32("lr_size", lrsize);
  lr_size = lrsize;
  v.visit_flag("tmpl_active", tmpl_active);
  v.visit_u64("tmpl_pc", tmpl_pc);
  Bit32u tmpl_kind32 = tmpl_kind;
  v.visit_u32("tmpl_kind", tmpl_kind32);
  tmpl_kind = tmpl_kind32;
  v.visit_u64("tmpl_dst", tmpl_dst);
  v.visit_u64("tmpl_src", tmpl_src);
  v.visit_u64("tmpl_value", tmpl_value);
  v.visit_u64("tmpl_remaining", tmpl_remaining);
  v.visit_bytes("ssr", ssr, sizeof(ssr));
  v.visit_u64("brk_ptr", brk_ptr);
  v.visit_u64("heap_base", heap_base);
  v.visit_flag("heap_computed", heap_computed);
  v.visit_u64("exit_code", exit_code);
  v.visit_u32("syscall_count", syscall_count);
  v.visit_flag("last_syscall_valid", last_syscall_valid);
  v.visit_u64("last_syscall_pc", last_syscall_pc);
  v.visit_u32("last_syscall_nr", last_syscall_nr);
  v.visit_bytes("last_syscall_args", last_syscall_args,
                sizeof(last_syscall_args));
  v.visit_u64("last_syscall_ret", last_syscall_ret);
  v.visit_flag("last_syscall_handled", last_syscall_handled);
  v.visit_u64("timer_cmp", timer_cmp);
  v.visit_flag("timer_armed", timer_armed);
  v.visit_flag("irq_kicked", irq_kicked);
  v.visit_flag("timer_irq_enabled", timer_irq_enabled);
  v.visit_u32("timer_poll_div", timer_poll_div);
  v.visit_u64("ctrace_cycle", ctrace_cycle);
  v.visit_u64("cur_raw", cur_raw);

  for (unsigned i = 0; i < mmu_tlb.size(); i++) {
    LxTlbE &e = mmu_tlb[i];
    snprintf(n, sizeof(n), "tlb%u_va", i); v.visit_u64(n, e.va);
    snprintf(n, sizeof(n), "tlb%u_ttbr", i); v.visit_u64(n, e.ttbr);
    snprintf(n, sizeof(n), "tlb%u_pa", i); v.visit_u64(n, e.pa);
    snprintf(n, sizeof(n), "tlb%u_acc", i); v.visit_u8(n, e.acc);
    snprintf(n, sizeof(n), "tlb%u_xwr", i); v.visit_u8(n, e.xwr);
    snprintf(n, sizeof(n), "tlb%u_blk", i); v.visit_u32(n, e.blk);
    snprintf(n, sizeof(n), "tlb%u_valid", i); v.visit_flag(n, e.valid);
  }
  if (v.loading()) x[0] = 0;
}

bx_isa_c *bx_isa_linx_create(bx_machine_c *machine)
{
  return new bx_isa_linx_c(machine);
}
