# Q7 设计：贴后复检闭环（EWMA 偏置）

> 依据：桌面《机器视觉探索.md》§2.3「贴后复检闭环（EWMA）」（公式、符号、生效位置、存法、保护、缺省关）、§6.2 路线表 Q7 行（验收：系统偏差 d 收敛到 d，不是 d/2）、§6.4（`EWMAFilter` 公式改为增量写法、缺省关、按工位 × 品种存）、决策 D3（做，缺省关）。
> 代码摸底：`docs/superpowers/research/2026-10-12-q7-code-survey.md`（行号以 Q6 分支尖 6472907 为准）。
> 用户 10-11：「直接从Q2开始开发到Q16不是Q10」——中途不停不问，裁定记台账，Q16 结束一次交用户测。
> 分支 `worktree-q7-recheck-ewma`，从 `worktree-q6-precision-check` 的 `6472907` 开（Q3–Q6 还没合进 main）。术语以 `CONTEXT.md` 为准。

## 0. 范围

做：

1. **滤波核心**（`src/01视觉内核/装配/AsmEwma.h/.cpp`，纯逻辑）：
   - $\mathbf{B}_k = \mathbf{B}_{k-1} + \lambda\,\mathbf{E}_k$（增量写法；不用原稿的 $(1-\lambda)\mathbf{B}+\lambda\mathbf{E}$——配补偿后的残差只收敛到 $\mathbf{d}/2$）。
   - 保护：单次更新逐轴限幅、总量逐轴限幅（截了要说）；$|\mathbf{E}|$ 超出「合理范围」、非有限数不进滤波（说原因）。
2. **口径**（全部在平台坐标系、BV 标准方向：X 右、Y 下、D 顺时针为正；mm / °）：
   - $\mathbf{E}$ = 实际 − 理想。对位求解的原始产品偏差 $\mathbf{P}_{raw}$ = 目标 − 对象，所以 $\mathbf{E} = -\mathbf{P}_{raw}$；复检对外的残差（结果表 dX/dY/dD、PLC 结果块、看板散点）照旧是输出版 $\mathbf{P}_{out} = \mathbf{s}\odot\mathbf{P}_{raw}$，换算 $\mathbf{E} = -\mathbf{s}\odot\mathbf{P}_{out}$。
   - $\mathbf{B}$ 存 $\mathbf{E}$ 的口径；施加时目标整体做「−B」：绕目标点质心转 $-B_\theta$、再平移 $-B_{xy}$（`align::rotateShiftDeg`），对象最后落在「理想 − B」。
   - **复检算残差时剔掉 B（只剔 B，其余补偿照加）**：「理想」= 含人工补偿、不含 B 的目标。否则 $\mathbf{E}$ 恒等于 $\mathbf{d}$，B 线性发散。推导：瞄准 理想 − $\mathbf{B}_{k-1}$，实际落在瞄准 + $\mathbf{d}$，$\mathbf{E}_k = \mathbf{d} - \mathbf{B}_{k-1}$，$\mathbf{B}_k \to \mathbf{d}$。
3. **施加**：`asmCompensate` 加第⑥步（在⑤目标补偿之后）。唯一汇合点：计算动作的补偿工步、闭环、复检、重放都经它；`AsmCompSettings` 加偏置字段，`pipelineSettingsOf` 按开关从引擎变量填；复检调 `computeFromVars` 时传「不加偏置」。补偿工步的输出加 `biasX/biasY/biasD`（这一次加上的 B）。
4. **更新**：在 `AsmRecheckTool::run` 判完容差之后（同一轮能读「闭环对位.ok」、记追踪子步、本轮 `finishRun` 落盘）。进滤波的条件：开关开、复检算出了残差、这一轮若跑了闭环则闭环判 OK（没收敛的那件放的不是瞄准点）、$|\mathbf{E}|$ 在合理范围内、数是有限的。**超出复检容差但在合理范围内的照进**（Q7-R3）。复检输出加 `biasX/biasY/biasD`（更新后的 B）与 `ewma`（这一件进没进滤波）。
5. **存**：引擎变量 `AsmVarsData` 加 EWMA 段（B、更新次数、最近一次 E、最近更新时刻、对应的标定时刻），按工位 × 品种落盘（`<品种>.vars.json` 的 `ewma` 键，老文件读成 B = 0），重装不丢、换品种切到那个品种的那份。
6. **清零**：
   - 手动：检查器补偿页「EWMA 偏置」一行旁「清零」，经组合根钩子 → `AsmRuntime::clearBias`（落盘、记审计）。
   - 重新标定：`AsmCalibSaveTool` 提交标定时当前品种的 B 归零；别的品种在切进来（读入）时比「B 对应的标定时刻」与装配标定库里最新的标定时刻，旧了就归零并留告警。
7. **设置**：补偿节点参数加一组「EWMA 偏置」：开关（缺省关）、λ（0.2，0.01–1）、合理范围（0.5 mm / 0.5°）、单次限幅（0.02 mm / 0.02°）、总量限幅（0.1 mm / 0.1°）。改了就生效（参数镜像）。B 本身是引擎变量，不是参数。
8. **记录与显示**：每件复检在复检工步下记追踪子步（进了：E、B 前 → 后、截了说；没进：原因）；检查器补偿页显示 B（只读一行）与清零；A 面散点在「不补偿时会落的位置」画 B 的十字（$-\mathbf{s}\odot\mathbf{B}$，XDPY 平台再翻 Y——即 `asmEwmaBiasAsResidual`，与散点同口径；20261012 整分支评审 B-M11 补注），旁注 B 与件数。

不做（记明白）：

- BV 兼容模式里的开法：兼容模式本身在并行线上；ADR 里登记「开了 PLC 收到的目标轴位与 BV 不同」，进「与 BV 差异登记表」。
- 贴合时刻（破真空）的高帧率测量：Q6 第 9 步手工录入；EWMA 只用复检那一拍。
- 机械手装配的 EWMA：Q9 做机械手时按同一套口径接（偏置在机械手位姿上）。

## 1. 裁定（开工前定的；执行中新增的记台账）

- **Q7-R1 增量写法 + 复检剔掉 B**：$\mathbf{B}_k = \mathbf{B}_{k-1} + \lambda\mathbf{E}_k$，$\mathbf{E}$ 在复检里按不含 B 的理想位置算 — 两者缺一都不对（经典写法收敛到 d/2；不剔 B 线性发散） — 代价：复检、计算两条路的补偿口径不同（复检少一个 B），检查器上要说清。
- **Q7-R2 B 施加在目标侧、绕目标质心转**（不放进人工补偿组、不放对象侧） — 对象侧 N = 2…5 照 BV 补完把点角度清 0、口径是「产品坐标系」，与 $\mathbf{E}$ 的平台口径不同；目标侧只有平移的⑤，把 B 混进人工的目标补偿会让界面上的人工值被自动改 — 代价：一个转心约定（目标质心）；对位求解刚体路径以对象质心为转心，对齐后两者一阶一致，用例核。
- **Q7-R3 超容差照进滤波，只拦「合理范围」外的**：§2.3 原文「复检判 NG……不进滤波」照字面做，偏差一旦大于复检容差就永远修不回来（每件都 NG、B 永不更新）——这里把「判 NG」读成「复检没测成 / 闭环没收敛」，超容差而在合理范围内的照进 — 代价：真坏件（随机大偏差）也会进，靠合理范围与单次限幅挡。
- **Q7-R4 缺省关**：关着时计算结果与 Q6 逐位相同（`TestAsmVsAlignEngine` 口径），引擎变量文件多一个 `ewma` 键（全零）——**只在开过、B 非零或有过更新时才写**，关着的工位文件逐字节不变。
- **Q7-R5 重放用此刻的 B**（与「此刻的参数与补偿量」同口径）：B 每件都在变，补偿工步的重放与在线结果会差这一件的 B 增量 — 代价：重放看不到当时的 B（胶囊里有当时这一步的输出 bias 字段可对照）。
- **Q7-R6 标定后其它品种按时刻判失效**：标定库按工位存、不分品种，提交点只碰得到当前品种的引擎变量；其它品种在读入时比时刻 — 代价：一个品种从没切回来，它的旧 B 就一直躺在文件里（用不上，不影响）。

## 2. 接口

- `AsmEwma.h`：`struct AsmEwmaSettings { bool bOn; double dLambda; align::Pose range, step, max; }`、`struct AsmEwmaState { align::Pose poseBias; int nUpdates; bool bHasLast; align::Pose poseLastE; qint64 nUpdatedMs; qint64 nCalibTsMs; }`、
  `AsmEwmaStep asmEwmaUpdate(const AsmEwmaState& s, const align::Pose& poseE, const AsmEwmaSettings& set)`（返回新状态、进没进、截没截、原因）、`align::Pose asmResidualToE(const align::Pose& poseOut, const align::AxisSign& s)` 与反向的显示换算。
- `AsmCompSettings` 加 `bool bBias = false; align::Pose poseBias;`；`AsmCompensated` 加 `align::Pose poseBiasUsed;`。
- `computeFromVars(rt, pOut, pDetail, pJudged, bool bApplyBias = true)`；`pipelineSettingsOf` 读补偿节点的 EWMA 参数、从 `AsmVarsData::ewma` 填偏置。
- `AsmRuntime::clearBias(const QString& strWho, QString* pErr)`；`AssemblyHooks::fnClearBias(station, *err)`。

## 3. 用例（先红）

- 核心：增量写法收敛到 d（30 件内误差 < 1%），对照经典写法停在 d/2；单次 / 总量限幅；合理范围外、非有限数不进。
- 管线：⑥步平移、转动的符号与转心（B = (0.1, 0, 0) → 求解出的 P_raw 少 0.1；B_θ → 角度少 B_θ，平移一阶不变）；开关关时目标点逐位不变；复检不加 B。
- 引擎变量：EWMA 段往返、老文件读成零、关着的工位文件逐字节不变、非有限数拒写。
- 闭环验收：步进夹具（AsmStepRig + 场景端口），每件在贴合之后、复检之前额外偏 δ（造「贴后偏移」），开 EWMA 跑 30 件：B 收敛到「不补偿时的复检残差」、残差趋零；关 EWMA 结果逐位不变。
- 清零：手动（审计、落盘）、标定后当前品种归零、别的品种读入时按时刻归零；换品种切份。
- 界面：检查器显示 B 与清零；散点画 B（子进程场景）。
