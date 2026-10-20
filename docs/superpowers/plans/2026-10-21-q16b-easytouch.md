# Q16b 计划：取样补齐（斑点、匹配、读码、OCR）（2026-10-21）

> 设计 `docs/superpowers/specs/2026-10-21-quartz-q16b-easytouch-design.md`，取舍 `…-q16b-rulings.md`。
> 同一工作树 `.claude/worktrees/q16-tools`，叠在 Q16a 提交之上。P 之间不停（总体规划 §2）；用例名前缀 `Q16b-`。

## P1 取样模块（纯 HALCON，tracer bullet：斑点先通，再铺开）

- 文件组织：
  - 新增 `src/01视觉内核/取样/TouchInternal.h`，放内部共用件：`failed`、工作图、窗口、`objectAt`、rect1 工具函数。
  - 新增 `TouchObjects.cpp`（斑点、三个匹配）与 `TouchReaders.cpp`（一维码、二维码、OCR）。
  - `TouchSample.cpp` 只留 Q5 三类和对外分派。
  - 在 `01视觉内核/CMakeLists.txt` 登记。
- `TouchSample.h` 的改动：
  - 枚举加 7 类。
  - 加 `TouchTraits` / `touchTraits`。
  - `TouchOptions::mapCur`。
  - `TouchProposal::bPoor`。
  - 加 `touchWiden`。
  - `touchToolOf` / `touchToolType` / `touchRoiKey` / `touchCarryParams` / `touchValidate` / `touchRoiToBase` / `touchRoiFromBase` 补新类别。
  - `touchTune` 对非 `bTunable` 返回「没有一键调优」。
- 用例：
  - `TestTouchSample` 加 `Q16b-P1 …`：合成图做斑点与匹配，HALCON 例图做读码与 OCR。
  - `TestTouchContract` 加真插件合同（斑点数对、读码读出、OCR 字符数对）。
  - 改掉 `touchToolOf("Blob") == None` 这条老断言：斑点现在能取样，换成一个仍不支持的类型。

## P2 编辑器

- `FlowEditController` 的改动：
  - `touchRefusal` 与 `touchHint` 改按特性写。
  - 悬停：`bPoor` 与「斑点 Ctrl 明暗相反」画红。
  - 单击：斑点 Ctrl 走 `touchWiden`；建议不含 ROI 时不写 ROI。
  - 调优门：只认 `bTunable`。
- `PreviewStrip` 加 `setTuneState`：调优按钮单独可用 / 灰着，并带原因。
- `AsmAutoTune` 只挑 `bTunable`。
- 用例：找现有的编辑器取样界面用例（`TestFlowEdit*` 里 Q5-T5 那几条），照样加斑点写参、Ctrl 放宽、匹配被拒、调优灰着。

## P3 模板制作页

- `TemplatePage`：
  - 预览条「取样」开关露出，门条件是匹配条目、模型框工具、`modelRoi` rect1。
  - 开 / 关取样：先收手柄。
  - 悬停在 `m_pCtl->image()` 上出建议。
  - 单击走 `onRoiDrawn` → 退取样 → `applyTool()`。
  - 换条目、换工具、离页都退取样。
- 用例：模板页取样单击写草稿框（`displayRoi` 等于建议）、Ctrl 同单击、非匹配条目按钮灰着。

## 收尾

两份整分支评审 → 修正 → 变异 → 闸门（干净重建、全量两遍、i18n、节点健康）→ README / DEVLOG / HANDOFF → 本地提交（不推送）。

## 实际差异

- 取样模块分成 `TouchObjects.cpp`（斑点、匹配）、`TouchReaders.cpp`（读码、OCR），内部件放在 `TouchInternal.h`；`TouchSample.cpp` 只负责分派。
- OCR 的阈值规则改过两次：大津偏高、两类芯的中点也偏高，最后用「字的均值往背景走四分之一」（取舍 B-l）。字宽、字高的下限只降不升（B-k）。串字用的横条比取样窗宽（设计 §5）。
- 模板页的界面用例在离屏环境里挂不了手柄，只核草稿与收取样。
- 评审修正（A 重要 4 / 次要 7，B 重要 8 / 次要 6，没有严重）：见设计 §5「两份整分支评审之后」。
- 变异 60 处：
  - 54 处红（界面场景 12 处全红）。
  - 3 处存活是变异写法的毛病：O05 / O09 的 `false && a || b` 只关了第一项；R13 的用例过滤写窄了。改写后补跑，都红。
  - O06 存活：补了面积上界的断言，补跑变红。
  - O08 / R14 等价：HALCON 的 threshold 在上下限倒挂时直接返回空区域，后面的判空已经兜住。
  - R14 也暴露了一个真缺口：OCR 缺「两类均值差」判断，已补上并加了平图用例。
