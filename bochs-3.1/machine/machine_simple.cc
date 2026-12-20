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
/////////////////////////////////////////////////////////////////////////

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif
#include "bochs.h"
#include "param_names.h"
#include "memory/memory-bochs.h"
#include "gui/siminterface.h"
#include "machine/machine_simple.h"

#define LOG_THIS genlog->

static Bit16u rd16(const Bit8u *p) {
  return (Bit16u)(p[0] | (p[1] << 8));
}

static Bit32u rd32(const Bit8u *p) {
  return (Bit32u)p[0] | ((Bit32u)p[1] << 8) | ((Bit32u)p[2] << 16) | ((Bit32u)p[3] << 24);
}

static Bit64u rd64(const Bit8u *p) {
  return (Bit64u)rd32(p) | ((Bit64u)rd32(p + 4) << 32);
}

void bx_machine_simple_c::init(BX_MEM_C *mem)
{
  ram_size = mem->get_memory_len();
  entry_point = ram_base();
  dtb_addr = 0;
  initrd_addr = 0;
  initrd_size = 0;
  cmdline_addr = 0;
  external_firmware = false;
  uart_reset();

  BX_INFO(("%s: RAM 0x" FMT_LL "x..0x" FMT_LL "x, UART @0x" FMT_LL "x",
           machine_name(),
           (Bit64u) ram_base(),
           (Bit64u)(ram_base() + ram_size - 1),
           (Bit64u) uart_base()));

  load_external_firmware();
  load_external_initrd();
  init_devices();
  generate_dtb();

  // Platform command line.  Machines that pass it through a DTB already get
  // it from platform.bootargs; ISA resets that take a register argument
  // (LoongArch a1) use this copy in low RAM.
  const char *bootargs = SIM->get_param_string("platform.bootargs")->getptr();
  if (bootargs != NULL && bootargs[0] != 0 && ram_size > 0x1000) {
    cmdline_addr = ram_base() + 0x1000;
    write_ram(0x1000, (const Bit8u *) bootargs, (unsigned) strlen(bootargs) + 1);
    BX_INFO(("%s: boot command line @0x" FMT_LL "x", machine_name(),
             (Bit64u) cmdline_addr));
  }

  if (dtb_addr != 0) {
    BX_INFO(("%s: device tree @0x" FMT_LL "x", machine_name(), (Bit64u) dtb_addr));
  }

  // The GUI plugin is loaded before the machine is initialized, and the
  // Bochs timer system is already up at this point (bx_init_hardware()).
  init_display();
}

void bx_machine_simple_c::reset(unsigned type)
{
  UNUSED(type);
  uart_reset();
  device_bus_.reset();
  if (external_firmware) {
    // Firmware image already resides in RAM; keep it across resets.
    return;
  }

  Bit8u *ram = BX_MEM(0)->get_vector(0);
  if (ram == NULL) return;
  int n = 0;
  build_firmware(ram, n);
  BX_INFO(("%s: installed %d-byte firmware at 0x" FMT_LL "x",
           machine_name(), n, (Bit64u) ram_base()));
}

void bx_machine_simple_c::write_ram(Bit64u offset, const Bit8u *data, unsigned len)
{
  // Write directly through the RAM block map.  Do not use writePhysicalPage:
  // it applies the x86 A20 mask, which is not meaningful for non-x86
  // machines (and is zero unless the x86 reset path enabled A20).
  while (len > 0) {
    unsigned n = 4096 - (unsigned)(offset & 0xFFF);
    if (n > len) n = len;
    Bit8u *p = BX_MEM(0)->get_vector((bx_phy_address) offset);
    if (p == NULL) return;
    memcpy(p, data, n);
    offset += n; data += n; len -= n;
  }
}

void bx_machine_simple_c::zero_ram(Bit64u offset, Bit64u len)
{
  static const Bit8u zeros[4096] = { 0 };
  while (len > 0) {
    unsigned n = (len > 4096) ? 4096 : (unsigned) len;
    write_ram(offset, zeros, n);
    offset += n; len -= n;
  }
}

bool bx_machine_simple_c::load_raw(const Bit8u *buf, unsigned size, Bit64u addr)
{
  if (addr == 0) addr = ram_base();
  addr = normalize_addr(addr);
  if (addr < ram_base() || addr - ram_base() > ram_size ||
      size > ram_size - (addr - ram_base())) {
    BX_ERROR(("%s: raw firmware does not fit at 0x" FMT_LL "x", machine_name(), (Bit64u) addr));
    return false;
  }
  write_ram(addr - ram_base(), buf, size);
  entry_point = addr;
  return true;
}

bool bx_machine_simple_c::load_elf(const Bit8u *buf, unsigned size)
{
  if (size < 64) return false;
  if (buf[0] != 0x7F || buf[1] != 'E' || buf[2] != 'L' || buf[3] != 'F') return false;
  if (buf[4] != 2 || buf[5] != 1) return false; // ELF64, little-endian

  Bit64u entry = rd64(buf + 0x18);
  Bit64u phoff = rd64(buf + 0x20);
  Bit16u phentsize = rd16(buf + 0x36);
  Bit16u phnum = rd16(buf + 0x38);

  if (phoff == 0 || phentsize < 56) return false;
  if (phoff > size || (Bit64u) phnum > (size - phoff) / phentsize) return false;

  for (unsigned i = 0; i < phnum; i++) {
    Bit64u o = phoff + (Bit64u) i * phentsize;
    if (o + 56 > size) return false;

    Bit32u type = rd32(buf + o);
    if (type != 1) continue; // PT_LOAD

    Bit64u p_offset = rd64(buf + o + 8);
    Bit64u p_vaddr  = rd64(buf + o + 16);
    Bit64u p_paddr  = rd64(buf + o + 24);
    Bit64u p_filesz = rd64(buf + o + 32);
    Bit64u p_memsz  = rd64(buf + o + 40);

    if (p_offset > size || p_filesz > size - p_offset) return false;
    if (p_filesz > p_memsz) return false;

    Bit64u addr = (p_paddr != 0) ? p_paddr : (ram_base() + p_vaddr);
    addr = normalize_addr(addr);
    if (addr < ram_base() || addr - ram_base() > ram_size ||
        p_memsz > ram_size - (addr - ram_base())) {
      BX_ERROR(("%s: ELF segment does not fit at 0x" FMT_LL "x", machine_name(), (Bit64u) addr));
      return false;
    }

    if (p_filesz > 0) {
      write_ram(addr - ram_base(), buf + p_offset, (unsigned) p_filesz);
    }
    if (p_memsz > p_filesz) {
      zero_ram(addr - ram_base() + p_filesz, p_memsz - p_filesz);
    }
  }

  entry_point = normalize_addr(entry);
  return true;
}

bool bx_machine_simple_c::load_external_firmware()
{
  const char *path = SIM->get_param_string("platform.firmware")->getptr();
  if (path == NULL || path[0] == 0) return false;

  FILE *fp = fopen(path, "rb");
  if (fp == NULL) {
    BX_ERROR(("%s: cannot open firmware '%s'", machine_name(), path));
    return false;
  }

  fseek(fp, 0, SEEK_END);
  long sz = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  if (sz <= 0) { fclose(fp); return false; }

  Bit8u *buf = (Bit8u *) malloc((size_t) sz);
  if (buf == NULL) { fclose(fp); return false; }

  size_t got = fread(buf, 1, (size_t) sz, fp);
  fclose(fp);
  if (got != (size_t) sz) { free(buf); return false; }

  const char *fmt = SIM->get_param_string("platform.firmware_format")->getptr();
  bool ok;
  if (fmt != NULL && !strcmp(fmt, "elf")) {
    ok = load_elf(buf, (unsigned) sz);
  } else {
    Bit64u addr = SIM->get_param_num("platform.firmware_address")->get64();
    ok = load_raw(buf, (unsigned) sz, addr);
  }
  free(buf);

  external_firmware = ok;
  if (ok) {
    BX_INFO(("%s: loaded external firmware '%s' (%ld bytes), entry=0x" FMT_LL "x",
             machine_name(), path, sz, (Bit64u) entry_point));
  }
  return ok;
}

bool bx_machine_simple_c::load_external_initrd()
{
  const char *path = SIM->get_param_string("platform.initrd")->getptr();
  if (path == NULL || path[0] == 0) return false;

  FILE *fp = fopen(path, "rb");
  if (fp == NULL) {
    BX_ERROR(("%s: cannot open initrd '%s'", machine_name(), path));
    return false;
  }

  fseek(fp, 0, SEEK_END);
  long sz = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  if (sz <= 0) { fclose(fp); return false; }

  Bit64u addr = SIM->get_param_num("platform.initrd_address")->get64();
  if (addr == 0) {
    // Default: halfway through RAM, 64K aligned.
    addr = ram_base() + (ram_size / 2);
    addr &= ~BX_CONST64(0xFFFF);
  }
  if (addr < ram_base() || (addr + (Bit64u) sz) > (ram_base() + ram_size)) {
    BX_ERROR(("%s: initrd does not fit at 0x" FMT_LL "x", machine_name(), (Bit64u) addr));
    fclose(fp);
    return false;
  }

  Bit8u *buf = (Bit8u *) malloc((size_t) sz);
  if (buf == NULL) { fclose(fp); return false; }
  size_t got = fread(buf, 1, (size_t) sz, fp);
  fclose(fp);
  if (got != (size_t) sz) { free(buf); return false; }

  write_ram(addr - ram_base(), buf, (unsigned) sz);
  free(buf);

  initrd_addr = addr;
  initrd_size = (Bit64u) sz;
  BX_INFO(("%s: loaded initrd '%s' (%ld bytes) @0x" FMT_LL "x..0x" FMT_LL "x",
           machine_name(), path, sz, (Bit64u) initrd_addr,
           (Bit64u)(initrd_addr + initrd_size - 1)));
  return true;
}

bool bx_machine_simple_c::ram_ptr(Bit64u addr, Bit8u **ptr)
{
  if (addr < ram_base()) return false;
  Bit64u off = addr - ram_base();
  if (off >= ram_size) return false;
  *ptr = BX_MEM(0)->get_vector((bx_phy_address) off);
  return *ptr != NULL;
}

void bx_machine_simple_c::uart_reset()
{
  uart_ier = uart_fcr = uart_lcr = uart_mcr = uart_scr = 0;
  uart_rx_head = uart_rx_tail = 0;
  shift_down = false;
  uart_cmd_ptr = NULL;
  uart_cmd_started = false;
  uart_cmd_hist = 0;
  uart_cmd_stage = 0;
  uart_cmd_line_active = false;
  uart_set_irq(false);
}

void bx_machine_simple_c::uart_update_irq()
{
  // RX data available (IER.RDI) takes priority over THR-empty (IER.THRI).
  bool rx = (uart_rx_head != uart_rx_tail) && ((uart_ier & 0x01) != 0);
  bool tx = (uart_ier & 0x02) != 0;
  uart_set_irq(rx || tx);
}

void bx_machine_simple_c::uart_rx_push(Bit8u ch)
{
  if ((uart_rx_head - uart_rx_tail) < sizeof(uart_rx_buf)) {
    uart_rx_buf[uart_rx_head & (sizeof(uart_rx_buf) - 1)] = ch;
    uart_rx_head++;
    uart_update_irq();
    uart_rx_notify();
  }
}

void bx_machine_simple_c::uart_cmd_watch(Bit8u ch)
{
  // The command-injection harness only exists when BOCHS_UART_CMD is set;
  // skip all prompt matching on the normal execution path otherwise.
  const char *cmd_env = getenv("BOCHS_UART_CMD");
  if (cmd_env == NULL || cmd_env[0] == '\0') return;
  uart_cmd_hist = (uart_cmd_hist << 8) | ch;
  Bit8u prev = (Bit8u)(uart_cmd_hist >> 8);
  const bool prompt = ((ch == '#' || ch == '$') && (prev == '~' || prev == ']'));

  if (!uart_cmd_started) {
    const bool login =
        (uart_cmd_hist & BX_CONST64(0xFFFFFFFFFFFF)) == BX_CONST64(0x6C6F67696E3A);
    if (!login && !prompt) return;

    const char *cmd = getenv("BOCHS_UART_CMD");
    if (cmd == NULL || cmd[0] == '\0') return;
    uart_cmd_ptr = cmd;
    uart_cmd_started = true;
    uart_cmd_stage = login ? 1 : 2;
    BX_INFO(("%s: UART harness script armed at '%c'", machine_name(), ch));
    uart_feed_line();
    return;
  }

  if (uart_cmd_stage == 1) {
    const bool password =
        (uart_cmd_hist & BX_CONST64(0xFFFFFFFFFFFFFFFF)) ==
        BX_CONST64(0x50617373776F7264); // "Password"
    if (password || prompt) {
      uart_cmd_stage = 2;
      uart_feed_line();
    }
    return;
  }

  // stage 2: one command line per shell prompt.  After login the prompt
  // may be "# ", "sh-5.2#", "root@host:~#" or "[root@host ~]#", so accept
  // any '#' / '$' here instead of the stricter boot-time heuristic.
  if (ch == '#' || ch == '$') uart_feed_line();
}

void bx_machine_simple_c::uart_feed_line()
{
  if (!uart_cmd_started || uart_cmd_ptr == NULL) return;
  if (*uart_cmd_ptr == '\0') return;
  uart_cmd_line_active = true;
  uart_feed_cmd();
}

void bx_machine_simple_c::uart_feed_cmd()
{
  if (!uart_cmd_started || !uart_cmd_line_active || uart_cmd_ptr == NULL) return;
  // Feed one line at a time.  Fill at most half of the RX FIFO so the guest
  // always sees data; read_byte() refills when the FIFO drains.
  while ((uart_rx_head - uart_rx_tail) < sizeof(uart_rx_buf) / 2) {
    char c = *uart_cmd_ptr;
    if (c == '\0') {
      uart_rx_push('\r');
      uart_cmd_line_active = false;
      break;
    }
    uart_cmd_ptr++;
    if (c == '\r' || c == '\n') {
      uart_rx_push('\r');
      if (c == '\r' && *uart_cmd_ptr == '\n') uart_cmd_ptr++;
      uart_cmd_line_active = false;
      break;
    }
    uart_rx_push((Bit8u)c);
  }
}

bool bx_machine_simple_c::host_key(Bit32u key)
{
  bool released = (key & BX_KEY_RELEASED) != 0;
  Bit32u k = key & ~BX_KEY_RELEASED;
  Bit8u ch = 0;

  if (k == BX_KEY_SHIFT_L || k == BX_KEY_SHIFT_R) {
    shift_down = !released;
    return true;
  }
  if (released) return true;

  if (k >= BX_KEY_A && k <= BX_KEY_Z) {
    ch = (Bit8u)('a' + (k - BX_KEY_A));
  } else if (k >= BX_KEY_0 && k <= BX_KEY_9) {
    ch = (Bit8u)('0' + (k - BX_KEY_0));
  } else {
    switch (k) {
      case BX_KEY_SPACE:     ch = ' ';  break;
      case BX_KEY_ENTER:
      case BX_KEY_KP_ENTER:  ch = '\r'; break;
      case BX_KEY_BACKSPACE: ch = 0x7F; break;
      case BX_KEY_TAB:       ch = '\t'; break;
      case BX_KEY_MINUS:     ch = '-';  break;
      case BX_KEY_PERIOD:    ch = '.';  break;
      case BX_KEY_SLASH:     ch = '/';  break;
      case BX_KEY_SEMICOLON: ch = ';';  break;
      case BX_KEY_EQUALS:    ch = '=';  break;
      default: return true;
    }
  }
  if (shift_down && ch >= 'a' && ch <= 'z') ch = (Bit8u)(ch - 32);
  uart_rx_push(ch);
  return true;
}

void bx_machine_simple_c::init_display()
{
  if (console_log_fp == NULL) {
    char fn[512];
    const char *dir = "logs";
    if (SIM != NULL) {
      bx_param_string_c *p = SIM->get_param_string("platform.console_dir");
      if (p != NULL && !p->isempty()) dir = p->getptr();
    }
#ifdef WIN32
    (void) _mkdir(dir);
#else
    (void) mkdir(dir, 0777);
#endif
    snprintf(fn, sizeof(fn), "%s/bochs-console-%s.log", dir, machine_name());
    console_log_fp = fopen(fn, "wb");
    if (console_log_fp == NULL) {
      // Fall back to the working directory if the log dir is not writable.
      snprintf(fn, sizeof(fn), "bochs-console-%s.log", machine_name());
      console_log_fp = fopen(fn, "wb");
    }
  }
  if (bx_gui == NULL) return;

  // x86 starts the display library from the VGA device.  Non-x86 machines
  // have no VGA device, so this is the only place the window is created.
  static bool gui_inited = false;
  if (!gui_inited) {
    int argc = 1;
    char *argv[16];
    memset(argv, 0, sizeof(argv));
    argv[0] = (char *) "bochs";
    const char *options = SIM->get_param_string(BXPN_DISPLAYLIB_OPTIONS)->getptr();
    argc = SIM->split_option_list("Display library options", options, &argv[1], 15) + 1;
    bx_gui->init(argc, argv, 1024, 768, 32, 32);
    for (int i = 1; i < argc; i++) {
      if (argv[i] != NULL) { free(argv[i]); argv[i] = NULL; }
    }
    gui_inited = true;
  }

  // 80x25 text console: 640x400 pixels, 8x16 font, text mode.
  bx_gui->dimension_update(640, 400, 16, 8, 8);

  // Standard VGA text palette (draw_char() indexes this table).
  static const Bit8u pal[16][3] = {
    {   0,   0,   0 }, {   0,   0, 170 }, {   0, 170,   0 }, {   0, 170, 170 },
    { 170,   0,   0 }, { 170,   0, 170 }, { 170,  85,   0 }, { 170, 170, 170 },
    {  85,  85,  85 }, {  85,  85, 255 }, {  85, 255,  85 }, {  85, 255, 255 },
    { 255,  85,  85 }, { 255,  85, 255 }, { 255, 255,  85 }, { 255, 255, 255 }
  };
  for (int i = 0; i < 16; i++) {
    bx_gui->palette_change_common((Bit8u) i, pal[i][0], pal[i][1], pal[i][2]);
  }

  memset(&disp_tminfo, 0, sizeof(disp_tminfo));
  disp_tminfo.line_offset = 80 * 2;
  disp_tminfo.line_compare = 0x3ff;
  disp_tminfo.cs_start = 0x0e;
  disp_tminfo.cs_end = 0x0f;
  for (int i = 0; i < 16; i++) disp_tminfo.actl_palette[i] = (Bit8u) i;
  disp_tminfo.blink_flags = BX_TEXT_BLINK_MODE | BX_TEXT_BLINK_STATE;

  for (unsigned i = 0; i < 80 * 25; i++) {
    disp_text[i * 2] = ' ';
    disp_text[i * 2 + 1] = 0x07;
  }
  memset(disp_old, 0xff, sizeof(disp_old));
  disp_cursor_x = disp_cursor_y = 0;
  disp_esc = 0;
  disp_csi = 0;
  disp_pending = true;
  disp_dirty = false;
  disp_ready = true;

  // Initial full repaint (all cells differ from the 0xff snapshot).
  disp_refresh();
  bx_gui->flush();
  disp_dirty = false;

  BX_INFO(("%s: attached 80x25 host text console to the Bochs GUI",
           machine_name()));
}

void bx_machine_simple_c::gui_poll()
{
  if (bx_gui == NULL) return;
  bx_gui->handle_events();
  if (disp_pending) disp_refresh();
  if (disp_dirty) {
    bx_gui->flush();
    disp_dirty = false;
  }
}

bool bx_machine_simple_c::display_expose(unsigned x, unsigned y,
                                         unsigned w, unsigned h)
{
  (void) x; (void) y; (void) w; (void) h;
  if (!disp_ready || bx_gui == NULL) return true;

  // The window only holds the pixels painted by draw_char(); unlike the VGA
  // path there is no framebuffer to re-blit.  Invalidate the comparison
  // snapshot so the next text_update_common() repaints every cell.
  memset(disp_old, 0xff, sizeof(disp_old));
  disp_refresh();
  bx_gui->flush();
  disp_dirty = false;
  return true;
}

void bx_machine_simple_c::cpu_idle()
{
  // WFI/idle path: keep the window responsive and let host wall time pass
  // (mtime is host-time based on the virt machines, so timers advance).
  gui_poll();
  msleep(1);
}

void bx_machine_simple_c::disp_scroll()
{
  // Shift only the guest-side text buffer.  disp_old is left stale so the
  // next text_update_common() repaints the whole screen: the host window is
  // a pixel bitmap and does not scroll by itself.
  memmove(disp_text, disp_text + 80 * 2, 80 * 2 * 24);
  for (unsigned i = 0; i < 80; i++) {
    disp_text[(24 * 80 + i) * 2] = ' ';
    disp_text[(24 * 80 + i) * 2 + 1] = 0x07;
  }
}

void bx_machine_simple_c::disp_refresh()
{
  if (!disp_ready || bx_gui == NULL) return;
  unsigned cx = (disp_cursor_x < 80) ? disp_cursor_x : 79;
  unsigned cy = (disp_cursor_y < 25) ? disp_cursor_y : 24;
  Bit16u cur = (Bit16u)(cy * 80 * 2 + cx * 2);
  bx_gui->text_update_common(disp_old, disp_text, cur, &disp_tminfo);
  memcpy(disp_old, disp_text, sizeof(disp_text));
  disp_pending = false;
  disp_dirty = true;
}

void bx_machine_simple_c::disp_putc(Bit8u ch)
{
  switch (ch) {
    case '\r':
      disp_cursor_x = 0;
      break;
    case '\n':
      disp_cursor_y++;
      break;
    case '\b':
      if (disp_cursor_x > 0) disp_cursor_x--;
      break;
    case '\t':
      disp_cursor_x = (disp_cursor_x + 8) & ~7u;
      if (disp_cursor_x >= 80) { disp_cursor_x = 0; disp_cursor_y++; }
      break;
    default:
      if (ch < 0x20) return;
      if (disp_cursor_x < 80 && disp_cursor_y < 25) {
        unsigned off = (disp_cursor_y * 80 + disp_cursor_x) * 2;
        disp_text[off] = ch;
        disp_text[off + 1] = 0x07;
        if (++disp_cursor_x >= 80) { disp_cursor_x = 0; disp_cursor_y++; }
      }
      break;
  }
  if (disp_cursor_y >= 25) {
    disp_scroll();
    disp_cursor_y = 24;
  }
  disp_pending = true;
}

void bx_machine_simple_c::console_output(Bit8u ch)
{
  if (console_log_fp != NULL) {
    fputc(ch, console_log_fp);
    if (ch == '\n' || (console_log_cnt++ & 0x7F) == 0) fflush(console_log_fp);
  }
  if (!disp_ready) return;

  // Skip ANSI/VT escape sequences so coloured systemd/kernel output stays
  // readable in the text console.
  if (disp_esc == 1) {
    if (ch == '[') { disp_esc = 2; disp_csi = 0; }
    else if (ch == ']') disp_esc = 3;
    else disp_esc = 0;
    return;
  }
  if (disp_esc == 2) {          // CSI: parse simple params, apply K/J
    if (ch >= '0' && ch <= '9') {
      if (disp_csi < 1000) disp_csi = disp_csi * 10 + (unsigned)(ch - '0');
      return;
    }
    if (ch == ';' || ch == '?') return;
    if (ch >= 0x40 && ch <= 0x7e) {
      if (ch == 'K') {          // erase in line (0/2 = to end / whole line)
        unsigned row = disp_cursor_y;
        unsigned first = (disp_csi == 2) ? 0 : disp_cursor_x;
        unsigned last  = (disp_csi == 2) ? 79 : 79;
        if (row < 25) {
          for (unsigned x = first; x <= last; x++) {
            disp_text[(row * 80 + x) * 2] = ' ';
            disp_text[(row * 80 + x) * 2 + 1] = 0x07;
          }
          disp_pending = true;
        }
      } else if (ch == 'J' && disp_csi == 2) { // erase entire screen
        for (unsigned i = 0; i < 80 * 25; i++) {
          disp_text[i * 2] = ' ';
          disp_text[i * 2 + 1] = 0x07;
        }
        disp_cursor_x = disp_cursor_y = 0;
        disp_pending = true;
      } else if (ch == 'H') {   // cursor home
        disp_cursor_x = disp_cursor_y = 0;
      }
      disp_esc = 0;
      disp_csi = 0;
    }
    return;
  }
  if (disp_esc == 3) {          // OSC: consume until BEL or ESC
    if (ch == 0x07) disp_esc = 0;
    else if (ch == 0x1b) disp_esc = 1;
    return;
  }
  if (ch == 0x1b) { disp_esc = 1; return; }

  disp_putc(ch);
}


bool bx_machine_simple_c::read_byte(Bit64u addr, Bit8u *v)
{
  Bit8u *p;
  if (ram_ptr(addr, &p)) { *v = *p; return true; }
  // Machine-specific MMIO (e.g. PL011) takes precedence over the generic
  // 16550 model below.
  if (read_extra(addr, v)) return true;
  if (addr >= uart_base() && addr < uart_base() + 0x1000) {
    unsigned off = (unsigned)(addr - uart_base());
    if ((uart_lcr & 0x80) && off < 2) { // DLAB affects only DLL/DLM
      *v = (off == 1) ? 0 : 1; // divisor = 1
      return true;
    }
    switch (off) {
      case 0: // RBR: pop one received character
        if (uart_rx_head != uart_rx_tail) {
          *v = uart_rx_buf[uart_rx_tail & (sizeof(uart_rx_buf) - 1)];
          uart_rx_tail++;
          uart_update_irq();
          uart_feed_cmd();
        } else {
          *v = 0;
        }
        break;
      case 1: *v = uart_ier; break;
      case 2: { // IIR: RX data available has priority over THR-empty
        bool rx = (uart_rx_head != uart_rx_tail) && (uart_ier & 0x01);
        if (rx)                      *v = (Bit8u)((uart_fcr & 1) ? 0xC4 : 0x04);
        else if ((uart_ier & 0x02))  *v = (Bit8u)((uart_fcr & 1) ? 0xC2 : 0x02);
        else                         *v = (Bit8u)((uart_fcr & 1) ? 0xC1 : 0x01);
        break;
      }
      case 3: *v = uart_lcr; break;
      case 4: *v = uart_mcr; break;
      case 5: // LSR: THRE | TEMT | DR when RX data is pending
        *v = (Bit8u)(0x60 | ((uart_rx_head != uart_rx_tail) ? 0x01 : 0x00));
        break;
      case 6: *v = 0xB0; break;                  // MSR: CTS | DSR | DCD
      case 7: *v = uart_scr; break;
      default: *v = 0; break;
    }
    return true;
  }
  return read_extra(addr, v);
}

bool bx_machine_simple_c::write_byte(Bit64u addr, Bit8u v)
{
  Bit8u *p;
  if (ram_ptr(addr, &p)) { *p = v; return true; }
  if (write_extra(addr, v)) return true;
  if (addr >= uart_base() && addr < uart_base() + 0x1000) {
    unsigned off = (unsigned)(addr - uart_base());
    if ((uart_lcr & 0x80) && off < 2) return true; // DLAB: divisor writes ignored
    switch (off) {
      case 0:
        putchar(v); fflush(stdout);
        console_output(v);
        uart_cmd_watch(v);
        uart_update_irq();            // THR refilled/empty -> re-arm THRE
        break;
      case 1: uart_ier = v; uart_update_irq(); break;
      case 2: uart_fcr = v; break;
      case 3: uart_lcr = v; break;
      case 4: uart_mcr = v; break;
      case 7: uart_scr = v; break;
      default: break;
    }
    return true;
  }
  return write_extra(addr, v);
}

void bx_machine_simple_c::debug_mmio_record(bx_phy_address addr, unsigned len,
                                            bool is_write, const Bit8u *data)
{
  debug_mmio_t &e = mmio_trace[mmio_trace_next];
  e.seq = ++mmio_trace_seq;
  e.addr = addr;
  e.len = len;
  e.is_write = is_write;
  Bit64u val = 0;
  unsigned n = (len > 8) ? 8 : len;
  for (unsigned i = 0; i < n; i++) {
    val |= (Bit64u) data[i] << (8 * i);
  }
  e.val = val;
  mmio_trace_next = (mmio_trace_next + 1) % BX_DEBUG_MMIO_MAX;
  if (mmio_trace_count < BX_DEBUG_MMIO_MAX) mmio_trace_count++;
}

bool bx_machine_simple_c::debug_mmio_get(unsigned i, Bit64u *seq,
                                         bx_phy_address *addr, unsigned *len,
                                         bool *is_write, Bit64u *val) const
{
  if (i >= mmio_trace_count) return false;
  unsigned idx = (mmio_trace_count < BX_DEBUG_MMIO_MAX)
                   ? i : (mmio_trace_next + i) % BX_DEBUG_MMIO_MAX;
  const debug_mmio_t &e = mmio_trace[idx];
  *seq = e.seq;
  *addr = e.addr;
  *len = e.len;
  *is_write = e.is_write;
  *val = e.val;
  return true;
}

void bx_machine_simple_c::debug_dump_uart(char *buf, unsigned size) const
{
  snprintf(buf, size,
           "UART16550: IER=0x%02x FCR=0x%02x LCR=0x%02x MCR=0x%02x"
           " SCR=0x%02x rx_fifo=%u\n",
           uart_ier, uart_fcr, uart_lcr, uart_mcr, uart_scr,
           (unsigned)(uart_rx_head - uart_rx_tail));
}

bool bx_machine_simple_c::read_phys(bx_phy_address addr, unsigned len, void *buf)
{
  Bit8u *p = (Bit8u *) buf;

  debug_watch_check(addr, len, false);

  // Fast path for guest RAM (PTEs, kernel data, initramfs).
  if (addr >= ram_base() && (Bit64u) addr - ram_base() <= ram_size &&
      len <= ram_size - ((Bit64u) addr - ram_base())) {
    Bit64u a = (Bit64u) addr;
    while (len > 0) {
      Bit64u off = a - ram_base();
      unsigned n = 0x10000u - (unsigned)(off & 0xFFFF);
      if (n > len) n = len;
      Bit8u *src = BX_MEM(0)->get_vector((bx_phy_address) off);
      if (src == NULL) return false;
      memcpy(p, src, n);
      a += n; p += n; len -= n;
    }
    return true;
  }

  // Attached MMIO devices (motherboard bus) take precedence over the
  // legacy read_extra() byte dispatch.
  Bit8u bus_buf[16];
  if (len <= sizeof(bus_buf) && device_bus_.read((Bit64u) addr, len, bus_buf)) {
    memcpy(p, bus_buf, len);
    debug_mmio_record(addr, len, false, p);
    return true;
  }

  for (unsigned i = 0; i < len; i++) {
    if (!read_byte((Bit64u) addr + i, &p[i])) return false;
  }
  debug_mmio_record(addr, len, false, p);
  return true;
}

void bx_machine_simple_c::snapshot_state(bx_state_visitor_c &v)
{
  v.visit_u64("entry_point", entry_point);
  v.visit_u64("dtb_addr", dtb_addr);
  v.visit_u64("initrd_addr", initrd_addr);
  v.visit_u64("initrd_size", initrd_size);
  v.visit_u64("cmdline_addr", cmdline_addr);
  v.visit_flag("external_firmware", external_firmware);

  // Guest RAM: page chunks keep BX_MEM blocks independent.
  for (Bit64u off = 0; off < ram_size; off += 0x1000) {
    unsigned n = 0x1000;
    if (off + n > ram_size) n = (unsigned)(ram_size - off);
    Bit8u *p = BX_MEM(0)->get_vector((bx_phy_address) off);
    if (p == NULL) return;
    v.visit_bytes("ram", p, n);
  }

  v.visit_u8("uart_ier", uart_ier);
  v.visit_u8("uart_fcr", uart_fcr);
  v.visit_u8("uart_lcr", uart_lcr);
  v.visit_u8("uart_mcr", uart_mcr);
  v.visit_u8("uart_scr", uart_scr);
  v.visit_bytes("uart_rx", uart_rx_buf, sizeof(uart_rx_buf));
  Bit32u rx_head = uart_rx_head, rx_tail = uart_rx_tail;
  v.visit_u32("uart_rx_head", rx_head);
  v.visit_u32("uart_rx_tail", rx_tail);
  uart_rx_head = rx_head;
  uart_rx_tail = rx_tail;
  v.visit_flag("shift_down", shift_down);

  v.visit_flag("uart_cmd_started", uart_cmd_started);
  v.visit_u64("uart_cmd_hist", uart_cmd_hist);
  Bit32u cmd_stage = (Bit32u) uart_cmd_stage;
  v.visit_u32("uart_cmd_stage", cmd_stage);
  uart_cmd_stage = (int) cmd_stage;
  v.visit_flag("uart_cmd_line_active", uart_cmd_line_active);
  Bit64u cmd_off = 0;
  const char *cmd_base = getenv("BOCHS_UART_CMD");
  if (cmd_base != NULL && uart_cmd_ptr != NULL &&
      uart_cmd_ptr >= cmd_base &&
      uart_cmd_ptr <= cmd_base + strlen(cmd_base)) {
    cmd_off = (Bit64u)(uart_cmd_ptr - cmd_base);
  }
  v.visit_u64("uart_cmd_off", cmd_off);
  if (v.loading()) {
    cmd_base = getenv("BOCHS_UART_CMD");
    if (uart_cmd_started && cmd_base != NULL &&
        cmd_off <= strlen(cmd_base)) {
      uart_cmd_ptr = cmd_base + cmd_off;
    } else {
      uart_cmd_started = false;
      uart_cmd_ptr = NULL;
    }
  }

  v.visit_bytes("disp_text", disp_text, sizeof(disp_text));
  Bit32u cursor_x = disp_cursor_x, cursor_y = disp_cursor_y;
  v.visit_u32("disp_cursor_x", cursor_x);
  v.visit_u32("disp_cursor_y", cursor_y);
  disp_cursor_x = cursor_x;
  disp_cursor_y = cursor_y;
  Bit32u esc = (Bit32u) disp_esc, csi = disp_csi;
  v.visit_u32("disp_esc", esc);
  v.visit_u32("disp_csi", csi);
  disp_esc = (int) esc;
  disp_csi = csi;
  v.visit_flag("disp_ready", disp_ready);
  if (v.loading()) {
    if (disp_cursor_x >= 80) disp_cursor_x = 79;
    if (disp_cursor_y >= 25) disp_cursor_y = 24;
    memset(disp_old, 0xff, sizeof(disp_old));
    disp_pending = true;
  }

  device_bus_.snapshot(v);
}

bool bx_machine_simple_c::write_phys(bx_phy_address addr, unsigned len, const void *buf)
{
  const Bit8u *p = (const Bit8u *) buf;

  debug_watch_check(addr, len, true);

  // Fast path for guest RAM.
  if (addr >= ram_base() && (Bit64u) addr - ram_base() <= ram_size &&
      len <= ram_size - ((Bit64u) addr - ram_base())) {
    Bit64u a = (Bit64u) addr;
    while (len > 0) {
      Bit64u off = a - ram_base();
      unsigned n = 0x10000u - (unsigned)(off & 0xFFFF);
      if (n > len) n = len;
      Bit8u *dst = BX_MEM(0)->get_vector((bx_phy_address) off);
      if (dst == NULL) return false;
      memcpy(dst, p, n);
      a += n; p += n; len -= n;
    }
    return true;
  }

  Bit8u bus_buf[16];
  if (len <= sizeof(bus_buf)) {
    memcpy(bus_buf, p, len);
    if (device_bus_.write((Bit64u) addr, len, bus_buf)) {
      debug_mmio_record(addr, len, true, bus_buf);
      return true;
    }
  }

  for (unsigned i = 0; i < len; i++) {
    if (!write_byte((Bit64u) addr + i, p[i])) return false;
  }
  debug_mmio_record(addr, len, true, p);
  return true;
}
