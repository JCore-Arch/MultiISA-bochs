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

#include "bochs.h"
#include <stdio.h>
#include <string.h>
#include "machine/device.h"

bool bx_device_bus_c::add(bx_device_c *dev, Bit64u base, Bit64u size, int irq)
{
  return add(dev != NULL ? dev->device_name() : NULL, dev, base, size, irq);
}

bool bx_device_bus_c::add(const char *id, bx_device_c *dev, Bit64u base,
                          Bit64u size, int irq)
{
  if (id == NULL || dev == NULL || size == 0 || base + size < base) {
    return false;
  }
  for (unsigned i = 0; i < count_; i++) {
    Bit64u end = base + size;
    Bit64u r_end = regions_[i].base + regions_[i].size;
    if (base < r_end && regions_[i].base < end) return false;
  }
  if (count_ >= BX_DEVICE_BUS_MAX) return false;
  regions_[count_].id = id;
  regions_[count_].base = base;
  regions_[count_].size = size;
  regions_[count_].irq = irq;
  regions_[count_].dev = dev;
  count_++;
  return true;
}

bool bx_device_bus_c::read(Bit64u addr, unsigned len, void *buf)
{
  for (unsigned i = 0; i < count_; i++) {
    Bit64u off;
    if (addr < regions_[i].base) continue;
    off = addr - regions_[i].base;
    if (off > regions_[i].size || len > regions_[i].size - off) continue;
    return regions_[i].dev->device_read(off, len, buf);
  }
  return false;
}

bool bx_device_bus_c::write(Bit64u addr, unsigned len, const void *buf)
{
  for (unsigned i = 0; i < count_; i++) {
    Bit64u off;
    if (addr < regions_[i].base) continue;
    off = addr - regions_[i].base;
    if (off > regions_[i].size || len > regions_[i].size - off) continue;
    return regions_[i].dev->device_write(off, len, buf);
  }
  return false;
}

void bx_device_bus_c::reset()
{
  for (unsigned i = 0; i < count_; i++) regions_[i].dev->device_reset();
}

bool bx_device_bus_c::region_at(unsigned i, const char **id,
                                const char **name, Bit64u *base,
                                Bit64u *size, int *irq) const
{
  if (i >= count_) return false;
  if (id != NULL) *id = regions_[i].id;
  if (name != NULL) *name = regions_[i].dev->device_name();
  if (base != NULL) *base = regions_[i].base;
  if (size != NULL) *size = regions_[i].size;
  if (irq != NULL) *irq = regions_[i].irq;
  return true;
}

bool bx_device_bus_c::find(const char *id, Bit64u *base, Bit64u *size,
                           int *irq) const
{
  if (id == NULL) return false;
  for (unsigned i = 0; i < count_; i++) {
    if (strcmp(regions_[i].id, id) != 0) continue;
    if (base != NULL) *base = regions_[i].base;
    if (size != NULL) *size = regions_[i].size;
    if (irq != NULL) *irq = regions_[i].irq;
    return true;
  }
  return false;
}

void bx_device_bus_c::snapshot(bx_state_visitor_c &v) const
{
  for (unsigned i = 0; i < count_; i++) {
    bool duplicate = false;
    for (unsigned j = 0; j < i; j++) {
      if (regions_[j].dev == regions_[i].dev) { duplicate = true; break; }
    }
    if (!duplicate) regions_[i].dev->device_snapshot(v);
  }
}

#if BX_DEBUGGER
class bx_bus_test_device_c : public bx_device_c {
public:
  bx_bus_test_device_c(const char *name) : name_(name) {
    memset(mem_, 0, sizeof(mem_));
    reset_count = read_count = write_count = 0;
    last_offset = last_len = 0;
  }
  const char *device_name() const override { return name_; }
  void device_reset() override {
    memset(mem_, 0, sizeof(mem_));
    reset_count++;
  }
  bool device_read(Bit64u offset, unsigned len, void *buf) override {
    if (offset + len > sizeof(mem_)) return false;
    memcpy(buf, mem_ + offset, len);
    read_count++;
    last_offset = (unsigned) offset;
    last_len = len;
    return true;
  }
  bool device_write(Bit64u offset, unsigned len, const void *buf) override {
    if (offset + len > sizeof(mem_)) return false;
    memcpy(mem_ + offset, buf, len);
    write_count++;
    last_offset = (unsigned) offset;
    last_len = len;
    return true;
  }

  unsigned reset_count, read_count, write_count;
  unsigned last_offset, last_len;
private:
  const char *name_;
  Bit8u mem_[0x200];
};

bool bx_device_bus_self_test(char *report, unsigned size)
{
  bx_bus_test_device_c a("a-dev"), b("b-dev");
  bx_device_bus_c bus;
  const char *err = NULL;

  do {
    if (!bus.add("a", &a, 0x1000, 0x100, 7)) { err = "add a"; break; }
    if (bus.add("b", &b, 0x1080, 0x100, 8)) { err = "overlap accepted"; break; }
    if (!bus.add("b", &b, 0x1100, 0x100, 8)) { err = "add b"; break; }
    if (bus.size() != 2) { err = "size"; break; }

    const Bit8u w[4] = { 0x11, 0x22, 0x33, 0x44 };
    if (!bus.write(0x1004, 4, w)) { err = "write dispatch"; break; }
    if (a.write_count != 1 || a.last_offset != 4 || a.last_len != 4) {
      err = "write target/offset"; break;
    }
    Bit8u r[2] = { 0, 0 };
    if (!bus.read(0x1102, 2, r)) { err = "read dispatch"; break; }
    if (b.read_count != 1 || b.last_offset != 2 || b.last_len != 2) {
      err = "read target/offset"; break;
    }
    if (bus.read(0x1200, 1, r)) { err = "unmapped read accepted"; break; }

    const char *id = NULL, *name = NULL;
    Bit64u base = 0, rsize = 0;
    int irq = -1;
    if (!bus.region_at(0, &id, &name, &base, &rsize, &irq)) {
      err = "region_at"; break;
    }
    if (strcmp(id, "a") != 0 || strcmp(name, "a-dev") != 0 ||
        base != 0x1000 || rsize != 0x100 || irq != 7) {
      err = "region metadata"; break;
    }
    if (!bus.find("b", &base, &rsize, &irq) ||
        base != 0x1100 || rsize != 0x100 || irq != 8) {
      err = "find"; break;
    }

    bus.reset();
    if (a.reset_count != 1 || b.reset_count != 1) { err = "reset"; break; }
  } while (0);

  if (err != NULL) {
    snprintf(report, size, "bus selftest: FAIL (%s)\n", err);
    return false;
  }
  snprintf(report, size, "bus selftest: PASS\n");
  return true;
}
#endif
