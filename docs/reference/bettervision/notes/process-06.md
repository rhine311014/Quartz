# process-06 对位检查模式：产品尺寸 / 角度复核（vsXYDVisionAlignCheck.cpp，全文 1–6725 行）

> 源文件：`VisionASM10/vsXYDVisionAlignCheck.cpp`（UTF-8 BOM，6725 行，已逐段全部读完）。文件头注释自称"检查模式"（:1-2）。
> 本文件只做"拍完照以后，用各 Mark 的平台坐标算出产品边长/夹角，与示教标准值比对"，**不直接收发 PLC**；
> 返回 FALSE 时由调用它的指令函数（FTGT / FOBJ / FACO / FALG / FALP / FGLU …）回 NG。

## 覆盖清单

| 类::函数 / 符号 | 起止行 | 一句话作用 |
|---|---|---|
| `#include` 段（stdafx / VisionASM / vsXYDVisionAlign / svXMLConfigurator / DlgSearchFailWarning / VisionASMDlg / `<algorithm>`） | 1–12 | 头文件；本文件不定义宏、全局表或结构体 |
| `vcXYDVisionAlign::CheckTargetDistance()` | 14–2336 | 目标 Mark 两两距离检查：输入模式记标准值，检查模式按阈值判定，NG 设 2025 |
| └ 已注释掉的旧"分离 10 位置"分支 `//case 10:` | 1708–2010 | 死代码（只按 5..8 取 4 点，不处理圆辅助点），被 2012 起的新 case 10 取代 |
| `vcXYDVisionAlign::CheckObjectDistance()` | 2338–4629 | 对象 Mark 距离检查，逻辑与目标版镜像，NG 设 2024 |
| └ 已注释掉的旧"分离 10 位置"分支 `//case 10:` | 4014–4305 | 死代码 |
| `vcXYDVisionAlign::CheckTargetAngle()` | 4631–5476 | 4V4 / 5V5 目标四边形相邻边夹角检查；**首行 `return TRUE;`（:4634），整个函数体不可达** |
| `vcXYDVisionAlign::CheckObjectAngle()` | 5478–6310 | 对象版夹角检查；同样首行 `return TRUE;`（:5481） |
| `vcXYDVisionAlign::CheckTargetAngle_TwoPosition()` | 6313–6501 | 2 位置（或分离 4 位置）上料场景目标连线绝对方向检查；首行 `return TRUE;`（:6316） |
| `vcXYDVisionAlign::CheckObjectAngle_TwoPosition()` | 6504–6699 | 对象版连线方向检查；首行 `return TRUE;`（:6507） |
| `vcXYDVisionAlign::CheckDistanceAndAngle(int nType)` | 6702–6725 | 尺寸检查封装：只调距离检查、恒返回 TRUE；**全工程无调用者** |

文件内引用、定义在别处的符号（便于复刻时查）：`TARGETSIZEMAXNUM = OBJECTSIZEMAXNUM = 6`（vsBaseVisionAlign.h:123-124）；`SizeCheckStatus{eSCSUnCheck=0, eSCSCheckOK=1, eSCSCheckNG=2}`（vsBaseVisionAlign.h:171-176）；`AlignerTargetSizeInfo / AlignerTargetAngleInfo / AlignerObjectSizeInfo / AlignerObjectAngleInfo`（vsBaseVisionAlign.h:613-682，每个都是 6 元的 `m_vd*` 值数组加 `m_vnCheckStatus` 状态数组）；`CAlignCheckInfo`（vsAlignTool10/Include/vsAlignToolParam.h:738-812）。

## 工作原理

### 1. 这些检查在指令流程里的位置

距离检查是"搜完 Mark、存完结果以后，回复 PLC 之前"的一道关。调用点（函数名都是 `vcXYDVisionAlign::` 下的成员）：

| PLC 指令 / 函数 | 调用的检查（行号） | 失败后调用方做什么 |
|---|---|---|
| FTGT `OnSerialCameraAlignerTargetSearchExFTGT` | TargetDistance 14926、TargetAngle 14936、TargetAngle_TwoPosition 14946（仅 nPosNum==2） | 距离 NG：无条件 `ReportTargetSearchResultFTGT(FALSE)`（14928），弹出"目标长度超限"提示，返回 FALSE；角度 NG：只在 `m_bTargetSearchTest` 为真时回复 |
| FTGC `…CandidateExFTGC` | 16914 / 16925 / 16937 | 同 FTGT |
| FCNO（两份实现） | 19158/19194、19843/19879 | — |
| FOBJ `OnSerialCameraAlignerObjectSearchExFOBJ` | ObjectDistance 20825 | 只在 `m_bObjectSearchTest` 时 `ReportObjectSearchResult(FALSE)`，否则只返回 FALSE（20827） |
| FOBC | 22379/22380/22392/22393/22405 | — |
| FTOC | 25669/25683/25707/25721 | — |
| FCNT（两份） | 28455、29368 | — |
| FGTW | 33290/33311 | — |
| FACO `OnlineAlignExFACO` | 依次：ObjectDistance 34415 → ObjectAngle 34426 → ObjectAngle_2P 34435 → TargetDistance 34446 → TargetAngle 34455 → TargetAngle_2P 34465（仅 2 位置） | 任一 NG 就 `ReportAlignResultFACO(…, FALSE)` 返回；整段只在 `!m_bIsExecuteFixTargetCheck` 时执行（34412） |
| FACO 搜后对位 `OnlineAlignExFACOAfterSearch` | 33813/33826/33837 | — |
| FALP / 多拾取 FALP | 51019 / 56032 | — |
| FALG `OnlineAlignExFALG` | 55412/55422/55432/55440 | — |
| FAAC `OnlineAlignExFAAC` | 5967 / 6026 | — |
| FMCO | 67474/67488/67522/67565/67579 | — |
| FGLU `OnlineProductGlueFGLU` | 70194/70230 | — |
| 联得版（vsXYDVisionAlign_Liande.cpp） | FOBC 1776…、FTGC 3157…、FACO 4274…4328、FALP 7475、多 FALP 8171、FACO 搜后 10009… | 同上 |

开关 `optionInfo.m_bExeTargetCheckModeWhenAlign / m_bExeObjectCheckModeWhenAlign`（平台选项）：为假时检查在搜索指令（FTGT/FOBJ…）里做；为真时搜索指令跳过，改在对位指令里做（联得版 FACO 4274/4308 用 `if (开关 && !Check…())`）。主版 FACO 34415 起不看开关，无条件做。

失败时 PLC 实际看到的是**通用 NG**，不是专门的尺寸码。以 FTGT 为例：`PackRePlcTargetSearchFTGT` 往结果寄存器写 `bResult ? 0 : -1`（CommProtocolXYDFast.cpp:21234 和 21258）。本文件设置的 2024–2027 错误码只用于界面、日志和错误信息表（VisionAlignErrCode.h:55-58，:291-294）。

### 2. 距离检查的公共流程（CheckTargetDistance :14-132，CheckObjectDistance :2338-2443）

1. `SetErrCodeType(eOK)`；`CheckProductIsSafe()` 失败就返回 FALSE（:16-21 / :2340-2348）。该函数（vsXYDVisionAlign.cpp:71333）会检查产品索引越界、产品数据为空、对位参数为空，对应错误码 eProductIndexIsOutRange / eProductDataIsNull / eAlignParamIsNull。
2. 取当前产品 `pCurProductData`，以及对位工具里的参数副本 `pAlignerParam = m_pAlignerTool->GetProductAlignerParam()`。两份都要回写（:27-45）。还要取一份 `m_CurPosSet = GetAlignPosSet()`，后面"自选点"会用（:45 / :2364）。
3. 取 `CPlatformOptionInfo` 和 `SysPlatformInfo`；`nPosNum = GetPosNum()`（:59-65）。
4. 本次结果数组 6 个元素全部清零，状态全部置 `eSCSUnCheck`（:70-74 / :2387-2391）。
5. 选扩展产品号：目标看 `m_bTargetSearchExProduct`，对象看 `m_bObjectSearchExProduct`；为真时取 `m_pAlignerTool->GetAlignExProductIndex()`，否则取 0。然后 `checkInfo = GetAlignCheckInfo(nExProductIdx)` 得到一份**拷贝**（:76-81 / :2393-2398）。
6. **强制检查模式**：若 `m_pSystempOptionConfig->m_bCheckModeOnly`，就把拷贝改成 `m_nCheckMode=1`、`m_bCheckTargetAndObjectDis=TRUE`、`m_bCheckTargetDis=TRUE`（对象版改 `m_bCheckObjectDis`）（:83-88 / :2401-2406）。见第 3 节。
7. 两个开关有一个为假（`!m_bCheckTargetAndObjectDis || !m_bCheckTargetDis`）就返回 TRUE，即不检查、算通过（:90-93 / :2408-2411）。
8. **全部点到齐才检查**：按位置集合调用 `m_mpTargetMarkImagePos.IsAllMarkImagePosOK(vTempPos)`（:96-132 / :2414-2443）。
   - 目标：分离时位置集合为 `{N/2 … N-1}`，不分离时为 `{0 … N-1}`。
   - 对象：分离时为 `{0 … N/2-1}`，不分离时为 `{0 … N-1}`。
   - 先往 `D:\VisionASMLog\ResetMarkImgLog_Platfrom%d.txt` 写一行"目标检查模式进入：检查计算位置：…"（这些位置号直接连写，中间没有分隔符）。若有任一位置 `m_vbOK` 为假，再写"目标点未全部拍照完成，不执行检查"，并**返回 TRUE（视为通过）**（:126-130 / :2438-2442）。`IsAllMarkImagePosOK(vector)` 只检查列出位置的 `m_vbOK`（vsBaseAlignTool.cpp:136-144）。
9. 按 `m_bTargetObjectCamSeparate`（目标对象相机是否分离）和 `nPosNum` 进 switch。在 case 里调用 `m_pAlignerTool->GetTargetMarkPlatformPosForCheck()`（对象版是 `GetObjectMarkPlatformPosForCheck()`），拿到各 Mark 的**平台坐标**。该函数会把所有 Mark 的图像坐标按当前轴位重新换算成平台坐标；分离并且由平台移动目标时，还会归一化到标定基准轴位（vsBaseAlignTool.cpp:18359 起），单位是 mm。
10. 不在下表里的 `nPosNum` 走 `default`，最后 `return TRUE`（:1056-1062、:2326-2335 / :3380-3386、:4618-4628）。这时既不检查，也不更新 `New*Dis`。

### 3. `m_bCheckModeOnly`："仅检查模式"被写死为开（跨文件，影响实际行为）

- SystemOptionConfig.cpp:872-876：只要 Config.xml 里有 `CheckModeOnly` 节点，读出的值一律被丢掉，直接置 `m_bCheckModeOnly = TRUE`（注释写着"20250325 wm 默认检查模式打开"）。:1857-1858 保存时无条件写 `TRUE`（"不可关闭"）。缺省构造值是 FALSE（:166）。
- 后果有三：
  - **输入（示教）模式在运行时到不了**：只要第 2 节的距离检查真正执行，就一定按检查模式比对。
  - 强制改过的开关在 `New*Dis` 回写时随拷贝一起写进 Job.xml，所以 Job.xml 里会出现 `CheckTargetAndObjectDis=1 / CheckMode=1 / CheckTargetDis=1`。
  - 标准值和阈值的缺省都是 0.01（vsAlignToolParam.cpp:53-68）。没改过它们的产品第一次检查必然 NG。
- 现场证据：
  - `Bin/x64/VSConfig/Config.xml` 中 `CheckModeOnly=1`。
  - 30 份 Job.xml 都只有一个 `CheckInfo_0`。其中 27 份全为缺省（开关 0、阈值 0.01）。3 份（含 WS0/001、WS1/001）为 `1/1/1`、`TargetDisThreshold=ObjectDisThreshold=200`，标准值仍是 0.01，`NewTargetDis0≈28.6`、`NewObjectDis0≈46.0`。也就是说现场用"阈值 200 mm"把检查实际**废掉**了。
  - `VSLog/WS0/AlignProcess/ProductSize.txt` 的前 3 条目标记录是阈值 0.010、`结果01 R:0`（如 01_30 14:59:41 那条，D=45.407），之后全部是阈值 200、R:1。

### 4. 位置映射与距离公式

记号：P_k 为位置 k（0 起）的 Mark 平台坐标 (X,Y)，|P_aP_b| = √((x_a−x_b)²+(y_a−y_b)²)（`sc2Vector::Distance`，svVector.h:62）。结果写进 d[0..3]，标准值槽位依次是 `m_dTargetDis0..3`（对象为 `m_dObjectDis0..3`），4、5 两个槽恒为 0。

"矩形 4 点 [a,b,c,d]"的约定（a 左上、b 右上、c 左下、d 右下）：
**d0=|ab|，d1=|cd|，d2=|ac|，d3=|bd|。**
三点 [a,b,c] 的约定：**d0=|ab|，d1=|ac|，d2=|bc|。**

| 侧 | 分离? | nPosNum | 用到的位置 | 公式 | 行号 |
|---|---|---|---|---|---|
| 目标 | 否 | 2 | P0,P1 | d0=\|P0P1\| | 139-268 |
| 目标 | 否 | 3 | P0,P1,P2 | 三点 | 270-442 |
| 目标 | 否 | 4 | P0..P3 | 矩形 [0,1,2,3]，支持 19/20 | 444-746 |
| 目标 | 否 | 5 | **只用 P0..P3**（P4 不参与） | 同上 | 747-1054 |
| 目标 | 是 | 4 | P2,P3 | d0=\|P2P3\| | 1069-1197 |
| 目标 | 是 | 6 | P3,P4,P5 | 三点 | 1199-1374 |
| 目标 | 是 | 8 | P4..P7 | 矩形 [4,5,6,7]，支持自选点置零和 19/20 | 1376-1707 |
| 目标 | 是 | 10 | P5..P9 去掉圆辅助点 | 见第 7 节 | 2012-2324 |
| 对象 | 否 | 2 / 3 / 4 / 5 | 同目标不分离（5 位置同样只用 P0..P3） | — | 2451-2579 / 2581-2759 / 2761-3069 / 3070-3378 |
| 对象 | 是 | 4 | P0,P1 | d0=\|P0P1\| | 3394-3520 |
| 对象 | 是 | 6 | P0,P1,P2 | 三点 | 3522-3693 |
| 对象 | 是 | 8 | P0..P3 | 矩形，支持自选点置零和 19/20 | 3695-4013 |
| 对象 | 是 | 10 | P0..P4 去掉圆辅助点 | 见第 7 节 | 4307-4616 |

### 5. 输入模式与检查模式（每个 case 的固定骨架）

以目标 nPosNum=2 为例（:141-267），其他 case 只是变量个数不同：

1. 算出 d[]，写进 `checkInfo.m_dNewTargetDis0..5`（没用到的写 0）。然后进 `m_csAlignCheckInfo` 临界区，把 checkInfo 同时 `SetAlignCheckInfo` 到产品数据和对位工具参数两处，再 `SaveProductDataInfo(nCurProductIndex)`（:154-166）。`SaveProductDataInfo` 会**整份重建并写盘 Job.xml**（vsBaseVisionAlign.cpp:25561 起），检查信息存在 `AlignCheckInfo/CheckInfo_n` 下（:25707-25784）。也就是说**每次检查都写一次盘**。
2. `m_nCheckMode == 0`，即**输入模式（示教）**：
   - 把 d[] 直接当标准值写进 `m_dTargetDis0..5`，再写回、存盘一次（同一次调用里第二次写盘），然后发 `PostMessageUpdateAlignerTargetStdSizeInfo()`。
   - 界面值 `m_vdTargetSize[i]=d[i]`，状态为 `eSCSUnCheck`，发 `PostMessageUpdateAlignerTargetSizeInfo()`。
   - 写日志，日志里的结果固定写 `TRUE`，函数**返回 TRUE**（:169-216）。
   - 结论：输入模式不可能 NG，每来一件就重新示教一次。
3. 否则是**检查模式**：
   - 对每条边判 `OK_i = |d_i − Std_i| ≤ Threshold`。比较是**含等号**的，阈值只有一个（目标 `m_dTargetDisThreshold`，对象 `m_dObjectDisThreshold`），所有边共用，单位 mm，没有相对百分比（:222）。
   - 每条边的状态写成 OK 或 NG，然后刷新界面。全部 OK 返回 TRUE；否则 `SetErrCodeType(eTargetProductSizeWarn=2025)`（对象为 `eObjectProductSizeWarn=2024`）并返回 FALSE（:248-265）。
   - 注意：日志在判定**之前**写，NG 也会落日志。
4. 输入模式和检查模式都不对标准值做任何取整，只有日志按 `%.3f` 打印。

### 6. 局部检查索引 19 / 20（及 23 / 24）

- `m_nCheckTargetDistanceIndex` 和 `m_nCheckObjectDistanceIndex` 是基类成员（vsBaseVisionAlign.h:1634-1635，注释为"6 相机 8 位置；目标 2 相机 4 位置"）。由 FTGT 和 FOBJ 的入口按指令里的位置参数设置，指令结束时清 0：
  - 目标：`OnlineAlnTargetSearchExFTGT`，vsXYDVisionAlign.cpp:14113、14131-14135、14288-14340。
  - 对象：`OnlineAlnObjectSearchExFOBJ`，:20049、20180-20233。
- 位置参数含义：
  - 位置参数 19：只拍"前半对"。目标拍位置 `N/2 … N/2+N/4−1`，对象拍位置 `0 … N/4−1`。
  - 位置参数 20：只拍"后半对"。
  - 注释写的是"针对联得 2 对 4 项目"。
- 在矩形类 case（不分离 4/5、分离 8）的检查模式下：
  - 索引 19 只判 d0（上边），NG 时只把状态 [0] 置 NG。
  - 索引 20 只判 d1（下边）。
  - 其余情况 4 条边全判。
  - 日志里把未参与的点和边一律打印成 0.000（:559-645 等）。
  - 输入模式不区分索引，4 条边全部示教。
- 23 / 24 分支（:646、:954、:2969、:3278）会把 4 个状态全置 OK 并返回 TRUE。但全工程**没有任何地方给这两个成员赋 23 或 24**（grep 结果只有 0、19、20），所以是死分支。另外目标函数里这个分支判断的是 `m_nCheckObjectDistanceIndex`，属于抄错的变量。
- 和第 2 节第 8 步的关系：19/20 只拍半边，另外半边的 `m_vbOK` 要由上一条指令留下来才算"点到齐"。否则在第 8 步就已经"不执行检查、返回 TRUE"，到不了 19/20 分支。

### 7. 4V4 自选点、5V5 圆辅助点

- **自选点置零**（分离 8 位置，目标 :1401-1428，对象 :3721-3747）：条件是 `pAlignerParam->GetAligner4Vs4Type() == eAlignerPos1234_Custom(12)`，并且目标侧 `m_CurPosSet.m_bOnlyUsedTarget`（对象侧 `m_bOnlyUsedObject`）为 TRUE。对每个未启用的位置 k（`m_EnableTargetPos[k]` 为假），把与它相关的边置 0：
  - k=0 时 d0、d2 置 0；
  - k=1 时 d0、d3 置 0；
  - k=2 时 d1、d2 置 0；
  - k=3 时 d1、d3 置 0。
  - 置 0 发生在写 `New*Dis` 之前，所以示教值和检查值里这些边都是 0。
- **5V5 圆辅助点**（分离 10 位置，目标 :2035-2145，对象 :4331-4441）：先调用 `GetAligner5Vs5Type()`，但返回值被丢弃。再用 `c = GetAlignerCirclePos()` 指定哪个点是"圆辅助点"，取值 0..4。去掉第 c 个点后，剩下 4 点**按原序**排成矩形 [a,b,c',d]，再套第 4 节的矩形公式。源码 ASCII 图（:2069-2075 等）中 0、1、2、3 号边依次是上边、右边、下边、左边。
  - 例：c=0 → [1,2,3,4]：d0=|P1P2|，d1=|P3P4|，d2=|P1P3|，d3=|P2P4|。
  - c=3 → [0,1,2,4]：d0=|P0P1|，d1=|P2P4|，d2=|P0P2|，d3=|P1P4|。
  - c 不在 0..4 时，d[] 未初始化（见缺陷）。
  - 这里的下标是 vMark 的下标。目标侧 vMark[i] 对应位置 5+i，对象侧 vMark[i] 对应位置 i。

### 8. 角度检查（CheckTargetAngle / CheckObjectAngle，已整体屏蔽）

"20231221 wm 屏蔽 2v2 角度检查"，所以 4 个角度函数首行就 `return TRUE`（:4634、:5481、:6316、:6507）。下面这些是不可达代码描述的原设计，仅供参考：

- 适用范围：
  - 目标：不分离 4（:4747-4939）；分离 8，取 P4..P7（:4955-5143）；分离 10，取 P5..P9 并去掉圆辅助点（:5145-5463）。
  - 对象：不分离 4（:5557-5752）；分离 8，取 P0..P3（:5768-5961）；分离 10（:5963-6297）。
- 对矩形 [a,b,c,d]，先取四个方向角：α0=∠(b−a)，α1=∠(d−b)，α2=∠(d−c)，α3=∠(c−a)。∠ 是 `sc2Vector::Angle`，即 atan2 的弧度值。
- 再算 θ_k = Norm_deg(α_k − α_{(k+1) mod 4})。`scDegree::SignedNorm` 把角度规范到 [−180°,180°)（svAngle.h:93）。理想矩形下 θ ≈ (−90, 90, −90, 90)，因为 α2 是 c→d 的方向。
- 判定：|θ_k − Std_k| ≤ `m_dTargetAngleThreshold`（度）。NG 时目标设 2027，对象设 2026。
- 目标角度版有"点到齐"判断（:4704-4739），对象角度版没有。
- **两位置版**（:6313-6501、:6504-6699）：
  - 只在 `(nPosNum==2 且不分离) 或 (nPosNum==4 且分离)`，并且非拾取（`!m_bPlatformPick`）、非点胶（`!m_bPlatformGlue`）时才生效，否则直接返回 TRUE（:6335-6342）。
  - 取连线绝对方向 θ = Norm_deg(∠(P1−P0))。分离 4 位置时目标用 P2→P3（:6377-6392），对象版恒用 P0→P1（:6568-6575）。
  - 与 `m_dTargetAngle0`（对象为 `m_dObjectAngle0`）比较，阈值同上。

### 9. 数据结构与持久化

`CAlignCheckInfo`（vsAlignToolParam.h:738-812），缺省值见 vsAlignToolParam.cpp:47-117：

| 字段 | 含义 | 缺省 | Job.xml 键（`AlignParam/AlignCheckInfo/CheckInfo_<扩展号>/…`） |
|---|---|---|---|
| m_bCheckTargetAndObjectDis | 总开关 | FALSE | CheckTargetAndObjectDis |
| m_nCheckMode | 0=输入（示教），1=检查 | 0 | CheckMode |
| m_bCheckTargetDis / m_bCheckObjectDis | 目标 / 对象距离开关 | FALSE | CheckTargetDis / CheckObjectDis |
| m_dTargetDisThreshold / m_dObjectDisThreshold | 允许偏差（mm，含等号） | 0.01 | TargetDisThreshold / ObjectDisThreshold |
| m_dTargetDis0..5 / m_dObjectDis0..5 | 标准边长 | 0.01 | TargetDis0..5 / ObjectDis0..5 |
| m_dNewTargetDis0..5 / m_dNewObjectDis0..5 | 最近一次实测边长（20231221 新增） | 0.01 | NewTargetDis0..5 / NewObjectDis0..5 |
| m_bCheckTargetAngle / m_bCheckObjectAngle | 角度开关 | FALSE | CheckTargetAngle / CheckObjectAngle |
| m_d{Target,Object}AngleThreshold、m_d{Target,Object}Angle0..5 | 角度阈值和标准角度（度） | 0.01 | TargetAngleThreshold、TargetAngle0..5 等 |
| m_dMaxTargetAngle | 未使用 | 0.01 | — |

写盘见 vsBaseVisionAlign.cpp:25704-25784，读盘见 :21376 起。同层还有 `MultiCalibExtensionMaxNum`。

### 10. 日志

- **产品尺寸日志** `m_strProductSizeData = <AlignProcess>\ProductSize.txt`（vsBaseVisionAlign.cpp:28218 等），GBK 编码，行首时间戳格式为 `[MM_DD_HH_MM_SS_mmm]`。一行的字段依次是：
  - `目标产品尺寸信息 模式:%d,`
  - `平台0 X:%.3f Y:%.3f,…`
  - `最大距离差值 D:%.3f,`
  - `输入模式01 D:%.3f,`（标准值）
  - `检查模式01 D:%.3f,`（实测值）
  - `结果01 R:%d,`
  - 各 case 的标签不同：分离时为"目标2/目标3""输入23"之类；对象侧为"对象0""输入01"之类。
- **"点未齐"日志**：`D:\VisionASMLog\ResetMarkImgLog_Platfrom%d.txt`，盘符写死。
- 现场统计：
  - WS0：413 条，其中目标 180、对象 233；目标边长 28.6–46.1 mm，对象 8.26–46.15 mm。有 235 对相邻记录间隔不到 200 ms，而且坐标完全相同，对应 FOBJ 先查一次对象，紧接着 FACO 再查一次对象和目标。
  - WS1：103 条，全部 R:1。

## 接口与调用关系

**本范围调用了：**
- vsXYDVisionAlign.cpp:71333 `CheckProductIsSafe`。
- vsAlignTool10/vsBaseAlignTool.cpp:18359 `GetTargetMarkPlatformPosForCheck`，:21662 `GetObjectMarkPlatformPosForCheck`。
- vsBaseAlignTool.cpp:136 `CMarkImagePos::IsAllMarkImagePosOK(vector<int>)`。
- `CAlignerParam::GetAlignCheckInfo / SetAlignCheckInfo / GetAlignPosSet / GetAligner4Vs4Type / GetAligner5Vs5Type / GetAlignerCirclePos`（vsAlignTool10）。
- vsBaseVisionAlign.cpp:25561 `SaveProductDataInfo`。
- `VisionAlignLogRecord`。
- `PostMessageUpdateAligner{Target,Object}{Std,}{Size,Angle}Info`，用于界面刷新。
- `GetPlatformOptionInfo / GetSysPlatformInfo / GetPosNum`。
- `SetErrCodeType`。
- `sc2Vector::Distance / Angle`，`scDegree::SignedNorm`（Include/svVector.h:62，svAngle.h:93）。

**谁调用本范围**：见第 1 节的表。另外，界面 `DlgVisionRunAlignInfo.cpp` 有一套平行实现，自己调用 `Get*MarkPlatformPosForCheck` 来显示边长（:854、:2812-2971）。`CheckDistanceAndAngle` 没有任何调用者。

## 复刻要点

1. **检查点在流程里的位置**：在搜索指令（FTGT/FOBJ…）的"搜索成功、存结果之后，回复之前"做，或者在 FACO 等对位指令计算补偿之后、回复之前做，顺序是"对象尺寸 → 对象角度 → 目标尺寸 → 目标角度"。由 `m_bExe{Target,Object}CheckModeWhenAlign` 决定放在搜索时还是对位时。NG 时 PLC 只看到通用 NG：结果寄存器写 `-1`，按 `PackPlcParam` 的倍率编码。没有专门的尺寸码。
2. **公式要逐字一致**：
   - 边的编号顺序：2 点为 [01]；3 点为 [01, 02, 12]；4 点为 [01, 23, 02, 13]。
   - 分离时目标点从 N/2 起编号，对象点从 0 起编号。
   - 不分离 5 位置只用前 4 点。
   - 5V5 去掉圆辅助点以后，剩下 4 点按原顺序排成矩形。
   - 判据是 `|d−Std| ≤ Thr`，含等号，阈值是绝对值、单位 mm，所有边共用一个阈值，不做取整。
3. **"点未到齐"算通过**：分离时检查对应半区的全部 OK 标志，不分离时检查全部 OK 标志；只要有一个不 OK，就跳过检查并返回 TRUE。`nPosNum` 不在支持表里也返回 TRUE。
4. **输入模式等于每件重新示教**：示教时把实测值写成标准值，结果恒为 OK。检查模式只比对，不改标准值，但每次都会更新 `New*Dis` 并持久化。Quartz 可以只在值变化时落盘，或者异步落盘，但 Job 里必须保留 `NewTargetDis*` 这类键，保证兼容。
5. **兼容 `CheckModeOnly` 强制开**：现场 Config.xml 里是 1，并且被代码锁死。要复刻同样的实际行为，就得按"检查模式"运行，阈值、标准值读 Job.xml。现场靠阈值 200 规避误判；导入 BetterVision 配置时必须原样读这些值，否则缺省 0.01 会让首件就 NG。
6. **19/20 局部检查**：只判上边 d0 或下边 d1。23/24 无效。指令结束要把索引清 0。
7. **角度检查目前全部禁用**：复刻时也要默认禁用，以保持与现场一致；如果做成可选，要保留 θ 的定义方式和规范化区间 [−180,180)。
8. 每次检查开始时，把界面用的 6 元数组清 0、状态置"未检"；检查完才发界面刷新消息。

## 疑点与缺陷

1. **错误码漏设**：以下检查模式 NG 分支返回 FALSE，却没有 `SetErrCodeType(eTargetProductSizeWarn/eObjectProductSizeWarn)`，错误码停在 eOK：
   - 目标不分离 4 位置的 19 / 20 / 全判三个分支（:586-593、:630-637、:735-740）；
   - 目标分离 8 位置的 19 / 20 分支（:1556-1562、:1599-1605）；
   - 对象分离 8 位置的 19 / 20 分支（:3867-3873、:3909-3915）。
   - 同类的其他分支都设置了。
2. **未初始化**：分离 10 位置时，如果 `GetAlignerCirclePos()` 不在 0..4，d[]（和角度版的 dAngle[]）没有被赋值，就拿去比较、写盘（:2044-2145、:4340-4441）。
3. **23/24 是死分支**，而且目标函数里判断的是对象索引（:646、:954）。
4. **漏 break**：`CheckObjectDistance` 分离 case 10 末尾没有 `break`（:4616-4618），会落入 default。因为前面已经都 return，所以没有危害。
5. **CheckObjectAngle 抄错**（已屏蔽）：
   - 不分离 4 位置的判定用了 `m_dObjectDisThreshold`，而不是角度阈值（:5664-5667）；日志打印的是 `m_dObjectDis0..3`（:5685-5688）。
   - 状态写进了 `m_AlignerObjectSizeInfo`，而不是 Angle 结构（:5615-5618、:5703-5734、:5822-5825、:5911-5942、:6158-6161、:6247-6278、:6601-6604）。
   - TwoPosition 版的日志打印的是 Dis0（:6463、:6657）。
6. **CheckDistanceAndAngle**：注释写 nType=1 是"目标"，实际同时调了目标和对象检查（:6711-6715）；返回值恒为 TRUE；没有调用者。
7. **日志格式错误**：
   - `结果23 D:%.3f` 用来打印 BOOL，属于未定义行为，会输出乱值（:1171）。
   - `X:%f` 未限制位数（:2887、:3196）。
   - 写成了 `Y%.3f`、`结果02: R%d`、`输入12: D%.3f`、`检查23: D%.3f`、`结果 R64-45:%d`（:567、:683、:3597、:3948、:5039 等）。
   - 部分行缺少末尾逗号（:1582、:2938）。
   - 分离 10 位置的日志标签写成"目标4..7"，只打印了 4 个点（:2198 等），实际用的是 P5..P9。
8. **每次检查都整份重写 Job.xml**，输入模式下还写两次。这会带来性能和磨损问题，强制检查模式下更是每件必写。
9. **默认值陷阱**：`CheckModeOnly` 被锁成 TRUE，而标准值和阈值缺省都是 0.01，导致首件必然 NG（ProductSize.txt 首 3 条可证）。
10. `GetAligner5Vs5Type()` 的返回值被丢弃（:2035、:4331、:5169、:5987）。
11. 不分离 5 位置时，第 5 点不参与尺寸检查，这一点可能是有意的（如圆辅助点），但没有注释说明。
12. "点未齐"日志的盘符和路径写死在 D 盘，文件名还拼错成 "Platfrom"（:24、:2343）。
13. 4 个角度函数在 `return TRUE` 之后的代码里，部分写法与距离版不一致：
    - `CheckTargetAngle` 和 `CheckObjectAngle` 用 `sysPlatformInfo.m_nPositionNum`（:4681、:5526），而距离版用 `GetPosNum()`；
    - TwoPosition 版的 for 循环按 `OBJECTSIZEMAXNUM` 清空目标数组（:6349），两常量都等于 6，所以没有影响。
    - 如果日后解除屏蔽，这些都要先修正。
14. 输入模式下，目标界面状态数组只把用到的槽置为 UnCheck；函数开头已经全部清零，所以结果一致，属于冗余代码。
