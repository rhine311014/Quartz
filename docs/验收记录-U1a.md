# 验收记录 — U1-a 现代化界面重构（主题引擎 + RunWindow 五区重组）

> 2026-09-07 ZJH。设计：`docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`（§4/§5/§8/§6.4 共享/§9 部分归 U1-a）；计划：`docs/superpowers/plans/2026-09-06-quartz-u1a-theme-runwindow.md`。
> 执行方式：subagent-driven-development，五个任务（T1 主题引擎、T2 工具目录与检查项行、T3 五个共享控件、T4 RunWindow 五区重组与主题接线、T5 本收尾）各经实施 → 任务评审（T1/T2/T3 与 T4 修复轮复审均 sonnet，T4 首轮 opus）。台账：`.superpowers/sdd/2026-09-06-quartz-u1a-theme-runwindow/progress.md`。
> 与 S2-b 不同：本切片**未**安排跨任务的 opus 整链终审——T5（本文档）范围只是收尾文档整理，是否再派一轮整链终审由控制端在收到本任务报告后决定，本文档如实反映"逐任务评审已全部通过、尚无整链终审"这一现状，不虚构一个尚未发生的终审章节。

## 1. 结果一览

| 项 | 值 |
|---|---|
| 自动化用例 | **191 passed / 0 failed / 1 skipped**（真机用例默认跳过），**2555 项断言全过**，零警告（`/W4 /permissive- /utf-8`）。本文档撰写前由本任务（T5）实测重跑 `build/Debug/quartz_tests.exe` 复核，与 T4 修复轮 1（`c8697ea`）落盘时的数字逐位一致，过程中期间 `git status` 全程 clean，排除并行会话干扰。逐任务净增：基线 180+1 skip/2425 断言（`BASE 90d9b13`）→ T1 184+1/2489（+4 用例/+64 断言）→ T2 191+1/2555（+7 用例/+66 断言）→ T3/T4 均 191+1/2555 不变（界面控件类按 S1-b 裁定 4 沿用，无自动化用例，`QWidget` 无法在测试进程离屏构造） |
| 无头冒烟 | `build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` → 本任务实测：13 个工具插件 + 2 个相机插件全部加载，`tools:` 打印的 13 类与 `ToolCatalog` 静态表一致，`station 工位1 ... pass=20 notOk=0 aborted=0 timeouts=0`，`result=ok`，退出正常 |
| GUI 冒烟 | T4 修复轮 1 记录两次 12 秒冒烟（默认深色 / 注册表切浅色 `HKCU\Software\Quartz\Quartz\ui`→`theme`=`light`），`logs/quartz.log` 新增内容无 `[ERROR]`、`logs/crash/` 无新目录；本任务（T5）另跑一次 NG 方案 GUI 冒烟（约 15+ 秒运行，人工 `Stop-Process` 结束，非自然退出），同样未见 `logs/crash/` 新增目录（该目录本机自始至终不存在，即从未记录过一次崩溃） |
| 截图 | `docs/images/u1a-run-dark.png`、`docs/images/u1a-run-light.png`（T4 修复轮 1 入库，物理尺寸 2422×1406，150% DPI 感知截图：`SetProcessDPIAware`+`GetWindowRect`+`CopyFromScreen`）；本任务新增 `docs/images/u1a-run-ng-dark.png`（NG 帧演示，同一 DPI 感知手法，见 §4 第 4 条） |
| 本切片提交 | 见 §3 评审链各任务提交号；T5（本任务）提交号见文末 |

## 2. 控制端裁定（Ruling 1–7）

| # | 裁定 | 代价若错 |
|---|---|---|
| 1 | 模型：T1/T2 sonnet（完整用例与接口）、T3/T4 sonnet（界面，闸门＝零警告 + 全量绿 + 冒烟）、T5 sonnet；评审 sonnet；终审 opus | 成本 |
| 2 | 日期 2026-09-06，注释 `20260906 ZJH`；跨零点后 DEVLOG 新开 09-07 段 | 无 |
| 3 | 界面类无自动化用例（S1-b 裁定 4 沿用）；ROI 编辑与训练链从运行画面移除，**U1-b 编辑器必须恢复**（记入 U1-b 计划的 Global Constraints） | U1-b 漏则功能回退 |
| 4 | T2 实施与 T1 评审并行——T2 只消费 `ThemeTokens` 的六个节点色字段（计划定死），T1 若需修也只动 `Theme.cpp`；两个 `CMakeLists` 共享但 T1 已提交、T2 顺序编辑 | T1 修复若改令牌字段名需 T2 跟改 |
| 5 | T3 与 T2 评审并行（同 Ruling 4 理由：T3 只消费 T2 已提交的 `CheckItemRows`/`ToolCatalog` 接口） | 无 |
| 6 | `VerdictBlock` 的 OK/NG 底上大字固定白色（样稿如此；浅色主题 `colorText` 深字压彩底对比差），None/Idle 灰底用 `colorText`——并入 T4；T4 待 T3 评审结论后再派（避免与可能的 T3 修复轮撞车） | 多等 10 分钟 |
| 7 | T4 评审（opus）Needs fixes 后：修复轮 1 resume 原代理，做 I1–I4 + M1–M7 + M9（M8 defer）；截图改 DPI 感知模板；报告与 DEVLOG 更正此前"沙箱截屏限制"的误判 | 再一轮 |

## 3. 评审链与结论

| 任务 | 评审 | 结论 | 提交 / 用例基线 |
|---|---|---|---|
| T1 主题引擎（令牌表、QSS 生成、深浅切换与持久化） | sonnet | 通过（0 C / 0 I / 3 M：①`Theme.h` 未直接 include `<QString>`；②选中项文字对比色只在 `QTabBar::tab:selected` 处理，其余沿用 `colorText` 于主色底；③`TestTheme` 改 `QSettings` 作用域后未显式复原，当前唯一使用者暂无副作用） | `e876b0c`，184 + 1 skip，3 遍稳定，`pass=20` |
| T2 工具目录与检查项行生成（纯数据/纯函数） | sonnet | 通过（0 C / 0 I / 2 M：④`formatRange` 两边无限且有单位时返回裸「—」，无用例钉死这个分支；⑤「—」字面量两处重复未抽公共常量） | `6de399d`，191 + 1 skip，3 遍稳定，`pass=20` |
| T3 共享控件（`PropertyPanel` 抽取、`VerdictBlock`、`CheckItemTable`、`TopBar`、`StatusFooter`） | sonnet | 通过（0 C / 0 I / 3 M：⑥`TopBar` 三处 chip 缺 `Qt::PlainText` 守卫——已并入 T4 一并修复；⑦chip 创建样板代码 8 处重复，未抽公共构造函数（defer）；⑧`PropertyPanel` 多出 `station()`/`node()` 两个 getter，沿用自 `PropertyDrawer` 迁移遗留，评审判定可接受） | `5cf490b`，191 + 1 skip，`pass=20` |
| T4 RunWindow 五区重组、去浮层、主题接线 | 首轮 **opus**，修复轮 1 后复审 **sonnet** | 首轮 opus **Needs fixes**——I1 `HalconView` 按逻辑像素开 HALCON 窗口（S1-b 遗留，150% DPI 下只覆盖 2/3 面积，鼠标坐标换算同错）；I2 检查项表无列宽模式，五列被压到只显示三列；I3 冻结中切工位出现"图像/判定错配"；I4 入库截图是未做 DPI 感知的 1/1.5 裁剪需重截；M1 分割器无拉伸因子且初始尺寸超窗；M2 `RailBar::m_vecLastNodes` 跨工位残留；M3 死成员 `m_nTotal`；M4 底栏件号显示 0；M5 `overlayColorName` 共享静态缓冲区；M6/M7 运行态 chip 诚实性两处；M8 版本号信息丢失（defer）；M9 `TestGeoCalc` 注释引用的表达式实际不存在。修复轮 1：13 项（I1–I4 + M1–M7 + M9）全部修复，M8 按评审结论 defer；复审 sonnet **Approved**（零新问题，三处命名风险核过，截图像素采样与 `Theme.cpp` 令牌逐一相符） | `18decf4` + `c8697ea`（修复轮 1），191 + 1 skip，`pass=20` |
| T5 收尾（本任务） | 待控制端安排 | 纯文档任务：验收记录、README 一致性核对、HANDOFF 覆盖重写、DEVLOG 追记；未改动任何 `.cpp/.h/CMakeLists` | 见文末提交号 |

## 4. 人工验收清单

对照 09-06 样稿 A + 左栏。凡能从已入库的三张截图（`u1a-run-dark.png`/`u1a-run-light.png`/`u1a-run-ng-dark.png`）或本任务实测的无头/GUI 输出核实的条目标 ✅ 并附证据；需要人交互才能确认的条目标 ☐，操作步骤留给用户。

| # | 条目 | 状态 | 证据 / 操作步骤 |
|---|---|---|---|
| 1 | 顶栏五项 | ✅ | 三张截图顶栏均齐全五项展示：产品名「Quartz」、方案 chip「刹车盘示例」、工位 chip「工位1 · Continuous」、运行态 chip「●运行中」、相机 chip「相机 —」；对应 `TopBar.cpp` 的产品/方案/工位/运行态/相机链路五处展示位 |
| 2 | 左栏工位圆点 | ✅ | `u1a-run-dark.png`：「●工位1 84/84」绿点（全部 84 帧 OK，`RailBar.cpp::stationColor()` 在 `bLastOk=true` 时返回 `colorOk`）；`u1a-run-ng-dark.png`：同一工位圆点变红（`bLastOk=false`→`colorNg`），节点列表「卡尺」「判定」两个节点点同步转红、其余三个节点仍绿。像素统计佐证（`docs/images` 两图对比）：RailBar 区域绿色像素计数从全 OK 态 3223 降到 NG 态 2199（对应 2 个节点转红），红色像素从 113 升到 1183，两态的平均色号 `#117038`/`#8F242D` 与源码 `colorOk=#0F7A3A`/`colorNg=#A11F2B` 同色族 |
| 3 | 五列检查项 | ✅ | 三张截图表头均为「序号 / 检查项 / 实测 / 合格范围 / 判定」五列，`CheckItemTable.cpp` 固定表头，数据经 `CheckItemRows.cpp` 格式化 |
| 4 | NG 红底 | ✅ | `u1a-run-ng-dark.png`：判定块红底白字「NG」（件号 594 · 耗时 8 ms）；第 2 行「宽度」44.8047 px 超出改窄后的 8~20 px 范围，整行红底显示 NG（其余 3 行仍 OK 白底），左栏工位圆点与节点圆点同步转红。做法：复制 `recipes/default.json` 到 `.tmp_test/u1a-t5/ng.json`，把 Caliper 节点 `max` 从 50 改窄到 20（实测宽度约 25 px 必然超界），`quartz.exe --solution` 该临时方案启动 GUI 截图验证后已删除临时目录，`recipes/default.json` 本身未改动（`git status` 全程确认干净） |
| 5 | 缺值黄底 | ☐ | 本任务未实际造出缺值（NaN）帧——评估后判断需要让形状匹配彻底找不到目标以让下游节点整体跳空产生缺值，容易引入不可控的连锁失败，风险/收益不划算，未在本任务内尝试，如实标注未核实。操作步骤（留给用户）：临时把 `recipes/default.json`（或其副本）里形状匹配的 `minScore`/`scoreMin` 调到不可能达到的高值（如 0.999），或把 `refImage`/`modelRoi` 换成不含刹车盘特征的图，使形状匹配找不到目标，观察「找圆」「卡尺」两行是否显示「—」且黄底（`colorMissing`） |
| 6 | 统计 / 参数页签存在 | ✅ | 三张截图右栏统一显示「判定 \| 统计 \| 参数」三个页签，「判定」页签当前选中；与 `RunWindow.cpp` 的 `QTabWidget` 接线、`README.md` 描述一致 |
| 7 | 参数页签只读 | ☐ | 页签**存在性**已由截图确认（见第 6 条），但"编辑被拒绝"这一行为属交互确认，本任务未点击验证。非交互的源码依据：`PropertyPanel.cpp::commitFromEditor()` 开头 `if (m_bReadOnly) return`（唯一改方案入口的短路闸）；`rebuild()` 只读分支只建 `makeReadOnlyLabel()`，不建可编辑控件；`README.md` 记「运行画面右栏「参数」页签用只读模式」。操作步骤：点开「参数」页签，尝试点击/输入任意数值框或下拉框，应无法修改（控件呈只读态，无法输入或选择） |
| 8 | 判定块字号 ≥ 72 pt | ✅ | 源码 `src/09界面/主题/ThemeTokens.h:23`：`int nVerdictFontPt = 72;`（注释「判定块，架构 §10 下限」），`Theme.cpp` 的 `darkTokens()/lightTokens()` 均不覆盖该字段（两套主题共享同一 72 pt 缺省值）；`VerdictBlock.cpp:71` `painter.setFont(QFont(t.strFontFamily, t.nVerdictFontPt, QFont::Black))` 确认运行时确实用它构造 `QFont`。截图像素佐证（`u1a-run-dark.png`，物理 2422×1406，150% DPI）：「OK」字形边界框物理高 112 px，按 2422 物理 : 1600 逻辑 = 1.5138 折算逻辑约 74 px 字高，与 72 pt 无衬线字体的 cap-height 量级吻合（cap-height 反推法只能验证数量级，非逐点精确，故以源码常量为准，截图作旁证） |
| 9 | 深浅两套配色 | ✅ | `u1a-run-dark.png` 与 `u1a-run-light.png` 背景、chip、表格底色、判定块底色、主题按钮字形（☾ ↔ ☀）均整体反转；`u1a-run-ng-dark.png` 沿用同一套深色配色，三图两两一致 |
| 10 | 进程稳定 | ✅ | T4 修复轮 1 记录两次 12 秒 GUI 冒烟（默认深色 + 注册表切浅色），`logs/quartz.log` 新增内容无 `[ERROR]`、`logs/crash/` 无新目录；本任务（T5）另跑一次 NG 方案 GUI（约 15+ 秒运行，人工 `Stop-Process` 结束），同样未见 `logs/crash/` 新增目录 |
| 11 | 深浅切换即时生效 | ☐ | 需要人交互。操作步骤：启动 `build\Debug\quartz.exe --solution recipes\default.json`，点击顶栏右侧主题按钮（☾/☀），应**无需重启**立即看到全部背景/chip/表格/图像底色反转 |
| 12 | 重启记住 | ☐ | 需要人交互；**注册表键位已订正**（见 §6）。操作步骤：先执行 `reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d light /f` 写入浅色，再启动 `quartz.exe` 应直接以浅色主题打开；验毕执行 `reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d dark /f` 改回深色 |
| 13 | 冻结 | ☐ | 需要人交互。操作步骤：启动运行中方案，点击顶栏「冻结」按钮，图像与判定应停止刷新（画面定格在冻结瞬间）；再点一次「冻结」应解除并恢复刷新；冻结期间切换左栏工位，按 T4 修复 I3 的行为应先自动解冻再显示新工位内容，不应出现"A 工位图配 B 工位判定"的错配 |
| 14 | 启停 | ☐ | 需要人交互。操作步骤：点击顶栏「停止」，运行态 chip 应变「已停止」、判定块变灰「--」（Idle 态）；再点「启动」应恢复运行态 chip「运行中」并继续出帧 |

## 5. 遗留

**U1-a 各评审 defer 的小项**（编号沿台账原文，①–⑧ 见 §3，M8 见下）：
- **M8**（T4 opus 评审 defer）：版本号信息未上屏（应用/方案版本号未在界面任何位置展示），评审判定不阻塞本切片，defer。
- **①** `Theme.h` 未直接 include `<QString>`（IWYU，当前靠间接包含可编译，非阻塞）。
- **②** 选中项文字对比色只在 `QTabBar::tab:selected` 处理（白字于主色底），其余选中态场景仍沿用 `colorText`，未枚举全部对比场景。
- **③** `TestTheme` 改 `QSettings` 作用域（`setSettingsScope`）后测试运行时未显式复原/清理，当前该用例是唯一使用者，暂无副作用。
- **④** `formatRange` 两边都不限但带单位时返回裸「—」（不接单位），没有用例钉死这个分支。
- **⑤** 「—」字面量在 `CheckItemRows.cpp` 两处重复书写，未抽公共常量。
- **⑦** chip 创建样板代码在 `TopBar.cpp`/`StatusFooter.cpp` 等处 8 处重复，未抽公共构造函数（defer）。
- **⑧** `PropertyPanel` 多出 `station()`/`node()` 两个 getter，沿用自 `PropertyDrawer` 迁移时的遗留，评审判定可接受、不阻塞。

（⑥ TopBar 三处 chip 缺 `Qt::PlainText` 守卫已在 T4 修复轮 1 处理，M1–M7/M9 均已在同一轮修复，均不再列入遗留。）

**Ruling 3 —— ROI 编辑与训练链**：U1-a Task 4 把在图 ROI 编辑与训练链（`onRoiEditRequested/onRoiEdited/onRoiEditCancelled/unfreezeAfterRoi/trainCurrentNode` 等）整体从运行画面移除，迁往 U1-b 流程编辑器；`HalconView` 的 `beginRoiEdit/endRoiEdit/roiEdited/roiEditCancelled` 接口原样保留供 U1-b 复用，但 `RunWindow` 当前不再订阅。**U1-b 编辑器计划的 Global Constraints 必须包含"恢复 S1-b 的 ROI 编辑与训练链"**，否则功能相较 S1-b 回退。

**本任务（T5）新发现并已处理**：`src/09界面/README.md` 的 `主题/` 子目录说明只列了 `Theme.h/.cpp`、`ThemeTokens.h`，遗漏了同目录下 U1-a Task 2 新增的 `ToolCatalog.h/.cpp`（`grep` 确认改前 README 全文零处提及 `ToolCatalog`）——已做最小 Edit 补一句说明，见 §6。

**本任务（T5）未核实、留给用户**：见 §4 中全部标 ☐ 的 6 条（缺值黄底、参数页签只读的交互确认、深浅切换即时生效、重启记住、冻结、启停）。

**是否需要整链 opus 终审**：本切片目前只有逐任务评审（T1–T3 sonnet、T4 首轮 opus + 修复轮复审 sonnet），没有像 S2-b 那样对整条分支做一次跨任务 opus 终审。是否补一轮，由控制端在收到本任务报告后决定。

## 6. 环境备注

- **注册表键位订正**（必须使用此结论，原计划文档写法不生效）：`Theme.cpp:149` 用 `QSettings("Quartz","Quartz").setValue("ui/theme", ...)` 写入主题。Qt 在 Windows 原生注册表后端下，**值名里的 `/` 会被当成层级分隔符**，实际落点是 `HKCU\Software\Quartz\Quartz\ui` 子键下名为 `theme` 的值，**不是** `HKCU\Software\Quartz\Quartz` 键下一个字面量叫 `"ui/theme"` 的值。计划里原写的 `reg add HKCU\Software\Quartz\Quartz /v ui/theme /d light` **不生效**（写到应用程序从不读取的位置）；正确命令是 `reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d light /f`（浅色）/ `/d dark /f`（深色）。T4 修复轮 1 首次按错误命令截的"浅色"截图实际仍是深色，已发现即改用正确子键路径重截，两张入库截图深浅分别正确；本任务生成 NG 截图前同样按正确命令把该键显式设为 `dark`，任务结束时保持在 `dark`（与 `Theme::applyFromSettings()` 的非法/缺失兜底值一致），未额外改回或清除。
- **实测环境**：Windows 11 Pro 10.0.22631，主显示器 150% DPI 缩放；CMake preset `vs2026`、build preset `debug`；`quartz`/`quartz_ui`/`quartz_tests` 三个目标已在 T4 修复轮 1（`c8697ea` 落盘前）逐目标 `/t:Rebuild` 强制核对零警告零错误，本任务（T5）未改动任何源码，故未重复全量 rebuild，只重跑了既有的 `quartz_tests.exe` 与两条 headless/GUI 冒烟，数字与该次 rebuild 后的结果逐位一致。
- **并行会话纪律**：简报提示另一用户会话可能在同一 worktree 改动 `src/06检测工具/` 与 `src/tests/`。本任务执行期间多次 `git status` 复核（含最终提交前一次），除本任务自己产生的文件外均为 clean，未观察到该会话的改动落地；本任务提交只 `git add` 本任务实际新建/修改的具体路径。
- **NG 截图生成方法存档**（供以后复现）：`.tmp_test/u1a-t5/ng.json`＝`recipes/default.json` 的副本，仅把 `Caliper` 节点 `"max": 50` 改为 `"max": 20`；`quartz.exe --solution <绝对路径>\.tmp_test\u1a-t5\ng.json` 启动 GUI（相对路径资源如 `assets/工位1/形状匹配.shm` 按 `Paths::recipes()`＝`<exe目录>/recipes` 固定解析，与 `--solution` 传入的方案文件自身所在目录无关，故临时方案放在 `.tmp_test/` 下不影响模型缓存命中），等待约 12 秒后用 `SetProcessDPIAware`+`EnumWindows`（按已知 PID 匹配可见窗口，比按窗口标题字符串匹配更稳，规避了 Windows PowerShell 5.1 默认代码页读取 `.ps1` 文件里中文字面量可能被误读的问题）+`GetWindowRect`+`CopyFromScreen` 截图，验证后 `Stop-Process` 结束进程、删除 `.tmp_test/u1a-t5/` 整个目录。
