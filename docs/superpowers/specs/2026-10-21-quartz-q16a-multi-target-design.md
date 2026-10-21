# Q16a 多目标与测量：设计（2026-10-21）

> 总体规划 `2026-10-20-quartz-q16-tools-overview.md`（Q16-R1…R3）；摸底台账 `.superpowers/sdd/2026-10-20-q16-tools/survey-q16-tools.md`（§5 序 1、5、6、9）、代码地图 `survey-q16-code-map.md`。
> 取舍 `2026-10-21-quartz-q16a-rulings.md`（A-a…），计划 `docs/superpowers/plans/2026-10-21-q16a-multi-target.md`。

## 0. 目标与 MERLIC 依据

| 件 | MERLIC 工具（26.03 手册） | Quartz 现状 | 本段做法 |
|---|---|---|---|
| R1 斑点逐斑列表 + 排序 | Locate in Back Light / Locate Objects with Similar Gray Values / Locate Bright Tips（结果 Center Points、X、Y）、Sort Coordinates（按 X / Y 排） | `10斑点` 只出最大斑的行列与汇总量 | 加同轴列表 `rows / cols / areas`（轴 `blob`）、参数「排序」 |
| R2 卡尺行间距 | Measure Row Spacing（Object Widths、Gap Widths、Center Distances） | `03卡尺` 只出全部边对宽度 `distances`，`measure_pairs` 的 InterDistance 收了就丢 | 加「全部」边对选择、列表 `gaps / pitches`（轴 `gap`）、节距统计与判定 |
| R3 点集拟合（新工具 FitPoints） | Fit Circle（≥ 3 点，Fitting Method）、Fit Segment（≥ 2 点） | `13几何运算` 只吃两个单值元素 | 新工具：吃上游的 `rows / cols` 列表，拟合圆或直线 |
| R4 数据历史（新工具 DataHistory） | Determine Data History（Data Value、Buffer Size、上下界、Reset；Average / Median / Min / Max / σ / Buffer、Percent Good / Bad） | 流程里没有（SPC 只在界面） | 新工具：吃一个上游数值，环形缓冲出统计与良率 |

## R1 斑点逐斑列表与排序

- 新输出（插在 `areaRatio` 之后、`ok / items / overlay` 之前）：`listField("rows", "各斑行", Double, "px", "blob")`、`cols`（各斑列）、`areas`（各斑面积，px2），同轴等长同序。
- 新参数 `sortBy`（显示组「筛选」，Field 层）：`none`（连通域原序，缺省，老配方结果不变）/ `areaDesc`（面积从大到小）/ `rowCol`（阅读顺序：先行后列，与上一个斑的行差不超过中位斑高一半的算同一行，单链分带）/ `colRow`（先列后行，同理按中位斑宽）。
- 列表上限 5000（噪声图连通域能上万）：超了按排序取前 5000，`count` 照报全数（取舍 A-b）。
- 老字段不动：`row / col` 仍是最大斑（老配方的下游引用照旧）。
- 斑点**不**当逐个检测的实例源（Q16-R3）：轴叫 `blob`，`TestFieldDecl` 的 `instance` 轴守卫不动。

## R2 卡尺行间距

- `pairSelect` 加一档 `all`（全部边对·测行间距）：HALCON `measure_pairs(..., 'all')`；`value` = 全部宽度的均值，`edge1 / edge2` = 第一对。老三档行为不变（`widest` 本来也取全部、只是 value 取最宽）。
- 只要这一帧拿到 ≥ 2 对（`widest` 或 `all`），就出：
  - `gaps`（轴 `gap`，px）= InterDistance（第 i 对的第二条边到第 i+1 对的第一条边）；
  - `pitches`（轴 `gap`，px）= 相邻两对中点之间的距离（沿测量方向的投影）；
  - 标量 `pitchMean / pitchMin / pitchMax`（不足两对 NaN）。
- 判定：新参数 `pitchMinMin` / `pitchMaxMax`（Judge 层，缺省 ±1e9 = 不判）；设了范围（边对模式）才追加检查项「最小节距」（值 = pitchMin，下限 pitchMinMin）、「最大节距」（值 = pitchMax，上限 pitchMaxMax）——追加在「宽度」之后，老配方清单不变；不足两对时这两项值 NaN、判不过（取舍 A-c）。
- 单位：px；要物理单位走 `05像素转物理`（同现有卡尺）。

## R3 点集拟合（FitPoints，新工具，类别 测量）

- 参数：`pointsFrom`（Text，上游节点名，读它的 `rows / cols`；NodeRefs 登记 BareName，体检核上游出这两个数值列表）、`shape`（circle / line）、`circleMethod`（algebraic / geometric / ahuber / atukey / geohuber / geotukey）/ `lineMethod`（regression / huber / tukey / drop / gauss）——都是 HALCON `fit_circle_contour_xld` / `fit_line_contour_xld` 的原值、`clipFactor`（鲁棒法的剔除系数，缺省 2.0）、`minPoints`（缺省 2；圆至少按 3）、判定 `countMin / countMax`、`diameterMin / diameterMax`（圆）、`rmsMax`（残差 RMS 上限，px）。
- 做法：读两个列表（等长、跳过 NaN / Inf）；圆按绕质心的角度排序（不排鲁棒法报 #3263）、直线按主方向投影排序后 `gen_contour_polygon_xld` → 拟合；直线端点 = 首末点在拟合线上的投影。
- 输出（与找圆 / 拟合直线同名同口径，下游直接接）：圆 `row / col / radius / diameter`、线 `row1 / col1 / row2 / col2 / phi（度）/ length`（另一种形状的写 NaN）、`rms`（同找圆口径：只算内点、有符号距离去均值；内点不够 NaN）、`maxDist`（全部点的最大距离）、`count`（参与拟合的点数）、`inliers`、ok / items（点数、〔圆〕直径、残差 RMS）/ overlay（拟合圆 / 线随判定绿 / 红 + 各点小圈）。
- 下游：圆的 `row / col / radius` 与找圆同名，`13几何运算` 选「圆」就能接（孔位分布圆 PCD → 同心度 / 距离）。
- 逐个检测：Eligible；直接读开了逐个检测的源时不入区（整份拟合一次，取舍 A-k）。

## R4 数据历史（DataHistory，新工具，类别 判定）

- 参数：`valueFrom`（Text，`节点.字段`，NodeRefs 登记 FieldRef，单值，必填）、`bufferSize`（2–100000，缺省 100）、`goodMin / goodMax`（「好」的区间，缺省 ±1e9）、`resetRequest`（整数计数，比以往都大时清空一次，取舍 A-i）、判定 `meanMin / meanMax`、`stddevMax`、`goodRatioMin`（0–1）、`minSamples`（攒够几个才判，缺省 1）。
- 每次 run：读到有效数（非 NaN）就进环形缓冲（满了丢最旧）；读不到不进（上游被跳过 / 出错不算一个样本）。
- 输出：`value`（本次读到的）、`count`、`mean`、`median`、`min`、`max`、`stddev`（样本标准差，n−1）、`goodRatio`、`badRatio`、`buffer`（列表，无轴，最新的在前、最多 5000 个）、ok / items（均值、标准差、良率三项）。
- 状态只在内存：装配（重装方案、换型）会新建工具实例，缓冲清空（取舍 A-f）；参数里不截缓冲，统计取最新的 `bufferSize` 个（临时改小再恢复，样本还在）；同一帧不重复入样。
- 逐个检测：Consumer（在区外读单值；读到区内的逐个列表报接线错，同 readUpstreamNumber）。

## R5 用例

- `TestBlob`：逐斑列表等长、四种排序（含阅读顺序：两行各三斑）、上限截断、老字段不变。
- `TestCaliper`：一排 5 个等距条（物宽 10、间隙 6）→ gaps 全 6、pitches 全 16、判定上下限；`all` 档 value = 平均宽；不足两对 NaN 且缺省判过。
- `TestFitPoints`（新）：已知圆上 12 点 + 噪声 → 圆心半径误差 < 0.05 px；带两个离群点用 geotukey 剔掉；直线 6 点 → 端点为首末投影；点数不足 / 列表不等长 / 没有上游 → 失败与原因；上游接斑点的端到端（斑点出 8 个孔 → 拟合 PCD）。
- `TestDataHistory`（新）：喂 1…10 → 均值 5.5、中位 5.5、σ、最值；缓冲 4 只留最后 4 个；NaN 不进；重置计数器清空；改别的参数不清空；良率按区间；判定三项。
- `TestFieldDecl` / `TestToolCatalog` / `TestNodeRefs` 随登记更新；参数三处改 + 往返用例。

## R6 评审修正（两份整分支评审后，取舍 A-h…A-m）

- R2：判定键改成 `pitchMinMin / pitchMaxMax`（按来源字段起名，改限找得到）；两个参数只在取对 = 最宽 / 全部时显示；「全部」档叠加画出全部边对（最多 200 对）。
- R3：`rms` 只算内点、去均值，内点不够（圆 < 4、线 < 3）为 NaN；另出 `inliers`；判直径（`diameterMin / diameterMax`）、残差上限键 `rmsMax`；`minPoints` 缺省 2；圆必须先按绕质心角度排点（不排鲁棒法报 #3263）；点重合 / 拟合圆时共线 = 业务 NG；NaN / Inf 的点跳过；不出起止角。直接读逐个检测的源时不入区（A-k）。
- R4：「清空历史」只在计数变大时清（A-i）、放现场档；参数里不截缓冲；同一帧不重复入样；`buffer` 最新在前、最多 5000（A-j）；标准差上限键 `stddevMax`、至少 2 个样本才判；良率下限量程 0–1、缺省 0 = 不判；门槛取 min(minSamples, bufferSize)；没判的项判过并写备注；BadInput 时全部输出预清。
- 登记：`NodeRefCheck` 的必填加 `FitPoints/pointsFrom`、`DataHistory/valueFrom`。
- Q16a 评审遗留（10-21 Q16c 收尾时补，核对报告逐条对照代码后发现的）：卡尺节距只在取对 = 最宽 / 全部时判（首对 / 末对参数藏着，藏着就不判，取舍 A-c 改）；节距 NaN 的检查项写说明；属性面板显隐沿依赖链往上走（单边模式下节距参数也藏）；点集拟合体检核上游出 rows / cols；数据历史去掉测不出来的「设过参数」标志；补用例（首对不判、不足两对说明、依赖链显隐、点列表体检与两条必填、最少点数、直径上限、直线 Tukey 剔离群、Huber、叠加颜色、缓冲 5000 封顶、分带系数 0.5、目录搜索）。编辑器 / 节点设置里按文件夹逐张试跑时「同一帧」判定会误判（帧号沿用上一轮），数据历史只攒 1–2 个样本——只影响编辑器里的统计，记在取舍 A-i 的代价里，没改。
- 能吃这些列表的下游（评审 B-M10）：判定的多值取法、计算（按下标取）、点集拟合、开放结果（首值 + 前 256 个给表格 / 函数图）；发送结果模板与 PLC 写只收单值（体检报「逐个发出 / 写出暂不支持」）；像素转物理只换算单值（pitchMean / pitchMin / pitchMax 能换，gaps / pitches 列表不能）。
