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
//  x86 PC machine model (adapter over the existing bx_devices_c).
//
/////////////////////////////////////////////////////////////////////////

#include "bochs.h"
#include "param_names.h"
#include "gui/siminterface.h"
#include "memory/memory-bochs.h"
#include "iodev/iodev.h"
#include "machine/machine.h"

#define LOG_THIS genlog->

class bx_machine_pc_c : public bx_machine_c {
public:
  const char *name() const { return "pc"; }

  void init(BX_MEM_C *mem) { bx_devices.init(mem); }
  void reset(unsigned type) { bx_devices.reset(type); }
  void register_state() { bx_devices.register_state(); }
  void after_restore_state() { bx_devices.after_restore_state(); }

  // x86 PC firmware: system BIOS, optional ROMs and optional RAM images.
  // This used to be open-coded in bx_init_hardware().
  void load_firmware(BX_MEM_C *mem) {
    if (SIM->get_param_string(BXPN_ROM_PATH)->isempty()) {
      BX_ERROR(("No romimage to load. Is your bochsrc file loaded/valid ?"));
    }

    // First load the system BIOS (VGABIOS loading moved to the vga code)
    mem->load_ROM(SIM->get_param_string(BXPN_ROM_PATH)->getptr(),
                  SIM->get_param_num(BXPN_ROM_ADDRESS)->get(), 0);

    char pname[16];

    // Then load the optional ROM images
    for (int i = 0; i < BX_N_OPTROM_IMAGES; i++) {
      sprintf(pname, "%s.%d", BXPN_OPTROM_BASE, i + 1);
      bx_list_c *base = (bx_list_c*) SIM->get_param(pname);
      if (!SIM->get_param_string("file", base)->isempty())
        mem->load_ROM(SIM->get_param_string("file", base)->getptr(),
                      SIM->get_param_num("address", base)->get(), 2);
    }

    // Then load the optional RAM images
    for (int i = 0; i < BX_N_OPTRAM_IMAGES; i++) {
      sprintf(pname, "%s.%d", BXPN_OPTRAM_BASE, i + 1);
      bx_list_c *base = (bx_list_c*) SIM->get_param(pname);
      if (!SIM->get_param_string("file", base)->isempty())
        mem->load_RAM(SIM->get_param_string("file", base)->getptr(),
                      SIM->get_param_num("address", base)->get64());
    }
  }

  void shutdown() { bx_devices.exit(); }

  bool read_phys(bx_phy_address addr, unsigned len, void *buf) {
    Bit8u *p = (Bit8u *) buf;
    while (len > 0) {
      unsigned n = 4096 - (unsigned)(addr & 0xfff);
      if (n > len) n = len;
      BX_MEM(0)->readPhysicalPage(NULL, addr, n, p);
      addr += n; p += n; len -= n;
    }
    return true;
  }

  bool write_phys(bx_phy_address addr, unsigned len, const void *buf) {
    const Bit8u *p = (const Bit8u *) buf;
    while (len > 0) {
      unsigned n = 4096 - (unsigned)(addr & 0xfff);
      if (n > len) n = len;
      BX_MEM(0)->writePhysicalPage(NULL, addr, n, (void *) p);
      addr += n; p += n; len -= n;
    }
    return true;
  }

  void set_irq(unsigned line, unsigned type, bool level) {
    bx_devices.pluginPicDevice->set_irq_level(line, (Bit8u) type, level);
  }
};

bx_machine_c *bx_machine_pc_create(void)
{
  return new bx_machine_pc_c();
}
