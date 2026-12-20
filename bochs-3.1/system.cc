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
//  System facade implementation.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "system.h"
#include "cpu/isa.h"
#include "machine/machine.h"

bx_system_c bx_system;

bx_system_c::bx_system_c(): isa_(NULL), machine_(NULL)
{
}

bool bx_system_c::init(const char *arch, const char *machine_name)
{
  // Machine first: the ISA core receives it by dependency injection.
  if (!bx_machine_init(machine_name)) return false;
  machine_ = bx_machine;

  if (!bx_isa_init(arch, machine_)) return false;
  isa_ = bx_isa;

  // Let the backend translate its configuration into CPU count / APIC
  // policy before bx_init_hardware() creates the CPU objects.
  isa_->configure();
  return true;
}

void bx_system_c::reset(unsigned type)
{
  if (isa_ != NULL) {
    isa_->reset(type);
  }
  if ((type == BX_RESET_HARDWARE) && (machine_ != NULL)) {
    machine_->reset(type);
  }
}

void bx_system_c::run()
{
  if (isa_ != NULL) isa_->run();
}

void bx_system_c::run_trace(unsigned cpu)
{
  if (isa_ != NULL) isa_->run_trace(cpu);
}

void bx_system_c::stop()
{
  if (isa_ != NULL) isa_->request_stop();
}
