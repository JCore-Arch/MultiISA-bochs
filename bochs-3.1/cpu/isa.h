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
//  ISA abstraction layer.
//
//  Design patterns used here:
//    - Strategy / Adapter : bx_isa_c is the strategy interface; x86 is an
//      adapter over the legacy BX_CPU_C implementation.
//    - Abstract Factory   : bx_isa_registry_c maps an architecture name to a
//      factory; adding a new ISA does not touch existing code.
//    - Template Method    : bx_isa_interpreter_c implements the generic
//      run/stop loop; concrete interpreters only provide step()/reset_impl().
//
//  Implemented backends:
//    - x86      (cpu/isa_x86.cc, wraps the existing BX_CPU_C)
//    - riscv64  (cpu/riscv/riscv.cc,  RV64 interpreter)
//    - arm64    (cpu/arm/arm64.cc,    A64 interpreter)
//    - loongarch64 (cpu/loongarch/loongarch.cc, LA64 interpreter)
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_ISA_H
#define BX_ISA_H

#include "config.h"
#include "cpu/mmu.h"
#include "machine/state.h"
#include <string.h>

class bx_isa_c;
class bx_machine_c;
class bx_irq_controller_capability_c;
class bx_timer_capability_c;
class bx_psci_capability_c;
class bx_syscall_shim_capability_c;
typedef bx_isa_c *(*bx_isa_factory_t)(bx_machine_c *machine);

// Active ISA backend, set by bx_isa_init() during startup.
extern bx_isa_c *bx_isa;

// ---------------------------------------------------------------------
// Unified fetch / programmatic-decode / execute record.
//
// Every ISA backend fills the same record for the debugger and the
// single-step pipeline.  `bytes` is the raw fetched window, `length` is
// the decoded instruction length, `opcode_id` is the backend/generated
// decoder id (0 when the backend has no id), and `text` is the built-in
// disassembly.  This is the common currency between:
//   fetch -> programmatic decode -> disassembly -> single-step -> execute
// ---------------------------------------------------------------------
#define BX_MAX_INSN_BYTES 16
#define BX_MAX_INSN_TEXT  160

enum {
  BX_INSN_VALID  = 1 << 0,
  BX_INSN_BRANCH = 1 << 1,
  BX_INSN_CALL   = 1 << 2,
  BX_INSN_RET    = 1 << 3,
  BX_INSN_MEM    = 1 << 4
};

class bx_decoded_insn_c {
public:
  bx_decoded_insn_c() { clear(); }

  void clear() {
    pc = 0;
    memset(bytes, 0, sizeof(bytes));
    bytes_len = 0;
    length = 0;
    opcode_id = 0;
    encoding = 0;
    flags = 0;
    target = 0;
    text[0] = 0;
    mnemonic[0] = 0;
  }

  bx_address pc;
  Bit8u bytes[BX_MAX_INSN_BYTES];
  unsigned bytes_len;   // bytes fetched into this record
  unsigned length;      // decoded instruction length (0 = invalid)
  unsigned opcode_id;   // generated/hand decoder id, 0 = unavailable
  Bit64u encoding;      // little-endian container (up to 8 bytes)
  unsigned flags;
  bx_address target;    // best-effort branch/call target
  char text[BX_MAX_INSN_TEXT];
  char mnemonic[32];
};

// ---------------------------------------------------------------------
// Registry / abstract factory
// ---------------------------------------------------------------------
class bx_isa_registry_c {
public:
  bx_isa_registry_c();

  void add(const char *name, bx_isa_factory_t factory);
  bool has(const char *name) const;
  bx_isa_c *create(const char *name, bx_machine_c *machine) const;

  unsigned size() const { return count; }
  const char *name_at(unsigned i) const {
    return (i < count) ? entries[i].name : NULL;
  }

private:
  struct entry {
    const char *name;
    bx_isa_factory_t factory;
  };
  entry entries[16];
  unsigned count;
};

extern bx_isa_registry_c bx_isa_registry;

// ---------------------------------------------------------------------
// ISA strategy interface
// ---------------------------------------------------------------------
class bx_isa_c {
public:
  // Dependency injection: the platform (memory/MMIO) is provided by the
  // caller instead of being pulled from a global.  Platform capabilities
  // are resolved once at construction and stay fixed for the machine's
  // lifetime.
  bx_isa_c(bx_machine_c *machine = NULL);
  virtual ~bx_isa_c() {}

  bx_irq_controller_capability_c *irq_capability() const {
    return irq_capability_;
  }
  bx_timer_capability_c *timer_capability() const { return timer_capability_; }
  bx_psci_capability_c *psci_capability() const { return psci_capability_; }
  bx_syscall_shim_capability_c *syscall_capability() const {
    return syscall_capability_;
  }

  virtual const char *name() const = 0;

  // lifecycle
  virtual void reset(unsigned type) = 0;
  virtual void init() {}
  virtual void sanity_checks() {}
  virtual void register_state() {}
  virtual void after_restore_state() {}
  // Object-graph snapshot of architectural state (registers/CSRs/TLB).
  virtual bool snapshot_supported() const { return false; }
  virtual void snapshot_state(bx_state_visitor_c &v) { (void) v; }

  // Backend-owned policy hooks.  The generic core calls these instead of
  // testing the architecture name: the backend knows which of its knobs
  // are meaningful (CPU count, SMP scheduling, shutdown).
  virtual void configure();              // before bx_init_hardware()
  virtual void shutdown() {}
  virtual void print_configuration() {}

  virtual void run() = 0;
  virtual void run_trace(unsigned cpu) = 0;
  virtual void request_stop() = 0;
  virtual unsigned cpu_count() const = 0;

  // debugger backend
  virtual bx_address get_ip() const = 0;
  virtual unsigned num_regs() const = 0;
  virtual const char *reg_name(unsigned n) const = 0;
  virtual bool get_reg(unsigned n, Bit64u *val) const = 0;
  virtual bool set_reg(unsigned n, Bit64u val) = 0;
  // Optional name-based access to architecture state that is not part of
  // the GPR file (for example LinxISA SSR system registers).  The default
  // implementation rejects every name.
  virtual bool dbg_get_named_reg(const char *name, Bit64u *val) {
    (void) name; (void) val;
    return false;
  }
  virtual bool dbg_set_named_reg(const char *name, Bit64u val) {
    (void) name; (void) val;
    return false;
  }
  virtual bool translate(bx_address vaddr, bx_phy_address *paddr) const = 0;
  // --- MMU / TLB / cache capability ------------------------------------
  // Backends expose their translation policy and translation cache through
  // an ISA-neutral interface.  The default is "no MMU" for bring-up cores.
  virtual const char *mmu_name() const { return "none"; }
  virtual bool mmu_translate(Bit64u vaddr, bx_mmu_access_t access,
                             Bit64u *paddr) {
    (void) vaddr; (void) access; (void) paddr;
    return false;
  }
  virtual void mmu_flush() {}
  virtual bx_cache_c *mmu_tlb_cache() { return NULL; }
  virtual void dump_state() const = 0;

  // --- unified addressing / fetch / decode / execute pipeline ---------
  // read_virtual/write_virtual give the debugger and the pipeline an
  // ISA-neutral view of guest memory.  Interpreter backends implement the
  // default via translate() + machine_->read_phys/write_phys; x86 maps
  // them to the native debugger memory path.
  virtual bool read_virtual(bx_address vaddr, void *buf, unsigned len) = 0;
  virtual bool write_virtual(bx_address vaddr, const void *buf, unsigned len) = 0;
  // Fetch up to max_len bytes from the instruction stream.  Returns the
  // number of bytes fetched (0 on failure).
  virtual unsigned fetch_insn(bx_address pc, Bit8u *buf, unsigned max_len) = 0;
  // Programmatic decode into the common record.  Returns instruction
  // length (0 = unsupported).  The default interpreter implementation
  // calls dbg_disasm() and the backend decode_opcode_id() hook.
  virtual unsigned decode_insn(bx_address pc, const Bit8u *buf, unsigned len,
                               bx_decoded_insn_c *out) = 0;
  // Fetch -> decode -> execute one instruction.  `trace` may be NULL.
  // Run loops keep using the faster step() path; this is the debugger
  // single-step/dynamic-decode path.
  virtual bool pipeline_step(bx_decoded_insn_c *trace) = 0;
  virtual bool pipeline_supported() const { return true; }
  // Last instruction captured by pipeline_step()/dbg_step_n(), if any.
  virtual const bx_decoded_insn_c *dbg_last_insn() const { return NULL; }

  // Machine-level views for the internal debugger.  Implemented by the
  // interpreter backends; x86 keeps its native page/descriptor commands.
  virtual bool dbg_walk_page(bx_address vaddr) { (void) vaddr; return false; }
  virtual bool dbg_walk_tlb(bx_address vaddr) { (void) vaddr; return false; }
  // Full TLB dump (all valid entries) for 'info tlb'.
  virtual void dbg_dump_tlb_all() {}
  virtual void dbg_dump_sysregs() {}
  // Linux/guest-ABI view for 'info linux' (syscall state, TP/GP, ...).
  virtual bool dbg_dump_linux() { return false; }
  // Last load/store executed by the backend (for 'trace-mem').
  virtual bool dbg_last_mem_access(bool *is_write, bx_address *addr,
                                   unsigned *size, Bit64u *data) {
    (void) is_write; (void) addr; (void) size; (void) data;
    return false;
  }
  // Last guest system-register access (for 'trace-reg').  The backend
  // formats a stable display name (SSR/CSR/sysreg) into `name`.
  virtual bool dbg_last_sysreg_access(char *name, unsigned name_size,
                                      bool *is_write, Bit64u *val,
                                      bx_address *pc) {
    (void) name; (void) name_size; (void) is_write; (void) val; (void) pc;
    return false;
  }
  // Floating-point/SIMD register file (the non-x86 analogue of 'fpu').
  virtual bool dbg_dump_fpu() { return false; }
  // Interrupt/exception vector table (the non-x86 analogue of the IDT).
  virtual void dbg_dump_trap_table() {}
  // Best-effort disassembly of one instruction at pc.  Returns instruction
  // length in bytes, or 0 when the ISA/encoding is not supported.
  virtual unsigned dbg_disasm(bx_address pc, const Bit8u *buf, unsigned buflen,
                              char *text, unsigned text_size) {
    (void) pc; (void) buf; (void) buflen; (void) text; (void) text_size;
    return 0;
  }

  // --- debugger virtual-address watchpoints ---------------------------
  // Guest load/store/fetch paths call dbg_va_watch_check(); the interpreter
  // stops at the next instruction boundary when a hit is pending.
  enum { BX_DBG_MAX_VA_WATCH = 16 };

  void dbg_va_watch_clear();
  bool dbg_va_watch_add(bool is_write, bx_address addr, unsigned len);
  bool dbg_va_watch_remove(bx_address addr);
  unsigned dbg_va_watch_count() const { return va_watch_count; }
  bool dbg_va_watch_get(unsigned i, bool *is_write, bx_address *addr,
                        unsigned *len) const;
  unsigned dbg_va_watch_hits(unsigned i) const {
    return (i < va_watch_count) ? va_watches[i].hits : 0;
  }
  bool dbg_va_watch_check(bx_address addr, unsigned len, bool is_write);
  void dbg_va_watch_suppress(bool on) {
    if (on) va_watch_suppress++;
    else if (va_watch_suppress > 0) va_watch_suppress--;
  }
  void dbg_va_watch_set_stop(bool stop) {
    va_watch_stop = stop;
    if (stop) va_watch_hit_valid = false;
  }
  bool dbg_va_watch_pending() const {
    return va_watch_hit_valid && va_watch_stop;
  }
  bool dbg_va_watch_take_hit(bool *is_write, bx_address *addr, unsigned *len);

  // Diagnostic probes that target a specific guest kernel image are
  // opt-in (BOCHS_DIAG_PROBES=1).  Diagnostic memory reads bypass
  // watchpoints and never raise guest faults.
  bool diag_probes_enabled() const { return diag_probes_; }
  bool diag_read_phys(bx_phy_address pa, unsigned len, void *buf);

  // Generic debugger hooks used by bx_debug when the active ISA is not
  // native x86.  The interpreter base implements breakpoint polling and
  // step/continue control; x86 keeps its legacy BX_CPU_C debugger path.
  virtual bool dbg_run_until_event() { return true; }
  virtual void dbg_step_n(unsigned long count) { (void) count; }
  // Step over a call: run until the sequential return PC is reached.
  virtual void dbg_step_over(bx_address target) {
    (void) target;
    dbg_step_n(1);
  }
  // Event-stop support (trap/syscall/interrupt breakpoints).  The backend
  // reports and clears a pending event after the instruction completes.
  virtual bool dbg_take_event_stop(const char **reason) {
    (void) reason;
    return false;
  }
  virtual const char *dbg_stop_reason() const { return "none"; }

protected:
  bx_machine_c *machine_;
  bx_irq_controller_capability_c *irq_capability_;
  bx_timer_capability_c *timer_capability_;
  bx_psci_capability_c *psci_capability_;
  bx_syscall_shim_capability_c *syscall_capability_;
  bool diag_probes_;

  // Backend hook: return the generated/hand decoder id for a decoded
  // instruction, or 0 when the backend has no programmatic id.
  virtual unsigned decode_opcode_id(bx_address pc, const Bit8u *buf,
                                    unsigned len, Bit64u encoding) {
    (void) pc; (void) buf; (void) len; (void) encoding;
    return 0;
  }

  struct dbg_va_watch_t {
    bx_address addr;
    unsigned len;
    bool is_write;
    unsigned hits;
  };
  dbg_va_watch_t va_watches[BX_DBG_MAX_VA_WATCH];
  unsigned va_watch_count;
  unsigned va_watch_suppress;
  bool va_watch_stop;
  bool va_watch_hit_valid;
  bool va_watch_hit_write;
  bx_address va_watch_hit_addr;
  unsigned va_watch_hit_len;
};

// ---------------------------------------------------------------------
// Template Method base for interpreter-style ISA cores
// ---------------------------------------------------------------------
class bx_isa_interpreter_c : public bx_isa_c {
public:
  bx_isa_interpreter_c(bx_machine_c *machine): bx_isa_c(machine),
    halted(false), stop_requested(false), dbg_reason("none"),
    dbg_skip_bp_pc((bx_address) -1), dbg_so_active(false),
    dbg_so_target(0), trace_reg_prev_valid(false), trace_reg_count(0) {
    last_insn.valid = false;
    last_insn.insn.clear();
  }

  void reset(unsigned type) {
    halted = false;
    stop_requested = false;
    reset_impl(type);
  }

  void run();

  void run_trace(unsigned cpu) {
    (void) cpu;
    run();
  }

  void request_stop() { stop_requested = true; }
  void after_restore_state() override {
    halted = false;
    stop_requested = false;
    dbg_so_active = false;
    dbg_skip_bp_pc = (bx_address) -1;
    last_insn.valid = false;
  }
  unsigned cpu_count() const { return 1; }

  // Generic debugger support (see bx_isa_c).
  bool dbg_run_until_event();
  void dbg_step_n(unsigned long count);
  void dbg_step_over(bx_address target);
  void dbg_trace_insn(const bx_decoded_insn_c *rec);
  const char *dbg_stop_reason() const { return dbg_reason; }

  // Unified pipeline: common addressing/fetch/decode for interpreters.
  bool read_virtual(bx_address vaddr, void *buf, unsigned len);
  bool write_virtual(bx_address vaddr, const void *buf, unsigned len);
  unsigned fetch_insn(bx_address pc, Bit8u *buf, unsigned max_len);
  unsigned decode_insn(bx_address pc, const Bit8u *buf, unsigned len,
                       bx_decoded_insn_c *out);
  bool pipeline_step(bx_decoded_insn_c *trace);
  const bx_decoded_insn_c *dbg_last_insn() const {
    return last_insn.valid ? &last_insn.insn : NULL;
  }

protected:
  virtual void reset_impl(unsigned type) = 0;
  virtual void step() = 0;
  virtual bool must_stop() const { return halted || stop_requested; }
  bool dbg_breakpoint_match(int *kind = NULL, int *index = NULL) const;
  bool dbg_watch_pending() const;
  void capture_insn(bx_decoded_insn_c *out);

  bool halted;
  bool stop_requested;
  const char *dbg_reason;
  bx_address dbg_skip_bp_pc;
  bool dbg_so_active;
  bx_address dbg_so_target;
  Bit64u trace_reg_prev[64];
  bool trace_reg_prev_valid;
  unsigned trace_reg_count;
  struct {
    bx_decoded_insn_c insn;
    bool valid;
  } last_insn;
};

// ---------------------------------------------------------------------
// CRTP skeleton shared by interpreter-style ISA backends
// ---------------------------------------------------------------------
// Traits is the concrete backend.  It provides:
//   static const char *isa_name();
//   bx_address get_ip_impl() const;
//   bool translate_impl(bx_address, bx_phy_address *) const;
//   void reset_backend(unsigned type);
//   void step_backend();
// The backend keeps ownership of its architectural state and instruction
// semantics; this template only fixes the common lifecycle/translation
// skeleton so new interpreter backends do not repeat it.
template <class Traits>
class bx_isa_templ_c : public bx_isa_interpreter_c {
public:
  bx_isa_templ_c(bx_machine_c *machine)
    : bx_isa_interpreter_c(machine) {}

  const char *name() const { return Traits::isa_name(); }
  bx_address get_ip() const { return self()->get_ip_impl(); }
  bool translate(bx_address vaddr, bx_phy_address *paddr) const {
    return self()->translate_impl(vaddr, paddr);
  }

protected:
  void reset_impl(unsigned type) { self()->reset_backend(type); }
  void step() { self()->step_backend(); }

private:
  Traits *self() { return static_cast<Traits *>(this); }
  const Traits *self() const { return static_cast<const Traits *>(this); }
};

// factories / selection
bx_isa_c *bx_isa_x86_create(bx_machine_c *machine);
bx_isa_c *bx_isa_riscv_create(bx_machine_c *machine);
bx_isa_c *bx_isa_arm64_create(bx_machine_c *machine);
bx_isa_c *bx_isa_loongarch_create(bx_machine_c *machine);
bx_isa_c *bx_isa_linx_create(bx_machine_c *machine);
bool bx_isa_init(const char *arch, bx_machine_c *machine);

#endif // BX_ISA_H
