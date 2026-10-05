# search-09 基础矩形定位工具声明（粗定位 + 四找线求四角 + 粗定位检查）

范围：`VisionASM10/BaseRoughRectSearchTool.h` 全文 1–624 行（UTF-8 BOM，逐行读完）。
该头文件参与编译（VisionASM.vcxproj:170 `.cpp`、:403 `.h`）。工具类型码 `eBaseRoughRectSearchTool = 105`，界面名“基础矩形定位工具”（BaseSearchTool.h:78）；系统开关键 `BaseRoughRectSearchToolEnabled`（SysPlatformInfo.h:507）。

本分片只有头文件：数据结构、缺省值、方法声明。为了把字段语义写准，额外**抽读**了实现文件 `BaseRoughRectSearchTool.cpp`（属于 search-10）里的 Train/Search 主干、XML 键名、错误码表和构造函数，以及 `BaseSearchTool.h`、`Include/svDef.h`（GBK）的枚举。凡引自 .cpp 的结论都标了 cpp 行号；实现细节以 search-10 的笔记为准。

依赖常量（BaseSearchTool.h:45、47）：`MAXRESNUM = 50`（粗定位最多候选数），`BASE_RECT_LINE_TOOL_NUM = 4`（找线条数，固定 4 条：上、左、下、右）。

> 本工具不碰 PLC、不读写寄存器。结果经 `CSearchResult` 交给对位流程（vsBaseVisionAlign）。本工具**不是**拾取专用工具（那是 `eBaseRoughSpeciPickSearchTool = 106`），所以没有取点规则，也没有双吸头分配（`m_nResultPickIndex` 保持 −1）。

---

## 覆盖清单

### 预处理与外部常量

| 项 | 行 | 作用 |
|---|---|---|
| `#pragma once` / `#include "BaseSearchTool.h"` | 2–3 | 只依赖基类头；sv* 算法头都由 BaseSearchTool.h 间接引入 |
| 被注释掉的 sv* include（svQuickSearch / svPatternSearchRot / svGuiAffineRect / svFind / svGuiFindLine …） | 4–16 | 历史遗留，不生效 |
| 外部宏 `BASE_RECT_LINE_TOOL_NUM`=4、`MAXRESNUM`=50 | BaseSearchTool.h:45,47 | 数组维度 |

### 结构体（训练/搜索参数、训练结果）

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `tagBaseRoughRectSearchTrainDataParam` / `CBaseRoughRectSearchTrainDataParam`（struct） | 19–115 | 训练数据参数：主粗定位、四条找线卡尺属性、检查用第二粗定位 |
| CBaseRoughRectSearchTrainDataParam::字段 | 21–61 | 见“训练数据参数”表 |
| CBaseRoughRectSearchTrainDataParam::tagBaseRoughRectSearchTrainDataParam()（构造） | 63–105 | 写入缺省值（Coarse1、Fine、±10°、周期 1、颗粒度 2、噪声 10、长度 20、找线参数） |
| CBaseRoughRectSearchTrainDataParam::GetSearchToolType | 107–110 | 返回 105，用于多态参数的类型校验 |
| CBaseRoughRectSearchTrainDataParam::SaveModelToFile（声明） | 112 | 写 XML（实现 cpp:15–127） |
| CBaseRoughRectSearchTrainDataParam::LoadModelFromFile（声明） | 113 | 读 XML，任一键缺失即失败（实现 cpp:129–380） |
| `tagBaseRoughRectSearchTrainGuiParam` / `CBaseRoughRectSearchTrainGuiParam`（struct） | 118–200 | 训练 GUI 参数：训练框、搜索框、参考点、四条找线几何与卡尺掩膜 |
| CBaseRoughRectSearchTrainGuiParam::字段 | 120–158 | 见“训练 GUI 参数”表 |
| CBaseRoughRectSearchTrainGuiParam::tagBaseRoughRectSearchTrainGuiParam()（构造） | 161–190 | 可见性全 true；每条线卡尺 20、投影 20、搜索 100、方向 π/2 |
| CBaseRoughRectSearchTrainGuiParam::GetSearchToolType | 192–195 | 返回 105 |
| CBaseRoughRectSearchTrainGuiParam::SaveModelToFile（声明） | 197 | 实现 cpp:382–579 |
| CBaseRoughRectSearchTrainGuiParam::LoadModelFromFile（声明） | 198 | 实现 cpp:581–1026 |
| `tagBaseRoughRectSearchSearchDataParam` / `CBaseRoughRectSearchSearchDataParam`（struct） | 203–303 | 搜索参数：候选数、分数、角度/尺度、排序、取点方式、检查工具开关与参数 |
| CBaseRoughRectSearchSearchDataParam::字段 | 205–246 | 见“搜索数据参数”表 |
| CBaseRoughRectSearchSearchDataParam::tagBaseRoughRectSearchSearchDataParam()（构造） | 249–293 | 候选 1、分数 0.8、角度 ±5°、尺度 1~1、排序关、间隙 64、取点 0 |
| CBaseRoughRectSearchSearchDataParam::GetSearchToolType | 295–298 | 返回 105 |
| CBaseRoughRectSearchSearchDataParam::SaveModelToFile（声明） | 300 | 实现 cpp:1028–1121 |
| CBaseRoughRectSearchSearchDataParam::LoadModelFromFile（声明） | 301 | 实现 cpp:1123–1378 |
| `tagBaseRoughRectSearchSearchGuiParam` / `CBaseRoughRectSearchSearchGuiParam`（struct） | 306–353 | 搜索结果显示开关、每条线显示模式、拟合点颜色 |
| CBaseRoughRectSearchSearchGuiParam::字段 | 308–321 | 见“搜索 GUI 参数”表 |
| CBaseRoughRectSearchSearchGuiParam::tagBaseRoughRectSearchSearchGuiParam()（构造） | 323–343 | 显示开关 true；线显示模式 0（直线）；OK 点黄色、NG 点红色 |
| CBaseRoughRectSearchSearchGuiParam::GetSearchToolType | 345–348 | 返回 105 |
| CBaseRoughRectSearchSearchGuiParam::SaveModelToFile（声明） | 350 | 实现 cpp:1380–1400 |
| CBaseRoughRectSearchSearchGuiParam::LoadModelFromFile（声明） | 351 | 实现 cpp:1402–1438 |
| `tagBaseRoughRectSearchTrainResult` / `CBaseRoughRectSearchTrainResult`（struct） | 356–402 | 训练结果：模板参考点、模板清晰度、训练图上四条线端点、检查模板参考点 |
| CBaseRoughRectSearchTrainResult::字段 | 358–373 | 见“训练结果”表 |
| CBaseRoughRectSearchTrainResult::tagBaseRoughRectSearchTrainResult()（构造） | 375–392 | 坐标清 0，清晰度置 1.0 |
| CBaseRoughRectSearchTrainResult::GetSearchToolType | 394–397 | 返回 105 |
| CBaseRoughRectSearchTrainResult::SaveModelToFile（声明） | 399 | 实现 cpp:1440–1487 |
| CBaseRoughRectSearchTrainResult::LoadModelFromFile（声明） | 400 | 实现 cpp:1489–1593 |

### 类 `CBaseRoughRectSearchTool : public CBaseSearchTool`（406–621）

声明行在头文件，实现行（cpp）供 search-10 对照。

| 类::函数 | 声明行 | 实现 cpp 行 | 一句话作用 |
|---|---|---|---|
| CBaseRoughRectSearchTool::CBaseRoughRectSearchTool() | 409 | 1595 | 构造：GUI 缺省几何/颜色、各 sv 工具缺省参数、GUID 关键字 |
| CBaseRoughRectSearchTool::CBaseRoughRectSearchTool(CBaseRoughRectSearchTool&) | 410 | 1873 | 拷贝构造（非 const 引用）；按参数重训各子工具 |
| CBaseRoughRectSearchTool::operator= | 411 | 2120 | 赋值（非 const 引用） |
| CBaseRoughRectSearchTool::~CBaseRoughRectSearchTool | 412 | 2377 | 析构 |
| CBaseRoughRectSearchTool::GetSearchToolType | 417 | 2385 | 返回 105 |
| CBaseRoughRectSearchTool::SetDisplay | 420 | 2391 | 绑定主显示控件 |
| CBaseRoughRectSearchTool::GetDisplay | 421 | 2416 | 取主显示控件 |
| CBaseRoughRectSearchTool::SetTrainResultDisplay | 422 | 2422 | 绑定主模板训练结果显示 |
| CBaseRoughRectSearchTool::GetTrainResultDisplay | 423 | 2438 | 取之 |
| CBaseRoughRectSearchTool::SetTrainResultDisplay1 | 424 | 2444 | 绑定检查模板训练结果显示 |
| CBaseRoughRectSearchTool::GetTrainResultDisplay1 | 425 | 2460 | 取之 |
| CBaseRoughRectSearchTool::SetGuiKeyText | 426 | 2466 | 设置 GUI 图元关键字前缀 |
| CBaseRoughRectSearchTool::GetGuiKeyText | 427 | 2484 | 取关键字前缀 |
| CBaseRoughRectSearchTool::ShowTrainGui | 428 | 2492 | 训练图元显隐 |
| CBaseRoughRectSearchTool::ShowTrainResultGui | 429 | 2502 | 训练结果图元显隐 |
| CBaseRoughRectSearchTool::ShowSearchResultGui | 430 | 2508 | 搜索结果图元显隐 |
| CBaseRoughRectSearchTool::UpdateGuiDisplay | 431 | 2902 | 统一刷新 |
| CBaseRoughRectSearchTool::ClearAllGui | 432 | 9730 | 清除全部图元 |
| CBaseRoughRectSearchTool::ClearResult | 433 | 9740 | 清结果数组与结果图元 |
| CBaseRoughRectSearchTool::SetGuiByCam | 434 | 9763 | 按相机分辨率重设 GUI 缺省大小 |
| CBaseRoughRectSearchTool::SetTrainDataParam | 437 | 2916 | 写入 tmp 训练数据参数（类型校验） |
| CBaseRoughRectSearchTool::GetTrainDataParam | 438 | 2934 | 读出 tmp 训练数据参数 |
| CBaseRoughRectSearchTool::SetTrainGuiParam | 439 | 2952 | 写入训练 GUI 参数 |
| CBaseRoughRectSearchTool::GetTrainGuiParam | 440 | 2972 | 读出训练 GUI 参数 |
| CBaseRoughRectSearchTool::SetTrainImage | 441 | 2992 | 设训练图 |
| CBaseRoughRectSearchTool::GetTrainImage | 442 | 3000 | 取训练图 |
| CBaseRoughRectSearchTool::SetMaskImage | 443 | 3008 | 设主模板掩模图 |
| CBaseRoughRectSearchTool::GetMaskImage | 444 | 3017 | 取掩模（受 m_bDlgGUIMask 控制是否从 GUI 取） |
| CBaseRoughRectSearchTool::SetMaskImage1 | 445 | 3030 | 设检查模板掩模图 |
| CBaseRoughRectSearchTool::GetMaskImage1 | 446 | 3039 | 取检查模板掩模 |
| CBaseRoughRectSearchTool::Train | 447 | 3736 | 按页签索引分派训练 |
| CBaseRoughRectSearchTool::IsTrained | 448 | 3920 | 按页签索引返回对应训练标志 |
| CBaseRoughRectSearchTool::SetTrainState | 449 | 3952 | 按页签索引强置训练标志 |
| CBaseRoughRectSearchTool::GetTrainResultImage | 450 | 3805 | 主模板训练结果图 |
| CBaseRoughRectSearchTool::GetTrainResultImage1 | 451 | 3849 | 检查模板训练结果图 |
| CBaseRoughRectSearchTool::GetTrainResult | 452 | 3885 | 拷出 tmp 训练结果 |
| CBaseRoughRectSearchTool::SetTrainResult | 453 | 3902 | 写入 tmp 训练结果 |
| CBaseRoughRectSearchTool::GetPatternImage | 454 | 9940 | 取模板原图 |
| CBaseRoughRectSearchTool::RestoreTrainParam | 455 | 9990 | 回滚 tmp 训练参数；重置 m_bDlgGUIMask/1=true |
| CBaseRoughRectSearchTool::SetSearchDataParam | 458 | 3985 | 写入 tmp 搜索参数 |
| CBaseRoughRectSearchTool::GetSearchDataParam | 459 | 4003 | 读出 tmp 搜索参数 |
| CBaseRoughRectSearchTool::SetSearchGuiParam | 460 | 4021 | 写入搜索 GUI 参数 |
| CBaseRoughRectSearchTool::GetSearchGuiParam | 461 | 4041 | 读出搜索 GUI 参数 |
| CBaseRoughRectSearchTool::Search | 462 | 8735 | 按页签索引 + 粗定位类型分派搜索 |
| CBaseRoughRectSearchTool::GetResultNum | 463 | 8823 | 结果个数 = m_SearchResultArray.size() |
| CBaseRoughRectSearchTool::GetResult | 464 | 8829 | 按下标取结果，越界返回 false |
| CBaseRoughRectSearchTool::RestoreSearchParam | 465 | 10001 | 回滚 tmp 搜索参数 |
| CBaseRoughRectSearchTool::LoadModelFromFile(CString) | 468 | 9004 | 从模板目录加载全部参数与子工具模型 |
| CBaseRoughRectSearchTool::SaveModelToFile(CString) | 469 | 9314 | 保存到模板目录 |
| CBaseRoughRectSearchTool::LoadModelTrainPatternImage | 470 | 8842 | 只读 ModelImage.bmp 作模板缩略图 |
| CBaseRoughRectSearchTool::SetLanguage | 472 | 10008 | 中英文切换 GUI 标签 |
| CBaseRoughRectSearchTool::GetResultErrInfo | 473 | 10327 | 错误码转文字（见错误码表） |
| CBaseRoughRectSearchTool::UpdateTrainGuiData | 477 | 9507 | GUI 图元 ↔ m_tmpTrainGuiParam 双向同步 |
| CBaseRoughRectSearchTool::UpdateSearchGuiData | 478 | 9610 | 搜索 GUI 同步 |
| CBaseRoughRectSearchTool::ClearGraphicsArray | 479 | 9717 | 清一组静态图元 |
| CBaseRoughRectSearchTool::UpdateTrainGuiDisplay | 480 | 2518 | 刷新训练图元 |
| CBaseRoughRectSearchTool::UpdateSearchResultGuiDisplay | 481 | 2764 | 刷新结果图元 |
| CBaseRoughRectSearchTool::ClearTrainGui | 482 | 9821 | 清训练图元 |
| CBaseRoughRectSearchTool::ClearResultGui | 483 | 9869 | 清结果图元 |
| CBaseRoughRectSearchTool::UpdateDisplayEditMask | 484 | 9674 | 刷新主模板掩模编辑器 |
| CBaseRoughRectSearchTool::UpdateDisplayEditMask1 | 485 | 9695 | 刷新检查模板掩模编辑器 |
| CBaseRoughRectSearchTool::QuickToolTrain | 487 | 3051 | 主几何模板训练 |
| CBaseRoughRectSearchTool::PatternToolTrain | 488 | 3179 | 主区域模板训练 |
| CBaseRoughRectSearchTool::QuickToolTrain1 | 489 | 3321 | 检查几何模板训练 |
| CBaseRoughRectSearchTool::PatternToolTrain1 | 490 | 3453 | 检查区域模板训练 |
| CBaseRoughRectSearchTool::BaseToolTrain | 491 | 3598 | “无粗定位”：不训练图像，直接置两个 OK 标志 |
| CBaseRoughRectSearchTool::LineToolTrain | 492 | 3616 | 在训练图上跑四条找线并记端点 |
| CBaseRoughRectSearchTool::BaseQuickToolSearch | 495 | 5803 | 运行态主流程（几何粗定位） |
| CBaseRoughRectSearchTool::BasePatternToolSearch | 496 | 6724 | 运行态主流程（区域粗定位） |
| CBaseRoughRectSearchTool::BaseLineToolSearch | 497 | 7614 | 运行态主流程（无粗定位，直接找线） |
| CBaseRoughRectSearchTool::ExeRoughToolCheck | 498 | 8411 | 按 m_nBaseRoughSearchToolIndex1 分派检查 |
| CBaseRoughRectSearchTool::ExeRoughQuickToolCheck | 499 | 8437 | 几何检查模板在随动窗口内复核 |
| CBaseRoughRectSearchTool::ExeRoughPatternToolCheck | 500 | 8594 | 区域检查模板在随动窗口内复核 |
| CBaseRoughRectSearchTool::QuickToolSearch | 502 | 4060 | 页签 0 测试：仅几何粗定位 |
| CBaseRoughRectSearchTool::PatternToolSearch | 503 | 4199 | 页签 0 测试：仅区域粗定位 |
| CBaseRoughRectSearchTool::QuickToolSearch1 | 504 | 4314 | 页签 3 测试：仅检查几何模板 |
| CBaseRoughRectSearchTool::PatternToolSearch1 | 505 | 4454 | 页签 3 测试：仅检查区域模板 |
| CBaseRoughRectSearchTool::BaseToolSearch | 506 | 4568 | 页签 0 测试：无粗定位 |
| CBaseRoughRectSearchTool::LineToolSearch | 507 | 4585 | 页签 1 测试：在训练位置直接找四线 |
| CBaseRoughRectSearchTool::LineToolInspectSearch | 508 | 5194 | 页签 2 测试：同上（去掉了已注释的求交段） |
| CBaseRoughRectSearchTool::ShowSearchResultRect | 512 | 10076 | 画粗定位结果仿射框 |
| CBaseRoughRectSearchTool::ShowSearchResultRect1 | 515 | 10095 | 画检查工具框（第 3 参数缺省 TRUE） |
| CBaseRoughRectSearchTool::ShowSearchResultCross | 518 | 10124 | 画粗定位参考点 |
| CBaseRoughRectSearchTool::ShowSearchResultCross1 | 521 | 10158 | 画检查工具参考点 |
| CBaseRoughRectSearchTool::ShowSearchResultLineCross | 524 | 10192 | 画交点/输出点（红十字 40×40，带坐标标签） |
| CBaseRoughRectSearchTool::ShowSearchResultLine | 527 | 10237 | 画找到的直线（无限长） |
| CBaseRoughRectSearchTool::ShowSearchResultLineSeg | 530 | 10263 | 画找到的线段 |
| CBaseRoughRectSearchTool::ShowFindLineFitPoint | 533 | 10289 | 画拟合点（用上=OK 色，剔除=NG 色） |
| 成员：sv 算法对象 | 537–541 | m_PatternSearchTool / m_QuickSearchTool / m_FindLineTool[4] / m_PatternSearchTool1 / m_QuickSearchTool1 |
| 成员：显示与容器 | 542–550 | 主显示、两个训练结果显示、交互/静态容器、关键字 |
| 成员：tmp 参数与图像 | 551–558 | 编辑中的参数（Set/Get 操作的对象） |
| 成员：已提交参数与结果 | 559–569 | 训练成功后才覆盖；m_SearchResultArray 是对外结果 |
| 成员：状态标志与颜色线宽 | 570–580 | 5 个训练 OK 标志；训练蓝、搜索绿，线宽 1 |
| 成员：训练 GUI 图元 | 584–599 | 主/检查两套训练框、搜索框、参考点、特征链、掩模编辑器；4 个找线图元 |
| 成员：结果 GUI 图元池 | 602–619 | 定长数组池 + 指针向量；拟合点池每线 4096 |

---

## 工作原理

### 1. 工具的组成：一个“矩形定位”由三段算法串起来

类里同时持有 5 类底层 sv 算法对象（头 537–541）：

| 成员 | sv 类型 | 角色 |
|---|---|---|
| `m_QuickSearchTool` | `scQuickSearchTool` | 主粗定位（“几何定位”，轮廓特征匹配，可搜旋转+缩放） |
| `m_PatternSearchTool` | `scPatternSearchRot` | 主粗定位（“区域定位”，灰度相关匹配，带旋转） |
| `m_FindLineTool[4]` | `scFindLine` | 四条卡尺找线（RANSAC 拟合） |
| `m_QuickSearchTool1` | `scQuickSearchTool` | 粗定位检查工具（第二模板，几何） |
| `m_PatternSearchTool1` | `scPatternSearchRot` | 粗定位检查工具（第二模板，区域） |

主粗定位只用一个，由训练参数 `m_nBaseRoughSearchToolIndex`（头 21）选：0 = 几何，1 = 区域，2 = 不做粗定位（找线框固定在训练位置）。检查工具由 `m_nBaseRoughSearchToolIndex1`（头 49）选：0 = 几何，1 = 区域。

四条找线的编号与矩形四角的固定对应关系（cpp:6029–6035 的注释图）：

```
        L0
    P0------P3
 L1 |        | L3
    P1------P2
        L2
```

角点定义：P0 = L0∩L1（左上），P1 = L1∩L2（左下），P2 = L2∩L3（右下），P3 = L3∩L0（右上）。交点用 `sfInterSectLineLine` 求**无限长直线**的交点（cpp:6038–6067），不要求线段相交。

### 2. 页签索引状态机 `m_nBaseSearchToolIndex`

该字段在基类（BaseSearchTool.h:265），构造缺省为 −1（BaseSearchTool.cpp:25）。设置界面（DlgBaseRoughRectSearchTool.cpp:419/505/538/571）按当前页签改成 0–3；关闭对话框回到运行态时，DlgSearch.cpp:1123 等处又置回 −1。

| 值 | 含义 | Train()（cpp:3736） | Search()（cpp:8735） | IsTrained()（cpp:3920） |
|---|---|---|---|---|
| −1 | 运行态（完整流程） | 什么也不做，返回 false | 按 m_nBaseRoughSearchToolIndex：0→BaseQuickToolSearch，1→BasePatternToolSearch，2→BaseLineToolSearch | default 分支 → false |
| 0 | 粗定位页 | 0→QuickToolTrain，1→PatternToolTrain，2→BaseToolTrain | 0→QuickToolSearch，1→PatternToolSearch，2→BaseToolSearch | m_bQuickTrainOK ‖ m_bPatternTrainOK |
| 1 | 找线页 | LineToolTrain | LineToolSearch | m_bLineTrainOK |
| 2 | 检测页 | 直接 true | LineToolInspectSearch | false |
| 3 | 粗定位检查页 | 按 Index1：0→QuickToolTrain1，1→PatternToolTrain1 | 按 Index1：0→QuickToolSearch1，1→PatternToolSearch1 | m_bQuickTrainOK1 ‖ m_bPatternTrainOK1 |

运行态的 IsTrained 走 default 返回 false（cpp:3942–3946）。外部若在 −1 状态下调 IsTrained，会把一个已经训练好的工具误判为“未训练”；判定是否训练要以各个 OK 标志为准。

### 3. 训练数据参数 `CBaseRoughRectSearchTrainDataParam`（头 19–115）

基类字段 `m_nImageChannel`（BaseSearchTool.h:105–110）：0 =(R+G+B)/3，1 = R，2 = G，3 = B。彩色图（PixelSize≠1）在训练和搜索前都先经 `GetProcessImage` 转成 8 位灰度（例如 cpp:3625–3641、5852–5868）。

| 字段 | 头行 | 缺省 | 单位/取值 | XML 键（cpp:15–127） | 用途 |
|---|---|---|---|---|---|
| m_nBaseRoughSearchToolIndex | 21 | 0 | 0 几何 / 1 区域 / 2 无粗定位 | BaseRoughSearchToolIndex | 主粗定位类型 |
| m_bMaskEnable | 22 | false | | MaskEnable | 训练是否带掩模（掩模来自 GUI 编辑器，cpp:3079） |
| m_CoarseScale | 25 | CoarseScale1 | 枚举 1..6 = 原图、1/2、1/4、1/8、1/16、1/32（svDef.h:279–287） | CoarseScale | 区域模板金字塔最粗层 |
| m_Accuracy | 26 | AccuracyFine | 1 高精 / 2 精细 / 4 粗略（svDef.h:271–276） | Accuracy | 区域模板精度 |
| m_dAngleLow / m_dAngleHigh | 27–28 | −10 / +10 | 度 | AngleLow / AngleHigh | **区域模板**的旋转搜索范围，训练时写死（cpp:3209–3220）；Low==High 时设成标称角 |
| m_nCycleNumber | 29 | 1 | 整数 | CycleNumber | 区域模板旋转周期（对称件，`SetDofRotateCycle`，cpp:3189） |
| m_dGrau | 32 | 2.0 | 像素 | Grau | 几何模板颗粒度 |
| m_lNoiseThre | 33 | 10 | 灰度 | NoiseThre | 几何模板噪声阈值 |
| m_lLengthThre | 34 | 20 | 像素 | LengthThre | 几何模板最短特征链长度 |
| m_bDlgGUIMask | 35 | true | | **不落盘** | 运行期标志：掩模取自 GUI 还是外部设入（cpp:3019、9680） |
| m_bLineParaSame | 38 | true | | LineParaSame | 四线参数一致；只落盘，工具和对话框都不读 |
| m_nLineOutPointNum[i] | 39 | 10 | 点数 | LineTrainData_i/LineOutPointNum | RANSAC 允许剔除的局外点数 |
| m_dLineContrastThre[i] | 40 | 10.0 | 灰度差 | …/LineContrastThre | 卡尺边缘对比度阈值 |
| m_lLineFilterHalfWidth[i] | 41 | 1 | 像素 | …/LineFilterHalfWidth | 卡尺滤波半宽 |
| m_edgePropertyLine[i] | 42 | eDontCare(2) | 0 暗→亮 / 1 亮→暗 / 2 任意（svDef.h:159–164） | …/edgePropertyLine | 边缘极性 |
| m_bLineEnableDualEdge[i] | 43 | false | | …/LineEnableDualEdge | 双边缘（第二边缘极性取反） |
| m_bLineSortByScore[i] | 44 | true | | …/LineSortByScore | 卡尺内多边缘按分数选 |
| m_nLineFitPointIndex[i] | 45 | 0 | 序号 | …/LineFitPointIndex | 每个卡尺取第几个边缘点参与拟合 |
| m_nBaseRoughSearchToolIndex1 | 49 | 0（结构体）/ **2**（工具构造，cpp:1762） | 0 / 1 | BaseRoughSearchToolIndex1 | 检查工具类型 |
| m_bMaskEnable1…m_bDlgGUIMask1 | 50–61 | 与主模板相同 | | 键名加后缀 `1` | 检查模板的同名参数 |

工具构造时（cpp:1748–1773）会用 sv 工具自身的缺省值覆盖 Grau/NoiseThre/LengthThre/Accuracy/CoarseScale，因此结构体构造写的 2.0/10/20/Fine/Coarse1 只是兜底值。

### 4. 训练 GUI 参数 `CBaseRoughRectSearchTrainGuiParam`（头 118–200）

| 字段 | 头行 | 缺省 | 单位 | XML 键（cpp:382–579） | 说明 |
|---|---|---|---|---|---|
| m_PatternTrainRect | 120 | 由 GUI（中心 350,240，100×100） | 像素 | PatternTrainRect/{OriginX,OriginY,SizeX,SizeY} | 区域模板训练框（轴对齐） |
| m_QuickTrainAffineRect | 121 | 中心 350,240，100×100，0 转角 | 像素/弧度 | QuickTrainAffineRect/{CenterX,CenterY,XLength,YLength,XRotation,Skew} | 几何模板训练框（仿射） |
| m_SearchRect | 122 | 中心 350,240，652×380 | 像素 | SearchRect/{…} | 主粗定位搜索框 |
| m_ModelPoint | 124 | 350,240 | 像素 | ModelPoint/{CenterX,CenterY} | 模板参考点，传给 Train 作为模型原点 |
| m_bModelPointVisible | 125 | true | | ModelPointVisible | |
| m_bQuickFeature / m_bTrainRectVisible / m_bSearchRectVisible / m_bLineVisible | 126–130 | true | | 不落盘 | 显示开关 |
| m_nLineCaliperNum[i] | 132 | 20 | 个 | LineTrainGUI_i/LineCaliperNum | 卡尺个数 |
| m_dLineStartX/Y、m_dLineEndX/Y[i] | 133–136 | 100 | 像素 | …/LineStartX… | 找线框起止点（训练图坐标） |
| m_dLineCaliperProjectLen[i] | 137 | 20 | 像素 | …/LineCaliperProjectLen | 卡尺投影（沿线方向）长度 |
| m_dLineCaliperSearchLen[i] | 138 | 100 | 像素 | …/LineCaliperSearchLen | 卡尺搜索（垂直线方向）长度 |
| m_LineCaliperSearchRotation[i] | 139 | π/2 | 弧度 | …/LineCaliperSearchRotation | 卡尺搜索方向相对线方向的角度 |
| m_vdLineCaliperMaskData[i] / m_vbLineCaliperMask[i] | 141–142 | 空 | | MaskParam/{MaskDataNum,MaskData%d,EnableMaskDataNum,EnableMaskData%d} | 卡尺掩膜：哪些卡尺不参与 |
| m_bLineEnableMask[i] / m_bLineCaliperVisible[i] | 143–144 | false | | LineEnableMask / LineCaliperVisible | |
| *1 后缀组 | 149–158 | 同主模板 | | 键名加 `1` | 检查模板的训练框、搜索框、参考点 |

结构体构造只给可见性和找线缺省；训练框/搜索框/参考点的初值来自工具构造时 GUI 图元的缺省几何（cpp:1613–1641、1775–1785）。GUI 找线缺省位置是 `(200+50i, 300+50i)→(200+50i, 150+50i)`，卡尺 20 个、方向 90°、搜索 50、投影 5（cpp:1653–1658）。这和结构体缺省（100/100/20/100）不一致，实际以 GUI 同步回来的值为准。

### 5. 搜索数据参数 `CBaseRoughRectSearchSearchDataParam`（头 203–303）

| 字段 | 头行 | 缺省 | 单位 | XML 键（cpp:1028–1121） | 实际用途 |
|---|---|---|---|---|---|
| m_nSearchNum | 205 | 1 | 个 | SearchNum | 几何：SetNumToFind；区域：SetAcceptNum |
| m_bEnableSharpness / m_dSharpThre | 206–207 | false / 0.5 | 比值 | EnableSharpScore / SharpThre | 清晰度过滤：搜到的清晰度÷训练清晰度 < 阈值 → 丢弃该候选 |
| m_dAcceptScore | 208 | 0.8 | 0–1 | AcceptScore | 接收分数；注释说“=混淆阈值，×0.9=接收阈值”，但代码直接传给 SetAcceptThreshold/SetAcceptScore，没有 ×0.9 |
| m_dAngleLow / m_dAngleHigh | 210–211 | −5 / +5 | 度 | AngleLow / AngleHigh | **只对几何粗定位生效**（SetDofZoneRotate，cpp:5832）；区域用训练参数的角度 |
| m_dSizeLow / m_dSizeHigh | 212–213 | 1.0 / 1.0 | 倍 | SizeLow / SizeHigh | 几何缩放范围，`SetDofZoneSize(low, high, 5)` |
| m_bCoordSortEnable / m_nCoordSortMethod / m_nCoordSortOrderX/Y / m_dCoordSortGap | 215–219 | false / XOnly / 升 / 升 / 64 | 像素 | CoordSort* | 多候选按坐标排序（`SortByCoordXY(gap, method, ordX, ordY)`）。方法：0 只按 X，1 只按 Y，2 先 X 后 Y，3 先 Y 后 X；顺序 0 降、1 升（svDef.h:136–149）。gap 是“同一行/列”的容差 |
| m_nCornerResult | 221 | 0 | 0–10 | CornerResult | 输出点选择，见第 7 节 |
| m_bCornerAngle / m_dCornerAngleReal / m_dCornerAngleRange / m_nLineAngleMode | 223–227 | FALSE / 0 / 0 / 0 | | CornerAngle / CornerAngleReal / CornerAngleRange / LineAngleMode | **落盘但无人使用**（工具与对话框都不读，从角定位工具抄来） |
| m_dCornerAngle | 224 | 0 | | 不落盘 | 完全未用 |
| m_bRoughCheckTool1 | 231 | FALSE | | RoughCheckTool1 | 是否启用粗定位检查工具 |
| m_nSearchNum1…m_dCoordSortGap1 | 232–246 | 同上 | | 键名加 `1` | 检查工具参数；排序参数 1 在检查流程里未用 |

### 6. 搜索 GUI 参数与训练结果

搜索 GUI（头 306–353）：`m_nLineSearchShowMode[i]` 0 = 结果写进 `m_vLineSearchResult`（直线），1 = 写进 `m_vLineSegSearchResult`（线段）（cpp:6657–6684）。`m_bLineShowFitPoint[i]` 控制拟合点显示；拟合点颜色 OK = RGB(255,255,0)，NG = RGB(255,0,0)。落盘的只有 `LineSearchGui_i/{LineShowFitPoint, LineSearchShowMode}`（cpp:1380–1400），颜色不落盘。

训练结果（头 356–402）：

| 字段 | 缺省 | XML 键（cpp:1440–1487） | 来源 |
|---|---|---|---|
| m_dModelX / m_dModelY | 0 | ModelX / ModelY | 训练后取 `GetModelOrigin` / `GetPatternOrigin`（cpp:3163、3305；检查模板 3434、3579），也就是 m_ModelPoint |
| m_dSharpness | 1.0 | Sharpness | 训练框外接矩形的 `scImageSharpness`；算失败置 1 |
| m_dLineStartX/Y、m_dLineEndX/Y[i] | 0 | LineTrainResult_i/{LineStartX…} | LineToolTrain 在训练图上找到的线段端点（cpp:3717–3723） |
| m_dModelX1 / m_dModelY1 / m_dSharpness1 | 0 / 0 / 1.0 | ModelX1 / ModelY1 / Sharpness1 | 检查模板的同名量 |

注意：搜索时找线框用的是 **GUI 找线框**（m_TrainGuiParam.m_dLineStartX…），而不是训练结果里的端点。训练结果端点只供显示和记录。

### 7. 运行态主流程（m_nBaseSearchToolIndex = −1）

以 `BaseQuickToolSearch`（cpp:5803–6722）为准，区域版与之同构。

**前置检查**：m_bQuickTrainOK 否则 −2；m_bLineTrainOK 否则 −36。区域版为 −12 / −36。

**步骤 1：粗定位参数**（失败一律 −1，区域版 −11）
- 几何：NumToFind = m_nSearchNum；AcceptThreshold = m_dAcceptScore；DofZoneRotate(AngleLow°, AngleHigh°, 360°)；NominalSize = 1.0；DofZoneSize(SizeLow, SizeHigh, 5)。
- 区域：只设 AcceptNum 和 AcceptScore。角度范围、周期、精度、最粗层在训练时固定。

**步骤 2：执行**：在 `m_TrainGuiParam.m_SearchRect` 内搜索（用的是训练时已提交的搜索框）。返回 false 或结果数 ≤ 0 → −1 / −11。

**步骤 3：排序**：m_bCoordSortEnable 为真时调用 SortByCoordXY。

**步骤 4：逐候选**，i < min(结果数, MAXRESNUM = 50)：
1. 清晰度过滤：s = sharp(MatchRect) / m_TrainResult.m_dSharpness，若 s < m_dSharpThre 就 `continue`。清晰度算失败时不过滤。
2. 位姿：p = 候选位置（即参考点在搜索图上的位置），θ = 候选旋转（弧度），m = 模型原点（训练参考点）。平移
   $$T = p - R(\theta)\,m,\qquad R(\theta)=\begin{pmatrix}\cos\theta & -\sin\theta\\ \sin\theta & \cos\theta\end{pmatrix}$$
   （cpp:5932–5938）。
3. 四条找线框随动：训练图上的起止点 $x$ 映射到 $x' = R(\theta)\,x + T$（cpp:5964–5968），等价于 $x' = R(\theta)(x-m)+p$。卡尺数、掩膜、(数量, 搜索方向, 搜索长度, 投影长度) 原样取 GUI 参数。卡尺方向不额外加 θ，它是相对线方向的角度。
4. 找线属性：`SetOutLineNum(局外点数, eRansacRobust)`、`SetFitPointIndex`、`EnableCaliperSortByScore`。双边缘时第二极性取反（暗→亮 ↔ 亮→暗，任意保持任意），调用四参数 `SetCaliperProperty(对比度, 极性1, 极性2, 半宽)`；否则调用三参数版（cpp:5975–5991）。
5. 任一条线失败 → 错误码 −31−j（j = 0..3，即 −31..−34），**整个 Search 立即返回 false**，不会换下一个候选。
6. 四交点 P0..P3，任一失败 → −35。
7. 按 m_nCornerResult 填结果（cpp:6069–6649）：

| 值 | 界面文字（cpp 注释） | m_dPosX/Y | m_dAngle（度） | 辅助点 |
|---|---|---|---|---|
| 0 | （直线12交点）与（直线34交点） | P0 | 粗定位旋转 | aux[0] = P2（对角） |
| 1 | 四条直线交点 | 粗定位位置 p | 粗定位旋转 | aux[0..3] = P0, P1, P2, P3 |
| 2 | 矩形中心 | (P0+P1+P2+P3)/4 | 粗定位旋转 | — |
| 3 | 左上（直线12交点） | P0 | 粗定位旋转 | — |
| 4 | 右上（直线14交点） | P3 | 粗定位旋转 | — |
| 5 | 左下（直线23交点） | P1 | 粗定位旋转 | — |
| 6 | 右下（直线43交点） | P2 | 粗定位旋转 | — |
| 7 | 上（直线1中点） | (P0+P3)/2 | L0 方向角 SignedNorm | — |
| 8 | 左（直线2中点） | (P0+P1)/2 | L1 方向角 SignedNorm | — |
| 9 | 下（直线3中点） | (P1+P2)/2 | L2 方向角 SignedNorm | — |
| 10 | 右（直线4中点） | (P2+P3)/2 | L3 方向角 SignedNorm | — |
| 其它 | — | 保持 0,0 | 0 | 仍然 push 进结果 |

   m_dScore 一律取粗定位分数。辅助角 `m_vdAuxiliaryAngle` 在这里从不赋值（保持 0）。0–6 号的角度**只来自粗定位**，并不用四条线修正。7–10 号用单条边的方向角，范围 [−180°, 180°)，与粗定位角无关。
8. 附加结果：`m_vTrainSearchRect` 压入粗定位匹配框；按每条线的显示模式压入直线或线段端点（`CResultLine.m_vLineX/Y[0..1]`）。
9. 若 m_bRoughCheckTool1：调 ExeRoughToolCheck（第 8 节）。失败时把该结果连同 `m_vACFSearchRect{m_bFindRect=FALSE, 检查窗口}` 一起 push，然后**返回 false**；成功时压入 `{TRUE, 检查模板匹配框}`。
10. push 结果。

**步骤 5**：循环结束后结果为空 → false（此时错误码可能仍为 0，比如全被清晰度过滤掉）。否则把 m_tmpSearchDataParam / m_tmpSearchGuiParam 提交为正式参数，返回 true。

**无粗定位版**（BaseLineToolSearch，cpp:7614 起）：要求 m_bQuickTrainOK 和 m_bPatternTrainOK 都为真，否则 −21（BaseToolTrain 会把两者置 true，cpp:3605–3606）；还要求 m_bLineTrainOK，否则 −36。找线框直接用 GUI 训练坐标，不做变换。结果只有一个。与几何/区域版的差别：0–6 号角度 = 0.0，分数 = 1.0；**1 号主位置 = P0**（几何版是粗定位位置）；0 号额外写 aux 角 [0] = 0.0；7–10 号同样用线方向角。

### 8. 粗定位检查工具（第二模板，头 498–500）

用途：主模板定位后，在由主模板位姿推算出的小窗口里再匹配一个第二特征，作为防错（例如检查方向或有无）。

窗口推算（cpp:8498–8518 几何；8636–8657 区域）：设检查模板训练框中心为 $c_1$，函数参数依次为 TrainModelPoint $A$、SearchModelPoint $B$、角度 $\theta$，则

$$c' = R(\theta)(c_1 - A) + B$$

窗口是中心 $c'$、边长为训练框 1.5 倍的仿射框。几何版的旋转是训练框旋转加 θ、错切沿用训练框；区域版的旋转是 θ、错切 0。实际搜索用这个仿射框的轴对齐外接矩形。

- 几何检查：NumToFind = m_nSearchNum1，Accept = m_dAcceptScore1，旋转 [AngleLow1, AngleHigh1]，尺度 [SizeLow1, SizeHigh1]，步数 5。没训练 → −42；其余失败 → −41。
- 区域检查：AcceptNum = m_nSearchNum1，AcceptScore = m_dAcceptScore1。没训练 → −52；其余失败 → −51。
- 只看第 0 个结果（`for k<1`）。启用清晰度时，比值用 m_TrainResult.m_dSharpness1。
- 分派函数（cpp:8411–8435）：Index1 不是 0/1 时直接返回 false，**不设错误码**。

调用方传参：几何/区域主流程传 `(pos, tmModelPoint, dRotation)`（cpp:6690、7581），无粗定位版传 `(0,0)、(0,0)、0`（cpp:8377）。见“疑点”第 1 条。

### 9. 训练流程要点

- QuickToolTrain（cpp:3051–3177）：依次设 Granularity / NoiseThre / LengthThre，失败 −1；有掩模时掩模取自 GUI 掩模编辑器；`Train(图, [掩模], 仿射训练框, ModelPoint.x, ModelPoint.y)`；在训练框外接矩形上算清晰度；模型原点写入 m_dModelX/Y；然后提交 tmp → 正式。
- PatternToolTrain（cpp:3179 起）：SetDofRotateCycle(周期) → SetAccuracy → SetCoarsestScale；角度 |Low−High| < DBL_EPSILON 时设标称角，否则设区间（步长 360°）。失败 −11。
- LineToolTrain（cpp:3616–3733）：在训练图上按 GUI 坐标跑四线，任一失败 −31−i；成功后存端点，置 m_bLineTrainOK。求交那段已被注释掉，所以训练阶段不检查四线是否相交。
- BaseToolTrain（cpp:3598–3614）：不碰图像，直接置 m_bQuickTrainOK = m_bPatternTrainOK = true。

### 10. 错误码（GetResultErrInfo，cpp:10327–10469；格式 `"Err:%d"` + 文字）

| 码 | 中文 | 英文 |
|---|---|---|
| −1 | 几何定位失败 | Quick Search failed |
| −2 | 几何训练未成功 | Quick Train is NG |
| −11 | 区域定位失败 | Pattern Search failed |
| −12 | 区域训练未成功 | Pattern Train is NG |
| −21 | 粗定位训练未成功 | Rough Train is NG |
| −31..−34 | 找线1..4失败 | Find line1..4 failed |
| −35 | 求交点失败 | Find the intersection of line failed |
| −36 | 找线训练未成功 | Line Train is NG |
| −41 / −42 | 几何检查定位失败 / 几何检查训练未成功 | Quick Check … |
| −51 / −52 | 区域检查定位失败 / 区域检查训练未成功 | Pattern Check … |

### 11. 结果如何进入对位（多标记点）

vsBaseVisionAlign.cpp:54215–54300：目标搜索工具类型为本工具时，一个相机拍一张图，就能同时给多个对位位置供点。
- “2 位置不分离”或“4 位置目标对象分离”时：主结果给位置 0（或分离时的 n/2），`aux[0]` 给下一个位置（vsBaseVisionAlign.cpp:54230–54266）。配合 m_nCornerResult = 0，就是“左上角 P0 + 右下角 P2”两点对位。
- “4 位置不分离”或“8 位置分离”时：`aux[0..3]` 依次给 4 个位置，主位置不用（vsBaseVisionAlign.cpp:54271–54300）。配合 m_nCornerResult = 1，就是四角对位。这时每个位置的角度取 `m_vdAuxiliaryAngle`，在本工具里恒为 0。

### 12. GUI 资源上限（头 612–619）

结果图元是定长数组池：粗定位框/十字各 50；检查框 100（MAXRESNUM×2，注释说“1 个训练区域，1 个搜索区域”）；交点十字 200（MAXRESNUM×4）；直线/线段每条线 50；拟合点每条线 4096。拟合点在多候选之间累加（ShowFindLineFitPoint 用向量 size 作下标，cpp:10303–10305），**没有越界检查**。

---

## 接口与调用关系

本范围（经 .cpp 实现）调用的东西：
- sv 算法库：`scQuickSearchTool`（SetGranularity / SetNoiseThre / SetLengthThre / Train / SetNumToFind / SetAcceptThreshold / SetDofZoneRotate / SetDofNominalSize / SetDofZoneSize / Execute / GetResult / SortByCoordXY / GetModelOrigin / GetTrainAffineRectRegion / GetTrainModelImage）；`scPatternSearchRot`（SetDofRotateCycle / SetAccuracy / SetCoarsestScale / SetDofNominalRotate / SetDofZoneRotate / SetAcceptNum / SetAcceptScore / Execute / GetPatternOrigin / GetTrainRectRegion / GetPatternImage）；`scFindLine`（SetCaliperNum / SetCaliperMasked / SetCaliperParams / SetStartXYEndXY / SetOutLineNum(eRansacRobust) / SetFitPointIndex / EnableCaliperSortByScore / SetCaliperProperty / Execute / GetUsed / GetFitData）；`scImageSharpness::Execute`；`sfInterSectLineLine`。
- 基类 `CBaseSearchTool::GetProcessImage`（BaseSearchTool.h:270）、`CreateGUID`、`GetResultErrNumber`。
- XML：`vcXMLConfigurator` 的 AddElem / FindElem / EnterElem / LeaveElem / GetElemData。

调用本范围的地方：
- 工厂：`vsBaseVisionAlign.cpp:41277–41280`（new）、`41396–41400`（拷贝构造克隆）；`DlgSearch.cpp:2095`（拷贝）、`2927`（new）。
- 设置界面：`DlgBaseRoughRectSearchTool.cpp`（设置页签索引、读写参数，见 ui-search-02/03）。
- 运行时结果消费：`vsBaseVisionAlign.cpp:54230、54271、54348、54374`（多标记点辅助位置）。
- 名称显示：`VisionAlignGui.cpp:695/1070/1482/1688`、`DlgSearchToolModelLibrary.cpp:2327`。
- 系统开关：`SysPlatformInfo.h:507`。

---

## 复刻要点

1. **角点编号与交线顺序**必须原样保留：P0 = L0∩L1，P1 = L1∩L2，P2 = L2∩L3，P3 = L3∩L0。交点按无限长直线求。m_nCornerResult 的 0–10 映射（含 0 号 aux = P2、1 号主点 = 粗定位点、几何版和无粗定位版在 1 号上的差异）原样照搬，否则多标记点对位的点位会错乱。
2. **角度来源**：0–6 号输出粗定位旋转（度，`scDegree(GetRotate())`）；7–10 号输出该边方向角并 SignedNorm 到 [−180°, 180°)；无粗定位版 0–6 号恒为 0。辅助角恒为 0。
3. **找线框随动公式** $x' = R(\theta)x + p - R(\theta)m$，其中 θ 取粗定位旋转（弧度），m 取模型原点（训练参考点）。卡尺搜索方向是相对线方向的量，不再叠加 θ。
4. **失败语义**：任一候选找线或求交失败，整次搜索返回 false，不尝试下一个候选。错误码 −31−j / −35。检查工具失败时，结果已 push 但 Search 仍返回 false。
5. **参数生效时机**：搜索框、找线 GUI 参数、找线属性取**已提交**（训练时提交）的 m_TrainGuiParam / m_TrainDataParam；搜索参数取 tmp，搜索成功后才提交。区域模板的角度范围只在训练时生效，改搜索参数里的角度对区域模式无效。
6. **清晰度**按“搜索值 ÷ 训练值”与阈值比较。训练时清晰度算失败记 1.0，搜索时算失败不过滤。
7. **双边缘极性**：第二极性 = 第一极性取反，任意保持任意。
8. **XML 键名**（第 3–6 节表格）和“任一键缺失即整体加载失败”的严格行为（LoadModelFromFile 逐键 `return FALSE`）。如果要兼容读取 BetterVision 模板，键名、层级（`LineTrainData_i`、`LineTrainGUI_i/MaskParam`、`LineSearchGui_i`、`LineTrainResult_i`）和数值格式（`%f` / `%d`）都要一致。
9. 模板缩放步数常量 5、检查窗口 1.5 倍、候选上限 50。

---

## 疑点与缺陷

1. **检查工具的参数传反了**（cpp:6690、7581）：声明是 `(TrainModelPoint, SearchModelPoint, dSearchAngle)`（头 498–500），实参却是 `(pos, tmModelPoint, θ)`，即“搜索位置”被当成训练参考点、“训练原点”被当成搜索参考点。结果窗口中心变成 $R(\theta)(c_1-p)+m$，而正确值是 $R(\theta)(c_1-m)+p$，两者相差 $(I+R(\theta))(m-p)\approx 2(m-p)$。产品相对训练位置偏移 d 时，检查窗口会反向偏 2d；超过约 0.25 倍窗口尺寸就会误报 −41/−51。复刻时应按正确公式实现，并在文档里注明与原版的差异（或者做成兼容开关）。
2. 工具构造把 `m_nBaseRoughSearchToolIndex1` 设成 2（cpp:1762），而 ExeRoughToolCheck 只认 0/1。如果用户启用检查却没选类型，就永远失败，且错误码保持 0（cpp:8427–8430）。
3. 检查函数里的清晰度过滤用 `continue` 跳过唯一一个结果后，仍然返回 `bRetCheck = true`，而 `affineRect` 没有赋值（cpp:8574–8576、8591）。实际效果是清晰度不达标也算检查通过。
4. 多候选时，前面的候选已 push 进结果，后面某个候选找线失败就整体返回 false。这时 GetResultNum() > 0 但 Search 失败，上层若只看结果数会出错。
5. m_nCornerResult ≥ 11 时走 default，坐标为 (0,0) 的结果仍被 push。
6. `m_bCornerAngle / m_dCornerAngleReal / m_dCornerAngleRange / m_nLineAngleMode` 落盘却无人使用；`m_dCornerAngle` 完全没用；`m_bLineParaSame` 只落盘。这些都是从角定位工具复制来的残留。
7. m_dAcceptScore 的注释（混淆阈值，×0.9 = 接收阈值）与代码不符，代码直接作为接收阈值。
8. 运行态（−1）下 IsTrained() 恒为 false（cpp:3942）。
9. 拟合点 GUI 池每线 4096，累计 50 个候选 × 卡尺数，卡尺数超过 81 就可能越界写（cpp:10305，无检查）。
10. 头文件 309、321 行注释“是够可见”应为“是否可见”；312 行 `m_bLineCrossVisible` 的注释抄了上一行（实为交点可见）。SetGuiByCam 声明的形参名 `m_Width/m_Height` 用了成员前缀（头 434）。
11. 拷贝构造和 operator= 取非 const 引用（头 410–411），无法从 const 对象拷贝。
12. 结构体构造的找线缺省（100/100/20/100/π/2）与 GUI 构造的缺省（起止点错开、搜索 50、投影 5）不一致，新建工具时以 GUI 同步回来的值为准。
13. 无粗定位版要求“几何 OK 且区域 OK”，复用了 −21 码；它与几何版在 1 号主点上的语义也不同（P0 vs 粗定位点）。这是同一 m_nCornerResult 在不同模式下含义不一致。
