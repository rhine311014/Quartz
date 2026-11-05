# A7-ui-run 审核报告（运行画面 / 装配 / 对位页 / 设备页 / 主题 / 统计 / 主从 / 图像视图）

工作树：`E:\DevelopmentTools\Quartz\.claude\worktrees\p3-visual`（p3-visual-system，d533c496）。只读审核，未改任何文件、未构建、未跑测试。

条数：严重 2 · 重要 1 · 次要 3

---

### 1. 「预览」态下切工位（或流程替换 / 格子重排）直接把状态机掰回「实时」，不还相机——那台相机停在自由出图、工位静默停检，且界面再也退不出来
- 严重度：严重（检测静默停止、漏检；界面谎报「实时」）
- 把握：确定
- 位置：
  - `src/09界面/运行画面/RunWindow.cpp:5344`（`onStationSelected` 无条件 `returnToLive(...)`）
  - `src/09界面/运行画面/RunWindow.cpp:5428-5445`（`returnToLive` 只 `m_stepGate.setMode(Live)`、改顶栏，不调 `leavePreview`，不清 `m_strPreviewStation`）
  - 同样的入口：`RunWindow.cpp:4964`（`onFlowChanged`）、`RunWindow.cpp:5790`（`refreshGridTiles`）
  - 只有 `applyViewMode` 在 `from == Preview` 时才 `leavePreview`：`RunWindow.cpp:5603-5612`
  - `RunWindow.cpp:5690`（`onPreviewFrame` 非预览态在 `takeLatest()` 之前就 return，桥里一直扣着一块帧池块）
  - 装配层拒绝二次进预览：`src/10应用/SolutionAssembler.cpp:1558-1561`
- 触发：顶栏视图模式轮换到「预览」（工位 A 的相机被 `beginPreview` 摘下检测链、改成自由出图）→ 操作员在左栏点工位 B、或点 B 那一格（左栏与网格在预览态都没锁）→ `onStationSelected` → `returnToLive` 把 StepGate 置 Live、顶栏写「实时」、快捷键关。相机 A 仍在装配层的 `m_mapPreview` 里：不再进工位 A 的检测，产线照跑，A 一件都不检，界面却显示「实时」。之后：
  - 再轮到「预览」时若当前工位是 A：`beginPreview(A)` 返回「已在预览中」→ 进不了；若当前是 B：`m_strPreviewStation` 被 B 覆盖，A 永远没人还。
  - 设备窗口对 A 开预览同样被拒（「先在那边停掉」，但运行画面已无入口）。
  - 只有停线 / 重装才清掉。`enterPreview` 那段注释自己就写了「用户在预览期间完全可能点了别的工位（左栏没被禁）」，`applyViewMode` 退预览失败时也写了「绝不能让按钮显示成实时」——两条约定都被 `returnToLive` 这条旁路绕过。
- 依据：
  ```cpp
  // RunWindow.cpp:5344  onStationSelected
  returnToLive(m_pGrid->stationOfTile(m_pGrid->selected()));
  // RunWindow.cpp:5438  returnToLive
  m_stepGate.setMode(StepGate::Mode::Live);   // 没有 leavePreview，m_strPreviewStation 原样留着
  ```
  调用方核过：左栏 `RailBar::stationSelected`、网格 `tileClicked`、`SetupStationList::stationClicked`、手动选点 `refreshManualPick`（6001-6003）、FCPI `applyDisplayFilterNow`（6129-6131）都会走 `onStationSelected`。用例：`src/tests` 里只有 `TestStepGate` 覆盖 Preview 枚举，`setPreviewControl` / 预览态切工位没有任何用例（`grep setPreviewControl src/tests` 为空）。
- 建议修法：把「退出预览」并进 `returnToLive`：`mode()==Preview` 时先 `leavePreview`，失败就留在预览并拒绝这次切换（或预览期间禁左栏 / 网格换工位）；`onPreviewFrame` 非预览态也要 `takeLatest()` 丢帧。

### 2. 检查项双击改上下限：工位名在登录框（嵌套事件循环）之后才取，期间 PLC 切显示 / 换型 / 手动选点会换掉当前工位——上下限写进另一个工位
- 严重度：严重（合格判错：别的工位按错误上下限判定，且对话框不显示工位名，人看不出来）
- 把握：确定（代码路径成立；需要节点同名才会真写进去，否则只报「找不到节点」）
- 位置：`src/09界面/运行画面/RunWindow.cpp:5037-5046`；改当前工位的程序化入口 `RunWindow.cpp:6125-6132`（`applyDisplayFilterNow`，PLC FCPI 切显示时 `m_pRail->selectStation(lstOnly.first())`）、`RunWindow.cpp:6001-6003`（手动选点请求）、`rebuildForNewSolution`（PLC 换型后左栏选回第一个工位）
- 触发：生产态操作员在工位 A 的检查项表上双击 → `item` 已拷贝，但 `PermGuard::require(EditParams)` 弹登录框（exec，工程师输口令要十几秒）→ 这期间 BV 对位线 PLC 按指令切显示工位（FCPI）、或 PLC 换型 → 左栏当前工位变成 B → 登录成功后 `strStation = currentStation()` 取到 B，`strNode` 仍是 A 那一项的节点名 → B 有同名节点（BV 导入生成的位置工位流程同构，节点同名很常见）时打开改限小窗（`LimitEditDialog::Setup` 里没有工位名）→ 写进 B 的判定参数，A 不变。
- 依据：
  ```cpp
  const abi::CheckItem item = itemRef;                       // 5037 项先拷了
  const ItemSpread spread = itemSpread(m_pChecks->items(), item);
  if (!PermGuard::instance().require(Capability::EditParams)) return;   // 5041 嵌套事件循环
  const QString strStation = currentStation();               // 5042 工位此刻才取
  ```
  注释 5034-5036 已经意识到登录框期间「引用当场悬空」，但只拷了 item，没把工位一起钉住。`CheckItem` 本身不带工位名。没有用例覆盖「登录期间换了当前工位」。
- 建议修法：在 `require` 之前取 `strStation`（与 item、spread 同一时刻），之后再核一次该工位、该节点仍在；小窗标题带上工位名。

### 3. SPC 基线全同值（σ̂ = 0）冻结后，八条判异规则永久不报，偏多远都不标红
- 严重度：重要（SPC 告警静默失效；不影响判定本身）
- 把握：确定
- 位置：`src/09界面/统计/SpcMath.cpp:94-99`（`sigmaOffset` σ≤0 恒返回 0）、`SpcMath.cpp:123`（规则①用 z 判）、`src/09界面/统计/SpcStore.cpp:138-145`（`computeLimits` 返回 bValid=真即冻结）
- 触发：一项检查的前 50 件取值相同（计数类 / 量化读数，如缺陷数恒 0、某尺寸被量化到同一档）→ `computeLimits` 给 MR̄=0、σ̂=0、UCL=LCL=中心，`bValid` 为真 → `bFrozen=true`。此后任何新点 `sigmaOffset` 都返回 0：①超 3σ、②九点同侧、⑤⑥⑧都判不出；控制图上点画在 UCL 之外却不标红，也不发 `violation`。只有手点「重算基线」或规格限变化才解。
- 依据：
  ```cpp
  double sigmaOffset(double dValue, const SpcLimits& lim) {
      if (lim.dSigmaWithin <= 0.0) return 0.0;   // 注释：「那时所有点都在中心线上」——冻结之后的新点并不在中心线上
  ```
  `TestSpcMath.cpp:55-68` 只钉了全同值时限线的取值与「能力指标不出」，没有「σ=0 之后来一个偏离点」的用例。
- 建议修法：σ̂=0 时不冻结（等基线里出现变化再算），或 σ̂=0 时把「偏离中心线」直接判为规则①（并在面板上说明基线无波动）。

### 4. 设备页 IO：输出按钮的槽里同步重建右栏，可能在按钮自己的 `clicked` 里把它 `delete` 掉
- 严重度：次要（可能崩溃，窗口很窄）
- 把握：可能
- 位置：`src/09界面/设备页/DeviceWindow.cpp:1237`（按钮 `clicked` → `onIoOutputClicked`）、`DeviceWindow.cpp:1291-1305`（末尾 `pollIo()`）、`DeviceWindow.cpp:1276-1289`（快照失败 / 路数变了 → `onIoSelected()`）、`DeviceWindow.cpp:1188-1191`（`delete m_pIoInner`，按钮就在里面）
- 触发：IO 设备在两次 300 ms 回读之间被拆掉（产线停机 Halt 会关 IO、换型 / 重装中）→ 操作员此刻点了一路输出 → `fnIoWrite` 失败 → `pollIo()` → `fnIoSnapshot` 失败（`deviceOf` 找不到）→ `onIoSelected()` 当场 `delete m_pIoInner`，被点的 QPushButton 还在自己的 `clicked` 发射栈里。`onIoSelected` 头注释写「这里不在它自己的事件处理里」，与这条路径不符；同文件运动页对同一情形专门推迟一拍（`refreshMotion(true)` → `QTimer::singleShot(0, …onMotionSelected)`，1547-1549），IO 页没有。Qt 的 `QAbstractButtonPrivate::click` 有 QPointer 守卫，多数情况下能活下来，故标「可能」。
- 建议修法：从按钮槽进来的 `pollIo` 改成推迟一拍重建（同运动页的 `bDeferRebuild`），或 `m_pIoInner->deleteLater()`。

### 5. 检查项表四列 `ResizeToContents` + 每条记录逐格 `setText`，行多时主线程每 100 ms 重量整列
- 严重度：次要（性能；行数大时界面卡顿）
- 把握：可能
- 位置：`src/09界面/运行画面/CheckItemTable.cpp:173-177`（序号 / 实测 / 合格范围 / 判定四列 `ResizeToContents`）、`CheckItemTable.cpp:240-287`（`rebuild` 逐格 `setItem` / `setText` / `setData`），调用频率来自 `RunWindow::onFlushed`（每工位 ≤10 次/秒）
- 触发：逐个检测 / 固定穴位的工位一件出上百个检查项（`#k` 实例）→ 当前工位每条记录都整表逐格改字。这正是项目记忆「QTableWidget 自动列宽的 O(n²) 卡死」与审核共用说明里列的那条（HistoryPanel 实测 200 行一次 15.6 s）；同目录 AlarmPanel / HistoryPanel / LimitSheetPanel / RecipeDiffPanel 都已改成 Interactive + 填完量一次，唯独这张最高频的表没改。
- 建议修法：同其它面板：Interactive，`rebuild` 里 `setUpdatesEnabled(false)` 填完再 `resizeColumnsToContents()` 一次（且只在行数 / 列内容宽度变了时量）。

### 6. 单帧态下弹出工位独立窗口，会把主网格里冻住的那一格换成最新一帧，与右栏判定不同源
- 严重度：次要（显示不同源）
- 把握：确定
- 位置：`src/09界面/运行画面/RunWindow.cpp:5934-5936`（`popOutStation` → `feedTile(strShown, latest, true)`）、`RunWindow.cpp:5848-5865`（`bThroughFreeze` 为真时解冻 → 画 → 再冻）
- 触发：单帧态停在第 N 件（右栏判定块 / 检查项表是第 N 件）→ `m_mapLatest` 在单帧期间照常更新到第 N+k 件 → 右键当前格「弹出」→ `feedTile(..., true)` 穿透冻结，主网格那格换成 N+k 件的图与迷你判定，右栏仍是 N 件。代码多处注释（终审 I3 / D4）把「图与判定不同源」列为要防的缺陷。
- 建议修法：弹窗首帧只喂弹窗（`feedPopOut`），不经 `feedTile` 碰主网格。

---

## 违反模块规定

本次读到的范围内没有找到确定违反 `src/09界面/README.md` 或 docs 明文的地方。两处相关说明：
- 第 1 条与 `RunWindow.cpp` 自己在 `applyViewMode` / `enterPreview` 里写下的约定（「退不出预览就绝不能显示成实时」「预览期间左栏没被禁」）冲突，属于实现与本类约定不一致，不是 README 条文。
- 文档之间不一致（不是代码缺陷）：`docs/superpowers/specs/2026-10-19-quartz-q14d-rulings.md:59` 写「金标巡检要『做标定』」，而 `docs/adr/0034-line-control-widgets-share-the-top-bar-rule.md:20,28` 与 `q14b-rulings.md:45` 写「金标巡检不要能力」；代码（`RunWindow::onBoundGoldenPatrol`、`AsmDashboard`）按后者实现。

## 覆盖范围

精读（全文或主要部分）：
- 统计/：`SpcMath.cpp`、`SpcStore.cpp`、`SpcChart.cpp`、`SpcPanel.cpp`、`SpcGroups.cpp`（全文）
- 图像视图/：`GlImageView.cpp`、`ImagePyramid.cpp`（全文）；`ImageViewPorts.cpp`（只看选点坐标转发）
- 主题/：`Theme.cpp` 的样式表生成（370-988）、`ThemedWidgets.cpp`（全文）
- 运行画面/：`TopBar.cpp`（全文）、`ElidedChip.cpp`、`StepGate.cpp`、`DataVizModel.cpp`（全文）；`RunWindow.cpp` 约 4000 行（1-820、1190-1330、1425-1525、1995-2335、2636-2665、2826-2850、3198-3870、3928-4160、4491-4790、4914-6336）；`HalconView.cpp` 100-350；`CheckItemTable.cpp` 150-290；`StationGrid.cpp` 1-200；`DataVizWidgets.cpp` 200-320
- 设备页/：`DeviceWindow.cpp` 180-990、1150-1660（相机参数、预览、撤销登记、IO、运动点动 / 停止 / 解除 / 复位）
- 对位页/：`AlignPageModel.cpp` 275-595、740-1016；`AlignWindow.cpp` 1330-1525（示教）
- 装配/：`AsmVarsUndo.cpp`（全文）、`AsmTracePanel.cpp` 50-130、`AsmDashboard.cpp` 600-660
- 主从/：`LinkStatusText.cpp`（全文）
- 为核实调用方读过：`src/10应用/main.cpp`（预览、装配钩子、SPC 接线）、`SolutionAssembler.cpp` 预览段、`DeviceIoHooks.cpp`、`DeviceMotionHooks.cpp` 开头；`src/tests/TestSpcMath.cpp` 部分

只做了 grep / 局部扫描、没有精读：`CommPage.cpp`、`AsmStageBoard.cpp`、`AsmInspector.cpp`、`AsmMachinePanel.cpp`、`RecipePush*.cpp`、`RecipeDiff*.cpp`、`ViewGeometry.cpp`

没读：装配/`AsmWizardPage.cpp`（3434 行）、`AsmWizardModel.cpp`、`AsmPositionTable.cpp`、`AsmMachineView.cpp` 与各 `*Rows.cpp`；对位页/`BvTemplateEdit.cpp`、`BvTemplateBar.cpp`、`AlignFieldSpec.cpp`、`AlignCalibRows.cpp`、`AlignTeachFlow.cpp`、`AlignManualPick.cpp`、`AlignStatusPanel.cpp`；设备页/`CommPageModel.cpp`、`CommUndo.cpp`、`DeviceFeatureModel.cpp`、`StationBindingModel.cpp`、`AcqSequenceListModel.cpp`；运行画面/`PropertyPanel.cpp`、`PropertyModel.cpp`、`RailBar.cpp`、`Expose*`、`InteractWidgets.cpp`、`ViewWidgets.cpp`、`SystemWidgets.cpp`、`DesignWidgets.cpp`、`FreePlacer.cpp`、`LimitSheet*.cpp`、`HistoryPanel.cpp`、`AlarmPanel.cpp`、`LogPanel.cpp`、`StatsPanel.cpp`、`StatusFooter.cpp`、`PersistFooter.cpp`、`VerdictBlock.cpp`、`StationTile.cpp`、`GridTiles.cpp`、`StationPopOut.cpp`、`ViewLayer.cpp`、`SideTabsPanel.cpp`、`HalconView.cpp` 其余部分；主题/`Icons.cpp`、`QuartzStyle.cpp`、`ToolCatalog.cpp`；图像视图/`TileGrid.cpp`、`ViewToolBar.cpp`；主从/`LinkStatusStrip.cpp`。这些文件里的问题本报告没有覆盖。
