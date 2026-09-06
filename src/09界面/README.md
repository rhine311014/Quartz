# 09界面（quartz_ui，QtWidgets）

| 子目录 | 放什么 | 切片 |
|---|---|---|
| `运行画面/` | 全屏第二窗口：判定大字、检查项清单、改公差、人工复判、换型、看板（S0-b2 空壳与插件面板；S0-b3 工位列表与计数；U1-a Task 4 起重组为五区固定布局——顶栏/工位节点栏/图像/右栏判定与页签/底栏，去悬浮抽屉，主题接线） | S1 |
| `工位页/` | 工具链列表、属性表（按 ParamSpec 渲染）、带叠加层的图像视图、在图 ROI 编辑 | S1 |
| `设备页/` | 相机与 PLC 卡片，带真实状态 | S2 / S3 |
| `标定页/` | mm/px 与坐标系标定 | S5 |
| `系统页/` | 账号、审计、诊断包、主从状态 | S4 / S5 |
| `向导/` | 四步：图从哪来、加检查项、判定、发给设备 | S5 |
| `登录/` | 登录框 | S5 |

| 运行画面组件 | 放什么 | 切片 |
|---|---|---|
| `RunWindow.h/.cpp` | 运行画面主窗口，五区固定布局的装配点（U1-a Task 4 由 S1-b/S2-b 落地时的浮层式窗口类改名而来）：顶栏/水平分割器（工位节点栏\|图像\|右栏）/底栏，去悬浮抽屉与浮动按钮；ROI 在图编辑与训练链已删除，迁 U1-b 流程编辑器 | 已落地（S1-b）；U1-a Task 4 五区重组 |
| `ViewGeometry.h/.cpp` | 视图几何与 ROI 换算；`overlayColorName` 按主题令牌取色 | 已落地（S1-b）；U1-a Task 4 主题接线 |
| `HalconView.h/.cpp` | HALCON 窗口承载；图像区底色跟主题令牌 `colorImageBg` | 已落地（S1-b）；U1-a Task 4 主题接线 |
| `PropertyModel.h/.cpp` | 属性行模型 | 已落地（S1-b） |
| `PropertyPanel.h/.cpp` | 属性面板（从 S1-b 悬浮属性抽屉抽取）：`setReadOnly(true)` 后只显示不可编辑，运行画面右栏「参数」页签用只读模式，U1-b 流程编辑器复用可编辑模式 | 已落地（U1-a Task 3） |
| `RailBar.h/.cpp` | 工位节点栏，最小宽 140；颜色跟主题令牌，`Theme::changed` 时重画 | 已落地（S1-b）；S2-b 补相机离线/看门狗告警标红（`setStationAlarm`）；U1-a Task 4 主题接线 |
| `VerdictBlock.h/.cpp` | 判定块（右栏顶部，固定高 160）：大字 OK/NG/--，底为判定色时固定白字 | 已落地（U1-a Task 3） |
| `CheckItemTable.h/.cpp` | 检查项表（右栏「判定」页签）：五列，数据经 `CheckItemRows.h` 格式化 | 已落地（U1-a Task 3） |
| `TopBar.h/.cpp` | 顶栏（固定高 44）：产品/方案/工位/运行态/相机链路展示 + 启停/冻结/编辑流程/主题四个按钮 | 已落地（U1-a Task 3） |
| `StatusFooter.h/.cpp` | 底栏（固定高 32）：件号/OK-NG/节拍/丢帧四个计数 chip + 自清提示 | 已落地（U1-a Task 3） |
| `StatsPanel.h/.cpp` | 统计面板（右栏「统计」页签，U1-a Task 4 起不再悬浮）：两列「项\|值」树，相机/队列/工位/看门狗四组，各挂实例子树；可见（页签在前台）时 1 秒轮询 `RuntimeStats`，相机离线/看门狗告警时整行标红 | 已落地（S2-b）；U1-a Task 4 改嵌页签 |

没有任何算子专用对话框。需要 OpenCV 或 HALCON 绘图的地方只在界面线程，且不进 worker。

`主题/` 子目录（`Theme.h/.cpp`、`ThemeTokens.h`）是全项目唯一允许出现颜色十六进制字面量的地方（`Theme.cpp` 的两个
`darkTokens()/lightTokens()` 函数），其余界面代码一律读 `Theme::instance().tokens()` 取色；深浅切换靠 `Theme::changed`
信号，自绘/手算颜色的控件（本目录的 `RailBar`/`HalconView`/`ViewGeometry`/`VerdictBlock`/`CheckItemTable`/`TopBar`）
都显式订阅它主动重绘，QSS 驱动的普通控件（`TopBar`/`StatusFooter` 的 `#chip`、`QTabWidget` 等）随 `qApp` 整体重发样式表自动跟着换。

同目录下的 `ToolCatalog.h/.cpp`（20260907 ZJH 补充：U1-a Task 2 新增，此前遗漏未记录）是工具类型的静态目录表（13 条，按工具箱顺序
声明：采集→定位→测量→读码识别→判定→模板），`info()` 按 `strType` 查名称/分类，`categoryColor()` 把 7 个 `ToolCategory` 映射到
`ThemeTokens` 的节点色。20260907 ZJH T5 终审 m8 订正：目前无生产消费者（`CheckItemTable`/`CheckItemRows` 都不引用它，此前这里的
「供检查项表复用」是过时描述），仅 `TestToolCatalog` 覆盖（与 `ToolRegistry::typeNames()` 交叉校验），首个消费者是 U1-b 工具箱面板。
