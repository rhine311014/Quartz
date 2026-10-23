# P2 摸底：检测 / 通用调机现状（2026-10-22，只读）

> P2「从零调试主线」规格的依据之一（另一份 `2026-10-22-p2-survey-align.md`）。子代理只读摸底，行号以 `worktree-q16-tools @ 0b977fd` 为准。

## 1. 撤销 / 重做

- 现有：一个 `QUndoStack` 挂在 `FlowCanvasModel` 上（`src/09界面/编辑器/FlowCanvasModel.h:184-223`），命令 15 种（`src/09界面/编辑器/FlowCommands.h:35-295`）：
  画布增删节点、移动、连线、改名、组合、分支；写参 `LiveParamsCommand`（工作区改参数、上下限页签、取样、调优、粘贴，`FlowEditController.cpp:1545-1605`、`:2837-2874`、`:4709`）；开放项 `LiveExposesCommand`（`:2676`）。
- 快捷键 Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z（`EditorKeys.h:38-40`），工作区与工具流程区也挂同组键（`ToolWorkspace.cpp:472`、`ToolFlowView.cpp:529`）。
- **栈只管一个工位**：每次 `load()` 清栈（`FlowCanvasModel.cpp:135`），换工位、换型、丢弃草稿都触发。
- **不能撤销的**：新建方案 / 工位、配方新建 / 切换 / 改名 / 删除（只有换型失败回滚，`RecipeManager.h:110-117`）；设备窗口相机参数与触发（直写 `Solution::setCameraFeature` / `setStationTrigger`）；通讯页；
  模板训练（`NodeSetupController.cpp:209,236`、`TemplateAccess.cpp:237-241` 直接 `setParam`）；方案 G 画的 ROI（只有「取消」退回，`FlowEditController.cpp:1181-1203`，框选期间 Ctrl+Z 被拦 `:1495`）；
  生产态 `LimitEditDialog`（`RunWindow.cpp:3887`）、节点设置窗口各页（`NodeSetupWindow.cpp:136-262`）；wsTabs（`FlowEditController.cpp:2921`）。
- 另有：上下限总表「撤回本页改动」（`LimitSheetPanel.cpp:209,258-293`）；界面设计器自己一套撤销（`布局/UiEditSession.cpp`）。
- 约束：命令「改了就生效」直写方案；重做再核权限（`setGuard`）；失败的宏撤回并清重做尾巴（`dropRedoTail`，`FlowEditController.cpp:2888`）；登录 / 注销不能触发重装（会抹栈，`FlowCanvasModel.h:33-35`）。

## 2. 新建方案 / 新建工位 / 首次运行

- **新建空白方案：没有**（`Solution::makeEmpty` 存在但界面没人调，`Solution.cpp:545-549`）。配方管理只有另存为、重命名、删除、设为缺省、重新分号、对比、保护（`RunWindow.cpp:855-877`）；
  方案库为空时连「配方…」按钮都藏（`TopBar.cpp:582-584,658-660`）。
- **新建检测工位：界面上没有**；`Solution` 没有 addStation（`Solution.h:54-151`）。往方案里加工位只有：装配向导（编辑器顶栏「＋ 新建装配工位」`EditorToolBar.cpp:86-96` → `AsmCreate.cpp:300` →
  宿主 `window.reloadStations`，`main.cpp:2027-2040`）与 BV 导入（`AlignImport.cpp:1254`）。
- 开机顺序：`--solution` → 缺省配方 → 上次配方 → `recipes/default.json` → 内建 `makeDefault()`（`main.cpp:470-526`）；内建「示例线」= 工位1、相机 Sim1、连续触发、一个模板节点（`Solution.cpp:551-564`）；
  构建把 11 份老格式示例补拷到 exe 旁（`src/10应用/CMakeLists.txt:164-168`），`default.json` 是「刹车盘示例」；开机配方装不上退回临时空方案、打 `bootFallback`、一律拒存（`main.cpp:510-521`、`RecipeDoc.cpp:333-338`）。
- `FirstRunGuide` 三页纯文字（`系统页/FirstRunGuide.cpp:15-30`，开机弹 `main.cpp:2812`）。
- 约束：新建工位要整份重装，受 PLC 控制且没接管时拒（`运行时/LineRuntime.cpp:997`）；要过触发与绑定预检（`Solution.h:130-133`）；新方案落 `recipes/` 顶层、扫描时写死 recipeNo（ADR 0028）。

## 3. 配方层

- 两级文件：`recipes/flows/<流程>.flow.json`（工位与拓扑）+ `recipes/<名>.recipe.json`（流程名、recipeNo、assetDir、`mapParams["工位/节点"]` 全量参数）（`RecipeDoc.h:10-65`）。
- `composeSolution`（`RecipeDoc.cpp:128-203`）：以流程为底稿整份拷——工位、相机（含 features）、comm、link、io、采集序列、标定、node.extra（开放项 / wsTabs / 坐标）全跟流程走；配方只覆盖 `node.params`。
- **曝光不分配方**：在 `cameras.features` 里，存盘写回共用流程文件（`RecipeDoc.cpp:361-378`）；ADR 0028 把「配方引用采集 / 设备设置」推后。对位品种级曝光另存 align `products.json`。
- recipeUnset：合成时缺参数节点按缺省补并打 `extra.recipeUnset`（`RecipeDoc.cpp:171-184`）；改过任一参数撤标记（`Solution.cpp:337,385`）；存盘不写回仍带标记的节点（`RecipeDoc.cpp:413-418`）；
  界面：画布卡片角标（`FlowCanvas.cpp:205,304`）、换型后底栏提示（`RunWindow.cpp:808-818`）、对比显示「未设定」（`RecipeDiff.cpp:140`）。
- 配方管理 `RunWindow.cpp:836-1167`；对比 `RecipeDiffDialog`（`:1113`）、写入其它配方 `RecipePushDialog`（`:1136`）；另存为拷资产并改写路径（`RecipeManager.cpp:267-330`）。
- 换型：顶栏下拉 + 确认窗（`RecipeManager.h:213`）；PLC 控制时拦截 `RunWindow.cpp:3345-3360`；PLC 准备配方走 LineRuntime（ADR 0028 §2）。
- 仓库里没有一份 `.recipe.json`、也没有 `flows/` 目录；配方格式只在「另存为新配方」之后才出现。

## 4. 工位的相机模型

- `StationDef::lstCameras`、触发（模式 / 沿 / 延时 µs / 超时 ms / IO / 同步线）、`vecCaptureSteps`（只能改 JSON）（`Station.h:45-88`）。
- **多相机工位 v1**：软触发只戳第一台（`SolutionAssembler.cpp:610-631`）；**帧源只认第一个 ImageSource 节点**（`StationFrameSource.h:30-34`）。
- 图像源节点参数：source（camera / file / folder）、imageFile、fps、frameIndex、toGray（`06检测工具/01图像源/ImageSourceParams.cpp:23-93`），**没有曝光 / 增益**。
- 工具选输入图：`imageFrom`（缺省「图像源.image」，`NodeRefs.h:51`）；连线时自动绑定（`ImageBinding.h:29-50`）；工作区「连接自…」菜单（`ToolWorkspace.cpp:918-940`）；
  多张输入图（光度立体 / 景深融合，bMultiKey）有序选择器（`:1470-1499`）；第二张图 `imageFromB`（`ImageMathParams.cpp:20`、`ImageTransformParams.cpp:88`）。
- 相机参数在哪改：设备窗口「相机」页参数表，改一格写一格，「曝光时间（µs）」（`DeviceWindow.cpp:323-342,484-490`、`DeviceFeatureModel.cpp:12`）；「工位」页绑定表（`DeviceWindow.cpp:772`）；
  **工作区「图像源」页签是只读 QLabel**，只写「在顶栏『设备』里改」（`FlowEditController.cpp:386-397,2561-2590`）。
- 单位不一：设备窗口 µs；对位窗口品种级曝光 ms（`AlignWindow.cpp:708-712`）；BV 模板级曝光 ms（`BvTemplateEdit.h:79-85`）；采集序列 paramSets 只读。
- 约束：结构参数（像素格式、宽高、偏移）要重建相机，停手 1.5 s 后重装；共用一台相机的几个工位触发模式必须一致（`SolutionAssembler.cpp:638`）。

## 5. 图上 ROI（方案 G）

- 视图：`HalconView::beginRoiDraw / setRoiLiveReport / setCurrentRoi`（`HalconView.h:46-61`），手柄每 150 ms 读一次，停住约 300 ms 算松手、写进参数。
- 控制：`FlowEditController.cpp:665-696,1096-1175`，提交经 NodeSetupController → `PropertyPanel::applyRoi`；换算 `roiFromDrag` / `roiFields`（`ViewGeometry.cpp:346-420`）。
- 形状：能拖画 rect1 / rect2 / circle / ellipse / annulus；polygon 只能改不能拖画；画笔 / 自由线只用于掩模。
- 各工具 ROI：卡尺 `measureRoi` rect2；**找圆 `circleRoi` 是 circle 不是圆环**；拟合直线、找椭圆、找矩形、找顶点、轮廓缺陷 rect2；匹配、读码、OCR、颜色识别、差分比对 rect1；
  斑点、浓淡、成像质量、纹理、划痕按 shape 键三选一（rect1 / rect2 / circle）；**没有工具声明 annulus / ellipse ROI**。
- 定位跟随：ROI 存在参考系，运行时按 `ctx.hoBase` 变换（`CaliperTool.cpp:85-96`）；跟随登记 `baseFollowerSpecs` / `followsBase`（`NodeRefs.cpp:370-416`）；
  `RunReport::inputBases` 只在试跑时记（`FlowEngine.h:42-45`），取样与穴位示教用它把框换回参考系（`FlowEditController.cpp:4460,4797`）。
- **缺口（待实机核）**：方案 G 画框与数值框写进去的是图上坐标原值，提交路径（NodeSetupController、PropertyPanel）里没有逆基准换算——有定位且基准不是单位阵时，框可能落错位置。

## 6. 生产画面

- 出厂布局 12×8：左 rail 2 列；中间画面 7 列；右栏判定块 3×2、检查项 3×4、右栏页签 3×2（`布局/ScreenLayout.cpp:93-125`）；右栏页签 `SideTabsPanel`（P1）；顶栏报警徽标 `setAlarmState`（`TopBar.h:50-54,180-184`）、「单次」、运行态 chip ▾。
- 多工位网格：`StationGrid`（分页、放大、过滤、弹出窗口）+ `StationTile`（工位名·触发、件号、迷你判定块、「改模板」）（`StationTile.h:33-47`、`StationGrid.h:40-81`）。
- **没有单机的整线判定**：大判定块只显示当前选中工位最新一条（`RunWindow.cpp:4041,4219`）；整线判定只在主从横条（`主从/LinkStatusStrip.h:45-47`）；机器级结果区只发 PLC / 通讯、不上屏。
- 约束：HalconView 是原生子窗口，Qt 控件叠不上去（`StationTile.h` 头注释）；布局按方案存 `.layout.json`（ADR 0033）。

## 7. 要退役的入口与窗口深度

- 节点设置窗口 3 个真入口 + 1 个开发夹具：顶栏「模板设置」（`TopBar.cpp:248-252` → `RunWindow.cpp:569`）；左栏 `RailBar::nodeActivated`（`RunWindow.cpp:383`），两者汇到 `requestNodeSetup`
  （`RunWindow.cpp:2856-2882` → `main.cpp:1017-1020`）；图集双击（`RunWindow.cpp:266` → `main.cpp:764-782`）；开发夹具 QUARTZ_DEV（`main.cpp:1390-1399`）。编辑器那条入口已删（`main.cpp:999-1010`）。
- 退役必须保留：`NodeSetupController`（就地编辑也用，`FlowEditController.cpp:630`）；原窗口 7 页签：建模 / 设定 / 区域 / 穴位 / 规则 / 判定 / 输出（`NodeSetupWindow.cpp:211-292`）及多模板清单、穴位示教；
  生产态几道闸：EditParams 权限、方案口令、审计「生产态打开模板设置」、装配工位拒开（`RunWindow.cpp:2869-2880`）。
- 设备窗口：顶栏「设备」→ `RunWindow.cpp:557-560`（调机态 + EditDevice 两道闸）→ `main.cpp:1758-1759`；非模态顶层，6 页：相机 / 工位 / IO / 运动 / 采集序列 / 通讯（`DeviceWindow.cpp:188-196`）；
  子框「绑到哪个工位」（`:640-660`）、导入采集序列（`:1539`）。
- 对位窗口 `main.cpp:1790,1826`。系统设置 `TopBar.cpp:290-294` → `main.cpp:1214-1227`，模态，下面再开存储与存图（`:1175-1210`）、用户管理、查看日志，最深 3–4 级。
- 配方管理最深 5 级：配方管理 → 对比 → 写入其它配方 → 结果框（`RunWindow.cpp:840,1113,1136`）。
