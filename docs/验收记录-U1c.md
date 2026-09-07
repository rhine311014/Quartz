# 验收记录 — U1-c 运行画面多工位网格 + 实时/单帧步进

> 2026-09-07 ZJH。设计：`docs/superpowers/specs/2026-09-07-quartz-u1c-grid-step-design.md`（`70acdc7`，用户 13:40 决策 D-U1c-1「单帧＝显示级逐帧步进」/ D-U1c-2「多工位＝网格平铺」，13:52 确认「开始」）；计划：`docs/superpowers/plans/2026-09-07-quartz-u1c-grid-step.md`（`d4750b1`，五任务）。前提：U1-a（`docs/验收记录-U1a.md`）与 U1-b（`docs/验收记录-U1b.md`）已结项。
> 执行方式：subagent-driven-development，五个任务（T1 `gridShape`/`StepGate` 纯逻辑、T2 `StationTile`/`StationGrid`+顶栏两段开关、T3 `RunWindow` 接入、T4 相机池块规则+四工位示例方案、T5 本收尾）各经实施 → 任务评审（T1/T4/T5 sonnet；T2/T3 opus）。台账：`.superpowers/sdd/2026-09-07-quartz-u1c-grid-step/progress.md`。
> **整链 opus 终审已出结论**：可结项——修复后可，0 Critical / 5 Important / 11 Minor（T3 自身评审的 1I/7M 已并入同一波）。**修复波已裁定（Ruling 12，采纳 12 条）但截至本文档提交尚未派发/实施**——本文档 §4 只据实转录终审结论与清单，逐条修法、fix-now/defer/drop 分诊表与闸门实测留给修复波落地后的收尾任务回填；本任务（T5）的驱动程序冒烟与截图基于修复波落地前的 T3 提交 `1e0913f`，若修复波改变外观，需要重截（`docs/superpowers/plans/...` 计划 Ruling 10 已预留此可能性）。

## 1. 结果一览

| 项 | 值 |
|---|---|
| 自动化用例 | **219 passed / 0 failed / 1 skipped**（真机用例默认跳过），**2941 项断言全过**，零警告（`/W4 /permissive- /utf-8`，`cmake --build --preset debug` 全量重建）。实测于 HEAD `b2fcbee`——与 U1-c 并行的另一会话（SM 形状匹配通用模型升级）在同一 `main` 上的 Task 1–3（含修复轮 1）已提交并入这个数字；U1-c 自身在 T1–T4 阶段新增的用例（`TestGridShape`、`TestStepGate`、`TestSolutionAssembler` 池块断言各若干条）均含在内且全绿，T2/T3/T5 按 Global Constraints 是界面类无自动化用例 |
| 无头冒烟 | `build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` → `station 工位1 ... pass=20 notOk=0 aborted=0 timeouts=0 dropped=0`，`result=ok`（回归未破）。`--solution recipes/grid_demo.json --frames 80` → `工位1 pass=20`、`工位2 pass=0`、`工位3 pass=20`、`工位4 pass=0`，四工位 `dropped=0 notOk=0`，`result=ok`（`--frames` 对多工位方案是全局累计，80=20×4 站，T4 报告已说明；工位2/4 找圆量程收窄到 100~200，必 NG，与设计一致） |
| 驱动程序冒烟 | 一次性驱动 `.tmp_test/u1c-t5/`（任务结束已删除，见 §7）：真实 `SolutionAssembler` + `recipes/grid_demo.json` 副本 + 真实 `RunWindow`，覆盖简报 Step 1 的七步，**33 项断言全部 PASS**（深色主进程一次完整跑），另一次 `--light` 专用进程复跑 Step 0–5 到同一状态截图（跳过重复的 Step 6/7）。两次运行 `FAIL_COUNT=0`，进程均以 `std::_Exit(0)` 干净退出 |
| GUI 截图 | 深浅两张入库 `docs/images/u1c-grid-dark.png`、`docs/images/u1c-grid-light.png`（均 2422×1406 物理像素，150% DPI 感知截图，`SetProcessDPIAware`+`EnumWindows`(按 PID，取最大可见窗口)+`GetWindowRect`+`CopyFromScreen`）。内容：2×2 网格四格皆出图，工位1/3 判定 OK（绿）、工位2/4 判定 NG（红）；工位3 选中（琥珀外框）；顶栏「单帧」高亮 primary、「下一帧」可见；左栏四工位计数与判定色一致；右栏 OK 判定块+五行检查项；底栏件号/本班/节拍/丢帧。深浅两张除配色反转外结构完全一致，人工 Read 逐项核对通过（见 §5、§7） |
| 本切片提交 | 设计 `70acdc7`；计划 `d4750b1`；T1 `e5e0252`；T2 `1347f56`+`d12357a`（首次）+`55cf7af`（修复轮 1，复审 Approved）；T3 `1e0913f`（opus Approved：0C/1I/7M，全部折入终审修复波）；T4 `3eb0cfd`；**终审（opus）已出结论、修复波已裁定未实施**；本文档 + 两张截图 + README/HANDOFF/DEVLOG/计划后记的提交号见文末（`git log` 查，本文档不写死） |

## 2. 控制端裁定（Ruling 1–12）

| # | 裁定 | 代价若错 |
|---|---|---|
| 1 | 模型——T1 sonnet、T2 sonnet、T3 opus（`RunWindow` 数据流重写、状态机接线）、T4 sonnet、T5 sonnet；评审 sonnet（T1/T4/T5）、opus（T2/T3）；终审 opus | 成本 |
| 2 | 日期 2026-09-07，注释 `20260907 ZJH`；实施者一次只跑一个；评审可并行 | 无 |
| 3 | 迷你判定块用 `VerdictBlock::Verdict{None,Ok,Ng}`（计划里写的 `State` 是笔误），`StationTile::setVerdict(VerdictBlock::Verdict)` | 无 |
| 4 | `RailBar` 无不发信号的程序化选中方法——T3 加 `void selectStation(const QString&)`（`QSignalBlocker` 包 `setCurrentRow`，找不到不动） | 无 |
| 5 | T2 与 T1 评审并行（T2 只消费 `gridShape` 签名；文件零重叠） | T1 若需修也不撞文件 |
| 6 | T2 评审包按路径限定构建（排除夹在中间的另一会话提交 `e959433`，SM 形状匹配计划） | 无 |
| 7 | T4 与 T2 评审并行（T4 只改 `SolutionAssembler.cpp`/`TestSolutionAssembler.cpp`/新 recipe，与 T2/T3 零重叠）；T3 等 T2 评审 + T4 提交后串行 | T3 晚一个任务 |
| 8 | T2 修复轮 1（resume 原代理）等 T4 提交后串行派发；M3（`HalconView::redraw` 不可见早退）与 M5（下一帧无接收者）归 T3 | T3 晚一轮 |
| 9 | T3 与 T2 修复复审并行（复审只读；T3 消费的接口签名未变，仅行为收紧）；T2 若需轮 2 则等 T3 提交后串行 | T2 轮 2 晚一个任务 |
| 10 | T5 与 T3 评审并行（T5 只动文档/截图；若 T3 修复改变外观则重截） | 一次重截 |
| 11 | 整链终审在 T5 收尾期间派出（T5 只动文档/截图，不与终审代码评审冲突） | 无 |
| 12 | 采纳终审 12 条修复清单（F6 改形为整条显示早退；抽 `returnToLive` 三处复用；`grid_demo` 的 `modelFile` 改 `.gshm` 有条件——SM 会话的 `.shm`→`.gshm` 资产改造已落地，条件满足）；「冻结未覆盖左栏节点行」按设计 §3.1 就地结案，不列入修复波 | 一处回退 |

## 3. 评审链与结论

| 任务 | 内容 | 评审 | 结论 | 提交 / 用例基线 |
|---|---|---|---|---|
| T1 | `gridShape`（工位数→行列）+ `StepGate`（逐帧步进状态机） | sonnet | Approved（0C/0I/4M：`GridShape.cpp` 分支注释只复述、`GridShape.h` 两处成员注释缺日期标签、`TestStepGate.cpp:74` 注释缺标签、`arm` 连调两次无用例——全部留终审分诊） | `e5e0252`，208+1 skip，2701 断言，`pass=20`，零警告 |
| T2 | `StationTile`/`StationGrid` 控件 + `TopBar` 「实时\|单帧」两段+「下一帧」 | opus | 首轮 **Needs fixes**（0C/4I/7M：I1 放大态无合法选中整片空白；I2 顶部条 `pHeader` 被全局 QSS 画 `colorBg`（应 `colorPanel`）盖住外框顶边；I3 `None` 判定块对比度约 2.5:1 不达标；I4 内嵌 `HalconView` 继承 320×240 下限致 3×3 顶穿窗高；M1–M7）→ 修复轮 1：I1–I4 + M1/M2/M4/M6/M7 落地（M3/M5 归 T3）→ 复审 **Approved**（9 项全落地，无新问题） | `1347f56`+`d12357a`（首次）+`55cf7af`（修复轮 1），213+1 skip，`pass=20`，驱动程序 16 项+截图 |
| T3 | `RunWindow` 接入 `StationGrid`+`StepGate`，三段式 `onFlushed`，选中态双向同步，放大，超时轮询，快捷键 | opus | **Approved**（0C/1I/7M：I1 双击放大后 `HalconView` 保留旧 `part`，非方形网格会拉伸；M2 缓存为空时超时提示不符+`onFlowChanged` 未停表；M3 `strPrev!=strStation` 守卫死角；M4 回实时/切工位未 `setNextFrameEnabled(false)`；M5 `HalconView.cpp:66` 注释过时；M6 过不了 F1 闸的记录仍画到格；M7 墙钟做超时基准；M8 `RailBar::selectStation` 绕过 `m_bSelectionLocked`；全部偏离接受，**全部并入终审修复波，不在 T3 本轮修**） | `1e0913f`，排除另一会话未提交改动后等价 213+1 skip，`pass=20`，两次冒烟 1×1/2×2，驱动程序 33 项 |
| T4 | 相机池块规则 `+2×消费工位数+1`、`recipes/grid_demo.json` 四工位示例 | sonnet | Approved（0C/0I/1M：DEVLOG 条目因并发提交挂在另一会话提交上——记录不改） | `3eb0cfd`，213+1 skip（含另一会话新增用例），`pass=20`；`grid_demo --frames 80` 工位1/3 `pass=20`、2/4 `pass=0`，`dropped=0` |
| T5（本任务） | 驱动程序冒烟、深浅截图、验收记录、README、HANDOFF、DEVLOG、计划后记 | — | 纯文档+截图，无代码评审；见 §1 实测数字 | 见文末提交号 |
| **整链终审** | 范围 `d4750b1..1e0913f`（U1-c 路径限定，排除另一会话 `(tools)` 提交） | opus | **可结项——修复后可，0 Critical / 5 Important / 11 Minor**（含 T3 自身 1I/7M 折算）：I-1=F1 放大拉伸；I-2=F6 须整条显示早退（只挡格会不同源）；I-3=F2 超时空缓存提示；I-4 单帧态流程替换后格永久黑屏→需 `returnToLive`；I-5 结项证据需在修复波 HEAD 重产 + `grid_demo` 的 `modelFile` 改 `.gshm`（有条件，条件已满足）；Minor：M-1 重名空洞、M-2=F4、M-3=F3、M-4=F7、M-5=F5、M-6 轮询 100 ms、M-7 补用例、M-8 池块基数项（defer）、M-9 热切换契约（defer）、M-10 `PreviewStrip` 注释（范围外）、M-11 卫生。**修复波已裁定（Ruling 12）尚未实施**，分诊细表随简报另存，未并入本文档 | 评审包 `review-d4750b1..1e0913f-u1cpaths.diff` |

## 4. 终审（opus）—— 结论已出，修复波待实施

**结论：可结项——修复后可。0 Critical / 5 Important / 11 Minor。** 范围 `d4750b1..1e0913f`（按路径限定，排除穿插的另一会话 `(tools)` 提交）。裁定见 §2 Ruling 11/12：已确认采纳终审的 12 条修复清单（详见台账 `.superpowers/sdd/2026-09-07-quartz-u1c-grid-step/progress.md` 第 52–54 行、简报 D 节），**但截至本文档提交时修复波尚未派发/实施**。

Important 五条与 Minor 十一条的完整清单已转录在 §3「整链终审」一行；逐条修法、代码落点、fix-now/defer/drop 三栏分诊表、修复波闸门实测（构建/用例/无头/冒烟）**留待修复波落地后的收尾任务回填本节**——本任务（T5）职责边界是文档与截图，不改 `.cpp/.h/CMakeLists`，无权代为实施或分诊代码修复。

**对本任务的影响**：驱动程序冒烟与两张截图基于修复波落地前的 `1e0913f` 外观。修复波 12 条里至少 I-1（放大拉伸）、I-4（单帧态流程替换黑屏后不回实时）两条是可能改变界面外观/交互流程的项；若修复波实施后 UI 呈现有可见变化，需要按 Ruling 10 的既定预案重截深浅两张图并重跑驱动程序七步，由控制端在派发修复波收尾任务时一并安排。

## 5. 人工验收清单

对照设计 §4 末尾十条。能从驱动程序输出、截图、或无头结果核实的条目标 ✅ 并附证据；需要真人交互或本任务未覆盖路径的条目标 ☐，操作步骤留给用户。

| # | 条目 | 状态 | 证据 / 操作步骤 |
|---|---|---|---|
| 1 | 网格自动排布 | ✅ | 自动化用例 `TestGridShape`（T1，8 组工位数→行列映射，`pass=20` 与零警告已含在 §1 总数里）；驱动程序 STEP0 实测 4 工位→4 个 `StationTile`；两张截图均为标准 2×2 排布；T3 报告 §4 的 `default.json`（1 站）截图另证 1×1 排布（本任务未重截，引用既有记录） |
| 2 | 点格/左栏双向选中 | ✅ | 驱动程序 STEP2：直接调用 `StationTile::clicked("工位3")`（信号→`StationGrid::tileClicked`→`RailBar::selectStation`→`onStationSelected`→`m_pGrid->setSelected`，同一条共享处理函数，代码路径见 `RunWindow.cpp` 选中态双向同步段），实测 `pGrid->selected()=="工位3"` 且 `pRail->currentStation()=="工位3"` 同步。反向（点左栏行）与此共用同一个 `onStationSelected`，函数体不区分入口来源，逻辑对称；未额外从 `RailBar::stationSelected` 信号侧独立起测 |
| 3 | 双击放大还原 | ✅ | 驱动程序 STEP3a/3b：`StationTile::doubleClicked` 直调，`zoomed()` 真→仅 1 格可见，再次双击 `zoomed()` 假→4 格全部可见。**注**：整链终审 I-1 指出放大后 `HalconView` 保留旧 `part`、非方形网格会拉伸，本条驱动程序未覆盖该几何细节（本次测的是 4→2×2 方形网格，I-1 描述的是 1×2/2×3 等非方形场景），修复波落地前不重测 |
| 4 | 单帧后画面与判定同步停住 | ✅ | 驱动程序 STEP4：点「单帧」后选中格（工位3）`frozen()==true`；冻结 1.5 s 内 `currentFrame()` 指针不变，同一时段非选中格（工位1）指针持续变化，证明冻结只挡选中格。图像/迷你判定块/件号三件同源绑定（`feedTile` 一次调用，`bThroughFreeze=false` 时整条跳过，见 `RunWindow.cpp` 注释），故图像冻结即隐含判定同步冻结，未单独读判定文本二次验证 |
| 5 | 下一帧换图 | ✅ | 驱动程序 STEP5：点「下一帧」后选中格 `currentFrame()` 指针恰好前进一次，随即重新 `frozen()==true`；两张截图均在此状态之后拍摄，可见件号与判定表联动更新 |
| 6 | 无新帧提示 | ✅ | 驱动程序 STEP6：`assembler.stopAll()` 排空在途记录后按「下一帧」，1.6 s 后底栏出现文本「工位无新帧，显示最近一帧」（`StatusFooter` 子 `QLabel` 实测命中） |
| 7 | 切回实时 | ☐ | 驱动程序未直接点击「实时」段按钮触发 `onViewModeToggled(false)` 这条显式路径（仅通过 STEP7「切工位」间接验证了另一条回实时路径，见条目 8）；`onViewModeToggled(false)` 与切工位走的不是同一行代码（前者经真实信号、后者由 `onStationSelected` 程序化调 `setViewMode(false)` 不经信号），理论对称但未实测。操作步骤：网格进入单帧态后，点顶栏「实时」段，画面应立即解冻并追上最新一条缓存记录，「下一帧」按钮隐藏 |
| 8 | 切工位回实时 | ✅ | 驱动程序 STEP7：单帧态下点击工位1格，`pBtnLive->isChecked()==true`、`pBtnStep->isChecked()==false`、「下一帧」重新隐藏、原选中格（工位3）`frozen()==false` |
| 9 | 编辑器应用拓扑后对应格重播种 | ☐ | 本任务驱动程序只构造 `RunWindow`，未构造 `EditorWindow`（不在简报范围）。操作步骤：打开「编辑流程」，对某工位增删节点后点「应用到运行」，运行画面对应格应清空旧叠加并按新拓扑重新出图，左栏节点表同步刷新（U1-b T6 报告已用另一套驱动程序验证过同机制的单工位版本，`docs/验收记录-U1b.md` §5 条目 5） |
| 10 | 共用相机 4 工位下 `nPoolStarved` 不涨 | ✅ | 本任务无头 `grid_demo.json --frames 80` 实测四工位 `dropped=0`，日志无 `starv`/池耗尽相关告警行；T4 报告已用同一方案独立验证「日志无 starv/池 相关警告」。未通过 `RuntimeStats` API 直接读 `nPoolStarved` 数值（驱动程序未 `setStatsProvider`），以上两处间接证据一致指向未耗尽 |

## 6. 遗留

- **整链终审的修复波（Ruling 12，12 条）尚未实施**——本文档 §4 已如实转录终审结论与清单，逐条修法/分诊表/修复波闸门实测留给后续收尾任务补齐 `docs/验收记录-U1c.md` §4；修复波落地后若外观有可见变化，本文档的两张截图（§1、§5）需要按 Ruling 10 预案重截。
- **人工验收清单 §5 两条 ☐**：条目 7（显式点「实时」按钮的回实时路径）、条目 9（编辑器应用拓扑后本切片网格格的重播种）留给用户或后续任务用真实交互确认。
- **U1-b 遗留 defer 到 U1-c 的完整清单**（`docs/验收记录-U1b.md` §6）本切片未主动处理，仍然有效、继续 defer：
  - U1-a 遗留 8 条，**`PropertyPanel` 订阅 `Theme::changed`** 仍列第一优先（切主题时底部提示条颜色不跟着换）；其余 M8 版本号上屏、⑦ chip 创建样板抽公共构造、I5 左栏「相机行」、`dotIcon` 静态缓存析构顺序、端到端时延彻底解法（`FrameBuilder` 另存同源 `nowUs()` 采集时刻）。
  - 工具箱 m1（`Template` 等隐藏算子搜索不到）、画布 m6（小键盘 Delete/锁定期拖动/圆角命中区）、编辑器 m7（ROI 编辑期未禁用应用/试跑/保存与工具箱拖入、`m_bRebuildPending` 单标志非逐工位）、应用级 m11（`WA_QuitOnClose` 取舍交产品）。
- **本任务截图过程中排查、确认与产品代码无关的两处环境坑**（供以后同类一次性驱动程序参考，详见 §7）：`QProcess` 从 Qt GUI 应用内部起 PowerShell 子进程会挂起（改为进程外截图 + 标记文件握手规避）；驱动程序经 Bash/Git-Bash(MSYS2) 启动时 `TopBar`/`RailBar` 面板底色不能正确响应 `Theme::applyFromSettings()` 定的浅色（经 PowerShell `Start-Process` 启动同一份二进制则完全正常，真实 `quartz.exe` 用相同方式启动全程正常）——两者均已用 A/B 对照排除产品代码缺陷的可能性，不列入 §4 终审清单。

## 7. 环境备注

- **实测环境**：Windows 11 Pro 10.0.22631，主显示器 150% DPI 缩放；CMake preset `vs2026`（生成器 Visual Studio 18 2026）、build preset `debug`。本任务未修改任何 `src/` 下的 `.cpp`/`.h`，只临时在根 `CMakeLists.txt` 追加一行 `add_subdirectory(.tmp_test/u1c-t5)` 供一次性驱动程序构建，任务结束已回退（`git diff CMakeLists.txt` 为空）；`.tmp_test/u1c-t5/` 整目录已删除。
- **注册表键位**：`reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d dark /f`（深色）/ `/d light /f`（浅色），落点 `HKCU\Software\Quartz\Quartz\ui\theme`。深色截图用驱动程序默认启动态（`Theme::instance().apply(ThemeKind::Dark)` 强制，不依赖注册表现状）；浅色截图改走**独立进程**——先 `reg add ... light`，驱动程序带 `--light` 参数启动，内部 `Theme::instance().applyFromSettings()` 在任何控件构造之前读到 light 并按此构造全部界面，截完 `reg add ... dark` 复原，`reg query` 复核。截图前后各验证过一次注册表值，最终状态是缺省 dark。
- **两处环境坑排查记录**（均已用真实 `quartz.exe` 做 A/B 对照排除产品代码问题，非本任务改动范围）：
  1. **`QProcess::start()` 从本驱动程序（Qt GUI 应用）内部起 PowerShell 截图子进程，两次独立复现在 `ForceTopmost`（`SetWindowPos`/`SetForegroundWindow` 一组 P/Invoke）之后卡死，`waitForFinished(45000)` 到点仍不返回**；同一份 `shot.ps1` 从交互式 PowerShell 会话直接跑只要 <1 s。根因未继续深挖（不是本任务目标），规避方案：驱动程序改成只写一个"状态就绪"标记文件（`ready_dark.flag`/`ready_light.flag`）并原地等待外部写回 `ack_*.flag` 才继续（`waitForAck` 用 `QTimer::singleShot` 400 ms 周期轮询，不阻塞事件循环，工位线程与 `DisplayThrottle` 照常处理），真正的 PowerShell 截图调用移到驱动进程之外、由控制端直接调用（已验证快且稳定）。
  2. **驱动程序经 Bash/Git-Bash（MSYS2）启动时，`--light` 模式下 `Theme::current()` 内部确认已正确读到 `Light`（诊断日志实测打印 `current()=Light`），但 `TopBar`/`RailBar` 两个面板的底色仍停在深色，网格区/右栏等其余控件的底色已正确变浅**——用真实 `quartz.exe` 加同一份 `grid_demo.json`、同样 `reg` 成 light 后全新启动做 A/B 对照，四处底色完全一致，排除了 QSS/调色板机制或 `TopBar`/`RailBar` 代码本身的缺陷；继续排查发现变量是**启动驱动程序的 shell**——同一份 `--light` 二进制改用 PowerShell `Start-Process` 启动，不改代码，底色立即完全一致。判断是 MSYS2 环境继承给子进程的某个变量影响了 Qt 对 `TopBar`/`RailBar`（这两个控件没有具名 QSS 选择器、面板底色纯靠 `qApp` 全局样式表的类型选择器兜底）的 OS 原生调色板判定，与产品代码无关。两张最终入库的截图（含浅色）均改用 PowerShell 启动驱动程序拍摄，深色截图因两种启动方式一贯表现一致，未额外重拍。
- **一次性驱动程序**（`.tmp_test/u1c-t5/`，任务结束已整目录删除，根 `CMakeLists.txt` 临时 `add_subdirectory` 行已回退）：接线手法照 `src/10应用/main.cpp` 的 `assembleAndStart` 五步与"先连信号槽、再 `startAll`"的顺序约束（`RunWindow` 构造与 `bridge→throttle→window::onFlushed` 两条 `connect` 排在 `assembler.setPublisher()`/`startAll()` 之前）；`SolutionAssembler.cpp` 属于 `quartz` 可执行目标、无独立库可链，直接把源文件编进临时目标（同 `src/tests/CMakeLists.txt` 的既有手法）；`recipes/grid_demo.json` 的逐字副本 `.tmp_test/u1c-t5/grid_demo_copy.json`（资产路径按 `Paths::root()` 而非配方文件自身所在目录解析，副本与原件读写同一份 `build/Debug/recipes/assets/` 训练缓存，行为等价，仅避免万一触发关窗自动存时误写回被版本管理的 `recipes/grid_demo.json`）；`recipes/*.json` 全程 `git status`/`git diff --stat -- recipes/` 干净。窗口与顺序执行器堆分配、全程不 `delete`（同 `docs/验收记录-U1b.md` §7 记录的终审修复波驱动程序手法），退出前 `solution.clearDirty()` → `window->close()` → `std::_Exit()`，跳过 `QApplication`/局部对象的正常析构，规避 Debug MSVC 下工位线程收尾期可能触发的 `Q_ASSERT_X` 模态框卡死。程序化交互全部走公开信号直调（`StationTile::clicked`/`doubleClicked`）与 `QAbstractButton::click()`，**不合成拖放/右键**，也不用 `QTest::mouseClick` 之类的 OS 级事件合成。实测中发现并修正一处时序坑：`assembler.stopAll()` 返回后 `DisplayThrottle` 每工位仍可能压着一条尚未按自己 100 ms 周期刷出的缓冲记录，若紧接着立即按「下一帧」，这条迟到的记录会被 `StepGate.admit()` 当成新记录放行、白白消耗掉这次 arm，永远等不到真正的「再无新帧」超时；驱动程序在 `stopAll()` 与按「下一帧」之间插入 600 ms 排空等待后即稳定复现超时分支。
- **本任务提交范围**：只 `git add` 具体路径 `docs/验收记录-U1c.md`、`docs/images/u1c-grid-dark.png`、`docs/images/u1c-grid-light.png`、`src/09界面/README.md`、`HANDOFF.md`、`DEVLOG.md`、`docs/superpowers/plans/2026-09-07-quartz-u1c-grid-step.md`；`git status` 里若有其它未暂存/已暂存改动（例如并行会话正在处理的 `src/tests/CMakeLists.txt`、`TestShapeMatchMask.cpp`）一律不加、不 stash、不 checkout；`DEVLOG.md` 与 `HANDOFF.md` 两个文件另一会话同期也在写，提交前用 `git diff --staged --stat` 核对暂存文件清单与预期一致，且 `git commit` 时显式列出本任务的 7 个路径（而不是裸 `git commit`），避免把并行会话已 `git add` 但尚未提交的文件一并卷入本次提交；不 push。
