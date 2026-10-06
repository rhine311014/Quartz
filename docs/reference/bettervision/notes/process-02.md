# process-02 对位工艺扩展：折弯 / 联得 / 尺寸复核 / 在线补偿 / 定义（第 2 包）

> 范围：`VisionASM10/vsVisionAlignDef.cpp`（6128 行，UTF-8 BOM，11 次分段 Read 逐段读完）+ `VisionASM10/vsXYDVisionAlign.h`（910 行，2 次 Read 读完）。两者都在 `VisionASM.vcxproj` 中参与编译（vcxproj:340、575）。
> 行号记法：`Def:N` = vsVisionAlignDef.cpp；`H:N` = vsXYDVisionAlign.h。实现位置缩写：`X`=vsXYDVisionAlign.cpp、`E`=vsXYDVisionAlign_Ex.cpp、`L`=vsXYDVisionAlign_Liande.cpp、`C`=vsXYDVisionAlignCheck.cpp、`O`=vsBaseOnlineOffset.cpp（例：`X34097`）。
>
> **定位说明**：本分片里**没有任何 PLC 指令的执行体**。H 是 `vcXYDVisionAlign` 的类声明——全部指令的入口/回报函数签名、参数语义注释、跨指令状态成员和两个折弯枚举；Def 是数据模型的实现——标定/产品容器、大小品种索引、权限树、目录工具、共享通信令牌、点胶路径元素/路径工具及其 xml。各指令的执行步骤（拍哪些位置、搜索工具、对位库调用、精度判定、回写）在本笔记 §11 附表指向的分片：process-vsXYDVisionAlign-01…08、process-03（`_Ex` 折弯/FVAL）、process-04/05（联得）、process-06（尺寸复核）、process-01（在线补偿 + vsVisionAlignDef.h）。

## 覆盖清单

### A. vsVisionAlignDef.cpp（210 个函数定义，逐一列出；另有 4 段整段注释的旧函数）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CCalibData::CCalibData() | 7–17 | 默认构造：传统标定模式、单应 DOF=eAuto、全局二维码旋转中心计算位置=0 且禁用 |
| CCalibData::~CCalibData | 19–47 | delete 全部 CCalibrateParam / CCalibratedInfo；**不删**搜索工具 |
| CCalibData::CCalibData(const CCalibData&) | 49–87 | 参数与标定结果深拷贝；标定对象搜索工具仓库**浅拷贝指针** |
| CCalibData::CCalibData(const SysPlatformInfo&) | 91–133 | 按平台位置数 N 建 N 个标定参数、N·(1+扩展数) 个标定结果、N×1 工具槽 |
| CCalibData::operator= | 135–204 | 同拷贝构造语义（先释放自身再深拷贝；工具仓库浅拷贝） |
| CCalibData::IsValid | 206–230 | 只判两向量非空（逐项有效性检查被注释） |
| CCalibData::IsCalibrateInfoValid | 233–251 | 每个 CCalibratedInfo 非空且 IsValid() |
| CCalibData::GetCalibrateParamNum | 253–256 | 标定参数个数 |
| CCalibData::GetpCalibratedInfoNum | 257–260 | 标定结果个数 |
| CCalibData::DeleteObjectSearchTools | 303–318 | delete 全部标定对象搜索工具并置空、Inited=FALSE |
| CCalibData::ResetObjectSearchTools | 320–335 | 只置空不 delete（解除浅拷贝共享） |
| CCalibData::SetCalibMarkPatternMode / CCalibData::GetCalibMarkPatternMode | 338–345 | 关联标定模板类型访问器 |
| CCalibData::SetCalibHomographyDOF / CCalibData::GetCalibHomographyDOF | 347–354 | 单应自由度访问器 |
| CCalibData::SetWholeCalibCacuPos / CCalibData::GetWholeCalibCacuPos | 357–364 | 全局二维码标定旋转中心计算位置 |
| CCalibData::SetWholeCalibCacuPosEnable / CCalibData::GetWholeCalibCacuPosEnable | 367–374 | 同上的使能 |
| CTotalCalibData::CTotalCalibData | 378–381 | 当前标定索引=0 |
| CTotalCalibData::~CTotalCalibData | 383–400 | 删工具→删对象→清 Fa/Chd 映射与名字 |
| CTotalCalibData::GetCount | 402–405 | 标定项个数 |
| CTotalCalibData::SetItem | 407–425 | 越界 FALSE；已有则 operator=，否则 new 拷贝 |
| CTotalCalibData::SetItemGrow | 427–451 | 索引≥size 时 resize(nIndex+1)（中间补 NULL）再写 |
| CTotalCalibData::AddItem | 453–458 | push_back(new 拷贝) |
| CTotalCalibData::GetItem | 460–468 | 值返回；越界返回默认构造 |
| CTotalCalibData::GetItemPtr | 471–479 | 指针；越界 NULL |
| CTotalCalibData::RemoveItem | 481–545 | 删项、夹紧当前索引、摘除其 Fa/Chd 映射，Fa 空则删 Fa |
| CTotalCalibData::ClearItem | 547–570 | 只删该项搜索工具，不删项 |
| CTotalCalibData::Clear | 572–584 | 全删（不清 Fa/Chd 映射） |
| CTotalCalibData::CopyItem | 586–614 | from∈[0,size)、to∈[0,size] → SetItemGrow |
| CTotalCalibData::RemoveInvalidItems | 649–674 | 删 IsValid()==FALSE 的项 |
| CTotalCalibData::SetCalibIndex | 676–708 | 写 (Fa,Chd)→全局索引，允许 Fa/Chd 恰好等于 size 时追加（名字 "------"） |
| CTotalCalibData::GetCalibIndex | 710–723 | (Fa,Chd)→全局索引，越界 -1 |
| CTotalCalibData::GetCalibCountChd | 725–733 | 某 Fa 下子项数，越界 0 |
| CTotalCalibData::GetDlgCalibIndex | 735–766 | 全局索引→(Fa,Chd) 线性查找，找不到返回 false 且置 (0,0) |
| CTotalCalibData::SetCalibNameFa / CTotalCalibData::GetCalibNameFa | 768–787 | 大类名；Get 越界返回 "" |
| CTotalCalibData::SetCalibNameCh / CTotalCalibData::GetCalibNameCh | 789–808 | 小类名；只校验 Fa（对 NameFa 尺寸），Chd 不校验 |
| CTotalCalibData::UpdateCalibLastChdIndex / CTotalCalibData::GetCalibLastChdIndex | 811–827 | 每个 Fa 上次选中的 Chd；Get 在 Fa==size 时补 0 |
| CProductData::CProductData() | 829–841 | 参数 NULL、各 Inited=FALSE、点胶路径 1 套 |
| CProductData::~CProductData | 843–871 | 只 delete m_pAlignerParam（工具由容器删） |
| CProductData::CProductData(const CProductData&) | 873–923 | AlignerParam 深拷贝；五类工具仓库与 Changed 标志浅/值拷贝；点胶路径逐个 operator= |
| CProductData::CProductData(const SysPlatformInfo&) | 925–1099 | 按平台信息建 CAlignerParam 与全部工具槽（尺寸见 §2） |
| CProductData::operator= | 1233–1309 | 同拷贝构造 |
| CProductData::IsValid | 1311–1369 | 恒 TRUE（旧检查整段注释） |
| CProductData::SetObjectSearchToolChanged(bool) / CProductData::SetTarSetSearchToolChanged(bool) / CProductData::SetVirtualObjectSearchToolChanged(bool) / CProductData::SetCalibTarSetSearchToolChanged(bool) / CProductData::SetInspectSearchToolChanged(bool) / CProductData::SetCalibObjectSearchToolChanged(bool) | 1371–1435 | 把对应 Changed 二维表全部置值 |
| CProductData::SetObjectSearchToolChanged(bool,int,int) / CProductData::SetTarSetSearchToolChanged(bool,int,int) / CProductData::SetVirtualObjectSearchToolChanged(bool,int,int) / CProductData::SetCalibTarSetSearchToolChanged(bool,int,int) / CProductData::SetInspectSearchToolChanged(bool,int,int) / CProductData::SetCalibObjectSearchToolChanged(bool,int,int) | 1437–1501 | 带边界检查地置 [pos][cand] 一格 |
| CProductData::GetObjectSearchToolChanged / CProductData::GetTargetSearchToolChanged / CProductData::GetVirtualObjectSearchToolChanged / CProductData::GetCalibTargetSearchToolChanged / CProductData::GetInspectSearchToolChanged / CProductData::GetCalibObjectSearchToolChanged | 1503–1609 | 任一格为真即 TRUE |
| CProductData::IsSearchToolChanged | 1611–1619 | 六类 Changed 的或 |
| CProductData::DeleteTargetSearchTools / CProductData::DeleteObjectSearchTools / CProductData::DeleteVirtualObjectSearchTools / CProductData::DeleteCalibTargetSearchTools / CProductData::DeleteInspectSearchTools | 1621–1709 | delete 并置空、Inited=FALSE |
| CProductData::DeleteGluePathTools | 1711–1722 | 每套路径 ClearElement + 释放图像、GluePathInited=FALSE |
| CProductData::ResetTargetSearchTools / CProductData::ResetObjectSearchTools / CProductData::ResetVirtualObjectSearchTools / CProductData::ResetCalibTargetSearchTools / CProductData::ResetInspectSearchTools | 1724–1814 | 只置空不 delete |
| CTotalProductData::CTotalProductData | 1816–1819 | 当前产品索引=0 |
| CTotalProductData::~CTotalProductData | 1821–1843 | 删五类工具→删产品→清映射 |
| CTotalProductData::GetCount | 1845–1848 | 产品个数 |
| CTotalProductData::SetItem | 1850–1869 | 同标定版 |
| CTotalProductData::SetItemGrow | 1871–1895 | 同标定版 |
| CTotalProductData::AddItem | 1897–1903 | 同标定版 |
| CTotalProductData::GetItem | 1905–1913 | 同标定版 |
| CTotalProductData::GetItemPtr | 1915–1923 | 同标定版 |
| CTotalProductData::RemoveItem | 1925–1997 | 同标定版（删五类工具） |
| CTotalProductData::ClearItem | 1999–2026 | 只删五类工具 |
| CTotalProductData::Clear | 2028–2046 | 全删 |
| CTotalProductData::CopyItem | 2048–2076 | to 上界检查被注释 → 任意 to≥0 都可 |
| CTotalProductData::RemoveInvalidItems | 2109–2139 | 因 IsValid 恒真，实际不删 |
| CTotalProductData::SetProductIndex | 2141–2172 | 同 SetCalibIndex |
| CTotalProductData::GetProductIndex | 2174–2187 | 同 GetCalibIndex |
| CTotalProductData::GetProductCountChd | 2189–2197 | 同标定版 |
| CTotalProductData::GetDlgProductIndex | 2199–2230 | 同标定版 |
| CTotalProductData::SetProductNameFa / CTotalProductData::GetProductNameFa | 2232–2251 | Get 越界返回 "------"（标定版返回 ""） |
| CTotalProductData::SetProductNameCh / CTotalProductData::GetProductNameCh | 2253–2272 | 同标定版（越界返回 "------"） |
| CTotalProductData::UpdateLastChdIndex / CTotalProductData::GetLastChdIndex | 2274–2290 | 同标定版 |
| CVisionASMConfig::CVisionASMConfig | 2292–2397 | 指针置空；填权限项表（中文名/资源 ID/XML 键）；建权限树并设默认 |
| CVisionASMConfig::CheckProductDataCalibDataConsistency | 2398–2453 | 产品表与标定表 5 项一致性检查 |
| CVisionASMConfig::CreateAuthorizeTree | 2456–2500 | 以组节点为根挂 (组, 组+100) 区间的子项 |
| CVisionASMConfig::DeleteTree | 2503–2512 | 递归删子树后删根 |
| CVisionASMConfig::DeleteTreeChild | 2514–2527 | 递归删节点 |
| CVisionASMConfig::FindItem | 2529–2559 | 深度优先按 m_nIndex 查 show/enable/name |
| CVisionASMConfig::GetCheckedByItem | 2561–2564 | FindItem 包装（树按值传） |
| CVisionASMConfig::SetItemValue | 2566–2595 | 深度优先按索引写 show/enable |
| CVisionASMConfig::DefaultAuthorizeSet | 2597–2630 | 7 项默认隐藏且禁用，其余可见可用 |
| CVisionASMConfig::SaveToXML | 2632–2667 | 递归写：元素名=XML 键，内容=节点开关 |
| CVisionASMConfig::LoadFromXML | 2669–2703 | 递归读，缺元素则保持现值 |
| CGuiGraphics::CGuiGraphics | 2706–2760 | 200 个对象十字（绿,线宽2）、200 个坐标十字（紫,1）、1 条折线（品红） |
| CGuiGraphics::~CGuiGraphics | 2761–2815 | 删全部 GUI（目标版向量为空） |
| DirectoryIsExist | 2817–2828 | 属性**严格等于** FILE_ATTRIBUTE_DIRECTORY 才 TRUE |
| CreateDirectoryPro | 2830–2868 | 逐级建多级目录；**已存在返回 FALSE** |
| ClearDirectoryPro | 2870–2906 | 递归删目录内全部文件/子目录（保留自身） |
| RemoveDirectoryPro | 2908–2925 | 不存在返回 TRUE；清空后删自身 |
| RenameDirecotryPro | 2927–2960 | SHFileOperation FO_RENAME，无确认框 |
| （注释）AlignToolLogRecord / AngleOffsetCalculate / XYOffsetCalculate / AngleDiagonalCalculate | 2963–3119 | 已整段注释：旧日志、2016 对角补偿算法（死代码，见 §9） |
| GetSysInfoString | 3122–3135 | CStringArray 安全取第 n 个，越界 "" |
| GetLogDirecotryPath | 3137–3151 | `<exe 目录>\VSLog` |
| CShareCommInfoArray::CShareCommInfoArray / CShareCommInfoArray::~CShareCommInfoArray | 3154–3161 | 析构时清空 |
| CShareCommInfoArray::ClearPlatShareCommInfo | 3163–3172 | delete 全部组 |
| CShareCommInfoArray::AddPlatShareComm | 3175–3233 | 平台加入共享组，首个为源，令牌给源 |
| CShareCommInfoArray::GetShareCommType | 3237–3257 | 平台→源/副/不共享 |
| CShareCommInfoArray::GetShareCommIndex | 3260–3280 | 平台→共享接口号，-1 不共享 |
| CShareCommInfoArray::GetShareCommSrcPlatformIndex | 3283–3306 | 平台→其组的源平台号 |
| CShareCommInfoArray::GetCurCommPlatformIndex | 3309–3328 | 平台→其组当前持令牌平台 |
| CShareCommInfoArray::GetNextCommPlatformIndex | 3331–3362 | 持令牌者在组内的下一个（循环） |
| CShareCommInfoArray::SetCurCommPlatformIndex | 3365–3402 | 改持令牌者（源可冻结/解冻他人改写） |
| CShareCommInfoArray::LockCurPlatformIndex / CShareCommInfoArray::UnlockCurPlatformIndex | 3406–3459 | 进/出组临界区；不共享直接 TRUE |
| CGluePathElement::CGluePathElement() | 3470–3478 | 默认构造（m_pGuiGraphic=NULL 后即调 SetLineColor，见缺陷） |
| CGluePathElement::CGluePathElement(scGuiDisplay*,int) | 3480–3487 | 记显示窗口、按类型建 GUI |
| CGluePathElement::CGluePathElement(scGuiDisplay*,int,CGluePathElementData) | 3489–3496 | 建 GUI、写数据、刷新显示（未保存显示窗口参数） |
| CGluePathElement::CGluePathElement(const CGluePathElement&) | 3498–3545 | 拷数据/外观/偏移，新建 GUI，递归深拷起止偏移点；不挂显示 |
| CGluePathElement::operator= | 3546–3593 | 同上（无自赋值保护） |
| CGluePathElement::~CGluePathElement | 3595–3626 | 删子偏移点；从显示容器移除；删 GUI |
| CGluePathElement::DeleteGuiGraphic | 3628–3666 | 按类型强转 delete |
| CGluePathElement::CreateGuiGraphic | 3667–3716 | 新 GUID 作键；类型→十字/线段/圆弧与颜色；加入静态容器 |
| CGluePathElement::SetDisplay | 3718–3745 | 迁移到新显示窗口（递归子点） |
| CGluePathElement::UpdateGuiData | 3747–3848 | true: GUI→数据；false: 数据→GUI；递归子点刷新 |
| CGluePathElement::SetLineWidth / CGluePathElement::SetLineColor | 3851–3860 | GUI 外观 |
| CGluePathElement::CreateGUID | 3862–3870 | CoCreateGuid → 字符串 |
| CGluePathElement::SetSelected / CGluePathElement::IsSelected | 3872–3889 | 选中态 |
| CGluePathElement::GetPathType | 3891–3894 | 元素类型 |
| CGluePathElement::SetCoordOffset | 3896–3908 | 显示原点偏移（递归子点） |
| CGluePathElement::SetGluePathElementData / CGluePathElement::GetGluePathElementData | 3910–3919 | Set 后刷 GUI；**Get 先 UpdateGuiData(true) 再返回** |
| CGluePathElement::SetParentPath | 3921–3924 | 记父元素（全工程无人读） |
| CGluePathElement::AddStartOffsetPoint / CGluePathElement::AddEndOffsetPoint | 3926–3934 | 追加子偏移点 |
| CGluePathElement::GetStartOffsetPointCount / CGluePathElement::GetEndOffsetPointCount | 3936–3944 | 子点数 |
| CGluePathElement::RemoveOffsetPoint | 3946–3989 | 统一编号（起点组在前）删除一个 |
| CGluePathElement::GetOffsetPoint | 3991–4032 | 统一编号取 |
| CGluePathElement::GetStartOffsetPoint(int) / CGluePathElement::GetEndOffsetPoint(int) | 4034–4052 | 按序号取 |
| CGluePathElement::GetStartOffsetPoint(const CString&) / CGluePathElement::GetEndOffsetPoint(const CString&) | 4055–4081 | 按 m_szPathType 名字取 |
| CGluePathElement::GetTeachMarkCount | 4083–4091 | 3·(起偏数+终偏数+1) |
| CGluePathElement::GetTeachMarkElement | 4093–4107 | 第 k 个示教元素：起偏→终偏→自身 |
| CGluePathElement::GetCircularArc | 4109–4214 | 三点求圆弧（仅显示用；有参数顺序问题） |
| CGluePathTool::CGluePathTool | 4221–4230 | 新 GUID；无效；Mark 轴位 2 个空槽；相机-胶针偏移 0 |
| CGluePathTool::~CGluePathTool | 4231–4243 | 删元素与 Mark 轴位 |
| CGluePathTool::CGluePathTool(const CGluePathTool&) | 4245–4321 | 深拷元素；Mark 轴位按平台类型 12 选 1 克隆 |
| CGluePathTool::operator= | 4323–4407 | 同上 |
| CGluePathTool::GetAlignPathElementImageStartPoint / CGluePathTool::GetAlignPathElementImageEndPoint / CGluePathTool::GetAlignPathElementImageMidPoint | 4409–4422 | 桩：恒 (0,0) |
| CGluePathTool::GetAlignPathElementPlatformStartPoint / CGluePathTool::GetAlignPathElementPlatformEndPoint / CGluePathTool::GetAlignPathElementPlatformMidPoint | 4425–4439 | 桩：恒 (0,0) |
| CGluePathTool::SetAlignPathElementPlatformStartPoint / CGluePathTool::SetAlignPathElementPlatformEndPoint / CGluePathTool::SetAlignPathElementPlatformMidPoint | 4442–4454 | 桩：空函数 |
| CGluePathTool::GetGlueTeachMarkNum | 4456–4466 | Σ 元素 GetTeachMarkCount |
| CGluePathTool::GetGlueSearchMarkNum | 4468–4471 | 恒 2（两个产品 Mark） |
| CGluePathTool::SetGlueSearchMarkImagePos / CGluePathTool::GetGlueSearchMarkImagePos | 4473–4500 | Mark1/2 图像坐标 |
| CGluePathTool::GetGlueSearchMarkPlatformPos | 4502–4516 | Mark1/2 平台坐标 |
| CGluePathTool::SetGlueSearchMarkAxisPos | 4518–4589 | 按平台类型克隆存 Mark 拍照轴位，必要时扩容 |
| CGluePathTool::GetGlueSearchMarkAxisPos | 4591–4598 | 取 Mark 轴位指针 |
| CGluePathTool::GetGlueTeachPosOffset | 4600–4645 | 全局示教点 i → Mark 坐标系坐标 |
| CGluePathTool::GetGlueTeachPointAxisPos | 4647–4692 | 全局示教点 i → 点胶轴坐标 |
| CGluePathTool::GetGlueTeachPointPlatformPos | 4694–4739 | 全局示教点 i → 平台坐标 |
| CGluePathTool::GetGlueTeachPointAngle | 4741–4771 | 全局示教点 i → 旋转角（int→double） |
| CGluePathTool::ClearElement | 4773–4780 | delete 全部元素 |
| CGluePathTool::IsValid | 4782–4790 | m_bIsValid 且元素数>0 |
| CGluePathTool::GetPathElementCount / CGluePathTool::GetPathElementPtr / CGluePathTool::GetPathElementType | 4792–4815 | 元素访问；类型越界 -1 |
| CGluePathTool::CreateGUID | 4817–4825 | 同元素版 |
| CGluePathTool::SetGuiDisplay / CGluePathTool::GetGuiDisplay | 4827–4837 | 换显示窗口（先清固定 GUI 再加） |
| CGluePathTool::SetImage / CGluePathTool::GetImage | 4839–4846 | 规划用图像 |
| CGluePathTool::SetProductMarkPos | 4848–4859 | Mark1/2 平台坐标 |
| CGluePathTool::UpdateProductMarkShow | 4861–4867 | Mark 十字画在 图像中心+平台坐标，尺寸=图像/12 |
| CGluePathTool::CreatePlatformCoord | 4869–4891 | 过图像中心的水平/竖直坐标轴（边距 5px） |
| CGluePathTool::CreateMarkCoord | 4893–4917 | Mark 坐标系：X=Mark1→Mark2，Y 过中点垂直 |
| CGluePathTool::AddFixedGui / CGluePathTool::CleanFixedGui | 4919–4977 | 加/移 6 个固定 GUI（键=m_strKey+后缀） |
| CGluePathTool::SetCamToGlueOffset / CGluePathTool::GetCamToGlueOffset | 4979–4989 | 示教得到的相机→胶针偏移 |
| CGluePathTool::SaveModelToFile | 4991–5301 | 写 `<dir>\GluePathPlan.xml`（单工具旧格式，全工程无调用） |
| CGluePathTool::LoadModelFromFile | 5303–6128 | 读同上格式到临时对象再 *this= 赋值（无调用） |

### B. vsXYDVisionAlign.h（类声明；唯一函数体是内联 OMLIsOnCommShakeHands）

| 项 | 行 | 说明 |
|---|---|---|
| enum FoamInsepctionStatus | H:16–22 | Status_Unkown=0 / Status_OK=1 / Status_InspectionNG=2 / Status_NormalNG=3 |
| enum FBPFCmdStatus | H:24–30 | FBPFStatus_Unkown=0 / _OK=1 / _InspectionNG=2 / _PreAlignNG=3（数值直接下发，见 §11.4） |
| class vcXYDVisionAlign : public vcBaseVisionAlign | H:33–907 | XYD 平台对位处理类 |
| vcXYDVisionAlign::OMLIsOnCommShakeHands | H:698 | 内联：返回基类 m_bOMLCommShakeHands（握手进行中标志，X42229–42251 维护） |
| 成员声明（按 H 的分组，方法→实现位置） | H:36–902 | 见 §11 附表；数据成员见 §11.3 |

## 工作原理

### 1. 标定数据 CCalibData / CTotalCalibData（Def:7–827）

- **按平台建尺寸**（Def:91–133）：N = `platformInfo.m_nPositionNum`；扩展开（`m_bEnableMultiCalibExtension`）时 `nExPos = N + N·m_nMultiCalibExtensionMaxNum`，否则 `nExPos = N`。建 N 个 `CCalibrateParam`、nExPos 个 `CCalibratedInfo(平台类型, 相机平台类型)`、`m_vvpCalibObjectSearchToolRepo` 为 N×`CALIBOBJECTCANDIDATENUM`(=1，CBBInclude/vsAlignToolDef.h:26) 的 NULL 槽。
- **默认值**：`m_eCalibMarkPatternMode=eTraditionalCalib`、`m_eCalibHomographyDOF=eAuto`、`m_nWholeCalibCacuPos=0`、`m_bEnableWholeCalibCacuPos=FALSE`（Def:13–16、96–99）。
- **所有权**：参数与结果由 CCalibData 拥有（析构 delete）；搜索工具指针只在 `DeleteObjectSearchTools` 释放，拷贝时**共享**，`Reset*` 用于让副本“放手”而不 delete（Def:303–335）。
- **容器**：`m_vCalibData`（指针向量）+ `m_nCurCalibIndex`；`RemoveItem` 删除后把当前索引夹到 `[0, size-1]`（Def:502–503）。

### 2. 产品数据 CProductData（Def:829–1814）

按平台建（Def:925–1099），N、ExtMax 同上：

| 量 | 值 | 行 |
|---|---|---|
| CAlignerParam 初值 | 虚拟对象 Mark 关；`SetMultiCalibExtensionMaxNum(ExtMax)`；`SetGlueTeachInfoEnable(m_bPlatformGlue)` | 932–936 |
| 目标/对象/关联标定/检测 Mark 模板数 | 各 N | 969、993、1000、1019 |
| 虚拟对象 Mark 模板数 | 扩展开 N·(1+ExtMax)，否则 N | 976–983 |
| 目标工具槽 | N×5（TARGETCANDIDATENUM） | 1028–1034 |
| 对象工具槽 | N×5（OBJECTCANDIDATENUM） | 1039–1045 |
| 虚拟对象工具槽 | **N**×1（按对象模板数而非虚拟模板数） | 1049–1055 |
| 关联标定工具槽 | N×5（ALNCALIBTARGETCANDIDATENUM） | 1059–1065 |
| 检测工具槽 | N×5（INSPECTCANDIDATENUM） | 1068–1074 |
| 标定对象 Changed 表 | N×1 | 1076–1080 |
| 二维码标定 `m_vDMcodeCalib` | N | 1083 |
| 点胶路径 `m_vcAlnGluePath` | 扩展开 ExtMax+1，否则 1；每套 `SetGlueTeachInfo(空, i)` | 1085–1095 |

每类工具有一张同形的 `bool` Changed 表（模板改动标记，界面保存时据此只存改过的模板）；`IsSearchToolChanged` 为六表之或（Def:1611–1619，调用方 DlgSysKindAlignView.cpp）。

### 3. 大小品种（Fa/Chd）索引——与 PLC 品种号直接相关

- 全局产品索引 g（0 起）与 (Fa, Chd)（各 0 起）双向映射：`m_vProductIndexFaChd[Fa][Chd] = g`（标定同构：`m_vCalibIndexFaChd`，vsVisionAlignDef.h:185）。
- `SetProductIndex(Fa,Chd,g)`（Def:2141–2172）：Fa 或 Chd 恰等于当前尺寸时追加一格并以 `"------"` 作默认名；大于尺寸返回 false。
- `GetProductIndex(Fa,Chd)` 越界 -1；`GetDlgProductIndex(g)` 线性查找，失败 (0,0)+false。
- **PLC 侧编码**（调用方 X5231–5293，供复刻对照）：`FSPC P1,P2`、`FSSV P1,P2` 在 `m_bProductFaChd` 打开时 `g = GetProductIndex(P1-1, P2-1)`（P1/P2 为 **1 起**的大/小品种号），否则 `g = P1-1`。`FGSP` 回 `Fa+1, Chd+1` 或 `g+1`（X61273–61286，含一处传参错位，见缺陷）。
- **一致性检查**（Def:2398–2453），全部满足才 TRUE：① 产品数=标定数；② 当前产品索引=当前标定索引；③ Fa 个数相等；④ 每个 Fa 下 Chd 个数相等；⑤ 每个 g 在两边映射到同一 (Fa,Chd)。调用方 VisionASMDLG.cpp、vsBaseVisionAlign.cpp。

### 4. 权限树（Def:2292–2397、2456–2703）

- `m_MapAuthorizeItem`：枚举值 → (中文名, (资源 ID, XML 键))。枚举按组编码：组基 = k·100（`Group_Max_Num=100`，vsVisionAlignDef.h:2329），相机 100、通信 200、平台 300、日志 400、平台选项 500、软件选项 600、标定 700、产品 800、终止 1000。
- 建树：根“权限管理”；`for iNode=100; iNode<1000; iNode+=100` 对每组调 `CreateAuthorizeTree`，组节点 `m_bGroup=true`，子项为 `(组, 组+100)` 区间内全部表项（Def:2389–2393、2466–2491）。900 无表项 → 返回 `NULL` 构成的空节点子树；`eOtherAuthorize_Node`(=1000) 在表里但不进树。
- 默认（Def:2597–2630）：`eCommAuthorize_OtherSet / eCalibrateAuthorize_CalibList / eCommAuthorize_CommDelaySet / eOptionAuthorize_LightControl / eLogAuthorize_PathSet / eLogAuthorize_SaveByHour / eLogAuthorize_SaveVDB` 隐藏+禁用，其余可见可用。
- 持久化：在配置 xml 的 `AuthorizeManagement` 元素内（vsBaseVisionAlign.cpp:4585–4591、6723、14340–14400），每节点写成以 XML 键命名的元素，内含 `bShowControl/bEnableControl/bShowAllowSet/bEnableAllowSet/bGroup/…`（`tagPermissionEntries::SaveModelToFile`，vsVisionAlignDef.h:2197+），子节点嵌套写在父元素里。读时缺元素则保留默认。

### 5. 共享通信令牌 CShareCommInfoArray（Def:3154–3459）

用途：多个工位（平台）共用同一物理通信口时，决定谁可以读写 PLC。

- 组结构 `CShareCommInfo`：`m_nShareCommIndex`、成员列表 `m_vShareComms`（每项 平台号/接口号/类型）、`m_nCurCommPlatformIndex`（持令牌平台）、`m_bCurCommChangeEnable`（默认 TRUE）、一把临界区（vsVisionAlignDef.h:1636–1662）。
- `AddPlatShareComm(plat, idx, enable)`：enable=FALSE 直接忽略（该平台即“不共享”）；把平台追加进 idx 组（无则新建）；随后**重排类型**：组内第 0 个 = `eShareCommSrc`(1)，其余 `eShareCommTar`(2)；令牌重置为第 0 个平台；`m_nShareCommPlatformNum = 成员数`（Def:3175–3233）。调用前须先 `ClearPlatShareCommInfo`（头文件注释 vsVisionAlignDef.h:1674–1677）。
- `GetNextCommPlatformIndex(plat)`：找到**当前持令牌者**在组内的位置 j，返回 j+1 号成员，末位回绕到 0（Def:3331–3362）。
- `SetCurCommPlatformIndex(plat, cur, bChange=TRUE)`（Def:3365–3402）：两者 `GetShareCommIndex` 不同则 FALSE；加锁；若 plat 是源（组内第 0 个）则 `m_bCurCommChangeEnable = bChange`；**只有源或在可改写状态**才把令牌改为 cur；解锁返回 TRUE。
- 上层封装（vsBaseVisionAlign.cpp:49835–49925）：`IsShareCommCurPlatform` = 令牌==自己；`ShareCommNextPlatform` = 令牌传给下一个；`LockShareComm` = 多链接共享或启用 CIM 上传时进 `m_csMultiComm`，并行模式再进组锁。工作线程挂起/退出时（X5640–5735），非并行源平台先 `SetCur(自己,自己,FALSE)` 抢令牌并冻结，写 `eVsDisconneted/eVsCloseSoft` 状态，再 `SetCur(…,TRUE)` 解冻。

### 6. 点胶路径数据模型（Def:3470–4989）

- **元素类型**（vsVisionAlignDef.h:194–198）：0 点、1 起点偏移点、2 终点偏移点、3 线段、4 圆弧。GUI 颜色：点/线/弧绿 `RGB(0,255,0)`，起偏蓝，终偏红，线宽 1，十字半幅 0.3（Def:3672–3706、3809）。
- **元素数据** `CGluePathElementData`：Mark / Axis / Platform / Image 四套坐标 × 起/中/终点，`m_nAxisSpeed`（缺省 50）、`m_nRotationAngle`（**int**，缺省 0）、`m_nPathType`、`m_szPathType[MAX_PATH]`（偏移点按名字查找用）、`m_dPointOffsetDis`（偏移点距离）。坐标系含义：Mark 系 = 原点在两 Mark 中点、X 轴沿 Mark1→Mark2、Y 轴垂直（`CreateMarkCoord`，Def:4893–4917）；Axis = 点胶全局坐标、实际轴方向；Platform = 全局平台坐标（右正、下正）；Image = 像素。
- **GUI↔数据同步**（Def:3747–3848）。`UpdateGuiData(true)`（GUI→数据）：点类：平台起点 = 十字中心 − 显示偏移，平台中/终点 = 起点，Mark 中/终点 = Mark 起点；线段：平台起/终取自线段，中点 = (起+终)/2，Mark 中点 = (Mark 起+Mark 终)/2；圆弧：平台三点取自圆弧，Mark 三点不改。`false`（数据→GUI）反向。之后递归刷新全部子偏移点。**`GetGluePathElementData()` 每次都先做 GUI→数据**（Def:3915–3919），所以“读数据”有副作用。
- **示教点编号**（复刻必须一致）：每个顶层元素贡献 `3·(S+E+1)` 个示教点（S/E = 起/终偏移点数，Def:4083–4091）；元素内第 k 个“示教元素”按 起偏 0…S−1 → 终偏 0…E−1 → 元素自身 排列（Def:4093–4107）；每个示教元素占 3 个点：0 起、1 中、2 终。全局点号 i 的解码（Def:4600–4621）：顺序累加各元素点数，找到第一个使累加和 > i 的元素，`local = i − 前缀和`，`elem = local / 3`，`pt = local % 3`。同一解码供四个查询：Mark 坐标（示教偏移）、Axis 坐标（绝对轴位）、Platform 坐标、角度；查不到返回 (0,0) 或 0.0。界面同步使用同样布局（DlgGluePathPlan.cpp:2395–2490）。
- **送入对位库**：`vcBaseVisionAlign::SetAlignParamGlueTeachInfo`（vsBaseVisionAlign.cpp:53459–53520）对每套扩展路径：示教点数、基准 Mark 数(=2)、两 Mark 的图像/平台坐标、相机→胶针偏移、Mark 轴位、逐点 `TeachPosOffset`=Mark 系坐标、`PlatformRelCoordPos`=平台坐标、`PlatformAbsCoordPos`=Axis 坐标、`PosAngle`=角度、`Validate(IsValid())`，写入 `CAlignerParam::SetGlueTeachInfo(…, ex)`。FGLU 的路径计算与下发在 X69972（process-vsXYDVisionAlign-08 §10）。
- **Mark 轴位克隆**（Def:4276–4319、4544–4586）：按 `GetPlatformType()` 在 12 种轴位类（XYD、XYPD、X1X2Y、XY1Y2、XY、X、YX1X2PD、YDPX1X2、DXY、XDPY、XDPY1、X1X2Y1Y2）中选择拷贝构造；未知类型留 NULL。
- **三点圆弧**（Def:4109–4214，仅 GUI）：两条弦的中垂线交点为圆心（`sfInterSectLineLine`；平行时退化为 (起+第三参)/2）；半径 = |起点−圆心|；`span = θ起 − θ第二参`（`Norm()` 到 [0,2π)），为 0 时取 2π；再按第三参角度是否落在区间内翻转符号；`SetCenterRadiusStartPhiSpanPhi(圆心,r,θ起,span)`。注意形参顺序是 (起, 终, 中)，而唯一调用处按 (起, 中, 终) 传参（Def:3824），见缺陷。

### 7. GluePathPlan.xml：本文件的“死版本”与生产版本

- `CGluePathTool::SaveModelToFile(dir)`（Def:4991–5301）：去掉尾 `\`，目录不存在则 `CreateDirectory`（单级），写 `dir\GluePathPlan.xml`，根 `Config`：`Valid`(%d)、`ImageSizeType`(%d)、`CamToGlueOffsetX/Y`(%.3f)、`MarkPlatformPos1/2{X,Y}`、`MarkImagePos1/2{X,Y}`(%.3f)、`MarkAxisPos{i+1}{X,Y,D}`（**一律按 XYD 强转**，%.3f）、`ElementCount`、`GluePath{ GluePathElement{i}{PathType, PathTypeName, Mark/Axis/Platform/Image × Start/Mid/End × X/Y, AxisSpeed, RotationAngle, OffsetDis, StartOffsetPointCount, StartOffsetPoint{j}{同字段}, EndOffsetPointCount, EndOffsetPoint{j}{同字段}} }`。Save 无论成败都返回 true（Def:5292–5300）。
- `LoadModelFromFile`（Def:5303–6128）：读进临时对象，缺字段取 0/false；元素用 `new CGluePathElement(NULL, PathType)` 建，偏移点 `SetParentPath` 后挂到主元素；最后 `*this = 临时对象`。缺 `Config` 或 `GluePath` 返回 false。
- **这两个函数全工程无调用**。生产读写在 `vcXYDVisionAlign::Save/LoadGluePathPlanInfo`（X69317/X69124）及 `Save/LoadCGluePathToolParam`、`Save/LoadCGlueElementData`：字段名与上面相同，但外层是 `GluePathToolCount` + `GluePathTool{i}`（每套扩展一个），且**没有** `GluePath` 包裹层，`GluePathElement{j}` 直接挂在 `GluePathTool{i}` 下。复刻按生产格式。

### 8. 目录 / 日志工具（Def:2817–3151）

- `CreateDirectoryPro`：路径已是目录 → **返回 FALSE**；否则从左到右逐个 `\` 截前缀，不存在就 `CreateDirectory`，最后建全路径。
- `ClearDirectoryPro`：递归删除目录内容（子目录先清再 `RemoveDirectory`），任一失败立即 FALSE。`RemoveDirectoryPro`：不存在返回 TRUE。
- `RenameDirecotryPro`：源不存在返回 FALSE（与注释“返回 TRUE”相反），`SHFileOperation(FO_RENAME, FOF_NOCONFIRMATION)`。
- `GetLogDirecotryPath` = `<exe 所在目录>\VSLog`（调用方 LogFileSave.cpp）。

### 9. 已注释的 2016“对角补偿”算法（Def:3022–3119，死代码，仅供理解）

对象尺寸 L1×W1、目标尺寸 L2×W2，nPosMode 0/1 表示两条对角线方向：对象/目标各取以中心为原点的对角线 `(∓L/2, −W/2)→(±L/2, W/2)`，角度补偿 = 两对角线夹角（`SignedNormMod180`）；XY 补偿 `dx = ((L2−L1−F1) − F1)/2`、`dy = ((W2−W1−F2) − F2)/2`（F1/F2 为左/上边距）。现已不参与编译。

### 10. CGuiGraphics（Def:2706–2815）

二维码标定显示用（DmCodeCalibrate.cpp、DlgCalibTargetDmCodeParam.cpp）：`DMCODECORNERSNUM=200`（vsVisionAlignDef.h:2533）个对象十字（绿、线宽 2）、200 个坐标十字（`RGB(128,0,255)`、线宽 1）、1 条折线（`RGB(255,0,255)`），显示开关数组初值 FALSE；目标侧同类对象已注释。

### 11. vcXYDVisionAlign 接口：指令 → 函数 → 执行体位置

#### 11.1 主要 PLC 指令附表

| 指令 | 入口（H 行 → 实现） | 回报（实现） | 执行体所在分片 |
|---|---|---|---|
| 分发 | WorkThread H:63→X1100；联得 WorkThread_LianDe H:765→L25；ReceiveCommPlcReg H:85→X6805 | — | vsXYDVisionAlign-01 / process-04 |
| FCLB | OnlineCalibrateFCLB H:151→X7721；单相机 X7994；全局二维码 X8820；多位置同标 X6985；求精 ExcutePlatformCalibrateRefine X9608 | ReportCalibResult X9970 | -01 / -02 |
| FCBS | OnlineCalibrateFCBS H:161→X10038；单相机 X10180；全局二维码 X10960 | ReportCalibResultFCBS X11786 | -02 |
| FCPR / FCBP / FCAR | X11854 / X12555 / X12867 | X12492 / X12806 / X13255 | -02 |
| FDRP / FDRS | X67113 / X33 | X44413 / X44475 | -08 / -01 |
| FTGT | OnlineAlnTargetSearchExFTGT H:200→X14052；串行 X14347 | ReportTargetSearchResultFTGT X14996（带轴位版 X15220） | -02 |
| FTGC / FGTC / FTGG / FCNO | X15960 / X17307 / X17815 / X17986 | X16988 / X17731 / X17903 / X19959 | -02 / -03 |
| FOBJ | OnlineAlnObjectSearchExFOBJ H:272→X20024；串行 X20240；单相机 X20936 | ReportObjectSearchResult X20871（带轴位版 X43497） | -03 |
| FOBC / FTOC / FOBG / FGAP / FCNT | X21496 / X23827 / X25961 / X26153 / X26891 | X22448 / X25792 / X26067 / X26804 / X29569 | -03 |
| FACO | OnlineAlignFACO H:313→X67937（外壳）→ OnlineAlignExFACO X34097 | ReportAlignResultFACO X44981；精度判定打包 ReportAlignResultFACOOver X44874；拾取修正 X45248 | -08 / -04 / -05 |
| FALG | OnlineAlignExFALG H:338→X55122 | ReportAlignResultFALG X45992 | -06 / -05 |
| FAAL | OnlineAlignExFAAL H:369→X57424；_Base X56214；_BendAlign X56271（新流程转 _BendAlign_Ex E2375，X56261） | ReportAlignResultFAAL X45590 | -07 / -06 / process-03 |
| FVAL（折弯虚拟对象 Mark） | OnlineAlignExFVAL H:375→E3516；取平台位 E3409 | ReportAlignResultFVAL E4682 | process-03 |
| FBPF（折弯 Foam 检测 + 预对位） | OnlineAlignExFBPF_Ex H:343→E21；预对位 E476；Foam 检测 E1129 / E1571 | ReportAlignResultFBPF E2198 | process-03 |
| FAAC / FXYA / FMCO | X5750 / X58887 / X67296 | X45869 / X45709 / X67802 | -01 / -07 / -08 |
| FALP | OnlineAlignExFALP H:416→X50897；PickEx X50876；多组 X55651 | ReportAlignResultFALP X46314；按数量 X46241；多组 X46114 | -06 / -05 |
| FWEL / FSOL | X52854 / X51595 | X43993 / X44067 | -06 / -05 |
| FGLU / FGTH（点胶） | X69972 / X70889 | X71089 / X71223 | -08 |
| FCHB / FCHC / FINS | X65222 / X66196 / X50089 | X43817 / X44353 / X44533 | -07 / -06 / -05 |
| FRST / FCHK | SendResetResult X62097 / SendCommResultFCHK X62122 | X44704 / X44761 | -07 / -05 |
| 品种与参数类 FSPC/FGSP/FSSV/FGAL/FALL/FGAC/FALC/FGOF/FOFS/FGPO/FVAS/FPEP/FPCP/FPRN/FCCI/FVPC | X60890 起（H:523–586） | X62375 起 | -07 / -05 |
| FQRC/FQRI/FSPE/FWLD/FWDR/FGOW/FGTW/FAFO/FGTP/FCPI | H:469–517，见下方完整表 | — | -05 / -06 / -07 / -04 |
| 尺寸复核 | CheckTargetDistance C14、CheckObjectDistance C2338、CheckTargetAngle C4631、CheckObjectAngle C5478、*_TwoPosition C6313/C6504、CheckDistanceAndAngle C6702（nType 0 目标+对象/1 目标/2 对象） | — | process-06 |
| 在线补偿 | SetBaseOffset O69、CalculateOffsetOnline O113、CommunicateGetAlignOffsetOnline O224、ClearPlcOffsetTrigger O294、ExecuteOffset5v5 O320、CalcVisionOffsetAngle O395、CalcVisionOffsetX/Y O443/O493、CalcAngleWithSide O541、CalcRotationOffsetXY O624、CalcOffsetX/Y O640/O727、CalcVisionCircleOffsetX/Y O797/O830、CalcCircleRotationOffsetXY O865、CalcOffsetCircle O902、VisionAlignLogRecord_OnlineOffset O25、OnlineOffsetRecordCsv O974 | — | process-01 |

**完整声明→实现表**（H 中其余声明，按头文件顺序）：~vcXYDVisionAlign X881、vcXYDVisionAlign X871、DestroyWorkThread X886、SetSystemOptionConfig X30230、SetProductCameraShutter X30250、InitAlignTool X30560/X30585、CreateWorkThread X30782、CimDataSendProcess L11372、ManualSearchThread X62986、ManualSearchThreadFunc X62997、ManualTargetSearchEx X63025、ManualObjectSearchEx X63444、SuspendWorkThread X30983、ResumeWorkThread X31010、ReceiveCommRepeat X6927、CommunicateSendReadRegStr X41945、CommunicateSendWriteRegStr X41976、ClearPlcPlatformTrigger X42147、SetVisionPlatformTrigger X42173、CommunicateWriteReg X42040、CheckSysParamIsSafe X71283、CheckProductIsSafe X71333、CheckAllCameraIsGrabing X71362、CheckCameraIsGrabing X71373、CheckObjectSearchToolValid X71396、CheckTargetSearchToolValid X71409、CheckInspectSearchToolValid X71422、CheckCalibrateSearchToolValid X71434、CommParamGetPlatformAxisAbsPos X38886、CommuciateGetPlatformAxisAbsPos X39130、CommParamGetPlatformAxisAbsPosBackup X39399、CommuciateGetPlatformAxisAbsPosBackup X39715、CommuciateDrivePlatformAxisMove X39959、CommuciateGetCamPlatformAxisAbsPos X40292、CommuciateGetCamPlatformAxisAbsPosAll X40567、OnSingleCameraBenchMarkRgister（**只声明无实现**）、OnlineCalibrate_CheckByAxisMove X13312、ExecuteCalibrate_ObjectBench X13762、ExecuteCalibrate_CopyInfo_SingleCamera X13877、ExecuteCalibrate_CopyInfo_VirtualMode X13920、SaveImageSearchMarkPos L10363、OnSerialCameraAlignerTargetSearchCandidateExFTGC X16275、ReportTargetSearchResult X16988、OnSingleCameraAlignerSearchExFGTC X17341、ReportSearchResultFGTC X17731、OnlineGetTargetImagePosFTGG X17815、ReportGetTargetImagePosFTGG X17903、OnSingleCameraAlignerTargetSearchExFCNO X18055、OnSerialCameraAlignerTargetSearchExFCNO X18582/X19272、ReportTargetSearchResultFTGCALGOrACO X17206、SingleCameraAlignerObjectSearchExFOBJ X20936、OnlineAlnObjectSearchCandidateExFOBC X21496、OnSerialCameraAlignerObjectSearchCandidateExFOBC X21729、ReportObjectSearchResultFOBC X22448、OnlineAlnSearchCandidateExFTOC X23827、OnlineAlnObjectSearchCandidateExFTOC X23955、OnlineAlnTargetSearchCandidateExFTOC X24683、OnlineAlnObjectTargetSearchCandidateExFTOC X15324、OnSerialCameraAlignerObjectSearchCandidateExFTOC X25041、ReportObjectSearchResultFTOC X25792、OnlineGetObjectImagePosFOBG X25961、ReportGetObjectImagePosFOBG X26067、OnSingleCameraAlignerSearchExFGAP X26191、ReportSearchResultFGAP X26804、OnSingleCameraAlignerObjectSearchExFCNT X26967、OnSerialCameraAlignerObjectSearchExFCNT X27702/X28660、ReportObjectSearchResultFCNT X29569、ReportObjectSearchResultFOBCALGOrACO X25858、ReportAlignPickReviseResultFACO X45248、OnlineAlignExFBPF_PreAlign E476、OnlineAlignExFBPF_FoamInspection E1129、OnlineAlignExFBPF_FoamInspection_Ex E1571、CheckAllInfoValidBeforeFlow E2310、OnlineObjectPlatformWRInDifferentWS E4797（bRead true 读/false 写）、OnlineSetAllCamAxisPosInPorcess E4947（nMode 0 基准/1 实时）、OnlineAlignVirtualMarkAndOnlineMarkPos E5392、OnlineAlignVirtualMarkAndOnlineMarkPos_Send E5411、OnlineAlignVirtualMarkAndOnlineMarkPos_Read E5498、SaveAlignResult E5189、OnlineAlignPickExFALP X50876、OnlineMulAlignPickExFALP X55651、ReportAlignResultNumberFALP X46241、ReportMulAlignPosResultFALP X46114、OnSingleCameraACFInspectCandidateExFCHB X65360、OnSerialCameraACFInspectCandidateExFCHB X216/X65589/X65861、OnSingleCameraACFInspectCandidateExFCHC X66246、OnSerialCameraACFInspectCandidateExFCHC X66449/X66726、OnSingleCameraProductInspectExFINS X50175、OnlineSaveQRCode X46415、CommunicateGetAlignProcessProductID X68574、CommunicateGetAlignProcessProductDoubleID X68637、SaveCSVToDisk X60838、ReportSaveQRCodeFQRC X60790、OnlineInspectQRCode X47096、ReportInspectQRCodeFQRI X46999、OnlineSetProductExposureFSPE X50512、OnSerialCameraSetProductExposureExFSPE X50604、ReportSetProductExposureFSPE X43882、OnlineGetSearchWorldPosFWLD X63957、ReportGetSearchWorldPosFWLD X63878、OnlineGetSearchWorldRadiusFWDR X64182、ReportGetSearchWorldRadiusFWDR X64090、OnlineAlnSearchExFGOW X64470、OnSingleCameraAlignerSearchExFGOW X64505、ReportGetObjectWorldPosFGOW X64379、OnlineAlnSearchExFGTW X32625、OnSerialCameraAlignerSearchExFGTW X32678、ReportGetTargetPlatformPosFGTW X31236、OnlineCalTargetFixOffsetFAFO X48483、ReportCalTargetFixOffsetFAFO X31035/X44817、OnlineAlnSearchExFGTP X35144、OnSerialCameraAlignerSearchExFGTP X35195、ReportGetTargetImagePosFGTP X31124、OnlineSetPCBPrecisionFCPI X50760、ReportPCBPrecisionFCPI X44194、OnlineSetProductIndex X60890、ReportSetProductIndexFSPC X62375、OnlineGetProductIndex X61215、ReportGetProductIndexFGSP X62489、OnlineSaveProductIndex X61096、ReportSaveProductIndexFSSV X62432、OnlineGetAlignPrecisionFGAL X61296、ReportGetAlignPrecisionFGAL X62546、OnlineSetAlignPrecisionFALL X61371、ReportSetAlignPrecisionFALL X62617、OnlineGetAlignTimeFGAC X61511、ReportGetAlignTimeFGAC X62675、OnlineSetAlignTimeFALC X61585、ReportSetAlignTimeFALC X62732、OnlineGetAlignOffsetFGOF X61681、ReportGetAlignOffsetFGOF X62789、OnlineSetAlignOffsetFOFS X61864、ReportSetAlignOffsetFOFS X62859、OnlineGetPlatformOffsetFGPO X62077、ReportGetPlatformOffsetFGPO X62916、OnlineSetProductVirtualAln X67004、ReportSetProductVirtualAlnFVAS X44593、OnlineProductEmptyFPEP X42393、ReportProductEmptyFPEP X42560、OnlineProductCopyFPCP X42618、ReportProductCopyFPCP X42906、OnlineProductRenameFPRN X42967、ReportProductRenameFPRN X43132、ReceiveProductNamePlcReg X43340、OnlineCopyCalibrateInfo X62191、ReportCopyCalibrateInfoFCCI X62253、OnlineSetPositionVirtualIndex X30035、ReportSetPositionVirtualFVPC X62314、CommuciateGetProductSize X41666、TargetSearchForTarFixOffset X47546、ObjectSearchForTarFixOffset X47936、CaculateTarFixOffset X48323、GetDmCodeImageBoardPos X48658（nType 0 目标/1 对象）、CommuciateGetTargetImagePos X41340、CommuciateGetTargetPlatformPos X41548、CommuciateGetBoardPosForTarFixOffset X41173、CommuciateSendDmCodeBoardAbsPos X40997、CommuciateGetDmCodeBoardAbsPos X40815、ExecuteBenchMarkPick X38190（nIndex 0 初始/1 90°/2 180°/3 270°）、SaveBenchMarkPick X38290、SearchPlatfromAxisIsSamePick X38279、GetCalibAlignerBenchPickPlatformAxisPos X38041、GetCalibAlignerTargetPlatformAxisPos X37877、SerialCameraCalibAlignerTargetSearch X35856、SerialCameraCalibAlignerTargetSearchEx X35999、SerialCameraCalibAlignerTargetSearchExDmCode X37147、SingleCameraCalibAlignerTargetSearchExFTGT X31657、SingleCameraCalibAlignerTargetSearchExDmCode X36754、SingleCameraCalibBoardSearch X37419、SingleCameraCalibDmCodeSearch X36356、GetCalibMarkImagPos X37872、GetObjectMarkImagePos X31355、GetTargetMarkImagePos X31368、GetVirtualObjectMarkImagePos X31373、SetAndSaveVirtualMarkOffset X38667、SingleCameraAlignerVirtualObjectSearchExFVOJ X38360、SetDefaultTargetSearchMarkPos X31379、SetDefaultObjectSearchMarkPos X31602、SetDefaultVirtualObjectSearchMarkPos X31629、SetDefaultCrossBenchTargetSearchMarkPos X31437、UpdateTargetPosAfterRoate X63768、AddLastTargetOffsetForAln X63831、IsObjectMarksZeroAngle X31527、IsTargetMarksZeroAngle X31564、SetPlcManualSearch X42199、SendCommConnectStatus X62154、CommShakeHands X42227、CommunicateSendShakeHandsStr X42325、OnlineAlignExFACOAfterSearch X33433、ExecuteAlignAfterFOBCAndFTGC X43603（nObject 1 对象/2 目标）、ExecuteAlignAfterFOBJAndFTGT X43699、SingleCameraGlueTargetSearchExFTGT X68761、GetCurProductTeachInfo X69056、GetAlignToolTeachInfo X69067、ExecGlueAlign X69078、SaveGlueTeachInfo X69935、GetGluePathPlanInfoFileName X69084、LoadGluePathPlanInfo X69124、SaveGluePathPlanInfo X69317、LoadCGluePathToolParam X69467、SaveCGluePathToolParam X69645、LoadCGlueElementData X69724、SaveCGlueElementData X69900、OnlineGetCurGluePathParamData X70742、UpdateGluePathData X70785、JugeGlueMoveAxisIsWarning X70433、JugeGlueMoveAxisOrderIsOk X70568、IsSpecificCmd X1076。
联得（H:765–877，全部在 L）：SetVisionPlatformTrigger_LianDe L3338、CommParamGetPlatformAxisAbsPos_LianDe L3366、CommuciateGetPlatformAxisAbsPos_LianDe L3379、CommuciateDrivePlatformAxisMove_LianDe L3589、OnlineCalibrateFCLB_LianDe L5801、OnlineSingleCameraCalibrateFCLB_LianDe L6062、ReportCalibResult_LianDe L7282、OnlineAlnObjectSearchCandidateExFOBC_LianDe L968、OnSerialCameraAlignerObjectSearchCandidateExFOBC_LianDe L1078、ReportObjectSearchResultFOBC_LianDe L1885、ReportObjectSearchResultFALP_LianDe L7711、OnlineAlnTargetSearchCandidateExFTGC_LianDe L2315、OnSerialCameraAlignerTargetSearchCandidateExFTGC_LianDe L2495、ReportTargetSearchResult_LianDe L3294、GetSearchMarkPos L776、ResetSymbol L821、ResetMarkImgStatus L865、SingleCameraAlignerObjectSearchExFOBJ_LianDe L1945、OnlineAlignFACO_LianDe L3931、OnlineAlignExFACO_LianDe L3952、OnlineAlignMulExFACO_LianDe L5043、ReportAlignResultFACO_LianDe L5641、ReportAlignResultFACOOver_LianDe L5715、ReportAlignResultAfterGrabOver_LianDe L10284、OnlineAlignExFALP_LianDe L7346、OnlineSearchAndAlignMultiFALP_LianDe L7814、OnlineRepoAlignMultiFALP_LianDe L8525、ReportAlignResultFALP_LianDe L7752、ReportAlignResultMultiFALP_LianDe L8603、OnlineEmptyTrayAndDisInspect_LianDe L8668、SendResetResult_LianDe L8929、ReportResetResult_LianDe L8970、OnlineSetProductIndex_LianDe L8750、ReportSetProductIndexFSPC_LianDe L8875、GetCalibAlignerBenchPickPlatformAxisPos_LianDe L2213、SendCommConnectStatus_LianDe L9025、OnlineAlignExFACOAfterSearch_LianDe L9701、ExecuteAlignAfterFOBCAndFTGC_LianDe L9064、OnlinePLCTriggerAxisPosRead L10625（FPRD）、OnlineInspectCandidateExFCHB_LianDe L10753、OnSerialCameraInspectCandidateExFCHB_LianDe L10804、ReportInspectResultFCHB_LianDe L11080、OnlineCopyCalibrateInfo_LianDe L11176、ReportCopyCalibrateInfoFCCI_LianDe L11241、SetPlcManualSearch_LianDe L11281、ExcuteManualSearch_LianDe L11310。
已注释掉的声明（无效）：旧在线补偿一组 H:214–235、FAHL/FABO/FAAO H:397–408、GetAlnObjectSearchResults/ResultNumber_ForLianDeFalp H:866–868、各 Check*/OnFailed* H:99–116、FBIS H:465–466。

#### 11.2 签名里写死的参数语义与缺省值（复刻要逐个照抄）

- `nBenchOffsetIndex` 缺省：FACO/FALG/FACO_LianDe 为 **0**（H:313–314、338、811–812）；FAAL 四个版本、FVAL、FAAC、FACOAfterSearch 为 **−1**（H:368–371、375、389、708）。`nExProductIndex`、`nTarFixOffsetIndex` 缺省均 0。
- `ReportAlignResultFACO`（H:321–332 文档注释）：`platOffset` = 本次相对偏差，`pPlatformXYDAxisPos` = 本次要移动到的**绝对**位置，`platBenchOffset` = 基准相对偏差，`pBenchPlatformXYDAxisPos` = 基准绝对位置，`nSendResult` 缺省 0。`ReportAlignResultFACOOver` 多一个 `bOverPrecision` 与 `CPlatformUVWAxisPos* pUVW`（H:318–319，2025-03 精度判定打包）。
- `OnlineAlignExFBPF_PreAlign`（H:345–356）：`bGrab` 是否重新采图，`nStartIndex` 起始模板号，`nExProudctIndex` 扩展产品号，`nOffsetIndex` 补偿号，`bAlignBench`（出参）是否“多次对位中的居中对位”，`platOffset` 居中对位偏差，`BenchPlatformXYDAxisPos` 要移动到的绝对位置，`TargetOffsetPlatformXYDAxisPos` 目标补偿移动量。
- `OnlineAlignExFBPF_Ex(nCommIndex, nStartIndex, nExProudctIndex=0, nExecuteMode=3, nOffsetIndex=0)`（H:343）：执行模式 1=只预对位、2=只 Foam 检测、3=先检测再预对位（E32–40、191、248）。
- FCBP 的 nType：0 搜索 / 1 取基准轴位 / 2 关联计算（H:183）；FCAR：参数 1 = 0 全部/1 目标/2 对象，参数 2 = 0 基准/1 实时（H:193）；`OnSingleCameraBenchMarkRgister` 的 nMarkType 0 目标/1 对象（H:157）。

#### 11.3 跨指令状态成员（H 中声明）

| 成员 | 行 | 初值 | 作用与读写点 |
|---|---|---|---|
| m_CurPlatformAxisPos | H:83 | 默认构造 | 当前平台 XYD 轴位缓存（X 107 处、E 46 处使用） |
| m_bCurrentReadId | H:36 | false（X878） | FTOC 同时拍对象+目标时置 true（X23899）、单拍对象置 false（X23937）；为真才读产品 ID（X25137） |
| m_nCurCalibrateIndex | H:167 | 0（X873） | 标定进行到第几个位置（如九宫格+旋转共 12 位）；工作线程复位为 0（X5629）；联得标定大量读写 |
| m_BenchPickPlatformAxisPos | H:636 | 默认 | 基准拾取时读到的轴位（X38153 写，X38254 交给 ExecuteBenchMarkPick） |
| m_bClearObjectGui | H:801 | **未初始化** | 对象目标分离时精度达到后置 TRUE，下次贴合目标拍照时清对象 GUI（L4828/4930/10235） |
| m_bContinueAlign | H:803 | **未初始化** | 联得“拍照并对位”：精度未达且其他 OK 才 TRUE（L10233），在 L9552 判断、L9703 清 |
| m_bPickSearchFinished / m_bEmptyTraySnapFinished | H:828–829 | FALSE（X874/876） | 联得双头拾取：搜索完成后缓存结果并置 TRUE（L8516），回报指令检查后发缓存结果再清（L8568–8597）；空盘检测拍照完成标志（L8682/8702） |
| m_vDoublePickXYDAAxisPos / m_nDoublePickStatus / m_bDoublePickExchangeTray | H:847–849 | **后两者未初始化** | 双头拾取结果缓存；换盘判定 `(剩余数≤2 且 状态==3) 或 剩余数≤1`（L8508–8510） |
| m_BasePickPlatformAxisPos_EX | H:845 | **未初始化的裸指针** | 指向基准拾取信息里的取料基准轴位（L7595），回报值 = 结果 − 基准（L7599–7601、7632–7633） |
| m_CurOnlineOffsetInfo | H:900 | — | 在线补偿当前信息（O 中 81 处） |

#### 11.4 折弯 FBPF 枚举与 PLC 结果码

`ReportAlignResultFBPF` 把 `FBPFCmdStatus` 的整数值交给 `PackRePlcAlignResultInfoFBPF`（E2261），后者映射成 PLC 结果字（CommProtocolXYDFast.cpp:50458–50473、50496–50511）：**OK(1)→0、Unkown(0)→−1、InspectionNG(2)→−1、PreAlignNG(3)→−2**。写法：`m_bReadWriteAxisPosWithCmd` 为真时从 `RREG_VISION_CMD_TRIGGER` 起写 3 字 [触发值, 指令值, 结果]，否则从 `RREG_VISION_CMD_DATA` 起写 2 字 [指令值, 结果]，后者之后再单独置视觉触发（E2274–2281）。居中对位开启时先写居中偏差/绝对位（E2226–2241）；对位成功且“目标多次对位补偿 + 发送到 PLC”都开时，再用备用绝对位通道写目标补偿量（E2244–2258）。`FoamInsepctionStatus` 是 Foam 检测子流程的返回（E1571），不直接下发。

#### 11.5 IsSpecificCmd：指令前后光源全开/全关（X1076–1098）

列表：FCLB、FSPC、FCBP、FTGT、FTGC、FTOC、FOBJ、FOBC、FGAP。工作线程在执行这些指令**前**把本工位全部多通道光源亮度设 255（X1411），**后**设 0（X5568），并记耗时日志。

## 接口与调用关系

- **Def 调用**：`CAlignerParam` 的 Set*MarkPatternNum / SetVirtualObjectMarkEnable / SetMultiCalibExtensionMaxNum / SetGlueTeachInfoEnable / SetGlueTeachInfo（vsAlignTool10）；`CCalibrateParam`、`CCalibratedInfo(平台类型, 相机平台类型)`；12 种 `CPlatform*AxisPos` 拷贝构造；GUI 库 `scGuiCross/scGuiLineSeg/scGuiCircularArc/scGuiLine/scGuiPolyline/scGuiCoordCross/scGuiStaticContainer`；几何 `scLine/scCircularArc/sfInterSectLineLine`；`vcXMLConfigurator`；Win32 `GetFileAttributes/CreateDirectory/RemoveDirectory/DeleteFile/SHFileOperation/CoCreateGuid/GetModuleFileName`。
- **调用 Def 的地方**：产品/标定容器——vsBaseVisionAlign.cpp（加载、产品切换、复制 40730–40930、Fa/Chd 持久化 18944/19253/19322–19351）、vsXYDVisionAlign.cpp（FSPC/FSSV/FPEP/FPCP 42442–43011、FGSP 61273）、各 DlgSysKind*/Dlg*Setting 界面；`CheckProductDataCalibDataConsistency`——VisionASMDLG.cpp、vsBaseVisionAlign.cpp；权限树——vsBaseVisionAlign.cpp:4589/6723/14344/14400、DlgAuthorizeSet.cpp（DefaultAuthorizeSet）、约 30 个对话框（GetCheckedByItem）；共享通信——vsBaseVisionAlign.cpp:49835–49925、VisionASMDLG.cpp:4308、X5662–5727、L690–754；目录工具——vsBaseVisionAlign.cpp、vsXYDVisionAlign.cpp、VisionASM.cpp、DlgSysKind* 系列；`GetSysInfoString`——约 30 个对话框；`GetLogDirecotryPath`——LogFileSave.cpp；点胶——DlgGluePathPlan.cpp（编辑 GUI）、vsBaseVisionAlign.cpp:53459（转示教信息）、X69124–70886（生产读写与 FGLU）。
- **H 被谁用**：VisionASMDLG 等创建 `vcXYDVisionAlign` 实例；全部实现分布在 X/E/L/C/O 五个文件（§11.1）。

## 复刻要点

1. **品种号**：PLC 品种号 1 起；大小品种模式下 g = map[P1−1][P2−1]，否则 g = P1−1；回报 Fa+1/Chd+1 或 g+1。新建大/小品种默认名 `"------"`；产品名越界返回 `"------"`，标定名越界返回 `""`。产品表与标定表必须保持 §3 的五项一致，否则视为配置损坏。
2. **按平台的槽位尺寸**（§2 表）与候选数常量（目标/对象/关联/检测 5，虚拟对象/标定对象 1）原样复刻，否则模板编号（PLC 参数里的 pattern index）会错位。
3. **点胶示教点编号**：每元素 3·(S+E+1) 点，元素内顺序 起偏→终偏→自身，每个 起/中/终；点、偏移点的中/终点等于起点；线段中点取平均。角度是**整数度**（`m_nRotationAngle` 为 int，XML 用 `_ttoi` 读），基准 Mark 恒 2 个。
4. **GluePathPlan.xml 按生产格式**（`GluePathToolCount` + `GluePathTool{i}`，元素字段名见 §7），工具级浮点用 `%.3f`。
5. **共享通信令牌**：组内首个加入者为源并持初始令牌；令牌按加入顺序轮转；源可冻结他人改写；软件挂起/退出时源抢令牌写状态。
6. **FBPF 结果码映射**与写寄存器字数（§11.4）、**光源全开/全关**的 9 条指令（§11.5）、`nBenchOffsetIndex` 的 0/−1 缺省差异（§11.2）。
7. `CreateDirectoryPro` 对已存在目录返回 FALSE，`DirectoryIsExist` 用严格相等——复刻时不要沿用这两个语义去判错，改用 `QDir::exists/mkpath`。

## 疑点与缺陷

1. **FGSP 传参错位**（X61281，签名见 H:528）：大小品种模式调用 `ReportGetProductIndexFGSP(TRUE, Fa+1, Chd+1)` 少了 nCommIndex——实际 nCommIndex=1、bResult=Fa+1、产品号=Chd+1、辅助号取缺省 1。PLC 在该模式下读到的是“小品种号 + 恒 1”，且固定走通信口 1。复刻兼容时需按真实现象决定是否照抄（建议抓真机报文确认）。
2. **RemoveItem 漏删小类名行**（Def:530–537、1982–1989）：整个大类被删时删了 `m_vxxxIndexFaChd[it]`、`NameFa[it]`、`LastChdIndex[it]`，但没删 `NameCh[it]`，之后的大类与小类名错位；且被删全局索引之后的 g 未整体减 1（由调用方另行处理）。
3. `SetCalibNameCh/GetCalibNameCh`、`SetProductNameCh/GetProductNameCh` 不检查 Chd 上界、Fa 只对 NameFa 检查（Def:789–808、2253–2272）；`GetCalibLastChdIndex/GetLastChdIndex` 只处理 Fa==size，Fa>size 越界（Def:820–827、2283–2290）。
4. `CTotalProductData::CopyItem` 上界检查被注释（Def:2058），to 可远超 size，中间留 NULL 项；`CProductData::IsValid` 恒真使 `RemoveInvalidItems` 失效（Def:1311–1313）。
5. 搜索工具指针在 CCalibData/CProductData 拷贝时**共享**（Def:86、897–909、1284–1296），一方 Delete 后另一方悬空；依赖调用方用 Reset* 解绑。
6. **权限树**：循环含 900 组（无表项）→ 挂一个 node=NULL 的子树；`eOtherAuthorize_Node`(1000) 不进树（Def:2389）。
7. `CGluePathElement()` 默认构造先把 `m_pGuiGraphic` 置 NULL 再调 `SetLineColor`（内部解引用）——必崩，全工程未使用（Def:3473–3476）；三参构造没保存 `pGuiDisplay`，`m_pGuiDisplay` 未初始化就被 `CreateGuiGraphic` 判断（Def:3489–3496）；`operator=` 无自赋值保护，且先把 `m_pGuiDisplay` 置 NULL 再删 GUI，旧显示容器里留下悬空项（Def:3546–3556）。
8. **三点圆弧参数顺序**：`GetCircularArc(起, 终, 中)` 被按 `(起, 中, 终)` 调用（Def:3824）。圆心仍正确（任意两条弦），但张角取的是“起→中”，显示的弧只到中点或其镜像；又因 `GetGluePathElementData()` 每次先从 GUI 回读（Def:3917），圆弧元素的平台终点/中点可能被改写成显示弧的端点/中点。另 else 分支 `midRad > spanRad` 疑为 `startRad` 笔误（Def:4193）。需在真机或单测验证；Quartz 应直接用三点外接圆计算，数据不经 GUI 回读。
9. `CGluePathTool` 拷贝构造不初始化 `m_pGuiDisplay`、不生成 `m_strKey`（Def:4245–4321），之后 `SetGuiDisplay` 会对野指针调 `CleanFixedGui`；`operator=` 无自赋值保护（自赋值会先 ClearElement 清空自己），rhs 槽为 NULL 时保留旧值、向量变短时泄漏（Def:4346–4358）；`CleanFixedGui/AddFixedGui` 用的是成员 `m_pGuiDisplay` 而非参数（Def:4923、4964）。
10. `SaveModelToFile/LoadModelFromFile` 无人调用，且与生产 XML 格式不兼容（多一层 `GluePath`、无 `GluePathToolCount`）；Load 在目录不存在时反而去创建目录（Def:5313–5320）；`strcpy` 写 `m_szPathType[MAX_PATH]` 无长度限制（Def:5548 等）；同一个 `cGluePathEleData` 在元素间复用，缺字段时继承上一元素的值（Def:5532）；`MarkAxisPos` 按 XYD 强转保存，其他平台类型数据错（Def:5068）。
11. `RenameDirecotryPro`：`pTo` 不是双 0 结尾（SHFileOperation 要求），`GetBuffer` 未 `ReleaseBuffer`，注释与返回值相反（Def:2936–2950）。`DirectoryIsExist` 严格相等判断，带只读/压缩等附加属性的目录会被判不存在（Def:2820）。
12. 未初始化成员：`m_bClearObjectGui`、`m_bContinueAlign`、`m_nDoublePickStatus`、`m_bDoublePickExchangeTray`、`m_BasePickPlatformAxisPos_EX`（构造 X871–879 只初始化 4 个成员）。`OnSingleCameraBenchMarkRgister` 只声明无实现（调用均已注释，X7853/7907）。
13. `CGluePathTool` 的 9 个 `Get/SetAlignPathElement*` 接口是空桩（Def:4409–4454），恒返回 (0,0)。
