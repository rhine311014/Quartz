# Q8 计划：机台示意（2D）

> 设计 `docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md`；摸底 `docs/superpowers/research/2026-10-12-q8-code-survey.md`。
> 每个任务：先写红用例（ASCII 前缀 Q8-Tn，便于过滤；选择器用 -sf 文件名）→ 实现到绿 → 变异（每处应红、红在该红的用例上）→ 台账一行 → 本地提交。
> 闸门：全目标 0 警告；相关用例全绿；收尾前全量两遍、i18n 0/0、节点健康。

## T1 机台系几何核心 + 图幅入标定
- `AsmCalibExtra` 加 `nImageW / nImageH`；`AsmCalibCore` 标定结果填；calib.json 可选键 `size`（老文件读成 0、坏值按坏文件）；仿真组合根写真标定时带图幅。
- `AsmMachine.h/.cpp`：`AsmMachineScene`、`asmMachineScene`（视野、Mark、基线、旋转中心、说明）、`asmMachineBounds`。
- 用例：视野四角真值（N = 1 / 2 / 4）、跨轴位同点、对象 Mark、镜像角度、基线、旋转中心、目标沿用对象一个框 / 不同两个框、缺标定 / 缺图幅说明、图幅 JSON。

## T2 运控平台、机械手与机台设置
- `AsmMachineDef`（AssemblyDef 新段 `machine`，缺省不写）、校验、`setAssemblyMachine`。
- 示意加运控平台（XYθ / θXY 箭头与转向、UVW 连接点 / 轴名 / 正向 / 台面框）与机械手圆环。
- 用例：JSON 缺省不写 / 往返 / 点名 / 越界拒；`setAssemblyMachine` 各条路；三种 UVW 构型 + σ 反向；θXY 轴向；圆环。

## T3 DXF
- `AsmDxf.h/.cpp`：`asmReadDxf`（HALCON R12，点数上限，原因原文）、`asmDxfCached`（路径 + 大小 + 时刻）、`asmPlaceDxf`（y 取反、转、平移）；示意接工件外形（跟随目标质心 / 手动）。
- 用例：写一份矩形 + 圆读回、包围盒与 y 取反、摆放、坏文件 / 不存在 / 空、缓存改文件重读、中文目录。

## T4 组合根接线
- `src/10应用/AsmMachineWiring.h/.cpp`：`assemblyMachineScene`（装配上取运行时、没装配上读盘）、`setAssemblyMachineSettings`（审计）、`importAssemblyDxf`（先读得出、限大小、临时文件 + 改名、写方案、审计）。
- 用例：两条取数路同一份示意；导入成功 / 读不出不拷贝不动方案；审计行。

## T5 界面
- `AsmMachineRows`（纯函数）+ `TestAsmMachineRows.cpp`；`AsmMachineView`（自画、适配 / 缩放 / 平移 / 悬停 / 图例）；阶段板「工步 | 机台」切页与设置栏；钩子 `fnMachine / fnSetMachine / fnImportDxf`；main.cpp 与台架接线；向导藏切换。
- 用例：子进程场景 `machine`（计数、缩放平移、导入、机械手、截图、窗口实宽）。

## T6 收尾
- 译文、术语（CONTEXT.md「机台系」「机台示意」）、ADR 0015、BV 差异登记（若有）；评审前闸门；整分支两路评审；修正；裁定记录；交接。
