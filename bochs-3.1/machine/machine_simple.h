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
//  Template-Method base for simple bare-metal machines.
//
//  Provides the common platform plumbing shared by the RISC-V and ARM64
//  virt machines:
//    - RAM aliasing (guest base -> Bochs physical RAM offset 0)
//    - a 16550/PL011-style UART window that prints THR bytes to stdout
//    - external firmware loading (raw or ELF64)
//    - byte-granular read/write with page-safe dispatch
//
//  Concrete machines only provide:
//    - ram_base(), uart_base(), machine_name()
//    - build_firmware() (the built-in reset-time image)
//    - optionally generate_dtb() and read_extra()/write_extra()
//
/////////////////////////////////////////////////////////////////////////

#ifndef BX_MACHINE_SIMPLE_H
#define BX_MACHINE_SIMPLE_H

#include "machine/machine.h"
#include "gui/gui.h"

class BX_MEM_C;

class bx_machine_simple_c : public bx_machine_c,
                            public bx_char_source_c,
                            public bx_console_sink_c {
public:
  bx_machine_simple_c(): ram_size(0), entry_point(0), dtb_addr(0),
    initrd_addr(0), initrd_size(0), cmdline_addr(0), external_firmware(false),
    mmio_trace_count(0), mmio_trace_next(0), mmio_trace_seq(0),
    uart_ier(0), uart_fcr(0), uart_lcr(0), uart_mcr(0), uart_scr(0),
    uart_rx_head(0), uart_rx_tail(0), shift_down(false),
    uart_cmd_ptr(NULL), uart_cmd_started(false), uart_cmd_hist(0),
    uart_cmd_stage(0), uart_cmd_line_active(false),
    disp_ready(false), disp_cursor_x(0), disp_cursor_y(0), disp_esc(0),
    disp_csi(0), disp_pending(false), disp_dirty(false),
    console_log_fp(NULL), console_log_cnt(0) {}
  virtual ~bx_machine_simple_c() {}

  const char *name() const { return machine_name(); }

  void init(BX_MEM_C *mem);
  void reset(unsigned type);
  void register_state() {}
  void after_restore_state() {}
  void snapshot_state(bx_state_visitor_c &v) override;

  bool read_phys(bx_phy_address addr, unsigned len, void *buf);
  bool write_phys(bx_phy_address addr, unsigned len, const void *buf);
  bx_device_bus_c &mmio_bus() { return device_bus_; }
  bx_device_bus_c *device_bus() override { return &device_bus_; }

  bx_address debug_ram_base() const { return (bx_address) ram_base(); }
  Bit64u debug_ram_size() const { return ram_size; }
  bx_address debug_uart_base() const { return (bx_address) uart_base(); }

  unsigned debug_mmio_count() const { return mmio_trace_count; }
  bool debug_mmio_get(unsigned i, Bit64u *seq, bx_phy_address *addr,
                      unsigned *len, bool *is_write, Bit64u *val) const;
  void debug_mmio_clear() {
    mmio_trace_count = 0;
    mmio_trace_next = 0;
  }
  void debug_dump_uart(char *buf, unsigned size) const;

  void set_irq(unsigned line, unsigned type, bool level) {
    (void) line; (void) type; (void) level;
  }

  // Character interfaces used by reusable UART devices (PL011).
  bool char_available() override { return uart_rx_available(); }
  bool char_pop(Bit8u *ch) override { return uart_rx_pop(ch); }
  void console_write(Bit8u ch) override { console_output(ch); }

  void init_display();
  void gui_poll();
  bool display_expose(unsigned x, unsigned y, unsigned w, unsigned h);
  void cpu_idle();
  bool host_key(Bit32u key);
  // Emit one byte on the host text console (used by PL011 and other UARTs).
  void console_putc(Bit8u ch) { console_output(ch); }

  bx_address get_reset_vector() const {
    return entry_point ? (bx_address) entry_point : (bx_address) ram_base();
  }
  bx_address get_dtb_address() const { return (bx_address) dtb_addr; }
  // Physical address of the boot command line (used by ISA resets that pass
  // a command-line pointer in a register, e.g. LoongArch a1).
  bx_address get_boot_cmdline() const { return (bx_address) cmdline_addr; }

protected:
  virtual Bit64u ram_base() const = 0;
  virtual Bit64u uart_base() const = 0;
  virtual const char *machine_name() const = 0;

  void debug_mmio_record(bx_phy_address addr, unsigned len, bool is_write,
                         const Bit8u *data);
  virtual void build_firmware(Bit8u *ram, int &size) = 0;
  // Register platform devices on mmio_bus().  Called before generate_dtb()
  // so the device tree can derive addresses/sizes/IRQs from the bus.
  virtual void init_devices() {}

  // Map a kernel virtual load address to the machine's physical address
  // space.  Identity for most machines; LoongArch strips the DMW bits.
  virtual Bit64u normalize_addr(Bit64u addr) const { return addr; }

  // Optional device-tree generation (implemented by RISC-V virt).
  virtual bool generate_dtb() { return false; }

  // UART interrupt line (overridden by machines that route it to a PIC/PLIC).
  virtual void uart_set_irq(bool level) { (void) level; }


  virtual bool read_extra(Bit64u addr, Bit8u *v) {
    (void) addr; (void) v; return false;
  }
  virtual bool write_extra(Bit64u addr, Bit8u v) {
    (void) addr; (void) v; return false;
  }

  // Console input FIFO shared by the UART front-ends.
  bool uart_rx_available() const {
    return uart_rx_head != uart_rx_tail;
  }
  bool uart_rx_pop(Bit8u *ch) {
    if (uart_rx_head == uart_rx_tail) return false;
    *ch = uart_rx_buf[uart_rx_tail & (sizeof(uart_rx_buf) - 1)];
    uart_rx_tail++;
    uart_update_irq();
    return true;
  }
  virtual void uart_rx_notify() {}

  void write_ram(Bit64u offset, const Bit8u *data, unsigned len);
  void zero_ram(Bit64u offset, Bit64u len);

  Bit64u ram_size;
  Bit64u entry_point;
  Bit64u dtb_addr;
  Bit64u initrd_addr;
  Bit64u initrd_size;
  Bit64u cmdline_addr;
  bool external_firmware;

private:
  bool load_external_firmware();
  bool load_external_initrd();
  bool load_raw(const Bit8u *buf, unsigned size, Bit64u addr);
  bool load_elf(const Bit8u *buf, unsigned size);

  bool ram_ptr(Bit64u addr, Bit8u **ptr);
  bool read_byte(Bit64u addr, Bit8u *v);
  bool write_byte(Bit64u addr, Bit8u v);

  // Debugger MMIO trace ring (non-RAM accesses only).
  enum { BX_DEBUG_MMIO_MAX = 64 };
  struct debug_mmio_t {
    Bit64u seq;
    bx_phy_address addr;
    unsigned len;
    bool is_write;
    Bit64u val;
  };
  debug_mmio_t mmio_trace[BX_DEBUG_MMIO_MAX];
  unsigned mmio_trace_count;
  unsigned mmio_trace_next;
  Bit64u mmio_trace_seq;

  // Minimal 16550 state.  The transmitter is modelled as "always ready":
  // the char is emitted immediately and THRE/TEMT stay set.  The THR-empty
  // interrupt is what lets Linux's interrupt-driven tty path drain a write
  // larger than one FIFO load.
  Bit8u uart_ier, uart_fcr, uart_lcr, uart_mcr, uart_scr;
  void uart_update_irq();
  void uart_reset();
  // Console input: host keys are translated to characters and queued in a
  // small 16550 receive FIFO.
  Bit8u uart_rx_buf[64];
  unsigned uart_rx_head, uart_rx_tail;
  bool shift_down;
  void uart_rx_push(Bit8u ch);
  // Streamed test-harness command injection (BOCHS_UART_CMD): a newline
  // separated script.  "login:" feeds the user name, "Password:" feeds the
  // password, and each shell prompt feeds the next command line.
  const char *uart_cmd_ptr;
  bool uart_cmd_started;
  Bit64u uart_cmd_hist;
  int uart_cmd_stage;
  bool uart_cmd_line_active;
  void uart_cmd_watch(Bit8u ch);
  void uart_feed_line();
  void uart_feed_cmd();

  // Host-side 80x25 text console mirror fed by the UART transmitter.
  void console_output(Bit8u ch);
  void disp_putc(Bit8u ch);
  void disp_scroll();
  void disp_refresh();

  bool disp_ready;
  unsigned disp_cursor_x, disp_cursor_y;
  int disp_esc;                 // 0 normal, 1 after ESC, 2 CSI, 3 OSC
  unsigned disp_csi;            // current CSI numeric parameter
  bool disp_pending;            // text buffer changed since last render
  bool disp_dirty;              // rendered output not flushed yet
  Bit8u disp_text[80 * 25 * 2];
  Bit8u disp_old[80 * 25 * 2];
  bx_vga_tminfo_t disp_tminfo;

  // Raw UART byte stream log (host side), useful without a serial file.
  FILE *console_log_fp;
  unsigned console_log_cnt;

  // MMIO devices attached by concrete machines (virtio-mmio, ...).
  bx_device_bus_c device_bus_;
};

#endif // BX_MACHINE_SIMPLE_H
