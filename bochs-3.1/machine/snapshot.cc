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
//  Object-graph snapshot: writer, reader and top-level save/load.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu/isa.h"
#include "machine/machine.h"
#include "machine/snapshot.h"

#define LOG_THIS genlog->

static const char bx_snapshot_magic[8] = {
  'B', 'X', 'S', 'N', 'P', '1', 0, 0
};
static const Bit32u bx_snapshot_version = 1;

enum {
  BX_SNAP_U8 = 1,
  BX_SNAP_U16 = 2,
  BX_SNAP_U32 = 3,
  BX_SNAP_U64 = 4,
  BX_SNAP_BOOL = 5,
  BX_SNAP_BYTES = 6,
  BX_SNAP_SECTION = 7,
  BX_SNAP_END = 0
};

class bx_snapshot_writer_c : public bx_state_visitor_c {
public:
  explicit bx_snapshot_writer_c(FILE *fp) : fp_(fp), ok_(true) {}

  bool loading() const override { return false; }
  bool ok() const override { return ok_; }

  void header() {
    put(bx_snapshot_magic, sizeof(bx_snapshot_magic));
    put_u32(bx_snapshot_version);
  }

  void section(const char *name) {
    put_u8(BX_SNAP_SECTION);
    put_name(name);
  }
  void end_section() { put_u8(BX_SNAP_END); }

  void visit_u8(const char *name, Bit8u &v) override {
    field(BX_SNAP_U8, name); put_u8(v);
  }
  void visit_u16(const char *name, Bit16u &v) override {
    field(BX_SNAP_U16, name); put_u16(v);
  }
  void visit_u32(const char *name, Bit32u &v) override {
    field(BX_SNAP_U32, name); put_u32(v);
  }
  void visit_u64(const char *name, Bit64u &v) override {
    field(BX_SNAP_U64, name); put_u64(v);
  }
  void visit_flag(const char *name, bool &v) override {
    field(BX_SNAP_BOOL, name); put_u8(v ? 1 : 0);
  }
  void visit_bytes(const char *name, void *data, unsigned len) override {
    field(BX_SNAP_BYTES, name);
    put_u32(len);
    put(data, len);
  }

private:
  void put(const void *p, unsigned len) {
    if (!ok_ || len == 0) return;
    if (fwrite(p, 1, len, fp_) != len) ok_ = false;
  }
  void put_u8(Bit8u v) { put(&v, 1); }
  void put_u16(Bit16u v) {
    Bit8u b[2] = { (Bit8u) v, (Bit8u)(v >> 8) };
    put(b, 2);
  }
  void put_u32(Bit32u v) {
    Bit8u b[4] = { (Bit8u) v, (Bit8u)(v >> 8),
                   (Bit8u)(v >> 16), (Bit8u)(v >> 24) };
    put(b, 4);
  }
  void put_u64(Bit64u v) {
    put_u32((Bit32u) v);
    put_u32((Bit32u)(v >> 32));
  }
  void put_name(const char *name) {
    unsigned len = (unsigned) strlen(name);
    if (len > 0xFFFF) { ok_ = false; return; }
    put_u16((Bit16u) len);
    put(name, len);
  }
  void field(Bit8u type, const char *name) {
    put_u8(type);
    put_name(name);
  }

  FILE *fp_;
  bool ok_;
};

class bx_snapshot_reader_c : public bx_state_visitor_c {
public:
  explicit bx_snapshot_reader_c(FILE *fp) : fp_(fp), ok_(true) {}

  bool loading() const override { return true; }
  bool ok() const override { return ok_; }

  bool header() {
    char magic[8];
    if (fread(magic, 1, sizeof(magic), fp_) != sizeof(magic) ||
        memcmp(magic, bx_snapshot_magic, sizeof(magic)) != 0) {
      ok_ = false;
      return false;
    }
    Bit32u version = 0;
    if (!get_u32(version) || version != bx_snapshot_version) {
      ok_ = false;
      return false;
    }
    return true;
  }

  bool section(const char *name) {
    if (!ok_) return false;
    Bit8u type = 0;
    if (!get_u8(type) || type != BX_SNAP_SECTION) { ok_ = false; return false; }
    return read_name_expect(name);
  }
  void end_section() {
    if (!ok_) return;
    Bit8u type = 0xFF;
    if (!get_u8(type) || type != BX_SNAP_END) ok_ = false;
  }

  void visit_u8(const char *name, Bit8u &v) override {
    if (!field(BX_SNAP_U8, name)) return;
    get_u8(v);
  }
  void visit_u16(const char *name, Bit16u &v) override {
    if (!field(BX_SNAP_U16, name)) return;
    get_u16(v);
  }
  void visit_u32(const char *name, Bit32u &v) override {
    if (!field(BX_SNAP_U32, name)) return;
    get_u32(v);
  }
  void visit_u64(const char *name, Bit64u &v) override {
    if (!field(BX_SNAP_U64, name)) return;
    get_u64(v);
  }
  void visit_flag(const char *name, bool &v) override {
    if (!field(BX_SNAP_BOOL, name)) return;
    Bit8u b = 0;
    get_u8(b);
    v = (b != 0);
  }
  void visit_bytes(const char *name, void *data, unsigned len) override {
    if (!field(BX_SNAP_BYTES, name)) return;
    Bit32u stored = 0;
    if (!get_u32(stored)) return;
    if (stored != len) {
      // Discard the stored payload so the caller can still fail cleanly.
      skip(stored);
      ok_ = false;
      return;
    }
    get(data, len);
  }

private:
  bool get(void *p, unsigned len) {
    if (!ok_ || len == 0) return ok_;
    if (fread(p, 1, len, fp_) != len) { ok_ = false; return false; }
    return true;
  }
  bool get_u8(Bit8u &v) { return get(&v, 1); }
  bool get_u16(Bit16u &v) {
    Bit8u b[2];
    if (!get(b, 2)) return false;
    v = (Bit16u)(b[0] | (b[1] << 8));
    return true;
  }
  bool get_u32(Bit32u &v) {
    Bit8u b[4];
    if (!get(b, 4)) return false;
    v = (Bit32u) b[0] | ((Bit32u) b[1] << 8) |
        ((Bit32u) b[2] << 16) | ((Bit32u) b[3] << 24);
    return true;
  }
  bool get_u64(Bit64u &v) {
    Bit32u lo = 0, hi = 0;
    if (!get_u32(lo) || !get_u32(hi)) return false;
    v = (Bit64u) lo | ((Bit64u) hi << 32);
    return true;
  }
  void skip(unsigned len) {
    Bit8u tmp[256];
    while (len > 0 && ok_) {
      unsigned n = (len > sizeof(tmp)) ? sizeof(tmp) : len;
      if (fread(tmp, 1, n, fp_) != n) { ok_ = false; return; }
      len -= n;
    }
  }
  bool read_name_expect(const char *expected) {
    Bit16u len = 0;
    if (!get_u16(len)) return false;
    if (len >= 256) { skip(len); ok_ = false; return false; }
    char name[256];
    if (!get(name, len)) return false;
    name[len] = 0;
    if (strcmp(name, expected) != 0) { ok_ = false; return false; }
    return true;
  }
  bool field(Bit8u type, const char *name) {
    if (!ok_) return false;
    Bit8u stored = 0;
    if (!get_u8(stored)) return false;
    bool match = (stored == type);
    if (!read_name_expect(name)) match = false;
    if (!match) { skip_value(stored); ok_ = false; }
    return match && ok_;
  }
  void skip_value(Bit8u type) {
    switch (type) {
      case BX_SNAP_U8:
      case BX_SNAP_BOOL: { Bit8u v; get_u8(v); break; }
      case BX_SNAP_U16: { Bit16u v; get_u16(v); break; }
      case BX_SNAP_U32: { Bit32u v; get_u32(v); break; }
      case BX_SNAP_U64: { Bit64u v; get_u64(v); break; }
      case BX_SNAP_BYTES: {
        Bit32u len = 0;
        get_u32(len);
        skip(len);
        break;
      }
      default: ok_ = false; break;
    }
  }

  FILE *fp_;
  bool ok_;
};

bool bx_snapshot_supported()
{
  return bx_isa != NULL && bx_isa->snapshot_supported();
}

bool bx_snapshot_save(const char *path)
{
  if (path == NULL || path[0] == 0 || bx_isa == NULL || bx_machine == NULL ||
      !bx_isa->snapshot_supported()) {
    return false;
  }
  FILE *fp = fopen(path, "wb");
  if (fp == NULL) return false;

  bx_snapshot_writer_c w(fp);
  w.header();
  w.section("isa");
  bx_isa->snapshot_state(w);
  w.end_section();
  w.section("machine");
  bx_machine->snapshot_state(w);
  w.end_section();

  bool ok = w.ok();
  if (fclose(fp) != 0) ok = false;
  return ok;
}

bool bx_snapshot_load(const char *path)
{
  if (path == NULL || path[0] == 0 || bx_isa == NULL || bx_machine == NULL ||
      !bx_isa->snapshot_supported()) {
    return false;
  }
  FILE *fp = fopen(path, "rb");
  if (fp == NULL) return false;

  bx_snapshot_reader_c r(fp);
  bool ok = r.header();
  if (ok) ok = r.section("isa");
  if (ok) {
    bx_isa->snapshot_state(r);
    r.end_section();
    ok = r.ok();
  }
  if (ok) ok = r.section("machine");
  if (ok) {
    bx_machine->snapshot_state(r);
    r.end_section();
    ok = r.ok();
  }
  fclose(fp);
  if (!ok) return false;

  bx_isa->after_restore_state();
  bx_machine->after_restore_state();
  return true;
}
