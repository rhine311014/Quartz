# search-01 搜索工具：基础 Blob 检测工具（粗定位 + 网格 Blob 检测）与基础圆定位工具头文件

> 范围：`VisionASM10/BaseRoughBlobInspectTool.h`（1–414 全读）、`VisionASM10/BaseRoughBlobInspectTool.cpp`（1–5440 全读）、`VisionASM10/BaseRoughCircleSearchTool.h`（1–490 全读）。三文件均 UTF-8 带 BOM。
> 圆工具的 `.cpp` 不在本分片（属 search-02），本笔记只写头文件里的数据结构/缺省值，必要处给出 cpp 行号作交叉引用（标 “交叉引用”）。
> 参照依赖：`BaseSearchTool.h`（宏、`CSearchResult`）、`BaseSearchTool.cpp:20-26,167-205`（基类构造、`GetProcessImage`）、`Include/svBlob.h`、`Include/svBlobSceneDescription.h`、`Include/svHistogram.h`、`Include/svImageSharpness.h`、`Include/svQuickSearch.h`、`Include/svPatternSearchRot.h`、`Include/svDef.h`（GBK 头临时转码阅读，已清理）。

## 覆盖清单

### BaseRoughBlobInspectTool.h（内联定义 + 结构体）

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| struct `CBaseRoughBlobInspectTrainDataParam`（tag…） | 14–55 | 训练 Data 参数：粗定位方式索引、掩模、区域定位金字塔/精度/角度/周期、几何定位颗粒度/噪声/长度阈值 |
| CBaseRoughBlobInspectTrainDataParam::CBaseRoughBlobInspectTrainDataParam | 30–45 | 缺省值（见“参数”节） |
| CBaseRoughBlobInspectTrainDataParam::GetSearchToolType | 47–50 | 返回 `eBaseRoughBlobInspectTool`(=202) |
| struct `CBaseRoughBlobInspectTrainGuiParam` | 58–108 | 训练 GUI：区域训练矩形、几何训练仿射矩形、搜索矩形、参考点、10×10 检测仿射矩形网格及等距排布参数 |
| CBaseRoughBlobInspectTrainGuiParam::CBaseRoughBlobInspectTrainGuiParam | 82–98 | 缺省：可见性全 true、1×1 网格、行/列距 100、当前行列 0 |
| CBaseRoughBlobInspectTrainGuiParam::GetSearchToolType | 100–103 | 返回 202 |
| struct `CBaseRoughBlobInspectSearchDataParam` | 111–194 | 搜索 Data：个数/清晰度/分数/角度/缩放/坐标排序 + 每格 Blob 检测参数与运行时统计 |
| CBaseRoughBlobInspectSearchDataParam::CBaseRoughBlobInspectSearchDataParam | 145–184 | 缺省值；每格阈值 80、面积 [10,100000]、缺陷面积上限 50 |
| CBaseRoughBlobInspectSearchDataParam::GetSearchToolType | 186–189 | 返回 202 |
| struct `CBaseRoughBlobInspectSearchGuiParam` | 197–218 | 搜索 GUI：结果矩形/参考点/Blob 轮廓可见 |
| CBaseRoughBlobInspectSearchGuiParam::CBaseRoughBlobInspectSearchGuiParam | 203–208 | 三个可见性 true |
| CBaseRoughBlobInspectSearchGuiParam::GetSearchToolType | 210–213 | 返回 202 |
| struct `CBaseRoughBlobInspectTrainResult` | 221–244 | 训练结果：模板参考点 ModelX/Y、模板清晰度 |
| CBaseRoughBlobInspectTrainResult::CBaseRoughBlobInspectTrainResult | 228–234 | ModelX=Y=0，Sharpness=1.0 |
| CBaseRoughBlobInspectTrainResult::GetSearchToolType | 236–239 | 返回 202 |
| class `CBaseRoughBlobInspectTool` 声明 | 248–413 | 工具类；成员见“数据结构”节 |

### BaseRoughBlobInspectTool.cpp（全部函数定义，共 81 个）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CBaseRoughBlobInspectTrainDataParam::SaveModelToFile | 16–57 | 写 TrainDataParam XML 键（注意不写 DlgGUIMask） |
| CBaseRoughBlobInspectTrainDataParam::LoadModelFromFile | 59–150 | 按固定顺序读，缺任一键返回失败 |
| CBaseRoughBlobInspectTrainGuiParam::SaveModelToFile | 152–261 | 写训练/搜索矩形、参考点、网格参数及 100 个 `GrayRect_<j><i>` |
| CBaseRoughBlobInspectTrainGuiParam::LoadModelFromFile | 263–537 | 对应读取 |
| CBaseRoughBlobInspectSearchDataParam::SaveModelToFile | 539–620 | 写搜索参数 + `GrayRectPara/Para_<j><i>` 每格参数 |
| CBaseRoughBlobInspectSearchDataParam::LoadModelFromFile | 622–818 | 对应读取 |
| CBaseRoughBlobInspectSearchGuiParam::SaveModelToFile | 820–823 | 空实现，返回 TRUE |
| CBaseRoughBlobInspectSearchGuiParam::LoadModelFromFile | 825–828 | 空实现，返回 TRUE |
| CBaseRoughBlobInspectTrainResult::SaveModelToFile | 830–843 | 写 ModelX/ModelY/Sharpness |
| CBaseRoughBlobInspectTrainResult::LoadModelFromFile | 845–874 | 读 ModelX/ModelY/Sharpness |
| CBaseRoughBlobInspectTool::CBaseRoughBlobInspectTool() | 876–1061 | 默认构造：GUI 初值、标签、GUID、tmp 参数初值并提交 |
| CBaseRoughBlobInspectTool::CBaseRoughBlobInspectTool(copy) | 1063–1245 | 拷贝构造：重建 GUI，复制参数/图像/标志，按粗定位索引复制模板对象 |
| CBaseRoughBlobInspectTool::operator= | 1247–1436 | 同拷贝构造，先 ClearAllGui/ClearResult |
| CBaseRoughBlobInspectTool::~CBaseRoughBlobInspectTool | 1438–1443 | 清 GUI、清结果 |
| CBaseRoughBlobInspectTool::GetSearchToolType | 1446–1449 | 返回 202 |
| CBaseRoughBlobInspectTool::SetDisplay | 1452–1474 | 绑定主显示控件，关闭训练/结果 GUI 显示后重刷 |
| CBaseRoughBlobInspectTool::SetTrainResultDisplay | 1477–1490 | 绑定右侧训练结果小窗 |
| CBaseRoughBlobInspectTool::GetDisplay | 1494–1497 | 取主显示 |
| CBaseRoughBlobInspectTool::GetTrainResultDisplay | 1500–1503 | 取训练结果显示 |
| CBaseRoughBlobInspectTool::SetGuiKeyText | 1506–1521 | 更换 GUI 键前缀（空或相同则拒绝） |
| CBaseRoughBlobInspectTool::GetGuiKeyText | 1524–1529 | 取键前缀 |
| CBaseRoughBlobInspectTool::ShowTrainGui | 1532–1539 | 设训练 GUI 可见并刷新 |
| CBaseRoughBlobInspectTool::ShowTrainResultGui | 1542–1545 | 恒返回 false（未实现） |
| CBaseRoughBlobInspectTool::ShowSearchResultGui | 1548–1555 | 设结果 GUI 可见并刷新 |
| CBaseRoughBlobInspectTool::UpdateTrainGuiDisplay | 1558–1717 | 按页签索引决定哪些训练图形可见、高亮当前格、挂特征链 |
| CBaseRoughBlobInspectTool::UpdateSearchResultGuiDisplay | 1719–1774 | 结果图形可见性 + 加入静态容器 |
| CBaseRoughBlobInspectTool::UpdateGuiDisplay | 1776–1785 | 训练 + 结果 + 掩膜三者刷新 |
| CBaseRoughBlobInspectTool::SetTrainDataParam | 1788–1803 | 类型校验后写 tmp 训练 Data |
| CBaseRoughBlobInspectTool::GetTrainDataParam | 1806–1821 | 读 tmp 训练 Data |
| CBaseRoughBlobInspectTool::SetTrainGuiParam | 1824–1841 | 写 tmp 训练 GUI 并推到控件 |
| CBaseRoughBlobInspectTool::GetTrainGuiParam | 1844–1861 | 先从控件回收再输出 |
| CBaseRoughBlobInspectTool::SetTrainImage | 1864–1869 | 存 tmp 训练图 |
| CBaseRoughBlobInspectTool::GetTrainImage | 1872–1877 | 取 tmp 训练图 |
| CBaseRoughBlobInspectTool::SetMaskImage | 1880–1886 | 存 tmp 掩模并推到掩膜编辑控件 |
| CBaseRoughBlobInspectTool::GetMaskImage | 1889–1899 | 若 DlgGUIMask=false 先从编辑控件取掩模 |
| CBaseRoughBlobInspectTool::QuickToolTrain | 1901–2027 | 几何(Quick)模板训练 + 清晰度 + 参考点 |
| CBaseRoughBlobInspectTool::PatternToolTrain | 2029–2169 | 区域(Pattern)模板训练 + 清晰度 + 参考点 |
| CBaseRoughBlobInspectTool::BaseToolTrain | 2171–2187 | “无粗定位”方式：直接把两个粗定位标志置真 |
| CBaseRoughBlobInspectTool::GrayAreaToolTrain | 2189–2208 | 检测区域/检测参数“训练”=提交 GUI 数据，置两个检测标志 |
| CBaseRoughBlobInspectTool::Train | 2211–2265 | 按页签索引与粗定位索引分派训练 |
| CBaseRoughBlobInspectTool::GetTrainResultImage | 2268–2309 | 取模板图（Quick/Pattern 库图，或整幅训练图） |
| CBaseRoughBlobInspectTool::GetTrainResult | 2312–2327 | 输出 tmp 训练结果 |
| CBaseRoughBlobInspectTool::SetTrainResult | 2329–2344 | 写 tmp 训练结果 |
| CBaseRoughBlobInspectTool::IsTrained | 2347–2377 | 按页签索引返回对应训练标志（-1 返回 false） |
| CBaseRoughBlobInspectTool::SetTrainState | 2379–2408 | 按页签索引设训练标志 |
| CBaseRoughBlobInspectTool::SetSearchDataParam | 2411–2426 | 写 tmp 搜索 Data |
| CBaseRoughBlobInspectTool::GetSearchDataParam | 2429–2444 | 读 tmp 搜索 Data |
| CBaseRoughBlobInspectTool::SetSearchGuiParam | 2447–2464 | 写 tmp 搜索 GUI 并推到控件 |
| CBaseRoughBlobInspectTool::GetSearchGuiParam | 2467–2484 | 读 tmp 搜索 GUI |
| CBaseRoughBlobInspectTool::QuickToolSearch | 2487–2618 | 仅粗定位页（几何）试搜：只画图不入结果 |
| CBaseRoughBlobInspectTool::PatternToolSearch | 2620–2730 | 仅粗定位页（区域）试搜：只画图不入结果 |
| CBaseRoughBlobInspectTool::BaseToolSearch | 2732–2747 | 仅粗定位页（无粗定位）：只校验标志 |
| CBaseRoughBlobInspectTool::BlobAreaToolSearch | 2749–2797 | 检测区域页：原样画出网格矩形 |
| CBaseRoughBlobInspectTool::BlobInspectToolSearch | 2799–3041 | 检测参数页：不经粗定位，在训练坐标网格上逐格 Blob 检测（不入结果） |
| CBaseRoughBlobInspectTool::BaseBlobToolSearch | 3043–3326 | 运行态·无粗定位：逐格 Blob 检测，结果入数组 |
| CBaseRoughBlobInspectTool::BaseQuickToolSearch | 3328–3740 | 运行态·几何粗定位：取第 1 个匹配，刚体变换网格后逐格检测 |
| CBaseRoughBlobInspectTool::BasePatternToolSearch | 3742–4131 | 运行态·区域粗定位：同上 |
| CBaseRoughBlobInspectTool::Search | 4133–4199 | 总分派（页签索引 × 粗定位索引） |
| CBaseRoughBlobInspectTool::GetResultNum | 4202–4205 | 结果数组大小 |
| CBaseRoughBlobInspectTool::GetResult | 4208–4218 | 按下标取结果（越界 false） |
| CBaseRoughBlobInspectTool::LoadModelTrainPatternImage | 4221–4380 | 只读 Model.xml 的训练段 + Model.bmp，裁出模板图 |
| CBaseRoughBlobInspectTool::LoadModelFromFile | 4383–4633 | 读全部 XML + Model.bmp/Mask.bmp/Model.ptq 或 .pts，四个训练标志置真 |
| CBaseRoughBlobInspectTool::SaveModelToFile | 4635–4785 | 写 Model.xml/Model.bmp/Mask.bmp/Model.ptq 或 .pts |
| CBaseRoughBlobInspectTool::UpdateTrainGuiData | 4787–4880 | 控件↔tmp 训练 GUI 参数；等距网格展开 |
| CBaseRoughBlobInspectTool::UpdateSearchGuiData | 4882–4919 | 只做结果图形颜色线宽 |
| CBaseRoughBlobInspectTool::UpdateDisplayEditMask | 4922–4943 | 掩膜编辑控件与 tmp 掩模一次性同步 |
| CBaseRoughBlobInspectTool::ClearGraphicsArray | 4946–4951 | 清空指针数组（不删对象） |
| CBaseRoughBlobInspectTool::ClearAllGui | 4954–4961 | 清训练 + 结果 GUI |
| CBaseRoughBlobInspectTool::ClearResult | 4964–4975 | 清结果 GUI、结果数组、四个图形指针数组 |
| CBaseRoughBlobInspectTool::SetGuiByCam | 4977–5012 | 相机分辨率变化时按比例缩放 GUI 图形 |
| CBaseRoughBlobInspectTool::ClearTrainGui | 5014–5047 | 从交互容器移除训练图形 |
| CBaseRoughBlobInspectTool::ClearResultGui | 5049–5079 | 从静态容器移除结果图形 |
| CBaseRoughBlobInspectTool::GetPatternImage | 5082–5129 | 从 tmp 训练图裁模板区域 |
| CBaseRoughBlobInspectTool::RestoreTrainParam | 5132–5139 | tmp←已提交训练参数，DlgGUIMask=true |
| CBaseRoughBlobInspectTool::RestoreSearchParam | 5142–5148 | tmp←已提交搜索参数 |
| CBaseRoughBlobInspectTool::SetLanguage | 5150–5212 | 0 英 / 1 中，改 GUI 标签 |
| CBaseRoughBlobInspectTool::ShowSearchResultRect | 5214–5231 | 生成粗定位结果仿射矩形图形 |
| CBaseRoughBlobInspectTool::ShowSearchResultCross | 5233–5255 | 生成结果十字（红色，标签 “n:(X;Y)”） |
| CBaseRoughBlobInspectTool::ShowSearchResultGrayRect | 5257–5288 | 生成检测格矩形，NG 红色 3 像素 |
| CBaseRoughBlobInspectTool::ShowSearchResultBlobContour | 5290–5321 | 生成 Blob 轮廓图形，NG 红色 2 像素 |
| CBaseRoughBlobInspectTool::GetResultErrInfo | 5323–5440 | 错误码 → 中英文文字 |

### BaseRoughCircleSearchTool.h（内联定义 + 结构体 + 类声明）

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| struct `CBaseRoughCircleSearchTrainDataParam` | 15–78 | 训练 Data：粗定位方式 + 找圆卡尺参数（局外点/对比度/滤波半宽/极性/双边缘/按分排序） |
| CBaseRoughCircleSearchTrainDataParam::CBaseRoughCircleSearchTrainDataParam | 42–68 | 缺省值 |
| CBaseRoughCircleSearchTrainDataParam::GetSearchToolType | 70–73 | 返回 `eBaseRoughCircleSearchTool`(=104) |
| struct `CBaseRoughCircleSearchTrainGuiParam` | 81–146 | 训练 GUI：矩形、参考点、找圆圆心/半径/起始弧度/跨度/方向、卡尺数/投影长/搜索长、卡尺掩膜 |
| CBaseRoughCircleSearchTrainGuiParam::CBaseRoughCircleSearchTrainGuiParam | 112–136 | 缺省：圆心(200,200) R=100 全周 向内 20 卡尺 |
| CBaseRoughCircleSearchTrainGuiParam::GetSearchToolType | 138–141 | 返回 104 |
| struct `CBaseRoughCircleSearchSearchDataParam` | 149–227 | 搜索 Data：粗定位参数 + 输出点选择、圆心偏移、半径检测 |
| CBaseRoughCircleSearchSearchDataParam::CBaseRoughCircleSearchSearchDataParam | 184–217 | 缺省值 |
| CBaseRoughCircleSearchSearchDataParam::GetSearchToolType | 219–222 | 返回 104 |
| struct `CBaseRoughCircleSearchSearchGuiParam` | 230–267 | 搜索 GUI：结果框/参考点/圆/圆心/拟合点可见与颜色 |
| CBaseRoughCircleSearchSearchGuiParam::CBaseRoughCircleSearchSearchGuiParam | 242–257 | 拟合点 OK 黄 RGB(255,255,0)、NG 红 |
| CBaseRoughCircleSearchSearchGuiParam::GetSearchToolType | 259–262 | 返回 104 |
| struct `CBaseRoughCircleSearchTrainResult` | 270–304 | 训练结果：ModelX/Y、每个圆的圆心/半径、清晰度 |
| CBaseRoughCircleSearchTrainResult::CBaseRoughCircleSearchTrainResult | 281–294 | 全 0，Sharpness=1 |
| CBaseRoughCircleSearchTrainResult::GetSearchToolType | 296–299 | 返回 104 |
| class `CBaseRoughCircleSearchTool` 声明 | 308–489 | 成员：Quick/Pattern + `scFindCircle m_FindCircleTool[1]` 等 |

圆工具类方法在本头文件只有声明（定义在 search-02 的 `BaseRoughCircleSearchTool.cpp`，行号为交叉引用）：

| 声明 | 头文件行 | cpp 定义行（交叉引用） |
|---|---|---|
| CBaseRoughCircleSearchTool::CBaseRoughCircleSearchTool / 拷贝构造 / operator= / ~ | 311–314 | 1142 / 1347 / 1518 / 1699 |
| CBaseRoughCircleSearchTool::GetSearchToolType | 319 | 1707 |
| CBaseRoughCircleSearchTool::SetDisplay / GetDisplay / SetTrainResultDisplay / GetTrainResultDisplay | 322–325 | 1713 / 1754 / 1738 / 1760 |
| CBaseRoughCircleSearchTool::SetGuiKeyText / GetGuiKeyText | 326–327 | 1766 / 1784 |
| CBaseRoughCircleSearchTool::ShowTrainGui / ShowTrainResultGui / ShowSearchResultGui / UpdateGuiDisplay | 328–331 | 1792 / 1802 / 1808 / 2093 |
| CBaseRoughCircleSearchTool::ClearAllGui / ClearResult / SetGuiByCam | 332–334 | 5700 / 5710 / 5730 |
| CBaseRoughCircleSearchTool::SetTrainDataParam / GetTrainDataParam / SetTrainGuiParam / GetTrainGuiParam | 337–340 | 2105 / 2123 / 2141 / 2161 |
| CBaseRoughCircleSearchTool::SetTrainImage / GetTrainImage / SetMaskImage / GetMaskImage | 341–344 | 2181 / 2189 / 2197 / 2206 |
| CBaseRoughCircleSearchTool::Train / IsTrained / SetTrainState | 345–347 | 2617 / 2751 / 2777 |
| CBaseRoughCircleSearchTool::GetTrainResultImage / GetTrainResult / SetTrainResult / GetPatternImage / RestoreTrainParam | 348–352 | 2672 / 2716 / 2733 / 5870 / 5920 |
| CBaseRoughCircleSearchTool::SetSearchDataParam / GetSearchDataParam / SetSearchGuiParam / GetSearchGuiParam | 355–358 | 2803 / 2821 / 2839 / 2859 |
| CBaseRoughCircleSearchTool::Search / GetResultNum / GetResult / RestoreSearchParam | 359–362 | 4895 / 4964 / 4970 / 5930 |
| CBaseRoughCircleSearchTool::LoadModelFromFile / SaveModelToFile / LoadModelTrainPatternImage | 365–367 | 5144 / 5395 / 4983 |
| CBaseRoughCircleSearchTool::SetLanguage / GetResultErrInfo | 369–370 | 5938 / 6191 |
| CBaseRoughCircleSearchTool::UpdateTrainGuiData / UpdateSearchGuiData / ClearGraphicsArray | 374–376 | 5547 / 5613 / 5692 |
| CBaseRoughCircleSearchTool::UpdateTrainGuiDisplay / UpdateSearchResultGuiDisplay / ClearTrainGui / ClearResultGui / UpdateDisplayEditMask | 377–381 | 1818 / 1971 / 5774 / 5806 / 5668 |
| CBaseRoughCircleSearchTool::QuickToolTrain / PatternToolTrain / BaseToolTrain / CircleToolTrain | 383–386 | 2218 / 2345 / 2488 / 2506 |
| CBaseRoughCircleSearchTool::BaseQuickToolSearch / BasePatternToolSearch / BaseCircleToolSearch | 388–390 | 3574 / 4063 / 4534 |
| CBaseRoughCircleSearchTool::QuickToolSearch / PatternToolSearch / BaseToolSearch / CircleToolSearch / CircleToolInspectSearch | 392–396 | 2878 / 3017 / 3131 / 3148 / 3252 |
| CBaseRoughCircleSearchTool::CircleCoordInspect / CircleRadiusInspect | 398–399 | 3497 / 3554 |
| CBaseRoughCircleSearchTool::ShowSearchResultRect / ShowSearchResultCross / ShowSearchResultLineSeg / ShowSearchResultCircle / ShowSearchResultCircleCenter / ShowSearchResultAuxiCross / ShowFindFitPoint | 402–420 | 5989 / 6008 / 6127 / 6094 / 6043 / 6071 / 6153 |
| 五个参数结构体的 SaveModelToFile / LoadModelFromFile | 75–76,143–144,224–225,264–265,301–302 | 15/90, 255/398, 709/791, 992/1011, 1039/1072 |

### 依赖的宏 / 全局类型（不在本分片，但决定数值）

| 名称 | 位置 | 值 / 含义 |
|---|---|---|
| `MAXRESNUM` | BaseSearchTool.h:45 | 50，粗定位结果与 GUI 数组上限 |
| `BASE_CIRCLE_TOOL_NUM` | BaseSearchTool.h:49 | 1，圆工具里所有 `[BASE_CIRCLE_TOOL_NUM]` 数组都只有 1 个 |
| `BASE_GRAY_INSPECT_MAX_ROW/COL` | BaseSearchTool.h:50–51 | 10 / 10，检测网格最大 10×10 |
| `eBaseRoughBlobInspectTool` / `eBaseRoughCircleSearchTool` | BaseSearchTool.h:85 / 77 | 202 / 104（写进 Model.xml 的 `ToolType`） |
| `CResultSearchRect` | BaseSearchTool.h:162–173 | `{scAffineRect m_searchRect; BOOL m_bFindRect}`，缺省矩形中心 (-10000,-10000) |
| `CSearchResult` | BaseSearchTool.h:194–252 | 结果总结构：PosX/PosY/Angle(度)/Score + 辅助点×4 + 各类结果向量 |
| `Accuracy` / `CoarseScale` | svDef.h（GBK）| VeryFine=1/Fine=2/Coarse=4；CoarseScale1..32 = 1..6 |
| `SortOrder` / `CoordSortMethod` | svDef.h | eDescending=0, eAscending=1；eCoordXOnly=0, YOnly=1, XFirst=2, YFirst=3 |

## 工作原理

### 1. 工具定位与“页签索引”双层分派

`CBaseRoughBlobInspectTool` 是“粗定位 + 网格 Blob 检测”的组合工具（类型 202）。它有两个独立的索引：

- `m_nBaseSearchToolIndex`（基类成员，BaseSearchTool.h:265，基类构造缺省 -1，BaseSearchTool.cpp:25）：**界面页签**。-1 = 运行态（整条流水线）；0 = 粗定位页；1 = 检测区域页；2 = 检测参数（Blob）页。对话框切页时改它（DlgBaseRoughBlobInspectTool.cpp:408/489/521，DlgBaseInspectAreaTool.cpp:327 等置 1，DlgBaseBlobInspectTool.cpp:590 等置 2），运行态搜索前 DlgSearch 显式置 -1（DlgSearch.cpp:1123/1285/3370/3522/3714）。
- `m_nBaseRoughSearchToolIndex`（训练 Data 参数，h:16，缺省 0）：**粗定位方式**。0 = 几何定位（`scQuickSearchTool`），1 = 区域定位（`scPatternSearchRot`，灰度相关），2 = 不做粗定位（“Base”）。

`Search()`（cpp:4133-4199）先 `ClearResult()`、错误号清 0，再分派：

| 页签索引 | 粗定位方式 0 | 1 | 2 |
|---|---|---|---|
| -1（运行） | BaseQuickToolSearch | BasePatternToolSearch | BaseBlobToolSearch |
| 0 | QuickToolSearch | PatternToolSearch | BaseToolSearch |
| 1 | BlobAreaToolSearch（与粗定位方式无关） | | |
| 2 | BlobInspectToolSearch（与粗定位方式无关） | | |

注意分派用的是 **tmp**（未提交）训练参数里的粗定位方式（cpp:4142），而搜索矩形、检测网格用的是**已提交**的 `m_TrainGuiParam`（cpp:2553,2783,3505）。

`Train()`（cpp:2211-2265）：页签 -1 什么都不做直接返回 false；页签 0 按粗定位方式调 Quick/Pattern/BaseToolTrain；页签 1、2 都调 `GrayAreaToolTrain`。`IsTrained()`（cpp:2347-2377）：页签 0 → `m_bQuickTrainOK || m_bPatternTrainOK`；1 → `m_bAreaTrainOK`；2 → `m_bGrayTrainOK`；其它（含 -1）→ false。运行态不调用 IsTrained（只有各 Dlg*Tool 调用）。

### 2. 训练

**几何粗定位训练 QuickToolTrain**（cpp:1901-2027）：

1. 从控件回收 GUI（`UpdateTrainGuiData(true)`）。
2. 依次 `SetGranularity(m_dGrau)`、`SetNoiseThre(m_lNoiseThre)`（库签名为 `unsigned char`，long 被截断到 0..255）、`SetLengthThre(m_lLengthThre)`；任一失败 → 错误号 -1。
3. 若启用掩模，从掩膜编辑控件取掩模图。
4. 彩色图（`PixelSize()!=1`）经 `GetProcessImage` 转 8 位：`m_nImageChannel` 0=`GetGrayImage`（注释写 (R+G+B)/3），1=R，2=G，3=B（BaseSearchTool.cpp:167-205）；掩模也同样转换。
5. `Train(图[,掩模], m_QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)`。失败 → 刷新 GUI（修复旧轮廓残留）、错误号 -1。
6. 清晰度：`scImageSharpness::Execute(图, 训练仿射矩形.BoundingBox(), s)`，成功则 `m_dSharpness=s`，否则 1。库注释：范围 0~1000，>80 视为清晰（svImageSharpness.h）。
7. 参考点：`GetModelOrigin()` → `m_dModelX/Y`。
8. 提交：`m_bQuickTrainOK=true`，tmp→正式（训练图、掩模、三个参数结构）。

**区域粗定位训练 PatternToolTrain**（cpp:2029-2169）：`SetDofRotateCycle(m_nCycleNumber)`（旋转周期，对称件用）→ `SetAccuracy` → `SetCoarsestScale` → 角度：若 |AngleLow−AngleHigh| < DBL_EPSILON 用 `SetDofNominalRotate(Low)`，否则 `SetDofZoneRotate(Low, High, 360°)`（**区域定位的角度范围在训练时设，用训练参数 ±10°**）。任一失败错误号 -11。然后 `Train(图[,掩模], ModelPoint, &m_PatternTrainRect)`，清晰度用 `m_PatternTrainRect`，参考点 `GetPatternOrigin()`。提交 `m_bPatternTrainOK=true`。

**无粗定位 BaseToolTrain**（cpp:2171-2187）：不做任何算法，`m_bQuickTrainOK = m_bPatternTrainOK = true` 并提交。

**检测区域/参数 GrayAreaToolTrain**（cpp:2189-2208）：只回收 GUI、置 `m_bAreaTrainOK = m_bGrayTrainOK = true`、提交训练图/参数/结果（不提交掩模）。即检测网格“训练”=保存矩形位置；检测参数在搜索 Data 里，随搜索提交。

### 3. 检测网格（等距排布）

训练 GUI 有 10×10 个仿射矩形 `m_GrayTrainAffineRect[row j][col i]`，实际使用前 `m_nRowNum × m_nColNum` 个。`UpdateTrainGuiData`（cpp:4787-4880）：

- 若 `m_bAverArea`（“等距排布”，缺省 true）：以 [0][0] 矩形为母版，第 (j,i) 格中心 = c₀₀ + (ColDis·i, RowDis·j)，长宽、旋转、斜切同母版。**偏移沿图像 X/Y 轴，不随母版旋转**（cpp:4805-4809、4853-4857）。
- 否则逐格从控件取。
- 当前编辑格 (m_nRowIndex, m_nColIndex) 线宽 3 高亮（cpp:1646-1649），这两个索引不持久化（Save 里被注释，cpp:224-227）。

### 4. 运行态搜索流水线（页签 -1）

以 `BaseQuickToolSearch`（cpp:3328-3740）为准，`BasePatternToolSearch`（cpp:3742-4131）只是把粗定位换成 Pattern。

**(a) 前置检查**：Quick 未训练 → -2（Pattern 版 -12）；`m_bAreaTrainOK` 假 → -21；`m_bGrayTrainOK` 假 → -22。

**(b) 粗定位参数（搜索时设）**：
- Quick：`SetNumToFind(m_nSearchNum)`、`SetAcceptThreshold(m_dAcceptScore)`、`SetDofZoneRotate(AngleLow, AngleHigh, 360°)`（**用搜索参数，缺省 ±5°**）、`SetDofNominalSize(1.0)`、`SetDofZoneSize(SizeLow, SizeHigh, 5)`；任一失败 -1。
- Pattern：`SetAcceptNum(m_nSearchNum)`、`SetAcceptScore(m_dAcceptScore)`；库注释：混淆阈值=dScore，接收阈值=0.9·dScore（svPatternSearchRot.h:102，与 h:116 注释一致）。搜索参数里的角度/缩放对 Pattern 无效。失败 -11。

**(c) 执行**：彩色图先 `GetProcessImage`（失败 -26），`Execute(图, m_TrainGuiParam.m_SearchRect)`；失败或结果数 ≤0 → -1（Pattern -11）。若 `m_bCoordSortEnable`，`SortByCoordXY(Gap, Method, OrderX, OrderY)` 重排结果。

**(d) 只用第 1 个结果**：循环写成 `for (k=0; k<1; k++)`（cpp:3434，原来的 `k<nResultNum` 被注释）。所以开坐标排序时取的是“排序后第一个”，否则是库默认顺序（通常分数降序）的第一个。

**(e) 清晰度过滤**（可选 `m_bEnableSharpness`）：在匹配外接矩形 `m_MatchRect` 上算清晰度 s，比值 r = s / 训练清晰度；`r < m_dSharpThre`（缺省 0.5）则 `continue` —— 因为只有 k=0 一轮，这等于**整次搜索不产生结果**（见疑点）。Execute 失败时不过滤。

**(f) 位姿与网格变换**：设训练参考点 m=(mₓ,m_y)（`GetModelOrigin`/`GetPatternOrigin`），匹配位置 p，匹配角 θ（库返回 `scDegree`，转弧度）。

t = p − R(θ)·m，其中 R(θ) = [[cosθ, −sinθ],[sinθ, cosθ]]（cpp:3469-3471）

训练图上任一点 q 映射为 q' = R(θ)·q + t = p + R(θ)(q − m)。对每格仿射矩形的三个角点 Po/Px/Py 分别做此变换，再 `SetCornersPoPxPy` 重建（cpp:3505-3519），所以斜切也被保留。**不考虑缩放**（即使 SizeLow/High≠1）。

**(g) 结果主体**：`CSearchResult.m_dPosX/Y = p`（像素，即参考点在搜索图中的位置），`m_dAngle = θ`（度，`GetRotate().ToDouble()`），`m_dScore`=匹配分；`m_vTrainSearchRect` 推入匹配区域仿射矩形（cpp:3475-3482）。辅助点、拾取索引等字段保持缺省（0 / -1）。

**(h) 逐格 Blob 检测**（遍历顺序：外层列 i，内层行 j，即**列优先**；cpp:3492-3494）。每格先 `nFailedType=1`（名字反了：1=通过，0=失败），清空统计，再：

1. **直方图**：`sfHistogram(图, 格矩形, hist[256])`，失败 → NG“sfHistogram Error”，错误号 -23。成功则 `HistMax`/`HistMin`（区域内出现过的最大/最小灰阶）经 `"%.3f"`→`atof` 存入 `m_dCurMaxGray/m_dCurMinGray`（仅供界面参考选阈值）。
2. **分割与连通**：`scBlobTool`
   - `SetSegmentationHardThresh(BinaryThre, invert=DefectType)`：阈值 int→BYTE；DefectType 0=白/亮（invert=false），1=黑/暗（invert=true）（h:132 注释；对话框下拉 0=WHITE、1=BLACK，DlgBaseBlobInspectTool.cpp:372-373）。
   - `ConnectivityType(eGreyScale)`、`ConnectivityCleanup(eFill)`、`ConnectivityMinPels((int)MinAcceptArea)`（double 被截断为 int）、计算惯性矩与轮廓。
   - `Execute(图, &格仿射矩形)`，失败 → NG“Blob Execute Error”，-24。
   - `GetBSD()` 为空 → NG“Blob GetBSD Error”，-25（Quick 版此处未写错误号，见疑点）。
3. **面积过滤**：`filter(eArea, MinAcceptArea, MaxAcceptArea, invert=0)` 保留面积∈[Min,Max] 的 Blob；`numBlobs()`（缺省 filtered=true）< 1 → NG“numBlobs Error”，-26。**即一格内必须至少存在一个面积在范围内的 Blob 才算 OK**（这是“有无检测”，不是“缺陷不得存在”）。
4. **面积统计**：按面积升序 `getBlob(1).area` → `m_dCurMinArea`；降序 `getBlob(1).area` → `m_dCurMaxArea`（`%.3f` 取整）。`getBlob` 按 CVL 惯例为 1 起下标（未经实测）。
5. **缺陷面积上限**（可选 `m_bDefectArea`）：最大 Blob 面积 > `m_dMaxDefectArea` 或 < 0 → NG“DefectArea Error”，-27。
6. 通过：绘制轮廓 + 格矩形（正常色），`m_strInspectResult="OK"`。

每格都把（已变换的）格矩形以 `CResultSearchRect{rect, m_bFindRect=OK?TRUE:FALSE}` 推入 `searchResult.m_vACFSearchRect`，主界面据此画绿/红框（VisionAlignGui.cpp:3029-3042）。整格循环结束后 `m_SearchResultArray.push_back(searchResult)`（cpp:3703）。

**(i) 总判定**：`m_nLogicIndex` 0=与（初值 TRUE，逐格 `&&`），1=或（初值 FALSE，逐格 `||`）（cpp:3707-3733）。函数返回此布尔值 —— 运行态 `Search()==false` 即视为定位失败（例：vsBaseVisionAlign.cpp:44153）。**即使返回 false，结果数组里也已有位姿结果**。错误号是最后一个 NG 格写入的值（OK 格不清零），与模式下 Search 可能返回 true 但错误号非 0。最后 tmp 搜索参数（含本次统计）提交为正式。

**无粗定位 BaseBlobToolSearch**（cpp:3043-3326）：要求 Quick、Pattern 两标志都真（否则 -20），以及 -21/-22 检查；网格用训练坐标原样（不变换）；结果 `m_dPosX/Y/Angle/Score` 全为 0，只有 `m_vACFSearchRect`；判定同上。

### 5. 训练对话框里的试搜（页签 0/1/2）

- `QuickToolSearch`/`PatternToolSearch`（cpp:2487-2730）：参数设定与运行态相同，循环 `i < min(nResultNum, 50)` 画全部结果（含清晰度过滤），**不推入结果数组**，`GetResultNum()` 为 0。
- `BaseToolSearch`（cpp:2732-2747）：只查两标志，返回 true。
- `BlobAreaToolSearch`（cpp:2749-2797）：把训练网格原样画出，返回 true。
- `BlobInspectToolSearch`（cpp:2799-3041）：与运行态逐格检测算法完全相同（错误号 -23..-27 都写），但网格不变换、**不推结果**。

### 6. 参数（名字 / 缺省 / 来源键）

训练 Data（XML 段 `TrainDataParam`，cpp:16-57）：

| 字段 | 键 | 结构缺省 | 工具构造覆盖 | 说明 |
|---|---|---|---|---|
| m_nImageChannel | ImageChannel | 0 | — | 彩色转灰通道 |
| m_nBaseRoughSearchToolIndex | BaseRoughSearchToolIndex | 0 | 0 | 0 几何 / 1 区域 / 2 无 |
| m_CoarseScale | CoarseScale | CoarseScale1(=1) | 库 GetCoarsestScale() | 区域定位最粗金字塔层 |
| m_Accuracy | Accuracy | AccuracyFine(=2) | 库 GetAccuracy() | 区域定位精度 |
| m_dAngleLow / High | AngleLow / AngleHigh | −10 / +10（度） | −10 / +10 | 区域定位角度（训练时） |
| m_nCycleNumber | CycleNumber | 1 | 1 | 区域定位旋转周期 |
| m_dGrau | Grau | 2.0 | 库 GetGranularity() | 几何颗粒度 |
| m_lNoiseThre | NoiseThre | 10 | 库 GetNoiseThre() | 几何噪声阈值（0..255） |
| m_lLengthThre | LengthThre | 20 | 库 GetLengthThre() | 几何细节特征长度阈值 |
| m_bMaskEnable | MaskEnable | false | false | 是否掩模训练 |
| m_bDlgGUIMask | （不持久化） | true | — | 掩膜控件一次性同步标志 |

训练 GUI（`TrainGuiParam`，cpp:152-261）：`PatternTrainRect{OriginX,OriginY,SizeX,SizeY}`、`QuickTrainAffineRect{CenterX,CenterY,XLength,YLength,XRotation,Skew}`（角度为弧度）、`SearchRect{OriginX..SizeY}`、`ModelPoint{CenterX,CenterY,ModelPointVisible}`、`AverArea`、`RowNum`、`ColNum`、`RowDis`、`ColDis`、`GrayTrainAffineRect{GrayRect_<j><i>{CenterX..Skew}}`（j=行、i=列，各 0..9，键如 `GrayRect_37` 表示第 3 行第 7 列；**始终写满 100 个**）。缺省控件几何（基于基类缺省相机 752×480，BaseSearchTool.cpp:23-24）：几何训练框中心 (350,240) 100×100、区域训练框同、搜索框中心 (350,240) 652×380、参考点 (350,240) 十字 40×40、检测格 (100+10i, 100+10j) 50×50（cpp:894-937）；工具构造把 RowDis/ColDis 设为 10（cpp:1020-1021），与结构缺省 100 不同。

搜索 Data（`SearchDataParam`，cpp:539-620）：

| 字段 | 键 | 缺省 | 说明 |
|---|---|---|---|
| m_nSearchNum | SearchNum | 1 | 粗定位找几个（只用第 1 个） |
| m_bEnableSharpness / m_dSharpThre | EnableSharpScore / SharpThre | false / 0.5 | 清晰度比值下限 |
| m_dAcceptScore | AcceptScore | 0.8 | Quick 接收阈值；Pattern 混淆阈值（接收=0.9 倍） |
| m_dAngleLow / High | AngleLow / AngleHigh | −5 / +5 度 | 仅 Quick |
| m_dSizeLow / High | SizeLow / SizeHigh | 1.0 / 1.0 | 仅 Quick |
| m_bCoordSortEnable, Method, OrderX, OrderY, Gap | CoordSortEnable / CoordSortMethod / CoordSortOrderX / CoordSortOrderY / CoordSortGap | false, XOnly(0), Ascending(1), Ascending(1), 64 | 坐标排序 |
| m_bGrayParaSame | GrayRectPara/GrayParaSame | TRUE | 界面：所有格同参（仅对话框用） |
| m_nLogicIndex | GrayRectPara/LogicIndex | 0 | 0 与 / 1 或 |
| m_nDefectType[j][i] | Para_<j><i>/DefectType | 0 | 0 亮 / 1 暗 |
| m_nBinaryThre | …/BinaryThre | 80 | 0..255（对话框越界回 80，DlgBaseBlobInspectTool.cpp:303-305） |
| m_dMinAcceptArea / Max | …/MinAcceptArea / MaxAcceptArea | 10 / 100000 | 像素² |
| m_bDefectArea / m_dMaxDefectArea | …/EnableDefectArea / MaxDefectArea | FALSE / 50 | 最大 Blob 面积上限 |
| m_dCurMax/MinArea, m_dCurMax/MinGray, m_strInspectResult, m_strErrorType | 不持久化 | 0 / "" | 每次检测的统计与 OK/NG 文本 |

训练结果（`TrainResult`）：`ModelX`、`ModelY`、`Sharpness`。搜索 GUI 段为空元素。

### 7. 持久化文件（模板目录）

`SaveModelToFile(strDir)`（cpp:4635-4785）：目录不存在则 `CreateDirectory`（仅一级）。写：
- `Model.xml`：`<?xml version="1.0" encoding="UTF-8" ?>` + `Config{ToolType=202, CamParam{CamHeight,CamWidth}, TrainDataParam, TrainGuiParam, SearchDataParam, SearchGuiParam, TrainResult}`；浮点一律 `%f`（6 位小数）。
- `Model.bmp`：整幅训练图。
- `Mask.bmp`：仅当启用掩模且掩模有效。
- `Model.ptq`（粗定位 0）或 `Model.pts`（粗定位 1）：库二进制模板；方式 2 不写。

`LoadModelFromFile`（cpp:4383-4633）：严格按上述顺序 `FindElem`（任何缺键即整体失败），然后读 Model.bmp、（若启用）Mask.bmp、对应 ptq/pts；成功后 tmp 与正式参数全部赋值，**四个训练标志全置 true**（cpp:4623-4626）。`LoadModelTrainPatternImage`（cpp:4221-4380）只读 ToolType/TrainDataParam/TrainGuiParam 与 Model.bmp，按方式 0/1 用对应训练框外接矩形裁子图，方式 2 返回整图。

### 8. 错误码（`m_nResultErrNumber`，文字见 GetResultErrInfo cpp:5323-5440）

| 码 | 含义（中文文字） | 产生处 |
|---|---|---|
| -1 | 几何定位失败 | Quick 训练/设参/执行/0 结果 |
| -2 | 几何训练未成功 | Quick 未训练即搜索 |
| -11 | 区域定位失败 | Pattern 训练/设参/执行/0 结果 |
| -12 | 区域训练未成功 | |
| -20 | 粗定位训练未成功 | Base 方式要求两标志都真 |
| -21 | 检测区域训练未成功 | |
| -22 | 检测工具训练未成功 | |
| -23 | 直方图计算失败 | |
| -24 | Blob执行失败 | |
| -25 | Blob场景描述异常 | |
| -26 | Blob个数异常 | **也被 GetProcessImage 失败复用** |
| -27 | Blob缺陷面积异常 | |

文字格式 `"Err:%d"` 后直接拼接（无分隔），如 `Err:-26Blob个数异常`；语言 0 英文、1 中文（基类缺省 1，BaseSearchTool.cpp:21）；未知码拼一个空格。

### 9. GUI 键名与显示（复刻界面时参考）

训练图形挂在交互容器，键 = GUID 前缀 + `_PatternTrainRect`/`_QuickTrainRect`/`_ModelPoint`/`_SearchRect`/`_GrayTrainRect_<j><i>`/`_QuickTrainFeature`，掩膜编辑固定键 `_EditMask`；训练结果小窗挂 `_FeatureChain`（cpp:1659-1708）。结果图形挂静态容器，键 = 前缀 + `_SearchResultRect<n>`、`_SearchResultCross<n>`、`_SearchResultGrayRect<j>_<i>`、`_SearchResultBlobCounter<j>_<i>`。结果十字固定红色、40×40，标签 `n:(X:%.1f;Y:%.1f)`（n 从 1）；检测格/轮廓标签以 “NG” 开头时画红色（格 3 像素、轮廓 2 像素），否则搜索色绿 RGB(0,255,0)；训练色蓝 RGB(0,0,255)。可见性：页签 0（或 -1）按粗定位方式显示几何框或区域框，页签 1/2 显示检测格（cpp:1564-1651）。

`SetGuiByCam(w,h)`（cpp:4977-5012）：宽或高与当前相差 <10 即直接返回；否则所有训练图形按 w/旧w、h/旧h 等比缩放（参考点十字的高也按宽比例，保持方形），并更新 m_CamWidth/Height。

### 10. 基础圆定位工具头文件（类型 104）

整体与 Blob 工具同构：粗定位（Quick/Pattern/无）+ 精定位 `scFindCircle`（卡尺找圆），`BASE_CIRCLE_TOOL_NUM=1` 故只有一个圆。

- 训练 Data（h:15-78）：粗定位字段同 Blob 工具；找圆：`m_bCircleParaSame`(true)、`m_nCircleOutPointNum`=10（局外点个数，拟合时剔除）、`m_dCircleContrastThre`=10.0、`m_lCircleFilterHalfWidth`=1、`m_edgePropertyCircle`=eDontCare（极性）、`m_bCircleEnableDualEdge`=false、`m_bCircleSortByScore`=true。
- 训练 GUI（h:81-146）：`m_CircleCenter`=(200,200)、`m_dCircleRadius`=100、`m_CircleArcStart`=0 rad、`m_CircleArcSpan`=2π、`m_CircleCaliperInwardMode`=eInward、`m_nCircleCaliperNum`=20、`m_dCircleCaliperProjectLen`=20、`m_dCircleCaliperSearchLen`=100、卡尺掩膜 `m_vdCircleCaliperMaskData`/`m_vbCircleCaliperMask`/`m_bCircleCaliperMask`=false、`m_bCircleCaliperVisible`=false。
- 搜索 Data（h:149-227）：粗定位字段同上；`m_nCircleResult` 输出点选择（交叉引用 cpp:3376-3440：0=圆心，1=过圆心水平线与圆的两交点，2=过圆心垂直线与圆的两交点；交点数≠2 报 -35）；圆心偏移 `m_bCircleCenterOffset`(FALSE)、`m_nCircleCenterCoordMode` 0 直角/1 极坐标、`m_nCircleCenterMoveMode` 0 像素/1 半径倍数、`LengthX/Y`、`RadiusX/Y`、`Angle`(度)、`Radius`(半径倍数)（交叉引用 cpp:3497-3552：直角像素 c+=(Lx,Ly)；直角半径 c+=(Rx·r, Ry·r)；极坐标 c+=(ρ·r)(cosα, sinα)）；半径检测 `m_bRadiusInspect`(FALSE)、`m_dRadiusMin/Max`(0/0)，r∉[Min,Max] 判 NG，`m_dCurRadius` 存 `%.3f` 取整值（交叉引用 cpp:3554-3573）。
- 搜索 GUI（h:230-267）：结果框/参考点/圆/圆心可见 true，拟合点可见 false，拟合点 OK 色 RGB(255,255,0)、NG 色 RGB(255,0,0)。
- 训练结果（h:270-304）：ModelX/Y、`m_dCircleCenterX/Y[1]`、`m_dCircleRadius[1]`、Sharpness。
- GUI 资源上限：结果圆/圆心/线段各 `[1][50]`，拟合点与辅助十字各 `[1][4096]`（h:481-487）。

## 接口与调用关系

**本范围调用（sv 算法库 / 基类）**
- `scQuickSearchTool`（Include/svQuickSearch.h）：SetGranularity/SetNoiseThre/SetLengthThre、Train(含掩模重载)、GetModelOrigin、GetTrainFeatures/GetTrainFeaturesFullImage、GetTrainModelImage、GetTrainRectRegion、SetNumToFind、SetAcceptThreshold、SetDofZoneRotate、SetDofNominalSize、SetDofZoneSize、Execute(图, scRect)、GetResultNum/GetResult、SortByCoordXY、Save/LoadTrainModelToBinaryFile。
- `scPatternSearchRot`（Include/svPatternSearchRot.h）：SetDofRotateCycle、SetAccuracy、SetCoarsestScale、SetDofNominalRotate/SetDofZoneRotate、Train、GetPatternOrigin、GetPatternImage、GetTrainRectRegion、SetAcceptNum、SetAcceptScore、Execute、SortByCoordXY、Save/LoadTrainModelToBinaryFile。
- `scImageSharpness::Execute`、`sfHistogram` + `scHistoStats::HistMax/HistMin`、`scBlobTool`（SetSegmentationHardThresh/ConnectivityType/ConnectivityCleanup/ConnectivityMinPels/EnableComputeInertia/EnableComputeContour/Execute/GetBSD）、`scBlobSceneDescription`（filter/numBlobs/allBlobs/sort/getBlob）。
- `scDIB`（Init/GetImage/Write）读写 bmp；`vcXMLConfigurator` 读写 XML。
- 基类 `CBaseSearchTool::GetProcessImage`（BaseSearchTool.cpp:167）、`CreateGUID`。

**谁调用本范围**
- 工厂：`vsBaseVisionAlign.cpp:41287-41290`（按类型 202 new）、`41408-41411`（克隆用拷贝构造）；圆工具 `41303-41305`、`41428-41431`。
- 运行态：`vsBaseVisionAlign.cpp:44153` 等 6 处 `pSearchTool->Search()` 返回 false 即失败，随后 `GetResult(0, …)` 取结果。
- 训练界面：`DlgSearch.cpp:2184-2220`（选中“基础Blob检测工具”时拷贝默认工具、Restore、绑定显示）、`DlgSearch.cpp:2970`（新建）；圆工具 `DlgSearch.cpp:2306-2335`、`3032`；`DlgBaseRoughBlobInspectTool.cpp`（切页设索引 0/1/2）、`DlgBaseInspectAreaTool.cpp`（索引 1）、`DlgBaseBlobInspectTool.cpp`（索引 2，编辑每格参数）。
- 显示：`VisionAlignGui.cpp:713/1088/1500/1706`（工具名）、`VisionAlignGui.cpp:3010-3042`（画 `m_vTrainSearchRect` 与按 `m_bFindRect` 着色的 `m_vACFSearchRect`）。
- 头文件包含：`vsVisionAlignDef.h:19,21`、`DlgSearch.h:27,29`。

## 复刻要点

1. **结果语义**：主点 = 粗定位参考点在搜索图中的像素位置（模板训练时的 ModelPoint 经匹配位姿映射），角度单位度、正方向与库一致（逆时针为正，按 R(θ) 公式），分数为库匹配分；Blob 工具不产生辅助点、不改 `m_nResultPickIndex`（保持 -1）。无粗定位方式时位姿全 0。
2. **只取第 1 个粗定位结果**，坐标排序在取之前生效；`m_nSearchNum>1` 只影响库内部搜索个数。
3. **网格刚体映射** q' = p + R(θ)(q − m)，作用于仿射矩形三个角点，不含缩放；等距网格偏移沿图像轴、不随母版旋转。
4. **逐格判定顺序**：直方图 → 硬阈值分割(亮/暗) → 灰度连通 + 填充 + 最小像素数 → 面积 [Min,Max] 过滤 → 至少 1 个 → 最小/最大面积统计 → 可选最大面积 ≤ MaxDefectArea。列优先遍历；与/或合成总判定；错误号为最后一个 NG 格。
5. **数值取整**：灰阶/面积统计都经 `"%.3f"`→`atof`（保留 3 位小数）；`BinaryThre` 转 BYTE；`MinAcceptArea` 传给 MinPels 时截成 int，但面积过滤仍用 double。
6. **角度范围来源不同**：几何定位用搜索参数（缺省 ±5°，dupRange 360°）；区域定位用训练参数（缺省 ±10°，相等时用 Nominal）。区域定位的分数阈值是“混淆阈值”，接收阈值 = 0.9×。
7. **清晰度比**：搜索清晰度 / 训练清晰度 < SharpThre 时丢弃该结果（训练清晰度算不出时为 1）。
8. **Model.xml 键名与顺序**必须原样（`GrayRect_<j><i>`、`Para_<j><i>` 固定 100 个；`FindElem` 顺序读取，缺键即失败）；文件名 `Model.xml/Model.bmp/Mask.bmp/Model.ptq/Model.pts`（源码注释里的 ModelImage.bmp / Pattern.ptq 是旧名，不对）。加载后四个训练标志一律置真。
9. **Search 返回 false 时结果数组可能仍有 1 个结果**（运行态带位姿）；调用方以返回值为准。
10. 本分片不涉及 PLC 寄存器/指令；位姿到 PLC 的换算在对位层（见 process-* / alignlib-* 笔记）。

## 疑点与缺陷

1. **未初始化读**：`BaseQuickToolSearch`/`BasePatternToolSearch` 中若第 1 个结果被清晰度过滤 `continue`（cpp:3457-3460、3849-3852），`nFailedType` 从未赋值，随后与/或合成读未初始化数组（cpp:3719-3733、4111-4125），返回值随机；且结果数组为空、错误号不变。复刻时应明确判为失败。
2. **错误号遗漏**：`BaseBlobToolSearch` 的 Blob 执行失败、GetBSD 失败、DefectArea 失败都没写错误号（cpp:3176-3190、3194-3208、3257-3275）；`BaseQuickToolSearch`/`BasePatternToolSearch` 的 GetBSD 失败也没写（cpp:3604-3618、3996-4010）。只有对话框试搜 `BlobInspectToolSearch` 五个码都写。
3. **-26 复用**：GetProcessImage 失败与“Blob 个数异常”同码（cpp:2543 等 vs 2950）。
4. **语义疑问**：“缺陷面积”检测却要求“至少有一个 Blob 才 OK”（cpp:2946-2958），没有 Blob 反而 NG。又 `eGreyScale` 连通在 CVL 风格库里通常两种标签都成 Blob（背景也可能被算作一个大 Blob 并通过面积过滤），`getBlob(1)` 是否 1 起下标也未证实 —— 复刻前需用 sv 库在样图上实测对齐。
5. **未初始化成员**：`m_pGuiTrainResultDisplay`、`m_hTrainResultDispWnd` 在两个构造函数里都没初始化（cpp:876-892、1072-1086），而析构 → `ClearTrainGui` 会判断它们（cpp:5040）；未调用 SetTrainResultDisplay 的实例（运行态工厂 new 出来的）读到野值。
6. `SetGuiByCam` 早退条件用 `||`（cpp:4980），宽或高任一接近就不缩放，应为 `&&`；`abs()` 作用于 double（可能走 int 重载截断）。
7. `SetDofZoneSize(low, high, 5)` 的第三参（dupRange）给 5，对缩放无意义（cpp:2524、3377）。
8. 掩膜编辑控件键 `_EditMask` 没带 GUID 前缀（cpp:1665、5026），同一显示上多个工具会互相覆盖/误删。
9. `m_bDlgGUIMask` 不持久化，Load 后靠 `RestoreTrainParam` 置 true（cpp:5136）完成一次性同步，逻辑脆弱。
10. 页签 0 的 `QuickToolSearch`/`PatternToolSearch` 与页签 2 的 `BlobInspectToolSearch` 都不推结果，`GetResultNum()=0`；`ShowTrainResultGui` 恒 false；`m_bAverArea=false` 时 GUI→参数不做任何校验。
11. 拷贝构造/赋值只在“已训练”时复制模板对象，且只复制当前粗定位方式那一个（cpp:1220-1243）；`m_iLanguage` 不复制（恒为基类缺省 1）。
12. 注释与实现不符：Load/Save 注释写 `ModelImage.bmp`、`Pattern.ptq`、`MaskImage.bmp`（cpp:4386-4390、4638-4642），实际为 `Model.bmp`、`Model.ptq`、`Mask.bmp`。
13. 圆工具头：`m_dRadiusMin/Max` 缺省都是 0，开启半径检测而不改值时任何圆都 NG；`m_bCircleEnableDualEdge` 用 BOOL 而同组其它用 bool（h:39-40），序列化时注意。
