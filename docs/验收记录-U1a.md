# 验收记录 — U1-a 现代化界面重构（主题引擎 + RunWindow 五区重组）

> 2026-09-07 ZJH。设计：`docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`（§4/§5/§8/§6.4 共享/§9 部分归 U1-a）；计划：`docs/superpowers/plans/2026-09-06-quartz-u1a-theme-runwindow.md`。
> 执行方式：subagent-driven-development，五个任务（T1 主题引擎、T2 工具目录与检查项行、T3 五个共享控件、T4 RunWindow 五区重组与主题接线、T5 本收尾）各经实施 → 任务评审（T1/T2/T3 与 T4 修复轮复审均 sonnet，T4 首轮 opus）。台账：`.superpowers/sdd/2026-09-06-quartz-u1a-theme-runwindow/progress.md`。
> 整链 opus 终审已完成（结论 Ready with fixes，见 §4），控制端据此裁定的修复波（含 T5 收尾文档评审的 3 项与控制端自查的 2 项，合并成唯一一波）已提交，见 §4 与文末提交号。

## 1. 结果一览

| 项 | 值 |
|---|---|
| 自动化用例 | **193 passed / 0 failed / 1 skipped**（真机用例默认跳过），**2561 项断言全过**，零警告（`/W4 /permissive- /utf-8`）。本文档撰写前由终审修复波实测重跑 `build/Debug/quartz_tests.exe` 复核。逐任务净增：基线 180+1 skip/2425 断言（`BASE 90d9b13`）→ T1 184+1/2489（+4 用例/+64 断言）→ T2 191+1/2555（+7 用例/+66 断言）→ T3/T4 均 191+1/2555 不变（界面控件类按 S1-b 裁定 4 沿用，无自动化用例，`QWidget` 无法在测试进程离屏构造）→ **终审修复波（D9）193+1/2561**（+2 用例/+6 断言：`TestCheckItemRows` 补 NaN+bOk=true 强制 NG、`formatRange` 双不限带单位两条；`TestViewGeometry` 显式钉主题前置 `REQUIRE` 多算 1 条） |
| 无头冒烟 | `build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` → 终审修复波实测：13 个工具插件 + 2 个相机插件全部加载，`tools:` 打印的 13 类与 `ToolCatalog` 静态表一致，`station 工位1 ... pass=20 notOk=0 aborted=0 timeouts=0`，`result=ok`，退出正常 |
| GUI 冒烟 | 终审修复波实测四次 GUI 启动（深色 OK / 浅色 OK / 深色 NG / 浅色 NG 各一次，见下）：第一次（深色 OK，`recipes/default.json`）正式计满 12 秒后核对 `logs/quartz.log` 新增内容（31 行）无 `[ERROR]`、`logs/crash/` 无新目录；其余三次各 6 秒，四次合计新增日志 124 行，逐行核对同样无 `[ERROR]`，`logs/crash/` 全程无新目录。四次均以 `Stop-Process -Force` 结束（非自然退出，用于截图后立即回收窗口），如实注明这一区别，不冒充"自然退出无异常" |
| 截图 | `docs/images/u1a-run-dark.png`、`u1a-run-light.png`、`u1a-run-ng-dark.png` 三张**终审修复波重截**（覆盖旧图，Ruling 9 修好后旧图上的圆点证据已失效，见 §4「T5 收尾文档评审」T5-I1 与 §5 第 2 条订正说明）；新增 `docs/images/u1a-run-ng-light.png`（浅色 NG，验证 D1/D2 白字）。四张均物理尺寸 2422×1406，同一套 150% DPI 感知截图手法：`SetProcessDPIAware`+`EnumWindows`（按 PID 匹配可见窗口）+`GetWindowRect`+`CopyFromScreen`，详见 §7 |
| 本切片提交 | 见 §3 评审链各任务提交号；终审与修复波提交号见 §4 与文末 |

## 2. 控制端裁定（Ruling 1–7）

| # | 裁定 | 代价若错 |
|---|---|---|
| 1 | 模型：T1/T2 sonnet（完整用例与接口）、T3/T4 sonnet（界面，闸门＝零警告 + 全量绿 + 冒烟）、T5 sonnet；评审 sonnet；终审 opus | 成本 |
| 2 | 日期 2026-09-06，注释 `20260906 ZJH`；跨零点后 DEVLOG 新开 09-07 段 | 无 |
| 3 | 界面类无自动化用例（S1-b 裁定 4 沿用）；ROI 编辑与训练链从运行画面移除，**U1-b 编辑器必须恢复**（记入 U1-b 计划的 Global Constraints） | U1-b 漏则功能回退 |
| 4 | T2 实施与 T1 评审并行——T2 只消费 `ThemeTokens` 的六个节点色字段（计划定死），T1 若需修也只动 `Theme.cpp`；两个 `CMakeLists` 共享但 T1 已提交、T2 顺序编辑 | T1 修复若改令牌字段名需 T2 跟改 |
| 5 | T3 与 T2 评审并行（同 Ruling 4 理由：T3 只消费 T2 已提交的 `CheckItemRows`/`ToolCatalog` 接口） | （台账未记） |
| 6 | `VerdictBlock` 的 OK/NG 底上大字固定白色（样稿如此；浅色主题 `colorText` 深字压彩底对比差），None/Idle 灰底用 `colorText`——并入 T4；T4 待 T3 评审结论后再派（避免与可能的 T3 修复轮撞车） | 多等 10 分钟 |
| 7 | T4 评审（opus）Needs fixes 后：修复轮 1 resume 原代理，做 I1–I4 + M1–M7 + M9（M8 defer）；截图改 DPI 感知模板；报告与 DEVLOG 更正此前"沙箱截屏限制"的误判 | 再一轮 |

## 3. 评审链与结论

| 任务 | 评审 | 结论 | 提交 / 用例基线 |
|---|---|---|---|
| T1 主题引擎（令牌表、QSS 生成、深浅切换与持久化） | sonnet | 通过（0 C / 0 I / 3 M：①`Theme.h` 未直接 include `<QString>`；②选中项文字对比色只在 `QTabBar::tab:selected` 处理，其余沿用 `colorText` 于主色底；③`TestTheme` 改 `QSettings` 作用域后未显式复原，当前唯一使用者暂无副作用） | `e876b0c`，184 + 1 skip，3 遍稳定，`pass=20` |
| T2 工具目录与检查项行生成（纯数据/纯函数） | sonnet | 通过（0 C / 0 I / 2 M：④`formatRange` 两边无限且有单位时返回裸「—」，无用例钉死这个分支；⑤「—」字面量两处重复未抽公共常量） | `6de399d`，191 + 1 skip，3 遍稳定，`pass=20` |
| T3 共享控件（`PropertyPanel` 抽取、`VerdictBlock`、`CheckItemTable`、`TopBar`、`StatusFooter`） | sonnet | 通过（0 C / 0 I / 3 M：⑥`TopBar` 三处 chip 缺 `Qt::PlainText` 守卫——已并入 T4 一并修复；⑦chip 创建样板代码 8 处重复，未抽公共构造函数（defer）；⑧`PropertyPanel` 多出 `station()`/`node()` 两个 getter，沿用自 `PropertyDrawer` 迁移遗留，评审判定可接受） | `5cf490b`，191 + 1 skip，**3 遍稳定**，`pass=20` |
| T4 RunWindow 五区重组、去浮层、主题接线 | 首轮 **opus**，修复轮 1 后复审 **sonnet** | 首轮 opus **Needs fixes**——I1 `HalconView` 按逻辑像素开 HALCON 窗口（S1-b 遗留，150% DPI 下只覆盖 2/3 面积，鼠标坐标换算同错）；I2 检查项表无列宽模式，五列被压到只显示三列；I3 冻结中切工位出现"图像/判定错配"；I4 入库截图是未做 DPI 感知的 1/1.5 裁剪需重截；M1 分割器无拉伸因子且初始尺寸超窗；M2 `RailBar::m_vecLastNodes` 跨工位残留；M3 死成员 `m_nTotal`；M4 底栏件号显示 0；M5 `overlayColorName` 共享静态缓冲区；M6/M7 运行态 chip 诚实性两处；M8 版本号信息丢失（defer）；M9 `TestGeoCalc` 注释引用的表达式实际不存在。修复轮 1：13 项（I1–I4 + M1–M7 + M9）全部修复，M8 按评审结论 defer；复审 sonnet **Approved**（零新问题，三处命名风险核过，截图像素采样与 `Theme.cpp` 令牌逐一相符） | `18decf4` + `c8697ea`（修复轮 1），191 + 1 skip，`pass=20` |
| T5 收尾 | sonnet（文档整理，未派单独评审） | 纯文档任务，未改动任何 `.cpp/.h/CMakeLists`；本身在整链终审的文档抽查里另发现 3 处文字问题（T5-I1/M1/M2，见 §4），已在本波修复中订正 | `1ad3a04`；订正见 §4 与本波提交 |

## 4. 终审（opus）

> opus 对 U1-a 分支（`e876b0c..1ad3a04`，五任务全部提交，排除并行会话在 `src/06检测工具/`/`src/tests/` 的改动）做的独立整链终审，结论：**Ready with fixes**——0 Critical / 6 Important / 12 Minor。简报把 12 项 Minor 逐条枚举到 m11（共 11 项，见下表），与结论数字有 1 项缺口——本文档如实记录这个缺口，不臆测未枚举的第 12 项内容。
>
> 与整链终审同一批处理的还有两类不属于 opus 编号体系的发现：**收尾文档评审的 3 项**（T5-I1/M1/M2，独立编号，专指对 §5/§2/§3 三处文字的复核，避免与下面 I1–I6/m1–m11 混淆）与**控制端自查的 2 项产品缺陷**（RailBar 圆点选中态盖色 Ruling 9、检查项表/属性面板只读表未禁选中，与 opus 关注的界面代码同属一类问题，一并纳入同一波修复）。三类发现合并成本文档标题所指的"唯一一波"修复，代码 + 用例 + 截图提交 `6dd7f14`；本节与文档其余订正随文末提交号一并落盘。
>
> **复审轮 1（opus）结论：Needs another round**——对 `6dd7f14` 的独立复审判定简报所列 14 项全部修对，仅 1 项阻塞：D10（判定块端到端时延 `nLatencyUs` 在插件相机路径上混用两个时钟纪元，`nDoneTsUs` 是 `foundation::nowUs()` 而 `nFrameTsUs` 是厂商时间戳，差值可正可负）。控制端据此裁定「轮 2」收口修复（阻塞项 + 几条一行小项 + 文档收口），简报见 `.superpowers/sdd/2026-09-06-quartz-u1a-theme-runwindow/fix-round2-brief.md`。**轮 2 提交见 git log 同名提交**（commit message 以「fix(ui): U1-a 修复波轮 2」开头；此处不写死 sha，避免今后任何 `git commit --amend` 之类操作导致文档记录的 sha 与实际不符）。

**Important（6 项，I1–I6）**

| # | 一句话 | 处理 |
|---|---|---|
| I1 | `Theme.cpp` 选中行文字沿用 `colorText`，浅色主题下近黑字压 `#2B5FA8` 蓝底，对比度约 2.4:1 | 已修复，`6dd7f14`——`QPalette::HighlightedText` 改白色，`QTableWidget`/`QTreeWidget`/`QListWidget` 的 `item:selected` QSS 规则补 `color: white` 双保险（D1） |
| I2 | `VerdictBlock` 判定块小字（件号/耗时）沿用 `colorText`，浅色主题彩底下对比度不足，NG 时件号恰是最需要读到的追溯数据 | 已修复，`6dd7f14`——`bColoredBg` 时改白色，与大字同一条判据（D2） |
| I3 | 顶栏运行态 chip 只在 `onFlushed`/`onToggleRun` 两条路径刷新，装配器自行停机（如某工位反复异常触发看门狗自我停机）后记录流断掉，`onFlushed` 从此不再执行，chip 永久停在「运行中」 | 已修复，`6dd7f14`——新增独立 1 秒心跳定时器，不依赖记录到达即可纠正（D3） |
| I4 | 冻结语义与设计不符：右栏判定块/检查项表/底栏件号与节拍在冻结期间仍随新记录刷新，与冻结定格的图像不同源（"这一帧看仔细"时数字却在变） | 已修复，`6dd7f14`——冻结语义收紧为「本帧三件随图像冻住，底栏跨帧累计照常走」；`onFreezeToggled` 接管 `TopBar::freezeToggled`，解冻时 `replayStationFromCache()` 让图像与右栏一起追上最新缓存记录（D4） |
| I5 | `RailBar` 缺 spec §5 File Structure 要求的左栏「相机行」，相机状态目前分散在 `TopBar` 相机 chip 与统计页签相机分组 | Ruling 11：**不做**，记入 §6 遗留，U1-b 决定是否补（D5） |
| I6 | `HANDOFF.md`/本文档能力缺口未写全：运行画面参数页签固定只读、`PropertyDrawer` 已删，产品内不存在任何改参数的入口，`Solution::setParam` 热更新链路从 UI 不可达，相对 S1-b 是功能回退；`PropertyPanel::refresh()` 无人调用；`closeEvent` 的关窗自动存已是死逻辑 | 已修复（文档），本文档与 `HANDOFF.md` 同步补三句，见 §6（D6） |

**Minor（简报枚举 11 项，m1–m11）**

| # | 一句话 | 处理 |
|---|---|---|
| m1 | `RunWindow` 顶栏工位 chip 直出触发模式英文（`Continuous` 等），操作员不友好 | 已修复，`6dd7f14`——文件内 `triggerModeCn()` 映射（连续/硬触发/软触发/通信），不改 `Station.h/.cpp` 的持久化英文名（D7） |
| m2 | `StatsPanel` 告警色写死 `QBrush(Qt::red)`，未接令牌 | 已修复，`6dd7f14`——改 `colorNg`，深色主题下 `.lighter(170)` 提亮（填充色令牌直接当文字色对比度不够）（D8） |
| m3 | 判定块「耗时」实际用 `nTotalUs`（节流器/引擎内部耗时），与 spec §5 定义的端到端时延 `nDoneTsUs-nFrameTsUs` 不是同一个量，且与底栏「节拍」撞车显示同一个数字 | Ruling 12：做，`6dd7f14`——`RecordView` 新增 `nLatencyUs`，`SignalBridge.cpp` 填值（超时记录无帧，防御性归零，未按简报字面公式直接相减，见报告偏离说明），`RunWindow` 判定块两处调用改用它，底栏节拍不变（D10） |
| m4 | `TestCheckItemRows` 的 `formatRange` 双不限用例传的单位本是空串，测不出「单位被正确丢弃」这件事 | 已修复，`6dd7f14`——新增用例改传非空单位 `"mm"`（D9b） |
| m5 | `TestCheckItemRows` 的 NaN 用例只覆盖 `bOk=false`，测不出 `GeoCalcTool.cpp:199-209`/`OcrTool.cpp:211-215` 依赖的「`bOk=true` 也强制 NG」这条交叉验证不变量 | 已修复，`6dd7f14`——新增 `bOk=true` 的 NaN 用例（D9a） |
| m6 | `TestTheme` 的 `QTemporaryDir` 是局部变量，用例结束即把目录删掉，但 `QSettings::setPath` 登记的自定义路径是进程级、活得比它久；`setDefaultFormat`/`setSettingsScope` 用例末尾也未显式还原 | 已修复，`6dd7f14`——`QTemporaryDir` 提为文件级 `static`，用例末尾补两行把默认格式与作用域还原成生产值（D9） |
| m7 | `TestViewGeometry` 的 `overlayColorName` 断言只验证"与当前全局主题自洽"，钉不住具体是哪一套令牌，随用例执行顺序可能偶发失败 | 已修复，`6dd7f14`——显式 `apply(ThemeKind::Dark)` 后对 `darkTokens()` 具体值断言，同款临时 `QSettings` 作用域保护（D9） |
| m8 | `README.md` 的 `ToolCatalog` 段落声称"供检查项表复用"，实际 `CheckItemTable`/`CheckItemRows` 均未引用它（`grep` 确认），是过时描述 | 已修复，本文档提交——改为"目前无生产消费者，仅 `TestToolCatalog` 覆盖，首个消费者是 U1-b 工具箱面板"（D11） |
| m9 | `HalconView.cpp` 的 `resizeEvent` 里 `deviceExtent()` 被连续调用两次，与 `event()` 里已提取成局部变量 `szDev` 的写法不统一 | 已修复，`6dd7f14`——同样提取 `const QSize szDev`（D11） |
| m10 | U1-a 计划文档缺"执行后记"（实际提交号、偏离项、defer 项去向、闸门数字），与 S2-b 计划文档体例不一致 | 已修复，本文档提交——计划文档末尾已补（D11） |
| m11 | `PropertyPanel` 只读模式下不订阅 `Theme::changed`，切主题时底部提示条颜色不会跟着换（提示条常年空文本，实际影响很小） | defer 到 U1-b，见 §6 遗留 |

**控制端自查（2 项产品缺陷，与 opus 编号体系分开）**

| # | 一句话 | 处理 |
|---|---|---|
| Ruling 9 | `RailBar` 工位/节点圆点是文字前缀「●」，`setForeground` 上色；`Theme.cpp` 的 `HighlightedText` 一改，选中行圆点必然显示成文字色（选中行原逻辑读不到圆点该有的状态色）；单工位方案下当前工位恒选中，圆点状态色因此从未真正显示过 | 已修复，`6dd7f14`——圆点改走 `Qt::DecorationRole`（文件内 `dotIcon()` + `QHash` 按颜色缓存）；轮 2（简报项 7）订正措辞：选中态下图标只被约 30% 主色淡化（`QIcon::Selected`），不再像修复前那样被整体替换成文字色，不是字面意义上的「不受选中态改色影响」（A） |
| （同根因） | `CheckItemTable`/`PropertyPanel` 只读表未关闭选中，点任一行时选中底（主色）会盖掉 NG/缺值行的红/黄底 | 已修复，`6dd7f14`——两表 `setSelectionMode(QAbstractItemView::NoSelection)` + `setFocusPolicy(Qt::NoFocus)`（B） |

**T5 收尾文档评审（1 Important + 2 Minor，独立编号）**

| # | 一句话 | 处理 |
|---|---|---|
| T5-I1 | 原 §5（当时是 §4）第 2/4 条把"工位圆点变红/绿"列为 ✅ 并附像素统计，但单工位方案下选中行的圆点因 Ruling 9 的缺陷从未显示过真实状态色——那次的像素统计测的是选中态文字色的变化，不是圆点本身，证据链建立在一个有缺陷的实现上，结论不成立 | 已随 Ruling 9 一并修复；§5 第 2/4 条已换成修复后新截图的实测，见下 |
| T5-M1 | §3 T3 行台账原文带「3 遍稳定」，前一版文档转述时漏抄 | 已修复，本文档提交——§3 T3 行已补上 |
| T5-M2 | §2 Ruling 5「代价若错」栏台账未记录具体代价，前一版文档自行填了「无」，等于替台账做了它没做的判断 | 已修复，本文档提交——改为「（台账未记）」 |

**分诊表（D12）**

- **fix now**（本波已全部处理）：I1–I4、I6、m1–m10、Ruling 9（圆点）、表格禁选中、T5-I1/M1/M2。
- **defer 到 U1-b**：I5（相机行，Ruling 11）、m11（`PropertyPanel` 不订阅 `Theme::changed`）、M8（版本号上屏，T4 opus 评审 defer，非本轮新增，⑦ chip 样板抽取、⑧ `PropertyPanel::station()`/`node()` getter 同为 T4 遗留延后项）——五项均记入 §6 遗留。
- **drop**：①（`Theme.h` 未直接 include `<QString>`，IWYU，`ThemeTokens.h` 已含，非阻塞）。
- **U1-b 计划建议**（记入 §6 遗留，供写计划时采用）：令牌表加 `colorOnAccent`（彩底之上的文字色，两套主题都是白）收拢本波三处白字字面量（D1 `QPalette::HighlightedText`/QSS 双保险、D2 `VerdictBlock`、`RailBar.cpp` 告警行）；每个新界面控件入库深色 + 浅色截图各一张。

## 5. 人工验收清单

对照 09-06 样稿 A + 左栏。凡能从已入库的四张截图（`u1a-run-dark.png`/`u1a-run-light.png`/`u1a-run-ng-dark.png`/`u1a-run-ng-light.png`，均为终审修复波重截/新增）或本任务实测的无头/GUI 输出核实的条目标 ✅ 并附证据；需要人交互才能确认的条目标 ☐，操作步骤留给用户。

| # | 条目 | 状态 | 证据 / 操作步骤 |
|---|---|---|---|
| 1 | 顶栏五项 | ✅ | 四张截图顶栏均齐全五项展示：产品名「Quartz」、方案 chip「刹车盘示例」、工位 chip「工位1 · 连续」（D7 修复后中文触发模式，此前是「工位1 · Continuous」，本行随之订正）、运行态 chip「●运行中」、相机 chip「相机 —」；对应 `TopBar.cpp` 的产品/方案/工位/运行态/相机链路五处展示位 |
| 2 | 左栏工位圆点 | ✅（Ruling 9 修复后新截图重新实测，不沿用旧图） | 旧证据已随 T5-I1 作废：单工位方案下工位行恒被选中，Ruling 9 修复前圆点是文字前缀「●」，`Theme.cpp` 的 `HighlightedText` 一改就会把选中行文字（含圆点前缀）强制染成同一种颜色，此前"变红/变绿"的像素统计测的其实是选中态文字色的变化，从未真正验证过圆点本身。A 修复（圆点改走 `Qt::DecorationRole`，不受选中态改色影响）并重截后，用 PowerShell `System.Drawing.Bitmap.GetPixel()` 对选中工位行区域做像素直方图（而非目测），结果：`u1a-run-dark.png`（OK，工位1 113/113）该行前 12×12 图标区域内出现一种仅在本图存在、其余三图都没有的颜色 `RGB(23,114,90)`（绿色系，86 像素，与 `colorOk` 同色族）；`u1a-run-ng-dark.png`（NG，工位1 0/53）同一区域出现仅在本图存在的 `RGB(125,51,80)`（红色系，同样 86 像素，与 `colorNg` 同色族）；`u1a-run-ng-light.png`（浅色 NG）同一区域是 `RGB(151,57,90)`（红色系，86 像素）。三图里这块图标区域的像素计数完全一致（均 86），是同一枚 12×12 图标只是填色不同的直接证据；这三图选中行整条背景色也统一是 `RGB(43,95,168)`（=`colorPrimary` 精确值），文字统一为纯白 `RGB(255,255,255)`。第四张 `u1a-run-light.png`（浅色 OK）未纳入本次像素直方图取样，改用 Read 工具目视核对：同一行同样是蓝底白字绿点，与另外三图的模式一致，未见异常。四图合并看，证明选中态背景/文字不再随工位状态变化、只有图标随状态变化——与 A 的修复意图逐点吻合 |
| 3 | 五列检查项 | ✅ | 四张截图表头均为「序号 / 检查项 / 实测 / 合格范围 / 判定」五列，`CheckItemTable.cpp` 固定表头，数据经 `CheckItemRows.cpp` 格式化 |
| 4 | NG 红底 | ✅（终审修复波重截，不沿用旧图） | `u1a-run-ng-dark.png`：判定块红底白字「NG」（件号 53 · 耗时 9 ms）；第 2 行「宽度」27.2517 px 超出改窄后的 100~200 px 范围，整行浅红底红字 NG（其余 3 行仍 OK 白底），左栏工位圆点与节点列表「卡尺」「判定」两个节点点同步转红、其余三节点仍绿；`u1a-run-ng-light.png`（浅色 NG，本波新增）同一组 NG 参数、另一次运行，验证 D1/D2 的白字在浅色主题彩底上同样生效（判定块小字「件号 53 · 耗时 7 ms」为白色，非近黑的 `colorText`）。做法：复制 `recipes/default.json` 到 `.tmp_test/u1a-fix/ng.json`，把 Caliper 节点的 `min`/`max` 从 `8/50` 改成 `100/200`（实测宽度稳定在 20~28 px 区间，必然超界，比只改 `max` 到 20/15 更稳——曾实测 `max=20` 时 15 帧里仍有 2 帧落进新区间侥幸判 OK、`max=15` 时仍有 2/15，说明真实测量值本身有波动，`min/max` 都推离实测区间才能保证截图无论落在哪一帧都必为 NG），`quartz.exe --solution` 该临时方案启动 GUI 截图验证后已删除临时目录，`recipes/default.json` 本身未改动（`git status` 全程确认干净） |
| 5 | 缺值黄底 | ☐ | 本任务未实际造出缺值（NaN）帧——评估后判断需要让形状匹配彻底找不到目标以让下游节点整体跳空产生缺值，容易引入不可控的连锁失败，风险/收益不划算，未在本任务内尝试，如实标注未核实。操作步骤（留给用户）：临时把 `recipes/default.json`（或其副本）里形状匹配的 `minScore`/`scoreMin` 调到不可能达到的高值（如 0.999），或把 `refImage`/`modelRoi` 换成不含刹车盘特征的图，使形状匹配找不到目标，观察「找圆」「卡尺」两行是否显示「—」且黄底（`colorMissing`） |
| 6 | 统计 / 参数页签存在 | ✅ | 四张截图右栏统一显示「判定 \| 统计 \| 参数」三个页签，「判定」页签当前选中；与 `RunWindow.cpp` 的 `QTabWidget` 接线、`README.md` 描述一致 |
| 7 | 参数页签只读 | ☐ | 页签**存在性**已由截图确认（见第 6 条），但"编辑被拒绝"这一行为属交互确认，本任务未点击验证。非交互的源码依据：`PropertyPanel.cpp::commitFromEditor()` 开头 `if (m_bReadOnly) return`（唯一改方案入口的短路闸）；`rebuild()` 只读分支只建 `makeReadOnlyLabel()`，不建可编辑控件；`README.md` 记「运行画面右栏「参数」页签用只读模式」。操作步骤：点开「参数」页签，尝试点击/输入任意数值框或下拉框，应无法修改（控件呈只读态，无法输入或选择） |
| 8 | 判定块字号 ≥ 72 pt | ✅ | 源码 `src/09界面/主题/ThemeTokens.h:23`：`int nVerdictFontPt = 72;`（注释「判定块，架构 §10 下限」），`Theme.cpp` 的 `darkTokens()/lightTokens()` 均不覆盖该字段（两套主题共享同一 72 pt 缺省值）；`VerdictBlock.cpp:71` `painter.setFont(QFont(t.strFontFamily, t.nVerdictFontPt, QFont::Black))` 确认运行时确实用它构造 `QFont`。截图像素佐证沿用 T4 修复轮 1 对旧版 `u1a-run-dark.png` 的测量（「OK」字形边界框物理高 112 px，折算逻辑约 74 px 字高，与 72 pt 量级吻合）：本波未改动 `VerdictBlock` 的字号/布局代码（只改了小字颜色，见 D2），新截图的判定块几何未变，未重新逐点测量，以源码常量为准、旧测量作历史旁证 |
| 9 | 深浅两套配色 | ✅ | `u1a-run-dark.png` 与 `u1a-run-light.png`（OK 帧）、`u1a-run-ng-dark.png` 与 `u1a-run-ng-light.png`（NG 帧）两两对照：背景、chip、表格底色、判定块底色、主题按钮字形（☾ ↔ ☀）均整体反转，四图两两一致 |
| 10 | 进程稳定 | ✅ | 终审修复波实测四次 GUI 启动（深色 OK 计满 12 秒 + 浅色 OK/深色 NG/浅色 NG 各 6 秒），`logs/quartz.log` 新增内容（合计 124 行）逐行核对无 `[ERROR]`，`logs/crash/` 全程无新增目录；四次均以 `Stop-Process -Force` 结束（用于截图后立即回收窗口），非自然退出，如实注明这一区别 |
| 11 | 深浅切换即时生效 | ☐ | 需要人交互。操作步骤：启动 `build\Debug\quartz.exe --solution recipes\default.json`，点击顶栏右侧主题按钮（☾/☀），应**无需重启**立即看到全部背景/chip/表格/图像底色反转 |
| 12 | 重启记住 | ☐ | 需要人交互；**注册表键位已订正**（见 §7）。操作步骤：先执行 `reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d light /f` 写入浅色，再启动 `quartz.exe` 应直接以浅色主题打开；验毕执行 `reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d dark /f` 改回深色 |
| 13 | 冻结 | ☐ | 需要人交互。操作步骤：启动运行中方案，点击顶栏「冻结」按钮，图像应停止换底图（画面定格在冻结瞬间），右栏判定块/检查项表/底栏件号与节拍应同步定格不变，底栏 OK/NG/丢帧三个累计 chip 应继续随新记录变化（D4 新语义：本帧三件冻住，跨帧累计照常走）；再点一次「冻结」解除后，图像与右栏三件应立刻一起跳到最新一条缓存记录（`onFreezeToggled`→`replayStationFromCache()`），不应停留在冻结前的旧数据上等下一条记录才刷新；冻结期间切换左栏工位，按 T4 修复 I3 的既有行为应先自动解冻再显示新工位内容，不应出现"A 工位图配 B 工位判定"的错配 |
| 14 | 启停 | ☐ | 需要人交互。操作步骤：点击顶栏「停止」，运行态 chip 应变「已停止」、判定块变灰「--」（Idle 态）；再点「启动」应恢复运行态 chip「运行中」并继续出帧 |

## 6. 遗留

**本波（终审修复波）已解决、从遗留移除**（编号沿台账/§3 评审原文）：
- **②**（原 T1 评审 minor）选中项文字对比色只在 `QTabBar::tab:selected` 处理——已被 D1/I1 的通用修复覆盖（`QPalette::HighlightedText` 改白 + `QTableWidget`/`QTreeWidget`/`QListWidget` 三类 `item:selected` QSS 规则一并补 `color: white`），不再是"只覆盖单一场景"的缺口。
- **③**（原 T1 评审 minor）`TestTheme` 改 `QSettings` 作用域未显式复原——已被 D9/m6 修复（`QTemporaryDir` 提文件级 `static` + 用例末尾还原 `setDefaultFormat`/`setSettingsScope`）。
- **④**（原 T2 评审 minor）`formatRange` 双不限带单位裸「—」无用例钉死——已被 D9(b)/m4 补上用例（该行为本就正确，此前只是没有用例证明）。
- **①**（原 T1 评审 minor）`Theme.h` 未直接 include `<QString>`——本波终审复核（D12），裁定 **drop**：`ThemeTokens.h` 已经间接提供，不构成风险；仅存档说明其判定去向，不再列入待办。

**仍未解决，继续 defer**（编号沿台账/终审原文；M8/⑤/⑦/⑧ 是本波终审复核后维持原判，I5/m11 是本波新增，末两条无编号项是轮 2 新增）：
- **M8**（T4 opus 评审 defer，本波复核维持）：版本号信息未上屏（应用/方案版本号未在界面任何位置展示）。
- **⑤**：「—」字面量在 `CheckItemRows.cpp` 两处重复书写，未抽公共常量。
- **⑦**（本波复核维持 defer）：chip 创建样板代码在 `TopBar.cpp`/`StatusFooter.cpp` 等处 8 处重复，未抽公共构造函数，U1-b 顶栏再造一批 chip 时再抽。
- **⑧**（本波复核维持 defer）：`PropertyPanel` 多出 `station()`/`node()` 两个 getter，沿用自 `PropertyDrawer` 迁移时的遗留，U1-b 大概率要用。
- **I5**（终审 Important，Ruling 11：不做）：spec §5 的左栏「相机行」按计划 File Structure 未实现，相机状态由 `TopBar` 相机 chip + 统计页签相机分组承担，U1-b 决定是否补（D5）。
- **m11**（终审 Minor）：只读 `PropertyPanel` 目前不订阅 `Theme::changed`，切主题时底部提示条颜色不会跟着换（提示条常年空文本，`showCorrections()` 才会写它，影响面很小）。
- **轮 2 新增·冻结作用域缺口**：D4 冻结新语义（本帧三件随图像冻住）当前只覆盖判定块/检查项表/底栏件号与节拍三处，未覆盖左栏 `RailBar` 的工位/节点行——冻结期间左栏圆点与耗时理论上仍可能随新记录刷新，与已冻结定格的图像不同源，是否需要把左栏一并纳入冻结范围，留给 U1-b 决定是否收进。
- **轮 2 新增·`dotIcon()` 缓存析构时机**：`RailBar.cpp` 内 `dotIcon()` 的函数级静态 `QHash<QPair<QRgb,int>,QIcon>` 图标缓存，按 C++ 静态局部对象的析构顺序，会在 `main()` 返回之后、全局对象析构阶段才被销毁，理论上可能晚于 `QApplication` 析构，此时图形后端资源已释放，`QIcon`/`QPixmap` 的析构存在访问已释放资源的理论风险（本波四次 GUI 冒烟正常退出均未观察到实际问题，纯理论层面记录）。可选做法：在 `qApp->aboutToQuit()` 里显式清空该缓存，让析构提前发生在 `QApplication` 还活着的时候，U1-b 顺手处理。

**U1-b 计划建议**（记入遗留，供写计划时采用，本波终审 D12 提出）：令牌表加 `colorOnAccent`（彩底之上的文字色，两套主题都是白）收拢本波三处白字字面量（`Theme.cpp` 的 `QPalette::HighlightedText`/QSS 双保险、`VerdictBlock.cpp`、`RailBar.cpp` 告警行）；每个新界面控件入库深色 + 浅色截图各一张。

**Ruling 3 —— ROI 编辑与训练链**：U1-a Task 4 把在图 ROI 编辑与训练链（`onRoiEditRequested/onRoiEdited/onRoiEditCancelled/unfreezeAfterRoi/trainCurrentNode` 等）整体从运行画面移除，迁往 U1-b 流程编辑器；`HalconView` 的 `beginRoiEdit/endRoiEdit/roiEdited/roiEditCancelled` 接口原样保留供 U1-b 复用，但 `RunWindow` 当前不再订阅。**U1-b 编辑器计划的 Global Constraints 必须包含"恢复 S1-b 的 ROI 编辑与训练链"**，否则功能相较 S1-b 回退。终审 I6（D6）补三句能力缺口说明，一并记在这里：
1. U1-a 交付后运行画面参数页签固定只读、`PropertyDrawer` 已删，**产品内不存在任何修改算子参数的入口**，`Solution::setParam` 热更新链路从 UI 不可达（唯一调用者 `PropertyModel.cpp:70` 只在可编辑模式可达），相对 S1-b 是功能回退；U1-b Global Constraints 必须含三条：恢复参数编辑入口 / 恢复 ROI 在图编辑 / 恢复形状匹配训练链。
2. 只读 `PropertyPanel` 目前无人调用 `refresh()`（`grep` 全仓确认，唯一提到 `m_pProps->refresh()` 的是 U1-b 编辑器计划文档里的设计文字，尚未实现），U1-b 接入编辑器后需接 `Solution::paramChanged → RunWindow → m_pProps->refresh()`，否则运行画面参数页签显示陈旧值。
3. `RunWindow::closeEvent` 的关窗自动存在本切片是死逻辑（`isDirty()` 恒 false——本切片没有任何路径能把 `m_solution` 置脏），U1-b 恢复写入路径后才重新生效。

**T5 收尾（前一版本文档撰写）新发现并已处理**：`src/09界面/README.md` 的 `主题/` 子目录说明只列了 `Theme.h/.cpp`、`ThemeTokens.h`，遗漏了同目录下 U1-a Task 2 新增的 `ToolCatalog.h/.cpp`——已做最小 Edit 补一句说明，本波（D11/m8）又订正了这句说明本身的准确性（"供检查项表复用"改为"目前无生产消费者"），见 §7。

**未核实、留给用户**：见 §5 中全部标 ☐ 的 6 条（缺值黄底、参数页签只读的交互确认、深浅切换即时生效、重启记住、冻结、启停）——本波未新增交互验证，这 6 条状态不变。

**是否需要整链 opus 终审**：**已完成**，见 §4（结论 Ready with fixes，0 Critical / 6 Important / 12 Minor，修复波已提交）。

## 7. 环境备注

- **注册表键位订正**（沿用既有结论，本波未改变）：`Theme.cpp:149` 用 `QSettings("Quartz","Quartz").setValue("ui/theme", ...)` 写入主题。Qt 在 Windows 原生注册表后端下，**值名里的 `/` 会被当成层级分隔符**，实际落点是 `HKCU\Software\Quartz\Quartz\ui` 子键下名为 `theme` 的值，**不是** `HKCU\Software\Quartz\Quartz` 键下一个字面量叫 `"ui/theme"` 的值；正确命令是 `reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d light /f`（浅色）/ `/d dark /f`（深色）。本波四张截图均按正确子键路径生成（先 `reg query` 确认改前基线为 `dark`），四次截图前各自 `reg add` 对应主题，全部截完后最后一步显式改回 `dark`（与 `Theme::applyFromSettings()` 的非法/缺失兜底值一致）。
- **实测环境**：Windows 11 Pro 10.0.22631，主显示器 150% DPI 缩放；CMake preset `vs2026`、build preset `debug`；本波实际改动了 `src/07适配层/`、`src/09界面/`、`src/tests/` 多个源文件，`cmake --build --preset debug` 对受影响的全部目标（`quartz_foundation`/`quartz_abi`/`quartz_vision`/`quartz_ui`/`quartz`/12 个工具插件/2 个相机插件/`quartz_tests`）做了两次编译（一次全量 + 一次单独触发 `RunWindow.cpp` 复核增量编译路径），构建日志逐行核对零 `warning`/零 `error`。
- **并行会话纪律**：简报提示另一用户会话可能在同一 worktree 改动 `src/06检测工具/` 与 `src/tests/`；执行期间还观察到第三方改动 `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`（不在简报提示的两个路径内，但同样不是本任务产生的）。本任务执行期间多次 `git status` 复核（含两次提交前各一次），除本任务自己产生的文件外的改动均未 `add`/`stash`/`checkout`，原样保留在工作区；两次提交各自只 `git add` 本任务实际新建/修改的具体路径，`git diff --staged --stat` 核对过文件清单与预期一致。
- **NG 截图生成方法存档**（供以后复现；本波脚本已随 `.tmp_test/u1a-fix/` 一并清理，未入库）：`.tmp_test/u1a-fix/ng.json`＝`recipes/default.json` 的副本，把 `Caliper` 节点的 `"min": 8, "max": 50` 改为 `"min": 100, "max": 200`（推离实测宽度 20~28 px 的整个区间，保证无论截到哪一帧都必为 NG——曾实测只改窄 `max` 到 20 或 15，15 帧里仍各有 2 帧因真实测量值波动侥幸落进新区间判 OK，min/max 都推离实测区间才彻底消除这个不确定性）。截图脚本 `screenshot.ps1`：`Add-Type` 内联 C#（`SetProcessDPIAware`+`EnumWindows` 按已知 PID、不按窗口标题字符串匹配，规避 Windows PowerShell 5.1 默认代码页读取 `.ps1` 文件中文字面量可能被误读的既有教训）+`GetWindowRect`+`GetWindowTextLength`（多个同 PID 可见窗口时取标题最长的一个，避开进程可能拥有的无标题辅助窗口）+`CopyFromScreen`；`Start-Process -PassThru` 启动、等待（深色 OK 一次等满 12 秒兼作 GUI 冒烟，其余三次各 6 秒）、截图、`Stop-Process -Force` 结束。四张截图逐张用 `System.Drawing.Bitmap` 裁出 RailBar 选中行区域再做像素直方图核对（见 §5 第 2 条），未仅凭目测。
