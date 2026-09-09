# T2 设计：算子优化 P1 切片（坐标系口径、基准传递、卡尺/找圆/直线/斑点/一维码/二维码/OCR 参数补齐）

> 日期：2026-09-09　状态：用户已定（14:1x「可以」——按 P1 → P2 两个切片执行）。按 plan-first 单次确认后各阶段连续自动执行。
> 来源：用户给的 MVTec 公众号文章（其内容均可回溯到 mvtec.com 与 HALCON 26.05 文档）+ 本机 HALCON 文档
> `E:\DevelopmentTools\halcon\MvTec26\HALCON-26.05-Progress\doc\html\reference\operators\*.html`（26.05 的 `set_data_code_2d_param` 等）与
> `...\MvTec25\HALCON-25.11-Progress\doc\html\reference\operators\*.html`（25.11 版本，通用算子文案相同）。
> 上游：T1 算子波（`src/06检测工具/README.md`）、U1-d/U1-e（`docs/验收记录-U1d.md`）。

## 1. 范围与决策

| # | 项 | 决策 |
|---|----|------|
| D1 | 横切·坐标系口径 | 下游算子把 ROI 中心过基准系时统一改用 **`affine_trans_pixel` 口径**（与 HALCON 变换图元 `affine_trans_contour_xld/region/image` 同一口径），抽成公共内联助手；用「图元变换 vs 点变换」做判定用例，不凭文档猜。 |
| D2 | 横切·基准传递 | 流程引擎按**首前驱链**向上找最近一个发过 `base` 的节点作为本节点的基准（当前只看直接前驱一跳，卡尺后面接的浓淡/斑点拿不到形状匹配的基准）。 |
| D3 | 卡尺 | 加 `mode`（边对/单边）、`interpolation`、`transition` 的 `*_strongest`、`edgeSelect`；输出全部边对宽度 `distances` 与 `count`；`sigma ≤ 0.5×量测半长` 校验。 |
| D4 | 找圆 / 拟合直线 | 加 `sigma`（`measure_sigma`）、`distanceThreshold`（`distance_threshold`，缺省 3.5）、`randSeed`（`rand_seed`，缺省 42）。 |
| D5 | 斑点 | 分割方式 `segMode`（固定/自动大津/动态/方差）、开闭运算、圆度/各向异性/矩形度筛选。**4/8 邻域不做**（见 §7）。 |
| D6 | 一维码 | `elementSizeMax`、`orientation`/`orientationTol`、`measThresh`、`stopAfterResultNum`、多码制 `codeTypes`；输出 `types`。 |
| D7 | 二维码 | `stopAfterResultNum`（替掉写死的 1000）、`moduleSizeMin/Max`、`symbolSizeMin/Max`、`contrastMin`、`contrastTolerance`、`deformationTolerance`。 |
| D8 | OCR | 字体表加 SEMI 与 HandWritten。 |
| D9 | 收尾 | `src/06检测工具/README.md` 回填 T1 未登记的算子 10–16 与 P1 参数；验收记录 `docs/验收记录-T2.md`；HANDOFF/DEVLOG。 |

不改 ABI（`kAbiVersion = 2` 不动）：新增的都是参数与输出字段，助手为头文件内联函数。

## 2. 现状与差距（盘点结论）

- 八个下游算子（卡尺、找圆、斑点、浓淡、拟合直线、一维码、二维码、OCR）都用 `ctx.hoBase.AffineTransPoint2d(row, col, &col)` 变换 ROI 中心；形状匹配的 `base = hom_mat_2d ∘ translate(−refRow, −refCol)`，其叠加轮廓用 `AffineTransContourXld(hom)` 画。HALCON 文档（`affine_trans_pixel`）：图元变换先把坐标从「原点在左上像素中心」的标准系换到「原点在左上像素左上角」的系再套矩阵；`affine_trans_point_2d` 不做这一步。两者在纯平移时相同，旋转 180° 时相差整 1 px、缩放 s 时相差 0.5·(s−1)。下游 ROI 与叠加轮廓因此不同口径。
- `FlowEngine::run`（`src/01视觉内核/FlowEngine.cpp:80`）只查 `keyOf(firstPred, base)`；只有形状匹配发 `base`，所以「形状匹配 → 卡尺 → 浓淡」里浓淡拿不到基准。
- 卡尺：`HMeasure` 每次构造，插值写死 `nearest_neighbor`，只有 `MeasurePairs`，`pairSelect` 只有 first/last/widest，其它边对不输出，`sigma` 与半长不校验（HALCON：`Sigma` 不得大于约 `0.5×Length1`，否则量不到边）。
- 找圆/拟合直线：`sigma` 写死 1.0；`distance_threshold`、`rand_seed` 用 HALCON 缺省（未固定 → RANSAC 结果理论上可随机）。
- 斑点：只有固定灰度阈值 + 面积筛选；无形态学、无其它形状特征。
- 一维码：只设 `element_size_min`/`timeout`；单码制。二维码：`stop_after_result_num` 写死 1000。OCR：字体表 8 个。

## 3. 横切 A：坐标系口径助手（D1）

新增头文件 `src/01视觉内核/abi/BaseTransform.h`（仅内联，不进 DLL 导出表）：

```cpp
namespace quartz::abi {
struct BasePoint { double dRow = 0.0; double dCol = 0.0; };
// 参考图坐标 (dRow, dCol) 经基准系 hoBase 变换到当前图坐标——像素口径（affine_trans_pixel），与 HALCON 变换图元同一口径
inline BasePoint transformBasePoint(const HalconCpp::HHomMat2D& hoBase, double dRow, double dCol);
// 基准系的旋转分量（弧度），HomMat2dToAffinePar 的 Phi；纯平移/单位矩阵为 0
inline double rotationOfBase(const HalconCpp::HHomMat2D& hoBase);
}
```

判定用例（`src/tests/TestBaseTransform.cpp`）以两个**独立判据**决定口径：
1. 单点 XLD 轮廓经 `AffineTransContourXld(M)`（M = 绕 (100,100) 旋转 180°）的落点，必须与 `transformBasePoint(M, r, c)` 一致（1e-6）；并明确断言与 `AffineTransPoint2d` 的差为 1 px（证明修的是真问题）。
2. 用 HALCON 通用形状模型在「参考图旋转 180°」的搜索图上找到实例，`transformBasePoint(hom_mat_2d, 0, 0)` 必须等于结果的 `row/column`（1e-2）。
两判据若互相矛盾，实施者停下报告，不得自行取舍。

八个下游算子把 `AffineTransPoint2d` + 各自的 `rotationOf` 换成助手；形状匹配（对端领地）不动——其 `base` 组成在像素口径下自洽：`pixel(hom∘T, r, c) = pixel(hom, r−refRow, c−refCol)`。

## 4. 横切 B：基准沿首前驱链传递（D2）

`FlowEngine::run` 内维护本次运行的 `QHash<QString, HHomMat2D> mapEffBase`：节点跑完后，若结果表有 `<node>.base` 则记为该节点的有效基准，否则继承其首前驱的有效基准（有才继承）。跑节点前 `ctx.hoBase = mapEffBase.value(firstPred)`，没有则单位矩阵。单跳情形与现状完全等价；`strStopAfter`、截止时间分支不受影响。不往结果表里写透传的 `base`（表只记算子真正发出的）。

## 5. 各算子参数（键名 / 类型 / 缺省 / 范围 / 组 / 层级 / 显示条件）

约定：新参数一律追加在各自 `specs()` 的现有条目之后（不打乱现有面板顺序）；`strTip` 写清 HALCON 参数名与含义；Enum 缺省必须在表内（`TestParamSpecInvariants` 守）；JSON 往返（`save/load`）覆盖全部新键。

### 5.1 卡尺（`03卡尺`）
| 键 | 类型 | 缺省 | 范围/枚举 | 组 | 层 | 显示 |
|---|---|---|---|---|---|---|
| `mode` | Enum | `pairs` | `pairs`=边对量宽 / `pos`=单边找位 | 量测 | Field | — |
| `transition` | Enum（扩） | 不变 | 原 `all/positive/negative` + `all_strongest/positive_strongest/negative_strongest` | 不变 | 不变 | — |
| `pairSelect` | 不变 | 不变 | 不变 | 不变 | 不变 | `mode`=`pairs` |
| `edgeSelect` | Enum | `first` | `first/last/strongest`（strongest=幅值绝对值最大） | 量测 | Field | `mode`=`pos` |
| `interpolation` | Enum | `nearest_neighbor` | `nearest_neighbor/bilinear/bicubic` | 量测 | Expert | — |

- `applyParams` 校验：`sigma > 0.5 × roi.dLen1` → 拒绝，文案「sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）」；`mode=pos` 且 `transition` 以 `_strongest` 结尾 → 拒绝「单边模式不支持 *_strongest」。
- `pairs` 模式输出：现有字段 + `count`（边对数）+ `distances`（全部边对宽度列表，HALCON 顺序）。
- `pos` 模式：`MeasurePos`；`value` = 所选边相对量测框中心沿量测方向的有符号位置（px，`(col−c0)·cos φ + (row−r0)·sin φ`），检查项名「边位置」，`edge1Row/edge1Col` 为该边，`amplitude` 为其幅值；`edge2*` 不写；叠加 = 量测框 + 一条边线。找不到边 → `value=NaN`、`ok=false`、状态 Ok（沿用现有业务 NG 口径）。
- 出图预检、报文文案沿用现有实现。

### 5.2 找圆（`04找圆`）与拟合直线（`12拟合直线`）
| 键 | 类型 | 缺省 | 范围 | 组 | 层 | HALCON |
|---|---|---|---|---|---|---|
| `sigma` | Double(1 位) | 1.0 | 0.4–20 | 量测 | Expert | `measure_sigma` |
| `distanceThreshold` | Double(1 位) | 3.5 | 0.1–100 | 量测 | Expert | `distance_threshold` |
| `randSeed` | Int | 42 | 0–1000000 | 量测 | Expert | `rand_seed` |

三者作为 `AddMetrologyObject*Measure` 的 GenParam 一并传入。校验 `sigma > 0.5 × measureLength1`（拟合直线用其对应的量测半长键）→ 拒绝，文案同卡尺。

### 5.3 斑点（`10斑点`）
| 键 | 类型 | 缺省 | 范围/枚举 | 组 | 层 | 显示 |
|---|---|---|---|---|---|---|
| `segMode` | Enum | `fixed` | `fixed`固定阈值 / `auto`自动阈值（大津 `max_separability`）/ `dyn`动态阈值 / `var`方差阈值 | 分割 | Field | — |
| `grayMin`/`grayMax` | 不变 | | | | | `segMode`=`fixed` |
| `polarity` | Enum | `light` | `light`/`dark` | 分割 | Field | `segMode` ∈ {auto,dyn,var} |
| `maskSize` | Int | 15 | 3–201 | 分割 | Field | `segMode` ∈ {dyn,var} |
| `dynOffset` | Double(1 位) | 15 | 1–255 | 分割 | Field | `segMode`=`dyn` |
| `varStdDev` | Double(1 位) | 2.0 | 0.1–20 | 分割 | Expert | `segMode`=`var` |
| `varAbsThreshold` | Double(1 位) | 15 | 0–255 | 分割 | Expert | `segMode`=`var` |
| `openRadius` | Double(1 位) | 0 | 0–50（0=关） | 形态学 | Field | — |
| `closeRadius` | Double(1 位) | 0 | 0–50（0=关） | 形态学 | Field | — |
| `circularityMin` | Double(2 位) | 0 | 0–1（0=关） | 筛选 | Field | — |
| `anisometryMax` | Double(1 位) | 0 | 0–100（0=关；开时 ≥1 有意义） | 筛选 | Field | — |
| `rectangularityMin` | Double(2 位) | 0 | 0–1（0=关） | 筛选 | Field | — |

流水：`ReduceDomain` → 分割（fixed `Threshold`；auto `BinaryThreshold("max_separability", polarity)` 并输出 `usedThreshold`；dyn `MeanImage(maskSize,maskSize)` + `DynThreshold(offset, polarity)`；var `VarThreshold(maskSize, maskSize, varStdDev, varAbsThreshold, polarity)`）→ `openRadius>0` 先 `OpeningCircle` → `closeRadius>0` 再 `ClosingCircle` → `Connection` → `SelectShape("area")` → 开启的筛选项合成一次 `SelectShape(features, "and", mins, maxs)` → 现有计数/面积和/检查项/叠加。`maskSize` 偶数 → applyParams 拒绝「maskSize 须为奇数」。

### 5.4 一维码（`14一维码`）
| 键 | 类型 | 缺省 | 范围 | 组 | 层 | HALCON |
|---|---|---|---|---|---|---|
| `elementSizeMax` | Double(1 位) | 8.0 | 1–100 | 解码 | Expert | `element_size_max` |
| `orientation` | Double(1 位) | 0 | −90–90 | 解码 | Expert | `orientation` |
| `orientationTol` | Double(1 位) | 90 | 0–90（90=任意方向） | 解码 | Expert | `orientation_tol` |
| `measThresh` | Double(2 位) | 0.05 | 0–1 | 解码 | Expert | `meas_thresh` |
| `stopAfterResultNum` | Int | 0 | 0–100（0=不限） | 解码 | Field | `stop_after_result_num` |
| `codeTypes` | Text | 空 | 逗号分隔的码制名（取自 `codeType` 枚举值，不含 auto） | 解码 | Field | — |

`codeTypes` 非空时覆盖 `codeType`，以 HTuple 多码制传给 `FindBarCode`；含未知码制名 → applyParams 拒绝「未知码制：X」。输出新增 `types`（各结果的 `decoded_types`）。

### 5.5 二维码（`15二维码`）
| 键 | 类型 | 缺省 | 范围/枚举 | 组 | 层 | HALCON |
|---|---|---|---|---|---|---|
| `stopAfterResultNum` | Int | 0 | 0–1000（0=不限，内部沿用 1000） | 解码 | Field | `FindDataCode2d` GenParam `stop_after_result_num` |
| `moduleSizeMin`/`moduleSizeMax` | Int | 0 | 0–100（0=按预设） | 解码 | Expert | `module_size_min/max` |
| `symbolSizeMin`/`symbolSizeMax` | Int | 0 | 0–200（0=按预设；DM=行列数、QR=版本…按码制） | 解码 | Expert | `symbol_size_min/max` |
| `contrastMin` | Int | 0 | 0–100（0=按预设） | 解码 | Expert | `contrast_min` |
| `contrastTolerance` | Enum | `preset` | `preset` + 文档列出的取值 | 解码 | Expert | `contrast_tolerance` |
| `deformationTolerance` | Enum | `preset` | `preset` + 文档列出的取值（QR 专属） | 解码 | Expert | `deformation_tolerance` |

非 `preset`/非 0 才下发；下发被 HALCON 拒绝（码制不支持）→ applyParams 拒绝并点名参数与码制。取值表由实施者从 26.05 的 `set_data_code_2d_param.html` 抄，不凭记忆。

### 5.6 OCR（`16OCR`）
`font` 枚举追加 `SEMI` 与 `HandWritten_0-9`，Rej/NoRej 变体与现有条目同一口径；字体文件名以 `%HALCONROOT%/ocr` 目录实际文件为准（`SEMI_Rej.omc`/`SEMI_NoRej.omc`、`HandWritten_0-9_Rej.omc`/`HandWritten_0-9_NoRej.omc`）。

## 6. 测试
- 新：`TestBaseTransform.cpp`（§3 两判据）。
- 扩：`TestFlowEngine.cpp`（三跳链继承、中间节点自发 base 覆盖）、`TestCaliper.cpp`（单边/插值/最强/全部边对/sigma 校验/往返）、`TestFindCircle.cpp` 与 `TestFitLine.cpp`（新参数缺省、sigma 校验、同 seed 两次结果逐位一致、往返）、`TestBlob.cpp`（四种分割、开运算去噪、三种筛选、maskSize 校验）、`TestBarCode.cpp`（多码制、`types`、未知码制拒绝、`stopAfterResultNum`、往返）、`TestDataCode.cpp`（`stopAfterResultNum`、模块/对比度参数、QR `deformationTolerance`、不支持组合拒绝、往返）、`TestOcr.cpp`（新字体在表内且文件可读）。
- 例图：`${HALCONEXAMPLES}/images/barcode/code128/code12801.png`、`barcode/ean13/ean1301.png`、`datacode/ecc200/ecc200_cpu_001.png`、`datacode/qrcode/qr_generated.png`；合成图沿用各测试现有做法。
- 门槛：零警告；全量用例只增不减（当前 269 passed / 1 skipped）；无头 `default.json --frames 20 --fps 20` 仍 `pass=20`；12 s GUI 冒烟无 `[ERROR]`。

## 7. 不在本切片
- 斑点 4/8 邻域：HALCON 只能靠 `set_system('neighborhood')` 进程级全局切换，多工位并行下不安全，不做；需要时另议。
- P2：形状匹配 `contour_pruning` 样本集训练进设置窗口；metrology/measure 对象复用（`align_metrology_model`/`translate_measure`）；条码/二维码 `train` 与 ISO 15415 质量输出；OCR `find_text` 分割。P3：Deep OCR、预处理节点、灰度直方图。

## 8. 提交与门槛
每任务独立提交（`git add <具体文件>` + `git -c core.quotepath=false commit -m ... -- <paths>`），不推送；DEVLOG 每任务一条；对端领地（`src/06检测工具/02形状匹配/*`、`src/10应用/评测/*`、`evals/*`、`src/tests/TestShapeMatch*.cpp`）只读。
