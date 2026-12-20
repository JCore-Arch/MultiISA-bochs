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
//  Standalone MMIO device models for RISC-V virt platforms
//  (PLIC, CLINT, goldfish RTC, virtio-mmio RNG), depending only on the
//  generic device, memory and IRQ interfaces.
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_VIRT_DEVICES_H
#define BX_VIRT_DEVICES_H

#include "bochs.h"
#include "machine/device.h"

class bx_machine_c;

// RISC-V PLIC: 2 contexts, 32 sources.
class bx_plic_c : public bx_device_c {
public:
  enum { PLIC_NDEV = 32, PLIC_CONTEXTS = 2 };
  static const Bit64u PLIC_SIZE = 0x210000;

  explicit bx_plic_c(bx_machine_c *owner);
  const char *device_name() const override { return "plic"; }
  void device_reset() override;
  bool device_read(Bit64u offset, unsigned len, void *buf) override;
  bool device_write(Bit64u offset, unsigned len, const void *buf) override;

  void set_level(unsigned irq, bool level);
  bool pending(unsigned irq) const;
  unsigned best(unsigned ctx) const;
  void debug_dump(char *buf, unsigned size) const;
  void device_snapshot(bx_state_visitor_c &v) override;

private:
  Bit32u rd32(Bit32u off) const;
  void wr32(Bit32u off, Bit32u v);
  Bit32u priority(unsigned irq) const;
  bool enabled(unsigned ctx, unsigned irq) const;
  Bit32u threshold(unsigned ctx) const;

  bx_machine_c *owner_;
  Bit8u mmio_[PLIC_SIZE];
  Bit8u level_[PLIC_NDEV];
  Bit8u claimed_[PLIC_NDEV];
  Bit32u claim_[PLIC_CONTEXTS];
};

// RISC-V CLINT: msip / mtimecmp / mtime.
class bx_clint_c : public bx_device_c {
public:
  static const Bit64u CLINT_SIZE = 0x10000;

  bx_clint_c();
  const char *device_name() const override { return "clint"; }
  void device_reset() override;
  bool device_read(Bit64u offset, unsigned len, void *buf) override;
  bool device_write(Bit64u offset, unsigned len, const void *buf) override;

  void add_idle_ticks(Bit64u ticks) { idle_ticks_ += ticks; }
  Bit64u mtime_now() const;
  Bit64u mtimecmp() const { return mtimecmp_; }
  void set_mtimecmp(Bit64u v) { mtimecmp_ = v; }
  bool msip() const { return msip_ != 0; }
  void set_msip(bool v) { msip_ = v ? 1 : 0; }
  void debug_dump(char *buf, unsigned size) const;
  void device_snapshot(bx_state_visitor_c &v) override;

private:
  Bit64u mtimecmp_;
  Bit8u msip_;
  Bit64u idle_ticks_;
  // Rebase offset so a snapshot restore keeps mtime continuous even though
  // the host instruction counter restarts in a new process.
  Bit64s mtime_offset_;
};

// goldfish RTC with a line-specific IRQ sink.
class bx_goldfish_rtc_c : public bx_device_c {
public:
  static const Bit64u RTC_SIZE = 0x1000;

  bx_goldfish_rtc_c(bx_irq_sink_c *irq);
  const char *device_name() const override { return "rtc"; }
  void device_reset() override;
  bool device_read(Bit64u offset, unsigned len, void *buf) override;
  bool device_write(Bit64u offset, unsigned len, const void *buf) override;
  void update();
  void debug_dump(char *buf, unsigned size) const;
  void device_snapshot(bx_state_visitor_c &v) override;

private:
  bx_irq_sink_c *irq_;
  Bit64u alarm_;
  Bit32u irq_enabled_;
  Bit32u irq_status_;
  Bit64s time_offset_;
};

// virtio-mmio entropy source (device id 4).
class bx_virtio_mmio_rng_c : public bx_device_c {
public:
  static const Bit64u MMIO_SIZE = 0x1000;

  bx_virtio_mmio_rng_c(bx_physmem_c *mem, bx_irq_sink_c *irq,
                       const char *name, Bit64u base);
  const char *device_name() const override { return name_; }
  void device_reset() override;
  bool device_read(Bit64u offset, unsigned len, void *buf) override;
  bool device_write(Bit64u offset, unsigned len, const void *buf) override;
  void debug_dump(char *buf, unsigned size) const;
  void device_snapshot(bx_state_visitor_c &v) override;

private:
  void fill_word(Bit32u off);
  void apply_word(Bit32u base);
  void process_queue();
  void handle_chain(Bit32u head);
  bool guest_read(Bit64u addr, void *buf, unsigned len);
  bool guest_write(Bit64u addr, const void *buf, unsigned len);
  void fill_random(Bit8u *buf, unsigned len);

  bx_physmem_c *mem_;
  bx_irq_sink_c *irq_;
  const char *name_;
  Bit64u base_;
  Bit8u mmio_[MMIO_SIZE];
  Bit32u status_;
  Bit32u int_status_;
  Bit32u devfeat_sel_;
  Bit32u drvfeat_sel_;
  Bit32u drvfeat_[2];
  Bit32u queue_sel_;
  Bit32u queue_num_;
  Bit32u queue_ready_;
  Bit64u desc_;
  Bit64u avail_;
  Bit64u used_;
  Bit16u last_avail_;
  Bit16u used_idx_;
};

#endif // BX_VIRT_DEVICES_H
