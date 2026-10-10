# Q2a 对位节点库、标定、检查器与阶段卡槽 实施计划

> 设计：`docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md`（下称「设计」）。分支 `worktree-q2-align-bface`。
> 执行：本会话逐项做（测试先行：先写用例看它红，再写实现看它绿），台账 `.superpowers/sdd/2026-10-11-q2a-align-node-library/progress.md`。
> 每项完成：全目标 Debug 构建 0 警告 + 本项用例 + 相关文件全量子集；每段（P1 / P2 / P3）结束跑全量一遍；Q2a 结束全量两遍 + 节点健康 + 整分支评审。

## 全局约束
- 回复与文档简体中文；注释 `// 20261011 ZJH …` 逐行中文；命名 m_ / s_ 前缀 + 类型前缀；文件名全仓唯一（装配侧 `Asm*`）。
- 分层：01 不含 04；09 可含 01；10 / 11 组合根。内置工具只链 quartz_assembly。
- 改了就生效（不要应用按钮）、主界面就地（不弹窗）；界面文字过翻译（`tr` / `QCoreApplication::translate`，日志与审计中文加 `// i18n: skip`）。
- 不碰用户主工作区的 `build/Debug/recipes`；一次性文件放 `.tmp_test/q2/`；DEVLOG 每次改动取 `date` 后写；HANDOFF 叠放。
- 测试：`python .tmp_test/q2/run_tests.py <前缀> "-sf=*TestAsmXxx*"`；中文 `-tc` 过滤不可用。

## P1 计算链与补偿

### T1 计算链纯函数拆分
- 新建 `src/01视觉内核/装配/AsmPipeline.h/.cpp`：`AsmWorldPoints`、`AsmCompSettings`、`AsmSolveSettings`、`AsmSolved`、`AsmJudged`、`AsmMotionOutResult`；
  `asmPixelToWorld / asmCompensate / asmSolve / asmJudge / asmMotionOut`；`computeAssembly` 改成五步组合（签名不变）。
- 用例 `TestAsmPipeline.cpp`（先红）：① 五步组合 == 旧 `computeAssembly` 逐位（N = 1 / 2 / 4 / 6，带补偿与不带）；② a0 显式取对象拍照轴位（对象分次拍、轴位不同时取点号最大的那次，写清口径）；③ 各步失败点名点号。
- 旧用例 `TestAsmCompute`、`TestAsmVsAlignEngine` 照绿。

### T2 补偿变体
- `asmCompensate`：组号（引擎变量补偿表 25 组，`AsmVars` 扩字段、旧文件只有一组时读成第 0 组）、方向四开关、N = 1 / N ≥ 6 新口径、目标补偿、八字。
- 用例（`TestAsmPipeline`）：N = 2…5 与 `applyOffsetCompensation` 逐位；N = 1、N = 6 「带补偿求得的 A」= 「真值加补偿量」解析解（< 1e-9）；方向开关逐个；组号选错（越界）报配置错；八字只收 N = 2。

## P2 节点、标定、检查器

### T3 五个工步节点 + 主干 v2 计算段 + 参数镜像
- `AsmToolsCompute.h/.cpp`：`AsmPixelToWorld / AsmCompensate / AsmAlignSolve / AsmJudge / AsmMotionOut`（参数规格、输出字段、只在生产轮跑）；删 `AsmSolve`。
- `AsmRuntime`：`setNodeParams(节点, ParamSet)` / `nodeParams(节点)` / `pipelineSettings()`（镜像，线程安全）；装配器 build 时全量灌，main 的改参回调里逐键更新（`AssemblyAssembler::noteParamChanged`）。
- 闭环对位、复检改从镜像取补偿 / 求解 / 判定参数；`precX/Y/D` 挪到判定节点。
- `AsmTrunk`：`guidePlaceSpecs` 计算段换五个节点；`trunkSteps` / 阶段板跟着；中枢「计算」读 `运动输出.axis*` 与 `对位求解.d*`。
- 用例：`TestAsmTrunk`（新结构、连线、锁定）、`TestAsmTools`（五节点各自字段）、`TestAsmTrigger`（计算动作的结果映射）、`TestAsmVsAlignEngine` **改成经主干「计算」动作**并补比 C.dY（M7）、`TestAsmLoop`（改判定节点精度 → 闭环用新值）、`TestAsmDemo`（生成器重写演示文件）。

### T4 标定存储 v2
- `AsmCalibStore`：键「相机/用途」、存像点 / 轴位 / 求精 / 评价 / 时刻；读 v1 迁移；`calibFor(position)` 按位置的相机与用途取。
- `AsmStepCore::computeFromVars` 改用新键。
- 用例 `TestAsmVars`（往返逐位、v1 迁移、改位置名不丢、两位置互换名字不串）。

### T5 φ 与标定三节点 + 动作 6
- `AsmCalibCore.h/.cpp`：`phiFromHomography`（极分解）、`calibWalkPlan`（走位序列 + 求精）、`solveCalib`（九点 + φ + 求精 + 评价）。
- `AsmToolsCalib.h/.cpp`：`AsmCalibWalk`（复合，子步进追踪）、`AsmCalibSolve`、`AsmCalibSave`；`AsmAction::Calibrate = 6`、`doCalib`、主干标定段、阶段板「标定」列、动作条「标定」按钮。
- PLC 命令字 6、错误码 14 `CalibFailed`。
- 用例 `TestAsmCalib.cpp`：φ（旋转 / 镜像 / 缩放）；仿真平台（走到率 1.0）标定 → H、B 与真标定吻合；带噪声 σ = 0.05 px → B ≤ 0.05 mm；标定后全流程收敛；没有对象位置的相机报配置错；PLC 命令 6 一轮。

### T6 运动握手第 0 相 + 加固
- `AsmPlcMotion`：抬请求前等到位回 0（M1）；`AssemblyDef` 校验基址上界；数据目录工位名过滤；中枢 `onReply` 核请求号（M11）。
- 用例 `TestAsmMotion`（到位残留 1 → 先等清 0；超时报运动超时）、`TestAsmDef`（基址越界）、`TestAsmTrigger`（错号回复丢弃）。

### T7 胶囊与重放
- `AsmRuntime::noteCapsule / capsule / replay`；`AsmReplay.h/.cpp`（每种节点的胶囊格式与重算）。
- 每个计算工步与标定求解在生产轮里打胶囊。
- 用例 `TestAsmReplay.cpp`：五个计算节点 + 标定求解：参数不变重放 == 在线（逐位）；改补偿组 / 精度后重放按新值；拍照 / 闭环 / 走位重放返回「不能重放」。

### T8 检查器界面 + 阶段板加固
- `src/09界面/装配/AsmInspector.h/.cpp`：名称与锁、说明、上次输入输出表、附加内容、重放与差异、最近改动（审计）；调机态右栏装配工位多一页「检查器」。
- 钩子 `AssemblyHooks` 加 `fnCapsule / fnReplay / fnAudit`；main 接上。
- 阶段板：节点开始即亮「进行中」（M5）；卡片回调后不再碰可能已删的对象（M8）；装配告警显示在动作条下（M2 后半）。
- 用例：`TestAsmBoardRows`（检查器纯函数：胶囊 → 表格行、差异）、`TestAsmUi` 子进程场景 inspector（选工步 → 重放 → 差异为空；改参 → 差异出现）。

## P3 阶段卡槽

### T9 拍照阶段 + 影响回复卡槽
- 内置节点 `AsmShotPhase`（位置工位用，参数 `phase` 临时下发，输出 `target/object/recheck` 布尔）；端口按请求下发 `phase`。
- `AssemblyDef.slots[]`（校验：阶段 1 / 4、位置存在、挂法）；`AsmSlots.h/.cpp`：把卡槽挂进位置工位（接 Mark、`imageFrom`、阶段 4 前加门）、摘除。
- 端口：位置工位本轮判 NG（有卡槽 NG）→ 回失败并带原因；拍照定位点名卡槽。
- 用例 `TestAsmSlots.cpp`：挂载结构；阶段 1 卡槽 NG → 拍对象动作回 NG 点名；阶段 4 卡槽只在复检时跑；摘除后位置工位恢复原样。

### T10 只记录卡槽
- 记录工位生成 / 删除（随卡槽与位置表）；端口拍某位置时顺带上膛它的记录工位（不等结果）。
- 用例：只记录卡槽 NG → 动作 OK、记录库有一条 NG；删位置时记录工位跟着删；一台相机两个位置各有记录工位时各收各的帧。

### T11 卡槽界面 + 自动连接提示与审计 + 位置表两处（M10）
- 阶段板卡槽区：「＋」→ 工具目录选工具 → 位置下拉 → 挂法开关；卡片显示挂法与本轮结论；删 / 改挂法；改动经组合根（同改位置表：改方案 → 全量重装）。
- 顶栏提示与审计（§5.3 第 4 条）。
- 位置表：中枢忙被拒后改动不丢、停手计时重启；删一行要「再点一次确认」（按钮变色 3 s，不弹窗）。
- 用例：`TestAsmUi` 场景 slot（加卡槽 → 方案里位置工位多了节点 → 跑一轮卡片显示结论）；`TestAsmBoardRows`（卡槽卡片文字）。

### T12 收尾
- 内置工步显示串进 `tools_en.ts` 的导出（M6）；`CONTEXT.md` 补术语（检查器、重放、标定走位、卡槽挂法、拍照阶段、补偿组）；ADR 0008「标定按相机 × 用途」。
- 闸门：全目标 0 警告、全量两遍、节点健康（演示方案）；整分支评审（子代理，报告存台账目录）→ 一轮修正 → DEVLOG / HANDOFF → 退出工作树、本地合并 → 开 Q2b。
