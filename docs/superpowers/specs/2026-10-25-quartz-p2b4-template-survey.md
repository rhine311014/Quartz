# P2-b4 模板与框的写入路径摸底（10-25 15:5x 只读核查；路径相对 src）

FEC = 09界面/编辑器/FlowEditController.cpp；NSC = 09界面/节点设置/NodeSetupController.cpp；TPC = 09界面/模板制作/TemplatePageController.cpp；
BTE = 09界面/对位页/BvTemplateEdit.cpp；MAIN = 10应用/main.cpp；RW = 09界面/运行画面/RunWindow.cpp。行号是 10-25 的。

## 0. 还接着的入口
- 节点设置窗口**还没退役**（MAIN:609 建；退役在 P2-h 计划里）。调机态里能开它的：图集双击（MAIN:795-814，任何态）；顶栏「模板设置」在接了模板页时藏起来（TopBar.cpp:703-718）。
- 调机态的框 / 训练 / 掩模在主界面编辑器就地做：FEC 自带一份 NSC（FEC:635）；模板 / BV 节点的训练、掩模按钮与模型框走模板页（RW:2289 wireTemplateRouting → FEC:3572 / 4286），模板页对不上节点或 BV 开了取图变换时才留在就地。

## 1. 方案 G 框（就地，FEC）
- 入口：框工具栏 → onRoiToolClicked FEC:1015 → startRoiDraw :1140（锁画布 :1143）；属性面板「在图上编辑」→ beginInlineRoiEdit :1055。
- 落定：松手 roiDrawn FEC:680、停手 / 松手 roiLiveChanged(bSettled) :674、数值框 :696 → commitRoiLive :1157 → NSC::commitRoi :430。
- 写什么：模板节点画 modelRoi 且参考图对不上 → saveWorkingImageAsReference NSC:139：**原地覆盖 `<配方>/<前缀>/<工位>/<节点><tpl>.ref.png`**（:193；BV 内容命名 :183）、setParam refImage（:209）；再经 PropertyPanel::applyRoi :333 → commitFromEditor :783 → setParam(键) → paramCommitted :853；syncInlineEdits FEC:4002 写 `templates`（syncTemplateList :1291）与 BV 镜像。「取消」onRoiCancelClicked :1197 按 varBefore 写回。
- 撤销现状：paramCommitted → FEC:738-751 → recordApplied（键 工位/节点/键，1 s 合并——停手也算一次，不是「松手一条」）；ref.png 字节没快照；syncTemplateList、形状枚举切换（FEC:1044）落在登记之后 / 之外 → 下一次撤销当栈外写入清栈；BV 按品种模板键只认得（FEC:745）。

## 2. 就地训练 / 掩模 / 杂点（FEC → NSC）
- 训练：onPropButton FEC:3569 → trainInline :1300 → NSC::trainCurrentNode :94：原地覆盖 .ref.png → setParam refImage :209 → setParam trainRequest+1 :236 → syncInlineEdits → paramCommitted(…, "") :1336 → runLocal（异步本地跑）。不登记、不认得。
- 掩模 / 杂点：beginInlineRegion :1346 → NSC::beginRegionSession :594（笔画撤销在 RegionEditSession 里）；「完成」NSC::onRegionFinish :765：非空 → **原地覆盖 `<节点><tpl>.mask.hobj` / `.clutter.hobj`**（:854，或内容命名 :846）→ setParam maskFile / clutterFile :860；空 → setParam 置空 :827 + **QFile::remove** :832；再 bumpTrainRequest :870 → regionSessionFinished → FEC:1374（同步、paramCommitted、runLocal）。不登记。
- 重建：ShapeMatch 见 trainRequest 变了就重建（ShapeMatchTool.cpp:1173），在工位线程原地写 `<stem>.gshm / .contours.hobj / .model.json`；摘要只算参数（trainRequest 在内），不算图像内容。

## 3. 老节点设置窗口
- NodeSetupWindow runAction :781（训练 :815、区域 :783），自己一份 NSC（:401）、面板提交（:483）、「取消」按参数快照回滚（:2405）；paramCommitted → MAIN:1056-1060 只刷新。不登记。

## 4. 模板页 TPC（都不登记）
- 只改草稿：onRoiDrawn :425、onMaskFinished / onClutterFinished :433/:448、onOriginClicked :463（BV 即时键经 writeEntryLive :477 写三个键）、setDraftModelParam :494。
- 训练 :526（异步）：IO 线程（:601）按新名写候选（`<节点>[.tpl].v<N>-<时间>.ref.png` + .mask.hobj / .clutter.hobj / .ncm / .dfm，TemplateCandidate.cpp:181-227；BV 内容命名）→ onCandidateWritten :685 → 回测 → onBacktestFinished :812（**做完点**）：过了 → 旧版本补登 :863、writeEntryModel :869（TemplateAccess.cpp:170：setParams 模型键 / templates；BV 按品种 selectTarget → setParams → mirror 写 products / editSlot）、paramsWritten :873、追加版本 :883、setLastBacktest :884、trainFinished :891。版本清单 `<配方>/<前缀>/<工位>/versions/<fileKey>.json`（QSaveFile），在线版本按参数比出来。代数 m_nGeneration（reset :165、核 :816）、bDiscarded、stop :777、m_nEvalToken。
- revertTo :895：异步评估 → finishRevert :965（核取消 / 代数）→ writeEntryModel :985（不加版本）→ revertFinished。
- 同步写：setLive :1022（writeEntryLive :237）、copyToProducts :1041、splitByProduct :1161（products + editSlot）、addTemplate :1179 / removeTemplate :1204（TemplateAccess :341 / :316）、counterAction :1245（计数 +1）。saveImageToTrainFolder :1254 只往训练图目录新写一张图。
- 刷新：paramsWritten → MAIN:885-888、RW:2039-2041。

## 5. BV 模板编辑
- 存在 BvRoughLocate 节点参数里：`products`（品种 → 模板 0 + candidates 1..4）、`editSlot`（"k/j"）、顶层模板键（编辑缓冲）；文件内容命名、不覆盖。
- 写的地方：BTE writeParam :716 / writeProducts :719 / loadTarget :764 / mirror :793 / syncTransfer :1186（同伴节点）；工具栏 FEC:4444-4554（选目标、新建、清槽、删品种、精调值）；**refreshBvBarState(bSyncFlat) FEC:4362：光是选中节点就写**；TPC；PLC 品种操作 MAIN:2290。
- 只认得的：FEC:744-746（面板提交按品种节点的模板键）、FEC:4056（推迟的镜像到点，债记在 m_mapBvDebts，引擎忙时 100 ms 轮询）。工作区改动走 LiveParamsCommand，fnWrite → afterParamWritten :869 重镜像。

## 6. 向导
- fnMarkTrained（MAIN:2186）只读。fnAutoTune（MAIN:2229）：AsmTuneJob 异步 → finish（AsmTuneJob.cpp:82）→ asmAutoTune → setParams（AsmAutoTune.cpp:118，卡尺 / 圆 / 直线参数，不是模板），只靠 busy() 拦——归 b5。

## 7. 「框选中 Ctrl+Z 先收框」
- 现在：会话闸 MAIN:2892 → editor.undoAllowed FEC:1510：画布 selectionLocked() 就拒（lockEditorUiForRoi :1080，startRoiDraw / NSC enterRoiUi :317 设）。
- 编辑器侧状态：m_roiLive（FEC.h:624：bActive / bDrawing / bCommitted / varBefore / nTplIndex）、m_pSetup->regionSessionActive()、imageBusy()。收框：wrapUpActiveRoi :1181（画着 = cancelRoiDraw + finishRoiLive；手柄在 = 完成）、onRoiCancelClicked :1197（按 varBefore 写回）、cancelImageEdits :952；区域：NSC onRegionCancel / cancelAll。
- 模板页不拦：pView->roiDrawing() / roiEditing() / m_session，收框 TemplatePage::endRoiUi :837 / endRegionSession。此刻在模板页画着框按 Ctrl+Z（全窗口快捷键 RW:1861）会撤掉不相干的一步。

## 8. 用例
- TestTemplatePageController（训练 / 回退 / 多模板 / 按品种拆分、代数、停、拷贝、写盘竞态；口子 setWriteDelayForTest / setWriteFaultForTest / candidateLandedForTest / queuedBacktestForTest）；TestNodeSetupController（训练链、画区域即训练、内容命名）；TestBvTemplateEdit / TestBvTemplateUi（推迟写回、债）；TestAsmUi 场景 tplpage / tplentry / tpltouch / tplstatus；TestUiDesignerUi undo / undocmds / undostations / undorecipes。就地 G 框没有端到端界面用例（TestToolFlowUi:1283 只到取消）。

## 9. 风险
1. 还原次序撞工位线程：快照命令先套参数（热更新排队，可能当场开始重训）再写文件（UndoSession.cpp:77-79），重训可能读到还没还原的 .ref.png / .hobj；写文件也没拿 AssetLock。
2. 原地覆盖的文件没有快照：.ref.png、.mask.hobj、.clutter.hobj（派生的 .gshm / .contours.hobj / .model.json 靠 trainRequest 变化重建）。
3. 一步多个文件（参考图 + 掩模、候选一套）；「完成」删掉掩模要记「原来在」。
4. 异步做完点不过闸：模板页训练 / 回退、自动调参、runLocal——回测中撤销，旧参数上训出来的结果之后落下。
5. 栈外写入清栈：就地训练、区域「完成」、登记之后的 syncTemplateList、形状切换、BV 工具栏、**选中节点时的 BV 平铺同步**、模板页、节点设置窗口、自动调参。
6. 版本清单只追加；在线版本按参数比，只撤参数仍自洽；候选文件不能删（重做要）。
7. BV 推迟镜像：缓冲改了、products 还没写的那一下撤销，FEC:4056 之后认下一个已经撤掉的样子。
8. 1 s 合并 ≠ 松手一条：停手也算落定，慢拖成几步、两次快松手合成一步。
