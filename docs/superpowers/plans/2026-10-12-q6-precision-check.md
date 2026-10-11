# Q6 计划：精度体检（九步精度排查）与金标巡检

> 设计 `docs/superpowers/specs/2026-10-12-quartz-q6-precision-check-design.md`；摸底 `docs/superpowers/research/2026-10-12-q6-code-survey.md`。
> 每个任务：先写红用例（编译红也算）→ 实现到绿 → 变异核对（每处关键判断改坏一次，应各自报红）→ DEVLOG / 台账 → 本地提交。
> 台账 `.superpowers/sdd/2026-10-12-q6-precision-check/progress.md`（git 忽略，收尾删，要点进取舍记录）。

## T1 体检核心：九步目录、适用性、阈值、结果与报告
- 新模块 `src/01视觉内核/体检/PrecisionCheck.h/.cpp`（编进 quartz_vision）。
- 用例 `TestPrecisionCheck.cpp`（前缀 `Q6-T1`）：九步信息齐全；适用性矩阵（装配有运动 / 运动 None / 纯检测板标定 / 纯检测九点 / 没标定 / 连续触发）逐格对、原因非空；阈值缺省与 JSON 往返；报告 Markdown 含每步一行、CSV 带 BOM 与表头、逗号与引号转义。

## T2 体检核心：金样与计算
- `src/01视觉内核/体检/GoldenSample.h/.cpp` 与 `PrecisionMath.h/.cpp`。
- 用例（前缀 `Q6-T2`）：合成边图——模糊（梯度峰值降、边宽涨）、整体变暗（灰度衰减）、加噪各自照出；比对判定按阈值；金样存取往返（指标与图）；3σ（已知分布）；拟合圆（三点 / 多点、已知圆心半径）；线性度与死区（造 1.5 µm 反向间隙、2.5% 当量误差）。

## T3 诊断运行（引擎）
- `RunRequest::bDiagnostic / bGrabOnly`；`StationRunner::runOne / publishTimeout`；`PosRequest::bDiagnostic` 经 `AssemblerPositionPort` 转进去。
- 用例（前缀 `Q6-T3`）：诊断请求回复照常、发布器零次、统计不涨、通信访问为空（假通信节点报「本方案未配置通信」）；只取帧回复带帧、流程没跑（计数节点不涨）；诊断请求等帧超时只回 Timeout 不发布；普通请求照旧发布；位置端口诊断请求不发布位置工位记录。

## T4 中枢借用
- `AsmTriggerHub::borrow / giveBack / borrower`。
- 用例（前缀 `Q6-T4`）：借出时 fire 回忙、消息点名；第二个借用者被拒；还了 fire 恢复；忙（动作在跑）时借不到。

## T5 拟合 RMS 与单图重投影
- 拟合直线、找圆插件加 `rms` 输出字段（内点；找圆圆度口径不变，见设计 Q6-R8）；工具显示名译文（tools_en.ts）。
- `CalibSolver::plateReprojection`（从 holdoutValidate 抽）。
- 用例（前缀 `Q6-T5`）：合成边加已知噪声 → rms 与噪声 σ 同量级、无噪声 ≈ 0；外点不进 rms；合成标定板图按真内参重投影 < 0.05 px、按错内参明显变大；字段声明对账（TestFieldDecl）照过。

## T6 体检作业
- `src/07适配层/PrecisionCheckJob.h/.cpp`：钩子、作业线程、逐步执行、中止、走位收尾回起点。
- 用例（前缀 `Q6-T6`）：假钩子跑 1 / 2 / 3 / 5 / 6；走位三步用假运动（记录轴位序列，结束回到起点；中途失败也回）；借不到中枢 → Error；中止在两拍之间生效；结果顺序与对象（位置）对。

## T7 界面与接线
- `src/09界面/体检/PrecisionCheckPage.h/.cpp`（B 面调机态第 4 页）；`RunWindow::setDiagPage`、`setSetupPage` 页号、覆盖页摘挂；编辑器顶栏入口；A 面装配看板两颗按钮接上（翻 TestAsmUi 断言）；组合根钩子（工位运行器、位置端口、运动、标定记录、金样目录）；报告导出（审计）。
- 用例（前缀 `Q6-T7`，子进程场景）：页面九步清单与适用性灰、一键测纯视觉项（假钩子）、导出报告文件、A 面金标巡检就地出结论、精度体检跳页；窗口不撑宽（1600）。

## T8 收尾
- 译文（界面 + 工具显示名）、术语（精度体检、金样、诊断运行）、ADR 0013（诊断运行与中枢借用）；闸门（干净重建 0 警告、全量两遍、i18n 0 / 0、节点健康）；整分支评审（两位）→ 修正 → 取舍记录 → 交接。
