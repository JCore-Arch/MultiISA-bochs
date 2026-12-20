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
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include "machine/machine.h"
#include "machine/arm_devices.h"

#define LOG_THIS genlog->

static void ad_dbg_add(char *buf, unsigned size, unsigned &n,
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
// GICv2
//--------------------------------------------------------------------------

bx_gicv2_c::bx_gicv2_c(bx_machine_c *owner)
  : owner_(owner)
{
  memset(en_, 0, sizeof(en_));
  memset(pend_, 0, sizeof(pend_));
  memset(active_, 0, sizeof(active_));
  memset(level_, 0, sizeof(level_));
  for (unsigned i = 0; i < IRQ_MAX; i++) {
    prio_[i] = 0xA0;
    target_[i] = 0x01;
    cfg_[i] = 0;
  }
  memset(sgir_bytes_, 0, sizeof(sgir_bytes_));
  device_reset();
}

void bx_gicv2_c::device_reset()
{
  d_ctlr_ = 0;
  c_ctlr_ = 0;
  pmr_ = 0;
  bpr_ = 0;
  last_iar_ = 1023;
  memset(en_, 0, sizeof(en_));
  memset(pend_, 0, sizeof(pend_));
  memset(active_, 0, sizeof(active_));
  memset(level_, 0, sizeof(level_));
}

bool bx_gicv2_c::irq_pending() const
{
  if (!(d_ctlr_ & 1) || !(c_ctlr_ & 1)) return false;
  for (unsigned irq = 0; irq < IRQ_MAX; irq++) {
    if (!enabled(irq) || active_[irq]) continue;
    if (!pending(irq)) continue;
    if (prio_[irq] >= pmr_) continue;
    return true;
  }
  return false;
}

unsigned bx_gicv2_c::best() const
{
  for (unsigned irq = 0; irq < IRQ_MAX; irq++) {
    if (!enabled(irq) || active_[irq]) continue;
    if (!pending(irq)) continue;
    if (prio_[irq] >= pmr_) continue;
    return irq;
  }
  return 1023;
}

void bx_gicv2_c::set_level(unsigned irq, bool level, const char *source)
{
  if (irq >= IRQ_MAX) return;
  bool old = level_[irq];
  level_[irq] = level ? 1 : 0;
  if (old != level) owner_->debug_irq_record(source, irq, 0, level);
}

Bit8u bx_gicv2_c::bank_byte(const bool *bits, unsigned bank,
                            unsigned byte) const
{
  Bit8u v = 0;
  for (unsigned b = 0; b < 8; b++) {
    unsigned irq = bank * 32 + byte * 8 + b;
    if (irq < IRQ_MAX && bits[irq]) v |= (Bit8u)(1u << b);
  }
  return v;
}

void bx_gicv2_c::handle_iar()
{
  last_iar_ = best();
  if (last_iar_ < IRQ_MAX) {
    // Acknowledging an IRQ consumes its pending state (in particular
    // for SGIs, whose ISPENDR bit must clear on IAR).  Level-triggered
    // sources re-pend through level_ while still asserted.
    pend_[last_iar_] = false;
    active_[last_iar_] = true;
    owner_->debug_irq_record("gic-ack", last_iar_, 1, true);
  }
  static unsigned s_last = 1023, s_run = 0, s_logs = 0;
  static Bit64u s_total = 0, s_printed = 0;
  if (last_iar_ < IRQ_MAX) s_total++;
  if (s_total && (s_total % 100000) == 0 && s_printed < 20) {
    s_printed++;
    BX_INFO(("gic IAR total=%llu last=%u l27=%u a27=%u l33=%u a33=%u "
             "l34=%u a34=%u",
             (unsigned long long) s_total, last_iar_,
             (unsigned) level_[27], (unsigned) active_[27],
             (unsigned) level_[33], (unsigned) active_[33],
             (unsigned) level_[34], (unsigned) active_[34]));
  }
  if (last_iar_ == s_last && last_iar_ != 1023) s_run++;
  else { s_last = last_iar_; s_run = 1; }
  if (s_run == 50000 && s_logs < 10) {
    s_logs++;
    unsigned q = s_last;
    BX_INFO(("gic IAR storm irq=%u en=%u pend=%u act=%u lvl=%u "
             "prio=0x%02x pmr=0x%02x",
             q, q < IRQ_MAX ? (en_[q] ? 1u : 0u) : 0u,
             q < IRQ_MAX ? (pend_[q] ? 1u : 0u) : 0u,
             q < IRQ_MAX ? (active_[q] ? 1u : 0u) : 0u,
             q < IRQ_MAX ? (unsigned) level_[q] : 0u,
             q < IRQ_MAX ? (unsigned) prio_[q] : 0u,
             (unsigned) pmr_));
  }
}

Bit32u bx_gicv2_c::read_cpu_word(Bit32u off)
{
  switch (off & ~3u) {
    case 0x000: return c_ctlr_;
    case 0x004: return pmr_;
    case 0x008: return bpr_;
    case 0x014: return 1023;       // RPR
    case 0x018: return best();     // HPPIR
    case 0x01C: return 0;          // APR
    case 0x0FC: return 0;          // DIR is at 0x1000
    default: return 0;
  }
}

bool bx_gicv2_c::device_read(Bit64u offset, unsigned len, void *buf)
{
  Bit8u *p = (Bit8u *) buf;

  if (offset < GIC_SIZE) {
    for (unsigned i = 0; i < len; i++) {
      Bit64u off = offset + i;
      if (off >= GIC_SIZE) return false;

      if (off == 0x000) { p[i] = d_ctlr_; continue; }
      if (off >= 0x004 && off < 0x008) {
        Bit32u typer = 0x0000FE03; // 128 IRQs, 1 CPU
        p[i] = (Bit8u)(typer >> (8 * (unsigned)(off & 3)));
        continue;
      }
      if (off >= 0x008 && off < 0x00C) { p[i] = 0; continue; } // IIDR
      if (off >= 0x080 && off < 0x0C0) { p[i] = 0xFF; continue; } // IGROUPR
      if (off >= 0x100 && off < 0x180) { // ISENABLER
        unsigned bank = (unsigned)(off - 0x100) / 4;
        unsigned byte = (unsigned)(off - 0x100) & 3;
        p[i] = bank_byte(en_, bank, byte);
        continue;
      }
      if (off >= 0x180 && off < 0x200) { // ICENABLER
        unsigned bank = (unsigned)(off - 0x180) / 4;
        unsigned byte = (unsigned)(off - 0x180) & 3;
        p[i] = bank_byte(en_, bank, byte);
        continue;
      }
      if (off >= 0x200 && off < 0x280) { // ISPENDR
        unsigned bank = (unsigned)(off - 0x200) / 4;
        unsigned byte = (unsigned)(off - 0x200) & 3;
        p[i] = bank_byte(pend_, bank, byte);
        continue;
      }
      if (off >= 0x280 && off < 0x300) { // ICPENDR
        unsigned bank = (unsigned)(off - 0x280) / 4;
        unsigned byte = (unsigned)(off - 0x280) & 3;
        p[i] = bank_byte(pend_, bank, byte);
        continue;
      }
      if (off >= 0x300 && off < 0x380) { // ISACTIVER
        unsigned bank = (unsigned)(off - 0x300) / 4;
        unsigned byte = (unsigned)(off - 0x300) & 3;
        p[i] = bank_byte(active_, bank, byte);
        continue;
      }
      if (off >= 0x380 && off < 0x400) { // ICACTIVER
        unsigned bank = (unsigned)(off - 0x380) / 4;
        unsigned byte = (unsigned)(off - 0x380) & 3;
        p[i] = bank_byte(active_, bank, byte);
        continue;
      }
      if (off >= 0x400 && off < 0x800) {
        p[i] = ((off - 0x400) < IRQ_MAX) ? prio_[off - 0x400] : 0;
        continue;
      }
      if (off >= 0x800 && off < 0xC00) {
        p[i] = ((off - 0x800) < IRQ_MAX) ? target_[off - 0x800] : 0;
        continue;
      }
      if (off >= 0xC00 && off < 0xD00) {
        unsigned irq = (unsigned)(off - 0xC00) * 4;
        Bit8u cfgs[4];
        for (unsigned k = 0; k < 4; k++) {
          cfgs[k] = (irq + k < IRQ_MAX) ? cfg_[irq + k] : 0;
        }
        p[i] = cfgs[off & 3];
        continue;
      }
      p[i] = 0;
    }
    return true;
  }

  if (offset >= GICC_OFFSET && offset < GICC_OFFSET + GIC_SIZE) {
    Bit64u cpu_off = offset - GICC_OFFSET;

    // IAR (0x00C): latch the winning IRQ once so a 32-bit load is
    // consistent; later bytes reuse the latched value.
    if (cpu_off <= 0x00C && cpu_off + len > 0x00C) {
      if (cpu_off == 0x00C) handle_iar();
      for (unsigned i = 0; i < len; i++) {
        Bit64u o = cpu_off + i;
        if (o >= GIC_SIZE) return false;
        if (o >= 0x00C && o < 0x010) {
          p[i] = (Bit8u)(last_iar_ >> (8 * (unsigned)(o & 3)));
        } else {
          Bit32u word = read_cpu_word((Bit32u)(o & ~BX_CONST64(3)));
          p[i] = (Bit8u)(word >> (8 * (unsigned)(o & 3)));
        }
      }
      return true;
    }

    for (unsigned i = 0; i < len; i++) {
      Bit64u o = cpu_off + i;
      if (o >= GIC_SIZE) return false;
      Bit32u word = read_cpu_word((Bit32u)(o & ~BX_CONST64(3)));
      p[i] = (Bit8u)(word >> (8 * (unsigned)(o & 3)));
    }
    return true;
  }

  return false;
}

bool bx_gicv2_c::device_write(Bit64u offset, unsigned len, const void *buf)
{
  const Bit8u *p = (const Bit8u *) buf;

  if (offset < GIC_SIZE) {
    for (unsigned i = 0; i < len; i++) {
      Bit64u off = offset + i;
      if (off >= GIC_SIZE) return false;
      Bit8u v = p[i];

      if (off == 0x000) { d_ctlr_ = v & 1; continue; }
      if (off >= 0x080 && off < 0x0C0) continue; // IGROUPR (all group1)
      if (off >= 0x100 && off < 0x180) {
        unsigned bank = (unsigned)(off - 0x100) / 4;
        unsigned byte = (unsigned)(off - 0x100) & 3;
        for (unsigned b = 0; b < 8; b++) {
          if (v & (1u << b)) {
            unsigned irq = bank * 32 + byte * 8 + b;
            if (irq < IRQ_MAX) en_[irq] = true;
          }
        }
        continue;
      }
      if (off >= 0x180 && off < 0x200) {
        unsigned bank = (unsigned)(off - 0x180) / 4;
        unsigned byte = (unsigned)(off - 0x180) & 3;
        for (unsigned b = 0; b < 8; b++) {
          if (v & (1u << b)) {
            unsigned irq = bank * 32 + byte * 8 + b;
            if (irq < IRQ_MAX) en_[irq] = false;
          }
        }
        continue;
      }
      if (off >= 0x200 && off < 0x280) {
        unsigned bank = (unsigned)(off - 0x200) / 4;
        unsigned byte = (unsigned)(off - 0x200) & 3;
        for (unsigned b = 0; b < 8; b++) {
          if (v & (1u << b)) {
            unsigned irq = bank * 32 + byte * 8 + b;
            if (irq < IRQ_MAX) pend_[irq] = true;
          }
        }
        continue;
      }
      if (off >= 0x280 && off < 0x300) {
        unsigned bank = (unsigned)(off - 0x280) / 4;
        unsigned byte = (unsigned)(off - 0x280) & 3;
        for (unsigned b = 0; b < 8; b++) {
          if (v & (1u << b)) {
            unsigned irq = bank * 32 + byte * 8 + b;
            if (irq < IRQ_MAX) pend_[irq] = false;
          }
        }
        continue;
      }
      if (off >= 0x300 && off < 0x380) {
        unsigned bank = (unsigned)(off - 0x300) / 4;
        unsigned byte = (unsigned)(off - 0x300) & 3;
        for (unsigned b = 0; b < 8; b++) {
          if (v & (1u << b)) {
            unsigned irq = bank * 32 + byte * 8 + b;
            if (irq < IRQ_MAX) active_[irq] = true;
          }
        }
        continue;
      }
      if (off >= 0x380 && off < 0x400) {
        unsigned bank = (unsigned)(off - 0x380) / 4;
        unsigned byte = (unsigned)(off - 0x380) & 3;
        for (unsigned b = 0; b < 8; b++) {
          if (v & (1u << b)) {
            unsigned irq = bank * 32 + byte * 8 + b;
            if (irq < IRQ_MAX) active_[irq] = false;
          }
        }
        continue;
      }
      if (off >= 0x400 && off < 0x800) {
        if ((off - 0x400) < IRQ_MAX) prio_[off - 0x400] = v;
        continue;
      }
      if (off >= 0x800 && off < 0xC00) {
        if ((off - 0x800) < IRQ_MAX) target_[off - 0x800] = v;
        continue;
      }
      if (off >= 0xC00 && off < 0xD00) {
        unsigned irq = (unsigned)(off - 0xC00) * 4 + (unsigned)(off & 3);
        if (irq < IRQ_MAX) cfg_[irq] = v & 3;
        continue;
      }
      if (off >= 0xF00 && off < 0xF04) {
        sgir_bytes_[off & 3] = v;
        if ((off & 3) == 3) {
          Bit32u sgir = (Bit32u) sgir_bytes_[0] |
                        ((Bit32u) sgir_bytes_[1] << 8) |
                        ((Bit32u) sgir_bytes_[2] << 16) |
                        ((Bit32u) sgir_bytes_[3] << 24);
          unsigned sgi = sgir & 0xF;
          if (sgi < 16) pend_[sgi] = true;
        }
        continue;
      }
    }
    return true;
  }

  if (offset >= GICC_OFFSET && offset < GICC_OFFSET + GIC_SIZE) {
    Bit64u cpu_off = offset - GICC_OFFSET;
    for (unsigned i = 0; i < len; i++) {
      Bit64u off = cpu_off + i;
      if (off >= GIC_SIZE) return false;
      switch (off & ~BX_CONST64(3)) {
        case 0x000: if ((off & 3) == 0) c_ctlr_ = p[i] & 1; break;
        case 0x004: if ((off & 3) == 0) pmr_ = p[i]; break;
        case 0x008: if ((off & 3) == 0) bpr_ = p[i] & 7; break;
        case 0x010: { // EOIR
          if ((off & 3) == 0) {
            unsigned irq = p[i];
            if (irq < IRQ_MAX) {
              active_[irq] = false;
              owner_->debug_irq_record("gic-eoi", irq, 2, false);
            }
          }
          break;
        }
        default: break;
      }
    }
    return true;
  }

  return false;
}

void bx_gicv2_c::debug_dump(char *buf, unsigned size) const
{
  unsigned n = 0;
  ad_dbg_add(buf, size, n,
             "GICv2: dist=0x08000000 cpu=0x08010000 irqs=%u\n"
             "  GICD_CTLR=%u GICC_CTLR=%u PMR=0x%02x BPR=%u "
             "last_iar=%u\n",
             IRQ_MAX, (unsigned) d_ctlr_, (unsigned) c_ctlr_,
             (unsigned) pmr_, (unsigned) bpr_, last_iar_);
  for (unsigned irq = 0; irq < IRQ_MAX; irq++) {
    bool interesting = en_[irq] || pend_[irq] || active_[irq] ||
                       level_[irq] || prio_[irq] != 0xa0 ||
                       target_[irq] != 1 || cfg_[irq] != 0;
    if (!interesting) continue;
    ad_dbg_add(buf, size, n,
               "  irq %3u: en=%u pend=%u act=%u level=%u "
               "prio=0x%02x target=0x%02x cfg=%u\n",
               irq, en_[irq] ? 1u : 0u, pend_[irq] ? 1u : 0u,
               active_[irq] ? 1u : 0u, (unsigned) level_[irq],
               (unsigned) prio_[irq], (unsigned) target_[irq],
               (unsigned) cfg_[irq]);
  }
}

void bx_gicv2_c::debug_irq(unsigned irq) const
{
  if (irq >= IRQ_MAX) return;
  BX_INFO(("gic irq=%u en=%u pend=%u act=%u lvl=%u prio=0x%02x "
           "pmr=0x%02x dctl=%u cctl=%u", irq,
           en_[irq] ? 1u : 0u, pend_[irq] ? 1u : 0u,
           active_[irq] ? 1u : 0u, (unsigned) level_[irq],
           (unsigned) prio_[irq], (unsigned) pmr_,
           (unsigned) d_ctlr_, (unsigned) c_ctlr_));
}

void bx_gicv2_c::device_snapshot(bx_state_visitor_c &v)
{
  v.visit_u8("d_ctlr", d_ctlr_);
  v.visit_u8("c_ctlr", c_ctlr_);
  v.visit_u8("pmr", pmr_);
  v.visit_u8("bpr", bpr_);
  v.visit_u32("last_iar", last_iar_);
  v.visit_bytes("enabled", en_, sizeof(en_));
  v.visit_bytes("pending", pend_, sizeof(pend_));
  v.visit_bytes("active", active_, sizeof(active_));
  v.visit_bytes("level", level_, sizeof(level_));
  v.visit_bytes("priority", prio_, sizeof(prio_));
  v.visit_bytes("target", target_, sizeof(target_));
  v.visit_bytes("config", cfg_, sizeof(cfg_));
  v.visit_bytes("sgir", sgir_bytes_, sizeof(sgir_bytes_));
}

//--------------------------------------------------------------------------
// PL011
//--------------------------------------------------------------------------

bx_pl011_c::bx_pl011_c(bx_char_source_c *src, bx_console_sink_c *out,
                       bx_irq_sink_c *irq, const char *name, Bit64u base)
  : src_(src), out_(out), irq_(irq), name_(name), base_(base)
{
  device_reset();
}

void bx_pl011_c::device_reset()
{
  memset(regs_, 0, sizeof(regs_));
  ris_ = 0;
  irq_->set_irq_level(false);
}

void bx_pl011_c::update_irq()
{
  bool rx = src_->char_available();
  bool tx = (ris_ & 0x20) != 0;
  bool level = (regs_[0x30] & 1) &&
               (((regs_[0x38] & 0x10) && rx) ||
                ((regs_[0x38] & 0x20) && tx));
  irq_->set_irq_level(level);
}

bool bx_pl011_c::device_read(Bit64u offset, unsigned len, void *buf)
{
  Bit8u *p = (Bit8u *) buf;

  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if (off >= 0x1000) return false;
    if (off >= 0xFE0) {
      static Bit32u idreads = 0;
      if (idreads < 32) {
        BX_INFO(("uart: ID read off=0x%x", (unsigned) off));
        idreads++;
      }
    }
    Bit8u val = 0;
    switch (off) {
      case 0x00: {                                // DR
        Bit8u ch = 0;
        if (src_->char_pop(&ch)) {
          val = ch;
          update_irq();
        }
        break;
      }
      case 0x04: val = 0; break;                 // RSR/ECR
      case 0x18:                                 // FR
        val = (Bit8u)(0x80 | (src_->char_available() ? 0x00 : 0x10));
        break;
      case 0x24: val = regs_[0x24]; break;       // IBRD
      case 0x28: val = regs_[0x28]; break;       // FBRD
      case 0x2C: val = regs_[0x2C]; break;       // LCRH
      case 0x30: val = regs_[0x30]; break;       // CR
      case 0x34: val = regs_[0x34]; break;       // IFLS
      case 0x38: val = regs_[0x38]; break;       // IMSC
      case 0x3C: {                               // MIS
        Bit32u ris = ris_ | (src_->char_available() ? 0x10 : 0);
        val = (Bit8u)(ris & regs_[0x38]);
        break;
      }
      case 0x40: {                               // RIS
        Bit32u ris = ris_ | (src_->char_available() ? 0x10 : 0);
        val = (Bit8u) ris;
        break;
      }
      // PrimeCell identification registers (PL011: periphid 0x00141011).
      case 0xFE0: val = 0x11; break;             // PeriphID0
      case 0xFE4: val = 0x10; break;             // PeriphID1
      case 0xFE8: val = 0x14; break;             // PeriphID2
      case 0xFEC: val = 0x00; break;             // PeriphID3
      case 0xFF0: val = 0x0D; break;             // CellID0
      case 0xFF4: val = 0xF0; break;             // CellID1
      case 0xFF8: val = 0x05; break;             // CellID2
      case 0xFFC: val = 0xB1; break;             // CellID3
      default: val = 0; break;
    }
    p[i] = val;
  }
  return true;
}

bool bx_pl011_c::device_write(Bit64u offset, unsigned len, const void *buf)
{
  const Bit8u *p = (const Bit8u *) buf;

  for (unsigned i = 0; i < len; i++) {
    Bit64u off = offset + i;
    if (off >= 0x1000) return false;

    switch (off) {
      case 0x00: // DR
        out_->console_write(p[i]);
        ris_ |= 0x20;
        regs_[0x30] |= 1; // CR.UARTEN
        update_irq();
        break;
      case 0x24: case 0x28: case 0x2C: case 0x30: case 0x34:
        regs_[off] = p[i];
        update_irq();
        break;
      case 0x38: // IMSC
        regs_[off] = p[i];
        update_irq();
        break;
      case 0x44: // ICR
        ris_ &= ~(Bit32u) p[i];
        update_irq();
        break;
      default: break;
    }
  }
  return true;
}

void bx_pl011_c::debug_dump(char *buf, unsigned size) const
{
  unsigned n = 0;
  ad_dbg_add(buf, size, n,
             "PL011: base=0x%08llx DR=0x%02x CR=0x%02x "
             "IMSC=0x%02x RIS=0x%02x MIS=0x%02x IBRD=0x%02x "
             "FBRD=0x%02x LCRH=0x%02x\n",
             (unsigned long long) base_,
             (unsigned) regs_[0x00], (unsigned) regs_[0x30],
             (unsigned) regs_[0x38], (unsigned)(ris_ & 0xff),
             (unsigned)(ris_ & regs_[0x38]),
             (unsigned) regs_[0x24], (unsigned) regs_[0x28],
             (unsigned) regs_[0x2C]);
}

void bx_pl011_c::device_snapshot(bx_state_visitor_c &v)
{
  v.visit_bytes("regs", regs_, sizeof(regs_));
  v.visit_u32("ris", ris_);
}
