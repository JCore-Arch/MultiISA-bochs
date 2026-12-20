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
//  Reusable ARM64 virt platform devices: GICv2 and PL011.
//
//  Both classes are bus devices with no dependency on the machine class.
//  The GIC exposes a distributor aperture at offset 0 and a CPU-interface
//  aperture at offset 0x10000; bx_device_window_c maps the second window.
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_ARM_DEVICES_H
#define BX_ARM_DEVICES_H

#include "bochs.h"
#include "machine/device.h"

class bx_machine_c;

class bx_gicv2_c : public bx_device_c {
public:
  enum { IRQ_MAX = 128, GIC_SIZE = 0x1000, GICC_OFFSET = 0x10000 };

  explicit bx_gicv2_c(bx_machine_c *owner);
  const char *device_name() const override { return "gicv2"; }
  void device_reset() override;
  bool device_read(Bit64u offset, unsigned len, void *buf) override;
  bool device_write(Bit64u offset, unsigned len, const void *buf) override;

  // "timer" sources keep their own trace label; ordinary device lines use
  // the default.
  void set_level(unsigned irq, bool level, const char *source = "gic");
  bool irq_pending() const;
  unsigned irq_count() const { return IRQ_MAX; }
  void debug_dump(char *buf, unsigned size) const;
  void debug_irq(unsigned irq) const;
  void device_snapshot(bx_state_visitor_c &v) override;

private:
  bool enabled(unsigned irq) const { return en_[irq]; }
  bool pending(unsigned irq) const {
    return pend_[irq] || (level_[irq] && !active_[irq]);
  }
  unsigned best() const;
  Bit8u bank_byte(const bool *bits, unsigned bank, unsigned byte) const;
  Bit32u read_cpu_word(Bit32u off);
  void handle_iar();

  bx_machine_c *owner_;
  Bit8u d_ctlr_;
  Bit8u c_ctlr_;
  Bit8u pmr_;
  Bit8u bpr_;
  Bit32u last_iar_;
  bool en_[IRQ_MAX];
  bool pend_[IRQ_MAX];
  bool active_[IRQ_MAX];
  bool level_[IRQ_MAX];
  Bit8u prio_[IRQ_MAX];
  Bit8u target_[IRQ_MAX];
  Bit8u cfg_[IRQ_MAX];
  Bit8u sgir_bytes_[4];
};

class bx_gic_line_sink_c : public bx_irq_sink_c {
public:
  bx_gic_line_sink_c(bx_gicv2_c *gic, unsigned line)
    : gic_(gic), line_(line) {}
  void set_irq_level(bool level) override { gic_->set_level(line_, level); }
private:
  bx_gicv2_c *gic_;
  unsigned line_;
};

class bx_pl011_c : public bx_device_c {
public:
  bx_pl011_c(bx_char_source_c *src, bx_console_sink_c *out,
             bx_irq_sink_c *irq, const char *name, Bit64u base);
  const char *device_name() const override { return name_; }
  void device_reset() override;
  bool device_read(Bit64u offset, unsigned len, void *buf) override;
  bool device_write(Bit64u offset, unsigned len, const void *buf) override;
  void notify_rx() { update_irq(); }
  void debug_dump(char *buf, unsigned size) const;
  void device_snapshot(bx_state_visitor_c &v) override;

private:
  void update_irq();

  bx_char_source_c *src_;
  bx_console_sink_c *out_;
  bx_irq_sink_c *irq_;
  const char *name_;
  Bit64u base_;
  Bit8u regs_[0x100];
  Bit32u ris_;
};

#endif // BX_ARM_DEVICES_H
