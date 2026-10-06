# comm-CommProtocolXYDFast-05 PLC 通信协议（结果回写打包、握手、字/双字转换、点胶/二维码寄存器）（第 5/6 段，39956–48979）

源文件：`VisionASM10/CommProtocolXYDFast.cpp`（UTF-8 BOM）。本段 9024 行全部读完：除去大段被注释掉的平台分支（XYPD/XD/XY/X/XDPY/XDPY1/YD），有效代码集中在“回写视觉结果到 PLC 寄存器”的 Pack 函数上。段首 39956 落在上一段函数 `PackRePlcAlignResultInfoFALPAxisPos`（39338 起）的单字分支中间，段尾 48979 落在 `PackRePlcTargetSearchFTGT_ALG_ACO`（48801–49609）的双字分支中间，续读部分归第 6 段。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFALPAxisPos（尾部） | 39338–40059（本段 39956–40059） | 单字分支的 XY1Y2/X1X2Y/default 轴位打包，3 个值以**双字**写入 `base+0026` |
| CCommProtocolXYDFast::PackRePlcAlignResultNumberInfoFALP | 40061–40138 | FALP“最后一拾/空盘”结果码写入指令寄存器 |
| CCommProtocolXYDFast::PackRePlcAlignResultNumberInfoFALPAxisPos | 40140–40860 | FALP 轴位写入 MOVE_POS_X（nResultNumber≠1 时不做中间平台换算） |
| CCommProtocolXYDFast::PackRePlcProductInspectFINS | 40863–40917 | FINS 检测结果回写（指令码+结果码） |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFWEL | 40920–40976 | 焊接 FWEL 结果回写 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFWELAxisPos | 40978–41044 | 焊接偏差 platOffset 写到 MOVE_POS_X+6 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFSOL | 41045–41101 | FSOL 结果回写（与 FWEL 同构） |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFSOLAxisPos | 41103–41169 | FSOL 偏差写到 MOVE_POS_X+6 |
| CCommProtocolXYDFast::PackRePlcPCBPrecisionFCPI | 41171–41227 | PCB 精度检测 FCPI 结果回写 |
| CCommProtocolXYDFast::PackRePlcSetProductExposureFSPE | 41229–41285 | 设置产品曝光 FSPE 结果回写 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFTGGAxisPos | 41288–41346 | FTGG 目标图像坐标 X,Y（2 个值）写到 MOVE_POS_X |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFTGG | 41349–41405 | FTGG 结果回写 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFOBGAxisPos | 41410–41468 | FOBG 对象图像坐标 X,Y 写到 MOVE_POS_X |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFOBG | 41471–41527 | FOBG 结果回写 |
| CCommProtocolXYDFast::PackRePlcTargetSearchFTGCAndFALGOrACOAll | 41529–41959 | 【死代码】10 个双字一次写：触发=0+指令+结果+轴位 |
| CCommProtocolXYDFast::PackRePlcObjectSearchFOBCAndFALGOrACOAll | 41960–42383 | 【死代码】同上，FOBC 版 |
| CCommProtocolXYDFast::PackReTargetSearchFTGTAndALGOrACO（3 参） | 42384–42782 | 字符串协议：FTGT 结果+绝对轴位 |
| CCommProtocolXYDFast::PackReTargetSearchFTGCAndALGOrACO（4 参） | 42783–43182 | 字符串协议：FTGC 结果+绝对轴位 |
| CCommProtocolXYDFast::PackReObjectSearchFOBJAndALGOrACO | 43183–43578 | 字符串协议：FOBJ 结果+绝对轴位 |
| CCommProtocolXYDFast::PackReObjectSearchFOBCAndALGOrACO | 43580–43976 | 字符串协议：FOBC 结果+绝对轴位 |
| CCommProtocolXYDFast::PackPlcShakeHands | 43983–44000 | 委托 RegBase 打包握手帧 |
| CCommProtocolXYDFast::AnalyzeAswPlcShakeHands | 44003–44026 | 委托 RegBase 解析握手应答，返回 eAswSucceed/eAswCmdErr |
| CCommProtocolXYDFast::PackReAlignResultInfoMulFACO | 44028–44280 | 【死代码】字符串协议：多组 FACO 偏差 |
| CCommProtocolXYDFast::PackReAlignResultInfoResiveFACO | 44282–44532 | 字符串协议：FACO 偏差+拾取修正量（PLC 模式下仅作日志翻译） |
| CCommProtocolXYDFast::PackReTargetSearchFTGTAndALGOrACO（带 cpOffsetPick） | 44536–45060 | 【死代码】FTGT 轴位+拾取修正 3 值 |
| CCommProtocolXYDFast::PackReTargetSearchFTGCAndALGOrACO（带 cpOffsetPick） | 45063–45582 | 【死代码】FTGC 轴位+拾取修正 3 值 |
| CCommProtocolXYDFast::PackPlcReadNewName | 45584–45625 | 读临时区若干单字寄存器（产品名字符串） |
| CCommProtocolXYDFast::AnalyzePlcNewName | 45627–45705 | 单字寄存器→ASCII 字符串（高字节在前） |
| CCommProtocolXYDFast::WordToDoubleWord | 45708–45739 | 低字+高字拼 32 位 |
| CCommProtocolXYDFast::DoubleWordToWord | 45741–45775 | 32 位拆为有符号低字、高字 |
| CCommProtocolXYDFast::PackPlcWriteReg | 45777–45795 | 通用写寄存器（可选相对基地址） |
| CCommProtocolXYDFast::GetReadDataNum | 45797–45821 | 指令块寄存器个数：双字 7/10、单字 6/12 |
| CCommProtocolXYDFast::TransAxisCmdData | 45823–46036 | 把 3/4 个轴值塞到指令块尾部（单字时拆成低/高字） |
| CCommProtocolXYDFast::SetReadWriteAxisPosWithCmd | 46038–46042 | 设置“轴位随指令一起读写”开关 |
| CCommProtocolXYDFast::PackRe_InspectQRCode | 46044–46081 | 字符串协议：FQRI 结果+码长+码串 |
| CCommProtocolXYDFast::PackRePLC_InspectQRCode | 46083–46159 | 二维码字符按 2 字节/寄存器写到读码地址 |
| CCommProtocolXYDFast::PackRePlc_InspectQRCodeStatus | 46161–46220 | FQRI 结果回写（指令码+结果码） |
| （整段注释）PackReBendInsSpeciFBIS | 46222–46249 | 折弯 FBIS 字符串回复，已注释 |
| （整段注释）PackRePlcBendInsSpeciFBIS | 46251–46305 | 折弯 FBIS 寄存器回复，已注释 |
| CCommProtocolXYDFast::PackRePlcGlueResultInfoFGLUAxisPos（一次性版） | 46308–46508 | 【死代码】点胶路径点一次写到临时区 |
| CCommProtocolXYDFast::PackRePlcGlueResultInfoFGLUAxisPos（循环版） | 46511–46714 | 点胶路径点打包，并把数据/地址交还调用方分包发送 |
| CCommProtocolXYDFast::PackRePlcProductGlueFGLU | 46717–46771 | FGLU 结果回写 |
| CCommProtocolXYDFast::PackRePlcProductGlueFGTH | 46773–46827 | FGTH 结果回写 |
| CCommProtocolXYDFast::PackRePlcAlignAfterSearchAxisPos | 46830–47174 | 搜索后绝对轴位写 MOVE_POS_X（非随指令模式） |
| CCommProtocolXYDFast::PackRePlcObjectSearchFOBJ_ALG_ACO | 47177–47984 | 随指令模式：触发+指令+结果+轴位一次写（**长度少 1，见缺陷**） |
| CCommProtocolXYDFast::PackRePlcObjectSearchFOBC_ALG_ACO | 47986–48799 | 随指令模式 FOBC 一次写 |
| CCommProtocolXYDFast::PackRePlcTargetSearchFTGT_ALG_ACO（前半） | 48801–49609（本段 48801–48979） | 随指令模式 FTGT 一次写（双字分支前半） |

本段无新增宏/结构体定义；引用的宏全部来自 `RegisterAddressDef.h`（见下节“寄存器地图”）。

## 工作原理

### 1. 数值整数化（所有寄存器写入共用）

`PackPlcParam`（定义在 7322/7336，不在本段，但本段每个寄存器值都经过它）：
- 浮点：若 e>0，x' = x·10^e，否则 x' = x（**负指数被忽略**）；整数化 n = (int)(x'+0.5)（x'≥0）或 (int)(x'−0.5)（x'<0），即“四舍五入、0.5 远离零”，结果截成 32 位 int。
- 整数：若 e>0，n = (int)(n·10^e)（经 double，无舍入）。**指令码、结果码也用 `m_nCommUnitExp` 走这个函数**，所以该指数在现场配置里必须是 0，否则指令码会被放大。
- 指数来源：`m_CommProtocolParam.m_nCommXUnitExp / m_nCommYUnitExp / m_nCommDUnitExp`（轴/偏差/图像坐标），`m_nCommUnitExp`（指令码、结果码、点胶速度、二维码长度）。

字符串协议用 `PackParam`（3782/3821，不在本段）：`m_nCommDataLenType==1` 时定宽 `+%010d` / `%011d`（正数前补 `+`，负数自带 `-` 并零填充到 11 位）；否则不定宽 `+%d` / `%d`。浮点版用 `%.0lf` 由 CRT 舍入（与 PackPlcParam 的 ±0.5 截断并非逐位一致，复刻需按 CRT 规则另行核对）。

### 2. 寄存器地图（相对 `m_nPLCBaseRegAddr`，十进制偏移，`atoi("0050")=50`）

视觉写 PLC 的“响应块”（RegisterAddressDef.h:100–123, 249–265）：

| 含义 | 双字模式偏移（每项 2 个寄存器） | 单字模式偏移 |
|---|---|---|
| 视觉触发 VISION_CMD_TRIGGER | 0050 | 0020（1 字） |
| 指令码 VISION_CMD_DATA | 0052 | 0021（1 字） |
| 参数 P1（结果码） | 0054 | 0022 |
| P2 / P3 / P4 | 0056 / 0058 / 0060 | 0023 / 0024 / 0025 |
| P5 | 0062 | 无 |
| 移动位置 X / Y / D | 0064 / 0066 / 0068 | 0026–27 / 0028–29 / 0030–31（**按双字写**） |
| 临时轴 TEMP | 0070 | 0032–33 |
| 备份 X/Y/D | 0072 / 0074 / 0076 | 0034 / 0036 / 0038 |

PLC 写视觉的“指令块”镜像在 0000 起（双字 0000 触发…0012 P5，0014/16/18 当前 X/Y/D；单字 0000 触发…0005 P4，0006/08/10 当前 X/Y/D 各 2 字）。`GetReadDataNum`（45797–45821）正是这个块的长度：双字 7（不带轴）/10（带轴），单字 6/12。

单字模式里**轴位、偏差、图像坐标始终以 32 位双字写**（5 参 `PackWriteRegInfo(...,TRUE)`），只有指令码、结果码是 16 位单字（`...,FALSE`）。4 参 `PackWriteRegInfo` 的字宽由 CBB 库决定（源码不在仓库，`CBBInclude/CommProRegBase.h:83–99` 只有声明），在双字分支中等同双字。

### 3. 结果码约定（双字 vs 单字）

| 场景 | 双字：P0=指令码 / P1=结果 | 单字：P0=指令码 / P1=结果 |
|---|---|---|
| 通用成功/失败（FINS/FWEL/FSOL/FCPI/FSPE/FTGG/FOBG/FGLU/FGTH/FQRI） | `m_nCmdVal` / 成功 0、失败 −1 | `m_nVCmdValue` / 成功 1、失败 2 |
| FALP 结果数（40083–40090, 40118–40125） | `m_nCmdVal` / nResultNumber==1 → 1，否则 −1 | `m_nVCmdValue` / ==1 → 3，否则 2 |
| 候补模板 FTGC/FOBC | 成功一律 0（注释 “Summer0922 与候补模板无关”，41570、42804、48189） | 成功 1、失败 2 |

nResultNumber 语义（调用方 vsXYDVisionAlign.cpp:51239、55904）：1=本盘最后一拾的结果，2=空盘检测 OK（没有产品）。
单字模式的指令码不是 `m_nCmdVal` 而是独立配置的 `m_nVCmdValue`，两套值要分别从配置读取。

### 4. “结果-only”函数的统一帧（FINS/FWEL/FSOL/FCPI/FSPE/FTGG/FOBG/FGLU/FGTH/FQRI 状态/FALP 结果数）

- 双字：地址 `base+52`，2 个双字 `[nCmdVal, 0|−1]`（如 40876–40890）。
- 单字：地址 `base+21`，2 个单字 `[nVCmdValue, 1|2]`（如 40899–40913）。
- 不写触发位；触发由调用方随后 `SetVisionPlatformTrigger`（vsXYDVisionAlign.cpp:42173，内部 `PackPlcWriteSetVisionCmdTrigger(TRUE)` 写 1）。
- 同时设 `m_strCmdName = m_FxxxParam.m_strCmd`（日志/翻译用）；FCPI/FSPE/FTGG/FOBG/FALP/FQRI 另调 `SetWriteRegTranslateResultInfo` 记录翻译，FINS/FWEL/FSOL/FGLU/FGTH 不记（只影响界面日志）。

### 5. 轴位/偏差写入函数

**a) 绝对轴位**（`PackRePlcAlignResultNumberInfoFALPAxisPos`、`PackRePlcAlignAfterSearchAxisPos`、FALPAxisPos 尾部）：
- 地址：双字 `base+64`、单字 `base+26`；3 个值，单字模式按双字写。
- 选择逻辑：若“失败”（`bResult==FALSE` 或 FALP 的 `nResultNumber!=1`）或 `m_pMidPlatformInfo==NULL` → 直接写 XYD；否则按 `m_eMidPlatformType`：
  - `ePlatformXYD` 与 default：`eCPOrderYXD` 时顺序 [Y, X, D]，否则 [X, Y, D]；X 用 XUnitExp、Y 用 YUnitExp、D 用 DUnitExp。
  - `ePlatformXY1Y2`：`ConvertXYDPltfmPosToXY1Y2PltfmPos(X0,Y0,D0 → Y1,Y2,X1)`（vsAlignToolDef.h:1274），写 [X1(XExp), Y1(YExp), Y2(YExp)]，**不受 YXD 顺序影响**。
  - `ePlatformX1X2Y`：`ConvertXYDPltfmPosToX1X2YPltfmPos(→ X1,X2,Y)`（vsAlignToolDef.h:1212），写 [X1(XExp), X2(XExp), Y1(YExp)]。
  - 两个龙门分支的守卫判的是 `m_SystemOptionCofing.m_pTempPlatformInfo != NULL`，用的却是 `m_pMidPlatformInfo`；守卫失败直接 `return FALSE`（整个回写失败）。
- 失败时仍写 XYD 空间的值（哪怕平台是 XY1Y2），PLC 侧应以结果码为准。

**b) 焊接/FSOL 偏差**（40978–41044, 41103–41169）：地址 `MOVE_POS_X+6` → 双字 `base+70`（TEMP/备份区）、单字 `base+32`；写 `platOffset` 的 [X,Y,D]，固定 XYD 顺序，不做 YXD/中间平台换算，单字模式按双字写。

**c) 图像坐标 FTGG/FOBG**（41288–41346, 41410–41468）：只写 2 个值 [imageX(XExp), imageY(YExp)] 到 MOVE_POS_X，D 被注释掉，无 YXD 顺序；调用方（vsXYDVisionAlign.cpp:17922–17929）传的是图像坐标 dImagePosX/Y。

### 6. “轴位随指令一起写”模式（`m_bReadWriteAxisPosWithCmd`，TT 20200907）

开关来源：`optionInfo.m_bReadWriteAxisPosWithCmd` → `SetReadWriteAxisPosWithCmd`（vsXYDVisionAlign.cpp:1278）。

`*_ALG_ACO` 函数（FOBJ 47177、FOBC 47986、FTGT 48801；FTGC 在下一段 49610）一次写整个响应块：
1. `vnTotal` 长度 = `GetReadDataNum()`（FOBC/FTGT）或 `GetReadDataNum()-1`（FOBJ），全 0。
2. 按 5.a 规则算 3 个轴值。
3. `TransAxisCmdData(vnTotal, axis, n)`（45823）：开关为 FALSE 或轴值不足 3 个 → FALSE（整个回写失败）；3 个值时双字放到 `[n-3..n-1]`，单字用 `DoubleWordToWord` 拆成 `[n-6..n-1]` = X低,X高,Y低,Y高,D低,D高；4 个值同理占尾部 4 个双字/8 个字。
4. `[0]=VISION_CMD_VAL_TRIGGERED(1)`，`[1]=指令码`，`[2]=结果码`（双字 0/−1，单字 1/2）。
5. 起始地址：双字 `base+50`、单字 `base+20`，按块的字宽一次写（双字 TRUE、单字 FALSE）。

正确长度下的布局：双字 10 项 → 0050 触发、0052 指令、0054 结果、0056–0062 为 0、0064/66/68 = X/Y/D；单字 12 项 → 0020 触发、0021 指令、0022 结果、0023–0025 为 0、0026–0031 = X/Y/D 的低/高字。即与 5.a 的地址完全对齐，PLC 一次读取即可同时拿到触发、结果与目标轴位。

调用时序（vsXYDVisionAlign.cpp:43497–43560 FOBJ 为例）：
- 随指令模式：只写这一帧（含触发=1），每帧都等 PLC 写应答（`CommunicateSendWriteRegStr`）。
- 非随指令模式：①写轴位帧（`PackRePlcAlignAfterSearchAxisPos`）→ ②写指令+结果帧（FOBJ 结果-only）→ ③写触发=1。三帧各自等应答，触发总在最后，保证 PLC 看到触发时数据已就绪。
- FALP（46241–46290）、FWEL（44009–44035）同为“先轴/偏差 → 再指令结果 → 再触发”三步。

### 7. 字/双字转换

- `WordToDoubleWord(L,H)`（45708）：取 L、H 的低 16 位，按小端内存拼成 int32：D = (H<<16) | (L & 0xFFFF)。
- `DoubleWordToWord(D)`（45741）：L = (int16)(D & 0xFFFF)，H = (int16)(D>>16)，**两者都是有符号 16 位**再赋给 int（低字 ≥0x8000 时得负数）。
- 字序：**低字在前（低地址）、高字在后**；三菱 Q 系列风格（注释掉的 `IsMitsubishiQProtocol` 分支说明原意）。所有 PLC 协议共用这一种字序，没有按协议切换。

### 8. 二维码 / 产品名字符串

**写二维码**（`PackRePLC_InspectQRCode` 46083）：
- 地址：`m_nQRRegAddr`（**绝对地址**，不加基地址；注释 Summer0413 由临时地址改为读码地址）。
- 字符数奇数时末尾补 0；寄存器数 R = ⌈n/2⌉；数据 = [R, w1..wR]，共 R+1 个，**强制单字写**（`bRegType = FALSE`，46142）。
- 每字：默认 w = (c[2i]<<8 & 0xFF00) | (c[2i+1] & 0xFF)，即第 1 字符在高字节；`m_bHightLowerAddrChange` 为真时高低字节互换。
- 时序（vsXYDVisionAlign.cpp:47011–47040）：成功 → 写码字符 → 写 FQRI 状态（结果-only）→ 触发；失败 → 只写状态 → 触发。
- 字符串协议版 `PackRe_InspectQRCode`：`Head+Name+Sep+结果(0/−1)+Sep+码字符数+Sep+原始码串+Tail`。

**读产品名**（`PackPlcReadNewName` 45584 / `AnalyzePlcNewName` 45627，调用方 `ReceiveProductNamePlcReg` vsXYDVisionAlign.cpp:43340）：
- 地址 `m_nPLCTempBaseRegAddr`（绝对），读 R=⌈n/2⌉ 个**单字**（无论双字/单字协议，注释 45601–45603 明示）。
- 解析：每字高 8 位→第 1 字符、低 8 位→第 2 字符；最后一个寄存器且 n 为奇数时丢弃低 8 位；只接受 32..127 的可打印字符，其余变 `?`。例：ABCDE 存为 0x4142 0x4344 0x45XX。

### 9. 点胶路径（`PackRePlcGlueResultInfoFGLUAxisPos` 两个重载）

路径展开（两版相同，46329–46395）：对每个路径元素：
- 主点：Point → [起点]；LineSeg → [起点, 终点]；CircularArc → [起点, 中点, 终点]（取 `m_vAxis*Point`，即轴坐标）。
- 完整序列 = 全部“起点偏移点” + 主点除最后一个 + 第一个“终点偏移点”（若有） + 主点最后一个 + 其余终点偏移点。注意第一个终点偏移点被插在最后一个主点**之前**。
- 速度取 `m_nAxisSpeed`。

寄存器数据（双字）= [路径数 N, (速度ᵢ, x₀,y₀, x₁,y₁, …)ᵢ…]：速度用 CommUnitExp，x 用 XUnitExp，y 用 YUnitExp。**没有每条路径的点数字段**，PLC 必须按约定的元素类型推断点数。
地址：双字 `m_nPLCTempBaseRegAddr`；循环版单字分支 `m_nPLCTempBaseRegAddr + 100`（`RREG_VISION_PLATFORM_TEMP_POS`），一次性版单字分支不加 100。两版的单字分支都用 4 参写（即双字）。
循环版把 `vnWriteData` 与地址交给调用方 `CommunicateWriteReg(…, bRegType=true, bOffsetAddr=false)`（vsXYDVisionAlign.cpp:42038–42080）分包：单包上限 `m_nMaxWriteRegAddrNum/2` 个双字（默认 100），第 i 包地址 = 起始 + 2·单包数·i。
调用时序（71104–71190）：失败或路径无效 → 写 FGLU 失败 → 触发；成功 → （可选）写 FACO 偏差轴位 → 分包写路径 → 写 FGLU 成功 → 触发。

### 10. 字符串（非寄存器）协议的结果帧

`PackReTargetSearchFTGT/FTGC…ALGOrACO`、`PackReObjectSearchFOBJ/FOBC…ALGOrACO`：
`m_strHead + 指令名 + Sep + 结果 + Sep + P1 + Sep + P2 + Sep + P3 + m_strTail`，结果 0/−1（FTGC/FOBC 也恒 0），P1..P3 为目标绝对轴位：
- XYD/default：YXD 时 (Y,X,D)，否则 (X,Y,D)。
- XY1Y2：(X1,Y1,Y2)。
- X1X2Y：FTGT 3 参版为 (Y1,X1,X2)（42698–42703），FTGC/FOBJ/FOBC 为 (X1,X2,Y1)。
- 不看 bResult：失败时照样做中间平台换算。
- `strCR` 定义未用；被注释掉的 `m_bEnablePackInspectDistance` 曾在后面追加线线距离三元组。

`PackReAlignResultInfoResiveFACO`（44282）：`… 结果 + P1..P3（platOffset）+ R0..R2（拾取修正 platOffsetResive）+ Tail`；YXD 时两组都按 (Y,X,D)。XY1Y2/X1X2Y 分支 P 为轴空间增量 Δ = conv(当前) − conv(当前 − 偏差)，R 不填（空串）。PLC 寄存器协议下它只用于日志翻译（vsXYDVisionAlign.cpp:45336）。

`PackReAlignResultInfoMulFACO`（44028，死代码）：`… 结果 + 组数 + Σ(Sep+a+Sep+b+Sep+c) + Tail`。

### 11. 握手

`PackPlcShakeHands` / `AnalyzeAswPlcShakeHands` 完全委托 `m_pCommProRegBase->PackShakeHandsRegInfo / AnalyzeShakeHandsReg`（CBB 库，帧格式不在本仓库），只追加翻译日志“发送握手 / 握手,状态：成功|失败”。失败返回 `eAswCmdErr`，`m_pCommProRegBase==NULL` 也返回 `eAswCmdErr`。调用方 `CommShakeHands`（vsXYDVisionAlign.cpp:42227）。

### 12. 通用写 `PackPlcWriteReg`

`bOffsetAddr` 为真时 `addr = m_nPLCBaseRegAddr + nRegAddr`；按 `bRegType` 选双字/单字写全部数据并记翻译。仅被 `CommunicateWriteReg` 分包循环调用。

## 接口与调用关系

本段调用：
- 本文件：`PackPlcParam`（7322/7336）、`PackParam`（3782/3821）、`SetWriteRegTranslateResultInfo`、`SetReadRegTranslateResultInfo`；本段内 `GetReadDataNum`、`TransAxisCmdData`、`DoubleWordToWord`。
- `m_pCommProRegBase`（CBBInclude/CommProRegBase.h）：`PackWriteRegInfo`（4 参/5 参 bDWORD）、`PackReadRegInfo(…,FALSE)`、`AnalyzeAswReadReg(…,FALSE)`、`PackShakeHandsRegInfo`、`AnalyzeShakeHandsReg`。
- 平台换算：`CPlatformXY1Y2Info::ConvertXYDPltfmPosToXY1Y2PltfmPos`、`CPlatformX1X2YInfo::ConvertXYDPltfmPosToX1X2YPltfmPos`（vsAlignToolDef.h:1212/1274）。
- 点胶：`CGluePathTool::GetPathElementCount/GetPathElementType/GetPathElementPtr`、`CGluePathElement::GetStartOffsetPoint/GetEndOffsetPoint`。

谁调用本段（vsXYDVisionAlign.cpp）：
- FALP 结果数/轴位：46257/46271（`ReportAlignResultNumberFALP`），上游 51239（nResultNumber=1）、55904（=2 空盘）。
- FINS 44550；FWEL 44009/44023；FSOL 44083/44097；FCPI 44210；FSPE 43898；FTGG 17929/17943；FOBG 26092/26107。
- 字符串协议：FTGT 15299/15306；FTGC 17281/17289；FOBJ 43572/43580；FOBC 25934/25942；ResiveFACO 45336/45344。
- `*_ALG_ACO` / `PackRePlcAlignAfterSearchAxisPos`：FTGT 15236/15253，FOBJ 43513/43529，FOBC 25876/25891（FTGC_ALG_ACO 17224 在下一段）。
- 握手 42234/42377；产品名 43360/43488；QR 47017/47029/47048/47054/47080；点胶 71108/71151/71177；FGTH 71237；`PackPlcWriteReg` 42074；`SetReadWriteAxisPosWithCmd` 1278（另有 vsXYDVisionAlign_Liande.cpp）。
- `GetReadDataNum`/`TransAxisCmdData` 还被本文件其它段（共 88/57 处）以及 `CommProtocolXYDFast_LianDe.cpp` 使用。
- `*ALGOrACOAll`、`MulFACO`、带 `cpOffsetPick` 的两个重载、一次性点胶版：全仓只有注释掉的调用 → 死代码。

## 复刻要点

1. **整数化**：x·10^e 后按 ±0.5 截断（远离零的四舍五入）；e≤0 不缩放；指令码/结果码也乘 10^CommUnitExp。字符串协议用 printf `%.0lf`，舍入口径与寄存器不同，要分开实现。
2. **偏移是十进制**：`atoi("0050")` = 50，直接加到基地址；二维码地址、临时区地址是绝对地址（不加基地址）。
3. **双字/单字两套码值**：双字 指令=m_nCmdVal、结果 0/−1；单字 指令=m_nVCmdValue、结果 1/2（FALP：双字 1/−1，单字 3/2）。FTGC/FOBC 成功恒 0（不回候补模板序号）。
4. **单字模式下轴值仍是 32 位**，低字在前、高字在后；拆分时低/高字都按有符号 16 位处理。
5. **写序与触发**：非随指令模式为“轴/偏差帧 → 指令结果帧 → 触发=1 帧”，每帧等 PLC 应答；随指令模式一帧写完（触发=1 在 [0]）。Quartz 的“下发目标轴位、等 PLC 到位再拍”应沿用这一顺序：先数据、后触发。
6. **轴值顺序**：XYD/default 受 YXD 开关影响（[Y,X,D]）；XY1Y2 固定 [X1,Y1,Y2]；X1X2Y 寄存器版固定 [X1,X2,Y1]；字符串版 FTGT 3 参为 [Y1,X1,X2]，其余为 [X1,X2,Y1]（要逐函数照抄）。
7. **失败时**：寄存器版跳过中间平台换算、直接写 XYD；字符串版不跳过。
8. **FWEL/FSOL 偏差**写到 MOVE_POS_X+6（双字 0070 / 单字 0032），不是 0064。
9. **FTGG/FOBG** 只写 X、Y 两个值到 0064/0066（单字 0026–0029），D 不写。
10. **二维码**：首字=寄存器数（不是字符数），字符高字节在前（可配置互换），强制单字写，奇数补 0。
11. **产品名**：按单字读，32..127 外记 `?`。
12. **点胶**：数据序列与偏移点插入顺序必须原样复刻（第一个终点偏移点在最后一个主点之前）；循环版单字协议地址多加 100；分包上限 = m_nMaxWriteRegAddrNum/2（默认 100 双字）。
13. **FOBJ_ALG_ACO 的长度少 1**（见缺陷 1）：若要与现场 PLC 程序逐位兼容，Quartz 必须复刻这一错位（或做成可选兼容开关），不能按“正确”布局写。

## 疑点与缺陷

1. **FOBJ_ALG_ACO 错位一个寄存器**（47190）：长度用 `GetReadDataNum()-1`，起址却是 TRIGGER。双字 9 项 → X 落在 0062（P5）、Y 在 0064、D 在 0066；单字 11 项 → X 在 0025–0026、Y 在 0027–0028、D 在 0029–0030，比 MOVE_POS_X(_WORD) 早一个寄存器。被注释的旧版（47591、47608）起址是 CMD_DATA，长度 −1 才对齐；改成从 TRIGGER 起写后 FOBC/FTGT 去掉了 −1，FOBJ 漏改。
2. **FTGC 带拾取修正的重载**（45153–45163）：XYD 平台、非 YXD、有中间平台时 `strRevise` 未填，帧尾三个修正量为空串；FTGT/FTGC 带修正版的 XY1Y2/X1X2Y 分支也不填（这两个重载目前是死代码）。
3. **ResiveFACO** 的 XY1Y2/X1X2Y 分支不填 `strParamResive` → 输出出现连续分隔符。
4. **MulFACO 的 YXD 分支单位指数对调**（44071–44076）：X 值用 YUnitExp、Y 值用 XUnitExp；X1X2Y 分支 ΔY1 用 XExp、ΔX2 用 YExp。X/Y 指数相同时看不出来。
5. **X1X2Y 输出顺序不一致**：字符串 FTGT 3 参版 (Y1,X1,X2)，其余 (X1,X2,Y1)；MulFACO 为 (Y1,X1,X2)，ResiveFACO 为 (X1,X2,Y1)。
6. **龙门分支守卫指针不一致**：判 `m_SystemOptionCofing.m_pTempPlatformInfo`，用的是 `m_pMidPlatformInfo`（本段有效代码中约 40 处）。
7. **点胶单字分支**：两版都用 4 参（双字）写；循环版加 100、一次性版不加 → 地址口径不一；数据无每路径点数字段，`vPathData.size()-1` 在路径元素类型未知（vPathData 为空）时会下溢成巨大循环并越界。
8. **二维码**：`(short)(b<<8 & 0xFF00)` 在高字节 ≥0x80 时被符号扩展进 int 高 16 位（单字写会截断，一般无害）；`char sData` 未用；`PackRe_InspectQRCode` 里拼出的 `strTempInfo` 未用，输出直接用原始 `strCode`；`m_pCommProRegBase==NULL` 判断重复两次（46163/46168）。
9. **“All” 系列**（41529、41960）写触发位 0（`PLC_CMD_VAL_NOT_TRIGGERED`，而且用了 PLC 侧宏），单字模式直接 FALSE；全仓无调用，属死代码。
10. **FALPAxisPos 失败条件** 用 `nResultNumber != 1`；空盘（=2）时写的是默认构造的 `CPlatformXYDAxisPos`（调用方 vsXYDVisionAlign.cpp:55902 的临时对象，值应为 0）。
11. **FINS/FWEL/FSOL/FGLU/FGTH** 不调 `SetWriteRegTranslateResultInfo`，与其它结果函数不一致（仅影响日志）。
12. `PackPlcReadNewName` 双字/单字两个分支代码完全相同；`WordToDoubleWord/DoubleWordToWord` 只实现三菱 Q 的字序，其它 PLC（如需高字在前）没有切换口。
13. 被注释的折弯 FBIS 回复（46222–46305）说明折弯曾用独立指令，现已并入其它路径（需在折弯分片核对）。
