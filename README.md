# MultiISA-bochs：五架构全系统模拟器

基于 Bochs 3.1 改造的全系统模拟器：**单个 `bochs` 可执行文件同时支持 x86-64 / ARM64 / RISC-V64 / LoongArch64 / LinxISA**，通过 bochsrc 的 `arch:` / `machine:` 在运行时选择后端。

当前版本：`v0.7.0`。

## Windows 快速开始（VS2022 / MSBuild）

```bash
git clone https://github.com/JCore-Arch/MultiISA-bochs.git
cd MultiISA-bochs
```

本目录是独立 VS2022 工作树：打开根目录的 `MulArchBochsEx.sln` 即可构建。所有核心 bochsrc
使用相对路径，运行测试/模拟器时保持工作目录为仓库根目录即可。

构建（VS2022 或 MSBuild）：

```powershell
MSBuild MulArchBochsEx.sln /m /p:Configuration=Release `
  /p:Platform=x64 /p:PlatformToolset=v143
```

输出：`bochs-3.1\obj-release\bochs.exe`。

> 如果从其他路径复制本目录，只需保证用仓库根目录作为工作目录。

## Linux 快速开始（autotools + pytest）

Linux 主线使用上游 autotools，不依赖 VS2022。平台配置已拆分：
`config.h` 是分发头，Windows 使用 `config-win.h`，Linux 由 configure
生成 `config-linux.h`，因此同一工作树可同时保留两套构建。

依赖（Ubuntu/Debian）：

```bash
sudo apt install build-essential autoconf bison flex libreadline-dev \
  libx11-dev libxpm-dev libxrandr-dev libsdl2-dev python3 python3-venv \
  python3-yaml
```

构建：

```bash
tools/build_linux.sh          # 输出 build-linux/bochs
# 或指定并行度：
tools/build_linux.sh -j 16
```

构建日志写入 `logs/build-linux-*.log`。

命令行回归测试（纯 Python/pytest，304 项）：

```bash
python3 -m venv .venv
.venv/bin/pip install -r tools/pytests/requirements.txt
.venv/bin/pytest -q tools/pytests
# 或使用封装脚本（transcript 写入 logs/pytest-*.log）：
tools/run_linux_tests.sh
```

五 ISA Linux 自动登录测试矩阵（需要 `boot.fs/` 大镜像，耗时较长）：

```bash
.venv/bin/pytest -q tools/pytests --run-linux-boot
```

五 ISA X11 GUI 登录与显示后端矩阵（需要 `DISPLAY`/Xvfb；会打开真实
Bochs 窗口、注入键盘并保存截图）：

```bash
.venv/bin/pytest -q tools/pytests --run-gui-login
# CI 示例：
# Xvfb :99 -screen 0 1280x1024x24 &
# DISPLAY=:99 .venv/bin/pytest -q tools/pytests --run-gui-login
```

测试中间产物（`.out/.err/.cmds.txt`）写入 `tests/pytest/`，自动登录
stdout/stderr 写入 `tests/pytest/login/`，GUI 截图写入
`tests/pytest/gui/`，显示回归截图/镜像写入 `tests/pytest/display/`；
Bochs 运行日志与机器控制台统一写入 `logs/`。

当前验证基线：核心回归 `pytest -q tools/pytests` 共 **304 项**；五 ISA Linux
登录测试（`test_linux_boot.py --run-linux-boot`）共 **5 项**（x86-64 / RISC-V64 /
ARM64 / LoongArch64 / LinxISA）。X11/SDL2 图形与登录测试可在具备 X11/Xvfb 的
环境下通过 `--run-gui-login` 执行。

## VS2022 五 ISA 调试启动器

解决方案中的 **Debug Launchers** 文件夹包含 5 个 Utility 调试启动项目：

| 项目 | 架构 | bochsrc |
|---|---|---|
| `debug_x86` | x86-64 | `bochsrc.debug.x86` |
| `debug_riscv` | RISC-V64 | `bochsrc.debug.riscv` |
| `debug_arm64` | ARM64 | `bochsrc.debug.arm64` |
| `debug_loongarch` | LoongArch64 | `bochsrc.debug.loongarch` |
| `debug_linx` | LinxISA | `bochsrc.debug.linx` |

选择项目后按 F5，会以仓库根为工作目录、用绝对路径加载配置：

```text
bochs-3.1\obj-debug\bochs.exe -q -f "<仓库根>\bochs-3.1\test-debian\<bochsrc>" -dbg
```

注意：VS 的 F5 启动的是**启动项目**，仅在解决方案资源管理器中点选项目不够。
请在目标 `debug_<isa>` 项目上右键 → **设为启动项目**，再按 F5。
`bochs` 主工程只负责构建，不绑定任何 ISA 配置；5 个启动器各自且只引用
自己的 `bochsrc.debug.<isa>`，不会出现某架构误用 x86 配置的情况。

Release 配置使用 `bochs-3.1\obj-release\bochs.exe`。这些项目只负责启动/调试，
不参与源码编译；它们依赖 `bochs` 工程，F5 时会先构建 `bochs`。

目录关系（所有相对路径均以仓库根为基准）：

```text
MulArchBochsEx.sln                          解决方案，位于仓库根
bochs-3.1\vs2019\debug_<isa>.vcxproj        5 个调试启动器工程
bochs-3.1\obj-debug\bochs.exe               Debug 被调试程序（Release 用 obj-release）
bochs-3.1\test-debian\bochsrc.debug.<isa>   各 ISA 的调试配置
<仓库根>                                    调试工作目录 = $(ProjectDir)..\..
logs\bochsout-debug-<isa>.txt               配置文件写入的运行日志
bochs-3.1\test-debian\bochsrc.linx-linux-login  LinxISA Linux 完整启动/登录调试配置（GUI）
```

各配置行为：

- `x86` / `riscv` / `arm64` / `loongarch` / `linx`：5 个 `debug_<isa>` 均默认运行
  内置自检负载，`display_library: nogui`，适合断点、单步、观察点等调试器操作。
- 完整 LinxISA Linux 启动与 root/linx 登录流程的调试使用
  `bochsrc.linx-linux-login`（`firmware:` + `initrd:`，`display_library: win32`）。

核心回归（无需外部镜像）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File test_all.ps1
```

`test_all.ps1` 使用 `bochs-3.1\obj-release\bochs.exe`。

可选 Linux 端到端（LoongArch initramfs、LinxISA Linux）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File test_all.ps1 -IncludeLinuxBoots
```

五 ISA Linux 登录矩阵（x86-64 / riscv64 / arm64 / loongarch64 / linxisa）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\tests\test_5isa_boot_matrix.ps1
# 已有 PASS 结果时快速复验：
powershell -NoProfile -ExecutionPolicy Bypass -File tools\tests\test_5isa_boot_matrix.ps1 -SkipExisting
```

矩阵逐项调用各 ISA 登录脚本（目标清单在 `tools\tests\matrix_targets.txt`），
汇总写入 `tests\linux-login-summary.txt`，仅当五项全部 PASS 时返回 0；
各 ISA 的 bochsout/console/stdout 日志统一在 `logs\`，结果文件、截图与
ARM64 initramfs 构建产物在 `tests\`。登录脚本还会把机器控制台另存为
`logs\bochs-console-<isa>-login.log`，避免后续 `test_all.ps1` 自检覆盖
同名 `virt_*` 控制台日志。

全量验证（核心回归 + 五 ISA 登录矩阵，单进程内依次执行并汇总）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\tests\run_full_validation.ps1
# 复用已有 PASS 的登录结果：
powershell -NoProfile -ExecutionPolicy Bypass -File tools\tests\run_full_validation.ps1 -SkipExistingLogins
```

报告写入 `tests\full-validation-report.txt`，运行日志（transcript）写入
`logs\full-validation-<stamp>.log`；矩阵驱动支持 `-Only <isa,...>` 选择
单/多 ISA、`-Retries N` 自动重试失败项。

## 目录结构

```
MulArchBochsEx.sln         VS2022 根解决方案（引用 bochs-3.1/vs2019 工程）
VERSION                    版本号（0.7.0）
THIRD_PARTY_NOTICES.md     第三方组件与许可证声明
bochs-3.1/                 精简 Bochs 源码（MSVC v143 工程）
  cpu/isa.h/.cc            五 ISA 统一接口 / 解释器基类 / 调试器钩子
  cpu/isa_x86.cc           x86 原生 BX_CPU_C 适配器
  cpu/riscv/riscv.cc       RISC-V64 解释器
  cpu/arm/arm64.cc         ARM64 解释器
  cpu/loongarch/           LoongArch64 解释器
  cpu/linx/linx.cc         LinxISA 解释器
  machine/                 machine_pc / machine_simple / virt_*
  bx_debug/                内部调试器（含 vwatch/条件断点/MMIO 观测）
  test-debian/             五 ISA 测试配置与小型自包含负载
docs/                      架构、对比、流水线、调试可行性文档
tools/                     运行/截图/路径辅助脚本
tools/isa_desc/            统一指令元数据 + 分 ISA 生成器/校验器
test_all.ps1               五 ISA 全量回归入口
regen_debug_parser.sh      重新生成 bx_parser.cc/.h、bx_lexer.c
```

## 内部调试器

启动：

```powershell
bochs-3.1\obj-release\bochs.exe -q -f bochs-3.1\test-debian\bochsrc.linx.nogui -dbg
# Linux：
# build-linux/bochs -q -f bochs-3.1/test-debian/bochsrc.linx.nogui -dbg
```

常用命令：

| 类别 | 命令 |
|---|---|
| 寄存器 | `r` / `regs`、`info cpu`（非 x86 附带系统寄存器） |
| 执行控制 | `c`、`s N`、`rla <addr>`、`lb <addr>`、`pbreak <addr>` |
| 条件断点 | `lb 0x10 if "$pc == 0x10"`、`pbreak 0x10 if "$a0 == 0"` |
| 内存 | `x /16xb <va>`、`xp /16xb <pa>`、`setpmem`、`loadmem`、`writemem` |
| 页表/TLB | `page <va>`、`tlb <va>`、`info tab`、`info tlb`（非 x86，全表 dump） |
| 系统/向量表 | `info cpu`、`info idt`、`info ivt` |
| 观察点 | `watch read|write <pa> [len]`、`vwatch read|write <va> [len]`（非 x86）、`unwatch`、`vunwatch`（非 x86） |
| 设备观测 | `info device`、`info device mmio`、`info device uart`、`info device plic|clint|rtc`、`info device gic|pl011`、`info device virtio`、`info device irq` |
| 快照 | `snapshot "save"|"load" "<path>"`（保存/恢复架构状态与内存快照，非 x86） |
| 其他 | `crc <pa1> <pa2>`、`u`（五 ISA 指令级反汇编；LinxISA 覆盖常用 16/32/48 位子集）、`info pipeline`（当前 PC 的 fetch/decode/opcode/flags/bytes/last-step） |

说明：

- 非 x86 条件表达式的 `$reg` / `$pc` 支持 `x2`、`sp`、`r0`、`zero` 等别名
- 物理观察点挂在 machine 内存路径，覆盖 RAM 与 MMIO
- 虚拟观察点挂在各 ISA load/store/fetch 路径
- 仍为 x86 专用的命令：`info gdt/ldt/tss`、`creg/dreg`、`take/query`、
  `modebp/vmexitbp`；`p`（step over）在非 x86 下按调用/非调用自动处理
- `u` 在 RISC-V（RV64I/M/A/Zicsr）、ARM64（分支/访存/算术子集）、
  LoongArch（基础整数/分支/CSR）、LinxISA（16/32/48 位常用子集）输出
  mnemonic 与分支目标，未知编码回退 `.2byte`/`.word`/`.6byte`/`.8byte`
- `info device irq` 回放最近 64 条 IRQ level/ack/eoi 事件（PLIC/GIC/timer/UART）

### LinxISA 调试增强

以下名称/字段与 LinxISA v0.58 规范及 `LinxISA/linux` 的
`arch/linx/include/asm/ssr.h`、`uapi/asm/ptrace.h` 对齐。

- `sreg`：按 ACR1 官方名称打印 SSR（ECSTATE/EVBASE/TRAPNO/TRAPARG0/ETEMP/
  FUTO/ECONFIG/IPENDING/TOPEI/EOIEI/EBPC/EBARG/ETPC/EBPCN/MMTBASE/MMCONFIG/
  TIMER_*/XBINFO/ACR_PARAM），并解码：
  - `CSTATE/ECSTATE`：ACR0/1/2、I/E/BI/P 位
  - `TRAPNO`：E（异常/中断）、ARGV、cause、trapnum
  - `EVBASE`：地址掩码后的 base 与低 12 位
  - `MMTBASE`：PBYP/ASID/PPN；`MMCONFIG`：enable/mode/Q/VA bits
  - `IPENDING`：external/timer/software；`ECONFIG`：mode/vector/cube
  - `ELPR0..7`：实时 t1..t4/u1..u4 值
- `sreg` 追加 `last SSR`：最近一次 guest `ssrget/ssrset/ssrswap` 的
  R/W、官方名称、索引、值与 PC；`sreg`/`info cpu` 可据此定位内核
  保存/恢复上下文时的 SSR 访问
- `u` 反汇编 SSR 访问指令时附带官方名称（如 `ssrset 0x1 (GP), a0`、
  `hl.ssrget a0, 0x20 (CSTATE)`、`c.ssrget t, 0x1 (GP)`）
- `set $CSTATE = ...`、`set $MMTBASE = ...`、`set $EVBASE = ...`：按名称读写 SSR；
  写 MMTBASE/MMCONFIG/TCR/CSTATE 会自动刷新 TLB
- 额外支持 `$tpc/$bpc/$bpcn/$brtype/$brtarget/$lra/$flag` 别名
- `p|n|next`：识别 `bstart.call/bstart.icall/start.icall`，运行到顺序返回 PC；
  非调用指令退化为单步
- `bt [n]` / `print-stack [n]` / `where`：基于 `sp`/`ra`/`s0`（官方 frame pointer）
  的回溯与栈扫描；加载符号后自动显示 `symbol+offset`
- `info flags`：显示 `flags` 的 SETC 条件位及 `CSTATE` 的 ACR/I/E/BI/P 解码
- `info linux`：显示 ACRC 客户机 ABI 状态（TP/GP、syscall 计数、最近一次
  syscall 的 nr/args/ret/handled），并按官方 `pt_regs` 布局打印
  tpc/bpc/bpcn/lra/flag/sp/ra/s0/a0/gp/tp/cstate/traparg0/trapno；
  解码后的 `last trap`（exception/interrupt、trapnum/名称、cause/argv/arg0）
- `info ivt`：反汇编 EVBASE 的 64 个 trap vector 槽位（按 trapnum 名称
  标注 insn-exp/data-exp/block-trap/syscall/breakpoint/interrupt），
  并列出最近 8 次异常/中断（E/ARGV/cause/trapnum、cstate、pc/tpc/arg0）
- `set $trapstop/$syscallstop/$irqstop = 1`：事件断点；`c` 在异常 trap、
  ACRC syscall 或中断投递后停下（`$eventstop` 可一次打开三者）
- `trace on|off`：对 `c`/`s` 打开逐指令反汇编跟踪（`s N` 时逐步输出）
- `trace-reg on|off`：在逐指令跟踪中只输出发生变化的寄存器（old -> new）
- `trace-mem on|off`：输出每条指令的 load/store（R/W、VA、size、data）
- `ldsym "boot.fs/linx-boot/linx-vmlinux.elf"`：自动识别 ELF32/ELF64 小端
  `.symtab` 并加载到全局符号表；之后可用
  `slist "start_kernel"`、`lb "start_kernel"` 和带符号的 `u`

## 五 ISA 运行配置

| ISA | 自检/配置 | 说明 |
|---|---|---|
| x86-64 | `bochsrc.x86-dbg` | 无需磁盘，调试器/回归用 |
| x86-64 Linux | `bochsrc.amd64gui` / `bochsrc.amd64-serial` | GUI 或 `tools\tests\test_x86_64_serial_login.ps1` 串口自动登录 |
| RISC-V | `bochsrc.riscv` | 内置自检（含 Sv39） |
| RISC-V Linux | `bochsrc.riscv13login` / `bochsrc.riscv13login.nogui` | 测试镜像自动登录 root；`tools\run_riscv_gui.ps1 -AutoExit` 验证登录 |
| ARM64 | `bochsrc.arm64` | 内置自检 |
| ARM64 Linux | `bochsrc.arm64-login-initrd.nogui` | Debian 6.12 内核 + 内置登录 initramfs；`tools\run_arm64_initrd_login.ps1`，root/bochs |
| LoongArch64 | `bochsrc.la64` | 内置自检 |
| LoongArch Linux | `bochsrc.la64-linux.gui` | 使用 `boot.fs/loongarch-boot/vmlinux`（内置 DTB/initramfs，由 `prepare_boot_images.sh` 准备）；`tools\run_la64_gui.ps1 -AutoExit` 验证 root/bochs 登录 |
| LinxISA | `bochsrc.linx` / `bochsrc.linx.nogui` | 内置自检；GUI 与非图形模式两版 |
| LinxISA Linux | `bochsrc.linx-linux-login` | `tools\run_linx_login_gui.ps1`，root/linx 登录 |

VS2022 的 5 个 `bochsrc.debug.<isa>` 配置
（`x86` / `riscv` / `arm64` / `loongarch` / `linx`）均默认运行内置自检负载并固定
`display_library: nogui`，日志写入 `logs/bochsout-debug-<isa>.txt`。
完整 LinxISA Linux 启动与登录调试使用 `bochsrc.linx-linux-login`。

直接运行非调试内置自检配置时，ARM64 与 LinxISA 的控制台输出写入
`logs/bochs-console-virt_*.log`。

外部客户机启动镜像（`boot.fs/`）不纳入 Git 跟踪；x86-64 / ARM64 / RISC-V64
由 `tools/prepare_boot_images.sh` 从 Debian 官方云镜像源与 OpenSBI 官方发布包下载并在本地组装，
LoongArch64 / LinxISA 可通过仓库脚本从上游源码交叉编译，或从本仓库
GitHub Release `v0.7.0` 获取预编译客户机内核包（同一 Release 页面同步提供
完整对应 GPL-2.0 内核源码包）。核心 bochsrc 已指向这些相对路径。运行日志
统一写入 `logs/`，测试结果与截图写入 `tests/`。

外部镜像与客户机内核的完整准备流程：

```bash
tools/prepare_boot_images.sh fetch                  # 下载 Debian 13 云镜像、OpenSBI 与预编译客户机内核（加 --build-kernels 可本地交叉编译）
tools/prepare_boot_images.sh all                    # 批量转换镜像、注入自动登录并组装内核/initrd
tools/build_guest_kernels.sh --help                 # 独立交叉编译 LoongArch64 / LinxISA 客户机内核与配套源码包
```

`prepare_boot_images.sh` 与登录测试 initramfs 构建的宿主机依赖（Ubuntu/Debian）：
`qemu-utils e2fsprogs curl xz-utils zstd openssl gcc-riscv64-linux-gnu gcc-aarch64-linux-gnu`。

镜像格式转换与预处理（qcow2 → raw、Debian nocloud 的 machine-id/密码/
serial-getty 自动登录等）可使用：

```bash
tools/prepare_boot_images.sh convert <src.qcow2> boot.fs/amd64-boot/debian-13-nocloud-amd64-test.raw
tools/prepare_boot_images.sh provision amd64 boot.fs/amd64-boot/debian-13-nocloud-amd64-test.raw
tools/prepare_boot_images.sh all   # 从 boot.fs/.download 批量转换+预处理
```

`provision` 直接用 `debugfs` 操作 root 分区，不需要 root 权限或 `losetup`；
RISC-V 会同时把 root 分区 PARTUUID 改为 bochsrc 中的 `0692ea27-...`。

## 已验证状态

- 核心回归：Linux **304/304 通过**（`tools/run_linux_tests.sh` /
  `tools/ci_linux_core.sh`），Windows **299/299 通过**（`test_all.ps1`）
- 五 ISA Linux 登录矩阵：**x86-64 / riscv64 / arm64 / loongarch64 / linxisa 全部 PASS**
  （`tools\tests\test_5isa_boot_matrix.ps1`，目标清单 `tools\tests\matrix_targets.txt`，
  汇总 `tests\linux-login-summary.txt`）
- 含 LoongArch/Linx Linux 启动：按 `-IncludeLinuxBoots` 单独验证
- x86-64 Debian 13：GUI `root/bochs`；串口 ttyS0 自动登录 root（已验证）
- RISC-V Debian 13：OpenSBI 1.9 → Linux 6.12 → systemd → root shell
  （`serial-getty@ttyS0` 自动登录；已验证 `root@bochs:~#`）
- LoongArch64 Linux 6.16.8：内置登录 initramfs → login → `bochs-la64` shell（root/bochs，已验证）
- LinxISA Linux 6.18.8：登录 initramfs → `root@linx` shell（root/linx，已验证）
- ARM64 Debian 6.12 内核 + 内置登录 initramfs：`rdinit=/init` 固定账号
  root/bochs 登录、`uid=0(root)`、`ARM64-LOGIN-OK`（已验证；需
  `nokaslr kpti=off`，见 `tools\run_arm64_initrd_login.ps1`）
- ARM64 完整 Debian rootfs：KPTI entry trampoline 写往高地址
  `VBAR_EL1`（`0xffffffff_ff5f5800`），当前页表无法映射，systemd 路径仍有已知限制
- ARM64 原子扩展：LSE 指令（LDADD/LDCLR/LDEOR/LDSET/LDSMAX/LDSMIN/
  LDUMAX/LDUMIN/SWP/CAS/CASP 及 A/L/AL 变体）可执行并在 `u`/trace 中反汇编；
  `ID_AA64ISAR0.ATOMICS=2`，ARM64 内核与登录流程已在实际使用 LSE 的路径下验证；
  内置自检输出 `LSE=Y`
- ARM64 内置调试器：自检 + Debian 内核态（TTBR0/TTBR1 页表 walk、TLB、
  VBAR 异常向量表、高地址 `u`/`x`）全量验证通过
- ARM64 调试增强：`$sctlr_el1/$tcr_el1/$ttbr0_el1/$ttbr1_el1/$vbar_el1/
  $esr_el1/$far_el1/$elr_el1/$spsr_el1/$amair_el1/$cnt*` 等系统寄存器命名读写，
  `sp/fp/lr/pstate/flags/daif` 别名，PSTATE/DAIF/SCTLR/TCR/TTBR/ESR/SPSR 解码，
  `$d0/$s1/$h2/$b3/$q4/$fpcr/$fpsr` FP/SIMD 与 FP 控制寄存器读写，
  `info linux` AArch64 `pt_regs`/SVC/TPIDR 视图，`trace-reg`/`trace-mem`，
  trap/SVC/IRQ 事件断点，`info ivt` 向量反汇编 + 最近异常历史
  （type/from_el/ESR EC/FAR/ELR/vector），`u` 支持 mrs/msr、eret、
  wfi/wfe、barrier、movn/mov、add/sub/logical shifted、madd/mul、
  lsl/lsr/asr、ldr literal 及 pre/post-index/register-offset 访存
- RISC-V 内置调试器：自检 Sv39 + Debian 内核态 Sv57（四级页表、256 项 TLB、
  mtvec/stvec 向量表、500M 步内核会话、高地址 `u`/`x`）全量验证通过
- RISC-V 调试增强：`$mstatus/$mtvec/$mepc/$mcause/$mtval/$satp` 等 CSR
  命名读写，`flags` 别名，mstatus/satp 解码，`info linux` RV64
  `pt_regs`/ECALL 视图，`trace-reg`/`trace-mem`，trap/ECALL/IRQ 事件断点，
  `info ivt` 向量反汇编
- LoongArch 内置调试器：自检 + Linux 内核态（DMW/TLB、EENTRY 向量表、
  `page`/`tlb` 与高地址访存）验证通过
- LoongArch 调试增强：`$crmd/$prmd/$ecfg/$estat/$era/$badv/$eentry/$dmw0..3/
  $tcfg/$tval/$cntc/$ks0..8` 等 CSR 命名读写，`flags` 别名与 CRMD 解码，
  `sreg` 追加 PRMD/ECFG/ESTAT/DMW/定时器解码，`info linux` LA64
  `pt_regs`/syscall 视图，`trace-reg`/`trace-mem`，trap/SYS/IRQ 事件断点，
  `info ivt` 按异常码名称逐项反汇编，`jirl r1` 调用分类
- 非 x86 对标 x86-64 基线：ARM64/RISC-V/LoongArch 寄存器写、
  `pbreak`/`rla`、读写观察点，以及 x86 专属命令的后端隔离检查；支持寄存器别名读写
- 非 x86 系统寄存器最近访问记录：ARM64/RISC-V/LoongArch 的 `sreg`/`info cpu`
  追加 `last sysreg`/`last CSR` 访问（R/W、名称+索引、值、PC）；
  LinxISA 追加 `last SSR`。可直接定位内核 trap entry/exit、上下文
  保存/恢复中的系统寄存器读写
- 非 x86 trap 历史对齐：ARM64 `info ivt` 最近 8 次异常、LinxISA 最近 8 次
  trap、RISC-V `Recent traps`（cause 名称/tval/epc）、LoongArch
  `Recent exceptions`（code 名称/badv/era）
- 非 x86 FP/SIMD 命名寄存器：ARM64 `$dN/$sN/$hN/$bN/$qN`+`$fpcr/$fpsr`、
  RISC-V `$f0..$f31`、LoongArch `$f0..$f31/$v0..$v31` 均可命名读写，
  `fpu` 视图同步显示
- 非 x86 `trace-reg on` 除 GPR/FP 变化外，还输出当前指令的系统寄存器
  访问（`sysreg: W mscratch=0x...` / `tpidr_el0` / `misc` / `GP`），
  与 `trace` 指令流、`trace-mem` 访存流一起构成寄存器/内存/系统寄存器
  三层逐指令跟踪
- 符号化调试视图：`ldsym` 加载 ELF 后，`r` 的 pc、`info pipeline`、
  `bt`/`where`、`page`/`tlb`、`trace` 指令行和 `trace-mem` 数据地址
  自动附带 `symbol+offset`（`set $pc = "symbol"` 可直接跳到符号）
- 非 x86 系统寄存器观察点：`set $sysregwatch = <idx>` 后 `c` 在 guest
  访问匹配系统寄存器时停下（`ISA stopped (sysreg watch)`）；
  `set $sysregwatchmode = 1|2|3` 选择写/读/读写（默认写），再 `+4`
  （如 `5/6/7`）表示仅在写入值实际变化时触发；`sreg` 显示目标、
  方向与 `+chg`。索引语义：ARM64 打包 SYSKEY、RISC-V CSR 地址、
  LoongArch CSR 编号、LinxISA SSR 低 12 位；`$srwatch` 为通用别名
- 观察点命中计数：`watch`/`vwatch` 列表显示每个物理/虚拟观察点的
  `hits=N`，便于判断断点/观察点是否被高频触发或从未命中
- 断点命中计数：`blist` 为解释器后端的每个 `lb`/`pbreak` 条目显示
  `hits=N`（条件不满足不计），继续执行时不会因入口重触发而重复计数
- 非 x86 trap 过滤：`set $trapfilter = <n>` 将 `$trapstop` 限定为指定
  ARM64 ESR EC / RISC-V cause / LoongArch Ecode / LinxISA trapnum；
  0 表示不过滤，`sreg` 显示当前过滤条件（`trapfilter:`）
- ARM64 `bt` 按 AArch64 frame record 展开（`[fp]`=saved x29、
  `[fp+8]`=saved x30），RISC-V/LoongArch/LinxISA 继续使用
  `[fp-8]`/`[fp-16]` 布局，帧链均带循环/范围保护
- 非 x86 `fpu` 寄存器组视图：ARM64 v0–v31+FPCR/FPSR、RISC-V f0–f31+fcsr、
  LoongArch f0–f31+LSX v0–v31；LinxISA 明确提示无 FPU
- 非 x86 解释器统一继承 `bx_isa_templ_c<Traits>` CRTP 骨架；
  `bx_isa_c` 接口与 x86 适配器保持不变
- 统一指令元数据（`tools/isa_desc/`）：LoongArch 239 条/20 桶
  与译码表逐项一致，100,956 个编码 0 差异；RISC-V 55 条子集
  往返 55/55，ARM64 38 条（646 例手写对照）、LinxISA 63 条
  （16/32/48 位，1,071 例手写对照）均 0 差异；x86-64 从
  `ia_opcodes*.def` 导入 3,686 条指令元数据目录
- 生成表通过编译开关 `BX_SUPPORT_GEN_INSN_TABLES` 接入运行时：
  各 ISA 在 reset 时执行一次生成表解码自检，执行语义仍由手写后端负责
- 生成式反汇编格式化器接管 `dbg_disasm` 子集：ARM64 38 条
  （含 TBZ/TBNZ、LDP/STP/LDPSW）、LinxISA 63 条全覆盖（含
  FENTRY/FEXIT 栈大小、CMP 源修饰符、HL PC 相对目标）；输出与手写
  路径逐字节一致，耗时与手写反汇编处于同一量级，其余编码回退手写反汇编
- 统一流水线抽象：`bx_decoded_insn_c` + `read_virtual`/`write_virtual`
  + `fetch_insn`/`decode_insn`/`pipeline_step`；五 ISA 共用取指窗口、
  结构化译码记录和单步轨迹，`decode_opcode_id()` 接入生成译码表
- `u` 与 `s` 单步统一走流水线接口：`u` 先取指再经统一译码格式化，
  `s` 打印 `decoded: <text>`；运行主循环仍走无额外开销的 `step()`
- 运行时译码边界：生成表仅用于自检、opcode id 查询与反汇编，不替换
  `fetchdecode` 及各非 x86 手写执行译码路径

## 已知限制 / 下一步

- ARM64 KPTI：`kpti=on` 时内核初始化可正常完成（DCZID/TBI 已处理），
  用户态 entry trampoline 页表安装尚未实现；运行配置使用 `kpti=off`
- LinxISA timer IRQ 开启后的 idle/scheduler 停滞
- 设备寄存器 dump 已覆盖 PLIC/CLINT/GIC/RTC/PL011/virtio，更多平台设备待补
- 快照/恢复覆盖 RISC-V/ARM64/LoongArch64/LinxISA（`snapshot "save"|"load" "<path>"`），
  x86 仍走原生调试器；多 ISA gdbstub 待补
- ARM64 用户态 systemd sandboxing
- RISC-V journald/networkd 规避项
- LoongArch Debian 用户态需要 LSX/LASX
- 非 x86 machine 仍只有 80×25 文本控制台，无 VGA 图形/鼠标
- X11 主机为 8bpp 时 VBE 高彩色模式无索引色转换；SDL2 旧 tile 路径
  仅支持 8bpp（VBE 走新 API，不受影响）

## 开发约定

- 新增 ISA：实现 `bx_isa_c` 并在 `bx_isa_registry_c` 注册
- 新增 machine：实现 `bx_machine_c`（可复用 `bx_machine_simple_c`）并注册
- 新增非 x86 指令：优先在 `tools/isa_desc/<isa>/insns.yaml` 增加一条
  记录，运行 `insn_gen.py` 生成译码/反汇编/测试元数据，再在 ISA 后端
  实现 `semantics` 处理函数；`insn_verify.py` 校验后再接入运行时
- 运行时自检开关：`BX_SUPPORT_GEN_INSN_TABLES`（MSVC 在
  `bochs-3.1/config-win.h` 中默认开启 `BX_SUPPORT_GEN_INSN_TABLES=1`；
  autotools 通过 `--enable-gen-insn-tables` 开启，裸跑 `configure` 时默认关闭，
  而 `tools/build_linux.sh` 已默认传入该开关）。
  生成器会将 `<isa>_decode.inc` 输出到 `bochs-3.1/cpu/<isa>/generated/`，启用后各后端在 reset 时执行生成表自检
- 调试器扩展点：
  - 执行控制：`bx_isa_interpreter_c::dbg_run_until_event()/dbg_step_n()`
  - 物理观察点：`bx_machine_c` 观察点表 + `bx_machine_simple_c::read_phys/write_phys`
  - 虚拟观察点：各 ISA 访存路径调用 `dbg_va_watch_check()`
  - 页表/系统寄存器/向量表：`dbg_walk_page/dbg_walk_tlb/dbg_dump_sysregs/dbg_dump_trap_table`
- 修改 `bx_parser.y` / `bx_lexer.l` 后必须重新生成：

```bash
bash regen_debug_parser.sh
```

  脚本使用 bison 3.8.2 / flex 2.6.4，并自动完成两处必需后处理：
  - `bx_parser.cc` 末尾补 `#endif /* if BX_DEBUGGER */`
  - `bx_parser.h` 的 `bxlval` 在 C++ 下声明为 `extern "C"`

- 提交前至少运行（Linux 与 Windows 两套核心回归）：

```bash
tools/ci_linux_core.sh        # 或 tools/run_linux_tests.sh，核心回归 304/304
```

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File test_all.ps1   # 核心回归 299/299
```

## 文档

- [docs/bochs-5isa-comparison.md](docs/bochs-5isa-comparison.md)
- [docs/bochs-5isa-microarchitecture.md](docs/bochs-5isa-microarchitecture.md)
- [docs/bochs-5isa-pipeline.md](docs/bochs-5isa-pipeline.md)
- [docs/bochs-5isa-uml-class-design.md](docs/bochs-5isa-uml-class-design.md)
- [docs/bochs-5isa-source-analysis.md](docs/bochs-5isa-source-analysis.md)
- [docs/bochs-linx-addressing.md](docs/bochs-linx-addressing.md)
- [tools/isa_desc/README.md](tools/isa_desc/README.md)（统一指令元数据与生成器）

## 许可证

工程整体继承上游 Bochs 3.1 的 LGPL-2.1（见 `COPYING` / `LICENSE`）。新增的独立
多架构抽象层、非 x86 CPU 后端及 `machine/` 平台模型采用 BSD-3-Clause
（Copyright (c) 2026, jianglijia）。随仓固件测试资产（EDK II OVMF
BSD-2-Clause-Patent、OpenSBI BSD-2-Clause）的许可证说明详见
`THIRD_PARTY_NOTICES.md`。本源码仓库不包含 Linux 内核二进制。
