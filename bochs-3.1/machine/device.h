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
//  Platform device / physical memory abstractions.
//
//  A machine acts as a composition root:
//    - bx_physmem_c owns guest RAM access (implemented by bx_machine_c and
//      by the simple-memory fallback);
//    - bx_device_c models an MMIO device with byte-granular read/write;
//    - bx_irq_sink_c decouples a device from the machine's interrupt
//      controller (PLIC, GIC, ...);
//    - bx_storage_c decouples block devices from the image format.
//
//  Platform devices register on bx_device_bus_c, while board-specific glue
//  may additionally use read_extra()/write_extra().
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_DEVICE_H
#define BX_DEVICE_H

#include "config.h"
#include "machine/state.h"

class bx_physmem_c {
public:
  virtual ~bx_physmem_c() {}
  virtual bool read_phys(bx_phy_address addr, unsigned len, void *buf) = 0;
  virtual bool write_phys(bx_phy_address addr, unsigned len,
                          const void *buf) = 0;
};

class bx_irq_sink_c {
public:
  virtual ~bx_irq_sink_c() {}
  virtual void set_irq_level(bool level) = 0;
};

// Character input source for UART devices (host console / guest stdin).
class bx_char_source_c {
public:
  virtual ~bx_char_source_c() {}
  virtual bool char_available() = 0;
  virtual bool char_pop(Bit8u *ch) = 0;
};

// Character output sink for UART devices (host text console).
class bx_console_sink_c {
public:
  virtual ~bx_console_sink_c() {}
  virtual void console_write(Bit8u ch) = 0;
};

class bx_device_c {
public:
  virtual ~bx_device_c() {}
  virtual const char *device_name() const = 0;
  virtual void device_reset() = 0;
  // Offset is relative to the device's MMIO aperture.
  virtual bool device_read(Bit64u offset, unsigned len, void *buf) = 0;
  virtual bool device_write(Bit64u offset, unsigned len, const void *buf) = 0;
  virtual void device_snapshot(bx_state_visitor_c &v) { (void) v; }
};

class bx_storage_c {
public:
  virtual ~bx_storage_c() {}
  virtual bool storage_open(const char *path, bool writable) = 0;
  virtual void storage_close() = 0;
  virtual bool storage_is_open() const = 0;
  virtual Bit64u storage_size() const = 0;
  virtual bool storage_read(Bit64u offset, void *buf, unsigned len) = 0;
  virtual bool storage_write(Bit64u offset, const void *buf, unsigned len) = 0;
};

// Translation window: exposes one aperture of a multi-region device as a
// standalone bus region.  The GICv2 CPU interface (distributor + 0x10000)
// uses this to share state with the distributor device.
class bx_device_window_c : public bx_device_c {
public:
  bx_device_window_c(bx_device_c *dev, Bit64u base)
    : dev_(dev), base_(base) {}
  const char *device_name() const override { return dev_->device_name(); }
  void device_reset() override { dev_->device_reset(); }
  bool device_read(Bit64u offset, unsigned len, void *buf) override {
    return dev_->device_read(base_ + offset, len, buf);
  }
  bool device_write(Bit64u offset, unsigned len, const void *buf) override {
    return dev_->device_write(base_ + offset, len, buf);
  }
  // A window is a view of the backing device; the primary aperture owns
  // the snapshot.
  void device_snapshot(bx_state_visitor_c &v) override { (void) v; }
private:
  bx_device_c *dev_;
  Bit64u base_;
};

// Simple region router used by machines as their MMIO bus.  It is
// deliberately independent of BX_MEM_C: RAM remains a fast path in the
// machine, while devices register their apertures here.
class bx_device_bus_c {
public:
  enum { BX_DEVICE_BUS_MAX = 16 };
  bx_device_bus_c() : count_(0) {}

  bool add(bx_device_c *dev, Bit64u base, Bit64u size, int irq = -1);
  // Logical-id registration: the id is the single lookup key used by DTB
  // generation and the debugger, while the device keeps its display name.
  bool add(const char *id, bx_device_c *dev, Bit64u base, Bit64u size,
           int irq = -1);
  bool read(Bit64u addr, unsigned len, void *buf);
  bool write(Bit64u addr, unsigned len, const void *buf);
  void reset();
  unsigned size() const { return count_; }
  bool region_at(unsigned i, const char **id, const char **name,
                 Bit64u *base, Bit64u *size, int *irq) const;
  bool find(const char *id, Bit64u *base, Bit64u *size, int *irq) const;
  void snapshot(bx_state_visitor_c &v) const;
private:
  struct region {
    const char *id;
    Bit64u base;
    Bit64u size;
    int irq;
    bx_device_c *dev;
  };
  region regions_[BX_DEVICE_BUS_MAX];
  unsigned count_;
};

#if BX_DEBUGGER
// Destructive-free in-memory wiring test used by 'info device bus selftest'.
bool bx_device_bus_self_test(char *report, unsigned size);
#endif

#endif // BX_DEVICE_H
