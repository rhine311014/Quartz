# 规范机械扫描（启发式）

文件总数 1811（生产 1344，用例 467）

## 按规则（生产代码 / 含用例）

| 规则 | 生产 | 含用例 |
|---|---:|---:|
| R1-块注释 | 86 | 115 |
| R12-疑似硬编码口令 | 0 | 3 |
| R2-行尾注释前不足两空格 | 410 | 504 |
| R3-日期后缺 ZJH | 5 | 5 |
| R4-类成员缺 m_ | 50 | 111 |
| R4-类静态成员缺 s_ | 1 | 1 |
| R5-类成员类型前缀(HObject) | 1 | 1 |
| R5-类成员类型前缀(HTuple) | 3 | 3 |
| R5-类成员类型前缀(container) | 6 | 9 |
| R5-类成员类型前缀(double) | 2 | 2 |
| R5-类成员类型前缀(pointer) | 5 | 10 |
| R5-类成员类型前缀(string) | 2 | 2 |
| R5s-结构体字段类型前缀(HObject) | 3 | 7 |
| R5s-结构体字段类型前缀(HTuple) | 2 | 2 |
| R5s-结构体字段类型前缀(bool) | 0 | 1 |
| R5s-结构体字段类型前缀(container) | 35 | 94 |
| R5s-结构体字段类型前缀(double) | 1 | 3 |
| R5s-结构体字段类型前缀(int) | 7 | 8 |
| R5s-结构体字段类型前缀(pointer) | 42 | 84 |
| R5s-结构体字段类型前缀(string) | 0 | 7 |
| R7-静态变量缺 s_ | 2 | 60 |
| R8-纯英文注释 | 251 | 298 |

## 常量前缀分布（待用户拍 k vs s_）

- prod k: 52
- prod other: 7
- prod s_: 31
- test k: 3
- test s_: 10

## BOM

- prod BOM=False: 1339
- prod BOM=True: 5
- test BOM=False: 466
- test BOM=True: 1

## 非 PascalCase 文件名（生产）

- src/00工程底座/simd/Kernels_avx2.cpp
- src/00工程底座/simd/Kernels_avx512.cpp
- src/00工程底座/simd/Kernels_sse2.cpp
- src/10应用/main.cpp
- src/11宿主/probe/main.cpp
- src/11宿主/quartz_host.h

## 注释覆盖（实义代码行有行尾注释或紧跟纯注释行的比例）

| 模块 | 代码行 | 覆盖 | 比例 |
|---|---:|---:|---:|
| 00工程底座 | 1877 | 679 | 36.2% |
| 01视觉内核 | 45678 | 27724 | 60.7% |
| 02引擎 | 220 | 76 | 34.5% |
| 03相机 | 3824 | 1319 | 34.5% |
| 04通信 | 2901 | 920 | 31.7% |
| 05主从 | 2214 | 498 | 22.5% |
| 06检测工具 | 22155 | 6884 | 31.1% |
| 07适配层 | 4047 | 1511 | 37.3% |
| 08权限 | 477 | 173 | 36.3% |
| 09界面 | 71221 | 36411 | 51.1% |
| 10应用 | 16027 | 8363 | 52.2% |
| 11宿主 | 1156 | 222 | 19.2% |
| 12通讯插件 | 5878 | 2500 | 42.5% |
| test | 163017 | 35111 | 21.5% |

## 各模块 × 规则（生产）

| 模块 | R1-块注释 | R2-行尾注释前不足两空格 | R3-日期后缺 ZJH | R4-类成员缺 m_ | R4-类静态成员缺 s_ | R5-类成员类型前缀(HObject) | R5-类成员类型前缀(HTuple) | R5-类成员类型前缀(container) | R5-类成员类型前缀(double) | R5-类成员类型前缀(pointer) | R5-类成员类型前缀(string) | R5s-结构体字段类型前缀(HObject) | R5s-结构体字段类型前缀(HTuple) | R5s-结构体字段类型前缀(container) | R5s-结构体字段类型前缀(double) | R5s-结构体字段类型前缀(int) | R5s-结构体字段类型前缀(pointer) | R7-静态变量缺 s_ | R8-纯英文注释 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 00工程底座 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 1 | 0 | 4 |
| 01视觉内核 | 2 | 115 | 0 | 18 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 2 | 0 | 17 | 1 | 2 | 22 | 1 | 69 |
| 02引擎 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 1 |
| 03相机 | 0 | 3 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 4 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 4 |
| 04通信 | 2 | 5 | 0 | 0 | 0 | 0 | 0 | 3 | 0 | 0 | 0 | 0 | 0 | 3 | 0 | 0 | 0 | 0 | 22 |
| 05主从 | 2 | 2 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 3 |
| 06检测工具 | 4 | 17 | 0 | 2 | 0 | 1 | 3 | 2 | 2 | 0 | 0 | 1 | 2 | 6 | 0 | 0 | 0 | 0 | 34 |
| 07适配层 | 0 | 13 | 0 | 2 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 4 | 0 | 1 | 0 | 1 | 9 |
| 08权限 | 0 | 1 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| 09界面 | 0 | 169 | 4 | 26 | 1 | 0 | 0 | 1 | 0 | 1 | 1 | 0 | 0 | 2 | 0 | 4 | 8 | 0 | 71 |
| 10应用 | 11 | 59 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 2 | 0 | 0 | 8 | 0 | 26 |
| 11宿主 | 65 | 3 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 1 | 0 | 0 | 0 | 0 | 0 |
| 12通讯插件 | 0 | 22 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 3 | 0 | 8 |

## 各规则最多的文件（生产，前 8）

**R1-块注释**：src/11宿主/quartz_host.h（63）；src/10应用/LinkAssembler.cpp（5）；src/04通信/IProtocol.h（2）；src/10应用/StationRename.cpp（2）；src/10应用/main.cpp（2）；src/11宿主/HostApi.cpp（2）；src/01视觉内核/RecipeDoc.cpp（1）；src/01视觉内核/Solution.cpp（1）

**R2-行尾注释前不足两空格**：src/09界面/运行画面/RunWindow.h（12）；src/10应用/main.cpp（9）；src/09界面/对位页/AlignWindow.cpp（8）；src/09界面/模板制作/TemplatePageController.h（8）；src/09界面/编辑器/FlowEditController.cpp（8）；src/09界面/对位页/AlignPageModel.cpp（7）；src/01视觉内核/对位/引擎/AlignEngine.h（6）；src/09界面/对位页/BvTemplateEdit.cpp（6）

**R3-日期后缺 ZJH**：src/09界面/工具流程/ToolFlowGeometry.cpp（2）；src/09界面/编辑器/FlowCanvas.cpp（1）；src/09界面/节点设置/NodeSetupController.cpp（1）；src/10应用/AssemblerPositionPort.cpp（1）

**R4-类成员缺 m_**：src/01视觉内核/Solution.h（13）；src/09界面/工具流程/ToolWorkspace.cpp（4）；src/01视觉内核/Flow.h（3）；src/01视觉内核/RecipeManager.h（1）；src/01视觉内核/运行时/LineRuntime.h（1）；src/06检测工具/00公共/BvFineModel.h（1）；src/06检测工具/00公共/BvRoughModel.h（1）；src/07适配层/AsmTuneJob.h（1）

**R4-类静态成员缺 s_**：src/09界面/编辑器/FlowCanvas.h（1）

**R5-类成员类型前缀(HObject)**：src/06检测工具/02形状匹配/ShapeMatchTool.h（1）

**R5-类成员类型前缀(HTuple)**：src/06检测工具/00公共/DlPackage.h（1）；src/06检测工具/16OCR/OcrDeep.h（1）；src/06检测工具/25找顶点/FindCornerAiEdge.h（1）

**R5-类成员类型前缀(container)**：src/04通信/CommMonitor.h（1）；src/04通信/CommPool.h（1）；src/04通信/RegisterImage.h（1）；src/06检测工具/02形状匹配/ShapeMatchTool.h（1）；src/06检测工具/06判定/JudgeParams.h（1）；src/09界面/装配/AsmDashboard.cpp（1）

**R5-类成员类型前缀(double)**：src/06检测工具/37图像变换/ImageTransformParams.h（2）

**R5-类成员类型前缀(pointer)**：src/03相机/AcquisitionWorker.h（1）；src/03相机/IoDevice.h（1）；src/03相机/MotionDevice.h（1）；src/03相机/PluginCamera.h（1）；src/09界面/装配/AsmWizardPage.h（1）

**R5-类成员类型前缀(string)**：src/09界面/工具流程/ToolWorkspace.cpp（1）；src/12通讯插件/CommPluginKit.h（1）

**R5s-结构体字段类型前缀(HObject)**：src/01视觉内核/取样/TouchInternal.h（1）；src/01视觉内核/取样/TouchSample.cpp（1）；src/06检测工具/02形状匹配/ShapeMatchTool.h（1）

**R5s-结构体字段类型前缀(HTuple)**：src/06检测工具/00公共/DlNode.h（1）；src/06检测工具/00公共/DlPackage.h（1）

**R5s-结构体字段类型前缀(container)**：src/01视觉内核/RuntimeStats.h（5）；src/01视觉内核/DisplayPack.h（3）；src/01视觉内核/对位/协议/BvLink.h（3）；src/06检测工具/48粗定位/BvRoughLocateTool.h（3）；src/01视觉内核/FlowEngine.h（2）；src/04通信/MasterChannel.cpp（2）；src/07适配层/LocalFlowRunner.h（2）；src/10应用/存储/RecordStore.h（2）

**R5s-结构体字段类型前缀(double)**：src/01视觉内核/CalibCodedBoard.cpp（1）

**R5s-结构体字段类型前缀(int)**：src/01视觉内核/abi/Expr.cpp（2）；src/07适配层/ImageSetStats.h（1）；src/09界面/统计/SpcGroups.h（1）；src/09界面/节点设置/JudgeMath.h（1）；src/09界面/运行画面/CheckItemRows.h（1）；src/09界面/运行画面/LimitSheet.h（1）

**R5s-结构体字段类型前缀(pointer)**：src/01视觉内核/对位/导入/BvImportJobs.cpp（7）；src/09界面/布局/UiCatalog.h（4）；src/01视觉内核/NodeRefCheck.cpp（3）；src/10应用/AlignImport.cpp（3）；src/01视觉内核/对位/导入/BvImportSystem.cpp（2）；src/01视觉内核/对位/导入/BvImportWorkstation.cpp（2）；src/09界面/模板制作/TemplateParamRows.cpp（2）；src/10应用/存储/RecordStore.cpp（2）

**R7-静态变量缺 s_**：src/01视觉内核/装配/AsmRuntime.cpp（1）；src/07适配层/TemplateEval.cpp（1）

**R8-纯英文注释**：src/04通信/CommConfig.h（18）；src/01视觉内核/对位/配置/AlignConfig.h（10）；src/06检测工具/00公共/BvFineModel.h（5）；src/01视觉内核/对位/数学/AlignCalib.cpp（4）；src/06检测工具/48粗定位/BvRoughLocateTool.cpp（4）；src/09界面/装配/AsmWizardPage.cpp（4）；src/04通信/SerialTransport.h（3）；src/06检测工具/48粗定位/BvFineStage.cpp（3）

