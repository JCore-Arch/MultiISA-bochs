# Bochs 3.1 五 ISA 扩展 UML 类图设计文档

- 分析对象：`MultiISA-bochs/bochs-3.1`
- 文档定位：多架构扩展模块的类结构、继承层次与职责视图
- 图示形式：Mermaid `classDiagram`（文本 UML，可在支持的 Markdown 渲染器中直接显示）+ ASCII 图（纯文本环境备用显示）

> 说明：本文重点覆盖多 ISA 改造引入的核心类、五套 ISA 后端、六套 machine、平台支撑类和调试器协作关系；`iodev/` 中数十个具体设备类只做归类和代表性展示，完整设备清单以源码为准。

---

## 1. 源码结构与分析范围

| 目录/文件 | 作用 | 本文章节 |
|---|---|---|
| `cpu/isa.h`、`cpu/isa.cc` | ISA 抽象、解释器模板基类、注册表、虚拟地址观察点 | 4、5 |
| `cpu/isa_x86.cc` | x86 原生 `BX_CPU_C` 适配器 | 5 |
| `cpu/riscv/riscv.cc` | RISC-V64 解释器 | 5 |
| `cpu/arm/arm64.cc` | ARM64 A64 解释器 | 5 |
| `cpu/loongarch/loongarch.cc` | LoongArch64 解释器 | 5 |
| `cpu/linx/linx.cc` | LinxISA（LX64/32 块模型）解释器 | 5 |
| `machine/machine.h`、`machine/machine.cc` | machine 抽象、注册表、物理观察点 | 4、6 |
| `machine/machine_simple.h/.cc` | 裸机 machine 模板基类（RAM/UART/ELF/文本控制台/MMIO trace） | 6 |
| `machine/machine_pc.cc` | x86 PC machine 适配器 | 6 |
| `machine/virt_*/` | RISC-V/ARM/LoongArch/LinxISA 虚拟平台 | 6 |
| `system.h/.cc` | `bx_system_c` 系统门面 | 4、9 |
| `main.cc` | 启动、GUI 加载、`bx_init_hardware()`、主循环 | 9 |
| `pc_system.h/.cc` | `bx_pc_system_c`：定时器、tick、复位、I/O 端口 | 7 |
| `memory/memory-bochs.h` | `BX_MEM_C` 物理内存与 ROM/RAM 加载 | 7 |
| `iodev/iodev.h` | `bx_devices_c`、`bx_devmodel_c`、设备插件指针 | 7 |
| `gui/gui.h`、`gui/win32.cc` | `bx_gui_c` 显示抽象与 win32 实现 | 7 |
| `gui/siminterface.*`、`gui/paramtree.*` | `SIM` 配置接口、参数树 | 7 |
| `bx_debug/` | 内部调试器（C 风格函数 + 全局 `bx_guard`） | 8 |

---

## 2. 总体分层架构

### 2.1 ASCII 分层图

```text
+----------------------------------------------------------------------------------+
|                          Host / Front-end 层                                      |
|  main.cc        SIM (bx_real_sim_c)      bx_gui_c (win32/sdl/nogui...)            |
|  bx_debug (dbg_main.cc, bx_guard_t, parser/lexer)                                 |
+-------------------------------------------+--------------------------------------+
                                            |
+-------------------------------------------v--------------------------------------+
|                          bx_system_c（Facade 门面）                              |
|             isa_ : bx_isa_c*                 machine_ : bx_machine_c*            |
|             init(arch, machine) / reset() / run() / stop()                        |
+----------------------+---------------------------------------+-------------------+
                       |                                       |
       +---------------v----------------+          +-----------v-------------------+
       |      bx_isa_c（Strategy）      |          |   bx_machine_c（Platform）    |
       |  x86 adapter / interpreter base|          |   pc / virt_riscv / virt_arm  |
       |  RISC-V / ARM64 / LA64 / Linx  |          |   virt_loong / loong_linux    |
       |                                |          |   virt_linx                   |
       +---------------+----------------+          +-------+---------------+-------+
                       |                                   |               |
       +---------------v----------------+          +-------v------+  +-----v--------+
       |  BX_CPU_C (x86 原生执行器)      |          |  BX_MEM_C    |  | bx_devices_c |
       |  非 x86: step()/translate()    |          |  RAM/ROM/MMIO|  | PCI/ISA 设备 |
       +--------------------------------+          +--------------+  +--------------+
```

### 2.2 设计模式映射

| 模式 | 体现 | 目的 |
|---|---|---|
| Facade | `bx_system_c` | 调用方只依赖“系统”，不直接散落访问 ISA/machine 全局对象 |
| Strategy | `bx_isa_c`、`bx_machine_c` | 运行时切换指令集与平台模型 |
| Abstract Factory | `bx_isa_registry_c`、`bx_machine_registry_c` | 架构名/机器名 → 工厂函数，新增后端不改调用方 |
| Template Method | `bx_isa_interpreter_c::run()`、`bx_machine_simple_c::init/read_phys/write_phys` | 公共执行/平台流程固定，子类只填 `step()`、`ram_base()` 等钩子 |
| Adapter | `bx_isa_x86_c`、`bx_machine_pc_c` | 把既有 `BX_CPU_C` / `bx_devices_c` 适配到新接口，保留 x86 原生语义 |
| Dependency Injection | `bx_isa_c(bx_machine_c*)` | ISA 不直接取全局平台，由 `bx_system_c` 注入 |
| Registry | 两个 `entries[16]` 表 | 名字别名、首注册优先、静态内置注册 |

---

## 3. 核心全局对象

源码大量保留 Bochs 原有全局对象；理解类图前先明确这些“单例”。

| 全局对象/指针 | 类型 | 定义位置 | 说明 |
|---|---|---|---|
| `bx_system` | `bx_system_c` | `system.cc:14` | 系统门面对象 |
| `bx_isa` | `bx_isa_c *` | `cpu/isa.cc:19` | 当前 ISA 后端 |
| `bx_machine` | `bx_machine_c *` | `machine/machine.cc:13` | 当前 machine |
| `bx_isa_registry` | `bx_isa_registry_c` | `cpu/isa.cc:18` | ISA 工厂表 |
| `bx_machine_registry` | `bx_machine_registry_c` | `machine/machine.cc:12` | machine 工厂表 |
| `bx_pc_system` | `bx_pc_system_c` | `main.cc:94` | 定时器/tick/复位/I/O |
| `bx_devices` | `bx_devices_c` | `iodev/devices.cc:54` | x86 设备总线/插件 |
| `bx_mem` | `BX_MEM_C` | `memory/memory-bochs.h:241` | 物理内存；`BX_MEM(x)` 宏取地址 |
| `bx_cpu_array` | `BX_CPU_C **` | `cpu/cpu.h:496` | x86 CPU 数组；`BX_CPU(x)` 宏索引 |
| `bx_gui` | `bx_gui_c *` | `gui/gui.cc:51` | 当前 GUI 插件 |
| `SIM` | `bx_simulator_interface_c *` | `gui/siminterface.cc:35` | 配置/参数/日志/退出接口 |

---

## 4. 系统门面与注册表

### 4.1 Mermaid 类图：系统核心

```mermaid
classDiagram
direction TB

class bx_system_c {
  -bx_isa_c* isa_
  -bx_machine_c* machine_
  +init(arch, machine_name) bool
  +reset(type) void
  +run() void
  +run_trace(cpu) void
  +stop() void
  +isa() bx_isa_c*
  +machine() bx_machine_c*
}

class bx_isa_registry_c {
  -entry entries[16]
  -unsigned count
  +add(name, factory) void
  +has(name) bool
  +create(name, machine) bx_isa_c*
  +size() unsigned
  +name_at(i) const char*
}

class bx_machine_registry_c {
  -entry entries[16]
  -unsigned count
  +add(name, factory) void
  +has(name) bool
  +create(name) bx_machine_c*
  +size() unsigned
  +name_at(i) const char*
}

class bx_decoded_insn_c {
  +bx_address pc
  +Bit8u bytes[16]
  +unsigned bytes_len
  +unsigned length
  +unsigned opcode_id
  +Bit64u encoding
  +unsigned flags
  +bx_address target
  +char text[160]
  +char mnemonic[32]
  +clear() void
}

class bx_isa_c {
  <<abstract>>
  #bx_machine_c* machine_
  -dbg_va_watch_t va_watches[16]
  -unsigned va_watch_count
  +name() const char*
  +reset(type) void
  +init() void
  +configure() void
  +run() void
  +request_stop() void
  +cpu_count() unsigned
  +get_ip() bx_address
  +num_regs() unsigned
  +reg_name(n) const char*
  +get_reg(n, val) bool
  +set_reg(n, val) bool
  +translate(vaddr, paddr) bool
  +dump_state() void
  +read_virtual(vaddr, buf, len) bool
  +write_virtual(vaddr, buf, len) bool
  +fetch_insn(pc, buf, max_len) unsigned
  +decode_insn(pc, buf, len, out) unsigned
  +pipeline_step(trace) bool
  +pipeline_supported() bool
  +dbg_last_insn() const bx_decoded_insn_c*
  +dbg_walk_page(vaddr) bool
  +dbg_walk_tlb(vaddr) bool
  +dbg_dump_tlb_all() void
  +dbg_dump_sysregs() void
  +dbg_dump_trap_table() void
  +dbg_disasm(pc, buf, len, text, size) unsigned
  #decode_opcode_id(pc, buf, len, encoding) unsigned
  +dbg_va_watch_add(is_write, addr, len) bool
  +dbg_va_watch_check(addr, len, is_write) bool
}

class bx_machine_c {
  <<abstract>>
  -debug_watch_t watches[16]
  +init(mem) void
  +reset(type) void
  +register_state() void
  +load_firmware(mem) void
  +shutdown() void
  +read_phys(addr, len, buf) bool
  +write_phys(addr, len, buf) bool
  +set_irq(line, type, level) void
  +get_timer(mtime, mtimecmp) bool
  +get_ext_irq(ctx) bool
  +host_key(key) bool
  +get_reset_vector() bx_address
  +get_dtb_address() bx_address
  +get_boot_cmdline() bx_address
  +get_initial_sp() bx_address
  +init_display() void
  +gui_poll() void
  +cpu_idle() void
  +debug_watch_add(is_write, addr, len) bool
  +debug_watch_check(addr, len, is_write) bool
  +debug_mmio_get(...) bool
  +debug_dump_uart(buf, size) void
  +debug_dump_device(name, buf, size) bool
  +debug_irq_record(source, line, type, level) void
  +debug_irq_get(...) bool
}

bx_system_c o-- bx_isa_c : isa_
bx_system_c o-- bx_machine_c : machine_
bx_isa_c --> bx_machine_c : machine_（依赖注入）
bx_isa_registry_c ..> bx_isa_c : create()
bx_machine_registry_c ..> bx_machine_c : create()
```

### 4.2 类职责

| 类 | 职责 | 关键实现 |
|---|---|---|
| `bx_system_c` | 系统门面：选择并持有 ISA/machine；复位、运行、停止 | `init()` **先建 machine，再建 ISA**；`reset()` 硬件复位时同时复位 machine；`run()` 只委托 ISA |
| `bx_isa_registry_c` | 架构名到 ISA 工厂的映射 | 16 项静态表；首注册优先；内置别名 `x86/x86_64`、`riscv64/riscv`、`arm64/aarch64`、`loongarch64/la64`、`linxisa/linx/lx64` |
| `bx_machine_registry_c` | 机器名到 machine 工厂的映射 | 16 项静态表；内置 `pc/i440fx`、`virt_riscv/riscv64`、`virt_arm/arm64`、`virt_loong/loongarch64`、`virt_loong_linux/la64_linux`、`virt_linx/linxisa/linx` |
| `bx_isa_c` | ISA 策略接口 + 调试器后端接口 | 生命周期、执行、寄存器、地址翻译、页表/TLB/系统寄存器/向量表/反汇编、虚拟地址观察点 |
| `bx_machine_c` | 平台策略接口 + 调试器物理观察接口 | 生命周期、物理读写、中断线、启动信息、GUI 钩子、能力注册（PSCI/timer/IRQ controller/syscall shim）；物理观察点表 |

> 关系要点：`bx_isa_c` 持有 `bx_machine_c*`，但 `bx_machine_c` 不反向持有 ISA，避免循环依赖；machine 只提供平台能力，由 ISA 主动调用。

---

## 5. ISA 继承体系

### 5.1 Mermaid 类图：ISA 后端

```mermaid
classDiagram
direction TB

class bx_isa_c {
  <<abstract>>
  +run()*
  +get_ip()*
  +num_regs()*
  +translate()*
}

class bx_isa_interpreter_c {
  <<abstract>>
  #bool halted
  #bool stop_requested
  #const char* dbg_reason
  #bx_address dbg_skip_bp_pc
  +run() void
  +dbg_run_until_event() bool
  +dbg_step_n(count) void
  #reset_impl(type)*
  #step()*
  #must_stop() bool
  #dbg_breakpoint_match() bool
  #dbg_watch_pending() bool
}

class bx_isa_x86_c {
  +configure() void
  +init() void
  +run() void
  +run_trace(cpu) void
  +get_reg(n, val) bool
  +translate(vaddr, paddr) bool
}

class bx_isa_riscv_c {
  -Bit64u x[32]
  -Bit64u f[32]
  -Bit32u fcsr
  -Bit64u pc
  -Bit64u csr_*（M/S 态 CSR）
  -tlb_entry tlb[256]
  -unsigned priv
  +step() void
  +reset_impl(type) void
  +translate_addr(va, access, pa) bool
}

class bx_isa_arm64_c {
  -Bit64u x[31]
  -Bit64u v[32][2]
  -Bit64u pc
  -PSTATE flags
  -EL0/EL1 sysregs
  -TLB
  +step() void
  +reset_impl(type) void
}

class bx_isa_loongarch_c {
  -Bit64u gpr[32]
  -Bit64u fpr[32]
  -Bit64u vreg[32][2]
  -Bit64u csr[LA_CSR_COUNT]
  -la_tlb_entry tlb[64]
  +step() void
  +reset_impl(type) void
  +translate_addr(va, access, pa) bool
}

class bx_isa_linx_c {
  -Bit64u x[32]
  -Bit64u pc
  -Bit64u ssr[4096]
  -block/模板状态
  -MMU TLB
  +step() void
  +reset_impl(type) void
  +translate(vaddr, paddr) bool
  +guest_syscall 协作
}

class BX_CPU_C {
  <<legacy x86 core>>
  +cpu_loop()
  +cpu_run_trace()
  +dbg_xlate_linear2phy()
}

bx_isa_c <|-- bx_isa_interpreter_c
bx_isa_c <|-- bx_isa_x86_c
bx_isa_interpreter_c <|-- bx_isa_riscv_c
bx_isa_interpreter_c <|-- bx_isa_arm64_c
bx_isa_interpreter_c <|-- bx_isa_loongarch_c
bx_isa_interpreter_c <|-- bx_isa_linx_c
bx_isa_x86_c --> BX_CPU_C : 适配/调度
```

### 5.2 解释器模板基类

`bx_isa_interpreter_c` 把“执行控制”固定下来：

- `run()`：`while (!must_stop()) step();`，每 0x8000 步调用一次 `machine_->gui_poll()`。
- `dbg_run_until_event()`：
  1. 每步前用 `dbg_breakpoint_match()` 轮询 `bx_guard.iaddr.lin[]/phy[]`；
  2. 条件断点由 `bx_dbg_eval_condition()` 求值；
  3. 对“发出 `c` 时正好停在当前 PC”的情况跳过一次，保证能继续；
  4. 每步后检查 machine 物理观察点与 ISA 虚拟观察点；
  5. 返回停止原因（`breakpoint` / `watchpoint` / `halted` / `stop requested`）。
- `dbg_step_n(count)`：单步 N 次，命中观察点即返回。
- 子类只需实现 `step()`、`reset_impl()`、寄存器/翻译等 ISA 相关操作。

`bx_isa_templ_c<Traits>` 是该基类之上的 CRTP 骨架（`cpu/isa.h`）：

- `Traits` 为具体后端类（`bx_isa_riscv_c`、`bx_isa_arm64_c`、
  `bx_isa_loongarch_c`、`bx_isa_linx_c`）；
- 模板统一实现 `name()`、`get_ip()`、`translate()`、`reset_impl()`、`step()`，
  分别转调后端的 `isa_name()`、`get_ip_impl()`、`translate_impl()`、
  `reset_backend()`、`step_backend()`；
- 架构状态、指令语义、CSR/MMU 和调试视图仍由后端实现；
- x86 不进入该模板，继续使用 `bx_isa_x86_c` 适配 `BX_CPU_C`。

### 5.3 五个后端对照

| 后端 | 类 | 关键状态 | 地址翻译 | 调试器扩展 | 源文件 |
|---|---|---|---|---|---|
| x86 | `bx_isa_x86_c` | 不保存架构寄存器，直接读写 `BX_CPU(0)`；CPU 数组由 `init()` 创建 | `dbg_xlate_linear2phy()`（仅调试构建） | 通用寄存器仅 `eax..edi, eip` 9 项；页表/IDT 仍走原生命令 | `cpu/isa_x86.cc:32` |
| RISC-V | `bx_isa_riscv_c` | `x[32]`、`f[32]`、`fcsr`、M/S CSR、`priv`、WFI、256 项 TLB | Sv39/48/57 逐级 walk | `page/tlb/info cpu/info idt`、RV64 反汇编 | `cpu/riscv/riscv.cc:345` |
| ARM64 | `bx_isa_arm64_c` | `x[31]`、`v[32][2]`、PSTATE、EL0/EL1 sysreg、generic timer、TLB | 执行路径内部 `translate_addr` 做 stage-1 逐级 walk；调试器 `translate()` 以 access=3 复用同一 walk（忽略 AP/UXN/PXN 权限、保留 descriptor/AF 检查），高虚拟地址 `x/u` 可用；`page/tlb` 通过 `dbg_walk_*` 展示真实页表 | `page/tlb/info cpu/info idt`、A64 反汇编 | `cpu/arm/arm64.cc:38` |
| LoongArch64 | `bx_isa_loongarch_c` | `gpr[32]`、`fpr[32]`、`vreg[32][2]`、CSR 数组、64 项 TLB、timer | DMW/TLB walk | `page/tlb/info cpu/info idt`、LA64 反汇编 | `cpu/loongarch/loongarch.cc:127` |
| LinxISA | `bx_isa_linx_c` | `x[32]`、`ssr[4096]`、块头/BSTART 状态、模板状态、LR/SC、MMU TLB、commit trace | legacy MMU 逐级 walk | `page/tlb/info cpu/info idt`；`u` 覆盖 16/32/48 位常用子集 | `cpu/linx/linx.cc:233` |

### 5.4 工厂函数

| 工厂 | 注册名 |
|---|---|
| `bx_isa_x86_create` | `x86`, `x86_64` |
| `bx_isa_riscv_create` | `riscv64`, `riscv` |
| `bx_isa_arm64_create` | `arm64`, `aarch64` |
| `bx_isa_loongarch_create` | `loongarch64`, `la64` |
| `bx_isa_linx_create` | `linxisa`, `linx`, `lx64` |

注册在 `bx_isa_register_builtin()`（`cpu/isa.cc:58`），由 `bx_isa_init()` 惰性调用。

---

## 6. Machine 继承体系

### 6.1 Mermaid 类图：machine 后端

```mermaid
classDiagram
direction TB

class bx_machine_c {
  <<abstract>>
  +init(mem)*
  +reset(type)*
  +read_phys(addr, len, buf)*
  +write_phys(addr, len, buf)*
  +set_irq(line, type, level)*
  +debug_watch_*()
}

class bx_machine_simple_c {
  <<abstract>>
  #Bit64u ram_size
  #Bit64u entry_point
  #Bit64u dtb_addr
  #Bit64u initrd_addr
  #Bit64u cmdline_addr
  -debug_mmio_t mmio_trace[64]
  -16550 UART 状态
  -80x25 disp_text/disp_old
  -FILE* console_log_fp
  +init(mem) void
  +reset(type) void
  +read_phys(addr, len, buf) bool
  +write_phys(addr, len, buf) bool
  +init_display() void
  +gui_poll() void
  +cpu_idle() void
  +host_key(key) bool
  #ram_base()*
  #uart_base()*
  #machine_name()*
  #build_firmware(ram, n)*
  #generate_dtb() bool
  #read_extra(addr, v) bool
  #write_extra(addr, v) bool
}

class bx_machine_pc_c {
  +init(mem) void
  +reset(type) void
  +load_firmware(mem) void
  +read_phys(addr, len, buf) bool
  +write_phys(addr, len, buf) bool
  +set_irq(line, type, level) void
}

class bx_machine_virt_riscv_c {
  -PLIC/CLINT/RTC/RNG 设备对象
  -virtio-blk
  -SYSCON
  +timer_read()
  +pending(ctx)
  +read_extra()/write_extra()  «仅 SYSCON»
  +generate_dtb()
}

class bx_machine_virt_arm_c {
  -GICv2 设备对象（dist + cpu window）
  -PL011 设备对象
  -virtio-blk
  +call()            «PSCI capability»
  +timer_irq()       «timer capability»
  +cpu_irq_pending() «IRQ controller capability»
  +debug_irq()
}

class bx_machine_virt_loong_c {
  +build_firmware() 自检镜像
}

class bx_machine_virt_loong_linux_c {
  -bool uart_irq_level
  +uart_set_irq()
  +pending(line)     «IRQ controller capability»
  +normalize_addr()
}

class bx_machine_virt_linx_c {
  -ET_REL/ET_EXEC kernel loader
  -FDT
  -UART RX FIFO
  -heap/brk
  +invoke()          «syscall-shim capability»
  +read_phys()/write_phys()
  +host_key()
  +uart_feed_cmd()
}

bx_machine_c <|-- bx_machine_pc_c
bx_machine_c <|-- bx_machine_simple_c
bx_machine_simple_c <|-- bx_machine_virt_riscv_c
bx_machine_simple_c <|-- bx_machine_virt_arm_c
bx_machine_simple_c <|-- bx_machine_virt_loong_c
bx_machine_simple_c <|-- bx_machine_virt_loong_linux_c
bx_machine_simple_c <|-- bx_machine_virt_linx_c
```

### 6.2 模板基类 `bx_machine_simple_c`

它承担“裸机平台公共管线”：

1. **初始化**：读取 `BX_MEM_C::get_memory_len()`，设置 `ram_size/entry_point`；加载外部 firmware/initrd；生成 DTB；把 `platform.bootargs` 复制到 RAM+0x1000；调用 `init_display()`。
2. **物理访问**：`read_phys/write_phys` 先做物理观察点检查；RAM 走 `BX_MEM(0)->get_vector()` 快速路径；非 RAM 逐字节走 `read_byte/write_byte`，再记录 MMIO trace。
3. **设备分发**：`read_byte` 顺序为 RAM → `read_extra()` → 通用 16550 窗口 → `read_extra()`；`write_byte` 对称。
4. **控制台**：UART THR 字节写入 `console_log_fp` 和 80×25 文本缓冲；`console_output()` 过滤 ANSI/VT 转义；`disp_refresh()` 通过 `bx_gui->text_update()` 刷新窗口。
5. **GUI/空闲**：`gui_poll()` 处理事件并 flush；`cpu_idle()` 在 WFI 时保持窗口响应。
6. **键盘**：`host_key()` 把 Bochs 键码翻译为 ASCII，压入 UART RX FIFO。

子类只填 `ram_base()`、`uart_base()`、`machine_name()`、`build_firmware()`，按需覆盖 `generate_dtb()`、`read_extra()/write_extra()`、`normalize_addr()`。

### 6.3 具体 machine 对照

| machine | 类 | 平台特征 | 启动/固件 | 源文件 |
|---|---|---|---|---|
| `pc` / `i440fx` | `bx_machine_pc_c` | 委托 `bx_devices_c`；PIC/PCI/IDE/VGA 等既有设备 | `load_firmware()` 加载 BIOS、可选 ROM/RAM 镜像 | `machine/machine_pc.cc:18` |
| `virt_riscv` | `bx_machine_virt_riscv_c` | CLINT、PLIC、goldfish RTC、virtio-blk/rng、SYSCON | 内置自检或外部 ELF/raw firmware；DTB 生成 | `machine/virt_riscv/machine_virt_riscv.cc:100` |
| `virt_arm` | `bx_machine_virt_arm_c` | GICv2、PL011、generic timer、PSCI、virtio-blk | 内置自检或外部 vmlinuz/initrd；DTB | `machine/virt_arm/machine_virt_arm.cc:151` |
| `virt_loong` | `bx_machine_virt_loong_c` | 仅 RAM + 16550 的最小自检平台 | `build_firmware()` 现场生成 LA64 指令 | `machine/virt_loong/machine_virt_loong.cc:53` |
| `virt_loong_linux` | `bx_machine_virt_loong_linux_c` | UART 16550 @ `0x1fe001e0`，CPU IRQ 2 | 外部 ELF；DMW 地址归一化 | `machine/virt_loong_linux/machine_virt_loong_linux.cc:26` |
| `virt_linx` | `bx_machine_virt_linx_c` | UART 16550 @ `0x10000000`，FDT，Linux syscall 代理 | 识别 ET_REL/ET_EXEC 内核/用户 ELF；初始栈；`LINX_BOCHS_UART_CMD` 注入 | `machine/virt_linx/machine_virt_linx.cc:225` |

### 6.4 工厂函数

| 工厂 | 注册名 |
|---|---|
| `bx_machine_pc_create` | `pc`, `i440fx` |
| `bx_machine_virt_riscv_create` | `virt_riscv`, `riscv64` |
| `bx_machine_virt_arm_create` | `virt_arm`, `arm64` |
| `bx_machine_virt_loong_create` | `virt_loong`, `loongarch64` |
| `bx_machine_virt_loong_linux_create` | `virt_loong_linux`, `la64_linux` |
| `bx_machine_virt_linx_create` | `virt_linx`, `linxisa`, `linx` |

注册在 `bx_machine_register_builtin()`（`machine/machine.cc:129`）。

---

## 7. 平台支撑类

### 7.1 Mermaid 类图：内存/设备/定时器/GUI/配置

```mermaid
classDiagram
direction TB

class BX_MEMORY_STUB_C {
  <<abstract/stub>>
  +init_memory(guest, host, block_size) void
  +get_vector(addr) Bit8u*
  +readPhysicalPage(cpu, addr, len, buf) void
  +writePhysicalPage(cpu, addr, len, buf) void
  +dbg_fetch_mem()/dbg_set_mem()/dbg_crc32()
}

class BX_MEM_C {
  +load_ROM(path, addr, type) void
  +load_RAM(path, addr) void
  +registerMemoryHandlers(...)
  +register_state() void
}

class bx_devmodel_c {
  <<abstract>>
  +init() void
  +reset(type) void
  +register_state() void
  +debug_dump(argc, argv) void
}

class bx_devices_c {
  -io_handler_struct io_read_handlers
  -io_handler_struct io_write_handlers
  +init(mem) void
  +reset(type) void
  +inp(addr, len) Bit32u
  +outp(addr, value, len) void
  +register_io_read_handler(...)
  +register_io_write_handler(...)
  +register_irq(...)
  +gen_scancode(key) void
}

class bx_pc_system_c {
  -timer[BX_MAX_TIMERS] timer
  -unsigned numTimers
  -Bit64u ticksTotal
  +initialize(ips) void
  +register_timer(...) int
  +activate_timer(...) void
  +time_usec() Bit64u
  +time_nsec() Bit64u
  +Reset(type) int
  +inp(addr, len) Bit32u
  +outp(addr, value, len) void
  +set_enable_a20(value) void
}

class bx_gui_c {
  <<abstract>>
  +specific_init(...)*
  +text_update(old, new, ...)*
  +graphics_tile_update(...)*
  +handle_events()*
  +flush()*
  +dimension_update(...)*
  +create_bitmap(...)*
}

class bx_win32_gui_c {
  +specific_init(...)
  +text_update(...)
  +handle_events()
  +flush()
}

class bx_simulator_interface_c {
  <<interface>>
  +get_param(name) bx_param_c*
  +get_param_num(name) bx_param_num_c*
  +get_param_string(name) bx_param_string_c*
  +get_param_bool(name) bx_param_bool_c*
  +get_param_enum(name) bx_param_enum_c*
  +set_notify_callback(func, arg) void
}

class bx_real_sim_c {
  +get_param(...)
  +quit_sim(code) void
}

class bx_object_c
class bx_param_c
class bx_param_num_c
class bx_param_bool_c
class bx_param_enum_c
class bx_param_string_c
class bx_param_filename_c
class bx_list_c

BX_MEMORY_STUB_C <|-- BX_MEM_C
bx_devices_c o-- bx_devmodel_c : 管理设备插件
bx_pc_system_c --> bx_devices_c : inp/outp 转发
bx_gui_c <|-- bx_win32_gui_c
bx_simulator_interface_c <|-- bx_real_sim_c
bx_object_c <|-- bx_param_c
bx_param_c <|-- bx_param_num_c
bx_param_num_c <|-- bx_param_bool_c
bx_param_num_c <|-- bx_param_enum_c
bx_param_c <|-- bx_param_string_c
bx_param_string_c <|-- bx_param_filename_c
bx_param_c <|-- bx_list_c
```

### 7.2 关键说明

- `BX_MEM_C` 继承 `BX_MEMORY_STUB_C`，全局实例为 `bx_mem`；`BX_MEM(x)` 宏展开为 `(&bx_mem)`。
- `bx_devices_c` 不是每个设备一个子类，而是**设备容器**（自身继承 `logfunctions`，不继承 `bx_devmodel_c`）：内部有 I/O handler 链表、IRQ 表、PCI 总线，以及 `pluginCmosDevice/pluginDmaDevice/pluginPicDevice/...` 指针和对应 stub 对象。具体设备（`bx_pic_c`、`bx_pit_c`、`bx_hard_drive_c`、`bx_vga_c`、`bx_keyb_c` 等）继承 `bx_devmodel_c` 或 `bx_pci_device_c`，通过插件注册。
- `bx_pc_system_c` 是 Bochs 的“节拍器”：维护 `BX_MAX_TIMERS` 个定时器槽、`ticksTotal`、`time_usec/time_nsec`；`Reset()` 调用 `bx_system.reset()` 和 `bx_machine->reset()`；`inp/outp` 转发到 `bx_devices_c`。
- `bx_gui_c` 是显示插件抽象；`gui/x.cc`（`bx_x_gui_c`）、`gui/sdl2.cc`（`bx_sdl2_gui_c`）与 `gui/win32.cc`（`bx_win32_gui_c`）分别为 Linux X11、SDL2 与 Windows 窗口后端，另有 `bx_nogui_gui_c`、`bx_term_gui_c` 等。
- `bx_simulator_interface_c` 是配置/参数/日志/退出接口，`bx_real_sim_c` 为具体实现，全局 `SIM` 指向它；参数体系为 `bx_object_c → bx_param_c → num/bool/enum/string/filename/bytestring/list`。

---

## 8. 内部调试器协作视图

调试器不是纯类继承结构，而是“C 风格命令前端 + 全局断点表 + 两个后端接口”的协作。

### 8.1 ASCII 协作图

```text
+-------------------------------+          x86（原生语义）
| bx_debug / dbg_main.cc        |------------------------------>+----------------------+
|  bx_dbg_native_x86()          |                               | BX_CPU_C             |
|  parser/lexer (bx_parser.*)   |                               | regs/page/IDT/crc... |
|  bx_dbg_eval_condition()      |                               +----------------------+
|                               |
|                               |          非 x86（统一后端）
|                               |------------------------------>+----------------------+
|                               |                               | bx_isa_c             |
|                               |                               | regs/translate       |
|                               |                               | page/tlb/sysreg/disasm|
|                               |                               | dbg_run/step         |
|                               |                               +----------+-----------+
|                               |                                          |
|                               |                               +----------v-----------+
|                               |                               | bx_machine_c         |
|                               |                               | read/write_phys      |
|                               |                               | watch/MMIO/UART      |
|                               |                               +----------------------+
|  bx_guard_t                   |          断点/条件
|  iaddr.vir/lin/phy[]          |<---------------------------------------------+
+-------------------------------+                                             |
                                                                              |
                                     解释器每步轮询 ----------------------------+
```

### 8.2 调试器数据/接口类

```mermaid
classDiagram
direction LR

class bx_guard_t {
  +unsigned guard_for
  +ibreak iaddr
  +bool interrupt_requested
  +report irq/a20/io/dma
  +async irq/dma
}

class ibreak {
  +vbreak vir[BX_DBG_MAX_VIR_BPOINTS]
  +lbreak lin[BX_DBG_MAX_LIN_BPOINTS]
  +pbreak phy[BX_DBG_MAX_PHY_BPOINTS]
  +unsigned num_virtual/num_linear/num_physical
}

class bx_dbg_utility {
  <<utility>>
  +bx_dbg_native_x86() bool
  +bx_dbg_eval_condition(condition) bool
  +bx_dbg_isa_disassemble(from, lines, bytes) void
  +bx_dbg_get_symbol_or_reg_value(name, val) bool
}

class bx_isa_c
class bx_machine_c

bx_guard_t *-- ibreak
bx_dbg_utility ..> bx_isa_c : 非 x86 后端
bx_dbg_utility ..> bx_machine_c : 物理内存/观察点
bx_dbg_utility ..> bx_guard_t : 断点/条件
```

### 8.3 分派规则

- `bx_dbg_native_x86()`：当 `bx_isa == NULL` 或 `bx_isa->name()` 为 `"x86"` 时返回真；否则所有通用命令走 `bx_isa`/`bx_machine`。
- **寄存器**：`r/info cpu` → `num_regs/reg_name/get_reg`；`set $reg` → `set_reg`。
- **内存**：`x` 经 `bx_isa->translate()` 后由 `bx_machine->read_phys()` 读取；`xp` 直接物理读；`setpmem/loadmem/writemem` 对称。
- **机器级视图**：`page/tlb/info tab` → `dbg_walk_page/dbg_walk_tlb/translate`；`info tlb` → `dbg_dump_tlb_all`；`info cpu` → `dbg_dump_sysregs`；`info idt/ivt` → `dbg_dump_trap_table`；`u` → `dbg_disasm`；`info device plic|clint|rtc|gic|pl011|virtio|irq` → `bx_machine_c`/machine 子类。
- **观察点**：`watch` → `bx_machine` 物理观察点表（16 项）；`vwatch` → `bx_isa` 虚拟观察点表（16 项）；解释器每步后检查两者。
- **条件断点**：`lb/pbreak ... if "expr"` 的字符串保存在 `bx_guard_t` 中，由 `bx_dbg_eval_condition()` 在命中地址时求值；`$reg/$pc` 经 `bx_dbg_get_symbol_or_reg_value()` 解析为 ISA 寄存器或符号。
- **x86 专用命令拦截检查**：`creg/dreg`、`info gdt/ldt/tss`、`modebp`、`vmexitbp` 等在非 x86 下打印 “only available for the x86 backend”。

---

## 9. 启动与运行时序

### 9.1 启动时序（ASCII）

```text
main
  |
  +-> bx_begin_simulation()
        |
        +-> load_and_init_display_lib()          // 加载 win32/sdl/nogui...
        |      -> bx_gui
        |
        +-> SIM->get_param_string("platform.arch")
        +-> SIM->get_param_string("platform.machine")
        |
        +-> bx_system.init(arch, machine)
        |      |
        |      +-> bx_machine_init(machine)      // machine 先建
        |      |      -> bx_machine_registry.create()
        |      |      -> bx_machine
        |      |
        |      +-> bx_isa_init(arch, bx_machine) // ISA 注入 machine
        |      |      -> bx_isa_registry.create(arch, machine)
        |      |      -> bx_isa
        |      |
        |      +-> bx_isa->configure()           // x86: CPU/APIC 数量
        |
        +-> bx_init_hardware()
        |      |
        |      +-> bx_pc_system.initialize(ips)
        |      +-> BX_MEM(0)->init_memory(...)
        |      +-> bx_system.machine()->load_firmware(BX_MEM(0))
        |      +-> bx_system.isa()->init()
        |      |      -> x86: 创建 BX_CPU_C 数组
        |      |      -> 解释器: 初始化 CSR/TLB 等
        |      +-> bx_system.isa()->sanity_checks()
        |      +-> bx_system.isa()->register_state()
        |      +-> bx_system.machine()->init(BX_MEM(0))
        |      |      -> simple machine: RAM/UART/ELF/DTB/init_display
        |      +-> bx_system.machine()->register_state()
        |      +-> bx_pc_system.Reset(BX_RESET_HARDWARE)
        |             -> bx_system.reset()
        |                  -> isa->reset()
        |                  -> machine->reset()（仅硬件复位）
        |
        +-> while (!kill_bochs_request)
               bx_system.run()
                 -> isa->run()
                      -> x86: cpu_loop()/SMP quantum
                      -> 解释器: while (!must_stop()) step()
```

### 9.2 单条指令的运行时协作（解释器后端）

```text
ISA::step()
  |
  +-> 取指: machine->read_phys(pc, ...)
  |      -> debug_watch_check(fetch)
  |      -> RAM 快速路径 / read_extra() / UART
  |
  +-> 译码/执行
  |      |
  |      +-> 访存: translate(va) -> machine->read_phys/write_phys(pa)
  |      |      -> 物理观察点检查
  |      |      -> MMIO trace 记录（非 RAM）
  |      |
  |      +-> 虚拟观察点: bx_isa::dbg_va_watch_check(va, len, rw)
  |      |
  |      +-> 系统指令: CSR/CSR 写、WFI、SMC/HVC、ECALL/ACRC
  |             -> timer/irq/psci/syscall capability
  |
  +-> 中断检查: timer_capability()/irq_capability()
  |      -> raise_trap()/take_pending_interrupt()
  |
  +-> 调试检查（调试模式）: dbg_breakpoint_match()/dbg_watch_pending()
```

### 9.3 控制台输出路径（非 x86 GUI）

```text
guest store -> UART THR -> machine_simple::write_byte()
   -> console_output(ch)
       -> console_log_fp（bochs-console-<machine>.log）
       -> ANSI 过滤 -> disp_putc -> disp_text[80*25*2]
   -> gui_poll() -> disp_refresh()
       -> bx_gui->text_update(disp_old, disp_text, ...)
       -> bx_gui->flush()
```

---

## 10. 扩展点与设计约束

### 10.1 新增 ISA

1. 继承 `bx_isa_interpreter_c`（或直接继承 `bx_isa_c`）。
2. 实现 `name/reset_impl/step`、`get_ip/num_regs/reg_name/get_reg/set_reg/translate/dump_state`。
3. 按需覆盖 `dbg_walk_page/dbg_walk_tlb/dbg_dump_tlb_all/dbg_dump_sysregs/dbg_dump_trap_table/dbg_disasm`。
4. 在访存路径调用 `dbg_va_watch_check()`。
5. 提供 `bx_isa_xxx_create(bx_machine_c*)` 工厂，并在 `bx_isa_register_builtin()` 增加名字/别名。
6. 若需要平台中断/定时器，查询 `timer_capability()`/`irq_capability()`；
   PSCI/ACRC 分别查询 `psci_capability()`/`syscall_capability()`。

### 10.2 新增 machine

1. 优先继承 `bx_machine_simple_c`（裸机 RAM+UART 场景）。
2. 实现 `ram_base/uart_base/machine_name/build_firmware`。
3. 按需覆盖 `generate_dtb/read_extra/write_extra/normalize_addr/uart_set_irq/debug_extra_devices`。
4. 需要特殊启动协议时覆盖 `init/reset`，但应调用基类。
5. 提供工厂并在 `bx_machine_register_builtin()` 注册名字/别名。
6. x86 类平台可直接继承 `bx_machine_c`，委托 `bx_devices_c`/`BX_MEM_C`。

### 10.3 调试器扩展

- 新机器级视图：在 `bx_isa_c` 增加虚函数，在 `dbg_main.cc` 增加命令分派。
- 新观察点类型：复用 `bx_isa_c` VA 表或 `bx_machine_c` PA 表，注意 `suppress` 计数避免调试器自身访问误触发。
- 新反汇编：实现 `dbg_disasm()`，返回指令长度；返回 0 时上层回退 `.word`/原始字节。
- 修改 `bx_parser.y`/`bx_lexer.l` 后必须重新生成并保留两个后处理（parser.cc 末尾 `#endif`、parser.h 的 `bxlval extern "C"`）。

### 10.4 当前设计约束

- 解释器后端默认单核：`bx_isa_c::configure()` 设 `bx_cpu_count = 1`；x86 适配器单独覆盖 SMP 调度。
- `bx_machine_simple_c` 职责较宽（RAM 分发、UART、文本控制台、MMIO trace、键盘），新增复杂设备时建议通过 `read_extra/write_extra` 或独立设备对象拆分。
- 非 x86 后端通过独立的 `snapshot_state()` 实现快照保存与恢复，未走上游 x86 的 `register_state()` 树。
- x86 适配器的通用寄存器视图只覆盖 9 个 legacy 寄存器，完整 x86 调试仍走原生命令。
- 调试器仍是函数式 + 全局 `bx_guard`，不是完全面向对象；但通过 `bx_dbg_native_x86()` 实现了清晰的双路径分流。
- LinxISA 反汇编覆盖常用 16/32/48 位子集；设备 dump 覆盖 PLIC/CLINT/GIC/RTC/PL011/virtio。

---

## 11. 文件—类映射表

| 文件 | 主要类/接口 |
|---|---|
| `cpu/isa.h/.cc` | `bx_isa_c`、`bx_isa_interpreter_c`、`bx_isa_registry_c` |
| `cpu/isa_x86.cc` | `bx_isa_x86_c` |
| `cpu/riscv/riscv.cc` | `bx_isa_riscv_c` |
| `cpu/arm/arm64.cc` | `bx_isa_arm64_c` |
| `cpu/loongarch/loongarch.cc` | `bx_isa_loongarch_c` |
| `cpu/linx/linx.cc` | `bx_isa_linx_c` |
| `machine/machine.h/.cc` | `bx_machine_c`、`bx_machine_registry_c` |
| `machine/machine_simple.h/.cc` | `bx_machine_simple_c` |
| `machine/machine_pc.cc` | `bx_machine_pc_c` |
| `machine/device.h/.cc` | `bx_device_c`、`bx_device_bus_c`、`bx_physmem_c`、`bx_irq_sink_c`、`bx_storage_c` |
| `machine/virt_devices.h/.cc` | `bx_plic_c`、`bx_clint_c`、`bx_goldfish_rtc_c`、`bx_virtio_mmio_rng_c` |
| `machine/arm_devices.h/.cc` | `bx_gicv2_c`、`bx_gic_line_sink_c`、`bx_pl011_c` |
| `machine/virtio_mmio.h/.cc` | `bx_virtio_mmio_blk_c`、`bx_file_storage_c` |
| `machine/capability.h` | `bx_capability_c` 家族（IRQ/timer/PSCI/syscall） |
| `machine/state.h` | `bx_state_visitor_c` |
| `machine/snapshot.h/.cc` | `bx_snapshot_save()` / `bx_snapshot_load()` / `bx_snapshot_supported()` |
| `machine/virt_riscv/machine_virt_riscv.cc` | `bx_machine_virt_riscv_c` |
| `machine/virt_arm/machine_virt_arm.cc` | `bx_machine_virt_arm_c` |
| `machine/virt_loong/machine_virt_loong.cc` | `bx_machine_virt_loong_c` |
| `machine/virt_loong_linux/machine_virt_loong_linux.cc` | `bx_machine_virt_loong_linux_c` |
| `machine/virt_linx/machine_virt_linx.cc` | `bx_machine_virt_linx_c` |
| `system.h/.cc` | `bx_system_c` |
| `bochs.h` | `BX_CPU(x)`、`BX_MEM(x)` 等全局宏 |
| `main.cc` | 启动流程、`bx_init_hardware()`、主循环 |
| `pc_system.h/.cc` | `bx_pc_system_c` |
| `memory/memory-bochs.h` | `BX_MEMORY_STUB_C`、`BX_MEM_C` |
| `iodev/iodev.h`、`iodev/devices.cc` | `bx_devmodel_c`、`bx_devices_c`、设备 stub |
| `gui/gui.h`、`gui/win32.cc` | `bx_gui_c`、`bx_win32_gui_c` |
| `gui/siminterface.h/.cc` | `bx_simulator_interface_c`、`bx_real_sim_c` |
| `gui/paramtree.h/.cc` | `bx_object_c`、`bx_param_c` 家族、`bx_list_c` |
| `bx_debug/debug.h` | `bx_guard_t`、断点结构、调试器声明 |
| `bx_debug/dbg_main.cc` | 调试器命令分派、非 x86 路由、`bx_dbg_isa_disassemble()` |

---

## 12. 结论

当前 Bochs 3.1 的五 ISA 改造形成了清晰的三层结构：

1. **系统门面层**：`bx_system_c` 统一持有 ISA 与 machine，调用方不再直接依赖具体架构。
2. **策略层**：`bx_isa_c` 与 `bx_machine_c` 通过抽象工厂注册、通过依赖注入协作。
3. **适配/复用层**：x86 通过 `bx_isa_x86_c`、`bx_machine_pc_c` 复用既有 `BX_CPU_C`、`bx_devices_c`、`BX_MEM_C`、`bx_pc_system_c`；非 x86 通过 `bx_isa_interpreter_c` + `bx_machine_simple_c` 共享执行/平台管线。

这种设计使得“新增一个 ISA”和“新增一个 machine”都只需要实现少量纯虚钩子并注册工厂，不需要修改主循环和调试器主分派；同时 x86 原生语义被完整保留。主要技术债集中在：解释器单核假设、非 x86 后端快照通过独立 `snapshot_state()` 实现而未走上游 x86 的 `register_state()` 树、`bx_machine_simple_c` 职责偏宽，以及更多平台设备寄存器观测等未完成项。
