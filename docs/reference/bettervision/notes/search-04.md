# search-04 基础角圆组合定位工具实现（CBaseRoughCornerCircleSearchTool）+ 基础角定位工具头文件（CBaseRoughCornerSearchTool）

分片范围（全部逐行读完）：
- `VisionASM10/BaseRoughCornerCircleSearchTool.cpp` 1–7079（UTF-8 BOM）——工具类型 `eBaseRoughCornerCircleSearchTool = 302`（BaseSearchTool.h:89）的全部实现。
- `VisionASM10/BaseRoughCornerSearchTool.h` 1–596（UTF-8 BOM）——工具类型 `eBaseRoughCornerSearchTool = 103`（BaseSearchTool.h:76）的参数结构体与类声明；其 .cpp 在 search-05。

关键常量（BaseSearchTool.h:45-51）：`MAXRESNUM=50`（粗定位最多结果数），`BASE_CORNER_LINE_TOOL_NUM=2`，`BASE_CIRCLE_TOOL_NUM=1`，`BASE_GRAY_INSPECT_MAX_ROW/COL=10`，`MaxAuxiliarySearchResultNum=4`（BaseSearchTool.h:193，辅助点数组长度）。

## 覆盖清单

### A. BaseRoughCornerCircleSearchTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CBaseRoughCornerCircleSearchTrainDataParam::SaveModelToFile | 16–127 | 训练 Data 参数写 XML（粗定位/几何/2 条找线/1 个找圆） |
| CBaseRoughCornerCircleSearchTrainDataParam::LoadModelFromFile | 129–374 | 按同序读回；`LineParaSame` 读到也强制置 0 |
| CBaseRoughCornerCircleSearchTrainGuiParam::SaveModelToFile | 376–593 | 训练 GUI 几何（区域矩形/仿射矩形/搜索框/参考点/卡尺/圆弧/掩膜）写 XML |
| CBaseRoughCornerCircleSearchTrainGuiParam::LoadModelFromFile | 595–1049 | 读回训练 GUI 几何 |
| CBaseRoughCornerCircleSearchSearchDataParam::SaveModelToFile | 1051–1099 | 搜索参数写 XML（夹角判定字段已注释不存） |
| CBaseRoughCornerCircleSearchSearchDataParam::LoadModelFromFile | 1101–1238 | 读回搜索参数 |
| CBaseRoughCornerCircleSearchSearchGuiParam::SaveModelToFile | 1240–1274 | 仅存拟合点可见/线显示模式/圆拟合点可见 |
| CBaseRoughCornerCircleSearchSearchGuiParam::LoadModelFromFile | 1276–1331 | 读回 |
| CBaseRoughCornerCircleSearchTrainResult::SaveModelToFile | 1333–1387 | 训练结果（参考点、清晰度、两条线端点、圆心半径）写 XML |
| CBaseRoughCornerCircleSearchTrainResult::LoadModelFromFile | 1389–1505 | 读回训练结果 |
| CBaseRoughCornerCircleSearchTool::CBaseRoughCornerCircleSearchTool() | 1507–1771 | 默认构造：GUI 默认几何、标签、从 sv 工具取缺省参数 |
| CBaseRoughCornerCircleSearchTool::CBaseRoughCornerCircleSearchTool(&) | 1773–1978 | 拷贝构造：重建 GUI，复制参数/图像/训练标志与已训练的 Quick 或 Pattern 模型 |
| CBaseRoughCornerCircleSearchTool::operator= | 1980–2191 | 赋值，逻辑同拷贝构造，先 ClearAllGui/ClearResult |
| CBaseRoughCornerCircleSearchTool::~CBaseRoughCornerCircleSearchTool | 2193–2198 | 清 GUI、清结果 |
| CBaseRoughCornerCircleSearchTool::GetSearchToolType | 2201–2204 | 返回 302 |
| CBaseRoughCornerCircleSearchTool::SetDisplay | 2207–2229 | 绑定主显示控件并刷新 |
| CBaseRoughCornerCircleSearchTool::SetTrainResultDisplay | 2232–2245 | 绑定训练结果小窗 |
| CBaseRoughCornerCircleSearchTool::GetDisplay | 2249–2252 | 取主显示 |
| CBaseRoughCornerCircleSearchTool::GetTrainResultDisplay | 2255–2258 | 取训练结果显示 |
| CBaseRoughCornerCircleSearchTool::SetGuiKeyText | 2261–2276 | 改 GUI 键前缀（空或相同返回 false） |
| CBaseRoughCornerCircleSearchTool::GetGuiKeyText | 2279–2284 | 取键前缀 |
| CBaseRoughCornerCircleSearchTool::ShowTrainGui | 2287–2294 | 训练 GUI 显隐 |
| CBaseRoughCornerCircleSearchTool::ShowTrainResultGui | 2297–2300 | 空实现，恒 false |
| CBaseRoughCornerCircleSearchTool::ShowSearchResultGui | 2303–2310 | 搜索结果 GUI 显隐 |
| CBaseRoughCornerCircleSearchTool::UpdateTrainGuiDisplay | 2313–2490 | 按页签索引决定显示哪类训练控件并挂入容器 |
| CBaseRoughCornerCircleSearchTool::UpdateSearchResultGuiDisplay | 2492–2656 | 结果图元显隐并挂入静态容器 |
| CBaseRoughCornerCircleSearchTool::UpdateGuiDisplay | 2658–2667 | 训练+结果+掩膜三者刷新 |
| CBaseRoughCornerCircleSearchTool::SetTrainDataParam | 2670–2685 | 类型校验后拷入 tmp |
| CBaseRoughCornerCircleSearchTool::GetTrainDataParam | 2688–2703 | 拷出 tmp |
| CBaseRoughCornerCircleSearchTool::SetTrainGuiParam | 2706–2723 | 拷入 tmp 并推到 GUI |
| CBaseRoughCornerCircleSearchTool::GetTrainGuiParam | 2726–2743 | 先从 GUI 回读再拷出 |
| CBaseRoughCornerCircleSearchTool::SetTrainImage | 2746–2751 | 设训练图 |
| CBaseRoughCornerCircleSearchTool::GetTrainImage | 2754–2759 | 取训练图 |
| CBaseRoughCornerCircleSearchTool::SetMaskImage | 2762–2768 | 设掩膜并推到掩膜编辑控件 |
| CBaseRoughCornerCircleSearchTool::GetMaskImage | 2771–2781 | `m_bDlgGUIMask==false` 时从 GUI 取掩膜 |
| CBaseRoughCornerCircleSearchTool::QuickToolTrain | 2783–2909 | 几何（QuickSearch）粗定位训练 + 清晰度 + 参考点 |
| CBaseRoughCornerCircleSearchTool::PatternToolTrain | 2911–3051 | 区域（PatternSearchRot）粗定位训练 + 清晰度 + 参考点 |
| CBaseRoughCornerCircleSearchTool::BaseToolTrain | 3053–3069 | “无粗定位”：直接把两个粗定位训练标志置真 |
| CBaseRoughCornerCircleSearchTool::LineToolTrain | 3071–3188 | 两条找线在训练图上试找并求交点 |
| CBaseRoughCornerCircleSearchTool::CircleToolTrain | 3190–3298 | 找圆在训练图上试找 |
| CBaseRoughCornerCircleSearchTool::Train | 3301–3359 | 按页签索引分派训练 |
| CBaseRoughCornerCircleSearchTool::GetTrainResultImage | 3362–3403 | 取训练模板图（Quick/Pattern/整图） |
| CBaseRoughCornerCircleSearchTool::GetTrainResult | 3406–3421 | 拷出训练结果 |
| CBaseRoughCornerCircleSearchTool::SetTrainResult | 3423–3438 | 拷入训练结果 |
| CBaseRoughCornerCircleSearchTool::IsTrained | 3441–3470 | 按页签返回对应训练标志 |
| CBaseRoughCornerCircleSearchTool::SetTrainState | 3472–3501 | 按页签设训练标志 |
| CBaseRoughCornerCircleSearchTool::SetSearchDataParam | 3504–3519 | 拷入搜索参数 |
| CBaseRoughCornerCircleSearchTool::GetSearchDataParam | 3522–3537 | 拷出搜索参数 |
| CBaseRoughCornerCircleSearchTool::SetSearchGuiParam | 3540–3557 | 拷入并推 GUI |
| CBaseRoughCornerCircleSearchTool::GetSearchGuiParam | 3560–3577 | 回读并拷出 |
| CBaseRoughCornerCircleSearchTool::QuickToolSearch | 3579–3715 | 仅几何粗定位试搜（只画图，不产出结果） |
| CBaseRoughCornerCircleSearchTool::PatternToolSearch | 3717–3829 | 仅区域粗定位试搜（只画图） |
| CBaseRoughCornerCircleSearchTool::BaseToolSearch | 3831–3846 | “无粗定位”试搜：只检训练标志 |
| CBaseRoughCornerCircleSearchTool::CornerToolSearch | 3848–3969 | 仅找线+交点试搜（训练位置，不跟随） |
| CBaseRoughCornerCircleSearchTool::CircleToolSearch | 3971–4073 | 仅找圆试搜（训练位置，不跟随） |
| （注释掉）CBaseRoughCornerCircleSearchTool::LineToolInspectSearch | 4075–4221 | 整段注释：找线+夹角检测的旧版 |
| CBaseRoughCornerCircleSearchTool::BaseQuickToolSearch | 4223–4614 | **生产主流程①**：几何粗定位→跟随→找线→交点→找圆→结果 |
| CBaseRoughCornerCircleSearchTool::BasePatternToolSearch | 4616–4976 | **生产主流程②**：区域粗定位→同上 |
| CBaseRoughCornerCircleSearchTool::BaseCornerCircleToolSearch | 4978–5259 | **生产主流程③**：无粗定位，训练位置直接找线找圆 |
| CBaseRoughCornerCircleSearchTool::Search | 5262–5334 | 搜索入口，按页签与粗定位索引分派 |
| CBaseRoughCornerCircleSearchTool::GetResultNum | 5337–5340 | 结果个数 |
| CBaseRoughCornerCircleSearchTool::GetResult | 5343–5353 | 取第 n 个结果（越界 false） |
| CBaseRoughCornerCircleSearchTool::LoadModelTrainPatternImage | 5356–5515 | 只读 XML + Model.bmp 裁出模板缩略图 |
| CBaseRoughCornerCircleSearchTool::LoadModelFromFile | 5518–5768 | 加载模板目录（xml/bmp/mask/ptq|pts） |
| CBaseRoughCornerCircleSearchTool::SaveModelToFile | 5770–5920 | 保存模板目录 |
| CBaseRoughCornerCircleSearchTool::UpdateTrainGuiData | 5922–6019 | GUI ⇄ tmp 训练 GUI 参数双向同步 |
| CBaseRoughCornerCircleSearchTool::UpdateSearchGuiData | 6021–6088 | 结果图元着色（取数方向为空实现） |
| CBaseRoughCornerCircleSearchTool::UpdateDisplayEditMask | 6091–6112 | 掩膜编辑控件与 tmp 掩膜同步 |
| CBaseRoughCornerCircleSearchTool::ClearGraphicsArray | 6115–6125 | 只 clear 指针数组（对象是成员数组，不 delete） |
| CBaseRoughCornerCircleSearchTool::ClearAllGui | 6128–6134 | 清训练+结果 GUI |
| CBaseRoughCornerCircleSearchTool::ClearResult | 6137–6163 | 清结果 GUI、结果数组与所有图元指针数组 |
| CBaseRoughCornerCircleSearchTool::SetGuiByCam | 6165–6221 | 相机分辨率变化时按比例缩放 GUI 几何 |
| CBaseRoughCornerCircleSearchTool::ClearTrainGui | 6223–6259 | 从交互容器移除训练图元 |
| CBaseRoughCornerCircleSearchTool::ClearResultGui | 6261–6343 | 从静态容器移除结果图元 |
| CBaseRoughCornerCircleSearchTool::GetPatternImage | 6346–6393 | 训练图上裁出模板区域 |
| CBaseRoughCornerCircleSearchTool::RestoreTrainParam | 6396–6403 | tmp ← 已提交训练参数，置 m_bDlgGUIMask |
| CBaseRoughCornerCircleSearchTool::RestoreSearchParam | 6406–6412 | tmp ← 已提交搜索参数 |
| CBaseRoughCornerCircleSearchTool::SetLanguage | 6413–6481 | 切中英文标签（仅 0/1） |
| CBaseRoughCornerCircleSearchTool::ShowSearchResultRect | 6483–6500 | 添加粗定位结果仿射框图元 |
| CBaseRoughCornerCircleSearchTool::ShowSearchResultCross | 6502–6535 | 添加粗定位参考点十字 |
| CBaseRoughCornerCircleSearchTool::ShowSearchResultLineCross | 6537–6560 | 添加两线交点十字（带坐标标签） |
| CBaseRoughCornerCircleSearchTool::ShowSearchResultLineAuxiCross | 6562–6583 | 添加找线辅助点十字 |
| CBaseRoughCornerCircleSearchTool::ShowSearchResultLine | 6585–6609 | 添加结果直线 |
| CBaseRoughCornerCircleSearchTool::ShowSearchResultLineSeg | 6611–6635 | 添加结果线段 |
| CBaseRoughCornerCircleSearchTool::FindLineUseMidPoint | 6637–6682 | 辅助点 = 首个与末个参与拟合点的中点 |
| CBaseRoughCornerCircleSearchTool::ShowFindLineFitPoint | 6684–6720 | 画找线拟合点（OK 黄 / NG 红） |
| （注释掉）CBaseRoughCornerCircleSearchTool::LineCornerInspect | 6722–6822 | 整段注释：两线夹角判定/强制修正（见工作原理 §11） |
| CBaseRoughCornerCircleSearchTool::ShowSearchResultCircle | 6824–6855 | 添加结果圆（strInfo=="NG" 时红色线宽 2） |
| CBaseRoughCornerCircleSearchTool::ShowSearchResultCircleCenter | 6857–6883 | 添加圆心十字（带坐标标签） |
| CBaseRoughCornerCircleSearchTool::ShowFindCircleFitPoint | 6885–6921 | 画找圆拟合点 |
| CBaseRoughCornerCircleSearchTool::GetResultErrInfo | 6923–7076 | 错误码 → 中/英文说明 |

### B. BaseRoughCornerSearchTool.h（声明；实现见 search-05）

| 类::函数 / 结构 | 起止行 | 一句话作用 |
|---|---|---|
| 宏 `BASE_CORNER_LINE_TOOL_NUM`（已注释） | 17 | 实际定义移到 BaseSearchTool.h:46（=2） |
| struct tagBaseRoughCornerSearchTrainDataParam（CBaseRoughCornerSearchTrainDataParam） | 20–101 | 训练 Data：粗定位+几何+2 条找线+找线灰度管控 |
| tagBaseRoughCornerSearchTrainDataParam::tagBaseRoughCornerSearchTrainDataParam | 56–91 | 缺省值 |
| tagBaseRoughCornerSearchTrainDataParam::GetSearchToolType | 93–96 | 返回 103 |
| tagBaseRoughCornerSearchTrainDataParam::SaveModelToFile / LoadModelFromFile | 98–99 | 声明 |
| struct tagBaseRoughCornerSearchTrainGuiParam（CBaseRoughCornerSearchTrainGuiParam） | 104–179 | 训练 GUI：矩形/卡尺/掩膜 + 10×10 灰度检测仿射框 |
| tagBaseRoughCornerSearchTrainGuiParam::tagBaseRoughCornerSearchTrainGuiParam | 134–169 | 缺省值 |
| tagBaseRoughCornerSearchTrainGuiParam::GetSearchToolType | 171–174 | 返回 103 |
| tagBaseRoughCornerSearchTrainGuiParam::SaveModelToFile / LoadModelFromFile | 176–177 | 声明 |
| struct tagBaseRoughCornerSearchSearchDataParam（CBaseRoughCornerSearchSearchDataParam） | 182–294 | 搜索 Data：粗定位、排序、夹角判定、返回角来源、灰度检测、滤波 |
| tagBaseRoughCornerSearchSearchDataParam::tagBaseRoughCornerSearchSearchDataParam | 230–284 | 缺省值 |
| tagBaseRoughCornerSearchSearchDataParam::GetSearchToolType | 286–289 | 返回 103 |
| tagBaseRoughCornerSearchSearchDataParam::SaveModelToFile / LoadModelFromFile | 291–292 | 声明 |
| struct tagBaseRoughCornerSearchSearchGuiParam（CBaseRoughCornerSearchSearchGuiParam） | 297–336 | 搜索 GUI 显示开关、拟合点颜色 |
| tagBaseRoughCornerSearchSearchGuiParam::tagBaseRoughCornerSearchSearchGuiParam | 310–326 | 缺省值 |
| tagBaseRoughCornerSearchSearchGuiParam::GetSearchToolType | 328–331 | 返回 103 |
| tagBaseRoughCornerSearchSearchGuiParam::SaveModelToFile / LoadModelFromFile | 333–334 | 声明 |
| struct tagBaseRoughCornerSearchTrainResult（CBaseRoughCornerSearchTrainResult） | 339–375 | 训练结果：参考点、两线端点、清晰度 |
| tagBaseRoughCornerSearchTrainResult::tagBaseRoughCornerSearchTrainResult | 351–365 | 缺省值（清晰度 1.0） |
| tagBaseRoughCornerSearchTrainResult::GetSearchToolType | 367–370 | 返回 103 |
| tagBaseRoughCornerSearchTrainResult::SaveModelToFile / LoadModelFromFile | 372–373 | 声明 |
| class CBaseRoughCornerSearchTool（构造/拷贝/赋值/析构） | 379–385 | 声明 |
| CBaseRoughCornerSearchTool 公有虚接口（GetSearchToolType…GetResultErrInfo） | 390–442 | 与 CBaseSearchTool 同构的显示/训练/搜索/存取/语言接口；Search 有 `(img)` 与 `(img, ImageOutput)` 两个重载（430–431） |
| CBaseRoughCornerSearchTool::UpdateTrainGuiData / UpdateSearchGuiData / ClearGraphicsArray / UpdateTrainGuiDisplay / UpdateSearchResultGuiDisplay / ClearTrainGui / ClearResultGui / UpdateDisplayEditMask | 446–453 | 私有 GUI 维护声明 |
| CBaseRoughCornerSearchTool::QuickToolTrain / PatternToolTrain / BaseToolTrain / LineToolTrain / GrayInspectTrain | 455–459 | 分项训练声明（比角圆版多灰度检测训练） |
| CBaseRoughCornerSearchTool::BaseQuickToolSearch / BasePatternToolSearch / BaseLineToolSearch | 461–463 | 生产主流程声明（带 ImageOutput 缺省参） |
| CBaseRoughCornerSearchTool::QuickToolSearch / PatternToolSearch / BaseToolSearch / LineToolSearch / LineToolInspectSearch | 465–469 | 分项试搜声明 |
| CBaseRoughCornerSearchTool::GrayInspectToolSearch | 471 | 灰度检测试搜 |
| CBaseRoughCornerSearchTool::BaseQuickToolSearch_WithGrayInspectTool / BasePatternToolSearch_WithGrayInspectTool / BaseLineToolSearch_WithGrayInspectTool | 473–475 | 带灰度检测的主流程声明 |
| CBaseRoughCornerSearchTool::ShowSearchResultRect / ShowSearchResultCross / ShowSearchResultLineCross / ShowSearchResultLine / ShowSearchResultLineSeg / ShowSearchResultLineAuxiCross / ShowFindLineFitPoint | 478–496 | 结果图元声明 |
| CBaseRoughCornerSearchTool::FindLineUseMidPoint | 499 | 辅助点计算声明 |
| CBaseRoughCornerSearchTool::LineCornerInspect | 501 | 两线夹角判定声明 |
| CBaseRoughCornerSearchTool::ShowSearchResultGrayRect | 504 | 灰度矩形结果图元 |
| CBaseRoughCornerSearchTool::ExecuteImgPreprocessFilter | 506 | 20250529 预处理滤波入口 |
| CBaseRoughCornerSearchTool::ExcuteMaxFilter / ExcuteMinFilter / ExcuteMaxMinSubFilter | 508–512 | 带 ROI 的最大/最小/差值（max−min）滤波 |
| 私有成员（sv 工具、GUI 对象、tmp/已提交参数、结果数组、图元数组） | 515–593 | 数据成员；结果图元为固定数组 MAXRESNUM / 4096 |

## 工作原理

### 1. 工具组成与两个“索引”

角圆组合工具 = **粗定位（三选一）→ 两条找线 → 交点（主点）→ 一个找圆**。两个索引决定行为：

- `m_tmpTrainDataParam.m_nBaseRoughSearchToolIndex`（持久化键 `BaseRoughSearchToolIndex`）：粗定位类型。0 = 几何定位 `scQuickSearchTool`（模板 `Model.ptq`）；1 = 区域定位 `scPatternSearchRot`（模板 `Model.pts`）；2 = 无粗定位（找线/找圆用训练时的绝对位置）。
- `m_nBaseSearchToolIndex`（基类成员，BaseSearchTool.h:265，缺省 -1，BaseSearchTool.cpp:25）：调试对话框当前页签。0 = 粗定位页，1 = 找线页，2 = 找圆页，3 = 组合检测页（DlgBaseRoughCornerCircleSearchTool.cpp:420/505/538/571；DlgBaseCornerCircleInspectTool.cpp:234）。**生产运行与对话框“搜索/保存/取消”时都被复位为 -1**（DlgSearch.cpp:1123/1285/3370），即生产只走组合主流程。

### 2. Search 分派状态机（5262–5334）

入口先 `ClearResult()`、`m_nResultErrNumber=0`。

| m_nBaseSearchToolIndex | 粗定位索引 0 | 1 | 2 |
|---|---|---|---|
| -1（生产） | BaseQuickToolSearch | BasePatternToolSearch | BaseCornerCircleToolSearch |
| 0（粗定位页） | QuickToolSearch | PatternToolSearch | BaseToolSearch |
| 1（找线页） | CornerToolSearch（与粗定位无关） | 同左 | 同左 |
| 2（找圆页） | CircleToolSearch | 同左 | 同左 |
| 3（组合页） | BaseCornerCircleToolSearch（**不论粗定位类型**） | 同左 | 同左 |

其余返回 false。注意：分项试搜（索引 0/1/2）只画图元，**不往 `m_SearchResultArray` 写结果**（3674–3709、3880–3963、4003–4066），`GetResultNum()` 为 0。

Train 分派（3301–3359）：-1 → 直接 false（生产不训练）；0 → 按粗定位索引 Quick/Pattern/BaseToolTrain；1 → LineToolTrain；2 → CircleToolTrain；3 → true（无操作）。IsTrained（3441–3470）：0 → Quick‖Pattern；1 → Line；2 → Circle；其他 false。

### 3. 训练流程

公共：先 `UpdateTrainGuiData(true)` 从 GUI 取几何；彩色图（`PixelSize()!=1`）经 `GetProcessImage` 转 8 位灰度（按 `m_nImageChannel`：0 灰度、1 R、2 G、3 B，BaseSearchTool.cpp:167-206），掩膜图同样处理。成功后把 tmp 参数/图像提交为正式值（m_TrainDataParam 等）。

**QuickToolTrain（2783–2909）**
1. `SetGranularity(m_dGrau)`、`SetNoiseThre(m_lNoiseThre)`、`SetLengthThre(m_lLengthThre)`，任一失败 err=-1。
2. 掩膜启用时从掩膜编辑控件取掩膜；`Train(img[,mask], m_QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)`。失败先刷 GUI（修旧轮廓残留）再 err=-1。
3. 清晰度：`scImageSharpness::Execute(img, 训练仿射框.BoundingBox(), s)`，成功存 `m_dSharpness=s`，失败存 1。
4. `GetModelOrigin` → 训练结果 `m_dModelX/Y`。置 `m_bQuickTrainOK`。

**PatternToolTrain（2911–3051）**：`SetDofRotateCycle(m_nCycleNumber)` → `SetAccuracy` → `SetCoarsestScale`；角度：`|AngleLow−AngleHigh|<DBL_EPSILON` 时 `SetDofNominalRotate(AngleLow°)`，否则 `SetDofZoneRotate(Low°, High°, 360°)`（**区域定位的角度范围在训练时设定，搜索时不再设**）；`Train(img[,mask], ModelPoint, &PatternTrainRect)`；清晰度在 PatternTrainRect 上算；`GetPatternOrigin` → ModelX/Y。所有失败 err=-11。

**BaseToolTrain（3053–3069）**：不做任何算法，`m_bQuickTrainOK = m_bPatternTrainOK = true` 并提交参数（无粗定位模式的“训练”）。

**LineToolTrain（3071–3188）**：对 i=0,1 配置 `scFindLine`（见 §6），在训练图上 `Execute(img, seg, rms)`；失败 err=-31−i。再 `sfInterSectLineLine(seg0.GetLine(), seg1.GetLine(), bInterSect, pts)`，要求返回真、bInterSect 真且 pts 非空，否则 err=-35。训练结果存两条拟合线段端点 P1/P2（**搜索时并不使用**，搜索用的是 GUI 卡尺区域）。

**CircleToolTrain（3190–3298）**：配置 `scFindCircle`（§6）在训练图上找圆；失败 err=-31−i（应为 -41，见缺陷）。训练结果存圆心、半径。

### 4. 生产主流程（BaseQuickToolSearch 4223–4614；BasePatternToolSearch 4616–4976）

**前置检查**：Quick 版要求 `m_bQuickTrainOK`(否则 -2)、`m_bLineTrainOK`(-36)、`m_bCircleTrainOK`(-46)；Pattern 版 -12/-36/-46。

**粗定位参数（Quick）**：`SetNumToFind(m_nSearchNum)`、`SetAcceptThreshold(m_dAcceptScore)`、`SetDofZoneRotate(AngleLow°, AngleHigh°, 360°)`（搜索参数里的 ±5° 缺省）、`SetDofNominalSize(1.0)`、`SetDofZoneSize(SizeLow, SizeHigh, 5)`；任一失败 -1。**（Pattern）**：仅 `SetAcceptNum(m_nSearchNum)`、`SetAcceptScore(m_dAcceptScore)`，失败 -11。
随后 `Execute(灰度图, m_TrainGuiParam.m_SearchRect)`；失败或结果数 ≤0 → -1 / -11。可选 `SortByCoordXY(gap, method, orderX, orderY)`（m_bCoordSortEnable）。

**逐候选循环** `for i < min(结果数, MAXRESNUM=50)`：
1. 清晰度过滤（可选）：在候选 `m_MatchRect` 上算清晰度 s，相对值 `r = s / m_TrainResult.m_dSharpness`；`r < m_dSharpThre`（缺省 0.5）则 `continue` 跳过该候选。清晰度计算失败则不过滤。
2. 刚体跟随变换（4357–4364 / 4729–4736）：设候选位置 **P**（`GetPosition()`，即训练参考点在当前图中的位置）、旋转 θ（弧度，`scRadian(GetRotate())`）、模板原点 **M**（`GetModelOrigin`/`GetPatternOrigin`，训练图坐标）。

   $$R(\theta)=\begin{pmatrix}\cos\theta&-\sin\theta\\ \sin\theta&\cos\theta\end{pmatrix},\quad \mathbf T=\mathbf P-R(\theta)\mathbf M,\quad \mathbf X'=R(\theta)\mathbf X+\mathbf T$$

   找线起点/终点、圆心都按此映射（4390–4393、4485–4488）；圆弧起始角 `ArcStart' = θ + ArcStart`（4493），半径、弧跨度、卡尺投影/搜索长度不变；找线卡尺搜索方向 `m_LineCaliperSearchRotation` 不变（GUI 缺省 90°，按语义是相对线方向）。**缩放（SizeLow/High）即便搜出 ≠1 也不参与变换**。
3. 两条找线（§6 配置）`Execute`；任一失败**立即 return false**，err=-31−j。成功后画直线/线段；辅助点 `FindLineUseMidPoint`（失败也 -31−j）；画拟合点。
4. 交点 `sfInterSectLineLine(line0, line1)`：返回假或结果为空 → -35，return false（**不检查 bIntersect**）。取 `crossPointArray[0]`。
5. 找圆（j=0）：同样配置并 `Execute`；失败 Quick 版 -41−j，Pattern 版 -31−j（缺陷）。
6. 组装 `CSearchResult` 并 push（§5）。

循环结束若结果数组为空（例如全部被清晰度过滤）→ return false，**此时 m_nResultErrNumber 仍为 0**。成功后提交 m_SearchDataParam/m_SearchGuiParam。

**失败语义（候补）**：没有“换下一候选重试”——任一候选的找线/交点/找圆失败即整次搜索失败，之前已 push 的结果虽仍在数组里，但调用方拿到 false。

**BaseCornerCircleToolSearch（4978–5259）**：要求 Quick 与 Pattern 两个标志都真（由 BaseToolTrain 或 LoadModelFromFile 置）否则 -21，再要 Line(-36)/Circle(-46)。不做粗定位，找线/找圆用训练 GUI 的**绝对**位置（圆的跟随代码被注释，5131–5140）；结果 `m_dAngle=0.0`、`m_dScore=1.0`，只产 1 个结果。预处理失败 err=-36；找圆失败 err=-31−j（缺陷）。

### 5. 结果字段（CSearchResult）

| 字段 | Quick 版 | Pattern 版 | 无粗定位版 |
|---|---|---|---|
| m_dPosX/Y（主点） | 两线交点 | 两线交点 | 两线交点 |
| m_dAngle（度） | `scDegree(粗定位 GetRotate())` | 同左 | 0.0 |
| m_dScore | 粗定位得分 | 粗定位得分 | 1.0 |
| m_vdAuxiliaryPosX/Y[0] | 线 0 辅助点 | 同 | 同 |
| m_vdAuxiliaryPosX/Y[1] | 线 1 辅助点 | 同 | 同 |
| m_vdAuxiliaryPosX/Y[2] | **圆心**（4557–4558） | 不写（保持 0） | 不写 |
| m_vTrainSearchRect | 粗定位匹配区域 | 同 | 无 |
| m_vLineSearchResult / m_vLineSegSearchResult | 按 `m_nLineSearchShowMode[k]`：0 → 直线数组，1 → 线段数组，其他 → 都不放；值都是 P1/P2 | 同 | 同 |
| m_vCircleSearchResult | 圆心+半径 | 同 | 同 |

辅助点算法（6637–6682）：取 `GetFitData` 点列与 `GetUsed` 标志，S = 第一个 used 点，E = 最后一个 used 点，辅助点 = (S+E)/2；点列为空返回 false。**角度只来自粗定位，不来自两线方向**（与基础角工具可选线角不同，见 §10）。

### 6. 卡尺/拟合配置（训练与搜索相同）

找线 j（4381–4417）：`SetCaliperNum(n)` → `SetCaliperMasked(vbMask)` → `SetCaliperParams(n, 搜索方向, 搜索长度, 投影长度)` → `SetStartXYEndXY(...)` → `SetOutLineNum(m_nLineOutPointNum, eRansacRobust)`（局外点数，RANSAC 稳健拟合）→ `SetFitPointIndex(m_nLineFitPointIndex)` → `EnableCaliperSortByScore(m_bLineSortByScore)` → `SetCaliperProperty`。
双边缘：`m_bLineEnableDualEdge` 为真时第二极性取第一极性的反向（DarkToLight↔LightToDark，DontCare 仍 DontCare），调用 4 参数版 `SetCaliperProperty(对比度, 极性1, 极性2, 滤波半宽)`；否则 3 参数版。
找圆同理（4477–4516），`SetCaliperParams(n, 内/外向 CaliperSearchDirection, 搜索长度, 投影长度)`、`SetCenterRadiusAngleStartAngleSpan(...)`、`SetOutLineNum(m_nCircleOutPointNum)`（无拟合方法参数）。

参数缺省：找线 局外点 10、对比度 10.0（构造时被 `GetCaliperProperty` 取库缺省覆盖，1694–1697）、滤波半宽 1、极性 DontCare、按分数排序 true、拟合点序号 0；找圆 局外点 10、对比度 10、半宽 1、DontCare、排序 true。GUI 缺省（构造 1559–1585）：找线 i 起点 (200+50i, 300+50i)、终点 (200+50i, 150+50i)、卡尺 20、方向 90°、搜索长 50、投影长 5；找圆 圆心 (350,240)、半径 100、起始 0、跨度 2π、卡尺 20、内向、搜索长 50、投影长 20。

### 7. 训练/搜索参数缺省（构造 1649–1688）

训练：掩膜关、粗定位索引 0、颗粒度/噪声/长度阈值取 QuickSearch 库缺省（结构体缺省 2.0/10/20）、精度与最粗层取 PatternSearch 库缺省（结构体缺省 AccuracyFine/CoarseScale1）、角度 ±10°、周期 1。搜索：个数 1、清晰度关/阈值 0.5、角度 ±5°、缩放 1~1、接收分 0.8、排序关/仅 X/升序/间隔 64。GUI：几何框中心 (350,240) 100×100、区域框同、搜索框中心 (350,240) 652×380、参考点 (350,240)。

### 8. 持久化（模板目录）

文件：`Model.xml`、`Model.bmp`（训练图）、`Mask.bmp`（掩膜启用且有效时）、粗定位 0 → `Model.ptq`，1 → `Model.pts`，2 → 无（5856–5916）。保存时目录不存在则 `CreateDirectory`（单级）。
XML 树：`Config / ToolType(=302) / CamParam{CamHeight, CamWidth} / TrainDataParam / TrainGuiParam / SearchDataParam / SearchGuiParam / TrainResult`。浮点 `%f`（6 位小数）、布尔与枚举 `%d`、角度存弧度。

- TrainDataParam 顺序：ImageChannel, BaseRoughSearchToolIndex, CoarseScale, Accuracy, AngleLow, AngleHigh, CycleNumber, Grau, NoiseThre, LengthThre, MaskEnable, LineParaSame(恒写 0), `LineTrainData_i{LineContrastThre, LineFilterHalfWidth, LineOutPointNum, edgePropertyLine, LineSortByScore, LineEnableDualEdge, LineFitPointIndex}`, CircleParaSame, `CircleTrainData_i{CircleContrastThre, CircleFilterHalfWidth, CircleOutLineNum, edgePropertyCircle, CircleSortByScore, CircleEnableDualEdge}`（16–127）。
- TrainGuiParam：`PatternTrainRect{OriginX,OriginY,SizeX,SizeY}`、`QuickTrainAffineRect{CenterX,CenterY,XLength,YLength,XRotation,Skew}`、`SearchRect{...}`、`ModelPoint{CenterX,CenterY,ModelPointVisible}`、`LineTrainGUI_i{LineCaliperNum, LineStartX/Y, LineEndX/Y, LineCaliperProjectLen, LineCaliperSearchLen, LineCaliperSearchRotation, LineCaliperVisible, LineEnableMask, MaskParam{MaskDataNum, MaskData%d…, EnableMaskDataNum, EnableMaskData%d…}}`、`CircleTrainGUI_i{CircleCenter{CenterX,CenterY}, CircleRadius, CircleArcStart, CircleArcSpan, CircleCaliperNum, CircleCaliperProjectLen, CircleCaliperSearchLen, CircleCaliperInwardMode, CircleCaliperVisible, CircleCaliperMask, MaskParam{…}}`（376–593）。
- SearchDataParam：SearchNum, EnableSharpScore, SharpThre, AcceptScore, AngleLow, AngleHigh, SizeLow, SizeHigh, CoordSortEnable, CoordSortMethod, CoordSortOrderX, CoordSortOrderY, CoordSortGap（1051–1099）。
- SearchGuiParam：`LineSearchGui_i{LineShowFitPoint, LineSearchShowMode}`、`CircleSearchGui_i{CircleShowFitPoint}`。
- TrainResult：ModelX, ModelY, Sharpness, `LineTrainResult_i{LineStartX,LineStartY,LineEndX,LineEndY}`, `CircleTrainResult_i{CircleCenterX,CircleCenterY,CircleRadius}`。

加载（5518–5768）：任何键缺失即整体失败（含 `CamParam`，老模板无此节点会加载失败）；读顺序与写顺序一致（vcXMLConfigurator 的 FindElem 为向后查找风格，复刻时保持顺序）。加载成功后**四个训练标志全部置真**（5758–5761），与粗定位类型无关。`LoadModelTrainPatternImage`（5356–5515）只解析 TrainData/TrainGui 与 Model.bmp：索引 0 裁 `QuickTrainAffineRect.BoundingBox()`，1 裁 `PatternTrainRect.BoundingBox()`，2 返回整图。

### 9. GUI 机制（复刻界面时参考）

- 训练控件可见性（2313–2420）：页签 -1/0 → 按粗定位索引显示几何仿射框或区域矩形 + 参考点 + 搜索框 + 掩膜编辑；1 → 两条找线；2 → 找圆；3 → 都不显示。找线 DOF = Start|End|Marker|Position|Mirror（启用掩膜再加 Mask）；找圆 DOF = StartAngle|Start|EndAngle|End|Bend|Marker|Position|Mirror（+Mask）。
- 容器键：`<key>_PatternTrainRect/_QuickTrainRect/_ModelPoint/_SearchRect`、`_EditMask`（无前缀）、`<key>_FindLineTool%d`、`<key>_FindCircleTool%d`、`<key>_QuickTrainFeature`（大图特征）、`<key>_FeatureChain`（小窗特征）。键前缀为构造时生成的 GUID（1646）。
- 结果图元来自成员固定数组（`m_GuiSearchResultRect[MAXRESNUM]` 等，拟合点每条线 4096 个），按已有个数下标取下一个，`ClearGraphicsArray` 只清指针表。参考点十字只在页签 0 时显示坐标标签（6519–6532）；交点与圆心十字始终显示 `"%d:(X:%.1f;Y:%.1f)"`。拟合点颜色：参与拟合 RGB(255,255,0)，未参与 RGB(255,0,0)，45° 小十字 13×13。
- 掩膜同步：`m_bDlgGUIMask` 为真时把 tmp 掩膜推到编辑控件并清标志，否则从控件拉回（6091–6112）。
- `SetGuiByCam(w,h)`（6165–6221）：若 |w−CamW|<10 **或** |h−CamH|<10 直接返回；否则所有 GUI 几何按 x×w/CamW、y×h/CamH 缩放，长度量（卡尺投影/搜索长、圆半径、参考点十字的两维）都按宽度比例缩放，然后更新 CamW/CamH。

### 10. BaseRoughCornerSearchTool.h 结构要点（基础角定位工具，103）

与角圆版共有：粗定位三选一、两条找线、相同的 Quick/Pattern/掩膜/卡尺字段及缺省（20–101、104–179）。差异：
- 训练 Data 每条线多了**灰度管控**（20240422 SJ，48–53）：`m_bEnableJudgeGrayForward`（缺省 FALSE）、`m_nJudgeGrayForwardLow/High`（0/255）、`m_nRangeStartForward`（2）、`m_nRangeLengthForward`（5 像素跨度）；在 search-05 中以 `EnableJudgeGrayForward(...)` 传给 scFindLine（BaseRoughCornerSearchTool.cpp:3020）。
- 训练 GUI 多 `m_GrayTrainAffineRect[10][10]`（132），缺省中心 (500+10·col, 500+10·row)、300×200、旋转/斜切 0（158–168）；`m_bLineVisible`。
- 搜索 Data（182–294）多：夹角判定 `m_bCornerAngle`/`m_dCornerAngle`（计算值）/`m_dCornerAngleReal`（期望值）/`m_dCornerAngleRange`/`m_nLineAngleMode`；**返回角来源** `m_nCornerSearchAngle`：0 = 粗定位角，1 = 线 0 角 `SignedNormMod180`，2 = 线 1 角 `NormMod180`（BaseRoughCornerSearchTool.cpp:4376–4395）；灰度检测（20250409 wm）`m_bEnableGray`、`m_bGrayParaSame`(TRUE)、`m_nLogicIndex`（0 与 / 1 或，cpp:4066）、每格 均值/标准差 的 范围启用/反转/最小/最大/当前值（缺省 0~255）与结果/错误类型字符串；滤波（20250529 wm）`m_bEnableFilter`、`m_nIndexImageFilterMode`、`m_nFilterHalfWidth`(1)，对应声明的最大值/最小值/差值滤波（508–512）。
- 搜索 GUI：`m_bLineCrossVisible`、每线显示模式（0 直线 / 1 线段）与拟合点显隐，拟合点颜色同角圆版。
- 类成员多 `m_FindLineToolAffineRect[2]` 与 `m_GuiFindLine_Filter[2]`（用于取找线工具外接矩形做 ROI 滤波，519/563）、`m_bGrayTrainOK`、灰度结果图元 `m_GuiSearchResultGrayRect[50×10×10]`（593）。

### 11. 两线夹角判定（从本文件注释代码 6722–6822 还原，生效实现在 search-05）

1. `sfAngleLine2Line(line0, line1, In)` 得有符号夹角 In；`m_dCornerAngle = round3(Degree(In).NormMod180())`（经 `%.3f` 字符串再 atof）。
2. 模式 0：若 `|Real − Degree(In).NormMod180()| ≥ Range` → 失败（err -38，“两条线夹角超限”）。
3. 模式 1/2（强制修正）：Δ = Real° − In（In ≥ 0）或 −Real° − In（In < 0）。模式 1：把线 0 绕其辅助点旋转 −Δ；模式 2：把线 1 绕其辅助点旋转 +Δ（旋转公式 x' = cosα(x−cx) − sinα(y−cy) + cx，y' = sinα(x−cx) + cosα(y−cy) + cy）。随后交点用修正后的线求。

### 12. 错误码（GetResultErrInfo 6923–7076，格式 `"Err:%d"` + 说明）

-1 几何定位失败；-2 几何训练未成功；-11 区域定位失败；-12 区域训练未成功；-21 粗定位训练未成功；-31/-32/-33/-34 找线 1~4 失败；-35 求交点失败；-36 找线训练未成功；-38 两线夹角超限（本工具不会产生）；-41~-44 找圆 1~4 失败；-46 找圆训练未成功；其他码只追加空格。语言 0 英文、1 中文。

本分片**不涉及 PLC 指令、寄存器或拾取吸头分配**：输出只经 `GetResult(CSearchResult)` 交给上层对位流程（vsBaseVisionAlign / DlgSearch）。`CSearchResult` 中的取料爪字段 `m_vdHandPickPosX/Y`（BaseSearchTool.h:231–232）本工具不填写。

## 接口与调用关系

本范围调用：
- sv 算法库：`scQuickSearchTool`（SetGranularity/SetNoiseThre/SetLengthThre/Train/GetModelOrigin/SetNumToFind/SetAcceptThreshold/SetDofZoneRotate/SetDofNominalSize/SetDofZoneSize/Execute/GetResultNum/GetResult/SortByCoordXY/GetTrainFeatures/GetTrainFeaturesFullImage/GetTrainModelImage/GetTrainRectRegion/Load|SaveTrainModelFromBinaryFile）；`scPatternSearchRot`（SetDofRotateCycle/SetAccuracy/SetCoarsestScale/SetDofNominalRotate/SetDofZoneRotate/Train/GetPatternOrigin/SetAcceptNum/SetAcceptScore/Execute/SortByCoordXY/GetPatternImage/…）；`scFindLine`、`scFindCircle`（SetCaliperNum/SetCaliperMasked/SetCaliperParams/SetOutLineNum/SetFitPointIndex/EnableCaliperSortByScore/SetCaliperProperty/Execute/GetFitData/GetUsed）；`scImageSharpness::Execute`；`sfInterSectLineLine`；`scDIB`（Init/GetImage/Write）；`vcXMLConfigurator`。
- 基类 `CBaseSearchTool::GetProcessImage`（BaseSearchTool.cpp:167）、`CreateGUID`、`GetResultErrNumber`。

调用本范围：
- 创建：`vsBaseVisionAlign.cpp:41315`（按类型 new）、`vsBaseVisionAlign.cpp:41443`（拷贝构造复制工具）、`DlgSearch.cpp:2397/3074`。
- 页签索引设置：`DlgBaseRoughCornerCircleSearchTool.cpp:420/505/538/571/780/846/957/1019/1091/1209`、`DlgBaseCornerCircleInspectTool.cpp:234/289/341`（=3）；复位 -1：`DlgSearch.cpp:1123/1285/3370/3522/3714`。
- 类型分支：`DlgBaseCircleTool.cpp`、`DlgBaseCornerTool.cpp`、`DlgBasePatternTool.cpp`、`DlgBaseQuickTool.cpp`、`DlgSearchToolModelLibrary.cpp:2339`、`VisionAlignGui.cpp:725/1100/1512/1718`、`SysPlatformInfo.h:521`（启用开关键 `BaseRoughCornerCircleSearchToolEnabled`）。
- 基础角定位工具（103）的实现与调用见 search-05 及 `DlgBaseRoughCornerSearchTool.cpp`、`DlgSearch.cpp:3397/3587`。

## 复刻要点

1. **生产分派**：只按粗定位类型走三条主流程之一（§2 表 -1 行）；页签 0/1/2/3 只用于调试对话框。
2. **跟随变换**严格按 T = P − R(θ)M、X' = R(θ)X + T，θ 取粗定位旋转（弧度），图像坐标系 x 右 y 下、R 为标准形式；圆弧起始角加 θ；**不施加缩放**；卡尺长度、方向（相对线）、半径不变。
3. **主点 = 两条拟合直线（无限长）的交点**；角度 = 粗定位角（度），得分 = 粗定位分；无粗定位模式角 0、分 1。辅助点 0/1 = 各线首末“参与拟合”点中点；仅几何粗定位版把圆心写进辅助点 2（若要与现场模板行为一致，需保留此差异，或确认现场只用哪种粗定位）。
4. **候补/失败**：清晰度不足的候选跳过；其余任一步失败立刻整体失败，不尝试下一候选；全部被过滤时返回失败但错误码为 0。
5. 清晰度判据：r = 当前清晰度/训练清晰度 < SharpThre 即淘汰；训练清晰度失败时按 1。
6. 粗定位参数映射：Quick 的角度范围来自**搜索**参数（±5° 缺省，第三参 360°），缩放范围 `SetDofZoneSize(lo, hi, 5)`；Pattern 的角度范围来自**训练**参数（±10° 缺省，相等时设名义角），搜索只设个数与接收分。
7. 双边缘极性规则（反向配对）、RANSAC 局外点数、拟合点序号、按分数排序都要原样传给自研找线/找圆。
8. 模板目录与 XML 键名、顺序、`%f` 格式、弧度存角度、`LineParaSame` 恒 0、加载后训练标志全真等需兼容（若要能直接读 BetterVision 现场模板）。
9. 结果中直线/线段的分装取决于 `LineSearchShowMode`（0/1/其他），上层若按此取线需保持。

## 疑点与缺陷

1. **越界写（严重）**：BaseQuickToolSearch 4490、BasePatternToolSearch 4858 用 `m_FindCircleTool[i]`（i 为粗定位候选序号）设置圆心，而数组长度 `BASE_CIRCLE_TOOL_NUM=1`。候选 ≥2 时越界写相邻成员，且 `m_FindCircleTool[0]` 沿用上一候选的圆位置。默认 `m_nSearchNum=1` 时不触发。复刻应使用 j。
2. 找圆失败错误码错：CircleToolTrain 3274、BasePatternToolSearch 4899、BaseCornerCircleToolSearch 5183 报 `-31−j`（“找线 1 失败”），仅 BaseQuickToolSearch 4531 与 CircleToolSearch 4055 正确报 -41−j。
3. 辅助点 2（圆心）只在 Quick 版写入，Pattern 版与无粗定位版缺失，三条主流程结果不一致。
4. `m_pGuiTrainResultDisplay` / `m_hTrainResultDispWnd` 在构造、拷贝构造中均未初始化，`UpdateTrainGuiDisplay`（2471）、`ClearTrainGui`（6253）在未调用 `SetTrainResultDisplay` 前读取野指针。拷贝构造类型不符时直接 return（1776–1779），所有成员未初始化。
5. `UpdateSearchResultGuiDisplay` 2548–2562：结果圆用 `m_bCircleCenterVisible`、圆心十字用 `m_bCircleVisible`，两个开关接反。
6. 找线拟合点与找圆拟合点 tip 键同为 `"%s_FitPoint%d_%d"`（6699、6900），线 0 与圆 0 键冲突，静态容器中会互相覆盖/误删。`_EditMask` 键无 GUID 前缀，多工具共用显示时冲突。
7. 搜索流程只检查 `sfInterSectLineLine` 返回值与点数，不检查 bIntersect（训练时检查），平行线行为依赖库返回。
8. 无粗定位版要求 Quick 与 Pattern 两个标志都真；IsTrained 在页签 -1/3 恒 false；Train 在 -1 恒 false。
9. `SetGuiByCam` 早退条件用 `||`（宽或高任一变化 <10 像素即不缩放），疑为 `&&` 之误；`abs()` 作用于 double，若解析到 int 版会截断。
10. 搜索结果的缩放倍率被忽略：Quick 允许缩放搜索，但卡尺/圆半径不随缩放变化。
11. `FindLineUseMidPoint`：点列非空但无任何 used 点时 S、E 为缺省构造值，返回 (0,0) 且报成功。
12. 训练结果中的拟合线端点、圆心半径只存不用（搜索用 GUI 卡尺区域）。
13. 注释与实现不符：Load/Save 注释写 `ModelImage.bmp`/`Pattern.ptq`/`MaskImage.bmp`（5521–5525、5773–5777），实际文件名为 `Model.bmp`/`Model.ptq|pts`/`Mask.bmp`；SearchDataParam 注释“`*0.9`=接收阈值”在代码中无对应处理。
14. `SetLanguage` 中文分支重复设两次圆标签（6454–6464），default 分支漏圆标签（不可达）。
15. 魔数：`SetDofZoneRotate` 第三参 360°、`SetDofZoneSize` 第三参 5、结果十字 40×40、拟合点十字 13×13、拟合点数组 4096。
16. 分项试搜（索引 0/1/2）不产出结果，结果数恒 0；QuickToolSearch/PatternToolSearch 用 `m_tmpTrainDataParam` 做通道转换但用已提交的 `m_TrainGuiParam.m_SearchRect`，tmp 与已提交参数混用。
