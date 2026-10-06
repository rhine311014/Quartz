# search-02 搜索工具：基础圆定位工具（粗定位 + 找圆精定位 / 圆检测）与组合粗定位工具头文件

范围：
- `VisionASM10/BaseRoughCircleSearchTool.cpp` 全文 1–6310 行（逐行读完）
- `VisionASM10/BaseRoughCombineSearchTool.h` 全文 1–809 行（逐行读完）

为理解字段缺省值，额外参阅（不在本分片范围，只引用不展开）：`BaseRoughCircleSearchTool.h:1-300,380-487`、`BaseSearchTool.h:45-49,77,88,194-245,265`、`BaseSearchTool.cpp:25`、`BaseRoughCombineSearchTool.cpp:3363-3368,4781-4797`。

工具类型枚举：`eBaseRoughCircleSearchTool = 104`（“37. 基础圆定位工具”，BaseSearchTool.h:77）；`eBaseRoughCombineSearchTool = 301`（“41. 基础组合粗定位工具”，BaseSearchTool.h:88）。

---

## 覆盖清单

### A. BaseRoughCircleSearchTool.cpp（86 个函数定义，全部列出）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CBaseRoughCircleSearchTrainDataParam::SaveModelToFile | 15–88 | 训练 Data 参数写 XML（通道、粗定位类型、区域/几何训练参数、找圆卡尺属性） |
| CBaseRoughCircleSearchTrainDataParam::LoadModelFromFile | 90–253 | 按同序严格读回，任一键缺失即返回失败 |
| CBaseRoughCircleSearchTrainGuiParam::SaveModelToFile | 255–396 | 训练 GUI 参数写 XML（区域矩形、几何仿射矩形、搜索矩形、参考点、找圆圆环与卡尺、卡尺掩膜） |
| CBaseRoughCircleSearchTrainGuiParam::LoadModelFromFile | 398–707 | 严格读回训练 GUI 参数 |
| CBaseRoughCircleSearchSearchDataParam::SaveModelToFile | 709–789 | 搜索 Data 参数写 XML（个数、清晰度、分数、角度/缩放、坐标排序、结果模式、圆心偏移、半径检测） |
| CBaseRoughCircleSearchSearchDataParam::LoadModelFromFile | 791–990 | 严格读回搜索 Data 参数 |
| CBaseRoughCircleSearchSearchGuiParam::SaveModelToFile | 992–1009 | 只存每个找圆的“显示拟合点”开关 |
| CBaseRoughCircleSearchSearchGuiParam::LoadModelFromFile | 1011–1037 | 读回上述开关 |
| CBaseRoughCircleSearchTrainResult::SaveModelToFile | 1039–1070 | 训练结果写 XML（模板原点、清晰度、训练图上拟合圆） |
| CBaseRoughCircleSearchTrainResult::LoadModelFromFile | 1072–1140 | 读回训练结果 |
| CBaseRoughCircleSearchTool::CBaseRoughCircleSearchTool() | 1142–1345 | 默认构造：GUI 图元缺省几何、颜色、标签、GUID 关键字、各参数缺省值 |
| CBaseRoughCircleSearchTool::CBaseRoughCircleSearchTool(&) | 1347–1516 | 拷贝构造：重建 GUI，拷参数/图像/训练标志，按粗定位类型拷 Quick 或 Pattern 模型 |
| CBaseRoughCircleSearchTool::operator= | 1518–1697 | 赋值：先清 GUI 与结果，其余同拷贝构造 |
| CBaseRoughCircleSearchTool::~CBaseRoughCircleSearchTool | 1699–1704 | 析构：清 GUI、清结果 |
| CBaseRoughCircleSearchTool::GetSearchToolType | 1707–1710 | 返回 eBaseRoughCircleSearchTool |
| CBaseRoughCircleSearchTool::SetDisplay | 1713–1735 | 绑定主显示控件并刷新训练/结果图元 |
| CBaseRoughCircleSearchTool::SetTrainResultDisplay | 1738–1751 | 绑定右侧训练结果小显示控件 |
| CBaseRoughCircleSearchTool::GetDisplay | 1754–1757 | 取主显示控件 |
| CBaseRoughCircleSearchTool::GetTrainResultDisplay | 1760–1763 | 取训练结果显示控件 |
| CBaseRoughCircleSearchTool::SetGuiKeyText | 1766–1781 | 换图元关键字前缀（空或相同则拒绝） |
| CBaseRoughCircleSearchTool::GetGuiKeyText | 1784–1789 | 取关键字前缀 |
| CBaseRoughCircleSearchTool::ShowTrainGui | 1792–1799 | 训练图元显隐 |
| CBaseRoughCircleSearchTool::ShowTrainResultGui | 1802–1805 | 未实现，恒返回 false |
| CBaseRoughCircleSearchTool::ShowSearchResultGui | 1808–1815 | 结果图元显隐 |
| CBaseRoughCircleSearchTool::UpdateTrainGuiDisplay | 1818–1969 | 按阶段索引决定显示哪些训练图元，加入交互容器 |
| CBaseRoughCircleSearchTool::UpdateSearchResultGuiDisplay | 1971–2091 | 结果图元显隐并加入静态容器 |
| CBaseRoughCircleSearchTool::UpdateGuiDisplay | 2093–2102 | 训练+结果+掩膜三者刷新 |
| CBaseRoughCircleSearchTool::SetTrainDataParam | 2105–2120 | 类型校验后写入 m_tmpTrainDataParam |
| CBaseRoughCircleSearchTool::GetTrainDataParam | 2123–2138 | 读出 m_tmpTrainDataParam |
| CBaseRoughCircleSearchTool::SetTrainGuiParam | 2141–2158 | 写入 m_tmpTrainGuiParam 并推到 GUI |
| CBaseRoughCircleSearchTool::GetTrainGuiParam | 2161–2178 | 先从 GUI 拉回再读出 |
| CBaseRoughCircleSearchTool::SetTrainImage | 2181–2186 | 设临时训练图 |
| CBaseRoughCircleSearchTool::GetTrainImage | 2189–2194 | 取临时训练图 |
| CBaseRoughCircleSearchTool::SetMaskImage | 2197–2203 | 设掩膜图并送入掩膜编辑器 |
| CBaseRoughCircleSearchTool::GetMaskImage | 2206–2216 | 若 GUI 掩膜为准则从编辑器取 |
| CBaseRoughCircleSearchTool::QuickToolTrain | 2218–2343 | 几何定位（QuickSearch）训练 + 清晰度 + 模板原点 |
| CBaseRoughCircleSearchTool::PatternToolTrain | 2345–2486 | 区域定位（PatternSearchRot）训练 + 清晰度 + 模板原点 |
| CBaseRoughCircleSearchTool::BaseToolTrain | 2488–2504 | “无粗定位”模式：直接提交参数并把两种粗定位标志置真 |
| CBaseRoughCircleSearchTool::CircleToolTrain | 2506–2614 | 在训练图上执行找圆，记录拟合圆为训练结果 |
| CBaseRoughCircleSearchTool::Train | 2617–2669 | 按阶段索引/粗定位类型分派训练 |
| CBaseRoughCircleSearchTool::GetTrainResultImage | 2672–2713 | 取训练结果图（模板图/区域图/整图） |
| CBaseRoughCircleSearchTool::GetTrainResult | 2716–2731 | 读出 m_tmpTrainResult |
| CBaseRoughCircleSearchTool::SetTrainResult | 2733–2748 | 写入 m_tmpTrainResult |
| CBaseRoughCircleSearchTool::IsTrained | 2751–2775 | 阶段 0 看粗定位标志，阶段 1 看找圆标志，其余 false |
| CBaseRoughCircleSearchTool::SetTrainState | 2777–2800 | 按阶段强制设训练标志 |
| CBaseRoughCircleSearchTool::SetSearchDataParam | 2803–2818 | 写入 m_tmpSearchDataParam |
| CBaseRoughCircleSearchTool::GetSearchDataParam | 2821–2836 | 读出 m_tmpSearchDataParam |
| CBaseRoughCircleSearchTool::SetSearchGuiParam | 2839–2856 | 写入 m_tmpSearchGuiParam 并刷新 |
| CBaseRoughCircleSearchTool::GetSearchGuiParam | 2859–2876 | 读出 m_tmpSearchGuiParam |
| CBaseRoughCircleSearchTool::QuickToolSearch | 2878–3015 | 阶段 0 调试：几何粗定位只画框/十字，不产出结果 |
| CBaseRoughCircleSearchTool::PatternToolSearch | 3017–3129 | 阶段 0 调试：区域粗定位只画框/十字 |
| CBaseRoughCircleSearchTool::BaseToolSearch | 3131–3146 | 阶段 0 调试“无粗定位”：只校验标志 |
| CBaseRoughCircleSearchTool::CircleToolSearch | 3148–3250 | 阶段 1 调试：在 GUI 原位找圆并画圆/圆心/拟合点 |
| CBaseRoughCircleSearchTool::CircleToolInspectSearch | 3252–3495 | 阶段 2 调试：找圆 + 圆心偏移 + 半径检测 + 交点显示 |
| CBaseRoughCircleSearchTool::CircleCoordInspect | 3497–3552 | 圆心偏移（直角像素/直角半径倍/极坐标） |
| CBaseRoughCircleSearchTool::CircleRadiusInspect | 3554–3572 | 半径上下限检测，记录当前半径（3 位小数） |
| CBaseRoughCircleSearchTool::BaseQuickToolSearch | 3574–4061 | **运行期**：几何粗定位 → 位姿跟随 → 找圆 → 偏移/检测 → 组装结果 |
| CBaseRoughCircleSearchTool::BasePatternToolSearch | 4063–4532 | **运行期**：区域粗定位版，流程同上 |
| CBaseRoughCircleSearchTool::BaseCircleToolSearch | 4534–4892 | **运行期**：无粗定位，找圆工具固定在训练位置 |
| CBaseRoughCircleSearchTool::Search | 4895–4961 | 清结果、错误码归零，按阶段/粗定位类型分派搜索 |
| CBaseRoughCircleSearchTool::GetResultNum | 4964–4967 | 结果个数 |
| CBaseRoughCircleSearchTool::GetResult | 4970–4980 | 按下标取结果（越界返回 false） |
| CBaseRoughCircleSearchTool::LoadModelTrainPatternImage | 4983–5141 | 从模板目录读 Model.xml+Model.bmp，裁出训练区域小图 |
| CBaseRoughCircleSearchTool::LoadModelFromFile | 5144–5393 | 加载完整模板（xml、bmp、mask、ptq/pts），三个训练标志置真 |
| CBaseRoughCircleSearchTool::SaveModelToFile | 5395–5545 | 保存完整模板（目录不存在则创建） |
| CBaseRoughCircleSearchTool::UpdateTrainGuiData | 5547–5611 | GUI ↔ m_tmpTrainGuiParam 双向同步 |
| CBaseRoughCircleSearchTool::UpdateSearchGuiData | 5613–5665 | 结果图元颜色/线宽刷新（拉回方向为空） |
| CBaseRoughCircleSearchTool::UpdateDisplayEditMask | 5668–5689 | 掩膜编辑器与对话框掩膜同步 |
| CBaseRoughCircleSearchTool::ClearGraphicsArray | 5692–5697 | 清空图元指针数组 |
| CBaseRoughCircleSearchTool::ClearAllGui | 5700–5707 | 清训练+结果图元 |
| CBaseRoughCircleSearchTool::ClearResult | 5710–5728 | 清结果图元、结果数组、各图元指针数组 |
| CBaseRoughCircleSearchTool::SetGuiByCam | 5730–5772 | 相机分辨率变化时按比例缩放训练图元 |
| CBaseRoughCircleSearchTool::ClearTrainGui | 5774–5804 | 从交互容器移除训练图元 |
| CBaseRoughCircleSearchTool::ClearResultGui | 5806–5867 | 从静态容器移除结果图元 |
| CBaseRoughCircleSearchTool::GetPatternImage | 5870–5917 | 从临时训练图裁出模板区域 |
| CBaseRoughCircleSearchTool::RestoreTrainParam | 5920–5927 | 训练参数回滚到已提交值 |
| CBaseRoughCircleSearchTool::RestoreSearchParam | 5930–5936 | 搜索参数回滚到已提交值 |
| CBaseRoughCircleSearchTool::SetLanguage | 5938–5987 | 中英文标签切换（仅 0/1） |
| CBaseRoughCircleSearchTool::ShowSearchResultRect | 5989–6006 | 生成粗定位结果仿射框图元 |
| CBaseRoughCircleSearchTool::ShowSearchResultCross | 6008–6041 | 生成粗定位参考点十字（阶段 0 才显示坐标标签） |
| CBaseRoughCircleSearchTool::ShowSearchResultCircleCenter | 6043–6069 | 生成圆心十字（带坐标标签） |
| CBaseRoughCircleSearchTool::ShowSearchResultAuxiCross | 6071–6092 | 生成辅助点（直线与圆交点）十字 |
| CBaseRoughCircleSearchTool::ShowSearchResultCircle | 6094–6125 | 生成结果圆（NG 时红色线宽 2） |
| CBaseRoughCircleSearchTool::ShowSearchResultLineSeg | 6127–6151 | 生成过圆心直径线段 |
| CBaseRoughCircleSearchTool::ShowFindFitPoint | 6153–6189 | 画找圆拟合点（用/弃两色） |
| CBaseRoughCircleSearchTool::GetResultErrInfo | 6191–6307 | 错误码 → 中英文文本 |

### B. BaseRoughCombineSearchTool.h 中的定义（结构体、内联函数、宏引用）

| 名称 | 起止行 | 作用 |
|---|---|---|
| struct _FindLineParam / FindLineParam | 13–239 | 20260303 新增：找线工具参数（直接与 GUI 交互，不经界面） |
| _FindLineParam::_FindLineParam() | 29–48 | 缺省值 |
| _FindLineParam::SaveModelToFile | 50–122 | 写 XML（含掩膜） |
| _FindLineParam::LoadModelFromFile | 124–236 | **宽松**读取：键存在才赋值 |
| struct tagBaseRoughCombineSearchTrainDataParam | 242–319 | 两套粗定位训练参数 + 是否启用找线 |
| tagBaseRoughCombineSearchTrainDataParam() | 275–309 | 缺省值 |
| tagBaseRoughCombineSearchTrainDataParam::GetSearchToolType | 311–314 | 返回 eBaseRoughCombineSearchTool |
| struct tagBaseRoughCombineSearchTrainGuiParam | 322–379 | 两套训练/搜索矩形、参考点、辅助参考点 + FindLineParam[2] |
| tagBaseRoughCombineSearchTrainGuiParam() | 353–369 | 可见性缺省 |
| tagBaseRoughCombineSearchTrainGuiParam::GetSearchToolType | 371–374 | 同上 |
| struct tagBaseRoughCombineSearchSearchDataParam | 382–482 | 两套搜索参数 + 结果序号 + 距离检测 + 跟随修正 |
| tagBaseRoughCombineSearchSearchDataParam() | 427–472 | 缺省值 |
| tagBaseRoughCombineSearchSearchDataParam::GetSearchToolType | 474–477 | 同上 |
| struct tagBaseRoughCombineSearchSearchGuiParam | 485–514 | 两套结果显隐 + 线段点显隐 |
| tagBaseRoughCombineSearchSearchGuiParam() | 495–504 | 全 true |
| tagBaseRoughCombineSearchSearchGuiParam::GetSearchToolType | 506–509 | 同上 |
| struct tagBaseRoughCombineSearchTrainResult | 517–556 | 两套模板原点、第二参考点、清晰度 |
| tagBaseRoughCombineSearchTrainResult() | 533–546 | 缺省 0 / 清晰度 1.0 |
| tagBaseRoughCombineSearchTrainResult::GetSearchToolType | 548–551 | 同上 |
| class CBaseRoughCombineSearchTool | 560–808 | 组合粗定位工具类声明（实现见 BaseRoughCombineSearchTool.cpp，另分片） |
| struct _CornerResult / CornerResult（类内私有） | 648–656 | 两条线段 + 交点 + 有效标志 |
| _CornerResult::_CornerResult() | 652–655 | bValid=false |
| struct _LineToolSearchTransData / LineToolTransData | 658–662 | 找线跟随粗定位用的位姿（结果位置、结果弧度、模板原点） |
| 宏引用 BASE_CORNER_LINE_TOOL_NUM | 351,802–806 | =2（BaseSearchTool.h:46） |
| 宏引用 MAXRESNUM | 792–806 | =50（BaseSearchTool.h:45） |

### C. CBaseRoughCombineSearchTool 成员函数声明（头文件 563–713，仅声明）

| 声明 | 行 | 说明 |
|---|---|---|
| CBaseRoughCombineSearchTool() / (&) / operator= / ~CBaseRoughCombineSearchTool | 563–566 | 构造、拷贝、赋值、析构 |
| GetSearchToolType | 571 | 工具类型 |
| SetDisplay / GetDisplay / SetTrainResultDisplay / GetTrainResultDisplay / SetTrainResultDisplay1 / GetTrainResultDisplay1 | 574–579 | 主显示 + 两个训练结果小窗（工具 0 / 工具 1） |
| SetGuiKeyText / GetGuiKeyText / ShowTrainGui / ShowTrainResultGui / ShowSearchResultGui / UpdateGuiDisplay / ClearAllGui / ClearResult / SetGuiByCam | 580–588 | 与圆工具同名接口 |
| SetTrainDataParam / GetTrainDataParam / SetTrainGuiParam / GetTrainGuiParam / SetTrainImage / GetTrainImage | 591–596 | 训练参数存取 |
| SetMaskImage / GetMaskImage / SetMaskImage1 / GetMaskImage1 | 597–600 | 两套掩膜 |
| Train / IsTrained / SetTrainState / GetTrainResultImage / GetTrainResultImage1 / GetTrainResult / SetTrainResult / GetPatternImage / RestoreTrainParam | 601–609 | 训练 |
| SetSearchDataParam / GetSearchDataParam / SetSearchGuiParam / GetSearchGuiParam / Search / GetResultNum / GetResult / RestoreSearchParam | 612–619 | 搜索 |
| LoadModelFromFile / SaveModelToFile / LoadModelTrainPatternImage / SetLanguage / GetResultErrInfo | 622–627 | 持久化、语言、错误 |
| UpdateTrainGuiData / UpdateSearchGuiData / ClearGraphicsArray / UpdateTrainGuiDisplay / UpdateSearchResultGuiDisplay / ClearTrainGui / ClearResultGui / UpdateDisplayEditMask / UpdateDisplayEditMask1 | 631–639 | 私有 GUI |
| QuickToolTrain / PatternToolTrain / QuickToolTrain1 / PatternToolTrain1 / LineToolTrain | 641–646 | 两套粗定位训练 + 找线训练（20260303） |
| LineToolSearch / ShowSearchResultLine | 664–665 | 找线搜索（输入 LineToolTransData，输出 CornerResult） |
| QuickToolSearch / PatternToolSearch / QuickToolSearch1 / PatternToolSearch1 | 667–670 | 单工具调试搜索 |
| BaseQuickQuickSearch / BaseQuickQuickSearch2 / BaseQuickQuickInspect | 672–674 | 几何+几何：定位 / 定位 2 / 检测 |
| BaseQuickPatternSearch / BaseQuickPatternSearch2 / BaseQuickPatternInspect | 676–678 | 几何+区域 |
| BasePatternQuickSearch / BasePatternQuickSearch2 / BasePatternQuickInspect | 680–682 | 区域+几何 |
| BasePatternPatternSearch / BasePatternPatternSearch2 / BasePatternPatternInspect | 684–686 | 区域+区域 |
| ShowSearchResultRect / ShowSearchResultRect1 / ShowSearchResultCross / ShowSearchResultCross1 / ShowSearchResultLineCross / ShowSearchResultAux0Cross / ShowSearchResultAux0Cross1 / ShowSearchResultLineSeg | 689–710 | 结果图元 |
| TransferCheckSearchToolSearchRect / TransformPos | 712–713 | 第二工具搜索框跟随第一工具结果变换；点变换 |

---

## 工作原理

### 1. 工具组成与 sv* 算法库对应

CBaseRoughCircleSearchTool = 一个粗定位工具（二选一，或不用）+ BASE_CIRCLE_TOOL_NUM 个找圆工具（**宏值为 1**，BaseSearchTool.h:49）。成员见 BaseRoughCircleSearchTool.h:423-425：

| 角色 | sv 类 | 本文件调用 |
|---|---|---|
| 几何定位（粗定位类型 0） | `scQuickSearchTool` | SetGranularity/SetNoiseThre/SetLengthThre/Train/GetModelOrigin；SetNumToFind/SetAcceptThreshold/SetDofZoneRotate/SetDofNominalSize/SetDofZoneSize/Execute/GetResultNum/SortByCoordXY/GetResult；Load/SaveTrainModelToBinaryFile（.ptq） |
| 区域定位（粗定位类型 1） | `scPatternSearchRot` | SetDofRotateCycle/SetAccuracy/SetCoarsestScale/SetDofNominalRotate/SetDofZoneRotate/Train/GetPatternOrigin；SetAcceptNum/SetAcceptScore/Execute/GetResultNum/SortByCoordXY/GetResult；.pts |
| 找圆 | `scFindCircle` | SetCaliperNum/SetCaliperMasked/SetCaliperParams/SetCenterRadiusAngleStartAngleSpan/SetOutLineNum/EnableCaliperSortByScore/SetCaliperProperty/Execute(img, circle, rms)/GetUsed/GetFitData |
| 清晰度 | `scImageSharpness::Execute(img, rect, score)` | 训练记基准，搜索算比值过滤 |
| 直线与圆求交 | `sfInterSectLineCircle(line, circle, bIntersect, pts)` | 结果模式 1/2 |
| 模板图读写 | `scDIB` Init/GetImage/Write | Model.bmp / Mask.bmp |
| XML | `vcXMLConfigurator` | Model.xml |

粗定位类型 `m_nBaseRoughSearchToolIndex`：0 = 几何（Quick），1 = 区域（Pattern），2 = 不用粗定位（找圆固定在训练位置）。

### 2. 阶段索引状态机 `m_nBaseSearchToolIndex`

基类缺省 -1（BaseSearchTool.cpp:25）。对话框各页签切换时改写：
- 0：粗定位页（DlgBaseQuickTool / DlgBasePatternTool 处理本类型）
- 1：找圆页（DlgBaseCircleTool.cpp:649/732/789）
- 2：圆检测页（DlgBaseCircleInspectTool.cpp:398/452/503）

运行期对象由拷贝构造得到（vsBaseVisionAlign.cpp:41431、DlgSearch.cpp:2306），拷贝构造未显式调用基类拷贝构造，基类走缺省构造 → 索引恢复为 **-1**（运行态）。

| 索引 | Train()（2617–2669） | Search()（4895–4961） | IsTrained() |
|---|---|---|---|
| -1 | 不做事，返回 false | 粗定位类型 0→BaseQuickToolSearch，1→BasePatternToolSearch，2→BaseCircleToolSearch | false |
| 0 | 0→QuickToolTrain，1→PatternToolTrain，2→BaseToolTrain | 0→QuickToolSearch，1→PatternToolSearch，2→BaseToolSearch（仅预览） | Quick‖Pattern |
| 1 | CircleToolTrain | CircleToolSearch（找圆预览） | Circle |
| 2 | 直接 true（检测无训练） | CircleToolInspectSearch | false |

Search 一开始 `ClearResult()` 且 `m_nResultErrNumber=0`（4897-4898）。**只有 -1 分支会往 m_SearchResultArray 推结果**；0/1/2 只画图，GetResultNum 恒 0。

### 3. 参数结构与缺省值

**训练 Data**（h:15-78，构造 1250-1263、1312-1314 覆盖部分值）

| 字段 | XML 键 | 缺省 | 含义 |
|---|---|---|---|
| m_nImageChannel（基类） | ImageChannel | 基类 | 彩色图转灰度所取通道，供 GetProcessImage |
| m_nBaseRoughSearchToolIndex | BaseRoughSearchToolIndex | 0 | 粗定位类型 0/1/2 |
| m_CoarseScale | CoarseScale | 构造时取 PatternSearch 当前值（结构缺省 CoarseScale1） | 区域定位最粗层 |
| m_Accuracy | Accuracy | 同上（结构缺省 AccuracyFine） | 区域定位精度 |
| m_dAngleLow / High | AngleLow/AngleHigh | -10 / +10（度） | **区域定位训练时**的角度范围 |
| m_nCycleNumber | CycleNumber | 1 | 区域定位旋转周期 |
| m_dGrau | Grau | 构造时取 Quick 当前值（结构缺省 2.0） | 几何颗粒度 |
| m_lNoiseThre | NoiseThre | 同上（10） | 几何噪声阈值 |
| m_lLengthThre | LengthThre | 同上（20） | 几何特征长度阈值 |
| m_bMaskEnable | MaskEnable | false | 是否用掩膜训练 |
| m_bCircleParaSame | CircleParaSame | true | 多圆参数相同（本文件不用其逻辑） |
| m_dCircleContrastThre[i] | CircleTrainData_i/CircleContrastThre | 10.0 | 卡尺对比度阈值 |
| m_lCircleFilterHalfWidth[i] | …/CircleFilterHalfWidth | 1 | 卡尺滤波半宽（像素） |
| m_nCircleOutPointNum[i] | …/CircleOutPointNum | 10 | 拟合剔除的局外点**个数** |
| m_edgePropertyCircle[i] | …/edgePropertyCircle | eDontCare | 边缘极性 |
| m_bCircleSortByScore[i] | …/CircleSortByScore | true | 卡尺候选按分数排序 |
| m_bCircleEnableDualEdge[i] | …/CircleEnableDualEdge | false | 双边缘（边缘对） |
| m_bDlgGUIMask | 不持久化 | true | 掩膜以对话框为准 / 以 GUI 编辑器为准 |

**训练 GUI**（h:81-146，构造 1159-1205、1303-1323）

| 字段 | XML 键 | 缺省 |
|---|---|---|
| m_PatternTrainRect | PatternTrainRect{OriginX,OriginY,SizeX,SizeY} | GUI 中心(350,240) 100×100 |
| m_QuickTrainAffineRect | QuickTrainAffineRect{CenterX,CenterY,XLength,YLength,XRotation,Skew}（弧度） | (350,240) 100×100，0,0 |
| m_SearchRect | SearchRect{OriginX..SizeY} | 中心(350,240) 652×380 |
| m_ModelPoint / m_bModelPointVisible | ModelPoint{CenterX,CenterY,ModelPointVisible} | (350,240) / true |
| m_CircleCenter[i] / m_dCircleRadius[i] | CircleTrainGUI_i/CircleCenter{CenterX,CenterY}、CircleRadius | GUI (350,240) r=100（结构缺省 (200,200)，被构造覆盖） |
| m_CircleArcStart[i] / m_CircleArcSpan[i] | CircleArcStart / CircleArcSpan（弧度） | 0 / 2π |
| m_nCircleCaliperNum[i] | CircleCaliperNum | 20 |
| m_dCircleCaliperProjectLen[i] | CircleCaliperProjectLen | 来自 GUI SetCaliperParams(20,eInward,50,20,true) 的投影长（推定 20） |
| m_dCircleCaliperSearchLen[i] | CircleCaliperSearchLen | 同上（推定 50） |
| m_CircleCaliperInwardMode[i] | CircleCaliperInwardMode | eInward |
| m_bCircleCaliperVisible[i] | CircleCaliperVisible | false |
| m_bCircleCaliperMask[i] | CircleCaliperMask | false（true 时 GUI 允许编辑掩膜 DOF） |
| m_vdCircleCaliperMaskData[i] | MaskParam/MaskDataNum + MaskData%d | 空 |
| m_vbCircleCaliperMask[i] | MaskParam/EnableMaskDataNum + EnableMaskData%d（0/1） | 空 |
| m_bQuickFeature / m_bTrainRectVisible / m_bSearchRectVisible / m_bCircleVisible | **不持久化** | true |

**搜索 Data**（h:149-227，构造 1273-1300）

| 字段 | XML 键 | 缺省 | 含义 |
|---|---|---|---|
| m_nSearchNum | SearchNum | 1 | 粗定位候选个数 |
| m_bEnableSharpness / m_dSharpThre | EnableSharpScore / SharpThre | false / 0.5 | 清晰度比值阈值 |
| m_dAcceptScore | AcceptScore | 0.8 | 接收分数（Quick: AcceptThreshold；Pattern: AcceptScore） |
| m_dAngleLow / High | AngleLow / AngleHigh | -5 / +5（度） | **仅几何定位**搜索角度 |
| m_dSizeLow / High | SizeLow / SizeHigh | 1.0 / 1.0 | **仅几何定位**缩放范围 |
| m_bCoordSortEnable / Method / OrderX / OrderY / Gap | CoordSort* | false / eCoordXOnly / 升 / 升 / 64 | 候选按坐标排序 |
| m_nCircleResult | CircleResult | 0 | 结果模式 0 圆心 / 1 水平直径 / 2 垂直直径 |
| m_bCircleCenterOffset | CircleCenterOffset | FALSE | 圆心偏移开关 |
| m_nCircleCenterCoordMode | CircleCenterCoordMode | 0 | 0 直角 / 1 极坐标 |
| m_nCircleCenterMoveMode | CircleCenterMoveMode | 0 | 直角下：0 像素 / 1 半径倍数 |
| m_dCircleCenterLengthX/Y | CircleCenterLengthX/Y | 0 | 像素偏移量 |
| m_dCircleCenterRadiusX/Y | CircleCenterRadiusX/Y | 0 | 半径倍数偏移 |
| m_dCircleCenterAngle / Radius | CircleCenterAngle / CircleCenterRadius | 0 / 0 | 极坐标角（度）与半径倍数 |
| m_bRadiusInspect / m_dRadiusMin / m_dRadiusMax | RadiusInspect / RadiusMin / RadiusMax | FALSE / 0 / 0 | 半径检测（像素） |
| m_dCurRadius | **不持久化** | 0 | 最近一次半径（3 位小数） |

**搜索 GUI**：只持久化 CircleSearchGui_i/CircleShowFitPoint（缺省 false）；拟合点 OK 色 RGB(255,255,0)、NG 色 RGB(255,0,0)（h:255-256）。

**训练结果**：ModelX/ModelY（模板原点）、Sharpness（基准清晰度，失败时 1）、CircleTrainResult_i{CircleCenterX,CircleCenterY,CircleRadius}（训练图上拟合圆）。

所有浮点以 `%f` 存（6 位小数），整型/布尔以 `%d`。

### 4. 训练流程

公共前处理（2251-2267 等）：若训练图 `PixelSize()!=1`（彩色），建 8 位灰度缓冲，`GetProcessImage(&m_tmpTrainDataParam, src, dst)` 按通道转换；**掩膜图也同样转换**。

**QuickToolTrain（2218-2343）**
1. `m_bQuickTrainOK=false; err=0`；从 GUI 拉参数（UpdateTrainGuiData(true)）。
2. 设颗粒度/噪声/长度阈值，任一失败 err=-1。
3. 掩膜启用时从编辑器取掩膜图。
4. `Train(img[,mask], QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)`；失败先刷新 GUI（清掉旧轮廓），err=-1。
5. 清晰度 = `scImageSharpness(img, QuickTrainAffineRect.BoundingBox())`，失败记 1。
6. `GetModelOrigin` → TrainResult.ModelX/Y。
7. 提交：tmp → 正式（图像、掩膜、训练 Data/GUI、结果）。

**PatternToolTrain（2345-2486）**
1. `SetDofRotateCycle(CycleNumber)`、`SetAccuracy`、`SetCoarsestScale`，失败 err=-11。
2. 角度：若 |Low−High| < DBL_EPSILON → `SetDofNominalRotate(Low°)`，否则 `SetDofZoneRotate(Low°, High°, 360°)`。**区域定位的角度在训练时就固定**，搜索时不再设角度。
3. `Train(img[,mask], ModelPoint, &PatternTrainRect)`，失败 err=-11。
4. 清晰度在 PatternTrainRect 上算；`GetPatternOrigin` → ModelX/Y；提交。

**BaseToolTrain（2488-2504）**：只拉 GUI、把 Quick/Pattern 两个标志都置 true 并提交参数（粗定位类型 2 用）。

**CircleToolTrain（2506-2614）**：对每个找圆 i：按 tmp GUI 参数配卡尺（个数、掩膜、方向、搜索长、投影长）、圆环（圆心、半径、起始角、跨度）、局外点个数、按分数排序、卡尺属性；在训练图上 `Execute`，失败 err = −31−i。成功则把拟合圆（圆心、半径）写入 TrainResult 并提交（不提交掩膜图）。**这份训练拟合圆在搜索中不被使用**，搜索仍以 GUI 圆环几何为基准。

卡尺属性规则（2560-2576，所有搜索函数相同）：
- 双边缘关：`SetCaliperProperty(contrast, pol, halfWidth)`
- 双边缘开：第二极性取反——DarkToLight↔LightToDark，DontCare 仍 DontCare；`SetCaliperProperty(contrast, pol, pol2, halfWidth)`。

### 5. 运行期搜索（索引 -1）：粗定位 → 位姿跟随 → 找圆 → 偏移/检测 → 结果

以 BaseQuickToolSearch（3574-4061）为准；BasePatternToolSearch（4063-4532）只在粗定位部分不同。

**步骤 1：前置校验**
- Quick 版：`!m_bQuickTrainOK` → -2；`!m_bCircleTrainOK` → -36。
- Pattern 版：`!m_bPatternTrainOK` → -12；`!m_bCircleTrainOK` → -36。

**步骤 2：粗定位参数**
- Quick：`SetNumToFind(SearchNum)`、`SetAcceptThreshold(AcceptScore)`、`SetDofZoneRotate(AngleLow°, AngleHigh°, 360°)`、`SetDofNominalSize(1.0)`、`SetDofZoneSize(SizeLow, SizeHigh, 5)`；任一失败 -1。
- Pattern：`SetAcceptNum(SearchNum)`、`SetAcceptScore(AcceptScore)`；失败 -11。
- 彩色图转灰度失败：Quick -1 / Pattern -11。

**步骤 3：执行**：`Execute(img, m_TrainGuiParam.m_SearchRect)`（搜索框用**已提交**的训练 GUI 参数）；失败或结果数 ≤0 → -1 / -11。若开坐标排序，`SortByCoordXY(Gap, Method, OrderX, OrderY)`。

**步骤 4：遍历候选** `i = 0 .. min(nResultNum, MAXRESNUM=50)-1`：
1. 清晰度过滤（启用时）：`s = Sharpness(MatchRect) / m_TrainResult.m_dSharpness`；若清晰度计算成功且 `s < SharpThre` → 跳过该候选（continue）；计算失败则不过滤。
2. 位姿：P = 结果位置（参考点在搜索图中的位置），θ = 结果旋转（弧度），p0 = 模板原点（GetModelOrigin / GetPatternOrigin）。平移
   t = P − R(θ)·p0，其中 R(θ) = [[cosθ, −sinθ],[sinθ, cosθ]]（3707-3709）。
3. 画粗定位框与十字。
4. 找圆工具跟随（3734-3743）：训练 GUI 圆心 c → c' = R(θ)·c + t（等价 c' = P + R(θ)(c − p0)）；半径 r 不变；起始角 = θ + ArcStart，跨度不变。其余卡尺参数取 m_TrainGuiParam / m_TrainDataParam（已提交）。**缩放不参与**（即使 SizeLow≠SizeHigh）。
5. `Execute` 找圆，失败 err = −31−j 并**立即返回 false**（整次搜索失败，不尝试下一个候选）。
6. `CircleCoordInspect(ResCircle[0])`：圆心偏移（见 §6），模式非法返回 false（错误码不设）。
7. `CircleRadiusInspect(r)`：失败则画红色 NG 圆、圆心、拟合点，返回 false（错误码不设）；成功画正常圆。
8. 按结果模式组装 CSearchResult（见下），push 到 m_SearchResultArray。

**步骤 5**：循环后数组为空 → false（例如全部被清晰度过滤，此时错误码仍为 0）；否则提交搜索参数（tmp → 正式），返回 true。

**结果模式 m_nCircleResult**（3818-4044）：

| 模式 | 主点 (m_dPosX, m_dPosY) | 辅助点 0 (m_vdAuxiliaryPosX/Y[0]) | m_dAngle | m_dScore | 附带 |
|---|---|---|---|---|---|
| 0 圆心 | 偏移后的圆心 | 不填 | 粗定位旋转（度） | **1.0** | m_vTrainSearchRect（粗定位 MatchRegion）、m_vCircleSearchResult{圆心, 半径} |
| 1 过圆心水平线 | 交点中 **X 较小者**（左） | X 较大者（右） | 粗定位旋转（度） | 粗定位分数 | + m_vLineSegSearchResult{P1=主点, P2=辅助点}，图上画两交点和线段 |
| 2 过圆心垂直线 | 交点中 **Y 较小者**（图像上方） | Y 较大者（下方） | 粗定位旋转（度） | 粗定位分数 | 同上 |

模式 1/2 的直线固定为图像坐标系水平（0 rad）或竖直（90°），**不随粗定位角度旋转**；交点数 ≠2 → -35。数学上交点即 (cx∓r, cy) 或 (cx, cy∓r)。default（非 0/1/2）：推入一个空的 CSearchResult（字段全为缺省值）。

**BaseCircleToolSearch（4534-4892，粗定位类型 2）**：校验 Quick、Pattern 标志（-21）与 Circle 标志（-36）；找圆工具放在 GUI 原位；偏移、半径检测同上；结果模式同上但 **m_dAngle 恒 0.0、m_dScore 恒 1.0**，不带 m_vTrainSearchRect；只产出 1 个结果。

### 6. 圆心偏移 CircleCoordInspect（3497-3552）

仅 `m_bCircleCenterOffset` 为真时生效，改写传入圆的圆心，半径不变（参数取 **m_tmpSearchDataParam**）：
- 直角 + 像素（Coord=0, Move=0）：c ← c + (Lx, Ly)
- 直角 + 半径倍（Coord=0, Move=1）：c ← c + (Rx·r, Ry·r)
- 极坐标（Coord=1）：c ← c + ρ·r·(cos α, sin α)，α = CircleCenterAngle（**度**），ρ = CircleCenterRadius（半径倍数）
- 其他模式组合 → 返回 false。

图像坐标 y 向下，α 为正时视觉上顺时针。偏移发生在“画结果圆”与“组装结果”之前，所以显示的圆、模式 1/2 的直线都基于偏移后的圆心。

### 7. 半径检测 CircleRadiusInspect（3554-3572）

开启时：`m_dCurRadius = atof(format("%.3f", r))`（四舍五入到 3 位小数，供界面显示）；判定用**原始 r**：r < Min 或 r > Max → NG。未开启直接通过。

### 8. 调试期搜索（索引 0/1/2）

- QuickToolSearch（2878-3015）/ PatternToolSearch（3017-3129）：同运行期步骤 1–4.1，只画框与十字（十字在阶段 0 带 `序号:(X:%.1f;Y:%.1f)` 标签），返回 Execute 结果。
- BaseToolSearch（3131-3146）：两标志都真才返回 true（-21）。
- CircleToolSearch（3148-3250）：找圆在 GUI 原位，失败 −31−j，画圆/圆心/拟合点，无偏移/检测。
- CircleToolInspectSearch（3252-3495）：同上 + 偏移 + 半径检测 + 模式 1/2 的交点与线段显示（-35），不产出结果。

### 9. 错误码（GetResultErrInfo 6191-6307，前缀 `Err:%d`）

| 码 | 来源 | 英文 / 中文文本 |
|---|---|---|
| -1 | 几何参数设置/转灰度/执行/0 结果、几何训练失败 | Quick Search failed / 几何定位失败 |
| -2 | 几何未训练 | Quick Train is NG / 几何训练未成功 |
| -11 | 区域参数/训练/执行/0 结果 | Pattern Search failed / 区域定位失败 |
| -12 | 区域未训练 | Pattern Train is NG / 区域训练未成功 |
| -21 | 粗定位（类型 2）标志未置 | Rough Train is NG / 粗定位训练未成功 |
| -31…-34 | 第 1…4 个找圆失败（−31−j） | Find Circle1..4 failed / 找圆1..4失败 |
| -35 | 直线与圆交点数 ≠2 | Find the intersection of line failed / 求交点失败 |
| -36 | 找圆未训练 / 找圆阶段转灰度失败 | Line Train is NG / 找线训练未成功（文字写成“线”） |
| 0 | 偏移模式非法、半径 NG、全部候选被清晰度滤掉 | 仅 “Err:0 ” |

语言 0 英文、1 中文，其他语言值只有 `Err:%d`。

### 10. 持久化（模板目录）

`SaveModelToFile(strDir)`（5395-5545）：去尾 `\`，目录不存在则 `CreateDirectory`（单级）。文件：
- `Model.xml`：`<?xml version="1.0" encoding="UTF-8" ?>`，根 `Config` 下依次：`ToolType`（=104）、`CamParam{CamHeight, CamWidth}`、`TrainDataParam`、`TrainGuiParam`、`SearchDataParam`、`SearchGuiParam`、`TrainResult`（内部键见 §3）。
- `Model.bmp`：训练图（m_ImageTrain）。
- `Mask.bmp`：MaskEnable 且掩膜有效时。
- `Model.ptq`（粗定位 0）或 `Model.pts`（粗定位 1）；类型 2 无模型文件。

保存的是**已提交**参数（m_TrainDataParam 等），不是 tmp。

`LoadModelFromFile(strDir)`（5144-5393）：严格按顺序读，任何键缺失 → 整体失败；ToolType 必须 = 104；读 Model.bmp、（掩膜启用时）Mask.bmp、按类型读 ptq/pts。成功后 tmp 与正式参数全部同值，**Quick/Pattern/Circle 三个训练标志无条件置 true**，并把参数推回 GUI。

`LoadModelTrainPatternImage`（4983-5141）：只读 ToolType、TrainDataParam、TrainGuiParam 与 Model.bmp；类型 0 裁 QuickTrainAffineRect 外接矩形，类型 1 裁 PatternTrainRect 外接矩形，类型 2 返回整图。

### 11. GUI 与显示要点（复刻界面时参考）

- 训练图元可见性（1873-1906）：几何框只在阶段 -1/0 且类型 0 显示；区域框类型 1；参考点和搜索框在两者之一时显示；找圆圆环只在阶段 1；掩膜编辑器在 MaskEnable 且粗定位可见时显示。卡尺掩膜开关决定 GUI 是否允许编辑掩膜（eGuiDOFMask）。
- 交互容器键：`<Key>_PatternTrainRect`、`_QuickTrainRect`、`_ModelPoint`、`_SearchRect`、`<Key>_FindCircleTool%d`、`<Key>_QuickTrainFeature`；掩膜编辑器键是固定 `_EditMask`（无前缀）。
- 结果图元：粗定位框（不画中心十字）、红色十字 40×40、圆心红十字带坐标标签、NG 圆红色线宽 2、拟合点为旋转 45° 的 13×13 坐标十字（用到的点黄色、剔除点红色，颜色取 m_SearchGuiParam）。
- UpdateTrainGuiData(false) 中卡尺可见与“圆环可见”互斥（5605-5606）。
- SetGuiByCam（5730-5772）：新旧宽或高任一差 < 10 像素就不缩放；否则 x 方向量乘 W'/W、y 方向量乘 H'/H，圆半径、卡尺投影/搜索长度按宽度比例缩放，参考点高度也按宽度比例（疑似笔误）。

### 12. 组合粗定位工具头文件（BaseRoughCombineSearchTool.h）

**FindLineParam（13-239，20260303 新增）**：找线卡尺参数整体打包，供组合工具“粗定位后用两条线求角点”使用（BASE_CORNER_LINE_TOOL_NUM=2 套）。

| 字段 | XML 键 | 缺省 | 说明 |
|---|---|---|---|
| nCaliperNum | nCaliperNum | 0 | 卡尺个数 |
| dStartX/Y, dEndX/Y | dStartX…dEndY | (0,0)→(100,100) | 找线段起止 |
| dProjectLength / dSearchLength | dProjectLength / dSearchLength | 5 / 20 | 投影长、搜索长 |
| dContrastThreshold | dContrastThreshold | 10 | 对比度阈值 |
| lFilterSize | lFilterSize | 1 | 滤波尺寸 |
| nOutLinePrecent | nOutLinePrecent | 20 | 局外点**百分比**（cpp:3363 以 eRansacRobust 传给 SetOutLinePrecent） |
| bSortByScore | bSortByScore | true | 按分数排序 |
| bOneEdge | bOneEdge | false | false 时用双边缘（cpp:3368） |
| nEdgePolarity1/2 | nEdgePolarity1/2 | eDontCare | 两种极性 |
| dSearchDirection | dSearchDirection（弧度） | 90° | 卡尺搜索方向 |
| vdMaskData / vbMasked | MaskParam{MaskDataNum, MaskData%d, EnableMaskDataNum, EnableMaskData%d} | 空 | 卡尺掩膜 |

与圆工具不同，FindLineParam 的读取是**宽松**的：每个键找到才赋值，缺省值保留——对旧模板向后兼容。

**训练 Data**：工具 0 与工具 1（后缀 1）各一套：粗定位类型、掩膜、CoarseScale1/AccuracyFine、角度 ±10°、周期 1、颗粒度 2.0、噪声 10、长度 20；另 `m_bEnableFindLine`（缺省 false，存键与 cpp:90/275 对应）。

**训练 GUI**：两套区域框/几何框/搜索框/参考点，外加 `m_Aux0ModelPoint(1)`（辅助参考点，缺省不可见）、两套可见性、`m_FindLineParam[2]`。

**搜索 Data**：两套（个数 1、清晰度 false/0.5、分数 0.8、角度 ±5°、缩放 1.0、排序 eCoordXOnly/升/升/64）；`m_nCornerResult`（结果输出序号）；距离检测 `m_bMarkDistance=FALSE`、`m_dPixelRatio=1.0`、`m_dMaxDistance=10.0`、`m_dMinDistance=0.0`、`m_dCurDistance`；`m_bFixWithSearch1=FALSE`（20250925：第二工具搜索框跟随第一工具粗定位结果修正，cpp 中调 TransferCheckSearchToolSearchRect）。距离检测在 cpp:4781-4797 实现为：d = |P1P2|·PixelRatio，Cur = round3(d)，d>Max 或 d<Min → -41。

**训练结果**：两套 ModelX/Y、SecondModelX/Y、Sharpness（缺省 1.0）。

**类布局**：四个粗定位工具（m_PatternSearchTool、m_QuickSearchTool、…1）；两套训练/掩膜/训练结果图；训练标志 m_bQuickTrainOK、m_bPatternTrainOK、m_bQuickTrainOK1、m_bPatternTrainOK1、m_bLineTrainOK；结果图元数组 MAXRESNUM（m_GuiSearchResultRect1 为 2×MAXRESNUM：“一个画检查粗定位搜索结果区域，一个画检查粗定位训练区域”，h:794）；`scFindLine m_FindLineTool[2]`、`scGuiFindLine m_GuiFindLine[2]`、`m_GuiSearchLine[2][MAXRESNUM]`。组合方式 = {几何,区域}×{几何,区域} 四种，每种有 Search / Search2 / Inspect 三个变体（h:672-686），具体流程在 BaseRoughCombineSearchTool.cpp（另分片）。

---

## 接口与调用关系

本范围调用：
- 基类 `CBaseSearchTool`：`GetProcessImage`（彩色转灰度）、`CreateGUID`、`m_iLanguage`、`m_nResultErrNumber`、`GetResultErrNumber`、`m_CamWidth/m_CamHeight`、`m_nBaseSearchToolIndex`（BaseSearchTool.h:265）。
- sv 库：见 §1 表；另 `scGuiAffineRect / scGuiRect / scGuiCross / scGuiCircle / scGuiLineSeg / scGuiCoordCross / scGuiFeaturelet / scGuiEditMask / scGuiFindCircle`、`scGuiDisplay::GetInteractiveContainer/GetStaticContainer/MyInvalidate`。
- 结果类型 `CSearchResult`（BaseSearchTool.h:194-245）：m_dPosX/Y、m_dAngle（度）、m_dScore、m_vdAuxiliaryPosX/Y、m_vTrainSearchRect、m_vCircleSearchResult、m_vLineSegSearchResult。

谁调用本范围：
- `vsBaseVisionAlign.cpp:41305`（工厂 `new CBaseRoughCircleSearchTool`）、`41430-41431`（按类型克隆，走拷贝构造 → 运行态索引 -1）。
- `DlgSearch.cpp:2306`（从缺省工具拷贝）、`DlgSearch.cpp:3032`（新建）。
- `DlgBaseRoughCircleSearchTool.cpp`（主设置对话框）、`DlgBaseQuickTool.cpp:383`、`DlgBasePatternTool.cpp:376/770`（粗定位页）、`DlgBaseCircleTool.cpp:126/329/647-655/730-738/787-795`（找圆页，索引 1）、`DlgBaseCircleInspectTool.cpp:101/146/396-398/450-452/501-503`（检测页，索引 2）。
- 组合工具头文件被 `DlgBaseCombineRoughSearchTool.cpp`、`DlgBaseCombineRoughInspectTool.cpp`、`DlgBasePatternTool.cpp:414/793` 使用。

---

## 复刻要点

1. **阶段语义**：运行态只走 -1 分支；粗定位类型 0/1/2 分别对应“几何+找圆 / 区域+找圆 / 只找圆”。Quartz 的节点化实现可把“粗定位 → 位姿 → 找圆”拆成三个节点，但输出字段必须与下面一致。
2. **位姿跟随公式**：c' = P + R(θ)(c − p0)，起始角加 θ，半径与跨度不变，**不乘缩放**。θ 取粗定位结果角（弧度计算，输出度）。
3. **区域定位的角度只在训练时设定**（相等时用 Nominal，否则 Zone(low, high, 360°)）；搜索时只设个数和分数。几何定位反过来：训练不设角度，搜索设 Zone(low, high, 360°)、NominalSize 1.0、ZoneSize(low, high, 5)。
4. **结果模式**：0 主点=（偏移后）圆心、分数 1.0；1 主点=水平直径左端、辅助点 0=右端；2 主点=竖直直径上端（图像 y 小）、辅助点 0=下端；1/2 分数=粗定位分数；角度=粗定位角（度）；只找圆模式角度 0、分数 1.0。直线固定为图像水平/竖直，不随工件旋转。
5. **圆心偏移在半径检测与输出之前**，作用于结果；极坐标角单位为度，偏移量以半径为单位时乘拟合半径。
6. **失败语义**：任何候选找圆失败或半径 NG → 整次搜索失败（不回退下一候选）；清晰度不达标只跳过该候选；没有任何结果 → 失败。错误码按 §9；半径 NG / 偏移模式非法 / 全部被滤掉时错误码为 0。
7. **清晰度**：比值 = 搜索候选 MatchRect 清晰度 / 训练基准（训练失败时基准 1），比值 < 阈值即丢弃；清晰度计算失败不丢弃。
8. **候选上限 50**（MAXRESNUM），坐标排序在过滤前执行。
9. **双边缘**：第二极性取第一极性的反向，DontCare 不变。
10. **持久化兼容**：若要读 BetterVision 现场模板，需完整解析 Model.xml 的键名、嵌套与顺序（§3、§10），浮点 6 位小数，角度字段中 TrainData/SearchData 的 AngleLow/High 为度，GUI 的 XRotation/Skew/ArcStart/ArcSpan/dSearchDirection 为弧度；ptq/pts 是 sv 库私有二进制，无法直接复用，迁移时需用 Model.bmp + 训练框在 HALCON 中重新训练。
11. 运行态搜索的“搜索参数”取 m_tmpSearchDataParam，“几何/卡尺参数”取 m_TrainGuiParam/m_TrainDataParam（已提交），清晰度基准取 m_TrainResult——加载模板后二者同值，复刻时以模板文件为唯一来源即可。
12. 本工具不直接涉及 PLC 指令或寄存器，输出经 CSearchResult 交给对位流程（vsBaseVisionAlign 系列分片）。

---

## 疑点与缺陷

1. **下标错用（高危）**：BaseQuickToolSearch:3739、BasePatternToolSearch:4212 写成 `m_FindCircleTool[i]`（i 为粗定位候选序号）而不是 `[j]`。数组长度为 1，当 SearchNum>1 且第 2 个候选进入时会越界写到后续成员（m_pGuiDisplay 等，h:425-426），同时真正执行的 `[0]` 仍停在上一个候选的位置。现场一般 SearchNum=1 才没暴露。复刻时不要照抄。
2. 偏移检查写死 `ResCircle[0]`（3784、4256），多圆时会错，当前宏值 1 不触发。
3. 分数口径不一致：模式 0 恒 1.0，模式 1/2 为粗定位分数；只找圆模式恒 1.0。
4. 半径 NG、偏移模式非法、全部候选被清晰度过滤时不设错误码，报 `Err:0`。
5. -36 的文案写成“找线训练未成功 / Line Train is NG”，实为找圆。
6. 先成功的候选已 push，后一候选失败时 Search 返回 false，但 GetResultNum 仍 >0（结果残留）。
7. 拷贝构造类型不符时直接 return（1350-1353），指针成员未初始化，析构时 ClearAllGui 会对野指针调 IsWindow；拷贝构造/赋值还会调用源对象的 UpdateXxxGuiData(true)，改写源对象的 tmp 参数。
8. IsTrained 在运行态（-1）和检测态（2）恒 false。
9. LoadModelFromFile 不论粗定位类型都把三个训练标志置 true；读取严格，旧模板缺任一新键（如 RadiusInspect）就整体加载失败。
10. 训练得到的拟合圆（TrainResult.CircleCenter/Radius）搜索时不用；缩放范围找到的尺度也不传给找圆。
11. SetGuiByCam 判断用 `||`（任一维差 <10 就不缩放），疑应为 `&&`；参考点高度按宽度比例缩放（5750）。
12. 掩膜编辑器容器键固定为 `_EditMask`（1920、5786），多工具同屏会互相覆盖。
13. 彩色图训练时掩膜也经过 GetProcessImage 通道转换；掩膜未启用时仍用可能为空的 m_tmpImageMask 建缓冲。
14. LoadModel/SaveModel 注释写的文件名（ModelImage.bmp、Pattern.ptq、MaskImage.bmp）与实际（Model.bmp、Model.ptq/.pts、Mask.bmp）不符（5147-5151、5398-5402）。
15. 结果模式不在 0/1/2 时会推入一个全缺省的空结果（default 分支）。
16. FindLineParam::LoadModelFromFile 重复查找 dContrastThreshold（h:147-151）；EnableMaskData 某项缺失时 vbMasked 会比计数短；nCaliperNum 缺省为 0。
17. 模式 1/2 的直径固定按图像轴向，粗定位找到的旋转不影响主点/辅助点的选择——工件旋转较大时“左/上”交点会跳变，这是原设计行为，复刻需保留。
18. 角度窗口 `SetDofZoneRotate(..., 360°)` 的第三参（周期 360°）与 `SetDofZoneSize(..., 5)` 的第三参含义在本文件无注释，按原值照抄。
