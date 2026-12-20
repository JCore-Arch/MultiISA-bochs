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
//  LinxISA virt machine (bring-up platform for the LX32 scalar subset).
//
//  Memory map (LinxISA virt platform layout):
//    0x00000000  RAM  (aliased to Bochs physical RAM at offset 0; keep
//                      RAM <= 256 MiB so the UART window stays outside)
//    0x10000000  linx,virt-uart (DATA @+0x0, STATUS @+0x4:
//                      TX_READY=0x1, RX_READY=0x2)
//
//  Two payload modes, chosen by the firmware ELF e_type:
//    - ET_REL kernel (official LinxISA Linux vmlinux): machine generates
//      the device tree, places a bootstrap stack and the exit trampoline
//      (C.BSTART FALL + EBREAK + C.BSTOP) exactly like the reference virt
//      layout, and reports a1=DTB / sp through get_dtb_address() /
//      get_initial_sp().  The kernel image is loaded by the ET_REL
//      loader (see load_kernel_rel()).
//    - ET_EXEC userspace (legacy ET_EXEC toolchain output): absolute addresses
//      are honored as-is, initial stack carries [argc][argv][envp] per
//      the Scrt1 contract, ACRC syscalls run against the shim below.
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "memory/memory-bochs.h"
#include "machine/machine_simple.h"

/* Minimal ELF64 definitions (MSVC has no <elf.h>). */
typedef struct {
  Bit8u  e_ident[16];
  Bit16u e_type;      // 1=ET_REL, 2=ET_EXEC
  Bit16u e_machine;
  Bit32u e_version;
  Bit64u e_entry;
  Bit64u e_phoff;
  Bit64u e_shoff;
  Bit32u e_flags;
  Bit16u e_ehsize;
  Bit16u e_phentsize;
  Bit16u e_phnum;
  Bit16u e_shentsize;
  Bit16u e_shnum;
  Bit16u e_shstrndx;
} LxElfEhdr;
#define LX_ET_REL 1
#define LX_ET_EXEC 2

typedef struct {
  Bit32u sh_name;
  Bit32u sh_type;     // 1=PROGBITS 8=NOBITS 2=SYMTAB 4=RELA
  Bit64u sh_flags;    // 0x2 = SHF_ALLOC
  Bit64u sh_addr;
  Bit64u sh_offset;
  Bit64u sh_size;
  Bit32u sh_link;
  Bit32u sh_info;
  Bit64u sh_addralign;
  Bit64u sh_entsize;
} LxElfShdr;
#define LX_SHT_PROGBITS 1
#define LX_SHT_SYMTAB   2
#define LX_SHT_RELA     4
#define LX_SHT_NOBITS   8
#define LX_SHF_ALLOC    0x2

typedef struct {
  Bit32u st_name;
  Bit8u  st_info;
  Bit8u  st_other;
  Bit16u st_shndx;
  Bit64u st_value;
  Bit64u st_size;
} LxElfSym;

typedef struct {
  Bit64u r_offset;
  Bit64u r_info;
  Bit64s r_addend;
} LxElfRela;

/* Relocation types (LLVM ELFRelocs/LinxISA.def subset). */
#define LX_R_RELATIVE     9
#define LX_R_64           10
#define LX_R_32           11

#define LOG_THIS genlog->

#define LX_RAM_BASE   BX_CONST64(0x00000000)
#define LX_UART_BASE  BX_CONST64(0x10000000)
#define LX_UART_SIZE  0x100u
#define LX_FW_BUF     0x2000

/* LinxISA virt platform layout constants */
#define LX_KERNEL_LOAD_BASE BX_CONST64(0x10000)
#define LX_BSS_BASE         BX_CONST64(0x8000)
#define LX_PE_STACK_SIZE    0x10000u
#define LX_FDT_GAP          0x1000u

/* --- firmware encoders (fields per lx_32.opc) ------------------------- */
static Bit32u lx_enc_lui(unsigned rd, Bit32u imm20)
{
  return 0x17u | (rd << 7) | (imm20 << 12);
}

static Bit32u lx_enc_addi(unsigned rd, unsigned rs, Bit32u imm12)
{
  return 0x15u | (rd << 7) | (0u << 12) | (rs << 15) | (imm12 << 20);
}

static Bit32u lx_enc_sb(unsigned val, unsigned base)
{
  return 0x59u | (val << 15) | (base << 20);
}

static Bit32u lx_enc_add_r(unsigned rd, unsigned ls, unsigned rs)
{
  return 0x05u | (rd << 7) | (0u << 12) | (ls << 15) | (rs << 20) |
         (3u << 25);
}

#define LX_ENC_ACRC   0x0000302Bu
#define LX_ENC_EBREAK 0x010102Bu

namespace {

/* Minimal flat device-tree builder (same shape as virt_arm's). */
struct fdt_builder {
  Bit8u st[8192];
  unsigned slen;
  Bit8u str[2048];
  unsigned strl;

  fdt_builder(): slen(0), strl(0) {}

  static void fdt_be32(Bit8u *p, Bit32u v) {
    p[0] = (Bit8u)(v >> 24); p[1] = (Bit8u)(v >> 16);
    p[2] = (Bit8u)(v >> 8);  p[3] = (Bit8u) v;
  }

  void pad() { while (slen & 3) st[slen++] = 0; }

  unsigned stroff(const char *s) {
    unsigned o = strl;
    while (*s) str[strl++] = (Bit8u) *s++;
    str[strl++] = 0;
    return o;
  }

  void begin(const char *name) {
    fdt_be32(st + slen, 1); slen += 4;
    while (*name) st[slen++] = (Bit8u) *name++;
    st[slen++] = 0;
    pad();
  }

  void end() { fdt_be32(st + slen, 2); slen += 4; }

  void prop(const char *name, const void *data, unsigned len) {
    fdt_be32(st + slen, 3); slen += 4;
    fdt_be32(st + slen, len); slen += 4;
    fdt_be32(st + slen, stroff(name)); slen += 4;
    if (len) memcpy(st + slen, data, len);
    slen += len;
    pad();
  }

  void prop_u32(const char *name, Bit32u v) {
    Bit8u b[4];
    fdt_be32(b, v);
    prop(name, b, 4);
  }

  void prop_u64(const char *name, Bit64u v) {
    Bit8u b[8];
    fdt_be32(b, (Bit32u)(v >> 32));
    fdt_be32(b + 4, (Bit32u) v);
    prop(name, b, 8);
  }

  void prop_str(const char *name, const char *s) {
    prop(name, s, (unsigned) strlen(s) + 1);
  }

  void prop_cells(const char *name, const Bit32u *cells, unsigned n) {
    Bit8u b[64];
    if (n > sizeof(b) / 4) n = sizeof(b) / 4;
    for (unsigned i = 0; i < n; i++) fdt_be32(b + i * 4, cells[i]);
    prop(name, b, n * 4);
  }

  unsigned build(Bit8u *out) {
    // Terminate the structure block with FDT_END.  Without it the kernel's
    // unflatten_device_tree() walks into the strings block and fails with
    // -FDT_ERR_TRUNCATED (init_IRQ then panics "No interrupt controller
    // found").
    fdt_be32(st + slen, 9); slen += 4;
    unsigned off_struct = 40 + 16;
    unsigned off_strings = off_struct + slen;
    unsigned total = off_strings + strl;

    memset(out, 0, total);
    fdt_be32(out + 0,  0xD00DFEED);
    fdt_be32(out + 4,  total);
    fdt_be32(out + 8,  off_struct);
    fdt_be32(out + 12, off_strings);
    fdt_be32(out + 16, 40);
    fdt_be32(out + 20, 17);
    fdt_be32(out + 24, 16);
    fdt_be32(out + 28, 0);
    fdt_be32(out + 32, strl);
    fdt_be32(out + 36, slen);
    memcpy(out + off_struct, st, slen);
    memcpy(out + off_strings, str, strl);
    return total;
  }
};

} // anonymous namespace

class bx_machine_virt_linx_c : public bx_machine_simple_c,
                               public bx_syscall_shim_capability_c {
public:
  bx_machine_virt_linx_c() : heap_computed(false), heap_base(0), brk_ptr(0),
    initial_sp(0), kernel_mode(false), linx_rx_head(0), linx_rx_tail(0),
    uart_cmd_ptr(NULL), uart_cmd_started(false), shift_down(false) {
    register_capability(static_cast<bx_syscall_shim_capability_c *>(this));
  }

  void init(BX_MEM_C *mem);
  bool invoke(unsigned nr, Bit64u a0, Bit64u a1, Bit64u a2,
              Bit64u a3, Bit64u a4, Bit64u a5, Bit64u *ret) override;

  // Route the UART window through read_extra/write_extra even when RAM
  // covers 0x10000000 (megs > 256): the base class RAM fast path would
  // otherwise shadow the device.
  bool read_phys(bx_phy_address addr, unsigned len, void *buf);
  bool write_phys(bx_phy_address addr, unsigned len, const void *buf);

  bx_address get_initial_sp() const { return (bx_address) initial_sp; }
  bool host_key(Bit32u key);

protected:
  Bit64u ram_base() const { return LX_RAM_BASE; }
  Bit64u uart_base() const { return LX_UART_BASE; }
  const char *machine_name() const { return "virt_linx"; }
  const char *debug_extra_devices() const {
    return "  UART   : 16550, timer IRQ 4\n"
           "  Kernel : load 0x00010000, FDT at RAM top\n";
  }

  void build_firmware(Bit8u *ram, int &n);
  bool generate_dtb();
  bool read_extra(Bit64u addr, Bit8u *v);
  bool write_extra(Bit64u addr, Bit8u v);
  void uart_feed_cmd();

private:
  bool heap_computed;
  Bit64u heap_base;
  Bit64u brk_ptr;
  Bit64u initial_sp;
  bool kernel_mode;             // firmware is an ET_REL kernel object
  Bit8u linx_rx_buf[256];
  unsigned linx_rx_head, linx_rx_tail;
  // Streamed test-harness command injection (LINX_BOCHS_UART_CMD):
  // starts when the shell prints its first prompt, then fed in chunks as
  // the guest drains the RX FIFO.
  const char *uart_cmd_ptr;
  bool uart_cmd_started;
  bool shift_down;              // host Shift state for punctuation/case

  static void emit32(Bit8u *ram, int &n, Bit32u insn) {
    ram[n++] = (Bit8u)(insn);
    ram[n++] = (Bit8u)(insn >> 8);
    ram[n++] = (Bit8u)(insn >> 16);
    ram[n++] = (Bit8u)(insn >> 24);
  }

  void setup_initial_stack();
  void setup_kernel_boot();
  bool load_kernel_rel(const char *path);
  bool load_kernel_exec(const char *path);
  bool e_machine_check(const char *path);
  void place_exit_trampoline();
};

// ---------------------------------------------------------------------
// init: load payload, detect ET_REL kernel vs ET_EXEC userspace
// ---------------------------------------------------------------------
void bx_machine_virt_linx_c::init(BX_MEM_C *mem)
{
  bx_machine_simple_c::init(mem);

  const char *path = SIM->get_param_string("platform.firmware")->getptr();
  if (path == NULL || path[0] == 0) return;

  FILE *fp = fopen(path, "rb");
  if (fp == NULL) return;
  Bit8u hdr[20];
  size_t got = fread(hdr, 1, sizeof hdr, fp);
  fclose(fp);
  if (got < sizeof hdr || hdr[0] != 0x7F || hdr[1] != 'E' ||
      hdr[2] != 'L' || hdr[3] != 'F' || hdr[4] != 2 || hdr[5] != 1) return;

  Bit16u e_type = (Bit16u)(hdr[0x10] | (hdr[0x11] << 8));
  if (e_type == LX_ET_REL) {
    kernel_mode = true;
    if (load_kernel_rel(path)) {
      external_firmware = true;   // keep reset() from overwriting the kernel
      setup_kernel_boot();
      BX_INFO(("virt_linx: kernel mode (ET_REL) entry=0x" FMT_LL "x",
               (Bit64u) entry_point));
      return;
    }
    kernel_mode = false;
  } else if (e_type == LX_ET_EXEC && e_machine_check(path)) {
    // ET_EXEC kernel image (official LinxISA Linux vmlinux): segments are
    // placed at their p_paddr physical addresses and the vaddr entry is
    // normalized to physical via the kernel link base.
    kernel_mode = true;
    if (load_kernel_exec(path)) {
      external_firmware = true;   // keep reset() from overwriting the kernel
      setup_kernel_boot();
      BX_INFO(("virt_linx: kernel mode (ET_EXEC) entry=0x" FMT_LL "x",
               (Bit64u) entry_point));
      return;
    }
    kernel_mode = false;
  }

  // ET_EXEC userspace payload: initial stack already loaded by load_elf
  // layout; place the Scrt1 [argc][argv][envp] block.
  setup_initial_stack();
}

// Kernel vaddr -> physical: the official vmlinux links at
// 0xffffffff80000000 with p_paddr = vaddr - 0xffffffff80000000.
static Bit64u lx_kernel_vaddr_base()
{
  return BX_CONST64(0xffffffff80000000);
}

bool bx_machine_virt_linx_c::e_machine_check(const char *path)
{
  // Only accept LinxISA machine (0x4C58 in the legacy ET_EXEC convention; the
  // official kernel uses 0x00e9).  Both are accepted here.
  FILE *fp = fopen(path, "rb");
  if (fp == NULL) return false;
  Bit8u h[20];
  size_t got = fread(h, 1, sizeof h, fp);
  fclose(fp);
  if (got < sizeof h) return false;
  Bit16u mach = (Bit16u)(h[0x12] | (h[0x13] << 8));
  return mach == 0x4C58u || mach == 0x00E9u;
}

// ---------------------------------------------------------------------
// ET_EXEC kernel loader: PT_LOAD segments at p_paddr (physical), entry
// normalized from the vaddr to physical.
// ---------------------------------------------------------------------
bool bx_machine_virt_linx_c::load_kernel_exec(const char *path)
{
  FILE *fp = fopen(path, "rb");
  if (fp == NULL) return false;
  fseek(fp, 0, SEEK_END);
  long fsz = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  if (fsz < (long) sizeof(LxElfEhdr)) { fclose(fp); return false; }
  Bit64u ufsz = (Bit64u) fsz;

  Bit8u *buf = (Bit8u *) malloc((size_t) fsz);
  if (buf == NULL) { fclose(fp); return false; }
  if (fread(buf, 1, (size_t) fsz, fp) != (size_t) fsz) {
    free(buf); fclose(fp); return false;
  }
  fclose(fp);

  LxElfEhdr eh;
  memcpy(&eh, buf, sizeof eh);
  if (eh.e_phoff == 0 || eh.e_phentsize < 56) { free(buf); return false; }

  Bit64u entry_vaddr = eh.e_entry;
  Bit64u link_base = 0;
  bool have_entry_seg = false;
  Bit64u entry_phys = 0;
  Bit64u kernel_end = 0;

  for (unsigned i = 0; i < eh.e_phnum; i++) {
    Bit64u o = eh.e_phoff + (Bit64u) i * eh.e_phentsize;
    if (eh.e_phoff > ufsz || o > ufsz - 56) { free(buf); return false; }
    Bit32u p_type = *(Bit32u *)(buf + o);
    if (p_type != 1) continue;  // PT_LOAD

    Bit64u p_offset = *(Bit64u *)(buf + o + 8);
    Bit64u p_vaddr  = *(Bit64u *)(buf + o + 16);
    Bit64u p_paddr  = *(Bit64u *)(buf + o + 24);
    Bit64u p_filesz = *(Bit64u *)(buf + o + 32);
    Bit64u p_memsz  = *(Bit64u *)(buf + o + 40);

    if (p_offset > ufsz || p_filesz > ufsz - p_offset) { free(buf); return false; }
    if (p_filesz > p_memsz) { free(buf); return false; }
    if (p_paddr > ram_size || p_memsz > ram_size - p_paddr) {
      BX_ERROR(("virt_linx: kernel segment does not fit in RAM "
                "(paddr=0x" FMT_LL "x memsz=0x" FMT_LL "x)", p_paddr, p_memsz));
      free(buf);
      return false;
    }

    write_ram(p_paddr, buf + p_offset, (unsigned) p_filesz);
    if (p_memsz > p_filesz) {
      zero_ram(p_paddr + p_filesz, p_memsz - p_filesz);
    }
    if (p_paddr + p_memsz > kernel_end) kernel_end = p_paddr + p_memsz;
    BX_INFO(("virt_linx: kernel LOAD vaddr=0x" FMT_LL "x -> paddr=0x" FMT_LL
             "x filesz=0x" FMT_LL "x", p_vaddr, p_paddr, p_filesz));

    if (!have_entry_seg &&
        entry_vaddr >= p_vaddr && entry_vaddr - p_vaddr < p_memsz) {
      entry_phys = p_paddr + (entry_vaddr - p_vaddr);
      have_entry_seg = true;
    }
    if (link_base == 0 && (p_vaddr & BX_CONST64(0xffffffff00000000)))
      link_base = p_vaddr & BX_CONST64(0xffffffff00000000);
  }

  if (!have_entry_seg) {
    // fallback: link-base subtraction
    entry_phys = entry_vaddr - lx_kernel_vaddr_base();
    if (link_base != 0)
      entry_phys = entry_vaddr - link_base;
  }

  entry_point = entry_phys;

  // Relocate the initrd (if any) after the kernel image, like the reference virt layout does:
  // cur = align_up(image_end, LINX_LINUX_PMD_ALIGN=0x200000).
  if (initrd_addr != 0 && initrd_size != 0) {
    Bit64u want = (kernel_end + 0x1FFFFF) & ~BX_CONST64(0x1FFFFF);
    if (want != initrd_addr && want + initrd_size <= ram_size) {
      Bit8u *ibuf = (Bit8u *) malloc((size_t) initrd_size);
      if (ibuf != NULL &&
          read_phys((bx_phy_address) initrd_addr, (unsigned) initrd_size,
                    ibuf)) {
        write_ram(want, ibuf, (unsigned) initrd_size);
        initrd_addr = LX_RAM_BASE + want;
        BX_INFO(("virt_linx: initrd moved to 0x" FMT_LL "x..0x" FMT_LL "x",
                 (Bit64u) initrd_addr,
                 (Bit64u)(initrd_addr + initrd_size - 1)));
      }
      free(ibuf);
    }
  }
  free(buf);
  return true;
}

// ---------------------------------------------------------------------
// ET_REL kernel loader (subset of the LinxISA virt platform layout):
//   - .text/.rodata/.data placed at LX_KERNEL_LOAD_BASE
//   - SHT_NOBITS (.bss) at LX_BSS_BASE
//   - entry = address of symbol "_start"
//   - relocations: R_LINX_32, R_LINX_64, R_LINX_RELATIVE applied;
//     remaining PC-relative types are rejected with a clear error for now
// ---------------------------------------------------------------------
bool bx_machine_virt_linx_c::load_kernel_rel(const char *path)
{
  FILE *fp = fopen(path, "rb");
  if (fp == NULL) return false;
  fseek(fp, 0, SEEK_END);
  long fsz = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  if (fsz < (long) sizeof(LxElfEhdr)) { fclose(fp); return false; }
  Bit64u ufsz = (Bit64u) fsz;

  Bit8u *buf = (Bit8u *) malloc((size_t) fsz);
  if (buf == NULL) { fclose(fp); return false; }
  if (fread(buf, 1, (size_t) fsz, fp) != (size_t) fsz) {
    free(buf); fclose(fp); return false;
  }
  fclose(fp);

  LxElfEhdr eh;
  memcpy(&eh, buf, sizeof eh);
  if (eh.e_shoff == 0 || eh.e_shentsize < sizeof(LxElfShdr)) {
    free(buf); return false;
  }
  unsigned nsec = eh.e_shnum;
  if (eh.e_shoff > ufsz ||
      (Bit64u) nsec > (ufsz - eh.e_shoff) / sizeof(LxElfShdr)) {
    free(buf); return false;
  }
  LxElfShdr *sh = (LxElfShdr *)(buf + eh.e_shoff);

  Bit64u text_cur = LX_KERNEL_LOAD_BASE;
  Bit64u bss_cur  = LX_BSS_BASE;
  Bit64u sym_start = 0;
  bool have_start = false;

  // Pass 1: lay out progbits and nobits sections, remember sh_addrs
  for (unsigned s = 0; s < nsec; s++) {
    unsigned type = sh[s].sh_type;
    if (type != LX_SHT_NOBITS &&
        (sh[s].sh_offset > ufsz || sh[s].sh_size > ufsz - sh[s].sh_offset)) {
      free(buf); return false;
    }
    if (type == LX_SHT_PROGBITS && (sh[s].sh_flags & LX_SHF_ALLOC)) {
      Bit64u off = text_cur;
      if (off < LX_RAM_BASE || off - LX_RAM_BASE > ram_size ||
          sh[s].sh_size > ram_size - (off - LX_RAM_BASE)) {
        free(buf); return false;
      }
      text_cur = (off + sh[s].sh_size + 0xF) & ~BX_CONST64(0xF);
      sh[s].sh_addr = off;
      write_ram(off - LX_RAM_BASE, buf + sh[s].sh_offset,
                (unsigned) sh[s].sh_size);
    } else if (type == LX_SHT_NOBITS && (sh[s].sh_flags & LX_SHF_ALLOC)) {
      Bit64u off = bss_cur;
      if (off < LX_RAM_BASE || off - LX_RAM_BASE > ram_size ||
          sh[s].sh_size > ram_size - (off - LX_RAM_BASE)) {
        free(buf); return false;
      }
      bss_cur = (off + sh[s].sh_size + 0xF) & ~BX_CONST64(0xF);
      sh[s].sh_addr = off;
      zero_ram(off - LX_RAM_BASE, sh[s].sh_size);
    }
  }
  if (text_cur > LX_BSS_BASE) {
    // overlap: bss must sit below text; shift bss above text instead
    bss_cur = (text_cur + 0xF) & ~BX_CONST64(0xF);
    for (unsigned s = 0; s < nsec; s++) {
      if (sh[s].sh_type == LX_SHT_NOBITS && (sh[s].sh_flags & LX_SHF_ALLOC)) {
        if (bss_cur < LX_RAM_BASE || bss_cur - LX_RAM_BASE > ram_size ||
            sh[s].sh_size > ram_size - (bss_cur - LX_RAM_BASE)) {
          free(buf); return false;
        }
        sh[s].sh_addr = bss_cur;
        zero_ram(bss_cur - LX_RAM_BASE, sh[s].sh_size);
        bss_cur = (bss_cur + sh[s].sh_size + 0xF) & ~BX_CONST64(0xF);
      }
    }
  }

  // Pass 2: symbol table (find _start)
  for (unsigned s = 0; s < nsec; s++) {
    if (sh[s].sh_type != LX_SHT_SYMTAB) continue;
    if (sh[s].sh_offset > ufsz || sh[s].sh_size > ufsz - sh[s].sh_offset) {
      free(buf); return false;
    }
    if (sh[s].sh_link >= nsec) { free(buf); return false; }
    Bit64u str_off = sh[sh[s].sh_link].sh_offset;
    Bit64u str_sz = sh[sh[s].sh_link].sh_size;
    if (str_off > ufsz || str_sz > ufsz - str_off) { free(buf); return false; }
    const char *str_base = (const char *)(buf + str_off);
    LxElfSym *sym = (LxElfSym *)(buf + sh[s].sh_offset);
    unsigned nsym = (unsigned)(sh[s].sh_size / sizeof(LxElfSym));
    for (unsigned i = 0; i < nsym; i++) {
      if (sym[i].st_shndx >= nsec) continue;
      if (sym[i].st_name >= str_sz) continue;
      const char *name = str_base + sym[i].st_name;
      if (memchr(name, 0, str_sz - sym[i].st_name) == NULL) continue;
      if (strcmp(name, "_start") == 0) {
        sym_start = sh[sym[i].st_shndx].sh_addr + sym[i].st_value;
        have_start = true;
      }
    }
    break;  // only the first SHT_SYMTAB
  }
  if (!have_start) {
    BX_ERROR(("virt_linx: kernel has no _start symbol"));
    free(buf);
    return false;
  }

  // Pass 3: relocations (absolute forms only for now)
  unsigned nreloc_applied = 0, nreloc_skipped = 0;
  for (unsigned s = 0; s < nsec; s++) {
    if (sh[s].sh_type != LX_SHT_RELA) continue;
    if (sh[s].sh_offset > ufsz || sh[s].sh_size > ufsz - sh[s].sh_offset) {
      free(buf); return false;
    }
    LxElfRela *rel = (LxElfRela *)(buf + sh[s].sh_offset);
    unsigned nrel = (unsigned)(sh[s].sh_size / sizeof(LxElfRela));
    unsigned target_sec = (unsigned) sh[s].sh_info;
    if (target_sec >= nsec) continue;
    Bit64u base = sh[target_sec].sh_addr;

    for (unsigned i = 0; i < nrel; i++) {
      unsigned rt = (unsigned)(rel[i].r_info & 0xFFFFFFFFu);
      unsigned symi = (unsigned)(rel[i].r_info >> 32);
      Bit64s addend = rel[i].r_addend;
      Bit64u value = 0;

      if (rt == LX_R_RELATIVE) {
        value = base + (Bit64u) addend;
      } else if (rt == LX_R_32 || rt == LX_R_64) {
        // resolve against the symbol table
        value = 0;
        for (unsigned t = 0; t < nsec; t++) {
          if (sh[t].sh_type != LX_SHT_SYMTAB) continue;
          if (sh[t].sh_offset > ufsz ||
              sh[t].sh_size > ufsz - sh[t].sh_offset) break;
          LxElfSym *sym = (LxElfSym *)(buf + sh[t].sh_offset);
          if (symi < (unsigned)(sh[t].sh_size / sizeof(LxElfSym))) {
            unsigned sn = sym[symi].st_shndx;
            if (sn < nsec) value = sh[sn].sh_addr + sym[symi].st_value;
          }
          break;
        }
        value += (Bit64u) addend;
      } else {
        nreloc_skipped++;
        continue;
      }

      unsigned width = (rt == LX_R_32) ? 4 : 8;
      Bit64u at = base + rel[i].r_offset;
      if (at < LX_RAM_BASE || at - LX_RAM_BASE > ram_size ||
          width > ram_size - (at - LX_RAM_BASE)) {
        BX_ERROR(("virt_linx: relocation target out of RAM (0x" FMT_LL "x)", at));
        free(buf);
        return false;
      }
      if (rt == LX_R_32) {
        Bit8u w4[4];
        for (unsigned k = 0; k < 4; k++) w4[k] = (Bit8u)(value >> (8 * k));
        write_ram(at - LX_RAM_BASE, w4, 4);
      } else {
        Bit8u w8[8];
        for (unsigned k = 0; k < 8; k++) w8[k] = (Bit8u)(value >> (8 * k));
        write_ram(at - LX_RAM_BASE, w8, 8);
      }
      nreloc_applied++;
    }
  }
  BX_INFO(("virt_linx: kernel reloc: applied=%u skipped=%u "
           "(pc-relative types pending)", nreloc_applied, nreloc_skipped));

  entry_point = sym_start;
  free(buf);
  return true;
}

// ---------------------------------------------------------------------
// Kernel boot state (reference virt layout: a1 = FDT, sp = PE stack top, trampoline)
// ---------------------------------------------------------------------
void bx_machine_virt_linx_c::setup_kernel_boot()
{
  Bit64u tramp = (LX_RAM_BASE + ram_size - 8u) & ~BX_CONST64(0xF);
  Bit64u sp = (tramp - LX_PE_STACK_SIZE) & ~BX_CONST64(0xF);
  place_exit_trampoline();

  if (dtb_addr == 0) {
    generate_dtb();
  }
  initial_sp = sp;
  BX_INFO(("virt_linx: kernel boot state sp=0x" FMT_LL "x tramp=0x" FMT_LL "x "
           "fdt=0x" FMT_LL "x", sp, tramp, (Bit64u) dtb_addr));
}

void bx_machine_virt_linx_c::place_exit_trampoline()
{
  Bit64u tramp = (LX_RAM_BASE + ram_size - 8u) & ~BX_CONST64(0xF);
  static const Bit8u tramp_code[8] = {
    0x00, 0x08,             /* C.BSTART (FALL) */
    0x2b, 0x10, 0x10, 0x00, /* EBREAK imm=0 */
    0x00, 0x00,             /* C.BSTOP */
  };
  write_ram(tramp - LX_RAM_BASE, tramp_code, sizeof tramp_code);
}

// ---------------------------------------------------------------------
// Device tree (matches the LinxISA virt platform layout linx_virt_get_fdt)
// ---------------------------------------------------------------------
bool bx_machine_virt_linx_c::generate_dtb()
{
  fdt_builder b;

  bx_param_string_c *bp = SIM->get_param_string("platform.bootargs");
  const char *bootargs = bp ? bp->getptr() : NULL;
  if (bootargs == NULL || bootargs[0] == 0) {
    bootargs = "lpj=1000000 loglevel=8 slab_nomerge console=ttyLX0";
  }

  b.begin("");
  b.prop_u32("#address-cells", 2);
  b.prop_u32("#size-cells", 2);
  b.prop_str("compatible", "linx,virt");
  b.prop_str("model", "linx,virt");

  b.begin("chosen");
  b.prop_str("bootargs", bootargs);
  b.prop_str("stdout-path", "serial0");
  {
    // the reference virt layout emits a 32-byte guest RNG seed; zeros are acceptable for
    // bring-up (the entropy pool just starts weaker).
    Bit8u seed[32];
    memset(seed, 0, sizeof seed);
    b.prop("rng-seed", seed, sizeof seed);
  }
  if (initrd_addr != 0 && initrd_size != 0) {
    b.prop_u64("linux,initrd-start", (Bit64u) initrd_addr);
    b.prop_u64("linux,initrd-end", (Bit64u)(initrd_addr + initrd_size));
  }
  b.end();

  b.begin("memory@0");
  b.prop_str("device_type", "memory");
  {
    Bit32u r[4] = { 0, 0, 0, (Bit32u) ram_size };
    b.prop_cells("reg", r, 4);
  }
  b.end();

  b.begin("cpus");
  b.prop_u32("#address-cells", 1);
  b.prop_u32("#size-cells", 0);
  b.prop_u32("timebase-frequency", 1000000000u);
  b.begin("cpu@0");
  b.prop_str("device_type", "cpu");
  b.prop_str("compatible", "linx");
  b.prop_str("linx,isa", "rv64imac");
  b.prop_u32("reg", 0);
  b.prop_str("status", "okay");
  b.begin("interrupt-controller");
  b.prop_str("compatible", "linx,cpu-intc");
  b.prop("interrupt-controller", NULL, 0);
  b.prop_u32("#interrupt-cells", 1);
  b.prop_u32("phandle", 1);
  b.end();  // interrupt-controller
  b.end();  // cpu@0
  b.end();  // cpus

  b.begin("soc");
  b.prop_str("compatible", "simple-bus");
  b.prop("ranges", NULL, 0);
  b.prop_u32("#address-cells", 2);
  b.prop_u32("#size-cells", 2);

  b.begin("serial@10000000");
  b.prop_str("compatible", "linx,virt-uart");
  {
    Bit32u r[4] = { 0, (Bit32u) LX_UART_BASE, 0, LX_UART_SIZE };
    b.prop_cells("reg", r, 4);
  }
  b.prop_u32("current-speed", 115200);
  b.end();

  b.begin("timer");
  b.prop_str("compatible", "linx,linx-timer");
  b.prop("always-on", NULL, 0);
  {
    Bit32u irqs[2] = { 1, 4 };    // phandle 1, LINX_IRQ_TIMER0
    b.prop_cells("interrupts-extended", irqs, 2);
  }
  b.end();

  b.end();  // soc

  b.begin("aliases");
  b.prop_str("serial0", "/soc/serial@10000000");
  b.end();

  b.end();  // root node: required before FDT_END.  Without it the blob is
            // malformed (dtc: "Premature FDT_END") and the reference virt layout's fdt_pack
            // rebuilds/shrinks it, diverging the kernel's fdt_check_header
            // view of totalsize between engines.

  Bit8u dtb[16384];
  unsigned total = b.build(dtb);

  // Optional shared-DTB mode (LINX_DTB_FILE): on first run the built blob
  // is written out and reused; the reference virt layout (invoked with -dtb on the same file)
  // then places the identical bytes at the identical address, making the
  // boot flows instruction-comparable.
  const char *dtbfile = getenv("LINX_DTB_FILE");
  if (dtbfile != NULL && dtbfile[0] != 0) {
    FILE *dfp = fopen(dtbfile, "rb");
    if (dfp != NULL) {
      size_t got = fread(dtb, 1, sizeof dtb, dfp);
      fclose(dfp);
      if (got > 32 && got <= sizeof dtb &&
          dtb[0] == 0xd0 && dtb[1] == 0x0d && dtb[2] == 0xfe && dtb[3] == 0xed) {
        total = (unsigned) got;
        BX_INFO(("virt_linx: using shared DTB file '%s' (%u bytes)",
                 dtbfile, total));
      }
    } else {
      dfp = fopen(dtbfile, "wb");
      if (dfp != NULL) {
        fwrite(dtb, 1, total, dfp);
        fclose(dfp);
        BX_INFO(("virt_linx: wrote shared DTB file '%s' (%u bytes)",
                 dtbfile, total));
      }
    }
  }

  // LinxISA virt platform layout placement: tramp=(ram-8)&~0xf,
  // sp=(tramp-0x10000)&~0xf, stack_bottom=sp-0x10000,
  // fdt_addr=(stack_bottom-fdt_size-fdt_gap=0x10000)&~0xf.
  Bit64u tramp = (LX_RAM_BASE + ram_size - 8u) & ~BX_CONST64(0xF);
  Bit64u spq = (tramp - LX_PE_STACK_SIZE) & ~BX_CONST64(0xF);
  Bit64u stack_bottom = spq - LX_PE_STACK_SIZE;
  Bit64u off = (stack_bottom - total - 0x10000u) & ~BX_CONST64(0xF);
  if (off < 0x40000) return false;
  if (off + total > ram_size) return false;

  write_ram(off, dtb, total);
  dtb_addr = LX_RAM_BASE + off;

  BX_INFO(("virt_linx: generated %u-byte DTB @0x" FMT_LL "x", total,
           (Bit64u) dtb_addr));
  return true;
}

// ---------------------------------------------------------------------
// linx,virt-uart: DATA @+0x0 (tx / rx), STATUS @+0x4 (TX_READY|RX_READY)
// ---------------------------------------------------------------------
void bx_machine_virt_linx_c::uart_feed_cmd()
{
  if (!uart_cmd_started || uart_cmd_ptr == NULL) return;
  // Stream the pending test-harness command into the RX FIFO while space
  // is available; keep usage below half so readers always see data.
  while ((linx_rx_head - linx_rx_tail) < sizeof linx_rx_buf / 2) {
    char c = *uart_cmd_ptr;
    if (c == '\0') {
      linx_rx_buf[linx_rx_head & (sizeof linx_rx_buf - 1)] = '\r';
      linx_rx_head++;
      uart_cmd_ptr = NULL;
      break;
    }
    uart_cmd_ptr++;
    if (c == '\n') c = '\r';
    linx_rx_buf[linx_rx_head & (sizeof linx_rx_buf - 1)] = (Bit8u) c;
    linx_rx_head++;
  }
  static unsigned feed_log = 0;
  if (feed_log < 8) {
    feed_log++;
    BX_INFO(("LinxISA UART: harness feed head=%u tail=%u next=%s",
             linx_rx_head, linx_rx_tail,
             uart_cmd_ptr ? "more" : "done"));
  }
}

bool bx_machine_virt_linx_c::read_extra(Bit64u addr, Bit8u *v)
{
  if (addr < LX_UART_BASE || addr >= LX_UART_BASE + LX_UART_SIZE)
    return bx_machine_simple_c::read_extra(addr, v);
  unsigned off = (unsigned)(addr - LX_UART_BASE);
  if (off == 0) {
    // The Linx n_tty fast path reads DATA without touching STATUS
    // (linx_vuart_read_tty_char), so feed there too when the FIFO runs dry.
    if (linx_rx_head == linx_rx_tail) uart_feed_cmd();
    if (linx_rx_head != linx_rx_tail) {
      *v = linx_rx_buf[linx_rx_tail & (sizeof linx_rx_buf - 1)];
      linx_rx_tail++;
      static unsigned rx_log = 0;
      if (rx_log < 32) {
        rx_log++;
        BX_INFO(("LinxISA UART: rx data '%c' (0x%02x)", *v, *v));
      }
    } else {
      *v = 0;
    }
    return true;
  }
  if (off == 4) {
    uart_feed_cmd();
    *v = (Bit8u)(0x1 | ((linx_rx_head != linx_rx_tail) ? 0x2 : 0));
    return true;
  }
  *v = 0;
  return true;
}

bool bx_machine_virt_linx_c::write_extra(Bit64u addr, Bit8u v)
{
  if (addr < LX_UART_BASE || addr >= LX_UART_BASE + LX_UART_SIZE)
    return bx_machine_simple_c::write_extra(addr, v);
  unsigned off = (unsigned)(addr - LX_UART_BASE);
  if (off == 0) {
    putchar(v);
    fflush(stdout);
    console_putc(v);
    // Test harness: start streaming LINX_BOCHS_UART_CMD at the shell
    // prompt ('#') or after the login prompt ("login:"); matching the full
    // login prefix keeps boot-time ':' output from arming the feed early.
    const char *cmd = getenv("LINX_BOCHS_UART_CMD");
    if (cmd != NULL && cmd[0] != '\0') {
      static Bit64u hist = 0;
      hist = (hist << 8) | (Bit8u) v;
      if (!uart_cmd_started &&
          (v == '#' ||
           (hist & 0xFFFFFFFFFFFFULL) == 0x6C6F67696E3AULL)) {
        uart_cmd_ptr = cmd;
        uart_cmd_started = true;
        BX_INFO(("LinxISA UART: harness cmd armed at '%c'", v));
        uart_feed_cmd();
      }
    }
  }
  return true;
}

bool bx_machine_virt_linx_c::read_phys(bx_phy_address addr, unsigned len,
                                       void *buf)
{
  if ((Bit64u) addr + len > LX_UART_BASE &&
      (Bit64u) addr < LX_UART_BASE + LX_UART_SIZE) {
    Bit8u *p = (Bit8u *) buf;
    for (unsigned i = 0; i < len; i++) {
      if (!read_extra((Bit64u) addr + i, &p[i])) return false;
    }
    debug_mmio_record(addr, len, false, p);
    return true;
  }
  return bx_machine_simple_c::read_phys(addr, len, buf);
}

bool bx_machine_virt_linx_c::write_phys(bx_phy_address addr, unsigned len,
                                        const void *buf)
{
  if ((Bit64u) addr + len > LX_UART_BASE &&
      (Bit64u) addr < LX_UART_BASE + LX_UART_SIZE) {
    const Bit8u *p = (const Bit8u *) buf;
    for (unsigned i = 0; i < len; i++) {
      if (!write_extra((Bit64u) addr + i, p[i])) return false;
    }
    debug_mmio_record(addr, len, true, p);
    return true;
  }
  return bx_machine_simple_c::write_phys(addr, len, buf);
}

bool bx_machine_virt_linx_c::host_key(Bit32u key)
{
  // Translate host keys into the linx-uart RX FIFO (printable ASCII set).
  bool released = (key & BX_KEY_RELEASED) != 0;
  Bit32u k = key & ~BX_KEY_RELEASED;

  if (k == BX_KEY_SHIFT_L || k == BX_KEY_SHIFT_R) {
    shift_down = !released;
    return true;
  }
  if (released) return true;

  Bit8u ch = 0;
  if (k >= BX_KEY_A && k <= BX_KEY_Z)      ch = (Bit8u)('a' + (k - BX_KEY_A));
  else if (k >= BX_KEY_0 && k <= BX_KEY_9) ch = (Bit8u)('0' + (k - BX_KEY_0));
  else {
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

  if ((linx_rx_head - linx_rx_tail) < sizeof linx_rx_buf) {
    linx_rx_buf[linx_rx_head & (sizeof linx_rx_buf - 1)] = ch;
    linx_rx_head++;
  }
  return true;
}

// ---------------------------------------------------------------------
// Userspace (ET_EXEC) initial stack: [argc][argv0][term][envp0][term]
// ---------------------------------------------------------------------
void bx_machine_virt_linx_c::setup_initial_stack()
{
  Bit64u sp0 = (LX_RAM_BASE + ram_size - 0x1000) & ~BX_CONST64(0xF);
  Bit64u argv0 = sp0 + 40;
  Bit64u envp0 = sp0 + 56;
  const char *prog = "linx-app";
  const char *env1 = "MYOS=1";
  {
    const char *v = getenv("LINX_APP_ARGV0");
    if (v != NULL && v[0] != '\0') prog = v;
    v = getenv("LINX_APP_ENV");
    if (v != NULL && v[0] != '\0') env1 = v;
  }
  write_ram(argv0 - LX_RAM_BASE, (const Bit8u *) prog,
            (unsigned) strlen(prog) + 1);
  write_ram(envp0 - LX_RAM_BASE, (const Bit8u *) env1,
            (unsigned) strlen(env1) + 1);

  Bit8u w8[8];
  Bit64u vals[5] = { 1, argv0, 0, envp0, 0 };
  for (unsigned i = 0; i < 5; i++) {
    for (unsigned b = 0; b < 8; b++) w8[b] = (Bit8u)(vals[i] >> (8 * b));
    write_ram(sp0 + i * 8 - LX_RAM_BASE, w8, 8);
  }
  initial_sp = sp0;
  BX_INFO(("virt_linx: initial stack @0x" FMT_LL "x (argc=1, envp=MYOS=1)",
           sp0));
}

// ---------------------------------------------------------------------
// Built-in self-test firmware (no external payload configured)
// ---------------------------------------------------------------------
void bx_machine_virt_linx_c::build_firmware(Bit8u *ram, int &n)
{
  emit32(ram, n, lx_enc_addi(5, 0, 3));
  emit32(ram, n, lx_enc_addi(6, 0, 4));
  emit32(ram, n, lx_enc_add_r(7, 5, 6));

  emit32(ram, n, lx_enc_lui(1, 2));

  const char *msg = "Bochs LinxISA self-test OK (LX32)\n";
  for (const char *s = msg; *s; s++) {
    emit32(ram, n, lx_enc_addi(2, 0, (Bit32u)(unsigned char) *s));
    emit32(ram, n, lx_enc_sb(2, 1));
    emit32(ram, n, lx_enc_addi(1, 1, 1));
  }
  Bit32u len = (Bit32u) (sizeof("Bochs LinxISA self-test OK (LX32)\n") - 1);

  emit32(ram, n, lx_enc_addi(2, 0, 1));
  emit32(ram, n, lx_enc_lui(3, 2));
  emit32(ram, n, lx_enc_addi(4, 0, len));
  emit32(ram, n, lx_enc_addi(9, 0, 64));
  emit32(ram, n, LX_ENC_ACRC);

  emit32(ram, n, LX_ENC_EBREAK);
}

// ---------------------------------------------------------------------
// ACRC syscall shim (Linux-generic numbers)
// ---------------------------------------------------------------------
bool bx_machine_virt_linx_c::invoke(unsigned nr, Bit64u a0,
                                    Bit64u a1, Bit64u a2,
                                    Bit64u a3, Bit64u a4,
                                           Bit64u a5, Bit64u *ret)
{
  UNUSED(a3); UNUSED(a4); UNUSED(a5);

  switch (nr) {
    case 64: {                                        // write(fd, buf, len)
      if (a0 != 1 && a0 != 2) { *ret = (Bit64u) -1; return true; }
      if (a2 > ram_size) { *ret = (Bit64u) -1; return true; }
      for (Bit64u i = 0; i < a2; i++) {
        Bit8u ch;
        if (!read_phys((bx_phy_address)(a1 + i), 1, &ch)) {
          *ret = (Bit64u)(a2 - i);
          return true;
        }
        console_putc(ch);
      }
      *ret = a2;
      return true;
    }
    case 63:
      *ret = 0;
      return true;
    case 57:
      *ret = 0;
      return true;
    case 62:
      *ret = 0;
      return true;
    case 214: {                                       // brk
      if (!heap_computed) {
        heap_base = (LX_RAM_BASE + ram_size / 2) & ~BX_CONST64(0xFFFF);
        brk_ptr = heap_base;
        heap_computed = true;
        BX_INFO(("virt_linx: brk heap base 0x" FMT_LL "x", heap_base));
      }
      if (a0 == 0) {
        *ret = brk_ptr;
      } else if (a0 >= heap_base && a0 < LX_RAM_BASE + ram_size) {
        brk_ptr = a0;
        *ret = a0;
      } else {
        *ret = brk_ptr;
      }
      return true;
    }
    case 172:
      *ret = 1;
      return true;
    case 173:
      *ret = 0;
      return true;
    case 17:
    case 56:
    case 80:
    case 160:
      *ret = (Bit64u) -1;
      return true;
    default:
      return false;
  }
}

bx_machine_c *bx_machine_virt_linx_create(void)
{
  return new bx_machine_virt_linx_c();
}
