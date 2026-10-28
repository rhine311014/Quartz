# P2-b3 设备窗口改动路径摸底（10-25 12:05 只读核查；路径相对 src）

DW = 09界面/设备页/DeviceWindow.cpp；SOL = 01视觉内核/Solution.cpp；MAIN = 10应用/main.cpp。结论：设备窗口完全不经过 UndoSession；能下手的是窗口里直接写方案的几处函数与 main 装 devHooks 那一段。

## 1. 相机参数
- 编辑器（DW:76-110 makeFeatureEditor）：QSpinBox / QDoubleSpinBox / QComboBox / QLineEdit；数值框 setKeyboardTracking(false)，拖箭头、滚轮仍连续发 valueChanged。
- 接线（DW:464-474）：valueChanged → onFeatureEdited(i,false)；editingFinished、下拉 currentIndexChanged → onFeatureEdited(i,true)。onFeatureEdited（DW:505）记 m_setFeatDirty，bNow 当场 flush，否则重启 m_pFeatTimer（单发 300 ms）。
- flushFeatureEdits（DW:511-588）：按 planFeatureEdit（DeviceFeatureModel.h:59）分 Invalid / NoChange / Live / PlanOnly / Structural。Live：先 m_hooks.fnApplyLive（DW:550），相机拒收就退回 m_mapInitial、方案不动；成了再 m_solution.setCameraFeature（DW:557），之后 fnFeatureInfo 回读。PlanOnly / Structural 只写方案；Structural 记 m_lstStructPending、启动 m_pStructTimer（单发 1500 ms）。有改动 emit solutionEdited()。
- flushStructural（DW:590-604）→ rebuildNow（DW:1667）→ rebuildWith（DW:1671：stopPreviewIfAny → m_hooks.fnRebuild）。
- 顺带 flush：onCameraSelected（DW:416）、closeEvent（DW:275-279）、「读取相机」（DW:344）。refresh()（DW:246）→ rebuildFeatureTable 在 DW:427 直接清 m_setFeatDirty（防抖中的改动丢掉）。
- Solution::setCameraFeature（SOL:592-607）：写 cameras.<cam>.features.<key>（文本）；没变返回真不置脏；变了置脏、审计。
- 硬件下发（MAIN:1721-1726 devHooks.fnApplyLive）：assembler.setCameraFeature（SolutionAssembler.cpp:1459：锁内 ICamera::setFeature、rememberFeature 回放副本、更新 m_mapRuntime spec；结构键 / 触发键拒）+ alignAsm.noteCameraFeature。在线写入口只有 fnApplyLive；结构参数只能 fnRebuild。
- structureJsonOf（SOL:986）不抠 cameras 段：快照撤销改了 cameras 段判结构、走全量重装。

## 2. 工位绑定 / 触发 / IO / 输出
- 防抖：表格改动重启 m_pStationTimer（单发 1500 ms）→ onApplyStations（DW:879-918）→ applyBindingRows（StationBindingModel.cpp:61-130：副本上改、往返、bindingProblem 不过不动；通过后 setStationCameras / setStationTrigger / setCameraTriggerLine / setStationIoTrigger / setStationOutputs，各自置脏审计）→ solutionEdited → rebuildNow。
- fnRebuild（MAIN:1734-1738）：lineRt.reassemble(..., ReassemblePath::DeviceRebuild, bRunAfter)。
- BindUndo（StationBindingModel.h:67-71）只是「加相机后重装失败」的一次性回滚（bindCameraToStation / undoBindCamera）。

## 3. 加相机
- onAddFoundCamera（DW:606-685）：freeCameraName → addCamera（SOL:1342-1354）→ solutionEdited → QInputDialog 问绑哪个工位 → 绑定 + 重装 + 失败回滚（相机留在方案里）。没有删相机 / 改相机名。

## 4. 采集序列导入（DW:1568-1656 importAcqFile；用例口子 importAcqFileForTest DW:1564）
- 预检引用（acqSequenceUsers / fnAsmBusy / acqImportProblems）→ 记 jvOld → importAcqSequence（AcqSequenceListModel.cpp:84-105：acquisition.sequences.<name> 整段换、markDirty、审计）→ 被引用才 rebuildWith，失败退回 jvOld 再重装。不写别的文件。

## 5. 通讯插件实例
- CommPage.cpp:823 fnUpdate / :1012 fnRemove / :1035 fnAdd（另有 fnStart / fnStop）→ DeviceCommHooks.cpp :159 / :195 / :234 → CommPluginHost.cpp addInstance / updateInstance（运行中的先停、改完照原样起）/ removeInstance / setInstanceEnabled；每次 save → saveConfig（config/comm_plugins.json，QSaveFile）。不碰方案、不重装。
- setConfig（CommPluginHost.cpp:632）整表换（先停全部、不自动起、不存盘）；loadConfig(path)；parseCommPluginsConfig（CommPluginModel.h:62）。
- 防抖 m_pApplyTimer → applyNow（运行中 1500 ms、停着 300 ms）。

## 6. 其它
- IO 页写 / 灯、运动页点动 / 停止 / 复位、预览：只动设备、记审计，不碰方案与文件。

## 7. 接线
- MAIN:597 UndoSession；MAIN:1717-1789 devHooks（installIoHooks / installMotionHooks / installCommHooks）；MAIN:1790 DeviceWindow deviceWin(solution, devHooks, &deviceBridge)；solutionEdited → editor / window.refreshParams（1797）；会话接线在 2886 起（deviceWin 构造之后）。DeviceHooks 在 DeviceWindow.h:80-110，CommHooks 在 CommUiTypes.h:105-119。

## 8. 用例
- 纯逻辑：TestDeviceModels（applyBindingRows / bindCameraToStation / undoBindCamera / planFeatureEdit）、TestDeviceConfig（setCameraFeature / addCamera / 各写回接口）、TestDeviceCommHooks（HooksRig：临时目录、CommPluginHost、loadConfig、installCommHooks）。
- 带窗口的子进程场景在 TestAsmUi.cpp（runAsmUiChildProcess / --asm-ui-child）：acqimport（scenarioAcqImport，假 fnRebuild）、devicemotion、devicecomm（假插件 fakeui）。
- 没有用例用假相机驱动 DeviceWindow 的相机页（fnFeatureInfo / fnApplyLive 没接过）；装配层参照 TestSolutionAssembler.cpp:565-582（Fake 品牌相机）。
