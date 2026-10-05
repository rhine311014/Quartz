# alignlib-vsBaseAlignTool-03 对位算法基类（第 3/5 段：像素↔平台互转、辅助点重构、对象/虚拟 Mark、目标固定补偿、对位收敛判定、轴目标位置生成、产品位置/角度）

> 范围：`vsAlignTool10/vsBaseAlignTool.cpp` 第 19363–28412 行（9050 行，已按 ≤800 行分段全部读完；另为核对语义额外看了 28413–28475、37547–37560、28938–28990 与头文件）。
> 本段不直接读写 PLC 寄存器；它产出两类被通信层使用的量：①对位收敛判定 `IsAlignFinished/IsAlignSucceed`（决定回 PLC 的结果码与是否继续下一轮 FAAL）；②**平台绝对目标轴位** `GetAlignPlatformMovementResults*`（通信层整数化后下发）。
> 写法约定：行号均指 `vsBaseAlignTool.cpp`，除非另注文件名。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcBaseAlignTool::GetTargetMarkPlatformDistance | 19365–19416 | 目标两 Mark 平台距离（八字对位用） |
| vcBaseAlignTool::GetImageCoordPosAfterRotate | 19419–19437 | XY+D：把旋转后的目标平台坐标 m_dTargetX/Y 反算回图像坐标 |
| vcBaseAlignTool::ConvertTarImgPosToObjImgPosUsingImageHomographyProject | 19440–19508 | 分离相机：目标图像坐标映射到对象相机图像坐标 |
| vcBaseAlignTool::ConvertCurPlatformPosToImagePos | 19511–20050 | 平台坐标→图像坐标（像素→平台的逆） |
| vcBaseAlignTool::ExeTargetPlatformPosRestruct_2VS2 | 20054–20217 | 目标 2 位置用辅助点（边线）重构角点 |
| vcBaseAlignTool::ExeTargetPlatformPosRestruct_4VS4 | 20219–20406 | 目标 4 位置用 4 条边线交点重构 4 角；支持位置虚拟投影 |
| vcBaseAlignTool::ExeTargetPlatformPosRestruct_5VS5 | 20408–20837 | 目标 5 位置（1 圆 + 4 角）重构 4 角 |
| vcBaseAlignTool::ExecuteTargetPlatformPosRestruct | 20841–20860 | 按 Mark 数分派目标重构 |
| vcBaseAlignTool::IsTargetReConstruct | 20863–20927 | 当前对位方式是否需要目标重构 |
| vcBaseAlignTool::GetDefaultTargetFixOffset | 20929–21067 | 默认目标固定补偿 = 对象 CH0 与目标首相机图像中心的平台坐标差 |
| vcBaseAlignTool::SetObjectPlatformPos(vector) | 21082–21105 | 深拷贝对象拍照时平台轴位（只收 XYD 类型） |
| vcBaseAlignTool::GetObjectPlatformPos() | 21107–21110 | 返回对象轴位数组 |
| vcBaseAlignTool::SetObjectPlatformPos(ptr,idx) | 21113–21137 | 设置第 idx 个对象轴位（自动扩容） |
| vcBaseAlignTool::GetObjectPlatformPos(idx) | 21139–21150 | 取第 idx 个对象轴位，越界/空返回 NULL |
| vcBaseAlignTool::SetObjectCameraPos(vector) | 21153–21173 | 深拷贝对象相机小轴位（按 CPlatformXYAxisPos） |
| vcBaseAlignTool::SetObjectCameraPos(ptr,idx) | 21175–21192 | 设置单个对象相机小轴位 |
| vcBaseAlignTool::SetObjectCamAxisPlatformAxisPos(vector) | 21194–21214 | 深拷贝对象相机所在大轴位 |
| vcBaseAlignTool::SetObjectCamAxisPlatformAxisPos(ptr,idx) | 21216–21233 | 设置单个相机大轴位 |
| vcBaseAlignTool::GetObjectCameraPos | 21235–21238 | 返回相机小轴位数组 |
| vcBaseAlignTool::GetObjectCamAxisPlatformAxisPos | 21240–21243 | 返回相机大轴位数组 |
| vcBaseAlignTool::SetObjectCamAxisPos_MultiEx(ptr,idx) | 21246–21268 | 多标定扩展：按当前扩展产品号存相机小轴位 |
| vcBaseAlignTool::SetObjectCamAxisPos_MultiEx(vv) | 21270–21308 | 多标定扩展：整表替换相机小轴位，NULL 补默认值 |
| vcBaseAlignTool::SetObjectCamAxisPlatformAxisPos_MultiEx(ptr,idx) | 21311–21333 | 多标定扩展：存相机大轴位 |
| vcBaseAlignTool::SetObjectCamAxisPlatformAxisPos_MultiEx(vv) | 21335–21373 | 多标定扩展：整表替换相机大轴位 |
| vcBaseAlignTool::SetObjectMarkSearchResults | 21376–21379 | 保存对象 Mark 图像定位结果 |
| vcBaseAlignTool::GetObjectMarkSearchResults | 21381–21384 | 读取对象 Mark 图像定位结果 |
| vcBaseAlignTool::GetObjectMarkPlatformPosForAlign | 21387–21535 | 对象 Mark 图像→平台坐标（对位用，日志带空行） |
| vcBaseAlignTool::GetObjectMarkPlatformPos | 21538–21659 | 同上（逻辑与 ForAlign 完全相同） |
| vcBaseAlignTool::GetObjectMarkPlatformPosForCheck | 21662–21995 | 检测用：换算 + 辅助点重构 + 按产品尺寸补虚拟角点 |
| （注释掉）旧版 GetObjectMarkPlatformPosForCheck | 21997–22741 | 内联重构的旧实现，死代码 |
| vcBaseAlignTool::GetObjectMarkPlatformDistance | 22743–22796 | 对象两 Mark 平台距离 |
| vcBaseAlignTool::ExeObjectPlatformPosRestruct_2VS2 | 22798–22967 | 对象 2 位置辅助点重构 |
| vcBaseAlignTool::ExeObjectPlatformPosRestruct_4VS4 | 22969–23165 | 对象 4 位置辅助点重构 + 位置虚拟投影 |
| vcBaseAlignTool::ExeObjectPlatformPosRestruct_5VS5 | 23167–23608 | 对象 5 位置辅助点重构 |
| vcBaseAlignTool::ExecuteObjectPlatformPosRestruct | 23611–23630 | 按 Mark 数分派对象重构 |
| vcBaseAlignTool::IsObjectReConstruct | 23633–23700 | 当前对位方式是否需要对象重构 |
| vcBaseAlignTool::CalculateTempPlatformPos | 23705–23743 | XY+D 2v2 分离：对象轴位相对标定轴位的平移量 |
| vcBaseAlignTool::GetCalculateTempPlatformPos | 23745–23759 | 上值再乘一次轴方向符号 |
| vcBaseAlignTool::CalculatePlatformOffset | 23761–23810 | 像素偏移量→平台偏移量（只用 H 的线性部分） |
| vcBaseAlignTool::SetVirtualPlatformPos(ptr) | 23817–23829 | 设置单个虚拟 Mark 轴位 |
| vcBaseAlignTool::SetVirtualPlatformPos(vector) | 23831–23854 | 深拷贝虚拟 Mark 轴位数组 |
| vcBaseAlignTool::SetVirtualPlatformPos(ptr,idx) | 23856–23880 | 设置第 idx 个虚拟 Mark 轴位 |
| vcBaseAlignTool::GetVirtualPlatformPos() | 23882–23885 | 返回单个虚拟轴位指针 |
| vcBaseAlignTool::GetVirtualPlatformPos(idx) | 23887–23900 | 取第 idx 个虚拟轴位 |
| vcBaseAlignTool::SetVirtualMarkSearchResults | 23902–23905 | 保存虚拟 Mark 图像结果 |
| vcBaseAlignTool::GetVirtualMarkSearchResults | 23907–23910 | 读取虚拟 Mark 图像结果 |
| vcBaseAlignTool::SetVirtualCameraPos | 23912–23932 | 深拷贝虚拟 Mark 时的相机轴位 |
| vcBaseAlignTool::GetVirtualCameraPos | 23934–23937 | 返回虚拟相机轴位 |
| vcBaseAlignTool::GetVirtualMarkPltfmPos | 23941–23961 | 虚拟 Mark 图像→平台坐标 |
| vcBaseAlignTool::GetVirtualMarkPltfmPosEX | 23964–24018 | 虚拟 Mark 换算（不旋转），XY+D 归一到对象位置 1 的轴位 |
| vcBaseAlignTool::GetObjectMarkPlatformPosEX | 24021–24070 | 对象 Mark 换算（不旋转），XY 类平台 Mark0 归一到 Mark1 轴位 |
| vcBaseAlignTool::CalculateObjectToVirtualMarkOffset | 24074–24457 | 求“实时对象 Mark→虚拟 Mark”在 Mark 坐标系下的偏移 |
| vcBaseAlignTool::SetObjectMarkToVirtualMarkOffset | 24460–24477 | 把上值写入对位参数 |
| vcBaseAlignTool::ConvertObjectPltfmPtToVirtualPltfmPt | 24480–24632 | 用保存的偏移把对象平台点变成虚拟平台点 |
| vcBaseAlignTool::ConvertImagePosToCurPlatformPos(…, BOOL bBaseOnCaliAxisbAngle) | 24635–24851 | 图像→平台坐标（基础版，可选按 D 轴回转到标定角） |
| vcBaseAlignTool::SetInnerAlignBench | 24857–24860 | 设“内部十字中心基准对位”开关 |
| vcBaseAlignTool::GetInnerAlignBench | 24862–24865 | 读上开关 |
| vcBaseAlignTool::SetImageSize | 24867–24870 | 保存各位置图像宽高 |
| vcBaseAlignTool::GetImageSize | 24872–24875 | 读图像宽高 |
| （注释掉）Set/GetAlignReservedIndex、Set/GetAlignBenchOffsetIndex | 24877–24894 | 死代码 |
| vcBaseAlignTool::SetAlignExProductIndex | 24896–24912 | 设扩展产品号，越界置 0 |
| vcBaseAlignTool::GetAlignExProductIndex | 24914–24917 | 读扩展产品号 |
| vcBaseAlignTool::CaculateTargetFixOffset | 24920–24946 | 按 TargetFixOffsetType 分派固定补偿算法 |
| vcBaseAlignTool::CaculateTargetFixOffsetForDmCode | 24948–25285 | 目标固定补偿（二维码中介，与对位模式无关） |
| vcBaseAlignTool::CaculateTargetFixOffsetForProduct | 25287–26364 | 目标固定补偿（产品中介，含位置虚拟/虚拟对象） |
| vcBaseAlignTool::IsAlignPrecisionFinished | 26366–26440 | 按精度类型（产品/平台偏差）判是否达精度 |
| vcBaseAlignTool::IsAlignFinished | 26442–26562 | 判是否停止迭代并置成功标志 |
| vcBaseAlignTool::IsAlignTimeFinished | 26564–26572 | 次数是否超过最大对位次数 |
| vcBaseAlignTool::IsAlignSucceed | 26575–26578 | 返回 m_bIsAlignerSuccess |
| vcBaseAlignTool::GetAlignPlatformMovementResults | 26581–26726 | 生成平台绝对目标轴位（XYD，含 D 直线驱动换算） |
| vcBaseAlignTool::GetAlignPlatformMovementResults_ForBendAlign | 26728–26880 | 折弯专用：外部给定偏差生成目标轴位 |
| vcBaseAlignTool::GetAdjustAlignPlatformMovementResults | 26883–26947 | 带比例系数的目标轴位（焊接等） |
| vcBaseAlignTool::GetAlignCameraMovementResults | 26950–26953 | 返回相机独立轴的移动量数组 |
| vcBaseAlignTool::GetProductPosAngle_1VS1 | 26957–26969 | 1v1 产品位置=Mark0、角度 0 |
| vcBaseAlignTool::GetProductPosAngle_2VS2 | 26971–27145 | 2v2 各对位方式的产品位置/角度 |
| vcBaseAlignTool::GetProductPosAngle_3VS3 | 27147–27345 | 3v3 产品位置/角度 |
| vcBaseAlignTool::GetProductPosAngle_4VS4 | 27347–28158 | 4v4 产品位置/角度（中点线交点 / 圆权重 / 基准角） |
| vcBaseAlignTool::GetProductPosAngle_5VS5（前半） | 28160–28412（函数续至约 28936，后半见分片 04） | 5v5 产品位置/角度 |

宏/常量（头文件）：`MAXTARGETPOS = 10`、`MAXPOSNUM = 10`（Include/vsAlignToolDef.h:21、Include/vsBaseAlignTool.h:21）；`eDirectNegative = -1 / eDirectPositive = 1`（vsAlignToolDef.h:364）；`eDriveDirect=0 / eDriveLine=1`，`eDriveLineFixed=0 / eDriveLineShift=1`（vsAlignToolDef.h:376–387）；`eTargetNoMove=0 / eTargetMoveByPlatform=1`（vsBaseAlignTool.h:106）；平台类型 `ePlatformXYD=0, XY=3, XD=7, YD=8, XDPY=9, XDPY1=10, XYPD=11, X=12, Y=13`（vsAlignToolDef.h:321–334）；`eCamPlatformSepX=1, SepXY=2`（vsAlignToolDef.h:296）；`ePlatformCalib9Point=1`（vsAlignToolDef.h:37）；`eDmCodeCalib=4`（vsAlignToolParam.h:417）。对位方式枚举见 vsAlignToolParam.h:819–883（下文用数值）。

## 工作原理

### 0. 符号约定

- N = `m_iMarkNum`（位置总数）；S = `m_bTargetObjectCamSeparate`（目标/对象相机分离）。分离时对象位置 0…N/2−1、目标位置 N/2…N−1。
- e = `m_nAlignnExProductIndex`（多标定扩展产品号），标定索引 c = i + N·e。
- 第 c 个标定信息：A_c = 2×2 `GetPlatformTransferMatrix()`（像素偏移→平台偏移）；H_c = `m_PlatformTranferH[9]`（3×3 行优先；投影 H(p) = ((h0x+h1y+h2)/w, (h3x+h4y+h5)/w)，w = h6x+h7y+h8）；m_c = 基准 Mark 图像坐标 `GetMarkImgCoordPos`；B_c = 基准 Mark 平台坐标 `GetMarkPlatformCoordPos`；Q_c = 标定时平台轴位 `GetPlatformAxisPos`；φ_c = `m_dImageToPlatformAnlge`。
- 轴方向符号 s_X、s_Y、s_D ∈ {+1,−1}，来自平台参数 `m_nPlatformX/Y/DCoordType`（Job 配置 `PlatInfo/XCType、YCType、DCType`，vsBaseVisionAlign.cpp:4675–4692；默认 X=+1、Y=−1、D=−1，vsAlignToolDef.h:951–953）。s⊙v 表示逐分量乘。
- R(α)：按 α 度的标准旋转矩阵 [cosα −sinα; sinα cosα]。角度一律“度”。
- 平台类型对轴偏移的“清零规则” Z(·)（在本段多处重复出现，19588–19613、19758–19783、24739–24764）：XDPY/XDPY1 → Δy=0；XYPD/XY/X/Y → Δx=Δy=0；其余（XYD 等）不变。含义：这些平台的 XY 平移不带着产品走（相机或目标在动），换算时不扣轴平移。

### 1. 图像→平台坐标（基础版 24635–24851）

签名 `ConvertImagePosToCurPlatformPos(P&, nIndex, q, a_cur, BOOL bBaseOnCaliAxisbAngle)`。主对位链路走的是 6 参数重载→`ConvertImagePosToCurPlatformPosCommon`（37547–37551，分片 04），本重载只被 `*EX` 函数用来求虚拟 Mark 偏移。步骤：

1. 索引合法性：启用多标定扩展时 0 ≤ nIndex < N·(MaxNum+1)，否则 < N（24639–24648）；标定信息为空→false；9 点标定时 `IsValid()` 必须为真（24652–24658）。
2. 畸变校正：`m_vpCalibrateParam[nIndex % N]->m_nEnableDisCor` 为真时，日志打出 15 个非线性参数 P0..P14 与 RMS，调用 `ExecuteDisCorPoint`（16484）替换 q（24662–24703）。
3. 轴偏移：Δa = s⊙(a_cur − Q_c)（含 D：Δa_d = s_D(a_d − Q_d)），再按 Z(·) 清零 XY（24731–24764）。
4. 基准修正：B' = B_c − (Δa_x, Δa_y)（“平台平移对基准 Mark 平台坐标影响方向相反”，24781–24782）。
5. 像素偏移：δ = q − m_c；d = A_c·δ（24787–24790）。9 点标定且（非分离，或分离且 nIndex < N/2 即对象相机）时改为 d = H_c(δ)（24792–24824）。分离时目标相机（nIndex ≥ N/2）只用 A，因为目标相机的 H 存的是“目标图像→对象图像”映射，不是像素→平台。
6. P = B' + d；若 bBaseOnCaliAxisbAngle：P ← R(−Δa_d)·P（以平台坐标原点为旋转中心，24833–24842）。
7. 角度：θ_P = θ_q + φ_c（Mark 为线时线角 + 图像与平台夹角，24848）。**辅助点不换算**：只写 X/Y/Angle，`m_vdAuxiliaryPos*` 保持输出参数原值。

### 2. 平台→图像坐标（ConvertCurPlatformPosToImagePos 19511–20050）

是第 1 节的逆过程（不含 D 旋转、不含畸变）：

- 分支 A（19513–19708）：S 且 `m_bTarObjCamSepNoAxisCalib`（目标标定不读轴，直接做相机间像素映射），且（非 XYPD 时 nIndex ≥ N/2，或 XYPD 时 nIndex < N/2）。基准索引 b：非 XYPD 时 b = nIndex − N/2（目标转到对象），XYPD 时 b = nIndex + N/2（对象转到目标，19521–19533）。
  1. B' = B_b − Z(s⊙(a − Q_b))；平台差 d = p − B'。
  2. 像素偏移 δ = A_b⁻¹·d（2×2 求逆失败返回 FALSE，19652–19659）；9 点标定时 δ = H_b⁻¹(d)（`sfHomographyInverseProject`，19669–19678）。
  3. 基准相机图像点 q_b = m_b + δ；再用本相机 H_nIndex 逆投影到本相机图像：q = H_nIndex⁻¹(q_b)（19695–19702）。
- 分支 B（19709–20047）：普通。B' 与 d 同上（用 nIndex 自己的标定），δ = A⁻¹d；何时改用 H⁻¹(d)：S∧XYPD 时 nIndex ≥ N/2；S∧非 XYPD 时 nIndex < N/2；非分离总是（9 点时）。q = m_nIndex + δ。19875–20016 是大段注释掉的“靶标虚拟平台偏移”旧算法（死代码）。

### 3. 分离相机目标→对象图像（19440–19508）与像素偏移→平台偏移（23761–23810）

- `ConvertTarImgPosToObjImgPosUsingImageHomographyProject`：要求 S，nIndex ∈ [N/2, N]。NoAxisCalib 时纯像素映射：XYPD 用 `H_{nIndex−N/2}⁻¹(q)`，否则 `H_nIndex(q)`（19462–19469）；否则先目标图像→平台（用目标轴位 `m_pTargetPlatformAxisPos[nIndex]`），再平台→对象相机图像 `ConvertCurPlatformPosToImagePos(…, nIndex − N/2, …, 目标轴位[nIndex])`（19484–19502）。约定：**XYPD 时 H 存在对象索引上、方向“对象图→目标图”；其他平台 H 存在目标索引上、方向“目标图→对象图”**。
- `CalculatePlatformOffset(n, δ_img → δ_plat)`：S∧NoAxisCalib 时先把 H_n 的平移 h2、h5 置 0，XYPD 且 n < N/2 → δ ← H'(δ)、n += N/2；非 XYPD 且 n ≥ N/2 → δ ← H'(δ)、n −= N/2（23772–23795）。最后只取 H_n 的线性部分：δ_plat = [h0 h1; h3 h4]·δ（h8=1，忽略透视与平移，23799–23807）。被 vsBaseVisionAlign.cpp:53317 调用。

### 4. 对象 Mark 平台坐标（21387–21995、24021–24070）

`GetObjectMarkPlatformPosForAlign` 与 `GetObjectMarkPlatformPos` 逻辑一致：

1. 若 `m_bTargetUseFixedVirtualCoordinates ∧ S ∧ NoAxisCalib`：YD 平台把对象轴位 X **原地改写**为标定基准轴 X；XD 平台把 Y 改写为基准 Y；XYD 不动（21414–21436）。
2. 对 i = 0…N−1：相机非独立轴→`ConvertImagePosToCurPlatformPos(pos_i, i+N·e, img_i, objAxis_i)`；相机独立 X/XY 轴→若多标定扩展，先把 `m_vvp…MultiEx[e][i]` 拷入当前相机小轴/大轴位，再带相机轴换算（21445–21480）。**无论换算成败都置 m_vbOK[i]=TRUE**。
3. XY 类归一：平台为 XYPD（且非“标定反置 X、Y 方向”同时为真）或 XY，且 Mark 数足够（S 时 ≥4，否则 ≥2）：pos_0 += s⊙(objAxis_1 − objAxis_0)（XY 两分量），pos_0 的所有辅助点也加同一量（21482–21528）。物理含义：这类平台换算时不扣轴平移（Z 规则），Mark0 在轴位 0 拍、Mark1 在轴位 1 拍，把 Mark0 平移到“轴位 1 时刻”的位置。只修正 Mark0。

`GetObjectMarkPlatformPosForCheck`（检测用）：日志类型临时切到 `eLogForCheck`；无第 1 步；第 3 步无“XYPD 反置方向”例外；之后若 `IsObjectReConstruct()` 执行辅助点重构（21752–21755）；若（S∧N=8 或 ¬S∧N=4）且对象位置虚拟启用（`ProductPositionVirtualInfo.m_bEnableObjectPositionVirtualMode ∧ m_bEnableTargetAndObjectPositionVirtualMode`）按产品尺寸补虚拟角点（第 6 节），尺寸 ≤0 时日志报错并直接返回已有结果（21759–21987）。

`GetObjectMarkPlatformPosEX`：用第 1 节重载且 bBaseOnCaliAxisbAngle=FALSE（字面量 FALSE 是 int，精确匹配 BOOL 重载），XYPD/XY/X/Y 时同样 pos_0 += s⊙(axis_1 − axis_0)，不动辅助点（24021–24070）。`GetVirtualMarkPltfmPosEX`：同法换算虚拟 Mark，XYPD 时每个 m：pos_m −= s⊙(virtAxis_m − objAxis_1)（归一到对象位置 1 的轴位，23964–24018）。`GetVirtualMarkPltfmPos` 直接用 4 参数换算（23941–23961）。

### 5. 辅助点重构（Exe*PlatformPosRestruct，20054–20927、22798–23700）

触发条件（IsTarget/ObjectReConstruct 20863、23633）：
- 2v2（S∧N=4 或 ¬S∧N=2）：2v2 方式 = 7 `AuxiPos_Center` 或 8 `AuxiPos_VerticalCenter`；
- 4v4（S∧N=8 或 ¬S∧N=4）：4v4 方式 ∈ {1 AuxiPos_Optimize, 3 AuxiPos_Geometry, 9 AuxiPos_Optimize_Weight, 11 AuxiPos_Geometry_Weight}；
- 5v5（仅 S∧N=10）：5v5 方式 ∈ {2 AuxiPos_Optimize_Weight, 4 AuxiPos_Geometry_Weight}。
目标重构偏移 o = S ? N/2 : 0；对象从 0 开始。每个位置的 `CCoordPos` 带辅助点：aux0、aux1 是两条边上的点（线工具结果），aux2 在权重方式里是圆心。重构只改主点 X/Y，前后差值写日志。直线交点用 `sfInterSectLineLine`，失败或无交点则该点保持原值（不报错）。

- **2v2**（20054、22798）：判公共边方向：θ = SignedNormMod180(rot(P0→P1)) ∈ [−90°,90°)，|θ| < 45° 视为水平。水平时 L0 过 aux0(P0)、aux0(P1)（公共边）；L1 过 aux1(P0) 与 [Center：主点 P0 | VerticalCenter：aux1(P0) 在 L0 上的垂足]；L2 对 P1 同理。竖直时 aux0/aux1 角色互换。P0 ← L0∩L1，P1 ← L0∩L2。对象版判方向用的是成员 `m_ObjectMarkPlatformPos.m_vPos[0/1]` 而不是入参（22833）。
- **4v4**（20219、22969）：角点布局 0 1 / 2 3。L0 = aux0(P0)–aux0(P1)（上边），L1 = aux1(P1)–aux1(P3)（右边），L2 = aux0(P2)–aux0(P3)（下边），L3 = aux1(P0)–aux1(P2)（左边）。P0=L0∩L3，P1=L0∩L1，P2=L2∩L3，P3=L2∩L1。位置虚拟启用且 N=8 时改为投影：模式 0：P0←proj_L0(aux1 P0)、P1←proj_L0(aux1 P1)；模式 1：P2←proj_L2(aux1 P2)、P3←proj_L2(aux1 P3)；模式 2：P0←proj_L3(aux0 P0)、P2←proj_L3(aux0 P2)；模式 3：P1←proj_L1(aux0 P1)、P3←proj_L1(aux0 P3)；其他模式返回 FALSE（20269–20341、23030–23100）。
- **5v5**（20408、23167）：圆所在相机 k = `GetAlignerCirclePos()`（Job 键 `AlignerCirclePos`），其余 4 个相机构成矩形，四边分别用 aux0（上/下边）与 aux1（左/右边）连线，四个交点**依次写入槽 0..3**（槽 4 保持原值）。k=0：角为 CH1,CH2,CH3,CH4；k=1：CH0,CH2,CH3,CH4；k=2：CH0,CH1,CH3,CH4；k=3：CH0,CH1,CH2,CH4；k=4：CH0..CH3。重构后槽位语义变成“矩形 TL/TR/BL/BR”。

### 6. 按产品尺寸补虚拟角点（21796–21985、25513–25777、26022–26221）

用仿射矩形 `scAffineRect::SetCornerPoLengthsRotAndSkew(Po, xLen, yLen, xRot, skew)` 求另两角。按 Cognex 仿射矩形约定（svAffineRect.h 无实现，属推断）：u = (cosθ, sinθ)，y 边方向 = θ + 90° + skew，skew=0 时 v = (−sinθ, cosθ)，skew=π 时为 −v；Px = Po + xLen·u，Py = Po + yLen·v'，Popp = Px + Py − Po。

| 模式（对象 / 目标） | 实测点 | xRot 归一 | Po、xLen、yLen、skew | 补出 |
|---|---|---|---|---|
| 0：12 拍 34 虚 / 56 拍 78 虚 | P1,P2 | SignedNormMod180 [−90,90) | P1，|P1P2|，W，0 | P3=Py，P4=Popp |
| 1：34 拍 12 虚 / 78 拍 56 虚 | P3,P4 | 同上 | P3，|P3P4|，W，π | P1=Py，P2=Popp |
| 2：13 拍 24 虚 / 57 拍 68 虚 | P1,P3 | NormMod180 [0,180) | P1，|P1P3|，L，π | P2=Py，P4=Popp |
| 3：24 拍 13 虚 / 68 拍 57 虚 | P2,P4 | 同上 | P2，|P2P4|，L，0 | P1=Py，P3=Popp |

对象用 `ProductSizeInfo.ObjectL1/ObjectW1`，目标用 `TargetL2/TargetW2`（Job 键 `ProductSizeInfo/…`，vsBaseVisionAlign.cpp:22072–22091）；目标点为槽 4..7。CaculateTargetFixOffsetForProduct 中未知模式按模式 0 处理（25729、26183），GetObjectMarkPlatformPosForCheck 中未知模式不处理。

### 7. 虚拟对象 Mark（24074–24632）

- `CalculateObjectToVirtualMarkOffset`：前置：所有标定有效、对象与虚拟搜索结果全 OK 且个数 = N。D 轴一致性：所有对象轴位、虚拟轴位的 D 与对象轴位 0 的 D 差 ≤ 1e-6（S 时只检查前一半）。然后用 *EX* 换算。Mark 坐标系 x 轴方向 θ = rot(Lx)（(−180°,180°]，不归一）：S 时只支持 N=4，Lx = CH0→CH1；非分离 N=2：CH0→CH1；N=3、4：CH1→CH2；N=5：CH2→CH3；N=6：CH4 在 CH2CH3 线上的垂足→CH4；其余 FALSE。对每个 Mark M 与虚拟点 V：offX = ±|proj_Lx(V) − M|，符号取 proj 点相对 M 的 **x 分量**是否 < 0；offY = ±|proj_Ly(V) − M|（Ly = θ+90°），符号取 **y 分量**是否 < 0（24254–24294、24413–24453）。等价于 offX = sgn(cosθ)·(V−M)·u，offY = sgn(cosθ)·(V−M)·v。
- `SetObjectMarkToVirtualMarkOffset`：`m_AlignermentParam.SetVirtualObjectMarkOffset(i, pos)` 先按 N、再按向量长度各写一遍（24466–24476）。
- `ConvertObjectPltfmPtToVirtualPltfmPt`：同样的 θ 规则（N=5 时方向是 CH3→CH2，见缺陷），V = M + offX·u + offY·v（通过 Px、Py 与过 Px 的 θ+90° 直线投影实现，24505–24530、24604–24629）。S 时偏移索引 i，非分离时 i + N·e。

### 8. 目标固定补偿（20929–21067、24920–26364）

`CaculateTargetFixOffset`：Job 键 `TargetFixOffsetType`（vsBaseVisionAlign.cpp:25817）：0 → ForProduct，1 → ForDmCode，其他 FALSE。两者前置：S 且 `EnableAlnTargetFixOffset`。

**默认补偿 GetDefaultTargetFixOffset**（硬补时用）：对象首相机索引 c₀ = N·e，目标首相机 c₁ = N/2 + N·e；图像尺寸 W_i（`m_ImageSizes[0]`、`[N/2]`，宽高存 X/Y）。
C_obj = B_{c₀} + A_{c₀}·(W₀/2 − m_{c₀})（9 点时用 H_{c₀}）；C_tar = B_{c₁} + T(W₁/2 − m_{c₁})，其中 T 在 `CalibTargetMarkPatternMode == eDmCodeCalib` 时用 H_{c₁}，否则用由 A 拼成的 3×3（与 A 等价）；ΔQ = s⊙(Q_{c₀} − Q_{c₁})（XY）。offset = (C_obj − C_tar + ΔQ, 角 0)（20943–21062）。

**ForDmCode（24948–25285）**：
1. 需要的图像结果：对象 0…N/2−1；目标 N/2…N−1（`m_bReadTargetPlatformPos`=从 PLC 读目标平台坐标时不检查目标图像）。
2. obj = `GetObjectMarkPlatformPosForAlign()`；tar = `GetTargetMarkPlatformPosForAlign()`（除非从 PLC 读）。
3. 目标轴运动修正（每个 i = 0…N−1）：K = 对象轴位个数，j = (TargetMoveByPlatform ? i : K/2 − 1)。Δ = s⊙(objAxis_j − tarAxis_i)；XYPD 或（固定虚拟坐标∧NoAxisCalib）或 XY → Δ = 0；S 时再减 V = s⊙(objAxis_j − Q_{N/2})：Δ ← Δ − V；tar_i −= Δ（25098–25169）。普通 XYD 下化简为 tar_i' = tar_i + s⊙(tarAxis_i − Q_{N/2})，即把目标点退回到“目标标定轴位”坐标系。
4. 组对：obj_k = obj[k]，tar_k = InnerAlignBench ? tar[k] : tar[N/2 + k]（k < N/2）；清零 m_PlatformOffset、m_ProductOffset、m_ProductOffsetXYPD；`GetAlginOffset(obj, tar, m_ProductOffset, m_PlatformOffset, …)`（40302，分片 05），失败返回 FALSE。
5. 结果：θ_p = m_ProductOffset 角；ō = mean(obj_k)，t̄ = mean(R(−θ_p)·tar[N/2+k])（`vfGetTransformRotateShiftPoint` 绕原点旋转，vsAlignBase.cpp:109–121）；**offset = (ō − t̄, −θ_p)**（25235–25270）。

**ForProduct（25287–26364）** 与 DmCode 的差异：
- 位置虚拟时只要求实拍位置的图像 OK：对象模式 0→{0,1}，1→{2,3}，2→{0,2}，3→{1,3}；目标模式 0→{4,5}，1→{6,7}，2→{4,6}，3→{5,7}（25307–25402）。
- obj = `GetObjectMarkPlatformPos()`，tar = `GetTargetMarkPlatformPos()`。
- S∧N=8 且对象位置虚拟：按第 6 节补对象虚拟角点，尺寸非法返回 FALSE。
- 启用虚拟对象 Mark（`GetVirtualObjectMarkEnable`）时用第 7 节把对象点替换为虚拟点（循环内每个 i 都重算一次，25790–25800）。
- 从 PLC 读目标平台坐标时，先撤销读回值里已含的重构轴位偏移：非随平台移动时 tar_i += s⊙(tarAxis_last − tarAxis_i)，XYPD 为 0（25835–25858）。
- 对象轴位索引 j 在 S∧N=8∧对象位置虚拟时按模式取：0→K/4−1，1→K/2−1，2→K/4，3→K/2−1（Δ 与 V 都用，25875–26004）。
- S∧N=8 且目标位置虚拟：按第 6 节补目标虚拟角点（26022–26221）。
- XYPD 额外先算一遍 m_ProductOffsetXYPD（“方式1”，与主计算输入相同，26270–26301），再算主 GetAlginOffset。结果公式同 DmCode。

### 9. 对位收敛判定（26366–26578）

精度 ε = `GetAlignerPrecision()`（Job `AlignPrecision/X,Y,D`），最大次数 = `GetAlignerMaxTime()`（Job `AlignMaxTime`，vsBaseVisionAlign.cpp:25616–25623）。

- `IsAlignPrecisionFinished`：`m_nAlignPrecisionType`（Job `AlignerPrecisionType`）0：|产品偏差 D|≤ε_D ∧ |Y|≤ε_Y ∧ |X|≤ε_X；1：同上用平台偏差；其他 FALSE。参数 nAlignTime 未用。
- `IsAlignFinished(nTimes, bMulAligner)`（返回 TRUE = 停止迭代；`m_bIsAlignerSuccess` = 是否达精度）：
  - bMulAligner ∧ XYPD：检查平台偏差 D、Y、X 三项。nTimes ≤ Max：达标→成功、TRUE；不达标→失败、FALSE。nTimes > Max：成功标志按达标与否，返回 TRUE。bMulAligner 但非 XYPD → 走通用规则。
  - 通用：XYPD/XY/X/Y 只检查**平台偏差 X、Y**（不看角度）；其余（XYD 等）检查**产品偏差 D、Y、X**。nTimes ≤ Max：达标 TRUE/否则 FALSE；nTimes > Max：一律 TRUE，成功标志按达标。
  - 比较全部是 `fabs(v) <= ε`（含等号）。
- `IsAlignTimeFinished`：nTimes ≤ Max → FALSE，否则 TRUE（折弯判定组合用，vsBaseVisionAlign.cpp:39332–39360）。

### 10. 平台目标轴位生成（26581–26947）

`GetAlignPlatformMovementResults(bUseOffset)` 返回**绝对**目标轴位（调用方拷贝后交通信层下发）：
1. 基准轴位 a₀（拷贝）：S 时 K/2−1（对象最后一个拍照轴位）；S∧位置虚拟∧对象虚拟时按模式 0→[0]、1→[2]、2→[0]、3→[1]、其他 K/2−1；非分离时 K−1（最后一个）（26585–26644）。
2. Δ = m_PlatformOffset (x, y, θ)；按 s_X、s_Y、s_D 取反（26650–26660）。
3. D 直线驱动（`DDType`=eDriveLine 且 R=`RLength` > DBL_EPSILON，默认 R=100 mm）：当前 D 轴读数 d₀ 是直线行程。`DDLineType`=Shift：θ₀ = asin(d₀/R)，Δd = R·(sin(θ₀+Δθ) − sinθ₀)；Fixed：θ₀ = atan(d₀/R)，Δd = R·(tan(θ₀+Δθ) − tanθ₀)；Δθ 被 Δd 取代（26662–26678）。
4. XDPY/XDPY1：Δy = −Δy（26680–26683）。
5. 偏差反向开关 `AlnOffsetReverseX/Y/D`（Job 键，vsBaseVisionAlign.cpp:25811–25813）各自取反（26685–26696）。
6. bUseOffset ∧ XYPD ∧ S ∧ N=4：a₀.xy += s⊙m_TempPlatformPos（26698–26710）。
7. 结果 = a₀ + (Δx, Δy, Δθ 或 Δd)，存入 m_pPlatformPos（旧对象先 delete）。

`_ForBendAlign(cOffset)`：Δ 由调用方给（注释“已做过方向判定”，不再乘 s），其余同 1、3、4、5，无第 6 步。`GetAdjustAlignPlatformMovementResults(rX, rY, rD)`：基准 S ? K/2−1 : K−1（不看位置虚拟），做 2、3、4，**不做反向开关**，结果 = a₀ + (Δx·rX, Δy·rY, Δθ·rD)。

`CalculateTempPlatformPos`：仅 i=0；相机非独立轴且 XYPD∧S∧N=4 时 Temp = s⊙(objAxis_0 − Q_0)（23705–23743）。`GetCalculateTempPlatformPos` 再乘一次 s，等于原始轴差 objAxis_0 − Q_0（23745–23759）。

### 11. 产品位置与角度 GetProductPosAngle_*（26957–28412）

分派器在 28938（分片 04）：S 时 N=2/4/6/8/10 → 1v1…5v5。rot(·) = `scLine::GetRotation`，范围 (−180°,180°]。“取向规则 H(a,b | c,d)”：若 |c d| > 1.1·|a b| 则 θ = NormMod180(rot(c→d))∈[0,180)，θ>45 时 θ−=90；否则 θ = SignedNormMod180(rot(a→b))∈[−90,90)。

- 1v1：位置 = P0，角 0。
- 2v2：方式 0/7/8 位置 = (P0+P1)/2；1 → P0；2 → P1；以上角 = rot(P0→P1)（**未归一**）。3：位置 P0、角 = rot(aux0(P1)→aux1(P1))；4：位置 P1、角 = rot(aux0(P0)→aux1(P0))；5/6：位置 = 两条辅助线（aux0→aux1 of P0、of P1）交点，角分别取线 0/线 1；其他 FALSE。
- 3v3：方式 0 位置 = 质心，1/2/3 → P0/P1/P2；角 = H(P0,P1 | P0,P2)。
- 4v4：方式 0–3：位置 = 直线(mid01, mid23) ∩ 直线(mid02, mid13)，角 = H(P0,P1 | P0,P2)。方式 8–11：若 `m_dAlignerWeight == 1.0`（Job `AlignerWeight`）则位置 = 圆所在相机的 aux2（圆心），k 由 `AlignerCirclePos`（0..3，非法按 0）：k=0 H(P0,P1|P0,P2)，k=1 H(P0,P1|P1,P3)，k=2 H(P2,P3|P0,P2)，k=3 H(P2,P3|P1,P3)；否则同方式 0–3。方式 4/5/6/7：位置 = P0/P1/P2/P3，角分别 H(P0,P1|P0,P2)、H(P0,P1|P1,P3)、H(P2,P3|P0,P2)、H(P2,P3|P1,P3)。方式 12 自选点→`GetCenterPointAndAngle`（42043）。
- 5v5（本段到 28412）：方式 0–4 且权重 = 1.0 时：位置 = 圆相机主点（不是 aux2）；k=0：H(P1,P2|P1,P3)；k=1：H(P0,P2|P0,P3)；k=2：H(P0,P1|P0,P3)；k=3：H(P0,P1|P0,P2)；k=4 被写成 bCH0（见缺陷），其他 FALSE。余下分支见分片 04。

### 12. 其他小函数

- `GetTarget/ObjectMarkPlatformDistance`（19365、22743）：要求全 OK；N=2：|P0P1|；S∧N=4：目标 |P2P3|、对象 |P0P1|；S∧N=8：目标 |P4P5|、对象 |P0P1|；其他 FALSE。被 ExecuteAlign 类函数（33693、34626、37087）用于尺寸校验。
- `GetImageCoordPosAfterRotate(n)`：n ∈ [0,10)，平台点 (m_dTargetX[n], m_dTargetY[n]) 经第 2 节转图像存入 m_ImageCoordPos[n]（19419–19437），供 XY+D 画旋转后目标十字（vsXYDVisionAlign.cpp:63785）。
- 轴位/结果 Setter：一律深拷贝、先 delete 旧对象；按下标设置时自动 resize（空槽为 NULL）。`SetObjectPlatformPos(vector)` 只收 `GetPlatformType()==ePlatformXYD` 的元素（其他类型被丢弃，数组变短）；相机轴位一律按 `CPlatformXYAxisPos` 强转拷贝。MultiEx 是二维表 [扩展产品号][位置]，单点设置用当前 e 做第一维。
- `SetAlignExProductIndex`：<0 或 > MaxNum → 置 0。

## 接口与调用关系

本范围调用：
- `ConvertImagePosToCurPlatformPos` 6 参重载→`ConvertImagePosToCurPlatformPosCommon`（37547/37560，分片 04）；`ExecuteDisCorPoint`（16484）；`GetTargetMarkPlatformPosForAlign`（18156）、`GetTargetMarkPlatformPos`（18278，分片 02）；`GetAlginOffset`（40302，分片 05）；`GetCenterPointAndAngle`（42043）；`AlignToolLogRecord`（32250）。
- 库：`sfHomographyProject / sfHomographyInverseProject`（svHomography.h）、`sfInterSectLineLine`、`scLine::Project / GetRotation`、`scAffineRect::SetCornerPoLengthsRotAndSkew`、`vfGetTransformRotateShiftPoint`（vsAlignBase.cpp:109）。

谁调用本范围（grep）：
- `IsAlignFinished / IsAlignSucceed / GetAlignPlatformMovementResults* / GetAdjustAlign…`：vsBaseVisionAlign.cpp:39339–39418 包装后由 vsXYDVisionAlign.cpp 多处（6427、33920、34552、52237、53739、56983、58437、59644、60476 等）和 vsXYDVisionAlign_Ex.cpp:831/3307/4565（折弯）使用。
- `IsAlignPrecisionFinished`：vsXYDVisionAlign.cpp:34956/34967、vsXYDVisionAlign_Liande.cpp:4825/10231。
- `CaculateTargetFixOffset`：vsBaseVisionAlign.cpp:38612/38620、vsXYDVisionAlign.cpp:48441；`GetDefaultTargetFixOffset`：36317、37213。
- `GetObjectMarkPlatformPosForAlign`：25036、33287、34182、35303、36675、vsAlignTool_FVAL.cpp:1093；`GetObjectMarkPlatformPosForCheck`：vsXYDVisionAlignCheck.cpp（2454 起十余处）、DlgVisionRunAlignInfo.cpp:2812/2971。
- `Execute*PlatformPosRestruct / Is*ReConstruct`：18447–18449、21752、33295–33297、33674–33676、34190、34598–34608、35312、36230、36683、37059–37070。
- `ConvertObjectPltfmPtToVirtualPltfmPt`：25793、33346、34240、35537、36734；`CalculateObjectToVirtualMarkOffset / SetObjectMarkToVirtualMarkOffset`：vsBaseVisionAlign.cpp:38502–38534、DlgCalcuVirtualObject*.cpp、vsXYDVisionAlign.cpp:38796。
- `ConvertTarImgPosToObjImgPos…`：vsXYDVisionAlign.cpp 14847、16833、18406、19061、27533… 共十余处；`CalculatePlatformOffset`：vsBaseVisionAlign.cpp:53317；`CalculateTempPlatformPos / GetCalculateTempPlatformPos`：vsXYDVisionAlign.cpp:59325–59684。
- `SetInnerAlignBench`：vsXYDVisionAlign.cpp:33899–34556、52084–52201；`SetAlignExProductIndex`：vsBaseVisionAlign.cpp:38509–38566、vsXYDVisionAlign.cpp:11891 起、标定检查对话框。

## 复刻要点

1. **像素→平台公式**（第 1 节）必须逐项一致：先 Δa = s⊙(a−Q)，再按平台类型清零，B' = B − Δa_xy，P = B' + A·(q−m)（9 点用 H 投影偏移量，分离时目标相机不用 H），角 = 图像角 + φ。逆变换用 A⁻¹/H⁻¹，分离+不读轴时再过相机间 H。
2. **H 方向约定**：XYPD 平台时相机间 H 挂在对象索引、方向对象→目标；其他平台挂在目标索引、方向目标→对象。`CalculatePlatformOffset` 只用 H 的 2×2 线性部分。
3. **XY 类平台的 Mark0 归一**：pos₀ += s⊙(axis₁ − axis₀)，辅助点同步（GetObjectMarkPlatformPos*），只修正 Mark0。
4. **辅助点重构**的直线定义（aux0 = 横边、aux1 = 竖边；2v2 用 45° 阈值判公共边方向），交点失败保持原值；5v5 重构结果压缩写入槽 0..3。
5. **收敛判定**：XY/XYPD/X/Y 只比平台 X/Y；XYD 比产品 D/Y/X；`<=` 含等号；超次数返回“结束”但成功标志可为假——这决定回给 PLC 的是 OK 还是 NG。
6. **目标轴位**：基准取对象最后拍照轴位（分离取 K/2−1），Δ 先乘轴方向符号→D 直线驱动换算（asin/atan 两种）→XDPY 翻 Y→反向开关；Adjust 版本不做反向开关。D 直线驱动公式中 d₀ 用的是当前 D 轴读数（mm）。
7. **目标固定补偿** = (mean(对象点) − mean(R(−θp)·目标点), −θp)，θp 来自 GetAlginOffset 的产品偏差角；目标点先退回到目标标定轴位坐标系。
8. **产品角度**：多处故意不用统一归一（2v2 用原始 (−180,180]，3v3/4v4/5v5 用“1.1 倍边长 + 45° 折返”规则），复刻时角度范围要照搬，否则后续补偿方向会翻转。
9. Job 配置键：`AlignMaxTime`、`AlignerPrecisionType`、`AlignPrecision/X,Y,D`、`AlnOffsetReverseX/Y/D`、`TargetFixOffsetType`、`EnableAlnTargetFixOffset`、`AlignerWeight`、`AlignerCirclePos`、`ProductSizeInfo/ObjectL1…TargetL2`、`PlatInfo/XCType,YCType,DCType,DDType,DDLineType,RLength`。

## 疑点与缺陷

1. **`||` 恒真条件**：19486、23946、23969、24026 写成 `!= SepX || != SepXY`，恒为真，相机独立轴分支是死代码（ConvertTarImgPos…、GetVirtualMarkPltfmPos/EX、GetObjectMarkPlatformPosEX 永远不带相机轴）。
2. **越界检查失效**：`CalculatePlatformOffset` 用 `n < 0 && n >= N`（23766）永不成立；`ConvertTarImgPos…` 允许 nIndex == N（19449），`at(N)` 可能越界抛异常。
3. **转换失败仍置 OK**：GetObjectMarkPlatformPos* 忽略换算返回值，`m_vbOK[i]=TRUE`（21478、21602、21701），后续 IsAllMarkPlatformPosOK 检不出。
4. **多标定扩展下 9 点 H 被跳过**：基础换算用 `nIndex < N/2` 判对象相机（24794），nIndex 已含 N·e，e>0 时对象相机被当成目标相机。
5. **5v5 圆位置 4 写错**：GetProductPosAngle_5VS5 中 `case 4: bCH0_Auxiliary = TRUE`（28216–28218），bCH4 分支（28459 起）不可达。
6. **5 Mark 虚拟对象方向不一致**：计算偏移用 CH2→CH3（24388），回放用 CH3→CH2（24579），θ 差 180°，再叠加“按 x/y 分量定符号”（24279、24284）的规则，只有在 CH3 位于 CH2 左侧时两者才自洽。一般情况下 offX 的符号依赖 cosθ>0，Mark 连线接近竖直或反向时会翻号。
7. **对象 2v2 重构**判方向读的是成员 `m_ObjectMarkPlatformPos`（22833），不是入参 vcpObjectPos；其他调用者传入别的向量时方向判断可能不对。对象 5v5 的 k=3 分支多打一遍“修正后”日志（23501–23505）。
8. **指针比较**：`pObjectPlatformAxisPos.at(1) != at(0)`（21500 等）比较的是指针，恒真；数值相同时偏移为 0，结果无害。
9. **NULL 解引用风险**：ForDmCode/ForProduct 把目标轴位数组 resize 到 N（25018–25021、25456–25459），不足部分是 NULL，随后 `pTargetPlatformAxisPos.at(i)->m_dPosX` 会崩；对象轴位下标 K/2−1、K/4−1 等在 K 小时可为负。
10. **浮点相等**：`m_dAlignerWeight == 1.0`（27537、28188）。
11. **头文件注释与实现互换**：vsBaseAlignTool.h:971–972 说 ForProduct“用二维码作中介”、ForDmCode“用产品作中介”，实现正好相反（日志 25276、26356 可证）。
12. **GetDefaultTargetFixOffset**：对象侧按 `m_PlatformCalibType` 决定用不用 H，目标侧按 `CalibTargetMarkPatternMode==eDmCodeCalib` 决定，非二维码时用 A 拼出的 3×3 与 2×2 计算重复；图像尺寸取 `m_ImageSizes[0]/[N/2]` 不随扩展产品号。
13. **SetObjectPlatformPos(vector)** 丢弃非 XYD 类型元素，数组长度会与 N 不一致；`SetObjectMarkToVirtualMarkOffset` 同一下标写两遍。
14. **XYPD“方式1”**（26270–26301）：`if (1)` 恒走第一支，m_ProductOffsetXYPD 与主产品偏差输入相同，else 分支（用 m_dTargetX/Y）是死代码。
15. 大段注释代码：19875–20016（靶标虚拟平台偏移）、21997–22741（旧检测函数）、24105–24187、27366–27441（4v4 对角线中心旧算法）均为死代码。
16. `scAffineRect` 的 skew 语义未见源码，第 6 节的 Py 方向按 Cognex 约定推断，复刻前应用实际 DLL 或日志里的“对象1234坐标(虚拟)”数值核对一次。
