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
//  Debugger-facing ISA view (P3).
//
//  bx_debug must not reach into bx_isa_c directly.  This thin interface
//  exposes the register/memory/translate/TLB/watch services needed by the
//  command layer; x86 and all interpreter backends are reached through the
//  same object.
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_DBG_VIEW_H
#define BX_DBG_VIEW_H

#include "bochs.h"
#include "cpu/isa.h"

class bx_isa_dbg_view_c {
public:
  explicit bx_isa_dbg_view_c(bx_isa_c *isa) : isa_(isa) {}

  const char *name() const { return isa_->name(); }
  unsigned cpu_count() const { return isa_->cpu_count(); }
  bx_address get_ip() const { return isa_->get_ip(); }
  unsigned num_regs() const { return isa_->num_regs(); }
  const char *reg_name(unsigned n) const { return isa_->reg_name(n); }
  bool get_reg(unsigned n, Bit64u *v) const { return isa_->get_reg(n, v); }
  bool set_reg(unsigned n, Bit64u v) { return isa_->set_reg(n, v); }
  bool translate(bx_address va, bx_phy_address *pa) const {
    return isa_->translate(va, pa);
  }
  bool read_virtual(bx_address va, void *buf, unsigned len) {
    return isa_->read_virtual(va, buf, len);
  }
  bool write_virtual(bx_address va, const void *buf, unsigned len) {
    return isa_->write_virtual(va, buf, len);
  }
  unsigned fetch_insn(bx_address pc, Bit8u *buf, unsigned max_len) {
    return isa_->fetch_insn(pc, buf, max_len);
  }
  unsigned decode_insn(bx_address pc, const Bit8u *buf, unsigned len,
                       bx_decoded_insn_c *out) {
    return isa_->decode_insn(pc, buf, len, out);
  }
  bool pipeline_supported() const { return isa_->pipeline_supported(); }
  const bx_decoded_insn_c *dbg_last_insn() const {
    return isa_->dbg_last_insn();
  }
  void dump_state() const { isa_->dump_state(); }

  bool dbg_walk_page(bx_address va) { return isa_->dbg_walk_page(va); }
  bool dbg_walk_tlb(bx_address va) { return isa_->dbg_walk_tlb(va); }
  void dbg_dump_tlb_all() { isa_->dbg_dump_tlb_all(); }
  void dbg_dump_sysregs() { isa_->dbg_dump_sysregs(); }
  void dbg_dump_trap_table() { isa_->dbg_dump_trap_table(); }
  bool dbg_dump_fpu() { return isa_->dbg_dump_fpu(); }
  bool dbg_dump_linux() { return isa_->dbg_dump_linux(); }
  bool dbg_get_named_reg(const char *name, Bit64u *v) {
    return isa_->dbg_get_named_reg(name, v);
  }
  bool dbg_set_named_reg(const char *name, Bit64u v) {
    return isa_->dbg_set_named_reg(name, v);
  }
  bool dbg_last_mem_access(bool *is_write, bx_address *addr,
                           unsigned *size, Bit64u *data) {
    return isa_->dbg_last_mem_access(is_write, addr, size, data);
  }
  bool dbg_last_sysreg_access(char *name, unsigned name_size,
                              bool *is_write, Bit64u *val, bx_address *pc) {
    return isa_->dbg_last_sysreg_access(name, name_size, is_write, val, pc);
  }

  bool dbg_va_watch_add(bool is_write, bx_address addr, unsigned len) {
    return isa_->dbg_va_watch_add(is_write, addr, len);
  }
  bool dbg_va_watch_remove(bx_address addr) {
    return isa_->dbg_va_watch_remove(addr);
  }
  void dbg_va_watch_clear() { isa_->dbg_va_watch_clear(); }
  unsigned dbg_va_watch_count() const { return isa_->dbg_va_watch_count(); }
  bool dbg_va_watch_get(unsigned i, bool *is_write, bx_address *addr,
                        unsigned *len) const {
    return isa_->dbg_va_watch_get(i, is_write, addr, len);
  }
  unsigned dbg_va_watch_hits(unsigned i) const {
    return isa_->dbg_va_watch_hits(i);
  }
  void dbg_va_watch_set_stop(bool stop) {
    isa_->dbg_va_watch_set_stop(stop);
  }
  bool dbg_va_watch_take_hit(bool *is_write, bx_address *addr, unsigned *len) {
    return isa_->dbg_va_watch_take_hit(is_write, addr, len);
  }

  void dbg_step_n(unsigned long count) { isa_->dbg_step_n(count); }
  void dbg_step_over(bx_address target) { isa_->dbg_step_over(target); }
  bool dbg_run_until_event() { return isa_->dbg_run_until_event(); }
  const char *dbg_stop_reason() const { return isa_->dbg_stop_reason(); }

  virtual ~bx_isa_dbg_view_c() {}

private:
  bx_isa_c *isa_;
};

extern bx_isa_dbg_view_c *bx_dbg_isa_view;

#endif // BX_DBG_VIEW_H
