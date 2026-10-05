# search-03 组合粗定位工具实现（BaseRoughCombineSearchTool.cpp）与角圆定位工具头文件

范围（全部逐行读完）：
- `VisionASM10/BaseRoughCombineSearchTool.cpp` 1–10134 行（UTF-8 BOM，参与编译：VisionASM.vcxproj:162）
- `VisionASM10/BaseRoughCornerCircleSearchTool.h` 1–592 行（参与编译：VisionASM.vcxproj:396；实现 .cpp 在 search-04）

为确认类型/缺省值额外参阅（不展开）：`BaseRoughCombineSearchTool.h:13-60,242-320,382-480,517-560,640-670`（search-02 已覆盖）、`BaseSearchTool.h:45-49,88,193-245,265`、`BaseSearchTool.cpp:19-35`、`Include/svAngle.h:21-25,124-142,186-193`、`Include/svQuickSearch.h`、`Include/svPatternSearchRot.h:102`、`Include/svImageSharpness.h`、`Include/svDef.h`（枚举）、`Include/svGuiFindLine.h:150-151`、`Include/svFind.h:102`；调用方 `vsXYDVisionAlign.cpp:586-592`、`vsXYDVisionAlign_Ex.cpp:1373-1382,1934-1941`、`vsBaseVisionAlign.cpp:41308,41434`、`DlgSearch.cpp:1123,1285,3370,3522,3714`；真实模板 `Bin/x64/VSConfig/WS2/Jobs/001/InspectModels/Pos0_M0|Pos1_M0/Model.xml`。

常量：`MAXRESNUM=50`、`BASE_CORNER_LINE_TOOL_NUM=2`、`BASE_CIRCLE_TOOL_NUM=1`（BaseSearchTool.h:45-49）；`MaxAuxiliarySearchResultNum=4`（BaseSearchTool.h:193，CSearchResult 构造时辅助点数组预置 4 个 0）。工具类型 `eBaseRoughCombineSearchTool=301`。

本分片**不含**拾取专用工具（取点规则、双吸头分配 `m_nResultPickIndex` 在本文件中未使用），也不含任何 PLC 读写；与协议的关系只经由 XYD 折弯检测流程间接产生（见“接口与调用关系”）。

---

## 覆盖清单

### A. BaseRoughCombineSearchTool.cpp（104 个函数定义）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CBaseRoughCombineSearchTrainDataParam::SaveModelToFile | 15–95 | 训练 Data 参数写 XML（两套几何/区域训练参数 + bEnableFindLine） |
| CBaseRoughCombineSearchTrainDataParam::LoadModelFromFile | 97–279 | 严格按键读回，任一键缺失返回 FALSE |
| CBaseRoughCombineSearchTrainGuiParam::SaveModelToFile | 281–439 | 写两套训练矩形/仿射矩形/搜索矩形/参考点/第二参考点 + LineParam0/1 |
| CBaseRoughCombineSearchTrainGuiParam::LoadModelFromFile | 441–827 | 严格读回；LineParam 子项读失败被忽略 |
| CBaseRoughCombineSearchSearchDataParam::SaveModelToFile | 829–925 | 写两套搜索参数 + CombineResult + 距离检测 + FixWithSearch1 |
| CBaseRoughCombineSearchSearchDataParam::LoadModelFromFile | 927–1185 | 严格读回；仅 FixWithSearch1 缺失时容错为 FALSE |
| CBaseRoughCombineSearchSearchGuiParam::SaveModelToFile | 1187–1190 | 空实现，返回 TRUE |
| CBaseRoughCombineSearchSearchGuiParam::LoadModelFromFile | 1192–1195 | 空实现，返回 TRUE |
| CBaseRoughCombineSearchTrainResult::SaveModelToFile | 1197–1230 | 写两套模板原点、第二参考点、清晰度 |
| CBaseRoughCombineSearchTrainResult::LoadModelFromFile | 1232–1319 | 严格读回训练结果 |
| CBaseRoughCombineSearchTool::CBaseRoughCombineSearchTool() | 1321–1562 | 默认构造：GUI 图元缺省几何/颜色/标签、GUID、参数缺省 |
| CBaseRoughCombineSearchTool::CBaseRoughCombineSearchTool(&) | 1564–1809 | 拷贝构造（克隆）：重建 GUI，拷参数/图像/标志，按类型拷已训练模型 |
| CBaseRoughCombineSearchTool::operator= | 1811–2067 | 赋值：先清 GUI/结果，再同拷贝构造 |
| CBaseRoughCombineSearchTool::~CBaseRoughCombineSearchTool | 2069–2074 | 析构：ClearAllGui + ClearResult |
| CBaseRoughCombineSearchTool::GetSearchToolType | 2077–2080 | 返回 301 |
| CBaseRoughCombineSearchTool::SetDisplay | 2083–2105 | 绑定主显示控件并刷新训练/结果图元 |
| CBaseRoughCombineSearchTool::GetDisplay | 2108–2111 | 取主显示控件 |
| CBaseRoughCombineSearchTool::SetTrainResultDisplay | 2114–2127 | 绑定工具 0 训练结果小窗 |
| CBaseRoughCombineSearchTool::GetTrainResultDisplay | 2130–2133 | 取之 |
| CBaseRoughCombineSearchTool::SetTrainResultDisplay1 | 2136–2149 | 绑定工具 1 训练结果小窗 |
| CBaseRoughCombineSearchTool::GetTrainResultDisplay1 | 2152–2155 | 取之 |
| CBaseRoughCombineSearchTool::SetGuiKeyText | 2158–2173 | 换图元关键字前缀（空或相同则拒绝） |
| CBaseRoughCombineSearchTool::GetGuiKeyText | 2176–2181 | 取关键字 |
| CBaseRoughCombineSearchTool::ShowTrainGui | 2184–2191 | 设训练图元显隐并刷新 |
| CBaseRoughCombineSearchTool::ShowTrainResultGui | 2194–2197 | 未实现，返回 false |
| CBaseRoughCombineSearchTool::ShowSearchResultGui | 2200–2207 | 设结果图元显隐并刷新 |
| CBaseRoughCombineSearchTool::UpdateTrainGuiDisplay | 2210–2451 | 按工具索引决定显示哪套训练图元，挂入交互容器 |
| CBaseRoughCombineSearchTool::UpdateSearchResultGuiDisplay | 2453–2564 | 结果图元显隐并挂入静态容器 |
| CBaseRoughCombineSearchTool::UpdateGuiDisplay | 2566–2577 | 训练 + 结果 + 两个掩膜刷新 |
| CBaseRoughCombineSearchTool::SetTrainDataParam | 2580–2595 | 类型校验后写入 m_tmpTrainDataParam |
| CBaseRoughCombineSearchTool::GetTrainDataParam | 2598–2613 | 读出 m_tmpTrainDataParam |
| CBaseRoughCombineSearchTool::SetTrainGuiParam | 2616–2633 | 写入 tmp 并推到 GUI |
| CBaseRoughCombineSearchTool::GetTrainGuiParam | 2636–2653 | 先从 GUI 拉回再读出 |
| CBaseRoughCombineSearchTool::SetTrainImage | 2656–2661 | 存训练图到 tmp |
| CBaseRoughCombineSearchTool::GetTrainImage | 2664–2669 | 取 tmp 训练图 |
| CBaseRoughCombineSearchTool::SetMaskImage | 2672–2678 | 存掩膜 0 并送掩膜编辑器 |
| CBaseRoughCombineSearchTool::GetMaskImage | 2681–2691 | 非“对话框同步”时从编辑器拉掩膜 |
| CBaseRoughCombineSearchTool::SetMaskImage1 | 2694–2700 | 掩膜 1 同上 |
| CBaseRoughCombineSearchTool::GetMaskImage1 | 2703–2713 | 掩膜 1 同上 |
| CBaseRoughCombineSearchTool::QuickToolTrain | 2715–2857 | 工具 0 几何训练 + 清晰度 + 参考点；启用找线则接着训练找线 |
| CBaseRoughCombineSearchTool::PatternToolTrain | 2859–3017 | 工具 0 区域训练（角度/精度/金字塔/周期）+ 清晰度 + 参考点 + 找线 |
| CBaseRoughCombineSearchTool::QuickToolTrain1 | 3019–3149 | 工具 1 几何训练（无找线） |
| CBaseRoughCombineSearchTool::PatternToolTrain1 | 3151–3294 | 工具 1 区域训练（无找线） |
| CBaseRoughCombineSearchTool::LineToolTrain | 3296–3411 | 两条找线在训练图上执行并求交，验证可用 |
| CBaseRoughCombineSearchTool::LineToolSearch | 3413–3501 | 按工具 0 结果位姿刚体搬移两条找线，执行并求交得角点 |
| CBaseRoughCombineSearchTool::ShowSearchResultLine | 3503–3527 | 找线结果直线图元入数组 |
| CBaseRoughCombineSearchTool::Train | 3530–3586 | 按工具索引分派训练 |
| CBaseRoughCombineSearchTool::GetTrainResultImage | 3589–3622 | 工具 0 模板图 |
| CBaseRoughCombineSearchTool::GetTrainResultImage1 | 3625–3658 | 工具 1 模板图 |
| CBaseRoughCombineSearchTool::GetTrainResult | 3661–3676 | 读 tmp 训练结果 |
| CBaseRoughCombineSearchTool::SetTrainResult | 3678–3693 | 写 tmp 训练结果 |
| CBaseRoughCombineSearchTool::IsTrained | 3698–3722 | 索引 0/1 分别看各自标志，其余 false |
| CBaseRoughCombineSearchTool::SetTrainState | 3724–3749 | 按索引批量置训练标志 |
| CBaseRoughCombineSearchTool::SetSearchDataParam | 3752–3767 | 写 tmp 搜索参数 |
| CBaseRoughCombineSearchTool::GetSearchDataParam | 3770–3785 | 读 tmp 搜索参数 |
| CBaseRoughCombineSearchTool::SetSearchGuiParam | 3788–3805 | 写 tmp 搜索 GUI 参数并推 GUI |
| CBaseRoughCombineSearchTool::GetSearchGuiParam | 3808–3825 | 读之 |
| CBaseRoughCombineSearchTool::QuickToolSearch | 3827–3991 | 单工具 0 几何搜索（只画图，不出结果） |
| CBaseRoughCombineSearchTool::PatternToolSearch | 3993–4136 | 单工具 0 区域搜索（同上） |
| CBaseRoughCombineSearchTool::QuickToolSearch1 | 4138–4292 | 单工具 1 几何搜索（同上） |
| CBaseRoughCombineSearchTool::PatternToolSearch1 | 4294–4422 | 单工具 1 区域搜索（同上） |
| CBaseRoughCombineSearchTool::BaseQuickQuickSearch | 4425–4806 | 组合模式 0：几何+几何，两点连线出角度 |
| CBaseRoughCombineSearchTool::BaseQuickQuickSearch2 | 4809–5136 | 组合模式 2：几何+几何，输出工具 1 位姿 |
| CBaseRoughCombineSearchTool::BaseQuickQuickInspect | 5139–5450 | 组合模式 1：几何+几何，输出工具 0 位姿，工具 1 仅作存在性检测 |
| CBaseRoughCombineSearchTool::BaseQuickPatternSearch | 5453–5812 | 模式 0：几何+区域 |
| CBaseRoughCombineSearchTool::BaseQuickPatternSearch2 | 5815–6123 | 模式 2：几何+区域 |
| CBaseRoughCombineSearchTool::BaseQuickPatternInspect | 6126–6427 | 模式 1：几何+区域 |
| CBaseRoughCombineSearchTool::BasePatternQuickSearch | 6430–6782 | 模式 0：区域+几何 |
| CBaseRoughCombineSearchTool::BasePatternQuickSearch2 | 6785–7095 | 模式 2：区域+几何 |
| CBaseRoughCombineSearchTool::BasePatternQuickInspect | 7098–7391 | 模式 1：区域+几何 |
| CBaseRoughCombineSearchTool::BasePatternPatternSearch | 7394–7725 | 模式 0：区域+区域 |
| CBaseRoughCombineSearchTool::BasePatternPatternSearch2 | 7728–8022 | 模式 2：区域+区域 |
| CBaseRoughCombineSearchTool::BasePatternPatternInspect | 8025–8304 | 模式 1：区域+区域 |
| CBaseRoughCombineSearchTool::Search | 8307–8515 | 清结果后按工具索引 × 两工具类型 × CombineResult 分派 |
| CBaseRoughCombineSearchTool::GetResultNum | 8518–8521 | 结果个数 |
| CBaseRoughCombineSearchTool::GetResult | 8524–8534 | 按下标取结果（越界 false） |
| CBaseRoughCombineSearchTool::LoadModelTrainPatternImage | 8537–8697 | 从模板目录读 Model.xml/Model.bmp 并裁出工具 0 训练区域图 |
| CBaseRoughCombineSearchTool::LoadModelFromFile | 8700–9004 | 读全部模板文件，所有训练标志置 true |
| CBaseRoughCombineSearchTool::SaveModelToFile | 9006–9196 | 写 Model.xml/Model.bmp/Mask*.bmp/Model*.ptq|pts |
| CBaseRoughCombineSearchTool::UpdateTrainGuiData | 9198–9309 | GUI ⇄ m_tmpTrainGuiParam 双向同步（含两条找线全部卡尺参数） |
| CBaseRoughCombineSearchTool::UpdateSearchGuiData | 9311–9381 | 只做“参数→GUI”的颜色线宽同步 |
| CBaseRoughCombineSearchTool::UpdateDisplayEditMask | 9384–9403 | 掩膜 0 编辑器尺寸与图像同步 |
| CBaseRoughCombineSearchTool::UpdateDisplayEditMask1 | 9405–9424 | 掩膜 1 同上 |
| CBaseRoughCombineSearchTool::ClearGraphicsArray | 9427–9432 | 清指针数组（不释放，图元为成员数组） |
| CBaseRoughCombineSearchTool::ClearAllGui | 9435–9442 | 清训练 + 结果图元 |
| CBaseRoughCombineSearchTool::ClearResult | 9445–9466 | 清结果图元与 m_SearchResultArray |
| CBaseRoughCombineSearchTool::SetGuiByCam | 9468–9529 | 相机分辨率变化时按比例缩放全部训练图元 |
| CBaseRoughCombineSearchTool::ClearTrainGui | 9531–9580 | 从交互容器移除训练图元 |
| CBaseRoughCombineSearchTool::ClearResultGui | 9582–9641 | 从静态容器移除结果图元 |
| CBaseRoughCombineSearchTool::GetPatternImage | 9644–9690 | 从 tmp 训练图裁出工具 0 训练区域 |
| CBaseRoughCombineSearchTool::RestoreTrainParam | 9693–9701 | tmp 训练参数回滚到已提交值 |
| CBaseRoughCombineSearchTool::RestoreSearchParam | 9704–9710 | tmp 搜索参数回滚 |
| CBaseRoughCombineSearchTool::SetLanguage | 9711–9760 | 0 英 / 1 中 标签 |
| CBaseRoughCombineSearchTool::ShowSearchResultRect | 9762–9778 | 工具 0 匹配仿射框图元 |
| CBaseRoughCombineSearchTool::ShowSearchResultRect1 | 9780–9796 | 工具 1 匹配框/搜索框图元 |
| CBaseRoughCombineSearchTool::ShowSearchResultCross | 9798–9820 | 工具 0 结果十字（红，40×40，标签 `n:(X:%.1f;Y:%.1f)`） |
| CBaseRoughCombineSearchTool::ShowSearchResultCross1 | 9822–9844 | 工具 1 结果十字 |
| CBaseRoughCombineSearchTool::ShowSearchResultLineCross | 9846–9868 | 组合输出点 / 找线交点十字 |
| CBaseRoughCombineSearchTool::ShowSearchResultAux0Cross | 9870–9893 | 工具 0 第二参考点十字 |
| CBaseRoughCombineSearchTool::ShowSearchResultAux0Cross1 | 9895–9917 | 工具 1 第二参考点十字 |
| CBaseRoughCombineSearchTool::ShowSearchResultLineSeg | 9919–9943 | Aux0→Aux1 连线线段图元 |
| CBaseRoughCombineSearchTool::TransferCheckSearchToolSearchRect | 9945–9997 | 用工具 0 位姿搬移工具 1 搜索矩形再取外接矩形（含角度单位缺陷） |
| CBaseRoughCombineSearchTool::TransformPos | 9999–10003 | 空实现，返回 false |
| CBaseRoughCombineSearchTool::GetResultErrInfo | 10005–10134 | 错误码 → `Err:%d` + 中/英文说明 |

### B. BaseRoughCornerCircleSearchTool.h（结构体、内联函数、类声明）

| 定义 | 起止行 | 作用 |
|---|---|---|
| struct tagBaseRoughCornerCircleSearchTrainDataParam | 20–105 | 粗定位（几何/区域）训练参数 + 2 条找线卡尺属性 + 1 个找圆卡尺属性 |
| tagBaseRoughCornerCircleSearchTrainDataParam() | 57–95 | 缺省值 |
| tagBaseRoughCornerCircleSearchTrainDataParam::GetSearchToolType | 97–100 | 返回 eBaseRoughCornerCircleSearchTool |
| struct tagBaseRoughCornerCircleSearchTrainGuiParam | 108–207 | 训练框/搜索框/参考点 + 找线几何与掩膜 + 找圆几何与掩膜 |
| tagBaseRoughCornerCircleSearchTrainGuiParam() | 156–197 | 缺省值 |
| tagBaseRoughCornerCircleSearchTrainGuiParam::GetSearchToolType | 199–202 | 同上 |
| struct tagBaseRoughCornerCircleSearchSearchDataParam | 210–269 | 搜索个数、清晰度、分数、角度/缩放、坐标排序（夹角判定字段已注释） |
| tagBaseRoughCornerCircleSearchSearchDataParam() | 235–259 | 缺省值 |
| tagBaseRoughCornerCircleSearchSearchDataParam::GetSearchToolType | 261–264 | 同上 |
| struct tagBaseRoughCornerCircleSearchSearchGuiParam | 272–328 | 结果显隐、拟合点显示、拟合点 OK/NG 颜色 |
| tagBaseRoughCornerCircleSearchSearchGuiParam() | 292–318 | 缺省值 |
| tagBaseRoughCornerCircleSearchSearchGuiParam::GetSearchToolType | 320–323 | 同上 |
| struct tagBaseRoughCornerCircleSearchTrainResult | 331–380 | 模板原点、清晰度、训练图上两条线端点、圆心半径 |
| tagBaseRoughCornerCircleSearchTrainResult() | 348–370 | 全 0，清晰度 1.0 |
| tagBaseRoughCornerCircleSearchTrainResult::GetSearchToolType | 372–375 | 同上 |
| class CBaseRoughCornerCircleSearchTool（声明） | 384–589 | 角+圆组合定位工具类声明，实现见 search-04 |

---

## 工作原理

### 1. 工具是什么、用在哪
“基础组合粗定位工具”（类型 301）= 同一张图里两套独立的模板匹配：**工具 0**（UI 称“粗定位1”）与**工具 1**（“粗定位2”），每套可选**几何定位** scQuickSearchTool（索引 0）或**区域定位** scPatternSearchRot（索引 1）；工具 0 还可附加**两条找线**求交点，用角点替代工具 0 的点。四种组合 × 三种输出模式共 12 个搜索函数。

现场用途（XYD 折弯检测）：`vsXYDVisionAlign.cpp:586-592` 取结果 0 的 `Aux[0]` 作目标 Mark、`Aux[1]` 作对象 Mark；即一张图同时测“基准边”与“被折弯件边”两点。真实模板 `WS2/Jobs/001/InspectModels/Pos0_M0、Pos1_M0`：区域+区域、CombineResult=0、未启用找线、FixWithSearch1=0、相机 1280×1024、CoarseScale=5（1/16 金字塔）、Accuracy=2（Fine）、角度 ±5°、AcceptScore 0.8；工具 1 搜索框为整幅图；训练清晰度 57.8/141.9（Pos0）。

### 2. 工具索引 `m_nBaseSearchToolIndex` 状态机
基类缺省 -1（BaseSearchTool.cpp:25）；编辑对话框切页签时改写（DlgBaseCombineRoughSearchTool.cpp:833 设 1，DlgBaseCombineRoughInspectTool.cpp:422 设 2），对话框确认/关闭时 `DlgSearch.cpp:1123` 等处复位为 -1。

| 索引 | Train()（3530） | Search()（8307） | IsTrained()（3698） | UpdateTrainGuiDisplay 显示 |
|---|---|---|---|---|
| -1（运行时） | 返回 false | 组合搜索 | false | 两套 + 找线 |
| 0（工具 0 页） | 按 tmp 工具 0 类型 Quick/Pattern 训练 | 单工具 0 搜索 | 工具 0 任一标志 | 工具 0 + 找线 |
| 1（工具 1 页） | 工具 1 训练 | 单工具 1 搜索 | 工具 1 任一标志 | 工具 1 |
| 2（检测页） | 直接 true | 组合搜索（同 -1） | false | 无 |

`SetTrainState(b)`（3724）：索引 0 置 QuickOK/PatternOK/LineOK，索引 1 置 QuickOK1/PatternOK1。

### 3. 参数、缺省与持久化键（Model.xml）
文件组：`Model.xml`、`Model.bmp`（训练全图）、`Mask.bmp`（工具 0 掩膜，启用时）、`Mask1.bmp`、`Model.ptq|Model.pts`（工具 0 几何/区域模型二进制）、`Model1.ptq|Model1.pts`（9006–9196，8700–9004）。XML 根 `<Config>`：`ToolType=301` → `CamParam{CamHeight,CamWidth}` → `TrainDataParam` → `TrainGuiParam` → `SearchDataParam` → `SearchGuiParam`（空）→ `TrainResult`。浮点一律 `%f`（6 位小数），整型/布尔 `%d`。

**TrainDataParam**（15–95）：`ImageChannel`、`BaseRoughSearchToolIndex`(0 几何/1 区域)、`CoarseScale`(1..6 = 1,1/2..1/32)、`Accuracy`(1 VeryFine/2 Fine/4 Coarse)、`AngleLow/AngleHigh`(度)、`CycleNumber`、`Grau`(颗粒度)、`NoiseThre`、`LengthThre`、`MaskEnable`；再一套带 `1` 后缀；最后 `bEnableFindLine`。工具构造（1472–1494）缺省：掩膜关、索引 0、Grau/Noise/Length 取 Quick 库缺省、Accuracy/CoarseScale 取 Pattern 库缺省、角度 ±10°、周期 1（结构体缺省 Grau 2.0、Noise 10、Length 20、CoarseScale1、AccuracyFine 见 search-02）。

**TrainGuiParam**（281–439）：`PatternTrainRect{OriginX,OriginY,SizeX,SizeY}`、`QuickTrainAffineRect{CenterX,CenterY,XLength,YLength,XRotation,Skew}`（角度存**弧度**）、`SearchRect{Origin*,Size*}`、`ModelPoint{CenterX,CenterY,ModelPointVisible}`、`SecondModelPoint{CenterX,CenterY,SecondModelPointVisible}`；工具 1 一套：父键与**子键都加 1**（如 `PatternTrainRect1/OriginX1`）；然后 `LineParam0/LineParam1`（每条找线：nCaliperNum、dStartX/Y、dEndX/Y、dProjectLength、dSearchLength、dContrastThreshold、lFilterSize、nOutLinePrecent、bSortByScore、bOneEdge、nEdgePolarity1/2、dSearchDirection(弧度)、MaskParam；序列化在头文件，search-02）。训练框/搜索框“可见性”标志不持久化。

**SearchDataParam**（829–925）：`SearchNum`、`EnableSharpScore`、`SharpThre`、`AcceptScore`、`AngleLow/High`、`SizeLow/High`、`CoordSortEnable/Method/OrderX/OrderY/Gap`，带 1 后缀一套；`CombineResult`(=m_nCornerResult，0/1/2)、`MarkDistance`、`PixelRatio`、`MaxDistance`、`MinDistance`、`FixWithSearch1`（20250925 新增，读取时缺省 FALSE，1174–1182）。工具构造缺省（1511–1538）：个数 1、清晰度关/0.5、角度 ±5°、缩放 1..1、分数 0.8、排序关/XOnly/升序/间隔 64。枚举：`SortOrder` eDescending=0、eAscending=1；`CoordSortMethod` XOnly=0、YOnly、XFirst、YFirst（svDef.h）。

**TrainResult**（1197–1230）：`ModelX/Y`（工具 0 模板原点）、`SecondModelX/Y`（工具 0 第二参考点，训练图绝对像素坐标）、`Sharpness`，再一套 `*1`。

### 4. 训练流程
共同前置：`UpdateTrainGuiData(true)` 把 GUI 拉进 tmp；训练图像素大小 ≠1（彩色）时用基类 `GetProcessImage(&m_tmpTrainDataParam, …)` 按 ImageChannel 转 8 位灰度，掩膜同转（2753–2769）。掩膜启用时先从编辑器取掩膜。

**几何训练 QuickToolTrain**（2715–2857）：
1. `SetGranularity(Grau)`、`SetNoiseThre(NoiseThre)`（形参 unsigned char，long 被截断）、`SetLengthThre(LengthThre)`，任一失败 → -1。
2. `Train(img[,mask], QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)`，失败 → 刷新显示、-1。
3. 清晰度：`scImageSharpness::Execute(img, 仿射框外接矩形, S)`；失败则 S=1。库注释：方差法，0~1000，>80 视为清晰。
4. `ModelX/Y = GetModelOrigin()`；`SecondModelX/Y = Aux0ModelPoint`（GUI 原值，不经变换）。
5. 提交：QuickOK=true，tmp→已提交（图像、掩膜、TrainData、TrainGui、TrainResult）。
6. 若 `m_bEnableFindLine` → `LineToolTrain()`，失败直接 return false（但 QuickOK 已是 true）。

**区域训练 PatternToolTrain**（2859–3017）：`SetDofRotateCycle(CycleNumber)`、`SetAccuracy`、`SetCoarsestScale`；角度：若 |Low−High| < DBL_EPSILON → `SetDofNominalRotate(Low)`，否则 `SetDofZoneRotate(Low, High, 360°)`；**区域定位的角度范围只在训练时设定，搜索参数里的 AngleLow/High、SizeLow/High 对区域工具无效**。`Train(img[,mask], ModelPoint, &PatternTrainRect)`；清晰度在 PatternTrainRect 上算；`ModelX/Y = GetPatternOrigin()`。失败码全部 -11。

工具 1 的 `QuickToolTrain1`/`PatternToolTrain1`（3019–3294）同构，写 `*1` 字段、Mask1，不训练找线；失败码沿用 -1/-11（非 -21/-31）。

**找线训练 LineToolTrain**（3296–3411）：对 i=0,1 用 `m_tmpTrainGuiParam.m_FindLineParam[i]` 配置 scFindLine：卡尺数、掩膜、`SetCaliperParams(num, 搜索方向, 搜索长度, 投影长度)`、起止点、`SetOutLinePrecent(nOutLinePrecent, eRansacRobust)`、按分数排序；`bOneEdge==false` → 双边缘 `SetCaliperProperty(对比度, 极性1, 极性2, 滤波)`，否则单边缘 `(对比度, 极性1, 滤波)`。`Execute(img, lineSeg, rms)` 失败 → `-91-i`。两线 `sfInterSectLineLine` 求交，失败/不相交/无点 → -95。成功置 LineOK 并提交 tmp。

### 5. 搜索公共步骤
- 几何：`SetNumToFind(N)`、`SetAcceptThreshold(score)`、`SetDofZoneRotate(Low°, High°, 360°)`、`SetDofNominalSize(1.0)`、`SetDofZoneSize(SizeLow, SizeHigh, 5)`（3835–3868）。
- 区域：`SetAcceptNum(N)`、`SetAcceptScore(score)`——库内把混淆阈值设为 score、**接收阈值设为 0.9·score**（svPatternSearchRot.h:102）。
- 彩色图先灰度化；ROI 为已提交的 `m_TrainGuiParam.m_SearchRect`（轴对齐 scRect）。
- 执行失败或结果数 ≤0 → 返回 false 并置错误码。
- 若启用坐标排序 → `SortByCoordXY(gap, method, orderX, orderY)`。
- **清晰度过滤**：启用时 r = S_search(匹配外接矩形) / S_train；r < SharpThre 则 `continue` 跳过该候选；清晰度计算失败则**不过滤**。
- 参数取值来源：搜索参数用 `m_tmpSearchDataParam`（当前编辑值），ROI/第二参考点/清晰度基准/找线开关用已提交的 `m_TrainGuiParam`/`m_TrainResult`/`m_TrainDataParam`；成功结束才 `m_SearchDataParam = m_tmpSearchDataParam`。

**第二参考点变换**（3956–3960）：设结果位置 P、旋转 θ（弧度，`scRadian(GetRotate())`，GetRotate 返回 scDegree）、模板原点 M、训练时第二点 A：
  T = P − R(θ)·M，A' = R(θ)·A + T，R(θ) = [[cosθ, −sinθ],[sinθ, cosθ]]。
即把训练时“原点在 M、角度 0”的刚体搬到搜索结果上。

**单工具搜索**（QuickToolSearch 等，3827–4422）：遍历前 min(结果数, 50) 个候选，只画匹配框、十字、第二点十字（工具 0 启用找线时还跑 LineToolSearch），**从不往 m_SearchResultArray 写结果**，返回 true——只服务编辑页的“试搜索”。

### 6. 组合输出模式（SearchDataParam.CombineResult = m_nCornerResult）
`Search()`（8307–8515）：先 `ClearResult()`、错误码清 0；索引 -1 或 2 时按（已提交的）两工具类型 ×（tmp 的）CombineResult 分派；组合不匹配（如 CombineResult=3）返回 false 且错误码保持 0。所有组合函数**只取每个工具排序后的第 1 个候选**（`i<1`，SearchNum>1 只影响排序与候选池）。

**模式 0 “定位”**（Base*Search，4425/5453/6430/7394）：
1. 工具 0 在 SearchRect 搜索 → P1；记匹配区到 `m_vTrainSearchRect[0]`；若 FixWithSearch1 → 用 P1 修正工具 1 搜索框（第 7 节）；若启用找线 → LineToolSearch 得角点 C。
2. 工具 1 在“检查框”搜索 → P2；匹配区追加到 `m_vTrainSearchRect[1]`。
3. 输出一条结果：`m_dPosX/Y = P1`（即使有角点也仍是 P1）；`Aux[0] = C（找线有效）否则 P1`；`Aux[1] = P2`；`m_dAngle = deg(Norm(atan2(Aux1.y−Aux0.y, Aux1.x−Aux0.x)))` ∈ [0,360)（图像坐标，y 向下）；**m_dScore 不赋值（=0）**；找线有效时 `m_vLineSearchResult` 放两条线段端点；`m_vLineSegSearchResult` 放 Aux0→Aux1 线段。
4. 结果先 push 进数组，再做距离检测（第 9 节）。

**模式 1 “检测”**（Base*Inspect，5139/6126/7098/8025）：工具 0 定位，工具 1 只验证“在预期位置附近找得到”。输出 = 工具 0 的 `Pos、Angle(度)、Score`；`Aux[0]` = 工具 0 第二参考点 A'（仅当 `m_TrainGuiParam.m_bAux0ModelPointVisible`）；`Aux[1]` 不写（0）；`m_vTrainSearchRect`=[工具 0 匹配区]，`m_vACFSearchRect`=[工具 1 匹配区，m_bFindRect=TRUE]。工具 1 失败 → -21/-31。

**模式 2 “返回粗定位2结果”**（Base*Search2，4809/5815/6785/7728）：工具 1 在检查框里搜索，输出 = 工具 1 的 `Pos、Angle(度)、Score`；`Aux[0]` = 工具 1 第二参考点（仅当 `m_bAux0ModelPointVisible1`）；`m_vACFSearchRect`=[工具 0 匹配区]，`m_vTrainSearchRect`=[工具 1 匹配区]（两者 m_bFindRect 都为 TRUE，因复用同一变量）。

模式 1/2 若工具 0 首个候选被清晰度跳过，循环结束、数组为空 → 返回 false 但**错误码仍为 0**。

### 7. 工具 1 搜索框（“检查框”）的三种来源
1. 缺省：`CheckToolSearchRectTransform = m_TrainGuiParam.m_SearchRect1`（固定框）。
2. FixWithSearch1=TRUE：`TransferCheckSearchToolSearchRect(P1, M0, θ, rect)`（9945–9997）把框四角 p 变成 p' = R(φ)(p − M0) + P1 后取轴对齐外接矩形。**缺陷**：调用方传入弧度 θ，函数内 `scDegree dAngle = scDegree(dRotation)` 把弧度数当度数，再经 `cos(scRadian)` 隐式换算（svAngle.h:124-127,192），实际 φ = θ·π/180——旋转几乎被忽略，等价于“按 P1−M0 平移”。
3. 仅 `BaseQuickQuickInspect`（5330–5360）真正用“预测框”：工具 1 训练仿射框中心 c 映射为 c' = R(θ)(c − M0) + P1，长宽各 ×1.5、旋转 = 训练旋转 + θ、斜切不变，取外接矩形搜索（此处弧度正确）。其余 5 个 Search2/Inspect 函数也算了同样的 1.5 倍框（区域工具用训练 scRect 中心、宽高 ×1.5、旋转 θ、斜切 0），但**搜索仍用第 1/2 种框**，Inspect 只把 1.5 倍框画出来——显示与实际不一致。

### 8. 找线角点 LineToolSearch（3413–3501）
前提 `m_bLineTrainOK`，否则 -96。T = P − R(θ)·M（P、θ、M 来自工具 0 结果与模板原点），两条找线起止点 Q → R(θ)Q + T（取已提交 `m_TrainGuiParam` 的起止点，卡尺属性取 `m_tmpTrainGuiParam`）；逐条 Execute，失败 `-91-i`；画两条直线；`sfInterSectLineLine` 成功且有点即取第 1 个交点（**不检查 bIntersect 标志**，训练时检查），失败 -95；画交点十字；回填 `CornerResult{Line[2], CrossPoint, bValid=true}`。启用找线时工具 0 的结果十字不画。

### 9. Mark 距离检测（模式 0）
`m_dCurDistance` 先清 0；若 `MarkDistance`：d = |P1P2|（`sfDistancePoint2Point`，用原始 P1 而非角点）× PixelRatio；`m_dCurDistance = atof(Format("%.3f", d))`（3 位小数四舍五入）；若 d > MaxDistance 或 d < MinDistance（用未取整的 d 比较）→ -41、return false。缺省关、比例 1.0、范围 [0,10]。

### 10. 错误码（GetResultErrInfo 10005–10134，格式 `Err:%d` + 文本）
| 码 | 含义 | 设置点 |
|---|---|---|
| -1 / -2 | 工具 0 几何 搜索/训练失败、未训练 | 2732,3831,4429… |
| -11 / -12 | 工具 0 区域 失败、未训练 | 2877,3997,6789… |
| -21 / -22 | 工具 1 几何 失败、未训练 | 4149,4142… |
| -23 / -33 | 几何2/区域2 检测 NG | **本文件从未设置** |
| -31 / -32 | 工具 1 区域 失败、未训练 | 5506,5463… |
| -41 | Mark 距离超限 | 4795 等 |
| -91 / -92 | 找线 1/2 失败 | 3386,3468 |
| -95 | 求交点失败 | 3399,3488 |
| -96 | 找线未训练 | 3417 |
英文分支（m_iLanguage=0）没有 -9x 文本；基类缺省语言 1（中文）。

### 11. 加载/保存/克隆
- `LoadModelFromFile`（8700–9004）：目录去尾反斜杠、校验存在；严格读 XML（`LineParam0/1`、`bEnableFindLine`、`CombineResult` 等新键缺失即整体失败）；读 Model.bmp、按 MaskEnable 读 Mask/Mask1；按两工具类型读 `.ptq/.pts`；tmp 与已提交参数同时赋值；**四个模型标志和找线标志全部置 true**；推 GUI。
- `SaveModelToFile`（9006–9196）：目录不存在则建；保存**已提交**参数；掩膜仅在启用且有效时写。
- `LoadModelTrainPatternImage`（8537–8697）：只读 TrainData/TrainGui，按工具 0 类型裁出几何仿射框外接矩形或区域框。
- 拷贝构造/赋值（1564–2067）：重建 GUI、新 GUID；拷参数/图像/标志；先对**源对象**执行 `UpdateSearchGuiData(true)/UpdateTrainGuiData(true)`（有副作用），再 Set* 源的 tmp；只拷与类型索引对应的 Quick 或 Pattern 模型；找线工具对象不拷（搜索时由参数重配，无影响）。运行时由 `vsBaseVisionAlign.cpp:41434` 克隆使用。

### 12. GUI 细节（复刻界面时参考）
缺省图元：训练框中心 (350,240) 100×100；搜索框中心 (350,240) 652×380；参考点 (350,240) 40×40；第二参考点 (200,240)、工具 1 的 (300,240)；找线 i 起点 (200+50i, 300+50i)、终点 (200+50i, 150+50i)，卡尺 20 个、方向 90°、搜索长 50、投影长 5（1401–1416）。训练色蓝、搜索色绿、结果十字红。图元键 = GUID 前缀 + `_PatternTrainRect`/`_QuickTrainRect`/`_FindLine1..2`/`_ModelPoint`/`_SecondModelPoint`/`_SearchRect`（工具 1 加 `1`），掩膜键 `_EditMask`/`_EditMask1` 不带前缀。`SetGuiByCam`（9468–9529）按新旧分辨率比例缩放所有训练图元（参考点十字的高也按宽比例缩放，保持方形）。

### 13. BaseRoughCornerCircleSearchTool.h（角+圆组合工具声明）
- 训练 Data（20–105）：粗定位索引、掩膜、区域参数（CoarseScale1/AccuracyFine/±10°/周期 1）、几何参数（Grau 2.0/Noise 10/Length 20）；找线 ×2：局外点数 10、对比度 10.0、滤波半宽 1、极性 eDontCare、双边缘 false、按分数排序 true、拟合点序号 0，`m_bLineParaSame=false`；找圆 ×1：同样一组缺省，`m_bCircleParaSame=true`。
- 训练 Gui（108–207）：训练/搜索框、参考点；找线 ×2：卡尺 20、起止点缺省都 (100,100)（零长度线）、投影 20、搜索 100、方向 π/2、掩膜数据/掩膜开关/卡尺可见；找圆 ×1：圆心 (200,200)、半径 100、起始 0、跨度 2π、eInward、卡尺 20、投影 20、搜索 100。
- 搜索 Data（210–269）：与组合工具单套一致（个数 1、0.5、0.8、±5°、1..1、排序 XOnly 升序 64）；夹角判定字段整段注释。
- 搜索 Gui（272–328）：各显隐 true、拟合点不显示、拟合点 OK 色黄 RGB(255,255,0)、NG 色红。
- 训练结果（331–380）：模板原点、清晰度 1.0、两条线端点、圆心与半径。
- 类（384–589）：私有训练 `QuickToolTrain/PatternToolTrain/BaseToolTrain/LineToolTrain/CircleToolTrain`；搜索 `BaseQuickToolSearch/BasePatternToolSearch/BaseCornerCircleToolSearch/QuickToolSearch/PatternToolSearch/BaseToolSearch/CornerToolSearch/CircleToolSearch`；辅助 `FindLineUseMidPoint`（找线中点作辅助点）、拟合点显示；成员 scFindLine[2]、scFindCircle[1]；拟合点图元数组每条 4096 个。行为细节见 search-04。

---

## 接口与调用关系

本范围调用：
- 算法库：`scQuickSearchTool`（SetGranularity/SetNoiseThre/SetLengthThre/Train/SetNumToFind/SetAcceptThreshold/SetDofZoneRotate/SetDofNominalSize/SetDofZoneSize/Execute/GetResult/GetModelOrigin/SortByCoordXY/GetTrainAffineRectRegion/GetTrainRectRegion/GetTrainFeatures*/GetTrainModelImage/Load|SaveTrainModelToBinaryFile，svQuickSearch.h）；`scPatternSearchRot`（SetDofRotateCycle/SetAccuracy/SetCoarsestScale/SetDofNominalRotate/SetDofZoneRotate/Train/SetAcceptNum/SetAcceptScore/Execute/GetPatternOrigin/GetTrainRectRegion/GetPatternImage，svPatternSearchRot.h）；`scFindLine`（svFind.h）；`scImageSharpness`；`sfInterSectLineLine`、`sfDistancePoint2Point`；`scLineSeg::GetRotation().Norm()`；`scAffineRect::BoundingBox`；`cpImage::GetSubImage`；`scDIB`；`vcXMLConfigurator`。
- 基类：`CBaseSearchTool::GetProcessImage`（BaseSearchTool.cpp:167）、`CreateGUID`、`FindLineParam::Save/LoadModelFromFile`（BaseRoughCombineSearchTool.h，search-02）。

谁调用本范围：
- 工厂/克隆：`vsBaseVisionAlign.cpp:41308`（new）、`:41434`（拷贝构造）。
- XYD 折弯检测：`vsXYDVisionAlign.cpp:586-592`、`vsXYDVisionAlign_Ex.cpp:1373-1382` 取 `GetResult(0)` 的 `Aux[0]`→目标 Mark、`Aux[1]`→对象 Mark；`vsXYDVisionAlign_Ex.cpp:1934-1941` 手动选点分支里**反过来** `Aux[0]`→对象、`Aux[1]`→目标（交由 process 分片核对）；`:1983` 以“基准模板是组合工具”判定为边检。
- 编辑界面：`DlgBaseCombineRoughSearchTool.cpp`、`DlgBaseCombineRoughInspectTool.cpp`、`DlgBaseQuickTool.cpp:419`、`DlgBasePatternTool.cpp:414`（ui-search-01/02）；`DlgSearch.cpp` 复位工具索引为 -1；`DlgSearchToolModelLibrary.cpp:2336`、`VisionAlignGui.cpp:719`（名称显示）。

---

## 复刻要点

1. **折弯检测必须用模式 0**：只有模式 0 同时写 `Aux[0]`（工具 0 点或角点）与 `Aux[1]`（工具 1 点）；模式 1/2 的 `Aux[1]` 恒为 0，`Aux[0]` 还受“第二参考点可见”开关控制。下游 XYD 只读 Aux0/Aux1，不读 Pos/Angle。
2. 模式 0 的 `m_dPosX/Y` 永远是工具 0 原始点（不是角点），`m_dAngle` 为 Aux0→Aux1 方向角（度，[0,360)，图像坐标），`m_dScore=0`。模式 1/2 的角度是匹配器输出的度数（在搜索角度范围内，可为负）。
3. 只取排序后的首个候选；清晰度过滤用“搜索/训练”比值；计算失败不过滤。
4. 区域定位角度范围在**训练时**固化（相等则 Nominal），接收阈值 = 0.9×AcceptScore；几何定位每次搜索设角度（dup 360°）、缩放（nominal 1.0，dup 5）。
5. 第二参考点、找线搬移、检查框修正统一用 T = P − R(θ)M 的刚体模型（训练姿态视为角度 0）。
6. FixWithSearch1 的原版行为是“几乎纯平移”（弧度当度数的缺陷）。若要求数值与 BetterVision 一致，需按 φ = θ·π/180 复刻；若修正为真实旋转，要告知用户这是行为变化（大角度时检查框位置不同）。
7. 距离检测：像素距离 × PixelRatio，3 位小数存 `m_dCurDistance`，用未取整值比较，越界 -41；**结果已入数组后才判**，失败时 GetResultNum 仍为 1。
8. 错误码数值需原样（下游按码映射文本/日志），包括不一致的 -32/-22 用法（见缺陷）。
9. Model.xml 键名、嵌套、`%f` 格式、`*1` 子键后缀、文件名（Model.ptq/pts、Model1.*、Mask.bmp、Mask1.bmp）原样兼容才能直接读现场模板；`FixWithSearch1` 缺失容错，其余缺失整体失败。
10. 加载模板后全部训练标志为 true，训练图不重新训练（模型来自二进制文件）——Quartz 读入时要能直接用 `.pts/.ptq` 等价物，或在加载时用 Model.bmp + 训练参数重新训练（需评估一致性）。

---

## 疑点与缺陷

1. **角度单位错误**：`TransferCheckSearchToolSearchRect`（9956）把弧度包成 scDegree，旋转被缩小 57.3 倍，检查框跟随只剩平移。
2. **BasePatternPatternSearch2 用错旋转**（7964）：工具 1 第二参考点用了工具 0 的旋转 `tmpPatternResult` 而非 `tmpPatternResult1`。
3. **清晰度跳过不报错**：模式 0 中工具 0/1 首个候选被清晰度过滤后，P1/P2 保持 (0,0) 仍输出结果并返回 true（4585、4703 等）；模式 1/2 返回 false 但错误码 0。
4. 模式 0 先 push 结果再做距离判定（4773–4798），失败时数组里留着结果。
5. 错误码不一致：`BasePatternQuickSearch` 工具 0 区域未训练给 -32（6434，应 -12）；`PatternToolSearch1` 未训练给 -22（4298，应 -32）、失败给 -21（应 -31）；`QuickToolTrain1/PatternToolTrain1` 失败给 -1/-11；GetProcessImage 失败码各函数不同；-23/-33 定义了从未设置。
6. 检测/模式 2 中计算的 1.5 倍预测框是死计算（仅 QuickQuickInspect 使用），Inspect 却把它画出来，与实际搜索框不符。
7. `bOneEdge` 语义存疑：GUI 接口形参名为 `bOneEdgeOrTwoEdge`（svGuiFindLine.h:151），被注释掉的旧代码称其为 `bTwoEdge`（3335），而这里 `!bOneEdge` 才配置双边缘——可能取反，需对照 UI 验证。
8. 训练找线失败时 `QuickToolTrain/PatternToolTrain` 返回 false，但模型标志已置 true（2841/2999）。
9. `IsTrained()` 在运行索引 -1/2 时恒为 false（3714）。
10. `SetGuiByCam`（9471）用 `||`：只要宽或高之一差 <10 就不缩放，应为 `&&`。
11. 拷贝构造类型不符时直接 return（1566–1569），成员指针未初始化，析构 ClearAllGui 有崩溃风险。
12. 拷贝构造/赋值对源对象调用 `UpdateTrainGuiData(true)`，会用源 GUI 覆盖源 tmp 参数（副作用）；赋值运算符不拷 `m_ImageTrainResult*`。
13. 掩膜图元键 `_EditMask` 无 GUID 前缀，同一显示里多个工具实例会互相覆盖。
14. LineToolSearch 卡尺属性取 tmp 参数、起止点取已提交参数（3434 vs 3459），编辑未训练时两者不一致。
15. 模板加载对旧模板不向后兼容：`LineParam0/1`、`bEnableFindLine`（20260303 新增）缺失即失败；`m_FindLineParam[i].LoadModelFromFile` 返回值被忽略（817）。
16. 注释与实现不符：Load/Save 注释写 `ModelImage.bmp/Pattern.ptq/MaskImage.bmp`，实际是 `Model.bmp/Model.ptq/Mask.bmp`（8703–8707、9010–9013）。
17. `LoadModelTrainPatternImage` 的 `case 2`（8677）对工具类型索引不可达；`TransformPos` 空实现。
18. 头文件 CornerCircle：找线起止点缺省同为 (100,100)（零长度）；`m_bLineParaSame=false` 与 `m_bCircleParaSame=true` 缺省不对称。
19. 样例模板 `CoordSortOrderX/Y=0`（eDescending）与构造缺省 eAscending 不同，说明界面或旧版本改写过，复刻时以文件值为准。
