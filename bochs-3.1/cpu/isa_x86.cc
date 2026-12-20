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
//  x86 backend for the ISA abstraction layer.
//
//  This adapter does not add any emulation logic; it forwards to the
//  existing, unchanged BX_CPU_C implementation.  Its purpose is to give the
//  rest of Bochs (main loop, debugger) an ISA-neutral entry point.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "param_names.h"
#include "gui/siminterface.h"
#include "cpu/cpu.h"
#include "cpu/decoder/decoder.h"
#include "cpu/isa.h"
#include "pc_system.h"
#if BX_DEBUGGER
#include "bx_debug/debug.h"
#endif

#define LOG_THIS genlog->

// defined in main.cc (x86 APIC setup)
extern bool simulate_xapic;

#define BX_ISA_X86_NUM_REGS 9

static const char *bx_isa_x86_reg_names[BX_ISA_X86_NUM_REGS] = {
  "eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi", "eip"
};

class bx_isa_x86_c : public bx_isa_c {
public:
  bx_isa_x86_c(bx_machine_c *machine): bx_isa_c(machine) {}

  const char *name() const { return "x86"; }

  // x86 policy that used to live in main.cc: derive the CPU count and APIC
  // id range from the configuration before the CPU objects are created.
  void configure() {
    bx_cpu_count = SIM->get_param_num(BXPN_CPU_NPROCESSORS)->get() *
                   SIM->get_param_num(BXPN_CPU_NCORES)->get() *
                   SIM->get_param_num(BXPN_CPU_NTHREADS)->get();

#if BX_SUPPORT_APIC
    simulate_xapic = true;

    // For P6 and Pentium family processors the local APIC ID feild is 4 bits
    // APIC_MAX_ID indicate broadcast so it can't be used as valid APIC ID
    apic_id_mask = simulate_xapic ? 0xFF : 0xF;

    // leave one APIC ID to I/O APIC
    unsigned max_smp_threads = apic_id_mask - 1;
    if (bx_cpu_count > max_smp_threads) {
      BX_PANIC(("cpu: too many SMP threads defined, only %u threads supported by %sAPIC",
        max_smp_threads, simulate_xapic ? "x" : "legacy "));
    }
#endif
    BX_ASSERT(bx_cpu_count > 0);
  }

  void reset(unsigned type) {
    // The x86 PC platform starts with A20 enabled; this used to be done by
    // bx_pc_system_c::Reset() before the architecture split.
    bx_pc_system.set_enable_a20(1);
    for (unsigned i = 0; i < BX_SMP_PROCESSORS; i++) {
      BX_CPU(i)->reset(type);
    }
  }

  void init() {
#if BX_SUPPORT_SMP == 0
    BX_CPU(0)->initialize();
    BX_CPU(0)->sanity_checks();
#else
    bx_cpu_array = new BX_CPU_C *[BX_SMP_PROCESSORS];
    for (unsigned i = 0; i < BX_SMP_PROCESSORS; i++) {
      BX_CPU(i) = new BX_CPU_C(i);
      BX_CPU(i)->initialize();  // assign local apic id in 'initialize' method
      BX_CPU(i)->sanity_checks();
    }
#endif
  }

  void sanity_checks() {}

  void register_state() {
    for (unsigned i = 0; i < BX_SMP_PROCESSORS; i++) {
      BX_CPU(i)->register_state();
      BX_INSTR_INITIALIZE(i);
    }
  }

  void run() {
#if BX_SUPPORT_SMP
    if (BX_SMP_PROCESSORS > 1) {
      // SMP simulation: do a few instructions on each processor, then switch
      // to another.  This is the scheduler formerly open-coded in main.cc.
      static int quantum = SIM->get_param_num(BXPN_SMP_QUANTUM)->get();
      Bit32u executed = 0, processor = 0;
      bool run = true;

      if (setjmp(BX_CPU_C::jmp_buf_env)) {
        // can get here only from exception function or VMEXIT
        BX_CPU(processor)->icount++;
        run = false;
      }
      while (1) {
        // do some instructions in each processor
        if (run)
          run_trace(processor);
        else
          run = true;

        // see how many instruction it was able to run
        Bit32u n = (Bit32u)(BX_CPU(processor)->get_icount() - BX_CPU(processor)->icount_last_sync);
        if (n == 0) n = quantum; // the CPU was halted
        executed += n;

        if (++processor == BX_SMP_PROCESSORS) {
          processor = 0;
          BX_TICKN(executed / BX_SMP_PROCESSORS);
          executed %= BX_SMP_PROCESSORS;
        }

        BX_CPU(processor)->icount_last_sync = BX_CPU(processor)->get_icount();

        if (bx_pc_system.kill_bochs_request)
          break;
      }
      return;
    }
#endif
    BX_CPU(0)->cpu_loop();
  }

  void run_trace(unsigned cpu) {
#if BX_SUPPORT_SMP
    BX_CPU(cpu)->cpu_run_trace();
#else
    UNUSED(cpu);
    BX_CPU(0)->cpu_loop();
#endif
  }

  void request_stop() { BX_CPU(0)->async_event = 1; }
  unsigned cpu_count() const { return BX_SMP_PROCESSORS; }

  void after_restore_state() {
#if BX_SUPPORT_SMP == 0
    BX_CPU(0)->after_restore_state();
#else
    for (unsigned i = 0; i < BX_SMP_PROCESSORS; i++) {
      BX_CPU(i)->after_restore_state();
    }
#endif
  }

  void shutdown() {
    for (unsigned i = 0; i < BX_SMP_PROCESSORS; i++) {
      if (BX_CPU(i)) BX_CPU(i)->atexit();
    }
  }

  void print_configuration() {
    BX_INFO(("  A20 line support: %s", BX_SUPPORT_A20 ? "yes" : "no"));
    BX_INFO(("  Using pre-defined CPU configuration: %s",
        SIM->get_param_enum(BXPN_CPU_MODEL)->get_selected()));
  }

  bx_address get_ip() const { return BX_CPU(0)->get_instruction_pointer(); }

  unsigned num_regs() const { return BX_ISA_X86_NUM_REGS; }

  const char *reg_name(unsigned n) const {
    return (n < BX_ISA_X86_NUM_REGS) ? bx_isa_x86_reg_names[n] : NULL;
  }

  bool get_reg(unsigned n, Bit64u *val) const {
    if (val == NULL || n >= BX_ISA_X86_NUM_REGS) return false;
    if (n == 8) {
      *val = (Bit64u) BX_CPU(0)->get_instruction_pointer();
    } else {
      *val = (Bit64u) BX_CPU(0)->get_reg32(n);
    }
    return true;
  }

  bool set_reg(unsigned n, Bit64u val) {
    if (n >= 8) return false; // eip is not writable through this generic API
    BX_CPU(0)->set_reg32(n, (Bit32u) val);
    return true;
  }

  bool translate(bx_address vaddr, bx_phy_address *paddr) const {
#if BX_DEBUGGER
    return BX_CPU(0)->dbg_xlate_linear2phy(vaddr, paddr);
#else
    UNUSED(vaddr);
    UNUSED(paddr);
    return false;
#endif
  }

  const char *mmu_name() const override { return "x86 native paging"; }
  bool mmu_translate(Bit64u vaddr, bx_mmu_access_t access,
                     Bit64u *paddr) override {
    (void) access;
    bx_phy_address pa = 0;
    if (!translate((bx_address) vaddr, &pa)) return false;
    *paddr = (Bit64u) pa;
    return true;
  }
  void mmu_flush() override {}
  bx_cache_c *mmu_tlb_cache() override { return NULL; }

  bool read_virtual(bx_address vaddr, void *buf, unsigned len) {
#if BX_DEBUGGER
    return bx_dbg_read_linear(0, vaddr, len, (Bit8u *) buf);
#else
    (void) vaddr; (void) buf; (void) len;
    return false;
#endif
  }

  bool write_virtual(bx_address vaddr, const void *buf, unsigned len) {
#if BX_DEBUGGER
    return bx_dbg_write_linear(0, vaddr, len, (Bit8u *) buf);
#else
    (void) vaddr; (void) buf; (void) len;
    return false;
#endif
  }

  unsigned fetch_insn(bx_address pc, Bit8u *buf, unsigned max_len) {
    if (max_len == 0 || buf == NULL) return 0;
    if (max_len > BX_MAX_INSN_BYTES) max_len = BX_MAX_INSN_BYTES;
    bx_address laddr = BX_CPU(0)->get_laddr(BX_SEG_REG_CS, pc);
    unsigned page_left = 0x1000 - (unsigned)(laddr & 0xfff);
    unsigned first = (page_left < max_len) ? page_left : max_len;
    if (!read_virtual(laddr, buf, first)) return 0;
    if (first < max_len &&
        read_virtual(laddr + first, buf + first, max_len - first)) {
      return max_len;
    }
    return first;
  }

  unsigned decode_insn(bx_address pc, const Bit8u *buf, unsigned len,
                       bx_decoded_insn_c *out) {
    if (out == NULL) return 0;
    Bit8u tmp[BX_MAX_INSN_BYTES];
    unsigned n = (len > BX_MAX_INSN_BYTES) ? BX_MAX_INSN_BYTES : len;
    if (buf != NULL && n != 0) memcpy(tmp, buf, n);
    out->clear();
    out->pc = pc;
    out->bytes_len = n;
    if (n != 0) memcpy(out->bytes, tmp, n);
#if BX_DEBUGGER
    bool is_64 = BX_CPU(0)->long_mode();
    bool is_32 = BX_CPU(0)->protected_mode() && !is_64;
    char disbuf[512];
    disbuf[0] = 0;
    unsigned ilen = bx_dbg_disasm_wrapper(
        is_32, is_64, BX_CPU(0)->get_segment_base(BX_SEG_REG_CS), pc,
        out->bytes, disbuf);
    snprintf(out->text, sizeof(out->text), "%s", disbuf);
    if (ilen == 0) return 0;
    out->length = ilen;
    out->flags |= BX_INSN_VALID;
    unsigned enc_len = (ilen < 8) ? ilen : 8;
    for (unsigned i = 0; i < enc_len; i++) {
      out->encoding |= (Bit64u) out->bytes[i] << (8 * i);
    }
    const char *p = out->text;
    while (*p == ' ') p++;
    unsigned mn = 0;
    while (*p != 0 && *p != ' ' && *p != '\t' && mn + 1 < sizeof(out->mnemonic)) {
      out->mnemonic[mn++] = *p++;
    }
    out->mnemonic[mn] = 0;
    if (!strncmp(out->text, "ret", 3)) out->flags |= BX_INSN_RET | BX_INSN_BRANCH;
    else if (!strncmp(out->text, "call", 4)) out->flags |= BX_INSN_CALL | BX_INSN_BRANCH;
    else if (!strncmp(out->text, "j", 1)) out->flags |= BX_INSN_BRANCH;
    if (strchr(out->text, '[') != NULL) out->flags |= BX_INSN_MEM;
    last_insn = *out;
    return ilen;
#else
    (void) pc;
    return 0;
#endif
  }

  bool pipeline_step(bx_decoded_insn_c *trace) {
#if BX_DEBUGGER
    bx_decoded_insn_c local;
    bx_decoded_insn_c *t = (trace != NULL) ? trace : &local;
    t->clear();
    t->pc = get_ip();
    unsigned n = fetch_insn(t->pc, t->bytes, BX_MAX_INSN_BYTES);
    t->bytes_len = n;
    if (n != 0) decode_insn(t->pc, t->bytes, n, t);
    last_insn = *t;
    if (trace != NULL) *trace = *t;
    bx_dbg_stepN_command(0, 1);
    return true;
#else
    (void) trace;
    return false;
#endif
  }

  const bx_decoded_insn_c *dbg_last_insn() const {
    return (last_insn.flags & BX_INSN_VALID) ? &last_insn : NULL;
  }

  void dump_state() const {}

private:
  bx_decoded_insn_c last_insn;
};

bx_isa_c *bx_isa_x86_create(bx_machine_c *machine)
{
  return new bx_isa_x86_c(machine);
}
