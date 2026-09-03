# S1-a 验收记录：内核与算子——五个算子 DLL、文件夹回放、记录持帧与显示包、缺省方案端到端

> 记录时间：2026-09-04 00:09；终审修复波后更新 2026-09-04 01:20
> 对应计划：docs/superpowers/plans/2026-09-03-quartz-s1a-kernel-tools.md
> 设计：docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md
> 自动化基线：scripts/run_tests.ps1 → **RESULT total=118 passed=118 failed=0**；干净重编零警告
> 提交：T1 6bb6bbf、T2 8992ef1、T3 bbab3df、T4 b4674ce、T5 4c9243e、T6 8c993e5、T7 6cf4820、T8 cec736a、T9 586ad86 + 269143e
> 终审修复波：A 9de47d6（C1）、B 862a4b6（C2）、C e21de18（I1–I4）、D 本次（文档）

| # | 验收项 | 判定 | 证据 |
|---|---|---|---|
| 1 | abi 助手：CheckItem/OverlayItem 往返、${ENV} 展开与相对 recipes 路径；kAbiVersion 仍为 2 | 通过 | TestResultTable、TestAbi |
| 2 | 节拍预算 budgetMs → Timeout；非 Ok 节点日志节流与恢复 | 通过 | TestStationRunner、TestFlowEngine |
| 3 | SimCamera 文件夹回放：自然序、件号、尺寸不符跳过、循环/停流、软触发逐张 | 通过（终审 C2 修复后） | TestSimCamera。**原判提前**：`Folder` 特征当时无用例，掩盖了「close→换大图幅目录→open」会往旧尺寸池块 memcpy 新图幅（堆越界写）。862a4b6 加 `open()` 池守卫 + memcpy 前二次校验 + Folder 特征用例后成立 |
| 4 | 记录持帧与显示包：pFrame、节点状态、检查项、叠加、工位结果；pass 统计 | 通过（终审 I1/I3 修复后） | TestStationRunner、TestHeadless。**原判提前**：工位结果在有判定节点时丢掉了故障维度（判定之后才失败的节点隐形，真故障可被报成合格）；`NodeBrief` 也缺节点自身判定位。e21de18 改口径为 `!bAborted && bAll && (有判定 ? 判定ok : true)`、`NodeBrief` 加 `bOk` 后成立 |
| 5 | 桥传整条记录；节流器每工位留最新一条、旧帧释放；工位行判定口径 | 通过（终审 I4 修复后） | TestSignalBridge、TestDisplayThrottle。**原判不完整**：桥的已投递未消费事件是无界持帧方，主线程一卡就把相机池占空。e21de18 加在途上限后成立 |
| 6 | 图像源、判定（四槽规则、缺字段不通过） | 通过 | TestImageSource、TestJudge |
| 7 | 形状匹配：训练、位姿与 base、.shm 持久化、无模型 ConfigError | 通过（终审 C1 修复后） | TestShapeMatch。**原判错误**（终审 I5 点名）：Ruling 8 裁定接受的修复在两轮派工之间整个丢失，改 `modelRoi` 不重训会静默产生带系统偏移的 base，当时却被打成「通过」。9de47d6 落地参考原点快照 + 建模输入变更不复用旧 .shm + 回归用例后成立 |
| 8 | 卡尺与找圆：宽度/直径、限值、随基准系、量不到 NaN | 通过（终审 I2 修复后） | TestCaliper、TestFindCircle。**原判不完整**：量测框被基准系推出图外时撞 HALCON #3022 → 报 `Failed`（故障），把业务情形读成设备故障。e21de18 加出图预检后成立；找圆经核查本就正确（圆心出图时 metrology 返回空 → NaN、状态 Ok），无需改动 |
| 9 | 缺省方案 brake_disk 五算子链无头 20 条全通过 | 通过（修复波后重测） | TestHeadless（HALCONEXAMPLES 存在时）；实测：11 张 `brake_disk_bike_*`（640×512；同目录另有 9 张 `brake_disk_part_*` 1280×1024 属另一零件，回放时按图幅跳过），循环产出 20 条记录全部通过。**原判的证据取自旧口径**（工位判定尚未收紧、卡尺出界仍算故障、池公式仍是旧式），修复波后已重跑，`pass=20`、五节点 `notOk=0` 仍成立，数据见下方「无头实测数据」 |
| 10 | 只重编卡尺 DLL 后重启即生效（spec §14 验收句） | 部分 | 人工：改 CaliperParams 一个缺省值，`cmake --build --preset debug --target quartz_tool_caliper`，重启 quartz.exe 看属性表/无头输出变化 |
| 11 | 运行画面显示帧/叠加/检查项、属性表、ROI 编辑器 | 不适用 | S1-b |

## 终审（opus）与修复波

全分支终审报告：`.superpowers/sdd/2026-09-03-quartz-s1a-kernel-tools/final-review-report.md`（结论 **With fixes**）。
终审另做了三次独立实证（HALCON 26.05 官方参考手册 + 自写探针程序），结论：`base` 的 `AffineTransPoint2d(row, col, &col)` 取参顺序正确、卡尺 `roi.dPhi + rotationOf(base)` 的角度合成正确、旋转基准系在代数与数值上都成立——**Task 8 遗留 ① 因此从「没测所以不知道」降级为「已实证正确，只欠回归用例」**。

修复波逐条落地情况：

| 编号 | 严重度 | 问题 | 处置 | 提交 |
|---|---|---|---|---|
| C1 | Critical | 形状匹配：改 `modelRoi` 不重训会静默产生带系统偏移的 `base`（旧模型 + 新参考原点） | 已修：建模输入（ROI 四角/层数/对比度）与模型来源（参考图/模型文件/训练计数）拆成两个谓词；建模输入变了绝不读旧 `.shm`——有参考图当场重训，无参考图作废模型并让 `run()` 报 ConfigError 点名「模型区域已改」；新增 `m_dRefRow/m_dRefCol` 参考原点快照，`run()` 的 base 只用快照 | `9de47d6` |
| C2 | Critical | SimCamera：`close()` 后换图幅再 `open()`，旧尺寸池块装新图幅 → 堆缓冲区溢出 | 已修：`open()` 在 `init` 之前加池块守卫（池已 init 且块小于所需字节即失败，报文同时点名块大小与新图幅）；`produceFromFolder` 的 `memcpy` 前二次校验作为第二道防线；类注释写明「一个相机对象只服务一种图幅，换图幅要重建对象」 | `862a4b6` |
| I1 | Important | 工位判定：有判定节点时 `bAll` 被整个丢掉，真故障可被报成「合格」 | 已修：口径改 `!bAborted && bAll && (有判定 ? 判定ok : true)`。多判定节点无需单独处理——每个 Judge 都写自己的 `节点.ok`，已被 `bAll` 全部 AND 进来 | `e21de18` |
| I2 | Important | 卡尺：量测框被基准系推出图外时抛 HALCON #3022 → `Failed`（故障），而非业务结果 | 已修：加确定性出图预检（四角包围盒与图无交集 **或** 中心出图），命中即 `value=NaN`、`ok=false`、状态 `Ok`，报文说人话并照常画出量测框；`try/catch` 仍留作最后一道网。找圆经核查本就正确，未改动 | `e21de18` |
| I3 | Important | `NodeBrief` 缺 `bOk`，S1-b 的 RailBar 画不出「跑通了但判 NG」 | 已修：`NodeBrief` 加 `bool bOk`，`runOne` 把已算出的节点判定位一并存进显示包；spec §5.2 结构定义同步 | `e21de18` |
| I4 | Important | 池块公式偏离 spec §5.1；桥的已投递未消费事件是无界持帧方 | 已修（两处有界改动）：① 池块 = `(方案显式 poolBlocks，否则 队列容量×2+4) + 消费该相机的工位数`，按**真的消费这台相机**的工位数而非方案总工位数；② `SignalBridge` 加原子在途计数与 `kMaxInFlight=4` 上限，超限的记录只丢 `pFrame`、计数与显示包照发。**通用的有界事件队列不在本波范围内，属 S1-b 的设计问题** | `e21de18` |
| I5 | Important | 台账/验收记录没有记录 C1 的修复缺口，验收表把它打成「通过」 | 已修：本节即是补记；验收表相关行的 判定 已按修复波实际情况改写（见上表 3/4/5/7/8/9 行） | 本次 |

**Ruling 9（卡尺量不到边时把四个 `edgeXRow/Col` 键置 NaN）经终审核实后撤回**：该裁定的前提是「不写这些键会保留上一轮的值」，而 `StationRunner::runOne` 每轮新建局部 `abi::ResultTable`，叠加图元也每轮重建，旧值根本不会残留，键只是「缺失」而非「陈旧」。风险被高估，改 NaN 只剩「字段在场性一致」这一条便利理由，不是承重项，降级为 Minor 并延后。

## 遗留 Minor（本切片评审记录）

原始清单（Task 3 ①④、Task 5 ① 已在修复波中处理，见上一节）：

- Task 3: ①`<QFileInfo>` 未用 ②HALCON ReadImage/WriteImage 路径用 toStdString() UTF-8，非 ASCII 现场路径需核对 HALCON filename_encoding（既有惯例，S1-b/S2 在 HalconEngine::init 里 set_system('filename_encoding','utf8') 并加用例）③StartIndex 在 open 前只拒负数，open 时再钳 ④Folder 特征无直接用例 ⑤报告「唯一改动」措辞低估注释改动
- Task 5: ①refreshRow 尾注「节流留给 S1」已过时 ②m_strStatusBase 注释顺手改 onFlushed（有益）③onFlushed 对不在方案里的工位名也计入总数（与旧 onRecord 同，不崩）
- Task 7: train() 建目录只认正斜杠，Windows 反斜杠绝对路径不会自动建目录（失败路径优雅，报错清楚）
- Task 8: ①卡尺 rotationOf/rect 几何只在单位阵与平移下测过（旋转基准系无用例，代数上四角永远垂直、符号与 T7 约定一致）②找圆图幅变化分支未独立触发③Ruling 9 那条已定，找圆无同类问题（每轮无条件写 NaN）

### 终审分诊后的最终状态

| 遗留项 | 状态 | 说明 |
|---|---|---|
| T3-① `<QFileInfo>` 未用 | **已修**（`862a4b6`） | 一行删除，随 C2 一并带上 |
| T3-② HALCON `filename_encoding` 未核 | **延后 S1-b/S2** | `TestHeadless` 实测已证明含中文的 `recipes/assets/工位1/形状匹配.shm` 在本机写读往返正常，风险低于原判；按原计划在 `HalconEngine::init` 统一 `set_system('filename_encoding','utf8')` 并加用例 |
| T3-③ `StartIndex` open 前只拒负数 | **延后** | `open()` 会钳到 0，行为已在注释里写明，无正确性风险 |
| T3-④ Folder 特征无直接用例 | **已修**（`862a4b6`） | 与 C2 的池守卫一起写——正是这块缺口掩盖了那个越界写 |
| T3-⑤ 报告措辞低估注释改动 | **延后/关闭** | 流程记录问题，不涉代码 |
| T5-① `refreshRow` 尾注过时 | **已修**（本次，D） | 原注释说节流器还没做，是**误导性**的（节流器本切片已落地并接上） |
| T5-② `m_strStatusBase` 注释顺手改 | **已完成** | 无需动作 |
| T5-③ `onFlushed` 计入方案外工位 | **延后** | 与 S0-b3 同源、不崩（`refreshRow` 会跳过它），只是表会随 S3/S4 的外来工位名无界增长；等 S3 引入外来工位名时一并处理 |
| T7 `train()` 建目录只认正斜杠 | **延后** | 失败路径优雅、报错清楚；`nSlash > 0` 应为 `>= 0`（路径以 `/` 开头时不建目录），不阻塞 |
| T8-① 卡尺旋转基准系无回归用例 | **延后 S1-b** | 终审已用 HALCON 官方文档 + 探针程序**实证正确**（见本文件「终审与修复波」开头），只欠回归用例，S1-b 做 ROI 编辑器时补 |
| T8-② 找圆图幅变化分支未触发 | **延后 S2** | 真相机换分辨率时补；补的时候要与 C2 的池守卫口径对齐——图幅变化在 SimCamera 侧是被**拒绝**的，找圆侧是**重建模型**，两边语义不同要写清楚 |
| T8-③ Ruling 9 卡尺边坐标置 NaN | **撤回，降级 Minor 后延后** | 裁定前提「保留上一轮值」经终审核实**不成立**（结果表每轮新建、叠加每轮重建），详见上一节末尾 |

- 形状匹配：建模输入变了却重训失败时，`m_strNoModelReason` 为空，`run()` 报的是「未训练：没有模型文件也没有参考图」而不是训练失败的原因（定向复审的次级观察；安全性不受影响——仍是 ConfigError 拒绝，`applyParams` 返回真实错误且被热更新调用方记 ERROR）

## 控制端裁定（执行期）

- Ruling 10: 事实澄清——SimCamera 的图幅守卫本就是为混杂目录设计的；但设计文档 §1 决策 1 与 §7.2 人工验收 2 里「20 张 brake_disk」的措辞失实，已随收尾把 spec 与验收记录改成「11 张 `brake_disk_bike_*`，循环产出 20 条记录全部通过，另 9 张 part_* 因图幅不同跳过」

## 无头实测数据（修复波后，`e21de18`）

```
records=20 target=20
station 工位1 runs=20 ok=20 pass=20 notOk=0 aborted=0 timeouts=0 avgUs=6811 pushed=20 popped=20 dropped=0 expired=0 peak=1
node 工位1/判定 avgUs=119 notOk=0
node 工位1/卡尺 avgUs=165 notOk=0
node 工位1/图像源 avgUs=78 notOk=0
node 工位1/形状匹配 avgUs=3462 notOk=0
node 工位1/找圆 avgUs=2924 notOk=0
log dropped=0
result=ok        exit=0
```

> 口径提醒（终审 M13）：node 行的 `notOk=N` 统计的是**引擎状态非 Ok** 的次数（故障维度），不是「判定不合格」的次数。
> 「五节点 notOk=0」证明的是「没有任何节点出故障」，「判定合格」由 `pass=20` 证明，两者不可互相替代。

（修复波前的旧口径数据：`269143e` 时 `avgUs≈5855`、判定 115 / 卡尺 150 / 图像源 75 / 形状匹配 3507 / 找圆 1941，`pass=20`。）

## S1-b 必须知道（来自终审 Recommendations）

1. **`NodeBrief` 现在有 `bOk` 了**（终审 I3，`e21de18`）：节点自身的判定位随显示包一起到界面，RailBar 的「红 = NG」直接读它。**不要**用 `status` 近似——NG 与合格的 `status` 都是 `Ok`；也不要从 `items` 反推——图像源这类节点一条检查项都没有。
2. **ROI 编辑器有一个设计洞，必须先定方案**：ROI 参数存的是「参考系坐标」，drawing object 画的是「当前图坐标」，而两者之间的 `base` **没有随记录传给界面**（`DisplayPack` 里没有 base，`RecordView` 里也没有）。用户在图上拖出来的框，`get_drawing_object_params` 拿到的是当前图坐标，在 `base != 单位阵` 时直接 `setParam` 写回去是错的。两条出路二选一：把定位节点的 `base` 放进 `DisplayPack`，界面画之前正变换、写回之前逆变换；或规定「只能在冻结的、定位成功的那一帧上编辑 ROI，并用那一帧的 base 逆变换」。**这是 S1-b 的头号设计风险，比 HWindow 嵌 Qt 更容易翻车。**
3. **叠加图元的坐标约定**：`OverlayItem::pts` 存的是 `QPointF(col, row)`（x = 列、y = 行，见 `abi/Overlay.h` 与各算子的 `push_back(QPointF(cols[k], rows[k]))`），而 `dRow/dCol/dRadius` 是分开的行/列标量。HALCON 的 `disp_polygon(Rows, Cols)` / `disp_circle(Row, Col, Rad)` 要的是**行在前**，所以 `HalconView` 画折线时必须做一次 x/y 互换。这条务必写进 `HalconView` 的注释，否则会是一个「所有折线沿主对角线镜像」的经典 bug。
4. **窗口持帧要计入池块预算**：`DisplayThrottle` 每工位已经留了一条最新记录，窗口再「冻结」就是第二条。池块公式已按 spec §5.1 定为 `(方案显式 poolBlocks，否则 队列容量×2+4) + 消费该相机的工位数`；「冻结」请实现成**只持一份 `RecordView`**，不要再另存一份帧。完整的持帧账见 `src/07适配层/README.md`。
5. **桥有在途上限（终审 I4）**：`SignalBridge::kMaxInFlight = 4`。已投递未消费的事件超过它时，投递的视图**不带 `pFrame`**（计数、`bOk`、显示包照常）。因此界面侧的契约是「**`bHasFrame` 为真也可能 `pFrame` 为空**」——那一轮本来有帧，只是主线程堵着，这一条没给像素，只更新计数不画图即可；`pFrame` 空且 `bHasFrame` 假才是「软触发超时、根本没帧」。
6. **`DisplayThrottle` 的 API 面对切换工位不够用**：没有 `latest(strStation)` 之类的取数接口，`flushNow()` 只刷**脏**工位。用户在 RailBar 上切到一个暂时没有新记录的工位时，窗口拿不到任何东西可画。建议加 `const RecordView* latest(const QString&) const`。
7. **`RecordView` 丢掉了 `nPartNo / nFrameId / nFrameTsUs`**（`RunRecord` 有，桥没拷）。状态栏「当前件号」、训练时给参考图命名、将来 S3 存图对帧都要用，加三个标量成本为零。
8. **形状匹配的参考原点契约（终审 C1）**：`.shm` 里不记录训练时用的 ROI，所以**`.shm` 与它的 `modelRoi` 必须一起走**。属性表改了模型区域而工具有参考图时会**自动重训**；没有参考图时模型作废、`run()` 报 ConfigError。ROI 编辑器写回 `modelRoi` 时要按这条预期设计交互（改完区域要么给参考图、要么点训练）。

## 待 S1-b

- HalconView（HWindow 承载、叠加图元、ROI drawing object）、RailBar、PropertyDrawer、CheckItemPanel、训练按钮链路、关窗自动存
- 人工验收 1–4（设计 §7.2）
