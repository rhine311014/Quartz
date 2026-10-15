# Q3「A 面」代码摸底（2026-10-11，只读）

> 子代理（Explore，very thorough）在工作树 `q3-a-face`（HEAD `e23f4cd` = Q2e 合并后的 main）上交回的原文，行号以该提交为准。
> 用途：Q3 设计（生产态装配对位看板、生产时就地改模板、纯检测模板状态、金标巡检按钮）的事实依据。

## 1. 生产态的界面怎么摆

### 1.1 整体结构
- 中央区是一个 12×8 的 `QGridLayout`（`m_pPanelHost` / `m_pPanelGrid`），生产、调机两态共用。切态时只做 `removeWidget + hide` 再 `addWidget`，不换父（RunWindow.cpp:246-270，RunWindow.h:453-460）。
- 网格以外：TopBar 固定高 44（RunWindow.cpp:110-111）；主从横栏 `LinkStatusStrip` 不进网格（283-287）；StatusFooter 固定高 32（272-273）；窗口初始尺寸 1600×900（102）。
- `applyPanels()`（RunWindow.cpp:1366-1477）：先把 `vecAll` 名单里的部件全部摘下藏起（1372-1386），控件实例也一样（1387）；调机态用固定排法（1389-1467）；**生产态分支 1469-1476**：遍历 `m_screenLayout.panels()`，跳过 `!bVisible`；实例 id 走 `boundWidget(p)`，其余走 `panelWidget(p.strId)`；空就跳过；否则 `addWidget(w, nRow, nCol, nRowSpan, nColSpan)` 再 `show()`。

### 1.2 布局数据结构
- 网格 `kLayoutCols=12`、`kLayoutRows=8`（ScreenLayout.h:44-45）；`PanelPlacement{strId, nCol, nRow, nColSpan, nRowSpan, bVisible, strKind, config}`（ScreenLayout.h:50-66）。
- 面板 id 表 `namespace PanelId`（ScreenLayout.h:70-87）：内建 `image`（工位网格）、`verdict`、`checks`、`stats`、`spc`、`props`、`rail`、`alarm`、`log`、`history`、`align`；多实例种类 `numeric`、`indicator`、`button`、`view`（id 形如 `numeric#3`）。
- 名字函数 `panelTitle`（ScreenLayout.cpp:34-49）、`panelTitleOf`（68-83）、`instanceKinds`（85-88）；`allPanelIds()` 只列 7 个、无调用方（ScreenLayout.h:102）。
- 摆放：`canPlace` 拒越界 / 零尺寸 / 与可见面板重叠，隐藏面板不占位（ScreenLayout.cpp:144-166）；`showAnywhere` 先原位、再同尺寸空地、再逐级缩小（278-308）；`addPanel` 只收实例种类（310-336）；`removePanel` 只能删实例（338-350）。
- 两套画面 `LayoutSet`：操作员看 Operator 套，工程师 / 管理员看 Engineer 套（LayoutSet.h:23-26，LayoutSet.cpp:13-16）；JSON `{"version":1,"operator":{…},"engineer":{…}}`（32-38）。

### 1.3 出厂布局
- `ScreenLayout::defaultLayout()`（ScreenLayout.cpp:97-128）：可见 rail(0,0,2×8)、image(2,0,7×8)、verdict(9,0,3×2)、checks(9,2,3×4)、stats(9,6,3×2)；隐藏 spc / props / alarm / log / align 都在 (9,6,3×2)，history 在 (9,4,3×4)。
- `LayoutSet` 构造时两套都取出厂布局（LayoutSet.cpp:22）；`RunWindow::m_screenLayout` 初值也是出厂布局（RunWindow.h:459）。

### 1.4 存在哪
- **随方案存**：`<方案>.layout.json`（LayoutSet.cpp:68-73），QSaveFile 原子写（96-112）；没有方案文件或方案还没有自己的画面时用 QSettings `ui/screenLayout`（AppSettings.cpp:13、94-102）。
- 读：开机 `loadLayoutSet`（main.cpp:2330-2342），每次 `recipeChanged` 再调（2374-2376）；读入校验不过整份回落出厂；**出厂有、文件没有的面板按出厂位置补进来且隐藏**（ScreenLayout.cpp:257-266）。
- 写：界面编辑器「确定」→ main.cpp `setLayoutSet` → 存到方案旁边；存不了改存全局设置（2395-2420）。
- 换人：`userChanged` → `applyRoleLayout`（RunWindow.cpp:137-142、1515-1521）。

### 1.5 `panelWidget(id)`
- RunWindow.cpp:979-994：image → m_pGrid，verdict → m_pVerdict，checks → m_pChecks，stats → m_pStats，spc → m_pSpcPanel，props → m_pProps（只读），rail / alarm / log / history / align → 各自成员；认不出返回 nullptr。
- 实例种类走 `boundWidget`（1523-1556），数据由 `feedBound` 喂（1558-1569），在 `feedTile` 第一句调用（2922）。

### 1.6 「界面」按钮
- 只在调机态显示（TopBar.cpp:203-206、546）；`guardSetupOnly("改界面")` + `require(EditLayout)` → `uiEditRequested`（RunWindow.cpp:311-315）；main.cpp 开模态 `LayoutEditor`（2397-2405）。
- 编辑器：切操作员 / 工程师画面、「从另一套复制」；「显示哪些面板」勾选走 `showAnywhere`；「添加控件…」只能加 4 种实例；「删除控件」只对实例；「恢复出厂布局」；拖块移动 / 改大小、吸格、被拒弹回说原因。**内建面板只能隐藏或勾出，不能删除，也不能在编辑器里新建。**

### 1.7 AlignStatusPanel（最近一次新增内建面板）的全部接入点

| 接入点 | 位置 |
|---|---|
| `PanelId::kAlign = "align"` | ScreenLayout.h:81 |
| 中文名「对位」 | ScreenLayout.cpp:45 |
| 出厂布局 (9,6,3×2, 隐藏) | ScreenLayout.cpp:124-125 |
| include / setter 声明 / 成员 | RunWindow.h:34、159-162、619 |
| 构造时 `new`（父对象 RunWindow） | RunWindow.cpp:154 |
| `panelWidget` 映射 | RunWindow.cpp:992 |
| `applyPanels` 摘下藏起名单（漏了会浮在窗口左上角） | RunWindow.cpp:1375 |
| setter 实现 | RunWindow.cpp:1003-1011 |
| 组合根注入 | main.cpp:1660、1911-1912 |
| CMake | 09界面/CMakeLists.txt:14、26-27、564 |
| 面板本体：上屏起 1 s 定时、下屏停；摘要用 ElidedChip | AlignStatusPanel.cpp:20-21、59-121 |
| 行文字纯函数与用例 | AlignStatusRows.h:28-35，TestAlignViews.cpp:305-374 |

- 面板部件本身没有界面子进程用例、没有生产态布局用例；数据只覆盖 BV 工位（AlignWiring.cpp:377-389），**不含 Q1 装配工位**。
- TestScreenLayout 用 `defaultLayout().panels().size()` 比对（147、160、167、202），第一条检查出厂布局合法（16-39）。

## 2. 生产态的图像格

- `rebuildForNewSolution` 收集所有 `strExecutor=="local"` 的工位，给 `m_pGrid->setStations` 与左栏（RunWindow.cpp:550-571），清掉 `m_mapLatest` / `m_mapCounter`（540-541）。`StationGrid::setStations` 先 `qDeleteAll` 旧格再建（StationGrid.cpp:63-96），之前的 view 指针全失效。
- 行列：0/1 → 1×1，2 → 1×2，3–4 → 2×2，5–6 → 2×3，≥7 → 3×3（GridShape.cpp:6-23）；9 格一页（StationPager.h:12）。
- 交互：单击切选中工位（RunWindow.cpp:321-325），双击放大 / 还原（328-330），右键只有「弹出到独立窗口」（StationTile.cpp:152-157）。
- 每格顶部 22 px 状态条：标题 **QLabel**「工位名 · 触发模式」（StationTile.cpp:38-42、98-100）、读数胶囊（45-54、159-171）、件号（56-58、102-106）、40×22 迷你判定块（60-63、191-213）；下面 `ImageViewPort`（HalconView 或 GlImageView，69-73），接口 10 个方法、**没有 ROI 编辑**（ImageViewPort.h:8-11、24-49）。**标题条上没有任何按钮**（StationTile.h:25-39）。
- 喂数：`onFlushed` 经 DisplayThrottle（每工位每秒最多 10 次，只留最新，main.cpp:655）→ `feedTile`（RunWindow.cpp:2921-2946）；SPC、历史、报警接桥的全量 `recordReady`（main.cpp:650-654、688、702）。
- 当前帧：`RunWindow::currentFrame(工位)` = 格子里此刻那一帧，可能为空（RunWindow.cpp:2373-2381）。
- **装配 / 位置 / 记录工位在生产网格里没有任何特殊处理**：都是普通 local 工位各占一格。装配工位自己那一格没有图（节拍帧无像素）、件号恒为「—」（RecordView 没有件号字段）、不产检查项；阶段板、工步追踪、检查器只在调机态（RunWindow.cpp:1777-1813）。对装配工位点「模板设置」被拒（1687-1692）。

## 3. 生产态里与模板有关的入口

- 顶栏「模板设置」两态都在（TopBar.cpp:225-231），TopBar.h:79-81：「生产态照旧只有「模板设置」（Q3 换成 A 面就地改）」。流程 `requestNodeSetup`（RunWindow.cpp:1675-1701）：没选节点只提示；装配工位拒；`require(EditParams)`；生产态问方案口令；审计「生产态打开模板设置」；main.cpp 开 NodeSetupWindow（独立窗口、改动直接热更新、**不写版本库**，q2c-rulings.md:396）。
- `TemplatePageController`（TemplatePageController.h:78-160）：清单（refresh / reset / entries / setProduct / select / pillOf）；图像 `setImageSource(Train / Current / LatestNg)`；草稿（模型框、掩模、负区域、原点）；**`train()`**（cpp:494-617：权限 → 造候选 → `fnRecentImages(工位, 20, false)` 去掉训练图本身（**20 写死**）→ 门限压到 `max(0.2, T/2)` → 作业线程回测）；**回测判据 BacktestJudge**：候选在训练图上必须找到、线上版本找得到的样本候选也必须找到（不许退步）（q2c design:92 解释了为什么不用「全部过门限」）；**生效** `onBacktestFinished`（645-726：首次登记 v1「原有」、一批写参数、审计、追加版本、写 lastBacktest；不过删候选、审计「重训未生效」）；**撤回** `revertTo`（728-829：核对文件与 MD5、评一遍训练图、写回参数、不新增版本）；信号 changed / imageReady / progress / message / trainFinished / revertFinished / solutionReset / paramsWritten。控制器**不查方案口令、不看 AppMode**。
- `TemplatePage::focusEntry`（TemplatePage.cpp:321-331）；`TemplateEntry` 列法（TemplateEntries.cpp:134-200）：装配工位一组「<工位> · 装配」，列每个位置工位里的 Mark（「<位置> · 目标/对象 · 点N」）、BV 粗定位按品种列模板 0 与候补、卡槽里要训练的节点；**品种表只取第一个装配工位的**。
- main.cpp 接 TemplatePageHooks（757-800）：`fnRecentImages` 同步 SQLite 查询；`fnCurrentFrame` → `window.currentFrame`；`fnPermitEdit` → `require(EditParams)`；`fnMakeEvaluator` → `LocalTemplateEvaluator`；`tplCtl` 栈上单例；`paramsWritten` 接重读；换型 `tplCtl.reset()`。
- **HANDOFF.md:97 原文**：「延到后面的两项：界面线程读大图（选中 / 换来源读图、候选编 PNG、撤回读训练图、查记录库）→ Q3（生产态就地改模板要复用这个控制器）；BV「精定位预览」→ 精定位调参那一段。」（q2c-rulings.md:49：20 MP 下选条目卡 0.2–0.5 s、用当前帧训练卡 1–2 s。）

## 4. 装配运行时能给看板的数据

- `AsmStatusView`（AssemblyHooks.h:25-37）：bHasRuntime / bLineRunning / bBusy、品种、`last`（AsmCompletion）、nTraceRev、vars（AsmVarsData）、lstWarnings / lstLive。
- `AsmCompletion`（AsmTriggerHub.h:25-38）：nReqId、req、outcome、bOk、eErr、strErr、bHasAxis + axisOut、bHasDev + poseDev（计算 = 产品偏差；复检 / 全流程 = 残差）、nLoops、nRunSeq。
- `AsmVarsData`（AsmVars.h:36-58，按工位 × 品种存）：目标 / 对象 Mark、补偿 25 组 + 基础 + 目标、bHasOutput + axisOutput（A）+ poseProduct（P）、bHasResidual + poseResidual、axisCurrent。
- **残差历史：没有**（只留最近一次）；**EWMA / B 值：没有**（排在 Q7）。复检 dX/dY/dD 只写结果表标量、不是检查项，**进不了 SPC**。
- 节拍：`AsmTraceEntry` 的 nTotalUs / nWallMs / nPartNo 与逐节点 nUs（AsmTrace.h:17-51）；`StationStats`（StationRunner.h:39-63）；`RecordView.nTotalUs`。`AsmCompletion` 不带时间；手动发动作件号为 0。
- 「最近触发」：`fnTrace` 最多 50 条、最旧在前，`nTraceRev` 变了才重取；现在只在调机态 `AsmTracePanel`。
- 钩子接线 main.cpp:1663-1810，每次现取 `s_pAsmAsm->hub()/runtime()`（重装 / 换型后是新对象）；`fnStatus` 设计用法「上屏时每 200 ms 取一次」；中枢 `addListener` 回调在工位线程上。

## 5. 纯检测 A 面

- StatsPanel（按相机 / 队列 / 工位 / 看门狗列统计，可见时每秒轮询）；SpcPanel + SpcStore（序列键「工位 + 节点 + 检查项 + 穴位」，基线 50、缓冲 2000）；CheckItemTable；HistoryPanel（最近 200 件、NG 墙 50 张）；AlarmCenter（连续 NG 3 件、50 件良率 < 90%）。**NG 原因聚合（排行 / 帕累托）没有。**
- **模板状态：生产态没有任何显示**；状态字与线上版本号只在模板制作页里算；没有「连续定位失败」计数。
- 版本数据：`<recipes>/<资产前缀>/<工位>/versions/<文件键>.json`（TemplateVersions.h:5-11、cpp:102-106；资产前缀 `Solution.extra.assetDir` 缺省 `assets`）；内容 `{entry, versions:[{v, t, user, note, kind, params, files[{path, md5}], backtest}], lastBacktest}`；API `TemplateVersionStore(recipesDir, prefix).load(工位, fileKey, &版本, &last, &err)`、`onlineVersion(版本, 当前建模键)`（没有返回 0 =「未登记」）、`readEntryModel`（TemplateAccess.h:32）、`templateEntries`（TemplateEntries.h:52）。

## 6. 权限

- 角色 Operator / Engineer / Admin；`Capability`：SwitchRecipe、AckAlarm、EnterSetup、EditFlow、EditParams、EditLayout、Calibrate、SystemSettings、ManageUsers、ManageRecipe、EditDevice、EditAlign（只能追加在末尾）。操作员只有 SwitchRecipe 与 AckAlarm；工程师除 ManageUsers 外全有。
- 生产态：启动 / 停止**没有权限检查**；换型 SwitchRecipe + 确认窗；进调机 EnterSetup + 方案口令；模板设置 EditParams + 方案口令 + 审计；双击改上下限 EditParams（不问口令）。
- 「Run 态一个改参入口都没有」：两道闸 `TopBar::setEditEntriesVisible`（setVisible，TopBar.cpp:536-556）+ 各入口 `guardSetupOnly`（RunWindow.cpp:1703-1710）；已放开的例外：「模板设置」、双击改上下限、换型下拉。
- 方案保护（SolutionGate）挡：进调机态、改 BV 模板、生产态开模板设置、配方对比、写入其它配方；锁着停在调机态会被退回生产态。

## 7. 用例与截图夹具

- 子进程台架：`--asm-ui-child` 分派（TestMain.cpp:47-64）；父进程设 offscreen、字体、临时根目录，等最多 120 s；子进程把 QSettings / AppSettings / Theme 指到临时目录，接内存审计，以工程师登录，按场景分派，`std::_Exit`。
- `AsmUiRig`（TestAsmUi.cpp:183-375）：真运行时 + 中枢 + RunWindow + 真编辑器，窗口 1600×900；**没有桥与节流器（记录手动 `onFlushed` 灌）、没有 `setLayoutSet`（生产态用出厂布局）**。
- 灌假记录：`RecordView` + `DisplayPack`（NodeBrief）→ `onFlushed(工位, rv, StationCounters())`；带图记录见 TestAlignUi 的 `makeFrame`（64×48 灰图）+ `rv.bHasFrame` + `rv.pFrame`。迷你判定块要求同时有 `pDisplay` 与 `bHasFrame`。
- 截图：子进程读 `QUARTZ_SHOT_DIR` → `pWin->grab().save(…)`。生产态布局没有完整用例可抄（参考 TestAlignUi RunRig、TestAsmUi switch / layout2b / tplpage / protect）。

## 8. 会影响 A 面开发的现有限制

1. 窗口宽度：无边框全屏，最大尺寸钉在屏幕；顶栏再加按钮会撑到 1648；多个用例断言 ≤ 1600×900；运行时文字一律 ElidedChip（格子标题、顶栏用户 chip 现在是不省略的 QLabel）。
2. 原生 HALCON 窗口不能反复换父：部件一开始就认 `m_pPanelHost` 作父；新面板没进 `vecAll` 名单会浮在左上角。
3. 生产布局只能在调机态「界面」里改；内建面板不能删；新面板在老布局文件里被补成隐藏，两套画面要分别勾。
4. 网格整批重建（换型、改位置表 / 卡槽、新建装配工位、BV 导入），view 指针与缓存失效。
5. `onFlushed` 节流（每工位每秒最多 10 条、只留最新）；要每件数据接桥的 `recordReady`。
6. 装配工位：格子里没有图、件号恒「—」、不产检查项、残差只留最近一次、没有 EWMA、中枢 / 运行时重装后换新对象。
7. 模板控制器：单例、大图在界面线程同步读、不查口令不看 AppMode、回测判据「不退步」、样本 20 写死、样本来自记录库（库没开就没样本）、品种表只认第一个装配工位；格子的 `ImageViewPort` 没有 ROI 编辑；现有生产态模板窗口训练不留版本。
8. 权限：启停没有闸；AckAlarm 没地方查；生产态「模板设置」左栏不在布局上时按钮恒灰。
9. 台架缺口：AsmUiRig 没有桥和 RecipeManager；TestAlignUi 子进程没隔离设置。
10. i18n：界面文字进 .ts；审计 / 日志 / 版本说明保持中文并标 `// i18n: skip`。
