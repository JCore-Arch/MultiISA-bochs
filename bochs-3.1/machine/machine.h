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
//  Machine / platform abstraction layer.
//
//  A "machine" owns a coherent set of platform devices: memory map,
//  interrupt controller, timers, firmware loading, boot protocol and the
//  device bus.  Today we have the x86 PC (i440FX/PIIX) and a minimal
//  RISC-V virt machine; future machines (virt_arm, virt_loong) implement
//  this same interface.
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_MACHINE_H
#define BX_MACHINE_H

#include "config.h"
#include "machine/device.h"
#include "machine/capability.h"

class BX_MEM_C;
class bx_machine_c;

// Active machine model, set by bx_machine_init() during startup.
extern bx_machine_c *bx_machine;

typedef bx_machine_c *(*bx_machine_factory_t)();

// ---------------------------------------------------------------------
// Registry / abstract factory for machine models
// ---------------------------------------------------------------------
class bx_machine_registry_c {
public:
  bx_machine_registry_c();

  void add(const char *name, bx_machine_factory_t factory);
  bool has(const char *name) const;
  bx_machine_c *create(const char *name) const;

  unsigned size() const { return count; }
  const char *name_at(unsigned i) const {
    return (i < count) ? entries[i].name : NULL;
  }

private:
  struct entry {
    const char *name;
    bx_machine_factory_t factory;
  };
  entry entries[16];
  unsigned count;
};

extern bx_machine_registry_c bx_machine_registry;

class bx_machine_c : public bx_physmem_c {
public:
  bx_machine_c();
  virtual ~bx_machine_c() {}

  virtual const char *name() const = 0;
  // Board composition: a machine exposes its MMIO bus and physical memory
  // to devices.  x86 keeps its native device tree and returns NULL for the
  // generic bus.
  virtual bx_device_bus_c *device_bus() { return NULL; }
  virtual bx_physmem_c *physmem() { return this; }

  // --- lifecycle -------------------------------------------------------
  virtual void init(BX_MEM_C *mem) = 0;
  virtual void reset(unsigned type) = 0;
  virtual void register_state() = 0;
  virtual void after_restore_state() = 0;
  // Object-graph snapshot of RAM, platform devices and controller state.
  virtual void snapshot_state(bx_state_visitor_c &v) { (void) v; }

  // Platform firmware images (x86 PC: system BIOS and option ROMs).
  // Machines that install firmware in init()/reset() keep this no-op.
  virtual void load_firmware(BX_MEM_C *mem) { (void) mem; }

  // Release platform resources.  The ISA backend is shut down separately.
  virtual void shutdown() {}

  // --- physical memory / MMIO access -----------------------------------
  // Used by ISA backends that do not go through the x86 memory helpers.
  // Returns false when the address is not backed by this machine.
  virtual bool read_phys(bx_phy_address addr, unsigned len, void *buf) = 0;
  virtual bool write_phys(bx_phy_address addr, unsigned len, const void *buf) = 0;

  // --- debugger physical watchpoints -----------------------------------
  // Every non-x86 guest access funnels through read_phys/write_phys, so
  // machine implementations call debug_watch_check() there.  The debugger
  // owns the watch list; the interpreter loop stops when a hit is pending.
  enum { BX_DEBUG_WATCH_MAX = 16 };

  void debug_watch_clear();
  bool debug_watch_add(bool is_write, bx_phy_address addr, unsigned len);
  bool debug_watch_remove(bx_phy_address addr);
  unsigned debug_watch_count() const { return watch_count; }
  bool debug_watch_get(unsigned i, bool *is_write, bx_phy_address *addr,
                       unsigned *len) const;
  unsigned debug_watch_hits(unsigned i) const {
    return (i < watch_count) ? watches[i].hits : 0;
  }
  // Debugger memory reads/writes must not trigger the guest's watchpoints.
  void debug_watch_suppress(bool on) {
    if (on) watch_suppress++; else if (watch_suppress > 0) watch_suppress--;
  }
  bool debug_watch_check(bx_phy_address addr, unsigned len, bool is_write);
  // "watch continue" keeps the list active but suppresses the stop.
  void debug_watch_set_stop(bool stop) {
    watch_stop = stop;
    if (stop) watch_hit_valid = false;
  }
  bool debug_watch_pending() const { return watch_hit_valid && watch_stop; }
  bool debug_watch_take_hit(bool *is_write, bx_phy_address *addr, unsigned *len);

  // --- debugger device observation -------------------------------------
  // MMIO trace ring: last non-RAM accesses (addr/len/value/direction).
  virtual unsigned debug_mmio_count() const { return 0; }
  virtual bool debug_mmio_get(unsigned i, Bit64u *seq, bx_phy_address *addr,
                              unsigned *len, bool *is_write,
                              Bit64u *val) const {
    (void) i; (void) seq; (void) addr; (void) len; (void) is_write; (void) val;
    return false;
  }
  virtual void debug_mmio_clear() {}
  // Human-readable UART register snapshot (empty when not applicable).
  virtual void debug_dump_uart(char *buf, unsigned size) const {
    if (size != 0) buf[0] = 0;
  }

  // Device-specific register dump for 'info device <name>'.  Returns false
  // when the machine has no state for that device name.
  virtual bool debug_dump_device(const char *name, char *buf,
                                 unsigned size) const {
    (void) name;
    if (size != 0) buf[0] = 0;
    return false;
  }

  // --- debugger IRQ trace ----------------------------------------------
  // Recent level/ack/eoi events.  Sources call debug_irq_record() when a
  // line changes or the controller acknowledges/completes an interrupt.
  enum { BX_DEBUG_IRQ_MAX = 64 };
  void debug_irq_record(const char *source, unsigned line, unsigned type,
                        bool level);
  unsigned debug_irq_count() const { return irq_trace_count; }
  bool debug_irq_get(unsigned i, Bit64u *seq, const char **source,
                     unsigned *line, unsigned *type, bool *level) const;
  void debug_irq_clear();


  // --- debugger device map ---------------------------------------------
  // Machine-level introspection used by 'info device' on non-x86 backends.
  virtual bx_address debug_ram_base() const { return 0; }
  virtual Bit64u debug_ram_size() const { return 0; }
  virtual bx_address debug_uart_base() const { return 0; }
  virtual const char *debug_extra_devices() const { return NULL; }

  // --- interrupt wiring ------------------------------------------------
  virtual void set_irq(unsigned line, unsigned type, bool level) = 0;

  // --- platform capabilities -------------------------------------------
  // Machines register the optional services they provide.  ISA backends
  // query by interface type; a missing capability stays a no-op instead of
  // adding ISA-named virtuals to this base class.
  enum { BX_MAX_CAPABILITIES = 8 };

  void register_capability(bx_capability_c *cap);
  unsigned capability_count() const { return capability_count_; }
  bx_capability_c *capability(unsigned i) const {
    return (i < capability_count_) ? capabilities_[i] : NULL;
  }

  template <class C>
  C *cap() const {
    for (unsigned i = 0; i < capability_count_; i++) {
      if (capabilities_[i]->kind() == C::capability_kind()) {
        return static_cast<C *>(capabilities_[i]);
      }
    }
    return NULL;
  }

  // Host keyboard input for machines with a text console instead of a
  // keyboard controller.  Return true when the key was consumed.
  virtual bool host_key(Bit32u key) { (void) key; return false; }


  // --- boot information ------------------------------------------------
  // Reset vector and device-tree address handed to the firmware.
  // BX_RESET_VECTOR_UNSET means the machine did not provide a vector (the
  // ISA backend then falls back to its architectural default).  Address 0
  // is a valid reset vector and is not treated as "unset".
  enum { BX_RESET_VECTOR_UNSET = (bx_address) -1 };
  virtual bx_address get_reset_vector() const { return BX_RESET_VECTOR_UNSET; }
  virtual bx_address get_dtb_address() const { return 0; }
  // Physical address of the boot command line, for ISA resets that pass it
  // in a register (LoongArch a1).
  virtual bx_address get_boot_cmdline() const { return 0; }
  // Initial guest stack pointer for ABI startups that expect
  // [argc][argv...][NULL][envp...] at sp (LinxISA).  0 = not provided.
  virtual bx_address get_initial_sp() const { return 0; }

  // --- host display (non-x86 GUI window) -------------------------------
  // Create the Bochs display window / console mirror.  x86 uses the VGA
  // device instead, so the PC machine leaves these as no-ops.
  virtual void init_display() {}
  // Pump GUI events and flush pending screen updates (called periodically
  // from the interpreter run loop).
  virtual void gui_poll() {}
  // Repaint a machine-owned text console for an exposed GUI region.  Return
  // true when the machine handled the repaint itself; false lets the GUI
  // fall back to the VGA device (x86 PC paths).
  virtual bool display_expose(unsigned x, unsigned y, unsigned w, unsigned h) {
    (void) x; (void) y; (void) w; (void) h;
    return false;
  }
  // Called by the ISA core while it is idle (WFI) and no interrupt is
  // pending: sleep briefly on the host and keep the GUI responsive.
  virtual void cpu_idle() {}

private:
  struct debug_watch_t {
    bx_phy_address addr;
    unsigned len;
    bool is_write;
    unsigned hits;
  };
  debug_watch_t watches[BX_DEBUG_WATCH_MAX];
  unsigned watch_count;
  unsigned watch_suppress;
  bool watch_stop;
  bool watch_hit_valid;
  bool watch_hit_write;
  bx_phy_address watch_hit_addr;
  unsigned watch_hit_len;

  struct debug_irq_t {
    Bit64u seq;
    const char *source;
    unsigned line;
    unsigned type;
    bool level;
  };
  debug_irq_t irq_trace[BX_DEBUG_IRQ_MAX];
  unsigned irq_trace_count;
  unsigned irq_trace_next;
  Bit64u irq_trace_seq;

  bx_capability_c *capabilities_[BX_MAX_CAPABILITIES];
  unsigned capability_count_;
};

// factories / selection
bx_machine_c *bx_machine_pc_create();
bx_machine_c *bx_machine_virt_riscv_create();
bx_machine_c *bx_machine_virt_arm_create();
bx_machine_c *bx_machine_virt_loong_create();
bx_machine_c *bx_machine_virt_loong_linux_create();
bx_machine_c *bx_machine_virt_linx_create();
bool bx_machine_init(const char *name);

#endif // BX_MACHINE_H
