# Quartz U1 设计：现代界面——主题体系、运行画面重构、节点画布编辑器

> 2026-09-06 ZJH。上游：`2026-09-02-quartz-architecture-design.md`（D3「v1 工位工具链列表 + 属性表，画布后期作高级视图」、§10 现场规则、§14 切片表）、
> `2026-09-03-quartz-s1-tools-playback-runscreen-design.md` §6（S1-b 运行画面 B2、属性抽屉、ROI 编辑）。
> 本切片由用户 2026-09-06 提出：界面偏向现代风格，参考基恩士 CV-X 与 LabVIEW；深浅两套主题；先做中文版；算子参数要能改；要有流程图。
> 它把架构 D3 里「画布后期」提前，并把 S1-b 的浮层式运行画面换成固定栏式布局。S3 通信顺延。

## 1. 用户决策（2026-09-06 逐项确认，含浏览器样稿点选）

| # | 问题 | 决策 | 约束 |
|---|---|---|---|
| D-U1-1 | 「算子参数无法修改」是什么现象 | **找不到能改的地方** | 不是缺陷是入口：编辑器窗口常驻属性面板；运行画面右栏可查看当前值（只读），改参数进编辑器 |
| D-U1-2 | 流程图形态 | **节点连线画布为主** | 编辑器用 LabVIEW 式画布；运行画面仍用线性状态栏看状态 |
| D-U1-3 | 界面总体结构 | **运行画面独立全屏，编辑另开窗口** | 两个 `QMainWindow`；运行画面是主窗口，编辑器由它打开，同进程共享同一个 `Solution` |
| D-U1-4 | 缺省主题 | **深色缺省** | 两套都做，切换即时生效并记住 |
| D-U1-5 | 运行画面布局 | **A（基恩士式）+ 左侧工位/工具状态圆点栏** | 顶栏 · 左栏 · 图像 · 右栏（判定块 + 五列检查项）· 底栏 |
| D-U1-6 | 编辑器布局 | **E1：画布为主，图像预览在底部可拉高** | 左工具箱 · 中画布 · 右属性 · 底预览 |
| D-U1-7 | 节点样式 | **N1：卡片节点、标题按类别着色、贝塞尔连线** | 节点体显示上一帧关键结果与耗时；NG 连线变红 |
| D-U1-8 | 语言 | **先中文** | 全部文案中文；字符串经 `tr()` 预留 |

## 2. 现状与差距

| 现状 | 差距 |
|---|---|
| 运行画面（S1-b B2）：左 `RailBar`、中 `HalconView`（原生 HWindow）、浮动 `PropertyDrawer`/`StatsPanel`、底 `CheckItemPanel`、浮动按钮 | 浮层遮图且入口隐蔽（参数要先点节点圆点再开抽屉）；没有判定大字块；检查项不是五列；无顶栏/底栏 |
| 没有编辑器 | 无法增删节点、连线、改流程；只能改 JSON |
| `Flow{nodes{strName,strType,params,dPosX,dPosY},edges}` 已存坐标（S0「只存不画」） | 无增删/连线 API，靠直接改容器 + `validate()` |
| `ToolRegistry` 只有 `typeNames()`、`paramSpecs()` | 无中文名、类别、颜色——工具箱分类需要 |
| `Solution::setParam` 热更新、脏标记、保存 | 无拓扑修改 API；`StationRunner` 不支持拓扑热更新 |
| 无主题；零散 `setStyleSheet`/`QPalette` | 需要一套令牌驱动的主题引擎 |
| `PropertyDrawer` 里的编辑器（数值框/下拉/勾选/ROI 摘要）与提交链（`PropertyModel::commit → Solution::setParam`）可用 | 要抽成两处共用的 `PropertyPanel` |

## 3. 总体结构

```
quartz.exe（同进程）
├─ RunWindow（主窗口，全屏，缺省进入）           09界面/运行画面/
│    顶栏 TopBar · 左栏 RailBar · 中 HalconView · 右栏 VerdictBlock + CheckItemTable（页签：判定 | 统计）· 底栏 StatusFooter
│    「编辑流程」按钮 → 打开 FlowEditController（工程师能力，v1 无登录，先直接开）
├─ FlowEditController（独立窗口，非模态）               09界面/编辑器/
│    顶栏 EditorToolBar · 左 ToolBox · 中 FlowCanvas · 右 PropertyPanel · 底 PreviewStrip（HalconView 复用）
├─ Theme（主题引擎，进程级单例）                  09界面/主题/
└─ 共享：PropertyPanel（从 PropertyDrawer 抽出）、ToolCatalog（工具目录）、HalconView
```

分层不变：`quartz_ui` 不认识 `SolutionAssembler`；启停、应用拓扑、统计源都由 `main.cpp` 以 `std::function` 注入（S1-b/S2-b 先例）。

## 4. 主题体系（`09界面/主题/`）

- **令牌表 `ThemeTokens`**：底色、面板、边框、文字主/次、主色 `#2B5FA8`、强调、OK 绿、NG 红、缺值黄、选中琥珀、四类节点标题色（采集 `#2B5FA8` / 定位 `#6B46C1` / 测量 `#0E8A8A` / 判定 `#C46A12`）、圆角、间距、字号档（正文 / 标题 / 判定块）。两套实例 `darkTokens()` / `lightTokens()`，值按 09-06 样稿。
- **`Theme` 单例**：`apply(ThemeKind)` 生成整段 QSS 应用到 `qApp`，同时设 `QPalette`（QSS 覆盖不到的原生控件），发信号 `changed(tokens)`；`current()`；`toggle()`。持久化用 `QSettings("Quartz","Quartz")` 键 `ui/theme`，启动时读，缺省 `dark`。
- **自绘控件**（`RailBar` 圆点、`FlowCanvas` 节点与连线、`VerdictBlock`、`HalconView` 背景与叠加色）连 `Theme::changed` 重取颜色并 `update()`；`HalconView` 的叠加色经 `overlayColorName()` 改为从令牌取（深色下 OK 绿/NG 红/默认强调蓝，浅色下同名不同值）。
- **切换入口**：编辑器顶栏「主题」按钮（深/浅），运行画面顶栏也放一个小开关；两处都调 `Theme::toggle()`。
- 字体：`Microsoft YaHei UI` 优先，回退系统 UI 字体；判定块 ≥ 72pt（架构 §10）。

## 5. 运行画面 `RunWindow`（布局 A + 左栏）

| 区域 | 内容 | 来源 |
|---|---|---|
| 顶栏 `TopBar` | 产品名 · 方案名 · 当前工位与触发模式 · 运行态（运行中/已停止）· 相机链路 · 按钮：启动/停止、冻结、编辑流程、主题 | 运行态与启停回调（已有 `setRunControl`）；相机链路来自 `AlarmBridge` |
| 左栏 `RailBar`（复用） | 工位行 + 节点圆点（OK 绿 / NG 红 / 未跑灰 / 告警红「!」）+ 相机行 | 现有类，换主题色，去掉浮层依赖 |
| 中 `HalconView`（复用） | 图像 + 叠加 | 不动，背景色跟主题 |
| 右栏上 `VerdictBlock` | `OK` / `NG` / `--`（无判定）大字 ≥72pt，底色跟结果；下方小字：件号、本轮耗时 | `RunRecord.bOk`、`nPartNo`、`nDoneTsUs - nFrameTsUs` |
| 右栏下 页签「判定」`CheckItemTable` | 五列：序号 / 检查项 / 实测 / 合格范围 / 判定；NG 整行红底，缺值（NaN）整行黄底 | `DisplayPack.items`（`CheckItem`：值、min/max、bOk；±1e9 = 无限显示为「—」） |
| 右栏下 页签「统计」 | 现 `StatsPanel` 的树，改为内嵌页签 | `setStatsProvider` 不变 |
| 右栏下 页签「参数」 | 选中节点的参数**只读**列表（现场看值用） | `PropertyPanel` 只读模式 |
| 底栏 `StatusFooter` | 件号 · 本班 OK/NG 计数 · 节拍 ms · 丢帧 · 提示文字（替代状态栏的 sticky 提示） | `StationCounters`、现有 sticky 机制迁入 |

去掉的：浮动属性抽屉、浮动统计面板、浮动按钮；ROI 编辑迁到编辑器。`CheckItemPanel` 被 `CheckItemTable` 替换。

## 6. 编辑器 `FlowEditController`（E1）

### 6.1 顶栏 `EditorToolBar`
工位下拉（多工位方案）· 「试跑一帧」（Software 模式发软触发；Continuous 提示「连续模式下画面即实时」）· 「应用到运行」（拓扑或参数有未应用改动时高亮）· 「保存」· 「主题」· 右侧提示区（校验错误一句话）。

### 6.2 工具箱 `ToolBox`
按 `ToolCatalog` 分类折叠列表；每项：色块 + 中文名；拖到画布上创建节点（名字自动「形状匹配 2」式去重）；搜索框过滤。

### 6.3 画布 `FlowCanvas`（`QGraphicsView`/`QGraphicsScene`）
- `NodeItem`（N1 卡片）：标题条按类别着色 + 中文名；体内两行：上一帧关键结果（`节点.value` 或 `ok` 文案）与耗时（`NodeBrief.nUs`）；左右各一个 `PortItem`；边框按运行结果着色（OK 绿 / NG 红 / 未跑灰 / 选中琥珀外框）。
- `WireItem`：三次贝塞尔；下游 NG 时变红；悬停加粗；选中可 Delete。
- 交互：拖动节点（写回 `dPosX/dPosY`）、从右端口拖到左端口连线、Delete 删节点/连线、双击重命名、右键菜单（重命名/删除/复制参数）、滚轮缩放（0.25–3×）、空格+拖动/中键平移、框选多选、`F` 适配全图。
- 只表达执行顺序（架构：数据一律走结果表），所以端口不分类型；允许一个上游多个下游、一个下游多个上游；连成环时拒绝并高亮环上节点（`Flow::topoOrder` 的环报告）。
- 首次打开无坐标的方案：按 `topoOrder` 自动分层布局（左→右，同层纵向排），并把坐标写回。
- 运行态着色数据来自 `DisplayThrottle` 的最新记录（`NodeBrief` 列表），与运行画面同一路信号。

### 6.4 属性面板 `PropertyPanel`（从 `PropertyDrawer` 抽出）
- 现有 `PropertyModel`（`setNode/rows/isVisible/commit`）不动；编辑器创建代码（数值框、下拉、勾选、ROI 摘要 + 「在图上画」按钮、依赖行重建、修正回显）搬入 `PropertyPanel`，`PropertyDrawer` 删除。
- 分层：现场 / 判定 / 专家 折叠组，缺省展开现场；每行「标签 | 编辑器 | 单位」；`strGroup` 作二级分组。
- 提交链不变：`PropertyModel::commit → Solution::setParam`（热更新、无需停机）；失败时红字原因、成功修正时橙字回显。
- ROI 编辑：点「在图上画」→ 底部预览拉高并进入 `HalconView` 的 ROI 编辑（S1-b 已有 `beginRoiEdit/endRoiEdit`），确定/取消按钮放在预览条上。

### 6.5 预览条 `PreviewStrip`
`HalconView` 复用；显示最新记录的图像与**选中节点**的叠加（`DisplayPack.overlays` 按 `strNode` 过滤）与该节点检查项；可拖高到窗口一半；「冻结」按钮。

## 7. 模型与热更新

- **拓扑修改 API**：`Solution::replaceFlow(strStation, const Flow&, const ToolRegistry&, QString* pErr)`：`Flow::validate`（无环、名字唯一、类型已注册）通过才替换，置脏，发 `flowChanged(strStation)`。
- 编辑器操作的是**本地副本** `Flow m_flowDraft`；每次改动 `validate`（只查结构）刷新提示；「应用到运行」= `replaceFlow` → `main.cpp` 注入的 `fnApplyTopology(strStation)`：`assembler.stopAll(); assembler.build(solution); assembler.startAll()`（停机几百毫秒，顶栏提示「已应用」或失败原因）。
- 参数修改**不经**副本：直接 `setParam` 热更新（现有语义），节点体内数值下一帧刷新。
- 坐标修改只置脏不触发应用。
- 关闭编辑器：有未应用改动 → 询问「应用 / 丢弃 / 取消」；有未保存 → 关窗自动存（沿用 S1-b 的关窗保存）。
- 运行画面在编辑器应用拓扑时自动刷新左栏节点表（监听 `flowChanged`）。

## 8. 工具目录 `ToolCatalog`（UI 侧）

静态表 类型名 → {中文名, 类别, 类别色}。类型名已按各插件 `staticTypeName()` 核对（2026-09-06，共 13 个）：

| 类别 | 类型名 → 中文名 |
|---|---|
| 采集 | `ImageSource` 图像源 |
| 定位 | `ShapeMatch` 形状匹配、`FitLine` 拟合直线 |
| 测量 | `Caliper` 卡尺、`FindCircle` 找圆、`Blob` 斑点、`Gray` 浓淡检测、`GeoCalc` 几何运算 |
| 读码识别 | `BarCode` 一维码、`DataCode` 二维码、`Ocr` OCR |
| 判定 | `Judge` 判定 |
| 模板 | `Template` 模板（开发样例，工具箱缺省隐藏，可在搜索里找到） |

`src/06检测工具/` 下 `05像素转物理`、`07PLC读`、`08PLC写`、`09存图` 目前是空目录，不进目录表；落地时按类别加一行即可。未登记类型名进「其它」，中文名回退为类型名。后续把中文名与类别下沉到 abi 由插件自报（不在 U1）。

## 9. 测试

| 用例 | 断言 |
|---|---|
| `TestTheme` | 两套令牌完整；QSS 生成含全部令牌值；`apply` 后 `qApp->styleSheet()` 非空且 `QSettings` 记住；`toggle` 往返 |
| `TestToolCatalog` | 全部已注册类型名都有中文名与类别；未知类型回退 |
| `TestFlowCanvasModel`（场景层不依赖显示：`QGraphicsScene` 可离屏构造） | 拖入节点名字去重；连线后 `Flow` 副本多一条边；成环连线被拒且不写入；删节点连带删边；坐标写回 `dPosX/dPosY`；自动布局对无坐标方案给出单调递增 X |
| `TestSolutionReplaceFlow` | 通过校验才替换并置脏、发 `flowChanged`；无效 Flow 拒绝且原方案不变 |
| `TestPropertyPanelModel` | 现有 `PropertyModel` 用例保持；只读模式不创建编辑器 |
| `TestCheckItemTable`（模型层） | 五列文本、NG/缺值行标记、±1e9 显示「—」 |
| 界面冒烟 | 运行画面起 12 s 无 ERROR；编辑器打开/关闭无崩溃；主题切换两次 |

人工验收（`docs/验收记录-U1.md`）：运行画面 A 布局对照样稿；判定块 ≥72pt；NG 红底/缺值黄底；编辑器拖节点、连线、成环拒绝、改参数立即生效、应用拓扑后运行画面左栏刷新、深浅切换即时且重启记住。

## 10. 明确不在 U1

设备页 / 标定页 / 系统页 / 登录与权限（后续切片，「编辑流程」v1 直接开）；撤销重做；多工位并排画布（工位下拉切换）；SVG 图标集（v1 用色块与文字）；多语言（只预留 `tr()`）；节点内嵌图像缩略图；连线上的数据标签。

## 11. 风险

| 风险 | 处置 |
|---|---|
| QSS 全局样式与原生 `HWindow` 子窗口：QSS 不影响它，但深浅切换要手动改 `HalconView` 背景与叠加色 | `Theme::changed` 信号驱动，S1-b 已有 `overlayColorName()` 集中点 |
| `QGraphicsView` 上百节点的重绘 | 节点体文字缓存 `QStaticText`；只在记录到达时更新变化节点 |
| 应用拓扑要停机重建，几百毫秒无帧 | 顶栏明示；参数改动不走这条路 |
| 两窗口共享 `Solution` 与 `HalconView` 显示链 | 记录流经 `DisplayThrottle` 一处扇出到两个视图，视图各自 `RecordView` 副本（S1 记录持帧语义已支持多持有者） |
| 现有用例依赖 `PropertyDrawer`/`CheckItemPanel` 名字 | 抽取时保留 `PropertyModel` 与既有用例；界面类无自动化用例（S1-b 裁定 4） |

## 12. 切片划分

| 切片 | 覆盖 | 交付后能做什么 |
|---|---|---|
| **U1-a 主题与运行画面** | §4、§5、§8、`PropertyPanel` 抽取（§6.4 的共享部分）、`CheckItemTable`、§9 的 Theme/ToolCatalog/CheckItemTable/PropertyPanel 用例 | 新运行画面（A + 左栏）深浅主题可切换；右栏判定块与五列检查项；参数在右栏页签可查看 |
| **U1-b 编辑器** | §6、§7、§9 的 FlowCanvas/ReplaceFlow 用例、验收记录 | 节点画布编辑、改参数、应用到运行 |
