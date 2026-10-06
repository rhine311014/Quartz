# process-vsXYDVisionAlign-05 对位主流程（PLC 指令执行体）第 5/8 段（行 38661–48498）

源文件：`VisionASM10/vsXYDVisionAlign.cpp`（UTF-8 BOM）。本段主体是“**通信原语 + 各指令的结果回写（Report*）**”，外加品种管理（FPEP/FPCP/FPRN）、二维码（FQRC/FQRI）、目标固定补偿（FAFO）三组完整执行体。下文行号都指这个文件，除非另外写明。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| （上一函数尾） | 38661–38663 | 上一段函数的 `return TRUE; }` |
| vcXYDVisionAlign::SetAndSaveVirtualMarkOffset | 38667–38805 | 把“对象 Mark → 虚拟 Mark”的偏移写进当前产品参数、存盘，再交给对位工具 |
| （注释掉）CommuciateWaitCamMove | 38813–38884 | 旧的“&WAT 等相机到位”，死代码 |
| vcXYDVisionAlign::CommParamGetPlatformAxisAbsPos | 38886–38897 | 取协议层缓存的“随指令带来的轴位” `m_CurPlatformXYDAxisPos` |
| （注释掉）旧 CommuciateGetPlatformAxisAbsPos | 38899–39128 | 死代码 |
| vcXYDVisionAlign::CommuciateGetPlatformAxisAbsPos | 39130–39397 | 主动读平台 XYD 当前轴位（MNPS），分 PLC 寄存器 / 串口文本两路 |
| vcXYDVisionAlign::CommParamGetPlatformAxisAbsPosBackup | 39399–39410 | 取缓存的备用轴位 `m_CurPlatformXYDAxisPosBackup` |
| （注释掉）旧 CommuciateGetPlatformAxisAbsPosBackup | 39413–39713 | 死代码 |
| vcXYDVisionAlign::CommuciateGetPlatformAxisAbsPosBackup | 39715–39957 | 主动读备用轴位（MPSB） |
| vcXYDVisionAlign::CommuciateDrivePlatformAxisMove | 39959–40289 | 视觉驱动平台走到目标绝对轴位（MMVA），并轮询等 PLC 回“到位” |
| vcXYDVisionAlign::CommuciateGetCamPlatformAxisAbsPos | 40292–40564 | 读两台相机轴的 XY 位置 |
| vcXYDVisionAlign::CommuciateGetCamPlatformAxisAbsPosAll | 40567–40813 | 读全部 N 个位置的相机轴 XY |
| vcXYDVisionAlign::CommuciateGetDmCodeBoardAbsPos | 40815–40995 | 从 PLC 读二维码靶标的板坐标和图像尺寸，并生成 3×3 图像网格点 |
| vcXYDVisionAlign::CommuciateSendDmCodeBoardAbsPos | 40997–41066 | 把本机靶标板坐标和图像尺寸写给 PLC（供另一台 PC 用） |
| （注释掉）旧 CommuciateGetBoardPosForTarFixOffset | 41069–41171 | 死代码 |
| vcXYDVisionAlign::CommuciateGetBoardPosForTarFixOffset | 41173–41250 | 读 FAFO 用的基准靶标板坐标（跨 PC 模式） |
| （注释掉）旧 CommuciateGetTargetImagePos | 41252–41338 | 死代码 |
| vcXYDVisionAlign::CommuciateGetTargetImagePos | 41340–41458 | 读远端目标的图像坐标和轴位（跨 PC 模式） |
| （注释掉）旧 CommuciateGetTargetPlatformPos | 41460–41546 | 死代码 |
| vcXYDVisionAlign::CommuciateGetTargetPlatformPos | 41548–41662 | 读远端目标的平台坐标和轴位（跨 PC 模式） |
| vcXYDVisionAlign::CommuciateGetProductSize | 41666–41906 | 读产品尺寸，**复用相机轴寄存器读取** |
| （注释掉）旧 CommunicateSendReadRegStr | 41908–41943 | 死代码（旧版失败后会重发一次） |
| vcXYDVisionAlign::CommunicateSendReadRegStr | 41945–41973 | 读寄存器原语：加锁 → 发 → 收 → 解锁 |
| vcXYDVisionAlign::CommunicateSendWriteRegStr | 41976–42038 | 写寄存器原语，并检查 PLC 的写应答 |
| vcXYDVisionAlign::CommunicateWriteReg | 42040–42145 | 大块数据按“单次最大寄存器数”分包写 |
| vcXYDVisionAlign::ClearPlcPlatformTrigger | 42147–42171 | PLC 指令触发寄存器写 0 |
| vcXYDVisionAlign::SetVisionPlatformTrigger | 42173–42197 | 视觉响应触发寄存器写 1 |
| vcXYDVisionAlign::SetPlcManualSearch | 42199–42225 | 写“手动搜索中”标志（只在 PLC 协议下写） |
| vcXYDVisionAlign::CommShakeHands | 42227–42253 | 通信握手 |
| （注释掉）旧 CommunicateSendShakeHandsStr | 42255–42323 | 死代码 |
| vcXYDVisionAlign::CommunicateSendShakeHandsStr | 42325–42391 | 握手的发送、接收与解析 |
| vcXYDVisionAlign::OnlineProductEmptyFPEP | 42393–42558 | FPEP 清空品种 |
| vcXYDVisionAlign::ReportProductEmptyFPEP | 42560–42616 | 回复 FPEP |
| vcXYDVisionAlign::OnlineProductCopyFPCP | 42618–42904 | FPCP 复制品种 |
| vcXYDVisionAlign::ReportProductCopyFPCP | 42906–42965 | 回复 FPCP |
| vcXYDVisionAlign::OnlineProductRenameFPRN | 42967–43130 | FPRN 重命名品种（名称从寄存器读） |
| vcXYDVisionAlign::ReportProductRenameFPRN | 43132–43191 | 回复 FPRN |
| （注释掉）旧 ReceiveProductNamePlcReg | 43193–43338 | 死代码 |
| vcXYDVisionAlign::ReceiveProductNamePlcReg | 43340–43495 | 从临时寄存器读品种名 |
| vcXYDVisionAlign::ReportObjectSearchResultFOBJALGOrACO | 43497–43597 | FOBJ 搜索后立即对位时，回复“搜索结果 + 对位轴位” |
| vcXYDVisionAlign::ExecuteAlignAfterFOBCAndFTGC | 43603–43697 | FOBC/FTGC 拍完照后立即算对位并回复 |
| vcXYDVisionAlign::ExecuteAlignAfterFOBJAndFTGT | 43699–43764 | FOBJ/FTGT 拍完照后立即算对位并回复 |
| （注释掉）ReportObjectSearchResultFOBM | 43766–43815 | 死代码 |
| vcXYDVisionAlign::ReportACFInspectResultFCHB | 43817–43879 | 回复 FCHB（ACF 检测，带成功模板号） |
| vcXYDVisionAlign::ReportSetProductExposureFSPE | 43882–43939 | 回复 FSPE |
| （注释掉）ReportObjTarSearchResultFPCB | 43941–43990 | 死代码 |
| vcXYDVisionAlign::ReportAlignResultFWEL | 43993–44065 | 回复 FWEL（焊接）：偏移 + 结果 |
| vcXYDVisionAlign::ReportAlignResultFSOL | 44067–44139 | 回复 FSOL：偏移 + 结果 |
| （注释掉）ReportPCBPrecisionFPIS | 44142–44192 | 死代码 |
| vcXYDVisionAlign::ReportPCBPrecisionFCPI | 44194–44250 | 回复 FCPI |
| （注释掉）ReportACFInspectResultFCHBD | 44252–44351 | 死代码（带距离和子结果的 FCHB） |
| vcXYDVisionAlign::ReportACFInspectResultFCHC | 44353–44409 | 回复 FCHC |
| vcXYDVisionAlign::ReportResultFDRP | 44413–44472 | 回复 FDRP |
| vcXYDVisionAlign::ReportResultFDRS | 44475–44531 | 回复 FDRS |
| vcXYDVisionAlign::ReportProductInspectFINS | 44533–44591 | 回复 FINS |
| vcXYDVisionAlign::ReportSetProductVirtualAlnFVAS | 44593–44651 | 回复 FVAS |
| （注释掉）ReportTargetSearchResultFTGM | 44653–44701 | 死代码 |
| vcXYDVisionAlign::ReportResetResult | 44704–44759 | 回复 FRST（复位） |
| vcXYDVisionAlign::ReportCommResultFCHK | 44761–44812 | 回复 FCHK（通信检查） |
| vcXYDVisionAlign::ReportCalTargetFixOffsetFAFO | 44817–44872 | 回复 FAFO（只带结果的重载） |
| vcXYDVisionAlign::ReportAlignResultFACOOver | 44874–44978 | FACO“精度未达标”专用回复 |
| vcXYDVisionAlign::ReportAlignResultFACO | 44981–45110 | 回复 FACO（对位偏移 / 轴位） |
| （注释掉）ReportAlignMulResultFACO | 45112–45244 | 死代码 |
| vcXYDVisionAlign::ReportAlignPickReviseResultFACO | 45248–45359 | 拾取按上料方式对位：额外写一组“拾取修正偏差” |
| （注释掉）FAAO / FOLC / FABO | 45361–45588 | 死代码 |
| vcXYDVisionAlign::ReportAlignResultFAAL | 45590–45704 | 回复 FAAL（视觉自驱对位的最终结果） |
| vcXYDVisionAlign::ReportAlignResultFXYA | 45709–45795 | 回复 FXYA |
| （注释掉）ReportAlignResultFAAB | 45798–45863 | 死代码 |
| vcXYDVisionAlign::ReportAlignResultFAAC | 45869–45990 | 回复 FAAC（可带拟合轴位） |
| vcXYDVisionAlign::ReportAlignResultFALG | 45992–46111 | 回复 FALG（带轴位） |
| vcXYDVisionAlign::ReportMulAlignPosResultFALP | 46114–46238 | 回复 FALP 多位置（多组 XYD，分包写） |
| vcXYDVisionAlign::ReportAlignResultNumberFALP | 46241–46311 | 回复 FALP（带结果个数） |
| vcXYDVisionAlign::ReportAlignResultFALP | 46314–46413 | 回复 FALP（单个位置） |
| vcXYDVisionAlign::OnlineSaveQRCode | 46415–46544 | FQRC：从 PLC 读 SN，追加写进 CSV |
| （注释掉）旧 OnlineSaveQRCode | 46546–46996 | 死代码（寄存器按 4 字节拆成 ASCII） |
| vcXYDVisionAlign::ReportInspectQRCodeFQRI | 46999–47093 | 回复 FQRI（码内容 + 状态） |
| vcXYDVisionAlign::OnlineInspectQRCode | 47096–47544 | FQRI：拍照读码 → 存 CSV → 回复 |
| vcXYDVisionAlign::TargetSearchForTarFixOffset | 47546–47934 | FAFO 目标侧：用二维码靶标把图像中心换算成板坐标 |
| vcXYDVisionAlign::ObjectSearchForTarFixOffset | 47936–48321 | FAFO 对象侧：把同一板坐标反算到对象图像，当作对象 Mark |
| vcXYDVisionAlign::CaculateTarFixOffset | 48323–48481 | FAFO 计算：算目标固定补偿并存盘 |
| vcXYDVisionAlign::OnlineCalTargetFixOffsetFAFO | 48483–(下一分片) | FAFO 入口，本段只含开头 16 行（清状态栏）；后续在下一分片 |

常量（定义在别的文件）：`COMM_WAIT_TIME = 30000` ms（vsBaseVisionAlign.h:119），`INSPECTCANDIDATENUM = 5`（vsAlignToolDef.h:30），`MAX_CODE_LENGTH = 512`（svCodeDM.h:13 等）。

## 工作原理

### 1. PLC 寄存器握手与“回复”的统一模板（核心时序）

**触发方向**：
- PLC 把它的指令块写到 `基址+RREG_PLC_CMD_TRIGGER`（双字协议 `0000`，单字协议也是 `0000`）。
- 视觉轮询到触发=1 后，**先立刻 `ClearPlcPlatformTrigger`（写 0）**（6914），再去执行指令。

**回复方向**：本段所有 `Report*` 在 PLC 协议（`IsPlcProtocolType()`）下都套同一模板。
1. （可选）`m_bEnableAlignBenchCenter` 打开时，先写“基准中心”轴位块（`PackRePlc...BenchAxisPos`）。
2. 写数据块：偏移或轴位，函数名带 `...AxisPos`。
3. 写结果块：`PackRePlcXxx(strSend, bResult)`。
4. `SetVisionPlatformTrigger`：在 `基址+RREG_VISION_CMD_TRIGGER` 写 1（双字 `0050`，单字 `0020`）。
5. 生成“翻译日志”，`PackSendTranslateInfo`。
6. 记录耗时 `SaveUseTimeStatic(1,"回复指令耗时")`。

**`m_bReadWriteAxisPosWithCmd`（合体模式）**：由协议层决定结果写在哪里（参见 CommProtocolXYDFast.cpp:22087）。
- 合体模式：一次写 `VISION_CMD_TRIGGER` 起的 3 个寄存器 `[1, cmdVal, result]`（有的指令还会接上轴数据），所以**不再单独置视觉触发**。
- 分体模式：结果写 `VISION_CMD_DATA`（`0052`）起的 `[cmdVal, result]`，然后单独置触发。

**结果码**：
- 0＝成功，-1＝失败。
- FACO 的 `nSendResult>2` 时结果码为 3。
- FACOOver 在 `bPrecision` 时结果码改成 `m_nOneAlignPrecisionRePlcSymbol`（缺省 2）（CommProtocolXYDFast.cpp:22115–22118、22331–22336）。

**串口 / 文本协议**：打包文本后 `SendCommInfo`，**不等应答**。

**各回复函数的写入序列**（“触发”指单独调用 SetVisionPlatformTrigger）：

| 函数 | Bench 块 | 数据块 | 结果块 | 触发 |
|---|---|---|---|---|
| FOBJALGOrACO 43497 | – | 合体：`PackRePlcObjectSearchFOBJ_ALG_ACO`（数据和结果一次写）；分体：`PackRePlcAlignAfterSearchAxisPos` | 分体：`PackRePlcObjectSearchFOBJ` | 仅分体 |
| FCHB 43817 / FCHC 44353 | – | – | `PackRePlcACFInspectFCHB/C(b, nSuccessPatIndex+1)`（模板号从 1 起） | 仅分体 |
| FWEL 43993 / FSOL 44067 | – | `...FWEL/FSOLAxisPos(platOffset,b)` | `...FWEL/FSOL(b)` | **总是** |
| FSPE/FCPI/FDRP/FDRS/FINS/FVAS/FRST/FCHK/FAFO/FPEP/FPCP/FPRN | – | – | 单块 | **总是** |
| FACO 44981 | 可选 | 合体：`PackRePlcAlignResultInfoAxisTogetherFACO`（一次写）；分体：`...FACOAxisPos(platOffset,b,pAxis)` | 分体：`...FACO(b,nSendResult)` | 仅分体 |
| FACOOver 44874 | 可选 | `...FACOAxisPos(platOffset,b,pAxis,pUVW)`（**不区分**合体 / 分体） | `bPrecision ? FACOOVER(b,TRUE,symbol) : FACO(b)` | 仅分体 |
| PickReviseFACO 45248 | 可选 | `...FACOAxisPos` + `...PickReviseResultInfoFACOAxisPos(platOffsetPickResive)`（写临时寄存器） | `...FACO(b)` | 仅分体 |
| FAAL 45590 | 可选 `...FAALBenchAxisPos` | 当 b 成功且 `GetEnableAlnTargetOffset()` 且 `GetEnableAlnSendTargetOffsetToPLC()` 时：`PackPlcWriteDrivePlatformMoveToAbsPosBackup(pTargetOffset)`（写备用轴寄存器） | `...FAAL(b)` | 仅分体 |
| FAAC 45869 | 可选 | 同 FAAL 的 TargetOffset；再加：b 成功且 `m_bEnablePlatformFit` 时写 `...FAACFitAxisPos(b,platOffset,pAxis)` | `...FAAC(b)` | 仅分体 |
| FXYA 45709 | 可选 | – | `...FXYA(b)` | 仅分体 |
| FALG 45992 / FALP 46314 | 可选（仅 FALG） | 合体：`...FALG/FALP(pAxis,b)`（一次写）；分体：`...AxisPos(pAxis,b)` | 分体：`...(b)` | 仅分体 |
| FALP 多位置 46114 | – | 成功：`PackRePlcMulAlignPosResultInfoFALPAxisPos(..., vnSend, nRegAddr, vv, b, m_nPickMutiExMode)`，再 `CommunicateWriteReg(vnSend, nRegAddr, bRegType=true, bOffsetAddr=false)` 分包写 | `...FALP(b)` | 成功：仅分体；**失败：仅合体（条件写反了）** |
| FALP 结果个数 46241 | – | `...NumberInfoFALPAxisPos(pAxis,n)` | `...NumberInfoFALP(n)` | 总是 |
| FQRI 46999 | – | 成功时 `PackRePLC_InspectQRCode(vCode)` | `PackRePlc_InspectQRCodeStatus(b)` | 总是 |

另外两点：
- FACO 和 FACOOver 在 `m_bIsExecuteFixTargetCheck` 为真（标定关联验证中）时**直接 return TRUE，不回复**（44876、44987）。
- 翻译日志的取值：FAAC 传 `(bAlignBench || m_bEnablePlatformFit)`（45968）；FCHC 的翻译漏了模板号（44388）。

### 2. 通信原语

**CommunicateSendReadRegStr（41945）**
- 步骤：`LockShareComm` → `SendCommInfo(bLog)` → `ReceiveCommRepeat` → `Unlock`。
- 发送失败记 `eCommSendDataErr`；接收失败或状态不是 `eCommSucceed` 记 `eCommRecvDataErr`。
- **不重发**（旧版有一次重发，已注释掉 41908）。
- 记录耗时，级别 2。

**CommunicateSendWriteRegStr（41976）**
- 空串直接视为成功。
- 收到应答后用 `AnalyzeAswPlcWriteReg` 校验；校验失败记 `eCommProRegAnalysizeWriteResultErr`。

**CommunicateWriteReg 分包（42040）**
- 每个数据占的寄存器数：`size = bRegType ? 2 : 1`。
- 单次最多发的数据个数：`max = 100`；若 `m_CommRegAddr[0].m_nMaxWriteRegAddrNum ≥ 2`，则 `max = MaxWriteRegAddrNum / size`（整除）。
- 发送次数：`times = ⌈N/max⌉`。
- 第 i 包的起始地址：`addr_i = nRegAddr + size·max·i`。
- 每包都经 `PackPlcWriteReg(str, vnSend, addr_i, bRegType, bOffsetAddr)` 打包，并检查写应答；失败时 return FALSE，**不设错误码**。

**ClearPlcPlatformTrigger / SetVisionPlatformTrigger（42147 / 42173）**
- 分别写 `PLC_CMD_TRIGGER = 0` 和 `VISION_CMD_TRIGGER = 1`。
- 常量：`PLC_CMD_VAL_TRIGGERED = 1`，`PLC_CMD_VAL_NOT_TRIGGERED = 0`（RegisterAddressDef.h:274–280）。

**SetPlcManualSearch（42199）**
- 仅 PLC 协议下写“手动搜索”标志；调用方在弹出手动搜索框前后分别写 TRUE / FALSE（644、655）。

**CommShakeHands（42227）**
- 执行期间 `m_bOMLCommShakeHands = true`。
- 流程：`PackPlcShakeHands` → 发送并接收 → `AnalyzeAswPlcShakeHands`。

### 3. 读轴位（XYD / 备用 / 相机轴 / 产品尺寸）

**两种来源**：
- 被动：`CommParamGetPlatformAxisAbsPos` 取协议层在解析触发指令时缓存的轴位。只有当 `m_bCmdParamAxisPosEanble = TRUE`（指令参数里带了轴位）时才用。
- 主动：`CommuciateGetPlatformAxisAbsPos` 发读命令。

**PLC 路（39145）**
- 先 `PackGetPlatformAbsPos` 生成 MNPS 翻译串。
- 打包读命令：`m_bEnableCommCustomization`（联得定制）为真用 `PackPlcGetPlatformAbsPos_LianDe` / `AnalyzeAsw..._LianDe`，否则用普通版。
- 发送并接收后解析。解析失败时日志 `nParam = -1`，错误码 `eCommProRegAnalysizeReadDataErr`；成功时日志 `nParam = 0, X, Y, D`。
- **PLC 路没有重试。**

**串口路（39247）**
- 发送后以 `Sleep(2)` 轮询 `ReceiveCommInfo`，超过 `COMM_WAIT_TIME = 30 s` 记 `eCommRecvDataTimeOut`。
- `m_bStopNow` 为真时直接 return FALSE，**不设错误码**。
- 解析失败时，最多重发 `min(m_nCommReSendTimes, 10)` 次；全部失败记 `eCommAnalysizeRecvDataErr`。

**其它读取函数**：
- 备用轴（MPSB）39715：结构相同，没有联得分支。
- 相机轴 40292：`PackPlcGetCamPlatformAbsInfo` / `AnalyzeAswPlcGetCamPlatformAbsPos`。日志里固定访问 `at(0)` 和 `at(1)`，所以**只适用两台相机**。
- 全部相机轴 40567：`PackPlcGetCamPlatformAbsInfoAll(str, nPositionNum)`。
- 产品尺寸 41666：**直接复用相机轴寄存器**（`PackPlcGetCamPlatformAbsInfo`），产品尺寸 = 两组 XY。

### 4. MMVA：视觉驱动平台到目标轴位（FAAL / FCLB 下发轴位、等到位的底座）

函数 `CommuciateDrivePlatformAxisMove(pTarget, pPre)`，39959。

**PLC 路步骤**：
1. 下发目标：
   - 合体模式：一次写 `PackPlcWriteDrivePlatformMove(str, pos, pre)`（目标轴位和运动指令一起）。
   - 分体模式：先写 `PackPlcWriteDrivePlatformMoveToAbsPos(str, pos, pre)`（目标轴位），再写 `PackPlcWriteDrivePlatformMove(str)`（运动指令），最后 `SetVisionPlatformTrigger`。
   - `pPre` 是上一次的轴位，协议层可能据此换算增量（具体换算见协议分片）。
2. 生成 MMVA 翻译日志。
3. 轮询到位：每轮先清 `m_dstrTranlateResultInfo`。
   - `m_bStopNow` 为真则 return FALSE。
   - 打包 `PackPlcReadDrivePlatformMoveCompleted`：从 `PLC_CMD_TRIGGER` 起读 `GetReadDataNum()` 个寄存器。
   - `Lock` → `SendCommInfo(bLog=FALSE)` → `ReceiveCommRepeat` → `Unlock`。
   - `AnalyzeAswPlcDrivePlatformMoveCompleted` 返回 `eAswSucceed`：完成且成功；返回 `eAswUnkown`：完成但失败；其它（例如 PLC 还没触发）继续轮询。
   - 每轮 `Sleep(1)`，总超时 `COMM_WAIT_TIME = 30000` ms，超时记 `eCommRecvDataTimeOut`。
4. 结束后 `ClearPlcPlatformTrigger`。
5. 失败时日志 `MMVA -1`，错误码 `eCommProRegAnalysizeReadDataErr`；成功时日志 `MMVA 0`，记录“驱动轴运动耗时”。

**PLC 侧的到位应答格式**（CommProtocolXYDFast.cpp:19733）：
- 双字：`[触发=1, MMVA cmdVal, 0=OK]`。
- 单字：`[触发, VCmdValue, 1=OK / 2=NG]`。
- cmdVal 对不上返回 Unknown，也就是按失败结束。

**串口路**：`PackDrivePlatformMoveToAbsPos` → 发送 → 等应答 → `AnalyzeAswDrivePlatformMoveToAbsPos`，失败按 `m_nCommReSendTimes` 重发。

### 5. 跨 PC 交换目标 / 靶标数据（`optionInfo.m_nTarInfoCommModeInDiffPC == 1`）

- `CommuciateGetTargetImagePos`（41340）：读 `vnPosIndex / vImagePos / vPlatformAxis`。
- `CommuciateGetTargetPlatformPos`（41548）：读 `vnPosIndex / vCoordPos / vPlatformAxis`。
- `CommuciateGetBoardPosForTarFixOffset`（41173）：读 `vnPosIndex / vBoardPos`。
- 这三个都只支持 PLC 协议，串口返回 FALSE；都会先清空输出 vector；都不重试。

**二维码靶标板坐标**（DlgCalibTargetEx 用）：
- `CommuciateSendDmCodeBoardAbsPos`（40997）：图像尺寸取自 `m_vImageInput[pos].Width()/Height()`，经 `PackPlcSendDmCodeBoardAbsPos(vnPosIndex, vBoardPos, vImageSize)` 写给 PLC。
- `CommuciateGetDmCodeBoardAbsPos`（40815）：读回板坐标和图像尺寸 (W, H)，并给**每个位置**生成 9 个图像点，追加到 `vImagePos`（**不先清空**）。生成公式（40977–40985）：

  $x_{ij} = \tfrac{W}{4} + \tfrac{W}{4}\,j,\quad y_{ij} = \tfrac{H}{4} + \tfrac{H}{4}\,i,\quad i,j\in\{0,1,2\}$，行优先，即 1/4、1/2、3/4 位置的 3×3 网格。

### 6. “搜索后立即对位”（FOBJ / FTGT / FOBC / FTGC 带 P4 / P5）

**参数解析**（在分发处 1852–1867）：仅当 `m_bEnableAlignAfterSearch` 为真时生效。
- `1 ≤ P4 ≤ 99`：`m_nOffsetIndex = P4 - 1`，`m_nAlignType = 1`（绝对轴位）。
- `P4 > 100`：`m_nOffsetIndex = P4 - 101`，`m_nAlignType = 2`（相对偏移）。
- 其它：`m_nAlignType = -1`（不对位）。

**入口**：搜索成功后，若 `m_bEnableAlignAfterSearch && m_nAlignType != -1`，调用 `ExecuteAlignAfterFOBJAndFTGT(nComm, 1 对象 / 2 目标)`（20839、14959）或 `ExecuteAlignAfterFOBCAndFTGC`（22419、16952）。

**执行步骤**（43699 / 43603）：
1. `m_bObject/TargetMarkSearchSucceed = m_mp...MarkImagePos.IsAllMarkImagePosOK()`。
2. `OnlineAlignExFACOAfterSearch(...)` 做一次完整的 FACO 计算（**实参错位，见“疑点与缺陷” 1**）。
3. `p = GetAlignPlatformMovementResults()`，得到绝对目标轴位。
4. 若 `m_nAlignType == 2`，用 `GetAlignPlatformPosOffset()` 的 X / Y / D 覆盖 p，变成相对偏移（**直接改写了对位结果对象**）。
5. 回复：
   - `nObject == 1` 且 `m_bObjectSearchTest`：FOBJ 走 `ReportObjectSearchResultFOBJALGOrACO`，FOBC 走 `ReportObjectSearchResultFOBCALGOrACO(…, -1, p)`。
   - `nObject == 2` 且 `m_bTargetSearchTest`：走 `ReportTargetSearchResultFTGTALGOrACO` 或 `FTGCALGOrACO`。
   - 对位失败时回 FALSE，函数也 return FALSE。
6. `m_bObjectSearchTest` 只在 FOBJ / FOBC 指令执行期间为 TRUE（2610、2779），用来区分“PLC 指令触发”还是“界面手动”。

### 7. 品种管理 FPEP / FPCP / FPRN

**参数换算**：PLC 传的序号从 1 开始，分发处减 1（5455–5496）。小品种号传 0 会变成 -1，表示“整个大品种”。

**FPEP 清空品种**（42393）：
- 校验：`0 ≤ Fa < CountFa`，`-1 ≤ Chd < CountChd(Fa)`，非整大品种时还要求全局索引在范围内。
- 大品种清空：条件是 `!m_bProductFaChd || Chd == -1`。逐个 `ProductEmpty` 全部小品种，再把大品种名在产品和标定里都设成 `"------"`，并保存总表。
- 小品种清空：`ProductEmpty(idx)`。
- 成功回 TRUE。失败路径**都 return TRUE**，而且只有第一个检查无条件回 FALSE，其余都要 `m_bObjectSearchTest` 为真才回复（见“疑点与缺陷”）。

**FPCP 复制品种**（42618）：
- 源和目的完全相同：直接回成功。
- 只有一边是 -1（大品种）：失败。
- 依次校验源 Fa、源 Chd、源全局、目的 Fa、目的 Chd、目的全局。
- 大品种复制：目的小品种不够时 `ProductNew` 补齐；多了就 `ProductEmpty` 多余的；然后按序 `ProductCopy`。
- 小品种复制：`ProductCopy(src, dst)`。
- 若当前品种索引变了（补建会改当前品种），先 `SetCurCalibDataIndex(prev)`，再 `SetCurProductIndex(prev)` 恢复。
- 成功回 TRUE。失败路径 return FALSE 并回复 FALSE。

**FPRN 重命名**（42967）：
- P3 是名称长度，范围 0–20，0 视为 20。注释说明：不论单字还是双字协议，都对应“从临时寄存器起的 10 个寄存器”，即每个寄存器 2 字节。
- 仅支持 PLC 协议，否则记 `ePlcProtocolTypeErr`。
- 读名称 `ReceiveProductNamePlcReg`（43340）：先清空接收缓冲（`ReceiveCommInfo(..., TRUE)`），再 `PackPlcReadNewName(n)`，用 `bLog=FALSE` 收发，最后 `AnalyzePlcNewName`。
- 大品种：`SetProductNameFa` 和 `SetCalibNameFa`；小品种：`SetProductNameCh` 和 `SetCalibNameCh`。都保存总表。
- 失败一律 return TRUE，并回复 FALSE。

### 8. 二维码 FQRC / FQRI

**FQRC `OnlineSaveQRCode`**（46415）：
1. `CommunicateGetAlignProcessProductID` 从 PLC 读 SN。
2. 目录 `m_stUploadData.strSavePath` 不存在就 `CreateDirectory`（只建一层）。
3. 文件 `<path>\<strWorkType>-2DCodeRecord.csv`。新文件先写表头 `时间,SN`；之后每次追加 `yyyy.MM.dd-HH.mm.ss.zzz,<SN>`。
4. 回 TRUE。各步失败都回 FALSE。

**FQRI `OnlineInspectQRCode(pos = P1-1, pat = P2-1)`**（47096）：
1. 校验：系统参数、产品、检测工具、`0 ≤ pos < GetPosNum()`（否则 `eCmdParamIsError`）、全部相机在采集。任一失败回 FALSE。
2. 若 `m_bEnableSearchShutter`：按 `eInspectSearchCameraExposure` 切换曝光；失败只报错，继续执行。
3. 延时 `Sleep(GetObjectSearchDelayTime2())`（借用对象搜索延时 2）。
4. 隐藏 GUI → `SnapSearchImage`。
5. 设定候选模板范围：
   - 未启用候选：`start = end = pat`。
   - 启用候选：`pat ∈ [0, 5)` 时 `start = pat`；`pat == 9`（P2 = 10）时 `start = 上次成功的模板号`；否则 `start = 0`。`end = 5`。
6. `SearchMark(eInspectSearch)`；若 `m_bSaveVDBFile` 则存 VDB。
7. 取码：`GetAlnInspectSearchResult(pos, successPat)`。
   - 搜索失败：`strCode = "NG"`。
   - 四类码（VCR / DM / QR / 1D）全都为空：回 FALSE，错误码 `e2DCodeResultError`。
   - 否则依次处理 DM、QR、1D、VCR，**每类只取第一个码**：`strCode` 被后处理的类型覆盖；`vCode` 把每个码的字节（含结尾 `\0`，最多 512）**顺序追加**。
8. 若 `m_bAlignerSearchPltfmInfo`：写 `<m_strDataRecord>\<WorkType>-2DCodeRecord.csv`，表头 `时间,二维码结果`。
9. 按 `SearchMark` 的返回值回复：成功时回 `(TRUE, vCode, strCode)`。

### 9. 目标固定补偿 FAFO（TarFixOffset）

**位置索引约定**：
- 目标位置在上半段 `[PosNum/2, PosNum)`，对应的对象位置是 `pos - PosNum/2`。
- `m_vBoardPosForTarFixOffset` 在两个下标上写同一个值（47836–47837、48148–48149）。

**目标侧 `TargetSearchForTarFixOffset`**（47546）：
1. 取轴位：`m_bCmdParamAxisPosEanble` 为真取指令参数里的，否则主动读。然后 `SetTargetPlatformPos`、`SetTempTargetPlatformAxisPos`；多目标模式还要 `SetTempMutiTargetPlatformPos`。
2. 用 `m_vDMcodeCalib[pos]` 设置二维码标定工具。
3. 拍照。
4. 要求 `GetCalibTargetMarkEnable()` 为真，否则记 `eCalibWholeDmcodeFailed`；然后 `SearchMark(eAutoCalibTargetSearch)`。
5. 对每个位置：取图像中心 $p_c = (W/2, H/2)$。用二维码角点的“图像坐标 ↔ 标签坐标”对应关系，经 `ConvertSrcPosToDstPos(vImage, vBoard, p_c)` 得到板坐标 $B$（映射模型由对位库决定），写入 `m_vBoardPosForTarFixOffset`。目标 Mark 的图像坐标就设为 $p_c$（主点和两个辅点都设为 $p_c$）。
6. `SetTargetMarkSearchResults`，`SaveTargetPosInfo`。
7. 跨 PC 模式：取 `GetTargetMarkPlatformPosForCheck()`，确认全部 OK 后，用带数据的重载 `ReportCalTargetFixOffsetFAFO(TRUE, vnPos, vCoord, vAxis, vBoard)` 回传；否则回 FALSE（`eGetIsMarkPlatformPosError`）。
8. 非跨 PC：回 TRUE。

**对象侧 `ObjectSearchForTarFixOffset`**（47936）：
1. 取轴位，`SetObjectPlatformPos`、`SetTempObjectPlatformAxisPos`。
2. 跨 PC 模式：从 PLC 读 `vBoardPos`，并校验 `PosNum/2 ≤ pos < PosNum`。
3. 拍照，搜二维码，搜不到报 `eCalibTargetMarkEnable`。
4. 反向映射：`ConvertSrcPosToDstPos(vBoard, vImage, B[pos])` 得到对象图像点 $p_o$，把它当作对象 Mark。
5. `SetObjectMarkSearchResults`，回 TRUE。

**计算 `CaculateTarFixOffset(nOffsetIndex)`**（48323）：
1. 要求 `GetEnableAlnTargetFixOffset()` 为真，否则记 `eTargetFixOffsetError`。
2. 跨 PC 模式：`SetIsReadTargetPlatformPos(TRUE)`，读远端目标平台坐标，**先把目标 `m_vbOK` 全部置 TRUE**，再逐个 `SetMarkPlatformPos`。
3. 非跨 PC 模式：要求 `m_bTargetMarkSearchSucceed`。
4. 两种模式都要求 `m_bObjectMarkSearchSucceed`。
5. `CaculateTargetFixOffset(offset)`（基类虚函数）。
6. **每个分量用 `%.6f` 格式化再 `atof`**，即四舍五入到 6 位小数。
7. `SetAlnTargetFixOffset(nOffsetIndex, val)`：产品参数和对位工具参数各写一份。
8. `SaveProductDataInfo`，回 TRUE。

**入口**：分发处（5059）调用 `OnlineCalTargetFixOffsetFAFO(nType, pos-1, offset-1, exProduct)`，结束后清 `m_bCmdParamAxisPosEanble`。函数体主体在下一分片（会调用 48626、48642、48648）。

### 10. SetAndSaveVirtualMarkOffset（虚拟 Mark）

- 仅在 `m_bVirtualObjectMarkEnable` 为真时执行。
- 偏移个数必须等于 `m_nPositionNum`，否则静默 return FALSE。
- 第 k 个偏移存在下标 `k + nNum·nExProductIndex`（按扩展产品分槽）。
- 存盘后调用 `SetObjectMarkToVirtualMarkOffset(全部偏移)`。
- 调用方：DlgCalcuVirtualObject.cpp:1052 和 DlgCalcuVirtualObject4.cpp:810。

## 接口与调用关系

**本段调用的外部函数**：
- 协议层 `CCommProtocolXYDFast`（CommProtocolXYDFast.cpp）：`PackPlc* / PackRePlc* / PackRe* / Analyze*`；联得版在 CommProtocolXYDFast_LianDe.cpp。
- 通信：`SendCommInfo / ReceiveCommInfo / ReceiveCommRepeat / LockShareComm`。
- 对位与搜索：`OnlineAlignExFACOAfterSearch`（33433）、`GetAlignPlatformMovementResults / GetAlignPlatformPosOffset`、`SearchMark / SnapSearchImage`。
- 坐标映射：`m_pAlignerTool->ConvertSrcPosToDstPos`。
- 补偿计算：`CaculateTargetFixOffset`（vsBaseVisionAlign.h:2390）。
- 其它回复：`ReportCalTargetFixOffsetFAFO`（带数据的重载，31035）、`ReportSaveQRCodeFQRC`（60790）、`CommunicateGetAlignProcessProductID`（68574）、`ReportTarget/ObjectSearchResultFTGT/FTGC/FOBC...`（15220、17206、25858）。
- 品种：`ProductEmpty / ProductNew / ProductCopy / SetCurProductIndex / SetCurCalibDataIndex`。

**调用本段的地方**：
- 指令分发：FPEP / FPCP / FPRN 在 5455–5496；FQRC 在 4705；FQRI 在 4723；FAFO 在 5059；`ClearPlcPlatformTrigger` 在 6914（触发后立刻清）。
- `ExecuteAlignAfter*`：14959、16952、20839、22419。
- FACO 系列回复：34973、35052、35058，以及 vsXYDVisionAlign_Liande.cpp:4942。
- `CommuciateDrivePlatformAxisMove`：本文件 34 处，_Ex 9 处，_Liande 4 处（FAAL / FCLB 等）。
- `ReportAlignResultFAAL`：调用约 97 处。
- `CommuciateGetCamPlatformAxisAbsPosAll`：12251、12387、12978、13133，以及 _Ex 中 4978、5105。
- `CommuciateGetProductSize`：30140。
- `CommunicateWriteReg`：46144、71157。
- `CommShakeHands`：vsBaseVisionAlign.cpp:50134。
- DM 靶标：DlgCalibTargetEx.cpp:2605、2636。

## 复刻要点

1. **握手顺序必须原样复刻**：先清 PLC 触发 → 执行 → 写数据块 → 写结果块 → 置视觉触发。合体模式下结果写在 `VISION_CMD_TRIGGER` 起的 `[1, cmdVal, result]`，**不再**单独置触发。每次写寄存器都要等 PLC 的写应答，写失败立即放弃后续写入（PLC 收不到触发就会超时）。
2. **哪些指令“总是置触发”、哪些“仅分体置触发”**，严格按第 1 节表格。FWEL / FSOL / FDRP / FDRS / FINS / FVAS / FSPE / FCPI / FRST / FCHK / FAFO / FPEP / FPCP / FPRN / FQRI / FALP-Number 是“总是”。
3. **结果码**：0 成功，-1 失败；FACO 的 `nSendResult>2` 记 3；FACO 精度未达标记 `m_nOneAlignPrecisionRePlcSymbol`（缺省 2）。
4. **MMVA 时序**：写目标（加运动指令和触发）→ 每 1 ms 轮询 `PLC_CMD_TRIGGER` 块 → 30 s 超时 → 结束后清 PLC 触发。到位判定按协议层：双字 `[1, cmd, 0]` 为 OK；单字 `[1, cmd, 1]` 为 OK，`2` 为 NG。
5. **串口路的轴位读取**：每 2 ms 轮询，30 s 超时，解析失败重发 `min(配置次数, 10)`。PLC 路**不重发**。
6. **分包写的地址公式**：`addr_i = base + size·max·i`，其中 `max = MaxWriteRegAddrNum / size`（整除，缺省 100）。
7. **索引换算**：PLC 传的品种号、位置号、模板号都是从 1 起；FQRI 的 P2 = 10 表示“沿用上次成功模板”；FCHB 回写的模板号是 `nSuccessPatIndex + 1`；FPRN 名称长度最多 20 字节，0 表示 20。
8. **P4 编码**（搜索后对位）：1–99 表示绝对轴位，偏移号 = P4−1；大于 100 表示相对偏移，偏移号 = P4−101；0 和 100 表示不对位。
9. **FAFO 数值**：图像中心 `(W/2, H/2)` 经二维码角点映射得到板坐标；补偿量按 `%.6f` 四舍五入到 6 位小数后存盘；`m_vBoardPosForTarFixOffset` 在目标下标和对象下标上各写一份。
10. **DM 网格**：每个位置 9 个点，坐标是 `W/4·(1+j)`、`H/4·(1+i)`，行优先。
11. **验证模式静默**：`m_bIsExecuteFixTargetCheck` 期间 FACO 和 FACOOver 不回复。

## 疑点与缺陷

1. **实参错位（43630、43710）**：形参是 `OnlineAlignExFACOAfterSearch(nCommIndex, nOffsetIndex, nBench=-1, nExProduct=0, nTarFix=0)`，实际调用写的是 `(m_nOffsetIndex, -1, nExProductIndex, m_nOffsetIndex)`。结果是：通信口号用成了偏移号，偏移号成了 -1，Bench 号成了扩展产品号，扩展产品号成了偏移号。看起来是加 nCommIndex 参数重构时漏改的。复刻时按原意应为 `(nComm, m_nOffsetIndex, -1, nExProduct, m_nOffsetIndex)`。但要做到“完全兼容”，需要先在现场确认 BetterVision 实际输出的是哪种结果。
2. **FALP 多位置失败分支条件写反（46198）**：失败时只有合体模式才置视觉触发。默认的分体模式下，失败回复不置触发，PLC 可能一直等到超时。
3. **PLC 收不到失败回复**：FPEP 除第一个检查外，失败回复都要 `m_bObjectSearchTest` 为真（42431、42455、42485、42519），而这个标志只在 FOBJ / FOBC 期间为 TRUE。所以 FPEP 的失败大多不会回复 PLC。ObjectSearchForTarFixOffset 读轴失败（48049）同样如此。
4. FPCP 小品种复制失败时会回复 FALSE **两次**（42844、42850）；源小品种越界的文案错用了“大品种越界”（42680）。
5. `CommunicateWriteReg` 固定读 `m_CommRegAddr[0]`，没用 nCommIndex；FALP 多位置固定传 `bRegType = true`，单字协议下每个数据占的寄存器数会算错。
6. `CommuciateGetCamPlatformAxisAbsPos` 和 `CommuciateGetProductSize` 写日志时固定访问 `at(1)`，只传一个元素就会抛异常；`NULL == size()`（40313）是把整数和 NULL 比。
7. MMVA 串口重发时漏传 `pPre`（40235）。合体模式下发运动后不置视觉触发，靠协议层的合体写入完成。超时返回前不清 PLC 触发。
8. 协议层 `AnalyzeAswPlcDrivePlatformMoveCompleted` 里有 `vnReceivedData[2] = -1`、`= 2` 两处把 `==` 写成了赋值（CommProtocolXYDFast.cpp:19791、19810），效果是“非 OK 一律算 Unknown（失败）”。
9. FXYA 写结果失败时错误码误设为 `eCommProRegPackWriteErr`（45753）。FACOOver 不区分合体 / 分体，而且不记耗时。CommuciateGetProductSize 在 PLC 成功分支先 return，后面的记耗时（41848）是死代码。
10. FQRI：每类码只取第一个，而 `else`（多码）分支因为第一个就 break 永远不会执行；`strCode` 被后处理的类型覆盖，`vCode` 却把多类码拼在一起；搜索失败时仍会写 CSV（内容为 `"NG"`）。
11. FAFO 对象侧完成后调用的是 `SaveTargetPosInfo`（48311），疑似应为保存对象信息；CaculateTarFixOffset 跨 PC 失败时没有 `ShowErrInfo`（48361）；目标侧当 pos < PosNum/2 时 `at(pos - PosNum/2)` 会越界抛异常。
12. CommuciateGetDmCodeBoardAbsPos 不清空 `vImagePos`，调用方必须自己先清，否则点会越积越多。
13. 品种管理三个函数在参数错误时多数 return TRUE（FPCP 是 FALSE），返回值约定不统一。
