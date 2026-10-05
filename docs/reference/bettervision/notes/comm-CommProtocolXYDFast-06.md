# comm-CommProtocolXYDFast-06 PLC 通信协议（指令打包/寄存器读写/应答），第 6/6 段（行 48980–51158）

源文件：`VisionASM10/CommProtocolXYDFast.cpp`（UTF-8 BOM，共 51157 行；本段读到文件末尾）。
本段内容：FTGT / FTGC 「拍照后对位（ALG/ACO）」的寄存器应答（带轴位），FBPF（折弯预对位 + foam 检测定制指令）的寄存器应答、基准对位轴移动量回写、字符串协议应答。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `CCommProtocolXYDFast::PackRePlcTargetSearchFTGT_ALG_ACO` | 48801–49608（本段覆盖 48980–49608 的尾部：双字分支第 3–5 步 + 单字分支全部 + 49204–49606 注释掉的旧版） | FTGT 拍照后对位完成，把「触发=1 / 指令码 / 结果码 / 0×N / X,Y,D 轴位」整块写到 PLC 的视觉应答区 |
| `CCommProtocolXYDFast::PackRePlcObjectSearchFTGC_ALG_ACO` | 49610–50424（有效代码 49610–50016；50018–50422 注释掉的旧版） | FTGC（候补搜索）拍照后对位，同 FTGT 的整块应答，指令码换成 FTGC；`nSuccessPatIndex` 实际不用 |
| `CCommProtocolXYDFast::PackRePlcAlignResultInfoFBPF` | 50428–50614 | FBPF 结果应答：四态结果码映射到 PLC 结果值，分「带轴模式（含触发字，3 个数）」与「不带轴模式（指令+结果 2 个数，触发另写）」 |
| `CCommProtocolXYDFast::PackRePlcAlignResultInfoFBPFBenchAxisPos` | 50616–51004 | FBPF 基准对位：把平台相对移动量（XYD 直接写偏移；XY1Y2 / X1X2Y 换算成电机轴增量）写到「移动位置备用区」 |
| `CCommProtocolXYDFast::PackReAlignResultInfoFBPF` | 51006–51157 | FBPF 的字符串协议应答（STX…ETX，空格分隔），PLC 模式下仅用作通信翻译日志 |
| 引用宏 `RREG_VISION_CMD_TRIGGER`/`_DATA`/`_TRIGGER_WORD`/`_DATA_WORD`/`RREG_PLATFORM_MOVE_POS_X`/`_X_WORD`、`VISION_CMD_VAL_TRIGGERED` | 定义在 `RegisterAddressDef.h:100,101,109,249,250,257,280` | 视觉→PLC 写入区相对基址的偏移（字符串，`atoi` 后加到 `m_nPLCBaseRegAddr`） |
| 引用枚举 `FBPFCmdStatus` | `vsXYDVisionAlign.h:24-30` | 0=Unkown，1=OK，2=InspectionNG，3=PreAlignNG |

（本段无新增宏/结构体/全局表定义；以上为本段依赖的定义，列出便于复刻。）

## 工作原理

### 1. 共用的数值整数化与字拆分（本段反复调用）

- `PackPlcParam(int&, double, exp)`（`CommProtocolXYDFast.cpp:7336-7355`）：
  v = d·10^exp（仅 exp>0 时乘），然后**四舍五入、远离零**：v≥0 → `(int)(v+0.5)`；v<0 → `(int)(v-0.5)`。结果是 32 位有符号整数。
- `PackPlcParam(int&, int, exp)`（`:7322-7334`）：exp>0 时 `(int)(n·10^exp)`，否则原样。本段所有指令码/结果码都用 `m_nCommUnitExp`（缺省 0），即**原样写**。
- 倍率缺省（`CommProtocolProcess.h:19-27`）：`m_nCommXUnitExp=4`、`m_nCommYUnitExp=4`、`m_nCommDUnitExp=5`、`m_nCommUnitExp=0`。即 X/Y 单位 0.0001 mm，D 单位 0.00001°（实际值来自配置）。
- `DoubleWordToWord`（`:45741-45754`）：32 位整数按内存小端拆成两个 `INT16`：低 16 位→低字，高 16 位→高字，各自**按有符号 16 位**符号扩展回 int。
- `TransAxisCmdData(total, cmd3, n)`（`:45823-45915`）：要求 `m_bReadWriteAxisPosWithCmd==TRUE` 且 `cmd3.size()>=3`、`total.size()==n`，否则返回 FALSE（→本段函数整体返回 FALSE，不发送）。3 轴时：双字模式把 X,Y,D 放到 `total[n-3..n-1]`；单字模式放到 `total[n-6..n-1]`，顺序为 X低,X高,Y低,Y高,D低,D高（**低字在低地址**）。
- `GetReadDataNum()`（`:45797-45821`）：双字+带轴=10，双字不带轴=7，单字+带轴=12，单字不带轴=6。

### 2. 两个模式开关

- `m_bRegType`：TRUE=双字寄存器协议（地址取 `RREG_*`，每个值占 2 个字地址），FALSE=单字协议（地址取 `RREG_*_WORD`）。来源 `SetPLCRegType(m_CommParamInfo[i].m_bRegiterType)`（`vsBaseVisionAlign.cpp:30017,30077,52064`）。
- `m_bReadWriteAxisPosWithCmd`：带轴模式（指令与轴位一起整块读写），XML 键 `ReadWriteAxisPosWithCmd`（`vsBaseVisionAlign.cpp:4033,6237`）。FTGT/FTGC 的 ALG_ACO 应答只在带轴模式被调用（调用方 `vsXYDVisionAlign.cpp:15233,17221` 先判此开关）。

### 3. FTGT_ALG_ACO / FTGC_ALG_ACO 应答块（整块一次写入，含触发字）

步骤（FTGT：48813–49202；FTGC：49622–50016）：
1. `vnTotalWriteData` 长度 = `GetReadDataNum()`（双字 10 / 单字 12），全部清零（48814-48821，49623-49630）。
2. 计算 3 个轴值 `vnWriteData[0..2]`（见下表）。
3. `TransAxisCmdData` 把 3 个轴值放到块尾（48987，49177，49799，49990）。
4. 块首三格：`[0]=VISION_CMD_VAL_TRIGGERED(=1)`、`[1]=指令码`、`[2]=结果码`（48993-49001，49183-49191，49805-49814，49996-50004）。
5. `PackWriteRegInfo(strInfo, addr, size, data, bDWORD)` 打包成 PLC 写报文（49005，49194，49818，50007），然后 `SetWriteRegTranslateResultInfo` 只记日志。

**寄存器布局**（偏移相对 `m_nPLCBaseRegAddr`）：

| 模式 | 起址 | 字长 | 内容 |
|---|---|---|---|
| 双字+带轴（10 个 DWORD） | +0050 | 每值 2 字 | 0050=1 触发；0052=指令码；0054=结果码；0056/0058/0060/0062=0；0064=轴1；0066=轴2；0068=轴3 |
| 单字+带轴（12 个 WORD，bDWORD=FALSE） | +0020 | 每格 1 字 | 0020=1 触发；0021=指令码；0022=结果码；0023/0024/0025=0；0026/0027=轴1 低/高；0028/0029=轴2 低/高；0030/0031=轴3 低/高 |

这与 `RegisterAddressDef.h` 的 `RREG_PLATFORM_MOVE_POS_X=0064`、`RREG_PLATFORM_MOVE_POS_X_WORD=0026` 完全对齐（`RegisterAddressDef.h:109,257`）。

**指令码与结果码**：

| 指令 | 双字模式 [1] | 双字结果 [2] | 单字模式 [1] | 单字结果 [2] |
|---|---|---|---|---|
| FTGT | `m_nCmdVal=eCmdValTargetSearchFTGT=20` | 成功 0 / 失败 -1（48998-49001） | `m_nVCmdValue=eVCmdFTGT=6` | 成功 1 / 失败 2（49187-49191） |
| FTGC | `eCmdValTargetSearchFTGC=21` | 成功 0 / 失败 -1（49809-49814，注释 “Summer0922 双字模式下成功回复0 失败回复-1 与候补模板无关”） | `eVCmdFTGC=17` | 成功 1 / 失败 2（50000-50004） |

（指令码定义：`CommProtocolProcess.h:432-433,531-532`；参数结构缺省 `CommProtocolXYDFast.h:638-642,673-677`。）

**轴值选择矩阵**（FTGT 单字分支 49028-49174；FTGC 双字 49648-49795、单字 49841-49987；FTGT 双字分支同构，见前一分片 48838-48984）：

| 条件 | data[0] | data[1] | data[2] | 倍率 |
|---|---|---|---|---|
| `bResult==FALSE` 或 `m_pMidPlatformInfo==NULL`，顺序 XYD | X | Y | D | X:XExp, Y:YExp, D:DExp |
| 同上，顺序 `eCPOrderYXD` | Y | X | D | 同上（每轴用自己的倍率） |
| `m_eMidPlatformType==ePlatformXYD`（或 default）| 同上两行（按 `m_eCmdParamOrderType`） | | | |
| `ePlatformXY1Y2` | X1 | Y1 | Y2 | XExp, YExp, YExp |
| `ePlatformX1X2Y` | X1 | X2 | Y1 | XExp, XExp, YExp |

- XY1Y2：`ConvertXYDPltfmPosToXY1Y2PltfmPos(x,y,d, out Y1, out Y2, out X1)`（`vsAlignToolDef.h:1274`），注意输出参数顺序是 Y1,Y2,X，写入顺序却是 X1,Y1,Y2（49100-49109）。
- X1X2Y：`ConvertXYDPltfmPosToX1X2YPltfmPos(x,y,d, out X1, out X2, out Y)`（`vsAlignToolDef.h:1212`；49131-49139）。
- 这两种中间平台类型**无视** `m_eCmdParamOrderType`（YXD 不生效）。
- 进入 XY1Y2/X1X2Y 分支时额外检查 `m_SystemOptionCofing.m_pTempPlatformInfo != NULL`，为空直接返回 FALSE（49089/49113，49120/49143）。
- `vpPlatAxisPos` 语义（调用方 `vsXYDVisionAlign.cpp:43725-43734`）：`GetAlignPlatformMovementResults()` 的绝对目标轴位；若 `m_nAlignType==2`（FTGT 的 nP4>100）则替换为 `GetAlignPlatformPosOffset()` 相对量。`m_nAlignType`：nP4∈[1,99]→绝对（补偿序号 nP4-1），nP4>100→相对（序号 nP4-101），否则 -1（`vsXYDVisionAlign.cpp:1852-1867`）。
- **失败时也照样写轴位**：`bResult==FALSE` 走「原始 XYD」分支，把当时 `vpPlatAxisPos` 的值整数化写出（不清零）。

**数值例**（XYD 顺序，X=12.3456 mm，Y=-1.5 mm，D=0.12345°，倍率 4/4/5，成功）：
- 双字 FTGT：基址+0050 起写 10 个 DWORD = `1,20,0,0,0,0,0,123456,-15000,12345`。
- 单字 FTGT：基址+0020 起写 12 个 WORD = `1,6,1,0,0,0,-7616,1,-15000,-1,12345,0`（123456=0x0001E240 → 低字 0xE240 视作 INT16=-7616，高字 1；-15000=0xFFFFC568 → 低 -15000，高 -1）。

**旧版（已注释，49204-49606 / 50018-50422）**：块长 `GetReadDataNum()-1`，起址 `RREG_VISION_CMD_DATA`(0052) / `_DATA_WORD`(0021)，`[0]=指令码,[1]=结果码`，不含触发字（触发由调用方另写）。现行版把触发字并进同一块、改从 0050/0020 起写。复刻以现行版为准。

### 4. FBPF 结果应答 `PackRePlcAlignResultInfoFBPF`（50428-50614）

入参 `int bResult` 实为 `FBPFCmdStatus`。结果码映射：

| bResult | 含义 | 双字结果值 | 单字结果值 |
|---|---|---|---|
| 1 | FBPFStatus_OK | 0 | 1 |
| 0 | FBPFStatus_Unkown | -1 | 2 |
| 2 | FBPFStatus_InspectionNG | -1 | 2 |
| 3 | FBPFStatus_PreAlignNG | -2 | 3 |
| 其他 | —— | 0（未赋值，保持初值 0） | 0 |

（50456-50471，50496-50511，50544-50559，50585-50600）

四种写法：

| 模式 | 起址 | 个数 | 数据 | bDWORD |
|---|---|---|---|---|
| 双字+带轴 | +0050 | 3 | `1, 301, 结果` | 4 参重载（未显式传，50475） |
| 双字不带轴 | +0052 | 2 | `301, 结果` | 4 参重载（50515） |
| 单字+带轴 | +0020 | 3 | `1, 301, 结果` | FALSE（50563） |
| 单字不带轴 | +0021 | 2 | `301, 结果` | FALSE（50604） |

- 指令码：双字用 `m_nCmdVal=eCmdValBendPreAlignFoamInspection=301`，单字用 `m_nVCmdValue=eVCmdFBPF=301`（`CommProtocolXYDFast.h:80-82`，`CommProtocolProcess.h:503,598`），两者恰好都等于 301。
- 与 FTGT 不同，FBPF 带轴模式**只写 3 个值**，不清 P2–P5 与轴位区。
- 不带轴模式下，调用方在写完 2 个值后再调 `SetVisionPlatformTrigger` 置触发字（`vsXYDVisionAlign_Ex.cpp:2272-2279`）。
- 每个分支都把 `m_strCmdName` 置为 "FBPF"（50441，50493，50530，50582）。

### 5. FBPF 基准对位轴移动量 `PackRePlcAlignResultInfoFBPFBenchAxisPos`（50616-51004）

- 地址：双字 `基址 + 0064 + 8 = 0072`（即 `RREG_PLATFORM_MOVE_POS_X_BACKUP`，`RegisterAddressDef.h:115`），3 个 DWORD：0072/0074/0076；单字 `基址 + 0026 + 8 = 0034`（即 `RREG_PLATFORM_MOVE_POS_X_BACKUP_WORD`，`:263`），**以双字格式**（bDWORD=TRUE，50995）写 3 个值占 0034–0039。双字分支用 4 参重载（50804）。
- 数据选择（50639-50802 / 50829-50993，两分支逐行相同）：
  - 回退条件 `bAlignBench==FALSE || bResult==FALSE || pos==NULL || m_pMidPlatformInfo==NULL`：写 `platOffset`（XYD 相对偏移），XYD/YXD 顺序同第 3 节。
  - `ePlatformXYD` 与 default：同样写 `platOffset`。
  - `ePlatformXY1Y2`：起点 S = pos − offset，终点 E = pos（逐分量 X,Y,D 相减），分别换算到电机轴；写 `[X1(E)−X1(S), Y1(E)−Y1(S), Y2(E)−Y2(S)]`，倍率 X,Y,Y（50704-50727）。
  - `ePlatformX1X2Y`：写 `[X1(E)−X1(S), X2(E)−X2(S), Y1(E)−Y1(S)]`，倍率 X,X,Y（50748-50769）。
  - 换算分支同样检查 `m_pTempPlatformInfo`，空则返回 FALSE。
- 数学形式：Δq = f(p) − f(p − Δp)，其中 f 为 XYD→电机轴的非线性换算（含旋转），p 为对位目标轴位，Δp 为平台偏移。
- `bResult` 由调用方传 `bCurResult = (状态==OK)`，`bAlignBench` 传 `optionInfo.m_bEnableAlignBenchCenter`（XML 键 `EnableAlignBenchCenter`，`vsBaseVisionAlign.cpp:4450,6597`），调用只在该开关为 TRUE 时发生（`vsXYDVisionAlign_Ex.cpp:2226-2229`）。

### 6. FBPF 字符串协议应答 `PackReAlignResultInfoFBPF`（51006-51157）

帧格式：`m_strHead + "FBPF" + m_strSeparator + P0 [+ " " + P1 …] + m_strTail`。缺省 Head=STX(0x02)、Tail=ETX(0x03)、分隔=空格；雅马哈协议 Head="S"、Tail="E"（`CommProtocolXYDFast.cpp:143-145,161-163,255-257`）。`strCR`(0x0D) 定义了但不用（51013）。

- P0 = 结果码，映射同第 4 节双字列（1→0，0→-1，2→-1，3→-2，其他→0）（51027-51043）。
- `bIsSendValid = bSendTargetOffset && pTargetOffset != NULL`（51048）。四种情况：

| bAlignBench | bIsSendValid | 输出参数 |
|---|---|---|
| T | F | P0, 平台偏移（XYD: X,Y,D；YXD: Y,X,D） |
| T | T | P0, 平台偏移 3 个, 目标补偿前 2 个（XYD: Xt,Yt；YXD: Yt,Xt）——**Dt 写进 strParam[6] 越界且不输出** |
| F | T | P0, 目标补偿（XYD: Xt,Yt,Dt；YXD: Yt,Xt,Dt） |
| F | F | 仅 P0 |

- 数字格式 `PackParam`（`:3782-3861`）：`m_nCommDataLenType==1` 时定宽：正数 `"+%010.0lf"`（共 11 字符），负数 `"%011.0lf"`；否则变长：正数 `"+%.0lf"`，负数 `"%.0lf"`。|v|<DBL_EPSILON 视为 +0。**取整走 printf 的 %.0f**，与 PLC 路径的 ±0.5 截断不同。
- PLC 模式下此函数只被用来生成翻译日志（`vsXYDVisionAlign_Ex.cpp:2283-2286`）；非 PLC（串口/网口字符串协议）模式下是真正的应答（`:2289-2304`）。

### 7. 调用时序（PLC 模式，`vcXYDVisionAlign::ReportAlignResultFBPF`，`vsXYDVisionAlign_Ex.cpp:2198-2308`）

1. 若 `m_bEnableAlignBenchCenter`：写基准对位轴移动量（0072 / 0034 块）→ `CommunicateSendWriteRegStr` 等 PLC 写应答，失败即返回。
2. 若 OK 且 `GetEnableAlnTargetOffset() && GetEnableAlnSendTargetOffsetToPLC()`：`PackPlcWriteDrivePlatformMoveToAbsPosBackup` 写目标补偿绝对位——**地址同样是 `RREG_PLATFORM_MOVE_POS_X_BACKUP`(0072) / `_BACKUP_WORD`(0034)**（`CommProtocolXYDFast.cpp:19244,19467`），会覆盖第 1 步。
3. 写 FBPF 结果块（第 4 节）→ 等写应答。
4. 不带轴模式再 `SetVisionPlatformTrigger` 置 0050/0020=1。
5. 生成翻译日志；记录 “回复指令耗时”。

FTGT/FTGC ALG_ACO（`vsXYDVisionAlign.cpp:15220-15250,17206-17235`）：带轴模式下打包一次、`CommunicateSendWriteRegStr` 一次，单块写完即完成应答（触发字在块内）。FTGT 打包失败置 `eCommProRegPackWriteErr`，FTGC 打包失败不置错误码直接返回。

## 接口与调用关系

本段调用：
- `CCommProtocolXYDFast::PackPlcParam`（`:7322,7336`）、`PackParam`（`:3782,3821`）、`TransAxisCmdData`（`:45823`）、`GetReadDataNum`（`:45797`）、`DoubleWordToWord`（`:45741`，经 TransAxisCmdData）、`SetWriteRegTranslateResultInfo`（`:7678`，只记日志）。
- `CCommProRegBase::PackWriteRegInfo`（4 参 / 5 参 bDWORD 重载，声明 `CBBInclude/CommProRegBase.h:85,99`；实现在 CBB 库，本仓无源码）。
- `CPlatformXY1Y2Info::ConvertXYDPltfmPosToXY1Y2PltfmPos`、`CPlatformX1X2YInfo::ConvertXYDPltfmPosToX1X2YPltfmPos`（`CBBInclude/vsAlignToolDef.h:1274,1212`）。

调用本段：
- `vcXYDVisionAlign::ReportTargetSearchResultFTGTALGOrACO` → `PackRePlcTargetSearchFTGT_ALG_ACO`（`vsXYDVisionAlign.cpp:15236`），由 `ExecuteAlignAfterFOBJAndFTGT`（nObject==2，`:43745-43755`）调用。
- `vcXYDVisionAlign::ReportTargetSearchResultFTGCALGOrACO` → `PackRePlcObjectSearchFTGC_ALG_ACO(…, nSuccessPatIndex+1)`（`:17224`），由 `ExecuteAlignAfterFOBCAndFTGC`（`:43677-43687`，实际传 -1 → 0）调用。
- `vcXYDVisionAlign::ReportAlignResultFBPF` → `PackRePlcAlignResultInfoFBPFBenchAxisPos`（`vsXYDVisionAlign_Ex.cpp:2229`）、`PackRePlcAlignResultInfoFBPF`（`:2261`）、`PackReAlignResultInfoFBPF`（`:2285,2292`）。

## 复刻要点

1. **整数化**：PLC 寄存器路径一律 `round-half-away-from-zero`（±0.5 后截断为 int32）；字符串路径用 `%.0f`（MSVC CRT 舍入），两者不可混用。
2. **FTGT/FTGC 带轴应答必须单块写**：双字 10×DWORD 从 0050、单字 12×WORD 从 0020，块内依次 `1, 指令码, 结果, 0…0, 轴1, 轴2, 轴3`，中间 P2–P5 必须写 0。
3. **双字/单字的指令码不同**：FTGT 20/6，FTGC 21/17，FBPF 301/301；**结果码不同**：双字 0/-1（FBPF 还有 -2），单字 1/2（FBPF 还有 3）。
4. 单字模式下 32 位轴值拆两字：低字在低地址，低/高字各按 INT16 有符号表达。
5. 轴顺序：XYD 平台按 `m_eCmdParamOrderType`（XYD 或 YXD），每轴保持自己的倍率；XY1Y2 固定 X1,Y1,Y2；X1X2Y 固定 X1,X2,Y1；失败时写原始 XYD（不换算、不清零）。
6. FBPF 带轴模式只写 3 个数（不清后续区）；不带轴模式写 2 个数到 0052/0021，再单独置触发 0050/0020=1。
7. FBPF 结果码映射含 Unknown 与 InspectionNG 同值（-1/2），PreAlignNG 单独（-2/3）。
8. 基准对位移动量写备用区 0072（双字）/ 0034（单字，但按双字格式写 3 个 32 位值）；XYD 平台写 platOffset 本身，XY1Y2/X1X2Y 写电机轴增量 f(p)−f(p−Δp)。
9. 写入顺序（FBPF）：基准移动量 → 目标补偿备用位（同址覆盖）→ 结果块（含/不含触发）→ 必要时补触发。每次写都等 PLC 写应答成功才继续。
10. 字符串应答：`STX FBPF␠P0[␠…]ETX`，无 CR；定宽模式（DataLenType==1）正数带 “+” 并补零到 10 位。

## 疑点与缺陷

1. **数组越界（确定 bug）**：`PackReAlignResultInfoFBPF` 声明 `CString strParam[6]`（51010），但 51095、51112 写 `strParam[6]`——越界写栈上对象，属未定义行为；且拼帧只用到 `strParam[5]`（51117），目标补偿的 D 分量永远不发出。复刻时应决定是否修正（若要求与现场 PLC 字节一致，则输出应只有 6 个参数）。
2. **YXD 顺序下 `[4]/[5]` 的对应**：bAlignBench&&bIsSendValid 分支 YXD 时 Xt→[5]、Yt→[4]，与平台偏移的 YXD 习惯一致；XYD 时 Xt→[4]、Yt→[5]。注意 XYD 分支 51106 行与 51108 行之间空行打断，无功能影响。
3. **结果码未覆盖分支**：`bResult` 取 0–3 以外的值时 nParam 保持 0，双字模式下会被 PLC 当作“成功”（50456-50471）。
4. **基准移动量与目标补偿写同一地址**：两功能同时开启时，`PackPlcWriteDrivePlatformMoveToAbsPosBackup` 覆盖基准移动量（`vsXYDVisionAlign_Ex.cpp:2226-2257`），PLC 只能看到后者。
5. **指针检查不一致**：XY1Y2/X1X2Y 分支检查 `m_SystemOptionCofing.m_pTempPlatformInfo`，实际使用 `m_pMidPlatformInfo`（49089/49098 等），前者为空时整条应答不发，PLC 只能超时。
6. **单字基准写用 bDWORD=TRUE**（50995），而双字基准写用 4 参重载（50804）；后者是否按双字由 CBB 库实现决定，本仓无源码可证。FBPF 结果的双字写（50475/50515）同理。
7. **FTGC 的 `nSuccessPatIndex` 形同虚设**：双字结果固定 0/-1（49812 旧逻辑已注释），单字固定 1/2；调用方还特地 +1 传入。
8. **失败仍写轴位**：`bResult==FALSE` 时仍从 `vpPlatAxisPos` 取值写出，调用方 `GetAlignPlatformMovementResults()` 在失败时可能是上一次或未定义的值（`vsXYDVisionAlign.cpp:43725-43734`），复刻需决定写什么（若追求字节一致，应复现“写当时的结果缓存”）。
9. **注释与代码不符**：`m_nCommDataLenType` 注释“0：固定长度；1：实际长度”（`CommProtocolProcess.h:25`），但 `PackParam` 实际是 1→定宽 `%010`、0→变长，正好相反。
10. **死代码/冗余**：49204–49606、50018–50422 是整段注释掉的旧版；`strName`/`nCmdVal`/`nVCmdValue` 在部分分支声明后未用（如 50626-50627、50816-50817），`strCR`（51013）未用；FTGT 单字分支 `switch` 的 default 缺 break（49172，末项无影响）。
11. **日志与实际块长不匹配**：`SetWriteRegTranslateResultInfo` 单字分支按旧版长度 `GetReadDataNum()-1`(=11) 判断合并轴值显示（`:7706-7718`），现行块长 12，日志只会逐字打印原始 16 位值；仅影响日志。
