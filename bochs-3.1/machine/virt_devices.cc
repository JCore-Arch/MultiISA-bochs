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
//  Reusable RISC-V virt platform devices.
//
//  The register behaviour is a direct port of the former
//  bx_machine_virt_riscv_c members.  Each class now depends only on the
//  generic device bus / physical memory / IRQ sink interfaces, so ARM64
//  and future machines can reuse them unchanged.
//
/////////////////////////////////////////////////////////////////////////

#if defined(_MSC_VER) && !defined(_CRT_RAND_S)
#define _CRT_RAND_S
#endif
#include "bochs.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include "pc_system.h"
#include "machine/machine.h"
#include "machine/virt_devices.h"

#define LOG_THIS genlog->

// goldfish RTC TIME/ALARM registers are nanoseconds since the Unix epoch
// (Linux drivers/rtc/rtc-goldfish.c divides the 64-bit value by NSEC_PER_SEC).
static const Bit64u VIRT_RTC_NSEC_PER_SEC = BX_CONST64(1000000000);

static void vd_dbg_add(char *buf, unsigned size, unsigned &n,
                       const char *fmt, ...)
{
  if (n >= size) return;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf + n, size - n, fmt, ap);
  va_end(ap);
  buf[size - 1] = 0;
  n += (unsigned) strlen(buf + n);
  if (n > size) n = size;
}

//--------------------------------------------------------------------------
// PLIC
//--------------------------------------------------------------------------

bx_plic_c::bx_plic_c(bx_machine_c *owner)
  : owner_(owner)
{
  device_reset();
}

void bx_plic_c::device_reset()
{
  memset(mmio_, 0, sizeof(mmio_));
  memset(level_, 0, sizeof(level_));
  memset(claimed_, 0, sizeof(claimed_));
  claim_[0] = claim_[1] = 0;
}

Bit32u bx_plic_c::rd32(Bit32u off) const
{
  return (Bit32u) mmio_[off] | ((Bit32u) mmio_[off + 1] << 8) |
         ((Bit32u) mmio_[off + 2] << 16) | ((Bit32u) mmio_[off + 3] << 24);
}

void bx_plic_c::wr32(Bit32u off, Bit32u v)
{
  mmio_[off] = (Bit8u) v;
  mmio_[off + 1] = (Bit8u)(v >> 8);
  mmio_[off + 2] = (Bit8u)(v >> 16);
  mmio_[off + 3] = (Bit8u)(v >> 24);
}

Bit32u bx_plic_c::priority(unsigned irq) const
{
  return rd32(irq * 4);
}

bool bx_plic_c::enabled(unsigned ctx, unsigned irq) const
{
  Bit32u off = 0x2000 + ctx * 0x80 + (irq / 32) * 4;
  return ((rd32(off) >> (irq % 32)) & 1) != 0;
}

Bit32u bx_plic_c::threshold(unsigned ctx) const
{
  return rd32(0x200000 + ctx * 0x1000);
}

bool bx_plic_c::pending(unsigned irq) const
{
  return irq < PLIC_NDEV && level_[irq] != 0 && claimed_[irq] == 0;
}

unsigned bx_plic_c::best(unsigned ctx) const
{
  Bit32u best_prio = threshold(ctx);
  unsigned best_irq = 0;
  for (unsigned irq = 1; irq < PLIC_NDEV; irq++) {
    if (!pending(irq) || !enabled(ctx, irq)) continue;
    Bit32u prio = priority(irq);
    if (prio > best_prio) { best_prio = prio; best_irq = irq; }
  }
  return best_irq;
}

void bx_plic_c::set_level(unsigned irq, bool level)
{
  if (irq >= PLIC_NDEV) return;
  bool old = level_[irq] != 0;
  level_[irq] = level ? 1 : 0;
  if (old != level) owner_->debug_irq_record("plic", irq, 0, level);
}

bool bx_plic_c::device_read(Bit64u offset, unsigned len, void *buf)
{
  Bit8u *p = (Bit8u *) buf;

  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if (off >= PLIC_SIZE) return false;

    // Pending bits are derived from the input line levels.
    if (off >= 0x1000 && off < 0x1004) {
      unsigned base = (unsigned)(off - 0x1000) * 8;
      Bit32u bit = 0;
      for (unsigned k = 0; k < 8; k++) {
        if (base + k < PLIC_NDEV && pending(base + k)) bit |= (1u << k);
      }
      p[i] = (Bit8u) bit;
      continue;
    }
    if (off >= 0x1000 && off < 0x2000) { p[i] = 0; continue; }

    // Claim: latch the winning IRQ so all bytes of a 32-bit load agree.
    Bit64u io = off & ~BX_CONST64(3);
    if (io == 0x200004 || io == 0x201004) {
      unsigned ctx = (io == 0x201004) ? 1 : 0;
      if (claim_[ctx] == 0) {
        unsigned irq = best(ctx);
        if (irq != 0) {
          claimed_[irq] = 1;
          claim_[ctx] = irq;
          owner_->debug_irq_record("plic-claim", irq, 1, true);
        }
      }
      p[i] = (Bit8u)(claim_[ctx] >> (8 * (unsigned)(off & 3)));
      continue;
    }

    p[i] = mmio_[off];
  }
  return true;
}

bool bx_plic_c::device_write(Bit64u offset, unsigned len, const void *buf)
{
  const Bit8u *p = (const Bit8u *) buf;

  // Claim/complete: a full 32-bit write releases the IRQ gateway once.
  if (len == 4 && (offset == 0x200004 || offset == 0x201004)) {
    unsigned ctx = (offset == 0x201004) ? 1 : 0;
    Bit32u irq = (Bit32u) p[0] | ((Bit32u) p[1] << 8) |
                 ((Bit32u) p[2] << 16) | ((Bit32u) p[3] << 24);
    if (irq != 0 && irq < PLIC_NDEV) {
      claimed_[irq] = 0;
      owner_->debug_irq_record("plic-complete", irq, 2, false);
    }
    claim_[ctx] = 0;
    return true;
  }

  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if (off >= PLIC_SIZE) return false;

    if (off >= 0x200004 && off < 0x200008) {
      if (p[i] != 0 && p[i] < PLIC_NDEV) {
        claimed_[p[i]] = 0;
        owner_->debug_irq_record("plic-complete", p[i], 2, false);
      }
      claim_[0] = 0;
      continue;
    }
    if (off >= 0x201004 && off < 0x201008) {
      if (p[i] != 0 && p[i] < PLIC_NDEV) {
        claimed_[p[i]] = 0;
        owner_->debug_irq_record("plic-complete", p[i], 2, false);
      }
      claim_[1] = 0;
      continue;
    }

    mmio_[off] = p[i];
  }
  return true;
}

void bx_plic_c::debug_dump(char *buf, unsigned size) const
{
  unsigned n = 0;
  vd_dbg_add(buf, size, n, "PLIC: base=0x0c000000 ndev=%u\n", PLIC_NDEV);
  for (unsigned ctx = 0; ctx < PLIC_CONTEXTS; ctx++) {
    vd_dbg_add(buf, size, n,
               "  ctx%u: threshold=%u claim=%u enable=0x%08x\n",
               ctx, threshold(ctx), claim_[ctx], rd32(0x2000 + ctx * 0x80));
  }
  for (unsigned irq = 1; irq < PLIC_NDEV; irq++) {
    if (priority(irq) == 0 && level_[irq] == 0 &&
        claimed_[irq] == 0 && !pending(irq)) {
      continue;
    }
    vd_dbg_add(buf, size, n,
               "  irq %2u: prio=%u level=%u claimed=%u pending=%u\n",
               irq, priority(irq), (unsigned) level_[irq],
               (unsigned) claimed_[irq], pending(irq) ? 1u : 0u);
  }
}

void bx_plic_c::device_snapshot(bx_state_visitor_c &v)
{
  v.visit_bytes("mmio", mmio_, sizeof(mmio_));
  v.visit_bytes("level", level_, sizeof(level_));
  v.visit_bytes("claimed", claimed_, sizeof(claimed_));
  v.visit_bytes("claim", claim_, sizeof(claim_));
}

//--------------------------------------------------------------------------
// CLINT
//--------------------------------------------------------------------------

bx_clint_c::bx_clint_c()
{
  mtime_offset_ = 0;
  device_reset();
}

void bx_clint_c::device_reset()
{
  mtimecmp_ = 0;
  msip_ = 0;
  idle_ticks_ = 0;
  mtime_offset_ = 0;
}

Bit64u bx_clint_c::mtime_now() const
{
  // Active time advances with retired instructions (1 tick each);
  // WFI sleep adds host-time based ticks through idle_ticks_.
  Bit64s t = (Bit64s) bx_pc_system.time_ticks() + (Bit64s) idle_ticks_ +
             mtime_offset_;
  return (t > 0) ? (Bit64u) t : 0;
}

bool bx_clint_c::device_read(Bit64u offset, unsigned len, void *buf)
{
  Bit8u *p = (Bit8u *) buf;

  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if (off >= CLINT_SIZE) return false;

    if (off < 0x4000) {                       // msip (one byte)
      p[i] = (off == 0) ? (Bit8u) msip_ : 0;
    } else if (off >= 0x4000 && off < 0x4008) { // mtimecmp
      p[i] = (Bit8u)(mtimecmp_ >> (8 * (unsigned)(off - 0x4000)));
    } else if (off >= 0xBFF8 && off < 0xC000) { // mtime
      p[i] = (Bit8u)(mtime_now() >> (8 * (unsigned)(off - 0xBFF8)));
    } else {
      p[i] = 0;
    }
  }
  return true;
}

bool bx_clint_c::device_write(Bit64u offset, unsigned len, const void *buf)
{
  const Bit8u *p = (const Bit8u *) buf;

  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if (off >= CLINT_SIZE) return false;

    if (off == 0) {
      msip_ = p[i] & 1;
    } else if (off >= 0x4000 && off < 0x4008) {
      unsigned sh = (unsigned)(off - 0x4000) * 8;
      mtimecmp_ = (mtimecmp_ & ~(BX_CONST64(0xFF) << sh)) |
                  ((Bit64u) p[i] << sh);
    }
  }
  return true;
}

void bx_clint_c::debug_dump(char *buf, unsigned size) const
{
  unsigned n = 0;
  Bit64u mt = mtime_now();
  vd_dbg_add(buf, size, n,
             "CLINT: base=0x02000000 msip=%u mtimecmp=0x%08x_%08x "
             "mtime=0x%08x_%08x\n",
             (unsigned) msip_, GET32H(mtimecmp_), GET32L(mtimecmp_),
             GET32H(mt), GET32L(mt));
}

void bx_clint_c::device_snapshot(bx_state_visitor_c &v)
{
  Bit64u mtime = mtime_now();
  v.visit_u64("mtime", mtime);
  v.visit_u64("mtimecmp", mtimecmp_);
  v.visit_u8("msip", msip_);
  v.visit_u64("idle_ticks", idle_ticks_);
  if (v.loading()) {
    mtime_offset_ = (Bit64s) mtime -
                    (Bit64s)(bx_pc_system.time_ticks() + idle_ticks_);
  }
}

//--------------------------------------------------------------------------
// goldfish RTC
//--------------------------------------------------------------------------

bx_goldfish_rtc_c::bx_goldfish_rtc_c(bx_irq_sink_c *irq)
  : irq_(irq)
{
  device_reset();
}

void bx_goldfish_rtc_c::device_reset()
{
  alarm_ = 0;
  irq_enabled_ = 0;
  irq_status_ = 0;
  time_offset_ = 0;
  irq_->set_irq_level(false);
}

void bx_goldfish_rtc_c::update()
{
  if (!irq_enabled_ || alarm_ == 0) return;
  Bit64u now = (Bit64u)((Bit64s) time(NULL) + time_offset_) *
               VIRT_RTC_NSEC_PER_SEC;
  if (now >= alarm_) {
    irq_status_ = 1;
    irq_->set_irq_level(true);
  }
}

bool bx_goldfish_rtc_c::device_read(Bit64u offset, unsigned len, void *buf)
{
  Bit8u *p = (Bit8u *) buf;
  Bit64u now = (Bit64u)((Bit64s) time(NULL) + time_offset_) *
               VIRT_RTC_NSEC_PER_SEC;
  update();

  static unsigned rtc_trace = 0;
  if ((offset & ~BX_CONST64(3)) == 0x00 && rtc_trace == 0) {
    rtc_trace = 1;
    BX_INFO(("RISC-V goldfish RTC: host epoch=%u",
             (unsigned)(now / VIRT_RTC_NSEC_PER_SEC)));
  }

  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if (off >= RTC_SIZE) return false;

    // TIME_LOW/HIGH and ALARM_LOW/HIGH hold nanoseconds since the epoch.
    Bit32u word;
    switch (off & ~BX_CONST64(3)) {
      case 0x00: word = (Bit32u) now; break;
      case 0x04: word = (Bit32u)(now >> 32); break;
      case 0x08: word = (Bit32u) alarm_; break;
      case 0x0c: word = (Bit32u)(alarm_ >> 32); break;
      case 0x10: word = irq_enabled_; break;
      case 0x18: word = irq_status_; break;
      default: word = 0; break;
    }
    p[i] = (Bit8u)(word >> (8 * (unsigned)(off & 3)));
  }
  return true;
}

bool bx_goldfish_rtc_c::device_write(Bit64u offset, unsigned len,
                                     const void *buf)
{
  const Bit8u *p = (const Bit8u *) buf;

  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if (off >= RTC_SIZE) return false;

    unsigned sh = 8 * (unsigned)(off & 3);
    switch (off & ~BX_CONST64(3)) {
      case 0x08: // alarm low
        alarm_ = (alarm_ & ~(BX_CONST64(0xFF) << sh)) |
                 ((Bit64u) p[i] << sh);
        break;
      case 0x0c: // alarm high
        alarm_ = (alarm_ & ~(BX_CONST64(0xFF) << (32 + sh))) |
                 ((Bit64u) p[i] << (32 + sh));
        break;
      case 0x10: // IRQ enable (one byte)
        irq_enabled_ = p[i] & 1;
        break;
      case 0x14: // clear alarm
        alarm_ = 0;
        break;
      case 0x1c: // clear interrupt
        irq_status_ = 0;
        irq_->set_irq_level(false);
        break;
      default:
        break;
    }
    update();
  }
  return true;
}

void bx_goldfish_rtc_c::debug_dump(char *buf, unsigned size) const
{
  unsigned n = 0;
  Bit64u host_ns = (Bit64u)((Bit64s) time(NULL) + time_offset_) *
                   VIRT_RTC_NSEC_PER_SEC;
  vd_dbg_add(buf, size, n,
             "goldfish RTC: base=0x00101000 alarm=0x%08x_%08x "
             "irq_enabled=%u irq_status=%u host_ns=0x%08x_%08x\n",
             GET32H(alarm_), GET32L(alarm_),
             (unsigned) irq_enabled_, (unsigned) irq_status_,
             GET32H(host_ns), GET32L(host_ns));
}

void bx_goldfish_rtc_c::device_snapshot(bx_state_visitor_c &v)
{
  Bit64u now = (Bit64u)((Bit64s) time(NULL) + time_offset_) *
               VIRT_RTC_NSEC_PER_SEC;
  v.visit_u64("now_ns", now);
  v.visit_u64("alarm", alarm_);
  v.visit_u32("irq_enabled", irq_enabled_);
  v.visit_u32("irq_status", irq_status_);
  if (v.loading()) {
    Bit64s now_sec = (Bit64s)(now / VIRT_RTC_NSEC_PER_SEC);
    time_offset_ = now_sec - (Bit64s) time(NULL);
  }
}

//--------------------------------------------------------------------------
// virtio-mmio entropy source (device id 4)
//--------------------------------------------------------------------------

static Bit16u vd_rd16(const Bit8u *p)
{
  return (Bit16u)(p[0] | (p[1] << 8));
}

static Bit32u vd_rd32(const Bit8u *p)
{
  return (Bit32u) p[0] | ((Bit32u) p[1] << 8) |
         ((Bit32u) p[2] << 16) | ((Bit32u) p[3] << 24);
}

static Bit64u vd_rd64(const Bit8u *p)
{
  return (Bit64u) vd_rd32(p) | ((Bit64u) vd_rd32(p + 4) << 32);
}

static void vd_wr16(Bit8u *p, Bit16u v)
{
  p[0] = (Bit8u) v;
  p[1] = (Bit8u)(v >> 8);
}

static void vd_wr32(Bit8u *p, Bit32u v)
{
  p[0] = (Bit8u) v;
  p[1] = (Bit8u)(v >> 8);
  p[2] = (Bit8u)(v >> 16);
  p[3] = (Bit8u)(v >> 24);
}

bx_virtio_mmio_rng_c::bx_virtio_mmio_rng_c(bx_physmem_c *mem,
                                           bx_irq_sink_c *irq,
                                           const char *name, Bit64u base)
  : mem_(mem), irq_(irq), name_(name), base_(base)
{
  device_reset();
}

void bx_virtio_mmio_rng_c::device_reset()
{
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
  irq_->set_irq_level(false);
}

bool bx_virtio_mmio_rng_c::guest_read(Bit64u addr, void *buf, unsigned len)
{
  return mem_->read_phys((bx_phy_address) addr, len, buf);
}

bool bx_virtio_mmio_rng_c::guest_write(Bit64u addr, const void *buf,
                                       unsigned len)
{
  return mem_->write_phys((bx_phy_address) addr, len, buf);
}

void bx_virtio_mmio_rng_c::fill_random(Bit8u *buf, unsigned len)
{
  unsigned done = 0;
#if defined(_MSC_VER)
  while (done < len) {
    unsigned int r = 0;
    if (rand_s(&r) != 0) break;
    for (unsigned k = 0; k < 4 && done < len; k++) {
      buf[done++] = (Bit8u)(r >> (8 * k));
    }
  }
#else
  FILE *f = fopen("/dev/urandom", "rb");
  if (f != NULL) {
    done = (unsigned) fread(buf, 1, len, f);
    fclose(f);
  }
#endif
  if (done < len) {
    // Fallback PRNG if the host RNG is unavailable.
    static Bit64u s = BX_CONST64(0x9E3779B97F4A7C15);
    s ^= bx_pc_system.time_ticks() + 0x5DEECE66DULL;
    for (; done < len; done++) {
      s ^= s << 13;
      s ^= s >> 7;
      s ^= s << 17;
      buf[done] = (Bit8u) s;
    }
  }
}

void bx_virtio_mmio_rng_c::fill_word(Bit32u off)
{
  Bit32u base = off & ~3u;
  Bit32u v = 0;

  switch (base) {
    case 0x000: v = 0x74726976; break;                    // "virt"
    case 0x004: v = 2; break;                             // version
    case 0x008: v = 4; break;                             // entropy source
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
    default: v = 0; break;                                // config space is empty
  }
  vd_wr32(mmio_ + base, v);
}

void bx_virtio_mmio_rng_c::apply_word(Bit32u base)
{
  Bit32u v = vd_rd32(mmio_ + base);

  switch (base) {
    case 0x014: devfeat_sel_ = v & 1; break;
    case 0x020: drvfeat_[drvfeat_sel_ & 1] = v; break;
    case 0x024: drvfeat_sel_ = v & 1; break;
    case 0x030: queue_sel_ = v; break;
    case 0x038: queue_num_ = (v > 256) ? 256 : v; break;
    case 0x044:
      queue_ready_ = v & 1;
      if (queue_ready_) { last_avail_ = 0; used_idx_ = 0; }
      break;
    case 0x050:
      if (v == 0) process_queue();
      break;
    case 0x064:
      int_status_ &= ~v;
      if (int_status_ == 0) irq_->set_irq_level(false);
      break;
    case 0x070:
      status_ = v;
      if (v == 0) {
        queue_ready_ = 0;
        last_avail_ = 0;
        used_idx_ = 0;
        int_status_ = 0;
        irq_->set_irq_level(false);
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

void bx_virtio_mmio_rng_c::handle_chain(Bit32u head)
{
  struct vd { Bit64u addr; Bit32u len; Bit16u flags; Bit16u next; } ds[64];
  unsigned n = 0;
  Bit32u idx = head;

  while (n < 64) {
    if (queue_num_ == 0 || idx >= queue_num_) return;
    Bit8u d[16];
    if (!guest_read(desc_ + (Bit64u) idx * 16, d, 16)) return;
    ds[n].addr = vd_rd64(d);
    ds[n].len = vd_rd32(d + 8);
    ds[n].flags = vd_rd16(d + 12);
    ds[n].next = vd_rd16(d + 14);
    n++;
    if ((ds[n - 1].flags & 1) == 0) break;
    idx = ds[n - 1].next;
  }
  if (n == 0) return;

  Bit32u total = 0;
  Bit64u chain_bytes = 0;
  for (unsigned i = 0; i < n; i++) {
    if (ds[i].len > BX_CONST64(16 * 1024 * 1024) ||
        chain_bytes > BX_CONST64(16 * 1024 * 1024) - ds[i].len) {
      break;
    }
    chain_bytes += ds[i].len;
    if ((ds[i].flags & 2) == 0) continue;  // only device-writable buffers hold data
    Bit32u len = ds[i].len;
    Bit64u off = 0;
    while (off < len) {
      unsigned chunk = (len - off > 65536) ? 65536 : (unsigned)(len - off);
      Bit8u *tmp = (Bit8u *) malloc(chunk);
      if (tmp == NULL) break;
      fill_random(tmp, chunk);
      if (!guest_write(ds[i].addr + off, tmp, chunk)) { free(tmp); break; }
      free(tmp);
      off += chunk;
      total += chunk;
    }
  }

  // Publish a used-ring entry.
  Bit8u b[4];
  Bit32u slot = (Bit32u)(used_idx_ % (queue_num_ ? queue_num_ : 1));
  if (guest_read(used_ + 2, b, 2)) {
    Bit16u uidx = vd_rd16(b);
    Bit8u e[8];
    vd_wr32(e, head);
    vd_wr32(e + 4, total);
    guest_write(used_ + 4 + (Bit64u) slot * 8, e, 8);
    vd_wr16(b, (Bit16u)(uidx + 1));
    guest_write(used_ + 2, b, 2);
    used_idx_ = (Bit16u)(uidx + 1);
  }

  int_status_ |= 1;
  irq_->set_irq_level(true);
}

void bx_virtio_mmio_rng_c::process_queue()
{
  if (!queue_ready_ || queue_num_ == 0 || queue_num_ > 256) return;
  if (desc_ == 0 || avail_ == 0 || used_ == 0) return;

  Bit8u b[2];
  if (!guest_read(avail_ + 2, b, 2)) return;
  Bit16u aidx = vd_rd16(b);
  unsigned guard = 0;

  while (last_avail_ != aidx && guard++ < 4096) {
    Bit16u slot = (Bit16u)(last_avail_ % queue_num_);
    if (!guest_read(avail_ + 4 + (Bit64u) slot * 2, b, 2)) return;
    handle_chain(vd_rd16(b));
    last_avail_ = (Bit16u)(last_avail_ + 1);
  }
}

bool bx_virtio_mmio_rng_c::device_read(Bit64u offset, unsigned len, void *buf)
{
  Bit8u *p = (Bit8u *) buf;

  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if (off >= MMIO_SIZE) return false;
    if ((off & 3) == 0) fill_word((Bit32u) off);
    p[i] = mmio_[off];
  }
  return true;
}

bool bx_virtio_mmio_rng_c::device_write(Bit64u offset, unsigned len,
                                        const void *buf)
{
  const Bit8u *p = (const Bit8u *) buf;

  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if (off >= MMIO_SIZE) return false;
    mmio_[off] = p[i];
    if ((off & 3) == 3) apply_word((Bit32u)(off & ~BX_CONST64(3)));
  }
  return true;
}

void bx_virtio_mmio_rng_c::debug_dump(char *buf, unsigned size) const
{
  unsigned n = 0;
  vd_dbg_add(buf, size, n,
             "virtio-mmio rng: base=0x%08llx status=0x%x int=0x%x "
             "queue_sel=%u num=%u ready=%u\n",
             (unsigned long long) base_, status_, int_status_,
             queue_sel_, queue_num_, queue_ready_);
  vd_dbg_add(buf, size, n,
             "  desc=0x%08x_%08x avail=0x%08x_%08x used=0x%08x_%08x "
             "last_avail=%u used_idx=%u\n",
             GET32H(desc_), GET32L(desc_),
             GET32H(avail_), GET32L(avail_),
             GET32H(used_), GET32L(used_),
             (unsigned) last_avail_, (unsigned) used_idx_);
}

void bx_virtio_mmio_rng_c::device_snapshot(bx_state_visitor_c &v)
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
