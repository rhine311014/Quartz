# search-08 线定位工具（粗定位 + 找线）与 QR 读码工具（粗定位 + 读码）

范围：`VisionASM10/BaseRoughLineSearchTool.cpp`（1–5958 全读）、`VisionASM10/BaseRoughQRCodeReadTool.h`（1–389 全读）、`VisionASM10/BaseRoughQRCodeReadTool.cpp`（1–4511 全读）。三份均 UTF-8 BOM。
为核对类型/缺省值，另查阅（不属本分片，只引用）：`BaseRoughLineSearchTool.h`、`BaseSearchTool.h/.cpp`、`Include/svCodeQR.h`（GBK）、`Include/svAngle.h`、`Include/svQuickSearch.h`、`Include/svPatternSearchRot.h`、`vsXYDVisionAlign.cpp:46999-47400`。
说明：任务提到的“拾取专用工具的取点规则与双吸头分配”不在本分片（属 `BaseRoughSpeciPickSearchTool`，`vsBaseVisionAlign.cpp:41298` 处创建），本笔记不涉及。

## 覆盖清单

### BaseRoughLineSearchTool.cpp（83 个函数）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CBaseRoughLineSearchTrainDataParam::SaveModelToFile | 16-95 | 写训练数据参数（粗定位参数 + LineTrainData_i 找线参数） |
| CBaseRoughLineSearchTrainDataParam::LoadModelFromFile | 97-276 | 逐键读回，缺任一键返回失败 |
| CBaseRoughLineSearchTrainGuiParam::SaveModelToFile | 278-413 | 写训练框、搜索框、参考点、LineTrainGUI_i（卡尺几何 + 掩膜） |
| CBaseRoughLineSearchTrainGuiParam::LoadModelFromFile | 415-709 | 对应读回 |
| CBaseRoughLineSearchSearchDataParam::SaveModelToFile | 711-759 | 写搜索个数、清晰度、分数、角度/尺度、坐标排序；夹角判定键已注释 |
| CBaseRoughLineSearchSearchDataParam::LoadModelFromFile | 761-898 | 对应读回 |
| CBaseRoughLineSearchSearchGuiParam::SaveModelToFile | 900-920 | 写 LineSearchGui_i（拟合点显示、线/线段显示模式） |
| CBaseRoughLineSearchSearchGuiParam::LoadModelFromFile | 922-955 | 对应读回 |
| CBaseRoughLineSearchTrainResult::SaveModelToFile | 957-993 | 写模板参考点、清晰度、训练时线段端点 |
| CBaseRoughLineSearchTrainResult::LoadModelFromFile | 995-1073 | 对应读回 |
| CBaseRoughLineSearchTool::CBaseRoughLineSearchTool() | 1075-1275 | 默认构造：GUI 缺省几何、中英标签、参数缺省值 |
| CBaseRoughLineSearchTool::CBaseRoughLineSearchTool(&) | 1277-1448 | 拷贝构造：类型不符直接 return；按粗定位索引拷贝 Quick/Pattern 对象 |
| CBaseRoughLineSearchTool::operator= | 1450-1628 | 同拷贝构造逻辑，先清 GUI 与结果 |
| CBaseRoughLineSearchTool::~CBaseRoughLineSearchTool | 1630-1635 | 清 GUI、清结果 |
| CBaseRoughLineSearchTool::GetSearchToolType | 1638-1641 | 返回 eBaseRoughLineSearchTool(=102) |
| CBaseRoughLineSearchTool::SetDisplay | 1644-1666 | 绑定显示控件并刷新 |
| CBaseRoughLineSearchTool::SetTrainResultDisplay | 1669-1682 | 绑定训练结果小窗 |
| CBaseRoughLineSearchTool::GetDisplay | 1686-1689 | 取显示控件 |
| CBaseRoughLineSearchTool::GetTrainResultDisplay | 1692-1695 | 取训练结果小窗 |
| CBaseRoughLineSearchTool::SetGuiKeyText | 1698-1713 | 换 GUI 键前缀（空或相同则 false） |
| CBaseRoughLineSearchTool::GetGuiKeyText | 1716-1721 | 取 GUI 键前缀 |
| CBaseRoughLineSearchTool::ShowTrainGui | 1724-1731 | 训练 GUI 显隐 |
| CBaseRoughLineSearchTool::ShowTrainResultGui | 1734-1737 | 空实现返回 false |
| CBaseRoughLineSearchTool::ShowSearchResultGui | 1740-1747 | 结果 GUI 显隐 |
| CBaseRoughLineSearchTool::UpdateTrainGuiDisplay | 1750-1902 | 按页签索引决定显示 Quick/Pattern 框或找线框 |
| CBaseRoughLineSearchTool::UpdateSearchResultGuiDisplay | 1904-2020 | 结果图元显隐与入静态容器 |
| CBaseRoughLineSearchTool::UpdateGuiDisplay | 2022-2031 | 训练+结果+掩膜三者刷新 |
| CBaseRoughLineSearchTool::SetTrainDataParam | 2034-2049 | 类型校验后写入 tmp 训练数据参数 |
| CBaseRoughLineSearchTool::GetTrainDataParam | 2052-2067 | 读 tmp 训练数据参数 |
| CBaseRoughLineSearchTool::SetTrainGuiParam | 2070-2087 | 写 tmp GUI 参数并推到控件 |
| CBaseRoughLineSearchTool::GetTrainGuiParam | 2090-2107 | 先从控件回收再输出 |
| CBaseRoughLineSearchTool::SetTrainImage | 2110-2115 | 设 tmp 训练图 |
| CBaseRoughLineSearchTool::GetTrainImage | 2118-2123 | 取 tmp 训练图 |
| CBaseRoughLineSearchTool::SetMaskImage | 2126-2132 | 设掩膜并同步掩膜编辑控件 |
| CBaseRoughLineSearchTool::GetMaskImage | 2135-2145 | m_bDlgGUIMask 为假时从编辑控件取掩膜 |
| CBaseRoughLineSearchTool::QuickToolTrain | 2147-2273 | 几何（Quick）粗定位训练 |
| CBaseRoughLineSearchTool::PatternToolTrain | 2275-2415 | 区域（Pattern）粗定位训练 |
| CBaseRoughLineSearchTool::BaseToolTrain | 2417-2433 | “无粗定位”：直接置 Quick/Pattern 训练成功 |
| CBaseRoughLineSearchTool::LineToolTrain | 2435-2602 | 在训练图上执行找线，按角度类型存端点 |
| CBaseRoughLineSearchTool::Train | 2606-2651 | 按页签索引分派训练 |
| CBaseRoughLineSearchTool::GetTrainResultImage | 2654-2695 | 取模板图（Quick/Pattern 库图或整幅训练图） |
| CBaseRoughLineSearchTool::GetTrainResult | 2698-2713 | 输出 tmp 训练结果 |
| CBaseRoughLineSearchTool::SetTrainResult | 2715-2730 | 写 tmp 训练结果 |
| CBaseRoughLineSearchTool::IsTrained | 2733-2758 | 页签 0 看粗定位、1 看找线、其它（含 -1）false |
| CBaseRoughLineSearchTool::SetTrainState | 2760-2783 | 按页签置训练标志 |
| CBaseRoughLineSearchTool::SetSearchDataParam | 2786-2801 | 写 tmp 搜索数据参数 |
| CBaseRoughLineSearchTool::GetSearchDataParam | 2804-2819 | 读 tmp 搜索数据参数 |
| CBaseRoughLineSearchTool::SetSearchGuiParam | 2822-2839 | 写 tmp 搜索 GUI 参数 |
| CBaseRoughLineSearchTool::GetSearchGuiParam | 2842-2859 | 读 tmp 搜索 GUI 参数 |
| CBaseRoughLineSearchTool::QuickToolSearch | 2861-2997 | 页签 0 预览：只做几何粗定位并画框，不产出结果 |
| CBaseRoughLineSearchTool::PatternToolSearch | 2999-3111 | 页签 0 预览：只做区域粗定位并画框 |
| CBaseRoughLineSearchTool::BaseToolSearch | 3113-3128 | 页签 0 无粗定位：只校验标志 |
| CBaseRoughLineSearchTool::LineToolSearch | 3130-3230 | 页签 1 预览：在训练位置找线，不产出结果 |
| CBaseRoughLineSearchTool::BaseQuickToolSearch | 3232-3708 | 运行态：几何粗定位 → 变换找线框 → 找线 → 组结果 |
| CBaseRoughLineSearchTool::BasePatternToolSearch | 3710-4170 | 运行态：区域粗定位版本，逻辑同上 |
| CBaseRoughLineSearchTool::BaseLineToolSearch | 4172-4531 | 运行态：无粗定位，固定位置找线，分数恒 1.0 |
| CBaseRoughLineSearchTool::Search | 4534-4594 | 按页签 × 粗定位索引分派搜索 |
| CBaseRoughLineSearchTool::GetResultNum | 4597-4600 | 结果个数 |
| CBaseRoughLineSearchTool::GetResult | 4603-4613 | 取第 n 个结果（越界 false） |
| CBaseRoughLineSearchTool::LoadModelTrainPatternImage | 4616-4777 | 只读 Model.xml + Model.bmp，裁出模板区域图 |
| CBaseRoughLineSearchTool::LoadModelFromFile | 4780-5029 | 读全部参数、模板图、掩膜、ptq/pts；三个训练标志全置真 |
| CBaseRoughLineSearchTool::SaveModelToFile | 5031-5181 | 写 Model.xml / Model.bmp / Mask.bmp / Model.ptq 或 .pts |
| CBaseRoughLineSearchTool::UpdateTrainGuiData | 5183-5246 | 控件 ↔ tmp 训练 GUI 参数双向同步 |
| CBaseRoughLineSearchTool::UpdateSearchGuiData | 5248-5297 | 结果图元配色 |
| CBaseRoughLineSearchTool::UpdateDisplayEditMask | 5300-5321 | 掩膜编辑控件与 tmp 掩膜同步 |
| CBaseRoughLineSearchTool::ClearGraphicsArray | 5324-5334 | 清指针数组（不 delete，图元是成员数组） |
| CBaseRoughLineSearchTool::ClearAllGui | 5337-5344 | 清训练 + 结果 GUI |
| CBaseRoughLineSearchTool::ClearResult | 5347-5366 | 清结果数组与全部结果图元指针 |
| CBaseRoughLineSearchTool::SetGuiByCam | 5368-5409 | 相机分辨率变化时按比例缩放 GUI |
| CBaseRoughLineSearchTool::ClearTrainGui | 5411-5440 | 从交互容器移除训练图元 |
| CBaseRoughLineSearchTool::ClearResultGui | 5442-5500 | 从静态容器移除结果图元 |
| CBaseRoughLineSearchTool::GetPatternImage | 5503-5550 | 从 tmp 训练图裁模板区域 |
| CBaseRoughLineSearchTool::RestoreTrainParam | 5553-5560 | tmp ← 已提交训练参数，置 m_bDlgGUIMask |
| CBaseRoughLineSearchTool::RestoreSearchParam | 5563-5569 | tmp ← 已提交搜索参数 |
| CBaseRoughLineSearchTool::SetLanguage | 5570-5620 | 切换中英标签（仅 0/1） |
| CBaseRoughLineSearchTool::ShowSearchResultRect | 5622-5639 | 追加粗定位结果仿射框 |
| CBaseRoughLineSearchTool::ShowSearchResultCross | 5641-5674 | 追加粗定位结果十字（页签 0 才显示坐标标签） |
| CBaseRoughLineSearchTool::ShowSearchResultLineAuxiCross | 5676-5697 | 追加辅助点十字 |
| CBaseRoughLineSearchTool::ShowSearchResultLine | 5699-5723 | 追加无限长直线图元 |
| CBaseRoughLineSearchTool::ShowSearchResultLineSeg | 5725-5749 | 追加线段图元 |
| CBaseRoughLineSearchTool::FindLineUsePoint | 5751-5798 | 由“参与拟合”的首/末探测点求起点、终点、中点 |
| CBaseRoughLineSearchTool::ShowFindLineFitPoint | 5800-5836 | 画全部探测点（参与/剔除不同颜色） |
| CBaseRoughLineSearchTool::GetResultErrInfo | 5838-5955 | 错误码 → 中英文文字 |

### BaseRoughQRCodeReadTool.h（宏/结构体/类声明）

| 定义 | 起止行 | 作用 |
|---|---|---|
| tagBaseRoughQRCodeReadTrainDataParam（含构造 25-40、GetSearchToolType 42-45） | 7-50 | 粗定位训练参数 + `FindQRCodePara m_FindQRCodePara` |
| tagBaseRoughQRCodeReadTrainGuiParam（构造 70-78、GetSearchToolType 80-83） | 53-88 | 训练框/搜索框/读码框 m_TrainCodeRect/参考点/第二参考点 |
| tagBaseRoughQRCodeReadSearchDataParam（构造 117-141、GetSearchToolType 143-146） | 91-151 | 粗定位搜索参数 + 读码结果坐标排序（*Code 后缀） |
| tagBaseRoughQRCodeReadSearchGuiParam（构造 162-169、GetSearchToolType 171-174） | 154-179 | 结果显隐开关（不持久化） |
| tagBaseRoughQRCodeReadTrainResult（构造 192-201、GetSearchToolType 203-206） | 182-211 | 参考点、第二参考点、清晰度 |
| class CBaseRoughQRCodeReadTool | 215-388 | 工具类声明；成员 m_QRCodeTool(scQRCodeTool)、图元数组 [DmCodeTool_MaxResultNum=20] |

### BaseRoughQRCodeReadTool.cpp（82 个函数）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CBaseRoughQRCodeReadTrainDataParam::SaveModelToFile | 9-84 | 写粗定位参数 + FindQRCodePara 子节点（13 个键） |
| CBaseRoughQRCodeReadTrainDataParam::LoadModelFromFile | 86-254 | 对应读回 |
| CBaseRoughQRCodeReadTrainGuiParam::SaveModelToFile | 256-346 | 写 Pattern/Quick 训练框、搜索框、参考点、第二参考点、TrainCodeRect |
| CBaseRoughQRCodeReadTrainGuiParam::LoadModelFromFile | 348-572 | 对应读回 |
| CBaseRoughQRCodeReadSearchDataParam::SaveModelToFile | 574-625 | 写搜索参数 + 两组坐标排序参数 |
| CBaseRoughQRCodeReadSearchDataParam::LoadModelFromFile | 627-772 | 对应读回 |
| CBaseRoughQRCodeReadSearchGuiParam::SaveModelToFile | 774-777 | 空实现 |
| CBaseRoughQRCodeReadSearchGuiParam::LoadModelFromFile | 779-782 | 空实现 |
| CBaseRoughQRCodeReadTrainResult::SaveModelToFile | 784-802 | 写 ModelX/Y、SecondModelX/Y、Sharpness |
| CBaseRoughQRCodeReadTrainResult::LoadModelFromFile | 804-849 | 对应读回 |
| CBaseRoughQRCodeReadTool::CBaseRoughQRCodeReadTool() | 851-1010 | 默认构造 |
| CBaseRoughQRCodeReadTool::CBaseRoughQRCodeReadTool(&) | 1012-1164 | 拷贝构造 |
| CBaseRoughQRCodeReadTool::operator= | 1166-1329 | 赋值 |
| CBaseRoughQRCodeReadTool::~CBaseRoughQRCodeReadTool | 1331-1336 | 析构 |
| CBaseRoughQRCodeReadTool::GetSearchToolType | 1339-1342 | 返回 eBaseRoughQRCodeReadTool(=502) |
| CBaseRoughQRCodeReadTool::SetDisplay | 1345-1367 | 绑定显示 |
| CBaseRoughQRCodeReadTool::SetTrainResultDisplay | 1370-1383 | 绑定训练结果小窗 |
| CBaseRoughQRCodeReadTool::GetDisplay | 1387-1390 | 取显示 |
| CBaseRoughQRCodeReadTool::GetTrainResultDisplay | 1393-1396 | 取小窗 |
| CBaseRoughQRCodeReadTool::SetGuiKeyText | 1399-1414 | 换键前缀 |
| CBaseRoughQRCodeReadTool::GetGuiKeyText | 1417-1422 | 取键前缀 |
| CBaseRoughQRCodeReadTool::ShowTrainGui | 1425-1432 | 训练 GUI 显隐 |
| CBaseRoughQRCodeReadTool::ShowTrainResultGui | 1435-1438 | 空实现 false |
| CBaseRoughQRCodeReadTool::ShowSearchResultGui | 1441-1448 | 结果 GUI 显隐 |
| CBaseRoughQRCodeReadTool::UpdateTrainGuiDisplay | 1451-1571 | 页签 0 显示粗定位框，页签 1 显示读码框 |
| CBaseRoughQRCodeReadTool::UpdateSearchResultGuiDisplay | 1573-1648 | 结果图元显隐 |
| CBaseRoughQRCodeReadTool::UpdateGuiDisplay | 1650-1659 | 刷新三件套 |
| CBaseRoughQRCodeReadTool::SetTrainDataParam | 1662-1677 | 写 tmp 训练数据 |
| CBaseRoughQRCodeReadTool::GetTrainDataParam | 1680-1695 | 读 tmp 训练数据 |
| CBaseRoughQRCodeReadTool::SetTrainGuiParam | 1698-1715 | 写 tmp 训练 GUI |
| CBaseRoughQRCodeReadTool::GetTrainGuiParam | 1718-1735 | 读 tmp 训练 GUI |
| CBaseRoughQRCodeReadTool::SetTrainImage | 1738-1743 | 设训练图 |
| CBaseRoughQRCodeReadTool::GetTrainImage | 1746-1751 | 取训练图 |
| CBaseRoughQRCodeReadTool::SetMaskImage | 1754-1760 | 设掩膜 |
| CBaseRoughQRCodeReadTool::GetMaskImage | 1763-1773 | 取掩膜 |
| CBaseRoughQRCodeReadTool::QuickToolTrain | 1775-1906 | 几何粗定位训练（另记第二参考点） |
| CBaseRoughQRCodeReadTool::PatternToolTrain | 1908-2051 | 区域粗定位训练（另记第二参考点） |
| CBaseRoughQRCodeReadTool::BaseToolTrain | 2053-2069 | 无粗定位 |
| CBaseRoughQRCodeReadTool::CodeToolTrain | 2072-2089 | 读码“训练”：只快照参数，不做任何读码 |
| CBaseRoughQRCodeReadTool::Train | 2093-2138 | 分派训练 |
| CBaseRoughQRCodeReadTool::GetTrainResultImage | 2141-2181 | 取模板图 |
| CBaseRoughQRCodeReadTool::GetTrainResult | 2184-2199 | 输出训练结果 |
| CBaseRoughQRCodeReadTool::SetTrainResult | 2201-2216 | 写训练结果 |
| CBaseRoughQRCodeReadTool::IsTrained | 2219-2242 | 页签 0/1 判定 |
| CBaseRoughQRCodeReadTool::SetTrainState | 2244-2267 | 置训练标志 |
| CBaseRoughQRCodeReadTool::SetSearchDataParam | 2270-2285 | 写 tmp 搜索数据 |
| CBaseRoughQRCodeReadTool::GetSearchDataParam | 2288-2303 | 读 tmp 搜索数据 |
| CBaseRoughQRCodeReadTool::SetSearchGuiParam | 2306-2323 | 写 tmp 搜索 GUI |
| CBaseRoughQRCodeReadTool::GetSearchGuiParam | 2326-2343 | 读 tmp 搜索 GUI |
| CBaseRoughQRCodeReadTool::BaseQuickToolSearch | 2345-2582 | 运行态：几何粗定位（只取第 1 个）→ 变换读码框 → 读码 |
| CBaseRoughQRCodeReadTool::BasePatternToolSearch | 2584-2793 | 运行态：区域粗定位版本 |
| CBaseRoughQRCodeReadTool::BaseCodeToolSearch | 2795-2909 | 运行态：无粗定位，固定读码框 |
| CBaseRoughQRCodeReadTool::QuickToolSearch | 2911-3048 | 页签 0 预览：几何粗定位画框 |
| CBaseRoughQRCodeReadTool::PatternToolSearch | 3050-3163 | 页签 0 预览：区域粗定位画框 |
| CBaseRoughQRCodeReadTool::BaseToolSearch | 3165-3180 | 页签 0 无粗定位：只校验 |
| CBaseRoughQRCodeReadTool::CodeToolSearch | 3182-3260 | 页签 1 预览：固定框读码并画码 |
| CBaseRoughQRCodeReadTool::Search | 3263-3323 | 分派搜索 |
| CBaseRoughQRCodeReadTool::GetResultNum | 3326-3329 | 结果数 |
| CBaseRoughQRCodeReadTool::GetResult | 3332-3342 | 取结果 |
| CBaseRoughQRCodeReadTool::LoadModelTrainPatternImage | 3345-3508 | 读模板区域图 |
| CBaseRoughQRCodeReadTool::LoadModelFromFile | 3511-3761 | 加载模型，三个训练标志全置真 |
| CBaseRoughQRCodeReadTool::SaveModelToFile | 3763-3915 | 保存模型 |
| CBaseRoughQRCodeReadTool::UpdateTrainGuiData | 3917-3958 | 控件 ↔ tmp 训练 GUI |
| CBaseRoughQRCodeReadTool::UpdateSearchGuiData | 3960-4009 | 结果图元配色 |
| CBaseRoughQRCodeReadTool::UpdateDisplayEditMask | 4012-4033 | 掩膜同步 |
| CBaseRoughQRCodeReadTool::ClearGraphicsArray | 4036-4046 | 清指针数组 |
| CBaseRoughQRCodeReadTool::ClearAllGui | 4049-4056 | 清全部 GUI |
| CBaseRoughQRCodeReadTool::ClearResult | 4059-4072 | 清结果 |
| CBaseRoughQRCodeReadTool::SetGuiByCam | 4074-4107 | 按分辨率缩放 GUI（含读码框、第二参考点） |
| CBaseRoughQRCodeReadTool::ClearTrainGui | 4109-4134 | 移除训练图元 |
| CBaseRoughQRCodeReadTool::ClearResultGui | 4136-4175 | 移除结果图元 |
| CBaseRoughQRCodeReadTool::GetPatternImage | 4178-4225 | 裁模板区域 |
| CBaseRoughQRCodeReadTool::RestoreTrainParam | 4228-4235 | 恢复训练参数 |
| CBaseRoughQRCodeReadTool::RestoreSearchParam | 4238-4244 | 恢复搜索参数 |
| CBaseRoughQRCodeReadTool::SetLanguage | 4246-4280 | 切换中英标签 |
| CBaseRoughQRCodeReadTool::ShowSearchResultRect | 4283-4300 | 追加粗定位框 |
| CBaseRoughQRCodeReadTool::ShowSearchResultCross | 4303-4325 | 追加参考点十字（总显示坐标标签） |
| CBaseRoughQRCodeReadTool::ShowSearchResultAux0Cross | 4327-4350 | 追加第二参考点十字（**全文件无调用**） |
| CBaseRoughQRCodeReadTool::ShowSearchResultCodePolyLine | 4352-4371 | 码四角折线 |
| CBaseRoughQRCodeReadTool::ShowSearchResultCodeCircle | 4373-4389 | 码四角圆，半径 5·(j+1) 区分角序 |
| CBaseRoughQRCodeReadTool::ShowSearchResultCodeText | 4391-4410 | 在 pt[0] 处写 “序号---内容” |
| CBaseRoughQRCodeReadTool::GetResultErrInfo | 4412-4512 | 错误码 → 文字 |

## 工作原理

### 1. 两级索引分派（两工具共用框架）

- `m_nBaseSearchToolIndex`（基类成员，缺省 -1，`BaseSearchTool.cpp:25`）：模板设置对话框页签。`DlgBaseRoughLineSearchTool.cpp:402/481` 切到页签 0 设 0、页签 1 设 1；`DlgSearch.cpp:1123`（点保存 OnOK）等处复位为 -1。**运行态恒为 -1**。
- `m_nBaseRoughSearchToolIndex`（训练数据参数，持久化键 `BaseRoughSearchToolIndex`）：0=几何 Quick（scQuickSearchTool，模型文件 Model.ptq）；1=区域 Pattern（scPatternSearchRot，Model.pts）；2=无粗定位（对话框里的 EmptyTool，不存模型文件）。

| m_nBaseSearchToolIndex | Train() | Search() | 产出 CSearchResult? |
|---|---|---|---|
| -1（运行） | 什么都不做，返回 false（Line:2611 / QR:2098） | 0→BaseQuick*、1→BasePattern*、2→BaseLine/BaseCode | 是 |
| 0（粗定位页签） | 0→QuickToolTrain、1→PatternToolTrain、2→BaseToolTrain | Quick/Pattern/BaseToolSearch | 否，只画框（Line:2861-3128） |
| 1（找线/读码页签） | LineToolTrain / CodeToolTrain | LineToolSearch / CodeToolSearch | 否，只画图（Line:3130-3230、QR:3182-3260） |

Search 一律先 `ClearResult()` 并 `m_nResultErrNumber=0`（Line:4536-4537、QR:3265-3266）。注意分派读的是 **tmp** 训练参数的粗定位索引（Line:4543、QR:3272）。

### 2. 粗定位训练（两工具代码逐字相同）

**QuickToolTrain**（Line:2147-2273，QR:1775-1906）
1. `UpdateTrainGuiData(true)` 从控件回收训练框/参考点。
2. `SetGranularity(m_dGrau)`、`SetNoiseThre(m_lNoiseThre)`、`SetLengthThre(m_lLengthThre)`，任一失败 err=-1。
3. 掩膜启用时从编辑控件取掩膜。
4. 彩色图（PixelSize≠1）经 `GetProcessImage` 转单通道：`m_nImageChannel` 0=灰度、1=R、2=G、3=B，其它失败（`BaseSearchTool.cpp:167-206`）；掩膜也同样转换。
5. `m_QuickSearchTool.Train(img[, mask], QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)`；失败先刷新 GUI（修旧轮廓残留）再 err=-1。
6. 清晰度：`scImageSharpness.Execute(img, 仿射框外接矩形, s)`，成功存 s，失败存 1（Line:2233-2254）。
7. 参考点：`GetModelOrigin` → `m_dModelX/Y`。QR 版另把 GUI 第二参考点直接写 `m_dSecondModelX/Y`（QR:1892-1893）。
8. tmp → 正式（m_ImageTrain/Mask/TrainDataParam/TrainGuiParam/TrainResult），置 m_bQuickTrainOK。

**PatternToolTrain**（Line:2275-2415，QR:1908-2051）
1. `SetDofRotateCycle(m_nCycleNumber)`、`SetAccuracy`、`SetCoarsestScale`，失败 err=-11。
2. 角度在训练时设定：若 |AngleLow−AngleHigh| < DBL_EPSILON → `SetDofNominalRotate(low°)`；否则 `SetDofZoneRotate(low°, high°, 360°)`（Line:2305-2317）。
3. `Train(img[, mask], ModelPoint, &PatternTrainRect)`；清晰度用 PatternTrainRect；参考点 `GetPatternOrigin`。
4. 失败码统一 -11。

**BaseToolTrain**（Line:2417-2433、QR:2053-2069）：不训练任何东西，直接 m_bQuickTrainOK=m_bPatternTrainOK=true 并提交 tmp。

### 3. 粗定位搜索参数与候选过滤

几何（Quick）搜索设置（Line:3247-3279 等）：
- `SetNumToFind(m_nSearchNum)`、`SetAcceptThreshold(m_dAcceptScore)`；
- `SetDofZoneRotate(AngleLow°, AngleHigh°, 360°)`——**搜索角度来自搜索参数**；
- `SetDofNominalSize(1.0)` 后 `SetDofZoneSize(SizeLow, SizeHigh, 5)`；
- 任一失败 err=-1；`Execute(img, m_TrainGuiParam.m_SearchRect)`；无结果 err=-1。

区域（Pattern）搜索只设 `SetAcceptNum(m_nSearchNum)`、`SetAcceptScore(m_dAcceptScore)`（失败 -11）——**搜索参数里的角度/尺度对 Pattern 不起作用**，角度范围在训练时已定死。

公共后处理：
- 坐标排序：`m_bCoordSortEnable` 时 `SortByCoordXY(gap, method, orderX, orderY)`。
- 遍历候选 `i < min(nResultNum, MAXRESNUM=50)`（Line 工具）；**QR 工具只取 i=0 第一个候选**（QR:2447、2662，原循环被注释）。
- 清晰度过滤（m_bEnableSharpness）：在候选 `m_MatchRect` 上算清晰度 s，比值 r = s / m_TrainResult.m_dSharpness；r < m_dSharpThre 则跳过该候选（continue）。若清晰度计算本身失败则**不过滤**。
- 搜索成功后提交 tmp 搜索参数为正式（`m_SearchDataParam = m_tmpSearchDataParam`）。

### 4. 刚体跟随：把训练时画的框/线搬到当前位置

设粗定位结果位置 p=(pₓ,p_y)，角 θ（`GetRotate()` 为 scDegree，转弧度用于 cos/sin），模板原点 m（Quick 用 `GetModelOrigin`、Pattern 用 `GetPatternOrigin`，即训练参考点）。R(θ) 为标准二维旋转矩阵：

- 平移 T = p − R(θ)·m（Line:3366-3367、3823-3824；QR:2483-2484、2698-2699）
- 训练坐标 x 的跟随坐标 x' = R(θ)·x + T

即假设训练时模板在 θ=0、原点 m 处；**不考虑尺度**（即使 SizeLow/High≠1）。
- 线定位：对找线起点、终点各自做变换（Line:3395-3399），卡尺方向 `m_LineCaliperSearchRotation` **不随 θ 旋转**（SetCaliperParams 仍传训练值），推测 scFindLine 按起止点方向定义卡尺相对方向。
- QR 读码框：**只变换左上角 origin**，宽高照搬，生成轴对齐 scRect（QR:2489-2492）——框不随 θ 旋转。

### 5. 线定位工具（ToolType 102）

**找线配置**（训练 Line:2471-2504，搜索 3166-3200 / 3386-3422 / 4222-4256，完全相同）：
- `SetCaliperNum(n)`、`SetCaliperMasked(vbMask)`（逐卡尺屏蔽）、`SetCaliperParams(n, 搜索方向, 搜索长度, 投影长度)`、`SetStartXYEndXY`；
- `SetOutLineNum(m_nLineOutPointNum, eRansacRobust)`：RANSAC 稳健拟合，最多剔除 N 个局外点（缺省 10）；
- `SetFitPointIndex(m_nLineFitPointIndex)`（缺省 0）、`EnableCaliperSortByScore(m_bLineSortByScore)`（缺省 true）；
- 卡尺边缘：普通 `SetCaliperProperty(对比度阈值, 极性, 滤波半宽)`；启用双边缘时 `SetCaliperProperty(阈值, 极性1, 极性2, 半宽)`，极性2 取极性1 的反向（DarkToLight↔LightToDark，DontCare 仍为 DontCare）。
- `Execute(img, scLineSeg&, dRMS&)`，dRMS 计算后未被使用。

**训练 LineToolTrain**（Line:2435-2602）：在训练图上按 GUI 位置执行找线；第 i 条失败 err = −31−i 并返回；成功后按 `m_nLineAngleType[i]` 存训练线段端点（只存档，搜索不用）：0 原样；1 水平：线方向角 SignedNorm∈[−90,90) 则 P1→P2，否则交换；2 垂直：Norm∈[0,180) 则原样，否则交换。注意 LineToolTrain **不提交 m_ImageMask**。

**探测点取点 FindLineUsePoint**（Line:5751-5798）：取 `GetFitData` 全部探测点与 `GetUsed` 参与标志；起点 S = 第一个 used=true 的点，终点 E = 最后一个 used=true 的点，中点 M = (S+E)/2。点集为空返回 false（→ err −31−j）。注：S/E 是原始卡尺边缘点，不是投影到拟合直线上的点；若全被剔除但点集非空，S/E 为 sc2Vector 缺省值。

**运行态搜索 BaseQuick/BasePattern/BaseLineToolSearch**（Line:3232-4531）：
1. 训练标志校验（见错误码表）。
2. 粗定位 → 对每个通过清晰度过滤的候选：画粗定位框/十字 → 变换找线框 → 找线 → FindLineUsePoint → 画线、线段、三个辅助十字、拟合点。
3. 任一候选的找线或取点失败：err = −31−j **整次 Search 立即返回 false**（之前候选已压入的结果仍留在数组里，但调用方看到失败）。
4. BaseLineToolSearch：要求 m_bQuickTrainOK && m_bPatternTrainOK（BaseToolTrain 或加载模型会置真）且 m_bLineTrainOK；在训练 GUI 位置直接找线，只产出 1 个结果。

**结果字段映射**（只用第 0 条线，`m_nLineAngleType[0]`）：

| 字段 | 0 任意角 | 1 水平线 | 2 垂直线 |
|---|---|---|---|
| m_dPosX/Y | 中点 M | 中点 M | 中点 M |
| m_dAngle（度） | `Norm` ∈[0,360) | `SignedNormMod180` ∈[−90,90) | `NormMod180` ∈[0,180) |
| m_vdAuxiliaryPos[0] | S | 方向角 SignedNorm∈[−90,90) 时 S，否则 E | 方向角 Norm∈[0,180) 时 S，否则 E |
| m_vdAuxiliaryPos[1] | E | 同上取另一端 | 同上取另一端 |
| m_dScore | 粗定位分数 | 粗定位分数 | 粗定位分数 |

无粗定位时 m_dScore 恒为 1.0（Line:4301/4346/4431）。效果：水平线模式 Aux0 恒为沿线 x 较小的一端（方向朝 +x）；垂直线模式 Aux0 恒为 y 较小（图像上方）的一端。附带图形：`m_vTrainSearchRect` 推入粗定位 MatchRegion（无粗定位时不推）；`m_nLineSearchShowMode[0]`（读 **tmp** 搜索 GUI 参数）=0 推 `m_vLineSearchResult`，=1 推 `m_vLineSegSearchResult`，内容都是线段 P1/P2。m_vdAuxiliaryPos[2..3]、m_vdAuxiliaryAngle 保持 0。

### 6. QR 读码工具（ToolType 502）

**训练**：页签 0 粗定位训练（同 §2，额外记录第二参考点）；页签 1 `CodeToolTrain`（QR:2072-2089）只回收 GUI 参数并置 m_bCodeTrainOK，**不做试读**。

**运行搜索 BaseQuickToolSearch / BasePatternToolSearch**（QR:2345-2793）：
1. 校验：Quick 需 m_bQuickTrainOK（否则 −2）、Pattern 需 m_bPatternTrainOK（否则 −12），二者都需 m_bCodeTrainOK（否则 −36）。
2. 粗定位，取**第一个**候选（清晰度不过则 continue → 结果为空 → 返回 false，err 仍为 0）。
3. 用 §4 变换读码框左上角，得 CodeRect(x', y', w, h)。
4. `m_QRCodeTool.SetFindQRCodePara(m_TrainDataParam.m_FindQRCodePara)` 后 `Execute(img, CodeRect, vector<DecodeQRResult>)`；返回 false → err −37。
5. `m_bCoordSortEnableCode` 时 `SortByCoordXY(results, gapCode, methodCode, orderXCode, orderYCode)`，失败 err −38。
6. 组结果：m_dPosX/Y = 粗定位位置（即训练参考点的跟随位置），m_dAngle = `GetRotate().ToDouble()`（度），m_dScore = 粗定位分数；`m_vTrainSearchRect[0]` = 粗定位 MatchRegion；每个码（最多 20 个）推入 `m_vcodeQRResult`，并以角点 po=pt[0]、px=pt[1]、py=pt[3] 构造仿射框追加到 `m_vTrainSearchRect`。
7. 注意：`Execute` 返回 true 但 0 个码时仍产出 1 个结果（码数组为空），由上层判定失败。

**BaseCodeToolSearch**（QR:2795-2909）：要求 m_bQuickTrainOK、m_bPatternTrainOK、m_bCodeTrainOK；在训练框原位读码；结果 m_dPosX/Y/Angle/Score 全是缺省 0；只推码与码框；不提交 tmp 搜索参数为正式（与其它分支不一致）。

**FindQRCodePara**（`svCodeQR.h:16-73`；持久化见 §7）：

| 字段 | XML 键 | 缺省 | 含义（源码注释） |
|---|---|---|---|
| m_methodDecode | methodDecode | eDecodeMethod_Vsb | 读码方法：默认/VSB/VSC |
| m_nSampleLevelGlobal | SampleLevelGlobal | 0 | 全局采样 |
| m_modeApp | modeApp | eAppMode_Normal | 一般/专业/快速 |
| m_flagDistortion | flagDistortion | Close | 畸变 关/开 |
| m_modeMirror | modeMirror | Both | 镜像 关/开/任意 |
| m_flagDiscrete | flagDiscrete | Continuous | 连续/离散/任意 |
| m_modePolarity | modePolarity | Both | 白底黑码/黑底白码/任意 |
| m_flagRectangle | flagRectangle | Square | 正方/长方/任意 |
| m_nMaxCodeNum | MaxCodeNum | 1 | 最大个数 |
| m_nMinBarSize / m_nMaxBarSize | MinBarSize / MaxBarSize | 20 / 500 | 码尺寸范围（像素） |
| m_nSampleLevel | SampleLevel | 1 | 采样等级 |
| m_nWaitingTime | WaitingTime | 1000 | 超时 ms |
| m_QRCodeType、m_nDebugFlag、m_nAdvanceParam(2)、m_nElemMinWidth(3)/MaxWidth(200) | **不持久化** | — | 恒为缺省 |

**下游（XYD）**：`vcXYDVisionAlign::OnlineInspectQRCode`（`vsXYDVisionAlign.cpp:47096` 起）取成功候选的 CSearchResult；四类码数组都空 → `ReportInspectQRCodeFQRI(FALSE)` 并报 e2DCodeResultError；否则每类只取**第一个**码，把 m_OutputData 逐字符转 int 压入 vCode，**连同结尾的 '\0' 一起压入**后停止，经 FQRI 回复（PLC 寄存器协议下先写码数据，再写状态，再置视觉触发位，`vsXYDVisionAlign.cpp:46999-47093`）。

### 7. 持久化（模型目录，两工具相同骨架）

文件：`Model.xml`（UTF-8 声明）、`Model.bmp`（整幅训练图）、`Mask.bmp`（掩膜启用且有效时）、`Model.ptq`（粗定位索引 0）或 `Model.pts`（索引 1），索引 2 无模型文件（Line:5031-5181）。
XML 结构：`Config/ToolType`（102 或 502）→ `CamParam{CamHeight,CamWidth}` → `TrainDataParam` → `TrainGuiParam` → `SearchDataParam` → `SearchGuiParam` → `TrainResult`。浮点一律 `%f`（6 位小数）。

- 线工具 TrainDataParam：ImageChannel, BaseRoughSearchToolIndex, CoarseScale, Accuracy, AngleLow, AngleHigh（度）, CycleNumber, Grau, NoiseThre, LengthThre, MaskEnable, LineParaSame, `LineTrainData_0{LineContrastThre, LineFilterHalfWidth, LineOutPointNum, edgePropertyLine, LineSortByScore, LineEnableDualEdge, LineFitPointIndex, LineAngleType}`。
- 线工具 TrainGuiParam：PatternTrainRect{OriginX,OriginY,SizeX,SizeY}, QuickTrainAffineRect{CenterX,CenterY,XLength,YLength,XRotation,Skew（弧度）}, SearchRect{…}, ModelPoint{CenterX,CenterY,ModelPointVisible}, `LineTrainGUI_0{LineCaliperNum, LineStartX/Y, LineEndX/Y, LineCaliperProjectLen, LineCaliperSearchLen, LineCaliperSearchRotation（弧度）, LineCaliperVisible, LineEnableMask, MaskParam{MaskDataNum, MaskData%d…, EnableMaskDataNum, EnableMaskData%d…}}`。
- 线工具 SearchDataParam：SearchNum, EnableSharpScore, SharpThre, AcceptScore, AngleLow, AngleHigh, SizeLow, SizeHigh, CoordSortEnable, CoordSortMethod, CoordSortOrderX, CoordSortOrderY, CoordSortGap。
- 线工具 SearchGuiParam：`LineSearchGui_0{LineShowFitPoint, LineSearchShowMode}`；TrainResult：ModelX, ModelY, Sharpness, `LineTrainResult_0{LineStartX/Y, LineEndX/Y}`。
- QR TrainDataParam：同上粗定位键（无 LineParaSame/Line*），后接 `FindQRCodePara{…13 键…}`（整数，用 AddElem 整型重载）；TrainGuiParam 增 `SecondModelPoint{CenterX,CenterY,SecondModelPointVisible}`、`TrainCodeRect{OriginX,OriginY,SizeX,SizeY}`；SearchDataParam 增 CoordSortEnableCode/MethodCode/OrderXCode/OrderYCode/GapCode；SearchGuiParam 为空节点；TrainResult：ModelX, ModelY, SecondModelX, SecondModelY, Sharpness。
- 加载：任一键缺失整体失败；加载成功后 **m_bQuickTrainOK / m_bPatternTrainOK / m_bLineTrainOK（或 m_bCodeTrainOK）全部置真**，不管实际训练过哪个（Line:5020-5022、QR:3752-3754）。
- `LoadModelTrainPatternImage`：只读 XML 前两段 + Model.bmp，按索引 0 裁 QuickTrainAffineRect 外接矩形、1 裁 PatternTrainRect、2 返回整图。

### 8. 缺省值（构造函数，`BaseRoughLineSearchTool.cpp:1075-1275`、QR:851-1010）

- 训练：AngleLow/High = −10/+10°，Cycle=1，MaskEnable=false，粗定位索引 0；Grau/NoiseThre/LengthThre 取 Quick 库当前值、Accuracy/CoarseScale 取 Pattern 库当前值（头文件结构体缺省为 2.0/10/20、AccuracyFine/CoarseScale1）。
- 搜索：SearchNum=1，清晰度关、阈值 0.5，Angle ±5°，Size 1.0~1.0，AcceptScore=0.8，坐标排序关、eCoordXOnly、升序、Gap=64（QR 读码排序同值）。
- GUI：Quick 仿射框中心 (350,240) 100×100；Pattern 框同；搜索框中心 (350,240) 652×380；参考点 (350,240)；QR 第二参考点 (200,240)、读码框中心 (350,240) 100×100；找线 i：起点 (200+50i, 300+50i) 终点 (200+50i, 150+50i)，卡尺 20 个、搜索方向 90°、搜索长 50、投影长 5（GUI 值覆盖结构体缺省 20/100,100/投影 20/搜索 100/π/2）。
- 找线数据：对比度/极性/滤波半宽取 scFindLine 库缺省（结构体缺省 10.0 / eDontCare / 1），OutPointNum=10，SortByScore=true，FitPointIndex=0，DualEdge=false，AngleType=0。
- 基类相机尺寸缺省 752×480（`BaseSearchTool.cpp:23-24`）。

### 9. 错误码

| 码 | 线工具含义 | QR 工具含义 |
|---|---|---|
| −1 | 几何定位/训练参数设置/搜索失败 | 同 |
| −2 | 几何未训练 | 同 |
| −11 | 区域定位/训练失败 | 同 |
| −12 | 区域未训练 | 同 |
| −21 | 粗定位未训练（BaseToolSearch/BaseLineToolSearch） | 同（BaseToolSearch） |
| −31−j | 第 j 条线找线或取点失败（只会出现 −31） | — |
| −35/−38 | 文字存在（求交点失败/夹角超限）但本文件从不赋值 | −38：读码结果排序失败 |
| −36 | 找线未训练；也用于彩色转换失败 | 读码未训练；也用于彩色转换失败 |
| −37 | — | 读码失败（Execute 返回 false） |

`GetResultErrInfo` 输出 `"Err:%d" + 文字`，语言 0 英文、1 中文，其它语言只有前缀。

## 接口与调用关系

调用（sv* 库）：
- `scQuickSearchTool`：SetGranularity/SetNoiseThre/SetLengthThre/Train/GetModelOrigin/GetTrainFeatures(FullImage)/SetNumToFind/SetAcceptThreshold/SetDofZoneRotate/SetDofNominalSize/SetDofZoneSize/Execute/GetResultNum/GetResult/SortByCoordXY/Load·SaveTrainModelFromBinaryFile/GetTrainModelImage/GetTrainRectRegion。
- `scPatternSearchRot`：SetDofRotateCycle/SetAccuracy/SetCoarsestScale/SetDofNominalRotate/SetDofZoneRotate/Train/GetPatternOrigin/SetAcceptNum/SetAcceptScore/Execute/SortByCoordXY/二进制存取/GetPatternImage。
- `scFindLine`（线工具）：SetCaliperNum/SetCaliperMasked/SetCaliperParams/SetStartXYEndXY/SetOutLineNum(eRansacRobust)/SetFitPointIndex/EnableCaliperSortByScore/SetCaliperProperty（3 参与 4 参双边缘）/Execute/GetFitData/GetUsed/GetCaliperProperty。
- `scQRCodeTool`（`svCodeQR.h`）：SetFindQRCodePara/Execute(cpImage, scRect, vector<DecodeQRResult>)/SortByCoordXY。
- `scImageSharpness::Execute`、`CBaseSearchTool::GetProcessImage`、`scDIB`、`vcXMLConfigurator`、`CreateGUID`。

被调用：
- 创建：`vsBaseVisionAlign.cpp:41292-41326`（按 ToolType new CBaseRoughLineSearchTool / CBaseRoughQRCodeReadTool）、`DlgSearch.cpp:2475/3114`（模板设置拷贝/新建）。
- 设置界面：`DlgBaseRoughLineSearchTool.cpp`、`DlgBaseLineTool.cpp`、`DlgBaseQuickTool.cpp`、`DlgBasePatternTool.cpp`、`DlgBaseRoughQRCodeReadTool.cpp`、`DlgBaseQRCodeReadTool.cpp`、`DlgSearchToolModelLibrary.cpp`、`VisionAlignGui.cpp`（结果绘制按类型分支）。
- 读码结果消费：`vsXYDVisionAlign.cpp:47096 OnlineInspectQRCode` → `ReportInspectQRCodeFQRI`（46999）。线工具结果（Pos/Angle/Aux）走通用对位/检测流程（其它分片）。

## 复刻要点

1. **运行态分派**：Search 以页签索引 −1 进入组合搜索；只有组合分支往结果数组压 CSearchResult，页签 0/1 预览分支不产出结果（GetResultNum=0 而返回 true）。Train 在 −1 下返回 false。
2. **跟随变换**：T = p − R(θ)m，x' = R(θ)x + T，θ 取粗定位角（度→弧度）；不乘尺度；QR 读码框只移动左上角、保持轴对齐宽高。
3. **线结果点**：PosX/Y = 首末“参与拟合”探测点的中点（不是拟合线中点或投影点）；Aux0/Aux1 = 首/末参与点，按角度类型与方向角规则交换（§5 表）；Angle 的规范化区间严格按 [0,360)/[−90,90)/[0,180)。
4. **分数**：线工具 = 粗定位分数，无粗定位 = 1.0；QR 结果 = 粗定位分数，无粗定位 = 0。
5. **失败语义**：线工具任一候选找线失败 → 整次失败（不回落到下一候选）；QR 只用第一个候选；清晰度全过滤 → 返回 false 但错误码 0（错误信息只有 "Err:0 "）。
6. **清晰度比值**：r = 搜索清晰度 / 训练清晰度，r < 阈值才剔除；清晰度计算失败时不剔除；训练清晰度失败记为 1。
7. **Pattern 的角度只在训练时设**（Low==High 用 Nominal）；Quick 的角度在搜索时设并带尺度区间 (SizeLow, SizeHigh, 5)。
8. **双边缘**：第二极性 = 第一极性取反；RANSAC 局外点数 OutPointNum 缺省 10。
9. **QR 参数持久化缺口**：码类型、高级参数、单元宽度不入文件，加载后恒为缺省（QR 码类型恒 eQRCODE_QR）。
10. **PLC 侧（FQRI）**：每类码只上送第一个，字符串按字节转 int 且包含结尾 0；协议细节见通信分片。
11. **加载即视为全部训练成功**，与实际是否训练过找线/读码无关。
12. 彩色图通道选择 0 灰/1 R/2 G/3 B，搜索时用 **tmp** 训练参数里的通道号。

## 疑点与缺陷

1. 拷贝构造/赋值：源类型不符时拷贝构造直接 return，成员（指针、标志）未初始化（Line:1280-1283、QR:1015-1018）。
2. `SetGuiByCam` 用 `||`：宽或高任一变化 <10 像素就直接返回不缩放（Line:5371、QR:4077）；参考点高度按宽度比例缩放（Line:5388、QR:4098/4101）；卡尺搜索/投影长度只按宽度比例。
3. 找线失败时之前候选已压入的结果不清除，但 Search 返回 false（Line:3437-3439）。
4. `m_GuiSearchLine/LineSeg` 只有 [1][50]，与 MAXRESNUM 一致；拟合点/辅助点数组 [1][4096]，每次搜索 ClearResult 重置下标，正常不越界；QR 的 `m_GuiSearchResultRect[50]` 在预览分支随候选数增长。
5. 线工具 SearchDataParam 的夹角判定（CornerAngle/LineAngleMode）全部注释，−35/−38 文字是死文本（Line:747-754、869-895、5879-5887）。
6. `m_dRMS` 计算后从未使用；`m_bLineParaSame` 只存不用。
7. LineToolTrain 存的训练线段端点（TrainResult.LineStart/End）搜索从不使用。
8. QR 第二参考点 Aux0：训练时记录、GUI 可显示，但 `ShowSearchResultAux0Cross` 无任何调用，搜索结果也不输出第二参考点（m_vdAuxiliaryPos 全 0）——功能未完成。
9. QR 头文件注释 “m_dAcceptScore =混淆阈值 ×0.9=接收阈值” 与代码不符：代码直接把 m_dAcceptScore 作为接收阈值传入（QR.h:96 vs QR:2367）。
10. QR 读码框跟随只平移左上角、不旋转，产品转角较大时读码 ROI 偏移、可能切掉码；成员注释把 QR 叫 “DM 读码参数/DM 训练区域” 系从 DM 工具复制。
11. `BaseCodeToolSearch` 结果的 Pos/Angle/Score 全 0，且未提交 tmp 搜索参数为正式；`CodeToolSearch` 也未提交。
12. `IsTrained()` 在运行态（索引 −1）恒返回 false；目前只在设置对话框调用，复刻时勿用作运行态判据。
13. 搜索/分派多处读 tmp 参数（m_tmpTrainDataParam 的粗定位索引与通道、m_tmpSearchDataParam、m_tmpSearchGuiParam 的显示模式），而找线/读码参数读已提交的 m_TrainDataParam/m_TrainGuiParam：对话框里改了未训练的参数会部分生效。
14. QR `UpdateTrainGuiDisplay` 读码框可见性借用 `m_bSearchRectVisible`（QR:1504）；掩膜编辑框显隐不区分页签（QR:1513），线工具则限定粗定位页签（Line:1817）。
15. 魔数：`SetDofZoneSize(...,5)` 第三参（步数？）、ZoneRotate 周期 360°、十字尺寸 40×40、拟合点 45° 斜十字 13×13、码角圆半径 5·(j+1)。
