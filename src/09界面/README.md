# 09界面（quartz_ui，QtWidgets）

| 子目录 | 放什么 | 切片 |
|---|---|---|
| `运行画面/` | 全屏第二窗口：判定大字、检查项清单、改公差、人工复判、换型、看板（S0-b2 空壳与插件面板；S0-b3 工位列表与计数；U1-a Task 4 起重组为五区固定布局——顶栏/工位节点栏/图像/右栏判定与页签/底栏，去悬浮抽屉，主题接线；U1-b 起参数入口/ROI 在图编辑/训练链整体迁到 `编辑器/`，本窗口参数页签固定只读；U1-c 起图像区由单个 `HalconView` 换成 `StationGrid` 多工位网格平铺，顶栏「冻结」单按钮换成「实时/单帧」两段开关 + 「下一帧」逐帧步进） | S1 |
| `编辑器/` | 独立窗口的 LabVIEW 式节点画布流程编辑器（E1 布局）：拖节点、连线、改参数、在图上画 ROI、训练形状匹配、把新拓扑应用到运行；恢复 U1-a 从运行画面移除的参数编辑入口 / ROI 在图编辑 / 形状匹配训练链 | U1-b |
| `工位页/` | 工具链列表、属性表（按 ParamSpec 渲染）、带叠加层的图像视图、在图 ROI 编辑 | S1 |
| `设备页/` | 相机与 PLC 卡片，带真实状态 | S2 / S3 |
| `标定页/` | mm/px 与坐标系标定 | S5 |
| `系统页/` | 账号、审计、诊断包、主从状态 | S4 / S5 |
| `向导/` | 四步：图从哪来、加检查项、判定、发给设备 | S5 |
| `登录/` | 登录框 | S5 |

| 运行画面组件 | 放什么 | 切片 |
|---|---|---|
| `RunWindow.h/.cpp` | 运行画面主窗口，五区固定布局的装配点（U1-a Task 4 由 S1-b/S2-b 落地时的浮层式窗口类改名而来）：顶栏/水平分割器（工位节点栏\|图像\|右栏）/底栏，去悬浮抽屉与浮动按钮；ROI 在图编辑与训练链已删除，迁 U1-b 流程编辑器；U1-b Task 6 新增 `onFlowChanged`/`refreshParams`/`currentStation`/`currentNode`，接组合根注入的 `EditorWindow` 联动；U1-c Task 3 起 `m_pView`（单个 `HalconView`）换成 `m_pGrid`（`StationGrid`），`onFlushed` 改三段式（全工位喂格 + 选中工位过 `StepGate` 走右栏），新增 `m_stepGate`/`m_stepTimer` 与 N/→ 两个「下一帧」快捷键 | 已落地（S1-b）；U1-a Task 4 五区重组；U1-b Task 6 接编辑器；U1-c Task 3 接网格与步进 |
| `TriggerModeText.h` | `triggerModeText(TriggerMode)`：触发模式中文映射（连续/硬触发/软触发/通信），从 U1-a 修复波加在 `RunWindow.cpp` 里的映射抽出成头文件，供 `RunWindow` 与 `编辑器/EditorToolBar` 共用 | U1-b Task 4 抽取 |
| `ViewGeometry.h/.cpp` | 视图几何与 ROI 换算；`overlayColorName` 按主题令牌取色 | 已落地（S1-b）；U1-a Task 4 主题接线 |
| `HalconView.h/.cpp` | HALCON 窗口承载；图像区底色跟主题令牌 `colorImageBg`；U1-c Task 2 起 `redraw()` 补 `!isVisible()` 早退（放大态隐藏的格不白画，重新可见时 `showEvent`+`paintEvent` 补齐） | 已落地（S1-b）；U1-a Task 4 主题接线；U1-c Task 2 隐藏格优化 |
| `GridShape.h/.cpp` | `struct GridShape{int nRows,nCols;}`、纯函数 `gridShape(int nStations)`：工位数→网格行列（1→1×1，2→1×2，3–4→2×2，5–6→2×3，7–9→3×3，>9 封顶 3×3，调用方只铺前 9 个）；QtCore 级，无 Qt 事件循环依赖，`TestGridShape` 覆盖 | U1-c Task 1 |
| `StepGate.h/.cpp` | 逐帧步进状态机（QtCore 级，可测）：`Mode{Live,Step}` + `setMode`/`arm`/`armed`/`admit`/`timedOut`；实时全放行，单帧默认拦截，`arm` 一次放行恰好一条后回到拦截，1 s 无帧超时回退一次；`TestStepGate` 覆盖 | U1-c Task 1 |
| `StationTile.h/.cpp` | 多工位网格里的一格：顶部条 22 px（工位名·触发模式·件号·迷你判定块）+ 内嵌 `HalconView`（`HalconView` 是原生 HWND，普通 Qt 子部件叠不上去，选中外框由本类自绘在其外围内缩 2 px 处，点击/双击靠 `eventFilter` 捕获 `HalconView` 的鼠标事件转发）；`clicked`/`doubleClicked` 信号 | U1-c Task 2 |
| `StationGrid.h/.cpp` | 按 `gridShape` 把 N 个 `StationTile` 排进 `QGridLayout`；`setStations`/`showRecord`/`setVerdict`/`setPartNo`/`setSelected`/`setFrozen`/`clearStation`/`setZoomed`（双击放大只显示选中格，其余 `setVisible(false)` 不 delete）/`view(name)`；`tileClicked`/`tileDoubleClicked`/`overflow` 转发信号，本类不认识 `Solution`/引擎，只管格子怎么摆 | U1-c Task 2 |
| `PropertyModel.h/.cpp` | 属性行模型 | 已落地（S1-b） |
| `PropertyPanel.h/.cpp` | 属性面板（从 S1-b 悬浮属性抽屉抽取）：`setReadOnly(true)` 后只显示不可编辑，运行画面右栏「参数」页签用只读模式，U1-b 流程编辑器复用可编辑模式 | 已落地（U1-a Task 3） |
| `RailBar.h/.cpp` | 工位节点栏，最小宽 140；颜色跟主题令牌，`Theme::changed` 时重画 | 已落地（S1-b）；S2-b 补相机离线/看门狗告警标红（`setStationAlarm`）；U1-a Task 4 主题接线 |
| `VerdictBlock.h/.cpp` | 判定块（右栏顶部，固定高 160）：大字 OK/NG/--，底为判定色时固定白字 | 已落地（U1-a Task 3） |
| `CheckItemTable.h/.cpp` | 检查项表（右栏「判定」页签）：五列，数据经 `CheckItemRows.h` 格式化 | 已落地（U1-a Task 3） |
| `TopBar.h/.cpp` | 顶栏（固定高 44）：产品/方案/工位/运行态/相机链路展示 + 启停/「实时 \| 单帧」两段互斥开关 + 「下一帧」（缺省隐藏，仅单帧态可见）/编辑流程/主题几个按钮；U1-c Task 3 起旧「冻结」单按钮的 `setFrozen`/`freezeToggled` 已删除，只认 `setViewMode`/`viewModeToggled`+`nextFrameClicked` 这一条线 | 已落地（U1-a Task 3）；U1-c Task 2/3 冻结换实时/单帧+下一帧 |
| `StatusFooter.h/.cpp` | 底栏（固定高 32）：件号/OK-NG/节拍/丢帧四个计数 chip + 自清提示 | 已落地（U1-a Task 3） |
| `StatsPanel.h/.cpp` | 统计面板（右栏「统计」页签，U1-a Task 4 起不再悬浮）：两列「项\|值」树，相机/队列/工位/看门狗四组，各挂实例子树；可见（页签在前台）时 1 秒轮询 `RuntimeStats`，相机离线/看门狗告警时整行标红 | 已落地（S2-b）；U1-a Task 4 改嵌页签 |

没有任何算子专用对话框。需要 OpenCV 或 HALCON 绘图的地方只在界面线程，且不进 worker。

| 编辑器组件 | 放什么 | 切片 |
|---|---|---|
| `FlowCanvasModel.h/.cpp` | 画布的纯模型层（不依赖 `QGraphicsScene`，测试进程可离屏构造）：草稿 `Flow` + 坐标、`addNode` 去重命名 + 缺省参数、`removeNode`、`connect`/`disconnect`（成环拒绝并给出环上节点）、`moveNode` 写回 `dPosX/dPosY`、`autoLayout()`、`validate()`、相对上次应用基线的 `dirty()` | 已落地（U1-b Task 2） |
| `NodeItem.h/.cpp` | N1 卡片 `QGraphicsObject`：标题条按 `ToolCatalog::categoryColor` 上色 + 中文名、两行结果/耗时、左右 `PortItem`、边框按运行结果着色、选中琥珀外框 | 已落地（U1-b Task 3） |
| `WireItem.h/.cpp` | 三次贝塞尔 `QGraphicsPathItem` 连线；NG 变红；悬停加粗；可选中删除 | 已落地（U1-b Task 3） |
| `FlowCanvas.h/.cpp` | `QGraphicsView`/`QGraphicsScene` 场景层：按模型重建场景（`rebuildScene`）、拖动/连线/删除/重命名/右键菜单/缩放/平移/框选/适配（`fitAll`）；运行态着色 `applyBriefs`/`clearBriefs`；按名字选中节点 `selectNode`；锁定 `setSelectionLocked`（ROI 编辑期）；成环高亮 `highlightCycle`。用户的每个动作都先转成一次模型调用，模型拒绝就不改场景图形 | 已落地（U1-b Task 3，修复轮 1 收紧交互边界） |
| `ToolBox.h/.cpp` | 按 `ToolCatalog` 分类的折叠列表 + 搜索框；拖拽 MIME `application/x-quartz-tooltype`（`FlowCanvas::kMimeToolType`） | 已落地（U1-b Task 4） |
| `EditorToolBar.h/.cpp` | 编辑器顶栏（固定高 44）：工位下拉 · 试跑一帧 · 应用到运行（有未应用改动时高亮）· 保存 · 主题 · 提示区；`setStationEnabled`/`setCurrentStation`/`setSolutionName` 供 `EditorWindow` 在 ROI 编辑期/多工位/换方案时驱动，不必绕 `findChild` | 已落地（U1-b Task 4，接口补于修复轮 1） |
| `PreviewStrip.h/.cpp` | 第二个 `HalconView` + 「确定/取消」（ROI 编辑期可见）+ 「冻结」+ 该节点检查项一行摘要；`setFreezeEnabled` 供 ROI 编辑期禁用换帧；可拖高（外层 `QSplitter`） | 已落地（U1-b Task 4，接口补于修复轮 1） |
| `EditorWindow.h/.cpp` | E1 版面组装点：左 `ToolBox` \| 中竖向分割器 `{FlowCanvas \| PreviewStrip}` \| 右 `PropertyPanel`（可编辑模式）；草稿（`FlowCanvasModel`）与已应用方案（`Solution::flow`）只在「应用到运行」合流（`replaceFlow` + 组合根注入的 `fnApplyTopology`）；恢复 U1-a 从运行画面删除的 ROI 在图编辑链与形状匹配训练链；工位切换/换工位/关窗共用同一个三选一 `askDraft()`；`m_bRebuildPending` 记「方案已改但运行未重建」，与草稿 `dirty()` 是两个不同的事实 | 已落地（U1-b Task 5，修复轮 1 补 3 个正式接口与双标志位） |

`主题/` 子目录（`Theme.h/.cpp`、`ThemeTokens.h`）是全项目唯一允许出现颜色十六进制字面量的地方（`Theme.cpp` 的两个
`darkTokens()/lightTokens()` 函数），其余界面代码一律读 `Theme::instance().tokens()` 取色；深浅切换靠 `Theme::changed`
信号，自绘/手算颜色的控件（本目录的 `RailBar`/`HalconView`/`ViewGeometry`/`VerdictBlock`/`CheckItemTable`/`TopBar`/
`编辑器/FlowCanvas`）都显式订阅它主动重绘——`FlowCanvas::repaintTheme()`（U1-b Task 3）统一处理，画布上的 `NodeItem`/
`WireItem` 图元本身不单独订阅，由 `FlowCanvas` driving 一次 `update()` 带动整个场景重画；QSS 驱动的普通控件（`TopBar`/
`StatusFooter` 的 `#chip`、`QTabWidget` 等）随 `qApp` 整体重发样式表自动跟着换。已知例外：`编辑器/ToolBox` 不订阅
`Theme::changed`（U1-b Task 4 评审记录的 Minor 项——工具类别色两套主题当前取值相同，尚未观察到实际影响，见
`docs/验收记录-U1b.md` §6）。

同目录下的 `ToolCatalog.h/.cpp`（20260907 ZJH 补充：U1-a Task 2 新增，此前遗漏未记录）是工具类型的静态目录表（13 条，按工具箱顺序
声明：采集→定位→测量→读码识别→判定→模板），`info()` 按 `strType` 查名称/分类，`categoryColor()` 把 7 个 `ToolCategory` 映射到
`ThemeTokens` 的节点色。20260907 ZJH T5 终审 m8 订正：目前无生产消费者（`CheckItemTable`/`CheckItemRows` 都不引用它，此前这里的
「供检查项表复用」是过时描述），仅 `TestToolCatalog` 覆盖（与 `ToolRegistry::typeNames()` 交叉校验），首个消费者是 U1-b 工具箱面板。

同目录下的 `DotIcon.h`（U1-b Task 4 新增）是圆点图标的共用 inline 函数 `dotIcon(const QColor& color, qreal dpr)`：固定
12×12 逻辑像素、按调用方传入的 `dpr`（各控件自己的 `devicePixelRatioF()`）生成一枚抗锯齿实心圆 `QIcon`（内部
`QHash<QPair<QRgb,int>,QIcon>` 按「颜色+dpr 百分位」缓存，避免每次刷新都新建 `QPixmap`），从 U1-a `RailBar.cpp` 里画工位/
节点状态圆点的文件内 `static` 实现抽出，供 `RailBar`（状态圆点，`Qt::DecorationRole`）与 `编辑器/ToolBox`（工具分类圆点）
共用，两处不再各画一份；inline 函数被多个 `.cpp` ODR 合并后，函数内 `static QHash` 缓存全程序唯一一份。
