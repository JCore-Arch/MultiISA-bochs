# Third-Party Notices

This repository combines upstream Bochs 3.1 with independently developed
multi-architecture extensions and bundles a small set of firmware test
assets.  The licenses that apply to each part are listed below.

## Upstream Bochs 3.1 core and LGPL VGABIOS

- Paths: `bochs-3.1/`, `bochs-3.1/bios/VGABIOS-lgpl/`,
  `bochs-3.1/bios/BIOS-bochs-*`
- License: GNU Lesser General Public License version 2.1 (LGPL-2.1)
- Full text: `COPYING` and `LICENSE` in the repository root and under
  `bochs-3.1/`

## Elpin Systems VGA BIOS

- Paths: `bochs-3.1/bios/VGABIOS-elpin/`
- License: Permissive license granting free use and distribution with Bochs
- Text: `bochs-3.1/bios/VGABIOS-elpin/VGABIOS-elpin-LICENSE`

## Multi-architecture abstraction layer, non-x86 CPU backends, machine models

- Paths: `bochs-3.1/system.h`, `bochs-3.1/system.cc`, `bochs-3.1/cpu/isa.*`,
  `bochs-3.1/cpu/mmu.h`, `bochs-3.1/cpu/dbg_view.h`,
  `bochs-3.1/cpu/arm/`, `bochs-3.1/cpu/riscv/`,
  `bochs-3.1/cpu/loongarch/`, `bochs-3.1/cpu/linx/`,
  `bochs-3.1/cpu/*/generated/`, `bochs-3.1/machine/`, `tools/`,
  `regen_debug_parser.sh`, `test_all.ps1`
- License: BSD-3-Clause, Copyright (c) 2026, jianglijia
- Independent emulator C/C++ source files under bochs-3.1/ embed both an SPDX identifier and the full
  BSD-3-Clause text at the top of each file. Scripts, YAML descriptions and
  generated tables carry `SPDX-License-Identifier: BSD-3-Clause` at the top;
  the full license text is in `LICENSE-BSD` at the repository root.
- Exceptions under `tools/`:
  1. `tools/isa_desc/x86/opcodes.yaml` is derived from upstream
     `bochs-3.1/cpu/decoder/ia_opcodes*.def` and retains the
     `LGPL-2.1-or-later` license.
  2. `tools/guest-kernels/linx/linx-pto-0.58.6.patch` is a `GPL-2.0-only`
     kernel patch that is only applied when cross-compiling the external guest
     Linux kernel via `tools/build_guest_kernels.sh`; it does not participate
     in compiling or linking the Bochs emulator itself.

## libslirp user-mode networking

- Paths: `bochs-3.1/iodev/network/slirp/`
- License: BSD-3-Clause and MIT
- The source files embed their respective copyright and full license texts in
  their file headers.

## Berkeley SoftFloat 3e

- Path: `bochs-3.1/cpu/softfloat3e/`
- License: BSD-3-Clause, Copyright (c) 2017-2018 The Regents of the
  University of California
- The applicable text is contained in the source files of that directory.

## EDK II OVMF UEFI firmware

- Paths: `bochs-3.1/bios/OVMF/`
- License: BSD-2-Clause-Patent
- Full text: `bochs-3.1/bios/OVMF/LICENSE.txt`

## OpenSBI RISC-V test firmware payloads

- Paths: `bochs-3.1/test-debian/opensbi-*.bin`
- License: BSD-2-Clause
- Text:

```text
Copyright (c) 2018-2022, Western Digital Corporation or its affiliates.
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.
```
