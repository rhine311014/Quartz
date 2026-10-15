# Q5 easyTouch 取样与一键调优 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 卡尺、找圆、拟合直线的 easyTouch 式取样（悬停预览、单击确认写 ROI 与参数、Ctrl 追加同类工具、调过的参数蓝色几秒）与一键调优（自动阈值、对比度估计、极性、完整性）；装配向导第 4 步一键调优可用。

**Architecture:** 先算法（纯 HALCON，合成图用例 + 真插件合同用例），再视图取样模式，再编辑器接线与高亮，再一键调优入口与向导，最后收尾。

**Tech Stack:** C++20 / Qt 6.10 / HALCON 26 / doctest；MSVC /W4 0 警告（含 /w44062）。

**Spec:** `docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md`（摸底与 MERLIC 对照 `docs/superpowers/research/2026-10-12-q5-code-survey.md`）。

## Global Constraints

- 注释中文、`// 20261012 ZJH …` 开头；标识符英文；界面文字过 `tr()` / `QCoreApplication::translate()`；审计照旧中文并标 `// i18n: skip`。
- 源码规则（TestSourceRules）：全仓文件名唯一；`09界面` 不包含 `06检测工具`；HALCON 绘图算子只在 `HalconView.cpp`；注释不写本项目「文件:行号」。
- HALCON：`EdgesSubPix` 阈值包 HTuple；`set_operator_timeout` 用完即清；空对象判 `CountObj`；只用 `crop_part` 出局部窗口，不靠 `clip_region`。
- doctest 先判长度再取值（REQUIRE）；用例名 ASCII 前缀 `Q5-Tn`（中文 `-tc` 过滤匹配 0 例）。
- 子进程界面用例用临时根与 IniFormat 设置；不合成鼠标，直接发视图信号；量窗口实宽 ≤ 1600。
- 变异脚本构建前删 `build/src/tests/quartz_tests.dir/Debug/quartz_tests.ilk`（增量链接留旧库成员）。

## Review Focus

1. 方向与极性：卡尺 rect2 的量测方向 (−sinφ, cosφ)、幅值正 = 暗到亮；找圆 / 拟合直线 metrology 的 positive / negative 与量测方向的对应由合同用例实测定号，算法照实测写。
2. 坐标：图像坐标行列与 x / y 混用处（OverlayItem 是 x = 列；HalconView 部分点是 x = 行）；局部窗口的原点加回；像素中心在整数坐标。
3. 写参：多键一步撤销；跨键约束先核（sigma ≤ 0.5 × 半长）；只写真变了的键；Ctrl 追加连插入一个宏。
4. 界面状态：取样与框选 / 掩模 / 画笔互斥；冻结与锁的收尾对称（本流程冻的才解）；换节点、删节点、离开调机态都要收尾；悬停不在自己信号里删控件。
5. 性能：悬停停手才算、局部窗口有上限；20 MP 图上不整幅处理。

---

### Task 1: 取样算法骨架与卡尺

**Files:** Create `src/01视觉内核/取样/TouchSample.h/.cpp`；Modify `src/01视觉内核/CMakeLists.txt`（源文件与包含目录）；Test `src/tests/TestTouchSample.cpp`（新）、`src/tests/TestTouchContract.cpp`（新）+ `src/tests/CMakeLists.txt`。
**Produces:** `TouchTool`、`touchToolOf`、`TouchOptions`、`TouchProposal`、`touchPropose`（卡尺单边 / 边对）、`touchValidate`（卡尺）。
**Tests:** 合成台阶边 / 暗条：单边 φ 垂直于边且指向亮侧、transition = positive、阈值落在噪声与幅值之间；边对：光标在左边缘内侧 / 外侧两次，对边跟着变；没有边 → 原因；图边上不越界。合同：建议写进真卡尺跑，宽度 / 位置与真值差 < 0.1 px，建议的键都在插件 paramSpecs 里。

### Task 2: 找圆与拟合直线

**Files:** Modify `TouchSample.h/.cpp`；Test `TestTouchSample.cpp`、`TestTouchContract.cpp`。
**Produces:** `touchPropose` 找圆 / 拟合直线；`touchValidate` 两者。
**Tests:** 暗盘亮底 / 亮盘暗底（极性相反）、缺一角的圆（完整性 < 1）、光标在直线上（不像圆弧）→ 原因；斜线、两段共线接起来、光标在圆上 → 原因。合同：建议写进真找圆 / 拟合直线跑，圆心半径 < 0.1 px、角度 < 0.05°；**positive / negative 定号**（暗盘亮底两种都跑一次，记下哪个找得到，写进算法与 ADR）。

### Task 3: 一键调优

**Files:** Modify `TouchSample.h/.cpp`（或另起 `TouchTune.h/.cpp`）；Test `TestTouchSample.cpp`、`TestTouchContract.cpp`。
**Produces:** `touchTune`（三类）。
**Tests:** 阈值偏高（找不到）→ 调到能找到；偏低（噪声边进来）→ 调高；极性改对；完整性；边太弱不改并说原因；只返回真变了的键。合同：调完跑真工具找得到、结果对。

### Task 4: 视图取样模式与预览条按钮

**Files:** Modify `src/09界面/运行画面/HalconView.h/.cpp`、`src/09界面/编辑器/PreviewStrip.h/.cpp`；Test 子进程场景（`TestToolFlowUi.cpp` 加场景）。
**Produces:** `beginTouch/endTouch/touchActive`、`touchHover/touchHoverLeft/touchClicked` 信号、`setTouchPreview(items, shade)`；预览条「取样」开关、「一键调优」按钮与 `setTouchState`。
**Tests:** 场景：开取样后视图在取样态、预览设进去计数对、确认态 0.6 s 后自清；与框选互斥。

### Task 5: 编辑器接线

**Files:** Modify `src/09界面/编辑器/FlowEditController.h/.cpp`（取样会话、悬停、单击、Ctrl 追加、收尾）；Test 子进程场景。
**Produces:** 取样会话全流程；多键参数命令（命令名「取样「节点」」）；Ctrl 追加宏。
**Tests:** 场景：卡尺节点在合成图上开取样 → 发悬停信号有预览与摘要 → 发单击参数写进（ROI、阈值、极性）、撤销一步复原 → Ctrl 单击多出一个卡尺且建议写进它（再撤销一步两件都回去）→ 换节点 / Esc 收尾解锁解冻；非可调节点开关灰。截图。

### Task 6: 调过的参数高亮与一键调优按钮

**Files:** Modify `src/09界面/工具流程/ToolWorkspace.h/.cpp`、`src/09界面/运行画面/PropertyPanel.h/.cpp`、`FlowEditController`；Test 子进程场景。
**Produces:** `paramsTuned` 信号；工作区页签与属性面板编辑器 `tuned` 属性 3 秒；一键调优按钮接 `touchTune`。
**Tests:** 场景：取样后对应页签 / 编辑器带 `tuned`、3 s 后清；面板重建期间不丢；一键调优把偏高的阈值调下来、顶栏写改了什么、撤销复原。

### Task 7: 装配向导第 4 步一键调优

**Files:** Modify `src/09界面/装配/AsmWizardModel.h/.cpp`、`AsmWizardPage.h/.cpp`、组合根钩子（`src/10应用` 或运行画面）；Test `TestAsmWizardModel.cpp`、`TestAsmUi.cpp`（翻 Q2e「一键调优灰（Q5）」两处锚点）。
**Produces:** `autoTuneChoice` 可用；`fnAutoTune` 钩子与汇总；组合根实现（各工位最近一帧 → touchTune → setParams）。
**Tests:** 模型：有可调工具时可用、没有时灰；场景：按一键调优 → 钩子被调、摘要出现。

### Task 8: 收尾

**Files:** `resources/i18n/quartz_en.ts`、`CONTEXT.md`（取样、一键调优、边缘极性、边缘完整性）、`docs/adr/0012-*.md`（取样建议照工具参数键写、Ctrl 追加同类工具、ROI 与框选同口径）、`DEVLOG.md`、`HANDOFF.md`、`docs/superpowers/specs/2026-10-12-quartz-q5-rulings.md`。
**Steps:** 译文与术语；闸门（全目标干净重建 0 警告、全量两遍、i18n 0、节点健康）；整分支评审两位（算法与合同 / 界面接线）；修正轮（严重 / 重要逐条 RED→GREEN）；裁定文档；分支收尾（main 合并等用户）；接着做 Q6。
