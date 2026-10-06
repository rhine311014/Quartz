# process-vsBaseVisionAlign-02 视觉对位基类：配置 / 产品 / 标定 / 搜索结果的持久化（第 2/6 段，行 11977–23510）

> 源文件：`VisionASM10/vsBaseVisionAlign.cpp`（UTF-8 BOM，工程为 **MBCS** 编译：`"X%d"` 不带 `_T`、`char buff` 配 `GetPrivateProfileString`）。
> 本段**没有任何 PLC 指令的执行流程**，全部是 XML/INI 的读写。但它定义了跨指令的**持久化状态**：目标/对象搜索结果缓存（SearchData.xml）、标定结果（JobCalib.xml）、产品对位参数（Job.xml）、平台选项（WorkStationConfig.xml/PlatformOptionInfo）。指令与这些状态的关系见「工作原理 §4/§9」。
> 已用真实运行配置 `Bin/x64/VSConfig/WS0/*` 交叉验证了元素顺序与数值格式。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcBaseVisionAlign::LoadAlignerTypeInfo（尾段，函数始于 11897） | 11977–12007 | 读 `AlignerTypeInfo/Aligner5Vs5TypeInfo/<名>`=开关；缺 `AlignerTypeInfo` 返回 FALSE；末尾 `UpdateDataRecordTxtAddr()` |
| vcBaseVisionAlign::SaveAlignerTypeInfo | 12009–12136 | 写 2Vs2…5Vs5 各对位类型的启用开关到 WorkStationConfig.xml |
| vcBaseVisionAlign::LoadSearchToolDataInfo | 12138–12206 | 读 `SearchToolParam/<工具名>`=int 到 `m_mapDlgSearchToolInfo` |
| vcBaseVisionAlign::SaveSearchToolDataInfo | 12208–12292 | 对称写 `SearchToolParam` |
| vcBaseVisionAlign::LoadPlatformOptionInfo | 12294–13261 | 逐键读 `PlatformOptionInfo`（约 110 个键）→ `SetPlatformOptionInfo` |
| vcBaseVisionAlign::SavePlatformOptionInfo | 13263–14142 | 对称写 `PlatformOptionInfo` |
| vcBaseVisionAlign::LoadPlatformLayoutInfo | 14144–14222 | 读 `PlatformLayoutInfo` 三个界面布局键 |
| vcBaseVisionAlign::SavePlatformLayoutInfo | 14224–14306 | 对称写布局 |
| vcBaseVisionAlign::LoadAuthorizeManagement | 14308–14352 | `AuthorizeManagement` 子树交给 `m_pVisionASMConfig->LoadFromXML` |
| vcBaseVisionAlign::SaveAuthorizeManagement | 14354–14415 | 同树 `SaveToXML` |
| vcBaseVisionAlign::LoadJobCameraInfo | 14417–14770 | 读每产品 Camera.xml 的相机参数（实现有缺陷，实际读错文件，见疑点） |
| vcBaseVisionAlign::SaveJobCameraInfo | 14772–15056 | 写 `Jobs\%03d\Camera.xml` 的 `CamParam/CamParam%d` |
| vcBaseVisionAlign::GetMainFrameWnd | 15058–15061 | 返回 `m_pMainFrameWnd` |
| vcBaseVisionAlign::LoadCalibMoveImagePosInfo | 15063–15238 | 读标定移动拍照的图像点（8 个位置 × Count）与各位置图像尺寸 |
| vcBaseVisionAlign::SaveCalibMoveImagePosInfo | 15240–15364 | 对称写 CalibMoveImagePos.xml |
| vcBaseVisionAlign::LoadImageIndexInfo | 15366–15641 | 读存图序号计数器（17 组 × 每位置） |
| vcBaseVisionAlign::SaveImageIndexInfo | 15643–15944 | 空文档重建 ImageIndexInfo.xml |
| vcBaseVisionAlign::LoadTargetFitInfo | 15947–16037 | 贴合功能：读 `TargetFitRealAxisPos` 两组实时轴 |
| vcBaseVisionAlign::SaveTargetFitInfo | 16040–16162 | 写 `TargetFitRealAxisPos` |
| vcBaseVisionAlign::LoadObjectFitInfo | 16165–16255 | 读 `ObjectFitRealAxisPos` |
| vcBaseVisionAlign::SaveObjectFitInfo | 16258–16379 | 写 `ObjectFitRealAxisPos` |
| vcBaseVisionAlign::LoadTargetPosInfo | 16381–16936 | 读目标搜索结果缓存（每位置轴位 + 图像位 + 有效位；含扩展、多目标、贴合轴） |
| vcBaseVisionAlign::SaveTargetPosInfo | 16938–17691 | 写目标搜索结果缓存 |
| vcBaseVisionAlign::LoadObjectPosInfo | 17693–18133 | 读对象搜索结果缓存（含扩展、贴合轴；无多目标） |
| vcBaseVisionAlign::SaveObjectPosInfo | 18135–18740 | 写对象搜索结果缓存 |
| vcBaseVisionAlign::LoadQRCodeOption | 18742–18778 | 读 `VSConfig\Save2DCodeOption.ini` 4 个键 |
| vcBaseVisionAlign::SaveQRCodeOption | 18780–18797 | 写该 INI |
| vcBaseVisionAlign::LoadTotalCalibDataInfo | 18799–18970 | 读 JobCalibs.xml 标定方案总表并逐个 `LoadCalibDataInfo` |
| vcBaseVisionAlign::SaveTotalCalibDataInfo | 18972–19114 | 可选逐个存细节 + 重建 JobCalibs.xml + 校验 |
| vcBaseVisionAlign::LoadTotalProductDataInfo | 19116–19279 | 读 Jobs.xml 产品总表并逐个 `LoadProductDataInfo` |
| vcBaseVisionAlign::SaveTotalProductDataInfo | 19281–19420 | 可选逐个存细节 + 重建 Jobs.xml + 校验 |
| vcBaseVisionAlign::LoadCalibDataInfo | 19422–20444 | 读单个 JobCalib.xml（标定参数 + 每位置标定结果矩阵） |
| vcBaseVisionAlign::SaveCalibDataInfo | 20446–20967 | 全量重建单个 JobCalib.xml |
| vcBaseVisionAlign::LoadProductDataInfo（前段，函数延续到下一分片） | 20969–23510 | 读 Job.xml 的 `AlignParam`：精度、补偿、检查、虚拟、焊接、八字、折弯、拾取、分区补偿 |

本段引用的宏/类型（定义在别处）：`ALIGNOFFSETNUM=25`、`ALIGNBENCHOFFSETNUM=25`（CBBInclude/vsAlignToolDef.h:22-23）；`CALIBMOVEPOSNUM=12`、`CALIBBOARDMARKPOSNUM=2`、`BENCH_FIX_POSNUM=4`（vsAlignToolParam.h:94,95,932）；`MUTITARGETMAXNUM=8`（vsBaseVisionAlign.h:125）；`MaxAuxiliaryPosNum=4`（vsAlignToolDef.h:57）；`WM_UPDATE_JOB_LOAD_SPLASH_SHOW=WM_USER+901`（VisionASMDLG.h:50）；`CamPlatformType`：Unknown=-1/SepFix=0/SepX=1/SepXY=2/ShareX=3（vsAlignToolDef.h:292-299）；`PlatformType`：XYD=0…（vsAlignToolDef.h:318-）；`CPlatformOptionInfo`/`CPlatformLayoutInfo` 结构与缺省值（vsVisionAlignDef.h:1060-1571）。

## 工作原理

### 1. XML 访问的通用模式与格式（复刻读写兼容的基础）

- 读：`SetDoc("")` → `Load(path)` → `ResetDocElemPos()` → `FindElem(根)` → `EnterElem()` … `LeaveElem()`。写分两种：
  - **读-改-写**：先 `Load` 原文件（失败也继续，见 SaveTargetPosInfo 16982），逐键 `FindElem` 找不到就 `AddElem`，再 `SetElemData`，最后 `Save`。用于 WorkStationConfig.xml 各节、SearchData.xml、Camera.xml、CalibMoveImagePos.xml。**未知节点原样保留**。
  - **全量重建**：`SetDoc("")` 后只 `AddElem`，不读旧文件。用于 Jobs.xml（19305）、JobCalibs.xml（18996）、JobCalib.xml（20484）、ImageIndexInfo.xml（15651）。
- `FindElem` 语义：在当前父节点的子元素中按名查找，**与顺序无关**。证据：Jobs.xml 实物里 `FaJobName` 写在 `ChdJobNum` 之前（19341 先写），而 19262 在 `ChdJobList` 之后才读它，系统能正常加载。复刻时按「名字查子元素」实现即可。
- 数值格式（实物验证）：double 一律 `%f`，即**6 位小数**（如 `<h6>0.000051</h6>`）；int 十进制；BOOL 写 0/1。读取时 int 用 `GetElemData(int&)`，double 用 `GetElemData(double&)`，字符串用 `GetElemData()`。
- `AlignXmlLog` 实际被 `if(0)` 关掉（vsBaseVisionAlign.cpp:41644 起），`ExecuteGitCommit` 内 `nEnable=0` 永远不执行（52521 起）。两者都**不用复刻**，只是 Save 末尾的噪声调用。

### 2. 文件布局

根目录 = `m_strEXEDir + m_pPlatformInfo->m_strPlatformDetailSavePath`（实物为 `<exe>\VSConfig\WS<n>`）；`%03d` = 索引+1。

| 文件 | 根元素 | 读/写函数 | 写方式 |
|---|---|---|---|
| `m_pVisionASMConfig->m_strConfigPath`（实物 WS<n>\WorkStationConfig.xml） | `WorkStationConfig` | AlignerType / SearchTool / PlatformOption / PlatformLayout / Authorize | 读-改-写 |
| `Jobs\Jobs.xml` | `Jobs` | Load/SaveTotalProductDataInfo | 重建 |
| `Jobs\%03d\Job.xml` | `JobConfig` | LoadProductDataInfo（Save 在下一分片） | — |
| `Jobs\%03d\SearchData.xml` | `SearchData` | Target/Object Pos、Fit | 读-改-写 |
| `Jobs\%03d\Camera.xml` | （无根，直接 `CamParam`） | Load/SaveJobCameraInfo | 读-改-写 |
| `JobCalibs\JobCalibs.xml` | `JobCalibs` | Load/SaveTotalCalibDataInfo | 重建 |
| `JobCalibs\%03d\JobCalib.xml` | `JobCalibConfig` | Load/SaveCalibDataInfo | 重建 |
| `JobCalibs\%03d\CalibMoveImagePos.xml` | `CalibMoveImagePos` | Load/SaveCalibMoveImagePosInfo | 读-改-写 |
| `ImageIndexInfo.xml` | `LoadImageIndexInfo` | Load/SaveImageIndexInfo | 重建 |
| `<exe>\VSConfig\Save2DCodeOption.ini` | `[Parameter]` | Load/SaveQRCodeOption | INI |

SearchData/Camera 的 `%03d` 来自 `m_TotalProductData.GetCurProductIndex()` 或参数 nIndex；CalibMoveImagePos 来自 `m_TotalCalibData.GetCurCalibIndex()`（15092）。产品与标定方案是**两套独立编号**。

### 3. 平台选项 PlatformOptionInfo（WorkStationConfig.xml）

读入局部 `CPlatformOptionInfo optionInfo`（构造缺省见 vsVisionAlignDef.h:1228-1382），文件里有哪个键就覆盖哪个，最后 `SetPlatformOptionInfo`（13250）。整节缺失时不报错、返回 TRUE（12327 只有 if 无 else）。只有 7 个键在「键缺失」时显式赋缺省（12941-13011）：`EnableOnlineOffset=0`、`FVALOnlineGrab=0`、`BendDataTransmit=0`、`TransmitMode=0`、`EnableCimDataSend=0`、**`RePlcSymbol=2`**、`RePlcSymbolFTOC=0`。

键 → 成员（缺省值）；单位：位移 mm、角度 °（按变量含义推断）。

- 运动限位（防撞）：`AxisMoveMaxX/Y/D`(+5/+5/+5)、`AxisMoveMax{X,Y,D}LowerLimit`(-5)、`MoveLimitJudgeMode`(int 0，UVWR 平台管控 20240128)、`AxisMoveMaxX1/X2/Y1/Y2`(+5) 及 `…LowerLimit`(-5)。实物 WS0 配成 ±500。
- 补偿上限：`OffsetMaxX/Y/D`(1/1/0.5)；`VersusOffsetMaxX/Y/D`(0.01/0.01/0.005，「相对补偿量」20250306)。
- 对位行为：`EnableAlignAfterSearch`(0；结构注释：允许拍照后直接对位，支持 FOBC/FOBJ/FTGC/FTGT)、`SendMulAlignResult`(0)、`AlignOneTime`(0)、`EnableMutiTarget`(0)、`EnableMultiMarkMode`(0)、`EnableAlignOffsetMarkByAera`(0)、`EnablePlatformFit`(0，贴合轴注册)、`AlignAccordingToPickEnable`(0)、**`OneAlignPrecision`(0，一次对位精度判定，FACO 用)**、**`RePlcSymbol`→`m_nOneAlignPrecisionRePlcSymbol`(2，一次对位精度判定回复标志)**、**`RePlcSymbolFTOC`→`m_nFTOCRePlcSymbol`(0)**、`EnableOnlineOffset`(0 实时补偿)、`FVALOnlineGrab`(0，FVAL 对位过程在线抓图)、`BendDataTransmit`(0)/`TransmitMode`(0 写入/1 读取)、`EnableCimDataSend`(0)。`EnableFACOMultiAlign` 已被注释掉（12923-12932、13855-13859），不读不写。
- 标定：`EnableAllPosCalibrate`、`EnableCalibrateCheckByAxisMoveOption`(0)+`CalibrateCheckAxisMoveRangeX/Y/D`(2/2/2)、`TargetAutoCalibAlignMode`(enum，缺省 eAlignDefort)、`TarObjCamSepNoAxisCalib`、`TargetUseFixedVirtualCoordinates`、`CalibrateChangeX/Y/DDirection`(标定时反置轴方向)、`EnableCalibrateCheckBySize`、`EnableRelevanceCheckBySize`、`EnableCalibrateCheckByFixedTargetAligner`、`CalibSendRelativePos`(0，标定发相对位置；`CalibSendAbsPos` 已注释)、`ShowCalibInfo`、`AutoCopyCalibData`、`SaveCalibData`。
- 通信：**`ReadWriteAxisPosWithCmd`(0，轴位置随指令参数一起读写)**、**`EnableAlignBenchCenter`(0，结构注释：寄存器通信时 FAAL/FALG/FACO 把居中对位轴位写到指定寄存器)**、`SetVisionManualSearchToPLC`(0)、`VisionOnLineStatus`(0)、`TargetInfoCommunicationModeInDifferentPC`(int 0)。
- 拍照：**`AskStagePosEachMove`(1，每次移动前询问平台位置)**、`TargetPosSame`/`ObjectPosSame`(0)、**`SaveAlignPos`(1，保存对位位置→决定是否写 SearchData)**、`EnableSearchCindidate`(0)、`EnableSearchTimes`→`m_bSearchTimes`(0)+`SearchTimes`(1，失败重拍次数)、`EnableSearchShutter`(0)、`ManualAfTarSearchFail`/`ManualAfObjSearchFail`(0) 及 `…ShowButton`、`ExeObjectCheckModeWhenAlign`/`ExeTargetCheckModeWhenAlign`(0)、`BenchTarget`(1，对位完成清目标拍照状态)、`BenchObject`(0)、`RecordCamFixMarkPos`、`ObjMulSearchPosXYPD`、`TargetAngleMulAlignerXYPD`、`InspectAndSearchUseSameImage`(0)。
- 拾取：`OmitRePickObjectEnable`(0)、`RePickOffsetMaxX/Y`(10/10)、`LastPickSetting`、`EnablePickPosUpdate`、`PickMoveSearchMark`、`PickAlignRelativeOffset`、`EnableEdgeTray`(搭边检测)。
- 点胶：`EnableAlignAfterGluePath`→`m_bEnableAlignAfterCalcGluePath`(0)、`GlueAxisMoveMinX/MaxX/MinY/MaxY`(0/10/0/10，点胶结果绝对位置防撞范围)。
- 产品扩展兼容：`ObjectSearchExProduct`/`TargetSearchExProduct`/`AlignExProduct`(1/1/1，是否把产品序号参数当扩展序号用)。
- 界面：`OffsetPicturePath`、`OffSetShowParam{ShowOffsetTips,SetOffsetTip}`、`Enable{Target,Object,Inspect}Title`+`…Title1/2`、`ShowFWEL`/`ShowBend`/`ShowEightShapeAlign`/`ShowVirtualObjectTemplate`/`ShowInspectTemplate`、`SearchToolLevel`(1)、`ViewShowInfo`(100)。

### 4. 搜索结果缓存 SearchData.xml —— 跨指令状态的落盘

这是 FTGT/FOBJ 等「先拍后对」的核心：目标/对象 Mark 的图像位置与拍照时轴位置按位置槽 i（0…`m_nPositionNum`-1）缓存在内存，并落盘到 `Jobs\%03d\SearchData.xml`，换产品或重启时由 `vcXYDVisionAlign::InitAlignTool(nProductIndex)` 依次调 `LoadTargetPosInfo / LoadObjectPosInfo / LoadTargetFitInfo / LoadObjectFitInfo` 恢复（vsXYDVisionAlign.cpp:30714-30717）。

每个槽的结构（目标 `TargetResult%d`，对象 `ObjectResult%d`）：

| 子节点 | 字段 | 内存落点（目标 / 对象） |
|---|---|---|
| `PlatAxisPos` | PosX, PosY, PosD | `m_vpTargetPlatformAxisPos[i]` / `m_vpObjectPlatformAxisPos[i]`（CPlatformXYDAxisPos：拍照时平台 XYD 轴位） |
| `CamAxisPos` | PosX, PosY | `m_vpTargetCamAxisPos[i]` / `m_vpObjectCamAxisPos[i]`（相机轴位） |
| `CamAxisPlatformAxisPos` | PosX, PosY | `m_vpTargetCamAxisPlatformAxisPos[i]` / `m_vpObjectCamAxisPlatformAxisPos[i]` |
| `ImagePos` | Valid, ImageX, ImageY, ImageD, `ImageAuxiliaryX/Y/D%k`(k<4) | `m_mpTargetMarkImagePos.SetMarkImagePos(i, Valid, pos)` / `m_mpObjectMarkImagePos` |

读取时旧指针先 `delete` 再 `new`（16453-16463）。`Valid` 是该位置搜索是否成功的标志，写入值 = `GetIsMarkImagePosOK(i)`（17155）。辅助点个数取局部默认 `CCoordPos` 的 `m_vdAuxiliaryPosX.size()` = 4（17176），实物每个 ImagePos 都有 0–3 共 12 个辅助字段。

附加分区（同一文件）：
- 产品扩展（`m_pPlatformInfo->m_bEnableMultiCalibExtension`）：扩展数 `nNums = 1 + m_nMultiCalibExtensionMaxNum`（Max≥0 才加，16633-16637），节点 `ProducetMultiExTarget%d` / `ProducetMultiExObject%d`（拼写 Producet），内含同构 `TargetResult%d`/`ObjectResult%d` → `m_vvp…_MultiEx[it][i]`、`m_vmp…MarkImagePos_MultiEx[it]`。
- 多目标（仅目标，`optionInfo.m_bEnableMutiTarget`）：`MutiTargetResult%d`（j<8），内含 `TargetResult%d{PlatAxisPos, ImagePos}`（无相机轴）+ `TargetResultOK` → `m_vpMutiTargetPlatformAxisPos[j][i]`、`m_vMutiTargetMarkImagePos[j]`、`m_vbMutiTargetMarkOK[j]`（缺 `TargetResultOK` 时置 0，16922-16927）。
- 贴合轴（`optionInfo.m_bEnablePlatformFit`）：注册值 `TargetFitAxisPos`/`ObjectFitAxisPos`{PosX,PosY,PosX2,PosY2}（随 Save*PosInfo 写）与实时值 `TargetFitRealAxisPos`/`ObjectFitRealAxisPos`（随 Save*FitInfo 写），落到 `m_pAlignerTool->m_v{Target,Object}Fit[Real]PlatformAxisPos[0/1]`（两个 CPlatformXYAxisPos）。节点缺失时两个槽都 new 成 0。

谁写（vsXYDVisionAlign.cpp 调用点，完整清单见 §接口）：
- 目标缓存 ← FTGT/FTGC/FGTC/FCNO/FGTW/FGTP、FCNT/FTOC（对象类指令也会顺带存目标）、FACO（35116）、FALG（55645）、标定 FCLB/FCBS/FCPR/FCAR、手动 ManualTargetSearchEx。FTGT 多目标时先把当前结果拷到 `m_vMutiTargetMarkImagePos[m_nMutiTargetCurIndex]` 并置 OK 再存（14895-14903）。FCBS 先把该槽 Valid 置 FALSE 再存（10372-10378）。
- 对象缓存 ← FOBJ/FOBC/FTOC/FCNO/FCNT/FGAP/FGOW、FACO（35109）、FALG（55639）、FCPR/FCAR、ManualObjectSearchEx。
- 写入条件：FOBJ（20800）、FCNO 等写成「`m_bAutoAlign==FALSE` 或（自动对位且 `m_nAlignTime==1`）」；FGTC（17644）再加 `optionInfo.m_bSaveAlignPos`。即自动对位迭代的第 2 次及以后**不落盘**，只有首拍结果被持久化。

### 5. 产品/标定方案总表 Jobs.xml、JobCalibs.xml

Jobs.xml（19131-19275，写 19305-19409）：
```
Jobs{ PlatType(必须==m_ePlatformType) JobNum CurIndex(0 起) 
      JobList{ Job1.."Fa Chd" … }  FaJobList{ FaJobNum FaJob%d{ FaJobName ChdJobNum LastChdIndex ChdJobList{ ChdJob%d=全局索引 ChdJobName%d } } } }
```
- `Job%d` 的内容 `"%d %d"`（大产品索引、小产品索引）**只做提示**；加载时仅 `FindElem` 不读值，传给 LoadProductDataInfo 的「名字」就是标签名 `"Job%d"`（19173-19175）。
- 加载每个产品前 `SendMessage(主窗, WM_UPDATE_JOB_LOAD_SPLASH_SHOW, MAKELONG(工位号, 1), i)`（产品为 1，标定方案为 0：18871）刷新启动画面；**任一产品 Load 失败整体返回 FALSE**（19192-19194），后面的 Fa 列表不再读。
- Save：`bSaveDetails` 时先逐个 `SaveProductDataInfo(i)`（失败 continue），再重建总表、逐级 `CreateDirectory`（自写多级建目录循环 19369-19398），`Save` 后 `IsSaveTotalProductDataInfoOK()` 回读校验 `Jobs/PlatType/JobNum/CurIndex` 存在。
- JobCalibs.xml 完全同构，标签换成 `JobCalibs / JobCalibNum / JobCalibList / JobCalib%d / FaJobCalibList / FaJobCalibNum / FaJobCalib%d / FaJobCalibName / ChdJobCalibNum / CalibLastChdIndex / ChdJobCalibList / ChdJobCalib%d / ChdJobCalibName%d`（18814-18966，写 18998-19054）。

### 6. 标定结果 JobCalib.xml（LoadCalibDataInfo 19422-20444 / SaveCalibDataInfo 20446-20967）

顶层必需：`CalibMarkPatternMode`、`CalibHomographyDOF`、`WholeCalibCacuPos`、`WholeCalibCacuPosEnable`。

`CalibParam/CalibParam%d`（i < `m_nPositionNum`，缺一个即失败）→ `CCalibrateParam`：
- `PlatMove{DX,DY,DD}`：平台标定时各轴运动量（实物 5 mm / 5 mm / 8°）；`CamMove{DX,DY}`：相机轴单独标定运动量（实物 0.2）。
- `PlatCalibRefineTime`(int)、`PlatCalibRefineMoveD`、`SearchDelayTime`(ms，实物 1000)。
- `DistorCorrParam{TileX,TileY,EnableOutPoints,Thre,IsEnableDisCor}`（畸变校正参数，实物 Thre=16）。
- `CalibMarkPatternMode`，缺省 `eTraditionalCalib`（19670）。
- 注意：一个 `pCalibrateParam` 对象跨位置复用，可选键缺失时**沿用上一位置的值**。

`CalibedResult/CalibedResult%d`，个数 `nExPosNum = PosNum × (1 + MultiCalibExtensionMaxNum)`（启用产品扩展时，19698-19705），否则 = PosNum。每个结果 → `CCalibratedInfo`：

| 节点 | 必需 | 含义（数学） |
|---|---|---|
| `Valid` | 是 | 该位置标定有效 |
| `PlatTM{A00,A01,A10,A11}` | 节点必需，元素不查 | 图像→平台 2×2 线性矩阵（实物为单位阵，实际用 H） |
| `PlatTMH{h0..h8}` | 是 | 图像→平台 3×3 单应 H（行主序）：$X=\frac{h_0u+h_1v+h_2}{h_6u+h_7v+h_8}$，$Y=\frac{h_3u+h_4v+h_5}{h_6u+h_7v+h_8}$；实物 h8=1，h0≈h4≈0.0895 mm/px |
| `PlatTMH1{h10..h18}` | 否 | 全局靶标：图像→靶标 |
| `PlatTMH2{h20..h28}` | 否 | 全局靶标：靶标→平台 |
| `PlatTMH3{h30..h38}` | 否 | 高低平面：目标平面↔对象平面映射 |
| `DistorCorrResult{p0..p14,RMS}` | 否 | 非线性畸变 15 参数 + 残差 |
| `PlatRefineOffset{X,Y}` / `…H1` / `…H2` | 否（缺省 0） | 旋转中心求精偏移 |
| `MarkPlatCoord{X,Y}` | 是 | 基准 Mark 的平台坐标 |
| `MarkImgCoord{X,Y}` | 是 | 基准 Mark 的图像坐标 |
| `ObjectMarkImgCoord` / `TargetMarkImgCoord{X%d,Y%d}` | 否 | m<12 个标定移动点的图像坐标 |
| `CalibBoardMarkImgCoordPos` / `CalibBoardMarkBoardCoordPos{X%d,Y%d}` | 否 | 靶标关联：2 个板上 Mark 的图像/物理坐标 |
| `CalibBoardSize{SizeX,SizeY}` | 否（缺省 1.0） | 板尺寸 |
| `PlatAxisPos{X,Y,D}` | 是 | 标定基准位时平台轴位 |
| `Anlge`（原拼写） | 是 | 图像系与平台系夹角 `m_dImageToPlatformAnlge` |
| `CamTM{A00..A11}` | 是 | 相机轴→平台变换 2×2 |
| `CamPlatAxisPos{CamPlatType, X[,Y]}` | 是 | 类型必须 == `m_eCamPlatformType`；SepFix 无坐标；SepX 读 X；SepXY 读 X（必需）Y（可选）；**ShareX/其它 → 失败** |
| `CamAxisPlatformAxisPos{X[,Y]}` | 否 | 相机轴所在平台轴位（ShareX 时忽略） |

读完全部位置后 `calibData.IsValid()` 为真才 `m_TotalCalibData.SetItemGrow(nIndex, calibData)`，否则失败（20376-20383）；所有失败统一 `goto LoadFailed` 释放 5 个堆对象。`pCalibratedInfo` 同样跨位置复用（可选项缺失时沿用上一位置）。

Save 端（20484-20966）：全量重建，`CalibParam%d` 只写非空项；`CalibedResult%d` 写 `m_vpCalibratedInfo.size()` 个；H1/H2/H3/畸变/RefineOffset 等**总是写**；`CamPlatType` 写的是 `m_pVisionASMConfig->m_pCamPlatformInfo->GetCamPlatformType()`（20869），与加载时比对的 `m_pPlatformInfo->m_eCamPlatformType` 来源不同。

### 7. 标定移动图像点 CalibMoveImagePos.xml

`Pos%d`（**固定 i<8**，15120）{ `Count`, `MovePos%d{X,Y}` } → 每点包装成单点 `CMarkImagePos`（`SetMarkImagePosNum(1)`、`SetMarkImagePos(0,TRUE,pt)`）后 `m_pAlignerTool->SetCalibPlatformMoveSearchResult(vp, i)`；随后 `ImageSize_%d{SizeX,SizeY}`（i<`m_nPositionNum`）→ `SetImageSize(i,TRUE,size)`（相机离线时主界面显示标定结果用）。实物 WS0 Pos0 有 12 点：0 号中心 → 1…8 号绕中心一圈（+X+Y、+X、+X−Y、−Y、−X−Y、−X、−X+Y、+Y，步距约 56 px ≈ 5 mm）→ 9、10 号为 ±DD 旋转 → 11 号回中心（样例推断，具体运动序列在标定分片）。

### 8. 产品对位参数 Job.xml/AlignParam（LoadProductDataInfo 前段 20969-23510）

`JobConfig/AlignParam` 下按顺序读入 `new CAlignerParam`，**绝大多数键缺失即 `goto LoadFailed`**：
- 精度与时序：`AlignMaxTime`(int)、`AlignerPrecisionType`(int)、**`AlignPrecision{X,Y,D}`**（对位精度判定阈值）、`SearchDelayTime`、`ObjectSearchDelayTime`、`ObjectSearchDelayTime2`、`EnableObjectSearchDelayTime2`。
- 补偿：`ProductOffsetInfo{EnableProductOffset{X,Y,D}Direction, EnableProductOffset{X,Y,D}Setting}`（方向取反 / XY 对调设置，bool）；`AlignOffsetCoordType`(平台补偿/Mark 补偿)；`AlignBaseOffset{X,Y,D}`；`AlignOffset0..24{X,Y,D,Tip}`（25 组补偿，Tip 实物为 `------`）；`EnableAlnTargetOffset`、`EnableAlnSendTargetOffsetToPLC`、`AlnTargetOffsetX/Y`（多次对位目标补偿）；`AlignBenchOffset0..24{X,Y,D}`（下料补偿）。
- 检查模式 `AlignCheckInfo{MultiCalibExtensionMaxNum, CheckInfo_%d}`（个数 = Max+1）：`CheckTargetAndObjectDis`、`CheckMode`、`CheckTargetDis`+`TargetDisThreshold`+`TargetDis0..5`、`NewTargetDis0..5`（20231221，可选）、对象同构 `CheckObjectDis/ObjectDisThreshold/ObjectDis0..5/NewObjectDis0..5`、角度 `CheckTargetAngle/TargetAngleThreshold/TargetAngle0..5`、`CheckObjectAngle/ObjectAngleThreshold/ObjectAngle0..5` → `SetAlignCheckInfo(vector)`。
- 可选 `AlignPosSet`（自选点对位，交 `m_AlignPosSet.LoadModelFromFile`）。
- 对位模式：`Aligner2Vs2Type..Aligner5Vs5Type`、`AlignerWeight`（圆孔对位权重）、`AlignerCirclePos`、`AlignerMoveType`、`AlignAngleVecticalMode`、`AlnOffsetReverseX/Y/D`（对位偏差方向取反）、`EnableAlnTargetFixOffset`+`TargetFixOffsetType`+`AlnTargetFixOffset0..24{X,Y,D}`（目标对象分属不同控制器时的目标固定补偿）、`PositionModeInfo`（对角 Mark 补偿方式）。
- 可选 `OnlineOffsetInfo`（实时补偿，20231115）：`EnableOnlineOffset`(缺省 F)、`ReverseX/Y/D`(F)、`CircleWeight`(0.8)、`dRatioOffsetX/Y/D`(1)、12 组 `SpcName%d`("P%d"，i+1)/`SpcEnable%d`(F)/`SpcValue%d`(0.1)/`MeasureValue%d`(0.1)、6 组 `SpcSize%d`(20)。这是本段唯一「缺省值写得完整正确」的块。
- 必需 `ProductSizeInfo{ObjectL1,ObjectW1,TargetL2,TargetW2,OffsetXYEnable,OffsetF1,OffsetF2}`（对角补偿产品尺寸）、`ProductPositionVirtualInfo{Enable{Object,Target}PositionVirtualMode,{Object,Target}PositionVirtualMode}`。
- 焊接 `WeldInfo`（必需）：`EnableWeld`、`MovementRatioX/Y/D`（运动量系数）、`AmmendRatioX/Y`（补偿系数）、`WeldTargetSearchTimes`（目标多次/一次/零次定位）、`WeldSearchBench`（对象/目标/无基准）、`WeldAngleBench`。
- 八字对位：`EnableEightShapeAlign`、`EightShapeAlignMode`、`EightShapeAngle`。
- 折弯 `BendInfo`（必需）：`AlignBendInfo{EnableBendInspect, BendType, BendImageRadio, BendAlignDmCode, BendDisOffset, BendTargetDisOffset, BendObjectDisOffset, BendResultOffset, BendLeft/RightDisOffsetX/Y, BendThreOffset, BendStanderThreX/Y, BendPressPara, BendPressOK/NGYmin/max, BendLoadThre(+X/Y), BendingInspect, BendingProductID, BendInspectDmCode, BendPrecisionJudeMode(缺省 2), EnableAxisMoveLimit, MaxMoveX/Y/D(缺省 0.01，20251015)}`；`BendInspectBaseInfo{Base{LX,LY,LDis,RX,RY,RDis,TargetDis,ObjectDis,SubtractX,SubtractY}{,Low,High}}` → `m_dRange*[0..2]`（基准/下限/上限）；`CircleInspectBaseInfo{BaseCircleRadius{,Low,High}}`。
- 拾取 `BenchTargetMarkPickInfo`（可选）：标记数 `nData = PosNum × (Max+1)`（扩展时）；四组 `FiducialTargetImgCoord / FiducialTargetPlatCoord / PlatAxisPos / PickPlatAxisPos`，每组 `Mark%d_%d`/`PlatAxisPos%d_%d`（m<4, i<nData），**缺元素就在内存里 AddElem 并读 0**（不失败）；轴位节点内 `PlatType` 必须等于本平台类型；`BenchPickPlatformOffset%d_%d{X,Y,D,PickInfoValid}`；`CamPlatAxisPos{CamPlatType, Pos%d{X[,Y]}}`；`Valid` → `Validate()`。
- 分区补偿 `AlignOffsetByArea`（必需）：`Enable, AreaRowNum, AreaColNum, SearchStartX/Y, SearchWidth/Height, SearchType`（实物 0/1/1/10/10/300/300/0）。
- 23285-23509 是整段注释掉的旧「基准 Mark 修正 FiducialTargetDefine」加载代码，死代码。

### 9. 其它小块

- **Camera.xml**（14417-15056）：`CamParam/CamParam%d`（i<`m_nCamNum`）：`SN`(读作 double 转 unsigned long)、`DeviceID`、`Mode`、`Width/Height`、自定义 ROI `X/Y/W/H`、`FrameRate`、`Shutter`（实物 15，单位按海康推测 ms）、`CalibTargetShutter`(可选)、`Gain`、`ShutterMax/Min`、`GainMax/Min`、`GammaEnable/Gamma`（进 ImageRoi）、`PTTriggerMode/Activation/Source`、`ulTriggerDelay`、`ShareCamType`/`ShareCamNum`/`ShareCam%d{SharePlatformIndex,ShareCameraIndex}`（多工位共享相机）。全部成功才整体写回 `m_vCameraParam/m_vImageRoi`。
- **ImageIndexInfo.xml**：17 组计数器（`{Calib,AlignerTarget,AlignerObject,AlignerVirtual,AlignerCalibTarget,AlignerInspect}SearchImageFailIndex`、同 6 组 `…SearchImageIndex`、`Aligner{Calib,Target,Object,Virtual,Inspect,CalibTarget}SearchVDBFileIndex`），每组 `Pos%d`（i<`GetPosNum()`）→ `m_vSave…[i]`，是存图文件名的滚动序号。`WorkThread` 每处理完一条指令就 `SaveImageIndexInfo()`（vsXYDVisionAlign.cpp:5593），即**每条指令一次整文件重写**。
- **SearchToolParam**：`m_mapDlgSearchToolInfo` 的每个条目以 `second.first` 为元素名、`second.second.second` 为 int 值。
- **AlignerTypeInfo**：`Aligner{2..5}Vs{2..5}TypeInfo/<m_strAlignerName>` = `m_bOpenAligner`（各对位算法在界面上是否开放）。
- **PlatformLayoutInfo**：`ViewDisplayLayout`(缺省 0)、`ViewVisionRunWidth`(加载缺省 440，结构缺省 450)、`ViewMainLayoutType`(0)。
- **Save2DCodeOption.ini** `[Parameter]`：`strSavePath`/`strUploadPath`/`strWorkType`（缺省 `D:\`）、`nTimeInterval`（0）；文件不存在时先用当前内存值写一份。

## 接口与调用关系

本段调用：`vcXMLConfigurator`（CBBInclude/vsXMLConfigurator.h，DLL 实现不可见）；`UpdateDataRecordTxtAddr`（27981）；`Set/GetPlatformOptionInfo`（31990/32002）；`Set/GetPlatformLayoutInfo`；`AlignXmlLog`（41644，已失效）；`ExecuteGitCommit`（52521，已失效）；`IsSaveTotalCalibDataInfoOK`/`IsSaveTotalProductDataInfoOK`（27470/27505）；`SetErrCodeType`；`GetImageROIParam`/`GetCameraParam`；`m_pVisionASMConfig->LoadFromXML/SaveToXML`；`m_pAlignerTool->Set/GetCalibPlatformMoveSearchResult`、`Set/GetImageSize`；`CMarkImagePos::SetMarkImagePos/GetIsMarkImagePosOK/GetMarkImagePos`；`CCalibratedInfo::SetPlatformTransferH/H1/H2/H3、SetPlatformAxisPos、SetCamPlatformAxisPos、SetCamAxisPlatformAxisPos、m_result.SetNonlinearProjectResult/SetRMS`；`CCalibData::IsValid`、`m_TotalCalibData.SetItemGrow/SetCurCalibIndex/AddCalibLastChdIndex/SetCalibIndex/SetCalibNameCh/SetCalibNameFa`；`m_TotalProductData` 同名接口；`CAlignerParam` 的各 Set*；`CBenchTargetMarkPickInfo::Set*`；`LoadCalibDataInfo`/`LoadProductDataInfo`/`SaveCalibDataInfo`/`SaveProductDataInfo`（后者在下一分片）。

谁调用本段（grep VisionASM10/*.cpp）：
- 启动：`VisionASMDLG.cpp:4399` LoadTotalCalibDataInfo、`:4415` LoadTotalProductDataInfo、`:4535` LoadQRCodeOption。
- 系统设置对话框：`DlgSysEnvironSetting.cpp:1783-1796` 一串 Save*（SaveJobCameraInfo、SaveSearchToolDataInfo、SavePlatformOptionInfo、SavePlatformLayoutInfo、SaveAuthorizeManagement、SaveAlignerTypeInfo）；`:1886-1929` 一串 Load*（LoadJobCameraInfo 返回值被忽略）。
- 产品切换：`vsXYDVisionAlign.cpp:30663` LoadCalibMoveImagePosInfo、`:30714-30717` Load{Target,Object}{Pos,Fit}Info（均在 InitAlignTool）。
- 指令流程写缓存（vsXYDVisionAlign.cpp，按函数）：SaveTargetPosInfo ← FCLB 8806、FCBS 10378、FCPR 12045…、FCAR 13052、FTGT 14903/14987、FTGC 16893、FGTC 17647、FCNO 18502/19153、FTOC 25704、FCNT 27615…、FGTW 33330、FACO 35116、FGTP 35800、FALG 55645、ManualTargetSearchEx 63321 等约 40 处（含 _Ex.cpp、_Liande.cpp）；SaveObjectPosInfo ← FCPR、FCAR 13061、FCNO 18544、FOBJ 20802/21125、FOBC 22353、FTOC 25665、FGAP 26693、FCNT 27610、FACO 35109、FALG 55639、ManualObjectSearchEx 63677、FGOW 65088 等约 35 处；Save*FitInfo ← FCAR 13053/13062/13204/13211；SaveImageIndexInfo ← WorkThread 5593、_Liande.cpp 632。
- SaveCalibMoveImagePosInfo ← vsBaseVisionAlign.cpp:37429/37583/37588/37612/37622/37862（标定流程，其他分片）。
- SaveTotalProductDataInfo/SaveTotalCalibDataInfo ← 各产品/标定设置对话框（DlgSysKindAlignView、DlgSysKindAlignSetting、DLGBendSetting、CDlgWeldInfo …）。
- LoadPlatformLayoutInfo：在 VisionASM10/*.cpp 中未找到调用（只有 .h 声明）。

## 复刻要点

1. **文件兼容**：若 Quartz 要能直接吃 BetterVision 的 VSConfig，必须按上表路径与标签名（含错拼 `Anlge`、`Producet`、`Aera`、`Cindidate`、`Vectical`、`JudeMode`、`Ammend`、`Muti`）读写；double 用 `%f`（6 位小数）；`%03d` = 索引+1；产品与标定方案独立编号。
2. **精度损失要一致**：H 矩阵只存 6 位小数（实物 `h6=0.000051, h7=-0.000010`），重启后 BetterVision 用的是截断后的 H。Quartz 若要与「重启后的 BetterVision」逐位一致，读同一份文件即可；若 Quartz 自己存，应提高精度（`%.17g`），但需知道与旧系统在 1e-3 量级像素归一化上会有差异。
3. **缓存的生命周期**：目标/对象缓存以「位置槽 i + Valid 标志」为单位，每次落盘是整份 SearchData.xml（所有槽）重写；拍照类指令只在手动或自动对位第 1 次时落盘，FACO/FALG 内部的再拍也会落盘；FCBS 会把该槽 Valid 置 0 后落盘。换产品/重启时从该产品的 SearchData.xml 恢复。→ Quartz 换型或重启后也要恢复上次目标，否则「目标早已拍过、只发 FOBJ→FALG」的现场节拍会失败。
4. **PlatformOptionInfo 缺省值**以结构构造函数为准（§3），唯一例外：`RePlcSymbol` 缺失时 = 2、`RePlcSymbolFTOC` 缺失时 = 0（对 PLC 回复码有影响，必须照搬）；`ViewVisionRunWidth` 缺失 = 440。
5. **硬失败点**：Jobs.xml 任一产品 Job.xml 加载失败 → 全部产品加载失败；JobCalib.xml 的 CamPlatType 与平台配置不一致、或 ShareX 类型 → 该标定方案加载失败；PlatType 不一致 → 总表失败。
6. **多次扩展计数**：标定结果条数 = PosNum×(1+Max)；SearchData 扩展节点数 = 1+Max；拾取标记数 = PosNum×(Max+1)；CheckInfo 数 = Max+1（Max 来自 Job.xml 的 `MultiCalibExtensionMaxNum`，平台侧另有 `m_nMultiCalibExtensionMaxNum`）。
7. **补偿表**：25 组 `AlignOffset`、25 组 `AlignBenchOffset`、25 组 `AlnTargetFixOffset`，全部必需；按序号索引（PLC 选择哪一组见指令分片）。
8. `WorkThread` 每条指令后重写 ImageIndexInfo.xml——这是同步磁盘 IO，计入指令耗时；Quartz 可异步，但计数器语义（失败图/成功图/VDB 各自滚动）需保持。

## 疑点与缺陷

1. **LoadJobCameraInfo 读错文件**（14453-14478）：先 `Load(Camera.xml)`（只作存在性检查，日志名还写成 "SaveCameraInfo"），随后又 `Load(m_strConfigPath)` 覆盖，再找根 `JobConfig`——WorkStationConfig.xml 根是 `WorkStationConfig`（实物 grep `JobConfig` 计数 0），所以**恒返回 FALSE**，每产品相机参数从不生效；而 SaveJobCameraInfo 写出的 Camera.xml 也没有 `JobConfig` 根（实物根就是 `CamParam`）。调用方 DlgSysEnvironSetting.cpp:1886 忽略返回值。
2. SaveJobCameraInfo 15050：`strTmp += _T("SaveCameraInfo"), _T("Save:")+strPath;` 逗号表达式，后半段被丢弃（无害，git 已失效）。`SN` 以 `(int)` 写（14853），序列号 > 2^31 会写成负数，读回经 double→unsigned long 也不对。
3. LoadCalibMoveImagePosInfo：`Count` 缺失时 `continue` 未 `LeaveElem`（15140-15143），`MovePos` 缺失 `break` 也未 `LeaveElem`（15149-15160），后续位置会在错误层级查找；位置数写死 8。
4. **「可选键」的假缺省**：`Tip`（21254-21258）、`NewTargetDis0..5`/`NewObjectDis0..5`（21451-21605）、折弯 `EnableAxisMoveLimit`/`MaxMoveX/Y/D`（22512-22538）：找不到元素时先赋缺省，但紧接着无条件 `GetElemData` 又覆盖成「当前元素」的值（很可能是上一个找到的元素）。只在旧版配置（缺这些键）时触发。复刻建议：真正用缺省值。
5. LoadTargetFitInfo/LoadObjectFitInfo/Load*PosInfo 的贴合轴：节点缺失分支直接 `new` 覆盖 `.at(0/1)`，没 delete 旧对象（泄漏）；且要求 vector size≥2，否则 `at` 抛异常。
6. SaveObjectFitInfo 16314 判断的是 `m_vObjectFitPlatformAxisPos.size()==2`，取值却用 `m_vObjectFitRealPlatformAxisPos`（变量不一致）。
7. SaveTargetPosInfo/SaveObjectPosInfo 的相机轴判断写成 `vec.at(i) != NULL && i < vec.size()`（17072、17111、18255、18295…），顺序反了，越界时 `at` 先抛。LoadObjectPosInfo 扩展分支 CamAxisPos/CamAxisPlatformAxisPos 缺 `it < size` 检查（18014、18041）。
8. Load*PosInfo 的 `CCoordPos pos` 在位置循环外声明（16403/17715），某位置缺 `ImageX` 等字段时会**继承上一位置的值**；LoadCalibDataInfo 的 `pCalibrateParam`、`pCalibratedInfo` 同理跨位置复用。
9. **拾取信息相机轴循环次数用错变量**（23150-23158）：`nData` 被 `CamPlatType` 覆盖后又当循环上界，SepX 只读 `Pos0`、SepXY 读 `Pos0,Pos1`，与位置数无关。需要对照下一分片的 SaveProductDataInfo 看写端是否同样错（若同错则文件格式就是这样）。
10. `ProductPositionVirtualInfo` 的两个 Mode 按 double 读赋给 int（22162、22170）；`EightShapeAlignMode` 强转 BOOL（22288）。
11. LoadPlatformLayoutInfo 日志名误写 "LoadPlatformOptionInfo"（14162）；布局宽度两处缺省 440/450 不一致。
12. Load/SavePlatformOptionInfo 对 `ManualAfTarSearchFailShowButton` 读写两遍（13185/13191、14068/14074），无害冗余。
13. SaveCalibDataInfo 写的 CamPlatType 来源（`m_pCamPlatformInfo->GetCamPlatformType()`）与 Load 比对的来源（`m_pPlatformInfo->m_eCamPlatformType`）不同，若两处不同步会出现「存得进读不出」。
14. `vcXMLConfigurator` 实现不在源码中，`FindElem` 失败后「当前元素」指向何处、`GetElemData` 是否失败返回，都只能从行为推断（§1）。
