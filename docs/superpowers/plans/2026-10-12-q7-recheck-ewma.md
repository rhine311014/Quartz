# Q7 计划：贴后复检闭环（EWMA 偏置）

> 设计 `docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md`；摸底 `docs/superpowers/research/2026-10-12-q7-code-survey.md`。
> 每个任务：先写红用例（ASCII 前缀 Q7-Tn，便于 -tc 过滤）→ 实现到绿 → 变异（每处应红、红在该红的用例上）→ 台账一行 → 本地提交。
> 闸门：全目标 0 警告；相关用例全绿；收尾前全量两遍、i18n 0/0、节点健康。

## T1 滤波核心与引擎变量
- `AsmEwma.h/.cpp`：设置、状态、`asmEwmaUpdate`（增量写法、单次 / 总量限幅、合理范围、非有限数）、E ↔ 输出版残差换算。
- `AsmVarsData` 加 `AsmEwmaState ewma`；JSON 键 `ewma`（只在有内容时写）、老文件读成零、非有限数拒写。
- 用例：收敛到 d（经典写法对照停在 d/2）、限幅、拒收；JSON 往返、老文件、关着时文件逐字节不变。

## T2 施加：补偿第⑥步
- `AsmCompSettings` / `AsmCompensated` 加偏置；`asmCompensate` ⑥：目标点绕质心转 −B_θ、平移 −B_xy（主点、辅助点、角度）。
- 补偿节点参数加「EWMA 偏置」一组；`pipelineSettingsOf` 填；`computeFromVars` 加「加不加偏置」；补偿工步输出 biasX/Y/D。
- 用例：符号与转心（经求解核 P_raw 的变化）、开关关逐位不变、复检路径不加。

## T3 更新：复检
- `AsmRecheckTool::run`：残差按不含 B 算；判完容差后按条件进滤波、写引擎变量、记追踪子步；输出 biasX/Y/D、ewma。
- 用例：步进夹具每件贴后偏 δ，开 EWMA 30 件 B 收敛、残差趋零；闭环没收敛的那件不进；合理范围外不进；关着逐位不变。

## T4 清零与切份
- `AsmRuntime::clearBias`（落盘、审计）；`AsmCalibSaveTool` 提交时当前品种归零；读入别的品种时按标定时刻判失效（告警）；换品种切份。
- 用例：手动清零审计、标定后归零、别的品种读入归零、换品种互不串。

## T5 界面与接线
- 检查器补偿页「EWMA 偏置」只读一行 + 清零按钮；组合根 `fnClearBias`；A 面散点画 B 十字与旁注。
- 用例：子进程场景（检查器显示 B、点清零后归零且记审计；散点有 B 标记）。

## T6 收尾
- 译文、术语（CONTEXT.md「EWMA 偏置」）、ADR 0014、BV 差异登记；评审前闸门；整分支两路评审；修正；裁定记录；交接。
