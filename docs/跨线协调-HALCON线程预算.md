# 跨线协调 — HALCON 线程预算只在工位线程生效（算法线 → 架构线 / 引擎线，抄送界面线）

> 2026-09-19，算法线发起。用户 09-19「压到 ms 级，半导体最在意 TT」那一轮里量出来的。
> **这份文档的目标是：你们不用问我任何问题就能判断要不要改、怎么改。** 有答不上的地方是我没写清楚，直接找我。
>
> 我**没有动**任何线程预算相关的代码——这份是把实测与缺口交过来，改不改、怎么改归你们。

## 0. 一句话

架构 §9 说「HALCON 自动并行线程数按预算分配：`工位数 × 每工位线程数 ≈ 物理核数`」，
实现确实照做了，**但 `tsp_thread_num` 是线程私有的设置，而全项目只有工位线程设了它**。
另外三条同样在跑 HALCON 算子的线程（UI 主线程的模板训练、本地试跑、批量跑图）都没设，
各自用的是全局 `thread_num`——在本机是 16。于是最坏情况下三份「以为自己独占 16 核」的
HALCON 任务同时抢 16 个核。

## 1. 事实（都核过，附出处）

### 1.1 架构怎么说

`docs/superpowers/specs/2026-09-02-quartz-architecture-design.md` §9 原文：

> HALCON 自动并行线程数按预算分配：`工位数 × 每工位线程数 ≈ 物理核数`，`HalconEngine` 在每条工位线程起始时设置。

### 1.2 实现确实照做了

| 位置 | 做什么 |
|---|---|
| `src/10应用/SolutionAssembler.cpp:81` | `halconThreadsPerStation(n) = QThread::idealThreadCount() / n`，最小 1 |
| `src/01视觉内核/StationRunner.cpp:22` | 每条工位线程起始时 `HalconEngine::setThreadNum(...)` |
| `src/02引擎/HalconEngine.cpp:99` | `set_system('tsp_thread_num', n)` |

### 1.3 但 `tsp_thread_num` 是**线程私有**的

HALCON `set_system` 文档对这个键的原文：

> Sets the number of threads used by the automatic operator parallelization (aop) of HALCON.
> The number includes the calling thread and is restricted to the number of processors for efficiency reasons.

它只影响**调用它的那条线程**之后发出的算子（键名的 `tsp` 就是 thread specific pool）。
没设过的线程用全局 `thread_num`。本机实测进程缺省值：

```
processor_num         = 16
thread_num            = 16
tsp_thread_num        = -1      # -1 = 没单独设，跟随全局
parallelize_operators = "true"
```

### 1.4 全项目只有一处设它

```
$ grep -rn "setThreadNum" --include=*.cpp src/ | grep -v HalconEngine.cpp
src/01视觉内核/StationRunner.cpp:22 : ...     ← 工位线程，唯一的生产调用点
src/tests/TestSimCamera.cpp:218     : ...     ← 用例
```

## 2. 缺口①：另外三条线程也在跑算子，都没设

| 线程 | 在跑什么 HALCON | 出处 | 现在用几个线程 |
|---|---|---|---|
| **UI 主线程** | 模板训练（`create_generic_shape_model` 等）——`NodeSetupController` 提交 `trainRequest` → `Solution::setParam` → 算子 `applyParams` 里建模 | `NodeSetupController.cpp` / `NodeSetupWindow.cpp` 都**没有** `moveToThread`，槽就在 UI 线程执行 | 全局 16 |
| **`LocalFlowRunner` 工作线程** | 「试跑一帧」「运行到此」跑的是真算子 | `src/07适配层/LocalFlowRunner.h:5`（`QThread` + `moveToThread`）；该文件里 `setThreadNum` 出现 **0** 次 | 全局 16 |
| **`BatchRunner` 工作线程** | 批量跑几百张图 | `src/07适配层/BatchRunner.h:4`（`start()` 异步） | 全局 16 |

架构 §9 的线程表里，UI 那一行写的是「只显示，按定时器降频」。U1-d 加了本地试跑、
模板训练之后，这一行已经不成立了——**UI 侧现在会跑真算子**，而线程预算这一套没跟着覆盖过去。

HC2 的设计（`docs/superpowers/specs/2026-09-13-quartz-hc2-display-outlet-design.md:144`）
防过同类问题（"HALCON 重采样在工作线程与算子线程抢核"），结论是「显示线程数固定 1，
且 HALCON 线程预算按 §9 已有分配」——但那条只管住了显示线程，上面这三条不在它的射程内。

**最坏情形**：产线在跑（工位线程 16）+ 工程师在界面里批量跑图（16）+ 同时点训练（16），
三份 HALCON 任务各自以为独占 16 核。

## 3. 缺口②：`idealThreadCount()` 是**逻辑**核，架构写的是**物理**核

`SolutionAssembler.cpp:82` 用的是 `QThread::idealThreadCount()`，它返回**逻辑**处理器数；
而 `SolutionAssembler.h:72` 对这个函数的注释写的是「物理核数 / 工位数」，架构 §9 写的也是物理核数。

本机 i9-12900HX 是 **16 物理 / 16 逻辑**，两者恰好相等，所以这个偏差一直没暴露。
换一台开了超线程的机器（例如 8 物理 / 16 逻辑），预算会是架构本意的**两倍**。

要按架构的字面意思走，Qt 没有现成 API，得走 `GetLogicalProcessorInformationEx`
（Windows）或读 `Win32_Processor.NumberOfCores`。

## 4. 我的实测：**四线程就饱和**，这会影响你们怎么定预算

20 MP（5472×3648）真图，模型区域 2136×2086，8 层金字塔，只改 `tsp_thread_num`：

| 线程数 | 训练(ms) | 高斯7(ms) | 全幅查找(ms) | 限域查找(ms) |
|---:|---:|---:|---:|---:|
| 1 | 326 | 11.8 | 9.1 | 7.5 |
| 2 | 329 | 7.2 | 6.4 | 5.5 |
| 4 | 326 | 6.2 | 6.1 | 5.0 |
| 8 | 327 | 5.0 | 6.3 | 5.4 |
| 16 | 326 | 5.3 | 7.0 | 5.4 |

三条结论：

1. **查找的并行收益只有 1.45×，且 4 线程就到顶**；8/16 没有进一步收益，16 还略退
   （线程池调度开销）。
2. **高斯滤波收益 2.4×，同样 4 线程饱和**。
3. **训练完全不并行**——线程数从 1 到 16 纹丝不动，326 ms 是单线程成本。

对预算的含义：**「工位数 × 每工位线程数 ≈ 核数」这条公式在多工位下恰恰是对的**
（4 工位 × 4 线程 = 16，正好落在饱和点）；单工位跑满 16 只是算子吃不下，不是错。
真正的问题是**工位以外那三条线程不在预算之内**。

## 5. 建议（三选一，我倾向 B）

**A. 什么都不改，只写进文档。**
理由：单工位现场，工程师通常不会在产线跑着的时候批量跑图。
代价：一旦发生就是节拍抖动，而且现场很难归因——p99 变差，日志里什么都看不出来。

**B（推荐）. 给 `HalconEngine` 加一个「非工位线程」的预算入口，三处线程入口各调一次。**
- `HalconEngine::setThreadNum` 已经是现成的，只是没人在那三处调；
- 预算取值有实测依据：工位给 4 就饱和，其余线程给 2 足够（见 §4），总量不超核数；
- 改动点三处，都在 `07适配层` / `09界面` 的线程入口，不碰 abi、不升版本。

**C. 进程级把全局 `thread_num` 降到保守值，工位线程再单独提上去。**
优点是一处改完全覆盖（任何忘了设的线程都被兜住）；缺点是全局设置会影响到测试与脚本，
而且 `thread_num` 与 `tsp_thread_num` 的覆盖关系要先验一遍（我没验过，别照抄）。

顺带一条**给界面线**的观察（不是缺口，是体验）：20 MP 的模板训练是 **326 ms 且完全不并行**，
而它跑在 UI 线程上——点一次「训练」界面会冻 0.3 s 以上；换更大的图或更复杂的模型会更久。
要不要挪到工作线程，归你们判断。

## 6. 我做了什么、没做什么

- **做了**：把上面的数量量清楚（探针在会话 scratchpad，不进仓库），核实了三条线程确实没设预算。
- **没做**：一行线程预算相关的代码都没动。`SolutionAssembler` / `StationRunner` / `HalconEngine`
  在 `10应用` / `01视觉内核` / `02引擎`，是架构线与引擎线的地盘；`LocalFlowRunner` / `BatchRunner`
  在 `07适配层`。要我出补丁也行，说一声。
- 本轮算法线自己的改动（`01图像源` 快读 BMP、`12拟合直线` 直线度改用内点、`10斑点` 轮廓抽稀）
  已提交 `28bd9bf`，与线程预算无关。

## 7. 落地状态（2026-09-28，HALCON 优化会话）

用户 09-28 要求按「机器视觉世界」《HALCON 超大图像形状匹配的真实提速方案》做 HALCON 优化，该文避坑建议 4「多相机并行注意线程隔离」
正是本文缺口①。按**方案 B** 落了一部分：

| 缺口①里的线程 | 状态 |
|---|---|
| `LocalFlowRunner` 工作线程（试跑 / 运行到此） | **已设**：`QThread::started`（DirectConnection，在新线程里执行）时 `HalconEngine::setThreadNum(2)`；常量 `LocalFlowRunner::kHalconThreadBudget` |
| `BatchRunner` 批量跑图 | **随上一行一起覆盖**：它走 `LocalFlowRunner::start()`，算子跑在同一条工作线程上（`ReadImage` 仍在主线程，另说） |
| UI 主线程上的模板训练 | **未动**：归界面线；且 §4 实测训练本身不并行（1～16 线程都是 326 ms），设预算只影响界面线程上别的 HALCON 调用 |

取 2 的依据是 §4 的表（查找 2 线程 6.4 ms / 16 线程 7.0 ms，高斯 7.2 / 5.3 ms）。另查到 set_system 文档的一句要紧话：
`tsp_thread_num` 会为调用线程**独占预留**这么多个 aop 线程，各线程预留之和超过 `thread_num` 时 HALCON 自动把后者调大。
~~所以预算之和略超核数不会出错，只是回到「抢核」。~~ **订正（2026-10-29，审核 A2-18 / A6-3）**：与 Q12b（10-15）实测不符——各线程专属预算之和一超过逻辑处理器数，
后设的那些线程 `set_system` 不抛异常、`get_system('tsp_thread_num')` 读回 −1，也就是**静默没设上**，按全局 `thread_num` 跑（与产线抢核）。
现在 `HalconEngine::setThreadNum` 设完读回核对，不一致返回假并带读回值（调用方的 WARN 报得出来）；装配器的工位预算先扣组合根告诉的非工位预留
（常驻试跑执行器个数 × `kHalconThreadBudget`，见 `main.cpp` 的 `setHalconReservedThreads`）再按工位数分。
诊断口 `LocalFlowRunner::workerHalconThreads()` 可随时读工作线程上的实际值。
缺口②（逻辑核 vs 物理核）未动。提交与用例见 DEVLOG 2026-09-28「试跑线程设 HALCON 线程预算」。
