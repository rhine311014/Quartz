# B · 视觉审核报告（第一条：美观）

> 对象：`E:\DevelopmentTools\Quartz\.claude\worktrees\q16-tools`，分支 worktree-q16-tools @ bde6a79（含 Q17 工具面板化）。只读审核，仓库一个字节没动。
> 方法：Grep / 读码；拿 Qt 6.10.1 源码（`E:\DevelopmentTools\QT\6.10.1\Src\qtbase`）核对样式表机制；对历史截图做像素取样；按 WCAG 公式算对比度。临时脚本都在 scratchpad 的 `ui_audit/` 下（`stats.py` 统计、`contrast.py` 对比度、`sym.py` 符号扫描、`crop.py` 截图取样）。
> **截图说明**：`docs/images/` 77 张都是 09-07 到 09-30 提交的，早于 Q2–Q17，看配色、字号、密度可以，看布局不行（检测工位现在是两栏 + 工具面板，截图里还是五步导航 + 右栏）。`docs/superpowers/screenshots/` 29 张（10-11 到 10-15）是测试夹具离屏抓的图：底色是 Qt 缺省的 #EFEFEF、字体是点阵字、全局样式表没套上，**配色和字体一律不能拿来判断**。只能靠实机截图确认的结论都标了「待核」。

---

## 总表

| # | 问题 | 影响面 | 严重度 | 改法 | 改动量 |
|---|---|---|---|---|---|
| V1 | 全局 QSS 的 `QWidget{font-size}` 把所有 `setFont` 改的字号都盖掉了，字号层级塌成 10pt 一档：数值面板 28pt、按钮 14pt、首启标题 16pt、装配判定 1.8×、界面设计器里的「字号」属性**都不生效** | 全部 QWidget 文字（约 16 处显式改字号，外加设计器 7 种控件的字号属性） | 高 | 字体改由 `QApplication::setFont` 下发，QSS 基础段删掉 font-family / font-size；加字号令牌（辅助 9 / 正文 10 / 小标题 11 粗 / 标题 14 / 大数 28），配一个 `applyFontRole()` | 小（Theme.cpp 约 10 行）+ 中（约 16 处换成令牌，之后过一遍截图） |
| V2 | 运行画面「数值」控件的底板和边框从来没画出来过：类型选择器 `NumericPanel {` 匹配不上带命名空间的 `quartz::ui::NumericPanel` | 操作员自定义画面 | 高 | 改成 `setObjectName("numericPanel")` 加 `#numericPanel{…}` | 小（2 行） |
| V3 | 图像叠加看不清：结果线用的是**填充色** OK #0F7A3A / NG #A11F2B，压在中灰零件上对比度只有 1.38 / 1.94；没有黑衬边；HALCON 线宽 2 是物理像素（150% 下只合 1.33 逻辑 px）；HALCON 文字没设字体也没底衬；GL 视图的 NG 字压 90% 黑底只有 2.37:1；编辑图形另用 HALCON 亮色名，同一张图上两套画法 | 运行画面、工具面板、模板制作的所有图像 | 高 | 加叠加专用令牌（亮饱和色，两套主题同值）；**所有**结果图元都走「黑衬 + 本色」两遍；线宽、字号乘 dpr；HALCON 设字体，文字加底框 | 中 |
| V4 | 层次和分区几乎看不出：面板对页面只有 1.11:1（暗）/ 1.08:1（亮），边框对面板 1.22 / 1.34；按钮、输入框、下拉、状态 chip 都是「面板底 + 1px 淡边」，长得一样；QTabWidget 页签比页内还亮（页内的纯 QWidget 被全局底色涂深了） | 全局 | 高 | 拉开三层底色（页面 < 面板 < 凸起），边框调到 ≥ 1.9:1，输入框改用凹陷底；QSS 基础段的底色只给窗口级控件 | 中（Theme.cpp 加令牌，TestThemeContrast 改门槛） |
| V5 | 全局 `QWidget{background-color}` 让每个 QLabel / QFrame 都画一块页面底色。工具面板的页签、名字、卡片里的 QLabel 都没设透明，琥珀「未连」页签和蓝色卡片头上很可能出现深色字块；「未连」页签的字色也没换成 `colorOnWarn`（要是透明了就是 1.29:1） | Q17 工具面板，以及所有彩色容器里的标签 | 中（**待核**） | 基础段加 `QLabel, QCheckBox, QRadioButton, QToolButton{background:transparent}`；`[unset="true"] QLabel{color:colorOnWarn}` | 小 |
| V6 | 没有图标体系：全仓 0 个 SVG / qrc 图标（`resources/` 下只有 i18n）。按钮几乎全是纯文字；当图标用的混着 emoji（🖼📁📄🔍🔒⚡，出来是彩色字形）、几何符号（◇◎△□○●◆▸）、箭头（‹ › ↑ ↓ ↳ ←）、全角＋和半角 +、× 和 ✕、☀☾，共 61 处 | 全局，Q17 工具面板最集中（33 处） | 高 | 引入一套单色线性 SVG 图标（Tabler / Lucide 这类 MIT 授权），按主题色重着色、按 dpr 缓存；工具库每类工具配一个图标 | 大（新模块 + 约 60 处替换，可以分批） |
| V7 | 顶栏全是同等分量的纯文字按钮（生产态约 17 个控件，调机态约 24 个）；「启动 / 停止」不是绿 / 红，「退出」不是危险色；模式段、状态 chip、动作按钮看起来一样，组和组之间没有分隔 | 主窗口顶栏（每一屏都在） | 高 | 分三组加竖分隔线；产线控制用大号语气按钮（启动绿实心 / 停止红实心）；入口类按钮图标化，配 tooltip | 中 |
| V8 | 状态色不成体系：「正常 / 运行」有 5 种绿，「错误」3 套红，「警示」5 种琥珀；「选中」和「警示 / 超时」是同一种琥珀（色差 1.04）；设备页用的是 GitHub / Bootstrap 那套色，包括暗色主题下的浅粉横幅；设计器控件的缺省色写死了 MERLIC 的值 | 运行画面、设备窗口、设计器、画布 | 高 | ThemeTokens 加「信号色」和「横幅三档」两组，选中色改蓝，琥珀只留给警示；UiCatalog 缺省色改成空（跟主题） | 中 |
| V9 | 没有危险按钮样式：ButtonTone 只有 Normal / Primary / Warn 三档；约 20 个删除 / 清空 / 停止 / 退出按钮和普通按钮一个样（有两处自己染了红字）；Primary 全仓只用了 7 次 | 全局 | 中 | 加 `ButtonTone::Danger`（红描边红字，悬停红底白字）；20 处各加一行 | 小 |
| V10 | 圆角、边距、间隔没有刻度：圆角出现 2 / 3 / 4 / 6 / 8 五种（令牌是 6）；边距有 25 种组合，间隔 9 种；`nSpacingPx` 在主题目录外只被引用 11 次 | 全局 | 中 | 加 `nRadiusSm/Md/Lg` 和 `nSpace1..5` 令牌，再加一个 `ui::margins()` 帮手；逐目录收口 | 中（机械替换约 270 处，可分批） |
| V11 | 有一批控件 QSS 里没有规则，走 Windows 11 原生画法（系统强调色、浅色方框），暗色主题下像贴上去的：QSlider（18 处）、QProgressBar、QGroupBox（10）、勾选框 / 单选框的指示器（98）、树的展开箭头、QPlainTextEdit（19） | 设置页、模板制作、属性树 | 中 | `buildStyleSheet` 补六段 | 小–中 |
| V12 | 空状态、加载中、出错都没有统一样子：40 多条空提示各写各的；判定块空闲时 72pt 的「--」显示成两根白条；53 个 QMessageBox；出错提示分散在 5 处各自染红；加载只有忙光标 | 全局 | 中 | 做 `EmptyState`（图标 + 一句话 + 可选动作）和 `InlineBanner`（三档令牌色）两个小部件；判定块空闲改「待机」 | 中 |
| V13 | 页面像说明书：约 150 个折行说明标签常驻界面（设备页 22、装配 23、运行画面 14）；标题字号令牌 `nTitleFontPt` 只有 5 个控件在用 | 设备、装配、对位、节点设置 | 中 | 说明挪进 ⓘ 悬停；界面上只留短标签；V1 修好之后启用四档字号 | 中–大（文案要逐页改） |
| V14 | Q17 工具面板的细节：「未连」整块琥珀填充，比判定色还抢眼；页签边框用 colorTextDim，和全局边框不是一套；数据弧线用 colorPrimary，对面板只有 2.50:1；省略宽度写死 130–160 px；名字字号 0.9× | Q17 工具面板 | 中 | 「未连」改成琥珀 2px 描边加小三角；弧线改 colorAccent；边框统一 | 小 |
| V15 | 高 DPI 下发糊的位图：三处图标 / 示意图按 1× 画，没设 devicePixelRatio，150% 下被拉伸（里面的字更糊） | 设计器控件库、流程清单、标定向导 | 低–中 | 改用 `dotIcon()`，或按 `devicePixelRatioF()` 建图 | 小 |
| V16 | SPC 图：数据线用 colorPrimary 1.2px，对面板 2.50:1；UCL / CL / LCL 三个标签挤在 36px 宽的一列里互相压（截图里叠成了「UCX」） | 统计页签 | 低–中 | 数据线改 colorAccent 1.5–2px；标签挪到右端，避让 | 小 |
| V17 | 字体小毛病：等宽读数用 Consolas，内容里却有中文（「底图」「灰度」），中文回落到别的字体，和周围的雅黑混排；HALCON 叠加字是缺省字体 | 图像读数、叠加文字 | 低 | 族名写成 `Consolas, 'Microsoft YaHei UI'`；HALCON 设字体 | 小 |
| V18 | 切主题之后残留旧色：8 个文件把令牌色烘进了行内样式表，却没订阅 `Theme::changed`，要等下一次数据刷新才换（状态栏的警示 / 存图 chip、装配检查器、模板页等） | 运行期切深浅 | 低（**待核**） | 统一走一个 `ThemedStyle` 帮手（订阅后重设），或改成属性选择器交给 QSS | 小–中 |

---

## 最影响美观的前 5 条

1. **V6 + V7：没有图标，顶栏、工具面板全是文字，符号和 emoji 还混着用。** 这是和 MERLIC、VisionMaster 第一眼差距最大的地方。证据：`resources/` 只有 i18n 三个文件；`工具流程/ToolWorkspace.cpp:285,304,311,358,631,638,649,656,683,713,729,812`；`工具流程/ToolFlowView.cpp:438,448,451,457`；`编辑器/PreviewStrip.cpp:132,134,386-391`；`运行画面/TopBar.cpp:26-285,472,503`；`装配/AsmStageBoard.cpp:69,559,875`。改法：一套单色 SVG 图标，按令牌色重着色；顶栏分组、图标化；工具库每类一个图标。
2. **V4：分区和控件层次对比太低，整屏是一块平板。** 证据：`主题/Theme.cpp:33-35`（暗色 bg #151922 / panel #1C2230 / border #2A3140，算出来 1.11:1 和 1.22:1）、`:73-75`（亮色 1.08:1 和 1.34:1）、`:253-260`（按钮）、`:331-338`（输入框）、`:555-564`（chip）都是同一个面板底加淡边。改法：三层底色、加深边框、输入框改凹陷底、按钮用凸起底。
3. **V3：图像叠加看不清，而且和编辑图形不是一套画法。** 证据：`运行画面/ViewGeometry.cpp:206-215,241-246`（叠加取 colorOk / colorNg 填充色）、`运行画面/HalconView.cpp:1367`（`SetLineWidth(2)`，物理像素）、`:1604-1645`（结果图元没有衬边，WriteString 没设字体也没底框），对照同文件 `:1219-1222,1475,1525,1548`（取样预览和 ROI 编辑都有黑衬边，用的是 HALCON 亮色）；截图 `docs/images/5b-spc.png` 里「1号穴」几乎看不见。改法：叠加令牌改亮饱和色，统一黑衬；线宽、字号乘 dpr；文字加底框。
4. **V1 + V2：字号层级塌成一档，大数字和大标题都不大，数值控件连底板都没有。** 证据：`主题/Theme.cpp:234-241`；Qt 源码 `qstylesheetstyle.cpp:6438-6452`（`rule.font.resolve(localFont)`，样式表里的字号压过控件自己设的）；`运行画面/BoundWidgets.cpp:26-29`（28pt）、`:74`（选择器没带命名空间）；截图 `docs/images/m8-t3-widgets-screen.png`（「403.478 px」是 10pt 粗体，面板没有底和边）、`docs/images/m8-t5-first-run-guide.png`（16pt 的标题和正文一样大）。改法：字体改由 `QApplication::setFont` 下发，QSS 去掉 font-size；加字号令牌；面板改用 objectName 选择器。
5. **V8：状态色和选中色的语义乱。** 证据：`设备页/CommPage.cpp:67-69,75,877-879`、`设备页/DeviceWindow.cpp:173-174,1009`（GitHub / Bootstrap 色，暗色主题里出现 #f8d7da 浅粉横幅）、`布局/UiCatalog.cpp:373-375,492-493`（#008000 / #78cc00 / #3c3c3c）、`主题/Theme.cpp:361-373`（主题文件里也写了 #d9534f / #d29922）；「选中」和「超时」共用一种琥珀：`编辑器/NodeItem.cpp:32,435`、`运行画面/StationTile.cpp:149`、`运行画面/RailBar.cpp:86,103`。改法：信号色、横幅色收进令牌；选中改蓝；琥珀只表示警示。

---

## 1. 主题体系被绕开的情况

主题目录（`主题/Theme.cpp` 的 `darkTokens()` / `lightTokens()`）是唯一允许写颜色字面量的地方（README 第 72 行）。实际统计（`stats.py`，已去掉注释行）：

| 目录 | setStyleSheet | 写死色 | 改字号 | 定尺寸 | 最小/最大 | 边距/间隔字面量 | 符号当图标 | 弹框 |
|---|---|---|---|---|---|---|---|---|
| 运行画面 | 32 | 6 | 7 | 5 | 17 | 46 | 8 | 22 |
| 装配 | 47 | 0 | 4 | 4 | 18 | 63 | 6 | 0 |
| 工具流程 | 6 | 0 | 6 | 3 | 7 | 40 | 33 | 0 |
| 节点设置 | 13 | 0 | 0 | 2 | 5 | 41 | 1 | 17 |
| 主题 | 1 | 60 | 2 | 0 | 0 | 0 | 0 | 0 |
| 编辑器 | 6 | 0 | 0 | 4 | 6 | 24 | 7 | 6 |
| 设备页 | 11 | 25 | 0 | 1 | 4 | 5 | 1 | 3 |
| 布局 | 0 | 6 | 1 | 0 | 7 | 18 | 4 | 0 |
| 对位页 | 5 | 0 | 0 | 0 | 1 | 7 | 1 | 2 |
| 设置导航 | 3 | 0 | 2 | 1 | 5 | 1 | 0 | 0 |
| 模板制作 | 0 | 0 | 0 | 0 | 4 | 7 | 0 | 0 |
| 主从 | 3 | 0 | 0 | 1 | 0 | 4 | 0 | 0 |
| 精度体检 | 3 | 0 | 1 | 0 | 1 | 2 | 0 | 0 |
| 系统页 | 2 | 0 | 1 | 0 | 0 | 1 | 0 | 3 |
| 图像视图 | 1 | 2 | 0 | 0 | 0 | 2 | 0 | 0 |
| 统计 | 0 | 0 | 0 | 0 | 1 | 3 | 0 | 0 |
| 图集 / 工具目录 / 标定页 | 0 | 0 | 0–1 | 0 | 1–2 | 0–2 | 0 | 0 |
| **合计** | **133** | **99** | **25** | **21** | **78** | **267** | **61** | **53** |

几点说明：
- **主题目录的 60 个写死色**大多是令牌定义，合规；但有 4 处不合规：`Theme.cpp:361-373` 的 commLevel 规则在 QSS 里直接写了 `#d9534f` / `#d29922`，没走令牌。
- **设备页的 25 个全都不合规**（GitHub / Bootstrap 色）；**布局的 6 个**里 5 个是 UiCatalog 的缺省色；**运行画面的 6 个**是 HalconView 的 HALCON 色名（black / magenta / green / cyan / yellow）加一个叠加衬底色。
- **133 个 setStyleSheet**：其中大约 120 个颜色取自令牌（不是写死），暗色主题本身不会出问题，但有两个副作用——一是 V18 的残留旧色（8 个文件没订阅 `Theme::changed`：`工具流程/ExposePage.cpp`、`精度体检/PrecisionCheckPage.cpp`、`节点设置/ModelPage.cpp`、`装配/AsmInspector.cpp`、`装配/AsmPositionTable.cpp`、`装配/AsmWizardPage.cpp`、`运行画面/LimitSheetPanel.cpp`、`运行画面/StatusFooter.cpp`，另外三个对话框寿命短，不算）；二是行内样式表会叠加 V5 的底色问题。
- **定尺寸都是逻辑像素**，Qt 在 150% 下会整体放大，本身不会糊；风险集中在两处：HALCON 原生窗口用的是物理像素（V3），以及固定高度装不下字（`运行画面/StationTile.cpp:49` 的「改模板」按钮固定 18px，QSS 又给了 1px 边框，内容区 16px，比雅黑 10pt 的行高约 17.6px 还矮，**可能切掉字的下沿，待核**）。

### 最严重的 15 处写死 / 绕开主题

| # | 位置 | 写死了什么 | 暗色 / 150% 下的后果 | 改法 |
|---|---|---|---|---|
| 1 | `主题/Theme.cpp:234-241` | `QWidget{font-family;font-size:10pt}` | 所有 `setFont` 改的字号都在控件 polish 时被打回 10pt（Qt 源码 `qstylesheetstyle.cpp:2702-2707` 在 setPalette 里调 `updateStyleSheetFont`，`:6438-6452` 用样式表的字号压过控件自己的） | 字体改用 `pApp->setFont()`；QSS 只管颜色 |
| 2 | `运行画面/BoundWidgets.cpp:74` | `"NumericPanel { background-color… }"` | 类在 `quartz::ui` 命名空间里（`BoundWidgets.h:17,19`），选择器匹配不上，面板没有底和边（截图 m8-t3-widgets-screen 取样全是 #151922） | `#objectName` 选择器 |
| 3 | `运行画面/BoundWidgets.cpp:26-29,171-174` | 数值 28pt、按钮 14pt | 被第 1 条盖掉，大数字只有 10pt | 第 1 条修完自动生效；改成取令牌 |
| 4 | `运行画面/ViewGeometry.cpp:206-215,241-246` | 叠加取 colorOk / colorNg（填充色） | 中灰图上 1.38 / 1.94，暗图上 NG 只有 2.49 | 叠加专用亮色令牌 + 衬边 |
| 5 | `运行画面/HalconView.cpp:1367,1476,1526,1549` | `SetLineWidth(2)`，衬边 4 | HALCON 窗口是物理像素，150% 下比 Qt 画的细 1/3 | `qRound(2 * devicePixelRatioF())` |
| 6 | `运行画面/HalconView.cpp:1637-1645` | `WriteString`，没设字体，没底框 | 150% 下极小，没有底衬，亮图暗图都难读（5b-spc「1号穴」） | `SetFont` 按 dpr；用 `DispText(…,"box",…)` |
| 7 | `设备页/CommPage.cpp:877-879` | 横幅 `#f8d7da / #ffd43b / #e7f1ff` | 暗色主题里出现亮粉 / 亮黄 / 亮蓝条，对暗页面 13:1，非常刺眼 | 横幅三档令牌（暗色主题用深底亮字） |
| 8 | `设备页/CommPage.cpp:75` | 段标题条 `#6e7681` 加白字 | GitHub 灰压在海军蓝主题上，色相不一致 | 用 colorPanel 加 colorBorder 加粗字，或「段标题」令牌 |
| 9 | `设备页/CommPage.cpp:67-69,149,331,579,863-864,1065`；`设备页/DeviceWindow.cpp:173-174,1009,1501,1689` | `#3fb950 #d9534f #d29922 #6e7681 #8b949e` | 同一个「正常 / 出错」和运行画面不是一种颜色 | 信号色令牌 |
| 10 | `主题/Theme.cpp:361-373` | QSS 里写 `#d9534f` / `#d29922` | 主题文件自己破了规矩；亮色主题下 #d29922 描边压白底只有 2.4:1 | 改引 colorNgText / colorWarnText |
| 11 | `布局/UiCatalog.cpp:373-375,492-493` | 接管 `#78cc00/#3c3c3c/#ffffff`，执行状态 `#008000/#7f7f7f` | 操作员画面一放就是另一套绿，切亮色主题时 #3c3c3c 是一块深灰 | 缺省值改成空（跟主题），README 说的就是这样 |
| 12 | `运行画面/HalconView.cpp:1475,1500,1525,1548`；`图像视图/GlImageView.cpp:801` | HALCON 色名 magenta / yellow / green / cyan，Qt::magenta | 编辑图形和结果图形两套色系 | 「编辑色」令牌，和结果色一起设计 |
| 13 | `工具流程/ToolWorkspace.cpp:443` | 「未连」页签整块 `colorWarnFill` | 里面的 QLabel 字色没换（1.29:1）或者出现底色字块（V5，待核） | 描边代替填充，补 `colorOnWarn` |
| 14 | `运行画面/StationTile.cpp:34,49,71,199,231-233` | 22px 条、18px 按钮、40×22 判定、圆角 3px | 18px 按钮可能切字（待核）；圆角和令牌 6 不一致 | 高度按 `fontMetrics().height()+4` 算；圆角取令牌 |
| 15 | `布局/UiDesignerPage.cpp:66-78`；`编辑器/FlowListView.cpp:24-34`；`标定页/CalibWizard.cpp:42-44` | 1× 的 QPixmap | 150% 下被拉伸发糊 | 用 `dotIcon()` 或按 dpr 建图 |

附带：`设置导航/SetupNavigator.cpp:169-171` 给 chip 根部件设了**不带选择器**的 `border`，边框一路传给子标签，截图 `m1-setup-nav.png` 里每一步都是「框里套两个小框」。Q17 之后五步导航只在无头 / 测试宿主上出现，优先级低，但同样的写法以后别再用。

---

## 2. 一致性

**按钮**
- 只有 QSS 一套：padding 4/8、圆角 6、面板底加淡边（`Theme.cpp:253-305`）。主次分档靠 `ButtonTone`（`主题/ButtonTone.h:17`：Normal / Primary / Warn），**没有 Danger 档**；Primary 全仓只用了 7 次（`AlignWindow.cpp:1037,1104,1221`、`ManualPickBar.cpp:32`、`NodeSetupBar.cpp:94`、`AsmStageBoard.cpp:333`，外加 `TopBar.cpp:634` 按条件设）。所以大多数窗口里「要做的那件事」不突出。
- 高度不统一：缺省约 28px；`ButtonPanel` 最小 48（`BoundWidgets.cpp:170`）；`ModelPage.cpp:181` 最小 34；`StationTile.cpp:49` 固定 18；`ModelPage.cpp:110` 固定宽 64。
- 危险操作和普通按钮一个样：`PreviewStrip.cpp:242`「清空」、`CavityPage.cpp:148,150`、`ModelPage.cpp:61`、`RulesPage.cpp:71`、`CommPage.cpp:189-190`、`DeviceWindow.cpp:1200`（运动「停止」）、`TemplatePage.cpp:127`、`AlignWindow.cpp:432`、`UserManagerDialog.cpp:63`、`RunWindow.cpp:842`、`TopBar.cpp:282`「退出」。只有 `AsmWizardPage.cpp:2525` 和 `AsmPositionTable.cpp:472` 自己染了字色，而且一个用红、一个用琥珀。
- 禁用态：透明底加虚线框加 colorTextDim（`Theme.cpp:296-301`）。disabled 字色和「次要说明文字」是同一个色（#8FA4BF，对页面 6.89:1），禁用按钮和旁边的说明一样亮。建议禁用字再降一档（≈ 3:1）。

**输入框 / 下拉**：一套规则（`Theme.cpp:331-383`），但底色和按钮一样是 colorPanel，焦点前只有 1.22:1 的边框，暗色主题下输入框和按钮分不清（截图 `5b-region-node.png` 右侧参数树）。下拉箭头宽 20、高 8，没给图片，走原生箭头。

**表格表头**：一套（`Theme.cpp:449-455`，粗体、面板底）。检查项表的「判定」列是 OK / NG **纯文字、不着色**（`CheckItemTable.cpp:111-123` 的 setCell 统一 `setForeground(colorText)`，判定列在 `:149-150`），靠整行淡底色区分；成熟软件一般给判定格一个绿 / 红胶囊。

**分组框**：QGroupBox 有 10 处，QSS 没有规则（原生标题和框线）。装配和工具面板改用自己的 `#asmCard`、`#asmStage`、`#wsPanel` 卡片，圆角和边框粗细各不相同（见 §4）。

**页签**：Qt 页签是主色实心选中态（`Theme.cpp:398-425`）；`ViewWidgets.cpp:112` 设计器页签可配活动色；工具面板的「参数页签」是自己做的 QFrame（细边框、名字写在下面）。两种页签语言可以接受（照 MERLIC），但工具面板页签的边框用的是 `colorTextDim`（`ToolWorkspace.cpp:442`），全局边框用的是 `colorBorder`，同一块面板里两种边框色。

**工具栏**：三个窗口的顶栏都固定 44（`RunWindow.cpp:142`、`EditorToolBar.cpp:57`、`NodeSetupBar.cpp:16`），这一点统一得好；但按钮全是文字，主题切换按钮用 ☾ / ☀ 字形（`TopBar.cpp:503`、`EditorToolBar.cpp:396`）。

**状态色（同一种状态在不同页面颜色不同）**

| 状态 | 用到的颜色 | 出处 |
|---|---|---|
| OK / 运行 / 开 | #0F7A3A（判定块填充）、#3FCF8E（文字）、#3fb950（通讯点、IO 灯、输出按钮）、#008000（执行状态缺省）、#78cc00（接管缺省） | `Theme.cpp:40,59`；`CommPage.cpp:67`；`DeviceWindow.cpp:173,1009`；`UiCatalog.cpp:373,492` |
| NG / 错误 | #A11F2B / #FF6B6B、#d9534f、#f8d7da + #721c24 横幅 | `Theme.cpp:41,60,362`；`CommPage.cpp:68,863,877,1065`；`DeviceWindow.cpp:1501,1689` |
| 警示 | colorMissing #B8860B、colorWarnText / Fill #F2B84B、#d29922、#ffd43b | `Theme.cpp:42,61,63,365`；`CommPage.cpp:149,579,864,878` |
| 离线 / 停 | colorTextDim #8FA4BF、#6e7681、#7f7f7f、#3c3c3c | `CommPage.cpp:69`；`DeviceWindow.cpp:174`；`UiCatalog.cpp:374,493` |
| 选中 | colorSelected #FFB84D（工位格外框、画布节点、选中连线）、colorPrimary 半透明（左侧工具流程） | `StationTile.cpp:149`；`NodeItem.cpp:435`；`WireItem.cpp:107`；`ToolFlowView.cpp:264` |
| 超时 | 也是 colorSelected | `NodeItem.cpp:32`；`RailBar.cpp:86,103` |

还有：检查项表里「缺值」用 colorMissing、「提示」用 colorWarnFill，**同一张表里两种琥珀表示两种意思**（`CheckItemTable.cpp:102-108`）；设计器控件库给「交互」类图标用 colorOk 绿（`UiDesignerPage.cpp:62`），让 OK 绿多了一种跟判定无关的用法。

---

## 3. 图标

- **资源**：`resources/` 只有 `i18n/` 三个文件；全仓唯一的图片资源是 `src/10应用/quartz.ico`。没有 qrc，没有 SVG，也没引 `QIcon::fromTheme`。真正用到的位图只有两类：`DotIcon.h` 的圆点（按 dpr 画，做得对），以及 `CommPage.cpp:694` 的一处 `standardIcon(SP_DirOpenIcon)`（Windows 原生文件夹图标，风格又是另一套）。
- **文字符号当图标**（`sym.py` 扫字符串字面量）：
  - emoji（彩色字形，走 Segoe UI Emoji，基线和雅黑对不齐，暗色工业界面里很突兀）：🖼 `ToolWorkspace.cpp:638,812`；📁📄 `:713`；🔍 `ToolFlowView.cpp:438`；🔒 `AsmInspector.cpp:278`、`AsmStageBoard.cpp:69`；⚡ `ToolWorkspace.cpp:301,381,391,593`。
  - 几何符号：◇◎△□○ `PreviewStrip.cpp:386-391`（ROI 形状）；◆ `ToolWorkspace.cpp:631,805`；□ `:729`；●○✕ `LineStateView.cpp:20-28`、`TopBar.cpp:472`；▸ `AsmStageBoard.cpp:559`；▶◀ `StationGrid.cpp:44-45`、`AsmInspector.cpp:472`；★⚠ `RunWindow.cpp:902,904`。
  - 箭头 / 括号：‹ › `ToolWorkspace.cpp:358,470,649,656,739,749`、`RunWindow.cpp:3045`；↳ `ToolWorkspace.cpp:642,647,678,691,708,737`；↑↓ `ToolFlowView.cpp:448,451`、`UiPropertyPanel.cpp:427,431`；↓ `ToolWorkspace.cpp:812`。
  - 加减号混用：半角 `+`（`ToolWorkspace.cpp:285,304,372`、`PreviewStrip.cpp:134`、`UiDesignerPage.cpp:203`）、全角「＋」（`EditorToolBar.cpp:91,411`、`AsmStageBoard.cpp:875`、`AsmWizardPage.cpp:175`、`CommPage.cpp:162`）、U+2212「−」（`PreviewStrip.cpp:132`）。
  - 关闭 / 删除：× `ToolWorkspace.cpp:311`、`ToolFlowView.cpp:457`；✕ `ToolFlowView.cpp:334,415`、`LineStateView.cpp:24`。
  - 勾：✓ `ToolFlowView.cpp:334`、`ToolWorkspace.cpp:593,683`、`AsmWizardPage.cpp:1159`。
- **尺寸**：字形图标的大小跟着字号走（10pt），emoji 的视觉尺寸比同字号汉字大一圈；`ToolFlowView.cpp:325-337` 的状态角标是 12px 圆里写 8pt 的 ✓ / ✕，150% 下 18 物理像素，能看，但和其他地方的 ✓ 不一样大。
- **高 DPI 糊**：`UiDesignerPage.cpp:66`（18×18，里面还有 8pt 字）、`FlowListView.cpp:26`（12×12）、`CalibWizard.cpp:43`（160×90 示意图，里面有字）都没设 `setDevicePixelRatio`。字形图标是矢量字体，不糊。
- **改法**：一套 24px 网格的单色线性 SVG（建议 Tabler Icons 或 Lucide，MIT 授权），首批约 40 个：启动、停止、单帧、下一帧、设置、用户、退出、主题、加、删、关闭、展开 / 收起、搜索、上 / 下、文件、文件夹、图像、锁、触发、条件、ROI 四种形状、缩放 + / −、适应、取样、调优、训练、警示、错误、信息、勾、相机、IO、通讯、标定、对位、模板。写一个 `ui::icon(name, QColor)`：用 QSvgRenderer 按 `devicePixelRatioF()` 渲染成 QPixmap，按 (名字, 色, dpr) 缓存，`Theme::changed` 时清缓存。工具库每个工具类别配一个图标，和类别色一起用。

---

## 4. 间距与密度

- **没有刻度**：边距有 25 种组合（`(0,0,0,0)` 94 次、`(6,6,6,6)` 14、`(6,2,6,2)` 8、`(4,4,4,4)` 6、`(8,8,8,8)` 5、`(12,0,12,0)` 5、`(36,0,0,0)` 2……）；间隔 0 / 1 / 2 / 3 / 4 / 6 / 8 / 10 / 26，其中 `setSpacing(4)` 34 次、`(6)` 20 次、`(2)` 13 次。`nSpacingPx`（8）在主题目录外只被引用 11 次。圆角：令牌是 6，实际还有 2（`NodeItem.cpp`）、3（`StationTile.cpp:199,233`、`EditorToolBar.cpp:308`、`ManualPickBar.cpp:53`、`InteractWidgets.cpp`、`GlImageView.cpp:80`）、4（`ToolWorkspace.cpp:96,439-446`、`BoundWidgets.cpp:74`、`DeviceWindow.cpp:173-174`）、6 写死（`AsmStageBoard.cpp:116,193,288,546,584`）、8（`FlowCanvas.cpp`、`ToolFlowView.cpp`、`InteractWidgets.cpp`）。
- **调机态主网格**：`RunWindow.cpp:303-304` 外边距 0、间隔 4。各区块（工具流程 / 工具库 / 编辑器顶栏 / 工具面板）之间只隔 4px，加上面板对页面只有 1.11:1，区块边界几乎看不见，像一整块。建议区块间隔 8，每个区块有自己的面板底和 1px 边，再配一条 28px 的区块标题条（MERLIC 每个区都有标题条）。
- **拥挤**：顶栏一行（生产态约 17 个、调机态约 24 个控件）；`PreviewStrip.cpp:132-185` 图像标题行有 − + 适应 ◇ROI▾ 取样 调优 完成 取消共 8 个文字按钮，区域条 `:233-245` 又有 8 个；工具面板一行的参数页签多了靠横向滚动（`ToolWorkspace.cpp:289,516-528`）。
- **特别空**：判定块空闲态（大片面板中间两根白条）；设备窗口运动页在 harness 截图 `2026-10-14-q11b-device-motion.png` 里右边 80% 是空白，说明文字却挤在左下角（布局是对的，只是截图没套主题，**待核**）。
- **文字截断**：工具面板的省略宽度写死（`ToolWorkspace.cpp:642` 150、`:653` 140、`:693` 150、`:713` 130、`:763,793` 160、`:840,845` 150），是逻辑像素，150% 不会出问题；但英文界面或长名字会被截得早。名字签竖排、固定 26px 宽、文字转 90°（`ToolWorkspace.cpp:82,99-103`），中文竖排旋转 90° 后每个字都是横躺的，阅读别扭（MERLIC 的竖签同样旋转，算照搬，可以接受）。
- **单位**：数值页签把单位拼在值后面（`ToolWorkspace.cpp:743`「20.00px」），值和单位之间没有空格、也没有弱化颜色（截图 `u1b-editor-light.png`「385.000px」同样如此）。建议单位用 colorTextDim、前面空半格。

---

## 5. 字体

- **字族**：QSS 全局 `Microsoft YaHei UI`（`ThemeTokens.h:50`、`Theme.cpp:234-241`），自绘处多数也取 `t.strFontFamily`，这一点统一。例外：读数用 `Consolas, 'Courier New', monospace`（`ViewToolBar.cpp:61`、`StationTile.cpp:205`），但读数内容里有「底图」「灰度」（`ImagePyramid.cpp:231` readoutText），中文回落到系统别的字体；HALCON 叠加文字没设字体（全仓 grep 不到 `SetFont`）。
- **字号层级名存实亡（V1）**：令牌只有正文 10 / 标题 12 / 判定 72 三档；标题样式 `QLabel#title` 只有 5 个控件在用（`TopBar.cpp:27`、`EditorToolBar.cpp:65`、`NodeSetupBar.cpp:24`、`UiDesignerPage.cpp:172,184`）。其余地方想放大的，全是给 QWidget 调 `setFont`，这条路被 QSS 堵死了：
  - `运行画面/BoundWidgets.cpp:27`（28pt）、`:172`（14pt）
  - `系统页/FirstRunGuide.cpp:43`（16pt）
  - `标定页/CalibWizard.cpp:78`（+2）
  - `精度体检/PrecisionCheckPage.cpp:328`（×1.2）
  - `装配/AsmDashboard.cpp:278`（×1.8，「本节拍判定」大字）
  - `装配/AsmInspector.cpp:91`（×1.15）
  - `工具流程/ToolWorkspace.cpp:767,797`（×0.9）
  - 设计器控件的「字号」属性：`运行画面/ExposeWidgets.cpp:35-39`、`InteractWidgets.cpp:43`、`ViewWidgets.cpp:51,108,222`
  - 加粗能保留（QSS 没设 font-weight），所以截图里看到的是「同样大小的粗体」。
  - 不受影响的是 QPainter 自绘的：`VerdictBlock.cpp`、`ToolFlowView.cpp`、`DesignWidgets.cpp` 的标签、`UiDesignCanvas.cpp`、`ProfileChart.cpp`。所以判定块的 72pt 是对的，而旁边设计器里的数值面板却是 10pt，反差更明显。
  - **修复的副作用**：修好之后，原来被吞掉的字号会一下全部生效（比如工具面板页签名字变成 9pt），要全屏过一遍截图。
- **中英混排**：雅黑 UI 的拉丁字形可以；数字不是等宽，跳动的读数（节拍、件号）会左右抖——`VerdictBlock::compactSize` 已经按固定模板量宽规避了，底栏 chip 还没有。

---

## 6. 空状态、加载中、出错

- **空状态**：各写各的，40 多条，大体两种样子——左上角一行普通字（`ToolWorkspace.cpp:242`「在左边的工具流程里点一个工具…」、`CommPage.cpp:501`、`AlignWindow.cpp:478`、`AsmWizardPage.cpp:530`），或者居中灰字（`ToolWorkspace.cpp:332`「（图像）」、`SpcChart.cpp:44`「暂无数据」、`SpcPanel.cpp:194`、`AlarmPanel.cpp:100`）。没有图标，没有动作按钮。判定块空闲 / 无判定时画 72pt Black 字重的「--」（`VerdictBlock.cpp:47-53,145`），截图 `m8-t5-first-run-guide.png` 里显示成两根粗白条，像坏字形。
- **加载中**：只有 `setOverrideCursor(Qt::WaitCursor)`（`CalibWizard.cpp:426,450`、`FlowEditController.cpp:3730,3767`、`AsmMachinePanel.cpp:69`、`AsmWizardPage.cpp:1902`、`RunWindow.cpp:1090`），再加提示区一句「正在…」；`TemplatePage.cpp:201` 的 QProgressBar 没有 QSS（原生绿色进度条，V11）。
- **出错**：53 个 QMessageBox（运行画面 22、节点设置 17、编辑器 6、设备页 3、系统页 3、对位页 2）；行内出错提示至少分散在 5 处、各自染红：`EditorToolBar.cpp:390`、`NodeSetupWindow.cpp:2365`、`PropertyPanel.cpp:946-958`、`ToolFlowView.cpp:592`、`CommPage.cpp:877-879`（Bootstrap 横幅），另外 `LinkStatusStrip.cpp:198` 是 NG 红底横幅。颜色、位置、有没有图标都不一样。
- **改法**：
  - `EmptyState`：线性图标 48px（colorTextDim）、一句标题（11pt）、一行说明（9pt 次要色）、可选主按钮，居中。图像位、列表、图表三种场景共用。
  - `InlineBanner`：左侧 3px 色条加图标加一行字，三档令牌（Info = accent、Warn = warnText、Error = ngText，底色取同色 12% 透明）；设备页横幅、主从横幅、各窗口提示区统一用它。
  - 判定块空闲：「待机」或「—」改用 ≤ 28pt Regular 加次要色；或者干脆只显示「已停止」那行小字。

---

## 7. 图像视图与叠加图形

**现状（两个引擎、三套画法）**
- 结果图元：HalconView 用 `overlayColorName`（colorOk / colorNg / colorAccent），`SetLineWidth(2)` 物理像素，**没有衬边**（`HalconView.cpp:1604-1645`）；GlImageView 用同一套色、`QPen(color, 2.0)` 逻辑像素（`GlImageView.cpp:746-748`）。**同一帧换一个引擎，线宽差 1.5 倍**（150% 下）。
- 文字：HalconView 用 `WriteString`，缺省字体、无底（`:1637-1645`）；GlImageView 用 `drawLabel` 画 90% 黑圆角底，字色就是叠加色（`GlImageView.cpp:68-84`，`ViewGeometry.cpp:217-220`）→ NG 字 #A11F2B 压在 #151617 上只有 2.37:1。
- 编辑 / 预览图形：黑衬加 HALCON 亮色名 magenta / green / cyan / yellow（`HalconView.cpp:1475,1500,1525,1548`），取样预览是黑衬加令牌色（`:1215-1222`），选点是黑衬加洋红（`GlImageView.cpp:799-804`）。

**对比度（`contrast.py`）**

| 叠加色 | 压暗图 #101010 | 压中灰 #808080 | 压亮图 #D0D0D0 |
|---|---|---|---|
| OK 填充 #0F7A3A（现状） | 3.50 | **1.38** | 3.52 |
| NG 填充 #A11F2B（现状） | **2.49** | **1.94** | — |
| 亮绿 #00E676（建议） | 11.4 | 2.37 | — |
| 亮红 #FF3B3B（建议） | 5.38 | **1.12** | — |

中灰零件上任何单色都不够，所以**黑衬是必需的**（黑对中灰 5.3:1），亮色负责暗底。这正是 HALCON / MERLIC / VisionMaster 的惯用做法：亮饱和色加 1px 暗衬，或者亮色细线。

**截图佐证**：`docs/images/u1a-run-dark.png` 刹车盘上的绿色轮廓只能隐约看到；`docs/images/5b-spc.png` 六个穴的「N号穴」红字小到读不出来。

**改法**
1. ThemeTokens 加 `colorOverlayOk / Ng / Info / Edit / Warn`，两套主题同值（图像是灰度，和界面深浅无关），建议 #00E676 / #FF3B3B / #29B6F6 / #FFD600 / #FFB300。TestThemeContrast 增加「对 #101010 ≥ 4.5」「衬边后对 #808080 ≥ 3」两条。
2. 结果图元统一两遍画：先黑色 `w+2`，再本色 `w`；`w = qRound(2 * dpr)`（HALCON）/ 2.0（Qt 逻辑像素）。OK 线可以细一档、NG 粗一档（NG 要更显眼）。
3. HALCON 开窗后 `SetFont(QString("Microsoft YaHei UI-Normal-%1").arg(qRound(14 * dpr)))`（HALCON 字体串格式以本机 `query_font` 为准，**待核**）；文字改 `DispText(..., "image", row, col, color, "box", "true")`，带底框。
4. 编辑色（ROI、掩模）和结果色分开但成套：编辑用亮蓝 / 亮黄，结果用绿 / 红，选中用白色加粗，全部来自令牌。
5. 浅色主题的图像底 #DAE0E6 加图边描边（`Theme.cpp:93,99`）合理，保留。

---

## 8. 和 MERLIC / VisionMaster / 凌云光 VisionAssembly 相比，最影响「好不好看」的 5 个问题

1. **没有图标语言。** 三家都有成套的单色 / 双色工具图标和工具栏图标，顶栏和工具库一眼就能扫；我们是纯文字按钮加零散的 emoji 和几何符号（V6、V7）。这是观感差距最大的一项。
2. **区块没有「框」。** MERLIC 每个区有标题条和明确的面板底，VisionMaster 的停靠窗有清楚的边界；我们面板对页面只有 1.1:1、区块间距 4px、按钮和输入框长一个样，整屏像一张平板（V4、V10）。
3. **结果图形不清楚。** 三家的结果叠加都是亮绿 / 亮红、线宽稳定、文字带底框；我们用暗色填充色、HALCON 窗口里线更细、文字没有底，在灰零件上几乎看不见（V3）。
4. **字号没有层次，说明文字太多。** 成熟软件的标题、正文、辅助至少三档，说明收进 ⓘ；我们字号被 QSS 压成一档，页面上还常驻大段说明（V1、V13）。
5. **颜色语义不统一。** 三家「绿 = OK / 运行、红 = NG / 故障、黄 = 警示、蓝 = 选中」很严格；我们有 5 种绿、选中和超时同色、设备页另有一套 GitHub 色和浅粉横幅（V8、V9）。

---

## 需要实机截图才能确认的判断（请按 2560×1600、150%，暗色和亮色各一张）

1. **调机态检测工位（Q17 工具面板）**，选中一个有「未连」参数、有前序 / 后续卡片的工具，整屏截图，再把工具面板上沿放大到 200%——核 V5（QLabel 有没有画出深色底块）、V14（琥珀页签的字能不能读）、V6（emoji 基线）。
2. **生产态运行画面**，方案里同时有 OK 和 NG 结果、带文字叠加（比如穴位号），HALCON 引擎和 GL 引擎各一张——核 V3 的线宽、字号、对比度，以及两个引擎粗细不一致。
3. **操作员自定义画面**，含「数值」「按钮」「执行状态」「接管」四种控件，把字号属性改成 28——核 V1、V2、V8（修之前截一张留底，修之后再截一张对比）。
4. **设备窗口通讯页**，制造一条错误横幅加一条警告横幅（暗色主题）；**IO 页**的灯和输出按钮——核 V8 的浅粉 / 亮黄横幅。
5. **顶栏**，生产态和调机态各截全宽——核 V7 的控件数量和分组。
6. **首次启动向导、标定向导**的标题——核 V1。
7. **统计页签 SPC 图**，让 UCL / CL / LCL 靠得很近——核 V16 标签互压。
8. **模板制作页训练中**（进度条）、**系统设置**里的滑条 / 复选框 / 分组框——核 V11 原生控件。
9. **装配工位阶段板**（🔒、「＋ 挂卡槽」、卡片圆角）——核 V6、V10。
10. **多工位网格**的「改模板」按钮放大到 400%——核 18px 高度会不会切掉字的下沿。
11. **界面设计器控件库**的类别图标放大——核 V15 发糊。
12. **运行中切一次深浅主题**，看状态栏的存图 / 停用 chip、装配检查器、模板页有没有残留旧色——核 V18。

---

## 附：本次计算的对比度（WCAG）

| 对比度 | 色对 |
|---|---|
| 1.22 | 暗：边框 #2A3140 / 面板 #1C2230（输入框边界） |
| 1.11 | 暗：面板 #1C2230 / 页面 #151922 |
| 1.34 | 亮：边框 #D9DFE8 / 白面板 |
| 1.08 | 亮：白面板 / 页面 #F4F6FA |
| 2.50 | 暗：主色 #2B5FA8 / 面板（SPC 数据线、工具面板数据弧线） |
| 6.06 | 暗：强调色 #4DA3FF / 面板（建议改用它） |
| 1.29 | 暗：正文字 #D6DBE6 / 琥珀 #F2B84B（「未连」页签，字若透明） |
| 1.04 | 选中 #FFB84D / 警示 #F2B84B（几乎同色） |
| 2.37 | NG 填充色 / 90% 黑衬底（GL 叠加文字） |
| 13.17 | 浅粉横幅 #f8d7da / 暗页面（刺眼） |
| 6.89 | 暗：禁用字 #8FA4BF / 页面（禁用和正常说明一样亮） |
