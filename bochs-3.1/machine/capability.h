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
//  Platform capability interfaces.
//
//  Machines implement and register the services they provide; ISA
//  backends query by capability type instead of relying on ISA-named
//  methods in bx_machine_c:
//
//    bx_psci_capability_c          ARM SMC/HVC PSCI
//    bx_syscall_shim_capability_c  LinxISA ACRC syscall shim
//    bx_irq_controller_capability_c PLIC / GIC / CPUIC pending+diagnostics
//    bx_timer_capability_c         mtime/compare or generic-timer IRQ lines
//
//  A machine may implement several capabilities.  bx_machine_c::cap<C>()
//  returns NULL when the active machine does not provide one, which keeps
//  optional platform services optional.
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_CAPABILITY_H
#define BX_CAPABILITY_H

#include "config.h"

enum bx_capability_kind_t {
  BX_CAPABILITY_UNKNOWN = 0,
  BX_CAPABILITY_IRQ_CONTROLLER,
  BX_CAPABILITY_TIMER,
  BX_CAPABILITY_PSCI,
  BX_CAPABILITY_SYSCALL_SHIM
};

class bx_capability_c {
public:
  virtual ~bx_capability_c() {}
  virtual bx_capability_kind_t kind() const = 0;

  const char *id() const {
    switch (kind()) {
      case BX_CAPABILITY_IRQ_CONTROLLER: return "irq-controller";
      case BX_CAPABILITY_TIMER:          return "timer";
      case BX_CAPABILITY_PSCI:           return "psci";
      case BX_CAPABILITY_SYSCALL_SHIM:   return "syscall-shim";
      default:                           return "unknown";
    }
  }
};

// Interrupt controller: external pending lines, aggregated CPU IRQ
// pending, and the optional per-IRQ diagnostic dump used by ARM64.
class bx_irq_controller_capability_c : public bx_capability_c {
public:
  static bx_capability_kind_t capability_kind() {
    return BX_CAPABILITY_IRQ_CONTROLLER;
  }
  bx_capability_kind_t kind() const override { return capability_kind(); }

  // External interrupt controller context (PLIC context, CPUIC line, ...).
  virtual bool pending(unsigned ctx = 0) const {
    (void) ctx;
    return false;
  }
  // Aggregated CPU interrupt request (GIC IRQ/FIQ).
  virtual bool cpu_irq_pending() const { return false; }
  virtual void debug_irq(unsigned irq) const { (void) irq; }
};

// Platform timer: either a memory-mapped counter/compare pair (CLINT) or
// generic-timer interrupt lines driven by the ISA core (ARM64).
class bx_timer_capability_c : public bx_capability_c {
public:
  static bx_capability_kind_t capability_kind() { return BX_CAPABILITY_TIMER; }
  bx_capability_kind_t kind() const override { return capability_kind(); }

  virtual bool timer_read(Bit64u *now, Bit64u *compare) const {
    (void) now; (void) compare;
    return false;
  }
  virtual void timer_irq(unsigned timer, bool level) {
    (void) timer; (void) level;
  }
};

// PSCI over SMC/HVC.
class bx_psci_capability_c : public bx_capability_c {
public:
  static bx_capability_kind_t capability_kind() { return BX_CAPABILITY_PSCI; }
  bx_capability_kind_t kind() const override { return capability_kind(); }

  virtual bool call(Bit64u func, Bit64u a0, Bit64u a1,
                    Bit64u a2, Bit64u a3, Bit64u *ret) = 0;
};

// LinxISA ACRC syscall shim.
class bx_syscall_shim_capability_c : public bx_capability_c {
public:
  static bx_capability_kind_t capability_kind() {
    return BX_CAPABILITY_SYSCALL_SHIM;
  }
  bx_capability_kind_t kind() const override { return capability_kind(); }

  virtual bool invoke(unsigned nr, Bit64u a0, Bit64u a1, Bit64u a2,
                      Bit64u a3, Bit64u a4, Bit64u a5, Bit64u *ret) = 0;
};

#endif // BX_CAPABILITY_H
