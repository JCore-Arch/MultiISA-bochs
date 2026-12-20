# 五种指令集对比分析
### —— x86-64 / ARM64 / RISC-V / LoongArch64 / LinxISA
### —— 视角：ISA 规格差异 × 对模拟器实现的影响 × 本仓库 Bochs 后端实现现状

> 数据来源：本仓库 `bochs-3.1` 真实实现（行数为当前源码实测）、各 ISA 官方规范、
> 以及 LinxISA 与官方 qemu 91,633 行指令级对齐过程中积累的第一手证据。

---

## 1. ISA 规格总表

| 维度 | x86-64 | ARM64 (AArch64) | RISC-V (RV64) | LoongArch64 | LinxISA (LX64/32) |
|---|---|---|---|---|---|
| **编码** | 变长 CISC，1–15 字节，前缀堆叠 | 定长 32 位 | 定长 32 位 + 2 位压缩子集 | 定长 32 位 | **变长 2/4/6/8 字节**（2B 压缩 + 4B 主 + 6B HL 前缀流 + 8B L. 长形式） |
| **通用寄存器** | 16 × 64 位（含 rsp/rbp 特化） | 31 × 64 位（x31=0） | 32 × 64 位（x0=0） | 32 × 64 位（r0=0） | 32 × 64 位 + **T/U 双硬件队列**（x24–x27 / x28–x31，push/pop 是架构语义） |
| **特权模型** | Ring 0–3 + IOPL + MSR 群 | EL0–EL3 + SP_ELx | M/S/U 三级 + mstatus | PLV0–3 + CRMD | **ACR0/ACR1 双环** + CSTATE/ECSTATE + SSR 分库（0xF00/0x1F00 bank） |
| **MMU** | 4/5 级页表（CR3、PCID、EPT） | VMSA：TTBR0/1+TCR+MAIR，stage1/2 | satp + Sv39/48（3 级） | **DMW 直映射窗口 + 软件 TLB refill** | TTBR0/1+TCR+MMCONFIG，**5 级 walk（levels=3+(mmcfg&3)）**+ TLB 管理指令（tlb_ia/iv/iall） |
| **中断/异常** | APIC(LAPIC+IOAPIC) → IDT 向量 | GICv2/v3（SGI/PPI/SPI）+ generic timer | PLIC（外部）+ CLINT（核内）+ mideleg 委派 | 内建 CPUIC + ESTAT.IS 位 | **EVBASE 向量 + 陷阱帧协议**（save_context/restore_level1_state/ACRE 返回）+ TRAPNO/TRAPARG SSR + FUTO fixup |
| **原子/内存序** | LOCK 前缀 + **TSO 强序** | LSE 原子（LDADD 等）+ LDXR/STXR + 弱序 | LR/SC + AMO + RVWMO 弱序 | LL/SC + AM* 系列强访 | LR/SC + **swap/fetch-op（add/and/or/xor/smax/smin/umax/umin）+ CAS** |
| **执行块模型** | 无（线性流 + 分支预测概念） | 无 | 无 | 无 | **BSTART/BSTOP 显式执行块**——块头声明退出类型（FALL/DIRECT/COND/CALL/ICALL/RET），块体直线执行到头提交；**对模拟器是架构语义而非优化** |
| **系统寄存器访问** | MSR (RDMSR/WRMSR) | MRS/MSR 编码内嵌 | CSR 指令 + 4096 空间 | CSR 指令 | **ssrget/ssrset/ssrswap** + 2B/4B/6B 三形态 + manager bank 编码 |
| **Linux 启动协议** | BIOS/UEFI → 16 位实模式入口 → 64 位跳板 | Image 加载 2MB 对齐，x0=DTB，PSCI 多核 | OpenSBI(M 态)→内核(S 态)，a0=hartid a1=DTB | 内置 DTB，a1=cmdline | **tramp=(ram-8)、sp=(tramp-64K)、fdt 顶部布局**，a1=fdt，earlycon=stdout-path |

## 2. 各 ISA 对模拟器实现的核心挑战

### x86-64 — 挑战：语义广度
变长解码（前缀互斥规则、modrm/sib、rex/vex/evex）、段机制（含实模式/保护模式兼容）、
TSO 内存序在乱序解释中的隐含正确性。在本工程中可直接复用上游资产——Bochs 原生
`BX_CPU_C` 是经过长期演进的成熟 x86 实现，仅以 356 行 Adapter（`isa_x86.cc`）接入。

### ARM64 — 挑战：系统状态面宽
A64 本体规整（定长、正交），但 Linux 所需的系统面很大：VMSA 属性模型
（MAIR/S2AP 权限合成）、GICv2 的 4 种中断类型与优先级、generic timer 多计时域、
PSCI SMC 约定、SIMD/FP 惰性启用 trap。5,464 行 A64 后端已实现 LSE 原子、AT 地址探测与
VMSA 页表映射，支持启动 Debian 6.12 内核完成 initramfs 登录；完整 systemd
路径仅受 KPTI 高地址跳板页表映射限制。

### RISC-V — 挑战：规范清晰但时序敏感
ISA 本身最易实现（规范即伪代码），2,711 行即含 RV64IM+A+Sv39。
难点在**周边协议**：OpenSBI 移交接力（a0/a1 约定）、mideleg 委派后 S 态中断
及时序（mtime 与 SIP.MTIP 同步）、PLIC claim/complete 的电平语义。
实现注意点：RV64 W 宽度原子**必须符号扩展**（Linux ticket lock 依赖位 31）、
16550 中断模型不完整会卡死 tty 写路径。

### LoongArch64 — 挑战：软件 TLB 与窗口映射
LA64 的 MMU 是**软件 refill**（模拟器要精确模拟 TLB 异常→软件填表→重执行），
叠加 DMW 直映射窗口与 PG/DA 位交互（DA 仅在 PG=0 时表示直映射）。
CSR 地址空间需按完整 14 位索引寻址以避免 0x1FF 掩码造成 FWPS/DMW1 别名。硬件页大小可选
16KB 时页表项标志位会延伸到 bit12 以下，TLB 合成需 `ELO & ~((1<<PS)-1)`。

### LinxISA — 挑战：全面且独有（五者中实现复杂度最高）
1. **前缀流变长编码**：2B 压缩组按 `低 4 位 + bits[5:4]` 双级选择；6B HL =
   `hw | main32<<16`，字段用 decodetree `start:width` 语法从 48 位 raw 抽取
   （%RegDst=raw[27:23]、%SrcL=raw[35:31] 等）——与 4B 同名字段位置不同；
2. **执行块模型**：BSTART/BSTOP 不是优化提示而是**架构语义**——体内头有
   三特例（B.CATR 注释对 / uaccess fixup 头（8B 带 target）/ CALL 前奏），
   默认=提交挂起块（DIRECT 跳 brtarget），分隔符与 fixup 头仅一字节形态之差；
3. **T/U 队列**：c.addi/SEXT 等把结果推入硬件队列，后续指令弹出消费——
   队列内容跨指令传递，是差分对齐中最隐蔽的分歧源；
4. **SSR 分库**：同一编号在 ACR0/ACR1 bank 语义不同，内核陷阱进出靠
   hl.ssrget/ssrset 在 bank 间搬运 BPC/TPC；
5. **陷阱帧协议**：EVBASE→save_context（存寄存器+ssrget 四连）→C handler→
   restore_level1_state→ACRE(rra=1) 恢复——任何一环错位都表现为连续嵌套异常。

## 3. 本仓库 Bochs 后端实现现状对比

| 指标 | x86-64 | RISC-V | ARM64 | LoongArch64 | LinxISA |
|---|---|---|---|---|---|
| CPU 后端 | BX_CPU_C（原生，3 万+ 行） | 2,711 行 | 5,464 行 | 2,616 行 | 5,633 行 |
| 机器模型 | machine_pc（桥接原生设备） | 734 行 | 680 行 | 124 行(+_linux 99 行) | 1,138 行 |
| 指令集覆盖 | 完整 | RV64IM+A | A64 子集 | LA64 主子集 | **全助记符** |
| 特权/MMU | 完整 | S-mode+Sv39 | EL1/EL0+stage1 | CSR+TLB/DMW | 双环+5 级 walk+TLB 缓存 |
| Linux 深度 | Debian 13 + GUI 登录 | Debian 13 + systemd GUI 登录 | Debian 6.12 + initramfs 登录 | Linux 6.16 + initramfs 登录 | Linux 6.18 + initramfs 登录 |
| 验证方法 | 镜像回归矩阵 | 自检+镜像回归 | 自检+earlycon | 自检+镜像 | **qemu commit-trace 差分**（当前 91,633 行指令+内存流逐行一致） |
| 关键实现要点 | 原生完整模型 | W 原子符号扩展、跨页访存、16550 中断、virtio 寄存器序 | SIMD 比对、CLREX 语义 | CSR 别名、DA/PG、TLB PPN 对齐 | 见 §4 语义对齐项 |

## 4. LinxISA 差分验证的关键语义对齐项

通过 qemu commit-trace 分类 diff（HARD=控制流/访存分歧、HARD-WB=真实寄存器
分歧、SOFT-WB=wb 保真度差异、SOFT-SEED=rng-seed 数据差异）重点校验并对齐以下语义：

| # | 关键语义项 | 所属层级 |
|---|---|---|
| 1 | fret/fexit 帧恢复顺序（先写 sp 再恢复） | 模板语义 |
| 2 | ALU `.not/.neg` 修饰符区分（避免 CSTATE 链条被写 0） | SrcRType 语义 |
| 3 | 缩放访存 funct4-7 偏移（`lwui` 同样 ×4） | 编码细节 |
| 4 | c_addi/SEXT 的 wb 语义（T 推送是否记写回） | trace 保真度 |
| 5 | 块分隔符头与 uaccess fixup 头（仅 8B/2B 形态之差） | **块模型语义** |
| 6 | AMO 行不记 mem（qemu helper 约定） | trace 保真度 |

经验小结：对公开规范尚在演进的新指令集，与官方参考模拟器做逐指令差分是可靠的
语义对齐路径；trace 的 wb/mem 分类设计能把"架构状态分歧"与"日志记录粒度差异"分开，
减少排查伪差异的时间。

## 5. 实现难度综合评估

```
实现难度（本仓库实测，1=最易 5=最难）：

  规范清晰度    x86 ██████──────  RISC-V ██████████  ARM ████████────  LA ███████─────  LX ████────────
  系统面宽度    x86 ██████████  RISC-V ██████──────  ARM █████████───  LA ███████─────  LX ████████────
  解码复杂度    x86 ██████████  RISC-V ██████──────  ARM ██████──────  LA ██████──────  LX ██████████
  内存/MMU      x86 █████████─  RISC-V ███████─────  ARM █████████───  LA ██████████   LX █████████───
  中断/陷阱     x86 █████████─  RISC-V ███████─────  ARM ██████████   LA ███████─────  LX ██████████
  文档可得性    x86 ██████████  RISC-V ██████████  ARM █████████───  LA ███████─────  LX ████────────(依赖 qemu)
```

- **规范驱动型**（RISC-V/ARM/LA）：ISA 规范 + 内核源码即可推进，差分可选；
- **参考实现驱动型**（LinxISA）：规范文档不足，**官方 qemu 是唯一规范**，
  commit-trace 差分从"验证手段"升级为"开发前置依赖"；
- **成熟资产型**（x86）：Bochs 原生实现直接复用，改造成本最低。

## 6. 对架构演进的反馈

1. LinxISA 的**块模型**是五者中唯一有架构化执行块的 ISA——
   `bx_exec_engine_c`（单步/块缓存双引擎）应优先以 LinxISA 验证块缓存路径；
2. LinxISA 的**SSR 分库 + 陷阱帧协议**说明"能力接口"需要允许
   ISA 自定义控制器语义（EVBASE 陷阱协议 ≠ GIC ≠ PLIC ≠ APIC）；
3. 差分验证（cosim）覆盖了 6 类核心边界语义——
   应升级为覆盖全部 ISA 的核心子系统；
4. 各 ISA 机器模型的 UART/中断控制器实现互不相通（16550 出现两种实现）——
   佐证设备总线的必要性。

## 7. 补充维度

### 7.1 上下文切换粒度（对快照设计直接有用）

| ISA | 切换/快照需保存的内容 | 实现注记 |
|---|---|---|
| x86-64 | GPR + RFLAGS + RIP + XSAVE 状态包（AVX-512 时 1KB+） | x86 走原生 Bochs，快照沿用其设施 |
| AArch64 | X0-X30 + SP + PSTATE + V0-V31（SVE 时 Z 按 VL） | 已建模标量与 128 位 FP/SIMD（`v[32][2]` + FPCR/FPSR）并纳入快照，SVE 未建模 |
| RISC-V | x0-x31 + pc + 按需 f/v（mstatus.FS/VS 脏位门控） | 脏位门控=`register_state` 可按需裁剪 |
| LoongArch | r0-r31 + f0-f31 + LSX/LASX（与 FPR 物理复用） | 复用语义需在同一状态上区分两种视图 |
| LinxISA | **GSTATE（全局）+ 当前 BSTATE（块私有，脏才存）** | 对应快照设计的 isa 级登记：全局寄存器/SSR 与块临时态分层序列化 |

### 7.2 向量/SIMD/Tile 状态与谓词

| ISA | 向量寄存器 | 宽度 | 掩码/谓词 |
|---|---|---|---|
| x86-64 | XMM/YMM/ZMM 0-31 | 128/256/512 固定 | AVX-512 K0-K7 |
| AArch64 | V0-V31（NEON）/ Z0-Z31（SVE） | 128 固定 / 可变长 | SVE P0-P15 |
| RISC-V | v0-v31（RVV） | VLEN 实现定义 | 掩码存 v0（无独立掩码堆） |
| LoongArch | v0-v31（LSX 128）/ x0-x31（LASX 256） | 与 FPR 物理复用 | 无独立掩码 |
| LinxISA | **VGPR（块内向量）+ Tile S0-S63（块间共享）双层** | 由 SizeCode 形状描述 | **PRED 谓词命名空间兼作通道掩码**（RegId10 class=00010） |

### 7.3 调用返回与 PC 状态约定

| ISA | PC | 返回地址 | 栈指针 | 条件/标志 |
|---|---|---|---|---|
| x86-64 | RIP（CALL 隐式压栈） | 隐栈 | RSP=GPR | RFLAGS 隐式写 |
| AArch64 | PC 不可直写 | X30=LR | SP 独立 | PSTATE/NZCV 按需 |
| RISC-V | pc CSR 视图 | x1=ra（ABI） | x2=sp（ABI） | 无标志寄存器 |
| LoongArch | — | r1=ra | r3=sp | FCC+比较写 GPR |
| LinxISA | **BPC（块间）+ TPC（块内）两级** | **ra=x10（SETRET/前奏约定）** | **x1** | **无标志寄存器；条件经 SETC.\*→BARG.CARG，PRED 为 SIMT 掩码** |

