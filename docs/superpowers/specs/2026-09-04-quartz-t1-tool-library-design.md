# Quartz T1 设计：检测工具库补齐（斑点、浓淡、几何、读码、OCR）

> 2026-09-04 ZJH。上游：`2026-09-02-quartz-architecture-design.md`（§7.2 算子插件、§14 切片表）、
> `2026-09-03-quartz-s1-tools-playback-runscreen-design.md`（S1 五算子的成例与口径）。
> 动机：基恩士 VS 系列视觉软件对标（见 §1）。
> 与 S2-a 相机链路**并行**执行，两条线零文件重叠。

---

## 1. 来源与动机

2026-09-04 抓取基恩士中国 B 站账号（mid=3546585923324529）全部 152 条投稿并聚类：

| 簇 | 条数 |
|---|---|
| VS 基础工具设置【23】-【37】 | 15 |
| VS AI 相机软件操作【1】-【12】 | 11 |
| VS 工具入门【17】-【22】 | 7 |
| VS 使用进阶【9】-【15】 | 7 |
| VS Creator 软件操作【1】-【6】 | 6 |
| VS 相机连接【7】【8】 | 2 |
| 视觉培训课程（CV-X 通用） | 8 |
| PLC KV-8000 | 14 |
| 读码器 SR-X / SR-5000 / HR-X / BTA500 | 15 |
| 3D 视觉 LJ-S8000 / LJX / XT / RB | 20 |
| 测量与显微 IM / LMX / XM / WM / TMX / CL / VHX | 20 |
| 宣传与客户之声 | 17 |

**48 条（约三分之一）在讲同一件事：VS 视觉软件本身怎么用**，且重点不在算法而在「工具库、调参闭环、换型、统计」四件工程化的事。

对标后拆出四个子项，本文档只覆盖 **T1**：

| 子项 | 内容 | 状态 |
|---|---|---|
| **T1 工具库补齐** | 斑点、浓淡、拟合直线、几何运算、一维码、二维码、OCR | **本文档** |
| T2 调参闭环 | NG 图回灌重跑与新旧参数对比、检测口径统计与成品率、共享 ROI 与预处理 | 待办 |
| T3 产线运维 | 子任务/换型切换、通信改参数、故障自动追溯、只读 Web 看板 | 与既有 S3/S4 重叠，并入 |
| T4 AI 闭环 | 数据集管理、自动图像选择器、追加学习 | 与既有 S6 重叠，并入 |

### 1.1 对标缺口

Quartz 现有算子只有 **5 个**（图像源、形状匹配、卡尺、找圆、判定）；`05像素转物理`、`07PLC读`、`08PLC写`、`09存图` 是空占位目录，未进父 `CMakeLists.txt`。

| 基恩士 VS 工具 | Quartz 现状 | T1 处置 |
|---|---|---|
| 位置补正 | **已有**：`ToolContext::hoBase` 基准系，形状匹配写 `frameMat`，`FlowEngine.cpp:74` 注入下游 | 不做，已是 ABI 内建机制 |
| 图形搜索 / 轮廓搜索 ST3 | 已有（形状匹配） | 不做 |
| 斑点工具 / 面积工具 | 无 | **做**，面积并入斑点做成输出字段，不单开 DLL |
| 浓淡检测 | 无 | **做** |
| 几何测量 | 部分（找圆已是 metrology 圆拟合；卡尺只给边缘对宽度）。缺**直线拟合**与**元素间的关系量** | **做**，拆成拟合直线 + 几何运算；圆不重做 |
| 一维码 / 二维码 / OCR | 无 | **做** |
| 瑕疵工具 / 差异过滤 | 无 | 不在 T1（需模板训练与落盘，见 §11） |
| 彩色检测 | 无 | 不在 T1（无彩色片源，见 §11） |
| 图像校正 | 无 | 不在 T1（依赖 S5 标定，见 §11） |

---

## 2. 用户决策（2026-09-04 当面确认）

| # | 问题 | 决策 | 对设计的约束 |
|---|---|---|---|
| D-T1-1 | 先深挖哪个子项 | **T1 工具库补齐** | T2/T3/T4 只留路线图，本文档不展开 |
| D-T1-2 | T1 覆盖范围 | **批 A + 批 B** | 斑点、浓淡、几何、一维码、二维码、OCR；瑕疵/彩色/图像校正出局 |
| D-T1-3 | 与 S2-a 怎么排 | **并行，现在就开** | 禁止改 ABI；测试计数不得断言全局总数（§9） |
| D-T1-4 | 几何测量怎么切 | **拆成拟合 + 运算两层，共 7 个 DLL** | 每工具职责单一，组合交给 DAG；圆已由找圆覆盖，拟合层只补直线（§5.3） |

---

## 3. 参数系统约束与它推出的设计结论

读 `src/01视觉内核/abi/ParamSpec.h` 得到三条硬约束，它们决定了工具形状：

1. **`ParamSpec` 没有数组/可重复参数**。`ParamType` 只有 `Bool/Int/Double/Text/Enum/Button/Roi`，一个 key 一个值。
   → HALCON `HMetrologyModel` 最擅长的「一个模型内配 N 个量测对象」在当前 ABI 下**表达不出来**。
   → **结论：一工具一 ROI 一几何元素**。多元素靠 DAG 里串多个节点，不靠一个工具内的对象列表。
   → 反过来说，若要支持多对象就必须扩 ABI；那会让全项目重编、插件指纹全变，与 D-T1-3 的并行前提冲突。**T1 不扩 ABI**。

2. **`Roi` 的形状由 `ParamSpec::lstEnumText[0]` 静态声明**（`rect1` / `rect2` / `circle`），一个 ROI 参数只能是一种形状。
   → 需要多形状的工具（斑点、浓淡）**声明多个 ROI 参数**，用 `strDependKey` + `lstShowWhen` 按 `shape` 枚举切换显示。界面只渲染当前生效的那个。

3. **`ResultTable` 是扁平 `节点.字段` 键值表**，`scalar(keyOf(节点, 字段))` 可读任意上游节点的输出。
   → 「几何运算」可以独立成节点，读上游几何元素，不必把派生量塞进拟合工具里。

---

## 4. 七个工具的共同不变量

沿用 S1 已验收算子（尤其卡尺终审 I2）的成例。每个工具都必须：

1. **ROI 定义在参考图坐标**，`run()` 里经 `ctx.hoBase.AffineTransPoint2d` 变换中心、方向角加 `rotationOf(ctx.hoBase)`。
   → 白拿位置补正：上游形状匹配一动，所有下游 ROI 跟着动。
2. **出图预检**。ROI 变换后飞出图像是**正常业务情形**（零件缺失、来料偏位、定位到别处），按业务 NG 走：数值 NaN、`ok=false`、状态仍是 `ToolStatus::Ok`，并**照常画出 ROI 框**让现场看见框飞哪去了。
   不得让它撞进 HALCON 异常被记成 `Failed`——那样现场看到的是英文错误码，运行画面会画成故障色而不是 NG 色，`notOk` 统计也串味。
   判据只有一条：**中心是否出图**（Ruling 7——原稿写的「两条比较」在实现里是死代码：矩形与圆都必然包含自身中心，中心检查放行后四角包围盒与图像必有交集，第二条比较恒假，不必再算）。
3. **所有 HALCON 调用包 `try/catch (HalconCpp::HException&)`**，转 `ToolStatus::Failed` 并填 `ctx.strError`。异常穿出 `run()` 在工作线程里等于 terminate 整个进程。
4. **进 `run()` 先把全部输出置默认**（数值 NaN、`ok=false`、列表空），再走逻辑。任何提前 return 的分支下结果表都是完整的。
5. **输出必含** `abi::kFieldOk`、`abi::kFieldItems`（检查项）、`abi::kFieldOverlay`（叠加）。
6. `Plugin.cpp` 的插件名取 CMake 下发的 `QUARTZ_PLUGIN_NAME` 宏，不手写字面量；`registerTool` 的返回值不得丢弃，失败时 `qWarning` 自报原因。

---

## 5. 逐工具规格

### 5.1 斑点 `quartz_tool_blob`（`src/06检测工具/10斑点/`）

- **ROI**：`shape` 枚举 `矩形/旋转矩形/圆`，对应 `roiRect1` / `roiRect2` / `roiCircle` 三个 ROI 参数按 `shape` 切换显示。
- **HALCON**：`gen_rectangle1|gen_rectangle2|gen_circle` 生成 ROI 区域 → `HImage::ReduceDomain` → `Threshold(min,max)` → `Connection()` → `SelectShape("area", "and", minArea, maxArea)` → `AreaCenter()`。
- **参数**：灰度下限、灰度上限、单斑面积下限、单斑面积上限、个数下限、个数上限、总面积下限、总面积上限（Ruling 3：不设独立的「极性」枚举——`Threshold(grayMin,grayMax)` 的区间本身已经能表达暗斑/亮斑，多一个极性参数是重复的自由度）。
- **输出**：`count` 个数、`areaSum` 总面积、`areaMax` 最大斑面积、`row`/`col` 最大斑重心。
- **判定**：`count`、`areaSum` 两项 `CheckItem::inRange`，AND 成 `ok`。
- **叠加**：ROI 框 + 每个入选斑的轮廓（Ok/Ng 配色）。斑数上限做保护，避免一帧画上万条轮廓拖垮显示。

### 5.2 浓淡检测 `quartz_tool_gray`（`src/06检测工具/11浓淡检测/`）

- **ROI**：同斑点，三形状可选。
- **HALCON**：`ReduceDomain` → `Intensity()` 得均值与标准差；`MinMaxGray(percent)` 得极值。
- **参数**：统计量枚举（均值/标准差/最小/最大/极差）、`percent`（min_max_gray 的百分位，抗单像素噪声）、上下限。
- **输出**：`mean`、`deviation`、`min`、`max`、`range`、`value`（= 所选统计量，供判定与下游统一取用）。
- **判定**：`value` 一项 `inRange`。

### 5.3 拟合直线 `quartz_tool_fitline`（`src/06检测工具/12拟合直线/`）

**为什么只做直线，不做圆**：读 `04找圆/FindCircleTool.cpp` 发现**找圆已经是 metrology 圆拟合**——它调 `AddMetrologyObjectCircleMeasure`，参数就是 `num_measures`/`transition`/`min_score`，输出 `row`/`col`/`radius`/`diameter`。再做一个能拟合圆的工具是纯粹的重复。真正的空洞只有**直线**：没有它就没法量角度、没法量点到边的距离。故本工具专做直线，ROI 只有一种形状，不需要 §3 的多 ROI 切换。

- **ROI**：`lineRoi`，形状 `rect2`（旋转矩形；长轴 `len1` 即沿边扫描方向，短轴 `len2` 是每个测量点的半宽）。
- **HALCON**：`HMetrologyModel`，**模型缓存在算子成员里**，完全照抄 `FindCircleTool` 已验收的写法：
  首次或图幅变化时 `CreateMetrologyModel` + `SetMetrologyModelImageSize(w,h)`；否则 `ClearMetrologyObject("all")`。
  每轮 `AddMetrologyObjectLineMeasure(row1,col1,row2,col2, len1,len2, sigma, threshold, htNames, htValues)` →
  `ApplyMetrologyModel(img)` → `GetMetrologyObjectResult(nIndex,"all","result_type","all_param")` 取 `row1 col1 row2 col2`。
  `catch` 里把 `m_bModelReady` 置 false（模型状态不明就重建），同找圆。
  用 metrology 而不是「多卡尺 + `fit_line_contour_xld`」是因为它自带测量点分布与离群点剔除（`min_score`），不必自己实现 RANSAC。
- **参数**：`lineRoi`、`measureWidth`（半宽；实现里的参数键是 `measureWidth` 不是 `measureLength2`——见 `FitLineParams.cpp`）、`numMeasures`、`threshold`、`transition`、`minScore`、`angleRef`/`angleTol`（度，判定用；**参考角 ± 容差**而非上下限——角度是循环量，线性区间套在 ±90° 环绕点上会把 90.3° 折成 −89.7° 而判 NG，见 Ruling 16）。
  参数键名与找圆逐一对齐（`numMeasures`/`threshold`/`transition`/`minScore`），现场从找圆切到拟合直线不用重新学。
- **输出**：`row1` `col1` `row2` `col2`（拟合线段两端点）、`phi`（度，`atan2` 归一到 [-90, 90]）、`length`。
- **判定**：`|phi − angleRef|` 取模 180° 再折到 [0, 90] 的角差 ≤ `angleTol`。`angleTol` 的 `varMax` 必须等于哨兵 1e9（Ruling 18：否则 FlowEngine 两级 validate 会把哨兵钳掉）。拟合失败时 `phi` 是 NaN，角差也是 NaN，比较为 false，自然判不合格。
- **叠加**：拟合线段（Polyline，Ok/Ng 配色）+ 量测点折线（Polyline，Info 色），照找圆 `GetMetrologyObjectMeasures` 的写法。

### 5.4 几何运算 `quartz_tool_geocalc`（`src/06检测工具/13几何运算/`）

- **ROI**：无。这是纯计算节点。
- **参数**：`nodeA`（上游节点名，Text）、`kindA`（枚举 点/线/圆）、`nodeB`、`kindB`、`measure`（枚举 距离/夹角/交点/垂距/同心度）、上下限。
- **读法**：按 `kind` 去 `ResultTable` 取约定字段，见 §6。
- **输出**：`value`（所选度量）、`row`/`col`（`measure=交点` 时有效，否则 NaN）。
- **判定**：`value` 一项 `inRange`。
- **错误路径（三档）**：上游键**缺失** → `ctx.strError` 写明缺哪个键，返回 `ToolStatus::BadInput`（接线错误，不是运行故障）；上游键存在但值为 **NaN**（上游本轮拟合失败）→ 状态 `Ok`、`value=NaN`、`ok=false`——业务 NG 顺着传下来，**不升级成 BadInput，也不为 NaN 写特判分支**，让它在算术里自然传播、`inRange` 对 NaN 返回 false 即是正确结果。
  几何上无解的组合（两平行线求交点、点到点求夹角）→ `value=NaN`、`ok=false`、状态 `Ok`，按业务 NG 走。
- **叠加**：参与运算的两个元素 + 度量本身（距离画线段、夹角画弧、交点画十字）。

### 5.5 一维码 `quartz_tool_barcode`（`src/06检测工具/14一维码/`）

- **ROI**：`roiRect1`。
- **HALCON**：`HBarCode`。`CreateBarCodeModel` → `FindBarCode(img, &codeType, ...)` 得符号区域与解码字符串。
- **参数**：码制单选枚举（`auto` / Code 128 / Code 39 / EAN-13 / EAN-8 / UPC-A / ITF / Codabar…——单个 `Enum` 参数选一种，不是多选勾选框；`FindBarCode` 本身一次调用只接受一个码制字符串，实现与文档原稿的「多选」不符）、期望个数下限与上限、`element_size_min`、超时毫秒、比对文本（可选，非空时要求解码结果与之相等）。
- **输出**：`text`（第一个码文）、`texts`（全部码文，`QVariantList`）、`codeType`、`count`。
- **判定**：`count` 在期望区间；若填了比对文本则再加一项相等判定。
- **超时**：`set_bar_code_param(handle, 'timeout', ms)`，超时按业务 NG（读不到码是正常的 NG，不是设备故障）。

### 5.6 二维码 `quartz_tool_datacode`（`src/06检测工具/15二维码/`）

- **ROI**：`roiRect1`。
- **HALCON**：`HDataCode2D`。`CreateDataCode2dModel(类型)` → `FindDataCode2d(img, ...)`。
- **参数**：类型枚举（Data Matrix ECC 200 / QR Code / Micro QR Code / PDF417 / Aztec Code）、默认参数档（`standard_recognition` / `enhanced_recognition` / `maximum_recognition`，以速度换识别率）、期望个数下限与上限、超时毫秒、比对文本。
- **输出**：同一维码：`text`、`texts`、`codeType`、`count`。
- **判定**：同一维码。

### 5.7 OCR `quartz_tool_ocr`（`src/06检测工具/16OCR/`）

- **ROI**：`roiRect1`。
- **字符分割**：`ReduceDomain` → `Threshold`（极性可选）→ `ClosingRectangle1(closeWidth,closeHeight)`（点阵/喷码字体把离散点粘合成字符，默认 1×1 惰性，Ruling 33）→ `Connection` → `SelectShape` 按**宽高**（`width`/`height`，不含面积）滤除噪点 → `SortRegion("character", "true", "row")` 排成阅读顺序。
- **识别**：按字体文件扩展名分派——
  - `.omc` → `HOCRMlp::ReadOcrClassMlp` + `DoOcrMultiClassMlp`
  - `.occ` → `HOCRCnn::ReadOcrClassCnn` + `DoOcrMultiClassCnn`（`Universal_*` 系列是 CNN 字体，工业场景通用性最好）
  两条分支只差类与算子名，字体名由参数给出，HALCON 自己在安装目录下找文件，不需要工具拼绝对路径。
- **参数**：字体枚举、极性、字符宽高的上下限（分割用，只有宽高，没有面积——`SelectShape` 的筛选特征就是 `width`/`height`）、闭运算核宽 `closeWidth`/高 `closeHeight`（默认 1 惰性，点阵字体设 5~9，Ruling 33）、忽略拒识段 `ignoreReject`（默认 true，Ruling 32）、期望字符数下限 `charCountMin`（默认 **1**，没识别到任何字符判 NG，与一维码/二维码一致，Ruling 37；可选文字场景手动设 0）与上限 `charCountMax`、比对文本（可选）、置信度下限 `confidenceMin`（默认 **0.3**，Minor 6：HALCON 自带点阵图两种字体实测最低置信度 0.437748/0.316585，默认 0.5 现场首次配置点阵字体必撞 NG）。
- **可用字体**（`$HALCONROOT/ocr/`，实测 26.05 装机自带）：Document、DotPrint、Industrial、OCRA、OCRB、Pharma、SEMI、HandWritten（`.omc`）；Universal（`.occ`）。各带 `_0-9`、`_0-9A-Z`、`_A-Z+`、`_Rej`/`_NoRej` 变体。
- **输出**：`text`、`confidence`（全字符最小置信度）、`charCount`、`rejectCount`。默认剔除 reject 占位符 `chr(26)`（分类器语义为「分割出但不是字符」），否则点阵码的期望文本永远比不上识别串。
- **判定**：`charCount` 等于期望数、`confidence` 过下限；若填了比对文本再加相等判定。
- **不做 Deep OCR**：`HDlModelOcr` 与 `pretrained_deep_ocr_detection/recognition.hdl` 装机就有，但它要 DL 运行时、首次加载慢、CPU 推理每帧几十到上百毫秒。T1 的前提是与 S6 完全解耦（D-T1-3），所以 v1 只做经典 OCR。等 S6 的 DL 引擎落地后，本工具加一个 `engine` 参数即可平滑升级，届时旧方案因参数有默认值而向后兼容。**现在加这个开关属于 YAGNI**。

---

## 6. 几何运算的上游接线约定

不改任何已验收算子。几何运算按 `kind` 读**约定字段名**，而现有工具恰好已经符合这套命名。

**键的分隔符是点号**：`ResultTable::keyOf(节点, 字段)` 产出 `节点.字段`（实测 `TestFindCircle.cpp:43` 用的是 `table.scalar("找圆.diameter")`），不是斜杠。

| `kind` | 读的字段 | 现成可接的上游 |
|---|---|---|
| 点 | `<节点>.row`、`<节点>.col` | 形状匹配（位姿点）、找圆（圆心） |
| 圆 | `<节点>.row`、`<节点>.col`、`<节点>.radius` | **找圆（直接可用）** |
| 线 | `<节点>.row1`、`<节点>.col1`、`<节点>.row2`、`<节点>.col2` | 拟合直线 |

所以「找圆 + 拟合直线 → 圆心到直线的距离」不需要写任何胶水代码，也不需要动 S1 已验收的找圆。

**度量定义**（避免实现时各写各的）：

| `measure` | A / B 类型要求 | 定义 |
|---|---|---|
| 距离 | 点-点 / 点-线 / 点-圆 / 线-线(平行) / 圆-圆 / 圆-线 | 点点为欧氏距离；点线为垂距；点圆为 dist(点,心) − r（带符号，负值 = 点在圆内）；圆圆为 dist(心,心) − r1 − r2（**带符号，不取绝对值**：负值 = 两圆重叠；取 abs 会把重叠 −5 显示成间隙 +5，查最小间隙时假合格）；**圆-线**为 \|垂距(心,线)\| − r（可为负，表示线穿过圆——原度量表漏列这一条，孔到边距离是产线常见量，已补上；点视为半径 0 的圆，点-线与圆-线实现上是同一条公式） |
| 夹角 | 线-线 | 两方向向量夹角，归一到 [0°, 90°] |
| 交点 | 线-线 | 无穷直线交点，写进 `row`/`col`。**这是点度量，没有测量标量**：`value` = **交点个数**（求到 = 1.0，平行或上游 NaN = NaN），`ok` = 是否求到交点，`valueMin`/`valueMax` 对本度量不参与判定（两参数 `strTip` 注明），`CheckItem` 名「交点个数」。成功时 `value` 不能是 NaN：`CheckItemPanel.cpp` 有条有意的防御规则 `bRowFail = !bOk || isnan(value)`（NaN 永不显示绿，防上游漏判），恒 NaN 会让成功的交点在面板上标红；1.0 既满足该不变量又不像 0.000 那样被误读成零值测量。平行判据写成 fail-closed 的 `!(\|叉积\| >= 1e-9)`，让 NaN 落进「无解」分支而不需要 isnan 特判 |
| 垂距 | **点/圆-线**（Ruling 40：原稿只写「点-线」，已扩到圆） | 同「点-线距离」，但带符号（点在线的哪一侧）；A 为圆时按**到圆周的带符号距离**：先求圆心到线的带符号垂距 d，再沿 d 的符号方向（离圆心更远的那一侧）退半径 r，`value = d − sign(d)·r`；d==0（圆心正好在线上）按 +1 处理退出 −r，与 distance 度量「圆-线」的 \|d\|−r 是同一套「负值=线穿透圆」约定，只是这里保留符号不取 abs。A 为点时 r=0，公式天然退化成原来的写法 |
| 同心度 | 圆-圆 / 点-圆 | 两心距离 |

不满足类型要求的组合 → `BadInput` 并在 `strError` 写明「度量 X 要求 A 为 线、B 为 线，实得 点/圆」。

---

## 7. CMake 与产物

- 七个子目录，编号接在既有 `09存图` 之后：`10斑点`、`11浓淡检测`、`12拟合直线`、`13几何运算`、`14一维码`、`15二维码`、`16OCR`。
- 每个目录一个 `CMakeLists.txt`，一行 `quartz_add_tool_plugin(quartz_tool_<名> SOURCES ...)`。
- 父 `src/06检测工具/CMakeLists.txt` 逐个加 `add_subdirectory`。**这是七个任务唯一共享的文件**，故 T1 内部串行执行（§10）。
- 产物落 `build/<配置>/plugins/tools/quartz_tool_<名>.dll`，主程序启动扫描加载，重启 `quartz.exe` 即生效。
- 三个编译宏照旧全带：`HC_LARGE_IMAGES`、`NOMINMAX`、`WIN32_LEAN_AND_MEAN`。

---

## 8. 方案示例

T1 收尾时在 `recipes/` 加一份 `t1_demo.json`，把七个工具串成一条链跑通：

```
图像源 → 形状匹配（出基准系）
        ├→ 斑点         （验证 ROI 跟随基准系）
        ├→ 浓淡检测
        ├→ 拟合直线     ─┐
        ├→ 找圆         ─┴→ 几何运算（圆心到线的距离）
        ├→ 一维码
        ├→ 二维码
        └→ OCR
                          → 判定
```

用 HALCON 示例图或合成图作片源，不依赖真相机——这是 T1 能与 S2-a 并行的另一半原因。

---

## 9. 测试策略

### 9.1 并行带来的计数冲突与解法

现有用例总数是**移动靶**：S2-a 正在把它从 146 往上推（T5 修复轮把目标改到 146，T6 目标 150）。若 T1 的任务也断言全局 `RESULT total=N passed=N`，两条线必然互相判错——A 线加了两条用例，B 线的任务就会因为「总数不是我预期的那个」而误判失败。

**解法**：

1. T1 每个任务**只断言自己文件的用例数**，用源文件过滤器跑：
   `scripts\run_tests.ps1 -SourceFilter "*TestBlob*"` → 断言该文件的 `total=` 与 `failed=0`。
   文件名全 ASCII，不受中文用例名与 ANSI 代码页冲突的影响（README §③ 已记此坑）。
2. 每个任务**额外跑一次全量**，但只断言 `failed=0`，**不断言 total**——保证没把别人的用例跑挂，同时不与 S2-a 的计数抢跑。
3. 全局总数**只在 T1 收尾时对账一次**，届时以 S2-a 的实际落点为准写进验收记录。

### 9.2 每个工具的用例

各 4–6 条，落 `src/tests/Test<工具>.cpp`：

| # | 用例 | 目的 |
|---|---|---|
| 1 | 合成图正常路径 | 出正确数值、`ok=true`、状态 `Ok` |
| 2 | `hoBase` 非单位阵 | ROI 确实跟着基准系走（照卡尺 `TestCaliper.cpp:63` 的写法） |
| 3 | ROI 出图 | `value=NaN`、`ok=false`、状态仍 `Ok`、叠加照画 —— §4 不变量 2 |
| 4 | 判定边界 | 恰好落在上下限上时的取舍与 `CheckItem::inRange` 一致 |
| 5 | 无输入图 | `BadInput` 且 `strError` 指名缺哪个键 |
| 6 | 工具专属 | 斑点：个数为零；读码：读不到码；OCR：置信度不过线；几何运算：类型不匹配、平行线求交点 |

预计 +30~40 条。

---

## 10. 执行纪律

- **T1 内部串行**，逐任务派实施代理 → `git diff <BASE>..<HEAD> > review-<BASE>..<HEAD>.diff` 打包 → 派评审代理 → 裁定 → 台账记 `complete`，与 S2-a 同一套流程（`scripts/` 下只有 `run_tests.ps1`，打包是现场 `git diff`，无专用脚本）。串行的硬理由是七个任务都要改父 `CMakeLists.txt`，并行必撞同一文件。
- **T1 与 S2-a 之间并行**：T1 只碰 `src/06检测工具/`、`src/tests/Test*.cpp`、`recipes/`；S2-a 只碰 `src/03相机/`、`src/01视觉内核/`、`src/10应用/`。零重叠。
- **`git add` 只列本任务的具体路径**，禁止 `git add -A` / `git add .` / `git add <目录>/`（CLAUDE.md 陷阱 12：并行代理会把对方未提交的改动一并 swept up，commit 归属错位）。提交前用 `git diff --staged --stat` 复核 staged 文件是否等于预期文件。
- **T1 台账**另开 `.superpowers/sdd/2026-09-04-quartz-t1-tool-library/progress.md`，与 S2-a 台账互不干扰。
- 一次性验证脚本一律放 `.tmp_test/`，任务结束删除。

---

## 11. 明确不在 T1

| 项 | 为什么不做 | 归属 |
|---|---|---|
| 瑕疵工具 / 差异过滤 | `HVariationModel` 需要模板训练与落盘，会碰 S1-b 的训练链，风险高于前七个 | T1 之后单独立项 |
| 彩色检测 | `Frame` 持 `HImage`，ABI 层不拦彩色，但现场相机 MV-CU120-10GM 是 Mono8，**没有彩色片源可验证** | 等彩色相机 |
| 图像校正 | 畸变/透视矫正依赖标定数据 | S5 标定页 |
| 面积工具 | 面积是斑点的输出字段，单开一个 DLL 无增量价值 | 并入斑点 |
| 多对象量测模型 | `ParamSpec` 无数组参数，要做就得扩 ABI，与并行前提冲突（§3） | 待 ABI 演进 |
| Deep OCR | 要 DL 运行时，会把 T1 与 S6 耦上 | S6 之后给 OCR 工具加 `engine` 参数 |
| 属性表对新参数类型的适配 | 七个工具只用既有 `ParamType`，界面无需改动 | 不涉及 |

---

## 12. 风险

| # | 风险 | 影响 | 对策 |
|---|---|---|---|
| R1 | 两条线并行改 `src/tests/` 下不同文件，但 `CMakeLists.txt` 的测试源列表是共享的 | 编译冲突 | 测试源在 `src/tests/CMakeLists.txt` 显式列举——T1 每个任务只追加自己那一行，提交前复核 staged |
| R2 | 拟合直线若不缓存 `HMetrologyModel`，每帧重建拖慢节拍 | 节拍下降 | 已消解：照抄找圆已验收的缓存写法（按图幅重建 + 每轮 `ClearMetrologyObject("all")`），不自创方案 |
| R3 | 经典 OCR 的字符分割对低对比/点阵字符不稳 | 现场识别率不达标 | v1 把分割参数全部暴露到属性表；真正的解法是 S6 的 Deep OCR，本文档已留升级路径 |
| R4 | 读码超时参数与工位节拍冲突 | 工位超时被判 `Failed` 而非 NG | 超时默认值取得远小于工位超时；用例覆盖「读不到码 → 业务 NG」 |
| R5 | 斑点在噪声图上产生上万个区域 | 叠加拖垮显示、结果表膨胀 | `SelectShape` 面积下限有非零默认值；叠加轮廓数设上限并在超限时只画包围盒 |
| R6 | S2-a 若中途改了 `ToolContext` 或 `ResultTable` | T1 七个工具全部要改 | S2-a 的 Task 5–8 均不涉及 abi 目录；开工前与收尾时各核一次 `git log -- src/01视觉内核/abi/` |

---

## 13. 任务划分

七个任务，逐个串行，每个都是「实施 → 打包 → 评审 → 裁定 → 记台账」：

| # | 任务 | 依赖 |
|---|---|---|
| 1 | 斑点 `quartz_tool_blob` | 无。同时立起三形状 ROI 切换的写法，任务 2 复用 |
| 2 | 浓淡检测 `quartz_tool_gray` | 复用任务 1 的 ROI 切换 |
| 3 | 拟合直线 `quartz_tool_fitline` | 无（照抄找圆的 metrology 缓存写法） |
| 4 | 几何运算 `quartz_tool_geocalc` | 任务 3（用它的直线输出做用例） |
| 5 | 一维码 `quartz_tool_barcode` | 无 |
| 6 | 二维码 `quartz_tool_datacode` | 复用任务 5 的码文输出与判定写法 |
| 7 | OCR `quartz_tool_ocr` | 无 |
| 收尾 | `recipes/t1_demo.json`、README 目录表与算子清单回填、全量对账、验收记录 `docs/验收记录-T1.md` | 1–7 |

任务 1 刻意排第一：它要立起「三形状 ROI 按 `shape` 切换显示」这个后续两个工具都要复用的写法，第一个任务的评审结论会成为后六个的成例。
