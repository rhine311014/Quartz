# search-11 基础粗定位工具（几何 / 区域 / 固定点）＋二次粗定位克隆＋拾取专用工具数据结构

> 精读范围（全部逐行读完）：`VisionASM10/BaseRoughSearchTool.cpp` 1–3546、`BaseRoughSecondSearchTool.h` 1–347、`BaseRoughSecondSearchTool.cpp` 1–3537、`BaseRoughSpeciPickSearchTool.h` 1–662。
> 为弄清字段含义另读了（不属本分片）：`BaseRoughSearchTool.h` 1–357、`BaseSearchTool.h` 40–355、`BaseSearchTool.cpp` 19–39 / 167–206、`Include/svQuickSearch.h`、`svPatternSearchRot.h`、`svImageSharpness.h`、`svDef.h` 的枚举，以及现场 18 份 `Bin/x64/VSConfig/**/Model.xml`。
>
> 结论速览：
> 1. `CBaseRoughSearchTool`（ToolType=101）是“单模板粗定位”工具，内部三选一：0＝几何（`scQuickSearchTool`）、1＝区域（`scPatternSearchRot`）、2＝固定点。**本类没有自己的“粗→精”两级流水**：金字塔粗搜和精化全在 sv 库里，本类只做参数下发、彩色转灰、清晰度复核、第二参考点的刚体变换和持久化。
> 2. `CBaseRoughSecondSearchTool`（ToolType=107，注释写“20250925 wm 二次粗定位工具”）是 101 的**逐行克隆**（名字归一化后 diff 只差几行被注释掉的 include），工厂里创建它的代码被注释掉，属于编译进来但运行期到不了的代码。
> 3. 现场 16 份 101 模板全部是区域工具（index=1）、CoarseScale=5（1/16）、Accuracy=2、AcceptScore=0.8。
> 4. 拾取专用工具（106）在本分片只有头文件：定义了双吸头搜索区、屏蔽区、四条找线、第二粗定位复核等字段；分配算法在 `BaseRoughSpeciPickSearchTool.cpp`（属于别的分片），这里只按头文件写，外加一段标明出处的对照摘要。

## 覆盖清单

### BaseRoughSearchTool.cpp（74 个函数）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CBaseRoughSearchTrainDataParam::SaveModelToFile | 14-55 | 训练 Data 参数写 XML（ImageChannel/工具索引/CoarseScale/Accuracy/AngleLow/High/CycleNumber/Grau/NoiseThre/LengthThre/MaskEnable） |
| CBaseRoughSearchTrainDataParam::LoadModelFromFile | 57-149 | 按同序 FindElem 读回训练 Data 参数，任一键缺失即返回失败 |
| CBaseRoughSearchTrainGuiParam::SaveModelToFile | 151-230 | 写训练区域（区域矩形/几何仿射矩形/搜索矩形）、参考点、第二参考点、FixedPosMode/FixedPosMode2 |
| CBaseRoughSearchTrainGuiParam::LoadModelFromFile | 232-430 | 读回训练 Gui 参数（嵌套元素 Enter/Leave），缺键即失败 |
| CBaseRoughSearchSearchDataParam::SaveModelToFile | 432-471 | 写搜索参数（SearchNum/清晰度/AcceptScore/角度/尺度/坐标排序） |
| CBaseRoughSearchSearchDataParam::LoadModelFromFile | 473-578 | 读回搜索参数，缺键即失败 |
| CBaseRoughSearchSearchGuiParam::SaveModelToFile | 580-583 | 空实现，只返回 TRUE（生成空 `<SearchGuiParam/>`） |
| CBaseRoughSearchSearchGuiParam::LoadModelFromFile | 585-588 | 空实现，只返回 TRUE |
| CBaseRoughSearchTrainResult::SaveModelToFile | 590-608 | 写训练结果 ModelX/Y、SecondModelX/Y、Sharpness |
| CBaseRoughSearchTrainResult::LoadModelFromFile | 610-655 | 读回训练结果 |
| CBaseRoughSearchTool::CBaseRoughSearchTool | 657-803 | 默认构造：GUI 缺省几何（按 752×480 相机）、颜色线宽、标签语言、GUID 键、tmp 与正式参数初值 |
| CBaseRoughSearchTool::CBaseRoughSearchTool | 805-949 | 拷贝构造：重建 GUI，复制相机尺寸/全部参数/图像/训练标志，按工具索引复制 sv 模板对象 |
| CBaseRoughSearchTool::operator= | 951-1106 | 赋值：先清 GUI 与结果，其余同拷贝构造 |
| CBaseRoughSearchTool::~CBaseRoughSearchTool | 1108-1113 | 析构：ClearAllGui + ClearResult |
| CBaseRoughSearchTool::GetSearchToolType | 1116-1119 | 返回 eBaseRoughSearchTool=101 |
| CBaseRoughSearchTool::SetDisplay | 1122-1144 | 绑定主显示控件，先把训练/结果 GUI 设为隐藏，再把参数推到控件并刷新 |
| CBaseRoughSearchTool::SetTrainResultDisplay | 1147-1160 | 绑定右侧训练结果小窗（显示几何特征链） |
| CBaseRoughSearchTool::GetDisplay | 1164-1167 | 返回主显示控件指针 |
| CBaseRoughSearchTool::GetTrainResultDisplay | 1170-1173 | 返回训练结果小窗指针 |
| CBaseRoughSearchTool::SetGuiKeyText | 1176-1191 | 更换 GUI 元素键前缀（空或相同则拒绝），清旧 GUI 后重挂 |
| CBaseRoughSearchTool::GetGuiKeyText | 1194-1199 | 取键前缀 |
| CBaseRoughSearchTool::ShowTrainGui | 1202-1209 | 设置训练 GUI 可见并刷新 |
| CBaseRoughSearchTool::ShowTrainResultGui | 1212-1215 | 未实现，恒返回 false |
| CBaseRoughSearchTool::ShowSearchResultGui | 1218-1225 | 设置结果 GUI 可见并刷新 |
| CBaseRoughSearchTool::UpdateTrainGuiDisplay | 1228-1301 | 按工具索引决定哪些训练框可见；把训练元素挂到交互容器；几何特征链画到大图与小窗 |
| CBaseRoughSearchTool::UpdateSearchResultGuiDisplay | 1303-1348 | 设置结果矩形/参考点/第二参考点十字可见性并挂到静态容器 |
| CBaseRoughSearchTool::UpdateGuiDisplay | 1350-1359 | 训练 GUI + 结果 GUI + 掩膜编辑同步 |
| CBaseRoughSearchTool::SetTrainDataParam | 1362-1377 | 类型校验后拷入 tmp 训练 Data 参数 |
| CBaseRoughSearchTool::GetTrainDataParam | 1380-1395 | 类型校验后导出 tmp 训练 Data 参数 |
| CBaseRoughSearchTool::SetTrainGuiParam | 1398-1415 | 拷入 tmp 训练 Gui 参数并推到控件 |
| CBaseRoughSearchTool::GetTrainGuiParam | 1418-1435 | 先从控件回读，再导出 tmp 训练 Gui 参数 |
| CBaseRoughSearchTool::SetTrainImage | 1438-1443 | 设置 tmp 训练图像 |
| CBaseRoughSearchTool::GetTrainImage | 1446-1451 | 取 tmp 训练图像 |
| CBaseRoughSearchTool::SetMaskImage | 1454-1460 | 设置 tmp 掩模图并同步到掩膜编辑控件 |
| CBaseRoughSearchTool::GetMaskImage | 1463-1473 | 取掩模图；m_bDlgGUIMask 为假时先从编辑控件回读 |
| CBaseRoughSearchTool::QuickToolTrain | 1475-1606 | 几何训练：设颗粒度/噪声阈值/长度阈值 → 彩色转灰 → Train → 清晰度 → 取模板原点 |
| CBaseRoughSearchTool::PatternToolTrain | 1608-1751 | 区域训练：设周期/精度/最粗层/角度（上下限相等用名义角）→ Train → 清晰度 → 取模板原点 |
| CBaseRoughSearchTool::FixToolTrain | 1753-1789 | 固定点“训练”：图像中心或任意点作参考点/第二参考点，直接成功 |
| CBaseRoughSearchTool::Train | 1793-1822 | 按 tmp 工具索引 0/1/2 分派到 Quick/Pattern/Fix 训练 |
| CBaseRoughSearchTool::GetTrainResultImage | 1825-1865 | 取训练结果图（几何模板图/区域模板图/固定点取整图） |
| CBaseRoughSearchTool::GetTrainResult | 1868-1883 | 导出 tmp 训练结果 |
| CBaseRoughSearchTool::SetTrainResult | 1885-1900 | 拷入 tmp 训练结果 |
| CBaseRoughSearchTool::IsTrained | 1903-1920 | 仅当基类 m_nBaseSearchToolIndex==0 时返回三个训练标志的或，否则 false |
| CBaseRoughSearchTool::SetTrainState | 1922-1940 | m_nBaseSearchToolIndex==0 时三个训练标志统一置位 |
| CBaseRoughSearchTool::SetSearchDataParam | 1943-1958 | 拷入 tmp 搜索 Data 参数 |
| CBaseRoughSearchTool::GetSearchDataParam | 1961-1976 | 导出 tmp 搜索 Data 参数 |
| CBaseRoughSearchTool::SetSearchGuiParam | 1979-1996 | 拷入 tmp 搜索 Gui 参数并刷新结果控件颜色 |
| CBaseRoughSearchTool::GetSearchGuiParam | 1999-2016 | 导出 tmp 搜索 Gui 参数 |
| CBaseRoughSearchTool::QuickToolSearch | 2019-2196 | 几何搜索：设个数/阈值/角度/尺度 → Execute(搜索矩形) → 排序 → 清晰度过滤 → 主点/角度/得分/第二参考点/匹配框 |
| CBaseRoughSearchTool::PatternToolSearch | 2198-2350 | 区域搜索：设个数/AcceptScore → Execute → 排序 → 清晰度过滤 → 同上组装结果 |
| CBaseRoughSearchTool::FixToolSearch | 2352-2443 | 固定点搜索：输出图像中心或训练参考点，角度 0、得分 1，可带第二参考点 |
| CBaseRoughSearchTool::Search | 2446-2480 | 清结果、错误号清零，按 tmp 工具索引分派三种搜索 |
| CBaseRoughSearchTool::GetResultNum | 2483-2486 | 结果个数 |
| CBaseRoughSearchTool::GetResult | 2489-2499 | 按下标取结果（越界返回 false） |
| CBaseRoughSearchTool::LoadModelTrainPatternImage | 2502-2665 | 只读 Model.xml 的训练段和 Model.bmp，按训练框外接矩形裁出模板小图 |
| CBaseRoughSearchTool::LoadModelFromFile | 2668-2918 | 完整加载：Model.xml 全部段 + Model.bmp + 可选 Mask.bmp + Model.ptq/.pts，三个训练标志置真 |
| CBaseRoughSearchTool::SaveModelToFile | 2920-3072 | 完整保存：建目录，写 Model.xml/Model.bmp/可选 Mask.bmp/Model.ptq 或 .pts |
| CBaseRoughSearchTool::UpdateTrainGuiData | 3074-3108 | true：从控件回读训练框/参考点/搜索框；false：把 tmp 参数推到控件 |
| CBaseRoughSearchTool::UpdateSearchGuiData | 3110-3148 | false：结果控件统一设为搜索颜色/线宽；true 分支为空 |
| CBaseRoughSearchTool::UpdateDisplayEditMask | 3151-3172 | 掩膜编辑控件尺寸同步相机，按 m_bDlgGUIMask 决定同步方向 |
| CBaseRoughSearchTool::ClearGraphicsArray | 3175-3185 | 只清指针数组（对象是成员数组，不 delete） |
| CBaseRoughSearchTool::ClearAllGui | 3188-3195 | 清训练 GUI + 结果 GUI |
| CBaseRoughSearchTool::ClearResult | 3198-3208 | 清结果 GUI、结果数组与三个 GUI 指针数组 |
| CBaseRoughSearchTool::SetGuiByCam | 3210-3239 | 相机分辨率变化时按比例缩放全部训练 GUI 元素 |
| CBaseRoughSearchTool::ClearTrainGui | 3241-3264 | 从交互容器按键移除训练元素与特征链 |
| CBaseRoughSearchTool::ClearResultGui | 3266-3291 | 从静态容器按提示文本键移除结果元素 |
| CBaseRoughSearchTool::GetPatternImage | 3294-3341 | 从 tmp 训练图按 sv 工具的训练矩形裁出模板图（固定点返回整图） |
| CBaseRoughSearchTool::RestoreTrainParam | 3344-3351 | 训练参数回滚到已提交值，m_bDlgGUIMask 置真 |
| CBaseRoughSearchTool::RestoreSearchParam | 3354-3360 | 搜索参数回滚到已提交值 |
| CBaseRoughSearchTool::SetLanguage | 3361-3392 | 0 英文 / 1 中文 GUI 标签 |
| CBaseRoughSearchTool::ShowSearchResultRect | 3395-3412 | 取成员数组第 n 个仿射框画匹配区域并登记 |
| CBaseRoughSearchTool::ShowSearchResultCross | 3415-3437 | 红色 40×40 十字标主点，标签 `n:(X:%.1f;Y:%.1f)` |
| CBaseRoughSearchTool::ShowSearchResultAux0Cross | 3439-3462 | 同上，标第二参考点 |
| CBaseRoughSearchTool::GetResultErrInfo | 3464-3547 | `Err:%d` 加中/英错误文本（-1/-2/-11/-12/-21/-22） |

### BaseRoughSecondSearchTool.cpp（74 个函数）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CBaseRoughSecondSearchTrainDataParam::SaveModelToFile | 5-46 | 与 Rough 版 14-55 逐行相同，只是索引键名改成 BaseRoughSecondSearchToolIndex（13） |
| CBaseRoughSecondSearchTrainDataParam::LoadModelFromFile | 48-140 | 与 Rough 版 57-149 逐行相同（键名同上，60） |
| CBaseRoughSecondSearchTrainGuiParam::SaveModelToFile | 142-221 | 与 Rough 版 151-230 逐行相同 |
| CBaseRoughSecondSearchTrainGuiParam::LoadModelFromFile | 223-421 | 与 Rough 版 232-430 逐行相同 |
| CBaseRoughSecondSearchSearchDataParam::SaveModelToFile | 423-462 | 与 Rough 版 432-471 逐行相同 |
| CBaseRoughSecondSearchSearchDataParam::LoadModelFromFile | 464-569 | 与 Rough 版 473-578 逐行相同 |
| CBaseRoughSecondSearchSearchGuiParam::SaveModelToFile | 571-574 | 与 Rough 版 580-583 相同（空） |
| CBaseRoughSecondSearchSearchGuiParam::LoadModelFromFile | 576-579 | 与 Rough 版 585-588 相同（空） |
| CBaseRoughSecondSearchTrainResult::SaveModelToFile | 581-599 | 与 Rough 版 590-608 逐行相同 |
| CBaseRoughSecondSearchTrainResult::LoadModelFromFile | 601-646 | 与 Rough 版 610-655 逐行相同 |
| CBaseRoughSecondSearchTool::CBaseRoughSecondSearchTool | 648-794 | 默认构造，与 Rough 版 657-803 逐行相同 |
| CBaseRoughSecondSearchTool::CBaseRoughSecondSearchTool | 796-940 | 拷贝构造，与 Rough 版 805-949 逐行相同 |
| CBaseRoughSecondSearchTool::operator= | 942-1097 | 与 Rough 版 951-1106 逐行相同 |
| CBaseRoughSecondSearchTool::~CBaseRoughSecondSearchTool | 1099-1104 | 与 Rough 版 1108-1113 相同 |
| CBaseRoughSecondSearchTool::GetSearchToolType | 1107-1110 | 返回 eBaseRoughSecondSearchTool=107 |
| CBaseRoughSecondSearchTool::SetDisplay | 1113-1135 | 与 Rough 版 1122-1144 相同 |
| CBaseRoughSecondSearchTool::SetTrainResultDisplay | 1138-1151 | 与 Rough 版 1147-1160 相同 |
| CBaseRoughSecondSearchTool::GetDisplay | 1155-1158 | 与 Rough 版 1164-1167 相同 |
| CBaseRoughSecondSearchTool::GetTrainResultDisplay | 1161-1164 | 与 Rough 版 1170-1173 相同 |
| CBaseRoughSecondSearchTool::SetGuiKeyText | 1167-1182 | 与 Rough 版 1176-1191 相同 |
| CBaseRoughSecondSearchTool::GetGuiKeyText | 1185-1190 | 与 Rough 版 1194-1199 相同 |
| CBaseRoughSecondSearchTool::ShowTrainGui | 1193-1200 | 与 Rough 版 1202-1209 相同 |
| CBaseRoughSecondSearchTool::ShowTrainResultGui | 1203-1206 | 与 Rough 版 1212-1215 相同（恒 false） |
| CBaseRoughSecondSearchTool::ShowSearchResultGui | 1209-1216 | 与 Rough 版 1218-1225 相同 |
| CBaseRoughSecondSearchTool::UpdateTrainGuiDisplay | 1219-1292 | 与 Rough 版 1228-1301 相同 |
| CBaseRoughSecondSearchTool::UpdateSearchResultGuiDisplay | 1294-1339 | 与 Rough 版 1303-1348 相同 |
| CBaseRoughSecondSearchTool::UpdateGuiDisplay | 1341-1350 | 与 Rough 版 1350-1359 相同 |
| CBaseRoughSecondSearchTool::SetTrainDataParam | 1353-1368 | 与 Rough 版 1362-1377 相同（校验类型 107） |
| CBaseRoughSecondSearchTool::GetTrainDataParam | 1371-1386 | 与 Rough 版 1380-1395 相同 |
| CBaseRoughSecondSearchTool::SetTrainGuiParam | 1389-1406 | 与 Rough 版 1398-1415 相同 |
| CBaseRoughSecondSearchTool::GetTrainGuiParam | 1409-1426 | 与 Rough 版 1418-1435 相同 |
| CBaseRoughSecondSearchTool::SetTrainImage | 1429-1434 | 与 Rough 版 1438-1443 相同 |
| CBaseRoughSecondSearchTool::GetTrainImage | 1437-1442 | 与 Rough 版 1446-1451 相同 |
| CBaseRoughSecondSearchTool::SetMaskImage | 1445-1451 | 与 Rough 版 1454-1460 相同 |
| CBaseRoughSecondSearchTool::GetMaskImage | 1454-1464 | 与 Rough 版 1463-1473 相同 |
| CBaseRoughSecondSearchTool::QuickToolTrain | 1466-1597 | 与 Rough 版 1475-1606 逐行相同 |
| CBaseRoughSecondSearchTool::PatternToolTrain | 1599-1742 | 与 Rough 版 1608-1751 逐行相同 |
| CBaseRoughSecondSearchTool::FixToolTrain | 1744-1780 | 与 Rough 版 1753-1789 逐行相同 |
| CBaseRoughSecondSearchTool::Train | 1784-1813 | 与 Rough 版 1793-1822 相同 |
| CBaseRoughSecondSearchTool::GetTrainResultImage | 1816-1856 | 与 Rough 版 1825-1865 相同 |
| CBaseRoughSecondSearchTool::GetTrainResult | 1859-1874 | 与 Rough 版 1868-1883 相同 |
| CBaseRoughSecondSearchTool::SetTrainResult | 1876-1891 | 与 Rough 版 1885-1900 相同 |
| CBaseRoughSecondSearchTool::IsTrained | 1894-1911 | 与 Rough 版 1903-1920 相同 |
| CBaseRoughSecondSearchTool::SetTrainState | 1913-1931 | 与 Rough 版 1922-1940 相同 |
| CBaseRoughSecondSearchTool::SetSearchDataParam | 1934-1949 | 与 Rough 版 1943-1958 相同 |
| CBaseRoughSecondSearchTool::GetSearchDataParam | 1952-1967 | 与 Rough 版 1961-1976 相同 |
| CBaseRoughSecondSearchTool::SetSearchGuiParam | 1970-1987 | 与 Rough 版 1979-1996 相同 |
| CBaseRoughSecondSearchTool::GetSearchGuiParam | 1990-2007 | 与 Rough 版 1999-2016 相同 |
| CBaseRoughSecondSearchTool::QuickToolSearch | 2010-2187 | 与 Rough 版 2019-2196 逐行相同 |
| CBaseRoughSecondSearchTool::PatternToolSearch | 2189-2341 | 与 Rough 版 2198-2350 逐行相同 |
| CBaseRoughSecondSearchTool::FixToolSearch | 2343-2434 | 与 Rough 版 2352-2443 逐行相同 |
| CBaseRoughSecondSearchTool::Search | 2437-2471 | 与 Rough 版 2446-2480 相同 |
| CBaseRoughSecondSearchTool::GetResultNum | 2474-2477 | 与 Rough 版 2483-2486 相同 |
| CBaseRoughSecondSearchTool::GetResult | 2480-2490 | 与 Rough 版 2489-2499 相同 |
| CBaseRoughSecondSearchTool::LoadModelTrainPatternImage | 2493-2656 | 与 Rough 版 2502-2665 相同（ToolType 校验 107） |
| CBaseRoughSecondSearchTool::LoadModelFromFile | 2659-2909 | 与 Rough 版 2668-2918 相同（ToolType 校验 107） |
| CBaseRoughSecondSearchTool::SaveModelToFile | 2911-3063 | 与 Rough 版 2920-3072 相同（写 ToolType=107） |
| CBaseRoughSecondSearchTool::UpdateTrainGuiData | 3065-3099 | 与 Rough 版 3074-3108 相同 |
| CBaseRoughSecondSearchTool::UpdateSearchGuiData | 3101-3139 | 与 Rough 版 3110-3148 相同 |
| CBaseRoughSecondSearchTool::UpdateDisplayEditMask | 3142-3163 | 与 Rough 版 3151-3172 相同 |
| CBaseRoughSecondSearchTool::ClearGraphicsArray | 3166-3176 | 与 Rough 版 3175-3185 相同 |
| CBaseRoughSecondSearchTool::ClearAllGui | 3179-3186 | 与 Rough 版 3188-3195 相同 |
| CBaseRoughSecondSearchTool::ClearResult | 3189-3199 | 与 Rough 版 3198-3208 相同 |
| CBaseRoughSecondSearchTool::SetGuiByCam | 3201-3230 | 与 Rough 版 3210-3239 相同（同样的 `||` 缺陷） |
| CBaseRoughSecondSearchTool::ClearTrainGui | 3232-3255 | 与 Rough 版 3241-3264 相同 |
| CBaseRoughSecondSearchTool::ClearResultGui | 3257-3282 | 与 Rough 版 3266-3291 相同 |
| CBaseRoughSecondSearchTool::GetPatternImage | 3285-3332 | 与 Rough 版 3294-3341 相同 |
| CBaseRoughSecondSearchTool::RestoreTrainParam | 3335-3342 | 与 Rough 版 3344-3351 相同 |
| CBaseRoughSecondSearchTool::RestoreSearchParam | 3345-3351 | 与 Rough 版 3354-3360 相同 |
| CBaseRoughSecondSearchTool::SetLanguage | 3352-3383 | 与 Rough 版 3361-3392 相同 |
| CBaseRoughSecondSearchTool::ShowSearchResultRect | 3386-3403 | 与 Rough 版 3395-3412 相同 |
| CBaseRoughSecondSearchTool::ShowSearchResultCross | 3406-3428 | 与 Rough 版 3415-3437 相同 |
| CBaseRoughSecondSearchTool::ShowSearchResultAux0Cross | 3430-3453 | 与 Rough 版 3439-3462 相同 |
| CBaseRoughSecondSearchTool::GetResultErrInfo | 3455-3538 | 与 Rough 版 3464-3547 相同 |

### BaseRoughSecondSearchTool.h（结构体与内联函数）

| 名称 | 起止行 | 作用 |
|---|---|---|
| tagBaseRoughSecondSearchTrainDataParam（CBaseRoughSecondSearchTrainDataParam） | 5-46 | 训练 Data 参数，字段与缺省值和 101 版完全相同 |
| tagBaseRoughSecondSearchTrainDataParam::tagBaseRoughSecondSearchTrainDataParam | 21-36 | 缺省：index 0、无掩模、CoarseScale1、AccuracyFine、±10°、周期 1、Grau 2.0、Noise 10、Length 20、DlgGUIMask=true |
| tagBaseRoughSecondSearchTrainDataParam::GetSearchToolType | 38-41 | 返回 107 |
| tagBaseRoughSecondSearchTrainGuiParam（CBaseRoughSecondSearchTrainGuiParam） | 49-89 | 训练框/搜索框/参考点/第二参考点/FixedPosMode×2 |
| tagBaseRoughSecondSearchTrainGuiParam::tagBaseRoughSecondSearchTrainGuiParam | 68-79 | 参考点可见、第二参考点不可见、训练框/搜索框/外轮廓可见、两个 FixedPosMode=eAnyPoint |
| tagBaseRoughSecondSearchTrainGuiParam::GetSearchToolType | 81-84 | 返回 107 |
| tagBaseRoughSecondSearchSearchDataParam（CBaseRoughSecondSearchSearchDataParam） | 92-139 | 搜索参数 |
| tagBaseRoughSecondSearchSearchDataParam::tagBaseRoughSecondSearchSearchDataParam | 111-129 | SearchNum 1、清晰度关/0.5、AcceptScore 0.8、±5°、尺度 1~1、排序关 XOnly/升/升/Gap 64 |
| tagBaseRoughSecondSearchSearchDataParam::GetSearchToolType | 131-134 | 返回 107 |
| tagBaseRoughSecondSearchSearchGuiParam（CBaseRoughSecondSearchSearchGuiParam） | 142-161 | 结果框、参考点可见性 |
| tagBaseRoughSecondSearchSearchGuiParam::tagBaseRoughSecondSearchSearchGuiParam | 147-151 | 都为 true |
| tagBaseRoughSecondSearchSearchGuiParam::GetSearchToolType | 153-156 | 返回 107 |
| tagBaseRoughSecondSearchTrainResult（CBaseRoughSecondSearchTrainResult） | 164-193 | ModelX/Y、SecondModelX/Y、Sharpness |
| tagBaseRoughSecondSearchTrainResult::tagBaseRoughSecondSearchTrainResult | 174-183 | 坐标 0，Sharpness=1.0 |
| tagBaseRoughSecondSearchTrainResult::GetSearchToolType | 185-188 | 返回 107 |
| class CBaseRoughSecondSearchTool | 197-346 | 类声明，与 BaseRoughSearchTool.h 207-356 名字归一化后完全一致 |

### BaseRoughSpeciPickSearchTool.h（结构体、内联函数、类声明）

| 名称 | 起止行 | 作用 |
|---|---|---|
| `#pragma once`（写了两遍） | 1, 3 | 重复但无害 |
| tagBaseRoughSpeciPickSearchTrainDataParam（CBaseRoughSpeciPickSearchTrainDataParam） | 8-104 | 主粗定位 + 4 条找线 + 第二粗定位（后缀 1）的训练参数 |
| tagBaseRoughSpeciPickSearchTrainDataParam::tagBaseRoughSpeciPickSearchTrainDataParam | 52-94 | 缺省值见 §10.1 |
| tagBaseRoughSpeciPickSearchTrainDataParam::GetSearchToolType | 96-99 | 返回 106 |
| tagBaseRoughSpeciPickSearchTrainGuiParam（CBaseRoughSpeciPickSearchTrainGuiParam） | 107-210 | 训练框、找线卡尺、第二粗定位框、双吸头区、屏蔽区 |
| tagBaseRoughSpeciPickSearchTrainGuiParam::tagBaseRoughSpeciPickSearchTrainGuiParam | 162-200 | 缺省值见 §10.2 |
| tagBaseRoughSpeciPickSearchTrainGuiParam::GetSearchToolType | 202-205 | 返回 106 |
| tagBaseRoughSpeciPickSearchSearchDataParam（CBaseRoughSpeciPickSearchSearchDataParam） | 213-313 | 主搜索、角点输出、夹角判定、第二粗定位复核 |
| tagBaseRoughSpeciPickSearchSearchDataParam::tagBaseRoughSpeciPickSearchSearchDataParam | 259-303 | 缺省值见 §10.3 |
| tagBaseRoughSpeciPickSearchSearchDataParam::GetSearchToolType | 305-308 | 返回 106 |
| tagBaseRoughSpeciPickSearchSearchGuiParam（CBaseRoughSpeciPickSearchSearchGuiParam） | 316-363 | 结果显示开关与拟合点颜色 |
| tagBaseRoughSpeciPickSearchSearchGuiParam::tagBaseRoughSpeciPickSearchSearchGuiParam | 333-353 | 全可见，拟合点 OK 黄、NG 红 |
| tagBaseRoughSpeciPickSearchSearchGuiParam::GetSearchToolType | 355-358 | 返回 106 |
| tagBaseRoughSpeciPickSearchTrainResult（CBaseRoughSpeciPickSearchTrainResult） | 366-419 | 主/第二模板原点、清晰度、四线训练端点、第二参考点 |
| tagBaseRoughSpeciPickSearchTrainResult::tagBaseRoughSpeciPickSearchTrainResult | 388-409 | 全 0，两个 Sharpness=1.0 |
| tagBaseRoughSpeciPickSearchTrainResult::GetSearchToolType | 411-414 | 返回 106 |
| class CBaseRoughSpeciPickSearchTool | 423-659 | 类声明（实现在 BaseRoughSpeciPickSearchTool.cpp，不属本分片） |
| └ 公有虚接口声明 | 426-490 | 在 101 接口之外多了 SetTrainResultDisplay1/GetTrainResultDisplay1、SetMaskImage1/GetMaskImage1、GetTrainResultImage1 |
| └ 私有方法声明 | 494-560 | UpdateDisplayEditMask1；训练 QuickToolTrain/PatternToolTrain/QuickToolTrain1/PatternToolTrain1/BaseToolTrain/LineToolTrain；搜索 BaseQuickToolSearch/BasePatternToolSearch/BaseLineToolSearch/ExeRoughToolCheck/ExeRoughQuickToolCheck/ExeRoughPatternToolCheck/QuickToolSearch/PatternToolSearch/QuickToolSearch1/PatternToolSearch1/BaseToolSearch/LineToolSearch/LineToolInspectSearch/BaseQuickToolSearch_NoRect/BasePatternToolSearch_NoRect；显示 ShowSearchResultRect/Rect1/Cross/Cross1/LineCross/Line/LineSeg/ShowFindLineFitPoint/Aux0Cross/ShowSearchResulHandCross；PosInSearchHandRect |
| └ 成员 | 562-658 | 两套 sv 定位器 + scFindLine[4]，三块显示窗，tmp/正式参数，两张掩模，各种 GUI 静态数组 |

本分片引用的宏（定义在 BaseSearchTool.h，非本分片）：`MAXRESNUM=50`（:45，粗定位最多结果数）、`BASE_RECT_LINE_TOOL_NUM=4`（:47）、`MaxAuxiliarySearchResultNum=4`（:193，辅助点槽位数）。

## 工作原理

### 1 工具骨架与“两份参数”
- 每类参数都有两份：`m_tmpXxx` 是对话框正在编辑的值，`m_Xxx` 是最近一次训练或搜索成功后提交的值。Set/Get*Param 只碰 tmp（BaseRoughSearchTool.cpp:1362-2016）。训练成功才把 tmp 训练参数/训练结果/图像提交（1597-1602、1742-1747、1781-1786）；搜索成功才把 tmp 搜索参数提交（2192-2193、2346-2347、2439-2440）。SaveModelToFile 只写已提交的值（2970-2992），Restore* 反向回滚（3344-3360）。
- 搜索时两份是混着用的：选哪个子工具看 **tmp** 训练索引（2452）；搜索框、第二参考点开关看**已提交**的 TrainGuiParam（2088、2162）；个数/阈值/角度看 **tmp** 搜索参数（2028-2056）；清晰度基准看已提交的 TrainResult（2135）。运行期（LoadModelFromFile 同时给两份赋值，2896-2905）两份相同，只有调参界面里才会不同。
- 子工具索引 `m_nBaseRoughSearchToolIndex`：0 几何、1 区域、2 固定点（Train 1793-1822、Search 2446-2480）；其他值时 Train/Search 返回 false，且不设错误号。

### 2 参数表（键名＝Model.xml 元素名）

| 段 | 键 | 类型/单位 | 缺省 | 含义与用途 |
|---|---|---|---|---|
| TrainDataParam | ImageChannel | long | 0 | 彩色图转灰：0＝GetGrayImage（注释写 (R+G+B)/3），1 R，2 G，3 B（BaseSearchTool.cpp:180-203）；灰度图直接用 |
| | BaseRoughSearchToolIndex | int | 0 | 0 几何 / 1 区域 / 2 固定点 |
| | CoarseScale | 枚举 1..6 | 结构体 CoarseScale1；工具构造取 sv 缺省（749） | 区域工具最粗金字塔层：1 原图、2 1/2、3 1/4、4 1/8、5 1/16、6 1/32（svDef.h:279-287） |
| | Accuracy | 枚举 | AccuracyFine=2（748） | 1 VeryFine / 2 Fine / 4 Coarse（svDef.h:271-276） |
| | AngleLow / AngleHigh | 度 | −10 / +10 | **区域工具**的训练角度范围，搜索角度在训练时就定死 |
| | CycleNumber | int | 1 | 区域工具旋转周期 SetDofRotateCycle，用于对称件（例如 2 表示 180° 对称）；注释说“通过周期可以划分训练搜索区间” |
| | Grau | double | 2.0；工具构造取 GetGranularity()（744） | 几何颗粒度 |
| | NoiseThre | long，传入时截成 unsigned char | 10 | 几何噪声（边缘幅值）阈值，有效范围 0–255 |
| | LengthThre | long | 20 | 几何细节特征（边链）最短长度 |
| | MaskEnable | 0/1 | 0 | 掩模训练（要有 Mask.bmp） |
| TrainGuiParam | PatternTrainRect{OriginX,OriginY,SizeX,SizeY} | 像素 | 中心 (350,240) 100×100 | 区域模板框（轴对齐） |
| | QuickTrainAffineRect{CenterX,CenterY,XLength,YLength,XRotation,Skew} | 像素/弧度 | 中心 (350,240) 100×100，0，0 | 几何模板仿射框 |
| | SearchRect{OriginX,OriginY,SizeX,SizeY} | 像素 | 中心 (350,240) 652×380 | 两种工具共用的搜索 ROI |
| | ModelPoint{CenterX,CenterY,ModelPointVisible} | 像素 | (350,240) | 参考点＝模板原点 |
| | SecondModelPoint{CenterX,CenterY,SecondModelPointVisible} | 像素 | (200,240)，不可见 | 第二参考点 |
| | FixedPosMode / FixedPosMode2 | 0 eImageCenter / 1 eAnyPoint | 1 | 固定点工具的主点/第二点取法（BaseSearchTool.h:57-62） |
| SearchDataParam | SearchNum | int | 1 | 几何 SetNumToFind / 区域 SetAcceptNum |
| | EnableSharpScore / SharpThre | 0/1，比值 | 0 / 0.5 | 清晰度复核 |
| | AcceptScore | 0–1 | 0.8 | 几何：SetAcceptThreshold(s) 直接用；区域：SetAcceptScore(s)＝混淆阈值 s、接收阈值 0.9s（svPatternSearchRot.h:102，与 BaseRoughSearchTool.h:107 注释一致） |
| | AngleLow / AngleHigh | 度 | ±5 | 只有几何工具搜索时用 |
| | SizeLow / SizeHigh | 倍率 | 1.0 / 1.0 | 只有几何工具用 |
| | CoordSortEnable / Method / OrderX / OrderY / Gap | 0/1，枚举，像素 | 0 / 0 XOnly / 1 升序 / 1 升序 / 64 | Method：0 XOnly、1 YOnly、2 先 X 后 Y、3 先 Y 后 X；Order：0 降序、1 升序（svDef.h:136-149） |
| TrainResult | ModelX/Y、SecondModelX/Y、Sharpness | 像素 | 0、0、1.0 | 训练图里的模板原点、第二参考点、模板清晰度 |
| CamParam | CamHeight / CamWidth | int | 基类缺省 480 / 752（BaseSearchTool.cpp:23-24） | GUI 缩放基准 |

不持久化的字段：`m_bDlgGUIMask`（只表示掩膜编辑控件的同步方向）、`m_bTrainRectVisible`、`m_bSearchRectVisible`、`m_bQuickFeature`、SearchGuiParam 的两个可见性开关。

### 3 训练

**3.1 几何 QuickToolTrain（1475-1606）**
1. 训练标志清零、错误号清零，从 GUI 回读训练框和参考点（UpdateTrainGuiData(true)）。
2. 依次 SetGranularity(Grau)、SetNoiseThre(NoiseThre)、SetLengthThre(LengthThre)，任一失败：错误号 −1，返回。
3. 启用掩模时从掩膜编辑控件取掩模图。
4. 训练图 PixelSize≠1 时新建 Gray8 缓冲，按 ImageChannel 把训练图和掩模图都转灰（返回值不检查）。
5. Train(图[, 掩模], QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)。失败时先刷新 GUI，把上次成功留下的特征轮廓隐藏（1554），错误号 −1。
6. 清晰度：scImageSharpness 在 `QuickTrainAffineRect.BoundingBox()` 上算，结果存 TrainResult.Sharpness；算不出来记 1。
7. GetModelOrigin → ModelX/Y；SecondModelX/Y 直接取 GUI 上第二参考点（训练图坐标，不变换）。
8. 提交：标志置真，训练图、掩模、训练参数、训练结果写入已提交副本。
- 几何工具的角度/尺度自由度**不在训练时设**，每次搜索时再设（2042-2060）。

**3.2 区域 PatternToolTrain（1608-1751）**
1. 同上清零、回读。
2. SetDofRotateCycle(CycleNumber)、SetAccuracy、SetCoarsestScale，失败错误号 −11。
3. 角度：若 |AngleLow − AngleHigh| < DBL_EPSILON，用 SetDofNominalRotate(AngleLow)；否则 SetDofZoneRotate(Low, High, 360°)。源码注释写“必须在训练时设置角度”（1637）。
4. 掩模与转灰同 3.1。
5. Train(图[, 掩模], ModelPoint 作原点, &PatternTrainRect)；失败错误号 −11（这里**不**刷新 GUI）。
6. 清晰度在 PatternTrainRect 上算。
7. GetPatternOrigin → ModelX/Y；第二参考点同 3.1。
8. 提交。

**3.3 固定点 FixToolTrain（1753-1789）**
- FixedPosMode==eImageCenter 时参考点＝(W/2, H/2)，W/H 是训练图宽高（int 相除向下取整）；FixedPosMode2 同理作用于第二参考点。
- TrainResult 就是这两点；推回 GUI；恒返回成功（不清错误号）。

### 4 搜索

**4.1 公共前处理**：Search（2446-2480）先 ClearResult（清结果 GUI 和结果数组）、错误号置 0，再分派。三种搜索都会：搜索图 PixelSize≠1 时建 Gray8 并 GetProcessImage，失败时错误号分别为几何 −1、区域 −11、固定 −21。

**4.2 几何 QuickToolSearch（2019-2196）**
1. 未训练：错误号 −2。
2. 下发参数：SetNumToFind(SearchNum)、SetAcceptThreshold(AcceptScore)、SetDofZoneRotate(AngleLow, AngleHigh, 360°)（上下限相等也走 Zone）、SetDofNominalSize(1.0)、SetDofZoneSize(SizeLow, SizeHigh, 5)；任一失败错误号 −1。
3. Execute(灰度图, 已提交的 SearchRect)；失败或结果数 ≤0：错误号 −1。
4. 启用排序时调用 SortByCoordXY(Gap, Method, OrderX, OrderY)，bImageCoord 用缺省 TRUE（svQuickSearch.h:212）。
5. 对 i < min(结果数, MAXRESNUM=50) 逐个处理：
   - 清晰度复核（启用时）：r = sharp(搜索图, result.m_MatchRect) / TrainResult.Sharpness，r < SharpThre 就跳过这个结果。**sharp 计算失败时不跳过**。
   - 计算第二参考点（§5）。
   - 组装 CSearchResult：`m_dPosX/Y` = GetPosition()（模板原点在搜索图中的位置，不是匹配框中心）；`m_dAngle` = GetRotate()，单位度；`m_dScore` = GetScore()；第二参考点开关打开时写 `m_vdAuxiliaryPosX/Y[0]`；`m_vTrainSearchRect` 追加一个 {m_searchRect=MatchRegion, m_bFindRect 保持 FALSE}。
   - push_back，并画匹配框、主点十字、第二点十字（第二点十字无论开关都会建，只是可见性受控）。
6. 全部被清晰度复核刷掉时结果数组为空，返回 false，**错误号保持 0**（2187-2190）。
7. 成功时提交 tmp 搜索参数，返回 true。

**4.3 区域 PatternToolSearch（2198-2350）**
- 未训练：错误号 −12。下发 SetAcceptNum(SearchNum)、SetAcceptScore(AcceptScore)，失败 −11。
- **不设角度和尺度**：用训练时定下的角度区间；SearchDataParam 里的 AngleLow/High、SizeLow/High 对区域工具不起作用。
- Execute(图, SearchRect)；失败或 0 个结果：−11。排序、清晰度、组装、第二参考点与 4.2 完全相同（原点取 GetPatternOrigin）。

**4.4 固定点 FixToolSearch（2352-2443）**
- 未训练：错误号 −22。
- 主点：已提交的 FixedPosMode==eImageCenter 时取搜索图 (W/2, H/2)，否则取已提交的 ModelPoint。角度 0，得分 1。
- tmp 的第二参考点开关打开时，按 FixedPosMode2 取 (W/2, H/2) 或已提交的 Aux0ModelPoint 写入 `m_vdAuxiliaryPosX/Y[0]`。
- 不画匹配框；恒产生 1 个结果，返回 true。

**4.5 取结果**：GetResultNum 返回数组大小，GetResult 下标越界返回 false（2483-2499）。

**错误码表**（GetResultErrInfo 3464-3547，文本前缀 `Err:%d`）

| 码 | 英文 | 中文 | 触发 |
|---|---|---|---|
| 0 | （空格） | （空格） | 成功；或清晰度复核把结果全刷掉 |
| −1 | Quick Tool Search failed | 几何工具定位失败 | 几何训练失败、参数下发失败、转灰失败、Execute 失败、0 个结果 |
| −2 | Quick Tool Train is NG | 几何工具训练未成功 | 几何未训练就搜索 |
| −11 | Pattern Tool Search failed | 区域工具定位失败 | 区域训练/参数/转灰/Execute 失败、0 个结果 |
| −12 | Pattern Tool Train is NG | 区域工具训练未成功 | 区域未训练就搜索 |
| −21 | Fix Tool Search failed | 固定位置工具定位失败 | 固定点转灰失败 |
| −22 | Fix Tool Train is NG | 固定位置工具训练未成功 | 固定点未训练就搜索 |

### 5 第二参考点公式与用途
记训练时的模板原点为 O（GetModelOrigin / GetPatternOrigin，训练图像素坐标），第二参考点为 A（TrainResult.SecondModelX/Y），搜索结果位置为 P、角度为 θ（度转弧度），旋转矩阵 R(θ) = [[cosθ, −sinθ], [sinθ, cosθ]]。代码先算平移 T = P − R·O（2150-2151），再算 A′ = R·A + T（2153-2154），化简后：

  **A′ = P + R(θ)·(A − O)**

- 只有旋转加平移，**没有尺度**：几何工具即使 SizeLow≠SizeHigh 找到了缩放后的件，A′ 也不乘尺度。
- 图像坐标 y 向下，θ 的正向就是 sv 库的正向。复刻时要和所选匹配库的角度方向对齐，必要时取反。
- 只有已提交的 `m_bAux0ModelPointVisible` 为真时才写 `m_vdAuxiliaryPosX/Y[0]`；`m_vdAuxiliaryAngle[0]` 从来不写，一直是 0。
- 上层用途：`vcBaseVisionAlign::SearchProcess_TargetMultiMarkMode`（vsBaseVisionAlign.cpp:54206）和 `SearchProcess_ObjectMultiMarkMode`（:54323）在“2 位置不分离 / 4 位置目标对象分离”的平台配置下，若工具类型是 101 或 105，就把位置 0 的 `m_vdAuxiliaryPosX/Y/Angle[k]` 当作第 k+1 个 Mark 点（:54230-54263）。也就是说，101 的第二参考点用来做**一个相机视野里两个 Mark** 的对位，第二个 Mark 的角度恒为 0。

### 6 清晰度
`scImageSharpness::Execute(image, roi, d)`：sv 库的“相关”法清晰度，量程 0–1000，大于 80 一般认为清晰（svImageSharpness.h:14）。训练时存绝对值（现场 48.8–137.7），搜索时比较比值 r = d_search / d_train，阈值缺省 0.5。训练用训练框（几何取仿射框的外接矩形），搜索用匹配结果的外接矩形 m_MatchRect。

### 7 持久化（一个模板一个目录）
**SaveModelToFile（2920-3072）**
- 目录不存在就 CreateDirectory（只建一级）。
- Model.xml：`<?xml version="1.0" encoding="UTF-8" ?>`，根 `Config` 下依次是 ToolType、CamParam{CamHeight, CamWidth}、TrainDataParam、TrainGuiParam、SearchDataParam、SearchGuiParam（空）、TrainResult。浮点数用 `%f`（6 位小数），布尔和枚举用 `%d`。读取是按顺序 FindElem，复刻时写出顺序要保持一致（§2 表的顺序就是写出顺序）。
- Model.bmp ← 已提交的整幅训练图。现场 1280×1024 的 8 位图文件大小 1,311,798 B，正好是 1078 字节头加调色板再加像素。
- Mask.bmp ← 掩模（MaskEnable 且掩模有效时才写）。
- Model.ptq（index 0，scQuickSearchTool 二进制）或 Model.pts（index 1，scPatternSearchRot 二进制，现场约 1.31 MB，说明里面带了整幅训练图）；index 2 不写模板文件。

**LoadModelFromFile（2668-2918）**：任何一步失败都直接返回 false，成员保持原样。成功后 tmp 和已提交两份同时赋值，**三个训练标志全部置真**（2909-2911），然后刷新 GUI。
**LoadModelTrainPatternImage（2502-2665）**：只要 ToolType、TrainDataParam、TrainGuiParam 和 Model.bmp；按 index 裁 QuickTrainAffineRect.BoundingBox() / PatternTrainRect.BoundingBox() / 整图，给模板库做预览。

**现场样例**（`Bin/x64/VSConfig/WS{0,1,2}/…/Model.xml`，16 份 ToolType=101、2 份 301，用 `_tmp/s11_models.py` 统计）：
- 全部是 index=1（区域）、CoarseScale=5（1/16）、Accuracy=2、Grau=4.0、MaskEnable=0、SearchNum=1、AcceptScore=0.8、搜索角 ±5、不排序、CoordSortOrderX/Y=0（降序，跟代码缺省 1 不一样，可能是界面按下拉框序号存的，留给 UI 分片核实）、不做清晰度复核、第二参考点不可见、FixedPosMode=1。
- 训练角：Jobs 下 ±5°，JobCalibs（标定模板）±15°。
- Sharpness：对象模板 49–54，目标模板 136–138，标定模板 48.8。
- 示例（WS0/Jobs/001/ObjectModels/Pos0_M0）：PatternTrainRect 118×124 @ (323, 489)，SearchRect 674×995 @ (0, 0)，ModelPoint (401.57, 530.27) 与 TrainResult.ModelX/Y 相同（区域工具的原点就是训练时传入的参考点）。
- 目录命名：`Jobs/<产品号>/{ObjectModels,TargetModels,VirtualObjectModels,InspectModels}/Pos<位置>_M<模板序号>/`，标定用 `JobCalibs/<号>/CalibModels/Pos<n>_M0/`。

### 8 GUI 与相机尺寸自适应（和算法无关，只摘要）
- 训练元素键：`<GUID>_PatternTrainRect`、`_QuickTrainRect`、`_ModelPoint`、`_SecondModelPoint`、`_SearchRect`、`_QuickTrainFeature`、小窗里的 `_FeatureChain`；掩膜控件用固定键 `_EditMask`（没有 GUID 前缀）。结果键：`<GUID>_SearchResultRect<n>`、`_SearchResultCross<n>`、`_SearchResultSecondCross<n>`。
- 颜色：训练框蓝 RGB(0,0,255)、线宽 1；结果框绿；十字红、40×40；特征链绿、2 px。
- SetGuiByCam(W, H)（3210-3239）：W 或 H 小于 1 时拒绝；|W − CamW| < 10 **或** |H − CamH| < 10 时直接返回、不缩放；否则所有训练 GUI 元素 x 乘 W/CamW、y 乘 H/CamH（十字的高也按宽的比例缩放），最后更新 CamW/CamH。

### 9 二次粗定位工具（107）
- 头文件和源文件都和 101 一样：名字归一化后 diff 为零（`_tmp/s11_diff.py`）。行为、错误码、XML 结构完全相同，只有 XML 键 `BaseRoughSecondSearchToolIndex`（Second.cpp:13、60）和 ToolType=107 不同。
- 工厂 `vcBaseVisionAlign::CreateSearchTool` 里 107 分支被注释掉了（vsBaseVisionAlign.cpp:41262-41266）；DlgSearch 里创建它的代码也被注释（DlgSearch.cpp:1978-2012、2865-2868）；对话框 DlgBaseRoughSecondSearchTool.cpp 整个文件都是注释。只有 DlgSearchToolModelLibrary.cpp:2315 给了名称字符串。结论：功能还在开发中，运行期走不到。复刻时不用实现，读到 ToolType 107 时按 101 同构处理或者直接拒绝都可以。

### 10 拾取专用工具（106）的数据结构（BaseRoughSpeciPickSearchTool.h）

**10.1 训练 Data（8-104）**
- 主粗定位：字段与 101 相同（index 0/1 表示几何/区域、Mask、CoarseScale1、AccuracyFine、±10°、周期 1、Grau 2、Noise 10、Length 20、DlgGUIMask）。
- 四条找线（数组长度 BASE_RECT_LINE_TOOL_NUM=4）：`m_bLineParaSame`=true（四条线共用一套参数）、局外点 OutPointNum 10、对比度阈值 10.0、滤波半宽 1、边缘极性 eDontCare(2)、双边缘 false、按分数排序 true、拟合点序号 0。
- 第二粗定位（字段带后缀 1）：index1、Mask1、CoarseScale1、Accuracy1、角度 ±10、Cycle1、Grau1 2、Noise1 10、Length1 20、DlgGUIMask1。

**10.2 训练 Gui（107-210）**
- 主定位：PatternTrainRect、QuickTrainAffineRect、SearchRect、ModelPoint（含可见性）、m_bQuickFeature、训练框/搜索框/找线的可见性。
- 找线卡尺 [4]：卡尺数 20，起点和终点都是 (100,100)（缺省是退化线段），投影长度 20，搜索长度 100，搜索方向 π/2，卡尺掩膜 `vector<double>` 与 `vector<bool>`，EnableMask false，CaliperVisible false。
- 第二粗定位：PatternTrainRect1、QuickTrainAffineRect1、SearchRect1、ModelPoint1，第二参考点 Aux0ModelPoint（缺省不可见）。
- 双吸头（20240628 wm）：`m_Hand1SearchRect` / `m_Hand2SearchRect`（吸头 1/2 的搜索区）、`m_Search1HideRect` / `m_Search2HideRect`（吸头 1/2 的屏蔽区）、`m_bDoublePick` 缺省 **true**、`m_bSearchShieldHand1/2` 缺省 false、`m_bEnableRect` 缺省 true（启用矩形定位，即四条找线）、`m_HideRectColor` 青色 RGB(0,255,255)。

**10.3 搜索 Data（213-313）**
- 主搜索：字段同 101（SearchNum 到 CoordSortGap）。
- `m_nCornerResult`：输出哪个结果点（.cpp 里有对应的 switch，例如 5756）。
- 夹角判定：`m_bCornerAngle`（缺省 FALSE）、`m_dCornerAngle`（计算值）、`m_dCornerAngleReal`（名义输入值）、`m_dCornerAngleRange`（容差）、`m_nLineAngleMode`。
- 第二粗定位复核：`m_bRoughCheckTool1`（缺省 FALSE）加一整套带后缀 1 的搜索参数。

**10.4 搜索 Gui（316-363）**：结果框/参考点/线/交点的可见性，每条线的显示模式和是否显示拟合点；拟合点 OK 为黄 RGB(255,255,0)，NG 为红 RGB(255,0,0)。

**10.5 训练结果（366-419）**：ModelX/Y、Sharpness、四条线训练时的端点 LineStart/End[4]、ModelX1/Y1、Sharpness1、SecondModelX/Y。

**10.6 类声明要点（423-659）**
- `ExeRoughToolCheck(img, 训练参考点, 搜索参考点, 搜索角度, out 仿射框)` 及 Quick/Pattern 两个版本：用主定位结果把第二粗定位区域变换到当前件上，再做复核。
- `BaseQuickToolSearch_NoRect` / `BasePatternToolSearch_NoRect`：不启用矩形（不找线）时走的路径。
- `PosInSearchHandRect(point, rect)`：判断点是否在吸头矩形内。实现（SpeciPick.cpp:11292-11304）用严格不等式 UL.x < x < UR.x 且 UL.y < y < LL.y。
- 成员：主、第二各一套 scQuickSearchTool + scPatternSearchRot；`scFindLine m_FindLineTool[4]`；GUI 静态数组 `m_GuiSearchResultRect1[MAXRESNUM*2]`（训练框加搜索框）、`m_GuiSearchResultLineCross[50*4]`、`m_GuiSearchLine/LineSeg[4][50]`、拟合点 `scGuiCoordCross[4][4096]`（每个工具实例常驻 16384 个 GUI 对象）、`m_GuiSearchResultHandCross[50]`。
- 被注释掉的 `m_SearchResultArray_DoublePick`（596）：原先打算把双吸头结果单独存一份，现在和普通结果共用 `m_SearchResultArray`。

**10.7 双吸头分配规则（对照摘要，以 SpeciPick.cpp 分片为准）**
- 结果字段（BaseSearchTool.h:203-233）：`m_nResultPickIndex`（−1 未分配 / 1 吸头 1 / 2 吸头 2）、`m_vdHandPickPosX/Y[2]`（两个吸头的取料点像素坐标）、`m_nEmptyProductNum`、`m_nEdgeProductNum`、`m_nCurProductNum`。
- 流程（SpeciPick.cpp:6313-6374、7102-7242）：`searchResult` 声明在循环外，每轮先把 HandPickPos 清零、index 置 −1；按排序后的顺序遍历；`center` 取**匹配仿射框中心**（不是模板原点）。开启 m_bDoublePick 时：
  - center 严格落在 Hand1SearchRect 内，并且吸头 1 还没分配：如果开了屏蔽 1 且 center 严格落在 Search1HideRect 内，就跳过；否则 index=1，HandPickPos[0]=center，锁定吸头 1。
  - 接着独立判断吸头 2（Hand2SearchRect / Search2HideRect），满足就 index=2，HandPickPos[1]=center。同一件同时落在两个区时 index 被改成 2，但两个 HandPickPos 都会写。
  - 每个结果都 push 进结果数组，不管有没有分到吸头。每个吸头只取**第一个**满足条件的件，所以“先取谁”由坐标排序决定。
  - `searchResult` 复用会不会把向量字段（找线结果等）累积到后面的元素，留给 SpeciPick 分片核实。

## 接口与调用关系

**本范围调用的东西**
- sv 库 `scQuickSearchTool`（Include/svQuickSearch.h）：SetGranularity / SetNoiseThre / SetLengthThre / Train / GetModelOrigin / GetTrainFeatures(FullImage) / GetTrainModelImage / GetTrainRectRegion / SetNumToFind / SetAcceptThreshold / SetDofZoneRotate / SetDofNominalSize / SetDofZoneSize / Execute / GetResultNum / GetResult / SortByCoordXY / Save|LoadTrainModelToBinaryFile；结果类 `scQuickSearchResult : scPose`，GetPosition 返回 sc2Vector、GetRotate 返回 scDegree（svPose.h:12-14）。
- sv 库 `scPatternSearchRot`（svPatternSearchRot.h）：SetDofRotateCycle / SetAccuracy / SetCoarsestScale / SetDofNominalRotate / SetDofZoneRotate / Train / GetPatternOrigin / GetPatternImage / GetTrainRectRegion / SetAcceptNum / SetAcceptScore / Execute / SortByCoordXY / 二进制存取。
- `scImageSharpness::Execute`（svImageSharpness.h）；`scDIB`（Init/GetImage/Write）；`cpImage`（PixelSize/CreateImageBuffer/GetSubImage）；`vcXMLConfigurator`。
- 基类 `CBaseSearchTool::GetProcessImage`（BaseSearchTool.cpp:167-206）、`CreateGUID`、`GetResultErrNumber`。
- GUI：scGuiDisplay、交互容器、静态容器、scGuiRect/AffineRect/Cross/Featurelet/EditMask。

**调用本范围的地方**
- 工厂与克隆：`vcBaseVisionAlign::CreateSearchTool`（vsBaseVisionAlign.cpp:41245，101 分支 41257-41261，106 分支 41298）、`CloneSearchTool`（:41360，101 分支 41372-41376，106 分支 41421）。
- 多 Mark 模式读第二参考点：vsBaseVisionAlign.cpp:54206、54323（见 §5）。
- 调参界面：DlgSearch.cpp:1939-1968、2844-2847（new CBaseRoughSearchTool 和参数对象）；DlgBaseRoughSearchTool.cpp:266-308、402-1098（把 m_nBaseSearchToolIndex 设为 0，读写参数）；DlgBaseQuickTool.cpp:95-101 / 583-588、DlgBasePatternTool.cpp:72-78 / 586-591、DlgBaseFixTool.cpp:65-122 按 eBaseRoughSearchTool 强转参数；106 的界面在 DlgBaseQuickTool.cpp:239/715、DlgBasePatternTool.cpp:224/678、DlgBaseRectTool.cpp:125/147、DlgBaseRectInspectTool.cpp:62-886。
- 名称字符串：DlgSearchToolModelLibrary.cpp:2312-2317。
- 本范围**不涉及任何 PLC 指令或寄存器**，结果交给对位流程使用。

## 复刻要点
1. ToolType 的数值：101 基础粗定位、106 拾取专用、107 二次粗定位（BaseSearchTool.h:74-81）。Model.xml 必须写相同的值。
2. 子工具索引 0/1/2 的含义、XML 键 `BaseRoughSearchToolIndex`、模板文件名 Model.xml / Model.bmp / Mask.bmp / Model.ptq / Model.pts，以及 XML 元素的顺序。ptq/pts 是 sv 的私有二进制，没法解析；要“直接吃 BetterVision 的模板目录”，只能用 Model.bmp 加 XML 里的训练框（PatternTrainRect / QuickTrainAffineRect / ModelPoint）重新训练。
3. 区域工具：角度区间在训练时定死，上下限相等时用名义角；AcceptScore s 的含义是接收阈值 0.9s、混淆阈值 s。几何工具：每次搜索都下发角度 Zone(Low, High)、尺度 Zone(SizeLow, SizeHigh) 和接收阈值 s。
4. 结果语义：位置是“训练时用户放的参考点十字”在当前图里的位置，不是匹配框中心；角度单位度，相对于训练姿态；得分 0–1。
5. 第二参考点用 A′ = P + R(θ)(A − O)，不含尺度，角度槽位写 0。
6. 清晰度复核：比值 d_search/d_train，阈值缺省 0.5；计算失败不过滤；全部被过滤时返回失败但错误号是 0。
7. 固定点：图像中心用整数 W/2、H/2（奇数宽度向下取整），角度 0，得分 1，恒 1 个结果。
8. 候补：最多 min(SearchNum, 50) 个；先排序后过滤；GetResult(0) 是排序后第一个通过复核的结果（上层多数只用第 0 个）。
9. 错误码 −1/−2/−11/−12/−21/−22 及其文本要照搬，报警显示才能一致。
10. 彩色图按 ImageChannel 0..3 转灰。
11. 读 XML 时缺任何一个键就整体失败。复刻读 BetterVision 文件时可以放宽，但写出时必须全键、同序。
12. Quartz/HALCON 的对应建议（不是原样行为，需要用现场 Model.bmp 加 XML 训练框重训后比对位姿来验证）：几何工具约等于 shape model（Grau 对应金字塔/采样，NoiseThre 对应 MinContrast，LengthThre 对应 MinSize）；区域工具约等于 NCC model（CoarseScale 对应 NumLevels，Accuracy 对应亚像素精化方式，CycleNumber=n 对应 AngleExtent=360°/n）；AcceptScore 的 0.9 折算要单独实现。

## 疑点与缺陷
1. **SetGuiByCam 条件用了 `||`**（3213）：只要宽或高任一项差值小于 10 就不缩放，例如 1280×1024 → 1280×960 不会缩放。疑应为 `&&`。十字的高按宽比例缩放（3230、3233），可能是有意保持正方形。
2. **m_pGuiTrainResultDisplay / m_hTrainResultDispWnd 在构造函数里没有初始化**（657-803），析构时 ClearAllGui → ClearTrainGui（3258）会读到野指针，只是靠 IsWindow(垃圾句柄) 返回假才没出事。
3. 拷贝构造：类型不符时在所有成员初始化之前就 return（808-811）；而且会改动源对象（915-916 对源对象调用 Update*GuiData(true)）。
4. IsTrained / SetTrainState 依赖基类里表示 UI 标签页的 m_nBaseSearchToolIndex（1905、1924）；运行期它是 −1，IsTrained 恒为 false，SetTrainState 不起作用。目前只有 UI 调用它们。
5. FixToolSearch 的第二参考点开关取 tmp（2401），主点模式却取已提交值（2380）；第二点十字不管开关都画（2430）。UpdateSearchResultGuiDisplay 里第二点可见性取已提交值（1319），其他取 tmp。
6. 第二参考点不考虑尺度（2150-2154），几何工具开了尺度范围时第二点会偏。
7. 清晰度复核把结果全刷掉时返回 false，但 m_nResultErrNumber 仍为 0（2187-2190），界面显示 `Err:0 `。
8. 几何训练失败会刷新 GUI（1554），区域训练失败不会（1700-1704），旧轮廓残留的问题只在几何这边修了。
9. FixToolTrain 不清错误号。
10. LoadModelFromFile 不管 index 是多少都把三个训练标志置真（2909-2911）。比如 index=2 时 m_bQuickTrainOK 也是真，界面切到几何子工具后不重训也能“搜索”，但 sv 对象没训练过，Execute 失败返回 −1。
11. 区域工具搜索不用 SearchDataParam 的角度和尺度，界面和 XML 却照样保存，容易误导。
12. 几何搜索 SetDofZoneSize 的 dupRange=5（2056）是魔数；角度上下限相等时仍用 Zone，没有像区域训练那样改用名义角。
13. 掩膜控件的键 `_EditMask` 没有 GUID 前缀（1261、3254），多个工具共用一个显示控件时会互相删掉对方的掩膜控件。
14. 没开掩模时仍会对空掩模做 CreateImageBuffer 加 GetProcessImage（1523-1524），返回值被忽略。
15. 现场 CoordSortOrderX/Y=0（降序）和结构体缺省的升序（1）不一致，需要 UI 分片确认映射关系。
16. BaseRoughSecondSearchTool 整份是死代码（运行期到不了），而且和 101 完全重复。
17. SpeciPick.h 重复写了 `#pragma once`（1、3）；`m_GuiSearchResultLineFitPoint[4][4096]` 让每个实例常驻 16384 个 GUI 对象，内存开销大。
18. SpeciPick 双吸头：同一件落在两个吸头区的交叠处时，m_nResultPickIndex 先写 1 再被改成 2（对照 7123 / 7187）。
