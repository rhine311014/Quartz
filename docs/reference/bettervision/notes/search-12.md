# search-12 粗定位+精定位拾取工具 CBaseRoughSpeciPickSearchTool（第 1/2 段：参数持久化、训练、粗定位→四线精定位、角点模式、双吸头分配）

> 范围：`VisionASM10/BaseRoughSpeciPickSearchTool.cpp` 第 1–10958 行（UTF-8 BOM，按 ≤800 行分段逐行读完；10943 起的 `ShowSearchResultCross` 只覆盖到 10958，尾段属 search-13）。
> 为读懂本段另查了：头文件 `BaseRoughSpeciPickSearchTool.h`（1–662 全读）、`BaseSearchTool.h:45-47,193-250`（`MAXRESNUM=50`、`BASE_RECT_LINE_TOOL_NUM=4`、`CSearchResult`）、`BaseSearchTool.cpp:167-205`（`GetProcessImage`）、`Include/svDef.h:143-164,271-287`（枚举值）、本文件 11150–11304（错误码文本、`PosInSearchHandRect`）、下游 `vsXYDVisionAlign_Liande.cpp:7814,8025,8102-8140`、对话框 `DlgBaseRoughSpeciPickSearchTool.cpp:435/518/549/580`、`DlgSearch.cpp:1123`。这些仅作上下文。
> 工具类型 `eBaseRoughSpeciPickSearchTool = 106`（BaseSearchTool.h:80，界面名「拾取专用工具」）。本文件**不直接碰 PLC 寄存器**；它的输出被联得（LianDe）FALP 多拾取流程按 `m_nResultPickIndex` 消费（见“接口与调用关系”）。

## 覆盖清单

### 头文件结构体（上下文，非本分片行号范围）

| 定义 | 起止行（.h） | 作用 |
|---|---|---|
| struct `CBaseRoughSpeciPickSearchTrainDataParam` | 8–104 | 训练 Data：粗定位工具索引（0 几何/1 区域/2 无）、掩模、区域定位金字塔/精度/角度/周期、几何颗粒度/噪声/长度阈值；4 条找线卡尺属性；整套带 `1` 后缀的“检查工具 1”参数 |
| struct `CBaseRoughSpeciPickSearchTrainGuiParam` | 107–210 | 训练 GUI：区域训练矩形、几何训练仿射矩形、搜索矩形、参考点、4 条找线几何、检查工具 1 的同套矩形、第二参考点 Aux0、吸头 1/2 搜索矩形、屏蔽矩形、双头拾取/启用矩形开关 |
| struct `CBaseRoughSpeciPickSearchSearchDataParam` | 213–313 | 搜索 Data：个数/清晰度/接收分数/角度/缩放/坐标排序、角点输出模式、夹角判定（未用）、检查工具 1 的同套参数 |
| struct `CBaseRoughSpeciPickSearchSearchGuiParam` | 316–363 | 结果显示开关、找线显示模式（0 直线/1 线段）、拟合点颜色 |
| struct `CBaseRoughSpeciPickSearchTrainResult` | 366–419 | ModelX/Y、Sharpness、4 条训练线段端点、ModelX1/Y1、Sharpness1、SecondModelX/Y |
| class `CBaseRoughSpeciPickSearchTool` | 423–659 | 成员：`scPatternSearchRot`×2、`scQuickSearchTool`×2、`scFindLine[4]`、大量 GUI 对象、`m_SearchResultArray` |

### 本分片全部函数定义（1–10958）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CBaseRoughSpeciPickSearchTrainDataParam::SaveModelToFile | 15–127 | 写训练 Data XML 键（不写 `m_bDlgGUIMask`） |
| CBaseRoughSpeciPickSearchTrainDataParam::LoadModelFromFile | 129–380 | 按序读，缺任一键返回 FALSE |
| CBaseRoughSpeciPickSearchTrainGuiParam::SaveModelToFile | 382–652 | 写各矩形、参考点、`LineTrainGUI_i`（含卡尺掩模）、*1 矩形、双头拾取相关矩形、第二参考点 |
| CBaseRoughSpeciPickSearchTrainGuiParam::LoadModelFromFile | 654–1241 | 对应读取；屏蔽矩形两组是可选键，其余必需 |
| CBaseRoughSpeciPickSearchSearchDataParam::SaveModelToFile | 1243–1336 | 写搜索 Data 键（不写 `m_dCornerAngle`） |
| CBaseRoughSpeciPickSearchSearchDataParam::LoadModelFromFile | 1338–1593 | 全部必需 |
| CBaseRoughSpeciPickSearchSearchGuiParam::SaveModelToFile | 1595–1615 | 只写 4 组 `LineSearchGui_i{LineShowFitPoint,LineSearchShowMode}` |
| CBaseRoughSpeciPickSearchSearchGuiParam::LoadModelFromFile | 1617–1653 | 对应读取 |
| CBaseRoughSpeciPickSearchTrainResult::SaveModelToFile | 1655–1707 | 写 ModelX/Y、SecondModelX/Y、Sharpness、4 条训练线、ModelX1/Y1、Sharpness1 |
| CBaseRoughSpeciPickSearchTrainResult::LoadModelFromFile | 1709–1827 | 对应读取，全部必需；读序（Sharpness 先于 SecondModel）与写序不同，依赖 `FindElem` 按名查子元素、与顺序无关（其他分片据实样推断的语义） |
| CBaseRoughSpeciPickSearchTool::CBaseRoughSpeciPickSearchTool | 1829–2157 | 默认构造：GUI 缺省几何/颜色/标签，tmp 参数缺省，tmp→live |
| CBaseRoughSpeciPickSearchTool::CBaseRoughSpeciPickSearchTool(copy) | 2159–2449 | 拷贝构造：重建 GUI，复制参数/图像/训练标志，按索引复制已训练模板 |
| CBaseRoughSpeciPickSearchTool::operator= | 2451–2745 | 赋值：先清 GUI/结果，其余同拷贝构造 |
| CBaseRoughSpeciPickSearchTool::~CBaseRoughSpeciPickSearchTool | 2747–2752 | ClearAllGui + ClearResult |
| CBaseRoughSpeciPickSearchTool::GetSearchToolType | 2755–2758 | 返回 106 |
| CBaseRoughSpeciPickSearchTool::SetDisplay | 2761–2783 | 绑定主显示控件并刷新训练/结果 GUI |
| CBaseRoughSpeciPickSearchTool::GetDisplay | 2786–2789 | 返回主显示控件 |
| CBaseRoughSpeciPickSearchTool::SetTrainResultDisplay | 2792–2805 | 绑定右侧训练结果小图（粗定位工具） |
| CBaseRoughSpeciPickSearchTool::GetTrainResultDisplay | 2808–2811 | 取之 |
| CBaseRoughSpeciPickSearchTool::SetTrainResultDisplay1 | 2814–2827 | 绑定检查工具 1 的训练结果小图 |
| CBaseRoughSpeciPickSearchTool::GetTrainResultDisplay1 | 2830–2833 | 取之 |
| CBaseRoughSpeciPickSearchTool::SetGuiKeyText | 2836–2851 | 改 GUI 关键字前缀（空或相同返回 false） |
| CBaseRoughSpeciPickSearchTool::GetGuiKeyText | 2854–2859 | 取前缀 |
| CBaseRoughSpeciPickSearchTool::ShowTrainGui | 2862–2869 | 显示/隐藏训练 GUI |
| CBaseRoughSpeciPickSearchTool::ShowTrainResultGui | 2872–2875 | 空实现，恒返回 false |
| CBaseRoughSpeciPickSearchTool::ShowSearchResultGui | 2878–2885 | 显示/隐藏结果 GUI |
| CBaseRoughSpeciPickSearchTool::UpdateTrainGuiDisplay | 2888–3147 | 按页签索引决定哪些训练图形可见并加入容器 |
| CBaseRoughSpeciPickSearchTool::UpdateSearchResultGuiDisplay | 3149–3306 | 结果图形可见性 + 加入静态容器 |
| CBaseRoughSpeciPickSearchTool::UpdateGuiDisplay | 3308–3319 | 训练 GUI + 结果 GUI + 两个掩模编辑框 |
| CBaseRoughSpeciPickSearchTool::SetTrainDataParam | 3322–3337 | 类型校验后写 tmp 训练 Data |
| CBaseRoughSpeciPickSearchTool::GetTrainDataParam | 3340–3355 | 读 tmp 训练 Data |
| CBaseRoughSpeciPickSearchTool::SetTrainGuiParam | 3358–3375 | 写 tmp 训练 GUI 并推到控件 |
| CBaseRoughSpeciPickSearchTool::GetTrainGuiParam | 3378–3395 | 先从控件回收再读出 |
| CBaseRoughSpeciPickSearchTool::SetTrainImage | 3398–3403 | 设 tmp 训练图 |
| CBaseRoughSpeciPickSearchTool::GetTrainImage | 3406–3411 | 取 tmp 训练图 |
| CBaseRoughSpeciPickSearchTool::SetMaskImage | 3414–3420 | 设掩模并推到掩模编辑框 |
| CBaseRoughSpeciPickSearchTool::GetMaskImage | 3423–3433 | `!m_bDlgGUIMask` 时从编辑框取 |
| CBaseRoughSpeciPickSearchTool::SetMaskImage1 | 3436–3442 | 检查工具 1 掩模 |
| CBaseRoughSpeciPickSearchTool::GetMaskImage1 | 3445–3455 | 同上 |
| CBaseRoughSpeciPickSearchTool::QuickToolTrain | 3457–3586 | 几何（Quick）粗定位训练 + 清晰度 + 参考点/第二参考点 |
| CBaseRoughSpeciPickSearchTool::PatternToolTrain | 3588–3732 | 区域（Pattern）粗定位训练 |
| CBaseRoughSpeciPickSearchTool::QuickToolTrain1 | 3734–3864 | 检查工具 1 的几何训练 |
| CBaseRoughSpeciPickSearchTool::PatternToolTrain1 | 3866–4009 | 检查工具 1 的区域训练 |
| CBaseRoughSpeciPickSearchTool::BaseToolTrain | 4011–4027 | 索引 2「无粗定位」：不训练，直接置两个 OK 标志 |
| CBaseRoughSpeciPickSearchTool::LineToolTrain | 4029–4146 | 4 条找线在训练图上试找一遍并记录线段 |
| CBaseRoughSpeciPickSearchTool::Train | 4149–4215 | 按页签索引分派训练 |
| CBaseRoughSpeciPickSearchTool::GetTrainResultImage | 4218–4259 | 取粗定位模板图 |
| CBaseRoughSpeciPickSearchTool::GetTrainResultImage1 | 4262–4295 | 取检查工具 1 模板图 |
| CBaseRoughSpeciPickSearchTool::GetTrainResult | 4298–4313 | 读 tmp 训练结果 |
| CBaseRoughSpeciPickSearchTool::SetTrainResult | 4315–4330 | 写 tmp 训练结果 |
| CBaseRoughSpeciPickSearchTool::IsTrained | 4333–4363 | 按页签返回对应 OK 标志 |
| CBaseRoughSpeciPickSearchTool::SetTrainState | 4365–4395 | 按页签强置 OK 标志 |
| CBaseRoughSpeciPickSearchTool::SetSearchDataParam | 4398–4413 | 写 tmp 搜索 Data |
| CBaseRoughSpeciPickSearchTool::GetSearchDataParam | 4416–4431 | 读 tmp 搜索 Data |
| CBaseRoughSpeciPickSearchTool::SetSearchGuiParam | 4434–4451 | 写 tmp 搜索 GUI 并刷控件颜色 |
| CBaseRoughSpeciPickSearchTool::GetSearchGuiParam | 4454–4471 | 读 tmp 搜索 GUI |
| CBaseRoughSpeciPickSearchTool::QuickToolSearch | 4473–4610 | 页签 0 预览：几何粗定位，只画图不产出结果 |
| CBaseRoughSpeciPickSearchTool::PatternToolSearch | 4612–4725 | 页签 0 预览：区域粗定位，只画图 |
| CBaseRoughSpeciPickSearchTool::QuickToolSearch1 | 4727–4865 | 检查工具 1 几何预览（死代码，路由已注释） |
| CBaseRoughSpeciPickSearchTool::PatternToolSearch1 | 4867–4979 | 检查工具 1 区域预览（死代码） |
| CBaseRoughSpeciPickSearchTool::BaseToolSearch | 4981–4996 | 只检查两个 OK 标志（死代码） |
| CBaseRoughSpeciPickSearchTool::LineToolSearch | 4998–5605 | 页签 1 预览：4 条线在训练位置找线并画图 |
| CBaseRoughSpeciPickSearchTool::LineToolInspectSearch | 5607–6214 | 页签 2 预览：找线 + 四交点 + 按角点模式画点 |
| CBaseRoughSpeciPickSearchTool::BaseQuickToolSearch | 6216–7261 | **运行主流程（几何）**：粗定位→随动 4 线→交点→角点模式→双吸头分配→结果 |
| CBaseRoughSpeciPickSearchTool::BasePatternToolSearch | 7263–8313 | **运行主流程（区域）**：同上，内层变量遮蔽差异 |
| CBaseRoughSpeciPickSearchTool::BaseLineToolSearch | 8315–9110 | 无粗定位的固定位置四线 + 检查工具 1（死代码，路由已注释） |
| CBaseRoughSpeciPickSearchTool::ExeRoughToolCheck | 9112–9136 | 按 `m_nBaseRoughSearchToolIndex1` 分派检查（仅死代码调用） |
| CBaseRoughSpeciPickSearchTool::ExeRoughQuickToolCheck | 9138–9293 | 在随动区域内用几何工具 1 复核 |
| CBaseRoughSpeciPickSearchTool::ExeRoughPatternToolCheck | 9295–9433 | 在随动区域内用区域工具 1 复核 |
| CBaseRoughSpeciPickSearchTool::Search | 9436–9539 | 搜索总路由 |
| CBaseRoughSpeciPickSearchTool::GetResultNum | 9542–9545 | 结果个数 |
| （已注释）GetResultNum_ForLianDeFalp | 9548–9551 | 旧的双拾取结果计数，已注释 |
| CBaseRoughSpeciPickSearchTool::GetResult | 9554–9564 | 越界返回 false，否则拷贝第 n 个 |
| CBaseRoughSpeciPickSearchTool::LoadModelTrainPatternImage | 9567–9726 | 只读 Model.xml+Model.bmp 截出模板小图（模板库用） |
| CBaseRoughSpeciPickSearchTool::LoadModelFromFile | 9729–10037 | 读整套模板目录 |
| CBaseRoughSpeciPickSearchTool::SaveModelToFile | 10039–10230 | 写整套模板目录 |
| CBaseRoughSpeciPickSearchTool::UpdateTrainGuiData | 10232–10356 | 控件↔tmp 训练 GUI 参数双向同步 |
| CBaseRoughSpeciPickSearchTool::UpdateSearchGuiData | 10358–10434 | 只做“参数→控件”的颜色线宽 |
| CBaseRoughSpeciPickSearchTool::UpdateDisplayEditMask | 10437–10456 | 掩模编辑框尺寸与图像同步 |
| CBaseRoughSpeciPickSearchTool::UpdateDisplayEditMask1 | 10458–10477 | 同上（工具 1） |
| CBaseRoughSpeciPickSearchTool::ClearGraphicsArray | 10480–10490 | 只 clear 指针数组（图形是成员数组，不 delete） |
| CBaseRoughSpeciPickSearchTool::ClearAllGui | 10493–10500 | 清训练 + 结果 GUI |
| CBaseRoughSpeciPickSearchTool::ClearResult | 10503–10527 | 清结果 GUI、结果数组与全部图形指针数组 |
| CBaseRoughSpeciPickSearchTool::SetGuiByCam | 10529–10600 | 相机分辨率变化时按比例缩放全部训练 GUI |
| CBaseRoughSpeciPickSearchTool::ClearTrainGui | 10602–10655 | 从交互容器移除训练图形 |
| CBaseRoughSpeciPickSearchTool::ClearResultGui | 10657–10735 | 从静态容器移除结果图形 |
| CBaseRoughSpeciPickSearchTool::GetPatternImage | 10738–10785 | 从 tmp 训练图截出模板区域 |
| CBaseRoughSpeciPickSearchTool::RestoreTrainParam | 10788–10796 | live→tmp，复位 `m_bDlgGUIMask(1)=true` |
| CBaseRoughSpeciPickSearchTool::RestoreSearchParam | 10799–10805 | live→tmp |
| CBaseRoughSpeciPickSearchTool::SetLanguage | 10806–10893 | 切换中英文标签（只接受 0/1） |
| CBaseRoughSpeciPickSearchTool::ShowSearchResultRect | 10895–10912 | 画粗定位匹配仿射矩形（成员数组 `m_GuiSearchResultRect[50]`） |
| CBaseRoughSpeciPickSearchTool::ShowSearchResultRect1 | 10914–10941 | 画检查工具矩形，失败时黄色 |
| CBaseRoughSpeciPickSearchTool::ShowSearchResultCross | 10943–10979（本段到 10958） | 画参考点十字，页签 0 时标签显示 `n:(X:%.1f;Y:%.1f)` |

## 工作原理

### 1. 工具组成与“页签索引”状态机

工具内含三套子工具：粗定位（`m_QuickSearchTool` 几何 / `m_PatternSearchTool` 区域，二选一，由 `m_nBaseRoughSearchToolIndex` 0/1 决定，2=不用）、4 把找线卡尺 `m_FindLineTool[4]`、检查工具 1（`m_QuickSearchTool1` / `m_PatternSearchTool1`，由 `m_nBaseRoughSearchToolIndex1` 选）。

基类成员 `m_nBaseSearchToolIndex` 表示当前对话框页签（`DlgBaseRoughSpeciPickSearchTool.cpp:435/518/549/580` 分别设 0/1/2/3；`DlgSearch.cpp:1123` 等运行时设 −1）。它同时决定 Train / Search / IsTrained / GUI 可见性：

| 索引 | Train（4149–4215） | Search（9436–9539） | IsTrained（4333–4363） | 训练 GUI（2896–2968） |
|---|---|---|---|---|
| −1 运行 | 无操作 → false | 见下“运行路由” | false | 粗定位 + 检查工具 1 的框 |
| 0 粗定位页 | idx0 Quick / idx1 Pattern / idx2 BaseToolTrain | `QuickToolSearch` / `PatternToolSearch`（仅预览） | quickOK ‖ patternOK | 粗定位框、吸头框、屏蔽框、第二参考点 |
| 1 找线页 | `LineToolTrain` | `LineToolSearch`（预览） | lineOK | 4 把找线（且需 `m_bEnableRect`） |
| 2 检测页 | 直接 true | `LineToolInspectSearch`（预览） | false | 无 |
| 3 检查工具页 | idx1 0 Quick1 / 1 Pattern1 | 路由已注释（9511–9527）→ false | quickOK1 ‖ patternOK1 | 检查工具 1 框 |

**运行路由（索引 −1，9443–9478）**：先清结果、错误码置 0（9438–9439）。
1. 若 `m_tmpTrainGuiParam.m_bEnableRect`（缺省 true）：idx0 → `BaseQuickToolSearch`，idx1 → `BasePatternToolSearch`，**直接返回其结果**（失败不回退）。
2. 否则若 `m_bAux0ModelPointVisible`：idx0/1 → `BaseQuickToolSearch_NoRect` / `BasePatternToolSearch_NoRect`（search-13 覆盖）。
3. 其余（含 idx=2）→ false。`BaseLineToolSearch` 路由被注释（9471–9474），因此它、`ExeRoughToolCheck*`、`QuickToolSearch1`、`PatternToolSearch1`、`BaseToolSearch` 在运行时都是死代码；`m_bRoughCheckTool1` 只影响模板文件的读写（9963、10197）与拷贝。

### 2. 训练

**图像预处理**：凡 `PixelSize()!=1` 的彩色图，先建 8 位灰度缓冲再 `GetProcessImage(&m_tmpTrainDataParam, src, dst)`（如 3491–3506）；`m_nImageChannel` 0=灰度、1=R、2=G、3=B（BaseSearchTool.cpp:181-201）。训练时掩模图也走同一转换。搜索时 `GetProcessImage` 失败会给出本工具对应的“失败”错误码。

**QuickToolTrain（3457–3586，错误码 −1）**：
1. `UpdateTrainGuiData(true)` 回收控件；依次 `SetGranularity(m_dGrau)`、`SetNoiseThre(m_lNoiseThre)`、`SetLengthThre(m_lLengthThre)`，任一失败 −1。
2. 启用掩模时从掩模编辑框取掩模（3485–3488）。
3. `scQuickSearchTool::Train(img[, mask], m_QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)`；失败先刷 GUI（修复旧轮廓残留），−1。
4. 清晰度：`scImageSharpness::Execute(img, affineRect.BoundingBox(), s)`，成功则 `m_dSharpness=s`，失败置 1（3543–3564）。
5. `ModelX/Y = GetModelOrigin()`；`SecondModelX/Y = m_Aux0ModelPoint`（训练图绝对像素坐标，3567–3575）。
6. 置 `m_bQuickTrainOK`，tmp→live（图、掩模、训练 Data/GUI、训练结果）。

**PatternToolTrain（3588–3732，错误码 −11）**：`SetDofRotateCycle(m_nCycleNumber)`、`SetAccuracy`、`SetCoarsestScale`；角度在**训练时**定：若 |AngleLow−AngleHigh| < DBL_EPSILON → `SetDofNominalRotate(AngleLow°)`，否则 `SetDofZoneRotate(Low°, High°, 360°)`（3618–3630）。`Train(img[, mask], ModelPoint, &PatternTrainRect)`；清晰度在 `PatternTrainRect` 上算；`ModelX/Y = GetPatternOrigin()`；第二参考点同上。

**QuickToolTrain1 / PatternToolTrain1（3734–4009）**：完全同构，用 `*1` 参数、`m_GuiEditMask1`、写 `m_dSharpness1`、`ModelX1/Y1`，不写第二参考点；错误码仍为 −1 / −11（不是 −41/−51）。

**BaseToolTrain（4011–4027）**：索引 2「无粗定位」，不调用任何算法，直接把 `m_bQuickTrainOK` 与 `m_bPatternTrainOK` 置 true 并提交。

**LineToolTrain（4029–4146）**：对 i=0..3：
- `SetCaliperNum(n)`、`SetCaliperMasked(vbMask)`、`SetCaliperParams(n, 搜索方向, 搜索长度, 投影长度)`、`SetStartXYEndXY(起点, 终点)`、`SetOutLineNum(局外点数, eRansacRobust)`、`SetFitPointIndex`、`EnableCaliperSortByScore`。
- 双边缘：第二极性取第一极性的反向（DarkToLight↔LightToDark，DontCare 仍 DontCare），调用 4 参 `SetCaliperProperty(对比度, 极性1, 极性2, 滤波半宽)`；否则 3 参版本（4082–4098）。
- `Execute(img, seg, rms)`，失败 `m_nResultErrNumber = −31−i` 立即返回。
- 成功后 `TrainResult.m_dLineStart/End[i] = seg.P1/P2`（4130–4136）。这些训练线段**搜索时不使用**（搜索用的是 GUI 画的线位置）。

### 3. 运行主流程 BaseQuickToolSearch（6216–7261）

**前置**：`!m_bQuickTrainOK` → −2；`!m_bLineTrainOK` → −36（找线页必须训练过；`LoadModelFromFile` 会无条件置 true）。

**粗定位参数**（全部来自 tmp 搜索 Data，失败 −1）：`SetNumToFind(m_nSearchNum)`、`SetAcceptThreshold(m_dAcceptScore)`、`SetDofZoneRotate(AngleLow°, AngleHigh°, 360°)`、`SetDofNominalSize(1.0)`、`SetDofZoneSize(SizeLow, SizeHigh, 5)`（6231–6263）。在 `m_TrainGuiParam.m_SearchRect`（live）内 `Execute`；失败或结果数 ≤0 → −1。启用排序时 `SortByCoordXY(gap, method, orderX, orderY)`（method：0 仅 X、1 仅 Y、2 先 X 后 Y、3 先 Y 后 X，svDef.h:143-149；缺省 gap=64）。

**逐候选**（i < min(结果数, 50)）：
1. 重置 `m_vdHandPickPosX/Y[0..1]=0`、`m_nResultPickIndex=−1`（6322–6326）。注意 `searchResult` 定义在循环**外**（6313）。
2. 清晰度过滤（启用时）：r = S(匹配矩形) / `m_TrainResult.m_dSharpness`，r < `m_dSharpThre` → `continue`；`Execute` 失败则不过滤（6331–6354）。
3. 刚体变换：P = `GetPosition()`，M = `GetModelOrigin()`，θ = 粗定位旋转（弧度）。
   R(θ)=[[cosθ, −sinθ],[sinθ, cosθ]]，T = P − R(θ)·M，训练图任一点 q 映射为 q' = R(θ)·q + T = P + R(θ)(q − M)（6357–6366）。**不计缩放**（即使 SizeLow/High≠1）。
4. 第二参考点：Aux = R(θ)·S + T，S = (SecondModelX, SecondModelY)；仅当 `m_TrainGuiParam.m_bAux0ModelPointVisible` 时写入 `m_vdAuxiliaryPosX/Y[0]`（6368–6372）。
5. `center = MatchRegion().GetCenter()`（匹配仿射矩形中心，用于吸头分配），画粗定位矩形与十字。
6. 4 条线随动：卡尺参数取 `m_TrainGuiParam`（live），起止点按第 3 步映射后 `SetStartXYEndXY`，其余同训练（6385–6448）。**任一条线失败 → `m_nResultErrNumber=−31−j` 并整个 Search 返回 false**（已入数组的前序候选也随 Search 失败作废，调用方只看返回值）。
7. 四交点（`sfInterSectLineLine` 用无限长直线），任一失败或空 → −35 整体失败：

```
          L0                P0 = L0∩L1（左上）  P1 = L1∩L2（左下）
     P0--------P3           P2 = L2∩L3（右下）  P3 = L3∩L0（右上）
  L1 |         | L3
     P1--------P2
          L2
```
8. 角点输出模式 `m_tmpSearchDataParam.m_nCornerResult`（6494–7067）：

| 模式 | 界面注释 | m_dPosX/Y | m_dAngle（度） | 辅助点 |
|---|---|---|---|---|
| 0 | 直线12交点与直线34交点 | P0 | 粗定位角 | Aux[0]=P2（覆盖第二参考点） |
| 1 | 四条直线交点 | **粗定位位置 P** | 粗定位角 | Aux[0..3]=P0..P3 |
| 2 | 矩形中心 | (P0+P1+P2+P3)/4 | 粗定位角 | — |
| 3 | 左上 | P0 | 粗定位角 | — |
| 4 | 右上 | P3 | 粗定位角 | — |
| 5 | 左下 | P1 | 粗定位角 | — |
| 6 | 右下 | P2 | 粗定位角 | — |
| 7 | 上（直线1中点） | (P0+P3)/2 | L0 方向角 `SignedNorm` | — |
| 8 | 左（直线2中点） | (P0+P1)/2 | L1 方向角 | — |
| 9 | 下（直线3中点） | (P1+P2)/2 | L2 方向角 | — |
| 10 | 右（直线4中点） | (P2+P3)/2 | L3 方向角 | — |
| 其他 | — | 不赋值（保持上一候选/0） | — | — |

`m_dScore` 恒为粗定位分数。粗定位角 = `scDegree(GetRotate())`。模式 7–10 的角是拟合线段方向角归一到 (−180°,180°]，取决于线方向（画线起止方向），不是粗定位角。模式 7–10 的旧算法（中心线与边线求交）整段注释（如 6690–6763）。
9. 结果附带：`m_vTrainSearchRect.push_back(MatchRegion)`；每条线按 `m_nLineSearchShowMode[k]` 0→`m_vLineSearchResult`、1→`m_vLineSegSearchResult` 压入 (P1,P2)（7069–7100）。
10. **双吸头分配**（`m_tmpTrainGuiParam.m_bDoublePick`，缺省 true，7102–7230）——见第 5 节。非双头模式只画线。
11. 每个通过清晰度的候选**都**压入 `m_SearchResultArray`（含未分配吸头、PickIndex=−1 的）。
12. 循环后数组为空（全部被清晰度滤掉）→ 返回 false，**错误码保持 0**；否则 tmp 搜索参数→live，返回 true。

### 4. BasePatternToolSearch（7263–8313）与 Quick 版的差异

- 前置：`!m_bPatternTrainOK` → −12，`!m_bLineTrainOK` → −36；只设 `SetAcceptNum`、`SetAcceptScore`（−11），**搜索时不设角度/缩放**（角度在训练时已设）。其余失败码均为 −11。
- M 取 `GetPatternOrigin()`（7387）。
- 每条线找完立即画线（7471–7482），双头分配时再画一次。
- **变量遮蔽**：7530 在循环体内又声明了 `CSearchResult searchResult;`，遮蔽 7341 的外层变量。因此第二参考点（7397–7401 写到外层）与 HandPick/PickIndex 重置都作用在外层，压入数组的是每轮新建的内层对象：Pattern 版**永远不会输出第二参考点**，也不会出现 Quick 版的累加问题；PickIndex 缺省 −1 由构造保证。
- 模式 0 额外写 `m_vdAuxiliaryAngle[0] = 粗定位角`（7554）；Quick 版模式 0 不写（保持 0）。
- 8140–8159 有一段注释掉的“检查工具 1 复核”。

### 5. 双吸头取料分配规则（Quick/Pattern 相同，7102–7230 / 8161–8284）

判定点 c = 粗定位匹配矩形中心（不是角点输出位置）。按候选顺序（排序后）：
1. 若 c 严格落在 `m_Hand1SearchRect` 内（`PosInSearchHandRect`：UL.x < x < UR.x 且 UL.y < y < LL.y，11292–11304）且吸头 1 尚未分配：
   - 若启用屏蔽 1（`m_bSearchShieldHand1`）且 c 严格落在 `m_Search1HideRect` 内（UL < c < LR）→ 跳过（不分配，候选仍入数组）；
   - 否则 `hand1flag=true`，`m_nResultPickIndex=1`，`m_vdHandPickPosX/Y[0]=c`，画线与吸头十字。
2. **独立地**（不是 else）对吸头 2 做同样判断 → `PickIndex=2`，`HandPickPos[1]=c`。若同一候选同时满足两框，PickIndex 最终为 2，HandPickPos[0]、[1] 都被写，两个吸头都被它占用。
3. 每个吸头只取**第一个**满足条件的候选；`searchResult = searchResult;` 是无效自赋值。
4. 下游（`vsXYDVisionAlign_Liande.cpp:7814 OnlineSearchAndAlignMultiFALP_LianDe`）：工具类型必须是 106（8025），扩展产品序号 0 取第一个 PickIndex==1 的结果，序号 1 取第一个 PickIndex==2 的结果（8102–8126），用其 `m_dPosX/Y/Angle` 作主点、`Aux[0]`/`AuxAngle[0]` 作多 Mark 第二点（8130–8140）。HandPickPos 只用于界面画十字（`VisionAlignGui.cpp:2974-3004`）。

### 6. 预览搜索与检测页

- `QuickToolSearch`/`PatternToolSearch`（4473–4725）：参数与主流程一致，但只调用 `ShowSearchResultRect/Cross`，不产生 `CSearchResult`，`GetResultNum()==0`。错误码：Quick 未训练 −2、其余 −1；Pattern 未训练 −12、其余 −11。
- `LineToolSearch`（4998–5605）：线在训练图位置（不随动）找，失败 −31−j；交点/角点整段注释（5102–5597）。
- `LineToolInspectSearch`（5607–6214）：同上再求四交点（−35），按 `m_nCornerResult` 只画点；模式 7–10 用**旧算法**：取 L_k 方向角 Norm 到 [0°,360°) 分桶（≤45→0，(45,135]→1，(135,225]→2，(225,315)→3，其余 0），过矩形中心作两条平均角直线 line13/line02（“垂直线”用 `NormMod180` 平均，“水平线”用 `SignedNormMod180` 平均），模式 7 求 L0∩line13、8 求 L1∩line02、9 求 L2∩line13、10 求 L3∩line02（5873–6201）。与主流程的“边中点”定义不同。

### 7. 检查工具 1（死代码，供参考，9112–9433）

`ExeRoughQuickToolCheck`：取工具 1 训练仿射矩形 R1，中心 c = R(θ)(center(R1) − TrainModelPoint) + SearchModelPoint（θ 直接按**弧度**参与 cos/sin），构造仿射矩形：中心 c、长宽 ×1.5、旋转 R1.rot+θ、斜切 R1.skew，取外接矩形为搜索区；`Execute` 失败或无结果 → 画黄框（实为默认绿，`bSearchResult` 未传 FALSE）、`affineRect` 输出搜索框、−41；只看第 1 个结果（`k<1`）。Pattern 版用 `GetTrainRectRegion` 的 (L+R)/2,(T+B)/2 作中心、W×1.5/H×1.5、旋转 θ、斜切 0，错误码 −51/−52。`BaseLineToolSearch` 以 (0,0),(0,0),0 调用＝在训练原位复核；失败把 `{bFind=FALSE, rect}` 压入 `m_vACFSearchRect`，结果入数组后返回 false。

### 8. 参数表（缺省值来源：.h 构造 + 本文件 ctor 2022–2129）

| 参数 | 含义 | 单位/取值 | 缺省 | XML 键 |
|---|---|---|---|---|
| m_nBaseRoughSearchToolIndex | 粗定位工具 | 0 几何/1 区域/2 无 | 0 | BaseRoughSearchToolIndex |
| m_CoarseScale | 区域最粗金字塔 | 1..6 = 1,1/2,…,1/32 | 取自 `scPatternSearchRot` 缺省 | CoarseScale |
| m_Accuracy | 区域精度 | 1 高/2 精细/4 粗 | 取自工具缺省 | Accuracy |
| m_dAngleLow/High（训练） | 区域定位角度区间 | 度 | −10/10 | AngleLow/AngleHigh |
| m_nCycleNumber | 旋转周期 | 整数 | 1 | CycleNumber |
| m_dGrau / m_lNoiseThre / m_lLengthThre | 几何颗粒度/噪声/细节长度阈值 | — | 取自 `scQuickSearchTool` 缺省（.h 写 2.0/10/20） | Grau/NoiseThre/LengthThre |
| m_bMaskEnable | 掩模 | bool | false | MaskEnable |
| m_dLineContrastThre[i]、m_edgePropertyLine[i]、m_lLineFilterHalfWidth[i] | 卡尺对比度/极性(0 暗→亮,1 亮→暗,2 不关心)/滤波半宽 | — | 取自 `scFindLine::GetCaliperProperty` | LineTrainData_i/... |
| m_nLineOutPointNum[i] | RANSAC 局外点数 | 个 | 10 | LineOutPointNum |
| m_bLineSortByScore[i]、m_bLineEnableDualEdge[i]、m_nLineFitPointIndex[i] | 按分排序/双边缘/拟合点序号 | — | TRUE/FALSE/0 | 同名 |
| m_nLineCaliperNum[i] 等 | 卡尺数/起止点/投影长/搜索长/方向(弧度) | 像素/弧度 | GUI 缺省 20 个、方向 90°、搜索 50、投影 5 | LineTrainGUI_i/... |
| m_nSearchNum | 搜索个数 | ≤50 生效 | 1 | SearchNum |
| m_dAcceptScore | 接收分数 | 0–1 | 0.8 | AcceptScore |
| m_dAngleLow/High（搜索） | 几何搜索角度 | 度 | −5/5 | AngleLow/AngleHigh（SearchDataParam 下） |
| m_dSizeLow/High | 几何缩放 | 倍 | 1/1 | SizeLow/SizeHigh |
| m_bEnableSharpness / m_dSharpThre | 清晰度过滤/比值阈 | 比值 | false/0.5 | EnableSharpScore/SharpThre |
| m_bCoordSortEnable 等 | 坐标排序 | 方法 0–3、顺序、间隔 px | false/0/升/升/64 | CoordSort* |
| m_nCornerResult | 角点输出模式 | 0–10 | 0 | CornerResult |
| m_bCornerAngle/m_dCornerAngleReal/Range/m_nLineAngleMode | 夹角判定（本段未使用） | — | 0 | CornerAngle/CornerAngleReal/CornerAngleRange/LineAngleMode |
| m_bDoublePick | 双头拾取 | bool | true | bDoublePick |
| m_bEnableRect | 启用四线矩形精定位 | bool | true | EnableRect |
| m_bSearchShieldHand1/2 | 屏蔽区启用 | bool | false | SearchHideRectVisible1/2 |
| Hand1/2 搜索矩形 | 吸头分配区 | 像素 | 中心(200,300)/(400,300)，200×200 | Hand1Rect/Hand2Rect |
| Search1/2HideRect | 屏蔽区 | 像素 | 中心(350,240)/(360,240)，352×180 | Search1HideRect/Search2HideRect |
| m_Aux0ModelPoint / m_bAux0ModelPointVisible | 第二参考点及启用 | 像素 | (200,240)/false | SecondModelPoint{CenterX,CenterY,SecondModelPointVisible} |
| m_nBaseRoughSearchToolIndex1 | 检查工具 1 | 0/1/2 | **2**（ctor 2037；.h 写 0） | BaseRoughSearchToolIndex1 |

### 9. 持久化（模板目录）

- `SaveModelToFile`（10039–10230）：目录不存在则 `CreateDirectory`（单级）。写 `Model.xml`（UTF-8 头），结构 `Config{ToolType=106, CamParam{CamHeight,CamWidth}, TrainDataParam, TrainGuiParam, SearchDataParam, SearchGuiParam, TrainResult}`，保存的是 **live**（m_*）参数。浮点 `%f`（6 位小数）、整数/布尔/枚举 `%d`。`Model.bmp`=训练图；掩模启用且有效时 `Mask.bmp`/`Mask1.bmp`；idx0 → `Model.ptq`（Quick 二进制模板）、idx1 → `Model.pts`；`m_bRoughCheckTool1` 时再写 `Model1.ptq/.pts`。
- `LoadModelFromFile`（9729–10037）：同结构逐段读，任何缺失即失败；掩模按开关读；按 idx 读 ptq/pts（idx2 不读）；`m_bRoughCheckTool1` 时读 Model1.* 并置 quickOK1/patternOK1。**无条件**置 `m_bQuickTrainOK = m_bPatternTrainOK = m_bLineTrainOK = true`（10026–10028）。tmp 与 live 同时赋值。
- `LoadModelTrainPatternImage`（9567–9726）：只读 ToolType/TrainDataParam/TrainGuiParam 与 Model.bmp，按 idx 截 `QuickTrainAffineRect.BoundingBox()` / `PatternTrainRect` / 整图。
- XML 键全集见覆盖清单对应函数；TrainGuiParam 中只有 `SearchHideRectVisible1/2`、`Search1/2HideRect` 是兼容旧文件的可选键（1112–1168），`bDoublePick`、`EnableRect`、`Hand1Rect`、`Hand2Rect`、`SecondModelPoint` 都是必需键。

### 10. 错误码（`m_nResultErrNumber`，文本见 11150–11291）

| 码 | 含义 | 出处 |
|---|---|---|
| 0 | 无错误；也出现于“全部候选被清晰度滤掉”的失败 | 9439、7252 |
| −1 | 几何定位失败 / 几何训练失败 / 参数设置失败 | 3469、4485–4559、6233–6303 |
| −2 | 几何未训练 | 4478、6220 |
| −11 | 区域定位/训练/参数失败 | 3600–3683、4624–4675、7281–7333 |
| −12 | 区域未训练 | 4617、7268 |
| −21 | 粗定位未训练（BaseToolSearch/BaseLineToolSearch） | 4985、8319 |
| −31…−34 | 找线 1…4 失败（训练与搜索同码） | 4112、5082、6440、7466 |
| −35 | 求交点失败 | 5728、6466 等 |
| −36 | 找线未训练（或找线页灰度转换失败） | 5002、5019、6226、7274 |
| −41/−42 | 检查工具几何定位失败/未训练 | 4738、9142 |
| −51/−52 | 检查工具区域定位失败/未训练 | 4878、9299 |

### 11. GUI 与相机分辨率

- 训练 GUI 关键字形如 `<GUID>_PatternTrainRect`、`_QuickTrainRect`、`_ModelPoint`、`_SearchRect`、`_Hand1SearchRect`、`_Search1HideRect`、`_SecondModelPoint`、`<GUID>_FindLineTool<i>`；掩模编辑框键 `_EditMask`/`_EditMask1` 不带前缀（3026、3109）。
- `SetGuiByCam(w,h)`（10529–10600）：w 或 h <1 返回 false；**只要 |w−CamW|<10 或 |h−CamH|<10 就不缩放**；否则所有训练框中心/尺寸按 x·w/CamW、y·h/CamH 缩放，十字尺寸两轴都按宽比例，卡尺投影/搜索长度按宽比例，最后更新 CamW/H。
- 结果图形用成员定长数组：粗定位矩形 50、矩形1 100、十字 50、线交点 200、直线/线段每条线 50（.h:648-658）；`ShowSearchResultRect` 等按当前 size 下标取，不判界。

## 接口与调用关系

本段调用：
- sv 算法库：`scQuickSearchTool`（SetGranularity/SetNoiseThre/SetLengthThre/Train/GetModelOrigin/SetNumToFind/SetAcceptThreshold/SetDofZoneRotate/SetDofNominalSize/SetDofZoneSize/Execute/GetResultNum/GetResult/SortByCoordXY/GetTrainFeatures(FullImage)/GetTrainModelImage/GetTrainAffineRectRegion/GetTrainRectRegion/Load/SaveTrainModelTo/FromBinaryFile）；`scPatternSearchRot`（SetDofRotateCycle/SetAccuracy/SetCoarsestScale/SetDofNominalRotate/SetDofZoneRotate/Train/GetPatternOrigin/SetAcceptNum/SetAcceptScore/Execute/SortByCoordXY/GetPatternImage/GetTrainRectRegion/二进制读写）；`scFindLine`（SetCaliperNum/SetCaliperMasked/SetCaliperParams/SetStartXYEndXY/SetOutLineNum(eRansacRobust)/SetFitPointIndex/EnableCaliperSortByScore/SetCaliperProperty/Execute/GetCaliperProperty）；`sfInterSectLineLine`；`scImageSharpness::Execute`；`scDIB`；`vcXMLConfigurator`；结果类型 `scQuickSearchResult`/`scPatternSearchRotResult`（GetPosition/GetRotate/GetScore/MatchRegion/m_MatchRect）。
- 基类 `CBaseSearchTool::GetProcessImage`（BaseSearchTool.cpp:167）、`CreateGUID`。
- 本文件后半段（search-13）：`BaseQuickToolSearch_NoRect`(11306)、`BasePatternToolSearch_NoRect`(11592)、`PosInSearchHandRect`(11292)、`ShowSearchResultCross1/LineCross/Line/LineSeg/FindLineFitPoint/Aux0Cross/HandCross`、`GetResultErrInfo`(11150)。

调用本工具：
- 工厂/拷贝：`vsBaseVisionAlign.cpp:41298-41300`（new）、`41421-41424`（拷贝构造）；`DlgSearch.cpp:2266,3012`。
- 对话框：`DlgBaseRoughSpeciPickSearchTool.cpp`（设页签索引）、`DlgBaseRectTool.cpp`、`DlgSearchToolModelLibrary.cpp:2347`、`VisionAlignGui.cpp:701/1076/1488/1694`。
- 运行消费：`vsXYDVisionAlign_Liande.cpp:7814 OnlineSearchAndAlignMultiFALP_LianDe`（由 334–338 的 FALP 命令分派进入），按 `m_nResultPickIndex` 选结果；`VisionAlignGui.cpp:2974-3004` 画吸头十字。

## 复刻要点

1. **路由**：运行态只有两条有效路径：`EnableRect=true` → 粗定位+随动四线（几何/区域）；否则 `Aux0 可见` → 仅粗定位+第二参考点（search-13）。`EnableRect=true` 时失败不回退到 NoRect。
2. **随动公式**：q' = P + R(θ)(q − M)，θ 为粗定位旋转（弧度），M 为训练模板原点，q 为训练图绝对坐标（线起止点、第二参考点）。不计缩放。
3. **交点编号与角点模式**严格按第 3 节表格：P0=L0∩L1、P1=L1∩L2、P2=L2∩L3、P3=L3∩L0；模式 1 的主点是粗定位位置而不是角点；模式 7–10 的角取对应边线方向角 SignedNorm（度），模式 0–6 取粗定位角；分数恒为粗定位分数。交点用无限长直线求，不检查是否在线段内。
4. **失败语义**：任一候选的任一条线失败或交点失败，整个搜索失败（−31−j / −35），而不是跳过该候选；清晰度不合格只跳过该候选；全部跳过 → 失败且错误码 0。
5. **双吸头**：用匹配矩形中心判定，开区间；吸头 1、2 依次独立判定，各取首个；屏蔽区开区间且只在对应屏蔽开关为真时生效；未分配候选也输出（PickIndex=−1）。下游按 PickIndex==1/2 取首个结果，用主点 + Aux[0]。
6. **Quick 与 Pattern 的差异要按需取舍**：Quick 在搜索时设角度与缩放，Pattern 在训练时设角度（相等用 Nominal）；Pattern 输出无第二参考点、模式 0 带 AuxAngle[0]；Quick 版结果的 `m_vTrainSearchRect`/线结果数组跨候选累加（缺陷，见下），复刻时建议每候选独立但需评估下游是否依赖。
7. **清晰度**：比值 = 当前匹配矩形清晰度 / 训练清晰度（训练失败时训练清晰度=1）。
8. **持久化兼容**：目录文件名（Model.xml/Model.bmp/Mask.bmp/Mask1.bmp/Model.ptq|pts/Model1.ptq|pts）、XML 键名、`%f` 格式与必需/可选键规则需一致，才能直接读现场模板。注意 TrainDataParam 与 SearchDataParam 下都有 `AngleLow/AngleHigh` 键（含义不同：训练区域角度 vs 几何搜索角度）。
9. **加载即视为已训练**：加载成功三类 OK 标志全置 true。
10. 结果上限 50（MAXRESNUM），找线固定 4 条。

## 疑点与缺陷

1. **Quick 版结果累加**：`BaseQuickToolSearch` 的 `searchResult` 在循环外（6313），`m_vTrainSearchRect`、`m_vLineSearchResult/m_vLineSegSearchResult` 每轮 `push_back` 不清空，第 i 个结果带有前 i+1 个候选的矩形/线；不被本轮覆盖的字段（如模式 2–10 的 Aux[1..3]、`m_vdAuxiliaryAngle`）也会残留。
2. **Pattern 版变量遮蔽**：7530 内层 `CSearchResult searchResult` 遮蔽外层，导致 7397–7401 计算的第二参考点被丢弃（Pattern+EnableRect 路径永远不输出第二参考点）。
3. 一个候选找线失败就让整次搜索失败，多目标场景下会因一个缺损产品使全盘 NG。
4. 同一候选同时落在两个吸头框内会同时占用两个吸头，PickIndex 只记 2。
5. `searchResult = searchResult;` 自赋值无意义（7122 等）。
6. 头文件注释称“接收阈值 = 混淆阈值×0.9”（.h:218），代码直接传 `m_dAcceptScore`，无 0.9 系数。
7. `SetDofZoneSize(low, high, 5)` 的第三参 5 为魔数（含义未在本文件说明）。
8. 训练失败码与未训练码混用：QuickToolTrain1/PatternToolTrain1 失败用 −1/−11 而不是 −41/−51。
9. 默认构造没有初始化 `m_pGuiTrainResultDisplay(1)`、`m_hTrainResultDispWnd(1)`（1831–1846），`UpdateTrainGuiDisplay` 会对未初始化指针判空/`IsWindow`；拷贝构造在类型不符时直接 return，成员全未初始化（2161–2164）。
10. `operator=` 英文标签把 Search2HideRect 设成 “Search1 Hide Area”（2599）；`operator=` 不复制 `m_ImageTrainResult(1)`，拷贝构造复制。
11. `SetGuiByCam` 条件用 `||`：只要一个维度差 <10 像素就整体不缩放；十字纵向尺寸用宽比例。
12. `ShowSearchResultCross` 等使用定长成员数组且不判界；双头模式下同一候选可能画两次线（吸头 1、2 各一次），极端情况下可超出 `m_GuiSearchLine[4][50]`。
13. `ExeRoughQuickToolCheck` 失败时 `ShowSearchResultRect1` 未传 FALSE，失败框仍是绿色；首结果被清晰度滤掉时 `affineRect` 未赋值却返回 true。
14. 注释与实现不符：LoadModelFromFile/SaveModelToFile 注释写 `ModelImage.bmp`、`Pattern.ptq`、`MaskImage.bmp`，实际是 `Model.bmp`、`Model.ptq`、`Mask.bmp`（9733–9736、10043–10046）。
15. `m_bDlgGUIMask(1)`、`m_dCornerAngle`、搜索 GUI 的大部分可见性开关不持久化；`m_bCornerAngle/m_dCornerAngleReal/Range/m_nLineAngleMode` 只存取、本段无任何使用。
16. TrainResult 的 4 条训练线段只存不用；检查工具 1 一整套（参数、训练、搜索、文件）在运行路由中不可达。
17. 主流程混用 tmp 与 live 参数：粗定位/角点模式/双头矩形用 tmp，搜索区/找线/第二参考点开关用 live。运行时二者一致，但对话框中未提交的修改会部分生效。
