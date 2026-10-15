# Q12b 流程内两支并行——计划（2026-10-15）

> 设计 `docs/superpowers/specs/2026-10-15-quartz-q12b-branch-parallel-design.md`（R1–R3）。同一工作树 `.claude/worktrees/q12-perf-poc`、同一分支，从 Q12a 收尾 7549a99 接着做。
> 每段：用例先红 → 实现 → 相关用例 → 开发记录；全量在收尾跑。用例名一律英文。

## T1 基准件与正确性用例（R1）
- `src/tests/BranchParallelRig.h`（只给用例与基准）：常驻助手线程（构造时起线程、设 `tsp_thread_num`；`run(fnA, fnB)` 在调用线程跑 A、事件交给助手跑 B、等它做完；析构停线程）；
  合成图（底噪 + 十字 + 亮斑 + 直边）与三种负载（shape / blob / measure）。
- 正确性用例（常规，Debug 也跑）：自旋负载（sleep 受 15.6 ms 计时器粒度影响），串行一轮 ≥ 两份；并行时两支重叠、汇合等待与两支结束时刻对得上（评审 A-I1 起不核绝对窗口）；
  助手线程上读回的 `tsp_thread_num` 等于设的值；连续 100 轮交接不丢不重；析构限时；异常、重入、负载位置、句柄槽、方式与预算见取舍记录 §3。
- 先红（空实现）再绿。

## T2 跳过型基准与 Release 两遍（R1）
- `src/tests/TestBranchParallelBench.cpp`：对 × 方式 × 工位数，环境变量 `QZ_BENCH_FRAME` / `QZ_BENCH_RUNS` / `QZ_BENCH_STATIONS` / `QZ_BENCH_PAIRS` / `QZ_BENCH_MODES`；
  另一行量交接开销（空负载）。Release 全目标构建后跑两遍（5 MP），再跑一遍 20 MP 的 1 / 4 个工位。

## T3 真实方案的关键路径（R2）
- 无头 Release 跑 aa_corner（桌面图包解到临时目录）/ default / t1_demo 各 50 帧，取节点 avgUs；一次性脚本按连线算关键路径与理论加速比。

## T4 判定与收尾（R3）
- 报告 `docs/reference/q12b-branch-parallel-bench.md`、ADR 0025（结论与重开条件）、取舍记录、CONTEXT（如有新术语）、DEVLOG、HANDOFF；
  整分支评审两人、修正、变异、闸门（干净重建、全量两遍、i18n、节点健康）、本地提交。
