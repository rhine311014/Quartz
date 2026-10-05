# comm-CommProtocolXYDFast-04 PLC 寄存器回复打包（第 4/6 段，CommProtocolXYDFast.cpp 30534–39955）

> 范围：`VisionASM10/CommProtocolXYDFast.cpp` 第 30534–39955 行（9422 行，已逐段全部读完）。
> 本段全部是“视觉 → PLC”方向的**寄存器写包**（以及二维码的读包/解包），即 BetterVision 在 PLC 直连寄存器协议（`IsPlcProtocolType()`）下，对 FAAC/FXYA/FGTC/FGAP/FWDR/FGTP/FGTW/FGOW/FCHB/FCHC/FDRP/FDRS/FPEP/FPCP/FPRN/FALP/FMCO/FQRC 等指令的**回复帧**怎样排布。
> 段首 30534 落在 `PackRePlcAlignResultInfoFAACBenchAxisPos`（30368 起）内部，段尾 39955 落在 `PackRePlcAlignResultInfoFALPAxisPos` 的单字分支 switch 中间（XY1Y2 分支起于 39956，属下一段）。
> 约 45% 的行是整段注释掉的旧函数（FAHL/FABO/FAAO/旧 FALP 多位置/检测距离），已读，列为死代码。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFAACBenchAxisPos（尾部） | 30368–30824（本段 30534–30824） | FAAC“对位基准中心”轴量写到**备份移动位置寄存器**（双字 B+72 / 单字 B+34）；本段含双字分支 default 收尾和完整单字分支 |
| 　└（注释）case ePlatformX1X2Y1Y2 四轴版 | 30728–30788 | 死代码：4 轴增量写 4 个值 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFAACFitAxisPos | 30826–31223 | FAAC“平台拟合”偏差写到**临时寄存器** T（3 个值，失败写 0） |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFXYA | 31225–31415 | FXYA 指令/结果回复（含 WithCmd 三值帧）；31355–31414 为注释掉的旧版本 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFXYABenchAxisPos | 31417–31811 | FXYA 对位基准中心轴量写备份移动位置寄存器，逻辑同 FAACBench |
| （注释）PackRePlcAlignResultInfoFAHL | 31813–31870 | 死代码：标准两值回复 |
| （注释）PackRePlcAlignResultInfoFABO(strInfo,bResult) | 31872–31934 | 死代码：标准两值回复 |
| （注释）PackRePlcAlignResultInfoFABO(strInfo,platOffset,bResult,vpPlatAxisPos) | 31936–32580 | 死代码：旧版“指令+轴量”合帧（用 TransAxisCmdData） |
| （注释）PackRePlcAlignResultInfoFABOAxisPos | 32582–33380 | 死代码：轴量写 MOVE_POS；33368 把 size 当地址传（bug，但已注释） |
| （注释）PackRePlcAlignResultInfoFAAO | 33382–33442 | 死代码：标准两值回复 |
| （注释）PackRePlcAlignResultInfoFAAOAxisPos | 33444–34231 | 死代码：轴量写 MOVE_POS |
| CCommProtocolXYDFast::PackPlcReadQRCode | 34234–34269 | 打包读二维码寄存器（强制单字，读 (N+1)/2 个字） |
| CCommProtocolXYDFast::PackRePlcReadQRCode | 34271–34326 | FQRC 结果回复；单字分支有逗号运算符 bug |
| CCommProtocolXYDFast::AnalyzeAswPlcReadQRCode(CString, vector<int>&) | 34328–34363 | 解析读二维码应答，校验字数 |
| CCommProtocolXYDFast::AnalyzeAswPlcReadQRDoubleCode | 34365–34381 | 解析并拆成两个 ID |
| CCommProtocolXYDFast::AnalyzeAswPlcReadQRCode(CString, CString&) | 34384–34400 | 解析成单个 ID 字符串 |
| CCommProtocolXYDFast::IntQRCodeToDoubleString | 34402–34537 | 寄存器字 → 字节流 → 前半/后半两个 ID（滤掉文件名非法字符） |
| CCommProtocolXYDFast::IntQRCodeToString | 34540–34629 | 寄存器字 → 字节流 → 单 ID（不可见字符替换成全角“？”） |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFGTCAxisPos | 34632–34697 | FGTC 数据：X/Y/D 三值写 MOVE_POS |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFGTC | 34700–34756 | FGTC 指令/结果回复 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFGAPAxisPos | 34759–34857 | FGAP 数据：X/Y/D 三值写 MOVE_POS（尾部注释旧版） |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFGAP | 34859–34939 | FGAP 指令/结果回复 |
| CCommProtocolXYDFast::PackRePlcGetSearchWorldRadiusFWDRRadius | 34942–35000 | FWDR 数据：半径 1 个值写 MOVE_POS_X |
| CCommProtocolXYDFast::PackRePlcGetSearchWorldRadiusFWDR | 35001–35059 | FWDR 指令/结果回复 |
| CCommProtocolXYDFast::PackRePlcGetTargetImagePosFGTPPos | 35061–35192 | FGTP 数据：多点图像坐标(含 2 组辅助点)+轴位写临时寄存器 |
| CCommProtocolXYDFast::PackRePlcGetTargetPlartformPosFGTWPos | 35194–35312 | FGTW 数据：多点平台坐标+轴位写临时寄存器 |
| CCommProtocolXYDFast::PackRePlcGetObjectWorldPosFGOWAxisPos | 35314–35378 | FGOW 数据：X/Y 两值写 MOVE_POS |
| CCommProtocolXYDFast::PackRePlcGetTargetPlartformPosFGTW | 35380–35435 | FGTW 指令/结果回复 |
| CCommProtocolXYDFast::PackRePlcGetTargetImagePosFGTP | 35436–35492 | FGTP 指令/结果回复 |
| CCommProtocolXYDFast::PackRePlcGetObjectWorldPosFGOW | 35493–35551 | FGOW 指令/结果回复 |
| CCommProtocolXYDFast::PackRePlcACFInspectFCHB | 35553–35746 | FCHB（ACF 检测）回复，3 值帧（第三值恒 0）；尾部注释旧版 |
| CCommProtocolXYDFast::PackRePlcACFInspectFCHBD | 35749–35801 | FCHB 距离列表写 MOVE_POS（调用方已注释，实为死代码） |
| CCommProtocolXYDFast::PackRePlcACFInspectFCHBAreaInspectSubResult | 35804–35882 | 面积检测子结果列表写临时寄存器（无调用者） |
| CCommProtocolXYDFast::PackRePlcACFInspectFCHC | 35886–36081 | FCHC 回复，同 FCHB；尾部注释旧版 |
| CCommProtocolXYDFast::PackRePlcFDRP | 36084–36145 | FDRP 标准两值回复 |
| CCommProtocolXYDFast::PackRePlcFDRS | 36147–36208 | FDRS 标准两值回复 |
| CCommProtocolXYDFast::PackRePlcClearProductFPEP | 36211–36267 | FPEP（清空产品）标准两值回复 |
| CCommProtocolXYDFast::PackRePlcProductCopyFPCP | 36269–36325 | FPCP（复制产品）标准两值回复 |
| CCommProtocolXYDFast::PackRePlcProductRenameFPRN | 36327–36383 | FPRN（重命名产品）标准两值回复 |
| （注释）PackRePlcAlignInspectDistanceInfo | 36385–36516 | 死代码：线-线距离写备份寄存器 |
| （空注释占位）“FALG 打包” | 36518–36522 | 只有两行注释，无代码 |
| （注释）PackRePlcMulAlignPosResultInfoFALPAxisPos(旧, vector<CPlatformXYDAxisPos>) | 36524–36932 | 死代码：旧多位置 3 值/点帧，地址 T+100 |
| CCommProtocolXYDFast::PackRePlcMulAlignPosResultInfoFALPAxisPos | 36934–37494 | FALP 多位置（多扩展）列表写临时寄存器，返回整型数组与首地址 |
| CCommProtocolXYDFast::PackRePlcMulAlignPosResultInfoFMCOAxisPos | 37496–38031 | FMCO 多补偿偏差列表写临时寄存器 |
| （空注释占位）“FALP 打包” | 38033–38037 | 只有注释 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFMCO | 38039–38098 | FMCO 指令/结果回复 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFALP(strInfo,bResult) | 38101–38332 | FALP 指令/结果回复（三态结果）；尾部注释旧版 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFALP(strInfo,vpPlatAxisPos,bResult) | 38334–39336 | WithCmd 模式：触发+指令+结果+绝对轴位**一帧写完**；38749–39334 注释旧版 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFALPAxisPos（前部） | 39338–（延续到下一段） | 非 WithCmd：3 个绝对轴位写 MOVE_POS（本段读到单字分支 XYD case 为止） |
| 宏 RREG_*（RegisterAddressDef.h:73–129、169–216） | — | 双字/单字寄存器偏移表，见“寄存器地图” |
| 宏 VISION_CMD_VAL_TRIGGERED = 1（RegisterAddressDef.h:280） | — | 视觉触发位写入值 |
| 枚举 eCPOrderXYD=0 / eCPOrderYXD=1（CommProtocolProcess.h:642–646） | — | 指令参数顺序 |

## 工作原理

### 1. 两种寄存器模式与地址表（m_bRegType）

`m_bRegType`（CommProtocolProcess.h:1037，SetPLCRegType 设置）：TRUE=“双字模式”，FALSE=“单字模式”。所有函数先按它二分。B=`m_nPLCBaseRegAddr`（PLC 基地址），T=`m_nPLCTempBaseRegAddr`（临时寄存器**绝对**地址，来自通信配置 `m_lTempRegAddress`，vsBaseVisionAlign.cpp:30552/30565 等），二者独立配置。

| 用途 | 双字模式偏移（每项 2 个字） | 单字模式偏移 |
|---|---|---|
| 视觉触发 VISION_CMD_TRIGGER | B+50 | B+20 |
| 视觉指令 VISION_CMD_DATA | B+52 | B+21 |
| 视觉参数 P1/P2/P3/P4 | B+54/56/58/60（P5=62） | B+22/23/24/25 |
| 移动位置 X/Y/D（MOVE_POS） | B+64/66/68 | B+26/28/30（仍是双字值，lo/hi 两字） |
| 备份移动位置 X/Y/D（MOVE_POS_*_BACKUP） | B+72/74/76 | B+34/36/38 |
| 临时寄存器 | T | T |
| 二维码区 | `m_nQRRegAddr`（绝对，不加 B） | 同左 |

注意：“+8”的写法（`RREG_PLATFORM_MOVE_POS_X + 8`，30381/31430/31623/30575）在双字表里落在 0072=X_BACKUP，在单字表里落在 0034=X_BACKUP_WORD，两种模式都正好对齐备份区。

### 2. 数值编码（整数化倍率、取整、字长、字序）

- `PackPlcParam(int&, double d, e)`（CommProtocolXYDFast.cpp:7336）：若 e>0，v = d·10^e（`pow(10.0,e)`，double 运算）；否则 v=d（**负指数被忽略，不做除法**）。取整为**四舍五入远离零**：v≥0 → (int)(v+0.5)，v<0 → (int)(v−0.5)。
- `PackPlcParam(int&, int n, e)`（7322）：若 e>0，(int)(n·10^e) 截断；否则原样。**指令码与结果码也走这个函数并乘 `m_nCommUnitExp`**——缺省 `m_nCommUnitExp=0`，所以通常不变；若现场把它设成非零，-1 会变成 -10^e。
- 倍率来源 `m_CommProtocolParam`（CommProtocolProcess.h:21–24 缺省）：`m_nCommUnitExp=0`，`m_nCommXUnitExp=4`，`m_nCommYUnitExp=4`，`m_nCommDUnitExp=5`；界面把 X 幂钳到 ≥1（DlgCommParamSetting.cpp:194）。即缺省 mm×10⁴、度×10⁵ 后取整。
- 字长：`m_pCommProRegBase->PackWriteRegInfo(..., bDWORD)`。TRUE=每个整数占 32 位（2 字）；FALSE=每个整数占 16 位。**4 参数重载（不带 bDWORD）**由 CBB DLL 实现（CBBInclude/CommProRegBase.h:85，无源码），从配套的 `SetWriteRegTranslateResultInfo(...,TRUE)` 推断为双字。
- 单字模式下“轴位/坐标”一律用 bDWORD=TRUE 写（如 31802、34688、35183），即坐标永远是 32 位；只有“触发/指令/结果”在单字模式下是 16 位。
- WithCmd 合帧在单字模式下要手工拆字：`DoubleWordToWord`（45741）把 int32 拆成 **低字在前、高字在后**（各为有符号 int16）。
- 平台轴量顺序：`m_eCmdParamOrderType==eCPOrderYXD` 时，3 值帧写成 [Y, X, D]（X 放 [1]、Y 放 [0]），XYD 时 [X, Y, D]；X 用 X 幂、Y 用 Y 幂、D 用 D 幂（与位置无关）。FGTC/FGAP/FWDR/FGOW/FGTP/FGTW 数据帧**不理会** YXD 设置，永远 X 在前。

### 3. 指令回显与结果码约定（两种模式不同！）

| 模式 | 指令寄存器写什么 | 成功 | 失败 | 其他 |
|---|---|---|---|---|
| 双字 | `m_nCmdVal`（PLC 指令码） | 0 | -1 | FALP 三态：bResult==2 → 2 |
| 单字 | `m_nVCmdValue`（视觉响应码） | 1 | 2 | FALP 三态：bResult==2 → 3 |

FALP(strInfo,bResult) 的三态（38154–38165、38223–38234）：双字 {1→0, 2→2, 其它→-1}；单字 {1→1, 2→3, 其它→2}。但其 WithCmd 分支仍用 `bResult?0:-1` / `bResult?1:2`，bResult==2 会被当成成功。

本段涉及的缺省码值（CommProtocolProcess.h:425–499 / 525–594；现场可能被配置覆盖，以 Job 配置为准）：

| 指令 | m_nCmdVal（双字回显） | m_nVCmdValue（单字回显） |
|---|---|---|
| FAAL | 32 | 8 |
| FAAC | 33 | 19 |
| FXYA | 37 | 23 |
| FALP | 38 | 29 |
| FMCO | 94 | 94 |
| FGAP | 24 | 16 |
| FGTC | 63 | 69 |
| FWDR | 61 | 71 |
| FGOW | 62 | 72 |
| FGTW | 91 | 91 |
| FGTP | 93 | 93 |
| FCHB | 57 | 32 |
| FCHC | 65 | 73 |
| FDRP | 64 | 74 |
| FDRS | 203 | 203 |
| FQRC | 85 | 85 |
| FPEP / FPCP / FPRN | 87 / 88 / 89 | 87 / 88 / 89 |

### 4. 回复帧的三种形状

**(a) 标准两值回复**（FXYA/FGTC/FGAP/FWDR/FGTW/FGTP/FGOW/FDRP/FDRS/FPEP/FPCP/FPRN/FMCO/FQRC/FALP，非 WithCmd）：
- 双字：在 B+52 起写 2 个 DWORD：[cmdVal, 0/-1]（结果实际落在 P1=B+54）。
- 单字：在 B+21 起写 2 个 16 位字：[VCmd, 1/2]（结果落在 P1_WORD=B+22）。
- 写完后由调用方再单独写触发（`SetVisionPlatformTrigger`，如 vsXYDVisionAlign.cpp:45760、46167、67868）。

**(b) WithCmd 三值回复**（`m_bReadWriteAxisPosWithCmd==TRUE`，FXYA 31236–31323、FCHB 35562–35649、FCHC 35896–35985、FALP 38111–38206）：
- 双字：B+50 起 3 个 DWORD：[1, cmdVal, 0/-1]；单字：B+20 起 3 个字：[1, VCmd, 1/2]。触发位与指令在同一个写包里，调用方不再单独写触发。

**(c) FCHB/FCHC 非 WithCmd**（35597–35615、35657–35676、35931–35949、35993–36011）：`nDataNum=3` 但只赋了前两个，第三个值为 0。双字：B+52 起 [57/65, 0/-1, 0]（顺带把 P2=B+56 清 0）；单字：B+21 起 [32/73, 1/2, 0]（清 B+23）。`nSuccessPatIndex` 形参被忽略（Summer0922 注释掉了候补索引）。

### 5. 数据区帧（先于结果写入）

| 函数 | 地址 | 内容（每项双字，按顺序） |
|---|---|---|
| FAACBench / FXYABench | 双字 B+72；单字 B+34 | 3 值：XYD 平台 = platOffset(X,Y,D) 按 XYD/YXD 排序；XY1Y2 = [ΔX1, ΔY1, ΔY2]；X1X2Y = [ΔX1, ΔX2, ΔY]；其它平台同 XYD |
| FAACFit | T | 3 值：XYD/default = platOffset；**XY1Y2、X1X2Y 分支体被注释，写 0,0,0**；失败写 0,0,0 |
| FGTCAxisPos / FGAPAxisPos | MOVE_POS（B+64 / B+26） | [X, Y, D]（调用方传的是 imagePos，见疑点） |
| FWDRRadius | MOVE_POS_X | [R]（取 platOffset.m_dPosX，X 幂） |
| FGOWAxisPos | MOVE_POS | [X, Y] |
| FGTPPos | T | [n, (idx, imgX, imgY, aux0X, aux0Y, aux1X, aux1Y)×n, (idx, axisX, axisY)×n]，共 10n+1 |
| FGTWPos | T | [n, (idx, X, Y, D)×n, (idx, axisX, axisY, axisD)×n]，共 8n+1 |
| FALP 多位置 | T | 每个扩展块 [n, (i+1, X, Y, D)×n]，YXD 时 (i+1, Y, X, D)；块首尾相接 |
| FMCO 多位置 | T | [n, (pos+1, X, Y, D)×n]，pos 取 pair.second，YXD 时 X/Y 互换 |
| FALPAxisPos | MOVE_POS | 3 个**绝对**轴位（XYD/YXD 排序或 XY1Y2/X1X2Y 换算后的电机轴） |
| FCHBD（死） | MOVE_POS | 距离列表，X 幂 |
| FCHBAreaInspectSubResult（无调用） | T | [k, r1..rk]，双字 0/-1；单字 16 位 1/2 |

其中 idx/计数也经 `PackPlcParam(int, m_nCommUnitExp)`。FGTP/FGTW 在 bResult=FALSE 时 n=0，只写 [0] 一个值。

### 6. 多平台换算公式（Bench 增量 vs 绝对）

设 A=(x,y,θ) 为 `vpPlatAxisPos` 给出的 XYD 平台轴位（对位后终点），O=platOffset。F₁=`CPlatformXY1Y2Info::ConvertXYDPltfmPosToXY1Y2PltfmPos`（输出顺序 Y1,Y2,X，vsAlignToolDef.h:1274），F₂=`CPlatformX1X2YInfo::ConvertXYDPltfmPosToX1X2YPltfmPos`（输出 X1,X2,Y，vsAlignToolDef.h:1212）。
- Bench（30638–30726、31493–31581、31686–31774）：起点 S=A−O，终点 E=A；写 Δ=F(E)−F(S)，即电机空间相对移动量：XY1Y2 写 [X1(E)−X1(S), Y1(E)−Y1(S), Y2(E)−Y2(S)]，幂 (X,Y,Y)；X1X2Y 写 [ΔX1, ΔX2, ΔY]，幂 (X,X,Y)。
- FALP 合帧 / FALPAxisPos（38431–38494、39600–39662）：写 F(A) 本身（绝对电机轴位），不是增量。
- 进入换算分支的前提：`bResult && bAlignBench && A≠NULL && m_pMidPlatformInfo≠NULL`；但换算分支内部只判 `m_SystemOptionCofing.m_pTempPlatformInfo != NULL`，否则 `return FALSE`（整包不发）。
- 降级路径（Bench：bAlignBench/bResult 为假或指针空）仍写 platOffset（不是 0）；Fit 降级写 0。

### 7. FALP 多位置（多扩展）细节（36934–37494）

- 扩展数 E=`vv.size()`，每扩展点数 n 取 `vv[0].size()`（所有扩展用同一个 n）。
- 每块长度 4n+1；若 `200 < nPickMutiExMode < 300` 且 n < mode%100，则块补零到 1+4·(mode%100)（固定槽位数，便于 PLC 定址）。
- 块拼接后：双字分支用 4 参数 PackWriteRegInfo，单字分支 bDWORD=TRUE；整数组通过引用 `vnInfo` 返回，首地址通过 `nRegAddr` 返回。调用方（vsXYDVisionAlign.cpp:46136–46144）**不用 strSend**，而是 `CommunicateWriteReg(nCommIndex, vnSend, ..., nRegAddr, true, false)` 直接按数组写（可能分包）。
- 索引写 i+1（1 起，按列表顺序），不写原始位置号；FMCO 写 pair.second+1。

### 8. WithCmd 合帧：PackRePlcAlignResultInfoFALP(strInfo, vpPlatAxisPos, bResult)（38334–38747）

- 总长 N=`GetReadDataNum()`（45797）：双字 10、单字 12（仅在 WithCmd 时有意义；非 WithCmd 时 `TransAxisCmdData` 直接返回 FALSE → 整包失败）。
- 先算 3 个轴值，再 `TransAxisCmdData`（45823）放到帧尾：双字 → [N-3..N-1]；单字 → 每值拆 lo/hi，占 [N-6..N-1]。
- 帧头：[0]=1（触发），[1]=cmd（双字 m_nCmdVal / 单字 m_nVCmdValue），[2]=结果（0/-1 或 1/2），其余 0。
- 地址：双字 B+50，单字 B+20。核对：双字 [7..9] 落在 50+14=64=MOVE_POS_X；单字 [6..11] 落在 20+6=26=MOVE_POS_X_WORD，与非 WithCmd 的数据区完全重合——WithCmd 只是把“数据区+结果+触发”合成一次连续写，P2..P5（或 P2..P4_WORD）被清 0。

### 9. 二维码读取（34234–34629）

- 读包：不管 m_bRegType，强制单字（`bRegType = FALSE` 写死，34244）；从绝对地址 `m_nQRRegAddr` 读 W=(N+1)/2 个 16 位字，N=`m_nQRRegAddrNum`（字符数）。
- 解包：`AnalyzeAswReadReg(..., W, ..., FALSE)`，返回值个数必须等于 W，否则 `eAswCmdErr`。
- 字节序：每字取 (int16) 后拆 hi=(s>>8)&0xFF、lo=s&0xFF；`m_bHightLowerAddrChange` 为 FALSE 时**低字节在前**（lo, hi），TRUE 时高字节在前。字节流长 2W；若 2W≠N（N 为奇数），把最后一个字节置 0。
- 单 ID（IntQRCodeToString）：逐字节，`char` 为有符号；32 ≤ c < 128 原样，其它（含 0 填充、≥0x80）替换成全角“？”。**不在 NUL 处截断**。
- 双 ID（IntQRCodeToDoubleString，20230328 LN15）：字节流按 size/2 一分为二，前半→ID1，后半→ID2；只保留 32≤c<128 且不属于 `" * / : < > ? \ |` 的字符，其余**直接删除**（先替成 "?" 再 Replace 掉）。
- FQRC 回复（34271）：双字 B+52 [85, 0/-1]；单字分支见疑点 1。

### 10. 回复时序（调用方 vsXYDVisionAlign.cpp，与本段函数配合）

以 FAAC 为例（45880–45940）：①若 `m_bEnableAlignBenchCenter` → 写 Bench 到备份区；②若对位成功且启用目标补偿下发 → `PackPlcWriteDrivePlatformMoveToAbsPosBackup`（另一段）；③若成功且 `m_bEnablePlatformFit` → 写 Fit 到 T；④写 FAAC 结果；⑤非 WithCmd → `SetVisionPlatformTrigger` 写触发。每一步都是“写 → 等 PLC 写应答（CommunicateSendWriteRegStr）”，任何一步失败即中止、不再写触发。
FXYA（45725–45763）、FGTC（17757–17784）、FGAP（26828–26857）、FGTP（31184–31207）、FGTW（31295–31318）、FWDR（64117–64137）、FGOW（64406–64426）、FMCO（67839–67868）同理：**数据区 → 结果 → 触发**。FALP 单点（46327–46378）：WithCmd 用合帧一次写；否则 FALPAxisPos → FALP 结果 → 触发。

## 接口与调用关系

本段调用：
- `CCommProtocolXYDFast::PackPlcParam`（7322 / 7336）——全部数值编码。
- `m_pCommProRegBase->PackWriteRegInfo / PackReadRegInfo / AnalyzeAswReadReg`（CBBInclude/CommProRegBase.h:83–106，各 PLC 协议子类在 DLL 中实现，如三菱/欧姆龙/基恩士/台达/富士/CC-Link）。
- `SetWriteRegTranslateResultInfo`（7678）、`SetReadRegTranslateResultInfo`（7801）、`SetAnalyzeAswReadRegTransInfoID`（8005）——只做界面/日志翻译。
- `GetReadDataNum`（45797）、`TransAxisCmdData`（45823）、`DoubleWordToWord`（45741）。
- `CPlatformXY1Y2Info::ConvertXYDPltfmPosToXY1Y2PltfmPos`、`CPlatformX1X2YInfo::ConvertXYDPltfmPosToX1X2YPltfmPos`（vsAlignToolDef.h:1274/1212）。

调用本段（vsXYDVisionAlign.cpp）：FAACBench 45893、FAACFit 45925、FXYABench 45728、FXYA 45743、PackPlcReadQRCode 46567/68582/68646、AnalyzeAswPlcReadQRCode 46621/68605、AnalyzeAswPlcReadQRDoubleCode 68665、PackRePlcReadQRCode 60802（ReportSaveQRCodeFQRC）、FGTCAxisPos 17757、FGTC 17771、FGAPAxisPos 26828、FGAP 26843、FWDRRadius 64117、FWDR 64131、FGTPPos 31184、FGTP 31195、FGTWPos 31295、FGTW 31306、FGOWAxisPos 64406、FGOW 64420、FCHB 43827（传 nSuccessPatIndex+1）、FCHC 44363、FDRP 44426、FDRS 44485、FPEP 42577、FPCP 42923、FPRN 43149、FALP 多位置 46136、FMCOAxisPos 67839、FMCO 67853/67880、FALP 46151/46185/46330/46361、FALPAxisPos 46346。FCHBD 的调用（44286/44306）在注释块中；FCHBAreaInspectSubResult 无调用者。

## 复刻要点

1. **两套编码并存**：m_bRegType 决定基址表（双字 50/52/54/64/72，单字 20/21/22/26/34）、回显的是 m_nCmdVal 还是 m_nVCmdValue、结果码 0/-1 还是 1/2（FALP 0/2/-1 或 1/3/2）。必须同时实现，不能“统一成一种”。
2. 单字模式：触发/指令/结果为 16 位；坐标始终 32 位（低字在前）。双字模式全部 32 位。
3. 取整：d·10^e（double、pow(10,e)）后 ±0.5 截断；e≤0 不缩放；整型参数乘 10^e 截断。X/Y/D 各用各的幂，与写入槽位无关（YXD 只换槽位不换幂）。
4. 时序：数据区写成功 → 结果写成功 → 最后写触发=1；WithCmd 时一帧从触发寄存器写到 MOVE_POS_D（双字 10 个 DWORD / 单字 12 个字），中间 P2–P5 清零。
5. FCHB/FCHC 非 WithCmd 写 3 个值，第三个 0 会覆盖 P2（双字 B+56 / 单字 B+23），PLC 程序可能依赖“被清零”。
6. Bench 写备份区、写增量；FALP/FALPAxisPos 写绝对；FAACFit 写 T 且 XY1Y2/X1X2Y 平台恒为 0。首期 XYD 平台：Bench/Fit 都直接写 platOffset 的 X、Y、D（按 XYD/YXD 排序）。
7. 多位置列表（FGTP 10n+1、FGTW 8n+1、FALP 4n+1 每扩展+2xx 补零、FMCO 4n+1）必须逐字段同构，索引 1 起；FALP 多位置所有扩展取 vv[0] 的点数。
8. 二维码：强制单字读 (N+1)/2 字、绝对地址、默认低字节在前；单 ID 不截 NUL、不可见字符变全角“？”（产品 ID 会进文件名/日志，若要逐字节一致需照抄）；双 ID 前后半分、删非法文件名字符。
9. 失败语义：FGTP/FGTW 失败只写计数 0；FAACFit 失败写 0；Bench 失败写 platOffset；FALP 合帧失败仍写轴位。
10. 指令码数值以现场 Job 配置为准，表中为代码缺省值。

## 疑点与缺陷

1. **FQRC 单字分支逗号运算符**（34319）：`if (!PackWriteRegInfo(strInfo, addr, size, data),FALSE)` 条件恒为 FALSE，返回值被丢弃；且调用的是 4 参数（推测双字）重载，于是 [85, 1/2] 可能按 2 个 DWORD 写到 B+21..B+24，而日志按单字记录。复刻时需用现场抓包确认 PLC 实际收到的形状。
2. **ePlatformXY + YXD 角度槽位写死**：FALP 多位置 37144、37422，FMCO 37695、37960 写 `vnWriteData[4 + 1*4]`（常量 8）。n=1 时向量长 5 → 越界写（未定义行为/堆破坏）；n≥2 时第 2 点的 D 被反复覆盖。
3. FALP 多位置用 vv[0].size() 作所有扩展的点数（36951/37226），其它扩展点数少 → `at()` 抛异常；多则静默丢点。
4. FAACBench/FAACFit 的单字分支取 `m_FAALParam`（30571、31031），复制粘贴错误；仅影响日志里的指令名。
5. FAACFit 的 XY1Y2 / X1X2Y case 体整段注释（30904–30992、31099–31187），这两类平台拟合量恒写 0。
6. `vbAreaInspectSubResult.size() < 0`（35811）、`nDataNum < 0`（35758）永不成立；FCHBD 空向量会以 0 个数据调用 PackWriteRegInfo。
7. FALP 三态只在非 WithCmd 分支生效；WithCmd 分支把 bResult==2 当成功（38130、38197）。另外 BOOL 传 2 的语义（推测“需换盘/部分成功”）本段无法确认。
8. 换算分支判 `m_SystemOptionCofing.m_pTempPlatformInfo`，用的却是 `m_pMidPlatformInfo`（如 30640/30658）——判错指针。
9. FGTC/FGAP AxisPos 的形参名叫 platOffset，调用方传的是 imagePos（17757、26828），像素值也乘 X/Y 长度幂写出；PLC 侧需按同样倍率还原。
10. FGTP/FGTW Pos、FALP 多位置不调用 SetWriteRegTranslateResultInfo，界面日志里看不到这些数据帧。
11. 二维码：`SetReadRegTranslateResultInfo(m_nQRRegAddr, m_nQRRegAddrNum, m_bRegType)`（34266）用字符数和全局模式记日志，与实际读的 (N+1)/2 个单字不符；双字分支 `bRegType=FALSE` 写死成死代码，且其 PackReadRegInfo 传的是 N 而不是计算出的 nRegAddrNum（34250）。
12. 调用侧（本段外）：vsXYDVisionAlign.cpp:46198 FALP 多位置失败路径写触发的条件是 `if (WithCmd)`，与成功路径 `if (!WithCmd)` 相反，疑似写反；FAAC 时序里 Bench 与“目标补偿”（PackPlcWriteDrivePlatformMoveToAbsPosBackup）似都写备份区，可能互相覆盖——需在对应分片核实。
13. 注释掉的 FABOAxisPos 单字版（33368）把 `vnWriteData.size()` 当寄存器地址传入；已是死代码。
14. 本段**没有** MMVA 相关代码；“视觉下发轴位”在本段只表现为 Bench（备份区增量）、FALPAxisPos / FALP 合帧（MOVE_POS 绝对位）。
