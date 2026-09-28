# Quartz 形状匹配算子升级设计（SM：对标 PatMax / 图形搜索）

> 日期：2026-09-07　作者：ZJH（Claude 协作）　状态：草案，待用户审阅
> 决策来源：本轮头脑风暴用户已定——评测材料用 HALCON 自带 2D 匹配示例图；四组功能一次做齐（掩模 / 缩放容差 / 多实例 / 原点偏移 + 负区域 + 模型检视）；一份 spec 不拆；技术路线 **A + M1 + E1**（迁移到 HALCON 通用形状模型；掩模与负区域以 `.hobj` 区域文件作为节点资产；`quartz.exe --eval` 无头评测）。
> 分阶段：P1 算法核心 → P2 掩模与界面 → P3 评测与验收（CLAUDE.md「大型任务分阶段自动执行」：整体方案确认一次后连续执行）。

---

## 1. 背景与目标

现有「形状匹配」节点（`src/06检测工具/02形状匹配/`）走 HALCON 经典 API：`CreateShapeModel` + `FindShapeModel`，只找 1 个实例、矩形 ROI、无掩模、无缩放、原点固定在 ROI 重心、对比度一个整数、精度档 `least_squares`。与康耐视 PatMax / 基恩士「形状搜索」相比，缺的是**操作层的完整性**而不是底层能力——HALCON 26.05 的通用形状模型（`create_generic_shape_model` 一族）已经把这些能力收进一个句柄。

| 能力 | PatMax（VisionPro / In-Sight） | 基恩士 形状搜索 | Quartz 现状 | 本轮 |
|---|---|---|---|---|
| 训练区 + 掩模（忽略区） | ✓ Train Region / Mask | ✓ 无效区域 | ✗ 只有 rect1 ROI | ✓ 掩模 `.hobj`，在图上累加图形（矩形/旋转矩形/圆/多边形） |
| 原点（基准点）可移 | ✓ Origin | ✓ 基准点 | ✗ 固定重心 | ✓ 原点偏移（模型坐标系内的行/列偏移） |
| 缩放容差 | ✓ Scale / Aspect DOF | ✓ 缩放范围 | ✗ | ✓ 各向同性 + 各向异性两档 |
| 多实例 | ✓ N 个结果 | ✓ 检出个数 | ✗ 固定 1 | ✓ N 个 + 排序（分数/行/列）+ 个数判定 |
| 负区域（不该出现的东西） | Clutter（评分扣除） | — | ✗ | ✓ `.hobj` 负区域 + 杂波分数上限 |
| 形变容忍 | ✓ Elasticity | ✓ 变形容许 | ✗ | ✓ `max_deformation` |
| 极性 | ✓ Ignore polarity | ✓ | 固定 `use_polarity` | ✓ 四档枚举 |
| 对比度 | ✓ 阈值 + 自动估计 | ✓ 边缘强度 | 单整数（0=auto） | ✓ 高/低滞后阈 + 最小对比度，自动估计值可在「检视」回显 |
| 超时 | ✓ | ✓ | ✗ | ✓ 毫秒超时，超时按业务未找到处理 |
| 精度档 | 亚像素 | 亚像素 | `least_squares` | ✓ 默认 `least_squares_high`，可选 `very_high` |
| 模型检视 | ✓ 显示训练特征 | ✓ 轮廓 | ✗（只有运行后叠加） | ✓「检视」按钮：参考图上叠模型轮廓、训练域、掩模、负区域、原点，回显估计参数 |
| 客观评测 | 厂商自证 | 厂商自证 | ✗ | ✓ `--eval` 跑 HALCON 示例图集，经典 vs 通用逐指标对比 |

三个目标的落点：

- **高精度高准确**：`subpixel=least_squares_high/very_high`、`min_contrast`/滞后对比度、`metric` 极性、`max_deformation`、负区域、超时；用合成变换（真值解析已知）量化位置/角度/尺度误差，用示例图集量化检出率与误检率。
- **操作简单**：参数分三层（基本 / 缩放 / 高级），默认值等价旧行为；一键「训练」不变；掩模/负区域在图上画、不填数字；「检视」把模型学到了什么摆到眼前。
- **功能补齐**：上表「本轮」列。

## 2. 范围

**做**：形状匹配算子迁移到通用形状模型；参数补齐；多实例输出与基准坐标系契约；掩模/负区域资产文件与编辑器；模型检视；`--eval` 评测子系统；单元测试；旧方案/旧模型兼容；文档（README、验收记录）。

**不做**（明确排除，另立课题）：XLD/DXF 轮廓建模（`create_shape_model_xld`）；彩色度量 `ignore_color_polarity`（输入统一转灰度）；局部可变形匹配（`create_local_deformable_model`）与 NCC 匹配；多模型同时查找（`HShapeModelArray`）；PatMax 结果导入导出；标定与物理单位换算；训练样本式训练（`sample_based_training`）与 `high_noise_sample`；把 ABI 的 `ParamSpec` 扩成数组类型（掩模走文件，不改 ABI）。

## 3. 总体架构（路线 A）

- **同一个插件、同一个节点类型名「形状匹配」、同一个 DLL** `quartz_tool_shapematch`：原地升级，不新增节点类型，旧方案不改就能加载（§10）。
- 算子内部：`HShapeModel m_model` 改由 `CreateGenericShapeModel` → `SetGenericShapeModelParam(...)` → `TrainGenericShapeModel(tmpl)` 建立；查找改 `FindGenericShapeModel` → `HGenericShapeModelResult`。
- 训练域 = 「ROI 区域 − 掩模区域」经 `ReduceDomain` 交给训练（文档原文：*The domain of the image given in Template sets the ROI of the model*；*The model origin is defined by the center of gravity of the image domain*）。掩模不需要任何新 API，就是训练域。
- 节点资产目录不变：`recipes/assets/<工位>/<节点>.*`。新增四种文件（表 §5.1）。
- 编辑器：`FlowEditController::onPropButton` 按键名分发新增三支（`editMask` / `editClutter` / `inspect`）；掩模与负区域共用一套「区域编辑会话」（§6）。
- 评测：`src/10应用/评测/`（`EvalConfig` / `EvalRunner` / `EvalReport`），入口 `quartz.exe --eval <config.json>`（§7）。

依赖方向不变：界面依赖 ABI 与资产文件约定，不链接算子代码；算子不依赖界面。「检视」所需的模型信息由算子在训练时**写成文件**（§5.1 的 `.model.json` / `.contours.hobj`），编辑器只读文件——这是唯一能让主线程界面拿到工位线程里那份模型的路径，又不引入跨模块链接。

### 3.1 已核实的 HALCON 26.05 C++ 接口（头文件行号为证据）

| 接口 | 证据 |
|---|---|
| `void HShapeModel::CreateGenericShapeModel()` | HShapeModel.h:427 |
| `void SetGenericShapeModelParam(const HTuple& Name, const HTuple& Value) const` | HShapeModel.h:442 |
| `HTuple GetGenericShapeModelParam(const HTuple& Name) const` | HShapeModel.h:436 |
| `void SetGenericShapeModelObject(const HObject&, const HTuple& Name) const`（Name 含 `'clutter_region'`） | HShapeModel.h:439；set_generic_shape_model_object 文档名表 |
| `HObject GetGenericShapeModelObject(const HTuple& Name) const`（`'contours'` / `'clutter_region'`） | HShapeModel.h:448；get_generic_shape_model_object 文档名表 |
| `void TrainGenericShapeModel(const HObject& Template) const` | HShapeModel.h:445 |
| `HGenericShapeModelResult FindGenericShapeModel(const HObject& SearchImage, Hlong* NumMatchResult) const` | HShapeModel.h:433 |
| `HTuple HGenericShapeModelResult::GetGenericShapeModelResult(const HTuple& MatchSelector, const char* Name) const` | HGenericShapeModelResult.h:73 |
| `HObject GetGenericShapeModelResultObject(const HTuple& MatchSelector, const char* Name) const`（`'contours'` / `'clutter_region'`） | HGenericShapeModelResult.h:87 |
| `Read/WriteShapeModel(const char*)` | HShapeModel.h:174 / 188 |
| `HXLDCont GetShapeModelContours(Hlong Level) const` | HShapeModel.h:199 |
| `HRegion::Union2 / Difference / Intersection / Complement / GenRegionPolygonFilled / GenEmptyRegion` | HRegion.h:267 / 400 / 340 / 403 / 532 / 632 |
| `HRegion::WriteRegion / ReadRegion(const char*)` | HRegion.h:1187 / 1198 |
| `HDrawingObject::CreateDrawingObjectXld(const HTuple& Row, const HTuple& Column)`、`GetDrawingObjectParams(const char*)`、`GetDrawingObjectIconic()` | HDrawingObject.h:147 / 136 / 110 |

通用模型参数名全集（set_generic_shape_model_param 文档名表抽取，本设计用到的加粗）：**angle_start / angle_end** / angle_step / **num_levels** / optimization / **metric** / **contrast_low / contrast_high / min_contrast** / **iso_scale_min / iso_scale_max** / iso_scale_step / **scale_row_min / scale_row_max / scale_column_min / scale_column_max** / scale_*_step / **min_score / num_matches / max_overlap / greediness / subpixel / max_deformation / timeout** / **origin_row / origin_column** / **use_clutter / clutter_contrast / max_clutter** / clutter_hom_mat_2d / contour_pruning / border_shape_models / strict_boundaries / model_cache / …。结果名：**row / column / angle / scale_row / scale_column / score / clutter_score / num_match_result / hom_mat_2d**。

注意角度参数在通用 API 叫 `angle_start` / **`angle_end`**（不是 `angle_extent`）：算子内部换算 `angle_end = angle_start + angle_extent`，对外键名不变。

### 3.2 待核实项（P1 首个任务做 spike，逐条落台账；每条都给了两种结果下的做法）

| # | 问题 | 若成立 | 若不成立 |
|---|---|---|---|
| V1 | `write_shape_model` 保存通用模型后，`read_shape_model` 读回是否保留负区域、原点偏移与自动估计出的 contrast_low/high/min_contrast | 读回后只重设**查找期**参数 | 读回后按 §5.4 的「负区域为空则重训」兜底；原点每次重设（`origin_*` 可随时设，文档已证） |
| V2 | 训练后 `GetGenericShapeModelParam("contrast_low"/…)` 对设了 `'auto'` 的参数是否返回估计值 | `.model.json` 记估计值，「检视」回显 | `.model.json` 记 `auto`，「检视」回显「自动」 |
| V3 | `timeout` 到期时 `FindGenericShapeModel` 抛的错误码（文档：H_ERR_TIMEOUT，预期 9400） | 按码识别为业务「超时」 | 按 `ErrorMessage()` 文本兜底识别，并在台账记码 |
| V4 | `create_drawing_object_xld` 的多边形能否交互加减顶点 | 多边形初始 4 点，用户加点 | 初始顶点数由用户选（4/6/8/12），只能拖不能加 |
| V5 | `clutter_contrast` 是否接受 `'auto'`；`max_clutter` / `max_deformation` / `greediness` / `max_overlap` 的 HALCON 缺省值 | ParamSpec 缺省值照抄 HALCON 缺省 | 同左，缺省值以 spike 读出的数为准写进 ParamSpec 并记台账 |
| V6 | 多边形 drawing object `GetDrawingObjectParams("row"/"column")` 返回顶点数组 | 直接取 | 改用 `GetDrawingObjectIconic()` 取 XLD 再 `GetContourXld` |

## 4. 参数表

键名沿用旧键的**一个不改**（`imageFrom / refImage / modelFile / trainRequest / modelRoi / minScore / angleStart / angleExtent / maxOverlap / numLevels / contrast / greediness / subpixel / scoreMin / train`），旧方案 JSON 原样可读。新键缺省值 = 旧行为。类型只用 ABI 现有的 Bool/Int/Double/Text/Enum/Button/Roi。哨兵规则沿用 T1 Ruling 18（哨兵缺省必须落在 varMin/varMax 内，`TestParamSpecInvariants` 自动覆盖新键）。

### 4.1 基本层（默认展开）

| 键 | 类型 | 缺省 | 范围 | 说明 |
|---|---|---|---|---|
| `imageFrom` | Text | `图像源.image` | | 不变 |
| `modelRoi` | Roi rect1 | 0,0,100,100 | | 训练区（参考图坐标），不变 |
| `train` | Button | | | 保存参考图 + 递增 `trainRequest`，不变 |
| `editMask` | Button | | | 进入掩模编辑会话（§6），需要已有参考图 |
| `editClutter` | Button | | | 进入负区域编辑会话（§6） |
| `inspect` | Button | | | 模型检视（§6.4） |
| `minScore` | Double | 0.5 | 0.1–1 | 查找阈值 → `min_score`，不变 |
| `angleStart` / `angleExtent` | Double | −180 / 360 | | 不变；内部换算 `angle_end` |
| `numMatches` | Int | 1 | 1–100 | → `num_matches` |
| `sortBy` | Enum | `score` | score / row / col | 实例排序（§5.2） |
| `scoreMin` | Double（判定） | 0.7 | 0–1 | 实例 1 分数下限，不变 |
| `countMin` | Int（判定） | 1 | 0–100 | 找到个数下限；0 = 不判个数（哨兵 0 在范围内） |

### 4.2 缩放层

| 键 | 类型 | 缺省 | 范围 | 说明 |
|---|---|---|---|---|
| `scaleMode` | Enum | `none` | none / iso / aniso | none = 不缩放（旧行为）；iso → `iso_scale_min/max`；aniso → `scale_row/column_min/max` |
| `isoScaleMin` / `isoScaleMax` | Double | 0.9 / 1.1 | 0.1–10 | `lstShowWhen scaleMode=iso` |
| `scaleRowMin` / `scaleRowMax` / `scaleColMin` / `scaleColMax` | Double | 0.9 / 1.1 / 0.9 / 1.1 | 0.1–10 | `lstShowWhen scaleMode=aniso` |

约束：min ≤ max，否则 `fromSet` 报参数错（ConfigError 文案点名键）。`scale_*_step` 一律 `'auto'`。

### 4.3 高级层

| 键 | 类型 | 缺省 | 范围 | 说明 |
|---|---|---|---|---|
| `contrast` | Int | 0 | 0–255 | **保留旧键**，语义改为 `contrast_high`；0 = auto（与旧 0=auto 一致） |
| `contrastLow` | Int | 0 | 0–255 | `contrast_low`；0 = auto |
| `minContrast` | Int | 0 | 0–255 | `min_contrast`；0 = auto |
| `polarity` | Enum | `use_polarity` | use_polarity / ignore_global_polarity / ignore_local_polarity | → `metric`（旧行为固定 use_polarity） |
| `subpixel` | Enum | `least_squares_high` | none / interpolation / least_squares / least_squares_high / least_squares_very_high | 旧枚举值全部保留，缺省从 `least_squares` 提到 `high`（唯一一个缺省与旧行为不同的键，见 §10 说明） |
| `maxDeformation` | Int | 0 | 0–32 | → `max_deformation`（像素） |
| `greediness` | Double | 0.9 | 0–1 | 不变 |
| `maxOverlap` | Double | 0.5 | 0–1 | 不变 |
| `numLevels` | Int | 0 | 0–10 | 0 = auto，不变 |
| `timeoutMs` | Int | 0 | 0–60000 | 0 = 不限；→ `timeout` |
| `originRow` / `originCol` | Double | 0 / 0 | ±10000 | 原点偏移，模型坐标系（参考图方向，单位像素），→ `origin_row/column` |
| `clutterContrast` | Int | 0 | 0–255 | → `clutter_contrast`；0 = auto（V5） |
| `maxClutter` | Double | HALCON 缺省（V5） | 0–1 | → `max_clutter`；**常显**，`strTip` 注明「仅在负区域文件非空时生效」（勘误 20260908 ZJH：原写「只在 `clutterFile` 非空时显示」，但 `ParamSpec.lstShowWhen` 只能表达「依赖键 == 某枚举值」，判断不了「某 Text 键非空」——能力缺口，非实现遗漏。**tip 已于收尾微轮落到 `ShapeMatchParams.cpp` 的 `maxClutter` 一行**，本行至此与代码一致） |

### 4.4 状态键（界面只读，编辑器写）

| 键 | 类型 | 说明 |
|---|---|---|
| `refImage` | Text | 相对 recipes 的参考图路径，不变 |
| `modelFile` | Text | 显式模型文件；空 = 由 `refImage` 派生（§5.1） |
| `maskFile` | Text | 掩模区域文件，空 = 无掩模 |
| `clutterFile` | Text | 负区域文件，空 = 不用负区域（`use_clutter=false`） |
| `trainRequest` | Int | 训练计数，不变 |

## 5. 算子行为

### 5.1 资产文件（均在 `recipes/assets/<工位>/`，方案内存相对路径，读侧 `abi::resolveRecipePath`）

| 文件 | 写方 | 读方 | 内容 |
|---|---|---|---|
| `<节点>.ref.png` | 编辑器「训练」 | 算子 | 参考图（不变） |
| `<节点>.ref.gshm` | 算子 `train()` | 算子 `loadModel()` | 通用形状模型（`WriteShapeModel`）。**后缀改 `.gshm`** 以区分经典 `.shm`（§10）。stem 规则见下方说明（计划期订正：参考图叫 `<节点>.ref.png`，去一层扩展名后 stem 含 `.ref`） |
| `<节点>.mask.hobj` | 编辑器掩模会话 | 算子 `train()`、「检视」 | 掩模区域（`WriteRegion`），参考图坐标 |
| `<节点>.clutter.hobj` | 编辑器负区域会话 | 算子 `train()`、「检视」 | 负区域（`WriteRegion`），参考图坐标 |
| `<节点>.ref.contours.hobj` | 算子 `train()` | 「检视」 | 模型轮廓（第 1 层，`GetShapeModelContours(1)`，原点设定之后取，`WriteObject`），模型坐标系 |
| `<节点>.ref.model.json` | 算子 `train()` | 「检视」 | 训练摘要：`refImage / maskFile / clutterFile / roi / domainCentroidRow,Col / originRow,Col / contrastLow,High / minContrast / numLevels / trainedAt / paramDigest` |

`modelFile` 非空时，其去**最后一个**扩展名的 stem 作为上表 `.gshm/.contours.hobj/.model.json` 的公共 stem；否则 stem = `refImage` 去最后一个扩展名（`assets/<工位>/<节点>.ref.png` → `…/<节点>.ref`）。「检视」按同一规则从参数值算 stem，不硬编码文件名。

### 5.2 训练 `train()`

1. 读参考图 → 灰度。
2. `roiRegion = GenRectangle1(modelRoi)`；`maskFile` 非空则 `ReadRegion` 并校验（区域非空、包围盒落在参考图内，否则报「掩模超出参考图 / 为空」）；`domain = roiRegion.Difference(mask)`；`domain` 面积为 0 → 报「训练区被掩模全部遮住」。
3. `tmpl = ref.ReduceDomain(domain)`；`domainCentroid = domain.AreaCenter()`（这就是 HALCON 的模型原点，文档已证）。
4. `CreateGenericShapeModel`；设训练期参数：`num_levels / contrast_low / contrast_high / min_contrast / metric / angle_start / angle_end / iso 或 aniso scale 范围 / max_deformation / optimization='auto'`。
5. `clutterFile` 非空：`ReadRegion` → `SetGenericShapeModelObject(region, "clutter_region")`（训练前设置，文档：*it can be specified with regard to the template, and the transformation is estimated automatically*；同时自动置 `use_clutter=true`）；设 `clutter_contrast / max_clutter`。
6. `TrainGenericShapeModel(tmpl)`。训练后校验负区域：`contours → GenRegionContourXld → Intersection(clutter)` 面积 > 0 → 报「负区域与模型轮廓相交」（文档要求 *must not intersect with the final model contours*），模型作废。
7. 设原点：`origin_row = originRow`，`origin_column = originCol`（相对重心的偏移，文档已证）。
8. 设查找期参数（§5.3 同一函数 `applySearchParams()`）。
9. `WriteShapeModel(stem.gshm)`；写 `.contours.hobj`、`.model.json`。
10. 快照 `m_dRefRow = domainCentroidRow + originRow`，`m_dRefCol = domainCentroidCol + originCol`（参考图坐标中的原点位置，基准系用）。

### 5.3 查找 `run()`

- `applySearchParams()`：`min_score / num_matches / max_overlap / greediness / subpixel / timeout / angle_start / angle_end`（缩放范围是训练期参数，不在此处）。查找期参数变更**不重训**（沿用现有 `modelBuildInputsDiffer` 二分法；新增训练期键：`maskFile / clutterFile / scaleMode / iso*/scale* / contrastLow / minContrast / polarity / maxDeformation / clutterContrast / maxClutter / originRow / originCol`——原点虽可随时设，但与 `.model.json` 快照绑定，按训练期键处理最简单）。
- `FindGenericShapeModel(img, &nCount)`；`nCount == 0` → 业务未找到。
- 逐实例取 `row / column / angle / scale_row / scale_column / score / clutter_score / hom_mat_2d`。
- 排序：`sortBy=score` 保持 HALCON 顺序（分数降序，文档：*only the num_matches instances with the highest scores are returned*）；`row` 按行升序、行相同按列；`col` 对称。
- 输出（表 §5.5）。基准系：`base = hom_mat_2d(实例 1) ∘ Translate(−m_dRefRow, −m_dRefCol)`——`hom_mat_2d` 是模型坐标系→当前图的变换，模型坐标系原点即（偏移后的）原点、轴向与参考图一致，所以参考图坐标先平移到模型坐标系再套它。含缩放；`scale=1, angle=0` 时与旧公式 `VectorAngleToRigid` 一致（单元测试两条同时断言）。
- 超时（V3）：捕获后按业务未找到处理，`ctx.strError = "超时（timeoutMs=…）"`，状态 `Ok`。

### 5.4 加载 `loadModel()`

`ReadShapeModel(stem.gshm)` → 读 `.model.json` 取 `domainCentroid`/`origin` 还原 `m_dRefRow/Col`（`.model.json` 缺失 → 视为无模型，走重训或 ConfigError；不再像旧实现那样拿「当前 ROI 中心」冒充）→ 重设 `origin_*` → 若 `clutterFile` 非空而 `GetGenericShapeModelObject("clutter_region")` 为空区域（V1 不成立的情形）→ 有参考图则重训，否则 ConfigError「模型文件未保存负区域，请重新训练」→ `applySearchParams()`。

### 5.5 输出字段

| 字段 | 类型 | 说明 |
|---|---|---|
| `base` | HHomMat2D | 基准坐标系（实例 1），不变 |
| `row / col / angle / score` | Double | 实例 1，不变（角度：度） |
| `scaleRow / scaleCol` | Double | 实例 1 尺度（none 模式恒 1） |
| `clutterScore` | Double | 实例 1 杂波分数；未启用负区域 = NaN |
| `count` | Int | 找到个数 |
| `found` | Bool | `count ≥ 1`，不变 |
| `rows / cols / angles / scores / scaleRows / scaleCols` | QVariantList（`bMultiRow`） | 全部实例，与排序一致 |
| `ok` | Bool | `实例1.score ≥ scoreMin`（找到时）且 `count ≥ countMin`（countMin>0 时）；未找到且 countMin=0 → ok 仍为 false（保持「未找到 = 不通过」的旧契约） |
| `items` | 检查项 | 「分数」（min=scoreMin）、「个数」（min=countMin，countMin=0 时不生成） |
| `overlay` | 叠加 | 每个实例的模型轮廓（实例 1 用 Ok/Ng 色，其余 Info 色）+ 实例 1 原点十字 |

未找到：`score=0`、`count=0`、`row/col/angle=NaN`、列表为空、`ok=false`、状态 `Ok`（沿用「找不到是业务结果」）。

> 2026-09-28 ⑤a 附注：「实例 1」即「按 sortBy 排序后的第 1 个」，已写进架构 spec §5.3「多值约定」，三个匹配算子同一口径；逐实例列表（templateNames / rows / cols / angles / scores / scaleRows / scaleCols / bases（位姿六元组，P5））声明为 instance 轴（元素类型见 `FieldDesc::nElemType`），同序、要么等长要么为空。

### 5.6 错误分级（沿用 T1 三层）

| 情形 | 状态 | 文案要点 |
|---|---|---|
| 无输入图 | BadInput | 键名 |
| 无模型（从未训练 / 旧 `.shm` / 建模输入改了又无参考图） | ConfigError | 分别点名原因；旧 `.shm`：「模型文件是旧版经典模型，请点「训练」重建」 |
| 掩模/负区域文件缺失、超出参考图、为空、负区域与轮廓相交、训练区全被掩住、scale min>max | applyParams 返回 false（文案点名文件或键） | 与现有训练失败同路 |
| 未找到 / 超时 | Ok，`found=false` | `minScore` / `timeoutMs` 数值 |
| HALCON 其它异常 | Failed | 原文 |

## 6. 编辑器（路线 M1）

### 6.1 区域编辑会话（掩模与负区域共用）

复用现有 ROI 编辑基础设施（`enterRoiUi/finishRoiUi` 的冻结、锁选中、禁切工位、拉高预览），新增一层「会话」状态机 `RegionEditSession`（FlowEditController 私有）：

```
[空闲] --editMask/editClutter--> [会话中：底图=参考图]
   会话中：选形状(rect1/rect2/circle/polygon) → beginRoiEdit → 拖 → 「添加」= endRoiEdit(true) → 区域并入累计 → 叠显累计区域
            「撤销」弹出最后一笔 → 「清空」 → 「完成」= WriteRegion + setParam(maskFile|clutterFile) + 递增 trainRequest → [空闲]
            「取消」= 丢弃 → [空闲]
```

- 底图必须是**参考图**（区域坐标是参考图坐标，实时帧可能是另一张图）：`HalconView` 新增 `beginStaticImage(const HImage&) / endStaticImage()`，会话期显示参考图并忽略节流器来的新帧；参考图不存在 → 拒绝进入，提示「请先点「训练」保存参考图」。
- 每笔图形转区域：rect1 → `GenRectangle1`；rect2 → `GenRectangle2`；circle → `GenCircle`；polygon → `GenRegionPolygonFilled`。累计 = `Union2`。
- `HalconView` 新增 `setEditRegion(const HRegion&)`：半透明填充叠显累计区域（掩模用一种色、负区域另一种色），`redraw()` 里在叠加之后画。
- `PreviewStrip` 新增「区域编辑条」（形状下拉 + 添加/撤销/清空/完成/取消），只在会话期可见；现有「确定/取消」ROI 按钮在会话期隐藏。
- 「完成」写文件路径：`assets/<工位>/<节点>.mask.hobj` / `.clutter.hobj`；`setParam` 走 `m_solution.setParam`（与训练链同一通路），随后 `m_pProps->refresh()`；空区域「完成」= 删除文件并把键置空（等价「取消掩模」）。
- 会话期 ROI 提交目标三元组沿用 `m_strRoiStation/Node` 的钉住规则（终审 C3）。

### 6.2 多边形

`HalconView::beginRoiEdit("polygon", init)`：`CreateDrawingObjectXld(rows, cols)`，初始为以图像中心为中心的正方形（4 点）；`roiEdited` 的 map 带 `rows/cols` 两个 `QVariantList`。多边形只用于区域会话，不进 `Roi` 类型参数（ABI 不改）。加减顶点能力见 V4。

### 6.3 「训练」链改动

只有一处：`trainCurrentNode` 不变；新增「训练完成后若 `.model.json` 出现则提示可「检视」」不做（异步建模，编辑器不知道何时完成——保持现有弹框文案）。

### 6.4 「检视」

`inspect` 按钮：读 `.model.json` + `.contours.hobj` + 参考图 + 掩模/负区域文件，进入只读的静态图会话：叠显训练域轮廓、掩模（半透明）、负区域（半透明另一色）、模型轮廓（原点偏移后的位置）、原点十字；工具栏提示区回显「对比度 低/高/最小 = a/b/c（自动估计）· 金字塔层数 · 训练时间」。文件缺失 → 提示「尚未训练或模型为旧版，请先训练」。「关闭」退出。

## 7. 评测子系统（路线 E1）

### 7.1 入口

`quartz.exe --eval <config.json>`：`CommandLineOptions` 加 `strEvalConfig`；`main.cpp` 与 `--headless` 同款早判（`argv` 扫描），走 `QCoreApplication`，不开界面；退出码 0 = 全部用例跑完且门槛通过，2 = 跑完但有门槛未过，1 = 配置/运行错误。

### 7.2 配置（JSON）

```json
{
  "imageRoot": "E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress/examples/images",
  "outputDir": "eval_out/sm",
  "engines": ["classic", "generic"],
  "cases": [
    {
      "name": "board",
      "ref": "board/board-01.png",
      "modelRoi": [r1, c1, r2, c2],
      "params": { "minScore": 0.5, "scaleMode": "none", "subpixel": "least_squares_high" },
      "natural": ["board/board-*.png"],
      "synthetic": { "count": 60, "seed": 7, "rotDeg": [-180, 180], "scale": [1, 1], "shiftPx": [-80, 80],
                     "occlusion": [0, 0.3], "brightness": [-40, 40], "noiseSigma": [0, 8] },
      "negatives": ["pen/pen-*.png"]
    }
  ],
  "gates": { "detectRateMin": 0.99, "falsePosRateMax": 0.0, "posErr3SigmaMax": 0.3, "angleErr3SigmaMax": 0.3 }
}
```

> **计划期/执行期勘误（20260908 ZJH，终审提出）**：本样例原写 `falsePositiveMax`，与实现（`EvalConfig::parse` 解析的 `falsePosRateMax`）及 README 的说明不一致，已按真键名订正为 `falsePosRateMax`。同一字段在汇总里叫 `falsePosRate`（误检率 = 误检数 / 负样本数），键名保持这一套口径。

- `classic` 引擎：评测模块内联经典 API（`CreateShapeModel/FindShapeModel`，与升级前 `ShapeMatchTool::train/run` 等价的 30 行），是**基线**，不再依赖旧插件。
- `generic` 引擎：通过 `PluginHost + ToolRegistry` 加载真插件 DLL（与 `TestShapeMatch.cpp:22 loadShapeMatch` 同一路径），用 `ParamSet + ToolContext` 驱动，**评的是产品本身**。
- 合成用例：对参考图施加随机相似变换（`HomMat2dIdentity → Translate/Rotate/Scale → AffineTransImage`，边界常量填充）+ 遮挡矩形 + 亮度偏移 + 高斯噪声；真值 = 同一变换作用于参考原点的解析值（位置、角度、尺度）。
- 自然用例：图集全部图片，无真值，记检出率、分数分布、耗时，以及两引擎位置差（|Δrow,Δcol|、Δangle）。
- 负样本：不含目标的图集，任何 `found=true` 计误检。

### 7.3 输出

- `<outputDir>/<case>-<engine>.csv`：每图一行（`case, engine, image, kind, truthRow, truthCol, truthAngle, truthScale, row, col, angle, scaleRow, scaleCol, score, clutterScore, count, found, timeMs, errPos, errAngle, errScale, error`）。
- `<outputDir>/summary.md` + `summary.json`：每 case×engine：检出率、误检率、位置误差 mean/3σ/max、角度误差 mean/3σ/max、尺度误差、耗时 mean/P95、出错行数；末尾门槛核对表（通过/未过）。
- 门槛来源：**首次基线跑完后由用户裁定**（台账记 Ruling），spec 里的示例数只是占位；「通用引擎每项指标不劣于经典引擎」是无条件门槛。

> **执行期勘误（20260908 ZJH，SM 后续波 W2-0）**：上面三条按实现与 README 订正——
> ① CSV 列表原缺首两列 `case, engine` 与末列 `error`（`error` = 这一次 `find` 本身是否报错，0/1；实际共 **22 列**，`csvHeader()` 为准）。`error=1` 的行**不进** `timeMean`/`timeP95` 的统计（出错那一次的耗时是异常路径提前返回的时间），被剔的行数在汇总里单列一项「出错」（`summary.json` 的 `errors`）。
> ② 「通用不劣于经典」不再是**无条件**的严格比较，现行规则是：三条判据各带一个容差——检出率 `generic ≥ classic − 1/正样本数`、误检率 `generic ≤ classic + 1/负样本数`（负样本为 0 时这一条不比）、位置 3σ `generic ≤ classic × 1.05 + 0.01`（两侧都是有限数时才比）；且用例可写 `compareToClassic: false` 整条退出比较（给参数刻意不对等的用例，两条引擎照跑照出表）。前两条的「1 个样本」容差是实测定下的（裁定 W1-1，见 `docs/验收记录-SM.md` §3.6），判据实现在 `EvalReport::compareToClassic`。
> ③ `gates` 已从「全局一套」下放到**逐用例**（`cases[].gates`，写了就整段覆盖全局），并新增 `synthetic.seedRounds` 加大样本量。三者的完整语义以 README 的 `--eval` 一节为准。

### 7.4 图集

| 图集 | 张数 | 用途 |
|---|---|---|
| board | 30 | 自然 + 合成基准 |
| brake_disk | 20 | 自然（旋转对称件，考多实例 / 角度歧义） |
| crosses | 10 | 多实例 |
| metal-parts | 58 | 自然（形变、`max_deformation`） |
| pen | 30 | 缩放（iso / aniso） |
| printer_chip | 5 | 低对比 / 噪声（`min_contrast`） |
| smd | 42 | 多实例 + 负区域 |
| green-dot(s).png / rings_and_nuts.png | 3 | 负区域（`find_shape_model_clutter.hdev` 同源） |

每个 case 的 ROI 与参数取自对应 HDevelop 示例脚本（`examples/hdevelop/Matching/Shape-Based/`，19 个脚本，10 个已用通用 API），在计划阶段逐个读脚本填表。

## 8. 测试

单元测试（`src/tests/TestShapeMatch.cpp` 扩展 + 新增 `TestShapeMatchEval.cpp`），判据一律解析值，不用经验阈值当门槛：

| 用例 | 判据 |
|---|---|
| 旧方案 JSON 加载（无新键） | `fromSet` 成功，新键取缺省；`scaleMode=none`、`numMatches=1` |
| 旧 `.shm` + 有参考图 | 自动重训得到 `.gshm`；旧 `.shm` + 无参考图 → ConfigError 文案含「旧版」 |
| 掩模 | 合成图两个特征，掩模盖住其一：`GetShapeModelContours(1)` 的包围盒与掩模区域 `Intersection` 面积 = 0（精确） |
| 训练区全被掩住 | applyParams 失败，文案点名 |
| 多实例 | 合成图 3 个副本于已知位置：`count=3`，三种 `sortBy` 顺序精确，位置误差 < 0.5 px |
| 原点偏移 | 偏移 (10, 20)、旋转 θ：`row/col` 相对无偏移时恰好移动 R(θ)·(10,20)（允差 1e-3 px，解析） |
| 基准系 | 合成相似变换：`base` 把参考图任一点映到真值（允差 0.1 px）；scale=1、angle=0 时与 `VectorAngleToRigid` 逐元素相等（1e-9） |
| 缩放 | iso 1.2 / aniso (1.2, 0.8)：`scaleRow/Col` 误差 < 0.01 |
| 负区域 | 负区域内加斑点 → `found=false`；不加 → `found=true`（布尔精确）；负区域与轮廓相交 → 训练失败文案 |
| 超时 | `timeoutMs=1` 大图 → 状态 Ok、`found=false`、文案含「超时」（依赖 V3） |
| ParamSpec 不变量 | 现有 `TestParamSpecInvariants` 自动覆盖新键哨兵 |
| 评测配置 | JSON 解析、通配展开、合成真值：对已知变换验证 `truth = T(origin)`（解析） |
| 评测报告 | 给定固定 CSV 行集，summary 的 mean/3σ/检出率精确 |

界面（P2）以人工验收清单为主（`docs/验收记录-SM.md` §人工验收），自动测试只覆盖 `RegionEditSession` 的状态机（QTest 无窗口：添加/撤销/清空/完成后的累计区域面积精确）。

## 9. 分阶段

| 阶段 | 内容 | 产出 |
|---|---|---|
| **P1 算法核心** | spike（§3.2 V1–V6）→ `ShapeMatchParams` 新键 → `ShapeMatchTool` 通用 API 迁移（训练/加载/查找/基准系/多实例/原点/缩放/负区域/资产文件）→ 旧模型兼容 → 单元测试 | 插件可用；所有功能可用文件驱动（不需要界面） |
| **P2 掩模与界面** | `HalconView`（静态图、区域叠显、多边形）→ `PreviewStrip` 区域编辑条 → `FlowEditController` 会话与三按钮 → 「检视」 | 现场可操作 |
| **P3 评测与验收** | 评测模块 + `--eval` → 7 个图集配置 → 基线 vs 通用报告 → 门槛裁定 → `docs/验收记录-SM.md`、README、DEVLOG、HANDOFF | 数字说话 |

## 10. 兼容性

- **方案文件**：旧键一个不改；新键缺省 = 旧行为（`scaleMode=none`、`numMatches=1`、无掩模/负区域、原点偏移 0、`polarity=use_polarity`）。唯一行为差异：`subpixel` 缺省从 `least_squares` 提到 `least_squares_high`——旧方案里显式存了 `subpixel` 值的按存的走；没存的（用缺省）会变精度档，这是本轮目标的一部分，在验收记录点明。
- **模型文件**：新后缀 `.gshm`，旧 `.shm` 不再读取（经典模型能否被通用查找复用未核实，且不需要核实——重训一次即可）。首次加载旧方案时 `loadModel` 找不到 `.gshm` → 有参考图自动重训，与今天「首次没有 .shm」的路径完全相同。
- **ABI**：不变（`kAbiVersion` 不动）。`ParamSpec` 类型不扩，掩模走文件。
- **位置数值**：通用引擎与经典引擎的亚像素结果会有微小差异（同一图上 0.0x px 量级），评测报告 §7 给出实测差。

## 11. 风险

| 风险 | 缓解 |
|---|---|
| V1 不成立（读回丢负区域） | §5.4 兜底 + 重训 |
| 通用训练（尤其 aniso 缩放）耗时 | 训练只在 applyParams（工位线程）做一次；`timeoutMs` 保护查找 |
| 多边形不能加点（V4） | 顶点数下拉 |
| 区域会话与 ROI 编辑共用 `HalconView` 单 drawing object | 会话每次只挂一个图形，「添加」后立即收回，不并存 |
| 评测门槛主观 | 门槛由基线结果裁定并记台账，「不劣于经典」无条件 |
