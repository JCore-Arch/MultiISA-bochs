# LinxISA 指令寻址方式分析
### —— 基于官方资料（github.com/LinxISA / linxisa.github.io）与 LinxISA 官方架构手册 v0.58.6，附 Bochs 后端实现验证数据

> 权威来源：LinxISA 官方架构手册 v0.58.6（linxisa.github.io，
> 从 `isa/v0.58/linxisa-v0.58.json` 自动生成）——特别是 `11_agu.adoc`（地址生成）、
> `16_bru.adoc`（分支）、`14_amo.adoc`（原子）、`05b_regid10_operand_encoding.adoc`
> （操作数命名空间）。文中的"实现注记"来自本仓库 `cpu/linx/linx.cc` 与
> qemu commit-trace 差分对齐的实践经验。

---

## 0. 总览：五类寻址空间

LinxISA 的"寻址"不止内存地址——它把**五类架构资源**都做成了可寻址操作数：

| 空间 | 消费者 | 寻址载体 |
|---|---|---|
| ① 内存 | AGU（LDA/STA） | 8 种官方 `addr_mode`（见 §1） |
| ② 控制流 | BRU + 块头 BSTART | PC 相对 / 寄存器 + 偏移 / 块目标立即数（§2） |
| ③ 系统寄存器 | SSR 指令 | ssrid（12/24 位编码，含 manager bank，§3） |
| ④ 硬件队列 | 所有 T/U 结果操作数 | ClockHands `t#1..t#4` / `u#1..u#4`（=x24..x31，§4） |
| ⑤ 共享/向量寄存器 | RegId10 命名空间 | 10 位：class(5) + index(5)（§4） |

官方寄存器模型口径：**24 个通用寄存器 R0..R23 + 8 个 ClockHands 队列项**
（t#1-4、u#1-4）——普通运算以 24 项 GPR 为基础，队列是架构可见的结果通道。

---

## 1. 内存寻址：官方 8 种 addr_mode（AGU 章节）

官方 uop 分类（`agu_kind`: LDA 148 种 / STA 101 种）为每个访存指令标注
`addr_mode`，全量统计如下：

| addr_mode | 数量 | 语法示例 | 有效地址公式 | 宽度 |
|---|---|---|---|---|
| **BASE_REG** 寄存器偏移 | 43 | `ld [SrcL, SrcR<{.sw,.uw}><<<shamt>]` | `Rs_base + T(SrcR) << shamt` | 32 位 |
| **BASE_IMM** 立即数偏移 | 46 | `ldi [SrcL, simm]` | `Rs_base + sext(simm) × 访问宽度` | 32 位 |
| **UNSCALED** 非缩放立即数 | 16 | `ldi_u [SrcL, simm]` | `Rs_base + sext(simm)`（字节粒度） | 32 位 |
| **PC_REL** PC 相对 | 11 | `ld_pcr [simm17]`、`hl.ld.pcr` | `TPC + sext(simm)` | 32/48 位 |
| **PRE_INDEX** 前变址 | 33 | `hl.ldi.pr [SrcL, simm], ->D0, D1` | 先 `Rs_base += 偏移`，再访存，回写基址 | 48 位 |
| **POST_INDEX** 后变址 | 33 | `hl.ld_po ...` | 先访存，后 `Rs_base += 偏移` | 48 位 |
| **PAIR** 成对访问 | 33 | `hl.ldp ...` | 一次事务访问两个寄存器（128 位对） | 48 位 |
| **LONG** 长立即数 | 19 | `hl.ldi ...` | 24 位扩展偏移的 BASE_IMM | 48 位 |

要点：

1. **寄存器偏移的三种修饰**（官方语法 `<{.sw,.uw}>`）：索引寄存器可先做
   符号扩展（.sw）、零扩展（.uw）或**取负（.neg，编码默认族）**，再左移
   `shamt`。实现中需严格区分：addr 族的 rtype=2 是 `.neg`，
   而 ALU 逻辑族的 rtype=2 是 `.not`（qemu `linx_addr_add_reg` vs
   `linx_srcR_logic`）——混用会使地址产生符号位偏差。
2. **立即数偏移按访问宽度缩放**：`ldi/lwi/lhi/lbi` = `simm12 × 宽度`
   （1/2/4/8），**无符号变体 l*ui 同样缩放**（funct 4-7 也遵循 ×1/2/4/8）——
   因此 `lwui` 同样需执行 ×4 缩放；`l*i_u`（UNSCALED）则始终字节粒度。
3. **前/后变址只存在于 48 位 HL 形式**（Uop-Class: LDA/PRE_INDEX|POST_INDEX），
   且同时有寄存器偏移与立即数偏移子族——这是 Linx 相对 RISC 家族的独有组合。
4. **PC 相对使用 TPC**（temporary PC，块内当前指令 PC），PCR 家族
   （`l*_pcr`/`s*_pcr`/`hl_*）、`prf` 预取都走该模式；store 的 PCR 立即数
   有独立排版（实现 `linx_decode_pcr17_store_imm` 时已逐位核对）。
5. **压缩形式**：`c.lwi/c.ldi/c.swi/c.sdi` = `[SrcL, simm5]`，分别 ×4/×8；
   基础是 24 项 GPR（通常是 sp 相对的小偏移热点）。
6. **对齐与故障**：官方要求"对齐的 little-endian 访问"；跨架构边界访问触发
   memory exception（携带 E_DATA_EC_* 故障码，uaccess fixup 用 FUTO 机制接管）。

## 2. 控制转移寻址（BRU + 块头）

| 形式 | 目标公式 | 备注 |
|---|---|---|
| `j` | `TPC + (simm22 << 1)` | 22 位立即数，**×2**（指令 2 字节对齐） |
| `jr` | `Rs + (simm12 << 1)` | 基址寄存器 + 12 位偏移 |
| `addtpc` | `TPC + (sext20(imm20) << 12)` | **页粒度**重定位原语（编译器用它拼 32/64 位地址） |
| `setret` | `ra = pc + (uimm20 << 1)` | 调用返回地址 |
| `C.BSTART.DIRECT/COND` | `pc + (simm12 << 1)` | 2 字节头，块目标 |
| HL `BSTART.*` | `pc + (simm29 << 1)` | 6 字节头，29 位 |
| `L.BSTART.STD FALL/DIRECT` | `pc + (simm42 << 1)` | 8 字节头，42 位（内核 uaccess fixup 头就是它） |
| `BSTART.COND` | 目标来自 `CARG/BARG` 条件状态 | 条件由 `SETC.*` 写入、块提交消费 |

要点：**所有控制目标都是 2 字节对齐（位移 ×2）**；v0.58.3 起独立的
`B.EQ/B.NE/...` 条件分支被移除——条件只经 `SETC.*`→`BSTART.COND` 表达，
条件状态存在块条件寄存器（BARG.CARG）而非通用寄存器。

## 3. 系统寄存器（SSR）寻址

- **4 字节形式**：`ssrid = main[31:20]`（12 位）；`%SrcL/%RegDst` 选择源/目的
  （GPR 或队列槽）。
- **HL 48 位形式**：`ssrid = hw[15:4] | (main32[31:20] << 12)`（**24 位组合**）；
  `%SrcL = main32[19:15]`、`%RegDst = main32[11:7]`（与 4 字节同相对位置）。
- **2 字节形式**：`c_ssrget`，`ssrid = bits[10:6]` 的 5 位窗口。
- **manager bank**：当 `ssrid & 0xF00 == 0xF00` 时，`bank = (ssrid >> 12) & 0xF`
  选择 ACR bank（内核在 ACR0/ACR1 间搬 BPC/TPC 就靠这个编码）。
- **别名**：0xF0B→BPC_CUR、0xF0C→EBARG、0xF0D→TPC、0xF0E→BPC_TGT
  （trap 上下文搬运的 legacy 别名，与 qemu `linx_legacy_trapsave_alias_*` 定义一致）。

## 4. 队列与共享寄存器空间

### ClockHands 队列（T/U hand）
- `t#1..t#4`（=x24..x27）与 `u#1..u#4`（=x28..x31）——作为
  `%SrcL/%SrcR/%RegDst` 的普通 5 位寄存器号参与编码；编号 1 起为队首
  （`t#1`=x24=tq[0]，已与 qemu 逐值对齐）。
- 写队列 = push（移位）；`ssrget -> t`、`c.addi -> t` 等都是"结果直接进队列"。
- 官方 `RegId10`（10 位命名空间）进一步在向量/块 IO 形式中区分：
  `class=00000` 基标量、`00100..00111` = vt/vu/vm/vn 向量队列、
  `01000` = tile-base（ta/tb/tc/td/to/ts）、`00010` 谓词（index28 = p）。

### 共享 tile 寄存器
- 每核 64 项 `S0..S63`（绝对索引），4 个 PE 共享访问；
  `B.IOS Sx, mask=<PE_MASK>` / `B.IOS mask=..., ->Sx` 绑定源/目的与 PE 掩码
  （PEMode 3 位 → 8 种掩码组合），描述符+载荷原子更新。

## 5. 原子访存的寻址（AMO 章节）

- **LR**：`addr = Rs[SrcL]`，登记保留（官方粒度：**同一 cache line**）。
- **SC**：`addr = Rs[SrcR]`，**值 = Rs[SrcL]——操作数相对 LR 交换了位置**
  （实现时与 qemu `trans_sc_w` 逐字段核对；若方向写反会出现"存地址、
  比数值"的错误）。
- **swap/fetch-op**：`addr = Rs[SrcL]`，`val = Rs[SrcR]`；旧值写回
  `->{t,u,Rd}`（GPR 或队列）。
- **store-op（类 SW.ADD）**：`val = Rs[SrcL]`，`addr = Rs[SrcR]`（无结果寄存器）。
- **CAS**：`old = Mem[Rs[SrcL]]; if old == Rs[SrcR] then Mem = Rs[SrcD]`。
- 排序限定符：`.aq/.rl/.aqrl/.f`（`.f` 仅 store-only 形式；`.aqf/.rlf` 附带
  失败码到目的操作数）。
- 实现注记：qemu 的 AMO 全走 helper 且 commit-trace **不记录 mem 槽**
  （trace 保真度约定，已完成对齐）。

## 6. 取指寻址（变长前缀流）

- 长度判定只看 head：`hw[0]=0` → 2 或 6（`hw[3:0]==0xE`）；`hw[0]=1` →
  4 或 8（`hw[3:0]==0xF`）。
- 6 字节 HL：`raw = hw | (main32 << 16)`；8 字节 L：另取 top16。
- 跨 cache line 的字节拼接发生在流水线 I-F3→I-F4（LinxCore 契约），
  长度判定在 I-F4——这就是 x86 之外第二个"需要长度判定级"的 ISA。

## 7. 与其它四 ISA 的寻址对照

| 寻址形态 | x86-64 | ARM64 | RISC-V | LoongArch64 | LinxISA |
|---|---|---|---|---|---|
| 基址+立即数 | `[base+disp]` | `[Xn,#imm]`（缩放 imm 9/12 位） | `lw rs1,imm`（12 位） | `[rj,si12]` | BASE_IMM（w/缩放）/UNSCALED |
| 基址+索引 | `[base+index*scale+disp]`（scale 1/2/4/8 编码 2 位） | `[Xn,Xm,LSL #s]` | 无（需 add 展开） | `[rj,rk]` | BASE_REG（.sw/.uw/.neg + shamt） |
| PC 相对 | RIP 相对（disp32） | literal `LDR Xn,label` | auipc+addi 序列 | pcaddu 系列 | 原生 PCR 家族（simm17/24 位） |
| 前/后变址 | 无原生（用指令组合） | **pre/post-index `!`** | 无 | 无 | HL.PR/HL.PO（唯一与 ARM 采用相同形式） |
| 成对访问 | 无（用 SSE/LSE 组合） | LDP/STP | 无 | 无 | HL PAIR（128 位对） |
| 控制目标粒度 | 字节 | 4 字节（×4） | 2 字节（压缩） | 4 字节 | **2 字节（位移 ×2）** |
| 特殊操作数空间 | 段/MMX/FP 栈 | 无 | CSR 5 位内嵌 | CSR 14 位 | **SSR 12/24 位 + 队列 + tile(RegId10)** |

观察：**LinxISA 的标量内存寻址面是五者中最宽的**——把 ARM 的前/后变址、
x86 的缩放索引、RISC-V 缺少的索引寻址、以及独有的成对/长立即数**全部提供原生寻址形式**；
控制目标粒度（×2）与 x86（字节）不同、与 ARM/LA（×4）也不同。

## 8. 模拟器实现校验清单

1. addr 族 SrcRType：`.sw=sext32 / .uw=zext32 / .neg / plain`，勿与 ALU 的 `.not` 混用；
2. `l*ui` 立即数偏移按宽度缩放（funct 4-7 同规则）；
3. `l*i_u`（UNSCALED）与 `s*_u` 保持字节粒度；
4. PCR 的 TPC = 当前指令 pc（不是块 pc）；
5. SC 的操作数方向（值=SrcL，地址=SrcR）；
6. 前/后变址的基址回写时点（PR 在访存前、PO 在访存后，且均写回基址寄存器）；
7. 所有控制位移 ×2（含 L.BSTART simm42 的位移拆分 `sext17<<25 | raw[31:7]`）；
8. 跨页访存必须按页拆分并逐页做地址翻译，避免跨页边界访问拼接出错误的物理地址。
