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
//  System facade.
//
//  Coordinates the three collaborating strategies of a running machine:
//    - bx_isa_c      : instruction-set backend
//    - bx_machine_c  : platform / device model
//    - BX_MEM_C      : physical memory (owned by the existing core)
//
//  Call sites (main, pc_system) talk to this facade instead of reaching
//  for the global ISA/machine objects.  This keeps the new multi-ISA
//  architecture from spreading more globals through the code base.
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_SYSTEM_H
#define BX_SYSTEM_H

#include "config.h"

class bx_isa_c;
class bx_machine_c;

class bx_system_c {
public:
  bx_system_c();

  // Select and create the ISA backend and machine model.
  bool init(const char *arch, const char *machine_name);

  // Hard/soft reset.  The machine is only reset on hardware reset.
  void reset(unsigned type);

  void run();
  void run_trace(unsigned cpu);
  void stop();

  bx_isa_c *isa() const { return isa_; }
  bx_machine_c *machine() const { return machine_; }

private:
  bx_isa_c *isa_;
  bx_machine_c *machine_;
};

extern bx_system_c bx_system;

#endif // BX_SYSTEM_H
