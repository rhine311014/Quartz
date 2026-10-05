# search-10 基础矩形定位工具 CBaseRoughRectSearchTool（粗定位 → 四条找线 → 角点/中点 + 粗定位检查）与 BaseRoughSearchTool.h

> 范围：`VisionASM10/BaseRoughRectSearchTool.cpp` 全文 1–10469 行（98 个函数，已逐段读完）；`VisionASM10/BaseRoughSearchTool.h` 全文 1–357 行。
> 两个文件不是一对：cpp 实现的是 `CBaseRoughRectSearchTool`（工具类型 105「基础矩形定位工具」），它的头文件 `BaseRoughRectSearchTool.h` 在 search-09；本分片的 `BaseRoughSearchTool.h` 声明的是 `CBaseRoughSearchTool`（类型 101「基础粗定位工具」），实现在 `BaseRoughSearchTool.cpp`（search-11）。两者都在 `VisionASM.vcxproj:170-171,403-404` 中参与编译。
> 为看懂字段，额外读了 `BaseRoughRectSearchTool.h`（全文）、`BaseSearchTool.h:40-354`、`BaseSearchTool.cpp:167-206`、`Include/svDef.h` 的枚举、`svQuickSearch.h / svPatternSearchRot.h / svFind.h` 的接口签名，只用于解释，不算覆盖。

## 覆盖清单

### BaseRoughSearchTool.h（类型 101 的声明，函数体都在 search-11）

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `#include "BaseSearchTool.h"` 和被注释掉的 sv* include | 1–9 | 依赖基类头；sv 头改由 stdafx 统一引入 |
| struct `tagBaseRoughSearchTrainDataParam`（`CBaseRoughSearchTrainDataParam`） | 15–56 | 训练参数：粗定位工具索引、掩模、Pattern 层次/精度/角度/周期、Quick 颗粒度/噪声/长度阈值 |
| `tagBaseRoughSearchTrainDataParam::tagBaseRoughSearchTrainDataParam()` | 31–46 | 缺省：索引 0、CoarseScale1、AccuracyFine、角度 ±10°、周期 1、Grau 2.0、Noise 10、Length 20、DlgGUIMask=true |
| `tagBaseRoughSearchTrainDataParam::GetSearchToolType()` | 48–51 | 返回 `eBaseRoughSearchTool`(101) |
| struct `tagBaseRoughSearchTrainGuiParam`（`CBaseRoughSearchTrainGuiParam`） | 59–99 | 训练 GUI：Pattern 训练矩形、Quick 仿射矩形、搜索矩形、参考点、第二参考点 Aux0、两个 FixedPosMode |
| `tagBaseRoughSearchTrainGuiParam::tagBaseRoughSearchTrainGuiParam()` | 78–89 | 参考点可见、Aux0 不可见、区域/搜索框/轮廓可见、两个固定点模式都是 eAnyPoint(1) |
| `tagBaseRoughSearchTrainGuiParam::GetSearchToolType()` | 91–94 | 返回 101 |
| struct `tagBaseRoughSearchSearchDataParam`（`CBaseRoughSearchSearchDataParam`） | 102–149 | 搜索参数：个数、清晰度、接收分、角度/缩放范围、坐标排序 |
| `tagBaseRoughSearchSearchDataParam::tagBaseRoughSearchSearchDataParam()` | 121–139 | 缺省：个数 1、清晰度关/0.5、分数 0.8、角度 ±5°、缩放 1~1、排序关/XOnly/升序/间隔 64 |
| `tagBaseRoughSearchSearchDataParam::GetSearchToolType()` | 141–144 | 返回 101 |
| struct `tagBaseRoughSearchSearchGuiParam` | 152–171 | 搜索结果矩形 / 参考点是否可见 |
| `tagBaseRoughSearchSearchGuiParam::tagBaseRoughSearchSearchGuiParam()` | 157–161 | 两者都可见 |
| `tagBaseRoughSearchSearchGuiParam::GetSearchToolType()` | 163–166 | 返回 101 |
| struct `tagBaseRoughSearchTrainResult` | 174–203 | 训练结果：ModelX/Y、SecondModelX/Y、模板清晰度 |
| `tagBaseRoughSearchTrainResult::tagBaseRoughSearchTrainResult()` | 184–193 | 坐标清零、清晰度 1.0 |
| `tagBaseRoughSearchTrainResult::GetSearchToolType()` | 195–198 | 返回 101 |
| class `CBaseRoughSearchTool : CBaseSearchTool`（声明） | 207–356 | 公有虚接口与 Rect 版基本相同；私有有 Quick/Pattern/Fix 三种训练和搜索，外加 Show* 三种显示；成员有 `m_PatternSearchTool`、`m_QuickSearchTool`、各 GUI 对象、`m_GuiSearchResult*[MAXRESNUM]` |
| 各结构体的 `SaveModelToFile/LoadModelFromFile` 声明 | 53–54, 96–97, 146–147, 168–169, 200–201 | 实现在 BaseRoughSearchTool.cpp（search-11） |

### BaseRoughRectSearchTool.cpp（类型 105 的实现）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| `CBaseRoughRectSearchTrainDataParam::SaveModelToFile` | 15–127 | 训练 Data 参数写入 XML（主粗定位、4 条找线、检查工具 1） |
| `CBaseRoughRectSearchTrainDataParam::LoadModelFromFile` | 129–380 | 严格逐键读回，缺一个键就整体失败 |
| `CBaseRoughRectSearchTrainGuiParam::SaveModelToFile` | 382–579 | 训练区域、搜索区域、参考点、4 条找线的卡尺几何和掩模，以及检查工具 1 的区域 |
| `CBaseRoughRectSearchTrainGuiParam::LoadModelFromFile` | 581–1026 | 同上读回 |
| `CBaseRoughRectSearchSearchDataParam::SaveModelToFile` | 1028–1121 | 搜索参数、角点输出模式、检查工具 1 的搜索参数 |
| `CBaseRoughRectSearchSearchDataParam::LoadModelFromFile` | 1123–1378 | 读回 |
| `CBaseRoughRectSearchSearchGuiParam::SaveModelToFile` | 1380–1400 | 只存每条线的 ShowFitPoint 和 SearchShowMode |
| `CBaseRoughRectSearchSearchGuiParam::LoadModelFromFile` | 1402–1438 | 读回 |
| `CBaseRoughRectSearchTrainResult::SaveModelToFile` | 1440–1487 | 训练结果：参考点、清晰度、4 条训练线段、检查工具 1 的参考点和清晰度 |
| `CBaseRoughRectSearchTrainResult::LoadModelFromFile` | 1489–1593 | 读回 |
| `CBaseRoughRectSearchTool::CBaseRoughRectSearchTool()` | 1595–1871 | 默认构造：GUI 默认几何、语言标签、GUID，并用 sv 工具的当前值初始化参数 |
| `CBaseRoughRectSearchTool::CBaseRoughRectSearchTool(CBaseRoughRectSearchTool&)` | 1873–2118 | 拷贝构造：重建 GUI 后复制参数、图像、标志，按索引复制已训练的 sv 工具 |
| `CBaseRoughRectSearchTool::operator=` | 2120–2375 | 赋值，逻辑同拷贝构造（少拷两张训练结果图） |
| `CBaseRoughRectSearchTool::~CBaseRoughRectSearchTool` | 2377–2382 | 清 GUI 和结果 |
| `CBaseRoughRectSearchTool::GetSearchToolType` | 2385–2388 | 返回 105 |
| `CBaseRoughRectSearchTool::SetDisplay` | 2391–2413 | 绑定主显示控件，把两个 GUI 显示标志清成 FALSE，然后刷新 |
| `CBaseRoughRectSearchTool::GetDisplay` | 2416–2419 | 取显示控件 |
| `CBaseRoughRectSearchTool::SetTrainResultDisplay` | 2422–2435 | 绑定右侧训练结果小窗 |
| `CBaseRoughRectSearchTool::GetTrainResultDisplay` | 2438–2441 | 取 |
| `CBaseRoughRectSearchTool::SetTrainResultDisplay1` | 2444–2457 | 绑定检查工具 1 的训练结果小窗 |
| `CBaseRoughRectSearchTool::GetTrainResultDisplay1` | 2460–2463 | 取 |
| `CBaseRoughRectSearchTool::SetGuiKeyText` | 2466–2481 | 改 GUI 键前缀（空串或与原值相同时拒绝） |
| `CBaseRoughRectSearchTool::GetGuiKeyText` | 2484–2489 | 取键前缀 |
| `CBaseRoughRectSearchTool::ShowTrainGui` | 2492–2499 | 设置训练 GUI 显示标志并刷新 |
| `CBaseRoughRectSearchTool::ShowTrainResultGui` | 2502–2505 | 空实现，返回 false |
| `CBaseRoughRectSearchTool::ShowSearchResultGui` | 2508–2515 | 设置结果 GUI 显示标志并刷新 |
| `CBaseRoughRectSearchTool::UpdateTrainGuiDisplay` | 2518–2762 | 按当前标签页决定哪些训练框 / 找线 / 掩模 / 轮廓可见，并挂到显示容器 |
| `CBaseRoughRectSearchTool::UpdateSearchResultGuiDisplay` | 2764–2900 | 按可见性挂上所有结果图元（矩形、十字、交点、直线、线段、拟合点） |
| `CBaseRoughRectSearchTool::UpdateGuiDisplay` | 2902–2913 | 刷新训练、结果和两个掩模 |
| `CBaseRoughRectSearchTool::SetTrainDataParam` | 2916–2931 | 校验类型后整体拷到 tmp |
| `CBaseRoughRectSearchTool::GetTrainDataParam` | 2934–2949 | 取 tmp |
| `CBaseRoughRectSearchTool::SetTrainGuiParam` | 2952–2969 | 拷到 tmp 并推送到 GUI |
| `CBaseRoughRectSearchTool::GetTrainGuiParam` | 2972–2989 | 先从 GUI 回读，再取出 |
| `CBaseRoughRectSearchTool::SetTrainImage` | 2992–2997 | 设训练图 |
| `CBaseRoughRectSearchTool::GetTrainImage` | 3000–3005 | 取训练图 |
| `CBaseRoughRectSearchTool::SetMaskImage` | 3008–3014 | 设主掩模并送进掩模编辑器 |
| `CBaseRoughRectSearchTool::GetMaskImage` | 3017–3027 | 非对话框掩模模式时从编辑器回读 |
| `CBaseRoughRectSearchTool::SetMaskImage1` | 3030–3036 | 检查工具 1 的掩模 |
| `CBaseRoughRectSearchTool::GetMaskImage1` | 3039–3049 | 同上读 |
| `CBaseRoughRectSearchTool::QuickToolTrain` | 3051–3177 | 几何（Quick）粗定位训练、清晰度、参考点 |
| `CBaseRoughRectSearchTool::PatternToolTrain` | 3179–3319 | 区域（Pattern）粗定位训练 |
| `CBaseRoughRectSearchTool::QuickToolTrain1` | 3321–3451 | 检查工具 1 的 Quick 训练 |
| `CBaseRoughRectSearchTool::PatternToolTrain1` | 3453–3596 | 检查工具 1 的 Pattern 训练 |
| `CBaseRoughRectSearchTool::BaseToolTrain` | 3598–3614 | 「无粗定位」(索引 2)：直接把 Quick/Pattern 两个标志置 OK |
| `CBaseRoughRectSearchTool::LineToolTrain` | 3616–3733 | 在训练图上跑 4 条找线，记录训练线段 |
| `CBaseRoughRectSearchTool::Train` | 3736–3802 | 按标签页和子工具索引分派训练 |
| `CBaseRoughRectSearchTool::GetTrainResultImage` | 3805–3846 | 取模板图（Quick 模板 / Pattern 图 / 整图） |
| `CBaseRoughRectSearchTool::GetTrainResultImage1` | 3849–3882 | 检查工具 1 的模板图 |
| `CBaseRoughRectSearchTool::GetTrainResult` | 3885–3900 | 取 tmp 训练结果 |
| `CBaseRoughRectSearchTool::SetTrainResult` | 3902–3917 | 设 tmp 训练结果 |
| `CBaseRoughRectSearchTool::IsTrained` | 3920–3950 | 按标签页返回对应训练标志 |
| `CBaseRoughRectSearchTool::SetTrainState` | 3952–3982 | 按标签页强置训练标志 |
| `CBaseRoughRectSearchTool::SetSearchDataParam` | 3985–4000 | 拷到 tmp |
| `CBaseRoughRectSearchTool::GetSearchDataParam` | 4003–4018 | 取 tmp |
| `CBaseRoughRectSearchTool::SetSearchGuiParam` | 4021–4038 | 拷到 tmp 并刷新 GUI 颜色 |
| `CBaseRoughRectSearchTool::GetSearchGuiParam` | 4041–4058 | 取 tmp |
| `CBaseRoughRectSearchTool::QuickToolSearch` | 4060–4197 | 界面预览：只跑 Quick 粗定位并画框，不产出结果 |
| `CBaseRoughRectSearchTool::PatternToolSearch` | 4199–4312 | 界面预览：只跑 Pattern 粗定位 |
| `CBaseRoughRectSearchTool::QuickToolSearch1` | 4314–4452 | 界面预览：在搜索区域 1 跑检查工具 Quick |
| `CBaseRoughRectSearchTool::PatternToolSearch1` | 4454–4566 | 界面预览：检查工具 Pattern |
| `CBaseRoughRectSearchTool::BaseToolSearch` | 4568–4583 | 预览「无粗定位」：只检查两个标志 |
| `CBaseRoughRectSearchTool::LineToolSearch` | 4585–5192 | 预览：在训练位置跑 4 条找线（4689–5185 是整段注释掉的交点代码） |
| `CBaseRoughRectSearchTool::LineToolInspectSearch` | 5194–5801 | 预览：在训练位置跑 4 条找线，求 4 个交点，按角点模式画点（中点模式用的是旧算法） |
| `CBaseRoughRectSearchTool::BaseQuickToolSearch` | 5803–6722 | **运行时**：Quick 粗定位 → 变换 4 条找线 → 交点 → 结果 → 可选检查 |
| `CBaseRoughRectSearchTool::BasePatternToolSearch` | 6724–7612 | **运行时**：Pattern 粗定位版，与上一项几乎逐行相同 |
| `CBaseRoughRectSearchTool::BaseLineToolSearch` | 7614–8409 | **运行时**：无粗定位，在训练位置直接找 4 条线 |
| `CBaseRoughRectSearchTool::ExeRoughToolCheck` | 8411–8435 | 按检查工具 1 的索引分派到 Quick / Pattern 检查 |
| `CBaseRoughRectSearchTool::ExeRoughQuickToolCheck` | 8437–8592 | 在随粗定位位姿推算出的 1.5 倍窗口内跑 Quick1 |
| `CBaseRoughRectSearchTool::ExeRoughPatternToolCheck` | 8594–8732 | 同上，用 Pattern1 |
| `CBaseRoughRectSearchTool::Search` | 8735–8820 | 清结果、错误号归 0，再按标签页和索引分派 |
| `CBaseRoughRectSearchTool::GetResultNum` | 8823–8826 | 结果数 |
| `CBaseRoughRectSearchTool::GetResult` | 8829–8839 | 取第 n 个结果（越界返回 false） |
| `CBaseRoughRectSearchTool::LoadModelTrainPatternImage` | 8842–9001 | 只读 Model.xml 的训练段和 Model.bmp，裁出模板缩略图 |
| `CBaseRoughRectSearchTool::LoadModelFromFile` | 9004–9312 | 读 Model.xml、bmp、掩模、ptq/pts，并置训练标志 |
| `CBaseRoughRectSearchTool::SaveModelToFile` | 9314–9505 | 写 Model.xml、Model.bmp、Mask(1).bmp、Model(1).ptq/pts |
| `CBaseRoughRectSearchTool::UpdateTrainGuiData` | 9507–9608 | GUI 与 tmp 训练 GUI 参数之间的双向同步 |
| `CBaseRoughRectSearchTool::UpdateSearchGuiData` | 9610–9671 | 给结果图元刷颜色和线宽 |
| `CBaseRoughRectSearchTool::UpdateDisplayEditMask` | 9674–9693 | 主掩模编辑器同步 |
| `CBaseRoughRectSearchTool::UpdateDisplayEditMask1` | 9695–9714 | 检查工具 1 的掩模编辑器同步 |
| `CBaseRoughRectSearchTool::ClearGraphicsArray` | 9717–9727 | 清指针数组（对象是成员数组，不 delete） |
| `CBaseRoughRectSearchTool::ClearAllGui` | 9730–9737 | 清训练和结果 GUI |
| `CBaseRoughRectSearchTool::ClearResult` | 9740–9761 | 清结果数组和所有结果图元列表 |
| `CBaseRoughRectSearchTool::SetGuiByCam` | 9763–9819 | 相机分辨率变化时按比例缩放所有训练 GUI |
| `CBaseRoughRectSearchTool::ClearTrainGui` | 9821–9867 | 从容器移除训练图元 |
| `CBaseRoughRectSearchTool::ClearResultGui` | 9869–9937 | 从容器移除结果图元 |
| `CBaseRoughRectSearchTool::GetPatternImage` | 9940–9987 | 从训练图裁出训练区域 |
| `CBaseRoughRectSearchTool::RestoreTrainParam` | 9990–9998 | tmp 恢复为已提交的训练参数 |
| `CBaseRoughRectSearchTool::RestoreSearchParam` | 10001–10007 | tmp 恢复为已提交的搜索参数 |
| `CBaseRoughRectSearchTool::SetLanguage` | 10008–10074 | 中英文 GUI 标签 |
| `CBaseRoughRectSearchTool::ShowSearchResultRect` | 10076–10093 | 推入一个粗定位结果框（绿色） |
| `CBaseRoughRectSearchTool::ShowSearchResultRect1` | 10095–10122 | 推入一个检查工具结果框（第三个参数为假时用黄色，但没有调用方传假） |
| `CBaseRoughRectSearchTool::ShowSearchResultCross` | 10124–10156 | 粗定位参考点十字（红，40×40），只在标签页 0 显示坐标标签 |
| `CBaseRoughRectSearchTool::ShowSearchResultCross1` | 10158–10190 | 检查工具十字，始终带标签 |
| `CBaseRoughRectSearchTool::ShowSearchResultLineCross` | 10192–10235 | 交点十字；序号在模式 1 下是 n/4+1，其余模式是 n/2+1 |
| `CBaseRoughRectSearchTool::ShowSearchResultLine` | 10237–10261 | 结果直线（无限长） |
| `CBaseRoughRectSearchTool::ShowSearchResultLineSeg` | 10263–10287 | 结果线段 |
| `CBaseRoughRectSearchTool::ShowFindLineFitPoint` | 10289–10325 | 拟合点：用上的画 OK 色，被剔除的画 NG 色，45° 叉 13×13 |
| `CBaseRoughRectSearchTool::GetResultErrInfo` | 10327–10467 | 返回 "Err:%d" 后面紧跟错误文本（中/英） |

## 工作原理

### 1. 工具组成与三个索引

`CBaseRoughRectSearchTool` 由三类子工具组成：

- 主粗定位：`m_QuickSearchTool`（几何，scQuickSearchTool）或 `m_PatternSearchTool`（区域，scPatternSearchRot）
- 4 条找线：`m_FindLineTool[4]`（scFindLine）
- 可选的「粗定位检查工具 1」：`m_QuickSearchTool1` / `m_PatternSearchTool1`

`BASE_RECT_LINE_TOOL_NUM=4`，`MAXRESNUM=50`（BaseSearchTool.h:45,47）。

| 索引 | 取值 | 含义 |
|---|---|---|
| `m_nBaseSearchToolIndex`（基类，BaseSearchTool.h:265） | -1 | 运行时缺省（BaseSearchTool.cpp:25），走完整流水线 |
| | 0 / 1 / 2 / 3 | 对话框标签页：粗定位 / 找线 / 检测（交点预览）/ 检查工具 1（DlgBaseRoughRectSearchTool.cpp:419,505,538,571），只做预览 |
| `TrainData.m_nBaseRoughSearchToolIndex` | 0 | Quick（几何） |
| | 1 | Pattern（区域） |
| | 2 | 不做粗定位，找线固定在训练位置 |
| `TrainData.m_nBaseRoughSearchToolIndex1` | 0 / 1 | 检查工具用 Quick / Pattern |
| | 其他 | 检查直接失败；默认构造把它设成 **2**（cpp:1762），头文件缺省却是 0 |

分派规则：

- `Search`（8735–8820）：-1 时按 0/1/2 分到 `BaseQuickToolSearch` / `BasePatternToolSearch` / `BaseLineToolSearch`；0 分到 `QuickToolSearch` / `PatternToolSearch` / `BaseToolSearch`；1 分到 `LineToolSearch`；2 分到 `LineToolInspectSearch`；3 分到 `QuickToolSearch1` / `PatternToolSearch1`。
- `Train`（3736–3802）：-1 时**不训练**，返回 false；0 分到 Quick / Pattern / BaseToolTrain；1 分到 LineToolTrain；2 直接返回 true；3 分到 Quick1 / Pattern1（索引 1 为 2 时返回 false）。
- `IsTrained`（3920–3950）：0 返回 Quick‖Pattern，1 返回 Line，3 返回 Quick1‖Pattern1，其他返回 false。

### 2. 参数（名字、缺省、XML 键）

缺省值来自 `BaseRoughRectSearchTool.h:63-293`，构造函数会用 sv 工具的当前值覆盖部分项（cpp:1747-1846）。角度一律为**度**，坐标一律为**像素**。

**训练 Data**（XML 段 `TrainDataParam`，写入顺序见 cpp:15-127）

| 键 | 成员 | 缺省 / 说明 |
|---|---|---|
| `ImageChannel` | 基类 `m_nImageChannel` | 0=灰度(R+G+B)/3，1=R，2=G，3=B（`GetProcessImage`，BaseSearchTool.cpp:167-206） |
| `BaseRoughSearchToolIndex` | 索引 | 0 |
| `CoarseScale` / `Accuracy` | Pattern 金字塔最粗层 / 精度 | 枚举 CoarseScale1..32=1..6，Accuracy VeryFine=1 / Fine=2 / Coarse=4（svDef.h:271-286） |
| `AngleLow` / `AngleHigh` | Pattern 训练角度范围 | ±10 |
| `CycleNumber` | Pattern 旋转周期 `SetDofRotateCycle` | 1 |
| `Grau` / `NoiseThre` / `LengthThre` | Quick 颗粒度 / 噪声阈值（实为 uchar）/ 细节长度阈值 | 2.0 / 10 / 20 |
| `MaskEnable` | 是否带掩模训练 | 0 |
| `LineParaSame` | 四线参数同步（仅界面用） | 1 |
| `LineTrainData_i`（i=0..3）子节点 | `LineContrastThre` / `LineFilterHalfWidth` / `LineOutPointNum` / `edgePropertyLine` / `LineSortByScore` / `LineEnableDualEdge` / `LineFitPointIndex` | 10.0 / 1 / 10 / eDontCare(2) / 1 / 0 / 0；EdgePolarity 取值 D2L=0、L2D=1、DontCare=2 |
| `BaseRoughSearchToolIndex1`、`CoarseScale1` … `MaskEnable1` | 检查工具 1 的同名参数 | 同主工具；构造函数里索引 1 为 2 |

**训练 GUI**（`TrainGuiParam`，cpp:382-579）

- `PatternTrainRect{OriginX,OriginY,SizeX,SizeY}`
- `QuickTrainAffineRect{CenterX,CenterY,XLength,YLength,XRotation,Skew}`：旋转和斜切是**弧度**
- `SearchRect{OriginX,OriginY,SizeX,SizeY}`
- `ModelPoint{CenterX,CenterY,ModelPointVisible}`
- `LineTrainGUI_i`：
  - `LineCaliperNum`（缺省 20）
  - `LineStartX/Y`、`LineEndX/Y`
  - `LineCaliperProjectLen`（20）、`LineCaliperSearchLen`（100）
  - `LineCaliperSearchRotation`：弧度，缺省 π/2
  - `LineCaliperVisible`、`LineEnableMask`
  - `MaskParam{MaskDataNum, MaskData0.., EnableMaskDataNum, EnableMaskData0..}`
- 检查工具 1 用同样结构，但段名和**键名都带 1 后缀**：`PatternTrainRect1{OriginX1,OriginY1,SizeX1,SizeY1}`、`QuickTrainAffineRect1{CenterX1..Skew1}`、`SearchRect1{OriginX1..}`、`ModelPoint1{CenterX1,CenterY1,ModelPointVisible1}`
- 不入盘的 4 个字段：`m_bTrainRectVisible`、`m_bSearchRectVisible`、`m_bQuickFeature`、`m_bLineVisible`

**搜索 Data**（`SearchDataParam`，cpp:1028-1121）

| 键 | 缺省 | 说明 |
|---|---|---|
| `SearchNum` | 1 | Quick 用 `SetNumToFind`，Pattern 用 `SetAcceptNum` |
| `EnableSharpScore` / `SharpThre` | 0 / 0.5 | 清晰度比阈值 |
| `AcceptScore` | 0.8 | Quick 用 `SetAcceptThreshold`；Pattern 用 `SetAcceptScore`，混淆阈值取该值，接收阈值取 0.9 倍（svPatternSearchRot.h:102，以及 BaseRoughSearchTool.h:107 的注释） |
| `AngleLow` / `AngleHigh` | ±5 | **只对 Quick 生效**；Pattern 的角度在训练时就定了 |
| `SizeLow` / `SizeHigh` | 1 / 1 | 只对 Quick 生效 |
| `CoordSortEnable` / `Method` / `OrderX` / `OrderY` / `Gap` | 0 / XOnly(0) / 升序 / 升序 / 64 | SortOrder 取值：降序=0，升序=1 |
| `CornerResult` | 0 | 输出点模式，取 0..10，见 §5 |
| `CornerAngle` / `CornerAngleReal` / `CornerAngleRange` / `LineAngleMode` | 0 | 入盘，但本文件里**从不使用** |
| `RoughCheckTool1` | 0 | 是否启用检查工具 |
| `SearchNum1` … `CoordSortGap1` | 同主工具 | 检查工具 1 的搜索参数 |

**搜索 GUI**（`SearchGuiParam`）只存 `LineSearchGui_i{LineShowFitPoint, LineSearchShowMode}`。ShowMode 取 0=直线、1=线段，**它同时决定结果里填 `m_vLineSearchResult` 还是 `m_vLineSegSearchResult`**；取其他值时两者都不填。

**训练结果**（`TrainResult`）：

- `ModelX`、`ModelY`、`Sharpness`
- `LineTrainResult_i{LineStartX, LineStartY, LineEndX, LineEndY}`
- `ModelX1`、`ModelY1`、`Sharpness1`

所有 double 都用 `"%f"` 写盘（保留 6 位小数），布尔值和枚举用 `"%d"`。

### 3. 训练

各训练函数开头都是 `UpdateTrainGuiData(true)`，先从 GUI 回读几何。

图像预处理：若 `PixelSize()!=1`（彩色），先按 ImageChannel 转成 8 位灰度再训练。掩模图也会走一遍同样的转换（cpp:3084-3100）。

**QuickToolTrain（3051–3177）**

1. 依次 `SetGranularity(Grau)`、`SetNoiseThre(Noise)`、`SetLengthThre(Length)`，任一失败则错误号 -1。
2. 掩模启用时，从掩模编辑器取掩模图。
3. 调 `Train(img[,mask], QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)`。失败时刷新显示，错误号 -1。
4. 计算清晰度：`scImageSharpness.Execute(img, AffineRect.BoundingBox())`，失败按 1 处理。
5. `GetModelOrigin` 得到 `m_dModelX/Y`。
6. 提交：`m_bQuickTrainOK=true`，把 tmp 中的图像、参数、结果全部拷进正式成员。

**PatternToolTrain（3179–3319）**

1. 依次 `SetDofRotateCycle(Cycle)`、`SetAccuracy`、`SetCoarsestScale`。
2. 设角度：若 |Low−High| < DBL_EPSILON，调 `SetDofNominalRotate(Low)`；否则调 `SetDofZoneRotate(Low, High, 360°)`（3209–3221）。
3. 调 `Train(img[,mask], ModelPoint, &PatternTrainRect)`。
4. 清晰度在 PatternTrainRect 上算；参考点取 `GetPatternOrigin`。
5. 以上任一步失败，错误号都是 -11。

**Quick/PatternToolTrain1（3321–3596）**：流程同上，换用 `*1` 参数、搜索区域 1 和 Mask1，结果写进 `m_dModelX1/Y1/m_dSharpness1`，错误号也同样是 -1 / -11。

**BaseToolTrain（3598–3614）**：不训练任何模板，只把 `m_bQuickTrainOK` 和 `m_bPatternTrainOK` 同时置 true。运行时索引 2 依赖这两个标志。

**LineToolTrain（3616–3733）**：对每条线 i 依次执行：

- `SetCaliperNum`
- `SetCaliperMasked(m_vbLineCaliperMask[i])`
- `SetCaliperParams(num, 搜索方向, 搜索长度, 投影长度)`
- `SetStartXYEndXY`
- `SetOutLineNum(OutPointNum, eRansacRobust(=3))`
- `SetFitPointIndex`
- `EnableCaliperSortByScore`
- 设极性：开启双边缘时调 `SetCaliperProperty(contrast, pol, pol', halfW)`，pol' 是 pol 的反向（D2L 与 L2D 互换，DontCare 保持不变）；否则调单极性版本。
- 执行 `Execute(img, scLineSeg, rms)`。第 i 条失败时错误号为 **−31−i** 并立即返回。

4 条线都成功后，记下 P1、P2 端点作为训练线段。原本这里还有一段求交点、失败给 -35 的代码，已被注释掉（3706–3714）。

### 4. 运行时主流程（m_nBaseSearchToolIndex = −1）

`Search` 先调 `ClearResult()`，把 `m_nResultErrNumber` 置 0（8737–8738）。以下以 `BaseQuickToolSearch`（5803–6722）为例。用 Python 比对过，`BasePatternToolSearch` 只有这几处不同：

- 未训练时错误号是 -12（Quick 是 -2）。
- 只设 `SetAcceptNum` 和 `SetAcceptScore`，不设角度和缩放。
- 失败时错误号是 -11（Quick 是 -1）。
- 参考点用 `GetPatternOrigin`。
- 角点模式 0 额外写了 `m_vdAuxiliaryAngle[0]=θ`（6992）。

**步骤**

1. **前置检查**：粗定位必须已训练（否则 -2 / -12），找线必须已训练（否则 **-36**）。
2. **设 Quick 搜索参数**：
   - `SetNumToFind(SearchNum)`
   - `SetAcceptThreshold(AcceptScore)`
   - `SetDofZoneRotate(AngleLow, AngleHigh, 360°)`：上下限相等时也用 Zone
   - `SetDofNominalSize(1.0)`
   - `SetDofZoneSize(SizeLow, SizeHigh, 5)`
   - 任一失败，错误号 -1。
3. 彩色图转灰度（失败 -1）。在 `m_TrainGuiParam.m_SearchRect`（轴对齐矩形）内调 `Execute`。执行失败或结果数 ≤ 0 时，错误号 -1。
4. 若启用坐标排序，调 `SortByCoordXY(Gap, Method, OrderX, OrderY)`。
5. **逐个候选处理**（i < min(结果数, 50)）：
   1. **清晰度过滤**（可选）：s = Sharp(MatchRect) / 训练清晰度 `m_TrainResult.m_dSharpness`。s < SharpThre 时**跳过该候选**（`continue`）；清晰度计算失败时保留该候选。
   2. **刚体变换**：记 p = `GetPosition()`（搜索图中参考点位置），θ = `GetRotate()`（弧度），o = 训练参考点 `GetModelOrigin`，R(θ) = [[cosθ, −sinθ],[sinθ, cosθ]]。平移 t = p − R(θ)·o（5932–5938），每条线的端点变换为 q' = R(θ)·q + t，也就是 q' = p + R(θ)(q − o)（5964–5968）。**不乘缩放因子**；卡尺数量、方向（相对线方向）、长度和掩模都不变。
   3. **找线**：对 4 条线按 §3 的方式设参数后执行。第 j 条失败时错误号 −31−j，并**立即 return false，整个 Search 终止**，后面的候选不再处理。
   4. **求交点**：用无限长直线 `GetLine()` 两两相交，`sfInterSectLineLine`（svIntersect.h:16）：P0=L0∩L1，P1=L1∩L2，P2=L2∩L3，P3=L3∩L0。任一无解时错误号 -35，return false。几何约定：L0 是上边，L1 左边，L2 下边，L3 右边。图像 y 轴向下时，P0 左上、P1 左下、P2 右下、P3 右上（5303–5309 的 ASCII 图）。实际对应关系取决于训练时用户把哪条线放在哪一边。
   5. 按 `CornerResult` 填 `CSearchResult`，见 §5。
   6. 把粗定位匹配框推入 `m_vTrainSearchRect`；4 条结果线按 ShowMode 推入 `m_vLineSearchResult` 或 `m_vLineSegSearchResult`。每条线存 P1 和 P2，即 `m_vLineX[0..1]`、`m_vLineY[0..1]`（6657–6684）。
   7. **检查工具**（若 `RoughCheckTool1`）：调 `ExeRoughToolCheck(img, pos, o, θ, rect)`，见 §6。失败时向 `m_vACFSearchRect` 推入 `{m_bFindRect=FALSE, 期望窗口}`，**把本候选推进结果数组，然后 return false**。成功时推入 `{TRUE, 匹配框}`。
   8. `m_SearchResultArray.push_back`。
6. 结果数组为空时返回 false。此时不会设错误号，例如全部候选都被清晰度过滤掉，错误号仍是 0。否则把 tmp 参数提交为正式参数，返回 true。

### 5. 角点 / 中点输出模式（m_nCornerResult）

下表中 θ_r = 粗定位角度（度，`scDegree(GetRotate())`），score_r = 粗定位分数，ang(Lk) 为第 k 条结果线段 `GetRotation().SignedNorm()` 换算成的度数（从注释推测范围是 (−180°, 180°]，方向由 P1→P2 决定）。

| 模式 | 注释标签 | Pos | Angle | 辅助点 Aux[]（AuxAngle） |
|---|---|---|---|---|
| 0 | （直线12交点）与（直线34交点） | P0 | θ_r | Aux0=P2；AuxAngle0：Pattern 为 θ_r，**Quick 未写（=0）**，无粗定位时为 0 |
| 1 | 四条直线交点 | Quick/Pattern：**粗定位点 p**；无粗定位：P0 | θ_r | Aux0..3 = P0..P3，AuxAngle 全为 0 |
| 2 | 矩形中心 | (P0+P1+P2+P3)/4 | θ_r | — |
| 3 | 左上（直线12交点） | P0 | θ_r | — |
| 4 | 右上（直线14交点） | P3 | θ_r | — |
| 5 | 左下（直线23交点） | P1 | θ_r | — |
| 6 | 右下（直线43交点） | P2 | θ_r | — |
| 7 | 上（直线1中点） | (P0+P3)/2 | ang(L0) | — |
| 8 | 左（直线2中点） | (P0+P1)/2 | ang(L1) | — |
| 9 | 下（直线3中点） | (P1+P2)/2 | ang(L2) | — |
| 10 | 右（直线4中点） | (P2+P3)/2 | ang(L3) | — |
| 其他 | — | 全 0，Score 0 | 0 | 照样被推入结果（defect） |

- Score 恒为粗定位分数；无粗定位（索引 2）时恒为 1.0，模式 0–6 的角度恒为 0.0（7786–7963）。
- **模式 0–6 的角度不来自找线，而是来自模板匹配的旋转。**
- 模式 7–10 目前取「两角点中点 + 该边线段方向」（6259–6269）。早期版本是先作过中心、角度取对边平均值的直线，再与该边求交，角度取对边平均（6272–6345 已注释）。界面预览函数 `LineToolInspectSearch`（5459–5788）仍在用旧算法：从 Lk 的角度判断这条边是横向还是纵向（[0°,45°] 或 [315°,360°) 算横，(45,135] 和 (225,315) 算纵），横向角度用 SignedNormMod180 平均，纵向用 NormMod180 平均。所以**界面上预览的中点与运行时输出可能不同**。

结果字段的定义见 `CSearchResult`（BaseSearchTool.h:194-252）：`m_dPosX/Y`（像素）、`m_dAngle`（度）、`m_dScore`、`m_vdAuxiliaryPosX/Y/Angle[4]`。本工具**不写** `m_nResultPickIndex`（保持 −1），所以不涉及吸头分配。

### 6. 粗定位检查工具 1（防错 / 防反）

检查工具用于确认产品上的第二个特征出现在预期位置，相当于防呆。

`ExeRoughQuickToolCheck(img, A, B, θ, out)`（8437–8592）：

1. 设置 Quick1 搜索参数：`SetNumToFind(SearchNum1)`、`SetAcceptThreshold(AcceptScore1)`、`SetDofZoneRotate(AngleLow1, AngleHigh1, 360)`、`SetDofNominalSize(1)`、`SetDofZoneSize(SizeLow1, SizeHigh1, 5)`。失败错误号 -41，未训练 -42。
2. 推算检查窗口：c = Quick1 训练仿射矩形中心，c' = R(θ)(c − A) + B。窗口为仿射矩形 {中心 c'，边长 ×1.5，旋转 = 训练旋转 + θ，斜切不变}，取它的 `BoundingBox()` 作为搜索 ROI，调 `Execute(img, scRect)`。
3. 执行失败或结果数 ≤ 0 时：画出窗口框，out = 窗口，错误号 -41，返回 false。
4. 只看**第 1 个结果**：做清晰度过滤（但 `continue` 不会导致失败，见缺陷），画匹配框、窗口框和十字，out = 匹配框，返回 true。

`ExeRoughPatternToolCheck`（8594–8732）的流程同上，区别如下：

- 只设 `SetAcceptNum1` 和 `SetAcceptScore1`，角度沿用训练值。
- c 取 Pattern1 训练矩形的中心 ((L+R)/2, (T+B)/2)。
- 窗口宽高 = 训练矩形宽高 × 1.5，旋转 = θ，斜切 = 0。
- 错误号 -51，未训练 -52。

**调用方实参**：Quick 和 Pattern 两条路径都传 A = 搜索位置 p、B = 训练参考点 o（6690, 7581）。按参数名 `TrainModelPoint` / `SearchModelPoint` 应传 (o, p)，实参顺序反了，见「疑点」第 1 条。无粗定位路径传 (0,0)、(0,0)、0（8377），窗口即训练窗口扩大 1.5 倍。

### 7. 无粗定位路径 BaseLineToolSearch（7614–8409）

- 前置条件：Quick 和 Pattern 两个标志都为真（否则 -21），找线已训练（否则 -36）。
- 4 条线直接用训练位置，不做变换。求交点与输出规则同 §5，Score=1，模式 0–6 的角度为 0。
- 只产出 **1 个**结果。不推 `m_vTrainSearchRect`。检查工具窗口取训练窗口扩大 1.5 倍。

### 8. 界面预览分支（标签页 0–3）

- `QuickToolSearch` / `PatternToolSearch` / `QuickToolSearch1` / `PatternToolSearch1`（4060–4566）：只画框和十字，**不写 `m_SearchResultArray`**，所以即使返回 true，`GetResultNum()` 也是 0。
- `LineToolSearch`（4585–5192）：在训练位置找线并画出，不求交点。
- `LineToolInspectSearch`（5194–5801）：额外求交点并按模式画点，同样不产出结果。

这些分支读取的都是**已提交**的 `m_TrainGuiParam` 和 `m_TrainDataParam`（找线位置、搜索区域），只有搜索参数用 tmp。

### 9. 持久化（模板目录）

**SaveModelToFile（9314–9505）**：目录不存在时创建。写出：

- `Model.xml`：`<?xml version="1.0" encoding="UTF-8" ?>`，根节点 `Config`，依次为 `ToolType=105`、`CamParam{CamHeight,CamWidth}`、`TrainDataParam`、`TrainGuiParam`、`SearchDataParam`、`SearchGuiParam`、`TrainResult`。
- `Model.bmp`：整张训练图。
- `Mask.bmp`：MaskEnable 为真且掩模有效时写出。
- `Mask1.bmp`：MaskEnable1 为真时写出。
- `Model.ptq`（索引 0）或 `Model.pts`（索引 1），索引 2 时不写。
- `Model1.ptq` 或 `Model1.pts`：仅当 RoughCheckTool1 为真时写出。

**LoadModelFromFile（9004–9312）**：按上面的顺序**严格**读取，缺任一键、任一文件都返回 false。成功后：

- **无条件**把 `m_bQuickTrainOK`、`m_bPatternTrainOK`、`m_bLineTrainOK` 置 true。
- 检查工具的两个标志只在对应模型文件加载成功时置 true。
- tmp 参数和正式参数都赋同一份值。

`LoadModelTrainPatternImage`（8842–9001）只读训练段，然后按索引从 Model.bmp 裁出 Quick 仿射矩形的 BoundingBox 或 PatternTrainRect；索引 2 时用整图。

### 10. 错误码（m_nResultErrNumber）

| 码 | 含义（GetResultErrInfo） | 产生处 |
|---|---|---|
| 0 | （空格） | 起始；结果为空但没设码时也是 0 |
| -1 | 几何定位失败 / Quick Search failed | Quick 训练或搜索的参数设置、执行、无结果 |
| -2 | 几何训练未成功 | Quick 搜索前检查 |
| -11 | 区域定位失败 | Pattern 训练或搜索 |
| -12 | 区域训练未成功 | Pattern 搜索前检查 |
| -21 | 粗定位训练未成功 | BaseToolSearch / BaseLineToolSearch |
| -31..-34 | 找线 1..4 失败 | 训练和搜索（−31−j） |
| -35 | 求交点失败 | 交点无解 |
| -36 | 找线训练未成功 | 搜索前检查、找线路径的图像转换失败 |
| -41 / -42 | 几何检查定位失败 / 训练未成功 | 检查工具 Quick |
| -51 / -52 | 区域检查定位失败 / 训练未成功 | 检查工具 Pattern |

文本格式为 `"Err:%d"` 后面**直接拼**说明，没有分隔符，例如 `Err:-31找线1失败`。默认分支拼一个空格。

### 11. 在对位流程里的用法（多标记点）

`vsBaseVisionAlign.cpp:54209-54400`（`SearchProcess_TargetMultiMarkMode`，以及对象侧的同名逻辑）在多标记模式 `eMultiMark_Mode1` 下这样消费辅助点：

- **2 位置**（不分离 2 位置，或分离 4 位置），工具为 105 或 101：位置 0 取主结果，位置 k（k≥1）取 `Aux[k−1]` 的位置和角度。
- **4 位置**（不分离 4 位置，或分离 8 位置），**仅限 105**：位置 k 取 `Aux[k]`（k=0..3），主点被覆盖。

所以模式 0 配 2 位置，得到对角两点 P0、P2；模式 1 配 4 位置，得到四个角点。辅助点的角度来自 `m_vdAuxiliaryAngle`，见缺陷第 3 条。

### 12. BaseRoughSearchTool.h（类型 101）要点

- 结构与 105 的主粗定位部分相同，但没有找线和检查工具。
- 多出第二参考点 `m_Aux0ModelPoint` 和 `m_bAux0ModelPointVisible`，训练结果里有 `m_dSecondModelX/Y`。
- 多出固定点模式 `m_FixedPosMode` 和 `m_FixedPosMode2`：0=图像中心，1=任意点（BaseSearchTool.h:57-62）。
- 多出第三种子工具 Fix：`FixToolTrain` 和 `FixToolSearch`，固定位置不做定位。
- 结果显示多了 Aux0 十字（`ShowSearchResultAux0Cross`）。
- 实际 Model.xml 样例：`Bin/x64/VSConfig/WS0/Jobs/001/ObjectModels/Pos0_M0/Model.xml`，ToolType 101，`BaseRoughSearchToolIndex=1`（Pattern），`CoarseScale=5`（1/16），`Accuracy=2`。TrainGuiParam 下有 `SecondModelPoint{CenterX,CenterY,SecondModelPointVisible}`、`FixedPosMode=1`、`FixedPosMode2=1`；SearchGuiParam 为空；TrainResult 含 `SecondModelX/Y`，`Sharpness=53.77`。这说明清晰度是一个绝对量，运行时用比值和它比较。
- 现场 18 个 Model.xml 中 16 个是 101、2 个是 301，**没有 105 的样例**。

## 接口与调用关系

**本范围调用：**

- sv 库
  - `scQuickSearchTool`（svQuickSearch.h）：`SetGranularity`、`SetNoiseThre`、`SetLengthThre`、`Train`、`GetModelOrigin`、`SetNumToFind`、`SetAcceptThreshold`、`SetDofZoneRotate`、`SetDofNominalSize`、`SetDofZoneSize`、`Execute`、`GetResultNum`、`GetResult`、`SortByCoordXY`、`GetTrainAffineRectRegion`、`GetTrainRectRegion`、`GetTrainFeatures(FullImage)`、`GetTrainModelImage`、`Save/LoadTrainModelToBinaryFile`
  - `scPatternSearchRot`（svPatternSearchRot.h）：`SetDofRotateCycle`、`SetAccuracy`、`SetCoarsestScale`、`SetDofNominalRotate`、`SetDofZoneRotate`、`Train`、`GetPatternOrigin`、`SetAcceptNum`、`SetAcceptScore`、`Execute`、`SortByCoordXY`、`GetTrainRectRegion`、`GetPatternImage`、二进制读写
  - `scFindLine`（svFind.h）：`SetCaliperNum`、`SetCaliperMasked`、`SetCaliperParams`、`SetStartXYEndXY`、`SetOutLineNum`、`SetFitPointIndex`、`EnableCaliperSortByScore`、`SetCaliperProperty`（单极性和双极性）、`Execute`、`GetUsed`、`GetFitData`、`GetCaliperProperty`
  - 其他：`scImageSharpness::Execute`、`sfInterSectLineLine`（svIntersect.h:16）、`scDIB`、`vcXMLConfigurator`、`scGui*` 图元
- 基类 `CBaseSearchTool`：`GetProcessImage`（BaseSearchTool.cpp:167）、`CreateGUID`、`m_nBaseSearchToolIndex`、`m_CamWidth/Height`、`m_iLanguage`、`m_nResultErrNumber`

**调用本范围：**

- `vsBaseVisionAlign.cpp:41277-41279`：按类型 105 `new` 出工具
- `vsBaseVisionAlign.cpp:41396-41399`：拷贝构造
- `vsBaseVisionAlign.cpp:54230,54271,54348,54374`：多标记点模式读取辅助点
- `DlgSearch.cpp:2095,2927`：对话框里新建或复制工具
- `DlgBaseRoughRectSearchTool.cpp`（ui-search-03）：切换标签页时设置 `m_nBaseSearchToolIndex`，并调用 Train / Search / Get/Set*Param
- `VisionAlignGui.cpp:695,1070,1482,1688`：仅显示工具名
- `DlgSearchToolModelLibrary.cpp:2327`：模板库
- 同源实现：`BaseRoughSpeciPickSearchTool.cpp:8143,9078,9112` 有相同的 `ExeRoughToolCheck`，实参顺序也相同

## 复刻要点

1. **找线随粗定位变换**：q' = p + R(θ)(q − o)，θ 为匹配旋转（弧度），图像坐标下用标准旋转矩阵，**不含缩放**。卡尺参数原样使用。
2. **交点定义**：用无限长直线求交，顺序固定为 P0=L0∩L1、P1=L1∩L2、P2=L2∩L3、P3=L3∩L0。§5 的 11 种输出模式（含模式 1 的 Pos 取粗定位点、模式 7–10 取角点中点加对应边线段的 SignedNorm 角度、模式 0–6 的角度取模板匹配角度）都要逐一照搬，否则多标记点对位会偏。
3. **AuxAngle 的写法差异**：Quick 模式 0 不写 AuxAngle0，Pattern 写 θ_r。模式 1 的 AuxAngle 全为 0。无粗定位时角度 0、分数 1。为了数值兼容，应按工具类型复刻，或至少文档化。
4. **失败语义**：
   - 任一候选的找线或交点失败，整个 Search 立刻 false，错误号为 −31..−34 或 −35，此前的候选结果仍留在数组里。
   - 检查失败时会先推入本候选，再返回 false。
   - 清晰度过滤是逐候选 `continue`，全部被滤掉时返回 false，但错误号为 0。
5. **Pattern 分数语义**：混淆阈值 = AcceptScore，接收阈值 = 0.9·AcceptScore。Pattern 的角度范围在**训练时**定死；上下限相等时用 Nominal。Quick 的角度和缩放在**搜索时**设定，dupRange 分别为 360 和 5。
6. **清晰度比值**：Sharp(匹配矩形) / Sharp(训练矩形或仿射矩形外接框) < SharpThre 就丢弃该候选。训练清晰度计算失败时按 1 记。
7. **检查窗口**：训练中心经位姿推算得到新中心，边长 ×1.5，取外接轴对齐矩形作 ROI，只看第 1 个结果。若要与现场 BetterVision 的结果完全一致，就得复刻实参颠倒的那个 bug（见疑点 1）；若追求正确性，应改正后在现场验证。
8. **结果上限**：最多处理 50 个候选（`MAXRESNUM`），先排序再截断，结果顺序 = 排序后的顺序。
9. **Model.xml 兼容**：节点名、顺序、`%f` 的 6 位精度（旋转角是弧度，精度只到 1e-6 rad）、键名带 1 后缀都要照搬。读取严格，缺键即失败。加载后三个训练标志无条件置真。
10. 若用 HALCON 实现：Quick 对应 shape model（颗粒度对应金字塔和对比度参数），Pattern 对应 NCC model，scFindLine 对应测量矩形卡尺加 RANSAC 鲁棒拟合（离群点个数 OutPointNum）。由于 sv 库是黑盒，这些对应只是近似，分数和亚像素值不会逐位一致，需要用现场图像回归验证。

## 疑点与缺陷

1. **检查工具实参颠倒**（6690、7581，同样见 SpeciPick 8143）：实际计算的是 c' = R(c − p) + o，应为 R(c − o) + p。两者相差 (I+R)(o − p)，θ≈0 时约为 2(o − p)。产品偏移 d 时，检查窗口反向偏移 −d。由于窗口取 1.5 倍训练框，偏移小时仍能命中，偏移大时会报 -41 / -51 或误命中别的特征。
2. 检查函数里的清晰度过滤用 `continue` 跳出唯一一次循环，函数**仍返回 true**，`affineRect` 保持默认值（中心 −10000，见 BaseSearchTool.h:169），等于清晰度判定不生效（8551–8589、8690–8729）。
3. Quick 角点模式 0 漏写 `m_vdAuxiliaryAngle[0]`（6091–6092 与 6990–6992 对比），2 位置多标记时位置 1 的角度为 0。
4. `m_nCornerResult` 越界（>10）时不报错，推入全 0 结果并返回成功。
5. `CornerAngle` / `CornerAngleReal` / `CornerAngleRange` / `LineAngleMode` / `LineParaSame` 入盘但从未参与计算，是死参数；`m_dCornerAngle` 不入盘。
6. 构造函数把 `m_nBaseRoughSearchToolIndex1` 设为 2（1762），与头文件缺省 0 不一致。启用检查工具却没选类型时，`ExeRoughToolCheck` 返回 false，且错误号保持 0。
7. `SetGuiByCam` 提前返回的条件写成 `|ΔW|<10 || |ΔH|<10`，应为 `&&`（9766）；参考点十字的高度按宽度比例缩放（9783、9812）。
8. `LoadModelFromFile` 无条件置 `m_bLineTrainOK` 和两个粗定位标志（9301–9303），即使从未训练过找线也算「已训练」。
9. 找线变换忽略缩放（SizeLow/High ≠ 1 时线位偏）；只有角度和平移参与变换。
10. `operator=` 不拷贝 `m_ImageTrainResult` 和 `m_ImageTrainResult1`（拷贝构造会拷，2041–2042）；拷贝时也不复制 `m_FindLineTool`，但每次搜索都会重设，影响不大。
11. 界面预览 `LineToolInspectSearch` 的中点算法与运行时不一致（§5）；4689–5185 和 6272–6345 等处大段注释代码是旧实现。
12. 错误号 -1 同时表示训练参数设置失败和搜索失败，-36 同时表示未训练和找线路径的图像转换失败，语义重叠。
13. `ShowSearchResultRect1` 的黄色分支（bSearchResult=FALSE）没有调用方，失败窗口实际仍画成绿色。
14. `GetPatternImage` 用 `0 == GetSubImage` 判断成功，`LoadModelTrainPatternImage` 用 `statusSuccess`，两处写法不统一。
15. 结果图元用定长成员数组：矩形 50、检查矩形 100、交点 200、拟合点每线 4096。50 个候选配模式 1 恰好用满 200 个交点位，没有余量。
