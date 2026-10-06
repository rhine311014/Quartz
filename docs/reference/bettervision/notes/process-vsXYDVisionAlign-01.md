# process-vsXYDVisionAlign-01 对位主流程：PLC 指令分发器 + FAAC / FCLB / FDRS / FCHB（vsXYDVisionAlign.cpp 第 1–8255 行）

> 源文件：`VisionASM10/vsXYDVisionAlign.cpp`（UTF-8 BOM，全文件 71446 行）。本分片覆盖 1–8255 行，已逐段读完。
> 下文行号均指该文件，另注明者除外。`P1/nP2…` 指协议解析后的指令参数字段（`m_XXXXParam.P1` 等）。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| 文件头 `#include`、`THIS_FILE`、`DEBUG_NEW` | 1–27 | MFC 调试内存宏 |
| `VCRemoveFile(CString)` 前向声明 | 29 | 本文件只声明，定义在别处（本范围内只在注释代码里用到） |
| `vcXYDVisionAlign::OnlineExFDRS` | 33–213 | FDRS「分步计算基准拾取位置」：拍照 / 取基准轴位 / 按角度算基准并存盘 |
| `vcXYDVisionAlign::OnSerialCameraACFInspectCandidateExFCHB(int, vector<int>, vector<int>)` | 216–861 | 多位置多模板「与」式检测（FCHB 的位置+模板掩码重载），带折弯检测与手动搜索弹窗 |
| 注释掉的全局表 `g_strPLCCMD[7]`、`g_strTrigerCMD[2]` | 868–869 | 旧版 PLC 指令名表（死代码） |
| `vcXYDVisionAlign::vcXYDVisionAlign()` | 871–879 | 构造：标定计数、拾取/空盘完成标志、读 ID 标志清零 |
| `vcXYDVisionAlign::~vcXYDVisionAlign()` | 881–884 | 空析构 |
| `vcXYDVisionAlign::DestroyWorkThread` | 886–1074 | 停通信、逐个唤醒并等待（5 s 超时则强杀）全部工作/辅助线程 |
| `vcXYDVisionAlign::IsSpecificCmd` | 1076–1098 | 判断指令是否属于「执行前后要切光源」的 9 条指令 |
| `vcXYDVisionAlign::WorkThread`（静态线程函数） | 1100–5745 | **PLC 指令主循环**：心跳、轮询触发、清触发、解析参数、分发约 60 条指令 |
| WorkThread 内被注释的旧 case：FTGT 旧版 | 1970–2167 | 含组合码 99–103 的旧解析（死代码） |
| 同上：FTGC 旧版 | 2315–2521 | 死代码 |
| 同上：FAHL / FABO / FAAO | 3911–4068 | 死代码 |
| 同上：FALP 旧版 | 4299–4443 | 死代码 |
| 同上：FBIS | 4664–4696 | 折弯专用检测（死代码） |
| `vcXYDVisionAlign::OnlineAlignExFAAC` | 5750–6803 | FAAC 自动对位（对象候补搜索 + 多次迭代 + 居中基准 + 目标补偿） |
| `vcXYDVisionAlign::ReceiveCommPlcReg` | 6805–6926 | 寄存器协议一次轮询：读指令寄存器→判触发→清触发 |
| `vcXYDVisionAlign::ReceiveCommRepeat` | 6927–6979 | 阻塞收一帧回复，2 ms 轮询，30 s 超时 |
| `vcXYDVisionAlign::OnlineMulPosCameraCalibrateFCLB` | 6985–7718 | 多位置同时九宫格+旋转标定（只限对象 nMarkType=1） |
| `vcXYDVisionAlign::OnlineCalibrateFCLB` | 7721–7992 | FCLB 入口：切非触发、隐藏图形、按选项选择四种标定实现、统一回报成功 |
| `vcXYDVisionAlign::OnlineSingleCameraCalibrateFCLB`（前半） | 7994–8255（续至下一分片） | 单位置标定：参数检查、二维码曝光、取基准轴位、取标定移动位列表 |

引用到的宏（定义在 `vsBaseVisionAlign.h`）：`PLC_QUERY_PERIOD_TIME=80`（:39）、`HEART_BEAT_CYCLE_TIME=1500`（:40）、`WM_CAMERA_OUTLINE_UPDATE=WM_USER+83`（:103）、`COMM_WAIT_TIME=30000`（:119）、`WAIT_THREAD_QUIT_TIME=5000`（:120）、`MUTITARGETMAXNUM=8`（:125）。

## 工作原理

### 1. 工作线程总时序（WorkThread 1100–5745）

线程参数 `CWorkThreadObject{m_pOwner, m_nCommIndex}`，每个通信口（0/1，双口需 `m_bEnableMultiComm`）各一条线程（1106–1131）。`m_bEnableCommCustomization`（联得定制）时启动的是 `WorkThread_LianDe`，不是本函数（30803–30840）。

启动先 `Sleep(2000)`（1147）。主循环每轮：

1. `m_bCurThreadWorkFinished[n]=FALSE`；若正在做固定目标验证 / 尺寸验证（`m_bIsExecuteFixTargetCheck || m_bIsExecuteSizeCheck`），置完成后直接 `continue`，**没有 Sleep**（1165–1169）。
2. 未挂起分支（1171）：
   - 主界面手动搜索、产品管理、主界面调曝光期间 `Sleep(2)` 空转（1177–1181）。
   - 恢复运行后首轮重读平台选项 `GetPlatformOptionInfo`（1184–1188）。
   - 通信口 0 每到新的一小时更新数据记录目录（1191–1204）。
   - **心跳**（只对寄存器协议）：距上次超过 `HEART_BEAT_CYCLE_TIME`（1500 ms；注释写 800 ms）就 `ReOpenComm`；重开成功且选项 `m_bVisionOnLineStatus` 打开则 `SendCommConnectStatus` 写「视觉在线」状态。共享通信下只有令牌持有者或并行模式才做（1207–1245）。
   - 通信口 0 检查每台相机在线，掉线就 PostMessage `WM_CAMERA_OUTLINE_UPDATE` 并 `Sleep(2000)`（1259–1269）。
   - **收指令**（1274–1329）：寄存器协议先 `SetReadWriteAxisPosWithCmd(option.m_bReadWriteAxisPosWithCmd)`，清空 `m_dstrTranlateResultInfo`，调 `ReceiveCommPlcReg`；共享通信没收到就交令牌、`Sleep(80)`；无协议走 `ReceiveCommInfo` 收字符串；手动触发模式只有通信口 0 用 `RecvManualTriggerCmd`。
   - 没收到：`Sleep(PLC_QUERY_PERIOD_TIME=80)` 后 `continue`（1333–1337）。**即 PLC 轮询周期约 80 ms + 一次读寄存器往返。**
   - 收到：`InitErrCode`；无协议 / 手动触发时用 `AnalyzeSysWorkCmdReceived(strReceive)` 解析（1341–1358）；`SetErrCodeCmd`。
   - 特殊通信握手（`m_CommParamInfo[n].m_bUseSpecialComm`）：握手成功前只接受 `FCHK` 且 `P1==10`，回 `SendCommResultFCHK`；其它指令报「握手失败」并丢弃（1364–1392）。
   - 自动标定中途收到非 FCBP 指令：关闭标定图形、清 `m_bIsAutoCalibrating`（1400–1404）。
   - `IsSpecificCmd` 为真时，把本工位全部光源通道亮度设 255（1411–1434）；分发结束后再设 0（5568–5591）。这是 2025 年加的现场定制，日志按工位 0→控制器 1、2，工位 1→控制器 3、4 编号。
   - `switch` 分发（1436–5565，见第 2 节）。
   - `SaveImageIndexInfo()`；非并行共享通信处理完交令牌（5593–5606）。
3. 挂起分支（5611–5686）：通信口 0 清空 `m_vvpMarkImagePos`（标定过程缓存的各次图像坐标）并把 `m_nCurCalibrateIndex=0`；置「下次恢复重读选项」；寄存器协议且在线状态开启时，**只写一次** `PackPlcWriteSetVisionStatus(eVsDisconneted)`（视觉挂起）。
4. 每轮末 `m_bCurThreadWorkFinished[n]=TRUE; Sleep(5)`（5687–5688）。
5. 退出循环后，寄存器协议且在线状态开启：写 `eVsCloseSoft`（软件退出）（5693–5739），置 `m_bExitWorkThreaded`。

每条指令统一套路：`SaveUseTimeStatic(0,"+指令[XXXX]:开始执行")` → 解析参数到 `nParam`（整数）/`dParam`（轴位）→ `PackReceTranslateInfo(strCmd, n, nParam, dParam)`（界面翻译日志）→ 调 `OnlineXxx` → 复位标志 → `SaveUseTimeStatic(0,"-指令[XXXX]:执行结束 耗时:%.3fms")`。这两行就是运行日志里成对出现的「+指令 / -指令」。

### 2. 指令参数解码表（WorkThread switch）

通用规则：
- 「PLC」= 寄存器协议（`IsPlcProtocolType()`），每个参数固定占一个寄存器，没用的位 PLC 填 0（1904–1905）。「无协议」= 字符串，参数**从后往前**省略，`m_nPType` = 字段个数（含 3 个轴位），解析用 switch 贯穿（fallthrough）收集后再 `std::reverse`（1839–1900）。
- 轴位 X/Y/D：无协议看 `m_nPType`；PLC 看选项 `m_bReadWriteAxisPosWithCmd`。拿到轴位就置 `m_bCmdParamAxisPosEanble=TRUE`，后续取轴位走 `CommParamGetPlatformAxisAbsPos`（直接用指令里的值）而不是再读 PLC（7084–7091、8155–8162）。
- 「拍照后对位」字段（FTGT nP4、FTGC/FOBC nP5、FOBJ nP4）在 `m_bEnableAlignAfterSearch` 下：`0<v<100` → `m_nOffsetIndex=v-1, m_nAlignType=1`；`v>100` → `m_nOffsetIndex=v-101, m_nAlignType=2`；其余（含 v=100、v≤0）→ `m_nAlignType=-1`（1852–1867、1927–1943）。指令结束复位 `m_nAlignType=-1`。
- 「多目标 / 下料补偿」字段：`m_bEnableMutiTarget` 时写 `m_nMutiTargetCurIndex=v-1`，否则作 `nBenchOffsetIndex=v-1`；`m_nMutiTargetCurIndex` 越出 `[0,8)` 归 0（3150–3201）。
- 「扩展产品 / 目标固定补偿」字段：`m_bEnableMultiCalibExtension` 时作 `nExProductIndex=v-1`（部分指令还要求选项 `m_bAlignExProduct` / `m_bTargetSearchExProduct` / `m_bObjectSearchExProduct`），否则作 `nTarFixOffsetIndex=v-1`。搜索类指令用 `SetAlignExProductIndex(v-1)`，有效范围 `0 ≤ v-1 ≤ m_nMultiCalibExtensionMaxNum+1`，越界归 0（2654–2680）。
- **PLC 填 0 的后果**：`v-1=-1`，即 bench / tarFix / exProduct 索引为 -1（下游怎么解释 -1 需看后续分片）。

| 指令 (枚举) | 行 | 参数解码 | 置位标志 | 调用 |
|---|---|---|---|---|
| FBPF (`eCmdFBPF`) | 1439–1492 | P1-1=起始模板，P2=执行模式，P3-1=补偿号，P4=折弯平台号；无协议 PType=7 或 PLC+RW 选项带轴位 | `m_bAutoAlign` | `OnlineAlignExFBPF_Ex(n, P1-1, P4, P2, P3-1)` |
| FCLB (`eCmdCalibrateFCLB`) | 1497–1529 | P1=nMarkType（0 目标/1 对象），P2=标定号（1 起）；`m_nPType==5` 时 P3–P5 为轴位 | — | `OnlineCalibrateFCLB(P2-1, P1, n)` |
| FCBS | 1532–1562 | P1（1 压头目标/0 玻璃对象/2 计算），P2；PType 5 带轴位 | — | `OnlineCalibrateFCBS(P2-1, P1, n)` |
| FCPR 相机轴标定 | 1565–1590 | P1 标定号，P2 类型 | — | `OnlineFCPRCalibrate(P1-1, P2, n)` |
| FCBP 关联 | 1593–1687 | P1 类型，P2 标定号，P3-1→`m_nCalibTargetMovePosIndex`，nP4-1=扩展号（需多扩展；无协议 PType 4） | `m_bIsAutoCalibrating=TRUE` | `OnlineFCBPCalibrate(n, P2-1, P1, ex)` |
| FDRP | 1690–1718 | P1=角度号，P2-1=扩展号（需多扩展），越出 `[0,MaxNum]` 归 0 | — | `OnlineExFDRP(n, P1, ex)` |
| FDRS | 1721–1769 | P1=功能，P2-1=位置，P3=角度号，P4-1=扩展号 | — | `OnlineExFDRS`（第 4 节） |
| FGTH 点胶示教 | 1772–1801 | P1-1 位置，P2-1 起始模板，P3-1 扩展号 | — | `OnlineProductGlueFGTH` |
| FCAR 贴合轴注册 | 1804–1822 | P1 序号，P2 类型 | — | `OnlineFCARCalibrate(n,P1,P2)` |
| **FTGT** 目标拍照 | 1826–1969 | P1-1=位置；nP2=多目标号；nP3=扩展号（PLC 还要 `m_bTargetSearchExProduct`；无协议不要）；nP4=拍照后对位；轴位 P2–P4 | `m_bTargetSearchTest` | `OnlineAlnTargetSearchExFTGT(P1-1, ex)`，ex 缺省 -1；结束写 `m_nManualTargetSearchIndex` |
| FTGC 目标候补 | 2170–2314 | P1-1 位置，P2-1 起始候补模板；nP3 多目标，nP4 扩展（PLC 还要求 `m_eExProtocolType==eExProReserved1`），nP5 拍照后对位，轴位 P3–P5 | `m_bTargetSearchTest` | `OnlineAlnTargetSearchCandidateExFTGC(n, pos, pat, ex)` |
| FTGG | 2524–2539 | P1-1 | — | `OnlineGetTargetImagePosFTGG(pos,n)` |
| FGTC | 2542–2566 | P1-1 位置，P2-1 模板 | `m_bTargetSearchTest` | `OnlineAlnSearchExFGTC(pos,pat,n)` |
| FCNO | 2569–2601 | P1；PType 4 带轴位 | `m_bTargetSearchTest` | `OnlineAlnTargetSearchExFCNO(P1-1,n)`（对象位置设为图像中心） |
| **FOBJ** 对象拍照 | 2606–2783 | P1（传入时 -1）；nP2 检测（已无作用），nP3 扩展（需 `m_bObjectSearchExProduct`），nP4 拍照后对位；轴位 P2–P4 | `m_bObjectSearchTest`，先 `SetAlignExProductIndex(0)` | `OnlineAlnObjectSearchExFOBJ(P1-1,n)` |
| FOBC 对象候补 | 2786–2975 | P1、P2（传入时各 -1）；nP3/nP4/nP5 同 FTGC；轴位 P3–P5 | 同上 | `OnlineAlnObjectSearchCandidateExFOBC(n, P1-1, P2-1)` |
| FOBG | 2978–2992 | P1-1 | — | `OnlineGetObjectImagePosFOBG(n,pos)` |
| FGAP | 2995–3016 | P1-1 位置，P2-1 模板 | `m_bObjectSearchTest` | `OnlineAlnSearchExFGAP(n,pos,pat)`（相对图像中心偏差） |
| FCNT | 3019–3052 | P1；PType 4 轴位 | `m_bAutoAlign`、`m_bObjectSearchTest` | `OnlineAlnObjectSearchExFCNT(n,P1-1)`（目标设为图像中心） |
| FTOC 目标对象同拍 | 3055–3108 | P1、P2；无协议 PType 5 时轴位取 P5–P7 | `m_bObjectSearchTest` | `OnlineAlnSearchCandidateExFTOC(n,P1-1,P2-1)` |
| **FACO** 只算偏差 | 3113–3209 | P1-1=补偿号；nP2 多目标/下料补偿；nP3 扩展/目标固定补偿 | — | `OnlineAlignFACO(n, off, bench, ex, tarFix)` |
| **FALG** 一次对位 | 3212–3307 | 同 FACO | — | `OnlineAlignExFALG(...)` |
| **FAAL** 自动对位 | 3310–3435 | 同 FACO；无协议 PType 4/5/6；PLC 下扩展号还需 `m_bAlignExProduct`；轴位 P2–P4 | `m_bAutoAlign` | `OnlineAlignExFAAL_Base(...)`（定义在 56214） |
| FVAL 虚拟对象对位 | 3438–3566 | 仅 PLC，同 FAAL | `m_bAutoAlign`；调用前后 `m_pAlignerTool->SetFVALProcessAlign(true/false)` | `OnlineAlignExFVAL` |
| **FAAC** 候补自动对位 | 3569–3736 | P1-1 补偿号，P2-1 起始候补；nP3 多目标/下料（缺省 bench=-1）；nP4 扩展（需 `m_bAlignExProduct`）/目标固定；轴位 P3–P5 | `m_bAutoAlign` | `OnlineAlignExFAAC`（第 3 节） |
| FXYA | 3739–3908 | 同 FAAC | `m_bAutoAlign` | `OnlineAlignExFXYA(n, off, pat, ex)`（bench/tarFix 丢弃） |
| FMCO | 4071–4090 | P1=补偿个数，`<1` 取绝对值 | — | `OnlineAlignExFMCO(n,cnt)` |
| **FALP** 拾取 | 4093–4297 | P1-1 补偿号；nP2：扩展号与多吸头模式（见下） | `m_bAutoAlign` | `OnlineAlignPickExFALP(n, off)` |
| **FWEL** 焊接 | 4446–4479 | P1-1 补偿号，P2-1 起始模板；PType 5 轴位 P3–P5 | `m_bAutoAlign` | `OnlineAlignExFWEL(n, off, pat)` |
| FSOL | 4482–4516 | 同 FWEL | `m_bAutoAlign` | `OnlineAlignExFSOL` |
| **FGLU** 点胶 | 4519–4558 | P1-1 胶路补偿；多扩展+ReservedI 时 P2（≤0 改 1）-1 为扩展号；选项 `m_bEnableAlignAfterCalcGluePath` 时 P3（不在 1..5 改 3）-1 为对位补偿 | — | `OnlineProductGlueFGLU(n, glue, ex, alignOff)` |
| FRST | 4563–4577 | — | — | `SendResetResult(n)`，错误码 eOK |
| FCHK | 4580–4593 | P1==10 才算握手 | 线程局部 `bSpecialCommSuccess` | `SendCommResultFCHK` |
| **FCHB** ACF 检测 | 4596–4617 | P1、P2 | — | `OnlineACFInspectCandidateExFCHB(n, P1-1, P2-1)` |
| FCHC | 4620–4642 | P1、P2、P3 | `m_bObjectSearchTest` | `OnlineACFInspectCandidateExFCHC(n, P1-1, P2-1, P3-1)` |
| FINS | 4645–4662 | P1=0 目标相机/1 对象相机，P2 位置 | — | `OnlineProductInspectFINS(n, P1, P2-1, 0)` |
| FQRC / FQRI | 4699–4726 | FQRI: P1、P2 | — | `OnlineSaveQRCode(n)` / `OnlineInspectQRCode(n,P1-1,P2-1)` |
| FSPE | 4729–4748 | P1 目标0/对象1，P2 位置，P3 候补 | — | `OnlineSetProductExposureFSPE(n,P1,P2-1,P3-1)` |
| FWLD / FWDR | 4751–4784 | P1 类型，P2-1 位置 | — | `OnlineGetSearchWorldPosFWLD` / `…RadiusFWDR(n,pos,type)` |
| FGOW | 4787–4822 | P1-1、P2-1；PType 5 轴位 | `m_bObjectSearchTest` | `OnlineAlnSearchExFGOW` |
| FGTW | 4825–4977 | P1-1、P2-1；nP3 多目标，nP4 扩展（99–103 组合码分支为空），轴位 P3–P5 | `m_bTargetSearchTest` | `OnlineAlnSearchExFGTW` |
| FAFO | 4980–5064 | P1 类型，P2 位置，P3 补偿号，nP4-1 扩展 | — | `OnlineCalTargetFixOffsetFAFO(n,P1,P2-1,P3-1,ex)` |
| FGTP | 5067–5208 | 同 FGTW，但 PLC 分支不读轴位 | `m_bTargetSearchTest` | `OnlineAlnSearchExFGTP` |
| FCPI（枚举 `eCmdChangePlatformIndex`） | 5211–5226 | P1 工位号 | — | `OnlineSetPCBPrecisionFCPI` |
| FSPC / FSSV | 5231–5292 | P1-1 大品种，P2-1 小品种；`m_bProductFaChd` 时 `GetProductIndex(Fa,Chd)`，否则 P1-1 | — | `OnlineSetProductIndex` / `OnlineSaveProductIndex` |
| FGSP | 5256–5266 | — | — | `OnlineGetProductIndex` |
| FGAL / FALL | 5295–5336 | P1：0 对准精度 / 1 最终精度；FALL PType 4 轴位 | — | `OnlineGetAlignPrecisionFGAL` / `OnlineSetAlignPrecisionFALL` |
| FGAC / FALC | 5339–5364 | FALC P1=最大对位次数 | — | `OnlineGetAlignTimeFGAC` / `OnlineSetAlignTimeFALC` |
| FGOF / FOFS | 5367–5407 | P1（-1 为补偿号）；FOFS PType 4 轴位 | — | `OnlineGetAlignOffsetFGOF` / `OnlineSetAlignOffsetFOFS` |
| FGPO | 5410–5420 | — | — | `OnlineGetPlatformOffsetFGPO` |
| FVAS | 5423–5440 | P1≠0 → TRUE | — | `OnlineSetProductVirtualAln` |
| FPEP / FPCP / FPRN | 5443–5499 | 品种 Fa/Chd 都 -1；FPRN P3=名称长度 | — | 产品清空 / 复制 / 重命名 |
| FCCI | 5502–5516 | P1-1 源、P2-1 目的标定号 | — | `OnlineCopyCalibrateInfo` |
| FVPC | 5519–5544 | P1 对象虚拟模式、P2 目标虚拟模式，越出 0..4 归 0 | — | `OnlineSetPositionVirtualIndex` |
| 未知 | 5546–5561 | — | — | 错误码 `eCmdCommCommandUnknow` |

FALP 的 nP2（4104–4139、4152–4286）：多扩展 + `m_bAlignExProduct` 时，`0≤nP2-1≤MaxNum+1` 则 `SetAlignExProductIndex(nP2-1)`，否则 0；`nP2≥100` 时 `m_nPickMutiExMode=nP2`。`m_nPickMutiExMode` 为 100 或 200 时再加 `m_nMultiCalibExtensionMaxNum+1`（4283–4286），即「xx=00 表示 xx=扩展数」。注释里的输出格式（寄存器协议从备用地址 +100 起）：
- `1xx`：每个扩展最多输出 xx 个结果，不足则后面的扩展整体前移；每段 = `[结果数, (序号, X, Y, D)…]`。
- `2xx`：每个扩展固定占 xx 个槽，不足补 0，地址不前移。
- `300`：扩展 k 只输出第 k 个结果。

### 3. FAAC 自动对位（OnlineAlignExFAAC 5750–6803）

**前置检查**（5759–5797）：系统参数、当前产品、所有相机在采集、对象搜索工具有效；任一失败 → `ReportAlignResultFAAC(n,FALSE)`。

**准备**：
- `SetAlignExProductIndex(ex)`，再 `SetObjectInfoToAlignTool_MultiEx` / `SetTargetInfoToAlignTool_MultiEx`（5804–5806），把对应扩展的缓存送进对位工具。
- 多目标：`m_bTargetMarkSearchSucceed = m_vbMutiTargetMarkOK[m_nMutiTargetCurIndex]`；成功则把该槽的目标图像坐标 `m_vMutiTargetMarkImagePos[k]` 与各位置轴位 `m_vpMutiTargetPlatformAxisPos[k][i]` 设为当前目标（5881–5896）。**目标缓存就是之前 FTGT 写下的结果。**
- 在 `m_csAlignerOffset` 临界区内把补偿号、下料补偿号、目标固定补偿号同时写进产品参数和对位工具参数（5904–5913）。

**目标来源**（`option.m_nTarInfoCommModeInDiffPC`，5925–6056）：
- `2`：`CommuciateGetTargetImagePos` 从 PLC 取目标**图像坐标**+轴位；位置号必须落在 `[PosNum/2, PosNum)`（目标位在后半段），否则 `ePlatformPosNumError`；写入后若非固定目标验证则 `CheckTargetDistance`（目标间距超限 → 失败）。
- `1`：`CommuciateGetTargetPlatformPos` 取目标**平台坐标**+轴位，`SetIsReadTargetPlatformPos(TRUE)`，把目标平台坐标全部标 OK 后写入；同样做距离检查。位置越界时只回失败、不设错误文本。
- 其它（0）：要求 `m_bTargetMarkSearchSucceed`（之前 FTGT 成功），否则 `eTargetSearchErr`「请先保证目标搜索成功」。

**迭代**（M = 产品 `m_nAlignerMaxTime`，`for i=0..M`，6089–6799）：
1. `m_nAlignTime=i+1`；对象拍照：
   - 目标对象相机分离：`SetDefaultObjectSearchMarkPos(TRUE)` 后选位置：开启虚拟位置且产品启用虚拟模式时按 `m_nObjectPositionVirtualMode` 0→{0,1}、1→{2,3}、2→{0,2}、3→{1,3}，其他值直接 `return FALSE`（**不回报 PLC**）；开启选项但产品未启用 → {0,1,2,3}；未开启 → {0..PosNum/2-1}（6097–6168）。
   - 不分离：全部位置 {0..PosNum-1}（6184–6188）。
   - 调 `OnSerialCameraAlignerObjectSearchCandidateExFOBC(n, vnPos, nStartPatIndex)`（定义在 21729），失败 → 回报失败。
2. 居中基准对位（`m_bEnableAlignBenchCenter`，只在 i=0）：用图像中心十字当目标（`SetDefaultCrossBenchTargetSearchMarkPos`、`m_vpCrossBenchPlatformAxisPos`、`m_mpCrossBenchMarkImagePos`），`SetInnerAlignBench(TRUE)` 后 `ExecuteAlign(0)`，记下 `cpBenchOffset=GetAlignPlatformOffset()` 与 `benchPlatformXYDAxisPos=GetAlignPlatformMovementResults()`，然后恢复真实目标（6205–6244）。这两个值随成功回报一起写给 PLC。
3. `ExecuteAlign(i)`（对位库计算，见 vsBaseVisionAlign.cpp:38580），失败 → `IDS_SB_EXCUTE_ALIGN_CALCULATE_FAILED`。
4. **一次对位模式**（`m_bAlignOneTime`，6268–6424）：产品偏差、平台偏差在启用目标补偿时加上 `AlnTargetOffsetX/Y`；`IsAxisMoveOverRun(cp)` 超程 → 失败；取移动绝对位；目标补偿开启且**不**发 PLC 时把补偿加进移动量（`AddLastTargetOffsetForAln`）；`CommuciateDrivePlatformAxisMove` 下发目标轴位并等 PLC 到位；成功后回报成功（目标补偿要发 PLC 时，回报里额外带补偿后的绝对位）。只动一次，不复拍。
5. **判结束**（`i≠0 && IsAlignFinished(i+1)`，6427–6633）。对位库 `vcBaseAlignTool::IsAlignFinished`（vsAlignTool10/vsBaseAlignTool.cpp:26442）对 XYD 平台的规则：
   - 记 Δ = 产品偏差 `m_ProductOffset`，ε = 对位精度 `GetAlignerPrecision()`。
   - 若 `nTimes ≤ M`：`|ΔD|≤εD ∧ |ΔY|≤εY ∧ |ΔX|≤εX` 时结束且成功，否则未结束。
   - 若 `nTimes > M`：一律结束，成功标志 = 上述三条不等式是否成立。
   - XY / X / Y / XYPD 平台改用平台偏差，且只比 X、Y。
   - 结束后：目标补偿开启、成功、不发 PLC → 额外再走一步「把补偿加到移动量」并驱动平台；成功时按三种情况回报：发补偿给 PLC（带补偿绝对位）、贴合轴注册 `m_bEnablePlatformFit`（回报 `GetAlignFitPlatformOffset()`，bench 标志置 FALSE）、普通（带居中基准）。失败 → 错误码 `eMulAlignNumOver` + 回报失败。返回 `IsAlignSucceed()`。
6. 未结束（含 i=0）：超程检查 → 取移动绝对位 → 驱动平台到位 → 更新 `m_CurPlatformAxisPos`（XYPD 平台的 D 取对象轴位里的角度，「D 角度不累加」）→ 记录日志 → 保存 `cpPreAbsolutePos`（当前未被使用）（6634–6797）。

于是 **最多移动 M 次、拍照 M+1 次**；`m_apAlignerProcesInfo.nTimes` 在结束时等于已动作次数 i。M=0 时循环只跑 i=0（动一次），然后落到 6801 **直接回报成功、不复检**。

### 4. FDRS 分步基准拾取（OnlineExFDRS 33–213）

- 先 `CheckSysParamIsSafe`，失败回 `ReportResultFDRS(n,FALSE)`。
- `nFunction=1` 拍照：对象启用多 Mark 时只拍位置 0；否则位置 0/1 拍指定位，`nPosIndex==4`（P2=5）拍全部位置，其他 → `eCmdParamIsError`。均走 `OnSerialCameraAlignerObjectSearchExFOBJ(vnPos, n)`。
- `nFunction=2`：`GetCalibAlignerBenchPickPlatformAxisPos(n)` 取基准拾取轴位。
- `nFunction=3`：角度号必须 1..4，`ExecuteBenchMarkPick(n, angle-1, ex)` 后 `SaveBenchMarkPick()` 存盘；状态栏用 `IDS_CALCU_0_SUCCESS + angle-1`。
- 其他 nFunction 值不进任何 case，**直接回报成功**（211）。

### 5. FCHB 多模板「与」检测（OnSerialCameraACFInspectCandidateExFCHB 216–861）

由 65304 处调用（另一分片的 FCHB 入口）。`vnPatIndex` 长 5，第 j 位为 1 表示选中标准模板 0 / 候补 1–4（218–221）：
1. 检查系统、产品、检测工具；`vnPatIndex.size()!=5` 或位置数为 0 → 参数错。
2. 折弯开启读产品 ID（`m_bBendingProductID` → `CommunicateGetAlignProcessProductID`），写入 `m_BendInspectResultInfo.m_strProductID`。
3. 选项 `m_bEnableSearchShutter`：按第一个选中模板切检测曝光（`eInspectSearchCameraExposure`），失败只报警不中止。
4. `Sleep(ObjectSearchDelayTime)`，隐藏图形，`SnapSearchImage(vnPos)`。
5. 候补未启用：选中任一候补即判失败；选中标准 0 时把 `m_vnInspectSearchStartPatIndex/EndPatIndex` 设 0 后 `SearchMark(eInspectSearch)`。候补启用：对每个选中模板 j，界面没勾该候补则判失败并停；否则把起止模板设 j 再搜。结果逐个记入 `vbSearchSucceed`、`vnSearchIndex`。
6. 汇总：没有任何模板参与 → 失败；否则全部「与」。对 `eBaseRoughCombineSearchTool`（两几何定位）把辅助点 0 写为目标图像坐标、辅助点 1 写为对象图像坐标，并用一个新建的空轴位调用 `SetObjectPlatformPos/SetTargetPlatformPos`（593–604）。
7. 折弯检测（`m_bBendingInspect`）：失败且 `m_bManualAfObjSearchFail` 且恰好 2 组两几何结果时弹手动搜索（可选通知 PLC `SetPlcManualSearch`）；成功则 `SetBendAlignProcess(FALSE)` 下调 `BendingAlignProcessInfo` 算折弯结果，结果覆盖成功标志，记 `VisionInspectBendRecord`。
8. 存 VDB（选项），`ReportACFInspectResultFCHB(n, ok, -1)`；成功时 `nSuccessPatIndex=-1`。

### 6. 寄存器轮询与握手（ReceiveCommPlcReg 6805–6926、ReceiveCommRepeat 6927–6979）

一次轮询：
1. 加共享通信锁，先读一次把串口残留清掉（6810–6812）。
2. `PackPlcReadSysWorkCmd` 打包「读指令寄存器块」（`CommProtocolXYDFast.h:2534`），记发送时刻（`分-秒-毫秒`）。
3. 加锁发送，`ReceiveCommRepeat(bLog=FALSE)` 等回复，解锁。
4. 基恩士串口 PC-Link：回复 `"E1"`（PLC 重启后未开链）→ 发 `"CR"` 并等回复，本轮一律返回 FALSE（6856–6883）。
5. 解析：联得定制用 `AnalyzePlcDoubleWordSysWorkCmdReceived_LianDe`，否则 `AnalyzePlcSysWorkCmdReceived(strInfo, bTriggered)`。
6. 有触发：在通信窗口打印原始收发与时刻，然后 **`ClearPlcPlatformTrigger(n)` 先清触发寄存器**（定义在 42147），清失败本轮作废；返回 TRUE。无触发返回 FALSE。

即握手时序：**PLC 写指令码与参数并置触发 → 视觉轮询读到 → 视觉立刻清触发 → 执行 → 由各 `Report*` 写结果寄存器**。

`ReceiveCommRepeat`：每 2 ms 调一次 `ReceiveCommInfo`；`m_bStopNow` 立即返回 FALSE；累计 ≥ `COMM_WAIT_TIME`（30000 ms）或通信状态异常 → `eCommTimeOut`，状态栏显示「通信错误 / 停止或超时」200 ms 后清空，返回 FALSE。

### 7. FCLB 标定入口与多位置标定（7721–7992、6985–7718）

`OnlineCalibrateFCLB(nCalibPos=P2-1, nMarkType=P1, n)`：
1. 取 `nCalibCameraIndex = GetPosCameraIndex(nCalibPos / GetPosNum())`；该相机若在触发模式先切 `ePTNotTrigger`，结束后恢复原模式（7737–7747、7980–7989）。
2. 隐藏所有位置的对象图形；隐藏标定位置的目标图形（多扩展时用 `((nCalibPos%N)+N)%N`）。
3. 选择实现：
   - 选项「同时标定」`m_bEnableAllPosCalibrate`：多扩展 → 失败；`nCalibPos==4`（P2=5）→ 全部位置；`nCalibPos==19`（P2=20）→ 前一半位置；其它 → 失败。随后「轴移动验证」或「整板二维码」模式 → 失败，否则走 `OnlineMulPosCameraCalibrateFCLB`。拾取相机固定装与否两支逻辑完全相同。
   - 未开启：轴移动验证 → `OnlineCalibrate_CheckByAxisMove`（13312）；整板二维码 → `OnlineSingleCameraCalibrateFCLB_WholeDmCode`（8820）；否则 `OnlineSingleCameraCalibrateFCLB`。
4. 成功：`ReportCalibResult(TRUE,n)`（9970），错误码 eOK。失败：只有「同时标定参数不合法」由这里回 FALSE（文案「相机同时标定参数设置异常」）；其他失败由子函数自行回报。

`OnlineMulPosCameraCalibrateFCLB(vnPos, nMarkType, n)`：
1. 检查（含所有相机在采集、标定搜索工具）；`nMarkType` 必须为 1（对象），多扩展不支持。基准位 `nRem = vnPos[0]`；目标对象分离且目标自动标定模式为 `eAlignDefort` 时所有位置必须 `< PosNum/2`。
2. 基准轴位：指令带轴位就用指令值，否则读 PLC；`SetCalibPlatformPos(base)`。
3. `GetCalibPlatformAxisMovePos(nRem, nMarkType)`（vsBaseVisionAlign.cpp:36805）得到移动绝对位列表，数量必须等于 `m_pAlignerTool->GetCalibPlatformMovePosNum(nMarkType)`。
4. 对每个移动位 k：
   - `m_bCalibSendRelativePos` 且平台为 X1X2Y / XY1Y2 时，把上一位（k=0 时为第 0 位）作为 `pPre` 一并下发（相对运动）。
   - 四轴 X1X2Y1Y2 在 k=9、10（旋转标定第 1、2 点）先回到第 0 位再去目标位（2023 年加的回原点）。
   - `CommuciateDrivePlatformAxisMove` 下发并等到位 → `Sleep(100)` → `Sleep(标定参数 m_nSearchDelayTime)` → 全部位置同时 `SnapSearchImage` → 模板起止 0 → `SearchMark(eCalibSearch)`；二维码标定时 `m_bIsFirstCalibPos=(k==0)`。
   - 搜索失败 → 「第 k 个移动/旋转位搜索失败」。
   - 记录：二维码模式直接存 `m_mpCalibMarkImagePos`（畸变在搜索过程内已校正）；否则标定参数 `m_nEnableDisCor` 时先 `ExecuteDisCorPoint` 去畸变再存。
5. 对每个位置 `ExecuteCalibrate(该位置的 k 组图像坐标, pos, nMarkType)` → `SetCurCalibratedInfo` + `SaveCalibratedInfoToCurProduct`。
6. 求精：nMarkType=1 且平台为 XYD / X1X2Y / XY1Y2 时，每个位置重复 `GetPlatformCalibRefineTime()` 次 `ExcutePlatformCalibrateRefine(pos, n)`（9608），日志记求精前后基准平台坐标及差值。
7. 再存一次标定结果，返回 TRUE（成功回报交给 OnlineCalibrateFCLB）。

`OnlineSingleCameraCalibrateFCLB`（本分片只到 8255）：`nMarkType ∈ {0,1,5}`；位置上限非多扩展为 N、多扩展为 N·(MaxNum+1)；`nRem = nCalibPos % N`、扩展号 = `nCalibPos / N`；分离相机 + `eAlignDefort` 要求 `nRem < N/2`；二维码标定先切 `eDmCodeSearchCameraExposure` 曝光；记「大品种/小品种/扩展/位置」日志；取基准轴位、取移动位列表（后续步骤在下一分片）。Debug 编译跳过「相机在采集」检查（`#if NDEBUG`，8016–8026）。

### 8. 线程销毁（DestroyWorkThread 886–1074）

置 `m_bStopNow`，`StopReceiveComm(0/1)`；对工作线程 0/1、CIM 数据发送线程、手动搜索线程、各搜索线程、存图线程、VDB 存图线程（还要释放队列中的对象并删临界区）、曝光线程、清理目录线程依次 `ResumeThread` → 置退出标志 → `WaitForSingleObject(5000)` → 超时则 `TerminateThread`。

## 接口与调用关系

本范围调用（主要）：
- 通信：`ReceiveCommInfo`、`SendCommInfo`、`ReOpenComm`、`SendCommConnectStatus`、`ClearPlcPlatformTrigger`（42147）、`CommunicateSendWriteRegStr`、`CommuciateDrivePlatformAxisMove`（39959）、`CommuciateGetPlatformAxisAbsPos`（39130）、`CommParamGetPlatformAxisAbsPos`（38886）、`CommuciateGetTargetImagePos/PlatformPos`；协议对象 `m_XYDCommProtocol.PackPlcReadSysWorkCmd / AnalyzePlcSysWorkCmdReceived / AnalyzeSysWorkCmdReceived / PackPlcWriteSetVisionStatus`（CommProtocolXYDFast）。
- 回报：`ReportAlignResultFAAC`（45869）、`ReportCalibResult`（9970）、`ReportResultFDRS`（44475）、`ReportACFInspectResultFCHB`（43817）。
- 对位库：`ExecuteAlign`（vsBaseVisionAlign.cpp:38580）、`IsAlignFinished/IsAlignSucceed`（39364/39375 → vsAlignTool10/vsBaseAlignTool.cpp:26442/26575）、`IsAxisMoveOverRun`（52180）、`GetAlignPlatformOffset / GetAlignProductOffset / GetAlignPlatformMovementResults`、`AddLastTargetOffsetForAln`（63831）、`ExecuteCalibrate`（37490）、`GetCalibPlatformAxisMovePos`（36805）、`ExcutePlatformCalibrateRefine`（9608）。
- 搜索：`SnapSearchImage`、`SearchMark`、`OnSerialCameraAlignerObjectSearchCandidateExFOBC`（21729）、`OnSerialCameraAlignerObjectSearchExFOBJ`、`CameraExposureSetting`、`ExeSaveVDBFile`、`CheckTargetDistance`（vsXYDVisionAlignCheck.cpp:14）。
- 各指令 `OnlineXxx` 处理函数（见第 2 节表）多数定义在本文件后续分片。

谁调用本范围：
- `WorkThread` 由启动函数在 30828/30840 用 `AfxBeginThread` 创建（非联得定制时）。
- `ReceiveCommPlcReg` ← WorkThread 1286/1313；`ReceiveCommRepeat` ← 本文件 6838、6870、40098、41961、42002、42091、42341、43389 等。
- `OnlineExFDRS` ← 1764；`OnlineCalibrateFCLB` ← 1524；`OnlineMulPosCameraCalibrateFCLB` ← 7846/7871；`OnlineAlignExFAAC` ← 3729；`OnSerialCameraACFInspectCandidateExFCHB(vector,vector)` ← 65304；`IsSpecificCmd` ← 1411/5568。

## 复刻要点

1. **轮询节拍**：无触发时每轮 `Sleep(80)`；执行完一条指令后 `Sleep(5)`；读回复每 2 ms 一次、30 s 超时；心跳 1500 ms 重开通信并写在线状态。挂起时只写一次「挂起」状态，退出写「软件退出」状态。
2. **清触发在执行前**：读到触发后立即清，然后才执行指令、写结果。PLC 侧逻辑依赖这个顺序。
3. **参数 1 起编号**：几乎所有位置号、模板号、补偿号、标定号都是 `P-1`；PLC 填 0 得到 -1，必须原样传给下游，不得擅自改成 0（例外：多目标号越界归 0；FDRP/FDRS/FGTH 扩展号越出 `[0,MaxNum]` 归 0；FVPC 越出 0..4 归 0；FGLU P2≤0→1、P3∉[1,5]→3；FMCO `<1` 取绝对值）。
4. **拍照后对位编码**：`(0,100)`→类型 1、偏移 v-1；`>100`→类型 2、偏移 v-101；100 本身无效。
5. **无协议参数从后往前省略**，`m_nPType` 为字段数；寄存器协议每个参数固定一个寄存器，轴位是否随指令由 `m_bReadWriteAxisPosWithCmd` 决定。
6. **指令差异要逐条照搬**：FTGT 的 PLC 分支扩展号多要求 `m_bTargetSearchExProduct`；FTGC 的 PLC 分支扩展号要求 `eExProReserved1`；FAAL / FAAC / FXYA 的 PLC 分支（FAAC/FXYA 两种协议都要）要求 `m_bAlignExProduct`；FACO/FALG 不要求；FAAC/FXYA 的 bench 缺省 -1，FACO/FALG/FAAL 缺省 0；FGTP 的 PLC 分支不读指令轴位。
7. **FAAC 迭代**：最多动 M 次、拍 M+1 次；i=0 必动；第 i≥1 轮用 `IsAlignFinished(i+1)` 判断；XYD 判精度用**产品偏差**三分量各自绝对值 ≤ 精度；超过 M 次一律结束，成功标志按精度给出。M=0 时动一次即报成功。
8. **居中基准对位**只在第 0 轮做一次，结果（平台偏差 + 移动绝对位）随成功回报写给 PLC。
9. **目标补偿**两种模式：不发 PLC → 补偿加进移动量（一次对位时在移动前加；多次对位时在精度达标后额外再动一步）；发 PLC → 不改移动量，回报里多带补偿后的绝对位。
10. **目标缓存**：FAAC 默认用先前 FTGT 留下的 `m_bTargetMarkSearchSucceed` 与目标图像坐标 / 轴位；多目标用 `m_nMutiTargetCurIndex` 槽；跨 PC 模式从 PLC 取目标（位置号必须在后半段）。
11. **FCLB**：P2=5 / P2=20 在「同时标定」下分别表示全部位置 / 前半位置；同时标定只允许对象（P1=1）且不支持多扩展；每个标定点到位后固定 `Sleep(100)` 再加搜索延时；四轴平台在第 9、10 点前回第 0 点；成功回报由入口函数统一发。
12. **光源定制**：FCLB/FSPC/FCBP/FTGT/FTGC/FTOC/FOBJ/FOBC/FGAP 执行前全部通道 255、执行后 0（现场定制，是否复刻要和用户确认）。
13. 日志格式 `+指令[XXXX]:开始执行` / `-指令[XXXX]:执行结束 耗时:%.3fms` 以及各步「xxx耗时: %.3fms」可原样保留，便于与 BetterVision 的运行日志逐行对比。

## 疑点与缺陷

- `HEART_BEAT_CYCLE_TIME` 实际 1500，注释写 800 ms（vsBaseVisionAlign.h:40 与 1213）。
- 固定目标验证 / 尺寸验证期间主循环 `continue` 不 Sleep，空转占满一个核（1165–1169）。
- FDRS 的 `nFunction` 不是 1/2/3 时照样回报成功（70–211）。
- FCLB 入口用 `nCalibPos / GetPosNum()` 求相机索引（7737），按语义应是取模；非扩展时恒为位置 0 的相机，若标定位置不在相机 0 上，切触发模式会切错相机。
- FAAC 对象虚拟模式取到未知值时 `return FALSE` 但没有回报 PLC，PLC 会一直等（6147–6150）。
- FAAC 在 M=0 时不复检直接报成功（6801）。
- FAAC 第 0 轮及中间轮的「记录对位精度」分支只格式化字符串、没写文件（6732–6748），与一次对位分支不一致。
- FAAC 跨 PC 模式 1 位置越界时只回失败、不设错误文本（6010–6015）。
- `cpPreAbsolutePos` 计算并保存但实参被注释，没有被使用（6672–6681、6795）。
- FTOC 结束不复位 `m_bObjectSearchTest`（3104–3106），日志串少了 `]:`；FCNT 结束不复位 `m_bAutoAlign`（3047–3050）。
- FOBC 的「随指令轴位」判断写在协议分支外（2955–2961），无协议在 `m_nPType` 不足 5 但选项打开时也会把默认 P3–P5 当成轴位。
- FGLU、FQRC、FSPC 没有「-指令…执行结束」日志；FGLU 会改写协议对象里的 P2/P3 原值（4532、4545）。
- 枚举 `eCmdChangePlatformIndex` 的注释写 FPCI、日志写 FCPI。
- FAAC 指令注释称 P1 为「0：不参照补偿 1：参照内部补偿」，代码实际作补偿号 P1-1（3571 对 3586）。
- FCHB 检测：结果失败时仍执行 `result.m_vdAuxiliaryPosX.at(0/1)`（593–594），搜索失败若辅助点为空会抛 `out_of_range`；`SearchResult` 变量赋值后未使用；圆检测分支的 `vbBendCircleSearchTool` 永远为空，`BendingCircleProcessInfo` 是死代码。
- 多位置标定在四轴回原点失败时直接返回，未释放三组临时 `CMarkImagePos`，会泄漏（7283–7290）；四轴回原点时 `pPre` 首次为 NULL。
- `OnlineSingleCameraCalibrateFCLB` 在 Debug 构建跳过相机采集检查（8016）。
- 同时标定的两个分支（拾取固定相机与否）代码完全相同，属于复制粘贴冗余（7830–7874）。
