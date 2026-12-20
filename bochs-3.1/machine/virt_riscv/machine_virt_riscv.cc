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
//  Minimal RISC-V virt machine.
//
//  Memory map:
//    0x02000000  CLINT   (msip / mtimecmp / mtime)
//    0x0C000000  PLIC    (priority/enable/threshold/claim, register file)
//    0x10000000  UART    (template base provides the THR window)
//     0x10002000  virtio-mmio block
//     0x10003000  virtio-mmio rng (entropy source for the guest)
//    0x80000000  RAM     (aliased to Bochs physical RAM at offset 0)
//
//  The RAM/UART plumbing lives in bx_machine_simple_c; this class only
//  supplies addresses, the built-in firmware and the CLINT/virtio MMIO hooks.
//
/////////////////////////////////////////////////////////////////////////

#if defined(_MSC_VER) && !defined(_CRT_RAND_S)
#define _CRT_RAND_S
#endif
#include "bochs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <time.h>
#include "memory/memory-bochs.h"
#include "pc_system.h"
#include "gui/siminterface.h"
#include "machine/machine_simple.h"
#include "machine/virtio_mmio.h"
#include "machine/virt_devices.h"

#define LOG_THIS genlog->

#define RV_RAM_BASE   BX_CONST64(0x80000000)
#define RV_UART_BASE  BX_CONST64(0x10000000)
#define RV_CLINT_BASE BX_CONST64(0x02000000)
#define RV_PLIC_BASE  BX_CONST64(0x0C000000)
#define RV_TEST_BASE  BX_CONST64(0x00100000)
#define RV_TEST_IRQ   1
#define RV_VIRTIO_BASE BX_CONST64(0x10002000)
#define RV_VIRTIO_SIZE 0x1000u
#define RV_VIRTIO_IRQ  2
#define RV_RNG_BASE    BX_CONST64(0x10003000)
#define RV_RNG_IRQ     3
#define RV_RTC_BASE    BX_CONST64(0x00101000)
#define RV_RTC_IRQ     11
// Idle (WFI) time credit.  Active guest time advances with retired
// instructions (1 tick each); at ~30 MIPS that is ~30 ticks/us of wall time.
// Credit the same rate while the host sleeps so timers and timeouts behave
// consistently between active and idle periods.
#define RV_MTIME_TICKS_PER_USEC 30u
#define RV_UART_IRQ    10   // QEMU virt: UART0 -> PLIC IRQ 10
// Guest-visible timebase.  mtime advances at RV_MTIME_TICKS_PER_USEC from
// host wall time, so guest seconds are (ticks/us * 1e6) / timebase of wall.
#define RV_TIMEBASE_FREQ 100000000u

static Bit32u rv_m_enc_u(unsigned opcode, unsigned rd, Bit32u imm20)
{
  return (imm20 << 12) | (rd << 7) | opcode;
}

static Bit32u rv_m_enc_i(unsigned opcode, unsigned rd, unsigned f3, unsigned rs1, Bit32s imm)
{
  return (((Bit32u) imm & 0xFFF) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | opcode;
}

static Bit32u rv_m_enc_s(unsigned opcode, unsigned f3, unsigned rs1, unsigned rs2, Bit32s imm)
{
  Bit32u u = (Bit32u) imm;
  return (((u >> 5) & 0x7F) << 25) | (rs2 << 20) | (rs1 << 15) |
         (f3 << 12) | ((u & 0x1F) << 7) | opcode;
}

static Bit32u rv_m_enc_b(unsigned opcode, unsigned f3, unsigned rs1, unsigned rs2, Bit32s imm)
{
  Bit32u u = (Bit32u) imm;
  return (((u >> 12) & 1) << 31) | (((u >> 5) & 0x3F) << 25) | (rs2 << 20) |
         (rs1 << 15) | (f3 << 12) | (((u >> 1) & 0xF) << 8) | (((u >> 11) & 1) << 7) | opcode;
}

static Bit32u rv_m_enc_r(unsigned opcode, unsigned rd, unsigned f3, unsigned rs1, unsigned rs2, unsigned f7)
{
  return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | opcode;
}

static Bit32u rv_m_enc_amo(unsigned funct5, unsigned rd, unsigned f3, unsigned rs1, unsigned rs2)
{
  return (funct5 << 27) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | 0x2F;
}

// Adapts one PLIC source line to the generic bx_irq_sink_c interface, so
// devices only see a single line and stay independent of the controller.
class bx_plic_line_sink_c : public bx_irq_sink_c {
public:
  bx_plic_line_sink_c(bx_plic_c *plic, unsigned line)
    : plic_(plic), line_(line) {}
  void set_irq_level(bool level) override { plic_->set_level(line_, level); }
private:
  bx_plic_c *plic_;
  unsigned line_;
};

class bx_machine_virt_riscv_c : public bx_machine_simple_c,
                                public bx_irq_sink_c,
                                public bx_timer_capability_c,
                                public bx_irq_controller_capability_c {
public:
  bx_machine_virt_riscv_c()
    : plic(this), rtc_irq(&plic, RV_RTC_IRQ), rtc(&rtc_irq),
      rng_irq(&plic, RV_RNG_IRQ),
      rng(this, &rng_irq, "virtio-mmio rng", RV_RNG_BASE),
      vio_blk(NULL), test_irq(0) {
    vio_blk = new bx_virtio_mmio_blk_c(this, this, &vio_disk,
                                       "virtio-mmio blk", RV_VIRTIO_BASE);
    register_capability(static_cast<bx_timer_capability_c *>(this));
    register_capability(static_cast<bx_irq_controller_capability_c *>(this));
  }
  ~bx_machine_virt_riscv_c() {
    delete vio_blk;
  }

  // bx_irq_sink_c: the reusable virtio device does not know PLIC details.
  void set_irq_level(bool level) override {
    plic.set_level(RV_VIRTIO_IRQ, level);
  }

  void init_devices() override {
    mmio_bus().add("plic", &plic, RV_PLIC_BASE, bx_plic_c::PLIC_SIZE);
    mmio_bus().add("clint", &clint, RV_CLINT_BASE, bx_clint_c::CLINT_SIZE);
    mmio_bus().add("rtc", &rtc, RV_RTC_BASE,
                   bx_goldfish_rtc_c::RTC_SIZE, RV_RTC_IRQ);
    mmio_bus().add("virtio-rng", &rng, RV_RNG_BASE,
                   bx_virtio_mmio_rng_c::MMIO_SIZE, RV_RNG_IRQ);
    mmio_bus().add("virtio-blk", vio_blk, RV_VIRTIO_BASE,
                   RV_VIRTIO_SIZE, RV_VIRTIO_IRQ);
  }

  void init(BX_MEM_C *mem) {
    bx_machine_simple_c::init(mem);
    const char *path = SIM->get_param_string("platform.virtio_blk")->getptr();
    if (path != NULL && path[0] != 0) {
      if (vio_disk.storage_open(path, true)) {
        vio_blk->device_reset();
        BX_INFO(("%s: virtio-blk '%s' (%llu sectors)",
                 machine_name(), path,
                 (unsigned long long) vio_blk->capacity_sectors()));
      } else {
        BX_ERROR(("%s: cannot open virtio_blk image '%s'",
                  machine_name(), path));
      }
    }
    vio_blk->device_reset();
  }

  // bx_timer_capability_c: CLINT mtime / mtimecmp.
  bool timer_read(Bit64u *mtime, Bit64u *cmp) const override {
    *mtime = clint.mtime_now();
    *cmp = clint.mtimecmp();
    return true;
  }

  // bx_irq_controller_capability_c: PLIC context 1 is the S-mode context
  // of hart 0 (as on QEMU virt).
  bool pending(unsigned ctx) const override {
    return plic.best(ctx) != 0;
  }

  void uart_set_irq(bool level) {
    plic.set_level(RV_UART_IRQ, level);
  }

  void cpu_idle() {
    Bit64u t0 = bx_get_realtime64_usec();
    gui_poll();
    msleep(5);
    Bit64u dt = bx_get_realtime64_usec() - t0;
    clint.add_idle_ticks(dt * RV_MTIME_TICKS_PER_USEC);
  }

  void reset(unsigned type) {
    test_irq = 0;
    plic.device_reset();
    clint.device_reset();
    rtc.device_reset();
    rng.device_reset();
    vio_blk->device_reset();
    bx_machine_simple_c::reset(type);
  }

  void snapshot_state(bx_state_visitor_c &v) override {
    bx_machine_simple_c::snapshot_state(v);
    v.visit_u8("test_irq", test_irq);
  }

protected:
  Bit64u ram_base() const { return RV_RAM_BASE; }
  Bit64u uart_base() const { return RV_UART_BASE; }
  const char *machine_name() const { return "virt_riscv"; }
  const char *debug_extra_devices() const {
    return "  CLINT  : 0x02000000 (msip/mtime/mtimecmp)\n"
           "  PLIC   : 0x0C000000 (32 sources, ctx0=M ctx1=S)\n"
           "  RTC    : 0x00101000 (goldfish, PLIC IRQ 11)\n"
           "  VIRTIO : 0x10002000 (blk, PLIC IRQ 2)\n"
           "  RNG    : 0x10003000 (virtio-rng, PLIC IRQ 3)\n"
           "  SYSCON : 0x00100000 (test/poweroff/reboot)\n";
  }

  bool generate_dtb();

  bool read_extra(Bit64u addr, Bit8u *v);
  bool write_extra(Bit64u addr, Bit8u v);

  void build_firmware(Bit8u *ram, int &n);

private:
  // Platform devices, all reachable through the generic MMIO bus.
  bx_plic_c plic;
  bx_clint_c clint;
  bx_plic_line_sink_c rtc_irq;
  bx_goldfish_rtc_c rtc;
  bx_plic_line_sink_c rng_irq;
  bx_virtio_mmio_rng_c rng;

  // Reusable virtio-mmio block device (shared with virt_arm).
  bx_file_storage_c vio_disk;
  bx_virtio_mmio_blk_c *vio_blk;

  Bit8u test_irq;

  bool debug_dump_device(const char *name, char *buf, unsigned size) const;

  static void emit32(Bit8u *ram, int &n, Bit32u insn) {
    ram[n++] = (Bit8u)(insn);
    ram[n++] = (Bit8u)(insn >> 8);
    ram[n++] = (Bit8u)(insn >> 16);
    ram[n++] = (Bit8u)(insn >> 24);
  }

  static void write_pte(Bit8u *table, unsigned index, Bit64u pte) {
    Bit8u *p = table + index * 8;
    for (unsigned i = 0; i < 8; i++) p[i] = (Bit8u)(pte >> (8 * i));
  }

  static void emit_str(Bit8u *code, int &n, unsigned uart_reg, const char *msg) {
    for (const char *p = msg; *p; p++) {
      emit32(code, n, rv_m_enc_i(0x13, 29, 0, 0, (Bit32s)(unsigned char) *p)); // addi x29,x0,ch
      emit32(code, n, rv_m_enc_s(0x23, 0, uart_reg, 29, 0));                   // sb x29,0(uart)
    }
  }
};

bool bx_machine_virt_riscv_c::debug_dump_device(const char *name, char *buf,
                                                unsigned size) const
{
  if (name == NULL || buf == NULL || size == 0) return false;

  if (!strcmp(name, "plic")) {
    plic.debug_dump(buf, size);
    return true;
  }
  if (!strcmp(name, "clint")) {
    clint.debug_dump(buf, size);
    return true;
  }
  if (!strcmp(name, "rtc")) {
    rtc.debug_dump(buf, size);
    return true;
  }
  if (!strcmp(name, "virtio")) {
    unsigned n = 0;
    vio_blk->debug_dump(buf, size);
    n = (unsigned) strlen(buf);
    rng.debug_dump(buf + n, (n < size) ? size - n : 0);
    return true;
  }
  return false;
}

bool bx_machine_virt_riscv_c::read_extra(Bit64u addr, Bit8u *v)
{
  // Legacy syscon doorbell for the built-in self-test.  All other platform
  // devices (PLIC/CLINT/RTC/virtio) live on the generic MMIO bus.
  if (addr >= RV_TEST_BASE && addr < RV_TEST_BASE + 0x1000) {
    Bit32u off = (Bit32u)(addr - RV_TEST_BASE);
    *v = (off == 0) ? test_irq : 0;
    return true;
  }
  return false;
}

bool bx_machine_virt_riscv_c::write_extra(Bit64u addr, Bit8u v)
{
  if (addr >= RV_TEST_BASE && addr < RV_TEST_BASE + 0x1000) {
    Bit32u off = (Bit32u)(addr - RV_TEST_BASE);
    if (off == 0) {
      // sifive,test0-style syscon used by OpenSBI's syscon-poweroff/reboot.
      if (v == 0x55 || v == 0x77) {
        bx_pc_system.kill_bochs_request = 1;
        return true;
      }
      test_irq = v & 1;
      plic.set_level(RV_TEST_IRQ, test_irq != 0);
    }
    return true;
  }
  return false;
}

void bx_machine_virt_riscv_c::build_firmware(Bit8u *ram, int &n)
{
  UNUSED(ram);
  clint.set_mtimecmp(0);
  clint.set_msip(false);

  // ---- page tables (physical, 4KB pages) ------------------------------
  // root @0x80010000, l1 @0x80011000, l0 @0x80012000
  //   root[1] : VA 0x40000000-0x7FFFFFFF -> PA 0x80000000 (1GB leaf, code)
  //   root[0] : -> l1 ; l1[0x180] -> l0 ; l0[0] -> PA 0x10000000 (UART)
  Bit8u *root = BX_MEM(0)->get_vector(0x10000);
  Bit8u *l1   = BX_MEM(0)->get_vector(0x11000);
  Bit8u *l0   = BX_MEM(0)->get_vector(0x12000);
  memset(root, 0, 4096);
  memset(l1, 0, 4096);
  memset(l0, 0, 4096);
  write_pte(root, 1,     BX_CONST64(0x200000CF)); // 1GB leaf: PA 0x80000000
  write_pte(root, 0,     BX_CONST64(0x20004401)); // -> l1 @0x80011000
  write_pte(l1,   0x180, BX_CONST64(0x20004801)); // -> l0 @0x80012000
  write_pte(l0,   0,     BX_CONST64(0x040000C7)); // 4KB leaf: PA 0x10000000 (UART)

  // ---- M-mode main @ PA 0x80000000 -----------------------------------
  Bit8u *code_m = BX_MEM(0)->get_vector(0);
  int m = 0;

  // A-extension test: x1 = 0x80001000
  emit32(code_m, m, rv_m_enc_i(0x13, 1, 0, 0, 1));      // addi x1,x0,1
  emit32(code_m, m, rv_m_enc_i(0x13, 1, 1, 1, 31));     // slli x1,x1,31
  emit32(code_m, m, rv_m_enc_u(0x37, 2, 1));            // lui x2,0x1
  emit32(code_m, m, rv_m_enc_r(0x33, 1, 0, 1, 2, 0));   // add x1,x1,x2
  emit32(code_m, m, rv_m_enc_i(0x13, 2, 0, 0, 5));      // addi x2,x0,5
  emit32(code_m, m, rv_m_enc_amo(0x00, 3, 3, 1, 2));    // amoadd.d x3,x2,(x1)
  emit32(code_m, m, rv_m_enc_i(0x03, 4, 3, 1, 0));      // ld x4,0(x1)
  emit32(code_m, m, rv_m_enc_amo(0x02, 5, 3, 1, 0));    // lr.d x5,(x1)
  emit32(code_m, m, rv_m_enc_amo(0x03, 6, 3, 1, 2));    // sc.d x6,x2,(x1)
  emit32(code_m, m, rv_m_enc_u(0x37, 30, 0x10000));     // lui x30,0x10000 (UART)
  emit_str(code_m, m, 30, "A-OK\n");

  // ---- CLINT timer interrupt test ------------------------------------
  emit32(code_m, m, rv_m_enc_i(0x13, 31, 0, 0, 0));     // addi x31,x0,0 (wait flag)
  // mtvec = 0x80000200
  emit32(code_m, m, rv_m_enc_i(0x13, 1, 0, 0, 1));      // addi x1,x0,1
  emit32(code_m, m, rv_m_enc_i(0x13, 1, 1, 1, 31));     // slli x1,x1,31
  emit32(code_m, m, rv_m_enc_i(0x13, 1, 0, 1, 0x200));  // addi x1,x1,0x200
  emit32(code_m, m, rv_m_enc_i(0x73, 0, 1, 1, 0x305));  // csrw mtvec,x1
  // mtimecmp = mtime + 100
  emit32(code_m, m, rv_m_enc_u(0x37, 1, 0x0200C));      // lui x1,0x0200C
  emit32(code_m, m, rv_m_enc_i(0x13, 1, 0, 1, -8));     // addi x1,x1,-8 -> 0x0200BFF8
  emit32(code_m, m, rv_m_enc_i(0x03, 2, 3, 1, 0));      // ld x2,0(x1) (mtime)
  emit32(code_m, m, rv_m_enc_i(0x13, 2, 0, 2, 100));    // addi x2,x2,100
  emit32(code_m, m, rv_m_enc_u(0x37, 1, 0x02004));      // lui x1,0x02004
  emit32(code_m, m, rv_m_enc_s(0x23, 3, 1, 2, 0));      // sd x2,0(x1) (mtimecmp)
  emit32(code_m, m, rv_m_enc_i(0x13, 1, 0, 0, 0x80));   // addi x1,x0,0x80 (MTIE)
  emit32(code_m, m, rv_m_enc_i(0x73, 0, 1, 1, 0x304));  // csrw mie,x1
  emit32(code_m, m, rv_m_enc_i(0x13, 1, 0, 0, 8));      // addi x1,x0,8 (MIE)
  emit32(code_m, m, rv_m_enc_i(0x73, 0, 2, 1, 0x300));  // csrs mstatus,x1
  // wait until the timer handler sets x31 = 1
  emit32(code_m, m, rv_m_enc_b(0x63, 0, 31, 0, 0));     // beq x31,x0,0
  emit32(code_m, m, rv_m_enc_i(0x73, 0, 1, 0, 0x300));  // csrw mstatus,x0

  // ---- Sv39 + exception delegation setup -----------------------------
  emit32(code_m, m, rv_m_enc_i(0x13, 5, 0, 0, 8));      // addi x5,x0,8
  emit32(code_m, m, rv_m_enc_i(0x13, 5, 1, 5, 60));     // slli x5,x5,60
  emit32(code_m, m, rv_m_enc_u(0x37, 6, 0x80));         // lui x6,0x80
  emit32(code_m, m, rv_m_enc_i(0x13, 6, 0, 6, 0x10));   // addi x6,x6,0x10
  emit32(code_m, m, rv_m_enc_r(0x33, 5, 6, 5, 6, 0));   // or x5,x5,x6
  emit32(code_m, m, rv_m_enc_i(0x73, 0, 1, 5, 0x180));  // csrw satp,x5
  emit32(code_m, m, rv_m_enc_i(0x13, 6, 0, 0, 0x200));  // addi x6,x0,0x200 (delegate ECALL_S)
  emit32(code_m, m, rv_m_enc_i(0x73, 0, 1, 6, 0x302));  // csrw medeleg,x6
  emit32(code_m, m, rv_m_enc_u(0x37, 6, 0x40004));      // lui x6,0x40004
  emit32(code_m, m, rv_m_enc_i(0x13, 6, 0, 6, 0x200));  // addi x6,x6,0x200 (stvec)
  emit32(code_m, m, rv_m_enc_i(0x73, 0, 1, 6, 0x105));  // csrw stvec,x6
  emit32(code_m, m, rv_m_enc_u(0x37, 6, 0x40004));      // lui x6,0x40004 (mepc)
  emit32(code_m, m, rv_m_enc_i(0x73, 0, 1, 6, 0x341));  // csrw mepc,x6
  emit32(code_m, m, rv_m_enc_u(0x37, 6, 1));            // lui x6,1
  emit32(code_m, m, rv_m_enc_i(0x13, 6, 0, 6, -0x780)); // addi x6,x6,-0x780 (0x880)
  emit32(code_m, m, rv_m_enc_i(0x73, 0, 1, 6, 0x300));  // csrw mstatus,x6
  emit32(code_m, m, 0x30200073);                        // mret

  // ---- M-mode timer handler @ PA 0x80000200 --------------------------
  Bit8u *code_h = BX_MEM(0)->get_vector(0x200);
  int h = 0;
  emit32(code_h, h, rv_m_enc_u(0x37, 30, 0x10000));     // lui x30,0x10000
  emit_str(code_h, h, 30, "TIMER OK\n");
  emit32(code_h, h, rv_m_enc_i(0x13, 31, 0, 0, 1));     // addi x31,x0,1
  emit32(code_h, h, rv_m_enc_i(0x73, 0, 1, 0, 0x304));  // csrw mie,x0
  emit32(code_h, h, 0x30200073);                        // mret

  // ---- S-mode payload @ PA 0x80004000 (VA 0x40004000) ----------------
  Bit8u *code_s = BX_MEM(0)->get_vector(0x4000);
  int s = 0;
  emit32(code_s, s, rv_m_enc_u(0x37, 1, 0x30000));      // lui x1,0x30000 (UART VA)
  emit_str(code_s, s, 1, "Bochs RISC-V64 Sv39 MMU self-test OK\n");
  emit32(code_s, s, 0x00000073);                        // ecall (delegated to S)

  // ---- S-mode ECALL handler @ PA 0x80004200 (VA 0x40004200) ----------
  Bit8u *code_sh = BX_MEM(0)->get_vector(0x4200);
  int sh = 0;
  emit32(code_sh, sh, rv_m_enc_u(0x37, 1, 0x30000));    // lui x1,0x30000
  emit_str(code_sh, sh, 1, "delegated ECALL OK\n");
  emit32(code_sh, sh, rv_m_enc_i(0x73, 0, 1, 0, 0x105)); // csrw stvec,x0
  emit32(code_sh, sh, 0x00000073);                      // ecall -> stvec=0 halts

  n = 0x4000 + s;
}

namespace {

static void fdt_be32(Bit8u *p, Bit32u v)
{
  p[0] = (Bit8u)(v >> 24);
  p[1] = (Bit8u)(v >> 16);
  p[2] = (Bit8u)(v >> 8);
  p[3] = (Bit8u) v;
}

struct fdt_builder {
  Bit8u st[4096];
  unsigned slen;
  Bit8u str[1024];
  unsigned strl;

  fdt_builder(): slen(0), strl(0) {}

  void pad() { while (slen & 3) st[slen++] = 0; }

  unsigned stroff(const char *s) {
    unsigned o = strl;
    while (*s) str[strl++] = (Bit8u) *s++;
    str[strl++] = 0;
    return o;
  }

  void begin(const char *name) {
    fdt_be32(st + slen, 1); slen += 4;
    while (*name) st[slen++] = (Bit8u) *name++;
    st[slen++] = 0;
    pad();
  }

  void end() { fdt_be32(st + slen, 2); slen += 4; }

  void prop(const char *name, const void *data, unsigned len) {
    fdt_be32(st + slen, 3); slen += 4;
    fdt_be32(st + slen, len); slen += 4;
    fdt_be32(st + slen, stroff(name)); slen += 4;
    if (len) memcpy(st + slen, data, len);
    slen += len;
    pad();
  }

  void prop_u32(const char *name, Bit32u v) {
    Bit8u b[4];
    fdt_be32(b, v);
    prop(name, b, 4);
  }

  void prop_str(const char *name, const char *s) {
    prop(name, s, (unsigned) strlen(s) + 1);
  }

  void prop_cells(const char *name, const Bit32u *cells, unsigned n) {
    Bit8u b[64];
    if (n > sizeof(b) / 4) n = sizeof(b) / 4;
    for (unsigned i = 0; i < n; i++) fdt_be32(b + i * 4, cells[i]);
    prop(name, b, n * 4);
  }

  unsigned build(Bit8u *out) {
    unsigned off_struct = 40 + 16;
    unsigned off_strings = off_struct + slen;
    unsigned total = off_strings + strl;

    memset(out, 0, total);
    fdt_be32(out + 0,  0xD00DFEED);
    fdt_be32(out + 4,  total);
    fdt_be32(out + 8,  off_struct);
    fdt_be32(out + 12, off_strings);
    fdt_be32(out + 16, 40);   // off_mem_rsvmap
    fdt_be32(out + 20, 17);   // version
    fdt_be32(out + 24, 16);   // last_comp_version
    fdt_be32(out + 28, 0);    // boot_cpuid_phys
    fdt_be32(out + 32, strl);
    fdt_be32(out + 36, slen);
    memcpy(out + off_struct, st, slen);
    memcpy(out + off_strings, str, strl);
    return total;
  }
};

} // anonymous namespace

bool bx_machine_virt_riscv_c::generate_dtb()
{
  fdt_builder b;
  char node[48];

  // Address/size/IRQ come from the device bus; constants are only fallbacks
  // for bring-up configurations where a device is not assembled.
  Bit64u plic_base = RV_PLIC_BASE, plic_size = bx_plic_c::PLIC_SIZE;
  Bit64u clint_base = RV_CLINT_BASE, clint_size = bx_clint_c::CLINT_SIZE;
  Bit64u rtc_base = RV_RTC_BASE, rtc_size = bx_goldfish_rtc_c::RTC_SIZE;
  Bit64u rng_base = RV_RNG_BASE, rng_size = bx_virtio_mmio_rng_c::MMIO_SIZE;
  Bit64u blk_base = RV_VIRTIO_BASE, blk_size = RV_VIRTIO_SIZE;
  int rtc_irq = RV_RTC_IRQ, rng_irq = RV_RNG_IRQ, blk_irq = RV_VIRTIO_IRQ;
  mmio_bus().find("plic", &plic_base, &plic_size, NULL);
  mmio_bus().find("clint", &clint_base, &clint_size, NULL);
  mmio_bus().find("rtc", &rtc_base, &rtc_size, &rtc_irq);
  mmio_bus().find("virtio-rng", &rng_base, &rng_size, &rng_irq);
  mmio_bus().find("virtio-blk", &blk_base, &blk_size, &blk_irq);

  b.begin("");
  b.prop_u32("#address-cells", 2);
  b.prop_u32("#size-cells", 2);
  b.prop_str("compatible", "riscv-virt");
  b.prop_str("model", "bochs,virt-riscv");

  b.begin("memory@80000000");
  b.prop_str("device_type", "memory");
  {
    Bit32u r[4] = { 0, 0x80000000u, 0, (Bit32u) ram_size };
    b.prop_cells("reg", r, 4);
  }
  b.end();

  b.begin("cpus");
  b.prop_u32("#address-cells", 1);
  b.prop_u32("#size-cells", 0);
  // mtime counts Bochs instruction ticks (not wall time), so the effective
  // "CPU speed" seen by the guest is the interpreter's IPS.  Declaring a
  // high timebase makes guest time advance slowly relative to executed
  // instructions, which gives time-based kernel/systemd timeouts enough
  // instruction budget on a software interpreter.
  b.prop_u32("timebase-frequency", RV_TIMEBASE_FREQ);
  b.begin("cpu@0");
  b.prop_str("device_type", "cpu");
  b.prop_u32("reg", 0);
  b.prop_str("status", "okay");
  b.prop_str("compatible", "riscv");
  b.prop_str("riscv,isa", "rv64imafdc");
  b.prop_str("mmu-type", "riscv,sv39");
  b.begin("interrupt-controller");
  b.prop_u32("#interrupt-cells", 1);
  b.prop_str("compatible", "riscv,cpu-intc");
  b.prop("interrupt-controller", NULL, 0);
  b.prop_u32("phandle", 1);
  b.end();
  b.end();
  b.end();

  b.begin("chosen");
  {
    const char *args = SIM->get_param_string("platform.bootargs")->getptr();
    if (args == NULL || args[0] == 0) args = "console=ttyS0";
    b.prop_str("bootargs", args);
    BX_INFO(("%s: chosen bootargs '%s'", machine_name(), args));
  }
  b.prop_str("stdout-path", "/soc/serial@10000000");
  if (initrd_addr != 0 && initrd_size != 0) {
    Bit32u start[2] = { (Bit32u)(initrd_addr >> 32), (Bit32u) initrd_addr };
    Bit32u end[2]   = { (Bit32u)((initrd_addr + initrd_size) >> 32),
                        (Bit32u)(initrd_addr + initrd_size) };
    b.prop_cells("linux,initrd-start", start, 2);
    b.prop_cells("linux,initrd-end", end, 2);
  }
  b.end();

  b.begin("soc");
  b.prop_u32("#address-cells", 2);
  b.prop_u32("#size-cells", 2);
  b.prop_str("compatible", "simple-bus");
  b.prop("ranges", NULL, 0);
  b.begin("serial@10000000");
  b.prop_str("compatible", "ns16550a");
  {
    Bit32u r[4] = { 0, 0x10000000u, 0, 0x100 };
    b.prop_cells("reg", r, 4);
  }
  b.prop_u32("clock-frequency", 10000000);
  {
    Bit32u ie[2] = { 2, RV_UART_IRQ };
    b.prop_cells("interrupts-extended", ie, 2);
  }
  b.end();
  snprintf(node, sizeof(node), "clint@%llx", (unsigned long long) clint_base);
  b.begin(node);
  b.prop_str("compatible", "riscv,clint0");
  {
    Bit32u r[4] = { (Bit32u)(clint_base >> 32), (Bit32u) clint_base,
                    (Bit32u)(clint_size >> 32), (Bit32u) clint_size };
    b.prop_cells("reg", r, 4);
    Bit32u ie[4] = { 1, 3, 1, 7 }; // M software / M timer interrupts of cpu0
    b.prop_cells("interrupts-extended", ie, 4);
  }
  b.end();
  snprintf(node, sizeof(node), "plic@%llx", (unsigned long long) plic_base);
  b.begin(node);
  b.prop_str("compatible", "riscv,plic0");
  b.prop_u32("#interrupt-cells", 1);
  b.prop("interrupt-controller", NULL, 0);
  b.prop_u32("riscv,ndev", 31);
  b.prop_u32("phandle", 2);
  {
    Bit32u r[4] = { (Bit32u)(plic_base >> 32), (Bit32u) plic_base,
                    (Bit32u)(plic_size >> 32), (Bit32u) plic_size };
    b.prop_cells("reg", r, 4);
    Bit32u ie[4] = { 1, 11, 1, 9 };
    b.prop_cells("interrupts-extended", ie, 4);
  }
  b.end();
  // sifive,test0-style syscon: OpenSBI's syscon-poweroff/reboot write here.
  b.begin("test@100000");
  {
    static const char test_compat[] = "sifive,test1\0sifive,test0\0syscon";
    b.prop("compatible", test_compat, sizeof(test_compat));
    Bit32u r[4] = { 0, 0x00100000u, 0, 0x1000 };
    b.prop_cells("reg", r, 4);
  }
  b.prop_u32("phandle", 3);
  b.end();
  b.begin("poweroff");
  b.prop_str("compatible", "syscon-poweroff");
  b.prop_u32("regmap", 3);
  b.prop_u32("offset", 0);
  b.prop_u32("value", 0x5555);
  b.end();
  b.begin("reboot");
  b.prop_str("compatible", "syscon-reboot");
  b.prop_u32("regmap", 3);
  b.prop_u32("offset", 0);
  b.prop_u32("value", 0x7777);
  b.end();
  snprintf(node, sizeof(node), "rtc@%llx", (unsigned long long) rtc_base);
  b.begin(node);
  b.prop_str("compatible", "google,goldfish-rtc");
  {
    Bit32u r[4] = { (Bit32u)(rtc_base >> 32), (Bit32u) rtc_base,
                    (Bit32u)(rtc_size >> 32), (Bit32u) rtc_size };
    b.prop_cells("reg", r, 4);
    Bit32u ie[2] = { 2, (Bit32u) rtc_irq };
    b.prop_cells("interrupts-extended", ie, 2);
  }
  b.end();
  snprintf(node, sizeof(node), "virtio_mmio@%llx",
           (unsigned long long) blk_base);
  b.begin(node);
  b.prop_str("compatible", "virtio,mmio");
  {
    Bit32u r[4] = { (Bit32u)(blk_base >> 32), (Bit32u) blk_base,
                    (Bit32u)(blk_size >> 32), (Bit32u) blk_size };
    b.prop_cells("reg", r, 4);
    Bit32u ie[2] = { 2, (Bit32u) blk_irq };
    b.prop_cells("interrupts-extended", ie, 2);
  }
  b.prop("dma-coherent", NULL, 0);
  b.end();
  snprintf(node, sizeof(node), "virtio_mmio@%llx",
           (unsigned long long) rng_base);
  b.begin(node);
  b.prop_str("compatible", "virtio,mmio");
  {
    Bit32u r[4] = { (Bit32u)(rng_base >> 32), (Bit32u) rng_base,
                    (Bit32u)(rng_size >> 32), (Bit32u) rng_size };
    b.prop_cells("reg", r, 4);
    Bit32u ie[2] = { 2, (Bit32u) rng_irq };
    b.prop_cells("interrupts-extended", ie, 2);
  }
  b.prop("dma-coherent", NULL, 0);
  b.end();
  b.end(); // soc
  b.end(); // root

  fdt_be32(b.st + b.slen, 9); b.slen += 4; // FDT_END

  Bit8u dtb[4096];
  unsigned total = b.build(dtb);
  if (total > sizeof(dtb)) return false;

  Bit64u off = (ram_size > 0x40000) ? (ram_size - 0x10000) : 0x20000;
  off &= ~BX_CONST64(7);
  if (off + total > ram_size) return false;

  write_ram(off, dtb, total);
  dtb_addr = ram_base() + off;

  BX_INFO(("%s: generated %u-byte DTB @0x" FMT_LL "x",
           machine_name(), total, (Bit64u) dtb_addr));
  return true;
}

bx_machine_c *bx_machine_virt_riscv_create(void)
{
  return new bx_machine_virt_riscv_c();
}
