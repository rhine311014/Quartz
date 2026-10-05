# comm-CommProtocolXYDFast-01 PLC 通信协议（指令解析、寄存器读写、应答）第 1/6 段（1–10070 行）

> 源文件：`VisionASM10/CommProtocolXYDFast.cpp`（UTF-8 BOM，全文 51157 行，本分片读 1–10070，全部读完）。
> 行号均指该文件；引用其他文件时写全名。`AnalyzeSysWorkCmdReceived` 起于 8100、止于 10549，本分片只覆盖到 10070（FGTW 分支中段），余下由下一分片负责。
> 记号：⟨STX⟩=0x02，⟨ETX⟩=0x03，␣=分隔符（缺省一个空格）。`Xe/Ye/De/Ue` = `m_CommProtocolParam.m_nCommXUnitExp/YUnitExp/DUnitExp/UnitExp`。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `#include` 13 个 CommProReg* 头 | 5–37 | 各 PLC 协议实现类（Modbus/三菱/松下/横河/基恩士/富士）；RTU、欧姆龙、台达、安川被注释 |
| `THIS_FILE` / `new DEBUG_NEW` | 39–43 | MFC 调试宏 |
| `g_strCommCmdString[63][2]`（整段注释） | 45–132 | 旧 F→V 指令名替换表，已停用（死代码） |
| `CCommProtocolXYDFast::CCommProtocolXYDFast` | 141–147 | 头=STX、尾=ETX、分隔=空格，清空翻译队列 |
| `CCommProtocolXYDFast::~CCommProtocolXYDFast` | 149–152 | 空析构 |
| `CCommProtocolXYDFast::SetProtocolType` | 155–534 | 按协议类型设帧头尾并给全部 `m_XXXXParam.m_strCmd` 赋指令名 |
| `CCommProtocolXYDFast::IsPlcProtocolType` | 537–545 | `m_eProtocolType > eProRegBase(10)` 即寄存器类协议 |
| `CCommProtocolXYDFast::AnalyzeCommand` | 549–576 | 只取指令名并校验头尾 |
| `CCommProtocolXYDFast::AnalyzeCommandParam` | 579–727 | 字符串指令的清洗与分词（核心解析器） |
| `CCommProtocolXYDFast::PackReAlignResultInfoFACO` | 729–1051 | FACO 应答：结果码 + 偏移量（按平台运动学换算成各轴增量） |
| `CCommProtocolXYDFast::PackReAlignResultInfoFACOOver` | 1053–1410 | FACO 应答（带“超精度”结果码 nRePlcSymbol） |
| `CCommProtocolXYDFast::PackReAlignResultInfoFAAL` | 1412–1567 | FAAL 应答：结果码 [+ 偏移] [+ 目标补偿] |
| `CCommProtocolXYDFast::PackReAlignResultInfoFVAL` | 1569–1704 | FVAL 应答（与 FAAL 同构） |
| `CCommProtocolXYDFast::PackReAlignResultInfoFAAC` | 1707–1863 | FAAC 应答（成功码=1） |
| `CCommProtocolXYDFast::PackReAlignResultInfoFQRC` | 1865–1895 | FQRC 应答：结果码 |
| `CCommProtocolXYDFast::PackReResetFRST` | 1897–1933 | FRST 应答：无参数 |
| `CCommProtocolXYDFast::PackReCommFCHK` | 1935–1953 | FCHK 握手应答：固定 `CY` |
| `CCommProtocolXYDFast::PackReACFInspectFCHB` | 1956–2028 | FCHB 应答：结果码 |
| `CCommProtocolXYDFast::PackReACFInspectFCHBD` | 2032–2078 | FCHB 应答：结果码 + 成功模板号 + 距离列表 |
| `CCommProtocolXYDFast::PackReACFInspectFCHC` | 2081–2116 | FCHC 应答：结果码 |
| `CCommProtocolXYDFast::PackReFDRP` | 2120–2148 | FDRP 应答 |
| `CCommProtocolXYDFast::PackReFDRS` | 2151–2179 | FDRS 应答 |
| `CCommProtocolXYDFast::PackReClearProductFPEP` | 2181–2208 | FPEP 应答 |
| `CCommProtocolXYDFast::PackReProductCopyFPCP` | 2210–2237 | FPCP 应答 |
| `CCommProtocolXYDFast::PackReProductRenameFPRN` | 2239–2266 | FPRN 应答 |
| `CCommProtocolXYDFast::PackReAlignResultInfoFALG` | 2270–2460 | FALG 应答：结果码 + 绝对轴位（运动学换算） |
| `CCommProtocolXYDFast::PackReMulAlignPosInfoFALP` | 2462–2839 | 多拾取 FALP 应答：分组 × (序号,X,Y,D) |
| `CCommProtocolXYDFast::PackReMulAlignPosInfoFMCO` | 2841–3183 | FMCO 应答：多个补偿偏移 |
| `CCommProtocolXYDFast::PackReAlignResultInfoFALP` | 3186–3379 | 单 FALP 应答：结果码(0/2/-1) + 轴位 |
| `CCommProtocolXYDFast::PackReAlignResultInfoFALP_int` | 3381–3589 | 单 FALP 应答：结果码直接由调用方给 |
| `CCommProtocolXYDFast::PackReAlignResultNumberInfoFALP` | 3591–3780 | 单 FALP 应答：结果码 1/-1 |
| `CCommProtocolXYDFast::PackParam(int)` | 3782–3819 | 整数参数格式化（关键） |
| `CCommProtocolXYDFast::PackParam(double)` | 3821–3864 | 浮点参数整数化格式化（关键） |
| `CCommProtocolXYDFast::PackGetPlatformAbsPos` | 3869–3886 | 发 `MNPS`（取当前轴位） |
| `CCommProtocolXYDFast::PackGetPlatformAbsPosBackup` | 3888–3903 | 发 `MPSB`（取备用轴位） |
| `CCommProtocolXYDFast::AnalyzeAswGetGetPlatformAbsPosBackup` | 3906–3956 | 解析 MPSB 应答 |
| `CCommProtocolXYDFast::AnalyzeAswGetGetPlatformAbsPos` | 3960–4011 | 解析 MNPS 应答 |
| `CCommProtocolXYDFast::PackDrivePlatformMoveToAbsPos`（`#if 1` 现行） | 4014–4064 | 发 `MMVA`（视觉下发目标轴位） |
| `CCommProtocolXYDFast::PackDrivePlatformMoveToAbsPos`（`#else` 死代码） | 4067–4408 | 旧版 MMVA 打包，未编译 |
| `CCommProtocolXYDFast::AnalyzeAswDrivePlatformMoveToAbsPos` | 4414–4449 | 解析 MMVA 应答（名字对即成功） |
| `CCommProtocolXYDFast::PackPlcGetCamPlatformAbsInfoAll` | 4452–4491 | 寄存器读：全部相机轴 |
| `CCommProtocolXYDFast::AnalyzeAswPlcGetCamPlatformAbsPosAll` | 4494–4547 | 解析寄存器读到的相机轴 |
| `CCommProtocolXYDFast::PackGetPlatformAbsPosBackupAll` | 4550–4565 | 字符串：发 MPSB 取全部相机轴 |
| `CCommProtocolXYDFast::AnalyzeAswGetCamPlatformAbsPosAll` | 4568–4606 | 解析字符串 MPSB 相机轴 |
| `CCommProtocolXYDFast::PackReCalTargetFixOffsetFAFO`（完整版） | 4608–4715 | FAFO 应答：坐标 + 轴位 + 板坐标 |
| `CCommProtocolXYDFast::PackReCalTargetFixOffsetFAFO`（简版） | 4716–4743 | FAFO 应答：结果码 |
| `CCommProtocolXYDFast::PackReCalibrateFCLB` | 4746–4794 | FCLB 应答 |
| `CCommProtocolXYDFast::PackReCalibrateFCBP` | 4796–4844 | FCBP 应答 |
| `CCommProtocolXYDFast::PackReCalibrateFCBS` | 4847–4876 | FCBS 应答 |
| `CCommProtocolXYDFast::PackReTargetSearchFTGC` | 4879–4971 | FTGC 应答（不回候补号） |
| `CCommProtocolXYDFast::PackReTargetSearchFTGT` | 4973–5038 | FTGT 应答 |
| `CCommProtocolXYDFast::PackReObjectSearchFOBJ` | 5041–5129 | FOBJ 应答 |
| `CCommProtocolXYDFast::PackReObjectSearchFCNT` | 5132–5160 | FCNT 应答 |
| `CCommProtocolXYDFast::PackReTargetSearchFCNO` | 5163–5191 | FCNO 应答 |
| `CCommProtocolXYDFast::PackReObjectSearchFOBC` | 5193–5292 | FOBC 应答（不回候补号） |
| `CCommProtocolXYDFast::PackReObjectSearchFTOC` | 5294–5321 | FTOC 应答：成功码可配 |
| `CCommProtocolXYDFast::PackReSetPositionVirtualFVPC` | 5324–5350 | FVPC 应答 |
| `CCommProtocolXYDFast::PackReCopyCalibrateInfoFCCI` | 5352–5378 | FCCI 应答 |
| `CCommProtocolXYDFast::PackReSetProductIndexFSPC` | 5390–5416 | FSPC 应答 |
| `CCommProtocolXYDFast::PackReSaveProductIndexFSSV` | 5426–5452 | FSSV 应答 |
| `CCommProtocolXYDFast::PackReGetProductIndexFGSP` | 5462–5494 | FGSP 应答：结果码 + 产品号 + 辅助号 |
| `CCommProtocolXYDFast::PackReSetProductVirtualAlnFVAS` | 5498–5524 | FVAS 应答 |
| `CCommProtocolXYDFast::PackReGetTargetImagePosFTGG` | 5526–5559 | FTGG 应答：像素 X Y |
| `CCommProtocolXYDFast::PackReGetImagePosFGTC` | 5562–5597 | FGTC 应答：X Y D |
| `CCommProtocolXYDFast::PackReGetImagePosFGAP` | 5602–5637 | FGAP 应答：X Y D |
| `CCommProtocolXYDFast::PackReAlignResultInfoFXYA` | 5639–5705 | FXYA 应答 |
| `CCommProtocolXYDFast::PackReGetObjectImagePosFOBG` | 5707–5740 | FOBG 应答：像素 X Y |
| `CCommProtocolXYDFast::PackReGetSearchWorldPosFWLD` | 5742–5775 | FWLD 应答：平台坐标 X Y |
| `CCommProtocolXYDFast::PackReGetSearchWorldRadiusFWDR` | 5788–5819 | FWDR 应答：半径 R |
| `CCommProtocolXYDFast::PackReGetObjectWorldPosFGOW` | 5833–5867 | FGOW 应答：X Y |
| `CCommProtocolXYDFast::PackReGetTargetImagePosFGTP` | 5868–6008 | FGTP 应答：像素 + 辅助点 + 轴位 |
| `CCommProtocolXYDFast::PackReGetTargetPlatformPosFGTW` | 6010–6131 | FGTW 应答：平台坐标 + 轴位 |
| `CCommProtocolXYDFast::PackReGetAlignPrecisionFGAL` | 6145–6180 | FGAL 应答：精度阈值 X Y D |
| `CCommProtocolXYDFast::PackReSetAlignPrecisionFALL` | 6192–6219 | FALL 应答 |
| `CCommProtocolXYDFast::PackReGetAlignTimeFGAC` | 6228–6258 | FGAC 应答：最大对位次数 |
| `CCommProtocolXYDFast::PackReSetAlignTimeFALC` | 6267–6294 | FALC 应答 |
| `CCommProtocolXYDFast::PackReGetAlignOffsetFGOF` | 6296–6331 | FGOF 应答：补偿 X Y D |
| `CCommProtocolXYDFast::PackReSetAlignOffsetFOFS` | 6342–6369 | FOFS 应答 |
| `CCommProtocolXYDFast::PackReGetAlignOffsetFGPO` | 6371–6396 | FGPO 应答：最终精度 X Y D |
| `CCommProtocolXYDFast::PackReProductExposureFSPE` | 6398–6424 | FSPE 应答 |
| `CCommProtocolXYDFast::PackReAlignResultInfoFWEL` | 6427–6491 | FWEL（焊接）应答 |
| `CCommProtocolXYDFast::PackReAlignResultInfoFSOL` | 6494–6558 | FSOL（焊接）应答 |
| `CCommProtocolXYDFast::PackReProductGlueFGLU` | 6560–6742 | FGLU（点胶）应答：路径点串 |
| `CCommProtocolXYDFast::PackReProductGlueFGTH` | 6745–6773 | FGTH（点胶示教）应答 |
| `CCommProtocolXYDFast::PackReProductInspectFINS` | 6776–6803 | FINS 应答 |
| `CCommProtocolXYDFast::PackRePCBPrecisionFCPI` | 6805–6833 | FCPI 应答 |
| `CCommProtocolXYDFast::ConvertToPlatformXYDAxisPos(vector<CString>)` | 6836–7058 | 字符串轴位 → XYD 轴位（含运动学反解） |
| `CCommProtocolXYDFast::ConvertToPlatformXYDAxisPos(vector<int>)` | 7060–7281 | 整数轴位 → XYD 轴位 |
| `CCommProtocolXYDFast::ConvertToCamXYAxisPos` | 7283–7300 | 字符串 → 相机 XY 轴 |
| `ReplaceNewCommCmd`（整段注释） | 7302–7320 | 死代码 |
| `CCommProtocolXYDFast::PackPlcParam(int)` | 7322–7334 | 寄存器整数化（截断） |
| `CCommProtocolXYDFast::PackPlcParam(double)` | 7336–7355 | 寄存器整数化（四舍五入，远离零） |
| `CCommProtocolXYDFast::CreateCommProPlc` | 7358–7639 | 协议类型 → CCommProReg* 实例 |
| `SetTranslateResultInfo`（注释） | 7643–7647 | 死代码 |
| `CCommProtocolXYDFast::GetTranslateResultInfo` | 7650–7673 | 取/弹出翻译日志队列首条 |
| `CCommProtocolXYDFast::SetWriteRegTranslateResultInfo(vector<int>&)` | 7678–7798 | 写寄存器翻译日志（整数） |
| `CCommProtocolXYDFast::SetReadRegTranslateResultInfo` | 7801–7816 | 读寄存器翻译日志 |
| `CCommProtocolXYDFast::SetWriteRegTranslateResultInfo(vector<float>&)` | 7818–7839 | 写寄存器翻译日志（浮点） |
| `CCommProtocolXYDFast::SetWriteRegTranslateResultInfo(vector<CString>&)` | 7841–7862 | 写寄存器翻译日志（字符） |
| `CCommProtocolXYDFast::SetAnalyzeAswWriteRegTransInfo` | 7864–7872 | “写寄存器回复,状态:成功” |
| `CCommProtocolXYDFast::SetAnalyzeAswReadRegTransInfo` | 7874–8003 | 读寄存器回复日志（单字模式重组轴位） |
| `CCommProtocolXYDFast::SetAnalyzeAswReadRegTransInfoID` | 8005–8066 | 读寄存器回复日志（不列数据） |
| `CCommProtocolXYDFast::PackPlcReadSysWorkCmd` | 8069–8098 | 寄存器模式：轮询读 PLC 指令区 |
| `CCommProtocolXYDFast::AnalyzeSysWorkCmdReceived` | 8100–10549（本段至 10070） | 字符串模式：PLC 指令分发 + 参数解析 |

## 工作原理

### 1. 帧格式与协议类型（155–545）
- 协议枚举（`CBBInclude/CommProRegDef.h:16-57`）：`eProCmdFast=0`、`eProCmdVS=1`、`eProCmdYamaha=2`、`eProCmdEpson=3`、`eProRegBase=10`，寄存器类：Modbus 串口 ASCII 11 / TCP 13，松下 Mewtocol 21/22，三菱 Q 串口 ASCII 31 / 网口 ASCII 33 / 网口二进制 34 / UDP ASCII 35 / UDP 二进制 36，三菱 FX 串口 41，横河 51，基恩士 61–65，富士 SPH 71，CCLink 81。
- `SetProtocolType`：
  - `eProCmdFast`：头 0x02、尾 0x03、分隔空格（159–163）。
  - `eProCmdYamaha`：头 `"S"`、尾 `"E"`、分隔空格（253–257）。
  - `CreateCommProPlc()` 成功（寄存器类）：仍为 STX/ETX/空格（347–351）——字符串帧只用于“翻译日志”。
  - 其他（VS、Epson、CCLink 等）：STX/ETX/空格（441–445）。
  - 四个分支给所有指令赋同一组 4 字母名（字符串常量在 `CommProtocolProcess.h:41-119`）。**注意宏名与实际值不一致**：`COMM_CMD_STRING_FMPS="MNPS"`、`FMPB="MPSB"`、`FMVA="MMVA"`、`FMVR="MMVR"`，其余 `FXXX` 值即 `"FXXX"`。`m_FBPFParam` 不在此赋值，沿用结构体缺省 `"FBPF"`（`CommProtocolXYDFast.h:80`）。
- `IsPlcProtocolType`：`m_eProtocolType > 10`（539）。CCLink(81) 判为 PLC，但 `CreateCommProPlc` 不支持（default 返回 FALSE），寄存器对象为空。
- **所有应答帧都不带 CR**：每个函数都定义了 `strCR=0x0D` 但从不拼接。

### 2. 字符串指令解析 `AnalyzeCommandParam`（579–727）
输入如 `⟨STX⟩FTGT␣1␣+123␣-45␣+6⟨ETX⟩`，步骤：
1. 长度 < 5 → FALSE（585）。
2. 从右往左剥掉尾部分隔符（591–604），剥后长度 < 5 → FALSE。
3. 首字符必须等于帧头，否则 FALSE；**帧尾不校验**（615–619 被注释）。指令名 = 第 1–4 个字符（609）。
4. 清洗（626–650）：下标 0–4 原样保留；下标 ≥5 的字符，凡不属于 `0-9 + - . e E 分隔符 帧尾` 的，一律替换成分隔符（逗号、CR、LF、字母都会变空格）。支持科学计数法。
5. 分词（661–714）：若最后一字符 == 帧尾，扫描 i∈[5, n−2]；否则扫描 i∈[5, n−1]（越界的“后一字符”视为分隔符）。
   - 起点：前一字符是分隔符且当前不是；终点：后一字符是分隔符（或 i=n−2 且后一字符是帧尾）且当前不是。
   - 起点个数 ≠ 终点个数 → FALSE（716）。因此**指令名后必须先有一个分隔符**：第 5 位若直接是数字，前一字符是字母，不记起点却记终点 → 整条判失败。
6. 输出参数串数组；数值由调用方 `atoi`/`atof` 转换（`"+0000000123"`→123）。
- `AnalyzeCommand`（549–576）：长度 ≥ 6、头尾都校验，只取名字。

### 3. 数值整数化（字符串协议）`PackParam`（3782–3864）
- 整型：e>0 时 v′ = v·10^e（先算 double 再隐式截断为 long）；e≤0 不缩放。
  - `m_nCommDataLenType==1`（定长）：v′≥0 → `"+"` + `%010d` → 共 11 字符（如 `+0000000123`）；v′<0 → `%011d`（`-0000000123`，11 字符含负号）。
  - 其他（缺省 0，实长）：`+123` / `-123`；0 写作 `+0`。
- 浮点：d′ = d·10^e（e>0）；|d′| < DBL_EPSILON 置 0；d′≥0 → `"+"` + `%010.0f`/`%.0f` 的 |d′|；d′<0 → `%011.0f`/`%.0f`。
  - 取整由 CRT `printf("%.0f")` 完成：对二进制值就近取整；恰好 .5 的值，Win10 2004 起的 UCRT 用“四舍六入五成双”，旧 CRT 一律进位——**依赖运行机器**。
  - 负数取整为零会输出 `-0`（实长）或 `-0000000000`（定长），例如 d′=−0.3。
- 缺省值（`CommProtocolProcess.h:17-28`、`vsVisionAlignDef.h:1584-1594`）：Xe=4、Ye=4、De=5、Ue=0、DataLenType=0、超时 30、重发 3。即 X/Y 单位 1/10000 mm，θ 单位 1/100000 度；结果码、计数、序号按 Ue（缺省 0，不缩放）。
- 解析方向（3945–3947、6860–7049）：值 = `atof(token) / 10^e`，**不取整**，e≤0 时也照除（与打包不对称）。

### 4. 寄存器整数化 `PackPlcParam`（7322–7355）
- 整型：e>0 时 `(int)(n·10^e)`（截断）。
- 浮点：d′=d·10^e（e>0）；d′≥0 → `(int)(d′+0.5)`，否则 `(int)(d′−0.5)`，即**四舍五入、远离零**，与字符串路径的 printf 取整不同。超出 int 范围是未定义行为（MSVC 通常给 0x80000000）。

### 5. 轴序与平台运动学
- `m_eCmdParamOrderType`：`eCPOrderXYD=0`（缺省，`vsVisionAlignDef.h:2040`）/ `eCPOrderYXD=1`。YXD 时，应答里第 1 个坐标位放 Y（用 Ye），第 2 个放 X（用 Xe），D 不动；解析收到的轴位时 token0=Y、token1=X（6860–6862）。
- `m_pMidPlatformInfo==NULL` 时一律按 XYD 处理；否则按 `m_eMidPlatformType` 切换：
  - XY1Y2：`ConvertXYDPltfmPosToXY1Y2PltfmPos(X,Y,D → Y1,Y2,X1)`，字段顺序 X1,Y1,Y2（单位 Xe,Ye,Ye）；**不受 YXD 影响**。
  - X1X2Y：字段 X1,X2,Y1（Xe,Xe,Ye）。
  - X1X2Y1Y2：4 个字段 X1,X2,Y1,Y2；非“相对模式”时 Y2 不取换算值，而用 `Y2 = −2·ΔY − ΔY1`（Y2 方向为 `eDirectPositive`）或 `2·ΔY − ΔY1`（939–944）。
  - 上述运动学分支要求 `m_SystemOptionCofing.m_pTempPlatformInfo != NULL`，否则打包返回 FALSE（814、851）。
- 解析收到的 3 个轴值（`ConvertToPlatformXYDAxisPos`，6836–7281）：参数个数必须为 3；XY1Y2 按 (X1,Y1,Y2) 反解；X1X2Y 按 (X1,X2,Y1)；X1X2Y1Y2 只收 3 个值，Y2 固定 0（7010）。目标轴位对象类型不是 XYD 时返回 `eAswUnkown`(=5)，不是 TRUE。

### 6. 应答帧一览（字符串协议，本段实现）
记 R=结果码（成功 0 / 失败 −1，用 Ue 打包），坐标 X/Y/D 依次用 Xe/Ye/De。

| 指令 | 帧内容（⟨STX⟩名 … ⟨ETX⟩） | 要点（行号） |
|---|---|---|
| FACO | R X Y D（X1X2Y1Y2 时 5 个字段） | R：`nSendResult>2` 时强制为 3（752–755），失败也会被盖成 3；运动学平台发 **增量**：`Conv(cur) − Conv(cur−offset)`，cur 为调用方给的当前轴位（824–847） |
| FACO（Over 版） | 同上；`bPrecision` 时 R = nRePlcSymbol（缺省 2） | 1075–1078；X1X2Y 计算的 4 轴串没有发出（1393–1406 注释） |
| FAAL / FVAL | 见下方 FAAL 小节 | 1412–1704 |
| FAAC | 同 FAAL，但成功 R=**1** | 1722 |
| FXYA / FWEL / FSOL | bench：R X Y D；否则只发 R | 5662–5697、6451–6486 |
| FALG | R + 绝对轴位（运动学换算，无增量） | 只接受 XYD 类型轴位对象（2277） |
| FALP（单） | R + 轴位；R：bResult==1→0，==2→2，否则 −1 | 3208–3219 |
| FALP_int | R=调用方给值 | 3403 |
| FALP（NumberInfo） | R：nResultNumber==1→1，否则 −1 | 3614–3621 |
| FALP（多拾取） | R + 每组重复 [N + N×(序号 X Y D)]，序号 i+1 | 见下方 |
| FMCO | R N + N×(序号 X Y D)，序号 = pair.second+1 | 2888、3179 |
| FAFO（完整） | R N + N×(idx X Y D 世界坐标) + N×(idx 轴X 轴Y 轴D) + N×(idx 板X 板Y) | 序号原样不加 1，固定 XYD 顺序（4647–4712） |
| FGTP | R N + N×(idx X Y 辅0X 辅0Y 辅1X 辅1Y) + N×(idx 轴X 轴Y) | 像素也乘 10^Xe（5946–6005） |
| FGTW | R N + N×(idx X Y D) + N×(idx 轴X 轴Y 轴D) | 6086–6128 |
| FGSP | R 产品号 辅助号 | 5484–5491 |
| FTGG / FOBG | R X Y（图像像素×10^Xe/Ye） | 5549–5556 |
| FGTC / FGAP / FGAL / FGOF / FGPO | R X Y D | 5585–5594 等 |
| FWLD / FGOW | R X Y | 5765–5772 |
| FWDR | R R半径（取 platOffset.X） | 5811–5816 |
| FGAC | R n次数 | 6250–6255 |
| FCHBD | R 模板号(失败 −1) + 距离×10^Xe… | 2045–2074 |
| FTOC | R=成功时 nReplySymbol（配置 `m_nFTOCRePlcSymbol`），失败 −1 | 5306–5313 |
| FGLU | 见下方 | 6560–6742 |
| FCHK | 固定 `CY`，不看 bResult | 1943–1949 |
| FRST | 无参数 | 1910 |
| FQRC FCHB FCHC FDRP FDRS FPEP FPCP FPRN FCLB FCBP FCBS FTGC FTGT FOBJ FCNT FCNO FOBC FVPC FCCI FSPC FSSV FVAS FALL FALC FOFS FSPE FGTH FINS FCPI FAFO(简) | 只发 R | FTGC/FOBC 不回候补号（4895、5208） |

**FAAL/FVAL/FAAC 的四种形态**（1438–1542）：`valid = bSendTargetOffset && 目标补偿指针非空`
- bench && !valid：R X Y D（平台偏移）
- bench && valid：R X Y D tX tY（6 个字段；tD 写进 `strParam[6]`——数组只有 6 个元素，越界，且不出现在帧里）
- !bench && valid：R tX tY tD
- 其他：只发 R

**多拾取 FALP**（2462–2839）：nExNum = 外层组数，N = 第 0 组元素数。每组输出 `␣N`，再接每个元素 `␣序号␣a␣b␣D`；XYD 顺序 a=X、b=Y，YXD 顺序 a=Y、b=X。`nPickMutiExMode∈(200,300)` 时每组强制缩放成 `mode%100` 个元素、不足补字符串 `"0"`（不是 `"+0"`），但 N 字段仍写原数。

**FGLU 点胶**（6560–6742）：路径无效 → 只发 R=−1。否则：R［+ oX oY oD（bSendOffset 时）］+ 路径数 M + M×(速度(int) + 点列 X Y …)。每条路径的点顺序：起点偏移点们 → 路径点（不含最后一个）→ 第 1 个终点偏移点 → 路径最后一点 → 其余终点偏移点。点 = 单点 1 个 / 线段 起终 2 个 / 圆弧 起中终 3 个。**帧里没有每条路径的点数**。

### 7. 平台读位 / 移动（视觉主动发起）
- 取当前位：发 `⟨STX⟩MNPS⟨ETX⟩`（3882）；应答要求名字 = MNPS、恰好 4 个参数、R1==0，后 3 个经 `ConvertToPlatformXYDAxisPos`（考虑 YXD 与运动学）→ `eAswSucceed`；否则 `eAswCmdErr`（3975–4010）。轴位对象非 XYD → `eAswUnkown`。
- 取备用位：发 `MPSB`；应答 4 个参数，**不查 R1**，直接 X=p1/10^Xe、Y=p2/10^Ye、D=p3/10^De，**不处理 YXD 与运动学**（3932–3947）。
- 全部相机轴（字符串）：发 `MPSB`；应答 R1 必须为 0，第 i 台相机 X=p[1+2i]、Y=p[2+2i]，**不检查参数个数**（4590–4602）。
- **MMVA（视觉下发目标轴位）**，现行 `#if 1` 版（4014–4064）：
  1. 要求 `m_pCommProRegBase != NULL`，否则 FALSE（4016）。该指针只在寄存器协议中创建（构造缺省 NULL，`CommProtocolProcess.cpp:31`），所以纯字符串协议下 MMVA 打包失败（见“疑点”）。
  2. `PackPlatformAxisData`（16196 行，下一分片）按轴序与运动学换算，有 `vpPrePlatAxisPos` 时取**相对量** cur−pre，再用 `PackPlcParam` 远离零取整得到 3 或 4 个整数。
  3. 每个整数 n_i 除以 10^{e_i}（e 固定按 [Xe,Ye,De,Ye] 取）再用 `PackParam` 乘回去格式化 → 最终字符串就是 n_i 本身（e>0 时往返无损）。
  4. 帧：`⟨STX⟩MMVA␣a1␣a2␣a3[␣a4]⟨ETX⟩`，**没有结果码字段**。不设置 `m_strCmdName`。
- MMVA 应答（4414–4449）：可解析且名字 = MMVA 即 `eAswSucceed`；参数内容从 2016-11-28 起不再检查（4430–4431 之后为死代码）。
- 时序（调用方 `vsXYDVisionAlign.cpp:40186-40285`，本分片外）：发出后每 2 ms 轮询一次接收，`COMM_WAIT_TIME=30000 ms`（`vsBaseVisionAlign.h:119`）超时；应答非成功时最多重发 `min(m_nCommReSendTimes, 10)` 次（缺省 3）。PLC 应在**到位后**才回 MMVA，视觉收到即视为到位再拍照。

### 8. 寄存器协议（PLC 链接）
- `CreateCommProPlc`（7358–7639）映射：11→ModbusSerialAscii；13→ModbusSocketTcp；21、22→PanaSerialMewtocol（网口复用串口类）；31→MitsQSerialAscii；33、35→MitsQSocketAscii（UDP 同类）；34、36→MitsQSocketBinary；41→MitsFXSerialAscii；51→YokoSocketAscii；61→KeyenceSerialAscii；62→KeyenceSerialPCLink；63→KeyenceSocketAscii；64→KeyenceSocketBinary；65→KeyenceSocketPCLink；71→FuJiSPHSocket；其余返回 FALSE。每次先 delete 旧对象再 new；最后 `SetCurRegDataTypeIndex(m_nRegDataTypeIndex)`（软元件类型索引，缺省 0）。
- **轮询读 PLC 指令区** `PackPlcReadSysWorkCmd`（8069–8098）：
  - 双字模式（`m_bRegType=TRUE`，缺省）：起址 = `m_nPLCBaseRegAddr + 0`（`RREG_PLC_CMD_TRIGGER="0000"`），读 `GetReadDataNum()` 个双字：带轴位 10，否则 7（45797 行）。布局（`RegisterAddressDef.h:73-85`）：+0 触发、+2 指令、+4..+12 P1–P5、+14/+16/+18 当前 X/Y/D（每项 2 字）。
  - 单字模式：起址 = 基址 + `RREG_PLC_CMD_TRIGGER_WORD("0000")`，读 6 个字（触发、指令、P1–P4）；带轴位时 12 个字，末 6 字为 3 个双字轴位，**低字在前**（`WordToDoubleWord`，45708 行，按 int16 拼接）。
  - 每次打包都往翻译队列压一条 `读寄存器,地址:A-B,字类型:双字|单字,个数:n`，双字时 B=A+2n−1。
- **相机轴读取** `PackPlcGetCamPlatformAbsInfoAll`（4452–4491）：起址 `m_nReadCamAxisAddr`，个数 = 位置数×2（X、Y 各 1 个双字），固定用 3 参 `PackReadRegInfo`（不分单/双字）。解析（4494–4547）：X_i = v[2i]/10^Xe，Y_i = v[2i+1]/10^Ye；单字模式下也以 `bDWORD=TRUE` 解析。
- 翻译日志队列 `m_dstrTranlateResultInfo`（`deque<CString>`，`CommProtocolXYDFast.h:2815`）：`GetTranslateResultInfo(bReceive)`：TRUE 取并弹出首条，FALSE 只看不弹（7650–7673）。写日志格式：`写寄存器,地址:A-B,字类型:双字|单字|浮点|字符,个数:n,数值:v1,v2,…,`（末尾带逗号）。单字 + 带轴位时会把末 6 个字合成 3 个双字写回下标 5..7（写）或 6..8（读）后只列前 n−3 项。

### 9. PLC 指令分发 `AnalyzeSysWorkCmdReceived`（8100 起，本段至 10070）
先 `AnalyzeCommandParam`，失败返回 `eCmdUnknow`；记 `m_strCmdName`。规则：**按参数个数选变体**，轴位总是最后 3 个，经 `ConvertToPlatformXYDAxisPos`（失败 → `eCmdUnknow`）存进 double 字段；整数字段用 `atoi`。N=结构体 `m_nPNum`（`CommProtocolXYDFast.h`）。

| 指令(N) | 接受的参数个数 → 字段 | 返回 |
|---|---|---|
| FBPF(7) | 4：P1–P4；7：P1–P4 + 轴 | eCmdFBPF |
| MPSB(4) | 恰 4（不解析） | eCmdGetPosBackupMPSB |
| FCLB(5) / FCBS(5) | 5：P1 P2 + 轴(P3–P5)；2：P1 P2，轴清 0 | eCmdCalibrateFCLB / FCBS |
| FCPR(4) | 仅 2：P1 P2 | eCmdCalibrateFCPR |
| FCBP(7) | 3：P1–P3；4：P1–P3 + nP4（6/7 参变体已注释） | eCmdCalibrateFCBP |
| FDRP(2) | 1：P1，P2=1；2：P1 P2 | eCmdFDRP |
| FDRS(4) | 3：P1–P3（P4 不清）；4：P1–P4 | eCmdFDRS |
| FGTH(3) | 2 或 3 | eCmdFGTH |
| FCAR(6) | 仅 2 | eCmdCalibrateFCAR |
| FTGT(7) / FOBJ(7) | 1：P1；4：P1+轴；5：P1 nP2+轴；6：+nP3；7：+nP4 | eCmdTargetSearchFTGT / eCmdObjectSearchFOBJ |
| FTGC(8) / FOBC(8) | 2：P1 P2；5：P1 P2+轴；6：+nP3；7：+nP4；8：+nP5 | eCmdTargetSearchFTGC / eCmdObjectSearchFOBC |
| FTGG(1) / FOBG(1) | 恰 1 | …FTGG / …FOBG |
| FGTC(2) / FGAP(2) | 恰 2 | eCmdGetImagePosFGTC / FGAP |
| FCNO(4) / FCNT(4) | 4：P1+轴；1：P1 | …FCNO / …FCNT |
| FTOC(7) | 2：P1 P2；5：P1 P2+轴(P5–P7) | eCmdTarObjSearchFTOC |
| FACO(3) / FALG(3) | 1/2/3：P1 [nP2 [nP3]] | eCmdGetTargetObjectOffsetFACO / eCmdOnceAlignMoveFALG |
| FAAL(6) / FVAL(6) | 1：P1；4：P1+轴；5：P1 nP2+轴；6：P1 nP2 nP3+轴 | eCmdAutoAlignFAAL / FVAL |
| FAAC(7) / FXYA(7) | 2：P1 P2；5：+轴；6：+nP3；7：+nP4 | eCmdAutoAlignFAAC / FXYA |
| FMCO(1) | 恰 1 | eCmdGetTargetObjectOffsetFMCO |
| FALP(5) | 1：P1；2：P1 nP2；4：P1+轴；5：P1 nP2+轴（3 个不接受） | eCmdOnceAlignMovePickFALP |
| FWEL(5) / FSOL(5) | 5：P1 P2+轴；2：P1 P2 | eCmdAutoAlignFWEL / FSOL |
| FGLU | 1/2/3 | eCmdFGLU |
| FRST(0) | 恰 0 | eCmdResetFRST |
| FCHK(1) / FCHB(2) / FCHC(3) / FINS(2) / FQRI(2) / FSPE(3) / FWLD(2) / FWDR(2) | 恰 N | 各自枚举 |
| FQRC | 不查参数 | eCmdSaveQRCode |
| FGOW(5) | 5：P1 P2+轴；2：P1 P2 | eCmdGetObjectWorldPosFGOW |
| FGTW(7) | 2：P1 P2；5：P1 P2+轴…（10070 之后续） | — |

字段语义（头文件注释）：FTGT/FOBJ 的 P1=1–4 Mark 号、5=连续搜索；nP2=检测/多目标序号；nP3=扩展产品号（1..n+1）；nP4=拍照后是否对位。FAAL/FACO/FALG 的 P1=0 不用补偿、1 用内部补偿；nP2=多目标序号或下料补偿；nP3=扩展产品号或目标固定补偿序号。FAAC/FXYA 的 P2=候补搜索起始号。FCLB 的 P1=0 目标/1 对象，P2=Mark 号。FAHL 分支整段被注释（9507–9593），PLC 发 FAHL 会落到 `eCmdUnknow`。

## 接口与调用关系
- 本段调用：`CCommProRegBase::PackReadRegInfo/AnalyzeAswReadReg/SetCurRegDataTypeIndex`（`CBBInclude/CommProRegBase.h:87-106`）；`CPlatformXY1Y2Info/CPlatformX1X2YInfo/CPlatformX1X2Y1Y2Info::Convert*`；本文件后段 `PackPlatformAxisData`（16196）、`GetReadDataNum`（45797）、`WordToDoubleWord`（45708）；`CGluePathTool/CGluePathElement`（FGLU）。
- 被调用：`vsXYDVisionAlign.cpp`（`AnalyzeSysWorkCmdReceived`、`PackPlcReadSysWorkCmd`、MMVA 40186–40285、FACO 44957/45086、FALP 46291/46390、FTOC 25835 等）；`vsXYDVisionAlign_Liande.cpp`、`CommProtocolXYDFast_LianDe.cpp`（联得定制）；`CommProtocolProcess.cpp`、`vsBaseVisionAlign.cpp`（`SetProtocolType`、`IsPlcProtocolType`、`GetTranslateResultInfo`）；多个设置对话框调 `IsPlcProtocolType`。
- 寄存器模式下，本段的字符串 `PackRe*` 在调用方只用来生成“翻译日志”文本（如 `vsXYDVisionAlign.cpp:44957` 的 `PackSendTranslateInfo`），真正写寄存器的数据由其他分片的 `PackPlc*` 生成。

## 复刻要点
1. 帧：`头 + 4 字母名 + (␣参数)* + 尾`，无 CR；Fast/寄存器/其他用 0x02/0x03，Yamaha 用 `S`/`E`。名字映射注意 `MNPS/MPSB/MMVA/MMVR`。
2. 解析器必须复刻：不校验尾、第 5 位起非法字符变空格、名字后必须有分隔符、起止不配对整条失败、允许 `+`/前导零/科学计数法。
3. 数值：字符串应答 = `printf("%.0f")` 取整（定长时 `+%010` / `%011`，11 字符）；寄存器 = 远离零四舍五入；MMVA 先远离零取整再格式化。负数取整为 0 会出 `-0`。e≤0 时打包不缩放。
4. 结果码：成功 0（FAAC=1，FALP 可 2，FACO 可 3 或超精度符号，FTOC 可配），失败 −1；FCHK 回 `CY`；FRST 无参数；MMVA 不带结果码。
5. YXD 只对 XYD 类平台交换前两个坐标；运动学平台的字段顺序固定，且 FACO 发各轴**增量**、FALG/FALP 发**绝对**轴值；X1X2Y1Y2 的 Y2 用 ±2ΔY−ΔY1 公式。
6. 多组/多点帧的结构（FALP 多拾取每组重复 N；FAFO 三段；FGTP 两段；FGLU 无每路径点数）必须逐字一致，包括 FAAL bench+补偿时只发 tX tY。
7. PLC 指令按参数个数选变体，轴位总是最后 3 个；未列出的个数一律未知指令（PLC 侧会收不到应答或收到错误）。
8. 寄存器轮询：双字 7/10 个、单字 6/12 个，起址基址+0；单字拼双字低字在前。
9. MMVA 时序：发 → 2 ms 轮询 → 30 s 超时 → 名字对即到位；重发 ≤ min(配置,10) 次。

## 疑点与缺陷
- FAAL/FVAL/FAAC 的 `strParam[6]` 越界写（1485、1502、1642、1659、1782、1799），目标补偿 D 永远发不出去。
- 多拾取 FALP 的 `ePlatformXD` + XYD 分支把 `strParam[1..4]` 当成序号/X/Y/D（2664–2667），帧里出现计数且丢 D；`nPickMutiExMode` 缩放到小于 N 时 `.at(i)` 抛 out_of_range（2515–2525）；外层 `nRealTempNum` 未初始化且被遮蔽（2470、2517）。
- 现行 MMVA 要求 `m_pCommProRegBase` 非空（4016），纯字符串协议下打包失败 → 调用方报 `eCommPackSendDataErr`（20260201 重构引入的回归，或前提是先切过 PLC 协议）。
- MMVA 应答不再检查参数（4430），重发逻辑只在名字不对时生效。
- `ConvertToPlatformXYDAxisPos` 在 BOOL 函数里 `return eAswUnkown`（6845、7069），值为 5，`!` 判断时被当成功。
- MPSB 应答不查 R1、不处理 YXD/运动学（3945），与 MNPS 不一致；字符串相机轴解析不查参数个数（4590–4602）。
- `CommProtocolProcess.h:24` 注释“0 固定、1 实际”与代码（3791：1=定长）相反；`vsVisionAlignDef.h:1593` 的注释才对。
- FACO：`nSendResult>2` 会把失败的 −1 盖成 3（752）；Over 版 X1X2Y 的 4 轴串算了不发（1393）；X1X2Y1Y2 的 Y2 用 ±2ΔY−ΔY1 公式而非换算值（939），属魔数逻辑。
- FGLU：`vPathData` 为空时 `size()-1` 无符号下溢（6670）；未判 `vpAlnGluePath` 空指针（6576）；帧不带每路径点数，PLC 无法自解析。
- FDRS 3 参变体不清 P4，沿用上一条指令的值（8365–8371）。
- `SetWriteRegTranslateResultInfo(vector<int>&)` 单字 + 带轴位时**原地改写调用方的写数据**（7715–7717，引用传参），若调用方先记日志后发送会发错。
- `SetAnalyzeAswReadRegTransInfoID` 单字分支 `Format("…个数:%d")` 缺实参（8020），未定义行为。
- `CreateCommProPlc` 的 `eProRegFujiSPH` 注释写成“基恩士”（7558）；CCLink 被判为 PLC 却无实现。
- `PackReAlignResultInfoFALP` 参数是 BOOL 却比较 `==2`（3212）；FTGC/FOBC 不回候补号（Summer0922 改动）；FCHK 无论成败都回 `CY`。
- 打包对 e≤0 不缩放，解析却照除 10^e，负幂次时往返不一致（3786 vs 3945）。
- `#else` 旧版 MMVA（4067–4408）与大量注释块（FAHL/FABO/FAAO/FBIS、距离检测打包）为死代码。
