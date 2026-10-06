# search-14 搜索工具基类 + 几何定位(QuickSearch) / 区域定位(PatternSearch) / 二维码标定定位(DmCodeCalibrate)

范围：`VisionASM10/` 下 BaseSearchTool.h/.cpp、DmCodeCalibrate.h/.cpp、DmCodeCalibrateTool.h/.cpp、PatternSearchTool.h/.cpp、QuickSearchTool.h/.cpp，全部整文件读完（共 9073 行）。十个文件都在 VisionASM.vcxproj 中参与编译（vcxproj:174/319/320/337/338）。

文件简称：BST = BaseSearchTool，DCC = DmCodeCalibrate，DCT = DmCodeCalibrateTool，PST = PatternSearchTool，QST = QuickSearchTool。sv 库头（GBK）已转码到 `notes/_tmp/s14_*.txt` 备查。

## 覆盖清单

### BaseSearchTool.h（355 行）

| 名称 | 起止行 | 作用 |
|---|---|---|
| 宏 `MAXRESNUM`=50 / `BASE_CORNER_LINE_TOOL_NUM`=2 / `BASE_RECT_LINE_TOOL_NUM`=4 / `BASE_LINE_TOOL_NUM`=1 / `BASE_CIRCLE_TOOL_NUM`=1 / `BASE_GRAY_INSPECT_MAX_ROW/COL`=10 / `DmCodeTool_MaxResultNum`=20 / `VISIONPLUS_IMGPROC` | 45–54 | 结果上限、各基础工具内部找线/找圆个数、灰度检测网格上限；`VISIONPLUS_IMGPROC` 打开 QST 老模板兼容加载 |
| enum `CFixedPosMode`（eImageCenter=0, eAnyPoint） | 57–62 | 固定点类型 |
| enum `CSearchToolType` | 65–99 | 全部定位/检测工具的类型号（写入 Model.xml `ToolType`） |
| `tagBaseTrainDataParam` ctor/dtor/`GetSearchToolType`(纯虚) | 103–115 | 训练 Data 参数基类，唯一字段 `m_nImageChannel`=0 |
| `tagBaseTrainGuiParam` / `tagBaseSearchDataParam` / `tagBaseSearchGuiParam` / `tagBaseTrainResult`（各含纯虚 `GetSearchToolType` + 虚 dtor） | 118–147 | 其余四类参数基类，只承担类型标签 |
| `tagResultCircleSearchTool` ctor | 149–160 | 圆结果（圆心、半径） |
| `tagResultSearchRect` ctor | 162–173 | 结果仿射框，缺省中心 (-10000,-10000)、`m_bFindRect`=FALSE |
| 宏 `MaxResultLineNum`=8；`tagResultLine` ctor | 175–189 | 找线结果，`m_vLineX/Y` 预分配 8 |
| 宏 `MaxAuxiliarySearchResultNum`=4；`tagSearchResult` ctor | 193–252 | 统一搜索结果 `CSearchResult` |
| `CBaseSearchTool` 类声明（含内联默认实现：`SetTrainResultDisplay/1/2/3`、`GetTrainResultDisplay/1/2/3`、`SetMaskImage1`、`GetMaskImage1`、`SetTrainState`、`GetTrainResultImage1`、`SetTrainResult`、`GetResultErrInfo`，均返回 false/nullptr/空串） | 256–352 | 定位工具抽象接口 |

### BaseSearchTool.cpp（215 行）

| 函数 | 起止行 | 作用 |
|---|---|---|
| `CBaseSearchTool::CBaseSearchTool()` | 19–26 | 语言=1(中文)、错误号 0、相机 752×480、工具索引 -1 |
| `CBaseSearchTool::CBaseSearchTool(CBaseSearchTool&)` | 28–34 | 只拷工具索引与相机宽高 |
| `CBaseSearchTool::~CBaseSearchTool` | 36–39 | 空 |
| `CBaseSearchTool::GetSearchToolTypeFromFile` | 42–87 | 读 `<dir>\Model.xml` 的 `Config/ToolType` |
| `CBaseSearchTool::SaveSearchToolTypeToFile` | 90–136 | 建目录并写 ToolType=-1 的 Model.xml（无调用者） |
| `CBaseSearchTool::CreateGUID` | 139–147 | 生成 `{xxxxxxxx-…}` 作 GUI 关键字前缀 |
| `CBaseSearchTool::SetLanguage` | 149–156 | 0/1 之外忽略 |
| `CBaseSearchTool::GetResultErrNumber` | 157–160 | 返回 `m_nResultErrNumber` |
| `CBaseSearchTool::Search(img,out)` | 162–165 | 2025-05 新增双图接口，基类返回 false |
| `CBaseSearchTool::GetProcessImage` | 167–206 | 彩色转单通道（按 ImageChannel） |
| `CBaseSearchTool::LoadModelTrainPatternImage` | 208–211 | 基类返回 false |
| `CBaseSearchTool::GetResultNum_ForLianDeFalp` | 213–216 | 基类返回 0，仅拾取专用工具重写 |

### DmCodeCalibrate.h / .cpp（79 + 620 行）

| 函数 | 起止行 | 作用 |
|---|---|---|
| 类 `CDmCodeCalibrate` 声明 | h:9–78 | DM 码标定板辅助类（非 CBaseSearchTool 子类） |
| `CDmCodeCalibrate::CDmCodeCalibrate` | cpp:5–22 | 缺省 ROI：角点区 (0,0,752,480)，解码区 (25,25,702,430) |
| `CDmCodeCalibrate::~CDmCodeCalibrate` | 25–32 | 清结果 |
| `CDmCodeCalibrate::SetGuiGraphics` | 33–42 | 绑定外部 `CGuiGraphics` 图元池 |
| （注释掉）`SetGuiDisplay` | 43–54 | 旧 GUI 接口，死代码 |
| `CDmCodeCalibrate::ClearSearchResult` | 56–62 | 清角点/标号/码结果 |
| （注释掉）`ClearSearchGui` | 64–102 | 死代码 |
| `CDmCodeCalibrate::SetSearchValid` | 103–106 | 直接置有效标志 |
| `CDmCodeCalibrate::SetSearchImage` | 107–121 | 设图，空图报错 |
| （注释掉）`ShowGuiSearchResult` | 123–167 | 死代码 |
| `CDmCodeCalibrate::SetDmCodeParam` | 169–174 | 存 `scDMCodeParam` |
| `CDmCodeCalibrate::SearchDmCode` | 176–308 | 彩→灰后调 `scDMCodeCalibrate::Execute`，错误码转中文 |
| `CDmCodeCalibrate::UpdateSearchGuiData` | 310–357 | 第 1 个码多边形 + 角点十字写入图元池 |
| `CDmCodeCalibrate::UpdateSearchParam` | 359–378 | 下发角点/解码参数、取 ROI 并按图像尺寸缩放 |
| `CDmCodeCalibrate::SetRoiByImage` | 380–411 | ROI 按分辨率比例缩放 |
| `CDmCodeCalibrate::GetErrorString` | 413–416 | 错误文本 |
| `CDmCodeCalibrate::GetCornersNum` | 417–420 | 角点数 |
| `CDmCodeCalibrate::GetCornersImagePos` | 421–426 | 角点像素坐标 |
| `CDmCodeCalibrate::GetCornersLabelPos` | 427–432 | 角点板坐标（标号） |
| `CDmCodeCalibrate::GetDmCodeResult` | 434–444 | 第 1 个码结果 |
| `CDmCodeCalibrate::IsSearchValid` | 445–448 | 有效标志 |
| `CDmCodeCalibrate::RelatedTo` | 450–497 | 两次 DM 搜索求单应 + 公共角点 |
| `CDmCodeCalibrate::ClearRelationResult` | 498–502 | 清公共角点 |
| （注释掉）`ClearRelationGui` | 504–528 | 死代码 |
| `CDmCodeCalibrate::UpdateRelationGuiData` | 529–560 | 公共角点画坐标十字 |
| （注释掉）`ShowGuiRelationResult` | 561–593 | 死代码 |
| `CDmCodeCalibrate::VisionAlignLogRecord` | 595–620 | 追加写带时间戳日志 |

### DmCodeCalibrateTool.h / .cpp（214 + 1762 行）

| 函数 / 结构 | 起止行 | 作用 |
|---|---|---|
| `tagDmCodeCalibrateTrainDataParam` ctor/`GetSearchToolType` | h:10–22 | 无专有字段 |
| `tagDmCodeCalibrateTrainGuiParam` ctor/`GetSearchToolType` | h:25–45 | 二维码区、角点区两个 scRect + 可见/颜色/线宽 |
| `tagDmCodeCalibrateSearchDataParam` ctor/`GetSearchToolType` | h:48–61 | 内嵌 `scDMCodeParam` |
| `tagDmCodeCalibrateSearchGuiParam` ctor/`GetSearchToolType` | h:64–82 | 颜色/线宽/可见 |
| `tagDmCodeCalibrateTrainResult` ctor/`GetSearchToolType` | h:85–98 | 空 |
| 宏 `MAXCORNERSNUM`=500；类 `CDmCodeCalibrateTool` | h:101–213 | 角点十字图元上限 500 |
| `CDmCodeCalibrateTool()` | cpp:5–44 | 缺省 GUI 框 + GUID |
| `CDmCodeCalibrateTool(CDmCodeCalibrateTool&)` | 46–111 | 拷贝：拷正式参数，再用对方 tmp 参数 Set* |
| `operator=` | 112–185 | 同上，先清 GUI |
| `~CDmCodeCalibrateTool` | 186–191 | 清 GUI/结果 |
| `GetSearchToolType` | 193–196 | 返回 23 |
| `SetDisplay` / `GetDisplay` | 199–227 | 绑定显示控件 |
| `SetGuiKeyText` / `GetGuiKeyText` | 230–253 | GUI 关键字 |
| `ShowTrainGui` / `ShowTrainResultGui` / `ShowSearchResultGui` | 256–279 | 显示开关（训练结果界面不支持） |
| `UpdateTrainGuiDisplay` / `UpdateSearchResultGuiDisplay` / `UpdateGuiDisplay` | 282–346 | 图元挂入容器 |
| `Set/GetTrainDataParam`、`Set/GetTrainGuiParam` | 349–422 | 类型校验后读写 tmp |
| `Set/GetTrainImage`、`Set/GetMaskImage` | 425–454 | 读写 tmp 图 |
| `Train` | 457–461 | 直接置 trainOK（无训练） |
| `GetTrainResultImage` / `GetTrainResult` / `IsTrained` | 464–494 | — |
| `Set/GetSearchDataParam`、`Set/GetSearchGuiParam` | 497–570 | — |
| `Search` | 573–927 | 调 `scDMCodeCalibrate::Execute`，每个码一条结果 |
| `GetResultNum` / `GetResult` | 930–946 | — |
| `LoadModelTrainPatternImage` | 949–1069 | 校验类型后返回整幅 Model.bmp |
| `LoadModelFromFile` | 1072–1421 | 读 Model.xml + Model.bmp |
| `SaveModelToFile` | 1424–1568 | 写 Model.xml + Model.bmp |
| `UpdateTrainGuiData` / `UpdateSearchGuiData` | 1571–1618 | GUI↔tmp 参数 |
| `ClearGraphicsArray` / `ClearAllGui` / `ClearResult` | 1621–1653 | — |
| `SetGuiByCam` | 1655–1673 | 框随相机分辨率缩放 |
| `ClearTrainGui` / `ClearResultGui` | 1675–1709 | — |
| `GetPatternImage` / `RestoreTrainParam` / `RestoreSearchParam` | 1712–1734 | — |
| `SetLanguage` / `GetResultErrInfo` | 1736–1762 | 返回 `m_strError` |

### PatternSearchTool.h / .cpp（328 + 2409 行）

| 函数 / 结构 | 起止行 | 作用 |
|---|---|---|
| `tagPatternSearchTrainDataParam` ctor/`GetSearchToolType`（h:49–106 为注释掉的内联 Save/Load） | h:22–109 | 训练 Data 参数 |
| `tagPatternSearchTrainGuiParam` | h:112–135 | 训练框/参考点/搜索框 |
| `tagPatternSearchSearchDataParam` | h:138–164 | 搜索 Data 参数 |
| `tagPatternSearchGuiParam` | h:167–185 | 结果显示参数 |
| `tagPatternSearchTrainResult` | h:188–207 | 参考点 + 模板清晰度 |
| 类 `CPatternSearchTool` | h:212–325 | — |
| `CPatternSearchTrainDataParam::SaveModelToFile` / `LoadModelFromFile` | cpp:22–104 | 结构级 XML 读写（无调用者） |
| `CPatternSearchSearchDataParam::SaveModelToFile` / `LoadModelFromFile` | 106–176 | 同上（无调用者） |
| `CPatternSearchTool()` | 178–251 | 缺省值（部分取自库 getter） |
| `CPatternSearchTool(CPatternSearchTool&)` | 253–339 | 拷贝，训练成功则直接拷库对象 |
| `operator=` | 341–435 | 同上 |
| `~CPatternSearchTool` | 437–442 | — |
| `GetSearchToolType` | 445–448 | 返回 1 |
| `SetDisplay` / `GetDisplay` / `SetGuiKeyText` / `GetGuiKeyText` | 451–505 | — |
| `ShowTrainGui` / `ShowTrainResultGui` / `ShowSearchResultGui` | 508–531 | — |
| `UpdateTrainGuiDisplay` / `UpdateSearchResultGuiDisplay` / `UpdateGuiDisplay` | 534–608 | — |
| `Set/GetTrainDataParam`、`Set/GetTrainGuiParam` | 611–684 | — |
| `Set/GetTrainImage`、`SetMaskImage`、`GetMaskImage` | 687–722 | 掩模取自编辑控件 |
| `Train` | 725–908 | 区域(灰度相关)模板训练 |
| `GetTrainResultImage` / `GetTrainResult` / `IsTrained` | 911–946 | — |
| `Set/GetSearchDataParam`、`Set/GetSearchGuiParam` | 949–1022 | — |
| `Search` | 1025–1192 | 搜索 + 清晰度过滤 |
| `GetResultNum` / `GetResult` | 1195–1211 | — |
| `LoadModelTrainPatternImage` | 1214–1335 | 裁训练框子图 |
| `LoadModelFromFile` | 1338–1869 | 读 xml/bmp/mask/pts |
| `SaveModelToFile` | 1872–2109 | 写 xml/bmp/mask/pts |
| `UpdateTrainGuiData` / `UpdateSearchGuiData` | 2112–2162 | — |
| `UpdateDisplayEditMask` | 2165–2188 | 掩模编辑控件同步 |
| `ClearGraphicsArray` / `ClearAllGui` / `ClearResult` | 2191–2223 | — |
| `SetGuiByCam` | 2225–2249 | — |
| `ClearTrainGui` / `ClearResultGui` | 2251–2286 | — |
| `GetPatternImage` / `RestoreTrainParam` / `RestoreSearchParam` | 2289–2323 | — |
| `SetLanguage` / `GetResultErrInfo` | 2325–2410 | "Err:%d"+文字 |

### QuickSearchTool.h / .cpp（325 + 2766 行）

| 函数 / 结构 | 起止行 | 作用 |
|---|---|---|
| `tagQuickSearchTrainDataParam`（h:47–94 为注释掉的内联 Save/Load） | h:22–97 | 训练 Data 参数 |
| `tagQuickSearchTrainGuiParam` | h:100–124 | 仿射训练框/搜索框/参考点 |
| `tagQuickSearchSearchDataParam` | h:127–157 | 搜索参数 |
| `tagQuickSearchSearchGuiParam` | h:160–178 | — |
| `tagQuickSearchTrainResult` | h:181–199 | 参考点 + 清晰度 |
| 类 `CQuickSearchTool`（含未用成员 `ncount`） | h:204–322 | — |
| `CQuickSearchTrainDataParam::SaveModelToFile` / `LoadModelFromFile` | cpp:23–92 | 结构级读写（键 `MaskEnable2`，无调用者） |
| `CQuickSearchSearchDataParam::SaveModelToFile` / `LoadModelFromFile` | 94–184 | 同上 |
| `CQuickSearchTool()` | 186–267 | 缺省值取自库 getter |
| `CQuickSearchTool(CQuickSearchTool&)` | 269–447 | 拷贝：**重新训练**而非拷库对象 |
| `operator=` | 449–633 | 同上 |
| `~CQuickSearchTool` | 635–640 | — |
| `GetSearchToolType` | 643–646 | 返回 0 |
| `SetDisplay` / `SetTrainResultDisplay` / `GetDisplay` / `GetTrainResultDisplay` | 649–700 | 主显示 + 训练结果小窗 |
| `SetGuiKeyText` / `GetGuiKeyText` | 703–726 | — |
| `ShowTrainGui` / `ShowTrainResultGui` / `ShowSearchResultGui` | 729–752 | — |
| `UpdateTrainGuiDisplay` | 755–802 | 训练框 + 特征链（大图/小窗）显示 |
| `UpdateSearchResultGuiDisplay` / `UpdateGuiDisplay` | 805–866 | — |
| `Set/GetTrainDataParam`、`Set/GetTrainGuiParam` | 869–942 | — |
| `Set/GetTrainImage`、`SetMaskImage`、`GetMaskImage` | 945–980 | — |
| `Train` | 983–1168 | 几何(边缘特征)模板训练 |
| `GetTrainResultImage` / `GetTrainResult` / `IsTrained` | 1171–1206 | — |
| `Set/GetSearchDataParam`、`Set/GetSearchGuiParam` | 1209–1282 | — |
| `Search` | 1285–1470 | 角度/尺度自由度搜索 + 清晰度过滤 |
| `GetResultNum` / `GetResult` | 1473–1489 | — |
| `LoadModelTrainPatternImage` | 1492–1611 | 裁训练框外接轴对齐矩形 |
| `LoadModelFromFile` | 1614–2207 | 读 xml/bmp/mask/ptq（含老 ptq 兼容转换） |
| `SaveModelToFile` | 2210–2457 | 写 xml/bmp/mask/ptq |
| `UpdateTrainGuiData` / `UpdateSearchGuiData` | 2460–2513 | — |
| `UpdateDisplayEditMask` | 2516–2537 | — |
| `ClearGraphicsArray` / `ClearAllGui` / `ClearResult` | 2540–2572 | — |
| `SetGuiByCam` | 2574–2599 | — |
| `ClearTrainGui` / `ClearResultGui` | 2601–2643 | — |
| `GetPatternImage` / `RestoreTrainParam` / `RestoreSearchParam` | 2646–2681 | — |
| `SetLanguage` / `GetResultErrInfo` | 2682–2767 | — |

## 工作原理

### 1. 工具类型号（持久化，必须原样）

`CSearchToolType`（BST.h:65–99），写入每个模板目录 `Model.xml` 的 `<Config><ToolType>`：

| 值 | 枚举 | 含义 |
|---|---|---|
| -1 | eSearchToolUnknown | 未知 |
| 0 | eQuickSearchTool | 几何定位（本分片） |
| 1 | ePatternSearchTool | 区域定位（本分片） |
| 23 | eDmCodeCalibrateTool | 二维码定位（本分片） |
| 101–105 | eBaseRough{,Line,Corner,Circle,Rect}SearchTool | 基础粗定位 / 线 / 角 / 圆 / 矩形 |
| 106 | eBaseRoughSpeciPickSearchTool | 拾取专用工具 |
| 107 | eBaseRoughSecondSearchTool | 二次粗定位（2025-09） |
| 201 / 202 | 灰度检测 / Blob 检测 | — |
| 301 / 302 | 组合粗定位 / 角圆组合 | — |
| 401 | eBaseRoughGrayRectSearchTool | 灰度矩形 |
| 501 / 502 | DM / QR 读码 | — |

装载流程：`GetSearchToolTypeFromFile(dir)`（BST.cpp:42–87：目录不存在、xml 读失败、无 Config 都返回 -1；无 ToolType 也是 -1）→ `vcBaseVisionAlign::CreateSearchTool`（vsBaseVisionAlign.cpp:41245，按类型 new；0/1/23 在 41330–41345）→ `LoadModelFromFile(dir)`（vsBaseVisionAlign.cpp:50–60）。克隆走 `CloneSearchTool`（41360，0/1/23 在 41460–41478）→ 各类拷贝构造。实测运行配置里只有 101 与 301 两种 Model.xml（Bin/x64/VSConfig 下 16+2 份），本分片三种工具现场未用到。

### 2. 统一结果结构 `CSearchResult`（BST.h:194–252）

| 字段 | 缺省 | 含义 / 单位 |
|---|---|---|
| m_dPosX, m_dPosY | 0 | 主点像素坐标（模板参考点映射到搜索图后的位置） |
| m_dAngle | 0 | 旋转角，**度** |
| m_dScore | 0 | 相似度 0–1 |
| m_vdAuxiliaryPosX/Y/Angle | 4 个 0 | 辅助点（最多 4）；本分片三工具都不填 |
| m_nResultPickIndex | -1 | 拾取：1=给吸头 1，2=给吸头 2（由拾取专用工具填） |
| m_vdHandPickPosX/Y | 2 个 0 | 2024-07 加，取料爪坐标（两爪） |
| m_nEmptyProductNum / m_nEdgeProductNum / m_nCurProductNum | 0 | 空槽位数 / 搭边产品数 / 检出产品数（灰度矩形工具填） |
| m_resultCircleSearchTool, m_resultSearchRect, m_ResultLine | — | 单个圆/框/线结果 |
| m_vTrainSearchRect | 空 | 粗定位匹配框（Quick/Pattern 各 push 一个 MatchRegion） |
| m_vACFSearchRect, m_vCircleSearchResult, m_vLineSearchResult, m_vLineSegSearchResult | 空 | 供检测/找线工具显示 |
| m_vcodeDMResult / QR / VCR / 1D | 空 | 读码结果 |

双吸头分配的消费侧规则（实现方在拾取专用工具分片）：联得机型的拾取流程对扩展产品序号 0 只接受 `m_nResultPickIndex==1` 的结果，序号 1 只接受 `==2`，其余 `continue`；每个吸头取第一个匹配结果后置 `bHandValid` 即停止（vsXYDVisionAlign_Liande.cpp:8093–8123）。`GetResultNum_ForLianDeFalp` 的两处调用（同文件 11146/11168）已整体注释。

### 3. 参数五件套与“临时/正式”双缓冲（三工具一致）

每个工具有 TrainData / TrainGui / SearchData / SearchGui / TrainResult 五组参数，各有 `m_tmp*`（界面当前编辑值）与 `m_*`（已生效值）两份。对外 `Set*Param` 先校验 `GetSearchToolType()` 一致，再整体覆盖 tmp；`Get*GuiParam` 先 `UpdateTrain/SearchGuiData(true)` 从图元回读（如 PST.cpp:667–684）。提交规则：

- `Train()` 成功：tmp 训练三件（Data/Gui/Result）、训练图（掩模分支还有掩模图）提交为正式（QST.cpp:1094–1098、1154–1157；PST.cpp:838–842、895–898）。
- `Search()` 成功：只提交 SearchData/SearchGui（QST.cpp:1461–1462；PST.cpp:1183–1184）；DCT 例外，四组和训练图全提交（DCT.cpp:665–669）。
- `RestoreTrainParam/RestoreSearchParam`：正式回滚到 tmp（QST/PST 还把 `m_bDlgGUIMask` 置真，让掩模控件重新载图）。
- `LoadModelFromFile`：tmp 与正式同时赋值并置 trainOK。`SaveModelToFile`：只写**正式**值。

**关键时序**：Quick/Pattern 搜索用的是 `m_TrainGuiParam.m_SearchRect`（**正式**训练参数，QST.cpp:1358/1362、PST.cpp:1087/1091），所以界面上拖搜索框后必须重新训练才生效；搜索 Data 参数（个数、阈值、角度）却用 tmp 值，改完就生效。DCT 搜索前先 `UpdateTrainGuiData(TRUE)` 从图元取 tmp 框，用的是 tmp 框（DCT.cpp:575, 617–623）。

### 4. 彩色图预处理 `GetProcessImage`（BST.cpp:167–206）

`PixelSize()==1` 直接返回原图；否则按 `m_nImageChannel`：0→`GetGrayImage`（结构注释写 (R+G+B)/3，实际公式在 cpImage 库内，未见源码），1→R，2→G，3→B，其他→FALSE。调用方都先 `CreateImageBuffer(w,h,epGray8)` 再转换；训练时训练图与掩模图都按同一通道转换；搜索时转换失败记 `m_nResultErrNumber=-1` 返回 false（QST.cpp:1345–1349）。

### 5. 几何定位 CQuickSearchTool（ToolType 0，库 `scQuickSearchTool`）

**训练参数**（QST.h:22–38；工具构造时 Grau/Noise/TotalMag/Length 用库 getter 覆盖结构缺省，QST.cpp:238–242）：

| 字段 | XML 键 | 结构缺省 | 界面缺省/校验（DlgQuickSearchTool.cpp:30–40, 462–500） | 库调用 |
|---|---|---|---|---|
| m_dGrau 颗粒度 | Grau(%f) | 2.0 | 2.0，[1,19]；预设档 2/4/8 | SetGranularity |
| m_lNoiseThre 噪声阈值 | NoiseThre | 10 | 10，[1,255] | SetNoiseThre(unsigned char) |
| m_lTotalMag 梯度幅值和 | TotalMag | 200 | 500，≥0 | **未下发**（SetTotalGradMagThre 被注释，QST.cpp:1004–1008） |
| m_lLengthThre 轮廓长度阈值 | LengthThre | 20 | 20 | SetLengthThre |
| m_bMaskEnable | MaskEnable | false | — | 选择带掩模 Train 重载 |
| m_nImageChannel | ImageChannel | 0 | — | GetProcessImage |

训练步骤（QST.cpp:983–1168）：trainOK=false → 图元回读 → 依次 SetGranularity / SetNoiseThre / SetLengthThre（任一失败 errnum=-1）→ 掩模开启时从编辑控件取掩模图 → 彩色转灰 → `Train(image[,mask], TrainAffineRect, ModelPoint.x, ModelPoint.y)` → 成功后 `GetModelOrigin` 存 `m_dModelX/Y`，用 `scImageSharpness::Execute(img, TrainAffineRect.BoundingBox())` 算模板清晰度（库注释：0–1000，>80 算清晰；失败记 1）→ 提交；失败调用 `UpdateTrainGuiDisplay` 去掉旧特征链显示，errnum=-1。**训练不设角度**，角度只在搜索时下发。

**搜索参数**：SearchNum（≥1）、AcceptThre（0–1，工具缺省取库 `GetAcceptThreshold()`）、AngleLow/High（度，缺省 ±5）、SizeLow/High（缺省 1.0/1.0，界面限 [0.8,1.2] 且 low≤high）、EnableSharpScore（false）、SharpThre（0.5）。

搜索步骤（QST.cpp:1285–1470）：
1. 未训练 → errnum=-99，false。
2. errnum=0，清结果；`SetNumToFind(N)`、`SetAcceptThreshold(T)`、`SetDofZoneRotate(lo°, hi°, 360°)`、`SetDofNominalSize(1.0)`、`SetDofZoneSize(sLo, sHi, 5)`；任一失败 errnum=-1。
3. 彩色转灰后 `Execute(img, m_TrainGuiParam.m_SearchRect)`。返回 false → errnum=-1；`GetResultNum()<=0` → errnum=-1。
4. 取前 `min(n, 50)` 个结果（库内顺序，本层不排序）。启用清晰度时：在结果 `m_MatchRect`（轴对齐框）上算清晰度 S，令 r = S / S_train，若计算成功且 r < SharpThre 则丢弃该候选（计算失败的不过滤）。
5. 保留的写 `CSearchResult`：Pos=`GetPosition()`，Angle=`GetRotate()`（scDegree，度），Score=`GetScore()`，`m_vTrainSearchRect` 压入 `MatchRegion()`；GUI 标签格式 `"%d X:%.1f;Y:%.1f;D:%.3f;S:%.2f[;SS:%.2f]"`。
6. 全部被清晰度滤掉 → 返回 false，**errnum 仍为 0**。成功才提交搜索参数。

“粗→精”在这里是库内部的金字塔：颗粒度决定特征抽取尺度，库还有 `GranularityFine`、`EnableRefinement`、`EnableAlgoAccu` 等（svQuickSearch.h:57,177–186），本工具都没调用，用库缺省。无候补重试：失败即返回 false，由上层（工位流程）处理。

### 6. 区域定位 CPatternSearchTool（ToolType 1，库 `scPatternSearchRot`）

**训练参数**（PST.h:22–40；构造时 Accuracy/CoarseScale 取库 getter，PST.cpp:224–225）：

| 字段 | XML 键 | 缺省 | 说明 |
|---|---|---|---|
| m_CoarseScale | CoarseScale（int） | CoarseScale1 | 枚举值：1=原图、2=1/2、**3=1/4、4=1/8、5=1/16、6=1/32**（svDef.h:279–287），写入的是枚举整数 |
| m_Accuracy | Accuracy（int） | AccuracyFine | 1=VeryFine、2=Fine、4=Coarse（svDef.h:271–276） |
| m_dAngleLow/High | AngleLow/AngleHigh | -10/+10 度 | 训练时下发 |
| m_nCycleNumber | CycleNumber | 1 | 旋转对称周期，界面限 [1,8]（DlgPatternSearchTool.cpp:439–446） |
| m_bMaskEnable | MaskEnable | false | — |
| m_bDlgGUIMask | 不存 | true | 掩模控件同步标志 |

训练步骤（PST.cpp:725–908）：`SetDofRotateCycle(cycle)` → `SetAccuracy` → `SetCoarsestScale` → 角度：若 |lo−hi| < DBL_EPSILON 用 `SetDofNominalRotate(lo)`，否则 `SetDofZoneRotate(lo, hi, 360°)`（**角度必须在训练时设**，754–766）→ 掩模 → 转灰 → `Train(image[,mask], ModelPoint, &TrainRect)` → `GetPatternOrigin` 存参考点、`scImageSharpness` 在 TrainRect 上算清晰度 → 提交。任一步失败 errnum=-1。

**搜索参数**（PST.h:138–155）：SearchNum=1、AcceptThre=0.6、ConfusionThre=0.8、AcceptScore=0.8、EnableSharpScore=false、SharpThre=0.5。搜索时**只下发 AcceptScore**：`SetAcceptScore(s)` 在库内令 混淆阈值 = s、接受阈值 = 0.9·s（svPatternSearchRot.h:102）；`SetAcceptThreshold/SetConfusionThreshold` 两行已注释（PST.cpp:1043–1054），AcceptThre/ConfusionThre 只存不用。

搜索步骤（PST.cpp:1025–1192）：未训练 errnum=-99；`SetAcceptNum(N)`、`SetAcceptScore(s)` → 转灰 → `Execute(img, m_TrainGuiParam.m_SearchRect)` → 结果数≤0 errnum=-1 → 前 min(n,50) 个结果做与 Quick 相同的清晰度过滤（区域 = `m_MatchRect`）→ 写 Pos/Angle(度)/Score/MatchRegion → 全滤掉返回 false（errnum 0）。结果十字尺寸沿用训练参考点十字的 extent（1157）。

### 7. 二维码标定定位 CDmCodeCalibrateTool（ToolType 23，库 `scDMCodeCalibrate`）

用途：DM 码 + 棋盘格角点的标定板。工具本身“训练”只是置 `m_bTrainOK=true`（DCT.cpp:457–461）。

参数（`scDMCodeParam`，CBBInclude/vsBaseAlignTool.h:27–78）：`m_FindCornerPara`{GridSize=1, GridThre=16, OutputOutPoints=false}（svCodeCalibrate.h:19–31），`m_FindDMCodePara`{DecodeMethod=Default, MirrorMode=Both, PolarityMode=Both, MaxCodeNum=1, MinBarSize=20, MaxBarSize=500, WaitingTime=1000, SampleLevel=1, AppMode=Normal, Discrete=Continuous, Distortion=Close, Rectangle=Square, 另有弃用项}（svCodeDM.h:16–81），`m_bEnableReDecode`=false，两 ROI（解码区 (25,25,702,430)、角点区 (0,0,752,480)），`m_dImageWidth/Height`=752/480，`m_dShutter`=0。

搜索（DCT.cpp:573–927）：`UpdateTrainGuiData(TRUE)` → 未“训练”直接 false（不设 errnum）→ 清结果、errnum=0 → `SetFindCornerPara`、`SetFindDMCodePara`、`EnableReDecode` → 彩色按通道转灰（失败 errnum=-1）→ `Execute(img, 角点框, 解码框, 角点像素[], 角点板坐标[], 码[], err)`。成功时**每个解码出的码**产生一条结果：Pos=码中心像素 `m_CodeCenterPixelCoordinate`，Angle=0，Score=1；角点只画十字（最多 500）不进结果。失败时 `err` 映射为文本（中/英两套，DCT.cpp:674–922），errnum 不变（仍 0）：

| err | 含义 |
|---|---|
| -1 | 输入图像无效 |
| -2 | 棋盘格大小无效（≤0） |
| -3 | 获取标定子图像失败 |
| -4 | 检测标定角点失败 |
| -5 | 标定角点数 < 5 |
| -6 / -7 | 检测二维码失败 / 二维码数为 0 |
| -8 / -9 / -10 | 重新检测二维码失败 / 数为 0 / 数量错误 |
| -11 / -12 / -13 / -14 | 多个码 XY 坐标系 / X 方向 / Y 方向 / 偏移值不一致 |
| 其他 | 搜索二维码失败 |

### 8. DM 码标定板辅助类 CDmCodeCalibrate（标定流程用）

`vcBaseVisionAlign` 持有 `std::vector<CDmCodeCalibrate> m_vDmCodeCalibTool`（vsBaseVisionAlign.h:2481），每个位置一个。

- `ExecuteAlnCalibTargetDmCodeSearch(n)`（vsBaseVisionAlign.cpp:36713–36756）：取当前产品 `m_vDMcodeCalib[n]` → `SetDmCodeParam` → `SetSearchImage` → `SearchDmCode`。
- `SearchDmCode`（DCC.cpp:176–308）：`UpdateSearchParam` 下发参数并取 ROI，再 `SetRoiByImage(W,H)`；彩色一律 `GetGrayImage`（不看通道）；调用同一个 `Execute`；错误码表同上；成功后刷图元并置有效。
- ROI 缩放（DCC.cpp:380–411）：设参数里的图像尺寸为 W₀×H₀、当前为 W×H，对每个框取中心 (cx,cy)、尺寸 (sx,sy)：cx' = cx/W₀·W，cy' = cy/H₀·H，sx' = sx/W₀·W，sy' = sy/H₀·H，左上 = 中心 − 尺寸/2。若 |W−W₀|<10 **或** |H−H₀|<10 则不缩放。
- 标定取数：`GetCornersImagePos` / `GetCornersLabelPos` 给出“像素角点 ↔ 板坐标”对（vsXYDVisionAlign.cpp:47818 等，DlgCalibTargetUseCode.cpp:759）。
- `RelatedTo(to)`（DCC.cpp:450–497；调用 vsBaseVisionAlign.cpp:37199 `ExecuteCalibrateDmCode`）：两侧都有效才做；`sfGetHomography(本侧像素, 本侧标号, 对侧像素, 对侧标号, h[9], 本侧公共角点, 对侧公共角点)`，DOF 用缺省 eAuto；结果 h 不保存，只保留两侧按标号求交后的公共角点 `m_vImgDecodecornersResult`，用于两相机/两位置的关联。

### 9. 持久化格式（Model 目录）

公共：`<dir>\Model.xml`（UTF-8，根 `Config`）、`Model.bmp`（**整幅训练图** m_ImageTrain）、启用掩模且掩模有效时 `Mask.bmp`。注释里的 ModelImage.bmp / Pattern.ptq 是旧名，实际文件名以代码为准。

**Quick（ToolType 0）**，库模板 `Model.ptq`（二进制）：
```
Config: ToolType, CamParam{CamHeight,CamWidth},
 TrainParam{ImageChannel, Grau, NoiseThre, TotalMag, LengthThre, MaskEnable,
   TrainAffineRect{CenterX,CenterY,XLength,YLength,XRotation(弧度),Skew(弧度)},
   ModelPoint{CenterX,CenterY}, SearchRect{OriginX,OriginY,SizeX,SizeY}},
 SearchParam{SearchNum, AcceptThre, AngleLow, AngleHigh, SizeLow, SizeHigh, EnableSharpScore, SharpThre},
 TrainResult{ModelX, ModelY, Sharpness}
```
加载（QST.cpp:1614–2207）：必需 = Grau/NoiseThre/TotalMag/LengthThre/MaskEnable、TrainAffineRect 六项、ModelPoint、SearchRect、SearchNum/AcceptThre/AngleLow/AngleHigh、ModelX/ModelY、Model.bmp、ptq；可缺 = ImageChannel(→0)、SizeLow/High(→1.0)、SharpThre(→0.5)、CamParam(→模板图宽高)、Mask.bmp（读不到就关掩模）。ptq 二进制读失败时（`VISIONPLUS_IMGPROC` 已定义）用“ptq + Model.bmp[+Mask.bmp]”老格式重建并**回写**新格式 ptq（2131–2165），再正式加载一遍（2183）。

**Pattern（ToolType 1）**，库模板 `Model.pts`：
```
Config: ToolType, CamParam{…},
 TrainParam{ImageChannel, CoarseScale, Accuracy, AngleLow, AngleHigh, CycleNumber, MaskEnable,
   TrainRect{OriginX,OriginY,SizeX,SizeY}, SearchRect{…}, ModelPoint{CenterX,CenterY}},
 SearchParam{SearchNum, AcceptThre, ConfusionThre, AcceptScore, EnableSharpScore, SharpThre},
 TrainResult{ModelX, ModelY, Sharpness}
```
加载必需项含 **CycleNumber**（缺即失败，PST.cpp:1449–1454）；ConfusionThre 缺省 = min(AcceptThre+0.1, 1.0)，AcceptScore 缺省保留 0.8（截到 ≤1）。

**DmCode（ToolType 23）**，无库模板文件：
```
Config: ToolType, CamParam{…},
 TrainParam{ DmCodeSearchRect{ImageChannel, OriginX,OriginY,SizeX,SizeY},
             CornersSearchRect{OriginX,OriginY,SizeX,SizeY} },
 SearchParam{DmCodeMaxNum(→MaxCodeNum), MaxDecodeTime(→WaitingTime), EnableImageMirror(→MirrorMode 0/1/2),
   DecodeMethod, AppMode, DiscreteFlag, DistortionFlag, m_modePolarity, RectangleFlag, MinBarSize, MaxBarSize,
   SampleLevel, DebugFlag, AdvanceParam, AdvanceParam2, EnableReDecode, GridThre, GridSize, EnableShowOutputPoints}
```
加载必需：两框、DmCodeMaxNum、MaxDecodeTime、EnableImageMirror、EnableReDecode、GridThre、GridSize、EnableShowOutputPoints、Model.bmp；其余可缺。`m_nSampleLevelGlobal`、`m_DMCodeType` 不持久化。

浮点一律 `%f`（6 位小数），整数/布尔/枚举 `%d`。`vcXMLConfigurator` 无源码，`FindElem` 语义按 process-vsBaseVisionAlign-02.md 的证据推断为“同级按名查找、与顺序无关”。

### 10. 界面图元随分辨率缩放 `SetGuiByCam`

三工具同式（QST.cpp:2574–2599；PST.cpp:2225–2249；DCT.cpp:1655–1673）：|W−Wc|<10 **或** |H−Hc|<10 时不动；否则框中心与宽高按 W/Wc、H/Hc 缩放（仿射框保留旋转和斜切），参考点十字的宽和高**都**乘 W/Wc（保持正方形），最后 Wc,Hc ← W,H。只改图元；下次 `UpdateTrainGuiData(true)` 才进入 tmp 参数，正式参数要等重新训练。

### 11. 拷贝语义

- Pattern 拷贝/赋值：训练成功则直接拷 `scPatternSearchRot` 对象（PST.cpp:335–338）。
- Quick 拷贝/赋值：**不拷库对象**，用正式训练图和正式参数（Grau/Noise/Length，不含 TotalMag）重新 `Train` 一遍，失败则副本 trainOK=false（QST.cpp:357–445）。重训不算清晰度，`m_TrainResult` 直接拷。
- DmCode：拷参数和图像。

## 接口与调用关系

本范围调用：
- sv 库：`scQuickSearchTool`（SetGranularity / SetNoiseThre / SetLengthThre / Train×4 / GetModelOrigin / GetTrainFeatures / GetTrainFeaturesFullImage / GetTrainModelImage / GetTrainRectRegion / SetNumToFind / SetAcceptThreshold / SetDofZoneRotate / SetDofNominalSize / SetDofZoneSize / Execute / GetResultNum / GetResult / Save/LoadTrainModelToBinaryFile，含 3 参兼容重载）；`scPatternSearchRot`（SetDofRotateCycle / SetAccuracy / SetCoarsestScale / SetDofNominalRotate / SetDofZoneRotate / Train / GetPatternOrigin / GetPatternImage / GetTrainRectRegion / SetAcceptNum / SetAcceptScore / Execute / GetResult / Save/LoadTrainModelToBinaryFile）；`scDMCodeCalibrate`（SetFindCornerPara / SetFindDMCodePara / EnableReDecode / Execute）；`sfGetHomography`；`scImageSharpness::Execute`；`scDIB`（Init / GetImage / Write）；`vcXMLConfigurator`；`cpImage`（GetGrayImage / ChannelR/G/B / GetSubImage / CreateImageBuffer）；GUI：scGuiRect / scGuiAffineRect / scGuiCross / scGuiCoordCross / scGuiPolyline / scGuiFeaturelet / scGuiEditMask。
- Win32：GetFileAttributes / CreateDirectory / CoCreateGuid / StringFromGUID2。

调用本范围：
- `vcBaseVisionAlign::CreateSearchTool` / `CloneSearchTool`（vsBaseVisionAlign.cpp:41245 / 41360）；模板装载线程（同文件 50–60）。
- `CDlgSearch`：DlgSearch.cpp:1862/1889/1915（拷贝构造）与 2790/2809/2827（缺省构造）。
- 参数对话框 `CDlgQuickSearchTool` / `CDlgPatternSearchTool` / `CDlgDmCodeCalibrateTool`（读写 tmp 参数、校验范围）。
- 模板库对话框 `DlgSearchToolModelLibrary.cpp:1416` 调 `LoadModelTrainPatternImage` 取缩略图，`GetSearchToolTypeFromFile` 也在该处使用。
- `CDmCodeCalibrate`：vsBaseVisionAlign.cpp:36749（搜码）、37199（关联）、45051/45082；vsXYDVisionAlign.cpp:36497/36629/36975（搜码）、47818/48276/48690/48735（取角点）；DlgCalibTargetDmCodeParam.cpp:1343；DlgCalibObjectUseCode.cpp:739；DlgCalibTargetUseCode.cpp:759。
- `CSearchResult` 拾取字段：BaseRoughSpeciPickSearchTool.cpp（写）、vsXYDVisionAlign_Liande.cpp:8105–8122（读）、VisionAlignGui.cpp（画取料爪）。

## 复刻要点

1. **ToolType 数值**（0/1/23/101…502）与 `Config/ToolType` 节点原样；模板目录四件套文件名 `Model.xml / Model.bmp / Mask.bmp / Model.ptq|Model.pts`。若要读 BetterVision 现场模板，Model.bmp 是**整幅**训练图（不是裁剪后的模板）。
2. 结果主点 = 训练时“参考点”(ModelPoint) 在搜索图中的位置；角度单位**度**、逆/顺时针沿用库的 scPose 约定；分数 0–1。最多取 50 个结果（MAXRESNUM），顺序为库返回顺序（本层不排序）。
3. Pattern 的分数门限：只用 AcceptScore s，混淆阈值 = s、接受阈值 = 0.9·s；XML 中的 AcceptThre / ConfusionThre 仅为兼容保存。
4. Pattern 角度在训练时设置：|lo−hi| < DBL_EPSILON → 单角度，否则区间 [lo,hi]、重复范围 360°；Quick 在搜索时设置区间，尺度 Nominal 1.0 + Zone[sLo,sHi]（第三参 5）。
5. 清晰度过滤：r = S(候选匹配框) / S(训练框)；只有启用、计算成功且 r < SharpThre 才丢弃。清晰度标度 0–1000。
6. 搜索框取**已训练**的正式值（Quick/Pattern），改框要重训；搜索阈值等取当前编辑值。
7. CoarseScale 存的是枚举值（1/4 档写成 3），Accuracy 写 1/2/4，不能按“倍率”理解。
8. DM 标定：每个码一条结果（中心像素、角度 0、分数 1）；错误码 -1…-14 文案；ROI 按 W₀=752、H₀=480 缺省分辨率比例缩放（含“任一维差 <10 就不缩放”的现行行为）；`RelatedTo` 只输出按标号求交的公共角点对。
9. 错误号：-99 = 未训练；-1 = 参数下发/转灰/搜索失败；0 且返回 false = 全被清晰度滤掉（或 DM 搜索失败）。`GetResultErrInfo` 格式 `"Err:%d"` + 文字（Quick: “几何定位失败”/“训练未成功”；Pattern: “区域定位失败”/“训练未成功”）。
10. 本分片三个工具与 PLC 协议、寄存器无直接关系；PLC 层看到的只是上层取 `CSearchResult` 主点/角度后算出的偏移。

## 疑点与缺陷

1. **DCT 极性键名写读不一致**：保存写 `m_modePolarity`（DCT.cpp:1520），加载读 `PolarityMode`（1279）→ 极性重载后总回到缺省 Both。
2. **老模板缺键时误读**：Quick/Pattern 加载 `EnableSharpScore` 缺失时先赋 false，随后仍无条件 `_ttoi(GetElemData())`（QST.cpp:1957–1962；PST.cpp:1664–1669；结构级 Load 也一样 QST.cpp:168–173）；`Sharpness` 同理（QST.cpp:2052–2057；PST.cpp:1760–1765）。`FindElem` 失败后 `GetElemData` 返回什么无源码可证：若是上一个元素（ModelY），清晰度基准会变成坐标值。
3. **Pattern 必需 CycleNumber**：比 Summer0208 更早的模板没有该键，会整体加载失败（PST.cpp:1449–1454）。
4. **SetRoiByImage / SetGuiByCam 用 `||`**：任一维差 <10 就不缩放，应为 `&&`（DCC.cpp:383；QST.cpp:2577；PST.cpp:2228；DCT.cpp:1658）。
5. **DCC::UpdateSearchGuiData 下标错**：循环里一直写 `m_vbShowObjectPolyline.at(0)`（DCC.cpp:314–317）；只显示第 1 个码；`m_vArrayDMCodesResult.at(0)` 未判空。
6. **DCT 多边形图元越界**：`m_GuiSearchDmCodePolyline[50]`，循环以解码数为界不判上限（DCT.cpp:631–641）；MaxCodeNum>50 会写越界。
7. **QST 训练结果显示指针未初始化**：`m_pGuiTrainResultDisplay / m_hTrainResultDispWnd` 在构造中没赋值（QST.cpp:186–267），`ClearTrainGui` / `UpdateTrainGuiDisplay` 直接判断它（2614、792）。
8. **基类拷贝构造不初始化 `m_iLanguage`、`m_nResultErrNumber`**（BST.cpp:28–34），派生拷贝构造随即 `switch(m_iLanguage)`，落入 default（中文）。
9. **TotalMag 只存不用**：`SetTotalGradMagThre` 在训练、拷贝重训中都被注释（QST.cpp:372–375, 557–560, 1004–1008）。NoiseThre 以 unsigned char 下发，>255 会截断（界面已限 255）。
10. **结构级 Save/Load 是死代码**且键名与工具级不一致（`MaskEnable2` vs `MaskEnable`，QST.cpp:43/87 vs 2278/1725）；`SaveSearchToolTypeToFile` 写 ToolType=-1 且无调用者；`ncount` 未用；`LoadModelTrainPatternImage` 中 Quick 裁剪忽略旋转（QST.cpp:1584），DCT 返回整图。
11. **DCT 保存依赖 m_ImageTrain**：只有搜索成功或加载后才有，新建工具直接保存会因 `cDIB.Init` 失败返回 false（DCT.cpp:1557–1561）。DCT 的 Execute 失败不设 errnum，`GetResultErrInfo` 返回的是 `m_strError`（含上次文本，搜索前不清空）。
12. **掩模编辑控件关键字固定 `_EditMask`**（不带 GUID 前缀，QST.cpp:771/2607；PST.cpp:548/2257），同一显示上多个工具会互相覆盖/移除。
13. 清晰度全滤掉时返回 false 但 errnum=0，界面显示 “Err:0 ”，与真正失败区分不开（QST.cpp:1456–1459；PST.cpp:1178–1181）。
14. Quick 拷贝重训时灰度转换用 `m_tmpTrainDataParam` 的通道，参数却用 `m_TrainDataParam`（QST.cpp:408 vs 362）；正常两者一致，若 tmp 未提交则不一致。
15. CamParam 在 Config 中写在 TrainParam 之前，加载却在 TrainResult 之后才找（QST.cpp:2076；PST.cpp:1784；DCT.cpp:1369），依赖 `FindElem` 与顺序无关；若实际是向后查找，则总退回模板图宽高（结果一般相同）。
