# comm-CommProtocolXYDFast-03 PLC 通信协议：搜索/对位结果回写与轴位、偏移量写寄存器（第 3/6 段，21038–30533）

> 源文件：`VisionASM10/CommProtocolXYDFast.cpp`（UTF-8 BOM）。分片范围 21038–30533 已逐行读完；起点落在 `PackRePlcTargetSearchFTGC`（21017 起）函数体内，所以从 21017 开始读；终点落在 `PackRePlcAlignResultInfoFAACBenchAxisPos`（30368–30824）中间，为写清这个函数，补读到 30824。
> 本段**全是"视觉 → PLC"方向的写寄存器帧打包**（外加 FVAL 的一组读帧与解析）：PLC 发来的指令执行完以后，用这些函数把指令回显、结果码、偏移量或目标轴位写回 PLC。帧本身（MC/Modbus/FINS……的字节格式）由 CBB 二进制库 `CCommProRegXxx::PackWriteRegInfo` 生成（`CBBInclude/CommProRegBase.h:83-106`，只有头文件、没有源码），本段决定的是**写哪个地址、写几个值、每个值是多少、按什么顺序写**。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CCommProtocolXYDFast::PackRePlcTargetSearchFTGC | 21017–21203 | FTGC（目标候补搜索）结果：回显 + 成败；21144–21201 是注释掉的旧实现 |
| CCommProtocolXYDFast::PackRePlcTargetSearchFTGT | 21206–21391 | FTGT（目标搜索）结果，四种布局；21332–21389 是注释掉的旧实现 |
| CCommProtocolXYDFast::PackRePlcObjectSearchFOBJ | 21394–21582 | FOBJ（对象搜索）结果；21521–21580 是注释掉的旧实现 |
| CCommProtocolXYDFast::PackRePlcObjectSearchFCNT | 21585–21646 | FCNT 结果；**没有"轴随指令"分支**，总是写 CMD_DATA 起的 2 个值 |
| CCommProtocolXYDFast::PackRePlcTargetSearchFCNO | 21649–21710 | FCNO 结果，与 FCNT 同构（只写 2 个值） |
| CCommProtocolXYDFast::PackRePlcObjectSearchFTOC | 21713–21897 | FTOC（目标、对象同时定位）结果；双字成功码可配置（nReplySymbol） |
| CCommProtocolXYDFast::PackRePlcObjectSearchFOBC | 21899–22083 | FOBC（对象候补搜索）结果；nSuccessPatIndex 实际未用 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFACO | 22087–22302 | FACO 结果块（只含回显和结果，不含偏移）；nSendResult>2 时结果码=3 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFACOOVER | 22304–22417 | "一次对位精度"模式下的 FACO 结果：精度没达到时回复特殊码 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoAxisTogetherFACO | 22421–24064 | 轴随指令模式下的 FACO：触发、回显、结果、偏移量一帧写完；23243–24062 注释旧版 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFACOAxisPos | 24066–24738 | 把 FACO 偏移量（相对移动量）单独写到 MOVE_POS 区；可回填 UVW |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFACOBenchAxisPos | 24740–25948 | 居中对位（Bench）偏移量写到 MOVE_POS 的备份区（+8）；25429–25946 注释旧版 |
| （整段注释）CCommProtocolXYDFast::PackRePlcAlignMulResultInfoFACOAxisPos | 25950–26530 | 死代码：多组偏移写临时寄存器 [N, X,Y,D…] |
| CCommProtocolXYDFast::PackRePlcAlignPickReviseResultInfoFACOAxisPos | 26532–27309 | 拾取按上料方式修正的偏移量写到临时寄存器基址（3 个值） |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFALG(CString&,BOOL) | 27312–27495 | FALG 结果块（只含回显和结果）；27437–27494 注释旧版 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFALG(CString&,CPlatformAxisPos*,BOOL) | 27497–28454 | 轴随指令模式下的 FALG：触发、回显、结果加**绝对目标轴位**一帧写完；27898–28452 注释旧版 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFALGAxisPos | 28456–28805 | FALG 绝对目标轴位单独写到 MOVE_POS 区 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFALGBenchAxisPos | 28807–29190 | FALG 的居中对位偏移写到备份区（+8） |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFAAL | 29193–29374 | FAAL（连续自动对位）最终结果块；29316–29373 注释旧版 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFAALBenchAxisPos | 29376–29892 | FAAL 的居中对位偏移写到备份区（+8）；FVAL 也调用它 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFVAL | 29894–30016 | FVAL（虚拟自动对位）最终结果块 |
| CCommProtocolXYDFast::PackRePlcObjectPlatformPosFVAL | 30019–30050 | 跨工位：把对位后的对象点平台坐标写到 m_nObjAddr，布局 [N, X0,Y0, X1,Y1…] |
| CCommProtocolXYDFast::PackPlcGetObjectPlatformPosFVAL | 30052–30071 | 跨工位：从 m_nObjAddr 读 1+2N 个双字 |
| CCommProtocolXYDFast::AnalyzeAswPlcGetObjectPlatformPosFVAL | 30073–30110 | 解析上面的读回包，还原成 N 个 (X,Y) |
| CCommProtocolXYDFast::PackRePlcAlignVirtualMarkOffsetFVAL | 30112–30136 | 把虚拟 Mark 相对在线 Mark 的偏移写到临时寄存器基址 [N, dX0,dY0…] |
| CCommProtocolXYDFast::PackReAlignVirtualMarkOffsetFVAL | 30138–30166 | 同一组数据格式化成文本 "VirOffset …"，只用于界面和日志显示 |
| CCommProtocolXYDFast::PackPlcGetVirtualObjectOffsetFVAL | 30168–30187 | 从临时寄存器基址读 1+2N 个双字（虚拟偏移） |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFAAC | 30190–30366 | FAAC（连续对位 + 对象候补）最终结果块；30312–30365 注释旧版 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFAACBenchAxisPos | 30368–30824 | FAAC 的居中对位偏移写到备份区（+8）；单字分支错用 m_FAALParam |

本段用到的宏和常量（定义不在本段，列在这里方便对照）：

| 名称 | 定义处 | 值 |
|---|---|---|
| RREG_VISION_CMD_TRIGGER / _DATA / _PARAM_P1..P5 | RegisterAddressDef.h:100-106 | "0050"/"0052"/"0054"…"0062"（双字，每项占 2 个字） |
| RREG_PLATFORM_MOVE_POS_X/Y/D/TEMP | RegisterAddressDef.h:109-112 | "0064"/"0066"/"0068"/"0070" |
| RREG_PLATFORM_MOVE_POS_*_BACKUP | RegisterAddressDef.h:115-118 | "0072"/"0074"/"0076"/"0078"（= MOVE_POS_X + 8） |
| RREG_VISION_CMD_TRIGGER_WORD / _DATA_WORD / _P1..P4_WORD | RegisterAddressDef.h:249-254 | "0020"/"0021"/"0022"…"0025"（单字） |
| RREG_PLATFORM_MOVE_POS_X/Y/D/TEMP_WORD | RegisterAddressDef.h:257-260 | "0026"/"0028"/"0030"/"0032"（每项仍是 2 个字） |
| RREG_PLATFORM_MOVE_POS_*_BACKUP_WORD | RegisterAddressDef.h:263-265 | "0034"/"0036"/"0038"（= MOVE_POS_X_WORD + 8） |
| VISION_CMD_VAL_TRIGGERED / PLC_CMD_VAL_TRIGGERED | RegisterAddressDef.h:275,280 | 1 |
| eCmdVal…（双字模式的指令回显值） | CommProtocolProcess.h:432-452 | 见"指令回显值"表 |
| eVCmd…（单字模式的指令回显值） | CommProtocolProcess.h:531-550 | 见"指令回显值"表 |
| FxxxParam{m_strCmd,m_nCmdVal,m_nVCmdValue} | CommProtocolXYDFast.h:622-1136（GBK 编码） | 两个值在构造时写死成上面的枚举，查不到运行时改写它们的代码 |

## 工作原理

### 1. 两个开关决定四种寄存器布局

每个函数开头都按两个成员变量分支：

- `m_bRegType`：TRUE 表示**双字寄存器**（缺省值，CommProtocolProcess.cpp:32），FALSE 表示**单字寄存器**。
- `m_bReadWriteAxisPosWithCmd`：轴位置是否随指令一起读写（XML 键 `ReadWriteAxisPosWithCmd`，vsBaseVisionAlign.cpp:4033/6237）。

地址统一按 `m_nPLCBaseRegAddr + atoi(宏字符串)` 计算，宏是十进制字符串，`atoi("0050")=50`。各函数的起始地址和个数：

| 布局 | 起始偏移 | 写入内容（按寄存器顺序） | 字宽 |
|---|---|---|---|
| 双字 + 轴随指令 | +50 | [触发=1, 指令回显 m_nCmdVal, 结果码]，3 个双字 | PackWriteRegInfo 4 参数版（双字） |
| 双字 + 轴不随指令 | +52 | [指令回显 m_nCmdVal, 结果码]，2 个双字；之后由调用方另写触发 | 双字 |
| 单字 + 轴随指令 | +20 | [触发=1, 回显 m_nVCmdValue, 结果码]，3 个字 | bDWORD=FALSE |
| 单字 + 轴不随指令 | +21 | [回显 m_nVCmdValue, 结果码]，2 个字；之后另写触发 | 单字 |

出处：FTGC 21024-21138；FTGT 21213-21326；FOBJ 21402-21515；FTOC 21720-21833；FOBC 21906-22019；FACO 22094-22226；FALG 27319-27432；FAAL 29200-29311；FVAL 29901-30012；FAAC 30197-30307。
例外是 FCNT（21592-21642）和 FCNO（21656-21706）：不看 `m_bReadWriteAxisPosWithCmd`，**总是**写 +52（双字）或 +21（单字）起的 2 个值；调用方随后总是另写触发（vsXYDVisionAlign.cpp:29601、19992）。

### 2. 整数化：PackPlcParam（7322-7355，本段所有数值都经过它）

- 整数版：exp>0 时 n' = (int)(n·10^exp)，否则 n' = n。**指令回显、触发值、结果码都走整数版，用的是 `m_nCommUnitExp`**，缺省 0（CommProtocolProcess.h:21）。复刻时这个缺省值必须保持 0，否则触发值 1 会变成 10^exp。
- 浮点版：v = d·10^exp；v≥0 时取 (int)(v+0.5)，否则取 (int)(v−0.5)，即**四舍五入、远离零**，然后截成 32 位 int。
- 各轴的指数：X 用 `m_nCommXUnitExp`（缺省 4），Y 用 `m_nCommYUnitExp`（缺省 4），D/θ 用 `m_nCommDUnitExp`（缺省 5）（CommProtocolProcess.h:22-24）。按缺省值，1 个计数 = 0.1 µm（mm 单位）或 1e-5°。
- XY1Y2、X1X2Y 这类多电机平台：X1/X2 用 X 指数，Y1/Y2 用 Y 指数（22545-22549、22591-22595 等）。

### 3. 结果码与指令回显值

| 场景 | 双字（m_bRegType=1） | 单字（m_bRegType=0） |
|---|---|---|
| 成功 | 0 | 1 |
| 失败 | −1 | 2 |
| FACO 且 nSendResult>2（22116、22145、22183、22214） | 3 | 3 |
| FACOOVER 且 bPrecision（一次对位精度没达到） | nRePlcSymbol，取自 `optionInfo.m_nOneAlignPrecisionRePlcSymbol`，缺省 2，XML 键 `RePlcSymbol`（22332-22336、22363-22367） | 固定 3（22400-22403） |
| FTOC 成功 | nReplySymbol，取自 `m_nFTOCRePlcSymbol`，缺省 0，XML 键 `RePlcSymbolFTOC`（21742、21767） | 1 |

FTGC/FOBC 的 `nSuccessPatIndex` 在新旧代码里都没用到（21045 和 21927 的注释"Summer0922 双字模式下 成功回复0 失败回复-1"）。

指令回显值（双字用 m_nCmdVal，单字用 m_nVCmdValue；CommProtocolProcess.h:432-452、531-550）：

| 指令 | FTGT | FTGC | FOBJ | FOBC | FCNT | FCNO | FTOC | FACO | FALG | FAAL | FAAC | FVAL |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 双字 m_nCmdVal | 20 | 21 | 25 | 26 | 51 | 83 | 99 | 30 | 31 | 32 | 33 | 35 |
| 单字 m_nVCmdValue | 6 | 17 | 7 | 18 | 15 | 83 | 99 | 13 | 14 | 8 | 19 | 35 |

### 4. FACOOVER：一次对位的精度判定（22304-22417）

- 双字 + 轴随指令：+50 起写 [1, 30, r]，r = bPrecision ? nRePlcSymbol : (bResult ? 0 : −1)（22314-22344）。
- 双字 + 轴不随指令：+52 起写 [30, r]（22346-22376）。
- 单字：**不管是否轴随指令**，都从 +20 起写 3 个字 [1, 13, r]，r = bPrecision ? 3 : (bResult ? 1 : 2)（22382-22411）。
- 调用方：`ReportAlignResultFACOOver`（vsXYDVisionAlign.cpp:44874）。对位成功、但 `IsAlignPrecisionFinished()` 为假时，以 bPrecision=1 调用（34970-34973），意思是"偏移已经下发，精度还不够，请移动后再触发一次"。

### 5. 偏移量（相对移动量）的计算：FACOAxisPos / AxisTogetherFACO / 各 Bench / PickRevise 共用

输入：
- `platOffset`：XYD 平台坐标系下的对位偏移 Δ=(Δx, Δy, Δθ)，来自 `GetAlignPlatformPosOffset()`。
- `vpPlatAxisPos`：对位后的**绝对目标轴位** P=(x, y, θ)，来自 `GetAlignPlatformMovementResults()`（vsXYDVisionAlign.cpp:34757-34761）。

按 `m_eMidPlatformType` 分支：

1. **XYD 平台，或者 P==NULL、或者 m_pMidPlatformInfo==NULL**：直接写 Δ。顺序由 `m_eCmdParamOrderType` 决定：缺省 eCPOrderXYD 写 [Δx, Δy, Δθ]，eCPOrderYXD 写 [Δy, Δx, Δθ]。指数分别按物理轴取（X 用 XExp，不管它落在哪个槽位）（22463-22482）。default 分支（XYD 以外、下面三种以外的平台型号）也这样写。
2. **XY1Y2**：设 g(·) 为 `ConvertXYDPltfmPosToXY1Y2PltfmPos`，输出顺序是 (Y1, Y2, X)（vsAlignToolDef.h:1274）。令 S = P − Δ（起点，即当前位置），E = P（终点）。写入 [X(E)−X(S), Y1(E)−Y1(S), Y2(E)−Y2(S)]，**这个顺序不受 YXD 设置影响**（22514-22556）。前置检查的是 `m_SystemOptionCofing.m_pTempPlatformInfo != NULL`，为空就返回 FALSE。
3. **X1X2Y**：同上，用 `ConvertXYDPltfmPosToX1X2YPltfmPos`，写 [ΔX1, ΔX2, ΔY]（22558-22602）。
4. **X1X2Y1Y2**（4 轴）：先求 ΔX1、ΔX2、ΔY1（同上）。第 4 个值看 `GetEnableRelativeOffset()`：
   - 为 FALSE（非相对）：ΔY2' = −2·Δy − ΔY1（参考 Y 的方向为 eDirectPositive=1 时），否则 ΔY2' = 2·Δy − ΔY1（22649-22659）。
   - 为 TRUE（相对）：ΔY2' = Y2(E) − Y2(S)（22743）。
   - 取方向的字段不统一：AxisTogetherFACO 和各 Bench 用 `m_nPlatformY1CoordType`（22652、23051、24940、25261），FACOAxisPos 用 `m_nPlatformY2CoordType`（24277、24620）。
   - FACOAxisPos 会把这 4 个值（换算前的 double）回填到 `pUVW->m_d1..m_d4`（24300-24306、24357-24363）。

### 6. FACOAxisPos：偏移写到 MOVE_POS 区（24066-24738）

- 双字：+64 起写 3 个双字 [X槽, Y槽, D槽]，X1X2Y1Y2 写 4 个（+64…+70）（24080、24308、24410）。
- 单字：+26 起，**仍按双字写**（bDWORD=TRUE，24639、24728），即 3 个 32 位量占 +26…+31，4 轴时到 +33。
- 不写触发，也不写结果码。结果和触发由后续的 FACO 或 FACOOVER 帧负责。

### 7. AxisTogetherFACO：一帧写完触发、回显、结果和偏移（22421-24064）

先 `GetReadDataNum()`（45797）：双字带轴取 10，单字带轴取 12（不带轴分别是 7 和 6）。建一个全 0 数组，偏移按第 5 节算好后，由 `TransAxisCmdData`（45823）填到数组**尾部**，再覆盖前三个元素：

- **双字**，+50 起 10 个双字：

| 偏移 | +50 | +52 | +54 | +56 | +58 | +60 | +62 | +64 | +66 | +68 |
|---|---|---|---|---|---|---|---|---|---|---|
| 值 | 1 | 30 | 0/−1/3 | 0 | 0 | 0 | 0 | X槽 | Y槽 | D槽 |

  X1X2Y1Y2 时共 11 个双字，第 4 轴落在 +70（22606、22697）。
- **单字**，+20 起 12 个字：[1, 13, 1/2/3, 0, 0, 0, X_lo, X_hi, Y_lo, Y_hi, D_lo, D_hi]，轴值在 +26…+31。X1X2Y1Y2 时共 14 个字，第 4 轴落在 +32、+33（23007、23095）。拆分规则见 `DoubleWordToWord`（45741）：int32 的低 16 位放在**低地址**、高 16 位放在高地址，两半都按 INT16 有符号存。
- **P2…P5（单字时是 P2…P4）一律写 0**，会覆盖 PLC 原有的值。
- 如果 `m_bReadWriteAxisPosWithCmd` 为假，`TransAxisCmdData` 直接返回 FALSE（45825），整个函数失败。调用方只在轴随指令模式下才调用它（vsXYDVisionAlign.cpp:45022-45025）。

**例**（双字、轴随指令、XYD、缺省指数，FACO 成功，Δ=(0.0123 mm, −0.5 mm, 0.01°)）：+50 起写 [1, 30, 0, 0, 0, 0, 0, 123, −5000, 1000]。单字模式同一数据：+20 起写 [1, 13, 1, 0, 0, 0, 123, 0, −5000, −1, 1000, 0]（−5000 = 0xFFFFEC78，低字 0xEC78、高字 0xFFFF）。

### 8. 居中对位（Bench）备份区：FACO/FALG/FAAL/FAAC 的 Bench 函数

- 地址：双字 base+64+8 = +72，单字 base+26+8 = +34（24754、25072、28821、29008、29389、29642、30381、30575），正好是 `RREG_PLATFORM_MOVE_POS_*_BACKUP(_WORD)`。
- 条件：`bAlignBench==FALSE || bResult==FALSE || P==NULL || m_pMidPlatformInfo==NULL` 时直接写 platOffset（按 XYD/YXD 顺序）；否则按第 5 节做平台换算（24761、25080）。
- 只有 FACOBench 处理 X1X2Y1Y2（24900-25028、25223-25391）。FALG、FAAL、FAAC 的 Bench 版把这个分支注释掉了，于是走 default，写 3 个原始的 XYD 偏移。
- 单字模式下 FACOBench 的 X1X2Y1Y2 分支用 bDWORD=FALSE 写（25305、25376），其余分支都用双字。
- 调用时机：选项 `m_bEnableAlignBenchCenter`（XML 键 `EnableAlignBenchCenter`）为真时，**在所有其他写入之前**先写（vsXYDVisionAlign.cpp:44890、45004、45617、46007）。

### 9. PickRevise：写到临时寄存器基址（26532-27309）

`m_nPLCTempBaseRegAddr` 是**绝对地址**，不加 m_nPLCBaseRegAddr（26547、26930）。写 3 个双字，单字模式也用双字（27302）。换算方式同第 5 节，不过只有 XYD、XY1Y2、X1X2Y 三个分支，X1X2Y1Y2 走 default。调用方先写 FACOAxisPos，再写本帧，最后写 FACO 结果（vsXYDVisionAlign.cpp:45281-45319）。

### 10. FALG：写绝对目标轴位（不是偏移）

- `FALG(axis)`（27497-28454，轴随指令模式）：结构和 AxisTogetherFACO 相同，+50 起 10 个双字或 +20 起 12 个字，区别是轴值为**绝对目标轴位 P**：XYD 直接写 (x, y, θ)，按 YXD 规则排序；XY1Y2 写 g(P) 得到的 [X, Y1, Y2]；X1X2Y 写 [X1, X2, Y]。X1X2Y1Y2 没有分支，走 default 写原始 XYD。`bResult==FALSE` 或 `m_pMidPlatformInfo==NULL` 时也写原始 XYD 的 P（27531）。
- `FALGAxisPos`（28456-28805）：同样的轴值单独写到 +64（双字）或 +26（单字，按双字写，28794）。
- 调用顺序（vsXYDVisionAlign.cpp:46007-46078）：Bench → 轴随指令时只写 FALG(axis)；否则先写 FALGAxisPos、再写 FALG 结果、最后写触发。

### 11. FAAL / FAAC / FVAL 的最终结果

这三个函数只写第 1 节的结果块（29193、30190、29894）。连续对位过程中"下发目标轴位 → 等 PLC 到位 → 再拍"的写轴操作由 `PackPlcWriteDrivePlatformMoveToAbsPos`（16458/16620）完成，不在本段。最终回复的顺序（vsXYDVisionAlign.cpp:45610-45672，FVAL 见 vsXYDVisionAlign_Ex.cpp:4700-4765）：
1. Bench 备份区（若启用）。FVAL 调的是 FAALBench。
2. 若 `bResult && GetEnableAlnTargetOffset() && GetEnableAlnSendTargetOffsetToPLC()`，用 `PackPlcWriteDrivePlatformMoveToAbsPosBackup`（19219）写目标补偿后的绝对位置。
3. FAAC 另外：`bResult && m_bEnablePlatformFit` 时写 `FAACFitAxisPos`（30827，属于下一个分片）。
4. 写结果块。
5. 轴不随指令时另写触发。

### 12. FVAL 跨工位点位交换（30019-30187）

- **对象点平台坐标**写到 `m_nObjAddr`（绝对地址，来自配置 `m_CommRegAddr[i].m_nObjAddr`，vsBaseVisionAlign.cpp:30030）：布局为 [N, X0, Y0, X1, Y1, …]，共 1+2N 个双字，**不管 m_bRegType，始终按双字写**（30041）。N 按 CommUnitExp 换算；X 和 Y **都按 XExp 换算**（30037-30038）。
- 读取：`PackPlcGetObjectPlatformPosFVAL` 读 1+2N 个（30062，3 参数的读接口，按缺省推定为双字）。`AnalyzeAsw…` 先检查返回个数为奇数、等于 1+2N 且 ≥3（30090），然后 Xi = raw/10^XExp、Yi = raw/10^XExp（30101-30102）。首元素 N **不参与校验**，点数以本机 `GetPosNum()` 为准。
- **虚拟 Mark 偏移**写到 `m_nPLCTempBaseRegAddr`：[N, dX0, dY0, …]，X 用 XExp、Y 用 **YExp**（30125-30126）。读回走 `PackPlcGetVirtualObjectOffsetFVAL`（30168），解析时复用上面的 `AnalyzeAsw…`，Y 又改用 XExp（vsXYDVisionAlign_Ex.cpp:5520-5546）。
- `PackReAlignVirtualMarkOffsetFVAL` 只拼一行显示文本 `头+"VirOffset"+(分隔符+参数)…+尾`，参数由 `PackParam`（3782/3821）格式化，正数带 "+"，nDataLenType==1 时补零到 10 位。这行文本只送 `PackSendTranslateInfo` 显示。

### 13. 写入时序、握手与失败处理（来自调用方）

- 每次写入都是一次独立的"请求→应答"：`CommunicateSendWriteRegStr`（vsXYDVisionAlign.cpp:41976）先 LockShareComm，再 SendCommInfo，接着 `ReceiveCommRepeat` 收应答，最后用 `AnalyzeAswPlcWriteReg`（CommProtocolXYDFast.cpp:13397）判定。任一步失败就返回 FALSE，**后面的写入全部跳过，这一步本身也不重试**。因此触发位不会被置上，留给 PLC 侧超时处理。
- **轴不随指令**：先写数据（Bench → 偏移或轴位 → 回显和结果），**最后**单独写触发：`PackPlcWriteSetVisionCmdTrigger`（13461），双字写 +50=1，单字写 +20=1。这样保证 PLC 看到触发时数据已经就位。
- **轴随指令**：触发位放在本次写入的最低地址，与回显、结果、轴值同帧写出，不再单独写触发。单字模式下的 FACOOVER 自带触发，轴不随指令时调用方还会再写一次触发（44946-44953）。
- 典型的 FACO 序列（vsXYDVisionAlign.cpp:44997-45078）：
  - 轴随指令：[Bench] → AxisTogetherFACO。
  - 轴不随指令：[Bench] → FACOAxisPos(+64) → FACO(+52) → 触发(+50)。

## 接口与调用关系

**本段调用**：
- CommProtocolXYDFast.cpp：PackPlcParam(7322/7336)、SetWriteRegTranslateResultInfo(7678)、SetReadRegTranslateResultInfo(7801)、SetAnalyzeAswReadRegTransInfo(7874)、GetReadDataNum(45797)、TransAxisCmdData(45823)、DoubleWordToWord(45741)、PackParam(3782/3821)。
- CBB：`m_pCommProRegBase->PackWriteRegInfo / PackReadRegInfo / AnalyzeAswReadReg`（CommProRegBase.h:83-106，二进制库）。
- 平台换算：CPlatformXY1Y2Info / CPlatformX1X2YInfo / CPlatformX1X2Y1Y2Info 的 Convert…（vsAlignToolDef.h:1212/1274/1356），以及 GetEnableRelativeOffset（1343）。

**调用本段**（都在 vsXYDVisionAlign.cpp，另注明的除外）：
- FTGT：15006/15268；FTGC：17002/17253；FCNO：19975；FOBJ：20883/43543；FOBC：22460/25905；FTOC：25805；FCNT：29584。
- FACO 系列：ReportAlignResultFACOOver 44874（Bench、FACOAxisPos、FACOOVER/FACO）；ReportAlignResultFACO 44981（Bench、AxisTogether 或 AxisPos+FACO）；ReportAlignPickReviseResultFACO 45248；FACOAxisPos 另有 71136 一处调用。
- FAAL：45620/45652，以及 vsXYDVisionAlign_Ex.cpp:4713；FAAC：45893/45939；FALG：46010/46027/46043/46057。
- FVAL：vsXYDVisionAlign_Ex.cpp:4748/4858/4888/4915/5466/5490/5520/5546。

## 复刻要点

1. **地址**：base + {50, 52, 64, 72} 用于双字；base + {20, 21, 26, 34} 用于单字。`m_nObjAddr` 和 `m_nPLCTempBaseRegAddr` 是绝对地址，不加 base。
2. **结果码**：双字为 0 / −1 / 2（精度，可配置）/ 3（FACO 的 nSendResult>2）；单字为 1 / 2 / 3。FTOC 的双字成功码可配置（缺省 0）。指令回显值见第 3 节的两张表，**双字和单字用的不是同一套码**。
3. **取整**：四舍五入、远离零，再截成 int32；指数 X=4、Y=4、D=5，D 的单位是度。多电机平台的 Y1/Y2 用 Y 指数。整数参数（触发、回显、结果码）也乘 10^CommUnitExp，缺省 0。
4. **轴值的字宽**：单字模式下，MOVE_POS 区和临时寄存器仍写 32 位双字（低字在低地址）；结果块、回显、触发写单字。例外是 FACOBench 的 X1X2Y1Y2 单字分支，见疑点 4。
5. **YXD 顺序**只影响"直接写 Δ 或 P"的分支：只交换 X、Y 两个槽位，指数仍跟着物理轴走。平台换算分支固定按 [X…, Y…] 写。
6. **AxisTogether 帧**里 P2–P5 写 0，和数据一起整块写出；X1X2Y1Y2 时帧长 +1 个双字（单字模式 +2 个字），第 4 轴在 +70（双字）或 +32（单字）。
7. **写入顺序**：Bench → 偏移或轴位 →（可选的临时寄存器或补偿备份）→ 回显和结果 →（轴不随指令时）触发。任一步失败立刻中止、不重试、不写触发。
8. **FVAL**：读写都按双字；点数 N 放在首元素，但读回时不校验 N；对象点的 X、Y 都用 XExp。虚拟偏移写入时 Y 用 YExp、读回时用 XExp。要逐字节兼容，这两处不对称也得原样保留，或者确认现场 XExp==YExp 后再统一。
9. bResult=FALSE 时，Bench 函数仍然写 platOffset（按理应为 0 或无效值）；FALG 函数仍然写 P。PLC 侧可能依赖这一行为，需要原样复刻。

## 疑点与缺陷

1. **FACOAxisPos 单字分支的 X1X2Y1Y2（非相对）把 ΔX2 填进了第 3、4 槽**（24634-24637）。前面算好的 dY2 没有使用，Y1、Y2 两个轴拿到的都是 X2 的增量。
2. Y2 公式的方向判据不统一：FACOAxisPos 用 m_nPlatformY2CoordType，其余函数用 m_nPlatformY1CoordType（22652 和 24277 对比）。另外，非相对分支用了 −2Δy − ΔY1 这个特殊式子，而相对分支直接用换算差，从命名看两者可能写反了。
3. 平台换算前检查的是 `m_SystemOptionCofing.m_pTempPlatformInfo`，实际使用的却是 `m_pMidPlatformInfo`（例如 22516 和 22534）。前者为空会返回 FALSE；后者为空的情况由外层条件拦截。
4. 单字模式下 FACOBench 的 X1X2Y1Y2 分支用 bDWORD=FALSE 写 4 个单字（25305、25376），轴值会被截成 16 位，而且和其他所有轴位写法不一致。
5. FAACBench 的单字分支使用 `m_FAALParam`（30571），m_strCmdName 被写成 FAAL。这只影响日志，属于复制粘贴错误。
6. FALG(axis) 的双字分支没有设置 m_strCmdName（27516-27519），翻译日志记录的是 3 个轴值而不是整帧（27701）。
7. FALGAxisPos 没有检查 vpPlatAxisPos 是否为 NULL，`bResult==FALSE` 时直接解引用（28478-28483），P 为空时会崩溃。FALG(axis) 在 27504 检查过。
8. FALG、FAAL、FAAC 的 Bench 版以及 PickRevise 都不支持 X1X2Y1Y2，会悄悄退化成写 3 个原始的 XYD 值。
9. 进入 FACO 的 `nSendResult>2 → 3` 分支的调用只出现在注释里（vsXYDVisionAlign.cpp:34959），所以这个分支实际上是死代码。头文件里 FTGC/FOBC 的 nSuccessPatIndex 缺省值写的是 1，cpp 注释写的是 0，而这个参数根本没有使用（CommProtocolXYDFast.h:2581/2594）。
10. 单字模式的 FACOOVER 无论是否轴随指令，都从 TRIGGER_WORD 起带触发写；轴不随指令时调用方会再写一次触发，触发一共写两次。这对 PLC 无害，但复刻时要知道。
11. `AnalyzeAswPlcGetObjectPlatformPosFVAL`：局部变量 nRegAdrr 没有使用，nRecPosNum 读出来也没有校验。N=0 时 nDataNum=1，必定不满足 ≥3 的检查，于是返回失败。
12. `SetWriteRegTranslateResultInfo` 在单字加轴随指令的情况下会改写 vnWriteData[5..7]（7709-7717）。它在打包之后才执行，不影响发出的帧，但这是一个有副作用的日志函数。
13. 每个函数都留着大段注释掉的旧实现：旧版从 CMD_DATA 起写、没有触发位，`GetReadDataNum()-1` 的写法也已废弃。旧版说明以前的协议没有"触发位与数据同帧"的设计。现场的老 PLC 程序如果还按旧格式工作，需要关掉轴随指令，改用"先写数据再写触发"的路径。
