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
#include "machine/virtio_mmio.h"

static Bit16u vrd16(const Bit8u *p) {
  return (Bit16u)(p[0] | (p[1] << 8));
}
static Bit32u vrd32(const Bit8u *p) {
  return (Bit32u)p[0] | ((Bit32u)p[1] << 8) |
         ((Bit32u)p[2] << 16) | ((Bit32u)p[3] << 24);
}
static Bit64u vrd64(const Bit8u *p) {
  return (Bit64u)vrd32(p) | ((Bit64u)vrd32(p + 4) << 32);
}
static void vwr16(Bit8u *p, Bit16u v) {
  p[0] = (Bit8u)v; p[1] = (Bit8u)(v >> 8);
}
static void vwr32(Bit8u *p, Bit32u v) {
  p[0] = (Bit8u)v; p[1] = (Bit8u)(v >> 8);
  p[2] = (Bit8u)(v >> 16); p[3] = (Bit8u)(v >> 24);
}

// ---------------------------------------------------------------------
// File-backed block storage
// ---------------------------------------------------------------------
bx_file_storage_c::bx_file_storage_c()
  : fp_(NULL), size_(0), writable_(false)
{
}

bx_file_storage_c::~bx_file_storage_c()
{
  storage_close();
}

bool bx_file_storage_c::storage_open(const char *path, bool writable)
{
  storage_close();
  if (path == NULL || path[0] == 0) return false;

  bool rw = false;
  if (writable) {
    fp_ = fopen(path, "rb+");
    rw = (fp_ != NULL);
  }
  if (fp_ == NULL) fp_ = fopen(path, "rb");
  if (fp_ == NULL) return false;

  bx_fseek64(fp_, 0, SEEK_END);
  bx_off64_t sz = bx_ftell64(fp_);
  bx_fseek64(fp_, 0, SEEK_SET);
  if (sz <= 0) {
    fclose(fp_);
    fp_ = NULL;
    return false;
  }
  size_ = (Bit64u) sz;
  writable_ = rw;
  return true;
}

void bx_file_storage_c::storage_close()
{
  if (fp_ != NULL) {
    fclose(fp_);
    fp_ = NULL;
  }
  size_ = 0;
  writable_ = false;
}

bool bx_file_storage_c::storage_read(Bit64u offset, void *buf, unsigned len)
{
  if (fp_ == NULL || offset > size_ || len > size_ - offset) return false;
  if (bx_fseek64(fp_, (bx_off64_t) offset, SEEK_SET) != 0) return false;
  return fread(buf, 1, len, fp_) == len;
}

bool bx_file_storage_c::storage_write(Bit64u offset, const void *buf,
                                      unsigned len)
{
  if (fp_ == NULL || !writable_ || offset > size_ || len > size_ - offset) {
    return false;
  }
  if (bx_fseek64(fp_, (bx_off64_t) offset, SEEK_SET) != 0) return false;
  if (fwrite(buf, 1, len, fp_) != len) return false;
  fflush(fp_);
  return true;
}

// ---------------------------------------------------------------------
// virtio-mmio block device
// ---------------------------------------------------------------------
bx_virtio_mmio_blk_c::bx_virtio_mmio_blk_c(bx_physmem_c *mem,
                                           bx_irq_sink_c *irq,
                                           bx_storage_c *disk,
                                           const char *name,
                                           Bit64u base)
  : mem_(mem), irq_(irq), disk_(disk), name_(name), base_(base),
    capacity_(0)
{
  capacity_ = (disk_ != NULL) ? disk_->storage_size() / 512 : 0;
  device_reset();
}

void bx_virtio_mmio_blk_c::device_reset()
{
  capacity_ = (disk_ != NULL && disk_->storage_is_open())
                ? disk_->storage_size() / 512 : 0;
  memset(mmio_, 0, sizeof(mmio_));
  status_ = 0;
  int_status_ = 0;
  devfeat_sel_ = 0;
  drvfeat_sel_ = 0;
  drvfeat_[0] = drvfeat_[1] = 0;
  queue_sel_ = 0;
  queue_num_ = 0;
  queue_ready_ = 0;
  desc_ = avail_ = used_ = 0;
  last_avail_ = 0;
  used_idx_ = 0;
  if (irq_ != NULL) irq_->set_irq_level(false);
}

void bx_virtio_mmio_blk_c::fill_word(Bit32u off)
{
  Bit32u base = off & ~3u;
  Bit32u v = 0;

  switch (base) {
    case 0x000: v = 0x74726976; break;                    // "virt"
    case 0x004: v = 2; break;                             // version
    case 0x008: v = 2; break;                             // block device
    case 0x00c: v = 0; break;                             // vendor
    case 0x010: v = (devfeat_sel_ == 0) ? 0 : 1; break;   // VIRTIO_F_VERSION_1
    case 0x014: v = devfeat_sel_; break;
    case 0x020: v = drvfeat_[drvfeat_sel_ & 1]; break;
    case 0x024: v = drvfeat_sel_; break;
    case 0x030: v = queue_sel_; break;
    case 0x034: v = (queue_sel_ == 0) ? 256 : 0; break;
    case 0x038: v = queue_num_; break;
    case 0x044: v = queue_ready_; break;
    case 0x060: v = int_status_; break;
    case 0x070: v = status_; break;
    case 0x080: v = (Bit32u) desc_; break;
    case 0x084: v = (Bit32u)(desc_ >> 32); break;
    case 0x090: v = (Bit32u) avail_; break;
    case 0x094: v = (Bit32u)(avail_ >> 32); break;
    case 0x0a0: v = (Bit32u) used_; break;
    case 0x0a4: v = (Bit32u)(used_ >> 32); break;
    case 0x100: v = (Bit32u) capacity_; break;
    case 0x104: v = (Bit32u)(capacity_ >> 32); break;
    case 0x108: v = 512; break;                           // blk_size
    default: v = 0; break;
  }
  vwr32(mmio_ + base, v);
}

void bx_virtio_mmio_blk_c::apply_word(Bit32u base)
{
  Bit32u v = vrd32(mmio_ + base);

  switch (base) {
    case 0x014: devfeat_sel_ = v & 1; break;
    case 0x020: drvfeat_[drvfeat_sel_ & 1] = v; break;
    case 0x024: drvfeat_sel_ = v & 1; break;
    case 0x030: queue_sel_ = v; break;
    case 0x038: queue_num_ = (v > 256) ? 256 : v; break;
    case 0x044:
      queue_ready_ = v & 1;
      if (queue_ready_) {
        last_avail_ = 0;
        used_idx_ = 0;
      }
      break;
    case 0x050:
      if (v == 0) process_queue();
      break;
    case 0x064:
      int_status_ &= ~v;
      if (int_status_ == 0 && irq_ != NULL) irq_->set_irq_level(false);
      break;
    case 0x070:
      status_ = v;
      if (v == 0) {
        queue_ready_ = 0;
        last_avail_ = 0;
        used_idx_ = 0;
        int_status_ = 0;
        if (irq_ != NULL) irq_->set_irq_level(false);
      }
      break;
    case 0x080: desc_ = (desc_ & BX_CONST64(0xFFFFFFFF00000000)) | v; break;
    case 0x084: desc_ = (desc_ & BX_CONST64(0xFFFFFFFF)) | ((Bit64u) v << 32); break;
    case 0x090: avail_ = (avail_ & BX_CONST64(0xFFFFFFFF00000000)) | v; break;
    case 0x094: avail_ = (avail_ & BX_CONST64(0xFFFFFFFF)) | ((Bit64u) v << 32); break;
    case 0x0a0: used_ = (used_ & BX_CONST64(0xFFFFFFFF00000000)) | v; break;
    case 0x0a4: used_ = (used_ & BX_CONST64(0xFFFFFFFF)) | ((Bit64u) v << 32); break;
    default: break;
  }
}

bool bx_virtio_mmio_blk_c::device_read(Bit64u offset, unsigned len, void *buf)
{
  Bit8u *dst = (Bit8u *) buf;
  if (buf == NULL || offset >= MMIO_SIZE || len > MMIO_SIZE - offset) {
    return false;
  }
  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if ((off & 3) == 0) fill_word((Bit32u) off);
    dst[i] = mmio_[off];
  }
  return true;
}

bool bx_virtio_mmio_blk_c::device_write(Bit64u offset, unsigned len,
                                        const void *buf)
{
  const Bit8u *src = (const Bit8u *) buf;
  if (buf == NULL || offset >= MMIO_SIZE || len > MMIO_SIZE - offset) {
    return false;
  }
  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    mmio_[off] = src[i];
    if ((off & 3) == 3) apply_word((Bit32u)(off & ~3u));
  }
  return true;
}

bool bx_virtio_mmio_blk_c::guest_read(Bit64u addr, void *buf, unsigned len)
{
  return mem_ != NULL && mem_->read_phys((bx_phy_address) addr, len, buf);
}

bool bx_virtio_mmio_blk_c::guest_write(Bit64u addr, const void *buf,
                                       unsigned len)
{
  return mem_ != NULL && mem_->write_phys((bx_phy_address) addr, len, buf);
}

bool bx_virtio_mmio_blk_c::disk_io(bool write, Bit64u sector, void *buf,
                                   unsigned len)
{
  if (disk_ == NULL || !disk_->storage_is_open()) return false;
  Bit64u nsec = ((Bit64u) len + 511) / 512;
  if (sector > capacity_ || nsec > capacity_ - sector) return false;
  Bit64u offset = sector * 512;
  if (write) return disk_->storage_write(offset, buf, len);
  return disk_->storage_read(offset, buf, len);
}

void bx_virtio_mmio_blk_c::handle_chain(Bit32u head)
{
  struct vd { Bit64u addr; Bit32u len; Bit16u flags; Bit16u next; } ds[64];
  unsigned n = 0;
  Bit32u idx = head;

  while (n < 64) {
    if (queue_num_ == 0 || idx >= queue_num_) return;
    Bit8u d[16];
    if (!guest_read(desc_ + (Bit64u) idx * 16, d, 16)) return;
    ds[n].addr = vrd64(d);
    ds[n].len = vrd32(d + 8);
    ds[n].flags = vrd16(d + 12);
    ds[n].next = vrd16(d + 14);
    n++;
    if ((ds[n - 1].flags & 1) == 0) break; // NEXT
    idx = ds[n - 1].next;
  }
  if (n < 2) return;

  Bit8u hdr[16];
  if (!guest_read(ds[0].addr, hdr, 16) || ds[0].len < 16) return;
  Bit32u type = vrd32(hdr);
  Bit64u sector = vrd64(hdr + 8);

  Bit32u total = 0;
  Bit64u chain_bytes = 0;
  Bit8u st = 0;

  for (unsigned i = 1; i + 1 < n && st == 0; i++) {
    if (ds[i].len > BX_CONST64(16 * 1024 * 1024) ||
        chain_bytes > BX_CONST64(16 * 1024 * 1024) - ds[i].len) {
      st = 1;
      break;
    }
    chain_bytes += ds[i].len;
    Bit32u len = ds[i].len;
    Bit64u off = 0;
    while (off < len) {
      unsigned chunk = (len - off > 65536) ? 65536 : (unsigned)(len - off);
      Bit8u *tmp = (Bit8u *) malloc(chunk);
      if (tmp == NULL) { st = 1; break; }
      if (type == 0) {
        if (!disk_io(false, sector + (off / 512), tmp, chunk) ||
            !guest_write(ds[i].addr + off, tmp, chunk)) st = 1;
        total += chunk;
      } else if (type == 1) {
        if (!guest_read(ds[i].addr + off, tmp, chunk) ||
            !disk_io(true, sector + (off / 512), tmp, chunk)) st = 1;
      } else {
        st = 1;
      }
      free(tmp);
      off += chunk;
    }
    sector += (ds[i].len + 511) / 512;
  }

  guest_write(ds[n - 1].addr, &st, 1);

  Bit8u b[4];
  Bit32u slot = (Bit32u)(used_idx_ % (queue_num_ ? queue_num_ : 1));
  if (guest_read(used_ + 2, b, 2)) {
    Bit16u uidx = vrd16(b);
    Bit8u e[8];
    vwr32(e, head);
    vwr32(e + 4, (type == 0) ? total : 1);
    guest_write(used_ + 4 + (Bit64u) slot * 8, e, 8);
    vwr16(b, (Bit16u)(uidx + 1));
    guest_write(used_ + 2, b, 2);
    used_idx_ = (Bit16u)(uidx + 1);
  }

  int_status_ |= 1;
  if (irq_ != NULL) irq_->set_irq_level(true);
}

void bx_virtio_mmio_blk_c::process_queue()
{
  if (!queue_ready_ || queue_num_ == 0 || queue_num_ > 256) return;
  if (desc_ == 0 || avail_ == 0 || used_ == 0) return;

  Bit8u b[2];
  if (!guest_read(avail_ + 2, b, 2)) return;
  Bit16u aidx = vrd16(b);
  unsigned guard = 0;

  while (last_avail_ != aidx && guard++ < 4096) {
    Bit16u slot = (Bit16u)(last_avail_ % queue_num_);
    if (!guest_read(avail_ + 4 + (Bit64u) slot * 2, b, 2)) return;
    handle_chain(vrd16(b));
    last_avail_ = (Bit16u)(last_avail_ + 1);
  }
}

void bx_virtio_mmio_blk_c::debug_dump(char *buf, unsigned size) const
{
  if (buf == NULL || size == 0) return;
  snprintf(buf, size,
           "virtio-mmio blk: base=0x%08llx status=0x%x int=0x%x "
           "capacity=%llu sectors\n"
           "  queue_sel=%u num=%u ready=%u desc=0x%08x_%08x "
           "avail=0x%08x_%08x used=0x%08x_%08x last_avail=%u used_idx=%u\n",
           (unsigned long long) base_, status_, int_status_,
           (unsigned long long) capacity_,
           queue_sel_, queue_num_, queue_ready_,
           GET32H(desc_), GET32L(desc_),
           GET32H(avail_), GET32L(avail_),
           GET32H(used_), GET32L(used_),
           (unsigned) last_avail_, (unsigned) used_idx_);
}

void bx_virtio_mmio_blk_c::device_snapshot(bx_state_visitor_c &v)
{
  v.visit_bytes("mmio", mmio_, sizeof(mmio_));
  v.visit_u32("status", status_);
  v.visit_u32("int_status", int_status_);
  v.visit_u32("devfeat_sel", devfeat_sel_);
  v.visit_u32("drvfeat_sel", drvfeat_sel_);
  v.visit_u32("drvfeat0", drvfeat_[0]);
  v.visit_u32("drvfeat1", drvfeat_[1]);
  v.visit_u32("queue_sel", queue_sel_);
  v.visit_u32("queue_num", queue_num_);
  v.visit_u32("queue_ready", queue_ready_);
  v.visit_u64("desc", desc_);
  v.visit_u64("avail", avail_);
  v.visit_u64("used", used_);
  v.visit_u16("last_avail", last_avail_);
  v.visit_u16("used_idx", used_idx_);
}
