# BetterVision 精读覆盖率核查

> 生成脚本：`_tmp/coverage.py`（只读源码）；数据源：manifest `bv_manifest2.json` + 本目录 76 份笔记的「## 覆盖清单」节（含 comm-03 的「附：完整方法名清单」）。
> 函数口径：注释与字符串先抹掉；预处理 `#if 0` 只取 `#else` 分支、其余条件只取首分支；花括号扫描得到命名空间级定义（`Cls::Func` / 自由函数）+ 类内带函数体的内联成员 + `BEGIN_MESSAGE_MAP` 伪条目。花括号在全部文件都配平。
> 命中证据：**Q** = 覆盖清单出现限定名 `Cls::Func`；**Bctx** = 裸名出现在某行，且该行或所在小节上下文含类名 / 文件名 / 文件缩写；**Bpair** = 「A / 省略前缀的 B」写法（如 `OnBnClickedBtnSystemAdd / BtnSystemDelete`）；**R** = 行号区间（带文件提示 `X.cpp:a-b` / `h:a-b` / 缩写，或本分片单文件、或上下文含类名）覆盖了函数起始行；**Bloose** = 只在本分片笔记里出现裸名（分片源文件 ≤3 或分片内同名唯一）；**Rwide** = 只落在跨度 >300 行的概述区间里；这两种算弱命中。标题行里的区间不算证据。花括号 `X{A,B}` 与 `Name1..8` 先展开。
> 分类：logic = 有逻辑；ctor/dtor = 无分支的构造/析构；ddx = DoDataExchange；empty = 空函数体；trivial = 无分支且 ≤1 条语句；msgmap = 消息映射宏块；「ctor+logic / dtor+logic」= 构造/析构里有分支。样板 = msgmap/ddx/empty/ctor/dtor/trivial。

## 总览

| 指标 | 数值 |
|---|---|
| 参与核查的源文件（.cpp/.h/.hpp） | 768 |
| 其中抽到 ≥1 个函数的文件 | 534 |
| 函数条目总数（含样板与消息映射伪条目） | 12143 |
| 已在覆盖清单出现 | 12080（99.5%） |
| 有逻辑的函数 | 8218，已覆盖 8217（100.0%） |
| 有逻辑但只有弱命中（Bloose / Rwide） | 11 |
| **未覆盖·有逻辑·非死代码（需补读）** | **1** |
| 其中覆盖清单没列、但同分片笔记正文提到过 | 0 |
| 未覆盖·纯样板（已忽略） | 62 |
| 未覆盖·有逻辑但在死代码文件（不纳入补读） | 0 |

命中证据组合分布：BctxBlooseQR=5554，BctxQR=2307，BctxBlooseR=1220，BctxR=1007，BQR=599，BR=553，R=328，BctxBlooseQ=208，Q=143，未覆盖=63，Rwide=34，BctxRwide=21，BRwide=16，BctxQ=15，BpairR=15，BctxBlooseRwide=11，BctxBlooseQRwide=8，Bctx=8，BQ=7，B=7，BctxBloose=7，BpairQR=4，BlooseR=3，BlooseBpairQR=2，Bpair=2，Bloose=1

### 自检与已知局限

- 抽取自检：对全部 .cpp，「行首 `X::Y(` 且不以 `;` 结尾」的朴素正则命中行全部落在花括号扫描抽到的函数里；另以 `) {` / `) const {` 反查函数体开头，没有落在已抽函数之外的。
- 只取首分支的代价：把非字面量条件（`#ifdef X`/`#if EXPR`）改取 `#else` 分支重抽，只有 `Include/vpIntrin.h` 多出 32 个 SIMD 向量类的构造/取值一行函数（另一套指令集实现，全为样板），未计入。`#if 0` 块（如 `CommProtocolXYDFast.cpp` 17321 起的旧版 PackPlcWriteDrivePlatformMove、`vsBaseVisionAlign.cpp` 29144 起的 CheckRemoveFolder）按死代码不计。
- 重载：名字命中即算全部重载命中；单文件分片另用行号区间核对，四个大文件（vsXYDVisionAlign / vsBaseVisionAlign / CommProtocolXYDFast / vsBaseAlignTool）与其余单文件分片里，名字命中但起始行不在本分片笔记任何区间的只有 4 个，全是跨分片边界的函数（在相邻分片笔记里有区间）。
- 只在「作用」列被顺带提到、既不在首列也无区间的有逻辑函数 16 个，全部属于上面「弱命中」或以 `/ Kill…`、`A / 省略前缀的 B` 写法成组列出的条目，人工抽查均为真实覆盖。

## 每文件覆盖率

| 文件 | 分片 | 函数 | 已覆盖 | 覆盖率 | 有逻辑 | 有逻辑已覆盖 | 未覆盖(逻辑/样板) |
|---|---|---|---|---|---|---|---|
| `VisionASM10/vsXYDVisionAlign.cpp` | process-vsXYDVisionAlign-01 … process-vsXYDVisionAlign-08 | 274 | 274 | 100.0% | 266 | 266 | 0 / 0 |
| `VisionASM10/vsBaseVisionAlign.cpp` | process-vsBaseVisionAlign-01 … process-vsBaseVisionAlign-06 | 652 | 652 | 100.0% | 609 | 609 | 0 / 0 |
| `VisionASM10/CommProtocolXYDFast.cpp` | comm-CommProtocolXYDFast-01 … comm-CommProtocolXYDFast-06 | 276 | 276 | 100.0% | 273 | 273 | 0 / 0 |
| `vsAlignTool10/vsBaseAlignTool.cpp` | alignlib-vsBaseAlignTool-01 … alignlib-vsBaseAlignTool-05 | 361 | 361 | 100.0% | 256 | 256 | 0 / 0 |
| `vsAlignTool10/vsAlign10.cpp` | alignlib-01 | 3 | 3 | 100.0% | 1 | 1 | 0 / 0 |
| `vsAlignTool10/vsAlignBase.cpp` | alignlib-01 | 12 | 12 | 100.0% | 12 | 12 | 0 / 0 |
| `vsAlignTool10/vsAlignTool_FVAL.cpp` | alignlib-01 | 15 | 15 | 100.0% | 13 | 13 | 0 / 0 |
| `vsAlignTool10/vsAlignToolDef.cpp` | alignlib-01 | 9 | 9 | 100.0% | 9 | 9 | 0 / 0 |
| `vsAlignTool10/vsAlignToolParam.cpp` | alignlib-01 | 307 | 307 | 100.0% | 128 | 128 | 0 / 0 |
| `vsAlignTool10/vsUVW.cpp` | alignlib-01 | 6 | 6 | 100.0% | 6 | 6 | 0 / 0 |
| `vsAlignTool10/vsUVW - 副本.cpp` (死代码) | alignlib-02 | 6 | 6 | 100.0% | 6 | 6 | 0 / 0 |
| `vsAlignTool10/vsXYDAlignTool.cpp` | alignlib-03 | 38 | 38 | 100.0% | 34 | 34 | 0 / 0 |
| `VisionASM10/VisionAlignErrCode.h` | process-01 | 4 | 4 | 100.0% | 2 | 2 | 0 / 0 |
| `VisionASM10/vsBaseOnlineOffset.cpp` | process-01 | 19 | 19 | 100.0% | 19 | 19 | 0 / 0 |
| `VisionASM10/vsBaseVisionAlign.h` | process-01 | 45 | 45 | 100.0% | 10 | 10 | 0 / 0 |
| `VisionASM10/vsVisionAlignDef.h` | process-01 | 55 | 55 | 100.0% | 23 | 23 | 0 / 0 |
| `VisionASM10/vsVisionAlignDef.cpp` | process-02 | 210 | 210 | 100.0% | 164 | 164 | 0 / 0 |
| `VisionASM10/vsXYDVisionAlign.h` | process-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/vsXYDVisionAlign_Ex.cpp` | process-03 | 16 | 16 | 100.0% | 16 | 16 | 0 / 0 |
| `VisionASM10/vsXYDVisionAlign_Liande.cpp` | process-04 … process-05 | 49 | 49 | 100.0% | 48 | 48 | 0 / 0 |
| `VisionASM10/vsXYDVisionAlignCheck.cpp` | process-06 | 7 | 7 | 100.0% | 7 | 7 | 0 / 0 |
| `VisionASM10/CmdRemarkRes.cpp` | comm-01 | 3 | 3 | 100.0% | 1 | 1 | 0 / 0 |
| `CBBInclude/CommProRegBase.h` | comm-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/CommProtocolProcess.h` | comm-01 | 5 | 5 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionASM10/CommProtocolProcess.cpp` | comm-01 | 38 | 38 | 100.0% | 9 | 9 | 0 / 0 |
| `VisionASM10/CommProtocolXYDFast.h` | comm-01 | 75 | 75 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/CommProtocolXYDFast_LianDe.cpp` | comm-02 | 45 | 45 | 100.0% | 44 | 44 | 0 / 0 |
| `CBBInclude/vsAlignToolDef.h` | comm-02 | 196 | 196 | 100.0% | 32 | 32 | 0 / 0 |
| `CBBInclude/vsAlignToolParam.h` | comm-03 | 32 | 32 | 100.0% | 20 | 20 | 0 / 0 |
| `CBBInclude/vsBaseAlignTool.h` | comm-03 | 12 | 12 | 100.0% | 3 | 3 | 0 / 0 |
| `CBBInclude/vsCCLinkComm.h` | comm-03 | 4 | 4 | 100.0% | 1 | 1 | 0 / 0 |
| `CBBInclude/vsComm.h` | comm-03 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `CBBInclude/vsCommProADS.h` | comm-03 | 4 | 4 | 100.0% | 2 | 2 | 0 / 0 |
| `CBBInclude/vsGrab.h` | comm-03 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `CBBInclude/vsGrabDef.h` | comm-03 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `CBBInclude/vsSerialComm.h` | comm-03 | 5 | 5 | 100.0% | 2 | 2 | 0 / 0 |
| `CBBInclude/vsSocketComm.h` | comm-03 | 5 | 5 | 100.0% | 3 | 3 | 0 / 0 |
| `CBBInclude/vsTimer.h` | comm-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `CBBInclude/vsUVW.h` | comm-03 | 36 | 36 | 100.0% | 12 | 12 | 0 / 0 |
| `VisionASM10/BaseRoughBlobInspectTool.h` | search-01 | 10 | 10 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/BaseRoughBlobInspectTool.cpp` | search-01 | 81 | 81 | 100.0% | 73 | 73 | 0 / 0 |
| `VisionASM10/BaseRoughCircleSearchTool.h` | search-01 | 10 | 10 | 100.0% | 4 | 4 | 0 / 0 |
| `VisionASM10/BaseRoughCircleSearchTool.cpp` | search-02 | 86 | 86 | 100.0% | 80 | 80 | 0 / 0 |
| `VisionASM10/BaseRoughCombineSearchTool.h` | search-02 | 14 | 14 | 100.0% | 2 | 2 | 0 / 0 |
| `VisionASM10/BaseRoughCombineSearchTool.cpp` | search-03 | 104 | 104 | 100.0% | 94 | 94 | 0 / 0 |
| `VisionASM10/BaseRoughCornerCircleSearchTool.h` | search-03 | 10 | 10 | 100.0% | 4 | 4 | 0 / 0 |
| `VisionASM10/BaseRoughCornerCircleSearchTool.cpp` | search-04 | 89 | 89 | 100.0% | 83 | 83 | 0 / 0 |
| `VisionASM10/BaseRoughCornerSearchTool.h` | search-04 | 10 | 10 | 100.0% | 5 | 5 | 0 / 0 |
| `VisionASM10/BaseRoughCornerSearchTool.cpp` | search-05 | 97 | 97 | 100.0% | 91 | 91 | 0 / 0 |
| `VisionASM10/BaseRoughDMCodeReadTool.h` | search-05 | 10 | 10 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/BaseRoughDMCodeReadTool.cpp` | search-06 | 82 | 82 | 100.0% | 74 | 74 | 0 / 0 |
| `VisionASM10/BaseRoughGrayInspectTool.h` | search-06 | 10 | 10 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/BaseRoughGrayInspectTool.cpp` | search-06 | 80 | 80 | 100.0% | 72 | 72 | 0 / 0 |
| `VisionASM10/BaseRoughGrayRectSearchTool.h` | search-06 | 10 | 10 | 100.0% | 5 | 5 | 0 / 0 |
| `VisionASM10/BaseRoughGrayRectSearchTool.cpp` | search-07 | 86 | 86 | 100.0% | 79 | 79 | 0 / 0 |
| `VisionASM10/BaseRoughLineSearchTool.h` | search-07 | 10 | 10 | 100.0% | 4 | 4 | 0 / 0 |
| `VisionASM10/BaseRoughLineSearchTool.cpp` | search-08 | 83 | 83 | 100.0% | 77 | 77 | 0 / 0 |
| `VisionASM10/BaseRoughQRCodeReadTool.h` | search-08 | 10 | 10 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/BaseRoughQRCodeReadTool.cpp` | search-08 | 82 | 82 | 100.0% | 74 | 74 | 0 / 0 |
| `VisionASM10/BaseRoughRectSearchTool.h` | search-09 | 10 | 10 | 100.0% | 4 | 4 | 0 / 0 |
| `VisionASM10/BaseRoughRectSearchTool.cpp` | search-10 | 98 | 98 | 100.0% | 91 | 91 | 0 / 0 |
| `VisionASM10/BaseRoughSearchTool.h` | search-10 | 10 | 10 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/BaseRoughSearchTool.cpp` | search-11 | 74 | 74 | 100.0% | 66 | 66 | 0 / 0 |
| `VisionASM10/BaseRoughSecondSearchTool.h` | search-11 | 10 | 10 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/BaseRoughSecondSearchTool.cpp` | search-11 | 74 | 74 | 100.0% | 66 | 66 | 0 / 0 |
| `VisionASM10/BaseRoughSpeciPickSearchTool.h` | search-11 | 10 | 10 | 100.0% | 4 | 4 | 0 / 0 |
| `VisionASM10/BaseRoughSpeciPickSearchTool.cpp` | search-12 … search-13 | 103 | 103 | 100.0% | 96 | 96 | 0 / 0 |
| `VisionASM10/BaseSearchTool.h` | search-14 | 24 | 24 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/BaseSearchTool.cpp` | search-14 | 12 | 12 | 100.0% | 5 | 5 | 0 / 0 |
| `VisionASM10/DmCodeCalibrate.cpp` | search-14 | 21 | 21 | 100.0% | 15 | 15 | 0 / 0 |
| `VisionASM10/DmCodeCalibrateTool.h` | search-14 | 10 | 10 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DmCodeCalibrateTool.cpp` | search-14 | 50 | 50 | 100.0% | 43 | 43 | 0 / 0 |
| `VisionASM10/PatternSearchTool.h` | search-14 | 10 | 10 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/PatternSearchTool.cpp` | search-14 | 55 | 55 | 100.0% | 49 | 49 | 0 / 0 |
| `VisionASM10/QuickSearchTool.h` | search-14 | 10 | 10 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/QuickSearchTool.cpp` | search-14 | 57 | 57 | 100.0% | 50 | 50 | 0 / 0 |
| `VisionASM10/base64.cpp` | config-01 | 5 | 5 | 100.0% | 5 | 5 | 0 / 0 |
| `VisionASM10/LightController.cpp` | config-01 | 20 | 20 | 100.0% | 19 | 19 | 0 / 0 |
| `VisionASM10/LogFileSave.cpp` | config-01 | 15 | 15 | 100.0% | 9 | 9 | 0 / 0 |
| `VisionASM10/OperationInfoUiThread.cpp` | config-01 | 14 | 14 | 100.0% | 4 | 4 | 0 / 0 |
| `VisionASM10/SysConfigManager.cpp` (死代码) | config-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/SysPlatformInfo.h` | config-01 | 14 | 14 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionASM10/SystemConfigure.h` | config-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/SystemConfigure.cpp` | config-01 | 19 | 19 | 100.0% | 14 | 14 | 0 / 0 |
| `VisionASM10/SystemOptionConfig.h` | config-01 | 12 | 12 | 100.0% | 8 | 8 | 0 / 0 |
| `VisionASM10/SystemOptionConfig.cpp` | config-01 | 14 | 14 | 100.0% | 10 | 10 | 0 / 0 |
| `VisionASM10/SystemStatusInfo.h` | config-01 | 7 | 7 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/SystemStatusInfo.cpp` | config-01 | 29 | 29 | 100.0% | 24 | 24 | 0 / 0 |
| `VisionASM10/vc_mutex.hpp` | config-01 | 6 | 6 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionConfig10/VisionASMConfigTool.cpp` | config-01 | 4 | 4 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionConfig10/VisionASMConfigToolDlg.cpp` | config-01 | 48 | 48 | 100.0% | 39 | 39 | 0 / 0 |
| `VisionConfig10/VisionASMConfigToolDlg-old.cpp` (死代码) | config-02 | 44 | 44 | 100.0% | 35 | 35 | 0 / 0 |
| `VisionASM10/vsAuthorizeXMLTool.cpp` (死代码) | config-02 | 31 | 31 | 100.0% | 25 | 25 | 0 / 0 |
| `VisionASM10/vsEn_Decrypt.cpp` | config-02 | 7 | 7 | 100.0% | 6 | 6 | 0 / 0 |
| `VisionASM10/vsLanguage.h` | config-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/vsLanguage.cpp` | config-02 | 5 | 5 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionASM10/vsRegisterString.cpp` | config-02 | 2 | 2 | 100.0% | 2 | 2 | 0 / 0 |
| `VisionASM10/DlgCalcCamToGlue.h` | ui-calib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalcCamToGlue.cpp` | ui-calib-01 | 31 | 30 | 96.8% | 23 | 23 | 0 / 1 |
| `VisionASM10/DlgCalcuBenchPick.h` | ui-calib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalcuBenchPick.cpp` | ui-calib-01 | 30 | 29 | 96.7% | 24 | 24 | 0 / 1 |
| `VisionASM10/DlgCalcuVirtualObject.h` | ui-calib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalcuVirtualObject.cpp` | ui-calib-01 | 41 | 40 | 97.6% | 27 | 27 | 0 / 1 |
| `VisionASM10/DlgCalcuVirtualObject4.h` | ui-calib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalcuVirtualObject4.cpp` | ui-calib-01 | 27 | 26 | 96.3% | 23 | 23 | 0 / 1 |
| `VisionASM10/DlgCalibAxisDirection.cpp` | ui-calib-01 | 7 | 6 | 85.7% | 2 | 2 | 0 / 1 |
| `VisionASM10/DlgCalibCheckByFixedTargetAligner.h` | ui-calib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalibCheckByFixedTargetAligner.cpp` | ui-calib-01 | 117 | 116 | 99.1% | 39 | 39 | 0 / 1 |
| `VisionASM10/DlgCalibCheckBySize.h` | ui-calib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalibCheckBySize.cpp` | ui-calib-01 | 63 | 62 | 98.4% | 33 | 33 | 0 / 1 |
| `VisionASM10/DlgCalibObjectUseBoard.h` | ui-calib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalibObjectUseBoard.cpp` | ui-calib-01 | 66 | 65 | 98.5% | 55 | 55 | 0 / 1 |
| `VisionASM10/DlgCalibObjectUseCode.cpp` | ui-calib-01 | 26 | 25 | 96.2% | 14 | 14 | 0 / 1 |
| `VisionASM10/DlgCalibrateEvaluate.cpp` | ui-calib-01 | 8 | 7 | 87.5% | 3 | 3 | 0 / 1 |
| `VisionASM10/DlgCalibResult.cpp` | ui-calib-01 | 16 | 15 | 93.8% | 9 | 9 | 0 / 1 |
| `VisionASM10/DlgCalibTargetDmCodeParam.h` | ui-calib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalibTargetDmCodeParam.cpp` | ui-calib-01 | 71 | 70 | 98.6% | 49 | 49 | 0 / 1 |
| `VisionASM10/DlgCalibTargetEx.h` | ui-calib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalibTargetEx.cpp` | ui-calib-02 | 60 | 60 | 100.0% | 58 | 58 | 0 / 0 |
| `VisionASM10/DlgCalibTargetShutterSetting.h` | ui-calib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalibTargetShutterSetting.cpp` | ui-calib-02 | 9 | 9 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionASM10/DlgCalibTargetUseBoard.h` | ui-calib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCalibTargetUseBoard.cpp` | ui-calib-02 | 62 | 62 | 100.0% | 55 | 55 | 0 / 0 |
| `VisionASM10/DlgCalibTargetUseCode.cpp` | ui-calib-02 | 26 | 26 | 100.0% | 14 | 14 | 0 / 0 |
| `VisionASM10/DlgCopyOtherWSCalibInfo.cpp` | ui-calib-02 | 15 | 15 | 100.0% | 8 | 8 | 0 / 0 |
| `VisionASM10/DlgDistorCorrImage.h` | ui-calib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgDistorCorrImage.cpp` | ui-calib-02 | 29 | 29 | 100.0% | 22 | 22 | 0 / 0 |
| `VisionASM10/DlgDmCodeCalibrateTool.cpp` | ui-calib-02 | 25 | 25 | 100.0% | 17 | 17 | 0 / 0 |
| `VisionASM10/DlgDmCodeShutterSetting.h` | ui-calib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgDmCodeShutterSetting.cpp` | ui-calib-02 | 8 | 8 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionASM10/DlgManualSearchCalib.h` | ui-calib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgManualSearchCalib.cpp` | ui-calib-02 | 36 | 36 | 100.0% | 22 | 22 | 0 / 0 |
| `VisionASM10/DlgShowCalibrateInfo.cpp` | ui-calib-02 | 8 | 8 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionASM10/DlgSysKindCalibSetting.h` | ui-calib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysKindCalibSetting.cpp` | ui-calib-03 | 279 | 279 | 100.0% | 251 | 251 | 0 / 0 |
| `VisionASM10/Dlg4V4Offset.cpp` | ui-align-01 | 46 | 46 | 100.0% | 37 | 37 | 0 / 0 |
| `VisionASM10/Dlg5V5Offset.cpp` | ui-align-01 | 70 | 70 | 100.0% | 66 | 66 | 0 / 0 |
| `VisionASM10/DlgAlignCenterSet.cpp` | ui-align-01 | 17 | 17 | 100.0% | 12 | 12 | 0 / 0 |
| `VisionASM10/DlgAlignOffsetByAreaSet.h` | ui-align-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgAlignOffsetByAreaSet.cpp` | ui-align-01 | 44 | 44 | 100.0% | 35 | 35 | 0 / 0 |
| `VisionASM10/DlgCrossSetting.cpp` | ui-align-01 | 39 | 39 | 100.0% | 31 | 31 | 0 / 0 |
| `VisionASM10/DLGEightShapeAlignSetting.h` | ui-align-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DLGEightShapeAlignSetting.cpp` | ui-align-01 | 20 | 20 | 100.0% | 15 | 15 | 0 / 0 |
| `VisionASM10/DlgKindAlignSetting_AlignParam.h` | ui-align-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgKindAlignSetting_AlignParam.cpp` | ui-align-01 | 47 | 47 | 100.0% | 42 | 42 | 0 / 0 |
| `VisionASM10/DlgKindAlignSetting_CheckMode.h` | ui-align-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgKindAlignSetting_CheckMode.cpp` | ui-align-01 | 31 | 31 | 100.0% | 26 | 26 | 0 / 0 |
| `VisionASM10/DlgKindAlignSetting_Offset.h` | ui-align-01 | 1 | 0 | 0.0% | 0 | 0 | 0 / 1 |
| `VisionASM10/DlgKindAlignSetting_Offset.cpp` | ui-align-02 | 84 | 84 | 100.0% | 79 | 79 | 0 / 0 |
| `VisionASM10/DlgOffsetCalculate.h` | ui-align-02 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgOffsetCalculate.cpp` | ui-align-02 | 37 | 37 | 100.0% | 32 | 32 | 0 / 0 |
| `VisionASM10/DlgOnlineOffset.h` | ui-align-02 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgOnlineOffset.cpp` | ui-align-02 | 7 | 7 | 100.0% | 4 | 4 | 0 / 0 |
| `VisionASM10/DlgPatternCenterSet.h` | ui-align-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPatternCenterSet.cpp` | ui-align-02 | 32 | 32 | 100.0% | 29 | 29 | 0 / 0 |
| `VisionASM10/DlgProductOffsetSetting.h` | ui-align-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgProductOffsetSetting.cpp` | ui-align-02 | 14 | 14 | 100.0% | 9 | 9 | 0 / 0 |
| `VisionASM10/DlgSysKind.h` | ui-align-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysKind.cpp` | ui-align-02 | 33 | 33 | 100.0% | 30 | 30 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignCalibTarget.h` | ui-align-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignCalibTarget.cpp` | ui-align-02 | 44 | 44 | 100.0% | 39 | 39 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignInspect.h` | ui-align-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignInspect.cpp` | ui-align-02 | 27 | 27 | 100.0% | 21 | 21 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignObject.h` | ui-align-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignObject.cpp` | ui-align-02 | 44 | 44 | 100.0% | 39 | 39 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignSetting.h` | ui-align-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignSetting.cpp` (死代码) | ui-align-03 | 157 | 157 | 100.0% | 134 | 134 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignSettingEx.h` | ui-align-03 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignSettingEx.cpp` | ui-align-03 | 20 | 20 | 100.0% | 16 | 16 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignTarget.h` | ui-align-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignTarget.cpp` | ui-align-03 | 33 | 33 | 100.0% | 28 | 28 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignView.h` | ui-align-03 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignView.cpp` | ui-align-04 | 77 | 77 | 100.0% | 72 | 72 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignVirtualObject.h` | ui-align-04 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysKindAlignVirtualObject.cpp` | ui-align-04 | 35 | 35 | 100.0% | 30 | 30 | 0 / 0 |
| `VisionASM10/DlgTargetFixOffsetSetting.h` | ui-align-04 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgTargetFixOffsetSetting.cpp` | ui-align-04 | 15 | 15 | 100.0% | 10 | 10 | 0 / 0 |
| `VisionASM10/CDlgWeldInfo.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/CDlgWeldInfo.cpp` | ui-platform-01 | 39 | 39 | 100.0% | 25 | 25 | 0 / 0 |
| `VisionASM10/DLGBendSetting.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DLGBendSetting.cpp` | ui-platform-01 | 50 | 50 | 100.0% | 45 | 45 | 0 / 0 |
| `VisionASM10/DlgGlueOtherParamSet.cpp` | ui-platform-01 | 12 | 12 | 100.0% | 6 | 6 | 0 / 0 |
| `VisionASM10/DlgGluePathPlan.h` | ui-platform-01 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgGluePathPlan.cpp` | ui-platform-01 | 97 | 97 | 100.0% | 84 | 84 | 0 / 0 |
| `VisionASM10/DlgGluePathTypeList.cpp` | ui-platform-01 | 18 | 18 | 100.0% | 12 | 12 | 0 / 0 |
| `VisionASM10/DlgPlatformLayoutMode.h` | ui-platform-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformLayoutMode.cpp` | ui-platform-01 | 20 | 20 | 100.0% | 12 | 12 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Align_Set.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Align_Set.cpp` | ui-platform-01 | 25 | 25 | 100.0% | 19 | 19 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Calibrate.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Calibrate.cpp` | ui-platform-01 | 17 | 17 | 100.0% | 12 | 12 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Comm.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Comm.cpp` | ui-platform-01 | 8 | 8 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Glue.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Glue.cpp` | ui-platform-01 | 17 | 17 | 100.0% | 12 | 12 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_MultiEx.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_MultiEx.cpp` | ui-platform-01 | 8 | 8 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Offset.h` | ui-platform-01 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Offset.cpp` | ui-platform-01 | 25 | 25 | 100.0% | 20 | 20 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Pick.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_Pick.cpp` | ui-platform-01 | 13 | 13 | 100.0% | 8 | 8 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_SnapSet.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformOption_SnapSet.cpp` | ui-platform-01 | 10 | 10 | 100.0% | 5 | 5 | 0 / 0 |
| `VisionASM10/DlgPlatformOptionParamEx.h` | ui-platform-01 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformOptionParamEx.cpp` | ui-platform-01 | 21 | 21 | 100.0% | 12 | 12 | 0 / 0 |
| `VisionASM10/DlgPlatformOptionSearchToolList.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPlatformOptionSearchToolList.cpp` | ui-platform-01 | 21 | 21 | 100.0% | 12 | 12 | 0 / 0 |
| `VisionASM10/DlgPosSelect.h` | ui-platform-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgPosSelect.cpp` | ui-platform-01 | 7 | 7 | 100.0% | 2 | 2 | 0 / 0 |
| `VisionASM10/DlgProductShutter.cpp` | ui-platform-01 | 11 | 11 | 100.0% | 6 | 6 | 0 / 0 |
| `VisionASM10/DlgSysLayoutParamSetting.h` | ui-platform-01 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysLayoutParamSetting.cpp` | ui-platform-01 | 17 | 17 | 100.0% | 8 | 8 | 0 / 0 |
| `VisionASM10/DlgSysPlatformOptionParam.h` | ui-platform-01 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysPlatformOptionParam.cpp` (死代码) | ui-platform-02 | 105 | 105 | 100.0% | 92 | 92 | 0 / 0 |
| `VisionASM10/DlgSysPlatformParam.h` | ui-platform-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysPlatformParam.cpp` | ui-platform-02 | 17 | 17 | 100.0% | 5 | 5 | 0 / 0 |
| `VisionASM10/DlgSysPlatformX1X2Y1Y2Param.cpp` | ui-platform-02 | 35 | 35 | 100.0% | 25 | 25 | 0 / 0 |
| `VisionASM10/DlgSysPlatformX1X2YParam.cpp` | ui-platform-02 | 30 | 30 | 100.0% | 26 | 26 | 0 / 0 |
| `VisionASM10/DlgSysPlatformXY1Y2Param.cpp` | ui-platform-02 | 30 | 30 | 100.0% | 26 | 26 | 0 / 0 |
| `VisionASM10/DlgSysPlatformXYDParam.cpp` | ui-platform-02 | 31 | 31 | 100.0% | 27 | 27 | 0 / 0 |
| `VisionASM10/DlgSysPlatformYDPX1X2Param.cpp` | ui-platform-02 | 18 | 18 | 100.0% | 14 | 14 | 0 / 0 |
| `VisionASM10/DlgSysPlatformYX1X2PDParam.cpp` | ui-platform-02 | 18 | 18 | 100.0% | 14 | 14 | 0 / 0 |
| `VisionASM10/DlgViewPosLayoutMode.h` | ui-platform-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgViewPosLayoutMode.cpp` | ui-platform-02 | 25 | 25 | 100.0% | 16 | 16 | 0 / 0 |
| `VisionASM10/DlgBaseBlobInspectTool.cpp` | ui-search-01 | 30 | 30 | 100.0% | 21 | 21 | 0 / 0 |
| `VisionASM10/DlgBaseCircleInspectTool.cpp` | ui-search-01 | 26 | 26 | 100.0% | 15 | 15 | 0 / 0 |
| `VisionASM10/DlgBaseCircleTool.cpp` | ui-search-01 | 27 | 27 | 100.0% | 18 | 18 | 0 / 0 |
| `VisionASM10/DlgBaseCombineRoughInspectTool.cpp` | ui-search-01 | 22 | 22 | 100.0% | 12 | 12 | 0 / 0 |
| `VisionASM10/DlgBaseCombineRoughSearchTool.cpp` | ui-search-01 | 36 | 36 | 100.0% | 30 | 30 | 0 / 0 |
| `VisionASM10/DlgBaseCornerCircleInspectTool.cpp` | ui-search-01 | 17 | 17 | 100.0% | 6 | 6 | 0 / 0 |
| `VisionASM10/DlgBaseCornerInspectTool.cpp` | ui-search-01 | 19 | 19 | 100.0% | 8 | 8 | 0 / 0 |
| `VisionASM10/DlgBaseCornerTool.cpp` | ui-search-01 | 36 | 36 | 100.0% | 26 | 26 | 0 / 0 |
| `VisionASM10/DlgBaseDMCodeReadTool.cpp` | ui-search-01 | 35 | 35 | 100.0% | 17 | 17 | 0 / 0 |
| `VisionASM10/DlgBaseEmptyTool.cpp` | ui-search-01 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgBaseFixTool.cpp` | ui-search-01 | 16 | 16 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionASM10/DlgBaseGrayAreaTool.cpp` | ui-search-01 | 47 | 47 | 100.0% | 34 | 34 | 0 / 0 |
| `VisionASM10/DlgBaseGrayInspectTool.cpp` | ui-search-01 | 32 | 32 | 100.0% | 24 | 24 | 0 / 0 |
| `VisionASM10/DlgBaseInspectAreaTool.cpp` | ui-search-01 | 24 | 24 | 100.0% | 13 | 13 | 0 / 0 |
| `VisionASM10/DlgBaseLineTool.cpp` | ui-search-01 | 30 | 30 | 100.0% | 20 | 20 | 0 / 0 |
| `VisionASM10/DlgBasePatternTool.cpp` | ui-search-01 | 17 | 17 | 100.0% | 8 | 8 | 0 / 0 |
| `VisionASM10/DlgBaseQRCodeReadTool.cpp` | ui-search-01 | 35 | 35 | 100.0% | 17 | 17 | 0 / 0 |
| `VisionASM10/DlgBaseQuickTool.cpp` | ui-search-01 | 26 | 26 | 100.0% | 17 | 17 | 0 / 0 |
| `VisionASM10/DlgBaseRectInspectTool.cpp` | ui-search-01 | 18 | 18 | 100.0% | 7 | 7 | 0 / 0 |
| `VisionASM10/DlgBaseRectTool.cpp` | ui-search-02 | 30 | 30 | 100.0% | 22 | 22 | 0 / 0 |
| `VisionASM10/DlgBaseRoughBlobInspectTool.cpp` | ui-search-02 | 45 | 45 | 100.0% | 36 | 36 | 0 / 0 |
| `VisionASM10/DlgBaseRoughCircleSearchTool.cpp` | ui-search-02 | 45 | 45 | 100.0% | 35 | 35 | 0 / 0 |
| `VisionASM10/DlgBaseRoughCombineSearchTool.cpp` | ui-search-02 | 47 | 47 | 100.0% | 37 | 37 | 0 / 0 |
| `VisionASM10/DlgBaseRoughCornerCircleSearchTool.cpp` | ui-search-02 | 45 | 45 | 100.0% | 35 | 35 | 0 / 0 |
| `VisionASM10/DlgBaseRoughCornerSearchTool.cpp` | ui-search-02 | 45 | 45 | 100.0% | 35 | 35 | 0 / 0 |
| `VisionASM10/DlgBaseRoughDMCodeReadTool.cpp` | ui-search-02 | 45 | 45 | 100.0% | 36 | 36 | 0 / 0 |
| `VisionASM10/DlgBaseRoughGrayInspectTool.cpp` | ui-search-02 | 45 | 45 | 100.0% | 35 | 35 | 0 / 0 |
| `VisionASM10/DlgBaseRoughGrayRectSearchTool.cpp` | ui-search-02 | 49 | 49 | 100.0% | 34 | 34 | 0 / 0 |
| `VisionASM10/DlgBaseRoughLineSearchTool.cpp` | ui-search-02 | 45 | 45 | 100.0% | 35 | 35 | 0 / 0 |
| `VisionASM10/DlgBaseRoughQRCodeReadTool.cpp` | ui-search-02 | 45 | 45 | 100.0% | 36 | 36 | 0 / 0 |
| `VisionASM10/DlgBaseRoughRectSearchTool.cpp` | ui-search-03 | 45 | 44 | 97.8% | 35 | 35 | 0 / 1 |
| `VisionASM10/DlgBaseRoughSearchTool.cpp` | ui-search-03 | 45 | 44 | 97.8% | 36 | 36 | 0 / 1 |
| `VisionASM10/DlgBaseRoughSpeciPickSearchTool.cpp` | ui-search-03 | 50 | 49 | 98.0% | 41 | 41 | 0 / 1 |
| `VisionASM10/DlgMaskEdit.cpp` | ui-search-03 | 8 | 7 | 87.5% | 4 | 4 | 0 / 1 |
| `VisionASM10/DlgPatternPosPosDistanceTool.cpp` (死代码) | ui-search-03 | 61 | 60 | 98.4% | 41 | 41 | 0 / 1 |
| `VisionASM10/DlgPatternSearchTool.cpp` | ui-search-03 | 29 | 28 | 96.6% | 24 | 24 | 0 / 1 |
| `VisionASM10/DlgQuickSearchTool.cpp` | ui-search-03 | 38 | 37 | 97.4% | 31 | 31 | 0 / 1 |
| `VisionASM10/DlgSearch.h` | ui-search-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSearch.cpp` | ui-search-03 | 43 | 42 | 97.7% | 37 | 37 | 0 / 1 |
| `VisionASM10/DlgSearchFailWarning.cpp` | ui-search-03 | 4 | 3 | 75.0% | 0 | 0 | 0 / 1 |
| `VisionASM10/DlgSearchGrapchSetting.cpp` | ui-search-03 | 14 | 13 | 92.9% | 8 | 8 | 0 / 1 |
| `VisionASM10/DlgSearchToolCopyPos.h` | ui-search-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSearchToolCopyPos.cpp` | ui-search-03 | 20 | 19 | 95.0% | 15 | 15 | 0 / 1 |
| `VisionASM10/DlgSearchToolModelLibrary.h` | ui-search-03 | 13 | 13 | 100.0% | 2 | 2 | 0 / 0 |
| `VisionASM10/DlgSearchToolModelLibrary.cpp` | ui-search-04 | 50 | 50 | 100.0% | 46 | 46 | 0 / 0 |
| `VisionASM10/DlgSysImgRoiImgPreProcess.h` | ui-search-04 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysImgRoiImgPreProcess.cpp` | ui-search-04 | 13 | 13 | 100.0% | 6 | 6 | 0 / 0 |
| `VisionASM10/DlgSysImgRoiParam.h` | ui-search-04 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysImgRoiParam.cpp` | ui-search-04 | 51 | 51 | 100.0% | 45 | 45 | 0 / 0 |
| `VisionASM10/DlgSysImgRoiTriggerSet.h` | ui-search-04 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysImgRoiTriggerSet.cpp` | ui-search-04 | 10 | 10 | 100.0% | 5 | 5 | 0 / 0 |
| `VisionASM10/BCMenu.h` | ui-run-01 | 14 | 14 | 100.0% | 5 | 5 | 0 / 0 |
| `VisionASM10/BCMenu.cpp` | ui-run-01 | 115 | 115 | 100.0% | 101 | 101 | 0 / 0 |
| `VisionASM10/BtnST.h` | ui-run-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/BtnST.cpp` | ui-run-01 | 70 | 69 | 98.6% | 64 | 64 | 0 / 1 |
| `VisionASM10/ComboBoxColor.cpp` | ui-run-01 | 9 | 8 | 88.9% | 5 | 5 | 0 / 1 |
| `VisionASM10/DialogCopyWS.cpp` | ui-run-01 | 8 | 7 | 87.5% | 2 | 2 | 0 / 1 |
| `VisionASM10/DlgAuthorizeSet.h` | ui-run-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgAuthorizeSet.cpp` | ui-run-01 | 16 | 15 | 93.8% | 11 | 11 | 0 / 1 |
| `VisionASM10/DlgCommParamSetting.h` | ui-run-01 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCommParamSetting.cpp` | ui-run-01 | 27 | 26 | 96.3% | 19 | 19 | 0 / 1 |
| `VisionASM10/DlgCommRegAddrSetting.h` | ui-run-01 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCommRegAddrSetting.cpp` | ui-run-01 | 26 | 25 | 96.2% | 19 | 19 | 0 / 1 |
| `VisionASM10/DlgCommTypeSetting.h` | ui-run-01 | 5 | 5 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgCommTypeSetting.cpp` | ui-run-01 | 23 | 22 | 95.7% | 16 | 16 | 0 / 1 |
| `VisionASM10/DlgLightCtrlSetting.cpp` | ui-run-01 | 14 | 13 | 92.9% | 7 | 7 | 0 / 1 |
| `VisionASM10/DlgManualMeasure.h` | ui-run-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgManualMeasure.cpp` | ui-run-01 | 30 | 29 | 96.7% | 25 | 25 | 0 / 1 |
| `VisionASM10/DlgManualTriggerCmd.h` | ui-run-01 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgManualTriggerCmd.cpp` | ui-run-01 | 60 | 59 | 98.3% | 21 | 21 | 0 / 1 |
| `VisionASM10/DlgOperationInfo.cpp` | ui-run-01 | 38 | 37 | 97.4% | 30 | 30 | 0 / 1 |
| `VisionASM10/DlgPatterCornerMulCircleSearchTool.cpp` (死代码) | ui-run-01 | 42 | 41 | 97.6% | 31 | 31 | 0 / 1 |
| `VisionASM10/DlgProductRename.h` | ui-run-01 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgProductRename.cpp` | ui-run-01 | 7 | 6 | 85.7% | 3 | 3 | 0 / 1 |
| `VisionASM10/DlgSetCameraSerial.h` | ui-run-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSetCameraSerial.cpp` | ui-run-01 | 44 | 43 | 97.7% | 39 | 39 | 0 / 1 |
| `VisionASM10/DlgSysBaseCommSetting.h` | ui-run-01 | 8 | 8 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysBaseCommSetting.cpp` | ui-run-01 | 5 | 4 | 80.0% | 1 | 1 | 0 / 1 |
| `VisionASM10/DlgSysCommSetting.h` | ui-run-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysCommSetting.cpp` | ui-run-02 | 11 | 11 | 100.0% | 8 | 8 | 0 / 0 |
| `VisionASM10/DlgSysDataRecord.h` | ui-run-02 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysDataRecord.cpp` | ui-run-02 | 53 | 53 | 100.0% | 46 | 46 | 0 / 0 |
| `VisionASM10/DlgSysEnvironSetting.h` | ui-run-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysEnvironSetting.cpp` | ui-run-02 | 32 | 32 | 100.0% | 19 | 19 | 0 / 0 |
| `VisionASM10/DlgSysOption.cpp` | ui-run-02 | 20 | 20 | 100.0% | 15 | 15 | 0 / 0 |
| `VisionASM10/DlgSysOptionLightSetting.h` | ui-run-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysOptionLightSetting.cpp` | ui-run-02 | 32 | 32 | 100.0% | 26 | 26 | 0 / 0 |
| `VisionASM10/DlgSysOptionSetting.h` | ui-run-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysOptionSetting.cpp` | ui-run-02 | 47 | 47 | 100.0% | 42 | 42 | 0 / 0 |
| `VisionASM10/DlgSysRegister.h` | ui-run-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysRegister.cpp` | ui-run-02 | 11 | 11 | 100.0% | 6 | 6 | 0 / 0 |
| `VisionASM10/DlgSysResStatistics.h` | ui-run-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSysResStatistics.cpp` | ui-run-02 | 29 | 29 | 100.0% | 22 | 22 | 0 / 0 |
| `VisionASM10/DlgSysSerialCommSetting.cpp` | ui-run-02 | 43 | 43 | 100.0% | 34 | 34 | 0 / 0 |
| `VisionASM10/DlgSysSocketCommSetting.cpp` | ui-run-02 | 43 | 43 | 100.0% | 36 | 36 | 0 / 0 |
| `VisionASM10/DlgSysStatusInfo.cpp` | ui-run-02 | 12 | 12 | 100.0% | 5 | 5 | 0 / 0 |
| `VisionASM10/DlgSystemInfo.h` | ui-run-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgSystemInfo.cpp` | ui-run-02 | 14 | 14 | 100.0% | 9 | 9 | 0 / 0 |
| `VisionASM10/DlgSysUserLogin.h` | ui-run-02 | 2 | 0 | 0.0% | 0 | 0 | 0 / 2 |
| `VisionASM10/DlgSysUserLogin.cpp` | ui-run-02 | 11 | 10 | 90.9% | 7 | 7 | 0 / 1 |
| `VisionASM10/DlgSysUserPasswordSetting.h` | ui-run-02 | 2 | 0 | 0.0% | 0 | 0 | 0 / 2 |
| `VisionASM10/DlgSysUserPasswordSetting.cpp` | ui-run-02 | 10 | 9 | 90.0% | 6 | 6 | 0 / 1 |
| `VisionASM10/DlgVisionRun.cpp` | ui-run-03 | 44 | 44 | 100.0% | 34 | 34 | 0 / 0 |
| `VisionASM10/DlgVisionRunAlignInfo.cpp` | ui-run-03 | 47 | 47 | 100.0% | 36 | 36 | 0 / 0 |
| `VisionASM10/DlgVisionRunAlignModifyInfo.cpp` | ui-run-03 | 48 | 48 | 100.0% | 41 | 41 | 0 / 0 |
| `VisionASM10/DlgVisionRunBendInspectInfo.h` | ui-run-03 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgVisionRunBendInspectInfo.cpp` | ui-run-03 | 34 | 34 | 100.0% | 27 | 27 | 0 / 0 |
| `VisionASM10/DlgVisionRunCommInfo.cpp` | ui-run-03 | 21 | 21 | 100.0% | 13 | 13 | 0 / 0 |
| `VisionASM10/DlgVisionRunGlueInfo.cpp` | ui-run-03 | 12 | 12 | 100.0% | 4 | 4 | 0 / 0 |
| `VisionASM10/DlgVisionRunProductInfo.h` | ui-run-03 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgVisionRunProductInfo.cpp` | ui-run-03 | 72 | 72 | 100.0% | 65 | 65 | 0 / 0 |
| `VisionASM10/DlgVisionView2.h` | ui-run-03 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgVisionView2.cpp` | ui-run-03 | 88 | 88 | 100.0% | 75 | 75 | 0 / 0 |
| `VisionASM10/DlgVisionViewShow10Pos.cpp` | ui-run-03 | 5 | 5 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/DlgVisionViewShow1Pos.cpp` | ui-run-03 | 5 | 5 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/DlgVisionViewShow2Pos.cpp` | ui-run-03 | 5 | 5 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/DlgVisionViewShow3Pos.cpp` | ui-run-03 | 5 | 5 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/DlgVisionViewShow4Pos.cpp` | ui-run-03 | 5 | 5 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/DlgVisionViewShow5Pos.cpp` | ui-run-03 | 5 | 5 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/DlgVisionViewShow6Pos.cpp` | ui-run-03 | 5 | 5 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/DlgVisionViewShow8Pos.cpp` | ui-run-04 | 5 | 5 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/DlgVisionViewShowInfo.cpp` | ui-run-04 | 28 | 28 | 100.0% | 15 | 15 | 0 / 0 |
| `VisionASM10/DlgWSCustomName.h` | ui-run-04 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DlgWSCustomName.cpp` | ui-run-04 | 14 | 14 | 100.0% | 9 | 9 | 0 / 0 |
| `VisionASM10/DynDialogEx.h` | ui-run-04 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DynDialogEx.cpp` | ui-run-04 | 29 | 29 | 100.0% | 15 | 15 | 0 / 0 |
| `VisionASM10/DynDialogItemEx.h` | ui-run-04 | 5 | 5 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/DynDialogItemEx.cpp` | ui-run-04 | 13 | 13 | 100.0% | 10 | 10 | 0 / 0 |
| `VisionASM10/HorizontalLayout.cpp` | ui-run-04 | 3 | 3 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/Keyboard.cpp` | ui-run-04 | 7 | 7 | 100.0% | 5 | 5 | 0 / 0 |
| `VisionASM10/Label.cpp` | ui-run-04 | 35 | 35 | 100.0% | 31 | 31 | 0 / 0 |
| `VisionASM10/Layout.h` | ui-run-04 | 11 | 11 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/Layout.cpp` | ui-run-04 | 12 | 12 | 100.0% | 10 | 10 | 0 / 0 |
| `VisionASM10/SHA256.CPP` | ui-run-04 | 2 | 2 | 100.0% | 2 | 2 | 0 / 0 |
| `VisionASM10/Splash.cpp` | ui-run-04 | 13 | 13 | 100.0% | 6 | 6 | 0 / 0 |
| `VisionASM10/SplashScreenEx.cpp` | ui-run-04 | 22 | 22 | 100.0% | 18 | 18 | 0 / 0 |
| `VisionASM10/svGuiCrossVar.h` | ui-run-04 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/svGuiCrossVar.cpp` | ui-run-04 | 22 | 22 | 100.0% | 17 | 17 | 0 / 0 |
| `VisionASM10/ThemeHelperST.h` | ui-run-04 | 8 | 8 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/ThemeHelperST.cpp` | ui-run-04 | 9 | 9 | 100.0% | 8 | 8 | 0 / 0 |
| `VisionASM10/VerticalLayout.cpp` | ui-run-04 | 3 | 3 | 100.0% | 1 | 1 | 0 / 0 |
| `VisionASM10/VisionAlignGui.cpp` | ui-run-04 | 120 | 120 | 100.0% | 99 | 99 | 0 / 0 |
| `VisionASM10/VisionASM.cpp` | ui-run-04 | 5 | 5 | 100.0% | 3 | 3 | 0 / 0 |
| `VisionASM10/VisionASMDLG.h` | ui-run-04 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/VisionASMDLG.cpp` | ui-run-04 | 86 | 86 | 100.0% | 70 | 70 | 0 / 0 |
| `VisionASM10/vsDisplayModule.cpp` | ui-run-04 | 25 | 25 | 100.0% | 9 | 9 | 0 / 0 |
| `VisionASM10/XPStyleButtonST.h` | ui-run-04 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `VisionASM10/XPStyleButtonST.cpp` | ui-run-04 | 5 | 5 | 100.0% | 2 | 2 | 0 / 0 |
| `Include/sv1Xform.h` | svlib-01 | 19 | 19 | 100.0% | 3 | 3 | 0 / 0 |
| `Include/sv2Point.h` | svlib-01 | 13 | 13 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/sv2XformBase.h` | svlib-01 | 3 | 3 | 100.0% | 1 | 1 | 0 / 0 |
| `Include/sv2XformLinear.h` | svlib-01 | 40 | 40 | 100.0% | 9 | 9 | 0 / 0 |
| `Include/sv2XformRigid.h` | svlib-01 | 32 | 32 | 100.0% | 4 | 4 | 0 / 0 |
| `Include/sv3Xform.h` | svlib-01 | 22 | 22 | 100.0% | 3 | 3 | 0 / 0 |
| `Include/svAffineRect.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svAffsampl.h` | svlib-01 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svAngle.h` | svlib-01 | 21 | 21 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svAnnulus.h` | svlib-01 | 14 | 14 | 100.0% | 2 | 2 | 0 / 0 |
| `Include/svAnnulusSection.h` | svlib-01 | 21 | 21 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svBlobSceneDescription.h` | svlib-01 | 7 | 7 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svCalibrate.h` | svlib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svCaliper.h` | svlib-01 | 6 | 6 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svCircle.h` | svlib-01 | 6 | 6 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svCircleArcArrayCircleRoi.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svCircleArcArrayRectRoi.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svCircleArrayCircleRoi.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svCircleArrayRectRoi.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svCircularArc.h` | svlib-01 | 17 | 17 | 100.0% | 1 | 1 | 0 / 0 |
| `Include/svCode1D.h` | svlib-01 | 3 | 3 | 100.0% | 1 | 1 | 0 / 0 |
| `Include/svCodeCalibrate.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svCodeDM.h` | svlib-01 | 3 | 3 | 100.0% | 1 | 1 | 0 / 0 |
| `Include/svCodeQR.h` | svlib-01 | 3 | 3 | 100.0% | 1 | 1 | 0 / 0 |
| `Include/svCodeReader.h` | svlib-01 | 3 | 3 | 100.0% | 1 | 1 | 0 / 0 |
| `Include/svCodeVCR.h` | svlib-01 | 3 | 3 | 100.0% | 1 | 1 | 0 / 0 |
| `Include/svCodeVerifyDef.h` | svlib-01 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svColorSegmenterTool.h` | svlib-01 | 26 | 26 | 100.0% | 7 | 7 | 0 / 0 |
| `Include/svContourAnalysis.h` | svlib-01 | 2 | 1 | 50.0% | 1 | 1 | 0 / 1 |
| `Include/svContourComparison.h` | svlib-01 | 2 | 1 | 50.0% | 1 | 1 | 0 / 1 |
| `Include/svContourTree.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svCrossPoint.h` | svlib-01 | 17 | 17 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svDIB.h` | svlib-01 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svDxfFile.h` | svlib-01 | 12 | 12 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svEdgeInspectTool.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svEdgePairInspectTool.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svEdgeWidthInspectTool.h` | svlib-01 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svEllipse.h` | svlib-01 | 5 | 5 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svEllipseAnnulus.h` | svlib-01 | 13 | 13 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svEllipseAnnulusSection.h` | svlib-01 | 23 | 23 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svEllipseArc.h` | svlib-01 | 18 | 18 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svEntitiesData.h` | svlib-01 | 32 | 32 | 100.0% | 1 | 1 | 0 / 0 |
| `Include/svFeature.h` | svlib-01 | 19 | 3 | 15.8% | 1 | 0 | 1 / 15 |
| `Include/svFindEdgeTool.h` | svlib-01 | 5 | 5 | 100.0% | 3 | 3 | 0 / 0 |
| `Include/svFineSearch.h` | svlib-01 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGenRect.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGenShapeTree.h` | svlib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGeomSearch.h` | svlib-01 | 18 | 18 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiAffineRect.h` | svlib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiAnnulus.h` | svlib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiAnnulusSection.h` | svlib-01 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCalibration3D.h` | svlib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCaliper.h` | svlib-01 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCaliperResult.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCaliperScore.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCircle.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCircleArcArrayCircleRoi.h` | svlib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCircleArcArrayRectRoi.h` | svlib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCircleArrayCircleRoi.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCircleArrayRectRoi.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCircularArc.h` | svlib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiContour.h` | svlib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCoordCross.h` | svlib-02 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiCross.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiDIBBase.h` | svlib-02 | 21 | 21 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiDisplay.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiEditMask.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiEllipse.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiEllipseAnnulus.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiEllipseArc.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiFeaturelet.h` | svlib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiFindCircle.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiFindEllipse.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiFindGenRect.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiFindLine.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiFindMarkedCircle.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiFindObround.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiFindPolylineArc.h` | svlib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiFindPolylineArc3D.h` | svlib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiFrameText.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiGenRect.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiGraphic.h` | svlib-02 | 8 | 8 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiGraphicGroup.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiGrayScaleCurve.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiHistogram.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiLabelPen.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiLine.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiLineRay.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiLineSeg.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiMask.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiMaskAffineRect.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiMaskRect.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiObject.h` | svlib-02 | 8 | 8 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiObround.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiPolyline.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiPolylineArc.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiRect.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiRectArrayCircleRoi.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiRectArrayRectRoi.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiRotRectArrayCircleRoi.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiRotRectArrayRectRoi.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiSeriesRoiAnnulus.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiSeriesRoiAnnulusSection.h` | svlib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiSeriesRoiCircle.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiSeriesRoiMaskCircle.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiSeriesRoiRect.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiSeriesRoiRotRect.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiSplineCurve.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svGuiText.h` | svlib-02 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svHandle.h` | svlib-02 | 40 | 40 | 100.0% | 19 | 19 | 0 / 0 |
| `Include/svHistogram.h` | svlib-02 | 10 | 10 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svImage.h` | svlib-02 | 66 | 66 | 100.0% | 27 | 27 | 0 / 0 |
| `Include/svIntensityBlobTool.h` | svlib-02 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svLabelPen.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svLine.h` | svlib-03 | 7 | 7 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svLineRay.h` | svlib-03 | 6 | 6 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svLineSeg.h` | svlib-03 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svMarkedCircleSearchTool.h` | svlib-03 | 6 | 6 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svMaskAffineRect.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svMaskRect.h` | svlib-03 | 44 | 44 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svMath.h` | svlib-03 | 6 | 6 | 100.0% | 1 | 1 | 0 / 0 |
| `Include/svMatrix.h` | svlib-03 | 64 | 64 | 100.0% | 14 | 14 | 0 / 0 |
| `Include/svObround.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svPair.h` | svlib-03 | 7 | 7 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svPathInspect.h` | svlib-03 | 4 | 4 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svPathInspectTool.h` | svlib-03 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svPathTrack.h` | svlib-03 | 5 | 5 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svPathTrackTool.h` | svlib-03 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svPatternSearchRot.h` | svlib-03 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svPointMatcher.h` | svlib-03 | 5 | 5 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svPolar.h` | svlib-03 | 8 | 8 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svPolyline.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svPolylineArc.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svQuickSearch.h` | svlib-03 | 8 | 8 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svQuickSearch_Compatible.h` | svlib-03 | 8 | 8 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svRange.h` | svlib-03 | 17 | 17 | 100.0% | 3 | 3 | 0 / 0 |
| `Include/svRect.h` | svlib-03 | 24 | 24 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svRectArrayCircleRoi.h` | svlib-03 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svRectArrayRectRoi.h` | svlib-03 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svRegionTree.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svRLEBuffer.h` | svlib-03 | 1 | 1 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svRotRectArrayCircleRoi.h` | svlib-03 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svRotRectArrayRectRoi.h` | svlib-03 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svSeriesRoiAnnulus.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svSeriesRoiAnnulusSection.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svSeriesRoiCircle.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svSeriesRoiMaskCircle.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svSeriesRoiRect.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svSeriesRoiRotRect.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svShapeGroup.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svShapeToMultiImageMatchTool.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svShapeToSingleImageMatchTool.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svShapeTree.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svSplineCurve.h` | svlib-03 | 11 | 11 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svStainTool.h` | svlib-03 | 3 | 3 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svText.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svTimer.h` | svlib-03 | 2 | 2 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/svVector.h` | svlib-03 | 63 | 63 | 100.0% | 10 | 10 | 0 / 0 |
| `Include/vpImage.h` | svlib-03 | 69 | 69 | 100.0% | 23 | 23 | 0 / 0 |
| `Include/vpImageMask.h` | svlib-03 | 7 | 7 | 100.0% | 0 | 0 | 0 / 0 |
| `Include/vpIntrin.h` | svlib-03 | 24 | 24 | 100.0% | 4 | 4 | 0 / 0 |
| `VisionASM10/SystemConfigure-2.cpp` (死代码) | dead-SystemConfigure-2 | 20 | 20 | 100.0% | 14 | 14 | 0 / 0 |

无函数定义（纯声明头 / 宏 / 资源）的文件 234 个，未列出。

## 缺口清单（按文件，连续缺口已合并）

条目格式 `Cls::Func(起-止,分类)`；`[样板]` 可忽略；`[死代码]` 所在文件不参与编译；`(正文提及)` = 覆盖清单没列但同分片笔记正文提到过。「弱命中」列出只靠 Bloose / Rwide 判覆盖的有逻辑函数，供抽查。单个函数的命中依据可用 `python _tmp/cov_why.py <相对路径> <函数名子串>` 查看。

### `VisionASM10/DlgCalcCamToGlue.cpp`

- **63–72**（ui-calib-01）：CDlgCalcCamToGlue::MESSAGE_MAP(63-72,msgmap)[样板]

### `VisionASM10/DlgCalcuBenchPick.cpp`

- **149–165**（ui-calib-01）：CDlgCalcuBenchPick::MESSAGE_MAP(149-165,msgmap)[样板]

### `VisionASM10/DlgCalcuVirtualObject.cpp`

- **167–192**（ui-calib-01）：CDlgCalcuVirtualObject::MESSAGE_MAP(167-192,msgmap)[样板]

### `VisionASM10/DlgCalcuVirtualObject4.cpp`

- **142–156**（ui-calib-01）：CDlgCalcuVirtualObject4::MESSAGE_MAP(142-156,msgmap)[样板]

### `VisionASM10/DlgCalibAxisDirection.cpp`

- **35–36**（ui-calib-01）：CDlgCalibAxisDirection::MESSAGE_MAP(35-36,msgmap)[样板]

### `VisionASM10/DlgCalibCheckByFixedTargetAligner.cpp`

- **52–156**（ui-calib-01）：CDlgCalibCheckByFixedTargetAligner::MESSAGE_MAP(52-156,msgmap)[样板]

### `VisionASM10/DlgCalibCheckBySize.cpp`

- **52–96**（ui-calib-01）：CDlgCalibCheckBySize::MESSAGE_MAP(52-96,msgmap)[样板]

### `VisionASM10/DlgCalibObjectUseBoard.cpp`

- **152–205**（ui-calib-01）：CDlgCalibObjectUseBoard::MESSAGE_MAP(152-205,msgmap)[样板]

### `VisionASM10/DlgCalibObjectUseCode.cpp`

- **78–93**（ui-calib-01）：CDlgCalibObjectUseCode::MESSAGE_MAP(78-93,msgmap)[样板]

### `VisionASM10/DlgCalibrateEvaluate.cpp`

- **32–33**（ui-calib-01）：CDlgCalibrateEvaluate::MESSAGE_MAP(32-33,msgmap)[样板]

### `VisionASM10/DlgCalibResult.cpp`

- **67–74**（ui-calib-01）：CDlgCalibResult::MESSAGE_MAP(67-74,msgmap)[样板]

### `VisionASM10/DlgCalibTargetDmCodeParam.cpp`

- **119–168**（ui-calib-01）：CDlgCalibTargetDmcodeParam::MESSAGE_MAP(119-168,msgmap)[样板]

### `VisionASM10/DlgKindAlignSetting_Offset.h`

- **30–30**（ui-align-01）：CDlgKindAlignSetting_Offset::EnableSysKeyboard(30-30,trivial)[样板](正文提及)

### `VisionASM10/DlgBaseRoughRectSearchTool.cpp`

- **73–98**（ui-search-03）：CDlgBaseRoughRectSearchTool::MESSAGE_MAP(73-98,msgmap)[样板]

### `VisionASM10/DlgBaseRoughSearchTool.cpp`

- **75–100**（ui-search-03）：CDlgBaseRoughSearchTool::MESSAGE_MAP(75-100,msgmap)[样板]

### `VisionASM10/DlgBaseRoughSpeciPickSearchTool.cpp`

- **77–104**（ui-search-03）：CDlgBaseRoughSpeciPickSearchTool::MESSAGE_MAP(77-104,msgmap)[样板]

### `VisionASM10/DlgMaskEdit.cpp`

- **101–104**（ui-search-03）：CDlgMaskEdit::MESSAGE_MAP(101-104,msgmap)[样板]

### `VisionASM10/DlgPatternPosPosDistanceTool.cpp`

- **140–192**（ui-search-03）：CDlgPatternPosPosDistanceTool::MESSAGE_MAP(140-192,msgmap)[样板][死代码]

### `VisionASM10/DlgPatternSearchTool.cpp`

- **75–95**（ui-search-03）：CDlgPatternSearchTool::MESSAGE_MAP(75-95,msgmap)[样板]

### `VisionASM10/DlgQuickSearchTool.cpp`

- **79–107**（ui-search-03）：CDlgQuickSearchTool::MESSAGE_MAP(79-107,msgmap)[样板]

### `VisionASM10/DlgSearch.cpp`

- **737–757**（ui-search-03）：CDlgSearch::MESSAGE_MAP(737-757,msgmap)[样板]

### `VisionASM10/DlgSearchFailWarning.cpp`

- **29–30**（ui-search-03）：CDlgSearchFailWarning::MESSAGE_MAP(29-30,msgmap)[样板]

### `VisionASM10/DlgSearchGrapchSetting.cpp`

- **33–37**（ui-search-03）：CDlgSearchGrapchSetting::MESSAGE_MAP(33-37,msgmap)[样板]

### `VisionASM10/DlgSearchToolCopyPos.cpp`

- **49–64**（ui-search-03）：CDlgSearchToolCopyPos::MESSAGE_MAP(49-64,msgmap)[样板]

### `VisionASM10/BtnST.cpp`

- **136–158**（ui-run-01）：CButtonST::MESSAGE_MAP(136-158,msgmap)[样板]

### `VisionASM10/ComboBoxColor.cpp`

- **22–24**（ui-run-01）：CComboBoxColor::MESSAGE_MAP(22-24,msgmap)[样板]

### `VisionASM10/DialogCopyWS.cpp`

- **56–59**（ui-run-01）：CDialogCopyWS::MESSAGE_MAP(56-59,msgmap)[样板]

### `VisionASM10/DlgAuthorizeSet.cpp`

- **45–50**（ui-run-01）：CDlgAuthorizeSet::MESSAGE_MAP(45-50,msgmap)[样板]

### `VisionASM10/DlgCommParamSetting.cpp`

- **53–68**（ui-run-01）：CDlgCommParamSetting::MESSAGE_MAP(53-68,msgmap)[样板]

### `VisionASM10/DlgCommRegAddrSetting.cpp`

- **85–102**（ui-run-01）：CDlgCommRegAddrSetting::MESSAGE_MAP(85-102,msgmap)[样板]

### `VisionASM10/DlgCommTypeSetting.cpp`

- **50–56**（ui-run-01）：CDlgCommTypeSetting::MESSAGE_MAP(50-56,msgmap)[样板]

### `VisionASM10/DlgLightCtrlSetting.cpp`

- **72–84**（ui-run-01）：CDlgLightCtrlSetting::MESSAGE_MAP(72-84,msgmap)[样板]

### `VisionASM10/DlgManualMeasure.cpp`

- **87–119**（ui-run-01）：CDlgManualMeasure::MESSAGE_MAP(87-119,msgmap)[样板]

### `VisionASM10/DlgManualTriggerCmd.cpp`

- **44–93**（ui-run-01）：CDlgManualTriggerCmd::MESSAGE_MAP(44-93,msgmap)[样板]

### `VisionASM10/DlgOperationInfo.cpp`

- **49–56**（ui-run-01）：CDlgOperationInfo::MESSAGE_MAP(49-56,msgmap)[样板]

### `VisionASM10/DlgPatterCornerMulCircleSearchTool.cpp`

- **146–198**（ui-run-01）：CDlgPatternCornerMulCircleSearchTool::MESSAGE_MAP(146-198,msgmap)[样板][死代码]

### `VisionASM10/DlgProductRename.cpp`

- **54–58**（ui-run-01）：CDlgProductRename::MESSAGE_MAP(54-58,msgmap)[样板]

### `VisionASM10/DlgSetCameraSerial.cpp`

- **654–691**（ui-run-01）：CDlgSetCameraSerial::MESSAGE_MAP(654-691,msgmap)[样板]

### `VisionASM10/DlgSysBaseCommSetting.cpp`

- **66–70**（ui-run-01）：CDlgSysBaseCommSetting::MESSAGE_MAP(66-70,msgmap)[样板]

### `VisionASM10/DlgSysResStatistics.cpp`

- 弱命中：CDlgSysResStatistics::OnEnSetfocusEditCpuUseThre(559-585)；CDlgSysResStatistics::OnEnKillfocusEditCpuUseThre(588-620)；CDlgSysResStatistics::OnEnSetfocusEditMemUseThre(623-649)；CDlgSysResStatistics::OnEnKillfocusEditMemUseThre(652-683)；CDlgSysResStatistics::OnEnSetfocusEditDiskUseThre(686-712)；CDlgSysResStatistics::OnEnKillfocusEditDiskUseThre(715-746)；CDlgSysResStatistics::OnEnSetfocusEditHandleUseThre(749-775)；CDlgSysResStatistics::OnEnKillfocusEditHandleUseThre(778-809)；CDlgSysResStatistics::OnEnSetfocusEditGdiUseThre(812-838)；CDlgSysResStatistics::OnEnKillfocusEditGdiUseThre(841-872)

### `VisionASM10/DlgSysUserLogin.h`

- **70–71**（ui-run-02）：CDlgSysUserLogin::EnableSysKeyboard(70-70,trivial)[样板](正文提及)；CDlgSysUserLogin::SetSysInfoStringsRef(71-71,trivial)[样板](正文提及)

### `VisionASM10/DlgSysUserLogin.cpp`

- **115–125**（ui-run-02）：CDlgSysUserLogin::DoDataExchange(115-125,ddx)[样板](正文提及)

### `VisionASM10/DlgSysUserPasswordSetting.h`

- **64–65**（ui-run-02）：CDlgSysUserPasswordSetting::EnableSysKeyboard(64-64,trivial)[样板](正文提及)；CDlgSysUserPasswordSetting::SetSysInfoStringsRef(65-65,trivial)[样板](正文提及)

### `VisionASM10/DlgSysUserPasswordSetting.cpp`

- **43–53**（ui-run-02）：CDlgSysUserPasswordSetting::DoDataExchange(43-53,ddx)[样板](正文提及)

### `Include/svContourAnalysis.h`

- **26–31**（svlib-01）：tagConcaveDefect::tagConcaveDefect(26-31,ctor)[样板]

### `Include/svContourComparison.h`

- **36–42**（svlib-01）：tagConComparisonDefect::tagConComparisonDefect(36-42,ctor)[样板]

### `Include/svEntitiesData.h`

- 弱命中：tagEntities3DFace::tagEntities3DFace(245-252)

### `Include/svFeature.h`

- **23–122**（svlib-01）：scFeaturelet::scFeaturelet(23-27,ctor)[样板](正文提及)；scFeaturelet::GetPosition(30-30,trivial)[样板]；scFeaturelet::SetPosition(31-31,trivial)[样板]；scFeaturelet::SetPosition(32-32,trivial)[样板]；scFeaturelet::GetAngle(35-35,trivial)[样板](正文提及)；scFeaturelet::SetAngle(36-36,trivial)[样板](正文提及)；scFeaturelet::GetMagnitude(42-42,trivial)[样板]；scFeaturelet::SetMagnitude(43-43,trivial)[样板]；scFeaturelet::GetWeight(46-46,trivial)[样板]；scFeaturelet::SetWeight(47-47,trivial)[样板]；scFeaturelet::IsMod180(50-50,trivial)[样板]；scFeaturelet::SetMod180(51-51,trivial)[样板]；scFeaturelet::GetAngleMod(72-80,logic)；sviFeatureletChainSet::sviFeatureletChainSet(90-90,ctor)[样板]；sviFeatureletChainSet::sviFeatureletChainSet(92-93,empty)[样板]；scFeatureletChainSet::AddChain(122-122,trivial)[样板]

## 附：单文件分片中「函数外且不在笔记区间内」的代码行段

口径：注释、空行、未生效的预处理分支不计；只列 ≥10 行有效代码的连续段。这些段不含函数定义（函数已全部计入上表），通常是全局表、宏、结构体初值或文件头。

无。

## 附：文件名在本分片笔记里从未出现的源文件

无（manifest 里每个源文件都在所属分片笔记里被点名）。

