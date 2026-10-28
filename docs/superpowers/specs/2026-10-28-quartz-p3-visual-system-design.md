# P3 视觉体系——设计

> 2026-10-28 · 分支 `p3-visual-system`（工作树 `.claude/worktrees/p3-visual`，从 main `2c45e46d` 开）
> 出处：`docs/界面审核-2026-10-22.md` 第 4 节「P3 视觉体系」+ 原始报告 `docs/界面审核-2026-10-22/B-视觉.md`（下文 V 编号都指它）。
> 原型：`docs/prototypes/视觉体系/quartz-visual-system.html`（Artifact https://claude.ai/artifact/8GbPzQU873k6RB6PqVGZuh ）。

## 0. 用户拍板（10-28）

| 问 | 答 |
|---|---|
| 怎么走 | 先看原型挑一次，挑定后 P3-a … P3-z **连续做完、中间不停**，用户只终审 |
| 原型 | **A 蓝灰层次**（保留海军蓝色相；底色分层；区块带标题条） |
| 顶栏入口 | **图标加字** |
| 区块标题条 | **要**（28 px） |
| 图标集 | **Lucide**（ISC 许可），下载约 50 个 SVG 进 `resources/icons/`，附许可证 |
| 说明文字改悬停 | **全部做** |

两条底线照旧：一个功能最多两级窗口；改了就生效（不加「应用」按钮）。

## 1. 令牌（P3-a）

`ThemeTokens` 只**追加**字段（Theme.cpp 按字段名赋值，老规矩不插中间）。原有字段改值处在表里标「改」。

### 1.1 底色四层与边框

| 令牌 | 用途 | 深色 | 浅色 |
|---|---|---|---|
| `colorBg`（改） | 页面：窗口底、区块之间的缝 | `#0B0E13` | `#E8ECF1`（再深状态字压上去不到 4.5） |
| `colorPanel`（改） | 面板：区块、表格、列表、对话框 | `#1A212E` | `#FFFFFF` |
| `colorRaised`（新） | 凸起：按钮、表头、区块标题条、页签条 | `#262F40` | `#F1F4F8` |
| `colorSunken`（新） | 凹陷：输入框、下拉、数值框、勾选框底 | `#0E1219` | `#F8FAFC` |
| `colorBorder`（改） | 边框：区块、控件 | `#465267` | `#98A4B5` |
| `colorTextFaint`（新） | 禁用字、占位字（比次要字再暗一档，≈3:1） | `#5F6C81` | `#929EAF` |
| `colorText`（改） | 正文 | `#DDE3EE` | `#16202E` |
| `colorTextDim`（改） | 次要字 | `#97A6BC` | `#55657B` |
| `colorPrimary` | 主色实心（两套同值，不变） | `#2B5FA8` | `#2B5FA8` |
| `colorAccent` | 强调：焦点、选中描边、数据线（不变；浅色试过 #1F6FD1，画布端口深描边压它不到 3:1） | `#4DA3FF` | `#1F7FE0` |
| `colorNg`（改深色） | NG 填充 | `#B42332` | `#C62839`（不变） |

对比度门槛（TestThemeContrast 钉住）：边框对面板 ≥ 1.9（实算深 2.05、浅 2.53）；凸起对面板 ≥ 1.15（深）；正文对面板 ≥ 7；次要字对面板 ≥ 4.5；禁用字对面板 2.5–3.5（看得见、又分得出禁用）；白字压主色 / OK / NG 填充 ≥ 4.5。

新增 `colorRowAlt`（隔行底色：深 `#161C28`、浅 `#F5F7FA`；原来借页面色，页面加深后条纹太重）。`colorImageBg`、`colorCanvasBg` 等图像 / 画布令牌不动（10-04 用户定的「浅色要变浅」照旧）。

### 1.2 信号色、横幅、叠加、编辑

| 令牌 | 用途 | 值 |
|---|---|---|
| `colorBannerInfoBg` / `colorBannerWarnBg` / `colorBannerErrorBg`（新） | 横幅三档的淡底（同色约 12% 叠在面板上算出的实色） | 深：`#21334B` / `#383632` / `#3A2B37`；浅：`#E0EDFB` / `#EFE9DB` / `#F7E1E3` |
| 横幅色条与图标 | 直接用 `colorAccent` / `colorWarnText` / `colorNgText` | — |
| `colorOverlayOk` / `Ng` / `Info` / `Warn`（新，两套同值） | 图像上的结果图元 | `#00E676` / `#FF3B3B` / `#29B6F6` / `#FFB300` |
| `colorOverlayEdit`（新，两套同值） | ROI、掩模、示教这类正在编辑的图形 | `#29B6F6`（亮蓝）；选中控制点白色 |
| `colorOverlayHalo`（新，两套同值） | 叠加图元的衬边 | `#000000` |

设备页的 GitHub / Bootstrap 色、`UiCatalog` 的 MERLIC 缺省色、主题文件里写死的 `#d9534f / #d29922` 一律改引上面的令牌（V8）。

### 1.3 刻度

| 令牌 | 值 |
|---|---|
| `nRadiusSm / nRadiusPx / nRadiusLg` | 4 / 6 / 10 |
| `nSpace1..5` | 4 / 8 / 12 / 16 / 24 |
| `nRegionGapPx` | 8（调机态与生产画面区块之间） |
| `nRegionHeaderPx` | 28（区块标题条高） |
| 字号 `nCaptionPt / nFontPt / nSubtitlePt / nTitleFontPt / nBigNumberPt` | 9 / 10 / 11（粗） / 14 / 28 |

帮手：`ui::margins(n)`、`ui::applyFontRole(QWidget*, FontRole)`（Caption / Body / Subtitle / Title / BigNumber）。

### 1.4 样式表基底（V5）

- `QWidget { background-color }` 只留给窗口级：`QMainWindow, QDialog, QStackedWidget > QWidget` 这类；`QLabel, QCheckBox, QRadioButton, QToolButton, QGroupBox` 一律透明底。原来靠「全局涂页面色」显形的容器改成显式面板（`#panel` 对象名或区块组件）。
- 按钮凸起底（`colorRaised`）、输入框凹陷底（`colorSunken`）。
- 新增按钮语气 `ButtonTone::Danger`（红描边红字，悬停红底白字）、`ButtonTone::Go`（OK 绿实心白字，产线启动）、`ButtonTone::Stop`（NG 红实心白字，产线停止）。
- 页签：选中改「下沿 2 px 强调色 + 粗字」（原型 A），不再整块主色实心。

## 2. 图标（P3-b）

- `resources/icons/*.svg`（Lucide 原样，`stroke="currentColor"`）+ `resources/icons/LICENSE`（ISC 全文与出处版本）+ `icons.qrc`；链接 `Qt6::Svg`，部署补 `Qt6Svg.dll` 与 `imageformats/qsvg.dll`（POST_BUILD 拷贝，照 HttpServer 的写法）。
- `ui::icon(name, QColor, int sizePx = 16)`：读 SVG 文本 → 把 `currentColor` 换成颜色 → `QSvgRenderer` 按 `devicePixelRatio` 渲染 → 按（名字, 色, 尺寸, dpr）缓存；`Theme::changed` 清缓存。`ui::iconButton(...)` 给按钮配图标（正常 / 禁用两态的 `QIcon`）。
- 名字表集中在 `IconNames.h`（常量），不在业务代码里写字符串。
- 工具库每个**类别**一个图标（采集 camera、预处理 / 图像 image、匹配 scan-search、定位 locate、测量 ruler、识别 scan-text、判定 scale、运算 calculator、通讯 radio-tower、AI sparkles、其它 shapes），类别色照旧。
- 源码扫描规则（TestSourceRules）：界面代码的字符串字面量里不许再出现 emoji 和当图标用的符号（🖼📁📄🔍🔒⚡◇◎△□○●◆▸▶◀★⚠✓✕×↳↶↷☾☀＋ 等，表放在用例里），例外逐条登记理由。
- 高分屏糊图三处（V15）改走 `ui::icon` 或按 dpr 建图。

## 3. 顶栏（P3-c，V7）

左 → 右三组，组间 1 px 竖分隔：

1. **方案与模式**：Quartz、版本 chip、方案 ▾（限宽省略）、配方 ▾、配方管理（只图标）、生产 | 调机（分段）、撤销 / 重做（只图标，调机态）。
2. **产线控制**：启动（绿实心）/ 停止（红实心）、单次、运行状态 chip ▾。
3. 伸缩空白 → 报警徽标 → **入口**：生产态「模板设置」；调机态六个页面入口做成一组分段按钮（工作台 / 模板制作 / 设备 / 对位 / 标定 / 界面，图标加字，当前页高亮）→ 用户 chip → 注销 / 系统设置 / 主题 / 退出（只图标，悬停出名字）。
- 「文件回放（不开相机）」这类相机来源状态、SPC 提示从顶栏挪到状态栏最左。
- 所有只图标按钮带 tooltip 与无障碍名（`setAccessibleName`），界面用例按对象名找控件，不按文字找。
- 编辑器工具条、节点设置条同一套写法。

## 4. 原生控件补主题（P3-d，V11）

- 一个 `QProxyStyle`（`QuartzStyle`）画：勾选框 / 单选框指示器、树的展开箭头、下拉与数值框箭头——按令牌色、按 dpr 自绘，不用图片文件。样式表不写这些子控件的规则（写了会接管、绕过代理样式）。
- 样式表补：`QSlider`（细槽 + 强调色已走段 + 圆把手）、`QProgressBar`（凹陷槽 + 强调色块）、`QGroupBox`（面板描边 + 标题嵌在线上）、`QPlainTextEdit / QTextEdit`（凹陷底）、`QSpinBox` 上下钮。
- 通讯页按校验级别给勾选框描边的那两条 `::indicator` 规则照旧（Q15b 用例钉着，归样式表画）；其余勾选框归代理样式。
- 代理样式在 `Theme::apply` 里设样式表之前装一次（装样式会重置调色板）；滚动区视口与内容页在样式表里设透明（评审 P3-a 重要 2：基底不画底后它们按调色板填页面色，在面板里成深坑）。

## 5. 状态色全量、横幅、危险按钮（P3-e，V8 V9 V14 V18）

- `InlineBanner`（Info / Warn / Error：左 3 px 色条 + 图标 + 一行字 + 可选动作按钮；淡底取横幅令牌）。替换通讯页三档横幅、主从横幅、各窗口提示区里自己染红的出错行。
- 约 20 个删除 / 清空 / 停止 / 退出类按钮上 `ButtonTone::Danger`。
- 检查项表：判定列画胶囊（OK 绿、NG 红、缺值琥珀），行底淡色改成首格左侧 3 px 色条（原型 A）。
- 工具面板「未连」页签：琥珀整块填充 → 2 px 琥珀描边（V14）。
- 行内样式表烘了令牌色却没订阅 `Theme::changed` 的 8 个文件，改走一个 `ThemedStyle` 帮手（登记一个按令牌生成样式表的函数，切主题时重设）。

## 6. 叠加图形（P3-f，V3 V16 V17）

- 结果图元两遍画：先 `colorOverlayHalo` 宽 `w+2`，再本色宽 `w`；`w` = 2 逻辑 px（HALCON 窗口乘 `devicePixelRatio`），NG 粗一档。
- 叠加文字：HALCON `SetFont`（雅黑，字号乘 dpr）+ 带底框（`DispText` 的 box）；GL 视图底框 78% 黑。两个引擎同粗同色。
- 编辑图形（ROI、掩模、取样预览、选点）统一 `colorOverlayEdit`，不再借 HALCON 的 magenta / green / cyan / yellow。
- SPC：数据线 `colorAccent` 1.5–2 px，UCL / CL / LCL 标签挪到右端并避让。读数字体 `Consolas, 'Microsoft YaHei UI'`。

## 7. 空状态与判定块空闲（P3-g，V12）

- `EmptyState`（48 px 线性图标 + 一句标题 11pt + 一行说明 9pt 次要色 + 可选主按钮，居中）。图像位、列表、图表三种场景共用；40 多处各写各的空提示改用它。
- 判定块空闲：72pt 的「--」改成 28pt 常规字重「待机」+ 一行「启动后显示本件判定」（原型控件清单）。
- 加载中保持忙光标 + 提示，不新加转圈。

## 8. 说明改悬停（P3-h，V13）

- `InfoTip`：14 px 的 ⓘ 图标，悬停 / 点按出说明（tooltip，最宽 320 px，自动换行）；字段名旁、区块标题条右侧、页签上都能挂。
- 约 150 个常驻的折行说明标签：短的（一句话、是操作必需的下一步提示）留在界面上；解释原理、注意事项、长段落的收进 ⓘ。逐页过：设备、装配、运行画面、对位、节点设置、系统设置、精度体检、标定、模板制作、工具面板。
- 译文：挪进 tooltip 的字串原样 `tr()`，i18n 脚本照常抽取。

## 9. 区块标题条与间距（P3-i，V10）

- `RegionHeader`（28 px，凸起底 + 下边线 + 图标 + 粗字 + 右侧可挂按钮 / ⓘ）。调机态：工位列表、工具流程（已有页签条的不加）、工具库、工具面板、右栏；生产画面：工位、节点、检查项、右栏页签、图像区（标题条兼图像抬头）。操作员自定义画面里的面板跟随（布局里每个面板一个标题条，可在设计器里关掉）。
- 区块之间 `nRegionGapPx`（8），页面底露出来当缝。
- 深色图像区底 `#0B0D12` 与页面 `#0B0E13` 几乎同色（评审 P3-a 重要 3）：图像视图一律装在带 1 px 边框的区块里，边界靠边框，不靠底色差。
- 边距 / 间隔 / 圆角字面量（约 270 处）收口成 `nSpace*` / `nRadius*`，逐目录做。

## 10. 不做

- 不改布局结构与交互（窗口层级是 P2 的事，P3 只管观感）。
- 不换字体族（雅黑 UI 照旧）。
- 不做动画、不做加载转圈。
- 不改图像 / 画布底色（10-04 已定）。

## 11. 验收

- 每段：全目标构建 0 警告；全量两遍；i18n 未译 0、漏包 0；节点健康 PASS；对比度与源码扫描用例；变异复核；评审一轮。
- 收尾（P3-z）：150% 缩放、深浅两套各截一遍实机全屏（生产、调机工具面板、设备通讯、对位、系统设置、模板制作、界面设计器），与原型对照；截图要关沙箱，要么用户放开权限，要么用户自己跑 `scripts/shot_setup.ps1`。
