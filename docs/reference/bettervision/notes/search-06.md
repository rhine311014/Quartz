# search-06 搜索工具：DM 读码工具 / 灰度检测工具 / 灰度矩形定位工具（头文件）

范围（全部读完）：
- `VisionASM10/BaseRoughDMCodeReadTool.cpp` 1–4526（DM 二维码读码工具实现，ToolType=501）
- `VisionASM10/BaseRoughGrayInspectTool.h` 1–408、`.cpp` 1–5222（基础灰度检测工具，ToolType=201）
- `VisionASM10/BaseRoughGrayRectSearchTool.h` 1–550（灰度矩形定位工具声明，ToolType=401；实现在 search-07）

三个文件都参与编译（`VisionASM10.vcxproj:165-167`）。为理解语义另查了上下文（不在本分片）：`BaseSearchTool.h:45-52`（宏）、`:62-98`（工具类型枚举）、`:100-252`（参数基类与 `CSearchResult`）、`BaseSearchTool.cpp:167-206`（`GetProcessImage`）、`Include/svCodeDM.h`、`Include/svCodeCalibrateDef.h`、`Include/svDef.h`。

## 覆盖清单

### BaseRoughDMCodeReadTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CBaseRoughDMCodeReadTrainDataParam::SaveModelToFile | 10–85 | 训练参数（含 FindDMCodePara 13 项）写 XML |
| CBaseRoughDMCodeReadTrainDataParam::LoadModelFromFile | 87–255 | 按序严格读回，缺键即失败 |
| CBaseRoughDMCodeReadTrainGuiParam::SaveModelToFile | 257–347 | 训练框/搜索框/参考点/第二参考点/读码框写 XML |
| CBaseRoughDMCodeReadTrainGuiParam::LoadModelFromFile | 349–573 | 同上读回 |
| CBaseRoughDMCodeReadSearchDataParam::SaveModelToFile | 575–626 | 搜索参数+粗定位排序+码排序写 XML |
| CBaseRoughDMCodeReadSearchDataParam::LoadModelFromFile | 628–773 | 同上读回 |
| CBaseRoughDMCodeReadSearchGuiParam::SaveModelToFile | 775–778 | 空实现 |
| CBaseRoughDMCodeReadSearchGuiParam::LoadModelFromFile | 780–783 | 空实现 |
| CBaseRoughDMCodeReadTrainResult::SaveModelToFile | 785–803 | ModelX/Y、SecondModelX/Y、Sharpness |
| CBaseRoughDMCodeReadTrainResult::LoadModelFromFile | 805–850 | 同上读回 |
| CBaseRoughDMCodeReadTool::CBaseRoughDMCodeReadTool() | 852–1011 | 缺省构造：GUI 初值与缺省参数 |
| CBaseRoughDMCodeReadTool::CBaseRoughDMCodeReadTool(CBaseRoughDMCodeReadTool&) | 1013–1165 | 拷贝构造：复制参数/图像/标志/已训练模型 |
| CBaseRoughDMCodeReadTool::operator= | 1167–1330 | 赋值：清 GUI/结果后复制参数、图像、标志、已训练模型 |
| CBaseRoughDMCodeReadTool::~CBaseRoughDMCodeReadTool | 1332–1337 | 析构：清 GUI 与结果 |
| CBaseRoughDMCodeReadTool::GetSearchToolType | 1340–1343 | 返回工具类型枚举 |
| CBaseRoughDMCodeReadTool::SetDisplay | 1346–1368 | 绑定显示控件并刷新 GUI |
| CBaseRoughDMCodeReadTool::SetTrainResultDisplay | 1371–1384 | 绑定训练结果小图控件 |
| CBaseRoughDMCodeReadTool::GetDisplay | 1388–1391 | 取显示控件 |
| CBaseRoughDMCodeReadTool::GetTrainResultDisplay | 1394–1397 | 取训练结果显示控件 |
| CBaseRoughDMCodeReadTool::SetGuiKeyText | 1400–1415 | 改 GUI 键前缀并重挂图形 |
| CBaseRoughDMCodeReadTool::GetGuiKeyText | 1418–1423 | 取 GUI 键前缀 |
| CBaseRoughDMCodeReadTool::ShowTrainGui | 1426–1433 | 训练 GUI 显隐 |
| CBaseRoughDMCodeReadTool::ShowTrainResultGui | 1436–1439 | 恒返回 false |
| CBaseRoughDMCodeReadTool::ShowSearchResultGui | 1442–1449 | 结果 GUI 显隐 |
| CBaseRoughDMCodeReadTool::UpdateTrainGuiDisplay | 1452–1572 | 按页签决定显示哪些训练框并挂容器 |
| CBaseRoughDMCodeReadTool::UpdateSearchResultGuiDisplay | 1574–1649 | 结果框/十字/多边形/文字/圆挂静态容器 |
| CBaseRoughDMCodeReadTool::UpdateGuiDisplay | 1651–1660 | 三个刷新合并调用 |
| CBaseRoughDMCodeReadTool::SetTrainDataParam | 1663–1678 | 类型校验后拷入 tmp |
| CBaseRoughDMCodeReadTool::GetTrainDataParam | 1681–1696 | 类型校验后拷出 tmp |
| CBaseRoughDMCodeReadTool::SetTrainGuiParam | 1699–1716 | 拷入 tmp 并同步 GUI 控件 |
| CBaseRoughDMCodeReadTool::GetTrainGuiParam | 1719–1736 | 先从 GUI 取数再拷出 |
| CBaseRoughDMCodeReadTool::SetTrainImage | 1739–1744 | 设 tmp 训练图 |
| CBaseRoughDMCodeReadTool::GetTrainImage | 1747–1752 | 取 tmp 训练图 |
| CBaseRoughDMCodeReadTool::SetMaskImage | 1755–1761 | 设 tmp 掩模并同步掩模编辑控件 |
| CBaseRoughDMCodeReadTool::GetMaskImage | 1764–1774 | 取掩模（未同步时先从编辑控件取） |
| CBaseRoughDMCodeReadTool::QuickToolTrain | 1776–1907 | Quick 粗定位训练+清晰度+参考点（错 -1） |
| CBaseRoughDMCodeReadTool::PatternToolTrain | 1909–2052 | Pattern 粗定位训练+清晰度+参考点（错 -11） |
| CBaseRoughDMCodeReadTool::BaseToolTrain | 2054–2070 | 无粗定位：直接置 Quick/Pattern 训练 OK 并提交 |
| CBaseRoughDMCodeReadTool::CodeToolTrain | 2073–2090 | 读码页训练：仅提交参数，置 Code OK |
| CBaseRoughDMCodeReadTool::Train | 2094–2139 | 按页签/粗定位索引分派训练 |
| CBaseRoughDMCodeReadTool::GetTrainResultImage | 2142–2182 | 按粗定位方式取模型图像 |
| CBaseRoughDMCodeReadTool::GetTrainResult | 2185–2200 | 拷出 tmp 训练结果 |
| CBaseRoughDMCodeReadTool::SetTrainResult | 2202–2217 | 拷入 tmp 训练结果 |
| CBaseRoughDMCodeReadTool::IsTrained | 2220–2243 | 页签0 Quick‖Pattern；页签1 Code |
| CBaseRoughDMCodeReadTool::SetTrainState | 2245–2268 | 按页签设训练标志 |
| CBaseRoughDMCodeReadTool::SetSearchDataParam | 2271–2286 | 拷入 tmp 搜索参数 |
| CBaseRoughDMCodeReadTool::GetSearchDataParam | 2289–2304 | 拷出 tmp 搜索参数 |
| CBaseRoughDMCodeReadTool::SetSearchGuiParam | 2307–2324 | 拷入 tmp 搜索 GUI 参数 |
| CBaseRoughDMCodeReadTool::GetSearchGuiParam | 2327–2344 | 拷出 tmp 搜索 GUI 参数 |
| CBaseRoughDMCodeReadTool::BaseQuickToolSearch | 2346–2591 | 生产：Quick 粗定位→读码框随动→DM 解码→结果 |
| CBaseRoughDMCodeReadTool::BasePatternToolSearch | 2593–2809 | 生产：Pattern 粗定位→读码框随动→DM 解码→结果 |
| CBaseRoughDMCodeReadTool::BaseCodeToolSearch | 2811–2924 | 生产：无粗定位，固定读码框解码 |
| CBaseRoughDMCodeReadTool::QuickToolSearch | 2926–3063 | 页签0 预览：只画 Quick 候选 |
| CBaseRoughDMCodeReadTool::PatternToolSearch | 3065–3178 | 页签0 预览：只画 Pattern 候选 |
| CBaseRoughDMCodeReadTool::BaseToolSearch | 3180–3195 | 页签0 无粗定位：只查标志（-21） |
| CBaseRoughDMCodeReadTool::CodeToolSearch | 3197–3274 | 页签1 预览：固定框读码并画图 |
| CBaseRoughDMCodeReadTool::Search | 3277–3337 | 搜索总入口，按页签/粗定位索引分派 |
| CBaseRoughDMCodeReadTool::GetResultNum | 3340–3343 | 结果数组大小 |
| CBaseRoughDMCodeReadTool::GetResult | 3346–3356 | 按下标取结果 |
| CBaseRoughDMCodeReadTool::LoadModelTrainPatternImage | 3359–3522 | 只读 Model.xml+Model.bmp，裁训练区子图 |
| CBaseRoughDMCodeReadTool::LoadModelFromFile | 3525–3775 | 读模型目录（xml/bmp/mask/ptq|pts），训练标志全置真 |
| CBaseRoughDMCodeReadTool::SaveModelToFile | 3777–3929 | 写模型目录 |
| CBaseRoughDMCodeReadTool::UpdateTrainGuiData | 3931–3972 | GUI 控件 ↔ tmpTrainGuiParam |
| CBaseRoughDMCodeReadTool::UpdateSearchGuiData | 3974–4023 | 结果图形颜色线宽 |
| CBaseRoughDMCodeReadTool::UpdateDisplayEditMask | 4026–4047 | 掩模编辑控件与 tmp 掩模同步 |
| CBaseRoughDMCodeReadTool::ClearGraphicsArray | 4050–4060 | 清指针数组（不 delete） |
| CBaseRoughDMCodeReadTool::ClearAllGui | 4063–4070 | 清训练与结果 GUI |
| CBaseRoughDMCodeReadTool::ClearResult | 4073–4086 | 清结果数组与结果图形 |
| CBaseRoughDMCodeReadTool::SetGuiByCam | 4088–4121 | 分辨率变化时按比例缩放 GUI 框 |
| CBaseRoughDMCodeReadTool::ClearTrainGui | 4123–4148 | 从交互容器移除训练图形 |
| CBaseRoughDMCodeReadTool::ClearResultGui | 4150–4189 | 从静态容器移除结果图形 |
| CBaseRoughDMCodeReadTool::GetPatternImage | 4192–4239 | 训练区子图 |
| CBaseRoughDMCodeReadTool::RestoreTrainParam | 4242–4249 | tmp 训练参数 ← 已提交 |
| CBaseRoughDMCodeReadTool::RestoreSearchParam | 4252–4258 | tmp 搜索参数 ← 已提交 |
| CBaseRoughDMCodeReadTool::SetLanguage | 4260–4294 | 中英文标签 |
| CBaseRoughDMCodeReadTool::ShowSearchResultRect | 4297–4314 | 粗定位匹配框图形 |
| CBaseRoughDMCodeReadTool::ShowSearchResultCross | 4317–4339 | 粗定位点红十字 40×40，标签 n:(X;Y) |
| CBaseRoughDMCodeReadTool::ShowSearchResultAux0Cross | 4341–4364 | 第二参考点十字（无调用，死代码） |
| CBaseRoughDMCodeReadTool::ShowSearchResultCodePolyLine | 4366–4385 | 码四角多边形 |
| CBaseRoughDMCodeReadTool::ShowSearchResultCodeCircle | 4387–4403 | 四角圆，半径 5/10/15/20 标角序 |
| CBaseRoughDMCodeReadTool::ShowSearchResultCodeText | 4405–4424 | "%d---%s" 码文字放 pt[0] |
| CBaseRoughDMCodeReadTool::GetResultErrInfo | 4426–4526 | 错误码 → "Err:%d"+文本 |

### BaseRoughGrayInspectTool.h（结构体 / 类声明）

| 定义 | 起止行 | 作用 |
|---|---|---|
| tagBaseRoughGrayInspectTrainDataParam | 13–54 | 粗定位训练参数（无读码项） |
| tagBaseRoughGrayInspectTrainGuiParam | 57–107 | 训练框 + 10×10 灰度检测格 + 网格生成参数 |
| tagBaseRoughGrayInspectSearchDataParam | 110–196 | 粗定位搜索参数 + 每格亮度/均匀度范围、当前值、结果串 |
| tagBaseRoughGrayInspectSearchGuiParam | 199–218 | 结果框/十字显隐 |
| tagBaseRoughGrayInspectTrainResult | 221–244 | ModelX/Y、Sharpness |
| class CBaseRoughGrayInspectTool | 248–408 | 工具类声明（成员见下） |

### BaseRoughGrayInspectTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CBaseRoughGrayInspectTrainDataParam::SaveModelToFile | 17–58 | 训练参数写 XML |
| CBaseRoughGrayInspectTrainDataParam::LoadModelFromFile | 60–151 | 训练参数读回 |
| CBaseRoughGrayInspectTrainGuiParam::SaveModelToFile | 153–262 | 训练框+网格参数+100 个 GrayRect_rc |
| CBaseRoughGrayInspectTrainGuiParam::LoadModelFromFile | 264–538 | 同上读回 |
| CBaseRoughGrayInspectSearchDataParam::SaveModelToFile | 540–620 | 搜索参数+GrayRectPara(100 个 Para_rc) |
| CBaseRoughGrayInspectSearchDataParam::LoadModelFromFile | 622–829 | 同上读回 |
| CBaseRoughGrayInspectSearchGuiParam::SaveModelToFile | 831–834 | 空实现 |
| CBaseRoughGrayInspectSearchGuiParam::LoadModelFromFile | 836–839 | 空实现 |
| CBaseRoughGrayInspectTrainResult::SaveModelToFile | 841–854 | ModelX/Y、Sharpness |
| CBaseRoughGrayInspectTrainResult::LoadModelFromFile | 856–885 | 同上读回 |
| CBaseRoughGrayInspectTool::CBaseRoughGrayInspectTool() | 887–1072 | 缺省构造；格框初值 (100+10i,100+10j,50,50) |
| CBaseRoughGrayInspectTool::CBaseRoughGrayInspectTool(CBaseRoughGrayInspectTool&) | 1074–1256 | 拷贝构造 |
| CBaseRoughGrayInspectTool::operator= | 1258–1447 | 赋值：清 GUI/结果后复制参数、图像、标志、已训练模型 |
| CBaseRoughGrayInspectTool::~CBaseRoughGrayInspectTool | 1449–1454 | 析构 |
| CBaseRoughGrayInspectTool::GetSearchToolType | 1457–1460 | 返回工具类型枚举 |
| CBaseRoughGrayInspectTool::SetDisplay | 1463–1485 | 绑定显示控件并刷新 GUI |
| CBaseRoughGrayInspectTool::SetTrainResultDisplay | 1488–1501 | 绑定训练结果小图控件 |
| CBaseRoughGrayInspectTool::GetDisplay | 1505–1508 | 取显示控件 |
| CBaseRoughGrayInspectTool::GetTrainResultDisplay | 1511–1514 | 取训练结果显示控件 |
| CBaseRoughGrayInspectTool::SetGuiKeyText | 1517–1532 | 改 GUI 键前缀并重挂图形 |
| CBaseRoughGrayInspectTool::GetGuiKeyText | 1535–1540 | 取 GUI 键前缀 |
| CBaseRoughGrayInspectTool::ShowTrainGui | 1543–1550 | 训练 GUI 显隐 |
| CBaseRoughGrayInspectTool::ShowTrainResultGui | 1553–1556 | 恒返回 false |
| CBaseRoughGrayInspectTool::ShowSearchResultGui | 1559–1566 | 结果 GUI 显隐 |
| CBaseRoughGrayInspectTool::UpdateTrainGuiDisplay | 1569–1728 | 页签1/2 显示 Row×Col 个格，选中格线宽 3 |
| CBaseRoughGrayInspectTool::UpdateSearchResultGuiDisplay | 1730–1775 | 结果框/十字/灰度格挂静态容器 |
| CBaseRoughGrayInspectTool::UpdateGuiDisplay | 1777–1786 | 三个刷新合并调用 |
| CBaseRoughGrayInspectTool::SetTrainDataParam | 1789–1804 | 类型校验后拷入 tmp |
| CBaseRoughGrayInspectTool::GetTrainDataParam | 1807–1822 | 类型校验后拷出 tmp |
| CBaseRoughGrayInspectTool::SetTrainGuiParam | 1825–1842 | 拷入 tmp 并同步 GUI 控件 |
| CBaseRoughGrayInspectTool::GetTrainGuiParam | 1845–1862 | 先从 GUI 取数再拷出 |
| CBaseRoughGrayInspectTool::SetTrainImage | 1865–1870 | 设 tmp 训练图 |
| CBaseRoughGrayInspectTool::GetTrainImage | 1873–1878 | 取 tmp 训练图 |
| CBaseRoughGrayInspectTool::SetMaskImage | 1881–1887 | 设 tmp 掩模并同步掩模编辑控件 |
| CBaseRoughGrayInspectTool::GetMaskImage | 1890–1900 | 取掩模（未同步时先从编辑控件取） |
| CBaseRoughGrayInspectTool::QuickToolTrain | 1902–2028 | Quick 粗定位训练（错 -1） |
| CBaseRoughGrayInspectTool::PatternToolTrain | 2030–2170 | Pattern 粗定位训练（错 -11） |
| CBaseRoughGrayInspectTool::BaseToolTrain | 2172–2188 | 无粗定位：直接置 Quick/Pattern 训练 OK 并提交 |
| CBaseRoughGrayInspectTool::GrayAreaToolTrain | 2190–2209 | 检测区/检测页训练：提交 GUI，置 Area+Gray OK |
| CBaseRoughGrayInspectTool::Train | 2212–2266 | 页签0→粗定位训练；1、2→GrayAreaToolTrain |
| CBaseRoughGrayInspectTool::GetTrainResultImage | 2269–2310 | 按粗定位方式取模型图像 |
| CBaseRoughGrayInspectTool::GetTrainResult | 2313–2328 | 拷出 tmp 训练结果 |
| CBaseRoughGrayInspectTool::SetTrainResult | 2330–2345 | 拷入 tmp 训练结果 |
| CBaseRoughGrayInspectTool::IsTrained | 2348–2378 | 0 Quick‖Pattern；1 Area；2 Gray |
| CBaseRoughGrayInspectTool::SetTrainState | 2380–2409 | 按页签设训练标志 |
| CBaseRoughGrayInspectTool::SetSearchDataParam | 2412–2427 | 拷入 tmp 搜索参数 |
| CBaseRoughGrayInspectTool::GetSearchDataParam | 2430–2445 | 拷出 tmp 搜索参数 |
| CBaseRoughGrayInspectTool::SetSearchGuiParam | 2448–2465 | 拷入 tmp 搜索 GUI 参数 |
| CBaseRoughGrayInspectTool::GetSearchGuiParam | 2468–2485 | 拷出 tmp 搜索 GUI 参数 |
| CBaseRoughGrayInspectTool::QuickToolSearch | 2488–2619 | 页签0 预览 Quick |
| CBaseRoughGrayInspectTool::PatternToolSearch | 2621–2731 | 页签0 预览 Pattern |
| CBaseRoughGrayInspectTool::BaseToolSearch | 2733–2748 | 页签0 无粗定位：只查标志（-20） |
| CBaseRoughGrayInspectTool::GrayAreaToolSearch | 2750–2799 | 页签1：只把格画在训练位置 |
| CBaseRoughGrayInspectTool::GrayInspectToolSearch | 2801–2974 | 页签2：固定位置逐格检测，不写结果数组 |
| CBaseRoughGrayInspectTool::BaseGraySearch | 2976–3171 | 生产无粗定位：固定位置逐格检测并写结果 |
| CBaseRoughGrayInspectTool::BaseQuickToolSearch | 3173–3509 | 生产：Quick 粗定位→格随动→逐格检测→与/或 |
| CBaseRoughGrayInspectTool::BasePatternToolSearch | 3511–3822 | 生产：Pattern 粗定位→格随动→逐格检测→与/或 |
| CBaseRoughGrayInspectTool::Search | 3824–3890 | 总入口分派 |
| CBaseRoughGrayInspectTool::GetResultNum | 3893–3896 | 结果数组大小 |
| CBaseRoughGrayInspectTool::GetResult | 3899–3909 | 按下标取结果 |
| CBaseRoughGrayInspectTool::LoadModelTrainPatternImage | 3912–4072 | 只读 Model.xml+Model.bmp，裁训练区子图 |
| CBaseRoughGrayInspectTool::LoadModelFromFile | 4075–4325 | 读模型目录（xml/bmp/mask/ptq|pts），训练标志全置真 |
| CBaseRoughGrayInspectTool::SaveModelToFile | 4327–4477 | 写模型目录 |
| CBaseRoughGrayInspectTool::UpdateTrainGuiData | 4479–4607 | GUI↔参数；AverArea 时以 [0][0] 生成等距网格 |
| CBaseRoughGrayInspectTool::UpdateSearchGuiData | 4609–4661 | 结果图形颜色线宽 |
| CBaseRoughGrayInspectTool::UpdateDisplayEditMask | 4664–4685 | 掩模编辑控件与 tmp 掩模同步 |
| CBaseRoughGrayInspectTool::ClearGraphicsArray | 4688–4698 | 清指针数组（不 delete） |
| CBaseRoughGrayInspectTool::ClearAllGui | 4701–4708 | 清训练与结果 GUI |
| CBaseRoughGrayInspectTool::ClearResult | 4711–4731 | 清结果数组与结果图形 |
| CBaseRoughGrayInspectTool::SetGuiByCam | 4733–4782 | 分辨率变化时按比例缩放 GUI 框 |
| CBaseRoughGrayInspectTool::ClearTrainGui | 4784–4824 | 从交互容器移除训练图形 |
| CBaseRoughGrayInspectTool::ClearResultGui | 4826–4886 | 从静态容器移除结果图形 |
| CBaseRoughGrayInspectTool::GetPatternImage | 4889–4936 | 训练区子图 |
| CBaseRoughGrayInspectTool::RestoreTrainParam | 4939–4946 | tmp 训练参数 ← 已提交 |
| CBaseRoughGrayInspectTool::RestoreSearchParam | 4949–4955 | tmp 搜索参数 ← 已提交 |
| CBaseRoughGrayInspectTool::SetLanguage | 4956–5033 | 中英文标签 |
| CBaseRoughGrayInspectTool::ShowSearchResultRect | 5035–5052 | 粗定位匹配框图形 |
| CBaseRoughGrayInspectTool::ShowSearchResultCross | 5054–5076 | 粗定位点红十字 40×40，标签 n:(X;Y) |
| CBaseRoughGrayInspectTool::ShowSearchResultGrayRect | 5078–5109 | 格结果框，标签以 NG 开头则红色线宽 3 |
| CBaseRoughGrayInspectTool::GetResultErrInfo | 5111–5222 | 错误码 → "Err:%d"+文本 |

### BaseRoughGrayRectSearchTool.h（声明，实现见 search-07）

| 定义 | 起止行 | 作用 |
|---|---|---|
| 注释掉的 `#define BASE_GRAY_INSPECT_MAX_ROW/COL 10` | 18–19 | 实际定义在 BaseSearchTool.h:50-51 |
| tagBaseRoughGrayRectSearchTrainDataParam | 22–82 | 粗定位参数 + 4 把找线卡尺参数 |
| tagBaseRoughGrayRectSearchTrainGuiParam | 85–168 | 训练框 + 4 条线几何/掩膜 + 灰度格网格 + m_bEnableRect |
| tagBaseRoughGrayRectSearchSearchDataParam | 171–267 | 粗定位搜索 + 每格亮度/面积/均匀度/托盘亮度范围 |
| tagBaseRoughGrayRectSearchSearchGuiParam | 270–310 | 线/交点/拟合点显示与颜色 |
| tagBaseRoughGrayRectSearchTrainResult | 313–349 | ModelX/Y、4 条线训练端点、Sharpness（**未继承 CBaseTrainResult**） |
| class CBaseRoughGrayRectSearchTool | 353–547 | 工具类声明（含 `_NoRect` 系列、找线辅助函数） |

### 本分片用到的外部宏/枚举（定义在 BaseSearchTool.h / svDef.h）

| 名称 | 值 | 位置 |
|---|---|---|
| MAXRESNUM | 50 | BaseSearchTool.h:45 |
| BASE_RECT_LINE_TOOL_NUM | 4 | BaseSearchTool.h:47 |
| BASE_GRAY_INSPECT_MAX_ROW / COL | 10 / 10 | BaseSearchTool.h:50-51 |
| DmCodeTool_MaxResultNum | 20 | BaseSearchTool.h:52 |
| eBaseRoughGrayInspectTool / eBaseRoughGrayRectSearchTool / eBaseRoughDMCodeReadTool | 201 / 401 / 501 | BaseSearchTool.h:84,92,95 |
| CoordSortMethod | XOnly=0, YOnly=1, XFirst=2, YFirst=3 | svDef.h:143-149 |
| SortOrder | eDescending=0, eAscending=1 | svDef.h:136-140 |
| Accuracy | VeryFine=1, Fine=2, Coarse=4 | svDef.h:271-276 |
| CoarseScale | 1→1, 2→1/2, 3→1/4, 4→1/8, 5→1/16 | svDef.h:279-285 |

## 工作原理

### 1. 三工具共用的骨架

**双缓冲参数**：每类参数都有 `m_tmpXxx`（界面正在编辑）与 `m_Xxx`（已提交）两份。训练成功才把 tmp 提交（如 `BaseRoughDMCodeReadTool.cpp:1897-1903`）；搜索参数则在搜索成功末尾提交（`:2587-2588`）。注意：**搜索时直接使用 tmp 搜索参数**（个数、阈值、角度、排序），但搜索框用已提交的 `m_TrainGuiParam.m_SearchRect`（`:2421`），读码参数用已提交的 `m_TrainDataParam.m_FindDMCodePara`（`:2506`），而粗定位方式判断用 tmp 的 `m_tmpTrainDataParam.m_nBaseRoughSearchToolIndex`（`:3286`）。

**页签索引 `m_nBaseSearchToolIndex`**（基类成员，缺省 -1，`BaseSearchTool.cpp:25`）：
- `-1`：生产运行（`DlgSearch.cpp:1123` 等处在确认/运行前置 -1）。
- `0`：对话框“粗定位”页（`DlgBaseRoughDMCodeReadTool.cpp:402`）。
- `1`：DM 工具的“读码”页 / 灰度工具的“检测区域”页（`DlgBaseRoughDMCodeReadTool.cpp:481`、`DlgBaseRoughGrayInspectTool.cpp:490`）。
- `2`：灰度工具的“灰度检测”页（`DlgBaseRoughGrayInspectTool.cpp:522`）。

**粗定位方式 `m_nBaseRoughSearchToolIndex`**：0=几何 Quick（scQuickSearchTool），1=区域 Pattern（scPatternSearchRot），2=无粗定位。

**彩色转灰**：若图像 `PixelSize()!=1`，用 `GetProcessImage` 按 `m_nImageChannel`（0=(R+G+B)/3 灰度、1=R、2=G、3=B）得到 8 位灰度图（`BaseSearchTool.cpp:167-206`）；训练时掩模图也同样转换（`:1824-1825`）。搜索时转换失败：DM 工具记 -1/-11/-36，灰度工具记 -26。

**几何(Quick)训练**（`BaseRoughDMCodeReadTool.cpp:1776-1907`，灰度工具 `:1902-2028` 相同）：
1. `SetGranularity(Grau)`、`SetNoiseThre(NoiseThre)`（形参是 `unsigned char`，long 被截断，`svQuickSearch.h:61`）、`SetLengthThre(LengthThre)`；任一失败 → -1。
2. 掩模开启时从掩模编辑控件取掩模；`Train(image[,mask], QuickTrainAffineRect, ModelPoint.x, ModelPoint.y)`——参考点就是模型原点。
3. 清晰度：`scImageSharpness::Execute(image, QuickTrainAffineRect.BoundingBox())` → `TrainResult.m_dSharpness`；计算失败时置 1。
4. `GetModelOrigin` → `m_dModelX/Y`；DM 工具另把 GUI 第二参考点存入 `m_dSecondModelX/Y`。
5. 训练失败时先刷新 GUI（修旧轮廓残留，`:1855`），错 -1。

**区域(Pattern)训练**（`:1909-2052`）：`SetDofRotateCycle(CycleNumber)` → `SetAccuracy` → `SetCoarsestScale`；角度在训练时设定：若 `|AngleLow−AngleHigh|<DBL_EPSILON` 用 `SetDofNominalRotate(AngleLow)`，否则 `SetDofZoneRotate(Low, High, 360°)`（`:1939-1951`）。`Train(image[,mask], ModelPoint, &PatternTrainRect)`；清晰度在 PatternTrainRect 上算；`GetPatternOrigin` → 参考点。所有失败 → -11。

**粗定位搜索参数映射**：
- Quick（`:2361-2393`）：`SetNumToFind(SearchNum)`、`SetAcceptThreshold(AcceptScore)`、`SetDofZoneRotate(AngleLow, AngleHigh, 360°)`、`SetDofNominalSize(1.0)`、`SetDofZoneSize(SizeLow, SizeHigh, 5)`；失败 -1。
- Pattern（`:2608-2619`）：只设 `SetAcceptNum(SearchNum)`、`SetAcceptScore(AcceptScore)`。按 `svPatternSearchRot.h:102` 注释：混淆阈值 = AcceptScore，接受阈值 = 0.9×AcceptScore。搜索角度 **不在搜索时设置**，沿用训练时的角度范围（训练缺省 ±10°；搜索参数里的 ±5° 对 Pattern 无效）。
- 执行 `Execute(image, m_TrainGuiParam.m_SearchRect)`；执行失败或 `GetResultNum()<=0` → Quick -1 / Pattern -11。
- 排序：`m_bCoordSortEnable` 时 `SortByCoordXY(Gap, Method, OrderX, OrderY)`（`:2442-2445`），`bImageCoord` 用缺省 TRUE。

**清晰度过滤**（`:2452-2476`）：开启 `m_bEnableSharpness` 时，候选匹配框 `m_MatchRect` 的清晰度 s 归一化为 s / s_train；若 s/s_train < `SharpThre`（缺省 0.5）则 `continue` 丢弃该候选；清晰度算不出时不过滤。

**粗定位 → 子区域随动的刚体变换**（`:2484-2486`、灰度工具 `:3314-3316`、`:3358-3363`）：设匹配位置 P=(x_p,y_p)、旋转 θ（`scRadian(GetRotate())`，弧度）、训练时模型原点 O=(x_o,y_o)（`GetModelOrigin`/`GetPatternOrigin`），

  T = P − R(θ)·O，　p' = R(θ)·p + T = R(θ)·(p − O) + P，　R(θ)=[[cosθ, −sinθ],[sinθ, cosθ]]

只含旋转和平移，**不含缩放**（即便 SizeLow/High≠1）。

**结果角度单位**：`m_dAngle = GetRotate().ToDouble()`，按 `CSearchResult` 注释为“度”（`BaseSearchTool.h:219`）；变换计算时另用 `scRadian(...)` 转弧度。

**对话框预览（页签 0）**：`QuickToolSearch`/`PatternToolSearch` 遍历 min(结果数, MAXRESNUM=50) 个候选只画框和十字（`:3021-3056`），**不写 `m_SearchResultArray`**，故 `GetResultNum()==0`，返回值是 Execute 的 bRet。

**模型文件目录**（`LoadModelFromFile`/`SaveModelToFile`，`:3525-3929`）：
- `Model.xml`：`<Config><ToolType>501</ToolType><CamParam><CamHeight/><CamWidth/></CamParam><TrainDataParam/><TrainGuiParam/><SearchDataParam/><SearchGuiParam/><TrainResult/></Config>`，UTF-8 声明。
- `Model.bmp`（训练原图，必有）、`Mask.bmp`（`MaskEnable` 且掩模有效时）。
- `Model.ptq`（Quick 二进制模型，粗定位索引 0）或 `Model.pts`（Pattern，索引 1）；索引 2 无模型文件。
- 读入严格：任一键缺失整体失败；读成功后 **所有训练标志置真**（DM：Quick/Pattern/Code，`:3766-3768`；灰度：Quick/Pattern/Area/Gray，`:4315-4318`），不论该模型实际训练过哪部分。
- 注释写的 `ModelImage.bmp`/`Pattern.ptq`/`MaskImage.bmp` 与实际文件名不符（以代码为准）。
- `LoadModelTrainPatternImage`（`:3359-3522`）只读 xml 的 TrainData/TrainGui 与 Model.bmp，按粗定位方式裁 `QuickTrainAffineRect.BoundingBox()` 或 `PatternTrainRect.BoundingBox()`，索引 2 返回整图。

**SetGuiByCam**（`:4088-4121`）：新宽高 W',H'，旧 W,H，所有框按 x·W'/W、y·H'/H 缩放（参考点十字的高度却用宽比例）；若 `|W'−W|<10 或 |H'−H|<10` 直接返回 true 不缩放。

### 2. DM 读码工具（CBaseRoughDMCodeReadTool，ToolType 501）

**用途**：先粗定位产品（可选），再让“读码框”随产品刚体移动，在框内用 `scDMCodeTool` 解 DataMatrix；解出的字符串由 XYD 流程的二维码检测指令上报 PLC。缺省在平台里不启用（`SysPlatformInfo.h:530` 第三元为 FALSE）。

**训练参数（TrainDataParam）**：粗定位部分同上；缺省 Grau/NoiseThre/LengthThre 取 Quick 工具当前值，Accuracy/CoarseScale 取 Pattern 工具当前值，训练角度 ±10°，周期 1（`:943-956`）。读码参数 `FindDMCodePara`（结构缺省见 `svCodeDM.h:52-80`）持久化 13 项：

| XML 键 | 字段 | 取值（枚举整数） | SDK 缺省 |
|---|---|---|---|
| methodDecode | m_methodDecode | 0 Default / 1 VSB / 2 VSC | 0 |
| SampleLevelGlobal | m_nSampleLevelGlobal | 整数 | 0 |
| modeApp | m_modeApp | 0 一般 / 1 专业 / 2 快速 | 0 |
| flagDistortion | m_flagDistortion | 0 关 / 1 开 | 0 |
| modeMirror | m_modeMirror | 0 关 / 1 开 / 2 任意 | 2 |
| flagDiscrete | m_flagDiscrete | 0 连续 / 1 离散 / 2 任意 | 0 |
| modePolarity | m_modePolarity | 0 白底黑码 / 1 黑底白码 / 2 任意 | 2 |
| flagRectangle | m_flagRectangle | 0 正方形 / 1 长方形 / 2 任意 | 0 |
| MaxCodeNum | m_nMaxCodeNum | 最多解码个数 | 1 |
| MinBarSize / MaxBarSize | 码尺寸上下限（像素） | | 20 / 500 |
| SampleLevel | m_nSampleLevel | | 1 |
| WaitingTime | m_nWaitingTime | 超时 ms | 1000 |

未持久化：`m_DMCodeType`（读回后恒为缺省 eDMCODE_DM=1）、已弃用项、校验(verify)开关。

**训练 GUI 参数**：PatternTrainRect、QuickTrainAffineRect、SearchRect、**TrainCodeRect（读码框，轴对齐 scRect）**、ModelPoint（+可见）、Aux0ModelPoint（第二参考点 +可见，缺省不可见）。构造初值：训练框中心 (350,240) 100×100，搜索框 652×380，读码框 100×100，第二参考点 (200,240)（`:869-897`）。

**训练流程**（`Train`，`:2094-2139`）：页签 0 按粗定位索引调 Quick/Pattern/BaseToolTrain；页签 1 调 `CodeToolTrain`（不做任何算法，只把 GUI 读码框等提交并置 `m_bCodeTrainOK`，`:2073-2090`）；页签 -1 不训练返回 false。

**生产搜索分派**（`Search`，`:3277-3337`，先 `ClearResult()`、错码清 0）：

| 页签 | 粗定位索引 | 函数 | 写结果数组 |
|---|---|---|---|
| -1 | 0 | BaseQuickToolSearch | 是（1 条） |
| -1 | 1 | BasePatternToolSearch | 是（1 条） |
| -1 | 2 | BaseCodeToolSearch | 是（1 条） |
| 0 | 0/1/2 | QuickToolSearch / PatternToolSearch / BaseToolSearch | 否 |
| 1 | — | CodeToolSearch | 否 |

**BaseQuickToolSearch / BasePatternToolSearch 步骤**（`:2346-2591`、`:2593-2809`）：
1. 前置：粗定位训练 OK（否则 Quick -2 / Pattern -12），读码训练 OK（否则 -36）。
2. 设搜索参数、转灰、Execute、取结果数、可选排序（同第 1 节）。
3. **只处理第 1 个候选**（`for (i=0; i<1; i++)`，原多候选循环被注释掉，`:2447-2448`）；清晰度不达标则跳过 → 结果数组为空。
4. 读码框随动：取训练读码框原点 (x₀,y₀)（左上角），按上式变换得 (x₀',y₀')，构造 **轴对齐** `scRect(x₀', y₀', w, h)`——宽高不变、框本身不旋转（`:2495-2501`）。
5. `m_DMCodeTool.SetFindDMCodePara(m_TrainDataParam.m_FindDMCodePara)`，`Execute(image, CodeRect, results)`；返回 false → -37。
6. `m_bCoordSortEnableCode` 时 `m_DMCodeTool.SortByCoordXY(results, GapCode, MethodCode, OrderXCode, OrderYCode)`；失败 → -38。
7. 组装 `CSearchResult`：
   - `m_dPosX/Y` = 粗定位匹配位置（即训练参考点在当前图上的位置，**不是码中心**）；`m_dAngle` = 粗定位角度（度）；`m_dScore` = 匹配分数。
   - `m_vTrainSearchRect[0]` = 粗定位匹配区（仿射框）；其后每个码追加一个仿射框，`SetCornersPoPxPy(pt[0], pt[1], pt[3])`（原点 pt0，x 向角 pt1，y 向角 pt3）。
   - `m_vcodeDMResult` = 前 min(n, 20) 个 `DecodeMatrixResult`（四角 `m_pt[0..3]`、`m_OutputData` ≤512 字节以 `\0` 结尾、`m_nDMCodeType`、评价结果）。
   - **不计算第二参考点**：`m_vdAuxiliaryPosX/Y` 保持 0（`m_dSecondModelX/Y` 训练了但搜索不用）。
8. 画图：粗定位框、十字、码多边形、码文字、角点圆。
9. 若结果数组为空返回 false；否则提交搜索参数并返回 bRet。

**BaseCodeToolSearch**（`:2811-2924`）：要求 Quick、Pattern、Code 三个训练标志都 OK（无粗定位时由 BaseToolTrain 置真）；读码框 = 训练框原样；结果 `m_dPosX/Y/Angle/Score` 全为 0，只有码信息；即使解出 0 个码也会 push 一个空结果并返回 true（`:2909-2922`）。

**错误码**（`GetResultErrInfo`，`:4426-4526`；文本前缀 `Err:%d`）：

| 码 | 含义 |
|---|---|
| -1 | 几何工具定位失败（含参数设置失败、转灰失败） |
| -2 | 几何工具训练未成功 |
| -11 | 区域工具定位失败 |
| -12 | 区域工具训练未成功 |
| -21 | 粗定位训练未成功（BaseToolSearch） |
| -36 | 二维码训练未成功（**也被用于读码路径的转灰失败**，`:2844`、`:3219`） |
| -37 | 二维码搜索失败（Execute 返回 false） |
| -38 | 二维码搜索排序失败 |

**下游（PLC）**：生产中 `vcXYDVisionAlign::OnlineInspectQRCode`（`vsXYDVisionAlign.cpp:47096`）取成功候选的结果；若 DM/QR/VCR/1D 结果都为空 → `ReportInspectQRCodeFQRI(FALSE)`（报 e2DCodeResultError）；否则只发 **第一个码**：把 `m_OutputData` 逐字节转 int 推入 vCode，包含结尾 `\0`（`:47282-47300`）。`CCommProtocolXYDFast::PackRePLC_InspectQRCode`（`CommProtocolXYDFast.cpp:46083`）：字节数为奇数则补 0；字数 n=(字节数+1)/2；写到 `m_nQRRegAddr` 起的单字寄存器：第 1 个字 = n（经 `PackPlcParam(..., m_nCommUnitExp)` 打包），其后每字装 2 个字符，`m_bHightLowerAddrChange` 为真时低字节=前一个字符，否则高字节=前一个字符。指令名/值取 `m_FQRIParam`（细节归 comm 分片）。

### 3. 灰度检测工具（CBaseRoughGrayInspectTool，ToolType 201）

**用途**：（可选）粗定位后，在最多 10×10 个仿射矩形格内统计灰度直方图，检查亮度（均值）与均匀度（标准差）是否在范围内，再按“与/或”合成总判定。平台缺省启用（`SysPlatformInfo.h:514`）。

**网格参数（TrainGuiParam，`BaseRoughGrayInspectTool.h:57-107`）**：`m_GrayTrainAffineRect[row][col]`（10×10）、`m_nRowNum/m_nColNum`（缺省 1/1）、`m_dRowDis/m_dColDis`（行距/列距，像素，缺省 10/10）、`m_bAverArea`（等距生成，缺省 true）、`m_nRowIndex/m_nColIndex`（当前选中格，仅 GUI 高亮，未持久化）。

**等距网格生成**（`UpdateTrainGuiData`，`:4479-4607`）：AverArea 时以格 [0][0] 为模板（中心 c₀，XLength、YLength、旋转、斜切），格 (j,i) 的中心 = c₀ + (ColDis·i, RowDis·j)（**图像坐标轴方向平移，不随模板旋转方向**），尺寸/旋转/斜切与模板相同。从 GUI 取数（bSaveAndValidate=true）时用 GUI 控件 [0][0]；写回 GUI 时用参数里的 [0][0]。非 AverArea 时各格独立取 GUI。只处理 RowNum×ColNum 个格。

**检测参数（SearchDataParam，`.h:110-196`）**，每格独立：
- `m_bMeanRange`（是否检亮度，缺省 TRUE）、`m_dMinMean/m_dMaxMean`（缺省 0/255）；
- `m_bStdRange`（是否检均匀度，缺省 TRUE）、`m_dMinStd/m_dMaxStd`（缺省 0/255）；
- `m_bMeanInvert/m_bStdInvert`：持久化但工具代码 **从未使用**；
- `m_bGrayParaSame`（各格参数是否相同，只给对话框用）；
- `m_nLogicIndex`：0=与（全部 OK 才 OK），1=或（任一 OK 即 OK）；
- 运行输出（不持久化）：`m_dCurMean/m_dCurStd`、`m_strInspectResult`（"OK"/"NG"）、`m_strErrorType`（"sfHistogram Error"/"MeanRange Error"/"StdRange Error"）。

**单格检测算法**（`BaseQuickToolSearch` `:3337-3470`，其它检测函数同构）：
1. 初始化 `nFailedType[j][i]=1`（1 表示通过，命名反直觉），清当前值与结果串。
2. 求格的实际位置：生产带粗定位时对格的三个角点 Po、Px、Py 分别做刚体变换后 `SetCornersPoPxPy`；无粗定位/预览时直接用训练角点。
3. `sfHistogram(image, affineRect, hist[256])`；失败 → 该格 NG、错 -23。
4. `scHistoStats(hist)`：μ = Mean()，σ = StdDev()（256 级直方图统计；是总体还是样本标准差在二进制库里，待核）。
5. 若检亮度：`m_dCurMean` = μ 经 `"%.3f"` 格式化再 `atof`（保留 3 位小数，仅用于显示/对话框）；**判定用未取整的 μ**：μ < Min 或 μ > Max → NG、错 -24，**跳过均匀度检查**（`continue`）。
6. 若检均匀度：同理 σ，NG → 错 -25。
7. 通过：标签 `亮度:%.3f;均匀度:%.3f`，结果 "OK"。
8. 主界面图形：每格往 `searchResult.m_vACFSearchRect` 推一个 `CResultSearchRect{m_searchRect=格框, m_bFindRect=通过与否}`。

**总判定**（`:3476-3502`）：与：b=TRUE 起，b = b && nFailedType；或：b=FALSE 起，b = b || nFailedType。返回 b 作为 `Search()` 的返回值。`m_nResultErrNumber` 保留 **最后一个** NG 格的错误码（会被后续格覆盖）。

**生产搜索分派**（`Search`，`:3824-3890`）：

| 页签 | 粗定位索引 | 函数 | 说明 |
|---|---|---|---|
| -1 | 0 | BaseQuickToolSearch | 需 Quick、Area、Gray 训练 OK（-2/-21/-22） |
| -1 | 1 | BasePatternToolSearch | 需 Pattern、Area、Gray（-12/-21/-22） |
| -1 | 2 | BaseGraySearch | 需 Area、Gray；格在固定位置 |
| 0 | 0/1/2 | Quick/PatternToolSearch、BaseToolSearch(-20) | 预览 |
| 1 | — | GrayAreaToolSearch | 只画格，返回 true |
| 2 | — | GrayInspectToolSearch | 固定位置检测，不写结果数组 |

带粗定位时同样 **只用第 1 个候选**；`CSearchResult` 的 `m_dPosX/Y/Angle/Score` 为粗定位结果，`m_vTrainSearchRect[0]` 为匹配区，`m_vACFSearchRect` 为各格结果。`BaseGraySearch` 的结果位置/角度/分数全为 0。

**训练**：页签 1、2 都调 `GrayAreaToolTrain`（`:2190-2209`），只提交 GUI/参数并把 Area、Gray 两个标志都置真（不提交掩模图）。

**错误码**（`:5111-5222`）：-1/-2/-11/-12 同 DM；-20 粗定位训练未成功；-21 检测区域训练未成功；-22 检测工具训练未成功；-23 直方图计算失败；-24 亮度范围超限；-25 均匀度范围超限；-26 其它错误（实为彩色转灰失败）。

**XML 键**：
- TrainDataParam：ImageChannel、BaseRoughSearchToolIndex、CoarseScale、Accuracy、AngleLow、AngleHigh、CycleNumber、Grau、NoiseThre、LengthThre、MaskEnable（`:17-58`）。
- TrainGuiParam：PatternTrainRect{OriginX,OriginY,SizeX,SizeY}、QuickTrainAffineRect{CenterX,CenterY,XLength,YLength,XRotation,Skew（弧度）}、SearchRect、ModelPoint{CenterX,CenterY,ModelPointVisible}、AverArea、RowNum、ColNum、RowDis、ColDis、GrayTrainAffineRect{GrayRect_rc ×100}（`:153-262`）。
- SearchDataParam：SearchNum、EnableSharpScore、SharpThre、AcceptScore、AngleLow、AngleHigh、SizeLow、SizeHigh、CoordSortEnable、CoordSortMethod、CoordSortOrderX、CoordSortOrderY、CoordSortGap、GrayRectPara{GrayParaSame、LogicIndex、Para_rc{MeanRange,MeanInvert,MinMean,MaxMean,StdRange,StdInvert,MinStd,MaxStd} ×100}（`:540-620`）。
- TrainResult：ModelX、ModelY、Sharpness。
- **元素顺序**：外层循环列 i、内层循环行 j，元素名 `GrayRect_%d%d`/`Para_%d%d` 实参为 (j,i)=(行,列)，所以文件顺序是 GrayRect_00, _10, _20 … _90, _01, _11 …（`:234-238`）。读取用同样顺序的顺序查找（`:478-483`），复刻读取 BV 模型时要么同序、要么按名查找。100 个格不论 RowNum/ColNum 全部写出。

### 4. 灰度矩形定位工具头文件（CBaseRoughGrayRectSearchTool，ToolType 401）

只有声明，实现属 search-07；平台缺省不启用（`SysPlatformInfo.h:527`）。

- **TrainData**（`.h:22-82`）：粗定位参数同上；另有 4 把找线工具（`BASE_RECT_LINE_TOOL_NUM=4`）各自：局外点数 OutPointNum（缺省 10）、对比度阈值 ContrastThre（10.0）、滤波半宽 FilterHalfWidth（1）、边缘极性（eDontCare=2；0 暗到亮，1 亮到暗）、双边缘（false）、按分数排序（true）、拟合点序号 FitPointIndex（0）。
- **TrainGui**（`.h:85-168`）：每条线卡尺数（20）、起止点（100,100）—（100,100）、投影长（20）、搜索长（100）、搜索方向（π/2 弧度）、卡尺掩膜数据/掩膜标志/启用掩膜/卡尺可见；灰度格网格（同灰度工具）；`m_bEnableRect`（2024-09-05 新增“启用矩形定位”，缺省 true）。
- **SearchData**（`.h:171-267`）：粗定位搜索参数；每格 MeanRange/AreaRange（缺省 TRUE）、Min/MaxMean（0/255）、Min/MaxStd（0/255）、**Min/MaxArea（缺省 0/255，面积用 255 作上限很可疑）**、当前 Mean/Area、托盘亮度范围 TrayMin/MaxMean（0/255）；注释标明 StdRange、TrayMeanRange、CurStd、TrayCurMean “暂时不启用”。
- **SearchGui**（`.h:270-310`）：线、交点显示；每线拟合点显示（缺省关）；拟合点 OK 色 RGB(255,255,0)、NG 色 RGB(255,0,0)。
- **TrainResult**（`.h:313-349`）：ModelX/Y、4 条线训练端点、Sharpness；**不继承 `CBaseTrainResult`**，却声明了 virtual GetSearchToolType。
- **私有方法**（`.h:417-471`）：Quick/Pattern/Base(无粗定位)/GrayArea/Line 训练；Base/BaseQuick/BasePattern 搜索及其 `_NoRect` 版（2024-09-05，m_bEnableRect=false 时不做矩形定位）；Quick/Pattern/GrayArea/Line 预览搜索；`FindLineUseMidPoint`（找线辅助点）、`ShowFindLineFitPoint`、`ShowSearchResultLine`、`ShowSearchAuxiResultCross`、`ShowSearchResultLineRect` 等。
- **成员**（`.h:475-543`）：`scFindLine m_FindLineTool[4]`、`scGuiFindLine m_GuiFindLine[4]`；训练标志 Quick/Pattern/Gray/Line；拟合点与辅助点 GUI 数组每线 4096 个。
- 未覆写 `SetTrainResult`、`SetTrainState`（基类缺省：返回 false / 空操作，`BaseSearchTool.h:312,317`）。

## 接口与调用关系

本范围调用：
- `BaseSearchTool.cpp:167` `CBaseSearchTool::GetProcessImage`（彩色转灰）；`CBaseSearchTool::GetResultErrNumber`（`:157`）。
- sv 库：`scQuickSearchTool`（SetGranularity/SetNoiseThre/SetLengthThre/Train/GetModelOrigin/SetNumToFind/SetAcceptThreshold/SetDofZoneRotate/SetDofNominalSize/SetDofZoneSize/Execute/GetResultNum/GetResult/SortByCoordXY/GetTrainFeatures(FullImage)/GetTrainModelImage/GetTrainRectRegion/Load|SaveTrainModelFromBinaryFile，`Include/svQuickSearch.h`）；`scPatternSearchRot`（SetDofRotateCycle/SetAccuracy/SetCoarsestScale/SetDofNominalRotate/SetDofZoneRotate/Train/GetPatternOrigin/SetAcceptNum/SetAcceptScore/Execute/SortByCoordXY/GetPatternImage，`Include/svPatternSearchRot.h`）；`scImageSharpness::Execute`；`scDMCodeTool::SetFindDMCodePara/Execute/SortByCoordXY`（`Include/svCodeDM.h:128-239`）；`sfHistogram`、`scHistoStats`（`Include/svHistogram.h`）；`scDIB`（bmp 读写）；`vcXMLConfigurator`；GUI 类 scGui*。

谁调用本范围：
- 工厂 `vcBaseVisionAlign::CreateSearchTool`（`vsBaseVisionAlign.cpp:41245`，`:41274/41284/41320` new 三个工具），模型加载后多态调 `Search()/GetResult()`。
- 对话框 `DlgSearch.cpp:2056/2148/2436`（拷贝构造）、`:2906/2949/3094`（新建）；页签对话框 `DlgBaseRoughDMCodeReadTool.cpp`、`DlgBaseRoughGrayInspectTool.cpp`（设置 m_nBaseSearchToolIndex）；参数子页 `DlgBaseDMCodeReadTool.cpp`、`DlgBaseGrayInspectTool.cpp`、`DlgBaseInspectAreaTool.cpp`、`DlgBasePatternTool.cpp`、`DlgBaseQuickTool.cpp`、`DlgBaseGrayAreaTool.cpp`。
- DM 结果下游：`vcXYDVisionAlign::OnlineInspectQRCode`（`vsXYDVisionAlign.cpp:47096`）→ `ReportInspectQRCodeFQRI`（`:46999`）→ `CCommProtocolXYDFast::PackRePLC_InspectQRCode`（`CommProtocolXYDFast.cpp:46083`）。

## 复刻要点

1. **模式分派**：生产 = 页签 -1；粗定位方式由 `BaseRoughSearchToolIndex`（0 Quick / 1 Pattern / 2 无）决定。只有生产函数写结果数组；预览函数不写。
2. **只用第一个粗定位候选**（排序后），清晰度不达标即视为无结果；对 Pattern 搜索只设个数和分数，角度沿用训练值；Pattern 接受阈值 = 0.9×AcceptScore。
3. **子区域随动**：p' = R(θ)(p − O) + P，只旋转平移不缩放；DM 读码框只平移/旋转左上角、保持轴对齐与原宽高（照抄才能与 BV 结果一致，必要时在 Quartz 另提供“随动旋转 ROI”选项但缺省关）；灰度格用三角点变换保持旋转。
4. **DM 结果语义**：`m_dPosX/Y/Angle/Score` 是粗定位结果，不是码中心；码四角顺序 pt0→pt1→pt2→pt3，仿射框取 (pt0,pt1,pt3)；最多 20 个码；第二参考点不输出。无粗定位时位置角度分数全 0、且 0 个码也返回成功（由上层判空报 NG）。
5. **DM 上报**：只发第一个码，字符串含结尾 `\0`，奇数补 0，首字=字数，每字 2 字符，高低字节顺序由 `m_bHightLowerAddrChange` 决定，地址 `m_nQRRegAddr`。
6. **灰度判定**：闭区间 [Min, Max] 通过；亮度 NG 时不再判均匀度（当前均匀度保持 0）；记录值保留 3 位小数，判定用原值；“与/或”合成；错误码取最后一个 NG 格。
7. **XML 兼容**：键名、嵌套与顺序必须一致（顺序 FindElem）；角度用度、仿射框旋转/斜切用弧度；`GrayRect_%d%d`/`Para_%d%d` 列外行内顺序；100 格全部写出；`FindDMCodePara` 13 项；DM 码类型不持久化。
8. **训练标志**：读模型后全部置真；Pattern 训练角度相等用 Nominal；清晰度算不出记 1。
9. **错误码数值**原样复刻（DM：-1/-2/-11/-12/-21/-36/-37/-38；灰度：-1/-2/-11/-12/-20…-26），文本前缀 `Err:%d`。

## 疑点与缺陷

1. **灰度工具清晰度跳过时读未初始化数组**：`BaseQuickToolSearch`/`BasePatternToolSearch` 中候选被清晰度过滤 `continue` 后，`nFailedType` 从未赋值，随后合成逻辑读它（`BaseRoughGrayInspectTool.cpp:3277-3305`、`:3488-3502`）——未定义行为，返回值不可预测，且结果数组为空。
2. **DM 工具清晰度跳过时错码为 0**：结果数组空 → 返回 false，但 `m_nResultErrNumber` 仍是 0（`BaseRoughDMCodeReadTool.cpp:2471-2474`、`:2582-2585`），界面显示 “Err:0 ”。
3. **读码框不随旋转转动**：只旋转左上角原点，矩形保持轴对齐（`:2498-2501`），产品转角大时框会偏离码；注释掉的旧实现（`:2488-2493`）用的是 GUI 控件而非提交参数。
4. **第二参考点死代码**：`ShowSearchResultAux0Cross`（`:4341-4364`）无调用；`m_dSecondModelX/Y` 训练、保存但搜索不用。
5. **-36 语义混用**：读码路径转灰失败也记 -36“二维码训练未成功”（`:2844`、`:3219`）；灰度工具 -26“其它错误”实为转灰失败。
6. **BaseGraySearch 直方图失败分支**未写 `m_strInspectResult/m_strErrorType`（`BaseRoughGrayInspectTool.cpp:3045-3060`），与其它三个检测函数不一致。
7. **逻辑索引越界**：`m_nLogicIndex` 非 0/1 时结果恒 TRUE（`:3138-3164`）。
8. **或逻辑下错码残留**：OR 判定可能返回 true，但 `m_nResultErrNumber` 仍为某 NG 格的 -24/-25。
9. **持久化但未用**：`m_bMeanInvert/m_bStdInvert`（取反判定）、`m_bGrayParaSame`；`m_nRowIndex/ColIndex` 的保存被注释掉。
10. **SetGuiByCam 条件写反**：宽或高任一变化 <10 像素就整体跳过（应为“且”）；参考点十字高度用宽比例（`BaseRoughDMCodeReadTool.cpp:4091`、`:4112`）；`abs(double−int)` 可能走整数重载。
11. **NoiseThre 截断**：long 传入 `unsigned char` 形参，>255 会回绕。
12. **注释与实际文件名不符**（ModelImage.bmp / Pattern.ptq / MaskImage.bmp vs 实际 Model.bmp / Model.ptq / Mask.bmp）。
13. **UpdateSearchResultGuiDisplay** 中第二参考点可见性用已提交参数 `m_TrainGuiParam` 而非 tmp（`:1590`），与其它项不一致。
14. **`m_nResultErrNumber =- 12;`**（`BaseRoughGrayInspectTool.cpp:2625`）写法怪异，但等价于赋 -12。
15. **GrayRect 头文件**：`TrainResult` 未继承 `CBaseTrainResult`（`.h:313`），若有代码把它当 `CBaseTrainResult*` 转换会出问题；Area 上限缺省 255 可疑；多项范围“暂时不启用”——需在 search-07 核实现。
16. **ClearGraphicsArray 不释放**：图形是固定成员数组，指针数组只清空；灰度格图形数组容量 MAXRESNUM×100=5000，粗定位只用 1 个候选，大部分浪费但无溢出风险。DM 的码图形数组固定 20，与 `DmCodeTool_MaxResultNum` 一致。
