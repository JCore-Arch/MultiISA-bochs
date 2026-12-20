# 五种指令集的微架构流水线对比分析
### —— x86-64 / ARM64 / RISC-V / LoongArch64 / LinxISA 逐级流水线对照

> 本文是 [bochs-5isa-microarchitecture.md](bochs-5isa-microarchitecture.md) 的流水线专题深化。
> LinxISA 部分使用 LinxCore v0.58 管线阶段规范（linxisa.github.io）；其余 ISA 的公开芯片
> 数据为业界文献近似值（标注 ≈），对比重点在**结构差异**而非精确数字。

---

## 1. 总览：五种代表性核的流水线形态

### x86-64 —「双路前端 + 深窗乱序」（Golden Cove / Zen4 近似，≈19-20 级）

```
取指:  分支预测 → 取指队列 → 预解码(标记变长边界) → ┬→ 传统解码器(6宽)
                                                  └→ μop cache(8宽,命中绕过解码)
解码:  μop 融合 → 6 宽 alloc/rename (RAT+FreeList)
派发:  6 宽 → 分布式调度器 (ALU×5, AGU×3…)
发射:  ≈12 宽 issue
执行:  ALU 1c / 乘法 3c / 分支解析 → 恢复
访存:  3 Load + 2 Store (load: TLB→L1D→...)
提交:  512 项 ROB 顺序退休，精确异常
```

要点：**变长解码是稀缺资源**——μop cache 在稳态下承担 70%+ 取指带宽；
TSO 使 store 退休/可见序需要额外保序逻辑。

### ARM64 —「定长红利 + 极宽前端」（Apple Firestorm 近似，≈14-16 级）

```
取指:  TAGE 预测 → 8 宽取指 → 8 宽解码（定长 4B 直接切分，无预解码!）
重命名: 8 宽 → ROB ≈630 项（行业最深）
派发/发射: 8+ 宽，多种执行单元
访存:  3-4 Load / 2 Store
提交:  超宽退休
```

Cortex-X4 类似但略窄（≈10 宽取指/6 宽解码）。**定长 ISA 允许"不预解码、
直接 8 路切分"**——这是 x86 无法采用的前端形态。

### RISC-V —「规范最简，谱系最宽」

顺序端（U74/C910，5-8 级）：
```
取指(F0-F1) → 译码 → 顺序发射(双发射) → ALU/LSU(1-2) → 提交（无 ROB/重命名）
```
乱序端（香山 XiangShan 近似，≈13 级）：
```
F0-F3 取指(带 ITLB/L1I 流水化) → 6 宽解码 → 6 宽 rename → 4-6 宽 issue
→ 256 项 ROB → 精确提交
```
要点：**同一 ISA 下 5 级到 13 级都能跑同一 Linux**——微架构自由度最大的样本。

### LoongArch64 —「4 宽乱序 + SMT2」（LA664 近似，≈14 级）

```
取指(4宽) → 解码(4宽) → 重命名 → 派发 → 6-8 宽发射
→ 整数/向量/访存(2 LS) → 256+ ROB 提交（SMT2: 每周期线程仲裁）
```
特有点：**软件 TLB refill** 把 MMU 缺失变成"异常+软件填表+重执行"的
流水线事件（refill 路径计入机器周期）；DMW 窗口在地址级并联合成。

### LinxISA / LinxCore v0.58.1 —「块序双前端 OoO」（契约精确）

```
I-SIDE（指令侧）:
  I-F0(PC/STID/epoch, 同时发起 I+B 两侧请求)
   → I-F1(ITLB ∥ L1I 并行查找)
   → I-F2(汇合校验; ITLB miss→前端局部 replay，不冲刷后端)
   → I-F3(整线捕获, 字节对齐, 不定长)
   → I-F4(定 2/4/6/8 长度 → 拼 64 位记录; 只预解码 BSTART/BSTOP!)
   → Instruction Buffer(最多 4 条同 STID 记录 → D1)
B-SIDE（块/分支侧，独立背压，与 I-SIDE 非锁步）:
  B-F0(L0/NLP + GHR/GHRQ/RAS 快照) → B-F1(uBTB/RAS) → B-F2(PBTB/BTB/BIM)
   → B-F3(短/中历史 TAGE + IBTB) → B-F4(长历史 TAGE/循环预测/最终仲裁)
   仲裁优先级: B-F4>B-F3>B-F2>B-F1>B-F0>顺序; 方向覆盖: loop>长TAGE>短TAGE>BIM>static

后端:
  D1(全量译码+拆分/融合识别; 遇第二个新块边界停组) → D2(操作数/资源/边界元数据)
   → D3(标量 P + 本地 T/U 队列物理重命名; 分配 RID/BID)
   → S1(发布 rename/MapQ) → S2(入 IQ) → S3/IQ(驻留/可唤醒)
   → P0[可选预选] → P1(每 STID 选最老就绪) → I1(RF 读端口仲裁) → I2(操作数选择, 取消点)
   → E1..E6（bru_e2 解析; ld_e4 数据; E5 load resolve(命中/缺失/重放分类); E6 RF 保持）
   → W1..W3（bypass/RF 写/可见龄）
   → ROB → R0..R4（R2 发布 CMT/FLS; R4 恢复重启）
基线宽度: fetch 4 / dispatch 4 / issue ≤4 / commit ≤4 / LSU 1
```

**LinxCore 采用独特的双前端流水线**：I-SIDE 负责指令流取指与变长拼接，B-SIDE 负责块边界识别
与多级分支预测；**BSTART/BSTOP 在 I-F4 级完成预解码**，块标识（BID）从 D3 级起
贯穿 ROB、发射与提交，使执行块成为流水线的核心调度单元。

---

## 2. 逐级对照表

| 流水段 | x86-64 | ARM64 | RISC-V | LoongArch | **LinxCore** |
|---|---|---|---|---|---|
| 取指 | 预测+预解码+μop cache | 8 宽定长直接切分 | F0-F3，ITLB/L1I 流水化 | 4 宽 | **I-F0..F4 五级**；B-F0..F4 多级预测并行 |
| 指令定长 | 译码级判定（开销最高） | 定长 4B | 2B/4B 低位判定 | 定长 4B | **I-F4 级定长（2/4/6/8 拼接）** |
| 译码 | 变长→μop（6 宽） | 6-8 宽 | 4-6 宽 | 4 宽 | **D1 全量译码（含拆/融识别），只在 I-F4 预解码 BSTART/BSTOP** |
| 重命名 | RAT | RAT | RAT | RAT | **标量 P + T/U 队列物理重命名**（队列也进重命名域） |
| 派发/发射 | 6 派发/12 发射 | 8+ | 4-6 | 6-8 | **D3→S1→S2→S3→P1（每 STID 最老优先）→I1→I2，≤4** |
| 执行 | ALU1c/多单元 | 多单元 | 多单元 | 多单元 | E1..E6 坐标制；bru_e2 解析、ld_e4 数据 |
| 访存 | 3L+2S | 3-4L+2S | 1-2 LS | 2 LS | **LSU=1**；完整 load resolve（E5 命中/重放分类）+ miss 取消重发 |
| 提交 | ROB 顺序退休 | 超宽退休 | ROB | ROB（SMT2） | **R0..R4；R2 处 CMT/FLS 语义事件；BROB 按块提交（BID）** |
| 恢复粒度 | 指令级 flush | 指令级 | 指令级 | 指令级 | **身份限定 inner flush（STID/epoch/checkpoint）+ typed restart + canonical prune（块级恢复）** |
| 深度(近似) | ≈19-20 级 | ≈14-16 级 | 5(顺序)-13(乱序) | ≈14 级 | 规范按阶段坐标命名（I 5+D 3+S 3+I 2+E/W+R 域），未规定固定级数 |

## 3. 流水线关键机制的差异根源

### 3.1 为什么 x86 必须有 μop cache，Linx 必须有 B-side
- x86：变长 + 前缀 → 并行切分不可能 → 缓存"已解码结果"绕开重复解码；
- Linx：长度判定在 I-F4（第五级）才完成 → 分支/块目标预测若也放在 I 侧会
  被长度判定拖慢 → **把预测器阵列（6 级 TAGE 金字塔）放到独立的 B-side**，
  与 I-side 通过解耦通道交换 identity-qualified 请求/响应/取消——B-F4 的
  仲裁优先级表（B-F4>…>sequential）就是这套双前端的"规格书"；
- ARM/RV/LA：定长 → 取指即切分，预测器常规放在前端头部即可。

### 3.2 恢复模型的代差：指令级 vs 块级
传统核：分支误预测 → flush 整个流水线到某个指令边界。
LinxCore：三类恢复并存——
1. **前端局部 replay**（ITLB miss，I-F2 级内局部重放，不碰后端）；
2. **inner flush**（带 STID/epoch/checkpoint 身份，只冲指定线程/代）；
3. **canonical prune**（B-F4 最终预测权威，恢复不可变 GHR/RAS 快照）。
这种"身份限定恢复"是 SMT + 双前端 + 块模型联合逼出的设计。

### 3.3 访存流水：通道宽度 vs 解析深度
- x86/ARM：通过扩大访存通道宽度（3–4 路 Load）提升访存吞吐；
- LinxCore：基线采用单 LSU（LSU=1），侧重精细的多级访存状态解析——E4 数据返回、E5 命中/缺失/
  异常/重放分类、E6 寄存器堆可见保持；依赖未就绪 Load 的微操作保持在途，
  缓存缺失时取消流水副本并重新调度，以完备的单通道解析状态机保障块序内存模型。

### 3.4 块是流水线的核心调度单元
- D1：遇到第二个新块边界就停止组（块不跨 decode group）；
- D3：BID 分配 + 写入块边界标记；
- 提交：BROB（块级 ROB）与指令 ROB 并行——CMT/FLS 在 R2 按块语义发布；
- trace：block_bid/block_uid 是退休可见元数据（普通 ISA 只有指令级）。

## 4. 与软件/模拟器的接口面

| 流水线机制 | 软件可见吗 | 模拟器要不要建模 |
|---|---|---|
| 流水线深度/宽度 | 否 | 否（仅影响时序性能，不影响架构正确性） |
| μop cache / TAGE | 否 | 否 |
| 块提交点（Linx） | **是**（陷阱 BPC/队列状态/精确异常点） | **必须**（解释器的 commit_block 语义） |
| T/U 队列内容 | **是** | **必须**（差分对齐高发区） |
| LR/SC 保留集粒度 | 是（ISA 允许区间） | 必须（顺序解释器取最简单合法实现） |
| 软件 TLB refill（LA） | 是（异常+软件路径） | 必须（解释器模拟 refill 异常） |
| 自修改代码一致性（x86） | 是 | 必须（写失效钩子） |

## 5. 本仓库 Bochs 后端的"零级流水线"对照

解释器把五核流水线折叠成一次 C++ 调用链（以 LinxISA 为例）：

```
真实 LinxCore 流水线          →  bx_isa_linx_c 解释器
I-F0..F4(取指/定长/预解码)    →  fetch16/fetch + 长度分类(step_impl 头部)
B-F0..F4(预测/块边界)         →  begin_header/open_block（块语义直接执行，无需预测）
D1-D3(译码/重命名/分配)        →  step_impl 内的 switch 解码 + 直接写架构寄存器
S/IQ/P/I1-I2(调度/发射)        →  顺序执行（无调度器）
E1-E6/W1-W3(执行/bypass)      →  C++ 表达式求值，结果立即可见
ROB/R0-R4(提交/恢复)           →  commit_block / deliver_trap + ACRE
BROB(块提交)                  →  open/commit_block 状态机（逐个复现可见语义）
```
正确性判据：**最终架构状态与该 ISA 任何合法微架构一致**。因此解释器
不需要建模深度/宽度/预测，但块提交点、队列值、提交可见序必须逐位对齐——
这正是 LinxISA 差分验证中 6 类关键对齐项（块分隔符头、AMO trace、wb 语义等）都
落在"流水线可见语义"层面的原因。

## 6. 结论

1. **x86 的流水线被编码复杂度定义**（预解码+μop cache），**ARM 的被定长
   红利放大**（8 宽直切），**RISC-V 的谱系最宽**（5 级到 13 级同跑 Linux），
   **LoongArch 的被软件 TLB 特化**；
2. **LinxISA/LinxCore 是唯一围绕"执行块"重构流水线的设计**：双前端
   （I-side 指令流 + B-side 预测金字塔）、块级恢复（type restart/prune）、
   块级提交（BROB/BID）、T/U 队列进重命名、LSU=1 换解析深度——
   五个机制的每一个都能在其它四家中找到"没有对应物"的空白；
3. 对模拟器而言，流水线差异最终浓缩成一张**可见语义清单**（§4 表格）：
   只需在解释器中精确复现清单条目，其余全部合法省略——这就是
   2.6-5.6K 行/后端（含调试与反汇编扩展）能跑真实 Linux 的根据。
