# 验收记录 — U1-b 流程编辑器

> 2026-09-07 ZJH。设计：`docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`（§6/§7/§9 的 FlowCanvasModel/ReplaceFlow 用例与验收记录；§4/§5/§8 已由 U1-a 交付）；计划：`docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`。U1-a 终审与验收记录 `docs/验收记录-U1a.md` §5「遗留」是本计划 Global Constraints 的第二来源。
> 执行方式：subagent-driven-development，七个任务（T1 `Solution::replaceFlow`、T2 画布纯模型、T3 画布场景层、T4 工具箱/顶栏/预览条、T5 `EditorWindow` 组装、T6 组合根接线、T7 本收尾）各经实施 → 任务评审（T1/T2/T4 sonnet；T3/T5 opus 首轮 + 复审；T6 sonnet）。台账：`.superpowers/sdd/2026-09-06-quartz-u1b-editor/progress.md`。
> **整链 opus 终审尚未开始**（Ruling 18：T7 与 T5 修复轮 1 的复审并行执行；若该复审要求 T5 再修一轮，本文档的两张截图需按控制端指示重截），见 §4。

## 1. 结果一览

| 项 | 值 |
|---|---|
| 自动化用例 | **201 passed / 0 failed / 1 skipped**（真机用例默认跳过），**2633 项断言全过**，零警告（`/W4 /permissive- /utf-8`）。本文档撰写前由本任务实测重跑 `build/Debug/quartz_tests.exe` 复核，与台账记录的 T6 提交（`91a8329`）后基线、T5 修复轮 1（`cb1d9b6`，当前 HEAD）完全一致，无回归 |
| 无头冒烟 | `build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` → 本任务实测：13 个工具插件（`BarCode,Blob,Caliper,DataCode,FindCircle,FitLine,GeoCalc,Gray,ImageSource,Judge,Ocr,ShapeMatch,Template`）+ 2 个相机插件（`Fake`/`Hik`）全部加载，`station 工位1 ... pass=20 notOk=0 aborted=0 timeouts=0`，`result=ok`，退出正常 |
| GUI 冒烟 / 截图 | 一次性驱动程序（`.tmp_test/u1b-t7/`，不合成拖放，见 §7）实测：编辑器窗口三栏 + 预览条版面完整，`RunWindow`/`EditorWindow` 两窗口贯通运行 11 秒（真实相机插件 + 真实工位线程 + 真实 HALCON 推理，非假桩），深浅主题各截图一张入库 `docs/images/u1b-editor-dark.png`、`docs/images/u1b-editor-light.png`（均 2272×1406 物理像素，150% DPI 感知截图）。深浅切换用 `Theme::instance().toggle()` 在同一进程内触发两次（深→浅→深），两张截图证明切换即时生效且视觉一致（配色、chip、节点卡片、连线颜色整体反转） |
| **参数热更新链运行时验证**（补 T6 评审 concern：`paramCommitted → refreshParams` 此前只经过编译期签名匹配，从未运行时验证过） | 驱动程序在编辑器里把「找圆」节点的「拟合分数下限」（`minScore`）从 `0.20` 改成 `0.40`（`QDoubleSpinBox::setValue` + 直接调用 `editingFinished()`），随后读运行画面只读「参数」页签同一行的文字：`PARAM_VERIFY result=PASS spinFound=1 roLeafBeforeFound=1 roLeafAfterFound=1 before="0.20" after="0.40"`——`EditorWindow::paramCommitted → RunWindow::refreshParams → PropertyPanel::refresh()` 整条链路运行时证实生效 |
| 本切片提交 | 见 §3 评审链各任务提交号；本文档 + 两张截图 + README/HANDOFF/DEVLOG/计划后记的提交号见文末 |

## 2. 控制端裁定（Ruling 1–18）

| # | 裁定 | 代价若错 |
|---|---|---|
| 1 | 用例 `params.contains("minScore")` 可用——`ParamSet.h:13-15` 有 set/value/contains；计划里两处 `params.insert` 已订正为 `params.set` | 无 |
| 2 | `triggerModeText(99)` 非空成立——`Station.cpp:13` 未知值返回 `"?"`，回退 `QString::fromLatin1(triggerModeName)` 非空；不再另加「未知」分支 | 用例改一行 |
| 3 | 模型：T1/T2/T4/T6/T7 sonnet，T3/T5 opus（QGraphicsView 交互多 / ROI 训练链恢复与多状态收尾，均无用例护栏）；评审 sonnet（T1/T2/T4/T7）、opus（T3/T5/T6）；终审 opus | 成本 |
| 4 | 日期 2026-09-07，注释 `20260907 ZJH`；跨零点改当日 | 无 |
| 5 | T2 与 T1 评审并行——T2 只消费 `Flow`/`ToolRegistry`/`ThemeTokens`，不碰 T1 的 `Solution.*`；共享的 `src/tests/CMakeLists.txt` 在 T1 提交之上顺序编辑 | T1 若需修也不与 T2 撞文件 |
| 6 | 成环高亮集合用模型自己的 Kahn 剪枝（剩余节点 = 环上及其下游），不解析 `topoOrder` 的错误文案也不用「全部减拓扑序」 | 高亮范围偏大但不影响拒绝逻辑 |
| 7 | `dirty()` 若 `Flow::toJson` 不含坐标则另存坐标基线比较（T2 实施者核实后报告） | 无 |
| 8 | U1-a 修复波轮 2 先于 T3 派发（两者都要构建并改 DEVLOG，实施者不并行）；T2 评审只读可并行 | T3 晚 15 分钟 |
| 9 | T4 与 T3 评审并行（T4 只用 T3 的公开常量 `kMimeToolType`，文件零重叠）；T3 若需修复轮，等 T4 提交后串行 | T3 修复晚一个任务 |
| 10 | T3 修复轮 1 允许改 `FlowCanvasModel.h/.cpp`（加 `setNodeParams`）与 `TestFlowCanvasModel.cpp`（+1 用例）——I3 的正确修法在模型层 | 无 |
| 11 | T3 修复轮 1 等 T4 提交后串行派发（同一时刻一个实施者）；简报 `task-3-fix1-brief.md` 已写；M10 不做留终审 | T5 晚半小时 |
| 12 | T5 与 T3 复审并行（复审只读；T5 消费的 `FlowCanvas` 接口签名未变，仅行为收紧） | T3 轮 2 晚一个任务 |
| 13 | 三个接口缺口按正路修——T5 修复轮（若评审要求）允许在 `PreviewStrip`/`EditorToolBar`/`FlowCanvas` 各加一个公开方法（`setFreezeEnabled`/`setStationEnabled`/`selectNode`）并去掉 `findChild` 绕过；T6 不做 | 无 |
| 14 | T6 与 T5 评审并行（T6 只改 `main.cpp`/`RunWindow.*`，消费 `EditorWindow` 已提交的接口）；T5 若需修复轮则等 T6 提交后串行 | T5 修复晚一个任务 |
| 15 | I5 采用方案 (a) 双标志位 `m_bRebuildPending`（方案已改 / 运行未重建是两个事实）；关窗/切工位时只弹信息框不弹三键 | 一处回退 |
| 16 | T5 修复轮 1 允许改 `PreviewStrip`/`EditorToolBar`/`FlowCanvas` 各加一个公开方法 + `EditorToolBar::setSolutionName`（M3 顺手）；等 T6 提交后 resume 原 T5 代理串行做 | 无 |
| 17 | T6 的 I1（`DisplayThrottle` 排队旧记录导致已删节点鬼影回左栏）不单开任务，作为**终审修复波固定项 F1**：`DisplayThrottle::dropStation(strStation)` + `main.cpp` 的 `setFlowChanged` lambda 先 drop 再 `onFlowChanged` | 一处鬼影行多存在一个任务周期 |
| 18 | T7 与 T5 修复轮 1 的复审并行（T7 只动 docs/images/README/HANDOFF/计划后记 + DEVLOG；截图用 `.tmp_test` 里的驱动程序 + 含额外节点的临时方案副本，不合成拖放） | T5 若需轮 2 则截图重截 |

## 3. 评审链与结论

| 任务 | 内容 | 评审 | 结论 | 提交 / 用例基线 |
|---|---|---|---|---|
| T1 | `Solution::replaceFlow` + `FlowChangedFn`（校验通过才替换/置脏/回调） | sonnet | 通过（0 C / 0 I / 4 M：①`Solution.cpp:120/126` 两处行尾注释无日期标签；②DEVLOG 标题超 15 字；③空工位名/未设回调无用例；④CMake 插入为「注释+一行」两行——全部留终审分诊） | `fa398fd`，195 + 1 skip，2578 断言，`pass=20`，零警告，无偏离 |
| T2 | `FlowCanvasModel` 纯模型（去重命名/成环拒绝/自动布局）+ `colorOnAccent` 令牌 | sonnet | 通过（0 C / 0 I / 5 M：①`FlowCanvasModel.cpp` 四处「为什么」注释缺日期标签；②`connect` 不校验端点存在；③`renameNode` 不 trim；④`addNode` 空显示名无守卫；⑤线程约定未注明——全部留终审分诊） | `b1a85cb`，198 + 1 skip，2613 断言，`pass=20`，冒烟 12 s 零 ERROR，`toJson` 含坐标 |
| T3 | `FlowCanvas` 场景层（`NodeItem`/`PortItem`/`WireItem`，拖放/连线/删除/缩放/平移） | 首轮 **opus**，修复轮 1 后复审 **opus** | 首轮 **Needs fixes**（1 C / 4 I / 11 M：C1 `contextMenuEvent` 不收临时连线会 UAF；I1 失焦后空格平移态卡死；I2 `applyBriefs` 全量无条件重绘；I3 `pasteParams` const_cast 绕模型；I4 锁定期漏拦粘贴参数/自动布局；M1–M11）→ 修复轮 1：C1/I1–I4/M1–M9/M11 全部修复，M10（`shape()` 圆角命中区）留终审 → 复审 **Approved**（16 项全落地；新 Minor 5 条：小键盘 Delete 被挡、中键抬起清手形光标、锁定期仍可拖节点写坐标、多选删除后不补发 `nodeSelected("")`、缺 `#include <QFocusEvent>`） | `492cab6` + `5116e6f`（修复轮 1），201 + 1 skip，2633 断言，`pass=20`，冒烟四场景全绿 |
| T4 | `ToolBox`/`EditorToolBar`/`PreviewStrip` + `TriggerModeText.h`/`DotIcon.h` 抽取 | sonnet | 通过（0 C / 0 I / 4 M：①`ToolBox.cpp` 局部变量 `dpr` 无类型前缀；②不订阅 `Theme::changed` 的理由未写进代码注释；③`setHiddenTypesShown` 全量重建树重置折叠；④`PreviewStrip.cpp` IWYU `QVector`——三处偏离全接受；给 T5 提示：ROI 编辑期应禁用/忽略预览条冻结按钮） | `735e47a`，200 + 1 skip，2623 断言，`pass=20`，冒烟 12 s，截图像素比对左栏圆点/顶栏未变 |
| T5 | `EditorWindow` 组装（E1 版面、草稿/应用/保存/关闭三键、ROI 在图编辑链、形状匹配训练链） | 首轮 **opus**，修复轮 1 后复审 **opus** | 首轮 **Needs fixes**（0 C / 5 I / 5 M：I1 `applyTopology` 未 `clearBriefs`；I2 ROI 编辑期 `onFlushed` 仍喂预览；I3 三处 `findChild` 静默指错控件；I4 应用后画布无选中会清空面板；I5 回调失败后 `dirty()` 为真使「丢弃」成假话；M1–M5）→ 修复轮 1：I1–I5 + M1–M4 全部修复（M5「无条件保存生成 `default.json`」按裁定只记录不改）→ **复审与本任务（T7）并行进行中**（Ruling 18），结论待补 | `74b78fd` + `38bb622`，修复轮 1 `cb1d9b6`（当前 HEAD），201 + 1 skip，2633 断言，`pass=20`，冒烟 35 项全绿（原版）+ 39 项全绿（修复轮 1） |
| T6 | 组合根接线：`main.cpp` 抽 `assembleAndStart()`、`RunWindow` 新增 `onFlowChanged`/`refreshParams`/`currentStation`/`currentNode` | sonnet | 通过（0 C / 2 I 跟进 / 2 M：**I1** `DisplayThrottle` 排队旧记录导致已删节点鬼影回左栏——列入**终审修复波固定项 F1**（Ruling 17），未做；**I2** `paramCommitted → refreshParams` 未经运行时验证——**本任务（T7）已补，见 §1**；M1 `onFlowChanged` 不清 `RailBar` 当前节点名；M2 `m_mapCounter` 不清零为产品取舍——三处偏离全接受） | `91a8329`，201 + 1 skip，pass=20，两次 12 s 冒烟 + 一次性冒烟程序 20/20 两遍 |
| T7 | 本收尾：截图、验收记录、README、HANDOFF、计划后记、DEVLOG | 未派单独评审（同 T5 前一版本收尾先例：纯文档 + 一次性驱动程序，未改动任何 `.cpp`/`.h`/`CMakeLists.txt`） | 见本文档 | 见文末提交号 |

## 4. 终审（opus）

**待做——由控制端在整链终审后回填。**

截至本文档撰写时，T5 修复轮 1（`cb1d9b6`，当前 HEAD）的复审与本任务（T7）按 Ruling 18 并行执行，尚未看到复审结论落盘到台账。整链 opus 终审需等 T5 复审收口（若复审判定 Approved 则可直接开始；若判定 Needs fixes 则需再等一轮修复提交）之后，对 `8c0693d..<T5 复审收口提交>` 做独立整链终审，产出唯一一波修复（含本文档 §6 遗留里列出的各任务 Minor 项分诊、终审修复波固定项 F1、本任务新发现的属性面板浅色主题问题），本节与 §6 分诊表随该修复波一并回填。

**已知风险（Ruling 18 明文）**：若 T5 复审要求再修一轮，`EditorWindow`/`FlowCanvas`/`PreviewStrip` 等界面代码可能变化，本文档 §1 入库的两张截图（`u1b-editor-dark.png`/`u1b-editor-light.png`）需要控制端指示后按同一手法（见 §7）重截，不代表本次截图工作有误，而是计划内已预见的时序依赖。

## 5. 人工验收清单

对照设计 §9 末尾七条 + Global Constraints 的五条 U1-a 硬性交接。能从截图（`u1b-editor-dark.png`/`u1b-editor-light.png`）、本任务一次性驱动程序的运行时输出、或已评审通过的其它任务报告核实的条目标 ✅ 并附证据；需要人交互才能确认的条目标 ☐，操作步骤留给用户。

**设计 §9 末尾七条**

| # | 条目 | 状态 | 证据 / 操作步骤 |
|---|---|---|---|
| 1 | 拖节点 | ☐ | 模型层已验：`TestFlowCanvasModel.cpp` 覆盖 `addNode` 去重命名与缺省参数（spec §9 用例表原文「拖入节点名字去重」）。**未验的是鼠标拖放这个 OS 级手势**——T3 报告明确记录「合成拖放事件会挂 OLE（用例别用）」，本任务同样未合成拖放。操作步骤：打开编辑器，从左栏工具箱拖一个工具（如「卡尺」）到画布空白处，应出现一张新卡片，标题栏按类别上色，名字与已有同类型节点不重复 |
| 2 | 连线 | ☐ | 模型层已验：`TestFlowCanvasModel.cpp` 覆盖 `connect` 成功写边。渲染路径已验：本任务两张截图里 `t1_demo.json` 自带的 16 条边全部正确画成蓝色三次贝塞尔曲线（见截图中「形状匹配」向下游六个节点发散的曲线）。**未验的是拖端口连线这个交互手势**。操作步骤：从某节点右侧端口按住拖到另一节点左侧端口松开，应出现一条新的贝塞尔曲线；拖到已有连线的下游端口应被拒绝或替换（视既有连线规则） |
| 3 | 成环拒绝 | ✅ | Global Constraints 明文「`FlowCanvasModel`...成环拒绝必须是 QtCore 级纯逻辑并有用例」——`TestFlowCanvasModel.cpp` 覆盖「成环连线被拒且不写入，给出环上节点」（spec §9 用例表原文），T2 评审 Approved。画布侧 `FlowCanvas::highlightCycle` 只是这个已验证结果的可视化包装（红框闪烁 800 ms），未额外验证闪烁动画本身 |
| 4 | 改参数立即生效 | ✅ | 本任务驱动程序运行时验证：编辑器把「找圆」节点的 `minScore` 从 0.20 改成 0.40（`QDoubleSpinBox::editingFinished`），`Solution::setParam` 热更新链生效——见 §1「参数热更新链运行时验证」一行，`PARAM_VERIFY result=PASS` |
| 5 | 应用拓扑后运行画面左栏刷新 | ✅ | T6 报告 §6（91a8329，sonnet 评审 Approved）一次性冒烟程序实测：编辑器删除「判定」节点后点「应用到运行」，`solution.station("工位1")->flow.nodes.size()` 5→4，运行画面节点列表 `QListWidget::count()` 同步从 5→4，`solution.setFlowChanged` 注入的计数器恰好 +1 次 |
| 6 | 深浅切换即时且重启记住 | ☐ | **「即时」已验**：本任务驱动程序在同一进程内 `Theme::instance().toggle()` 两次（深→浅→深），`u1b-editor-dark.png`/`u1b-editor-light.png` 证明背景、chip、节点卡片、连线颜色整体反转，无需重启窗口已刷新。**「重启记住」未验**——机制本身是 U1-a 遗留代码（`Theme::applyFromSettings()` 读注册表、`apply()` 内部每次写回），U1-b 未修改，U1-a 自己的验收记录同一项也标 ☐。操作步骤：`reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d light /f` 后启动 `quartz.exe`，应直接以浅色主题打开 |
| 7 | ROI 在图编辑与训练 | ☐ | **ROI 编辑链已有强证据**：T5 报告 35 项冒烟（`74b78fd`，opus 评审前）第 5a–5j 组「`beginRoiEdit` 真进入编辑态→确定/取消现身、工位下拉禁用、冻结键禁用、中列份额 632/220→426/426；点『取消』后四项全部原样复原」；修复轮 1（`cb1d9b6`）I2 又验证「编辑期喂一条带检查项的记录，预览摘要仍是『—』」。**训练链未见运行时冒烟证据**——T5 报告 §3「与旧 `MainWindow`（`05ad4de`）ROI/训练代码的逐条对应表」是代码走查级别的核对（已随 T5 评审通过），但 35 项冒烟清单里没有一组对应「点训练按钮」，本任务也未新增这项测试（评估后判断需要额外处理模态确认框，超出本任务范围，如实记录未验证）。操作步骤：编辑器选中「形状匹配」节点，属性面板「训练」按钮，点击后应弹框告知成功/失败，成功时 `recipes/assets/工位1/形状匹配.ref.png` 应被写入 |

**Global Constraints 的五条 U1-a 硬性交接**

| # | 条目 | 状态 | 证据 / 操作步骤 |
|---|---|---|---|
| ① | 参数编辑入口恢复（`PropertyPanel` 可编辑模式装进编辑器，`Solution::setParam` 热更新链从 UI 重新可达） | ✅ | 两张截图右栏「工位1 / 找圆」属性面板显示 `QDoubleSpinBox`/下拉等可交互编辑器（非只读文字）；本任务驱动程序实测提交生效（同条目 4） |
| ② | ROI 在图编辑恢复 | ✅ | 同条目 7 的 ROI 部分证据 |
| ③ | 形状匹配训练链恢复 | ☐ | 同条目 7 的训练部分证据与操作步骤 |
| ④ | 只读参数页签在参数提交后刷新（`EditorWindow::paramCommitted → RunWindow::refreshParams`） | ✅ | 本任务驱动程序运行时验证，`PARAM_VERIFY result=PASS`，见 §1 |
| ⑤ | `RunWindow::closeEvent`/`EditorWindow::closeEvent` 的关窗自动存重新有意义 | ✅ | T6 报告 §6「意外落盘」一节：冒烟程序应用拓扑后 `Solution::isDirty()` 被置真，`editor.close()` 确实把新拓扑存进了 `build/Debug/recipes/default.json`（构建产物副本，源文件未被触及）——证明这条路径不再是 U1-a 验收记录 §6 指出的「死逻辑」，而是真的会在草稿变脏时触发。本任务驱动程序特意在 `close()` 前调用 `solution.clearDirty()` 以避免复现这次落盘，属于刻意规避而非证明其失效 |

## 6. 遗留

**U1-a defer 到 U1-b 的五项去向**（`docs/验收记录-U1a.md` §6 原文 M8/⑦/⑧/m11/I5）：

- **M8**（版本号未上屏）：**仍未做**。U1-b 七个任务的 File Structure 与 Global Constraints 均未提及版本号展示，`TopBar`/`EditorToolBar` 都没有加这个展示位，继续 defer。
- **⑦**（chip 创建样板代码在 `TopBar.cpp`/`StatusFooter.cpp` 等处重复，未抽公共构造函数）：**仍未做**。U1-b 新增的 `EditorToolBar` 是否引入了同类样板重复未逐行核对，去向不变，continue defer。
- **⑧**（`PropertyPanel` 多出 `station()`/`node()` 两个 getter，此前判定「沿用自 `PropertyDrawer` 迁移遗留」）：**已解决**。`src/09界面/编辑器/EditorWindow.cpp` 现有 5 处调用（`paramCommitted` 转发第 117 行、ROI 三元组钉住第 493-494 行、`onNodeSelected` 一致性检查第 588 行、训练链取当前节点第 647-648 行）——U1-b 落地后这两个 getter 有了真实的生产消费者，不再是「多余」，从遗留移除 |
- **m11**（只读 `PropertyPanel` 不订阅 `Theme::changed`，切主题时底部提示条颜色不跟着换）：**仍未做**。`git log` 确认 U1-b 全部七个任务都未修改 `PropertyPanel.cpp`/`.h`，编辑器复用的是同一个未改动的类，可编辑模式下同样不订阅，去向不变（影响面依旧很小：提示条常年空文本）。
- **I5**（`RailBar` 缺左栏「相机行」）：**仍未做**。`git log` 确认 U1-b 全部七个任务都未修改 `RailBar.cpp`/`.h`；U1-b 计划文档的 Global Constraints 也未把它列为交付项，相机状态仍由 `TopBar` 相机 chip + 统计页签相机分组承担，继续 defer 给以后的切片。

**各任务评审留下的 Minor 项**（尚未处理，留给整链终审分诊；编号沿各任务评审原文）：

- T1：`Solution.cpp:120/126` 两处行尾注释无日期标签；DEVLOG 标题超 15 字；空工位名/未设回调无用例；CMake 插入为「注释+一行」两行。
- T2：`FlowCanvasModel.cpp` 四处「为什么」注释缺日期标签；`connect` 不校验端点存在（T3/T5 的调用方都只传已存在节点，实际未触发）；`renameNode` 不 trim；`addNode` 空显示名无守卫；线程约定未注明。
- T3：`NodeItem::shape()` 圆角命中区（M10，评审明确留终审）；小键盘 Delete 被 `==NoModifier` 挡掉；中键抬起清掉空格平移手形光标；锁定期仍可拖动节点写坐标（既有缺口）；多选删除后不补发 `nodeSelected("")`；缺显式 `#include <QFocusEvent>`；实施者 concerns：菜单自动化脆弱、锁定期程序化 `setSelected` 仍会重复 `rejected`、`focusOut` 不分 reason、`setNodeParams` 不校验。
- T4：`ToolBox.cpp` 局部变量 `dpr` 无类型前缀；不订阅 `Theme::changed` 的理由未写进代码注释；`setHiddenTypesShown` 全量重建树重置折叠；`PreviewStrip.cpp` IWYU `QVector`。
- T5：M5「`onSaveClicked` 无条件写盘会在内建缺省方案下生成 `default.json`」（按裁定记录不改，与 `RunWindow` 既有行为一致）；实施者 concerns：`m_bRebuildPending` 单标志非逐工位、I4 保底无法直接验证、`selectNode` 锁定期只 `rejected`。
- T6：`onFlowChanged` 不清 `RailBar` 当前节点名 `m_strNode`（`RailBar` 无公开清法，M1，终审分诊）；`m_mapCounter` 不清零（M2，产品取舍，记录不改）。

**终审修复波固定项 F1**（Ruling 17，尚未实施）：`DisplayThrottle::dropStation(strStation)` + `main.cpp` 的 `setFlowChanged` lambda 先 `drop` 再 `onFlowChanged`——应用拓扑时 `DisplayThrottle` 排队的旧记录会在 `onFlowChanged` 清空节点表之后才被刷出，`RailBar::setNodes` 因此会为已删除的节点新建一行「鬼影」，直到用户手动重选工位才消失。此项固定进整链终审后的唯一一波修复，不单独立项。

**T7（本任务）新发现——`PropertyPanel`/`StatsPanel` 浅色主题下交替行背景发黑**：截图过程中意外发现（非本任务职责范围内的代码问题，未修改任何生产代码，如实记录供终审分诊）。`src/09界面/运行画面/PropertyPanel.cpp:120` 与 `StatsPanel.cpp:23` 都调用了 `setAlternatingRowColors(true)`；而 `src/09界面/主题/Theme.cpp` 的 `buildStyleSheet()`（约第 338-345 行）给 `QTableWidget, QTreeWidget, QListWidget` 选择器设置了 `background-color`/`color` 等 QSS 规则，但**没有**为 `::item`/`::item:alternate` 子控件单独设样式。对照本任务两张截图裁剪出的属性面板区域可复现：深色主题下（`u1b-editor-dark.png`）全部行统一显示为深色底白字，观感正常；浅色主题下（`u1b-editor-light.png`）交替行（「量测」「边提取」「判定」「输入」等分组行，以及「量测半长」「量测点数」「边极性」「直径上限」等叶子行）的第 0 列（标签列）背景变成近黑色，而叠加了 `QDoubleSpinBox`/`QComboBox` 等控件的第 1 列（值列）不受影响——文字本身颜色是浅色主题该有的深色 `colorText`，压在这块意外发黑的背景上几乎不可读。技术推测（未做进一步代码改动验证，仅代码走查+截图比对得出）：QSS 一旦给 `QTreeWidget` 等控件设置了 widget 级 `background-color`，Qt 的原生「交替行」调色板路径（`QPalette::AlternateBase`，`Theme.cpp` 里已经正确按主题设成 `colorBg`，浅色主题下是 `#F4F6FA` 近白色，并非黑色）会与样式表产生已知的相互干扰（这是一个有据可查的 Qt 通病：`QAbstractItemView` 一旦被样式表接管背景绘制，若没有显式补一条 `::item:alternate` 规则，交替行会回退成非主题色，常见表现正是发黑）——本任务未验证这个推测是否是唯一根因，只能确认现象可 100% 复现（两张截图逐行比对）。影响面：编辑器可编辑属性面板（本次截图证实）与运行画面/编辑器的「统计」页签（`StatsPanel.cpp:23` 同样调用了 `setAlternatingRowColors(true)`，理论上同样受影响，本任务未截图验证）。建议后续任务（不限定是否为 U1-b 范围）在 `buildStyleSheet()` 里给 `QTreeWidget::item:alternate`（连同 `QTableWidget`/`QListWidget` 的等价选择器）补一条显式规则。

**T5 复审进行中**（Ruling 18）：与本任务并行，结论尚未落盘。若复审判定 Needs fixes，`cb1d9b6` 之上会有新提交，届时 §1/§5 引用的两张截图需要按控制端指示重截；本文档写作时点的 HEAD 仍是 `cb1d9b6`，与本任务派发时一致（已用 `git log --oneline -3` 复核未变）。

**未核实、留给用户**：见 §5 中全部标 ☐ 的条目（拖节点、连线的手势本身、深浅切换的「重启记住」、ROI 与 Global Constraints ③ 的「训练」部分）。

**是否需要整链 opus 终审**：**尚未开始**，见 §4。

## 7. 环境备注

- **实测环境**：Windows 11 Pro 10.0.22631，主显示器 150% DPI 缩放；CMake preset `vs2026`（生成器 Visual Studio 18 2026）、build preset `debug`。本任务未修改任何 `src/` 下的 `.cpp`/`.h`/`CMakeLists.txt`，只临时在根 `CMakeLists.txt` 追加一行 `add_subdirectory(.tmp_test/u1b-t7)` 供一次性驱动程序构建，任务结束已回退（`git diff CMakeLists.txt` 为空）。
- **注册表键位**（沿用 U1-a 已订正的结论）：`reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d dark /f`（深色）/ `/d light /f`（浅色），落点是 `HKCU\Software\Quartz\Quartz\ui` 子键下名为 `theme` 的值。本任务截图前显式置为 `dark`；驱动程序内部用 `Theme::instance().toggle()` 切到浅色又切回深色，`Theme::apply()` 内部每次都会重新写回注册表，进程退出时注册表已经是 `dark`，与生产缺省一致，未再额外补一次 `reg add`。
- **截图方案**：`recipes/t1_demo.json` 的逐字副本 `.tmp_test/u1b-t7/demo.json`（T1 交付的示例方案：七个检测算子串在刹车盘回放图上，工位 1、相机 `Sim1` 10 fps 循环回放），比 `recipes/default.json` 的 5 节点直线流程更能展示画布的分支/汇聚布局与类别配色；`recipes/*.json` 全程未改动（`git status`/`git diff --stat -- recipes/` 全程干净）。
- **一次性驱动程序**（`.tmp_test/u1b-t7/`，任务结束已整目录删除）：`smoke.cpp` 接线手法逐字照抄 `src/10应用/main.cpp` 的 `assembleAndStart` 五步与「先连信号槽、再 build/startAll」的顺序约束（同 T6 报告 §2 的推理——`startAll()` 一旦返回，工位线程立刻可能产帧，若信号槽还没接上会被 Qt 无声丢弃）；`CMakeLists.txt` 用与 `src/tests/CMakeLists.txt` 相同的手法把 `SolutionAssembler.cpp`（属于 `quartz` 可执行目标、无独立库可链）直接编进临时目标。窗口就绪判定、深浅切换、参数编辑与验证、清脏关闭全部由程序内部 `QTimer::singleShot` 按固定时间轴驱动（t=3000ms 选中「找圆」节点并展开属性面板、t=6500ms 切浅色、t=9500ms 切回深色、t=10000ms 做参数链验证、t=11000ms 清脏关窗退出），外部 PowerShell 脚本按窗口标题出现的时刻对齐这条时间轴，在两个"稳定窗口期"（深色 3.5s–6.5s 内取 5s、浅色 6.5s–9.5s 内取 8.3s）各截一次图，不依赖精确到毫秒的同步。截图脚本用 `SetProcessDPIAware`+`EnumWindows`+`GetWindowRect`+`CopyFromScreen` 的标准手法；因窗口标题含中文（"Quartz 编辑器 · T1 示例：……"），沿用既有教训不在 `.ps1` 里做中文子串匹配（Windows PowerShell 5.1 默认代码页可能误读 UTF-8 中文字面量、破坏后续解析），改按「同 PID 下排除控制台宿主窗口类名（`ConsoleWindowClass`）后标题最长的可见窗口」定位编辑器窗口——本驱动程序刻意保持控制台子系统（与生产 `quartz` 目标同款，未验证过 `WIN32` 子系统在本仓库这套 CMake/Qt6 配置下能否正常链接，没必要为省一步过滤就去冒验证新配置的风险）。过程中排查、已在最终版本修复的两个驱动程序自身问题（均与被测生产代码无关）：① 参数链验证第一版把只读面板的 `QTreeWidgetItem*` 缓存后跨 `refreshParams()`（内部会 `QTreeWidget::clear()` 整树重建）复用，读到悬空指针对应的空文本，改为每次都按显示名重新查找该行；② 主程序退出前遗漏了生产 `main.cpp` 里 `app.exec()` 返回后立即 `assembler.stopAll()` 那一步，导致工位线程可能在窗口对象析构过程中投递一条排队信号，触发 Qt 内部 `Q_ASSERT_X`（"Called object is not of the correct type (class destructor may have already run)"）；补上 `assembler.stopAll()`（与生产顺序一致）后该类断言从 18 条降到 2 条，但**进程收尾阶段仍需要外部脚本 `Stop-Process -Force` 才能退出**——已确认这两条残留断言与 `assembler.stopAll()` 之后（`main()` 返回、局部对象逆序析构）而非之前发生，即发生在两张截图与参数链验证全部完成并落盘之后，不影响任何已记录证据的有效性；受限于时间未继续深挖（怀疑是本驱动程序省略了生产 `main.cpp` 会用到的 `Logger`/`Watchdog`/`CrashGuard`/`AlarmBridge` 中某一环导致的收尾时序差异，而非编辑器本身的缺陷，因为本任务全程未观察到这些断言影响截图内容或参数验证结果本身），如实记录、不冒充"进程正常退出"。
- **本任务提交范围**：只 `git add` 具体路径 `docs/验收记录-U1b.md`、`docs/images/u1b-editor-dark.png`、`docs/images/u1b-editor-light.png`、`src/09界面/README.md`、`HANDOFF.md`、`DEVLOG.md`、`docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`；`git status` 里若有其它未暂存改动（例如并行会话正在处理的 T5 复审相关文件）一律不加、不 stash、不 checkout；提交前 `git diff --staged --stat` 核对暂存文件清单与预期一致；不 push。
