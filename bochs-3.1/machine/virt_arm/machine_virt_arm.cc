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
//  ARM64 (AArch64) virt machine.
//
//  Memory map (QEMU virt compatible subset):
//    0x08000000  GICv2 distributor
//    0x08010000  GICv2 CPU interface
//    0x09000000  PL011 UART
//    0x0A000000  virtio-mmio (reserved for the block device)
//    0x40000000  RAM (aliased to Bochs physical RAM at offset 0)
//
//  The RAM/UART plumbing lives in bx_machine_simple_c; this class adds the
//  ARM devices, PSCI and the device tree Linux needs to boot.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "memory/memory-bochs.h"
#include "machine/machine_simple.h"
#include "machine/virtio_mmio.h"
#include "machine/arm_devices.h"
#include "gui/siminterface.h"
#include "pc_system.h"

#define LOG_THIS genlog->

#define ARM_RAM_BASE    BX_CONST64(0x40000000)
#define ARM_UART_BASE   BX_CONST64(0x09000000)
#define ARM_GICD_BASE   BX_CONST64(0x08000000)
#define ARM_GICC_BASE   BX_CONST64(0x08010000)
#define ARM_GIC_SIZE    0x1000u
#define ARM_IRQ_MAX     128

#define ARM_VIRTIO_BASE BX_CONST64(0x0A000000)
#define ARM_VIRTIO_SIZE 0x1000u

// GICv2 PPI numbers (per-CPU private interrupts).
#define ARM_IRQ_VTIMER  27
#define ARM_IRQ_PTIMER  30
#define ARM_IRQ_UART    33   // INTID for SPI 1 (DT: <0 1 4>)
#define ARM_IRQ_VIRTIO  34   // INTID for SPI 2 (DT: <0 2 4>)

// ---------------------------------------------------------------------
// Minimal flattened device tree builder.
//
// Kept in an anonymous namespace: the RISC-V machine has its own builder
// with the same class name, and an external-linkage definition in two
// translation units is an ODR violation.  The linker silently picks one
// COMDAT copy, which used to hand the ARM tree the RISC-V builder's
// smaller intermediate buffers.
// ---------------------------------------------------------------------
namespace {

static void fdt_be32(Bit8u *p, Bit32u v)
{
  p[0] = (Bit8u)(v >> 24);
  p[1] = (Bit8u)(v >> 16);
  p[2] = (Bit8u)(v >> 8);
  p[3] = (Bit8u) v;
}

struct fdt_builder {
  Bit8u st[8192];
  unsigned slen;
  Bit8u str[2048];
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

  void prop_u64(const char *name, Bit64u v) {
    Bit8u b[8];
    fdt_be32(b, (Bit32u)(v >> 32));
    fdt_be32(b + 4, (Bit32u) v);
    prop(name, b, 8);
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

// ---------------------------------------------------------------------
// Machine
// ---------------------------------------------------------------------
class bx_machine_virt_arm_c : public bx_machine_simple_c,
                              public bx_irq_sink_c,
                              public bx_psci_capability_c,
                              public bx_timer_capability_c,
                              public bx_irq_controller_capability_c {
public:
  bx_machine_virt_arm_c()
    : gic(this), gic_cpu(&gic, bx_gicv2_c::GICC_OFFSET),
      uart_irq(&gic, ARM_IRQ_UART),
      pl011(this, this, &uart_irq, "pl011", ARM_UART_BASE),
      vio_blk(NULL) {
    vio_blk = new bx_virtio_mmio_blk_c(this, this, &vio_disk,
                                       "virtio-mmio blk", ARM_VIRTIO_BASE);
    register_capability(static_cast<bx_psci_capability_c *>(this));
    register_capability(static_cast<bx_timer_capability_c *>(this));
    register_capability(static_cast<bx_irq_controller_capability_c *>(this));
  }
  ~bx_machine_virt_arm_c() {
    delete vio_blk;
  }

  // bx_irq_sink_c: keep GIC routing out of the reusable device.
  void set_irq_level(bool level) override {
    gic.set_level(ARM_IRQ_VIRTIO, level);
  }

  void init_devices() override {
    mmio_bus().add("gic-dist", &gic, ARM_GICD_BASE, ARM_GIC_SIZE);
    mmio_bus().add("gic-cpu", &gic_cpu, ARM_GICC_BASE, ARM_GIC_SIZE);
    mmio_bus().add("uart", &pl011, ARM_UART_BASE, 0x1000, ARM_IRQ_UART);
    mmio_bus().add("virtio-blk", vio_blk, ARM_VIRTIO_BASE,
                   ARM_VIRTIO_SIZE, ARM_IRQ_VIRTIO);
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

  void reset(unsigned type) {
    gic.device_reset();
    pl011.device_reset();
    vio_blk->device_reset();
    bx_machine_simple_c::reset(type);
  }

  // --- bx_psci_capability_c -----------------------------------------
  bool call(Bit64u func, Bit64u a0, Bit64u a1,
            Bit64u a2, Bit64u a3, Bit64u *ret) override {
    (void) a0; (void) a2; (void) a3;
    Bit64u r = 0;
    switch (func) {
      case 0x84000000: r = 0x00010000; break;         // PSCI_VERSION 1.0
      case 0x84000001: r = 0; break;                  // CPU_SUSPEND
      case 0x84000002: r = 0; break;                  // CPU_OFF
      case 0x84000003:                                // CPU_ON
      case 0xC4000003:
        r = (a1 == 0) ? (Bit64u)(Bit32u)-4 : (Bit64u)(Bit32u)-2;
        break;
      case 0x84000004:                                // AFFINITY_INFO
      case 0xC4000004:
        r = (a1 == 0) ? 0 : (Bit64u)(Bit32u)-2;
        break;
      case 0x84000005: r = (Bit64u)(Bit32u)-1; break; // MIGRATE
      case 0x84000006: r = 0; break;                  // MIGRATE_INFO_TYPE
      case 0x84000007: r = 0; break;                  // MIGRATE_INFO_UP_CPU
      case 0x84000008:                                // SYSTEM_OFF
        BX_INFO(("ARM64: PSCI SYSTEM_OFF"));
        bx_pc_system.kill_bochs_request = 1;
        r = 0;
        break;
      case 0x84000009:                                // SYSTEM_RESET
        BX_INFO(("ARM64: PSCI SYSTEM_RESET"));
        bx_pc_system.kill_bochs_request = 1;
        r = 0;
        break;
      case 0x8400000A: r = 0; break;                  // PSCI_FEATURES
      case 0x8400000B: r = 0; break;                  // CPU_FREEZE
      case 0x8400000C: r = 0; break;                  // CPU_DEFAULT_SUSPEND
      case 0x8400000D: r = 0; break;                  // NODE_HW_STATE
      case 0x8400000E: r = 0; break;                  // SYSTEM_SUSPEND
      case 0x8400000F: r = 0; break;                  // SET_SUSPEND_MODE
      case 0x84000010: r = 0; break;                  // STAT_RESIDENCY
      case 0x84000011: r = 0; break;                  // STAT_COUNT
      case 0x84000012: r = 0; break;                  // SYSTEM_RESET2
      default:
        r = (Bit64u)(Bit32u)-1;                       // NOT_SUPPORTED
        break;
    }
    if (ret) *ret = r;
    return true;
  }

  // --- bx_timer_capability_c / bx_irq_controller_capability_c --------
  void timer_irq(unsigned timer, bool level) override {
    unsigned irq = timer ? ARM_IRQ_VTIMER : ARM_IRQ_PTIMER;
    gic.set_level(irq, level, "timer");
  }

  bool cpu_irq_pending() const override {
    return gic.irq_pending();
  }

protected:
  Bit64u ram_base() const { return ARM_RAM_BASE; }
  Bit64u uart_base() const { return ARM_UART_BASE; }
  const char *machine_name() const { return "virt_arm"; }
  void uart_rx_notify() override { pl011.notify_rx(); }
  const char *debug_extra_devices() const {
    return "  GICv2  : dist 0x08000000, cpu 0x08010000\n"
           "  VIRTIO : 0x0A000000 (blk, SPI 2 -> INTID 34)\n";
  }

  void debug_irq(unsigned irq) const override {
    gic.debug_irq(irq);
  }

  bool debug_dump_device(const char *name, char *buf, unsigned size) const;

  bool generate_dtb();

  void build_firmware(Bit8u *ram, int &n);

private:
  // Platform devices, all reachable through the generic MMIO bus.
  bx_gicv2_c gic;
  bx_device_window_c gic_cpu;
  bx_gic_line_sink_c uart_irq;
  bx_pl011_c pl011;

  // Reusable virtio-mmio block device (shared with virt_riscv).
  bx_file_storage_c vio_disk;
  bx_virtio_mmio_blk_c *vio_blk;

  static void emit32(Bit8u *ram, int &n, Bit32u insn) {
    ram[n++] = (Bit8u)(insn);
    ram[n++] = (Bit8u)(insn >> 8);
    ram[n++] = (Bit8u)(insn >> 16);
    ram[n++] = (Bit8u)(insn >> 24);
  }
};

bool bx_machine_virt_arm_c::debug_dump_device(const char *name, char *buf,
                                              unsigned size) const
{
  if (name == NULL || buf == NULL || size == 0) return false;

  if (!strcmp(name, "gic")) {
    gic.debug_dump(buf, size);
    return true;
  }
  if (!strcmp(name, "pl011")) {
    pl011.debug_dump(buf, size);
    return true;
  }
  if (!strcmp(name, "virtio")) {
    vio_blk->debug_dump(buf, size);
    return true;
  }
  return false;
}

// ---------------------------------------------------------------------
// Device tree
// ---------------------------------------------------------------------
bool bx_machine_virt_arm_c::generate_dtb()
{
  fdt_builder b;
  char node[48], stdout_path[64], bootargs_buf[192];

  // Address/size/IRQ come from the device bus; constants are only fallbacks.
  Bit64u gicd_base = ARM_GICD_BASE, gicd_size = ARM_GIC_SIZE;
  Bit64u gicc_base = ARM_GICC_BASE, gicc_size = ARM_GIC_SIZE;
  Bit64u dtb_uart_base = ARM_UART_BASE, dtb_uart_size = 0x1000;
  Bit64u vio_base = ARM_VIRTIO_BASE, vio_size = ARM_VIRTIO_SIZE;
  int uart_intid = ARM_IRQ_UART, vio_intid = ARM_IRQ_VIRTIO;
  mmio_bus().find("gic-dist", &gicd_base, &gicd_size, NULL);
  mmio_bus().find("gic-cpu", &gicc_base, &gicc_size, NULL);
  mmio_bus().find("uart", &dtb_uart_base, &dtb_uart_size, &uart_intid);
  mmio_bus().find("virtio-blk", &vio_base, &vio_size, &vio_intid);

  bx_param_string_c *bp = SIM->get_param_string("platform.bootargs");
  const char *bootargs = bp ? bp->getptr() : NULL;
  if (bootargs == NULL || bootargs[0] == 0) {
    snprintf(bootargs_buf, sizeof(bootargs_buf),
             "console=ttyAMA0 earlycon=pl011,0x%08llx",
             (unsigned long long) dtb_uart_base);
    bootargs = bootargs_buf;
  }
  BX_INFO(("%s: /chosen bootargs '%s'", machine_name(), bootargs));


  b.begin("");
  b.prop_u32("#address-cells", 2);
  b.prop_u32("#size-cells", 2);
  b.prop_str("compatible", "bochs,virt-arm");
  b.prop_str("model", "bochs,virt-arm");
  b.prop_u32("interrupt-parent", 1);

  b.begin("chosen");
  b.prop_str("bootargs", bootargs);
  snprintf(stdout_path, sizeof(stdout_path), "/uart@%llx",
           (unsigned long long) dtb_uart_base);
  b.prop_str("stdout-path", stdout_path);
  if (initrd_addr != 0) {
    b.prop_u64("linux,initrd-start", initrd_addr);
    b.prop_u64("linux,initrd-end", initrd_addr + initrd_size);
  }
  b.end();

  b.begin("memory@40000000");
  b.prop_str("device_type", "memory");
  {
    Bit32u r[4] = { 0, 0x40000000u, 0, (Bit32u) ram_size };
    b.prop_cells("reg", r, 4);
  }
  b.end();

  b.begin("cpus");
  b.prop_u32("#address-cells", 1);
  b.prop_u32("#size-cells", 0);
  b.begin("cpu@0");
  b.prop_str("device_type", "cpu");
  b.prop_str("compatible", "arm,cortex-a57");
  b.prop_u32("reg", 0);
  b.prop_str("enable-method", "psci");
  b.end();
  b.end();

  b.begin("psci");
  b.prop_str("compatible", "arm,psci-1.0");
  b.prop_str("method", "smc");
  b.prop_u32("cpu_suspend", 0x84000001);
  b.prop_u32("cpu_off", 0x84000002);
  b.prop_u32("cpu_on", 0x84000003);
  b.prop_u32("migrate", 0x84000005);
  b.end();

  b.begin("timer");
  b.prop_str("compatible", "arm,armv8-timer");
  {
    Bit32u irq[12] = {
      1, 13, 0xF08, 1, 14, 0xF08,
      1, 11, 0xF08, 1, 10, 0xF08
    };
    b.prop_cells("interrupts", irq, 12);
  }
  b.prop("always-on", NULL, 0);
  b.end();

  snprintf(node, sizeof(node), "intc@%llx", (unsigned long long) gicd_base);
  b.begin(node);
  b.prop_str("compatible", "arm,cortex-a15-gic");
  b.prop_u32("#interrupt-cells", 3);
  b.prop("interrupt-controller", NULL, 0);
  b.prop_u32("phandle", 1);
  {
    Bit32u r[8] = {
      (Bit32u)(gicd_base >> 32), (Bit32u) gicd_base,
      (Bit32u)(gicd_size >> 32), (Bit32u) gicd_size,
      (Bit32u)(gicc_base >> 32), (Bit32u) gicc_base,
      (Bit32u)(gicc_size >> 32), (Bit32u) gicc_size
    };
    b.prop_cells("reg", r, 8);
  }
  b.end();

  b.begin("clk24mhz");
  b.prop_str("compatible", "fixed-clock");
  b.prop_u32("#clock-cells", 0);
  b.prop_u32("clock-frequency", 24000000);
  b.prop_str("clock-output-names", "clk24mhz");
  b.prop_u32("phandle", 2);
  b.end();

  snprintf(node, sizeof(node), "uart@%llx",
           (unsigned long long) dtb_uart_base);
  b.begin(node);
  {
    static const char compat[] = "arm,pl011\0arm,primecell";
    b.prop("compatible", compat, sizeof(compat));
    static const char cnames[] = "uartclk\0apb_pclk";
    Bit32u r[4] = { (Bit32u)(dtb_uart_base >> 32), (Bit32u) dtb_uart_base,
                    (Bit32u)(dtb_uart_size >> 32),
                    (Bit32u) dtb_uart_size };
    b.prop_cells("reg", r, 4);
    Bit32u irq[3] = {
      0, (uart_intid >= 32) ? (Bit32u)(uart_intid - 32) : 0u, 4
    };
    b.prop_cells("interrupts", irq, 3);
    Bit32u clk[2] = { 2, 2 };
    b.prop_cells("clocks", clk, 2);
    b.prop("clock-names", cnames, sizeof(cnames));
  }
  b.end();

  snprintf(node, sizeof(node), "virtio_mmio@%llx",
           (unsigned long long) vio_base);
  b.begin(node);
  b.prop_str("compatible", "virtio,mmio");
  b.prop("dma-coherent", NULL, 0);
  {
    Bit32u r[4] = { (Bit32u)(vio_base >> 32), (Bit32u) vio_base,
                    (Bit32u)(vio_size >> 32), (Bit32u) vio_size };
    b.prop_cells("reg", r, 4);
    Bit32u irq[3] = {
      0, (vio_intid >= 32) ? (Bit32u)(vio_intid - 32) : 0u, 4
    };
    b.prop_cells("interrupts", irq, 3);
  }
  b.end();

  b.end(); // root

  fdt_be32(b.st + b.slen, 9); // FDT_END
  b.slen += 4;

  // 40-byte header + 16-byte reservation map + struct + strings.
  unsigned total = 56 + b.slen + b.strl;
  if (total > 16384) {
    BX_ERROR(("%s: device tree too large (%u bytes)", machine_name(), total));
    return false;
  }

  Bit8u dtb[16384];
  b.build(dtb);

  Bit64u off = (ram_size > 0x80000) ? (ram_size - 0x20000) : 0x40000;
  off &= ~BX_CONST64(7);
  if (off + total > ram_size) return false;

  write_ram(off, dtb, total);
  dtb_addr = ram_base() + off;

  {
    const char *out = NULL;
    if (SIM != NULL) {
      bx_param_string_c *p = SIM->get_param_string("platform.dtb_output");
      if (p != NULL && !p->isempty()) out = p->getptr();
    }
    if (out != NULL) {
      FILE *fp = fopen(out, "wb");
      if (fp != NULL) { fwrite(dtb, 1, total, fp); fclose(fp); }
    }
  }

  BX_INFO(("%s: generated %u-byte DTB @0x" FMT_LL "x",
           machine_name(), total, (Bit64u) dtb_addr));
  return true;
}

// ---------------------------------------------------------------------
// Built-in self-test firmware (used when no external Image is configured)
// ---------------------------------------------------------------------
static Bit32u a64_movz64(unsigned rd, Bit32u imm16, unsigned hw)
{
  return 0xD2800000u | (hw << 21) | (imm16 << 5) | rd;
}

static Bit32u a64_movz32(unsigned rd, Bit32u imm16)
{
  return 0x52800000u | (imm16 << 5) | rd;
}

static Bit32u a64_strb(unsigned rt, unsigned rn, Bit32u imm12)
{
  return 0x39000000u | (imm12 << 10) | (rn << 5) | rt;
}

static Bit32u a64_str64(unsigned rt, unsigned rn)
{
  return 0xF9000000u | (rn << 5) | rt;
}

static Bit32u a64_ldr64(unsigned rt, unsigned rn)
{
  return 0xF9400000u | (rn << 5) | rt;
}

static Bit32u a64_ldadd64(unsigned rs, unsigned rt, unsigned rn)
{
  return 0xF8200000u | (rs << 16) | (rn << 5) | rt;
}

static Bit32u a64_swp64(unsigned rs, unsigned rt, unsigned rn)
{
  return 0xF8208000u | (rs << 16) | (rn << 5) | rt;
}

static Bit32u a64_cas64(unsigned rs, unsigned rt, unsigned rn)
{
  return 0xC8A07C00u | (rs << 16) | (rn << 5) | rt;
}

static Bit32u a64_add64(unsigned rd, unsigned rn, unsigned rm)
{
  return 0x8B000000u | (rm << 16) | (rn << 5) | rd;
}

static Bit32u a64_cmp64(unsigned rn, unsigned rm)
{
  return 0xEB00001Fu | (rm << 16) | (rn << 5);
}

static Bit32u a64_cset32_eq(unsigned rd)
{
  return 0x1A9F17E0u | rd;
}

static Bit32u a64_and32(unsigned rd, unsigned rn, unsigned rm)
{
  return 0x0A000000u | (rm << 16) | (rn << 5) | rd;
}

static Bit32u a64_cmp32_imm(unsigned rn, unsigned imm12)
{
  return 0x7100001Fu | (imm12 << 10) | (rn << 5);
}

static Bit32u a64_csel32_eq(unsigned rd, unsigned rn, unsigned rm)
{
  return 0x1A800000u | (rm << 16) | (rn << 5) | rd;
}

static Bit32u a64_b(Bit32s byte_offset)
{
  return 0x14000000u | (((Bit32u)(byte_offset >> 2)) & 0x03FFFFFF);
}

void bx_machine_virt_arm_c::build_firmware(Bit8u *ram, int &n)
{
  // movz x1, #0x0900, lsl #16  -> x1 = UART base
  emit32(ram, n, a64_movz64(1, 0x0900, 1));

  // unconditional branch over one dummy instruction (tests B)
  emit32(ram, n, a64_b(8));                 // b +8
  emit32(ram, n, a64_movz64(3, 0xDEAD, 0)); // skipped

  const char *msg = "Bochs ARM64 virt machine self-test OK\n";
  for (const char *s = msg; *s; s++) {
    emit32(ram, n, a64_movz32(2, (Bit8u) *s)); // movz w2, #ch
    emit32(ram, n, a64_strb(2, 1, 0));         // strb w2, [x1]
  }

  // LSE atomic self-test: LDADD / SWP / CAS must update memory and return
  // the old value in the result register.  Print "LSE=Y" on success.
  emit32(ram, n, a64_movz64(0, 0x4010, 1));    // scratch buffer in RAM
  emit32(ram, n, a64_movz64(5, 10, 0));
  emit32(ram, n, a64_str64(5, 0));             // [0x1000] = 10
  emit32(ram, n, a64_ldadd64(5, 7, 0));        // x7 = 10, [0x1000] = 20
  emit32(ram, n, a64_add64(6, 5, 5));          // x6 = 20
  emit32(ram, n, a64_movz64(8, 0x77, 0));
  emit32(ram, n, a64_swp64(8, 9, 0));          // x9 = 20, [0x1000] = 0x77
  emit32(ram, n, a64_movz64(10, 0x77, 0));
  emit32(ram, n, a64_movz64(11, 0x99, 0));
  emit32(ram, n, a64_cas64(10, 11, 0));        // match -> [0x1000] = 0x99
  emit32(ram, n, a64_ldr64(12, 0));            // x12 = 0x99
  emit32(ram, n, a64_movz64(13, 0x99, 0));

  emit32(ram, n, a64_cmp64(7, 5));             // LDADD result == 10
  emit32(ram, n, a64_cset32_eq(3));
  emit32(ram, n, a64_cmp64(9, 6));             // SWP result == 20
  emit32(ram, n, a64_cset32_eq(4));
  emit32(ram, n, a64_and32(3, 3, 4));
  emit32(ram, n, a64_cmp64(12, 13));           // CAS stored 0x99
  emit32(ram, n, a64_cset32_eq(4));
  emit32(ram, n, a64_and32(3, 3, 4));

  const char *lse = "LSE=";
  for (const char *s = lse; *s; s++) {
    emit32(ram, n, a64_movz32(2, (Bit8u) *s));
    emit32(ram, n, a64_strb(2, 1, 0));
  }
  emit32(ram, n, a64_movz32(14, 'Y'));
  emit32(ram, n, a64_movz32(15, 'N'));
  emit32(ram, n, a64_cmp32_imm(3, 1));         // cmp w3, #1
  emit32(ram, n, a64_csel32_eq(2, 14, 15));    // 'Y' if all checks passed
  emit32(ram, n, a64_strb(2, 1, 0));
  emit32(ram, n, a64_movz32(2, '\n'));
  emit32(ram, n, a64_strb(2, 1, 0));

  emit32(ram, n, 0xD4000001); // svc #0
}

bx_machine_c *bx_machine_virt_arm_create(void)
{
  return new bx_machine_virt_arm_c();
}
