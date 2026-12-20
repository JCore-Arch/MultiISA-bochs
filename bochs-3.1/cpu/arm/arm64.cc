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
//  ARM64 (AArch64) interpreter for the multi-ISA Bochs.
//
//  Scope: enough of A64 + EL1/EL0 + stage-1 MMU + exceptions + generic
//  timer to boot a Linux arm64 Image on the virt_arm machine.  Unsupported
//  encodings are logged with PC/instruction so the backend can be extended
//  incrementally against the real Debian kernel.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "cpu/isa.h"
#include "cpu/mmu.h"
#include "machine/machine.h"
#include "pc_system.h"
#if BX_DEBUGGER
#include "bx_debug/debug.h"
#endif
#include <math.h>
#include <ctype.h>

#define LOG_THIS genlog->

#if BX_SUPPORT_GEN_INSN_TABLES
#include "generated/arm64_decode.inc"
#endif

#define ARM64_RESET_VECTOR BX_CONST64(0x40000000)

// Ring buffer of recent user-mode faults, dumped when the kernel delivers a
// fatal signal.  This identifies the exact instruction behind a SIGSEGV.
static Bit64u g_lf_pc[8], g_lf_va[8], g_lf_x[8][6];
static Bit32u g_lf_insn[8];
static unsigned g_lf_idx;
static Bit64u g_irq_taken;

#define SYSKEY(op0,op1,crn,crm,op2) \
  ((((Bit32u)(op0)) << 14) | (((Bit32u)(op1)) << 11) | \
   (((Bit32u)(crn)) << 7) | (((Bit32u)(crm)) << 3) | ((Bit32u)(op2)))

// Debugger-visible system-register names (with common short aliases).
struct arm_sysreg_name_t {
  const char *name;
  Bit32u key;
};

static const arm_sysreg_name_t arm_sysreg_names[] = {
  { "sctlr_el1", SYSKEY(3,0,1,0,0) }, { "sctlr", SYSKEY(3,0,1,0,0) },
  { "tcr_el1", SYSKEY(3,0,2,0,2) },   { "tcr", SYSKEY(3,0,2,0,2) },
  { "ttbr0_el1", SYSKEY(3,0,2,0,0) }, { "ttbr0", SYSKEY(3,0,2,0,0) },
  { "ttbr1_el1", SYSKEY(3,0,2,0,1) }, { "ttbr1", SYSKEY(3,0,2,0,1) },
  { "mair_el1", SYSKEY(3,0,10,2,0) }, { "mair", SYSKEY(3,0,10,2,0) },
  { "amair_el1", SYSKEY(3,0,10,3,0) }, { "amair", SYSKEY(3,0,10,3,0) },
  { "vbar_el1", SYSKEY(3,0,12,0,0) }, { "vbar", SYSKEY(3,0,12,0,0) },
  { "esr_el1", SYSKEY(3,0,5,2,0) },   { "esr", SYSKEY(3,0,5,2,0) },
  { "far_el1", SYSKEY(3,0,6,0,0) },   { "far", SYSKEY(3,0,6,0,0) },
  { "elr_el1", SYSKEY(3,0,4,0,1) },   { "elr", SYSKEY(3,0,4,0,1) },
  { "spsr_el1", SYSKEY(3,0,4,0,0) },  { "spsr", SYSKEY(3,0,4,0,0) },
  { "sp_el0", SYSKEY(3,0,4,1,0) },
  { "sp_el1", SYSKEY(3,0,4,1,1) },
  { "tpidr_el0", SYSKEY(3,3,13,0,2) },
  { "tpidr_el1", SYSKEY(3,0,13,0,4) },
  { "tpidrro_el0", SYSKEY(3,3,13,0,3) },
  { "cpacr_el1", SYSKEY(3,0,1,0,2) },
  { "mdscr_el1", SYSKEY(3,0,0,2,2) },
  { "contextidr_el1", SYSKEY(3,0,13,0,1) },
  { "par_el1", SYSKEY(3,0,7,4,0) },
  { "csselr_el1", SYSKEY(3,2,0,0,0) },
  { "cntfrq_el0", SYSKEY(3,3,14,0,0) },
  { "cntpct_el0", SYSKEY(3,3,14,0,1) },
  { "cntvct_el0", SYSKEY(3,3,14,0,2) },
  { "cntp_ctl", SYSKEY(3,3,14,2,1) },
  { "cntp_cval", SYSKEY(3,3,14,2,2) },
  { "cntp_tval", SYSKEY(3,3,14,2,0) },
  { "cntv_ctl", SYSKEY(3,3,14,3,1) },
  { "cntv_cval", SYSKEY(3,3,14,3,2) },
  { "cntv_tval", SYSKEY(3,3,14,3,0) },
  { "cntkctl_el1", SYSKEY(3,0,14,1,0) },
  { "cntvoff_el2", SYSKEY(3,4,14,0,3) },
  { "midr_el1", SYSKEY(3,0,0,0,0) },
  { "mpidr_el1", SYSKEY(3,0,0,0,5) },
  { "revidr_el1", SYSKEY(3,0,0,0,6) },
  { "ctr_el0", SYSKEY(3,3,0,0,1) },
  { "dczid_el0", SYSKEY(3,3,0,0,7) },
  { "clidr_el1", SYSKEY(3,1,0,0,1) },
  { "ccsidr_el1", SYSKEY(3,1,0,0,0) },
  { "id_aa64pfr0_el1", SYSKEY(3,0,0,4,0) },
  { "id_aa64pfr1_el1", SYSKEY(3,0,0,4,1) },
  { "id_aa64isar0_el1", SYSKEY(3,0,0,6,0) },
  { "id_aa64isar1_el1", SYSKEY(3,0,0,6,1) },
  { "id_aa64mmfr0_el1", SYSKEY(3,0,0,7,0) },
  { "id_aa64mmfr1_el1", SYSKEY(3,0,0,7,1) },
  { "id_aa64mmfr2_el1", SYSKEY(3,0,0,7,2) },
  { "nzcv", SYSKEY(3,3,4,2,0) },
  { "daif", SYSKEY(3,3,4,2,1) },
  { "spsel", SYSKEY(3,0,4,2,0) },
  { "currentel", SYSKEY(3,0,4,2,2) },
  { "fpcr", SYSKEY(3,3,4,4,0) },
  { "fpsr", SYSKEY(3,3,4,4,1) },
  { "rndr", SYSKEY(3,3,2,4,0) },
  { "rndrrs", SYSKEY(3,3,2,4,1) },
  { "oslar_el1", SYSKEY(3,0,1,3,4) },
  { "oslsr_el1", SYSKEY(3,0,1,3,2) },
};

static bool arm_name_eq(const char *a, const char *b)
{
  if (a == NULL || b == NULL) return false;
  if (a[0] == '$') a++;
  while (*a != 0 && *b != 0 &&
         toupper((unsigned char) *a) == toupper((unsigned char) *b)) {
    a++; b++;
  }
  return *a == 0 && *b == 0;
}

static bool arm_sysreg_lookup(const char *name, Bit32u *key)
{
  if (name == NULL || key == NULL) return false;
  for (unsigned i = 0; i < sizeof(arm_sysreg_names) / sizeof(arm_sysreg_names[0]); i++) {
    if (arm_name_eq(name, arm_sysreg_names[i].name)) {
      *key = arm_sysreg_names[i].key;
      return true;
    }
  }
  return false;
}

// Canonical name for disassembly (first table entry wins, aliases follow).
static const char *arm_sysreg_name(Bit32u key)
{
  for (unsigned i = 0; i < sizeof(arm_sysreg_names) / sizeof(arm_sysreg_names[0]); i++) {
    if (arm_sysreg_names[i].key == key) return arm_sysreg_names[i].name;
  }
  return NULL;
}

// Parse qN/dN/sN/hN/bN simulator FP/SIMD register names.
// Returns 0 for a non-FP name, otherwise the element width in bits.
static unsigned arm_fpreg_parse(const char *name, unsigned *idx)
{
  if (name == NULL || idx == NULL) return 0;
  const char *p = (name[0] == '$') ? name + 1 : name;
  unsigned bits = 0;
  switch (toupper((unsigned char) p[0])) {
    case 'Q': bits = 128; break;
    case 'D': bits = 64; break;
    case 'S': bits = 32; break;
    case 'H': bits = 16; break;
    case 'B': bits = 8; break;
    default: return 0;
  }
  if (p[1] < '0' || p[1] > '9') return 0;
  char *end = NULL;
  unsigned long n = strtoul(p + 1, &end, 10);
  if (end == NULL || *end != 0 || n > 31) return 0;
  *idx = (unsigned) n;
  return bits;
}

class bx_isa_arm64_c : public bx_isa_templ_c<bx_isa_arm64_c> {
  template <class> friend class bx_isa_templ_c;
public:
  bx_isa_arm64_c(bx_machine_c *machine): bx_isa_templ_c<bx_isa_arm64_c>(machine) {
    memset(x, 0, sizeof(x));
    pc = 0;
    insn_count = 0;
    hist_idx = 0;
    cur_insn = 0;
    last_pa = 0;
    tlb_verify = false;
    w6_idx = 0;
    w21_idx = 0;
    w19_idx = 0;
    stk_idx = 0;
    memset(w19_pc, 0, sizeof(w19_pc));
    memset(w19_insn, 0, sizeof(w19_insn));
    memset(w19_val, 0, sizeof(w19_val));
    memset(stk_pa, 0, sizeof(stk_pa));
    memset(stk_val, 0, sizeof(stk_val));
    memset(stk_pc, 0, sizeof(stk_pc));
    memset(stk_insn, 0, sizeof(stk_insn));
    memset(w6_pc, 0, sizeof(w6_pc));
    memset(w6_insn, 0, sizeof(w6_insn));
    memset(w6_val, 0, sizeof(w6_val));
    memset(w21_pc, 0, sizeof(w21_pc));
    memset(w21_insn, 0, sizeof(w21_insn));
    memset(w21_val, 0, sizeof(w21_val));
    memset(hist_pc, 0, sizeof(hist_pc));
    memset(hist_insn, 0, sizeof(hist_insn));
    dbg_mem_valid = false;
    dbg_mem_is_store = false;
    dbg_mem_addr = dbg_mem_data = 0;
    dbg_mem_size = 0;
    dbg_stop_on_trap = dbg_stop_on_syscall = dbg_stop_on_irq = false;
    dbg_event_pending = false;
    dbg_event_reason = "event";
    dbg_last_esr = 0;
    dbg_last_far = dbg_last_elr = 0;
    dbg_last_exc_type = 0;
    dbg_syscall_valid = false;
    dbg_syscall_pc = 0;
    dbg_syscall_nr = 0;
    for (unsigned i = 0; i < 6; i++) dbg_syscall_args[i] = 0;
    dbg_sr_valid = false;
    dbg_sr_is_write = false;
    dbg_sr_key = 0;
    dbg_sr_val = dbg_sr_pc = 0;
    dbg_sr_watch_valid = false;
    dbg_sr_watch_key = 0;
    dbg_sr_watch_mode = 1;
    dbg_trap_filter = 0;
    dbg_exc_hist_count = 0;
    memset(dbg_exc_hist, 0, sizeof(dbg_exc_hist));
    reset_state();
  }
  virtual ~bx_isa_arm64_c() {}

  static const char *isa_name() { return "arm64"; }

  const char *mmu_name() const override { return "AArch64 stage-1"; }
  bool mmu_translate(Bit64u vaddr, bx_mmu_access_t access,
                     Bit64u *paddr) override {
    unsigned a = (access == BX_MMU_ACCESS_FETCH) ? 2 :
                 (access == BX_MMU_ACCESS_STORE) ? 1 : 0;
    return translate_addr(vaddr, a, paddr);
  }
  void mmu_flush() override { tlb_flush(); }
  bx_cache_c *mmu_tlb_cache() override { return &tlb; }

  bx_address get_ip_impl() const { return (bx_address) pc; }
  unsigned num_regs() const { return 39; }

  const char *reg_name(unsigned n) const;
  bool get_reg(unsigned n, Bit64u *val) const;
  bool set_reg(unsigned n, Bit64u val);

  bool translate_impl(bx_address vaddr, bx_phy_address *paddr) const {
    Bit64u pa;
    bx_isa_arm64_c *self = const_cast<bx_isa_arm64_c *>(this);
    // Access type 3 = debugger read: walk the page tables but ignore
    // AP/UXN/PXN permission faults so machine-level reads still work.
    if (!self->translate_addr((Bit64u) vaddr, 3, &pa)) return false;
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
  // --- architectural state -------------------------------------------
  Bit64u x[31];
  Bit64u pc;

  // FP/SIMD register file: [0] = low 64 bits, [1] = high 64 bits
  Bit64u v[32][2];
  Bit32u fpcr, fpsr;


  // PSTATE
  bool f_n, f_z, f_c, f_v;
  bool f_i, f_f, f_a, f_d;
  unsigned el;       // 0 = EL0, 1 = EL1
  bool spsel;        // 1 = use SP_EL1

  Bit64u sp_el0, sp_el1;

  // system registers
  Bit64u sctlr_el1, tcr_el1, ttbr0_el1, ttbr1_el1, mair_el1, amair_el1;
  Bit64u vbar_el1, esr_el1, far_el1, elr_el1, spsr_el1;
  Bit64u cpacr_el1, mdscr_el1, tpidr_el0, tpidr_el1, tpidrro_el0;
  Bit64u contextidr_el1, par_el1;
  Bit64u cntfrq_el0;
  Bit64u cntp_ctl, cntp_cval, cntv_ctl, cntv_cval;
  Bit64u cntkctl_el1, cntvoff_el2;
  Bit64u csselr_el1;

  // reservation (single CPU)
  bool reservation_valid;
  Bit64u reservation_addr;
  Bit64u reservation_value;
  unsigned reservation_size;

  bool wfi_waiting;
  Bit32u irq_poll_countdown;
  Bit64u idle_ticks;   // counter credit while the host sleeps in WFI
  Bit64u insn_count;   // diagnostics: instruction samples
  Bit64u hist_pc[1024];
  Bit32u hist_insn[1024];
  Bit64u hist_x0[1024];
  Bit64u hist_x1[1024];
  Bit64u hist_x2[1024];
  Bit64u hist_x3[1024];
  Bit64u hist_x4[1024];
  Bit64u hist_x5[1024];
  Bit64u hist_idx;
  Bit32u cur_insn;
  Bit64u last_pa;
  Bit64u w6_pc[16];
  Bit32u w6_insn[16];
  Bit64u w6_val[16];
  unsigned w6_idx;
  Bit64u w21_pc[16];
  Bit32u w21_insn[16];
  Bit64u w21_val[16];
  unsigned w21_idx;
  Bit64u w19_pc[16];
  Bit32u w19_insn[16];
  Bit64u w19_val[16];
  unsigned w19_idx;
  Bit64u stk_pa[256];
  Bit64u stk_val[256];
  Bit64u stk_pc[256];
  Bit32u stk_insn[256];
  unsigned stk_idx;

  // Debugger: last memory access / event-stop / last exception.
  bool dbg_mem_valid, dbg_mem_is_store;
  Bit64u dbg_mem_addr, dbg_mem_data;
  unsigned dbg_mem_size;
  bool dbg_stop_on_trap, dbg_stop_on_syscall, dbg_stop_on_irq;
  bool dbg_event_pending;
  const char *dbg_event_reason;
  Bit32u dbg_last_esr;
  Bit64u dbg_last_far, dbg_last_elr;
  unsigned dbg_last_exc_type;
  bool dbg_syscall_valid;
  Bit64u dbg_syscall_pc;
  unsigned dbg_syscall_nr;
  Bit64u dbg_syscall_args[6];

  // Debugger: last guest system-register access (for 'sreg').
  bool dbg_sr_valid, dbg_sr_is_write;
  Bit32u dbg_sr_key;
  Bit64u dbg_sr_val, dbg_sr_pc;
  // Stop when the guest writes this packed SYSKEY (0 = disabled).
  bool dbg_sr_watch_valid;
  Bit32u dbg_sr_watch_key;
  unsigned dbg_sr_watch_mode;   // 1=write, 2=read, 3=both
  // Only stop on traps with this ESR EC value (0 = any trap).
  unsigned dbg_trap_filter;

  // Debugger: ring of recent exceptions for 'info ivt'.
  struct arm_exc_hist_t {
    unsigned type;      // 0=sync 1=irq 2=fiq 3=serr
    unsigned from_el;
    Bit32u esr;
    Bit64u far_addr, elr_val, vector_addr;
  };
  arm_exc_hist_t dbg_exc_hist[8];
  unsigned dbg_exc_hist_count;

  // --- direct-mapped TLB --------------------------------------------
  struct tlb_entry {
    Bit64u tag;       // VA >> 12
    Bit64u pa_page;
    Bit64u page_mask; // offset bits valid within the mapped page/block
    Bit8u  ap;        // AP[2:1]
    bool   uxn, pxn;
    bool   valid;
  };
  bx_tlb_cache_c<tlb_entry, 512> tlb;
  bool tlb_verify;   // diagnostic: cross-check TLB entries on user writes

  // --- helpers -------------------------------------------------------
  Bit64u sp() const { return spsel ? sp_el1 : sp_el0; }
  void set_sp(Bit64u v) { if (spsel) sp_el1 = v; else sp_el0 = v; }

  Bit64u reg(unsigned n, bool sp_ok) const {
    if (n == 31) return sp_ok ? sp() : 0;
    return x[n];
  }
  void set_reg(unsigned n, Bit64u v, bool sp_ok) {
    if (n == 31) { if (sp_ok) set_sp(v); return; }
    if (n == 6) {
      unsigned k = w6_idx & 15;
      w6_pc[k] = pc; w6_insn[k] = cur_insn; w6_val[k] = v; w6_idx++;
    }
    if (n == 21) {
      unsigned k = w21_idx & 15;
      w21_pc[k] = pc; w21_insn[k] = cur_insn; w21_val[k] = v; w21_idx++;
    }
    if (n == 19) {
      unsigned k = w19_idx & 15;
      w19_pc[k] = pc; w19_insn[k] = cur_insn; w19_val[k] = v; w19_idx++;
    }
    x[n] = v;
  }
  void set_reg_sf(unsigned n, Bit64u v, bool sf, bool sp_ok) {
    if (!sf) v = (Bit32u) v;
    set_reg(n, v, sp_ok);
  }

  static Bit64u sext(Bit64u v, unsigned bits) {
    if (bits == 0) return 0;
    if (bits >= 64) return v;
    v &= (BX_CONST64(1) << bits) - 1;
    Bit64u m = BX_CONST64(1) << (bits - 1);
    return (v ^ m) - m;
  }
  static Bit64u mask_for(unsigned bits) {
    return (bits >= 64) ? ~BX_CONST64(0) : ((BX_CONST64(1) << bits) - 1);
  }

  // --- SIMD helpers ---------------------------------------------------
  Bit64u vlane(unsigned n, unsigned idx, unsigned esize) const {
    unsigned bit = idx * esize;
    Bit64u m = mask_for(esize);
    if (bit < 64) return (v[n][0] >> bit) & m;
    return (v[n][1] >> (bit - 64)) & m;
  }
  void vset_lane(unsigned n, unsigned idx, unsigned esize, Bit64u val) {
    unsigned bit = idx * esize;
    Bit64u m = mask_for(esize);
    val &= m;
    if (bit < 64) v[n][0] = (v[n][0] & ~(m << bit)) | (val << bit);
    else {
      bit -= 64;
      v[n][1] = (v[n][1] & ~(m << bit)) | (val << bit);
    }
  }
  bool simd_read(unsigned n, Bit64u addr, unsigned bytes) {
    if (bytes == 16) {
      if (!mem_read(addr, 8, &v[n][0])) return false;
      return mem_read(addr + 8, 8, &v[n][1]);
    }
    if (bytes == 8) {
      if (!mem_read(addr, 8, &v[n][0])) return false;
      v[n][1] = 0;
      return true;
    }
    Bit64u t = 0;
    if (bytes == 2) {
      if (!mem_read(addr, 2, &t)) return false;
      v[n][0] = (Bit16u) t;
      v[n][1] = 0;
      return true;
    }
    if (bytes == 1) {
      if (!mem_read(addr, 1, &t)) return false;
      v[n][0] = (Bit8u) t;
      v[n][1] = 0;
      return true;
    }
    if (!mem_read(addr, 4, &t)) return false;
    v[n][0] = (Bit32u) t;
    v[n][1] = 0;
    return true;
  }
  bool simd_write(unsigned n, Bit64u addr, unsigned bytes) {
    if (bytes == 16) {
      if (!mem_write(addr, 8, v[n][0])) return false;
      return mem_write(addr + 8, 8, v[n][1]);
    }
    if (bytes == 8) return mem_write(addr, 8, v[n][0]);
    if (bytes == 2) return mem_write(addr, 2, (Bit16u) v[n][0]);
    if (bytes == 1) return mem_write(addr, 1, (Bit8u) v[n][0]);
    return mem_write(addr, 4, (Bit32u) v[n][0]);
  }
  // Expand an Advanced SIMD modified immediate (already validated).
  static Bit64u simd_expand_imm(unsigned imm8, unsigned cmode, unsigned op) {
    if (cmode & 8) {
      if (cmode == 0xE) {
        // op==1 selects the 64-bit "one bit -> one byte of ones" pattern,
        // e.g. MOVI d31, #0xffffffff00000000 (imm8=0xF0).
        if (op) {
          Bit64u r = 0;
          for (unsigned i = 0; i < 8; i++)
            if ((imm8 >> i) & 1) r |= BX_CONST64(0xFF) << (8 * i);
          return r;
        }
        return BX_CONST64(0x0101010101010101) * (Bit64u) imm8;
      }
      Bit64u imm16 = (Bit64u) imm8 << (((cmode >> 1) & 1) * 8);
      return imm16 * BX_CONST64(0x0001000100010001);
    }
    Bit64u imm32 = (Bit64u) imm8 << ((cmode >> 1) * 8);
    return imm32 | (imm32 << 32);
  }

  static unsigned highest_bit32(Bit32u v) {
    unsigned r = 0;
    while (v >>= 1) r++;
    return r;
  }
  // High 64 bits of the unsigned 64x64 product (MSVC has no __int128).
  static Bit64u mulh64(Bit64u u, Bit64u v) {
    Bit64u u0 = (Bit32u) u, u1 = u >> 32;
    Bit64u v0 = (Bit32u) v, v1 = v >> 32;
    Bit64u w0 = u0 * v0;
    Bit64u t = u1 * v0 + (w0 >> 32);
    Bit64u w1 = (Bit32u) t;
    Bit64u w2 = t >> 32;
    w1 += u0 * v1;
    return u1 * v1 + w2 + (w1 >> 32);
  }
  static int clz64(Bit64u v) {
    if (v == 0) return 64;
    int n = 0;
    if ((v >> 32) == 0) { n += 32; v <<= 32; }
    if ((v >> 48) == 0) { n += 16; v <<= 16; }
    if ((v >> 56) == 0) { n += 8;  v <<= 8; }
    if ((v >> 60) == 0) { n += 4;  v <<= 4; }
    if ((v >> 62) == 0) { n += 2;  v <<= 2; }
    if ((v >> 63) == 0) { n += 1; }
    return n;
  }

  bool cond_true(unsigned c) const {
    switch (c & 0xF) {
      case 0x0: return f_z;
      case 0x1: return !f_z;
      case 0x2: return f_c;
      case 0x3: return !f_c;
      case 0x4: return f_n;
      case 0x5: return !f_n;
      case 0x6: return f_v;
      case 0x7: return !f_v;
      case 0x8: return f_c && !f_z;
      case 0x9: return !f_c || f_z;
      case 0xA: return f_n == f_v;
      case 0xB: return f_n != f_v;
      case 0xC: return !f_z && (f_n == f_v);
      case 0xD: return f_z || (f_n != f_v);
      case 0xE: return true;
      default: return true;
    }
  }

  static Bit64u ror64(Bit64u v, unsigned n) {
    n &= 63;
    return (n == 0) ? v : ((v >> n) | (v << (64 - n)));
  }
  static Bit64u ror_width(Bit64u v, unsigned n, unsigned width) {
    unsigned mask = width - 1;
    n &= mask;
    v &= mask_for(width);
    if (n == 0) return v;
    return ((v >> n) | (v << (width - n))) & mask_for(width);
  }
  static Bit64u shift_op(Bit64u v, unsigned type, unsigned amount, unsigned width) {
    amount &= (width - 1);
    switch (type) {
      case 0: return (v << amount) & mask_for(width);      // LSL
      case 1: return (v & mask_for(width)) >> amount;      // LSR
      case 2: return (Bit64u)((Bit64s) sext(v & mask_for(width), width) >> amount); // ASR
      default: return ror_width(v, amount, width);         // ROR
    }
  }

  // add/sub with carry; b is added as-is (for subtraction pass ~b and carry 1)
  void add_carry(Bit64u a, Bit64u b, unsigned carry, unsigned width,
                 Bit64u *res, bool *n, bool *z, bool *c, bool *v) {
    Bit64u m = mask_for(width);
    Bit64u am = a & m;
    Bit64u bm = b & m;
    Bit64u s1 = (am + bm) & m;
    bool c1 = s1 < am;
    Bit64u s2 = (s1 + carry) & m;
    bool c2 = s2 < s1;
    *res = s2;
    *c = c1 || c2;
    bool sign = (width == 64) ? (((*res) >> 63) & 1) : (((*res) >> 31) & 1);
    bool as = (width == 64) ? ((am >> 63) & 1) : ((am >> 31) & 1);
    bool bs = (width == 64) ? ((bm >> 63) & 1) : ((bm >> 31) & 1);
    *v = (as == bs) && (as != sign);
    *n = sign;
    *z = (*res == 0);
  }

  void set_nzcv(bool n, bool z, bool c, bool v) {
    f_n = n; f_z = z; f_c = c; f_v = v;
  }

  Bit64u decode_bitmask(bool sf, unsigned n, unsigned imms, unsigned immr) {
    unsigned x = (n ? 0x40u : 0u) | ((~imms) & 0x3Fu);
    unsigned len = highest_bit32(x);
    if (len < 1) len = 1;
    unsigned esize = 1u << len;
    unsigned levels = esize - 1;
    unsigned s = imms & levels;
    unsigned r = immr & levels;
    Bit64u welem;
    if (s + 1 >= 64) welem = ~BX_CONST64(0);
    else welem = (BX_CONST64(1) << (s + 1)) - 1;
    welem &= mask_for(esize);
    Bit64u elem = ror_width(welem, r, esize);
    Bit64u v = 0;
    for (unsigned i = 0; i < 64; i += esize) v |= elem << i;
    if (!sf) v &= 0xFFFFFFFFu;
    return v;
  }

  // --- exceptions / MMU ---------------------------------------------
  void reset_state();
  void reset_backend(unsigned type);

  void pack_pstate(Bit64u *v) const;
  void unpack_pstate(Bit64u v);
  void take_exception(unsigned type, Bit32u esr, Bit64u far_addr, unsigned elr_adj);

  bool translate_addr(Bit64u va, unsigned access, Bit64u *pa);
  bool walk_addr(Bit64u va, unsigned access, tlb_entry *e, Bit64u *pa);
  void scan_user_alias(Bit64u pa_page);
  void scan_alias_walk(Bit64u table, unsigned lv, Bit64u va_base,
                       Bit64u target, unsigned *count);
  void tlb_flush() { tlb.cache_flush(); }

  bool read_phys64(Bit64u pa, unsigned len, Bit64u *v);
  bool write_phys64(Bit64u pa, unsigned len, Bit64u v);
  bool mem_read(Bit64u va, unsigned len, Bit64u *v, bool exec = false);
  // Side-effect free read used by diagnostic probes: no watchpoint hits,
  // no permission faults and no exception delivery.
  bool diag_read_va(Bit64u va, unsigned len, Bit64u *v);
  bool mem_write(Bit64u va, unsigned len, Bit64u v);

  void data_abort(Bit64u va, bool write);
  void instr_abort(Bit64u va);

  Bit64u get_sysreg(Bit32u key);
  void set_sysreg(Bit32u key, Bit64u v);

  Bit64u counter() const {
    return bx_pc_system.time_ticks() * 6 + idle_ticks;
  }
  void update_timers();
  void check_irq();

  bool must_stop() const {
    return halted || stop_requested || bx_pc_system.kill_bochs_request;
  }

  void unsupported(Bit32u insn) {
    BX_INFO(("ARM64: unsupported instruction 0x%08x at pc=0x" FMT_LL
             "x, halting", insn, pc));
    dump_state();
    {
      BX_INFO(("ARM64: last 120 instructions:"));
      for (Bit64u i = (hist_idx > 120) ? hist_idx - 120 : 0; i < hist_idx; i++) {
        unsigned k = (unsigned)(i & 1023);
        BX_INFO(("  pc=0x" FMT_LL "x insn=0x%08x", hist_pc[k], hist_insn[k]));
      }
    }
    {
      Bit64u s = sp();
      BX_INFO(("ARM64 stack @0x" FMT_LL "x:", s));
      for (unsigned i = 0; i < 32; i++) {
        Bit64u va = s + (Bit64u) i * 8, pa = 0, v = 0;
        if (!translate_addr(va, 0, &pa)) break;
        if (!read_phys64(pa, 8, &v)) break;
        BX_INFO(("  [sp+%02x] 0x" FMT_LL "x", i * 8, v));
      }
    }
    // Diagnose the code region: look for module signatures nearby.
    if (diag_probes_enabled() && machine_ != NULL) {
      Bit64u lo = (pc > BX_CONST64(0x1000000)) ? pc - BX_CONST64(0x1000000) : pc;
      Bit64u hi = pc + BX_CONST64(0x1000000);
      Bit8u *page = (Bit8u *) malloc(4096);
      unsigned found = 0;
      if (page != NULL) {
        for (Bit64u va = lo & ~BX_CONST64(0xFFF); va < hi && found < 4; va += 4096) {
          Bit64u pa = 0;
          if (!translate_addr(va, 0, &pa)) continue;
          if (!machine_->read_phys((bx_phy_address) pa, 4096, page)) continue;
          for (unsigned off = 0; off + 16 < 4096 && found < 4; off++) {
            if (memcmp(page + off, "vermagic=", 9) != 0) continue;
            char sig[96];
            unsigned k = 0;
            for (; k < sizeof(sig) - 1 && off + 9 + k < 4096; k++) {
              char c = (char) page[off + 9 + k];
              if (c < 0x20 || c > 0x7E) break;
              sig[k] = c;
            }
            sig[k] = 0;
            BX_INFO(("ARM64: module vermagic at va=0x" FMT_LL "x: %s",
                     va + off, sig));
            found++;
            break;
          }
        }
        free(page);
      }
    }
    halted = true;
    bx_pc_system.kill_bochs_request = 1;
  }

  void step_backend();
};

// ---------------------------------------------------------------------
void bx_isa_arm64_c::reset_state()
{
  f_n = f_z = f_c = f_v = false;
  f_i = f_f = f_a = f_d = true;
  el = 1;
  spsel = true;
  sp_el0 = sp_el1 = 0;
  sctlr_el1 = 0;
  tcr_el1 = 0;
  ttbr0_el1 = ttbr1_el1 = 0;
  mair_el1 = 0;
  amair_el1 = 0;
  vbar_el1 = 0;
  esr_el1 = far_el1 = elr_el1 = spsr_el1 = 0;
  cpacr_el1 = mdscr_el1 = 0;
  tpidr_el0 = tpidr_el1 = tpidrro_el0 = 0;
  contextidr_el1 = par_el1 = 0;
  cntfrq_el0 = 62500000;
  cntp_ctl = cntp_cval = cntv_ctl = cntv_cval = 0;
  cntkctl_el1 = cntvoff_el2 = 0;
  csselr_el1 = 0;
  memset(v, 0, sizeof(v));
  fpcr = fpsr = 0;
  reservation_valid = false;
  reservation_addr = reservation_value = 0;
  reservation_size = 0;
  wfi_waiting = false;
  irq_poll_countdown = 0;
  idle_ticks = 0;
  tlb_flush();
}

#if BX_DEBUGGER
unsigned bx_isa_arm64_c::decode_opcode_id(bx_address pc, const Bit8u *buf,
                                          unsigned len, Bit64u encoding)
{
  (void) pc; (void) buf; (void) len;
#if BX_SUPPORT_GEN_INSN_TABLES
  return arm64_decode_generated_len(encoding, 4);
#else
  (void) encoding;
  return 0;
#endif
}
#endif

void bx_isa_arm64_c::reset_backend(unsigned type)
{
  UNUSED(type);
  memset(x, 0, sizeof(x));
  reset_state();
  pc = ARM64_RESET_VECTOR;
  if (machine_ != NULL) {
    bx_address rv = machine_->get_reset_vector();
    if (rv != bx_machine_c::BX_RESET_VECTOR_UNSET) pc = (Bit64u) rv;
    // AArch64 Image boot protocol: x0 = physical address of the DTB.
    x[0] = (Bit64u) machine_->get_dtb_address();
    BX_INFO(("ARM64 reset: pc=0x" FMT_LL "x x0(dtb)=0x" FMT_LL "x",
             pc, x[0]));
  }
#if BX_SUPPORT_GEN_INSN_TABLES
  if (!arm64_selftest_check()) {
    BX_INFO(("ARM64: generated instruction table self-test FAILED"));
  } else {
    BX_INFO(("ARM64: generated instruction table self-test passed"));
  }
#endif
}

void bx_isa_arm64_c::pack_pstate(Bit64u *v) const
{
  Bit64u r = 0;
  if (f_n) r |= BX_CONST64(1) << 31;
  if (f_z) r |= BX_CONST64(1) << 30;
  if (f_c) r |= BX_CONST64(1) << 29;
  if (f_v) r |= BX_CONST64(1) << 28;
  if (f_d) r |= BX_CONST64(1) << 9;
  if (f_a) r |= BX_CONST64(1) << 8;
  if (f_i) r |= BX_CONST64(1) << 7;
  if (f_f) r |= BX_CONST64(1) << 6;
  r |= (Bit64u) el << 2;
  if (spsel) r |= 1;
  *v = r;
}

void bx_isa_arm64_c::unpack_pstate(Bit64u v)
{
  f_n = (v & (BX_CONST64(1) << 31)) != 0;
  f_z = (v & (BX_CONST64(1) << 30)) != 0;
  f_c = (v & (BX_CONST64(1) << 29)) != 0;
  f_v = (v & (BX_CONST64(1) << 28)) != 0;
  f_d = (v & (BX_CONST64(1) << 9)) != 0;
  f_a = (v & (BX_CONST64(1) << 8)) != 0;
  f_i = (v & (BX_CONST64(1) << 7)) != 0;
  f_f = (v & (BX_CONST64(1) << 6)) != 0;
  el = (unsigned)((v >> 2) & 3);
  if (el > 1) el = 1;
  spsel = (v & 1) != 0;
  if (el == 0) spsel = false;
}

void bx_isa_arm64_c::take_exception(unsigned type, Bit32u esr, Bit64u far_addr,
                                    unsigned elr_adj)
{
  dbg_last_esr = esr;
  dbg_last_far = far_addr;
  dbg_last_elr = pc + elr_adj;
  dbg_last_exc_type = type;
  unsigned ec = (esr >> 26) & 0x3F;
  if (type == 0 && ec == 0x15) {         // SVC64
    dbg_syscall_valid = true;
    dbg_syscall_pc = pc;
    dbg_syscall_nr = (unsigned) x[8];
    for (unsigned i = 0; i < 6; i++) dbg_syscall_args[i] = x[i];
  }
  if (dbg_stop_on_syscall && type == 0 && ec == 0x15) {
    dbg_event_pending = true;
    dbg_event_reason = "syscall";
  } else if (dbg_stop_on_irq && type == 1) {
    dbg_event_pending = true;
    dbg_event_reason = "interrupt";
  } else if (dbg_stop_on_trap && type == 0 &&
             (dbg_trap_filter == 0 || ec == dbg_trap_filter)) {
    dbg_event_pending = true;
    dbg_event_reason = "trap";
  }

  Bit64u ps;
  pack_pstate(&ps);
  spsr_el1 = ps;
  elr_el1 = pc + elr_adj;
  esr_el1 = esr;
  if (far_addr != 0 || type == 0) far_el1 = far_addr;

  bool from_lower = (el == 0);
  el = 1;
  spsel = true;
  f_i = f_f = f_a = f_d = true;

  Bit64u base = vbar_el1 & ~BX_CONST64(0x7FF);
  Bit64u off = (from_lower ? 0x400 : 0x200) + type * 0x80;
  pc = base + off;

  unsigned hk = dbg_exc_hist_count & 7;
  dbg_exc_hist[hk].type = type;
  dbg_exc_hist[hk].from_el = from_lower ? 0 : 1;
  dbg_exc_hist[hk].esr = esr;
  dbg_exc_hist[hk].far_addr = far_addr;
  dbg_exc_hist[hk].elr_val = elr_el1;
  dbg_exc_hist[hk].vector_addr = pc;
  dbg_exc_hist_count++;

  static Bit32u exc_count = 0;
  if (exc_count < 24 || (exc_count & 0xFFFFF) == 0) {
    BX_INFO(("ARM64: exception #%u type=%u from_el=%u esr=0x%08x far=0x"
             FMT_LL "x vector=0x" FMT_LL "x", exc_count,
             type, from_lower ? 0u : 1u, esr, far_addr, pc));
  }
  exc_count++;
}

void bx_isa_arm64_c::data_abort(Bit64u va, bool write)
{
  if (el == 0) {
    unsigned k = g_lf_idx & 7;
    g_lf_pc[k] = pc; g_lf_va[k] = va; g_lf_insn[k] = cur_insn;
    for (unsigned i = 0; i < 6; i++) g_lf_x[k][i] = x[i];
    g_lf_idx++;
  }
  static Bit32u da_count = 0;
  if (el == 0 && va > BX_CONST64(0x0000FFFFFFFFFFFF) &&
      va < BX_CONST64(0xFFFF000000000000)) {
    static Bit32u wildc = 0;
    static bool wild_hist_done = false;
    if (wildc < 200) {
      BX_INFO(("ARM64: WILD user abort va=0x" FMT_LL "x %s pc=0x" FMT_LL
               "x insn=0x%08x x0=0x" FMT_LL "x x1=0x" FMT_LL "x x2=0x"
               FMT_LL "x x3=0x" FMT_LL "x x4=0x" FMT_LL "x x5=0x" FMT_LL
               "x lr=0x" FMT_LL "x", va, write ? "write" : "read", pc,
               cur_insn, x[0], x[1], x[2], x[3], x[4], x[5], x[30]));
      wildc++;
    }
    if (!wild_hist_done) {
      wild_hist_done = true;
      BX_INFO(("ARM64: WILD history (pc insn x0..x5):"));
      Bit64u n = (hist_idx > 192) ? hist_idx - 192 : 0;
      for (Bit64u i = n; i < hist_idx; i++) {
        unsigned k = (unsigned)(i & 1023);
        BX_INFO(("  H pc=0x" FMT_LL "x insn=0x%08x"
                 " x0=0x" FMT_LL "x x1=0x" FMT_LL "x x2=0x" FMT_LL
                 "x x3=0x" FMT_LL "x x4=0x" FMT_LL "x x5=0x" FMT_LL "x",
                 hist_pc[k], hist_insn[k], hist_x0[k], hist_x1[k],
                 hist_x2[k], hist_x3[k], hist_x4[k], hist_x5[k]));
      }
      Bit64u dumps[4] = { x[19], x[20], x[5], x[4] };
      for (unsigned d = 0; d < 4; d++) {
        BX_INFO(("ARM64: WILD mem @0x" FMT_LL "x ttbr0=0x" FMT_LL "x:",
                 dumps[d], ttbr0_el1));
        for (unsigned i = 0; i < 16; i++) {
          Bit64u ppa = 0, q = 0;
          if (!translate_addr(dumps[d] + (Bit64u) i * 8, 0, &ppa)) break;
          if (!read_phys64(ppa, 8, &q)) break;
          BX_INFO(("  M [0x" FMT_LL "x] pa=0x" FMT_LL "x = 0x" FMT_LL "x",
                   dumps[d] + (Bit64u) i * 8, ppa, q));
        }
      }
      {
        Bit64u tpa = 0;
        if (x[20] && translate_addr(x[20], 0, &tpa))
          scan_user_alias(tpa & ~BX_CONST64(0xFFF));
      }
    }
  }
  if (el == 0) {
    static Bit32u uda = 0;
    if (uda < 5000) {
      BX_INFO(("ARM64: user data abort va=0x" FMT_LL "x %s pc=0x" FMT_LL
               "x insn=0x%08x x0=0x" FMT_LL "x x1=0x" FMT_LL "x"
               " x8=0x" FMT_LL "x", va, write ? "write" : "read", pc,
               cur_insn, x[0], x[1], x[8]));
      uda++;
    }
  }
  if (da_count < 16 || (da_count & 0xFFFFF) == 0) {
    BX_INFO(("ARM64: data abort #%u va=0x" FMT_LL "x %s pc=0x" FMT_LL
             "x el=%u", da_count, va, write ? "write" : "read", pc, el));
  }
  if (da_count == 0) {
    dump_state();
    BX_INFO(("ARM64: last 512 instructions:"));
    for (Bit64u i = (hist_idx > 512) ? hist_idx - 512 : 0; i < hist_idx; i++) {
      unsigned k = (unsigned)(i & 1023);
      BX_INFO(("  pc=0x" FMT_LL "x insn=0x%08x", hist_pc[k], hist_insn[k]));
    }
    BX_INFO(("ARM64: last writes to x6:"));
    for (unsigned i = (w6_idx > 16) ? w6_idx - 16 : 0; i < w6_idx; i++) {
      unsigned k = i & 15;
      BX_INFO(("  pc=0x" FMT_LL "x insn=0x%08x val=0x" FMT_LL "x",
               w6_pc[k], w6_insn[k], w6_val[k]));
    }
    BX_INFO(("ARM64: last writes to x21:"));
    for (unsigned i = (w21_idx > 16) ? w21_idx - 16 : 0; i < w21_idx; i++) {
      unsigned k = i & 15;
      BX_INFO(("  pc=0x" FMT_LL "x insn=0x%08x val=0x" FMT_LL "x",
               w21_pc[k], w21_insn[k], w21_val[k]));
    }
    BX_INFO(("ARM64: last writes to x19:"));
    for (unsigned i = (w19_idx > 16) ? w19_idx - 16 : 0; i < w19_idx; i++) {
      unsigned k = i & 15;
      BX_INFO(("  pc=0x" FMT_LL "x insn=0x%08x val=0x" FMT_LL "x",
               w19_pc[k], w19_insn[k], w19_val[k]));
    }
    BX_INFO(("ARM64: data abort stack:"));
    {
      Bit64u s = sp();
      for (unsigned i = 0; i < 32; i++) {
        Bit64u va = s + (Bit64u) i * 8, ppa = 0, v = 0;
        if (!translate_addr(va, 0, &ppa)) break;
        if (!read_phys64(ppa, 8, &v)) break;
        BX_INFO(("  [sp+%02x] 0x" FMT_LL "x", i * 8, v));
      }
    }
    BX_INFO(("ARM64: last stack writes:"));
    for (unsigned i = (stk_idx > 100) ? stk_idx - 100 : 0; i < stk_idx; i++) {
      unsigned k = i & 255;
      BX_INFO(("  pc=0x" FMT_LL "x insn=0x%08x pa=0x" FMT_LL "x val=0x" FMT_LL "x",
               stk_pc[k], stk_insn[k], stk_pa[k], stk_val[k]));
    }
  }
  da_count++;
  unsigned ec = (el == 0) ? 0x24 : 0x25;
  Bit32u esr = (ec << 26) | (1u << 25) | (write ? 0x40u : 0) | 0x07u;
  take_exception(0, esr, va, 0);
}

void bx_isa_arm64_c::instr_abort(Bit64u va)
{
  if (el == 0) {
    unsigned k = g_lf_idx & 7;
    g_lf_pc[k] = pc; g_lf_va[k] = va; g_lf_insn[k] = cur_insn;
    for (unsigned i = 0; i < 6; i++) g_lf_x[k][i] = x[i];
    g_lf_idx++;
  }
  static Bit32u ia_count = 0;
  if (el == 0) {
    static Bit32u uia = 0;
    if (uia < 3000) {
      BX_INFO(("ARM64: user instr abort va=0x" FMT_LL "x pc=0x" FMT_LL "x",
               va, pc));
      uia++;
    }
  }
  if (ia_count < 16 || (ia_count & 0xFFFFF) == 0) {
    BX_INFO(("ARM64: instr abort #%u va=0x" FMT_LL "x pc=0x" FMT_LL
             "x el=%u", ia_count, va, pc, el));
  }
  if (ia_count == 0) {
    dump_state();
    BX_INFO(("ARM64: last 40 instructions:"));
    for (Bit64u i = (hist_idx > 40) ? hist_idx - 40 : 0; i < hist_idx; i++) {
      unsigned k = (unsigned)(i & 1023);
      BX_INFO(("  pc=0x" FMT_LL "x insn=0x%08x", hist_pc[k], hist_insn[k]));
    }
  }
  ia_count++;
  unsigned ec = (el == 0) ? 0x20 : 0x21;
  Bit32u esr = (ec << 26) | (1u << 25) | 0x07u;
  take_exception(0, esr, va, 0);
}

// ---------------------------------------------------------------------
bool bx_isa_arm64_c::walk_addr(Bit64u va, unsigned access, tlb_entry *e,
                               Bit64u *pa)
{
  // TBI0/TBI1: bits 63:56 are a tag, not part of the address.
  if ((tcr_el1 & (BX_CONST64(1) << (((va >> 55) & 1) ? 38 : 37))) != 0) {
    va &= BX_CONST64(0x00FFFFFFFFFFFFFF);
  }
  bool hi = ((va >> 55) & 1) != 0;
  Bit64u ttbr = hi ? ttbr1_el1 : ttbr0_el1;
  unsigned tnsz = (unsigned)((tcr_el1 >> (hi ? 16 : 0)) & 0x3F);
  if (tnsz < 16 || tnsz > 39) return false;
  unsigned va_bits = 64 - tnsz;
  unsigned level = 4 - (va_bits - 12 + 8) / 9;
  if (level > 3) return false;

  Bit64u table = ttbr & BX_CONST64(0x0000FFFFFFFFF000);
  Bit64u desc = 0;
  unsigned last_level = level;
  for (unsigned lv = level; lv <= 3; lv++) {
    unsigned shift = 12 + 9 * (3 - lv);
    unsigned index = (unsigned)((va >> shift) & 0x1FF);
    if (!read_phys64(table + (Bit64u) index * 8, 8, &desc))
      return false;
    if ((desc & 1) == 0) return false;         // invalid
    last_level = lv;
    if ((desc & 2) != 0 && lv < 3) {           // table descriptor
      table = desc & BX_CONST64(0x0000FFFFFFFFF000);
      continue;
    }
    break;                                     // block or L3 page
  }

  if ((desc & (BX_CONST64(1) << 10)) == 0) return false; // AF must be set
  Bit8u ap = (Bit8u)((desc >> 6) & 3);
  bool uxn = (desc & (BX_CONST64(1) << 54)) != 0;
  bool pxn = (desc & (BX_CONST64(1) << 53)) != 0;

  if (access != 3) {
    if (access == 1 && (ap & 2)) return false;
    if (el == 0 && !(ap & 1)) return false;
    if (access == 2 && ((el == 0 && uxn) || (el == 1 && pxn))) return false;
  }

  Bit64u pa_page, page_mask;
  if (last_level == 3) {
    pa_page = desc & BX_CONST64(0x0000FFFFFFFFF000);
    page_mask = BX_CONST64(0xFFF);
  } else if (last_level == 2) {
    pa_page = desc & BX_CONST64(0x0000FFFFFFE00000);
    page_mask = BX_CONST64(0x1FFFFF);        // 2MB block
  } else if (last_level == 1) {
    pa_page = desc & BX_CONST64(0x0000FFFFC0000000);
    page_mask = BX_CONST64(0x3FFFFFFF);      // 1GB block
  } else {
    return false;
  }

  e->tag = va >> 12;
  e->pa_page = pa_page;
  e->page_mask = page_mask;
  e->ap = ap;
  e->uxn = uxn;
  e->pxn = pxn;
  e->valid = true;
  *pa = pa_page | (va & page_mask);
  return true;
}

void bx_isa_arm64_c::scan_alias_walk(Bit64u table, unsigned lv,
                                      Bit64u va_base, Bit64u target,
                                      unsigned *count)
{
  if (*count >= 8) return;
  unsigned shift = 12 + 9 * (3 - lv);
  for (unsigned i = 0; i < 512 && *count < 8; i++) {
    Bit64u desc = 0;
    if (!read_phys64(table + (Bit64u) i * 8, 8, &desc)) return;
    if ((desc & 1) == 0) continue;
    Bit64u va = va_base | ((Bit64u) i << shift);
    if ((desc & 2) != 0 && lv < 3) {
      scan_alias_walk(desc & BX_CONST64(0x0000FFFFFFFFF000), lv + 1, va,
                      target, count);
      continue;
    }
    Bit64u pa, size;
    if (lv == 3) {
      pa = desc & BX_CONST64(0x0000FFFFFFFFF000);
      size = 0x1000;
    } else if (lv == 2) {
      pa = desc & BX_CONST64(0x0000FFFFFFE00000);
      size = 0x200000;
    } else if (lv == 1) {
      pa = desc & BX_CONST64(0x0000FFFFC0000000);
      size = BX_CONST64(0x40000000);
    } else {
      continue;
    }
    if (target >= pa && target < pa + size) {
      BX_INFO(("ARM64: alias va=0x" FMT_LL "x -> pa=0x" FMT_LL "x (lv=%u)",
               va, pa, lv));
      (*count)++;
    }
  }
}

void bx_isa_arm64_c::scan_user_alias(Bit64u pa_page)
{
  unsigned tnsz = (unsigned)(tcr_el1 & 0x3F);
  if (tnsz < 16 || tnsz > 39) return;
  unsigned va_bits = 64 - tnsz;
  unsigned level = 4 - (va_bits - 12 + 8) / 9;
  if (level > 3) return;
  Bit64u table = ttbr0_el1 & BX_CONST64(0x0000FFFFFFFFF000);
  unsigned count = 0;
  BX_INFO(("ARM64: alias scan pa_page=0x" FMT_LL "x t0sz=%u lv0=%u",
           pa_page, tnsz, level));
  scan_alias_walk(table, level, 0, pa_page, &count);
  BX_INFO(("ARM64: alias scan done count=%u", count));
}

bool bx_isa_arm64_c::translate_addr(Bit64u va, unsigned access, Bit64u *pa)
{
  if ((sctlr_el1 & 1) == 0) { *pa = va; return true; }

  Bit64u va_eff = va;
  if ((tcr_el1 & (BX_CONST64(1) << (((va >> 55) & 1) ? 38 : 37))) != 0) {
    va_eff &= BX_CONST64(0x00FFFFFFFFFFFFFF);
  }
  Bit64u tag = va_eff >> 12;
  tlb_entry *e = &tlb[(unsigned)((tag * BX_CONST64(2654435761)) >> 55) & 511];
  if (e->valid && e->tag == tag) {
    tlb.note_hit();
    // Diagnostic: verify cached translations against the live page tables
    // for user data accesses, where a stale entry silently corrupts state.
    if (tlb_verify && access != 2 && access != 3 && (va >> 56) == 0) {
      tlb_entry ne; Bit64u npa = 0;
      if (walk_addr(va, access, &ne, &npa) &&
          (ne.pa_page != e->pa_page || ne.ap != e->ap ||
           ne.page_mask != e->page_mask)) {
        static Bit32u vc = 0;
        if (vc < 400) {
          BX_INFO(("ARM64: TLB STALE va=0x" FMT_LL "x pc=0x" FMT_LL
                   "x old_pa=0x" FMT_LL "x new_pa=0x" FMT_LL
                   "x old_ap=%u new_ap=%u ttbr0=0x" FMT_LL "x",
                   va, pc, e->pa_page, ne.pa_page,
                   (unsigned) e->ap, (unsigned) ne.ap, ttbr0_el1));
          vc++;
        }
        *e = ne;
      }
    }
    if (access != 3) {
      if (access == 1 && (e->ap & 2)) return false; // AP[2] = read-only
      if (el == 0 && !(e->ap & 1)) return false;
      if (access == 2 && ((el == 0 && e->uxn) || (el == 1 && e->pxn)))
        return false;
    }
    *pa = e->pa_page | (va_eff & e->page_mask);
    return true;
  }

  tlb.note_miss();
  tlb_entry ne;
  if (!walk_addr(va, access, &ne, pa)) return false;
  *e = ne;
  return true;
}

#if BX_DEBUGGER
bool bx_isa_arm64_c::dbg_walk_page(bx_address vaddr)
{
  Bit64u va = (Bit64u) vaddr;
  dbg_printf("ARM64 translation: va=0x%08x_%08x el=%u sctlr=0x%08x_%08x"
             " tcr=0x%08x_%08x\n",
             GET32H(va), GET32L(va), el,
             GET32H(sctlr_el1), GET32L(sctlr_el1),
             GET32H(tcr_el1), GET32L(tcr_el1));
  dbg_printf("  ttbr0=0x%08x_%08x ttbr1=0x%08x_%08x mair=0x%08x_%08x\n",
             GET32H(ttbr0_el1), GET32L(ttbr0_el1),
             GET32H(ttbr1_el1), GET32L(ttbr1_el1),
             GET32H(mair_el1), GET32L(mair_el1));

  if ((sctlr_el1 & 1) == 0) {
    dbg_printf("  MMU off (SCTLR_EL1.M=0): identity pa=0x%08x_%08x\n",
               GET32H(va), GET32L(va));
    return true;
  }

  bool hi = ((va >> 55) & 1) != 0;
  Bit64u ttbr = hi ? ttbr1_el1 : ttbr0_el1;
  unsigned tnsz = (unsigned)((tcr_el1 >> (hi ? 16 : 0)) & 0x3F);
  dbg_printf("  using %s (T%uSZ=%u)", hi ? "TTBR1" : "TTBR0", hi ? 1 : 0, tnsz);
  if (tnsz < 16 || tnsz > 39) {
    dbg_printf(": invalid T%uSZ\n", hi ? 1 : 0);
    return false;
  }
  unsigned va_bits = 64 - tnsz;
  unsigned level = 4 - (va_bits - 12 + 8) / 9;
  dbg_printf(" va_bits=%u start_level=%u\n", va_bits, level);
  if (level > 3) {
    dbg_printf("  unsupported start level\n");
    return false;
  }

  Bit64u table = ttbr & BX_CONST64(0x0000FFFFFFFFF000);
  Bit64u desc = 0;
  unsigned last_level = level;
  for (unsigned lv = level; lv <= 3; lv++) {
    unsigned shift = 12 + 9 * (3 - lv);
    unsigned index = (unsigned)((va >> shift) & 0x1FF);
    Bit64u desc_addr = table + (Bit64u) index * 8;
    if (!read_phys64(desc_addr, 8, &desc)) {
      dbg_printf("  L%u desc@0x%08x_%08x read error\n",
                 lv, GET32H(desc_addr), GET32L(desc_addr));
      return false;
    }
    dbg_printf("  L%u table=0x%08x_%08x idx=%u desc@0x%08x_%08x = 0x%08x_%08x\n",
               lv, GET32H(table), GET32L(table), index,
               GET32H(desc_addr), GET32L(desc_addr),
               GET32H(desc), GET32L(desc));
    if ((desc & 1) == 0) {
      dbg_printf("  invalid descriptor\n");
      return false;
    }
    last_level = lv;
    if ((desc & 2) != 0 && lv < 3) {
      table = desc & BX_CONST64(0x0000FFFFFFFFF000);
      continue;
    }
    break;
  }

  Bit64u pa_page, page_mask;
  if (last_level == 3) {
    pa_page = desc & BX_CONST64(0x0000FFFFFFFFF000);
    page_mask = BX_CONST64(0xFFF);
  } else if (last_level == 2) {
    pa_page = desc & BX_CONST64(0x0000FFFFFFE00000);
    page_mask = BX_CONST64(0x1FFFFF);
  } else if (last_level == 1) {
    pa_page = desc & BX_CONST64(0x0000FFFFC0000000);
    page_mask = BX_CONST64(0x3FFFFFFF);
  } else {
    dbg_printf("  leaf at unsupported level %u\n", last_level);
    return false;
  }

  Bit64u pa = pa_page | (va & page_mask);
  dbg_printf("  leaf L%u: pa=0x%08x_%08x AP=%u AF=%u %s%s attr_idx=%u\n",
             last_level, GET32H(pa), GET32L(pa),
             (unsigned)((desc >> 6) & 3),
             (unsigned)((desc >> 10) & 1),
             (desc & (BX_CONST64(1) << 54)) ? "UXN " : "",
             (desc & (BX_CONST64(1) << 53)) ? "PXN " : "",
             (unsigned)((desc >> 2) & 7));
  return true;
}

bool bx_isa_arm64_c::dbg_walk_tlb(bx_address vaddr)
{
  Bit64u va = (Bit64u) vaddr;
  Bit64u tag = va >> 12;
  unsigned index = (unsigned)((tag * BX_CONST64(2654435761)) >> 55) & 511;
  tlb_entry *e = &tlb[index];

  dbg_printf("ARM64 TLB lookup: va=0x%08x_%08x slot=%u\n",
             GET32H(va), GET32L(va), index);
  if (e->valid && e->tag == tag) {
    dbg_printf("  hit: pa_page=0x%08x_%08x page_mask=0x%08x_%08x"
               " AP=%u UXN=%u PXN=%u\n",
               GET32H(e->pa_page), GET32L(e->pa_page),
               GET32H(e->page_mask), GET32L(e->page_mask),
               (unsigned) e->ap, (unsigned) e->uxn, (unsigned) e->pxn);
  } else {
    dbg_printf("  miss\n");
  }
  return dbg_walk_page(vaddr);
}

bool bx_isa_arm64_c::dbg_get_named_reg(const char *name, Bit64u *val)
{
  if (val == NULL) return false;
  if (arm_name_eq(name, "trapstop")) { *val = dbg_stop_on_trap; return true; }
  if (arm_name_eq(name, "syscallstop")) { *val = dbg_stop_on_syscall; return true; }
  if (arm_name_eq(name, "irqstop")) { *val = dbg_stop_on_irq; return true; }
  if (arm_name_eq(name, "eventstop")) {
    *val = dbg_stop_on_trap || dbg_stop_on_syscall || dbg_stop_on_irq;
    return true;
  }
  if (arm_name_eq(name, "sysregwatch") || arm_name_eq(name, "srwatch")) {
    *val = dbg_sr_watch_valid ? dbg_sr_watch_key : 0;
    return true;
  }
  if (arm_name_eq(name, "trapfilter")) { *val = dbg_trap_filter; return true; }
  if (arm_name_eq(name, "sysregwatchmode")) {
    *val = dbg_sr_watch_mode;
    return true;
  }
  if (arm_name_eq(name, "fpcr")) { *val = fpcr; return true; }
  if (arm_name_eq(name, "fpsr")) { *val = fpsr; return true; }
  unsigned fidx = 0;
  unsigned fbits = arm_fpreg_parse(name, &fidx);
  if (fbits != 0) {
    Bit64u fv = v[fidx][0];
    *val = (fbits >= 64) ? fv : (fv & ((BX_CONST64(1) << fbits) - 1));
    return true;
  }
  Bit32u key = 0;
  if (!arm_sysreg_lookup(name, &key)) return false;
  *val = get_sysreg(key);
  return true;
}

bool bx_isa_arm64_c::dbg_set_named_reg(const char *name, Bit64u val)
{
  if (arm_name_eq(name, "trapstop")) { dbg_stop_on_trap = (val != 0); return true; }
  if (arm_name_eq(name, "syscallstop")) { dbg_stop_on_syscall = (val != 0); return true; }
  if (arm_name_eq(name, "irqstop")) { dbg_stop_on_irq = (val != 0); return true; }
  if (arm_name_eq(name, "eventstop")) {
    dbg_stop_on_trap = dbg_stop_on_syscall = dbg_stop_on_irq = (val != 0);
    return true;
  }
  if (arm_name_eq(name, "sysregwatch") || arm_name_eq(name, "srwatch")) {
    dbg_sr_watch_key = (Bit32u) val;
    dbg_sr_watch_valid = (val != 0);
    return true;
  }
  if (arm_name_eq(name, "trapfilter")) {
    dbg_trap_filter = (unsigned)(val & 0x3F);
    return true;
  }
  if (arm_name_eq(name, "sysregwatchmode")) {
    unsigned m = (unsigned)(val & 7);
    dbg_sr_watch_mode = (m == 0) ? 1 : m;
    return true;
  }
  if (arm_name_eq(name, "fpcr")) { fpcr = (Bit32u) val; return true; }
  if (arm_name_eq(name, "fpsr")) { fpsr = (Bit32u) val; return true; }
  unsigned fidx = 0;
  unsigned fbits = arm_fpreg_parse(name, &fidx);
  if (fbits != 0) {
    if (fbits >= 64) {
      v[fidx][0] = val;
    } else {
      Bit64u m = (BX_CONST64(1) << fbits) - 1;
      v[fidx][0] = (v[fidx][0] & ~m) | (val & m);
    }
    return true;
  }
  Bit32u key = 0;
  if (!arm_sysreg_lookup(name, &key)) return false;
  set_sysreg(key, val);
  return true;
}

bool bx_isa_arm64_c::dbg_last_mem_access(bool *is_write, bx_address *addr,
                                         unsigned *size, Bit64u *data)
{
  if (!dbg_mem_valid) return false;
  if (is_write != NULL) *is_write = dbg_mem_is_store;
  if (addr != NULL) *addr = (bx_address) dbg_mem_addr;
  if (size != NULL) *size = dbg_mem_size;
  if (data != NULL) *data = dbg_mem_data;
  return true;
}

bool bx_isa_arm64_c::dbg_last_sysreg_access(char *name, unsigned name_size,
                                            bool *is_write, Bit64u *val,
                                            bx_address *pc_out)
{
  if (!dbg_sr_valid) return false;
  const char *sn = arm_sysreg_name(dbg_sr_key);
  if (sn != NULL) {
    snprintf(name, name_size, "%s", sn);
  } else {
    snprintf(name, name_size, "S%u_%u_C%u_C%u_%u",
             (unsigned)((dbg_sr_key >> 14) & 3),
             (unsigned)((dbg_sr_key >> 11) & 7),
             (unsigned)((dbg_sr_key >> 7) & 15),
             (unsigned)((dbg_sr_key >> 3) & 15),
             (unsigned)(dbg_sr_key & 7));
  }
  if (is_write != NULL) *is_write = dbg_sr_is_write;
  if (val != NULL) *val = dbg_sr_val;
  if (pc_out != NULL) *pc_out = (bx_address) dbg_sr_pc;
  return true;
}

bool bx_isa_arm64_c::dbg_take_event_stop(const char **reason)
{
  if (!dbg_event_pending) return false;
  dbg_event_pending = false;
  if (reason != NULL) *reason = dbg_event_reason;
  return true;
}

bool bx_isa_arm64_c::dbg_dump_linux()
{
  Bit64u pstate = 0;
  pack_pstate(&pstate);
  dbg_printf("ARM64 Linux ABI (AArch64): EL%u pc=0x%08x_%08x "
             "sp=0x%08x_%08x pstate=0x%08x_%08x\n",
             el, GET32H(pc), GET32L(pc),
             GET32H(sp()), GET32L(sp()),
             GET32H(pstate), GET32L(pstate));
  dbg_printf("  pt_regs: x0=0x%08x_%08x x1=0x%08x_%08x "
             "x2=0x%08x_%08x x3=0x%08x_%08x\n",
             GET32H(x[0]), GET32L(x[0]), GET32H(x[1]), GET32L(x[1]),
             GET32H(x[2]), GET32L(x[2]), GET32H(x[3]), GET32L(x[3]));
  dbg_printf("    x4=0x%08x_%08x x5=0x%08x_%08x x6=0x%08x_%08x "
             "x7=0x%08x_%08x\n",
             GET32H(x[4]), GET32L(x[4]), GET32H(x[5]), GET32L(x[5]),
             GET32H(x[6]), GET32L(x[6]), GET32H(x[7]), GET32L(x[7]));
  dbg_printf("    x8=0x%08x_%08x x29/fp=0x%08x_%08x x30/lr=0x%08x_%08x\n",
             GET32H(x[8]), GET32L(x[8]), GET32H(x[29]), GET32L(x[29]),
             GET32H(x[30]), GET32L(x[30]));
  dbg_printf("    daif D=%u A=%u I=%u F=%u\n",
             (unsigned) f_d, (unsigned) f_a, (unsigned) f_i, (unsigned) f_f);
  dbg_printf("    tpidr_el0=0x%08x_%08x tpidr_el1=0x%08x_%08x "
             "contextidr=0x%08x_%08x\n",
             GET32H(tpidr_el0), GET32L(tpidr_el0),
             GET32H(tpidr_el1), GET32L(tpidr_el1),
             GET32H(contextidr_el1), GET32L(contextidr_el1));
  dbg_printf("  last exception: type=%u EC=0x%x ESR=0x%08x "
             "FAR=0x%08x_%08x ELR=0x%08x_%08x\n",
             dbg_last_exc_type, (unsigned)((dbg_last_esr >> 26) & 0x3F),
             dbg_last_esr,
             GET32H(dbg_last_far), GET32L(dbg_last_far),
             GET32H(dbg_last_elr), GET32L(dbg_last_elr));
  if (dbg_syscall_valid) {
    dbg_printf("  last SVC: nr=%u pc=0x%08x_%08x "
               "args=0x%08x_%08x,0x%08x_%08x,0x%08x_%08x\n",
               dbg_syscall_nr, GET32H(dbg_syscall_pc), GET32L(dbg_syscall_pc),
               GET32H(dbg_syscall_args[0]), GET32L(dbg_syscall_args[0]),
               GET32H(dbg_syscall_args[1]), GET32L(dbg_syscall_args[1]),
               GET32H(dbg_syscall_args[2]), GET32L(dbg_syscall_args[2]));
  } else {
    dbg_printf("  no SVC recorded yet\n");
  }
  return true;
}

void bx_isa_arm64_c::dbg_dump_sysregs()
{
  dbg_printf("ARM64 system registers (el=%u spsel=%u pc=0x%08x_%08x):\n",
             el, (unsigned) spsel, GET32H(pc), GET32L(pc));
  dbg_printf("  pstate   = N=%u Z=%u C=%u V=%u I=%u F=%u A=%u D=%u\n",
             (unsigned) f_n, (unsigned) f_z, (unsigned) f_c, (unsigned) f_v,
             (unsigned) f_i, (unsigned) f_f, (unsigned) f_a, (unsigned) f_d);
  dbg_printf("  sp_el0   = 0x%08x_%08x\n", GET32H(sp_el0), GET32L(sp_el0));
  dbg_printf("  sp_el1   = 0x%08x_%08x\n", GET32H(sp_el1), GET32L(sp_el1));
  dbg_printf("  sctlr_el1= 0x%08x_%08x\n", GET32H(sctlr_el1), GET32L(sctlr_el1));
  dbg_printf("  tcr_el1  = 0x%08x_%08x\n", GET32H(tcr_el1), GET32L(tcr_el1));
  dbg_printf("  ttbr0_el1= 0x%08x_%08x\n", GET32H(ttbr0_el1), GET32L(ttbr0_el1));
  dbg_printf("  ttbr1_el1= 0x%08x_%08x\n", GET32H(ttbr1_el1), GET32L(ttbr1_el1));
  dbg_printf("  mair_el1 = 0x%08x_%08x\n", GET32H(mair_el1), GET32L(mair_el1));
  dbg_printf("  amair_el1= 0x%08x_%08x fpcr=0x%08x fpsr=0x%08x\n",
             GET32H(amair_el1), GET32L(amair_el1),
             (unsigned) fpcr, (unsigned) fpsr);
  dbg_printf("  vbar_el1 = 0x%08x_%08x\n", GET32H(vbar_el1), GET32L(vbar_el1));
  dbg_printf("  esr_el1  = 0x%08x_%08x\n", GET32H(esr_el1), GET32L(esr_el1));
  dbg_printf("  far_el1  = 0x%08x_%08x\n", GET32H(far_el1), GET32L(far_el1));
  dbg_printf("  elr_el1  = 0x%08x_%08x spsr_el1=0x%08x_%08x\n",
             GET32H(elr_el1), GET32L(elr_el1),
             GET32H(spsr_el1), GET32L(spsr_el1));
  dbg_printf("  cpacr_el1= 0x%08x_%08x mdscr_el1=0x%08x_%08x\n",
             GET32H(cpacr_el1), GET32L(cpacr_el1),
             GET32H(mdscr_el1), GET32L(mdscr_el1));
  dbg_printf("  tpidr_el0= 0x%08x_%08x tpidr_el1=0x%08x_%08x\n",
             GET32H(tpidr_el0), GET32L(tpidr_el0),
             GET32H(tpidr_el1), GET32L(tpidr_el1));
  dbg_printf("  MIDR=0x%08x MPIDR=0x%08x CTR=0x%08x CurrentEL=%u\n",
             (unsigned) get_sysreg(SYSKEY(3,0,0,0,0)),
             (unsigned) get_sysreg(SYSKEY(3,0,0,0,5)),
             (unsigned) get_sysreg(SYSKEY(3,3,0,0,1)), el << 2);
  dbg_printf("  cntfrq   = 0x%08x_%08x cntp_ctl=0x%08x_%08x cntp_cval=0x%08x_%08x\n",
             GET32H(cntfrq_el0), GET32L(cntfrq_el0),
             GET32H(cntp_ctl), GET32L(cntp_ctl),
             GET32H(cntp_cval), GET32L(cntp_cval));
  dbg_printf("  cntv_ctl = 0x%08x_%08x cntv_cval=0x%08x_%08x cntvoff=0x%08x_%08x\n",
             GET32H(cntv_ctl), GET32L(cntv_ctl),
             GET32H(cntv_cval), GET32L(cntv_cval),
             GET32H(cntvoff_el2), GET32L(cntvoff_el2));
  dbg_printf("  SCTLR: M=%u C=%u I=%u WXN=%u EE=%u\n",
             (unsigned)(sctlr_el1 & 1), (unsigned)((sctlr_el1 >> 2) & 1),
             (unsigned)((sctlr_el1 >> 12) & 1), (unsigned)((sctlr_el1 >> 19) & 1),
             (unsigned)((sctlr_el1 >> 25) & 1));
  dbg_printf("  TCR: T0SZ=%u T1SZ=%u TG0=%u TG1=%u IPS=%u AS=%u\n",
             (unsigned)(tcr_el1 & 0x3F), (unsigned)((tcr_el1 >> 16) & 0x3F),
             (unsigned)((tcr_el1 >> 14) & 3), (unsigned)((tcr_el1 >> 30) & 3),
             (unsigned)((tcr_el1 >> 32) & 7), (unsigned)((tcr_el1 >> 36) & 1));
  dbg_printf("  TTBR0: ASID=0x%x BADDR=0x%08x_%08x\n",
             (unsigned)((ttbr0_el1 >> 48) & 0xFFFF),
             GET32H(ttbr0_el1 & BX_CONST64(0x0000FFFFFFFFFFFF)),
             GET32L(ttbr0_el1 & BX_CONST64(0x0000FFFFFFFFFFFF)));
  dbg_printf("  TTBR1: ASID=0x%x BADDR=0x%08x_%08x\n",
             (unsigned)((ttbr1_el1 >> 48) & 0xFFFF),
             GET32H(ttbr1_el1 & BX_CONST64(0x0000FFFFFFFFFFFF)),
             GET32L(ttbr1_el1 & BX_CONST64(0x0000FFFFFFFFFFFF)));
  dbg_printf("  ESR: EC=0x%x IL=%u ISS=0x%x\n",
             (unsigned)((esr_el1 >> 26) & 0x3F),
             (unsigned)((esr_el1 >> 25) & 1), (unsigned)(esr_el1 & 0x1FFFFFF));
  dbg_printf("  SPSR: N=%u Z=%u C=%u V=%u D=%u A=%u I=%u F=%u EL=%u\n",
             (unsigned)((spsr_el1 >> 31) & 1), (unsigned)((spsr_el1 >> 30) & 1),
             (unsigned)((spsr_el1 >> 29) & 1), (unsigned)((spsr_el1 >> 28) & 1),
             (unsigned)((spsr_el1 >> 9) & 1), (unsigned)((spsr_el1 >> 8) & 1),
             (unsigned)((spsr_el1 >> 7) & 1), (unsigned)((spsr_el1 >> 6) & 1),
             (unsigned)((spsr_el1 >> 2) & 3));
  if (dbg_sr_valid) {
    const char *sn = arm_sysreg_name(dbg_sr_key);
    char nb[40];
    if (sn == NULL) {
      snprintf(nb, sizeof(nb), "S%u_%u_C%u_C%u_%u",
               (unsigned)((dbg_sr_key >> 14) & 3),
               (unsigned)((dbg_sr_key >> 11) & 7),
               (unsigned)((dbg_sr_key >> 7) & 15),
               (unsigned)((dbg_sr_key >> 3) & 15),
               (unsigned)(dbg_sr_key & 7));
      sn = nb;
    }
    dbg_printf("  last sysreg: %c %s=0x%08x_%08x pc=0x%08x_%08x\n",
               dbg_sr_is_write ? 'W' : 'R', sn,
               GET32H(dbg_sr_val), GET32L(dbg_sr_val),
               GET32H(dbg_sr_pc), GET32L(dbg_sr_pc));
  } else {
    dbg_printf("  last sysreg: none\n");
  }
  if (dbg_sr_watch_valid) {
    char wb[40];
    const char *wn = arm_sysreg_name(dbg_sr_watch_key);
    if (wn == NULL) {
      snprintf(wb, sizeof(wb), "S%u_%u_C%u_C%u_%u",
               (unsigned)((dbg_sr_watch_key >> 14) & 3),
               (unsigned)((dbg_sr_watch_key >> 11) & 7),
               (unsigned)((dbg_sr_watch_key >> 7) & 15),
               (unsigned)((dbg_sr_watch_key >> 3) & 15),
               (unsigned)(dbg_sr_watch_key & 7));
      wn = wb;
    }
    const char *wm = (dbg_sr_watch_mode & 2)
                       ? ((dbg_sr_watch_mode & 1) ? "RW" : "R")
                       : "W";
    dbg_printf("  sysregwatch: %s (0x%x) %s%s\n", wn, dbg_sr_watch_key, wm,
               (dbg_sr_watch_mode & 4) ? "+chg" : "");
  } else {
    dbg_printf("  sysregwatch: off\n");
  }
  if (dbg_trap_filter != 0) {
    dbg_printf("  trapfilter: EC=0x%x\n", dbg_trap_filter);
  } else {
    dbg_printf("  trapfilter: off\n");
  }
}

bool bx_isa_arm64_c::dbg_dump_fpu()
{
  dbg_printf("ARM64 FP/SIMD registers (FPCR=0x%08x FPSR=0x%08x):\n",
             (unsigned) fpcr, (unsigned) fpsr);
  for (unsigned i = 0; i < 32; i++) {
    dbg_printf("  v%-2u = 0x%08x_%08x_%08x_%08x\n", i,
               GET32H(v[i][1]), GET32L(v[i][1]),
               GET32H(v[i][0]), GET32L(v[i][0]));
  }
  return true;
}

void bx_isa_arm64_c::dbg_dump_trap_table()
{
  static const char *names[16] = {
    "cur EL SP0 sync",   "cur EL SP0 irq",   "cur EL SP0 fiq",   "cur EL SP0 serr",
    "cur EL SPx sync",   "cur EL SPx irq",   "cur EL SPx fiq",   "cur EL SPx serr",
    "lower EL A64 sync", "lower EL A64 irq", "lower EL A64 fiq", "lower EL A64 serr",
    "lower EL A32 sync", "lower EL A32 irq", "lower EL A32 fiq", "lower EL A32 serr",
  };

  dbg_printf("ARM64 exception vectors (VBAR_EL1=0x%08x_%08x):\n",
             GET32H(vbar_el1), GET32L(vbar_el1));
  for (unsigned i = 0; i < 16; i++) {
    Bit64u va = vbar_el1 + (Bit64u) i * 0x80;
    Bit64u pa = 0;
    Bit64u insn = 0;
    if (!translate_addr(va, 2, &pa) || !read_phys64(pa, 8, &insn)) {
      dbg_printf("  +0x%03x %-18s <unmapped>\n", i * 0x80, names[i]);
      continue;
    }
    Bit8u buf[4];
    Bit32u iw = (Bit32u) insn;
    for (unsigned b = 0; b < 4; b++) buf[b] = (Bit8u)(iw >> (8 * b));
    char text[160];
    unsigned ilen = dbg_disasm((bx_address) va, buf, 4, text, sizeof(text));
    dbg_printf("  +0x%03x %-18s %08x  %s\n",
               i * 0x80, names[i], iw, ilen ? text : "");
  }

  if (dbg_exc_hist_count == 0) {
    dbg_printf("  No exceptions recorded yet\n");
    return;
  }
  static const char *types[4] = { "sync", "irq", "fiq", "serr" };
  unsigned n = (dbg_exc_hist_count > 8) ? 8 : dbg_exc_hist_count;
  Bit64u base = vbar_el1 & ~BX_CONST64(0x7FF);
  dbg_printf("  Recent exceptions (oldest to newest, %u total):\n",
             dbg_exc_hist_count);
  for (unsigned i = 0; i < n; i++) {
    const arm_exc_hist_t &e =
        dbg_exc_hist[(dbg_exc_hist_count - n + i) & 7];
    Bit64u off = (e.vector_addr >= base) ? (e.vector_addr - base)
                                         : e.vector_addr;
    dbg_printf("    %-4s from_el=%u EC=0x%02x ESR=0x%08x FAR=0x%08x_%08x"
               " ELR=0x%08x_%08x vec=+0x%03x\n",
               types[e.type & 3], e.from_el,
               (unsigned)((e.esr >> 26) & 0x3F), e.esr,
               GET32H(e.far_addr), GET32L(e.far_addr),
               GET32H(e.elr_val), GET32L(e.elr_val), (unsigned) off);
  }
}
#endif // BX_DEBUGGER

#if BX_DEBUGGER
static const char *const arm_dbg_x[32] = {
  "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7",
  "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15",
  "x16", "x17", "x18", "x19", "x20", "x21", "x22", "x23",
  "x24", "x25", "x26", "x27", "x28", "x29", "x30", "sp"
};
static const char *const arm_dbg_w[32] = {
  "w0", "w1", "w2", "w3", "w4", "w5", "w6", "w7",
  "w8", "w9", "w10", "w11", "w12", "w13", "w14", "w15",
  "w16", "w17", "w18", "w19", "w20", "w21", "w22", "w23",
  "w24", "w25", "w26", "w27", "w28", "w29", "w30", "wsp"
};

#if BX_SUPPORT_GEN_INSN_TABLES
#include "generated/arm64_disasm.inc"
#endif

#ifdef _MSC_VER
#define ARM_DBG_SNPRINTF _snprintf
#else
#define ARM_DBG_SNPRINTF snprintf
#endif

unsigned bx_isa_arm64_c::dbg_disasm(bx_address pc, const Bit8u *buf,
                                    unsigned buflen, char *text,
                                    unsigned text_size)
{
  if (buflen < 4) return 0;
  Bit32u insn = (Bit32u) buf[0] | ((Bit32u) buf[1] << 8) |
                ((Bit32u) buf[2] << 16) | ((Bit32u) buf[3] << 24);
  Bit64u addr = (Bit64u) pc;

#if BX_SUPPORT_GEN_INSN_TABLES
  {
    unsigned gen_len = arm64_format_generated(insn, 4, addr, text, text_size);
    if (gen_len != 0) return gen_len;
  }
#endif

  auto sext = [](Bit64u v, unsigned bits) -> Bit64s {
    Bit64u m = (BX_CONST64(1) << (bits - 1));
    return (Bit64s)((v ^ m) - m);
  };
  auto target = [&](Bit64s off) {
    return (Bit64u)(addr + off);
  };

  if (insn == 0xD503201F) {
    ARM_DBG_SNPRINTF(text, text_size, "nop");
    return 4;
  }

  // B / BL
  if ((insn & 0x7C000000) == 0x14000000) {
    bool link = (insn & 0x80000000) != 0;
    Bit64s off = sext((Bit64u)(insn & 0x03FFFFFF), 26) << 2;
    ARM_DBG_SNPRINTF(text, text_size, "%s 0x%08x_%08x",
                     link ? "bl" : "b",
                     GET32H(target(off)), GET32L(target(off)));
    return 4;
  }

  // B.cond
  if ((insn & 0xFF000010) == 0x54000000) {
    static const char *cond[16] = {
      "eq", "ne", "cs", "cc", "mi", "pl", "vs", "vc",
      "hi", "ls", "ge", "lt", "gt", "le", "al", "nv"
    };
    unsigned c = insn & 15;
    Bit64s off = sext((Bit64u)((insn >> 5) & 0x7FFFF), 19) << 2;
    ARM_DBG_SNPRINTF(text, text_size, "b.%s 0x%08x_%08x", cond[c],
                     GET32H(target(off)), GET32L(target(off)));
    return 4;
  }

  // CBZ / CBNZ
  if ((insn & 0x7E000000) == 0x34000000) {
    bool sf = (insn & 0x80000000) != 0;
    bool nz = (insn & 0x01000000) != 0;
    unsigned rt = insn & 31;
    Bit64s off = sext((Bit64u)((insn >> 5) & 0x7FFFF), 19) << 2;
    ARM_DBG_SNPRINTF(text, text_size, "%s %s, 0x%08x_%08x",
                     nz ? "cbnz" : "cbz",
                     sf ? arm_dbg_x[rt] : arm_dbg_w[rt],
                     GET32H(target(off)), GET32L(target(off)));
    return 4;
  }

  // TBZ / TBNZ
  if ((insn & 0x7E000000) == 0x36000000) {
    bool nz = (insn & 0x01000000) != 0;
    unsigned rt = insn & 31;
    unsigned bit = (unsigned)(((insn >> 31) & 1) << 5) | ((insn >> 19) & 31);
    Bit64s off = sext((Bit64u)((insn >> 5) & 0x3FFF), 14) << 2;
    ARM_DBG_SNPRINTF(text, text_size, "%s %s, #%u, 0x%08x_%08x",
                     nz ? "tbnz" : "tbz", arm_dbg_x[rt], bit,
                     GET32H(target(off)), GET32L(target(off)));
    return 4;
  }

  // BR / BLR / RET
  if ((insn & 0xFFFFFC1F) == 0xD61F0000 ||
      (insn & 0xFFFFFC1F) == 0xD63F0000 ||
      (insn & 0xFFFFFC1F) == 0xD65F0000) {
    unsigned rn = (insn >> 5) & 31;
    const char *mn = ((insn & 0xFFFFFC1F) == 0xD61F0000) ? "br" :
                     ((insn & 0xFFFFFC1F) == 0xD63F0000) ? "blr" : "ret";
    ARM_DBG_SNPRINTF(text, text_size, "%s %s", mn, arm_dbg_x[rn]);
    return 4;
  }

  // ADR / ADRP
  if ((insn & 0x1F000000) == 0x10000000) {
    bool page = (insn & 0x80000000) != 0;
    unsigned rd = insn & 31;
    Bit64s imm = (Bit64s)((((Bit64u)(insn >> 5) & 0x7FFFF) << 2) |
                          ((insn >> 29) & 3));
    imm = sext((Bit64u) imm, 21);
    Bit64u val = page ? ((addr & ~BX_CONST64(0xFFF)) + ((Bit64u) imm << 12))
                      : (addr + (Bit64u) imm);
    ARM_DBG_SNPRINTF(text, text_size, "%s %s, 0x%08x_%08x",
                     page ? "adrp" : "adr", arm_dbg_x[rd],
                     GET32H(val), GET32L(val));
    return 4;
  }

  // ADD / SUB immediate
  if ((insn & 0x1F000000) == 0x11000000) {
    bool sf = (insn & 0x80000000) != 0;
    bool sub = (insn & 0x40000000) != 0;
    bool setflags = (insn & 0x20000000) != 0;
    unsigned shift = (insn >> 22) & 3;
    unsigned imm = (insn >> 10) & 0xFFF;
    if (shift == 1) imm <<= 12;
    unsigned rn = (insn >> 5) & 31;
    unsigned rd = insn & 31;
    const char *mn = sub ? (setflags ? "subs" : "sub")
                         : (setflags ? "adds" : "add");
    if (!sf) {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, #%u", mn,
                       arm_dbg_w[rd], arm_dbg_w[rn], imm);
    } else {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, #%u", mn,
                       arm_dbg_x[rd], arm_dbg_x[rn], imm);
    }
    return 4;
  }

  // MOVN / MOVZ / MOVK
  if ((insn & 0x7F800000) == 0x52800000 ||
      (insn & 0x7F800000) == 0x72800000 ||
      (insn & 0x7F800000) == 0x12800000) {
    bool sf = (insn & 0x80000000) != 0;
    bool keep = (insn & 0x20000000) != 0;
    bool inv = (insn & 0x7F800000) == 0x12800000;
    unsigned hw = (insn >> 21) & 3;
    unsigned imm = (insn >> 5) & 0xFFFF;
    unsigned rd = insn & 31;
    ARM_DBG_SNPRINTF(text, text_size, "%s %s, #0x%x, lsl #%u",
                     inv ? "movn" : (keep ? "movk" : "movz"),
                     sf ? arm_dbg_x[rd] : arm_dbg_w[rd], imm, hw * 16);
    return 4;
  }

  // LDR / STR unsigned offset
  if ((insn & 0x3B000000) == 0x39000000) {
    unsigned size = (insn >> 30) & 3;
    unsigned opc = (insn >> 22) & 3;
    unsigned imm = (insn >> 10) & 0xFFF;
    unsigned rn = (insn >> 5) & 31;
    unsigned rt = insn & 31;
    const char *mn = (opc == 1) ? "ldr" : "str";
    if (opc == 2 && size == 2) mn = "ldrsw";
    ARM_DBG_SNPRINTF(text, text_size, "%s %s, [%s, #%u]",
                     mn, arm_dbg_x[rt], arm_dbg_x[rn], imm << size);
    return 4;
  }

  // LDP / STP (signed offset)
  if ((insn & 0x3A000000) == 0x28000000) {
    bool load = (insn & 0x00400000) != 0;
    unsigned opc = (insn >> 30) & 3;
    unsigned rn = (insn >> 5) & 31;
    unsigned rt = insn & 31;
    unsigned rt2 = (insn >> 10) & 31;
    Bit64s off = sext((Bit64u)((insn >> 15) & 0x7F), 7) << 3;
    ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, [%s, #%d]",
                     load ? ((opc == 1) ? "ldpsw" : "ldp") : "stp",
                     arm_dbg_x[rt], arm_dbg_x[rt2], arm_dbg_x[rn], (int) off);
    return 4;
  }

  // CSEL / CSINC / CSINV / CSNEG (and CSET/CSETM aliases)
  if ((insn & 0x1FE00000) == 0x1A800000) {
    static const char *cond[16] = {
      "eq", "ne", "cs", "cc", "mi", "pl", "vs", "vc",
      "hi", "ls", "ge", "lt", "gt", "le", "al", "nv"
    };
    unsigned sel = (((insn >> 30) & 1) ? 2u : 0u) | ((insn >> 10) & 1);
    static const char *mn[4] = { "csel", "csinc", "csinv", "csneg" };
    unsigned c = (insn >> 12) & 15;
    unsigned rm = (insn >> 16) & 31;
    unsigned rn = (insn >> 5) & 31;
    unsigned rd = insn & 31;
    bool sf = (insn & 0x80000000) != 0;
    if ((sel == 1 || sel == 2) && rn == 31 && rm == 31) {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s",
                       (sel == 1) ? "cset" : "csetm",
                       sf ? arm_dbg_x[rd] : arm_dbg_w[rd], cond[c ^ 1]);
    } else {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, %s, %s", mn[sel],
                       sf ? arm_dbg_x[rd] : arm_dbg_w[rd],
                       sf ? arm_dbg_x[rn] : arm_dbg_w[rn],
                       sf ? arm_dbg_x[rm] : arm_dbg_w[rm], cond[c]);
    }
    return 4;
  }

  // LSE atomics (ARMv8.1): LDADD/LDCLR/LDEOR/LDSET/LD{S,U}{MAX,MIN}/SWP
  if ((insn & 0x3F200C00) == 0x38200000) {
    static const char *lse_op[8] = {
      "ldadd", "ldclr", "ldeor", "ldset",
      "ldsmax", "ldsmin", "ldumax", "ldumin"
    };
    unsigned size = (insn >> 30) & 3;
    bool swp = (insn & 0x00008000) != 0;
    unsigned opc = (insn >> 12) & 7;
    if (!swp || opc == 0) {
      char mn[16];
      bool acq = (insn & 0x00800000) != 0;
      bool rel = (insn & 0x00400000) != 0;
      const char *sz = (size == 0) ? "b" : ((size == 1) ? "h" : "");
      const char *ord = (acq && rel) ? "al" : (acq ? "a" : (rel ? "l" : ""));
      snprintf(mn, sizeof(mn), "%s%s%s", swp ? "swp" : lse_op[opc], sz, ord);
      unsigned rs = (insn >> 16) & 31;
      unsigned rn = (insn >> 5) & 31;
      unsigned rt = insn & 31;
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, [%s]", mn,
                       (size == 3) ? arm_dbg_x[rs] : arm_dbg_w[rs],
                       (size == 3) ? arm_dbg_x[rt] : arm_dbg_w[rt],
                       arm_dbg_x[rn]);
      return 4;
    }
  }

  // CAS / CASA / CASL / CASAL
  if ((insn & 0x3FA07C00) == 0x08A07C00) {
    unsigned size = (insn >> 30) & 3;
    bool acq = (insn & 0x00400000) != 0;
    bool rel = (insn & 0x00008000) != 0;
    char mn[8];
    const char *sz = (size == 0) ? "b" : ((size == 1) ? "h" : "");
    const char *ord = (acq && rel) ? "al" : (acq ? "a" : (rel ? "l" : ""));
    snprintf(mn, sizeof(mn), "cas%s%s", sz, ord);
    unsigned rs = (insn >> 16) & 31;
    unsigned rn = (insn >> 5) & 31;
    unsigned rt = insn & 31;
    ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, [%s]", mn,
                     (size == 3) ? arm_dbg_x[rs] : arm_dbg_w[rs],
                     (size == 3) ? arm_dbg_x[rt] : arm_dbg_w[rt],
                     arm_dbg_x[rn]);
    return 4;
  }

  // CASP / CASPA / CASPL / CASPAL
  if ((insn & 0x3FA07C00) == 0x08207C00) {
    bool wide = (insn & 0x40000000) != 0;
    bool acq = (insn & 0x00400000) != 0;
    bool rel = (insn & 0x00008000) != 0;
    char mn[10];
    const char *ord = (acq && rel) ? "al" : (acq ? "a" : (rel ? "l" : ""));
    snprintf(mn, sizeof(mn), "casp%s", ord);
    unsigned rs = (insn >> 16) & 31;
    unsigned rn = (insn >> 5) & 31;
    unsigned rt = insn & 31;
    const char *r0 = wide ? arm_dbg_x[rs] : arm_dbg_w[rs];
    const char *r1 = wide ? arm_dbg_x[(rs + 1) & 31] : arm_dbg_w[(rs + 1) & 31];
    const char *r2 = wide ? arm_dbg_x[rt] : arm_dbg_w[rt];
    const char *r3 = wide ? arm_dbg_x[(rt + 1) & 31] : arm_dbg_w[(rt + 1) & 31];
    ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, %s, %s, [%s]",
                     mn, r0, r1, r2, r3, arm_dbg_x[rn]);
    return 4;
  }

  // SVC / HVC / SMC
  if ((insn & 0xFFE0001F) == 0xD4000001 ||
      (insn & 0xFFE0001F) == 0xD4000002 ||
      (insn & 0xFFE0001F) == 0xD4000003) {
    unsigned imm = (insn >> 5) & 0xFFFF;
    const char *mn = ((insn & 0xFFE0001F) == 0xD4000001) ? "svc" :
                     ((insn & 0xFFE0001F) == 0xD4000002) ? "hvc" : "smc";
    ARM_DBG_SNPRINTF(text, text_size, "%s #0x%x", mn, imm);
    return 4;
  }

  // ERET
  if (insn == 0xD69F03E0) {
    ARM_DBG_SNPRINTF(text, text_size, "eret");
    return 4;
  }

  // BRK / HLT
  if ((insn & 0xFFE0001F) == 0xD4200000 ||
      (insn & 0xFFE0001F) == 0xD4400000) {
    unsigned imm = (insn >> 5) & 0xFFFF;
    ARM_DBG_SNPRINTF(text, text_size, "%s #0x%x",
                     ((insn & 0xFFE0001F) == 0xD4200000) ? "brk" : "hlt",
                     imm);
    return 4;
  }

  // MRS / MSR (register)
  if (((insn & 0xFFE00000) == 0xD5200000 ||
       (insn & 0xFFE00000) == 0xD5000000) &&
      (insn & 0x00100000) != 0) {
    bool mrs = (insn & 0x00200000) != 0;
    unsigned op0 = (insn >> 19) & 3;
    unsigned op1 = (insn >> 16) & 7;
    unsigned crn = (insn >> 12) & 15;
    unsigned crm = (insn >> 8) & 15;
    unsigned op2 = (insn >> 5) & 7;
    unsigned rt = insn & 31;
    const char *sn = arm_sysreg_name(SYSKEY(op0, op1, crn, crm, op2));
    if (mrs && sn != NULL) {
      ARM_DBG_SNPRINTF(text, text_size, "mrs %s, %s", arm_dbg_x[rt], sn);
    } else if (mrs) {
      ARM_DBG_SNPRINTF(text, text_size, "mrs %s, S%u_%u_C%u_C%u_%u",
                       arm_dbg_x[rt], op0, op1, crn, crm, op2);
    } else if (sn != NULL) {
      ARM_DBG_SNPRINTF(text, text_size, "msr %s, %s", sn, arm_dbg_x[rt]);
    } else {
      ARM_DBG_SNPRINTF(text, text_size, "msr S%u_%u_C%u_C%u_%u, %s",
                       op0, op1, crn, crm, op2, arm_dbg_x[rt]);
    }
    return 4;
  }

  // MSR (immediate): DAIFSet / DAIFClr / SPSel
  if ((insn & 0xFFFFF0FF) == 0xD50340DF ||
      (insn & 0xFFFFF0FF) == 0xD50340FF) {
    ARM_DBG_SNPRINTF(text, text_size, "msr %s, #%u",
                     ((insn & 0xFFFFF0FF) == 0xD50340DF)
                       ? "daifset" : "daifclr",
                     (unsigned)((insn >> 8) & 0xF));
    return 4;
  }
  if ((insn & 0xFFFFF0FF) == 0xD50040BF) {
    ARM_DBG_SNPRINTF(text, text_size, "msr spsel, #%u",
                     (unsigned)((insn >> 8) & 1));
    return 4;
  }

  // Hints and BTI
  if ((insn & 0xFFFFF01F) == 0xD503201F) {
    unsigned hint = (insn >> 5) & 7;
    unsigned crm = (insn >> 8) & 15;
    static const char *hints[6] = {
      "nop", "yield", "wfe", "wfi", "sev", "sevl"
    };
    if (crm == 0 && hint < 6) {
      ARM_DBG_SNPRINTF(text, text_size, "%s", hints[hint]);
    } else if (crm == 4 && hint < 4) {
      static const char *bti[4] = { "bti", "bti c", "bti j", "bti jc" };
      ARM_DBG_SNPRINTF(text, text_size, "%s", bti[hint]);
    } else {
      ARM_DBG_SNPRINTF(text, text_size, "hint #0x%x",
                       (unsigned)(((crm & 0xF) << 3) | hint));
    }
    return 4;
  }

  // Barriers
  if (insn == 0xD50330FF) {
    ARM_DBG_SNPRINTF(text, text_size, "sb");
    return 4;
  }
  if ((insn & 0xFFFFF09F) == 0xD503309F ||
      (insn & 0xFFFFF09F) == 0xD50330BF ||
      (insn & 0xFFFFF09F) == 0xD50330DF) {
    unsigned option = (insn >> 8) & 15;
    if ((insn & 0xFFFFF09F) == 0xD50330DF) {
      ARM_DBG_SNPRINTF(text, text_size, "isb");
    } else if (option == 0xF) {
      ARM_DBG_SNPRINTF(text, text_size, "%s sy",
                       ((insn & 0xFFFFF09F) == 0xD503309F) ? "dsb" : "dmb");
    } else {
      ARM_DBG_SNPRINTF(text, text_size, "%s #0x%x",
                       ((insn & 0xFFFFF09F) == 0xD503309F) ? "dsb" : "dmb",
                       option);
    }
    return 4;
  }
  if (insn == 0xD5033F5F) {
    ARM_DBG_SNPRINTF(text, text_size, "clrex");
    return 4;
  }

  // MOV (register): ORR Rd, XZR, Rm
  if ((insn & 0x7FE0FFE0) == 0x2A0003E0) {
    bool sf = (insn & 0x80000000) != 0;
    unsigned rm = (insn >> 16) & 31;
    unsigned rd = insn & 31;
    ARM_DBG_SNPRINTF(text, text_size, "mov %s, %s",
                     sf ? arm_dbg_x[rd] : arm_dbg_w[rd],
                     sf ? arm_dbg_x[rm] : arm_dbg_w[rm]);
    return 4;
  }

  // ADD / SUB shifted register
  if ((insn & 0x1F200000) == 0x0B000000) {
    bool sf = (insn & 0x80000000) != 0;
    bool sub = (insn & 0x40000000) != 0;
    bool setflags = (insn & 0x20000000) != 0;
    unsigned shift = (insn >> 22) & 3;
    unsigned rm = (insn >> 16) & 31;
    unsigned imm6 = (insn >> 10) & 63;
    unsigned rn = (insn >> 5) & 31;
    unsigned rd = insn & 31;
    static const char *shift_names[4] = { "lsl", "lsr", "asr", "ror" };
    const char *mn = sub ? (setflags ? "subs" : "sub")
                         : (setflags ? "adds" : "add");
    const char *dx = sf ? arm_dbg_x[rd] : arm_dbg_w[rd];
    const char *nx = sf ? arm_dbg_x[rn] : arm_dbg_w[rn];
    const char *mx = sf ? arm_dbg_x[rm] : arm_dbg_w[rm];
    if (imm6 != 0) {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, %s, %s #%u",
                       mn, dx, nx, mx, shift_names[shift], imm6);
    } else {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, %s", mn, dx, nx, mx);
    }
    return 4;
  }

  // Logical shifted register (AND/ORR/EOR/ANDS + inverted forms)
  if ((insn & 0x1F000000) == 0x0A000000) {
    bool sf = (insn & 0x80000000) != 0;
    bool inv = (insn & 0x40000000) != 0;
    unsigned opc = (insn >> 29) & 3;
    unsigned shift = (insn >> 22) & 3;
    unsigned rm = (insn >> 16) & 31;
    unsigned imm6 = (insn >> 10) & 63;
    unsigned rn = (insn >> 5) & 31;
    unsigned rd = insn & 31;
    static const char *logical[4][2] = {
      { "and", "bic" }, { "orr", "orn" }, { "eor", "eon" }, { "ands", "bics" }
    };
    static const char *shift_names[4] = { "lsl", "lsr", "asr", "ror" };
    const char *dx = sf ? arm_dbg_x[rd] : arm_dbg_w[rd];
    const char *nx = sf ? arm_dbg_x[rn] : arm_dbg_w[rn];
    const char *mx = sf ? arm_dbg_x[rm] : arm_dbg_w[rm];
    if (imm6 != 0) {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, %s, %s #%u",
                       logical[opc][inv ? 1 : 0], dx, nx, mx,
                       shift_names[shift], imm6);
    } else {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, %s",
                       logical[opc][inv ? 1 : 0], dx, nx, mx);
    }
    return 4;
  }

  // MADD / MSUB / MUL
  if ((insn & 0x7F200000) == 0x1B000000) {
    bool sf = (insn & 0x80000000) != 0;
    bool sub = (insn & 0x00008000) != 0;
    unsigned rm = (insn >> 16) & 31;
    unsigned ra = (insn >> 10) & 31;
    unsigned rn = (insn >> 5) & 31;
    unsigned rd = insn & 31;
    const char *dx = sf ? arm_dbg_x[rd] : arm_dbg_w[rd];
    const char *nx = sf ? arm_dbg_x[rn] : arm_dbg_w[rn];
    const char *mx = sf ? arm_dbg_x[rm] : arm_dbg_w[rm];
    if (ra == 31) {
      ARM_DBG_SNPRINTF(text, text_size, "mul %s, %s, %s", dx, nx, mx);
    } else {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, %s, %s",
                       sub ? "msub" : "madd", dx, nx, mx,
                       sf ? arm_dbg_x[ra] : arm_dbg_w[ra]);
    }
    return 4;
  }

  // Bitfield: UBFM/SBFM with LSL/LSR/ASR aliases
  if ((insn & 0x7F800000) == 0x53000000 ||
      (insn & 0x7F800000) == 0x13000000) {
    bool sf = (insn & 0x80000000) != 0;
    bool sbfm = (insn & 0x7F800000) == 0x13000000;
    unsigned immr = (insn >> 16) & 63;
    unsigned imms = (insn >> 10) & 63;
    unsigned rn = (insn >> 5) & 31;
    unsigned rd = insn & 31;
    unsigned bits = sf ? 64 : 32;
    unsigned mask = bits - 1;
    const char *dx = sf ? arm_dbg_x[rd] : arm_dbg_w[rd];
    const char *nx = sf ? arm_dbg_x[rn] : arm_dbg_w[rn];
    if (imms == mask) {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, #%u",
                       sbfm ? "asr" : "lsr", dx, nx, immr);
    } else if (!sbfm && (((imms + 1) & mask) == immr)) {
      ARM_DBG_SNPRINTF(text, text_size, "lsl %s, %s, #%u",
                       dx, nx, mask - imms);
    } else {
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, %s, #%u, #%u",
                       sbfm ? "sbfm" : "ubfm", dx, nx, immr, imms);
    }
    return 4;
  }

  // LDR (literal)
  if ((insn & 0x3B000000) == 0x18000000 && !(insn & 0x04000000)) {
    unsigned opc = (insn >> 30) & 3;
    if (opc < 3) {
      unsigned rt = insn & 31;
      Bit64s off = sext((Bit64u)((insn >> 5) & 0x7FFFF), 19) << 2;
      const char *mn = (opc == 1) ? "ldr" : (opc == 0) ? "ldr" : "ldrsw";
      bool xreg = (opc != 0);
      ARM_DBG_SNPRINTF(text, text_size, "%s %s, 0x%08x_%08x", mn,
                       xreg ? arm_dbg_x[rt] : arm_dbg_w[rt],
                       GET32H(target(off)), GET32L(target(off)));
      return 4;
    }
  }

  // LDR/STR unscaled, pre-index and post-index
  if ((insn & 0x3B200000) == 0x38000000 && !(insn & 0x04000000)) {
    unsigned size = (insn >> 30) & 3;
    unsigned opc = (insn >> 22) & 3;
    unsigned rn = (insn >> 5) & 31;
    unsigned rt = insn & 31;
    Bit64s off = sext((Bit64u)((insn >> 12) & 0x1FF), 9);
    unsigned mode = (insn >> 10) & 3;
    const char *mn = NULL;
    if (opc == 0) mn = (mode == 0) ? "stur" : "str";
    else if (opc == 1) mn = (mode == 0) ? "ldur" : "ldr";
    else if (opc == 2 && size == 2) mn = "ldrsw";
    if (mn != NULL && mode != 2) {
      bool xreg = (size == 3) || (opc == 2);
      const char *rtx = xreg ? arm_dbg_x[rt] : arm_dbg_w[rt];
      if (mode == 0) {
        ARM_DBG_SNPRINTF(text, text_size, "%s %s, [%s, #%d]",
                         mn, rtx, arm_dbg_x[rn], (int) off);
      } else if (mode == 1) {
        ARM_DBG_SNPRINTF(text, text_size, "%s %s, [%s], #%d",
                         mn, rtx, arm_dbg_x[rn], (int) off);
      } else {
        ARM_DBG_SNPRINTF(text, text_size, "%s %s, [%s, #%d]!",
                         mn, rtx, arm_dbg_x[rn], (int) off);
      }
      return 4;
    }
  }

  // LDR/STR register offset
  if ((insn & 0x3B200C00) == 0x38200800 && !(insn & 0x04000000)) {
    unsigned size = (insn >> 30) & 3;
    unsigned opc = (insn >> 22) & 3;
    unsigned rm = (insn >> 16) & 31;
    unsigned option = (insn >> 13) & 7;
    bool scaled = (insn & 0x00001000) != 0;
    unsigned rn = (insn >> 5) & 31;
    unsigned rt = insn & 31;
    const char *mn = (opc == 1) ? "ldr" : (opc == 0) ? "str" : NULL;
    if (mn != NULL && (option == 2 || option == 3 ||
                       option == 6 || option == 7)) {
      bool xreg = (size == 3);
      bool wm = (option == 2 || option == 6);
      const char *mod = (option == 2) ? "uxtw" :
                        (option == 3) ? "lsl" :
                        (option == 6) ? "sxtw" : "sxtx";
      if (scaled) {
        ARM_DBG_SNPRINTF(text, text_size, "%s %s, [%s, %s, %s #%u]",
                         mn, xreg ? arm_dbg_x[rt] : arm_dbg_w[rt],
                         arm_dbg_x[rn], wm ? arm_dbg_w[rm] : arm_dbg_x[rm],
                         mod, size);
      } else if (option == 3 || option == 7) {
        ARM_DBG_SNPRINTF(text, text_size, "%s %s, [%s, %s]",
                         mn, xreg ? arm_dbg_x[rt] : arm_dbg_w[rt],
                         arm_dbg_x[rn], arm_dbg_x[rm]);
      } else {
        ARM_DBG_SNPRINTF(text, text_size, "%s %s, [%s, %s, %s]",
                         mn, xreg ? arm_dbg_x[rt] : arm_dbg_w[rt],
                         arm_dbg_x[rn], arm_dbg_w[rm], mod);
      }
      return 4;
    }
  }

  ARM_DBG_SNPRINTF(text, text_size, ".word 0x%08x", (unsigned) insn);
  return 4;
}
#endif // BX_DEBUGGER

bool bx_isa_arm64_c::read_phys64(Bit64u pa, unsigned len, Bit64u *v)
{
  Bit8u buf[8];
  if (machine_ == NULL) return false;
  // Page-table walks and diagnostic probes are host-side reads; they must
  // not count as guest accesses to physical watchpoints.
  if (!diag_read_phys((bx_phy_address) pa, len, buf)) return false;
  Bit64u r = 0;
  for (unsigned i = 0; i < len; i++) r |= (Bit64u) buf[i] << (8 * i);
  *v = r;
  return true;
}

bool bx_isa_arm64_c::write_phys64(Bit64u pa, unsigned len, Bit64u v)
{
  Bit8u buf[8];
  if (machine_ == NULL) return false;
  for (unsigned i = 0; i < len; i++) buf[i] = (Bit8u)(v >> (8 * i));
  return machine_->write_phys((bx_phy_address) pa, len, buf);
}

bool bx_isa_arm64_c::mem_read(Bit64u va, unsigned len, Bit64u *v, bool exec)
{
  if (len == 0) { *v = 0; return true; }
  dbg_va_watch_check((bx_address) va, len, false);
  Bit64u r = 0;
  unsigned done = 0;
  Bit64u first_pa = 0;
  bool got_first = false;

  // Translate per 4K page: a single access may straddle two mappings whose
  // physical pages are not contiguous.
  while (done < len) {
    Bit64u pa = 0;
    if (!translate_addr(va + done, exec ? 2 : 0, &pa)) {
      if (exec) instr_abort(va + done); else data_abort(va + done, false);
      return false;
    }
    if (!got_first) {
      first_pa = pa;
      got_first = true;
      if (exec) last_pa = pa;
    }
    unsigned off = (unsigned)((va + done) & 0xFFF);
    unsigned chunk = 0x1000u - off;
    if (chunk > len - done) chunk = len - done;
    if (chunk > 8) chunk = 8;
    Bit8u tmp[8];
    if (machine_ == NULL || !machine_->read_phys((bx_phy_address) pa, chunk, tmp)) {
      if (exec) instr_abort(va + done);
      else data_abort(va + done, false);
      return false;
    }
    for (unsigned i = 0; i < chunk; i++) {
      if (done + i < 8) r |= (Bit64u) tmp[i] << (8 * (done + i));
    }
    done += chunk;
  }

  Bit64u pa = first_pa;
  if (diag_probes_enabled() &&
      pc >= BX_CONST64(0xffff800080910a90) && pc <= BX_CONST64(0xffff800080910ca0)) {
    static Bit32u idr = 0;
    if (idr < 40) {
      Bit64u tv = 0;
      read_phys64(pa, len > 8 ? 8 : len, &tv);
      BX_INFO(("AMBA: id-read va=0x" FMT_LL "x pa=0x" FMT_LL "x len=%u val=0x"
               FMT_LL "x pc=0x" FMT_LL "x", va, pa, len, tv, pc));
      idr++;
    }
  }
  if (diag_probes_enabled() &&
      pa >= BX_CONST64(0x09000000) && pa < BX_CONST64(0x09001000)) {
    static Bit32u urd = 0;
    if (urd < 40) {
      BX_INFO(("ARM64: uart read va=0x" FMT_LL "x pa=0x" FMT_LL "x len=%u pc=0x"
               FMT_LL "x", va, pa, len, pc));
      urd++;
    }
  }
  if (diag_probes_enabled() &&
      ((pa >= BX_CONST64(0x7FFE0000) && pa < BX_CONST64(0x7FFE1000)) ||
       va >= BX_CONST64(0xffffffffff000000))) {
    static Bit32u fdt_reads = 0;
    if (fdt_reads < 64) {
      Bit64u tmp = 0;
      read_phys64(pa, len > 8 ? 8 : len, &tmp);
      BX_INFO(("ARM64: dtb read va=0x" FMT_LL "x pa=0x" FMT_LL
               "x len=%u exec=%u val=0x" FMT_LL "x pc=0x" FMT_LL "x",
               va, pa, len, exec ? 1u : 0u, tmp, pc));
      fdt_reads++;
    }
  }
  if (diag_probes_enabled() && exec &&
      pa >= BX_CONST64(0x411295E0) && pa <= BX_CONST64(0x41129610)) {
    static bool digit_logged = false;
    if (!digit_logged) {
      digit_logged = true;
      dump_state();
      BX_INFO(("ARM64: digit loop entry va=0x" FMT_LL "x pa=0x" FMT_LL "x sp=0x" FMT_LL "x lr=0x" FMT_LL "x", va, pa, sp(), x[30]));
      for (Bit64u i = (hist_idx > 64) ? hist_idx - 64 : 0; i < hist_idx; i++) {
        unsigned k = (unsigned)(i & 1023);
        BX_INFO(("  pc=0x" FMT_LL "x insn=0x%08x", hist_pc[k], hist_insn[k]));
      }
    }
  }
  *v = r;
  if (!exec) {
    dbg_mem_valid = true;
    dbg_mem_is_store = false;
    dbg_mem_addr = va;
    dbg_mem_size = len;
    dbg_mem_data = r;
  }
  return true;
}

bool bx_isa_arm64_c::diag_read_va(Bit64u va, unsigned len, Bit64u *v)
{
  if (len == 0) { *v = 0; return true; }
  Bit64u r = 0;
  unsigned done = 0;
  while (done < len) {
    Bit64u pa = 0;
    if (!translate_addr(va + done, 3, &pa)) return false;
    unsigned off = (unsigned)((va + done) & 0xFFF);
    unsigned chunk = 0x1000u - off;
    if (chunk > len - done) chunk = len - done;
    if (chunk > 8) chunk = 8;
    Bit8u tmp[8];
    if (!diag_read_phys((bx_phy_address) pa, chunk, tmp)) return false;
    for (unsigned i = 0; i < chunk; i++) {
      if (done + i < 8) r |= (Bit64u) tmp[i] << (8 * (done + i));
    }
    done += chunk;
  }
  *v = r;
  return true;
}

bool bx_isa_arm64_c::mem_write(Bit64u va, unsigned len, Bit64u v)
{
  if (len == 0) return true;
  dbg_va_watch_check((bx_address) va, len, true);
  // Diagnostic: catch the store that writes the loader path fragment
  // "/lib/aar" (8 bytes) into user memory.
  if (diag_probes_enabled() && va < BX_CONST64(0x0001000000000000)) {
    static Bit32u pathw = 0;
    for (unsigned i = 0; i + 8 <= len; i++) {
      Bit64u shifted = v >> (8 * i);  // avoid UB: i up to 15 for 16-byte writes
      if ((shifted & BX_CONST64(0xFFFFFFFFFFFFFFFF)) ==
          BX_CONST64(0x7261612f62696c2f)) {
        if (pathw < 5000) {
          BX_INFO(("ARM64: STORE /lib/aar va=0x" FMT_LL "x len=%u el=%u "
                   "pc=0x" FMT_LL "x insn=0x%08x x0=0x" FMT_LL "x x1=0x"
                   FMT_LL "x x2=0x" FMT_LL "x x3=0x" FMT_LL "x x4=0x"
                   FMT_LL "x x5=0x" FMT_LL "x lr=0x" FMT_LL "x ttbr0=0x"
                   FMT_LL "x",
                   va, len, el, pc, cur_insn, x[0], x[1], x[2], x[3],
                   x[4], x[5], x[30], ttbr0_el1));
          pathw++;
        }
        break;
      }
    }
  }
  Bit64u first_pa = 0;
  bool got_first = false;
  unsigned done = 0;
  while (done < len) {
    Bit64u pa = 0;
    if (!translate_addr(va + done, 1, &pa)) {
      data_abort(va + done, true);
      return false;
    }
    if (!got_first) { first_pa = pa; got_first = true; }
    if (reservation_valid && ((va + done) >> 12) == (reservation_addr >> 12))
      reservation_valid = false;
    unsigned off = (unsigned)((va + done) & 0xFFF);
    unsigned chunk = 0x1000u - off;
    if (chunk > len - done) chunk = len - done;
    if (chunk > 8) chunk = 8;
    Bit8u tmp[8];
    Bit64u shifted_v = (done >= 8) ? 0 : (v >> (8 * done));
    for (unsigned i = 0; i < chunk; i++) {
      tmp[i] = (Bit8u)(shifted_v & 0xFF);
      shifted_v >>= 8;
    }
    if (machine_ == NULL ||
        !machine_->write_phys((bx_phy_address) pa, chunk, tmp)) {
      data_abort(va + done, true);
      return false;
    }
    done += chunk;
  }

  Bit64u pa = first_pa;
  if (diag_probes_enabled() &&
      pa >= BX_CONST64(0x09000000) && pa < BX_CONST64(0x09001000)) {
    static Bit32u uart_writes = 0;
    if (uart_writes < 30) {
      BX_INFO(("ARM64: uart write va=0x" FMT_LL "x pa=0x" FMT_LL
               "x len=%u val=0x" FMT_LL "x pc=0x" FMT_LL "x",
               va, pa, len, v, pc));
      uart_writes++;
    }
  }
  if (diag_probes_enabled() &&
      pa >= BX_CONST64(0x42700000) && pa < BX_CONST64(0x42708000)) {
    unsigned k = stk_idx & 255;
    stk_pa[k] = pa; stk_val[k] = v; stk_pc[k] = pc;
    stk_insn[k] = cur_insn; stk_idx++;
  }
  dbg_mem_valid = true;
  dbg_mem_is_store = true;
  dbg_mem_addr = va;
  dbg_mem_size = len;
  dbg_mem_data = v;
  return true;
}

// ---------------------------------------------------------------------
// System registers
// ---------------------------------------------------------------------
Bit64u bx_isa_arm64_c::get_sysreg(Bit32u key)
{
  switch (key) {
    case SYSKEY(3,0,1,0,0): return sctlr_el1;
    case SYSKEY(3,0,2,0,2): return tcr_el1;
    case SYSKEY(3,0,2,0,0): return ttbr0_el1;
    case SYSKEY(3,0,2,0,1): return ttbr1_el1;
    case SYSKEY(3,0,10,2,0): return mair_el1;
    case SYSKEY(3,0,10,3,0): return amair_el1;
    case SYSKEY(3,0,12,0,0): return vbar_el1;
    case SYSKEY(3,0,5,2,0): return esr_el1;
    case SYSKEY(3,0,6,0,0): return far_el1;
    case SYSKEY(3,0,4,0,1): return elr_el1;
    case SYSKEY(3,0,4,0,0): return spsr_el1;
    case SYSKEY(3,0,4,1,0): return sp_el0;
    case SYSKEY(3,0,4,1,1): return sp_el1;
    case SYSKEY(3,3,13,0,2): return tpidr_el0;
    case SYSKEY(3,3,13,0,3): return tpidrro_el0;
    case SYSKEY(3,0,13,0,4): return tpidr_el1;
    case SYSKEY(3,0,1,0,2): return cpacr_el1;
    case SYSKEY(3,0,0,2,2): return mdscr_el1;
    case SYSKEY(3,0,13,0,1): return contextidr_el1;
    case SYSKEY(3,0,7,4,0): return par_el1;
    case SYSKEY(3,0,0,0,0): return BX_CONST64(0x411FD070); // MIDR: Cortex-A57
    case SYSKEY(3,0,0,0,5): return BX_CONST64(0x80000000); // MPIDR, cpu 0
    case SYSKEY(3,3,0,0,1): return BX_CONST64(0x8444C004); // CTR_EL0
    case SYSKEY(3,3,0,0,7): return BX_CONST64(0x4);        // DCZID: 64-byte ZVA
    case SYSKEY(3,1,0,0,1): return 0;                       // CLIDR
    case SYSKEY(3,1,0,0,0): return 0;                       // CCSIDR
    case SYSKEY(3,2,0,0,0): return csselr_el1;              // CSSELR
    case SYSKEY(3,0,0,4,0): return BX_CONST64(0x00FF0011);  // AA64PFR0
    case SYSKEY(3,0,0,4,1): return 0;                       // AA64PFR1
    case SYSKEY(3,0,0,4,4): return 0;                       // AA64ZFR0
    case SYSKEY(3,0,0,4,5): return 0;                       // AA64DFR0
    // Advertise RNDR (bits 63:60 = 1) so the kernel can seed its CRNG early,
    // and ATOMICS = 2 (bits 23:20) for the LSE atomic instructions.
    // Boots use nokaslr, so the KASLR seed path is not taken.
    case SYSKEY(3,0,0,6,0): return BX_CONST64(0x1000000000200000); // AA64ISAR0
    case SYSKEY(3,0,0,6,1): return 0;                       // AA64ISAR1
    case SYSKEY(3,0,0,6,2): return 0;                       // AA64ISAR2
    case SYSKEY(3,0,0,7,0): return BX_CONST64(0x15);        // AA64MMFR0
    case SYSKEY(3,0,0,7,1): return 0;                       // AA64MMFR1
    case SYSKEY(3,0,0,7,2): return 0;                       // AA64MMFR2
    case SYSKEY(3,0,0,7,3): return 0;                       // AA64MMFR3
    case SYSKEY(3,0,0,0,6): return 0;                       // REVIDR
    case SYSKEY(3,0,0,0,4): return 0;                       // ID_AA64? (pfr)
    case SYSKEY(3,3,14,0,0): return cntfrq_el0;
    case SYSKEY(3,3,14,0,1): return counter();              // CNTPCT
    case SYSKEY(3,3,14,0,2): return counter();              // CNTVCT
    case SYSKEY(3,3,14,2,0):                                // CNTP_TVAL
      return (Bit64u)((Bit64s) cntp_cval - (Bit64s) counter());
    case SYSKEY(3,3,14,2,2): return cntp_cval;              // CNTP_CVAL
    case SYSKEY(3,3,14,2,1): {                              // CNTP_CTL
      Bit64u v = cntp_ctl & 3;
      if ((cntp_ctl & 1) && (counter() >= cntp_cval)) v |= 4;
      return v;
    }
    case SYSKEY(3,3,14,3,0):                                // CNTV_TVAL
      return (Bit64u)((Bit64s) cntv_cval - (Bit64s) counter());
    case SYSKEY(3,3,14,3,2): return cntv_cval;              // CNTV_CVAL
    case SYSKEY(3,3,14,3,1): {                              // CNTV_CTL
      Bit64u v = cntv_ctl & 3;
      if ((cntv_ctl & 1) && (counter() >= cntv_cval)) v |= 4;
      return v;
    }
    case SYSKEY(3,0,14,1,0): return cntkctl_el1;
    case SYSKEY(3,4,14,0,3): return cntvoff_el2;
    case SYSKEY(3,3,4,2,0): {
      Bit64u v = 0;
      if (f_n) v |= BX_CONST64(1) << 31;
      if (f_z) v |= BX_CONST64(1) << 30;
      if (f_c) v |= BX_CONST64(1) << 29;
      if (f_v) v |= BX_CONST64(1) << 28;
      return v;
    }
    case SYSKEY(3,3,4,4,0): return fpcr;
    case SYSKEY(3,3,4,4,1): return fpsr;
    case SYSKEY(3,3,4,2,1): {                               // DAIF
      Bit64u v = 0;
      if (f_d) v |= BX_CONST64(1) << 9;
      if (f_a) v |= BX_CONST64(1) << 8;
      if (f_i) v |= BX_CONST64(1) << 7;
      if (f_f) v |= BX_CONST64(1) << 6;
      return v;
    }
    case SYSKEY(3,0,4,2,0): return spsel ? 1 : 0;           // SPSel
    case SYSKEY(3,0,4,2,2): return (Bit64u) el << 2;        // CurrentEL
    case SYSKEY(3,3,2,4,0):                                  // RNDR
    case SYSKEY(3,3,2,4,1): {                                // RNDRRS
      static Bit64u s = BX_CONST64(0x9E3779B97F4A7C15);
      s ^= bx_pc_system.time_ticks() + BX_CONST64(0x5DEECE66D);
      s ^= s << 13; s ^= s >> 7; s ^= s << 17;
      // Success sets NZCV = 0b0000 (the kernel tests Z with CSET NE).
      set_nzcv(false, false, false, false);
      return s;
    }
    case SYSKEY(3,0,1,3,4): return 0;                       // OSLAR
    case SYSKEY(3,0,1,3,2): return 0;                       // OSLSR: no debug
    case SYSKEY(3,0,0,1,0): return 0;                       // ID_PFR0
    case SYSKEY(3,0,0,1,1): return 0;                       // ID_PFR1
    case SYSKEY(3,0,0,1,2): return 0;                       // ID_DFR0
    case SYSKEY(3,0,0,1,3): return 0;                       // ID_AFR0
    case SYSKEY(3,0,0,1,4): return 0;                       // ID_MMFR0
    case SYSKEY(3,0,0,1,5): return 0;                       // ID_MMFR1
    case SYSKEY(3,0,0,1,6): return 0;                       // ID_MMFR2
    case SYSKEY(3,0,0,1,7): return 0;                       // ID_MMFR3
    case SYSKEY(3,0,0,2,0): return 0;                       // ID_ISFR0
    case SYSKEY(3,0,0,2,1): return 0;                       // ID_ISFR1
    default:
      break;
  }
  static Bit8u seen[65536];
  if (!seen[key & 0xFFFF]) {
    seen[key & 0xFFFF] = 1;
    BX_INFO(("ARM64: unknown sysreg read key=0x%04x", key));
  }
  return 0;
}

void bx_isa_arm64_c::set_sysreg(Bit32u key, Bit64u v)
{
  switch (key) {
    case SYSKEY(3,0,1,0,0):
      sctlr_el1 = v;
      tlb_flush();
      return;
    case SYSKEY(3,0,2,0,2): tcr_el1 = v; tlb_flush(); return;
    case SYSKEY(3,0,2,0,0): ttbr0_el1 = v; tlb_flush(); return;
    case SYSKEY(3,0,2,0,1): ttbr1_el1 = v; tlb_flush(); return;
    case SYSKEY(3,0,10,2,0): mair_el1 = v; return;
    case SYSKEY(3,0,10,3,0): amair_el1 = v; return;
    case SYSKEY(3,0,12,0,0): vbar_el1 = v & ~BX_CONST64(0x7FF); return;
    case SYSKEY(3,0,5,2,0): esr_el1 = v; return;
    case SYSKEY(3,0,6,0,0): far_el1 = v; return;
    case SYSKEY(3,0,4,0,1): elr_el1 = v; return;
    case SYSKEY(3,0,4,0,0): spsr_el1 = v; return;
    case SYSKEY(3,0,4,1,0): sp_el0 = v; return;
    case SYSKEY(3,0,4,1,1): sp_el1 = v; return;
    case SYSKEY(3,3,13,0,2): tpidr_el0 = v; return;
    case SYSKEY(3,3,13,0,3): tpidrro_el0 = v; return;
    case SYSKEY(3,0,13,0,4): tpidr_el1 = v; return;
    case SYSKEY(3,0,1,0,2): cpacr_el1 = v; return;
    case SYSKEY(3,0,0,2,2): mdscr_el1 = v; return;
    case SYSKEY(3,0,13,0,1): contextidr_el1 = v; return;
    case SYSKEY(3,0,7,4,0): par_el1 = v; return;
    case SYSKEY(3,2,0,0,0): csselr_el1 = v; return;
    case SYSKEY(3,3,14,0,0): cntfrq_el0 = v; return;
    case SYSKEY(3,3,14,2,0): cntp_cval = counter() + (Bit64s) v; return;
    case SYSKEY(3,3,14,2,2): cntp_cval = v; return;
    case SYSKEY(3,3,14,2,1): cntp_ctl = v & 3; return;
    case SYSKEY(3,3,14,3,0): cntv_cval = counter() + (Bit64s) v; return;
    case SYSKEY(3,3,14,3,2): cntv_cval = v; return;
    case SYSKEY(3,3,14,3,1): cntv_ctl = v & 3; return;
    case SYSKEY(3,0,14,1,0): cntkctl_el1 = v; return;
    case SYSKEY(3,4,14,0,3): cntvoff_el2 = v; return;
    case SYSKEY(3,3,4,2,0):
      f_n = (v & (BX_CONST64(1) << 31)) != 0;
      f_z = (v & (BX_CONST64(1) << 30)) != 0;
      f_c = (v & (BX_CONST64(1) << 29)) != 0;
      f_v = (v & (BX_CONST64(1) << 28)) != 0;
      return;
    case SYSKEY(3,3,4,4,0): fpcr = (Bit32u) v; return;
    case SYSKEY(3,3,4,4,1): fpsr = (Bit32u) v; return;
    case SYSKEY(3,3,4,2,1):
      f_d = (v & (BX_CONST64(1) << 9)) != 0;
      f_a = (v & (BX_CONST64(1) << 8)) != 0;
      f_i = (v & (BX_CONST64(1) << 7)) != 0;
      f_f = (v & (BX_CONST64(1) << 6)) != 0;
      return;
    case SYSKEY(3,0,4,2,0):                                 // SPSel
      spsel = (v & 1) != 0;
      return;
    case SYSKEY(3,0,1,3,4): return;  // OSLAR
    default:
      break;
  }
  static Bit8u seen[65536];
  if (!seen[key & 0xFFFF]) {
    seen[key & 0xFFFF] = 1;
    BX_INFO(("ARM64: unknown sysreg write key=0x%04x val=0x" FMT_LL "x",
             key, v));
  }
}

// ---------------------------------------------------------------------
void bx_isa_arm64_c::update_timers()
{
  bx_timer_capability_c *timer = timer_capability();
  if (timer == NULL) return;
  Bit64u cnt = counter();
  bool p = (cntp_ctl & 1) && !(cntp_ctl & 2) && cnt >= cntp_cval;
  bool v = (cntv_ctl & 1) && !(cntv_ctl & 2) && cnt >= cntv_cval;
  timer->timer_irq(0, p);
  timer->timer_irq(1, v);
}

void bx_isa_arm64_c::check_irq()
{
  bx_timer_capability_c *timer = timer_capability();
  bx_irq_controller_capability_c *irq = irq_capability();
  if (wfi_waiting) {
    // Advance idle_ticks BEFORE reading the counter so we don't miss a
    // timer that expired while cpu_idle() was sleeping.  cpu_idle() returns
    // quickly when there is nothing for the GUI to do, so this extra
    // get_realtime call is cheap.
    Bit64u t0 = bx_get_realtime64_usec();
    machine_->cpu_idle();
    Bit64u dt = bx_get_realtime64_usec() - t0;
    idle_ticks += dt * 180;  // ~30 MIPS * 6 counter ticks

    // Check timer conditions with the updated counter.
    Bit64u cnt_now = counter();
    bool ptimer = (cntp_ctl & 1) && !(cntp_ctl & 2) && cnt_now >= cntp_cval;
    bool vtimer = (cntv_ctl & 1) && !(cntv_ctl & 2) && cnt_now >= cntv_cval;
    if (vtimer || ptimer) {
      if (timer != NULL) {
        timer->timer_irq(0, ptimer);
        timer->timer_irq(1, vtimer);
      }
    }
    // Architectural WFI wakes on a pending physical interrupt regardless of
    // PSTATE.I.  If interrupts are masked, just resume after the WFI; the
    // caller will unmask and take the pending interrupt itself.
    if (irq != NULL && irq->cpu_irq_pending()) {
      wfi_waiting = false;
      if (!f_i) { g_irq_taken++; take_exception(1, 0, 0, 0); }
      return;
    }
    // Timer has not fired yet: sleep long enough for the counter to catch up.
    // Use a short sleep so the GUI stays responsive.
    Bit64u remaining = 0;
    if ((cntv_ctl & 1) && !(cntv_ctl & 2) && cnt_now < cntv_cval)
      remaining = cntv_cval - cnt_now;
    if ((cntp_ctl & 1) && !(cntp_ctl & 2) && cnt_now < cntp_cval) {
      Bit64u rem_p = cntp_cval - cnt_now;
      if (rem_p < remaining) remaining = rem_p;
    }
    if (remaining > 0) {
      Bit64u sleep_us = remaining / 180;
      if (sleep_us > 10000) sleep_us = 10000;  // cap at 10 ms
      Bit64u t1 = bx_get_realtime64_usec();
      machine_->cpu_idle();
      idle_ticks += (bx_get_realtime64_usec() - t1) * 180;
    }
    return;
  }

  if (irq_poll_countdown == 0) {
    irq_poll_countdown = 63;
    update_timers();
  } else {
    irq_poll_countdown--;
  }

  if (!f_i && irq != NULL && irq->cpu_irq_pending()) {
    g_irq_taken++;
    take_exception(1, 0, 0, 0);
  }
}

// ---------------------------------------------------------------------
void bx_isa_arm64_c::step_backend()
{
  insn_count++;
  dbg_mem_valid = false;
  if ((insn_count & 0xFFFFFF) == 0) {
    BX_INFO(("ARM64 sample: insn=" FMT_LL "d pc=0x" FMT_LL "x el=%u M=%u "
             "daif=%u%u%u%u wfi=%u irqs=%llu", insn_count, pc, el,
             (unsigned)(sctlr_el1 & 1), f_d, f_a, f_i, f_f,
             wfi_waiting ? 1u : 0u, (unsigned long long) g_irq_taken));
    g_irq_taken = 0;
    if (diag_probes_enabled() &&
        pc >= BX_CONST64(0xffff800080140000) &&
        pc <= BX_CONST64(0xffff800080280000)) {
      static unsigned ispin = 0;
      if (ispin < 24) {
        ispin++;
        BX_INFO(("ARM64: IRQ spin at pc=0x" FMT_LL "x cntv_ctl=0x" FMT_LL
                 "x cntv_cval=0x" FMT_LL "x cnt=0x" FMT_LL "x",
                 pc, cntv_ctl, cntv_cval, counter()));
        bx_irq_controller_capability_c *irq = irq_capability();
        if (irq != NULL) {
          irq->debug_irq(27);
          irq->debug_irq(30);
          irq->debug_irq(33);
          irq->debug_irq(34);
        }
      }
    }
    if (diag_probes_enabled() &&
        pc >= BX_CONST64(0xffff800080f04000) &&
        pc <= BX_CONST64(0xffff800080f08000)) {
      static bool delay_logged = false;
      if (!delay_logged) {
        delay_logged = true;
        dump_state();
        BX_INFO(("ARM64: delay loop stack:"));
        Bit64u s = sp();
        for (unsigned i = 0; i < 24; i++) {
          Bit64u va = s + (Bit64u) i * 8, pa = 0, v = 0;
          if (!translate_addr(va, 0, &pa)) break;
          if (!read_phys64(pa, 8, &v)) break;
          BX_INFO(("  [sp+%02x] 0x" FMT_LL "x", i * 8, v));
        }
      }
    }
  }
  check_irq();
  if (halted) return;

  Bit64u iv = 0;
  if (!mem_read(pc, 4, &iv, true)) return;
  Bit32u insn = (Bit32u) iv;
  cur_insn = insn;
  if (diag_probes_enabled()) {
    {
      static Bit32u rnd_logs = 0;
      if (rnd_logs < 24 &&
          (pc == BX_CONST64(0xffff8000803552a8) ||
           pc == BX_CONST64(0xffff8000803552f4) ||
           pc == BX_CONST64(0xffff800080355310) ||
           pc == BX_CONST64(0xffff800080355314) ||
           pc == BX_CONST64(0xffff800080355318))) {
        BX_INFO(("ARM64 rnd: pc=0x" FMT_LL "x x0=0x" FMT_LL "x x1=0x"
                 FMT_LL "x x19=0x" FMT_LL "x x2=0x" FMT_LL "x", pc, x[0],
                 x[1], x[19], x[2]));
        rnd_logs++;
      }
    }
    {
      static bool strn_armed = false;
      static Bit32u strn_steps = 0;
      if (pc == BX_CONST64(0xffff800080f085f8) &&
          x[0] == BX_CONST64(0xffff8000810393ce)) {
        strn_armed = true; strn_steps = 0;
      }
      if (strn_armed && strn_steps < 90 &&
          pc >= BX_CONST64(0xffff800080f08618) &&
          pc <= BX_CONST64(0xffff800080f086b8)) {
        BX_INFO(("ARM64 strn: pc=0x" FMT_LL "x x1=0x" FMT_LL "x x2=0x"
                 FMT_LL "x x3=0x" FMT_LL "x x4=0x" FMT_LL "x x8=0x"
                 FMT_LL "x x14=0x" FMT_LL "x z=%u", pc, x[1], x[2], x[3],
                 x[4], x[8], x[14], f_z ? 1u : 0u));
        strn_steps++;
        if (pc == BX_CONST64(0xffff800080f086b8) ||
            pc == BX_CONST64(0xffff800080f08670)) strn_armed = false;
      }
    }
    {
      static Bit32u drbg_logs = 0;
      if (drbg_logs < 6 &&
          (pc == BX_CONST64(0xffff800081d7c1e8) ||
           pc == BX_CONST64(0xffff800081d7c1ec))) {
        char sbuf[24]; unsigned sn = 0;
        Bit64u q0 = 0;
        for (; sn < 16; sn++) {
          Bit64u ppa = 0, ch = 0;
          if (!translate_addr(x[21] + sn, 0, &ppa)) break;
          if (!read_phys64(ppa, 1, &ch)) break;
          if (sn < 8) q0 |= (ch & 0xFF) << (8 * sn);
          sbuf[sn] = (char) ch;
        }
        sbuf[sn] = 0;
        BX_INFO(("ARM64 drbg: pc=0x" FMT_LL "x x21=0x" FMT_LL "x x0=0x"
                 FMT_LL "x str='%s' q0=0x" FMT_LL "x", pc, x[21], x[0],
                 sbuf, q0));
        drbg_logs++;
      }
    }
    {
      static Bit32u clone_logs = 0;
      if (clone_logs < 40 &&
          (pc == BX_CONST64(0xffff8000800a61e0) ||
           pc == BX_CONST64(0xffff8000800a61ec) ||
           pc == BX_CONST64(0xffff8000800a4398) ||
           pc == BX_CONST64(0xffff8000800a4470) ||
           pc == BX_CONST64(0xffff8000800a4474) ||
           pc == BX_CONST64(0xffff8000800a4bec) ||
           pc == BX_CONST64(0xffff8000800a4bf0))) {
        BX_INFO(("ARM64 clone: pc=0x" FMT_LL "x insn=0x%08x "
                 "x0=0x" FMT_LL "x x1=0x" FMT_LL "x x2=0x" FMT_LL
                 "x x25=0x" FMT_LL "x z=%u", pc, insn, x[0], x[1], x[2],
                 x[25], f_z ? 1u : 0u));
        clone_logs++;
      }
    }
    if (pc == BX_CONST64(0xffff800081d4f528)) {  // fork_idle
      static bool fi_logged = false;
      if (!fi_logged) {
        fi_logged = true;
        Bit64u off0 = 0, base = 0, node = 0;
        Bit64u pa = 0;
        bool ok1 = translate_addr(BX_CONST64(0xffff800082063208), 0, &pa) &&
                   read_phys64(pa, 8, &off0);
        bool ok2 = translate_addr(BX_CONST64(0xffff8000817035a8), 0, &pa) &&
                   read_phys64(pa, 8, &base);
        Bit64u np = BX_CONST64(0xffff800081f95200) + off0;
        bool ok3 = translate_addr(np, 0, &pa) && read_phys64(pa, 8, &node);
        BX_INFO(("ARM64: fork_idle: per_cpu_offset[0]=0x" FMT_LL "x (ok=%u) "
                 "pcpu_base=0x" FMT_LL "x (ok=%u) &numa_node=0x" FMT_LL
                 "x node=0x" FMT_LL "x (ok=%u)", off0, ok1 ? 1u : 0u,
                 base, ok2 ? 1u : 0u, np, node, ok3 ? 1u : 0u));
      }
    }

    if (pc == BX_CONST64(0xffff800080f37050)) {
      static bool panic_logged = false;
      if (!panic_logged) {
        panic_logged = true;
        char pbuf[200];
        unsigned pn = 0;
        Bit64u pva = x[0];
        for (; pn < sizeof(pbuf) - 1; pn++) {
          Bit64u ppa = 0, pc8 = 0;
          if (!translate_addr(pva + pn, 0, &ppa)) break;
          if (!read_phys64(ppa, 1, &pc8)) break;
          pbuf[pn] = (char) pc8;
          if (pbuf[pn] == 0) break;
        }
        pbuf[pn] = 0;
        BX_INFO(("ARM64: panic(\"%s\") x1=0x" FMT_LL "x x2=0x" FMT_LL
                 "x lr=0x" FMT_LL "x sp=0x" FMT_LL "x", pbuf,
                 x[1], x[2], x[30], sp()));
        for (unsigned i = 0; i < 24; i++) {
          Bit64u va = sp() + (Bit64u) i * 8, pa = 0, v = 0;
          if (!translate_addr(va, 0, &pa)) break;
          if (!read_phys64(pa, 8, &v)) break;
          BX_INFO(("  [sp+%02x] 0x" FMT_LL "x", i * 8, v));
        }
      }
    }
    if (last_pa >= BX_CONST64(0x4110ABE0) && last_pa <= BX_CONST64(0x4110AC60)) {
      static Bit32u fdtc = 0;
      if (fdtc < 120) {
        BX_INFO(("fdtchk pc=0x" FMT_LL "x insn=0x%08x x1=0x" FMT_LL
                 "x x3=0x" FMT_LL "x x4=0x" FMT_LL "x nzcv=%u%u%u%u",
                 pc, insn, x[1], x[3], x[4], f_n, f_z, f_c, f_v));
        fdtc++;
      }
    }
    if (last_pa == BX_CONST64(0x411295EC)) {
      static Bit32u dc = 0;
      if ((dc++ & 0x1FFFFF) == 0) {
        BX_INFO(("dig pc=0x" FMT_LL "x x0=0x" FMT_LL "x x1=0x" FMT_LL
                 "x w2=0x%08x nzcv=%u%u%u%u", pc, x[0], x[1],
                 (Bit32u) x[2], f_n, f_z, f_c, f_v));
      }
    }
    {
      static bool vm_logged = false;
      if (!vm_logged && pc >= BX_CONST64(0xffffc00000000000) &&
          pc < BX_CONST64(0xffffd00000000000)) {
        vm_logged = true;
        dump_state();
        BX_INFO(("ARM64: entered 0xffffc... region at pc=0x" FMT_LL "x", pc));
        BX_INFO(("ARM64: last 64 instructions:"));
        for (Bit64u i = (hist_idx > 64) ? hist_idx - 64 : 0; i < hist_idx; i++) {
          unsigned k = (unsigned)(i & 1023);
          BX_INFO(("  pc=0x" FMT_LL "x insn=0x%08x", hist_pc[k], hist_insn[k]));
        }
      }
    }
    {
      static Bit32u trace_count = 0;
      if ((pc >= BX_CONST64(0x41f46ec0) && pc <= BX_CONST64(0x41f471c0)) &&
          trace_count < 800) {
        BX_INFO(("trace pc=0x" FMT_LL "x insn=0x%08x x0=0x" FMT_LL
                 "x x1=0x" FMT_LL "x x6=0x" FMT_LL "x x19=0x" FMT_LL
                 "x x21=0x" FMT_LL "x x22=0x" FMT_LL "x x26=0x" FMT_LL
                 "x x28=0x" FMT_LL "x sp=0x" FMT_LL "x", pc, insn,
                 x[0], x[1], x[6], x[19], x[21], x[22], x[26], x[28], sp()));
        trace_count++;
      }
    }
    if (pc == BX_CONST64(0xffff800080185708)) {  // load_module(info, uargs, flags)
      static Bit32u lmc = 0;
      if (lmc < 32) {
        Bit64u namep = 0;
        if (diag_read_va(x[0], 8, &namep) && namep) {
          char nm[64]; unsigned n = 0;
          for (; n < 63; n++) {
            Bit64u pa = 0, c = 0;
            if (!translate_addr(namep + n, 0, &pa)) break;
            if (!read_phys64(pa, 1, &c)) break;
            nm[n] = (char) c;
            if (!c) break;
          }
          nm[n] = 0;
          BX_INFO(("MODULE: load_module \"%s\"", nm));
        }
        lmc++;
      }
    }
    if (pc == BX_CONST64(0xffff800080185168)) {  // do_init_module(struct module *mod)
      static Bit32u dmc = 0;
      if (dmc < 32) {
        char nm[64]; unsigned n = 0;
        Bit64u np = x[0] + 16;   // state, list, then name
        for (; n < 63; n++) {
          Bit64u pa = 0, c = 0;
          if (!translate_addr(np + n, 0, &pa)) break;
          if (!read_phys64(pa, 1, &c)) break;
          nm[n] = (char) c;
          if (!c) break;
        }
        nm[n] = 0;
        BX_INFO(("MODULE: do_init_module \"%s\"", nm));
        dmc++;
      }
    }
    if (pc == BX_CONST64(0xffff8000800be568)) {  // __send_signal_locked
      static Bit32u ssc = 0;
      if ((int) x[0] == 11 && ssc < 60) {
        Bit64u si_addr = 0, si_code = 0;
        diag_read_va(x[1] + 8, 4, &si_code);
        diag_read_va(x[1] + 16, 8, &si_addr);
        BX_INFO(("SENDSIG: sig=%d code=%d addr=0x" FMT_LL "x",
                 (int) x[0], (int) si_code, si_addr));
        ssc++;
      }
    }
    if (pc == BX_CONST64(0xffff8000800c0c28)) {  // force_sig_fault
      static Bit32u fsf2 = 0;
      if (fsf2 < 40) {
        BX_INFO(("FORCESIG: fault sig=%d code=%d addr=0x" FMT_LL "x",
                 (int) x[0], (int) x[1], x[2]));
        fsf2++;
      }
    }
    if (pc == BX_CONST64(0xffff8000800c0cd0)) {  // force_sigsegv
      static Bit32u fsv = 0;
      if (fsv < 40) {
        BX_INFO(("FORCESIG: sigsegv sig=%d", (int) x[0]));
        fsv++;
      }
    }
    if (pc == BX_CONST64(0xffff8000800c0b88)) {  // force_sig
      static Bit32u fsg = 0;
      if (fsg < 40) {
        BX_INFO(("FORCESIG: generic sig=%d", (int) x[0]));
        fsg++;
      }
    }
    if (pc == BX_CONST64(0xffff80008001fea8)) {  // arm64_force_sig_fault
      static Bit32u fsf = 0;
      if (fsf < 300) {
        char nm[48]; unsigned n = 0;
        for (; n < 47; n++) {
          Bit64u pa = 0, c = 0;
          if (!translate_addr(x[3] + n, 0, &pa)) break;
          if (!read_phys64(pa, 1, &c)) break;
          nm[n] = (char) c;
          if (!c) break;
        }
        nm[n] = 0;
        BX_INFO(("SIGFAULT: sig=%d code=%d addr=0x" FMT_LL "x \"%s\"",
                 (int) x[0], (int) x[1], x[2], nm));
        for (Bit64u i = (g_lf_idx > 8 ? g_lf_idx - 8 : 0); i < g_lf_idx; i++) {
          unsigned k = (unsigned)(i & 7);
          BX_INFO(("  UF pc=0x" FMT_LL "x insn=0x%08x va=0x" FMT_LL
                   "x x0=0x" FMT_LL "x x1=0x" FMT_LL "x x2=0x" FMT_LL
                   "x x3=0x" FMT_LL "x x4=0x" FMT_LL "x x5=0x" FMT_LL "x",
                   g_lf_pc[k], g_lf_insn[k], g_lf_va[k], g_lf_x[k][0],
                   g_lf_x[k][1], g_lf_x[k][2], g_lf_x[k][3], g_lf_x[k][4],
                   g_lf_x[k][5]));
        }
        for (Bit64u i = (hist_idx > 6) ? hist_idx - 6 : 0; i < hist_idx; i++) {
          unsigned k = (unsigned)(i & 1023);
          BX_INFO(("  last pc=0x" FMT_LL "x insn=0x%08x", hist_pc[k], hist_insn[k]));
        }
        fsf++;
      }
    }
    if (pc == BX_CONST64(0xffff800080910a0c)) {  // after dev_pm_domain_attach
      BX_INFO(("AMBA: pm_attach ret=%d", (int) x[0]));
    }
    if (pc == BX_CONST64(0xffff800080910a64)) {  // after amba_get_enable_pclk
      BX_INFO(("AMBA: pclk ret=%d", (int) x[0]));
    }
    if (pc == BX_CONST64(0xffff800080910de8)) {  // amba_device_add
      static Bit32u aac = 0;
      if (aac < 16) { BX_INFO(("AMBA: device_add x0=0x" FMT_LL "x", x[0])); aac++; }
    }
    if (pc == BX_CONST64(0xffff8000809109e8)) {  // amba_read_periphid
      static Bit32u arc = 0;
      if (arc < 16) { BX_INFO(("AMBA: read_periphid x0=0x" FMT_LL "x", x[0])); arc++; }
    }
    if (pc == BX_CONST64(0xffff800080a4ca90)) {  // pl011_probe
      static Bit32u ppc = 0;
      if (ppc < 16) { BX_INFO(("AMBA: pl011_probe x0=0x" FMT_LL "x", x[0])); ppc++; }
    }
    if (pc == BX_CONST64(0xffff800081d42b78)) {  // initramfs do_name
      static Bit32u irc = 0;
      if (irc < 60) {
        Bit64u strp = 0, nm[16]; unsigned n = 0;
        char nm2[128];
        if (diag_read_va(BX_CONST64(0xffff800081e39148), 8, &strp) && strp) {
          for (; n < 127; n++) {
            Bit64u pa = 0, c = 0;
            if (!translate_addr(strp + n, 0, &pa)) break;
            if (!read_phys64(pa, 1, &c)) break;
            nm2[n] = (char) c;
            if (!c) break;
          }
          nm2[n] = 0;
          BX_INFO(("IRFS: do_name \"%s\"", nm2));
        }
        (void) nm;
        irc++;
      }
    }
    if (pc == BX_CONST64(0xffff800081d71ad8)) {  // init_mknod(path, mode, dev)
      static Bit32u mnc = 0;
      if (mnc < 30) {
        char nm2[128]; unsigned n = 0;
        for (; n < 127; n++) {
          Bit64u pa = 0, c = 0;
          if (!translate_addr(x[0] + n, 0, &pa)) break;
          if (!read_phys64(pa, 1, &c)) break;
          nm2[n] = (char) c;
          if (!c) break;
        }
        nm2[n] = 0;
        BX_INFO(("IRFS: mknod \"%s\" mode=0%o dev=0x%x", nm2,
                 (unsigned) x[1], (unsigned) x[2]));
        mnc++;
      }
    }
    if (pc == BX_CONST64(0xffff8000804648a8)) {  // __arm64_sys_execve(regs)
      static Bit32u sxc = 0;
      if (sxc < 256) {
        Bit64u up = 0;
        if (diag_read_va(x[0], 8, &up) && up) {
          char fn[128]; unsigned n = 0;
          for (; n < 127; n++) {
            Bit64u pa = 0, c = 0;
            if (!translate_addr(up + n, 0, &pa)) break;
            if (!read_phys64(pa, 1, &c)) break;
            fn[n] = (char) c;
            if (!c) break;
          }
          fn[n] = 0;
          BX_INFO(("USEREXEC: \"%s\"", fn));
        }
        sxc++;
      }
    }
    if (pc == BX_CONST64(0xffff800080463a28)) {  // kernel_execve
      static Bit32u kec = 0;
      if (kec < 128) {
        char fn[128]; unsigned n = 0;
        for (; n < 127; n++) {
          Bit64u pa = 0, c = 0;
          if (!translate_addr(x[0] + n, 0, &pa)) break;
          if (!read_phys64(pa, 1, &c)) break;
          fn[n] = (char) c;
          if (!c) break;
        }
        fn[n] = 0;
        BX_INFO(("EXEC[%u]: \"%s\"", kec, fn));
        for (unsigned a = 0; a < 8; a++) {
          Bit64u pp = 0, pa = 0, c = 0;
          char s[128]; unsigned m = 0;
          if (!diag_read_va(x[1] + 8 * (Bit64u) a, 8, &pp)) break;
          if (!pp) break;
          for (; m < 127; m++) {
            if (!translate_addr(pp + m, 0, &pa)) break;
            if (!read_phys64(pa, 1, &c)) break;
            s[m] = (char) c;
            if (!c) break;
          }
          s[m] = 0;
          BX_INFO(("  exec argv[%u]=\"%s\"", a, s));
        }
        kec++;
      }
    }
  }
  hist_pc[hist_idx & 1023] = pc;
  hist_insn[hist_idx & 1023] = insn;
  hist_x0[hist_idx & 1023] = x[0];
  hist_x1[hist_idx & 1023] = x[1];
  hist_x2[hist_idx & 1023] = x[2];
  hist_x3[hist_idx & 1023] = x[3];
  hist_x4[hist_idx & 1023] = x[4];
  hist_x5[hist_idx & 1023] = x[5];
  hist_idx++;
  Bit64u next_pc = pc + 4;

  unsigned rd = insn & 0x1F;
  unsigned rn = (insn >> 5) & 0x1F;
  unsigned rm = (insn >> 16) & 0x1F;
  unsigned rt2 = (insn >> 10) & 0x1F;
  bool sf = (insn & 0x80000000u) != 0;
  unsigned width = sf ? 64 : 32;

  // ===================== Advanced SIMD / FP ==========================
  // NOTE: these must be decoded before the integer load/store classes:
  // several SIMD encodings alias the integer masks once V is ignored.

  // --- SIMD&FP load/store pair ---
  if ((insn & 0x3E000000u) == 0x2C000000u) {
    unsigned vopc = (insn >> 30) & 3;
    if (vopc == 3) { unsupported(insn); return; }
    unsigned bytes = (vopc == 2) ? 16 : ((vopc == 1) ? 8 : 4);
    bool load = (insn & 0x00400000u) != 0;
    unsigned mode = (insn >> 23) & 3;
    unsigned vrt2 = (insn >> 10) & 0x1F;
    Bit64s imm7 = sext((Bit64u)((insn >> 15) & 0x7F), 7);
    Bit64s off = imm7 * (Bit64s) bytes;
    Bit64u base = reg(rn, true);
    Bit64u addr = (mode == 1) ? base : base + (Bit64u) off;
    if (load) {
      if (!simd_read(rd, addr, bytes)) return;
      if (!simd_read(vrt2, addr + bytes, bytes)) return;
    } else {
      if (!simd_write(rd, addr, bytes)) return;
      if (!simd_write(vrt2, addr + bytes, bytes)) return;
    }
    if (mode == 1) set_reg(rn, base + (Bit64u) off, true);
    else if (mode == 3) set_reg(rn, addr, true);
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD&FP load/store (unsigned offset) ---
  if ((insn & 0x3F000000u) == 0x3D000000u) {
    unsigned vsz = (insn >> 30) & 3;
    unsigned bytes, shift;
    if (vsz == 0) {
      if (insn & 0x00800000u) { bytes = 16; shift = 4; }  // Q
      else { bytes = 1; shift = 0; }                      // B
    } else if (vsz == 1) { bytes = 2; shift = 1; }        // H
    else if (vsz == 2) { bytes = 4; shift = 2; }          // S
    else { bytes = 8; shift = 3; }                        // D
    bool load = (insn & 0x00400000u) != 0;
    Bit64u imm12 = (insn >> 10) & 0xFFF;
    Bit64u addr = reg(rn, true) + (imm12 << shift);
    if (load) { if (!simd_read(rd, addr, bytes)) return; }
    else { if (!simd_write(rd, addr, bytes)) return; }
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD&FP load/store (unscaled / pre / post) ---
  if ((insn & 0x3F200000u) == 0x3C000000u) {
    unsigned vsz = (insn >> 30) & 3;
    unsigned bytes;
    if (vsz == 0) bytes = (insn & 0x00800000u) ? 16 : 1;
    else if (vsz == 1) bytes = 2;
    else if (vsz == 2) bytes = 4;
    else bytes = 8;
    bool load = (insn & 0x00400000u) != 0;
    unsigned mode = (insn >> 10) & 3;
    if (mode == 2) { unsupported(insn); return; }
    Bit64s imm9 = sext((Bit64u)((insn >> 12) & 0x1FF), 9);
    Bit64u base = reg(rn, true);
    Bit64u addr = (mode == 1) ? base : base + (Bit64u) imm9;
    if (load) { if (!simd_read(rd, addr, bytes)) return; }
    else { if (!simd_write(rd, addr, bytes)) return; }
    if (mode == 1) set_reg(rn, base + (Bit64u) imm9, true);
    else if (mode == 3) set_reg(rn, addr, true);
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD&FP load/store (register offset) ---
  if ((insn & 0x3F200C00u) == 0x3C200800u) {
    unsigned vsz = (insn >> 30) & 3;
    unsigned bytes, shift;
    if (vsz == 0) {
      if (insn & 0x00800000u) { bytes = 16; shift = 4; }
      else { bytes = 1; shift = 0; }
    } else if (vsz == 1) { bytes = 2; shift = 1; }
    else if (vsz == 2) { bytes = 4; shift = 2; }
    else { bytes = 8; shift = 3; }
    bool load = (insn & 0x00400000u) != 0;
    unsigned option = (insn >> 13) & 7;
    bool sbit = (insn & 0x1000) != 0;
    Bit64u off = reg(rm, false);
    switch (option) {
      case 2: off = (Bit32u) off; break;
      case 3: break;
      case 6: off = (Bit64u) sext((Bit32u) off, 32); break;
      case 7: break;
      default: off = (Bit8u) off; break;
    }
    if (sbit) off <<= shift;
    Bit64u addr = reg(rn, true) + off;
    if (load) { if (!simd_read(rd, addr, bytes)) return; }
    else { if (!simd_write(rd, addr, bytes)) return; }
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD&FP load (literal) ---
  if ((insn & 0x3F000000u) == 0x1C000000u) {
    unsigned vsz = (insn >> 30) & 3;
    if (vsz == 3) { unsupported(insn); return; }
    unsigned bytes = 4u << vsz;
    Bit64s imm19 = sext((Bit64u)((insn >> 5) & 0x7FFFF), 19) << 2;
    Bit64u addr = pc + (Bit64u) imm19;
    if (!simd_read(rd, addr, bytes)) return;
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD modified immediate (MOVI/MVNI/ORR/BIC) ---
  if ((insn & 0x9FF80400u) == 0x0F000400u) {
    unsigned q = (insn >> 30) & 1;
    unsigned op = (insn >> 29) & 1;
    unsigned cmode = (insn >> 12) & 0xF;
    unsigned imm8 = (((insn >> 16) & 7) << 5) | ((insn >> 5) & 0x1F);
    Bit64u pat = simd_expand_imm(imm8, cmode, op);
    Bit64u lo, hi;
    if (cmode == 0xE) {                    // MOVI (both op values)
      lo = pat; hi = pat;
    } else if (op) {
      if (cmode & 1) { lo = v[rn][0] & ~pat; hi = v[rn][1] & ~pat; } // BIC
      else { lo = ~pat; hi = ~pat; }                                 // MVNI
    } else {
      if (cmode & 1) { lo = v[rn][0] | pat; hi = v[rn][1] | pat; }   // ORR
      else { lo = pat; hi = pat; }                                   // MOVI
    }
    v[rd][0] = lo;
    v[rd][1] = q ? hi : 0;
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD copy (DUP / INS / MOV / UMOV / SMOV) ---
  if ((insn & 0x9FE08400u) == 0x0E000400u) {
    unsigned q = (insn >> 30) & 1;
    unsigned op = (insn >> 29) & 1;
    unsigned imm5 = (insn >> 16) & 0x1F;
    unsigned imm4 = (insn >> 11) & 0xF;
    if (imm5 == 0) { unsupported(insn); return; }
    unsigned tz = 0;
    while (((imm5 >> tz) & 1) == 0) tz++;
    unsigned esize = 8u << tz;
    unsigned idx = imm5 >> (tz + 1);
    unsigned all_lanes = 128u / esize;        // element index is not Q limited
    unsigned lanes = (q ? 128u : 64u) / esize; // destination width
    if (op == 0) {
      if (imm4 == 1) {          // DUP (general)
        Bit64u val = reg(rn, false);
        for (unsigned i = 0; i < lanes; i++) vset_lane(rd, i, esize, val);
        if (!q) v[rd][1] = 0;
      } else if (imm4 == 3) {   // INS/MOV (general to element)
        if (idx >= all_lanes) { unsupported(insn); return; }
        vset_lane(rd, idx, esize, reg(rn, false));
      } else if (imm4 == 7) {   // UMOV (element to general)
        if (idx >= all_lanes) { unsupported(insn); return; }
        set_reg(rd, vlane(rn, idx, esize), false);
      } else if (imm4 == 5) {   // SMOV (element to general, sign extend)
        if (idx >= all_lanes) { unsupported(insn); return; }
        Bit64u val = vlane(rn, idx, esize);
        if (esize < 64) val = sext(val, esize);
        set_reg(rd, val, false);
      } else {
        unsupported(insn); return;
      }
    } else {                    // INS (element to element)
      if (idx >= all_lanes) { unsupported(insn); return; }
      unsigned sidx = (imm4 >> tz) & (all_lanes - 1);
      vset_lane(rd, idx, esize, vlane(rn, sidx, esize));
    }
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD three same ---
  if ((insn & 0x9F200400u) == 0x0E200400u) {
    unsigned q = (insn >> 30) & 1;
    unsigned u = (insn >> 29) & 1;
    unsigned sz = (insn >> 22) & 3;
    unsigned opc = (insn >> 11) & 0x1F;
    if (opc == 3) {             // logical ops: whole vector, u/sz select op
      Bit64u n_lo = v[rn][0], n_hi = v[rn][1];
      Bit64u m_lo = v[rm][0], m_hi = v[rm][1];
      Bit64u d_lo = v[rd][0], d_hi = v[rd][1];
      Bit64u r_lo = 0, r_hi = 0;
      unsigned kind = (u << 2) | sz;
      switch (kind) {
        case 0: r_lo = n_lo & m_lo; r_hi = n_hi & m_hi; break;  // AND
        case 1: r_lo = n_lo & ~m_lo; r_hi = n_hi & ~m_hi; break; // BIC
        case 2: r_lo = n_lo | m_lo; r_hi = n_hi | m_hi; break;  // ORR
        case 3: r_lo = n_lo | ~m_lo; r_hi = n_hi | ~m_hi; break; // ORN
        case 4: r_lo = n_lo ^ m_lo; r_hi = n_hi ^ m_hi; break;  // EOR
        case 5: r_lo = (n_lo & m_lo) | (~n_lo & d_lo);
                r_hi = (n_hi & m_hi) | (~n_hi & d_hi); break;   // BSL
        case 6: r_lo = (m_lo & n_lo) | (~m_lo & d_lo);
                r_hi = (m_hi & n_hi) | (~m_hi & d_hi); break;   // BIT
        default:r_lo = (~m_lo & n_lo) | (m_lo & d_lo);
                r_hi = (~m_hi & n_hi) | (m_hi & d_hi); break;   // BIF
      }
      v[rd][0] = r_lo;
      v[rd][1] = q ? r_hi : 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    unsigned esize = 8u << sz;
    unsigned lanes = (q ? 128u : 64u) / esize;
    if ((opc == 0x14 || opc == 0x15 || (opc == 0x17 && !u)) &&  // pairwise
        (esize != 64 || opc == 0x17)) {
      bool ismax = (opc == 0x14);
      // Snapshot sources: rd may alias rn/rm and the results are written
      // across lanes while later iterations still need the inputs.
      Bit64u sn[16], sm[16];
      for (unsigned i = 0; i < lanes; i++) {
        sn[i] = vlane(rn, i, esize);
        sm[i] = vlane(rm, i, esize);
      }
      unsigned half = lanes / 2;
      for (unsigned i = 0; i < half; i++) {
        Bit64u a0 = sn[i * 2], a1 = sn[i * 2 + 1];
        Bit64u b0 = sm[i * 2], b1 = sm[i * 2 + 1];
        Bit64u r0, r1;
        if (opc == 0x17) {
          r0 = (a0 + a1) & mask_for(esize);
          r1 = (b0 + b1) & mask_for(esize);
        } else if (u) {
          r0 = ismax ? (a0 > a1 ? a0 : a1) : (a0 < a1 ? a0 : a1);
          r1 = ismax ? (b0 > b1 ? b0 : b1) : (b0 < b1 ? b0 : b1);
        } else {
          Bit64s sa0 = (Bit64s) sext(a0, esize), sa1 = (Bit64s) sext(a1, esize);
          Bit64s sb0 = (Bit64s) sext(b0, esize), sb1 = (Bit64s) sext(b1, esize);
          r0 = (Bit64u)(ismax ? (sa0 > sa1 ? sa0 : sa1) : (sa0 < sa1 ? sa0 : sa1));
          r1 = (Bit64u)(ismax ? (sb0 > sb1 ? sb0 : sb1) : (sb0 < sb1 ? sb0 : sb1));
        }
        // Pairwise results from Vn fill the low half, Vm the high half.
        vset_lane(rd, i, esize, r0);
        vset_lane(rd, half + i, esize, r1);
      }
      if (!q) v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    for (unsigned i = 0; i < lanes; i++) {
      Bit64u a = vlane(rn, i, esize), b = vlane(rm, i, esize);
      Bit64u res = 0;
      bool allones = false;
      switch (opc) {
        case 0x10: res = u ? (a - b) : (a + b); break;
        case 0x06: allones = u ? (a > b)
                       : ((Bit64s)sext(a, esize) > (Bit64s)sext(b, esize)); break;
        case 0x07: allones = u ? (a >= b)
                       : ((Bit64s)sext(a, esize) >= (Bit64s)sext(b, esize)); break;
        case 0x11: allones = u ? (a == b) : ((a & b) != 0); break;
        case 0x12: {                    // MLA / MLS
          Bit64u d = vlane(rd, i, esize);
          Bit64u prod = (a * b) & mask_for(esize);
          res = u ? (d - prod) : (d + prod);
          break;
        }
        case 0x13: {                    // MUL / PMUL
          if (u) {                      // polynomial multiply (byte lanes)
            if (esize != 8) { unsupported(insn); return; }
            Bit64u r = 0;
            for (unsigned bit = 0; bit < 8; bit++)
              if ((b >> bit) & 1) r ^= (a << bit);
            res = r & 0xFF;
          } else {
            res = (a * b) & mask_for(esize);
          }
          break;
        }
        case 0x0E: {                    // SABD / UABD
          Bit64s sa = (Bit64s) sext(a, esize), sb = (Bit64s) sext(b, esize);
          if (u) res = (a > b) ? (a - b) : (b - a);
          else res = (Bit64u)((sa > sb) ? (sa - sb) : (sb - sa));
          break;
        }
        case 0x0F: {                    // SABA / UABA
          Bit64s sa = (Bit64s) sext(a, esize), sb = (Bit64s) sext(b, esize);
          Bit64u diff = u ? ((a > b) ? (a - b) : (b - a))
                          : (Bit64u)((sa > sb) ? (sa - sb) : (sb - sa));
          res = vlane(rd, i, esize) + diff;
          break;
        }
        default: unsupported(insn); return;
      }
      res = (res & mask_for(esize)) | (allones ? mask_for(esize) : 0);
      vset_lane(rd, i, esize, res);
    }
    if (!q) v[rd][1] = 0;
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD permute (ZIP/UZP/TRN) ---
  if ((insn & 0xBF208400u) == 0x0E000000u) {
    unsigned q = (insn >> 30) & 1;
    unsigned sz = (insn >> 22) & 3;
    unsigned opc = (insn >> 11) & 0x1F;
    unsigned esize = 8u << sz;
    unsigned lanes = (q ? 128u : 64u) / esize;
    unsigned half = lanes / 2;
    if (opc != 0x03 && opc != 0x05 && opc != 0x07 &&
        opc != 0x0B && opc != 0x0D && opc != 0x0F) {
      unsupported(insn); return;
    }
    Bit64u sn[32], sm[32];
    for (unsigned i = 0; i < lanes; i++) {
      sn[i] = vlane(rn, i, esize);
      sm[i] = vlane(rm, i, esize);
    }
    for (unsigned i = 0; i < half; i++) {
      if (opc == 0x07 || opc == 0x0F) {          // ZIP1 / ZIP2
        unsigned base = (opc == 0x0F) ? half : 0;
        vset_lane(rd, i * 2, esize, sn[base + i]);
        vset_lane(rd, i * 2 + 1, esize, sm[base + i]);
      } else if (opc == 0x03 || opc == 0x0B) {   // UZP1 / UZP2
        unsigned base = (opc == 0x0B) ? 1 : 0;
        vset_lane(rd, i, esize, sn[base + i * 2]);
        vset_lane(rd, half + i, esize, sm[base + i * 2]);
      } else {                                   // TRN1 / TRN2
        unsigned base = (opc == 0x0D) ? 1 : 0;
        vset_lane(rd, i * 2, esize, sn[base + i * 2]);
        vset_lane(rd, i * 2 + 1, esize, sm[base + i * 2]);
      }
    }
    if (!q) v[rd][1] = 0;
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD extract (EXT) ---
  if ((insn & 0xBF200C00u) == 0x2E000000u) {
    unsigned q = (insn >> 30) & 1;
    unsigned imm4 = (insn >> 11) & 0xF;
    Bit64u rlo = 0, rhi = 0;
    for (unsigned i = 0; i < 16; i++) {
      unsigned s = i + imm4;
      Bit8u byte;
      if (s < 8) byte = (Bit8u)(v[rm][0] >> (8 * s));
      else if (s < 16) byte = (Bit8u)(v[rm][1] >> (8 * (s - 8)));
      else if (s < 24) byte = (Bit8u)(v[rn][0] >> (8 * (s - 16)));
      else byte = (Bit8u)(v[rn][1] >> (8 * (s - 24)));
      if (i < 8) rlo |= (Bit64u) byte << (8 * i);
      else rhi |= (Bit64u) byte << (8 * (i - 8));
    }
    v[rd][0] = rlo;
    v[rd][1] = q ? rhi : 0;
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD scalar two register miscellaneous: compare with zero ---
  {
    Bit32u sm = insn & 0xFFE0FC00u;
    if (sm == 0x5EE09800u || sm == 0x7EE08800u || sm == 0x5EE08800u ||
        sm == 0x7EE09800u || sm == 0x5EE0A800u) {
      Bit64s n = (Bit64s) v[rn][0];
      bool t;
      if (sm == 0x5EE09800u)      t = (n == 0);   // CMEQ Dd, Dn, #0
      else if (sm == 0x7EE08800u) t = (n >= 0);   // CMGE
      else if (sm == 0x5EE08800u) t = (n > 0);    // CMGT
      else if (sm == 0x7EE09800u) t = (n <= 0);   // CMLE
      else                        t = (n < 0);    // CMLT
      v[rd][0] = t ? ~BX_CONST64(0) : 0;
      v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
  }

  // --- SIMD two register miscellaneous ---
  if ((insn & 0x9F3E0C00u) == 0x0E200800u) {
    unsigned q = (insn >> 30) & 1;
    unsigned u = (insn >> 29) & 1;
    unsigned sz = (insn >> 22) & 3;
    unsigned opc = (insn >> 12) & 0x1F;
    if (opc == 9) {                       // CMEQ/CMGE vs #0
      unsigned esize = 8u << sz;
      unsigned lanes = (q ? 128u : 64u) / esize;
      for (unsigned i = 0; i < lanes; i++) {
        Bit64u a = vlane(rn, i, esize);
        bool t = u ? ((Bit64s)sext(a, esize) >= 0) : (a == 0);
        vset_lane(rd, i, esize, t ? mask_for(esize) : 0);
      }
      if (!q) v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    if (opc == 5) {                       // CNT / MVN
      if (u) {
        v[rd][0] = ~v[rn][0];
        v[rd][1] = q ? ~v[rn][1] : 0;
      } else {
        unsigned bytes = q ? 16 : 8;
        Bit64u lo = 0, hi = 0;
        for (unsigned i = 0; i < bytes; i++) {
          Bit8u b = (Bit8u)((i < 8) ? (v[rn][0] >> (8 * i))
                                    : (v[rn][1] >> (8 * (i - 8))));
          unsigned c = 0;
          for (unsigned k = 0; k < 8; k++) c += (b >> k) & 1;
          if (i < 8) lo |= (Bit64u) c << (8 * i);
          else hi |= (Bit64u) c << (8 * (i - 8));
        }
        v[rd][0] = lo;
        v[rd][1] = q ? hi : 0;
      }
      pc = next_pc; BX_TICKN(1); return;
    }
    if (opc == 0x0B) {                    // NEG / ABS
      unsigned esize = 8u << sz;
      unsigned lanes = (q ? 128u : 64u) / esize;
      for (unsigned i = 0; i < lanes; i++) {
        Bit64s a = (Bit64s) sext(vlane(rn, i, esize), esize);
        Bit64s r = u ? -a : (a < 0 ? -a : a);
        vset_lane(rd, i, esize, (Bit64u) r);
      }
      if (!q) v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    if (opc == 0 && sz != 0) {              // REV64 / REV32 on 16/32-bit lanes
      unsigned esize = 8u << sz;
      unsigned group_bits = u ? 32u : 64u;
      unsigned per = group_bits / esize;
      if (per < 2) { unsupported(insn); return; }
      unsigned lanes = (q ? 128u : 64u) / esize;
      Bit64u snap[16];
      for (unsigned i = 0; i < lanes; i++) snap[i] = vlane(rn, i, esize);
      for (unsigned i = 0; i < lanes; i++) {
        unsigned g = i / per, k = i % per;
        vset_lane(rd, i, esize, snap[g * per + (per - 1 - k)]);
      }
      if (!q) v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    if ((opc == 0 || opc == 1) && sz == 0) { // REV64 / REV32 / REV16
      unsigned group = (opc == 1) ? 2 : (u ? 4 : 8);
      unsigned bytes = q ? 16 : 8;
      Bit64u lo = 0, hi = 0;
      for (unsigned i = 0; i < bytes; i++) {
        unsigned gi = i / group, off = i % group;
        unsigned src = gi * group + (group - 1 - off);
        Bit8u b = (Bit8u)((src < 8) ? (v[rn][0] >> (8 * src))
                                    : (v[rn][1] >> (8 * (src - 8))));
        if (i < 8) lo |= (Bit64u) b << (8 * i);
        else hi |= (Bit64u) b << (8 * (i - 8));
      }
      v[rd][0] = lo;
      v[rd][1] = q ? hi : 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    if (opc == 0x12 || (opc == 0x14 && !u)) {  // XTN/XTN2, SQXTN, SQXTUN
      unsigned desize = 8u << sz;
      unsigned src_lanes = 64u / desize;
      unsigned base = q ? src_lanes : 0;
      Bit64u dmax = mask_for(desize);
      Bit64s smin = -(Bit64s)(BX_CONST64(1) << (desize - 1));
      Bit64s smax = (Bit64s)((BX_CONST64(1) << (desize - 1)) - 1);
      for (unsigned i = 0; i < src_lanes; i++) {
        Bit64u a = vlane(rn, i, desize * 2);
        Bit64u out;
        if (opc == 0x12 && !u) {
          out = a & dmax;                        // XTN
        } else if (opc == 0x12 && u) {
          out = (a > dmax) ? dmax : a;           // SQXTUN
        } else {
          Bit64s sa = (Bit64s) sext(a, desize * 2);
          if (sa < smin) sa = smin;
          if (sa > smax) sa = smax;
          out = (Bit64u) sa & dmax;              // SQXTN
        }
        vset_lane(rd, base + i, desize, out);
      }
      if (!q) v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    unsupported(insn); return;
  }
  if ((insn & 0x9F3E0C00u) == 0x0E300800u) {
    unsigned q = (insn >> 30) & 1;
    unsigned u = (insn >> 29) & 1;
    unsigned sz = (insn >> 22) & 3;
    unsigned opc = (insn >> 12) & 0x1F;
    unsigned esize = 8u << sz;
    unsigned lanes = (q ? 128u : 64u) / esize;
    Bit64s acc = 0;
    bool find = false;
    Bit64u best = 0;
    for (unsigned i = 0; i < lanes; i++) {
      Bit64u a = vlane(rn, i, esize);
      if (opc == 0x1B) {                 // ADDV
        acc += (Bit64s) a;
      } else if (opc == 0x0A || opc == 0x1A) { // max/min
        bool ismax = (opc == 0x0A);
        if (!find) { best = a; find = true; continue; }
        if (u) best = ismax ? (a > best ? a : best) : (a < best ? a : best);
        else {
          Bit64s sa = (Bit64s) sext(a, esize);
          Bit64s sb = (Bit64s) sext(best, esize);
          best = (Bit64u)(ismax ? (sa > sb ? sa : sb) : (sa < sb ? sa : sb));
        }
      } else {
        unsupported(insn); return;
      }
    }
    if (opc == 0x1B) {
      vset_lane(rd, 0, esize, (Bit64u) acc);
    } else {
      vset_lane(rd, 0, esize, best);
    }
    for (unsigned i = 1; i < 64 / esize; i++) vset_lane(rd, i, esize, 0);
    v[rd][1] = 0;
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD three different (ADDHN/RADDHN/SUBHN/RSUBHN) ---
  if ((insn & 0x9F200C00u) == 0x0E200000u) {
    unsigned q = (insn >> 30) & 1;
    unsigned u = (insn >> 29) & 1;
    unsigned sz = (insn >> 22) & 3;
    unsigned opc = (insn >> 12) & 0xF;
    if (opc == 4 || opc == 6) {
      unsigned desize = 8u << sz;
      unsigned src_lanes = 64u / desize;            // narrowing: 64-bit source
      unsigned base = q ? src_lanes : 0;
      bool sub = (opc == 6);
      for (unsigned i = 0; i < src_lanes; i++) {
        Bit64u a = vlane(rn, i, desize * 2);
        Bit64u b = vlane(rm, i, desize * 2);
        Bit64u sum = sub ? ((a - b) & mask_for(desize * 2)) : (a + b);
        if (u) sum += (BX_CONST64(1) << (desize * 2 - 1));
        vset_lane(rd, base + i, desize, sum >> desize);
      }
      if (!q) v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    if (opc == 2 && u == 0) {                       // XTN / XTN2
      unsigned desize = 8u << sz;
      unsigned src_lanes = 64u / desize;
      unsigned base = q ? src_lanes : 0;
      for (unsigned i = 0; i < src_lanes; i++) {
        Bit64u a = vlane(rn, i, desize * 2);
        vset_lane(rd, base + i, desize, a & mask_for(desize));
      }
      if (!q) v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    unsupported(insn); return;
  }

  // --- SIMD shift by immediate (SHL/SLI/SSHR/USHR/SRI/SHRN/RSHRN) ---
  if ((insn & 0x9F800000u) == 0x0F000000u && ((insn >> 19) & 0xF) != 0) {
    unsigned q = (insn >> 30) & 1;
    unsigned u = (insn >> 29) & 1;
    unsigned immh = (insn >> 19) & 0xF;
    unsigned immb = (insn >> 16) & 7;
    unsigned imm = (immh << 3) | immb;
    // esize = 8 << index-of-highest-set-bit(immh)
    unsigned esize = 8;
    for (unsigned b = 1; b < 4; b++) {
      if (immh & (1u << b)) esize = 8u << b;
    }
    unsigned opc = (insn >> 11) & 0x1F;
    unsigned lanes = (q ? 128u : 64u) / esize;
    if (opc == 0x10 || opc == 0x11) {          // SHRN / RSHRN
      unsigned shift = 2 * esize - imm;
      unsigned desize = esize;                 // dest lanes are half width
      unsigned srcesize = esize * 2;
      unsigned src_lanes = 64u / desize;       // source is 64 bits
      unsigned base = q ? src_lanes : 0;
      if (shift == 0 || shift >= srcesize) { unsupported(insn); return; }
      for (unsigned i = 0; i < src_lanes; i++) {
        Bit64u a = vlane(rn, i, srcesize);
        if (opc == 0x11) a += (BX_CONST64(1) << (shift - 1));
        vset_lane(rd, base + i, desize, a >> shift);
      }
      if (!q) v[rd][1] = 0;
      (void) lanes;
      pc = next_pc; BX_TICKN(1); return;
    }
    if (opc == 0x14) {                          // SSHLL / USHLL (UXTL)
      unsigned shift = imm - esize;
      unsigned src_lanes = 64u / esize;
      if (shift >= esize) { unsupported(insn); return; }
      for (unsigned i = 0; i < src_lanes; i++) {
        Bit64u a = vlane(rn, i, esize);
        Bit64s sa = u ? (Bit64s) a : (Bit64s) sext(a, esize);
        vset_lane(rd, i, esize * 2, ((Bit64u) sa << shift));
      }
      pc = next_pc; BX_TICKN(1); return;
    }
    if (opc == 0x00) {                          // SSHR / USHR
      unsigned shift = 2 * esize - imm;
      if (shift == 0 || shift >= esize) { unsupported(insn); return; }
      for (unsigned i = 0; i < lanes; i++) {
        Bit64u a = vlane(rn, i, esize);
        Bit64u r = u ? (a >> shift)
                     : (Bit64u)(((Bit64s) sext(a, esize)) >> shift);
        vset_lane(rd, i, esize, r);
      }
      if (!q) v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    if (opc == 0x0A) {                          // SHL / SLI
      unsigned shift = imm - esize;
      if (shift == 0 || shift >= esize) { unsupported(insn); return; }
      for (unsigned i = 0; i < lanes; i++) {
        Bit64u a = vlane(rn, i, esize);
        Bit64u d = vlane(rd, i, esize);
        Bit64u r = u ? ((a << shift) | (d & ((BX_CONST64(1) << shift) - 1)))
                     : ((a << shift) & mask_for(esize));
        vset_lane(rd, i, esize, r);
      }
      if (!q) v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    if (opc == 0x08 && u) {                     // SRI
      unsigned shift = 2 * esize - imm;
      if (shift == 0 || shift >= esize) { unsupported(insn); return; }
      for (unsigned i = 0; i < lanes; i++) {
        Bit64u a = vlane(rn, i, esize);
        Bit64u d = vlane(rd, i, esize);
        Bit64u r = (a >> shift) | (d & ((BX_CONST64(1) << (esize - shift)) - 1));
        vset_lane(rd, i, esize, r);
      }
      if (!q) v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    }
    unsupported(insn); return;
  }

  // --- SIMD load/store multiple structures (LD1-4/ST1-4) ---
  if ((insn & 0xBF000000u) == 0x0C000000u) {
    unsigned q = (insn >> 30) & 1;
    unsigned vrt = insn & 0x1F;
    unsigned vsize = (insn >> 10) & 3;
    unsigned opcode = (insn >> 12) & 0xF;
    bool load = (insn & 0x00400000u) != 0;
    bool post = (insn & 0x00800000u) != 0;
    unsigned rm2 = (insn >> 16) & 0x1F;
    unsigned elements = (q ? 16u : 8u) >> vsize;
    unsigned esize = 1u << vsize;
    unsigned nreg;
    bool interleave = false;
    switch (opcode) {
      case 0x7: nreg = 1; break;
      case 0xA: nreg = 2; break;
      case 0x6: nreg = 3; break;
      case 0x2: nreg = 4; break;
      case 0x8: nreg = 2; interleave = true; break;
      case 0x4: nreg = 3; interleave = true; break;
      case 0x0: nreg = 4; interleave = true; break;
      default: unsupported(insn); return;
    }
    Bit64u addr = reg(rn, true);
    for (unsigned r = 0; r < nreg; r++) {
      unsigned vr = (vrt + r) & 0x1F;
      for (unsigned e = 0; e < elements; e++) {
        Bit64u off = interleave
                   ? ((Bit64u) e * nreg + r) * esize
                   : ((Bit64u) r * elements + e) * esize;
        if (load) {
          Bit64u val = 0;
          if (!mem_read(addr + off, esize, &val)) return;
          vset_lane(vr, e, esize * 8, val);
        } else {
          if (!mem_write(addr + off, esize, vlane(vr, e, esize * 8)))
            return;
        }
      }
      if (load && !q) v[vr][1] = 0;
    }
    if (post) {
      Bit64u amt = (rm2 == 31) ? (Bit64u)(nreg * (q ? 16 : 8))
                               : reg(rm2, false);
      set_reg(rn, addr + amt, true);
    }
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- SIMD load/store single structure (one lane, no writeback) ---
  if ((insn & 0xBF000000u) == 0x0D000000u) {
    unsigned q = (insn >> 30) & 1;
    bool load = (insn & 0x00400000u) != 0;
    if (insn & 0x00800000u) { unsupported(insn); return; } // post-index form
    unsigned opcode = (insn >> 13) & 7;
    if (opcode != 4) { unsupported(insn); return; }        // ld1/st1 only
    unsigned sbit = (insn >> 12) & 1;
    unsigned sz = (insn >> 10) & 3;
    static const unsigned esz[4] = { 4, 8, 2, 1 };
    static const unsigned eshift[4] = { 2, 3, 1, 0 };
    unsigned esize = esz[sz];
    unsigned idx = (((q << 3) | (sbit << 2) | sz)) >> eshift[sz];
    Bit64u addr = reg(rn, true);
    if (load) {
      Bit64u val = 0;
      if (!mem_read(addr, esize, &val)) return;
      vset_lane(rd, idx, esize * 8, val);
    } else {
      if (!mem_write(addr, esize, vlane(rd, idx, esize * 8))) return;
    }
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- FP compare (FCMP/FCMPE, register or #0.0) ---
  {
    Bit32u fm = insn & 0xFFE0FC1Fu;
    if (fm == 0x1E602008u || fm == 0x1E602018u ||
        fm == 0x1E202008u || fm == 0x1E202018u ||
        fm == 0x1E602000u || fm == 0x1E602010u ||
        fm == 0x1E202000u || fm == 0x1E202010u) {
      bool is_double = (insn & 0x00400000u) != 0;
      bool is_zero = (insn & 0x00000008u) != 0;
      unsigned frn = (insn >> 5) & 0x1F;
      unsigned frm = (insn >> 16) & 0x1F;
      bool nan;
      double a, b;
      if (is_double) {
        Bit64u ua = v[frn][0];
        nan = ((ua >> 52) & 0x7FF) == 0x7FF &&
              (ua & BX_CONST64(0x000FFFFFFFFFFFFF)) != 0;
        memcpy(&a, &ua, 8);
        b = 0.0;
        if (!is_zero) {
          Bit64u ub = v[frm][0];
          nan = nan || (((ub >> 52) & 0x7FF) == 0x7FF &&
                        (ub & BX_CONST64(0x000FFFFFFFFFFFFF)) != 0);
          memcpy(&b, &ub, 8);
        }
      } else {
        Bit32u ua = (Bit32u) v[frn][0];
        nan = ((ua >> 23) & 0xFF) == 0xFF && (ua & 0x007FFFFFu) != 0;
        float fa, fb;
        memcpy(&fa, &ua, 4);
        a = fa;
        b = 0.0;
        if (!is_zero) {
          Bit32u ub = (Bit32u) v[frm][0];
          nan = nan || (((ub >> 23) & 0xFF) == 0xFF &&
                        (ub & 0x007FFFFFu) != 0);
          memcpy(&fb, &ub, 4);
          b = fb;
        }
      }
      if (nan) set_nzcv(false, false, true, true);
      else if (a < b) set_nzcv(true, false, false, false);
      else if (a == b) set_nzcv(false, true, true, false);
      else set_nzcv(false, false, true, false);
      pc = next_pc; BX_TICKN(1); return;
    }
  }

  // --- FMOV (immediate) ---
  if ((insn & 0xFFE01C00u) == 0x1E601000u ||
      (insn & 0xFFE01C00u) == 0x1E201000u) {
    bool isd = (insn & 0x00400000u) != 0;
    unsigned imm8 = (insn >> 13) & 0xFF;
    unsigned s = (imm8 >> 7) & 1;
    unsigned e = (imm8 >> 4) & 7;
    unsigned m = imm8 & 0xF;
    int p = (int)(e ^ 4) - 3;
    double v0 = (1.0 + (double) m / 16.0) * pow(2.0, (double) p);
    if (s) v0 = -v0;
    if (isd) {
      memcpy(&v[rd][0], &v0, 8);
      v[rd][1] = 0;
    } else {
      float f = (float) v0; Bit32u fb;
      memcpy(&fb, &f, 4); v[rd][0] = fb; v[rd][1] = 0;
    }
    pc = next_pc; BX_TICKN(1); return;
  }

  // --- FP <-> integer conversions (SCVTF/UCVTF/FCVTZS/FCVTZU) ---
  {
    Bit32u cm = insn & 0xFFFFFC00u;
    bool conv = true;
    if (cm == 0x1E220000u || cm == 0x1E230000u ||
        cm == 0x1E620000u || cm == 0x1E630000u ||
        cm == 0x9E220000u || cm == 0x9E230000u ||
        cm == 0x9E620000u || cm == 0x9E630000u) {
      // integer -> FP
      bool src64 = (insn & 0x80000000u) != 0;
      bool destd = (insn & 0x00400000u) != 0;
      bool uns = (insn & 0x00010000u) != 0;
      unsigned crn = (insn >> 5) & 0x1F;
      Bit64u raw = src64 ? reg(crn, false) : (Bit64u)(Bit32u) reg(crn, false);
      double d;
      if (uns) d = (double) raw;
      else d = (double)(Bit64s)(src64 ? (Bit64s) raw
                                      : (Bit64s)(Bit32s)(Bit32u) raw);
      if (destd) {
        memcpy(&v[rd][0], &d, 8);
        v[rd][1] = 0;
      } else {
        float f = (float) d;
        Bit32u fb;
        memcpy(&fb, &f, 4);
        v[rd][0] = fb;
        v[rd][1] = 0;
      }
      pc = next_pc; BX_TICKN(1); return;
    } else if (cm == 0x1E780000u || cm == 0x1E790000u ||
               cm == 0x9E780000u || cm == 0x9E790000u ||
               cm == 0x1E380000u || cm == 0x1E390000u ||
               cm == 0x9E380000u || cm == 0x9E390000u) {
      // FP -> integer (round toward zero, saturating)
      bool srcd = (insn & 0x00400000u) != 0;
      bool dst64 = (insn & 0x80000000u) != 0;
      bool uns = (insn & 0x00010000u) != 0;
      unsigned crn = (insn >> 5) & 0x1F;
      double d;
      if (srcd) memcpy(&d, &v[crn][0], 8);
      else {
        float f;
        Bit32u fb = (Bit32u) v[crn][0];
        memcpy(&f, &fb, 4);
        d = f;
      }
      Bit64u r;
      if (d != d) {
        r = 0;
      } else if (uns) {
        if (d <= 0.0) r = 0;
        else if (dst64) {
          if (d >= 18446744073709551616.0) r = ~BX_CONST64(0);
          else r = (Bit64u) d;
        } else {
          if (d >= 4294967296.0) r = 0xFFFFFFFFu;
          else r = (Bit32u) d;
        }
      } else {
        if (dst64) {
          if (d >= 9223372036854775808.0) r = BX_CONST64(0x7FFFFFFFFFFFFFFF);
          else if (d <= -9223372036854775808.0) r = BX_CONST64(0x8000000000000000);
          else r = (Bit64u)(Bit64s) d;
        } else {
          if (d >= 2147483648.0) r = 0x7FFFFFFFu;
          else if (d <= -2147483649.0) r = 0x80000000u;
          else r = (Bit64u)(Bit32s)(Bit32u)(Bit64s) d;
        }
      }
      if (dst64) set_reg(rd, r, false);
      else set_reg(rd, (Bit32u) r, false);
      pc = next_pc; BX_TICKN(1); return;
    } else if (cm == 0x1E22C000u) {
      // FCVT Dd, Sn
      float f;
      Bit32u fb = (Bit32u) v[rn][0];
      memcpy(&f, &fb, 4);
      double d = (double) f;
      memcpy(&v[rd][0], &d, 8);
      v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    } else if (cm == 0x1E624000u) {
      // FCVT Sd, Dn
      double d;
      memcpy(&d, &v[rn][0], 8);
      float f = (float) d;
      Bit32u fb;
      memcpy(&fb, &f, 4);
      v[rd][0] = fb;
      v[rd][1] = 0;
      pc = next_pc; BX_TICKN(1); return;
    } else {
      conv = false;
    }
    (void) conv;
  }

  // --- scalar FP arithmetic / unary / select / conditional compare ---
  {
    Bit32u am = insn & 0xFFE0FC00u;
    Bit32u um = insn & 0xFFE1FC00u;
    if (am == 0x1E600800u || am == 0x1E601800u || am == 0x1E602800u ||
        am == 0x1E603800u || am == 0x1E604800u || am == 0x1E605800u ||
        am == 0x1E606800u || am == 0x1E607800u ||
        am == 0x1E200800u || am == 0x1E201800u || am == 0x1E202800u ||
        am == 0x1E203800u || am == 0x1E204800u || am == 0x1E205800u ||
        am == 0x1E206800u || am == 0x1E207800u) {
      bool isd = (insn & 0x00400000u) != 0;
      unsigned op = (am >> 12) & 0xF;
      double a, b, r;
      if (isd) { memcpy(&a, &v[rn][0], 8); memcpy(&b, &v[rm][0], 8); }
      else {
        float fa, fb;
        Bit32u ua = (Bit32u) v[rn][0], ub = (Bit32u) v[rm][0];
        memcpy(&fa, &ua, 4); memcpy(&fb, &ub, 4);
        a = fa; b = fb;
      }
      switch (op) {
        case 0: r = a * b; break;
        case 1: r = a / b; break;
        case 2: r = a + b; break;
        case 3: r = a - b; break;
        case 4: case 6: r = (a != a) ? b : ((b != b) ? a : (a > b ? a : b)); break;
        default:        r = (a != a) ? b : ((b != b) ? a : (a < b ? a : b)); break;
      }
      if (isd) { memcpy(&v[rd][0], &r, 8); v[rd][1] = 0; }
      else {
        float f = (float) r; Bit32u fb;
        memcpy(&fb, &f, 4); v[rd][0] = fb; v[rd][1] = 0;
      }
      pc = next_pc; BX_TICKN(1); return;
    }
    if (um == 0x1E60C000u || um == 0x1E614000u || um == 0x1E61C000u ||
        um == 0x1E644000u || um == 0x1E64C000u || um == 0x1E654000u ||
        um == 0x1E65C000u || um == 0x1E664000u || um == 0x1E674000u ||
        um == 0x1E67C000u ||
        um == 0x1E20C000u || um == 0x1E214000u || um == 0x1E21C000u ||
        um == 0x1E244000u || um == 0x1E24C000u || um == 0x1E254000u ||
        um == 0x1E25C000u || um == 0x1E264000u || um == 0x1E274000u ||
        um == 0x1E27C000u) {
      bool isd = (insn & 0x00400000u) != 0;
      double a, r;
      if (isd) memcpy(&a, &v[rn][0], 8);
      else {
        float f; Bit32u u = (Bit32u) v[rn][0];
        memcpy(&f, &u, 4); a = f;
      }
      switch (um) {
        case 0x1E60C000u: case 0x1E20C000u: r = (a < 0) ? -a : a; break; // FABS
        case 0x1E614000u: case 0x1E214000u: r = -a; break;               // FNEG
        case 0x1E61C000u: case 0x1E21C000u: r = sqrt(a); break;          // FSQRT
        case 0x1E644000u: case 0x1E244000u: r = nearbyint(a); break;     // FRINTN
        case 0x1E64C000u: case 0x1E24C000u: r = ceil(a); break;          // FRINTP
        case 0x1E654000u: case 0x1E254000u: r = floor(a); break;         // FRINTM
        case 0x1E65C000u: case 0x1E25C000u: r = trunc(a); break;         // FRINTZ
        case 0x1E664000u: case 0x1E264000u: r = round(a); break;         // FRINTA
        default: r = nearbyint(a); break;                                // FRINTX/I
      }
      if (isd) { memcpy(&v[rd][0], &r, 8); v[rd][1] = 0; }
      else {
        float f = (float) r; Bit32u fb;
        memcpy(&fb, &f, 4); v[rd][0] = fb; v[rd][1] = 0;
      }
      pc = next_pc; BX_TICKN(1); return;
    }
    if ((insn & 0xFFE00C00u) == 0x1E600C00u ||
        (insn & 0xFFE00C00u) == 0x1E200C00u) {        // FCSEL
      bool isd = (insn & 0x00400000u) != 0;
      unsigned cond = (insn >> 12) & 0xF;
      unsigned src = cond_true(cond) ? rn : rm;
      if (isd) { v[rd][0] = v[src][0]; v[rd][1] = 0; }
      else { v[rd][0] = (Bit32u) v[src][0]; v[rd][1] = 0; }
      pc = next_pc; BX_TICKN(1); return;
    }
    if ((insn & 0xFFE00C00u) == 0x1E600400u ||
        (insn & 0xFFE00C00u) == 0x1E200400u) {        // FCCMP
      bool isd = (insn & 0x00400000u) != 0;
      unsigned cond = (insn >> 12) & 0xF;
      unsigned nzcv = insn & 0xF;
      if (cond_true(cond)) {
        double a, b;
        bool nan;
        if (isd) {
          Bit64u ua = v[rn][0], ub = v[rm][0];
          memcpy(&a, &ua, 8); memcpy(&b, &ub, 8);
          nan = (((ua >> 52) & 0x7FF) == 0x7FF &&
                 (ua & BX_CONST64(0x000FFFFFFFFFFFFF)) != 0) ||
                (((ub >> 52) & 0x7FF) == 0x7FF &&
                 (ub & BX_CONST64(0x000FFFFFFFFFFFFF)) != 0);
        } else {
          float fa, fb; Bit32u ua = (Bit32u) v[rn][0], ub = (Bit32u) v[rm][0];
          memcpy(&fa, &ua, 4); memcpy(&fb, &ub, 4);
          a = fa; b = fb;
          nan = (((ua >> 23) & 0xFF) == 0xFF && (ua & 0x7FFFFF) != 0) ||
                (((ub >> 23) & 0xFF) == 0xFF && (ub & 0x7FFFFF) != 0);
        }
        if (nan) set_nzcv(false, false, true, true);
        else if (a < b) set_nzcv(true, false, false, false);
        else if (a == b) set_nzcv(false, true, true, false);
        else set_nzcv(false, false, true, false);
      } else {
        set_nzcv((nzcv & 8) != 0, (nzcv & 4) != 0,
                 (nzcv & 2) != 0, (nzcv & 1) != 0);
      }
      pc = next_pc; BX_TICKN(1); return;
    }
  }

  // --- scalar FP fused multiply-add (FMADD/FMSUB/FNMADD/FNMSUB) ---
  {
    Bit32u fm = insn & 0xFFE08C00u;
    if (fm == 0x1F400C00u || fm == 0x1F408C00u ||
        fm == 0x1F600C00u || fm == 0x1F608C00u ||
        fm == 0x1F000C00u || fm == 0x1F008C00u ||
        fm == 0x1F200C00u || fm == 0x1F208C00u) {
      bool isd = (insn & 0x00400000u) != 0;
      bool neg = (insn & 0x00200000u) != 0;   // FN*
      bool sub = (insn & 0x00008000u) != 0;   // *SUB
      unsigned fra = (insn >> 10) & 0x1F;
      double a, b, c, r;
      if (isd) {
        memcpy(&a, &v[rn][0], 8); memcpy(&b, &v[rm][0], 8);
        memcpy(&c, &v[fra][0], 8);
      } else {
        float fa, fb, fc;
        Bit32u ua = (Bit32u) v[rn][0], ub = (Bit32u) v[rm][0], uc = (Bit32u) v[fra][0];
        memcpy(&fa, &ua, 4); memcpy(&fb, &ub, 4); memcpy(&fc, &uc, 4);
        a = fa; b = fb; c = fc;
      }
      double p = a * b;
      if (neg) p = -p;
      r = sub ? (p - c) : (p + c);
      if (isd) { memcpy(&v[rd][0], &r, 8); v[rd][1] = 0; }
      else {
        float f = (float) r; Bit32u fb;
        memcpy(&fb, &f, 4); v[rd][0] = fb; v[rd][1] = 0;
      }
      pc = next_pc; BX_TICKN(1); return;
    }
  }

  // --- FP <-> general register moves ---
  if ((insn & 0xFFFFFC00u) == 0x9E670000u) {      // FMOV Dd, Xn
    v[rd][0] = reg(rn, false); v[rd][1] = 0;
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFFC00u) == 0x9E660000u) {      // FMOV Xd, Dn
    set_reg(rd, v[rn][0], false);
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFFC00u) == 0x1E270000u) {      // FMOV Sd, Wn
    v[rd][0] = (Bit32u) reg(rn, false); v[rd][1] = 0;
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFFC00u) == 0x1E260000u) {      // FMOV Wd, Sn
    set_reg(rd, (Bit32u) v[rn][0], false);
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFFC00u) == 0x1E604000u) {      // FMOV Dd, Dn
    v[rd][0] = v[rn][0]; v[rd][1] = 0;
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFFC00u) == 0x1E204000u) {      // FMOV Sd, Sn
    v[rd][0] = (Bit32u) v[rn][0]; v[rd][1] = 0;
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFFC00u) == 0x9EAF0000u) {      // FMOV Vd.D[1], Xn
    v[rd][1] = reg(rn, false);
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFFC00u) == 0x9EAE0000u) {      // FMOV Xd, Vn.D[1]
    set_reg(rd, v[rn][1], false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- PC-relative ----------------
  if ((insn & 0x1F000000u) == 0x10000000u) { // ADR / ADRP
    bool page = (insn & 0x80000000u) != 0;
    Bit64s immlo = (Bit64s)((insn >> 29) & 3);
    Bit64s immhi = (Bit64s)((insn >> 5) & 0x7FFFF);
    Bit64s imm = sext((Bit64u)((immhi << 2) | immlo), 21);
    if (page) imm = (Bit64s)((Bit64u) imm << 12);   // ADRP: immediate counts 4KB pages
    Bit64u base = page ? (pc & ~BX_CONST64(0xFFF)) : pc;
    set_reg(rd, base + (Bit64u) imm, false);
    pc = next_pc;
    BX_TICKN(1);
    return;
  }

  // ---------------- Add/subtract (immediate) ----------------
  if ((insn & 0x1F000000u) == 0x11000000u) {
    bool op = (insn & 0x40000000u) != 0;   // 1 = SUB
    bool s  = (insn & 0x20000000u) != 0;
    bool sh = (insn & 0x00400000u) != 0;
    Bit64u imm = (insn >> 10) & 0xFFF;
    if (sh) imm <<= 12;
    Bit64u a = reg(rn, true);
    Bit64u b = op ? (~imm) : imm;
    Bit64u res; bool n, z, c, v;
    add_carry(a, b, op ? 1 : 0, width, &res, &n, &z, &c, &v);
    set_reg_sf(rd, res, sf, !s);
    if (s) set_nzcv(n, z, c, v);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Add/subtract (shifted register) ----------------
  if ((insn & 0x1F200000u) == 0x0B000000u) {
    bool op = (insn & 0x40000000u) != 0;
    bool s  = (insn & 0x20000000u) != 0;
    unsigned shift = (insn >> 22) & 3;
    unsigned imm6 = (insn >> 10) & 0x3F;
    Bit64u a = reg(rn, false);
    Bit64u b = shift_op(reg(rm, false), shift, imm6, width);
    Bit64u res; bool n, z, c, v;
    if (op) add_carry(a, ~b, 1, width, &res, &n, &z, &c, &v);
    else    add_carry(a, b, 0, width, &res, &n, &z, &c, &v);
    set_reg_sf(rd, res, sf, false);
    if (s) set_nzcv(n, z, c, v);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Add/subtract (extended register) ----------------
  if ((insn & 0x1F200000u) == 0x0B200000u) {
    bool op = (insn & 0x40000000u) != 0;
    bool s  = (insn & 0x20000000u) != 0;
    unsigned option = (insn >> 13) & 7;
    unsigned imm3 = (insn >> 10) & 7;
    Bit64u b = reg(rm, false);
    switch (option) {
      case 0: b = (Bit8u) b; break;
      case 1: b = (Bit16u) b; break;
      case 2: b = (Bit32u) b; break;
      case 3: break;
      case 4: b = (Bit64u) sext((Bit8u) b, 8); break;
      case 5: b = (Bit64u) sext((Bit16u) b, 16); break;
      case 6: b = (Bit64u) sext((Bit32u) b, 32); break;
      default: break;
    }
    b = (b << imm3) & mask_for(width);
    Bit64u a = reg(rn, true);
    Bit64u res; bool n, z, c, v;
    if (op) add_carry(a, ~b, 1, width, &res, &n, &z, &c, &v);
    else    add_carry(a, b, 0, width, &res, &n, &z, &c, &v);
    set_reg_sf(rd, res, sf, !s);
    if (s) set_nzcv(n, z, c, v);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Logical (shifted register) ----------------
  if ((insn & 0x1F000000u) == 0x0A000000u) {
    unsigned opc = (insn >> 29) & 3;
    bool nbit = (insn & 0x00200000u) != 0;
    unsigned shift = (insn >> 22) & 3;
    unsigned imm6 = (insn >> 10) & 0x3F;
    Bit64u a = reg(rn, false);
    Bit64u b = shift_op(reg(rm, false), shift, imm6, width);
    if (nbit) b = (~b) & mask_for(width);
    Bit64u res = 0;
    switch (opc) {
      case 0: res = a & b; break;
      case 1: res = a | b; break;
      case 2: res = a ^ b; break;
      default: res = a & b; break;
    }
    res &= mask_for(width);
    set_reg_sf(rd, res, sf, false);
    if (opc == 3) set_nzcv((width == 64) ? ((res >> 63) & 1) : ((res >> 31) & 1),
                           res == 0, false, false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Logical (immediate) ----------------
  if ((insn & 0x1F800000u) == 0x12000000u) {
    unsigned opc = (insn >> 29) & 3;
    unsigned nbit = (insn >> 22) & 1;
    unsigned immr = (insn >> 16) & 0x3F;
    unsigned imms = (insn >> 10) & 0x3F;
    Bit64u imm = decode_bitmask(sf, nbit, imms, immr);
    Bit64u a = reg(rn, false);
    Bit64u res;
    switch (opc) {
      case 0: res = a & imm; break;
      case 1: res = a | imm; break;
      case 2: res = a ^ imm; break;
      default: res = a & imm; break;
    }
    res &= mask_for(width);
    set_reg_sf(rd, res, sf, false);
    if (opc == 3) set_nzcv((width == 64) ? ((res >> 63) & 1) : ((res >> 31) & 1),
                           res == 0, false, false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Move wide ----------------
  if ((insn & 0x1F800000u) == 0x12800000u) {
    unsigned opc = (insn >> 29) & 3;
    unsigned hw = (insn >> 21) & 3;
    Bit64u imm16 = (insn >> 5) & 0xFFFF;
    Bit64u sh = (Bit64u) hw * 16;
    Bit64u v = 0;
    if (opc == 0) {            // MOVN
      v = ~(imm16 << sh);
      if (!sf) v = (Bit32u) v;
    } else if (opc == 2) {     // MOVZ
      v = imm16 << sh;
      if (!sf) v = (Bit32u) v;
    } else if (opc == 3) {     // MOVK
      Bit64u mask = BX_CONST64(0xFFFF) << sh;
      v = (reg(rd, false) & ~mask) | (imm16 << sh);
      if (!sf) v = (Bit32u) v;
    } else {
      unsupported(insn); return;
    }
    set_reg(rd, v, false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Bitfield ----------------
  if ((insn & 0x1F800000u) == 0x13000000u) {
    unsigned opc = (insn >> 29) & 3;
    bool nbit = (insn & 0x00400000u) != 0;
    unsigned immr = (insn >> 16) & 0x3F;
    unsigned imms = (insn >> 10) & 0x3F;
    if (sf != nbit || opc == 3 || (!sf && (immr >= 32 || imms >= 32))) {
      unsupported(insn); return;
    }
    unsigned w = nbit ? 64 : 32;
    Bit64u src = reg(rn, false) & mask_for(w);
    Bit64u dst = reg(rd, false) & mask_for(w);
    Bit64u res;
    if (imms >= immr) {
      // SBFX / UBFX (or BFXIL for BFM)
      unsigned width = imms - immr + 1;
      Bit64u field = (src >> immr) & mask_for(width);
      if (opc == 2)      res = field;                    // UBFX
      else if (opc == 0) res = (Bit64u) sext(field, width); // SBFX
      else {
        Bit64u m = mask_for(width) << immr;
        res = (dst & ~m) | (field << immr);              // BFXIL
      }
    } else {
      // LSL / SBFIZ / BFI (field occupies the top imms+1 bits)
      unsigned shift = w - immr;
      unsigned width = imms + 1;
      Bit64u field = src & mask_for(width);
      if (opc == 2)      res = (field << shift);         // LSL
      else if (opc == 0) res = ((Bit64u) sext(field, width) << shift); // SBFIZ
      else {
        Bit64u m = mask_for(width) << shift;
        res = (dst & ~m) | (field << shift);             // BFI
      }
    }
    res &= mask_for(w);
    set_reg_sf(rd, res, sf, false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Extract ----------------
  if ((insn & 0x1F800000u) == 0x13800000u) {
    bool nbit = (insn & 0x00400000u) != 0;
    unsigned imms = (insn >> 10) & 0x3F;
    if (sf != nbit || (!sf && imms >= 32)) {
      unsupported(insn); return;
    }
    Bit64u a = reg(rn, false), b = reg(rm, false);
    Bit64u res;
    // EXTR: (Rn:Rm) >> lsb, i.e. Rm supplies the low bits.
    if (imms == 0) res = b;
    else if (sf) res = (b >> imms) | (a << (64 - imms));
    else res = ((Bit32u) b >> imms) | ((Bit32u) a << (32 - imms));
    set_reg_sf(rd, res, sf, false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Add/subtract with carry (ADC/SBC) ----------------
  if ((insn & 0x1FE00000u) == 0x1A000000u) {
    bool op = (insn & 0x40000000u) != 0;   // 1 = SBC
    bool s  = (insn & 0x20000000u) != 0;
    Bit64u a = reg(rn, false), b = reg(rm, false);
    Bit64u res; bool n, z, c, v;
    add_carry(a, op ? ~b : b, f_c ? 1 : 0, width, &res, &n, &z, &c, &v);
    set_reg_sf(rd, res, sf, false);
    if (s) set_nzcv(n, z, c, v);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Conditional select ----------------
  if ((insn & 0x1FE00000u) == 0x1A800000u) {
    // CSEL/CSINC/CSINV/CSNEG: bit30 (op) + bit10 (o2) select the variant.
    unsigned o2 = (insn >> 10) & 1;
    bool op = (insn & 0x40000000u) != 0;
    unsigned sel = (op ? 2u : 0u) + o2;
    unsigned cond = (insn >> 12) & 0xF;
    Bit64u a = reg(rn, false), b = reg(rm, false);
    Bit64u res;
    if (cond_true(cond)) {
      res = a;
    } else {
      switch (sel) {
        case 0: res = b; break;                    // CSEL
        case 1: res = b + 1; break;                // CSINC
        case 2: res = ~b; break;                   // CSINV
        default: res = (Bit64u)(-(Bit64s) b); break; // CSNEG
      }
    }
    set_reg_sf(rd, res, sf, false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Conditional compare (immediate / register) ----------
  if ((insn & 0x1FE00800u) == 0x1A400000u ||
      (insn & 0x1FE00800u) == 0x1A400800u) {
    bool imm_form = (insn & 0x800) != 0;
    bool op = (insn & 0x40000000u) != 0; // 1 = CCMP, 0 = CCMN
    unsigned cond = (insn >> 12) & 0xF;
    Bit64u b;
    if (imm_form) b = (insn >> 16) & 0x1F;
    else b = reg(rm, false);
    Bit64u a = reg(rn, false);
    if (cond_true(cond)) {
      Bit64u res; bool n, z, c, v;
      if (op) add_carry(a, ~b, 1, width, &res, &n, &z, &c, &v);
      else    add_carry(a, b, 0, width, &res, &n, &z, &c, &v);
      set_nzcv(n, z, c, v);
    } else {
      Bit64u nzcv = insn & 0xF;
      set_nzcv((nzcv & 8) != 0, (nzcv & 4) != 0,
               (nzcv & 2) != 0, (nzcv & 1) != 0);
    }
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Data processing (2 source) ----------------
  if ((insn & 0x5FE00000u) == 0x1AC00000u) {
    unsigned opc = (insn >> 10) & 0x3F;
    Bit64u a = reg(rn, false), b = reg(rm, false);
    Bit64u res = 0;
    bool handled = true;
    switch (opc) {
      case 2: { // UDIV
        Bit64u aa = a & mask_for(width), bb = b & mask_for(width);
        res = (bb == 0) ? 0 : (aa / bb);
        break;
      }
      case 3: { // SDIV
        Bit64s aa = (Bit64s) sext(a & mask_for(width), width);
        Bit64s bb = (Bit64s) sext(b & mask_for(width), width);
        Bit64s min = (Bit64s)(BX_CONST64(1) << (width - 1));
        if (bb == 0) res = 0;
        else if (aa == min && bb == -1) res = (Bit64u) aa; // overflow wraps
        else res = (Bit64u)(aa / bb);
        break;
      }
      case 8: {  // LSLV
        unsigned amt = (unsigned)(b & (width - 1));
        res = (a << amt) & mask_for(width);
        break;
      }
      case 9: {  // LSRV
        unsigned amt = (unsigned)(b & (width - 1));
        res = (a & mask_for(width)) >> amt;
        break;
      }
      case 10: { // ASRV
        unsigned amt = (unsigned)(b & (width - 1));
        res = (Bit64u)((Bit64s) sext(a & mask_for(width), width) >> amt);
        break;
      }
      case 11: { // RORV
        unsigned amt = (unsigned)(b & (width - 1));
        res = ror_width(a, amt, width);
        break;
      }
      default:
        handled = false;
        break;
    }
    if (handled) {
      set_reg_sf(rd, res, sf, false);
      pc = next_pc; BX_TICKN(1); return;
    }
  }

  // ---------------- Data processing (1 source) ----------------
  if ((insn & 0x5FE00000u) == 0x5AC00000u) {
    unsigned opc = (insn >> 10) & 0x1F;
    Bit64u v = reg(rn, false);
    Bit64u res = 0;
    switch (opc) {
      case 0: { // RBIT
        Bit64u r = 0;
        for (unsigned i = 0; i < width; i++)
          if (v & (BX_CONST64(1) << i)) r |= BX_CONST64(1) << (width - 1 - i);
        res = r;
        break;
      }
      case 1: { // REV16
        res = 0;
        for (unsigned i = 0; i < width; i += 16) {
          Bit64u h = (v >> i) & 0xFFFF;
          res |= ((h & 0xFF) << 8 | (h >> 8)) << i;
        }
        break;
      }
      case 2: { // REV32 (or REV for 32-bit)
        if (width == 32) {
          res = (Bit32u) v;
          res = ((res & 0xFF) << 24) | ((res & 0xFF00) << 8) |
                ((res >> 8) & 0xFF00) | ((res >> 24) & 0xFF);
        } else {
          res = 0;
          for (unsigned i = 0; i < 64; i += 32) {
            Bit32u wv = (Bit32u)(v >> i);
            wv = ((wv & 0xFF) << 24) | ((wv & 0xFF00) << 8) |
                 ((wv >> 8) & 0xFF00) | ((wv >> 24) & 0xFF);
            res |= (Bit64u) wv << i;
          }
        }
        break;
      }
      case 4: { // CLZ
        Bit64u vv = v & mask_for(width);
        res = (vv == 0) ? width : (Bit64u) clz64(vv) - (64 - width);
        break;
      }
      case 5: { // CLS
        Bit64u vv = v & mask_for(width);
        if (vv == 0 || vv == mask_for(width)) res = width - 1;
        else {
          bool sign = (vv >> (width - 1)) & 1;
          unsigned n = 0;
          for (int i = (int) width - 2; i >= 0; i--) {
            if (((vv >> i) & 1) != sign) break;
            n++;
          }
          res = n;
        }
        break;
      }
      case 3: { // REV (64-bit) / reserved for 32
        if (width == 64) {
          res = 0;
          for (unsigned i = 0; i < 64; i += 8)
            res |= ((v >> i) & 0xFF) << (56 - i);
        } else {
          res = 0;
          for (unsigned i = 0; i < 32; i += 8)
            res |= ((v >> i) & 0xFF) << (24 - i);
        }
        break;
      }
      default:
        unsupported(insn); return;
    }
    set_reg_sf(rd, res, sf, false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- Data processing (3 source) ----------------
  if ((insn & 0x1F000000u) == 0x1B000000u) {
    unsigned op31 = (insn >> 21) & 7;
    bool sub = (insn & 0x00008000u) != 0;
    Bit64u a = reg(rn, false), b = reg(rm, false);
    unsigned ra = (insn >> 10) & 0x1F;
    Bit64u acc = reg(ra, false);
    Bit64u res = 0;
    bool handled = true;
    switch (op31) {
      case 0: { // MADD / MSUB
        Bit64u prod = (a & mask_for(width)) * (b & mask_for(width));
        res = sub ? ((acc & mask_for(width)) - prod)
                  : ((acc & mask_for(width)) + prod);
        break;
      }
      case 1: { // SMADDL / SMSUBL
        Bit64s prod = (Bit64s) sext(a, 32) * (Bit64s) sext(b, 32);
        res = sub ? (acc - (Bit64u) prod) : (acc + (Bit64u) prod);
        break;
      }
      case 2: { // SMULH
        Bit64u hi = mulh64(a, b);
        if ((Bit64s) a < 0) hi -= b;
        if ((Bit64s) b < 0) hi -= a;
        res = hi;
        break;
      }
      case 5: { // UMADDL / UMSUBL
        Bit64u prod = (Bit64u)(Bit32u) a * (Bit64u)(Bit32u) b;
        res = sub ? (acc - prod) : (acc + prod);
        break;
      }
      case 6: { // UMULH
        res = mulh64(a, b);
        break;
      }
      default:
        handled = false;
        break;
    }
    if (handled) {
      set_reg_sf(rd, res, sf, false);
      pc = next_pc; BX_TICKN(1); return;
    }
  }

  // ---------------- Branches ----------------
  if ((insn & 0x7C000000u) == 0x14000000u) {
    Bit64s imm26 = (Bit64s)(insn & 0x03FFFFFFu);
    imm26 = sext((Bit64u) imm26, 26) << 2;
    if (insn & 0x80000000u) x[30] = pc + 4;
    next_pc = pc + (Bit64u) imm26;
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFF000010u) == 0x54000000u) {
    unsigned cond = insn & 0xF;
    Bit64s imm19 = sext((Bit64u)((insn >> 5) & 0x7FFFF), 19) << 2;
    if (cond_true(cond)) next_pc = pc + (Bit64u) imm19;
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0x7E000000u) == 0x34000000u) {
    bool op = (insn & 0x01000000u) != 0; // CBNZ
    Bit64u v = sf ? reg(rd, false) : (Bit32u) reg(rd, false);
    Bit64s imm19 = sext((Bit64u)((insn >> 5) & 0x7FFFF), 19) << 2;
    if ((v != 0) == op) next_pc = pc + (Bit64u) imm19;
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0x7E000000u) == 0x36000000u) {
    bool op = (insn & 0x01000000u) != 0; // TBNZ
    unsigned bit = ((insn >> 19) & 0x1F) | ((insn & 0x80000000u) ? 0x20 : 0);
    Bit64u v = reg(rd, false);
    Bit64s imm14 = sext((Bit64u)((insn >> 5) & 0x3FFF), 14) << 2;
    if ((((v >> bit) & 1) != 0) == op) next_pc = pc + (Bit64u) imm14;
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFFC1Fu) == 0xD61F0000u) { // BR
    pc = reg(rn, false); BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFFC1Fu) == 0xD63F0000u) { // BLR
    x[30] = pc + 4; pc = reg(rn, false); BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFFC1Fu) == 0xD65F0000u) { // RET
    pc = reg(rn, false); BX_TICKN(1); return;
  }

  // ---------------- Loads / stores ----------------
  unsigned size = (insn >> 30) & 3;
  unsigned opc = (insn >> 22) & 3;

  // pair
  if ((insn & 0x3A000000u) == 0x28000000u) {
    unsigned pair_opc = (insn >> 30) & 3;
    bool load = (insn & 0x00400000u) != 0;
    unsigned mode = (insn >> 23) & 3; // 0 NP, 1 post, 2 offset, 3 pre
    Bit64s imm7 = sext((Bit64u)((insn >> 15) & 0x7F), 7);
    unsigned len = (pair_opc == 2) ? 8 : 4;
    Bit64s off = imm7 * (Bit64s) len;
    Bit64u base = reg(rn, true);
    Bit64u addr = (mode == 1) ? base : (base + (Bit64u) off);
    Bit64u first = 0, second = 0;
    if (load) {
      if (!mem_read(addr, len, &first)) return;
      if (!mem_read(addr + len, len, &second)) return;
      if (len == 4) {
        if (pair_opc == 1) { // LDPSW
          first = sext(first, 32);
          second = sext(second, 32);
        } else {
          first = (Bit64u)(Bit32u) first;
          second = (Bit64u)(Bit32u) second;
        }
      }
      set_reg(rd, first, false);
      set_reg(rt2, second, false);
    } else {
      if (!mem_write(addr, len, reg(rd, false))) return;
      if (!mem_write(addr + len, len, reg(rt2, false))) return;
    }
    if (mode == 1) set_reg(rn, base + (Bit64u) off, true);
    else if (mode == 3) set_reg(rn, addr, true);
    pc = next_pc; BX_TICKN(1); return;
  }

  // literal (always a load; lopc == 3 is PRFM)
  if ((insn & 0x3B000000u) == 0x18000000u) {
    unsigned lopc = (insn >> 30) & 3;
    Bit64s imm19 = sext((Bit64u)((insn >> 5) & 0x7FFFF), 19) << 2;
    Bit64u addr = pc + (Bit64u) imm19;
    unsigned len;
    if (lopc == 0) len = 4;
    else if (lopc == 1) len = 8;
    else if (lopc == 2) len = 4; // LDRSW
    else { pc = next_pc; BX_TICKN(1); return; } // PRFM
    Bit64u v = 0;
    if (!mem_read(addr, len, &v)) return;
    if (lopc == 2) v = sext(v, 32);
    else if (len < 8) v = (Bit64u)(Bit32u) v;
    set_reg(rd, v, false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // unsigned offset
  if ((insn & 0x3B000000u) == 0x39000000u) {
    if (size == 3 && opc == 2) { pc = next_pc; BX_TICKN(1); return; } // PRFM
    bool sgn = (opc == 2) || (opc == 3);
    bool load = (opc != 0);
    unsigned scale = size;
    Bit64u imm12 = (insn >> 10) & 0xFFF;
    Bit64u addr = reg(rn, true) + (imm12 << scale);
    unsigned len = 1u << size;
    if (load) {
      Bit64u v = 0;
      if (!mem_read(addr, len, &v)) return;
      if (sgn) {
        v = sext(v, len * 8);
        if (opc == 3) v = (Bit64u)(Bit32u) v; // LDRSB/LDRSH Wt form
      } else if (len < 8) v = (Bit64u)(Bit32u) v;
      set_reg(rd, v, false);
    } else {
      if (!mem_write(addr, len, reg(rd, false))) return;
    }
    pc = next_pc; BX_TICKN(1); return;
  }

  // unscaled / pre / post index
  if ((insn & 0x3B200000u) == 0x38000000u) {
    if (size == 3 && opc == 2) { pc = next_pc; BX_TICKN(1); return; } // PRFUM
    bool sgn = (opc == 2) || (opc == 3);
    bool load = (opc != 0);
    unsigned mode = (insn >> 10) & 3; // 0 unscaled, 1 post, 3 pre
    Bit64s imm9 = sext((Bit64u)((insn >> 12) & 0x1FF), 9);
    unsigned len = 1u << size;
    Bit64u base = reg(rn, true);
    Bit64u addr = (mode == 1) ? base : base + (Bit64u) imm9;
    if (load) {
      Bit64u v = 0;
      if (!mem_read(addr, len, &v)) return;
      if (sgn) {
        v = sext(v, len * 8);
        if (opc == 3) v = (Bit64u)(Bit32u) v;
      } else if (len < 8) v = (Bit64u)(Bit32u) v;
      set_reg(rd, v, false);
    } else {
      if (!mem_write(addr, len, reg(rd, false))) return;
    }
    if (mode == 1) set_reg(rn, base + (Bit64u) imm9, true);
    else if (mode == 3) set_reg(rn, addr, true);
    pc = next_pc; BX_TICKN(1); return;
  }

  // register offset
  if ((insn & 0x3B200C00u) == 0x38200800u) {
    if (size == 3 && opc == 2) { pc = next_pc; BX_TICKN(1); return; } // PRFM
    bool sgn = (opc == 2) || (opc == 3);
    bool load = (opc != 0);
    unsigned option = (insn >> 13) & 7;
    bool sbit = (insn & 0x1000) != 0;
    Bit64u off = reg(rm, false);
    switch (option) {
      case 2: off = (Bit32u) off; break;
      case 3: break;
      case 6: off = (Bit64u) sext((Bit32u) off, 32); break;
      case 7: break;
      default: off = (Bit8u) off; break;
    }
    if (sbit) off <<= size;
    Bit64u addr = reg(rn, true) + off;
    unsigned len = 1u << size;
    if (load) {
      Bit64u v = 0;
      if (!mem_read(addr, len, &v)) return;
      if (sgn) {
        v = sext(v, len * 8);
        if (opc == 3) v = (Bit64u)(Bit32u) v;
      } else if (len < 8) v = (Bit64u)(Bit32u) v;
      set_reg(rd, v, false);
    } else {
      if (!mem_write(addr, len, reg(rd, false))) return;
    }
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- LSE atomics (ARMv8.1) ----------------
  // LDADD/LDCLR/LDEOR/LDSET/LDSMAX/LDSMIN/LDUMAX/LDUMIN/SWP.
  // Single-CPU interpreter: A (acquire) and R (release) bits are ordering
  // hints only, so they are decoded but do not change the operation.
  if ((insn & 0x3F200C00u) == 0x38200000u) {
    unsigned asize = (insn >> 30) & 3;      // 0=8b, 1=16b, 2=32b, 3=64b
    unsigned bytes = 1u << asize;
    unsigned abits = bytes * 8;
    bool is_swp = (insn & 0x00008000u) != 0;
    unsigned aopc = (insn >> 12) & 7;
    Bit64u addr = reg(rn, true);
    Bit64u old = 0;
    if (!mem_read(addr, bytes, &old)) return;
    Bit64u src = reg(rm, false) & mask_for(abits);
    old &= mask_for(abits);
    Bit64u nv = 0;
    if (is_swp) {
      if (aopc != 0) { unsupported(insn); return; }
      nv = src;
    } else {
      switch (aopc) {
        case 0: nv = old + src; break;                    // LDADD
        case 1: nv = old & ~src; break;                   // LDCLR
        case 2: nv = old ^ src; break;                    // LDEOR
        case 3: nv = old | src; break;                    // LDSET
        case 4: {                                         // LDSMAX
          Bit64s a = (Bit64s) sext(old, abits), b = (Bit64s) sext(src, abits);
          nv = (a >= b) ? old : src;
          break;
        }
        case 5: {                                         // LDSMIN
          Bit64s a = (Bit64s) sext(old, abits), b = (Bit64s) sext(src, abits);
          nv = (a <= b) ? old : src;
          break;
        }
        case 6: nv = (old >= src) ? old : src; break;     // LDUMAX
        default: nv = (old <= src) ? old : src; break;    // LDUMIN
      }
    }
    nv &= mask_for(abits);
    if (!mem_write(addr, bytes, nv)) return;
    if (rd != 31) set_reg(rd, old, false);  // Rt == 31: store-only alias
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- LSE compare-and-swap (CAS/CASA/CASL/CASAL) ---------
  if ((insn & 0x3FA07C00u) == 0x08A07C00u) {
    unsigned asize = (insn >> 30) & 3;
    unsigned bytes = 1u << asize;
    unsigned abits = bytes * 8;
    Bit64u addr = reg(rn, true);
    Bit64u expected = reg(rm, false) & mask_for(abits);  // Rs
    Bit64u desired = reg(rd, false) & mask_for(abits);   // Rt
    Bit64u old = 0;
    if (!mem_read(addr, bytes, &old)) return;
    old &= mask_for(abits);
    if (old == expected) {
      if (!mem_write(addr, bytes, desired)) return;
    }
    if (rm != 31) set_reg(rm, old, false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- LSE pair compare-and-swap (CASP) -------------------
  if ((insn & 0xBFA07C00u) == 0x08207C00u) {
    unsigned bytes = (insn & 0x40000000u) ? 8 : 4;  // bit30: X pair vs W pair
    unsigned abits = bytes * 8;
    unsigned rs = (insn >> 16) & 0x1F;
    Bit64u addr = reg(rn, true);
    Bit64u exp0 = reg(rs, false) & mask_for(abits);
    Bit64u exp1 = reg((rs + 1) & 31, false) & mask_for(abits);
    Bit64u new0 = reg(rd, false) & mask_for(abits);
    Bit64u new1 = reg((rd + 1) & 31, false) & mask_for(abits);
    Bit64u old0 = 0, old1 = 0;
    if (!mem_read(addr, bytes, &old0)) return;
    if (!mem_read(addr + bytes, bytes, &old1)) return;
    old0 &= mask_for(abits);
    old1 &= mask_for(abits);
    if (old0 == exp0 && old1 == exp1) {
      if (!mem_write(addr, bytes, new0)) return;
      if (!mem_write(addr + bytes, bytes, new1)) return;
    }
    if (rs != 31) set_reg(rs, old0, false);
    if (((rs + 1) & 31) != 31) set_reg((rs + 1) & 31, old1, false);
    pc = next_pc; BX_TICKN(1); return;
  }

  // exclusive pair (LDXP/STXP/LDAXP/STLXP)
  {
    Bit32u eop = insn & 0x3FE08000u;
    bool ldxp  = (eop == 0x08600000u);
    bool ldaxp = (eop == 0x08608000u);
    bool stxp  = (eop == 0x08200000u);
    bool stlxp = (eop == 0x08208000u);
    if (ldxp || ldaxp || stxp || stlxp) {
      unsigned len = (size == 3) ? 8 : ((size == 2) ? 4 : 1u << size);
      Bit64u addr = reg(rn, true);
      unsigned rs = (insn >> 16) & 0x1F;
      if (stxp || stlxp) {
        bool status = 1;
        if (reservation_valid && reservation_addr == addr) {
          if (!mem_write(addr, len, reg(rd, false))) return;
          if (!mem_write(addr + len, len, reg(rt2, false))) return;
          status = 0;
        }
        // A store-exclusive always clears the local monitor.
        reservation_valid = false;
        set_reg(rs, status, false);
      } else {
        Bit64u v1 = 0, v2 = 0;
        if (!mem_read(addr, len, &v1)) return;
        if (!mem_read(addr + len, len, &v2)) return;
        if (len < 8) { v1 = (Bit64u)(Bit32u) v1; v2 = (Bit64u)(Bit32u) v2; }
        set_reg(rd, v1, false);
        set_reg(rt2, v2, false);
        reservation_valid = true;
        reservation_addr = addr;
        reservation_value = v1;
        reservation_size = len * 2;
      }
      pc = next_pc; BX_TICKN(1); return;
    }
  }

  // exclusives / acquire-release
  {
    Bit32u eop = insn & 0x3FE0FC00u;
    bool is_ldxr  = (eop == 0x08407C00u);
    bool is_ldaxr = (eop == 0x0840FC00u);
    bool is_stxr  = (eop == 0x08007C00u);
    bool is_stlxr = (eop == 0x0800FC00u);
    bool is_ldar  = (eop == 0x08C0FC00u);
    bool is_stlr  = (eop == 0x0880FC00u);
    if (is_ldxr || is_ldaxr || is_stxr || is_stlxr || is_ldar || is_stlr) {
      unsigned len = (size == 3) ? 8 : ((size == 2) ? 4 : 1u << size);
      Bit64u addr = reg(rn, true);
      bool is_store = is_stxr || is_stlxr || is_stlr;
      if (is_store) {
        bool status = 1;
        if (is_stlr) {                       // STLR: no reservation
          if (!mem_write(addr, len, reg(rd, false))) return;
        } else if (reservation_valid && reservation_addr == addr) {
          if (!mem_write(addr, len, reg(rd, false))) return;
          status = 0;
        }
        // Every store-exclusive clears the local monitor, success or not.
        reservation_valid = false;
        if (is_stxr || is_stlxr)
          set_reg((insn >> 16) & 0x1F, status, false);
      } else {
        Bit64u v = 0;
        if (!mem_read(addr, len, &v)) return;
        if (len < 8) v = (Bit64u)(Bit32u) v;
        set_reg(rd, v, false);
        if (is_ldxr || is_ldaxr) {
          reservation_valid = true;
          reservation_addr = addr;
          reservation_value = v;
          reservation_size = len;
        }
      }
      pc = next_pc; BX_TICKN(1); return;
    }
  }

  // ---------------- System ----------------
  if ((insn & 0xFFE0001Fu) == 0xD4000001u) { // SVC
    if (vbar_el1 == 0) {
      // No exception vectors installed yet: this is the self-test firmware.
      BX_INFO(("ARM64: SVC at pc=0x" FMT_LL "x (self-test complete)", pc));
      halted = true;
      bx_pc_system.kill_bochs_request = 1;
      return;
    }
    // Dispatch syscall: x[8] = syscall number, x[0..5] = args
    unsigned nr = (unsigned) x[8];
    dbg_syscall_valid = true;
    dbg_syscall_pc = pc;
    dbg_syscall_nr = nr;
    for (unsigned i = 0; i < 6; i++) dbg_syscall_args[i] = x[i];
    dbg_last_esr = (0x15u << 26) | (1u << 25);
    dbg_last_far = 0;
    dbg_last_elr = pc + 4;
    dbg_last_exc_type = 0;
    if (dbg_stop_on_syscall) {
      dbg_event_pending = true;
      dbg_event_reason = "syscall";
    } else if (dbg_stop_on_trap &&
               (dbg_trap_filter == 0 || dbg_trap_filter == 0x15)) {
      dbg_event_pending = true;
      dbg_event_reason = "trap";
    }
    switch (nr) {
      case 435: { // clone3
        // x[0] = uapi_clone_args*, x[1] = stack, x[2] = TLS, x[3] = parent_tidptr, x[4] = child_tls, x[5] = new_tidptr
        // clone3 flags: CLONE_VM=0x00000100, CLONE_FS=0x00000200, CLONE_FILES=0x00000400,
        //               CLONE_SIGHAND=0x00000800, CLONE_SYSVSEM=0x00004000,
        //               CLONE_THREAD=0x00010000, CLONE_SETTLS=0x00080000
        Bit64u args_ptr = x[0];
        if (args_ptr != 0) {
          Bit64u flags = 0, child_stack = 0, parent_tid = 0, child_tls = 0, new_tidptr = 0;
          Bit64u size = 0;
          // Read uapi_clone_args (linux/uapi/linux/sched.h):
          //   __u64 flags;          offset 0
          //   __u64 child_stack;    offset 8
          //   __u64 stack_size;     offset 16
          //   __u64 parent_tid;     offset 24
          //   __u64 child_tls;      offset 32
          //   __u64 new_tidptr;     offset 40
          //   __u64 set_tls;        offset 48  (clone3_args, linux 5.13+)
          // Total size >= 56 bytes; we read 64 to be safe.
          Bit64u args_buf[8];
          memset(args_buf, 0, sizeof(args_buf));
          for (unsigned i = 0; i < 8; i++) {
            Bit64u pa = 0;
            if (!translate_addr(args_ptr + (Bit64u) i * 8, 0, &pa)) break;
            if (!read_phys64(pa, 8, &args_buf[i])) break;
          }
          flags     = args_buf[0];
          child_stack = args_buf[1];
          size      = args_buf[2];
          parent_tid = args_buf[3];
          child_tls = args_buf[4];
          new_tidptr = args_buf[5];
          static Bit32u c3cnt = 0;
          if (c3cnt < 32) {
            BX_INFO(("ARM64: clone3 args_ptr=0x" FMT_LL "x flags=0x" FMT_LL
                     "x stack=0x" FMT_LL "x size=0x" FMT_LL
                     "x ptid=0x" FMT_LL "x ctls=0x" FMT_LL
                     "x ntid=0x" FMT_LL "x",
                     args_ptr, flags, child_stack, size,
                     parent_tid, child_tls, new_tidptr));
            c3cnt++;
          }
          // clone3 returns twice: 0 in child, child_pid in parent.
          // For a single-threaded emulator, we return 0 in x[0] and
          // set pc = next_pc so the caller's next instruction runs as child.
          // The parent would never resume here in a true emulator,
          // but Linux syscalls are restartable so this is acceptable.
          x[0] = 0; // child sees return value 0
          pc = next_pc; BX_TICKN(1); return;
        } else {
          // clone3(NULL, ...) - use x[1] as flags, x[2] as stack
          static Bit32u c3cnt2 = 0;
          if (c3cnt2 < 8) {
            BX_INFO(("ARM64: clone3 NULL-args flags=0x" FMT_LL "x stack=0x"
                     FMT_LL "x", x[1], x[2]));
            c3cnt2++;
          }
          x[0] = 0;
          pc = next_pc; BX_TICKN(1); return;
        }
      }
      default: {
        // Take SVC exception to kernel: kernel will handle or return -ENOSYS
        unsigned ec = 0x15;
        Bit32u esr = (ec << 26) | (1u << 25) | ((insn >> 5) & 0xFFFF);
        take_exception(0, esr, 0, 4);
        return;
      }
    }
  }
  if ((insn & 0xFFE0001Fu) == 0xD4000002u ||  // HVC
      (insn & 0xFFE0001Fu) == 0xD4000003u) {  // SMC
    Bit64u ret = 0;
    bx_psci_capability_c *psci = psci_capability();
    if (psci != NULL &&
        psci->call(x[0], x[1], x[2], x[3], x[4], &ret)) {
      x[0] = ret;
      pc = next_pc; BX_TICKN(1); return;
    }
    x[0] = (Bit64u)(Bit32u)-1;
    pc = next_pc; BX_TICKN(1); return;
  }
  if (insn == 0xD69F03E0u) { // ERET
    Bit64u target = elr_el1;
    unsigned prev_el = el;
    unpack_pstate(spsr_el1);
    pc = target;
    if (diag_probes_enabled() && prev_el == 1 && el == 0) {
      static Bit32u ue = 0;
      if (ue < 8) {
        BX_INFO(("ARM64: enter EL0 #%u pc=0x" FMT_LL "x sp=0x" FMT_LL
                 "x", ue, pc, sp_el0));
        Bit64u argc = 0;
        if (diag_read_va(sp_el0, 8, &argc) && argc < 16) {
          BX_INFO(("  user argc=%u", (unsigned) argc));
          for (unsigned a = 0; a < argc && a < 6; a++) {
            Bit64u pp = 0, pa = 0, c = 0;
            char s[96]; unsigned m = 0;
            if (!diag_read_va(sp_el0 + 8 + 8 * (Bit64u) a, 8, &pp)) break;
            if (!pp) break;
            for (; m < 95; m++) {
              if (!translate_addr(pp + m, 0, &pa)) break;
              if (!read_phys64(pa, 1, &c)) break;
              s[m] = (char) c;
              if (!c) break;
            }
            s[m] = 0;
            BX_INFO(("  user argv[%u]=\"%s\"", a, s));
          }
        }
        ue++;
      }
    }
    BX_TICKN(1); return;
  }

  // hints (NOP/YIELD/WFE/WFI/SEV/SEVL) and BTI
  if ((insn & 0xFFFFF01Fu) == 0xD503201Fu) {
    unsigned hint = (insn >> 5) & 7;
    unsigned op2  = (insn >> 8) & 0xF; // bits[11:8]: 0 = hint space, 2 = BTI
    if (op2 == 0 && (hint == 2 || hint == 3)) {
      wfi_waiting = true; // WFE/WFI
      static Bit32u wfi_count = 0;
      if (wfi_count < 16) {
        BX_INFO(("ARM64: WFI/WFE #%u at pc=0x" FMT_LL "x el=%u "
                 "daif=%u%u%u%u wfx=%u cnt=%u", wfi_count, pc, el,
                 f_d, f_a, f_i, f_f, hint,
                 (unsigned)(counter() & 0xFFFFFFFF)));
        wfi_count++;
      }
    }
    pc = next_pc; BX_TICKN(1); return;
  }
  // barriers
  if ((insn & 0xFFFFF0FFu) == 0xD503309Fu ||  // DSB
      (insn & 0xFFFFF0FFu) == 0xD50330BFu ||  // DMB
      (insn & 0xFFFFF0FFu) == 0xD50330DFu) {  // ISB
    pc = next_pc; BX_TICKN(1); return;
  }
  if (insn == 0xD5033F5Fu) {                   // CLREX
    reservation_valid = false;
    pc = next_pc; BX_TICKN(1); return;
  }

  // MSR (immediate): DAIFSet / DAIFClr / SPSel
  if ((insn & 0xFFFFF0FFu) == 0xD50340DFu) {   // msr daifset, #imm
    unsigned imm = (insn >> 8) & 0xF;
    if (imm & 8) f_d = true;
    if (imm & 4) f_a = true;
    if (imm & 2) f_i = true;
    if (imm & 1) f_f = true;
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFF0FFu) == 0xD50340FFu) {   // msr daifclr, #imm
    unsigned imm = (insn >> 8) & 0xF;
    if (imm & 8) f_d = false;
    if (imm & 4) f_a = false;
    if (imm & 2) f_i = false;
    if (imm & 1) f_f = false;
    pc = next_pc; BX_TICKN(1); return;
  }
  if ((insn & 0xFFFFF0FFu) == 0xD50040BFu) {   // msr spsel, #imm
    spsel = ((insn >> 8) & 1) != 0;
    pc = next_pc; BX_TICKN(1); return;
  }

  // system register access
  if ((insn & 0xFFE00000u) == 0xD5200000u ||
      (insn & 0xFFE00000u) == 0xD5000000u) {
    unsigned op0 = (insn >> 19) & 3;
    unsigned op1 = (insn >> 16) & 7;
    unsigned crn = (insn >> 12) & 0xF;
    unsigned crm = (insn >> 8) & 0xF;
    unsigned op2 = (insn >> 5) & 7;

    // TLBI / DC / IC / AT
    if (op0 == 1 && crn == 8) { tlb_flush(); pc = next_pc; BX_TICKN(1); return; }
    if (op0 == 1 && crn == 7 && (insn & 0xFFFFFFE0u) == 0xD50B7420u) {
      // DC ZVA, Xt: zero the 64-byte block containing the address.
      Bit64u addr = reg(rd, false) & ~BX_CONST64(63);
      for (unsigned i = 0; i < 64; i += 8) {
        if (!mem_write(addr + i, 8, 0)) return;
      }
      pc = next_pc; BX_TICKN(1); return;
    }
    if (op0 == 1 && crn == 7 && (crm == 8 || crm == 9) &&
        (insn & 0xFFE00000u) == 0xD5000000u) {
      // AT S1E{0,1,2}{R,W}[P], Xt: stage-1 address translation into PAR_EL1.
      Bit64u va = reg(rd, false);
      bool write_acc = (op2 & 1) != 0;
      bool check_el0 = (crm == 8) &&
                       ((op1 == 0 && (op2 == 2 || op2 == 3)) ||
                        (op1 == 4 && (op2 == 6 || op2 == 7)));
      if ((sctlr_el1 & 1) == 0) {
        par_el1 = (va & BX_CONST64(0x0000FFFFFFFFF000)) |
                  (BX_CONST64(3) << 7) | (BX_CONST64(0xFF) << 56);
      } else {
        tlb_entry ne;
        Bit64u pa = 0;
        bool ok = walk_addr(va, write_acc ? 1 : 0, &ne, &pa);
        if (ok && check_el0 && !(ne.ap & 1)) ok = false;
        if (ok) {
          par_el1 = (pa & BX_CONST64(0x0000FFFFFFFFF000)) |
                    (BX_CONST64(3) << 7) | (BX_CONST64(0xFF) << 56);
        } else {
          par_el1 = BX_CONST64(1) | (BX_CONST64(0x7) << 1); // F=1, FST=L3 translation/perm fault
        }
      }
      pc = next_pc; BX_TICKN(1); return;
    }
    if (op0 == 1 && crn == 7) { pc = next_pc; BX_TICKN(1); return; }

    Bit32u key = SYSKEY(op0, op1, crn, crm, op2);
    bool is_read = ((insn & 0xFFE00000u) == 0xD5200000u);
    dbg_sr_valid = true;
    dbg_sr_is_write = !is_read;
    dbg_sr_key = key;
    dbg_sr_pc = pc;
    if (is_read) {
      Bit64u v = get_sysreg(key);
      dbg_sr_val = v;
      set_reg(rd, v, false);
      if (dbg_sr_watch_valid && key == dbg_sr_watch_key &&
          (dbg_sr_watch_mode & 2)) {
        dbg_event_pending = true;
        dbg_event_reason = "sysreg watch";
      }
    } else {
      Bit64u old = get_sysreg(key);
      dbg_sr_val = reg(rd, false);
      set_sysreg(key, dbg_sr_val);
      if (dbg_sr_watch_valid && key == dbg_sr_watch_key &&
          (dbg_sr_watch_mode & 1) &&
          (!(dbg_sr_watch_mode & 4) || old != dbg_sr_val)) {
        dbg_event_pending = true;
        dbg_event_reason = "sysreg watch";
      }
    }
    pc = next_pc; BX_TICKN(1); return;
  }

  // ---------------- BRK (WARN/BUG) ----------------
  if ((insn & 0xFFE0001Fu) == 0xD4200000u) {
    // BRK imm16 is encoded in bits[20:5], not in the low halfword.
    Bit32u esr = (0x3Cu << 26) | ((insn >> 5) & 0xFFFF);
    // ELR must point at the BRK so report_bug() can find the bug table
    // entry; the handler advances PC by 4 when the thread survives.
    take_exception(0, esr, 0, 0);
    BX_TICKN(1);
    return;
  }

  unsupported(insn);
}

// ---------------------------------------------------------------------
const char *bx_isa_arm64_c::reg_name(unsigned n) const
{
  static const char *names[31] = {
    "x0",  "x1",  "x2",  "x3",  "x4",  "x5",  "x6",  "x7",
    "x8",  "x9",  "x10", "x11", "x12", "x13", "x14", "x15",
    "x16", "x17", "x18", "x19", "x20", "x21", "x22", "x23",
    "x24", "x25", "x26", "x27", "x28", "x29/fp", "x30/lr"
  };
  if (n < 31) return names[n];
  switch (n) {
    case 31: return "pc";
    case 32: return "sp";
    case 33: return "sp_el0";
    case 34: return "sp_el1";
    case 35: return "pstate/flags";
    case 36: return "daif";
    case 37: return "el";
    case 38: return "spsel";
  }
  return NULL;
}

bool bx_isa_arm64_c::get_reg(unsigned n, Bit64u *val) const
{
  if (val == NULL) return false;
  if (n < 31) { *val = x[n]; return true; }
  switch (n) {
    case 31: *val = pc; return true;
    case 32: *val = sp(); return true;
    case 33: *val = sp_el0; return true;
    case 34: *val = sp_el1; return true;
    case 35: pack_pstate(val); return true;
    case 36: {
      Bit64u v = 0;
      if (f_d) v |= BX_CONST64(1) << 9;
      if (f_a) v |= BX_CONST64(1) << 8;
      if (f_i) v |= BX_CONST64(1) << 7;
      if (f_f) v |= BX_CONST64(1) << 6;
      *val = v;
      return true;
    }
    case 37: *val = el; return true;
    case 38: *val = spsel ? 1 : 0; return true;
  }
  return false;
}

bool bx_isa_arm64_c::set_reg(unsigned n, Bit64u val)
{
  if (n < 31) { x[n] = val; return true; }
  switch (n) {
    case 31: pc = val; return true;
    case 32: set_sp(val); return true;
    case 33: sp_el0 = val; return true;
    case 34: sp_el1 = val; return true;
    case 35: unpack_pstate(val); return true;
    case 36:
      f_d = (val & (BX_CONST64(1) << 9)) != 0;
      f_a = (val & (BX_CONST64(1) << 8)) != 0;
      f_i = (val & (BX_CONST64(1) << 7)) != 0;
      f_f = (val & (BX_CONST64(1) << 6)) != 0;
      return true;
    case 37: el = (unsigned)(val & 3); return true;
    case 38: spsel = (val & 1) != 0; return true;
  }
  return false;
}

void bx_isa_arm64_c::dump_state() const
{
  BX_INFO(("ARM64 pc=0x" FMT_LL "x el=%u", pc, el));
  for (unsigned i = 0; i < 31; i++) {
    BX_INFO(("  %-4s = 0x" FMT_LL "x", reg_name(i), x[i]));
  }
  BX_INFO(("  sp_el0=0x" FMT_LL "x sp_el1=0x" FMT_LL "x",
           sp_el0, sp_el1));
  BX_INFO(("  sctlr=0x" FMT_LL "x tcr=0x" FMT_LL "x ttbr0=0x" FMT_LL
           "x ttbr1=0x" FMT_LL "x", sctlr_el1, tcr_el1,
           ttbr0_el1, ttbr1_el1));
  BX_INFO(("  vbar=0x" FMT_LL "x esr=0x" FMT_LL "x far=0x" FMT_LL
           "x elr=0x" FMT_LL "x", vbar_el1, esr_el1, far_el1, elr_el1));
}

void bx_isa_arm64_c::dbg_dump_tlb_all()
{
  dbg_printf("ARM64 TLB: 512 slots (hits=%llu misses=%llu)\n",
             (unsigned long long) tlb.cache_hits(),
             (unsigned long long) tlb.cache_misses());
  unsigned shown = 0;
  for (unsigned i = 0; i < 512; i++) {
    if (!tlb[i].valid) continue;
    Bit64u va = tlb[i].tag << 12;
    Bit64u pa = tlb[i].pa_page;
    dbg_printf("  [%3u] va=0x%08x_%08x pa=0x%08x_%08x mask=0x%08x_%08x "
               "ap=%u uxn=%u pxn=%u\n",
               i, GET32H(va), GET32L(va), GET32H(pa), GET32L(pa),
               GET32H(tlb[i].page_mask), GET32L(tlb[i].page_mask),
               (unsigned)tlb[i].ap, tlb[i].uxn ? 1u : 0u,
               tlb[i].pxn ? 1u : 0u);
    shown++;
  }
  if (shown == 0) dbg_printf("  (empty)\n");
}

void bx_isa_arm64_c::snapshot_state(bx_state_visitor_c &state)
{
  char n[40];
  for (unsigned i = 0; i < 31; i++) {
    snprintf(n, sizeof(n), "x%u", i); state.visit_u64(n, x[i]);
  }
  state.visit_u64("pc", pc);
  for (unsigned i = 0; i < 32; i++) {
    snprintf(n, sizeof(n), "v%u_lo", i); state.visit_u64(n, v[i][0]);
    snprintf(n, sizeof(n), "v%u_hi", i); state.visit_u64(n, v[i][1]);
  }
  state.visit_u32("fpcr", fpcr);
  state.visit_u32("fpsr", fpsr);
  state.visit_flag("n", f_n);
  state.visit_flag("z", f_z);
  state.visit_flag("c", f_c);
  state.visit_flag("v", f_v);
  state.visit_flag("i", f_i);
  state.visit_flag("f", f_f);
  state.visit_flag("a", f_a);
  state.visit_flag("d", f_d);
  Bit32u exception_level = el;
  state.visit_u32("el", exception_level);
  el = exception_level;
  if (state.loading() && el > 1) el = 1;
  state.visit_flag("spsel", spsel);
  state.visit_u64("sp_el0", sp_el0);
  state.visit_u64("sp_el1", sp_el1);
  state.visit_u64("sctlr_el1", sctlr_el1);
  state.visit_u64("tcr_el1", tcr_el1);
  state.visit_u64("ttbr0_el1", ttbr0_el1);
  state.visit_u64("ttbr1_el1", ttbr1_el1);
  state.visit_u64("mair_el1", mair_el1);
  state.visit_u64("amair_el1", amair_el1);
  state.visit_u64("vbar_el1", vbar_el1);
  state.visit_u64("esr_el1", esr_el1);
  state.visit_u64("far_el1", far_el1);
  state.visit_u64("elr_el1", elr_el1);
  state.visit_u64("spsr_el1", spsr_el1);
  state.visit_u64("cpacr_el1", cpacr_el1);
  state.visit_u64("mdscr_el1", mdscr_el1);
  state.visit_u64("tpidr_el0", tpidr_el0);
  state.visit_u64("tpidr_el1", tpidr_el1);
  state.visit_u64("tpidrro_el0", tpidrro_el0);
  state.visit_u64("contextidr_el1", contextidr_el1);
  state.visit_u64("par_el1", par_el1);
  state.visit_u64("cntfrq_el0", cntfrq_el0);
  state.visit_u64("cntp_ctl", cntp_ctl);
  state.visit_u64("cntp_cval", cntp_cval);
  state.visit_u64("cntv_ctl", cntv_ctl);
  state.visit_u64("cntv_cval", cntv_cval);
  state.visit_u64("cntkctl_el1", cntkctl_el1);
  state.visit_u64("cntvoff_el2", cntvoff_el2);
  state.visit_u64("csselr_el1", csselr_el1);
  state.visit_flag("reservation_valid", reservation_valid);
  state.visit_u64("reservation_addr", reservation_addr);
  state.visit_u64("reservation_value", reservation_value);
  Bit32u reservation_sz = reservation_size;
  state.visit_u32("reservation_size", reservation_sz);
  reservation_size = reservation_sz;
  state.visit_flag("wfi_waiting", wfi_waiting);
  state.visit_u32("irq_poll_countdown", irq_poll_countdown);

  Bit64u counter_now = counter();
  state.visit_u64("counter", counter_now);
  state.visit_u64("idle_ticks", idle_ticks);
  if (state.loading()) {
    Bit64u tick_base = bx_pc_system.time_ticks() * 6;
    idle_ticks = (counter_now >= tick_base) ? counter_now - tick_base : 0;
  }

  for (unsigned i = 0; i < tlb.size(); i++) {
    tlb_entry &e = tlb[i];
    snprintf(n, sizeof(n), "tlb%u_tag", i); state.visit_u64(n, e.tag);
    snprintf(n, sizeof(n), "tlb%u_pa", i); state.visit_u64(n, e.pa_page);
    snprintf(n, sizeof(n), "tlb%u_mask", i); state.visit_u64(n, e.page_mask);
    snprintf(n, sizeof(n), "tlb%u_ap", i); state.visit_u8(n, e.ap);
    snprintf(n, sizeof(n), "tlb%u_uxn", i); state.visit_flag(n, e.uxn);
    snprintf(n, sizeof(n), "tlb%u_pxn", i); state.visit_flag(n, e.pxn);
    snprintf(n, sizeof(n), "tlb%u_valid", i); state.visit_flag(n, e.valid);
  }
}

bx_isa_c *bx_isa_arm64_create(bx_machine_c *machine)
{
  return new bx_isa_arm64_c(machine);
}
