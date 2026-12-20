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
//  LoongArch64 Linux machine (QEMU virt compatible low memory layout).
//
//  Memory map:
//    0x00000000  RAM (low 256 MB window used by the Linux kernel)
//    0x1fe001e0  16550 UART (ns16550a, 100 MHz)
//
//  The kernel is loaded from an ELF image (vmlinux) and enters at its
//  physical entry point; a0 = 0 (not EFI), a1 = boot command line,
//  a2 = 0.  The kernel image itself contains the DTB and initramfs.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "memory/memory-bochs.h"
#include "machine/machine_simple.h"

#define LOG_THIS genlog->

#define LA_LINUX_RAM_BASE   BX_CONST64(0x0000000000000000)
#define LA_LINUX_UART_BASE  BX_CONST64(0x000000001fe001e0)

class bx_machine_virt_loong_linux_c : public bx_machine_simple_c,
                                      public bx_irq_controller_capability_c {
public:
  bx_machine_virt_loong_linux_c(): uart_irq_level(false) {
    register_capability(static_cast<bx_irq_controller_capability_c *>(this));
  }

  const char *name() const { return "virt_loong_linux"; }

  // The 16550 IRQ is wired to CPU interrupt line 2 (see bochs.dts:
  // interrupt-parent = <&cpuic>; interrupts = <2>).  The LoongArch ISA
  // polls this level and mirrors it into ESTAT.IS[2].
  void uart_set_irq(bool level) {
    uart_irq_level = level;
    debug_irq_record("uart", 2, 0, level);
  }
  bool pending(unsigned line) const override {
    return (line == 2) ? uart_irq_level : false;
  }

protected:
  Bit64u ram_base() const { return LA_LINUX_RAM_BASE; }
  Bit64u uart_base() const { return LA_LINUX_UART_BASE; }
  const char *machine_name() const { return "virt_loong_linux"; }
  const char *debug_extra_devices() const {
    return "  UART   : ns16550a, CPU IRQ 2\n";
  }

  bool uart_irq_level;

  void build_firmware(Bit8u *ram, int &n) {
    (void) ram;
    n = 0;
    BX_ERROR(("virt_loong_linux requires firmware: file=..., format=elf"));
  }

  Bit64u normalize_addr(Bit64u addr) const {
    // LoongArch DMW windows encode the virtual segment in bits 63:48
    // (0x8000/0x9000/0xa000); the physical address is the low 48 bits.
    return addr & BX_CONST64(0x0000FFFFFFFFFFFF);
  }
};

bx_machine_c *bx_machine_virt_loong_linux_create(void)
{
  return new bx_machine_virt_loong_linux_c();
}
