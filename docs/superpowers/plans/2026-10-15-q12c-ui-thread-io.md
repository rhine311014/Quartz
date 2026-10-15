# Q12c 界面线程卸载——计划（2026-10-15）

> 设计 `docs/superpowers/specs/2026-10-15-quartz-q12c-ui-thread-io-design.md`（R1–R4）。同一工作树 `.claude/worktrees/q12-perf-poc`、同一分支，从 Q12b 收尾接着做。
> 每段：用例先红 → 实现 → 相关用例 → 开发记录；全量在收尾跑。用例名一律英文。界面改动要量窗口实宽（记忆：全屏窗口被撑出屏幕）。

## T1 先量（R1）
- 跳过型基准 `Q12c ui thread io bench`（`src/tests/TestUiThreadIoBench.cpp`）：20 MP / 5 MP 的 BMP 与 PNG `ReadImage`、`WriteImage png`、20 MB 文件 MD5、
  临时 recipes 里 N（4 / 16 / 64）条 × V（1 / 50 / 200）版的版本清单逐份 `load` 一遍（= 轮询在盘上做的事）、掩模 `ReadRegion` 一次。Release 两遍 → 报告初稿。

## T2 版本清单按路径加锁（R3）
- `TemplateVersions.cpp`：进程级「规范化清单路径 → 互斥量」登记表（仿 `AssetLock`）；`load` / `save` / `append` / `setLastBacktest` 各取一次锁（`append` 读改写在同一把锁里）。
- 用例（先红）：一条线程反复 `load`、另一条反复 `append`，N 轮内 `append` 一次都不失败、最后版本数 = 追加次数。

## T3 模板状态服务（R2）
- `TemplateStatus`：拆 `templateStatusSnapshot`（界面线程，不碰盘）与 `templateStatusRead`（任意线程，只读盘，可带缓存）；`templateStatusRows` 保留为两者组合。
- `TemplateStatusService`（界面层）：一条 IO 线程、合并请求（在途只记「欠一次」）、代号丢过期、按清单路径「修改时间 + 大小」缓存、析构限时停；`rowsReady` 投回界面线程。
  （实现时改定见设计 §2：代号只在作废时丢；缓存戳 = 在不在 + 大小 + 修改时间 + 本进程写序号，外加太新不信、读失败不信、命中满 12 次重读；同一拍的请求并成一次。）
- 两块面板（`TemplateStatusPanel`、`AsmDashboard` 模板段）与 `RunWindow`：定时器、上屏、`notifyTemplatesChanged` 只调 `request()`；共用一份结果；组合根注入快照函数。
- 用例：合并、过期丢弃、缓存命中与失效、与写并发不失败；子进程场景 tplstatus 改 `pumpUntil`；看板模板段补用例（原来没有）。

## T4 模板页盘上的图后台读（R4 第一半）——量完定：不做（20 MP PNG 读 62–91 ms；设计 §4「实现时改定」，重开条件见取舍记录 Q12c-R5）
- 控制器另起 IO 线程（不与回测作业共用）；`select` / `setImageSource` 的训练图与最近一张 NG 图后台读（连同掩模、负区域），当前帧照旧同步；`imageLoading()`；取值函数读缓存。
- 页面：`imageReady` 时补挂工具；读图期间训练与「存进训练文件夹」灰掉。
- 用例：`waitIdle` 连读图一起等；立即检查改等图；F1 两条按新阶段重排；子进程场景 tplpage / tplentry / aface2 跟着等。

## T5 训练写候选后台写（R4 第二半）
- `train()` 三段（界面线程拍快照置待定 → IO 线程 `buildCandidate` + 预算 MD5 → 界面线程开始或排队回测）；写候选失败走 `trainFinished(false)`；`stop()` / `reset()` / 析构作废在途写候选并删文件；
  `saveImageToTrainFolder` 后台写。
- 用例：写候选期间 `busy()`、作废时文件删干净、失败提示；既有训练用例按新语义等。

## T6 收尾
- 报告 `docs/reference/q12c-ui-thread-io-bench.md`（改前 / 改后界面线程停顿）、ADR 0026、取舍记录、CONTEXT（如有新术语）、DEVLOG、HANDOFF；
  整分支评审两人、修正、变异、闸门（干净重建、全量两遍、i18n、节点健康）、截图（看板模板段；T4 不做，没有「模板页读图中」）、本地提交。
