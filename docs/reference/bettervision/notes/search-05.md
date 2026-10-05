# search-05 基础角定位工具（粗定位 + 双找线求交 + 灰度检测）实现 / DM 读码工具声明

范围：
- `VisionASM10/BaseRoughCornerSearchTool.cpp` 全文 1–8705 行（逐行读完）
- `VisionASM10/BaseRoughDMCodeReadTool.h` 全文 1–393 行（逐行读完）

工具类型码：`eBaseRoughCornerSearchTool = 103`（基础角定位工具），`eBaseRoughDMCodeReadTool = 501`（BaseSearchTool.h:76、95）。
相关常量（BaseSearchTool.h:45–52）：`MAXRESNUM=50`（粗定位最多候选），`BASE_CORNER_LINE_TOOL_NUM=2`（找线条数），`BASE_GRAY_INSPECT_MAX_ROW/COL=10`（灰度区域网格，但本工具实际只用 [0][0]），`DmCodeTool_MaxResultNum=20`。

> 注：本分片不含"拾取专用"工具（那是 `CBaseRoughSpeciPickSearchTool`，另一分片），所以没有取点规则和双吸头分配。本文件不碰 PLC，也不读写寄存器；结果通过 `CSearchResult` 交给对位流程（vsBaseVisionAlign）。

## 覆盖清单

### BaseRoughCornerSearchTool.cpp（97 个函数定义）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CBaseRoughCornerSearchTrainDataParam::SaveModelToFile | 16–105 | 写训练数据参数（粗定位参数 + 两条找线的卡尺属性/灰度管控）到 XML |
| CBaseRoughCornerSearchTrainDataParam::LoadModelFromFile | 107–313 | 读训练数据参数；灰度管控 5 键缺失不报错 |
| CBaseRoughCornerSearchTrainGuiParam::SaveModelToFile | 315–481 | 写训练框、搜索框、参考点、两条找线几何、卡尺掩膜、灰度框 |
| CBaseRoughCornerSearchTrainGuiParam::LoadModelFromFile | 483–844 | 读上述内容；缺 `GrayTrainAffineRect` 时直接返回 TRUE |
| CBaseRoughCornerSearchSearchDataParam::SaveModelToFile | 846–950 | 写搜索参数（个数/分数/角度/尺度/排序/夹角/灰度/滤波） |
| CBaseRoughCornerSearchSearchDataParam::LoadModelFromFile | 952–1235 | 读搜索参数；灰度块、滤波 3 键可缺省 |
| CBaseRoughCornerSearchSearchGuiParam::SaveModelToFile | 1237–1257 | 写每条线的显示模式、拟合点是否可见 |
| CBaseRoughCornerSearchSearchGuiParam::LoadModelFromFile | 1259–1295 | 读同上 |
| CBaseRoughCornerSearchTrainResult::SaveModelToFile | 1297–1333 | 写模板参考点、清晰度、训练时找到的两条线端点 |
| CBaseRoughCornerSearchTrainResult::LoadModelFromFile | 1335–1413 | 读同上 |
| CBaseRoughCornerSearchTool::CBaseRoughCornerSearchTool() | 1415–1671 | 缺省构造：GUI 初值、语言标签、GUID、各参数缺省值 |
| CBaseRoughCornerSearchTool::CBaseRoughCornerSearchTool(&) | 1673–1889 | 拷贝构造：重建 GUI，复制参数/图像/训练状态与对应粗定位模型 |
| CBaseRoughCornerSearchTool::operator= | 1891–2113 | 赋值：先清 GUI/结果，其余与拷贝构造相同 |
| CBaseRoughCornerSearchTool::~CBaseRoughCornerSearchTool | 2115–2120 | 析构：清 GUI、清结果 |
| CBaseRoughCornerSearchTool::GetSearchToolType | 2123–2126 | 返回 103 |
| CBaseRoughCornerSearchTool::SetDisplay | 2129–2151 | 绑定显示控件并刷新训练/结果 GUI |
| CBaseRoughCornerSearchTool::SetTrainResultDisplay | 2154–2167 | 绑定训练结果小窗 |
| CBaseRoughCornerSearchTool::GetDisplay | 2171–2174 | 取显示控件 |
| CBaseRoughCornerSearchTool::GetTrainResultDisplay | 2177–2180 | 取训练结果小窗 |
| CBaseRoughCornerSearchTool::SetGuiKeyText | 2183–2198 | 换 GUI 关键字前缀 |
| CBaseRoughCornerSearchTool::GetGuiKeyText | 2201–2206 | 取关键字 |
| CBaseRoughCornerSearchTool::ShowTrainGui | 2209–2216 | 开关训练 GUI |
| CBaseRoughCornerSearchTool::ShowTrainResultGui | 2219–2222 | 空实现，恒返回 false |
| CBaseRoughCornerSearchTool::ShowSearchResultGui | 2225–2232 | 开关结果 GUI |
| CBaseRoughCornerSearchTool::UpdateTrainGuiDisplay | 2235–2424 | 按当前页签决定显示哪些训练图元，并挂到交互容器 |
| CBaseRoughCornerSearchTool::UpdateSearchResultGuiDisplay | 2426–2553 | 按显示参数设置结果图元可见性，并挂到静态容器 |
| CBaseRoughCornerSearchTool::UpdateGuiDisplay | 2555–2564 | 三个刷新合一 |
| CBaseRoughCornerSearchTool::SetTrainDataParam | 2567–2582 | 类型校验后写入 m_tmpTrainDataParam |
| CBaseRoughCornerSearchTool::GetTrainDataParam | 2585–2600 | 读出 m_tmpTrainDataParam |
| CBaseRoughCornerSearchTool::SetTrainGuiParam | 2603–2620 | 写入并推到 GUI |
| CBaseRoughCornerSearchTool::GetTrainGuiParam | 2623–2640 | 从 GUI 拉回后读出 |
| CBaseRoughCornerSearchTool::SetTrainImage | 2643–2648 | 设置临时训练图 |
| CBaseRoughCornerSearchTool::GetTrainImage | 2651–2656 | 取临时训练图 |
| CBaseRoughCornerSearchTool::SetMaskImage | 2659–2665 | 设置掩膜并同步到掩膜编辑控件 |
| CBaseRoughCornerSearchTool::GetMaskImage | 2668–2678 | 必要时从掩膜编辑控件取掩膜 |
| CBaseRoughCornerSearchTool::QuickToolTrain | 2680–2806 | 几何粗定位（scQuickSearchTool）训练 + 清晰度 + 参考点 |
| CBaseRoughCornerSearchTool::PatternToolTrain | 2808–2948 | 区域粗定位（scPatternSearchRot）训练 + 清晰度 + 参考点 |
| CBaseRoughCornerSearchTool::BaseToolTrain | 2950–2966 | "无粗定位"模式：直接把 Quick/Pattern 两个训练标志都置 OK |
| CBaseRoughCornerSearchTool::LineToolTrain | 2968–3088 | 两条找线在训练图上试找并求交点，成功后提交 |
| CBaseRoughCornerSearchTool::GrayInspectTrain | 3090–3106 | 灰度检测训练：只提交参数 |
| CBaseRoughCornerSearchTool::Train | 3109–3168 | 按页签 × 粗定位类型分派训练 |
| CBaseRoughCornerSearchTool::GetTrainResultImage | 3171–3212 | 取模板图（Quick 模板 / Pattern 模板 / 整幅训练图） |
| CBaseRoughCornerSearchTool::GetTrainResult | 3215–3230 | 读出 m_tmpTrainResult |
| CBaseRoughCornerSearchTool::SetTrainResult | 3232–3247 | 写入 m_tmpTrainResult |
| CBaseRoughCornerSearchTool::IsTrained | 3250–3278 | 按页签返回对应训练标志（-1 页签返回 false） |
| CBaseRoughCornerSearchTool::SetTrainState | 3280–3309 | 按页签设置训练标志 |
| CBaseRoughCornerSearchTool::SetSearchDataParam | 3312–3327 | 写 m_tmpSearchDataParam |
| CBaseRoughCornerSearchTool::GetSearchDataParam | 3330–3345 | 读 m_tmpSearchDataParam |
| CBaseRoughCornerSearchTool::SetSearchGuiParam | 3348–3365 | 写 m_tmpSearchGuiParam 并刷新颜色 |
| CBaseRoughCornerSearchTool::GetSearchGuiParam | 3368–3385 | 读 m_tmpSearchGuiParam |
| CBaseRoughCornerSearchTool::QuickToolSearch | 3387–3523 | 只测几何粗定位（页签 0），只画框和十字，不出结果 |
| CBaseRoughCornerSearchTool::PatternToolSearch | 3525–3637 | 只测区域粗定位（页签 0），只画框和十字 |
| CBaseRoughCornerSearchTool::BaseToolSearch | 3639–3654 | 只检查训练标志 |
| CBaseRoughCornerSearchTool::LineToolSearch | 3656–3780 | 只测找线（页签 1）：在训练位置找线、求交、只画图 |
| CBaseRoughCornerSearchTool::LineToolInspectSearch | 3782–3928 | 页签 3：找线 + 夹角检测 + 求交，只画图（不滤波） |
| CBaseRoughCornerSearchTool::GrayInspectToolSearch | 3930–4097 | 只测灰度（页签 2）：直方图均值/标准差判定 + 与/或逻辑 |
| CBaseRoughCornerSearchTool::BaseQuickToolSearch | 4100–4444 | **生产路径**：几何粗定位 → 变换找线框 → 找线 → 夹角 → 交点 → 结果 |
| CBaseRoughCornerSearchTool::BasePatternToolSearch | 4446–4768 | **生产路径**：区域粗定位版，同上 |
| CBaseRoughCornerSearchTool::BaseLineToolSearch | 4770–5002 | **生产路径**：无粗定位，找线框固定在训练位置 |
| CBaseRoughCornerSearchTool::BaseQuickToolSearch_WithGrayInspectTool | 5004–5499 | 生产路径 + 灰度检测：只取第 1 个粗定位候选，先灰度判定再找线 |
| CBaseRoughCornerSearchTool::BasePatternToolSearch_WithGrayInspectTool | 5501–5971 | 区域粗定位版 + 灰度 |
| CBaseRoughCornerSearchTool::BaseLineToolSearch_WithGrayInspectTool | 5973–6339 | 无粗定位版 + 灰度（灰度框不变换） |
| CBaseRoughCornerSearchTool::Search(cpImage&) | 6342–6435 | 搜索总分派（单图版） |
| CBaseRoughCornerSearchTool::Search(cpImage&, cpImage&) | 6437–6529 | 搜索总分派（带输出预处理图，供界面显示） |
| CBaseRoughCornerSearchTool::GetResultNum | 6532–6535 | 结果个数 |
| CBaseRoughCornerSearchTool::GetResult | 6538–6548 | 按下标取结果（越界返回 false） |
| CBaseRoughCornerSearchTool::LoadModelTrainPatternImage | 6551–6710 | 从目录读 Model.xml + Model.bmp，裁出训练区域小图 |
| CBaseRoughCornerSearchTool::LoadModelFromFile | 6713–6964 | 从目录完整加载模型（xml/bmp/mask/ptq|pts），全部训练标志置真 |
| CBaseRoughCornerSearchTool::SaveModelToFile | 6966–7116 | 保存模型到目录 |
| CBaseRoughCornerSearchTool::UpdateTrainGuiData | 7118–7211 | GUI ↔ m_tmpTrainGuiParam 双向同步（含滤波用的影子找线框） |
| CBaseRoughCornerSearchTool::UpdateSearchGuiData | 7213–7267 | 结果图元颜色/线宽 |
| CBaseRoughCornerSearchTool::UpdateDisplayEditMask | 7270–7291 | 掩膜编辑控件与 m_tmpImageMask 同步 |
| CBaseRoughCornerSearchTool::ClearGraphicsArray | 7294–7304 | 只清指针数组（对象是成员数组，不 delete） |
| CBaseRoughCornerSearchTool::ClearAllGui | 7307–7313 | 清训练 GUI 和结果 GUI |
| CBaseRoughCornerSearchTool::ClearResult | 7316–7337 | 清结果数组与所有结果图元指针 |
| CBaseRoughCornerSearchTool::SetGuiByCam | 7339–7389 | 相机分辨率变化时按比例缩放所有训练图元 |
| CBaseRoughCornerSearchTool::ClearTrainGui | 7391–7431 | 从交互容器移除训练图元 |
| CBaseRoughCornerSearchTool::ClearResultGui | 7433–7496 | 从静态容器移除结果图元 |
| CBaseRoughCornerSearchTool::GetPatternImage | 7499–7546 | 按粗定位类型裁训练区域小图 |
| CBaseRoughCornerSearchTool::RestoreTrainParam | 7549–7556 | 训练参数回滚到已提交值 |
| CBaseRoughCornerSearchTool::RestoreSearchParam | 7559–7565 | 搜索参数回滚 |
| CBaseRoughCornerSearchTool::SetLanguage | 7566–7643 | 中英文标签 |
| CBaseRoughCornerSearchTool::ShowSearchResultRect | 7645–7662 | 生成粗定位结果框图元 |
| CBaseRoughCornerSearchTool::ShowSearchResultCross | 7664–7697 | 生成粗定位十字（页签 0 时显示坐标标签） |
| CBaseRoughCornerSearchTool::ShowSearchResultLineCross | 7699–7722 | 生成交点十字 + "n:(X;Y)" 标签 |
| CBaseRoughCornerSearchTool::ShowSearchResultLineAuxiCross | 7724–7745 | 生成辅助点十字 |
| CBaseRoughCornerSearchTool::ShowSearchResultLine | 7747–7771 | 生成结果无限长直线 |
| CBaseRoughCornerSearchTool::ShowSearchResultLineSeg | 7773–7797 | 生成结果线段 |
| CBaseRoughCornerSearchTool::ShowSearchResultGrayRect | 7799–7830 | 生成灰度框（NG 红色 3 像素宽） |
| CBaseRoughCornerSearchTool::ExecuteImgPreprocessFilter | 7832–7934 | 在第 n 条找线框外接矩形内做最大/最小/最大减最小滤波，并落盘调试图 |
| CBaseRoughCornerSearchTool::FindLineUseMidPoint | 7937–7982 | 辅助点 = 第一个与最后一个"参与拟合"点的中点 |
| CBaseRoughCornerSearchTool::ShowFindLineFitPoint | 7984–8020 | 画拟合点（参与 = OK 色，剔除 = NG 色） |
| CBaseRoughCornerSearchTool::LineCornerInspect | 8022–8122 | 两线夹角判定（模式 0）或把某一条线强制转到标称夹角（模式 1/2） |
| CBaseRoughCornerSearchTool::GetResultErrInfo | 8124–8267 | 错误码 → "Err:n" + 中/英文描述 |
| CBaseRoughCornerSearchTool::ExcuteMaxFilter | 8269–8403 | ROI 内 (2h+1)² 方窗最大值滤波（灰度膨胀） |
| CBaseRoughCornerSearchTool::ExcuteMinFilter | 8405–8541 | ROI 内方窗最小值滤波（灰度腐蚀） |
| CBaseRoughCornerSearchTool::ExcuteMaxMinSubFilter | 8543–8702 | ROI 内 max−min（形态学梯度） |

### BaseRoughDMCodeReadTool.h（只有声明 + 结构体内联函数）

| 类型/函数 | 起止行 | 作用 |
|---|---|---|
| tagBaseRoughDMCodeReadTrainDataParam（含构造 25–40、GetSearchToolType 42–45） | 7–50 | 训练数据参数：粗定位参数 + `FindDMCodePara m_FindDMCodePara` |
| tagBaseRoughDMCodeReadTrainGuiParam（构造 70–78、GetSearchToolType 80–83） | 53–88 | 训练框/搜索框/DM 搜索框/参考点/第二参考点 |
| tagBaseRoughDMCodeReadSearchDataParam（构造 117–141、GetSearchToolType 143–146） | 91–151 | 粗定位搜索参数 + 码结果排序参数（*Code 后缀一组） |
| tagBaseRoughDMCodeReadSearchGuiParam（构造 162–169、GetSearchToolType 171–174） | 154–179 | 结果框/参考点/码多边形/码文字/码圆圈是否显示 |
| tagBaseRoughDMCodeReadTrainResult（构造 192–201、GetSearchToolType 203–206） | 182–211 | 模板参考点、第二参考点、清晰度 |
| class CBaseRoughDMCodeReadTool（只有声明） | 215–388 | 公共接口同 CBaseSearchTool；私有 Quick/Pattern/Base/CodeToolTrain、Base{Quick,Pattern,Code}ToolSearch、{Quick,Pattern,Base,Code}ToolSearch、Show* 码结果图元；成员 scDMCodeTool m_DMCodeTool 等 |

函数实现都在 `BaseRoughDMCodeReadTool.cpp`（另一分片），本分片没有任何 DM 函数体。

## 工作原理

### 1. 两层分派：页签 × 粗定位类型

两个下标一起决定走哪条路径：
- `m_nBaseSearchToolIndex`（基类 BaseSearchTool.h:265，缺省 −1，BaseSearchTool.cpp:25）：**−1 = 运行/整体搜索**（DlgSearch.cpp:1123/3370 等处在执行前置 −1）；0 = 粗定位页签；1 = 找线页签；2 = 灰度检测页签；3 = 找线 + 夹角检测（只由组合工具对话框置 3）。
- `m_tmpTrainDataParam.m_nBaseRoughSearchToolIndex`：**0 = 几何定位 Quick，1 = 区域定位 Pattern，2 = 无粗定位**（找线框固定在训练位置）。

训练分派（Train，3109–3168）：页签 0 → Quick/Pattern/BaseToolTrain；1 → LineToolTrain；2 → GrayInspectTrain；3 → 直接 true；−1 → **false（什么也不做）**。

搜索分派（Search，6342–6435 / 6437–6529）：
| 页签 | 灰度启用 m_bEnableGray | 粗定位类型 0 | 1 | 2 |
|---|---|---|---|---|
| −1 | 否 | BaseQuickToolSearch | BasePatternToolSearch | BaseLineToolSearch |
| −1 | 是 | BaseQuick…_WithGrayInspectTool | BasePattern…_WithGray… | BaseLine…_WithGray… |
| 0 | — | QuickToolSearch | PatternToolSearch | BaseToolSearch |
| 1 | — | LineToolSearch | 同左 | 同左 |
| 2 | — | GrayInspectToolSearch | 同左 | 同左 |
| 3 | — | LineToolInspectSearch | 同左 | 同左 |

只有 −1 页签的 6 个 Base* 函数往 `m_SearchResultArray` 里写结果；0/1/2/3 页签只画图（调参预览），`GetResultNum()` 为 0。每次 Search 先 `ClearResult()` 并把 `m_nResultErrNumber` 清 0（6344–6345）。

### 2. 训练

**几何定位 QuickToolTrain（2680–2806）**
1. `UpdateTrainGuiData(true)` 从 GUI 拉参数。
2. 依次 `SetGranularity(m_dGrau)`、`SetNoiseThre(m_lNoiseThre)`、`SetLengthThre(m_lLengthThre)`，任一失败 → 错误 −1。
3. 掩膜启用时从掩膜编辑控件取掩膜图。
4. 彩色图（`PixelSize()!=1`）用基类 `GetProcessImage(&m_tmpTrainDataParam, …)` 按 `m_nImageChannel` 转 8 位灰度；掩膜图同样处理。
5. `m_QuickSearchTool.Train(img[, mask], m_QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)`，失败 → −1，并刷新显示（修旧轮廓残留，2759）。
6. 清晰度：`scImageSharpness::Execute(img, QuickTrainAffineRect.BoundingBox(), S)`，成功 → `m_dSharpness=S`，失败 → 1。
7. 模板参考点：`GetModelOrigin()` → `m_dModelX/Y`。
8. 提交：`m_bQuickTrainOK=true`，tmp → 正式（训练图、掩膜、TrainData、TrainGui、TrainResult）。

**区域定位 PatternToolTrain（2808–2948）**
1. `SetDofRotateCycle(m_nCycleNumber)`、`SetAccuracy(m_Accuracy)`、`SetCoarsestScale(m_CoarseScale)`，失败 → −11。
2. **角度在训练时设定**：若 |AngleLow − AngleHigh| < DBL_EPSILON → `SetDofNominalRotate(AngleLow°)`，否则 `SetDofZoneRotate(Low°, High°, 360°)`（2838–2850）。
3. `Train(img[, mask], ModelPoint, &PatternTrainRect)`；清晰度用 PatternTrainRect；参考点 `GetPatternOrigin()`。失败 → −11。

**BaseToolTrain（2950–2966）**：不训练任何东西，把 `m_bQuickTrainOK` 与 `m_bPatternTrainOK` 都置真并提交参数（给"无粗定位"模式用）。

**找线训练 LineToolTrain（2968–3088）**：对 j=0,1 按"找线配置序列"（见 §4）配置 `m_FindLineTool[j]`，**位置用 GUI 中的原始位置**；先 `ExecuteImgPreprocessFilter(j, tmpImage)` 再 `Execute(tmpImage, seg, rms)`；失败 → −31−j。然后 `sfInterSectLineLine(L0, L1, bInter, pts)`：要求返回真、bInter 真、点数 > 0，否则 −35。成功则把两条线段端点 P1/P2 写入 `m_tmpTrainResult.m_dLineStart/End*`，`m_bLineTrainOK=true`。注意：训练结果里的线端点**只做持久化，搜索时不用**；搜索用的是 TrainGuiParam 里的卡尺框位置。

**灰度训练 GrayInspectTrain（3090–3106）**：只提交参数，`m_bGrayTrainOK=true`。

### 3. 粗定位搜索参数（Base* 与页签 0 共用写法）

几何定位（4114–4147）：
- `SetNumToFind(m_nSearchNum)`、`SetAcceptThreshold(m_dAcceptScore)`；
- `SetDofZoneRotate(AngleLow°, AngleHigh°, 360°)`（**搜索参数里的角度**）；
- `SetDofNominalSize(1.0)` 后 `SetDofZoneSize(SizeLow, SizeHigh, 5)`；
- 任一失败 → −1；`Execute(img, m_TrainGuiParam.m_SearchRect)`，失败或结果数 ≤ 0 → −1。

区域定位（4460–4516）：只设 `SetAcceptNum(m_nSearchNum)`、`SetAcceptScore(m_dAcceptScore)`；角度范围沿用训练时设定（搜索参数里的 AngleLow/High 对 Pattern 无效）；失败 → −11。

两者都可选 `SortByCoordXY(m_dCoordSortGap, m_nCoordSortMethod, m_nCoordSortOrderX, m_nCoordSortOrderY)`（仅 `m_bCoordSortEnable` 为真时）。

候选清晰度过滤（4204–4226）：若 `m_bEnableSharpness`，对每个候选在其 `m_MatchRect` 上算清晰度 S，比值 r = S / m_TrainResult.m_dSharpness；**仅当计算成功且 r < m_dSharpThre** 时跳过该候选（`continue`）；计算失败不过滤。

### 4. 生产路径：粗定位 → 找线框变换 → 找线 → 求交（BaseQuickToolSearch 4100–4444，Pattern 版 4446–4768）

前置检查：Quick 版要求 `m_bQuickTrainOK`（否则 −2）与 `m_bLineTrainOK`（否则 −36）；Pattern 版要求 `m_bPatternTrainOK`（否则 −12）与 `m_bLineTrainOK`（−36）。

对每个候选 i（i < min(结果数, 50)）：

**(a) 由粗定位位姿构造刚体变换**（4229–4235）。记训练时模板原点 o=(o_x,o_y)（Quick: `GetModelOrigin`，Pattern: `GetPatternOrigin`），候选位置 r=(r_x,r_y)=`GetPosition()`，候选角 θ=`scRadian(GetRotate())`（弧度）：

  T = r − R(θ)·o，  R(θ) = [[cos θ, −sin θ],[sin θ, cos θ]]

  任意训练图坐标 p 映射到搜索图：p' = R(θ)·p + T = R(θ)(p − o) + r。

  只做旋转 + 平移，**不乘尺度**（即使 SizeLow/High ≠ 1 找到了缩放）。

**(b) 每条线 j 的找线配置序列**（4252–4294，Pattern 版 4575–4618）：
1. `SetCaliperNum(m_nLineCaliperNum[j])`、`SetCaliperMasked(m_vbLineCaliperMask[j])`；
2. `SetCaliperParams(卡尺数, m_LineCaliperSearchRotation[j], m_dLineCaliperSearchLen[j], m_dLineCaliperProjectLen[j])`——搜索方向**不随 θ 旋转**（按 sv 库语义应是相对线方向的角）；
3. `EnableJudgeGrayForward(bEnable, Low, High, RangeStart, RangeLength)`（取自 **m_tmpTrainDataParam**）；
4. 起止点：(StartX,StartY)、(EndX,EndY) 用 (a) 的变换后 `SetStartXYEndXY`；
5. `SetOutLineNum(m_nLineOutPointNum[j], eRansacRobust)`、`SetFitPointIndex(m_nLineFitPointIndex[j])`、`EnableCaliperSortByScore(m_bLineSortByScore[j])`；
6. `ExecuteImgPreprocessFilter(j, tmpImage)`，并把 `ImageOutput = tmpImage`（供界面显示预处理后图）；
7. 卡尺极性：双边缘开启时 `SetCaliperProperty(对比度, 极性1, 极性2, 滤波半宽)`，极性2 = 极性1 取反（DarkToLight↔LightToDark，DontCare→DontCare）；否则 `SetCaliperProperty(对比度, 极性, 滤波半宽)`；
8. `Execute(tmpImage, ResLine[j], dRMS[j])`，失败 → **−31−j 并整个搜索立即返回 false**；
9. `FindLineUseMidPoint(j, A_j)` 求辅助点，失败（拟合点数为 0）→ −31−j；
10. 画辅助点、拟合点。

**(c) 夹角检测**：`m_bCornerAngle` 为真时调 `LineCornerInspect(L0, L1, A0, A1)`，返回 false → −38（见 §6）。

**(d) 交点**：`sfInterSectLineLine(L0.GetLine(), L1.GetLine(), bInter, pts)`；返回假或 pts 为空 → −35。**搜索时不检查 bInter**（训练时检查）。主点 = pts[0]。

**(e) 组装 CSearchResult**（4364–4430）：

| 字段 | 取值 |
|---|---|
| m_dPosX / m_dPosY | 两线交点 pts[0]（像素坐标） |
| m_dAngle | 由 `m_nCornerSearchAngle` 决定：0 = 粗定位角 `scDegree(GetRotate())`（度）；1 = **L0 方向 SignedNormMod180**（度，带符号）；2 = **L1 方向 NormMod180**（度，[0,180)） |
| m_dScore | 粗定位分数 `GetScore()` |
| m_vdAuxiliaryPosX/Y[0] | 线 0 的辅助点 A0 |
| m_vdAuxiliaryPosX/Y[1] | 线 1 的辅助点 A1 |
| m_vTrainSearchRect | 一个元素：粗定位匹配区域 `MatchRegion()` |
| m_vLineSearchResult / m_vLineSegSearchResult | 每条线按 `m_nLineSearchShowMode[k]`：0 → 进"直线"数组，1 → 进"线段"数组，其他值 → 都不放；元素存 P1、P2 |
| m_vACFSearchRect | 仅灰度版：每个灰度框及 OK/NG（m_bFindRect） |

结果 push 进 `m_SearchResultArray`；循环结束若数组为空返回 false；否则把 tmp 搜索参数提交到正式值并返回 true。

**BaseLineToolSearch（4770–5002）**：要求 Quick、Pattern、Line 三个标志全真（Quick/Pattern 任一假 → −21，Line 假 → −36）。找线框**直接用训练位置**，不做变换，其余同上；只出 1 个结果；`m_dAngle` 在模式 0 下为 0.0，`m_dScore=1.0`，无 m_vTrainSearchRect。

### 5. 灰度检测（GrayInspectToolSearch 3930–4097；三个 _WithGrayInspectTool 版本）

- 只用网格 [0][0] 一个仿射矩形（循环上界写死 1）。
- 区域：Quick/Pattern 版把训练灰度框的三个角点 Po、Px、Py 都按 §4(a) 同一刚体变换映射后 `SetCornersPoPxPy`；Line 版与页签 2 用原位置。
- `sfHistogram(img, rect, hist[256])`；返回非 HSuccess → NG，错误 −23。
- `scHistoStats`：μ = Mean()，σ = StdDev()。
- `m_bMeanRange` 为真：显示值存为三位小数 μ；若 μ < MinMean 或 μ > MaxMean → NG，−24（边界值算 OK）。
- `m_bStdRange` 为真：同理用 σ 与 [MinStd, MaxStd]，NG → −25。
- OK 时标签"亮度:%.3f;均匀度:%.3f"。`m_bMeanInvert` / `m_bStdInvert` 存盘但**判定里没用**。
- 页签 2 的汇总逻辑 `m_nLogicIndex`：0 = 与（初值 TRUE，逐个与），1 = 或（初值 FALSE，逐个或），返回汇总值。
- 生产 _WithGray 版：只取**第 1 个**粗定位候选（`for i<1`）；先做灰度，若 [0][0] NG 立即返回 false（不找线，不看 m_nLogicIndex）；灰度通过后再走 §4 的找线流程。若第 1 个候选因清晰度被跳过，结果为空，返回 false，**且错误码仍为 0**。

### 6. 夹角检测 LineCornerInspect（8022–8122）

- `sfAngleLine2Line(L0, L1, In)` 得带符号弧度 In；φ = NormMod180(In)（度）四舍五入到 3 位小数存 `m_dCornerAngle`（供界面显示）。
- `m_nLineAngleMode`：
  - 0 = **判定**：若 |Real − φ| ≥ Range → 失败（等号也失败）。
  - 1 = **修正线 0**：δ = In − Real（In ≥ 0）或 In + Real（In < 0），把 L0 两端点绕辅助点 A0 旋转 δ；恒返回 true。
  - 2 = **修正线 1**：δ = Real − In（In ≥ 0）或 −Real − In（In < 0），把 L1 两端点绕 A1 旋转 δ；恒返回 true。
  - 旋转公式：x' = cos δ·(x−c_x) − sin δ·(y−c_y) + c_x，y' = sin δ·(x−c_x) + cos δ·(y−c_y) + c_y。
- 修正后的线段通过引用写回 ResLine，**后续交点、显示线段、m_nCornerSearchAngle=1/2 的角度都用修正后的线**；辅助点仍是修正前算的。
- 末尾再算一次 In，结果没用。
- 按"In = θ1 − θ0"的约定，模式 1/2 修正后两线夹角恰为 ±Real（推断，sv 库源码不在仓库内，未核实）。

### 7. 辅助点 FindLineUseMidPoint（7937–7982）

取 `GetFitData()`（各卡尺探测点，按卡尺顺序）与 `GetUsed()`（是否参与拟合）；A = (第一个 used 点 + 最后一个 used 点) / 2。不是拟合直线上的投影中点，也不是全部点的均值。若一个 used 点都没有，pointS/pointE 是默认构造值（推断为 (0,0)）——只有点数为 0 才报失败。

### 8. 找线前预处理滤波（ExecuteImgPreprocessFilter 7832–7934 + 三个滤波器）

- 开关和参数读 `m_tmpSearchDataParam`：`m_bEnableFilter`（缺省 FALSE）、`m_nIndexImageFilterMode`（0 最大值、1 最小值、2 最大减最小，缺省 0）、`m_nFilterHalfWidth` h（缺省 1）。
- ROI：取当前 `m_FindLineTool[n]` 的起止点（**已经是变换后的位置**），套到影子 GUI 控件 `m_GuiFindLine_Filter[n]` 上得卡尺仿射矩形 → `BoundingBox()` → 裁到图像内。
- 滤波器（8269–8702）：输出先整幅拷贝输入，ROI 先向左上各外扩 1 像素、右下各外扩 1 像素（贴边则不扩），只改写行 [top+h, bottom−h)、列 [left+h, right−h) 内的像素：
  - 最大值：窗口 (2h+1)×(2h+1) 内最大灰度（灰度膨胀）；
  - 最小值：窗口内最小（灰度腐蚀）；
  - 最大减最小：max − min（形态学梯度，边缘增强）。
  实现是逐列环形缓冲的滑窗；初始化分支只在"当前列 == h"（即 ROI 从 x=0 开始）时走，见疑点。
- 每次滤波都把结果写成 `<exe目录>\VSLog\CornerSearchTool_PreprocessImg{n+1}.bmp`（每条线、每次搜索都写盘）。
- 输出替换 `imageInput`，**下一条线在上一条线已滤波的图上再滤一次**（ROI 重叠处会叠加）。模式值不在 0..2 时不滤波、不替换。

### 9. 错误码（m_nResultErrNumber，GetResultErrInfo 8124–8267）

| 码 | 含义 | 置位处 |
|---|---|---|
| 0 | 无错（含"结果为空但没置码"的情况） | Search 开头 |
| −1 | 几何定位参数设置/执行失败/无结果/彩色转灰失败 | 3396–3474, 4115–4189 |
| −2 | 几何训练未成功 | 3391, 4104, 5008 |
| −11 | 区域定位参数/执行失败 | 2820–2903, 3534–3588 |
| −12 | 区域训练未成功 | 3529, 4450, 5505 |
| −21 | 粗定位（Base）训练未成功 | 3643, 4774, 5977 |
| −22 | 灰度训练未成功（文案 switch 缺 break，会接上 −23 的文字） | 3934, 5014 |
| −23 | 直方图失败 | 3993 等 |
| −24 / −25 | 均值 / 标准差超限 | 4020 / 4042 等 |
| −26 | 灰度页签彩色转灰失败 | 3952 |
| −31 / −32 | 找线 1 / 找线 2 失败（含辅助点失败） | 3054, 3743 等（−31−j） |
| −35 | 求交点失败 | 3067, 3770 等 |
| −36 | 找线训练未成功 / 线页签彩色转灰失败 | 3660, 4110 等 |
| −38 | 两线夹角超限 | 3886, 4328 等 |

文案格式：`"Err:%d"` + 描述（语言 0 英文、1 中文）。

### 10. 缺省参数（构造 1415–1671 与头文件结构体）

- 训练数据：BaseRoughSearchToolIndex=0（几何）；MaskEnable=false；Grau/NoiseThre/LengthThre 取 Quick 工具当前值（头文件写 2.0/10/20）；Accuracy、CoarseScale 取 Pattern 工具当前值（头文件写 AccuracyFine/CoarseScale1）；训练角度 −10°~+10°；CycleNumber=1。
- 每条找线：对比度/极性/滤波半宽取 `m_FindLineTool[i].GetCaliperProperty`（头文件写 10.0/eDontCare/1）；OutPointNum=10；SortByScore=TRUE；FitPointIndex=0；DualEdge=FALSE；灰度管控 FALSE/0/255/起点 2/跨度 5。
- 找线 GUI 初值：起点 (200+50i, 300+50i)、终点 (200+50i, 150+50i)，`SetCaliperParams(20, 90°, 50, 5, TRUE)`；搜索框 中心 (350,240) 652×380；训练框 100×100；参考点 (350,240)；灰度框 中心 (100+10i,100+10j) 50×50。
- 搜索数据：SearchNum=1；EnableSharpness=false；SharpThre=0.5；AcceptScore=0.8；角度 −5°~+5°；尺度 1.0~1.0；排序关、eCoordXOnly、升序/升序、Gap=64；CornerAngle 关、Real=0、Range=0、LineAngleMode=0、CornerSearchAngle=0；EnableGray=FALSE、LogicIndex=0、MeanRange=StdRange=TRUE、Mean/Std 范围 0~255；滤波 关/0/1。
- 搜索 GUI：每条线 ShowMode=0（直线）、拟合点不显示；拟合点 OK 色 RGB(255,255,0)、NG 色 RGB(255,0,0)。

### 11. 持久化（SaveModelToFile 6966–7116 / LoadModelFromFile 6713–6964）

目录内文件：`Model.xml`、`Model.bmp`（训练图，保存的是正式值 m_ImageTrain）、`Mask.bmp`（掩膜启用且有效才写）、`Model.ptq`（粗定位=几何时）或 `Model.pts`（=区域时）；无粗定位则没有模板文件。（函数注释写的 ModelImage.bmp / Pattern.ptq 是旧名，以代码为准。）

Model.xml 结构（UTF-8，元素名区分大小写，浮点 `%f` 六位小数，布尔/枚举 `%d`）：
- `Config` / `ToolType`=103
- `CamParam` / `CamHeight`、`CamWidth`
- `TrainDataParam`：ImageChannel、BaseRoughSearchToolIndex、CoarseScale、Accuracy、AngleLow、AngleHigh、CycleNumber、Grau、NoiseThre、LengthThre、MaskEnable、LineParaSame（恒写 0，读入也强制 0）、`LineTrainData_0/1`{LineContrastThre、LineFilterHalfWidth、LineOutPointNum、edgePropertyLine、LineSortByScore、LineEnableDualEdge、LineFitPointIndex、m_bEnableJudgeGrayForward、m_nJudgeGrayForwardLow、m_nJudgeGrayForwardHigh、m_nRangeStartForward、m_nRangeLengthForward}
- `TrainGuiParam`：`PatternTrainRect`{OriginX,OriginY,SizeX,SizeY}、`QuickTrainAffineRect`{CenterX,CenterY,XLength,YLength,XRotation,Skew}（角度为**弧度**）、`SearchRect`{OriginX..SizeY}、`ModelPoint`{CenterX,CenterY,ModelPointVisible}、`LineTrainGUI_0/1`{LineCaliperNum、LineStartX/Y、LineEndX/Y、LineCaliperProjectLen、LineCaliperSearchLen、LineCaliperSearchRotation(弧度)、LineCaliperVisible、LineEnableMask、`MaskParam`{MaskDataNum、MaskData0..、EnableMaskDataNum、EnableMaskData0..}}、`GrayTrainAffineRect`{`GrayRect_00`{CenterX..Skew}}
- `SearchDataParam`：SearchNum、EnableSharpScore、SharpThre、AcceptScore、AngleLow、AngleHigh、SizeLow、SizeHigh、CoordSortEnable、CoordSortMethod、CoordSortOrderX、CoordSortOrderY、CoordSortGap、CornerAngle、CornerAngleReal、CornerAngleRange、LineAngleMode、CornerSearchAngle、`GrayRectPara`{GrayParaSame、LogicIndex、EnableGray、`Para_00`{MeanRange、MeanInvert、MinMean、MaxMean、StdRange、StdInvert、MinStd、MaxStd}、FilterMode、FilterHalfWidth、FilterEnable}
- `SearchGuiParam`：`LineSearchGui_0/1`{LineShowFitPoint、LineSearchShowMode}
- `TrainResult`：ModelX、ModelY、Sharpness、`LineTrainResult_0/1`{LineStartX/Y、LineEndX/Y}

加载规则：几乎所有键缺失都直接失败；可缺省的有：5 个灰度管控键（不报错，但取值见疑点）、`GrayTrainAffineRect`（缺则返回 TRUE）、`GrayRectPara`（缺则返回 TRUE）、`Para_00`（缺则返回 TRUE）、Filter 三键（缺则 FALSE/0/1）。加载成功后 tmp 与正式值同时赋值，**Quick、Pattern、Line、Gray 四个训练标志全部置真**（6953–6957）。

### 12. GUI 与分辨率适配（只列影响行为的）

- 页签可见性（2242–2290）：−1/0 页签按粗定位类型显示几何框或区域框 + 参考点 + 搜索框；1 显示两条找线框；2 只显示灰度框 [0][0]。
- 找线框启用掩膜时多一个 eGuiDOFMask 自由度（2317–2324）。
- `SetGuiByCam(W,H)`（7339–7389）：新旧分辨率**任一维差值 < 10** 就不缩放；否则所有训练图元按 x·W/W₀、y·H/H₀ 缩放，参考点高度与卡尺投影/搜索长度按宽度比例缩放；最后更新 m_CamWidth/H。只改 GUI 控件，不直接改参数（要等 UpdateTrainGuiData(true)）。

### 13. DM 读码工具（仅头文件）

- 训练数据：与角定位相同的粗定位参数 + `FindDMCodePara m_FindDMCodePara`（Include/svCodeDM.h:16：解码方法、全局采样级别、DM 类型、镜像、极性、最大码数、最小/最大模块尺寸、等待时间等）。
- 训练 GUI：PatternTrainRect、QuickTrainAffineRect、SearchRect、**TrainCodeRect（DM 搜索区域）**、ModelPoint、**Aux0ModelPoint（第二参考点）**、各可见性开关（缺省：参考点可见、第二参考点不可见、训练框/搜索框/几何轮廓可见）。
- 搜索数据：粗定位那组（SearchNum=1、AcceptScore=0.8、±5°、尺度 1~1、排序 Gap 64）+ 一组码结果排序（`*Code` 后缀：开关、方法 eCoordXOnly、X/Y 升序、Gap 64）。
- 搜索 GUI：结果框、参考点、码多边形、码文字、码圆圈，缺省全可见。
- 训练结果：ModelX/Y、SecondModelX/Y、Sharpness=1.0。
- 成员：`scDMCodeTool m_DMCodeTool`；码结果图元数组按 `DmCodeTool_MaxResultNum=20` 分配，圆圈 [20][4]（推断为每个码 4 个角）；训练标志多一个 `m_bCodeTrainOK`（注释写"固定位置工具"）。私有流程：QuickToolTrain/PatternToolTrain/BaseToolTrain/CodeToolTrain，BaseQuick/BasePattern/BaseCodeToolSearch（生产），Quick/Pattern/Base/CodeToolSearch（页签预览）。实际行为看 BaseRoughDMCodeReadTool.cpp 的分片笔记。

## 接口与调用关系

本范围调用（均为 sv* 库或基类，实现不在仓库源码中）：
- `scQuickSearchTool`：SetGranularity / SetNoiseThre / SetLengthThre / Train / GetModelOrigin / SetNumToFind / SetAcceptThreshold / SetDofZoneRotate / SetDofNominalSize / SetDofZoneSize / Execute / GetResultNum / GetResult→`scQuickSearchResult`{GetPosition, GetRotate, GetScore, MatchRegion, m_MatchRect} / SortByCoordXY / GetTrainFeatures(FullImage) / GetTrainModelImage / GetTrainRectRegion / Load|SaveTrainModelFromBinaryFile(.ptq)。
- `scPatternSearchRot`：SetDofRotateCycle / SetAccuracy / SetCoarsestScale / SetDofNominalRotate / SetDofZoneRotate / Train / GetPatternOrigin / SetAcceptNum / SetAcceptScore / Execute / GetResult→`scPatternSearchRotResult` / SortByCoordXY / GetPatternImage / *BinaryFile(.pts)。
- 找线工具 `m_FindLineTool[2]`：SetCaliperNum / SetCaliperMasked / SetCaliperParams / SetStartXYEndXY / GetStartXYEndXY / SetOutLineNum(n, eRansacRobust) / SetFitPointIndex / EnableCaliperSortByScore / EnableJudgeGrayForward / SetCaliperProperty（3 参、4 参两种）/ GetCaliperProperty / Execute / GetFitData / GetUsed。
- 几何与统计：`sfInterSectLineLine`、`sfAngleLine2Line`、`sfHistogram`、`scHistoStats`、`scImageSharpness::Execute`、`scDIB`（读写 bmp）。
- 基类 CBaseSearchTool：`GetProcessImage`（彩色转灰）、`CreateGUID`、`GetResultErrNumber`、`m_iLanguage`、`m_CamWidth/m_CamHeight`、`m_nBaseSearchToolIndex`。

调用本范围：
- 工厂：vsBaseVisionAlign.cpp:41267 `new CBaseRoughCornerSearchTool`；41384 拷贝构造克隆；41318/41446 对应 DM 工具。
- 调试/运行对话框：DlgSearch.cpp:3397 对 103 号工具调用两参 `Search(m_imageInput, m_imageResult)` 以便显示预处理图；其他工具用单参版；执行前置 `m_nBaseSearchToolIndex=-1`（DlgSearch.cpp:1123、1285、3370、3522、3714）。
- 页签切换：DlgBaseRoughCornerSearchTool.cpp:434/525/561/596/809… 把 m_nBaseSearchToolIndex 置 0/1/2；877/996 调 IsTrained。

## 复刻要点

1. **生产结果语义**：主点 = 两条拟合直线的交点（不是粗定位点）；辅助点 0/1 = 各自"首末参与拟合点"的中点；分数 = 粗定位分数（无粗定位时 1.0）；角度按 `CornerSearchAngle` 三选一，单位度。线 0 用 SignedNormMod180、线 1 用 NormMod180，这个不对称要照搬。
2. **找线框跟随**：p' = R(θ)(p − o) + r，θ 取粗定位旋转（弧度），o 为训练时模板原点，r 为匹配位置；不乘尺度；卡尺搜索方向参数原样传。灰度框三个角点用同一变换。
3. **角度 DOF 来源不同**：几何定位的旋转范围来自**搜索参数**，区域定位来自**训练参数**（训练时写死，改搜索角度不起作用）；几何定位尺度 Zone(SizeLow, SizeHigh, 5)，区域定位不设尺度。
4. **候选与失败**：最多 50 个候选逐个处理，任一候选找线/辅助点/夹角/交点失败**立即整体返回 false**，不会退到下一个候选；之前成功候选的结果仍留在结果数组里。清晰度不合格只跳过该候选。带灰度版本只看第 1 个候选。
5. **夹角模式**：模式 0 是判定（|Real−φ| ≥ Range 判 NG，Range=0 时开启即必 NG）；模式 1/2 不判定，而是把线 0/线 1 绕自身辅助点转到标称夹角，再求交点。
6. **辅助点算法**按卡尺顺序取首末 used 点求中点，别用拟合线中点替代，否则数值对不上。
7. **预处理滤波**：ROI = 变换后找线框外接矩形；最大/最小/max−min 方窗 (2h+1)²；逐线串行叠加在同一幅图上。若要逐像素对齐 BetterVision，需连同疑点 3 的边界行为一起复刻；否则以标准形态学实现并记录差异。
8. **灰度判定**：均值、标准差都是闭区间；只用一个区域；NG 时不找线直接 false。
9. **错误码**原样保留（见 §9），−31−j 的 j 从 0 起。
10. **XML 键名、嵌套、弧度单位**原样，便于直接读 BetterVision 模型目录（Model.xml + Model.bmp + Mask.bmp + .ptq/.pts）；.ptq/.pts 是 sv 库二进制格式，Quartz 无法复用，需要用 Model.bmp + 训练框重新训练 HALCON 模板。
11. 搜索时混用 tmp 参数与正式参数：几何位置用正式 `m_TrainGuiParam`，搜索阈值、灰度管控、滤波、彩色转灰通道用 `m_tmp*`。运行态加载后两者相同，复刻时统一用一份即可。

## 疑点与缺陷

1. **灰度管控键缺失时取到脏值**（279–307）：`FindElem` 失败后照样 `GetElemData()`，读到的是"当前元素"（大概率是上一个找到的 LineFitPointIndex）的数据。旧模型 FitPointIndex ≠ 0 时可能被误开灰度管控，且上下限相同。取决于 vcXMLConfigurator 语义（只有 DLL，未核实）。
2. **Filter 三键读取顺序与写入顺序相反**（937–942 写 Mode、HalfWidth、Enable；1200–1229 读 Enable、Mode、HalfWidth）。若 FindElem 只向后查找（这些加载函数都严格按写入顺序读，说明是这样），读到 FilterEnable 后再找 FilterMode、FilterHalfWidth 都会失败，重载后滤波模式恒为 0、半宽恒为 1。
3. **滤波器滑窗初始化条件错**（8341、8478、8618）：只有 `nCol == h`（ROI 从 x=0 开始）才完整填窗口；否则每行前 2h 个输出像素用的是上一行残留（首行是未初始化内存 / 初值 255）的列值。最大值滤波的结果取自整个 pHistogram，与 pColMax 无关（pColMax 白算）。
4. **cpImage 拷贝语义不明**：`tmpImage(ImageSearch)`、`imageOutput = imageInput` 如果是浅拷贝，滤波会原地改写输入图（读写同一缓冲），训练时甚至改写训练图并被存成 Model.bmp。vpImage.h 同时提供拷贝构造和显式 `Clone`，暗示 operator= 可能是共享。
5. **滤波在 _WithGray 版本对 8 位图无效**：这三个版本在非彩色图时用 `ImageSearch` 而不是滤波后的 `tmpImage` 找线（5353–5360、5824–5831、6198–6205），与无灰度版本行为不一致。
6. LineToolInspectSearch（页签 3）不调用滤波，也不设置灰度管控；LineToolSearch（页签 1）也不设置灰度管控——沿用上一次的状态。
7. 每次搜索、每条线都写一张 BMP 到 VSLog（7926–7928），生产节拍里有磁盘 I/O；写失败也不报错。
8. `GetResultErrInfo` 的 −22 分支缺 `break`（8174–8176、8238–8240），文案会拼上 −23 的文字。
9. `IsTrained()` 对页签 −1 返回 false（3272–3275）；运行态若有人据此判断"未训练"会误判（目前只有对话框在页签 0 下调用）。
10. 结果为空却没置错误码：带灰度版本第 1 个候选被清晰度过滤后返回 false，错误码仍是 0；无灰度版本所有候选都被过滤时同样如此。
11. `SetGuiByCam` 用 `||`：宽或高任一变化 < 10 就整体不缩放（7342），应为 `&&`。
12. `LineCornerInspect` 用 `abs()` 处理 double（8045）；若解析到整型 `abs` 会截断（MSVC 下 `<cmath>` 有 double 重载，大概率正确）。默认 Range=0 时开启夹角检测必失败。
13. `m_bMeanInvert` / `m_bStdInvert`、`m_bGrayParaSame` 存盘但无效；`m_bLineParaSame` 写死 0。
14. 粗定位找到缩放（Size≠1）时找线框不缩放；`m_dLineStart/End` 训练结果不参与搜索。
15. GrayRectPara 中缺 `Para_00` 时函数在子元素内部 `return TRUE` 而未 `LeaveElem`（1131–1134），调用方随后只退一层，可能导致后续 `SearchGuiParam` 找不到、整个加载失败。
16. 内层 `for (int i…)` 遮蔽外层候选循环变量 i（5158、5634）；无害但易误读。
17. 拟合点图元数组每线 4096 个，50 个候选 × 卡尺数超过 4096 时越界（7998–8000，靠指针算术）。
18. 拷贝构造/赋值只在 Quick 或 Pattern 训练成功时复制对应模型对象（1864–1887），无粗定位模式（index 2）不复制，符合预期；但 Line 训练状态 m_bLineTrainOK 复制了，m_FindLineTool 对象不复制（每次搜索都会重新配置，所以无影响）。
19. DM 头文件：拷贝构造参数名写成 `cQuickSearchTool`（复制粘贴痕迹，219–220）。
