# P2-b 撤销栈摸底（10-25 00:07 只读核查；路径相对 src）

缩写：FEC = 09界面/编辑器/FlowEditController.cpp；FCM = 09界面/编辑器/FlowCanvasModel.h/.cpp；FCmd = 09界面/编辑器/FlowCommands.h；RW = 09界面/运行画面/RunWindow.cpp；
MAIN = 10应用/main.cpp；SE = 10应用/StationEdit.cpp；SOL = 01视觉内核/Solution.h/.cpp；RM = 01视觉内核/RecipeManager.cpp；DW = 09界面/设备页/DeviceWindow.cpp；
TPC = 09界面/模板制作/TemplatePageController.cpp；NSC = 09界面/节点设置/NodeSetupController.cpp；APM = 09界面/对位页/AlignPageModel.cpp；LR = 01视觉内核/运行时/LineRuntime.cpp

## A. 现有撤销机制

| 机制 | 位置 | 范围 | 清空点 / 说明 |
|---|---|---|---|
| 流程编辑器 QUndoStack `m_undo` | FCM.h:184-186、223；归 FEC 的 `m_model`（FlowEditController.h:481），全程序一个 editor（MAIN:594） | 当前工位草稿 | 只在 `FlowCanvasModel::load()` 清（FCM.cpp:135）；`markApplied` 不清（FCM.cpp:240）。load 由 loadStation（FEC:2311/2315）调：换工位 / 同工位草稿干净（FEC:2093-2097）、onStationChanged（2369/2395）、reloadStationForNewSolution（2424，来自 RW syncFlowEditorStation 强制重读 RW:2091，再往上 rebuildForNewSolution RW:646——recipeChanged RW:856、reloadStations RW:4095〔加 / 删 / 改名工位、改位置表 / 卡槽、装配向导、BV 导入〕、构造 RW:632）；丢弃草稿（FEC:2445）、关窗丢弃（FEC:3621）。登录 / 注销不清（FCM.h:27-38） |
| 草稿命令 | FCmd（加 / 删 / 移 / 连 / 断 / 群组 / 分支 / 改名 / 参数 / 输入图 / 停用 / 布局） | 只改草稿 | scheduleSync 0 ms 合并 → applyTopology（FEC:3031）：结构变了 replaceFlow（3072），只挪位置 replaceLayout（3040） |
| 直写方案的命令 | LiveParamsCommand（FCmd:256）、LiveExposesCommand（FCmd:295） | 闭包调 setParam / setParams / setNodeExposes | 「后写者胜」：方案里的值已被别处改过就不还原。**闭包执行时读 m_strStation**（FEC:1446-1462、1547-1600、2662-2681）——换工位后撤销会写到当时的工位 |
| 宏 / 失败回退 | 宏：FlowCanvas.cpp:583/642/745/1151/1215/1499/1582/1626；FlowClipboard.cpp:83；FEC 1617/1683/1750/1961/1998 | — | 失败 undo() + dropRedoTail()（FEC:2894）；开放项被拒 2686；取样回旧 index 4839-4851；骨架向导没包宏（FEC:245）。全库无 mergeWith / id() / setUndoLimit / cleanChanged |
| 快捷键 / 按钮 | EditorKeys.h:38-39（Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z）；画布 FEC:491-500、ToolFlowView.cpp:535、ToolWorkspace.cpp:478 → undoRedo（FEC:1496） | — | 没有工具栏按钮；提示里写「Ctrl+Z 可撤」（FEC:1482/1977/2014）；setHintAction（EditorToolBar.cpp:343）已有；框选锁定时拒撤（FEC:1497） |
| 不进栈的「已应用」写入 | 右栏 PropertyPanel 提交（FEC:735 → PropertyModel.cpp:246 setParam） | — | 不进栈；工作区改参 setParamValue（FEC:2843）、粘贴（1463）、取样 / 调优（4715）、开放项进栈 |
| UiEditSession | 09界面/布局/UiEditSession.h:8-30、119-152 | 界面设计文档整份快照、≤1000 步 | 每次开页新建（UiDesignerPage.cpp:377）、关页即丢（402） |
| RegionEditSession | 编辑器/RegionEditSession.h:44；NSC:753；TemplatePage.cpp:340 | 掩模会话内逐笔 | 会话结束即无 |
| ParamSnapshots | 节点设置/ParamSnapshots.h:45；NodeSetupWindow.cpp:548/679/2405/2426/2436 | 设置窗口「取消」 | 只退参数，文件不退 |
| LimitSheetPanel「撤回本页改动」 | LimitSheetPanel.cpp:257/286 | 逐键退回第一次改之前 | 换工位、换型清（RW:675） |
| 模板版本 revertTo | TPC:895-996；TemplateVersions.h:6 | 盘上持久，按条目 | tplCtl.reset 作废（MAIN:1838/2692） |
| 事务式回滚 | RM:554/622（换型失败）；SE:142、169-195（改名失败）；SE:93-95；DW:645-668 BindUndo；APM:500 revertStructure | 只在失败时 | — |

## B. 改调机状态的入口

- 工位：加 RW:1046 → MAIN:2633 → SE:78 → SOL:919 addStation / AssemblyAssembler.cpp:672 createAssembly（还往 cameras 插相机 SE:86）；删 RW:1080 → MAIN:2638 → SE:99 → SOL:944（removeStation 能交回工位与下标，SE:119 传了 nullptr；purgeStationKeys SE:217 改写盘上同流程其它配方）；改名 RW:1121 → MAIN:2651 → SE:134（盘上搬一堆）。都走 fnReassemble（MAIN:2625）→ reloadStations → 编辑器栈被清。不可撤。
- 方案 / 配方：新建方案 RW:890 → writeNewSolution → openPath（RW:918 注释「撤销也在这一侧记」，属换方案应清栈）；新建配方 RW:954 → saveAsRecipe（RM:257）→ openPath（RW:995）；切配方 RW:740 → switchTo（RM:808）→ switchToPath（RM:491：脏则存 → 读临时 → 预检 → 停线 → `m_solution = std::move(loaded)` RM:567 → build → start，失败回滚 RM:622）→ recipeChanged；PLC 远程换型也走 switchTo（MAIN:2574）。配方管理删除 / 改名 RM:425/454 纯文件。
- 相机 / 触发：相机参数 DW:511 flushFeatureEdits（即时参数 fnApplyLive MAIN:1717 + setCameraFeature SOL:592；结构参数停手 1.5 s → fnRebuild MAIN:1730）；绑定 / 触发 / IO / 输出 DW:879 → StationBindingModel.cpp:95-125 → 重装；加相机 DW:606 → addCamera SOL:1177；采集序列导入 DW:1568。都不可撤、无合并。
- 通讯 / PLC：通讯插件实例 CommPage.cpp:823/1012/1035 → DeviceCommHooks.cpp:159/195/234 → CommPluginHost.cpp:685/724/772 → saveConfig（645）写整机 config/comm_plugins.json，不碰方案、不重装；产线控制块 / IO 控制线配置界面只读；Solution::comm 无写入口；PLC 写表 / 发送模板是节点参数。
- 模板训练：模板页 TPC:526 train（候选文件按新名写、不覆盖；回测通过 TPC:812 追加版本清单、writeEntryModel TemplateAccess.cpp:170 内部 setParam(s)）；setLive 1022、copyToProducts 1041、splitByProduct 1161、addTemplate 1179、removeTemplate 1204、counterAction 1245、saveImageToTrainFolder 1254。节点设置训练 NSC:94 → **固定名原地覆盖 <节点>.ref.png**（NSC:193）→ setParam refImage（209）+ trainRequest（236）；区域「完成」原地写 / 删 .hobj（NSC:832/854/860）。BV 模板编辑 BvTemplateEdit.cpp:716/764/1186；向导 fnMarkTrained（MAIN:2182）、fnAutoTune（MAIN:2225）。都不进栈。
- 方案 G 图上画框：FEC:1126/1143 → NSC:430 commitRoi → PropertyPanel::applyRoi（333）→ setParam（画模型框顺带存参考图）。不进栈。
- 装配：拍照位置表停手 800 ms（AsmPositionTable.cpp:27/116-119/317）→ AsmStageBoard.cpp:419 → MAIN:1976 → AsmTrunk.cpp:406 applyPositionTable → 重装 → reloadStations；卡槽 AsmStageBoard.cpp:917 → MAIN:1992；向导 AsmWizardPage.cpp:43/1996-2001 → MAIN:2064/2072/2080；运行时数据（引擎变量，落盘不进方案）MAIN:2006/2015/2037/2046；fnSetMachine 2030、fnImportDxf 2033 写方案。不可撤。
- 标定：标定向导 MAIN:1682-1707（CalibWizard.cpp:475 原地替换 <工位>.calib.json → setStationCalibration SOL:423 → 重装）；对位 / 装配标定写 AlignDataStore（recipes/align/…）；APM:731 setProductValue。不可撤。
- 对位结构：APM:299/323/371/413/451 → 停手 1.5 s → APM:507 applyStructure（`pSol->align = joNew` 532 → fnRebuild 552）；BV 导入 APM:831 → 重装 → reloadStations（MAIN:1847）。不可撤。
- 节点参数不进栈的：右栏面板、节点设置窗口、setNodeExtra outputs（NodeSetupWindow.cpp:290）、判定总表（RW:306）、上下限对话框（RW:4217）、生产态开放项控件（RW:3015）。
- 设计说不进栈的（现在也不进）：选中、切页、生产 / 调机切换（AppMode.cpp:31）、生产出件、wsTabs（SOL.cpp:446 / FEC:2947）。

## 其它

- 换型时方案整个 move 赋值（RM:567），连 std::function 回调一起换掉：paramChanged / paramsChanged / exposesChanged 由 bindSolution 重挂（SolutionAssembler.cpp:686-712），**setFlowChanged 只在 MAIN:1083 挂过一次——疑似第一次换型后就空了**。快照还原不能「整对象赋一个新构造的 Solution」。
- Solution 是值类型、toJson / fromJson 对称（RM:554/627 已拿它回滚）；fromJson 清脏，还原后要 markDirty；还原写成 `Solution tmp = live; tmp.fromJson(snap); live = std::move(tmp)` 回调不丢。
- 快照代价：样例方案 1–36 KB，toJson + fromJson 估毫秒级（没实测）；每步存紧凑字节，200 步几 MB。快照盖不住盘上的：资产、calib.json、兄弟配方文件、AlignDataStore、comm_plugins.json、存图配置、布局文件。
- 重装：编辑器 applyTopology → replaceFlow → m_bRebuildPending → 在跑时停手 1.5 s、停着时等「启动」（FEC:3103-3125）→ fnApplyTopology（MAIN:1003）→ LR:978 reassemble；参数热更新不重装；工位 / 装配 StationEditHooks / AsmTableApplyHooks 的 fnReassemble 再 fnAfter → reloadStations；策略表 10应用/LineSteps.h:58-69；reassemble 忙时拒、停机或配方已卸载时不装直接成功、受 PLC 控制没接管记欠装返回失败、单次运行中记欠装（LR:980-1013）。

## 摸底给的建议（供设计取舍）

1. 栈搬出编辑器：SolutionUndoSession（QUndoStack）由组合根 / RunWindow 持有；删 FCM.cpp:135 的 clear；FlowCanvasModel::pushCommand 转发到会话栈；rebuildForNewSolution / reloadStations 不清栈；只在换方案时清。
2. 多数动作用快照命令（改前 / 改后两份方案 JSON）；还原时只有参数不同就逐节点热更新，结构变了全量重装（保持原运行态）再 reloadStations。
3. 编辑器的步改成按工位的快照，或至少让闭包推命令时记下工位名。
4. 盘上副作用：文件快照（calib.json、ref.png、.hobj、兄弟配方、comm_plugins.json）或反向操作（改名反改、切配方切回、新建配方切回）。
5. 合并：滑条停手合一条（新加 mergeWith 或沿用防抖）；失败的宏统一 dropRedoTail。

风险：不进栈的写入打断栈的线性（快照会把它们悄悄撤掉）→ 方案修订号 / 改后快照核对，对不上拒撤；撤销本身要重装（PLC 控制记欠装、产线忙被拒，要如实提示且不弄乱栈）；模态框嵌套事件循环插命令；模板训练异步（等回测结束再推、核代数）；换型 move 赋值丢回调。
