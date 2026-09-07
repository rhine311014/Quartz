# 验收记录 — SM 形状匹配升级（通用形状模型 / 掩模与负区域 / 模型检视 / `--eval` 评测）

> 2026-09-08 ZJH。设计：[`docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`](superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md)（`325e4b9`，资产表订正 `e959433`）；计划：[`docs/superpowers/plans/2026-09-07-quartz-sm-generic-shape-model.md`](superpowers/plans/2026-09-07-quartz-sm-generic-shape-model.md)（`e959433`，12 任务 P1/P2/P3）。
> 执行方式：subagent-driven-development，Task 1–11 逐个（P2/P3 有两处零文件重叠的并行）执行——实施 → 按路径限定打包 diff → 评审 → 裁定 → 修复轮/定向复审 → 记台账，Task 12（本记录）收尾。台账原文：`.superpowers/sdd/2026-09-07-quartz-sm-generic-shape-model/progress.md`（含 `task-N-brief.md` / `task-N-report.md` / `shared-conventions.md` / `review-*.diff`）——该目录不入库、收尾后会删除，**本记录是这些裁定在仓库内的唯一留痕**，故裁定按原文逐条转录，不改写、不美化。
> 与另一会话的 U1-c 在同一 `main` 上并行，全程 `git add <具体路径>` + `git commit -- <路径>`（起因见 §3 事故 E2）。

## 1. 结果一览

| 项 | 值 |
|---|---|
| 路线 | **A**（同一插件 `quartz_tool_shapematch` 原地升级，不新增节点类型）+ **M1**（编辑器复用 ROI 在图编辑链，加一层「区域编辑会话」）+ **E1**（评测模块在 `src/10应用/评测/`，`quartz.exe --eval`） |
| 阶段 | P1 算法核心（Task 1–5）@ `59778a8` → P2 掩模与界面（Task 6–9）@ `b121677` → P3 评测与验收（Task 10–12）@ 本次提交 |
| 新增/改动的测试文件 | 新增 `TestShapeMatchGenericApi.cpp`、`TestShapeMatchMask.cpp`、`TestShapeMatchMulti.cpp`、`TestRegionEdit.cpp`、`TestEvalCore.cpp`、`TestEvalRunner.cpp`；改动 `TestShapeMatch.cpp`、`TestPropertyModel.cpp`、`TestHeadless.cpp`、`TestViewGeometry.cpp` |
| 全量用例（Task 11 收尾时实测） | `RESULT total=230 passed=230 failed=0`（3345 断言，1 skipped；期间另一会话并行加过用例，按 Global 8 只断言 `failed=0`） |
| 评测（本记录 §5） | `quartz.exe --eval evals/shapematch/halcon_sets.json`，9 个 HALCON 示例图集 × 2 引擎 = 18 行，**退出码 2**（两条「通用不劣于经典」未过，原样记在 §5.4，未调参凑绿） |
| 评审结论 | Task 1–11 全部 Approved / review clean（Task 1/2/3/6/8/11 各经一轮修复轮后复审通过）；opus 评审 4 次（Task 3/6/8/11），其余 sonnet |
| 控制方裁定 | 计划期 R1–R10（10 条）+ 执行期 20 条（P1–P3、E1/E3、T2-1/T2-2、T3-1..3、T4-1..3、T6-1/T6-2、T8-1/T8-2、T10-1、T11-1/T11-2）+ 1 起控制方自身事故（E2），逐条转录于 §3 |
| 本切片提交范围 | `20eb226`..`a79ac86` 共 21 个任务提交（含修复轮与跟进）+ 若干 docs 提交（`387c23b`、`705ca80`，以及 Task 12 的 `e68fe60`/`5735f81` 与本次修复轮提交） |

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
| **T12** 图集配置/报告/文档 | 本次提交 | `evals/shapematch/halcon_sets.json`、`.gitignore`、本记录、README、HANDOFF、DEVLOG | 全分支终审由控制端在本任务之后派发 |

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
- **Ruling P2**: T9 允许 `contoursToOverlay/originCross` 在 EditorWindow.cpp 复制一份，要求复制处注释点名孪生位置（`ShapeMatchTool.cpp`）。理由：算子是运行时加载的 DLL，界面不能链接它；共享落点只能是 abi 头（Global 2 禁改）或界面头（方向反了）。— 代价若错：两处抽稀逻辑将来漂移，检视与运行画面轮廓密度不一致，肉眼可见但无功能后果。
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

---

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

**`gates` 段故意留空**（spec §7.3：门槛由用户看过首轮基线后裁定）。因此本轮只有一条**无条件门槛**在起作用：逐用例比较「通用不劣于经典」——检出率/误检率不给容差，位置 3σ 给 5% + 0.01 px 容差。建议的门槛数值见 §5.5，**待用户裁定**。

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

- 墙钟：**01:59:12 → 02:00:49 = 97 秒**（9 用例 × 2 引擎，共 18 次训练 + 792 次查找）。
- **退出码 2**（跑完了，但无条件门槛「通用不劣于经典」有两条未过；配置没写 `gates`，故 `gatePass` 恒真，2 全部来自无条件门槛）。
- 训练耗时（`eval_out/sm/stdout.txt` 的 `trained in X ms` 行，classic/generic）：board 56/265 ms、metal-parts 26/107、printer_chip 133/441、rings_and_nuts 19/45、bga_gap 7/410、pen 17/47、smd 29/117、crosses 26/52、brake_disk 14/107 ms。通用引擎的训练比经典慢 **2.0 倍**（crosses 26→52）到 **7.6 倍**（brake_disk 14→107），唯一的异常是 `bga_gap` 的 **58.6 倍**（7→410 ms）——它要额外把两个杂波圆并成负区域落盘、再走一次 `set_shape_model_clutter`。但训练都是**一次性**开销（`applyParams` 里做一次），绝对值最大的 printer_chip 也只有 441 ms。
- 产物：`eval_out/sm/` 下 18 份 `<case>-<engine>.csv` + `summary.md` + `summary.json` + `work/`（通用引擎训练落的中间资产）。**不入库**。

### 5.3 汇总表（`eval_out/sm/summary.md` 原样转录）

| case | engine | 检出率 | 误检率 | 位置 mean/3σ/max | 角度 mean/3σ/max | 尺度 mean/3σ | 耗时 mean/P95 |
|---|---|---|---|---|---|---|---|
| board | classic | 53.62% | 0.00% | 0.026/0.036/0.052 | 0.002/0.005/0.008 | 0.000/0.000 | 1.42/2.25 |
| board | generic | 53.62% | 0.00% | 0.026/0.036/0.052 | 0.002/0.005/0.008 | 0.000/0.000 | 3.02/5.84 |
| metal-parts | classic | 94.67% | 11.11% | 0.031/0.059/0.102 | 0.018/0.059/0.095 | 0.000/0.000 | 1.28/1.64 |
| metal-parts | generic | 94.67% | 11.11% | 0.040/0.180/0.455 | 0.021/0.180/0.447 | 0.000/0.000 | 2.41/3.25 |
| printer_chip | classic | 51.11% | 0.00% | 0.028/0.038/0.050 | 0.001/0.003/0.003 | 0.000/0.000 | 4.59/6.90 |
| printer_chip | generic | 44.44% | 0.00% | 0.027/0.037/0.050 | 0.001/0.003/0.003 | 0.000/0.000 | 7.61/14.15 |
| rings_and_nuts | classic | 100.00% | 0.00% | 1.518/8.907/7.547 | 9.015/53.898/45.028 | 0.000/0.000 | 0.97/1.13 |
| rings_and_nuts | generic | 100.00% | 0.00% | 0.902/7.154/7.504 | 5.280/43.295/45.067 | 0.000/0.000 | 1.71/2.06 |
| bga_gap | classic | 83.33% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 1.00/1.25 |
| bga_gap | generic | 83.33% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 2.72/3.21 |
| pen | classic | 100.00% | 0.00% | 0.075/1.571/4.097 | 0.025/0.450/1.176 | 0.001/0.014 | 1.22/1.50 |
| pen | generic | 100.00% | 0.00% | 0.075/1.571/4.097 | 0.025/0.450/1.176 | 0.001/0.014 | 1.82/2.21 |
| smd | classic | 50.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 2.18/2.56 |
| smd | generic | 50.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 4.36/6.90 |
| crosses | classic | 10.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 370.24/391.09 |
| crosses | generic | 100.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 8829.59/15535.20 |
| brake_disk | classic | 100.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 2.29/2.83 |
| brake_disk | generic | 100.00% | 0.00% | 0.000/0.000/0.000 | 0.000/0.000/0.000 | 0.000/0.000 | 3.70/4.09 |

门槛行（原样两条，**未调参凑绿**）：

```
metal-parts: 通用位置 3σ 0.179542 劣于经典 0.058855
printer_chip: 通用检出率 0.444444 低于经典 0.511111
```

样本数（取自 `summary.json`，`positives` = natural + synthetic，`negatives` 单列）：board 69/9、metal-parts 75/9、printer_chip 45/0、rings_and_nuts 61/0、bga_gap 6/0、pen 90/9、smd 4/0、crosses 10/0、brake_disk 9/0。

### 5.4 逐用例解读

- **board**（69 正样本 / 9 负样本，两引擎逐位相同）：检出率 53.62% 全部来自合成样本里 ±180° 旋转 + 最多 25% 遮挡 + ±40 亮度 + σ≤8 噪声的组合被 `minScore=0.6` 挡掉；9 张自然图（脚本自己的 `board_01..09`）全部命中，分数 0.954–0.987。两条引擎的检出、位置、角度**逐行一致到 6 位有效数字**——这正是「同一 HALCON 内核、只是 API 面不同」的预期；差别只在耗时（通用 3.02 ms vs 经典 1.42 ms，通用多一层结果对象与参数字典）。
- **metal-parts**（75/9，**门槛未过 1/2**）：两引擎检出率相同（94.67%）、误检也相同（9 张 board 负样本里 `board-03.png` 被两条引擎都误当成金属件，经典分数 0.488、通用 0.801，都过了 `minScore=0.45`——负样本选得太宽松，不是引擎缺陷）。差在**位置 3σ：通用 0.180 px vs 经典 0.059 px**。原因明确：本用例设了 `maxDeformation=4`，**通用引擎把它下发成 `max_deformation`，经典引擎的内联基线没有这个概念、原样忽略**（`EvalEngine.cpp` 的 `ClassicEngine::readParams` 不读该键）。允许 4 px 形变必然让亚像素定位更「松」——最坏的一张 `synth-30` 通用 0.455 px、经典 0.076 px。这是**参数不对等造成的，不是通用引擎更差**；要严格对比应把 `maxDeformation` 去掉再跑一次。
- **printer_chip**（45/0，**门槛未过 2/2**）：**5 张自然图（含参考图自身）两条引擎都没找到**，检出全部来自 40 个合成样本（经典 23、通用 20）。自然图全灭不是引擎问题：单独扫 `minScore` 得到 classic/generic 完全相同的曲线——0.3→80%、0.5→40%、0.6→40%、0.7→**0%**，即 `minScore=0.7` 这个门槛在 HALCON 的金字塔搜索里把真匹配在粗层就剪掉了（`min_score` 每一层都要满足）。合成样本上两引擎有 5 张不一致（通用少找 4 张：synth-18/22/28/38，多找 1 张：synth-9，分数都在 0.99 上下），净差 3 张 = 6.67 个百分点，属于两套 API 在 `aniso` 缩放步长/候选剪枝上的实现差异，非系统性劣化。**这条门槛未过是真的，原样保留待裁定**。
- **rings_and_nuts**（61/0）：两引擎都 100% 检出。这是**通用引擎唯一一处明显更好**的精度项：位置 3σ 7.154 vs 8.907、角度 3σ 43.30° vs 53.90°。合成谱是 `brightness [-150,0]` + `noiseSigma [0,60]` 的极端劣化（该图集本来就是 `set_shape_model_min_contrast.hdev` 的抗噪演示图），角度误差 3σ 高达 40°+ 是因为环/螺母近似旋转对称、角度本来就有歧义，不是定位失败。
- **bga_gap**（6/0）：两引擎同为 83.33%（5/6）。唯一没找到的是**参考图自身** `bga_gap_01.png`，与 printer_chip 同因——`minScore=0.83` 太高，粗层剪枝。实测扫描（classic，`aniso` + `greediness=0`，只跑这一张）：`minScore` 0.2/0.5/0.7/0.75/0.8 都在 (753.50, 551.50) 找到分数 **0.9926** 的正确匹配，0.82 跳到另一处 0.9333 的匹配，**0.83 起一个都不返回**；把 `numLevels` 从 auto 改成 2/3/5 又能回到 100%（4 仍是 83.33%）——脚本用 `NumLevels=[4,3]`（层数 + 最低跟踪层）来规避，而本项目的 `numLevels` 只有一个整数、表达不了「最低层」，故不改配置、如实记录。通用引擎另外吐出了 `clutterScore` 一列（5 张命中里 4 张为 0、`bga_gap_06` 为 0.0024），经典引擎该列恒空——**负区域/杂波是通用引擎独有的能力，经典基线没有对应输出**。
- **pen**（90/9）：两引擎 100% 检出、误检 0，位置/角度/尺度三项误差**逐位完全相同**（位置 3σ 1.571 px、最大 4.097 px、尺度 3σ 0.014）。误差比 board 大一个量级是因为合成谱带 `scale [0.85,1.15]`，而 `iso` 缩放本身有步长离散化。这一条是「两条 API 在同一批图上给出同一个答案」的最干净证据。
- **smd**（4/0）：两引擎同为 50%（`smd_capacitors_01/02` 命中、`03/04` 未命中），通用引擎命中时 `count=4`（`numMatches=10`、`angleExtent=20°`、`scaleRow` 到 1.7 的各向异性；经典基线的 `NumMatches` 固定 1，`count` 恒为 1，本用例的多实例能力只有通用引擎有）。03/04 未命中是因为那两张图里的电容形变/角度超出了本用例设定的搜索范围（模板取自 01 号图里的一颗标准电容，见 §5.1 探针表）。耗时通用 4.36 ms vs 经典 2.18 ms。
- **crosses**（10/0）：**通用引擎 100%、经典 10%**，是全表差距最大的一条，而且方向对通用有利。原因是参数不对等的另一面：本用例设了 `polarity=ignore_local_polarity` 与 `minContrast=5`，**通用引擎两个都下发（`metric` / `min_contrast`），经典内联基线两个都不支持**（`ClassicEngine` 固定 `"use_polarity"`、`min_contrast` 固定 `"auto"`）。低对比高噪声的十字图正是要靠「忽略局部极性 + 极低最小对比度」才找得到——这条恰好证明了本次升级新增的两个键是有用的。代价是耗时：`greediness=0`（穷举）+ `ignore_local_polarity` 让通用引擎单张 **8.83 s（P95 15.5 s）**，经典 0.37 s。**生产上用这组参数必须配 `timeoutMs`。**
- **brake_disk**（9/0）：两引擎都 100%，耗时 3.70 vs 2.29 ms。`angleExtent=90°` + `polarity=ignore_local_polarity` 在这张对比度良好的刹车盘孔上对两条引擎都没有区分度。

**总评**：18 行里 6 个用例两条引擎的检出率完全相同、其中 3 个连误差都逐位相同；1 个（rings_and_nuts）通用更准；1 个（crosses）通用检出率高 10 倍；2 条门槛未过——metal-parts 那条**可解释为参数不对等**（`maxDeformation` 只有通用支持），printer_chip 那条是**真实的 6.67 个百分点差距**，需要用户裁定是接受还是深挖。通用引擎的查找耗时普遍是经典的 1.4–2.4 倍（crosses 因为多带了两个经典不支持的参数而不可比），在毫秒量级，对节拍无影响。

### 5.5 建议门槛（**待用户裁定**）

以下都是**提案**，不是已生效的门槛；配置里 `gates` 段目前是空的，本轮退出码 2 只来自无条件门槛。取值口径：`detectRateMin` = 实测检出率 − 0.02（向下取两位）、`posErr3SigmaMax` / `angleErr3SigmaMax` = 实测 3σ × 1.5、`falsePosRateMax` = 实测误检率向上取整到 0.01。

**注意一个结构性限制**：`EvalGates` 现在是**全局一套**（`EvalConfig::parse` 只解析顶层 `gates`，`EvalRunner` 对每个 `generic` 行套同一份），所以一份全局门槛必然被最差的那个用例拉平，几乎卡不住任何东西。建议后续把 `gates` 下放到 `cases[]` 里（`EvalCase` 加一个可选 `gates`，缺省回落到顶层），本轮不改代码。

**（a）若维持全局单套门槛**（取各用例 generic 的最宽值）：

```json
"gates": { "detectRateMin": 0.42, "falsePosRateMax": 0.12, "posErr3SigmaMax": 10.8, "angleErr3SigmaMax": 65.0 }
```

**（b）若改成逐用例门槛**（推荐，数值按上面口径由 generic 实测推出）：

| 用例 | 实测检出率 → `detectRateMin` | 实测误检率 → `falsePosRateMax` | 实测位置 3σ → `posErr3SigmaMax` | 实测角度 3σ → `angleErr3SigmaMax` |
|---|---|---|---|---|
| board | 53.62% → **0.51** | 0.00% → **0.00** | 0.036 → **0.054** | 0.005 → **0.008** |
| metal-parts | 94.67% → **0.92** | 11.11% → **0.12** | 0.180 → **0.270** | 0.180 → **0.270** |
| printer_chip | 44.44% → **0.42** | 0.00% → **0.00** | 0.037 → **0.056** | 0.003 → **0.005** |
| rings_and_nuts | 100.00% → **0.98** | 0.00% → **0.00** | 7.154 → **10.8** | 43.295 → **65.0** |
| bga_gap | 83.33% → **0.81** | 0.00% → **0.00** | 无合成真值 → 不设 | 无合成真值 → 不设 |
| pen | 100.00% → **0.98** | 0.00% → **0.00** | 1.571 → **2.36** | 0.450 → **0.68** |
| smd | 50.00% → **0.48** | 0.00% → **0.00** | 无合成真值 → 不设 | 无合成真值 → 不设 |
| crosses | 100.00% → **0.98** | 0.00% → **0.00** | 无合成真值 → 不设 | 无合成真值 → 不设 |
| brake_disk | 100.00% → **0.98** | 0.00% → **0.00** | 无合成真值 → 不设 | 无合成真值 → 不设 |

裁定时还请一并决定三件事：① `metal-parts` 的 `maxDeformation=4` 是保留（认可「参数不对等」的解释）还是去掉后重跑以获得严格可比的基线；② `printer_chip` 的 6.67 个百分点差距是接受、还是要求深挖到具体的剪枝差异；③ `crosses` 那组参数在生产上是否强制配 `timeoutMs`（当前 P95 15.5 s）。

---

## 6. 人工验收清单

P2 的窗口行为无法用 doctest 覆盖（裁定 R10：`TestMain` 是 `QCoreApplication`，构造不了 QWidget），全部走人工。勾选状态由用户填。

| # | 步骤 | 预期 | 依据 / 怎么测 | ☐ |
|---|---|---|---|---|
| 1 | 用升级前保存的 `recipes/*.json` 打开界面 | 加载不报错；形状匹配节点参数树多出「缩放」组与专家层新键，缺省值如 spec §4（`scaleMode=none`、`numMatches=1`、`maxClutter=0.1`、`subpixel=least_squares_high`…） | spec §10；`ShapeMatchParams.cpp:26-83` 的 `specs()` | ☐ |
| 2 | 旧 `.shm` 节点首次运行 | 有参考图 → 自动重训出同 stem 的 `.gshm`；把 `refImage` 清空再跑 → ConfigError，文案含「旧版」 | 裁定 R1 / T3-3；`TestShapeMatch.cpp` 已覆盖算子侧，此处验界面提示 | ☐ |
| 3 | 点「训练」 | `recipes/assets/<工位>/<节点>.ref.contours.hobj` 与 `<节点>.ref.model.json` 出现（连同 `.ref.png` / `.ref.gshm`） | spec §5.1 资产表；直接看目录 | ☐ |
| 4 | 点「编辑掩模」 | 底图切到参考图；预览条变成区域编辑条；**冻结键与工位下拉禁用** | Task 6/7/8 | ☐ |
| 5 | 画矩形 →「加入」；再画圆 →「加入」 | 累计区域半透明显示；两块显示为并集 | Task 8；⚠️ 半透明是否真生效见 15 | ☐ |
| 6 | 点「撤销」/「清空」 | 「撤销」只去掉最后一笔；「清空」全空 | `TestRegionEdit.cpp` 已覆盖状态机，此处验界面 | ☐ |
| 7 | 点「完成」 | `<节点>.mask.hobj` 出现；参数树 `maskFile` 更新；`trainRequest` +1；画布节点颜色随重训变化 | 裁定 T8-2（落盘前裁到参考图图幅） | ☐ |
| 8 | 再次点「编辑掩模」 | 载入现有区域，可继续追加 | Task 8 | ☐ |
| 9 | 进会话后点「取消」 | 不改文件、不改参数 | Task 8 | ☐ |
| 10 | 点「编辑负区域」重复 4–9；再故意把负区域画到与模型轮廓相交处后「完成」 | 操作同掩模、叠显颜色不同；相交时训练失败弹框，**文案含「相交」** | 裁定 T4-2（HALCON #8515 译成中文） | ☐ |
| 11 | 区域编辑条里把顶点数下拉选到 6 → 点「新图形」 | 画布上出现正六边形，顶点可拖动 | 裁定 R6（不依赖 V4 的交互加点） | ☐ |
| 12 | 点「检视」 | 参考图上叠显模型轮廓 / 训练域矩形 / 掩模 / 负区域 / 原点十字；信息条回显对比度（低/高/最小）、层数与训练时刻；点「关闭」回到实况 | Task 9；⚠️ 渲染细节见 17 | ☐ |
| 13 | 把 `numMatches` 设成 3 再运行 | 运行画面叠加三组轮廓；检查项面板多一行「个数」（`countMin` 缺省 1 > 0） | 裁定 T3-2 第②条 | ☐ |
| 14 | 把 `timeoutMs` 设成 1，在大图上运行 | 节点状态是 **Ok**（不是故障色），结果「未找到」，文案含「超时」 | 裁定 R4 / Task 5；spec §5.6 | ☐ |
| **15** | 会话未开启时看预览条 | 隐藏的区域编辑条**零高度**，不占版面、不留空白条 | Task 7 评审 ⚠️ 运行时项（无法自动测） | ☐ |
| **16** | 观察累计区域的填充 | `SetColor("#rrggbbaa")` 的 alpha 真的生效（半透明），而不是被 HALCON 静默忽略后画成不透明实心块 | Task 6 评审 ⚠️ 运行时项 | ☐ |
| **17** | 画多边形后「加入」，再「检视」看轮廓 | 多边形取参不重复首点（代码已去重）；检视叠显与运行画面的轮廓密度一致（裁定 P2 的两份拷贝没漂移） | Task 6/9 评审 ⚠️ 运行时项 | ☐ |
| **18** | 空区域场景：新建图形后不「加入」就「完成」 | 不抛异常、不留半个编辑态；按「取消掩模」处理（裁定 T8-2 裁后为空的路径） | Task 6 评审 ⚠️ DispObj 空区域是否抛 | ☐ |

---

## 7. 遗留与后续

### 7.1 各任务评审判 Minor、未进修复循环（逐条转录自台账 `minor (deferred)` 行）

| 任务 | 遗留项 |
|---|---|
| T1 | R8 注释缺 ZJH 前缀；`catch (HException&)` 应为 `const&`（两条已随修复轮 1 顺手处理） |
| T2 | `ShapeMatchParams.cpp` 里 `modelSourceDiffers`/`modelBuildInputsDiffer` 的旧长注释被精简（头文件仍保留）；`TestPropertyModel.cpp:368` 注释缺 `20260907 ZJH` 前缀 |
| T3 | 排序/多实例/掩模/负区域/超时分支本任务无覆盖（已由 Task 4/5 覆盖）；**legacy `modelFile=.shm` 的方案每次加载都重训、永不收敛**（忠于 R1）→ 裁定 T3-3：不在算子侧改写 `modelFile`，**README 已写明「旧方案若显式填了 `.shm` 的 `modelFile`，改成 `.gshm` 或清空」**（README ⑥「与旧方案的兼容」） |
| T4 | `TestShapeMatchMask.cpp` 的 `clip_region` 存取应改 RAII 守卫；订正注释里仍提到 `license_cti.dat` 字样，应去掉 |
| T6 | `endStaticImage` 未释放 `m_hoStatic`/`m_hoEditRegion`；`endStaticImage` 两次 redraw；`SetDraw(margin)` 的恢复可被 `SetColor(yellow)` 抛出跳过；`TestRegionEdit` 断言精确度（clamp / mismatch 文案） |
| T7 | `updateVertexVisibility()` 应抽取（顶点可见性逻辑两处重复）；`regionVertexCount` 注释漏 10；两行成员注释缺前缀；`setRange` 一行三语句应拆行 |
| T8 | 空分支先删文件后 `setParam`；bump 失败仍显示成功提示与 `.left(2)`「负区」；`refreshRegionOverlay` 两次 accumulated；`endRegionSession` 未释放 `m_hoSessionRef`；加入失败无提示；两处注释不实；`main.cpp` 经 `EditorWindow.h` 间接引入 `HalconCpp.h`（接受） |
| T9 | `.model.json` 缺键时应报错而非静默 0 |
| T10 | `load()` 非对象根的错误文案为空；`maxOf` 初值 0；CSV 字符串未转义；`errAngleDeg` 用 while 折叠 |
| T11 | **出错的 `find` 耗时应剔除而非记 0**（`EvalReport::summarize` 需按行过滤——本轮 18 行里 `nFindErrors` 全为 0，未触发）；门槛用例应直接调 `gatePass` 而不是二次全量 `run` |

### 7.2 本次评测暴露、值得后续做的

1. **`gates` 应下放到逐用例**（§5.5）：`EvalGates` 现在是全局一套，被最差用例拉平后形同虚设。改动面很小：`EvalCase` 加一个可选 `gates`，`EvalRunner` 优先用用例的、回落到顶层。
2. **`numLevels` 表达不了 HALCON 的「最低跟踪层」**：脚本用 `NumLevels=[4,3]` 规避高 `min_score` 在粗层剪枝的问题（§5.4 bga_gap / printer_chip 两处实测），本项目的 `numLevels` 只有一个整数。若现场遇到「分数明明很高却找不到」，目前只能靠调低 `minScore` 或试不同 `numLevels` 绕。
3. **经典基线与通用引擎的参数集不对等**：`ClassicEngine` 不支持 `maxDeformation` / `minContrast` / `polarity` / `numMatches` / 负区域，导致 metal-parts 与 crosses 两条对比不是同一组参数下的比较（§5.4）。若要做严格 A/B，应给评测配置加一个「只用两边都支持的键」的开关。
4. **`crosses` 那组参数的耗时**（P95 15.5 s）需要配 `timeoutMs` 才能上产线。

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

**一处控制方自身的认知偏差**（如实记录，不淡化）：Task 12 派发说明断言「board 的脚本 ROI `[450,470,580,755]` 出自一张本机没有的更大的 board 图，只能改用探针」——实际上那张图（`board/board_01.png`，1280×960，下划线命名）就在同一个目录里，与 `board-01..20`（646×492，连字符命名）并存。派发说明只看了连字符那一套文件名就下了结论。已按脚本原图原 ROI 修正（§3.3 T12-1）。
