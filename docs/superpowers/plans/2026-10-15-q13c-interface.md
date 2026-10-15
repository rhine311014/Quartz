# Q13c 计划：开放参数与结果

设计：`docs/superpowers/specs/2026-10-15-quartz-q13c-interface-design.md`（R1–R8）。工作树沿用 `.claude/worktrees/q13-runtime`（Q13b 收尾提交之后接着做）。
每段独立可验；用例名英文，界面场景走 AsmUiRig 子进程；先红（变异）在收尾时做。

## T1 纯逻辑：方案接口（`src/01视觉内核/SolutionInterface.{h,cpp}`）

- 类型（BOOL / INT / DINT / REAL / STRING）与名字、JSON 写法；一项 = 种类、引用、名字、类型、位号（+ 收齐时带上工位、节点）。
- 从节点附加键读 / 写 `expose`；从方案收齐全部开放项；按类型分组、组内按位号排。
- 核对：引用在不在（参数键在规格里、输出字段在算子自描述里）、类型对不对（R4 对应表）、名字撞（不分大小写）、同类型位号撞、远程工位、锁定参数、不能开放的类型（Button / Roi / 图像 / 检查项列表）。
- 改：开放一项（分最小空位号）、取消开放、改名、改位号（撞了拒）——返回改过的节点附加键（调用方经流程编辑命令写回）。
- 运行时清单：按工位给出开放结果（节点、字段、名字、类型、位号）。
- 用例：TestSolutionInterface（收齐 / 分组 / 位号分配与删一项不挪别人 / 核对各条 / 改名改位号 / JSON 往返 / 旧文件没有 expose）；TestLinkConfig 加「节点加了 expose，流程指纹不变」。

## T2 运行时抓值

- 类型与值（`ExposeKind` / `ExposeType` / 标志 / `ExposedValue`）挪进轻头文件 `ExposeTypes.h`，`RunRecord.h` 只含它（记录不拖方案层的头）。
- `RunRecord` 尾部加开放结果的值（名字、类型、位号、值、标志：有效 / 本轮算出 / 多值 / 转不了 / 越界 / 截断）；`RecordView` 同步带上（`SignalBridge` 抄）。
- `StationRunner` 加开放结果清单：**构造时从本工位流程读出**（凡是从工位定义建的运行器都有，不靠装配器每处记得注入）、`setExposedResults` 热换（锁内）；
  `runOne` 打完显示包、回复之前从结果表抄值（结果表只活在栈上）；诊断运行也抄（不发布，只回复）。
- `Solution::setNodeExposes`（核对 → 写节点附加键 → 置脏 → 审计「开放参数 / 结果」→ `exposesChanged` 回调）；`SolutionAssembler::bindSolution` 接回调：按工位重算清单热换给运行器。
- 用例：TestSolutionInterface 抄值（转换、标志、没跑到、截断）；TestStationRunner（构造时读出清单、跑一轮记录里带值、热换下一轮生效）；TestSolution（setNodeExposes 核对拒、置脏、审计、回调）；
  装配组合用例（bindSolution 后改开放标记，运行器清单换了）；TestLinkConfig「节点加了 expose，流程指纹不变」。

## T3 编辑器：开放 / 取消开放

- 「直写方案」的撤销命令 `LiveExposesCommand`（照 `LiveParamsCommand`：读 / 写经宿主给的函数，撤销只还原此刻仍等于本命令写进去的那一份）：给节点设 / 去开放标记；
  名字默认取参数 / 字段的显示名（撞了加序号），类型按 R4 推、位号取最小空位。节点只在草稿里（还没进方案）时菜单灰并说明。拷贝粘贴的节点去掉 expose。
- 工具工作区参数 / 结果页签：行右键「设为配方参数 / 设为配方结果」「取消开放」，开放了的行带标记；工具流程节点卡片带角标。
- 用例：控制器级（开放 → 节点附加键有它、撤销回去、重做回来；不能开放的类型菜单灰并说明）。

## T4 面板「配方参数和结果」

- 纯逻辑页面模型（行：类型、位号、名字、引用、值、问题）；参数值取方案里的当前值，结果值取最近一轮记录。
- 编辑器工具流程视图加一页：两张表 + 改名 / 改位号 / 删除；引用失效标红并说明。
- 用例：页面模型（分组排序、标红、值来源）；界面场景（开放一个参数和一个结果 → 两表各一行 → 跑一轮结果值上来 → 改位号撞了拒 → 窗口不被撑宽）。

## 实际与计划的差异（2026-10-15）

- T1 的「改：开放一项 / 取消 / 改名 / 改位号——返回改过的节点附加键」没有单做成纯函数：写入口收成 `Solution::setNodeExposes`（整组替换 + 只拦新问题），
  起名与分位号用 `uniqueExposeName` / `nextFreeSlot`，改哪一项由编辑器拼好新的一组交给它。
- T2 多了轻头文件 `ExposeTypes.h`、`flowResultExposes`、`exposesAuditText`；超时记录带整份清单（标志全 0）。
- T3 的命令不是流程编辑命令（画布草稿不写已有节点的附加键），是直写方案的 `LiveExposesCommand`；引用槽参数不能开放（`exposeTypesFor` 里拦，菜单、候选、核对同一口径）。
- T4 页面挂在工具流程面板的页签上（同「图像源」页），多了「添加 ▾」（工作区露不出来的布尔 / 枚举 / 文字参数与列表结果从这里开放）；
  值随记录就地更新不重建；本地试跑的值按试跑标量表抄。
- 用例：TestSolutionInterface（setNodeExposes 四条、flowResultExposes、审计文字、引用槽）、TestStationRunner、TestSolutionAssembler、TestLinkConfig、
  TestSignalBridge、TestFlowCommands（LiveExposesCommand）、TestExposePageRows（新）、TestToolFlowUi 场景 expose（新）。

- 评审之后（设计 §8）：问题带类别与身份键、`newExposeProblems`；位号 0–255；同节点重复引用；读不了的项写回保留；`exposesLostBy`；改类型（页面下拉、`setExposeType`）；
  抄值 kEmpty / kNodeFailed、NaN 与无穷；`exposesRunnableOn`；值带节点与引用；页面露出来与 `refreshWorkspace` 刷新；写函数再核权限；排队提交按行身份；
  T3 计划里的「节点只在草稿里时菜单灰」没做成菜单灰，改成开放前先 `flushSync`（改了就生效：拖进来的工具当场进方案）。
  用例另加：TestSolutionInterface 评审五条、TestFlowCommands 一条、TestStationRunner 一条、TestSolutionAssembler 一条、TestExposePageRows 两条、TestToolFlowUi 场景 expose2（新）。
- 变异之后（取舍记录 §1）：本地试跑的开放结果值抽成纯函数 `localExposedValuesOf`（按草稿名抄、交回方案名——原来交回草稿名，页面认不出草稿里改了名的那一项）；
  存活处补用例：写入不收超范围位号、运行器构造时按流程筛、值按节点认、编辑器拦重复开放与序号对不上、排着草稿时先核权限、换成空方案清页面。

## T5 收尾

- ADR 0029、CONTEXT（开放参数、开放结果、位号）、取舍记录、i18n；整分支评审（两人：正确性 / 规格与用例）→ 修正 → 变异 → 闸门（干净重建、全量两遍、i18n、节点健康、脚手架）→ DEVLOG / HANDOFF → 本地提交（不推送）。
