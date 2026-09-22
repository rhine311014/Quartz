# 验收记录 — SM 形状匹配升级（通用形状模型 / 掩模与负区域 / 模型检视 / `--eval` 评测）

> 2026-09-08 ZJH。设计：[`docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`](superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md)（`325e4b9`，资产表订正 `e959433`）；计划：[`docs/superpowers/plans/2026-09-07-quartz-sm-generic-shape-model.md`](superpowers/plans/2026-09-07-quartz-sm-generic-shape-model.md)（`e959433`，12 任务 P1/P2/P3）。
> 执行方式：subagent-driven-development，Task 1–11 逐个（P2/P3 有两处零文件重叠的并行）执行——实施 → 按路径限定打包 diff → 评审 → 裁定 → 修复轮/定向复审 → 记台账，Task 12（本记录）收尾。台账原文：`.superpowers/sdd/2026-09-07-quartz-sm-generic-shape-model/progress.md`（含 `task-N-brief.md` / `task-N-report.md` / `shared-conventions.md` / `review-*.diff`）——该目录不入库、收尾后会删除，**本记录是这些裁定在仓库内的唯一留痕**，故裁定按原文逐条转录，不改写、不美化。
> 与另一会话的 U1-c 在同一 `main` 上并行，全程 `git add <具体路径>` + `git commit -- <路径>`（起因见 §3 事故 E2）。
> **2026-09-08 更新（全分支终审修复波，唯一一波）**：终审结论 **With fixes**，其 Important（I1/I2/I3）与 M2 已修完，裁定见 **§3.4**；**§5 的全部数字随之整体重跑并替换**（修复前那一版已失效，尤其是「crosses 经典 10%」与「通用更准」两条结论已被撤销），另新增 **§5.3.1 复现性核对**；§7 的遗留清单按终审 triage 归并（DROP 的不再列出）。
> **2026-09-08 再更新（收尾微轮 C1–C6；不是第二次终审修复波，修的是定向复审 Approved 之后自己新提的 4 条遗留）**：评测按 `set_system('seed_rand')` 播种（裁定 **C-1**，见 **§3.5**）、经典评测引擎补与通用侧 `validate` 对等的钳制与 `polarity` 校验、「检视」读完 `.model.json` 立刻关句柄、算子 `train()` catch 清理 `.tmp` 并订正「原子」措辞、`maxClutter` 补 tip。**§5 全部数字随播种后重跑再次整体替换**；**§5.3.1 整节重写**——跑间噪声的归因由「HALCON 内核复算抖动」**订正**为「`AddNoiseWhite` 用 HALCON 未播种的随机源」，并给出播种后连跑两次「除墙钟耗时列外逐字节相同」的实测证据；§7.1 删去本波修掉的三条。

> **2026-09-08 三更新（后续波 W1/W2；不是终审修复波，也不是收尾微轮）**：用户 20:57 对 §5.5/§7 里挂着的待决项批「全做」，控制端拆成 W1（代码：门槛下放逐用例、`compareToClassic`、`seedRounds` 多种子多轮、出错 `find` 的耗时剔除、三份资产事务提交）与 W2（W2-0 收 W1 评审的 1 Important + 4 Minor；W2-1 定门槛值；W2-2 重跑；W2-3 记录）。裁定见 **§3.6**（Ruling W1-1 / W2-1）。**§5 的全部数字随之第三次整体替换**——这次变的是**样本量**（`seedRounds: 3`，合成样本 280 → 840），收尾微轮那一版（1 轮）不保留，逐项对照见新增的 **§5.3.1（五）**；§5.5 从「建议门槛（待用户裁定）」改写成「已采用的门槛」；§7.1/§7.2 删去本两波做掉的四条。

> **2026-09-08 四更新（后续波 W3/W4，本切片收口）**：W3 用一次性驱动程序把 **§6 的 19 条人工验收全部跑了一遍**（✅ 16 / ❌ 1 / 需真人 2，截图 9 张随 W4 入库），并暴露三条产品缺陷 **D1–D3**（§7.1）。W4 做三件收口：**W4-1** 按裁定「门槛必须与它评判的那次跑同源」重推 `gates`（`board` 的假红随之消失，**用例参数一个字节没改**，§5.5 有逐键收紧/放宽的统计）；**W4-2** 在独立配置里跑「显式钉死对比度」三变体诊断 `printer_chip`，结论是**真差距、不是自动对比度估计的锅**，主配置**不采纳**那组值（§5.4）；**W4-3** 把 W3 的结果原样并入 §6（**预期文案不改软**）。裁定见 **§3.7**（Ruling W4-1/W4-2/W4-3）。**§5 的数值列在本波第三次重跑里逐位复现，没有再次替换。**

## 1. 结果一览

| 项 | 值 |
|---|---|
| 路线 | **A**（同一插件 `quartz_tool_shapematch` 原地升级，不新增节点类型）+ **M1**（编辑器复用 ROI 在图编辑链，加一层「区域编辑会话」）+ **E1**（评测模块在 `src/10应用/评测/`，`quartz.exe --eval`） |
| 阶段 | P1 算法核心（Task 1–5）@ `59778a8` → P2 掩模与界面（Task 6–9）@ `b121677` → P3 评测与验收（Task 10–12）@ 本次提交 |
| 新增/改动的测试文件 | 新增 `TestShapeMatchGenericApi.cpp`、`TestShapeMatchMask.cpp`、`TestShapeMatchMulti.cpp`、`TestRegionEdit.cpp`、`TestEvalCore.cpp`、`TestEvalRunner.cpp`；改动 `TestShapeMatch.cpp`、`TestPropertyModel.cpp`、`TestHeadless.cpp`、`TestViewGeometry.cpp` |
| 全量用例（**后续波 W2 后实测**） | `total=237 passed=237 failed=0`（**3530 断言**，1 skipped），不排除任何文件。后续波 W4 收口时再跑一次是 `total=238 passed=238 failed=0`（3543 断言，1 skipped）——多出来的那一条不是 SM 的，是并行会话当时在工作区里未提交的 `TestViewGeometry` 新用例，如实记下免得下次对不上号。`-sf=*TestEvalCore*` 5/5（321 断言）、`-sf=*TestEvalRunner*` 2/2（46 断言）。以下为收尾微轮当时的记录，保留备查：`total=230 passed=230 failed=0`（3331 断言，3 skipped）——**排除 `TestImageSource`**：另一会话正在改那个文件，其当前版本会挂死（`-sf=*TestImageSource*` 3 分钟无输出，他们 19:17:30 启动的 `quartz_tests` 进程 CPU 仅 0.03 s 卡住至今）。与本轮无关：同一个可执行文件排除该文件后全过，`-sf=*TestEvalRunner*` 也照常 2/2。按 Global 8 只断言 `failed=0` |
| 评测（本记录 §5） | `quartz.exe --eval evals/shapematch/halcon_sets.json`，9 个 HALCON 示例图集 × 2 引擎 = 18 行、**1912 次查找**，**退出码 2**。**后续波 W4 之后未过的只剩一条**：`printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080`——**真差距**（净差 3 个样本），W4-2 把两条引擎的对比度显式钉成同值后差距**不但没消、还扩到 5 个样本**，已排除「自动对比度估计路径不同」这个解释，根因转算法侧（§5.4 printer_chip、§7.2 第 7 条）。W2 那次另有一条 `board 检出率 46.56% 低于门槛 54.00%`，**W4-1 按「门槛由它评判的那一次跑自己推出来」重推门槛后消失**——消掉的是口径断层，**board 的实测一个数没动**（§5.5）。**全程未调参凑绿**：九个用例的 `params` 自 W2 起一个字节没改。**§5 全部数字是「3 轮种子」重跑**（`seedRounds: 3`，合成样本 280 → 840），前后共跑三次、数值列**逐位复现**（§5.2、§5.3.1（三）） |
| 人工验收（本记录 §6） | 19 条 P2 运行时验收项由后续波 W3 用一次性驱动程序全部跑过：**✅ 16 · ❌ 1 · 需真人 2**（另加 T8-1 重入闸 ✅，是第 20 行、不计入）。其中 1/5/12 带附条件、2/13/14 各有一半需真人。截图 9 张随 W4 入库（`docs/images/sm-accept-0*.png`）。**暴露 3 条产品缺陷 D1–D3**（重训失败界面无提示 / `DisplayPack` 无错误文本字段 / 掩模盖满训练域静默失败），已记为 §7.1 的 FIX-LATER，**验收项的预期文案原样未改**（裁定 W4-3） |
| 评审结论 | Task 1–11 全部 Approved / review clean（Task 1/2/3/6/8/11 各经一轮修复轮后复审通过）；opus 评审 4 次（Task 3/6/8/11），其余 sonnet。**全分支终审：With fixes**（0 Critical / 3 Important / 8 Minor），Important + M2 已在终审修复波修完，见 §3.4 |
| 控制方裁定 | 计划期 R1–R10（10 条）+ 执行期 20 条（P1–P3、E1/E3、T2-1/T2-2、T3-1..3、T4-1..3、T6-1/T6-2、T8-1/T8-2、T10-1、T11-1/T11-2）+ 终审修复波 2 条（F-1/F-2）+ 1 起控制方自身事故（E2），逐条转录于 §3 |
| 本切片提交范围 | `20eb226`..`a79ac86` 共 21 个任务提交（含修复轮与跟进）+ 若干 docs 提交（`387c23b`、`705ca80`，以及 Task 12 的 `e68fe60`/`5735f81`/`a03cc4e`）+ 终审修复波 3 个提交（见 §2 末两行） |

---

## 2. 任务与提交表

提交号与主题取自 `git log`，评审结论取自台账；**顺序按提交时间**（P2/P3 有两处并行，故任务号不严格递增）。

| 任务 | 提交 | 主题 | 评审 |
|---|---|---|---|
| — | `325e4b9` | `docs(tools)`: SM 形状匹配升级设计 | — |
| — | `e959433` | `docs(tools)`: 实施计划（12 任务，P1/P2/P3）与 spec 资产表订正 | — |
| **T1** 钉 HALCON 行为 | `20eb226` → `92a8e44` | 通用形状模型的下标/hom_mat_2d/写读保留/超时码/多边形参数；修复轮 1：HALCON 偏差注释标签 | sonnet：spec ✅，Approved with 1 Important + 2 Minor → 修复轮 1 后 haiku 定向复审 clean |
| **T2** 参数补齐 | `f8351e5` + `b420042` → `1758ab0` | 缩放/多实例/原点/负区域/对比度三键与区间校验；`TestPropertyModel` 期望值跟进；修复轮 1：`fromSet` 事务式赋值 | sonnet：spec ✅，Approved；1 Important（`fromSet` 半成品状态）+ 3 Minor → 修复轮 1 后复审 clean |
| **T3** 算子迁移 | `d4e6d88` + `821844d` → `b2fcbee` | 训练域/原点/缩放/多实例/基准系含尺度/资产文件/旧版处理；`TestHeadless` 改 `.gshm`；修复轮 1：加载路径原点断言、恢复被删注释、健壮性 | **opus**：spec ✅，Approved；2 Important + 11 Minor（7 条随修复轮）→ 修复轮 1 后 sonnet 定向复审 clean |
| **T4** 掩模/负区域契约 | `479844f` → `6516fec` | 轮廓不进掩模、杂波剔除、越界/空/相交报错；裁定修复：#8515 译成中文相交文案、越界用例按 `clip_region` 构图 | sonnet：spec ✅，Approved；0 Important + 2 Minor |
| **T5** 多实例/超时 | `59778a8` | 多实例排序/个数判定/超时/叠加契约 | sonnet：spec ✅，Approved；1 Minor（控制端核实 `timeout` 单位为毫秒，非缺口） |
| — | `387c23b` | `docs`: HANDOFF 记 P1 结项（**含事故 E2 卷入的 11 个 U1-c 文件**，见 §3） | — |
| **T6** HalconView | `1b1bc25` → `6e1cb2c` | 静态底图/编辑区域叠显/静态叠加/多边形 drawing object；修复轮 1：clear 清静态态、空区域即清除、去掉头文件 `#undef`、补日志 | **opus**：spec ✅ but Needs fixes；4 Important + 5 Minor + 3 条运行时项 → 修复轮 1 后 sonnet 定向复审 clean |
| **T7** 预览条区域编辑条 | `02ef955` | 形状/顶点数/新图形/加入/撤销/清空/完成/取消 | sonnet：spec ✅，Approved；0 Important + 4 Minor + 1 条运行时项 |
| **T8** 区域编辑会话 | `25f3b8e` + `7a9fbf1` → `07d9909` | `RegionEditSession` + 编辑器掩模/负区域会话；裁定 T8-1 重入闸；修复轮 1：落盘前裁到图幅、闭合多边形用例 | **opus**：spec ✅，Approved；3 Important + 8 Minor → 修复轮 1 后 sonnet 定向复审 clean |
| **T10** 评测纯逻辑 | `0044837` | 配置解析、合成变换解析真值、CSV/汇总/门槛 | sonnet：spec ✅，Approved；0 Important + 4 Minor |
| **T9** 模型检视 | `b121677` | 参考图叠显轮廓/训练域/掩模/负区域并回显估计对比度 | sonnet：spec ✅，Approved；0 Important + 2 Minor；GUI 渲染转 §6 人工验收 |
| **T11** 评测引擎与 `--eval` | `09cb8b5` → `a79ac86` | 经典内联/通用真插件引擎、主循环、`quartz --eval`；修复轮 1：合成图按用例只做一次并守异常、`--eval=` 形式、HALCON 初始化失败退出码 1 | **opus**：spec ❌ Needs fixes；3 Important + 12 Minor → 修复轮 1 后 sonnet 定向复审：Important 全部 ADDRESSED，仅 Minor 遗留 |
| — | `705ca80` | `docs`: HANDOFF 记 P2 结项与 P3 进度 | — |
| **T12** 图集配置/报告/文档 | `e68fe60` + `5735f81` + `a03cc4e` | `evals/shapematch/halcon_sets.json`、`.gitignore`、本记录、README、HANDOFF、DEVLOG | 全分支终审在本任务之后派发 → **With fixes** |
| **终审修复波**（唯一一波，2026-09-08） | `83b39a9` | `fix(app)`：经典基线补 `polarity`/`minContrast`（I1）、`NumMatches` 与通用对等（I3）、CSV 补 `errScale`（M2）+ 两个测试文件同步 | 定向复审由控制端在本波之后派发 |
| **终审修复波** | `2b0eb43` | `fix(tools)`：三份模型资产改「先写 `.tmp` 再改名」原子写盘、「检视」补 `.model.json` 缺键校验（I2 的两半） | 同上 |
| **终审修复波** | `95870bc` | `docs(tools)`：评测重跑 + 复跑核对、本记录 §1/§2/§3.4/§5/§7 更正、README CSV 列说明、spec 两处勘误、DEVLOG/HANDOFF | 同上 |
| — | `1b4b68d` | `docs`：HANDOFF 记 SM 结项（定向复审 Approved、遗留与待决事项） | — |
| **收尾微轮**（C1–C6，2026-09-08） | `ca8fd49` | `fix(app)`：评测 `seed_rand` 播种（裁定 C-1）、经典引擎参数钳制与 `polarity` 校验、算子 catch 清理 `.tmp` 与注释措辞订正、`maxClutter` tip；`TestEvalRunner` 补一条钳制/校验用例 | 复审由控制端在本轮之后派发 |
| **收尾微轮** | `df7e9d4` | `docs(tools)`：播种后评测重跑 + 连跑两次逐字节核对、本记录 §1/§2/§3.5/§5/§7/§8 更正、spec §4.3 勘误落地、DEVLOG/HANDOFF | 同上 |
| **后续波 W1**（2026-09-08 晚，裁定 §3.6） | `c4c9641` | `feat(app)`：评测门槛下放逐用例 + `compareToClassic`、`synthetic.seedRounds` 多种子多轮、出错 `find` 的耗时剔除（CSV 补 `error` 列，22 列）；`TestEvalCore`/`TestEvalRunner` 同步 | 评审在 W1 之后派发，其 1 Important + 4 Minor 由 W2-0 收口 |
| **后续波 W1** | `aead740` | `fix(tools)`：形状匹配三份资产**事务式**提交（先全写 `.tmp` 再集中改名，中途失败删正式 `.model.json`）；`TestShapeMatch` 补失败注入用例 | 同上 |
| **后续波 W2-0** | `28543ef` | `fix(app)`：「不劣于经典」三条比较抽成 `EvalReport::compareToClassic` 纯函数 + 5 组边界用例；每轮 reseed 改用本用例的 `seed`；算子两处注释/文案订正（`pJsonRemoved` 分叉文案、`Q_ASSERT` 钉住 json 排最后） | 复审由控制端在本波之后派发 |
| **后续波 W2-1/2/3** | `2af9f24` | 门槛定值写进 `evals/shapematch/halcon_sets.json`（逐用例 + 全局兜底 + `seedRounds: 3` + `metal-parts` 的 `compareToClassic:false`）、3 轮重跑 ×2、本记录 §1/§2/§3.6/§5/§7 与 README/spec/HANDOFF/DEVLOG | 同上 |
| **后续波 W3**（人工验收） | 无提交 | 用一次性驱动程序 `.w3accept/`（跑完已删）走完 §6 的 19 条：✅ 16 / ❌ 1 / 需真人 2，产出 9 张截图与 3 条产品缺陷 D1–D3。`src/` 一个文件未改、零 `git add` | — |
| **后续波 W4**（收口） | `de39b8f` | 门槛按同源重推（W4-1）、`printer_chip` 对比度三变体诊断（W4-2，结论「真差距」，主配置参数未改）、W3 的 19 条并入 §6 + 截图入库（W4-3）、README 门槛公式一段、本记录 §1/§2/§3.7/§5/§6/§7 与 HANDOFF/DEVLOG | 复审由控制端在本波之后派发 |
| **收尾微轮 · C2** | `fae902e` | `FlowEditController::beginInspect` 读完 `.model.json` 立刻 `close()`——实现时另一会话正在同一个 `FlowEditController.cpp` 里改「图像源浏览…」且尚未提交，路径形式提交会把对方未完成的改动卷进来（事故 E2 的形态），故实现者未提交；控制端随后用 `git diff -U0` 只摘出这 7 行做成补丁 `git apply --cached` 后单独提交，对方改动原样留在工作区 | sonnet 复审 Approved（0 Important，1 Minor：本记录与 HANDOFF 曾把 C2 记成未提交，已订正） |

---

## 3. 裁定表

### 3.1 计划期裁定（写代码前已定，执行时不再讨论；逐条转录自计划「计划期裁定」表）

| # | 裁定 | 依据 |
|---|---|---|
| R1 | 新模型文件后缀 `.gshm`；`modelFile` 以 `.shm` 结尾视为旧版：有参考图自动重训（写同 stem 的 `.gshm`），无参考图 ConfigError 文案含「旧版」 | spec §10 |
| R2 | `maxClutter` 缺省 **0.1**（HALCON 缺省 0.0 是关闭态占位，开启负区域后 0.0 等于「一丝杂波都不行」；示例脚本 `find_shape_model_clutter.hdev` 用 0.09/0.18） | spec §4.3 留给 spike 的 V5 |
| R3 | V2 成立：训练后 `get_generic_shape_model_param` 直接返回 `'auto'` 参数的估计值，加 `_param` 后缀取设定值（文档 get_generic_shape_model_param 原文） | 文档 |
| R4 | V3：超时错误码 `H_ERR_TIMEOUT = 9400`（HErrorDef.h:2929）；`timeout` 单位毫秒，`'false'` 关闭 | 文档 + 头文件 |
| R5 | V5：`clutter_contrast` 缺省 `'auto'`（接受 auto）；HALCON 缺省 `max_deformation=0`、`greediness=0.9`、`max_overlap=0.5`、`subpixel=least_squares` | 文档 |
| R6 | 多边形：初始顶点数由界面下拉选（4/6/8/12），不依赖 V4（能否交互加点）；V4 成立时是额外福利 | spec §3.2 V4 兜底 |
| R7 | 结果选择器：用整数下标（0 起）取单实例；Task 1 用 `'all'` 与下标 0 交叉核对一次 | spec §5.3 |
| R8 | 模型轮廓在**设完原点之后**再取（`GetShapeModelContours(1)`），保证与 `hom_mat_2d` 同一原点；`.contours.hobj` 也存这份 | HALCON 文档：contours relative to origin |
| R9 | `PropertyPanel` 没有「只读单键」能力：`maskFile/clutterFile` 与 `refImage/modelFile` 一样是可编辑 Text，手改路径的后果与手改 `refImage` 相同（读不到就训练失败报文案） | 探索结论 |
| R10 | 界面（P2）无法用 doctest 构造 QWidget（`TestMain` 是 `QCoreApplication`），P2 的自动测试只覆盖 `RegionEditSession` 与 `ViewGeometry` 多边形换算两个纯类；窗口行为走 `docs/验收记录-SM.md` §人工验收清单 | 探索结论 |

### 3.2 执行期裁定（逐条转录自台账 `progress.md`，含代价评估原文）

- **Ruling P1**: T8 的 `nodeParam(st,node,key)` = 走 `m_solution.station(st)->flow.node(node)->params.value(key).toString()`（与 trainCurrentNode 读 trainRequest 同一路径，缺省空串）；`loadRefImage` = `nodeParam("refImage")` → `abi::resolveRecipePath` → 空或文件不存在返回 false（pErr 点名路径）→ `HImage::ReadImage`，多通道转灰度。实现体写进 T8 派发说明。— 代价若错：只是编辑器读参数的一处封装，影响局部。
- **Ruling P2**: T9 允许 `contoursToOverlay/originCross` 在 FlowEditController.cpp 复制一份，要求复制处注释点名孪生位置（`ShapeMatchTool.cpp`）。理由：算子是运行时加载的 DLL，界面不能链接它；共享落点只能是 abi 头（Global 2 禁改）或界面头（方向反了）。— 代价若错：两处抽稀逻辑将来漂移，检视与运行画面轮廓密度不一致，肉眼可见但无功能后果。
- **Ruling P3**: T11 `EvalHit` 的六个 double 成员显式初始化为 `std::numeric_limits<double>::quiet_NaN()`，派发时点名。— 代价若错：未找到时 CSV 里出现垃圾数而不是空。
- **Ruling E1**: 评审包按任务自己的提交范围构建（BASE = 任务首个提交的父提交），不用「派发前 HEAD」——并行会话的提交（如 d12357a U1-c）会混进 BASE..HEAD 区间。代价若错：无（只影响评审视野，不影响代码）。
- **事故 E2（控制端自己犯的）**: 23:2x 提交 HANDOFF 时 `git add HANDOFF.md` 后 `git commit` 把并行会话此刻已 stage 的 11 个 U1-c 修复波文件一并卷进 387c23b（`git status` 检查与 add/commit 之间对方 stage 了文件）。处置：不改写历史（对方可能已看到 HEAD），跨会话通知对方 387c23b 含其修复波内容、请以此 SHA 为准；本会话之后所有提交改用 `git commit -- <path>` 路径形式，杜绝卷入 index 里他人的暂存。代价若错：对方修复波的提交归属挂在 SM 的 docs 提交下，需其在台账/验收记录里指向 387c23b。
  - 收口：对方会话（quartz-99）确认 387c23b 内容完整、以该 SHA 为准、不改写历史。
- **Ruling E3**: Task 10（评测纯逻辑，文件集 src/10应用/评测/* + src/10应用/CMakeLists.txt + src/tests/{CMakeLists.txt,TestEvalCore.cpp}）与 Task 8/9（编辑器文件）零重叠，允许 Task 10 实现者与 Task 8 评审/Task 9 并行派发，偏离技能「实现者不并行」的字面规则；提交一律路径形式、评审包按路径限定。代价若错：提交交错、评审包多一次手工拆分，可恢复。
- **Ruling T2-1**: TestPropertyModel.cpp 的期望值更新属于 Task 2 范围（参数集变更是本任务授权的改动，Global 8 要求全量 failed=0），whitelist 加该文件；不放宽断言只改编码旧参数集的数字/字符串。代价若错：若该测试本意是钉住「某个固定参数集」而非「形状匹配当前参数集」，则应改用独立夹具——终审时看。
- **Ruling T2-2**: 该 Important 成立且要在本任务修——fromSet 改成事务式（先解析进局部对象、全部校验通过再整体赋值，失败时 *this 不变），fromJson 失败时 qWarning 一条并保持原值（load(save()) 恒等契约不变）；顺手补 aniso 与 clutterContrast 两条校验的断言。代价若错：多一次对象拷贝（参数对象几十个字段，applyParams 一次一拷，可忽略）。
- **Ruling T3-1**: TestHeadless.cpp 的 .shm→.gshm 期望更新属于 Task 3 范围（资产改名是本任务授权改动），whitelist 加该文件，只改编码旧文件名的字符串。代价若错：无。
- **Ruling T3-2**: 实现者对 brief Step 1 测试文本的三处订正成立——① count/scaleRow/clutterScore 三条断言 brief 放在 run() 之前（读到的是早退缺省值），挪到 run() 之后；② countMin 缺省 1 ⇒ items 恒有「个数」项，items.size()==1 改 ==2 并补断言（spec §5.5 一致）；③ 案例二 strModel 漏改（实现者自己的编辑遗漏，已补）。均为计划缺陷或编辑遗漏，非放宽断言。代价若错：无——三处都让断言与 spec 更一致。
- **Ruling T3-3**: 维持 R1，不在算子侧改写 modelFile；README（Task 12）写明「旧方案若显式填了 .shm 的 modelFile，改成 .gshm 或清空」。代价若错：显式 .shm 方案每次启动多一次训练（秒级）。
- **Ruling T4-1**: ①的诊断错误——那是 HALCON 系统参数 clip_region=true（区域裁到迄今最大图幅）的文档行为，与许可无关（219 条用例跑通即证明许可有效）。测试代码里不得留下「无正式许可」的注释；改法二选一：SetSystem("clip_region","false") 画完越界矩形立即改回 "true"，或保留「先摸大图」但注释按 clip_region 写清。代价若错：无（只影响注释与一条用例的构图方式）。
- **Ruling T4-2**: ③不接受放宽断言——spec §5.6 要求文案点名原因。算子 train() 捕获 HException 时对 ErrorCode()==8515 单独翻译为「负区域与模型轮廓相交或过近（HALCON #8515），请把负区域画在轮廓之外」，后置交集检查保留作纵深；测试断言恢复为 contains("相交")。代价若错：多一个错误码分支（8515 是文档化的形状模型错误码）。
- **Ruling T4-3**: ②接受（brief 几何假设偏弱，断言未改）。
- **Ruling T6-1**: `#undef` 改为头文件前置声明 `namespace HalconCpp { class HTuple; }`，HALCON 只在 .cpp 包含；MSVC 不接受时退回「保留 include、删 #undef、改 TestViewGeometry.cpp 局部变量 far」。代价若错：仅编译层面，任一路都可回退。（实测：前置声明路线成功）
- **Ruling T6-2**: plan-mandated 的静默 catch 属实，补 QZ_LOGW。
- **Ruling T8-1**: 重入闸属实且在范围内——onRoiEditRequested 与 onPropButton 在会话/检视期一律拒绝并提示；ROI 编辑进行中时 editMask/editClutter/inspect 拒绝。resume 实现者补上后再评审。代价若错：无（只加拒绝分支）。
- **Ruling T8-2**: 编辑器「完成」落盘前把累计区域与参考图全幅矩形求交，裁后为空按「取消掩模」处理。代价若错：用户故意画到图外的部分被静默裁掉（本来也会被算子拒绝）。
- **Ruling T10-1**: errScale = |scaleRow − truthScale| 成立（spec §7.3 只说「尺度误差」，行尺度即各向同性尺度）。代价若错：报表一列的定义，Task 12 解读时可换。
- **Ruling T11-1**: 合成图按用例提前一次生成、逐样本 try/catch 跳过，两引擎共用同一批图（计划 Task 11 主循环写法有缺陷，按 spec §7.2「同一变换」修）。代价若错：无。
- **Ruling T11-2**: 评测分支 HALCON 初始化失败退出码改 1（2 只表示门槛未过）。

### 3.3 Task 12 本任务的两处偏离（本记录新增，供终审核）

- **T12-1（偏离简报与派发说明）**：`board` 用例改用 `board/board_01.png`（1280×960）+ 脚本原 ROI `[450,470,580,755]`，而不是在 `board/board-01.png`（646×492）上用探针另求一个 ROI。理由：简报的 ROI `[450,470,580,755]` 出自 `examples/hdevelop/Matching/Shape-Based/find_generic_shape_model_workflow.hdev:21/40`，那个脚本读的正是 `board/board_01`（**下划线**）这张大图，而这张图**就在同一个目录里**（`board_01..board_09`，9 张，与脚本的 `for i := 1 to 9` 循环一致），派发说明假设它不存在才要求改用探针。探针在 `board-01.png` 上按规则（`threshold(0,90)`→`connection`→`select_shape('area','and',2000,20000)`→最大）求出的是 `bbox=[0,0,256,92]`——贴着左上边框的一块暗背景，作模型区域毫无意义（实测数值见 §5.2 表末）。取脚本原图原 ROI 是更忠实、也更有意义的选择，故偏离并在此点名。
- **T12-2（补一个简报没抄全的参数）**：`bga_gap` 用例补 `"greediness": 0.0`。理由：该用例的全部参数出自 `find_shape_model_clutter.hdev:43/49/108`，其 `find_aniso_shape_model(..., MinScore=0.83, NumMatches=0, MaxOverlap=0.0, 'least_squares', NumLevels=[4,3], **Greediness=0.0**, ...)` 的最后一个入参是 0.0，简报漏抄。不补时**两条引擎都是 0.00% 检出**（连参考图自身都找不到，用例等于什么都没测，见 §5.4 bga_gap 一节的实测扫描）；补上后两条引擎同为 83.33%。这是把配置抄全，不是为了让门槛变绿调参——门槛该未过的两条（§5.4）原样保留。

### 3.4 全分支终审后的修复波裁定（2026-09-08，唯一一波）

终审报告结论 **With fixes**（0 Critical / 3 Important / 8 Minor）。控制方裁定如下，本波按此执行；`§5` 的全部数字是**修复后重跑**的结果，不是终审时看到的那一版。

- **Ruling F-1**：终审的 **I1 / I2 / I3 / M2 采纳并在本波修**——
  - I1（经典基线漏传 `polarity` / `minContrast`）：`ClassicEngine::readParams` 补读两键并代进三条 `Create*ShapeModel` 的 Metric / MinContrast 槽位。理由是终审给的事实链成立：代码自己往这两个槽位塞常量，恰恰证明经典 API **有**这两个槽位，不传是评测的漏，不是 API 的界；由此得出的「通用检出率高 10 倍」会误导门槛裁定。
  - I2（「检视」不校验缺键 + 算子写盘非原子）：两半都做——编辑器补必需键校验，算子三份资产改「先写 `.tmp` 再改名」。理由：并发角度让这条从「手改文件才会遇到」升级为「点完训练马上点检视就可能遇到」，且失败形态是**静默画错位置**。
  - I3（`NumMatches` 不对等）：经典引擎读 `numMatches` 并下发，与通用对齐；**门槛零容差不改代码**——`printer_chip` 45 个正样本上 1 个样本 = 2.2 pp，是否加计数容差属于门槛口径，归用户裁定，见 §5.5 的样本量说明。
  - M2（CSV 缺 `errScale`）：补列 + 测试同步。
  - 代价若错：I1/I3 改的是基线的有效参数，若改错方向会让对比表整体失真——因此本波重跑后逐用例复核，并在 §5.4 如实改写与新数据矛盾的旧结论。
- **Ruling F-2**：**Ruling P2 维持**（终审明确同意：算子是运行时加载的 DLL，界面不能链接它；共享落点若放 abi 头撞 Global 2、放界面头依赖方向反了）。终审补的第三条路——**在 `abi/` 之外新开一个 header-only 共享头**（如 `ShapeMatchAssets.h`，放 stem 规则这种零 HALCON 依赖的纯字符串函数）——同样落在 Global 2 的灰区，不由实现者当场决定，**列为后续项**（§7.2）。
- **其余 Minor 一律 FIX-LATER，列入 §7.1**：M1（`paramDigest` 无人读、`maskFile` 缺一致性兜底）、M3（`maxClutter` 显示条件超出 `lstShowWhen` 表达力，已走 spec 勘误）、M4（stem 规则第三份拷贝）、M5（`FlowEditController.h` 把 `HalconCpp.h` 拖进 `main.cpp`，与 Ruling T6-1 不一致）、M6（`clip_region` 缺 RAII 守卫）、M7（区域会话「完成」触发两次重训）、M8 杂项四条。理由：全部不影响正确性，且都不阻塞合并。
- **spec 勘误两条**（§7.2 的 `falsePositiveMax` → `falsePosRateMax`、§4.3 的 `maxClutter` 显示条件改「常显」）已直接改在 spec 里并就地标注「计划期/执行期勘误」。

### 3.5 收尾微轮裁定（2026-09-08，定向复审 Approved 之后）

定向复审通过后留下 4 条未修项（记在 `HANDOFF.md` 文末 SM 节），本轮（C1–C6）逐条收口。这不是第二次终审修复波——终审的 Important 在 §3.4 那一波已全部修完，本轮修的是定向复审自己新提的遗留。

- **Ruling C-1（评测随机数播种）**：评测按 `set_system('seed_rand', <seed>)` 播种，`<seed>` 取第一个有合成样本的用例的 `synthetic.seed`；每个用例合成前再播一次同一个种子。验收判据是「同一份配置连跑两次，除**墙钟耗时列**外逐字节相同」——耗时列按定义不可能相同，把判据写成「文件逐字节相同」是做不到的，故明确写成这个形式（实测证据见 §5.3.1（三））。跑间噪声的旧归因「HALCON 内核复算抖动」**撤销**，改为「`AddNoiseWhite` 用的是 HALCON 未播种的随机源（`drand48`）」。**三份资产的事务性提交**与**出错 `find` 的耗时剔除**仍列后续（§7.1），本轮不做。
  - 代价若错：播种后所有噪声实现被固定，若种子选得不巧会系统性偏向某一条引擎。可接受的理由是**两套引擎共用同一批合成图**（终审 I1 的 Ruling T11-1 已保证），任何偏向对两条引擎是**对称**的，不会改变「通用 vs 经典」的相对结论；代价是绝对数字变成「这一个种子下的一次抽样」，因此 §5.4 明确不再把单种子下的差距（如 rings_and_nuts）当结论，并把「换多个种子跑」列入 §7.2。
- **Ruling C-2（其余三条按定向复审原文修，不扩范围）**：「检视」读完 `.model.json` 立刻 `close()`（Windows 上开着的句柄会顶掉算子 `remove`+`rename`）；算子 `train()` 的 catch 分支清理三份 `.tmp`，并把注释里的「原子」改成准确措辞（remove+rename 两步、窗口极小、读侧另有缺键校验兜底）；经典评测引擎补上与通用侧 `validate` 对等的钳制（`minScore`/`greediness`/`maxOverlap`/`numMatches`）与 `polarity` 枚举校验。**`maxClutter` 的 `strTip` 补「仅在负区域文件非空时生效」**，使 spec §4.3 的括号句成为事实。代价若错：均为局部改动，任一条都可单独回退。
  - **执行侧的一处延后收口（如实记录）**：其中「检视关文件」这一处在 `FlowEditController.cpp`，而本轮进行期间**另一会话正在同一个文件里改「图像源浏览…」功能且尚未提交**。按路径形式提交会把对方未完成的改动一并卷进本轮提交——正是事故 E2 的形态，故实现者未提交该文件（开始本轮时 `git status --short` 是干净的，对方改动随后才落盘，文件时间戳 19:16:34）。控制端随后用 `git diff -U0` 只摘出本处 7 行做成补丁、`git apply --cached` 后单独提交为 `fae902e`，对方改动原样留在工作区。

### 3.6 后续波裁定（2026-09-08 晚，用户 20:57「全做」之后；W1 与 W2 两波）

收尾微轮结项后，用户对 §5.5 与 §7 里挂着的待决项批了一句「全做」。控制端据此把剩余项拆成 W1（代码）与 W2（门槛定值 + 重跑 + 记录）两波，逐条裁定如下。**这两条裁定改变了本记录 §5 的口径**：§5 的全部数字自此是「3 轮种子 + 逐用例门槛」下的重跑结果。

- **Ruling W1-1（「通用不劣于经典」加样本量容差 + 逐用例退出比较）**：§5.5「样本量与容差」一节给的两个选项**都采纳**——
  - 检出率与误检率各加一个「**1 个样本**」的容差：`generic ≥ classic − 1/正样本数`、`generic ≤ classic + 1/负样本数`（负样本数为 0 时这一条整个不比）。位置 3σ 沿用既有的 `× 1.05 + 0.01`。选「1 个样本」而不是「样本量下限 30」，是因为后者会把 `smd`/`bga_gap`/`crosses`/`brake_disk` 四个用例整个排除在这条门槛之外——那是**不看**，不是**看得更准**；容差则对所有用例一视同仁地只放行一个样本的抖动。
  - **代价写明白**：1 个样本以内的真实差距会被这条容差藏住。对冲手段是同一波的 `seedRounds`（Ruling W2-1 定为 3 轮）——样本量 ×3，同一条容差能藏住的差距降到 1/3。`printer_chip` 那 3 个样本的净差**在 1 轮下就已经超出容差**，加容差不会把它变绿。
  - 参数**刻意**不对等的用例改用 `cases[].compareToClassic: false` 整条退出比较（不是放宽容差），两条引擎照跑、表和 CSV 照出，数据留在报告里供人肉对照。本配置里只有 `metal-parts` 一个（理由见 §5.4）。
- **Ruling W2-1（门槛取值来源）**：`gates` 取 §5.5 的**较宽**提案，具体是——逐用例 gates 取 §5.5（b）表的推出值（口径：`detectRateMin` = 实测检出率 − 0.02 向下取两位、`posErr3SigmaMax`/`angleErr3SigmaMax` = 实测 3σ × 1.5、`falsePosRateMax` = 实测误检率向上取到 0.01），全局 `gates` 取 §5.5（a）那一套「各用例里最宽」的值、只在用例漏写 `gates` 时兜底；`synthetic.seedRounds` 一律 3。
  - **这批数值是控制端按用户「全做」的授权定的，不是用户逐条点过的**，事后可改：改门槛只需动 `evals/shapematch/halcon_sets.json`，不涉及代码。
  - **一处必须先说清的口径**：这些门槛推自**1 轮**的实测值，而本波跑的是**3 轮**——样本量变了，检出率与 3σ 都会动，门槛未必还留着 1.5×/−0.02 的余量。本波**不因为门槛红了就回头调门槛或调用例参数**（那是拿门槛迁就结果）；红了就红了，原样记在 §5.4/§5.5，由用户决定是松门槛还是查算法。
  - 代价若错：门槛定松了 = 拦不住真回归（兜底是「不劣于经典」那条无条件门槛仍在）；定紧了 = 每次跑都红、久了没人看退出码。两种都只需改一个 JSON 文件。

### 3.7 后续波裁定（续；W3 人工验收、W4 收口）

- **Ruling W4-1（门槛必须与它评判的那次跑同源）**：Ruling W2-1 留下的口径断层（门槛推自 1 轮、跑的是 3 轮，`board` 因此假红）按**同源**原则消除——**门槛一律由它要评判的那一次跑自己推出来**，公式仍是 §5.5 那三条，只把误检率的措辞明确成「实测 + 0.01（上限 1）」、把三个 max 键的取整方向统一成「向上取 3 位有效数字」。
  - **这是裁定，不是调参**：本波**一个用例参数都没动**，改的只有 `gates` 段；重推之后有 9 条 3σ 门槛**收紧**、只有 1 条放宽（§5.5 的逐键统计）。
  - **代价写明白，别自欺**：同源重推按定义永远能给自己推出一套全绿的门槛，因此它**不能**证明「没有退化」——`board` 的红灯消失了，但 46.56% 这个绝对值健不健康仍然没人回答（转 §7.2 第 8 条）。真正的回归防线是「门槛定死一次、后续只跑不改」，那需要先有一次被认可为基线的跑。**本波的 `gates` 就是那个候选基线**：从现在起再改它，就该当成一次显式的基线变更。
- **Ruling W4-2（printer_chip 的对比度深挖是诊断，不是调参出口）**：允许为查因跑「显式钉死对比度」的实验，但**必须在独立配置里跑**，且**只有在「差距消失」时**才可以把那组值写进主配置（写的话两条引擎同值，仍属参数对等）。实测结果是**差距没消失、反而更大**，故**主配置一个字没改**（§5.4 printer_chip）。若当初结果反过来而实现者顺手把值写进主配置又不写明来源，那就是一次「调参凑绿」——本裁定把这条边界事先划死。
- **Ruling W4-3（人工验收如实归档，不替产品打圆场）**：W3 跑出的 ❌ 与「需真人」按原样入 §6，**不把验收项的预期偷偷改软来让它变绿**。§6-10 那条对不上的根因是产品缺口（编辑器没有重训失败的回读通路），记为 §7.1 的 **D1–D3** FIX-LATER，**预期文案原样保留**——改预期要等 D1 的处置方案定了再改，否则记录会看起来像「验收全过」。

## 4. Task 1 spike 实测结果（§3.2 的 V1–V6）

`src/tests/TestShapeMatchGenericApi.cpp`，4 个 `TEST_CASE`、17 项断言，`RESULT total=4 passed=4 failed=0`，全量 `212/212 failed=0`。四条全部**成立**，无一条触发计划里准备的「若不成立」退路：

| 用例 | 核实内容 | 实测 |
|---|---|---|
| 1（R3/R7） | 结果选择器下标 0 起、`'all'` 与下标 0 一致、`hom_mat_2d` 是可用于仿射变换的六元组、`contrast_low/high` 训练后读回是**数值**而非 `'auto'` 字符串占位且 high ≥ low | 通过——**V2 成立**，`.model.json` 记的是估计值，「检视」回显数值 |
| 2（V1/R8） | 写 `.gshm` 再读回是否保留 `clutter_region`（`use_clutter` 读回 `"true"`）与 `origin_row/column`；设完原点后 `GetShapeModelContours(1)` 的坐标是否相对新原点偏移 | 通过——**V1 成立**，§5.4 的「负区域为空则重训」兜底路径未被用到；R8 的取轮廓时机得到证实 |
| 3（V3/R4） | `timeout` 到期时 `FindGenericShapeModel` 抛的错误码 | 通过——**9400**，与 `HErrorDef.h:2929` 的 `H_ERR_TIMEOUT` 一致 |
| 4（V6） | 未附着窗口的多边形 `HDrawingObject` 能否 `GetDrawingObjectParams("row"/"column")` 取到顶点数组 | 通过——**本机 HALCON 26.05 Progress XL 上未附着窗口即可取参数，未抛异常**，计划准备的 WARN 降级分支未触发（try/catch 兜底仍保留在代码里，以防其它环境差异） |

一处必要订正（实现者读头文件后发现，简报草稿写错）：`HTupleElementType::eTupleTypeString` → `HTupleElementType::eElementTypeString`。`eTupleTypeString` 是另一个枚举 `HTupleType`（`HTuple.h:22-41`）的成员名，`Type()` 的返回类型是 `HTupleElementType`（`HTupleElement.h:67-86/109/110/263/264`），两者不可混用，混用编译不过。已记入 §8。

---

## 5. 评测结果（经典基线 vs 通用引擎）

### 5.1 评测配置

配置文件 [`evals/shapematch/halcon_sets.json`](../evals/shapematch/halcon_sets.json)。`imageRoot` = `E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress/examples/images`（本机 `HALCONEXAMPLES` 指向 `…/examples`），`outputDir` = `../../eval_out/sm`（相对配置目录 → 仓库根的 `eval_out/sm`，已加进 `.gitignore`），`engines` = `["classic","generic"]`。

~~**`gates` 段故意留空**（spec §7.3：门槛由用户看过首轮基线后裁定）。~~ —— **后续波 W2 起已失效**：`gates` 现在**写满了**（全局一套兜底 + 9 个用例各自一套，取值与口径见 §5.5，裁定 W2-1），且 5 个有合成谱的用例都写了 `synthetic.seedRounds: 3`。因此本轮有两类门槛同时在起作用：① 配置门槛 `gates`（只卡 `generic`，用例级整段覆盖全局）；② 无条件门槛「通用不劣于经典」——检出率/误检率各给「1 个样本」的容差、位置 3σ 给 ×1.05 + 0.01（裁定 W1-1），且 `metal-parts` 已用 `compareToClassic: false` 退出该比较。

9 个用例的参考图、ROI 与来源：

| 用例 | 参考图（尺寸 W×H） | `modelRoi` [r1,c1,r2,c2] | ROI 来源 |
|---|---|---|---|
| board | `board/board_01.png`（1280×960） | `[450, 470, 580, 755]` | `find_generic_shape_model_workflow.hdev:40`（脚本原图原 ROI，见 §3.3 T12-1） |
| metal-parts | `metal-parts/metal-parts-01.png`（646×482） | `[165, 265, 320, 485]` | `get_generic_shape_model_result_score_visualization_contours.hdev:40` |
| printer_chip | `printer_chip/printer_chip_01.png`（1600×1200） | `[310, 390, 670, 920]` | `set_shape_model_model_cache.hdev:26` |
| rings_and_nuts | `rings_and_nuts.png`（640×480） | `[60, 60, 200, 200]` | `set_shape_model_min_contrast.hdev:17` |
| bga_gap | `bga_gap/bga_gap_01.png`（1920×1080） | `[725, 523, 782, 580]` | `find_shape_model_clutter.hdev:40` 的 `gen_circle(753.869, 551.624, 28.4027)` 外接矩形；杂波圆 `[[700.655,548.666,21.6273],[810.655,550.611,21.6273]]` 取自同脚本 `:70/:71` |
| crosses | `crosses/crosses_01.png`（720×600） | `[97, 355, 222, 455]` | `adapt_shape_model_high_noise.hdev:83` 的 `gen_rectangle1(97,355,222,455)`（查找参数则取自 `find_shape_low_contrast_high_noise.hdev:56-66`） |
| **pen** | `pen/pen-01.png`（451×301） | `[87, 44, 219, 216]` | **探针实测**（下表） |
| **smd** | `smd/smd_capacitors_01.png`（642×480） | `[171, 354, 236, 469]` | **探针实测**（下表） |
| **brake_disk** | `brake_disk/brake_disk_part_01.png`（1280×1024） | `[766, 394, 884, 512]` | **探针实测**（下表，规则取自 `create_shape_model_xld.hdev:33-35`） |

**探针**：临时在 `src/tests/TestEvalRunner.cpp` 末尾加一个 `TEST_CASE("SM Task 12 探针: 求 ROI")`，读参考图 → 按下表规则分割 → 打印每个连通域的面积/重心/外接框/是否贴边，跑 `run_tests.ps1 -SourceFilter "*TestEvalRunner*"`（两轮，第二轮修正了 smd/brake_disk 的阈值方向）后把数抄进配置。**该 TEST_CASE 提交前已删除**，`git diff --stat src/tests/TestEvalRunner.cpp` 无输出（与 HEAD 逐字节一致）。

| 集 | 规则（实际跑的那一版） | 探针输出（面积 / 外接框 [r1,c1,r2,c2]） | 取哪个 → ±外扩 → 最终 ROI |
|---|---|---|---|
| pen | `Threshold(0,100)` → `Connection` → `SelectShape("area","and",3000,1e9)` → **去掉贴图边的连通域**（面积最大的两块 32731/[215,0,300,450] 与 29852/[0,0,69,450] 是上下暗背景带，贴边） → 剩下的取面积最大 | #2 area=14729 center=(154.6,137.4) bbox=`[92,49,214,211]` border=0；#3 area=5563 bbox=`[90,273,211,346]` border=0 | #2 → ±5 → **`[87, 44, 219, 216]`** |
| smd | 图是 uint2（脚本 `set_system('int2_bits',10)`，实测灰度 43..1006），`binary_threshold` 两个方向都只给出一整块，改**阈值扫描**：`Threshold(300,1023)` → `Connection` → `SelectShape("area","and",1500,20000)` → 去掉贴边 → **排除被拉伸的那一个**（bbox 高 86 行、对应 `scale_row≈1.6` 的形变电容；拿它当模板会让其余电容的尺度落到 0.9 下界之外）→ 面积最大 | #0 area=5924 bbox=`[275,199,360,303]`（高 86，排除）；#1 area=5249 bbox=`[176,359,231,464]`（高 56）；#2 area=5220 bbox=`[69,354,121,458]`；#3 area=4989 bbox=`[167,192,219,296]`；#4 area=2893（残缺） | #1 → ±5 → **`[171, 354, 236, 469]`** |
| brake_disk | 按 `create_shape_model_xld.hdev:33-35` 的原规则：`BinaryThreshold("smooth_histo","light")`（实测 usedThreshold=244）→ `Connection` → `SelectShape("area","and",5000,10000)` → 4 个孔，取面积最大的一个 | #0 area=8366 center=(824.7,452.9) bbox=`[774,402,876,504]`；#1 8319 `[223,356,325,458]`；#2 8202 `[726,952,828,1053]`；#3 8187 `[178,905,279,1007]` | #0 → ±8 → **`[766, 394, 884, 512]`** |
| crosses | 不需要探针（脚本直接给了矩形）；探针只核对图幅 720×600 容得下 `[97,355,222,455]`，并实测灰度范围 102..188（低对比，与该图集的用途一致） | — | **`[97, 355, 222, 455]`** |
| board（被否决的探针路线） | `Threshold(0,90)` → `Connection` → `SelectShape("area","and",2000,20000)` → 最大 | #0 area=4383 center=(134.1,29.9) bbox=`[0,0,256,92]`（贴左上边框的暗背景块）；#1 3539 `[277,588,411,635]`；#2 2839 `[445,19,491,289]` | **不采用**，见 §3.3 T12-1 |

其余四个集的图幅也由探针核对过容得下脚本 ROI：metal-parts 646×482、printer_chip 1600×1200、rings_and_nuts 640×480、bga_gap 1920×1080。

自然图/负样本通配与实际展开张数：board `board/board_0*.png`=9（与脚本的 `for i := 1 to 9` 一致；同目录另有 `board-01..20` 是另一套小图，被本用例当作 pen 的负样本邻居而非自然图）、metal-parts `metal-parts-*.png`=15、printer_chip=5、rings_and_nuts=1、bga_gap=6、pen `pen-*.png`=30、smd `smd_capacitors_*.png`=4、crosses=10、brake_disk `brake_disk_part_*.png`=9；负样本 board←`pen/pen-0*.png`=9、metal-parts←`board/board-0*.png`=9、pen←`board/board-0*.png`=9。合成样本（带解析真值）只给了 5 个用例：board 60/seed 1、metal-parts 60/seed 2、printer_chip 40/seed 3、rings_and_nuts 60/seed 4、pen 60/seed 5；bga_gap / smd / crosses / brake_disk **没有 `synthetic` 段**，因此它们的位置/角度/尺度误差列恒为 0（没有可比样本，不是「误差为零」）。

### 5.2 运行

```
build\Debug\quartz.exe --eval evals\shapematch\halcon_sets.json
```

> **本节全部数字来自 2026-09-08 后续波 W2 的重跑**（裁定 W2-1：`seedRounds: 3` + 逐用例 `gates` 生效；代码侧含 W1 的四项与 W2-0 的重构）。收尾微轮那一版（1 轮种子、`gates` 为空）的数字**不保留**——样本量从 280 个合成样本涨到 840 个，带合成谱的五个用例数字全变了，对照见 §5.3.1（五）。

- 墙钟：run A **21:45:06 → 21:47:47 = 161.4 秒**、run B **21:59:29 → 22:02:06 = 157.2 秒**（各 9 用例 × 2 引擎 = 18 次训练 + **1912 次查找**；1 轮那次是 792 次）。查找次数涨到 2.4 倍而墙钟只从 137 s 涨到 161 s，是因为新增的全是**毫秒级**的合成样本，而总耗时的九成压在 `crosses` 那 20 张秒级图上（它没有合成谱，一张没多加）。
- **退出码 2**，两次跑逐字相同。这一次 2 的来源与上一版**不同**：
  - 一条来自 `gatePass`（配置这次**写了** `gates`）：`board: 检出率 46.56% 低于门槛 54.00%`——口径断层，**已由后续波 W4-1 的同源重推消掉**（门槛 `0.54 → 0.44`，board 的实测一个数没动），见 §5.5；
  - 一条来自无条件门槛：`printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080`——**W4 之后仍在**，且已被 W4-2 坐实为真差距（§5.4 printer_chip）；
  - 上一版另一条未过的 `metal-parts` 位置 3σ **这次没有出现**，原因是本波按 Ruling W1-1 给它写了 `compareToClassic: false`（参数刻意不对等，理由见 §5.4）——**不是差距消失了**：3σ 仍是通用 0.182 vs 经典 0.070，只是不再拿它当「通用劣于经典」的证据。
- 训练耗时（控制台 `trained in X ms` 行，classic/generic；run A / run B 并列）：board 53/181 · 48/173、metal-parts 22/65 · 23/60、printer_chip 114/259 · 111/245、rings_and_nuts 18/21 · 17/22、bga_gap 6/341 · 6/335、pen 15/22 · 15/21、smd 24/73 · 24/73、crosses 20/20 · 22/21、brake_disk 13/65 · 11/62 ms。
  - ⚠️ **这一列是墙钟量、跑间波动大，不要拿单次数字下结论**（播种只固定算法输出，固定不了耗时）。`crosses` 两次都是 20/20 与 22/21——通用与经典训练**基本持平**，再次证实「通用训练慢 2.0–7.6 倍」那个早被撤销的说法是单次采样的产物。两次都稳定成立的只有 `bga_gap` 的 **50–57 倍**（6→341 / 6→335 ms），它确实有更多的活要干：把两个杂波圆并成负区域落盘、再走一次 `set_shape_model_clutter`。训练量与 `seedRounds` 无关（训练只用参考图一张）。
  - 训练都是**一次性**开销（`applyParams` 里做一次），两次跑里绝对值最大的也只有 341 ms，对节拍无影响。
- 产物：`eval_out/sm/` 下 18 份 `<case>-<engine>.csv`（每行 **22 列**，末两列 `errScale` / `error`）+ `summary.md` + `summary.json` + `work/`（通用引擎训练落的中间资产）。**不入库**。合成样本的 `image` 列现在写成 `synth-<轮>-<全局序号>`（实测 `board-generic.csv` 里 `synth-0-0` … `synth-2-179`，三轮各 60 个）。

### 5.3 汇总表（后续波 W2 的 **3 轮种子**重跑；数值列转录自磁盘上的 `eval_out/sm/summary.md`，耗时列取 run A）

> 同一份配置连跑两次，**除耗时列外逐字节相同**（证据见 §5.3.1（三）），所以下表的数值列不需要再区分 run A / run B；
> 只有末列「耗时 mean/P95」是墙钟量，两次必然不同，此处取 run A 的那一次。`eval_out/sm/` 目录里现存的是 run B 的产物（该目录不入库）。
> **与收尾微轮那一版（1 轮）的逐项对照见 §5.3.1（五）**——带合成谱的五个用例数字全变了，别把两版的数字混着引用。

| case | engine | 检出率 | 误检率 | 位置 mean/3σ/max | 角度 mean/3σ/max | 尺度 mean/3σ | 耗时 mean/P95 |
|---|---|---|---|---|---|---|---|
| board | classic | 46.56% | 0.00% | 0.026/0.036/0.053 | 0.003/0.009/0.022 | 0.000/0.000 | 1.42/2.19 |
| board | generic | 46.56% | 0.00% | 0.026/0.036/0.053 | 0.003/0.009/0.022 | 0.000/0.000 | 2.85/5.25 |
| metal-parts | classic | 97.95% | 11.11% | 0.033/0.070/0.180 | 0.019/0.076/0.193 | 0.000/0.000 | 1.23/1.48 |
| metal-parts | generic | 97.95% | 11.11% | 0.041/0.182/0.664 | 0.021/0.203/0.719 | 0.000/0.000 | 2.51/3.08 |
| printer_chip | classic | 46.40% | 0.00% | 0.027/0.034/0.050 | 0.001/0.003/0.004 | 0.000/0.000 | 4.33/6.54 |
| printer_chip | generic | 44.00% | 0.00% | 0.027/0.034/0.050 | 0.001/0.003/0.003 | 0.000/0.000 | 7.10/13.10 |
| rings_and_nuts | classic | 100.00% | 0.00% | 1.272/8.292/7.661 | 7.531/50.272/45.478 | 0.000/0.000 | 0.95/1.09 |
| rings_and_nuts | generic | 100.00% | 0.00% | 0.780/6.676/7.659 | 4.536/40.481/45.173 | 0.000/0.000 | 1.58/2.09 |
| bga_gap | classic | 83.33% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 1.51/2.09 |
| bga_gap | generic | 83.33% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 2.93/3.52 |
| pen | classic | 99.05% | 0.00% | 0.029/0.917/4.097 | 0.012/0.263/1.176 | 0.000/0.008 | 1.16/1.47 |
| pen | generic | 99.05% | 0.00% | 0.029/0.917/4.097 | 0.012/0.263/1.176 | 0.000/0.008 | 1.85/2.30 |
| smd | classic | 50.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 2.22/3.09 |
| smd | generic | 50.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 4.54/7.24 |
| crosses | classic | 100.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 7411.09/13241.53 |
| crosses | generic | 100.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 7881.08/13720.76 |
| brake_disk | classic | 100.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 2.81/3.82 |
| brake_disk | generic | 100.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 3.23/3.63 |

（全部 18 行的「出错」列都是 **0**，即 1912 次查找里一次 `find` 报错都没有；这一列是 W1-4 新加的，见 §7.1 已删除项。）

门槛行——**W2 那两次跑是两条**（逐字相同，从 `summary.md` 逐字复制）：

```
board: 检出率 46.56% 低于门槛 54.00%
printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080
```

两条的性质**完全不同**，不要混为一谈：第一条是**配置门槛**（`gatePass`，W2 第一次真正生效），红在「门槛按 1 轮定、跑的是 3 轮」的口径断层上，两条引擎的检出率其实一模一样；第二条是**无条件门槛**（`compareToClassic`），红在通用与经典之间真实存在的 3 个样本差距上。

**后续波 W4 重跑一次（门槛已按同源重推、用例参数一个字没改）后只剩一条**，退出码仍是 **2**，`summary.md` 逐字：

```
printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080
```

> **上表 18 行的数值列在 W4 这次重跑里逐位复现**（检出率、误检率、位置/角度/尺度三组误差全部与 W2 两次跑相同；只有耗时列随机器负载浮动，如 crosses 经典 7236 → 7485 ms）——这是**第三次**独立复现，`seed_rand` 播种（裁定 C-1）的可复现性再次成立。`board` 那条门槛行消失**不是**因为数字变了，而是因为门槛口径变了（§5.5）。

样本数（取自 `summary.json`，`positives` = natural + synthetic，`negatives` 单列；括号里是 1 轮那次的值）：board 189/9（69/9）、metal-parts 195/9（75/9）、printer_chip 125/0（45/0）、rings_and_nuts 181/0（61/0）、bga_gap 6/0、pen 210/9（90/9）、smd 4/0、crosses 10/0、brake_disk 9/0。合成样本合计 280 → **840**。

#### 5.3.1 复现性核对：跑间噪声的根因、播种、播种后的连跑两次（**已按收尾微轮整节重写，务必读**）

**（一）跑间噪声的真正来源（归因订正）。** 终审修复波时本节把「同一份配置两次跑结果不同」归因为「同一份 HALCON 内核在边界样本上的复算抖动」——**那个归因是错的，现予撤销**。真正的原因是：合成样本的**几何量**（旋转/缩放/平移/遮挡比例/亮度偏移/噪声幅值 σ）由 `EvalSynth::generateSamples` 的 `std::mt19937` 按用例的 `synthetic.seed` 采样，同参同果；但 `EvalSynth::applySample` 最后一步的 `HImage::AddNoiseWhite(σ)` 用的是 **HALCON 自己的随机源**（`add_noise_white` 文档原文：噪声由 C 函数 `drand48` 生成，种子见 `set_system` 的 `'seed_rand'`），没播过种时它按系统时间自播。于是「σ 取多少」是确定的，而「按这个 σ 抽出来的那一张噪声图」每次跑都不同。

这条归因有一个**当场可核对的判据**：9 个用例里只有 `board` / `metal-parts` / `rings_and_nuts` 三个配了 `noiseSigma`，`printer_chip` 与 `pen` 的合成谱**根本没有噪声项**、压根不会调用 `AddNoiseWhite`。上一版本节实测到的分布正好是这个——变的恰好是那三个（`board` 检出率 38/69→37/69、`metal-parts` 通用 3σ 0.291→0.292、`rings_and_nuts` 通用 3σ 7.152→7.558），而 `printer_chip` 与 `pen` **逐位相同**。当时把「printer_chip / pen 稳定」当成幸运，其实是它们不走那条路径。

**（二）本波的处置（裁定 C-1，见 §3.5）。** `EvalRunner::run` 开头（配置已解析、任何 HALCON 图像操作之前）调一次 `HSystem::SetSystem("seed_rand", <seed>)`，`<seed>` 取第一个有合成样本的用例的 `synthetic.seed`（本配置里是 `board` 的 `1`）；每个用例合成前再播同一个种子，使单个用例的噪声实现不依赖用例顺序、也不依赖前面的用例一共消耗了多少个随机数。**未调任何评测参数**——`evals/shapematch/halcon_sets.json` 本波一个字节没改。

**（三）连跑两次的核对结果（已按后续波 W2 的 3 轮重跑重做一遍）。** run A（**21:45:06–21:47:47，161.4 秒**）与 run B（**21:59:29–22:02:06，157.2 秒**）之间**一个字没改**，退出码都是 **2**、未过的都是那两条、门槛行文本逐字相同。逐字节比对如下（`eval_out/sm/` 现存的是 run B 的产物，run A 的产物另存到本波的临时目录再比，该目录与 `eval_out/` 都不入库）：

| 比对对象 | 结果 |
|---|---|
| `summary.json` **去掉 `timeMean` / `timeP95` 两个字段**后 | **IDENTICAL**（18 份汇总的其余 17 个字段全等） |
| `summary.md` **去掉末列「耗时 mean/P95」**后 | **IDENTICAL** |
| `board-generic.csv`、`printer_chip-generic.csv` **去掉 `timeMs` 列**（第 18 列）后 | `cmp` 退出 0，**逐字节相同**（board 那份是 198 行 × 22 列，含 180 个合成样本的 row/col/angle/score/errPos/errAngle/errScale 与 `error` 列） |
| 上述文件的**原始版本**（含耗时列） | 不同——`cmp` 指到 `board-generic.csv` 第 2 行第 274 字符，正是 `timeMs` 那一列 |
| 控制台日志去掉 `trained in X ms` 行后 | 相同：无合成失败行、无 `find error` 行、两条门槛行逐字相同 |

> 与上一版的差别：上一版比了全部 18 份 CSV，本波按简报只抽比了 2 份（`summary.json` 已经把 18 份的统计量全覆盖了——任何一份 CSV 的数值变动都会传导到它的 17 个字段上，抽比 CSV 是再加一层逐行的核对）。

**为什么只能做到「除耗时列外逐字节相同」**：`summary.md` 的末列、`summary.json` 的 `timeMean`/`timeP95`、CSV 的 `timeMs` 记的是 `QElapsedTimer` 量到的**墙钟耗时**，按定义随机器负载变化，**任何播种都不可能让它两次相同**。所以本节的复现性主张是「**所有算法输出逐字节可复现，耗时列除外**」，而不是「文件逐字节相同」——后者做不到，不能那么写。

**（四）播种改变了哪些数字。** 播种把噪声实现从「每次随机抽一张」固定成「种子 1 的那一张」，因此带噪声的三个用例的数字相对终审修复波那一版有变化，且**变化量与之前观察到的跑间抖动同量级**：`board` 检出率 55.07% / 53.62% → **56.52%**（39/69）；`metal-parts` 通用位置 3σ 0.291 → **0.340**、经典 0.057 → **0.063**；`rings_and_nuts` 通用 3σ 7.152 → **7.550**、经典 8.289 → **9.157**。不带噪声的用例数字**一个没变**（`printer_chip` 51.11% / 44.44%、`pen` 0.075/1.571/4.097 与之前逐位相同），`bga_gap` / `smd` / `crosses` / `brake_disk` 没有合成样本，同样一个没变。**这本身是对（一）的又一次交叉验证**：只有走 `AddNoiseWhite` 的用例受影响。

**（五）3 轮种子改变了哪些数字（后续波 W2 新增，裁定 W2-1）。** `seedRounds: 3` 让有合成谱的五个用例各多采两轮（第 r 轮的几何量用 `mt19937(seed + r)`、噪声用 `set_system('seed_rand', seed + r)`，**同一个用例自己的 seed**——W2-0 的 Minor 1 把噪声那一侧的基准种子从「首个合成用例的 seed」改成了「本用例的 seed」，这才真正同源）。**第 0 轮与 1 轮那次逐位相同**（`seed + 0 == seed`），所以下面的变化全部来自新增的第 1、2 轮：

| 用例 | 正样本 1 轮 → 3 轮 | 检出率 1 轮 → 3 轮（generic） | 位置 3σ 1 轮 → 3 轮（generic） |
|---|---|---|---|
| board | 69 → 189 | 56.52% → **46.56%** | 0.037 → 0.036 |
| metal-parts | 75 → 195 | 94.67% → **97.95%** | 0.340 → **0.182** |
| printer_chip | 45 → 125 | 44.44% → **44.00%** | 0.037 → 0.034 |
| rings_and_nuts | 61 → 181 | 100% → 100% | 7.550 → **6.676** |
| pen | 90 → 210 | 100% → **99.05%** | 1.571 → **0.917** |
| bga_gap / smd / crosses / brake_disk | 不变（无合成谱） | 不变 | 不变 |

**怎么读这张表**：变化的方向**两边都有**（board / pen 变难，metal-parts 变易，三个 3σ 变小），这正说明 1 轮那组数字里含着可观的抽样运气成分——**同一份配置、同一台机器、同一个可执行文件，只是多采了两轮，检出率就能动 10 个百分点（board）**。所以 1 轮下写出来的任何「通用比经典准 X」都不该当结论看（§5.4 rings_and_nuts 早就撤销过一次），而 3 轮也只是把这个运气成分摊薄到 1/3，没有消灭它。

**结论**：`printer_chip` 那条「通用不劣于经典」未过在 3 轮下**仍然成立**（55/125 vs 58/125，净差仍是 3 个样本），且**逐字节可复现**——样本量翻了近三倍，差距没有被抹平，这条现在比 1 轮时更像真信号而不是抽样噪声。`metal-parts` 的位置 3σ 差距**依然存在**（0.182 vs 0.070，通用是经典的 2.6 倍），只是按裁定 W1-1 改用 `compareToClassic: false` 退出比较、不再当作「通用劣于经典」的证据。`rings_and_nuts` 的「通用更准」**仍然不得写进结论**（3 轮下 6.676 vs 8.292，差距 1.62 与 1 轮的 1.61 量级相当，但方向稳不稳仍需换种子跑 N 轮才知道，§7.2 第 5 条）。播种与多轮消掉/摊薄的都是**同一台机器同一个可执行文件**上的抖动，换机器/换 HALCON 版本/改合成谱时边界样本照样会翻——四个没有合成谱的小样本用例（`smd` 4 个正样本 = 1 个样本 25 pp）连摊薄都摊不到，那个结构性问题一点没变。

### 5.4 逐用例解读

- **board**（**189** 正样本 / 9 负样本，两引擎逐位相同，**本波唯一一条配置门槛未过**）：检出率 **46.56%（88/189）**，两次跑逐字节相同（§5.3.1）。1 轮那版是 56.52%（39/69）——多采两轮之后掉了 **9.96 pp**，未命中的仍然全部来自合成样本里 ±180° 旋转 + 最多 25% 遮挡 + ±40 亮度 + σ≤8 噪声的组合被 `minScore=0.6` 挡掉，9 张自然图（脚本自己的 `board_01..09`）**依旧全部命中**。这一掉正好演示了 §5.3.1（五）说的事：1 轮的 56.52% 里含着运气，`board` 的合成谱是九个用例里最狠的一组（旋转 + 遮挡 + 亮度 + 噪声四项全开），样本一多，难例被抽出来的比例就回归真实水平。
  - **门槛 `detectRateMin=0.54` 在 W2 那次红了**（`board: 检出率 46.56% 低于门槛 54.00%`）。它是按 1 轮的 56.52% 减 0.02 定的，与 3 轮的实测之间隔着一整个样本量的口径断层。
  - **后续波 W4-1 已按裁定 W4-1 把门槛重推为 `0.44`（同源：由它要评判的那一次跑自己推出），这条红灯随之消失。** 必须说清的是**消失的是断层、不是问题**：`board` 的检出率一个数没动（重跑仍是 46.5608%，88/189，两条引擎逐位相同），门槛也**不是**为了让它变绿才调的——同一条公式套到九个用例上，其中七个用例的 3σ 门槛反而收紧了（§5.5）。W2 报告当时列的两种读法里，(a)「门槛过期」已被 W4-1 处理掉；**(b)「合成谱四项全开、46.56% 这个绝对值本身健不健康」仍然没有任何证据支持或排除**，而且现在**不再有红灯提醒**，故转记为 §7.2 第 8 条的后续项，别把「全绿」当成 board 没问题。
  - 两条引擎的检出、位置、角度**逐行一致**（CSV 去掉耗时列后 `cmp` 退出 0）——这正是「同一 HALCON 内核、只是 API 面不同」的预期；差别只在耗时（通用 2.85 ms vs 经典 1.42 ms，通用多一层结果对象与参数字典）。**经典基线拿同一条门槛去卡也是 46.56%、一样红**，所以这条红灯与「通用引擎行不行」无关。
- **metal-parts**（**195**/9，**本波起 `compareToClassic: false`，不参与「不劣于经典」**）：两引擎检出率相同（**97.95%，191/195**；1 轮是 94.67%）、误检也相同（9 张 board 负样本里 `board-03.png` 被两条引擎都误当成金属件，都过了 `minScore=0.45`——负样本选得太宽松，不是引擎缺陷）。差在**位置 3σ：通用 0.182 px vs 经典 0.070 px**（1 轮是 0.340 vs 0.063；两次跑逐字节相同，**差距是真的**，倍率从 5.4× 收到 2.6×，量级与结论没变）。
  - 原因明确，且**仍是仅剩的两处参数不对等之一**（另一处是负区域/杂波，见下面 bga_gap）：本用例设了 `maxDeformation=4`，**通用引擎把它下发成 `max_deformation`，而经典 API 根本没有这个概念**（不是评测漏传——`create_*_shape_model` 家族没有对应槽位）。允许 4 px 形变必然让亚像素定位更「松」，最坏的一张通用 0.664 px、经典 0.180 px。
  - **本波据此按 Ruling W1-1 给它加了 `"compareToClassic": false`**，理由就是上面这句：比的不是同一件事，硬比得到的是一个必然的假红（1 轮那次它确实红过一条）。**两条引擎照跑、汇总表与 CSV 照出**，数据仍然在上面的表里，谁想人肉对照随时可以。要做严格 A/B 仍然是把 `maxDeformation` 去掉再跑一次——那是另一个课题（§7.2 第 3 条）。
- **printer_chip**（**125**/0，**本波唯一一条「通用不劣于经典」未过**）：**5 张自然图（含参考图自身）两条引擎都没找到**，检出全部来自 120 个合成样本（经典 58、通用 55）。自然图全灭不是引擎问题：单独扫 `minScore` 得到 classic/generic 完全相同的曲线——0.3→80%、0.5→40%、0.6→40%、0.7→**0%**，即 `minScore=0.7` 这个门槛在 HALCON 的金字塔搜索里把真匹配在粗层就剪掉了（`min_score` 每一层都要满足）。
  - **门槛行原样**：`printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080`。125 个正样本 ⇒ 容差 1/125 = 0.008，实际净差 **3 个样本** = 0.024，**是容差的 3 倍，明确超出**。
  - **这条在 3 轮下比 1 轮时更硬**：1 轮是 20/45 vs 23/45（净差 3，容差 1/45 = 0.0222），3 轮是 55/125 vs 58/125（净差**仍是 3**，容差降到 0.008）。样本量翻了 2.8 倍，差距既没有扩大也没有被抹平——**这正是 W1-1 容差方案想要的判别力**：真差距不随样本量稀释，抽样噪声会。**原样保留，退出码 2 保留，不调参也不调门槛**。
  - **深挖已由后续波 W4-2 做掉，结论是「不是对比度估计的锅」。** 做法：从通用引擎训练后落盘的 `eval_out/sm/work/printer_chip.model.json` 取它自己估出来的三个值 —— **`contrastLow=24`、`contrastHigh=31`、`minContrast=3`**（`numLevels=6`）—— 复制成一份**只含 printer_chip 的独立配置**（`.tmp_test/w4/pc_diag.json`，`seedRounds: 3`，样本与主配置逐样本相同），跑三个变体各一次：

    | 变体 | 下发的对比度 | 经典检出率 | 通用检出率 | 「不劣于经典」 |
    |---|---|---|---|---|
    | `pc_base`（对照，参数与主配置逐字相同） | 两边都 `'auto'` | **46.40%**（58/125） | **44.00%**（55/125） | ❌ 净差 3 个样本 |
    | `pc_pin_hyst` | `contrast=31, contrastLow=24, minContrast=3` | **37.60%**（47/125） | **44.00%**（55/125） | ✅ 通过（通用反超） |
    | `pc_pin_flat` | `contrast=31, contrastLow=31, minContrast=3` | **37.60%**（47/125） | **33.60%**（42/125） | ❌ 净差 **5** 个样本 |

    四条读法，缺一不可：
    1. **对照组逐位复现主配置**（46.40% / 44.00%），证明「单用例独立跑」与「整批跑」等价，下面三行可比。
    2. **通用引擎在 `pc_pin_hyst` 下的检出率与 `pc_base` 一模一样（44.00%）** —— 显式写 24/31/3 与让它自己 `'auto'` 出来的结果**完全相同**，等于当场证实了 `.model.json` 里那三个数就是它的自动估计值，钉死这一步对通用侧是空操作。
    3. **`pc_pin_hyst` 与 `pc_pin_flat` 的经典侧完全相同（都是 37.60%）** —— 因为 `ClassicEngine::readParams`（`EvalEngine.cpp:112/136`）只读 `contrast` 与 `minContrast`，**`contrastLow` 它根本不读**（`Create*ShapeModel` 的 Contrast 槽位本项目只传单个 Hlong，表达不了滞后阈值的低/高两个数）。所以 `pc_pin_hyst` **不是**参数对等的比较，真正对等的是 `pc_pin_flat`（两边都是低阈=高阈=31、最小对比度=3）。
    4. **在真正参数对等的 `pc_pin_flat` 上，差距不但没消失，还从 3 个样本扩到 5 个样本（2.40 pp → 4.00 pp）。** 结论：**这不是自动对比度估计路径的差异，是真差距，交算法侧后续。** 红线原样保留，**这三个值一个都没写进主配置**（写进去反而会把两条引擎一起拖到 37.60%/33.60%，且 `contrastLow` 只对通用生效 = 制造新的参数不对等）。
  - 顺带一个**与本条无关但值得记**的观察：经典引擎的 `'auto'` Contrast（46.40%）比显式钉死 31 好 **8.8 pp**，说明 HALCON 给经典 API 自动估的对比度在这张图上明显优于「照抄通用引擎估计值」——两条引擎的 `'auto'` 估计**本来就不该假设相同**，这也是上面第 4 点必须用 `pc_pin_flat` 而不是 `pc_pin_hyst` 下结论的原因。
- **rings_and_nuts**（**181**/0）：两引擎都 100% 检出。位置 3σ 通用 **6.676** vs 经典 **8.292**、角度 3σ 40.48° vs 50.27°——**但这条「通用更准」仍然不成立**。历次实测的差距：播种前 1.14 与 0.37（换一张噪声实现就能把结论抹掉）、播种后 1 轮 1.61、本波 3 轮 **1.62**。3 轮把它稳在 1.6 附近确实比 1 轮更可信一点，但**三轮种子仍然只是三次抽样**，`seedRounds` 加的是样本量、不是独立实验次数——要下「通用更准」的结论，得看差距的符号与量级在**多组种子**下是否稳定（§7.2 第 5 条）。故本轮仍然**不声称**通用引擎在此更准，只能说两者相当。合成谱是 `brightness [-150,0]` + `noiseSigma [0,60]` 的极端劣化（该图集本来就是 `set_shape_model_min_contrast.hdev` 的抗噪演示图），角度误差 3σ 高达 40°+ 是因为环/螺母近似旋转对称、角度本来就有歧义，不是定位失败。
- **bga_gap**（6/0）：两引擎同为 83.33%（5/6）。唯一没找到的是**参考图自身** `bga_gap_01.png`，与 printer_chip 同因——`minScore=0.83` 太高，粗层剪枝。实测扫描（classic，`aniso` + `greediness=0`，只跑这一张）：`minScore` 0.2/0.5/0.7/0.75/0.8 都在 (753.50, 551.50) 找到分数 **0.9926** 的正确匹配，0.82 跳到另一处 0.9333 的匹配，**0.83 起一个都不返回**；把 `numLevels` 从 auto 改成 2/3/5 又能回到 100%（4 仍是 83.33%）——脚本用 `NumLevels=[4,3]`（层数 + 最低跟踪层）来规避，而本项目的 `numLevels` 只有一个整数、表达不了「最低层」，故不改配置、如实记录。
  - 本波之后两引擎的 `numMatches` 已对等（都是 20），但 `count` 仍然不同：`bga_gap_02` 经典 4 个、通用 1 个。这**不是**参数不对等的残留，而是**负区域（杂波）真的在起作用**——通用引擎带 `clutter_region` + `maxClutter=0.09`，把落在杂波圆上的候选滤掉了，经典 API 没有这个能力。同理通用还多吐一列 `clutterScore`（5 张命中里 4 张为 0、`bga_gap_06` 为 0.0024），经典该列恒空。**负区域是本次升级里唯一一项经典基线在原理上就没有对应物的能力**（另一项是 `maxDeformation`）。
- **pen**（**210**/9）：两引擎检出率 **99.05%（208/210）**、误检 0，位置/角度/尺度三项误差**逐位完全相同**（位置 3σ 0.917 px、最大 4.097 px、尺度 3σ 0.008），而且 **run A 与 run B 之间也逐位相同**（§5.3.1）——210 个正样本、两条引擎、两次跑，四组数字一个字节不差。**1 轮时是 100%（90/90）**，3 轮多采的 120 个样本里有 2 个没找到；门槛 `detectRateMin=0.98` 仍然过（这就是 −0.02 余量买到的东西）。位置 3σ 反而从 1.571 降到 0.917——1 轮那次的 4.097 px 最坏样本在更大的样本量里被稀释了（`max` 仍是 4.097，说明就是同一张图）。误差比 board 大一个量级是因为合成谱带 `scale [0.85,1.15]`，而 `iso` 缩放本身有步长离散化。这一条仍是「两条 API 在同一批图上给出同一个答案」的最干净证据。
- **smd**（4/0）：两引擎同为 50%（`smd_capacitors_01/02` 命中、`03/04` 未命中），**两引擎命中时 `count` 都是 4**——本波把经典的 `NumMatches` 也接到了用例的 `numMatches=10`（终审 I3），修复前经典固定找 1 个、`count` 恒为 1，「多实例只有通用引擎有」那句话已不成立（`Find*ShapeModel` 家族本来就有 NumMatches 槽位）。03/04 未命中是因为那两张图里的电容形变/角度超出了本用例设定的搜索范围（模板取自 01 号图里的一颗标准电容，见 §5.1 探针表）。耗时通用 4.54 ms vs 经典 2.22 ms（run A；run B 是 5.22 / 2.53，倍率 2.05 → 2.06，两次一致）。本用例没有合成谱，`seedRounds` 对它一个数都没改。
- **crosses**（10/0）：**两引擎都 100%**，10 张逐张命中、`count` 都是 5，分数逐张对得上（`crosses_01` 0.7669 vs 0.7674，其余九张 0.534–0.545 对 0.534–0.544）。
  - ⚠️ **这一行是本波推翻旧结论的地方**。修复前经典只有 10%，验收记录曾据此写「通用检出率高 10 倍」「方向对通用有利」——**那是错的**。差距不来自两套 API 的能力差，而来自评测的经典基线**漏传了它本来就能传的两个参数**：本用例设了 `polarity=ignore_local_polarity` 与 `minContrast=5`，`ClassicEngine` 却把 `Create*ShapeModel` 的 Metric / MinContrast 两个槽位写死成 `"use_polarity"` / `"auto"`（终审 I1）。补上之后经典也是 100%。低对比高噪声的十字图确实要靠「忽略局部极性 + 极低最小对比度」才找得到，**这一点仍然成立**——成立的是「这两个键有用」，不成立的是「只有通用引擎能用这两个键」。
  - 耗时也随之对等：经典 **7.41 s/张（P95 13.24 s）**、通用 **7.88 s/张（P95 13.72 s）**，通用慢 **1.06 倍**（run B 是 7.24 / 7.65 s，同样 **1.06 倍**——两次跑的倍率第一次完全一致）。终审修复波之前记的「经典 0.37 s」是它少做了极性无关搜索 + 只找 1 个实例的结果，与通用不可比。`greediness=0`（穷举）+ `ignore_local_polarity` + iso 0.75–1.25 + `maxOverlap=0` 这组配置本身就是秒级的，**与选哪条 API 无关**。**生产上用这组参数必须配 `timeoutMs`**（两次跑 P95 都在 **13–13.7 s**，比 1 轮那次记的 10.9–12.7 s 还高——纯粹是本机当时负载不同，这一列固定不了）。本用例没有合成谱，`seedRounds` 对它一个数都没改。
- **brake_disk**（9/0）：两引擎都 100%，耗时经典 2.81 ms、通用 3.23 ms（**1.15 倍**；run B 2.71 / 3.13 是 1.16）。经典的耗时比终审修复波之前的 2.29 ms 涨了，原因是参数对等——本用例的 `polarity=ignore_local_polarity` 现在也下发给经典了，忽略局部极性的匹配本来就更贵。`angleExtent=90°` 下这张对比度良好的刹车盘孔对两条引擎都没有区分度。

**总评**（**已按后续波 W2 的 3 轮种子重跑再次改写**；终审修复波之前那版总评的两处结论早已被数据推翻，不保留）：

- **9 个用例里 8 个两条引擎检出率完全相同**（board / metal-parts / rings_and_nuts / bga_gap / pen / smd / crosses / brake_disk），其中 pen 连误差都逐位相同、board 逐行一致到 6 位有效数字。**唯一有检出率差距的是 printer_chip**（经典 **46.40%** vs 通用 **44.00%**，净差 **3/125 = 2.40 pp**，逐字节可复现；1 轮那版是 51.11% vs 44.44%、净差同样是 3 个样本 = 6.67 pp——**订正**：本条此前漏更新，仍写着 1 轮的百分数）。
- ~~「1 个（crosses）通用检出率高 10 倍」~~ —— **撤销**。那是经典基线漏传 `polarity` / `minContrast` 造成的假象；补齐后两引擎都是 100%（终审 I1，见 §5.4 crosses）。
- ~~「1 个（rings_and_nuts）通用更准」~~ —— **撤销，播种后仍然撤销**。播种前的复跑显示该差距在两张不同的噪声实现之间从 1.14 缩到 0.37；播种后固定为 1.61，但那只是「被钉死的一次抽样」，可复现 ≠ 有统计意义（§5.3.1、§5.4 rings_and_nuts）。
- **未过的门槛，经后续波 W4 之后只剩一条**（W2 那次是两条，性质本来就不同）：
  - ~~`board: 检出率 46.56% 低于门槛 54.00%`~~ —— **已消**，但消的是**门槛的口径断层**不是 board 的表现。W4-1 按「门槛由它评判的那一次跑自己推出来」重推为 `0.44`；`board` 的检出率一个数没动（仍是 46.5608%，两条引擎逐位相同，经典基线拿旧门槛去卡也一样红——这条从来与「通用引擎行不行」无关）。§5.4 board 已把「46.56% 这个绝对值健不健康」转记为 §7.2 第 8 条的后续项。
  - `printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080` —— **仍在，且已被 W4-2 深挖坐实为真差距**。净差 3 个样本，在样本量翻到 2.8 倍之后既没扩大也没被抹平，是容差的 3 倍；把两条引擎的对比度**显式钉成同一组值**之后差距不但没消、还扩到 5 个样本（§5.4 printer_chip 的三变体表）。**排除了「自动对比度估计路径不同」这个解释**，根因转算法侧后续课题（§7.2 第 7 条）。退出码 2 原样保留。
  - 上一版的第三条 `metal-parts` 位置 3σ **本波不再报**——不是差距消失（仍是 0.182 vs 0.070），而是按 Ruling W1-1 给它写了 `compareToClassic: false`：`maxDeformation` 是经典 API **原理上就没有**的概念，比的不是同一件事。
- **耗时**：`NumMatches` 已对等（终审 I3），耗时列现在可比；但它是墙钟量，**播种与多轮都固定不了它**，下面的倍率只能看量级。run A 的通用/经典查找耗时比是 **1.06–2.05 倍**（crosses 1.06、brake_disk 1.15、pen 1.59、printer_chip 1.64、rings_and_nuts 1.66、bga_gap 1.94、board 2.01、metal-parts 2.04、smd 2.05），run B 是 **1.06–2.27 倍**（crosses 1.06、brake_disk 1.15、pen 1.57、printer_chip 1.64、rings_and_nuts 1.72、board 2.05、smd 2.06、metal-parts 2.14、bga_gap 2.27）。**倍率随单次查找的绝对耗时上升而趋近 1**，说明通用 API 的开销是**每次查找几毫秒的固定成本**（多一层结果对象与参数字典），不是与工作量成比例的损耗。毫秒量级用例上倍率看着大、绝对值只差 1–3 ms；秒级用例（crosses 7.41 → 7.88 s / 7.24 → 7.65 s）几乎无差别。样本量 ×3 之后倍率区间比 1 轮那次（1.17–2.89 / 1.05–2.56）**收窄了**，两次跑的逐用例排序也更接近——这是样本多了以后墙钟均值本身更稳的结果，不是代码变快了。对节拍无影响。
- **经典基线现在与通用引擎参数对等**，唯二的例外是经典 API 原理上没有对应物的两项：**`maxDeformation`** 与**负区域/杂波**（`clutterFile` + `maxClutter` + `clutterScore` 输出，见 §5.4 bga_gap）。§7.2 第 3 条据此改写。

### 5.5 已采用的门槛（**后续波 W4-1 按同源数据重推**；W2 那版按 1 轮定的已作废）

W2 那一版门槛推自**1 轮种子**的实测，而实际跑的是 **3 轮**——`board` 因此红了一条纯口径断层的假警报（门槛 `0.54` 推自 1 轮的 56.52%，3 轮实测 46.56%）。W4-1 按**裁定 W4-1**（§3.7）把这个断层消掉：**门槛一律由它要评判的那一次跑自己推出来**（同源），公式仍是本节原有的三条，只把措辞里两处含混明确掉。

**推导公式**（本波逐字执行，不做任何逐用例微调；实测列一律取 `generic` 行——门槛评的是通用引擎）：

| 键 | 公式 | 取整方向 | 缺省 |
|---|---|---|---|
| `detectRateMin` | 实测检出率 **− 0.02** | **向下**取两位小数（min 门槛向下 = 更宽松） | 必写 |
| `falsePosRateMax` | 实测误检率 **+ 0.01**（上限 1） | **向上**取 3 位有效数字（max 门槛向上 = 更宽松） | 必写 |
| `posErr3SigmaMax` | 实测位置 3σ **× 1.5** | 同上 | 实测 3σ 为 0 或非有限 ⇒ **不写该键**（落 `EvalGates` 的恒过缺省） |
| `angleErr3SigmaMax` | 实测角度 3σ **× 1.5** | 同上 | 同上 |

> **两处措辞订正**（相对 W2 版本，如实记下，不是偷偷改口径）：
> ① 误检率原写「实测误检率**向上取整到 0.01**」。那个读法在实测 0.00% 的七个用例上推出的是 `0.00`——**零余量**，与 `detectRateMin` 的 −0.02、3σ 的 ×1.5 根本不是一个尺度，任何一次一个负样本的抖动都会红。本波按控制端 W4 简报的明确写法取「实测 **+ 0.01**」，七个用例因此各拿到 0.01 的余量，`metal-parts` 由 `0.12` 变 `0.122`。
> ② 三个 max 键的取整方向此前没写死，本波统一成「**向上**取 3 位有效数字」——向上 = 门槛更宽松，保证「取整」这一步本身绝不会把一条刚好压线的用例判红。
>
> **重推门槛是裁定，不是调参。** 本波**一个用例参数都没动**（`minScore` / `greediness` / `numMatches` / ROI / 合成谱 / 通配 / `compareToClassic` 一个字节没改），改的只有 `gates` 段。W4-2 那次「显式钉死对比度」的探针跑在 `.tmp_test/` 的独立配置里，其结论恰恰是**不**把值写进主配置（见 §5.4 printer_chip），所以主配置的 `params` 维持原样。

- **逐用例 `gates`**（W1-1 已把 `gates` 下放到 `cases[]`，写了就整段覆盖全局）：按上表逐用例算出，见下面的推导表。
- **全局 `gates`**：取九个用例里**各键最宽**的那一套，只在用例漏写 `gates` 时兜底（现在 9 个用例全都写了自己的，所以它一次都没被用到）：

```json
"gates": { "detectRateMin": 0.42, "falsePosRateMax": 0.122, "posErr3SigmaMax": 10.1, "angleErr3SigmaMax": 60.8 }
```

**推导表**——实测列逐字取自本波**最终那一次跑**的 `eval_out/sm/summary.json`（`generic` 行），而这份 summary **就是被这套门槛评判的那一份**：同源，不再有 W2 那种「门槛按 1 轮定、跑的是 3 轮」的断层。九个用例的 `gatePass` **全部通过**（唯一剩下的那条门槛行是无条件的「不劣于经典」，不是本表）。

| 用例 | 正/负样本数 | 实测检出率 | ⇒ `detectRateMin` | 实测误检率 | ⇒ `falsePosRateMax` | 实测位置 3σ | ⇒ `posErr3SigmaMax` | 实测角度 3σ | ⇒ `angleErr3SigmaMax` | 判定 |
|---|---|---|---|---|---|---|---|---|---|---|
| board | 189 / 9 | 46.5608%（88/189） | **0.44** | 0.0000% | **0.01** | 0.035616 | **0.0535** | 0.008944 | **0.0135** | ✅ 全过 |
| metal-parts | 195 / 9 | 97.9487%（191/195） | **0.95** | 11.1111% | **0.122** | 0.182133 | **0.274** | 0.203322 | **0.305** | ✅ 全过 |
| printer_chip | 125 / 0 | 44.0000%（55/125） | **0.42** | 0.0000% | **0.01** | 0.034076 | **0.0512** | 0.002965 | **0.00445** | ✅ 全过（但输给经典，见下） |
| rings_and_nuts | 181 / 0 | 100.0000%（181/181） | **0.98** | 0.0000% | **0.01** | 6.676437 | **10.1** | 40.481168 | **60.8** | ✅ 全过 |
| bga_gap | 6 / 0 | 83.3333%（5/6） | **0.81** | 0.0000% | **0.01** | 0（无合成真值） | 不写 | 0 | 不写 | ✅ 全过 |
| pen | 210 / 9 | 99.0476%（208/210） | **0.97** | 0.0000% | **0.01** | 0.917195 | **1.38** | 0.262738 | **0.395** | ✅ 全过 |
| smd | 4 / 0 | 50.0000%（2/4） | **0.48** | 0.0000% | **0.01** | 0 | 不写 | 0 | 不写 | ✅ 全过 |
| crosses | 10 / 0 | 100.0000%（10/10） | **0.98** | 0.0000% | **0.01** | 0 | 不写 | 0 | 不写 | ✅ 全过 |
| brake_disk | 9 / 0 | 100.0000%（9/9） | **0.98** | 0.0000% | **0.01** | 0 | 不写 | 0 | 不写 | ✅ 全过 |

**门槛与 W2 版本的逐项变化**（左 = W2 按 1 轮推、右 = 本波按同一次 3 轮跑推）：`board` `0.54 → 0.44`（消掉断层，红灯随之消失）、`metal-parts` `0.92 → 0.95` 与 `0.51/0.61 → 0.274/0.305`（3 轮实测更好也更稳，门槛跟着收紧）、`pen` `0.98 → 0.97` 与 `2.36/0.68 → 1.38/0.395`、`rings_and_nuts` `11.4/68.7 → 10.1/60.8`、`printer_chip` `0.056/0.005 → 0.0512/0.00445`；`printer_chip / bga_gap / smd / crosses / brake_disk` 的 `detectRateMin` 与 1 轮推出的值**恰好相同**（0.42 / 0.81 / 0.48 / 0.98 / 0.98），因为这五个用例的检出率在 1 轮与 3 轮之间没变、或变得不足 0.01。

逐键数一遍，免得「同源重推」听起来像一次整体放水：

- `detectRateMin`：**1 条收紧**（metal-parts 0.92 → 0.95）、**2 条放宽**（board 0.54 → 0.44、pen 0.98 → 0.97）、**6 条不变**。两条放宽的都是因为 3 轮实测本来就比 1 轮低（board −9.96 pp、pen −0.95 pp），不是为了让它们变绿——board 那条正是本波要消掉的断层。
- 两个 3σ 键（只有 5 个用例设）共 10 条：**9 条收紧**（最狠的是 metal-parts 0.51 → 0.274、pen 2.36 → 1.38），**1 条放宽**（board 角度 0.009 → 0.0135，因为 1 轮那次的角度 3σ 偏小）。
- `falsePosRateMax`：**9 条全部放宽**，但那是上面「订正 ①」的直接结果（零余量 → 0.01 的余量），不是按实测调的——除 metal-parts 外八个用例的实测误检率都是 0.0000%。

> ⚠️ **同源不等于万能，这套门槛仍然只对「同一台机器 + 同一个可执行文件 + 同一份配置」免疫。** 换机器 / 换 HALCON 版本 / 改一次合成谱 / 换一组种子，边界样本照样会翻，四个小样本用例（smd 4 个正样本 = 1 个样本 25 pp、bga_gap 6 个 = 16.7 pp、brake_disk 9 个 = 11.1 pp、crosses 10 个 = 10 pp）上翻一个就够破线。−0.02 的余量在这四个用例上**买不到一个样本**，这个结构性问题本波一点没动（§7.2 第 5 条）。
>
> ⚠️ **门槛同源重推会掩盖「本次跑得比上次差」这件事。** 按定义，任何一次跑都能给自己推出一套全绿的门槛——本表能证明的只有「这一次跑内部自洽」，**不能**证明性能没有退化。要看退化得比历次的**实测列**（不是门槛列），本节保留了逐项变化那一段就是为此。真正的回归防线应当是「门槛定死一次、后续只跑不改」，那需要先有一次被认可为基线的跑，属后续课题。

- 没有 `synthetic` 段的四个用例（bga_gap / smd / crosses / brake_disk）样本数不受 `seedRounds` 影响，「1 个样本 = 10–25 pp」这个结构性问题**一点没变**——`seedRounds` 只能给有合成谱的用例加样本量，给它们补样本得补真图（§7.2 第 5 条）。
- **9 个用例的 `gatePass` 本波全过**（W2 那次是 8 过 1 红）。`board` 那条红灯消失**不是因为它变好了**——它的检出率一个数没动（两次跑都是 46.5608%，88/189，两条引擎逐位相同），消失的是「门槛按 1 轮定、跑的是 3 轮」这个断层本身。
- 3 轮把 `board` 的检出率从 56.52% 拉到 46.56%、`pen` 从 100% 拉到 99.05%，方向都是**变难**。这不是"更差了"，而是**第 0 轮（旧的那一轮）本身就是一次偏乐观的抽样**：多采两轮之后，`±180°` 旋转 + 遮挡 + 噪声的组合里落在 `minScore` 线下面的样本被抽出来了。这恰恰是 `seedRounds` 要买的东西——**样本量上去之后，单次抽样的运气成分被摊薄**，代价就是所有按 1 轮定的门槛都得按 3 轮重定一次，也就是本波 W4-1 做的事。

#### 样本量与容差（**终审 I3 的后半段；裁定 W1-1 已落地，本节保留推导原文**）

「通用不劣于经典」这条**无条件**门槛（`EvalRunner.cpp` 的 `b.dDetectRate < a.dDetectRate`）目前**检出率与误检率零容差**——差一个样本就红灯。上表第 3 列说明了这为什么危险：

- `smd` 只有 **4** 个正样本，**1 个样本 = 25 个百分点**；`bga_gap` 6 个 = 16.7 pp；`brake_disk` 9 个 = 11.1 pp；`crosses` 10 个 = 10 pp。这四个用例上，任何一次一个样本的抖动都会直接把跑批判红。
- `board` 在**播种前当场演示**过这种抖动：run A 38/69、run B 37/69，**两条引擎同步变**（§5.3.1）。当时两边同步所以没触发门槛，但只要哪次不同步，就是一次纯噪声红灯。**本波的播种（裁定 C-1）把这种抖动在「同一台机器 + 同一个可执行文件」上消掉了**（播种后 board 稳定在 39/69，连跑两次逐字节相同），但它**并不能**让门槛对「换机器 / 换 HALCON 版本 / 改一次合成谱 / 换一个种子」免疫——那时边界样本照样会翻，小样本用例上翻一个就是 10–25 pp。所以下面的容差建议**仍然成立**，播种只是把「每次跑都可能红一次」降成「换环境才可能红一次」。
- 反过来，`printer_chip` 的 45 个样本上净差 3 个 = 6.67 pp，**逐字节可复现**（该用例合成谱无噪声，播种前后一个数没变）——这一条是真信号，不该被容差放过。

当时建议二选一（或组合）：① 给检出率比较加一个**按计数**的容差（宽容 1 个样本）；② 给该项加一个**样本量下限**（例如 `nPositives >= 30` 才启用）。

**已裁定并落地（Ruling W1-1，见 §3.6）：采纳 ①，不采纳 ②。** 检出率与误检率各加「1 个样本」的容差（`1/正样本数`、`1/负样本数`，负样本为 0 时整条不比），位置 3σ 沿用既有的 ×1.05 + 0.01。不采纳 ② 的理由：样本量下限是把四个小样本用例整个**排除在门槛之外**——那是不看，不是看得更准；容差则对所有用例一视同仁地只放行一个样本的抖动。判据实现在 `EvalReport::compareToClassic`（W2-0 从 `EvalRunner` 抽出的纯函数），边界由 `TestEvalCore` 的 5 组用例钉死：差 1 个恰好放行、差 2 个必报、负样本为 0 跳过、3σ 非有限跳过、3σ 恰在上限放行且超一个 ULP 必报。

**本波的实测印证了这个选择**：`printer_chip` 在 3 轮下容差降到 0.008（1/125），净差 3 个样本 = 0.024 **照样红**；而 `pen` 多采两轮后掉的那 2 个样本（100% → 99.05%）两条引擎同步掉、根本没触发这条门槛。**根治小样本仍然只能补样本**——`seedRounds` 帮不到没有合成谱的那四个用例（§7.2 第 5 条）。

原先挂着的五件待决事，**经后续波 W4 之后**的状态：

| # | 待决事 | 状态（W4 后） |
|---|---|---|
| ① | `metal-parts` 的 `maxDeformation=4` | **已决**：保留，并按 Ruling W1-1 用 `compareToClassic: false` 退出比较（认可「参数不对等」的解释；要严格可比的基线仍需另跑一次去掉它的，§7.2 第 3 条） |
| ② | `printer_chip` 的差距（3 轮下 2.40 pp / 3 个样本） | **W4-2 已深挖，结论出了但差距没消**：显式钉死三个对比度参数后差距**仍在、且更大**（4.00 pp / 5 个样本），排除了「自动对比度估计路径不同」这个解释。红线原样保留、退出码 2 原样保留、主配置参数一个字没改。完整数字见 §5.4 printer_chip，**根因转为算法侧后续课题**（§7.2 第 7 条） |
| ③ | `crosses` 的 `timeoutMs` | **仍未决**（本波未动）：实测 P95 13.2–13.7 s（两条引擎都是），更加说明生产上必须配 |
| ④ | 样本量容差怎么加 | **已决**：采纳 ①（按计数容差），见上 |
| ⑤ | `board` 的 `detectRateMin=0.54` 按 1 轮定、3 轮实测 46.56% | **W4-1 已决**：按「门槛由它评判的那一次跑自己推出来」重推为 **0.44**，红灯随之消失。**注意这条决的是门槛口径，不是 board 那 46.56% 本身**——「四项全开的合成谱是不是太狠、46.56% 这个绝对值健不健康」仍然没人回答过，只是它现在不再以「门槛红灯」的形式提醒你（§5.4 board） |

---

## 6. 人工验收清单

P2 的窗口行为无法用 doctest 覆盖（裁定 R10：`TestMain` 是 `QCoreApplication`，构造不了 QWidget），全部走人工。

> **2026-09-08 后续波 W3 已把这 19 条跑了一遍**（末列由「☐ 待用户填」改成实测判定）。执行方式：一次性驱动程序 `.w3accept/`（跑完已整目录删除、根 `CMakeLists.txt` 的临时 `add_subdirectory` 已 `git checkout --` 回退），照 `src/10应用/main.cpp` 的 `assembleAndStart` 五步接线起真编辑器，方案是「图像源(board_01.png) → 形状匹配」两节点一工位；程序化交互**只走公开口子**（`FlowEditController::openStation`、`QMetaObject::invokeMethod(PropertyPanel,"buttonPressed"/"roiEditRequested")`、按钮按文本 `click()`、下拉 `setCurrentIndex`），**不合成鼠标事件**（合成拖放/右键会挂死，见 §6.2 第 1 条）。模态弹框由一个 100 ms `QTimer` 看守 `activeModalWidget()` 取正文后 `accept()`，下表引的「提示原文」即由此取得。
> **计数：✅ 16 条（1,2,3,4,5,6,7,8,9,11,12,12b,15,16,17,18）· ❌ 1 条（10）· 需真人 2 条（13,14）。** 其中 **1 / 5 / 12 带「附条件」**、**2 / 13 / 14 各有一半已 ✅ 另一半需真人**——逐条限定见 §6.1，三条产品缺陷见 §7.1 的 **D1–D3**。

| # | 步骤 | 预期 | 依据 / 怎么测 | 判定（W3 实测） |
|---|---|---|---|---|
| 1 | 用升级前保存的 `recipes/*.json` 打开界面 | 加载不报错；形状匹配节点参数树多出「缩放」组与专家层新键，缺省值如 spec §4（`scaleMode=none`、`numMatches=1`、`maxClutter=0.1`、`subpixel=least_squares_high`…） | spec §10；`ShapeMatchParams.cpp:26-83` 的 `specs()` | **✅（附条件）** |
| 2 | 旧 `.shm` 节点首次运行 | 有参考图 → 自动重训出同 stem 的 `.gshm`；把 `refImage` 清空再跑 → ConfigError，文案含「旧版」 | 裁定 R1 / T3-3；`TestShapeMatch.cpp` 已覆盖算子侧，此处验界面提示 | **✅ 前半 + 需真人（文案）** |
| 3 | 点「训练」 | `recipes/assets/<工位>/<节点>.ref.contours.hobj` 与 `<节点>.ref.model.json` 出现（连同 `.ref.png` / `.ref.gshm`） | spec §5.1 资产表；直接看目录 | **✅** |
| 4 | 点「编辑掩模」 | 底图切到参考图；预览条变成区域编辑条；**冻结键与工位下拉禁用** | Task 6/7/8 | **✅** |
| 5 | 画矩形 →「加入」；再画圆 →「加入」 | 累计区域半透明显示；两块显示为并集 | Task 8；⚠️ 半透明是否真生效见 15 | **✅（附条件）** |
| 6 | 点「撤销」/「清空」 | 「撤销」只去掉最后一笔；「清空」全空 | `TestRegionEdit.cpp` 已覆盖状态机，此处验界面 | **✅** |
| 7 | 点「完成」 | `<节点>.mask.hobj` 出现；参数树 `maskFile` 更新；`trainRequest` +1；画布节点颜色随重训变化 | 裁定 T8-2（落盘前裁到参考图图幅） | **✅** |
| 8 | 再次点「编辑掩模」 | 载入现有区域，可继续追加 | Task 8 | **✅** |
| 9 | 进会话后点「取消」 | 不改文件、不改参数 | Task 8 | **✅** |
| 10 | 点「编辑负区域」重复 4–9；再故意把负区域画到与模型轮廓相交处后「完成」 | 操作同掩模、叠显颜色不同；相交时训练失败弹框，**文案含「相交」** | 裁定 T4-2（HALCON #8515 译成中文） | **❌**（「弹框 + 含『相交』」一半不成立，缺陷 **D1**） |
| 11 | 区域编辑条里把顶点数下拉选到 6 → 点「新图形」 | 画布上出现正六边形，顶点可拖动 | 裁定 R6（不依赖 V4 的交互加点） | **✅** |
| 12 | 点「检视」 | 参考图上叠显模型轮廓 / 训练域矩形 / 掩模 / 负区域 / 原点十字；信息条回显对比度（低/高/最小）、层数与训练时刻；点「关闭」回到实况 | Task 9；⚠️ 渲染细节见 17 | **✅（附条件）** |
| **12b** | 把 `<节点>.ref.model.json` 手工改坏（删掉 `domainCentroidRow` 那一行）再点「检视」 | 弹「训练摘要不完整（可能正在重训），请稍后再试：<路径>」并**不进静态图**（不是把轮廓画到左上角） | 终审 I2 / 裁定 F-1；`FlowEditController::beginInspect` 的缺键校验 | **✅** |
| 13 | 把 `numMatches` 设成 3 再运行 | 运行画面叠加三组轮廓；检查项面板多一行「个数」（`countMin` 缺省 1 > 0） | 裁定 T3-2 第②条 | **需真人**（「个数」行 ✅；三组轮廓本图上无从验证） |
| 14 | 把 `timeoutMs` 设成 1，在大图上运行 | 节点状态是 **Ok**（不是故障色），结果「未找到」，文案含「超时」 | 裁定 R4 / Task 5；spec §5.6 | **需真人**（状态 Ok + 未找到 ✅；「文案含超时」界面无通路，缺陷 **D2**） |
| **15** | 会话未开启时看预览条 | 隐藏的区域编辑条**零高度**，不占版面、不留空白条 | Task 7 评审 ⚠️ 运行时项（无法自动测） | **✅** |
| **16** | 观察累计区域的填充 | `SetColor("#rrggbbaa")` 的 alpha 真的生效（半透明），而不是被 HALCON 静默忽略后画成不透明实心块 | Task 6 评审 ⚠️ 运行时项 | **✅** |
| **17** | 画多边形后「加入」，再「检视」看轮廓 | 多边形取参不重复首点（代码已去重）；检视叠显与运行画面的轮廓密度一致（裁定 P2 的两份拷贝没漂移） | Task 6/9 评审 ⚠️ 运行时项 | **✅** |
| **18** | 空区域场景：新建图形后不「加入」就「完成」 | 不抛异常、不留半个编辑态；按「取消掩模」处理（裁定 T8-2 裁后为空的路径） | Task 6 评审 ⚠️ DispObj 空区域是否抛 | **✅** |
| **T8-1**（重入闸，原表无独立编号） | 会话期再点「训练」/ 再发 `roiEditRequested` | 两条路径都被拒、会话不被打断、无副作用 | 裁定 T8-1 | **✅** |

（末行 T8-1 是 W3 顺带验的**第 20 行**，不在原表的 19 条里，上面的 16/1/2 计数不含它。）

### 6.1 逐条实测依据（后续波 W3，2026-09-08 21:20–21:50）

W3 共跑了 4 轮，结论取自其中两轮：**run 2**（`modelRoi=[60,60,190,345]`，左上低对比区——模型区域不与「新图形」恒定居中的默认图形重叠）给出第 7 条的落盘链证据；**run 3/4**（`modelRoi=[450,470,580,755]`，脚本原 ROI、图心高对比区，模型分数 0.9775）给出第 12/13/14 条与全部 9 张截图。**两轮 ROI 不同不是反复试凑**：默认图形恒定居中（中心 `(H/2,W/2)`、半径 `min(H,W)/4`），模型 ROI 若也在图心就会被掩模整个吃掉（缺陷 D3）。

| # | 依据（截图 / 文件与参数 / 提示原文） |
|---|---|
| 1 | 参数树实测：现场 `模型{模型区域,训练,编辑掩模,编辑负区域,检视} / 查找{最低分数,起始角,角度范围,最大重叠,查找个数,排序} / **缩放{缩放模式}**`；专家 `输入{输入图键} / 模型{参考图,模型文件,**掩模文件**,**负区域文件**,训练计数} / 建模{金字塔层数,对比度（高阈）,**对比度（低阈）**,**最小对比度**,**极性**,**最大形变**} / 查找{贪婪度,亚像素,超时} / **原点{原点行偏移,原点列偏移}** / **负区域{杂波对比度,杂波上限}}`。「缩放」组下**只出现「缩放模式」**而没有 iso/aniso 范围键，正是 `scaleMode=none` 缺省 + `lstShowWhen` 生效的直接证据。截图 `sm-accept-01-before-train.png`。**附条件**：用的是新建的两节点方案，**不是**一份真正「升级前保存」的旧配方文件（`recipes/` 全程未读写） |
| 2 | `modelFile=assets/工位1/legacy_sm.shm` → 重训后 `legacy_sm.gshm=有 .contours.hobj=有 .model.json=有 legacy_sm.shm=无`、节点 `status=0`（Ok）；`refImage` 清空后节点 `status=3`（ConfigError）✅。**需真人的一半**：「文案含『旧版』」界面上看不到——错误文本停在算子的 `ctx.strError`，不进 `DisplayPack`（缺陷 **D2**）。截图 `sm-accept-09-legacy-shm.png` |
| 3 | 弹框原文「已保存参考图并提交训练请求：\n E:/…/assets/工位1/形状匹配.ref.png\n\n建模在下一轮由工位线程执行，请看画布该节点的颜色确认结果。」；30 s 内四份资产齐（`ref.png` / `ref.gshm` / `ref.contours.hobj` / `ref.model.json`）；`.ref.model.json` 键 = `[clutterFile,contrastHigh,contrastLow,domainCentroidCol,domainCentroidRow,maskFile,minContrast,numLevels,originCol,originRow,paramDigest,refImage,roi,trainedAt]`。截图 `sm-accept-02-after-train.png` |
| 4 | `区域条 visible=true height=29`；`静态底图=是`；`HalconView.top=68`（会话前 35）；`ROI 确定键 visible=false`、`冻结键 enabled=false`、`工位下拉 enabled=false`；区域条标题「掩模编辑」、信息「选形状 → 新图形 → 拖好 → 加入」。截图 `sm-accept-03-mask-session.png` |
| 5 | rect1「新图形」→ `roiEditing=true`；「加入」后无失败提示、区域条右侧「已加入 1 笔」、画面出现半透明黄色矩形。截图 `sm-accept-04-mask-rect-added.png`。**附条件**：矩形与多边形是**两次分别演示**（撤销后才换形状），**没有把两块图形同屏成并集**——「两块显示为并集」这半需真人补一张 |
| 6 | 加入一笔后第一次「撤销」无提示（撤成功）；第二次「撤销」提示原文「**没有可撤销的图形**」；「清空」在第 18 条场景里用过，清空后「完成」按空区域处理 |
| 7 | run 2：「完成」提示「已保存掩模并提交重训 工位1/形状匹配」；`.mask.hobj 存在=是`、`maskFile=assets/工位1/形状匹配.mask.hobj`、`trainRequest 1 → 2`；重训后 `.ref.model.json` 的 `maskFile` **非空**、`trainedAt=2026-09-08T21:35:10`。画布节点颜色随重训变化：截图 06（NG 橙框）vs 截图 08（OK 黄框）。收尾 `区域条已隐藏=是 静态底图已退出=是` |
| 8 | 再次点「编辑掩模」→ 信息条原文「**已载入现有区域，可继续追加**」 |
| 9 | 进会话画一笔后「取消」：`文件大小 2958（之前 2958）`、`maskFile` 同前、`面积 150417（之前 150417）`；`静态底图已退出=是 区域条已隐藏=是 HalconView.top=35`（与会话前逐像素一致） |
| 10 | **成立的部分**：负区域会话标题「负区域编辑」、叠显为**红色**且与掩模的黄色不同（截图 `sm-accept-07-clutter-session.png`，放大后 RTL8139D 丝印透过红色可读）；「完成」→ `.clutter.hobj 存在=是`、`clutterFile=assets/工位1/形状匹配.clutter.hobj`、提示「已保存负区域并提交重训 工位1/形状匹配」。**不成立的部分**：把负区域画在与模型轮廓相交处并「完成」后，**界面上没有任何弹框、也没有任何文字**，只有画布节点转故障色（实测 `status=3` ConfigError）。根因是结构性的 → 缺陷 **D1** |
| 11 | 形状选「多边形」→ 顶点数框 `visible=true value=6`；「新图形」→ `roiEditing=true`；「加入」无失败提示；落盘 `.mask.hobj` 面积 **150417**，与「外接半径 `r=min(H,W)/4=240` 的正六边形」理论面积 **149649** 相差 **0.5%**。截图 `sm-accept-05-mask-polygon.png`（顶点手柄可见） |
| 12 | `静态底图=是`、`区域条 visible=true`、「关闭」按钮=有；信息条原文「**对比度 低/高/最小 = 9/14/4 · 层数 5 · 训练于 2026-09-08T21:42:47**」。截图 `sm-accept-06-inspect.png` 放大后可见训练 ROI 矩形（淡蓝）、模型轮廓（绿，Realtek logo 与 `RTL8139D / 59053S1` 丝印逐笔画出）、掩模（黄色半透明六边形）三层叠显；「关闭」→ `静态底图已退出=是 区域条已隐藏=是`。**附条件**：检视那一刻 `clutterFile` 为空，**负区域叠显与原点十字未在同一张图上验证**，需真人补一次（先画负区域 → 训练成功 → 再检视） |
| 12b | 删掉 `.ref.model.json` 的 `domainCentroidRow` 后点「检视」→ 弹框原文「**训练摘要不完整（可能正在重训），请稍后再试：E:/DevelopmentTools/Quartz/build/Debug/recipes/assets/工位1/形状匹配.ref.model.json**」；`未进静态图=是`、`区域条仍隐藏=是`。随后已把文件按原字节改回 |
| 13 | **✅ 的一半**：`countMin=1>0` 时检查项面板确实多一行「个数」——实测 `检查项 [分数=0.978 ok=true · 个数=1.000 ok=true]`，预览条摘要原文「**分数 0.977506 OK · 个数 1 个 OK**」。**需真人的一半**：`numMatches=3` 的「三组轮廓」在 board_01 上无从验证——该图只有一个实例，`numMatches` 1→3 前后 `count` 都是 1、图元数都是 61。需换一张含同模板多实例的图（`smd/smd_capacitors_01.png` 评测里 `count=4`，或 `crosses/crosses_01.png` `count=5`）。截图 `sm-accept-08-nummatches3.png` |
| 14 | **✅ 的一半**：`timeoutMs=1` 后节点 `status=0`（**Ok，不是故障色**）、`检查项 []`、`图元数 0`（未找到）。**需真人的一半**：「文案含『超时』」界面上看不到——`ShapeMatchTool.cpp:497` 把 `超时（timeoutMs=1）` 写进 `ctx.strError`，而 `DisplayPack` 不带错误文本（缺陷 **D2**） |
| 15 | 会话前 `区域编辑条 visible=false`、`HalconView.top=35`；会话中 `visible=true height=29`、`HalconView.top=68`（差 33 = 编辑条 29 + 间距）；会话后 `HalconView.top=35`，与训练前**逐像素一致**。即隐藏态在布局里**零占位**（`height()` 属性仍返回 30，但控件不可见、`QVBoxLayout` 不给它分空间——判 ✅ 的依据是后者，见 §6.2 第 4 条）。截图 `sm-accept-01-before-train.png` vs `sm-accept-03-mask-session.png` 的预览图上沿 |
| 16 | `SetColor("#rrggbbaa")` 的 alpha **确实生效**：截图 `sm-accept-04-mask-rect-added.png` 放大黄色掩模区，芯片引脚、`RTL8139D` / `59053S1` / `SME TAIWAN` 丝印、Realtek logo **全部清晰可读**；`sm-accept-07-clutter-session.png` 的红色负区域同样可透视。不是不透明实心块 |
| 17 | ① 多边形不重复首点：落盘面积 150417 与正六边形理论 149649 相差 0.5%，形状正常闭合（重复首点会让 `GenRegionPolygonFilled` 的顶点序退化，实测未发生）；② 密度一致：`sm-accept-06-inspect.png`（检视叠显）与 `sm-accept-08-nummatches3.png`（运行画面叠加）的绿色轮廓目视同密度、同笔画（都把丝印文字逐字描出）⇒ 裁定 P2 的两份 `contoursToOverlay` 拷贝未漂移 |
| 18 | 「清空」→ 换 circle →「新图形」（`roiEditing=true`）→ **不点「加入」直接「完成」**：无异常、无弹框、`.mask.hobj 存在=否`（旧文件被删）、`maskFile=`（置空）、`会话已结束=是`，提示「已保存掩模并提交重训 工位1/形状匹配」。即按「取消掩模」处理（裁定 T8-2 裁后为空的路径） |
| T8-1 | 会话期 `buttonPressed("train")` 与 `roiEditRequested` 两条路径都被拒绝，工具栏提示原文「**请先完成或取消当前的区域编辑/检视**」（截图 `sm-accept-04-mask-rect-added.png` 右上角红字），且会话未被打断（`静态底图=是`）、无任何副作用 |

**截图（9 张，2400×1470，深色主题，随本波 W4 入库）**

| 文件 | 内容 | 服务的验收项 |
|---|---|---|
| `docs/images/sm-accept-01-before-train.png` | 训练前的编辑器，区域编辑条隐藏 | 1、15（对比基线） |
| `docs/images/sm-accept-02-after-train.png` | 训练后（弹框已由看守关闭） | 3 |
| `docs/images/sm-accept-03-mask-session.png` | 掩模会话开启，区域编辑条现身、冻结/工位下拉禁用 | 4、15 |
| `docs/images/sm-accept-04-mask-rect-added.png` | 矩形「加入」后半透明黄色叠显 + 重入闸红字提示 | 5、16、T8-1 |
| `docs/images/sm-accept-05-mask-polygon.png` | 六顶点多边形「加入」后 | 11、17 |
| `docs/images/sm-accept-06-inspect.png` | 检视：ROI 矩形 + 绿色模型轮廓 + 黄色掩模 + 信息条 | 12、17 |
| `docs/images/sm-accept-07-clutter-session.png` | 负区域会话，红色半透明圆 | 10、16 |
| `docs/images/sm-accept-08-nummatches3.png` | `numMatches=3` 下的运行叠加与「个数」摘要行 | 13、17 |
| `docs/images/sm-accept-09-legacy-shm.png` | 旧版 `.shm` `modelFile` + 清空 `refImage` 后的状态 | 2 |

### 6.2 跑这份清单踩到的坑（给下一个补做「需真人」两条的人）

1. **多会话并行时不要用 `.tmp_test/`**：W3 把驱动程序写进 `.tmp_test/sm-accept/`，写完三个文件后只剩最近写的那一个——同仓另一个会话按 CLAUDE.md 的「任务结束删 `.tmp_test/`」规则清了目录。改用会话唯一名（`.w3accept/`）才稳住。
2. **Windows PowerShell 5.1 解析无 BOM 的 UTF-8 脚本会炸**：截图脚本带中文注释 + `param()` 块时报「`)` 表达式或语句中包含意外的标记」，**且行号与真实行号对不上**。改成纯 ASCII 内容 + 去掉 `param()`（路径写死）后正常。
3. **截图必须由驱动程序自己定位并置顶**：`GetWindowRect(winId())` 在本机（150% DPI + Qt 原生窗口）返回 237×39 的**幻影矩形**；且截图进程不是前台进程，`SetForegroundWindow` 会被 Windows 前台锁**静默拒绝**（抓到的是别的窗口）。可靠做法是驱动程序把 `frameGeometry() × devicePixelRatioF()` 写进握手文件、并自己 `setWindowFlag(Qt::WindowStaysOnTopHint)` + 每次截图前 `raise()/activateWindow()`。
4. **（观察，非缺陷）**区域编辑条隐藏时 `QWidget::height()` 仍返回 30，但 `isVisible()==false` 且 `QVBoxLayout` 不给它分配空间——第 15 条判 ✅ 的依据是 `HalconView.top` 的 35↔68↔35，不是 `height()`。
5. **训练成功/失败、检视缺键都走模态 `QMessageBox`，会卡住事件循环**：用 100 ms `QTimer` 看守 `QApplication::activeModalWidget()`，`qobject_cast<QMessageBox*>` 成功就先记正文再 `accept()`——既解开阻塞，又正好把上表引的「提示原文」全取到了。
6. **`add_dependencies(<驱动目标> quartz)` 会被别的会话开着的 `quartz.exe` 连累**（`LNK1168`）。首次构建后就该去掉这条依赖，只编驱动目标。

---

## 7. 遗留与后续

### 7.1 遗留项（**已按全分支终审的 triage 归并；收尾微轮修掉的条目已删除**）

原表逐条转录自各任务台账的 `minor (deferred)` 行；全分支终审对每一条做了 **DROP / FIX-LATER** 判定（DROP = 已在修复轮落实、或改动收益低于噪声，不再是遗留），本表**只保留 FIX-LATER 的那些**，并合入终审自己新提的 M1–M8。DROP 掉的条目不再列出，以免看起来像还欠着的活。**收尾微轮（§3.5）修掉的三条也已从本表删除**：M3 的 `maxClutter` tip（已落到 `ShapeMatchParams.cpp`）、T11 的「经典引擎不做 validate 钳制」（已补钳制与 `polarity` 校验）、以及全局 RNG 播种（裁定 C-1）。
**后续波 W1/W2（§3.6）修掉的又从本表删除了三条**：出错 `find` 的耗时剔除（`error` 列 + `summarize` 按行过滤，W1-4）、三份模型资产的事务式提交（先全写 `.tmp` 再集中改名、失败删正式 json，W1-3）、门槛按用例下放（`cases[].gates`，W1-1；原在 §7.2 第 1 条）。第四条「无条件门槛分支无用例覆盖」缩到只剩 clutter 路径（W2-0 把「不劣于经典」抽成纯函数并补了边界用例）。
**2026-09-09（U1-d 终审 C1/C2 热修）**：**M1 已关闭**（`paramDigest` 从摆设变成 `loadModel` 的判据，`maskFile` 一致性由同一道闸盖住）——按本表既有惯例本该整行删除，此处**保留并标注为已关闭**，把落点写在原行里，便于回看这条遗留是怎么收的。同一波还落了 C1（`train()` 的文件相与 `loadModel()` 按 `assetStem` 互斥，工位线程与本地执行器并发写同一组资产不再互相毁资产）。

| 出处 | FIX-LATER 项 | 为什么留到后续 |
|---|---|---|
| T3-3 | **legacy `modelFile=.shm` 的方案每次加载都重训、永不收敛**（忠于 R1）；README ⑥「与旧方案的兼容」已写明「改成 `.gshm` 或直接清空」 | 代价从「秒级一次」变成「每次 `applyParams` 都白跑一次」（通用训练比经典慢多少**已无定论**——「2–7.6 倍」那个说法早在终审修复波就被复跑推翻、本波再次证实，只有 `bga_gap` 的几十倍是稳定的）；后续给编辑器加一条「检测到 `.shm` 建议改写」的提示即可，算子侧维持 R1 |
| T4 / **M6** | `TestShapeMatchMask.cpp` 的 `clip_region` 存取改 RAII 守卫 | `clip_region` 是**进程级全局状态**，同进程 230 个用例都受影响；现状安全（两行之间不抛），但将来谁在中间加一句 `REQUIRE`，`"false"` 就会泄漏到后面所有用例、症状出现在完全无关的文件里。4 行守卫永久消除这一类别 |
| T4 | 订正注释里仍留 `license_cti.dat` 字样 | 代码里关于许可的错误陈述会误导下一个读者（真实原因是 `clip_region`，见裁定 T4-1），删一句话的事 |
| T7 | `regionVertexCount` 注释写「4/6/8/12」，而 SpinBox 是 4–12 步长 2（含 10） | 注释与代码不符，30 秒的事（同任务的 `updateVertexVisibility()` 抽取与成员注释前缀已 DROP） |
| T8 / **M5** | `main.cpp` 经 `FlowEditController.h` 间接引入 `HalconCpp.h`，与 Ruling T6-1 刚做的事相反 | 收口只能把 `m_session` / `m_hoSessionRef` 两个值成员挪进 pimpl。不急（`main.cpp` 目前没有叫 `far`/`near` 的东西），但下一个在下游写这类变量名的人会踩到，且症状极难懂 |
| **M1** ✅ **已关闭（2026-09-09，U1-d 终审 C2 热修 `fec3c3f` + 修复轮 1）** | ~~`paramDigest` 写了从来没人读；`maskFile` 缺少 `clutterFile` 那样的一致性兜底~~ | 落点：`src/06检测工具/02形状匹配/ShapeMatchTool.cpp` 新增 `buildInputsJson()` / `buildDigest()`（摘要的原像与算法），`writeModelJsonTmp` 改用它写 `paramDigest`，`loadModel()` 读回后**逐字比对**，不一致（含老资产缺键）就作废模型、交给 `applyParams` 走「有参考图当场重训 / 没有则 `run()` 报 ConfigError」。本行原来点名的两条**都被同一道闸盖住**：① `paramDigest` 从此是判据而不是摆设；② `maskFile` 与 `clutterFile`、ROI 四角、全部建模期键一样是摘要的组成部分（键集与 `ShapeMatchParams::modelBuildInputsDiffer` 逐个对齐），于是「按无掩模训出来的 `.gshm` + 写着 `maskFile=x.hobj` 的方案」这个静默组合会被当场拒绝。本行原来那句告诫也照办了——**没有**拿整份 `toJson` 做判据（那会把查找期键的正常变更判成过期，并废掉「第二个实例只给 `modelFile` 复用」的能力），摘要只收建模输入。修复轮 1 另补一道独立的闸：当前 `refImage` 非空时还要求它与摘要里记的那张是同一个文件（换了参考图不许复用），`refImage` 为空的复用路径不受影响 |
| **M4** / Ruling F-2 | C3 的 stem 规则被抄了第三份（`FlowEditController.cpp` ← `ShapeMatchTool.cpp`），而 Ruling P2 只覆盖了 `contoursToOverlay/originCross` | stem 规则漂移会让「检视」找不到文件或找错文件（比抽稀逻辑漂移严重）。落点：`abi/` 之外新开 header-only 共享头，两边各自 include、不产生链接依赖；落在 Global 2 灰区，故不由实现者当场决定 |
| **M7** | 区域会话「完成」触发两次重训（`setParam(maskFile\|clutterFile)` 已在 `modelBuildInputsDiffer` 里，`bumpTrainRequest` 再触发一次） | 训练链本来就是这个形状，属既有惯例；白跑一次的绝对代价在带负区域的用例上不小（`bga_gap` 通用训练 320 ms vs 经典 5 ms，两次跑都稳定）。若 `Solution::setParam` 支持批量提交，这里合成一次更好 |
| **M8** | 四条小疵：`m_strNoModelReason` 在某条路径上保留上一轮旧文案；`run()` 每实例发 8 次 `GetGenericShapeModelResult`（`numMatches=20` 时 160 次往返，可用 `"all"` 选择器每字段取一次）；`EvalConfig.cpp` 对「合法 JSON 但根不是对象」打印 `err.errorString()`（即「no error occurred」）；`EvalReport::csvLine` 不做引号转义（文件名含逗号会串列） | 均不影响正确性；后两条在配置写错/文件名含逗号时能省一次排查 |
| T11 | 训练失败会丢弃**已完成用例**的汇总 | 一次跑批因为第 9 个用例训练失败就全丢，改成记一行跳过该用例更合理 |
| **D1** / §6-10（W3 人工验收） | **区域会话「完成」之后，重训失败在界面上一句话都不说。** §6-10 的预期「相交时训练失败**弹框**，文案含『相交』」在当前实现下**不可能发生**：`FlowEditController::onRegionFinish`（`src/09界面/编辑器/FlowEditController.cpp:1105-1118`）只写文件 + `setParam` + `bumpTrainRequest` 就 `endRegionSession()` 并提示绿色的「已保存…并提交重训」，注释自己写着「**这里只提交计数、不等结果**」；真正的 `train()` 在工位线程的 `applyParams` 里异步跑，失败只体现为画布节点故障色。算子那边确实按裁定 T4-2 把 HALCON #8515 译成了含「相交」的中文，但**没有任何界面通路能显示它** | 这是**验收项写得过于乐观**，不是回归——异步提交的形状是 Task 8 就定下的。方案（一句话）：**给编辑器补一条「上一轮重训失败：<原因>」的回读提示**（重训完成后轮询该节点的错误文本，非空就弹一次），比反过来把 §6-10 的预期改成「节点转故障色」更值。**在处置方案定下来之前，§6 的预期文案原样保留**（裁定 W4-3），免得记录看起来像验收全过 |
| **D2** / §6-2、§6-10、§6-14（W3 人工验收） | **算子的失败/未找到原因文本在界面上全线不可见（结构性缺口，一次影响三条验收项的一半）。** `ShapeMatchTool.cpp:434` 写 `未找到（minScore=…）`、`:497` 写 `超时（timeoutMs=%1）`、旧版 `.shm` 无参考图写含「旧版」的 ConfigError，**全部落在 `ctx.strError`**；而界面唯一的数据源 `DisplayPack`（`src/01视觉内核/DisplayPack.h`）只带 `NodeBrief{strNode,status,nUs,bOk}` 与 `CheckItem`，**没有错误文本字段** | 方案（一句话）：**`NodeBrief` 加一个 `strError`**（或在编辑器/运行画面的节点 tooltip 里回读一次 `ResultTable`），编辑器训练/运行后轮询该节点的错误文本，非空就提示。不做的话，§6-2 / §6-10 / §6-14 里「文案含 X」的那三个半条判据**在人工验收清单里事实上不可执行**，永远只能靠算子侧单测——那等于这三条验收项名存实亡。D1 的回读提示也依赖这条先落地 |
| **D3** / §6-7（W3 人工验收） | **掩模盖满整个训练域时训练静默失败**（D1 的同一根，但**更容易误触**）：实测 `modelRoi` 取图心 + 默认「新图形」（几何**恒定居中**：中心 `(H/2,W/2)`、半径 `min(H,W)/4`）⇒ 掩模把训练域整个吃掉 ⇒ `.mask.hobj` 已落盘、`maskFile` 已进方案、`trainRequest` 已 +1，但 `.ref.model.json` 30 s 内不更新、节点转 ConfigError，**用户看到的却是绿色的「已保存掩模并提交重训」** | 真实使用里很容易撞上（默认图形就在图心，而模型 ROI 多半也在图心）。方案（一句话）：**「完成」前加一条预检——裁到图幅后的掩模若覆盖整个训练域就当场拒绝并说明**，不等异步重训失败；这条不依赖 D2，可以先做 |
| T11 | clutter 路径仍无用例覆盖 | 「通用不劣于经典」那一半已在后续波 W2-0 收口（抽成 `EvalReport::compareToClassic` 纯函数 + 5 组边界用例：差 1 个样本放行 / 差 2 个必报 / 负样本为 0 跳过 / 3σ 非有限跳过 / 3σ 恰在 ×1.05+0.01 上放行、超一个 ULP 必报）。剩下的 clutter 路径（`clutterCircles` → 负区域 → `maxClutter` 过滤）仍只有 `bga_gap` 这一次端到端跑批的实测，没有专门的用例 |

### 7.2 本次评测暴露、值得后续做的

1. ~~**`gates` 应下放到逐用例**（§5.5）~~ —— **后续波 W1-1 已做**：`EvalCase` 加了可选 `gates`（写了就整段覆盖全局，不是逐键合并），9 个用例本波都写了自己的一套（§5.5）。本条不再是遗留，保留条目只为让读旧版记录的人对得上号。
2. **`numLevels` 表达不了 HALCON 的「最低跟踪层」**：脚本用 `NumLevels=[4,3]` 规避高 `min_score` 在粗层剪枝的问题（§5.4 bga_gap / printer_chip 两处实测），本项目的 `numLevels` 只有一个整数。若现场遇到「分数明明很高却找不到」，目前只能靠调低 `minScore` 或试不同 `numLevels` 绕。
3. ~~**经典基线与通用引擎的参数集不对等**~~ —— **本波已修大部分**（终审 I1/I3，裁定 F-1）：`polarity` / `minContrast` / `numMatches` 三个键经典 API 本来就有对应槽位，已补齐下发，`crosses` 的假差距因此消失、耗时列因此可比。**剩下真正没有经典对应物的只有两项**：`maxDeformation`（`create_*_shape_model` 家族无此槽位，影响 metal-parts）与**负区域/杂波**（`clutterFile` / `maxClutter` / `clutterScore`，影响 bga_gap 的 `count`）。若要做严格 A/B，给评测配置加一个「只用两边都支持的键」的开关仍然有价值，但现在只需要屏蔽这两项。
4. **`crosses` 那组参数的耗时**（P95 10.9–12.7 s，**两条引擎都是**）需要配 `timeoutMs` 才能上产线——这是配置本身的代价，与选哪条 API 无关。
5. **换多个种子跑，才能把「一次抽样」升级成结论**（裁定 C-1 的直接后续，**后续波 W1-2/W2 做掉了一半**）。已做：`synthetic.seedRounds`（第 r 轮用 `seed + r` 重采一批，几何与噪声同源），本波九个用例里有合成谱的五个都设成 3 轮，合成样本 280 → 840；「按 §5.5 的容差方案让门槛对 ±1 个样本免疫」也已落地（Ruling W1-1）。**仍然欠着的两件**：
   - **多轮 ≠ 多次独立实验**。`seedRounds` 加的是**样本量**（3 轮的样本拼成同一个统计池），要判断「通用比经典准 X」这种差距的**符号是否稳定**，得让整批评测在**多组种子**下各跑一次、比较 N 份汇总，那是另一件事（给 `--eval` 加 `--seed` 覆盖，或配置里放一组 seed 各出一份报告）。本波 `rings_and_nuts` 的差距 1.61 → 1.62 只能说明「同一池子里更稳」，仍不构成结论。
   - **四个没有合成谱的小样本用例补不到样本**：`smd`（4 个正样本 = 1 个样本 25 pp）/ `bga_gap`（6）/ `brake_disk`（9）/ `crosses`（10）——`seedRounds` 对它们一个样本都加不了，只能补真图或给它们配合成谱。这个结构性问题本波**一点没动**。
6. **补齐 §6 里「需真人」的两条半**（后续波 W3 遗留，一次真人操作即可收口）：§6-13 的「三组轮廓」需要一张含同模板多实例的图（建议 `smd/smd_capacitors_01.png`，评测里 `count=4`；或 `crosses/crosses_01.png`，`count=5`）；§6-12 的「负区域叠显 + 原点十字」可在同一次里顺带补拍（先画负区域 → 训练成功 → 再检视）；§6-5 的「两块图形显示为并集」补一张同屏截图。§6-2/§6-10/§6-14 里「文案含 X」的那三个半条**要等 D2 落地才谈得上验**。
7. **`printer_chip` 通用比经典少找 3 个样本的根因**（W4-2 已排除一种解释，课题移交算法侧）：把两条引擎的对比度**显式钉成同一组值**之后差距不但没消、还从 3 个样本扩到 5 个（§5.4 printer_chip 的三变体表），所以**不是自动对比度估计路径的差异**。下一步该查的是 `create_generic_shape_model` 与 `create_aniso_shape_model` 在**其余默认值**上的分歧（`optimization`、金字塔层数的自动选择、`angle_step`/`scale_step` 的自动步长——通用侧这些也都在走各自独立的 `'auto'`），做法同 W4-2：逐个钉死、单用例独立配置、看差距是否收敛。这是本次升级里**唯一一处两条引擎在同一批图上给出不同答案**的地方，值得查清。
8. **`board` 的 46.56% 这个绝对值到底健不健康**（W4-1 之后**不再有红灯提醒**，故必须显式记着）：门槛已按同源重推为 0.44、红灯消失，但消掉的是「门槛按 1 轮定」的口径断层，**不是**「四项全开的合成谱（±180° 旋转 + ≤25% 遮挡 + ±40 亮度 + σ≤8 噪声）配 `minScore=0.6` 是否把用例设得过难」这个问题。9 张自然图全部命中、未命中的全是合成样本，两条引擎逐位相同——所以它不是引擎问题，但也不等于「没问题」。要回答只需一次实验：把四项逐个关掉各跑一次，看检出率对哪一项最敏感。
9. **把 stem 规则挪进 `abi/` 之外的 header-only 共享头**（裁定 F-2 / 终审 M4）：`ShapeMatchTool::assetStem` 的「modelFile 优先、去最后一层扩展名、qMax 兼容反斜杠」现在在算子与编辑器里各有一份，漂移会让「检视」找错文件。落点是新开一个零 HALCON 依赖的纯字符串共享头（如 `ShapeMatchAssets.h`），两边各自 include、不产生链接依赖；`contoursToOverlay` / `originCross` 可以一并搬。因落在 Global 2 灰区，须由控制方立项。

### 7.3 spec §2 明确排除、本轮不做的（另立课题）

XLD/DXF 轮廓建模（`create_shape_model_xld`）；彩色度量 `ignore_color_polarity`（输入统一转灰度）；局部可变形匹配（`create_local_deformable_model`）与 NCC 匹配；多模型同时查找（`HShapeModelArray`）；PatMax 结果导入导出；标定与物理单位换算；训练样本式训练（`sample_based_training`）与 `high_noise_sample`；把 ABI 的 `ParamSpec` 扩成数组类型（掩模走文件，不改 ABI）。

---

## 8. HALCON C++ 绑定偏差累计清单（本批新增）

格式对齐 [`docs/验收记录-T1.md`](验收记录-T1.md) §8。以下是 SM 执行期间**新增**发现，逐条注明出处（Global Constraint 3 已列的项目基线偏差不重复）。

| # | 类·方法 / 行为 | brief / 计划假设 | 头文件 / 实测实际 | 出处 |
|---|---|---|---|---|
| 1 | `HTupleElementType` 枚举成员名 | `HTupleElementType::eTupleTypeString` | 成员名是 `eElementTypeString`；`eTupleTypeString` 属**另一个**枚举 `HTupleType`（`HTuple.h:22-41`），两者不可混用，混用编译不过。`Type()` 的返回类型是 `HTupleElementType` | Task 1，`HTupleElement.h:67-86/109/110/263/264` |
| 2 | `HRegion::Clear()` | 简报的偏差注释声称 `HRegion` 没有 `Clear()` | **存在**——继承自 `HObjectBase`；注释「谎称无 Clear()」被 opus 评审判为 Important 并在修复轮 1 订正 | Task 8 评审，`HObjectBase.h:66` |
| 3 | `Hlong` 的作用域 | 简报按 `HalconCpp::Hlong` 写 | `Hlong` 是**全局** typedef（不在 `HalconCpp` 命名空间里） | Task 8 |
| 4 | `HRegion::AreaCenter(double*, double*)` | 返回 `void`，面积走出参 | 返回值就是面积，类型 **`Hlong`**（另有 `HTuple AreaCenter(HTuple*, HTuple*)` 重载） | 计划 Global 3 已记，Task 12 探针再次确认（`HRegion.h:1431/1434`） |
| 5 | `HRegion::SmallestRectangle1` | 返回 `Hlong Row1` + 三个出参 | `void SmallestRectangle1(Hlong* Row1, Hlong* Column1, Hlong* Row2, Hlong* Column2) const`——**四个全是出参、返回 void**（另有全 `HTuple*` 的重载，对多对象区域一次返回全部外接框） | Task 12 探针，`HRegion.h:1236/1239` |
| 6 | `HHomMat2D(const HTuple&)` | 可隐式转换 | 是 **explicit** 构造，必须显式写 | 计划 Global 3，`HHomMat2D.h:31` |
| 7 | 系统参数 `clip_region` | 「画到图外的区域」被拒是许可问题 | 是 `clip_region=true`（缺省）的**文档行为**：区域被裁到迄今见过的最大图幅，与许可无关 | 裁定 T4-1，Task 4 |
| 8 | 负区域与模型轮廓相交 | 由算子的后置交集检查发现并报错 | HALCON 在 `TrainGenericShapeModel` **内部**就先抛 **#8515**，后置检查根本轮不到；算子须对该错误码单独翻译文案 | 裁定 T4-2，Task 4 |
| 9 | `timeout` 单位与超时错误码 | 单位待核实 | 文档原文 "must be given in milliseconds"；到期抛 **9400**（`HErrorDef.h:2929` `H_ERR_TIMEOUT`） | 裁定 R4，Task 1/5 实测 |
| 10 | `min_score` 与金字塔剪枝（**行为，非签名**） | `min_score` 只是最终分数的下限 | `min_score` 在**每一层金字塔**都要满足：实测 `bga_gap_01` 在 `minScore≤0.80` 时稳定给出分数 **0.9926** 的正确匹配，`0.83` 起一个都不返回；`printer_chip` 自然图 0.3→80%、0.7→0%。HALCON 脚本用 `NumLevels=[层数, 最低跟踪层]` 规避，本项目的单值 `numLevels` 表达不了 | Task 12 §5.4 实测，`find_shape_model_clutter.hdev:49`、`find_generic_shape_model_workflow.hdev` |
| 11 | `HImage::BinaryThreshold` 的方向 | 刹车盘孔用 `("max_separability","dark")` | 原脚本用 **`("smooth_histo","light")`**；用 dark 只得到一整块（1058006 px 的全图连通域），用 light 才分出 4 个面积 8187–8366 的孔 | Task 12 探针，`create_shape_model_xld.hdev:33`、`HImage.h:594-604` |
| 12 | `HObject::WriteObject` 的文件名扩展名（**行为，非签名**） | 按给定路径原样落盘 | 文件名若**不以 `.hobj` 结尾，HALCON 会自己补上 `.hobj`**：写 `x.contours.hobj.tmp` 实际落盘的是 `x.contours.hobj.tmp.hobj`，随后的改名必然失败（源文件不存在）。原子写盘的临时名因此必须把 `.tmp` 插在**最后一个扩展名之前**（`x.contours.tmp.hobj`）。同目录的 `WriteShapeModel` 无此行为（`.gshm` 原样落盘） | 终审修复波 I2，`TestEvalRunner` 当场红灯暴露 |
| 13 | `Create*ShapeModel` 全 HTuple 重载里 Metric 的形参类型 | 与 NumLevels/Contrast/MinContrast 一样是 `const HTuple&` | 是 **`const HString&`**——同一重载里只有 NumLevels / AngleStep / Scale*Step / Optimization / Contrast / MinContrast 是 `HTuple`，Metric 单独是 `HString`。极性只能按 `const char*` / `HString` 传，包成 `HTuple` 会掉进另一条全标量重载或直接编译不过 | 终审修复波 I1，`HShapeModel.h:354/368/382` |
| 14 | `HSystem::SetSystem` 的重载集合 | 可以像别处那样写 `SetSystem("seed_rand", HTuple(seed))`（`const char*` 键 + `HTuple` 值） | **没有混合重载**。只有四条静态重载：`(const HTuple&, const HTuple&)`:43、`(const HString&, const HString&)`:46、`(const char*, const char*)`:49、`(const wchar_t*, const wchar_t*)`:53。键与值**必须同类型**，传数值时两边都要包成 `HTuple` | 收尾微轮 C-1，`HSystem.h:43/46/49/53` |
| 15 | `add_noise_white` 的随机源（**行为，非签名**） | 噪声幅值给定后图像内容也就定了 | 噪声由 **C 函数 `drand48`** 生成，种子受 `set_system('seed_rand')` 控制，**未播种时按系统时间自播**——同一份 `sigma` 每次跑吐出的噪声图都不同。`'seed_rand'` 播的是**线程私有**发生器（`set_system` 文档原文 "thread specific random generator"），单图单通道时 `add_noise_white` 在调用线程上跑（它只在 tuple 层/通道层自动并行），所以在调用线程播一次即可 | 收尾微轮 C-1，`add_noise_white` / `set_system` 文档；§5.3.1 实测 |

**一处控制方自身的认知偏差**（如实记录，不淡化）：Task 12 派发说明断言「board 的脚本 ROI `[450,470,580,755]` 出自一张本机没有的更大的 board 图，只能改用探针」——实际上那张图（`board/board_01.png`，1280×960，下划线命名）就在同一个目录里，与 `board-01..20`（646×492，连字符命名）并存。派发说明只看了连字符那一套文件名就下了结论。已按脚本原图原 ROI 修正（§3.3 T12-1）。
