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
//  Machine model registry and selection.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "machine/machine.h"

bx_machine_registry_c bx_machine_registry;
bx_machine_c *bx_machine = NULL;

bx_machine_c::bx_machine_c()
{
  watch_count = 0;
  watch_suppress = 0;
  watch_stop = true;
  watch_hit_valid = false;
  watch_hit_write = false;
  watch_hit_addr = 0;
  watch_hit_len = 0;
  irq_trace_count = 0;
  irq_trace_next = 0;
  irq_trace_seq = 0;
  capability_count_ = 0;
  for (unsigned i = 0; i < BX_MAX_CAPABILITIES; i++) capabilities_[i] = NULL;
}

void bx_machine_c::register_capability(bx_capability_c *cap)
{
  if (cap == NULL || capability_count_ >= BX_MAX_CAPABILITIES) return;
  capabilities_[capability_count_++] = cap;
}

void bx_machine_c::debug_watch_clear()
{
  watch_count = 0;
  watch_hit_valid = false;
}

bool bx_machine_c::debug_watch_add(bool is_write, bx_phy_address addr, unsigned len)
{
  if (watch_count >= BX_DEBUG_WATCH_MAX) return false;
  if (len == 0) len = 1;
  watches[watch_count].addr = addr;
  watches[watch_count].len = len;
  watches[watch_count].is_write = is_write;
  watches[watch_count].hits = 0;
  watch_count++;
  return true;
}

bool bx_machine_c::debug_watch_remove(bx_phy_address addr)
{
  for (unsigned i = 0; i < watch_count; i++) {
    if (watches[i].addr != addr) continue;
    for (unsigned j = i; j + 1 < watch_count; j++) watches[j] = watches[j + 1];
    watch_count--;
    return true;
  }
  return false;
}

bool bx_machine_c::debug_watch_get(unsigned i, bool *is_write,
                                   bx_phy_address *addr, unsigned *len) const
{
  if (i >= watch_count) return false;
  *is_write = watches[i].is_write;
  *addr = watches[i].addr;
  *len = watches[i].len;
  return true;
}

bool bx_machine_c::debug_watch_check(bx_phy_address addr, unsigned len, bool is_write)
{
  if (watch_count == 0 || watch_suppress > 0) return false;
  if (len == 0) len = 1;
  bx_phy_address end = addr + len - 1;
  for (unsigned i = 0; i < watch_count; i++) {
    if (watches[i].is_write != is_write) continue;
    bx_phy_address watch_end = watches[i].addr + watches[i].len - 1;
    if (watch_end < addr || end < watches[i].addr) continue;
    watches[i].hits++;
    watch_hit_valid = true;
    watch_hit_write = is_write;
    watch_hit_addr = addr;
    watch_hit_len = len;
    return true;
  }
  return false;
}

bool bx_machine_c::debug_watch_take_hit(bool *is_write, bx_phy_address *addr,
                                        unsigned *len)
{
  if (!watch_hit_valid) return false;
  *is_write = watch_hit_write;
  *addr = watch_hit_addr;
  *len = watch_hit_len;
  watch_hit_valid = false;
  return true;
}

void bx_machine_c::debug_irq_record(const char *source, unsigned line,
                                    unsigned type, bool level)
{
  debug_irq_t &e = irq_trace[irq_trace_next];
  e.seq = ++irq_trace_seq;
  e.source = (source != NULL) ? source : "?";
  e.line = line;
  e.type = type;
  e.level = level;
  irq_trace_next = (irq_trace_next + 1) % BX_DEBUG_IRQ_MAX;
  if (irq_trace_count < BX_DEBUG_IRQ_MAX) irq_trace_count++;
}

bool bx_machine_c::debug_irq_get(unsigned i, Bit64u *seq, const char **source,
                                 unsigned *line, unsigned *type,
                                 bool *level) const
{
  if (i >= irq_trace_count) return false;
  unsigned idx = (irq_trace_count == BX_DEBUG_IRQ_MAX)
                   ? (irq_trace_next + i) % BX_DEBUG_IRQ_MAX : i;
  *seq = irq_trace[idx].seq;
  *source = irq_trace[idx].source;
  *line = irq_trace[idx].line;
  *type = irq_trace[idx].type;
  *level = irq_trace[idx].level;
  return true;
}

void bx_machine_c::debug_irq_clear()
{
  irq_trace_count = 0;
  irq_trace_next = 0;
  irq_trace_seq = 0;
}

bx_machine_registry_c::bx_machine_registry_c()
{
  count = 0;
}

void bx_machine_registry_c::add(const char *name, bx_machine_factory_t factory)
{
  if (name == NULL || factory == NULL || count >= 16) return;
  for (unsigned i = 0; i < count; i++) {
    if (!strcmp(entries[i].name, name)) return;
  }
  entries[count].name = name;
  entries[count].factory = factory;
  count++;
}

bool bx_machine_registry_c::has(const char *name) const
{
  if (name == NULL) return false;
  for (unsigned i = 0; i < count; i++) {
    if (!strcmp(entries[i].name, name)) return true;
  }
  return false;
}

bx_machine_c *bx_machine_registry_c::create(const char *name) const
{
  if (name == NULL) return NULL;
  for (unsigned i = 0; i < count; i++) {
    if (!strcmp(entries[i].name, name)) {
      return entries[i].factory();
    }
  }
  return NULL;
}

static void bx_machine_register_builtin()
{
  if (bx_machine_registry.size() != 0) return;
  bx_machine_registry.add("pc",         bx_machine_pc_create);
  bx_machine_registry.add("i440fx",     bx_machine_pc_create);
  bx_machine_registry.add("virt_riscv", bx_machine_virt_riscv_create);
  bx_machine_registry.add("riscv64",    bx_machine_virt_riscv_create);
  bx_machine_registry.add("virt_arm",   bx_machine_virt_arm_create);
  bx_machine_registry.add("arm64",      bx_machine_virt_arm_create);
  bx_machine_registry.add("virt_loong", bx_machine_virt_loong_create);
  bx_machine_registry.add("loongarch64", bx_machine_virt_loong_create);
  bx_machine_registry.add("virt_loong_linux", bx_machine_virt_loong_linux_create);
  bx_machine_registry.add("la64_linux", bx_machine_virt_loong_linux_create);
  bx_machine_registry.add("virt_linx",  bx_machine_virt_linx_create);
  bx_machine_registry.add("linxisa",    bx_machine_virt_linx_create);
  bx_machine_registry.add("linx",       bx_machine_virt_linx_create);
}

bool bx_machine_init(const char *name)
{
  if (name == NULL) return false;
  bx_machine_register_builtin();
  bx_machine = bx_machine_registry.create(name);
  return bx_machine != NULL;
}
