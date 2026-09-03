# Quartz S1 设计：五个算子 DLL、文件夹回放、运行画面与属性表热更新

> 日期：2026-09-03
> 上位文档：`docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`（§5.2、§5.3、§5.7、§7.1、§14 S1 行）
> 前置状态：S0-b3 完成（abi v2、Flow/FlowEngine、Station/StationRunner、Solution 与热更新、无头跑方案、运行画面工位列表；99 项测试全绿）
> 输入：`docs/验收记录-S0b3.md` 的「S1 计划输入」与「遗留 Minor」

## 0. 一句话

让 Quartz 第一次能检测一个真实零件：SimCamera 回放 HALCON 自带的 `brake_disk` 图，五个算子 DLL 串成「图像源 → 形状匹配 → 找圆 → 卡尺 → 判定」，运行画面能看图、看叠加、看检查项、改参数立刻生效、画 ROI 训练模型；只重编卡尺 DLL 重启即生效。

## 1. 本次设计里用户定下的决策

| # | 问题 | 决定 |
|---|---|---|
| 1 | 验收图 | 混合：合成图先跑通，再用 HALCON 自带的 `examples/images/brake_disk/`（11 张 `brake_disk_bike_*`（640×512；同目录另有 9 张 `brake_disk_part_*` 1280×1024 属另一零件，回放时按图幅跳过），循环产出 20 条记录） |
| 2 | 判据放哪 | 两处都有：限值在各测量算子的「判定」层参数里；判定算子另带跨节点规则 |
| 3 | 判定规则形态 | 固定 4 槽，每槽「左字段、右字段、运算（差/比）、下限、上限、显示名」；现场不写表达式 |
| 4 | 形状模型来源 | S1 就做在图 ROI 编辑器 + 「训练」按钮 |
| 5 | 运行画面布局 | B2：左侧窄图标栏切工位/节点，图像为主，属性表悬浮抽屉，底部可折叠检查项面板 |
| 6 | 图像与图元到界面的通路 | 记录持帧（`FramePtr`）+ 显示包（图元/检查项）经 `shared_ptr` 传递；界面用 HALCON `HWindow` 直接显示帧，不转 QImage。同机基准（Release，200 帧中位数）：640×512 一次拷贝+QGraphicsView 0.93 ms vs HWindow 1.6 ms；5 MP 2.5 ms vs 1.3 ms；用户选 HWindow |

## 2. 结果表键名表与检查项模型

abi 保持 v2：全部约定用现有 `ResultTable` 的标量表（`QVariantList`，元素可为 `QVariantMap`）、坐标系表与图像表表达；只新增两个 header-only 结构，不改任何导出符号与结构布局。

### 2.1 所有算子共用的键

| 键 | 类型 | 含义 |
|---|---|---|
| `节点.ok` | bool ×1 | 本节点判定结果；`status != Ok` 时恒 false |
| `节点.items` | `QVariantMap` 列表 | 检查项，每项 `{name, source, value, min, max, unit, ok}`；`min/max` 取 `±1e9` 视为不限 |
| `节点.overlay` | `QVariantMap` 列表 | 叠加图元，见 2.3；坐标为原图像素坐标 |
| `节点.base` | `HHomMat2D` | 基准坐标系（S0-b3 已定：引擎把第一个前驱的 `base` 装进 `ToolContext::hoBase`） |

### 2.2 `abi/CheckItem.h`（header-only）

```cpp
struct CheckItem {
    QString strNode;      // 打包时填，算子留空
    QString strName;      // 显示名，如「直径」
    QString strSource;    // 节点.字段，如「找圆.diameter」
    double  dValue = 0, dMin = -1e9, dMax = 1e9;
    QString strUnit;
    bool    bOk = false;
    QVariantMap toVariant() const;                 // 键名固定：name source value min max unit ok
    static CheckItem fromVariant(const QVariantMap& m);
    static bool unlimited(double d) { return d <= -1e9 || d >= 1e9; }
};
```

### 2.3 `abi/Overlay.h`（header-only）

```cpp
enum class OverlayKind { Polyline, Circle, Rect, Text };
enum class OverlayColor { Ok, Ng, Info };          // 界面定色：绿 / 红 / 青
struct OverlayItem {
    QString      strNode;                          // 打包时填
    OverlayKind  kind = OverlayKind::Polyline;
    OverlayColor color = OverlayColor::Info;
    QVector<QPointF> pts;                          // Polyline：(col,row) 序列；Rect：四角；Text：锚点
    double dRow = 0, dCol = 0, dRadius = 0;        // Circle
    QString strText;                               // Text
    QVariantMap toVariant() const;                 // 键名固定：type color pts row col radius text
    static OverlayItem fromVariant(const QVariantMap& m);
};
```

XLD 轮廓由算子在 `run()` 里用 `get_contour_xld` 抽成点序列再放表；主线程永远看不到 HALCON 对象。

### 2.4 `ParamSpec` 的 ROI 形状约定

`ParamType::Roi` 的值是 JSON 对象；形状写在 `lstEnumText[0]`：`rect1` → `{r1,c1,r2,c2}`，`rect2` → `{row,col,phi,len1,len2}`（`phi` 为弧度），`circle` → `{row,col,radius}`。写进 `ParamSpec.h` 注释，属性表与 `HalconView` 按它选编辑器。

## 3. 五个算子 DLL

目录 `src/06检测工具/01图像源 … 06判定`（`05像素转物理`、`07…09` 目录留给后续切片），每个是独立 target `quartz_tool_<name>`，用 S0-b2 的 `quartz_add_tool_plugin` 宏，只链 `quartz_abi`。产物落 `build/<配置>/plugins/tools/`。

共同规则：
- `run()` 全程 `try/catch (HalconCpp::HException&)` → `ToolStatus::Failed` 并写 `ctx.strError`；每轮开头清本节点的 `ok/items/overlay`
- 限值参数一律 `ParamTier::Judge`；ROI 参数 `ParamTier::Field`；`applyParams` 只做轻活，建模例外（见 3.2）
- `load(save())` 恒等；`typeName()` 进方案文件，从此不改

### 3.1 图像源 `ImageSource`（采集）

| 键 | 层 | 类型 | 缺省 | 说明 |
|---|---|---|---|---|
| `toGray` | 现场 | Bool | true | 多通道转灰度 |

输入 `frame()->hoImage`；输出 `image`（HImage）、`width`、`height`。每条流程的头节点，后四个都从 `图像源.image` 取图（键名由各算子的 `imageFrom` 参数指定，缺省 `图像源.image`）。

### 3.2 形状匹配 `ShapeMatch`（定位）

| 键 | 层 | 类型 | 缺省 | 说明 |
|---|---|---|---|---|
| `imageFrom` | 专家 | Text | `图像源.image` | 输入图键 |
| `modelRoi` | 现场 | Roi(rect1) | `{0,0,100,100}` | 参考图上的模型区域 |
| `minScore` | 现场 | Double | 0.5 [0.1,1] | `find_shape_model` 分数阈值 |
| `angleStart` / `angleExtent` | 现场 | Double | −180 / 360 [°] | 角度范围 |
| `maxOverlap` | 现场 | Double | 0.5 [0,1] | |
| `train` | 现场 | Button | | 界面动作：拍参考图 → 训练（见 6.4） |
| `refImage` | 专家 | Text | 空 | 参考图路径（界面写） |
| `modelFile` | 专家 | Text | 空 | `.shm` 路径；空则取 `refImage` 换后缀 |
| `trainRequest` | 专家 | Int | 0 | 训练计数；变化即重建模型 |
| `numLevels` / `contrast` | 专家 | Int | 0 / 0 | 0 = auto |
| `greediness` | 专家 | Double | 0.9 | |
| `subpixel` | 专家 | Enum | least_squares | none / interpolation / least_squares |
| `scoreMin` | 判定 | Double | 0.7 | 检查项「分数」的下限 |

`applyParams`：`trainRequest` 变化或首次且无模型 → 读 `refImage`、按 `modelRoi` 建模（`create_shape_model`，参数取 auto 或专家值）、`write_shape_model` 到 `modelFile`；否则若 `modelFile` 存在就 `read_shape_model`。建模是 `applyParams` 唯一允许的重活，一次点击一次。无模型时 `run()` 返回 `ConfigError`「未训练」。

输出：`base`（由 `row/col/angle` 用 `vector_angle_to_rigid` 生成）、`row`、`col`、`angle`（°）、`score`、`found`（bool）。叠加：模型轮廓（找到绿、没找到红），`items` 一条「分数」。

### 3.3 卡尺 `Caliper`（测量）

| 键 | 层 | 类型 | 缺省 | 说明 |
|---|---|---|---|---|
| `imageFrom` | 专家 | Text | `图像源.image` | |
| `measureRoi` | 现场 | Roi(rect2) | `{256,320,0,100,10}` | 相对基准系，跟着定位走 |
| `sigma` | 现场 | Double | 1.0 [0.4,10] | |
| `threshold` | 现场 | Double | 20 [1,255] | |
| `transition` | 现场 | Enum | all | all / positive / negative |
| `pairSelect` | 现场 | Enum | widest | first / last / widest |
| `min` / `max` | 判定 | Double | −1e9 / 1e9 | 宽度限值，`±1e9` 为不限 |

`run()`：把 `measureRoi` 经 `hoBase` 变换到当前图（`affine_trans_point_2d` + 角度叠加），`gen_measure_rectangle2` + `measure_pairs`，按 `pairSelect` 取一对。输出 `value`（px）、`edge1Row/edge1Col/edge2Row/edge2Col`。叠加：量测矩形（青）+ 两条边线（绿/红）。`items` 一条「宽度」。找不到边 → `ok=false`、`value=NaN`、`status=Ok`（量不到是业务结果，不是故障）。

### 3.4 找圆 `FindCircle`（测量）

| 键 | 层 | 类型 | 缺省 | 说明 |
|---|---|---|---|---|
| `imageFrom` | 专家 | Text | `图像源.image` | |
| `circleRoi` | 现场 | Roi(circle) | `{256,320,40}` | 相对基准系 |
| `measureLength1` / `measureLength2` | 现场 | Double | 20 / 5 | 量测矩形半长/半宽 |
| `numMeasures` | 现场 | Int | 30 [5,360] | |
| `threshold` | 现场 | Double | 20 | |
| `transition` | 现场 | Enum | all | |
| `minScore` | 现场 | Double | 0.5 | metrology 拟合分数下限 |
| `diameterMin` / `diameterMax` | 判定 | Double | −1e9 / 1e9 | |

`run()`：`create_metrology_model`（缓存在算子里，参数变才重建）+ `add_metrology_object_circle_measure`（圆心经 `hoBase` 变换）+ `apply_metrology_model` + `get_metrology_object_result`。输出 `row`、`col`、`radius`、`diameter`。叠加：拟合圆（绿/红）+ 量测点（青）。`items` 一条「直径」。

### 3.5 判定 `Judge`（判定）

| 键 | 层 | 类型 | 缺省 | 说明 |
|---|---|---|---|---|
| `useNodes` | 现场 | Text | 空 | 参与 AND 的上游节点名，`;` 分隔；空 = 全部上游 |
| `rule{K}Left` / `rule{K}Right` | 判定 | Text | 空 | `节点.字段`，K = 1..4，分组「规则K」 |
| `rule{K}Op` | 判定 | Enum | diff | diff（左−右）/ ratio（左÷右） |
| `rule{K}Min` / `rule{K}Max` | 判定 | Double | −1e9 / 1e9 | |
| `rule{K}Name` | 判定 | Text | 空 | 显示名；空槽 = 左右都空，跳过 |

不读图。工位 `ok` = 参与节点的 `ok` AND 各规则 ok；输出 `ok`、`rule1Value…rule4Value`；`items` = 参与节点的 `items` 全部 + 每条规则一项。引用的字段缺失或非数值 → 该规则 `ok=false`、`value=NaN`，并在 `strError` 说明。

### 3.6 缺省方案 `recipes/default.json`

一个工位「工位1」，Continuous，相机 `Sim1` 文件夹回放 `${HALCONEXAMPLES}/images/brake_disk`，10 fps，五节点串成链：图像源 → 形状匹配 → 找圆 → 卡尺 → 判定；自带在 brake_disk 上调好的 ROI、`assets/工位1/形状匹配.shm` 与 `.ref.png`（S1-a 计划里由测试生成一次并入库）。判定一条规则「直径−环宽」。

## 4. SimCamera 文件夹回放与内核小补

### 4.1 `SimCameraConfig` 新字段

| 字段 | 缺省 | 说明 |
|---|---|---|
| `strFolder` | 空 | 非空即回放模式；支持 `${ENV}` 环境变量展开 |
| `bLoop` | true | 放完回到第一张 |
| `nStartIndex` | 0 | 从第几张开始 |

`setFeature("Folder"/"Loop"/"StartIndex")` 可改（停流状态下）。

行为：
- `open` 时扫目录一次，自然序排序（`_2` < `_10`），只收 `png/bmp/tif/tiff/jpg/jpeg`；空目录或不存在 → `open` 失败并报路径
- 产帧线程：`read_image` → 多通道转灰度 → 像素拷进池块 → `RawFrame`；图幅以第一张为准，尺寸不同的文件跳过并记一次警告（每个文件只记一次）
- `nPartNo`、`nFrameId` 单调递增，跨循环不回绕
- `bLoop=false` 放完自动 `stopGrab` 并记 Info；工位安静等待
- `TriggerMode=On` 时每次 `softTrigger()` 出下一张
- 缺省方案指向的目录不存在 → 装配层记警告并退回合成图模式，程序照常起（验收记录写明）

### 4.2 内核小补

| 项 | 做法 |
|---|---|
| `StationDef.nBudgetMs`（JSON `budgetMs`，缺省 0 = 不限） | `runOne` 填 `rc.nDeadlineUs = nowUs() + budgetMs*1000`；`deadlinePassed()` 从此有生产写入方（S0-b3 终审 M2） |
| 非 Ok 节点日志节流 | `FlowEngine::run`：同一节点同一状态 5 s 内只记一条，节流期间计数；恢复 Ok 记一条「恢复（期间 N 次）」（遗留 6） |
| `RunRecord` 重字段 | 见 §5 |

## 5. 记录持帧、显示包与 SignalBridge

### 5.1 `RunRecord` 改动

加 `bool bOk`（工位结果）、`abi::FramePtr pFrame`（本轮的帧，帧持池保活）与 `std::shared_ptr<const DisplayPack> pDisplay`；其余标量不变。无帧超时记录 `pFrame` 为空、`pDisplay` 为空。

**记录持帧的代价——谁囤记录谁占池块**：界面的 `DisplayThrottle` 每工位只留最新一条（旧的随之释放帧）；无头 `Tally` 只聚合不存记录；测试里的 `Collector` 存记录前先 `rec.pFrame.reset()`；装配器给相机池按「队列容量 × 2 + 4 + 消费该相机的工位数」留块（每工位最多被界面多持 1 帧）。

### 5.2 `DisplayPack`（`src/01视觉内核/DisplayPack.h`，不依赖 QtGui，不含像素）

```cpp
// 20260904 终审 I3：NodeBrief 加 bOk = 节点自身的判定（结果表里的 `节点.ok`，没写就退回「状态 Ok 即通过」）。
// 只有 status 画不出 §6.1 要求的「红 = NG」——NG 与合格的 status 都是 Ok
struct NodeBrief { QString strNode; abi::ToolStatus status = abi::ToolStatus::Ok; qint64 nUs = 0; bool bOk = false; };
struct DisplayPack {
    QVector<abi::OverlayItem> overlays;   // 按拓扑序，带 strNode
    QVector<abi::CheckItem>   items;      // 带 strNode
    QVector<NodeBrief>        nodes;      // 左栏圆点用
    bool                      bOk = false;   // 工位结果
};
```

打包在 `StationRunner::runOne` 里、`FlowEngine::run` 之后、发布之前，工位线程执行：按拓扑序收各节点 `overlay/items/ok`，节点状态与耗时来自 `RunReport`；工位结果 = `!bAborted && 各节点ok的AND && (有判定节点 ? 该判定的ok : true)`。像素一个字节都不拷：界面直接显示 `pFrame->hoImage`。打包失败只记警告，记录照发（`pDisplay` 为空）。

> 20260904 终审 I1 修订：原文是「有判定节点取其 `ok`，否则各节点 `ok` 的 AND」——有判定节点时把**故障维度**整个丢掉了。
> 判定算子扫的是**它跑那一刻**结果表里的 `节点.ok` 键，排在它后面才失败的节点、以及还没跑到算子第一条语句就挂了
> （引擎超时未跑、`inst.tools.at()` 抛异常被转 `Failed`）从而根本没写过 `ok` 键的节点，判定一个也看不见——
> 于是一个真故障可以让工位报「合格」，正是 §2 原则 3 的红线。两个维度（故障 / 判据）正交，AND 起来只会更严。
> 多判定节点不必单独处理：每个 Judge 都写自己的 `节点.ok`，已被「各节点 ok 的 AND」全部涵盖。

### 5.3 适配层

- `SignalBridge`：信号改为 `recordReady(quartz::ui::RecordView)`，`RecordView` = 7 个标量 + `abi::FramePtr` + `shared_ptr<const DisplayPack>`，`Q_DECLARE_METATYPE` + `qRegisterMetaType`，queued 到主线程零拷贝；旧信号 `recordPublished` 删除（S0-b3 的工位行改吃 `RecordView`）
- `DisplayThrottle`：每工位只留最新一条 `RecordView`，累加计数；100 ms 定时器把「最新记录 + 计数快照」发给界面（`flushed(strStation, RecordView, StationCounters)`）
- 不再有 `ImageConvert`：实时显示不转 QImage（用户决策 6）；存图/缩略图若要转换，S3 存图算子时再定

## 6. 运行画面 B2、属性表与 ROI 编辑器

目录 `src/09界面/运行画面/`，全部 QWidget。

### 6.1 控件

| 控件 | 职责 |
|---|---|
| `RailBar` | 左侧窄栏：上段工位圆点，下段当前工位的节点圆点；颜色 = 最近一条记录状态（灰未跑 / 绿 Ok / 红 NG、Failed / 黄 Timeout）；悬停显示名字与耗时；点节点 = 选中节点 |
| `HalconView`（QWidget 承载 HALCON `HWindow`） | `WA_PaintOnScreen + WA_NativeWindow`，`HWindow(0,0,w,h, winId(), "visible", "")`，resize 时 `SetWindowExtents`；`set_window_param("flush","false")` + `flush_buffer` 双缓冲防闪；底图 `DispObj(pFrame->hoImage)`；叠加图元按 `OverlayItem` 点序列用 `disp_polygon / disp_circle / disp_rectangle1 / disp_text` 画，可按选中节点过滤；滚轮缩放、拖拽平移 = 改 `SetPart`，双击适配；「冻结」开关停止换帧但计数照走；ROI 编辑用 HALCON drawing object（`create_drawing_object_rectangle1 / rectangle2 / circle` + `attach_drawing_object_to_window`，非阻塞、自带手柄），确定/取消按钮浮在控件上，确定时 `get_drawing_object_params` 转 JSON |
| `PropertyDrawer` | 右侧悬浮抽屉：`QTreeWidget` 按「层 › 分组」组织，默认只展开「现场」层；编辑器按 `ParamType`（Bool 复选、Int/Double 旋钮含 min/max/decimals/suffix/`bOddOnly`、Text 行编辑、Enum 下拉、Button 按钮、Roi「在图上编辑」+ 数值摘要）；`strDependKey/lstShowWhen` 控制显示；提交时机 = 编辑完成；点图像空白处收起 |
| `CheckItemPanel` | 底部可折叠表：名称 / 来源 / 实测 / 下限 / 上限 / 单位 / 结果，NG 行标红，随节流器刷新 |
| 状态栏 | 记录数、丢帧/过期、最近一轮耗时、方案脏标记 ● |

### 6.2 UI → 内核只有一条路

抽屉提交 → `Solution::setParam`（校验、修正回显、置脏、审计日志）→ S0-b3 已接好的 `SolutionAssembler::bindSolution` 回调 → `StationRunner::setParam` 下一轮生效。`pCorrections` 直接写回编辑器。界面持 `Solution&` 与 `ToolRegistry&`（读 `paramSpecs`），不持 `StationRunner*`。

### 6.3 节点与工位切换

`RailBar` 选中变化 → 窗口更新：抽屉换成该节点的参数、`HalconView` 叠加过滤到该节点（工位选中时显示全部）、`CheckItemPanel` 显示该工位。

### 6.4 训练与参考图

「训练」按钮 → 窗口把当前冻结帧写成全分辨率参考图（界面持有 `RecordView.pFrame`，直接 `pFrame->hoImage.WriteImage("png", 0, path)`，路径 `recipes/assets/<工位>/<节点>.ref.png`）→ `setParam(refImage=path)` 与 `setParam(trainRequest=旧值+1)` → 算子 `applyParams` 建模。不需要内核提供快照接口。

### 6.5 关窗

方案脏了就 `Solution::save`（spec §5.6「关窗自动存」），失败弹框但不阻止退出；然后按 S0-b3 的顺序 `stopAll` → 底座停机。

## 7. 测试与验收

### 7.1 自动化（全部进 `quartz_tests`，`scripts/run_tests.ps1` 的 RESULT 行为判据）

| 范围 | 用例 |
|---|---|
| 每个算子 DLL `Test<算子>.cpp` | `load(save())` 恒等；`paramSpecs` 每个键有层与分组；合成图上 `run()` 结果与预期差在容差内；坏输入返回 `BadInput`/`Failed` 不抛异常；`ok/items/overlay` 键齐全 |
| 端到端 | 无头跑缺省方案 20 条记录：`bOk` 全真、直径与环宽在设定区间、节点耗时打印；`${HALCONEXAMPLES}` 不存在则用例 skip 并写明 |
| 回放 | 临时目录用 HALCON 写 3 张不同灰度 PNG：顺序、件号递增、`bLoop=false` 停流、尺寸不一致跳过、`softTrigger` 逐张 |
| 软触发端到端 | `TestHeadless` 加 `--solution` 指向软触发工位的方案：每触发一条记录、超时无帧记录（补遗留 8） |
| 预算 | `TestStationRunner`：模板算子 `delayMs` 超 `budgetMs` → 节点 `Timeout` |
| 记录持帧、显示包与桥 | `TestStationRunner`：记录带 `pFrame` 与显示包、`items/overlays/nodes` 数量与节点一致、超时记录二者为空；`TestSignalBridge` 改传 `RecordView`（跨线程后 `pFrame` 引用计数正确）；`DisplayThrottle`：5 条记录 100 ms 内只刷一次且计数为 5、被替换的旧记录的帧已释放（相机池 `nUsed` 回落） |
| 界面 | 离屏 `QApplication`：`PropertyDrawer` 按层分组、提交走 `Solution::setParam` 且回显修正、`lstShowWhen` 隐藏生效；`HalconView` 用 `"buffer"` 模式的 `HWindow`（不需要真窗口）：三种 ROI 的 drawing object 参数 ↔ JSON 往返、`SetPart` 缩放/平移换算 |

零警告、`%TEMP%` 无残留、过滤名与文件名一致，沿用 S0-b3 规矩。

### 7.2 人工验收（写进 `docs/验收记录-S1.md`）

1. 合成图跑通五节点；属性表改卡尺上限看 NG 变化；检查项面板红行
2. 切 brake_disk：画 ROI → 训练 → 匹配 11 张循环产出 20 条记录全通过；找圆直径、卡尺环宽稳定；规则「直径−环宽」生效
3. 改卡尺算子一个缺省值，`cmake --build --preset debug --target quartz_tool_caliper` 只编它，重启即生效（架构文档 §14 的验收句）
4. 冻结/缩放/平移、抽屉收放、关窗自动存并停机日志顺序正确

### 7.3 切分

- **S1-a 内核与算子**：§2–§5 + 缺省方案 + 端到端无头用例（约 8 个任务）；做完终审后再开 S1-b
- **S1-b 运行画面**：§6 + 节流器 + 人工验收记录（约 6 个任务）
两份计划共用本设计文档。

## 8. 与架构文档的关系

- abi 保持 v2：不改 `ITool`、`ResultTable`、`ParamSpec` 的布局与导出；新增的 `CheckItem.h`、`Overlay.h` 是 header-only；ROI 形状用 `lstEnumText[0]` 约定
- §5.5 的 `RunRecord`「检查项、叠加图元、缩略图」在本切片落地为 `DisplayPack`
- §7 适配层的 `DisplayThrottle` 在本切片落地；`ImageConvert` 不做（实时显示走 HWindow）
- 架构文档 §5.1/§7 原文「`HImage` 到 `QImage` 的转换只在适配层且显式拷贝一次」按用户决策 6 修订为「实时显示由界面线程把 `HImage` 交给 HALCON `HWindow`，不转 QImage；帧由记录持有」（本次同步改）
- §15 不做的项不变：无自由布局、无脚本、无热替换

## 9. 明确不在 S1

像素转物理（S5）、存图/PLC 算子（S3）、多相机同工位、ROI 之外的在图交互（拖着改限值）、权限、多工位并排显示。§16 第 1、2 条决策仍由用户写，不阻塞 S1。

## 10. 风险

| 风险 | 应对 |
|---|---|
| HALCON 示例目录在别的机器上没有 | `${HALCONEXAMPLES}` 展开失败退回合成图，验收记录写明 |
| ROI 编辑器工作量超预期 | S1-b 单独立任务，人工验收；S1-a 不依赖它（缺省方案自带 ROI） |
| HALCON 窗口嵌 Qt：原生子窗口不走 Qt 合成，DPI 缩放、resize 闪烁、与 Qt 浮层（确定/取消按钮）叠放 | `WA_NativeWindow` + `SetWindowExtents` 跟随 resize；双缓冲 `flush`；浮层用独立顶层无边框小部件跟随控件位置；S1-b 人工验收项 |
| 界面持帧占池块 | 节流器每工位只留一条；池按工位数多留块；测试 Collector 放掉帧 |
| 建模在 `applyParams` 里跑（一次约 100 ms） | 一次点击一次，工位线程两轮之间执行，记录里能看到一轮变慢 |
| `brake_disk` 旋转范围大，匹配分数偏低 | 角度范围全开，`minScore` 缺省 0.5，验收时记录实际分数分布 |
