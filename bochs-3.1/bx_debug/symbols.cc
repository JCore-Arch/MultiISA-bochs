/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2001-2025  The Bochs Project
//
//  This library is free software; you can redistribute it and/or
//  modify it under the terms of the GNU Lesser General Public
//  License as published by the Free Software Foundation; either
//  version 2 of the License, or (at your option) any later version.
//
//  This library is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
//  Lesser General Public License for more details.
//
//  You should have received a copy of the GNU Lesser General Public
//  License along with this library; if not, write to the Free Software
//  Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301 USA
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "debug.h"
#include "cpu/isa.h"

#if BX_DEBUGGER
#if !((BX_HAVE_MAP || BX_HAVE_MAP_H) && (BX_HAVE_SET || BX_HAVE_SET_H))

static const char BX_HAVE_MAP_ERR[] = "context not implemented because BX_HAVE_MAP=0\n";

const char* bx_dbg_symbolic_address(bx_address context, bx_address eip, bx_address base)
{
  static bool first = true;
  if (first) {
    dbg_printf("%s", BX_HAVE_MAP_ERR);
    first = false;
  }
  return "unk. ctxt";
}

int bx_dbg_symbol_command(const char* filename, bool global, bx_address offset)
{
  dbg_printf("%s", BX_HAVE_MAP_ERR);
  return -1;
}

void bx_dbg_info_symbols_command(const char *symbol)
{
  dbg_printf("%s", BX_HAVE_MAP_ERR);
}

int bx_dbg_lbreakpoint_symbol_command(const char *symbol, const char *condition)
{
  dbg_printf("%s", BX_HAVE_MAP_ERR);
  return -1;
}

bx_address bx_dbg_get_symbol_value(const char *symbol)
{
  return 0;
}

const char* bx_dbg_disasm_symbolic_address(bx_address eip, bx_address base)
{
  return 0;
}

#else   /* if BX_HAVE_MAP == 1 */

#if BX_HAVE_MAP
#include <map>
#elif BX_HAVE_MAP_H
#include <map.h>
#endif

#if BX_HAVE_SET
#include <set>
#elif BX_HAVE_SET_H
#include <set.h>
#endif

#include <vector>

struct symbol_entry_t
{
  symbol_entry_t (bx_address _start = 0, const char* _name = 0)
  {
    start = _start;
    name = _name ? strdup(_name) : 0;
  }
  ~symbol_entry_t()
  {
    if (name)
      free(name);
  }

  void trim_quotes(void);

  char* name;
  bx_address start;

private:
  symbol_entry_t(const symbol_entry_t&);  // No definition
  void operator=(const symbol_entry_t &); // No definition
};

struct lt_symbol_entry_t
{
  bool operator()(const symbol_entry_t* s1, const symbol_entry_t* s2) const
  {
    return s1->start < s2->start;
  }
};

struct lt_rsymbol_entry_t
{
  bool operator()(const symbol_entry_t* s1, const symbol_entry_t* s2) const
  {
    return strcoll(s1->name, s2->name) < 0;
  }
};

struct context_t
{
  typedef std::set<symbol_entry_t*,lt_symbol_entry_t>  sym_set_t;
  typedef std::set<symbol_entry_t*,lt_rsymbol_entry_t> rsym_set_t;
  typedef std::map<bx_address,context_t*> map_t;

  context_t (bx_address);
 ~context_t();

  static context_t* get_context(bx_address);
  symbol_entry_t* get_symbol_entry(bx_address);
  symbol_entry_t* get_symbol_entry(const char *symbol) const;
  void add_symbol(symbol_entry_t*);
  const sym_set_t* get_all_symbols() const {return &m_syms;}
  const rsym_set_t* get_all_rsymbols() const {return &m_rsyms;}

  friend class context_dtor_t;
protected:
  static map_t s_map;
  // Forvard references (find name by address)
  sym_set_t m_syms;
  // Reverse references (find address by name)
  rsym_set_t m_rsyms;
  // All allocated entries (including aliases that one of the sets dropped)
  std::vector<symbol_entry_t*> m_owned;
  bx_address m_id;
};

context_t::map_t context_t::s_map;

context_t::context_t (bx_address id)
{
  m_id = id;
  s_map[m_id] = this;
}

context_t::~context_t()
{
  for (size_t i = 0; i < m_owned.size(); i++)
    delete m_owned[i];
  m_owned.clear();
  m_syms.clear();
  m_rsyms.clear();
}

context_t* context_t::get_context(bx_address i)
{
  return s_map[i];
}

symbol_entry_t* context_t::get_symbol_entry(bx_address ip)
{
  symbol_entry_t probe(ip, 0);
  // find the first symbol whose address is greater than ip.
  if (m_syms.empty ())
      return 0;
  sym_set_t::iterator iter = m_syms.upper_bound(&probe);

  if (iter == m_syms.begin()) { // No symbol found
    return 0;
  }

  --iter;
  return *iter;
}

symbol_entry_t* context_t::get_symbol_entry(const char *symbol) const
{
  if (m_rsyms.empty())
    return 0;

  symbol_entry_t probe(0, symbol);
  rsym_set_t::const_iterator iter;
  iter=m_rsyms.find(&probe);
  if(iter==m_rsyms.end()) // No symbol found
    return 0;
  return *iter;
}

void context_t::add_symbol(symbol_entry_t* sym)
{
  // Keep the entry owned even when it is an alias: the address map holds
  // at most one name per address, while the reverse map keeps every name
  // for 'slist' / symbol breakpoints.
  m_owned.push_back(sym);
  m_syms.insert(sym);
  m_rsyms.insert(sym);
}

void symbol_entry_t::trim_quotes(void)
{
  size_t len = strlen(name);
  if (len >= 2 && name[0] == '\"' && name[len-1] == '\"')
  {
    memmove(name, name+1, len - 2);
    name[len-2] = 0;
  }
}

bx_address bx_dbg_get_symbol_value(const char *symbol)
{
  context_t* cntx = context_t::get_context(0);
  if(!cntx) // Context not found
    return 0;

  symbol_entry_t s(0, symbol);
  s.trim_quotes();

  symbol_entry_t* sym=cntx->get_symbol_entry(s.name);
  if(!sym) // symbol not found
    return 0;

  return sym->start;
}

const char* bx_dbg_symbolic_address(bx_address context, bx_address xip, bx_address base)
{
  static char buf[80];

  // Look up this context
  context_t* cntx = context_t::get_context(context);
  if (!cntx) {
    // Try global context
    cntx = context_t::get_context(0);
    if (!cntx) {
      snprintf (buf, 80, "unk. ctxt");
      return buf;
    }
  }
  // full linear address not only xip (for nonzero based segments)
  symbol_entry_t* entr = cntx->get_symbol_entry(base+xip);
  if (!entr) {
    snprintf (buf, 80, "no symbol");
    return buf;
  }
  snprintf (buf, 80, "%s+" FMT_ADDRX "", entr->name, (base+xip) - entr->start);
  return buf;
}

const char* bx_dbg_disasm_symbolic_address(bx_address xip, bx_address base)
{
  static char buf[80];

  // Try global context
  context_t* cntx = context_t::get_context(0);
  if (!cntx) {
    return 0;
  }

  // full linear address not only xip (for nonzero based segments)
  symbol_entry_t* entr = cntx->get_symbol_entry(base+xip);
  if (!entr) {
    return 0;
  }
  snprintf (buf, 80, "%s+%" FMT_64 "x", entr->name, (base+xip) - entr->start);
  return buf;
}

#include "cpu/cpu.h"

static Bit16u elf_rd16(const Bit8u *p)
{
  return (Bit16u) (p[0] | (p[1] << 8));
}

static Bit32u elf_rd32(const Bit8u *p)
{
  return (Bit32u) p[0] | ((Bit32u) p[1] << 8) |
         ((Bit32u) p[2] << 16) | ((Bit32u) p[3] << 24);
}

static Bit64u elf_rd64(const Bit8u *p)
{
  return (Bit64u) elf_rd32(p) | ((Bit64u) elf_rd32(p + 4) << 32);
}

// Load .symtab from a little-endian ELF32/ELF64 image into the global
// symbol context.  Returns 0 on success, -1 on error.  This makes
// "ldsym <vmlinux.elf>" usable for the LinxISA Linux kernel.
static int bx_dbg_load_elf_symbols(const char *filename, bx_address offset)
{
  FILE *fp = fopen(filename, "rb");
  if (fp == NULL) {
    dbg_printf("Could not open symbol file '%s'\n", filename);
    return -1;
  }
  if (fseek(fp, 0, SEEK_END) != 0) {
    fclose(fp);
    dbg_printf("Could not seek in '%s'\n", filename);
    return -1;
  }
  long fsz = ftell(fp);
  if (fsz < 52) {
    fclose(fp);
    dbg_printf("ELF file '%s' is too small\n", filename);
    return -1;
  }
  rewind(fp);
  Bit8u *img = (Bit8u *) malloc((size_t) fsz);
  if (img == NULL || fread(img, 1, (size_t) fsz, fp) != (size_t) fsz) {
    if (img != NULL) free(img);
    fclose(fp);
    dbg_printf("Could not read '%s'\n", filename);
    return -1;
  }
  fclose(fp);

  bool is64 = (img[4] == 2);
  if (is64 && fsz < 64) {
    free(img);
    dbg_printf("ELF file '%s' is too small\n", filename);
    return -1;
  }
  if ((img[4] != 1 && img[4] != 2) || img[5] != 1) {
    dbg_printf("ELF '%s': only little-endian ELF32/ELF64 is supported\n",
               filename);
    free(img);
    return -1;
  }

  Bit64u shoff;
  unsigned shentsize, shnum;
  if (is64) {
    shoff = elf_rd64(img + 40);
    shentsize = elf_rd16(img + 58);
    shnum = elf_rd16(img + 60);
  } else {
    shoff = elf_rd32(img + 32);
    shentsize = elf_rd16(img + 46);
    shnum = elf_rd16(img + 48);
  }
  unsigned shmin = is64 ? 64 : 40;
  if (shoff == 0 || shnum == 0 || shentsize < shmin ||
      shoff > (Bit64u) fsz ||
      (Bit64u) shentsize * shnum > (Bit64u) fsz - shoff) {
    dbg_printf("ELF '%s': invalid section header table\n", filename);
    free(img);
    return -1;
  }

  int symtab = -1;
  for (unsigned i = 0; i < shnum; i++) {
    const Bit8u *sh = img + shoff + (Bit64u) i * shentsize;
    if (elf_rd32(sh + 4) == 2) {   // SHT_SYMTAB
      symtab = (int) i;
      break;
    }
  }
  if (symtab < 0) {
    dbg_printf("ELF '%s': no .symtab section\n", filename);
    free(img);
    return -1;
  }

  const Bit8u *sh = img + shoff + (Bit64u) symtab * shentsize;
  Bit64u symoff, symsize;
  Bit32u link;
  Bit64u entsize;
  if (is64) {
    symoff = elf_rd64(sh + 24);
    symsize = elf_rd64(sh + 32);
    link = elf_rd32(sh + 40);
    entsize = elf_rd64(sh + 56);
  } else {
    symoff = elf_rd32(sh + 16);
    symsize = elf_rd32(sh + 20);
    link = elf_rd32(sh + 24);
    entsize = elf_rd32(sh + 36);
  }
  unsigned symsize_min = is64 ? 24 : 16;
  if (entsize == 0) entsize = symsize_min;
  if (link >= shnum || entsize < symsize_min ||
      symoff > (Bit64u) fsz ||
      symsize > (Bit64u) fsz - symoff) {
    dbg_printf("ELF '%s': invalid .symtab\n", filename);
    free(img);
    return -1;
  }

  const Bit8u *strsh = img + shoff + (Bit64u) link * shentsize;
  Bit64u stroff, strsize;
  if (is64) {
    stroff = elf_rd64(strsh + 24);
    strsize = elf_rd64(strsh + 32);
  } else {
    stroff = elf_rd32(strsh + 16);
    strsize = elf_rd32(strsh + 20);
  }
  if (stroff > (Bit64u) fsz || strsize > (Bit64u) fsz - stroff) {
    dbg_printf("ELF '%s': invalid string table\n", filename);
    free(img);
    return -1;
  }

  context_t *cntx = context_t::get_context(0);
  if (cntx == NULL) cntx = new context_t(0);

  unsigned symcount = (unsigned) (symsize / entsize);
  unsigned added = 0;
  for (unsigned i = 0; i < symcount; i++) {
    const Bit8u *sym = img + symoff + (Bit64u) i * entsize;
    Bit32u nameoff = elf_rd32(sym);
    Bit64u value;
    unsigned type;
    if (is64) {
      value = elf_rd64(sym + 8);
      type = sym[4] & 0xf;
    } else {
      value = elf_rd32(sym + 4);
      type = sym[12] & 0xf;
    }
    if (value == 0 || nameoff >= strsize) continue;
    if (type == 3 || type == 4) continue;   // section / file symbols
    const char *name = (const char *) (img + stroff + nameoff);
    size_t avail = (size_t) (strsize - nameoff);
    if (name[0] == 0 || name[0] == '$') continue;
    if (memchr(name, 0, avail) == NULL) continue;

    cntx->add_symbol(new symbol_entry_t((bx_address) (value + offset), name));
    added++;
  }

  free(img);
  dbg_printf("Loaded %u symbols from ELF '%s' (global context)\n",
             added, filename);
  return 0;
}

int bx_dbg_symbol_command(const char* filename, bool global, bx_address offset)
{
  symbol_entry_t file(0, filename);
  file.trim_quotes();

  // Detect ELF before falling back to the Bochs text symbol format.
  FILE *probe = fopen(file.name, "rb");
  if (probe == NULL) {
    dbg_printf ("Could not open symbol file '%s'\n", file.name);
    return -1;
  }
  char magic[4];
  size_t got = fread(magic, 1, sizeof(magic), probe);
  fclose(probe);
  if (got == sizeof(magic) && !memcmp(magic, "\x7f" "ELF", 4)) {
    return bx_dbg_load_elf_symbols(file.name, offset);
  }

  // Install symbols in correct context (page table)
  // The file format should be
  // address symbol (example '00002afe _StartLoseNT')

  bx_address context_id = 0;
  if (!global && (bx_isa == NULL || !strcmp(bx_isa->name(), "x86"))) {
    context_id = ((bx_address) BX_CPU(dbg_cpu)->cr3) >> 12;
  }

  context_t* cntx = context_t::get_context(context_id);

  if (!cntx) {
    cntx = new context_t(context_id);
  }

  FILE* fp = fopen(file.name, "rt"); // 't' is need for win32, unixes simply ignore it
  if (!fp) {
    dbg_printf ("Could not open symbol file '%s'\n", file.name);
    return -1;
  }

  // C++/C# symbols can be long
  char buf[512];
  int  line_num = 1;

  while (fgets(buf, sizeof(buf), fp)) {
    // handle end of line (before error messages)
    int len = (int)strlen(buf);
    bool whole_line = (len > 0 && buf[len - 1] == '\n');
    if (whole_line)
      buf[len - 1] = 0;

    // parse
    char* sym_name;
#if BX_SUPPORT_X86_64 && BX_HAVE_STRTOUQ
    bx_address addr = strtouq(buf, &sym_name, 16);
#elif BX_SUPPORT_X86_64 && BX_HAVE_STRTOULL
    bx_address addr = strtoull(buf, &sym_name, 16);
#else
    bx_address addr = strtoul(buf, &sym_name, 16);
#endif
    if (!isspace((unsigned char)*sym_name)) {
      if (*sym_name == 0)
        dbg_printf("%s:%d: missing symbol name\n", file.name, line_num);
      else
        dbg_printf("%s:%d: syntax error near '%s'\n", file.name, line_num, sym_name);
      fclose(fp);
      return -1;
    }
    ++sym_name;

    symbol_entry_t* sym = new symbol_entry_t(addr + offset, sym_name);
    cntx->add_symbol(sym);

    // skip the rest of long line
    while (!whole_line) {
      if (!fgets(buf, sizeof(buf), fp))
        break;
      // actually, last line can end without newline, but then
      // we'll just break at the next iteration because of EOF
      whole_line = (strlen(buf) > 0 && buf[strlen(buf)-1] == '\n');
    }
    ++line_num;
  }
  fclose(fp);
  return 0;
}

// check if s1 is prefix of s2
static bool bx_dbg_strprefix(const char *s1, const char *s2)
{
  if(!s1 || !s2)
    return false;

  size_t len=strlen(s1);

  if(len>strlen(s2))
    return false;
  return strncmp(s1, s2, len)==0;
}

void bx_dbg_info_symbols_command(const char *symbol)
{
  context_t* cntx = context_t::get_context(0);

  if(!cntx) {
    dbg_printf ("Global context not available\n");
    return;
  }

  if(symbol) {
    const context_t::rsym_set_t* rsyms;

    rsyms=cntx->get_all_rsymbols();
    if (rsyms->empty ()) {
      dbg_printf ("symbols not loaded\n");
      return;
    }

    symbol_entry_t probe(0, symbol);
    // remove leading and trailing quotas
    probe.trim_quotes();
    context_t::rsym_set_t::const_iterator iter;
    iter=rsyms->lower_bound(&probe);

    if(iter==rsyms->end() || !bx_dbg_strprefix(probe.name, (*iter)->name))
      dbg_printf ("No symbols found\n");
    else {
      for(;iter!=rsyms->end() && bx_dbg_strprefix(probe.name, (*iter)->name);++iter) {
#if BX_SUPPORT_X86_64 && (BX_HAVE_STRTOULL || BX_HAVE_STRTOUQ)
        dbg_printf (FMT_ADDRX64 ": %s\n", (*iter)->start, (*iter)->name);
#else
        dbg_printf ("%08x: %s\n", (*iter)->start, (*iter)->name);
#endif
      }
    }
  }
  else {
    const context_t::sym_set_t* syms;

    syms=cntx->get_all_symbols();
    if (syms->empty()) {
      dbg_printf ("symbols not loaded\n");
      return;
    }

    context_t::sym_set_t::const_iterator iter;
    for(iter = syms->begin();iter!=syms->end();++iter) {
#if BX_SUPPORT_X86_64 && (BX_HAVE_STRTOULL || BX_HAVE_STRTOUQ)
        if (sizeof(long) == 8)
            dbg_printf ("%16lx: %s\n", (*iter)->start, (*iter)->name);
        else
            dbg_printf ("%16llx: %s\n", (*iter)->start, (*iter)->name);
#else
      dbg_printf ("%08x: %s\n", (*iter)->start, (*iter)->name);
#endif
    }
  }
}

int bx_dbg_lbreakpoint_symbol_command(const char *symbol, const char *condition)
{
  context_t* cntx = context_t::get_context(0);
  if(!cntx) {
    dbg_printf ("Global context not available\n");
    return -1;
  }
  symbol_entry_t probe(0, symbol);
  // remove leading and trailing quotes
  probe.trim_quotes();

  const symbol_entry_t* sym=cntx->get_symbol_entry(probe.name);
  if(sym)
    return bx_dbg_lbreakpoint_command(bkRegular, sym->start, condition);
  dbg_printf ("symbol not found\n");
  return -1;
}

#endif
#endif
