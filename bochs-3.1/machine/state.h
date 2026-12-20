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
//  Generic object-graph state visitor (P3 snapshots).
//
//  State owners (ISA core, machine, devices) expose one snapshot_state()
//  method.  The same field walk is used with a writer or a reader, so save
//  and load cannot drift apart.
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_STATE_H
#define BX_STATE_H

#include "config.h"

class bx_state_visitor_c {
public:
  virtual ~bx_state_visitor_c() {}
  virtual bool loading() const = 0;
  virtual bool ok() const = 0;
  virtual void visit_u8(const char *name, Bit8u &v) = 0;
  virtual void visit_u16(const char *name, Bit16u &v) = 0;
  virtual void visit_u32(const char *name, Bit32u &v) = 0;
  virtual void visit_u64(const char *name, Bit64u &v) = 0;
  virtual void visit_flag(const char *name, bool &v) = 0;
  virtual void visit_bytes(const char *name, void *data, unsigned len) = 0;
};

#endif // BX_STATE_H
