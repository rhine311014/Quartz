# search-07 基础灰度矩形定位工具（粗定位 + 灰度穴位 + 四线矩形）与基础线定位工具头文件

本分片两个文件，均已逐段全读：

- **GR** = `VisionASM10/BaseRoughGrayRectSearchTool.cpp`（8929 行，1–8929 全读）
- **LH** = `VisionASM10/BaseRoughLineSearchTool.h`（480 行，1–480 全读）
- 旁证（非本分片，只做字段/调用核对）：GRh = `BaseRoughGrayRectSearchTool.h`，`BaseSearchTool.h/.cpp`，`vsXYDVisionAlign_Liande.cpp`，`Include/svQuickSearch.h`、`svPatternSearchRot.h`、`svPose.h`、`svHistogram.h`、`svFind.h`

工具类型号：`eBaseRoughGrayRectSearchTool = 401`（BaseSearchTool.h:92），`eBaseRoughLineSearchTool = 102`（BaseSearchTool.h:75）。

## 覆盖清单

### GR（BaseRoughGrayRectSearchTool.cpp）共 86 个函数

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CBaseRoughGrayRectSearchTrainDataParam::SaveModelToFile | 17–92 | 训练 Data 参数写 XML（图像通道、粗定位类型、区域/几何参数、4 条找线参数） |
| CBaseRoughGrayRectSearchTrainDataParam::LoadModelFromFile | 94–258 | 同上读回，任何键缺失即整体失败 |
| CBaseRoughGrayRectSearchTrainGuiParam::SaveModelToFile | 260–444 | 训练 GUI 参数写 XML（训练框、搜索框、参考点、EnableRect、4 条卡尺、灰度格网） |
| CBaseRoughGrayRectSearchTrainGuiParam::LoadModelFromFile | 446–870 | 同上读回；EnableRect 的缺省兜底有 bug |
| CBaseRoughGrayRectSearchSearchDataParam::SaveModelToFile | 872–960 | 搜索 Data 参数写 XML（个数、清晰度、分数、角度、缩放、坐标排序、每格灰度/面积范围） |
| CBaseRoughGrayRectSearchSearchDataParam::LoadModelFromFile | 962–1206 | 同上读回；Tray* 三键缺省兼容 |
| CBaseRoughGrayRectSearchSearchGuiParam::SaveModelToFile | 1208–1225 | 每条线"显示拟合点"开关写 XML |
| CBaseRoughGrayRectSearchSearchGuiParam::LoadModelFromFile | 1227–1253 | 同上读回 |
| CBaseRoughGrayRectSearchTrainResult::SaveModelToFile | 1255–1291 | 训练结果（模板原点、清晰度、4 条线段端点）写 XML |
| CBaseRoughGrayRectSearchTrainResult::LoadModelFromFile | 1293–1371 | 同上读回 |
| CBaseRoughGrayRectSearchTool::CBaseRoughGrayRectSearchTool() | 1373–1612 | 构造：GUI 默认几何、语言标签、从 sv 工具取缺省参数 |
| CBaseRoughGrayRectSearchTool::CBaseRoughGrayRectSearchTool(&) | 1614–1825 | 拷贝构造：重建 GUI，复制参数/图像/训练标志，按粗定位类型复制 sv 工具 |
| CBaseRoughGrayRectSearchTool::operator= | 1827–2044 | 赋值：先清 GUI/结果，其余同拷贝构造 |
| CBaseRoughGrayRectSearchTool::~CBaseRoughGrayRectSearchTool | 2046–2051 | 析构：清 GUI 与结果 |
| CBaseRoughGrayRectSearchTool::GetSearchToolType | 2054–2057 | 返回 401 |
| CBaseRoughGrayRectSearchTool::SetDisplay | 2060–2082 | 绑定主显示控件并刷新训练/结果图形 |
| CBaseRoughGrayRectSearchTool::SetTrainResultDisplay | 2085–2098 | 绑定训练结果小窗 |
| CBaseRoughGrayRectSearchTool::GetDisplay | 2102–2105 | 取主显示控件 |
| CBaseRoughGrayRectSearchTool::GetTrainResultDisplay | 2108–2111 | 取训练结果小窗 |
| CBaseRoughGrayRectSearchTool::SetGuiKeyText | 2114–2129 | 改图形 key 前缀（空或相同则拒绝） |
| CBaseRoughGrayRectSearchTool::GetGuiKeyText | 2132–2137 | 取 key 前缀 |
| CBaseRoughGrayRectSearchTool::ShowTrainGui | 2140–2147 | 开关训练图形 |
| CBaseRoughGrayRectSearchTool::ShowTrainResultGui | 2150–2153 | 不支持，恒 false |
| CBaseRoughGrayRectSearchTool::ShowSearchResultGui | 2156–2163 | 开关结果图形 |
| CBaseRoughGrayRectSearchTool::UpdateTrainGuiDisplay | 2166–2337 | 按当前页（0/1/2）决定哪些训练图形可见并挂到容器 |
| CBaseRoughGrayRectSearchTool::UpdateSearchResultGuiDisplay | 2339–2455 | 结果图形可见性 + 挂到静态容器 |
| CBaseRoughGrayRectSearchTool::UpdateGuiDisplay | 2457–2466 | 三个刷新合一 |
| CBaseRoughGrayRectSearchTool::SetTrainDataParam | 2469–2484 | 类型校验后写入 tmp 训练 Data |
| CBaseRoughGrayRectSearchTool::GetTrainDataParam | 2487–2502 | 读 tmp 训练 Data |
| CBaseRoughGrayRectSearchTool::SetTrainGuiParam | 2505–2522 | 写 tmp 训练 GUI 并推到控件 |
| CBaseRoughGrayRectSearchTool::GetTrainGuiParam | 2525–2542 | 先从控件回收再读出 |
| CBaseRoughGrayRectSearchTool::SetTrainImage | 2545–2550 | 设 tmp 训练图 |
| CBaseRoughGrayRectSearchTool::GetTrainImage | 2553–2558 | 取 tmp 训练图 |
| CBaseRoughGrayRectSearchTool::SetMaskImage | 2561–2567 | 设掩膜并同步到掩膜编辑控件 |
| CBaseRoughGrayRectSearchTool::GetMaskImage | 2570–2580 | 取掩膜（m_bDlgGUIMask=false 时从控件取） |
| CBaseRoughGrayRectSearchTool::QuickToolTrain | 2582–2713 | 几何模板训练 + 清晰度 + 模板原点 |
| CBaseRoughGrayRectSearchTool::PatternToolTrain | 2715–2860 | 区域模板训练（周期/精度/层级/角度）+ 清晰度 + 原点 |
| CBaseRoughGrayRectSearchTool::BaseToolTrain | 2862–2878 | "不用粗定位"：直接把几何、区域标志置 OK |
| CBaseRoughGrayRectSearchTool::GrayAreaToolTrain | 2879–2901 | 灰度格页训练：只提交参数，无计算 |
| CBaseRoughGrayRectSearchTool::LineToolTrain | 2903–3063 | 4 条找线 + 4 个交点必须成功，存线段端点 |
| CBaseRoughGrayRectSearchTool::Train | 3068–3126 | 按 m_nBaseSearchToolIndex/粗定位类型分发训练 |
| CBaseRoughGrayRectSearchTool::GetTrainResultImage | 3129–3170 | 取模板小图（几何/区域）或整幅训练图 |
| CBaseRoughGrayRectSearchTool::GetTrainResult | 3173–3188 | 读 tmp 训练结果 |
| CBaseRoughGrayRectSearchTool::IsTrained | 3191–3195 | 几何∨区域∨找线 任一 OK 即真（不含灰度） |
| CBaseRoughGrayRectSearchTool::SetSearchDataParam | 3198–3213 | 写 tmp 搜索 Data |
| CBaseRoughGrayRectSearchTool::GetSearchDataParam | 3216–3231 | 读 tmp 搜索 Data |
| CBaseRoughGrayRectSearchTool::SetSearchGuiParam | 3234–3251 | 写 tmp 搜索 GUI |
| CBaseRoughGrayRectSearchTool::GetSearchGuiParam | 3254–3271 | 读 tmp 搜索 GUI |
| CBaseRoughGrayRectSearchTool::QuickToolSearch | 3273–3413 | 页 0 预览：几何搜索 + 清晰度过滤，只画图不出结果 |
| CBaseRoughGrayRectSearchTool::PatternToolSearch | 3415–3530 | 页 0 预览：区域搜索，同上 |
| CBaseRoughGrayRectSearchTool::GrayAreaToolSearch | 3532–3696 | 页 1 预览：每格灰度均值 / ROI 面积判定 |
| CBaseRoughGrayRectSearchTool::LineToolSearch | 3698–3880 | 页 2 预览：4 线 + 辅助点 + 4 交点画矩形 |
| CBaseRoughGrayRectSearchTool::BaseToolSearch | 3882–4364 | 运行：无粗定位 + 每格 4 线 + 灰度/面积分类 |
| CBaseRoughGrayRectSearchTool::BaseQuickToolSearch | 4366–4990 | 运行：几何粗定位 → 格网随动 → 每格 4 线 + 分类 |
| CBaseRoughGrayRectSearchTool::BasePatternToolSearch | 4992–5589 | 运行：区域粗定位 → 同上 |
| CBaseRoughGrayRectSearchTool::BaseToolSearch_NoRect | 5593–5999 | 运行：无粗定位、无找线，仅灰度分类 |
| CBaseRoughGrayRectSearchTool::BaseQuickToolSearch_NoRect | 6001–6625 | 运行：几何粗定位 + 仅灰度分类 |
| CBaseRoughGrayRectSearchTool::BasePatternToolSearch_NoRect | 6627–7224 | 运行：区域粗定位 + 仅灰度分类 |
| CBaseRoughGrayRectSearchTool::Search | 7228–7309 | 搜索总分发（-1 组合 / 0/1/2 预览） |
| CBaseRoughGrayRectSearchTool::GetResultNum | 7312–7315 | 结果数 = m_SearchResultArray.size() |
| CBaseRoughGrayRectSearchTool::GetResult | 7318–7328 | 越界检查后取结果 |
| CBaseRoughGrayRectSearchTool::LoadModelTrainPatternImage | 7331–7491 | 只读 Model.xml 训练参数 + Model.bmp，裁出模板小图 |
| CBaseRoughGrayRectSearchTool::LoadModelFromFile | 7494–7745 | 读整套模板（xml/bmp/mask/ptq|pts），四个训练标志全置真 |
| CBaseRoughGrayRectSearchTool::SaveModelToFile | 7747–7897 | 写整套模板 |
| CBaseRoughGrayRectSearchTool::UpdateTrainGuiData | 7899–8027 | 控件 ⇄ tmp 训练 GUI 参数；"均分"时按步距重排格网 |
| CBaseRoughGrayRectSearchTool::UpdateSearchGuiData | 8029–8081 | 结果图形统一配色线宽 |
| CBaseRoughGrayRectSearchTool::UpdateDisplayEditMask | 8084–8105 | 掩膜编辑控件与掩膜图同步 |
| CBaseRoughGrayRectSearchTool::ClearGraphicsArray | 8108–8118 | 清图形指针数组（不 delete，对象是成员数组） |
| CBaseRoughGrayRectSearchTool::ClearAllGui | 8121–8128 | 清训练 + 结果图形 |
| CBaseRoughGrayRectSearchTool::ClearResult | 8131–8151 | 清结果与全部结果图形数组 |
| CBaseRoughGrayRectSearchTool::SetGuiByCam | 8153–8202 | 相机分辨率变化时按比例缩放全部训练图形 |
| CBaseRoughGrayRectSearchTool::ClearTrainGui | 8204–8243 | 从交互容器移除训练图形 |
| CBaseRoughGrayRectSearchTool::ClearResultGui | 8245–8305 | 从静态容器移除结果图形 |
| CBaseRoughGrayRectSearchTool::GetPatternImage | 8308–8355 | 从 tmp 训练图裁模板区域 |
| CBaseRoughGrayRectSearchTool::RestoreTrainParam | 8358–8365 | 训练参数回滚到已提交值 |
| CBaseRoughGrayRectSearchTool::RestoreSearchParam | 8368–8374 | 搜索参数回滚 |
| CBaseRoughGrayRectSearchTool::SetLanguage | 8375–8452 | 0 英 / 1 中 标签 |
| CBaseRoughGrayRectSearchTool::ShowSearchResultRect | 8454–8469 | 画粗定位匹配框 |
| （注释掉的旧 ShowSearchResultRect） | 8472–8499 | 死代码 |
| CBaseRoughGrayRectSearchTool::ShowSearchResultFirstCross | 8501–8522 | 画粗定位参考点十字（红，标签带坐标） |
| （注释掉的旧 ShowSearchResultCross） | 8524–8550 | 死代码 |
| CBaseRoughGrayRectSearchTool::ShowSearchAuxiResultCross | 8552–8573 | 画辅助点十字 |
| CBaseRoughGrayRectSearchTool::ShowSearchResultLine | 8575–8598 | 画线段（数组溢出风险，见缺陷） |
| CBaseRoughGrayRectSearchTool::FindLineUseMidPoint | 8600–8645 | 辅助点 = 首、末参与拟合点的中点 |
| CBaseRoughGrayRectSearchTool::ShowFindLineFitPoint | 8647–8683 | 画拟合点（参与=黄，剔除=红） |
| CBaseRoughGrayRectSearchTool::ShowSearchResultGrayRect | 8685–8716 | 画格子框，信息以 "NG" 开头则红色线宽 3 |
| CBaseRoughGrayRectSearchTool::ShowSearchResultLineRect | 8718–8749 | 同上（无调用，死代码） |
| CBaseRoughGrayRectSearchTool::GetResultErrInfo | 8751–8929 | 错误码 → 中英文文本 |

### LH（BaseRoughLineSearchTool.h）

| 项 | 起止行 | 一句话作用 |
|---|---|---|
| struct tagBaseRoughLineSearchTrainDataParam | 18–85 | 线定位训练 Data：粗定位类型、掩膜、区域/几何参数、1 条找线参数 + m_bLineParaSame、m_nLineAngleType |
| tagBaseRoughLineSearchTrainDataParam::ctor | 47–75 | 缺省值（同 GR 族：-10..10°、Grau 2、Noise 10、Length 20、对比度 10、半宽 1、局外点 10） |
| tagBaseRoughLineSearchTrainDataParam::GetSearchToolType | 77–80 | 返回 102 |
| struct tagBaseRoughLineSearchTrainGuiParam | 88–151 | 训练框、搜索框、参考点、1 条卡尺几何与掩膜、可见性 |
| tagBaseRoughLineSearchTrainGuiParam::ctor | 117–141 | 卡尺 20 个、投影 20、搜索 100、方向 π/2 |
| tagBaseRoughLineSearchTrainGuiParam::GetSearchToolType | 143–146 | 返回 102 |
| struct tagBaseRoughLineSearchSearchDataParam | 154–213 | 个数、清晰度、分数、角度、缩放、坐标排序；夹角判定字段已注释 |
| tagBaseRoughLineSearchSearchDataParam::ctor | 179–203 | 缺省 1 个、0.8、±5°、缩放 1、排序关、间隔 64 |
| tagBaseRoughLineSearchSearchDataParam::GetSearchToolType | 205–208 | 返回 102 |
| struct tagBaseRoughLineSearchSearchGuiParam | 216–255 | 结果可见性、m_nLineSearchShowMode、拟合点显示与颜色 |
| tagBaseRoughLineSearchSearchGuiParam::ctor | 229–245 | OK 点黄 RGB(255,255,0)、NG 点红 |
| tagBaseRoughLineSearchSearchGuiParam::GetSearchToolType | 247–250 | 返回 102 |
| struct tagBaseRoughLineSearchTrainResult | 258–294 | 模板原点、线段端点、清晰度 |
| tagBaseRoughLineSearchTrainResult::ctor | 270–284 | 全 0，清晰度 1.0 |
| tagBaseRoughLineSearchTrainResult::GetSearchToolType | 286–289 | 返回 102 |
| class CBaseRoughLineSearchTool（声明） | 298–477 | 方法原型 301–407、成员 411–473（实现在 BaseRoughLineSearchTool.cpp，不属本分片） |

## 工作原理

### 1. 工具用途与两级索引

401 工具 = **料盘穴位检测器**：可选粗定位（几何/区域/无）把一个 R×C 灰度格网随动到料盘上，对每格做"灰度均值 + 可选四线矩形面积"分类，输出 **正常产品数 / 搭边数 / 空位数** 和每格结果框。运行时 Liande 的 FALP 流程把它当"检测模板（eInspectSearch）"在拾取前跑一次（vsXYDVisionAlign_Liande.cpp:8668–8745）。

两级索引决定走哪条路径：

- `m_nBaseSearchToolIndex`（基类成员，BaseSearchTool.h:265；基类构造置 -1，BaseSearchTool.cpp:25）：
  - -1 = 运行时组合搜索（DlgSearch 退出/确认时复位为 -1，DlgSearch.cpp:1123/1285/3370）；
  - 0 = 粗定位页；1 = 灰度格页；2 = 四线矩形页（对话框切页时设置，DlgBaseRoughGrayRectSearchTool.cpp:415/484/512）。
- `m_nBaseRoughSearchToolIndex`（训练 Data）：0 = 几何 scQuickSearchTool，1 = 区域 scPatternSearchRot，2 = 不用粗定位。
- `m_bEnableRect`（训练 GUI，GRh:123 缺省 true，"20240905 wm 启用矩形定位"）：组合搜索时是否跑四线矩形。

训练分发 `Train()`（GR:3068–3126）：

| m_nBaseSearchToolIndex | 粗定位类型 | 调用 |
|---|---|---|
| -1 | — | 什么都不做，返回 false |
| 0 | 0 / 1 / 2 | QuickToolTrain / PatternToolTrain / BaseToolTrain |
| 1 | — | GrayAreaToolTrain |
| 2 | — | LineToolTrain |

搜索分发 `Search()`（GR:7228–7309），入口先 `ClearResult()`、错误号清 0：

| m_nBaseSearchToolIndex | m_bEnableRect | 粗定位 0 | 粗定位 1 | 粗定位 2 |
|---|---|---|---|---|
| -1 | true | BaseQuickToolSearch | BasePatternToolSearch | BaseToolSearch |
| -1 | false | BaseQuickToolSearch_NoRect | BasePatternToolSearch_NoRect | BaseToolSearch_NoRect |
| 0 | — | QuickToolSearch | PatternToolSearch | 返回 false |
| 1 | — | GrayAreaToolSearch | ← | ← |
| 2 | — | LineToolSearch | ← | ← |

注意分发用的是 **tmp** 参数（`m_tmpTrainGuiParam.m_bEnableRect`、`m_tmpTrainDataParam.m_nBaseRoughSearchToolIndex`，GR:7237–7266），而搜索本体多数用**已提交**参数（m_TrainGuiParam/m_TrainDataParam），搜索 Data 用 tmp。运行时加载后两者相同，不影响结果。

**只有 -1 的六个组合函数会 push `m_SearchResultArray`**；0/1/2 三个预览函数只画图，`GetResultNum()` 为 0。

### 2. 参数一览（缺省值）

训练 Data（GRh:22–70；构造函数 GR:1522–1534、1579–1590 再从 sv 工具取缺省）：

| 字段 | XML 键 | 缺省 | 含义 / 单位 |
|---|---|---|---|
| m_nImageChannel（基类） | ImageChannel | 0 | 彩色转灰：0=(R+G+B)/3（GetGrayImage），1/2/3=R/G/B（BaseSearchTool.cpp:167–205） |
| m_nBaseRoughSearchToolIndex | BaseRoughSearchToolIndex | 0 | 0 几何 / 1 区域 / 2 无 |
| m_CoarseScale | CoarseScale | 取 PatternSearch 缺省 | 区域定位最粗金字塔层 |
| m_Accuracy | Accuracy | 取 PatternSearch 缺省 | 区域定位精度 |
| m_dAngleLow / High | AngleLow/AngleHigh | -10 / 10 | 度，区域定位**训练时**设角度范围 |
| m_nCycleNumber | CycleNumber | 1 | 区域定位旋转周期（对称件） |
| m_dGrau | Grau | 取 QuickSearch 缺省（结构体 2.0） | 几何颗粒度 |
| m_lNoiseThre | NoiseThre | 取 QuickSearch 缺省（10） | 几何噪声阈值 |
| m_lLengthThre | LengthThre | 取 QuickSearch 缺省（20） | 几何细节长度阈值 |
| m_bMaskEnable | MaskEnable | false | 训练掩膜 |
| m_bDlgGUIMask | （不存盘） | true | 掩膜图来源切换标志 |
| 每线 i=0..3：m_dLineContrastThre | LineTrainData_i/ContrastThre | 取 FindLine 缺省（10） | 卡尺对比度阈值 |
| m_lLineFilterHalfWidth | FilterHalfWidth | 取 FindLine 缺省（1） | 滤波半宽 px |
| m_nLineOutPointNum | OutLineNum | 10 | 允许剔除的局外点个数（RANSAC 鲁棒） |
| m_edgePropertyLine | EdgeProperty | 取 FindLine 缺省（eDontCare） | 边缘极性 |
| m_bLineSortByScore | SortByScore | TRUE | 卡尺候选按分数排序 |
| m_bLineEnableDualEdge | DualEdge | FALSE | 双边缘（第二极性取反） |
| m_nLineFitPointIndex | FitPointIndex | 0 | 拟合点序号 |

训练 GUI（GRh:85–157；构造 GR:1391–1449、1538–1557、1592–1603）：

- `m_QuickTrainAffineRect` 中心 (350,240) 100×100、旋转/斜切 0（GR:1391）；`m_PatternTrainRect` 中心 (350,240) 100×100（GR:1396）；`m_SearchRect` 中心 (350,240) 652×380（GR:1401）；`m_ModelPoint` (350,240)，十字 40×40（GR:1406）。
- 灰度格 `m_GrayTrainAffineRect[j][i]`（j=行、i=列，最多 10×10，BaseSearchTool.h:50–51）：构造摆在 (100+10i, 100+10j)、50×50（GR:1429）。`m_bAverArea`=true（均分）、`m_nRowNum/ColNum`=1、`m_dRowDis/ColDis`=10 px、`m_nRowIndex/ColIndex`=0（当前选中格，画线宽 3，GR:2240–2243）。
- 4 条卡尺 `m_GuiFindLine[i]`：起点 (200+50i, 300+50i)、终点 (200+50i, 150+50i)，`SetCaliperParams(20, 90°, 50, 5, TRUE)`（GR:1439–1440）→ tmp 参数里卡尺数 20、搜索长 50、投影长 5、搜索方向 90°（结构体默认的 20/100 被 GUI 值覆盖）。掩膜 `m_vdLineCaliperMaskData` / `m_vbLineCaliperMask`。
- 四条线编号约定（GR:3005–3011）：0 = 上边，1 = 右边，2 = 下边，3 = 左边。

搜索 Data（GRh:171–253；构造 GR:1560–1573）：

| 字段 | XML 键 | 缺省 | 含义 |
|---|---|---|---|
| m_nSearchNum | SearchNum | 1 | 粗定位个数（组合模式实际只用第 1 个） |
| m_bEnableSharpness / m_dSharpThre | EnableSharpScore / SharpThre | false / 0.5 | 清晰度比值下限 |
| m_dAcceptScore | AcceptScore | 0.8 | 几何=接收阈值；区域=混淆阈值，接收阈值=0.9×（svPatternSearchRot.h:102） |
| m_dAngleLow/High | AngleLow/AngleHigh | -5 / 5 | 度，仅几何搜索用 |
| m_dSizeLow/High | SizeLow/SizeHigh | 1 / 1 | 几何缩放范围 |
| m_bCoordSortEnable 等 | CoordSort* | false、eCoordXOnly、升序、升序、gap 64 | 多结果坐标排序 |
| m_bGrayParaSame | GrayRectPara/GrayParaSame | TRUE | 仅 UI 用（各格参数相同） |
| 每格 m_bMeanRange | Para_ji/MeanRange | TRUE | **搜索中未使用**（判定被注释，GR:3589/3606） |
| m_bAreaRange | AreaRange | TRUE | 面积判定开关 |
| m_bStdRange / m_dMin/MaxStd | StdRange / MinStd / MaxStd | TRUE / 0 / 255 | **未使用**（从不计算标准差） |
| m_bTrayMeanRange | TrayMeanRange | TRUE | 存盘但判定不看它 |
| m_dMinMean / m_dMaxMean | MinMean / MaxMean | 0 / 255 | 产品灰度均值范围 |
| m_dTrayMinMean / Max | TrayMinMean / TrayMaxMean | 0 / 255 | 空料盘底灰度范围 |
| m_dMinArea / m_dMaxArea | MinArea / MaxArea | 0 / **255** | 面积范围 px²（缺省 255 明显不合理，见缺陷） |
| m_dCurMean / m_dCurArea | （不存盘） | — | 本次测得值，保留 3 位小数，供对话框显示 |

### 3. 训练流程

**QuickToolTrain**（GR:2582–2713），错误号统一 -1：
1. `UpdateTrainGuiData(true)` 回收控件；`SetGranularity / SetNoiseThre / SetLengthThre`，失败 -1。
2. 掩膜启用时掩膜图取自编辑控件（GR:2615–2618）。
3. 彩色图（PixelSize≠1）先按 ImageChannel 转 8 位灰度，掩膜同样转（GR:2621–2636）。
4. `scQuickSearchTool::Train(img[, mask], QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)`；失败先刷新 GUI（清掉旧轮廓）再 -1。
5. 清晰度：`scImageSharpness::Execute(img, QuickTrainAffineRect.BoundingBox(), s)`，失败则记 1（GR:2672–2694）。
6. `GetModelOrigin` → `TrainResult.m_dModelX/Y`；全部 tmp 提交为正式值，`m_bQuickTrainOK=true`。

**PatternToolTrain**（GR:2715–2860），错误号统一 -11：
`SetDofRotateCycle(CycleNumber)` → `SetAccuracy` → `SetCoarsestScale` → 角度：若 |Low−High| < DBL_EPSILON 用 `SetDofNominalRotate(Low°)`，否则 `SetDofZoneRotate(Low°, High°, 360°)`（GR:2750–2762）→ 掩膜/转灰 → `Train(img[, mask], ModelPoint, &PatternTrainRect)` → 清晰度取 `PatternTrainRect` → `GetPatternOrigin` → 提交。

**BaseToolTrain**（GR:2862–2878）：不训练任何模板，直接 `m_bQuickTrainOK = m_bPatternTrainOK = true` 并提交参数。

**GrayAreaToolTrain**（GR:2879–2901）：只提交参数，`m_bGrayTrainOK=true`。

**LineToolTrain**（GR:2903–3063）：在训练图上对 i=0..3 配置并执行找线（配置序列见 §5.3）；任一线失败 → `-31-i` 返回；求 4 个交点 L0∩L1、L1∩L2、L2∩L3、L3∩L0（`sfInterSectLineLine`），任一失败或无交点 → -35；成功把 4 条找到的线段端点存入 TrainResult（**搜索时并不使用这些端点**），`m_bLineTrainOK=true`。

`IsTrained()` = Quick ∨ Pattern ∨ Line（GR:3193，不含 Gray）。

### 4. 粗定位（几何 / 区域）搜索设置

几何（GR:3286–3319、4391–4424、6026–6059）：`SetNumToFind(SearchNum)`、`SetAcceptThreshold(AcceptScore)`、`SetDofZoneRotate(Low°, High°, 360°)`、`SetDofNominalSize(1.0)`、`SetDofZoneSize(SizeLow, SizeHigh, 5)`；任何一步失败 -1。执行 `Execute(img, m_TrainGuiParam.m_SearchRect)`；失败或结果数 ≤0 → -1。

区域（GR:3428–3440、5017–5029、6652–6664）：只设 `SetAcceptNum(SearchNum)` 与 `SetAcceptScore(AcceptScore)`（角度在训练时已定）；失败/无结果 -11。

两者：启用排序时 `SortByCoordXY(gap, method, orderX, orderY)`。

清晰度过滤（如 GR:3377–3401）：启用时对结果的 `m_MatchRect`（轴对齐 scRect）算清晰度 s，比值 r = s / TrainResult.m_dSharpness；**仅当计算成功且 r < SharpThre** 才 `continue` 丢弃该结果；计算失败不丢。

角度单位：`scPose::GetRotate()` 返回 scDegree（Include/svPose.h:14），故 `CSearchResult::m_dAngle` 为**度**；计算变换时转弧度 `scRadian(GetRotate()).ToDouble()`。

### 5. 组合搜索（m_nBaseSearchToolIndex = -1）

#### 5.1 前置检查与错误号

| 函数 | 检查 |
|---|---|
| BaseQuickToolSearch | !Quick → -2；!Gray → -22；!Line → -36（GR:4373–4389） |
| BasePatternToolSearch | !Pattern → -12；!Gray → -22；!Line → -36（GR:4999–5015） |
| BaseToolSearch | !Gray → -22；!Line → -36（GR:3889–3899） |
| *_NoRect | 同上但不要求 Line（检查被注释，GR:5606–5610、6020–6024、6646–6650） |

图像转灰失败：BaseQuick 系 -1，BasePattern 系 / BaseTool 系 -11。

#### 5.2 粗定位位姿 → 格网随动

只取**第 1 个**粗定位结果（`for k=0; k<1`，GR:4479），即使 SearchNum>1。设粗定位结果位置 P、旋转 θ（弧度）、模板原点 O（`GetModelOrigin` / `GetPatternOrigin`）：

$$T = P - R(\theta)\,O,\qquad X' = R(\theta)\,X + T,\qquad R(\theta)=\begin{pmatrix}\cos\theta & -\sin\theta\\ \sin\theta & \cos\theta\end{pmatrix}$$

（GR:4510–4516）每个训练格的三个角 Po、Px、Py 与中心 Ct 都用此式映射，`SetCornersPoPxPy(Po', Px', Py')` 得到随动后的格子 G'ᵢⱼ（GR:4552–4574）。BaseToolSearch* 无粗定位，G'ᵢⱼ = 训练格原样（GR:3941–3947）。

#### 5.3 每格四线的位置（相对格 [0][0] 复制）

记训练格 [0][0] 中心 C₀₀，随动后格 ij 中心 C'ᵢⱼ、其 X 轴旋转 θ'ᵢⱼ（= θ + 格自身旋转）：

$$D_{ij} = C'_{ij} - R(\theta'_{ij})\,C_{00}$$

- 有粗定位（GR:4578–4607）：线端点 $S' = R(\theta)\,S + D_{ij}$，E 同理。当格子无自身旋转（θ'=θ）时等价于 $S' = R(\theta)(S - C_{00}) + C'_{ij}$——**四条卡尺是以格 [0][0] 为基准画的，复制到每个格子**。
- 无粗定位（BaseToolSearch，GR:3951–3980）：$S' = S + D_{ij}$（不旋转端点）。

每条线 m 的配置序列（GR:3967–4003，训练、预览、组合三处完全一致）：
`SetCaliperNum(n)` → `SetCaliperMasked(mask)` → `SetCaliperParams(n, 搜索方向rad, 搜索长, 投影长)` → `SetStartXYEndXY(S', E')` → `SetOutLineNum(局外点, eRansacRobust)` → `SetFitPointIndex` → `EnableCaliperSortByScore` → `SetCaliperProperty(对比度, 极性[, 第二极性], 半宽)`，其中双边缘时第二极性 = 第一极性取反（DarkToLight↔LightToDark，DontCare 保持），然后 `Execute(img, lineSeg, rms)`。
找线失败只记 `-31-m` 并 `continue` 到下一条线（组合模式不中止）；成功后算辅助点（§7）并画拟合点。

#### 5.4 每格分类状态机（BaseToolSearch / BaseQuickToolSearch / BasePatternToolSearch）

对 i = 0..ColNum-1（外层，列）、j = 0..RowNum-1（内层，行）：

1. 在 **G'ᵢⱼ（灰度格，不是四线矩形）** 内求 256 级直方图 `sfHistogram(img, G'ᵢⱼ, hist)`，μ = `scHistoStats::Mean()`；CurMean 存 `%.3f` 舍入值（比较用未舍入 μ）。
   失败 → 错误号 -21，格框标 "NG:sfHistogram"，`bFindRect=false`，**不计入任何计数**，下一格（GR:4053–4066）。
2. 若四线全部找到：
   - 求 4 交点 c₀=L0∩L1、c₁=L1∩L2、c₂=L2∩L3、c₃=L3∩L0；**任一失败 → -35 并立即 `return false`，整盘作废、不 push 结果**（GR:4086–4115）。
   - 画四边 c₀c₁、c₁c₂、c₂c₃、c₃c₀。角点是否落在格内的判定已屏蔽（"20240701 wm 屏蔽点位置判定"，GR:4771–4789），错误码 -25 不再出现。
   - 面积 A = 四角点**轴对齐外接矩形**的 宽×高（`scPolyline::BoundingBox`，GR:4751–4763）。若 AreaRange 开且 A ∉ [MinArea, MaxArea] → -28、"NG:Product Edging(Area)"、`bFindRect=false`、**m_nEmptyProductNum++**（注意计入"空位"），下一格。
   - 灰度：若 μ ∉ [MinMean, MaxMean]：
     - 若 μ ∉ [TrayMinMean, TrayMaxMean] → **搭边**：-26、"NG:Product Edging(Tray Mean Out)"、`bFindRect=FALSE`、m_nEdgeProductNum++；
     - 否则 → **空位**：-27、"OK:Product Empty(Tray Mean In)"、`bFindRect=TRUE`、m_nEmptyProductNum++。
   - 否则 → **正常产品**：m_nCurProductNum++、`bFindRect=true`、标签 "亮度:%.3f;面积:%.3f"。
3. 若四线未全找到：只画找到的那几条线，跳过面积判定，做同样的灰度三分类；μ 在产品范围内时**仍记为正常产品**（面积显示 0）（GR:4238–4332）。

区间边界都是闭区间（越界判定用 `<` / `>`）。每格恰好 push 一个 `CResultSearchRect{G'ᵢⱼ, bFindRect}` 到 `m_vACFSearchRect`，顺序为**列优先**（先列 i 后行 j）。**bFindRect 的语义是"非 NG"，空位也是 TRUE**。

`nFailedType[][]` 被赋值但最终判定被注释（GR:4349–4358），组合函数的返回值：BaseTool* 恒 true；BaseQuick*/BasePattern* 返回粗定位 bRet（true）；仅当 `m_SearchResultArray` 为空（第 1 个粗定位被清晰度过滤掉）返回 false，此时**错误号保持 0**。`m_nResultErrNumber` 是"最后一次写入"的值，可能是 -27（空位）等非致命码，但返回仍为 true。

#### 5.5 *_NoRect 变体（m_bEnableRect=false）

与 §5.4 相同，但不跑找线、无面积判定：直方图失败 → NG；μ 越产品范围再按料盘范围分搭边/空位；否则正常（GR:5668–5967、6296–6593、6898–7192）。`m_dCurArea` 恒 0。

### 6. 预览搜索（对话框单页测试，不产出结果）

- **QuickToolSearch / PatternToolSearch**（GR:3273–3530）：设置同 §4；对前 min(N, 50) 个结果做清晰度过滤，画匹配框（`MatchRegion`）与参考点十字（`GetPosition`）。
- **GrayAreaToolSearch**（GR:3532–3696）：格子 = 训练格原样；直方图成功则按 §5.4 灰度三分类（搭边 → nFailedType=-10、-26；空位 → -27 但不算失败）；直方图失败只画 "NG:sfHistogram" 不 `continue`；AreaRange 开时面积 = 格子 ROI 自身 XLength×YLength（常数，与产品无关），越界 -28 失败；任一格 nFailedType≠0 → 返回 false。
- **LineToolSearch**（GR:3698–3880）：卡尺用训练位置原样；任一线失败或辅助点失败 → `-31-j` 立即返回；画辅助点、拟合点；4 交点失败 -35；画四边；返回 true。

### 7. 辅助点与拟合点

`FindLineUseMidPoint(m)`（GR:8600–8645）：取 `GetFitData(points)` 与 `GetUsed(used)`，pointS = 第一个 used 点，pointE = 最后一个 used 点，辅助点 = (pointS + pointE)/2；points 为空返回 false。若没有任何 used 点，返回 (0,0) 且为 true。组合模式里辅助点只算不画（画的调用被注释，GR:4027），**也不进结果**。

`ShowFindLineFitPoint(m)`（GR:8647–8683）：每个探测点画 45° 斜十字（13×13），参与拟合用 `m_cLineColorOKFitPoint` 黄，剔除用 `m_cLineColorNGFitPoint` 红。

### 8. 结果结构 CSearchResult（BaseSearchTool.h:162–242）

组合模式每次只 push **1 个** CSearchResult：

| 字段 | 内容 |
|---|---|
| m_dPosX / m_dPosY | 粗定位位置（模板参考点在图像中的位置，px）；BaseToolSearch* 为缺省值 |
| m_dAngle | 粗定位旋转，**度** |
| m_dScore | 粗定位得分 |
| m_vTrainSearchRect | [粗定位 MatchRegion]（BaseToolSearch* 为空） |
| m_vACFSearchRect | 每格 {G'ᵢⱼ, bFindRect}，列优先 |
| m_nCurProductNum / m_nEdgeProductNum / m_nEmptyProductNum | 正常 / 搭边 / 空位（含面积异常）计数 |

**没有**主点精定位、没有辅助点、没有四线交点进入结果——四线只用于面积判定和显示。

### 9. 错误码（GR:2584–2587 分段约定；GetResultErrInfo GR:8751–8929）

| 码 | 含义 |
|---|---|
| -1 | 几何定位失败（参数设置、转灰、执行、无结果） |
| -2 | 几何未训练 |
| -11 | 区域定位失败；BaseTool* / BasePattern* 的转灰失败也用它 |
| -12 | 区域未训练 |
| -21 | 灰度直方图失败 |
| -22 | 灰度未训练 |
| -25 | 角点越界（已屏蔽，不再产生） |
| -26 | 搭边（灰度落在产品与料盘范围外） |
| -27 | 空位（灰度落在料盘范围内）——非致命 |
| -28 | 面积异常 |
| -29 / -30 | 只有文本，代码不产生 |
| -31..-34 | 找线 1..4 失败 |
| -35 | 求交点失败 |
| -36 | 找线未训练 / LineToolSearch 转灰失败 |
| -38 | 夹角超限（只有文本） |

文本格式 `"Err:%d" + 描述`，中间无分隔符。

### 10. 持久化（模板目录）

`SaveModelToFile(dir)`（GR:7747–7897）：目录不存在则 `CreateDirectory`；写 `Model.xml`（UTF-8 声明）、`Model.bmp`（m_ImageTrain）、`Mask.bmp`（MaskEnable 且有效时）、按粗定位类型写 `Model.ptq`（几何）或 `Model.pts`（区域），类型 2 不写模板文件。

XML 树（数值全部 `%f`，6 位小数；AngleLow/High 为度，XRotation/Skew/SearchRotation 为弧度）：

```
Config
 ├ ToolType = 401
 ├ CamParam { CamHeight, CamWidth }
 ├ TrainDataParam { ImageChannel, BaseRoughSearchToolIndex, CoarseScale, Accuracy, AngleLow, AngleHigh,
 │                  CycleNumber, Grau, NoiseThre, LengthThre, MaskEnable,
 │                  LineTrainData_0..3 { ContrastThre, FilterHalfWidth, OutLineNum, EdgeProperty,
 │                                       SortByScore, DualEdge, FitPointIndex } }
 ├ TrainGuiParam { PatternTrainRect{OriginX,OriginY,SizeX,SizeY}, QuickTrainAffineRect{CenterX,CenterY,
 │                 XLength,YLength,XRotation,Skew}, SearchRect{OriginX..SizeY}, ModelPoint{CenterX,CenterY,
 │                 ModelPointVisible}, EnableRect,
 │                 LineTrainGUI_0..3 { CaliperNum, StartX, StartY, EndX, EndY, ProjectLen, SearchLen,
 │                   SearchRotation, CaliperVisible, CaliperMaskEnable,
 │                   MaskParam{ MaskDataNum, MaskData0.., EnableMaskDataNum, EnableMaskData0.. } },
 │                 AverArea, RowNum, ColNum, RowDis, ColDis, RowIndex, ColIndex,
 │                 GrayTrainAffineRect{ GrayRect_<j><i> {CenterX,CenterY,XLength,YLength,XRotation,Skew} ×100 } }
 ├ SearchDataParam { SearchNum, EnableSharpScore, SharpThre, AcceptScore, AngleLow, AngleHigh, SizeLow, SizeHigh,
 │                   CoordSortEnable, CoordSortMethod, CoordSortOrderX, CoordSortOrderY, CoordSortGap,
 │                   GrayRectPara{ GrayParaSame, Para_<j><i>{ MeanRange, AreaRange, StdRange, TrayMeanRange,
 │                     MinMean, MaxMean, MinStd, MaxStd, MinArea, MaxArea, TrayMinMean, TrayMaxMean } ×100 } }
 ├ SearchGuiParam { SearchGui_0..3 { ShowLineFitPoint } }
 └ TrainResult { ModelX, ModelY, Sharpness, LineTrainResult_0..3 { StartX, StartY, EndX, EndY } }
```

全部 10×10 = 100 格都写（不管 RowNum/ColNum），写出顺序外层 i（列）内层 j（行），键名 `GrayRect_%d%d`/`Para_%d%d` 的格式参数是 (j, i)，即**先行号后列号**（GR:416–420、914–918）。

`LoadModelFromFile(dir)`（GR:7494–7745）：按上树顺序逐键读，任一缺失返回 false；兼容项：TrayMeanRange 缺省 TRUE、TrayMinMean 0、TrayMaxMean 255（GR:1122–1195）。按粗定位类型加载 ptq/pts，类型 2 跳过；成功后 tmp 与正式参数同值，**Quick/Pattern/Gray/Line 四个训练标志全部置 true**（GR:7735–7738）。

`LoadModelTrainPatternImage(dir, img)`（GR:7331–7491）：只读 ToolType、TrainDataParam、TrainGuiParam 与 Model.bmp；几何取 QuickTrainAffineRect 外接框、区域取 PatternTrainRect 外接框裁子图，类型 2 返回整图。

### 11. 训练 GUI ⇄ 参数、格网均分

`UpdateTrainGuiData(true)`（GR:7899–7954）：回收训练框/参考点/搜索框；若 `m_bAverArea`：以控件格 [0][0] 为模板，格 [j][i] 中心 = C₀₀ + (ColDis·i, RowDis·j)，长度/旋转/斜切与 [0][0] 相同（步距沿**图像轴**，不随格子旋转）；否则逐格读控件。再回收 4 条卡尺几何与掩膜。`UpdateTrainGuiData(false)` 反向下发，均分规则相同（GR:7973–7993）。

### 12. 相机分辨率变化缩放 SetGuiByCam（GR:8153–8202）

宽或高 < 1 拒绝；若 |新宽−旧宽| < 10 **或** |新高−旧高| < 10 直接返回 true 不缩放。否则所有训练图形中心/尺寸按 sx = 新宽/旧宽、sy = 新高/旧高 缩放；参考点十字高度按宽比例；卡尺端点按 sx/sy、投影长与搜索长都按 sx；最后更新 m_CamWidth/Height。

### 13. 运行时调用（Liande FALP 拾取前空盘/搭边检查）

`OnlineEmptyTrayAndDisInspect_LianDe`（vsXYDVisionAlign_Liande.cpp:8668–8745）：只用检测模板位置 1（pos 0），检测模板索引 0..4，延时 `ObjectSearchDelayTime` 后拍照 → `SearchMark(eInspectSearch)` → 若工具类型是 401，从第一个结果读三计数并写日志 `D:\VisionASMLog\TrayInspection_Platform%d.txt`。
调用方 `OnlineSearchAndAlignMultiFALP_LianDe`（同文件 7887–7997）：
- 启用 `m_bEnableEdgeTray` 且搭边数 > 0 → `ReportObjectSearchResultFALP_LianDe(nComm, FALSE, 0, 0)`，错误类型 eGrayRectInspectToolEdge；
- 正常产品数 < 1 → `(FALSE, 0, 1)` 通知换盘，eGrayRectInspectToolEmpty；
- 拾取定位个数 ≠ 正常产品数 → `(FALSE, 0, 0)`，eGrayRectInspectToolNumDiff；
- 双吸头最后几片换盘：`m_bLastPickSetting` 时若 (产品数 ≤ 2 且 m_nDoublePickStatus == 3) 或 产品数 ≤ 1 → 置换盘标志随成功回复下发（同文件 8504–8513）。
寄存器打包细节在 `PackRePlcObjectSearchFALP_LianDe`（协议分片）。

### 14. LH：基础线定位工具（102）接口要点

- `BASE_LINE_TOOL_NUM = 1`（BaseSearchTool.h:48）：只有 1 条找线；成员注释"两个找线工具"不符（LH:452）。
- 与 401 同构的训练/搜索参数，额外字段：`m_bLineParaSame`（LH:37，缺省 true）、`m_nLineAngleType[]`（LH:45，缺省 0）、搜索 GUI `m_nLineSearchShowMode[]`（LH:224，缺省 0）、`m_bLineShowFitPoint[]`；夹角判定字段整体注释（LH:172–176、197–201）。三个新字段的语义在 BaseRoughLineSearchTool.cpp（别的分片）。
- 训练结果仍带 m_dModelX/Y、线段端点、清晰度（LH:258–294）。
- 比 401 多的虚接口：`SetTrainState(bool)`（LH:337）、`SetTrainResult(...)`（LH:340）；私有 `BaseLineToolSearch`（LH:380）、`ShowSearchResultLineSeg`、`ShowSearchResultLineAuxiCross`、`FindLineUsePoint(idx, 中点, 起点, 终点)`（LH:407，三点辅助点，比 401 的只取中点多两个）。
- 显示数组：`m_GuiSearchLine[1][50]`、`m_GuiSearchLineSeg[1][50]`、拟合点/辅助点各 `[1][4096]`（LH:468–473）。

## 接口与调用关系

本范围调用：
- sv 算法库：`scQuickSearchTool`（SetGranularity/SetNoiseThre/SetLengthThre/Train/Execute/SetNumToFind/SetAcceptThreshold/SetDofZoneRotate/SetDofNominalSize/SetDofZoneSize/SortByCoordXY/GetResult/GetModelOrigin/GetTrainFeatures*/Load|SaveTrainModel*BinaryFile，Include/svQuickSearch.h）；`scPatternSearchRot`（SetDofRotateCycle/SetAccuracy/SetCoarsestScale/SetDofNominalRotate/SetDofZoneRotate/Train/SetAcceptNum/SetAcceptScore/Execute/GetPatternOrigin/GetPatternImage，svPatternSearchRot.h）；`scFindLine`（svFind.h:73–147）；`sfInterSectLineLine`；`sfHistogram(cpImage&, scAffineRect, hist)`（svHistogram.h:25）+ `scHistoStats::Mean`；`scImageSharpness::Execute`；`scPolyline::BoundingBox`；`scDIB`；`vcXMLConfigurator`。
- 基类：`CBaseSearchTool::GetProcessImage`（BaseSearchTool.cpp:167）、`CreateGUID`、`GetResultErrNumber`、m_CamWidth/m_CamHeight、m_iLanguage。

谁调用本范围：
- 工厂/克隆：vsBaseVisionAlign.cpp:41272–41274（new）、41390–41393（拷贝构造）。
- 设计对话框：DlgSearch.cpp:2056–2090（拷贝构造、取掩膜、绑定训练结果窗）；DlgBaseRoughGrayRectSearchTool.cpp、DlgBaseGrayAreaTool.cpp:1216 等设 m_nBaseSearchToolIndex。
- 显示：VisionAlignGui.cpp:731/1106/1530/1736 按类型 401 分支。
- 运行：vsXYDVisionAlign_Liande.cpp:8729–8740 读三计数。
- LH 的实现与调用者：BaseRoughLineSearchTool.cpp、DlgBaseLineTool.cpp:133 等（他分片）。

## 复刻要点

1. **类型号 401 / 102 与 Model.xml 键名、层级、读写顺序原样保留**（模板目录兼容）；数值 `%f`；角度单位：训练/搜索 AngleLow/High 为度，仿射框 XRotation/Skew 与卡尺 SearchRotation 为弧度；格子键 `GrayRect_<行><列>`、`Para_<行><列>`，100 格全写。
2. 组合模式只用第 1 个粗定位结果；位姿公式 T = P − R(θ)O、X' = R(θ)X + T；卡尺相对格 [0][0] 复制：S' = R(θ)S + C'ᵢⱼ − R(θ'ᵢⱼ)C₀₀（无粗定位时不旋转 S）。复刻时要原样保留这一公式（含格子自带旋转时的"不刚性"行为），否则已有模板的卡尺落点会变。
3. 每格判定顺序：直方图 → （四线全中：交点 → 外接框面积 → 灰度）/（四线未全中：灰度）。灰度先比产品范围再比料盘范围；闭区间；面积是**轴对齐外接框** 宽×高。
4. 计数归类：面积异常记**空位**；搭边只来自"灰度既不在产品也不在料盘范围"；直方图失败不计数；四线失败但灰度在产品范围记**正常**。
5. `bFindRect`：空位与正常都为 TRUE，搭边/面积异常/直方图失败为 FALSE；`m_vACFSearchRect` 列优先、每格一项。
6. 交点失败使整次搜索返回 false 且不 push 结果（PLC 侧表现为检测失败）。
7. 清晰度过滤：r = s/s_train，仅在计算成功且 r < 阈值时丢弃；组合模式丢弃第 1 个结果即返回 false、错误号 0。
8. 区域定位分数：混淆阈值 = AcceptScore，接收阈值 = 0.9 × AcceptScore；几何缩放 dup=5、旋转 dup=360°。
9. 双边缘：第二极性 = 第一极性取反，DontCare 不变；局外点算法固定 eRansacRobust。
10. 辅助点 = 首末参与拟合点的中点（401）；102 另有起点/终点。
11. 运行时 FALP 用三计数驱动 PLC 回复（搭边报警、无料换盘、数量不一致、双吸头最后两片换盘），见 §13。

## 疑点与缺陷

1. **显示数组越界**：`ShowSearchResultLine` 用 `m_GuiSearchLineSeg[nLineIndex] + nRoughIndex + size()`（GR:8590–8591），而数组只有 `[4][MAXRESNUM=50]`（GRh:541）；10×10 格网每条线要 100 个 → 写穿到下一行乃至数组外，内存破坏。>50 格必现。拟合点数组 `[4][4096]`（GRh:542）在 格数×卡尺数 > 4096 时同样越界。
2. **EnableRect 兼容兜底无效**：键缺失时先置 true，紧接着又被 `_ttoi(GetElemData())` 覆盖（GR:598–603），旧模板会变成 false → 走 *_NoRect 路径（不跑四线）。
3. **m_dMaxArea 缺省 255**（GRh:244）而 m_bAreaRange 缺省 TRUE：任何真实产品外接框面积（px²）都远大于 255 → 默认配置下所有找到矩形的格都被判"面积异常"并计入空位。
4. **构造函数未初始化** `m_pGuiTrainResultDisplay / m_hTrainResultDispWnd`（GR:1375–1389 未列），`UpdateTrainGuiDisplay` 却判断它（GR:2318）；拷贝构造在类型不符时直接 return，所有成员未初始化（GR:1617–1620）。
5. 面积异常错误文本是 "Edging(Area)"（搭边），计数却加到 m_nEmptyProductNum（GR:4182–4192）——文本与计数矛盾。
6. `m_bMeanRange`、`m_bStdRange`/`MinStd`/`MaxStd`、`m_bTrayMeanRange` 存盘但搜索中不起作用；TrainResult 的线段端点训练后从不使用。
7. 组合模式忽略 SearchNum>1，只处理第 1 个粗定位结果（k<1）。
8. 组合模式成功返回时 m_nResultErrNumber 可能停在 -27/-31 等"非致命"值，上层若按错误号判断会误报。
9. `GetResultErrInfo` 英文分支 -29、-30 缺 break（-30 会继续拼上 "Find line1 failed"），中文 -29 落到 -30（GR:8803–8807、8879–8883）；中文 -32 文本错写"找线21失败"（GR:8892）。
10. `SetGuiByCam` 用 `||`：只要一个维度变化 <10 px 就不缩放（GR:8156），应为 `&&`；并对 double 用 `abs`。
11. GrayAreaToolSearch 直方图失败未 `continue`，同一格画两次框（GR:3637–3676）；其面积判定用的是 ROI 自身尺寸，恒定无意义。
12. 格网均分步距沿图像 X/Y 轴，不随格子旋转（GR:7917–7921）；格子带旋转时卡尺复制公式也不刚性（§5.3）。
13. FindLineUseMidPoint：没有任何 used 点时返回 (0,0) 且 true；`used.at(i)` 若比 points 短会抛异常（GR:8618–8634）。
14. `BaseToolSearch` 的"矩形失败"分支先设 nFailedType=-11 又立刻覆盖为 -10（GR:4242、4267），BasePatternToolSearch 同分支不设——nFailedType 最终无用，属死逻辑。
15. 死代码：`ShowSearchResultLineRect`（GR:8718–8749，无调用）、注释掉的旧 Show* 函数（GR:8472–8499、8524–8550）、*_NoRect 内大段注释的找线代码（GR:5704–5872、6221–6501、6823–7103）。
16. LH：`m_GuiFindLine[BASE_LINE_TOOL_NUM]` 注释"两个找线工具"而常量为 1（LH:452）；检索全部 Bin/配置目录未发现 ToolType 401/102 的真实模板，现场使用面以 Liande FALP 为主。
