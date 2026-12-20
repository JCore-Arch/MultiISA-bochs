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
//  MMU / TLB / cache abstractions shared by the interpreter backends.
//
//  The ISA backends keep their architecture-specific page-table walk and
//  permission rules, but the storage, flush and hit/miss accounting of a
//  translation cache are common.  bx_tlb_cache_c is a small, header-only
//  cache container used by RISC-V, ARM64, LoongArch and LinxISA; it also
//  provides the bx_cache_c interface that a future data/instruction cache
//  model can implement.
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_MMU_H
#define BX_MMU_H

#include "config.h"
#include <string.h>

enum bx_mmu_access_t {
  BX_MMU_ACCESS_LOAD = 0,
  BX_MMU_ACCESS_STORE = 1,
  BX_MMU_ACCESS_FETCH = 2,
  BX_MMU_ACCESS_DEBUG = 3
};

class bx_cache_c {
public:
  virtual ~bx_cache_c() {}
  virtual const char *cache_name() const = 0;
  virtual void cache_flush() = 0;
  virtual void cache_reset_stats() = 0;
  virtual Bit64u cache_hits() const = 0;
  virtual Bit64u cache_misses() const = 0;
};

// Generic array-backed translation cache.  Index policy, tag comparison and
// permission checks remain in the ISA MMU; this class owns the entries and
// the common accounting.
template <typename Entry, unsigned capacity>
class bx_tlb_cache_c : public bx_cache_c {
public:
  bx_tlb_cache_c() { cache_flush(); cache_reset_stats(); }

  const char *cache_name() const override { return "tlb"; }
  void cache_flush() override { memset(entries_, 0, sizeof(entries_)); }
  void cache_reset_stats() override { hits_ = 0; misses_ = 0; }
  Bit64u cache_hits() const override { return hits_; }
  Bit64u cache_misses() const override { return misses_; }

  void note_hit() { hits_++; }
  void note_miss() { misses_++; }

  Entry &operator[](unsigned index) { return entries_[index & (capacity - 1)]; }
  const Entry &operator[](unsigned index) const {
    return entries_[index & (capacity - 1)];
  }
  static unsigned size() { return capacity; }

private:
  Entry entries_[capacity];
  Bit64u hits_;
  Bit64u misses_;
};

// Optional common MMU interface.  Backends may expose an adapter for the
// debugger and future shared page-table helpers without changing their
// private walk implementation.
class bx_mmu_c {
public:
  virtual ~bx_mmu_c() {}
  virtual const char *mmu_name() const = 0;
  virtual bool mmu_translate(Bit64u vaddr, bx_mmu_access_t access,
                             Bit64u *paddr) = 0;
  virtual void mmu_flush() = 0;
  virtual bx_cache_c *mmu_tlb() = 0;
};

#endif // BX_MMU_H
