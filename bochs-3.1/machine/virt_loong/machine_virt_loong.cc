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
//  Minimal LoongArch64 virt machine (pilot).
//
//  Memory map:
//    0x1FE001E0  UART (template base provides the THR window)
//    0x80000000  RAM  (aliased to Bochs physical RAM at offset 0)
//
//  The RAM/UART plumbing lives in bx_machine_simple_c; this class only
//  supplies addresses and the built-in LA64 firmware.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "memory/memory-bochs.h"
#include "machine/machine_simple.h"

#define LOG_THIS genlog->

#define LA_RAM_BASE  BX_CONST64(0x80000000)
#define LA_UART_BASE BX_CONST64(0x1FE001E0)

static Bit32u la_m_enc_lu12i(unsigned rd, Bit32u imm20)
{
  return 0x14000000u | (imm20 << 5) | rd;
}

static Bit32u la_m_enc_ori(unsigned rd, unsigned rj, Bit32u imm12)
{
  return 0x03800000u | (imm12 << 10) | (rj << 5) | rd;
}

static Bit32u la_m_enc_addi_d(unsigned rd, unsigned rj, Bit32s imm12)
{
  return 0x02C00000u | (((Bit32u) imm12 & 0xFFF) << 10) | (rj << 5) | rd;
}

static Bit32u la_m_enc_st_b(unsigned rd, unsigned rj, Bit32s imm12)
{
  return 0x29000000u | (((Bit32u) imm12 & 0xFFF) << 10) | (rj << 5) | rd;
}

static Bit32u la_m_enc_b(Bit32s byte_offset)
{
  // B splits the 26-bit word offset: offs[15:0] in bits 25:10 and
  // offs[25:16] in bits 9:0.
  Bit32u offs = ((Bit32u)(byte_offset >> 2)) & 0x03FFFFFF;
  return 0x50000000u | ((offs & 0xFFFF) << 10) | ((offs >> 16) & 0x3FF);
}

class bx_machine_virt_loong_c : public bx_machine_simple_c {
public:
  bx_machine_virt_loong_c() {}

protected:
  Bit64u ram_base() const { return LA_RAM_BASE; }
  Bit64u uart_base() const { return LA_UART_BASE; }
  const char *machine_name() const { return "virt_loong"; }
  const char *debug_extra_devices() const {
    return "  (self-test machine: RAM + 16550 UART only)\n";
  }

  void build_firmware(Bit8u *ram, int &n);

private:
  static void emit32(Bit8u *ram, int &n, Bit32u insn) {
    ram[n++] = (Bit8u)(insn);
    ram[n++] = (Bit8u)(insn >> 8);
    ram[n++] = (Bit8u)(insn >> 16);
    ram[n++] = (Bit8u)(insn >> 24);
  }
};

void bx_machine_virt_loong_c::build_firmware(Bit8u *ram, int &n)
{
  // r1 = 0x1FE001E0 (UART base)
  emit32(ram, n, la_m_enc_lu12i(1, 0x1FE00));
  emit32(ram, n, la_m_enc_ori(1, 1, 0x1E0));

  // unconditional branch over one dummy instruction (tests B)
  emit32(ram, n, la_m_enc_b(8));                 // b +8
  emit32(ram, n, la_m_enc_addi_d(3, 0, 0xDE));   // skipped

  const char *msg = "Bochs LoongArch64 self-test OK (LA64 subset)\n";
  for (const char *s = msg; *s; s++) {
    emit32(ram, n, la_m_enc_addi_d(2, 0, (Bit32s)(unsigned char) *s)); // r2 = ch
    emit32(ram, n, la_m_enc_st_b(2, 1, 0));                           // st.b r2, r1, 0
  }
  emit32(ram, n, 0x002B0000); // syscall 0
}

bx_machine_c *bx_machine_virt_loong_create(void)
{
  return new bx_machine_virt_loong_c();
}
