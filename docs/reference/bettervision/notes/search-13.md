# search-13 粗定位+精定位拾取工具 CBaseRoughSpeciPickSearchTool（第 2/2 段：结果 GUI、错误码、「仅粗定位+第二参考点」搜索与双吸头分配）

> 范围：`VisionASM10/BaseRoughSpeciPickSearchTool.cpp` 第 10959–11904 行（已逐行读完）。
> 为读懂本段，另查了头文件 `BaseRoughSpeciPickSearchTool.h`（全文 1–662）、`BaseSearchTool.h:45-47,185-252`、本文件的路由 `Search()` 9436–9537、训练函数中 `m_dSecondModelX` 的来源（3567–3575、3712–3720）、下游消费方 `vsXYDVisionAlign_Liande.cpp:8080-8229` 与 `VisionAlignGui.cpp:2973-3007`。这些仅作上下文，不属于本分片的覆盖证明。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `CBaseRoughSpeciPickSearchTool::ShowSearchResultCross` | 10943–10979（本分片覆盖 10959–10979 尾段） | 画粗定位结果参考点十字（绿色），按 `bShowHand`、`m_nBaseSearchToolIndex` 决定是否显示坐标标签 |
| `CBaseRoughSpeciPickSearchTool::ShowSearchResultCross1` | 10981–11013 | 画「检查工具 1」（第二套粗定位）结果十字，标签恒显示 |
| `CBaseRoughSpeciPickSearchTool::ShowSearchResultLineCross` | 11015–11058 | 画找线交点十字；标签序号按 `m_nCornerResult` 每结果 4 个或 2 个折算 |
| `CBaseRoughSpeciPickSearchTool::ShowSearchResultLine` | 11060–11084 | 把第 nLineIndex 条找线结果画成无限长直线 |
| `CBaseRoughSpeciPickSearchTool::ShowSearchResultLineSeg` | 11086–11110 | 把第 nLineIndex 条找线结果画成线段 |
| `CBaseRoughSpeciPickSearchTool::ShowFindLineFitPoint` | 11112–11148 | 画找线拟合点：参与拟合 = OK 色，被剔除 = NG 色 |
| `CBaseRoughSpeciPickSearchTool::GetResultErrInfo` | 11150–11290 | 错误码 → 中/英文错误文本 |
| `CBaseRoughSpeciPickSearchTool::PosInSearchHandRect` | 11292–11304 | 点是否严格落在轴对齐矩形内部（开区间） |
| `CBaseRoughSpeciPickSearchTool::BaseQuickToolSearch_NoRect` | 11306–11590 | 几何（Quick）粗定位 + 第二参考点 + 双吸头分配，不做找线精定位 |
| `CBaseRoughSpeciPickSearchTool::BasePatternToolSearch_NoRect` | 11592–11854 | 区域（Pattern）粗定位 + 第二参考点 + 双吸头分配，不做找线精定位 |
| `CBaseRoughSpeciPickSearchTool::ShowSearchResultAux0Cross` | 11856–11879 | 画第二参考点十字（绿色，带标签） |
| `CBaseRoughSpeciPickSearchTool::ShowSearchResulHandCross` | 11881–11904 | 画吸头 1/2 的取料点十字（红色，标签 `Hand%d`） |
| 相关定义（上下文）`MAXRESNUM = 50` | BaseSearchTool.h:45 | 粗定位最大结果数，也是各 GUI 数组容量 |
| 相关定义 `BASE_RECT_LINE_TOOL_NUM = 4` | BaseSearchTool.h:47 | 找线工具条数 |
| 相关定义 `CSearchResult`（tagSearchResult） | BaseSearchTool.h:194–252 | 搜索结果结构，含 `m_nResultPickIndex`、`m_vdHandPickPosX/Y[2]`、`m_vdAuxiliaryPosX/Y/Angle[4]` |
| 相关定义 训练 GUI 参数中的双吸头字段 | .h:144–160，缺省 186–199 | `m_Aux0ModelPoint`、`m_Hand1/2SearchRect`、`m_Search1/2HideRect`、`m_bDoublePick`、`m_bSearchShield*`、`m_bEnableRect` |
| 相关定义 搜索 Data 参数 | .h:215–231，缺省 261–277 | 个数、分数、角度、缩放、清晰度、坐标排序、`m_nCornerResult` |
| 相关定义 训练结果 `m_dSharpness`、`m_dSecondModelX/Y` | .h:370、385–386，缺省 392、405–406 | 模板清晰度基准、第二参考点（训练图像坐标） |
| 相关定义 结果 GUI 数组 | .h:636–658 | 各种结果图元的指针向量与定长对象池 |

## 工作原理

### 1. 路由：什么时候走 `_NoRect`

`Search()`（9436–9537）先 `ClearResult()`、`m_nResultErrNumber = 0`，再按 `m_nBaseSearchToolIndex`（基类成员，BaseSearchTool.h:265，= 对话框 Tab 索引）分派。`-1`（主工具页）分支：

1. 若 `m_tmpTrainGuiParam.m_bEnableRect`（缺省 true，.h:199）：`m_nBaseRoughSearchToolIndex` 为 0 → `BaseQuickToolSearch`，为 1 → `BasePatternToolSearch`（矩形定位：粗定位 + 4 条找线精定位，见上一分片）。（9445–9456）
2. 否则若 `m_tmpTrainGuiParam.m_bAux0ModelPointVisible`（缺省 false，.h:188）：0 → `BaseQuickToolSearch_NoRect`，1 → `BasePatternToolSearch_NoRect`。注释写明「20240628 wm 增加只有粗定位+第二参考点的方式」。（9458–9470）
3. 两者都不满足 → `break` 后 `return false`，错误码保持 0（9537）。

即 `_NoRect` = **只做模板粗定位，不找线**；第二参考点由模板位姿刚体变换推出，供下游「两点（多 Mark）」计算角度。

### 2. `BaseQuickToolSearch_NoRect`（11306–11590）完整步骤

| 步 | 动作 | 失败时 `m_nResultErrNumber` | 行 |
|---|---|---|---|
| 0 | `m_bQuickTrainOK` 为假 | −2（几何训练未成功） | 11308–11312 |
| 1 | `SetNumToFind(m_nSearchNum)` | −1 | 11315–11319 |
| 2 | `SetAcceptThreshold(m_dAcceptScore)` | −1 | 11322–11326 |
| 3 | `SetDofZoneRotate(scDegree(m_dAngleLow), scDegree(m_dAngleHigh), scDegree(360))`（搜索参数里的角度，单位度，周期 360°） | −1 | 11329–11333 |
| 4 | `SetDofNominalSize(1.0)` | −1 | 11336–11340 |
| 5 | `SetDofZoneSize(m_dSizeLow, m_dSizeHigh, 5)`（第三参数恒 5） | −1 | 11343–11347 |
| 6 | 若 `ImageSearch.PixelSize() != 1`（彩色）：建同尺寸 `epGray8` 缓冲，`GetProcessImage(&m_tmpTrainDataParam, …)` 转灰度 | −1 | 11353–11368 |
| 7 | `Execute(image, m_TrainGuiParam.m_SearchRect)`（注意用**已提交**的训练 GUI 参数里的搜索框） | −1 | 11372–11386 |
| 8 | `GetResultNum() <= 0` | −1 | 11388–11393 |
| 9 | 若 `m_bCoordSortEnable`：`SortByCoordXY(m_dCoordSortGap, m_nCoordSortMethod, m_nCoordSortOrderX, m_nCoordSortOrderY)` | — | 11396–11399 |
| 10 | 逐个结果循环 `i < nResultNum && i < MAXRESNUM(50)`：清晰度过滤、第二参考点、吸头分配、写结果 | — | 11407–11573 |
| 11 | `m_SearchResultArray` 为空 → `return false`（**不设错误码**） | 保持 0 | 11581–11584 |
| 12 | 提交 `m_SearchDataParam = m_tmpSearchDataParam; m_SearchGuiParam = m_tmpSearchGuiParam;` 返回 `bRet`（=true） | — | 11586–11589 |

与带矩形版 `BaseQuickToolSearch`（6216 起）相比：参数设置逐字相同（6231–6263），只少了 `m_bLineTrainOK`→−36 的检查（6224–6228）和后续找线/求交步骤。

### 3. `BasePatternToolSearch_NoRect`（11592–11854）与 Quick 版的差异

- 未训练：`m_bPatternTrainOK` 假 → **−12**（11594–11598）。
- 只设 `SetAcceptNum(m_nSearchNum)`（11601）与 `SetAcceptScore(m_dAcceptScore)`（11608），失败均 **−11**；**搜索时不设角度/缩放**。角度范围来自训练期 `PatternToolTrain`：`SetDofRotateCycle(m_nCycleNumber)`、`SetAccuracy(m_Accuracy)`、`SetCoarsestScale(m_CoarseScale)`，训练 Data 的 `m_dAngleLow==m_dAngleHigh`（差 < DBL_EPSILON）时 `SetDofNominalRotate`，否则 `SetDofZoneRotate(low, high, 360°)`（3598–3627，上下文）。训练 Data 缺省角度 ±10°（.h:59–60），搜索 Data 缺省 ±5°（.h:266–267，只对 Quick 生效）。
- 灰度化失败、`Execute` 失败、结果数 ≤ 0 → −11（11626–11656）。
- 其余循环体（清晰度、第二参考点、双吸头、写结果、提交参数）与 Quick 版逐行同构（11669–11853），结果类型为 `scPatternSearchRotResult`，模板原点用 `GetPatternOrigin`。

### 4. 每个候选结果的计算

**(a) 清晰度过滤**（11418–11441 / 11680–11703）：仅当 `m_bEnableSharpness`（缺省 false）。
`scImageSharpness::Execute(img, result.m_MatchRect, s)` 成功时取归一化清晰度

  s' = s / S_train，S_train = `m_TrainResult.m_dSharpness`（训练时对模板区域同样算出，失败记 1；3556–3563、3700–3707）

若 s' < `m_dSharpThre`（缺省 0.5）→ `continue`：该候选**直接丢弃**，不进结果数组、不画图、不参与吸头分配。`Execute` 本身失败则不过滤。灰度化过的图用灰度图算。

**(b) 第二参考点（Aux0）**（11444–11453 / 11706–11715）：设

- p = `GetPosition()`（搜索图上模板参考点位置，像素）
- O = `GetModelOrigin()` / `GetPatternOrigin()`（训练图上的模板原点，= 训练时传入的 `m_ModelPoint`，3514–3526）
- θ = `scRadian(GetRotate()).ToDouble()`（弧度）
- S = (`m_TrainResult.m_dSecondModelX`, `m_dSecondModelY`) = 训练 GUI 里拖的 `m_Aux0ModelPoint`（训练图像坐标，3573–3574、3718–3719）

则平移 T = p − R(θ)·O，第二参考点 A = R(θ)·S + T，即

  A = p + R(θ)·(S − O)，R(θ) = [[cosθ, −sinθ],[sinθ, cosθ]]

**不乘缩放因子**（即使 `SetDofZoneSize` 允许 ≠1 的缩放，A 仍按刚体变换算）。

**(c) 写入 `CSearchResult`**（11458–11471 / 11720–11733）：

| 字段 | 值 | 单位 |
|---|---|---|
| `m_dPosX/Y` | p（模板参考点，不是匹配框中心） | 像素 |
| `m_dAngle` | `GetRotate().ToDouble()`（`GetRotate` 返回度制对象，故直接取即为度） | 度 |
| `m_dScore` | `GetScore()` | 0–1 |
| `m_vdAuxiliaryPosX/Y[0]` | A，**仅当 `m_TrainGuiParam.m_bAux0ModelPointVisible`**（已提交参数） | 像素 |
| `m_vdAuxiliaryAngle[0]` | 不写，保持构造时的 0 | — |
| `m_vTrainSearchRect` | push_back 一个 `CResultSearchRect{ m_searchRect = MatchRegion() }` | — |
| `m_nResultPickIndex` | 每轮先置 −1，被吸头选中时改为 1 或 2 | — |
| `m_vdHandPickPosX/Y[0..1]` | 每轮先清 0，被吸头 1/2 选中时写匹配框中心 | 像素 |

随后画图：匹配框（`ShowSearchResultRect`）、参考点十字、第二参考点十字（11474–11478 / 11736–11740）。

### 5. 双吸头取料分配（`m_tmpTrainGuiParam.m_bDoublePick`，缺省 true）

在循环外置 `hand1flag = hand2flag = false`（11404–11405）。对**排序后**的每个保留下来的候选，令 c = `MatchRegion().GetCenter()`（匹配仿射框中心，不是模板参考点）：

```
若 c ∈ Hand1SearchRect（开区间） 且 !hand1flag:
    若 m_bSearchShieldHand1 且 c ∈ Search1HideRect（开区间）: 什么都不做（hand1flag 仍为 false，后面的候选还能被吸头 1 选）
    否则: hand1flag=true; m_nResultPickIndex=1; HandPickPos[0]=c; 画红色 Hand1 十字
若 c ∈ Hand2SearchRect 且 !hand2flag:      （独立判断，不是 else）
    同上，屏蔽框为 Search2HideRect；选中则 m_nResultPickIndex=2; HandPickPos[1]=c
无论是否被选中，该候选都 push 进 m_SearchResultArray
```
（11480–11571 / 11742–11834）

要点：
- **先到先得**：每个吸头只取排序后第一个落在其区域内、且不在其屏蔽框内的候选。因此 `SortByCoordXY` 的设置直接决定取哪颗料。
- 屏蔽框只对**同号吸头**生效，判定点同样是匹配框中心（11486–11494）。
- 矩形判定全部是**严格不等式**：吸头框用 `UL.x < x < UR.x` 且 `UL.y < y < LL.y`（`PosInSearchHandRect`，11297–11300）；屏蔽框用 `UL.x < x < LR.x` 且 `UL.y < y < LR.y`（11492–11493）。落在边上算「不在框内」。
- 坐标系：四个 `scRect` 都是搜索图像素坐标（训练 GUI 中拖拽，.h:151–154）；GUI 中 `m_Hand1SearchRect` 等使用 `m_tmpTrainGuiParam`（未提交的临时参数），而搜索框用 `m_TrainGuiParam`（已提交）。
- 若一个候选同时落在两个吸头框里，两段都会执行：`m_nResultPickIndex` 最后为 **2**，`HandPickPos[0]` 与 `[1]` 都被写。

**下游怎么用**（上下文，`vsXYDVisionAlign_Liande.cpp:8080-8149`）：对扩展产品序号 `nExProductIndex` = 0 / 1，依次扫描结果，工具类型为 `eBaseRoughSpeciPickSearchTool` 时只接受 `m_nResultPickIndex == 1`（吸头 1）/ `== 2`（吸头 2）的第一个结果，其余 `continue`；然后取 `m_dPosX/Y/Angle` 作 Mark0，`eMultiMark_Mode1` 时取 `m_vdAuxiliaryPosX/Y/Angle[0]` 作 Mark1，`eMultiMark_Mode2` 时取沿角度方向 100 像素的虚拟点作 Mark1，其它模式报错。`m_vdHandPickPosX/Y` 只用于主界面画吸头十字（`VisionAlignGui.cpp:2973-3007`，以「X≠0 或 Y≠0」判有无）。也就是说，**对位用的是模板参考点 + 第二参考点，匹配框中心只用于「分给哪个吸头」与显示**。

### 6. 错误码与文本（`GetResultErrInfo`，11150–11290）

文本 = `"Err:%d"`（取 `GetResultErrNumber()`）**直接拼接**说明文字（无空格/冒号分隔）。`m_iLanguage`：0 英文，1 中文，其他值只返回 `"Err:%d"`。

| 码 | 英文 | 中文 | 本工具中何处产生 |
|---|---|---|---|
| −1 | Quick Search failed | 几何定位失败 | Quick 参数设置/执行/无结果 |
| −2 | Quick Train is NG | 几何训练未成功 | `!m_bQuickTrainOK` |
| −11 | Pattern Search failed | 区域定位失败 | Pattern 参数/执行/无结果 |
| −12 | Pattern Train is NG | 区域训练未成功 | `!m_bPatternTrainOK` |
| −21 | Rough Train is NG | 粗定位训练未成功 | 训练（他段） |
| −31…−34 | Find line1…4 failed | 找线1…4失败 | `-31 - j`（他段，如 6440、7466） |
| −35 | Find the intersection of line failed | 求交点失败 | 他段 |
| −36 | Line Train is NG | 找线训练未成功 | 他段（6226） |
| −41 | Quick Check Search failed | 几何检查定位失败 | 检查工具 1（4731 起） |
| −42 | Quick Check Train is NG | 几何检查训练未成功 | 同上 |
| −51 | Pattern Check Search failed | 区域检查定位失败 | 同上 |
| −52 | Pattern Check Train is NG | 区域检查训练未成功 | 同上 |
| 其它 | `" "`（一个空格） | `" "` | — |

`_NoRect` 只会产生 −1/−2（Quick）或 −11/−12（Pattern），或在「全部被清晰度过滤」时返回 false 而码为 0。

### 7. 结果 GUI 图元（显示规则，复刻界面时参考）

公共：图元取自定长对象池（`对象池 + 当前数量`），指针压入对应 `std::vector<scGuiGraphic*>`；提示键 `TipText = m_strKeyText + strLabel + 序号`；线宽 `m_nSearchGuiWidth`。

| 函数 | 颜色 | 形状 | 标签 | 池容量（.h） |
|---|---|---|---|---|
| `ShowSearchResultCross` | 绿 RGB(0,255,0) | 十字，`SetCenterExtent(pt, (40,40))` | `"%d:(X:%.1f;Y:%.1f)"`（序号从 1 起，坐标 1 位小数）；仅当 `!bShowHand && m_nBaseSearchToolIndex==0` 可见，`m_nBaseSearchToolIndex!=0` 时设了但隐藏，`bShowHand` 为真时不设标签（10959–10975） | `m_GuiSearchResultCross[50]` |
| `ShowSearchResultCross1` | 绿 | 同上 | 同格式，恒可见（原分支已注释，10997–11010） | `[50]` |
| `ShowSearchResultLineCross` | 绿 | 同上 | 序号 = `nCrossSize/4+1`（`m_nCornerResult==1`，每结果画 4 个角点）否则 `nCrossSize/2+1`（11032–11050） | `[50×4=200]` |
| `ShowSearchResultLine` | `m_SearchGUIColor` | 无限长直线 `LineSeg->GetLine()` | 无；键再加 `"_%d"` 线号 | `[4][50]` |
| `ShowSearchResultLineSeg` | `m_SearchGUIColor` | 线段 | 同上 | `[4][50]` |
| `ShowFindLineFitPoint` | 用 = `m_cLineColorOKFitPoint`（缺省黄 255,255,0），弃 = `m_cLineColorNGFitPoint`（缺省红 255,0,0） | `scGuiCoordCross`，旋转 45°，两臂长 13，无箭头无标尺 | 键 `"%s_FitPoint%d_%d"` | `[4][4096]` |
| `ShowSearchResultAux0Cross` | 绿 | 十字 40×40 | `"%d:(X:%.1f;Y:%.1f)"` 恒可见 | `[50]` |
| `ShowSearchResulHandCross` | 红 RGB(255,0,0) | 十字 40×40 | `"Hand%d:(X:%.1f;Y:%.1f)"`，%d 为吸头号 1/2 | `[50]`，但**按吸头号取下标**（只用 [1]、[2]） |

`ShowFindLineFitPoint` 数据源：`m_FindLineTool[n].GetUsed(bUsed)`（每点是否参与最终拟合）与 `GetFitData(points)`（所有卡尺边缘点），按下标一一对应（11118–11147）。

## 接口与调用关系

**本范围调用（sv* 算法库 / 基类）**
- `scQuickSearchTool`：`SetNumToFind`、`SetAcceptThreshold`、`SetDofZoneRotate`、`SetDofNominalSize`、`SetDofZoneSize`、`Execute(img, scRect)`、`GetResultNum`、`SortByCoordXY`、`GetResult(i)`→`scQuickSearchResult`（`GetPosition`、`GetRotate`、`GetScore`、`MatchRegion()`、成员 `m_MatchRect`）、`GetModelOrigin`。
- `scPatternSearchRot`：`SetAcceptNum`、`SetAcceptScore`、`Execute`、`GetResultNum`、`SortByCoordXY`、`GetResult(i)`→`scPatternSearchRotResult`、`GetPatternOrigin`。
- `scImageSharpness::Execute(img, rect, double&)`：清晰度。
- `scFindLine::GetUsed / GetFitData`：拟合点。
- 基类 `CBaseSearchTool::GetProcessImage`（彩色转灰度）、`GetResultErrNumber`、成员 `m_iLanguage`、`m_nBaseSearchToolIndex`。
- GUI：`scGuiCross`、`scGuiCoordCross`、`scGuiLine`、`scGuiLineSeg` 的 Set* 系列。

**谁调用本范围**
- `Search()` → `BaseQuickToolSearch_NoRect`（9463）、`BasePatternToolSearch_NoRect`（9468）。
- `ShowSearchResultCross` ← `QuickToolSearch` 4602、`PatternToolSearch` 4717、`BaseQuickToolSearch` 6379、`BasePatternToolSearch` 7406、`_NoRect` 11476/11738。
- `ShowSearchResultCross1` ← `QuickToolSearch1` 4856、`PatternToolSearch1` 4971、`ExeRoughQuickToolCheck` 9287、`ExeRoughPatternToolCheck` 9427。
- `ShowSearchResultLineCross` ← `LineToolSearch`（5769–6198）、`BaseQuickToolSearch`（6507–6980）、`BasePatternToolSearch`（7544–8018）、`BaseLineToolSearch`（8482–8956）。
- `ShowSearchResultLine/LineSeg` ← 5087–5088、5696–5697、7128–7237、7471–7472、8186–8291、8416–8417。
- `ShowFindLineFitPoint` ← 5098、5707、7130–7238、7482、8188–8292、8419。
- `PosInSearchHandRect`、`ShowSearchResulHandCross` ← `BaseQuickToolSearch`（7104–7220）、`BasePatternToolSearch`（8163–8274）、`_NoRect`。
- `ShowSearchResultAux0Cross` ← 仅 `_NoRect`（11478、11740）。
- `GetResultErrInfo`（虚函数）← 各工具对话框，如 `DlgBaseRoughSpeciPickSearchTool.cpp`、`DlgBaseBlobInspectTool.cpp:670` 等通过 `m_pSearchTool->GetResultErrInfo()`。
- 结果消费：`vsXYDVisionAlign_Liande.cpp:8102-8149`（按 `m_nResultPickIndex` 分吸头、取 Aux0 作第二 Mark）、`VisionAlignGui.cpp:2973-3007`（画吸头十字）。

## 复刻要点

1. **路由条件**：主页（index −1）上 `m_bEnableRect` 优先；关掉矩形定位且勾了第二参考点才走「仅粗定位」；两者都关时搜索直接失败且错误码 0。复刻时把这三态做成显式枚举，但保持「无错误码失败」这一外部表现（若要兼容日志/界面文本）。
2. **参数映射**：Quick 搜索时的角度 = 搜索参数 `m_dAngleLow/High`（度，周期 360°），缩放 = `m_dSizeLow/High`（标称 1.0，第三参数 5）；Pattern 搜索时角度在训练期固定（训练参数 `m_dAngleLow/High`，相等时为标称角）。缺省：个数 1、分数 0.8、角度 ±5°、缩放 1–1、清晰度阈值 0.5、排序间隔 64、排序方式 X-only 升序。
3. **第二参考点公式** A = p + R(θ)(S − O)，θ 取模板结果角度（度→弧度），**忽略缩放**；`m_dAngle` 输出单位是度；Aux 角度恒 0。
4. **清晰度过滤**用「搜索清晰度 / 训练清晰度」比值，严格小于阈值才丢弃；被丢的候选彻底消失（不占序号、不参与吸头分配）。
5. **吸头分配**：在坐标排序之后、按顺序先到先得；判定点是匹配框中心；吸头区/屏蔽区都是开区间；屏蔽命中只是跳过该候选、吸头仍可被后续候选占用；同一候选可同时被两吸头命中且最终 `PickIndex=2`。复刻时 PLC 侧的「吸头 1/2 有料/无料」判定依赖下游「找不到 PickIndex==k 的结果」，这一语义必须一致。
6. **结果坐标**：对位用 `m_dPosX/Y`（模板参考点）与 Aux0；`HandPickPos` 只显示。不要误把匹配框中心当对位点。
7. **结果数上限 50**（`MAXRESNUM`），超过的候选被截断（循环条件 `i < MAXRESNUM`）。
8. **错误码与文本**照表复刻，格式 `"Err:%d"+文本`，空格兜底；双语切换值 0/1。
9. **参数提交时机**：只有成功（结果数组非空）才把临时搜索参数提交为正式参数；失败时保持旧的正式参数。

## 疑点与缺陷

1. **`m_vTrainSearchRect` 逐个累积**（11401、11471 / 11663、11733）：`CSearchResult searchResult` 声明在循环外，每轮只重置吸头字段，`m_vTrainSearchRect.push_back` 却不清空，于是第 i 个结果带着前 i+1 个匹配框；下游 `VisionAlignGui.cpp:3010` 会把它们全部画出（重复叠画）。复刻时每个结果只放自己的框，但需知道原软件界面上的框数是累加的。
2. **Aux0 残值**：`m_vdAuxiliaryPosX/Y[0]` 只在 `m_TrainGuiParam.m_bAux0ModelPointVisible` 为真时写，循环外的对象不清零；而路由条件用的是 `m_tmpTrainGuiParam` 的同名标志。若两者不一致（改了未保存），结果会全为 0 或沿用上一结果。同理 `ShowSearchResultAux0Cross` 无条件调用。
3. **临时/正式参数混用**：搜索框、Aux 可见性取 `m_TrainGuiParam`，吸头区/屏蔽区/双取开关取 `m_tmpTrainGuiParam`，灰度化参数取 `m_tmpTrainDataParam`。
4. **全部被清晰度过滤时返回 false 但错误码为 0**（11581–11584），`GetResultErrInfo` 只输出 `"Err:0 "`。
5. **重叠吸头框**：同一候选同时落入两框时 `PickIndex` 被覆盖为 2，吸头 1 实际拿不到料（下游找不到 PickIndex==1），但 `HandPickPos[0]` 仍有值，界面会画 Hand1 十字——显示与实际分配不一致。
6. **`searchResult = searchResult;`** 自赋值（11500、11514、11544、11557 等）无意义，疑为从「取副本」改造遗留；被注释的 `continue` 和 `m_SearchResultArray_DoublePick`（11575–11579）说明早期设计是只保留被吸头选中的结果。
7. **内层变量遮蔽**：屏蔽判定里 `sc2Vector pos = matchRect.GetCenter()`（11487、11531）遮蔽了外层 `pos = GetPosition()`，语义正确但易误读。
8. **`ShowSearchResulHandCross` 按吸头号而非计数取对象池下标**（11891），同时键名用吸头号（11887），`nCrossSize` 变量算了却没用；多次搜索之间若不清空向量，会把同一对象指针重复压入。
9. **`ShowSearchResultLineCross` 序号折算**只区分 `m_nCornerResult==1`（4 点）与其它（按 2 点）；而 `m_nCornerResult` 为 2–6 时每结果只画 1 个点（5807、5823 等），标签序号会出现 1,1,2,2… 的错误编号（仅显示问题）。
10. **拟合点池 4096 无越界检查**（11126–11128）：卡尺数 × 结果数超过 4096 时写越界。
11. `PosInSearchHandRect` 使用 UL/UR/LL 三个角，默认 `scRect` 轴对齐无旋转；若矩形被翻转（宽高为负）判定恒假。
12. `GetResultErrInfo` 的英文分支注释（11161 等）与中文分支一致，无出入；`default` 语言分支为空，返回仅含 `"Err:%d"`。
