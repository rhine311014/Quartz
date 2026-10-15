# Q4 平台运动学 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** UVW（三构型 × 两种滑块）与 θXY 的严格正逆解、轴增量、奇点防护、标定走位，接进装配引擎（逻辑 XYD + 物理平台在运动输出层换算），向导能选、看板能看。

**Architecture:** 先数学（纯函数 + 测试向量），再工位定义，再运动输出两层（实轴驱动 + 平台换算装饰），再计算输出与 PLC 回复，再组合根 / 场景 / 端到端，最后向导与看板、收尾。

**Tech Stack:** C++20 / Qt 6.10 / HALCON 26 / doctest；MSVC /W4 0 警告（含 /w44062）。

**Spec:** `docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md`（摸底 `docs/superpowers/research/2026-10-11-q4-code-survey.md`）。

## Global Constraints

- 注释中文、`// 20261011 ZJH …` 开头；标识符英文；界面文字过 `tr()` / `QCoreApplication::translate()`；审计照旧中文并标 `// i18n: skip`；轴名（X1 / X2 / Y …）是数据不翻译。
- 数学库纯 C++ 标准库、不含 Qt；失败返回 `AlignStatus` 且**不写输出**；枚举只在末尾追加。
- 01视觉内核不包含 04通信；09 可以包含 01。
- **XYθ 路径逐字节不变**：不经换算层；TestAsmVsAlignEngine 逐位；老 XYD 工位 JSON 写回逐字节相同。
- doctest 先判长度再取值（REQUIRE）；中文 `-tc` 过滤匹配 0 例，用 ASCII 前缀（`-tc=Q4*`）或 `-sf`。
- 子进程界面用例用临时根与 IniFormat 设置；界面用例量窗口实宽 ≤ 1600。

## Review Focus

1. 符号与方向：UVW 的方向换算（Y、D 取反、π̃）、σ、θXY 的 R(−D)；逻辑轴向必须 +1，否则两层符号叠错。
2. 正解：无实根 / 增根 / 四轴矛盾都报错且不写输出；根的选取（|θ| 最小）；允许转角在逆解前、正解后都核。
3. 增量：实轴增量 = IK(A) − IK(a0)，不是 A − a0 的逆解；看板增量按实轴。
4. 第 4 轴：PLC 扩展字不盖 0..47；仿真 / PLC / 回复三处都带上。
5. XYθ 回归：老路径不经换算层、字段与回复数值不变。

---

### Task 1: 数学——运控平台构型的正逆解

**Files:** Create `src/01视觉内核/对位/数学/AlignStage.h/.cpp`；Modify `AlignTypes.h`（`AlignStatus::NoSolution = 8`、`Inconsistent = 9`）、对位 CMakeLists、四处穷举 switch（`AsmCalibCore.cpp`、`AsmPipeline.cpp`、`BvLink.cpp`、`AlignEngineCalib.cpp`）；Test `src/tests/TestAlignStage.cpp`（新）+ `src/tests/CMakeLists.txt`。
**Produces:** `AxisVec`、`StageKind`、`UvwLayout`、`UvwSlider`、`UvwAxis`、`UvwParam`、`StageParam`；`uvwDefaultParam`、`stageAxisCount`、`stageAxisNames`、`validateStageParam`、`stageInverse`、`stageForward`、`stageIncrement`。
**Tests:** 10 组测试向量与增量例（1e-6）；σ = −1；往返（三构型 × 两滑块 × 随机位姿、一般连接点）< 1e-9；θXY 手算与往返；逆解超允许转角 OutOfRange 且不写输出；正解无实根 NoSolution；增根剔除；四轴矛盾 Inconsistent；参数非法；XYθ 原样。

### Task 2: 工位定义收 UVW / θXY

**Files:** Modify `src/01视觉内核/装配/AssemblyDef.h/.cpp`；Test `src/tests/TestAsmDef.cpp`（翻「UVW 被拒」锚点）。
**Produces:** `AssemblyDef::stage`；JSON `platform.type` = XYD / UVW / DXY 往返；读入 UVW / θXY 时逻辑平台 XYD、轴向 +1、直接驱动；validate 点名。
**Tests:** 三种往返；老 XYD 文件逐字节；UVW 参数非法点名到轴；UVW 配直线驱动 / 逻辑轴向非 +1 拒。

### Task 3: 运动输出两层

**Files:** Modify `AsmMotion.h`（`IAsmAxisDrive`）、`AsmSimStage.h/.cpp`（n 轴、实轴回调）、`AsmPlcMotion.h/.cpp`（3 / 4 轴）、`AsmPlcCodec.h`（第 4 轴扩展字）；Create `src/01视觉内核/装配/AsmStageMotion.h/.cpp`；Test `src/tests/TestAsmMotion.cpp`。
**Produces:** `IAsmAxisDrive`；`AsmSimStage` 实轴接口；`AsmPlcMotion(…, nAxes)`；`plcmap::kAxisCur4 = 48`、`kAxisOut4 = 50`、`kMoveTarget4 = 52`、`kSpan4 = 54`；`AsmStageMotion`。
**Tests:** 仿真 4 轴走到率；XYθ 仿真数值不变；PLC 4 轴握手与读轴；换算层下发 / 读回 / 逆解失败点名 / 正解失败点名。

### Task 4: 计算输出与 PLC 回复带实轴

**Files:** Modify `AsmPipeline.h/.cpp`（实轴输出）、`AsmToolsCompute.cpp`（运动输出字段）、`AsmToolsSteps.cpp`（闭环字段）、`AsmReplay.cpp`、`AsmTriggerHub.h/.cpp`（`AsmCompletion` 实轴）、`AsmPlcPoller.cpp`（第 4 轴回复）；Test `TestAsmPipeline.cpp`、`TestAsmTrigger.cpp` 等。
**Produces:** 运动输出 / 闭环节点 `stageAxis1..4`、`stageInc1..4`、`stageAxes`、`stageAxisCount`；逆解失败判 NG（超限）。
**Tests:** XYθ 字段 = X / Y / D；UVW 实轴 = IK(A)、增量 = IK(A) − IK(a0)；转不到判 NG；PLC 回复第 4 轴。

### Task 5: 组合根、标定、场景与端到端

**Files:** Modify `src/10应用/AssemblyAssembler.h/.cpp`（包换算层、仿真起点逆解、场景正解）、`AsmPipeline.cpp`（门）、`AsmToolsCalib.cpp`（如需）；Test `TestAsmAssembler.cpp` / `TestAsmCalib.cpp` / `AsmTestSupport.h`。
**Tests:** UVW 三构型全流程闭环收敛（N = 2 图像级）；UVW 标定与同场景 XYθ 一致；θXY 全流程；PLC「计算」回复写实轴（四轴含第 4 轴）。

### Task 6: 向导

**Files:** Modify `AsmCreate.h/.cpp`（选项、合并、比较、审计）、`src/09界面/装配/AsmWizardModel.h/.cpp`、`AsmWizardPage.h/.cpp`；Test `TestAsmCreate.cpp`、`TestAsmWizardModel.cpp`、`TestAsmUi.cpp`（场景、截图）。
**Tests:** 选 UVW / θXY 写进草稿；换构型连接点回缺省；合并与比较带构型；审计一句话；子进程场景建 UVW 工位。

### Task 7: 看板实轴行

**Files:** Modify `src/09界面/装配/AsmDashboardRows.h/.cpp`；Test `TestAsmDashboardRows.cpp`（翻「Q4」锚点）。
**Tests:** UVW 三 / 四行轴名、目标、增量；逆解失败一行原因；XYθ 不变。

### Task 8: 收尾

**Files:** `resources/i18n/quartz_en.ts`、`CONTEXT.md`（运控平台构型、实轴、平台换算）、`docs/adr/0011-*.md`（逻辑 XYD + 物理平台换算）、`DEVLOG.md`、`HANDOFF.md`、`docs/superpowers/specs/2026-10-11-quartz-q4-rulings.md`。
**Steps:** 译文与术语；闸门（全目标干净重建 0 警告、全量两遍、i18n 0、节点健康）；整分支评审两位（数学与引擎 / 接线与界面）；修正轮（严重 / 重要逐条 RED→GREEN）；裁定文档；分支收尾（main 合并等用户，见 HANDOFF）；接着做 Q5。
