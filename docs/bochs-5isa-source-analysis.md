# Bochs 5-ISA 多架构模拟器源码分析（文本架构版）

- 分析对象：`MultiISA-bochs`
- 当前版本：`v0.7.0`（Linux 串口自动登录、GUI 登录、显示、寻址/内存与 OO 抽象）
- 分析范围：`bochs-3.1/` 五 ISA 改造、machine 抽象、GUI/显示子系统、寻址/内存子系统、内部调试器、指令元数据、测试与登录基础设施
- 说明：本文全部使用文本/ASCII 架构图；不依赖 Mermaid 或外部绘图工具。行号基于当前工作树。

---

## 0. 结论摘要

1. 工程用 **Strategy + Abstract Factory + Template Method + CRTP** 把 Bochs 从 x86 专用模拟器改造成可运行时选择 ISA / machine 的全系统模拟器。
2. x86 走 **Adapter** 复用原生 `BX_CPU_C`；RISC-V、ARM64、LoongArch、LinxISA 走 **解释器**，共享 `bx_isa_interpreter_c` 的取指、译码、单步、断点、观察点、事件停止和跟踪骨架。
3. `bx_machine_c` 统一内存、MMIO、固件、启动协议、UART 控制台、物理观察点、MMIO/IRQ trace；`bx_machine_simple_c` 是五个 virt 平台的模板基类。
4. 内部调试器是非 x86 的主要可观测性手段，当前覆盖：统一寄存器、SSR/系统寄存器及最近访问记录、系统寄存器读/写观察点（含值变化过滤）、trap 过滤（EC/cause/Ecode/trapnum）、条件断点（含命中计数）、物理/虚拟观察点（含命中计数）、页表/TLB、trap 向量与历史、设备寄存器、IRQ trace、反汇编、`info pipeline`、ELF 符号与符号化视图（pc/bt/page/tlb/trace）、`bt`、`step over`、`trace`/`trace-reg`/`trace-mem`、trap/syscall/IRQ 事件断点。
5. LinxISA 调试视图已按 LinxISA v0.58 与 `LinxISA/linux` 的 `ssr.h`、`uapi/asm/ptrace.h`、`entry.S` 对齐：ACR1 SSR 名称、CSTATE/TRAPNO/EVBASE/MMTBASE/MMCONFIG 解码、`pt_regs` 视图、ELPR 实时值、SSR 访问指令名称、最近 SSR 访问记录与 EVBASE 向量名称。
6. 指令元数据覆盖 LoongArch 239、RISC-V 55、ARM64 38、LinxISA 63、x86 3,686 条 catalog；生成表用于自检与反汇编，**执行语义仍由手写后端实现**。
7. 当前核心回归 Linux `pytest` 共收集 319 项：核心回归 **304 passed, 15 skipped**（Windows `test_all.ps1` 核心回归为 299 项）；`--run-linux-boot` 为 309 passed, 10 skipped，`--run-gui-login` 为 314 passed, 5 skipped。五 ISA Linux 登录矩阵（x86-64、RISC-V64、ARM64、LoongArch64、LinxISA）均已纳入自动回归，证据在 `tests/pytest/` 与 `logs/`。ARM64 已实现 LSE 原子指令（LDADD/LDCLR/LDEOR/LDSET/LD{S,U}{MAX,MIN}/SWP/CAS/CASP）并声明 `ID_AA64ISAR0.ATOMICS=2`；标准 systemd 路径仍受 KPTI entry trampoline 高地址 `VBAR_EL1` 页表安装限制（initramfs 以 `kpti=off nokaslr` 规避）。
8. 主要技术债：ISA 子集不完整、少量板级胶水逻辑仍保留在 `virt_*.cc`、解释器单核、LinxISA TCR 扩展页表模式未实现、`bt` 为启发式、gdbstub 仅 x86、外部启动镜像需通过脚本按需拉取准备。
9. 五 ISA 的取指/译码实现路径差异很大：x86 走原生 `icache + fetchDecode32/64 + BxOpcodesTable` 处理器链；RISC-V 是 RVC 展开 + opcode switch；ARM64 是手写位掩码链；LoongArch 是生成式 bucket/mask 表 + `la_op_t` switch；LinxISA 是 2/4/6/8 字节变长 + block/B-side 状态机。完整解码过程与函数调用链见第 13 章。

---

## 1. 文本架构总览

### 1.1 仓库目录架构

```text
MultiISA-bochs/
├─ MulArchBochsEx.sln            25 个 Project 条目：
│                                19 个构建 vcxproj + 5 个调试启动器 + 1 个解决方案文件夹
├─ bochs-3.1/
│  ├─ main.cc / system.h/.cc     进程入口、配置读取、ISA/machine 门面
│  ├─ cpu/
│  │  ├─ isa.h / isa.cc          ISA 策略接口、注册表、统一流水线、调试骨架
│  │  ├─ isa_x86.cc              x86 原生 BX_CPU_C 适配器
│  │  ├─ riscv/riscv.cc          RISC-V64 解释器
│  │  ├─ arm/arm64.cc            ARM64 解释器
│  │  ├─ loongarch/loongarch.cc  LoongArch64 解释器
│  │  ├─ linx/linx.cc            LinxISA 解释器（当前最大自定义后端）
│  │  ├─ decoder/ avx/ ...       上游 x86 译码/AVX/FPU
│  │  └─ softfloat3e/            上游软浮点
│  ├─ machine/
│  │  ├─ machine.h/.cc           machine 策略接口、注册表、物理观察点、IRQ trace
│  │  ├─ machine_simple.h/.cc    virt 平台模板基类、UART、固件、控制台
│  │  ├─ machine_pc.*            x86 PC machine
│  │  ├─ device.h/.cc            通用设备接口（bx_device_c 等）与 bx_device_bus_c
│  │  ├─ virt_devices.h/.cc      PLIC/CLINT/goldfish RTC/virtio-mmio RNG
│  │  ├─ arm_devices.h/.cc       GICv2/PL011
│  │  ├─ virtio_mmio.h/.cc       virtio-mmio block
│  │  ├─ capability.h            machine 能力查询接口
│  │  ├─ state.h / snapshot.*    状态访问与架构快照
│  │  ├─ virt_riscv/             板级胶水 + 16550/FDT
│  │  ├─ virt_arm/               PSCI/timer/板级胶水
│  │  ├─ virt_loong*/            LoongArch 自检/Linux
│  │  └─ virt_linx/              UART/ACRC syscall
│  ├─ bx_debug/
│  │  ├─ bx_parser.y / bx_lexer.l / 生成的 .cc/.c
│  │  ├─ dbg_main.cc             命令实现与非 x86 桥接
│  │  ├─ symbols.cc              Bochs 文本符号 + ELF .symtab
│  │  └─ linux.cc                info linux 分派
│  ├─ iodev/ memory/ gui/ fpu/   上游 Bochs 设备、内存、GUI、FPU
│  ├─ test-debian/               五 ISA bochsrc、调试配置、测试负载
│  └─ vs2019/                    构建工程 + debug_*.vcxproj
├─ boot.fs/                      外部客户机镜像与内核（Git 忽略，由 prepare_boot_images.sh 准备）
├─ tools/                        运行/登录/测试脚本，tools/isa_desc 指令元数据
├─ docs/                         架构、对比、流水线、调试、源码分析
├─ tests/                        测试输出/结果/截图（Git 忽略）
├─ logs/                         运行日志/transcript（Git 忽略）
├─ test_all.ps1                  五 ISA 回归入口
└─ .gitignore / .gitattributes   版本控制边界与行尾策略
```

### 1.2 运行时分层架构

```text
+------------------------------------------------------------------+
| 用户入口                                                         |
|   VS2022 F5 / bochs.exe -f bochsrc / test_all.ps1 / tools/*.ps1  |
+------------------------------------------------------------------+
| 进程与配置层                                                     |
|   main.cc: 解析命令行 -> 读 bochsrc -> 选择 display -> 初始化     |
|   system.h/.cc: bx_system_c 统一持有 ISA + machine + memory      |
+-------------------------------+----------------------------------+
| ISA 策略层                     | Machine 策略层                    |
|   bx_isa_c                    |   bx_machine_c                    |
|    ├─ bx_isa_x86_c            |    ├─ bx_machine_pc_c            |
|    └─ bx_isa_interpreter_c    |    └─ bx_machine_simple_c        |
|        └─ bx_isa_templ_c<T>   |        ├─ virt_riscv              |
|            ├─ riscv           |        ├─ virt_arm                |
|            ├─ arm64           |        ├─ virt_loong / linux      |
|            ├─ loongarch       |        └─ virt_linx               |
|            └─ linx            |                                   |
+-------------------------------+----------------------------------+
| 平台资源层                                                       |
|   memory/BX_MEM_C | iodev 设备 | gui 后端 | bios/VGABIOS | FDT    |
+------------------------------------------------------------------+
```

### 1.3 模块依赖方向

```text
main.cc / system.cc
   ├─> config / bochsrc
   ├─> cpu/isa.h  (bx_isa_init / bx_isa_registry)
   ├─> machine/machine.h (bx_machine_init / registry)
   └─> memory / gui / iodev

cpu/isa.cc
   ├─> cpu/isa.h
   ├─> machine/machine.h
   └─> bx_debug/debug.h        (仅 BX_DEBUGGER)

cpu/linx/linx.cc
   ├─> cpu/isa.h
   ├─> machine/machine.h
   ├─> pc_system.h
   └─> bx_debug/debug.h

machine/machine_simple.cc
   ├─> machine/machine.h
   ├─> memory / gui / iodev
   └─> 各 virt 子类的虚函数

bx_debug/dbg_main.cc
   ├─> cpu/isa.h  (bx_isa 钩子)
   ├─> machine/machine.h
   ├─> bx_parser / bx_lexer
   └─> symbols.cc / linux.cc

tools/isa_desc
   └─> 生成 <isa>_decode.inc / _disasm.inc / _tests.json
        └─> 被 cpu/<isa> 源文件 #include
```

### 1.4 三条核心数据流

```text
A. 启动流
bochsrc -> bx_system_c::init(arch,machine)
        -> bx_isa_registry.create(arch)
        -> bx_machine_registry.create(machine)
        -> memory init -> machine.load_firmware
        -> isa.init/sanity_checks/register_state
        -> machine.init/register_state
        -> pc_system.Reset -> isa.run

B. 指令流（快速路径）
isa.run -> step_backend
        -> fetch/decode/execute (手写解释器)
        -> translate -> machine.read_phys/write_phys

C. 调试流
debugger line -> bison/flex
              -> dbg_main handler
              -> bx_isa 钩子 / bx_machine 钩子
              -> dbg_printf / 设备 dump / 断点表修改
```

---

## 2. 代码规模与关键文件

### 2.1 关键文件行数（当前工作树）

| 文件 | 行数 | 作用 |
|---|---:|---|
| `cpu/isa.h` | 482 | ISA 接口、注册表、流水线记录、解释器/CRTP、调试钩子 |
| `cpu/isa.cc` | 605 | 虚拟读写、fetch/decode、pipeline、断点/事件/跟踪循环 |
| `cpu/isa_x86.cc` | 356 | x86 原生适配器 |
| `cpu/riscv/riscv.cc` | 2,711 | RV64 解释器 |
| `cpu/arm/arm64.cc` | 5,464 | AArch64 解释器 |
| `cpu/loongarch/loongarch.cc` | 2,616 | LoongArch64 解释器 |
| `cpu/linx/linx.cc` | 5,633 | LinxISA 解释器（最大自定义后端） |
| `machine/machine.h` | 292 | machine 策略接口、物理观察点、MMIO/IRQ trace |
| `machine/machine.cc` | 228 | machine 注册表与选择 |
| `machine/machine_simple.h` | 250 | virt 平台模板基类 |
| `machine/machine_simple.cc` | 953 | 固件/DTB/UART/控制台/日志 |
| `machine/device.h` | 165 | 通用设备接口与 `bx_device_bus_c` |
| `machine/device.cc` | 217 | 设备总线实现 |
| `machine/virt_devices.h` | 172 | RISC-V virt 设备接口 |
| `machine/virt_devices.cc` | 791 | PLIC/CLINT/RTC/virtio-mmio RNG |
| `machine/arm_devices.h` | 127 | ARM virt 设备接口 |
| `machine/arm_devices.cc` | 621 | GICv2/PL011 |
| `machine/virtio_mmio.h` | 113 | virtio-mmio block 接口 |
| `machine/virtio_mmio.cc` | 413 | virtio-mmio block 实现 |
| `machine/snapshot.h` | 47 | 快照接口 |
| `machine/snapshot.cc` | 335 | 架构态与内存快照实现 |
| `machine/virt_riscv/` | 734 | RISC-V virt 平台 |
| `machine/virt_arm/` | 680 | ARM64 virt 平台 |
| `machine/virt_loong/` | 124 | LoongArch 自检平台 |
| `machine/virt_loong_linux/` | 99 | LoongArch Linux 平台 |
| `machine/virt_linx/` | 1,138 | LinxISA virt 平台 |
| `bx_debug/dbg_main.cc` | 5,794 | 调试器命令实现与非 x86 桥接 |
| `bx_debug/symbols.cc` | 628 | 文本符号 + ELF `.symtab` 加载 |
| `bx_debug/linux.cc` | 102 | `info linux` 分派 |
| `main.cc` | 1,481 | 进程入口与初始化 |
| `system.h` | 77 | ISA/machine/memory 门面 |
| `test_all.ps1` | 950 | 五 ISA 全量回归 |

### 2.2 模块规模

```text
cpu/          572 files  ~234,443 行（含上游 x86 译码/AVX/FPU）
machine/       22 files    ~7,810 行
bx_debug/      13 files   ~18,281 行
iodev/        245 files  ~143,244 行
gui/           99 files   ~58,543 行
memory/         5 files    ~2,471 行
```

其中五 ISA 抽象 + 四个解释器 + x86 适配器的自定义核心约 **1.8 万行**（17,867 行）；其余主要是上游 Bochs 设备、GUI、x86 译码与软浮点。

---

## 3. 构建与工程拓扑

### 3.1 解决方案

```text
MulArchBochsEx.sln
├─ 构建工程（19）
│  ├─ bochs / bx_debug / cpu / fpu / gui / memory / avx / softfloat3e
│  ├─ iodev / iodev_network / iodev_sound / iodev_usb / iodev_hdimage
│  ├─ iodev_display / bximage / bxhub / niclist / stubs / cpudb
├─ Debug Launchers（5 个 Utility 工程）
│  ├─ debug_x86        -> bochsrc.debug.x86
│  ├─ debug_riscv      -> bochsrc.debug.riscv
│  ├─ debug_arm64      -> bochsrc.debug.arm64
│  ├─ debug_loongarch  -> bochsrc.debug.loongarch
│  └─ debug_linx       -> bochsrc.debug.linx
└─ 解决方案文件夹 "Debug Launchers"
```

### 3.2 构建配置

- MSVC v143 / VS2022，x64。
- Debug 输出：`bochs-3.1/obj-debug/bochs.exe`。
- Release 输出：`bochs-3.1/obj-release/bochs.exe`。
- 启动器不参与编译，F5 前会先构建 `bochs`；工作目录统一为仓库根。
- 关键开关：`BX_SUPPORT_X86_64=1`、`BX_SUPPORT_GEN_INSN_TABLES=1`。
- `bochsrc.debug.*`：5 个配置均为内置自检 + `nogui`；完整 Linx Linux 启动使用 `bochsrc.linx-linux-login`。

---

## 4. 启动与初始化时序

`main.cc` 的核心顺序（`main.cc:987`、`:1040-1080`）：

```text
[1] 解析命令行 / 定位 bochsrc
      |
[2] load_and_init_display_lib()
      |
[3] bx_system.init(arch, machine)          main.cc:1048-1052
      |-- bx_isa_init()       -> 选择 ISA 后端
      |-- bx_machine_init()   -> 选择 machine
      |
[4] bx_init_hardware()                      main.cc:1056
      |
[5] BX_MEM(0)->init_memory()
      |
[6] machine->load_firmware()
      |
[7] isa->init() / sanity_checks() / register_state()
      |
[8] machine->init()
      |-- RAM 别名、UART、固件、DTB、display、日志
      |
[9] machine->register_state()
      |
[10] bx_pc_system.Reset(HARDWARE)
      |
[11] isa->run()                             main.cc:1080
```

`bx_system_c`（`system.h:26-48`）是门面，避免在调用点散落 `bx_isa` / `bx_machine` / `BX_MEM` 全局对象。

状态机：

```text
RESET
  -> CONFIG_READ
  -> ISA/MACHINE_CREATE
  -> HARDWARE_INIT
  -> FIRMWARE_LOAD
  -> RESET_VECTOR
  -> RUN
       -> (debugger breakpoint/watch/event) -> STOP -> RUN
       -> guest halt -> EXIT
```

---

## 5. ISA 抽象层

### 5.1 角色与继承关系

```text
bx_isa_c                                  cpu/isa.h:149
│  策略接口：生命周期 / 执行 / 调试 / 统一流水线
├─ bx_isa_x86_c                           cpu/isa_x86.cc
│    适配器：bridge 到原生 BX_CPU_C
└─ bx_isa_interpreter_c                   cpu/isa.h:367
     │  模板方法：run / 单步 / 断点 / 观察点 / 事件 / 跟踪
     └─ bx_isa_templ_c<Traits>            cpu/isa.h:454
          │  CRTP：绑定 Traits 的 reset/step/translate/get_ip
          ├─ bx_isa_riscv_c
          ├─ bx_isa_arm64_c
          ├─ bx_isa_loongarch_c
          └─ bx_isa_linx_c
```

### 5.2 接口分组

`bx_isa_c` 的职责按调用方分组：

```text
生命周期
  reset / init / sanity_checks / register_state / after_restore_state
  configure / shutdown / print_configuration

执行
  run / run_trace / request_stop / cpu_count

调试器基础
  get_ip / num_regs / reg_name / get_reg / set_reg
  translate / dump_state
  dbg_get_named_reg / dbg_set_named_reg         // 非 GPR 状态（SSR/pt_regs 别名）

统一流水线
  read_virtual / write_virtual
  fetch_insn / decode_insn / pipeline_step
  dbg_last_insn / pipeline_supported

调试器扩展
  dbg_walk_page / dbg_walk_tlb / dbg_dump_tlb_all
  dbg_dump_sysregs / dbg_dump_linux / dbg_dump_trap_table
  dbg_disasm / dbg_dump_fpu
  dbg_last_mem_access                           // trace-mem
  dbg_last_sysreg_access                        // trace-reg sysreg delta
  dbg_run_until_event / dbg_step_n / dbg_step_over
  dbg_take_event_stop                           // trap/syscall/IRQ 事件断点
```

注册表别名（`cpu/isa.cc:209-223`）：

```text
x86 / x86_64
riscv64 / riscv
arm64 / aarch64
loongarch64 / la64
linxisa / linx / lx64
```

### 5.3 统一指令记录

`bx_decoded_insn_c`（`isa.h:90-119`）：

```text
pc            指令虚拟地址
bytes[16]     原始取指窗口
bytes_len     实际取到的字节数
length        译码长度
opcode_id     生成表/手写译码 id
encoding      小端编码容器（最多 8 字节）
flags         VALID / BRANCH / CALL / RET / MEM
target        分支/调用目标（best effort）
text[160]     内置反汇编
mnemonic[32]  助记符
```

### 5.4 统一流水线

```text
快速路径（正常运行）
  bx_isa_interpreter_c::run()                 isa.cc:460
    loop:
      step_backend()                          // 各后端手写语义
      every 0x8000 insn: machine->gui_poll()

调试路径（单步/反汇编/info pipeline/trace）
  pipeline_step()                             isa.cc:439
    -> capture_insn()                         isa.cc:365
         -> fetch_insn()                      isa.cc:345
         -> decode_insn()                     isa.cc:376
              -> dbg_disasm()
              -> decode_opcode_id()
              -> flags/mnemonic 分类
    -> step_backend()
    -> last_insn 记录
```

`read_virtual/write_virtual`（`isa.cc:309-343`）按 4K 页拆分：`translate()` 得到物理地址，再调用 `machine->read_phys/write_phys`；x86 适配器改为桥接原生 `bx_dbg_read_linear` 路径。

### 5.5 调试控制流

```text
c / cont
  -> dbg_run_until_event()                    isa.cc:526
       loop:
         pc = get_ip()
         if breakpoint_match()       -> stop "breakpoint"
         if dbg_take_event_stop()    -> stop "trap"/"syscall"/"interrupt"
         step() / trace pipeline
         if dbg_watch_pending()      -> stop "watchpoint"
         if must_stop()              -> stop "halted"/"stop requested"

s / step N
  -> dbg_step_n()                             isa.cc:577
       loop:
         pipeline_step(NULL)
         trace if enabled
         event stop?
         watchpoint?
         halted?

p / n / next
  -> 解码当前指令
     if BX_INSN_CALL:
        dbg_step_over(pc + length)            isa.cc:599
          -> 运行到顺序返回 PC
     else:
        dbg_step_n(1)

trace on
  -> dbg_trace_insn()                         isa.cc:90
       指令行 + 调用/分支目标 + symbol+offset（已 ldsym 时）
       trace-reg: 比较寄存器快照，只打印变化
       trace-reg: dbg_last_sysreg_access() 输出本指令的 sysreg/CSR/SSR 访问
       trace-mem: dbg_last_mem_access() 输出 R/W/VA/size/data + 地址符号
```

---

## 6. 五 ISA 后端

### 6.1 总览

| 维度 | x86-64 | RISC-V64 | ARM64 | LoongArch64 | LinxISA |
|---|---|---|---|---|---|
| 实现方式 | 原生 `BX_CPU_C` 适配器 | 解释器 | 解释器 | 解释器 | 解释器 |
| 文件/行数 | `isa_x86.cc` 356 | `riscv.cc` 2,711 | `arm64.cc` 5,464 | `loongarch.cc` 2,616 | `linx.cc` 5,633 |
| 编码 | 变长 x86 | 32 位 + 压缩子集 | 固定 32 位 | 固定 32 位 | 16/32/48/64 位变长 |
| MMU | 原生分页/段 | Sv39/Sv48/Sv57 | TTBR0/TTBR1 四级 | DMW + CSR 页表 | 自定义页表 |
| TLB | 原生 TLB | 256 项 | 512 项 | 64 项 | 8,192 项 |
| 中断/平台 | PIC/IOAPIC/LAPIC | PLIC/CLINT | GICv2/GTimer/PSCI | CPU interrupt/定时器 | EVBASE/IPENDING/定时器 |
| 调试器 | 原生 x86 命令 + 统一钩子 | 统一钩子 + CSR/pt_regs | 统一钩子 + sysreg/FP/pt_regs | 统一钩子 + CSR/pt_regs | 统一钩子 + 官方 SSR/pt_regs |
| 主要限制 | gdbstub 仅 x86 | journald/networkd 规避 | systemd sandboxing 冻结 | 用户态需 LSX/LASX | TCR 扩展页表未实现、timer IRQ opt-in |

### 6.2 x86-64：Adapter

`cpu/isa_x86.cc` 把统一接口映射到原生路径：

```text
translate        -> dbg_xlate_linear2phy
read/write_virtual -> bx_dbg_read_linear / 原生写内存
dbg_disasm       -> bx_dbg_disasm_wrapper
run/reset/register_state -> BX_CPU_C 生命周期
```

x86 保留原生 `page/tlb/idt` 等命令；非 x86 下由 `bx_debug` 执行命令拦截检查并提示 `only available for the x86 backend`。

### 6.3 RISC-V64

- RV64I/M/A/Zicsr 子集；S 态 CSR（`mstatus/mtvec/mepc/mcause/mtval` 等）。
- Sv39/Sv48/Sv57 页表 walk；256 项直接映射 TLB。
- 通用平台设备（PLIC/CLINT/goldfish RTC）由 `machine/virt_devices.*` 提供，virtio-mmio block 由 `machine/virtio_mmio.*` 提供，`virt_riscv` 负责 16550、FDT 等板级胶水逻辑。
- Linux 登录：`run_riscv_gui.ps1 -AutoExit` 已验证 `root@bochs` 与命令执行。
- 调试增强（当前版本）：
  - `$mstatus/$mtvec/$mepc/$mcause/$mtval/$satp/$stvec/$sepc/$scause/$stval` 等 CSR 命名读写；写 `satp` 自动刷 TLB
  - `flags` 别名映射到 `mstatus`；`info flags` 解码 MIE/MPIE/MPP/MPRV/SIE/SPIE/SPP/SUM/MXR
  - `info linux` 输出 RV64 `pt_regs`、sstatus/mstatus、最近 trap 与 ECALL 参数
  - `trace-mem` 通过 `dbg_last_mem_access()` 输出 load/store（排除取指）
  - `set $trapstop/$syscallstop/$irqstop = 1` 事件断点（异常 / ECALL / 中断）
  - `info ivt` 对 mtvec 向量逐项反汇编
  - `sreg` 追加 `last CSR`（最近 guest csrrw/csrrs/csrrc 的 R/W、CSR 名称/地址、值、PC）
  - `info ivt` 追加最近 8 次 trap（cause 名称、tval、epc）
  - `$f0..$f31` 命名读写 FP 寄存器（`fpu` 视图同源）
  - `set $sysregwatch = <CSR 地址>` + `$sysregwatchmode`（bit0=W、bit1=R、bit2=仅值变化）：guest 读/写匹配 CSR 时事件停止
  - `set $trapfilter = <cause>`：`$trapstop` 只对匹配 cause 的 trap 停止
  - `jal/jalr/c.jal/c.jalr` 纳入 step-over 调用分类

### 6.4 ARM64

- A64 子集解释器；EL0/EL1、TTBR0/TTBR1、TCR/MAIR/SCTLR、VBAR/ESR/FAR/ELR。
- 512 项直接映射 TLB；四级页表 walk；`take_exception()` 处理 SVC/IRQ/FIQ/SError/abort。
- 通用设备由 `machine/arm_devices.*`（GICv2、PL011）与 `machine/virtio_mmio.*`（virtio-blk）提供，`virt_arm` 负责 PSCI over SMC、generic timer 等板级胶水。
- PL011 RX 已接通：`machine_simple` 的键 FIFO 通过 `uart_rx_notify()` 通知 PL011；DR/FR/MIS/RIS 与 IRQ 均反映 RX 状态。
- 调试增强（当前版本）：
  - `$sctlr_el1/$tcr_el1/$ttbr0_el1/$ttbr1_el1/$vbar_el1/$esr_el1/$far_el1/$elr_el1/$spsr_el1/$amair_el1/$cntfrq_el0/$cntpct_el0/$cntvct_el0/$cntp_ctl/$cntp_cval/$cntv_ctl/$cntv_cval/$midr_el1/$mpidr_el1/$ctr_el0/$id_aa64*` 等系统寄存器命名读写；写 MMU 寄存器自动刷 TLB
  - `$d0/$s1/$h2/$b3/$q4` FP/SIMD 寄存器与 `$fpcr/$fpsr` 控制寄存器读写（`fpu` 视图同源）
  - `x29/fp`、`x30/lr`、`sp`、`sp_el0/1`、`pstate/flags`、`daif` 别名，支持 `bt/print-stack` 的寄存器查找
  - `info flags` 解码 PSTATE（N/Z/C/V、D/A/I/F、EL、SPSel）；`sreg/info cpu` 追加 AMAIR、FPCR/FPSR、MIDR/MPIDR/CTR/CurrentEL
  - `info linux` 输出 AArch64 `pt_regs`、DAIF、TPIDR_EL0/EL1、ContextIDR、最近异常与 SVC 参数
  - `trace-mem` 通过 `dbg_last_mem_access()` 输出 load/store
  - `set $trapstop/$syscallstop/$irqstop = 1` 事件断点（同步异常 / SVC64 / IRQ）
  - `info ivt` 对 VBAR 向量逐项反汇编，并回放最近 8 次异常（type/from_el/ESR EC/FAR/ELR/vector offset）
  - `sreg` 追加 `last sysreg`（最近 guest mrs/msr 的 R/W、寄存器名、值、PC）
  - `bt/where` 按 AArch64 frame record 展开（`[fp]`=saved x29、`[fp+8]`=saved x30），带循环/范围保护
  - `r`/`info pipeline`/`bt`/`page`/`tlb`/`trace`/`trace-mem` 在加载 ELF 符号后显示 `symbol+offset`
  - `set $sysregwatch = <packed SYSKEY>` + `$sysregwatchmode`（bit0=W、bit1=R、bit2=仅值变化）：guest 读/写匹配 sysreg 时事件停止
  - `set $trapfilter = <ESR EC>`：`$trapstop` 只对匹配 EC 的同步异常停止
  - `u` 反汇编覆盖 mrs/msr（含系统寄存器名与 S3_0_Cx_Cx_x 回退）、eret、brk/hlt、daifset/daifclr/spsel、hint/BTI、dsb/dmb/isb/sb/clrex、movn/mov、add/sub/logical shifted、madd/msub/mul、lsl/lsr/asr、csel/csinc/csinv/csneg（含 cset/csetm 别名）、LSE 原子（ldadd/ldclr/ldeor/ldset/ldsmax/ldsmin/ldumax/ldumin/swp/cas/casp 及 b/h 与 A/L/AL 变体）、ldr literal、LDR/STR pre/post-index 与 register-offset
- LSE 原子：LDADD/LDCLR/LDEOR/LDSET/LD{S,U}{MAX,MIN}/SWP/CAS/CASP 及其 acquire/release 编码全部执行；`ID_AA64ISAR0.ATOMICS=2`，内置自检先做 64 位 LDADD→SWP→CAS 链并输出 `LSE=Y`，Linux 登录流程在启用 LSE 的内核路径下复验通过。
- 已知限制：完整 Debian rootfs/systemd 受 KPTI entry trampoline 高地址 `VBAR_EL1`（如 `0xffffffff_ff5f5800`）映射限制；登录测试使用 initramfs + `kpti=off nokaslr` 替代路径。

### 6.5 LoongArch64

- LA64 解释器；CSR 覆盖 CRMD/PRMD/EUEN/ECFG/ESTAT/ERA/BADV/EENTRY、TLBIDX/TLBEHI/TLBELO0/1、ASID/PGDL/PGDH、DMW0-3、定时器/性能计数器。
- 译码表 `generated/la_decode.inc`：239 条/20 桶；64 项 TLB；DMW 窗口在 `normalize_addr()` 剥离。
- 平台：`virt_loong`（自检）、`virt_loong_linux`（内置 DTB/initramfs）。
- Linux 登录：`run_la64_gui.ps1 -AutoExit` 验证 root/bochs。
- 调试增强（当前版本）：
  - `$crmd/$prmd/$euen/$ecfg/$estat/$era/$badv/$badi/$eentry/$tlbidx/$tlbehi/$tlbelo0/1/$asid/$pgdl/$pgdh/$dmw0..3/$tcfg/$tval/$cntc/$ks0..8` 等 CSR 命名读写
  - `flags` 别名映射到 `CRMD`；`info flags` 解码 PLV/IE/DA/PG/DATF/DATM；`sreg` 追加 CRMD/PRMD/ECFG/ESTAT/DMW/定时器解码
  - `info linux` 输出 LA64 `pt_regs`、CRMD/PRMD/ESTAT、最近异常与 `syscall` 参数（a7=r11、a0-a5=r4-r9）
  - `trace-mem` 通过 `dbg_last_mem_access()` 输出 load/store（排除取指）
  - `set $trapstop/$syscallstop/$irqstop = 1` 事件断点（异常 / SYS=11 / 定时器或外部中断）
  - `info ivt` 按 ESTAT.Ecode 名称逐项反汇编 EENTRY 向量（INT/TLBL/.../SYS/BRK/INE）
  - `sreg` 追加 `last CSR`（最近 guest csrrd/csrwr/csrxchg 的 R/W、CSR 名称/编号、值、PC）
  - `info ivt` 追加最近 8 次异常（Ecode 名称、BADV、ERA）
  - `$f0..$f31/$v0..$v31` 命名读写 FP/LSX 寄存器（`fpu` 视图同源）
  - `set $sysregwatch = <CSR 编号>` + `$sysregwatchmode`（bit0=W、bit1=R、bit2=仅值变化）：guest 读/写匹配 CSR 时事件停止
  - `set $trapfilter = <ESTAT.Ecode>`：`$trapstop` 只对匹配 Ecode 的异常停止
  - `jirl r1/ra` 纳入 step-over 调用分类，条件分支纳入 branch 分类

### 6.6 LinxISA

#### 寄存器模型

```text
x[0]      zero
x[1]      sp
x[2..9]   a0..a7
x[10]     ra
x[11..19] s0..s8        // s0 = frame pointer
x[20..23] x0..x3
x[24..27] T-hand queue t1..t4
x[28..31] U-hand queue u1..u4
pc / flags / btarget
```

#### 官方 SSR 布局（ACR1，低 12 位索引）

| 名称 | 低12位 | 说明 |
|---|---:|---|
| TP / GP | 0x000 / 0x001 | thread/global pointer |
| TIME / CYCLE | 0x010 / 0x011 | 虚拟时钟/指令计数 |
| CSTATE | 0x020 | ACR/I/E/BI/P |
| ECSTATE | 0xF00 | 异常保存的 CSTATE |
| EVBASE | 0xF01 | trap 向量基址 |
| TRAPNO | 0xF02 | E/ARGV/cause/trapnum |
| TRAPARG0 | 0xF03 | trap 参数 |
| ETEMP / ETEMP0(FUTO) | 0xF05 / 0xF06 | 异常临时/用户 TLS |
| ECONFIG / IPENDING | 0xF07 / 0xF08 | 中断控制/挂起 |
| TOPEI / EOIEI | 0xF09 / 0xF0A | 顶部中断/EOI |
| EBPC / EBARG / ETPC / EBPCN | 0xF0B..0xF0E | 异常 BARG 快照 |
| MMTBASE / MMCONFIG | 0xF10 / 0xF11 | 页表基址/配置 |
| TCR | 0xF12 | 模拟器 legacy 选择器 |
| TIMER_TIME / TIMER_TIMECMP | 0xF20 / 0xF21 | 定时器 |
| XBINFO / ACR_PARAM | 0xF30 / 0xF31 | XB/ACR 参数 |

- `ELPR0..7` 展示实时 `t1..t4/u1..u4`。
- `CSTATE`：ACR[3:0]、`I=0x10`、`E=0x20`、`BI=0x40`、`P=0x200`。
- `TRAPNO`：`E` bit63（1=异常，0=中断）、`ARGV` bit62、`cause[47:24]`、`trapnum[5:0]`。
- `MMCONFIG`：enable bit63、mode[1:0]、Q bit7；VA bits 39/48/57（Q=0）或 36/44/52（Q=1）。
- `IPENDING`：external bit0、timer bit1、software bit2。

#### 异常与 ACRC

```text
同步异常
  -> deliver_trap(trapnum, argv, arg0, tpc, tpc_next, is_trap, bi)  linx.cc:1881
     -> 记录 trap 历史（TRAPNO/CSTATE/pc/tpc/arg0）
     -> 设置 EVBASE/EBPC/EBARG/ETPC/EBPCN/ECSTATE/TRAPNO
     -> 切换 ACR/TP/ETEMP/CSTATE
     -> pc = EVBASE

异步中断
  -> deliver_irq()                             linx.cc:1612
     -> IPENDING 最低位 -> TRAPNO=ARGV|44 (E=0)
     -> 保存 resume bpc/tpc、队列
     -> pc = EVBASE

ACRC syscall
  -> 有 EVBASE: deliver_trap(trapnum=16, cause=req)
  -> 无 EVBASE: do_syscall() 固件直通             linx.cc:2962
     x9=nr, x2..x7=args, x2=ret
```

#### 调试器视图

- `sreg`：官方 SSR 名称 + CSTATE/TRAPNO/EVBASE/MMT*/IPENDING/ECONFIG 解码 + ELPR；
  追加 `last SSR`（最近 guest `ssrget/ssrset/ssrswap` 的 R/W、名称/索引、值、PC）
- `set $CSTATE/$MMTBASE/$EVBASE/...`：写 SSR，MMT*/CSTATE 写入刷 TLB。
- `$tpc/$bpc/$bpcn/$brtype/$brtarget/$lra/$flag`：`pt_regs` 风格别名。
- `info linux`：ACRC syscall 状态 + 官方 `pt_regs` 布局 + 解码后的
  `last trap`（exception/interrupt、trapnum/名称、cause/argv/arg0）。
- `info ivt`：EVBASE 64 个向量槽位按 trapnum 名称标注反汇编，
  并列出最近 8 次异常/中断。
- `u`：SSR 访问指令附带官方名称（`ssrget/ssrset/ssrswap`、
  `hl.ssrget/hl.ssrset`、`c.ssrget`），同时保留原始索引。
- `bt/print-stack/where`：`sp/ra/s0` 帧链 + 栈扫描。
- `p/n/next`：识别 `bstart.call/bstart.icall/start.icall`。
- `trace-reg/trace-mem`：寄存器差异 / 访存明细。
- `set $trapstop/$syscallstop/$irqstop`：事件断点。
- `set $sysregwatch = <SSR 低12位>` + `$sysregwatchmode`（bit0=W、bit1=R、bit2=仅值变化）：guest 读/写匹配 SSR 时事件停止。
- `set $trapfilter = <trapnum>`：`$trapstop` 只对匹配 trapnum 的 trap 停止。

---

## 7. machine / 平台层

### 7.1 类层次（文本）

```text
bx_machine_c                                  machine/machine.h:55
├─ bx_machine_pc_c                            x86 PC machine
└─ bx_machine_simple_c                        machine_simple.h
   ├─ bx_machine_virt_riscv_c
   ├─ bx_machine_virt_arm_c
   ├─ bx_machine_virt_loong_c
   ├─ bx_machine_virt_loong_linux_c
   └─ bx_machine_virt_linx_c
```

注册表（`machine/machine.cc:167-188`）：

```text
pc / i440fx
virt_riscv / riscv64
virt_arm / arm64
virt_loong / loongarch64
virt_loong_linux / la64_linux
virt_linx / linxisa / linx
```

### 7.2 `bx_machine_simple_c` 初始化

`machine_simple.cc:38` 的 `init()`：

```text
记录 RAM 大小/入口/DTB/initrd/cmdline
  -> load_external_firmware()
  -> load_external_initrd()
  -> generate_dtb()
  -> bootargs 复制到 RAM+0x1000
  -> init_display()
       -> GUI 窗口 或 文本控制台
       -> 打开 logs/bochs-console-<machine>.log
```

其他关键点：

- `reset()` 重新安装内置固件（外部固件保留）。
- `write_ram/zero_ram` 绕过 x86 A20 掩码。
- `load_raw/load_elf` 支持 raw / ELF64。
- 16550 UART：`uart_rx_push()` 接收主机键，`uart_read()` 弹出 RX FIFO；TX 同步写 stdout/console log。
- `console_output()`（`machine_simple.cc:491/607`）镜像到 `logs/bochs-console-<machine>.log`，必要时创建 `logs/`。

### 7.3 virt 平台设备

| 机器 | 设备 |
|---|---|
| `virt_riscv` | PLIC、CLINT、16550、virtio-mmio blk、goldfish RTC、FDT |
| `virt_arm` | GICv2 distributor/CPU interface、PL011、virtio-mmio blk、PSCI、ARM generic timer |
| `virt_linx` | UART、virtio-mmio blk、Linx 中断/定时器、ACRC syscall |
| `virt_loong` | 自检固件、UART、简单内存映射 |
| `virt_loong_linux` | 内置 DTB/initramfs、UART、bootargs |

通用平台设备（PLIC/CLINT/goldfish RTC、GICv2/PL011、virtio-mmio block）已通过 `bx_device_bus_c`（`machine/device.*`、`virt_devices.*`、`arm_devices.*`、`virtio_mmio.*`）抽离为独立可复用设备类，仅少量板级胶水逻辑（16550、FDT、PSCI、timer、中断路由等）保留在 `machine_virt_*.cc`；这些设备不是 `iodev/` 中的上游 Bochs 设备。

### 7.4 观察点、MMIO 与 IRQ trace

- 物理观察点：`bx_machine_c::debug_watch_*`（`machine.h:85-107`），要求非 x86 访存走 `read_phys/write_phys`；每个条目带 `hits` 命中计数。
- 虚拟观察点：`bx_isa_c::dbg_va_watch_*`，挂在各 ISA load/store/fetch；`hits` 同样计入 `vwatch` 列表。
- MMIO trace ring：64 项，记录地址/长度/读写/值。
- IRQ trace ring：64 项 level/ack/eoi，`info device irq` 回放。
- 设备 dump：`debug_dump_device(name, ...)`，由各 virt 机器实现。

---

## 8. 内部调试器

### 8.1 前端与命令分派

```text
debugger line
  -> bxlex / bxparse                     bx_parser.y / bx_lexer.l
  -> bx_dbg_interpret_line()
  -> command handler (dbg_main.cc)
       ├─ x86 原生命令 -> BX_CPU_C
       └─ 非 x86 命令 -> bx_isa / bx_machine 钩子
  -> dbg_printf / 设备 dump / 修改断点表
```

- `bx_parser.cc/.h`、`bx_lexer.c` 是生成文件；修改语法后必须运行 `regen_debug_parser.sh`，并保留两处后处理（`#endif`、`extern "C" bxlval`）。
- `bx_dbg_print_help()`（`dbg_main.cc:4898`）在非 x86 下追加后端专用帮助。

### 8.2 非 x86 命令桥接

| 命令 | 实现路径 |
|---|---|
| `r/regs`、`set $reg` | `bx_isa_c::get_reg/set_reg` + 别名表 |
| `sreg`、`info cpu`、`info flags` | `dbg_dump_sysregs`；`flags`/`CSTATE` 解码 |
| `set $CSTATE/$MMTBASE/$EVBASE` | `dbg_set_named_reg`（LinxISA 写 SSR 并刷 TLB） |
| `$tpc/$bpc/$bpcn/$brtype/$brtarget/$lra/$flag` | `dbg_get/set_named_reg` 特例 |
| `bt/print-stack/where` | 通用 `sp/ra/fp` + `read_virtual` 栈扫描 |
| `x/xp`、`setpmem/loadmem/writemem` | `read_virtual/read_phys` + machine 物理访问 |
| `lb/pbreak` + `if "$pc == ..."` | `bx_guard.iaddr` + `dbg_breakpoint_match()` |
| `watch/vwatch` | machine 物理观察点 / `dbg_va_watch_*`（列表含 hits） |
| `page/tlb`、`info tlb` | `dbg_walk_page/dbg_walk_tlb/dbg_dump_tlb_all` |
| `info cpu/ivt` | `dbg_dump_sysregs/dbg_dump_trap_table`（SSR 解码、向量反汇编、trap 历史） |
| `info linux` | `dbg_dump_linux`（LinxISA ACRC / ARM64 AArch64 / RISC-V RV64 `pt_regs`） |
| `fpu` | `dbg_dump_fpu`（ARM64/RISC-V/LoongArch 有视图） |
| `u` | `dbg_disasm`，未知编码回退 `.byte/.word` |
| `s N` | `pipeline_step` + `decoded:` 轨迹 |
| `p/n/next` | 解码 CALL；`BX_INSN_CALL` 运行到顺序返回 PC |
| `trace on/off` | `bx_dbg_isa_trace` + `pipeline_step` |
| `trace-reg on/off` | 寄存器快照差异 + 本指令 sysreg 访问 |
| `trace-mem on/off` | `dbg_last_mem_access` |
| `set $trapstop/$syscallstop/$irqstop` | `dbg_take_event_stop` 事件断点 |
| `ldsym` | ELF32/64 `.symtab` 或 Bochs 文本符号 |
| `info pipeline` | `dbg_last_insn` + ISA/PC/fetch/decode/opcode/flags/bytes/text |
| `info device ...` | `debug_dump_device` / `debug_mmio_*` / `debug_irq_*` |
| `crc` | machine 物理内存 CRC |

仍为 x86 专用：`info gdt/ldt/tss`、`creg/dreg`、`take/query`、`modebp/vmexitbp`。x86 原生虚拟观察点同样纳入后端限制检查。

### 8.3 停止源数据流

```text
                     +----------------------+
                     | debugger command     |
                     +----------+-----------+
                                |
              +-----------------+------------------+
              |                                    |
        breakpoint/watch                     event/step
              |                                    |
   bx_guard.iaddr / machine watch       dbg_take_event_stop()
   bx_isa.dbg_va_watch_check()          deliver_trap/do_syscall/
              |                          deliver_irq -> pending
              +-----------------+------------------+
                                |
                         dbg_stop_reason()
                    "breakpoint"/"watchpoint"/
                    "trap"/"syscall"/"interrupt"/
                    "step"/"halted"
```

### 8.4 ELF 符号加载

```text
ldsym "path"
  -> 探测 4 字节 magic
     ├─ 非 ELF: Bochs 文本符号（address name）
     └─ ELF:
          -> ELF32/ELF64 小端头
          -> 找 SHT_SYMTAB
          -> 读关联 SHT_STRTAB
          -> 逐符号: st_value + offset, 跳过 section/file/$ 符号
          -> context_t(全局 0): m_syms(地址) + m_rsyms(名称) + m_owned(所有权)
          -> Loaded N symbols
  -> lb "symbol" / slist "prefix" / u / bt 使用
```

- Linx vmlinux 约 183,905 个符号；别名（`_stext`/`_text`）通过 `m_owned` 保留。
- `bt` 用符号 + `sp/ra/s0` 帧链 + 栈扫描，属于启发式，不是 DWARF/CFI 精确展开。

### 8.5 gdbstub

`gdbstub.cc` 仍为 x86 专用，与内部调试器是两条互斥路线；多 ISA RSP 后端尚未实现。

---

## 9. 指令元数据工具链

```text
tools/
├─ isa_desc/
│  ├─ schema/insn.schema.json  单条指令记录 schema
│  ├─ loongarch/insns.yaml     239 条
│  ├─ riscv/insns.yaml         55 条 RV64I/M/Zicsr
│  ├─ arm64/insns.yaml         38 条固定 4 字节
│  ├─ linx/insns.yaml          63 条 16/32/48 位
│  ├─ x86/opcodes.yaml         3,686 条指令元数据目录
│  └─ generated/               本地生成暂存目录（安装至 bochs-3.1/cpu/<isa>/generated/）
├─ insn_gen.py                 YAML -> 生成并安装 decode/disasm/tests
├─ insn_verify.py              对照手写译码与测试语料
└─ import_x86.py               从 ia_opcodes*.def 导入
```

验证基线：

```text
LA table equality: PASS (239 entries, 20 buckets)
LA decode corpus: 100956 cases, 0 mismatches
RV round-trip: 55/55
ARM64 round-trip: 38/38; hand corpus 646 cases, 0 mismatches
Linx round-trip: 63/63; hand corpus 1071 cases, 0 mismatches
x86 catalog: 3686 records (2353 + 1333), 3684 real, PASS
RESULT: PASS
```

生成表在 `BX_SUPPORT_GEN_INSN_TABLES=1` 时于 reset 自检，并接管 ARM64/LinxISA 的生成式反汇编；**不替换执行译码**。原因：元数据只覆盖子集、`opcode_id` 不携带语义、在现有手写 handler 前查表只会增加开销。

---

## 10. 测试与登录基础设施

### 10.1 `test_all.ps1`

```text
test_all.ps1
├─ 参数: -IncludeLinuxBoots
├─ 顶层: 创建 tests/、logs/
│         transcript -> logs/test_all-<timestamp>.log
├─ 每项: .out/.err/.cmds.txt -> tests/
├─ 控制台日志 -> logs/
├─ 结束: tests/test_all-summary.txt
│         归档根目录/test-debian 的 bochs-console-*/bochsout-* -> logs/
└─ 可选: LoongArch/LinxISA Linux 启动
```

测试分组：

1. 构建产物存在性。
2. 四个非 x86 自检。
3. RISC-V OpenSBI payload/timer/PLIC。
4. LinxISA 调试器矩阵（寄存器/内存/页表/TLB/SSR/trap/设备/断点/观察点/条件/符号/step-over/trace/事件）。
5. RISC-V 调试器矩阵。
6. LoongArch 调试器矩阵。
7. ARM64 调试器矩阵。
8. x86-64 原生基线。
9. 可选 Linux 启动。

当前结果：Linux `pytest` 核心回归 **304 passed, 15 skipped**（共收集 319 项；Windows `test_all.ps1` 核心回归为 299 项）。

### 10.2 登录测试

| ISA | 配置 | 脚本 | 登录方式 | 当前结果 |
|---|---|---|---|---|
| x86-64 | `bochsrc.amd64-serial` / `bochsrc.amd64gui` | `tools/tests/test_x86_64_serial_login.ps1` / `run_x86_64_gui.ps1` | ttyS0 自动登录 root 或 GUI root/bochs | **PASS** |
| RISC-V64 | `bochsrc.riscv13login` | `tools/run_riscv_gui.ps1 -AutoExit` | serial-getty@ttyS0 自动登录 root | **PASS** |
| ARM64 | `bochsrc.arm64-login-initrd.nogui` | `tools/run_arm64_initrd_login.ps1` | 内置 initramfs 固定账号 root/bochs（`nokaslr kpti=off`） | **PASS** |
| LoongArch64 | `bochsrc.la64-linux.gui` | `tools/run_la64_gui.ps1 -AutoExit` | custom init login root/bochs | **PASS** |
| LinxISA | `bochsrc.linx-linux-login` | `tools/run_linx_login_nogui.ps1` | 登录 initramfs root/linx（UART 注入） | **PASS** |

统一入口 `tools/tests/test_5isa_boot_matrix.ps1` 按 `tools/tests/matrix_targets.txt`
（`isa|script|result|params`）顺序执行五项，`-SkipExisting` 复用已有 PASS 结果，
汇总写 `tests/linux-login-summary.txt`，仅五项全 PASS 返回 0。驱动在进程内
runspace 中执行各脚本，不创建 `powershell.exe` 子进程；目标清单放在 txt 中，
使目标清单集中配置，无需动态生成子脚本。

ARM64 完整 Debian rootfs 仍受限制：内核开启 KPTI 时会把 `VBAR_EL1`
写到 top-of-address-space 的 entry trampoline（如 `0xffffffff_ff5f5800`），
当前页表未映射该地址，触发 `VBAR+0x800` 的 instruction abort。
登录 initramfs 使用 `kpti=off nokaslr` 绕过；该现象也解释了
ARM64 Debian systemd 冻结的原因。定位手段为 `-dbg` 下
`$trapstop=1`、`$trapfilter=0x21`、`$sysregwatch=0xC600`（VBAR_EL1 SYSKEY）。

### 10.3 日志与产物约定

- `logs/`：测试 transcript、`bochs-console-*`、`bochsout-*`、GUI stdout/串口日志。
- `tests/`：每项测试 `.out/.err/.cmds.txt`、`test_all-summary.txt`、登录结果、截图。
- `boot.fs/`、`logs/`、`tests/`、`*.vcxproj.user` 已在 `.gitignore` 中排除。

---

## 11. 代码质量评估

### 优点

- 分层清晰：ISA / machine / memory / debugger 职责边界明确。
- 注册表 + 工厂避免修改调用点；CRTP 减少解释器重复代码。
- 统一流水线把取指、译码、反汇编、单步、跟踪做成可复用基础设施。
- 调试器覆盖广：条件断点、物理/虚拟观察点、页表/TLB、SSR/trap、设备/IRQ、符号、事件断点。
- 指令元数据具备完整的生成与校验流程。
- 测试与日志/产物目录约定固化，回归 Linux `pytest` 304/304（Windows `test_all.ps1` 299 项）。

### 技术债与风险

1. **ISA 子集不完整**：RISC-V 缺压缩/更多扩展；ARM64 缺完整系统指令与 SIMD；LoongArch 缺 LSX/LASX；LinxISA HL/原子形式不全。
2. **少量板级胶水仍在 `virt_*.cc`**：PLIC/CLINT/GIC/PL011/virtio-mmio 等通用设备已抽离为 `machine/device.*`、`virt_devices.*`、`arm_devices.*`、`virtio_mmio.*` 中的独立可复用类，但 16550/FDT/PSCI/timer 等板级 glue 仍留在 `machine_virt_*.cc`，复用与测试仍需进一步拆分。
3. **解释器单核**：`bx_isa_interpreter_c::cpu_count()` 固定 1，非 x86 无 SMP。
4. **ARM64 systemd 冻结**：标准 Debian 用户态仍不能直接到 login。
5. **GUI 自动化脆弱**：窗口焦点、按键时序、文本控制台截图需要额外处理。
6. **元数据与执行语义双维护**：生成表不参与执行。
7. **gdbstub 仅 x86**：多 ISA 远程调试缺失。
8. **快照/恢复未与上游合并**：四个非 x86 解释器后端已通过 `snapshot_state()`（`bochs-3.1/machine/snapshot.cc`，调试器 `snapshot "save"|"load"`）支持架构态与内存快照恢复，但尚未与上游 x86 原生 `register_state()` 参数树机制合并。
9. **跨平台双构建体系**：Windows MSVC v143 与 Linux autotools 均接入 CI 主线门禁，两套构建配置需同步维护。
10. **外部启动镜像依赖**：多 GB 客户机镜像（`boot.fs/`）不纳入 Git，需在运行全系统登录矩阵前通过 `tools/prepare_boot_images.sh` 从官方镜像源与 GitHub Release 拉取组装。
11. **硬编码平台参数**：内存基址、IRQ、UART 地址、TLB 大小分散。
12. **LinxISA TCR 扩展页表模式未实现**：`translate_impl()` 对 TCR 模式返回未实现；`page` 会提示。
13. **`bt` 为启发式**：没有 DWARF/CFI 精确展开；符号验证可能把内核数据指针误判为返回地址。
14. **`irqstop` 回归覆盖不足**：定时器中断为 opt-in，自动测试未强制触发。

---

## 12. 扩展指南

### 新增 ISA

```text
1. cpu/<isa>/ 实现 Traits:
     static const char *isa_name()
     bx_address get_ip_impl() const
     bool translate_impl(bx_address, bx_phy_address *) const
     void reset_backend(unsigned)
     void step_backend()
2. 继承 bx_isa_templ_c<Traits>，实现:
     dbg_disasm / decode_opcode_id / dbg_walk_page/tlb
     dbg_dump_sysregs / dbg_dump_trap_table / dbg_dump_fpu(可选)
3. cpu/isa.cc 注册名称/工厂；cpu/isa.h 声明工厂
4. MulArchBochsEx.sln / vs2019 增加工程
5. 增加 machine 或复用 machine_simple，补 bochsrc
```

### 新增 machine

```text
1. 继承 bx_machine_c 或 bx_machine_simple_c
2. machine_simple 子类至少提供:
     ram_base / uart_base / machine_name
     build_firmware
     可选 generate_dtb / read_extra / write_extra
3. machine/machine.cc 注册；实现 read_phys/write_phys、
   set_irq、host_key、debug_dump_device
4. 增加 bochsrc 的 arch:/machine: 与设备配置
```

### 新增指令

```text
1. tools/isa_desc/<isa>/insns.yaml 增加记录
2. python3 tools/insn_gen.py 生成 decode/disasm/tests
3. ISA 后端实现 semantics handler
4. python3 tools/insn_verify.py
5. test_all.ps1 回归
```

### 新增调试命令 / 事件

```text
语法命令:
  1. bx_parser.y + bx_lexer.l
  2. bash regen_debug_parser.sh（保留后处理）
  3. dbg_main.cc 增加 handler；非 x86 走 bx_isa/bx_machine 钩子
  4. test_all.ps1 增加断言

已有语法内的事件:
  1. bx_isa_c 增加 dbg_take_event_stop()/事件状态
  2. 后端在事件发生处设置 pending + reason
  3. dbg_run_until_event()/dbg_step_n() 自动停止
```

---

## 13. 五 ISA 指令解码与函数调用流程（详细）

本章按“公共骨架 → 各 ISA 取指/译码 → 调试器反汇编 → 横向对比”的顺序，给出 x86-64、RISC-V、ARM64、LoongArch64、LinxISA 五条解码路径的详细说明。所有行号对应当前工作树。

### 13.1 公共骨架与两种解码范式

五个后端的生命周期入口一致：

```text
main.cc:1098            bx_system.run()
  └─ bx_system_c::run()                 system.cc:45
       └─ isa_->run()                   isa.cc:460（解释器）
            ├─ x86：BX_CPU(0)->cpu_loop()
            └─ 其他：step()             isa.h:467
                 └─ <backend>::step_backend()
```

- x86-64 是 **Adapter**：[`cpu/isa_x86.cc:35`](../bochs-3.1/cpu/isa_x86.cc#L35) 只做转发，真正译码/执行仍在原生 `BX_CPU_C` 的 `icache + fetchDecode32/64 + BxOpcodesTable` 中完成。
- RISC-V / ARM64 / LoongArch / LinxISA 是 **解释器**：共享 `bx_isa_interpreter_c` 的 `run/dbg_run_until_event/pipeline_step` 骨架，后端实现 `step_backend()` 与 `reset_backend()`。

因此存在两套“解码”：

| 路径 | 用途 | 实现 |
|---|---|---|
| 执行译码 | 真正改变机器状态 | x86 `fetchDecode32/64` + handler；解释器各自的 `step_backend()` |
| 调试反汇编 | `u`/`trace`/`info ivt` 的文本 | x86 `bx_dbg_disasm_wrapper`；解释器 `dbg_disasm()` |

生成式指令表（`tools/isa_desc` → `cpu/*/generated/*.inc`）主要用于 **反汇编、opcode id、启动自检**，不替代执行语义。

### 13.2 x86-64：Adapter + 原生 fetchdecode/icache

#### 13.2.1 Adapter 的职责

[`bx_isa_x86_c`](../bochs-3.1/cpu/isa_x86.cc#L35) 不包含任何指令语义：

- `configure()`（`isa_x86.cc:43`）从 bochsrc 计算 `bx_cpu_count`，配置 xAPIC/SMP；
- `reset()`（`65`）置 A20，并逐个 `BX_CPU(i)->reset(type)`；
- `run()`（`97`）：SMP 时按 `BXPN_SMP_QUANTUM` 轮转 `run_trace(processor)`（`114`）；单核直接 `BX_CPU(0)->cpu_loop()`（`137`）；
- `translate/read_virtual/write_virtual`（`198/208/217`）在调试器启用时转发到 `dbg_xlate_linear2phy` / `bx_dbg_read_linear` / `bx_dbg_write_linear`；
- `decode_insn()`（`231`）调用 `bx_dbg_disasm_wrapper()`（`244`）生成反汇编，并按文本打 `RET/CALL/BRANCH/MEM` 标志；
- `pipeline_step()`（`273`）先 `fetch_insn + decode_insn` 填 `bx_decoded_insn_c`，再调用 `bx_dbg_stepN_command(0,1)`（`284`）真正执行一条。

#### 13.2.2 原生 CPU 循环

[`BX_CPU_C::cpu_loop()`](../bochs-3.1/cpu/cpu.cc#L131)：

```text
setjmp(jmp_buf_env)                  cpu.cc:143   ← 异常/VMEXIT 的长跳转落点
while (1) {
    if (async_event) handleAsyncEvent()
    entry = getICacheEntry()          cpu.cc:179
    i = entry->i
    for (;;) {
        RIP += i->ilen()              cpu.cc:186/204
        CALL i->execute1(i)           cpu.cc:188/205  ← 指令处理器
        if (async_event) break
        ++i; 到 trace 末尾则取下一个 entry
    }
}
```

- `getICacheEntry()` 在 [`cpu/icache.cc:100`](../bochs-3.1/cpu/icache.cc#L100) 按物理页查找 trace 缓存；
- 未命中时在 `icache.cc:132-176` 逐条调用 `fetchDecode64()`（`136`，长模式）或 `fetchDecode32()`（`139`），跨页首指令走 `boundaryFetch()`（`153`），每条指令由 `assignHandler()`（`172`）绑定执行函数；
- `fetchDecode64()` 在 [`decoder/fetchdecode64.cc:1354`](../bochs-3.1/cpu/decoder/fetchdecode64.cc#L1354)，`fetchDecode32()` 在 [`fetchdecode32.cc:1892`](../bochs-3.1/cpu/decoder/fetchdecode32.cc#L1892)。它们解析 legacy 前缀、REX/VEX/EVEX、opcode、ModRM/SIB、displacement、immediate，把结果写入 `bxInstruction_c`；
- [`assignHandler()`](../bochs-3.1/cpu/decoder/fetchdecode32.cc#L2044) 从 `BxOpcodesTable[ia_opcode]`（`2049`）取出 `execute1/execute2`，并根据当前 CPU 特性把不可用指令替换为 `BxError/BxNoSSE/...`；
- `bxInstruction_c` 的布局见 [`decoder/instr.h:49`](../bochs-3.1/cpu/decoder/instr.h#L49)：`execute1`（`57`）、`ia_opcode/ilen/metaInfo`（`65-82`）、8 个操作数元数据槽（`96-97`）、ModRM/displacement/immediate 联合体（`99-130`）。

#### 13.2.3 调用流程图

```text
bx_isa_x86_c::run()                    isa_x86.cc:97
  └─ BX_CPU(0)->cpu_loop()             cpu.cc:131
       ├─ handleAsyncEvent()           cpu.cc:172
       ├─ getICacheEntry()             icache.cc:100
       │    ├─ fetchDecode64()         icache.cc:136 / fetchdecode64.cc:1354
       │    ├─ fetchDecode32()         icache.cc:139 / fetchdecode32.cc:1892
       │    └─ assignHandler()         icache.cc:172 / fetchdecode32.cc:2044
       ├─ RIP += i->ilen()             cpu.cc:186/204
       ├─ i->execute1(i)               cpu.cc:188/205
       └─ 异常：longjmp -> setjmp     cpu.cc:143
```

### 13.3 RISC-V64：RVC 展开 + opcode switch

#### 13.3.1 取指与长度分类

[`step_backend()`](../bochs-3.1/cpu/riscv/riscv.cc#L1808)：

- 先处理 WFI 与 64 条指令一次的中断轮询（`1811-1844`）；
- 取指 `1846-1888`：常用路径一次 `load_virt(pc,4,exec=true)`；若 PC 在页尾（`(pc & 0xFFF) > 0xFFC`）先取 2 字节；
- `(half & 3) != 3` → RVC，调用 [`expand_compressed()`](../bochs-3.1/cpu/riscv/riscv.cc#L228) 展开为 32 位，`ilen=2`；否则 `ilen=4`；
- `load_virt()`（`755`）按 4KB 页拆分，按 `access = exec ? 2 : 0` 区分数据读与指令取指，取指严格检查 PTE 的 X 权限。

#### 13.3.2 字段与主 switch

字段（`1890-1895`）：`opcode=insn[6:0]`、`rd[11:7]`、`f3[14:12]`、`rs1[19:15]`、`rs2[24:20]`、`f7[31:25]`。立即数（`1905-1915`）预先计算 I/S/B/U/J 五种格式。

主 switch（`1917`）按 opcode：

| opcode | 类别 | 细分 |
|---|---|---|
| `0x37/0x17` | LUI/AUIPC | 高位立即数 |
| `0x6F/0x67` | JAL/JALR | `next_pc=pc+imm` / `(rs1+imm)&~1` |
| `0x63` | 条件分支 | BEQ/BNE/BLT/BGE/BLTU/BGEU |
| `0x03/0x23` | 整数 load/store | LB/LH/LW/LD/LBU/LHU/LWU；SB/SH/SW/SD |
| `0x07/0x27` | FP load/store | FLW/FLD、FSW/FSD（NaN-boxing） |
| `0x43/47/4B/4F` | FMA | 单/双精度 |
| `0x53` | OP-FP | FADD/FSUB/FMUL/FDIV/FSGNJ/FMIN/FMAX/FSQRT/FCVT/FEQ/FLT/FLE/FCLASS/FMV |
| `0x2F` | AMO | LR/SC/SWAP/ADD/XOR/AND/OR/MIN/MAX/MINU/MAXU |
| `0x13` | OP-IMM | ADDI/SLTI/SLTIU/XORI/ORI/ANDI/SLLI/SRLI/SRAI |
| `0x1B` | OP-IMM-32 | ADDIW/SLLIW/SRLIW/SRAIW |
| `0x33/0x3B` | OP/OP-32 | M 扩展与 ADD/SUB/逻辑/移位（W 形式结果符号扩展） |
| `0x0F` | FENCE | NOP（单 hart） |
| `0x73` | SYSTEM | SFENCE.VMA/ECALL/EBREAK/MRET/SRET/WFI/CSR |
| 其他 | 非法 | `raise_trap(CAUSE_ILLEGAL_INSN, insn)` |

收尾统一为 `pc = next_pc; BX_TICKN(1); x[0] = 0; minstret++; mcycle++`（`2454-2459`）。

#### 13.3.3 地址翻译、异常与调试

- [`translate_addr()`](../bochs-3.1/cpu/riscv/riscv.cc#L830)：`satp.MODE` 0=bare，8/9/10=Sv39/48/57；M 模式默认绕过（MPRV 数据访问除外）；canonical 检查后查 256 项 TLB（`tag & 0xFF`），miss 走页表 walk（`866-891`）；
- [`raise_trap()`](../bochs-3.1/cpu/riscv/riscv.cc#L1624)：按 `mideleg/medeleg` 选择 S/M，写 `sepc/scause/stval` 或 `mepc/mcause/mtval`，更新 SPP/SPIE/SIE 或 MPP/MPIE/MIE，跳 `stvec/mtvec`；目标为 0 时 halt；
- 中断在 `check_pending_interrupts()`（`1739`）按 bit 0..63 扫描 `mip & mie`，S 模式受 `sstatus.SIE`、M 模式受 `mstatus.MIE` 门控；
- 调试反汇编 [`dbg_disasm()`](../bochs-3.1/cpu/riscv/riscv.cc#L1269)：16 位指令直接输出 `.2byte`（**不展开 RVC**，`1275-1277`），4 字节 switch 覆盖整数/原子/CSR，FP 编码落到 `.word`；`decode_opcode_id()`（`596`）只在 `len>=4` 时查生成表。

```text
step_backend (riscv.cc:1808)
  ├─ WFI/IRQ 轮询
  ├─ load_virt(pc,...) → translate_addr → machine->read_phys
  ├─ expand_compressed()（RVC）
  ├─ 字段/立即数 → switch(opcode)
  ├─ load_virt/store_virt → raise_trap（失败）
  └─ pc=next_pc; BX_TICKN(1); x0=0; minstret++; mcycle++
```

### 13.4 ARM64：手写位掩码链

#### 13.4.1 取指与字段

[`step_backend()`](../bochs-3.1/cpu/arm/arm64.cc#L2641)：

- `check_irq()`（`2684`）处理 WFI/定时器/IRQ；
- 取指 `mem_read(pc, 4, &iv, true)`（`2688`），内部 `translate_addr(access=2)` 会检查 XN/UXN；失败走 `instr_abort()/data_abort()`；
- 历史环记录后 `next_pc = pc + 4`（`3062`）；
- 预取字段 `rd/rn/rm/rt2/sf/width`（`3064-3069`）。

#### 13.4.2 解码顺序与类别

解码是一条按顺序匹配 `(insn & mask) == pattern` 的 if 链：

1. **SIMD/FP 必须先解码**（`3071` 注释：忽略 V 位后部分 SIMD 编码与整数访存别名）；
2. PC 相对 ADR/ADRP（`4105`）；
3. 加减法 imm/shifted/extended（`4119/4135/4151`）；
4. 逻辑 shifted/imm、Move wide、Bitfield、Extract（`4178/4201/4223/4247/4284`）；
5. ADC/SBC、CSEL 系列、CCMP（`4297/4309/4332`）；
6. 1/2/3 源数据运算（`4355/4406/4481`）；
7. 分支（`4528`）；
8. 访存：pair/literal/unsigned offset/unscaled/pre/post/register offset/exclusive（`4567-4865`）；
9. LSE 原子：LDADD/SWP/CAS/CASP（`4704/4749/4766`）；
10. 系统：SVC/HVC/SMC/ERET/hint/WFI/barrier/MSR imm/MRS/MSR（`4866`）；
11. BRK（`5107`）；
12. 未识别 → `unsupported()`（`5118`）。

每条成功指令在末尾统一 `pc = next_pc; BX_TICKN(1); return;`。

#### 13.4.3 典型类别

| 类别 | 位置 | 关键点 |
|---|---|---|
| ADR/ADRP | `4105` | imm21，ADRP 先页对齐、imm<<12 |
| ADD/SUB | `4119/4135/4151` | `add_carry()` 产生 NZCV；`set_reg_sf()` 处理 W 零扩展 |
| 逻辑/位域 | `4178-4296` | `decode_bitmask()`、UBFM/SBFM/BFM、EXTR |
| 条件选择/比较 | `4309/4332` | CSEL/CSINC/CSINV/CSNEG；CCMP/CCMN 条件为假时直接写 NZCV |
| 分支 | `4528` | imm26/19/14 符号扩展，BL/BLR 写 x30 |
| LDP/STP | `4571` | imm7×元素大小，NP/post/offset/pre，LDPSW 符号扩展 |
| Load/Store | `4605-4703` | literal、unsigned offset、unscaled、register offset；PRFM 当 NOP |
| LSE | `4830` | `size`→1/2/4/8B；`swp=bit15`；`opc` 选 ADD/CLR/EOR/SET/SMAX/SMIN/UMAX/UMIN；CAS/CASP 用 Rs 比较并将内存旧值写回 Rs、相等时写入 Rt |
| 系统 | `4981-5255` | `SYSKEY(op0,op1,CRn,CRm,op2)`；TLBI 全刷；DC ZVA；AT S1E* 更新 PAR_EL1；MRS/MSR 记录 `last sysreg` |

#### 13.4.4 异常与调试

- [`take_exception()`](../bochs-3.1/cpu/arm/arm64.cc#L786)：保存 SPSR/ELR/ESR/FAR，切 EL1、屏蔽 DAIF，跳 `(VBAR & ~0x7FF) + (from_el?0x400:0x200) + type*0x80`；`elr_adj` 对 SVC 为 4、abort/BRK 为 0；
- SVC 特例（`4867`）：`VBAR==0` 时视为自检固件并停机；`clone3`（x8=435）做单核线程模拟；其他 SVC 以 ESR EC=0x15 注入内核；
- 调试反汇编 [`dbg_disasm()`](../bochs-3.1/cpu/arm/arm64.cc#L1628) **先尝试生成表** `arm64_format_generated()`（`1637`），再走手写链（含 LSE、CAS/CASP、CSEL/CSET）；未知编码输出 `.word`（`2192`）；`decode_opcode_id()`（`718`）只查生成表。

```text
step_backend (arm64.cc:2641)
  ├─ check_irq()
  ├─ mem_read(pc,4,exec=true) → translate_addr(access=2) → TLB/walk_addr
  ├─ SIMD/FP → 整数 → 分支 → 访存 → 系统 → BRK 的 if 链
  ├─ set_reg/mem_write/take_exception
  └─ pc=next_pc; BX_TICKN(1)
```

### 13.5 LoongArch64：生成式 bucket/mask 表 + `la_op_t` switch

#### 13.5.1 取指与步进

[`step_backend()`](../bochs-3.1/cpu/loongarch/loongarch.cc#L1533)：

```text
exception_taken = false
timer_tick()
step_count++
if (take_pending_interrupt()) return
fetch_insn(pc, &insn)                  loongarch.cc:1383
记录 64 项 trace 环
提取 rd/rj/rk 与 si12/ui12/si14s2/si16s2/si20/offs26/offs21/csr_no
next_pc = pc + 4
op = la_decode(insn)                   generated/la_decode.inc:873
switch (op) { ... }
if (!exception_taken) pc = next_pc;    loongarch.cc:2456
```

[`fetch_insn()`](../bochs-3.1/cpu/loongarch/loongarch.cc#L1383) 先 `dbg_va_watch_check`，再 `translate_addr(va, LA_ACC_FETCH)`（会检查 NX），最后 `machine->read_phys(pa,4)`；物理读失败直接 halt 并请求结束 Bochs（`1391-1394`）。

#### 13.5.2 `la_decode()` 两级表

[`generated/la_decode.inc`](../bochs-3.1/cpu/loongarch/generated/la_decode.inc#L798) 中的 `la_decode_generated()`：

```c
switch ((insn >> 24) & 0xFF) {        // 按最高字节分桶
  case 0x00: p = la_gen_bucket_00; ...
  case 0x2c: p = la_gen_bucket_2c; ...
  default:   p = la_gen_bucket_any;
}
for (i = 0; i < n; i++)
    if ((insn & p[i].mask) == p[i].match) return p[i].op;
// 桶内未命中再扫 la_gen_bucket_any
return LA_OP_INVALID;
```

- 表项是 `{mask, match, op}`（`generated/la_decode.inc:499`）；
- 分桶减少线性扫描长度；`la_gen_bucket_any` 作为跨桶编码的补充处理；
- `la_op_t`/`la_op_names` 由 `tools/insn_gen.py` 从 `tools/isa_desc/loongarch/insns.yaml` 生成，
  覆盖整数、CSR、系统、访存、分支子集；`la_decode()` 为 `la_decode_generated()` 的内联包装。

#### 13.5.3 switch 分类

| 类别 | 起始行 | 代表指令 |
|---|---|---|
| 算术/逻辑 | `1572` | ADD/SUB/AND/OR/XOR/NOR/ANDN/ORN/SLT/SLTU、ADDI/LU12I/LU32I/LU52I、PCADDI/PCALAU12I、MUL/DIV/MOD、ALSL |
| 移位 | `1728` | SLL/SRL/SRA/ROTR 及立即数形式 |
| 位操作 | `1794` | CLZ/CTZ/CLO/CTO、REVB、BITREV、BSTRINS/BSTRPICK、BYTEPICK、CRC/CRCC、MASKEQZ/MASKNEZ |
| load/store | `1965` | LD.B/H/W/D、ST.B/H/W/D、带符号/零扩展、pre/post |
| LSX 128 位 | `2017` | 128 位访存子集 |
| 标量 FPU 访存 | `2052` | FLD/FSD 等 |
| LL/SC 与原子 | `2172` | LL.W/D、SC.W/D、AM* |
| 分支 | `2280` | B/BL/BEQ/BNE/BLT/BGE/BLTU/BGEU/BEQZ/BNEZ/JIRL |
| 系统/CSR | `2319` | SYSCALL/BREAK/ERTN/IDLE/CSRRD/CSRWR/CSRXCHG/RDTIME/TLB* |
| TLB | `2416` | TLBSRCH/TLBWR/TLBFILL/TLBRD/INVTLB/TLBCLR/TLBFLUSH |
| 未识别 | `2451` | `unsupported()` 停机并转储 |

#### 13.5.4 地址翻译与异常

- [`translate_addr()`](../bochs-3.1/cpu/loongarch/loongarch.cc#L669)：
  - `CRMD.DA && !PG` → 直接地址；
  - DMW0..3 窗口按 VA[63:48] 与 PLV 位匹配；
  - canonical 检查后查 64 项 TLB（`tlb_lookup`，`648`，带 ASID/PS 比较）；
  - 命中后按 ELO0/ELO1 检查 V/W/NX/NR/PLV/RPLV；
  - 未命中抛 TLB 重填异常（软件 refill），由 guest 写 TLBWR/TLBFILL；
- [`raise_exception()`](../bochs-3.1/cpu/loongarch/loongarch.cc#L570)：保存 PRMD/ERA/ESTAT(Ecode)/BADV，跳 `EENTRY + vector*64`；`exception_taken` 阻止 `pc=next_pc`；
- 中断 [`take_pending_interrupt()`](../bochs-3.1/cpu/loongarch/loongarch.cc#L533)：`ESTAT.IS & ECFG`，跳 `EENTRY + 64*vec_size()`；
- [`do_ertn()`](../bochs-3.1/cpu/loongarch/loongarch.cc#L637) 恢复 PRMD/ERA；
- CSR 读写 `csr_read/csr_write`（`448/467`），`cpucfg_read()`（`1404`）返回 LA464 配置。

#### 13.5.5 调试反汇编

[`dbg_disasm()`](../bochs-3.1/cpu/loongarch/loongarch.cc#L1194) 直接复用 `la_decode()`，从 `la_op_names` 取助记符，再按助记符格式化寄存器/立即数/分支目标；`LA_OP_INVALID` 输出 `.word`（`1205`）。`decode_opcode_id()`（`1433`）查生成表 `la_decode_generated_len()`。

```text
step_backend (loongarch.cc:1533)
  ├─ timer_tick / take_pending_interrupt
  ├─ fetch_insn → translate_addr(LA_ACC_FETCH) → read_phys
  ├─ la_decode() → switch(la_op_t)
  ├─ raise_exception / take_pending_interrupt
  └─ if (!exception_taken) pc = next_pc
```

### 13.6 LinxISA：2/4/6/8 字节变长 + block/B-side 状态机

#### 13.6.1 长度分类与取指

Linx 是变长指令，长度由首个半字决定（[`linx.cc:3372-3377`](../bochs-3.1/cpu/linx/linx.cc#L3372)，对应参考实现 `linx_insn_len`）：

```c
if ((hw & 1) == 0) len = ((hw & 0xf) == 0xe) ? 6 : 2;
else               len = ((hw & 0xf) == 0xf) ? 8 : 4;
```

- `fetch16()`（`2996`）/`fetch()`（`2967`）通过 `translate()`（→ `translate_impl()`，`2210`）和 `machine->read_phys()` 取指；
- `translate_impl()` 支持 NOMMU 恒等映射 + 高半地址折叠；内核装表后走 TTBR1(MMCONFIG)/TTBR0+3..5 级页表 walk，TLB 以 `VA + access + TTBR0` 为 tag；
- 取指失败 `deliver_trap(LX_TRAPNUM_INSN_EXP, ...)`，无 EVBASE 时 `halt_clean(126)`。

#### 13.6.2 执行外壳与 block 模型

[`step_backend()`](../bochs-3.1/cpu/linx/linx.cc#L3263)：

- `BX_TICKN(1)` 推进虚拟时钟；
- `timer_irq_enabled` 时每 4096 步 `timer_poll()`，`IPENDING` 非零且 `deliver_irq()` 成功则结束本 TB；
- 清 `wb/mem/commit` 状态，调用 [`step_impl()`](../bochs-3.1/cpu/linx/linx.cc#L3352)；
- 通过 `pc != cur_pc0 + cur_ilen` 判断控制流是否离开当前 TB；
- 可选的 commit trace（`LINX_BOCHS_CTRACE`）按 QEMU 格式输出 `cycle/pc/insn/len/wb/mem`。

Block 模型（文件头 `25-35`）：

```text
BSTART-family head 打开 block（brtype 1..7）
block body 线性执行
遇到下一个 head 或 BSTOP/C.BSTOP 时 commit：
  FALL/SYS -> fall through
  DIRECT   -> 跳到 head 的 pcrel 目标
  COND/IND/ICALL/CALL/RET -> 相应控制流
```

[`begin_header()`](../bochs-3.1/cpu/linx/linx.cc#L1833) 处理 in-body FALL header、B.CATR 注解对、uaccess fixup header、CALL prelude 内 header；[`commit_block()`](../bochs-3.1/cpu/linx/linx.cc#L1867) 提交并决定落点。

#### 13.6.3 分层解码

1. **HL.BSTART.CALL 融合探测**（`3382-3411`）：4 字节分类但实际 6 字节，匹配 `0x501600000011` 后解析 simm25/uimm5，开 CALL block 并写 RA；
2. **16 位压缩**（`3453-3635`）：`c_bstop`、`C.BSTART` 家族（STD/IND/RET/SYS/FP/decoupled/direct/cond）、`c_movr/c_setret/c_movi`、sext/zext 等；
3. **8 字节 `L.BSTART`**（`3637-3685`）：大范围 block head，解析 simm42；
4. **6 字节 HL 形式**（`3702-4155`）：`hl.cas{b,h,w,d}[.aq][.rl]`、`ldp/lwp/lwup` 等 pair load/store、HL 单 load/store；
5. **4 字节标量**（`4156-5284`）：先处理 ACRC（`4157`）、ACRE（`4190`）、EBREAK（`4274`）、BSTOP（`4285`），再按 `low7 = w & 0x7f` 分派。

#### 13.6.4 4 字节 `low7` 分派

常量见 [`linx.cc:75-95`](../bochs-3.1/cpu/linx/linx.cc#L75)：

| low7 | 类别 | 代表 |
|---|---|---|
| `0x01` | BSTART/bstop/tile marker | 4 字节 block head（FALL/SYS/DIRECT/COND/CALL/ICALL/RET） |
| `0x05` | ALU_R | ADD/SUB/AND/OR/XOR/SLL/SRL/SRA |
| `0x15` | ALU_I | ADDI/SUBI/ANDI/ORI/XORI/SLLI/SRLI/SRAI |
| `0x17` | LUI | 高位立即数 |
| `0x09/0x19/0x29` | load | 索引/立即数缩放/立即数非缩放（LB..LD） |
| `0x59` | store imm | SBI..SDI |
| `0x27/0x37` | JR/J | 间接/直接跳转 |
| `0x45/0x55` | CMP_R/CMP_I | 比较并写 flags |
| `0x47/0x57` | MUL/DIV | 乘除 |
| `0x75` | SETC_I | 条件置位 |
| `0x39/0x69` | PCR load/store | PC 相对访存 |
| `0x41` | FENTRY | FENTRY/FEXIT/FRET.RA/FRET.STK |
| `0x31` | MTMPL | MCOPY/MSET/ESAVE/ERCOV 模板 |
| `0x07` | ADDTPC | 模板 PC 增量 |
| `0x2b` | SYSOP | ACRC/EBREAK/BWI/TLB.iall |
| `0x0b` | AMO | 原子内存操作 |
| `0x23` | B.CATR | block 注解描述符 |

#### 13.6.5 ACRC/ACRE 与异常

- **ACRC**（`4157`）：用户态服务请求。未安装 EVBASE 时走固件 `do_syscall()` shim；内核 EVBASE 已装时按 `TRAPNO/ECSTATE` 交付 SYSCALL trap（ACR2→ACR1），并要求下一条为 BSTOP/C.BSTOP；
- **ACRE**（`4190`）：trap return/ACR handoff。按 `RRA` 决定恢复/重置队列，`resume` 取 BPC/TPC，恢复 ECSTATE→CSTATE，`pc = resume_pc`；
- [`deliver_trap()`](../bochs-3.1/cpu/linx/linx.cc#L1951)：写 TRAPNO/TRAPARG0/EBARG/ECSTATE，记录最近 8 次 trap，跳 EVBASE；EVBASE 为 0 时返回 false，由调用者 `halt_clean()`；
- [`halt_unknown()`](../bochs-3.1/cpu/linx/linx.cc#L2154)：非法指令按 `LX_TRAPNUM_INSN_EXP` 交付，无 EVBASE 则 halt。

#### 13.6.6 调试反汇编

[`dbg_disasm()`](../bochs-3.1/cpu/linx/linx.cc#L5288) 是独立的文本解码器，按 2/4/6 字节与 block/B-side 输出助记符；`decode_opcode_id()`（`3035`）调用 `linx_decode_generated_len()`。执行路径与反汇编路径共享长度分类，但字段格式化各自实现。

```text
step_backend (linx.cc:3263)
  ├─ timer_poll / deliver_irq（opt-in）
  ├─ step_impl (3352)
  │    ├─ fetch16 → length 2/4/6/8
  │    ├─ HL.BSTART.CALL 融合探测
  │    ├─ 16-bit → 8-byte → 6-byte → 4-byte 分层解码
  │    ├─ ACRC/ACRE/BSTOP/低 7 位分派
  │    └─ set_dest/rd_mem/wr_mem/deliver_trap
  ├─ commit trace / tb-exit 判定
  └─ x[0]=0
```

### 13.7 横向对比

| 维度 | x86-64 | RISC-V64 | ARM64 | LoongArch64 | LinxISA |
|---|---|---|---|---|---|
| 执行译码 | `fetchDecode32/64` + `BxOpcodesTable` + handler | RVC 展开 + opcode switch | 手写掩码 if 链 | 生成 bucket/mask 表 + `la_op_t` switch | 2/4/6/8 变长分层 + block 状态机 |
| 指令长度 | 1-15 字节 | 2/4 字节 | 固定 4 字节 | 固定 4 字节 | 2/4/6/8 字节 |
| 译码缓存 | icache trace（handler 链） | 无（每次 step 取指） | 无 | 64 项 trace 环（仅诊断） | 64 项 trace 环（仅诊断） |
| 生成表用途 | 原生 decoder 表（执行） | 反汇编/opcode id/自检 | 反汇编/opcode id/自检 | 反汇编/opcode id/自检 | 反汇编/opcode id/自检 |
| 调试反汇编 | `bx_dbg_disasm_wrapper` | 手写 switch；RVC 显示 `.2byte` | 生成表 + 手写链 | `la_decode` + 名称表 | 独立文本解码器 |
| 异常机制 | longjmp + IDT | trap 委托 stvec/mtvec | VBAR + ESR/FAR/ELR | EENTRY + ESTAT/ERA/BADV | EVBASE + SSR/TRAPNO/ECSTATE |
| 地址翻译 | 原生分页 | Sv39/48/57 + 256 项 TLB | 4 级页表 + 512 项 TLB | DMW + 64 项 TLB + 软件 refill | NOMMU/TTBR 3-5 级 + 精确 TLB |

### 13.8 关键调用链与代码索引

```text
main.cc:1098
 └─ bx_system_c::run()                    system.cc:45
    ├─ x86: bx_isa_x86_c::run()           isa_x86.cc:97 → BX_CPU_C::cpu_loop() cpu.cc:131
    └─ 解释器: bx_isa_interpreter_c::run() isa.cc:460
         └─ bx_isa_templ_c::step()        isa.h:467
              ├─ riscv.cc:1808
              ├─ arm64.cc:2641
              ├─ loongarch.cc:1533
              └─ linx.cc:3263

调试：
bx_dbg → isa->dbg_step_n()               isa.cc:577
  └─ pipeline_step()                      isa.cc:439
       ├─ capture_insn() → fetch_insn() → read_virtual()   isa.cc:365/345/309
       ├─ decode_insn() → dbg_disasm() + decode_opcode_id() isa.cc:376
       └─ step() → step_backend()
```

| 主题 | 代码位置 |
|---|---|
| ISA 注册/工厂 | `isa.cc:209-235`；`isa_x86.cc:353`；`riscv.cc:2707`；`arm64.cc:5461`；`loongarch.cc:2613`；`linx.cc:5630` |
| 解释器基类流水线 | `isa.cc:309/345/376/439/460/577`；`isa.h:367-444` |
| x86 icache/fetchdecode | `icache.cc:100-176`；`fetchdecode64.cc:1354`；`fetchdecode32.cc:1892/2044` |
| x86 指令对象 | `decoder/instr.h:49-130` |
| RISC-V 取指/RVC/switch | `riscv.cc:1846/228/1890/1917` |
| RISC-V 翻译/异常 | `riscv.cc:830/1624/1739` |
| ARM64 取指/字段/类别 | `arm64.cc:2688/3064/3071-5118` |
| ARM64 异常/翻译 | `arm64.cc:786/1112` |
| LoongArch 取指/解码 switch | `loongarch.cc:1383/1533/1571` |
| LoongArch 解码表 | `generated/la_decode.inc:499/798`（`la_gen_bucket_*` / `la_decode_generated`） |
| LoongArch 翻译/异常 | `loongarch.cc:648/669/533/570` |
| Linx 长度/分层解码 | `linx.cc:3372/3453/3637/3702/4156` |
| Linx block/异常/翻译 | `linx.cc:1833/1867/1951/2210` |
| 各后端反汇编 | `riscv.cc:1269`；`arm64.cc:1628`；`loongarch.cc:1194`；`linx.cc:5288`；`isa_x86.cc:231` |

### 13.9 共性与风险提示

**共性**

- 执行与调试反汇编分离；生成表不参与解释器执行；
- 访存统一按页拆分，页表 walk + TLB 缓存；
- 异常统一注入 guest 的向量表，模拟器本身不实现系统调用语义（RISC-V 由 OpenSBI/内核处理，ARM64 SVC 交给 VBAR 内核，LoongArch SYSCALL 交给 EENTRY，Linx ACRC 交给 EVBASE/shim）。

**风险**

- 解码顺序敏感（ARM64 SIMD 先于整数访存；LoongArch 分桶必须覆盖 `bucket_any`；Linx 变长必须先判定长度）；
- 执行解码器与反汇编器是两套代码，容易不同步（RISC-V RVC `.2byte`、FP `.word`；ARM64 生成表与手写链并存）；
- 字段复用易错（ARM64 `rm` 在 LSE 是 Rs、三源是 Ra；Linx 4 字节 store 的 `SrcD` 不是 shamt）；
- RISC-V 的 `load_virt()` 已按 `access = exec ? 2 : 0` 区分数据读与指令取指并严格检查 PTE 的 X 权限，其他后端权限检查仍需持续核对；
- x86 之外的后端均为单 hart；SMP/原子/内存序语义是“单核近似”。

---

## 14. 关键文件索引

| 主题 | 文件:行 |
|---|---|
| ISA 接口 | `bochs-3.1/cpu/isa.h:149` |
| 解释器模板 | `bochs-3.1/cpu/isa.h:367` |
| CRTP 骨架 | `bochs-3.1/cpu/isa.h:454` |
| ISA 注册 | `bochs-3.1/cpu/isa.cc:209-235` |
| 虚拟读写 | `bochs-3.1/cpu/isa.cc:309-343` |
| fetch/decode | `bochs-3.1/cpu/isa.cc:345-388` |
| 流水线单步 | `bochs-3.1/cpu/isa.cc:439-458` |
| 解释器主循环 | `bochs-3.1/cpu/isa.cc:460` |
| 断点匹配 | `bochs-3.1/cpu/isa.cc:482`（命中计数在 stop 分支递增） |
| 事件/继续 | `bochs-3.1/cpu/isa.cc:526` |
| 单步/步过 | `bochs-3.1/cpu/isa.cc:577-605` |
| 跟踪输出 | `bochs-3.1/cpu/isa.cc:90` |
| machine 接口 | `bochs-3.1/machine/machine.h:55` |
| machine 注册 | `bochs-3.1/machine/machine.cc:167-188` |
| machine_simple 初始化 | `bochs-3.1/machine/machine_simple.cc:38` |
| console 日志 | `bochs-3.1/machine/machine_simple.cc:491/607` |
| 启动顺序 | `bochs-3.1/main.cc:987/1048/1056/1080` |
| 系统门面 | `bochs-3.1/system.h:26-48` |
| 调试器帮助 | `bochs-3.1/bx_debug/dbg_main.cc:4898` |
| `info flags` | `bochs-3.1/bx_debug/dbg_main.cc:1303` |
| `sreg` 桥接 | `bochs-3.1/bx_debug/dbg_main.cc:1458` |
| `trace-reg` | `bochs-3.1/bx_debug/dbg_main.cc:1666` |
| `trace-mem` | `bochs-3.1/bx_debug/dbg_main.cc:1680` |
| `print-stack` | `bochs-3.1/bx_debug/dbg_main.cc:2323` |
| `bt` | `bochs-3.1/bx_debug/dbg_main.cc:2411` |
| `info pipeline` | `bochs-3.1/bx_debug/dbg_main.cc:4497` |
| `p/n/next` | `bochs-3.1/bx_debug/dbg_main.cc:5247` |
| ELF 符号加载 | `bochs-3.1/bx_debug/symbols.cc:304` |
| `ldsym` 分派 | `bochs-3.1/bx_debug/symbols.cc:448` |
| Linx translate | `bochs-3.1/cpu/linx/linx.cc:2139` |
| Linx 页表/TLB | `bochs-3.1/cpu/linx/linx.cc:2317/2415` |
| Linx `sreg` | `bochs-3.1/cpu/linx/linx.cc:2440` |
| Linx 命名寄存器 | `bochs-3.1/cpu/linx/linx.cc:2514/2541` |
| Linx `info linux` | `bochs-3.1/cpu/linx/linx.cc:2576` |
| Linx `trace-mem` | `bochs-3.1/cpu/linx/linx.cc:2630` |
| Linx 事件停止 | `bochs-3.1/cpu/linx/linx.cc:2641` |
| Linx trap 历史 | `bochs-3.1/cpu/linx/linx.cc:2649` |
| Linx ACRC | `bochs-3.1/cpu/linx/linx.cc:2962` |
| ARM64 异常/事件 | `bochs-3.1/cpu/arm/arm64.cc:695` |
| ARM64 系统寄存器/`pt_regs` | `bochs-3.1/cpu/arm/arm64.cc:1164/1182/1218` |
| ARM64 `trace-mem`/事件 | `bochs-3.1/cpu/arm/arm64.cc:1199/1210` |
| ARM64 `sreg`/向量表 | `bochs-3.1/cpu/arm/arm64.cc:1259/1332` |
| ARM64 寄存器别名 | `bochs-3.1/cpu/arm/arm64.cc:4384` |
| RISC-V 寄存器/CSR | `bochs-3.1/cpu/riscv/riscv.cc:622/921/938` |
| RISC-V `trace-mem`/事件 | `bochs-3.1/cpu/riscv/riscv.cc:954/965` |
| RISC-V `pt_regs`/`sreg` | `bochs-3.1/cpu/riscv/riscv.cc:973/1012` |
| RISC-V 向量表 | `bochs-3.1/cpu/riscv/riscv.cc:1067` |
| RISC-V trap/ECALL | `bochs-3.1/cpu/riscv/riscv.cc:1467` |
| Linx 反汇编 | `bochs-3.1/cpu/linx/linx.cc:5124` |
| 测试入口 | `test_all.ps1:147/444/453` |
| 指令元数据 | `tools/isa_desc/README.md` |

---

## 15. 建议

1. 继续把 16550/FDT/PSCI/timer 等板级胶水从 `virt_*.cc` 抽成可复用设备类（PLIC/CLINT/GICv2/PL011/RTC/virtio-mmio 已通过 `machine/device.*`、`virt_devices.*`、`arm_devices.*`、`virtio_mmio.*` 抽离）。
2. 实现 LinxISA TCR 扩展页表 walk，补齐 `page`/`tlb` 对 TCR 模式的支持。
3. 将解释器后端已有的 `snapshot_state()` 快照/恢复能力与上游 x86 原生 `register_state()` 参数树机制合并。
4. 以 `bx_isa_c` 为后端实现多 ISA gdbstub。
5. 把可选的全系统 Linux 登录矩阵纳入定时或按需 CI 流水线。
6. 扩大生成式译码/语义覆盖，减少手写表与元数据双维护。
7. 统一平台描述（内存 map/IRQ/设备树），减少硬编码。
8. 为 `bt` 引入函数符号类型/大小或 CFI/DWARF，减少栈扫描误判。

---

## 16. GUI 子系统源码与五 ISA 调用流程

### 16.1 总体结论

五 ISA 的 GUI 不是五套独立实现，而是 **两条显示路径 + 一套共享 GUI 抽象层 + 多个显示后端**：

```text
Bochs GUI 子系统
├─ GUI 抽象层
│  ├─ gui/gui.h / gui/gui.cc       bx_gui_c、公共文本/图形更新、调色板、工具栏
│  ├─ config.cc                    display_library 解析与插件选择
│  └─ gui/{x,sdl2,win32,nogui,rfb,term}.cc   显示后端
├─ 路径 A：x86-64 原生 VGA
│  ├─ iodev/display/vgacore.cc     VGA 文本/图形模式、字体表、窗口创建
│  ├─ iodev/devices.cc             x86 GUI 事件泵
│  └─ iodev/keyboard.cc            PS/2 键盘
└─ 路径 B：非 x86 共享文本控制台
   ├─ machine/machine_simple.*     80x25 disp_text / 16550 / host_key
   ├─ machine/virt_riscv/          PLIC/CLINT + 16550
   ├─ machine/virt_arm/            PL011 + GICv2
   ├─ machine/virt_loong*/         16550 + DMW
   └─ machine/virt_linx/           自定义 UART + ACRC
```

| ISA | 窗口创建者 | 显示模式 | 文本绘制 | 键盘 |
|---|---|---|---|---|
| x86-64 | `vgacore.cc` VGA 设备 | VGA 文本 + 图形 | `text_update_common` / `graphics_tile_update_common` | `DEV_kbd_gen_scancode` → PS/2 |
| RISC-V64 | `machine_simple::init_display` | 80×25 文本 | `disp_refresh` → `text_update_common` → `draw_char` | `host_key` → 16550 |
| ARM64 | 同上 | 80×25 文本 | 同上 | `host_key` → PL011 |
| LoongArch64 | 同上 | 80×25 文本 | 同上 | `host_key` → 16550 |
| LinxISA | 同上 | 80×25 文本 | 同上 | `virt_linx::host_key` → 自定义 UART |

### 16.2 GUI 抽象层

#### 16.2.1 `bx_gui_c` 接口

`gui/gui.h:126`：

```text
bx_gui_c
├─ specific_init()                 后端初始化（窗口/GC/字体/事件源）
├─ dimension_update(x,y,fh,fw,bpp) 窗口/字符尺寸/色深
├─ text_update()                   旧文本 API（x/sdl2/win32/rfb 均为空实现）
├─ draw_char()                     新文本 API（gui.h:156）
├─ graphics_tile_update()          图形 tile
├─ handle_events()                 主机事件泵
├─ flush()                         呈现
├─ palette_change()                后端调色板
├─ set_text_charmap()              VGA 字体表（gui.cc:960）
├─ palette_change_common()         公共调色板保存 + 后端更新（gui.cc:1069）
└─ text_update_common()            公共文本更新调度（gui.cc:1249）
```

`bx_gui_c::init()`（`gui.cc:175`）：

```text
bx_gui_c::init
├─ new_gfx_api = 0
├─ new_text_api = 0
├─ max_xres/max_yres、x_tilesize/y_tilesize
├─ specific_init(argc, argv, BX_HEADER_BAR_Y)
│  ├─ gui/x.cc       XOpenDisplay / 创建窗口 / vgafont / new_text_api=1 (x.cc:927)
│  ├─ gui/sdl2.cc    SDL_CreateWindow / vga_charmap / new_text_api=1 (sdl2.cc:505)
│  └─ gui/win32.cc   GDI 窗口 / new_text_api=1 (win32.cc:769)
├─ create_bitmap() 创建工具栏位图
└─ 返回；后续 dimension_update/show_headerbar
```

#### 16.2.2 文本更新调度

```text
VGA 文本模式 或 machine_simple::disp_refresh
  -> bx_gui->text_update_common(old_text, new_text, cursor, tm_info)   gui.cc:1249
     ├─ new_text_api == 0
     │  -> text_update(old_text, new_text, ...)                         gui.cc:1415
     │     └─ x/sdl2/win32/rfb 均为空实现（兼容占位）
     └─ new_text_api == 1
        -> 逐字符单元计算 fg/bg/font/cursor
           -> draw_char_common() 或 draw_char()                         gui.cc:1374
              ├─ gui/x.cc:1231     XCopyPlane(vgafont[ch])
              ├─ gui/sdl2.cc:520  写 sdl_screen 像素
              └─ gui/win32.cc:1763 GDI DrawBitmap()
```

图形模式：

```text
vgacore 图形更新
  -> bx_gui->graphics_tile_update_common()                              gui.cc:1419
     -> backend graphics_tile_update()
        ├─ gui/x.cc:1261     XPutImage
        ├─ gui/sdl2.cc:580   写 sdl_screen tile
        └─ gui/win32.cc:1850 StretchDIBits
```

#### 16.2.3 `display_library` 选择

```text
bochsrc: display_library: <name>
  -> config.cc:2598 parse display_library
     ├─ win32 且非 Windows
     │  -> config.cc:2604 回退：x / sdl2 / nogui
     └─ SIM->get_param_enum(BXPN_SEL_DISPLAY_LIBRARY)->set_by_name()
  -> main.cc:987 load_and_init_display_lib()
     -> 加载 GUI 插件，bx_gui 指向具体后端
  -> x86:      vgacore.cc:198  bx_gui->init(...)
  -> 非 x86:   machine_simple.cc:441 bx_gui->init(...)
```

### 16.3 x86-64：VGA 设备驱动 GUI

```text
bx_begin_simulation
├─ load_and_init_display_lib()                         main.cc:987
│  └─ 选择/加载 GUI 插件，bx_gui = backend
├─ bx_system.init("x86", "pc")
│  -> bx_machine_init("pc")
│     -> bx_machine_pc_c                              machine/machine_pc.cc
├─ bx_init_hardware()                                 main.cc
│  -> machine->init(mem)
│     -> bx_devices.init(mem)                          iodev/devices.cc
│        -> VGA 设备初始化
│           -> bx_gui->init(...)                      vgacore.cc:198
│              -> bx_gui_c::init                      gui.cc:175
│                 -> specific_init (x/sdl2/win32)
│                 -> create_bitmap / headerbar
└─ bx_system.run()
   -> x86 CPU/设备主循环
      -> bx_devices_c::timer()                        iodev/devices.cc:691
         -> bx_gui->handle_events()
            -> xkeypress / WM_KEYDOWN / SDL_KEYDOWN
               -> bx_machine->host_key()（x86 返回 false）
               -> DEV_kbd_gen_scancode() -> PS/2 键盘
```

x86 文本输出：

```text
guest 写 VGA 文本内存
  -> vgacore 文本更新
     -> bx_gui->set_text_charmap(0/1, charmap)        vgacore.cc:1317/1325
     -> bx_gui->text_update_common(...)               vgacore.cc:1686
        -> draw_char()                                gui.cc:1374
           -> XCopyPlane / sdl_screen / GDI
```

x86 图形输出：

```text
guest VGA 图形写
  -> vgacore graphics_tile_update_common              vgacore.cc:1414 等
     -> backend graphics_tile_update
```

要点：

- x86 有真实 VGA 设备，GUI 窗口由 VGA 设备创建（`vgacore.cc:198`），不是 `machine_simple`。
- 工具栏、状态栏、VGA 图形、鼠标均可用。
- 键盘走 PS/2；非 x86 的 `host_key` 分支在 x86 上返回 false。

### 16.4 非 x86：`machine_simple` 文本控制台

#### 16.4.1 数据结构

`machine/machine_simple.h`：

```text
bx_machine_simple_c
├─ disp_text[80*25*2]       字符 + 属性                         :197
├─ disp_old[80*25*2]        上一帧快照（差异更新）
├─ disp_tminfo              行宽/光标/闪烁等文本信息
├─ disp_cursor_x/y          光标
├─ disp_esc/disp_csi        ANSI/VT 转义解析
├─ disp_ready/disp_dirty    显示就绪/待 flush
├─ uart_rx_buf[64]          16550 RX FIFO                        :169
├─ console_log_fp           logs/bochs-console-<machine>.log    :202
└─ console_putc(ch)         -> console_output(ch)                :75
```

#### 16.4.2 初始化与主循环

```text
bx_begin_simulation
├─ bx_system.init("riscv64/arm64/loongarch64/linxisa", "virt_*")
│  -> bx_machine_init(...)
│     -> bx_machine_simple_c::init(mem)                 machine_simple.cc:38
│        ├─ ram_size / entry / dtb / initrd / cmdline
│        ├─ load_external_firmware()
│        ├─ load_external_initrd()
│        ├─ generate_dtb()
│        └─ init_display()                             machine_simple.cc:76
│           ├─ 创建 logs/bochs-console-<machine>.log
│           ├─ bx_gui->init(..., 1024, 768, 32, 32)    machine_simple.cc:441
│           ├─ bx_gui->dimension_update(640,400,16,8,8) :449
│           ├─ palette_change_common(0..15, VGA palette)
│           ├─ disp_tminfo 初始化
│           ├─ disp_text 填空格
│           └─ disp_refresh() + flush() + disp_ready=true
└─ bx_system.run()
   -> bx_isa_interpreter_c::run()                      cpu/isa.cc:460
      -> step()
      -> 每 0x8000 条指令: machine_->gui_poll()         cpu/isa.cc:465-472
         -> bx_gui->handle_events()                    machine_simple.cc:491
         -> if (disp_pending) disp_refresh()           machine_simple.cc:538
            -> bx_gui->text_update_common(...)
               -> draw_char()
         -> if (disp_dirty) bx_gui->flush()
```

#### 16.4.3 文本输出

```text
guest UART TX（16550 THR / PL011 DR / Linx UART）
  -> machine_simple::write_byte()                      machine_simple.cc:671
     ├─ putchar(v) + fflush(stdout)
     ├─ console_output(v)                               machine_simple.cc:581
     │  ├─ fputc(v, console_log_fp)                     logs/bochs-console-*.log
     │  ├─ 解析 ANSI/VT（CSI K/J/H、OSC）
     │  └─ disp_putc(v)                                 machine_simple.cc:548
     │     ├─ \r / \n / \b / \t / 可打印字符
     │     ├─ 写入 disp_text[off]=ch, disp_text[off+1]=0x07
     │     └─ disp_pending=true；必要时 disp_scroll()
     └─ uart_cmd_watch(v)                               machine_simple.cc:307
```

#### 16.4.4 键盘输入

```text
GUI KeyPress
  -> backend handle_events
     -> xkeypress / SDL_KEYDOWN / WM_KEYDOWN
        -> key_event = BX_KEY_*
        -> if (bx_machine && bx_machine->host_key(key_event))
           ├─ machine_simple::host_key()                machine_simple.cc:376
           │  ├─ 字母/数字/空格/回车/退格/Tab/-./;=
           │  ├─ Shift 大小写处理
           │  └─ uart_rx_push(ch)                       machine_simple.cc:297
           │     -> uart_rx_buf[64] -> uart_update_irq()
           └─ virt_linx::host_key()                     virt_linx.cc:905
              -> linx_rx_buf[256]
        -> else
           -> DEV_kbd_gen_scancode(key_event) -> PS/2
guest 读 UART RBR
  -> machine_simple::read_byte()                        machine_simple.cc:625
     -> 弹出 uart_rx_buf -> uart_feed_cmd()
```

### 16.5 四个非 x86 ISA 的差异

#### 16.5.1 RISC-V64

```text
bx_machine_virt_riscv_c : bx_machine_simple_c
├─ UART 0x10000000（通用 16550）
├─ read_extra/write_extra                           virt_riscv.cc:882/979
│  ├─ PLIC 0x0C000000
│  ├─ CLINT 0x02000000
│  ├─ virtio-mmio blk / rng
│  └─ goldfish RTC
├─ 文本/键盘：完全走 machine_simple 通用路径
└─ 无 VGA / 无鼠标
```

#### 16.5.2 ARM64

```text
bx_machine_virt_arm_c : bx_machine_simple_c
├─ PL011 0x09000000
│  ├─ TX: write_extra DR -> console_putc(v)            virt_arm.cc:899 附近
│  └─ RX: uart_rx_notify() -> pl011_update_irq()       virt_arm.cc:382
├─ GICv2 distributor/CPU interface
├─ host_key -> 通用 FIFO -> uart_rx_notify -> GIC IRQ
└─ 无 VGA / 无鼠标
```

#### 16.5.3 LoongArch64

```text
bx_machine_virt_loong_c / bx_machine_virt_loong_linux_c : bx_machine_simple_c
├─ UART 0x1FE001E0（通用 16550）
├─ virt_loong_linux 仅提供 ram_base/uart_base/normalize_addr（DMW）
├─ 文本/键盘：完全走 machine_simple 通用路径
└─ 无 VGA / 无鼠标
```

#### 16.5.4 LinxISA

```text
bx_machine_virt_linx_c : bx_machine_simple_c
├─ 自定义 UART 0x10000000
│  ├─ TX: write_extra off=0 -> putchar + console_putc  virt_linx.cc:846
│  └─ RX: read_extra off=0/4 -> linx_rx_buf[256]       virt_linx.cc:815
├─ host_key -> linx_rx_buf                             virt_linx.cc:905
├─ LINX_BOCHS_UART_CMD 注入                            virt_linx.cc:788
├─ ACRC syscall / trap 投递
└─ 无 VGA / 无鼠标
```

### 16.6 显示后端实现差异

| 后端 | `new_text_api` | 文本绘制 | 图形绘制 | 事件 |
|---|---|---|---|---|
| `win32.cc` | 1（`:769`） | `draw_char()` GDI（`:1763`） | `graphics_tile_update()`（`:1850`） | Windows 消息（`:1657`） |
| `x.cc` | 1（`:927`） | `draw_char()` XCopyPlane（`:1219`） | `graphics_tile_update()`（`:1249`） | XNextEvent（`:934`） |
| `sdl2.cc` | 1（`:505`） | `draw_char()` 写 surface（`:520`） | `graphics_tile_update()`（`:580`） | SDL_PollEvent（`:618`） |
| `nogui.cc` | — | `text_update()` 空（`:158`） | 空（`:227`） | 无 |
| `rfb.cc` | 1（`:316`） | `draw_char()`（`:359`） | RFB framebuffer | VNC 协议 |

关键差异：

```text
text_update_common
├─ new_text_api=1
│  └─ draw_char
│     ├─ x11:   XCopyPlane(vgafont[ch])                 1-bit 位图
│     ├─ sdl2:  写 sdl_screen 32-bit 像素
│     └─ win32: GDI DrawBitmap
└─ new_text_api=0
   └─ text_update
      ├─ x11:   空实现（x.cc:1242）
      ├─ sdl2:  空实现（sdl2.cc:572）
      ├─ win32: 空实现（win32.cc:1789）
      └─ rfb:   空实现（rfb.cc:387）
```

因此：

- 非 x86 的文本控制台依赖 `new_text_api=1`；若后端未设置，`text_update_common` 会走空 `text_update()`，窗口黑屏。
- VGA 字体来源不同：X11 用 `bx_vgafont` 创建 `vgafont`；SDL2 在 `specific_init` 自加载 `vga_charmap`；Win32 用 GDI 位图；非 x86 不需要 VGA 的 `set_text_charmap`。

### 16.7 GUI 多架构适配关键机制

| 场景 | 位置 | 约束条件 | 处理机制 |
|---|---|---|---|
| X11 Expose 崩溃 | `gui/x.cc:973` | 非 x86 无 VGA，`DEV_vga_redraw_area` 触发 VGA stub | `guest_textmode` 时跳过 VGA 重绘，交给 `draw_char` |
| X11 文本黑屏 | `machine_simple.cc:459`；`gui/x.cc:1349/1372` | 只调用后端 `palette_change`，`palette[]/col_vals` 未更新 | 调用 `palette_change_common`；`flush` 中 `start_update`；private colormap 设置 `col_vals[index]=index` |
| Linux GUI 键盘无输入 | `gui/x.cc:2064`；`gui/sdl2.cc:868/921` | X11/SDL2 未调用 `bx_machine->host_key` | 先 `host_key`，失败再 `DEV_kbd_gen_scancode` |
| `win32` 配置不可用 | `config.cc:2604` | Linux 没有 win32 后端 | 回退 `x` / `sdl2` / `nogui` |
| 串口自动登录需要命令注入 | `machine_simple.cc:307/345/353` | 无 GUI 键盘时无法输入 | `BOCHS_UART_CMD` 分阶段注入（login/Password/shell prompt） |

测试侧：

```text
tools/pytests/gui_harness.py
├─ X11 窗口发现（root -> WM frame -> client child）
├─ XSendEvent 注入 KeyPress/KeyRelease
├─ XGetImage 截图 -> tests/pytest/gui/*.png
└─ 等待 GUI 文本（Password:/shell prompt）

tools/pytests/vga_ocr.py
└─ 读取 gui/font/vga.bitmap.h
   -> 80x25 单元匹配（x86 9 像素，非 x86 8 像素）
   -> 从截图断言登录/命令输出

tools/pytests/test_gui_login.py
└─ 五 ISA GUI 登录测试（--run-gui-login）
```

### 16.8 GUI 关键源码索引

| 文件/方法 | 作用 |
|---|---|
| `gui/gui.h:126` | `bx_gui_c` 接口 |
| `gui/gui.h:156` | `draw_char()` 新文本 API |
| `gui/gui.cc:175` | `bx_gui_c::init()` |
| `gui/gui.cc:960` | `set_text_charmap()` |
| `gui/gui.cc:1069` | `palette_change_common()` |
| `gui/gui.cc:1249` | `text_update_common()` |
| `gui/gui.cc:1374` | `text_update_common()` → `draw_char()` |
| `gui/gui.cc:1415` | 旧 `text_update()` 回退 |
| `gui/gui.cc:1419` | `graphics_tile_update_common()` |
| `gui/x.cc:937` | X11 `handle_events()` |
| `gui/x.cc:1231` | X11 `draw_char()` |
| `gui/x.cc:1261` | X11 `graphics_tile_update()` |
| `gui/x.cc:1334` | X11 `flush()` + `start_update()` |
| `gui/x.cc:1349` | X11 `palette_change()` |
| `gui/x.cc:1827` | X11 `xkeypress()` |
| `gui/x.cc:2064` | X11 `host_key` 路由 |
| `gui/sdl2.cc:520` | SDL2 `draw_char()` |
| `gui/sdl2.cc:618` | SDL2 `handle_events()` |
| `gui/sdl2.cc:868/921` | SDL2 `host_key` 路由 |
| `gui/win32.cc:1657` | Win32 `handle_events()` |
| `gui/win32.cc:1698` | Win32 `host_key` 路由 |
| `gui/win32.cc:1763` | Win32 `draw_char()` |
| `gui/win32.cc:1789` | Win32 `text_update()` 兼容空实现 |
| `iodev/display/vgacore.cc:198` | x86 VGA 创建 GUI 窗口 |
| `iodev/display/vgacore.cc:1317/1325` | VGA 字体表加载 |
| `iodev/display/vgacore.cc:1414` | VGA 图形 tile 更新 |
| `iodev/display/vgacore.cc:1686` | VGA 文本更新 |
| `iodev/devices.cc:691` | x86 GUI 事件泵 |
| `machine/machine_simple.cc:38` | 非 x86 machine 初始化 |
| `machine/machine_simple.cc:76` | 调用 `init_display()` |
| `machine/machine_simple.cc:412` | 非 x86 `init_display()` |
| `machine/machine_simple.cc:441` | 非 x86 `bx_gui->init()` |
| `machine/machine_simple.cc:449` | `dimension_update(640,400,16,8,8)` |
| `machine/machine_simple.cc:491` | `gui_poll()` |
| `machine/machine_simple.cc:502` | `display_expose()` 文本控制台整屏重绘 |
| `machine/machine_simple.cc:538` | `disp_refresh()` |
| `machine/machine_simple.cc:548` | `disp_putc()` |
| `machine/machine_simple.cc:581` | `console_output()` |
| `machine/machine_simple.cc:376` | 通用 `host_key()` |
| `machine/machine_simple.cc:625/671` | 通用 UART read/write |
| `machine/machine_simple.cc:307/345/353` | `BOCHS_UART_CMD` 分阶段注入 |
| `machine/virt_riscv/machine_virt_riscv.cc:882/979` | RISC-V 平台 MMIO |
| `machine/virt_arm/machine_virt_arm.cc:382/730/899` | ARM PL011/GIC |
| `machine/virt_loong_linux/machine_virt_loong_linux.cc` | LoongArch Linux 地址/DTB |
| `machine/virt_linx/machine_virt_linx.cc:788/815/846/905` | Linx UART + 键盘 |
| `cpu/isa.cc:465-472` | 解释器每 32K 指令调用 `gui_poll()` |
| `config.cc:2598/2604` | `display_library` 解析与 win32 回退 |

### 16.9 GUI 验证结果

```text
pytest -q tools/pytests --run-gui-login  = 314 passed, 5 skipped
├─ x86_64-gui      PASS   GUI 截图 720x450（VGA 9 像素字符）
├─ riscv64-gui     PASS   GUI 截图 640x450（8 像素字符）
├─ arm64-gui       PASS   GUI 截图 640x450
├─ loongarch64-gui PASS   GUI 截图 640x450
├─ linxisa-gui     PASS   GUI 截图 640x450
├─ vga13-x/sdl2    PASS   640x450 mode 13h 像素校验 + X11 Expose 重绘
├─ vbe32-x/sdl2    PASS   640x530 VBE 640x480x32 像素校验 + X11 Expose
└─ console-expose  PASS   OpenSBI 文本控制台清窗后重绘
```

产物：

- `tests/pytest/gui/<isa>-gui-login.png`
- `tests/pytest/gui/<isa>-gui-shell.png`
- `tests/pytest/gui/<isa>-gui-result.txt`
- `logs/pytest-gui-*.log`
- `logs/bochs-console-<machine>.log`

### 16.10 GUI 设计风险与后续建议

1. **后端 API 双轨**：`text_update()` 与 `draw_char()` 并存，现代后端普遍只实现后者；新增后端必须设置 `new_text_api=1`，否则非 x86 文本控制台黑屏。
2. **两条初始化路径**：x86 由 VGA 设备创建窗口，非 x86 由 `machine_simple::init_display()` 创建；两处都调用 `bx_gui->init()`，但参数/时序不同，容易遗漏调色板、字体或事件初始化。
3. **非 x86 只有文本控制台**：无 VGA 图形模式、无鼠标、键盘仅支持 ASCII 子集；需要图形/鼠标的平台应新增 machine 或扩展 `machine_simple`。
4. **`console_running()` 语义**：它是 Bochs GUI 调试控制台，不是机器文本控制台；X11 Expose 曾因此误判，后续应引入明确的“machine text console”标志。
5. **日志缓冲**：`console_output()` 仅在换行/128 字节 flush；交互提示（如 `login:`）可能滞留在 `logs/bochs-console-*.log`，测试应同时读取 stdout 或 GUI 截图。
6. **静态 `gui_inited`**：一个进程只初始化一次显示库；同进程切换 machine/ISA 需要重新设计。
7. **显示后端差异**：Win32/X11/SDL2 的字体、调色板、刷新路径不同；新增后端建议先实现 `draw_char` + `dimension_update` + `palette_change_common`，再用五 ISA GUI 测试验证。

### 16.11 Linux 图形与文本显示机制

除 GUI 登录矩阵外，测试套件还包含直接读取窗口像素的显示验证，覆盖以下显示路径：

```text
Linux 显示完善
├─ VGA 核心
│  ├─ vgacore.cc 文本->图形同分辨率切换
│  │  └─ last_fh/last_fw 非零时强制 dimension_update(...,0,0,8)
│  │     → guest_textmode 不再滞留为 true
│  └─ info device vga 增加 CRTC.start_addr/line_offset/last_* 诊断字段
├─ X11 后端
│  ├─ Expose：x86 走 DEV_vga_redraw_area()，非 x86 走 machine->display_expose()
│  ├─ ConfigureNotify：异步 WM resize 后强制整屏重绘
│  ├─ CWBitGravity=NorthWest：resize 保留客户区像素
│  ├─ 字体高度变化也重建 8/9 像素字形位图
│  ├─ 私有 colormap 同步 col_vals[index]
│  └─ flush() 统一解析文本控制台调色板
├─ SDL2 后端
│  ├─ 脏矩形合并：draw_char/graphics_tile_update/in_place
│  ├─ flush() 只上传脏区，整屏时才 SDL_UpdateWindowSurface()
│  ├─ VBE in-place 写入标记脏区（保证 VBE 帧缓冲及时刷新）
│  └─ EXPOSED/SIZE_CHANGED：刷新 SDL_GetWindowSurface 并请求 VGA/machine 重绘
└─ machine_simple 文本控制台
   ├─ display_expose()：失效 disp_old 后整屏重绘
   └─ 保留滚动时整屏重绘（主机位图不会自动滚动）
```

验证入口：

```text
pytest -q tools/pytests/test_gui_display.py --run-gui-login
├─ test_gui_vga13_graphics[x]       640x450，mode 13h 四象限 + Expose 重绘
├─ test_gui_vga13_graphics[sdl2]    同上，SDL2 后端
├─ test_gui_vbe32_graphics[x]       640x530，VBE 640x480x32 四象限 + Expose
├─ test_gui_vbe32_graphics[sdl2]    同上，SDL2 后端
└─ test_gui_machine_console_expose  OpenSBI 文本控制台，清窗后 Expose 重绘
```

测试负载与产物：

- `tests/pytest/display/{vga13,vbe32}-*.img`：512 字节引导扇区 + 1.44 MB 软盘镜像
- `tests/pytest/display/*.png`：窗口像素截图
- `logs/bochsout-display-*.txt`、`logs/bochs-console-*.log`
- 引导负载末尾使用忙循环而不是 `cli; hlt`，保证 Bochs 周期事件泵持续处理 Expose/Configure

已知剩余差异：

- 非 x86 仍只有 80×25 文本控制台，没有 VGA 图形/鼠标
- X11 8bpp 主机色深下 VBE 高彩色模式仍不支持（现代 24/32bpp 桌面不受影响）
- SDL2 文本控制台只支持 8bpp 旧 tile 路径；VBE 走 in-place 新路径

---

## 17. 五 ISA 寻址与内存子系统源码分析

### 17.1 总体结构

五个 ISA 的寻址/内存实现分为三层：

```text
调用者（解释器执行 / 调试器）
├─ 公共虚拟内存 API：bx_isa_interpreter_c
│  ├─ read_virtual/write_virtual        isa.cc:309/327
│  │  └─ 每 4K 页拆分：translate() → machine->read_phys/write_phys
│  └─ fetch_insn                        isa.cc:345
│     └─ read_virtual(pc, BX_MAX_INSN_BYTES)
├─ ISA 私有 MMU
│  ├─ x86：原生 BX_CPU_C 分页/段/TLB
│  ├─ RISC-V：satp + 256 项直接映射 TLB
│  ├─ ARM64：SCTLR/TCR/TTBR + 512 项哈希 TLB
│  ├─ LoongArch：CRMD.DA/PG + DMW + 64 项软件 refill TLB
│  └─ LinxISA：NOMMU fold + legacy MMCONFIG/TCR + 8192 项 TLB
└─ 物理内存
   ├─ machine_simple::read_phys/write_phys   RAM 快路径 + MMIO 字节循环
   └─ virt_* read_extra/write_extra          UART/PLIC/GIC/RTC/virtio
```

共性约束：

- 所有解释器访存都先翻译到物理地址，再由 `bx_machine_c` 访问；
- 页表 walk 的 PTE 读取也走 `machine->read_phys`，因此可以观测页表访问；
- 调试器虚拟观察点在各 ISA 的虚拟访存入口调用 `dbg_va_watch_check()`；
- 物理观察点集中在 `bx_machine_c::debug_watch_check()`。

### 17.2 公共虚拟内存与物理内存

```text
read_virtual(vaddr, buf, len)                 isa.cc:309
├─ len 按 0x1000 页边界切分
├─ translate(vaddr, &paddr)                   ISA 适配器
├─ machine->read_phys(paddr, n, buf)          machine.h:78
└─ 任一页翻译/物理访问失败 → false

write_virtual(vaddr, buf, len)                isa.cc:327
└─ 与 read 对称，调用 machine->write_phys

machine_simple::read_phys(addr, len, buf)     machine_simple.cc:757
├─ 整段落在 RAM：按 64K 块 get_vector + memcpy（快路径）
├─ 否则逐字节 read_byte()：UART/PLIC/GIC/RTC/virtio
└─ debug_mmio_record / debug_watch_check

machine_simple::write_phys(addr, len, buf)    machine_simple.cc:785
└─ RAM 快路径 + MMIO 逐字节 write_byte()
```

注意：公共 `read_virtual` 已经按 4K 拆分，因此**调试器 `x`/`read_virtual` 路径**天然支持跨页；ISA 自己的执行热路径如果没有按页拆分，仍可能出错（见 17.8）。

### 17.3 x86-64：原生分页/段/TLB

```text
BX_CPU_C::access_read_linear(laddr, len, ...)       access.cc:329
├─ 规范化/段检查
├─ translate_linear(tlbEntry, laddr, user, rw)      paging.cc:1259
│  ├─ CR0.PG=0 → 线性地址即物理地址
│  ├─ 4 级 long mode / PAE / legacy 分页
│  └─ 命中 TLB → 直接返回；miss → walk 并填 TLB
├─ 若 len 跨页：第二页再次 translate_linear
└─ 分页错误 → #PF，由 exception.cc 注入

BX_CPU_C::access_write_linear(...)                  access.cc:434
└─ 与读对称，使用 rw=写权限

x86 调试适配器：
bx_isa_x86_c::translate_impl → dbg_xlate_linear2phy   isa_x86.cc:200
bx_isa_x86_c::read_virtual  → bx_dbg_read_linear      isa_x86.cc:208
```

x86 执行热路径不经过 `bx_isa_interpreter_c`，所以公共 4K 拆分仅影响调试器/统一 `x` 视图；CPU 自身在 `access_read_linear`/`access_write_linear` 内完成页拆分。

### 17.4 RISC-V64：satp + 256 项 TLB

```text
load_virt(va, len, out, page_fault, exec)           riscv.cc:755
├─ access = exec ? 2 : 0
├─ 每 4K：translate_addr(cur, access, &pa)
├─ load_u(pa, chunk) → machine->read_phys
└─ 非 exec 时记录 dbg_mem

store_virt(va, len, val, page_fault)                riscv.cc:786
└─ 每 4K：translate_addr(cur, 1, &pa) → store_u

translate_addr(va, access, &pa)                     riscv.cc:831
├─ satp.MODE=0 → bare，恒等映射
├─ Sv39/48/57 → 规范化检查
├─ M 模式：非 MPRV 数据访问/取指 → 绕过翻译
├─ MPRV 数据访问 → 有效特权级取 mstatus.MPP
├─ TLB[tag & 0xFF] 命中 → 权限检查 → pa_page | 页内偏移
└─ miss → 逐级读 PTE（machine->read_phys）→ 叶项权限检查 → 填 TLB
```

关键点：

- 取指通过 `load_virt(..., exec=true)`，必须使用 execute 权限；
- MPRV 下有效特权级不是当前 `priv`，而是 `mstatus.MPP`；
- TLB 只缓存 PPN/权限，ASID/SATP 写入和 `sfence.vma` 都会全刷。

### 17.5 ARM64：TCR/TTBR + 512 项哈希 TLB

```text
mem_read(va, len, v, exec)                          arm64.cc:2216
├─ 每 4K：translate_addr(va+done, exec?2:0)
├─ 物理访问：machine->read_phys(pa, chunk)
└─ 失败 → instr_abort/data_abort

mem_write(va, len, v)                               arm64.cc:2308
├─ 每 4K：translate_addr(..., 1)
└─ 写 reservation 同页失效 + machine->write_phys

translate_addr(va, access, &pa)                     arm64.cc:1112
├─ SCTLR_EL1.M=0 → identity
├─ TLB[(tag*2654435761)>>55 & 511]
│  ├─ tag 命中：AP/UXN/PXN 权限检查
│  └─ 可选 tlb_verify：与实时页表对照
└─ miss → walk_addr

walk_addr(va, access, e, pa)                        arm64.cc:996
├─ VA[55] 选择 TTBR0/TTBR1
├─ TCR.T0SZ/T1SZ → VA bits/起始 level
├─ 读 descriptor（read_phys64）
├─ L1/L2 block（1GB/2MB）或 L3 page
├─ AF/AP/UXN/PXN 检查
└─ 填 TLB：tag、pa_page、page_mask、权限
```

注意：ARM64 TLB 以 VA 页号为 tag；TTBR0/TTBR1/TCR/SCTLR 写入都会全刷 TLB。

### 17.6 LoongArch64：DMW + 64 项软件 refill TLB

```text
read_mem(va, len, val, ok)                          loongarch.cc:1337
├─ 每 4K：translate_addr(cur, LA_ACC_LOAD, &pa)
├─ machine->read_phys(pa, chunk)
└─ 失败 → raise_exception(LA_EXC_ADE)

write_mem(va, len, val, ok)                         loongarch.cc:1372
└─ 每 4K：translate_addr(cur, LA_ACC_STORE) → write_phys

fetch_insn(va, insn)                                loongarch.cc:1407
└─ 每 4K：translate_addr(cur, LA_ACC_FETCH) → read_phys

translate_addr(va, access, &pa)                     loongarch.cc:669
├─ CRMD.DA && !PG → 直接地址
├─ DMW0..3 匹配 VA[63:48] + PLV → 直接映射
├─ 规范化检查（VA[63:48] 符号扩展）
├─ TLB 64 项 tlb_lookup：VPPN/PS/ASID/G
├─ 命中：ELO0/ELO1 的 V/W/PLV/RPLV/NX/NR
│  └─ pa = (ELO & PHYS_MASK & ~page_mask) | (VA & page_mask)
└─ miss → TLBL/TLBS/TLBI 异常，guest 软件写 TLBWR/TLBFILL
```

LoongArch 的页表 walk 由 guest 软件负责；Bochs 只维护 TLB 和权限检查。页大小可以是 4K..48bit，`translate_addr` 使用 `page_mask` 而不是固定 4K 偏移。

### 17.7 LinxISA：NOMMU fold + legacy MMCONFIG walk

```text
rd_mem(addr, len, val)                              linx.cc:2885
├─ 每 4K：translate(cur, &pa)
├─ machine->read_phys(pa, chunk)
└─ 失败 → DATA_EXP

wr_mem(addr, len, val)                              linx.cc:2927
├─ 每 4K：translate(cur, &pa)
├─ machine->write_phys(pa, chunk)
├─ TEXT WRITE/chunkwatch 诊断
└─ 任意 store 清 LR reservation

fetch/fetch16(addr, ...)                            linx.cc:2993/3029
└─ 每 4K：translate(cur, &pa) → read_phys

translate_impl(vaddr, &paddr)                       linx.cc:2210
├─ TCR=0 && MMCONFIG.bit63 → legacy MMU
│  ├─ levels = 3 + MMCONFIG.mode（3..5）
│  ├─ va_bits = 39 + mode*9（qpte 形式未启用）
│  ├─ TLB[((VA>>12) ^ (acc<<20)) & 8191]
│  ├─ 逐级 descriptor：V/leaf/table，L0 叶非法
│  ├─ block 对齐检查 + X/W/R 权限
│  └─ 命中/填 TLB
├─ TCR.MME=1 → TCR 扩展页表模式（当前未实现，报 fault）
└─ 否则 NOMMU：identity + 高半地址 fold
```

Linx 的 TLB tag 包含 `VA`、访问类型 `acc`、`MMTBASE`（TTBR0）；`blk` 字段记录 block size，便于调试。

### 17.8 多架构访存与权限检查要点

1. **RISC-V 取指权限分离**：`load_virt()` 根据 `access = exec ? 2 : 0` 区分数据读与指令取指，确保取指严格检查 PTE 的 X 权限。
2. **RISC-V MPRV 有效特权级**：M 模式设置 `mstatus.MPRV` 后，数据访问进入页表 walk，`tlb_perm_ok()` 以 `mstatus.MPP` 作为 `eff_priv`，TLB 命中与 walk 均按该有效特权级检查 U/S 权限与 SUM 规则。
3. **ARM64 物理访问分块**：`mem_read`/`mem_write` 按页翻译后，按页内 chunk 一次调用 `machine->read_phys/write_phys` 再组装或拆分字节，避免将 2/4/8 字节 MMIO 访问拆成多次逐字节访问，并保留跨页拆分和异常路径。
4. **LoongArch 访存与取指按页拆分**：`read_mem`/`write_mem`/`fetch_insn` 在 4KB 边界拆分，逐页调用 `translate_addr` 后访问物理内存，`fetch_insn` 逐段拼接 4 字节指令，避免跨页时后半段使用错误的物理地址。
5. **LinxISA 访存与取指按页拆分**：`rd_mem`/`wr_mem`/`fetch`/`fetch16` 按 4KB 边界拆分并逐段翻译，适配 2 字节对齐指令在页尾的 4/6/8 字节跨界取指，同时保留 DATA_EXP/INSN_EXP、TEXT WRITE 和 LR reservation 语义。

### 17.9 验证结果

```text
pytest -q tools/pytests
304 passed, 15 skipped

pytest -q tools/pytests --run-linux-boot
309 passed, 10 skipped in 18:29

pytest -q tools/pytests --run-gui-login
314 passed, 5 skipped in 16:58
```

五 ISA GUI/串口自动登录矩阵覆盖 x86-64/RISC-V64/ARM64/LoongArch64/LinxISA 的
完整 Linux 启动、页表翻译、用户态访存和 shell 交互；显示回归覆盖
VGA/VBE 与非 x86 文本控制台。RISC-V GUI 配置屏蔽了 networkd/fsck/
e2scrub 等与登录无关的慢服务，避免宿主机负载导致 getty 延迟。

回归矩阵覆盖以下核心路径：

- RISC-V：取指 X 权限、MPRV 数据访问、Sv39 页表 walk 与用户态执行；
- ARM64：四级页表/TLB、跨页访存、MMIO/UART、用户态登录；
- LoongArch：DMW/TLB、跨页访存、LSX 前后半访问、用户态登录；
- LinxISA：MMCONFIG 页表 walk、跨页取指/访存、官方 Linux 用户态；
- x86-64：原生分页/TLB、VGA 文本/图形与串口登录（对照基线）。
