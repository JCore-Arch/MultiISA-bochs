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
//  ISA backend registry and selection.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "cpu/isa.h"
#include "cpu/dbg_view.h"
#include "machine/machine.h"
#include "gui/siminterface.h"
#if BX_DEBUGGER
#include "bx_debug/debug.h"
#endif

#define LOG_THIS genlog->

bx_isa_registry_c bx_isa_registry;
bx_isa_c *bx_isa = NULL;
bx_isa_dbg_view_c *bx_dbg_isa_view = NULL;

bx_isa_c::bx_isa_c(bx_machine_c *machine)
  : machine_(machine),
    irq_capability_(machine
      ? machine->cap<bx_irq_controller_capability_c>() : NULL),
    timer_capability_(machine
      ? machine->cap<bx_timer_capability_c>() : NULL),
    psci_capability_(machine
      ? machine->cap<bx_psci_capability_c>() : NULL),
    syscall_capability_(machine
      ? machine->cap<bx_syscall_shim_capability_c>() : NULL),
    va_watch_count(0), va_watch_suppress(0), va_watch_stop(true),
    va_watch_hit_valid(false), va_watch_hit_write(false),
    va_watch_hit_addr(0), va_watch_hit_len(0)
{
  diag_probes_ = false;
  if (SIM != NULL) {
    bx_param_bool_c *p = SIM->get_param_bool("platform.diag_probes");
    if (p != NULL && p->get()) diag_probes_ = true;
  }
  const char *v = getenv("BOCHS_DIAG_PROBES");
  if (v != NULL && v[0] != '\0' && strcmp(v, "0") != 0) diag_probes_ = true;
}

bool bx_isa_c::diag_read_phys(bx_phy_address pa, unsigned len, void *buf)
{
  if (machine_ == NULL) return false;
  machine_->debug_watch_suppress(true);
  bool ok = machine_->read_phys(pa, len, buf);
  machine_->debug_watch_suppress(false);
  return ok;
}

#if BX_DEBUGGER
bool bx_dbg_isa_trace = false;
bool bx_dbg_isa_trace_reg = false;
bool bx_dbg_isa_trace_mem = false;

// One-line instruction trace plus optional register/memory deltas, used by
// "trace on" / "trace-reg on" / "trace-mem on" for interpreter backends.
void bx_isa_interpreter_c::dbg_trace_insn(const bx_decoded_insn_c *rec)
{
  if (rec == NULL) return;
  Bit64u pc = (Bit64u) rec->pc;
  if (rec->text[0] != 0) {
    dbg_printf("0x%08x_%08x: %-38s", GET32H(pc), GET32L(pc), rec->text);
  } else {
    dbg_printf("0x%08x_%08x: <%u-byte insn>", GET32H(pc), GET32L(pc),
               rec->length);
  }
  if (rec->flags & BX_INSN_CALL)
    dbg_printf(" ; call 0x%08x_%08x",
               GET32H((Bit64u) rec->target), GET32L((Bit64u) rec->target));
  else if (rec->flags & BX_INSN_BRANCH)
    dbg_printf(" ; branch 0x%08x_%08x",
               GET32H((Bit64u) rec->target), GET32L((Bit64u) rec->target));
  else if (rec->flags & BX_INSN_RET)
    dbg_printf(" ; ret");
  if (rec->flags & BX_INSN_MEM) dbg_printf(" ; mem");
  const char *tsym = bx_dbg_disasm_symbolic_address((bx_address) pc, 0);
  if (tsym != NULL && *tsym != 0) dbg_printf(" ; %s", tsym);
  dbg_printf("\n");

  if (bx_dbg_isa_trace_reg) {
    unsigned n = num_regs();
    if (n > 64) n = 64;
    bool any = false;
    for (unsigned i = 0; i < n; i++) {
      Bit64u v = 0;
      if (!get_reg(i, &v)) continue;
      if (!trace_reg_prev_valid) {
        trace_reg_prev[i] = v;
        continue;
      }
      if (v != trace_reg_prev[i]) {
        if (!any) dbg_printf("  regs:");
        any = true;
        const char *rn = reg_name(i);
        dbg_printf(" %s=0x%016llx->0x%016llx", rn ? rn : "?",
                   (unsigned long long) trace_reg_prev[i],
                   (unsigned long long) v);
        trace_reg_prev[i] = v;
      }
    }
    if (any) dbg_printf("\n");
    trace_reg_prev_valid = true;
    trace_reg_count = n;
  }

  if (bx_dbg_isa_trace_mem) {
    bool wr = false;
    bx_address addr = 0;
    unsigned size = 0;
    Bit64u data = 0;
    if (dbg_last_mem_access(&wr, &addr, &size, &data)) {
      dbg_printf("  mem: %c addr=0x%08x_%08x size=%u data=0x%08x_%08x",
                 wr ? 'W' : 'R',
                 GET32H((Bit64u) addr), GET32L((Bit64u) addr), size,
                 GET32H(data), GET32L(data));
      const char *msym = bx_dbg_disasm_symbolic_address(addr, 0);
      if (msym != NULL && *msym != 0) dbg_printf(" (%s)", msym);
      dbg_printf("\n");
    }
  }

  // System-register deltas are part of the register microscope: only report
  // an access that belongs to the instruction being traced.
  if (bx_dbg_isa_trace_reg) {
    char srn[48];
    bool srw = false;
    Bit64u srv = 0;
    bx_address srpc = 0;
    if (dbg_last_sysreg_access(srn, sizeof(srn), &srw, &srv, &srpc) &&
        (Bit64u) srpc == pc) {
      dbg_printf("  sysreg: %c %s=0x%08x_%08x\n",
                 srw ? 'W' : 'R', srn,
                 GET32H(srv), GET32L(srv));
    }
  }
}
#endif

bx_isa_registry_c::bx_isa_registry_c()
{
  count = 0;
}

void bx_isa_registry_c::add(const char *name, bx_isa_factory_t factory)
{
  if (name == NULL || factory == NULL || count >= 16) return;
  // ignore duplicate names (first registration wins)
  for (unsigned i = 0; i < count; i++) {
    if (!strcmp(entries[i].name, name)) return;
  }
  entries[count].name = name;
  entries[count].factory = factory;
  count++;
}

bool bx_isa_registry_c::has(const char *name) const
{
  if (name == NULL) return false;
  for (unsigned i = 0; i < count; i++) {
    if (!strcmp(entries[i].name, name)) return true;
  }
  return false;
}

bx_isa_c *bx_isa_registry_c::create(const char *name, bx_machine_c *machine) const
{
  if (name == NULL) return NULL;
  for (unsigned i = 0; i < count; i++) {
    if (!strcmp(entries[i].name, name)) {
      return entries[i].factory(machine);
    }
  }
  return NULL;
}

static void bx_isa_register_builtin()
{
  if (bx_isa_registry.size() != 0) return;
  bx_isa_registry.add("x86",     bx_isa_x86_create);
  bx_isa_registry.add("x86_64",  bx_isa_x86_create);
  bx_isa_registry.add("riscv64", bx_isa_riscv_create);
  bx_isa_registry.add("riscv",   bx_isa_riscv_create);
  bx_isa_registry.add("arm64",   bx_isa_arm64_create);
  bx_isa_registry.add("aarch64", bx_isa_arm64_create);
  bx_isa_registry.add("loongarch64", bx_isa_loongarch_create);
  bx_isa_registry.add("la64",        bx_isa_loongarch_create);
  bx_isa_registry.add("linxisa",  bx_isa_linx_create);
  bx_isa_registry.add("linx",     bx_isa_linx_create);
  bx_isa_registry.add("lx64",     bx_isa_linx_create);
}

bool bx_isa_init(const char *arch, bx_machine_c *machine)
{
  if (arch == NULL) return false;
  bx_isa_register_builtin();
  bx_isa = bx_isa_registry.create(arch, machine);
  delete bx_dbg_isa_view;
  bx_dbg_isa_view = (bx_isa != NULL) ? new bx_isa_dbg_view_c(bx_isa) : NULL;
  return bx_isa != NULL;
}

void bx_isa_c::dbg_va_watch_clear()
{
  va_watch_count = 0;
  va_watch_hit_valid = false;
}

bool bx_isa_c::dbg_va_watch_add(bool is_write, bx_address addr, unsigned len)
{
  if (va_watch_count >= BX_DBG_MAX_VA_WATCH) return false;
  if (len == 0) len = 1;
  va_watches[va_watch_count].addr = addr;
  va_watches[va_watch_count].len = len;
  va_watches[va_watch_count].is_write = is_write;
  va_watches[va_watch_count].hits = 0;
  va_watch_count++;
  return true;
}

bool bx_isa_c::dbg_va_watch_remove(bx_address addr)
{
  for (unsigned i = 0; i < va_watch_count; i++) {
    if (va_watches[i].addr != addr) continue;
    for (unsigned j = i; j + 1 < va_watch_count; j++) {
      va_watches[j] = va_watches[j + 1];
    }
    va_watch_count--;
    return true;
  }
  return false;
}

bool bx_isa_c::dbg_va_watch_get(unsigned i, bool *is_write, bx_address *addr,
                                unsigned *len) const
{
  if (i >= va_watch_count) return false;
  *is_write = va_watches[i].is_write;
  *addr = va_watches[i].addr;
  *len = va_watches[i].len;
  return true;
}

bool bx_isa_c::dbg_va_watch_check(bx_address addr, unsigned len, bool is_write)
{
  if (va_watch_count == 0 || va_watch_suppress > 0) return false;
  if (len == 0) len = 1;
  bx_address end = addr + len - 1;
  for (unsigned i = 0; i < va_watch_count; i++) {
    if (va_watches[i].is_write != is_write) continue;
    bx_address watch_end = va_watches[i].addr + va_watches[i].len - 1;
    if (watch_end < addr || end < va_watches[i].addr) continue;
    va_watches[i].hits++;
    va_watch_hit_valid = true;
    va_watch_hit_write = is_write;
    va_watch_hit_addr = addr;
    va_watch_hit_len = len;
    return true;
  }
  return false;
}

bool bx_isa_c::dbg_va_watch_take_hit(bool *is_write, bx_address *addr,
                                     unsigned *len)
{
  if (!va_watch_hit_valid) return false;
  *is_write = va_watch_hit_write;
  *addr = va_watch_hit_addr;
  *len = va_watch_hit_len;
  va_watch_hit_valid = false;
  return true;
}

// ---------------------------------------------------------------------
// Unified addressing / fetch / programmatic decode / pipeline step
// ---------------------------------------------------------------------
bool bx_isa_interpreter_c::read_virtual(bx_address vaddr, void *buf,
                                        unsigned len)
{
  if (machine_ == NULL || buf == NULL) return false;
  Bit8u *p = (Bit8u *) buf;
  while (len > 0) {
    unsigned page_left = 0x1000 - (unsigned)(vaddr & 0xfff);
    unsigned n = (page_left < len) ? page_left : len;
    bx_phy_address paddr;
    if (!translate(vaddr, &paddr)) return false;
    if (!machine_->read_phys(paddr, n, p)) return false;
    p += n;
    vaddr += n;
    len -= n;
  }
  return true;
}

bool bx_isa_interpreter_c::write_virtual(bx_address vaddr, const void *buf,
                                         unsigned len)
{
  if (machine_ == NULL || buf == NULL) return false;
  const Bit8u *p = (const Bit8u *) buf;
  while (len > 0) {
    unsigned page_left = 0x1000 - (unsigned)(vaddr & 0xfff);
    unsigned n = (page_left < len) ? page_left : len;
    bx_phy_address paddr;
    if (!translate(vaddr, &paddr)) return false;
    if (!machine_->write_phys(paddr, n, p)) return false;
    p += n;
    vaddr += n;
    len -= n;
  }
  return true;
}

unsigned bx_isa_interpreter_c::fetch_insn(bx_address pc, Bit8u *buf,
                                          unsigned max_len)
{
  if (max_len == 0 || buf == NULL) return 0;
  if (max_len > BX_MAX_INSN_BYTES) max_len = BX_MAX_INSN_BYTES;
  if (machine_ != NULL) machine_->debug_watch_suppress(true);
  unsigned page_left = 0x1000 - (unsigned)(pc & 0xfff);
  unsigned first = (page_left < max_len) ? page_left : max_len;
  unsigned got = 0;
  if (read_virtual(pc, buf, first)) {
    got = first;
    if (first < max_len &&
        read_virtual(pc + first, buf + first, max_len - first)) {
      got = max_len;
    }
  }
  if (machine_ != NULL) machine_->debug_watch_suppress(false);
  return got;
}

void bx_isa_interpreter_c::capture_insn(bx_decoded_insn_c *out)
{
  if (out == NULL) return;
  out->clear();
  out->pc = get_ip();
  unsigned n = fetch_insn(out->pc, out->bytes, BX_MAX_INSN_BYTES);
  out->bytes_len = n;
  if (n == 0) return;
  decode_insn(out->pc, out->bytes, n, out);
}

unsigned bx_isa_interpreter_c::decode_insn(bx_address pc, const Bit8u *buf,
                                           unsigned len,
                                           bx_decoded_insn_c *out)
{
  if (out == NULL) return 0;
  Bit8u tmp[BX_MAX_INSN_BYTES];
  unsigned n = (len > BX_MAX_INSN_BYTES) ? BX_MAX_INSN_BYTES : len;
  if (buf != NULL && n != 0) memcpy(tmp, buf, n);
  out->clear();
  out->pc = pc;
  out->bytes_len = n;
  if (n != 0) memcpy(out->bytes, tmp, n);
  unsigned ilen = dbg_disasm(pc, out->bytes, out->bytes_len, out->text,
                             sizeof(out->text));
  if (ilen == 0) return 0;
  out->length = ilen;
  out->flags |= BX_INSN_VALID;
  unsigned enc_len = (ilen < 8) ? ilen : 8;
  for (unsigned i = 0; i < enc_len; i++) {
    out->encoding |= (Bit64u) out->bytes[i] << (8 * i);
  }
  out->opcode_id = decode_opcode_id(pc, out->bytes, ilen, out->encoding);

  const char *p = out->text;
  while (*p == ' ') p++;
  unsigned mn = 0;
  while (*p != 0 && *p != ' ' && *p != '\t' && mn + 1 < sizeof(out->mnemonic)) {
    out->mnemonic[mn++] = *p++;
  }
  out->mnemonic[mn] = 0;

  // Classify the instruction after stripping the LinxISA "hl."/"c."
  // prefixes so that hl.bstart.call / c.bstart.ret are recognised too.
  const char *op = out->text;
  while (*op == ' ' || *op == '\t') op++;
  if (!strncmp(op, "hl.", 3)) op += 3;
  if (!strncmp(op, "c.", 2)) op += 2;

  if (!strncmp(op, "ret", 3) || !strncmp(op, "jr ra", 5) ||
      !strncmp(op, "bstart.ret", 10)) {
    out->flags |= BX_INSN_RET | BX_INSN_BRANCH;
  } else if (!strncmp(op, "bl ", 3) || !strncmp(op, "blr ", 4) ||
             !strncmp(op, "call", 4) ||
             !strncmp(op, "jal ", 4) || !strncmp(op, "jalr ", 5) ||
             !strncmp(op, "c.jal", 5) || !strncmp(op, "c.jalr", 6) ||
             !strncmp(op, "jirl r1,", 9) || !strncmp(op, "jirl ra,", 9) ||
             !strncmp(op, "bstart.call", 11) ||
             !strncmp(op, "bstart.icall", 12) ||
             !strncmp(op, "start.icall", 11)) {
    out->flags |= BX_INSN_CALL | BX_INSN_BRANCH;
  } else if (!strncmp(op, "b ", 2) || !strncmp(op, "b.", 2) ||
             !strncmp(op, "beq", 3) || !strncmp(op, "bne", 3) ||
             !strncmp(op, "blt", 3) || !strncmp(op, "bge", 3) ||
             !strncmp(op, "br ", 3) || !strncmp(op, "jr ", 3) ||
             !strncmp(op, "j", 1) || !strncmp(op, "bstart", 6) ||
             !strncmp(op, "cbz", 3) || !strncmp(op, "cbnz", 4) ||
             !strncmp(op, "tbz", 3) || !strncmp(op, "tbnz", 4)) {
    out->flags |= BX_INSN_BRANCH;
  }
  if (strchr(out->text, '[') != NULL) out->flags |= BX_INSN_MEM;
  return ilen;
}

bool bx_isa_interpreter_c::pipeline_step(bx_decoded_insn_c *trace)
{
  if (trace != NULL) {
    capture_insn(trace);
    last_insn.insn = *trace;
    last_insn.valid = (trace->flags & BX_INSN_VALID) != 0;
  } else {
    capture_insn(&last_insn.insn);
    last_insn.valid = (last_insn.insn.flags & BX_INSN_VALID) != 0;
  }
  step();
  return !halted;
}

void bx_isa_c::configure()
{
  // Interpreter backends are single-processor by default.  The x86 adapter
  // overrides this to derive the CPU count and APIC policy from bochsrc.
  bx_cpu_count = 1;
}

void bx_isa_interpreter_c::run()
{
  Bit32u poll = 0;
  while (!must_stop()) {
    step();
    // Pump host GUI events and flush pending console updates roughly every
    // 32K instructions (a few milliseconds of emulated time).
    if (++poll >= 0x8000) {
      poll = 0;
      if (machine_ != NULL) machine_->gui_poll();
    }
  }
  if (machine_ != NULL) machine_->gui_poll();
}

// ---------------------------------------------------------------------
// Generic debugger support for interpreter backends.
//
// The bx_debug front-end stores "lb" breakpoints in bx_guard.iaddr; the
// interpreter polls them before each step.  This keeps blist/bpe/bpd/del
// working unchanged and avoids duplicating a breakpoint manager.
// ---------------------------------------------------------------------
bool bx_isa_interpreter_c::dbg_breakpoint_match(int *kind, int *index) const
{
#if BX_DEBUGGER
  Bit64u pc = (Bit64u) get_ip();
  for (unsigned i = 0; i < bx_guard.iaddr.num_linear; i++) {
    if (bx_guard.iaddr.lin[i].enabled &&
        (Bit64u) bx_guard.iaddr.lin[i].addr == pc) {
      if (bx_guard.iaddr.lin[i].condition != NULL &&
          !bx_dbg_eval_condition(bx_guard.iaddr.lin[i].condition)) {
        continue;
      }
      if (kind != NULL) *kind = 0;
      if (index != NULL) *index = (int) i;
      return true;
    }
  }
  for (unsigned i = 0; i < bx_guard.iaddr.num_physical; i++) {
    if (!bx_guard.iaddr.phy[i].enabled) continue;
    bx_phy_address pa;
    if (translate((bx_address) pc, &pa) &&
        (Bit64u) pa == (Bit64u) bx_guard.iaddr.phy[i].addr) {
      if (bx_guard.iaddr.phy[i].condition != NULL &&
          !bx_dbg_eval_condition(bx_guard.iaddr.phy[i].condition)) {
        continue;
      }
      if (kind != NULL) *kind = 1;
      if (index != NULL) *index = (int) i;
      return true;
    }
  }
#endif
  return false;
}

bool bx_isa_interpreter_c::dbg_watch_pending() const
{
#if BX_DEBUGGER
  if (machine_ != NULL && machine_->debug_watch_pending()) return true;
  return va_watch_hit_valid && va_watch_stop;
#else
  return false;
#endif
}

bool bx_isa_interpreter_c::dbg_run_until_event()
{
  while (!must_stop()) {
    Bit64u pc = (Bit64u) get_ip();
    int bp_kind = -1, bp_index = -1;
    if (dbg_breakpoint_match(&bp_kind, &bp_index)) {
      // A breakpoint at the PC where "continue" was issued is stepped
      // over once so that "c" can make progress.
      if ((bx_address) pc == dbg_skip_bp_pc) {
        dbg_skip_bp_pc = (bx_address) -1;
      } else {
        dbg_skip_bp_pc = (bx_address) pc;
        if (bp_kind == 0) bx_guard.iaddr.lin[bp_index].hits++;
        else if (bp_kind == 1) bx_guard.iaddr.phy[bp_index].hits++;
        dbg_reason = "breakpoint";
        return true;
      }
    }
    if (dbg_so_active && (bx_address) pc == dbg_so_target) {
      dbg_so_active = false;
      dbg_reason = "step over";
      return true;
    }
#if BX_DEBUGGER
    if (bx_dbg_isa_trace) {
      bx_decoded_insn_c rec;
      pipeline_step(&rec);
      dbg_trace_insn(&rec);
    } else
#endif
    {
      step();
    }
    const char *evreason = NULL;
    if (dbg_take_event_stop(&evreason)) {
      dbg_reason = (evreason != NULL) ? evreason : "event";
      return true;
    }
    if (dbg_watch_pending()) {
      dbg_reason = "watchpoint";
      return true;
    }
    if (must_stop()) {
      dbg_reason = halted ? "halted" : "stop requested";
      return true;
    }
  }
  dbg_reason = halted ? "halted" : "stop requested";
  return true;
}

void bx_isa_interpreter_c::dbg_step_n(unsigned long count)
{
  while (count-- > 0 && !must_stop()) {
    pipeline_step(NULL);
#if BX_DEBUGGER
    if (bx_dbg_isa_trace) {
      dbg_trace_insn(dbg_last_insn());
    }
#endif
    const char *evreason = NULL;
    if (dbg_take_event_stop(&evreason)) {
      dbg_reason = (evreason != NULL) ? evreason : "event";
      return;
    }
    if (dbg_watch_pending()) {
      dbg_reason = "watchpoint";
      return;
    }
  }
  dbg_reason = must_stop() ? (halted ? "halted" : "stop requested") : "step";
}

void bx_isa_interpreter_c::dbg_step_over(bx_address target)
{
  dbg_so_target = target;
  dbg_so_active = true;
  dbg_run_until_event();
  dbg_so_active = false;
}
