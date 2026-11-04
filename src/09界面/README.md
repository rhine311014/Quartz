# 09界面（quartz_ui，QtWidgets）

| 子目录 | 放什么 | 切片 |
|---|---|---|
| `运行画面/` | 全屏第二窗口：判定大字、检查项清单、改公差、人工复判、换型、看板（S0-b2 空壳与插件面板；S0-b3 工位列表与计数；U1-a Task 4 起重组为五区固定布局——顶栏/工位节点栏/图像/右栏判定与页签/底栏，去悬浮抽屉，主题接线；U1-b 起参数入口/ROI 在图编辑/训练链整体迁到 `编辑器/`，本窗口参数页签固定只读；U1-c 起图像区由单个 `HalconView` 换成 `StationGrid` 多工位网格平铺，顶栏「冻结」单按钮换成「实时/单帧」两段开关 + 「下一帧」逐帧步进） | S1 |
| `编辑器/` | 独立窗口的 LabVIEW 式节点画布流程编辑器（E1 布局）：拖节点、连线、改参数（20261004 起改了就生效，没有「应用到运行」这一步）；U1-b 起恢复 U1-a 从运行画面移除的参数编辑入口 / ROI 在图编辑 / 形状匹配训练链，**U1-d Task 6 起这三条图上交互全部转交 `节点设置/`**，编辑器职责收窄为「改拓扑 + 本地试跑」 | U1-b |
| `节点设置/` | 独立窗口的**单节点**设置台（U1-d）：静态工作图 + 可编辑参数面板 + 训练/掩模/负区域/检视/ROI 在图编辑 + 本地试跑「运行到此」。编辑器与运行画面都能打开它，**产线跑着也能改**（参数/ROI 经 `Solution::setParam` 热更新即时生效、模型训完下一轮生效、不停机） | U1-d |
| `工位页/` | 工具链列表、属性表（按 ParamSpec 渲染）、带叠加层的图像视图、在图 ROI 编辑 | S1 |
| `设备页/` | 相机与 PLC 卡片，带真实状态；设备窗口六页：相机、工位、IO、运动、采集序列、通讯（Q15b：`CommPage` 通讯插件实例，后端只走 `CommHooks`，纯逻辑在 `CommPageModel`） | S2 / S3 / Q15b |
| `标定页/` | mm/px 与坐标系标定 | S5 |
| `系统页/` | 账号、审计、诊断包、主从状态 | S4 / S5 |
| `向导/` | 四步：图从哪来、加检查项、判定、发给设备 | S5 |
| `登录/` | 登录框 | S5 |
| `布局/` | 操作员画面与界面设计页（Q14a，设计 `docs/superpowers/specs/2026-10-19-quartz-q14a-designer-design.md`、ADR 0033）：画面文档 `UiDoc`（视图 / 运行视图 / 网格，`<方案>.layout.json` version 2；读到 12 × 8 格的旧文件按格换算（与原屏差 1–2 px），读坏能修就修；组合根的读存 `uiLoadDocFor` / `uiDocSaverFor`）、控件种类表 `UiCatalog`（分类 / 尺寸 / 单例 / 属性规格，唯一出处）、几何纯函数 `UiGeometry`（吸网格、按比例映射、对齐、手柄、遮挡）、编辑会话 `UiEditSession`（全部编辑判据与整份快照撤销）、调机态第 4 号子页 `UiDesignerPage`（工具条 / 控件库 / 视图页签 / 状态行 / 停手 0.5 s 存盘）+ 工作区 `UiDesignCanvas`（预览 + 只画的选择层，鼠标与按键由它本身收；手势判据见设计 §4）+ 属性面板 `UiPropertyPanel`（改了就生效、值变原地刷）。旧格式读入 `ScreenLayout` / `LayoutSet` 留作迁移；生产态的自由摆放在 `运行画面/FreePlacer`，标签 / 矩形两种样式控件在 `运行画面/DesignWidgets`。Q14c：属性类型 `UiPropType::Expose`（开放项下拉按控件种类过滤、可手填、不就地补全；`setCatalog` 多一个开放项表、设计页上下文 `vecExposes`），预览三种参数控件。Q14e：属性类型 `Real` / `Image` / `Cells`（小数框、选图拷进方案资产目录、单元格小表）、视图的背景图与偏移（`strBgImage` / `ptBgOffset`，工作区画背景图）、设计页上下文 `strAssetPrefix`；改属性后整份按种类表再收拾（跨键：单元格按行列）；Q14g：用户界面文字的多语言 `UiI18n.h/.cpp`（可翻的键、套译文、视图名 `mapNames`、随种类收拾、导出 / 导入 Qt 的 `.ts`，见 TestUiI18n）、属性面板「翻译」组与单元格译文行、会话 `setTranslation` / `setViewNameTranslation` / `importTranslations`、工具条「导出翻译…」「导入翻译…」「100%」（工作区套滚动区） | Q14a / Q14c / Q14e |

| 运行画面组件 | 放什么 | 切片 |
|---|---|---|
| `RunWindow.h/.cpp` | 运行画面主窗口，五区固定布局的装配点（U1-a Task 4 由 S1-b/S2-b 落地时的浮层式窗口类改名而来）：顶栏/水平分割器（工位节点栏\|图像\|右栏）/底栏，去悬浮抽屉与浮动按钮；ROI 在图编辑与训练链已删除，迁 U1-b 流程编辑器；U1-b Task 6 新增 `onFlowChanged`/`refreshParams`/`currentStation`/`currentNode`，接组合根注入的 `FlowEditController` 联动；U1-c Task 3 起 `m_pView`（单个 `HalconView`）换成 `m_pGrid`（`StationGrid`），`onFlushed` 改三段式（全工位喂格 + 选中工位过 `StepGate` 走右栏），新增 `m_stepGate`/`m_stepTimer` 与 N/→ 两个「下一帧」快捷键；U1-d Task 6 新增信号 `nodeSetupRequested(station,node)`（顶栏「模板设置」点击时补上 `RailBar` 当前选中后发出，节点名为空则不发、底栏提示）与只读访问器 `currentFrame(station)`（取 `StationGrid::view()->currentFrame()`——**格子里那一张**，与用户眼睛看到的同源），`onStationSelected`/`onNodeSelected`/`onFlowChanged` 三处按 `!currentNode().isEmpty()` 现算「模板设置」按钮可用性；**09-30 调机界面改版**（用户效果图）：调机态左栏 判定块 / 五步 / 工具目录，中央 编辑器顶栏 / 图像（预览条）/ 节点画布，右栏属性页签「参数｜结果｜流程」通高（②④ 步换该步面板，同样通高）；编辑区顶栏换工位时左栏跟过去（`onEditorStationSwitched`） | 已落地（S1-b）；U1-a Task 4 五区重组；U1-b Task 6 接编辑器；U1-c Task 3 接网格与步进；U1-d Task 6 接节点设置窗口 |
| `TriggerModeText.h` | `triggerModeText(TriggerMode)`：触发模式中文映射（连续/硬触发/软触发/通信），从 U1-a 修复波加在 `RunWindow.cpp` 里的映射抽出成头文件，供 `RunWindow` 与 `编辑器/EditorToolBar` 共用 | U1-b Task 4 抽取 |
| `ViewGeometry.h/.cpp` | 视图几何与 ROI 换算；`overlayColorName` 按主题令牌取色 | 已落地（S1-b）；U1-a Task 4 主题接线 |
| `HalconView.h/.cpp` | HALCON 窗口承载；图像区底色跟主题令牌 `colorImageBg`（**10-04** 浅色主题改浅灰，运行中切主题 `applyThemeBackground` 用 set_window_param 实时换色；浅色主题沿图外沿画 `colorImageEdge` 描边；画笔 / 画框预览加黑色衬边、编辑区域显示按图幅裁）；U1-c Task 2 起 `redraw()` 补 `!isVisible()` 早退（放大态隐藏的格不白画，重新可见时 `showEvent`+`paintEvent` 补齐）；**09-30 方案 G**：拖拽画框（`beginRoiDraw`）、手柄实时回报（`setRoiLiveReport` / `roiLiveChanged`）、`setCurrentRoi`、`zoomStep` / `zoomChanged`；resize 改 `resizeSnapped`（棘轮修复） | 已落地（S1-b）；U1-a Task 4 主题接线；U1-c Task 2 隐藏格优化 |
| `GridShape.h/.cpp` | `struct GridShape{int nRows,nCols;}`、纯函数 `gridShape(int nStations)`：工位数→网格行列（1→1×1，2→1×2，3–4→2×2，5–6→2×3，7–9→3×3，>9 封顶 3×3，调用方只铺前 9 个）；QtCore 级，无 Qt 事件循环依赖，`TestGridShape` 覆盖 | U1-c Task 1 |
| `StepGate.h/.cpp` | 逐帧步进状态机（QtCore 级，可测）：`Mode{Live,Step}` + `setMode`/`arm`/`armed`/`admit`/`timedOut`；实时全放行，单帧默认拦截，`arm` 一次放行恰好一条后回到拦截，1 s 无帧超时回退一次；`TestStepGate` 覆盖 | U1-c Task 1 |
| `StationTile.h/.cpp` | 多工位网格里的一格：顶部条 22 px（工位名·触发模式·件号·迷你判定块）+ 内嵌 `HalconView`（`HalconView` 是原生 HWND，普通 Qt 子部件叠不上去，选中外框由本类自绘在其外围内缩 2 px 处，点击/双击靠 `eventFilter` 捕获 `HalconView` 的鼠标事件转发）；`clicked`/`doubleClicked` 信号 | U1-c Task 2 |
| `StationGrid.h/.cpp` | 按 `gridShape` 把 N 个 `StationTile` 排进 `QGridLayout`；`setStations`/`showRecord`/`setVerdict`/`setPartNo`/`setSelected`/`setFrozen`/`clearStation`/`setZoomed`（双击放大只显示选中格，其余 `setVisible(false)` 不 delete）/`view(name)`；`tileClicked`/`tileDoubleClicked`/`overflow` 转发信号，本类不认识 `Solution`/引擎，只管格子怎么摆 | U1-c Task 2 |
| `FreePlacer.h/.cpp` | 生产态自由摆放（Q14a R13）：按运行视图的设计矩形逐个 setGeometry、按先后 raise；自己在中央区上装事件过滤器，改尺寸时按比例重算；调机态 `clear()` 放手（网格接手） | Q14a |
| `DesignWidgets.h/.cpp` | 标签 `LabelWidget`（Q14c：可连开放项，`setExposeText` / `decimals`，值来之前显示「〈名字〉」）/ 矩形 `RectWidget`（Q14a 新加的两种样式控件）：运行画面与设计页预览同一个类，属性键同 `UiCatalog`，颜色空 = 跟主题 | Q14a |
| `SystemWidgets.h/.cpp` | 产线控制控件（Q14b，ADR 0034）：执行控制 `RunControlWidget`（两颗自画圆按钮：单次 / 连续——连续那颗启动 / 停止 / 复位）、执行状态 `LineStateWidget`（圆角字块，运行 / 停止两套可配，出错 / 停机 / 忙用主题色）、接管开关 `TakeOverWidget`（拨动开关 + 锁）；只管画与发信号，状态由 `LineStateView` 的 `lineWidgetStateOf` 算好交进来（与顶栏同一份规则）；设计页预览同一个类、画示意状态 | Q14b |
| `RunWindow.h/.cpp`（Q14a 接线） | `setUiDoc`（先随方案类型换套）/ `applyRoleView`（按角色挑运行视图上屏）/ 实例按「视图/控件」缓存 / `openUiDesigner`（调机态第 4 号子页）/ `closeUiDesigner` / `reloadUiDoc`（换型先关后读）/ 关窗先存 | Q14a |
| `ExposeBinding.h/.cpp` | 控件连开放项的纯逻辑（Q14c，ADR 0035）：设计页下拉的项与按种类过滤（`uiExposeEntriesOf` / `exposeFitsKind`）、按名字找（不分大小写，`exposeBindingOf`：结构上改不了的原因——找不到 / 从机 / 没规格 / 锁定）、参数值（缺省回落）与显示文字、组合框值清单（自定义「值=显示;…」优先）、灯、参数控件的状态（`exposeParamStateOf`：范围、小数、单位、只读原因的先后）、写之前换值与同值判断；Q14f：滑动条 / 单选组 / 文本框的过滤（文本框不连选项型）、滑动条要规格量程、文本框打的字严格换算 `exposeValueFromText`、类型范围 `typeRangeOf` | Q14c / Q14f |
| `ExposeWidgets.h/.cpp` | 改开放参数的三种控件（Q14c）：数字调整框 `ParamSpinWidget`（回车 / 失焦立刻交、箭头停 400 ms 再交、正在改时刷新不覆盖、交过之后必回显）、复选框 `ParamCheckWidget`、组合框 `ParamComboWidget`；只管画与发 `valueEdited(名字, 值)`，状态由运行画面交；外框不按子控件最小尺寸撑；设计页预览同一个类 | Q14c |
| `ViewWidgets.h/.cpp` | 视图选择（Q14d，ADR 0036）：对话框按钮 `DialogButtonWidget`（状态由纯函数 `uiDialogTargetOf` 算好交进来）、选项卡视图 `TabViewWidget`（页签条 + 每页一个宿主，页由运行画面按角色交）、对话框窗口 `ViewDialog`（标题 = 视图名、内容按屏幕 90% 缩、关了就删；20261028 P2-h6 起运行画面不再开它，只剩 `fitContent` 纯函数与用例）；Q14g：语言选择 `LanguageSelectWidget`（下拉「本族语名 (代码)」、不抢焦点不吃滚轮、用户选了发 `languageChosen`） | Q14d / Q14g |
| `RunWindow.h/.cpp`（Q14g 接线） | `m_strUiLang`（启动取程序装上的语言）；建实例时套译文、页签名与对话框标题按语言；语言选择 `LanguageSelectWidget`（`ViewWidgets`）排队连 `setUiLanguage`：写设置 `ui/language`、记审计、整批重建实例（同换文档）、底栏说程序文字重启后换 | Q14g |
| `InteractWidgets.h/.cpp` | 交互补齐的三种参数控件（Q14f）：滑动条 `ParamSliderWidget`（量程取规格、松手交 / 键盘停 400 ms 交、没焦点不吃滚轮、悬停值与量程）、单选按钮组 `ParamRadioWidget`（一项一行、点了交、放不下的藏起并悬停说）、文本框 `ParamTextWidget`（回车 / 离开交、编辑时活动底色、打字时刷新不冲掉）；状态由 `exposeParamStateOf` 算好交进来，设计页预览同一个类 | Q14f |
| `RunWindow.h/.cpp`（Q14f 接线） | 三种交互控件的实例（`valueEdited` 排队连 `onExposeEdited`）、`refreshExposeWidgets` 按种类交状态；`onExposeEdited` 把文本框交上来的字走 `exposeValueFromText`（不是数 / 不是整数 / 超出类型范围拒并说） | Q14f |
| `DataVizModel.h/.cpp` | 数据可视化的纯逻辑（Q14e，ADR 0037）：趋势缓存 `ExposeTrendStore`（按工位 + 节点 + 引用、只记登记的项、全速逐件记）、表格单元格属性与填格 `uiTableFill`（多值铺开、撞上别的连接格停、截掉的说一声）、函数图量程 / 刻度、拷图 `uiImportImage`（按内容命名拷进方案资产目录） | Q14e |
| `DataVizWidgets.h/.cpp` | 表格 `TableWidget`、函数图 `FunctionPlotWidget`（QPainter 自绘：边界带、2 条以上画图例）、图片框 `PictureBoxWidget`（保持比例 / 拉伸 / 原尺寸、找不到画虚线框）、视图背景层 `ViewBackdrop`（宿主最底下一层）；设计页预览同一个类 | Q14e |
| `RunWindow.h/.cpp`（Q14e 接线） | 三种控件的实例；`refreshTable`（格子现算：参数取方案值、结果取那个工位最近一件）/ `refreshPlotValues`（本件的多个值）随 `feedBound`；`noteTrendRecord`（接桥的全速记录）+ `registerTrends`（摆面板、开对话框后按函数图登记）+ `refreshTrendPlots`（100 ms 合并、只画看得见的）；`applyViewBackdrop`（主窗口 / 选项卡页 / 对话框各一层背景，调机态藏）；换型清趋势 | Q14e |
| `RunWindow.h/.cpp`（Q14d 接线） | 实例按「宿主前缀 \| 视图/控件」缓存（`boundWidgetIn`：主窗口前缀空、选项卡页 `tab:<键>`、对话框 `dlg:<视图>#<序号>`）；`placeViewInto`（内建面板只在主窗口）；`refreshTabPages`（按角色交页、页变了先摘旧实例）；`onDialogButton` / `openViewDialog`（同一视图只开一个；20261028 P2-h6：开在主窗口的视图栈上——`ViewLayer` 一层，顶上「‹ 返回 · 视图名」，层里再开压一层、已开的退到它那层）/ `closeViewDialogs`（调机态、换文档全关，换角色退掉不能访问的那层及以上）；层删了按前缀摘实例；`readOnlyKey`：只读视图里执行控制 / 接管 / 按钮 / 开放参数控件压灰 | Q14d |
| `RunWindow.h/.cpp`（Q14c 接线） | 三种参数控件的实例（排队连 `onExposeEdited`）；`refreshExposeWidgets`（接在 `refreshLineWidgetsFrom` 末尾：参数值、可改与否跟着受控）；`feedBound` 给连了开放结果的标签 / 灯喂这一件；`onExposeEdited`（过「修改参数」、现找再核、同值不写、`setParam`、读回、底栏、`paramCommitted`）；开放项连接按名字缓存（摆面板 / 换型 / 换文档清） | Q14c |
| `RunWindow.h/.cpp`（Q14b 接线） | `refreshLineWidgets` / `refreshLineWidgetsFrom`（`refreshLineState` 用同一份事实、摆完、体检忙闲变了、接体检页、摘掉运行时把产线状态交给系统控件与动态按钮）/ `onRunControlClicked`（核看到的命令再启停）/ `requestSingleRun` · `requestTakeOver` · `requestRelease`（从运行态菜单抽出来与控件共用）/ 绑定按钮「金标巡检」`onBoundGoldenPatrol`（生产中只巡安全的工位：`patrolBlockOf` 缓存体检控制器 `productionPatrolEntry` 的判断）/ 看板被拒撤回 / 确认报警先过「确认报警」能力闸；控件与按钮的信号一律排队连接 | Q14b |
| `PropertyModel.h/.cpp` | 属性行模型 | 已落地（S1-b） |
| `PropertyPanel.h/.cpp` | 属性面板（从 S1-b 悬浮属性抽屉抽取）：`setReadOnly(true)` 后只显示不可编辑，运行画面右栏「参数」页签用只读模式，U1-b 流程编辑器复用可编辑模式 | 已落地（U1-a Task 3） |
| `RailBar.h/.cpp` | 工位节点栏，最小宽 140；颜色跟主题令牌，`Theme::changed` 时重画；09-30 P2：节点行激活（双击 / 回车）发 `nodeActivated`，运行画面据此直接开模板设置（`RunWindow::requestNodeSetup`） | 已落地（S1-b）；S2-b 补相机离线/看门狗告警标红（`setStationAlarm`）；U1-a Task 4 主题接线 |
| `VerdictBlock.h/.cpp` | 判定块（右栏顶部，固定高 160）：大字 OK/NG/--，底为判定色时固定白字；09-14 起按网格格子定高；09-30 调机态挪到左栏顶部（生产态仍按用户布局） | 已落地（U1-a Task 3） |
| `CheckItemTable.h/.cpp` | 检查项表（右栏「判定」页签）：五列，数据经 `CheckItemRows.h` 格式化 | 已落地（U1-a Task 3） |
| `TopBar.h/.cpp` | 顶栏（固定高 44）：产品/方案/工位/运行态/相机链路展示 + 启停/「实时 \| 单帧」两段互斥开关 + 「下一帧」（缺省隐藏，仅单帧态可见）/编辑流程/**模板设置**/主题几个按钮；U1-c Task 3 起旧「冻结」单按钮的 `setFrozen`/`freezeToggled` 已删除，只认 `setViewMode`/`viewModeToggled`+`nextFrameClicked` 这一条线；U1-d Task 6 加「模板设置」按钮（摆在「编辑流程」右边——两者是运行画面上仅有的两个"从看跳到改"的入口）+ `nodeSetupClicked()` + `setNodeSetupEnabled(bool)`，**缺省禁用且是禁用不是隐藏**（动作一直存在，只是没选中节点时不知道设置哪一个），可用性由 `RunWindow` 现算；**09-30 P2**：「模板设置」移出 `setEditEntriesVisible`，两态都在（用户：生产界面要能直接改模板），只靠「改参数」权限门 | 已落地（U1-a Task 3）；U1-c Task 2/3 冻结换实时/单帧+下一帧；U1-d Task 6 加「模板设置」 |
| `StatusFooter.h/.cpp` | 底栏（固定高 32）：件号/OK-NG/节拍/丢帧四个计数 chip + 自清提示 | 已落地（U1-a Task 3） |
| `StatsPanel.h/.cpp` | 统计面板（右栏「统计」页签，U1-a Task 4 起不再悬浮）：两列「项\|值」树，相机/队列/工位/看门狗四组，各挂实例子树；可见（页签在前台）时 1 秒轮询 `RuntimeStats`，相机离线/看门狗告警时整行标红 | 已落地（S2-b）；U1-a Task 4 改嵌页签 |

没有任何算子专用对话框。需要 OpenCV 或 HALCON 绘图的地方只在界面线程，且不进 worker。

| 编辑器组件 | 放什么 | 切片 |
|---|---|---|
| `FlowCanvasModel.h/.cpp` | 画布的纯模型层（不依赖 `QGraphicsScene`，测试进程可离屏构造）：草稿 `Flow` + 坐标、`addNode` 去重命名 + 缺省参数、`removeNode`、`connect`/`disconnect`（成环拒绝并给出环上节点）、`moveNode` 写回 `dPosX/dPosY`、`autoLayout()`、`validate()`、相对上次应用基线的 `dirty()` | 已落地（U1-b Task 2） |
| `NodeItem.h/.cpp`（20260918 加**标题条左侧的启用勾选框** `enableBoxRect()` + `setNodeEnabled()`（09-29 由 `setEnabled` 改名，免得遮蔽 QGraphicsItem 的同名非虚函数）停用态压暗、`NodeState::Skipped` 档；▶ 改发 `runRequested` → 画布的 `runOnlyNodeRequested`「只运行本节点」） | N1 卡片 `QGraphicsObject`：标题条按 `ToolCatalog::categoryColor` 上色 + 中文名、两行结果/耗时、左右 `PortItem`、边框按运行结果着色、选中琥珀外框；U1-d Task 3 起标题条右上角多一个 `kHeadH×kHeadH` 的 ▶ 热区（`static runButtonRect()` 是 `paint`/`mousePressEvent`/`mouseReleaseEvent` 三处共用的唯一判据，`TestNodeItemHitZone` 钉住其几何契约）→ 发 `runRequested()` = 「运行到此」；成对重写 press/release 两个事件并**不调基类**，因为基类把选中推迟到 release 才做，只吃 press 挡不住"点 ▶ 顺手改选中"；`state()` 是给一次性驱动程序断言用的只读访问器 | 已落地（U1-b Task 3）；U1-d Task 3 加 ▶「运行到此」 |
| `WireItem.h/.cpp` | 三次贝塞尔 `QGraphicsPathItem` 连线；NG 变红；悬停加粗；可选中删除 | 已落地（U1-b Task 3） |
| `FlowCanvas.h/.cpp` | `QGraphicsView`/`QGraphicsScene` 场景层：按模型重建场景（`rebuildScene`）、拖动/连线/删除/重命名/右键菜单/缩放/平移/框选/适配（`fitAll`）；运行态着色 `applyBriefs`/`clearBriefs`；按名字选中节点 `selectNode`；成环高亮 `highlightCycle`。用户的每个动作都先转成一次模型调用，模型拒绝就不改场景图形。U1-d Task 3 新增信号 `runToNodeRequested(strName)`（卡片 ▶ 与右键菜单「运行到此」两个入口，菜单项置顶 + 分隔线；名字由 lambda 里 `pItem->nodeName()` 现问，不捕获建卡片时的旧名）。`setSelectionLocked` 在 U1-d Task 6 之后**无生产调用方**（编辑器不再进入 ROI 编辑），按裁定保留接口并在声明处注明。10-29 插入接进链里（`takeOverSuccessors`）、删中间节点自动接回前后（`removeNodeInternal`，见「连线即数据」表） | 已落地（U1-b Task 3，修复轮 1 收紧交互边界）；U1-d Task 3 加「运行到此」 |
| `ToolBox.h/.cpp` | 按 `ToolCatalog` 分类的折叠列表 + 搜索框；拖拽 MIME `application/x-quartz-tooltype`（`FlowCanvas::kMimeToolType`） | 已落地（U1-b Task 4） |
| `EditorToolBar.h/.cpp` | 编辑器顶栏（固定高 44）：工位下拉 · 试跑一帧 · 保存 · 主题 · 提示区（「应用到运行」按钮与 `setApplyPending` 高亮 20261004 删除）；`setStationEnabled`/`setCurrentStation`/`setSolutionName` 供 `FlowEditController` 驱动，不必绕 `findChild`；U1-d Task 3 加 `setTrialRunEnabled(bool)`（本地试跑忙态时禁「试跑一帧」），修复波 I3 加三参重载 `setHint(text, bError, bSticky)`——`bSticky` 为真时停掉 5 秒自清计时器（本地试跑可能挂几十秒，提示先没了会像卡死），两参版本委托三参传 `false`，既有调用点行为逐字不变。`setStationEnabled` 在 U1-d Task 6 之后无生产调用方，按裁定保留 | 已落地（U1-b Task 4，接口补于修复轮 1）；U1-d Task 3 + 修复波 |
| `PreviewStrip.h/.cpp` | 第二个 `HalconView` + 「确定/取消」（ROI 编辑期可见）+ 区域编辑条 + 该节点检查项一行摘要；「冻结」按钮与 `setFreezeEnabled` 已于 09-16 按用户指令删除，视图级 `setFrozen` 保留；可拖高（外层 `QSplitter`）。**U1-d 起同一个类有两个宿主**：编辑器里它退化成「只看不编」（Task 6 显式 `setRoiButtonsVisible(false)`、区域条保持缺省 Hidden）；节点设置窗口里它经 `节点设置/PreviewStripSetupView` 适配成 `ISetupView`，承担全部图上交互。本类自身 U1-d 未改一行；**09-30 框选条**（标题行与图像之间，`setRoiBarEnabled` 启用后常驻）：列节点的 Roi 参数按钮、框时出确定 / 取消、常驻「适应窗口」；标题改 ElidedChip；**09-30 方案 G**：框选条撤掉，工具并进标题行「数值框 ｜ − % + 适应 ｜ ◇ ROI ▾ ｜ 完成 取消」（照猫头鹰），数值框顶替像素读数 | 已落地（U1-b Task 4，接口补于修复轮 1） |
| `FlowEditController.h/.cpp` | E1 版面组装点：左 `ToolBox` \| 中竖向分割器 `{FlowCanvas \| PreviewStrip}` \| 右 `PropertyPanel`（可编辑模式）；草稿（`FlowCanvasModel`）与已应用方案（`Solution::flow`）只在「应用到运行」合流（`replaceFlow` + 组合根注入的 `fnApplyTopology`）；工位切换/换工位/关窗共用同一个三选一 `askDraft()`；`m_bRebuildPending` 记「方案已改但运行未重建」，与草稿 `dirty()` 是两个不同的事实。**U1-d Task 3 加本地执行**：持 `07适配层/LocalFlowRunner`，「试跑一帧」= 本地跑整条（跑的是 `flowForApply` 合并视图 = 草稿拓扑 + 方案现行参数）、卡片 ▶／右键「运行到此」= `strStopAfter`；软触发注入 `setSoftTrigger` 连同 main.cpp 那一行一并删除；**本地结果态** `m_bLocalResult` 下 `onFlushed` 整条早退（画布与预览都不被实时记录覆盖），出口只有 `loadStation` 与「应用到运行」两处（「冻结」按钮 09-16 已删）；世代号 `m_nLocalEpoch` 让换工位/应用之后回来的陈旧结果整条丢弃；新增只读访问器 `previewFrame()`（设置窗口的初始工作图）。**U1-d Task 6 职责收窄**：训练/掩模/负区域/检视/ROI 五个图上入口改为 `emit nodeSetupRequested(station,node,action,key)` 转交节点设置窗口（`pickImage` 是系统文件框、不是图上交互，原样留下），随之删掉控制器/适配器成员、`lockEditorUiForSetup`、区域条与 ROI 的十余条连接；新增公开槽 `refreshParams()`；09-30：部件交给运行画面后流程清单装进右栏页签第三页「流程」（`flowListWidget()` 已删），顶栏工位下拉真换过去后发 `stationSwitched`；**09-30** 大图框选 ROI 回到本类：属性面板「在图上编辑」与框选条都在预览条上框（复用 NodeSetupController 的 ROI 链），不再弹节点设置窗口；方案 G「松手就生效」：选区域 → 拖出新框即写入 → 手柄 / 数值微调每次松手写入 →「完成」/「取消」退回（`m_roiLive`）；**09-30 晚** 训练 / 编辑掩模 / 编辑负区域 / 双击画布卡片也就地做（用户「点训练有弹出面板了，不用弹出了，后面都用这种模式」）：训练 = 存大图当前帧为参考图 + 提交重训 → 自动运行到此（`trainInline`）；掩模 / 负区域 = 预览条自带的编辑条接到控制器、大图铺参考图（`beginInlineRegion`，完成后镜像 + 自动运行）；双击卡片 = 选中，没建过模的模板节点直接拖模型框（`onNodeCardActivated`）；失败只在顶栏说、不弹框；多模板节点先认出改的是哪一份（`TemplateList::inlineTemplateTarget`）、改完镜像回清单（`mirrorFlatJson`）；`nodeSetupRequested` 信号删除，设置窗口只剩运行画面「模板设置」一个入口；**10-04 改了就生效**（用户「拖到节点图后直接可以编辑，删除应用到运行按钮」）：画布每次编辑后 `scheduleSync`（0 ms 合并）→ `applyTopology` 同步进方案——只挪位置走 `Solution::replaceLayout`（不记审计），结构变了 `replaceFlow`（记审计、刷新面板）；`showNodeIfApplied` 遇到刚拖进来的节点先 `flushSync`；运行跟上：产线在跑时停手 1.5 s 自动重装（`m_pRebuildTimer`），停着时等「启动」（`flushRuntimeBeforeStart`），切回生产态当场（`settleRuntimeOnLeave`），换型后 `markRuntimeRebuilt`；组合根的重装回调改成保持原运行态；引用体检确认框删除，只在已有节点被弄断引用时顶栏红字；三选一只在写不进方案时出现 | 已落地（U1-b Task 5，修复轮 1 补 3 个正式接口与双标志位）；U1-d Task 3 本地执行；U1-d Task 6 转交图上交互 |

| 节点设置组件（U1-d） | 放什么 | 切片 |
|---|---|---|
| `ISetupView.h` | 控制器看视图的窄接口（纯虚，无 Qt 部件）：`beginStaticImage`/`endStaticImage`/`setStaticOverlays`/`setEditRegion`/`clearEditRegion`/`beginRoiEdit`/`endRoiEdit`/`roiEditing`/`setRegionBarMode(int,QString)`/`setRegionInfo`/`regionShape`/`regionVertexCount`/`setRoiButtonsVisible`/`setFrozen`/`frozen`/`setFreezeEnabled`/`workingImage()`。存在的理由：控制器要能在只有 `QCoreApplication` 的测试进程里跑（假视图），也要能换宿主。**`workingImage()` 是契约方法**——返回的图必须已脱离相机池块（实现方拿相机帧时必须 `CopyImage()` 再返回），因为调用方会跨帧持有它（训练一路带到 `WriteImage`，区域会话/检视更是整场会话的底图），见 `Frame.h:30-32` | U1-d Task 4 |
| `NodeSetupController.h/.cpp` | 从 `FlowEditController` 整段搬出的四条链（`trainCurrentNode`/`bumpTrainRequest`/`nodeParam`/`loadRefImage` 训练；`beginRegionSession`…`onRegionFinish`/`endRegionSession` 掩模与负区域会话；`beginInspect`/`endInspect` 检视；`onRoiEditRequested`/`onRoiEdited`/`onRoiEditCancelled`/`enterRoiUi`/`finishRoiUi`/`unfreezeAfterRoi` ROI 在图编辑与界面收放），`QObject` 但**不是部件**，视图依赖只走 `ISetupView`。宿主经 `setTarget(station,node)` 告知目标、经四个钩子（`LockUiFn` 锁界面 / `ApplyRoiFn(station,node,key,roi)` 提交 ROI / `HintFn` 写提示 / `ParentWidgetFn` 给弹框认爹）回调；对外发 `sessionStateChanged(bool)`（**事实通知**：`enterRoiUi` 恒发 true、`finishRoiUi` 恒发 false，不现问状态查询——现问会取决于调用栈在谁的 emit 里，那正是 Task 4 C1 的成因）与 `paramsChanged()`。硬约束：控制器与适配器的析构函数一律不得触碰视图（析构顺序里适配器先死），要收干净走宿主 `closeEvent` 的 `cancelAll()`。`TestNodeSetupController` 用假视图覆盖。**09-17「画区域即训练」**（用户对照基恩士）：`onRoiEdited` 提交 `modelRoi` 前经 `TemplateArtifacts::checkReferenceImage` 核参考图（未设 / 文件不在 / 图幅与当前工作图不同 → `saveWorkingImageAsReference` 先把当前工作图存成参考图，不递增训练计数；图幅相同不动），模板类节点按规格里有无 `refImage` 判 | U1-d Task 4（修复轮 1 补收尾信号语义/弹框父窗口/工作图深拷贝）；09-17 画区域即训练 |
| `PreviewStripSetupView.h/.cpp` | `ISetupView` 到 `编辑器/PreviewStrip` 的薄适配器（唯一实现）。`workingImage()` 两种来源：设过静态工作图就直接返回它（设置窗口），未设时取预览条当前帧的 `hoImage.CopyImage()` 深拷贝（编辑器时代的行为）；`setWorkingImage(HImage)` 是设置窗口那一路的入口 | U1-d Task 4（`setWorkingImage` 补于 Task 5） |
| `NodeSetupWindow.h/.cpp` | 独立的单节点设置窗口（`QMainWindow`，`WA_DeleteOnClose=false`，`main.cpp` 单例）。版面：`NodeSetupBar` \| 水平分割器 `{PreviewStrip \| PropertyPanel(可编辑)}` \| 底部提示行（**不自动清空**——这里的提示是"这次动作的结论"，要反复对照，与编辑器顶栏 5 秒自清是刻意的两种口径）。`open(station,node,action,key,frame)` 是唯一入口，`action ∈ {"",train,editMask,editClutter,inspect,roi}`；**`show()` 必须排在动作分派之前**（`HalconView` 的 `HWindow` 要到第一次 `showEvent` 才建得出来，不先 show 则 `beginRoiEdit` 走"窗口未就绪"分支直接取消）。工作图唯一出口 `setWorkingImage()`，四个来源：打开时调用方给的初始帧 / 「换图…」文件框 / 「抓当前帧」（`onFlushed` 只记不画的 `m_pLastLive`）/ 本地试跑回填（算子实际看到的那张图）。自持一份 `LocalFlowRunner`；**训练成功后自动做一次本地「运行到此」**把训练结果当场摆出来（弥补 SM D1「异步训练失败不可见」）。`onFlowChanged(station)` 跟随流程替换：目标节点没了就 `cancelAll()`+提示+`close()`（不弹模态框——本槽跑在 `replaceFlow` 的调用栈里）。对外发 `paramCommitted(station,node,key)` 让编辑器与运行画面刷新面板 | U1-d Task 5（修复轮 1 补会话态缓存/静态叠加归零/弹框父窗口）；Task 6 修复轮补 `onFlowChanged` |
| `NodeSetupBar.h/.cpp` | 设置窗口顶栏（固定高 44）：标题 + 「工位 · 节点」chip + 工作图来源格（`setSourceText`）+ 「换图…」/「抓当前帧」/「试跑」/「运行到此」/「关闭」五个按钮；`setRunEnabled`/`setGrabEnabled` 由窗口按「会话进行中 \|\| 执行器忙」现算。标题 chip 在「节点名 == 类型中文名」时只显示两段（缺省方案那个节点就叫「形状匹配」，三段会写成「工位1 · 形状匹配 · 形状匹配」，看着像控件坏了） | U1-d Task 5 |

`主题/` 子目录（`Theme.h/.cpp`、`ThemeTokens.h`）是全项目唯一允许出现颜色十六进制字面量的地方（`Theme.cpp` 的两个
`darkTokens()/lightTokens()` 函数），其余界面代码一律读 `Theme::instance().tokens()` 取色；深浅切换靠 `Theme::changed`
信号，自绘/手算颜色的控件（本目录的 `RailBar`/`HalconView`/`ViewGeometry`/`VerdictBlock`/`CheckItemTable`/`TopBar`/
`运行画面/StationTile`/`编辑器/FlowCanvas`/`编辑器/EditorToolBar`，20260909 ZJH U1-d 新增两个：`节点设置/NodeSetupWindow`
提示行的错误红、`节点设置/NodeSetupBar` 的标题色）都显式订阅它主动重绘——`FlowCanvas::repaintTheme()`（U1-b Task 3）统一处理，画布上的 `NodeItem`/
`WireItem` 图元本身不单独订阅，由 `FlowCanvas` driving 一次 `update()` 带动整个场景重画；QSS 驱动的普通控件（`TopBar`/
`StatusFooter` 的 `#chip`、`QTabWidget` 等）随 `qApp` 整体重发样式表自动跟着换。已知例外：`编辑器/ToolBox` 不订阅
`Theme::changed`（U1-b Task 4 评审记录的 Minor 项——工具类别色两套主题当前取值相同，尚未观察到实际影响，见
`docs/验收记录-U1b.md` §6）。

同目录下的 `ToolCatalog.h/.cpp`（20260907 ZJH 补充：U1-a Task 2 新增，此前遗漏未记录）是工具类型的静态目录表（13 条，按工具箱顺序
声明：采集→定位→测量→读码识别→判定→模板；20261027 ZJH 现已 11 档，A1 追加 `Ai`：深度学习三个工具与 OCR，沿用测量色），`info()` 按 `strType` 查名称/分类，`categoryColor()` 把 7 个 `ToolCategory` 映射到
`ThemeTokens` 的节点色。20260907 ZJH T5 终审 m8 订正：目前无生产消费者（`CheckItemTable`/`CheckItemRows` 都不引用它，此前这里的
「供检查项表复用」是过时描述），仅 `TestToolCatalog` 覆盖（与 `ToolRegistry::typeNames()` 交叉校验），首个消费者是 U1-b 工具箱面板。

同目录下的 `DotIcon.h`（U1-b Task 4 新增）是圆点图标的共用 inline 函数 `dotIcon(const QColor& color, qreal dpr)`：固定
12×12 逻辑像素、按调用方传入的 `dpr`（各控件自己的 `devicePixelRatioF()`）生成一枚抗锯齿实心圆 `QIcon`（内部
`QHash<QPair<QRgb,int>,QIcon>` 按「颜色+dpr 百分位」缓存，避免每次刷新都新建 `QPixmap`），从 U1-a `RailBar.cpp` 里画工位/
节点状态圆点的文件内 `static` 实现抽出，供 `RailBar`（状态圆点，`Qt::DecorationRole`）与 `编辑器/ToolBox`（工具分类圆点）
共用，两处不再各画一份；inline 函数被多个 `.cpp` ODR 合并后，函数内 `static QHash` 缓存全程序唯一一份。
（20261028 ZJH P3-z 订正：`编辑器/ToolBox` 已不用圆点——类别行改挂「类别色方块 + 白色类别图标」（`主题/Icons.h` 的 `themedTileIcon`）；
`dotIcon` 现在的用户是 `RailBar`、`编辑器/FlowListView`、`设备页/CommPage`、`节点设置/ModelPage`。）
（20261104 ZJH S2 订正：`编辑器/FlowListView` 的行改由代理画成小卡片，状态点自己画，不再用 `dotIcon`。）

## 连线即数据（2026-09-18 P1，用户对照参考软件 XXVision）

XXVision 的连线是端口对端口、**带数据**；我们的连线只定执行顺序，节点读哪张图靠自己的 `imageFrom` 参数。
差距的现场表现：在 图像源→找圆 中间插一个预处理，找圆仍然读原图——线画对了、结果是错的、不报任何错。

| 落点 | 做了什么 |
|---|---|
| `编辑器/ImageBinding.h/.cpp`（新） | 纯函数三件套：`nodeTakesImageInput` / `nodeEmitsImage` 按**算子规格**判（不按类型名硬编码）；`imageKeyForUpstream` 沿首前驱链上溯——上游出图就接它，不出图就**继承它读的那张**（停在第一跳会给出「形状匹配.image」这种不存在的键）。带环保护：正在编辑的草稿可能成环，界面线程不能转死循环 |
| `编辑器/FlowCanvas` | 连线成功后 `bindImageInputAfterConnect`；删中间节点时先算好"它的下游该改读谁"再删（删完就问不到上下游关系了）。两处都与原动作打成一个宏，撤销一次回到动作之前。**10-29 起删中间节点还自动接回前后**（审核 A8-2，用户拍板，与插入「接进链里」对称）：后继 C 的入边里 B→C 原位换成 P1→C（P1 = 被删节点的首前驱，C 的首前驱位置不变 = 基准与连图继承照旧；P1→B 带分支标记的新边带同一个），其余前驱追加 Pk→C；已有的边不重复加、锁着的后继不接；被删的是条件时它的支不接回。接回、删除、改读图同一个宏 |
| `编辑器/FlowCommands` | `SetImageInputCommand`：改「输入图键」可撤销，旧值为空串（老方案没这个键）也照样记 |
| `01视觉内核/ToolRegistry` | 加带缓存的 `outputFields(typeName)`，与 `paramSpecs` 逐句同款（锁外构造）——画一根线要问好几次"谁出图" |
| `运行画面/PropertyModel` | 「输入图键」从专家档裸文本框改成现场档**下拉框**，候选按流程现算（**不**进 ParamSpec：那会让同一算子在不同工位有不同规格，主从参数签名对不上）；当前值指向已删节点时照样列出并标注 |

## 路径参数与工具箱说明（2026-09-18 P2，用户对照参考软件 XXVision）

| 落点 | 做了什么 |
|---|---|
| `abi/ParamSpec.h` | `ParamType` **末尾**追加 `File` / `Folder`（插中间会让老方案里存的类型整体错位），加 `strFileFilter`。值仍是路径字符串，算子侧不用改；`ParamSignature` 按类型名签，File≠Text 是有意的（主从两端对同一参数的理解确实不同了） |
| `运行画面/PropertyPanel` | 这两档的编辑器 = 「文本框 + 浏览…」。保留文本框的理由：路径里常带 `${HALCONEXAMPLES}`，或要从别处粘一段进来 |
| `运行画面/PropertyModel` | 行带 `strFileFilter`；**图像源的「图片路径」按本节点的 `source` 现改成 Folder**——同一个键的类型不能写死在 ParamSpec 里随另一个参数漂移（主从签名会对不上），所以在建行时改 |
| 六处算子参数 | 形状匹配（参考图/模型/掩模/负区域）、差分比对（模型 + 训练文件夹）、灰度/形变匹配（参考图 + 模型）、图像源（图片路径），各配了扩展名过滤器 |
| `01图像源` + 两处宿主 | **`pickImage` 按钮删除**——一个只为弹文件框而存在的假参数，此前要在编辑器与节点设置窗口各写一遍同样的判断。09-16 修的"文件夹来源却弹选文件框"从此由类型本身保证 |
| `编辑器/ToolBox` | 列表项挂 `ToolCatalog::strHint` 作 tooltip（那句话早就写好了，只是工具箱自己没显示过） |

## 建模页（2026-09-19，用户「制作模板的过程有点反人类了」）

研究了康耐视 In-Sight EasyBuilder、MVTec MERLIC、基恩士 CV-X 的做法
（逐家出处与对照表在 `docs/竞品对比与缺口存档-2026-09-09.md` §9），三家的共同点归成三条，
本切片按这三条改：**模型区与搜索区一次给**、**软件先猜人来改**、**主线可见**。

### 三层

| 层 | 文件 | 职责 |
|---|---|---|
| 纯逻辑 | `节点设置/ModelSetup.h/.cpp` | 五步主线各自做完没有、为什么、能不能收尾；默认框按图幅现算。不含 QWidget，`TestModelSetup.cpp` 离屏钉住 |
| 纯逻辑 | `节点设置/ModelSuggest.h/.cpp` | 自动建议：大津法 + 最大连通域猜一个框，**两个极性都试**。`TestModelSuggest.cpp` 用合成图钉住 |
| 部件 | `节点设置/ModelPage.h/.cpp` | 只摆与转发：五行主线 + 「自动建议」+ 「完成建模」，判断一概不做 |

窗口侧的接线在 `NodeSetupWindow`：`refreshModelPage()` 收齐事实、`onModelStep()` 分派、
`onModelSuggest()` 猜框、`beginRoiEditWith()` 用指定初值开 ROI 编辑。

### 五处值得记下来的决定

1. **「建模」是右栏第一页**，且节点还没建过模时自动选中它。做模板是打开这个窗口的头号理由。
   非模板类节点（判"规格里有没有 `refImage`"，不按类型名）整页藏掉。

2. **默认框跟着图走，但只在用户从没画过时才给**。规格里的 `(0,0)-(100,100)` 在 2000 万像素图上
   是左上角一个看不见的点；改成"图正中三分之一"（搜索区给全图）。
   **画过的一律不动**——换一张图幅不同的工作图时把人家画好的框冲掉，是最难发现的一类错。
   默认值**不进 `ParamSpec::varDefault`**：规格是算子的静态声明，主从两端靠它算参数签名，
   让缺省值随图幅漂移，两台一模一样的机器会握不上手（与 09-18 `imageFrom` 下拉候选同一条理由）。

3. **两个框同时可见**。正在编辑哪个，就把另一个画成静态叠加摆在图上。
   本窗口的画面一直处在静态图模式（`setWorkingImage` 里就 `beginStaticImage` 了），
   所以只要喂 `setStaticOverlays` 即可，不必另开静态会话。

4. **全程不预先写方案**。默认框与自动建议都只是把值摆进 ROI 编辑器，用户按「确定」才落值。
   光是打开一次窗口就把配方改脏，在生产态是会被审计记一笔的事。

5. **「完成建模」就是既有的训练链**（存参考图 + 提交重训 + 自动运行到此），一颗按钮走完，
   对标康耐视 PatMax 的那颗 OK——**没有单独的训练按钮**。

### 自动建议的边界

猜不出来时**明说猜不出来**，不返回一个凑合的框：一个错的建议比没有建议更糟，
用户会以为软件已经替他找对了，直接按下一步，到产线上才发现模型是背景。
三种情形判为猜不出来：前景占比 > 60%（整幅都是"前景"）、< 0.2%（只剩噪点）、图小于 32 px。

### 界面文案的一条纪律

`modelSteps` 产出的 `strLabel` / `strWhy` **直接显示在界面上**（`ModelPage` 用 PlainText 摆），
所以文案里不许带 markdown 的 `**` 之类记号——写注释的习惯漏进来会原样显示成星号。
同理不写具体颜色名（"橙色的那几行"）：主题一换 accent 就不是同一个颜色了。
这两条都是 09-19 的一次性界面驱动程序截图照出来的。

## 建模页第二轮（2026-09-19 晚，用户「训练模型还是很麻烦」+ 点名看创科）

拿到创科 CKVisionBuilder 的安装包（自带 CHM 手册）、奥普特 Smart3 的 931 页中文手册、
以及大恒 GxCtrlSys 的**源码**之后补的五件。逐家证据与截图位置见
`docs/竞品对比与缺口存档-2026-09-09.md` §9.5。

| 文件 | 做什么 | 对标 |
|---|---|---|
| `编辑器/RegionEditSession.*` | 掩模笔改成**带模式的笔**：加入 / 擦除；另加「还原」 | 创科「无/屏蔽/恢复」、奥普特「擦除屏蔽 + 还原」 |
| `节点设置/ModelHealth.*` | 模型区体检：反差 + 边缘占比，框完当场说这块行不行 | 大恒 `getDifferenceMeanGray` 的加强版 |
| `节点设置/StandardShape.*` | 拿圆/方/十字/圆环合成一张图直接建模 | 创科「标准形状…」 |
| `节点设置/TemplateBundle.*` | 模板存成一个目录 / 从目录装回来 | 三家都有 |
| `节点设置/TemplatePane.*` | 底部**金字塔层次滑块**，逐层看模型轮廓 | 创科「轮廓显示：金字塔层次」 |

### 六处值得记下来的决定

1. **掩模各笔必须按顺序折叠**。累计区域 = 初始区域，然后逐笔并/减。
   先并完所有加入笔再统一减擦除笔，在「加 A → 擦 B → 再加 C」上给出**不同的**结果——
   C 中与 B 重叠、本该保留的那块会被那次统一的减法擦掉，而"擦过之后再补一笔"正是最常见的动作。

2. **「还原」与「清空」是两件事**。还原只丢这一轮画的笔、保留盘上原有那份；清空连原有那份一起清。
   盘上那份不是用户这一轮画的，"我这几笔画砸了"不该把它牵连掉。

3. **体检的三条阈值都有出处**：反差 12（8 位图上低于它人眼已分不出边界）、边缘占比下限 1%
   （200×200 的框里少于 400 个边缘点，位姿约束不住）、上限 35%（超过基本只有一种可能：框进了纹理——
   09-17 那个点阵件就是这样被训出 549243 个模型点的）。

4. **标准形状只适合基准标记**。这条限度写在**按钮文字上**（「用标准形状建模（Mark 点）」），
   不是写进帮助文档：真实零件的轮廓永远与图纸有出入（倒角、毛刺、铸造圆角），拿理想形状去匹实物会吃亏。

5. **模板包按参数组挑，不列白名单**。跟着走的是「模型/建模/负区域/原点」四组；
   「查找/判定/输入/缩放」留在原地——那是**工位**的事，跟着模板跑过去会把目的地调好的现场设置盖掉，
   属于"装上之后一切看着正常、只是结果不对"的错。按组挑的好处是将来算子加参数自动跟上。

6. **装载走 `Solution::setParam` 一条一条落**，不直接写 `node.params`：
   那会绕过校验、钳位、热更新与审计，一份手改坏的包就能把方案改成算子拒绝加载的样子（设计 §6.2）。
   包里**不带 `.gshm`**——模型是参考图加参数训出来的，装完立刻重训；HALCON 的模型文件与版本相关，
   跨版本装一份旧模型是"读得进但行为不同"的坑。

### 读 `.gshm` 取逐层轮廓的纪律

金字塔滑块要逐层轮廓，只能由界面自己 `ReadShapeModel`。**一次读完全部层再放手**，
不是每拖一格读一次——`TemplateArtifacts` 顶部那条纪律（收尾波 C2）说得很清楚：
读侧攥着句柄不放，工位线程那边的重训就写不进去，用户看到的是一句莫名其妙的「写训练摘要失败」。
所以 `HShapeModel` 的作用域括到最小，出了花括号就析构。读不到（没模型/正在重训）返回空表，
窗格把滑块整个藏掉——少一个诊断工具而已，不该为此在窗格上留一行报错。

## 调机界面工具面板化（2026-10-21，Q17，用户「右边属性栏编辑，MERLIC 不是这样的」）

设计 `docs/superpowers/specs/2026-10-21-quartz-q17-toolboard-design.md`，取舍 `…-q17-rulings.md`。

- **参数只在工具面板（`工具流程/ToolWorkspace`）上改**：全部种类做成上沿页签（数值 / 下拉 / 开关 / 文字 / 路径；区域与按钮进右上训练区），「+」按档分组，加出来的页签存在节点 `extra.wsTabs`。
  写一律走 `FlowEditController::setParamValue`（`LiveParamsCommand`：校验、钳位、热更新、审计、可撤销），写后善后（BV 模板级键写回、取图变换同步、框选工具）在 `afterParamWritten`，与属性面板提交同一份。
- **属性面板不上屏但还在**：图上框选、训练按钮、BV 模板条都以它的「当前节点」为承载（取舍 D-c）；它提示条上的话经 `PropertyPanel::hintShown` 转到编辑器顶栏。
- **说明栏**：工作区右侧的 `QTabWidget`（快速信息 / 全部结果 / BV 模板 / 检查器），宿主用 `addSidePage` / `setSidePageShown` 挂页。
- **运行画面的调机排法**（`RunWindow::placeSetupLayout`）：检测工位两栏、装配工位工具库 + 整宽阶段板；五步导航与步骤面板只剩无头 / 测试宿主的老排法用。
  装配工位点卡片 → `setAsmNodeView(true)` 换成节点工作区（`ToolWorkspace::setAssemblyMode`），拍照工步经 `FlowEditController::pinPreview` 钉位置工位的图。

## 界面审核 P1 快修（2026-10-22，用户「第一美观，第二操作简便，不要一个功能弄三四级窗口」）

审核与分段见 `docs/界面审核-2026-10-22.md`（P2 压平窗口、P3 视觉体系待做）。P1 落了六处：

- **字体走应用字体**（`Theme::appFont` → `QApplication::setFont`）：样式表的 `QWidget` 基底规则**不许写 font-size / font-family**——样式表字号一命中就压掉控件自己的 `setFont`（原来 28pt 大数、16pt 标题、设计器「字号」全被打回 10pt）。按选择器改字号的照旧写在各自的段里（`QLabel#title`）。
- **样式表选择器不用自家类的裸类名**：类型选择器按带命名空间的类名匹配（`quartz--ui--NumericPanel`），裸写永远不命中；要选中自己用对象名（`#numericPanel`）。`TestUiP1.cpp` 的源码扫描兜着。
- **右栏页签**（内建面板 `sideTabs`，`运行画面/SideTabsPanel`）：把模板状态 / 历史 / 报警里**这个视图没单独摆**的几块收成页签（`uiSideTabsPages`）。检测出厂右下由模板状态换成它；P1 之前没动过的出厂由 `adaptUiDocToSolution` 认出来自动换（`q3InspectionFactoryLayout`）。
  面板是单例：`applyPanels` 摆之前 `releaseAll` 交还中央区，生产态摆到页签时再 `adopt`；页签记住用户最后自己选的那一页（某次布局里暂时没有它也不忘）。
- **顶栏报警徽标**「⚠ 报警 N」（只数未确认，有错误级红、否则黄，0 条藏起）：点它切到右栏报警页；画面上没有报警页时在徽标下弹小菜单（最近 8 条 + 全部确认），不另开窗口。
- **顶栏「单次」**（规则同 `lineWidgetStateOf` 的单次那颗）与运行态 chip 末尾的「▾」。
- **报警 / 日志 / 历史 / 对位四块面板构造后换父到中央区**：Q14a 自由摆放只 `setGeometry` 不换父，原来它们以窗口为父，单独摆上屏会被顶栏高度错开。
- **状态色**：`colorSelected` 改蓝（原来与超时同一种琥珀）；超时 / 刚出了超时改用 `colorWarnText`；检查项缺值行改淡红（与 NG 同一族）；报警面板警告行改琥珀；设备页的 Bootstrap 横幅与写死的红改取令牌。
- **对话框标题栏随主题深浅**：只给顶层窗口设 DWM 深色标题栏属性（`Theme::installTitleBarFollower`）。**不要用 `QStyleHints::setColorScheme`**：实机看过，它把 Windows 原生样式切到深色变体，勾选框画成「_|」、树的展开符号也变了。
- **「添加工具…」免连线**：与工具库双击同一条路（`insertTool`）。（20261103 位置修正已删，插进来自动接来源那一套随它删掉）**10-29 起接进链里**（用户 10-29「新加工具只能在末尾，不能在中插入」）：插在选中的 A 后面 = A→新→B（新工具接管 A 的普通后继，原位换线；新工具出图的话后继改读它的图；A 是条件时不接管、新开一支），一个宏一次撤销；右键另有「插入并列分支」（挂在 A 旁边、不接管）。选中的在群组里（点群组框时画布选的是有图的成员）锚点换成群组拓扑序最后一个成员，与工具流程右键 / 拖放同一个函数（`FlowGroups::insertAnchorFor` / `groupTailMember`），新工具接在整个群组之后、群组照样收得起来。向导骨架也逐个 `insertTool`、整串接进流程。删中间工具自动接回前后，见上面「连线即数据」表里 `编辑器/FlowCanvas` 那一行。

## 位置修正现场可用（F2，2026-11-01）——2026-11-03 随位置修正整个删掉，只留「跟随看得见」

- **已删（2026-11-03，用户「位置修正老是要跑一帧……或者你把位置修正删了，所有形状匹配、轮廓匹配后面的工具都会根据粗定位来修正」）**：插进来自动接来源（`FlowCanvas::setLinkHook` / `autoWireFixtures` / `fixtureAutoSource`）、来源下拉（`fixtureSourceCandidates` / `chooseFixtureSource`）、黄条「把这一帧设为基准」（`WsTeachBar` / `teachFixtureBase` / `abi/FixtureRef.h`）连同算子一起删。匹配自己就发基准，下游沿首前驱接力跟它走；老方案装载时 `01视觉内核/RetiredTools` 摘掉位置修正、前后接上、报警一次（来源「工具退役」）并记审计
- **跟随看得见**：跟随基准的工具在标题条右侧写「跟随：X」（`WsModel::strFollowBase` = `NodeRefs::baseProducerOf`，与引擎 `producesBase` 同口径）

## 生产出厂与新建方案相机（调机界面重排 P4，2026-11-04，设计 `docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md` §4 P4）

- **生产出厂去掉左栏**：`ScreenLayout::defaultLayout` 里工位节点栏隐藏（留在原格，「界面」里从控件库放回），画面 0–8 列通高、多工位按 `gridShape` 并排，右栏不变。装配出厂照旧带左栏（装配工位在生产网格里没有格子，只能从左栏选），从 `ScreenLayout::railFactoryLayout`（11-04 之前的检测出厂）出发。
- **已存过的布局不动**：出厂分两代、只在自己那一代里换（`adaptUiDocToSolution`）——没有左栏的新检测出厂 ↔ 装配出厂；带左栏的各套（`railFactoryLayout`、更老的三套、装配出厂）↔ 带左栏的检测出厂 / 装配出厂。存过的布局都是带左栏那一代，读回来换来换去左栏照旧；文件一个字不改写（适配不落盘）。`RunWindow` 记着 `setUiDoc` 收到的原样（`m_uiDocSource`），方案重铺时从它重新适配。
- **新建方案框相机小签**：检测行的相机 = 一排小签 +「＋ 加相机 ▾」（列相机目录与「空着（之后再接）」，可直接打新名字回车），台数 = 小签个数（1–8，替代原来的台数框）；空着的按 `slotCamerasOf` 起新名字、建成模拟相机，之后在图像源里接真相机。对位行的拍照位置数照旧。
