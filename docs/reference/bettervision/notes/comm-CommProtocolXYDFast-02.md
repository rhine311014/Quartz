# comm-CommProtocolXYDFast-02 PLC 通信协议（寄存器指令解析 / 回复打包 / 轴位下发 / 临时区数据）第 2/6 段

> 源：`VisionASM10/CommProtocolXYDFast.cpp` 10071–21037（下文 `F:行号` 即此文件）。辅助取证（范围外，只为把数值说清）：`RegisterAddressDef.h`、`CommProtocolXYDFast.h`（指令结构体缺省值）、`CommProtocolProcess.h`（枚举值、单位幂缺省）、`F:7060/7322/7336/45708/45741/45797/45823`（转换、取整、字序、数据量、轴数据搬运），以及调用方 `vsXYDVisionAlign.cpp:39959-40180`（MMVA 时序）。
> 本段 = 字符串协议解析函数的尾巴 + 寄存器（PLC 直读直写）协议的「双字/单字指令解析」+ 全部「回复打包」+「轴位下发 / 到位查询」+「临时区多点数据」。帧格式（MC/FINS/Modbus 等字节级封包）由 `m_pCommProRegBase->PackWriteRegInfo/PackReadRegInfo/AnalyzeAswReadReg` 完成，不在本段。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CCommProtocolXYDFast::AnalyzeSysWorkCmdReceived（续，函数头在 8100） | 8100–10548（本段 10071–10548） | 字符串协议：按参数个数分支解析 FGTW 尾部、FAFO、FGTP、FCPI、FSPC…FVPC |
| CCommProtocolXYDFast::AnalyzePlcDoubleWordSysWorkCmdReceived | 10550–11985 | 双字寄存器：读到的 PLC 指令块 → 指令类型 + 参数 |
| CCommProtocolXYDFast::AnalyzePlcSingleWordSysWorkCmdReceived | 11987–13382 | 单字寄存器：同上，轴值由低/高字拼成 32 位 |
| CCommProtocolXYDFast::AnalyzePlcSysWorkCmdReceived | 13384–13395 | 按 m_bRegType 分派到双字/单字解析 |
| CCommProtocolXYDFast::AnalyzeAswPlcWriteReg | 13397–13414 | 解析 PLC 对写寄存器的应答（成功/未知） |
| CCommProtocolXYDFast::PackPlcWriteSetPlcCmdTrigger | 13416–13458 | 写 PLC 指令触发字（清零=应答完成） |
| CCommProtocolXYDFast::PackPlcWriteSetVisionCmdTrigger | 13461–13501 | 写视觉指令触发字（置 1=视觉回复就绪） |
| CCommProtocolXYDFast::PackPlcWriteSetVisionStatus | 13504–13564 | 写视觉状态字（心跳/断开/关闭等枚举值） |
| CCommProtocolXYDFast::PackPlcWriteSetManualSearch | 13568–13610 | 写 VISION_CMD_PARAM_P2=1/0（弹出手动搜索框） |
| CCommProtocolXYDFast::PackRePlcSetPositionVirtualFVPC | 13613–13672 | FVPC 两字回复 |
| CCommProtocolXYDFast::PackRePlcCopyCalibrateInfoFCCI | 13676–13737 | FCCI 两字回复 |
| CCommProtocolXYDFast::PackRePlcSetProductIndexFSPC | 13748–13810 | FSPC 两字回复 |
| CCommProtocolXYDFast::PackRePlcSaveProductIndexFSSV | 13820–13904 | FSSV 两字回复 |
| CCommProtocolXYDFast::PackRePlcGetProductIndexFGSP | 13914–14007 | FGSP 四字回复（R1+品种号+辅助号） |
| CCommProtocolXYDFast::PackRePlcSetProductVirtualAlnFVAS | 14009–14075 | FVAS 两字回复 |
| CCommProtocolXYDFast::PackRePlcGetTargetImagePosFTGG | 14079–14178 | FTGG 四字回复（图像 X/Y ×100） |
| CCommProtocolXYDFast::PackRePlcGetObjectImagePosFOBG | 14181–14281 | FOBG 四字回复（图像 X/Y ×100） |
| CCommProtocolXYDFast::PackRePlcGetSearchWorldPosFWLD | 14283–14382 | FWLD 四字回复（平台 X/Y 按单位幂） |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFWLDAxisPos | 14387–14449 | FWLD 结果 X/Y 写入 MOVE_POS_X 区 |
| CCommProtocolXYDFast::PackRePlcAlignResultInfoFWLD | 14452–14512 | FWLD 两字回复 |
| CCommProtocolXYDFast::PackRePlcGetAlignPrecisionFGALAxisPos | 14514–14574 | FGAL 精度 X/Y/D 写入 MOVE_POS_X_BACKUP 区 |
| CCommProtocolXYDFast::PackRePlcGetAlignPrecisionFGAL | 14587–14647 | FGAL 两字回复 |
| CCommProtocolXYDFast::PackRePlcSetAlignPrecisionFALL | 14659–14740 | FALL 两字回复 |
| CCommProtocolXYDFast::PackRePlcGetAlignTimeFGAC | 14749–14837 | FGAC 三字回复（最多对准次数） |
| CCommProtocolXYDFast::PackRePlcSetAlignTimeFALC | 14846–14927 | FALC 两字回复 |
| CCommProtocolXYDFast::PackRePlcGetAlignOffsetFGOF | 14930–14988 | FGOF 两字回复 |
| CCommProtocolXYDFast::PackRePlcGetAlignOffsetFGOFAxisPos | 14990–15051 | FGOF 补偿 X/Y/D 写入 MOVE_POS_X_BACKUP 区 |
| CCommProtocolXYDFast::PackRePlcSetAlignOffsetFOFS | 15063–15148 | FOFS 两字回复 |
| CCommProtocolXYDFast::PackRePlcResetFRST | 15150–15226 | FRST 一字回复（只有指令码） |
| CCommProtocolXYDFast::PackRePlcCommFCHK | 15228–15304 | FCHK 一字回复（只有指令码） |
| CCommProtocolXYDFast::PackPlcGetDmCodeBoardAbsPos | 15305–15340 | 读临时区 85 双字（二维码板关联位置） |
| CCommProtocolXYDFast::PackPlcGetBoardPosForTarFixOffset | 15343–15386 | 读临时区 45 双字（FAFO 板位置） |
| CCommProtocolXYDFast::AnalyzeAswPlcGetBoardPosForTarFixOffset | 15387–15451 | 解析 45 双字：取 1+8N 之后的 (序号,X,Y) |
| CCommProtocolXYDFast::AnalyzeAswPlcGetDmCodeBoardAbsPos | 15453–15534 | 解析 85 双字：序号、图像尺寸、9 组板位置 |
| CCommProtocolXYDFast::PackPlcGetTargetImagePos | 15537–15580 | 读临时区 41 双字（目标图像位置） |
| CCommProtocolXYDFast::PackPlcGetTargetPlatformPos | 15581–15624 | 读临时区 33 双字（目标平台位置） |
| CCommProtocolXYDFast::AnalyzeAswPlcGetTargetImagePos | 15626–15715 | 解析 41 双字：每点 7 字 + 每点轴 X/Y |
| CCommProtocolXYDFast::AnalyzeAswPlcGetTargetPlatformPos | 15717–15801 | 解析 33 双字：每点 4 字 + 每点轴 4 字 |
| CCommProtocolXYDFast::PackPlcGetPlatformAbsPos | 15804–15849 | 读当前轴位 3 双字（CURRENT_POS_X） |
| CCommProtocolXYDFast::AnalyzeAswPlcGetGetPlatformAbsPos | 15852–15939 | 解析当前轴位（走 ConvertToPlatformXYDAxisPos，含 YXD 交换） |
| CCommProtocolXYDFast::PackPlcGetPlatformAbsPosBackup | 15942–15975 | 读备用轴位 3 双字（CURRENT_POS_X_BACKUP） |
| CCommProtocolXYDFast::AnalyzeAswPlcGetGetPlatformAbsPosBackup | 15977–16055 | 解析备用轴位（直接 ÷10^幂，不交换） |
| CCommProtocolXYDFast::PackRePlcGetPlatformOffsetFGPOAxisPos | 16057–16120 | FGPO 偏移 X/Y/D 写入 MOVE_POS_X_BACKUP 区 |
| CCommProtocolXYDFast::PackRePlcGetPlatformOffsetFGPO | 16122–16179 | FGPO 两字回复 |
| CCommProtocolXYDFast::PackPlatformAxisData | 16196–16449 | 轴位公共打包：平台类型换算、相对量、整数化 |
| CCommProtocolXYDFast::PackPlcWriteDrivePlatformMoveToAbsPos（现行） | 16458–16506 | 只写目标轴位到 MOVE_POS_X 区（3/4 双字） |
| CCommProtocolXYDFast::PackPlcWriteDrivePlatformMove(带轴，现行) | 16513–16617 | 触发+MMVA 指令+目标轴位一帧写入 |
| CCommProtocolXYDFast::PackPlcWriteDrivePlatformMoveToAbsPos（旧，`#else` 死代码） | 16620–17317 | 旧实现：XYD 不做相对量 |
| CCommProtocolXYDFast::PackPlcWriteDrivePlatformMove(带轴，旧，`#if 0` 死代码) | 17322–18963 | 旧实现 + 更旧的注释版（无触发字） |
| CCommProtocolXYDFast::PackPlcWriteDrivePlatformMove(CString&) | 18968–19139 | 只写 MMVA 指令（有轴模式带触发字） |
| CCommProtocolXYDFast::PackPlcWriteDriveCamPlatformMoveToAbsPos | 19141–19216 | 相机轴 X/Y 写入 MOVE_POS_X_BACKUP 区 |
| CCommProtocolXYDFast::PackPlcWriteDrivePlatformMoveToAbsPosBackup | 19219–19684 | 绝对轴位写入 MOVE_POS_X_BACKUP 区（3 双字） |
| CCommProtocolXYDFast::PackPlcReadDrivePlatformMoveCompleted | 19689–19730 | 读 PLC 指令块（查询到位） |
| CCommProtocolXYDFast::AnalyzeAswPlcDrivePlatformMoveCompleted | 19733–19817 | 判 MMVA 到位：回显指令+结果字 |
| CCommProtocolXYDFast::PackRePlcCalTargetFixOffsetFAFOPos | 19819–19964 | FAFO：目标坐标/轴位/板位置写临时区（11N+1） |
| CCommProtocolXYDFast::PackPlcSendDmCodeBoardAbsPos | 19966–20060 | 二维码板关联位置写临时区（21N+1） |
| CCommProtocolXYDFast::PackRePlcCalTargetFixOffsetFAFOBoardPos | 20062–20153 | FAFO 板位置写 MOVE_POS_X_BACKUP 区（3N+1） |
| CCommProtocolXYDFast::PackRePlcCalTargetFixOffsetFAFO | 20155–20215 | FAFO 两字回复 |
| CCommProtocolXYDFast::PackRePlcCalibrateFCLB | 20218–20403 | FCLB 回复（有轴模式 3 字含触发，否则 2 字） |
| CCommProtocolXYDFast::PackRePlcCalibrateFCBP | 20405–20488 | FCBP 两字回复 |
| CCommProtocolXYDFast::PackRePlcCalibrateFCBS | 20490–20675 | FCBS 回复（同 FCLB 结构） |
| CCommProtocolXYDFast::PackReCamCalibrateFCPR | 20677–20707 | 字符串协议 FCPR 回复 |
| CCommProtocolXYDFast::PackRePlcCamCalibrateFCPR | 20708–20766 | 寄存器 FCPR 两字回复 |
| CCommProtocolXYDFast::PackReFitPlatFCAR | 20767–20797 | 字符串协议 FCAR 回复 |
| CCommProtocolXYDFast::PackRePlcFitPlatFCAR | 20798–20856 | 寄存器 FCAR 两字回复 |
| CCommProtocolXYDFast::PackPlcGetCamPlatformAbsInfo | 20857–20893 | 读两相机轴位（双字 6 / 单字 4 个双字） |
| CCommProtocolXYDFast::AnalyzeAswPlcGetCamPlatformAbsPos | 20894–20963 | 解析两相机 X/Y |
| CCommProtocolXYDFast::AnalyzeAswGetCamPlatformAbsPos | 20965–21015 | 字符串协议 MPSB 回复解析 |
| CCommProtocolXYDFast::PackRePlcTargetSearchFTGC | 21017–21203（本段到 21037，余下补读以保证结论完整） | FTGC 回复（同 FCLB 结构） |
| 预处理块 `#if 1 / #else / #endif` | 16452 / 16619 / 17319 | 新旧轴位打包切换，`#else` 段不编译 |
| 预处理块 `#if 0 / #endif` | 17321 / 18965 | 旧 PackPlcWriteDrivePlatformMove 不编译 |
| 结构体 PlatformAxisPackResult（`CommProtocolXYDFast.h:2507`） | 范围外定义 | vnWriteData（3/4 个整数化轴值）+ nAxisCount |

## 工作原理

### 1. 寄存器地图（相对 `m_nPLCBaseRegAddr`；数值为十进制字偏移）

`RegisterAddressDef.h:73-129`（双字，现行）与 `:227-268`（单字，现行）；同文件 14-66、175-206 是被注释掉的旧地图。

| 区域 | 双字地址（m_bRegType=TRUE） | 单字地址（FALSE） | 本段用途 |
|---|---|---|---|
| PLC 指令触发 | 0000 | 0000 | PLC 置 1 发指令；视觉写 0 清除（F:13416） |
| PLC 指令码 | 0002 | 0001 | 指令值 |
| PLC 参数 P1..P5 | 0004..0012（P5 仅双字） | 0002..0005（P1..P4） | 参数 |
| 平台当前位置 X/Y/D | 0014/0016/0018 | 0006/0008/0010（各 2 字） | 指令块尾随轴位、MNPS 读 |
| 当前位置 TEMP | 0020 | 0012 | 第 4 轴 |
| 当前位置 X/Y/D_BACKUP | 0022/0024/0026 | 0014/0016/0018 | 备用轴位、相机轴位 |
| 视觉状态 | 0048 | 0048 | 心跳/状态（F:13504） |
| 视觉触发 | 0050 | 0020 | 视觉置 1 表示回复就绪 |
| 视觉指令码 | 0052 | 0021 | 回复 w0 |
| 视觉参数 P1..P5 | 0054..0062 | 0022..0025 | 回复 R1… |
| 平台移动位置 X/Y/D(/TEMP) | 0064/0066/0068(/0070) | 0026/0028/0030(/0032) | MMVA 目标、FWLD 结果 |
| 移动位置 _BACKUP X/Y/D | 0072/0074/0076 | 0034/0036/0038 | FGAL/FGOF/FGPO 结果、备用轴位、FAFO 板位 |
| 临时区 | `m_nPLCTempBaseRegAddr`（可配，缺省 0，`CommProtocolProcess.cpp:30`） | 同左 | 多点数据块 |

触发字取值：`PLC_CMD_VAL_NOT_TRIGGERED=0`、`PLC_CMD_VAL_TRIGGERED=1`、`VISION_CMD_VAL_TRIGGERED=1`（`RegisterAddressDef.h:274-280`）。

### 2. PLC→视觉指令块（读）与数据量

`GetReadDataNum()`（F:45797）：双字带轴 10、双字不带轴 7、单字带轴 12、单字不带轴 6（「带轴」= `m_bReadWriteAxisPosWithCmd`）。块从 PLC_CMD_TRIGGER 开始读：

- 双字：`v[0]`触发、`v[1]`指令码、`v[2..6]`=P1..P5；带轴时 `v[7..9]`=轴 1/2/3（恰好落在 CURRENT_POS_X/Y/D）。
- 单字：`v[0]`触发、`v[1]`指令码、`v[2..5]`=P1..P4；带轴时 `v[6..11]`=三对（低字,高字）。

解析步骤（F:10550-10597 / 11987-12034）：`m_pCommProRegBase` 为空或寄存器类型不符 → `bTriggered=FALSE`；`AnalyzeAswReadReg(strCmd, n, v[, FALSE])` 失败或 `v.size()!=n` → 未触发；`v[0]==0` → 未触发；否则记翻译日志、`bTriggered=TRUE`，取 `nWorkCmdVal=v[1]` 逐条比对。双字比对 `m_nCmdVal`，单字比对 `m_nVCmdValue`（两套编号不同，见下表）。

轴值：双字直接取 `v[n-3], v[n-2], v[n-1]`；单字取 `WordToDoubleWord(v[n-6],v[n-5])` 等三对（F:12047-12049）。`WordToDoubleWord(lo,hi)`（F:45708）把两个 16 位有符号数按「低地址=低 16 位」拼成 int32，即 `val = (hi<<16) | (lo & 0xFFFF)`（三菱式字序）。随后 `ConvertToPlatformXYDAxisPos(vector<int>)`（F:7060）：无中间平台时，YXD 顺序 `X=v1/10^ex, Y=v0/10^ey, D=v2/10^ed`，否则 `X=v0, Y=v1, D=v2` 依次除以 10 的幂；失败则整条指令返回 `eCmdUnknow`。

### 3. 指令编号与参数落位表（双字 / 单字解析）

指令值由 `CommProtocolXYDFast.h` 各 `tagXXXParam` 构造函数给出，枚举数值取自 `CommProtocolProcess.h`。「参数」一列 v2=P1 位，以此类推；「+轴」表示带轴模式时末尾三轴写入的字段。

| 指令 | 双字值 | 单字值 | PNum | 参数落位（双字 F:10599-11977） | 单字差异（F:12036-13373） |
|---|---|---|---|---|---|
| FBPF 折弯预对位&检测 | 301 | 301 | 7 | P1..P4=v2..v5；+轴→dPos1..3 | 同 |
| MNPS 取轴位 | 2 | 9 | 4 | P1=v2 | 同 |
| MMVA 绝对移动 | 3 | 10 | 1 | P1=v2 | 同 |
| MMVR 相对移动 | 4 | 11 | 1 | P1=v2 | 同 |
| FCLB 标定 | 10 | 5 | 5 | P1,P2；+轴→P3..P5，否则 0；PType=5/2 | 同 |
| FCBS 分步标定 | 11 | 21 | 5 | 同 FCLB | 同 |
| FCPR 相机轴标定 | 13 | 79 | 4 | P1,P2；PType=PNum-2 | 同 |
| FCBP 自动关联 | 90 | 90 | 7 | P1,P2,P3,nP4=v2..v5；P4..P6=0（带轴分支已注释） | 同 |
| FDRP 基准拾取 | 64 | 74 | 2 | P1,P2 | 同 |
| FDRS | 203 | 203 | 4 | P1..P4 | 同 |
| FGTH | 202 | 202 | 3 | P1..P3 | 同 |
| FCAR 贴合轴注册 | 101 | 101 | 6 | P1,P2；P3..P6=0；PType=PNum-2 | 同 |
| FTGT 目标拍照 | 20 | 6 | 7 | P1,nP2..nP4=v2..v5；+轴→P2..P4 | 同 |
| FTGC 目标候补拍照 | 21 | 17 | 8 | P1,P2,nP3,nP4,nP5=v2..v6；+轴→P3..P5 | **只到 nP4**（单字仅 P1..P4），PType=PNum-1/PNum-4 |
| FTGG 取目标图像坐标 | 23 | 33 | 1 | P1 | 同 |
| FGTC | 63 | 69 | 2 | P1,P2；PType 误用 FTGC 的 PNum | **用 m_nCmdVal 比对**（F:12349） |
| FCNO | 83 | 83 | 4 | P1；+轴→P2..P4 | 同 |
| FOBJ 对象拍照 | 25 | 7 | 7 | 同 FTGT | 同 |
| FOBC 对象候补 | 26 | 18 | 8 | 同 FTGC | 同 FTGC 的单字差异 |
| FOBG 取对象图像坐标 | 28 | 36 | 1 | P1 | 同 |
| FGAP | 24 | 16 | 2 | P1,P2；PType=PNum | PType=PNum-3（=-1） |
| FCNT | 51 | 15 | 4 | 同 FCNO | 同 |
| FTOC 目标对象同拍 | 99 | 99 | 7 | P1,P2；+轴→P5..P7；PType=PNum-2/PNum-5 | 同 |
| FACO 计算偏差 | 30 | 13 | 3 | P1,nP2,nP3 | 同 |
| FALG 一次对位 | 31 | 14 | 3 | P1,nP2,nP3 | 同 |
| FAAL 自动对位 | 32 | 8 | 6 | P1,nP2,nP3；+轴→P2..P4 | 同 |
| FVAL | 35 | 35 | 6 | 同 FAAL | 同 |
| FAAC | 33 | 19 | 7 | P1,P2,nP3,nP4；+轴→P3..P5 | 同 |
| FXYA | 37 | 23 | 7 | 同 FAAC | 同 |
| FMCO | 94 | 94 | 1 | P1 | 同 |
| FALP 拾取对位 | 38 | 29 | 5 | P1,nP2；+轴→P2..P4 | 同 |
| FWEL 焊接 | 60 | 70 | 5 | P1,P2；+轴→P3..P5 | 同 |
| FSOL | 96 | 96 | 5 | 同 FWEL | **用 m_nCmdVal 比对**（F:12936，值相同无害） |
| FGLU 点胶 | 201 | 201 | 1 | P1..P3（读 3 个，PNum 却为 1） | 同 |
| FRST 复位 | 1 | 1 | 0 | 无 | 同 |
| FCHK 握手 | 50 | 31 | 1 | P1 | 同 |
| FCHB / FCHC ACF 检测 | 57 / 65 | 32 / 73 | 2 / 3 | P1,P2 / P1..P3 | 同 |
| FINS 有无检测 | 86 | 86 | 2 | P1,P2 | 同 |
| FQRC / FQRI 二维码 | 85 / 97 | 85 / 97 | – / 2 | 无 / P1,P2 | 同 |
| FSPE 曝光 | 68 | 77 | 3 | P1..P3 | 同 |
| FWLD / FWDR | 53 / 61 | 38 / 71 | 2 | P1,P2 | 同 |
| FGOW | 62 | 72 | 5 | P1,P2；+轴→P3..P5 | 同 |
| FGTW / FGTP | 91 / 93 | 91 / 93 | 7 | P1,P2,nP3,nP4；+轴→P3..P5 | 同 |
| FAFO 目标固定偏差 | 92 | 92 | 7 | P1,P2,P3,nP4=v2..v5（不读轴） | 同 |
| FCPI（返回 eCmdChangePlatformIndex） | 81 | 81 | 1 | P1 | 同 |
| FSPC / FGSP / FSSV 品种 | 5 / 6 / 7 | 4 / 20 / 58 | 2/0/2 | P1,P2 / 无 / P1,P2 | 同 |
| FGAL / FALL 精度 | 14 / 15 | 39 / 40 | 1 / 4 | P1；FALL 只读 P1，P2..P4=0 | 同 |
| FGAC / FALC 次数 | 16 / 17 | 41 / 42 | 0 / 1 | 无 / P1 | 同 |
| FGOF / FOFS 补偿 | 18 / 19 | 50 / 51 | 1 / 4 | P1；FOFS 只读 P1，P2..P4=0 | 同 |
| FGPO | 67 | 76 | 0 | 无 | 同 |
| FVAS / FPEP / FPCP / FPRN | 58 / 87 / 88 / 89 | 68 / 87 / 88 / 89 | 1/2/4/3 | P1 / P1,P2 / P1..P4 / P1..P3 | 同 |
| FCCI / FVPC | 200 / 95 | 200 / 95 | 2 | P1,P2 | 同 |

注：FAHL/FABO/FOLC/FAAO/FBIS 分支全部注释（F:11348-11445、11618-11657、12764-12848、13020-13059），收到这些值一律 `eCmdUnknow`。

### 4. 字符串协议尾段（AnalyzeSysWorkCmdReceived，F:10047-10548）

按 `vstrParam.size()` 与 `m_nPNum` 的差值判定格式（PNum=7 时）：
- FGTW / FGTP：2 个参数 → P1,P2，其余 0；5 个 → P1,P2 + 轴[2..4]；6 个 → P1,P2,nP3 + 轴[3..5]；7 个 → P1,P2,nP3,nP4 + 轴[4..6]（F:10050-10137、10222-10309）。轴用字符串版 `ConvertToPlatformXYDAxisPos`，失败即 `eCmdUnknow`。
- FAFO：只接受 3 或 4 个参数（P1..P3[,nP4]），6/7 参数版本已注释（F:10142-10217）。
- FALL / FOFS：4 个参数时 `P2..P4 = atof(s)/10^ex|ey|ed`（**不做 YXD 交换**，F:10374-10376、10433-10435），写入 `m_CurPlatformXYDAxisPosBackup`；1 个参数时 P2..P4=0。
- 其余（FCPI、FSPC、FGSP、FSSV、FGAL、FGAC、FALC、FGOF、FGPO、FVAS、FPEP、FPCP、FPRN、FCCI、FVPC）：参数个数必须等于 PNum，否则 `eCmdUnknow`；整数参数一律 `atoi`。

### 5. 视觉→PLC 回复帧

数值编码 `PackPlcParam`：
- 整数版（F:7322）：`exp>0` 时 `(int)(n·10^exp)`，否则原样。指令码与结果码都用 `m_nCommUnitExp`（缺省 0，`CommProtocolProcess.h:21`），即原样写。
- 浮点版（F:7336）：`exp>0` 时先乘 `10^exp`；再四舍五入、**远离零**：`v≥0 → (int)(v+0.5)`，`v<0 → (int)(v−0.5)`。无溢出饱和。
- 单位幂缺省：X=4、Y=4（0.1 µm）、D=5（1e-5 度），`CommProtocolProcess.h:22-24`。图像坐标固定幂 2（×100，F:14105）。

回复类型（地址见第 1 节）：

| 类型 | 起始地址 | 字数 | 内容 | 用到的函数 |
|---|---|---|---|---|
| 一字 | VISION_CMD_DATA | 1 | [指令码] | FRST（F:15150）、FCHK（F:15228） |
| 两字（通用） | VISION_CMD_DATA | 2 | [指令码, R1] | FVPC/FCCI/FSPC/FSSV/FVAS/FWLD/FGAL/FALL/FALC/FGOF/FOFS/FGPO/FAFO/FCBP/FCPR/FCAR |
| 三字 | VISION_CMD_DATA | 3 | [指令码, R1, 最多对准次数] | FGAC（F:14749） |
| 四字 | VISION_CMD_DATA | 4 | [指令码, R1, 品种号, 辅助号] | FGSP（F:13914） |
| 四字 | VISION_CMD_DATA | 4 | [指令码, R1, round(x·100), round(y·100)] | FTGG、FOBG |
| 四字 | VISION_CMD_DATA | 4 | [指令码, R1, X·10^ex, Y·10^ey] | FWLD 带坐标（F:14283） |
| 带触发 | VISION_CMD_TRIGGER | 3 | [1, 指令码, R1] | FCLB、FCBS、FTGC，仅带轴模式（F:20227、20499、21026）；不带轴时退化为两字 |
| 轴值区 | PLATFORM_MOVE_POS_X | 2 双字 | [X, Y] | FWLDAxisPos（F:14387） |
| 轴值区 | PLATFORM_MOVE_POS_X_BACKUP | 3 双字 | [X, Y, D] | FGAL/FGOF/FGPO AxisPos、MoveToAbsPosBackup |

结果码 R1：**双字模式 0=OK、−1=NG；单字模式 1=OK、2=NG**（如 F:13634 对 13660）。指令码：双字回 `m_nCmdVal`，单字回 `m_nVCmdValue`。所有回复都先 `m_strCmdName=指令名`（供日志），写成功后 `SetWriteRegTranslateResultInfo` 记录翻译。
**字宽规则**：指令码/结果码在单字模式按单字写（PackWriteRegInfo 末参 FALSE）；**所有坐标、轴位、临时区数据即使在单字模式也按双字写/读**（末参 TRUE，如 F:14439、14566、15043、15332、19209、19675）。

### 6. 状态 / 触发写入

- `PackPlcWriteSetPlcCmdTrigger(b)`：PLC_CMD_TRIGGER ← b?1:0（F:13416）。调用方 `ClearPlcPlatformTrigger` 传 FALSE（`vsXYDVisionAlign.cpp:42153`），即视觉处理完成后把 PLC 触发清零。
- `PackPlcWriteSetVisionCmdTrigger(b)`：VISION_CMD_TRIGGER ← b?1:0（F:13461），`SetVisionPlatformTrigger` 传 TRUE（`vsXYDVisionAlign.cpp:42173-42197`）。
- `PackPlcWriteSetVisionStatus(e)`：VISION_STATUS ← 枚举值 e（F:13504），用于连接心跳/断开/关闭软件。
- `PackPlcWriteSetManualSearch(b)`：VISION_CMD_PARAM_P2（双字 0056 / 单字 0023）← b?1:0（F:13568）。
- `AnalyzeAswPlcWriteReg`：`AnalyzeAswWriteReg` 成功 → `eAswSucceed`，否则 `eAswUnkown`（F:13397）。

### 7. 轴位读取

- `PackPlcGetPlatformAbsPos`（F:15804）：从 CURRENT_POS_X 读 3 个双字（单字模式也按双字，地址 0006）；解析（F:15852）要求平台类型为 XYD，走 `ConvertToPlatformXYDAxisPos`（含 YXD 交换）。
- `PackPlcGetPlatformAbsPosBackup` / 解析（F:15942、15977）：从 CURRENT_POS_X_BACKUP 读 3 个双字；直接 `X=v0/10^ex, Y=v1/10^ey, D=v2/10^ed`，**不做 YXD 交换**。
- `PackPlcGetCamPlatformAbsInfo` / `AnalyzeAswPlcGetCamPlatformAbsPos`（F:20857、20894）：双字从 CURRENT_POS_X_BACKUP 读 6 个，相机 1=(v0,v1)、相机 2=(v3,v4)，且要求 `vp.size()==2`；单字读 4 个双字，相机 1=(v0,v1)、相机 2=(v2,v3)，只要求 `size≥2`。
- `AnalyzeAswGetCamPlatformAbsPos`（F:20965，字符串协议）：回复名须为 MPSB、参数恰为 7 个、R1(=参数0)==0；相机 1 用参数 1,2，相机 2 用参数 4,5（3、6 位即 D 被忽略），经 `ConvertToCamXYAxisPos`。

### 8. 轴位下发（MMVA）与到位握手

**PackPlatformAxisData（F:16196-16449，现行公共逻辑）**
1. 平台类型 = `m_eMidPlatformType`；`m_pMidPlatformInfo==NULL` 时按 XYD。
2. XYD：YXD 顺序时 轴1=Y、轴2=X、轴3=D（幂随之换），否则 X,Y,D。
   XY1Y2：`ConvertXYDPltfmPosToXY1Y2PltfmPos(x,y,d → Y1,Y2,X1)`，轴=(X1,Y1,Y2)，幂 (ex,ey,ey)。
   X1X2Y：轴=(X1,X2,Y1)，幂 (ex,ex,ey)。
   X1X2Y1Y2：4 轴，幂 (ex,ex,ey,ey)；若未启用相对偏移，Y2 改写为 `Y2 = −2·Y0 − Y1`（Y2 坐标类型为 eDirectPositive）或 `Y2 = 2·Y0 − Y1`，前一位置同样处理。
3. 若传入前一位置 `pPre`：所有类型（**含 XYD**）轴值 = 本次 − 前次（相对移动量）。调用方 `vsXYDVisionAlign_Ex.cpp:4092/4584` 以「上次绝对位置」作 pPre（注释 20260130 wm）。
4. 每轴 `PackPlcParam(double, 幂)` 整数化。

**两种下发方式（调用方 `vsXYDVisionAlign.cpp:39959-40032`）**

A. 带轴模式（`m_bReadWriteAxisPosWithCmd=TRUE`）→ `PackPlcWriteDrivePlatformMove(axis)`（F:16513）：一次写入，起址 VISION_CMD_TRIGGER。总字数 = `GetReadDataNum()`，4 轴时双字 +1、单字 +2。全部清零后由 `TransAxisCmdData`（F:45823）把轴值放到尾部：双字直接放最后 3/4 个；单字每轴拆为（低字,高字）占最后 6/8 个字。再写 `w0=1`（视觉触发）、`w1=MMVA 指令码`（双字 3 / 单字 10）。双字帧 10 个双字：0050 触发、0052 指令、0054..0062 参数全 0、0064/0066/0068 = X/Y/D。单字帧 12 字：0020 触发、0021 指令、0022..0025 为 0、0026..0031 = X/Y/D 低高字。`TransAxisCmdData` 要求带轴模式，否则整个打包失败。
B. 不带轴模式：① `PackPlcWriteDrivePlatformMoveToAbsPos`（F:16458）把 3/4 个轴值按**双字**写到 PLATFORM_MOVE_POS_X（0064 / 0026）；② `PackPlcWriteDrivePlatformMove(CString&)`（F:18968）只写 VISION_CMD_DATA ← MMVA 指令码（1 字）；③ `SetVisionPlatformTrigger` 写 VISION_CMD_TRIGGER ← 1。三次写各自等 PLC 写应答。

**到位查询**：循环 `PackPlcReadDrivePlatformMoveCompleted`（F:19689，从 PLC_CMD_TRIGGER 读 `GetReadDataNum()` 字）→ `AnalyzeAswPlcDrivePlatformMoveCompleted`（F:19733）：
- 长度不符 / `v0==0` → `eAswCmdErr`（继续轮询）；
- `v1 ≠ MMVA 指令码` → `eAswUnkown`（调用方当失败结束）；
- `v2 == 0`（双字）/ `v2 == 1`（单字）→ `eAswSucceed`；其他任何值 → `eAswUnkown`。
调用方每轮 `Sleep(1)`，超时 `COMM_WAIT_TIME = 30000 ms`（`vsBaseVisionAlign.h:119`）报 `eCommRecvDataTimeOut`；结束后 `ClearPlcPlatformTrigger` 把 PLC 触发清 0，日志记 MMVA R1=0 或 −1（`vsXYDVisionAlign.cpp:40062-40179`）。
即 PLC 侧约定：收到 MMVA 后走位，到位时在自己的指令块写 `触发=1, 指令=MMVA, P1=结果(0/1 为 OK)`。

**其它轴值写入**：
- `PackPlcWriteDrivePlatformMoveToAbsPosBackup`（F:19219）：3 个双字写 MOVE_POS_X_BACKUP；映射同旧实现（XYD/YXD、XY1Y2、X1X2Y），**不做相对量**，X1X2Y1Y2 分支被注释、落入 default 按 XYD 写。
- `PackPlcWriteDriveCamPlatformMoveToAbsPos`（F:19141）：取 `vp.at(0)` 的 X/Y 两个双字写 MOVE_POS_X_BACKUP。

### 9. 临时区多点数据（全部为双字，地址 = m_nPLCTempBaseRegAddr）

| 数据块 | 读/写函数 | 长度 | 布局（N = 点数） |
|---|---|---|---|
| FAFO 结果 | 写：PackRePlcCalTargetFixOffsetFAFOPos（F:19819） | 11N+1 | [0]=N；i<N：[1+4i]序号,[2+4i]X,[3+4i]Y,[4+4i]D（目标坐标）；i=N..2N−1 同步长存平台轴 X/Y/D；[1+8N+3i]序号,[2+8N+3i]板X,[3+8N+3i]板Y。bResult=FALSE 时 N=0，只写 1 个 0 |
| FAFO 板位置 | 读：PackPlcGetBoardPosForTarFixOffset 45 字（F:15343），解析（F:15387） | 45=11·4+1 | 只取 [1+8N+3i] 段的序号与 X/Y（÷10^幂），与上行写入格式对称 |
| 目标图像位置 | 读 41 字（F:15537），解析（F:15626） | 41=1+7·4+3·4 | [0]=N；每点 7 字：序号,X,Y,辅助0X,辅助0Y,辅助1X,辅助1Y；之后每点 3 字中取 [2+7N+3i]=轴X、[3+7N+3i]=轴Y（序号位与 D 不读） |
| 目标平台位置 | 读 33 字（F:15581），解析（F:15717） | 33=1+4·4+4·4 | [0]=N；每点 (序号,X,Y,D)；i=N..2N−1 的 [2+4i..4+4i] 为轴 X/Y/D |
| 二维码板关联 | 读 85 字（F:15305）解析（F:15453）；写 PackPlcSendDmCodeBoardAbsPos（F:19966） | 21N+1，读固定 85 | 步长 s=2·G+3=21（G=GUANLIANBOARDNUM=9，`vsVisionAlignDef.h:48`）：[1+s·i]序号,[2+s·i]图宽,[3+s·i]图高,[4+2j+s·i]/[5+2j+s·i]=第 j 板 X/Y |
| FAFO 板位（备用区） | 写 PackRePlcCalTargetFixOffsetFAFOBoardPos（F:20062） | 3N+1 | 地址 MOVE_POS_X_BACKUP；[0]=N，(序号,X,Y)×N；不记翻译日志 |

所有固定长度读块都按 N≤4 设计（45、41、33、85 都恰为 N=4 的长度）。坐标解码一律 `v/10^ex|ey|ed`；图像尺寸、序号原样。

## 接口与调用关系

本范围调用：
- `m_pCommProRegBase->PackWriteRegInfo / PackReadRegInfo / AnalyzeAswReadReg / AnalyzeAswWriteReg`（PLC 协议基类；末参 bool = 是否双字）。
- `F:7060 ConvertToPlatformXYDAxisPos(vector<int>)`、`F:6836 ConvertToPlatformXYDAxisPos(vector<CString>)`、`F:7283 ConvertToCamXYAxisPos`、`F:7322/7336 PackPlcParam`、`F:45708 WordToDoubleWord`、`F:45741 DoubleWordToWord`、`F:45797 GetReadDataNum`、`F:45823 TransAxisCmdData`、`F:7678/7801 Set(Write|Read)RegTranslateResultInfo`、`F:7864/7874 SetAnalyzeAsw(Write|Read)RegTransInfo`、`AnalyzeCommandParam`、`PackParam`。
- 平台换算：`CPlatformXY1Y2Info::ConvertXYDPltfmPosToXY1Y2PltfmPos`、`CPlatformX1X2YInfo::ConvertXYDPltfmPosToX1X2YPltfmPos`、`CPlatformX1X2Y1Y2Info::ConvertXYDPltfmPosToX1X2Y1Y2PltfmPos / GetEnableRelativeOffset`。

调用本范围（grep 所得）：
- `vsXYDVisionAlign.cpp:6895` 轮询解析 `AnalyzePlcSysWorkCmdReceived`。
- `vsXYDVisionAlign.cpp:39959-40180 CommuciateDrivePlatformAxisMove`：MMVA 全流程。
- `vsXYDVisionAlign.cpp:42153/42179/42207`：清 PLC 触发、置视觉触发、手动搜索。
- `vsXYDVisionAlign.cpp:5655-5734、62169`：视觉状态（断开/关闭/连接）。
- `vsXYDVisionAlign.cpp:39163`（当前轴位）、`39743/39769`（备用轴位）、`40356/40486/41695/41892`（相机轴位）、`45637/45909` 与 `vsXYDVisionAlign_Ex.cpp:2246/4731`（MoveToAbsPosBackup）。
- `vsXYDVisionAlign_Ex.cpp:4092/4584`：带 pPre 的相对 MMVA；`vsXYDVisionAlign_Liande.cpp:3612` 也调用带轴 MMVA。

## 复刻要点

1. **两套指令编号**：双字比对/回写 `m_nCmdVal`，单字比对/回写 `m_nVCmdValue`（第 3 节表）。结果码双字 0/−1、单字 1/2。必须逐值照搬，PLC 程序靠这些值判断。
2. **数据量**：双字 10/7、单字 12/6（带轴/不带轴）；单字只有 P1..P4，FTGC/FOBC 在单字下拿不到 nP5。
3. **字序**：单字模式的 32 位值 = 低地址低字 + 高地址高字；坐标、轴位、临时区即使在单字模式也走双字读写。
4. **整数化**：写出 = `round_half_away(v·10^exp)`（exp>0 才乘）；读入 = `v/10^exp`，不取整。缺省 X/Y 幂 4、D 幂 5、图像坐标幂 2、指令/结果码幂 0。
5. **YXD 顺序**：指令块尾随轴位、MNPS 当前轴位、MMVA/备用轴位下发都按 `m_eCmdParamOrderType` 交换 X/Y；但「备用轴位读取」（F:15977）和字符串 FALL/FOFS 解析不交换——照旧复刻。
6. **MMVA 时序**：带轴模式一帧写「触发=1+指令+0 参数+轴」；不带轴模式依次写轴→写指令→置触发，每步等写应答。到位轮询读 PLC 指令块，判定 `v0≠0 && v1==MMVA && v2==OK码`；1 ms 间隔、30 s 超时；结束清 PLC 触发。相对模式（传 pPre）发的是差值。
7. **回复地址**：通用回复在 VISION_CMD_DATA（双字 0052 / 单字 0021）；FCLB/FCBS/FTGC 在带轴模式下改为 VISION_CMD_TRIGGER 起 3 字并自带触发字；FRST/FCHK 只写 1 个字（无 R1）。
8. **4 轴平台**：X1X2Y1Y2 非相对模式 Y2 = ∓2·Y0 − Y1；数据量双字 +1、单字 +2。
9. **临时区块长度**固定 45/41/33/85（N≤4），写入长度 11N+1、21N+1、3N+1。
10. 未知指令值、参数个数不符、轴值转换失败 → `eCmdUnknow`，但 `bTriggered` 已为 TRUE（调用方需按「已触发但未知」处理）。

## 疑点与缺陷

1. **单字模式 FGTC 用错编号**：F:12349 比对 `m_FGTCParam.m_nCmdVal`（63）而非单字值 69；PLC 若发 69 会落到「未知」。FSOL（F:12936）同样用错但两值都是 96，碰巧无害。
2. FGTC 的 `m_nPType` 误取 `m_FTGCParam.m_nPNum`（=8，F:10923、12351）；单字 FGAP 的 PType = PNum−3 = −1（F:12488），与双字（=PNum）不一致。
3. **赋值当比较**：`AnalyzeAswPlcDrivePlatformMoveCompleted` 的 `else if (v[2] = -1)`（F:19791）与 `= 2`（F:19810）恒真，凡非 OK 一律 `eAswUnkown`，末尾 `eAswCmdErr` 只在指令码匹配前才可能返回。
4. `PackPlatformAxisData` 与旧实现判空用 `m_SystemOptionCofing.m_pTempPlatformInfo`，实际却强转 `m_pMidPlatformInfo` 来用（F:16282/16287 等），二者不一致时可能空指针。
5. **行为变化**：现行 `PackPlatformAxisData` 对 XYD 也做「本次−前次」（F:16426-16435），旧版 XYD 忽略 pPre（F:16648-16670）。复刻时以现行版为准，但要知道老现场若依赖旧行为会不同。
6. 相机轴位读取偏移可疑：双字从 0022 读 6 个，相机 2 取 v3、v4，按现行地图即 0028（TEMP_BACKUP）与 0030（X2），只与被注释的旧地图（X2=0026、Y2=0028，从 0020 起读）吻合；单字从 0014 读 4 个双字，v3 落在 0020-0021（视觉触发/指令字）。推测是插入 TEMP 轴后未同步修改。
7. 临时区解析不校验 N：N>4 时 `operator[]` 越界（F:15409、15476、15650、15741）。写入函数也不限制 N。
8. `PackPlcWriteDrivePlatformMoveToAbsPosBackup` 去掉了 `m_pCommProRegBase` 判空（F:19226-19234 注释），且 X1X2Y1Y2 走 default 当 XYD 写（F:19371-19421 注释）。
9. `PackPlcWriteDriveCamPlatformMoveToAbsPos` 直接 `vp.at(0)`，空向量抛异常（F:19165）。
10. `PackRePlcCalTargetFixOffsetFAFOBoardPos` 不调用 `SetWriteRegTranslateResultInfo`（F:20102-20108），日志缺这一帧。
11. 寄存器模式 FALL/FOFS 只取 P1（F:11891-11926、13287-13322），设定值须由调用方另读（推测走备用轴位读取，`vsXYDVisionAlign.cpp:39743`）；字符串模式则从参数里 atof。
12. FGLU 的 PNum=1 却读 P1..P3；FCAR PType=PNum−2=4 但只有 P1、P2 有值——PType 语义混乱，复刻时以「实际读取的字段」为准。
13. `nRegAdrr`、`dBase` 等局部变量在解析函数里计算后未使用（F:10569、10592、12005、12028、19742）。
14. `PackPlcParam(int)` 若用户把 `m_nCommUnitExp` 设成 >0，指令码和结果码也会被乘 10^exp——属配置陷阱，缺省 0 无影响。
15. 死代码：`#else` 段（F:16619-17319）与 `#if 0` 段（F:17321-18965，内含更早的「无触发字、从 VISION_CMD_DATA 起写、长度 GetReadDataNum()−1、用 m_nPlatformY1CoordType」注释版），记录了协议演变：早期 MMVA 不带触发字，后来改为触发+指令同帧。
