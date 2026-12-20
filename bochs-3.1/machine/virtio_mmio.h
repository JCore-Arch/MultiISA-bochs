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
//  Shared virtio-mmio block device model used by RISC-V virt and ARM64
//  virt platforms.  It depends only on:
//    - bx_physmem_c  guest physical memory (descriptors/status)
//    - bx_irq_sink_c machine interrupt controller adapter
//    - bx_storage_c  block image backend
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_VIRTIO_MMIO_H
#define BX_VIRTIO_MMIO_H

#include "bochs.h"
#include "machine/device.h"

class bx_file_storage_c : public bx_storage_c {
public:
  bx_file_storage_c();
  virtual ~bx_file_storage_c();

  bool storage_open(const char *path, bool writable) override;
  void storage_close() override;
  bool storage_is_open() const override { return fp_ != NULL; }
  Bit64u storage_size() const override { return size_; }
  bool storage_read(Bit64u offset, void *buf, unsigned len) override;
  bool storage_write(Bit64u offset, const void *buf, unsigned len) override;

private:
  FILE *fp_;
  Bit64u size_;
  bool writable_;
};

class bx_virtio_mmio_blk_c : public bx_device_c {
public:
  bx_virtio_mmio_blk_c(bx_physmem_c *mem, bx_irq_sink_c *irq,
                       bx_storage_c *disk, const char *name, Bit64u base);
  virtual ~bx_virtio_mmio_blk_c() {}

  const char *device_name() const override { return name_; }
  void device_reset() override;
  bool device_read(Bit64u offset, unsigned len, void *buf) override;
  bool device_write(Bit64u offset, unsigned len, const void *buf) override;

  Bit64u capacity_sectors() const { return capacity_; }
  void debug_dump(char *buf, unsigned size) const;
  void device_snapshot(bx_state_visitor_c &v) override;

private:
  static const Bit64u MMIO_SIZE = 0x1000;

  void fill_word(Bit32u off);
  void apply_word(Bit32u base);
  void process_queue();
  void handle_chain(Bit32u head);
  bool guest_read(Bit64u addr, void *buf, unsigned len);
  bool guest_write(Bit64u addr, const void *buf, unsigned len);
  bool disk_io(bool write, Bit64u sector, void *buf, unsigned len);

  bx_physmem_c *mem_;
  bx_irq_sink_c *irq_;
  bx_storage_c *disk_;
  const char *name_;
  Bit64u base_;

  Bit64u capacity_;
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

#endif // BX_VIRTIO_MMIO_H
