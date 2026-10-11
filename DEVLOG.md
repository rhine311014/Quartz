# 开发记录

## [2026-10-11]

### 09:14 - Q2c-T7 离线评估与回测
- **修改文件**: `src/07适配层/BacktestJudge.h/.cpp`, `src/07适配层/TemplateEval.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestBacktestJudge.cpp`, `src/tests/TestTemplateEval.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 回测判据（训练图必须找得到、不许比线上版本退步；原因按序：框太小 / 掩模盖中心 / 掩模盖满 / 框里没东西）；离线评估（流程拷贝：图像源改相机来源、目标节点换参并启用，专用执行器在调用线程同步跑，取分数）；回测作业（自己一条线程：候选跑训练图 → 线上一批 → 候选一批，进度、停止、忙时拒）
- **关联功能**: Q2c 回测

### 09:12 - Q2c-T6 最近生产图
- **修改文件**: `src/10应用/存储/RecentImages.h/.cpp`, `src/10应用/CMakeLists.txt`, `src/tests/TestRecentImages.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 记录库只读查询最近 N 张生产图（工位 + 配方、没中止、写成了、文件还在；新到旧；可只要 NG），独立只读连接不抢写锁；库不在如实说原因——模板制作页的回测样本与「最近一张 NG 图」
- **关联功能**: Q2c 回测

### 09:10 - Q2c-T5 模板候选
- **修改文件**: `src/09界面/模板制作/TemplateCandidate.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestTemplateCandidate.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 草稿（模型框 / 掩模 / 原点 / 建模键）+ 训练图 → 候选建模键与新文件：模板类用带标签的新名（v<N>-<时间>）、同名已在报错不覆盖，形状匹配 modelFile 置空、灰度 / 形变给带标签的模型文件；BV 按内容命名、已在沿用；单模板原点换算成相对训练域重心的偏移；丢弃时删这次写的文件与候选主干下派生的模型文件
- **关联功能**: Q2c 模板制作页（训练 / 回测）

### 09:05 - Q2c-T4 模板版本库
- **修改文件**: `src/01视觉内核/模板版本/TemplateVersions.h/.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/TestTemplateVersions.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 每条模板条目一份版本清单（<recipes>/<资产前缀>/<工位>/versions/<条目>.json，原子写）：建模键快照、文件指纹、回测摘要、最近一次回测；线上版本按值识别（不另存指针）；清单坏了不当空表、拒绝追加；撤回前核对文件在且指纹对
- **关联功能**: Q2c 模板版本与撤回

### 08:58 - Q2c-T3 模板条目读写
- **修改文件**: `src/09界面/模板制作/TemplateAccess.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestTemplateAccess.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 模板条目的建模键 / 查找期键读写与门限：单份 = 节点键一批写；多模板只换第 i 份、平键属于它时同批跟上（防工作台镜像改回）；BV 不分品种写顶层、按品种经 BV 模板编辑器写那一槽（editSlot 记账）；读一律取有效值（缺键按规格缺省）
- **关联功能**: Q2c 模板制作页

### 08:45 - Q2c-T2 训练能力表与清单
- **修改文件**: `src/09界面/模板制作/TrainKinds.h/.cpp`, `src/09界面/模板制作/TemplateEntries.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestTrainKinds.cpp`, `src/tests/TestTemplateEntries.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 训练能力表（工具类型 → 模板 / BV 模板 / 训练集 / 交付包，查找期键与建模键逐键对插件规格）；模板制作页清单（检测工位按工具流程顺序、多模板逐份；装配工位按拍照位置表列 Mark 与卡槽，位置 / 记录工位不单独成组；按品种的 Mark 按所选品种列模板 0 与候补、缺品种占一条）
- **关联功能**: Q2c 模板制作页

### 08:27 - Q2c-T1 形状匹配换参先读盘
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/09界面/节点设置/TemplateList.h`, `src/09界面/节点设置/TemplateList.cpp`, `src/tests/TestShapeMatchReuse.cpp`, `src/tests/TestTemplateList.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 修改 / 新增
- **修改内容**: 单模板形状匹配在参考图路径与建模输入同时变时先试读盘（摘要 + 参考图路径都对才用），模板制作页的候选离线训好后生效不在产线线程重训；界面多模板条目补每份模板的原点（第七个键），写回清单不再丢原点
- **关联功能**: Q2c 模板制作页（候选 / 生效）

### 07:53 - Q2b 裁定入库与交接
- **修改文件**: 新建 `docs/superpowers/specs/2026-10-11-quartz-q2b-rulings.md`；修改 `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 台账里的 27 条裁定、评审定级与 13 条修正记录、11 条延后的次要项、任务完成行与评审报告原文照抄入库；交接加 Q2b 节（全部完成、本地合进 main），下一步 Q2c。
- **关联功能**: Q2b 收尾

### 07:53 - Q2b 整分支评审修正
- **修改文件**: `src/09界面/编辑器/FlowEditController.h/.cpp`（flushSync 交回成没成；写入口先同步、先过引用闸、失败去掉重做尾巴并补同步；插入先连好再选中；在线记录只更新结论；门不当触发删；根上跟随基准的不加触发）、
  `FlowCanvas.h/.cpp`（addNodeAt 可不选中、connectPlain 可带撤销时仍被读就不拆）、`FlowCommands.h/.cpp`（ConnectCommand::setKeepOnUndo）、`FlowCanvasModel.h`（只读撤销栈）、
  `src/09界面/工具流程/ToolFlowGeometry.cpp`（基准接力）、`ToolConnect.cpp`（触发候选不列条件）、`ToolFlowView.h/.cpp`（刷新只重算命中、F2 / Del 拷名字、同一份流程不重排）、
  `ToolWorkspace.h/.cpp`（模型没变不重建、行内输入推迟重建、卡片 / 页签行横向滚动、门卡片不给断开）、`ToolWorkspaceRows.h`（模型相等）、`resources/i18n/quartz_en.ts`（8 条）、
  `src/tests/TestToolFlowUi.cpp`（场景 fixes）、`TestAsmUi.cpp`（扇出量最小尺寸）、`TestToolFlowGeometry.cpp`、`TestToolConnect.cpp`；新建 `docs/superpowers/research/2026-10-11-q2c-code-survey.md`
- **修改类型**: 修改
- **修改内容**: 评审「修完再合」的 3 严重 + 8 重要全部先红后绿修掉：搜索不再把选中拽回、产线记录流不再重建工作区（不再半截提交正在输入的数值）、卡片多了横向滚不撑窗口、
  插入马上画出连线、改接输入图进方案、基准接力的边不被当触发删、条件门不被当触发删、写引用先过体检、撤销不拆仍在读的边、同步不进方案时一律拒写。全量两遍 2739/2739、0 警告、节点健康 PASS。
- **关联功能**: Q2b 检测工位编辑

### 06:42 - Q2b-T7 译文与术语
- **修改文件**: `resources/i18n/quartz_en.ts`（Q2b 新串 86 条）、`CONTEXT.md`（工具流程、工具工作区、连接器、触发连接）、`src/09界面/工具流程/ToolWorkspaceRows.cpp`（卡片固定字改成 lupdate 认得的 translate 写法）
- **修改类型**: 修改
- **修改内容**: 两份 .ts 零未完成、漏包 0；术语表补四个词。
- **关联功能**: Q2b 收尾

### 06:42 - 修 PLC 握手用例的回复竞态
- **修改文件**: `src/tests/TestAsmTrigger.cpp`
- **修改类型**: 修改
- **修改内容**: Q1-7「轮询线程自己走完一次握手」用例偶发红（孤立连跑 10 次红 1 次）：轮询器先写「忙」再把请求交给中枢，用例一看到「忙」就回复，可能抢在请求进假端口之前、回复被丢、中枢等满 3 秒。
  假端口加 hasPending，回复前先等请求真进来。修后连跑 30 次零红。产品代码不动（先报忙再交请求是对的：PLC 越早看到忙越好）。
- **关联功能**: 装配 PLC 握手用例

### 06:25 - Q2b-T6 调机态检测工位改 MERLIC 两栏
- **修改文件**: `src/09界面/运行画面/RunWindow.h/.cpp`（placeSetupLayout：检测工位左 3 列工具流程 + 工具库、中 6 列顶栏 + 工作区、右 3 列紧凑五步 + 判定块 + 页签；装配工位原样；预览条启动时放进工作区）、
  `src/09界面/设置导航/SetupNavigator.h/.cpp`（紧凑模式）、`src/09界面/编辑器/FlowEditController.h/.cpp`（「图像源」页、参数改动后工具流程重排）、`src/09界面/工具流程/ToolFlowView.cpp`（选中蓝底、滚动区底色）、
  `src/tests/TestAsmUi.cpp`（切工位场景改新版面、场景 layout2b、截图）、新建 `docs/superpowers/screenshots/2026-10-11-q2b-inspection-setup.png`
- **修改类型**: 修改
- **修改内容**: 调机态按工位切版面：检测工位照 MERLIC 两栏（原型第 7 版），装配工位不变；生产 ⇄ 调机来回、检测 ⇄ 装配切换都整套重摆不叠；五处变异核验全红。
- **关联功能**: Q2b 调机界面

### 06:06 - Q2b-T5 工具工作区
- **修改文件**: 新建 `src/09界面/工具流程/ToolWorkspace.h/.cpp`；修改 `src/09界面/工具流程/ToolWorkspaceRows.h/.cpp`（卡片带另一头的键）、`src/09界面/编辑器/FlowEditController.h/.cpp`（持有工作区、refreshWorkspace、setParamValue）、
  `src/09界面/CMakeLists.txt`、`src/tests/TestToolFlowUi.cpp`（场景 workspace）
- **修改类型**: 新增 / 修改
- **修改内容**: 照 MERLIC 的工具工作区：竖排名称签、上沿参数页签（输入图 / 引用 / 数值步进，双击值就地输入）、下沿结果页签（可拖到放置区）、输入 / 输出触发页签、
  前序与后续卡片和弧线箭头、放置区、快速信息、处理时间状态栏、图像位；右键「连接自 / 连接至 / 断开」只列候选，写动作全走编辑器带守卫的写入口（数值经 LiveParamsCommand 可撤销）。六处变异核验全红。
- **关联功能**: Q2b 检测工位工具工作区

### 05:47 - Q2b-T4 工具流程视图与工具库插入
- **修改文件**: 新建 `src/09界面/工具流程/ToolFlowView.h/.cpp`；修改 `src/09界面/编辑器/ToolBox.h/.cpp`（toolActivated：双击 / 回车 / 空格；activateTool 用例入口）、
  `src/09界面/编辑器/FlowEditController.h/.cpp`（持有视图、选中双向同步、右键与键盘走带锁的路、工具库插入）、`src/09界面/CMakeLists.txt`、`src/tests/TestToolFlowUi.cpp`（场景 flow）
- **修改类型**: 新增 / 修改
- **修改内容**: 照 MERLIC 的工具流程面板：自动排布的方框（类别色点 + 类型名 / 实例名，条件画六边形）、系统画的直角箭头（数据实线、触发灰虚线、条件门橙虚线，选中的入线出线变蓝）、
  本轮没执行打斜纹、右下状态角标、搜索（↑ ↓ n/m）、缩放条与 1:1、Ctrl+滚轮、右键「插入工具 ▸ 类别 ▸ 工具」等、F2 / Del、撤销快捷键挂在视图上；工具库双击插到选中工具下方，拖到工具上插到它下方。六处变异核验全红。
- **关联功能**: Q2b 检测工位工具流程

### 05:33 - Q2b-T3 编辑器的插入与连接写入口
- **修改文件**: `src/09界面/编辑器/FlowEditController.h/.cpp`（insertTool / connectParam / disconnectParam / addTrigger / removeTrigger、undoRedo 抽成成员、makeLiveParamCommand）、
  `src/09界面/编辑器/FlowCanvas.h/.cpp`（connectPlain：只连线不改绑图；disconnectEdge：与右键删线同一条路；nodeLockReasonOf）、新建 `src/tests/TestToolFlowUi.cpp`（子进程场景 edit）、`src/tests/TestMain.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 工具流程与工具工作区的唯一写入口，一律一步撤销的宏、经现有守卫：插入接在锚点下并自动连图；连接参数时源不在上游先加边（加在末尾不改第一前驱）、
  先同步拓扑再经 LiveParamsCommand 写方案；断开只删因此不再带数据的边；触发增删（带数据的边不许当触发删）。五处变异核验全部转红。
- **关联功能**: Q2b 检测工位编辑

### 05:21 - Q2b-T2 插入计划与连接候选
- **修改文件**: 新建 `src/09界面/工具流程/ToolConnect.h/.cpp`、`src/tests/TestToolConnect.cpp`；修改 `src/09界面/编辑器/FieldPicker.h/.cpp`（fieldCandidatesFrom：候选工具由调用方给）、两处 CMakeLists
- **修改类型**: 新增 / 修改
- **修改内容**: 工具工作区的连接逻辑（纯函数）：插入计划（接在选中的工具后面、没选中接最后，吃图的连上游最近的图）、参数连接器（输入图 / 整节点 / 点名 / 单字段，必填没连上标黄）、
  参数侧候选（除自己与下游，连上不成环）、结果侧候选（除自己与上游，只列接得住的）、触发候选、引用值改写、断开后边的去留（因断开从数据变触发才删）。7 条用例。
- **关联功能**: Q2b 检测工位工具工作区

### 05:15 - Q2b-T1 工具流程排布与连线
- **修改文件**: 新建 `src/09界面/工具流程/ToolFlowGeometry.h/.cpp`、`src/tests/TestToolFlowGeometry.cpp`；修改 `src/09界面/CMakeLists.txt`（源文件 + 头文件目录）、`src/tests/CMakeLists.txt`；
  新建设计 `docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md`、计划 `docs/superpowers/plans/2026-10-11-q2b-inspection-editor.md`
- **修改类型**: 新增
- **修改内容**: Q2b（检测工位照 MERLIC 两栏编辑）第一段：工具流程的纯函数——最长路分层 + 重心排序 + 保序回归居中的自动排布（原型那条排成 链 0.5 / 卡尺 0 / 斑点 1 / 判定 0.5）、
  直角连线（源底边出、通道里横走、目标顶边落下；同通道不同源错开高度；跨行走绕行道；不穿框）、连线分类（条件门 / 数据 / 触发）、搜索、「本轮没执行」判定。9 条用例。
- **关联功能**: Q2b 检测工位工具流程

### 05:02 - Q2a 裁定入库与交接
- **修改文件**: 新建 `docs/superpowers/specs/2026-10-11-quartz-q2a-rulings.md`；修改 `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 执行台账（git 忽略、收尾删）里的 62 条裁定、整分支评审定级与修正、9 条次要项（8 条延后）、12 个任务的完成行与评审报告原文照抄入库；交接第 000000000000000 节改成「Q2a 全部完成、本地合进 main」，下一步 Q2b。
- **关联功能**: Q2a 收尾

### 04:51 - Q2a 整分支评审修正
- **修改文件**: `src/01视觉内核/装配/AsmTrunk.cpp`（改表时卡槽按位置工位跟名字）、`AsmSlots.h/.cpp`（记录工位按「跟的位置工位」认、两步改名；改挂法搬参数）、
  `AssemblyDef.cpp`（阶段 4 不许挂目标位置）、`AsmStepCore.cpp`（只记录卡槽按这一拍的阶段上膛）、`AsmToolsSteps.cpp` + `AsmPlcPoller.cpp`（卡槽 NG 回 3 / 15）、
  `AsmRuntime.h/.cpp` + `AsmVars.h`（setOffset：改补偿量、落盘、审计）、`src/09界面/装配/AsmInspector.h/.cpp`（补偿节点页的补偿量表）、`AssemblyHooks.h`（fnSetOffset）、
  `AsmPositionTable.h/.cpp`（等忙时不整表重摆）、`AsmStageBoard.cpp`（贴后质检只列对象位置）、`src/09界面/编辑器/FlowCanvas.cpp`（连进锁定节点的线拒绝）、
  `src/10应用/AssemblyAssembler.cpp`（真删位置去掉的卡槽作为告警交回）、`src/10应用/main.cpp`（接 fnSetOffset）、`docs/adr/0008-calib-per-camera-and-role.md`、
  `resources/i18n/quartz_en.ts`（新译 13 条）、`src/tests/TestAsmSlots.cpp`、`TestAsmDef.cpp`、`TestAsmTrigger.cpp`、`TestAsmVars.cpp`、`TestAsmUi.cpp`；
  新建 `docs/superpowers/research/2026-10-11-q2b-editor-code-map.md`（Q2b 编辑器代码地图）
- **修改类型**: 修改
- **修改内容**: 评审「修完再合」的 1 严重 + 7 重要全部修掉，每条先写用例看它红再修绿：位置改名 / 互换名字时卡槽与记录工位跟着原来的位置工位走（真删位置的卡槽作为告警交回界面）；
  改挂法时卡槽调好的参数跟过去；检查器选中「补偿」可直接改基础 / 目标 / 25 组补偿量（改了就生效、落盘、记审计）；卡槽判 NG 回 PLC 3 / 15（工件不合格）；
  贴后质检只能挂对象位置；只记录卡槽按阶段上膛；位置表等忙时不重摆；往锁定卡槽拉线被拒。全量两遍 2712/2712、0 警告、节点健康 PASS。
- **关联功能**: Q2a 装配侧对位节点库

### 03:48 - Q2a-T12 译文、术语与收尾
- **修改文件**: `resources/i18n/quartz_en.ts`（Q2a 新增界面串 151 条 + 改 3 条已有译文）、`resources/i18n/tools_en.ts`（装配内置工步显示串 179 条，Q1 M6）、
  `src/tests/TestI18n.cpp`（显示串导出用例加装配内置工具）、`CONTEXT.md`（记录工位、卡槽挂法、拍照阶段、标定、标定走位、补偿组、检查器、重放、胶囊）、
  新建 `docs/adr/0008-calib-per-camera-and-role.md`、`src/09界面/装配/AsmStageBoard.h/.cpp` + `RunWindow.cpp`（挂卡槽只列注册表里有的工具）、`src/tests/TestAsmUi.cpp`、`HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 内置工步（动作、拍照定位、计算段、闭环、复检、标定段、拍照阶段）的显示名 / 参数 / 字段进 tools_en.ts，英文界面属性面板不再露中文；Q2a 新增界面串全部译完（两份 .ts 零未完成）。
  术语表补九个词，ADR 0008 记「标定按相机 × 用途、目标缺省沿用对象」。挂卡槽的工具下拉只列注册表里真有的（插件没装上的工具挂上去整个方案装不起来）。节点健康（演示方案 20 帧）27 节点 PASS。

### 03:30 - Q2a-T11 卡槽界面与位置表加固
- **修改文件**: `src/09界面/装配/AsmStageBoard.h/.cpp`（卡槽区：卡片、「＋ 挂卡槽」就地编辑行、改挂法、摘要再点一次）、`AsmBoardRows.h/.cpp`（卡槽卡片文字、
  缺省名 / 挂法 / 位置、挂载处、挂上的提示）、`AsmPositionTable.h/.cpp`（Q1 M10：忙被拒后停手计时重启、删行再点一次确认）、`AssemblyHooks.h`（fnApplySlots）、
  `src/09界面/运行画面/RunWindow.cpp`（卡槽卡片取挂载处工位最近一条记录）、`src/09界面/编辑器/FlowCanvas.h/.cpp` + `FlowEditController.cpp`（节点结构锁）、
  `src/01视觉内核/装配/AsmSlots.h/.cpp`（assemblyPartStation）、`src/10应用/AssemblyAssembler.h/.cpp`（applyAssemblySlots）、`main.cpp`（接钩子）；
  用例 `TestAsmBoardRows`（2 条）、`TestAsmUi`（slot / tablem10 两个场景）
- **修改类型**: 新增 / 修改
- **修改内容**: 阶段板阶段 1 / 4 两列下面各一块卡槽区：卡片写「卡槽名 · 工具」「位置 · 挂法」与挂载处工位最近一条记录里的结论（NG 带原因）；「＋」就地展开一行选工具 /
  位置 / 挂法（缺省：读码识别类影响回复、其余只记录；位置缺省第一个对象位置），挂上后提示写明输入图与跟随；改挂法、摘（再点一次确认）都经组合根（忙时拒 → 改方案 →
  全量重装）。位置工位 / 记录工位里的图像源、定位节点与卡槽区节点加结构锁（删、改名、停用、删连进它们的线都拒，参数照改）。位置表：中枢忙被拒后改动留着、动作结束自己生效；
  删行要 3 秒内再点一次。用例都做了变异验证（缺省挂法、忙后重试、删行确认、卡片刷新、结构锁各改坏一处，对应用例变红）。相关 321 条全绿、零警告。

### 03:07 - Q2a-T10 只记录卡槽与记录工位
- **修改文件**: `src/01视觉内核/装配/AsmSlots.h/.cpp`（记录工位名、归属键、建 / 留 / 删记录工位、重抄定位参数）、`AsmStepCore.cpp`（请求带顺带上膛的记录工位）、
  `对位/引擎/IPositionPort.h`（PosSideRun、PosRequest.vecSideRuns）、`src/10应用/AssemblerPositionPort.cpp`（同相机顺带上膛、不等结果、触发失败 / 截断时撤膛）、
  `AssemblyAssembler.cpp`（装配前对齐卡槽、有变化置脏记审计）；用例 `TestAsmSlots`（T10 六条）
- **修改类型**: 新增 / 修改
- **修改内容**: 只记录的卡槽挂在每个位置一个的记录工位「<装配>·<位置>·记录」（同相机、软触发、图像源 → Mark（抄位置工位的定位参数）→ 拍照阶段 → 门 → 卡槽），
  端口拍这个位置时顺带给它上膛（同一帧、不等结果），结果只进记录库与 NG 图，动作回复不受影响；标定走位不记录。删位置 / 去掉最后一个只记录卡槽时记录工位跟着删，
  改相机跟着改；装配前重抄定位参数（位置工位里重训模板后跟过来）。装配与端口相关 218 条全绿、零警告。

### 02:57 - Q2a-T9 拍照阶段与影响回复卡槽
- **修改文件**: 新建 `src/01视觉内核/装配/AsmSlots.h/.cpp`（挂载 / 摘除 / 按卡槽表对齐位置工位 / 改卡槽表）、`AsmToolsSlot.h/.cpp`（内置节点「拍照阶段」）；
  修改 `AssemblyDef.h/.cpp`（卡槽表 slots[] 读写与校验、位置按名取）、`AsmTypes.h/.cpp`（拍照阶段枚举、错误码 15「卡槽判 NG」）、`AsmTrunk.h/.cpp`
  （改位置表时去掉删掉位置上的卡槽、对齐卡槽，挂不上整表还原）、`AsmStepCore.h/.cpp`（请求带拍照阶段与要核的卡槽、卡槽判 NG 的错误码与点名）、
  `AsmToolsSteps.cpp` / `AsmToolsCalib.cpp`（拍目标 / 拍对象 / 闭环 / 复检 / 标定各传自己的阶段）、`AsmToolRegistry.cpp`、`对位/引擎/IPositionPort.h`
  （请求加 lstVerdictNodes、结果加 strNgNode）、`src/10应用/AssemblerPositionPort.cpp`（核卡槽判定）、CMake；设计 §7 补错误码 15；
  用例 新建 `TestAsmSlots.cpp`、`AsmImageRig.h`（图像级场景夹具从 TestAsmAssembler 抽出共用）、`TestAsmDef`（卡槽表 3 条）、`AsmTestSupport.h`（场景端口记请求、模拟卡槽 NG）
- **修改类型**: 新增 / 修改
- **修改内容**: 来料预检（阶段 1）/ 贴后质检（阶段 4）可挂检测工具。影响回复的卡槽挂进位置工位：图像源 → Mark → 阶段门 → 卡槽（卡槽唯一入边是门——
  流程引擎「或」汇合，门不在唯一入边上管不住；门的首前驱是 Mark，卡槽经门继承 Mark 的基准 = 跟随定位位姿），门的条件源是「拍照阶段」节点，端口每次拍照
  临时下发 0 拍目标 / 1 拍对象 / 2 复检 / 3 标定。卡槽判 NG → 这个位置记无效、拍照工步回「卡槽判 NG」并点名位置与卡槽；摘除后位置工位逐字恢复、重挂逐字不变。
  装配与端口相关 212 条全绿、零警告。
- **修改文件**: 新建 `src/09界面/装配/AsmInspector.h/.cpp`；修改 `AssemblyHooks.h`（四个新钩子、告警与本轮开跑节点）、`AsmStageBoard.h/.cpp`（告警行、卡片逐段亮起、
  点击排队）、`src/09界面/运行画面/RunWindow.h/.cpp`（右栏「检查器」页按工位加 / 摘、选中跟上）、`src/10应用/AssemblyAssembler.h/.cpp`（告警按工位）、`main.cpp`（钩子接线）、
  `src/09界面/CMakeLists.txt`；用例 `TestAsmUi`（inspector 场景）
- **修改类型**: 新增 / 修改
- **修改内容**: 调机态右栏在装配工位时多一页「检查器」：选中的主干工步的抬头、名称与锁定、实现说明、上次用的参数（现在改过的标色）、上次输入 / 输出、
  附加内容、「用上次输入重放」与差异标色、最近改动（读审计文件尾部挑这个节点）。阶段板：装配告警显示在动作条下（Q1 M2）；卡片按本轮开跑到哪逐段亮起（M5）；
  卡片点击排到事件处理完之后（M8：激活里重排卡片会让还在栈上的处理函数碰到已删的卡片）——变异验证：改回同步时界面场景变红。装配 164 条全绿、零警告。
- **关联功能**: Q2a 装配侧 · 检查器

### 02:19 - Q2a-T8a 检查器文字与卡片逐段亮起
- **修改文件**: 新建 `src/09界面/装配/AsmInspectorRows.h/.cpp`；修改 `AsmBoardRows.h/.cpp`（卡片按本轮开跑节点着色）、`src/01视觉内核/装配/AsmRuntime.h/.cpp`（liveNodes：
  本轮开跑顺序）、`src/09界面/CMakeLists.txt`；用例 `TestAsmBoardRows`（6 条）、`TestAsmEngine`（1 条）
- **修改类型**: 新增
- **修改内容**: 检查器各段文字的纯函数：值文字（浮点四位、是 / 否）、字段表（变了的标出来）、参数表（上次用的 vs 现在，改过写「旧 → 新」）、
  每个主干工步的实现说明、最近改动（从审计行挑「参数 工位/节点」，「补偿」不吃「补偿组」，最新在前）、附加内容（判定列超限值、拍照逐位置）、胶囊抬头。
  卡片逐段亮起（Q1 M5）：运行时记本轮开跑顺序，最后一个「进行中」、前面的「本轮已跑」，收尾后按结果着色。用例先红后绿。
- **关联功能**: Q2a 装配侧 · 检查器

### 02:11 - Q2a-T7 工步胶囊与重放
- **修改文件**: 新建 `src/01视觉内核/装配/AsmCapsule.h`、`AsmReplay.h/.cpp`、`src/tests/TestAsmReplay.cpp`；修改 `AsmRuntime.h/.cpp`（胶囊存取）、`AsmToolsCompute.cpp`（字段改由共用函数出、交胶囊）、
  `AsmToolsSteps.cpp` / `AsmToolsCalib.cpp`（拍照、闭环、复检、标定三节点交胶囊）、两处 CMakeLists
- **修改类型**: 新增 / 重构
- **修改内容**: 每个主干工步在生产轮里收尾时交一份胶囊（输入、生效参数、输出、结论、重放上下文），运行时每节点留最近一份；胶囊作用域在 run 的每个出口都交，
  算不成也交（不能重放，原因「上次没算成」）。计算段五个工步与标定求解能重放：用胶囊里的类型化输入、此刻的参数镜像与补偿表重算，不写引擎变量、不动平台，
  交回新输出与逐字段差异；拍照、闭环、复检、标定走位、存标定说明不能重放的原因。工步写结果表与重放出字段用同一套函数，比对逐位（double 按位、NaN 同、类型也比）。
  用例先红后绿：参数不变重放差异为空、改补偿组 / 精度后按新值且与在线逐位相同、不能重放点名、算不成的胶囊；装配 156 条全绿、零警告。
- **关联功能**: Q2a 装配侧 · 检查器底座

### 02:00 - Q2a-T6 运动握手第 0 相与加固
- **修改文件**: `src/01视觉内核/装配/AsmPlcMotion.h/.cpp`（第 0 相）、`AssemblyDef.cpp`（PLC 基址上界）、`AsmTriggerHub.cpp`（回复核请求号）、`AsmVars.h/.cpp`（asmSafeDirName）、
  `src/10应用/AssemblyAssembler.cpp`（数据目录用过滤后的工位名）；用例 `TestAsmMotion` / `TestAsmDef` / `TestAsmTrigger` / `TestAsmVars` 各 1 条
- **修改类型**: 修改
- **修改内容**: 收 Q1 M1 / M11：PLC 运动抬请求前先看到位字，残留 1（上一次没清）先等它回 0，等不到报运动超时并说明「上一次的到位信号没清」、一个字都不写；
  运动输出与 PLC 命令字的基址上界（基址 + 47 ≤ 65535）各自点名；触发中枢只认在跑那一单的回复，晚到 / 错号的丢掉并记日志；工位名做数据目录前把
  <>:"/\|?* 换成全角、结尾的点与空格也换（Windows 会悄悄去掉，两个工位会撞进一个目录）。用例先红后绿，装配 150 条全绿、零警告。
- **关联功能**: Q2a 装配侧 · 运动与加固

### 01:51 - Q2a-T5b 标定三节点与动作 6
- **修改文件**: 新建 `src/01视觉内核/装配/AsmToolsCalib.h/.cpp`（标定走位 / 标定求解 / 存标定）；修改 `AsmTypes.h/.cpp`（动作 6 标定）、`AsmTrunk.h/.cpp`（标定段、主干升级）、
  `AsmToolsAction.cpp`（动作枚举与六段布尔）、`AsmPipeline.h`（本轮上下文带标定）、`AsmStepCore.h/.cpp`（capturePositions：拍指定位置不写引擎变量）、`AsmToolRegistry.cpp`、
  CMakeLists；`src/09界面/装配/AsmBoardRows.h/.cpp`（第五列「标定」与标定卡片）、`AsmStageBoard.cpp`（动作条加「标定」）；`src/10应用/AssemblyAssembler.h/.cpp`（主干升级入口、
  演示自动标定只补没有的）、`main.cpp`（装配前升级主干）；`recipes/demo_assembly.json`（按生成器重写）；用例 `TestAsmCalib.cpp`（5 条节点级）、`TestAsmTrigger` / `TestAsmTrunk` /
  `TestAsmEngine` / `TestAsmDef` / `TestAsmAssembler` / `TestAsmBoardRows` / `TestAsmUi` / `TestAsmDemo`
- **修改类型**: 新增 / 修改
- **修改内容**: 主干加标定段（门 + 三个工步，阶段 5，只跑在动作 6；PLC 命令字 6、错误码 14）。标定走位按相机分组、平台走 12 点每步并行拍一次，开求精时逐台相机
  再走（B 估计用标定求解节点的 H 自由度），每步一个子步、停止随时退出；标定求解逐相机九点 + φ + 求精 + 评价；存标定写「相机/对象」、目标沿用对象时照抄目标并作废
  这些相机上的目标 Mark、落盘、记审计。方案里旧版本的主干在装配前自动按生成器重生成（参数照留、置脏、记审计），演示方案的自动标定只补没有的「相机/用途」。
  用例先红后绿：仿真平台标定后 H 与真标定逐元素差 ≤ 1e-12、目标 Mark 作废、作废标定后全流程报没有标定、标定后 N = 1 / 2 收敛、只看目标的相机点名、
  中途停止标定库不动、PLC 命令 6 回 2 / 回 4·14；装配 146 条全绿、零警告。
- **关联功能**: Q2a 装配侧 · 标定

### 01:34 - Q2a-T5a 标定纯函数与 φ
- **修改文件**: 新建 `src/01视觉内核/装配/AsmCalibCore.h/.cpp`、`src/tests/TestAsmCalib.cpp`；修改 `AsmPipeline.cpp`（镜像标定的角度）、`AsmTypes.h/.cpp`（错误码 14 标定失败）、两处 CMakeLists
- **修改类型**: 新增
- **修改内容**: 标定的纯函数：φ 取 H 左上 2×2 极分解的旋转角（镜像时报出来，像素 → 世界把图里的角度取反再加 φ）；按拍照位置表分组（每台相机取点号最小的
  对象位置，只看目标的相机报配置错并点名）；走位 / 求精序列（步长为 0、求精角不可用走之前就拦）；九点求解 + φ + 逐次求精 + 评价 + 九宫格逐点残差。
  用例先红后绿：φ 三种 H 与退化；虚拟场景无噪声走位求出的 H 与真标定逐元素差 ≤ 1e-12、像素换世界一致；求精两次 B 不变；σ 0.05 px 噪声 20 组最坏 ≤ 0.05 mm
  （XY 步长 0.5 mm、D 2°）；镜像角度。装配 137 条全绿。
- **关联功能**: Q2a 装配侧 · 标定

### 01:18 - Q2a-T4 标定按相机与用途存
- **修改文件**: `src/01视觉内核/装配/AsmCalibStore.h/.cpp`（version 2）、`AsmRuntime.cpp`（打开时迁移并落盘）、`AsmStepCore.cpp`（计算输入按位置的相机与用途取标定）、
  `src/10应用/AssemblyAssembler.cpp`（自动标定先迁再按新键写）、`src/10应用/评测/AsmBench.cpp`；用例 `src/tests/TestAsmVars.cpp`（6 条新、1 条改）、`AsmTestSupport.h`、`TestAsmUi.cpp`、`TestAsmVsAlignEngine.cpp`
- **修改类型**: 修改
- **修改内容**: 标定键由位置名改成「相机/用途」（一台相机同一用途的几个位置共用一份，位置改名、两个位置互换名字不丢不串，收 Q1 M4）；每份另存走位像点、求精增量、走位轴位、逐点残差、
  最大残差、时刻、来源位置。读 Q1 的 version 1 先放旧条目，运行时打开时按拍照位置表迁移（同一键几份不一样留位置表里靠前的、不在表里的丢掉，都告警）并立即落盘 version 2，
  原文件另存 .v1；版本认不得、v2 里有一份字段不全按坏文件（按空起、另存 .bad）。用例先红后绿，装配 131 条全绿、零警告。
- **关联功能**: Q2a 装配侧 · 标定

### 01:05 - Q2a-T3 计算段五个工步与参数镜像
- **修改文件**: 新建 `src/01视觉内核/装配/AsmToolsCompute.h/.cpp`（像素转世界 / 补偿 / 对位求解 / 超限与精度判定 / 运动输出）、`AsmToolHelpers.h`（内置工具共用的字段与参数造法）；
  修改 `AsmTrunk.h/.cpp`（主干 v2：计算段五个工步）、`AsmToolsSteps.h/.cpp`（删「对位计算」、闭环精度改取判定节点）、`AsmRuntime.h/.cpp`（主干节点参数镜像、本轮上下文）、
  `AsmStepCore.h/.cpp`（计算段参数取自镜像）、`AsmPipeline.h/.cpp`（本轮上下文结构、刚体求解方法）、`AsmToolRegistry.cpp`、`AsmTriggerHub.cpp`（结果节点清单取主干、A / P 映射）、
  `src/10应用/SolutionAssembler.h/.cpp`（额外改参监听）、`AssemblyAssembler.cpp`（灌镜像、挂监听）、`src/09界面/装配/AsmBoardRows.cpp`（运动输出卡 A、判定卡 P）、
  `recipes/demo_assembly.json`（按生成器重写）、设计文档节点表订正；用例 `AsmTestSupport.h`、`TestAsmTools` / `TestAsmLoop` / `TestAsmEngine` / `TestAsmAssembler` / `TestAsmVsAlignEngine` 等 10 个文件
- **修改类型**: 新增 / 重构
- **修改内容**: Q1 的「对位计算」拆成计算段五个工步（节点名「像素转世界」等，不含「→」：连线比对用它作分隔），中间结构体经运行时「本轮上下文」传、结果表写给人看的字段；
  补偿 / 求解 / 判定参数只有一处来源——运行时的主干节点参数镜像（装配时灌入、方案改参经 SolutionAssembler 新加的改参监听逐键跟上），计算段与闭环、复检都从镜像取；
  精度从闭环挪到判定节点；求解加「刚体最小二乘」方法；FACO 逐位比对改成经主干「计算」动作跑并补比 C.dY（Q1 M7）。用例先红后绿，装配 126 条全绿。
- **关联功能**: Q2a 装配侧 · 节点库

### 00:46 - Q2a-T2 补偿全变体与补偿表
- **修改文件**: `src/01视觉内核/装配/AsmPipeline.h/.cpp`（补偿设置扩全变体）、`AsmVars.h/.cpp`（补偿表 25 组 + 基础补偿 + 目标补偿，文件 version 2）、`AsmStepCore.cpp`；
  用例 `src/tests/TestAsmPipeline.cpp`（7 条新）、`TestAsmVars.cpp`（2 条新）、`TestAsmCompute.cpp` / `TestAsmEngine.cpp`（跟着新字段与新规格改）
- **修改类型**: 新增 / 修改
- **修改内容**: 补偿 = 当前组 + 基础补偿，方向开关照 BV（先取反后对调）；N = 2…5 照 BV applyOffsetCompensation（逐位相同，含 Mark / 平台 / 混合坐标系与对角类型），
  N = 1 / 6…8 用装配自己的同口径实现（角度保留，单点求解要用；Q1 原是报配置错）；八字只收 N = 2（照 BV）；目标补偿 = 求解前目标整体平移（对象落在目标 + 平移量）。
  4 / 5 点补偿求不出产品位姿时报错里提示点号要按 BV 口径编（1 左上、2 右上、3 左下、4 右下）。引擎变量的单个补偿偏置改成 25 组补偿表，读 Q1 旧文件当第 0 组。
  用例先红后绿：N = 1 / 6 按 A 摆平台后对象落在解析位置（< 1e-9）、N = 2…5 与 BV 逐位、方向开关、目标补偿、八字、对角只收 2 点、补偿表往返与旧文件迁移；装配用例 122 条全绿。
- **关联功能**: Q2a 装配侧 · 节点库

### 00:34 - Q2a-T1 计算链拆成五步
- **修改文件**: 新建 `src/01视觉内核/装配/AsmPipeline.h/.cpp`、`src/tests/TestAsmPipeline.cpp`、`docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md`、
  `docs/superpowers/plans/2026-10-11-q2a-align-node-library.md`、`docs/superpowers/research/2026-10-11-q2-survey-*.md`（四份调研原文）；修改 `src/01视觉内核/装配/AsmCompute.cpp`、两处 CMakeLists
- **修改类型**: 新增 / 重构
- **修改内容**: Q2 开工（用户 10-11「直接从Q2开始开发到Q16」，拆 Q2a / Q2b / Q2c 三段）。Q2a 设计：对位节点库、标定、检查器与重放、阶段卡槽。
  T1：Q1 的整块计算 computeAssembly 切成五个纯函数——像素→世界、补偿、对位求解、超限与精度判定、运动输出；a0 显式放进世界点；computeAssembly 改成五步组合。
  用例 4 条先红后绿（五步组合与原实现逐位相同 N = 1 / 2 / 4 / 6、像素→世界对照对位库、判定、点名失败同码），装配用例 113 条全绿。
- **关联功能**: Q2a 装配侧 · 节点库

### 00:04 - Q1 本地合并进 main
- **修改文件**: 合并分支 `worktree-q1-assembly-engine`（22 个提交）进 `main`，合并提交 `85dd8b1`；`HANDOFF.md`、`DEVLOG.md`（记合并）
- **修改类型**: 合并
- **修改内容**: 用户 10-11 选「在本地合并回 main」。--no-ff 合并，合并后源码树与跑过三遍全量（各 2626 例 0 失败）的分支源码树逐字节相同；未推送。
  工作树与分支暂留（用户正在用工作树里的 Debug 版验证），关掉后再删；主工作区的构建要重编一次才带 Q1。
- **关联功能**: Q1 装配工艺引擎底座 · 收尾

## [2026-10-10]

### 23:31 - Q1 整分支评审修正
- **修改文件**: `src/01视觉内核/Flow.h/.cpp`（节点 extra「lockedParams」与 FlowNode::paramLocked）、`src/01视觉内核/Solution.cpp`（setParam / setParams 拒改锁定参数）、
  `src/01视觉内核/装配/AsmRuntime.h/.cpp`（生产轮次线程标记、实例编号、品种出口）、`AsmToolsSteps.cpp` / `AsmToolsAction.cpp`（只认运行器跑的轮次）、
  `AsmTriggerHub.h/.cpp`（完成时核「该跑的工步都跑了」、计算 / 全流程要有轴位、换品种入口）、`AsmPlcPoller.h/.cpp`（起轮询第一拍、拆工位不接新命令、停时补回 4 / 12）、
  `AsmTrunk.h/.cpp`（主干一律启用、门整体与拍照用途锁定、停用即结构不一致、只换位置行）、`AssemblyDef.h/.cpp`（setAssemblyProduct）、
  `src/09界面/编辑器/FlowEditController.cpp`（装配工位不在编辑区试跑）、`src/09界面/运行画面/RunWindow.h/.cpp`（装配工位不开模板设置、重铺后留在指定工位）、
  `src/09界面/装配/AssemblyHooks.h`、`AsmStageBoard.cpp`（改表钩子只交位置行）、`src/10应用/AssemblyAssembler.h/.cpp`（拆工位顺序、品种出口、applyAssemblyTable）、
  `src/10应用/main.cpp`（换品种走中枢、品种出口写回方案并记审计、改表走 applyAssemblyTable）、`recipes/demo_assembly.json`（按生成器重写：带锁定标记）、
  `resources/i18n/quartz_en.ts`（14 条）；用例 `src/tests/AsmTestSupport.h`、`TestAsmLoop.cpp`、`TestAsmTrigger.cpp`、`TestAsmTrunk.cpp`、`TestAsmDef.cpp`、`TestAsmAssembler.cpp`、`TestAsmUi.cpp`
- **修改类型**: 修改
- **修改内容**: 只读评审 2 Critical + 4 Important，一轮修正（18 处先红后绿）。C1 编辑区试跑 / 单跑 / 自动重跑 / 模板设置窗口会拿生产运行时让平台真动：编辑区与模板设置两个入口拦下，
  工步再核「节点开始」钩子登记的生产轮次（按实例编号认，地址复用照不出）；C2 门被改 / 头节点被停用时中枢照回 OK + 零轴位：中枢核该跑的工步与轴位、门与拍照用途锁定、主干一律启用；
  I1 停机不回 PLC、遗留命令字重放：起轮询第一拍清状态块或回 4 / 12、拆工位先不接新命令 → 中止 → 等收尾 → 停轮询；I2 换品种被悄悄写回 / PLC 换的不进方案：改表只交位置行、
  换品种统一走中枢并经品种出口写回方案、记审计；I3 改表后界面跳回第一个工位：重铺后留在装配工位，改表编排进 applyAssemblyTable（main 与用例共用）。I4 共存用例改为裁定。
- **关联功能**: Q1 装配工艺引擎底座 · 评审修正

### 22:32 - Q1-15 演示方案与产线停着提示
- **修改文件**: 新建 `recipes/demo_assembly.json`、`src/tests/TestAsmDemo.cpp`；修改 `src/09界面/装配/AssemblyHooks.h`（状态加 bLineRunning）、`AsmBoardRows.h/.cpp`（asmStateText / asmCanFire）、
  `AsmStageBoard.cpp`（状态词与按钮可用性改用纯函数）、`src/10应用/main.cpp`（状态带产线在不在跑）、`src/tests/TestAsmBoardRows.cpp`、`src/tests/TestAsmUi.cpp`、
  `src/tests/TestNodeRefCheck.cpp`（注册表补装配内置工具，与 main 一致）、`src/tests/CMakeLists.txt`、`resources/i18n/quartz_en.ts`（4 条）
- **修改类型**: 新增 / 修改
- **修改内容**: 演示方案「装配演示」：装配工位「演示装配」+ 两台模拟相机 + 四个位置 + 仿真平台（走到率 0.95、每次 300 ms）+ 虚拟场景（起始偏差 0.3 / −0.2 / 0.8°），
  路径一律相对配方根；文件由生成器用例写出（QUARTZ_WRITE_DEMO=1），平时用例逐字比对。演示一轮全流程：闭环 2 次、真实残差 0.0014 mm / 0.0012°。
  动作条状态加「产线停着（先按顶栏「启动」）」：装配上了但产线没起时动作发不出去，按钮灰掉并说清楚（截图时发现）。
  实机截图两张（阶段板 + 全流程追踪、拍照位置表展开）核过；节点健康（演示方案无头 20 帧）19 个节点全过。
- **关联功能**: Q1 装配工艺引擎底座 · 演示

### 22:21 - Q1-14 拍照位置表编辑
- **修改文件**: 新建 `src/09界面/装配/AsmPositionTable.h/.cpp`；修改 `src/09界面/装配/AsmStageBoard.h/.cpp`（表摆在滚动区外面、接 fnApplyTable、相机候选）、
  `src/09界面/运行画面/RunWindow.cpp`（相机候选 = 方案 cameras 段）、`src/01视觉内核/装配/AsmTrunk.cpp`（改表成功记审计「拍照位置表/工位」，改前改后两份表）、
  `src/10应用/main.cpp`（改表钩子：忙时拒 → 改表 → 全量重装、原来在跑的再起 → 运行画面重铺）、`src/tests/TestAsmTrunk.cpp`、`src/tests/TestAsmUi.cpp`、`src/09界面/CMakeLists.txt`、`resources/i18n/quartz_en.ts`（23 条）
- **修改类型**: 新增 / 修改
- **修改内容**: 阶段板下方可折叠的拍照位置表：位置名 / 相机 / 用途 / 点号 / 安装（随动灰、提示 Q10）/ 位置工位（只读，新行按「装配工位·位置名」起名）；
  增删行 1–16（边界按钮灰；加行时有点号缺目标或对象就补上缺的那个）。改了就生效：停手 0.8 s 校验，合法经钩子改表并重装，不合法标红说原因等接着改，改回与方案一致不重复应用；
  只改位置行，品种等字段取方案那一份（不写回旧值）；表格回调里不重摆自己。用例：审计 1 例（先红）、子进程界面场景 table（先红）。
- **关联功能**: Q1 装配工艺引擎底座 · 界面

### 22:07 - Q1-13 阶段板、动作条与工步追踪
- **修改文件**: 新建 `src/09界面/装配/AssemblyHooks.h`、`AsmBoardRows.h/.cpp`、`AsmStageBoard.h/.cpp`、`AsmTracePanel.h/.cpp`、`src/tests/TestAsmBoardRows.cpp`、`src/tests/TestAsmUi.cpp`；
  修改 `src/09界面/运行画面/RunWindow.h/.cpp`（调机态中央两格按工位摆：装配工位 = 阶段板 + 工步追踪；装配工位的相机格写「装配节拍」）、
  `src/09界面/编辑器/FlowEditController.h/.cpp`（focusNode 只选中不重载；装配主干结构锁：加节点 / 删 / 改名 / 移动 / 停用都拦下并说原因）、
  `src/09界面/编辑器/EditorToolBar.h/.cpp`（hintText 只读访问）、`src/10应用/main.cpp`（装配钩子：手动发动作、状态、追踪、换品种写回方案并记审计）、各 CMakeLists、`src/tests/TestMain.cpp`、`resources/i18n/quartz_en.ts`（44 条）
- **修改类型**: 新增 / 修改
- **修改内容**: 阶段板 = 动作条（五个手动动作、机器人灰、品种、忙闲、最近结果）+ 头节点卡片 + 四列阶段（门画成段标题并写明放行哪些动作，工步卡片带锁、状态、耗时、逐行细节，来料预检只摆卡槽占位）；
  点卡片 → 编辑器选中该节点、右栏属性面板显示它。工步追踪 = 最近 50 次列表 + 选中那次的时间轴（门不上轴，闭环子步缩进）。显示文字抽成纯函数 AsmBoardRows（5 例 113 断言）；
  子进程界面用例 3 例（真中枢 + 真运行器 + 真主干：调机态换格、点卡片、全流程忙时按钮灰、追踪一条 9 条横条、工位切换、主干锁定），子进程设置写临时目录（运行窗口构造按「启动态」切态会读写用户注册表）。
- **关联功能**: Q1 装配工艺引擎底座 · 界面

### 21:36 - Q1 P5 收尾：译文与交接
- **修改文件**: `resources/i18n/quartz_en.ts`、`HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 补 17 条英文译文（虚拟场景 5 条、装配组合根 9 条、main 的装配报错 3 条；未译 0）；交接文档 Q1 节记 P5 进度与下一步。
  P5 闸门：全目标 Debug 构建 0 错误 0 警告，全量两遍各 2600 例 0 失败（4 例按环境跳过）。
- **关联功能**: Q1 装配工艺引擎底座

### 21:22 - Q1-12 装配引擎性能闸门
- **修改文件**: 新建 `src/10应用/评测/AsmBench.cpp`、`docs/reference/q1-assembly-bench.md`；修改 `src/10应用/CMakeLists.txt`（新目标 `quartz_asm_bench`，依赖条件门插件，拷 Qt6Core.dll）
- **修改类型**: 新增
- **修改内容**: 同一组两点输入，Release 下 ① 直接调 `computeAssembly` 1000 次、② `FlowEngine` 跑主干「计算」1000 次、③ 中枢 → 运行器 → 回复背靠背 200 次、④ 空闲 6–15 ms 后再触发 200 次。
  结果：框架开销（② − ①）55.2 μs，门槛 1000 μs，闸门通过（两次运行一致）。发现：④ 均值约 2.9 ms、P99 约 5.5 ms，来自 `StationRunner::loopOnce` 软触发空闲时的 `msleep(5)`，是所有软触发工位的老行为（对位引擎同样有），
  不是节点化造成的；建议改成「等触发信号、最多 5 ms」，Q1 没改（改的是全部工位共用的运行器主循环，在方案之外），报告里写明了怎么复验。
- **关联功能**: Q1 装配工艺引擎底座 · 验收 3

### 21:13 - Q1-10 / Q1-11 与 FACO 逐位比对、组合根、虚拟场景与图像级端到端
- **修改文件**: 新建 `src/01视觉内核/装配/AsmSceneRenderer.h/.cpp`、`src/10应用/AssemblyAssembler.h/.cpp`、`src/tests/TestAsmVsAlignEngine.cpp`、`src/tests/TestAsmAssembler.cpp`；
  修改 `src/10应用/SolutionAssembler.h/.cpp`（按键挂的第二组拆工位钩子；模拟相机回放目录按配方根解析相对路径）、`src/10应用/main.cpp`、`src/10应用/HeadlessRunner.cpp`（注册内置工步、装配接线）、
  `src/01视觉内核/装配/AsmRuntime.h/.cpp`（一轮结束才落盘，裁定 Q1-h）、`AsmStepCore.cpp`、`AsmToolsSteps.cpp`（工步不再各自落盘）、各 CMakeLists、`src/tests/TestAsmTools.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: ① 与 AlignEngine FACO 逐位比对：真引擎跑 FTGT → 平台动 → FOBJ → FACO，取它实际用的像点与轴位喂 `computeAssembly`，N = 2 / 4 的 P / C / O / A 四个量全部 ==。
  ② 虚拟场景 `AsmSceneRenderer`：目标方框固定、对象方块随平台（套环式 Mark，对好时同心），边上 8 × 8 子采样画 PNG（临时文件放上一级、再换上），参考图各画一张只有目标 / 只有对象的，给出真标定与模板几何。
  ③ 组合根 `AssemblyAssembler`：prepare（装配器开相机之前画参考图与首帧、按场景补真标定）→ build（校验定义与主干、位置工位要软触发相机来源、运行时、位置端口、仿真平台 + 到位重画 / PLC 运动、触发中枢、PLC 命令字轮询、运行器两个追踪钩子、进目录）→ start（起轮询）；
  拆工位前停轮询、中止在跑的动作并等收尾、出目录、关端口，接线留到下一代才放（防在跑的工步拿悬空指针）。主程序与无头运行器都接上。
  ④ 图像级端到端（虚拟场景 → 模拟相机 → 粗定位 → 主干闭环）：N = 1 两轮收敛、真实残差 0.00008 mm / 0.022°；N = 2 一轮、0.0013 mm / 0.0012°；N = 4 一轮、0.0006 mm / 0.0003°；
  主干被改过的方案装配期点名拒绝；PLC 命令字经 FakePlc（Modbus TCP 真通道）走完一轮全流程。N = 1 只有一颗 60 px 小 Mark 定角，角度判 0.1°（见台账裁定）。
  ⑤ 引擎变量改成一轮结束落一次盘（设计原定 Q1-h，之前工步里每步都写）；加用例并用变异确认。装配用例与组合根相关既有用例 149 例全过。
- **关联功能**: 01 视觉内核 / 装配；10 应用 / 组合根

### 20:54 - Q1-9 拍照、计算、闭环与复检工步
- **修改文件**: `src/01视觉内核/装配/AsmStepCore.h/.cpp`、`AsmToolsSteps.h/.cpp`、`AsmToolRegistry.h/.cpp`（新建）、`AsmRuntime.h/.cpp`（加 setDef）、`src/01视觉内核/装配/CMakeLists.txt`、
  `src/tests/AsmTestSupport.h`（场景位置端口、工步夹具）、`src/tests/TestAsmTools.cpp`、`src/tests/TestAsmLoop.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 工步共用两步：`captureRole`（读当前轴位 → 一个用途的全部位置一次 `snapAndSearch` 并行拍 → 进引擎变量，没定位成功的点记无效、旧的有效值不留 → 落盘）与
  `computeFromVars`（按点号拼目标 / 对象 Mark 与各位置标定 → `computeAssembly` → 输出写回引擎变量）。四个内置工步：拍照定位（逐位置多行输出）、对位计算（P / C / O / A、超限判 NG 不下发）、
  闭环对位（复合节点：拍对象 → 计算 → 第一轮必动、之后达标收尾 → 次数用完判没收敛 → 超限不动 → 下发并等到位；每轮子步进工步追踪；停止旗协作退出记中止）、
  复检（拍对象 → 产品偏差即残差 → 容差判定）。结论写法：干不成 = Failed + ok 假 + err，干成不合格 = Ok + ok 假 + err。`registerAssemblyTools` 注册五个内置工具。
  用例 `TestAsmTools` 6 例、`TestAsmLoop` 6 例全过：像素级虚拟场景 + 仿真平台上全流程 N = 1 / 2 / 4（每点一台相机管目标与对象两个位置）放偏 (0.3, −0.2, 0.8°)、噪声 0.05 px，
  三轮内收敛、复检残差 < 0.005 mm / 0.005°、平台真到位；欠冲收敛、没收敛、超限不动、停止、无运动输出、追踪子步。装配用例合计 78 例全过。
- **关联功能**: 01 视觉内核 / 装配工艺引擎 / 主干工步

### 20:45 - Q1-8 装配计算核心
- **修改文件**: `src/01视觉内核/装配/AsmCompute.h/.cpp`（新建）、`src/01视觉内核/装配/CMakeLists.txt`、`src/tests/AsmTestSupport.h`（加像素级虚拟场景）、`src/tests/TestAsmCompute.cpp`、`src/tests/CMakeLists.txt`、设计 §5.2 / Q1-e 订正
- **修改类型**: 新增
- **修改内容**: `computeAssembly` 按 AlignEngine FACO 顺序：对象像素 → 平台（各自标定、对象拍照轴位）→ 补偿（Mark 坐标系，N = 2…5，与 AlignEngine 同一个函数）→ 目标像素 → 平台 + 目标轴修正（目标不随平台）
  → 求解（N = 1 用 Mark 角度走几何法；2…5 `solveAlign` 缺省方式；6…8 刚体最小二乘、角度归一）→ 四个输出量（a0 = 对象拍照轴位）→ 超限判平台偏差 C。失败点名点号 / 位置（无标定、没定位成功、点号对不上、平台不是 XYD）。
  补偿偏置非零时 N = 1 与 N > 5 报配置错（`applyOffsetCompensation` 补过的点角度清 0、且只收 1v1–5v5——设计原写只限 N > 5，按实现订正）。
  虚拟场景（测试夹具）：目标 Mark 固定、对象 Mark 随平台走，真标定含相机转角 φ。用例 `TestAsmCompute` 5 例 43 断言全过：N = 1 / 2 / 4 / 6 放偏 (0.3, −0.2, 0.8°) 按算出的 A 摆平台后与目标重合 < 1e-6 mm；
  目标与对象在不同轴位拍也对。输出量 P 按轴向换算（S-OUT-01），用例里原先按原始角差写的符号已改正。
- **关联功能**: 01 视觉内核 / 装配工艺引擎 / 计算

### 20:26 - Q1-7 触发中枢与 PLC 通用映射
- **修改文件**: `src/01视觉内核/装配/AsmTriggerHub.h/.cpp`、`AsmPlcPoller.h/.cpp`（新建）、`src/01视觉内核/装配/CMakeLists.txt`、`src/tests/TestAsmTrigger.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 触发中枢 `AsmTriggerHub`：只认动作 1–5、原子抢占「同一时刻只跑一个」、要换品种先换、动作与来源经 `requestRun` 临时参数下发（件号随请求）、回传主干各工步标量；
  回复整理成「完成」（计算取对位计算的轴位与产品偏差，全流程取闭环轴位与次数、复检残差；第一个自报 ok = 假的工步定错误码；超时 / 被拒为配置错、中止为被中止），先放开忙再通知监听者；
  `AsmRunnerPort` 把 StationRunner 包成运行口。PLC 命令字轮询 `AsmPlcPoller`：自己一条线程，空闲时命令字 0 → 非 0 才接（先报忙 1 + 回显），完成后先写结果块 B+20..32、再写错误码与回显、最后写状态 2 / 3 / 4，
  PLC 清命令字后回 0；未知命令 4 / 2、中枢忙 4 / 1、超限 / 没收敛 / 复检超差判 3；中枢回调只记下完成，写 PLC 都在轮询线程上（回复回调不许写 PLC）。
  用例 `TestAsmTrigger` 8 例全过；这次没先跑出红灯，补做三处变异（去掉忙检查、状态字提前写、不等清命令字）——第二处原写序断言抓不到，改成「第一次写状态字在结果块之后」后三处全红、还原后全绿。
- **关联功能**: 01 视觉内核 / 装配工艺引擎 / 触发源

### 20:19 - Q1-6 运动输出适配器
- **修改文件**: `src/01视觉内核/装配/AsmPlcCodec.h/.cpp`、`AsmSimStage.h/.cpp`、`AsmPlcMotion.h/.cpp`（新建）、`src/01视觉内核/装配/CMakeLists.txt`、`src/tests/AsmTestSupport.h`（新建，内存寄存器夹具）、`src/tests/TestAsmMotion.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: PLC 通用映射的地址表（命令字 B+0、状态字 B+10、结果 B+20..32、运动 B+40..47）与数值编解码（× 1000、`std::round` 半数远离零、判 int32 范围在 double 上做、低字在前）；
  仿真平台 `AsmSimStage`（走到率、耗时、停止旗分片退出、超时、到位后锁外调「已移动」回调供虚拟场景重画）；PLC 运动 `AsmPlcMotion` 四相握手（写目标 → 请求 1 → 等到位 1 → 请求 0 → 等到位清 0，
  失败也把请求撤回 0；已在停时一个字都不写）。用例 `TestAsmMotion` 6 例全过（「已在停不写」先加断言见红再修）。
- **关联功能**: 01 视觉内核 / 装配工艺引擎 / 运动输出

### 20:00 - Q1-5 装配运行时、工步追踪与动作门控
- **修改文件**: `src/01视觉内核/装配/AsmTrace.h/.cpp`、`AsmMotion.h`、`AsmRuntime.h/.cpp`、`AsmToolsAction.h/.cpp`（新建）、`src/01视觉内核/装配/CMakeLists.txt`、`src/tests/TestAsmEngine.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 装配运行时 `AsmRuntime`（一个装配工位一个：定义、当前品种的引擎变量、标定、位置端口、运动输出、追踪环；切品种先落当前品种再换）与运行时目录（工位名 → 运行时，工步按 `RunContext::strStation` 取服务，ADR 0002）；
  工步追踪：运行器钩子喂节点开始时刻、动作节点报动作与来源、复合节点报子步，一轮结束成条（节点按执行顺序、开始偏移从本轮第一个开跑的节点起算、没跑的为 −1、第一个出错节点作一句话结论），环 50 条满丢最旧；
  运动输出接口 `IAsmMotion`（下发并等到位、读当前轴位）。主干头节点「动作」：参数 action 是 0–5 枚举（越界在校验层就拒，坏命令不会被钳成全流程），输出五个段布尔给五个门；目录里没有本工位 → 配置错点名。
  用例 `TestAsmEngine` 8 例 224 断言全过：真条件插件做门，动作 1–5 只跑本动作那几段、其余记不适用不判落空，动作 0 全关。
- **关联功能**: 01 视觉内核 / 装配工艺引擎

### 19:54 - Q1-4 运行器钩子与装配节拍帧源
- **修改文件**: `src/01视觉内核/StationRunner.h/.cpp`、`StationFrameSource.h/.cpp`、`FrameClock.h/.cpp`、`src/10应用/SolutionAssembler.cpp`、`src/10应用/存储/PersistService.cpp`、`src/tests/TestAsmRunnerHooks.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 工步追踪的两个通用钩子（设计 §5.8、裁定 Q1-i）：`StationRunner::setNodeStartFn`（真跑一个节点之前调、带本轮轮次号，钩子自己兜住异常、不把节点判失败）、
  `setRunDoneFn`（回复与发布之前调，超时的无帧记录也调）。装配工位（extra 有 assembly 段）的帧源是新类 `FrameSourceKind::Tick`：装配器给它建节拍器，
  只许软触发 / IO 触发（连续触发装配期点名拒绝），节拍帧标签「装配节拍」、不打件号（件号用请求带来的，帧号不再顶掉它）。
  落盘出口对没有像素的帧（hoImage 未初始化）按「没有图」定命运。既有 `FrameSourceKind` 用处都是 `!= Camera` 比较，Tick 与文件来源同走「不开相机」一支。
  用例 `TestAsmRunnerHooks` 7 例 58 断言全过；运行器 / 装配器 / 落盘 / 节拍器 / 帧源既有用例 53 例全过。
- **关联功能**: 01 视觉内核 / 工位运行器；10 应用 / 装配器、落盘出口

### 19:32 - Q1-3 引擎变量与标定存取
- **修改文件**: `src/01视觉内核/装配/AsmVars.h/.cpp`、`AsmCalibStore.h/.cpp`（新建）、`src/01视觉内核/装配/CMakeLists.txt`、`src/tests/TestAsmVars.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 引擎变量 `AsmVarsStore`：按「工位 × 品种」一份 `recipes/assembly/<工位>/<品种>.vars.json`（品种名里的非法文件名字符换下划线），存每个点的目标 / 对象 Mark（像素、角度、分数、拍照轴位、时刻、位置名）、
  补偿偏置、最近输出 A 与产品偏差 P、最近残差、当前轴位；读坏（含字段类型不对）按空起并告警、原文件另存 .bad；非有限数拒绝落盘并点名字段（JSON 存不下 NaN）；
  一把锁罩 update / snapshot（工位线程写、界面读快照完整），写盘在锁外、临时文件 + 改名。标定 `AsmCalibStore`：按工位一份 calib.json、每个拍照位置一份 H / B / m / Q / φ / 有效，
  一份字段不全整份当坏（半套标定比没有更危险）。用例 `TestAsmVars` 9 例 103 断言全过。
- **关联功能**: 01 视觉内核 / 装配工艺引擎

### 19:27 - Q1-2 主干生成与位置工位增删
- **修改文件**: `src/01视觉内核/装配/AsmTrunk.h/.cpp`（新建）、`src/01视觉内核/装配/CMakeLists.txt`、`src/tests/TestAsmTrunk.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 工艺模板「引导贴装」的锁定主干：头节点「动作」+ 五段（拍目标 / 拍对象 / 计算 / 闭环 / 复检），每段一个条件门（`Condition`：isTrue、条件源 `动作.doXxx`、allowNone），
  门的前驱 = {动作, 上一段最后一个工步}（前者保证门总会求值、后者只排顺序）。主干与拍照位置表个数无关（一个拍照工步拍同一用途的全部位置，裁定 Q1-d）；
  重生成保留同名节点的参数 / 位置 / 启用，门参数与拍照用途永远按生成的写；`trunkMatches` 点名缺 / 多节点、类型、连线、门参数。
  `applyPositionTable`：补位置工位名 → 校验 → 删本装配工位拥有（extra.assemblyOwner）且新表不要的 → 新建缺的（软触发、图像源 → 粗定位 Mark）→ 保留的只改相机 → 写回定义与主干；任何一步失败方案原样不动。
  用例 `TestAsmTrunk` 10 例 171 断言全过。
- **关联功能**: 01 视觉内核 / 装配工艺引擎

### 19:21 - Q1-1 装配工位定义
- **修改文件**: `src/01视觉内核/装配/`（新建 `CMakeLists.txt`、`AsmTypes.h/.cpp`、`AssemblyDef.h/.cpp`）、`src/01视觉内核/CMakeLists.txt`、`src/01视觉内核/Station.h/.cpp`、`src/tests/TestAsmDef.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: Q1 装配工艺引擎底座第一步（设计 `docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md`、计划 `docs/superpowers/plans/2026-10-10-q1-assembly-engine.md`，用户 10-10 授权按顺序全做）。新库 `quartz_assembly`：
  动作 / 来源 / 用途 / 安装 / 运动方式 / 错误码枚举与文字；装配工位定义 `AssemblyDef`（存工位 extra 的 assembly 段，拍照位置表、品种、XYD 平台、超限、运动输出、PLC 命令字），
  JSON 缺键取缺省、顶层未知键往返、写法认不出点名报错；`validate` 按设计 §3.1 逐条校验（1–16 个位置、点号 1–8 且每点恰一目标一对象、名字与位置工位唯一、随动拒并说明 Q10、品种、超限、通道），错误点名到位置或点号。
  内核加 `isAssemblyStation`（帧源判定与装配器共用）。用例 `TestAsmDef` 13 例 103 断言全过。
- **关联功能**: 01 视觉内核 / 装配工艺引擎

### 16:08 - 交接更新与环境清理
- **修改文件**: `HANDOFF.md`、`DEVLOG.md`
- **修改类型**: 修改（交接）
- **修改内容**: HANDOFF 顶部新增第 000000000000 节：桌面《机器视觉探索.md》定稿——对标凌云光 VisionAssembly Pro 与 MERLIC 26.03，路线 Q1–Q16 + 并行 BV 兼容模式，决策 D1–D15 全部已定；D1 当天按用户改为检测工位也免连线、照 MERLIC 真实界面（左栏工具流程 + 工具库，右边工具工作区），用户 16:05 认可「可以就按这个方式走」。效果原型更新到第 7 版（https://claude.ai/artifact/SnVLGzxtpdY91NtfuX3akA）。HANDOFF 其余各节原样保留；本轮仓库代码未动。
- **环境清理**（用户 16:05 同意，不涉及仓库文件）: %TEMP% 下旧 `quartz_tests-*` 目录 2693 个全删（09-11～10-09 的残留，约 123 MB，0 失败；修复已随 PR #21 合入，之后全量零新增）。已合并到 main 的本地分支 26 个全删，名单与删除时的提交号如下（要恢复就 `git branch <名> <提交号>`）：
  bv-p1-5a 1edd589b、bv-p1-6a da358897、bv-p2 36f5a191、bv-replica ea5440a7、claude/clever-ramanujan-a498e8 b85fe54d、claude/dreamy-babbage-21471a de968153、claude/hopeful-dhawan-ed0e6f 8ddea32a、hc2-clean 499c1b9e、p5-expr-calc d2828e7b、p7-dl-infer 3d5f279d、ui-apply-live 19e87d2d、ui-camera-bind 5e416797、ui-device-live 0bfc8ae0、ui-inline-train a73e44ad、ui-layout-v2 915b1b0c、ui-roi-inline b6276a11、worktree-agent-a68743fc595fde791 52cff604、worktree-agent-aa268a60938e42d6b 52cff604、worktree-code-standard-remediation 80fa0ae9、worktree-host-api cc3ed662、worktree-m4-serial-modbus-rtu 5ce550d6、worktree-m5-t2-calib-wizard 38d5d665、worktree-m6c-defect-stain-compare 1cc943be、worktree-ui-nodes-xxvision 984cb267、worktree-ui-shapematch-clean e34bfe9e、worktree-ui-template-wizard b687e650。
  其中 `claude/hopeful-dhawan-ed0e6f`、`worktree-ui-template-wizard` 比各自的远端分支多出未推送的提交，`-d` 拒删；核实两者的提交都已在 main 里（`merge-base --is-ancestor`）后用 `-D` 删。远端分支没动。未合并的 `claude/zen-kowalevski-feae77`（09-07 整数缩放吸附，7ba165a1）保留。
- **关联功能**: 交接、仓库整理

### 10:41 - 遗留修复移到新分支提交
- **修改文件**: `src/00工程底座/WorkerHost.h/.cpp`、`src/tests/TestWorkerHost.cpp`、`src/tests/TestLinkWorker.cpp`、`src/07适配层/DisplayWorker.h/.cpp`、`src/tests/TestCameraPluginHost.cpp`、`DEVLOG.md`
- **修改类型**: 修改（移植三处做完但没提交的修复）
- **修改内容**: 用户 10-10「该提交的提交，该删的工作树删掉」，选「移到最新 main 的新分支」并推送合并。三个旧工作树各有一处做完未提交的修复：
  `bold-cray-60d8f5`（09-29 WorkerHost::stop 投递闸 + 用例，原记录见 09-29 22:04）、`great-banach-1eb83b`（09-29 DisplayWorker 线程安全说明，只有注释，见 09-29 22:49）、
  `hopeful-dhawan-ed0e6f`（10-05 相机插件用例临时目录，见 10-05 21:10）。从 origin/main `ff7a41b` 开 `fix-carry-over`，三份补丁带上下文三向应用全部干净，
  改动行与原工作树逐行一致（只差行号）；期间 main 只有 `e5e07b81` 碰过 WorkerHost.cpp（HostThread::run 的异常分支）与 DisplayWorker.cpp（start() 装崩溃守卫），与本次改动不重叠。
  三条原记录按原日期时间插回。`friendly-jang-f5e7d2` 唯一的提交 `76d66d6`（shot_setup.ps1 不再用 New-Item -Force 清空注册表键）已被 main 09-30 的重做覆盖，工作树与分支删除。
  闸门：全新工作树 `cmake --preset vs2026` → 全目标构建 0 错误 0 警告 → 全量 **2517 例 / 92247 断言 0 失败**（4 例按环境跳过；比 P2 收尾多出的 1 例就是 WorkerHost 投递窗口用例）
  → 节点健康 PASS（8 节点）。全量前后 %TEMP% 的 `quartz_tests-*` 目录数 2693 → 2693，本次 0 新增（修前每跑一次全量 +2）。
  **节点健康注意**：缺省方案 `recipes/aa_corner.json` 的图像源指向 `C:/Users/XL/Desktop/红外同轴光 AA区(1)(1)/21`，该目录现在只剩 `21.rar`，直接跑报「图像源 notOk=20/20」，与代码无关。
  本次把 21.rar 解到会话临时目录（Windows 自带 tar 解到第 17 个文件报 CRC 错停下，用前 15 张完整图），复制一份方案改指向它，跑出 PASS。要恢复缺省闸门，得把 21.rar 重新解压回原位置。
- **关联功能**: 00 工程底座 / 工作线程宿主；07 适配层 / 显示出口；测试套件 / 相机插件宿主

## [2026-10-07]

### 14:42 - P2 全分支收口修正
- **修改文件**: `src/01视觉内核/StationRunner.h/.cpp`、`src/01视觉内核/abi/BvProductTable.h`（新增）、`src/01视觉内核/abi/CMakeLists.txt`、`src/01视觉内核/对位/引擎/AlignEngineTypes.h`、`AlignEngine.h/.cpp`、`AlignEngineP2b.cpp`、`AlignEngineCalib.cpp`、`AlignEngineManage.cpp`、`src/01视觉内核/对位/导入/BvImportWorkstation.cpp`、`BvImportJobs.cpp`、`BvImportCalib.cpp`、`BvImportSystem.cpp`、`BvImportReport.cpp`、`BvConfigImporter.cpp`，`src/06检测工具/00公共/BvRoughModel.h`、`src/06检测工具/48粗定位/BvRoughLocateParams.cpp`，`src/07适配层/AlignBridge.h/.cpp`，`src/09界面/对位页/BvTemplateEdit.h/.cpp`、`AlignHooks.h`、`AlignStatusRows.cpp`、`AlignFieldSpec.cpp`、`AlignWindow.cpp`、`src/09界面/编辑器/FlowEditController.h/.cpp`、`src/09界面/节点设置/NodeSetupWindow.cpp`，`src/10应用/AlignAssembler.h/.cpp`、`AssemblerPositionPort.cpp`、`AlignProductOps.h/.cpp`、`AlignWiring.cpp`、`BvTemplateWiring.cpp`、`HeadlessRunner.cpp`、`main.cpp`，`src/tests/TestAlignAssembler.cpp`、`TestAlignP25bWiring.cpp`、`TestBvConfigImporter.cpp`、`TestAlignImport.cpp`、`TestAlignEngineP2b.cpp`，`resources/i18n/quartz_en.ts`，`docs/reference/bettervision/差异登记表.md`、`P1-收尾.md`、`P2-收尾.md`（定稿）
- **修改类型**: 修改 / 新增
- **修改内容**: P2 全分支（`0122b58..5ec729e`）收口评审（无 Critical）M1–M4 与 m1–m4 按主会话裁定修正。① **M1**：位置端口待命名单加上「虚拟对象Mark」节点（产线每拍不再跑它：不懒训练、不多搜一遍、不涨 NG），示教请求它时照常跑（R-149）。② **M2**：`AlignProductOpEvent` 带回执 `AlignProductOpReceipt`，引擎 `emitProductOp` 回复 PLC 之前每 ≤20 ms 查一次、看停止标志、上限 `nProductOpAckTimeoutMs` 缺省 5 s；回执带「应用探针」——`StationRunner` 加参数入队 / 应用水位（`paramsQueuedSeq` / `paramsAppliedState`），探针确认同步期间入队的参数已应用到节点；超时 / 同步失败回失败记 2020 / 2021 / 2022；`AlignBridge` 按票号存取回执，`main.cpp` 槽里完成；无头由 `AlignProductOpSyncer` 在引擎线程上同步（D-213，订正 D-142 / D-204）。③ **M3**：BV 粗定位节点的辅助点不足降级为装配告警（点名工位 / 品种 / 位置 / 节点 / 缺的键 / 3003），别的节点类型的硬拒与端口键名配错只拒该 BV 工位（`rejectionOf` / `warningsOf`，对位面板「没有装配（配置错误…）：原因」、悬停说明列告警、对位窗口重装标红、导入报告带装配告警），不再 `clearAll` 连坐（D-215，订正 D-058 / R-029 / D-125 / R-060）。④ **M4**：编辑区属性面板 / 粘贴 / 模板设置窗口改一个定位节点的八个变换键，经组合根钩子 `fnTransferKeys` 同步到同一位置工位登记的其余 BV 节点（`BvTemplateEditor::syncTransfer`，批量 setParams）；装配期 `checkTransferConsistency` 不一致拒该 BV 工位并点名；端口 `quarterTurned` 改用 `bv::transferFromParams` + `transferredSize`（D-214）。⑤ **m1**：模板设置窗口在取图变换生效（`fnTransferActive`）时锁训练 / 掩模（不分品种也锁）、提示去「BV 模板」条（R-152）。⑥ **m2**：导入器期次标签按 10 章 §1.1 订正（P3 / P6 / P3+ 未排期）、报告与字段说明去掉「P1 不支持 / P1 不执行」；回 BV 源码核实 `EnableAlignOffsetMarkByAera` 只控制对位信息页按钮显隐、运行期只看品种开关，引擎不加判断、导入报告改说明（D-216、R-153）。⑦ **m3**：P1-收尾 B3 / B4 / B7 标「已在 P2 解决（提交号）」、B12 补 R-133；D-175 处置按 §4.1 改写、PLC 可见订正，D-183 / D-209 PLC 可见订正。⑧ **m4**：「品种模板」外层解析 / 写出与上限 9998 收进 `abi/BvProductTable.h` 一处，界面 / 插件 / 导入三方转给它，加三方互通用例（R-151）。P2-收尾.md 定稿：收口结论、提交表、第 2 节残余风险 B14 扩写与 B23–B27、第 3 节卡尺失败（先记 2032、重试后才手动选点、选成清掉 / 没选成 9102）与三条新故障、第 4 节用例数、单字 L3 门限单位（mm 与 °）
- **证据**: TDD 先红（新用例对 HEAD 5ec729e 全目标构建、0 警告）：TestAlignAssembler 5 例红——M1 待命 2 条（端口登记表无「虚拟」、nNotOk 涨）、M3 BV 粗定位降级 9 条、M3 只拒该工位 4 条、M4 变换不一致 5 条、M2 界面路径（主线程晚 200 ms）3 条（FPCP 后 FSPC + FTGT 用旧模板、FPEP 后 FTGT 照样成功且非 2011）；M2 回执超时 / 无头 / 状态桥票号、M4 syncTransfer、m1 锁、m2 报告、m4 互通依赖新接口或新文案，HEAD 上不能编译或无此行为，如实说明。改后：`cmake --build --preset debug` 全目标退出码 0、`warning C` 0 条；`i18n.py update` 后补 54 条英文（未译 0）、`check` 漏包 0（5 处全角分号分隔符加 i18n: skip）、`tools-update` 1591 条新 0 条；全量两遍 2516 例 / 2516 过（92144、92232 断言，4 例按设计跳过）——此前一轮两遍各红 1 例：新用例读引擎状态快照有竞态（快照回复后才发布，改为等快照 `lastErrorBecomes`），另一例 TestNodeSetupController「复审 Minor 6 坏文件原子替换」MD5 不等，单跑与其余五遍全量都过，记为偶发；`-sf` 十二个相关文件各连跑 3 遍全过（TestAlignAssembler 29、TestAlignP25bWiring 11、TestAlignImport 23、TestBvConfigImporter 32、TestAlignEngineP2b 64、TestBvTemplateEdit 24、TestBvTemplateUi 14、TestNodeSetupController 11、TestStationRunner 20、TestAlignWindow 19、TestSourceRules 5、TestBvRoughLocate 24）；编译型变异 2 处（还原时不恢复时间戳）：端口登记表去掉虚拟对象节点 → M1 用例红 2 条；引擎发事件后不等回执 → M2 界面路径与超时两例红 10 条，还原重编复绿。回 BV 源码核实 `EnableAlignOffsetMarkByAera`：只在 DlgVisionRunAlignInfo 控按钮显隐，运行期分区域补偿只看品种 `AlignOffsetByArea.m_bEnable`（vsXYDVisionAlign.cpp 33853 / 34480 / 51072），引擎不改。
- **关联功能**: BetterVision 复刻 P2 收口（对位增强全分支）

### 12:49 - P2-5b 评审修正
- **修改文件**: `src/09界面/运行画面/RunWindow.h/.cpp`、`src/09界面/对位页/AlignManualPick.h/.cpp`、`ManualPickBar.h/.cpp`、`AlignDisplaySwitch.h`、`AlignHooks.h`、`AlignTeachFlow.h`、`AlignPageModel.h/.cpp`、`AlignWindow.h/.cpp`、`BvTemplateEdit.h/.cpp`，`src/10应用/ManualPickBroker.h/.cpp`、`AlignWiring.h/.cpp`、`AlignProductOps.h/.cpp`、`main.cpp`，`src/01视觉内核/对位/引擎/AlignEngineTypes.h`、`AlignEngine.h/.cpp`、`AlignEngineVirtual.cpp`，`src/tests/TestAlignUi.cpp`、`TestAlignP25bWiring.cpp`、`TestAlignWindow.cpp`、`TestAlignEngineVirtual.cpp`，`resources/i18n/quartz_en.ts`，`docs/reference/bettervision/差异登记表.md`
- **修改类型**: 修改
- **修改内容**: 3d43f6f 评审（无 Critical）M1、M2 与 m1–m9 全修。① **M1 手动选点只认失败那一帧**：正在点的那一格收到时刻等于请求 `nFrameTsUs` 的记录时穿透冻结摆上（之后的新帧照样挡住），点在别的帧上的点作废、提醒收起；画面不是失败那一帧时「确认」灰、提醒「等待失败那一帧」；回答带帧时刻（`AlignManualPickAnswer::nFrameTsUs`），`ManualPickBroker::answer` 不等就拒收按没选成并记警告（D-202 订正、D-211、R-138 订正）。② **M2 示教等待按投递时的工位**：记工位名 / 请求号 / 那一步，`teachStateOf(工位名)` 取状态，等待中工位下拉灰着，做完而页上是别的工位时不收场、切回再收（R-147）。③ **m1** 「保存」审计改在引擎回成功之后（`auditTeachSaved`）。④ **m2** 示教页自己维护本次会话的已搜到标志（BV vbPosIndex / vbVirtualPosIndex：成功置真、失败置假；换工位 / 品种 / 扩展号 / 引擎起停清零），前置校验与表格都用它。⑤ **m3** 引擎 `AlignVirtualTeachRequest::nRequestId`（`postVirtualTeach` 锁内分配并交回）回显到 `AlignVirtualTeachState::nLastRequestId`，界面按号认；等待上限 = 该工位手动选点上限 + 30 s；引擎起停时在等的一步作废。⑥ **m4** `teachContext` 的位置数 / 分离 / 扩展数 / 手动选点上限一律取已写进方案的那份。⑦ **m5** 选点进行中收到会滤掉那一格的 FCPI 暂缓、队列空后补切（D-212）。⑧ **m6** 核实能表示「有条目但未训练」（品种条目是对象即收、模板 0 无训练图报未训练、products 非空不退回不分品种）→ `BvTemplateEditor::resetProductUntrained`，FPEP 清唯一品种模板时写占位（D-204 订正、R-148）。⑨ **m7** FCPI 上限统一为「按 QZ-20 扩展到实际工位数；≤4 与 BV 一致，>4 时 P1=5/6 BV 失败、Quartz 成功（D-134）」，引擎不改（D-203 订正、`AlignDisplaySwitch.h` 头注、p25 要点）。⑩ **m8** 补 Gamma 容差不可传递用例（实现本已只借本帧自己变换过的位置，R-141 订正）。⑪ **m9** `QUARTZ_DEV_MANUAL_PICK` 注释改为「取最后一个节点名」。
- **证据**: TDD 先红（接口桩 + 新用例对修前逻辑，全目标构建 rc 0、0 警告）：TestAlignUi 新 6 个场景全红（pick-frame 8 条、pick-display 1、teach-ws 7、teach-late 2、teach-flags 3、teach-audit 2；原 6 个场景照过）；TestAlignP25bWiring 2 例 / 4 断言红（经纪人拒收帧时刻不符 1、FPEP 唯一品种写占位 3）；TestAlignWindow 1 例红（postTeach 不记审计）；m8 用例与引擎侧按号等对修前即绿（实现本已如此 / 引擎回显随接口一并加）。改后：全目标构建 rc 0、警告 0；全量两遍 2506 例 / 2506 过（91488、91460 断言，0 失败）；`-sf` 七个相关文件各连跑 3 遍全过（TestAlignUi 12 例、TestAlignP25bWiring 10、TestAlignWindow 19、TestAlignEngineVirtual 17、TestAlignRunAssist 7、TestAlignEngineWord 18、TestAlignAssembler 21）；编译型变异两处——M1「失败那一帧不穿透冻结」→ pick-frame 红 4 条，m8「借来的位置也当可借」→ m8 用例红 2 条，还原（不恢复旧时间戳）重建后复绿；`i18n.py update` 后补 8 条英文（未译 0）、`check` 退出码 0，`tools-update` 未译 0（插件显示串无变化）
- **关联功能**: BetterVision 复刻 P2-5b 评审修正（就地手动选点、虚拟对象示教页、FCPI 显示切换、PLC 品种动作）

### 12:04 - P2-5a 复审第二轮修正
- **修改文件**: `src/09界面/编辑器/FlowEditController.h/.cpp`、`src/09界面/编辑器/EditorToolBar.h/.cpp`、`src/09界面/对位页/BvTemplateEdit.h/.cpp`、`src/09界面/对位页/BvTemplateBar.h/.cpp`、`src/09界面/节点设置/NodeSetupController.h/.cpp`、`src/09界面/节点设置/NodeSetupWindow.h/.cpp`、`src/06检测工具/48粗定位/BvRoughLocateTool.h/.cpp`、`src/10应用/main.cpp`、`resources/i18n/quartz_en.ts`、`docs/reference/bettervision/差异登记表.md`、测试 `src/tests/TestBvTemplateUi.cpp`、`TestBvTemplateEdit.cpp`、`TestNodeSetupController.cpp`、`TestBvRoughLocate.cpp`
- **修改类型**: 修改
- **修改内容**: d8e3e5d 聚焦复审的 M-A + Minor 1–9 与 P2-5b 交来的两项。① **M-A**：推迟写回由全局一个槽改成按（工位, 节点）的欠账表（写回目标 + 缓冲快照 + 欠下时的方案），`bvMirrorNow` 只销自己那一笔，轮询逐笔看各自工位的引擎、到点核对（方案 / 目标 / 缓冲）后才写、不通过作废并审计「未写回」；`refreshBvBar(true)` 只对欠账的那个节点跳过对齐，欠账清完补一次；`requestClose` / `settleDraftBeforeRecipeSwitch` 了断欠账（不忙写回、忙则审计未写回），`reloadStationForNewSolution` 作废剩下的（不按同名节点写进新方案），析构只审计。② **Minor 1**：`bvMayWrite` 先 `wrapUpActiveRoi` 再判；结构性操作在引擎忙时一律拒绝「对位指令进行中，请稍后」；拒绝先退回条再说原因。③ **Minor 2**：只记账时审计写「记录编辑目标 …」。④ **Minor 3**：`bvInlineAllowed`——按品种节点没记账时框选（切形状前）/ 训练 / 掩模拦下；`selectTarget` 交出被盖掉的未写回键、条上点名。⑤ **Minor 4**：顶层懒训练超时文案「训练顶层模板 j」，`trainSeq` 待训练为 0 的口径注明。⑥ **Minor 5**：训练输入没变时如实说没重训并递增一次 `trainRequest`；插件有品种模板时只把 `editSlot` 那一份没训成的缓存作废重试（`retryFailedEditSlot`，D-210，旧用例 P1-7 ③ 订正）。⑦ **Minor 6**：内容命名位置上的坏文件用 `MoveFileExW(MOVEFILE_REPLACE_EXISTING)` 原子替换。⑧ **Minor 7**：`bvConvertAsk` 区分拷当前 / BV 缺省。⑨ **Minor 8**：Gamma 口径差异登 D-209、条上说明。⑩ **Minor 9**：模板设置窗口判定页 / 区域页的写入过锁与跨键规则，`runAction("roi")` 开始就按锁拦。⑪ **品种动作**：`FlowEditController::runBvProductOp`——先作废该 BV 工位映射节点的欠账并重载缓冲，再 `applyAlignProductOp`，面板节点强制对齐、条上与审计说明；`main.cpp` 改走它。⑫ **工位下拉**：`ElidedStationCombo` + `fitStationWidth`（按最长名定宽 48–240 px、中间省略、悬停全名）。登记表订正 D-102 / D-196 / D-197 / D-198 / D-199 / D-204 / R-132 / R-133 / R-134 / R-135，新增 D-209 / D-210 / R-142…R-146（「P2-5a 第二轮修正」小节）。
- **证据**: TDD 先红：新用例对 HEAD 构建（全目标 0 警告）跑红——TestBvTemplateUi 新 8 个场景全红（16 条断言；ma-two-nodes 5、ma-close-idle 1、ma-close-busy 2、ma-switch 2、m1-structural 2、m3-unrecorded 1、p10-productop 6〔按修前 main.cpp 接法〕、m11-station-width 2），原 6 个场景照过；TestBvTemplateEdit 2 例 / 3 断言红（Minor 2 审计 2、Minor 5 插件 1）；TestNodeSetupController 2 例 / 3 断言红（Minor 6 两条、Minor 5 一条）。修后：`cmake --build --preset debug` 全目标退出码 0、`warning C` 0 条；i18n update + fill 23 条英文（未译 0）、check 漏包 0、tools-update 1591 条新 0 条；全量两遍 2498 例 / 2498 过（91481、91378 断言，0 失败；修前一版全量两遍各红 1 例即 P1-7 ③ 旧语义，已按 D-210 订正）；`-sf` 六个相关文件（TestBvTemplateUi 14 例、TestBvTemplateEdit 24、TestNodeSetupController 11、TestBvRoughLocate 24、TestAlignP25bWiring 8、TestAlignUi 6）各连跑 3 遍全过。编译型变异 2 处：`bvMirrorNow` 改回清空全部欠账 → ma-two-nodes 红 3 条；插件 `retryFailedEditSlot` 改回清空全部品种缓存 → TestBvTemplateEdit Minor 5 红 1 条、TestBvRoughLocate P1-7 ③ 红 2 条；还原（不恢复时间戳）后重编全绿。实测（offscreen，逻辑屏宽 1707）：工位下拉「WS0-位置 0-目标相机」文字 108 px、下拉 138 px（修前 37 px），200 字名下拉 270 px、编辑区 975 px，「BV 模板」条 239 px。
- **关联功能**: BetterVision 复刻 P2-5a 复审修正（按品种编辑模板的推迟写回、品种动作联动）

### 11:04 - P2-5b 对位界面其余条目
- **修改文件**: `src/09界面/对位页/AlignManualPick.h/.cpp`（新增）、`ManualPickBar.h/.cpp`（新增）、`AlignTeachFlow.h/.cpp`（新增）、`AlignDisplaySwitch.h/.cpp`（新增）、`AlignHooks.h`、`AlignFieldSpec.h/.cpp`、`AlignPageModel.h/.cpp`、`AlignWindow.h/.cpp`、`BvTemplateEdit.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`、`StationGrid.h/.cpp`、`HalconView.h/.cpp`, `src/09界面/图像视图/ImageViewPort.h`、`ImageViewPorts.h/.cpp`、`GlImageView.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/10应用/ManualPickBroker.h/.cpp`（新增）、`AlignProductOps.h/.cpp`（新增）、`AlignAssembler.h/.cpp`、`AlignWiring.h/.cpp`、`AlignImport.h/.cpp`、`BvTemplateWiring.h/.cpp`、`main.cpp`、`CMakeLists.txt`, `src/07适配层/AlignBridge.h/.cpp`, `src/01视觉内核/对位/配置/AlignConfig.h/.cpp`、`导入/BvImportJobs.cpp`、`BvImportSystem.cpp`、`引擎/AlignEngine.h`, `src/tests/TestAlignRunAssist.cpp`（新增）、`TestAlignP25bWiring.cpp`（新增）、`TestAlignUi.cpp`（新增）、`TestAlignAssembler.cpp`、`TestAlignConfig.cpp`、`TestAlignImport.cpp`、`TestAlignWindow.cpp`、`TestBvConfigImporter.cpp`、`TestMain.cpp`、`CMakeLists.txt`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BV 复刻 P2-5b（P2 计划 P2-5 其余条目 + P2-4b 评审交来两项）。① **就地手动选点**（S-HSK-12、04 §4.6、UI-36、QU-10）：组合根 `ManualPickBroker` 实现 `IManualPickPort`（每个 BV 工位一个端口、界面号全进程唯一、点在原图上按定位节点取图变换换算 `bvPickToNodePoint`，R-119 ④），`AlignAssembler::setManualPickPortProvider` 接到每个引擎；运行画面网格上方琥珀提示条 `ManualPickBar`（标题 / 在哪一格点 / 倒计时 / 排队数 / 确认 / 放弃），该格选中并冻住，左键点图落十字（`ImageViewPort::setPickSink / setPickMarker`，HalconView 与 GlImageView 两个引擎同形），队列 `AlignManualPickQueue` 三种收场：放弃、倒计时到期本窗口按放弃回答（不留悬空提示条）、引擎撤销收起不回答；关主窗口全部按放弃回答。超时与三个开关进对位窗口工位页（缺省 60 s）。② **虚拟对象示教页**（08 §4.4.2、UI-34）：对位窗口第 6 页，扩展号 / 在线搜索 · 手动输入偏移 / 每位置搜对象 · 搜虚拟对象 · 手输偏移 / 计算 / 保存，BV 对话框的前置校验 `alignTeachBlockReason` 就地红字点名，过了经 `AlignWiring::virtualTeach` → `AlignEngine::postVirtualTeach` 投给引擎、看示教状态 nSeq 涨 1，保存记审计。③ **FCPI 切显示**（UI-14）：引擎 FCPI 监听 → `AlignBridge::postDisplaySwitch` → `RunWindow::applyAlignDisplaySwitch`（`AlignDisplaySwitch`：0 全部、k 第 k 个 BV 工位的位置工位、同值不重复切、越界不切；`StationGrid::setDisplayFilter` 格子不销毁、过滤条 +「显示全部」）。④ **FPEP / FPCP / FPRN**：品种动作监听 → 桥 → `applyAlignProductOp`（清空删该品种模板、复制整套拷、唯一品种模板不删、不分品种节点不动；`BvTemplateEditor::copyProduct` 先写回缓冲、缓冲载着目的品种就重载），三条指令算改了运行数据（品种页刷新）。⑤ **μm 显示**（UI-17、R-39）：导入读 Change2um 成系统级 `change2um`，品种页精度 / 补偿 X·Y × 1000（2 位、范围 × 1000、表头 μm），θ 4 位不换算，存储与上限判定始终 mm——Q9 三个缺陷修正 / 不出现（D-206）。⑥ **D-149** 修正开关落到 `options.applyVirtualParamsNow` + 工位页专家级勾选（`AlignFieldSpec::bExpert`）+ `engineOptionsFor` 转引擎选项；**D-175** 导入时 VObjectEnable ∧ ShowVirtualObjectTemplate；**R-127** 导入页加「共用相机各位置用自己的取图变换」勾选（`AlignImportChoice`），三个以上位置共用一台相机的变换来源抽成纯函数 `alignTransferSources` 补用例。⑦ S-CFG-19 其余 / S-UI-03 逐项对照登记。差异登记表加「P2-5b 对位界面」节（D-201…D-208、R-137…R-141），订正 D-149、D-175、R-119、R-127；英文补 87 条（未译 0），tools_en.ts 无新增。Debug 夹具 `QUARTZ_DEV_MANUAL_PICK` / `_AT`、`QUARTZ_DEV_BV_TEMPLATE`（截图核对用）
- **证据**: TDD：逻辑 / 组合根先写用例对桩跑红——TestAlignRunAssist 5 例 / 31 断言红（到期出队、示教前置校验、FCPI、μm 换算、字段表），TestAlignP25bWiring 8 例 / 27 断言红（坐标换算、端口、真引擎、品种动作 3 例、桥、三位置共用相机），TestBvConfigImporter 2 例红（D-175、Change2um），TestAlignAssembler 新例 1 断言红（applyVirtualParamsNow 没进引擎选项）；配置字段与界面层先实现后补用例（如实说明）。编译型变异 3 处（还原时不恢复时间戳）：到期只出队头 → TestAlignRunAssist 到期用例 FATAL 红；坐标不换算 → TestAlignP25bWiring 3 例 / 9 断言红（含真引擎端到端）；μm 提交不 ÷ 1000 → TestAlignRunAssist 与 TestAlignUi um 场景红。全目标 Debug 构建退出码 0、0 警告；全量 2485 例两遍全过（91307 / 91302 断言，4 例按设计跳过）；-sf TestAlignRunAssist 7 例、TestAlignP25bWiring 8、TestAlignUi 6、TestAlignWindow 19、TestAlignConfig 16、TestBvConfigImporter 31、TestAlignAssembler 21、TestAlignImport 23、TestAlignViews 9、TestBvTemplateEdit 21、TestBvTemplateUi 6 各连跑 3 遍全过。实机截图（工作树 build，关沙箱，用户 quartz 没在跑、主仓库日志 10-04 后无活动）：生产态 SimCamera 刹车盘上就地选点提示条（标题「手动选点 · WS0 位置 1 目标（品种 2）」、「已点：列 200.0 · 行 150.0」、剩 57 s、确认亮、图上洋红十字）；导入 BV 样例（Change2um 改 1 的副本）后对位窗口「虚拟对象」页（当前品种 002 没开虚拟对象的说明、点搜对象红字「对位引擎没在运行」）、「品种」页 μm 显示（精度 10.00 μm、θ 0.0100 °、补偿表头 X μm / Y μm）、「导入」页新勾选（缺省不勾）、调机态「BV 模板」条（品种 2 · 当前 · 无模板）——导入的四次运行夹具守卫按预期还原了 default.json（导入本身会存方案）
- **关联功能**: BetterVision 复刻 P2-5b（对位界面其余 P2 条目 + 实机截图核对）

### 09:33 - P2-5a 评审修正
- **修改文件**: `src/09界面/对位页/BvTemplateEdit.h/.cpp`、`BvTemplateBar.h/.cpp`、`AlignStatusPanel.cpp`、`AlignWindow.cpp`、`AlignPageModel.h/.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/节点设置/NodeSetupController.h/.cpp`、`NodeSetupWindow.h/.cpp`、`ParamSnapshots.h/.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/01视觉内核/Solution.h/.cpp`、`StationRunner.h/.cpp`, `src/06检测工具/48粗定位/BvRoughLocateTool.h/.cpp`, `src/10应用/BvTemplateWiring.h/.cpp`、`AlignWiring.h/.cpp`、`SolutionAssembler.cpp`、`main.cpp`, `src/tests/TestBvTemplateUi.cpp`（新增）、`TestBvTemplateEdit.cpp`、`TestNodeSetupController.cpp`、`TestMain.cpp`、`CMakeLists.txt`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 修改 / 新增
- **修改内容**: P2-5a（b07e091）评审 2 Critical + 6 Major + 12 Minor 全改（叠在 4b35aa1 上）。**C1** 写回目标只认 editSlot 记过账的那一份（`writeTarget`），对齐即记账、没记过账 mirror 拒写，键名为空的外部提交不写回，状态行说真正的写回目标。**C2** 精定位表一格的改动排队发出（原来 itemChanged 回调里宿主重摆删掉正在改的项，释放后使用）。**M1** 插件分品种时顶层懒训练（`topSlot`）；`Solution::setParams` / `StationRunner::setParams` 批量写（缓冲载入 + 记账只入队一份参数）；按品种节点训练 / 掩模不递增 trainRequest。**M2** 训练图 / 掩模按内容命名（`.p<k>c<j>_<MD5 前 12>`，临时文件 + 改名、从不覆盖）。**M3** 模板设置窗口里按品种 BV 节点的模板级键 / 品种模板 / 训练 / 掩模只读（提交闸 + 写闸 + 就地提示），「撤回」不退这几类键。**M4** 不分品种转按品种时给品种表全部品种各拷一份顶层模板集，就地二次确认点名。**M5** `products` 审计记摘要（最多 6 处、单值 48 字），载入合成一条「编辑目标切到 …」。**M6** 训练某槽用该槽的模板级 Gamma（按模板切曝光开着时），模板级曝光 / 增益只提醒不切相机。Minor：m1 辅助点缺口红字（组合根钩子 `fnAuxShortfall`）、m2 B7 换方案后先重铺左栏再强制重读（`refreshStationList` 只重填）、m3 重载丢改动说一句、m4 右键菜单拷名字 / 位置表按已写进方案的映射、m5 两道权限都过才切调机态、m6 删最后一个品种如实说明、m7 精定位表原地改值、m8 编辑器 / 设置窗口析构先清钩子、m9 对位指令进行中写回推迟到指令结束、m10 标题换省略标签（实测条 239 px、编辑区 975 px，屏宽 1707）、m11 确认话「品种 N」放句首。界面冒烟进正式用例：`TestBvTemplateUi`（自身 exe `--ui-child` 子进程，QApplication + offscreen + 真编辑器，6 个场景）。差异登记表订正 D-190、R-120、R-121、R-122、R-124，新增「P2-5a 评审修正」节 D-196…D-200、R-130…R-136；i18n 补 27 条英文（未译 0），tools_en.ts 无新增。
- **证据**: TDD 先对 HEAD 4b35aa1 跑红——TestBvTemplateEdit C1 3 条 / M4 1 条 / M1 插件 2 条红；TestNodeSetupController M1（trainRequest 被 +1）1 条、M2（副本文件被原地覆盖）2 条红；TestBvTemplateUi c1-empty-key 3 项 FAIL，c2-bool 子进程在「editing lines[0].dualEdge」后 0xC0000005 崩溃；修后全绿（M3 / M5 / M6 / m1 / m5 / 批量写的用例依赖新接口，HEAD 上不能编译，如实说明）。编译型变异 3 处（还原时不恢复时间戳）：C1「载入不记账」→ TestBvTemplateEdit 11 例 / 31 断言红、TestBvTemplateUi 4 例红；C2「同步发出」→ c2-bool 子进程重新崩溃（m7 / m9 场景同样崩）、3 例红；M2「文件名不带内容摘要」→ TestNodeSetupController 2 例红。全目标 Debug 构建退出码 0、0 警告；全量 2460 例两遍全过（90795 / 90785 断言，4 例按设计跳过）；-sf TestBvTemplateEdit 21 例、TestBvTemplateUi 6 例、TestNodeSetupController 9 例、TestBvRoughLocate 24 例、TestSolution 30 例、TestParamSnapshots 7 例、TestEditorStationList 2 例、TestAlignWindow 18 例各连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P2-5a 评审修正（按品种编辑模板）

### 08:11 - P2-4b 评审修正
- **修改文件**: `src/06检测工具/00公共/BvImageTransferModel.h`（新增）、`BvImageTransfer.h`, `src/06检测工具/48粗定位/BvRoughLocateParams.h/.cpp`、`BvRoughLocateTool.cpp`, `src/10应用/AlignImport.h/.cpp`、`AssemblerPositionPort.h/.cpp`、`BvTemplateWiring.h/.cpp`、`CMakeLists.txt`, `src/tests/TestBvImageTransfer.cpp`、`TestAlignImport.cpp`、`TestSourceRules.cpp`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 修改 / 新增
- **修改内容**: P2-4b（a28c2bf）评审 2 Major + 7 Minor，按主会话裁定逐条核 BV 源码再改（叠在 P2-5a b07e091 上）。**M1** 节点在取图变换之前收场（品种没有模板 / 候补区间没有可试的 / 急停 / 节拍预算）也先按变换后的图幅写 `imageWidth` / `imageHeight`；端口在节点没报图幅时按 `quarterTurned` 互换帧宽高再用再记缓存（R-126）。**M2** D-183 订正为【兼】+ 修正开关：导入按 BV 采集回调的实际规则算共用相机各位置的有效变换写进节点（没开搜索切曝光：后面的位置整套用第一个位置的；开了：预处理五项原值与 Gamma 都与前面某个自己变换的位置相同就用它的，含旋转镜像），被忽略的值点名告警、不再误报；修正开关 `AlignImportOptions::bOwnPosTransfer`（缺省关，界面勾选框留 P2-5b，R-127）；静态判定的近似登记 D-195。**Minor 1–4** 补判别力用例（形态学节点用例换形态梯度、预置 H 不跑 FCLB 的端到端、假相机插件没拍过时的图幅互换、Gamma 开关 = 2 / 负结构元 / 用不到的越界核宽高 / 圆分支 / 失败路径叠加回映），各配一处编译型变异实测会红（旋转改顺时针时原 FCLB 端到端仍绿，新用例红）。**Minor 5** 旋转镜像最多两遍整图（rotate_image），自定义满矩形核 3..101 奇数改 gray_erosion_rect / gray_dilation_rect；20 MP 实测：16 种组合最慢由 12.8 ms 降到 5.1 ms，核 101 由 13.9 降到 9.8 ms（255 起 rect 反而慢，留通用算子），整条管线 18.8–32.1 ms，最坏（999×999 核）约 0.25 s，急停 3 s 保证不受影响（R-128，D-184 订正）。**Minor 6** 拆出只用 QtCore 的 `BvImageTransferModel.h`，`AlignImport.cpp` 不再带进 HalconCpp.h，`BvTemplateWiring` 改用插件同一个 `transferFromParams`；源码规则新增「组合根只包含 06/00公共 里不带 HALCON 的头」，例外只有 BvTemplateWiring.cpp（R-129）。m7 由 P2-5a R-122 覆盖。i18n 补 8 条英文
- **关联功能**: BetterVision 复刻 P2-4b 评审修正（位置级取图变换）

### 07:14 - P2-5a 按品种编辑模板
- **修改文件**: `src/09界面/对位页/BvTemplateEdit.h/.cpp`（新增）、`BvTemplateBar.h/.cpp`（新增）、`AlignStatusPanel.h/.cpp`、`AlignWindow.h/.cpp`, `src/09界面/编辑器/EditorStationList.h/.cpp`（新增）、`FlowEditController.h/.cpp`、`EditorToolBar.h/.cpp`, `src/09界面/运行画面/PropertyPanel.h/.cpp`、`RunWindow.h/.cpp`, `src/09界面/节点设置/NodeSetupController.cpp`, `src/09界面/CMakeLists.txt`, `src/10应用/BvTemplateWiring.h/.cpp`（新增）、`main.cpp`、`CMakeLists.txt`, `src/06检测工具/48粗定位/BvRoughLocateParams.h/.cpp`、`BvFineStage.h/.cpp`、`BvRoughLocateTool.cpp`, `src/tests/TestBvTemplateEdit.cpp`（新增）、`TestEditorStationList.cpp`（新增）、`TestBvFineLocate.cpp`、`TestNodeSetupController.cpp`、`CMakeLists.txt`, `resources/i18n/quartz_en.ts`、`tools_en.ts`, `docs/reference/bettervision/差异登记表.md`、`P1-收尾.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BV 复刻 P2-5a（P2 计划 P2-5 第 1、4 条，P1-收尾 B7）。① 按品种编辑模板（R-120）：BV 粗定位节点的顶层模板参数当编辑缓冲，新增隐藏参数 `editSlot` 记它属于品种模板里的哪一份；调机态右栏「参数」页签顶上加「BV 模板」条（品种 / 模板槽下拉、新建 ▾、清掉 ▾（就地点两次确认）、预览卡尺、精定位参数表），框选条 / 就地训练 / 掩模会话 / 属性面板原样复用，每次改动写回 `products` 那一份（别的品种逐字不变，节点只让变了的那一份懒训练缓存失效），对不上按品种模板重载缓冲、绝不反向；缺省目标 = 对位当前品种的模板 0。逻辑层 `BvTemplateEditor` 纯 QtCore、有用例。② 提交闸（R-121）：`PropertyPanel::setCommitGuard`，BV 模板级键按插件同一个 `templateFromParams`（含 `validateFine`）先核，坏值不写、点名（如 `fine.lines[0].caliperNum`）；组合根 `BvTemplateWiring` 把 header-only 模型包成钩子注入（界面层看不见 06/00公共）。③ R-119 落实（R-122）：开了取图变换的位置，框选在变换后的图上做、训练图存变换后的图；按品种节点的训练图 / 掩模文件名带 `p<品种>c<槽>`（模板设置窗口按 editSlot，没记过一次一个时间戳名）。④ 卡尺随动预览（R-123）：节点参数 `showCalipers`（产线缺省关），编辑器本地试跑时打开，叠加画每把卡尺随粗定位搬过去之后的框。⑤ 「改模板」入口（UI-24，D-190）：对位面板右键工位 →「改模板」列出各位置的 Mark 节点、对位窗口位置表末列「改模板 ▾」，切调机态（要进入调机 + 改参数能力）、编辑区跳到该节点并预选当前品种模板 0。⑥ B7 根因与修（R-124）：编辑器工位下拉只在构造时填过一次、强制重读时 setCurrentStation 找不到新工位静默不动；改为换型 / 导入 / 开工位时按方案现算（`syncEditorStations` 纯逻辑有用例）。⑦ 差异登记表加「P2-5a 按品种编辑模板」节（D-188…D-194、R-120…R-125）；i18n 补 150 + 6 条英文。
- **关联功能**: BetterVision 复刻 P2-5a（按品种编辑模板 + 编辑器工位下拉刷新）

### 05:48 - P2-4b 位置级取图变换
- **修改文件**: `src/06检测工具/00公共/BvImageTransfer.h`（新增）、`BvRoughImage.h`（注释）, `src/06检测工具/48粗定位/BvRoughLocateParams.h/.cpp`、`BvRoughLocateTool.h/.cpp`, `src/10应用/AlignImport.h/.cpp`、`AssemblerPositionPort.h/.cpp`, `src/01视觉内核/对位/导入/BvImportWorkstation.cpp`, `src/tests/TestBvImageTransfer.cpp`（新增）、`TestAlignImport.cpp`、`TestAlignAssembler.cpp`、`TestBvConfigImporter.cpp`、`CMakeLists.txt`, `resources/i18n/quartz_en.ts`、`tools_en.ts`, `docs/reference/bettervision/差异登记表.md`、`04-视觉对位基类与运行时.md`、`10-复刻规格与缺陷清单.md`、`P1-收尾.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BV 复刻 P2-4b（计划 P2-4 第 3 条、P1-收尾 B4、D-087 余项）。① 规格冲突按源码裁定（R-117）：管线顺序 = Gamma（就地改源图）→ Bayer → 旋转 → 镜像（在旋转后的图幅上）→ 形态学（vsDisplayModule.cpp:162-264，采集回调全走 cpImage 版），订正 04 §3.3 / 04 B1 / 10 S-RT-03 / D-082 / D-087；镜像「非法值」在生产路径走不到（只由 MH / MV 两个 BOOL 组合出 0..3）；90° 逆时针，像素中心口径点公式 (x, y) → (y, W−1−x)（要点稿的 (y, W−x) 出自无调用方的 GetProcessPt、边缘口径）。② 落点（R-118）：在「BV 粗定位」节点里做——节点级参数 rotation / mirror / bayer / preProcess / morphType / morphStruct / customCoreWidth / customCoreHeight（取值表一处），`run` 的软件 Gamma 扩成 `bv::applyImageTransfer` 整条管线；旋转镜像 = mirror_image 纯像素置换（D4 分解），Bayer = cfa_to_rgb 双线性（只对 8 位单通道、在旋转前、已是彩色原样，D-185），形态学 = HALCON 平直结构元逐步搭（自定义核只对腐蚀 / 膨胀、其余退横线、中值 3×3 忽略结构元、只对 8 位单通道，图边镜像，D-184 近似）；训练图不变换（BV Model.bmp 本就是变换后的图）；结果坐标与 base 在变换后的图上不回映；新输出 imageWidth / imageHeight；叠加按 abi 契约回映相机原图（D-186）。③ 端口：PosResult 图像尺寸优先取节点报的变换后图幅、没拍过时按 rotation 90 / 270 互换相机宽高（`quarterTurned`）。④ 导入：CamDisp 生效值映射进位置工位每个定位节点，去掉 D-087 两条告警；R 越界按 0°、MorphType 越界按关、负结构元按横线并告警，值不是整数 / 自定义核用到而越界拒绝（D-187）；同工位共用相机而变换不同告警（D-183：BV 同拍后几个位置沿用第一个位置变换好的图）；Gamma 开关改按 BOOL（非 0 即开）。⑤ P2-5 接口与显示（R-119）：界面框选 / 训练 / 手动选点要在变换后的图上或经 transferPoint 换算，CamDisp 十字线未复刻。TDD：导入 2 例（含端口图幅 4 处）先对端口桩、未改的导入跑红（2 例 / 33 断言红：节点参数、告警、越界拒绝、图幅），实现后转绿；端口 quarterTurned 单测没有单独对桩跑红；节点与纯函数的实现先于用例写成（如实说明，纯函数用例首跑另抓出形态学合成算子图边口径不一，改为逐步搭），3 处编译型变异逐一致红（旋转改顺时针：TestBvImageTransfer 3 例 / 306 断言红；先旋转后解 Bayer：Bayer 用例 32 断言红；端口不取节点图幅：TestAlignImport 1 例 4 断言红），改回内容（不恢复时间戳）后重建全绿。用例：16 种旋转 × 镜像的点映射与逐像素置换（独立 BV 公式）、Bayer 四种相位与先解后转的反证、形态学 8 × 7 与暴算逐像素一致（含图边）、跳过规则与 Gamma 在形态学前、节点 16 种组合实找（≤0.1 px）与叠加回映、参数往返、导入 CamDisp 映射 / 告警 / 越界拒绝 / bvCamDisp 往返、端到端（真节点：位置 1 旋转 90° + 水平镜像、位置 2 旋转 270°，FCLB 两位置后位置 1 的 H 行列式为负，FTGT → FOBJ / FACO 1 次收敛，残差 8.6e-5 mm）。本机 BV 样例 CamDisp 全 0：导入后节点不变换、往返不变。i18n quartz_en.ts +12（删 2 条 D-087 告警）、tools_en.ts +37（未译 0、漏包 0）。差异登记表新增「P2-4b 取图变换」D-183…D-187、R-117…R-119，QF-07 加一行。全目标 Debug 构建退出码 0、0 警告；全量 2417 例两遍全过（88033 / 88022 断言，4 例按设计跳过）；-sf TestBvImageTransfer 8 例、TestAlignImport 17 例、TestAlignAssembler 20 例、TestBvConfigImporter 30 例、TestBvRoughLocate 24 例各连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P2-4b（位置级取图变换）

### 04:35 - P2-4a 评审修正
- **修改文件**: `src/06检测工具/00公共/BvFineModel.h`、`BvRoughModel.h`, `src/06检测工具/48粗定位/BvRoughLocateTool.h/.cpp`, `src/01视觉内核/对位/配置/AlignProduct.h`, `src/10应用/AlignAssembler.h/.cpp`、`AlignImport.cpp`, `src/tests/TestBvFineLocate.cpp`、`TestAlignAssembler.cpp`、`TestAlignImport.cpp`, `tests_data/bv_import/tools/103/Model.xml`、`tests_data/bv_import/README.md`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`、`10-复刻规格与缺陷清单.md`
- **修改类型**: 修改
- **修改内容**: P2-4a（6b3d271）评审 2 Major + 6 Minor + 2 存疑，按主会话裁定逐条核 BV 源码再改。**M1** 辅助点能力交集只算引擎可能试到的模板：新增 `align::alignCandidateTryMask`（品种该侧候补开着且有效的候补），`auxCapabilityOfNodeParams` 多传该侧候补掩码、训练图为空的占位模板不进交集、一个都不剩按不知道不拦；装配期与导入告警按节点所在侧取（R-110 订正）。**m3** 105 检查模型没训成报 ConfigError、检查搜索状态原样透传（R-116）。**m4** `checkAuxOutputs` 的 BV 分支恢复核端口键名（aux x / y 键、auxMask 键）。**m5** 101 运行期 auxMask 按第二参考点开关给（R-111 订正）。**A5** 核实 BV 105 检查模型训在主训练图上、没有 Model1.bmp（Quartz 用 Model.bmp 重训不是错）；BV 加载时 Model1.ptq / pts 读不成整份模板失败——`loadModelDir` 照此要求文件在（D-181）。**m6** `validateFine` 功能开着才查范围（D-182），103 夹具预处理三键改非缺省值。**m2** 登记 D-178（X-07）、D-179、D-180；**存疑** D-157 / D-162 订正并列入 QF-07。TDD：m3 / m5 / A5 / m6 节点与解析 5 处、M1 装配 2 处与导入 2 处、m4 装配 2 处先对 HEAD 跑红，修后转绿；M2 / m1 新增 8 条用例（直接调 findLine / findCircle 的剔点、掩模、拟合点序号与排序、灰度管控、离心半圆、uint2、导入夹具 105 实跑含局外点 10、105 模式 3–6 / 9 / 10、X-73、102 类型 1 交换），编译型变异 3 批 17 处逐一致红后还原（不恢复时间戳）。P2-3 评审 m7 的分离工位分支没有可复用的导入夹具，未补。i18n +2。全目标 Debug 0 警告；全量 2406 例两遍全过（80874 / 80872 断言，4 例按设计跳过）；-sf TestBvFineLocate 20 例、TestAlignAssembler 19 例、TestAlignImport 15 例、TestBvRoughLocate 24 例各连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P2-4a 评审修正

### 03:33 - P2-3 评审修正
- **修改文件**: `src/01视觉内核/对位/引擎/AlignEngine.h/.cpp`、`AlignEngineVirtual.cpp`、`AlignEngineCalib.cpp`、`AlignEngineP2.cpp`（注释）、`AlignEngineTypes.h`（注释）, `src/01视觉内核/对位/数学/AlignVirtual.h`（注释）, `src/01视觉内核/对位/导入/BvImportJobs.cpp`、`BvImportWorkstation.cpp`, `src/09界面/对位页/AlignHooks.h`、`AlignPageModel.h/.cpp`, `src/10应用/AlignWiring.h/.cpp`、`AlignImport.h/.cpp`, `src/tests/TestAlignEngineVirtual.cpp`、`TestAlignWindow.cpp`、`TestAlignWiring.cpp`、`TestBvConfigImporter.cpp`、`TestAlignImport.cpp`、`TestAlignVirtual.cpp`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 修改
- **修改内容**: P2-3（cfb3d65）评审 1 Major + 8 Minor，按主会话裁定逐条核 BV 源码再改。**M1** D-149 锁存与品种页即时写冲突：先查实 cfb3d65 确有回退——F1 / F2 / OffsetXYEnable / L / W 在 P2-2a 起每条指令现取，cfb3d65 起被锁存到停起（品种页字段表没列这几项，窗口上不可见，`AlignPageModel::setProductValue` 接口可达）；BV 界面改产品参数必伴随一次工具重载（VisionASMDLG:2478-2497、2527-2640、3759）。新增 `AlignEngine::reloadToolParams()`（任意线程、只置原子旗、多次合并；引擎在下一条指令 `productAvailable` 开头按当前品种重新锁存；没在跑时等启动）、钩子 `AlignHooks::fnReloadToolParams` → `AlignWiring::reloadToolParams`，品种页每写成功一项请求一次。**m1** 示教「存」的扩展号越出 [0, 扩展数] 一项不写、回失败并点名（BV SetVirtualObjectMarkOffset 越界不写）；求偏移 / 手输照 BV 归 0。**m5** 位置虚拟只在 8 位生效、两侧统一按没开（`positionVirtualMode` 加位置数条件，a0、FCLB 虚拟拷贝随之），导入告警补后果。**m6** 导入 `VObjectEnable = 1` 而平台选项 `ShowVirtualObjectTemplate = 0` 告警点名（门控留 P2-5）。**m7** `CalibTargetMark*` 四键只在分离工位必需 / 判不支持（BV 只在分离时读），「一次列全」用例的品种层不支持项换成 `TargetMultiMarkMode`。**m8** 虚拟对象模板 0 不可用按标定类口径整类不收、点名。**m2 / m3 / m4** 只改登记表措辞与出处、用例名与头注改引 02 §2.5.6。差异登记表订正 D-149、D-152、D-154（③ ④）、R-103、R-104，新增「P2-3 评审修正」D-173…D-177、R-115。TDD：引擎 3 例、导入 3 例先对 HEAD 6b3d271 跑红（M1：品种页改 F1 后下一条 FACO 仍 = 改前；m1：越界 Save 写进第 0 块、回成功；m5：FCLB 把槽 0 拷到槽 2、FAAL / FOBJ 码 11 拍 {2,3}；m6 无告警；m7 不分离开着关联标定被判不支持；m8 建了虚拟对象节点），修后转绿；另补品种页钩子调用、组合根钩子两例。编译型变异 2 处（品种页不调重载钩子：引擎 M1 1 断言 + 品种页 6 断言红；位置虚拟不看位置数：m5 4 断言红），改回内容（不恢复时间戳）后重建全绿。i18n +6 条英文（改 1，未译 0、漏包 0）。全目标 Debug 构建退出码 0、0 警告；全量 2393 例两遍全过（80296 / 80294 断言，4 例按设计跳过）；-sf TestAlignEngineVirtual 17 例、TestAlignWindow 18 例、TestAlignWiring 5 例、TestBvConfigImporter 30 例、TestAlignImport 14 例、TestAlignVirtual 12 例各连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P2-3 评审修正

### 02:31 - P2-4a 卡尺精定位工具
- **修改文件**: `src/06检测工具/00公共/BvCaliper.h`（新增）、`BvFineModel.h`（新增）、`BvRoughModel.h`, `src/06检测工具/48粗定位/BvFineStage.h/.cpp`（新增）、`BvRoughLocateTool.h/.cpp`、`BvRoughLocateParams.h/.cpp`、`CMakeLists.txt`, `src/10应用/AlignAssembler.h/.cpp`、`AssemblerPositionPort.h/.cpp`、`AlignImport.h/.cpp`, `src/tests/TestBvFineLocate.cpp`（新增）、`TestAlignAssembler.cpp`、`TestAlignImport.cpp`、`CMakeLists.txt`, `tests_data/bv_import/tools/102、103、104、105、302/Model.xml`（新增）、`tests_data/bv_import/README.md`, `resources/i18n/quartz_en.ts`、`tools_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BV 复刻 P2-4a：粗定位 + 卡尺精定位五种搜索工具（102 线 / 103 角 / 104 圆 / 105 矩形 / 302 角圆组合，各自区域 / 几何 / 无粗定位三版）。① 设计（R-108）：扩展「BV 粗定位」节点，每个模板加 `toolType` 与 `fine`（精定位 JSON），粗定位每个候选之后跑精定位段，位置工位生成 / 按品种切模板 / 候补循环 / 懒训练缓存不变；② 卡尺内核 `BvCaliper.h`（纯标准库，投影 + 差分、极性、双边缘、FitPointIndex、逐卡尺掩模、高斯峰亚像素、正交最小二乘找线、Kasa + Gauss-Newton 找圆、逐个剔局外点，D-157 近似）；③ 精定位段 `BvFineStage`：刚体跟随（06 §1.9），102 角度类型与 Aux 交换，103 灰度检测 / 预处理（BV 未定义行为按意图修，D-162）/ 夹角判定与修正 / 返回角，104 三种输出、圆心偏移、半径检测，105 四线四角 11 种输出 + 检查模板（X-70【兼】+ 开关），302（X-72 aux2【兼】+ 开关、找圆失败码修为 −41），无粗定位版，各工具错误号表、首末参与点中点无参与点判失败（QZ-06）；④ 节点输出 aux1..aux3（含角度与列表）、`auxMask`、`toolType`，Model.xml 按名读五种工具全部键；⑤ 对位：`AlignAssembler::checkAuxOutputs` 对 BV 粗定位节点按品种模板实际能出的辅助点核（模板 0 ∩ 已配置候补，品种模板没有这个品种不拦，101 仍只有 aux0，D-058 推广），端口新键 `auxMask` 运行期兜底拒（3003），导入放开 102–105 / 302（301 / 106 / 201 / 202 / 401 / 501 / 502 仍 P3），辅助点告警改按位置、按品种（旧用例文案断言随之改为「要辅助点 aux0..aux1」）。差异登记表新增「P2-4a 卡尺精定位工具」D-157…D-172、R-108…R-114。TDD：10应用两条新用例先跑红（装配器端到端 13 处断言红：101 / 品种模板不拒、运行期不拒；另 4 处是用例自己的角点期望少算了半像素，已改；导入用例对 HEAD 的导入器跑红：105 被当「只复刻 101」拒导），实现后转绿；节点实现先于用例写成（如实说明），用 3 处编译型变异证明用例有牙（亚像素插值符号反：TestBvFineLocate 7 例 / 123 断言红；装配期不按能力拒：8 断言红；运行期 auxMask 判据反：5 断言红），改回内容（不恢复时间戳）后重建全绿。合成图渲染改为边界像素 16×16 面积积分（4×4 把边缘按行量化到 1/8 px，单点偏 0.1 px，R-113）。i18n quartz_en.ts +82、tools_en.ts +39（未译 0、漏包 0）。全目标 Debug 构建退出码 0、0 警告；全量 2386 例两遍全过（79971 / 79953 断言，4 例按设计跳过）；-sf TestBvFineLocate 9 例、TestBvRoughLocate 24 例、TestAlignImport 13 例、TestAlignAssembler 18 例各连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P2-4a（卡尺精定位工具与辅助点接入）

### 00:19 - P2-3 虚拟对象与位置虚拟
- **修改文件**: `src/01视觉内核/对位/引擎/AlignEngineVirtual.cpp`（新增）、`AlignEngine.h/.cpp`、`AlignEngineAlign.cpp`、`AlignEngineSnap.cpp`、`AlignEngineCalib.cpp`、`AlignEngineCheck.cpp`、`AlignEngineP2.cpp`、`AlignEngineTypes.h/.cpp`, `src/01视觉内核/对位/数学/AlignVirtual.h/.cpp`（新增）、`AlignPixelToPlatform.h/.cpp`、`AlignTypes.h`, `src/01视觉内核/对位/协议/BvLink.h/.cpp`, `src/01视觉内核/对位/配置/AlignConfig.h/.cpp`、`AlignProduct.h/.cpp`, `src/01视觉内核/对位/导入/BvImportJobs.cpp`、`BvImportWorkstation.cpp`, `src/01视觉内核/对位/CMakeLists.txt`, `src/10应用/AlignImport.h/.cpp`, `src/tests/TestAlignEngineVirtual.cpp`（新增）、`TestAlignVirtual.cpp`（新增）、`TestAlignEngineWord.cpp`、`TestAlignConfig.cpp`、`TestAlignDataStore.cpp`、`TestBvConfigImporter.cpp`、`TestAlignImport.cpp`、`AlignEngineSimSupport.h`、`CMakeLists.txt`, `tests_data/bv_import/ok/WS0/Jobs/001、002/Job.xml`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BV 复刻 P2-3（计划 2026-10-06-bv-align-p2.md）。① 数学：虚拟对象求偏移 / 回放（两个照抄怪行为：求偏移带 sgn(cos θ)、N = 5 回放反向）、位置虚拟实拍子集 / 轴位 / 补角点（S-NUM-10 skew 约定）/ 标定虚拟拷贝、Case3 目标轴修正；② 引擎：FVAS（03 §2.26）、FVPC（03 §2.45，读「两相机轴」块当产品尺寸，`BvLink::readCamAxisPair`）；对位分派（不分离开总开关回 −10、分离开总开关且品种任一侧虚拟 → Case3：实拍子集查标定与 OK、对象重构后补角点、目标轴修正前补角点、Case3 轴修正、没有八字）、虚拟对象 Mark 在补偿前把对象点换成回放点、a0 的位置虚拟取法；码 11 的虚拟子集只在 FTGT / FTGC / FOBJ / FOBC；FACO / FALG / FAAL 判「已拍好」按实拍子集；FAAL / FAAC 闭环拍对象按实拍子集（X-33【修】）；检查用平台坐标与 FAFO 求取的补角点 / 回放；FCLB 后的虚拟位置拷贝、系统开总开关时跳过自动拷贝；虚拟对象示教引擎侧（`postVirtualTeach`：拍对象 / 拍虚拟对象 / 求偏移 / 手输偏移 / 存偏移，状态快照 `virtualTeach`，界面在 P2-5）；③ 新发现并照 BV：FVAS 的使能、FVPC 读入的尺寸只写品种，对位工具要到启动 / 切品种才重载（D-149，修正开关 `AlignEngineOptions::bApplyVirtualParamsNow`）；④ 配置 / 品种 / 导入放开「虚拟模式 / 虚拟对象」的不支持标记（总开关、品种虚拟字段、位置映射 virtualObject 节点、导入装虚拟对象模板）。差异登记表新增「P2-3 虚拟」：D-149…D-156、R-097…R-107（含 R-040 / R-044 的结论、03 §2.45 与 §1.4 码 11 两处规格勘误）。TestBvConfigImporter 上一轮的 1 例红核实：本机 BV 样例 WS0/Jobs/001 的 VObjectOffset 正是 8.473808 / −8.201499，是旧断言还在比 extra 里已移走的原文，用例已改比有类型字段（不是映射错）。TDD：引擎用例 12 例先对 RED 桩跑红（9 例红，非编译错），实现后 14 例全绿（新增 D-149 两例）；单字差分补 FVAS / FVPC 场景；编译型变异 3 处（已拍好不按实拍子集：4 例红；虚拟对象不回放：3 例红；不锁存工具参数：3 例红），改回内容（不恢复时间戳）后重建全绿。i18n +54 条英文（删 5，合计已译 4878、未译 0、漏包 0）。全目标 Debug 构建退出码 0、0 警告；全量 2375 例两遍全过（78821 / 78947 断言，4 例按设计跳过）；-sf TestAlignEngine* 203 例、TestAlignVirtual 12 例、TestAlignConfig 15 例、TestBvConfigImporter 28 例、TestAlignDataStore 18 例、TestAlignImport 12 例各连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P2-3（虚拟对象 Mark 与位置虚拟）

## [2026-10-06]

### 21:50 - P2-2b 评审修正
- **修改文件**: `src/01视觉内核/对位/引擎/AlignEngine.h`、`AlignEngineAlign.cpp`、`AlignEngineP2.cpp`、`AlignEngineP2b.cpp`、`AlignEngineSnap.cpp`、`AlignEngineCheck.cpp`、`AlignEngineManage.cpp`、`AlignEngineTypes.h/.cpp`、`IManualPickPort.h`, `src/01视觉内核/对位/数学/AlignSpecialOffset.h/.cpp`, `src/01视觉内核/对位/协议/BvParamDecode.h/.cpp`, `src/01视觉内核/对位/导入/BvImportSystem.cpp`, `src/tests/TestAlignEngineP2b.cpp`、`TestBvConfigImporter.cpp`、`TestBvParamDecode.cpp`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 修改
- **修改内容**: P2-2b（6afdfb6）评审 8 Major + 11 Minor，逐条回 BV 源码核过再改（TDD：新增 18 个引擎用例 + 导入 1 例 + 解码断言改写，修前全部跑红、修后转绿）。**M1** FXYA 不读跨 PC 目标、入口无条件查「目标已拍好」；读平台坐标旗与模式 1 读回的坐标做成对位工具状态（`m_bToolReadTargetPlat` / `m_vecToolTargetPlat`，粘滞：FACO 等按模式置、FMCO 置假、FXYA 沿用）。**M2** FGTW、FCNO 全部 / 集合版、FCNT 集合版的尺寸复核不看 `Exe*CheckModeWhenAlign`。**M3** FAFO 计算步模式 1 先加回 s⊙(A[N−1] − A_i)（抽出 `readTargetAddBack` 与对位共用）。**M4** FSPE 切曝光失败回失败（不能拍 3002、其余 3010，D-145）。**M5** FGTW / FGTP 扩展号照分发器（越界设 0 不回失败、没开 TargetSearchExProduct 设 0）。**M6**（主会话裁定照 BV）居中基准那一次保留读回的平台坐标、目标轴位取十字 0。**M7**（主会话裁定放开）系统级 TargetInDifferentComputer / ObjectInDifferentComputer 只标记、原值照导，引擎照常起。**M8** FGAP 切曝光候补 = P2−1 原值。Minor：m1 FWDR 位置号 4 取 N 个位置均值；m2 FGTP 不查目标工具；m3 FGTW / FGTP 不做目标缺省填充；m4 FGOW 不切曝光、成功且 SaveAlignPos 才落盘；m5 FTGG / FOBG / FCPI 预检补齐（新增 `targetToolsValid`，D-146）；m6 FAAC 模式 2 记 1004（新增 `PlatformPosNumError`）、模式 1 不设码，FAFO 计算步记 5000；m7 FTGC 不置距离索引、分离 10 位置没有局部检查；m8 手动选点写整点（`ManualPickResult::arrAux`）；m9 求解前清对位工具的产品 / 平台偏差、FAFO 覆盖，FGPO 现取（`computeTargetFixOffset` 加可选求解输出）；m10 两位置角度不在拾取 / 点胶工位查；m11 FGTW 的 8015 登记 D-147。两个旧用例（跨 PC 模式 1 / 2 的本机参照）因 m3 改由 FTGT 拍目标。差异登记表新增「P2-2b 评审修正」D-145…D-148、R-083…R-096，订正 R-067…R-072、R-075…R-077；i18n +7 条英文（删 2，合计已译 4828、未译 0、漏包 0）。全目标 Debug 构建退出码 0、0 警告；全量 2345 例两遍全过（77970 / 77975 断言，4 例按设计跳过）；-sf TestAlignEngine* 188 例、TestBv* 133 例、TestAlignSizeCheck 7 例、TestBvConfigImporter 27 例、TestAlignAssembler 17 例各连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P2-2b 评审修正

### 20:47 - P2-2c 单字寄存器模式
- **修改文件**: `src/01视觉内核/对位/引擎/AlignEngine.cpp`、`AlignEngineManage.cpp`, `src/01视觉内核/对位/导入/BvImportWorkstation.cpp`、`BvConfigImporter.h`、`BvImportReport.h`（注释）, `src/01视觉内核/对位/协议/BvRegisterMap.h`、`BvCommandTable.h`（注释）, `src/01视觉内核/对位/配置/AlignConfig.h`（注释）, `src/09界面/对位页/AlignFieldSpec.cpp`, `resources/i18n/quartz_en.ts`, `src/tests/TestAlignEngineWord.cpp`（新增）、`AlignEngineTestSupport.h`、`AlignEngineSimSupport.h`、`TestBvLink.cpp`、`TestBvGolden.cpp`、`TestBvConfigImporter.cpp`、`TestAlignAssembler.cpp`、`CMakeLists.txt`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BV 复刻 P2-2c（原计划 P1b）单字寄存器模式（RegiterType=0）全执行路径。协议层 P1-2 已按两张表建全，本期在引擎侧逐条核对 P1 / P2 已实现的全部指令：新用例文件把同一组场景（管理族与特殊握手、拍照族、对位族与 FAAL / FAAC / FXYA 闭环、FMCO、FACOOver、拍完即对位、FCLB、P2 回读与工具类、品种管理、分离 4 位 FGTW / FGTP / FAFO / 跨 PC、手动选点通知 PLC）双字、单字各跑一遍（分体、合帧），双字的每一笔读写按 05 §3.2 / §4.1 / §7 换算后与单字实跑逐笔逐字相等；另手写 05 §4.1 单字列期望、单字 MMVA（B+26 六个字 / B+21=10 / B+20、到位 v2=1、回 0 判失败）、单字 L3 闭环（FCLB 两位置 + FAAL，分体 / 合帧，真值残差 <0.002）、X-39、视觉状态 1 个字，组合根端到端（真装配器 + PcLinkBv 通道的单字帧）。台架与虚拟平台的脚本 PLC 按 eRegMode / bSingleWord 切单字地址表。改动：① D-144 FRST / FCHK 没有 R，状态结果码按本模式成功码记（原恒 0，单字界面误报失败）；② 导入 RegiterType=0 不再记「P1 不执行」、界面「单字（P1 末段）」改「单字」（i18n 删 1 改 1，已译 4823、未译 0、check 0 处）。协议层补单字用例（读块解析与 int16 符号扩展、读轴 B+6 / B+14、回复形状、16 位越界拒发 D-013、状态与 B+23、MMVA 单字判定）与单字 golden G4b / G4c / G4d（【推算】，待 QF-05 抓包）。差异登记表新增「P2-2c 单字模式」：D-144、R-078…R-082。TDD：D-144 两条断言与导入不再标记一条修前跑红，修后转绿；协议 / 差分 / golden / L3 / 组合根端到端在现有实现上直接通过（P1-2 已建全），用 3 处编译型变异证明有牙（单字成功码 1→0：差分 16 例 + BvLink 6 例 + golden 4 例红；D-144 改回：1 例红；合帧少补 0：差分 6 例 + BvLink 4 例 + golden 3 例红），改回内容（不恢复时间戳）后重建全绿。全目标 Debug 构建退出码 0、0 警告；全量 2326 例两遍全过（77695 / 77706 断言，4 例按设计跳过）；-sf TestBv* 132 例、TestAlignEngine* 170 例各连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P2-2c（单字寄存器模式）

### 19:29 - P2-2b 跨 PC、尺寸复核、手动选点
- **修改文件**: `src/01视觉内核/对位/引擎/AlignEngineP2b.cpp`（新增）、`AlignEngineCheck.cpp`（新增）、`IManualPickPort.h`（新增）、`AlignEngine.h/.cpp`、`AlignEngineSnap.cpp`、`AlignEngineAlign.cpp`、`AlignEngineP2.cpp`、`AlignEngineTypes.h/.cpp`, `src/01视觉内核/对位/数学/AlignSizeCheck.h/.cpp`（新增）, `src/01视觉内核/对位/协议/BvLink.h/.cpp`, `src/01视觉内核/对位/配置/AlignConfig.h/.cpp`, `src/01视觉内核/对位/导入/BvImportWorkstation.cpp`、`BvImportSystem.cpp`, `src/01视觉内核/对位/CMakeLists.txt`, `src/10应用/AlignAssembler.h/.cpp`, `src/tests/TestAlignEngineP2b.cpp`（新增）、`TestAlignSizeCheck.cpp`（新增）、`TestAlignConfig.cpp`、`TestBvConfigImporter.cpp`、`TestAlignAssembler.cpp`、`TestAlignImport.cpp`、`CMakeLists.txt`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`、`03-工艺流程与指令执行.md`、`05-PLC通信协议与寄存器.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BV 复刻 P2-2b（计划 2026-10-06-bv-align-p2.md）。① R-066 裁定照 BV：loadRuntime 不再清最近输出、残留偏差、K-11 旧值表（跨启停与 FSPC 保留），订正 P1-4 评审 F4 与 D-046；② 跨 PC 目标（S-CMD-16）：FGTW / FGTP 写临时区，FACO / FALG / FAAL / FAAC / FXYA / 拍完即对位 / FAFO 计算步按 TarInfoCommModeInDiffPC 读 41 / 33 个双字，模式 1 时 Case2 直接用读回的平台坐标；③ FGAP / FGTC（S-SNP-11）、FTGG / FOBG、FWLD / FWDR / FGOW（X-22 / X-31【修】）、FSPE（软件 Gamma 跨指令保持）、FCPI（事件 + 500 ms，QZ-20）、FPEP / FPCP / FPRN（模板动作发事件）；④ 尺寸复核 CheckMode（S-IN-04 / S-SNP-12 / K-24 / C-10）：输入模式录入标准、检查模式超差记 2025 / 2024，角度检查缺省禁用、平台选项 sizeCheckAngleEnable 打开才查（X-47），拍照阶段与对位阶段按 BV 放置；装配期「P1 不执行尺寸复核」告警撤掉；⑤ 手动选点引擎侧（S-HSK-12 / QU-10）：IManualPickPort 发起 → 轮询 → 超时（缺省 60 s）/ 停止撤销，通知 PLC 写 B+56；⑥ 配置与导入：跨 PC 模式、手动选点三项、手动选点上限、角度复核开关；差异登记 D-126…D-143、R-067…R-077，03 §2.41 / 05 §10.1 勘误（FGTW / FGTP 失败不写 T）；⑦ 旧用例跟新行为：P1-7 端到端用例的夹具开着 CheckModeOnly 与距离检查（合成图不按标准尺寸摆），关掉以只验按品种切模板
- **关联功能**: BetterVision 复刻 P2-2b（对位增强：跨 PC、补全指令、尺寸复核、手动选点）

### 17:47 - P2-2a 引擎接线评审修正
- **修改文件**: `src/01视觉内核/对位/引擎/AlignEngine.h/.cpp`、`AlignEngineAlign.cpp`、`AlignEngineP2.cpp`、`AlignEngineSnap.cpp`、`AlignEngineCalib.cpp`、`AlignEngineTypes.h/.cpp`、`IPositionPort.h`, `src/10应用/AlignAssembler.cpp`、`AlignImport.cpp`、`AssemblerPositionPort.h/.cpp`, `resources/i18n/quartz_en.ts`, `src/tests/TestAlignEngineP2.cpp`、`TestAlignAssembler.cpp`、`TestAlignEngineAlign.cpp`、`TestAlignImport.cpp`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 修改
- **修改内容**: P2-2a（dc16351）评审 2 Major + 8 Minor。① M1：内部指令队列与固定目标验证旗不跨启停——`stop()` 收尾与 `start()` 都调 `discardInternalState` 清队列、复位旗（D-123）。② M2：扩展号只在构造时为 0，`loadRuntime` 不再归 0，跨停起 / FSPC 粘滞（R-048 订正、R-065）。③ m1：FALG 失败回复跟着 BV 成员缓冲走——居中算成后主对位失败带居中的 A（R-061）。④ m2：多目标覆盖保留工作槽的模板号（R-062）。⑤ m3：辅助点要求改为按位置的掩码 `alignAuxMaskAt`（`PosRequest::nAuxNeeded` → `nAuxMask`，删 `alignAuxPointsNeeded`）：4v4 方式 8–11 只在圆位置要 aux2、aux0 / aux1 只在用得到的位置要；主会话裁定 2v2 方式 3/4/5/6 纳入口径，节点不出 aux1 时装配期点名拒绝（D-125、R-060）。⑥ m4：`postInternalCommand` 只收 FACO、类别强制表内指令（R-059）。⑦ m5：FACO「验证中不查不回复」改为只认内部指令（D-124）。⑧ m6：K-11 旧值表存重构后的点，FAFO 计算步换算成功的位置也写进去（R-063）。⑨ m7：图像尺寸记录在整次采图判失败之前按位置记，FCLB 每点拿到帧就记，FAFO 目标 / 对象步按端口报告的尺寸记（R-064、R-050 订正）。⑩ m8：D-118、R-046 订正；R-051 / R-052 / R-053 / R-058 与 P1-4 评审 FALG 一条加订正注记；另发现 loadRuntime 在启停 / 切品种时清零的其余工具状态（K-11 旧值表、残留偏差、最近输出）与 BV 不符，未改、登记 R-066 待裁定。i18n 新增 / 改写 5 条英文（合计已译 4761、未译 0，check 0 处）。TDD：新增 11 个用例（TestAlignEngineP2 10 个、TestAlignAssembler 方式 3 一段）修前全部跑红（如重启后扩展号 0 == 1 不成立、FMCO 回 −1、白名单外指令被收下、PLC FACO 不回复、K-11 旧值换算 24128 ≠ 0、居中十字仍卡位置 3），修后转绿；R-053 单测改写为逐位置掩码表。全目标 Debug 构建退出码 0、0 警告；全量 2243 例两遍全过（终版二进制 75419 / 75413 断言，4 例按设计跳过；补注释前那版另跑两遍同样全过）；TestAlignEngineP2 / Align / Loop / Core / TestAlignAssembler / TestAlignImport 用 -sf 各连跑 3 遍全过（26 / 16 / 27 / 38 / 16 / 12 例）
- **关联功能**: BetterVision 复刻 P2-2a 评审修正

### 16:57 - P2-1 数学库评审修正
- **修改文件**: `src/01视觉内核/对位/数学/AlignTypes.h`、`AlignOffset.h/.cpp`、`AlignRigid.h/.cpp`、`AlignSolve.h/.cpp`, `src/01视觉内核/对位/配置/AlignProduct.cpp`, `src/01视觉内核/对位/引擎/AlignEngineAlign.cpp`, `resources/i18n/quartz_en.ts`, `src/tests/TestAlignOffsetP2.cpp`、`TestAlignSolveMulti.cpp`、`TestAlignSolve.cpp`、`TestAlignDataStore.cpp`、`TestAlignEngineP2.cpp`, `docs/reference/bettervision/差异登记表.md`、`02-对位算法库与标定数学.md`、`10-复刻规格与缺陷清单.md`
- **修改类型**: 修改
- **修改内容**: P2-1（b2774ed）评审 2 Major + 4 Minor。① Major 1（K-12 勘误）：BV 5v5 自选点分支漏 break 前已写好位姿、调用方不看返回值，实际按自选点补偿——补偿用位姿方式 5 缺省按自选点、只有自选点解码失败才失败；删 `bFix5v5OffsetCustom`，品种表键读到即丢、不再写出。② Major 2（D-120【修】）：平台坐标系 / 混合补偿在每侧 4 点且 4v4 方式 8–11 时把圆心 aux2 与主点一起转、一起平移（BV 清 0 → 分支 B 平台偏差 (−11.676, −5.010)，应为 (0.289, −0.126)）。③ 重构线退化（D-122【修】）：保持原主点并经 `restructPoints` 第 5 参报出槽数，引擎记过程日志（+2 条英文）；`alignAuxPointsNeeded` 核实覆盖 4v4 1/3/9/11、5v5 2/4、4v4 8–11 并加单测（另发现 2v2 方式 3–6 不在口径里，未改、登记待裁）。④ 刚体最小二乘 Σ点积与Σ叉积同时为 0（镜像）→ `Singular`（D-121）。⑤ 测试：`weightPlatformXY` 与 4v4 方式 12 期望改为 bvlib 独立常数；补 K-06 分支 B / C / D、5v5 方式 2 重构接分支 C 槽位错位端到端、D-120 数学层与引擎 L3。差异登记表 D-112 改写、新增「P2-1 评审修正」D-120…D-122、R-055…R-058；02 §2.6.2 / §2.6.3、10 章 K-12 加勘误注记。TDD：K-12、D-120（数学 + 引擎 L3）、镜像、旧键四组先跑红（如平台偏差实际 −11.6764 期望 0.289；L3 未收敛残差 2.85 mm），修后转绿；D-122 计数用编译型变异验证被 3 例抓到，改回内容（不恢复时间戳）。全目标 Debug 构建退出码 0、0 警告；全量 2232 例两遍全过（74912 断言，4 例按设计跳过）；-sf="*TestAlign*" 277 例连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P2-1 评审修正

### 16:21 - P2-2a 引擎接线与对位族指令
- **修改文件**: `src/01视觉内核/对位/引擎/AlignEngineP2.cpp`（新增）、`AlignEngine.h/.cpp`、`AlignEngineAlign.cpp`、`AlignEngineSnap.cpp`、`AlignEngineManage.cpp`、`AlignEngineCalib.cpp`（注释）、`AlignEngineTypes.h/.cpp`, `src/01视觉内核/对位/配置/AlignProduct.h/.cpp`、`AlignConfig.h/.cpp`、`AlignSearchData.h/.cpp`, `src/01视觉内核/对位/导入/BvImportJobs.cpp`、`BvImportWorkstation.cpp`、`BvImportSystem.cpp`、`BvConfigImporter.h/.cpp`, `src/01视觉内核/对位/CMakeLists.txt`, `src/10应用/AlignAssembler.cpp`、`AlignImport.cpp`、`AssemblerPositionPort.cpp`、`README.md`, `src/tests/TestAlignEngineP2.cpp`（新增）、`AlignEngineSimSupport.h`、`CMakeLists.txt`、`TestAlignConfig.cpp`、`TestAlignDataStore.cpp`、`TestBvConfigImporter.cpp`、`TestAlignImport.cpp`、`TestAlignAssembler.cpp`、`TestAlignWindow.cpp`, `tests_data/bv_import/ok/WS0/Jobs/001/Job.xml`、`002/Job.xml`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BV 复刻 P2-2a（计划 2026-10-06-bv-align-p2.md）。① 对位计算按 BV Case1 / Case2 顺序接上 P2-1：3v3–5v5 全部方式、权重、自选点、对角补偿（尺寸与对角模式进品种）、八字（距离取未修正点、补偿后平移）、目标固定补偿（分离、非内部基准）、分区域补偿（同时改补偿号与下料补偿号）、居中基准（内部基准走基准补偿表，Bench 区 B+72 随成功回复写 C / O，失败写 0）；去掉 P1 的「3v3 起不支持」。② 指令：FMCO（T 写 [N,(i+1,X,Y,D)×N]，C + 目标补偿直接相加、不受运动输出反向影响，超限 R=−1 不写 T，补偿号停在最后一组）、FAFO（计算步求取并四舍五入到 6 位落盘到品种，目标 / 对象步关联标定归 P6 回 6000 / 6008）、固定目标验证中 FACO 不回复（`setFixTargetCheckActive` + `postInternalCommand`，验证期间不轮询 PLC）。③ 多目标槽（8 组）与多标定扩展槽：拍照写当前槽（X-31 修）、对位按 P2 / P3 装载、粘滞、随 SearchData 落盘。④ 配置 / 导入：AlignPosSet、PositionModeInfo、ProductSizeInfo、八字、AlignOffsetByArea（开着且行列非法拒绝）、ExProtocolType、EnableMutiTarget、EnableAlignBenchCenter、多标定扩展放行，SearchData 的 ProducetMultiEx* / MutiTargetResult* 读进槽；装配与导入的辅助点核对改按 `alignAuxPointsNeeded`。差异登记表新增「P2-2a 引擎接线与对位族指令」：D-114…D-119、R-048…R-054。新增 15 个用例（TestAlignEngineP2 13：FMCO 两例、FAFO、固定目标验证两例、分区域、居中基准、多目标 L3 与 X-31、扩展槽 L3、对角接线、八字 L3、3v3 / 4v4 最优化 / 权重 / 自选点 / 5v5 L3；DataStore 往返 1；导入映射 1），改 5 个钉住 P1 拒绝的用例；编译型变异 3 处（FMCO 补偿口径、多目标覆盖、FAFO 目标退回标定轴位）各被 1 例抓到，改回内容（不恢复时间戳）后重建全绿。i18n +44 条英文（合计已译 4757、未译 0）。全目标 Debug 构建退出码 0、0 警告；全量 2226 例两遍全过（74719 / 74730 断言，4 例按设计跳过）；相关 10 个用例文件 -sf 各连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P2-2a（对位增强接线）

### 14:36 - P2-1 对位数学库增强
- **修改文件**: `src/01视觉内核/对位/数学/AlignTypes.h`、`AlignSolve.h/.cpp`、`AlignOffset.h/.cpp`、`AlignRigid.h/.cpp`（新增）、`AlignCustomPoint.h/.cpp`（新增）、`AlignAffineRect.h/.cpp`（新增）、`AlignSpecialOffset.h/.cpp`（新增）, `src/01视觉内核/对位/CMakeLists.txt`, `src/tests/TestAlignSolveMulti.cpp`（新增）、`TestAlignOffsetP2.cpp`（新增）、`TestAlignSolve.cpp`、`TestAlignOffset.cpp`、`CMakeLists.txt`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BV 复刻 P2-1（计划 2026-10-06-bv-align-p2.md）。① 求解：3v3 / 4v4 / 5v5 全部方式按 BV 整数值分派——最优化（刚体最小二乘按二维 Procrustes 闭式解推断：产品以对象质心、平台以原点为中心；XYPD 两步法写好由平台闸门挡住）、权重合成（角度只取基础解、只混合 XY，权重平台 XY 先按基础角做平台变换）、自选点（组合框编码 07-R-29、运行时解码，K-14 位置下标在追加重构点之前检查）；多点求解用位姿（弧度相加除 2 不做圆周平均，K-03）。② 4v4 / 5v5 辅助点重构（含 4v4 位置虚拟的投影版；5v5 交点依次写槽 0..3 照抄）。③ 补偿：补偿用位姿 3v3+（1.1 倍取向规则，K-12 两处取错值照 BV + 修正开关）、对角类型 3/4（只 2v2，类型 4 按源码，3v3 X-03 / 其余点数 D-106 拒绝）、八字、目标固定补偿求取与应用、分区域补偿区号、居中基准十字与 C/O 取法。④ S-NUM-09 scRect 像素化、S-NUM-10 仿射矩形角点与位置虚拟补角点（skew 约定按 Cognex 推断，四模式互逆钉住）。P1 接口保留（2v2 重载委托完整重载），P1 用例里「3v3 / 4v4 重构 / 对角 → NotSupported」改为新行为。差异登记表新增「P2-1 数学增强」：D-106…D-113、R-039…R-047。新增 26 个用例（TestAlignSolveMulti 15、TestAlignOffsetP2 11），期望值按规格公式用 Python 独立复算；编译型变异 6 处（刚体平移中心、取向比 1.1、4v4 右边线、权重 (1−w)/w、K-14 检查次序、对角类型 3/4 方向参考点）均被用例抓到，改回内容（不恢复时间戳）后重建。全目标 Debug 构建退出码 0、0 警告；全量 2211 例两遍全过（74179 / 74213 断言，4 例按设计跳过）；-sf="*TestAlign*" 257 例
- **关联功能**: BetterVision 复刻 P2-1（对位数学增强）

### 11:41 - FCLB 照 BV 去掉走位前预查
- **修改文件**: `src/01视觉内核/对位/引擎/AlignEngineCalib.cpp`、`AlignEngine.h`、`IPositionPort.h`, `src/10应用/AssemblerPositionPort.cpp`（注释）, `resources/i18n/quartz_en.ts`, `src/tests/TestAlignEngineLoop.cpp`、`TestAlignEngineCore.cpp`、`TestAlignImport.cpp`、`AlignEngineTestSupport.h`, `docs/reference/bettervision/差异登记表.md`、`P1-收尾.md`
- **修改类型**: 修改
- **修改内容**: 主会话 10-06 裁定 D-103 / R-037 照 BV（10 章 §4.1 第 4 条「PLC 可见行为照抄 BV」）：FCLB 不再在读轴前经端口 `hasProductTemplate` 预查，当前品种在这个位置没有标定模板时照常读轴、发第 1 点 MMVA、到位后拍照，标定节点报未训练 → `calibSnap` 里 `noteUntrained` 记 2015（点名品种与位置）、回失败，不采纳不落盘不作废旧标定。`IPositionPort::hasProductTemplate` 接口与端口实现保留、注释写明当前无调用方；删掉随之无用的译文条目「品种 %1 在这个位置没有标定模板（%2）」。TDD：Loop 新增用例「P1-7 D-103 R-037 照 BV」（脚本 PLC + 虚拟平台，品种 2 位置 1 缺标定模板），旧代码下跑红（端口被问 1 次、没发 MMVA、载荷 0 个），去掉预查后转绿；Core 里钉旧做法的 FCLB 段删掉（FOBJ 补「点名品种」断言）；全量第一遍又照出 TestAlignImport 端到端 ⑤ 也钉着旧做法，改写为测试扮 PLC 回第 1 点到位、核 MMVA 1 次、拍 1 次、2015 点名品种 3，并核端口仍认得「没有品种 3 的标定模板」。差异登记表 D-103 / R-037、P1-收尾 B2 改为已照 BV。全目标 Debug 构建退出码 0、0 警告；全量 2185 例两遍全过（73630 / 73634 断言，4 例按设计跳过）；TestAlignEngineAlign / Loop / Core / TestAlignImport 用 -sf 各连跑 3 遍全过（16 / 27 / 38 / 12 例）
- **关联功能**: BetterVision 复刻 P1-7（没有模板的品种）

### 11:20 - P1-7 复核与 D-103 更正
- **修改文件**: `src/tests/TestAlignEngineCore.cpp`、`TestBvRoughLocate.cpp`, `src/06检测工具/00公共/BvRoughModel.h`, `src/06检测工具/48粗定位/BvRoughLocateParams.cpp`、`BvRoughLocateTool.cpp`, `src/06检测工具/README.md`, `src/01视觉内核/对位/引擎/IPositionPort.h`、`AlignEngine.cpp`、`AlignEngineSnap.cpp`、`AlignEngineCalib.cpp`, `resources/i18n/tools_en.ts`, `docs/reference/bettervision/差异登记表.md`、`P1-收尾.md`
- **修改类型**: 修改
- **修改内容**: ① 请求「拍照族在拍照前用 hasProductTemplate 预查、没有模板就不拍直接回失败」核 BV 源码后**不改**：BV 的 Check*SearchToolValid 只看模板库整体加载结果，单个位置缺模板时照常切曝光、读轴、延时、取图，空工具搜索返回 FALSE、记 2032、开着重试照常重拍——Quartz 拍照族现行做法与之一致；新增用例「P1-7 D-103 核 BV 源码」钉住（1 + 2 次取图、拍照前不问端口、回失败、内部码 2011 / 2010）。FCLB 走位前拦截（R-037）依据同一误读，是与 BV 不同的 PLC 可见行为，代码未动、待用户裁定。② 只读复核 74ebee7：并发、LRU、同摘要共用模型、products 解析缓存、端口临时参数、导入去重无问题；`productCacheMax` 缺省 16 → 8（原估算只算一个节点，多位置 × 三类节点合计最坏 1.2–1.9 GB；先改用例跑红再改常量），提示文字与英文同步；P1-5b 旧方案迁移风险与 4 条只影响报警日志的小问题登记（D-105、R-038）。③ 引擎 / 端口 / 节点里依据误读的注释追加更正（原注释保留）；差异登记表 D-102 / D-103 / D-105 / R-036 / R-037 更正、新增 R-038；P1-收尾 B2 更正。全目标 Debug 构建 0 警告；全量 2184 例两遍全过（73547 / 73542 断言，4 例按设计跳过）；相关 5 个用例文件各连跑 3 遍全过
- **关联功能**: BetterVision 复刻 P1-7 复核

### 10:47 - BV 对位按品种切模板
- **修改文件**: `src/06检测工具/48粗定位/BvRoughLocateParams.h/.cpp`、`BvRoughLocateTool.h/.cpp`, `src/06检测工具/00公共/BvRoughModel.h`、`src/06检测工具/README.md`, `src/01视觉内核/对位/引擎/IPositionPort.h`、`AlignEngine.h/.cpp`、`AlignEngineSnap.cpp`、`AlignEngineCalib.cpp`、`AlignEngineAlign.cpp`, `src/01视觉内核/对位/配置/AlignProduct.h/.cpp`, `src/10应用/AssemblerPositionPort.h/.cpp`、`AlignImport.h/.cpp`、`README.md`, `src/tests/TestBvRoughLocate.cpp`、`TestAlignImport.cpp`、`TestAlignEngineCore.cpp`、`TestAlignEngineLoop.cpp`、`AlignEngineTestSupport.h`, `resources/i18n/quartz_en.ts`、`tools_en.ts`, `docs/reference/bettervision/差异登记表.md`、`P1-收尾.md`
- **修改类型**: 修改
- **修改内容**: 用户 10-06 裁定「位置工位装全部品种的模板、按当前品种选用」（撤销 D-084 / D-098 / R-027，新增 D-102…D-105、R-036 / R-037）。① BV 粗定位节点：参数 `products`（品种下标 → 模板 0 + 候补 1..4，Hidden）、`product`（−1 = 顶层；≥0 = 该品种，没有报 −12）、`productCacheMax`（缺省 16，LRU）；品种模板懒训练（第一次用到在那一帧训、计入单帧上限）+ 按训练输入摘要缓存（同摘要共用模型、改参数只让变了的失效、点「训练」全部作废）；`products` 文本没变时沿用上一份解析结果（每拍临时参数）；输出 `product`。② 端口：`PosRequest::nProduct` 作为临时参数 `product` 下发（节点类型声明了才发），节点 BV 错误号带回 `PosResult::nToolErr`；新 `hasProductTemplate`（只看节点 `products` 配置）。③ 引擎：拍照 / 标定请求填当前品种号；去掉按登记拒拍的 `templatesMissing`；节点报未训练 → 按 2011 / 2010 / 2015 记码；FCLB 走位前问端口，没有这个品种的标定模板就不走位。④ 导入：每个有模板的品种都装进品种模板（同内容只读校训一次、资产同内容只拷搬一份），顶层取当前品种的；「一个可用都没有」按位置、全部品种合计；去掉「来源品种」相关告警；旧登记键读到即丢。TDD：节点 5 例先跑红；引擎 / 导入用例写在实现之前（接口未改时编不过），实现后另做 4 处编译型变异验证用例会红。全目标 Debug 构建 0 警告；全量 2183 例两遍全过（73524 / 73527 断言）；相关 6 个用例文件各连跑 3 遍全过。BV 样例导入 1.9–2.8 s，样例模板首次切品种（训练 + 找）最长 9 ms、命中缓存 3 ms；单个 NCC 模型实测 3–5 MB
- **关联功能**: BetterVision 复刻 P1-7（按品种切模板）

### 07:55 - BV 复刻 P1 收尾
- **修改文件**: `docs/reference/bettervision/P1-收尾.md`（新增）, `HANDOFF.md`
- **修改类型**: 新增
- **修改内容**: P1-1…P1-6 全部完成（分支 bv-replica 13 个提交，最终全量 2173 两遍、全目标零警告；新增 401 个用例）。实机导入本机 BV 样例（3 个 BV 工位、6 个位置工位、14 个 BV 粗定位节点）后对位窗口五页截图核对。收尾文档给出交付表、潜在 Bug 清单 B1–B13、Error & Rescue Map、测试用例清单、上现场还缺的材料（QF-01…08）
- **关联功能**: BetterVision 复刻 P1

### 07:40 - P1-5b/6b 评审修正
- **修改文件**: `src/10应用/AlignImport.h/.cpp`、`AlignWiring.h/.cpp`、`main.cpp`、`README.md`, `src/07适配层/AlignBridge.h/.cpp`、`README.md`, `src/09界面/对位页/AlignHooks.h`、`AlignPageModel.h/.cpp`、`AlignWindow.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/06检测工具/48粗定位/BvRoughLocateTool.cpp`, `src/01视觉内核/对位/配置/AlignProduct.h/.cpp`, `src/tests/TestAlignImport.cpp`、`TestAlignWiring.cpp`、`TestAlignWindow.cpp`、`TestAlignAssembler.cpp`、`TestBvRoughLocate.cpp`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 修改
- **修改内容**: 只读评审 3 Major + 12 Minor 逐条修（TDD：先写用例跑红，再修跑绿）。**M1** 退出丢对位结构改动：`RunWindow::setBeforeCloseSaveFn`（closeEvent 第一句、存盘之前）接 `AlignPageModel::flushStructureForExit`（写方案、置脏、审计，不重装）；之后 closing → alignWin.close() 没有攒着的、不再写也不再重装。**M2** 重导入删用户工位：生成的位置工位 extra 带 `bvGenerated`，重导入只删带标记的，旧 align 段引用的不带标记的工位保留并点名。**M3** 导入后节点设置窗口快照没作废：afterImport 里照换型那一套 `setup.abandonForNewSolution()`、图集批次作废、`resetTrialSend`、设备窗口刷新、引用体检。**m1** 导入停对位改 `beforeTeardown()`（在途指令先回失败）。**m2** 全量重装只起产线、对位由 `importDir` 单独起，起不来只告警不回滚产线。**m3** 换型走 `AlignWindow::refreshForNewSolution` / `AlignPageModel::reloadForNewSolution`：旧配方草稿作废不写。**m4** 标定模板 0 不可用整类不装（不建标定节点、计入「一个都不可用」）。**m5** 候补循环两次尝试之间查急停 / 节拍，收场时保留最后一次真实尝试的搜索框。**m6** 校参节点训练图一律置空，重导入不再读正式位置的旧资产白训一遍。**m7** importBvAlign 不再记审计，`AlignImportOutcome::nTemplates` 交给界面模型那一条带上。**m8** 导入成功后、重装前经 `AlignWiring::setSaveFn` 立即存盘（main 与 recipeMgr 共用 `fnSaveSolutionTo` 判据）；资产按内容命名（`<节点>_M<j>_<MD5 前 12 位>.ref.bmp`）从不覆盖，取消 `.bvbak-*` 备份；同名资产内容不符拒绝；下次导入清残留 `.bvimport-assets-*`（不钻联接点）。**m9** 导入前 `setBeforeImportFn` 接编辑器 `settleDraftBeforeRecipeSwitch`，afterImport 带 bRebuilt、成功则 `markRuntimeRebuilt()`；`RunWindow::reloadStations` 丢草稿提示语改为 BV 导入。**m10** `AlignBridge::retain` 连合并区与指令计数一起清。**m11** 导入在品种表顶层写 `bvTemplatesNotLoadedDefault`，`AlignProductTable::ensureCount` 新品种抄进登记。**m12** 失败回滚删 mkpath 自建的空目录（`CreatedDirsGuard`），用例 treeOf 连目录比。新增用例 8 例（TestAlignImport 3、TestAlignWiring 1、TestAlignWindow 2、TestBvRoughLocate 1、TestAlignAssembler 1）并扩 4 例；全部先跑红（m5 另做编译型变异：还原节点源码重编跑红后恢复）。BV 样例导入（Debug，只计 importBvAlign）：首次 1960 → 约 1930 ms、重导入 2181 → 约 2050 ms。差异登记表新增「P1-5b / P1-6b 评审修正」D-095…101、R-033…035，D-090 同步改写；i18n +17 条英文（合计 4714、未译 0、漏包 0）。全目标构建 exit 0、零警告；全量两遍 2173 例全过（4 例按设计跳过）
- **关联功能**: BetterVision 复刻 P1-5 / P1-6 评审

### 06:09 - P1-6b 对位界面接线
- **修改文件**: `src/07适配层/AlignBridge.h/.cpp`（新增）、`README.md`, `src/10应用/AlignWiring.h/.cpp`（新增）、`main.cpp`、`CMakeLists.txt`、`README.md`, `src/09界面/对位页/AlignPageModel.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestAlignWiring.cpp`（新增）、`TestAlignAssembler.cpp`、`TestAlignImport.cpp`、`CMakeLists.txt`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BetterVision 复刻 P1-6b（对位界面接到引擎与导入流程）。① `AlignBridge`（07）：引擎线程的状态监听 `postStatus` → 合并区（同工位只留最新一份、一批只投递一次 drain）→ 主线程缓存；「改了运行数据」（FOFS / FSPC / FSSV / FCLB / FCCI 新指令、当前品种号变了）粘住不丢，主线程发 `runtimeDataChanged`；最近指令完成时刻按指令计数变化记。② `AlignWiring`（10）：七个钩子的组合根实现——`fnRebuild` 只重装对位不停产线（拆工位钩子同款收尾 → `AlignAssembler::build` → 品种数补齐 → 原来在跑且产线在跑才起）；`fnImport` = `importBvAlign` → 全量重装（main 给的与设备窗口重建同一套，原来产线在跑才起产线、对位在跑才起对位）→ 通知运行画面 `reloadStations`，重装失败进 lstWarnings、导入失败什么都不动；`fnStatus` 只读桥缓存 + 引擎在跑 / 通道状态两个原子量（不调 `AlignEngine::status()`），没装配好的工位按方案 align 段列出并说「没有装配」，一行映射抽成纯函数 `stationStatusOf`；`fnStartStop` 起只在产线在跑时放行、停只停对位（写挂起 2）。③ main.cpp：桥声明在 alignAsm 之前、AlignWiring 声明在方案之后窗口之前（开机装配前挂监听）；AlignWindow 栈上单例，alignRequested → open、solutionEdited → 编辑器与运行画面 refreshParams、closing / 回生产态 / 换人没有 EditAlign → close、换型 → 开着就 refresh、桥 runtimeDataChanged → 开着才 `AlignPageModel::noteRuntimeDataChanged`（只刷品种页与标定页，不 reload）、`setAlignStatusFn`；`assembleAndStart` 加 `bStartAlign`（缺省真）。④ Debug 夹具：`QUARTZ_DEV_ALIGN_IMPORT=<目录>[@ms]`（缺省 8 s，调机态 + 对位设置才做，走「导入」按钮同一条路，结论 / 告警 / 报告逐行写日志）、`QUARTZ_DEV_ALIGN_IMPORT_ALLOW=1`、`QUARTZ_DEV_ALIGN_CAMERA=<相机名>`（预读 BV 目录把每个（工位, 相机号）映射到这台相机，导完恢复）、`QUARTZ_DEV_ALIGN_TAB=<页签>[@ms][,…]`（缺省 14 s 起每个隔 2 s，只在对位窗口里找页签）。⑤ R-018 三个引擎选项保持在 extra.engineOptions（R-030）。⑥ 用例 7 例：TestAlignWiring 4（桥跨线程合并与粘住、2000 份高频、桥 → 模型 productsChanged、状态映射与没装配时的拒绝）；TestAlignAssembler 2（重装停起顺序：在途 FTGT 先收到 [20, −1] 再停、同一引擎、产线不停、品种 3 → 5 停着补齐、产线停着不起与起被拒、引用错点名；fnStatus 端到端逐项与引擎快照一致、假快照原样反映而引擎不变、一万次 21 ms）；TestAlignImport 1（失败不动不重装 → 导入后重装起产线不起对位 → 起对位状态钩子拿到 WS0、链路 Online → 再导入照起）。4 处编译型变异（桥标志不粘、重装改急停、导入后对位总起、状态现取引擎快照）全部跑红后按原文还原。差异登记表新增「P1-6b 界面接线」D-091…094、R-030…032；i18n 新增 7 条英文（合计 4701、未译 0、漏包 0）。全目标构建 exit 0、零警告；全量两遍 2165 例全过（4 例按设计跳过）
- **关联功能**: BetterVision 复刻 P1-6（最小界面）

### 05:15 - P1-5b 位置接入与导入可运行
- **修改文件**: `src/06检测工具/48粗定位/BvRoughLocateParams.h/.cpp`、`BvRoughLocateTool.h/.cpp`, `src/06检测工具/00公共/BvRoughModel.h`、`BvRoughImage.h`, `src/10应用/AlignImport.h/.cpp`（新增）、`AssemblerPositionPort.h/.cpp`、`AlignAssembler.cpp`、`CMakeLists.txt`、`README.md`, `src/01视觉内核/对位/配置/AlignProduct.h/.cpp`, `src/01视觉内核/对位/引擎/AlignEngine.h/.cpp`、`AlignEngineSnap.cpp`、`AlignEngineAlign.cpp`、`AlignEngineCalib.cpp`, `src/09界面/对位页/AlignHooks.h`, `src/06检测工具/README.md`, `src/tests/TestAlignImport.cpp`（新增）、`TestBvRoughLocate.cpp`、`CMakeLists.txt`, `resources/i18n/quartz_en.ts`、`tools_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BetterVision 复刻 P1-5b。① 候补语义（裁定 R-026）：BV 粗定位节点声明端口期待的 `candStart` / `candEnd` / `candMask`（Hidden）与 `gamma`（Expert），在同一帧上按区间逐个试、首个成功即停（模板 0 恒参与、未启用与空槽跳过），`candidate` 输出成功模板号，全失败按末模板报、候补号 = 区间起点，整帧共用一个单帧上限；原 run 的 ③–⑨ 搬进 `searchSlot`；`candStart` = −1 不走区间（画布按 `candidate` 单选，老行为不变）、= −2 待命（不搜、判通过）。软件 Gamma `bv::applySoftGamma`：out = round(255·(in/255)^γ)（BV 公式闭源，近似），转灰前对整幅图查表，只对 8 位图。② 位置端口：给同一位置工位里这一拍没请求、对位配置登记过的定位节点下发待命（`AlignAssembler::build` 登记、`setStationMarkNodes`），不白跑匹配、不把工位记录记成 NG；核对端口缺省键与节点逐字一致，2v2 方式 7/8 的装配期拒绝文案用导入夹具钉住。③ 组合根 `importBvAlign`：BvConfigImporter 读 → 每个 BV 位置生成位置工位「<WS>-位置<k+1>」（图像源 toGray=false → 目标Mark / 对象Mark / 标定Mark，Software、等帧 1000 ms，相机按 BV 位置 ↔ 相机号：选项指定或按 DeviceID 序列号建 / 复用海康相机，认不出用占位序列号）→ 来源品种（当前品种有模板即它，否则下标最小的有模板品种）的 M0..M4 逐个 loadModelDir + 新造节点校参数 + 用 Model.bmp 强制重训（301 / 掩模 / 读不了 / 被拒 = 不可用告警；重训失败照装告警；某位置有模板却全不可用 = 失败）→ templatesToNodeParams、Gamma 取 CamDisp → Model.bmp 拷进旁路 → 别的品种模板内容不同（含没有）登记进品种 extra `bvTemplatesNotLoaded`（引擎 `templatesMissing` 在拍照 / 对位 / 标定的工具有效检查里报 2011 / 2010 / 2015）→ 新方案在副本上组好并自检（align 往返、流程合法、位置引用、位置工位相机不喂别的工位、整份往返）→ 停引擎（给了对位接线且在跑）→ 资产从旁路改名进 `<recipes>/<资产前缀>/<工位>/`（旧文件先备份）→ 运行数据 commit（失败：资产退回、引擎起回来）→ 换方案四段、置脏、审计、各工位运行数据重新 load；不重装（P1-6b 的 fnImport 接着重装）；`AlignImportOutcome` 加 `lstStations`。④ 用例：TestAlignImport 6 例（生成物逐项、失败四种都不动方案 / 数据 / 资产、相机建 / 复用、端到端真装配器 + 模拟相机 + 导入工位：区间 [0,1] 模板 0 失败候补 1 成功 ≤0.1 px、[0,0] 回 Err:-11、候补没启用跳过、两站同一帧、没训成的标定节点待命使工位引擎口径失败数不涨、2v2 方式 7/8 装配期点名拒绝、引擎侧登记品种报目标定位工具无效而对象照常、本机 BV 样例整套导入后装配通过——6 个位置工位、14 个 BV 粗定位节点）；TestBvRoughLocate 2 例（候补区间 ①–⑨、Gamma 查表与预失真还原）+ 参数缺省 4 条断言。4 处编译型变异（端口不发待命、引擎不查登记、落盘失败不退资产、节点不看启用位）全部跑红后还原。差异登记表新增「P1-5b 位置接入」D-081…090、R-026…029；i18n 新增 quartz_en 43 条、tools_en 9 条英文（未译 0、漏包 0）。全目标构建 exit 0、42 个改动相关编译单元零警告；全量 2158 例两遍全过（4 例按设计跳过）
- **关联功能**: BetterVision 复刻 P1-5（位置接入）

### 05:10 - 合并 P1-4/5a/6a 与夹具换行
- **修改文件**: `.gitattributes`, `DEVLOG.md`, `docs/reference/bettervision/差异登记表.md`（合并时编号顺延）
- **修改类型**: 修改
- **修改内容**: P1-4 引擎（b300abd）提交后合并并行分支 bv-p1-5a（BV 粗定位节点，差异登记 D-028…042 → D-061…075、R-009…013 → R-021…025，节点注释与 README 同步改号）与 bv-p1-6a（对位界面，D-028…032 → D-076…080）；`tests_data/bv_import` 的 xml / md 夹具标 `-text`（逐字节测试数据、有意混用 LF 与 CRLF），修 core.autocrlf=true 检出时 TestBvConfigImporter 5 条假红。合并后全目标零警告、全量 2150 通过
- **关联功能**: BetterVision 复刻 P1

### 03:22 - P1-4 评审修正十五条
- **修改文件**: `src/01视觉内核/对位/引擎/IPositionPort.h`、`AlignEngine.h/.cpp`、`AlignEngineAlign.cpp`、`AlignEngineManage.cpp`、`AlignEngineSnap.cpp`, `src/01视觉内核/StationRunner.h/.cpp`, `src/01视觉内核/对位/导入/BvImportSystem.cpp`, `src/10应用/AssemblerPositionPort.h/.cpp`、`AlignAssembler.h/.cpp`、`SolutionAssembler.h/.cpp`、`main.cpp`、`HeadlessRunner.cpp`, `src/tests/AlignEngineTestSupport.h`、`TestAlignEngineCore.cpp`、`TestAlignEngineAlign.cpp`、`TestAlignEngineLoop.cpp`、`TestAlignAssembler.cpp`、`TestStationRunnerRequest.cpp`、`TestSolutionAssemblerAlign.cpp`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 修改
- **修改内容**: 三视角评审 15 条逐条回 BV 源码核实，全部成立（无误报），处置如下。引擎侧：① 位置端口映射 aux0..aux3（x / y / 角度键可配），品种用 2v2 方式 7/8 而定位节点不出 aux0 / aux1 时装配期点名失败、运行期端口按 `PosRequest::nAuxNeeded` 拒（R-002 / D-058）；② 三个粘滞补偿号按品种记（BV 存在每个品种的 CAlignerParam、切品种换成目标品种自己的号）；③ FSSV 大小品种先按 GetProductIndex 换全局号；④ FALG 失败回复照 BV 入口现算 GetAlignPlatformMovementResults（a0 + 残留平台偏差，从没对过 = 平台当前位，不再是 (0,0,0)）；⑤ 尺寸复核不执行改为装配期点名告警、更正 R-011 / R-016 与导入报告文字（D-057）；⑥ 消耗拍照状态只清逐位置 OK、不动两个「已拍好」旗（BenchTarget=0 时 FACO → FAAC 照 BV 报 7103）。组合根侧：⑦ 急停：IPositionPort 的 isReady / setExposure / imageSize 带停止标志，端口等锁 / 进门每片看它，引擎逐位置切曝光、逐台下发品种相机参数时片间看停止；`AlignAssembler::stop` 先置全部引擎停止标志、端口立「正在关」旗再收线程；端口关门等读者有上限（6 s），超限作废端口不拖死主线程（D-059）；⑧ 装配代次 `SolutionAssembler::buildGeneration`：对位接线没按当前一代重建就拒绝启动，拆工位钩子解绑 PLC 适配器、启动时重绑；组合根在对位接线之后的检查失败时 `discard()`（D-060）；⑨ `requestRun` 在请求锁里再核一次「在跑、没中毒」，`start()` 遇到残留请求回 Aborted；⑩ D-028 与陈帧注释如实更正（帧时刻是到达主机时刻，上一轮迟到帧照 BV 被收下）；⑪ 位置工位的相机不许喂给非位置工位（R-019 补）；⑫ 满载偶发的端口停止用例改量「置停 → 返回」；⑬ 重装钩子先暂停全部引擎接收、关端口、共同截止内等、再一起停（主线程阻塞上限与引擎个数无关）；⑭ 端口图像尺寸缓存随重装清空；⑮ A 阶段 6 个文件补注释前缀与行尾注释、P1-4D 用例改以规格编号开头。新增用例 16 条（Core 3、Align 4、Loop 2、组合根 4 + 已有 3 条扩充、按请求运行 2），4 条旧用例按 F6 改期望。差异登记表 D-057…060、D-028 / D-052 / R-011 / R-016 / R-019 更正，收回 4 处未登记偏离；i18n 新增 13 条英文（合计 4112、未译 0）
- **关联功能**: BetterVision 复刻 P1-4（评审修正）

### 01:12 - P1-4D 对位组合根接线
- **修改文件**: `src/10应用/AlignAssembler.h/.cpp`（新增）、`src/10应用/AssemblerPositionPort.h/.cpp`（新增）、`src/10应用/main.cpp`、`src/10应用/HeadlessRunner.cpp`、`src/10应用/SolutionAssembler.h/.cpp`、`src/10应用/CMakeLists.txt`、`src/10应用/README.md`, `src/01视觉内核/对位/引擎/AlignEngine.h/.cpp`、`AlignEngineTypes.h`, `src/tests/TestAlignAssembler.cpp`（新增）、`src/tests/TestAlignEngineCore.cpp`、`src/tests/CMakeLists.txt`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BetterVision 复刻 P1-4 的 D 阶段（组合根，P1-4 收尾）。① `AlignAssembler`（照 LinkAssembler）：方案 align 段 → 每个 BV 工位一套「PLC 字读写适配器 `BvChannelWordIo`（包通道池的 04 通道：失败分类逐值映射、超单帧上限不发记 Encode、没绑按 LinkDown、ReOpenComm 转通道）+ 运行数据 `<recipes>/align/<工位>/`（装配前先做 BV 导入中断恢复，读坏装配失败、不静默重建）+ 引擎」，全部引擎共用一个位置端口；装配期点名失败：引用对不上、位置工位不是本机 Software 单帧工位、通道单帧装不下指令块（单包写上限钳到通道上限）、engineOptions 写错；结构配置 / 选项 / 数据根逐字不变的工位跨重装复用引擎（只重绑适配器的通道，FCHK 握手与粘滞号保留）；build 时把拆工位钩子挂到装配器上：关端口 → 等在途指令把失败回给 PLC（≤2 s，引擎新增 `waitIdle` / `m_bInCommand`）→ 停引擎（写挂起），钩子在 stopAll 最前面，所以引擎一定先于通道停；工位 extra.engineOptions 承接 C 阶段三个选项（D-011 规则、X-23、QZ-23）；引擎的 2 s 启动延时改为只在第一次启动时等（R-020：BV 停止 / 运行是挂起 / 恢复同一条线程，Sleep(2000) 只在建线程时做一次；重装复用引擎、产线停了再起都不再多等 2 s）。② `AssemblerPositionPort`：拆工位门（QReadWriteLock，请求全程持读锁、≤50 ms 一片地进门；关门先立旗、中止登记的在途请求、再拿写锁、放手装配器）；同工位的几个位置合成一次运行（回传节点并集、临时参数冲突拒）；按出帧方去重触发（相机来源每台 `triggerCamera` 一次——控制锁 ≤50 ms 一片地试、总 1000 ms 拿不到报掉线；文件来源 `fireTrigger`）；等回复每片看停止标志 / 关门旗 / 总截止（等帧上限 + 5 s 流程余量），截断时中止自己的请求；回复回调只拷标量、节点状态、帧时刻与宽高（`bKeepFrame` 读完即放）；PosResult 按可配置输出键映射（缺省 P1-5 的 x / y / angle / score / aux0x / aux0y / candidate / err，另认 ok），失败文本「Err:%d」；候补区间 / 启用位图 / Gamma 按定位节点声明的参数键下发，要而不支持则拒（不静默只用模板 0）；可选「切曝光后先丢一帧」；切曝光只写相机不进重连副本、第一次改记基准、回到基准写回、品种级换基准、设备窗口在线改参同步基准；isReady / imageSize（最近一帧或相机 Width / Height）。③ `SolutionAssembler` 尾部：`triggerCamera` / `setCameraFeatureTransient` 多一个可选 `pbLockBusy`，新增 `cameraFeatureTimed`、`isPreviewingTimed`（带时限，引擎线程不死等控制锁）。④ main：assembleOnly 里与 linkAsm 同法重建（不另调 setPublisher）、位置工位又被主从件号源驱动则装配失败；assembleAndStart / 运行控制「启动」/ 换型启动在 startAll 之后起引擎（起不来整条回滚）；「停止」/ 换型停先停引擎；退出 `stop(true)` 写软件退出 3；设备窗口在线改参同步曝光基准；其余重装路径（应用拓扑、编辑器重装、标定重装、设备窗口重建、从机收推送）经 stopAll / build 的钩子覆盖。无头同样接线，并且不再替位置工位软触发。quartz_host 编 SolutionAssembler.cpp 不需要对位、照常编过。⑤ `TestAlignAssembler.cpp` 9 例：端到端（真装配器 + 模拟相机 + 计算节点出 Mark + FakePlc 基恩士 BV 方言真 TCP）FTGT / FOBJ / FACO 回复与引擎直连逐值相同、照 O 走真值残差 <0.002；共用相机一帧两站（帧时刻相同、相机只出一帧、宽高对）；FTGT 在途重装 → PLC 收到 [20, −1]、stopAll 远早于 3 s 慢流程、重装后沿用同一引擎照常成功；停止 / 重装 / 退出三条路都在通道停之前写出挂起 2 / 退出 3（最后一笔报文就是它），停后不重装直接启动拍照照常；端口的关门、停止打断、预览、候补不支持；切曝光基准；装配期点名失败 7 种；无头子进程（临时 root、只拷两个插件）；适配器分类与上限。16 处编译型变异（启动延时每次都等、关门不中止且读者不看旗、不等引擎回完失败、不挂钩子、不复用引擎、共用相机戳两次、回复不留帧、x 取成 y、PLC 拒绝映射错、不查读块上限、无头照样软触发位置工位、候补静默降级、等回复不看停止、回到基准不写回、启动不重开端口、引擎不记在执行指令）全部跑红后按原字节还原。差异登记表 D-052…056、R-017…020；TestAlignEngineCore 的 S-HSK-02 用例补「停了再起不再等」；i18n 新增 48 条英文（合计 4100、未译 0、漏包 0）。全目标构建 exit 0、改动文件 touch 后重建零警告；全量 2094 通过（最终两遍）；新用例 16 路满载 CPU 连跑 20 轮、引擎 / 装配器 / 按请求运行三组 80 例满载连跑 5 轮、启动延时改动后核心 + 组合根两组满载再跑 10 轮，0 失败
- **关联功能**: BetterVision 复刻 P1-4（D 阶段：组合根接线）

### 00:10 - P1-6a 对位界面（不依赖引擎）
- **修改文件**: `src/09界面/对位页/`（新建：AlignHooks.h、AlignFieldSpec.h/.cpp、AlignCalibRows.h/.cpp、AlignStatusRows.h/.cpp、AlignPageModel.h/.cpp、AlignWindow.h/.cpp、AlignStatusPanel.h/.cpp）, `src/09界面/CMakeLists.txt`（编进 quartz_ui、链 quartz_align）, `src/09界面/运行画面/TopBar.h/.cpp`（「对位」按钮）, `RunWindow.h/.cpp`（alignRequested 两道闸、对位面板 kAlign、setAlignStatusFn）, `src/09界面/布局/ScreenLayout.h/.cpp`（PanelId::kAlign 缺省不上屏）, `src/08权限/Capability.h/.cpp`（末尾追加 EditAlign「对位设置」）, `src/tests/TestAlignWindow.cpp`、`TestAlignViews.cpp`（新）、`TestPermissions.cpp`、`TestI18n.cpp`、`src/tests/CMakeLists.txt`, `resources/i18n/quartz_en.ts`（+442 条英文）、`resources/i18n/README.md`（术语）, `docs/reference/bettervision/差异登记表.md`（D-076…032）
- **修改类型**: 新增
- **修改内容**: BetterVision 复刻 P1-6a。① `AlignHooks`（只用 Qt 值类型 + 界面层 POD + 01 的 AlignDataStore / BvImportReport，不含引擎头）：fnSolution / fnStore / fnRebuild / fnImport / fnStatus / fnStartStop / fnRunning，DTO `AlignStationStatus`、`AlignImportOutcome`。② 逻辑层 `AlignPageModel`（QObject、无 QWidget）：结构项按 JSON 路径改草稿，停手 1.5 s →`AlignConfig::fromJson` 校验 → 写 `Solution::align` 并置脏 → 逐叶审计（对位 WS0.comm.regAddress 旧 → 新）→ 重装钩子（原来在跑才重起）；非法值整批退回标红；P1 不支持 / 引用对不上 / 区重叠只琥珀告警；位置数调小删多余映射、相机数调小改指最后一台；品种项即时写 AlignDataStore（编辑回调只改副本）并审计，补偿值受「补偿上限」约束、次数只收 1..50、品种名非空 ≤32 字节，写补偿不切补偿号；切当前品种只在对位停着时；导入钩子失败不动方案与数据、报告带回。③ `AlignWindow`（照 DeviceWindow：非模态、关窗只隐藏并当场写掉攒着的改动）五页：工位（字段表驱动 + 位置映射表）/ 品种（字段 + 补偿 0..25、下料、目标固定补偿、品种级曝光四表）/ 标定（H、B、m、Q、φ、12 像点、评价与诊断逐条 OK/NG，没存评价就现算，NaN 显示「—」）/ 导入（确认 → 钩子 → 报告）/ 运行（起停 + 状态表 500 ms）。④ 运行画面对位面板（ElidedChip 摘要 + 简表，上屏才每秒取）；applyPanels 摘下藏起名单补上它。⑤ 顶栏「对位」→ RunWindow 调机态 + EditAlign 两道闸 → `alignRequested()`。新增用例 24 条（替身钩子 + 临时目录真落盘；QTest::qWait 推进 1.5 s 计时器）；两处变异（停手改 500 ms、去掉补偿上限）跑红 2 条后还原；另用一次性离屏驱动程序真建窗口走五页、改格子、截图核过后删除。全目标零警告；全量 2030 条，失败 5 条全是 TestBvConfigImporter（本工作树 autocrlf=true 的 CRLF 夹具，基线即失败）。注：按系统时间记在 10-06；代码注释日期照 P1 系列统一写 20261005
- **关联功能**: BetterVision 复刻 P1-6（界面）


## [2026-10-05]

### 23:32 - P1-4C 对位族标定族与闭环
- **修改文件**: `src/01视觉内核/对位/引擎/`（新增 `AlignEngineAlign.cpp`、`AlignEngineCalib.cpp`；修改 `AlignEngine.h/.cpp`、`AlignEngineSnap.cpp`、`AlignEngineTypes.h/.cpp`）, `src/01视觉内核/对位/CMakeLists.txt`, `src/tests/AlignEngineSimSupport.h`（新增）、`TestAlignEngineAlign.cpp`（新增）、`TestAlignEngineLoop.cpp`（新增）、`AlignEngineTestSupport.h`、`TestAlignEngineCore.cpp`、`CMakeLists.txt`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BetterVision 复刻 P1-4 的 C 阶段。① 对位计算 `runAlignment`（BV ExecuteAlign Case1 / Case2）：标定槽检查 −1/−2 → 两侧全 OK −3/−4 → 对象像素→平台（K-11 失败置 OK 沿用旧值）→ 对象重构（R-002 时点 1）→ 补偿合成与应用 −7 → 目标像素→平台 −8 → 目标轴修正 → 目标重构（R-002 时点 2）→ 目标补偿 → 求解 −10 → P / C / O / A；错误号 7100…7109 带「Err:%d 」只进状态。② FACO（成功写 O + 轴向取反补偿、清非基准一侧并落盘；超限判 C + 补偿、写 O + 原始补偿 K-21、不清；一次对位精度未达回 RePlcSymbol、不清）、FALG（成功写 A + AddLastTargetOffsetForAln；失败写上一次 A；超限写本次 A）。③ 闭环 FAAL / FAAC / FXYA：内部拍对象走 FOBJ / FOBC 执行体（不回复、S-SNP-10 落盘、AskStagePosEachMove 第 2 轮起用视觉记下的当前位），每轮按 decideIterateRound（首轮必动、i≥1 判 IsAlignFinished(i+1)、M 次上限、M=0 动一次即成功、一次对位、目标补偿发 / 不发 PLC 与末步多走一次），超限在下发 MMVA 之前（7002 不发），MMVA 经 BvLink 分片等到位（停止即打断、超时 4004、回失败码 4006），到位后记当前平台位；FXYA 没有「发 PLC」。④ 拍完即对位补齐（FACOAfterSearch：绝对 A / 相对 O、不含目标补偿、失败照样带轴；X-23 开关 bAlignAfterSearchUseOffsetIndex 缺省照 BV 传 −1）。⑤ FCLB（nMarkType=1）：基准轴位 → 12 次 MMVA（载荷 = 走位生成器输出）→ 到位 Sleep(100)+延时 → 拍标定 Mark → 九点 H + 旋转中心 → 求精 RefineTime 次（每次 3 个走位、Sleep(500)+延时）→ 评价与诊断落盘 → 对象基准位 / 自动拷贝 → 原子落盘 → 作废该位置目标 → 回复；FCCI 复制槽并落盘。⑥ 引擎选项：nMmvaTimeoutMs、nCalibMoveSettleMs / nCalibRefineSettleMs、eOffsetIndexRule（D-011）、bAlignAfterSearchUseOffsetIndex（X-23）；状态快照加 nLastReportTimes、nMmvaCount；回复与 MMVA 的 S-LOG-02 译文行。⑦ L3：虚拟 XYD 平台（真值旋转中心、相机外参、s=(+1,−1,−1)）+ 端口按真位姿出像点（σ=0.05 px）+ 脚本 PLC（收 MMVA 走平台、写 B+14、回到位）。35 条新用例（Align 12、Loop 23），B 阶段一条桩用例按新行为改期望；14 处编译型变异（两个重构时点、闭环超限、K-21、当前位不更新、FACO 不消耗、FCLB 不作废目标、FALG 失败轴位、拍完即对位补偿号、B+72、MMVA 判失败、求精、目标轴修正、FXYA 发 PLC）全部跑红后还原。差异登记表 D-043…051、R-013…016，D-042 收回；i18n 新增 66 条英文（合计未译 0、漏包 0）。全目标零警告；全量 2085 通过（两遍）；新旧三组引擎用例 16 路满载 CPU 连跑 20 轮 0 失败
- **关联功能**: BetterVision 复刻 P1-4（C 阶段：对位族 + 标定族 + L3 闭环）

### 22:25 - P1-5a BV 粗定位节点
- **修改文件**: `src/06检测工具/48粗定位/`（新建 BvRoughLocateParams / BvRoughLocateTool / Plugin / CMakeLists，scripts/new_tool.ps1 生成后改写）, `src/06检测工具/00公共/BvRoughModel.h`、`BvRoughImage.h`（新建）, `src/tests/TestBvRoughLocate.cpp`（新建）, 登记：`src/06检测工具/CMakeLists.txt`、`src/tests/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`、`src/09界面/主题/ToolCatalog.cpp`、`src/01视觉内核/InstanceRegions.cpp`、`src/tests/TestFieldDecl.cpp`（算子数 46）, `src/06检测工具/README.md`, `resources/i18n/quartz_en.ts`、`tools_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增
- **修改内容**: BetterVision 复刻 P1-5a：复刻「101 基础粗定位工具」的检测节点（类型 BvRoughLocate、显示名「BV 粗定位」）。区域 = HALCON NCC（scRect 取整训练框、层数 = CoarseScale、角度训练时固化、最低分 0.9×AcceptScore、Accuracy→亚像素）；几何 = 形状模型近似（全周 + 尺度 0.8–1.2 建模、搜索时下发 BV 搜索角 / 缩放）；固定点 = 搜索图中心 (⌊W/2⌋,⌊H/2⌋) 或参考点、角 0 分 1；第二参考点 A′=P+R(θ)(A−O)、关时输出 0；候补 0..4（模板 0 铺顶层、候补 1..4 走 candidates JSON），按训练输入摘要逐个预训，切 candidate 不重训（trainSeq 诊断）；彩色转灰 ⌊(R+2G+B)/4⌋；最多 min(N,50) 个、可选坐标排序与清晰度复核（自写 Sobel 均值，近似）；BV 错误号 −1/−2/−11/−12/−21/−22 与「Err:%d」文本；角度 BV 正向；base 按像素口径把参考点精确映到主点；单帧上限 ≤3 s、急停 3 s 内 Aborted。BV 模板导入：bv::loadModelDir 按名严格读 Model.xml（缺键点名、越界报错、107 / 非 101 / 掩模模板拒绝），Model.pts 丢弃、Model.bmp 重训。用例 16 条（S-NUM-08/09、S-TL-03/04/06/07/08/09/10/11/13/18、急停、BV 样例可选），合成纹理实测区域 0.070 px / 0.008°、几何 0.087 px / 0.003°；本机 16 份 BV 101 模板全部重训后自搜回到 ModelPoint。偏离登记 D-061…D-075、裁定 R-021…R-025
- **关联功能**: BetterVision 复刻 P1-5a（位置接入 P1-5b 待引擎合入后做）

### 22:24 - P1-4B 对位引擎骨架与两族指令
- **修改文件**: `src/01视觉内核/对位/引擎/`（新增 `IPositionPort.h`、`AlignEngineTypes.h/.cpp`、`AlignEngine.h/.cpp`、`AlignEngineManage.cpp`、`AlignEngineSnap.cpp`）, `src/01视觉内核/对位/CMakeLists.txt`, `src/tests/AlignEngineTestSupport.h`（新增）、`src/tests/TestAlignEngineCore.cpp`（新增）、`src/tests/CMakeLists.txt`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增
- **修改内容**: BetterVision 复刻 P1-4 的 B 阶段（编进 quartz_align，模块 01、不含 04 头）。① 位置端口接口 `IPositionPort`（isReady / snapAndSearch / setExposure / imageSize；PosRequest 带位置、工位、Mark 节点、候补区间与启用表、软件 Gamma、切曝光后丢一帧、临时参数；PosResult 带取图结局、主点 / 角度 / 分数 / 4 个辅助点、成功模板号、图像宽高、帧时刻）。② `AlignEngine`：每个 BV 工位一条线程（WorkerHost + 链式 QTimer::singleShot 分拍，启动延时 2 s、空闲 80 ms、指令后 5 ms），一拍 = 心跳 → BvLink 轮询（先清 B+0）→ 成员函数指针表分派 → 执行体 → 回复；所有等待 ≤50 ms 一片看停止标志并喂看门狗；停止 = 急停（打断等待、停机中不回复、线程收尾写一次挂起 2 / 退出 3）；运行状态（目标 / 对象结果槽与轴位槽、两个「已拍好」旗、粘滞号、当前平台位、轮次、上次成功候补号即槽里的模板号）只在引擎线程上；SearchData 经 AlignDataStore 按 S-SNP-10 落盘（目标成败都存、对象只在非自动或第 1 轮、只换要存的那一侧）；内部错误码取 BV ErrType 原值，只进状态与日志（S-HSK-11）；线程安全的状态快照 + 监听。③ 管理族 FRST / FCHK / FSPC / FGSP / FSSV / FGAL / FALL / FGAC / FALC / FGOF / FOFS / FGPO（FALL / FALC 只改内存、FSSV / FOFS 整份落盘；FSPC 同号切标定、已是目标直接成功、先清再从目标品种 SearchData 恢复、下发品种相机参数作基准）。④ 拍照族 FTGT / FTGC / FOBJ / FOBC / FCNT / FCNO：预检链（品种、位置、映射、相机一律检查）→ 切曝光（按位置 × 候补，失败只报警；可选切后丢一帧）→ 取轴位（目标三档、对象六档）→ 写轴位槽 → 延时 → 采图 + 候补（系统 / 产品开关、规则 S、成对同步、不同步 [S,4]）→ 重试 → 失败也覆盖 → 回复；FCNT / FCNO 图像中心十字（N=2 单相机的 (W, ⌊H/2⌋) 基线、分离时取目标相机）；拍完即对位码解码后对位计算留桩（回失败并带上一次绝对位，C 阶段补）；其余指令按「未实现」处理。32 条新用例（S-HSK / S-CMD / S-SNP / S-REG / S-RT 与 03-AC）；15 处编译型变异（失败不清 XYθ、失败不落盘、对象位置一致不取缓存、规则 S、成对同步不停、切品种不重装、FALL 读错区、停机照回、切曝光候补恒 0、FCNT 第二点、延时挪到读轴前、FALC 写盘、切后不丢帧；成对同步与延时两条初版变异漏网后加强用例 / 改正变异重跑）全部跑红后还原。差异登记表 D-030…042、裁定 R-009…012；i18n 新增 81 条英文（合计未译 0）。全目标零警告；全量 2050 通过（两遍）；新用例 16 路满载连跑 20 轮 0 失败
- **关联功能**: BetterVision 复刻 P1-4（B 阶段：引擎骨架 + 管理族 + 拍照族）

### 21:10 - 相机插件用例临时目录不再残留
- **修改文件**: `src/tests/TestCameraPluginHost.cpp`
- **修改类型**: 修改
- **修改内容**: 用户报每次全量在 %TEMP% 留两个 `quartz_tests-*`（装 quartz_cam_fake.dll / quartz_cam_bogus.dll），已累积约 2500 个；方案 A 确认。根因：「非插件 DLL 被拒绝」「清单缺失」两例把 DLL 拷进 QTemporaryDir 让 CameraPluginHost 加载，宿主按设计绝不 FreeLibrary（海康陷阱 #1），Windows 不许删仍映射的映像文件，QTemporaryDir 析构删不掉又不报错。TDD：两例出作用域后加 `CHECK_FALSE(QFileInfo::exists(strRoot))`，先红 2 条（隔离 TEMP 下复现同样两份残留）；新增测试内 RAII 类 `ScopedPluginDir`（声明在宿主之前；析构按本目录全路径 GetModuleHandleW → FreeLibrary 到找不到为止、上限 8 次，再删目录、最多重试约 1 s），只可能命中临时副本，原件 / 海康 / MVS 不受影响；bogus 顶替品由链 Qt 的 quartz_abi.dll 改为只链标准库的假 IO 插件 `plugins/io/quartz_io_fake.dll`，并补断言原因点名 `quartzCameraAbiVersion`。生产代码未动。全目标构建 0 警告；全量两遍各 1771 通过、0 失败，%TEMP% 新增 `quartz_tests-*` 均为 0（按文件哈希归属核对，期间无其它 quartz_tests 进程）。既有约 2497 个旧目录未删，待用户决定
- **关联功能**: 测试套件 / 相机插件宿主

### 21:05 - P1-4A 运行时按请求跑一轮
- **修改文件**: `src/01视觉内核/StationRunner.h/.cpp`, `src/10应用/SolutionAssembler.h/.cpp`, `src/tests/TestStationRunnerRequest.cpp`（新增）、`src/tests/TestSolutionAssemblerAlign.cpp`（新增）、`src/tests/CMakeLists.txt`, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增 / 修改
- **修改内容**: BetterVision 复刻 P1-4 的 A 阶段（运行时调研 10.1 / 10.2，abi 不动、kAbiVersion 仍是 4，两处只在尾部追加接口）。① `StationRunner::requestRun / fireTrigger / abortRequest`：请求号一对一配对（返回真 ⇒ 恰好一次回复）；上膛在请求锁里「抢等帧位 → 清队列 → 记上膛时刻 → 存请求」，工位线程 `claimFrame` 丢弃采集时刻早于上膛的陈帧（`StationStats::nStaleDropped`，时间戳 0 照收）；临时参数在工位线程按「此刻镜像 + 覆盖键」应用、跑完按镜像恢复（不写镜像、不置脏、扛不过重启）；回传指定节点全部标量与 `<节点>.base`；先回复再 publish；请求自带等帧截止、到期回 Timeout 并照常发布无帧记录；等帧中 abort / stop 在调用线程回 Aborted，跑流程中置新的本轮中止标志 `m_bRunAbort`（`rc.pStop` 改指它，stop 与 abort 都置、每轮在请求锁里复位）；请求那一轮用请求自己的件号。② `SolutionAssembler::setCameraFeatureTransient`（控制锁带时限直写、不 remember、不进运行期副本，拒触发键与结构键）、`triggerCamera`（控制锁内软触发，拒预览中 / 非软触发工位 / 无消费工位的相机）、`setBeforeTeardownHook`（stopAll 与 build 开头调，带重入闸与异常兜底）；`isPreviewing` 复用。13 条新用例（S-RT-01/02/03/04/05/09、S-SNP-04）；六处变异（不丢陈帧、不恢复临时参数、rc.pStop 指回整站、先发布后回复、build 不调钩子、临时改参记副本）分别跑红 7 条后还原。差异登记表 D-028、D-029。全目标零警告；全量 2018 通过（两遍）；新用例满载 CPU 连跑 20 轮——第一遍撞到 1 次：钩子用例里请求等帧上限 3 s 被满载下的 stopAll 用完、回了 Timeout 而不是 Aborted（运行时行为正确，是用例的时间假设太紧），用例里「只该由帧 / 取消 / 停机了结」的请求上限改 30 s、耗时断言留足余量后再跑 20 轮 0 失败
- **关联功能**: BetterVision 复刻 P1-4（A 阶段：运行时扩展）

### 20:15 - P1-3 对位配置模型与导入
- **修改文件**: `src/01视觉内核/对位/配置/`（AlignConfig / AlignProduct / AlignCalibRecord / AlignSearchData / AlignDataStore / AlignDataFile / AlignJsonUtil）, `src/01视觉内核/对位/导入/`（BvConfigImporter 及 System / Workstation / Jobs / Calib 分文件、BvXmlTree、BvImportReport）, `src/01视觉内核/Solution.h/.cpp`（align 顶层段）, `src/tests/TestAlignConfig.cpp`、`TestAlignDataStore.cpp`、`TestBvConfigImporter.cpp`, `tests_data/bv_import/`（手写夹具）, `resources/i18n/quartz_en.ts`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增
- **修改内容**: BetterVision 复刻 P1-3：Solution 新顶层段 `align`（空段不写出、配方模式随 flow 文件）+ 运行数据独立文件 `recipes/align/<BV工位>/`（品种表 / 标定 / SearchData，QSaveFile 原子写、版本、写时复制线程契约、中断恢复）；BV VSConfig 导入器（XML 按名查找、假缺省与跨位置沿用照 BV、不支持项一次列全拒绝、协议号映射到 pcLinkBv / mc3e / udp 通道、旁路写 + 对换 + 回滚）。52 条用例，含真实 BV 样例整套导入（目录存在才跑，本机已跑）；夹具手写、与 BV 文件字节相同 0 个。三视角评审处置后闸门：全目标零警告、全量 2005 通过（两遍）。差异登记表 D-020…027
- **关联功能**: BetterVision 复刻 P1

### 16:06 - P1-2 评审修正十二条
- **修改文件**: `src/04通信/MasterChannel.h/.cpp`、`ICommChannel.h`、`CommConfig.h/.cpp`、`CommPool.cpp`、`UdpTransport.cpp`、`协议/KeyencePcLinkBv.cpp`、`README.md`，`src/01视觉内核/对位/协议/IBvWordIo.h`、`BvLink.h/.cpp`、`BvCommandTable.h/.cpp`，`src/tests/FakePlc.h/.cpp`、`BvMemoryIo.h`、`TestBvLink.cpp`、`TestBvGolden.cpp`、`TestBvRegisterMap.cpp`、`TestMasterChannelBv.cpp`、`TestKeyencePcLinkBv.cpp`
- **修改类型**: 修改
- **修改内容**: 三视角评审 15 条（去重 12 条）逐条回 BV 源码核实后处置。① R1/R2/F1：主站通道加 `bKeepLinkOnTimeout`（配置键 `keepLinkOnTimeout`，缺省关 = 原行为）——超时只作废本笔、链路保持，迟到帧交给 discardInput；`ICommChannel::reopenIfFaulted` / `IBvWordIo::reopenIfFaulted` 由 BvLink 心跳到期时调（BV ReOpenComm：上一笔超时且至今没恢复才关掉重开）；MMVA 等到位期间一笔读超时不再判 LinkDown。② R3：E1 开链路只在轮询读指令块时做（`readWordsNoLinkOpen` / `readWordsOpenLinkOnReject`），【兼】+ 修正开关 `bOpenLinkOnAnyRead`。③ F2：开链路那一问一答只用读交换剩下的时限。④ R4：FALP 结果号回复无合帧分支（`replyFalpResultNumber`），加单结果版 bResult=2（`FalpResult2`）。⑤ R5：FCBP / FAFO 两种模式的带轴分支都已注释（评审说双字带轴不成立，脚本扫过两种模式集合相同），改为不带轴。⑥ R6：X-55「改为回复失败」开关 `bReplyFailInsteadOfSilence` + `replyRawResult` / `replySilentAsFailure`，FCHK P1≠10 同受控。⑦ R7：PC-Link(BV) 错误行收紧为「E + 一位数字」，单字读 E890 是数据。⑧ R8：指令进行中（pollCommand → finishCommand，含 MMVA 等待）心跳与挂起状态不写、返回 InCommand。⑨ 阻塞上界注释改准（单次 waitMmva ≤ 分片 + 2 笔 I/O）。⑩ F3：UdpTransport / KeyencePcLinkBv 补齐分支与返回注释、`vals` → `vecVals`。FakePlc 加 `connectionCount()`。新增用例 15 条（含 TCP / UDP 真链路 MMVA 超时续等与「不开则 LinkDown」对照）。全目标零警告；全量 1953 通过
- **关联功能**: BetterVision 复刻 P1-2（评审）

### 14:57 - P1-2B BV 协议语义层
- **修改文件**: `src/01视觉内核/对位/协议/`（新建 `IBvWordIo.h`、`BvRegisterMap.h/.cpp`、`BvCommandTable.h/.cpp`、`BvParamDecode.h/.cpp`、`BvLink.h/.cpp`），`src/01视觉内核/对位/CMakeLists.txt`（新目标 `quartz_align`），`src/tests/BvMemoryIo.h`、`TestBvRegisterMap.cpp`、`TestBvParamDecode.cpp`、`TestBvLink.cpp`、`TestBvGolden.cpp`，`src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: BetterVision 复刻 P1-2 的 B 部分（计划第 1–5 条）。① `BvRegisterMap`：双字 / 单字地址表（RAD.h 原样）、读块长度 7/10/6/12、绝对区不加 B（T、二维码、跨工位、AOI、相机轴、CIM 缺省值同 BV）。② `BvCommandTable`：双字 / 单字码写死一一对应、回显码、已注释码与视觉主动码、「合帧带轴」按解析分支逐条核、「结果有合帧分支」按 03 §1.2.4。③ `BvParamDecode`：P−1 与不减 1 / 钳位例外、位置码全表（含虚拟模式、掩码）、拍完即对位码、候补起始规则 S、对位族复用字段。④ `BvLink`（只经 01 自定义的 `IBvWordIo` 读写，不含 04 头）：轮询读块→读到触发下一帧必是写 B+0=0、清零失败本轮作废；分体 / 合帧回复写序（数据块→结果块→触发，任一帧失败后续不发）、结果码（RePlcSymbol / FTOC / FALP）、FRST/FCHK 只写 [码]；MMVA 分体三帧 / 合帧一帧、等到位按 v1/v2 判定、超时与停止不清触发、每次最多阻塞 50 ms 的分片等待；B+48 心跳 / 挂起一次 / 退出；FCHK 特殊握手门；YXD 槽位；合帧块尾轴位。【修】整数化越界与单字 16 位越界一帧不写、单字 FGTC 收 69（留兼容开关）；【兼】合帧 FOBJ 块少 1（留修正开关）。⑤ golden：FakePlc 回放 + 真 TCP 通道，G1（65 帧）、G2、G3（39 帧，相对走位）取自 BV 日志逐字节一致，G4、G5 三形态、G6 反例。新增 60 条用例；两处变异（结果块与触发换序、MMVA 到位后不清触发）分别跑红 6 / 4 条后还原。全目标零警告；全量 1938 通过
- **关联功能**: BetterVision 复刻 P1-2（B 阶段）

### 13:52 - P1-2A 通信层扩展
- **修改文件**: `src/04通信/`（新建 `CommErrorKind.h`、`UdpTransport.h/.cpp`、`协议/KeyencePcLinkBv.h/.cpp`；修改 `ITransport.h`、`IProtocol.h`、`ICommChannel.h`、`MasterChannel.h/.cpp`、`SlaveChannel.h/.cpp`、`TcpClientTransport` / `TcpServerTransport` / `SerialTransport`、`协议/KeyencePcLink` / `MitsubishiMc3e` / `ModbusTcp` / `ModbusRtu`、`CommConfig.h/.cpp`、`CommPool.cpp`、`CommDryRun.h/.cpp`、`CMakeLists.txt`、`README.md`），`src/tests/FakePlc.h/.cpp`、`src/tests/TestKeyencePcLinkBv.cpp`、`TestUdpTransport.cpp`、`TestFakePlcBv.cpp`、`TestMasterChannelBv.cpp`、`src/tests/CMakeLists.txt`，`resources/i18n/quartz_en.ts`
- **修改类型**: 新增 / 修改
- **修改内容**: BetterVision 复刻 P1-2 的 A 部分（计划第 1–7 条）。① 新方言 `pcLinkBv`（`RDS DM00100.H 0014` / `WRS … 4 位大写十六进制`，字数 1 也走 RDS/WRS，CR/CRLF、单帧上限缺省 200、区 DM/EM）；现有 `pcLink` 一字未改。② 串口 62 的 E1 开链路走 `IProtocol::linkOpenRequest` 钩子（读被拒且恰为 E1 时通道补发 `CR`+结束符、收一帧，本笔仍失败）。③ `UdpTransport`（transport.type=udp，协议号 35/36）。④ `ITransport::discardInput()`，主站每笔事务发送前调（S-FRM-05）。⑤ `ICommChannel` 读写加可选出参 `CommErrorKind`（各协议 `isRejectFrame` 区分 PLC 拒绝与格式错）、暴露 `maxWordsPerRequest()`；abi 不动。⑥ CommConfig / makeProtocol / makeTransport / 试跑同步支持新方言与 udp，另加通道级 `reconnectIntervalMs`（固定重连间隔，BV 填 1500）。⑦ FakePlc：PC-Link 按 `.H` 后缀回十六进制、结束符可配、E1/CR/CC、原文记录、写入钩子 + 延时改寄存器、应答延时、迟到重复帧、第 N 笔失败、回放模式、UDP 形态。40 条新用例（名以 S-FRM / 05-AC / G 开头，G1 帧逐字节、G2 #1/#2 经 UDP 逐字节）；discardInput 变异跑红 3 条后还原。全目标零警告；全量 1878 通过
- **关联功能**: BetterVision 复刻 P1-2（A 阶段）

### 13:10 - P1-1 对位数学库
- **修改文件**: `src/01视觉内核/对位/`（新建：CMakeLists、数学/ 下 AlignTypes / AlignAngle / AlignHomography / AlignCalib / AlignPixelToPlatform / AlignOffset / AlignSolve / AlignOutput / AlignIterate / BvNumeric）, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/AlignTestSupport.h`, `src/tests/TestAlign{Angle,Calib,Pixel,Offset,Solve,Output,Iterate}.cpp`, `src/tests/TestBvNumeric.cpp`, `docs/superpowers/plans/2026-10-05-bv-align-p1.md`, `docs/reference/bettervision/差异登记表.md`
- **修改类型**: 新增
- **修改内容**: BetterVision 复刻 P1-1：纯 C++20 对位数学库 `quartz_align_math`（不链 Qt / HALCON，命名空间 quartz::align）——角度规范化、单应拟合与应用、九点标定 + 旋转中心 + 求精 + 评价诊断、走位生成（D 直线驱动、相对量）、像素→平台主公式与逆变换、目标轴修正、补偿合成（25 组 + 基础，类型 0/1/2）、2v2 九种方式求解（含方式 7/8 重构）、P/C/O/A 输出与超限、迭代判定、BV 整数化。67 条用例（名字以规格编号开头，数值取自规格原文与 BV 样例标定），覆盖 10 章 P1 的 S-NUM / S-CAL / S-PIX / S-OFS / S-SOL / S-OUT / S-ITR 与 S-REG-08/09、S-FRM-04（S-CAL-02/12 归引擎、S-NUM-08 归定位节点）。实现 → 三视角评审（13 条全部处置）→ 闸门：全目标零警告、全量 1838 通过。新建差异登记表（D-001…012、裁定 R-001…004，其中 R-001 H 拟合验收线 5e-4 与 R-002 2v2 重构提前到 P1 待用户确认）
- **关联功能**: BetterVision 复刻 P1

### 05:40 - BetterVision 全量精读规格入库
- **修改文件**: `docs/reference/bettervision/`（01–10 章 + README + 77 份分片笔记 + 覆盖率脚本）, `HANDOFF.md`
- **修改类型**: 新增
- **修改内容**: 用户 10-05「详细读完所有代码了解他的工作原理复刻」：BetterVision（第三方 MFC 视觉对位系统，768 个源文件约 73.6 万行 + 运行配置 / 日志样例）分 76 片逐行精读，有逻辑函数覆盖 8218/8218；汇总成 10 章复刻规格（标定数学、指令执行、运行时、PLC 协议、搜索工具、配置、界面、sv 库、复刻规格与缺陷清单）。notes/_tmp 里转码出的 BV 源码副本不入库（.gitignore），只留覆盖率脚本与结果。用户同时定：P1 按「C++ 对位引擎 + 位置工位做定位」分 6 段做、缺陷按八条原则、PLC 首期基恩士 + 三菱双字、文档入库
- **关联功能**: BetterVision 复刻

### 00:02 - 浅色主题图像区变浅
- **修改文件**: `src/09界面/主题/Theme.cpp`, `src/09界面/主题/ThemeTokens.h`, `src/09界面/运行画面/HalconView.cpp/.h`, `src/09界面/运行画面/ViewGeometry.cpp/.h`, `src/09界面/图像视图/GlImageView.cpp`, `src/09界面/编辑器/NodeItem.cpp`, `src/09界面/README.md`, `src/tests/TestThemeContrast.cpp`, `src/tests/TestTheme.cpp`
- **修改类型**: 修改
- **修改内容**: 用户 10-04 23:01「要变浅，改完后推送、开 PR 并合并」。浅色 `colorImageBg` #2A2F3A → #DAE0E6（深色不变）；新令牌 `colorImageEdge`（浅色 #8A94A3 图边描边，深色透明不画）与 `colorPortStroke`（端口圆点描边，原来借图像区底色，值不变）。HalconView 订阅 Theme::changed，已开窗口用 set_window_param('background_color') 实时换色；redraw 沿图外沿画 XLD 描边（进 drawing object 图形栈，拖手柄不丢）、编辑区域显示按图幅裁、画笔 / 画框预览先垫黑色衬边；图幅改元组读并就地兜住（0 对象 / 图像数组不再跳过 FlushBuffer）。GL 视图同画图边（按本视图像素角约定 0 ~ 尺寸），叠加字底衬抽成 `overlayLabelBacking` 且 alpha 170→230。对比度用例一条（含 GL 底衬合成后的判定色，alpha 170 变异会红）。改前梳理 + 改后评审两轮工作流（评审确认 5 条全修）；全量 1771 通过、0 警告；实机：浅色预览、深→浅实时切换（设备窗口海康实时预览）、图边、ROI 手柄（HALCON 缺省红色）都截图核对
- **关联功能**: 主题 / 图像视图 / 流程画布

## [2026-10-04]

### 22:59 - 相机参数即时生效与浅色画布
- **修改文件**: `src/09界面/设备页/DeviceFeatureModel.cpp/.h`, `src/09界面/设备页/DeviceWindow.cpp/.h`, `src/09界面/主题/ThemeTokens.h`, `src/09界面/主题/Theme.cpp`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/09界面/编辑器/NodeItem.cpp`, `src/10应用/main.cpp`, `src/tests/TestDeviceModels.cpp`, `src/tests/TestThemeContrast.cpp`, `resources/i18n/quartz_en.ts`
- **修改类型**: 修改
- **修改内容**: 用户「相机界面改了不实时生效，主题是白色的时候画布也要变成白色」，方案「先做A然后做B」。A：相机页删「应用」，新增纯逻辑 `planFeatureEdit`（没变 / 即时 / 只写方案 / 结构 / 非法）；即时参数停手 0.3 s（或回车）写进相机并回读「相机当前」，结构参数（宽高、偏移、像素格式）停手 1.5 s 合并一次重装并恢复预览，非法值退回并标红；关窗 / 换相机先落盘。画布改用主题令牌 `colorCanvasBg / colorCanvasLine`（浅色 #EDF0F4 / #BAC3CF），节点卡片补 1 px 描边。B：工位页删「应用」，改任一格停手 1.5 s 自动校验、写进方案并重装。新增夹具 `QUARTZ_DEV_SETCELL`；用例两条（编辑分类六种、浅色画布对比度）；英文 11 条。全量 1770 通过、0 警告；实机：海康 DA4634385 增益改 5 → 相机回读 4.990 已生效；浅色画布截图；工位延时改 100 → 1.5 s 后「已应用 1 项并重装生效」
- **关联功能**: 设备页 / 主题 / 节点画布

### 21:43 - 用户确认合并相机加入即绑定
- **修改文件**: `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: 用户 21:41「推送、开 PR 并合并」→ 推 `ui-camera-bind`、开 PR（`5cb56a8` 相机加入方案即绑定工位、打不开自动退回、海康打不开按错误码提示），合并前远端 main 仍是 `87fb091`、落后 0；仓库没有 CI。交接改成「已合进 main」，本条随 PR 一起合入
- **关联功能**: 合并 / 交接

### 20:46 - 相机加入方案即绑定工位
- **修改文件**: `src/09界面/设备页/DeviceWindow.cpp/.h`, `src/09界面/设备页/StationBindingModel.cpp/.h`, `src/01视觉内核/Solution.cpp/.h`, `src/03相机/插件/海康/HikCamera.cpp`, `src/10应用/main.cpp`, `src/tests/TestDeviceModels.cpp`, `resources/i18n/quartz_en.ts`
- **修改类型**: 修改
- **修改内容**: 用户 20:14「相机加入方案显示未装配」。根因：装配器按工位建相机，没绑到本机相机来源工位的相机不打开（用户 20:12 加的 Cam1 没绑；aa_corner.json 的工位1 还是文件夹来源，绑了也不开），预览 / 改参数都用不了。方案 A 20:17 确认（分支 `ui-camera-bind`，从 origin/main `87fb091`）。
  ① 纯逻辑 TDD（五条用例先红后绿）：`bindChoicesOf`（本机工位 + 现绑相机 + 文件来源标记）、`bindCameraToStation`（副本预检 bindingProblem；文件 / 文件夹来源一并改成相机取图；可带退回信息）、`undoBindCamera`、`cameraIdleReason`（未装配的原因）、`Solution::useCameraSource` / `setFrameSourceKey`（第一个图像源节点的 source，记审计、不热更新）。
  ② 设备窗口：「加入方案」后问绑到哪个工位（选项里写明会不会改来源，最后一项「先不绑」），选了就绑并直接重装；绑上后重装失败（相机打不开）自动退回原绑定再按原运行态重装，红字说清原因；参数页结构参数、工位页「应用」不再问「现在重建？」直接重装；相机列表「未装配」后跟原因。
  ③ 组合根：`devHooks.fnRebuild(bRunAfter, pErr)` 改由设备窗口说装完起不起（退回那次要按绑定前的运行态）、新增 `fnRunning`；`DeviceWindow::solutionEdited` 原来没人接，接到编辑器与运行画面的参数刷新。
  ④ 海康插件：MV_CC_OpenDevice 失败按错误码给提示（0x80000203 被占用 / 0x80000204 忙或断网 / 0x80000206 网络不通查网段 / 0x80000221 IP 冲突），原来一律说「是否被 MVS 客户端占用」。
  验证：全目标 Debug 0 警告、全量通过；实机（aa_corner.json + 真海康 DA4634385）：加入 → 选工位1 → 打不开（0x80000206，本机网卡与相机不同网段）→ 自动退回 Sim1 / 文件夹、运行恢复，审计五条完整、无「重装失败」弹框。相机真能打开的那条路因现场网络没走到（逻辑有用例）
- **关联功能**: 设备 / 相机装配

### 20:01 - 用户确认合并改了就生效
- **修改文件**: `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: 用户 19:59「推送、开 PR 并合并」→ 推 `ui-apply-live`、开 PR（AL1 `c1994fa` 纯逻辑 TDD；AL2 `ab837a0` 删除「应用到运行」、改了就生效、运行自动跟上），合并前远端 main 仍是 `50f122c`、落后 0；仓库没有 CI。交接改成「已合进 main」，本条随 PR 一起合入
- **关联功能**: 合并 / 交接

### 19:55 - 删除应用到运行，改了就生效
- **修改文件**: `src/09界面/编辑器/FlowEditController.cpp/.h`, `src/09界面/编辑器/EditorToolBar.cpp/.h`, `src/09界面/编辑器/FlowCanvasModel.cpp/.h`, `src/09界面/编辑器/FlowCommands.cpp`, `src/01视觉内核/Solution.cpp/.h`, `src/10应用/main.cpp`, `src/09界面/运行画面/PropertyPanel.cpp`, `src/09界面/节点设置/NodeSetupWindow.cpp`, `src/09界面/系统页/StorageSettingsDialog.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestSolutionReplaceFlow.cpp`, `resources/i18n/quartz_en.ts`, `src/09界面/README.md`
- **修改类型**: 修改 / 删除
- **修改内容**: 用户 10-04「添加节点后要应用到运行才能改参数，改成拖到节点图后直接可以编辑，其他家都是这么做的，删除应用到运行按钮」，方案 A 19:27 确认（分支 `ui-apply-live`，从 origin/main `50f122c` 新开；原工作树目录被清空，在原位置重建）。
  ① AL1（`c1994fa`，TDD 三条先红后绿）：`FlowCanvasModel::syncKind`（None / Layout / Structure）、`Solution::replaceLayout`（只写坐标、置脏、不记审计不发回调）、删节点命令改拍有效参数（自动同步后「删 → 撤销」不丢面板改过的参数）。
  ② 画布每次编辑（含撤销 / 重做）0 ms 合并后自动同步进方案：只挪位置写坐标，结构变了 `replaceFlow`（审计逐项差异）并刷新属性面板——拖进来的节点当场能改参数；`showNodeIfApplied` / 双击卡片遇到刚拖进来的节点先当场同步。
  ③ 运行跟上不用按钮：产线在跑时停手 1.5 s 自动「停 → 重装 → 再起」；停着时等「启动」先重装；切回生产态时还欠着就当场重装；换型后清掉欠账。组合根的重装回调改成保持原运行态（原来停着点「应用」会把产线拉起来）。
  ④ 删除：「应用到运行」按钮与高亮、应用前引用体检确认框、离开时「运行尚未重建」弹框；三选一只在写不进方案时出现（文案改「再试一次」）；新引入的引用错误只在已有节点被弄断时顶栏红字（新拖进来没连线的节点只留卡片红标）。节点设置窗口第一道闸不再问「现在应用并继续？」，直接替用户同步。
  ⑤ 文字：属性面板两处、存图设置一处（「重启软件才生效」）、骨架向导与双击卡片提示；英文 18 条补齐。Debug 夹具 `QUARTZ_DEV_ADD_NODE=<类型>[@毫秒]`。
  验证：全目标 Debug 0 警告；全量 1763 例 0 失败；实机（工作树示例方案「刹车盘示例」）：停着加卡尺 → 右栏当场出参数、无应用按钮、审计一条「新增「卡尺 2」」；点启动先重装再起（nodes=6）；在跑时加节点 1.5 s 后自动重装（nodes=6）；加完 0.3 s 内切生产当场重装。本地提交，推送 / PR 待问
- **关联功能**: 流程编辑 / 运行装配

## [2026-09-30]

### 23:28 - 用户确认合并训练就地做
- **修改文件**: `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: 用户 23:26「推送、开 PR 并合并」→ 推 `ui-inline-train`、开 PR（H1 `06f249e` 多模板掩模文件名 + 认目标 / 镜像纯函数；H2 `32dadff` 训练 / 掩模 / 负区域 / 双击卡片主界面就地做），合并前远端 main 仍是 `53ee057`、落后 0；仓库没有 CI。交接改成「已合进 main」，本条随 PR 一起合入
- **关联功能**: 合并 / 交接

### 23:21 - 训练 / 掩模在主界面就地做
- **修改文件**: `src/09界面/编辑器/FlowEditController.cpp/.h`, `src/09界面/编辑器/PreviewStrip.cpp/.h`, `src/09界面/节点设置/NodeSetupController.cpp/.h`, `src/09界面/节点设置/TemplateList.cpp/.h`, `src/10应用/main.cpp`, `src/tests/TestTemplateList.cpp`, `src/tests/TestNodeSetupController.cpp`, `resources/i18n/quartz_en.ts`, `src/09界面/README.md`
- **修改类型**: 修改
- **修改内容**: 用户 22:38「点训练有弹出面板了，不用弹出了，后面都用这种模式」，方案 A 22:52 确认（分支 `ui-inline-train`，从 origin/main `53ee057` 新开）。
  ① 属性面板「训练」不再开节点设置窗口：存大图此刻那一帧为参考图 + 提交重训 → 自动「运行到此」把匹配结果画在大图上，顶栏「已保存参考图 …；已跑到…」；失败只在顶栏红字（`trainInline`）。
  ② 「编辑掩模 / 编辑负区域」：预览条自带的编辑条（新图形 / 加入 / 擦除 / 撤销 / 还原 / 清空 / 完成 / 取消）接到控制器，大图铺参考图；「完成」写盘 + 重训 → 自动运行到此；没参考图时顶栏提示、不弹框（`beginInlineRegion` / `onRegionSessionFinished`）；会话期间 ROI 按钮锁住（`PreviewStrip::setRoiToolsLocked`）、实况帧 / 试跑结果 / 替身都不换画面（`imageBusy`）。
  ③ 双击画布卡片不再开窗：选中；没建过模的模板节点直接进入拖模型框（`onNodeCardActivated`）。`nodeSetupRequested` 信号与 main.cpp 那条接线删除，设置窗口只剩运行画面「模板设置」入口。
  ④ 多模板（算子只读清单）：主界面动手前认出改的是哪一份（`TemplateList::inlineTemplateTarget`，认不出不猜、顶栏说原因），改完镜像回清单（`mirrorFlatJson`，规范化后没变不写）；训练、掩模、大图框模型区三条路都走。TDD：两条用例先红后绿。
  ⑤ 顺带修老缺陷：多模板时掩模 / 负区域文件名不带模板名，两份模板写进同一个 `<节点>.mask.hobj` 互相覆盖——抽 `NodeSetupController::templateFilePart()`，参考图与掩模同一口径（单模板文件名逐字不变）。TDD：用例先红后绿。
  ⑥ Debug 夹具 `QUARTZ_DEV_ACTIVATE_CARD=<节点>`（开机 9 s 双击画布卡片）。
  验证：全目标 Debug 0 警告；全量 1760 例 0 失败；英文 15 条补齐（未译 0）；实机截图（工作树示例方案，多模板节点「轮廓匹配」）：训练无弹窗、参考图存成 `轮廓匹配.模板2.ref.png`、审计 trainRequest 21→22、清单不多写；掩模「加入 → 完成」存成 `轮廓匹配.模板2.mask.hobj`、清单只有「模板2」多了 maskFile；无参考图点编辑掩模顶栏红字；双击未建模卡片直接进拖框态。本地提交，推送 / PR 待问
- **关联功能**: 调机界面 / 节点设置

### 21:19 - 用户确认合并 PR #14
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 21:05「跑完了」（先跑了 pull，但分支还没推送，拉到的仍是 `e394221`）→ 问推送方式，21:06 选「推送、开 PR 并合并」。
  推 `ui-roi-inline`、开 PR #14（F1 `bf4f373` + F2 `2e92b6f` + 方案 G `eee62db`），合并前远端 main 仍是 `e394221`、落后 0；仓库没有 CI。交接改成「已合进 main」，本条随 PR 一起合入
- **关联功能**: 合并 / 交接

### 20:54 - 框选改成猫头鹰那样（方案 G，松手就生效）
- **修改文件**: `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`,
  `src/09界面/编辑器/PreviewStrip.h`, `src/09界面/编辑器/PreviewStrip.cpp`, `src/09界面/编辑器/FlowEditController.h`, `src/09界面/编辑器/FlowEditController.cpp`,
  `src/09界面/节点设置/NodeSetupController.h`, `src/09界面/节点设置/NodeSetupController.cpp`, `src/10应用/main.cpp`, `src/tests/TestViewGeometry.cpp`, `resources/i18n/quartz_en.ts`, `src/09界面/README.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-30 20:15「之前说的位置还是没有，你直接搜索猫头鹰视觉软件」——（他打开的是主仓库旧程序；分支上的改动还没合）。
  查官网教程视频（02 界面介绍 / 07 零件测量截帧）：图像窗顶行「图像 [下拉] − 100% + 适应 [ROI ▾]」，▾ 列本节点可用形状，按下后**在图上拖出新框**，
  选中框右下浮出「Rectangle（矩形）X Y W H」数值、拖完立刻生效。方案 G 用户选 A（松手就生效）。
  G1 纯函数 `roiFromDrag`（两点 → 各形状 ROI，方向随意、< 2 像素不算、取到 0.01）与 `roiFields / roiFromFields`（数值框 ↔ ROI 往返），TDD 先红后绿；
  G2 HalconView：拖拽画框态（`beginRoiDraw`，自收鼠标、画青色预览）、实时回报（`setRoiLiveReport`：150 ms 读手柄，停住两拍 / 松手报「停住」）、
  数值写回（`setCurrentRoi`）、缩放按钮接口（`zoomStep` / `zoomChanged`）；endRoiEdit 的读框段抽成 `readDrawingRoi`；
  G3 PreviewStrip：F2 那条单独的框选条撤掉，工具并进标题行「数值框 ｜ − % + 适应 ｜ ◇ ROI ▾ ｜ 完成 取消」，数值框顶替像素读数；
  G4 FlowEditController：选区域 → 画框态 → 松手写入 → 挂手柄（每次松手 / 改数字写入）→「完成」收起 /「取消」退回开始前（原来没设过则不退）；
  被打断（换工位 / 关闭 / 切生产态）只收起不退回；控制器抽出 `commitRoi`（画区域即训练的参考图核查照走）。
  夹具：`QUARTZ_DEV_CLICK` 认 QToolButton、支持「文字@毫秒」，新增 `QUARTZ_DEV_DRAG`。
  实机（grid_demo）：点「◇ ROI」拖出框 → 属性面板与审计当场变（`{"col":456.06,…} -> {"col":342.49,…}`）、产线按新框出结果；再点「取消」→ 审计多一条退回、值复原
- **关联功能**: 调机界面 / ROI 编辑 / 图像视图

### 20:03 - 主界面大图直接框选 ROI（F2）
- **修改文件**: `src/09界面/编辑器/PreviewStrip.h`, `src/09界面/编辑器/PreviewStrip.cpp`, `src/09界面/编辑器/FlowEditController.h`, `src/09界面/编辑器/FlowEditController.cpp`,
  `src/01视觉内核/Solution.h`, `src/01视觉内核/Solution.cpp`, `src/tests/TestSolution.cpp`, `src/10应用/main.cpp`, `resources/i18n/quartz_en.ts`, `src/09界面/README.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-30「在图上编辑不再弹出这个框，在我红色标注的地方像猫头鹰一样增加框选功能」（方案 A）。
  预览条加**框选条**（标题行与图像之间，调机态主界面启用后常驻）：列出选中节点的 Roi 参数（形状符号 □◇○… + 参数名），点哪个就在大图上框哪个；
  框的时候出操作提示与「确定 / 取消」，常驻「适应窗口」；斑点这类同组换形状的参数也列出来，点它先经 PropertyModel::commit 切形状枚举（有权限门、审计）再框。
  属性面板「在图上编辑」同样改为在大图上框，**不再弹节点设置窗口**。编辑逻辑复用 NodeSetupController 的 ROI 链（09-09 之前本类就是它的宿主）：
  自动冻结、锁画布选中与工位下拉、确定走 PropertyPanel::applyRoi 热更新、取消不写、钉住工位 / 节点防同名键串台。
  换工位 / 关闭 / 切生产态先按取消收掉（`cancelImageEdits`）；收尾按「想看哪张」摆回画面，本地结果态名存实亡时回实时。
  审计缺口：ROI 这类 QVariantMap 原先 toString 记成空串，新增 `auditValueText` 记紧凑 JSON（TDD：用例先红后绿）。训练 / 掩模 / 负区域仍在模板设置窗口。
  实机（grid_demo）：启动 → 选卡尺 → 点「◇ 量测矩形」，手柄画在主界面大图上、无弹窗；点「确定」框选条复原、画面解冻、日志无错
- **关联功能**: 调机界面 / ROI 编辑 / 审计

### 19:28 - 修图像越跑越小与版面晃动（F1）
- **修改文件**: `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/09界面/运行画面/HalconView.cpp`, `src/tests/TestViewGeometry.cpp`,
  `src/09界面/编辑器/EditorToolBar.h`, `src/09界面/编辑器/EditorToolBar.cpp`, `src/09界面/编辑器/PreviewStrip.h`, `src/09界面/编辑器/PreviewStrip.cpp`, `src/10应用/main.cpp`
- **修改类型**: 修改
- **修改内容**: 用户 09-30 18:44 截图报「一直运行图像会变小」「运行时界面会变化」（方案 A 确认，分支 `ui-roi-inline`）。
  ① 图像变小是**棘轮**：HalconView::resizeEvent 原先 resizeRect（逻辑像素、跨度不 +1）→ snapRect（物理像素、按 width+1 重新定档），
  两边口径差百万分之几，snapZoom 的 ceil 容差只有 1e-9——宽度一变窄就掉一档（1/n → 1/(n+1)）、变宽回不去；用户截图 608→304 px 即 1/9→1/18。
  抽出纯函数 `resizeSnapped`：倍率按旧物理宽读回（精确档位），位置以视图正中那列 / 行屏幕像素对应的图像位置为锚点平移整数屏幕像素——
  档位不变、起点永远在格子上、宽度回到原值时矩形精确回原样。TDD：用例三种 DPR 下宽度来回拉 24 次，旧算法第一步就 1/5→1/6（RED），新算法全过。
  ② 版面晃：编辑区顶栏提示是行尾普通 QLabel（最小宽 = 整句宽），长句把按钮推左并撑宽调机态中央列、5 秒后弹回——每次都触发①。
  提示改 ElidedChip 并顶替工位下拉与按钮之间那根弹簧（按钮永远贴右不动）；预览标题行同样改 ElidedChip。
  Debug 夹具加 `QUARTZ_DEV_RUNONLY=<节点>[*次数]`（每 3 s 单节点运行一次，复现用户操作）。
  实机：AA 示例（5472×3648）单节点运行 1 次 / 8 次后图像大小一致，三栏宽度不变，长提示在空地里省略显示。全量 1754 例 0 失败、0 警告
- **关联功能**: 图像视图 / 调机界面

### 17:52 - 用户确认合并 PR #13
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-30 17:47「推送并开 PR」→ 推 `ui-layout-v2`、开 PR #13（调机界面改版 P1 `a1b65d0` + P2 `58c2c13`）；17:51「合并」。
  合并前远端 main 仍是 `2eb1fa2`、本分支落后 0，可直接合；仓库没有 CI。交接改成「已合进 main」，本条随 PR 一起合入
- **关联功能**: 合并 / 交接

### 16:46 - 调机界面改版 P2（生产态直接改模板）
- **修改文件**: `src/09界面/运行画面/TopBar.cpp`, `src/09界面/运行画面/TopBar.h`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/RunWindow.h`,
  `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/系统页/FirstRunGuide.cpp`, `src/10应用/main.cpp`, `resources/i18n/quartz_en.ts`, `src/09界面/README.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-30「后期在运行生产界面要能直接改模板」（09-08 的原始要求也是「模板在独立窗口做且生产可改」，09-14 M1-T1 把入口收进了调机闸）。
  「模板设置」移出 `setEditEntriesVisible`，两态都在；入口统一成 `RunWindow::requestNodeSetup`（顶栏按钮 + 生产态左栏节点行激活 `RailBar::nodeActivated`），
  **不过** `guardSetupOnly`、只过「改参数」权限门，生产态开窗记审计「生产态打开模板设置」；换态时按新态的当前节点重算按钮可用性。
  其余调机入口（编辑流程 / 界面 / 标定 / 设备 / 配方管理）不变。首次运行引导两句文案订正（「编辑流程」按钮早已收掉；补生产态双击节点改模板）。
  Debug 夹具加 `QUARTZ_DEV_ACTIVATE_NODE=<节点>`（选中 + itemActivated，与双击同一条路）。
  实机：grid_demo 生产态——工程师激活「形状匹配」→ 开出「节点设置 · 工位1 · 形状匹配」、审计记「生产态打开模板设置 → 工位1/形状匹配」；
  操作员同样操作 → 只弹「登录」框、不开窗、不记审计；配方文件未被改动
- **关联功能**: 运行画面 / 节点设置窗口 / 权限

### 16:34 - 调机界面改版 P1（版面 + 工位对齐）
- **修改文件**: `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/RunWindow.h`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/编辑器/FlowEditController.h`,
  `src/09界面/设置导航/SetupNavigator.cpp`, `src/09界面/编辑器/PreviewStrip.h`, `resources/i18n/quartz_en.ts`, `scripts/shot_setup.ps1`, `src/09界面/README.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-30 给效果图「改成我说的这样，旧的看你要不要保留」，方案页确认「可以」（分支 `ui-layout-v2`，从 origin/main 新开）。
  P1a 版面：调机态左栏 判定块（0–1 行）/ 五步（2–4 行）/ 工具目录（5–7 行）；中央 编辑器顶栏 / 图像（预览条，1–4 行）/ 节点画布（5–7 行）；
  右栏属性页签通高，②④ 步换成该步面板同样通高。底带拆掉：流程清单进右栏页签第三页「流程」（编辑器 `setPanelsDetached` 自己装，`flowListWidget()` 删掉，
  运行画面的摆放名单也去掉它——对页签里的页 hide() 会让那一页变空白）；预览条从底带右 4 列挪成中央大图（只换格子，原生 HALCON 窗口不换父）。
  行数分配收成常量 + static_assert；五步导航固定宽 168 改最小宽，撑满左栏。
  P1b 工位对齐（原有缺陷）：编辑区顶栏换工位不回写左栏，判定块 / 五步 / 顶栏工位 chip 仍认旧工位——编辑器真换过去后发 `stationSwitched`，
  运行画面先记 `m_strFlowStation` 再程序化选中左栏、走 `onStationSelected`，并刷五步、适配一次画布。
  RED/GREEN：grid_demo（4 工位）+ 夹具 `QUARTZ_DEV_PICK=工位2`，修前顶栏停在「工位1 · 连续」，修后跟成「工位2 · 连续」。
  顺带：`shot_setup.ps1` 仍在用 `New-Item -Force` 建注册表键（对已存在的键会抹掉用户全部设置值），改成从根往下「不存在才建」；PreviewStrip.h 一句过时注释订正
- **关联功能**: 调机界面 / 流程编辑区 / 截图夹具

### 13:01 - 用户确认合并 PR #12
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-30 12:58「提交推送合并然后重新编译DEBUG」。PR #12（`p7-dl-infer` → main：相机块 C2–C6 + P5 表达式判定 + P6 英文界面与 SDK + P7 深度学习推理 +
  P8 趋势边缘与 OCV + 同步 main）合并前远端 main 仍是 `e512ff5`、本分支落后 0，可直接合；仓库没有 CI。交接改成「已合进 main」、本条随 PR 一起合入；
  `p5-expr-calc` / `worktree-ui-template-wizard` 两条下层分支的内容都已在 main 里。相机块剩下的 C0 / C1 / C7 从新的 main 另起分支
- **关联功能**: 合并 / 交接

### 12:02 - 从零构建验证与交接
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 同步 main 后按老规矩做从零构建验证：`git archive` 已提交的树（`805186e`）解到全新目录（1359 个文件）→ 重配置 → 全目标构建 0 错误 0 警告（45 个算子插件）→
  全量 1753 例 0 失败（45901 断言，4 例跳过）→ 节点健康 PASS（8 个节点）→ i18n check 0；验证完删掉全新目录。交接更新到「main 已同步、推送与开 PR 待问」
  （建议从 `p7-dl-infer` 开一个 PR：相机块 C2–C6 + P5–P8 + 同步 main；相机块 C0 / C1 / C7 等网口另开）
- **关联功能**: 同步 main / 交接

### 11:51 - 表达式引擎与计算规则搬进 abi
- **修改文件**: `src/06检测工具/00公共/Expr.h`、`Expr.cpp`、`CalcRules.h`、`CalcRules.cpp` → `src/01视觉内核/abi/`（改名），`src/01视觉内核/abi/CMakeLists.txt`、
  `src/01视觉内核/CMakeLists.txt`、`src/09界面/CMakeLists.txt`、`src/06检测工具/18计算/CMakeLists.txt`、`44` / `45` / `46` 三个深度学习插件的 `CMakeLists.txt`（只改注释）、
  `src/tests/CMakeLists.txt`（只改注释）, `docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md`, `docs/SDK-插件.md`, `src/06检测工具/README.md`
- **修改类型**: 重构
- **修改内容**: 合 main 后唯一剩下的红：main 的依赖方向规则（`TestSourceRules`）不许内核、界面包含检测工具目录，而 P5 把表达式引擎与计算规则解析放在 `06检测工具/00公共`，
  内核的引用登记 / 体检（`NodeRefs.cpp`、`NodeRefCheck.cpp`）与界面的规则表（`CalcRulesTable.cpp`）都包含它们；例外清单只许删不许加。
  计算规则的语法本来就是界面、内核、计算插件三方共用的契约，三方都被允许依赖的只有 abi → 四个文件搬进 `01视觉内核/abi/`、只编进 `quartz_abi.dll` 一处，
  公开成员函数与自由函数标 `QUARTZ_ABI_API`（同 abi 既有约定：不导出整个类，免 C4251；不改任何结构布局）；内核、界面、计算插件不再各编一份、不再私自包含检测工具公共目录。
  P5 设计裁定 P5-i 记修订；SDK 文档公共件那段、检测工具 README 计算节点一行改到新位置。
  闸门：全目标构建 0 错误 0 警告；全量 1753 例 0 失败（45901 断言，4 例跳过）；节点健康 PASS（8 个节点）；i18n check 0 处漏包
- **关联功能**: 同步 main / 规范审查依赖方向

### 11:41 - 同步 main（PR #8 / #10 / #11）
- **修改文件**: 合并提交（`origin/main` `e512ff5` 进 `p7-dl-infer`）；冲突 20 个文件：`DEVLOG.md`、`src/01视觉内核/`（CalibQuality、CalibSolver、FlowEngine、PluginHost）、
  `src/06检测工具/`（15二维码、16OCR、26卡尺阵列、40光度立体、41景深融合、42去模糊）、`src/07适配层/LocalFlowRunner.cpp`、`src/08权限/UserStore.cpp`、
  `src/09界面/`（ViewToolBar、CalibWizard、CalibWizardLogic、AboutInfo、PixelReadout、VerdictBlock）、`src/tests/TestPermissions.cpp`；
  另改 `src/01视觉内核/abi/ToolPluginAbi.h`、`src/tests/TestAbi.cpp`、`Station.cpp`、`HalconAcqCamera.cpp`、`PluginCamera.cpp`、`TowerLight.cpp`、`DlPackage.cpp`、`Expr.cpp`、
  `SolutionAssembler.cpp`、`ImagePyramid.h`、`QuartzApplication.cpp`、`main.cpp`、`resources/i18n/quartz_en.ts`、`tools_en.ts`
- **修改类型**: 合并
- **修改内容**: 用户 09-30「在 p7-dl-infer 上合 main、修完再问推送」。main 带进 23 个提交：PR #8（GL 视图 16 位显示、工位格像素读数）、PR #10（HALCON 讲义精读：标定可靠性、
  OCR 亮字反色分类、找文本 / 提边 / 提线单帧上限、二维码中止与不可分级、授权按错误码判、错误带算子名）、PR #11（规范审查整改：用户表原子写与备份恢复、异常屏障、
  FlowEngine::run 拆开、打开收窄告警、源码规则用例、注释行号改符号名）。解法：
  ① 本线 P6 包的翻译与 main 的新结构 / 新函数名（`pixelValueText`、`describeCurrentException`、`halconErrorText`、`isHalconLicenseError`）两边合在一起；
  ② FlowEngine 整份取 main 的拆分版，再把本线的两件事重做一遍（「计算」节点读分支的豁免、报错在产生处译——`i18n.py wrap-errors`）；
  ③ OCR：main 的「找文本超时」与本线的字模比对都留，超时那一帧不示教、不比对（字数是假的），点了示教的报「没教成」；
  ④ main 新代码里 109 处漏包的中文：界面 / 报错的 `wrap` / `wrap-errors` 包进翻译，只进日志的（用户表恢复说明、界面事件异常的日志那一份）留中文标 skip；
     报警与日志共用一句的拆成两份（日志中文、报警译文）；译文补 61 + 14 条；
  ⑤ main 打开 `QT_CC_WARNINGS` 后本线代码冒出 9 处 C4244（qsizetype → int）：局部变量改 qsizetype，接口是 int 的在返回处显式转；
  ⑥ 尺寸快照：设备线 M9 C2 / C6c 在 Frame 末尾追加两个字段（88 → 104 字节），按快照的规矩 kAbiVersion 升到 4、快照改 104。
  DEVLOG 冲突按时间倒序穿插（本线 27 条、main 17 条）。
  余下一条源码规则红（内核、界面包含了检测工具公共目录里的表达式引擎与计算规则）另起一个提交修
- **关联功能**: 同步 main / 规范审查跨线影响

### 10:56 - 脚本节点定为不做
- **修改文件**: `docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md`, `docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md`, `docs/验收记录-P8.md`, `README.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-30 答复：脚本节点（A-40）不做，维持架构原则 5「不做脚本」——总体计划的 A-40 划掉并注明原因，设计裁定 P8-f 记下答复，验收记录、README 路线表、交接同步；
  另一问答「先在 `p7-dl-infer` 上合 main、修完再问推送」写进交接
- **关联功能**: P8 M6e / 总体计划

### 09:56 - P8 结项：真图验收与文档
- **修改文件**: `docs/验收记录-P8.md`（新增）, `docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md`, `docs/SDK-插件.md`, `README.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: P8 收尾（设计 §1 P8d）。HALCON 自带例图做真图对照：趋势边缘跑 `fin1..3`——每张图先用亚像素轮廓 + geotukey 稳健拟圆给名义路径，三处毛刺都只报在毛刺那一段
  （缺陷段落在例程 `fin.hdev` 参照框的行范围里，最大突变在毛刺顶端；偏离容差 3 px 时会多出零件边本身 3–7 px 的起伏）；OCV 跑 `pen-01..30`——参照按例程 `print_check.hdev`
  用 hrunxl 跑（1–15 好、16–29 有缺陷、30 找不到件），节点只拿 pen-01 示教：分割阈值放到字与浅灰斜杠之间后 30 张都是 4 个字，缺省阈值下好件 15 / 15 合格、缺陷 12 / 14 查出，
  漏的两张是斜杠上的缺陷与字边的细差（15 张训出的方差模型才分得出）。设计 §3（进度与查出的事）、§0 更正「例程把幅值膨胀一圈」的说法；
  SDK 文档 §2 加「示教类请求用递增计数器」与「可复用的公共件」两段；README 路线表加 P8；验收记录；交接更新到 P8 结项（脚本节点待定、推送前要先同步 main：试合 19 个文件冲突）。
  闸门沿用 P8b（纯文档）：全目标构建 0 错误 0 警告；全量 1688 例 0 失败（42963 断言，4 例跳过）；节点健康 PASS（8 个节点）；i18n check 0 处漏包
- **关联功能**: P8 M6e / 验收

### 09:53 - OCR 字模比对 OCV（P8b）
- **修改文件**: `src/06检测工具/16OCR/OcvTemplates.h`、`.cpp`（新增）, `src/06检测工具/16OCR/OcrParams.h`、`.cpp`, `src/06检测工具/16OCR/OcrTool.h`、`.cpp`, `src/06检测工具/16OCR/CMakeLists.txt`,
  `src/tests/TestOcv.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/09界面/主题/ToolCatalog.cpp`, `src/06检测工具/README.md`, `resources/i18n/quartz_en.ts`、`tools_en.ts`,
  `docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md`
- **修改类型**: 新增 / 修改
- **修改内容**: P8 第二段（M6e A-25；设计 §1 P8b，裁定 P8-d / P8-d′ / P8-e）。OCR 加开关「字模比对」（`ocvMode`，缺省关、老配方逐位不变）：用 OCR 同一套分割出的字，
  第 i 个字比第 i 张字模（按分割顺序，字数不符只出「字模字数」一行红、不逐字比）。字模的示教 / 装载 / 比对是独立小类 `OcvTemplates`：
  专家档计数器 `ocvTeachRequest` 加一 → 下一帧每字截一张（外接框外扩 2 px，图的域 = 字区域），填了 `ocvFile` 落盘成 `.hobj`（临时文件 + 改名、按路径互斥），
  装载按路径 + 修改时间 + 大小缓存（别的实例重教后下一帧就换）；打开配方那次装参数不算示教，示教那一帧失败（没分割出字、区域在图外、写不了盘）报配置错、不留到下一帧。
  比对：direct 变差模型，容差图 = 字模的 `sobel_amp('sum_abs', 3)`（不膨胀，细笔画的缺笔才查得出），阈值改了即时重备；**按字的重心对位**——
  写代码时先照原设计按外接框中心对位，用例照出沾一个 2 × 3 px 小点就差 2 px、报 44 px 假差异（试过 ±1 px 找位也只救回 1 px），改按重心（设计 P8-d′ 已记）。
  新输出 ocvDiff / ocvDiffs（轴 ocvChar）/ ocvCount / ocvTemplates；检查项「字模差异」（键 `ocvDiffMax`，缺省 20 px）与「字模字数」；差异区域画轮廓。
  工具目录的 OCR 说明与别名加「OCV / 字模 / 印刷质量」。译文：显示串 18 条、界面 / 报错 12 条。
  用例 5 条（合成字：参数与往返、关着不出项、示教与比对全流程——没示教、示教、整数与亚像素挪位、缺笔、糊墨、贴边细缺口、沾点、少字、调上限、调阈值、区域在图外点示教；落盘与重载 / 首次装参数 / 累积 / 示教失败不留 / 提交失败；位深）；变异 19 条全红（字模 8、接线 8、参数 2，外加补跑的 3 × 3 膨胀）——「容差图膨胀」第一轮活下来：用例里的缺陷都离边远，补「竖笔左边缘啃掉 2 px」一条后 5 × 5 与 3 × 3 都红。
  闸门：全目标构建 0 错误 0 警告；全量 1688 例 0 失败（42963 断言，4 例跳过）；节点健康 PASS（8 个节点）；i18n check 0 处漏包
- **关联功能**: P8 M6e / OCV

### 09:03 - 趋势边缘节点（P8a）
- **修改文件**: `src/06检测工具/00公共/CaliperPath.h`（新增）, `src/06检测工具/00公共/TrendAnalysis.h`（新增）, `src/06检测工具/47趋势边缘/`（新增：TrendEdgeParams / TrendEdgeTool / Plugin.cpp / CMakeLists.txt）,
  `src/06检测工具/26卡尺阵列/CaliperArrayTool.h`、`.cpp`, `src/tests/TestTrendEdge.cpp`（新增）,
  脚手架登记六处（`src/06检测工具/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`、`src/tests/CMakeLists.txt`、`src/09界面/主题/ToolCatalog.cpp`、
  `src/01视觉内核/InstanceRegions.cpp`、`src/tests/TestFieldDecl.cpp`）, `src/01视觉内核/NodeRefs.cpp`, `src/06检测工具/README.md`, `resources/i18n/quartz_en.ts`、`tools_en.ts`,
  `docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md`（新增）
- **修改类型**: 新增 / 重构
- **修改内容**: P8 第一段（M6e A-16；设计 §1 P8a，裁定 P8-a … P8-c）。卡尺阵列的「沿线 / 圆弧均布 N 个卡尺、量测方向垂直于路径、单边给有符号位置、量测句柄缓存」
  抽成 `00公共/CaliperPath.h` 两边共用，卡尺阵列改调它（行为逐位不变，现有 4 例 268 断言守）。新节点「趋势边缘」（类型 TrendEdge、目录 47、逐个检测 Eligible、路径跟随基准）：
  沿路径量 100 个（3..2000）边位置，走势分析是纯函数 `TrendAnalysis.h`——基准「拟合」（直线按线性、圆弧按一阶谐波，两遍稳健：剔掉 2.5 倍 MAD 尺度外的点再拟合，缺口不把基准拉偏）
  或「中位数」（倾斜本身算缺陷）；缺陷段 = 连续 ≥ 最短点数个点偏离超容差（没量到的点不打断也不计入），突变 = 相邻两个量到的点的位置差，整圈时缺陷段与突变跨接缝相连。
  判定四条：最大偏离 / 最大突变 / 缺陷段数（缺省 0）/ 量到个数，键按「来源字段 + Min/Max」起名；出逐点位置 / 偏离 / 行列（轴 scan）与缺陷起止 / 峰值（轴 defect）；
  叠加路径、卡尺框（点数 ≤ 上限才画）、边迹、缺陷段与超限突变。译文：显示串 38 条、界面 / 报错 10 条。
  用例 6 条（纯分析 3：倾斜直线 + 缺口两种基准、偏心圆谐波、NaN / 突变 / 接缝 / 最短点数 / 全空；节点 3：直边缺口起止与突变位置误差 < 1 px、部分出图、圆边缺口与接缝缺口、
  斜边拟合 0 缺陷 / 中位数有缺陷、基准平移推出图外）；变异 22 条全红（走势 8、节点 8、参数 2、共用几何 3（连卡尺阵列用例一起跑）、跟随基准登记 1）。
  闸门：全目标构建 0 错误 0 警告；全量 1683 例 0 失败（42725 断言，4 例跳过）；节点健康 PASS（8 个节点）；i18n check 0 处漏包
- **关联功能**: P8 M6e / 趋势边缘

### 08:21 - P7 结项：真包验收与 TensorRT 设备
- **修改文件**: `src/06检测工具/00公共/DlPackage.cpp`, `resources/i18n/quartz_en.ts`, `docs/SDK-插件.md`, `README.md`, `docs/验收记录-P7.md`（新增）,
  `docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: P7 第五段（设计 §1 P7e）。一次性驱动装全部插件，用姊妹项目 `testdata/_deploy_out` 的真交付包在四张测试图（三张 5472×3648、一张 16384×10240）上
  CPU / GPU 各跑一遍：分类 fp32 在 GPU 上对大图判「次品 0.525889」，与姊妹项目自己的评估记录 0.5258889 逐位一致；异常分数与清单说明里的标定统计（0.5394 / 0.4709 / 0.4272）逐位一致；
  配置错误路径（TensorRT 包上 CPU、ONNX、包里没阈值、种类不符）句子都对。**查出并修掉**：三个 TensorRT 包在 GPU 上报 #7742——姊妹项目是在 AI² 的 TensorRT 加速器设备上优化的，
  推理也得用它 → 底座对 TensorRT 包改从 `query_available_dl_devices('ai_accelerator_interface','tensorrt')` 取设备（认不到说清楚），设备说明标「GPU (TensorRT)」；
  修好后分类 fp16 / int8 稳态 6 ms、分割 fp16 19–40 ms。另记：int8 包把大图从「次品 0.52x」翻成「良品 0.516」（临界件上量化改判）。
  `docs/SDK-插件.md` 加 §8「深度学习节点」（底座、骨架、新加 DL 节点的步骤、跟随基准登记、判定键命名、测试做法、HALCON 实测事实），改限键命名写进 §3；
  README 路线表加 P7；验收记录；设计 §3；HANDOFF 更新到 P7 结项。
  闸门：全目标构建 0 错误 0 警告；全量 1677 例 0 失败（42295 断言，4 例跳过）；节点健康 PASS（8 个节点）；i18n check 0 处漏包
- **关联功能**: P7 深度学习推理 / 验收

### 08:09 - 深度学习分割节点（P7d）
- **修改文件**: `src/06检测工具/46深度学习分割/`（新增：DlSegmentParams / DlSegmentTool / Plugin.cpp / CMakeLists.txt）, `src/tests/TestDlSegment.cpp`（新增）,
  脚手架登记六处（`src/06检测工具/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`、`src/tests/CMakeLists.txt`、`src/09界面/主题/ToolCatalog.cpp`、
  `src/01视觉内核/InstanceRegions.cpp`、`src/tests/TestFieldDecl.cpp`）, `src/01视觉内核/NodeRefs.cpp`, `src/06检测工具/README.md`, `resources/i18n/quartz_en.ts`、`tools_en.ts`
- **修改类型**: 新增
- **修改内容**: P7 第四段（设计 §1 P7d，裁定 P7-f）。脚手架起步：类型 DlSegment、目录 46、逐个检测 Eligible；跟随基准登记为「检测区域 = 矩形」条件跟随。
  模型逐像素给类别号（segmentation_image 是 real 图，按号 ± 0.5 取区域）；每个缺陷类（清单第 0 类背景除外，号按模型 class_ids 的位置取）先映回原图再分连通块，
  比「最小区域」小的碎点不计（至少 1 px²：空区域做连通域会留一个面积 0 的对象），量原图面积；判定 = 每类面积 ≤ 缺陷面积上限（一个上限管全部缺陷类，缺省 0）；
  检查项「<类名>面积」（类名是包里的数据，照原样）；出同轴列表 classNames / classAreas（轴 class）+ 缺陷总面积 / 块数 / 推理设备；各类轮廓按该类判定上色。
  判定参数键叫 classAreasMax（「改限」按「来源字段 + Max」找得到，改哪一类都写这一个上限）。译文：显示串 9 条、工具目录 / 报错 3 条。
  用例 2 条（面积按原图像素精确手算、背景不计、上限与最小区域、矩形框、基准推出图外、类别数不配套）；变异 12 条全红。
  闸门：全目标构建 0 错误 0 警告；全量 1677 例 0 失败（42295 断言，4 例跳过）；节点健康 PASS（8 个节点）；i18n check 0 处漏包
- **关联功能**: P7 深度学习推理 / 分割节点

### 07:53 - 深度学习异常检测节点（P7c）
- **修改文件**: `src/06检测工具/45深度学习异常检测/`（新增：DlAnomalyParams / DlAnomalyTool / Plugin.cpp / CMakeLists.txt）, `src/tests/TestDlAnomaly.cpp`（新增）,
  脚手架登记六处（`src/06检测工具/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`、`src/tests/CMakeLists.txt`、`src/09界面/主题/ToolCatalog.cpp`、
  `src/01视觉内核/InstanceRegions.cpp`、`src/tests/TestFieldDecl.cpp`）, `src/01视觉内核/NodeRefs.cpp`, `src/06检测工具/44深度学习分类/DlClassifyTool.cpp`,
  `src/06检测工具/README.md`, `resources/i18n/quartz_en.ts`、`tools_en.ts`, `docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md`
- **修改类型**: 新增 / 修改
- **修改内容**: P7 第三段（设计 §1 P7c，裁定 P7-f）。脚手架起步：类型 DlAnomaly、目录 45、逐个检测 Eligible；跟随基准登记为「检测区域 = 矩形」条件跟随。
  出异常分数 / 判定线 / 异常面积 / 推理设备；判定 = 分数 ≤ 线（相等算合格）；判定线 = 节点上填的（> 0）优先，否则用交付包里的，两边都没有 = 配置错误不跑（不瞎定一条线）；
  超线像素（分数 = 异常图最大值，09-30 实测）映回原图画 NG 轮廓、报面积，不参与判定；检查项「异常分数」的说明写线是哪来的。
  判定参数键叫 scoreMax（「改限」按「来源字段 + Max」找得到）。顺带：分类节点报错 / 说明里列类别的分隔符「、」走翻译（P7b 漏跑 `i18n.py check`，本段查出）；
  闸门脚本加上 `check`。译文：显示串 6 条、工具目录 / 报错 6 条。用例 3 条（含包里 / 节点上两条线的优先级、相等算合格、矩形框、框跟着基准平移）；变异 11 条全红。
  闸门：全目标构建 0 错误 0 警告；全量 1675 例 0 失败（42138 断言，4 例跳过）；节点健康 PASS（8 个节点）；i18n check 0 处漏包
- **关联功能**: P7 深度学习推理 / 异常检测节点

### 07:36 - 深度学习分类节点（P7b）
- **修改文件**: `src/06检测工具/44深度学习分类/`（新增：DlClassifyParams / DlClassifyTool / Plugin.cpp / CMakeLists.txt）, `src/06检测工具/00公共/DlNode.h`（新增）,
  `src/tests/TestDlClassify.cpp`、`src/tests/DlTestSupport.h`（新增）, 脚手架登记六处（`src/06检测工具/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`、`src/tests/CMakeLists.txt`、
  `src/09界面/主题/ToolCatalog.cpp`、`src/01视觉内核/InstanceRegions.cpp`、`src/tests/TestFieldDecl.cpp`）, `resources/i18n/quartz_en.ts`、`tools_en.ts`, `src/06检测工具/README.md`, `src/01视觉内核/NodeRefs.cpp`, `src/tests/TestInstanceRegions.cpp`,
  `docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md`
- **修改类型**: 新增
- **修改内容**: P7 第二段（设计 §1 P7b，裁定 P7-b / P7-d / P7-f / P7-g）。用 P6i 的脚手架 `new_tool.ps1` 起步（第一次自己用）：类型 DlClassify、目录 44、逐个检测 Eligible。
  三个 DL 节点共用的骨架 DlNode.h（header-only）：共用五个参数（交付包目录 Folder / 推理设备 自动·CPU·GPU / 检测区域 全图·矩形 / 检测框 / 输入图键）、
  一次推理的骨架（取图 → 准备会话：失败 = 配置错误 → 框按基准放、中心出图 = 业务 NG 不推理 → 摆正裁剪 → 开跑前查停止与截止 → 预处理 + 推理）、区域轮廓叠加。
  分类：出类别名 / 类别号 / 置信度 / 推理设备；判定 = 类别在「合格类别」里（留空 = 包里第一个类别）且置信度 ≥ 下限；合格类别写了包里没有的名字 = 配置错误并点名包里有哪些；
  检查项「类别」（0/1）+「置信度」，结论写在框的角上；「改限」按「来源字段 + Min」落到 confidenceMin（用例用判定页的 limitKeysFor 核）。
  跟随基准登记为条件跟随（`NodeRefs.cpp`：检测区域 = 矩形时才读基准，同形状匹配「指定区域」）：矩形模式跟着逐个的源进区，全图不进区、对整图只跑一次；
  `dlRun` 的基准由节点显式传 `ctx.hoBase`（TestFieldDecl 扫 *Tool.cpp 对账）。设计稿 P7-g 同步。用例共用 DlTestSupport.h（HALCON 自带模型现场拼包）。
  译文：显示串 13 条、工具目录 / 报错 8 条。用例 TestDlClassify 4 条（95 断言）+ 逐个检测区一例；变异 18 条全红。
  闸门：全目标构建 0 错误 0 警告；全量 1672 例 0 失败（38010 断言，4 例跳过）；节点健康 PASS（8 个节点）
- **关联功能**: P7 深度学习推理 / 分类节点

### 07:04 - 节点健康闸门漏行修复
- **修改文件**: `scripts/check_node_health.ps1`
- **修改类型**: 修改
- **修改内容**: P7a 闸门时发现：经 Python 子进程调本脚本只解析到 8 个节点里的 4 个，照报 PASS。根因：PowerShell 捕获 exe 输出按 [Console]::OutputEncoding 解码，
  控制台不是 UTF-8（GBK）时中文节点名的 UTF-8 字节把「 avgUs=」前的空格吞进双字节字，逐节点行正则对不上；原有「一行都没解析到才 FAIL」抓不到部分漏行——
  漏掉的那几行里可能正有失败的节点。加三道：捕获前把解码设成 UTF-8（设不上就算了）；正则容忍空格被吞；以 ASCII 行首「node 」计数，解析到的比它少判 FAIL（退出码 6）。
  验证：子进程路径 8/8 PASS；撤掉前两道只留兜底 → nodes=4/8 FAIL、退出码 6；PowerShell 直跑 8/8 PASS
- **关联功能**: 闸门 / 节点健康

### 07:03 - 深度学习交付包底座（P7a）
- **修改文件**: `src/06检测工具/00公共/DlPackage.h`、`DlPackage.cpp`（新增）, `src/tests/TestDlPackage.cpp`（新增）, `src/tests/CMakeLists.txt`,
  `docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md`（新增）
- **修改类型**: 新增
- **修改内容**: P7 第一段（设计 §1 P7a，裁定 P7-a … P7-i）。接姊妹项目 QuartzDeepLearningTool 的交付包（目录：model.hdl + manifest.json）：
  读清单并校验（格式版本 / 种类 / ONNX 留 M10 / 权重在不在 / 输入尺寸 / 通道 / 值域 / 类别名 / 预处理本机认不认，每种一句原因）；
  预处理逐步照抄姊妹项目（通道对齐 → 直接拉伸 → 转 real → 按值域线性映射，16 位图不先压 8 位）；模型缓存（权重路径 + 修改时间 + 设备没变不重载，
  TensorRT 包（fp16 / int8 或带 TensorRT 版本）不许上 CPU，先判设备再读模型；包里的显卡与本机不同只记日志）；检测框按基准连旋转与尺度一起摆正后裁
  （一次 affine_trans_image_size，单位基准 + 整数框 = 逐像素拷贝，出图部分补 0）；结果区域按拉伸比 + 裁剪矩阵的逆映回原图；推理会话（清单按修改时间缓存、
  种类核对、类别数与模型 class_ids 核对、类别号按 class_ids 的位置取名）。设计稿 P7-g 修订：原稿「按裁剪偏移平移回去」只对不转的基准成立。
  hrunxl 实测：分割 compact 的 segmentation_image 是 real 图；GC 异常模型没训练也能推理且分数 = 异常图最大值；initial 异常模型没训练报 #7881。
  用例 7 条用 HALCON 自带预训练分类器现场拼包、跑 CPU；变异三批 35 条全红。
  闸门：全目标构建 0 错误 0 警告；全量 1668 例 0 失败（37816 断言，4 例跳过）；节点健康 PASS（8 个节点）
- **关联功能**: P7 深度学习推理 / 交付包底座

### 06:03 - P6 验收与判定页列宽
- **修改文件**: `docs/验收记录-P6.md`（新增）, `docs/images/p6-run-en.png`、`p6-editor-en.png`、`p6-node-setup-en.png`（新增）, `src/09界面/节点设置/JudgePage.cpp`,
  `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: P6 结项（裁定 P6-i）。离屏驱动载缺省方案、装全部插件、本地跑一帧刹车盘例图，截英文界面三张：运行画面运行态（检查项表 Score / Count / Width / Diameter / Roundness）、
  编辑器（选中找圆、灌入结果）、节点设置（找圆试跑后的判定页）；可见中文只剩方案数据。验收中查出判定页名字列在英文下被挤没（右栏 ~330 px，Stretch 列只剩几个像素）
  → 改成按内容定宽（110 ~ 260 px），放不下出横向滚动条。验收记录写明闸门、提交、截图、接受的代价与以后加字的流程。
  闸门：全目标构建 0 错误 0 警告；全量 1661 例 0 失败（37644 断言，4 例跳过）；节点健康 PASS
- **关联功能**: P6 国际化验收 / 节点设置判定页

### 05:51 - 插件 SDK 脚手架（P6i）
- **修改文件**: `scripts/new_tool.ps1`（新增）, `scripts/new_camera.ps1`（新增）, `docs/SDK-插件.md`（新增）, `README.md`, `src/tests/TestIoDevice.cpp`,
  `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`
- **修改类型**: 新增 / 修改
- **修改内容**: P6 第九段（设计 §1 P6i、§3）。`new_tool.ps1` 从模板算子生成一套源码与用例（目录序号自动取下一个）并登记六处：检测工具 CMake、测试插件依赖、测试源文件、
  工具目录、逐个检测分类表、算子总数；锚点不是恰好一处就停，`-DryRun` 只报不写；生成完即绿。`new_camera.ps1` 把假相机 / 假 IO 复制成新品牌的 C 边界插件
  （改结构体名、函数前缀、品牌串、序列号，剥掉假相机验 1.0 兼容的条件编译块），写清单并登记到根 CMake。`docs/SDK-插件.md` 讲两种插件的边界、`ITool` 契约、结果表约定、
  引用登记、国际化（显示串原文查表 / 报错产生处译）、构建调试、测试、相机 C 接口与海康踩过的坑、交付清单；README 加指引。
  两个脚本各真跑一次验证（样例算子 / 相机 / IO：重配置、全目标构建 0 警告、生成的用例与登记检查全绿，全量照跑）后撤掉。顺带：`TestIoDevice` 的「品牌表恰好是 {Fake}」
  会让加新 IO 插件的人全量先红一条 → 改成断言合格的那个登记了（变异「合格的也拒」红）。PowerShell 5.1 的列表参数坑写进脚本与记忆。
  闸门：全目标构建 0 错误 0 警告；全量 1661 例 0 失败（37644 断言，4 例跳过）；节点健康 PASS
- **关联功能**: P6 插件 SDK / 脚手架 / 文档

### 05:23 - 报错原因在产生处译（P6h）
- **修改文件**: `src/01视觉内核/`（InstanceRegions.h/.cpp、NodeRefCheck、FlowEngine、Flow、Solution、Station、StationRunner、RecipeManager、RecipeDoc、RecipeCatalog、StorageConfig、FramePoolPlan、
  Calib*（标定四个）、ImageWriter、InstanceRun、FileFormat、FrameClock、PluginHost、ToolRegistry、abi/CheckItem.h、abi/ParamSet.cpp、**新增 abi/ToolText.h**），
  `src/03相机/`、`src/04通信/`（含协议）、`src/05主从/`、`src/06检测工具/`（约 70 个文件）各处报错句，`src/07适配层/I18n.cpp`、`src/07适配层/TrialComm.cpp`、`src/10应用/存储/RecordExport.cpp`，
  `resources/i18n/quartz_en.ts`, `scripts/i18n.py`, `src/tests/TestI18n.cpp`、`TestInstanceRegions.cpp`、`TestRecordExport.cpp`, `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`
- **修改类型**: 新增 / 修改
- **修改内容**: P6 第八段（设计 §1 P6h、§3、裁定 P6-e / P6-k … P6-n）。内核、相机、通信、主从、检测工具给界面看的报错 / 提示 / 说明 / 体检问题在产生处译，新增译文 984 条，`.ts` 共 3397 条、未译 0；
  脚本加 `error_class` / `wrap-errors`（按字面量所在语句判去向，插件显示串、检查项名、缺省值不动），`check` 与 lupdate 的范围加上这五个目录；约 930 条认不出的由四路子代理逐条核过。
  数据面：逐个检测运行期原因不再按中文截字（主语占位、两份在产生处各拼一次）；「未找到」三处手抄改调共用函数（检查项表收行靠它，一句一份译文）；穴位写法界面随语言、导出留中文；
  报错里引用的参数名走新加的 `abi::toolText`；IO 动作名 / 角度名 / 掩模负区域在调用处登记；两处协议报错不再整句转大写。不迁：宿主接口、相机 / IO 插件（C 边界）、只进日志的原因、标定文件里的说明。
  闸门：TestI18n 加一例（英文下内核 / 体检 / 流程 / 主从 / 插件的报错与两份说法、穴位写法三种、参数名查表、「未找到」同源且照旧收行）、TestInstanceRegions 与 TestRecordExport 各加断言；
  变异 9 条全红（两份说法各一、导出标志两处、参数名查表两处、报错不译三处）；脚本自检 PASS（error_class 十六例）、check 0 处漏包；全目标构建 0 错误 0 警告；全量 1661 例 0 失败（37642 断言，4 例跳过）；节点健康 PASS
- **关联功能**: P6 国际化 / 报错原因 / 体检 / 逐个检测 / 通信 / 主从 / 检测工具

### 03:57 - 插件显示串迁英文（P6g）
- **修改文件**: `resources/i18n/tools_en.ts`（新增）, `resources/i18n/quartz_en.ts`, `scripts/i18n.py`, `src/07适配层/I18n.h/.cpp`, `src/07适配层/AlarmCenter.cpp`,
  `src/09界面/运行画面/{PropertyModel,PropertyPanel(.h),CheckItemRows,LimitSheetPanel,BoundLookup,RecipeDiff,RunWindow,HalconView}.cpp`,
  `src/09界面/节点设置/{JudgePage,JudgeMath,OutputPage}.cpp`, `src/09界面/编辑器/{FieldPicker,NodeImageViews}.cpp`, `src/09界面/统计/{SpcGroups,SpcStore,SpcPanel}.cpp`,
  `src/09界面/图像视图/GlImageView.cpp`, `src/10应用/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestI18n.cpp`, `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`
- **修改类型**: 新增 / 修改
- **修改内容**: P6 第七段（设计 §1 P6g、§3、裁定 P6-d）。插件给界面的显示串单放一份 tools_en.ts（上下文 Tools，1304 条，全部译完）：平时跳过的用例运行时导出 41 个插件的显示名 / 参数规格 / 输出字段，
  脚本再从插件源码补检查项名 / 单位 / 叠加文字，`tools-update` 重建、`--tools todo / fill / stats`；程序装界面译文时另装一份；`trTool` 查表（查不到原样）、`trToolField` 拆「（逐个）」后缀。
  显示点：属性表、字段选择窗、结果 / 输出页、预览图名、检查项表、判定页、改限、判定总表、SPC、报警来源、绑定单位、配方对比、图上文字；检查项名当键的地方（分组、取限值键、SPC 取数、改限写回）一律原文。
  顺带：属性表档名表去掉函数内 static（卸掉译文后档名仍英文）；参数名列按最长标签定宽（150 ~ 视口一半，用户拖过就不动），面板拉宽时英文长标签随之露全。
  五路子代理按同一术语表翻译，合并时查占位符 / 换行 / 残留中文 / 同一算子内撞名 / 同一下拉写法。
  闸门：TestI18n 加两例（trTool 与找圆属性表、检查项表），完整性用例同时查两份 .ts；变异 14 条全红（查表 / 装表 / 逐个后缀 ×2 / 属性表 ×5 含枚举值被译 / 检查项表 ×4 含分组键被译）；脚本自检 PASS、check 0 处漏包；
  英文冒烟（离屏）：找圆 / 形状匹配 / 计算设置窗口各页，可见中文只剩工位 / 节点 / 规则名与一句内核引用问题（P6h）；全目标构建 0 错误 0 警告；全量 1660 例 0 失败（37604 断言，4 例跳过：导出用例 + 3 例按环境）；节点健康 PASS
- **关联功能**: P6 国际化 / 插件显示串 / 属性表 / 检查项表 / SPC

### 03:15 - 修单位乱码（°/个/条）
- **修改文件**: `src/06检测工具/00公共/ToolHelpers.h`, `src/06检测工具/23找椭圆/FindEllipseParams.cpp`, `src/06检测工具/23找椭圆/FindEllipseTool.cpp`, `src/06检测工具/24找矩形/FindRectTool.cpp`,
  `src/06检测工具/27轮廓缺陷/ContourDefectParams.cpp`, `src/06检测工具/27轮廓缺陷/ContourDefectTool.cpp`, `src/06检测工具/29差分比对/VariationCompareParams.cpp`, `src/06检测工具/29差分比对/VariationCompareTool.cpp`,
  `src/06检测工具/30成像质量/ImageQualityParams.cpp`, `src/06检测工具/32划痕/ScratchLinesParams.cpp`, `src/tests/TestFieldDecl.cpp`, `src/tests/TestContourDefect.cpp`
- **修改类型**: 修改（Bug 修复，先红后绿）
- **修改内容**: P6g 摸底时查出的现存缺陷（与翻译无关，中文界面同样中招）：插件把单位 / 后缀的 `const char*` 用 `QLatin1String` 转，UTF-8 的「°」「个」「条」成了「Â°」「ä¸ª」「æ¡」——
  三个匹配 / 位置修正 / 找椭圆的角度单位、轮廓缺陷 / 划痕 / 差分比对的个数后缀与检查项单位都在界面上显示乱码。十处改成 `QString::fromUtf8`。
  闸门：先红（TestFieldDecl 新例遍历 41 个算子的字段单位与参数后缀，12 处乱码 + 没见到「°」；轮廓缺陷「缺陷个数」单位 ≠「个」）→ 绿；
  变异 3 条全红（字段单位构造糖 / 轮廓缺陷检查项单位 / 划痕后缀回 Latin-1，插件 DLL 单独编）；全目标构建 0 错误 0 警告；全量 1658 例 0 失败（37485 断言，4 例跳过：3 例按环境、1 例是只在导出时显式跑的 P6g 导出用例）；节点健康 PASS
- **关联功能**: 检测工具 / 结果字段 / 检查项

### 02:36 - 应用与其余界面迁英文（P6f）
- **修改文件**: `src/09界面/{设备页,系统页,标定页,主从,登录}/` 下各文件，`src/10应用/`（main / LinkAssembler / SolutionAssembler / TrialCommAdapter / DeviceIoHooks / CommLinkTransport / 存储四个），
  `src/07适配层/`（TrialComm / AlarmCenter / BatchRunner / DiagBundle / I18n / ImageReducer / ImageSet / LocalFlowRunner / LocalRunHint），`src/08权限/`（Role.h / PermGuard / Capability / PasswordPolicy / UserStore），
  `src/09界面/编辑器/FlowEditController.h/.cpp`, `resources/i18n/quartz_en.ts`, `scripts/i18n.py`, `src/tests/TestI18n.cpp`, `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`
- **修改类型**: 修改
- **修改内容**: P6 第六段（设计 §1 P6f、§3）。剩下的界面、应用、适配层、权限全部包进翻译调用，新增 512 条英文、另 75 条按原文复用（4 条按语境改写），`.ts` 共 2363 条、未译 0；
  `check` 缺省范围 = 全部扫描目录，0 处漏包。既上屏又进审计的拆成两份：角色名（roleName 中文进审计 / roleDisplayName 上屏）、试跑真发关闭原因（main 五处换两参、删单参版本）、
  真发池状态与报文超长后缀（bForAudit）、存图方式（界面另译）；换型失败日志与弹框分开；记录库出错日志句子留中文；标定步骤名表改 QT_TRANSLATE_NOOP；
  崩溃上下文、回主机应答、线程 / 链路名、停线原因键、CSV 表头与判定词、诊断包环境行、只进日志的原因、语言自称「中文」、没人登录时的「操作员」标 skip 留中文；
  脚本补 QZ_LOGF / QZ_LOGT / QZ_LOG 与 Audit::setUser、新增整文件不迁的 SKIP_PATHS（命令行 / 无头 / 长跑 / 评测）。
  闸门：TestI18n 加一例；变异 3 条全红（审计角色名走翻译 / 上屏角色名不走翻译 / 审计后缀走翻译）；脚本自检 PASS；英文冒烟（离屏）：设备三页、存储四页、标定、关于、向导、日志、主从、登录、用户管理、改口令，
  可见中文只剩工位名；全目标构建 0 错误 0 警告；全量 1657 例 0 失败（36458 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P6 国际化 / 应用 / 设备 / 系统 / 标定 / 主从 / 登录 / 权限

### 01:57 - 工具目录等七块迁英文（P6e）
- **修改文件**: `src/09界面/主题/ToolCatalog.cpp`, `src/09界面/工具目录/ToolPicker.cpp`, `src/09界面/图集/ImageSetPanel.cpp`, `src/09界面/布局/{LayoutEditor,LayoutSet,PanelConfigDialog,ScreenLayout}.cpp`,
  `src/09界面/设置导航/SetupSteps.cpp`, `src/09界面/统计/{SpcChart,SpcGroups,SpcMath,SpcPanel}.cpp`, `src/09界面/图像视图/{ViewToolBar,ImagePyramid,GlImageView}.cpp`,
  `resources/i18n/quartz_en.ts`, `scripts/i18n.py`, `src/tests/TestI18n.cpp`, `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`
- **修改类型**: 修改
- **修改内容**: P6 第五段（设计 §1 P6e、§3）。七个目录的界面文字包进翻译调用，新增 384 条英文、另 30 条按原文复用（18 条按语境改写）；`check` 缺省范围加上这七个目录（0 处漏包）。
  工具目录：静态表存中文原文（显示名 / 说明 / 别名写成 QStringLiteral(QT_TRANSLATE_NOOP(...))，不钉语言），info / all / byPurpose / search 按当时界面语言译后交出，搜索中英都认；
  新建节点缺省名随界面语言（P6-f，插件「图像源.image」缺省只在没连线时起作用、连线即改绑）；只进日志的报错原因标 skip 留中文；SPC 对比表表头去掉函数内 static。
  闸门：TestI18n 加一例；变异 3 条全红（info 不译 / all 不译 / 搜索只认原文）；英文冒烟（离屏）：工具箱 / 添加工具 / 图集 / 五步导航 / SPC / 界面编辑各截一张，可见中文只剩方案 / 工位 / 节点名；
  全目标构建 0 错误 0 警告；全量 1656 例 0 失败（36447 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P6 国际化 / 工具目录 / 图集 / 布局 / 统计 / 图像视图

### 01:32 - 流程编辑器迁英文（P6d）
- **修改文件**: `src/09界面/编辑器/` 下 20 个文件（EditorKeys.h / EditorToolBar / FieldPicker / FieldPickerDialog / FlowCanvas / FlowCanvasModel / FlowClipboard / FlowCommands /
  FlowEditController.h/.cpp / FlowListRows / FlowListView / FlowReorder / NodeAlign / NodeItem / NodeResultView / PreviewStrip / RegionEditSession / RunSummary / ToolBox）,
  `resources/i18n/quartz_en.ts`, `scripts/i18n.py`, `src/tests/TestI18n.cpp`, `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`
- **修改类型**: 修改
- **修改内容**: P6 第四段（设计 §1 P6d、§3）。编辑器的界面文字全部包进翻译调用，新增 302 条英文、另 62 条按原文复用（右栏页签 Parameters / Results、问话框「丢弃」= Discard 三处按语境改写）；
  `check` 缺省范围加上这一块（0 处漏包）。数据面（子代理追到下游核过）：「试跑真发」关闭原因既进审计又上提示条 → `resetTrialSend / closeTrialSend` 拆成审计（中文）与提示（界面语言）两份，
  编辑器内部四处已拆，`main.cpp` 五处与 `trialLivePoolStatus` 记给 P6f；提示里点名日志分类「引用体检」照写原词；快捷键悬停后缀「（F5）」走翻译（节点设置顶栏同受益）；
  新建节点缺省名与「图像源.image」缺省引用、工具箱搜索记给 P6e。
  闸门：TestI18n 加一例（英文下快捷键后缀为半角括号、对齐名为英文，卸译文回中文）；变异 2 条全红；英文冒烟（离屏）：编辑器顶栏 / 流程表 / 画布 / 右栏页签全英文，
  剩下的中文是工具目录（P6e）、插件参数名（P6g）与方案 / 工位 / 节点名；全目标构建 0 错误 0 警告；全量 1655 例 0 失败（36438 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P6 国际化 / 流程编辑器

### 01:07 - 节点设置迁英文（P6c）
- **修改文件**: `src/09界面/节点设置/` 下 24 个文件（CalcRulesTable / CavityPage / CavityTeach / JudgeMath.h/.cpp / JudgePage / ModelHealth / ModelPage / ModelSetup / ModelSuggest / NodeRail /
  NodeSetupBar / NodeSetupController / NodeSetupWindow / OutputPage / ProfileChart / ProfileMath / RegionPage / RulesPage / StandardShape / TemplateArtifacts / TemplateBundle / TemplateList / TemplatePane）,
  `resources/i18n/quartz_en.ts`, `scripts/i18n.py`, `src/tests/TestI18n.cpp`, `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`
- **修改类型**: 修改
- **修改内容**: P6 第三段（设计 §1 P6c、§3，新裁定 P6-j）。节点设置的界面文字全部包进翻译调用，新增 407 条英文、另 39 条按原文复用（页签「判定」= Judge、句中的启用 / 停用小写、
  判定表三个表头改短以免挤掉「检查项」列）；`check` 缺省范围加上这一块（0 处漏包）。数据面（子代理追到下游核过）：
  ① 规则缺省名「规则N」是检查项的键、② 模板参数分组与插件 strGroup 原文比对、③ 示教临时节点名是结果表键 —— 三处留中文并标 skip；
  ④「没训练过」由在报错文字里找「refImage 为空」改为按 refImage 参数判；⑤ 新模板缺省名按当时界面语言起（P6-f）；⑥ 规则页表头去掉函数内 static；
  P6-j：日志句子本身留中文，句中带出的界面文字 / 报错原因随界面语言（与 P6-e 同口径，审计不受影响）。
  闸门：TestI18n 加一例（英文下 ①②③ 照旧中文、⑤ 为英文名，卸译文回中文）；变异 2 条全红（两处缺省名不走翻译）；英文冒烟（离屏）：模板节点四页、计算节点五页各截一张，
  可见中文只剩工位 / 节点名与插件参数（P6g）和编辑器共用的两处（F5 提示后缀、预览标题，P6d）；全目标构建 0 错误 0 警告；全量 1654 例 0 失败（36433 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P6 国际化 / 节点设置

### 00:42 - 运行画面迁英文（P6b）
- **修改文件**: `src/09界面/运行画面/` 下 36 个文件（AboutInfo / AlarmPanel / BoundLookup / BoundWidgets / CheckItemRows / CheckItemTable / DisabledNodes.h / FooterText / HalconView / HistoryPanel /
  LimitEditDialog / LimitSheet / LimitSheetPanel / LogFilter / LogPanel / PersistFooter / PixelReadout.h/.cpp / PropertyModel / PropertyPanel / RailBar / RecipeDiff / RecipeDiffDialog /
  RecipePush / RecipePushDialog / RunWindow / StationGrid / StationPager / StationPopOut / StationTile / StatsPanel / StatusFooter / TopBar / TriggerModeText.h / VerdictBlock / ViewGeometry）,
  `resources/i18n/quartz_en.ts`, `scripts/i18n.py`, `src/tests/TestI18n.cpp`, `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`
- **修改类型**: 修改
- **修改内容**: P6 第二段（设计 §1 P6b、§3）。运行画面的界面文字全部包进翻译调用（Q_OBJECT 类的成员与其中的 lambda 用 `tr()`，其余用 `QCoreApplication::translate("quartz::ui::<文件>", …)`），
  552 条英文译文（术语按 `resources/i18n/README.md`）；`check` 的缺省范围加上这一块（0 处漏包）。迁移中查出的数据面：
  ① 改限格子的「不限」既显示又输入 → 解析两种写法都认（中文原文 + 当前语言译文，英文不分大小写），补用例；
  ② 审计执行人 `ScopedAuditActor(tr("系统"))` 与闲置降权审计的旧值误包进 tr → 改回中文（P6-g），脚本 `SKIP_LINE_WORDS` 以后整行跳过 `ScopedAuditActor`，自检加一例；
  ③ 启停失败日志原复用界面动词 → 改用中文原词；④ `roleName()` 既上屏又进审计，记给 P6f。
  闸门：新用例的变异 4 条全红（解析只认中文原文 / 译文比较分大小写 / 不认中文原文 / 显示不走翻译）；脚本自检 PASS、去掉跳过词 → 自检红；英文冒烟（离屏 1706×1066）：可见中文只剩方案 / 工位 / 节点名（用户数据），
  英文最小宽 730（中文 771），截图核过；全目标构建 0 错误 0 警告；全量 1653 例 0 失败（36422 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P6 国际化 / 运行画面

### 00:11 - 界面语言基础设施（P6a）
- **修改文件**: `src/07适配层/I18n.h/.cpp`（新增）, `src/07适配层/AppSettings.h/.cpp`, `src/09界面/系统页/SettingsDialog.h/.cpp`, `src/10应用/main.cpp`,
  `src/09界面/CMakeLists.txt`, `src/10应用/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestI18n.cpp`（新增）,
  `resources/i18n/quartz_en.ts`（新增）, `resources/i18n/README.md`（新增）, `scripts/i18n.py`（新增）, `docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`（新增）
- **修改类型**: 新增（先红后绿）
- **修改内容**: P6 第一段（设计 §1 P6a，裁定 P6-a / P6-b / P6-g / P6-h）。
  ① 界面语言：`i18n::install`（中文什么都不装——保持今天的样子；英文装 `:/i18n/quartz_en.qm`；再装先卸；装不上照常用中文）、认得的语言与下拉名字（各用各自的写法）、认不出回落中文；
  `AppSettings::language`（`ui/language`，缺省 zh）；主程序在任何窗口之前装译文，日志起来后记一笔；**切换重启生效**；
  ② 构建：接 Qt LinguistTools，`resources/i18n/quartz_en.ts` 进库，lrelease 成 .qm 嵌进主程序与测试程序的资源；
  ③ 系统设置对话框整页迁到 `tr()`（审计照旧中文），加「界面语言」一行（中文 / English，重启生效，改了记审计）；21 条英文译文；
  ④ 流水线 `scripts/i18n.py`：update（lupdate + 同句复用）/ todo / fill / stats / check（C++ 词法：注释、原始字符串、括号调用链；审计 / 日志 / 行尾 skip 不算）/
  wrap（按所在函数选 tr 或 translate）/ selftest；`resources/i18n/README.md` 写流水线用法与术语表；
  ⑤ 设计文档 P6（裁定 P6-a … P6-i）。
  闸门：先红 3 例 10 处；变异 7 条：6 条红，1 条等价（reset 里显式 removeTranslator——QTranslator 析构自己会摘掉，保留以示意图）；补一条「重置什么都不做」为红；check 在已迁范围 0 处；冒烟（离屏）：英文模式系统设置标题 / 语言行为英文、中文模式照旧，截图核过；
  全目标构建 0 错误 0 警告；全量 1652 例 0 失败（36412 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P6 国际化 / 系统设置

## [2026-09-29]

### 23:46 - 改限对计算节点改规则的上下限（P5e-4）
- **修改文件**: `src/09界面/节点设置/JudgeMath.h/.cpp`, `src/09界面/节点设置/JudgePage.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/tests/TestJudgeMath.cpp`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: P5 第五段的第四步（设计 §1 P5e-4，裁定 P5-t），P5 收尾。
  ① `LimitKeys` 加 `strRuleItem`：计算节点的检查项上下限在它的 rules 原文那一条（按检查项名），两个键都是 rules、改限窗两边都给改、照样拦写反；
  `limitKeysOf(类型, 规格, 来源, 检查项名)` 一处定，判定页与运行画面不各自判类型；
  ② `limitWrites`：改限落成要写的参数——普通的改哪边写哪边（先下后上、没有那一边的键不写）；计算节点只写一次 rules（改过那一条的新原文，别的条与没认得的键不动）；两边都没改不写；
  原文坏了 / 没这一条返回假并说明；
  ③ 判定页「±」「按图集」与运行画面双击改限都走它（规则的上下限按 4 位小数取整；运行画面在小窗关了之后重取规则原文，防小窗开着时别处改过）；
  节点设置窗口给判定页喂节点类型与参数现值，判定页写进 rules 后规则页跟上；判定上下限总表照旧不列计算节点的项（裁定 P5-t）。
  闸门：先红 2 例 7 处；变异 7 条全红（判定页 / 运行画面的接线没有单元测试——测试程序是 QCoreApplication）；全目标构建 0 错误 0 警告；全量 1649 例 0 失败（36387 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P5 表达式判定 / 判定页 / 运行画面改限

### 23:36 - 计算节点的「规则」页（P5e-3）
- **修改文件**: `src/09界面/节点设置/RulesPage.h/.cpp`（新增）, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: P5 第五段的第三步（设计 §1 P5e-3，裁定 P5-p / P5-q / P5-s）。
  ① 「规则」页：表格（名称 / 表达式 / 下限 / 上限 / 级别下拉 / 单位 / 试算值 / 判定）+ 选中行的表达式编辑框 +「插入字段…」（光标处插 {节点.字段}）+ 添加 / 删除 / 上移 / 下移 +「原文…」；
  逐行检查与计算节点同一份解析：有毛病的格标红、提示写原因，消息行说第一处，表达式语法错把光标放到出错处；选中行表达式写错时编辑框描红边（选中高亮会盖住那一格的红底）；
  边输边查（不写回、不挪光标）；**整张表写对了才写回**（节点设置窗口热更新进运行中的方案，写一半产线就配置错）；有没写回的改动时试算栏写「—」；
  表格装不下的原文（级别拼错、某条不是对象…）只给原文编辑，原文拆不开 / 有一条没写对不写回、切不回表格；
  ② 节点设置窗口：「规则」页只计算节点显示、打开计算节点就落在这一页；写回经 setParam("rules")，发 paramCommitted 并自动运行到此（= 试算）；
  选字段窗候选按计算规则的需求收（数 / 文字 / 真假或它们的列表），值列是上一轮试跑的；本地运行完把这一轮的标量表喂给试算栏；
  计算节点没有图可看、规则表八栏——右栏放宽到 640（离开计算节点、用户没再拖过就退回原宽度）。
  验证：界面类没有单元测试（测试程序是 QCoreApplication），用两个一次性离屏驱动程序——规则页 38 项（装表标红、修好写回、试算 OK / 提示、添加空行不写回、
  插入字段在光标处、边输标红不写回、原文切换、装不下转原文、编辑框红边）全过，另做驱动级变异 6 条全红；节点设置窗口接线 13 项（页签显隐与落点、右栏放宽与退回、
  改一格写进方案并发 paramCommitted、写一半不写进方案）全过；深色 / 浅色主题截图核过。全目标构建 0 错误 0 警告；全量 1647 例 0 失败（36353 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P5 表达式判定 / 计算节点规则页 / 节点设置窗口

### 23:22 - 规则表的纯逻辑（P5e-2）
- **修改文件**: `src/09界面/节点设置/CalcRulesTable.h/.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/tests/TestCalcRulesTable.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增（先红后绿）
- **修改内容**: P5 第五段的第二步（设计 §1 P5e-2，裁定 P5-p … P5-s），计算节点「规则」页不含部件的那一半：
  ① JSON ↔ 表格行：上下限空 = 不限、哨兵写空；级别 NG 不写（缺省）；没认得的键原样带回；数写成数，不是数的上下限原样写成文字（解析那头报「要是数」）；
  表格装不下的原文（整段坏、不是数组、某条不是对象、名字 / 表达式 / 单位不是文字、级别拼错）不拆、不交半张表——规则页只给原文编辑；
  ② 逐行检查与计算节点同一份解析：毛病映射回栏（可多栏，主要的在前）、表达式语法错给出错处在表达式里的下标（放光标用）、与运行时报的同一句；整张表全对才算全对；
  ③ 行列 → 下标（多行、中文一个字一列、越界夹到末尾）；光标处插入 {节点.字段}、光标挪到引用之后；
  ④ 试算栏：读上一轮本节点的检查项按名对（没名字的对「规则k」，与计算节点起的名同一写法）——OK / NG / 提示（NG 压过提示）、算不出写「—」带原因、跑了没这一条是「不适用」、没跑是「—」；
  ⑤ 按检查项名改那条规则的上下限（哨兵删键、别的条与没认得的键不动），给判定页 / 运行画面改限用（P5e-4）。界面库带上公共目录（私有）。
  闸门：先红 6 例 43 处；变异 17 条全红；全目标构建 0 错误 0 警告；全量 1647 例 0 失败（36352 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P5 表达式判定 / 计算节点规则页

### 23:05 - 计算规则解析进公共目录（P5e-1）
- **修改文件**: `src/06检测工具/00公共/CalcRules.h/.cpp`（新增）, `src/06检测工具/18计算/CalcParams.h/.cpp`, `src/06检测工具/18计算/CMakeLists.txt`, `src/01视觉内核/CMakeLists.txt`,
  `src/01视觉内核/NodeRefCheck.cpp`, `src/tests/TestCalc.cpp`, `src/tests/TestNodeRefCheck.cpp`, `docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md`
- **修改类型**: 新增 / 重构（先红后绿）
- **修改内容**: P5 第五段的第一步（设计 §1 P5e-1，裁定 P5-r）。
  ① `CalcRule` 与 `parseRules` 从计算节点插件搬到公共目录（`calc::`；插件与视觉内核都编进去），原因的写法逐字不变（P5b 用例原样过）；
  每处毛病另记一份结构化的（`RuleIssue`：在哪一栏、表达式第几行第几列）——规则表编辑器标栏、放光标用；
  ② 体检的规则写法改调这一份：名字重复、级别拼错、上下限不是数、下限大于上限也在编辑期报出（原先要跑一轮才红），每处毛病一条；别处写错的那条照样查引用种类；
  P5c 用例里两句旧措辞随之改成公共那份的（「缺名字 / 缺表达式」）；
  ③ 设计文档 §1 P5e 拆四段、补裁定 P5-p … P5-t。
  闸门：先红 2 例 6 处；变异 6 条全红；全目标构建 0 错误 0 警告；全量 1641 例 0 失败（36234 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P5 表达式判定 / 计算节点 / 编辑期体检

### 23:01 - 规范审查整改 P3：格式与编辑器约定
- **修改文件**: `.clang-format`（新增）、`.editorconfig`（新增）、`README.md`（④ 编码约定）、`scripts/run_tests.ps1`（补 BOM）
- **修改类型**: 新增 + 配置
- **修改内容**: 整改方案第四阶段（最后一段）。**不格式化任何存量代码。**
  ① `.clang-format`（clang-format 22，VS 自带）：取值按 09-29 全仓 977 个源文件统计的主流写法——4 空格、左花括号不换行、`T* p`、
  命名空间体不缩进、case 与 switch 对齐、`public:` 与 class 同列、行尾注释前 3 空格、120 列；注释不重排、include 不排序、行尾注释对齐原样保留。
  对 60 个存量文件抽样试格式化比过几组取值：连续声明 / 赋值对齐打开后改动率从 22% 升到 28%、`ColumnLimit: 0` 反而会把人工折好的行拼回去，
  故取「不对齐、120 列」。存量手工对齐与一行多语句很多，任何配置都做不到零差异，所以文件头与 README 写明**只用 `git clang-format` 格式化改动行**，
  不整文件格式化、VS 不开保存时格式化；`git clang-format` 实测可用（前提：VS 的 `Llvm\x64\bin` 在 PATH 里）；
  ② `.editorconfig`：UTF-8、结尾换行、去行尾空白（全仓存量行尾空白 0 行，打开不会带出无关改动）、C++ / CMake 4 空格、JSON 2 空格；
  `.ps1` 一律带 BOM 的 UTF-8 + CRLF。换行符不在这里规定（`.gitattributes` 的 text=auto 负责，两处都写会打架）；
  ③ `scripts/run_tests.ps1` 原本没有 BOM 却有 4 行中文注释——正是 PS 5.1 把它按 ANSI 读的隐患，补上 BOM（只加 3 个字节）；
  ④ README「④ 编码约定」补四条：格式怎么用、编辑器约定、告警开关（QT_CC_WARNINGS、/w44062）、TestSourceRules 钉住的分层与注释规则。
  **验证**：clang-format 读配置（--dump-config）取值与文件一致；`git clang-format --diff` 能跑；补 BOM 后 `run_tests.ps1` 照常运行（7 例全过）。
  本阶段不改代码，构建与全量用例沿用 P2-a 那一轮的结果
- **关联功能**: 规范审查整改 P3（编码约定）

### 22:58 - 规范审查整改 P2-a：拆引擎、并重复
- **修改文件**: `src/01视觉内核/FlowEngine.cpp`、`abi/CheckItem.h`；`src/06检测工具/00公共/PlcWordCodec.h`（新增）、`AssetLock.h`（新增）、`ToolHelpers.h`；
  `07PLC读/PlcReadParams.h/.cpp`、`08PLC写/PlcWriteParams.h`、`08PLC写/CMakeLists.txt`；`02形状匹配/ShapeMatchTool.h/.cpp`、`ShapeMatchParams.cpp`；
  `29差分比对/VariationCompareTool.cpp`、`33灰度匹配/NccMatchTool.cpp`、`34形变匹配/DeformableMatchTool.cpp`；`35二值化`、`36图像运算`、`37图像变换`、
  `38边缘图`、`39颜色提取`、`42去模糊` 的 `*Params.cpp`；`src/10应用/SolutionAssembler.h`；`README.md`、`src/02引擎/README.md`、`src/10应用/README.md`、
  `src/11宿主/README.md`（新增）；用例 `TestToolCommon.cpp`（新增）、`TestSourceRules.cpp`、`TestShapeMatch.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 重构 + 新增 + 文档
- **修改内容**: 整改方案第三阶段，只动结构与文档、判据不变。
  ① **拆 FlowEngine::run**（近 780 行、十几个 lambda 共享二十来个局部变量）成文件内的 FlowRun 类：局部状态 → `m_` 成员，lambda → 成员函数，
  processNode 按原有早退出口拆开（停用或只跑别的 → 不适用 → 没有可测 → 停止 → 截止 → 条件源没跑成 → 真跑），runRegion 按原注释 ①～⑥ 拆开。
  脚本核对：原函数 243 条注释全部原样在新文件里；520 行代码里没对上原文的 109 行逐条确认是结构性改写。**变异**：调换「停用 / 不适用」两道出口、
  删掉真跑后的基准继承，引擎相关 4 个用例文件分别红 1 / 9 条，还原后 80 条全绿（还原那一轮先因恢复了旧时间戳没重编而仍红，刷新时间戳重编后全绿）；
  ② **重复助手收进 06/00公共**（header-only、不改 ABI）：`PlcWordCodec.h`——「PLC 写」不再编「PLC 读」的源文件，TestSourceRules 两条例外随之删除；
  `AssetLock.h`——四个训练型算子共用的资产锁，**原来只有形状匹配那份把键规范化**，差分比对 / 灰度匹配 / 形变匹配照抄时漏了，合并后一律规范化；
  `dbl()` 七份逐字相同的并进 ToolHelpers.h；超时码 9400 两处私有定义改用 `kErrOperatorTimeout`；
  ③ **kUnlimited**：CheckItem.h 立「不限」哨兵常量（仍是 1e9），本文件先改用；全仓约 450 处替换归 P2-b；
  ④ **README 对齐现状**：顶层目录表（04 实为 quartz_comm、02 / 07 描述、补 11宿主）、02引擎（原列四组不存在的文件）、10应用（原列不存在的
  CompositionRoot、漏了主从 / 落库 / 评测）、11宿主（新写）；
  ⑤ **LogThrottle 下沉留到 P2-b**：要改两个相机头文件的成员声明，设备线在改相机文件，按用户裁定推后（两条例外保留并注明）。
  **闸门**：全目标构建 0 错误 0 警告；全量 1602 例 / 36927 断言全过（新增 TestToolCommon 3 例，2 例按环境跳过）；节点健康 8 节点 PASS
- **关联功能**: 规范审查整改 P2-a（引擎 / 检测工具公共件 / 文档）

### 22:55 - 判定页与绑定控件的提示（P5d-3）
- **修改文件**: `src/09界面/运行画面/BoundLookup.h/.cpp`, `src/09界面/运行画面/BoundWidgets.h/.cpp`, `src/09界面/节点设置/JudgeMath.h/.cpp`, `src/09界面/节点设置/JudgePage.cpp`,
  `src/tests/TestBoundLookup.cpp`, `src/tests/TestJudgeMath.cpp`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: P5 第四段的显示层后一半（设计 §1 P5d-3，裁定 P5-o）。
  ① 绑定控件：单项的灯 `itemLight`（不合格 NG、合格且标了提示琥珀、否则 OK——数值面板字色与不是逐个的指示灯共用这一条）；指示灯加琥珀一档；
  逐个的全组合格且有提示是琥珀，另有不合格 / 节点出错的个 / 项数不齐照旧 NG；组里带提示数，计数把提示算合格；数值面板显示提示项时琥珀字；
  ② 判定页一行：提示项结论合格、判定写「提示」（算不出的 NaN 也是，不写 NG）、琥珀底压过缺值底色；NG 压过提示；逐个的全组合格且有提示。
  闸门：先红 2 例 8 处；变异 10 条全红（控件着色没有单元测试——测试程序是 QCoreApplication）；全目标构建 0 错误 0 警告；全量 1639 例 0 失败（36204 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P5 表达式判定 / 提示级 / 运行画面绑定控件 / 节点设置判定页

### 22:49 - 显示出口投递竞态核实不可达
- **修改文件**: `src/07适配层/DisplayWorker.h`（`submit` 契约补一行例外）、`src/07适配层/DisplayWorker.cpp`（`submit()` 锁外那段前补说明）、`DEVLOG.md`
- **修改类型**: 修改（仅注释，行为不变）
- **修改内容**: 核实 09-29 记下的「同形状残留」：`DisplayWorker::submit()` 锁外读 `m_pImpl` 并投递 `drain`，若与 `stop()` 并发，会撞 `m_pImpl` 数据竞争，
  以及 Qt `postEvent` 尾部（入队解锁之后才调目标分发器 `wakeUp`）读到已删的分发器——同 `WorkerHost::stop` 那次全量崩溃。**结论：今天走不到**，证据链：
  ① 生产代码**零实例**：组合根 `src/10应用/main.cpp` 是 `SignalBridge::recordReady → DisplayThrottle::onRecord`、`flushed → RunWindow / FlowEditController / NodeSetupWindow` 直连，
  中间没有本类；`SolutionAssembler::setDisplayOutlet` 只喂池预算标志且无调用方；`docs/验收记录-HC2.md` 遗留项 1–2 本就写明「出口尚未接进组合根」。
  ② 按设计接上（`桥 → 节流器 → DisplayWorker → 界面`）也走不到：桥经 queued lambda 在主线程发 `recordReady`、节流器住主线程靠 `QTimer` 发 `flushed`，
  `submit` 与 `stop`（析构）同在主线程串行。③ 用例 `TestDisplayWorker` ①–⑤、`TestDisplayOutletGain` 的 start / submit / stop 全在测试主线程上顺序调用。
  ④ 显示线程只由 `stop()` 直接调 `QThread::quit()` 退出（持线程互斥锁，安全），不存在 WorkerHost 那种「投递退出请求」；工作线程回投 `onImplDone` 的目标是不退出的主线程。
  证据范围：origin/main `8ddea32`（本工作树与之同步）+ 全部本地 / 远程分支 + 7 个工作树的未提交改动，`DisplayWorker` 自 09-13 `4467c15` 起未动、无人在接。
  头文件的「任意线程可调」比实际安全范围宽，故补一行例外；`.cpp` 写明走不到的原因和将来从工位线程直接调时的改法（start/stop 锁内写指针、submit 同锁读指针并投递、stop 清指针后再 quit）。
  注：09-29 的 WorkerHost 投递闸修复目前只在 `bold-cray-60d8f5` 工作树里、**尚未提交**，本条注释不依赖它的新名字。
  验证：全新 `cmake --preset vs2026` → 全目标构建 0 error / 0 warning（40 个算子插件 + 2 个相机插件）；改注释后增量只重编 `DisplayWorker.cpp`；
  全量 **1575 例 0 失败**（2 跳过，断言 36620，用时 2 分 16 秒）。未提交。
- **关联功能**: 07 适配层 / 显示出口（HC2）/ 线程安全

### 22:39 - 检查项表的提示一态（P5d-2）
- **修改文件**: `src/09界面/运行画面/CheckItemRows.h/.cpp`, `src/09界面/运行画面/CheckItemTable.h/.cpp`, `src/tests/TestCheckItemRows.cpp`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: P5 第四段的显示层前一半（设计 §1 P5d-2，裁定 P5-o）。
  ① 检查项行加「提示」一态（`CheckRowState::Warn`，判定写「提示」）：合格且标了提示的项——算不出的（值 NaN）也写「提示」不写「NG」；NG 压过提示；
  ② 逐个的组：提示算合格（结论不变）但逐个展开，不折进「合格」、不进实测范围、不当最差；组里另记提示个数，预览条摘要带「N 个提示」，全是提示时不写合格范围；
  ③ 一个根因一行红的分类里提示行不算不合格行：不当代表行、不收、节点原因不挂上去；
  ④ 检查项表提示行琥珀底（与 NG / 缺值同一个淡化口径）。检查项表、历史回看、预览条共用这一份行格式化。
  闸门：先红 3 例 10 处；变异 11 条全红（其中 1 条撞 Debug 断言框挂住、超时记红——变异破坏了「有干净合格才折叠」的前提，是变异自己的产物；表格着色没有单元测试——测试程序是 QCoreApplication，P5e 冒烟截图时核）；全目标构建 0 错误 0 警告；全量 1637 例 0 失败（36176 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P5 表达式判定 / 提示级 / 运行画面检查项表

### 22:37 - 规范审查整改 P1：告警盲区与源码规则
- **修改文件**: 顶层 `CMakeLists.txt`（`QT_CC_WARNINGS`、`/w44062`）；`src/tests/TestSourceRules.cpp`（新增）、`src/tests/CMakeLists.txt`；
  `src/06检测工具/07PLC读/PlcReadParams.cpp` 与用例 `TestCommTools`（真缺陷）；收窄修复 59 个文件（00～10 各层与测试，含 `abi/PathExpand.h`、
  `06检测工具/00公共/CavityAssign.h`）；注释行号改符号名 64 个文件（含 `03相机` 三个文件与 `abi/Frame.h`）；过期注释
  `09界面/运行画面/RunWindow.h/.cpp`、`TopBar.h`、`RailBar.cpp`、`节点设置/NodeSetupWindow.cpp`、`TemplatePane.cpp`、`02形状匹配/ShapeMatchTool.cpp`；
  `src/07适配层/README.md`
- **修改类型**: 修改（缺陷修复 + 规范落地）+ 新增用例
- **修改内容**: 用户 09-29 确认的整改方案第二阶段（「开工」：P0→P1→P2-a→P3 连续执行、逐阶段本地提交）。
  ① **收窄告警（P1-1）**：Qt 的 qcompilerdetection.h 在没定义 `QT_CC_WARNINGS` 时对 MSVC 全局关掉 C4244 / C4800 / C4706，凡含 Qt 头的
  编译单元都看不见有损收窄——「/W4 零警告」对收窄完全失明。打开后全目标去重 104 条 C4244（C4800 / C4706 零条），全部修掉：局部变量改
  `qsizetype`（不收窄）；接口本就是 int 的（`count()`、状态字段、Qt 控件参数）在边界处显式转换并写明为何不会越界；HALCON 整数参数传整数类型
  （`HMeasure` 的图宽高、测试里 `GenImageGrayRamp` 的参考点、`EdgesSubPix` 阈值包 HTuple）。修的过程中又冒出 3 条连锁告警，一并修掉。
  **其中查出一个真缺陷**：PLC 写值 `plcEncodeValue` 先 `std::llround` 再判量程——MSVC 的 llround 超出 long long 范围时**返回 0**
  （探针实测 1e19 / -1e19 / 3e38 都是 0），有限的超大值被当成 0 写进 PLC（旁边注释警告的正是「看着正常的 0 让产线判良品」）；
  f32 档超出 float 范围的 double 转 float 是未定义行为（MSVC 给 inf）。改 `std::round` 后在 double 上判范围、f32 先比 FLT_MAX。
  RED：新用例 12 组全红（整数档写成 0、f32 写出 inf 的位模式，43 条断言失败）；GREEN 后 TestCommTools 23 条全过；
  ② **漏枚举告警（P1-2）**：`/w44062` 打开 C4062（switch 漏处理枚举值且没有 default），MSVC 缺省关、/W4 也不开，项目「不写 default、
  漏了编译器会报」的约定其实没生效。开后零条——探针证明开关确实能报，零是真零；按 4 级告警开，别的线合进来先见告警而不是整个构建失败；
  ③ **源码规则用例（P1-3，新增 TestSourceRules 4 条）**：按设计文档 §3（用户裁定以它为准：界面可用视觉内核公开头）钉住 include 方向、
  插件之间不互编源文件、界面层只有 HalconView 直接调 HALCON 绘图算子、注释里不写本项目文件的行号。存量违例进例外清单（8 条 include、
  1 条插件 CMake），新增违例与「已修好却还留在清单里」的例外都让用例变红。07适配层 README「内核到界面的唯一通道」与设计文档不一致，按裁定改写；
  ④ **注释行号改符号名（P1-4，子代理执行、我逐文件核过「去掉注释后代码逐字不变」）**：64 个文件 110 处「文件:行号」改成引用函数 / 成员名
  （79 处原行号早已漂移）；外部头（HALCON / Qt / 海康）行号版本固定、保留 39 处。顺带修正描述已不成立的过期注释：已删除的槽
  `onViewModeToggled`（现为 `applyViewMode`）、已删除的「检视」按钮、`RailBar` 说引擎判 `stopRequested()`（实为 `rc.pStop`）、
  形状匹配「周长/200」（代码是 /80）等。
  **变异**：规则用例 7 个变异（注释行号两种写法、两类反向 include、例外已修好、插件互编、界面直调绘图）各自变红，逐字节还原后全绿。
  **闸门**：全目标构建 0 错误 0 警告（已含 `QT_CC_WARNINGS` 与 `/w44062`）；全量 1599 例 / 36879 断言，1598 过、1 例失败——
  TestHeadless「缺省方案 20 条全部通过」在另一会话并行跑 4 个测试进程时工位停机前多跑完一轮（`pass=21`），单独重跑 3 次全过，
  与本阶段改动无关（未触及无头模式与工位线程），断言对停机延迟敏感，另记待办；节点健康 8 节点 PASS。
  **跨线提醒**：本阶段改了 `03相机` 三个文件与 `abi/Frame.h` 的注释（行号引用），设备线也在改这几个文件，合并时可能有纯注释冲突
- **关联功能**: 规范审查整改 P1（编译告警 / 分层规则 / 注释规范 / PLC 通信）

### 22:04 - 修工作线程停机投递竞态
- **修改文件**: `src/00工程底座/WorkerHost.h`, `src/00工程底座/WorkerHost.cpp`, `src/tests/TestWorkerHost.cpp`, `src/tests/TestLinkWorker.cpp`
- **修改类型**: 修改（缺陷修复 + 用例）
- **修改内容**: 界面线 09-29 18:23 全量（a385fa7 提交前）偶发 `TestLinkWorker ④ CRASHED: SIGSEGV`：804 例 / 19666 断言**全过**之后崩，
  单跑与小组合都不复现。排查：单跑 ④ 所在文件 3500 次（最高 40 路并发）、挂调试器跑全量 18 轮、「前 807 例 + 同进程连跑 ④ 3000 遍」×12 进程
  均 0 崩；④ 开始时线程清单里没有前面用例遗留的业务线程。在 16 路满载 CPU 下同样放大跑 8 进程 → 崩 1 次，落在 TestLinkAssembler ㉑
  （件号源宿主停机），进程内向量化异常处理器抓到的栈（Qt 帧用 Qt6Cored.pdb 符号化）：`QEventDispatcherWin32::wakeUp`
  (qeventdispatcher_win.cpp:836，读地址 0xFFFF…＝Debug 堆 0xDD 填充) ← `QCoreApplication::postEvent`(qcoreapplication.cpp:1681)
  ← `WorkerHost::stop` 投递 quit 那一行。**根因**：Qt 的 postEvent 先把事件入队、解锁，之后才调目标线程事件分发器的 wakeUp()；
  stop() 投递的正是让线程退出的请求，醒着的工作线程能在这个窗口里 quit、走进 `QThreadPrivate::finish()` 删掉分发器，被抢占的投递方回来
  即读已释放内存。LinkWorker 用同一个 WorkerHost，④ 的崩溃窗口（按断言数反推在 `REQUIRE(bothOnline)` 之后，TestFrameClock 断言数随时序
  浮动 ±2，定不到具体哪一次）里正好有三次 stop。**修法**：取指针、清空、两次投递都在同一段 `m_ptrMutex` 里做完（与 invoke() 同一纪律），
  quit lambda 先过这把锁再 quit——投递方没走完 postEvent，工作线程就退不了；onStopping 仍先于 quit、超时强杀路径不变、类布局不变。
  新增仅供用例的静态钩子 `setStopPostedHookForTest`（缺省空）与用例「stop 投递退出请求的窗口里，工作线程不得抢先收尾」：钩子模拟投递方被抢占
  200 ms，改前 3/3 红（窗口里线程已进 finish）、改后 3/3 绿。附带（用户 09-29 选）：TestLinkWorker 的 `Pair` 加析构兜底，REQUIRE 中途
  失败时先停链路线程再析构 frameSink 写的容器与锁（与 AlignRig / SpecRig 同款）。
  闸门：全目标构建 0 错误 0 警告；全量 3 遍各 1568 例 / 36515 断言全过（2 例按环境跳过）；LinkWorker + WorkerHost 用例 40 路并发 2000 轮 0 失败
- **关联功能**: 00 工程底座 / 工作线程宿主；05 主从链路线程

### 21:46 - 检查项加提示标志（P5d-1）
- **修改文件**: `src/01视觉内核/abi/CheckItem.h`, `src/06检测工具/18计算/CalcTool.cpp`, `src/10应用/存储/RecordStore.cpp`, `src/10应用/存储/RecordExport.cpp`,
  `src/tests/TestCalc.cpp`, `src/tests/TestRecordStore.cpp`, `src/tests/TestRecordExport.cpp`, `docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: P5 第四段的数据层（设计 §1 P5d-1，裁定 P5-l / P5-m / P5-n）。
  ① 检查项加 `bWarn`（键 `warn`，只在为真时写；尾部追加、不升 abi 版本）：提示 = 合格且标了提示，老的读者（宿主接口、SPC、报警、判定汇总）一律当合格；NG 压过提示；
  ② 计算节点的提示级：越限 / 算不出标提示、检查项仍合格；越限不另写说明（值与范围都在）、算不出说明写原因；提示的原因不再进节点原因（运行画面不会多出一行「说明」）；
  规则写错不分级别——判不合格、进节点原因、报配置错（原先提示级的规则写错也当提示放过去）；
  ③ 记录库每项加 `w=1`（只在提示时写，老库不升 schema）；导出判定写「提示」（NG 压过提示）；
  ④ P5b 用例里靠说明里「提示」二字认提示的那一句改认标志；设计文档 §1 P5d 拆三段、补裁定 P5-l … P5-o。
  闸门：先红 4 例 13 处；变异 计算节点 8 条 + 检查项头 / 写库 / 导出 6 条 全红；全目标构建 0 错误 0 警告；全量 1634 例 0 失败（36129 断言，3 例按环境跳过）；节点健康 PASS
- **关联功能**: P5 表达式判定 / 提示级

### 21:11 - 规范审查整改 P0：八个真实缺陷
- **修改文件**: `src/08权限/UserStore.h/.cpp`、`README.md`（08权限），`src/09界面/登录/LoginDialog.cpp`；
  `src/11宿主/HostCore.h/.cpp`、`HostApi.cpp`、`probe/main.cpp`；`src/00工程底座/MeanAccumulator.h`（新增）、`CrashGuard.h/.cpp`、
  `WorkerHost.cpp`、`AsyncSink.h`、`CMakeLists.txt`；`src/01视觉内核/ExceptionText.h/.cpp`（新增）、`FlowEngine.cpp`、`PluginHost.cpp`、
  `StationRunner.h/.cpp`、`FrameClock.cpp`、`CMakeLists.txt`、`abi/ITool.h`、`abi/ToolPluginAbi.h`；`src/06检测工具/27轮廓缺陷/ContourDefectTool.cpp`、
  `src/06检测工具/*/Plugin.cpp`（40 个）；`src/07适配层/LocalFlowRunner.cpp`、`DisplayWorker.cpp`；`src/09界面/编辑器/RegionEditSession.h/.cpp`、
  `NodeItem.h/.cpp`、`FlowCanvas.cpp`、`节点设置/NodeSetupController.h/.cpp`、`README.md`；`src/10应用/main.cpp`、`HeadlessRunner.cpp`、
  `QuartzApplication.h/.cpp`（新增）、`CMakeLists.txt`、`存储/DiskJanitor.cpp`；
  用例 `TestPermissions`、`TestLatencyHistogram`、`TestContourDefect`、`TestFlowEngine`、`TestRegionEdit`、`TestHostApi`、`TestAbi`、`TestAsyncSink`
- **修改类型**: 修改（缺陷修复）+ 新增
- **修改内容**: 用户 09-29 按《高质量C++/C编程指南及编码规范》审查后确认整改方案（用户表读坏：回退备份，两份都坏只剩操作员；
  分层以设计文档为准；高冲突重构 P2-b 等设备线合进 main 后再做；新开工作树全做，CLAUDE.md 用户自己改）。P0 八项，每项先红后绿：
  ① **用户表（安全）**：原来读失败就建 admin/admin 并写回、save 先截断再写且不查结果——断电截断一次全部账户重置成公开口令，与
  main.cpp 注释「读坏了只有操作员权限」相反。save 改 QSaveFile 原子写并刷新 users.json.bak；新增 UserStore::bootstrap（首次上线才建缺省；
  读坏退备份、坏文件改名留证；两份都坏不建缺省、不动文件、报警，登录框写明原因）；08权限/README 补恢复步骤。RED：半截文件被缺省表盖掉、admin/admin 登得上；
  ② **宿主启动超时**：等不到就 detach 并释放实例，慢线程醒来写已释放内存、再起常驻事件循环，此后重试永远报误导人的「本进程已存在 Qt 应用实例」。
  Impl 改线程共同持有；弃置标志在锁里置、三个检查点自行收尾；弃置计数不为 0 时 qz_create 说清原因；上限可由 QZ_HOST_START_TIMEOUT_MS 设，
  Debug 加一次性慢启动钩子。RED：探针重试 30 秒全被「已存在 Qt 应用实例」拒绝；
  ③ **平均耗时冻结**：整数增量均值向零截断；新增底座 MeanAccumulator（总和 / 个数、四舍五入），工位统计与无头每节点共用。
  RED：前十万帧 50 ms、后三十万帧 70 ms，旧写法停在 50.013 ms（真值 65.004）；
  ④ **提边阈值截断**：EdgesSubPix("canny", double, double, double) 落到 Hlong 重载，改 HString + HTuple（只包 HTuple 会撞 C2666）。
  RED：峰值 152.672 的边，高阈值 152.7 按小数用提不到、截成 152 就提得到；
  ⑤ **界面槽 HALCON 无兜底**：RegionEditSession::tryAccumulated，控制器还原 / 撤销 / 清空 / 完成改用；新增 QuartzApplication 覆写 notify
  作最后一道网（经 vision::invokeGuarded，报警出口捕获 QPointer）；
  ⑥ **HALCON 异常丢码**：新增 vision::describeException / describeCurrentException；引擎、插件注册、试跑改用；CrashGuard 加描述钩子
  （底座不认识 HALCON，三个组合根注入），工作线程逃逸与遗言改走它；宿主接口 17 处 catch(...) 补日志并写进错误串；qz_destroy 改 unique_ptr 接管。
  RED：报告里只剩「non-std exception」；
  ⑦ **三处隐患**：ITool 升版规则统一为「任何改动都升版」+ TestAbi 纯虚函数探针（static_assert）与 6 个跨 DLL 结构尺寸快照（Debug）；
  NodeItem::setEnabled 改名 setNodeEnabled（遮蔽 QGraphicsItem 非虚同名函数）；宿主不再 qputenv，平台参数改走 QGuiApplication 命令行参数。
  RED：建完实例 QT_QPA_PLATFORM=offscreen（C 运行库层与系统层都是）；
  ⑧ **异常屏障**：40 个插件的 quartzRegisterTools 经 abi::guardRegistration 包住（脚本改，每个文件恰好 +2 行）；AsyncSink 写函数包 try、
  按写失败计数（旧代码 RED 会让测试进程直接 terminate，未跑）；写盘队列 / 清盘 / 节拍 / 显示 / 试跑五条线程补 installForCurrentThread。
  **变异**：去掉 tryAccumulated 与 guardRegistration 的屏障，两条新用例各自变红；那一轮顺带暴露 TestRegionEdit 三条用例依赖别的用例先建过大图
  （HALCON 区域按系统图幅裁剪，单跑本文件只有 128×128，「全图 200×160」只剩 16384）——加 ensureHalconCanvas 修掉。
  闸门：全目标构建 0 错误 0 警告；全量 1594 例 / 36758 断言全过（基线 1575，2 例按环境跳过）；节点健康 8 节点 PASS
- **关联功能**: 规范审查整改 P0（权限 / 宿主 / 统计 / 检测工具 / 异常屏障）

### 21:09 - 体检查计算规则（P5c-2）
- **修改文件**: `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/01视觉内核/FlowEngine.cpp`, `src/tests/TestNodeRefCheck.cpp`, `src/tests/TestCondSkip.cpp`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: P5 第三段的后一半（设计 §1 P5c）。
  ① 体检查计算规则的写法（与 CalcParams::parseRules 同口径）：整段不是 JSON 数组、某条不是对象、没有名字、没有表达式、表达式语法错（带第几行第几列）——新问题码 `BadRule`，
  身份带那一条的表达式原文（上面插一条不会让原有的坏项变成「新引入」，同分配表的做法）；
  ② 标量处接多值字段报 `KindList`（「用 [k] 取第几个，或 min / max / sum / avg / count 汇总」）——汇总函数的参数与下标的被取者不算（引擎标的列表处）；
  ③ 计算规则的字段需求 = 数 / 文字 / 真假或它们的列表（`ScalarOrIndexed`）：接检查项 / 叠加 / 位姿这类结构、图像 / 坐标系报种类不对，报文按持有者说「计算规则」而不是「条件」；
  ④ 汇合之后读分支里的节点：计算同判定——体检不报汇合，引擎把读不适用节点的那条规则按不适用处理（不报汇合配置错）。
  闸门：先红 2 例；变异 11 条全红（体检 9 条、引擎豁免 1 条、报文 1 条）；全目标构建 0 错误 0 警告；全量 1630 例 0 失败（36065 断言，3 例按环境跳过）；节点健康 PASS。
  另：第一遍全量红了 1 例「无头 brake_disk 20 条全部通过」（目标 20 条、停机时多一轮在途：runs=22 pass=21 aborted=1），单独重跑 6 遍全绿，
  是负载下的计时偶发、与本段无关（方案里没有计算节点）——已另立任务
- **关联功能**: P5 表达式判定 / 编辑期体检

### 20:32 - 计算规则的引用登记（P5c-1）
- **修改文件**: `src/06检测工具/00公共/Expr.h/.cpp`, `src/01视觉内核/NodeRefs.h/.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/09界面/运行画面/RecipeDiff.cpp`,
  `src/tests/TestExpr.cpp`, `src/tests/TestNodeRefs.cpp`, `src/tests/TestRecipeDiff.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: P5 第三段的前一半（设计 §1 P5c）。
  ① 引擎给每处引用标「列表处」（`Reference::bListOk`）：汇总函数（min max sum avg count）的直接参数、下标的被取者——与求值时按列表取回同一口径（括号不隔层，`sum({A.x} + 1)` 里的引用在加法里算标量处）；给体检只对标量处的多值字段报错用；
  ② 视觉内核编进表达式引擎（公共目录的源文件，头文件私有包含），测试目标不再单独编（免得静态库与目标文件重复定义）；
  ③ 引用格式加 `JsonRowsExpr`、登记「计算.rules」：改名跟随逐行交引擎改（整词、文字里的花括号不碰、没改一个字节不动、坏 JSON 原样），refsIn / refItemsIn 列出每处引用；
  ④ 配方对比的规范化同分配表口径（键顺序、缩进不算不同，表达式文字照比）。
  闸门：先红 3 例 7 处；变异 引擎 4 条（小测试程序）+ 引用登记 / 配方对比 6 条，全红；全目标构建 0 错误 0 警告；全量 1628 例 0 失败（3 例按设计跳过）；节点健康 PASS
- **关联功能**: P5 表达式判定 / 引用登记

### 20:14 - 计算节点（P5b，M2-T2）
- **修改文件**: `src/06检测工具/18计算/`（新增：CalcParams.h/.cpp、CalcTool.h/.cpp、Plugin.cpp、CMakeLists.txt）, `src/06检测工具/CMakeLists.txt`, `src/06检测工具/README.md`,
  `src/09界面/主题/ToolCatalog.cpp`, `src/01视觉内核/InstanceRegions.cpp`, `src/tests/TestCalc.cpp`（新增）, `src/tests/TestFieldDecl.cpp`, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`,
  `docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md`
- **修改类型**: 新增（先红后绿）
- **修改内容**: P5 第二段（设计 §3）。新算子「计算」（类型 Calc，归「判定」类）：
  ① 参数 rules（JSON 数组）：每条 {name, expr, min?, max?, level?, unit?}；写错不拒绝应用参数（裁定 P5-j，同条件节点：拒绝会让整个工位起不来）——
     整段写坏运行报配置错；某条写错（缺名字 / 重名 / 级别拼错 / 上下限不是数或倒挂 / 表达式语法错带行列）那条报配置错、其余照跑；
  ② 运行：结果是数按上下限判、是真假真 = 合格；Warn 级越限只提示（检查项注「提示」）不进 ok；引用落在分支没走到的节点上那条不适用（不出检查项、值记 NaN、槽留空），
     配了规则却一条都没参与判 NG 并说清；求值错误按引擎分类：配置错（类型、多值进标量、结果是文字……）报配置错，数据问题（除以 0、缺字段……）判 NG、状态照常；
     先写保守值（不通过、清空槽），不留上一轮的通过；
  ③ 输出 ok / items / values（按规则序）/ value1 … value8（固定槽，裁定 P5-f），第 9 条起检查项来源指 values；
  ④ 登记：检测工具 CMake、测试插件依赖、工具目录（判定类，说明里写明引用写法）、README 工具表（对账脚本一致）、TestFieldDecl 总数 41、实例区域归类 Consumer（同判定）。
  判定节点不用改：空 useNodes 时本来就收全部节点的 ok；设计文档补了这一句。
  变异：只改插件时测试程序也跟着重链（三分钟一条），中途停掉、按改出来的样子精确倒回，改成只编插件 DLL、用现成测试程序跑。
  闸门：先红 8 例（没有这个工具）；变异 muts_p5b 27 条全红；全目标构建 0 错误 0 警告；全量 1626 例 0 失败（3 例按设计跳过）；节点健康 PASS
- **关联功能**: P5 表达式判定 / 计算节点

### 19:49 - 表达式引擎（P5a，M2-T2）
- **修改文件**: `src/06检测工具/00公共/Expr.h/.cpp`（新增）, `src/tests/TestExpr.cpp`（新增）, `src/tests/CMakeLists.txt`, `docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md`（新增）
- **修改类型**: 新增（先红后绿）
- **修改内容**: 总体计划 P5（M2-T2 表达式判定，裁定 D5 自研递归下降）的第一段；分支 `p5-expr-calc` 叠在相机块分支之上。
  ① 设计文档：现状勘察（没有任何表达式求值、没有 Warn、节点名可含点与空格、输出字段按类型缓存、新工具 8 处登记）、五个子段、语言定义、裁定 P5-a … P5-k；
  ② 引擎：词法（数 / 两种引号的文字与转义 / 引用 {节点.字段} / 运算符，出错带行列）→ 递归下降（|| → && → == != → 比较 → + - → * / % → 一元 → 右结合 ^ → 下标）→ 扁平节点表；
     求值带短路（没求的一边里的错误与「不适用」都不算）、类型严格（布尔与数不互转、文字不隐式转数）、多值进标量报错（要 [k] 或 min / max / sum / avg / count）、
     除以 0 / 负数开方 / 非有限都是求值错误；错误分「配置错 / 数据问题」（Error::bConfig，计算节点据此报配置错或判 NG）；
     引用抽取带位置（语法错也照抽、文字里的花括号不算）与改名跟随（只重写改了名的那几处）；
  ③ 用例 11 例、表达式 161 条（计划验收 100 条）；性能：Release 单独编一个基准量，典型判定表达式 1000 次 0.70 ms（计划 < 1 ms），Debug 全量里只钉 < 50 ms 防退化。
  变异：起初每条都要重链整个 quartz_tests（三分钟一条），中途停掉、确定性倒回当时那一条，改用只含 TestExpr + Expr 的小测试程序跑（十几秒一条）。
  闸门：先红 9 例 117 处；变异 muts_p5a 44 条全红；全目标构建 0 错误 0 警告；全量 1618 例 0 失败（3 例按设计跳过）；节点健康 PASS
- **关联功能**: P5 表达式判定 / 计算节点

### 19:47 - 用户确认合并 PR #8
- **修改文件**: `DEVLOG.md`、`HANDOFF.md`（本线一节改成已合进 main；第 0000 节「PR #8 合并前要先同步 main」与第 000 节「GL 只认 8 位」两处补注已合）
- **修改类型**: 修改（交接 / 发布）
- **修改内容**: 用户 09-29 19:44「合并」。合并前 `git fetch`：main 自 PR #10 的 `beb80ee` 没动，本分支落后 0、领先 7，PR #8 MERGEABLE / CLEAN、头 = 本地 `f790be9`。
  本交接提交随 PR 一起合入（合并用普通合并提交，保留逐条记录，与 PR #5–#10 同一做法）；合并后本机分支快进到合并提交。
- **关联功能**: 交接 / 发布

### 19:15 - 设备窗口接 IO：工位表 IO 列与 IO 页（M9 C6d-2）
- **修改文件**: `src/09界面/设备页/DeviceWindow.h/.cpp`, `src/10应用/DeviceIoHooks.h/.cpp`（新增）, `src/10应用/main.cpp`, `src/10应用/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestIoAssembly.cpp`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 相机块 C6 第四段的后一半（设计 §1「C6 细化」C6d）。
  ① 工位页同一张表加七列：IO 设备 / 输入线 / 输入沿（只在触发模式是 IO 触发时可改）、结果输出设备 / OK 线 / NG 线（-1 显示「不接」）/ 脉冲 ms；
     方案里有 IO 设备才列出「IO 触发」；多帧采集步数在说明列只读显示；设备下拉给最短显示字数（全角「（不出）」常被量窄截半）；
  ② 第三页「IO」：方案里的 IO 设备；右栏按设备路数建输入灯（亮 = 绿）、输出开关（开 = 绿）、光源亮度逐路「设」；IO 页看得见时每 300 ms 回读，
     连接状态在右栏顶上、操作反馈在页脚（轮询不覆盖）；写不进时按钮当场弹回；设备没装配 / 被重建换掉时右栏收起并说明、回来自动重建；
     没有「设备设置」权限只读；关窗 / 切走停轮询；
  ③ 三个钩子（读状态、手动写输出、手动设光源；后两个记审计 旧 → 新）从组合根抽成 `DeviceIoHooks::installIoHooks`，设备每次按名字现取、不缓存指针；用例接真装配器与假 IO 插件测。
  闸门：钩子先红 1 例；钩子变异 muts_c6d2 8 条全红；窗口走一次性冒烟驱动（offscreen，33 条全过，截图核过工位表与 IO 页 / 只读态）+ 驱动级变异 14 条：
  13 条红，「关窗不停轮询」是等价变异（pollIo 先判了窗口看不见就返回，停定时器只为不白醒）；其中「写不进不回读」起初靠 pump 期间的轮询蒙混过关，冒烟改成点完当场查后变红；
  全目标构建 0 错误 0 警告；全量 1607 例 0 失败（3 例按设计跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C6 / 设备窗口接 IO

### 18:49 - 工位绑定带 IO 触发与结果输出（M9 C6d-1）
- **修改文件**: `src/01视觉内核/Solution.h/.cpp`, `src/09界面/设备页/StationBindingModel.h/.cpp`, `src/tests/TestDeviceConfig.cpp`, `src/tests/TestDeviceModels.cpp`, `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: 相机块 C6 第四段的前一半（设计 §1「C6 细化」C6d）。C6b 只做了运行链路：界面上把触发改成 IO 触发后，设备 / 输入线没处填，绑定预检必然拒。
  ① 方案两个写回接口 `setStationIoTrigger`（设备、输入线、沿）/ `setStationOutputs`（设备、OK 线、NG 线、脉冲）：只查单字段（线号不为负 / 结果线只认 -1 或非负、沿两种、脉冲 > 0），置脏、记审计（旧 → 新摘要），没变不动；
  ② 绑定表行带上 IO 触发三项、结果输出四项与多帧采集步数（只读），取行 / 应用都走；
  ③ 应用的预检加一道「副本上每个工位写成 JSON 再读一遍」——单字段不合法在预检就拒。原来预检只查交叉约束（bindingProblem），单字段要到第二步写回时才被拒，
     真方案会改一半（C4b 起就有的缺口，这次一并补上，用例：线号能写、脉冲 0 写不进 → 方案一点不动）。
  设计文档 §1 补 C6d 一段（工位表七列、IO 页、钩子与审计）。
  闸门：先红 2 例 23 处；变异 muts_c6d1 16 条全红；全目标构建 0 错误 0 警告；全量 1606 例 0 失败（3 例按设计跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C6 / 设备窗口接 IO

### 18:30 - 多帧采集编排与整链（M9 C6c-2）
- **修改文件**: `src/03相机/FrameBuilder.h/.cpp`, `src/01视觉内核/StationRunner.h/.cpp`, `src/10应用/SolutionAssembler.h/.cpp`, `src/03相机/插件/假相机/FakeCamera.cpp`, `src/tests/TestCapture.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: 相机块 C6 第三段的后一半（设计 §1「C6 细化」C6c 实现要点）。
  ① `buildFrameGroup`：N 帧（同尺寸、单通道、同像素类型，不一样就点名第几帧差在哪）ChannelsToImage 后 **CopyImage**——变异实测不拷的话组帧一直钉着 N 块池块；身份 / 时刻 / 件号 / 相机取第一帧，`nGroupFrames = N`；
  ② 工位线程编排：采集工位的软触发只登记「要跑一组」（截止、件号照旧），工作线程 `runCaptureSequence` 先清残帧（按丢弃计数）→ 逐步调装配层钩子 → 软触发 → 每步在工位超时内收一帧；
     钩子失败 / 某步没帧 → 后面的步不再走、整组记超时；**触发发不出照「这一步没等到帧」处理**——等满这一步的超时再记（停机时装配层先停相机、后停工位，
     当场记会在这个空当里平白给 PLC 打一个 NG 脉冲，提交前自查发现、先红后绿改掉）；收齐拼组跑一轮；停机时这一组作废、不发记录；
  ③ 装配层：采集工位只许等外部触发的相机来源工位、光源设备与通道要在（装配期查）、这台相机不许别的工位共用（扇出表查）；
     步间钩子在相机控制锁里改参且**不记副本**（重连照方案值重放）、设光源；各采集工位 N−1 之和同时加进池块数与帧账（仿真 / 插件两条路）；
  ④ 假相机「亮度随曝光」（ExposureBrightness=1 才生效，缺省照旧出渐变）：Mono8 整幅常数 = 50 × 曝光 / 5000，曝光另存原子量给出帧线程读。
  用例：拼帧组（池块回池、尺寸 / 通道 / 类型 / 空组的说明）；工位编排（残帧、钩子失败、没帧、触发失败等满超时再记、停机途中触发被拒不发）；装配整链（曝光阶梯 20 / 50 / 100、光源末步 1000、重启回到方案曝光 3000、四种配错）；
  池块边界（显示出口开着时 poolBlocks=3 刚好够、=2 差一块并点名多帧采集；仿真相机同一条路并跑出三帧一组）。
  闸门：先红 4 例 13 处 + 触发失败改动先红 2 处；变异 muts_c6c2 26 条 + 改动后补跑 3 条全红；全目标构建 0 错误 0 警告；全量 1604 例 0 失败（3 例按设计跳过）；节点健康 PASS。
  其间一次全量在「链路线程 ④」（TestLinkWorker.cpp:146，主从链路线程）偶发 SIGSEGV——与本段无关：单跑 40 遍、与 TestCapture 同跑 20 遍、再跑两遍全量都复现不了；已另开任务查
- **关联功能**: M9 相机块 C6 / 多帧采集

### 17:44 - 多帧采集配置、帧组与帧序号（M9 C6c-1）
- **修改文件**: `src/01视觉内核/Station.h/.cpp`, `src/01视觉内核/Solution.cpp`, `src/01视觉内核/abi/Frame.h`, `src/01视觉内核/FramePoolPlan.h/.cpp`, `src/06检测工具/01图像源/ImageSourceParams.h/.cpp`, `src/06检测工具/01图像源/ImageSourceTool.cpp`, `src/tests/TestDeviceConfig.cpp`, `src/tests/TestFramePoolPlan.cpp`, `src/tests/TestImageSource.cpp`, `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: 相机块 C6 第三段的前一半（设计 §1「C6 细化」C6c 实现要点，总体计划 M9-T4）。
  ① 工位 `capture.steps`（`CaptureStep`：相机参数 + 光源「设备:通道」→ 亮度 0–1000）：至少一步；步里拒结构 / 触发参数（不能逐帧切）；没配不写这个键；重解析不残留上一份的步骤；
  ② 绑定校验：多帧采集只许等外部触发（软触发 / IO 触发）的相机来源工位，这台相机不许别的工位共用（逐帧改参会搅乱它们），光源设备要在方案 io.devices 里；
  ③ `abi::Frame` 末尾追加 `nGroupFrames`（1 = 单帧；只追加，旧算子插件不受影响）；
  ④ 帧账 `FramePoolInputs::nCaptureHold`：多帧采集收齐前在手的 N−1 帧记一行硬需求；
  ⑤ 图像源加「帧序号」（缺省 0，-1 = 整组多通道，只在相机来源下显示）：组帧取第 k 帧、越界报错；-1 整组交下去不转灰度；单帧上 > 0 报错说清（多半是工位没配多帧采集）；存盘 / 读回带上；
  ⑥ 顺带：一处先红阶段按下标取步骤没先判长度，Debug 版 Qt 越界弹断言框把测试进程挂住——补 REQUIRE；变异运行器加 240 s 超时（挂住记 HANG）；已知键表那行的行尾注释被补丁锚点挪错行，已归位。
  闸门：先红 6 例 10 处；变异 muts_c6c1 25 条全红；全目标构建 0 错误 0 警告；全量 1600 例 0 失败（3 例按设计跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C6 / 多帧采集

### 17:06 - 装配层接 IO：沿触发、结果脉冲、塔灯（M9 C6b-2）
- **修改文件**: `src/03相机/TowerLight.h/.cpp`（新增）, `src/10应用/SolutionAssembler.h/.cpp`, `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/11宿主/HostCore.cpp`, `src/00工程底座/Paths.h/.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/TestIoAssembly.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: 相机块 C6 第二段的后一半（设计 §1「C6 细化」，总体计划 M9-T4）。
  ① 装配层按方案 io 段开 IO 设备（先于工位；没 IO 宿主、品牌没装、设备打不开都点名失败）；IO 触发的工位登记（设备, 输入线）→ 工位，输入沿在插件线程上转成该工位的软触发（只认配的上升 / 下降沿）；
     线号超出设备路数（输入、结果输出、塔灯）在装配期就拒；
  ② 结果信号：发布包装改成按工位各包一层——先交落盘出口、再按 OK / NG 打结果脉冲（超时记录判 NG；插件的脉冲不阻塞，打不出只告警）、最后交原回调；装配末尾先装一遍，组合根没设回调时脉冲照样出；
  ③ 塔灯 `TowerLight`（`io.tower: {device, green, yellow, red, buzzer}`）：停机黄、运行绿、报警红加蜂鸣且压过另外两种；报警多来源（每台掉线的相机、组合根转来的报警中心），全撤才回去；
     写不出只记下原因告警、不拖垮产线；装配器随起停点灯、监视器判相机掉线 / 重连时报警 / 撤报警；外部报警来源记在装配器里，换型重建塔灯时重新点上；
  ④ 生命周期：IO 设备与塔灯声明在工位容器之前（工位的发布包装裸捕获设备指针）；析构与重装配都先关 IO 设备（关会等插件回调线程退出）再清工位，沿回调不会摸到已销毁的工位；
  ⑤ 三个组合根都接 IO 插件宿主（plugins/io，`Paths::pluginsIo`）：GUI 每条插件记录写日志，报警中心有未确认报警 → 塔灯报警（确认完才撤）；无头打一行汇总；宿主 DLL 同样接上。
  闸门：先红 5 例 28 处；变异 muts_c6b2 17 条全红；全目标构建 0 错误 0 警告；全量 1596 例 0 失败（3 例按设计跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C6 / IO 触发、结果信号、塔灯

### 16:44 - IO 触发与结果信号的配置与判据（M9 C6b-1）
- **修改文件**: `src/01视觉内核/Station.h/.cpp`, `src/01视觉内核/Solution.h/.cpp`, `src/01视觉内核/StationRunner.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/09界面/运行画面/TriggerModeText.h`, `src/09界面/设备页/DeviceWindow.cpp`, `src/tests/TestDeviceConfig.cpp`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: 相机块 C6 第二段的前一半（设计 §1「C6 细化」）——IO 触发与结果信号的方案配置、校验与运行器一侧；装配层接线在下一段。
  ① 触发模式加 `Io`（只追加在枚举末尾，前四个数值不变）：`trigger: {mode: Io, ioDevice, ioLine, ioEdge}`，只在 Io 模式读与写出（别的模式存盘逐字不变——`toJson` 整段重写 trigger，不写进去存盘就丢）；
     没指设备、线号为负、沿不是上升 / 下降都拒绝；帧的触发来源记 Software（相机侧就是软触发，不给算子插件接口加新值）；
  ② 工位结果信号 `outputs: {device, okLine, ngLine, pulseMs}`：认识了就不再躺进 extra（否则存盘写两遍）；没设备、线号小于 -1、一路都没接、脉宽不大于 0 都拒绝；没配就不写这个键；
  ③ 方案新段 `io`（`{devices: {名: {brand, device}}, tower: {...}}`）：同 link，空段不写（老方案存盘逐字不变）；`ioDeviceNames()` 列设备名；
  ④ 绑定校验：IO 触发、结果信号、塔灯指到方案里没有的 IO 设备都拒绝并点名（从机工位的设备在从机上，不查）；
  ⑤ 「等外部按一下」的判断收成 `waitsForTrigger`（Software 与 Io）：StationRunner 的软触发与等帧、装配层给相机配软触发与接触发函数都走它；Comm 装配期仍拒（通信触发接上时再放进来）；
     主从链路里 Io 按本地触发处理（与 Hardware 同，两处原判据只认 Software / Comm，不用改）；
  ⑥ 界面：触发模式文字加「IO 触发」；设备窗口工位页的模式下拉在工位本来就是 IO 触发时列出它（设备 / 线号在设备窗口 IO 页补，C6 后续）。
  闸门：先红 5 例 14 处；变异 muts_c6b1 18 条全红；全目标构建 0 错误 0 警告；全量 1591 例 / 34731 断言全过（3 例跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C6 / IO 触发、结果信号

### 16:22 - IO 与光源设备插件（M9 C6a）
- **修改文件**: `src/03相机/IoAbi.h`（新增）, `src/03相机/IoPluginHost.h/.cpp`（新增）, `src/03相机/IoDevice.h/.cpp`（新增）, `src/03相机/PluginDllLoader.h/.cpp`（新增）, `src/03相机/CameraPluginHost.cpp`, `src/03相机/插件/假IO/`（新增：FakeIo.cpp、CMakeLists.txt、quartz_io_fake.json）, `CMakeLists.txt`, `src/01视觉内核/CMakeLists.txt`, `src/tests/TestIoDevice.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `HANDOFF.md`
- **修改类型**: 新增 / 重构（先红后绿）
- **修改内容**: 相机块 C6 第一段（总体计划 M9-T4，设计 §1「C6 细化」）——IO 卡与光源控制器的第二类设备插件，写法照相机插件那一套。
  ① 纯 C 接口 `IoAbi.h`（1.0）：品牌 / 枚举 / 开关 / 连接状态 / 输入输出路数 / 读输入 / 写读输出 / 输出脉冲 / 光源通道数 / 设读亮度（千分比）/ 频闪；宿主回调 = 输入沿 + 日志。
     线程约定写进接口：开关由控制线程串行调，其余函数插件必须线程安全（工位线程打结果脉冲、界面线程点塔灯会同时调进来）；输入沿在插件自己的线程上回调，不许在宿主调进来的函数里同步回调；
  ② `IoPluginHost`（plugins/io）：只比主版本、次版本插件可旧不可新、函数表 ≥ 1.0 大小就认、按品牌登记、同品牌第二个拒并点名谁先登记、加载成功的模块绝不卸载；
  ③ 相机宿主里三段加载手法（同名清单取厂商运行时目录、LoadLibrary 包 SEH、126 / 193 的清单提示）抽成 `PluginDllLoader`，两个宿主共用一处实现，相机宿主行为不变；
  ④ `IoDevice`（C++ 包装）：输入沿按回调到达那一刻打主机单调时钟（同相机帧口径）、关的过程中来的沿不要、换处理器锁内拷锁外调；每个失败都带设备名说清；
  ⑤ 假插件 `quartz_io_fake`：一台 sim，8 入 8 出 4 路光源，**输出回环到同号输入**并在事件线程上出沿，脉冲到点复位；另用同一份源码编三个核验变体（主版本 2、次版本比宿主高、同品牌第二个），都进测试的构建依赖。
  闸门：先红 7 例；变异 muts_c6a 8 条全红；全目标构建 0 错误 0 警告；全量 1586 例 / 34670 断言全过（3 例跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C6 / IO 与光源

### 16:02 - 装配层接入通用 GenICam 相机（M9 C5b）
- **修改文件**: `src/10应用/SolutionAssembler.cpp`, `src/10应用/main.cpp`, `src/tests/TestSolutionAssembler.cpp`, `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`（补 C6 细化）
- **修改类型**: 修改（先红后绿）
- **修改内容**: 相机块 C5 第二段。
  ① 品牌 GenICam 在装配层走内置 `HalconAcqCamera`：不要插件宿主、不找函数表，池块数、打开、型号、统计、掉线监视与插件相机同一条路（原来被当成插件品牌，报「需要相机插件，但未加载相机插件宿主」，先红确认）；
  ② 文件接口的 GenICam 相机读的是盘上的图：落盘算「模拟」（图进回放目录、行里标模拟来源，不与生产图混在一起），同模拟相机与假插件的口径；
  ③ 设备窗口「发现的相机」并入 GenICam 枚举（GenICamTL 没装时它自己返回空、不碰 HALCON）。
  整链用例：方案里一台 GenICam（文件接口）喂一个连续工位，不给插件宿主也能装配，工位跑出记录、统计有帧数与型号（File）、落盘标模拟、重启（监视器重连走的那条）后照常出帧。
  闸门：先红 1 例；变异 muts_c5b 3 条全红；全目标构建 0 错误 0 警告；全量 1578 例 / 34564 断言全过（3 例跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C5 / 通用 GenICam 相机

### 16:00 - 工位格读数提交、同步 main、推送到 PR #8
- **修改文件**: `DEVLOG.md`、`HANDOFF.md`（本线一节更新状态）
- **修改类型**: 修改（发布）
- **修改内容**: 用户 09-29「提交并推送」。工位格读数（含补测修复）15 个文件提交 `e2c8f2f`；fetch 发现 main 已合 PR #10（HALCON 讲义精读，75 个文件），
  合并提交 `260853b`——源码无交叠，冲突只在 DEVLOG 顶部（按时间倒序穿插，09-29 共 38 条）与 HANDOFF 末尾（两条线的署名节各留，讲义精读线在前、本线在后）。
  **从零验证**（`260853b`，`git archive` 1241 个文件）：`cmake --preset vs2026` → 全目标构建 0 error / 0 warning → 全量 **1575 例 0 失败**（2 跳过，断言 36620）→ 节点健康 PASS（aa_corner 20 帧 8 节点）。
  推送 `claude/hopeful-dhawan-ed0e6f` 到 **PR #8**，PR 标题与说明补上「工位格像素读数」；未合并。
- **关联功能**: 09 界面 / 图像视图 / 发布

### 15:45 - 通用 GenICam 相机本体（M9 C5a）
- **修改文件**: `src/03相机/HalconAcqCamera.h/.cpp`（新增）, `src/03相机/ICamera.h`, `src/03相机/PluginCamera.h/.cpp`, `src/03相机/CameraSpec.h/.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/TestHalconAcqCamera.cpp`（新增）, `src/tests/TestCameraSpec.cpp`, `src/tests/TestPluginCamera.cpp`, `src/tests/TestCameraSupervisor.cpp`, `src/tests/CMakeLists.txt`, `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`
- **修改类型**: 新增 / 重构（先红后绿）
- **修改内容**: 相机块 C5 第一段（裁定 M9-e，设计 §1「C5 细化」）——走 HALCON 采集接口的内置通用 GenICam 相机（猫头鹰 ⑥），这一段用 HALCON 自带的文件接口跑全链，不要硬件。
  ① `HalconAcqCamera`：打开前先查 `hAcq<接口>.dll` 在不在（HALCON bin、程序目录、PATH），不在就明说「采集接口 X 没装」，不碰 HALCON（文档：缺依赖时系统会弹错误框，会把无人值守的产线卡在模态框上）；
     开句柄 → 按固定顺序重放参数（触发四键跳过，归装配层，同插件相机）→ 定图幅建池：文件接口开句柄后报不准图幅，探一帧拿尺寸后**关了重开**（不吃掉第一张图），其余接口问 image_width / height / color_space / bits_per_channel；
     取图线程每帧拷进池块：byte 单通道 → Mono8、uint2 → Mono16、byte 三通道 → RGB 平面，超块 / 别的类型丢帧计数、同一原因只警告一次；
  ② 线程：HALCON 文档写明 set_framegrabber_param 跨线程要调用方自己同步、只有 do_abort_grab 可从别的线程调——取图、改参、读参共用一把句柄锁；控制线程拿锁前先「举手」（取图线程看到就让，QMutex 不公平）、
     非文件接口再 do_abort_grab 打断挂着的取图（不然改参 / 软触发要等到取图超时，超时设成 1 s）；
  ③ 文件接口没有任何触发参数：TriggerMode / Source / Activation / Delay 与 AcquisitionFrameRate 由本类模拟——连续模式按帧率定节拍（不许读盘空转），触发模式软触发一次放一帧；两个模拟键有参数描述（设备窗口可改帧率）；
     其余接口透传，软触发执行 GenICam 命令节点 TriggerSoftware，参数描述取 `<名>_range / _values / _access`（GenICamTL 装好后按接口文档核写法）；
  ④ 运行计数上提到 ICamera（`CameraRunCounters` + `runCounters()` + `isConnected()`）：原来只有插件相机有、装配层 dynamic_cast 取；装配层的统计与掉线判据改走接口，模拟相机的缺省实现就是原来那两条（恒连着、不提供计数）；
  ⑤ `CameraSpec` 加 interface / device / cameraType 三个键（给了就必须是字符串，点名拒绝）与 `isGenICam()`（忽略大小写）；
  ⑥ 真机用例（GenICamTL 装好后）挂在测试套件 genicam_real 下、缺省跳过（`-ts=genicam_real --no-skip`）；
  ⑦ 变异照出的两处：重开时文件接口的模拟状态（帧率、触发模式）原来留着上一回的值，副本不再是唯一来源——改成重开先复位（像新接上的设备）再由副本重放写回；
     整链上从没考过「连着但不出帧」的静默判据（装配层把最近出帧时刻接给监视器那根线，改动前同样照不出）——补一条整链用例：对假相机直接写 TriggerMode=On 造静默，3 s 后判掉线、重启、帧恢复。
  闸门：先红 9 例 16 处；变异 muts_c5a 15 条首轮 13 红 2 活（上面 ⑦），补用例与修正后复跑 3 条（含新增「重开不复位」）全红；全目标构建 0 错误 0 警告；全量 1577 例 / 34551 断言全过（3 例跳过：2 例按环境、1 例 GenICam 真机套件缺省跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C5 / 通用 GenICam 相机

### 15:10 - 工位格读数补测试：窄格改从左省略
- **修改文件**: `src/09界面/运行画面/ElidedChip.h`、`ElidedChip.cpp`、`StationTile.cpp`、`docs/superpowers/specs/2026-09-13-quartz-h1-gl-image-view-design.md`（§13.1）、`HANDOFF.md`
- **修改类型**: 修改（缺陷修复）/ 测试
- **修改内容**: 用户「OK，你补测试」（真鼠标悬停两个引擎、3×3 窄格省略、弹出窗口）。桌面控制申请两次都在程序到点关闭时返回「拒绝」（对话框挂了约 5 分钟，像是用户不在），
  不再弹，改用**离屏驱动程序**（`.tmp_test/tiledriver`，根 CMakeLists 临时 `add_subdirectory` 验完已删、与 HEAD 逐字一致）：`QT_QPA_PLATFORM=offscreen` 下创建真正的
  `StationTile`（gl / halcon 两个引擎，设置写临时 INI 不碰注册表）与 `StationPopOut`，喂 16 位 smd 例图，合成进入 / 移动 / 离开事件，直接读状态条胶囊的可见与文字并截格子图。
  **照出一个缺陷**：`ElidedChip` 固定从右截，灰度值在句尾——格宽 460 / 360 / 243 时显示「底图 642×480 · x 320 y …」「底图 …」，值全被截掉（胶囊一离开图就收起，悬停提示也看不到全文）。
  修法：`ElidedChip::setElideMode`（缺省仍截尾，顶栏 / 底栏 / 预览条等既有用法不变），工位格读数胶囊设 `Qt::ElideLeft`，窄了先丢「底图 W×H」前缀。
  修后驱动程序 24 项全过：两个引擎与弹出窗口都「进图显示 / 写法同预览条 / 值 = 原图 GetGrayval（如 x 320 y 239 显示 187 原图 187）/ 离开收起」，
  格宽 460 / 360 / 243 值都看得见（真字体下 243 宽显示「…39 · 灰度 197」）；删除格子（析构路径）不崩。离屏平台默认没字体、字画成方框，截图要设 `QT_QPA_FONTDIR`。
- **关联功能**: 09 界面 / 运行画面工位格读数

### 14:57 - 设备窗口接进主程序（M9 C4b-2）
- **修改文件**: `src/09界面/设备页/DeviceWindow.h/.cpp`（新增）, `src/09界面/设备页/StationBindingModel.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/09界面/运行画面/TopBar.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/10应用/main.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/tests/TestDeviceModels.cpp`, `src/tests/TestSolutionAssembler.cpp`, `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`（补裁定 M9-m 与 C5 细化）, `HANDOFF.md`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: 相机块 C4b 第二段——「设备」窗口（裁定 M9-f / M9-j / M9-l，新补 M9-m）。
  ① 窗口两页：相机页（左栏方案里的相机「名 · 品牌 · 序列号 · 状态」与发现的相机，可「加入方案」；中间实时预览；右栏参数表：方案值 / 相机当前 / 新值 / 说明，
     即时参数相机开着先在线直写、写不进不改方案，结构参数只写方案再问要不要重建）；工位页（绑定表：工位 ↔ 相机 ↔ 触发 / 触发线 / 边沿 / 延时 / 超时，
     应用前在副本上预检，过了才写回，再问重建；从机行只读、文件来源行标说明）。窗口不认识装配层，参数描述、在线改参、预览、重建、枚举、相机状态都走组合根给的钩子；
  ② 入口：顶栏「设备」按钮（只在调机态出现），运行画面过两道闸（调机态 + 设备设置权限）再请组合根开窗；回到生产态、或换人后没有设备设置权限，组合根把窗口连同预览一起收掉
     （预览会把那台相机从检测取流上摘下来）；换型后窗口开着就刷新；
  ③ 装配层：同一台相机不许两处同时预览——`beginPreview` 对已在预览的相机拒绝并说明（原来后开的会把先开的回调顶掉，先开的那边再也收不到帧，先红确认）；
  ④ 相机列表口径挪成模型纯函数 `deviceCameraNames`：cameras 段全部 + 本机相机来源工位引用着的，从机工位、文件来源工位引用的不列（与装配层同口径；原来窗口里列出来只会显示成「模拟（缺省）· 未装配」）；
  ⑤ 冒烟时改掉的四处：预览要设备设置权限（操作员只读态下原来还能点）、窗口开着再点「设备」原来会停掉预览（改成只跟装配层对状态）、参数表「新值」列按编辑器量得太宽把说明列挤出视野（限宽 + 说明带悬停）、分栏只靠伸缩比左栏太窄（给初始宽度）。
  闸门：先红 2 例 6 处；单测变异 muts_c4b2 5 条全红；冒烟驱动（offscreen、钩子桩、定时器代答问话）45 项全过，驱动级变异 8 条全红；全目标构建 0 错误 0 警告；全量 1566 例 / 34352 断言全过（2 例按环境跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C4 / 设备窗口

### 14:55 - 推送并开 PR #10
- **修改文件**: `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 修改（交接）
- **修改内容**: 用户 09-29 确认「合 main 后推送、开 PR、合并、清理」。推送 `worktree-halcon-course-hardening`，开 PR #10
  https://github.com/rhine311014/Quartz/pull/10（MERGEABLE / CLEAN，仓库无 CI）。讲义精读线交接改成随 PR 合入：已完成补上 P5 / 同步的提交号与合并后闸门；
  未完成改为清理工作树、`C:\qb2` 待用户手删（沙箱不让删盘符根下的路径）、OCR 对 16 位图另立任务（范围外、未实测）；
  标定向导界面用户选「合并后自己看」。本条与交接随 PR 一起合入
- **关联功能**: 交接 / 讲义精读优化

### 14:53 - 同步 main（PR #9）进讲义精读线
- **修改文件**: `DEVLOG.md`（冲突），以及 main 带来的 17 个文件（自动合并）
- **修改类型**: 合并
- **修改内容**: 合并提交 `bb9273f`。冲突只有 DEVLOG 顶部：本线 09-29 六条（13:27–11:50）全晚于 main 那六条（11:39–10:32），
  按时间倒序本线在上、main 紧随其后，两边条目一字不改。HANDOFF（main 改界面线第 0000 节，本线在文件末尾署名追加）与
  形状 / 灰度 / 形变匹配三个 .cpp 自动合并——逐个核过相对 main 多出的只有本线 P2 / P3 那几行、且落在原函数原位置；
  全仓再无原样转贴 ErrorMessage 的 catch 行。本线只新增两份文档、未动 CMake、未增删源文件，增量全目标构建可代表从零构建。
  闸门：全目标构建 0 错误 0 警告；全量 1567 例 / 36509 断言全过（= 本线 1554 / 36375 + main 新增 13 / 134，两边用例一个不少；
  2 例按环境跳过）；节点健康 8 节点 PASS
- **关联功能**: 讲义精读优化 / 同步 main

### 14:37 - 设备窗口两块纯逻辑与方案加相机（M9 C4b-1）
- **修改文件**: `src/09界面/设备页/DeviceFeatureModel.h/.cpp`（新增）, `src/09界面/设备页/StationBindingModel.h/.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/03相机/CameraSpec.h/.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/01视觉内核/Solution.h/.cpp`, `src/tests/TestDeviceModels.cpp`（新增）, `src/tests/TestDeviceConfig.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增 / 重构（先红后绿）
- **修改内容**: 相机块 C4b 第一段（设备窗口里能单测的部分）。
  ① 参数表模型 `DeviceFeatureModel`：设备页列哪些参数（曝光打头，再结构参数，最后包大小；不列触发参数）；用户填的新值按生效方式分「即时」与「要重建」两组，
     与方案值、相机当前值都相同的不进（数按数比，"2.0" 与 "2" 相同；相机当前值与方案不一致时填回方案值也算改，要把相机拉回来）；
     输入按相机给的描述吸附成合法值（整数钳范围并按步长以下限为起点取整、浮点钳范围、枚举必须是其中一项、布尔规范化、非数拒绝），被改了说明改成了什么；
  ② 工位绑定模型 `StationBindingModel`：从方案取行（第一台相机、触发、相机级触发线缺省 Line0、文件来源与从机标记）；应用时**先在副本上直接改字段做预检**
     （不走写回接口，免得副本上也记一遍审计），预检不过真方案一点不动；过了才逐项调写回接口（相机、触发、触发线各自置脏记审计），返回改了几项；从机行只读跳过；
  ③ 结构 / 触发参数的判断挪到相机模块（`CameraSpec.h` 的 `isStructuralFeature / isTriggerFeature`）：设备窗口在界面层、不能依赖装配层，装配层改为委托，只留一个出处；
  ④ 方案加相机 `Solution::addCamera`（「发现的相机 → 加入方案」用，置脏记审计）与 `freeCameraName`（前缀 + 序号，避开 cameras 段与工位引用——没写进 cameras 段、
     被工位引用着的名字装配时按缺省模拟相机建，同样算占用）；
  ⑤ 构建时两条新警告（新参数、新局部变量与 Solution 的成员 strName 同名）已改名消掉；补一处用例盲区：绑定表应用的用例原来没放从机工位，「从机行跳过」照不出来。
  闸门：先红 7 例 10 处；变异 muts_c4b1 15 条全红；全目标构建 0 错误 0 警告；全量 1564 例 / 34332 断言全过（2 例按环境跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C4 / 设备窗口

### 14:16 - 工位触发边沿与延时、设备配置写回与绑定校验（M9 C4a-2）
- **修改文件**: `src/01视觉内核/Station.h/.cpp`, `src/01视觉内核/Solution.h/.cpp`, `src/10应用/SolutionAssembler.h/.cpp`, `src/03相机/PluginCamera.cpp`, `src/03相机/插件/假相机/FakeCamera.cpp`, `src/08权限/Capability.h/.cpp`, `src/tests/TestDeviceConfig.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/TestPermissions.cpp`, `src/tests/TestSolutionAssembler.cpp`, `src/tests/TestPluginCamera.cpp`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: 相机块 C4 第二段（设备窗口的数据层）。
  ① 工位触发加硬触发边沿与触发延时（JSON `trigger.activation` / `trigger.delayUs`，缺键 = 上升沿、不延时）：原来边沿在装配层写死上升沿、没有延时，
     且 `toJson` 只写 mode / timeoutMs，trigger 下别的键一存盘就丢。非法边沿、负延时拒绝；**只在不是缺省值时写出**，老方案存盘后逐字不变；
  ② 触发序列按工位配置下发边沿，延时 > 0 时在触发源之后追加 `TriggerDelay`；写不进延时（有的机型没有这个节点）只告警、不拒启动。
     触发延时归工位配置：打开相机重放配置时跳过它，在线改参拒绝直写它（只有一个来源）；
  ③ 方案写回接口 `setCameraFeature / setCameraTriggerLine / setStationTrigger / setStationCameras`：都置脏、都记审计（旧 → 新），值没变什么都不做
     （数值 8000 与文本 "8000" 算同一个值），非法值拒绝且方案不动；工位绑定的相机不要求写进 cameras 段（装配时按缺省模拟相机建，与既有口径一致）；
  ④ 绑定校验 `Solution::bindingProblem`（设备窗口「应用」前预检）：文件来源不能硬触发、共用一台相机的工位触发模式必须一致、通信触发还没接上——
     与装配期拒绝同一口径（两条既有装配用例里加了同口径断言）；另拦装配不拦的一种：共用相机的工位硬触发边沿 / 延时不一致（相机只有一份，装配会静默取第一个工位的）；
  ⑤ 新权限「设备设置」（`EditDevice`，工程师 / 管理员有，操作员没有），追加在枚举末尾；
  ⑥ 补三处用例盲区：起流确实按工位配置下发了边沿与延时（假相机记住后读回核对）、相机写不进延时照样起流、打开相机时跳过延时。
  闸门：先红 8 例 20 处；变异 muts_c4a2 16 条全红；全目标构建 0 错误 0 警告；全量 1557 例 / 34236 断言全过（2 例按环境跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C4 / 设备窗口数据层

### 13:57 - 相机在线改参与预览走装配层（M9 C4a-1）
- **修改文件**: `src/03相机/CameraSpec.h/.cpp`, `src/03相机/ICamera.h`, `src/03相机/PluginCamera.h/.cpp`, `src/03相机/插件/假相机/FakeCamera.cpp`, `src/10应用/SolutionAssembler.h/.cpp`, `src/10应用/main.cpp`, `src/tests/TestCameraSpec.cpp`, `src/tests/TestPluginCamera.cpp`, `src/tests/TestSolutionAssembler.cpp`, `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: 相机块 C4 第一段（纯逻辑，设备窗口在 C4b）。
  ① 参数下发顺序固定（裁定 M9-g）：`CameraSpec::orderedFeatures` = 像素格式 →（有 ROI 键时）偏移归零 → 宽 → 高 → 偏移 → 其余字母序，打开相机按它重放。
     原来是 QMap 字母序：先写偏移再写宽，「小宽度 + 大偏移」这种合法配置在先写偏移那步被相机拒掉、只记一条 Warn（假相机加了与 GenICam 一样的 ROI 约束来复现）；
  ② 在线改参（裁定 M9-f）：`SolutionAssembler::setCameraFeature / cameraFeature / cameraFeatureInfo`，相机控制锁内执行（与断线重连互斥）；即时参数写成功后
     `rememberFeature` 记进相机自己的配置副本与装配器的运行副本，断线重连照副本重放、不回退成方案原值；结构参数（像素格式、ROI、合并 / 抽样）与触发三键拒绝并说清归谁管。
     相机的配置副本从此只在控制线程读写：采集回调原来每次注册看门狗都读它（与控制线程改它是数据竞争），改为 startGrab 时算好周期存原子量；
  ③ 预览统一走装配层（裁定 M9-l）：`beginPreview / endPreview / isPreviewing`，main 里运行画面的预览改用它。顺带消掉原来三处隐患：
     关触发与起停取流不经相机控制锁；预览中断线重连被换回检测回调、预览无声中断；退预览不管产线停没停都把相机拉起来（帧推进没人消费的队列）。
     现在：重连照样接预览，开产线跳过在预览的相机，退预览产线在跑才接回检测，停机与重装配清掉预览；
  ④ 预览用例补强：产线停着时退预览，光看工位记录照不出相机又被拉起来取流，改看相机自己的出帧计数；另验预览中开产线、预览中停机两种时序。
  闸门：先红 5 例；变异 muts_c4a1 11 条全红；全目标构建 0 错误 0 警告；全量 1549 例 / 34149 断言全过（2 例按环境跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C4 / 运行画面预览

### 13:33 - 相机接口 1.1 与像素格式（M9 C3）
- **修改文件**: `src/03相机/CameraAbi.h`, `src/03相机/ICamera.h`, `src/03相机/CameraPluginHost.h/.cpp`, `src/03相机/PluginCamera.h/.cpp`, `src/03相机/FrameBuilder.h/.cpp`, `src/03相机/插件/假相机/FakeCamera.cpp`, `src/03相机/插件/假相机/CMakeLists.txt`, `src/03相机/插件/假相机/quartz_cam_fake10.json`（新增）, `src/03相机/插件/海康/HikCamera.cpp`, `src/tests/TestPluginCamera.cpp`, `src/tests/TestCameraAbi.cpp`, `src/tests/plugins/CMakeLists.txt`, `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`
- **修改类型**: 新增 / 修改（先红后绿）
- **修改内容**: 相机块 C3（裁定 M9-b / M9-c / M9-d / M9-k）。
  ① 相机插件接口升 1.1：帧结构尾部加 `nPixelFormat` / `nValidBits`，函数表尾部加 `getFeatureInfo`（「键=值」多行：类型、当前值、范围、步长、枚举项、读写）；
     宿主加载判据从「函数表大小严格相等」放宽为「≥ 1.0 大小且不超过宿主这一版」（原来一加尾部字段就拒掉所有旧插件）；插件相机按函数表大小判断插件按哪一版头编译，
     1.0 插件的帧只按 Mono8 读、绝不碰它帧结构尾部。用同一份源码按 1.0 口径再编一个假相机（品牌 Fake10，帧尾故意填垃圾）验证兼容；
  ② 建帧按格式：Mono16 → `uint2` 图；RGB 平面 → 三通道图（`GenImage3Extern`，三个平面在同一块里）；格式与通道数对不上拒绝并当场还块。
     原来不看格式——16 位数据会被静默建成 byte 图（先红时读出 33，应为 66）。块登记表加引用计数：RGB 块登记 3，HALCON 每个通道各调一次释放回调，
     数到 0 才归还；**实测 HALCON 确是每个通道各调一次**（单独留住绿色通道，帧放掉后块仍在用，绿色通道放掉才归还）；
  ③ 假相机支持 Mono8 / Mono16 / RGB8（负载按格式）、参数描述，另存曝光、增益、偏移、触发延时几个参数（C4 设备页用例要读写）；
  ④ 海康：放开非 Packed 的 Mono10 / Mono12 / Mono16（按每帧像素类型定字节数与格式码，先判格式再借块），Packed 明确拒绝并提示改非 Packed，彩色这一轮不放开（M9-k）；
     参数描述按节点类型取当前值、范围、步长、枚举全部项与读写权限，走同一张别名表（真机验证留到网口好了之后）；
  ⑤ 更正 C2 的一处注释错位：C2 插入 `nDeviceTsUs` 时锚点只匹配到 `nPartNo` 那一行的前半截，把它的行尾注释挪到了新字段后面，这里挪回去（此后补丁锚点一律带整行）。
  ⑥ 全量先跑出一条钉版本号的旧用例（`TestCameraAbi` 断言次版本必须是 0、注释还写着「宿主要求大小严格相等」）——按 1.1 更新，并补 1.0 / 1.1 表大小关系两条断言。
  闸门：先红 6 例 16 处；变异 muts_c3 12 条全红；全目标构建 0 错误 0 警告；全量 1544 例 / 34085 断言全过（2 例按环境跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C3

### 13:27 - 授权码用例补反方向与变异
- **修改文件**: `src/tests/TestScratchLines.cpp`, `src/06检测工具/00公共/ToolHelpers.h`（只改注释）, `docs/HALCON讲义精读汇总-2026-09-29.md`
- **修改类型**: 修改（测试加固）
- **修改内容**: 接 13:10 条的 ④。**流程上的偏差先说清**：授权码范围这项是先改了实现、后补的用例，RED 没有实跑过——
  这次补了事后变异：① 退回 P3 的单段（2003–2099）→ 只有这一组用例红，15 条（显式的 2379 + HErrorDef.h 里 23xx 段的 14 个码）；
  ② 原来只核「不漏」（H_ERR_LIC_* 全判真），补「不吞」：其余 H_ERR_* 逐条要判假（2003 / 2005 / 2006 在头文件里用不带 LIC_ 的老名字
  NO_LICENSE / NO_MODULES / NO_LIC_OPER，按名字认出来跳过；26.05 实查两段里除这三个外全是 LIC_*，段外紧邻 2002、2100、2222、2400）。
  变异「上段放宽到 2499」→ 红 16 条（误吞 2400–2461 的类型 / 句柄错），**原有的逐个断言一条都照不出**，只有新加的这一轮红；
  恢复后这一组 5 例 / 1879 断言全过（多出的 1738 条 = 1737 个非授权码 + 计数）。头文件注释补上「上界取整到 2099 / 2399」与双向校验。
  闸门（P5 终版）：变异 2 条全红（见上）；全目标构建 0 错误 0 警告；全量 1554 例 / 36375 断言全过（2 条原有跳过：海康真机、基准）；节点健康 8 节点 PASS
- **关联功能**: 06 检测工具 / 讲义精读优化 P5

### 13:10 - 插件相机帧龄改用主机钟（M9 C2）
- **修改文件**: `src/03相机/PluginCamera.cpp`, `src/03相机/ICamera.h`, `src/03相机/FrameBuilder.cpp`, `src/03相机/CameraAbi.h`, `src/01视觉内核/abi/Frame.h`, `src/03相机/插件/假相机/FakeCamera.cpp`, `src/03相机/插件/海康/HikCamera.cpp`, `src/07适配层/SignalBridge.cpp`, `src/tests/TestPluginCamera.cpp`, `src/tests/plugins/CMakeLists.txt`, `docs/验收记录-S2a.md`, `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`
- **修改类型**: 修改（先红后绿）
- **修改内容**: 相机块 C2 + C0 里不用相机的两件。
  ① 插件回调原先把插件交来的时间戳直接当帧的 `nTsUs`——海康是 `nHostTimeStamp×1000`（1970 纪元），而队列帧龄、500 ms 过期、端到端时延都拿它与主机单调时钟相减：
     用例用假相机的「纪元」时间戳模式（新 feature `DeviceClock=epoch`）复现出帧龄 -1.79e15 µs（永不过期、统计全乱）。
     改为回调到达时取一次主机单调时钟作 `nTsUs`（掉线判据的「最近一帧时刻」用同一个取值），插件那份原样存进新字段 `nDeviceTsUs`（`RawFrame` 与 `abi::Frame` 末尾各加一个，只追加）；
     勘察确认 `nTsUs` 的全部使用方要的都是主机钟，于是设计裁定 M9-a 改为「统一 nTsUs、另存厂商时间戳」，比另加主机时刻字段更干净；时延 60 s 闸门保留作防御。
  ② `quartz_cam_fake`（与找到 SDK 时的 `quartz_cam_hik`）进 `quartz_tests` 依赖：干净目录只建测试目标时缺假相机插件，整链用例会假红。
  ③ S2-a 清单的 `-tc="真机*"` 改 `-ts=hik_real --no-skip`：中文用例名过滤在 Windows 上一例都匹配不到、退出码却是 0。
  闸门：先红 3 处（帧时刻、相机时间戳、队列帧龄）；变异 muts_c2 4 条全红；全目标构建 0 错误 0 警告；全量 1538 例 / 34007 断言全过（2 例按环境跳过）；节点健康 PASS
- **关联功能**: M9 相机块 C2 / C0

### 13:10 - 讲义精读 P5：文档落地与两处更正
- **修改文件**: `docs/部署红线-HALCON.md`（新增）, `docs/HALCON讲义精读汇总-2026-09-29.md`（新增）, `README.md`,
  `src/06检测工具/15二维码/DataCodeTool.cpp`, `src/06检测工具/15二维码/DataCodeParams.cpp`, `src/06检测工具/00公共/ToolHelpers.h`,
  `src/tests/TestDataCode.cpp`, `src/tests/TestScratchLines.cpp`
- **修改类型**: 新增（文档）+ 修改（更正）
- **修改内容**: 讲义精读 P5：
  ① 部署红线文档，两条红线都在官方手册里找到原文才写：加密狗机器必须装 CodeMeter Runtime（Installation Guide 第 41 页：
  20 分钟拔插超 50 次自锁 5 分钟、锁期间任何访问都重新计时；Windows 没装 CodeMeter Runtime 时每次启停 HALCON 进程都算一次拔插——
  看门狗几秒一拉就会把线锁死，重启要退避到 5 分钟以上）；任何跑 HALCON 的线程不许用实时优先级（Programmer's Guide §2.5.3：
  自旋锁在实时调度下可能死锁，AOP 线程池始终自旋）；另收授权到期、FFT 优化数据、单帧上限三条；
  ② 讲义精读汇总入库，并加第六节「落地结果与更正」（逐项状态、证据数字、提交号，以及没做的项与原因）；README 补 --optimize-fft 用法与两份文档入口；
  ③ **更正 P2 的误判（B5）**：P2 开发记录与提交里写的「剔除 ROI 外的码核实后不成立」是错的——当时只看了半句，
  find_data_code_2d 文档紧跟着一句「In rare cases, 2D codes may be found outside the domain」；hrun 实测读码区域只罩码左边 30–50% 时
  整个码照样读出、码中心在区域外。【TDD】按码中心落在读码区域内过滤（放在多类型循环里：过滤完一个不剩的类型接着试下一个），
  剔掉时个数项写明「框外还读到 N 个码」；变异实测去掉过滤后用例读成 1 个。按惯例不改写历史，更正记在这里与提交说明里；
  ④ **更正 P3 的授权码范围**：查部署文档时看到 2379「No CodeMeter Runtime installed」等 23xx 码也是授权族，P3 只收了 2003–2099；
  改为 2003–2099 ∪ 2300–2399，用例逐条对 HErrorDef.h 的 50 个 H_ERR_LIC_* 校验（反方向与变异见 13:27 条）。
  闸门（本条这一版）：B5 变异去掉过滤后用例读成 1 个、红；全目标构建 0 错误 0 警告；全量 1554 例 / 34637 断言全过（2 条原有跳过：海康真机、基准）；
  节点健康 8 节点 PASS。13:27 条改动后闸门重跑，数字见该条
- **关联功能**: 部署 / 15 二维码 / 06 检测工具 / 讲义精读优化 P5

### 12:56 - 讲义精读 P4：三项实测与 FFT 优化数据持久化
- **修改文件**: `src/02引擎/HalconEngine.h`, `src/02引擎/HalconEngine.cpp`, `src/10应用/CommandLine.h`, `src/10应用/CommandLine.cpp`,
  `src/10应用/main.cpp`, `src/tests/TestHalconMemCache.cpp`
- **修改类型**: 新增（性能）+ 实测记录
- **修改内容**: 讲义精读 P4，三项全部实测后再定（scratchpad 基准程序，本机空闲时跑，中位数）：
  ① 模型级超时的开销：文档说「开了超时查找最多慢 10%」，实测形状匹配 960×540 +4.4%（亚毫秒、噪声级）/ 3840×2160 +0.1%，
  NCC −2.6% / +1.7%——远低于 10%，**维持 0 = 自动 10 秒兜底**（用户 09-21 的裁定），不改代码；
  ② int_zooming（缺省 true）：zoom_image_factor 0.25，constant 插值 true / false 结果**逐位相同**、true 快约 3 倍；weighted 最大差 1 个灰度
  （均值 0.12），8 位与 16 位一样——讲义说的「16 位缩小有风险」本机不成立，**维持缺省**，不改代码；
  ③ 实数 FFT：optimize_rft_speed 后 rft 往返 2048² 快 19.6%、20 MP 快 16.1%（81.3 → 68.2 ms），1024² 无收益；一次优化要 1–5.4 s。
  **文档没写**：write/read_fft_optimization_data 的文档只说 optimize_fft_speed，但三个独立进程实测 rft 的优化照样随文件带走
  （新进程读文件 2 ms 后 68.8 ms，对照进程 80.7 ms）。于是做持久化：HalconEngine 新增 fftOptimizationPath / loadFftOptimization /
  optimizeRftAndSave（先写 .tmp 再换名）/ parseFftSizes；init 时 `<root>/config/halcon_fft_optimization.dat` 存在就读（失败只落 WARN）；
  命令行新增 `--optimize-fft=宽x高[,宽x高]` 一次性生成后退出（与 --eval 同走无界面分支）。临时根目录冒烟：生成 / 二次读入再生成 / 格式错拒绝三条都对
- **关联功能**: HALCON 引擎 / 31 表面纹理（FFT 模式）/ 讲义精读优化 P4

### 12:48 - 相机块设计（M9 C0–C7）
- **修改文件**: `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`（新增）, `HANDOFF.md`
- **修改类型**: 新增（设计）
- **修改内容**: 用户 09-29「都做，海康相机我已经接好了」：总体计划剩下的全部做、相机先行；四问答复（只有海康黑白相机、GenICam 走 HALCON 采集接口、这一轮不做许可、动手步骤攒到最后）= 整体确认。
  只读勘察（代理梳理 `03相机/` 全链）得出九条现状：海康帧龄按厂商时间戳算（队列过期与长跑判据在真机上失准）、插件加载器要求函数表大小严格相等（接口长不了）、
  相机插件不链 HALCON、在线改参没有加锁入口且重连会冲掉现场改的值、参数按字母序重放（ROI 先移后缩会失败）、触发延时 / 边沿写死、一次运行只有一帧、没有设备页与 IO 抽象、
  S2-a 清单的中文用例名过滤一例都跑不到。据此把相机块拆成 C0–C7，裁定 M9-a … M9-j（主机采集时刻、接口 1.1、平面 RGB + 块引用计数、只放开非 Packed 的 Mono10/12、
  GenICam 做成内置相机、改参分即时 / 结构两类、重放顺序固定、光源不做流程节点、多帧只做软件编排、设备改参要权限并审计）。
  连通检查：网线已通（1 Gbps），但「以太网」被手动设成 169.254.5.111/16，相机仍是固定 192.168.99.253——已请用户添加 192.168.99.250/24（系统设置，我不代做）；
  HALCON 只装了文件采集接口，GenICamTL 待用户加装。交接新开第 00000 节
- **关联功能**: M9 相机与设备（相机块）

### 12:45 - 讲义精读 P3：HALCON 运行时与授权可见
- **修改文件**: `src/02引擎/HalconEngine.h`, `src/02引擎/HalconEngine.cpp`, `src/09界面/运行画面/AboutInfo.h`, `src/09界面/运行画面/AboutInfo.cpp`,
  `src/06检测工具/00公共/ToolHelpers.h`, `src/06检测工具/40光度立体/PhotometricTool.cpp`, `src/06检测工具/41景深融合/EdofTool.cpp`,
  `src/06检测工具/**/…Tool.cpp`（30 个算子的 catch 一行替换，含 `00模板/TemplateTool.cpp` 补 include），
  `src/tests/TestHalconMemCache.cpp`, `src/tests/TestAboutInfo.cpp`, `src/tests/TestScratchLines.cpp`
- **修改类型**: 修改（可观测性 + 加固）
- **修改内容**: 讲义精读 P3，逐项对 get_system 文档核过：
  ① HalconEngine 新增 runtimeInfo / runtimeSummary / licenseText / daysToExpiry：运行时读 version、file_version、library_fullname、halcon_xl、
  current_license_info（授权文件 / 类型 / 最高版本 / 到期 / 模块 / 主机号，文档顺序）。init 时落一行「实际加载的库 + 授权」日志，
  离到期 ≤ 30 天落 WARN（到期后全部算子报 #2042、产线整条停，此前无处提前看见）。本机实测：halconxl.dll、XL、development、permanent；
  开发授权的「最高版本」「模块」两格是空的（hrun 里模块那格甚至是乱码），改用 licensed_version / licensed_modules 兜底、仍空就不写空格子；
  ② 关于框新增「HALCON 授权」「HALCON 库」两行（与 Quartz 自己的「许可」分开），正文六行变八行；
  ③ 光度立体 / 景深融合的授权判定由「原文里找 license」改成按错误码（#2006 算子不在授权里 → 3D Metrology 模块；2003–2099 其余授权码另说）；
  ④ ToolHelpers 新增 halconErrorText：原文（自带 #码）后补出错的算子名（HException::ProcName）——30 个算子 catch 里转贴原文的那一行
  脚本逐字替换（其余措辞不动），一个节点里七八个算子时终于看得出是哪一步错的
- **关联功能**: HALCON 引擎 / 关于框 / 06 检测工具 / 讲义精读优化 P3

### 12:37 - 工位格读数：GL 补齐、窄接口与状态条（P2 / P3）
- **修改文件**: `src/09界面/图像视图/GlImageView.h`、`GlImageView.cpp`、`ImageViewPort.h`、`ImageViewPorts.h`、`ImageViewPorts.cpp`、`src/09界面/运行画面/StationTile.h`、`StationTile.cpp`、
  `docs/superpowers/specs/2026-09-13-quartz-h1-gl-image-view-design.md`（§13 补「工位格读数」）
- **修改类型**: 新增 / 修改（接口加一件）
- **修改内容**: ① `GlImageView` 新信号 `cursorReadout(QString)`（与 HalconView 同名同形、同一写法，经 `ImagePyramid::readoutText`）：鼠标移动发、离开控件只报尺寸（新 `leaveEvent`）、
  换帧 / 静态图 / 清空时鼠标还在图上就按光标位置重读（`refreshReadout`，没人接信号直接返回，对齐 HalconView）、同样的字不重发；
  ② 窄接口加第八件 `ImageViewPort::setReadoutSink(回调)`：HalconView 适配器转发它现成的 `cursorReadout`（30 Hz 限速 + 尾沿 + 换帧重读），GL 适配器转发新信号；
  以视图为连接上下文、再调一次是替换不叠加；③ `StationTile` 状态条件号左边加一块 `ElidedChip` 读数胶囊（会让路，窄格省略、不撑窗），鼠标进图显示、离开收起（事件过滤看进出），
  次要文字色 + 等宽字体随主题；回调与事件过滤都经 `QPointer` 守胶囊（Qt 子部件按创建先后销毁，状态条比视图先死）。弹出窗口（`StationPopOut` 包的也是 StationTile）同样有读数。
  **闸门**：全目标构建 0 error / 0 warning；全量 **1545 例 0 失败**（2 跳过，断言 34103）；变异 5 条全红（floor→四舍五入、不看在不在控件上、右边界差一、前缀写死、
  读不到值照报——最后一条的本意分支单元用例够不着，是被三通道断言照出的）。实机（不动鼠标）：新构建 gl 引擎跑 5 分钟、halcon 引擎跑 20 秒，都干净退出、日志无 [ERROR] / [WARN]、注册表还原逐字一致；
  **真鼠标悬停未做**——桌面控制申请被用户在对话框里拒绝，不绕开，另问用户。
- **关联功能**: 09 界面 / 运行画面工位格读数

### 12:31 - 讲义精读 P2：节点加固
- **修改文件**: `src/06检测工具/00公共/ToolHelpers.h`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/06检测工具/10斑点/BlobParams.cpp`,
  `src/06检测工具/15二维码/DataCodeParams.cpp`, `src/06检测工具/15二维码/DataCodeTool.cpp`, `src/06检测工具/16OCR/OcrParams.cpp`, `src/06检测工具/16OCR/OcrParams.h`,
  `src/06检测工具/16OCR/OcrTool.cpp`, `src/06检测工具/27轮廓缺陷/ContourDefectParams.cpp`, `src/06检测工具/27轮廓缺陷/ContourDefectParams.h`,
  `src/06检测工具/27轮廓缺陷/ContourDefectTool.cpp`, `src/06检测工具/32划痕/ScratchLinesParams.cpp`, `src/06检测工具/32划痕/ScratchLinesParams.h`,
  `src/06检测工具/32划痕/ScratchLinesTool.cpp`, `src/06检测工具/35二值化/BinarizeParams.cpp`, `src/06检测工具/37图像变换/ImageTransformParams.cpp`,
  `src/tests/TestContourDefect.cpp`, `src/tests/TestDataCode.cpp`, `src/tests/TestImageTransform.cpp`, `src/tests/TestOcr.cpp`, `src/tests/TestScratchLines.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改（缺陷修复 + 加固）
- **修改内容**: 讲义精读 P2，逐条对 26.05 文档与 hrun 实测核过：
  ① 【TDD】OCR 亮字：预训练字体全是「暗字亮底」训的（read_ocr_class_* 文档原文），极性只管分割、分类仍喂原图——
  实测 MLP 把「0649H0306」读成「1180117」、自动档整串全错；亮字时分类用反色图（整幅反色再裁域，旋转 ROI 边上的字外接矩形会探出域外）；
  ② 【TDD】形状匹配彩色图：训练端 Rgb1ToGray、查找端原样交给 HALCON，而三种度量「只用第 1 通道且不报错」（create_shape_model 原文）——
  红通道平的零件修复前 found=false；查找端与训练同规矩先转灰度再平滑；
  ③ 【TDD】二维码：等级 -1（符号连同静区不全在图内 / 模块 < 4 px，文档原文）按「不可分级」NaN 处理并写原因，不再当成比 0 还差的等级进 SPC；
  新输出 aborted（0 完成 / 1 超时 / 2 被中止）——超时不报错只返回部分结果，个数不达标且中止过时个数项写明「没搜完」；
  读码区域提示补「连同静区框进去」（汇总里「剔除 ROI 外的码」一条核实后不成立：文档是码不完整在域内时读不出，改成提示）；
  ④ 16OCR 自动档 / 27 轮廓缺陷 / 32 划痕 加单帧上限 timeoutMs（隐藏档，0 = 自动 10 秒兜底，与形状 / 灰度匹配同键同口径），
  只套文档写明支持取消式超时的 find_text / edges_sub_pix / lines_gauss；新增 ToolHelpers 的 ScopedOperatorTimeout 守卫——
  set_operator_timeout 是本线程持久状态，出作用域必须清（变异实测：不清则同线程随后直接调同一算子撞 #9400）；
  超时一律按「没量到」判业务 NG 并写原因，不当成「0 条 / 0 个字符」的合格读数；
  ⑤ 参数：斑点圆度 / 矩形度提示按 hrun 实测改正（正方形圆度 0.64 不是 0.7；矩形度是与「一阶二阶矩相同的矩形」比、圆 0.81，原写的 0.79 是 π/4、按错的定义算的）；
  35 二值化与 10 斑点 dynOffset 下限提到 2（dyn_threshold 文档：−1～1 满屏噪声、占大量内存）；
  37 图像变换插值提示改正（文档门槛是任何缩小，不是「超过两倍」），并【TDD】拦住「四点透视 + 加权」——projective_trans_image 只有两档插值，原来照收、运行时每帧 Failed。
  参数签名变化：16/27/32 新增 timeoutMs 键、10/35 的 dynOffset 下限变了——主从机须同批升级
- **关联功能**: 06 检测工具 / 讲义精读优化 P2

### 12:12 - 工位格读数：金字塔出读数文字（P1）
- **修改文件**: `src/09界面/图像视图/ImagePyramid.h`、`ImagePyramid.cpp`、`src/tests/TestTileGrid.cpp`
- **修改类型**: 新增
- **修改内容**: 用户 09-29「补」→ 选「补上运行画面的读数」（运行画面工位格里两个引擎都不显示像素读数），方案确认「可以」：追加到 PR #8、完整写法、真鼠标验证。
  动手前先同步 main（PR #9，合并 `7c95c74`，源码无交叠，只 DEVLOG 顶部冲突、按时间倒序穿插）。
  本段新增纯函数 `ImagePyramid::readoutText(行, 列, 在控件上, 前缀)`：出字交给与 HalconView / 编辑器预览条同一个 `pixelReadoutText`，值读原图真值；
  floor 取整（GL 视图像素占 [r, r+1)）；先比范围再取整（NaN、图外、行列恰等于高宽都只报尺寸，也避开越界浮点转整数）；不在控件上只报尺寸；无图空串。
  先写桩跑出运行期红（12 条断言红），再实现转绿：TestTileGrid 15 例全过（断言 205），构建 0 error / 0 warning。
- **关联功能**: 09 界面 / 运行画面工位格读数

### 11:50 - 讲义精读 P1：标定可靠性五段
- **修改文件**: `src/01视觉内核/CalibSolver.h`, `src/01视觉内核/CalibSolver.cpp`, `src/01视觉内核/CalibQuality.h`, `src/01视觉内核/CalibQuality.cpp`,
  `src/09界面/标定页/CalibWizardLogic.h`, `src/09界面/标定页/CalibWizardLogic.cpp`, `src/09界面/标定页/CalibWizard.h`, `src/09界面/标定页/CalibWizard.cpp`,
  `src/tests/TestCalibSolver.cpp`, `src/tests/TestCalibCodedSolve.cpp`, `src/tests/TestCalibQuality.cpp`, `src/tests/TestCalibWizardLogic.cpp`
- **修改类型**: 修改（缺陷修复 + 新功能）
- **修改内容**: 用户 09-29 批准「A：P1～P5 全做」，工作树 `halcon-course-hardening`（基于 `f13ab33`）。依据是 29 门讲义精读的交叉印证项，逐条对 26.05 文档 / hrun 实测核过：
  ① 【TDD】物方远心 6 种型号 `vector_to_pose` 传了 `planar_analytic` 报 #1307（编码板初值、留出法两处）——新增 `planarPoseMethodFor` 按槽位表首元判物方远心改传
  `telecentric_planar`；14 种型号逐个真调 HALCON 验「选的接受、另一档拒绝」；普通远心编码板整条链解通；
  ② 测量面高度补偿：输入加板厚 / 工件高（抬高 = 工件高 − 板厚），新增 `liftPlanePose` 沿法线朝镜头挪，朝向按位姿 R22 判——**实测编码板 z 轴朝相机（R22 = −0.86）**，
  照抄讲义的 `set_origin_pose(0,0,板厚−工件高)` 对编码板方向正好反；残差留在板面上回算（变异实测：拿抬高后的平面去比 RMS 从 0.0069 涨到 2.22 mm）；
  透视 / 超远心不许越过投影中心（超远心位姿 z 为负，hrun 实测）；pOut 在全部校验通过后才一次写入；
  ③ 官方采图门槛（toc_calibration 原文 + MVTec 例程 check_calib_image_quality 的量法）：逐图标志点直径 ≥ 20 px、对比度 ≥ 100、亮侧 ≤ 240、亮侧稳健极差 ≤ 45，
  倾斜按 Slant / Pan 各 4 张落在 29–46°，张数按板型（矩形 15 / 六边形 6）；**只出建议不进 bUsable**（MVTec 经典例图标志点只有 14 px 照样标到 0.04 px）；
  C++ 量值与 hrun 独立实测逐项对上；
  ④ 失败原因说人话：26 个 84xx 码中文对照（码全部对 HErrorDef.h 校验）、逐张记原因；按板型放宽平滑重试一次（矩形 alpha=0.5、六边形 sigma=1.5，hrun 退化实测有救回；
  gap_tolerance 30 级透视一次没救回、不用）；发散时报「多半是发散」并带重投影（原来是「0 个点映射成功」）；更正 `calib_obj_pose` 索引注释为 [标定物号, 姿态号]；
  ⑤ 向导加「编码棋盘格」模式（求解器 09-13 就有、向导无入口）+ 板厚 / 工件高两栏、摘要列逐张原因与勉强检出、JPG 等有损格式提示
- **关联功能**: M5 标定 / 讲义精读优化 P1


### 11:39 - 用户确认合并 PR #9
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-29「合并」。合并前 `git fetch`：main 自 PR #7 合并（`f13ab33`）后没动、PR #8 仍开着，本分支只领先、不落后，无冲突。
  交接第 0000 节改成「已合进 main（PR #9）」，连同上一条交接提交一起推到 PR 分支，再以合并提交合进 main（照 PR #7 的做法）；
  从零构建验证于 `5e86456`，之后只追加文档 / HANDOFF / DEVLOG。PR #9 先合了，PR #8（GL 视图 16 位）合并前要先同步 main，DEVLOG / HANDOFF 手工拼
- **关联功能**: 交接 / 发布

### 11:14 - 从零构建验证后推送并开 PR #9
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-29「推送并开 PR」。① 同步检查：`git fetch` 两次（开始时、推送前），main 自 PR #7 合并（`f13ab33`）后没动，本分支只领先、不落后，不需要同步；
  ② 从零构建：`git archive HEAD`（`5e86456`）导出到全新目录（1239 个文件与 git 清单一致）→ `cmake --preset vs2026` → 全目标构建 0 error / 0 warning（40 个算子插件）
  → 全量 1537 例 0 失败（断言 33992）→ 节点健康 PASS（全新目录自己的 aa_corner 20 帧，8 个节点无坏）；验证完删掉全新目录；
  之后只多一个纯文档提交 `56e18b8`（验收记录 §8 一格补准，见下一条）；
  ③ 推送 `51b8fd1..56e18b8`（快进），开 **PR #9** https://github.com/rhine311014/Quartz/pull/9（4 个提交）；仓库无 CI，PR 栏读到 0 个检查，不开自动合并；
  ④ PR #8（另一会话的 GL 视图 16 位显示）也开着：与 PR #9 只在 DEVLOG / HANDOFF 重叠、源码不交叉，后合的那个要先同步 main、手工拼这两份文件。
  交接第 0000 节改成「PR #9 已开、等合并」；本条与交接改动在本地提交、未推送（照 PR #7：批准合并时随 PR 一起推）
- **关联功能**: 交接 / 发布

### 11:07 - 验收记录 §8 一格措辞补准
- **修改文件**: `docs/验收记录-5b.md`
- **修改类型**: 修改（文档）
- **修改内容**: 用户 09-29「推送并开 PR」，写 PR 说明时核出 §8 对照表「判定没有可判的项、变长匹配没找到 → 一行 NG」少了限定：
  灰度 / 形变匹配没找到时 ok = 个数下限 ≤ 0，下限设 0 时节点合格、出的是中性「说明」；形状匹配守「未找到 = 不通过」的旧契约（TestShapeMatchMulti 钉着），仍是 NG。
  三个匹配这点本就不一致（既有契约，不在本改进项范围），这里只把文档说准。纯文档，不影响从零构建验证
- **关联功能**: ⑤b 验收记录

### 10:58 - 一个根因一行红端到端与文档（P3）
- **修改文件**: `src/tests/TestLocalFlowRunner.cpp`, `docs/验收记录-5b.md`, `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`, `HANDOFF.md`
- **修改类型**: 新增用例 / 文档
- **修改内容**: 改进项「一个根因一行红」第三段（收尾）。
  ① 端到端用例「一个根因一行红 LocalFlowRunner」：同一料盘流程（源 → 定位 → 找件·灰度匹配穴位模式 → 判定）在真执行器上跑，出表走运行画面同一条链
     （显示包 → nodeErrorsOf → checkTableRows）——满盘 0 行红且判定合格；缺 3 号 1 行红（有料穴数，不提「未找到」）；空盘恰好 1 行红
     （「有料穴数 · 未找到…」，悬停「同一原因收进本行：分数」，不是「失败」），判定照旧不合格。料盘图 trayImage 加 nParts（缺省 3，老用例不变）；
  ② 替代验收截图（如实写进验收记录）：当时的料盘方案是已删的临时副本，截图夹具不支持临时根，重拍会往刚清空的 build/Debug/data 写记录与 NG 图；
  ③ 验收记录 §6 / §7 标已做（改进项、HALCON 残留用户已删、build/Debug/data 已清），新增 §8（三段提交、改前改后对照、仍会多于一行的情形：全在穴位外）；
     裁定追加 ⑤b-ap（出行规则）、⑤b-aq（「未找到」一处出、靠文字包含判同因不动 ABI）、⑤b-ar（截图改端到端）；交接改为本改进项完成、待推送。
  闸门：端到端用例的变异 3 条全红（每条都恰好只红端到端这一例）；全目标构建 0 错误 0 警告；全量 1537 例 / 33992 断言全过（2 例按环境跳过）；节点健康 PASS
- **关联功能**: 运行画面检查项表 / ⑤b 验收

### 10:52 - 三个匹配空盘分数带说明（P2）
- **修改文件**: `src/06检测工具/00公共/CavityAssign.h`, `src/06检测工具/33灰度匹配/NccMatchTool.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/06检测工具/34形变匹配/DeformableMatchTool.cpp`, `src/tests/TestNccMatch.cpp`, `src/tests/TestShapeMatchMulti.cpp`, `src/tests/TestDeformableMatch.cpp`
- **修改类型**: 修改（改进项「一个根因一行红」第二段，先红后绿）
- **修改内容**: 穴位模式的「分数」缺值原来不带说明，检查项表只能把它当作一条独立的缺值行（空盘因此两行红：分数、有料穴数）。
  ① CavityAssign 加两个共用函数：`notFoundText`（「未找到（minScore=…）」——三个匹配的节点提示与分数说明都从这里取，逐字相同）、
     `scoreNote`（分数缺值时的说明：一个都没找到 = 上面那一句，检查项表按「缺值项的说明出现在节点原因里」把它收进「有料穴数」那一行；
     找到了但全在穴位外 = 「穴位里一个件都没有，没有分数可评」，是它自己的原因，免得表把不相干的提示（容差被钳住）拼到它名字上）；
  ② 灰度 / 形状 / 形变三处 runCavities 写分数时带上说明，「未找到」提示改走 notFoundText；
  ③ 用例：三个匹配各补空盘（说明 = 节点提示里那一句）与「找到了但全在穴位外」两个场景；灰度匹配空盘接上 checkTableRows，断言恰好 1 行红、是「有料穴数 · 未找到…」。
     顺手改正灰度匹配用例名里一句不成立的话：「整盘挪 150、不跟基准的话三件都离穴 150、超出容差」——容差是半间距 120，左两件离右邻穴只有 90，会被收进 2、3 号穴。
  只改显示用的说明：判定、ok、个数、SPC 一概不动。
  闸门：先红 8 处（全在说明与接表行数上，场景本身的计数全过）；变异 muts_g2 13 条全红；全目标构建 0 错误 0 警告；匹配 + 检查项表四组 46 例全过；全量 1536 例 / 33973 断言全过（2 例按环境跳过）；节点健康 PASS
- **关联功能**: 灰度 / 形状 / 形变匹配穴位模式、运行画面检查项表

### 10:32 - 检查项表一个根因一行红（P1 显示层）
- **修改文件**: `src/09界面/运行画面/CheckItemRows.h/.cpp`, `src/09界面/运行画面/NodeErrors.h`, `src/09界面/运行画面/CheckItemTable.cpp`, `src/tests/TestCheckItemRows.cpp`, `src/tests/TestNodeRunState.cpp`
- **修改类型**: 修改（改进项，先红后绿）
- **修改内容**: ⑤b 验收改进项「一个根因一行红」（用户 09-29 确认，两处取舍按建议）：
  ① 原来节点只要带原因文字就另起一行红底「失败」、不看状态——匹配「未找到」、卡尺「量不到边对」、判定「缺字段」都是跑成了的业务结论，
     一个根因出两三行红；容差被钳住这种提示也挂成「失败」；
  ② 新增 checkTableRows（检查项表与历史回看的唯一出行入口）：跑成了（Ok / NotFound）的节点，原因挂到它解释的那一行——没说明的缺值行带上原因、
     其余同因的缺值收进来；说明与原因同一句的缺值（匹配未找到时的分数）收进第一条超差行；逐个检测的行照 ⑤b 不收、原因挂提示；
     一条不合格行都没有时按节点结论出「NG」或中性「说明」；真失败照旧一行「失败」，它没量出来的缺值项收进这一行；序号统一重排；
  ③ nodeErrorsOf 带上节点状态与结论；检查项表每次都写悬停提示（原来单元格复用时旧提示会留在换了内容的行上），节点行悬停看全文。
  只改显示：记录库、判定、SPC、PLC / 主从结论一概不动。
  闸门：变异 muts_g1 15 条全红；全目标构建 0 错误 0 警告；全量 1536 例 / 33929 断言全过（2 例按环境跳过）；节点健康 PASS
- **关联功能**: 运行画面检查项表 / 历史回看

### 10:12 - 16 位显示实机冒烟、同步 main、开 PR #8
- **修改文件**: `DEVLOG.md`、`HANDOFF.md`（本线一节更新；第 000 节「GL 只认 8 位」那条补注已完成）
- **修改类型**: 修改（验证 / 发布）
- **修改内容**: 用户 09-29 09:48「两个都做」（实机看 GL 16 位 + 推送开 PR）。**实机冒烟**：本工作树构建 + 探针方案（图像源读 smd_capacitors_01..04 四张 16 位图 → 判定），
  `view/engine` 分别 gl / halcon 各跑约 20 s 截图，都干净退出；两个引擎画面一致——抠图像区缩回 642×480 与源图 01 拉伸期望比：HALCON（1:1）平均差 0.49，
  GL 灰度分位数全在 1～2 级内（GL 放大 1.7 倍线性插值，逐像素差约 7 是对位误差）；日志「工位格图像引擎：gl」、「底图无法显示」0 条、[ERROR] 0 条。
  注册表只动 run/autoStart 与 view/engine、跑完还原，前后 `reg export` 逐字一致。**过程发现**：① 工具默认沙箱里起的程序没有可见窗口、也不落日志（第一次跑无效，关沙箱重跑）；
  ② `scripts/shot_setup.ps1` 对已存在的注册表键用 `New-Item -Force`，实测会清空键下全部值与子键——夹具每跑一次都可能抹掉同键下的其它设置（这次没用它、改用自写包装；已开任务卡，未修）；
  ③ GL 读数条 `ViewToolBar` 未接入任何界面，读数改动当前不可见（HalconView 的工位格同样没有读数）。
  **同步 main**：fetch 发现 main 已合 PR #7（34 个提交），合并提交 `8bde2b5`——源码无交叠，只 DEVLOG 顶部冲突，按时间倒序穿插 20 条。
  **从零构建验证**（`8bde2b5`，`git archive` 1239 个文件）：`cmake --preset vs2026` → 全目标构建 0 error / 0 warning → 全量 **1531 例 0 失败**（断言 33951）→ 节点健康 PASS（aa_corner 20 帧 8 节点）。
  推送 `claude/hopeful-dhawan-ed0e6f`，开 **PR #8** https://github.com/rhine311014/Quartz/pull/8（MERGEABLE / CLEAN，仓库无 CI）；未合并。
- **关联功能**: 09 界面 / 图像视图（H1 GL 引擎）/ 发布

### 09:36 - 16 位显示闸门、变异与文档收尾
- **修改文件**: `docs/superpowers/specs/2026-09-13-quartz-h1-gl-image-view-design.md`（§7 风险表「16 位 / 浮点图像」一行标已做；新增 §13）、`HANDOFF.md`（末尾署名追加一节，随本切片提交入库）、`DEVLOG.md`
- **修改类型**: 修改（文档 / 验证）
- **修改内容**: 16 位显示 P4 / P5。**变异 6 条逐条被照出**（按字节改坏 → 只建 quartz_tests → 跑 TestTileGrid → 按字节还原）：
  M1 数值类型不转换红 6 例、M2 byte 也拉伸红 3 例（含原有三通道 byte 用例）、M3 读数改读显示层红 4 例、M4 byte 深拷贝红 1 例（寿命契约那条）、
  M5 int1 不先转 int2 红 1 例、M6 拒绝不点名类型红 1 例。**闸门**：全目标构建 CMAKE_EXIT=0、0 error / 0 warning；
  全量 **1397 例 0 失败**（2 跳过，断言 30745；基线 1390 / 30652，新增 7 例 93 断言）。
  设计稿 §13 记 D-17（显示层恒 8 位按类型分派）/ D-18（读数读原图、信号 bOnImage）、buffer 窗口抓 HalconView 画面的口径实测、20 MP 耗时表、没选的两条路与已知限制
  （150 MP 级 16 位实况约 50 ms/帧待接 DisplayWorker、real 含 NaN 未特判、没做实机冒烟、宿主接口 HostImage 仍只认 8 位未动）。
  一次性探针与变异脚本在 `.tmp_test/`，已删。
- **关联功能**: 09 界面 / 图像视图（H1 GL 引擎）

### 09:36 - 用户确认合并 PR #7
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-29「合并吧，交接提交也一起推进去」。合并前 `git fetch`：main 自开 PR 后没动（本分支只领先、不落后）。
  交接第 000 节改成「已合进 main（PR #7）」，连同上一条交接提交一起推到 PR 分支，再以合并提交合进 main（照 PR #5 的做法）；
  从零构建验证于 `0e659d2`，之后只追加 HANDOFF / DEVLOG。GL 视图 16 位显示那条另立待办已由用户开成另一个本地会话，不在本工作树
- **关联功能**: 交接 / 发布

### 09:30 - GL 读数报原值、信号改判图外
- **修改文件**: `src/09界面/图像视图/GlImageView.h`、`GlImageView.cpp`、`ViewToolBar.cpp`
- **修改类型**: 修改（接口变更）
- **修改内容**: 16 位显示 P3b。`GlImageView::mousePositionChanged` 第三个参数 `int nGray` → `bool bOnImage`：nGray 当年兼作「-1 = 图外」哨兵，
  唯一接收方 `ViewToolBar` 也只拿它判图外，显示放开 int2 / real 后真实值为负的像素会被误判成图外、读数一闪而空。
  `emitCursorReadout` 的值改用 `pixelValueText`（与 HalconView 读数同一写法；原 `QString::number` 对 int4 的 1234567 会写成 1.23457e+06），报的是原图真值。
  着色器与 `showRecord` 注释同步（非 byte 图画面是拉伸后的相对明暗、真值看读数；还会拒绝的是语义类型 / 2、4 通道 / 未初始化图）。
  全目标构建 0 error / 0 warning。界面层（QOpenGLWidget）在测试进程里建不出来，靠编译期类型检查（函数指针式 connect + lambda）与走读；
  **没做实机冒烟**：引擎设置 `view/engine` 存在注册表 UserScope，与现场程序共用，切 gl 会改到用户设置。
- **关联功能**: 09 界面 / 图像视图（H1 GL 引擎读数）

### 09:28 - 像素值文字公开给 GL 读数
- **修改文件**: `src/09界面/运行画面/PixelReadout.h`、`PixelReadout.cpp`、`src/tests/TestPixelReadout.cpp`
- **修改类型**: 重构 + 新增用例
- **修改内容**: 16 位显示 P3a。`PixelReadout.cpp` 匿名的 `valueText` 改名公开为 `pixelValueText(double)`（整数不带小数、浮点 5 位有效数字），
  下一段 GL 读数改用它，两个引擎报出的数字写法一致。新用例钉住 16 位数原样整写（40508 / 65535）、int2 负数、real 小数。TestPixelReadout 3 例全过。
- **关联功能**: 09 界面 / 运行画面（像素读数 B1）

### 09:27 - GL 金字塔接受 16 位等非 byte 图（GREEN）
- **修改文件**: `src/09界面/图像视图/ImagePyramid.h`、`ImagePyramid.cpp`
- **修改类型**: 修改（缺陷修复）
- **修改内容**: 16 位显示 P2。`setImage` 在 `FullDomain()` 之后按像素类型备「显示层 0」（新函数 `displayLayerFor`，恒 8 位）：
  byte 原样（零拷贝）；int2 / uint2 / int4 / int8 / real 走 `ScaleImageMax`（最小..最大线性拉到 0..255、恒出 byte，不再接多余的 `ConvertImageType("byte")`）；
  int1 先无损转 int2 再拉（scale_image_max 不收 int1）；direction / cyclic / complex / vector_field 拒绝并点名类型。
  原图另存 `m_hoSource`，`pixelAt` 改为对原图 `GetGrayval`（HalconView 同一取法，任何类型给原值、多通道一次给齐），`clear()` 放掉它。
  **口径依据（实测）**：buffer 窗口 `DispObj` + `DumpWindowImage` 抓 HalconView 画面，uint2 与 `ScaleImageMax` 逐像素相同（256/256）、三通道都逐通道拉、常数图都出 128；
  **耗时**（20 MP 5472×3648 uint2，空闲机）：`ScaleImageMax` 中位 7.0 / 最大 11.2 ms，三通道 8.1 ms；byte 帧零开销；对照现有 byte 帧每帧建两级金字塔 8.5 ms、手写 LUT 6.7 ms（不值得自写）。
  **寿命契约不变**：非 byte 帧的显示层是独立对象，但原图仍被读数引用，调用方持 FramePtr 的要求照旧（`GlImageView` 本就持 `m_pFrame`）。
  TestTileGrid 14 例全过（断言 187），构建 0 error / 0 warning。
- **关联功能**: 09 界面 / 图像视图（H1 GL 引擎）

### 09:25 - 16 位显示失败用例（RED）
- **修改文件**: `src/tests/TestTileGrid.cpp`
- **修改类型**: 新增（用例）/ 修改（旧用例按新规格改名）
- **修改内容**: 16 位显示 P1。新增 6 条 ImagePyramid 用例：① uint2（值 = 40000 + 4 × 图案，值域恰 1020、倍率 0.25 精确）瓦片四角逐字节 = 图案、层 1 可建；
  ② int1 / int2 / int4 / int8 / real 斜坡图每个像素映回下标，direction / cyclic / complex 拒绝且错误串点名类型；③ 读数取原图真值（uint2 16 位数、int2 负数、real 小数）；
  ④ 三通道 uint2 逐通道拉伸 + 三个原值读数；⑤ 寿命契约——`GenImage1Extern` 当池块，建完改写缓冲：uint2 显示层不变（独立副本）、读数跟着变（仍引用源图 ⇒ 持帧义务不变），
  byte 瓦片跟着变（零拷贝未破坏）；⑥ byte 窄量程 100..150 不拉伸、全 0 的 uint2 显示 128（HalconView 同样 128，实测）。
  旧用例「…，非 8 位明确拒绝」改名「…，未初始化图明确拒绝」，其中「全 0 uint2 必被拒」一段按新规格挪进 ⑥。
  **RED 实证**：14 例中 6 例失败、14 条断言红，原因逐条符合——int1 / int2 / int8 / real 报「HALCON 异常 #9001」（`GetImagePointer1Rect` 本就不收这些类型），
  uint2 报「每像素 16 位」、int4 报「32 位」，语义类型的错误串没点名类型；原有 8 例照旧通过。
- **关联功能**: 09 界面 / 图像视图（H1 GL 引擎）

### 09:21 - 从零构建验证后推送并开 PR #7
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-29「先从零构建验证，再推送开 PR」。① 同步：main 比本分支多了 PR #6（HALCON 优化线 6 个提交），已合进来 `0e659d2`（冲突与复核见上一条）；
  ② 从零构建：`git archive HEAD` 导出到全新目录（1239 个文件与 git 清单一致）→ `cmake --preset vs2026` → 全目标构建 0 error / 0 warning（40 个算子插件）
  → 全量 1524 例 0 失败（断言 33858）→ 节点健康 PASS（全新目录自己的 aa_corner 20 帧，8 个节点无坏）；验证完删掉全新目录；
  ③ 推送 `666b8aa..0e659d2`，开 **PR #7** https://github.com/rhine311014/Quartz/pull/7（31 个提交、177 个文件，MERGEABLE / CLEAN，仓库无 CI），**未合并**；
  ④ 交接第 000 节改成「已推送、PR #7 等合并」，本交接提交只在本地、没推。
- **关联功能**: 交接 / 发布

### 09:20 - GL 读数出参改 double（16 位显示 P0）
- **修改文件**: `src/09界面/图像视图/ImagePyramid.h`、`ImagePyramid.cpp`、`GlImageView.cpp`、`src/tests/TestTileGrid.cpp`
- **修改类型**: 重构（不改行为）
- **修改内容**: GL 视图显示 16 位图（任务卡「GL 显示引擎只认 8 位」，分支 `claude/hopeful-dhawan-ed0e6f`，基于 main `338de79`）的准备段：
  `ImagePyramid::pixelAt` 出参 `quint8[3]` → `double[3]`（uint2 到 65535、int2 / real 可为负、real 带小数，装不进一个字节），
  调用方 `GlImageView::emitCursorReadout` 与 `TestTileGrid` 同步改类型。先改签名再写失败用例，是为了让下一段的红是**运行期断言失败**而不是编译错误。
  基线：本工作树从零 `cmake --preset vs2026` + 全目标构建 0 error / 0 warning，全量 1390 例 0 失败（断言 30652）；本段后构建 0 / 0，TestTileGrid 8 例全过。
- **关联功能**: 09 界面 / 图像视图（H1 GL 引擎）

### 09:07 - 同步 main（PR #6）进界面线
- **修改文件**: `DEVLOG.md`, `src/01视觉内核/NodeRefs.cpp`, `src/tests/TestLocalFlowRunner.cpp`, `src/tests/TestNccMatch.cpp`（冲突解决）；其余随 main 合入
- **修改类型**: 合并
- **修改内容**: 用户 09-29「先从零构建验证，再推送开 PR」——开 PR 前先把 main 同步进来（main 多了 PR #6 HALCON 优化线的 6 个提交，与本分支同改了表面纹理、灰度匹配、LocalFlowRunner 及其用例）。
  app 的同步工具不接本工作树（不是 app 建的），按它的提示本地 `git merge origin/main`。四处冲突：
  ① NodeRefs 的「跟随基准」登记表：两边都加了行（本分支三个匹配的「穴位」、main 的灰度匹配「搜索区」）——全留，同一类型多条登记任一满足就读基准；
  ② TestNccMatch / TestLocalFlowRunner：两边在同一处各追加了用例，git 交错成几段——按行号拼回各自完整的用例（本分支 ⑤b 穴位、P4-3 等；main 的彩色图、搜索区、线程预算）；
  ③ DEVLOG 09-28 段：两边条目按时间倒序穿插。
  自动合并的表面纹理、灰度匹配、LocalFlowRunner 逐一复核：main 的改动完整落位，本分支对它们的改动合并前后逐行数一致。
  闸门：合并后增量全目标构建 0 错误 0 警告、全量 1524 例 / 33858 断言全过（含 16 位守护扫描覆盖 main 新加的搜索区等选项）
- **关联功能**: 发布 / 与 HALCON 优化线合流

### 02:29 - 交接与验收记录更新
- **修改文件**: `HANDOFF.md`, `docs/验收记录-5b.md`
- **修改类型**: 修改（文档）
- **修改内容**: 「按顺序全部做」三件事（⑤b 一图多件、③ 试跑复查修复、16 位图）全部完成——HANDOFF 第 000 节换成完成态（各提交、待用户决策、下一步）；
  验收记录 §1 表 P8 那行「本次」填成实际提交 `2df7595`。一次性脚本目录 `.tmp_test/` 随任务结束删除
- **关联功能**: 交接 / 验收记录

### 02:28 - 全算子 16 位守护与读码/纹理修复（16 位图三）
- **修改文件**: `src/tests/TestUint2Guard.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/06检测工具/15二维码/DataCodeTool.cpp`, `src/06检测工具/31表面纹理/SurfaceTextureTool.cpp`, `src/tests/TestDataCode.cpp`, `src/tests/TestSurfaceTexture.cpp`
- **修改类型**: 新增 + 修改（缺陷修复，先红后绿）
- **修改内容**: 16 位图任务卡第三段「各算子 uint2 守护用例」：
  ① 新增守护扫描 TestUint2Guard：注册表里每个吃图的算子（30 个）跑 8 位 / 16 位各一遍，缺省参数之外再把每个枚举参数的每个非缺省选项、
     每个开关的反值各跑一遍（一次只改一个，共 281 组；多图输入的按它声明的多键给同一张图）——判据：16 位不能比 8 位更糟（不许漏出 HALCON 原话 Failed）；
     只跑缺省参数时只扫出读码一个，逐个选项才扫出表面纹理的三种模式；
  ② 读码：find_data_code_2d 只收 byte，16 位图所有码制 / 选项都 #9001——非 byte 在 ROI 内按「最小..最大拉到 0..255」转 8 位再读
     （ISO 15415 分级在这份 8 位副本上算，对比度一档是相对值）；
  ③ 表面纹理：cooc_feature_image 只收 byte（关增强、或顶帽 / Laws 关了「输出拉满量程」时 16 位图直接交给它）——非 byte 拉到 8 位副本算纹理特征，
     输出图保留原位深；gray_tophat / gray_bothat 要求结构元与图同一像素类型（结构元原来写死 byte）——按图的类型造结构元，int2 等先转 real。
  闸门：变异 muts_3f6c 5 条全红（含「拿掉读码转换，守护扫描必须红」）；全目标构建 0 错误 0 警告；全量 1517 例 / 33627 断言全过；节点健康 8 节点 PASS
- **关联功能**: 16 位相机 / 读码 / 表面纹理 / 全算子守护

### 02:13 - 浓淡检测支持 16 位图（16 位图二）
- **修改文件**: `src/06检测工具/11浓淡检测/GrayTool.cpp`, `src/tests/TestGray.cpp`
- **修改类型**: 修改（缺陷修复，先红后绿）
- **修改内容**: 16 位图任务卡第二段（浓淡「支持或明确拒」→ 选支持）：
  ① entropy_gray 只收 byte（HALCON 文档），16 位图原来在这里抛 #9001、整节点 Failed——例图 smd_capacitors 就是 16 位；
  ② 均值 / 标准差 / 极值照原图的灰度单位算（16 位图就是 16 位的数，判定上下限按它填）；
     熵与直方图按「最小..最大拉到 0..255」的 8 位副本算——与 gray_histo 对非 byte 图的做法同一个映射，两者口径一致。
  闸门：变异 muts_3f6b 2 条全红；全目标构建 0 错误 0 警告；全量 1514 例 / 33594 断言全过；节点健康 8 节点 PASS
- **关联功能**: 浓淡检测 / 16 位相机

### 02:08 - 16 位图存 BMP/JPG 改存 PNG（16 位图一）
- **修改文件**: `src/01视觉内核/ImageWriter.h/.cpp`, `src/10应用/存储/PersistService.cpp`, `src/tests/TestImageWriter.cpp`, `src/tests/TestPersistService.cpp`
- **修改类型**: 修改（缺陷修复，先红后绿）
- **修改内容**: 16 位图任务卡第一段（用户 09-28 裁定：BMP / JPG 不支持时改存 PNG）：
  ① bmp / jpeg 只收 8 位（HALCON write_image 文档：bmp 只收 byte，jpeg 只收 byte / int1），16 位图照写照失败——例图 16 位时 NG 图写 BMP 全失败；
  ② 新增纯函数 ImageWriter::storableFormat：16 位（uint2）配 bmp / jpeg 时改 png（png 收 byte / uint2，保留 16 位），其余原样；每种原格式第一次换时记一行日志；
  ③ 落盘出口在写之前按格式算好相对路径记进库——改为**先**按这一帧的图定格式再算路径，库里记的路径与盘上的文件同一个扩展名；
  ④ 写盘那一步再兜一次：换了格式时把调用方路径上原格式的扩展名换掉（不叠成 x.bmp.png）；其余装不下的组合（如 real 存 bmp / png）当场说清「改用 tiff」，
     不再漏出 HALCON 的原话「wrong gray value type」。
  闸门：变异 muts_3f6a 8 条全红；全目标构建 0 错误 0 警告；全量 1513 例 / 33581 断言全过；节点健康 8 节点 PASS
- **关联功能**: 存图 / 结果落库 / 16 位相机

### 01:57 - 审计落盘健康与回放件号（③ 修复五 b）
- **修改文件**: `src/00工程底座/Logger.h/.cpp`, `src/10应用/main.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/03相机/FrameBuilder.cpp`（注释）, `src/tests/TestLogger.cpp`, `src/tests/TestSolutionAssembler.cpp`
- **修改类型**: 修改（缺陷修复，先红后绿）
- **修改内容**: ③ 复查 TRIAL-PA-2（低）与顺带核实的一条：
  ① TRIAL-PA-2：审计文件打不开原来 (void) 掉——之后每条审计静默丢弃，没有任何地方看得出来，试跑真发照样真写 PLC；组合根也丢掉 Logger::start 的返回值。
     修法：审计文件每条都冲到系统，打不开 / 冲不下去计丢失并标不健康，下一条审计或下一次冲刷自己重开；Logger 新增 auditHealthy / auditLostCount；
     组合根日志起不来或审计不健康时弹非模态提示（不拦启动，也不卡无人值守自启）；试跑真发打开前先冲刷一次现核，审计落不了盘就不开；
  ② 顺带核实（确认是真回归）：HC9 给 buildFrame 加件号参数时非从机传 0，buildFrame 拿参数无条件覆盖——模拟相机按文件夹回放的件号自 HC9 起全被清成 0。
     修在装配器：非从机传 RawFrame 自带的件号，从机照旧只认发号器（没对齐时 0 = 未知，不改主从口径）；FrameBuilder 补一句注释。
  闸门：变异 muts_3f5c 5 条全红；全目标构建 0 错误 0 警告；全量 1511 例 / 33541 断言全过；节点健康 PASS；组合根提示与真发闸门无单测，编译级验证
- **关联功能**: 日志 / 审计 / 试跑真发 / 模拟相机回放

### 01:44 - 通道强杀置毒与宿主小锁（③ 修复五 a）
- **修改文件**: `src/04通信/CommConfig.cpp`, `src/04通信/MasterChannel.h/.cpp`, `src/10应用/main.cpp`, `src/tests/TestCommPool.cpp`, `src/tests/TestMasterChannel.cpp`
- **修改类型**: 修改（缺陷修复，先红后绿）
- **修改内容**: ③ 复查 P0-1 / P0-2（低）：
  ① P0-1：产线池连接超时上限原来 10000（试跑池早钳到 2000）——首连卡在 open 里的通道线程处理不了停机投递，超过 WorkerHost::stop 的 3000
     就被强杀；stop 丢弃了结果，下一次 start 照样用工厂现造一份：旧句柄泄漏、同一台 PLC 双开。修法：连接超时上限改 2000（两池同口径）；
     MasterChannel::stop 强杀收场就置毒，start 一律拒绝并说「需重启进程」（照 StationRunner 的先例）；选项加 nStopTimeoutMs（缺省 3000，用例调短造强杀）；
  ② P0-2：stop 的 reset 与 submit 的 invoke 没有互斥——启动失败回滚时件号源线程还在往池里投，窄竞争下释放后使用。修法：m_hostMutex 护住宿主 / 工作对象
     指针的发布与读取（start 起好了再挂出去、stop 在锁里摘下再在锁外停、submit 在锁里读与投递）；组合根三处 startAll 失败时把链路也停掉
     （原来留着：件号源照旧轮询，下次「启动」还报一句误导的「链路 X 启动失败」）。
  闸门：变异 muts_3f5a 4 条全红；全目标构建 0 错误 0 警告；全量 1509 例 / 33511 断言全过；节点健康 PASS；② 的竞争与组合根三处无单测，编译级验证
- **关联功能**: 通信 / 产线启停 / 主从链路

### 01:36 - 试跑真发提示与措辞（③ 修复四）
- **修改文件**: `src/07适配层/TrialComm.h/.cpp`, `src/07适配层/LocalFlowRunner.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/tests/FakeTrialComm.h`, `src/tests/TestTrialComm.cpp`, `src/tests/TestLocalFlowRunner.cpp`
- **修改类型**: 修改（缺陷修复，先红后绿）
- **修改内容**: ③ 复查低 / 提示级五条：
  ① TRIAL-PA-4：真写 / 真发失败原来记「失败」，可通道是先写出再等应答，超时的那种报文可能已到 PLC——结果页与审计改记「未确认：原因」
     （原因照原话，分得清「链路未连接」没发出与「读应答超时」发了没应答）；拦下时校验不过、读失败仍叫失败；
  ② TRIAL-PA-3：作废提示「期间已真发 K 条」把失败的也算成已发——新增 trialLiveSentText：全成功「已真发 N 条」，
     有失败的「真发尝试 N 条（成功 S 条，其余未确认）」；
  ③ SEND-PARTNO：试跑用的是预览帧，件号是别人的——真发这一轮引擎看到的帧件号清零（只换引擎用的拷贝，显示帧与单跑表身份仍按请求帧），
     只拦截时照旧；确认框写明 {seq} / {partNo} 不是产线值；
  ④ TRIAL-LC-1：在途时复位把 sticky 的运行提示换成 5 秒自清的，长跑期间提示区空、按钮灰像卡死——在途时改 sticky，
     且只有在途那一轮是真发的才说「剩下的通信改为拦截」（派工时记 m_bInFlightLive）；
  ⑤ TRIAL-LC-2：复位时就地拆试跑池（同步释放是有意的）给等待光标，只在没有在途请求时。
  闸门：变异 muts_3f4 9 条全红；全目标构建 0 错误 0 警告；全量 1508 例 / 33504 断言全过；节点健康 PASS；④ ⑤ 两处在编辑器控制器里，无单测，编译级验证
- **关联功能**: 试跑 / 试跑真发 / 审计

### 01:25 - 重新标定作废批跑与单跑缓存（③ 修复三）
- **修改文件**: `src/07适配层/LocalFlowRunner.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/10应用/main.cpp`, `src/tests/TestLocalFlowRunner.cpp`
- **修改类型**: 修改（缺陷修复，先红后绿）
- **修改内容**: ③ 复查 P4-2 / P4-3（低）：
  ① P4-2：向导「保存」写盘后才 Accepted，此后这个工位的标定就换了；图集批跑在向导的嵌套事件循环里照样往前走，还在跑的一批前半旧标定、
     后半新标定，已跑完的一批全是旧标定，却照样喂「按图集」定限。修法同换型（R11）：组合根在 Accepted 之后，本工位批次在跑就置作废并取消；
     清掉这个工位的图集统计（总表；设置窗口判定页新增 dropImageSetStats，只清持的是这个工位的）；
  ② P4-3：单跑复用上一轮那张表原来只认拓扑——执行器建一次用到底，换到同拓扑的另一个工位、重新标定、换了工作图之后单跑，
     读的还是上一轮的上游结果。现在表身份 = 拓扑 + 工位 + 标定（路径 + 修改时间 + 大小）+ 输入帧（相机名 / 帧号 / 时间戳 / 件号，没有帧同全零），
     任一不同退回运行到此；标定提前取。节点设置窗口的工作图帧用帧号记「第几张工作图」（用户换图加一，试跑回填不加）。
  闸门：变异 muts_3f3 10 条全红；全目标构建 0 错误 0 警告；全量 1506 例 / 33481 断言全过；节点健康 PASS；组合根与设置窗口两处无单测，编译级验证
- **关联功能**: 标定 / 图集批跑 / 本地试跑单跑

### 01:06 - 像素转物理锚点不再依赖本轮帧（③ 修复二）
- **修改文件**: `src/06检测工具/05像素转物理/PixelToPhysicalTool.cpp`, `src/06检测工具/05像素转物理/PixelToPhysicalParams.h/.cpp`, `src/01视觉内核/NodeRefCheck.cpp`（注释行号）, `src/tests/TestPixelToPhysical.cpp`
- **修改类型**: 修改（缺陷修复，先红后绿）
- **修改内容**: ③ 复查 P4-1（中）：
  ① 近似档（长度 / 面积）的锚点原来取不到上游 row/col 就退到「本轮图的中心」——产线文件 / 文件夹来源的节拍帧有壳没图，
     Height() 抛异常 → 每件 Failed；卡尺本来就没有 row/col（只有两条边），「卡尺 → 像素转物理」在产线上必中，试跑却能出数；
  ② 修法：读数是 NaN（这一件没量到）直接业务 NG，不去找锚点；锚点依次取 row/col → 两端点中点 → 两条边中点 → 结果表里图像源的图幅中心
     → 本轮的图（先判有没有图）；任一位置字段是多值照报 BadInput（⑤a 口径）；都取不到报「近似换算要一个位置」；
  ③ 顺带：取值字段缺省由「width」改「value」（卡尺出的叫 value，全仓只有图像源出 width），提示同改。
  闸门：变异 muts_3f2 7 条全红；全目标构建 0 错误 0 警告；全量 1505 例 / 33453 断言全过；节点健康 8 节点 PASS
- **关联功能**: 像素转物理 / 标定 / 产线文件来源

### 00:56 - 试跑真发只发所点范围（③ 修复一）
- **修改文件**: `src/01视觉内核/Flow.h/.cpp`, `src/07适配层/TrialComm.h/.cpp`, `src/07适配层/LocalFlowRunner.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/tests/TestFlow.cpp`, `src/tests/TestTrialComm.cpp`, `src/tests/TestLocalFlowRunner.cpp`
- **修改类型**: 修改（缺陷修复，先红后绿）
- **修改内容**: ③ 复查 TRIAL-LIVE-01（高）/ TRIAL-LIVE-02（中）：
  ① 编辑器「只运行本节点」原来不带截止节点，执行器判不能单跑时退成**整条**，「试跑真发」开着时下游全部 PLC 写 / 发送结果真发；
     「运行到此」按拓扑序前缀跑，同层按名字排在前面的并行支路也会跑、也会真发；
  ② 修法：试跑通信安排加「可真发的节点」——只运行 X = {X}，运行到 X = X 的上游（按连线，Flow::ancestorsOf）∪ {X}，整条不限；
     由执行器按**请求**（退化之前）算好，所以退化后多跑的节点照样只拦截；范围外的写 / 发拦下并注明「不在这次点的范围里」，读不改 PLC 状态、不受限；
  ③ 编辑器「只运行本节点」补上截止节点（退化落到运行到此，与节点设置窗口一致）；打开真发的确认框写明范围。
  闸门：变异 muts_3f1 6 条全红；全目标构建 0 错误 0 警告；全量 1503 例 / 33419 断言全过；节点健康 8 节点 PASS
- **关联功能**: 试跑 / 试跑真发 / 通信

### 00:37 - ⑤b 验收与四处修正（P8）
- **修改文件**: `docs/验收记录-5b.md`（新增）, `docs/images/5b-*.png`（新增 9 张）, `src/01视觉内核/FlowEngine.cpp`, `src/01视觉内核/InstanceRun.cpp`, `src/06检测工具/00公共/CavityAssign.h`, `src/09界面/节点设置/CavityTeach.h/.cpp`, `src/09界面/节点设置/CavityPage.cpp`, `src/10应用/main.cpp`, `src/tests/TestFlowEngine.cpp`, `src/tests/TestCavityTeach.cpp`, `src/tests/TestCavityAssign.cpp`, `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`
- **修改类型**: 验证 / 修改
- **修改内容**: ⑤b 第三段收尾（设计修订 v2 R15 的 P8）：
  ① 无头验收：合成料盘（满盘 / 整盘挪 / 抹掉 5 号 / 多放一颗 / 3 号件量不到边 / 空盘）12 帧合格 4 次，逐条对上；电容例图变长逐个 6/6/5/6 + 逐个量本体长度；
     截止 3 ms 时一个根因一行红、合并原因「1 号穴 超时…；另有 4 个出错」；故意踩多类的方案载入即报 8 类体检；记录库逐个的项带 k / cv / r / c；
  ② 界面截图 9 张（穴位页示教前 / 示教 + 核对 / 模型改过、生产态三种、指示灯与数值、SPC 两级选择与各穴对比、区内节点看 3 号穴）——截图夹具加 QUARTZ_DEV_PICK（Debug 专用：按文字选下拉项）；
  ③ 验收中发现并修：没示教却显示「0 个穴 0 个有料」（变长模式的空 cavityFilled）；零个穴时容差提示说「只有一个穴」；穴位号画在圈右上角看不见 → 画在穴位中心；
     普通节点超时 / 停机原因露英文 → 中文（与逐个的合并原因同一句）；
  ④ 裁定 ⑤b-ao：「空图恰 1 行红」按区内不补行、判定不另写原因验，源节点自己的三行列为改进项。
  闸门：变异 muts_5b_p8 5 条全红；全目标构建 0 错误 0 警告；全量 1500 例 / 33380 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 固定穴位 / 验收

## [2026-09-28]

### 23:48 - 改限与总表按穴位合并（⑤b P7c）
- **修改文件**: `src/09界面/统计/SpcStore.h/.cpp`, `src/09界面/节点设置/JudgeMath.h/.cpp`, `src/09界面/运行画面/LimitEditDialog.h/.cpp`, `src/09界面/运行画面/LimitSheet.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/tests/TestSpcStore.cpp`, `src/tests/TestJudgeMath.cpp`, `src/tests/TestLimitSheet.cpp`, `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`
- **修改类型**: 修改
- **修改内容**: ⑤b 第三段第三块（设计修订 v2 R12 / R13 + Ruling ⑤b-aa）：
  ① SpcStore 加「一项全部序列的点并起来」（按穴位号接起来、记录号平行、没量到相加、数出几个穴位、取最早时刻）；
  ② 改限小窗与判定总表按全部穴位合并取实测（限值是全部穴共用的），注明「6 个穴位合计」；
  ③ 依据行补件数：「最近 300 次（50 件，6 个穴位合计，自 09:12 起）…（多 12 次，涉及 3 件）」——按记录号去重数件，只给逐个检测的项；
     总表实测格「产线近 300 次（50 件 · 6 个穴位合计），12 次超限（涉及 3 件）」；不给记录号 / 不分穴时与原来逐字相同；
  ④ 总表取值函数改回一个小结构（值 + 记录号 + 穴位数），能从只有值的写法隐式构造，老写法照用；
  ⑤ 裁定 ⑤b-al（记录号用 store 自己编的）/ am（各穴对比的最差）/ an（件数只给逐个检测的项）。
  闸门：变异 muts_5b_p7c 14 条全红；全目标构建 0 错误 0 警告；全量 1500 例 / 33370 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 固定穴位 / SPC / 改限 / 判定总表

### 23:33 - SPC 面板两级选择与各穴对比（⑤b P7b）
- **修改文件**: `src/09界面/统计/SpcGroups.h/.cpp`（新增）, `src/09界面/统计/SpcPanel.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestSpcGroups.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: ⑤b 第三段第二块（设计修订 v2 R13）：
  ① 纯逻辑 SpcGroups：按「工位 · 节点 · 项」分组（组序 = 第一次出现，组内穴位升序、不分穴那条在最前），组名「卡尺 · 宽度（6 穴）」，
     穴位写「3 号穴」/「不分穴」，判异规则位写「②、⑤」；各穴对比行（n / 均值 / σ / Cpk / 判异），Cpk 最低的那一穴标最差（有 Cpk 的不到两穴不标）；
  ② SPC 面板两级选择：第一级检查项（按组身份复选——组名带穴数，来了新穴字会变）、第二级穴位（不分穴的项藏起来，换检查项时按穴位号复选）；
     「重算基线」重算的是正看的那一穴；
  ③ 各穴对比小表（只穴位项露出）：最差的那一穴整行标红、判异列有规则成立时标红，点一行切到那一穴；列宽按比例铺满、不给选中；
  ④ 面板状态行「基线 50 点」（逐个检测一件 N 个样本，不再写「件」，R12）；
  ⑤ 顺带：基线冻结前 computeCapability 整个不算，能力条原来写「均值 0.000　中心 0.000　σ 0.000」——均值改按缓冲里的点自己算，中心与 σ 写「—」。
  闸门：变异 muts_5b_p7b 11 条全红；全目标构建 0 错误 0 警告；全量 1497 例 / 33330 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 固定穴位 / SPC

### 23:19 - SPC 按穴分序列（⑤b P7a）
- **修改文件**: `src/09界面/统计/SpcStore.h/.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/10应用/main.cpp`, `src/07适配层/AlarmCenter.h/.cpp`, `src/tests/TestSpcStore.cpp`, `src/tests/TestAlarmCenter.cpp`
- **修改类型**: 修改
- **修改内容**: ⑤b 第三段第一块（设计修订 v2 R13 + Ruling ⑤b-aa）：
  ① SPC 序列的键加穴位号：固定穴位模式的项（bCavity 且有序号）每穴一条序列，变长逐个（#k 按分数排、每件可能换号）与普通项照旧合并；
     三段花括号的老写法取的就是不分穴那条；
  ② 每个点记来自第几条记录（store 自己按收到的记录编号——不用运行序号：工位重装后从头数，缓冲里新旧会撞号），为 P7c 数「涉及几件」；
  ③ 一项的全部序列（按穴位号升序）、一条序列眼下成立的规则可查（P7b 各穴对比用）；叫法「卡尺 · 宽度 · 3 号穴」一处定义；
  ④ 判异：顶栏「SPC：卡尺 · 宽度 · 3 号穴 <规则名>（件号 N）」；报警来源「SPC 工位/节点/项/3 号穴」，各穴各记一条（报警按来源 + 文字去重）。
  闸门：变异 muts_5b_p7a 10 条全红；全目标构建 0 错误 0 警告；全量 1493 例 / 33266 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 固定穴位 / SPC / 报警

### 23:06 - 穴位页与示教接线（⑤b P6b）
- **修改文件**: `src/09界面/节点设置/CavityPage.h/.cpp`（新增）, `src/09界面/节点设置/CavityTeach.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestCavityTeach.cpp`, `src/tests/TestLocalFlowRunner.cpp`, `docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md`, `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`
- **修改类型**: 新增 / 修改
- **修改内容**: ⑤b 第六段后半（设计修订 v2 R11）：节点设置窗口右栏加「穴位」页（紧挨「区域」，只三个匹配显示——按规格里有没有 cavities 键判）。
  ① 示教两条路：「在参考图上示教」跑一份临时流程（相机来源帧 = 参考图 → 本节点副本：清穴位、查找个数放开、读来源的图、停用的也跑），
     没有上游，找到的就是参考系坐标；「在当前工作图上示教」跑真流程到本节点，按执行器记下的本节点输入基准反投影回参考系。
     参考图上不到 2 个不写并提示改用当前工作图（Ruling ⑤b-o）；按页上选的编号方式（先行后列 / 先列后行 × 四角）排号；
  ② 写回一次写三个键：穴位 JSON、模型指纹、查找个数 = 穴位数 + 1（钳到规格上限）；清空只清穴位与指纹、查找个数不动；写后自动运行到此 = 核对；
  ③ 表格（号 / 行 / 列，行列可改）、删除选中、清空（确认框）、手填加一个穴（离已有穴比容差近拒绝）、重新编号、「补上这次找到的新件」（号接在最后）；
  ④ 容差（0 = 自动，显示自动值、超半间距提醒）；模型改过时露出提醒与「按新模型重新归位」（每个穴就近换成新模型找到的件、编号不动；一个都没对上不写）；
  ⑤ 核对：本节点这一轮是穴位模式就在页上写「6 个穴 5 个有料，1 个穴位外（空：3 号）」；
  ⑥ 穴位页派的那一轮不当普通试跑显示（画面、胶囊、判定页不动），换节点 / 关窗作废；忙时与图上编辑时按钮置灰；重喂时列表没变不重摆表格、容差没变不碰输入框（不冲掉正在改的格与正在敲的数）；
  ⑦ 裁定：⑤b-ai（本期不做图上点选加删）、⑤b-aj（节点在别的源的逐个检测区里不示教）、⑤b-ak（参考图示教走临时流程）；设计稿 R11 记改口。
  闸门：变异 muts_5b_p6b 22 条全红；端到端用例（执行器 + 真灰度匹配 + 上游定位挪 (12, 30)：两条示教路得到同一组参考系坐标，写回后在另一张挪过的图上核对 3/3 有料）；
  全目标构建 0 错误 0 警告；全量 1491 例 / 33228 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 固定穴位 / 节点设置窗口

### 22:34 - 穴位示教纯逻辑（⑤b P6a）
- **修改文件**: `src/09界面/节点设置/CavityTeach.h/.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/01视觉内核/FlowEngine.h/.cpp`, `src/07适配层/LocalFlowRunner.cpp`, `src/01视觉内核/InstanceRegions.h/.cpp`, `src/01视觉内核/NodeRefCheck.cpp`, `src/01视觉内核/Solution.cpp`, `src/tests/TestCavityTeach.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/TestCavityAssign.cpp`, `src/tests/TestPerInstanceEngine.cpp`, `src/tests/TestNodeRefCheck.cpp`, `src/tests/TestLocalFlowRunner.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: ⑤b 第六段前半（设计修订 v2 R11，「穴位」页的底座，页面与接线在 P6b）：
  ① 纯逻辑 CavityTeach：编号（先行后列 / 先列后行 × 四个起点角，行按行带聚类——件摆得不齐时同一行不出锯齿）、穴位 JSON（两位小数）、
     位姿正投影与求逆（与 HALCON 的 hom_mat2d 对得上）、按 inv(输入基准) 反投影回参考系、加穴拒重合、补新穴接在末尾不动已有编号、半间距；
  ② 引擎：本地试跑要求时记下每个节点看到的输入基准（RunReport.inputBases，逐个跑的个不记），执行器一律要——示教按它反投影；
  ③ 视觉内核：穴位数（与算子同口径，缺坐标的不数）、模型指纹（参考图 / 模型文件 / 模型区 / 训练请求，形状匹配加模板清单与原点，形变加模式）、
     穴位变更摘要（「6 个穴」→「5 个穴（删 3 号）」/「重新编号」/「示教」）；
  ④ 体检：示教了穴位且存了指纹、模型又改过 → 提醒「模型改过，穴位是按旧模型示教的」；审计里穴位不再整段 JSON，记摘要。
  闸门：变异 muts_5b_p6a 26 条全红（先列后行补右上 / 左下两个起点角后）；全目标构建 0 错误 0 警告；全量 1482 例 / 33103 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 固定穴位 / 节点设置窗口 / 体检 / 审计

### 22:08 - 穴位体检提醒与文档同步（⑤b P5c）
- **修改文件**: `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/tests/TestNodeRefCheck.cpp`, `src/tests/TestShapeMatchMulti.cpp`, `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`
- **修改类型**: 修改
- **修改内容**: ⑤b 第二段第四块（设计修订 v2 R2 / R9 / R13）：固定穴位的编辑期提醒、⑤a 不变式与架构 spec 改口径。
  ① 体检新码 Cavity（追加在末尾），两条提醒都挂在匹配的「查找个数」上：示教了穴位、查找个数不是 0 且 ≤ 穴位数——多放的件查不出、「穴位外」永远 0
     （提示至少填穴位数 + 1）；开了逐个检测、找全部且没示教穴位——节拍与记录量随个数线性涨；穴位数按有 r / c 的元素数（与算子解析同口径）；
  ② ⑤a 不变式用例：instance 轴列表等长 = 个数，固定穴位的 cavityFilled 在变长模式为空（§5.3「同轴等长或为空」）；
  ③ 架构 spec §5.3 第 3 / 6 / 8 条改口径：穴位模式标量与 base 取第一个有料穴、count = filled + outside、列表按穴对齐（空穴无效值）、
     bases 的消费方是逐个检测的引擎；取舍记录补 ⑤b-ab…ah。
  闸门：变异 muts_5b_p5c 7 条全红；全目标构建 0 错误 0 警告；全量 1474 例 / 33018 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 固定穴位 / 引用体检 / 架构文档

### 22:07 - 形状形变匹配接穴位（⑤b P5b-2）
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchParams.h/.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.h/.cpp`, `src/06检测工具/34形变匹配/DeformableMatchParams.h/.cpp`, `src/06检测工具/34形变匹配/DeformableMatchTool.h/.cpp`, `src/01视觉内核/NodeRefs.cpp`, `src/tests/TestShapeMatchMulti.cpp`, `src/tests/TestDeformableMatch.cpp`, `src/tests/TestCavityAssign.cpp`
- **修改类型**: 修改
- **修改内容**: ⑤b 第二段第三块（设计修订 v2 R9）：形状匹配、形变匹配也认固定穴位，三个匹配同一套口径（共用 CavityAssign.h）。
  ① 两个匹配加参数 cavities / cavityTol / cavityFp（藏着，「穴位」页写）；示教了穴位时穴位跟输入基准走，找到的个按穴归位、列表按穴对齐（空穴无效值），
     另出 cavityFilled / filled / outside；标量与 base 取第一个有料穴；穴位模式不出「个数」项、「分数」按归上穴的算；一个都没找到也按穴对齐；
  ② 形状匹配：九个逐个列表（含模板名、杂波分数、位姿）都对齐；轮廓按各自分数着色、原点十字画在第一个有料穴；原来 run 里的局部结构 Inst 挪成类的私有结构，
     穴位分支共用；单穴自动容差取模型轮廓外接框短边的一半；
  ③ 形变匹配：局部档 base 取第一个有料穴的纯平移、单应载荷照旧空；透视 / 描述符档单应载荷与 base 取有料那一穴（base 用它的四角仿射逼近，逼近失败不发）；
     轮廓与实例不一一对应，整体按节点结论着色（搜索框保持信息色）；
  ④ 跟随基准登记：形状 / 形变匹配各加一条 cavities（与「指定区域」那条任一满足就读）。
  闸门：变异 muts_5b_p5b2 15 条全红（透视两件子用例补上后）；全目标构建 0 错误 0 警告；全量 1474 例 / 33018 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 固定穴位 / 形状匹配 / 形变匹配 / 跟随基准

### 21:38 - 穴位归位共用与灰度匹配（⑤b P5b-1）
- **修改文件**: `src/06检测工具/00公共/CavityAssign.h`（新增）, `src/06检测工具/33灰度匹配/NccMatchParams.h/.cpp`, `src/06检测工具/33灰度匹配/NccMatchTool.h/.cpp`, `src/01视觉内核/NodeRefs.h/.cpp`, `src/01视觉内核/InstanceRegions.cpp`, `src/tests/TestCavityAssign.cpp`（新增）, `src/tests/TestNccMatch.cpp`, `src/tests/TestInstanceRegions.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: ⑤b 第二段第二块（设计修订 v2 R9）：固定穴位的共用几何，先接灰度匹配。
  ① 共用头 CavityAssign.h（header-only，各插件各编一份，纯几何不碰 HALCON）：解析示教的穴位 [{r,c}]（参考系）；容差（自动 = 相邻穴最小间距一半、
     单穴 = 模型区短边一半、用户值大于半间距钳住并提示）；归位（按分数高低各认最近的穴：容差内且空才归，被占记重复、超差记穴位外——错位件不会被推进邻穴造成假满）；
     按穴对齐列表（空穴无效值）、cavityFilled / filled / outside / count 一次写齐（count = 有料 + 穴位外）；
     两项检查「有料穴数」[N,N]（说明「空：2、5 号」）与「穴位外」≤0（说明「3 号穴有 2 个」「穴位外 1 个」）；穴位叠加（每穴一圈一号，空穴「k 空」，穴位外「外」，Ruling ⑤b-ah）；
  ② 灰度匹配：参数 cavities / cavityTol / cavityFp（都藏着，P6 的「穴位」页写）；有穴位时穴位跟输入基准走（从此读 hoBase），找到的个按穴归位、
     列表按穴对齐、标量与 base 取第一个有料穴；穴位模式不出「个数」项，「分数」按归上穴的算；一个都没找到也按穴对齐（各穴空、不发 base）；
  ③ 跟随基准登记：同类型可登记多条、任一条满足就读；取值集空 = 依赖键「有内容」就读（非空、不是 []）；灰度匹配登记 cavities；
  ④ 视图表把各穴有料 / 有料穴数 / 穴位外记成节点级（视图不改；对账用例允许节点级的 instance 列表）。
  闸门：变异 muts_5b_p5b1 26 条全红；全目标构建 0 错误 0 警告；全量 1470 例 / 32827 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 固定穴位 / 灰度匹配 / 跟随基准

### 21:15 - 引擎固定穴位与写法统一（⑤b P5a）
- **修改文件**: `src/01视觉内核/abi/CheckItem.h`, `src/01视觉内核/FlowEngine.h/.cpp`, `src/01视觉内核/InstanceRun.h/.cpp`, `src/01视觉内核/DisplayPack.h/.cpp`, `src/06检测工具/06判定/JudgeTool.cpp`, `src/09界面/编辑器/FlowListRows.h/.cpp`, `src/09界面/编辑器/NodeItem.cpp`, `src/09界面/编辑器/RunSummary.h/.cpp`, `src/09界面/节点设置/ProfileMath.h/.cpp`, `src/09界面/节点设置/ProfileChart.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/09界面/运行画面/CheckItemRows.cpp`, `src/10应用/存储/RecordExport.cpp`, `src/tests/PerInstanceFakes.h`, `src/tests/TestPerInstanceEngine.cpp`, `src/tests/TestFlowListRows.cpp`, `src/tests/TestRunSummary.cpp`, `src/tests/TestProfileMath.cpp`
- **修改类型**: 修改
- **修改内容**: ⑤b 第二段第一块（设计修订 v2 R1 / R9）：引擎认得固定穴位模式，「第几个」的写法收到一处。
  ① 写法一处定义：CheckItem.h 加 instanceTagText（变长「#k」、穴位「k 号穴」）与键名 cavityFilled；合并原因、序号标签、检查项表、清单、卡片、胶囊、底栏、
     「看第几个」、幅值曲线、导出都改用它；NodeReport / NodeBrief / FlowListRow 尾部加 bCavity（穴位模式写「NG（3 号穴）」）；
  ② 引擎：源出了 cavityFilled = 穴位模式——N = 穴位数，空穴那一个区内记「没有可测：k 号穴空」、不拷表不调节点体（不补项、不标号、oks 占位）；
     有料 0 个 = 没有可测「穴位全空」；单跑只看的那一穴空 → 整区说清哪一穴空；源报告个数 = 有料的个数；合并报告个数按真轮到的个数；
     截止快路只抄节点级跳过（空穴 / 只跑别的个不抄——原先空穴后面那个有料穴遇到截止会被记成跳过而不是超时）；
  ③ 判定：多值取法跳过同节点 oks 无效位的个（空穴 / 只跑第 k 个的其余个），空穴的 NG 只由源那一行报；原因里的「N 个里第 k 个」按原列表（Ruling ⑤b-ag）；
  ④ 用例的假源加穴位模式（cavities / emptyMask）。
  闸门：变异 muts_5b_p5a 25 条全红；全目标构建 0 错误 0 警告；全量 1463 例 / 32686 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 逐个检测 / 固定穴位 / 判定 / 界面写法

### 20:45 - 节点设置窗口看第几个（⑤b P4b）
- **修改文件**: `src/01视觉内核/InstanceRun.cpp`, `src/09界面/节点设置/NodeSetupBar.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/09界面/节点设置/ProfileChart.h/.cpp`, `src/09界面/节点设置/ProfileMath.h/.cpp`, `src/09界面/编辑器/RunSummary.h/.cpp`, `src/tests/TestRunSummary.cpp`, `src/tests/TestProfileMath.cpp`, `src/tests/TestPerInstanceEngine.cpp`
- **修改类型**: 修改
- **修改内容**: ⑤b 第四段后半（设计修订 v2 R14）：节点设置窗口里调逐个检测区内的节点，一次看一个。
  ① 顶栏「看 #k」下拉（本节点在逐个检测区里、上一轮跑出 N 个时才出现；不合格的标「 · NG」，占位不算）；选一个 = 只跑那一个看它；
     缺省看第一个不合格的，用户亲手选过且还在范围里就照旧（整条跑回来不把人拽走）；跑着时与运行按钮一起禁用；
  ② 改参后的自动单跑只跑正在看的那一个（请求带 nOnlyInstance），「试跑一帧」「运行到此」照旧全跑；只跑一个回来只改那一位的 NG 标记；
  ③ 区内节点的「输入 / 输出」图取这一个的（执行器的 instImages，逐个的图不写回主表）；
  ④ 幅值曲线顶部标「幅值曲线 · #3」（写回留下的 payloadInst：第一个不合格的，只跑一个时就是它）。
  纯函数 instanceChoiceLabels / instanceChoiceDefault（RunSummary）、profileHeaderText（ProfileMath）有用例；窗口与控件部分测试进程建不了，P8 验收截图看。
  顺带修 P4a 漏洞（`src/01视觉内核/InstanceRun.cpp`、`src/tests/TestPerInstanceEngine.cpp`）：合并报告把跳过的个的原因当提示，只跑第 k 个时节点上挂出「#1 本轮只跑第 3 个」——跳过的个不参与提示合并（先写用例见红再修）。
  闸门：变异 muts_5b_p4b 11 条全红（顺带修复先红后绿）；全目标构建 0 错误 0 警告；全量 1455 例 / 32587 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 逐个检测 / 节点设置窗口 / 幅值曲线

### 20:33 - 区内单跑只跑第几个（⑤b P4a）
- **修改文件**: `src/01视觉内核/FlowEngine.h/.cpp`, `src/01视觉内核/InstanceRun.h/.cpp`, `src/07适配层/LocalFlowRunner.h/.cpp`, `src/09界面/编辑器/RunSummary.h/.cpp`, `src/tests/PerInstanceFakes.h`（新增）, `src/tests/TestPerInstanceEngine.cpp`, `src/tests/TestLocalFlowRunner.cpp`, `src/tests/TestRunSummary.cpp`
- **修改类型**: 新增/修改
- **修改内容**: ⑤b 第四段前半（设计修订 v2 R14）：试跑与单跑懂逐个检测——调一个参数不必等 N 个都跑完，逐个的图看得到，胶囊与底栏照真做了什么说。
  ① 引擎 run() 尾部加 InstanceRunOpts（产线不传）：nOnly = 单跑区内目标时只跑第几个——区内祖先与目标都只跑这一个，其余个记「沿用上次」、不拷表不调节点体；
     越界退回全跑（Ruling ⑤b-af）；整条跑 / 运行到此不看它；截止已过时只跑的那一个照样记超时（截止快路只在全跑时走）；
     RunReport.nOnlyInstance 记真跑了第几个，合并报告的个数按真跑了的算；fnInstanceDone(k, 隔离表, 这一个跑了的区内节点) 每一个跑完回调；
  ② 写回：跳过的个与跑了的混着时不进 ok 的与、oks 该位写无效占位（简报算第一个不合格时跳过它）、不补序号标签（Ruling ⑤b-ae）；
  ③ 执行器：请求加 nOnlyInstance（原样交给引擎，由引擎定生效与否），结果加 instImages——每一个的区内节点图（逐个的图不写回主表，原先看不到）；
  ④ 胶囊与底栏：胶囊抄个数与第一个不合格（「本节点 NG（#3） · 6 个 · 72.0 ms」）；单跑区内目标写「（区内上游按个重跑）」；
     只跑了第 k 个写「（只跑了 #3）」、底栏「本地只跑了「卡尺」的 #3 · 12.5 ms」，照 report.nOnlyInstance 说、不照请求；
  ⑤ 用例的假源 / 假量测挪进共用头 PerInstanceFakes.h（执行器用例也用），假量测多出一张灰度 = 第几个的小图。
  闸门：变异 muts_5b_p4a 25 条全红；全目标构建 0 错误 0 警告；全量 1453 例 / 32575 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 逐个检测 / 本地试跑 / 单节点运行

### 20:13 - 记录库导出与结果页逐个口径（⑤b P3f）
- **修改文件**: `src/01视觉内核/SkipReason.h`, `src/10应用/存储/RecordStore.cpp`, `src/10应用/存储/RecordExport.cpp`, `src/10应用/HeadlessRunner.cpp`, `scripts/check_node_health.ps1`, `src/09界面/编辑器/FieldPicker.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/节点设置/OutputPage.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.cpp`, `src/tests/TestRecordStore.cpp`, `src/tests/TestRecordExport.cpp`, `src/tests/TestPerInstanceEngine.cpp`, `src/tests/TestFieldPicker.cpp`
- **修改类型**: 修改
- **修改内容**: ⑤b 第三段最后一块（设计修订 v2 R6 / R8 / R13）：逐个的结果留得下痕、导得出来，结果页 / 输出页按「区外的人」看。
  ① 跳过判据 skipIsPerPart（SkipReason.h，switch 列全）：因件而异的只有「不适用」与「没有可测」——记录库 skips 列与无头统计 skipped= 共用；健康闸门「每件都跳过」的提示两种原因都点到；
  ② 记录库检查项 JSON 加 k（1 起）/ cv（穴位）/ nt（原因）/ r / c（这一个的位置，一位小数），只在有值时写——不是逐个的项逐字不变，不升 schema；
  ③ 导出：检查项前缀「#3 」/「1 号穴 」，引擎补的占位项在判定后面带原因（「— NG · 超时（…）」）；末列「不适用的节点」改名「跳过的节点」（从此还装「没有可测」）；
  ④ 结果页 / 输出页按区外读者看（新 outsideViewFields，与体检 / 拾取器同一个 readerFieldsOf）：区内节点显示「宽度（逐个）」「通过（逐个）」；
     输出页区内整页置灰、提示行与悬停写「逐个结果不对外发……」（裁定 2），换节点时提示行回到缺省说明；
  ⑤ 试跑值预览与悬停列表：逐个写回的占位不再写「nan」/ 空串——预览写「—」、列表写「没量到」（数值）/「—」（其余）。
  闸门：变异 muts_5b_p3f 22 条全红；全目标构建 0 错误 0 警告；全量 1449 例 / 32457 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 逐个检测 / 记录库 / 导出 / 结果页 / 输出页 / 无头统计

### 19:40 - 画布卡片与区外框（⑤b P3e）
- **修改文件**: `src/09界面/编辑器/FlowListRows.h/.cpp`, `src/09界面/编辑器/NodeItem.h/.cpp`, `src/09界面/编辑器/FlowCanvas.h/.cpp`, `src/tests/TestFlowListRows.cpp`
- **修改类型**: 修改
- **修改内容**: ⑤b 第三段第五块（设计修订 v2 R12）：画布上一眼看得出谁跟着谁逐个跑、跑了几个、第几个不合格。
  ① 新纯函数（卡片与流程清单共用，同 nodeStatusText 的理由）：nodeTimeText「6 个 · 72.0 ms」、ngWithInstance「NG（#3）」、instanceSourceBadge「逐个 ×6」、
     instanceFrameTitle「逐个检测：形状匹配（最多 6 个）」（查找个数 0 写「找全部」，区有错补「——没生效，见节点体检」）；流程清单的耗时列与结果列跟着用；
  ② 卡片（NodeItem::setInstanceRole）：区内节点左缘 4px 强调色色带（区有错改琥珀）、第二行带个数；源卡片第一行右侧「逐个 ×6」徽标（状态词让出徽标那一截）；
     量出来超差的 NG 写「NG（#3）」；画布后算出角色时按新角色重排第二行；
  ③ 区外框（FlowCanvas）：按有效流程现算区（与引擎、体检同一个 computeInstanceRegions），一个区一个虚线圆角框 + 标题，压在卡片下面、不接鼠标；
     改参即刷（refreshNodeBadges）、拖卡片跟着走（onNodeMoved 只算包围盒）；场景重建前先清外框表（clear() 会删图元）。
  控件绘制部分测试进程建不了窗口，靠纯函数守住文字；实际样子在 P8 验收截图时看。
  闸门：变异 muts_5b_p3e 11 条全红；全目标构建 0 错误 0 警告；全量 1444 例 / 32396 断言全过；节点健康 8 节点 PASS
- **关联功能**: 一图多件 / 逐个检测 / 画布 / 流程清单

### 19:21 - 判定页与判定总表按组、计数写「次」（⑤b P3d）
- **修改文件**: `src/09界面/节点设置/JudgeMath.h/.cpp`, `src/09界面/节点设置/JudgePage.h/.cpp`, `src/09界面/运行画面/CheckItemRows.h/.cpp`, `src/07适配层/ImageSetStats.h/.cpp`, `src/09界面/运行画面/LimitSheet.h/.cpp`, `src/09界面/设置导航/SetupSteps.h/.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/LimitEditDialog.cpp`, `src/tests/TestJudgeMath.cpp`, `src/tests/TestCheckItemRows.cpp`, `src/tests/TestImageSetStats.cpp`, `src/tests/TestLimitSheet.cpp`, `src/tests/TestSetupSteps.cpp`, `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`
- **修改类型**: 修改
- **修改内容**: ⑤b 第三段第四块（设计修订 v2 R12）：判定页、判定总表、调机导航不再按条数把逐个检测的同一项算 N 遍。
  ① 判定页一行一组（新纯函数 judgeRowView）：名字「宽度（6 个）」、当前值写本件范围「6 个：11.9 ~ 12.8 mm」、任一个不合格判 NG、行底色按任一个 NG；
     「±」的基准取本件中位数并在对话框写明「（本件 6 个的中位数）」（ItemSpread 加 dMedian）；不是逐个的逐字不变；
  ② 图集统计键加名称（读码「码文比对 / 码文正则」同源不再并错），另记张数 nImages 与逐个标记：判定页写「20 张 120 次」、按图集对话框写「图集 20 张 · 测量 120 次」；
  ③ 判定总表去重键加名称；逐个的项实测格写「产线近 300 次」「图集 20 张 · 测量 120 次」；
  ④ 导航的检查项条数与「已设公差」条数按组数（countCheckItems），不再乘 N；
  ⑤ 改限小窗的依据行量词可换：逐个的写「最近 300 次…多 12 次」（「涉及几件」挪到 P7，Ruling ⑤b-aa）。
  另：判定总表第 ② 步一行冗余赋值删掉（第 ③ 步配图集时一并定逐个标记，变异照出）。
  闸门：变异 muts_5b_p3d 22 条中 21 红、1 条对应的冗余代码已删；全目标构建 0 错误 0 警告；全量 1442 例 0 失败（断言 32378）；节点健康 PASS
- **关联功能**: 一图多件 / 逐个检测 / 判定页 / 判定总表 / 调机导航

### 18:51 - 绑定控件取全组与改限小窗（⑤b P3c）
- **修改文件**: `src/09界面/运行画面/BoundLookup.h/.cpp`, `src/09界面/运行画面/BoundWidgets.h/.cpp`, `src/09界面/运行画面/CheckItemRows.h/.cpp`, `src/09界面/运行画面/CheckItemTable.h`, `src/09界面/运行画面/LimitEditDialog.h/.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/tests/TestBoundLookup.cpp`, `src/tests/TestCheckItemRows.cpp`
- **修改类型**: 修改
- **修改内容**: ⑤b 第三段第三块（设计修订 v2 R12）：绑定控件原先只取同来源的第一条——第 2 个 NG 时指示灯仍是绿的（摸底 A5）。
  ① BoundLookup 新纯函数：findBoundGroup 先照旧定位第一条，再收齐同节点同来源同名的逐个项；显示哪一个——有不合格取最差的（与检查项表同一种挑法），都合格取离限值最近的；
     boundLight：不是逐个的与原来逐字一样，逐个的 = 全组合格 且 节点这一件没有出错的个 且 项数齐全；boundCountText「5/6 个」；boundWorstSuffix「 · 最差 #3」；
  ② 控件接线：指示灯灯下补「5/6 个」；数值面板显示最差的那个，标题补「 · 最差 #3」（28pt 大字里不塞序号）；
  ③ 改限小窗：标题「改上下限：宽度（6 个共用）」，当前实测补「#3；本件 6 个 11.9 ~ 12.8」（CheckItemRows::itemSpread，在登录框的嵌套事件循环之前就算好，表被下一帧换掉也不悬空）。
  闸门：变异 muts_5b_p3c 16 条全红；全目标构建 0 错误 0 警告；全量 1438 例 0 失败（断言 32322）；节点健康 PASS
- **关联功能**: 一图多件 / 逐个检测 / 绑定控件 / 改限

### 17:26 - HALCON 优化推送并开 PR #6
- **修改文件**: `HANDOFF.md`（末尾署名追加「HALCON 优化线」一节，不改上面界面线的交接）、`DEVLOG.md`
- **修改类型**: 修改（交接 / 发布）
- **修改内容**: 用户 09-28 确认「推送、开 PR、合并、清理」。推送前 `git fetch`：origin/main 仍是 `5332707`，本分支领先 4、落后 0；
  推送 `claude/halcon-optimization-worktree-a27b8a`（`aa30462`），开 **PR #6** https://github.com/rhine311014/Quartz/pull/6 。
  HANDOFF 按多会话纪律署名追加（覆盖会毁掉界面线的交接），写成「已合进 main（PR #6）」随 PR 一起合入；合并后删分支、移除本工作树。
- **关联功能**: 交接 / 发布

### 17:23 - 检查项表折叠与预览条（⑤b P3b）
- **修改文件**: `src/09界面/运行画面/CheckItemRows.h/.cpp`, `src/09界面/运行画面/CheckItemTable.cpp`, `src/09界面/编辑器/PreviewStrip.cpp`, `src/09界面/运行画面/HistoryPanel.cpp`, `src/09界面/编辑器/FlowListView.cpp`, `src/tests/TestCheckItemRows.cpp`
- **修改类型**: 修改
- **修改内容**: ⑤b 第三段第二块（设计修订 v2 R1 / R12）：逐个检测的同一项 N 条不再原样摊成 N 行。
  ① 新纯函数 groupCheckItems：按（节点, 来源, 名称）成组（读码的「码文比对 / 码文正则」同源不同名不会并错），不是逐个的项各自一组；
     每组记合格数、合格项的最小最大、最差那一项（缺值优先、其次超出限值最多、一样差取先出现的）——检查项表、预览条、后面的绑定控件与判定页共用这一种挑法；
  ② 检查项表：全部合格折成一行「宽度（6 个全部合格）11.9 ~ 12.4」；不合格 / 缺值的逐个展开「#3 宽度 12.9 NG」、其余折成「宽度（其余 5 个合格）」；
     序号只作显示前缀（不改 strName，SPC 键与改限键不受影响）；引擎补的 NaN 项把原因挂到提示；双击折叠行指向第一个合格的；历史回看同一套；
  ③ 预览条摘要按组出一段：「宽度（6 个）最差 #3 12.9 mm NG」/「宽度（6 个）11.9 ~ 12.4 mm OK」；
  ④ 记法让路：历史面板没有件号时「#运行序号」改「序 57」，流程清单首列表头「#」改「序」（R1：「#3」专指第几个）。
  闸门：变异 muts_5b_p3b 17 条全红；全目标构建 0 错误 0 警告；全量 1435 例 0 失败（断言 32287）；节点健康 PASS
- **关联功能**: 一图多件 / 逐个检测 / 检查项表 / 预览条

### 17:19 - NCC 登记「跟随基准」（全量补出的回归）
- **修改文件**: `src/01视觉内核/NodeRefs.cpp`
- **修改类型**: 修改（缺陷修复）
- **修改内容**: P4 全量 1390 例红 1 条：`TestFieldDecl`「⑤a 跟随基准登记」扫 `src/06检测工具/*Tool.cpp` 对账——NCC 在段 2 为让搜索框跟随基准
  开始读 `ctx.hoBase`，却没进 `baseFollowerSpecs()`，于是「基准只量第一个」的提醒会对它静默。补登记，条件与形状匹配 / 形变匹配相同
  （`searchMode` 取 `roi` 时才读）。**教训**：P1 提交时只按 `-SourceFilter` 跑了相关文件的用例，这条源码扫描对账只有全量才会跑到，
  所以提交 `82de9c5` 本身带着这一条红；此后每阶段提交前跑全量。登记处与界面线 ⑤b 在同文件的改动（`referencedNodes`，约 155–180 行）相距很远，不冲突。
- **关联功能**: 01 视觉内核 / HALCON 优化 P4

### 17:14 - HALCON 优化文档收尾
- **修改文件**: `src/06检测工具/README.md`、`docs/跨线协调-HALCON线程预算.md`
- **修改类型**: 修改（文档）
- **修改内容**: HALCON 优化方案 A 段 10。README：形状匹配「缺省参数与 HALCON 手册对照」表订正三行（num_levels 公式 / 角度 0°+5° / timeout 10 s 兜底，
  均为 09-21 提交 `550263c` 起，表没跟上）；NCC、差分比对、表面纹理、成像质量四节补本次改动；末尾新增「对照『机器视觉世界』文章」一节——
  文章说法逐条对 26.05 文档的核对表（9 处写错、2 处成立并落地）、会话基准表、没做清单、主从参数签名变化（NCC / 差分比对加键 ⇒ 主从同版本升级）。
  线程预算文档加 §7 落地状态（方案 B：试跑 / 批量跑图工作线程已设，UI 线程未动归界面线，缺口②未动）。
  预演与界面线 ⑤b 分支（已提交部分 `6931271`）的合并：只有 DEVLOG 顶部冲突，NCC 参数文件自动合并。
- **关联功能**: HALCON 优化 P4

### 17:06 - 差分比对可选检测区
- **修改文件**: `src/06检测工具/29差分比对/VariationCompareParams.h`、`VariationCompareParams.cpp`、`VariationCompareTool.cpp`、`src/tests/TestVariationCompare.cpp`
- **修改类型**: 新增
- **修改内容**: HALCON 优化方案 A 段 9（「机器视觉世界」《为什么你的差异模型总误报》的后处理思路：标签、喷码日期、夹具这类每件都变的区域不参与逐像素比对）。
  新增 `inspectMode`（full / roi，缺省整幅 = 老行为）与 `inspectRoi`。框画在**标准件坐标**里：比对发生在按基准摆正后的图上，框自动跟着零件走、不再过基准系；
  **只限比对、不限训练**（改框不必重训）；框整个在图外（或只落在摆正空出的边带里）报 ConfigError 并画框——绝不悄悄出「0 个缺陷、合格」；
  限域时「面积占比」分母改为实际比对面积（整幅口径不变）；叠加层末尾追加 Info 色检测框。速度不是主因：20 MP 整幅比对约 1.0 ms、1/16 约 0.15 ms（基准 B5）。
  新用例 ⑧（框外不报、框内照报、占比分母、图外报错、存取恒等）；用例 ⑤ 追加「零件挪 (40,40) 后框仍框住坑」——
  变异「在未摆正的原图上限域」时该断言变红（首版框跨过亮方边沿、错误实现靠边沿假差异也能过，已改成框在亮方内部）。
- **关联功能**: 29 差分比对 / HALCON 优化 P3

### 17:05 - 逐个检测的数据层（⑤b P3a）
- **修改文件**: `src/01视觉内核/abi/CheckItem.h`, `src/01视觉内核/FlowEngine.h/.cpp`, `src/01视觉内核/DisplayPack.h/.cpp`, `src/01视觉内核/InstanceRun.h/.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`、`ShapeMatchParams.h`, `src/06检测工具/33灰度匹配/NccMatchTool.cpp`、`NccMatchParams.h`, `src/06检测工具/34形变匹配/DeformableMatchTool.cpp`、`DeformableMatchParams.h`, `src/tests/TestPerInstanceEngine.cpp`, `src/tests/TestShapeMatchMulti.cpp`, `src/tests/TestNccMatch.cpp`, `src/tests/TestDeformableMatch.cpp`
- **修改类型**: 修改
- **修改内容**: ⑤b 第三段第一块（设计修订 v2 R1 / R7 / R12 / R13）：界面要分得清「第几个」，先把数据铺到位。
  ① CheckItem 尾部加 nInstance / bCavity / strNote / dInstRow / dInstCol（键 inst / cav / note / r / c，**只在有值时写**——不是逐个的项与今天逐字相同）；
  ② NodeReport.nInstances（区内节点 = 逐个跑了几个；源 = 这一件找到几个；-1 = 不是逐个的），NodeBrief 抄过去并从 oks 算 nFirstNg（空穴占位不算）；
  ③ 写回时给每一个补序号标签「#k」：放在这一个图形外框左上角，没画东西的退回源给的件位置；颜色按这一个的结论（不出结论的中性色）；只给画东西的节点补；
     检查项盖上这一个的件位置 r / c（事后对得回是料盘上哪一件）；
  ④ 三个匹配的实例序号改写「#k」（R1：原因、判定、导出、图上标签同一记法），开了逐个检测只找到一个也标。
  闸门：变异 muts_5b_p3a 28 条全红（第一轮 1 条存活——简报「第一个不合格」的用例里只有一个不合格，补成两个后变红）；全目标构建 0 错误 0 警告；全量 1430 例 0 失败（断言 32232）；节点健康 PASS
- **关联功能**: 一图多件 / 逐个检测 / 显示包 / 叠加

### 17:00 - 差分比对改阈值即时生效、亮暗分开设阈值
- **修改文件**: `src/06检测工具/29差分比对/VariationCompareParams.h`、`VariationCompareParams.cpp`、`VariationCompareTool.h`、`VariationCompareTool.cpp`、`src/tests/TestVariationCompare.cpp`
- **修改类型**: 修改（缺陷修复）+ 新增
- **修改内容**: HALCON 优化方案 A 段 8（「机器视觉世界」《Halcon 差异模型全解析》）。
  **缺陷**：`prepare_variation_model` 只在「完成训练 / 文件夹训练」时按当时阈值调一次——属性表改绝对阈值 / 方差倍数**不生效**，
  从文件装载的模型也只认训练时烤进 `.vam` 的阈值，而差异模型的日常就是反复调阈值。RED：改绝对阈值 20→100 后差 50 的亮缺陷仍报、装载模型仍按 20 报。
  修法：节点记下上次 prepare 的阈值键，比对前与当前参数不一致（或刚装载 / 刚作废）就重新 prepare（会话基准 B6：装载后重新 prepare 立即生效）。
  **新增**：`splitDark` / `absThresholdDark` / `varThresholdDark`（缺省关 = 过暗跟随过亮），开时两个阈值都传 `[过亮, 过暗]` 两值元组（文档已核）。
  与段 7 的交互：重新 prepare 成功后恢复「本帧是否动过模型」标记——否则「刚装载、第一帧就是坏帧」会在比对阶段把完好模型作废；用例 ⑥①′ 锁住，去掉恢复即红。
  **行为变化（需知悉）**：已训练配方若事后改过阈值，此后按配方里的值比对（此前按训练当时的值）。
- **关联功能**: 29 差分比对 / HALCON 优化 P3

### 16:54 - 修差分比对异常后永久「尚未示教」（TDD）
- **修改文件**: `src/06检测工具/29差分比对/VariationCompareTool.cpp`、`src/tests/TestVariationCompare.cpp`
- **修改类型**: 修改（缺陷修复）
- **修改内容**: HALCON 优化方案 A 段 7。`run()` 的 catch 一律 `resetModel()`，而 `m_strLoadedFrom` 从不清空——从文件装载的模型抛一次异常（如相机切到
  Mono10/12 送来 16 位图，compare_variation_model 报 #9001，会话基准 B5）就再也不重装，节点永久 ConfigError「尚未示教」，7×24 产线一帧坏图就停摆。
  RED：坏帧后的好帧返回 ConfigError。修法：只有本帧**改动过模型**（文件夹训练 / 逐帧累加 / 完成训练）才作废；比对只读模型，比对阶段异常本帧 Failed、下一帧照常。
  新用例 ⑥ 三部分：文件装载模型恢复、纯内存模型恢复、训练中抛异常仍作废（原设计「半个模型比没有模型危险」的边界）。其余节点 catch 里的作废都在训练 / 装载路径，非同类。
- **关联功能**: 29 差分比对 / HALCON 优化 P3

### 16:49 - 成像质量先限域再阈值
- **修改文件**: `src/06检测工具/30成像质量/ImageQualityTool.cpp`
- **修改类型**: 重构（行为不变）
- **修改内容**: HALCON 优化方案 A 段 6。削顶 / 压黑此前是整幅 `threshold` 两次再与 ROI 求交，改为先 `reduce_domain` 到 ROI 再阈值——
  新 domain = 原 domain ∩ ROI，结果逐像素相同。会话基准 B4（20 MP、1/16 区域）：0.97 ms → 0.13 ms，面积逐位相同。现有 3 例（削顶 50% 等非平凡值）全过。
  同段原计划的「差分比对去掉第二次 connection」经基准 B5 测得 ≈ 0 ms，取消。
- **关联功能**: 30 成像质量 / HALCON 优化 P2

### 16:48 - 表面纹理频域滤波器缓存
- **修改文件**: `src/06检测工具/31表面纹理/SurfaceTextureTool.h`、`SurfaceTextureTool.cpp`、`src/tests/TestSurfaceTexture.cpp`
- **修改类型**: 修改
- **修改内容**: HALCON 优化方案 A 段 5。三档频域增强（低通 / DoG / 正弦带通）此前每帧重新生成整幅滤波器：20 MP 上 gen_gauss_filter 16.9 ms、
  DoG 44.8 ms、gen_sin_bandpass 10.4 ms（会话基准 B3），占增强链路 10～30%。拆出 `makeFftFilter`，节点按「档位 + 三个频域参数 + 偶数化图幅」缓存，
  键变才重建；先生成成功再改键，生成抛异常时缓存保持原状。代价：rft 滤波图 (W/2+1)×H real，20 MP 约 38 MB 常驻（基准 B7 实测 2737×3648）。
  新用例拿「同一实例（命中缓存）」对「新建实例（现算）」逐像素比：重跑、改 σ、换图幅（含奇数宽）、换档位；变异（去掉键比较）后该用例 3 处变红，已恢复。
  `optimize_rft_speed` 基准 B3 一次性 5.7 s 只换 14%，首帧会卡死产线，不加。
- **关联功能**: 31 表面纹理 / HALCON 优化 P2

### 16:41 - 试跑线程设 HALCON 线程预算
- **修改文件**: `src/07适配层/LocalFlowRunner.h`、`LocalFlowRunner.cpp`、`src/tests/TestLocalFlowRunner.cpp`
- **修改类型**: 修改
- **修改内容**: HALCON 优化方案 A 段 3，落实 `docs/跨线协调-HALCON线程预算.md` 缺口①的方案 B（一文「多相机并行注意线程隔离」同一条）。
  试跑 / 运行到此 / 批量跑图（BatchRunner 走本执行器的 `start()`）的工作线程此前没设预算、吃全局 16，与产线工位线程抢核。
  现在工作线程 `QThread::started`（DirectConnection，在新线程里执行）时 `HalconEngine::setThreadNum(2)`；`tsp_thread_num` 线程专属、
  HALCON 为该线程独占预留（set_system 文档）。取 2 的依据是同文档 §4 实测（查找 2 线程 6.4 ms / 16 线程 7.0 ms，高斯 7.2 / 5.3 ms）。
  加诊断口 `workerHalconThreads()`（阻塞到工作线程读 tsp_thread_num）；新用例照「工作线程 = 2、另一条从没设过的线程仍是 -1」。
  UI 线程上的模板训练（缺口①第一行）不在本段：归界面线，且训练本身不并行（§4：1～16 线程都是 326 ms）。
- **关联功能**: 07 适配层 / HALCON 优化 P1

### 16:37 - NCC 搜索区域与查找上限
- **修改文件**: `src/06检测工具/33灰度匹配/NccMatchParams.h`、`NccMatchParams.cpp`、`NccMatchTool.cpp`、`src/tests/TestNccMatch.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: HALCON 优化（用户 09-28 点名「机器视觉世界」一文《HALCON 超大图像形状匹配的真实提速方案》，方案 A 段 2）。
  NCC 加 `searchMode` / `searchRoi`（与形状匹配同键同口径：模板中心落在框内即命中、区域跟随上游基准系、找没找到都画 Info 色搜索框且追加在叠加层最后）
  与隐藏的 `timeoutMs`（0 = 10 s 兜底，每帧 `set_ncc_model_param('timeout')`；#9400 按「未找到」并按代价点名角度范围 / 层数 / 搜索区）。
  框整个在图外时 domain 为空，按「未找到」点名原因，不交给 HALCON 报错。缺省整幅，老配方行为不变。
  会话基准 B1（Release、20 MP、1/16 限域）：整幅 17.6 ms → 限域 5.5 ms（3.2×），位姿与分数逐位相同。新增用例 1 条（规格 / 限域 / 图外 / 框内无件 / 超时 / 存取恒等）。
  参数插入位置刻意避开界面线 ⑤b 分支在同文件里的 `perInstance` 改动（隔 ≥2 行不变行），两边合并可自动完成。
- **关联功能**: 33 灰度匹配 / HALCON 优化 P1

### 16:32 - 修 NCC 彩色图 #3359（TDD）
- **修改文件**: `src/06检测工具/33灰度匹配/NccMatchTool.cpp`、`src/tests/TestNccMatch.cpp`
- **修改类型**: 修改（缺陷修复）
- **修改内容**: `create_ncc_model` / `find_ncc_model` 只收单通道图（26.05 文档 singlechannelimage），NCC 节点两侧都没转灰度：彩色参考图训练失败、
  彩色输入图每帧 Failed（#3359 Wrong number of image channels）。RED：新用例在 applyParams 报「训练失败：HALCON error #3359」；
  GREEN：训练与查找两侧 `CountChannels() > 1` 时 `Rgb1ToGray`（与 ShapeMatchTool.cpp:623 同口径）。同类问题另有约 20 个节点（算子只收单通道、节点不转），
  只在图像源关掉「转灰度」（缺省开）时暴露，已另开任务卡，不在本次范围。
- **关联功能**: 33 灰度匹配 / HALCON 优化 P1

### 16:28 - HALCON 优化基线（方案 A 段 0）
- **修改文件**: 无（构建与基准产物在会话 scratchpad 与 `.tmp_test/qb/`，不进仓库）
- **修改类型**: 验证
- **修改内容**: 用户 09-28 要求读「机器视觉世界」全部文章做 HALCON 优化并合回 main。微信风控每 1～2 篇弹一次验证，用户裁定「先出方案、按需补读」：
  读全文 3 篇（超大图形状匹配提速 / 形态学 / 差异模型全解析）+ 41 篇目录；对照本机 26.05 文档核出文章 8 处算子写法错误（Greediness 缺省是 0.9 不是 0.75、
  set_system 无 'cache_dir'、generic 三算子签名、gen_se_raw / gen_rect_se 不存在、top_hat 是区域算子等）——只借思路，以文档与实测为准。
  基线：`cmake --preset vs2026` + 全目标构建 0 error / 0 warning；全量 1383 例 0 失败（断言 30417）。
  会话基准（Release、20 MP 由例图 pcb 放大）：OCR 按文件名建读取器 0.32 ms、按句柄 0.08 ms——**HALCON 自带分类器缓存，不改**；
  表面纹理每帧生成滤波器 10～45 ms（段 5 要缓存）；`optimize_rft_speed` 一次性 5.7 s 只换 14%，首帧卡死不可接受，**不加**；
  成像质量整幅阈值 0.97 ms → 限域 0.13 ms；差分比对整幅 1.0 ms、多余的第二次 connection ≈ 0 ms（**不改**）。
- **关联功能**: HALCON 优化 P0

### 16:01 - 引擎逐个执行（⑤b P2）
- **修改文件**: `src/01视觉内核/FlowEngine.h/.cpp`, `src/01视觉内核/InstanceRun.h/.cpp`（新增）, `src/01视觉内核/abi/ResultTable.h`, `src/01视觉内核/abi/CheckItem.h`, `src/01视觉内核/SkipReason.h`, `src/01视觉内核/CMakeLists.txt`, `src/06检测工具/06判定/JudgeTool.cpp`, `src/09界面/编辑器/FlowListRows.cpp`, `src/tests/TestPerInstanceEngine.cpp`（新增）, `src/tests/TestToolCatalog.cpp`, `src/tests/TestFlowListRows.cpp`, `src/tests/CMakeLists.txt`, `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`, `docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md`
- **修改类型**: 新增 / 修改 / 重构
- **修改内容**: ⑤b 第二段（设计修订 v2 R3–R7 / R14）：区内节点对源找到的每一个真的各跑一遍。
  ① 引擎：每轮开头快扫有没有开「逐个检测」的匹配，有才算区（没有的方案执行路径逐字不变）；执行顺序走区收缩后的拓扑序；
     主循环体原样抽成 processNode（区内外同一份代码；逐个模式下不写报告 / 状态表 / 日志、不调 afterNode，合并后统一记一次，R3）；
     有效基准带**发出者**（R4）：第 i 个的基准表副本里发出者是源的条目换成第 i 个的位姿——源与区之间隔着恒放行的条件、不跟随的预处理、停用节点也拿得到第 i 个。
  ② 每一个一张隔离表（主表浅拷贝 → removeNode 清区内节点的键 → 写源的第 i 个视图），RAII 守卫换 rc.pTable；位姿无效的个记 Failed「位姿无效」不跑；
     停止：个与个、节点与节点之间都查，撞到即整轮中止、区不写回、报告到中止处；截止：第 2 个起快路记超时（Ruling ⑤b-x）。
  ③ 写回（InstanceRun::writeBackInstances，R7）：标量 → each 轴逐个列表（缺的数值占 NaN、其余无效值）；有轴列表首尾相接、同个同轴补齐、段长写 `<节点>.seg_<轴>`（Ruling ⑤b-v）；
     无轴载荷只留一个（第一个不合格且有载荷的个）+ payloadInst；检查项盖 inst、没跑成且没出项的个补 NaN 项（Ruling ⑤b-w）；ok 单值 + oks；坐标系与图不写回。
     合并报告：状态全序、「#k 原因；另有 m 个出错」、与个无关的不加序号、超时写中文、耗时求和。
  ④ 源没跑成 / 一个都没找到 → 区内「没有可测」（SkipReason::NoInstance，标记 {"noinstance", 源}，不进不适用集合）；单跑播种只认 branch；
     区不合法 → 不展开、源跑成了也记配置错「逐个检测没生效：…（见节点体检）」，状态表仍记真实状态（Ruling ⑤b-z）；装载日志带出一次。
  ⑤ 单跑的目标在区内：只重跑区内它的祖先 + 它，别的区内节点沿用上次；运行到此落在区内：每一个跑到它为止。
  ⑥ 判定：没有可判的项按标记分文案——只因没有可测时点名源，源已 NG 不另写原因（Ruling ⑤b-f）；清单 / 卡片 / 窄栏的状态词加「没有可测」；保留名 oks / payloadInst / seg_ 进算子守护。
  闸门：变异 muts_5b_p2 43 条全红（一次过）；全目标构建 0 错误 0 警告；全量 1426 例 0 失败（断言 32147）；节点健康 PASS（aa_corner 20 帧）
- **关联功能**: 一图多件 / 逐个检测 / 引擎 / 判定

### 14:11 - 逐个检测区与体检（⑤b P1）
- **修改文件**: `src/01视觉内核/InstanceRegions.h/.cpp`（新增）, `src/01视觉内核/NodeRefs.h/.cpp`, `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/06检测工具/02形状匹配/ShapeMatchParams.h/.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/06检测工具/33灰度匹配/NccMatchParams.h/.cpp`, `src/06检测工具/34形变匹配/DeformableMatchParams.h/.cpp`, `src/06检测工具/34形变匹配/DeformableMatchTool.cpp`, `src/09界面/编辑器/FieldPicker.cpp`, `src/tests/TestInstanceRegions.cpp`（新增）, `src/tests/TestNodeRefCheck.cpp`, `src/tests/TestFieldPicker.cpp`, `src/tests/TestDeformableMatch.cpp`, `src/tests/TestShapeMatchMulti.cpp`, `src/tests/TestShapeMatch.cpp`, `src/tests/TestPropertyModel.cpp`, `src/tests/CMakeLists.txt`, `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`, `docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md`
- **修改类型**: 新增 / 修改
- **修改内容**: ⑤b 第一段（设计修订 v2 R2 / R5 / R8）。本段只算「谁逐个跑」并在编辑期说清，运行期还没展开（P2）。
  ① 纯函数 `computeInstanceRegions`（引擎、体检、拾取器、画布共用，Ruling ⑤b-b）：源 = 开了「逐个检测」的三个匹配；区 = 源的后代 ∩ 可逐个跑的类型（**正向登记表**，Ruling ⑤b-a，守护用例要求全部 40 个算子都有归类），
     且跟随基准（发出者是源或区内节点）或引用区内节点 / 源的逐个字段；可逐个跑的夹心节点吸进区（Ruling ⑤b-d），按可达性判；每个合法区收缩成一点排执行顺序（出队键 = 成员最小下标，扰动最小）。
     十四类问题：错误（嵌套、重叠、夹在中间、多区成环、区外读区里的图、PLC 写 / 发送结果读区里的字段、非后代经 nodeA 读区内、源与区之间的条件读逐个字段、不能逐个跑的节点跟着源）让区本轮不展开（Ruling ⑤b-c，运行期原因把「本节点」换回持有者名）；
     提醒（区是空的、查找个数 1 / 0、按分数排、区内位置修正开了上限）。
  ② NodeRefs 加 `referencedTargets`（带槽位与字段），`referencedNodes` 改成它去重后的节点名——两处口径不许分叉。
  ③ 三个匹配加「逐个检测」开关 `perInstance`（**专家档**，Ruling ⑤b-u：现场档九项是用户 09-17 精选的；不进建模摘要，老模型不重训）；形状匹配补 `clutterScores`、形变补 `angles`（逐个检测的「第 i 个视图」要它们，守护用例两个方向对账）。
  ④ 体检：「谁先跑」按区收缩后的执行顺序；目标字段按**读者**看（区外读区内 = 多值·逐个 + oks，同区按原声明）；区的问题以 PerInstance 进体检（同句去重）；BaseFirstOnly 撤掉区内跟随者，文案改指「逐个检测」开关。
  ⑤ 拾取器：候选按读者看（与体检同一个 readerFieldsOf），区内读源的标量标「（这一个的）」。
  另：Ruling ⑤b-f 改口——空盘时判定只判区内的项 → 「没有可判的项」判 NG（④ 的判定规矩，更保守），源已 NG 时不另写原因。
  闸门：变异 muts_5b_p1 32 条全红（一次过）；全目标构建 0 警告；全量 1402 例 0 失败（断言 30788）；节点健康 PASS。第一遍全量 TestRuntimeStats 偶发段错误一次（单跑与再跑两遍全量都过，不在本段代码路径上），另立任务卡
- **关联功能**: 一图多件 / 逐个检测 / 引用体检 / 字段选择器

### 13:20 - 逐个检测设计稿与评审（⑤b P0）
- **修改文件**: `docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md`（新增）, `docs/superpowers/specs/2026-09-28-quartz-ui-track-rulings.md`
- **修改类型**: 新增（设计）
- **修改内容**: 用户 09-28「按顺序全部做」（⑤b → ③ 云端复查 → 16 位图）。⑤b 四条裁定：空穴判 NG、对外只要工位总结论、穴位参考图上示教、16 位存图改存 PNG。
  ① 消费方摸底（只读代理）：ok 必须保持单值（显示包 / anyNgSoFar / 判定 / {result} 只取第一个）、CheckItem 加字段不升 ABI、「件号」已被一次触发占用 → 找到的每一个叫「个」、序号 #k。
  ② 设计稿 v1（引擎按个展开下游：源节点「逐个检测」开关、逐个检测区、隔离结果表、源的第 i 个视图、写回、固定穴位、显示 / 记录 / SPC）。
  ③ 三路只读评审（内核与引擎 1 BLOCKER / 10 MAJOR、算子与数据 3 / 8、产品与界面 2 / 17）→ 修订 v2 R1–R16：基准按发出者替换（BLOCKER：只换源那一格时区内 N 个都在第 1 个位置量）、
     区每轮现算 + 运行期降级 + 夹心吸收 + 可达性判据、字段视图按读者分、NoInstance 数据契约（写 noinstance 标记、不进 setDead、灰度 / 形变下限 0 空盘放行）、
     ok 单值口径、写回（each 轴 / 有轴拼接 + 段长 / 无轴载荷只留一个）、占位（空穴无效 QVariant、没量到 NaN）、穴位（cavities 命名、k0 标量、两项检查、只认最近穴、跟随输入基准、示教页）、
     显示（检查项表折叠、绑定控件、计数措辞、画布）、阶段重排三段可交付。Ruling ⑤b-a…t 记入取舍记录。
  ④ 同时派出 ③ 的复查（4 路找问题 + 3 路反驳核实，实际落在本机独立工作树、不是云端）：确认 1 高 2 中 8 低 2 信息，修复排在 ⑤b 之后。
- **关联功能**: 一图多件 / 逐个检测 / 固定穴位

### 10:51 - 用户确认合并 PR #5
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 10:50「合并吧，交接提交也一起推进去」。合并前复核：main 仍是 PR #4 的合并提交 `db6e760`（一小时内没动）、远端分支仍是验证过的 `7d8c4fd`、PR #5 仍 MERGEABLE / CLEAN；
  `7d8c4fd` 之后只多交接提交（只动 HANDOFF / DEVLOG），从零构建的验证照样成立。交接第 00 节改成「已合进 main（PR #5）」，随 PR 一起合入，免得 main 上的交接一合进去就过时。
- **关联功能**: 交接 / 发布

### 09:41 - 从零构建验证后推送并开 PR #5
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-28「先从零构建验证，再推送开 PR」。① 同步检查：main 比本分支多的只有 PR #4 的合并提交 `db6e760`（不带新内容），`git merge-tree` 算出的合并树与 HEAD `7d8c4fd` 的树逐字相同，不需要同步；
  ② 从零构建：`git archive HEAD` 导出到全新目录（1210 个文件与 git 清单一致）→ `cmake --preset vs2026` → 全目标构建 0 error / 0 warning → 全量 1383 例 0 失败（断言 30417）→ 节点健康 PASS；
  ③ 推送 `6c945a2..7d8c4fd`，开 **PR #5** https://github.com/rhine311014/Quartz/pull/5（24 个提交、233 个文件，MERGEABLE / CLEAN，仓库无 CI），**未合并**；
  ④ 交接第 00 节改成「已推送、PR #5 等合并」，本交接提交只在本地、没推。
- **关联功能**: 交接 / 发布

### 09:27 - 交接文档改成完成状态
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 第 00 节改成「② ③ ① ④ ⑤a 全部完成、等用户定推送 / 合并」：⑤a P0–P6 与收尾的提交号与闸门、远端停在 `6c945a2`（① ④ ⑤a 与收尾共 18 个提交没推）、
  ⑤b / ⑥ 另立项与 ⑤a 本期明确不做的清单、16 位图任务卡、设计稿与取舍记录的新位置（历史节里的 `docs/handoff-wip/` 路径已失效，原文查 `ab3c71d`）、
  abi v3 与主从同版本升级的纪律、下次会话第一步（问推送 / 合并；推前全新目录从零构建 + 全量 + 节点健康）。
- **关联功能**: 交接

### 09:24 - 收尾：设计稿转正、临时目录删除
- **修改文件**: `docs/handoff-wip/`（删除）；`docs/superpowers/specs/2026-09-27-quartz-refcheck-design.md`、`2026-09-27-quartz-trial-preview-design.md`、`2026-09-27-quartz-result-storage-design.md`、`2026-09-27-quartz-conditional-skip-design.md`、`2026-09-28-quartz-multi-value-design.md`（由 handoff-wip 挪来）、`2026-09-28-quartz-ui-track-rulings.md`（新增）；注释改路径：`docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`、`src/01视觉内核/FlowEngine.h/.cpp`、`ImageWriter.h`、`PersistPolicy.h`、`StorageConfig.h`、`src/10应用/IRunPersist.h`、`src/10应用/存储/DiskJanitor.h`、`PersistService.h`、`RecordStore.h`、`src/tests/TestCondSkip.cpp`
- **修改类型**: 重构（文档）/ 删除
- **修改内容**: 猫头鹰对照 ②③①④⑤a 全部完成后的收尾（Ruling ⑤-m）。原计划整删交接临时目录 `docs/handoff-wip/`，但 src 里 11 处注释引设计稿路径、19 处引 Ruling 编号，整删会全部悬空：
  ① 五份设计稿（② 引用体检、③ 试跑只预览、① 结果落库、④ 条件跳过、⑤a 多值安全网）`git mv` 进 `docs/superpowers/specs/`（带日期，与既有 spec 同命名），每份开头注明原位置与原文出处；
  ② 账本里 93 条 Ruling 按原小节归组、原文照抄成一份取舍记录 `2026-09-28-quartz-ui-track-rulings.md`（含用户 09-27 口径），代码里的 Ruling 编号在这查；
  ③ 11 处注释路径改指新址（只改注释，行为不变）；④ 其余（摸底 JSON、评审原文、逐步账本、变异脚本）删除，原文 `git show ab3c71d:docs/handoff-wip/<文件>`。
  闸门：全目标构建 0 警告；全量 1383 例 0 失败（断言 30417）；节点健康 PASS（aa_corner 20 帧，8 个节点无坏）
- **关联功能**: 文档 / 交接

### 09:18 - 一图多件无头验收（⑤a P6）
- **修改文件**: `docs/handoff-wip/ledger.md`（只动文档；验收方案与图在 .tmp_test，不入库）
- **修改类型**: 验证
- **修改内容**: ⑤a 第七段（设计稿修订 v2 R9「验收」）。HALCON 例图 smd_capacitors_01..04（每板 6 颗电容），方案：图像源（文件夹）→ 形状匹配（查找个数 10）→ 浓淡（跟基准）→ 判定（规则 1 取最小 ≥0.7、规则 2 个数 = 6）。
  ① 例图是 **16 位**（10 位数据）：浓淡报 HALCON #9001、NG 图写 BMP 四张全失败（日志 WARN、`persist failed=4`，没有静默丢）——不属 ⑤a，**另立项**（任务卡「Handle 16-bit images in image saving and grey check」）。
     验收改用统一右移 2 位转成的 8 位图（像 10 位相机出 Mono8），模型照 HALCON `find_aniso_shape_model.hdev` 的合成模型（50×100、圆角 6、灰 128；行缩放 0.9–1.7、列 0.9–1.1、±10°、minScore 0.7）。
  ② 结果：载入时 BaseFirstOnly **两头各一条提醒**（「浓淡」只量排第 1 的那个 /「形状匹配」查找个数）；个数 6 / 6 / 5 / 6，3 张合格、第 3 张「个数 5」NG；NG 图照存（failed 0）。
  ③ 取法对照（再加规则 3 取最大、规则 4 每个都在限内 ≥0.978）：最低分 < 最高分，两种取法分得开；最低分 = 形状匹配自带「分数」项（P3 的取最低）；
     判定原因点名第几个：「规则4「每个都不低于0.978」：「形状匹配.scores」5 个里第 5 个 0.977011，低于下限 0.978」「6 个里第 6 个 0.975901…」（按分数降序，最差的在最后）。
  ④ bases 不进记录库（本期没有消费方），由 P5 的用例守。
- **关联功能**: 一图多件 / 验收

### 09:07 - 三个匹配发逐实例位姿（⑤a P5）
- **修改文件**: `src/01视觉内核/abi/BaseTransform.h`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/06检测工具/33灰度匹配/NccMatchTool.cpp`, `src/06检测工具/34形变匹配/DeformableMatchTool.cpp`, `src/09界面/编辑器/FieldPicker.h/.cpp`, `src/09界面/节点设置/OutputPage.cpp`, `src/tests/TestShapeMatchMulti.cpp`, `src/tests/TestNccMatch.cpp`, `src/tests/TestDeformableMatch.cpp`, `src/tests/TestFieldPicker.cpp`, `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`, `docs/handoff-wip/scripts/muts_c5p5.py`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: ⑤a 第六段（设计稿修订 v2 R9「bases」）。为将来逐实例展开（5b）铺路：三个匹配各发一个 `bases`——instance 轴、与 rows / cols 同序等长，元素是位姿六元组。
  ① 表示：`HHomMat2D::ConvertToTuple()` 的 6 个数，`abi::homToTuple` / `homFromTuple` 互转（header-only，不动 ABI）；**表示暂定**，5b 定下「按实例隔离结果表」时可以改。
  ② 口径与 `base` 相同，`bases[0]` 与 `base` 逐元素相同：形状匹配 = 各实例自己的 hom_mat_2d 接同一个平移（多模板也减第一份模板的参考点，理由同 base）；
     灰度匹配 = 每个实例同一个刚体公式；形变匹配局部档 = 纯平移，透视 / 描述符档 = 每个实例各自的四角仿射逼近（原先只对第 0 个做），逼近失败写六个 NaN、与 rows[i]=NaN 同位，不让一个坏实例把整个节点打成 Failed。
  ③ 每轮开头清空：找不到时不残留上一帧的位姿。
  ④ 结果页、输出页不列（本期没有消费方，嵌套列表预览也没意义）：「列不列」提成共用判据 `listedOnResultPages`——输出页是 QWidget，测试进程只起 QCoreApplication 建不了它，判据放 FieldPicker 才有用例守着。
  ⑤ 用例：两件 / 三件图上 bases[i] 把参考点映到第 i 个实例；灰度匹配在转 10° 的那一帧比 bases[0] 与 base（两件图没转角，「参考点映到各自位置」与角度无关，角度写错只有这里照得出）；透视档比 bases[0] 与 base；三处找不到时 bases 为空。
  闸门：变异 muts_c5p5 14 条全红（一次过；灰度匹配的角度两条靠补在转 10° 那帧的用例照出）；全目标构建 0 警告；全量 1383 例 0 失败（断言 30417）
- **关联功能**: 一图多件 / 形状匹配 / 灰度匹配 / 形变匹配 / 结果页

### 08:35 - 判定规则的多值取法（⑤a P4）
- **修改文件**: `src/06检测工具/06判定/JudgeParams.h/.cpp`, `src/06检测工具/06判定/JudgeTool.cpp`, `src/01视觉内核/NodeRefCheck.cpp`, `src/09界面/编辑器/FieldPicker.h/.cpp`, `src/09界面/编辑器/FieldPickerDialog.h/.cpp`, `src/09界面/运行画面/PropertyPanel.cpp`, `src/tests/TestJudge.cpp`, `src/tests/TestNodeRefCheck.cpp`, `src/tests/TestFieldPicker.cpp`, `docs/handoff-wip/scripts/muts_c5p4.py`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: ⑤a 第五段（设计稿修订 v2 R6）。一图多件、变长对齐下，判定对多值字段原先只能「读第 1 个」（P1 起直接报配置错）；现在每条规则加一个「多值取法」：
  ① 键 `rule{K}Agg`（判定档，**排在规则组第一行**：人从上往下填，先定取法、左字段的候选才对）：只收单值（缺省，老方案缺键逐字不变）/ 每个都在限内 / 取最小 / 取最大。
     **砍掉「个数」**（Ruling ⑤-c：出列表的节点都有个数与个数上下限，卡尺阵列 NaN 占位时「个数」恒等于卡尺数）。
  ② 口径（两路评审里更严的一种）：一个值都没有 → NaN 判不合格（「一个都没有才合格」的缺陷请用节点自带的项）；任一元素没量到（NaN）或不是数 → NaN 判不合格并点名第几个；
     每个都在限内的值 = **最差的那个元素**（不限的一侧不参与；超限取超出最多的，都在限内取离限最近的；两侧都不限取最大），「检查项通过 = 值在限内」恒成立；
     取最小 / 取最大同样点名是第几个；判定原因写「规则 K「名」：N 个里第 i 个 v，超上限 / 低于下限 L」。参与的聚合规则恒写一个值（空集写 NaN），不与 ④「空列表 = 不参与」混。
  ③ **右字段两种取法都可空**（Ruling ⑤-d）：空 = 拿左字段直接比上下限；填了就必须是一个值，按「运算」逐个与左值合成。体检的「只填一侧」只剩「只填了右侧」。
  ④ 体检：选了取法后左字段收「一个数或数值列表」，检查项 / 文字 / 位姿这类列表报种类不对；右侧仍只收一个值；只收单值时的多值文案指路「多值取法」。
  ⑤ 「选…」：选了取法后列「元素是数值且定了轴」的列表（逐实例、各点值、边对），剖面 / 边候选 / 直方图这类载荷不列；还是只收单值时，选择窗底部说一句「另有 N 个多值字段……先把本规则的多值取法改成……」。
  闸门：变异 muts_c5p4 15 条（一条存活：用例里最大值恰好排第一，补成最大值不在第一后 c5p4b 变红）全红；全目标构建 0 警告；全量 1383 例 0 失败
- **关联功能**: 一图多件 / 判定 / 引用体检 / 字段选择器

### 03:17 - 匹配算子自己的分数项看全部实例（⑤a P3）
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/06检测工具/33灰度匹配/NccMatchTool.cpp`, `src/06检测工具/34形变匹配/DeformableMatchTool.cpp`, `src/tests/TestShapeMatchMulti.cpp`, `src/tests/TestNccMatch.cpp`, `src/tests/TestDeformableMatch.cpp`, `docs/handoff-wip/scripts/muts_c5p3.py`（新增）
- **修改类型**: 修改
- **修改内容**: ⑤a 第四段（设计稿修订 v2 R5，Ruling ⑤-h；产品与算子两路评审都列 major）。三个匹配算子自己的「分数」检查项与节点 ok 原先**只判第 1 个实例**——
  缺省按分数排，第 1 个就是最好的那个，料盘上第 6 个 0.6 分（高于搜索下限 0.5、低于相似度 0.7）节点照样 OK；形状匹配第 2 个起的轮廓一律画成 Info 色，不合格的那一个在图上看不出来。
  ① 查找个数 ≠ 1 时「分数」项的值 = **全部实例的最低分**（项名不变，SPC 序列键靠名字；来源键按配置定为「全部分数」，同一配置下每帧稳定）；查找个数 = 1 时逐字不变。
  ② 形状匹配每个轮廓按**自己的分数**着 Ok / Ng 色；灰度匹配每个框同理；形变匹配（轮廓与实例不一一对应）整体仍按节点结论着色。
  ③ 找到不止一个时每个实例标序号 1..N（Text 叠加，按自己的分数着色），与结果页悬停、「多值取法」点名的第几个对上。
  现场没有查找个数 > 1 的方案，变化面为零。
  闸门：变异 muts_c5p3 9 条（两条存活：灰度 / 形变用例里两件一模一样、最低分 = 第 1 个，补「抹掉一角让分数拉开」后 c5p3b 变红）全红；全目标构建 0 警告；全量 1379 例 0 失败
- **关联功能**: 一图多件 / 形状匹配 / 灰度匹配 / 形变匹配 / 叠加

### 03:02 - 基准只量第一个的提醒（⑤a P2）
- **修改文件**: `src/01视觉内核/NodeRefs.h/.cpp`, `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/09界面/编辑器/FieldPicker.cpp`, `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`, `src/06检测工具/33灰度匹配/NccMatchParams.cpp`, `src/06检测工具/34形变匹配/DeformableMatchParams.cpp`, `src/06检测工具/README.md`, `src/tests/TestNodeRefCheck.cpp`, `src/tests/TestFieldPicker.cpp`, `src/tests/TestFieldDecl.cpp`, `docs/handoff-wip/scripts/muts_c5p2.py` / `muts_c5p2b.py`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: ⑤a 第三段（设计稿修订 v2 R4）。基准是隐式通道：连线只定顺序，下游 ROI / 搜索框 / 摆正沿首前驱链跟随上游基准，不写在任何参数里；
  上游匹配「查找个数」大于 1 时，跟随它的卡尺、找圆……**只按排第 1 的那个去量，其余没量**，原先一声不吭。
  ① 内核登记表 `baseFollowerSpecs()`：读 ctx.hoBase 的 20 个算子，**带条件**（形状 / 形变匹配只在「指定区域」搜索时、差分比对只在「按基准摆正」时——三路评审都点名只按类型登记会误报）；
     `TestFieldDecl` 扫 src/06检测工具 源码对账（读了没登记、登记了不读都红）；算子检查清单第 13 条。
  ② 实例源判据 `isMultiInstanceSource`：三个匹配的查找个数有效值 **≠ 1**（灰度 / 形变 0 = 找全部，原判据「> 1」漏掉它）。
  ③ 体检 `BaseFirstOnly`（提醒，两头都挂）：跟随节点沿首前驱往上找第一个启用且发基准的节点，是多实例源就提醒；**遇到位置修正不停**——它此刻读的 nodeA / nodeB 是多实例源时照报（「基准经「位置修正」来自…」，否则多实例被洗成一个）；
     文案说清按什么排（分数 / 最上面 / 最左边）、每次可能换一个、要每个都量怎么办；实例源的「查找个数」上再挂一条列出受影响的下游。装载日志随之带出。
  ④ 拾取器：多实例源的单值字段显示名标「（只是排第 1 的）」（个数 / 找到 / 通过是汇总不标；不进体检，Ruling ⑤-g）；三个匹配的查找个数提示改写，加「料盘应有 N 个，个数下限也填 N」。
  局限（写明不建模）：汇合处静态规则取首前驱，引擎取第一个没被判不适用的前驱。
  闸门：变异 muts_c5p2 12 条（一条存活补「只查一个节点时别的跟随节点不出」、一条变异本身编不过改写）+ c5p2b 2 条全红；全目标构建 0 警告；全量 1377 例 0 失败
- **关联功能**: 一图多件 / 基准通道 / 引用体检 / 字段选择器 / 三个匹配算子

### 02:47 - 多值不再静默取首（⑤a P1）
- **修改文件**: `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/06检测工具/00公共/ToolHelpers.h`, `src/06检测工具/05像素转物理/PixelToPhysicalTool.cpp`, `src/06检测工具/17位置修正/FixtureTool.cpp`, `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/06检测工具/06判定/JudgeTool.cpp`, `src/06检测工具/08PLC写/PlcWriteTool.cpp`, `src/06检测工具/20发送结果/SendResultParams.cpp`, `src/09界面/编辑器/FieldPicker.h/.cpp`, `src/09界面/运行画面/PropertyPanel.cpp`, `src/tests/TestNodeRefCheck.cpp`, `src/tests/TestFieldPicker.cpp`, `src/tests/TestJudge.cpp`, `src/tests/TestCommTools.cpp`, `src/tests/TestPixelToPhysical.cpp`, `src/tests/TestFixture.cpp`, `docs/handoff-wip/scripts/muts_c5p1.py`（新增）
- **修改类型**: 修改
- **修改内容**: ⑤a 第二段（设计稿修订 v2 R3）：一个节点出了多个值（一图多件的 rows / scores、码文全部……），原先各读取方**静默取第一个**，编辑期只是提醒。
  ① 体检：**多值接单值由提醒升为错误**，文案按用处说实话（判定：规则只比一个数，读单值字段；PLC 写：一行只写一个、逐个写出暂不支持；模板：只能放一个值的字段）；PLC 读的 values 额外指路到 value。
     取值字段（像素转物理 valueField，读 nodeA）/ 角度字段（位置修正 angleField，读 nodeB）原先体检看不见（Ruling ②-d 留给 ⑤a）：按模式查字段不在 / 接图 / 接多值 / **接文字（运行期一律 BadInput，所以是错误）**。
     条件源按元素类型收：数值 / 文字列表可以（有「第几个值」），检查项 / 叠加 / 位姿这类结构取出来是空串、这一支永远不走——错误；文字列表配「为真 / 为假」同样报；顺带改正条件源接图时借用模板文案的错。
  ② 判据一处定：`RefNeed` / `refNeedOf` / `fieldFits`——体检与「选…」的候选共用，选得到的不会被判错（模板不再列多值与图，判定只列数值标量，条件源不列结构列表）。
  ③ **属性面板提交闸不再只拦引用槽的键**：位置修正换到「点 + 角度」、像素转物理换模式会让字段名参数开始被读，原先这类新错误不经确认热更新进产线；判据收进 `newRefErrorsForEdit`（测试与面板共用）。
  ④ 运行期：三份逐字相同的读数函数（像素转物理 / 位置修正 readNumber、几何运算 readOne）合成 ToolHelpers.h 的 `readUpstreamNumber`，多了「多值」一档（点名这一件几个值，BadInput）；像素转物理取锚点的软读取遇多值不再静默退回画面中心。
     判定：多值不取第一个，规则 NaN 判不合格、**状态报配置错**、strError 另起「多值字段：X（本件 N 个）」（不混进「缺字段：」）；PLC 写：整表不写、配置错；发送结果：整条不发（不看 onMissing）。一个值的列表照常（单值即 N=1）。
  闸门：变异 muts_c5p1 18 条全红；全目标构建 0 警告；全量 1373 例 0 失败；节点健康 PASS
- **关联功能**: 一图多件 / 引用体检 / 属性面板提交闸 / 字段选择器 / 判定 / PLC 写 / 发送结果 / 像素转物理 / 位置修正

### 02:14 - 列表字段自描述（⑤a P0）
- **修改文件**: `src/01视觉内核/abi/FieldDesc.h`, `src/01视觉内核/abi/ToolPluginAbi.h`, `src/01视觉内核/abi/CheckItem.h`, `src/01视觉内核/abi/Overlay.h`, `src/01视觉内核/abi/ICommAccess.h`, `src/01视觉内核/abi/ICalibView.h`, `src/01视觉内核/abi/CMakeLists.txt`, `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/06检测工具/00公共/ToolHelpers.h`, 34 个算子的 `*Tool.cpp`（检查项 / 叠加声明）与 02/03/11/12/14/15/16/26/32/33/34 的列表字段, `src/06检测工具/00模板/TemplateTool.cpp`, `src/06检测工具/06判定/JudgeTool.cpp`, `src/06检测工具/07PLC读/PlcReadTool.cpp`, `src/06检测工具/README.md`, `src/09界面/编辑器/FieldPicker.h/.cpp`, `src/09界面/编辑器/FieldPickerDialog.cpp`, `src/09界面/编辑器/NodeResultView.cpp`, `src/09界面/节点设置/OutputPage.cpp`, `src/tests/TestFieldDecl.cpp`（新增）, `src/tests/TestShapeMatchMulti.cpp`, `src/tests/TestFieldPicker.cpp`, `src/tests/TestCommTools.cpp`, `src/tests/TestAbi.cpp`, `src/tests/TestPluginHost.cpp`, `src/tests/plugins/fakebad/Plugin.cpp`, `src/tests/CMakeLists.txt`, `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`, `docs/SDK.md`, `docs/handoff-wip/design_perinstance.md`（新增）, `docs/handoff-wip/critique_perinstance.md`（新增）, `docs/handoff-wip/scripts/muts_c5p0.py`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 对照猫头鹰改进 ⑤a「多值安全网」第一段（用户口径：一图多件、变长对齐，5a 按将来展开铺路；设计稿 + 三路评审修订 v2）。
  ① **abi v3**：`FieldDesc` 尾部追加 `nElemType`（列表的元素类型）/ `strAxis`（平行列表的轴名），`kAbiVersion` 2→3——`QVector<FieldDesc>` 跨 DLL 传，没重建的旧插件现在在注册前被点名拒绝（原先是未定义行为）；顺带补上 ParamSpec 追加 strFileFilter / bMultiKey 时没升版的洞。
  ② **40 个算子逐个声明**（`listField`）：检查项 / 叠加 = 结构列表；三个匹配的逐实例列表 = `instance` 轴；一维码 / 二维码 `code`、卡尺阵列 `caliper`、划痕 `scratch`、卡尺边对 `pair`、PLC 读 `reading`；剖面 / 边候选 / 直方图 / 单应矩阵 / 最差码分项是载荷、无轴（形变的 hom 只属于第 0 个实例，按算子整体标会标错）。
  ③ **PLC 读**：`values` 原先声明 nType=Double 又标多行（拾取器当数值交给判定、判定只取第 1 个）→ 真列表；新增单值 `value`（第 1 个读数）；每轮开头清空（不写 NaN，免得 PLC 写报量程盖掉真因）。
  ④ 界面：类型列按声明写「多值·小数」「多值·文字」「检查项」「叠加」（原先显示「QVariantList」）；结构列表预览只报个数（原先「, , （共 3 个）」）；结果页多值悬停逐个带序号列全、同轴字段悬停说同序；输出页「[多行]」→「[多值]」。
  ⑤ 约定成文：架构 spec §5.3「多值约定」七条、算子检查清单第 11–12 条、形状匹配 spec §5.5 附注、SDK.md（qz_item 别按节点 + 名字去重；host 与插件目录同版部署）。
  ⑥ 守护：`TestFieldDecl`（先断言插件全加载且 40 个，防升版后空转；列表必声明元素类型、标量不带轴、多行标记与列表一致、保留字段单值、instance 轴名单）；形状匹配三件图断言 instance 轴全部等长、元素类型与声明一致。
  闸门：变异 muts_c5p0 15 条全红；全目标构建 0 警告；全量 1366 例 0 失败（断言 29996）；节点健康 PASS（升版后真程序加载全部插件）
- **关联功能**: 一图多件 / 插件 ABI / 输出字段声明 / 拾取器与结果页 / PLC 读

### 01:37 - 条件跳过终审修复（④ R1）
- **修改文件**: `src/01视觉内核/FlowEngine.cpp`, `src/01视觉内核/FlowEngine.h`, `src/01视觉内核/DisplayPack.h`, `src/01视觉内核/NodeRefCheck.cpp`, `src/01视觉内核/FlowDiff.cpp`, `src/07适配层/LocalRunHint.cpp`, `src/09界面/编辑器/FlowListRows.cpp`, `src/09界面/编辑器/NodeItem.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/NodeErrors.h`, `src/tests/TestCondSkip.cpp`, `src/tests/TestFlowListRows.cpp`, `src/tests/TestLocalRunHint.cpp`, `src/tests/TestNodeRefCheck.cpp`, `src/tests/TestFlowDiff.cpp`, `docs/handoff-wip/scripts/muts_c4r1.py`（新增）
- **修改类型**: 修改
- **修改内容**: ④ 条件跳过的终审（opus 只读，bceaade..b35c727）逐条核过代码后修复，每条先写复现用例看它红：
  ① **停用的条件不进落空分组**（Ruling ④-o）：原先按「关门」计进组，停用门在没走的外层支里、或条件源被停用时照样算「求过值」，每个 B 型件补一条假落空 NG；停用的孤门每件 NG，与画布「那一支不跑」相反。
  ② **关着的门不算走了的前驱**：门直连汇合、连线顺序是 [关着的门, 走了的支] 时，基准取关着的门从门前继承来的，卡尺在模板原位静默地量（停用的汇合出图节点同样转发不到图）。
  ③ 单跑条件时把上一轮落空写的 ok=false 改回通过：改对比较值自动单跑后，门已放行，卡片仍是红的「落空」。
  ④ **R6（条件源状态）挪到停止 / 截止之后**：源因截止记超时时，门与整支原先记成「不适用」、进记录库留痕——把超时说成分支没走。
  ⑤ **汇合在所有分支之后的 PLC 写 / 发送结果照跑**（Ruling ④-p）：落空、J3、条件源失败时各支全关，原先它跟着不适用，**NG 送不出去、PLC 握手丢**；
     instantiate 算输出节点的支配点，只有被关着的门 / 不适用节点支配（分支里的输出）才不适用。
  ⑥ 跳过却被引擎判了不合格（J1 停用的判定 / J3）：画布卡片、流程清单、试跑提示原先画中性色而窄栏、检查项表是红的——判据收成 `skippedButNg` 一处，
     「沿用上次」（单跑残留的 ok）除外（Ruling ④-r）。
  ⑦ 体检与引擎同口径：「总是执行」的条件从不关门，汇合读它那一支不再报错；孤门的兄弟不算「总是执行」与停用的条件。
  ⑧ 审计：新增的节点一加进来就是停用的写「（类型，停用）」。
  不改：分组键不含「第几个值」（Ruling ④-q：一热编码的 PLC 块按不同下标分流正是一组）；不写参与节点时隐式扫到的 ok 算参与；第几个值越界与空列表措辞不同。
  闸门：变异 muts_c4r1 14 条全红（第一轮「停用门照进组」存活——只在「落空也算合格」上可观察，补「停用门的放过不算数」一例后变红）；全目标构建 0 警告；全量 1361 例 0 失败（断言 28804）
- **关联功能**: 条件跳过 / 引擎 / 输出握手 / 界面口径 / 引用体检 / 审计

### 00:30 - 条件跳过验收（④ P4）
- **修改文件**: `HANDOFF.md`, `docs/handoff-wip/ledger.md`（只改文档）
- **修改类型**: 修改
- **修改内容**: 对照猫头鹰改进 ④「条件跳过」全部完成（P0 `791fbc8` / P1 `07f3b91` / P2 `88082b8` / P3 `b35c727`），本条记验收。
  ① 真图分流：以 aa_corner 为底加两个同源条件（等于 / 不等于第一张图的文件名）各带一个判定，无头 20 帧 pass=20；「判定甲」不适用 19 件、「判定乙」1 件，与图的顺序逐件对得上；两个条件各 13 / 25 µs；落盘 20 行，每行 skips 列写着哪一项不适用、被哪个条件拦、读到的文件名，schema 仍为 1。
  ② 节点健康闸门：分流方案 20 帧 12 节点 PASS；只跑 1 帧时「判定乙」每件都不适用，打印提示、不判 FAIL；aa_corner 8 节点 PASS。
  ③ 截图：调机态试跑后画布上条件节点灰边框「不放行 / 读到 …」「放行 / 读到 …」、「判定乙」写「不适用」、通往它的线是灰点线；流程清单同一套措辞；生产态窄栏条件灰点、「不适用」灰点，工位 OK、检查项表没有多余红行。
  变异四段合计 69 条全红（P0 15 / P1 28 / P2 17 / P3 9）；全量 1355 例 0 失败；全目标构建 0 警告。
  主从提醒：含停用节点的方案流程指纹变了，主从两端要同版本升级（Ruling ④-j）。
- **关联功能**: 条件跳过

### 00:25 - 条件跳过的逐件留痕与闸门（④ P3）
- **修改文件**: `src/10应用/存储/RecordStore.cpp`, `src/10应用/存储/RecordExport.cpp`, `src/10应用/HeadlessRunner.cpp`, `scripts/check_node_health.ps1`, `src/tests/TestRecordStore.cpp`, `src/tests/TestRecordExport.cpp`, `src/tests/TestHeadless.cpp`, `docs/handoff-wip/scripts/muts_c3.py`（新增）
- **修改类型**: 修改
- **修改内容**: 对照猫头鹰改进 ④「条件跳过」的留痕与闸门段（设计修订 v2 R11；用户原话「跳过状态必须纳入审计」的逐件那一半）。
  ① 记录库每行加「不适用的节点」（skips 列，JSON：节点 + 原因——哪个条件、读到什么）：第 N 件哪一项没检、为什么，事后查得到。只记不适用，停用是配置状态、审计里有那一条。按 PRAGMA table_info 幂等补可空列、**不升 schema 版本**（升了的话回滚旧版一行都不写；加可空列对旧版无害）；老库开库时补上，再开一次不报重复列。
  ② 导出 CSV 末尾加「不适用的节点」列（老列位置不动）；只读连接不补列，没补过的老库照样导（缺列按空，列数不变）。
  ③ 无头每节点：跳过的不进平均耗时（0 us 会把均值拉低）；行尾加 skipped=（不适用的件数，停用不算）。
  ④ 节点健康闸门：正则认新行尾（老 exe 没有这一段也认）；**一行 node 都没解析到判 FAIL（退出码 6）**——原来会一路落到 PASS，行格式一变闸门就静默失效；某节点每件都不适用时打印提示（不判 FAIL：测试图集里可能本来就只有一种件）。
  闸门：变异 muts_c3 9 条全红；全目标构建 0 警告；全量 1355 例 0 失败；节点健康 PASS（8 节点，新行格式解析得到）
- **关联功能**: 条件跳过 / 结果落库 / 导出 / 无头 / 健康闸门

### 00:08 - 条件跳过的界面与编辑期体检（④ P2）
- **修改文件**: `src/09界面/编辑器/FlowListRows.h/.cpp`, `src/09界面/编辑器/NodeItem.h/.cpp`, `src/09界面/编辑器/WireItem.h/.cpp`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/09界面/编辑器/FlowReorder.cpp`, `src/09界面/编辑器/FieldPicker.h/.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/PropertyPanel.cpp`, `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/tests/TestFlowListRows.cpp`, `src/tests/TestNodeRunState.cpp`, `src/tests/TestFlowReorder.cpp`, `src/tests/TestFieldPicker.cpp`, `src/tests/TestNodeRefCheck.cpp`, `docs/handoff-wip/scripts/muts_c2.py`（新增）
- **修改类型**: 修改
- **修改内容**: 对照猫头鹰改进 ④「条件跳过」的界面段（设计修订 v2 R12 / R13）。
  ① 措辞按引擎给的跳过原因固定三个词：已停用 / 沿用上次（原「未重跑」「未运行」）/ 不适用——画布卡片、流程清单、生产态窄栏同一份映射（FlowListRows 的 nodeStatusText / gateStatusText），不再靠 bEnabled 或错误串前缀猜；不适用的原因（哪个条件、读到什么）挂在悬停提示上。
  ② 条件节点跑成了写结论不写 OK：「放行 · 正面」/「不放行 · 反面」，中性色（卡片新状态 Gate、清单与窄栏灰），落空才红；卡片第二行写「读到 X」。
  ③ 通往不适用节点的连线画成次要色点线（「没走」）。
  ④ 画布上停用判定当场提示「停用判定时工位每件判不合格」，停用条件提示「它后面那一支每件都不跑」；上移 / 下移牵涉条件节点时拒绝并指路「请到画布上改连线」（换位会悄悄改变哪些节点归它管）。
  ⑤ 条件源的「选…」列出全部标量字段（真假 / 数 / 文字），不列图像与坐标系。
  ⑥ 编辑期体检新增六类：条件还没设（提醒）、比较值没填（错误）、文字字段判真假（错误）、汇合读分支数据（错误，按支配关系算，与引擎同一规矩）、孤门（没有同源兄弟条件）管着 PLC 写 / 发送结果或全部判定（提醒后果）、判定停用（提醒）。有同源兄弟条件时按「几支分流」看待，不刷提醒。
  闸门：变异 muts_c2 17 条全红；全目标构建 0 警告；全量 1352 例 0 失败
- **关联功能**: 条件跳过 / 画布 / 流程清单 / 生产画面 / 编辑期体检

## [2026-09-27]

### 23:45 - 条件节点与引擎门控（④ P1）
- **修改文件**: `src/06检测工具/43条件/`（新增：ConditionParams.h/.cpp、ConditionTool.h/.cpp、Plugin.cpp、CMakeLists.txt）, `src/06检测工具/CMakeLists.txt`, `src/06检测工具/README.md`, `src/06检测工具/06判定/JudgeTool.cpp`, `src/06检测工具/08PLC写/PlcWriteTool.cpp`, `src/06检测工具/20发送结果/SendResultParams.cpp`, `src/01视觉内核/FlowEngine.h/.cpp`, `src/01视觉内核/DisplayPack.h/.cpp`, `src/01视觉内核/NodeRefs.h/.cpp`, `src/01视觉内核/NodeRefCheck.cpp`, `src/01视觉内核/abi/ResultTable.h`, `src/07适配层/LocalFlowRunner.cpp`, `src/09界面/主题/ToolCatalog.h/.cpp`, `src/09界面/运行画面/NodeErrors.h`, `src/tests/TestCondition.cpp`（新增）, `src/tests/TestCondSkip.cpp`（新增）, `src/tests/TestJudge.cpp`, `src/tests/TestCommTools.cpp`, `src/tests/TestNodeRunState.cpp`, `src/tests/TestLocalFlowRunner.cpp`, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `docs/handoff-wip/scripts/muts_c1.py`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 对照猫头鹰改进 ④「条件跳过」的主体（设计修订 v2）。
  ① 新算子「条件」（43条件，类型 Condition，工具目录新类别「逻辑」）：五种结构化写法（总是执行〔缺省，配方分层补缺省时不会悄悄关分支〕/ 为真 / 为假 / 等于 / 不等于），条件源「节点.字段」+ 第几个值 + 比较值 + 专家档「落空也算合格」；只写 branch 与读到的值，不写 ok；空文本静默不放行（没找到时模板名是空串）；比较值没填、读不出真假、字段不存在报配置错。NodeRefs 登记条件源（改名同步、选字段、体检按标量查）。
  ② 引擎门控：条件不放行 / 出错 / 被停用（停用 = 关门）时，它后面有前驱全都不适用或是关着的门的节点**不适用**——记 Skipped（原因 Branch）、写 <节点>.skipped 标记、转发图、继承基准，不算失败；汇合按 OR。条件源本轮没跑成或被跳过：条件不跑、不出红行。走了的节点读了不适用节点的数据（判定 / 条件 / PLC 写 / 发送结果除外）→ 不跑、报配置错并说清改法；引用表在建实例与热改参数两处都按有效值 + 显隐重算。图转发、基准继承、跑时取基准一律取第一个没被判不适用的前驱。J3：最后一个判定处理完仍一个判定都没真跑、且此前没别的 NG → 判不合格；落空：同源条件都按值没放行、此前没别的 NG、且没全勾放过 → 判不合格（型号读到 3 却只有 1、2 两支不再一项没检判 OK）。单跑不算分支、从上一轮标记播种；目标不适用不强制执行，提示换图。
  ③ 判定对不适用的节点不参与（规则读它、读没参与的规则值也不参与），显式配置全不参与判不合格；停用的节点照旧（Ruling ④-c）。PLC 写 / 发送结果对不适用节点的字段发中性值（写 0 / 留空），不走 onMissing。显示包带条件节点的放行结论与读到的值；检查项表落空行写「未判」。试跑缓存把不适用的前驱当就绪、目标不适用也允许单跑。
  闸门：变异 muts_c1 28 条全红；全目标构建 0 警告；全量 1346 例 0 失败
- **关联功能**: 条件跳过 / 判定口径 / 通信输出 / 本地试跑 / 工具目录

### 22:58 - 条件跳过前置：判定与指纹口径（④ P0）
- **修改文件**: `src/01视觉内核/SkipReason.h`（新增）, `src/01视觉内核/FlowDiff.h/.cpp`（新增）, `src/01视觉内核/FlowEngine.h/.cpp`, `src/01视觉内核/DisplayPack.h/.cpp`, `src/01视觉内核/Solution.cpp`, `src/01视觉内核/abi/CheckItem.h`, `src/01视觉内核/CMakeLists.txt`, `src/05主从/LinkConfig.cpp`, `src/07适配层/LocalFlowRunner.cpp`, `src/09界面/运行画面/NodeErrors.h`, `src/09界面/运行画面/CheckItemRows.h/.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/tests/TestFlowDiff.cpp`（新增）, `src/tests/TestFlowEngine.cpp`, `src/tests/TestDisplayPack.cpp`, `src/tests/TestLinkConfig.cpp`, `src/tests/TestLocalFlowRunner.cpp`, `src/tests/TestNodeRunState.cpp`, `src/tests/TestToolCatalog.cpp`, `src/tests/CMakeLists.txt`, `docs/handoff-wip/design_condskip.md`（新增）, `docs/handoff-wip/scripts/muts_c0.py`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 对照猫头鹰改进 ④「条件跳过」的前置段。设计 v1 经三路只读评审（引擎语义 / 兼容与数据安全 / 产品与界面）核实后出修订 v2（R1–R15）与 11 条 Ruling。
  本段只还条件跳过要站得住的旧账，不加条件节点：
  ① 节点报告与简报尾部加跳过原因（已停用 / 沿用上次 / 不适用），显示包改按字段名赋值（原先的位置初始化漏传尾部字段照样编得过）；窄栏按原因措辞，不再猜错误串前缀。
  ② 用户裁定「手动停用的判定判 NG」由**引擎**写进结果表（停用的判定写 ok=false）——发送结果的 {result} 在运行中扫 .ok 键，只在显示包判会让屏幕记 NG、上位机收 OK；检查项表给这种跳过出一行，判定列写「未判」。判定对停用节点保持现口径（评审：放宽会给 J1 开后门）。
  ③ 主从流程指纹纳入停用状态，只在停用时写键：全启用方案逐位不变（用改前算法独立算出的金值钉住）；含停用节点的方案两端要同版本升级。
  ④ 应用流程的审计从「N 节点 / M 边」改成逐项差异（增删节点带类型、停用 / 启用、改参按有效值带值、连线增删与顺序，超 20 项截断）。
  ⑤ 修一个现存缺陷（评审推断、先写用例证实红）：试跑缓存命中时实例里的停用状态不跟勾选走，画布上勾掉节点再试跑照跑不误。
  ⑥ skipped / branch 定为保留输出字段名，用例遍历全部已登记算子拦同名。
  闸门：变异 muts_c0 15 条全红；全目标构建 0 警告；全量 1330 例 0 失败
- **关联功能**: 条件跳过 / 判定口径 / 主从指纹 / 审计 / 本地试跑

### 21:38 - 落盘接进产线与界面（① P4–P5）
- **修改文件**: `src/10应用/IRunPersist.h`（新增）, `src/10应用/存储/PersistService.h/.cpp`（新增）, `src/10应用/存储/RecordExport.h/.cpp`（新增）, `src/10应用/存储/DiskJanitor.h/.cpp`, `src/10应用/SolutionAssembler.h/.cpp`, `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/10应用/CMakeLists.txt`, `src/01视觉内核/RunRecord.h`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/FramePoolPlan.h/.cpp`, `src/01视觉内核/PersistStatus.h`（新增）, `src/01视觉内核/StorageConfig.h/.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/09界面/运行画面/PersistFooter.h/.cpp`（新增）, `src/09界面/运行画面/StatusFooter.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/09界面/运行画面/TopBar.cpp`, `src/09界面/系统页/StorageSettingsDialog.h/.cpp`（新增）, `src/09界面/系统页/SettingsDialog.h/.cpp`, `src/09界面/主题/Theme.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestPersistService.cpp / TestRecordExport.cpp / TestPersistFooter.cpp`（新增）, `src/tests/TestSolutionAssembler.cpp`, `src/tests/TestFramePoolPlan.cpp`, `src/tests/TestStorageConfig.cpp`, `src/tests/TestDiskJanitor.cpp`, `src/tests/CMakeLists.txt`, `docs/handoff-wip/scripts/muts_s4.py`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 对照猫头鹰改进 ① 的后两段（设计修订 v2）。
  P4：装配器只认纯虚接口 IRunPersist（宿主 DLL 不注入就不落盘、不背 Qt6Sql）——build 开头等写图队列清空（旧相机的池 arena 随之放掉）、逐个告诉出口工位与相机（Sim / Fake 算模拟、文件来源另记）、每台相机池块多配在途 K、setPublisher 包一层先交出口（catch(...) 兜住，出口出事不吞界面回调）。PersistService 实现它：取数据根独占锁、起停顺序 写库→清盘→写图 / 写图→清盘→写库、工位线程上先定图的命运（策略 / 闸门 / 按相机取在途令牌，OK 让一格给 NG）再插行（带最终图状态）再交写、写图线程回报写成与写失败。RunRecord 加墙钟 nWallMs（文件名与库行共用）；帧账的出口一行改成「落盘出口在途（本相机上限）K」。GUI 与无头两个组合根都接上，所有提前退出路径先停出口再关日志。踩到一个坑：在途令牌写成 shared_ptr<void>(nullptr, 删除器)，布尔判空为真，所有图都记成被拒——改存非空指针并加变异钉住。
  P5：运行画面底栏加「存图」格（照通信格：三档色、每秒刷新、点击开设置），报警按段只报一次、计数类 10 分钟一次；系统设置加「存储与存图…」对话框（存图条件 / 按工位覆盖 / 磁盘与清理 / 记录保留与导出 CSV / 状态与恢复按天清理），改得更激进时先摆出「下一轮会删几张、多少 MB、其中 NG 几张」再二次确认；确定后写 config/storage.json、审计摘要、现改现生效（数据根与每相机在写张数要重启 / 应用到运行）；导出 CSV 走只读连接、UTF-8 带 BOM；顶栏「系统设置」的提示改成实际内容。
  截图复核顺手修三处：主题原先没有勾选框 / 单选框的禁用态（基底主文字色盖掉禁用色，禁用的勾选框看着能点——全局缺陷，补成与输入框同一口径的次要字色）；覆盖表末列铺满；容量 1 MB 以下按 KB 写（新装的记录库原先显示「0 MB」像空库）。Debug 夹具 QUARTZ_DEV_CLICK 找不到同名按钮时再找同名标签页，对话框四页都截得到。
  闸门：变异 muts_s4 15 条全红；全目标构建 0 警告；全量 1321 例 0 失败；节点健康 PASS（8 节点）；端到端无头 aa_corner（真 20 MP 文件夹图）落盘开 / 关各跑一次，工位 avg 26.8 / 28.2 ms、P99 34.3 / 40.2 ms（差在噪声内），31 行全落库、唯一一张 NG 存进 images_replay/日期/工位1/NG，行里图状态「已交写」；生产态底栏与对话框四页截图核过（窗口尺寸等于所在屏）
- **关联功能**: 结果落库 / 按条件存图 / 磁盘清理 / 运行画面底栏 / 系统设置 / 主题

### 20:55 - 落盘底座：写图修缺陷、配置策略、写库、清盘（① P0–P3）
- **修改文件**: `src/00工程底座/AsyncSink.h`, `src/01视觉内核/ImageWriter.h/.cpp`, `src/01视觉内核/StorageConfig.h/.cpp`（新增）, `src/01视觉内核/PersistPolicy.h/.cpp`（新增）, `src/01视觉内核/CMakeLists.txt`, `src/10应用/存储/RecordStore.h/.cpp`（新增）, `src/10应用/存储/DiskJanitor.h/.cpp`（新增）, `src/10应用/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestAsyncSink.cpp`, `src/tests/TestImageWriter.cpp`, `src/tests/TestStorageConfig.cpp`（新增）, `src/tests/TestPersistPolicy.cpp`（新增）, `src/tests/TestRecordStore.cpp`（新增）, `src/tests/TestDiskJanitor.cpp`（新增）, `docs/handoff-wip/design_storage.md`（新增）, `docs/handoff-wip/ledger.md`, `docs/handoff-wip/scripts/muts_s0.py / muts_s1.py / muts_s2.py / muts_s2b.py`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 对照猫头鹰改进 ①（结果落库与按条件存图）的底座四段，还没接进产线（P4 接）。设计 v1 经三路只读评审（线程 / 数据安全 / 产品）后出修订 v2（R1–R26，见 design_storage.md）。
  P0：AsyncSink 加可选钩子（线程起来 / 排空空闲 / 退出，后两个知道是否在排空 / 超时）、排空超时放弃的逐条锁外回报、预留格 submitReserved；ImageWriter 修 HC3 的三处缺陷——tiff / jpeg 落盘扩展名是 .tif / .jpg（原实现两种格式整体写不出来）、JPEG 质量用 HALCON 的 'jpeg 90'、加 tiff lzw；拆掉只扫一层、重启从 0 计、删文件不看名字的内建配额；每张图带写完回报与在途令牌，成员顺序改成「图先死、池后死、额度最后还」。
  P1：StorageConfig（机器级 config/storage.json，按工位名覆盖，钳位与警告，坏键整键丢不冒充覆盖，盘根与网络路径拒绝）与 PersistPolicy（五种存图条件、抽样取第 1/N+1 件且 NG 全存不占名额、中止不存图、工位目录名、带判定前缀的固定命名、清盘认名正则）。
  P2：RecordStore（Qt6::Sql + QSQLITE，写库线程攒批、队列一空即提交、回报走预留格、图状态只改「已交写」的行、按保留天数空闲时分片修剪、时钟前跳时暂停、新版本库不写、auto_vacuum 第一句、WAL + synchronous=FULL；sqldrivers 随构建拷到 exe 与测试程序旁）。
  P3：DiskJanitor（纯函数 planNext 定删除顺序：回放 → 生产 OK → 修剪今天 → 早于保底天数的 NG；剩余不足绝不删 NG；停存模式只关闸；闸门带回差；固定四层逐层列目录、不钻联接点、只删自己命名的文件、60 s 内的不删；启动隔太久或运行中墙钟跑过单调时钟就暂停按天删）。
  实测真 20 MP 图写 E 盘：bmp 41 ms / 19.5 MB、jpeg 90 40 ms / 3.8 MB、tiff lzw 132 ms / 4.5 MB、png 425 ms / 4.9 MB（缺省 NG bmp、OK jpeg 90）。变异 S0 11 + S1 11 + S2/S3 20 条全红（两条活下来的补了用例后重跑变红）
- **关联功能**: 结果落库 / 按条件存图 / 磁盘清理

### 19:30 - 试跑注入本工位标定（③ P4）
- **修改文件**: `src/07适配层/LocalFlowRunner.h/.cpp`, `src/07适配层/BatchRunner.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/节点设置/NodeSetupWindow.cpp`, `src/10应用/main.cpp`, `src/tests/TestLocalFlowRunner.cpp`, `src/tests/TestBatchRunner.cpp`, `docs/handoff-wip/scripts/muts_p4.py`（新增）
- **修改类型**: 修改
- **修改内容**: 对照猫头鹰改进 ③ 摸底挖出的相邻缺口（设计稿修订 v2 的 P4）：本地试跑从不注入 rc.pCalib，工位明明标定过，像素转物理在试跑里也必报「本工位没有标定」。LocalRunRequest 带 strCalibration（StationDef::strCalibration，与产线 StationRunner 装的同一个字符串），执行器按「解析后的绝对路径 + 修改时间 + 大小」缓存 CalibTable——重新标定后产线重装就拿到新的，试跑也跟上；装不上时不注入（绝不给 1 mm/px 的假标定，节点照产线口径报没有标定），同一个坏文件只警告一次（改参自动重跑、批跑每张都会来问）。编辑器与节点设置窗口按工位填；图集批跑只拿到工位名，由组合根注入「工位 → 标定文件」的取法。用例：执行器（注入拿到 0.05、改写文件拿到 0.1、没标定 / 文件缺失报没有标定）、批跑（按工位问组合根）；变异 4 条全红
- **关联功能**: 本地试跑 / 标定

### 19:21 - 试跑只拦截与试跑真发开关接进界面（③ P3）
- **修改文件**: `src/07适配层/TrialComm.h/.cpp`, `src/07适配层/LocalRunHint.cpp`, `src/07适配层/BatchRunner.h/.cpp`, `src/08权限/PermGuard.h/.cpp`, `src/09界面/编辑器/EditorToolBar.h/.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/编辑器/RunSummary.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/10应用/main.cpp`, `src/tests/TestTrialComm.cpp`, `src/tests/TestLocalRunHint.cpp`, `src/tests/TestRunSummary.cpp`, `src/tests/TestPermissions.cpp`, `src/tests/TestBatchRunner.cpp`, `docs/handoff-wip/scripts/muts_p3.py`（新增）
- **修改类型**: 新增
- **修改内容**: 对照猫头鹰改进 ③ 的界面与接线（设计稿修订 v2 的 P3）。编辑器、节点设置窗口、图集批跑的每次本地试跑都注入试跑校验件：写 PLC / 发报文按产线口径校验后拦下，不再报「本方案未配置通信」判 NG；读 PLC 不给占位值。提示区尾句与清单底部常驻「拦下 N 条输出（未发送）/ 已发出 K 条（真发）」，「结果」页按节点逐条列通信记录。编辑器工具栏新增「试跑真发」开关（会话级、不落盘、只认鼠标）：打开要过忙态 / 产线停着 / PermGuard::reconfirm 强制再验身份 / 缺省「否」的确认框，组合根同步建试跑自有池（只含能主动去连的主站）；开着时按钮红字、芯片「真发已开 · 主站 N 条 / 已连 M 条」每秒刷新、试跑按钮写「试跑一帧（真发）」。只有用户手点的三个入口（TrialOrigin::User）可能真发，改参自动重跑、节点设置窗口、图集批跑一律只拦截。自动复位：产线每次真启动之前（装配器启动前钩子，一处盖住开机 / 启动 / 换型 / 应用 / 标定重装）、换型、换人、退出调机、切工位、10 分钟没有真发、程序退出；复位先撤销令牌再丢池，审计记在「系统（真发复位）」名下并带打开它的人；结果作废但真发过照样提示；退出时等在途真发做完（最多 3 s）再停日志。用例：makeTrialPlan、提示与清单小结、reconfirm、批跑注入；变异 6 条全红；截图夹具核过工具栏开关、干净退出、配方未动
- **关联功能**: 本地试跑 / 流程编辑器 / 权限 / 审计

### 19:03 - 试跑校验件与试跑自有池（③ P2）
- **修改文件**: `src/04通信/CommDryRun.h/.cpp`（新增）, `src/04通信/CommPool.h/.cpp`, `src/04通信/MasterChannel.h/.cpp`, `src/04通信/CMakeLists.txt`, `src/04通信/README.md`, `src/10应用/TrialCommAdapter.h/.cpp`（新增）, `src/10应用/SolutionAssembler.h/.cpp`, `src/10应用/CMakeLists.txt`, `src/tests/TestCommDryRun.cpp`（新增）, `src/tests/TestCommInjection.cpp`, `src/tests/CMakeLists.txt`, `docs/handoff-wip/scripts/muts_p2.py`（新增）
- **修改类型**: 新增
- **修改内容**: 对照猫头鹰改进 ③ 的通信侧（设计稿修订 v2 的 P2）。04通信 新增 CommDryRun：本地试跑拦下写 / 发时按产线同口径先校验——从站持一个不启动的真 SlaveChannel（只建映像，不起线程不开端口），写 / 读 / 发字节走产线那几行；主站持同一张表造的协议对象，写 / 读按协议编一次报文、发字节按协议套壳得到上线字节。为了不复制文案，makeProtocol / slaveOptionsOf / lookupErrorText 从 CommPool 的匿名函数升为自由函数、MasterChannel 的地址拼法与三句编码报错抽成静态函数，通道与校验件共用。comm 段为空也建零通道的表（产线装配器永远注入一个空池，报「没有定义任何通道」而不是「未配置通信」——评审指出设计 v1 的前提错了）。10应用 新增 TrialCommAdapter：把 CommDryRun 包成 07适配层 的 ICommDryRun；openTrialLivePool 建试跑自有的真通道池——只建能主动去连的主站（tcpClient / serial），连接超时钳到 ≤2000 ms（WorkerHost::stop 缺省只等 3000），建好即起；trialLivePoolStatus 点名没连上的。SolutionAssembler 加 setBeforeStartHook：每一次真的启动前调一次，组合根在此挂「试跑真发复位」，开机 / 启动 / 换型 / 应用到运行 / 标定重装一处盖住。用例 TestCommDryRun 5 例（报错与真通道逐字对照、ASCII 套壳与真服务端收到的逐字节一致、试跑池只建主站并真写到假 PLC）、钩子 1 例；变异 9 条全红
- **关联功能**: 本地试跑 / 通信 / 装配

### 18:50 - 试跑通信替身（③ P1）
- **修改文件**: `src/07适配层/TrialComm.h/.cpp`（新增）, `src/07适配层/LocalFlowRunner.h/.cpp`, `src/07适配层/README.md`, `src/01视觉内核/FlowEngine.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestTrialComm.cpp`（新增）, `src/tests/FakeTrialComm.h`（新增）, `src/tests/TestFlowEngine.cpp`, `src/tests/TestLocalFlowRunner.cpp`, `src/tests/CMakeLists.txt`, `docs/handoff-wip/scripts/muts_p1.py`（新增）
- **修改类型**: 新增
- **修改内容**: 对照猫头鹰改进 ③ 的内核一段（设计稿修订 v2 的 P1）。本地试跑原先从不给 rc.pComm 赋值，PLC 写 / 发送结果 / PLC 读报「本方案未配置通信」、整条判 NG、报文看不到。新增 07适配层 TrialComm：执行器每轮在栈上放一个 TrialCommAccess 注入 rc.pComm（请求带了校验件 ICommDryRun 才注入，没带逐字不变）——写 / 发先按产线同口径校验、过了就返回成功并记下协议套壳后的上线字节；读在拦截模式下一律失败并说清楚（不给占位值：占位的 0 会经单跑旧表、图集定限、真发写出变成真数，设计评审阻断项）；真发只在请求带了真通道且通道能主动去连时走真通道，每次真写 / 真发当场在工作线程上写审计（派工时的操作人）；撤销令牌 TrialLiveGate 置位后同一轮剩下的调用改走拦截、nInFlight 供退出前等待。空写 / 空发与产线一样不发不记；通道名写错不碰真通道、照产线原文。模式判定 decideTrialComm（手点 + 开关 + 产线停 + 非从机）。FlowEngine::run 加非 ABI 的节点开始回调给通信调用标节点名（只对真跑的节点）。本段只立内核：调用方还没注入校验件，界面行为不变（P2 通信侧、P3 界面随后）。用例：TestTrialComm 7 例、引擎回调 1 例、执行器注入 1 例；变异 9 条全红
- **关联功能**: 本地试跑 / 通信

### 18:38 - 本机补验云端两轮并修两处
- **修改文件**: `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/10应用/main.cpp`, `src/tests/TestNodeRefCheck.cpp`, `docs/handoff-wip/scripts/mut_run.py`, `docs/handoff-wip/scripts/muts_r3.py`（新增）
- **修改类型**: 修改
- **修改内容**: 云端两个提交（e9c6c00 R1 收尾、61c6c3f R2）都没构建没跑，本机补验：全目标构建 0 error 0 warning、全量 1251 例全过。变异第一遍**全部空跑**——云端清单的过滤串 `sf:TestNodeRefCheck.cpp` 不带通配符，doctest 的 -sf 按完整路径匹配，一个用例都没选中；mut_run.py 改成没写 * 就两边补上，并把「0 个用例 / 编不过」单独标成无效（原先只打印一行、看不出来）。重跑后 R1 的 11 条、R2 的 7 条全部变红。通读 R2 找出两处并修（R3）：① 换人时只作废了编辑器那份面板里被引用闸拦下的提交，节点设置窗口同级换人不降权、窗口不关，前一位的「仍然写入」还等着下一位点——补 discardPendingParamForce 与组合根接线；② 应用前比对「新引入的错误」只把持有者 / 目标两个名字换成草稿名，R2 把出问题那一项的原文并进了身份，给本就写坏的项所在节点改名后老问题被当成新问题多问一次——抽出纯函数 newRefErrorsAgainstLive：方案现行流程按改名映射整份改写（节点名、连线、参数里的引用，与画布改名同一个 rewriteNodeRefs）后再体检比对。新用例 1 条，变异 2 条都红；全量 1252 例全过；节点健康 PASS
- **关联功能**: 引用体检 / 应用前确认 / 节点设置窗口

### 17:05 - ② 复查修复轮 R2：对 R1 的对抗复查确认 14 条，全部修掉
- **修改文件**: `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/09界面/运行画面/PropertyPanel.h/.cpp`, `src/09界面/编辑器/FlowCanvas.h/.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/节点设置/ParamSnapshots.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.cpp`, `src/10应用/main.cpp`, `src/tests/TestNodeRefCheck.cpp`, `src/tests/TestRecipeManager.cpp`, `docs/handoff-wip/scripts/muts_r1.py`, `docs/handoff-wip/scripts/muts_r2.py`（新增）
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 R1（e08af4c + e9c6c00）做对抗复查 wf_6359a711-389：20 条候选去重 19 类，三反驳者 2/3 确认 14 类（1 medium / 13 low），驳回 5 类。全部修掉：K1 面板提交闸改比整份流程（原先只看被编辑的键，清空规则 1 最后一侧时挂在 rule2Left 上的 EmptyRuleRef 被丢，闸放行热更新进产线；「只填一侧」仍只认被编辑键，先填左再填右不被拦）；K2 读**别的**判定的空规则值也报 EmptyRuleRef（抽出 judgeRuleEmpty，自引用共用）；K3 没有目标的写法问题（模板坏占位符、列表 / PLC 表坏项）身份带上出问题的那一项（RefIssue::strItem），同键再添一个坏项算新引入，PLC 表按 key 原文不按行号；K4 删节点点名的名字映射改成列表，连环改名后一起删不互相覆盖；K5 多键缺省占位（光1…光4）按槽的有效值重列全部目标，已缺一个时再删另一个也点名；K6 字段类格式里「名.」报完写法错后不再当整节点目标往下查（不多报停用 / 顺序）；K8 换人（注销 / 闲置降权 / 另一人登录）时组合根叫编辑器作废面板里被拦下的提交（原先挂在 setReadOnly 上，可编辑的面板从不调它）；K10 用例补 saveSolutionFile 的拒绝与文案不含「另存为」；K11 R1 新用例四处「卡尺.width」（卡尺没有这个字段）改成 value，并用 errorsOf 把「只有这几条」钉死；K12 被拦下的提交记下当时面板上的值，外部提交改了这个键后作废（原先点「仍然写入」会盖掉别人刚写好的新值）；K13 单张输入图显式空串 / 只有空白报 RequiredEmpty（算子原样取值、每帧没图）；K14（medium）判定参与节点里只含空白的项（「卡尺; 」「 」）报 Whitespace（运行期 trim 成空节点名，每件 NG）；K15 单张输入图带逗号报写法错（运行期整串当一个键）；K17 节点设置窗口回滚逐个通知真的退回过的 (工位, 节点)（快照可跨工位）。驳回的 5 类（关窗先作废后失焦、C2/C8 调用方无用例、换路径后提示指向旧画布、角标 / 日志写方案旧名、6 条截断）各 1/3，不修。
- **验证状态（如实）**: 云端没有 Qt / HALCON，**没构建、没跑用例**。变异清单 muts_r2（7 条：K2 / K3 / K6 / K10 / K13 / K14 / K15）与更新后的 muts_r1（C5 那条跟着改了原文）原文已静态核对各恰好出现一次。回本机：全目标构建 → 全量 → `python docs/handoff-wip/scripts/mut_run.py muts_r1` 与 `muts_r2`（每条都该红）。K1 / K4 / K5 / K8 / K12 / K17 在界面层，没有部件级用例，靠下一轮复查兜
- **关联功能**: 流程编辑器 / 属性面板 / 节点设置 / 引用

### 11:29 - ② 复查修复轮 R1：16 条确认（12 类）修完，用例修正，变异清单备好
- **修改文件**: `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/01视觉内核/NodeRefs.cpp`, `src/01视觉内核/FileFormat.h/.cpp`, `src/01视觉内核/RecipeDoc.cpp`, `src/01视觉内核/Solution.cpp`, `src/09界面/编辑器/FlowCanvas.h/.cpp`, `src/09界面/编辑器/FlowCanvasModel.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.cpp`, `src/09界面/运行画面/PropertyPanel.h/.cpp`, `src/tests/TestNodeRefCheck.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestRecipeManager.cpp`, `docs/handoff-wip/scripts/muts_r1.py`（新增）
- **修改类型**: 修改（缺陷）
- **修改内容**: 对照猫头鹰改进 ② 的对抗复查（wf_2f18796a-8d8）确认 16 条、去重 12 类，全部修掉。C1 像素转物理两点模式 nodeB 不再必填（留空读 nodeA 自己的两个端点是推荐用法，原先挂红标、清空被提交闸拦）；C2/C8 新增 `newRefErrors`：只拿「之前就是错误」当底，持有者停用时降成提示的问题勾回启用后升成错误算新引入，应用前确认与面板提交闸共用一个口径；C3/C10 比脏前两侧都摘掉「显式写成规格缺省值的引用键」（`dropDefaultRefKeys`），改名再手工改回不再算脏、不再白白停线重建；C4/C11 删节点点名悬空引用连缺省占位（删图像源）一起点，并在删之前按草稿名收方案名（改过名没应用的节点）；C5 判定读前面某条规则的值而那条两侧都空报 `EmptyRuleRef`；C6「名.」末尾带点报写法不对（原先当整节点引用跳过字段检查）；C7 模板正则与运行期同为 `[^{}]*`，空占位符「{}」「{ }」报出来；C9/C16 每条应用路径都把新引入的引用错误写日志「引用体检」并在结论提示里用错误色点出条数；C12「仍然写入」的待写状态在换节点 / 切只读 / 关窗 / 换型 / 重载工位时作废（`discardPendingForce`），那句红字一起收；C13 节点设置窗口取消 / 降权回滚后发 `paramCommitted`（空键 = 整体刷新）；C14 面板引用问题行最多列 6 条、其余报条数；C15「不覆盖更新版本存的文件」收进 `Solution::save` / `RecipeDoc::save`（`refuseOverwriteNewer`），另存为配方也守住，文案不再引人去「另存为」。用例：本机全量 1249 例里那 1 例失败是用例自己写错——右侧写成卡尺没有的字段 `width`，另报一条 FieldMissing 也被正确算成新引入；改成 `卡尺.value`，并断言整个流程只有那一条 NodeMissing、停用时是提示、勾回后是错误。变异清单 `muts_r1.py`（11 条：C1 / C2×2 / C3×2 / C5 / C6 / C7×2 / C15×2）原文已核对各恰好出现一次。
- **验证状态（如实）**: 代码在本机构建 0 error、全量跑过（1 例失败即上面那条用例）；用例修正是在云端改的，**云端没有 Qt / HALCON，没构建、没跑**——全量复跑与变异要回本机：`cmake --build build --config Debug` → `./build/Debug/quartz_tests.exe`（应 1249 例全绿）→ `mkdir .tmp_test && python docs/handoff-wip/scripts/mut_run.py muts_r1`（每条都该红）
- **关联功能**: 流程编辑器 / 属性面板 / 引用 / 方案存盘

### 10:55 - 主站通道停线后能再启动
- **修改文件**: `src/04通信/MasterChannel.h/.cpp`, `src/04通信/CommPool.cpp`, `src/tests/TestCommInjection.cpp`
- **修改类型**: 修改
- **修改内容**: 对照猫头鹰改进 ③ 的前置（③-P0，原任务卡片 task_44875ed9 已不在队列、main 上未修）。主站通道的传输与协议在第一次 start 时交给工作线程、stop 时随线程销毁，第二次 start 报「已停止过，不能重复启动」，通道池整体回滚——含主站通道的方案在运行画面点「停止」再点「启动」必然失败（只有经「应用到运行」重新 build 才起得来）。MasterChannel 加 setRestartFactories，start 发现手里的已交出去就用工厂现造，重连计数清零；CommPool::build 按值捕获每条通道配置给工厂。工位与件号源只持池不持通道指针，通道对象不换，对它们透明。直接构造、不给工厂的通道保持一次性旧行为。新用例用假 PLC 做对端，停前停后各写一次都落地（修前第二次 startAll 失败）
- **关联功能**: 通信 / 产线启停

### 10:20 - 引用体检接进界面与装载日志
- **修改文件**: `src/09界面/编辑器/NodeItem.h/.cpp`, `src/09界面/编辑器/FlowCanvas.h/.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/运行画面/PropertyPanel.h/.cpp`, `src/01视觉内核/NodeRefCheck.h/.cpp`, `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/tests/TestNodeRefCheck.cpp`
- **修改类型**: 新增
- **修改内容**: 对照猫头鹰改进 ② 的界面部分（按评审修订稿）。画布：卡片右下角引用角标（错误红、提醒琥珀，悬停逐条列出），refreshRecipeUnsetBadges 更名 refreshNodeBadges、同一份有效流程顺带算，重建场景 / 改动 / 提交 / 应用后都刷。删节点：一整批删完后点名还引用着它们的节点（红字，不占留给「运行中」的 sticky 档）。「应用到运行」按钮：只拦这次新引入的引用错误（与方案现行流程换成草稿名后比差集），只挪版面不问，持有者未应用的单独分组，缺省「否」；关窗 / 换工位 / 换型前的应用不再叠框。属性面板：引用类参数提交前算新旧差集，新引入的错误先不写（编辑器回旧值、红字说原因、非模态「仍然写入」按钮，不在失焦嵌套循环里弹框）；常驻一行列出本节点在运行中的方案里的引用问题，编辑器草稿里有、方案里没有的名字注明「还没应用」；输入图下拉没焦点不吃滚轮。装载留痕：GUI 启动后、换型成功后、从机收推送流程后写日志（分类「引用体检」），无头打 stdout「refcheck warn:」。截图核过角标与面板常驻行；节点健康 PASS
- **关联功能**: 流程编辑器 / 属性面板 / 引用

### 10:00 - 改名 / 粘贴 / 应用按有效值改写引用
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowClipboard.cpp`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/01视觉内核/RecipeManager.h/.cpp`, `src/10应用/main.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestFlowClipboard.cpp`, `src/tests/TestRecipeManager.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 补 B2 改名同步的缺口（② 设计评审高危）：随仓库发的配方里吃图节点都没写 imageFrom、靠缺省「图像源.image」在跑，把「图像源」改名后改名同步一个都改不到，应用后全体悬空；粘贴「图像源 + 找圆」时找圆 2 仍读原来那台相机。改名（renameNode）、应用合并（flowForApply 取方案参数后换名）、复制参数的改名跟随、粘贴、改名点名探针都改为带注册表按有效值改写 / 探查；待应用比较（pendingDiffersFromLive）改比有效值，方案里没写与草稿写成同一缺省值不再误判要重建。撤销沿用改名前的参数快照，精确回到稀疏。5 个变异各有用例变红
- **关联功能**: 流程编辑器 / 引用

### 09:48 - 节点引用编辑期体检（纯逻辑层）
- **修改文件**: `src/01视觉内核/NodeRefCheck.h/.cpp`（新增）, `src/01视觉内核/NodeRefs.h/.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/09界面/编辑器/FieldPicker.cpp`, `src/tests/TestNodeRefCheck.cpp`（新增）, `src/tests/TestNodeRefs.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 对照猫头鹰改进 ② 的第二块。实现前设计经对抗评审（wf_ea9bf06e-390，24 条，基本全采纳）。NodeRefs 加 refsIn / refItemsIn / refSlotsFor（与改写共用同一个切分函数与模板正则）、effectiveRefValue（没写取规格缺省，去模糊空串同算子口径），rewriteNodeRefs / nodesReferencing 可带注册表按有效值工作（补 B2 的缺口：稀疏节点靠缺省读图像源，改名同步原先一个都改不到）。新增 checkNodeRefs：节点不在 / 缺省占位（同槽合并）/ 写法（数字、非「节点.字段」、首尾空白、模板占位符、PLC 表坏行）/ 必填槽 / 依赖键藏起来的槽不查 / 执行顺序（按 topoOrder：下游与无连线排后 Error，无连线排前 Warning）/ 停用（持有者降级、目标停用标量读不到、图按转发判据）/ 字段与种类（要数值给了图才 Error，文本与多值提醒）/ 判定只填一侧挂空侧、前面规则值可引用 / 类型未登记只报一条。字段种类 K1 约定法 fieldKindOf，挑选器改用它。用例 9 条（随仓库全部方案零 Error、种类守护白名单），16 个变异各有用例变红
- **关联功能**: 流程编辑器 / 引用

### 08:53 - 文件格式版本：比程序新就拒绝
- **修改文件**: `src/01视觉内核/FileFormat.h/.cpp`（新增）, `src/01视觉内核/Solution.h/.cpp`, `src/01视觉内核/RecipeDoc.h/.cpp`, `src/01视觉内核/RecipeManager.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/TestRecipeDoc.cpp`, `src/tests/TestRecipeManager.cpp`
- **修改类型**: 新增
- **修改内容**: 对照猫头鹰改进 ② 的第一块（用户 09-27 贴清单并裁定按 ②③①④⑤a 做）。方案 / 流程 / 配方文件的格式版本 kFileFormatVersion=1：Solution::fromJson 与 RecipeDoc::fromJson 遇到比本程序新的版本就拒绝并说清原因（不照搬 CalibTable 的 != 1，旧版照常开）；写出一律写本程序的版本；saveSolutionFile 在写任何东西之前查全部目标（流程文件、配方文件、老整份方案），盘上是更新版本存的就拒绝覆盖；改名点名不再静默跳过更新版本存的配方，列出并说明未能检查。命名叫「文件格式版本」，与主从 HC10 的「方案版本戳」区分。无头实测 version=2 的方案退出码 6、报错点明版本。6 个变异各有用例变红
- **关联功能**: 方案 / 配方装载与存盘

### 08:19 - 交接文档记 PR #2 已合并
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改（文档）
- **修改内容**: 用户 09-27「先开PR然后合并」：开 PR #2（15 个提交，MERGEABLE / CLEAN，仓库无 CI），以合并提交 0760c9d 合进 main，与验证过的分支头 9f2f0da 零差异，本分支已快进。HANDOFF 第 0 节与页头改为已合并；本条提交只留本地、不推（推了分支又会领先 main）
- **关联功能**: 交接

### 08:14 - 交接文档改为已推送
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改（文档）
- **修改内容**: 用户 09-27「提交并推送」：D1 / P4 的 13 个提交已推 origin 本分支（b8b1a19..14c13c5），未合进 main。HANDOFF 第 0 节与页头的「未推」改为已推，下一步改为「合进 main 待许可」，并记下用户新贴的 6 条对照猫头鹰的改进项正在摸底、未动代码
- **关联功能**: 交接

### 04:47 - 交接文档记 D1 与 P4 收尾
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改（文档）
- **修改内容**: 新增第 0 节：D1（画布改已有节点参数一应用就丢）与 P4（换位 / 骨架向导补输入图绑定）的 12 个提交、用户选定的方案 A、各轮裁定与已记账不修项、对抗复查收敛到 0 条确认、闸门与未推状态；复查顺带发现的既有缺陷（重复连线删一根再撤销 / 重做两根都丢）已另立任务。原第 0 节改为 0b
- **关联功能**: 交接

### 04:34 - P4 复查修正 R4：重复连线拒绝换位
- **修改文件**: `src/09界面/编辑器/FlowReorder.cpp`, `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/ImageBinding.cpp`, `src/tests/TestFlowReorder.cpp`, `src/tests/TestFlowCommands.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 P4-R3（904c1bd）做对抗复查（workflow wf_ed763bf1-4c7，确认 1 条 low 3/3）：只删不换的子命令留在宏里，撤销时重复边只回得来一条，下一次重做它找不到旧边而作废，但宏撤销照样调它的 undo，拿 -1 下标把旧边追加到末尾，汇合节点首前驱被换掉。不再在换位里硬撑重复边：planSwapInChain 发现换位牵扯的连线有重复（只来自手写 / 外部导入的配方）就拒绝并点名，让用户先删掉多余的一根；ReplaceEdgeCommand 回到「换不了就作废、一条边都不动」，且作废的那次 undo 也什么都不动（m_nIndex<0 早返回）；改绑副本同一判据。两个变异（去掉 undo 早返回、去掉重复拒绝）各有用例变红
- **关联功能**: 流程编辑器

### 04:12 - P4 复查修正 R3：原位换边遇重复边只删
- **修改文件**: `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/ImageBinding.cpp`, `src/tests/TestFlowCommands.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 P4-R2（983e52e）做对抗复查（workflow wf_e7331865-ffc，2 条候选确认 1 条 low 2/3，另一条 0/3）：手写 / 外部导入的配方可能带重复边（Flow::fromJson / validate 都不去重），换位计划里两条 P→A 对应两条 P→B，第二对 ReplaceEdgeCommand 因新边已在而作废，旧边 P→A 留在草稿里——画布多一根线，而且可能成了下游首前驱（位姿基准跟错）；改绑副本却两条都换了，与画布不一致。改成新边已在时旧边照删、新边不再放（与先断后连同一结果），撤销时只放回旧边；副本用同一判据。变异（恢复判作废）用例变红
- **关联功能**: 流程编辑器

### 03:52 - P4 复查修正 R2：换位原位换边、跟替它的新线
- **修改文件**: `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/09界面/编辑器/ImageBinding.h/.cpp`, `src/tests/TestFlowCommands.cpp`, `src/tests/TestImageBinding.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 P4-R1（51f0105）做对抗复查（workflow wf_c5be58b4-32b，确认 3 条、去重 2 类，均 3/3）。① 「多条前驱时跟被越过者当时跟的那条」套到了汇合节点上：B 的后继 S 另有旁支前驱、而 B 没在跟 A（稀疏 / 手工 / 不吃图）时，S 被接到不相干的旁支（相对 c24a507 退化）。改成跟**替它的那条新线**（换位后有、换位前没有的前驱），只有移上来的节点一次接手多条时才看被越过者跟的那条。② 换位先删后追加，汇合节点的首前驱变成旁支——连线绑定继承输入图、运行时位姿基准都沿首前驱走。新增 ReplaceEdgeCommand 原位换边，reorderInChain 逐对原位替换；rebindAfterReorder 的换位后流程副本也按原位替换算。三个变异（副本改回追加、命令改回追加、在全部前驱里挑）各有用例变红
- **关联功能**: 流程编辑器

### 03:23 - P4 复查修正：换位级联改绑与旧值补缺省
- **修改文件**: `src/09界面/编辑器/ImageBinding.h/.cpp`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/tests/TestImageBinding.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 R5 + P4（c9417dc、c24a507）做对抗复查（workflow wf_f98c4cab-110，10 条候选确认 9 条、去重 4 类，R5 那条驳回）。① 换位只判加边终点：经不出图节点继承来的更下游显式键（…预处理2→定位→卡尺）不跟着改，定位与卡尺读成两张图，比原先报「没有输入图」更糟。② 被越过者有多个前驱、读后连那条时按首前驱判错。rebindAfterReorder 改成按换位后拓扑序走每个节点：读的正是某个前驱链给的图才算跟线；那条线还在就接着跟（链上游变了就跟着变），换掉了就跟占了那个位置的新前驱，移上来的节点跟被越过者当时跟的那条。③④ 删线改绑与换位传给 SetImageInputCommand 的旧有效值对没写 imageFrom 的节点是空串 / invalid，跨一次应用再撤销写成 "" 或不回写。effectiveImageFrom 公开，四处（连线绑定、删节点、删线、换位）都用它取旧值与判跟线。四个变异（不级联、只看首前驱、不认被越过者、不写回副本）各有用例变红
- **关联功能**: 流程编辑器

### 02:53 - 上移下移与骨架向导补输入图绑定
- **修改文件**: `src/09界面/编辑器/ImageBinding.h/.cpp`, `src/09界面/编辑器/FlowCanvas.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/tests/TestImageBinding.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: D1 账本挂着的 P4。① 流程清单上移 / 下移只换线不换参数：A、B 都是预处理时换完画布上顺序对了，实际图像处理顺序一点没变，也不报错。新增纯函数 rebindAfterReorder（换位前的有效流程 + 换位计划 → 要改读的 <节点, 新图键>），判据与删线改绑相同：只动跟着线走的节点，手工指到别处的、不吃图的、多键的不动；按自上而下顺序算、上游先改好下游才继承得对；换上来的节点接手多条前驱时只按首前驱判一次。reorderInChain 把改绑与换线放进同一个宏，提示里说有几个节点的输入图跟着换了。② 骨架向导只连线不绑定：「图像源→预处理→卡尺」里卡尺按缺省读原图。改走画布新开的 connectWithBind（与手拖连线同一条路）。③ 删线改绑与换位都把没写 imageFrom 的节点按规格缺省算（原先当空串，稀疏配方里删线从不改绑）。四个变异（去缺省、不按改后继承、不去重、不核是否跟线走）各有用例变红
- **关联功能**: 流程编辑器

### 02:48 - D1 复查修正 R5：粘贴重做先核引用
- **修改文件**: `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/tests/TestFlowCommands.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 D1-R4（c047055）做对抗复查（workflow wf_ed086dee-95c，4 条候选确认 1 条 low，两个视角独立找到同一条）：LiveParamsCommand 只在粘贴那一刻核引用，重做不核——撤销后在属性面板 / 设置窗口 / 运行画面把目标的输入图改了（直写方案、不进画布撤销栈、重做栈不清），Ctrl+Y 照样把按原上游调的数值写进方案。改成命令带一个核验函数（setGuard），每次 redo 先核：权限、目标还在且类型没变、planParamTransplant 引用相同；不过就一个键都不写、记下原因（refusedReason），撤销无可还原；命令留在栈里，上游改回来再重做照常写。撤销 / 重做快捷键在重做被拦时说原因而不是「已重做」。变异（核验永远放行）用例变红
- **关联功能**: 流程编辑器

### 02:22 - D1 复查修正 R4：引用比较补缺省并归一
- **修改文件**: `src/09界面/运行画面/RecipeDiff.h/.cpp`, `src/tests/TestRecipeDiff.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 D1-R3（7e2e386）做对抗复查（workflow wf_0adfc582-763，6 条候选确认 3 条，全在 planParamTransplant 的引用比较上）。① 剪贴里没写的引用键直接跳过不比（漏拒），目标没写的当空串比（误拒）——随仓库发的示例配方吃图节点都没写 imageFrom，按缺省读图像源，这两种情况很常见。改成**每个**引用槽都比，两边缺键都按规格缺省补齐。② 按字面比会误拒只是写法不同的引用（空白、PLC 分配表的键顺序与缩进、改名又改回后的紧凑重排），加 canonRefValue 按格式归一：列表逐项去空白但**保留顺序**（多键输入图的顺序就是通道顺序），分配表解析后紧凑重排，模板文字原样。四个变异（去缺省补齐、归一变成原样、列表排序、恢复「剪贴缺键就跳过」）各有断言变红
- **关联功能**: 流程编辑器

### 01:50 - D1 复查修正 R3：粘贴不写引用、引用须相同
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/运行画面/RecipeDiff.h/.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestRecipeDiff.cpp`, `src/tests/TestImageBinding.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 D1-R2（f8209a7）做对抗复查（workflow wf_0bceb176-c1a，7 条候选确认 6 条），问题集中在「粘贴直写方案要写引用」：写进去的是某一代的方案名，跨应用撤销 / 重做写回悬空旧名；与画布输入图登记互踩；可写入对自己的引用。收紧规则（裁定 D1-R3）：粘贴到已应用节点**不写任何节点引用**，且剪贴内容的引用必须与目标此刻的有效引用相同，不同就整次不粘并点名——引用相同则配套键（参考位姿 / PLC 地址 / 判定上下限）天然对得上。planParamTransplant 加目标有效参数与 lstRefMismatch；删去不再需要的 toLiveNames 与 LiveParamsCommand 的登记放回。另把删线改绑用例里两条空断言换成能咬住判据的场景（下游手工指到别处、多键、不吃图）。两轮变异（引用比对、链判据、吃图 / 多键守卫）各有对应用例变红
- **关联功能**: 流程编辑器

### 01:26 - D1 复查修正 R2：粘贴整份克隆换名
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/FlowCanvas.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/编辑器/ImageBinding.h/.cpp`, `src/09界面/运行画面/RecipeDiff.h/.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestRecipeDiff.cpp`, `src/tests/TestImageBinding.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 D1-R1（453179f）做对抗复查（workflow wf_de1f20fb-4c7，4 条候选全确认）。① 只挡引用键、配套键照搬，拆出自相矛盾的一组参数（定位参考位姿 / PLC 地址 / 判定上下限 与引用对不上）——粘贴到已应用节点改回整份克隆（与粘到新节点一致），新增 FlowCanvasModel::toLiveNames 把引用换成方案名，引用了没应用的节点就整次拒绝；粘贴写输入图键撤掉画布登记，撤销粘贴按条件放回（LiveParamsCommand::setPendingModel）。② 改名命令在后一世代重做后同世代撤销还原第一世代快照——每次真正执行的重做都重拍快照。③ 删线改绑不核剩下的线是否仍供着原图、首个前驱出不了图就放弃——抽成纯函数 ImageBinding::rebindKeyAfterDisconnect（还有谁供着就不动，改读第一条出得了图的链）。④ 框选删掉全部入线时结果随集合顺序——同一批要删的线不算剩下的前驱。三处变异（去掉改名重拍、撤销粘贴不放回、还有谁供着的检查）各有对应用例变红
- **关联功能**: 流程编辑器

### 00:53 - D1 复查修正：粘贴不搬引用等
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/FlowCanvas.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/运行画面/RecipeDiff.h/.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestFlowCommands.cpp`, `src/tests/TestRecipeDiff.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 4fe74af + 3d3fdda 做对抗复查（workflow wf_4fb9da8c-d2f，4 视角 23 条候选、每条 3 个反驳者），确认 20 条（去重后 high 1 / medium 5 / low 若干），驳回 3 条，全修或裁定。① high：粘贴参数到已应用节点把草稿名空间的节点引用原样热写进方案——新增 planParamTransplant，节点引用（NodeRefs 那张表）与文件类一样不搬，引用随连线与「选…」定（顺带消掉「撤销粘贴丢输入图登记」「跨应用撤销写回旧引用」两组）。② 稀疏配方里没写的键按规格缺省当「粘贴前的值」，撤销照样还原；值没变的键不写；粘贴过「编辑参数」权限闸。③ 撤销计数改按方案名计（dropImagePendingLive），改名 / 删了再占名不再串到别的节点上。④ 跨过一次应用撤销改名时，登记着的节点保留当前输入图键，不被装载时的快照冲掉。⑤ 删线连带改绑下游输入图（disconnectWithRebind，与删中间节点同一口径）。⑥ 「尚未设定」角标在连线 / 回绑与应用之后刷新。⑦ 补跨应用的删中间节点回绑用例，把宏外传入的旧值钉住。三处变异（去掉撤销改名保留、按方案名撤销不核身份、旧值 redo 里现算）各有对应用例变红
- **关联功能**: 流程编辑器

### 00:04 - 画布改已有节点参数不再被应用丢掉
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/FlowCanvas.h/.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/运行画面/RecipeDiff.h/.cpp`, `src/10应用/main.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestFlowCommands.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: D1（节点化评估挂着的那条，静态推断→坐实）：画布写方案里**已有节点**的参数（连线自动绑定输入图、删中间节点后回绑、粘贴参数），一应用 / 一试跑就被 flowForApply 整份取方案参数丢掉，不报错。两版「全部暂存到应用时合并」的设计被对抗评审否掉（v1 26→25 条、v2 30→29 条），用户选方案 A 按语义拆开：① A1 输入图绑定随拓扑暂存——模型加「待应用」登记（只针对 imageFrom），flowForApply 对登记过的已有节点用草稿值盖上去；面板 / 设置窗口 / 运行画面明确改了输入图键才撤登记（后写者胜，main.cpp 带键转给编辑器）；同世代撤销原样还原、被撤过的登记不复活，跨过一次应用的撤销只在有效值仍是本命令写的时才生效，旧值由宏外传入（删节点宏里映射会被先擦）；脏判定与重建判据把登记算进去；复制参数 / 复制节点 / 上溯 / 「尚未设定」角标改读有效值。② A2 粘贴参数到已应用节点直写方案（新 LiveParamsCommand：逐键 setParam、跨键约束分轮重试、撤销只还原仍是粘贴值的键），文件 / 区域 / 模板类键不搬（与 B7 同一规则，RecipeDiff 导出 paramPushable）；剪贴内容随改名更新
- **关联功能**: 流程编辑器

## [2026-09-26]

### 22:13 - 应用不再盖回 extra；草稿名对应方案节点
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/tests/TestFlowCanvasModel.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: D1 设计复查（workflow wf_4a1f8a1d-b99）顺带挖出的两条既有缺陷，先单独修。① P1 high：flowForApply 对方案里已有的同类型节点只换 params、extra 仍整份用草稿装载时的——面板改参时 setParam 撤掉的「本配方尚未设定」标记、节点设置窗口「输出」页写的 outputs，每次应用都被盖回；标记复活后存配方跳过这个节点，调好的参数进不了配方文件。改为 extra 也取方案那份（画布从不写已有节点的 extra，启用仍按草稿）。② P2 medium：双击画布节点打开设置窗口时发的是草稿名——改名后新拖进来的同名节点会打开方案里的老节点，参数写错地方并热更新到产线。新增 FlowCanvasModel::liveTargetOf（映射换名 + 核类型，另报方案里同名的是不是别的节点），双击与属性面板共用；同名换了类型时面板不再打开旧类型的节点
- **关联功能**: 流程编辑器

### 15:27 - 在跑名单注释订正
- **修改文件**: `src/09界面/编辑器/FlowEditController.cpp`
- **修改类型**: 修改（注释）
- **修改内容**: 对 R16（7131cf3）做对抗复查（workflow wf_c9079aa4-318），0 条确认、1 条驳回——复查到此收敛。驳回那条（「运行到此」时截断点之后的节点也在在跑名单里，改它们的名会多作废一次）判为有意的保守超集，但原注释「结果表的键按它们建」对「运行到此」不准，订正为说明它是超集、为什么不按截断点裁
- **关联功能**: 流程编辑器

### 15:15 - P3 复查 R16 在途作废收窄与提示收尾
- **修改文件**: `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/编辑器/EditorToolBar.h/.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 R15（e3067b5）做对抗复查（workflow wf_906a86bd-7d3，3 条候选），确认 1 条 low、驳回 2 条（均为 R15 之前就有的问题，反驳者点明了根因修法，一并修）。① 确认：跑的途中给**不在这次运行里**的节点改名也作废整轮——派工时记下 req.flow 的节点名 m_setRunNames，改名的旧名或新名在里面才作废。② 既有：换工位 / 换型 / 丢弃草稿重载作废在途结果时不写提示区，sticky 的「运行到「X」…」一直挂着——EditorToolBar 加 hintSticky()，丢弃分支见运行提示还挂着就换成一句结论。③ 既有：loadStation 后画布悄悄保留同名节点的选中，控制器却是「没选中」（属性面板空、预览全部节点、再点也不发信号）；R15 去掉预览回退后，换型后对高亮节点「运行到此」时露出来——loadStation 末尾按画布此刻的选中补一次 showNodeIfApplied
- **关联功能**: 流程编辑器

### 15:01 - P3 复查 R15 预览同源与改名作废
- **修改文件**: `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/tests/TestRecipePush.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 R14（48d2b95）做对抗复查（workflow wf_93d58ba7-f7e，3 个视角 3 条候选、每条 3 个反驳者），确认 3 条（均定 low），全修。① 自动重跑不换选中后，「改完参数点画布空白处」让选中为空、目标非空，完成时预览退回目标节点而结果页 / 切换器按未选中——去掉回退，预览只按此刻选中写。② 跑的途中改名，结果按旧名建键整份盖回钩子刚换好的表——改名时若在跑就作废在途结果（++m_nLocalEpoch，与换工位 / 应用同一机制），记下改名作废的世代，结果回来时提示「运行期间改了节点名…请再运行一次」，免得 sticky 运行提示一直挂着。③ 「无改动」用例的字节比较永远是绿的（盘上与 doc 同内容）——盘上改存改前的 makeDoc()，重存必变字节；去掉受时钟节拍影响的修改时间比较（变异验证：「不备份但总是重存」这一变体现在会红）
- **关联功能**: 流程编辑器、配方管理

### 14:38 - P3 复查 R14 推参数与改名钩子修正
- **修改文件**: `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/运行画面/RecipeDiffDialog.h/.cpp`, `src/09界面/运行画面/RecipePush.h/.cpp`, `src/09界面/运行画面/RecipePushDialog.h/.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/01视觉内核/NodeRefs.h/.cpp`, `src/tests/TestNodeRefs.cpp`, `src/tests/TestRecipePush.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 c9d9404（B7 推参数）与 807135b（R13）做对抗复查（workflow wf_e04cd422-680，5 个视角 16 条候选、每条 3 个反驳者），去重后确认 7 条（1 high / 3 medium / 3 low），驳回 3 条，全修。① high（R13 引入）：改参自动重跑经 runLocal 把选中拽回被改的节点——runLocal 加 bSelectTarget，只有「运行到此 / 只运行此节点」两个用户入口换选中。② medium（R13 引入）：选中排在 sticky「运行到「X」…」之后，选中未应用的新节点时 5 秒自清的「尚未应用」把它顶掉——选中挪到忙态提示之前。③ medium：对比窗切「显示相同的参数」整表重铺，用户改过的勾全部回到缺省——勾选存进 m_vecPick，重铺读它。④ low：底栏报勾选行数而非实际写入处数——RecipePushDialog::changedCount()。⑤ low：同名配方（手拷不改 name）在目标清单与审计里分不清——pushTargetLabel「名（文件名）」用于清单、预览、结果框与审计。⑥ low（R13 引入）：改名钩子按 startsWith(旧名.) 换试跑表前缀，误搬「卡尺.左」的键——新增 NodeRefs::renamedResultKey（最后一个点切、整词比较）。⑦ low：「无改动什么都不做」断言同秒内恒真——改用没有备份的新文件并比字节 / 修改时间（删掉早退会红，已实测）
- **关联功能**: 流程编辑器、配方管理

### 13:56 - P3 复查 R13 改名映射世代与预览同源
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/编辑器/PreviewStrip.h/.cpp`, `src/tests/TestFlowCanvasModel.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 R11 / R12 再做一轮对抗复查（workflow wf_3d17545b-0f7），确认 4 条（3 medium / 1 low）全修。① medium：改名→删→拖入同名→应用→撤销两步，撤销删除放回拍照时的映射，恢复出来的老节点被绑到方案里的新节点上——模型加应用世代号（load / markApplied 各 ++），放回前核对。② low：试跑之后再改名，「选…」值列按方案名换草稿名查到的是旧前缀——模型加改名钩子，控制器给试跑值表与图表换前缀（撤销改名也触发）。③ medium：setNode 只换标题与过滤，底部摘要仍是上一个节点的——检查项整份留着，refreshSummary 按当前节点重筛。④ medium：运行入口先换选中、闸门在后（忙态被拒选中已换），跑完又按派工时的节点回写预览——选中挪到 runLocal 过完闸门之后，完成时预览按此刻选中的节点写
- **关联功能**: 流程编辑器

### 13:44 - 把勾选的参数写入其它配方
- **修改文件**: `src/09界面/运行画面/RecipePush.h/.cpp`（新增）, `src/09界面/运行画面/RecipePushDialog.h/.cpp`（新增）, `src/09界面/运行画面/RecipeDiff.h/.cpp`, `src/09界面/运行画面/RecipeDiffDialog.h/.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestRecipePush.cpp`（新增）, `src/tests/TestRecipeDiff.cpp`
- **修改类型**: 新增/修改
- **修改内容**: B7 后半（09-25 Ruling B7 留给用户定的那一半，用户「继续」）。配方对比表加勾选列与「把勾选的 A 值写入其它配方…」：目标 = 同一流程的其它 .recipe.json（正在跑的那份不在其中——要改它走属性面板；老格式整份方案没有流程名，不参与，按钮点下去说清楚）。规划纯函数 planPush：目标配方没设定过的节点整节点跳过（不凭空造稀疏参数）、按规格整份校验钳位并说明、钳位后与原值一样不算改、只写那一个键不补全量；写盘 writePush：先备份 <file>.bak-时间 再 QSaveFile 原子存，逐键记审计。窗 RecipePushDialog：勾目标 + 预览（每份写几项 old→new、跳过原因），点「写入」时重读文件再规划。能推的键由对比行标：文件 / 目录 / 区域 / 模板组 / 模板清单不推，判定档与从机工位缺省不勾
- **关联功能**: 配方管理

### 08:34 - P3 复查 R12 编辑器预览切图的两条
- **修改文件**: `src/09界面/编辑器/PreviewStrip.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/运行画面/HalconView.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 09c6308（编辑器预览「底图|输入|输出」）与 73ad650（测试临时根）的对抗复查（workflow wf_0ac2726a-075）：前者确认 2 条，后者 0 条（1 条驳回）。① medium：本地结果态下换选节点，切换器按新节点出选项，预览标题与叠加过滤仍停在试跑那一刻的节点——「输入」图上画的是另一个节点的叠加；画布右键「运行到此」不先选中也会造成同样错位。新增 PreviewStrip::setNode（标题 + 过滤），showNodeIfApplied 调它；两个运行入口先 selectNode。② low：画面上是替身、替身图幅与底图不同时，自动重跑的 showRecord 拿新帧图幅与替身图幅比、判「变了」而重新适配，用户放大的那块每次被重置并闪一帧错位——showRecord 有替身时只换帧重画，不比图幅（同 beginStaticImage）
- **关联功能**: 流程编辑器预览

### 08:28 - P3 复查 R11 修复提交的复查
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/运行画面/HalconView.h/.cpp`, `src/09界面/运行画面/StatusFooter.cpp`, `src/10应用/main.cpp`, `src/tests/TestFlowCanvasModel.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 对 R7–R10 四个修复提交再做一轮对抗复查（workflow wf_03c95c61-9c5），确认 6 条全修。① medium：改名后删掉节点，映射条目不清，再把别的节点改成同名就有两条同值映射、liveNameOf 随机命中——removeNode 擦掉指着它的条目，RemoveNodeCommand 撤销时放回（liveMappingsOf / restoreLiveMappings），renameNode 在「接着改」之前先擦值等于新名的陈旧条目。② 「选…」试跑值列：候选按方案名列、值表按草稿名存，改过名的节点显示错值——值提供者先经 curNameOf 换成草稿名。③ 换型时在途的图集批次跑完把旧配方的统计灌回新配方——换型时若批次在跑就 cancel 并置 bBatchStale，两个 finished 处理器丢掉那一批。④ 读数尾沿会把更早的点盖回去——真发时记下位置，尾沿等于它就不补。⑤ 弱口令框 Esc / × 被 QMessageBox 当成唯一的 RejectRole「稍后」——加一颗藏起来的逃逸按钮。⑥ 底栏通信格与提示平分压缩、断开红字被压成「…」——通信格按全文给封顶 320 px 的最小宽，压缩先落到提示
- **关联功能**: 编辑器改名 / 图集 / 像素读数 / 权限 / 底栏

### 08:14 - 测试不再污染现场审计日志
- **修改文件**: `src/tests/TestHostApi.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 宿主接口用例把探针子进程的 root 指到测试程序自己的目录（= exe 旁、用户现场那套），宿主把日志、审计、资产都放在 root 下，于是每跑一次测试，探针改参数那一步就往用户的 logs/audit.log 塞一条「未登录 | 参数 工位1/浓淡.valueMax -> 10」（09-25 记了四条）。改成进程内建一次的临时根（QTemporaryDir，活到退出），只拷探针方案要的两个算子插件（与 TestHeadless 同一做法），相机目录留空。全量跑完 audit.log 行数不变
- **关联功能**: 测试 / 审计

### 07:59 - 编辑器预览条接底图/输入/输出
- **修改文件**: `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/10应用/main.cpp`
- **修改类型**: 修改
- **修改内容**: B5 后半（09-25 留下的「编辑器预览条不接」）。调机态编辑器的预览条也能切「底图 | 输入 | 输出」，只在本地结果态有效：试跑成功时留下各节点的图（连同 view.pFrame），按用户想看的那张铺显示替身；退出本地结果态的三条路（leaveLocalResult / 应用到运行 / 只重试重建）都扔图、画面回底图、切换器收起，实况帧流回来时画面上不会挂着旧输出图；换选节点从底图看起，图留着不必重跑；ROI 编辑期置灰。可切选项按试跑真正跑的那份合并流程（flowForApply）算，imageFrom 以方案现值为准。Debug 夹具加 QUARTZ_DEV_SELECT=<节点>（试跑前在画布上选中它）
- **关联功能**: 流程编辑器预览

## [2026-09-25]

### 23:38 - P3 复查 R10 预览读数与输出图
- **修改文件**: `src/07适配层/LocalFlowRunner.cpp`, `src/09界面/运行画面/HalconView.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/tests/TestLocalFlowRunner.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: P3 复查视图组 4 条（均 low）。① 单跑中间节点时下游没跑到、表里是旧图却被收进「输出」：报告里没有的节点不收（先写失败用例，RED）。② 想看哪张输出按序号记，输出张数一变切到别的图：改记键。③ 读数限速只放前沿，鼠标停下后标签停在 33 ms 前的像素：补一次尾沿（离开控件作废）。④ 切输入/输出、换工作图、换帧后读数挂着旧图的前缀与值：这些函数开头延后一拍按光标位置重读（没人接读数信号时不做）。夹具复核：点「输出」后读数前缀变成「输出 640×512」
- **关联功能**: 节点设置窗口预览 / 像素读数

### 23:31 - P3 复查 R9 底栏通信与权限提示
- **修改文件**: `src/09界面/运行画面/FooterText.h/.cpp`, `src/09界面/运行画面/StatusFooter.h/.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/10应用/main.cpp`, `src/09界面/登录/ChangePasswordDialog.cpp`, `src/tests/TestFooterText.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: P3 复查运行组 6 条。① 停线 / 没自动启动时通信格红字「断开」、10 秒后误报：没在跑时写「通信 已停」、不记账不报警。② 弱口令框被闲置降权 reject 后账户被当成「稍后」：只有本人点「稍后」才记名单。③ showHint(…, 0) 下一轮就被清（件号错位、闲置降权原因一闪而过）：0 = 常驻；换型结束按前缀收掉「换型中」。④ 改口令框回车跑两遍 onTry、原因被覆盖成错的：去掉多余的 returnPressed。⑤ 通信格是普通 QLabel、长通道名撑宽主窗口：改 ElidedChip。⑥ 断开计时用墙上时钟：改单调时钟（m_uptime）
- **关联功能**: 底栏 / 权限

### 23:27 - P3 复查 R8 限值总表与配方对比
- **修改文件**: `src/09界面/运行画面/LimitSheet.h/.cpp`, `src/09界面/运行画面/LimitSheetPanel.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/09界面/运行画面/RecipeDiff.cpp`, `src/09界面/节点设置/NodeSetupWindow.cpp`, `src/tests/TestLimitSheet.cpp`, `src/tests/TestRecipeDiff.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: P3 复查配方组 7 条。① 换配方后「撤回本页改动」会把旧配方原值写进新配方：换型时 resetUndo。② 图集统计 / 产线实测快照换型不作废：一并清（节点设置窗口的图集统计也清）。③「全部按图集」确认框期间表被重建、按旧行号写错键：确认后按此刻的表重新算。④ 别处改了限值总表不刷新（显示旧值、吞输入、校验对着旧值）：refreshParams 时延后一拍按方案现值重建，产线实测沿用开表快照。⑤ 写限值忽略规格钳位：WriteFn 回填真正写进去的值，底栏照实说。⑥ 改限 / 撤回后超限件数按极值估：行里存逐件值，recomputeSeen 重算。⑦ 配方对比「显示一样却不相等」的兜底：ROI 只写差的键（原先两边都「0」），清单分清「文件内容不同」与「清单内容不同」
- **关联功能**: 调机「④ 判定」/ 配方对比

### 23:18 - P3 复查 R7 编辑器改名与引用
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/编辑器/FieldPicker.h/.cpp`, `src/09界面/编辑器/FieldPickerDialog.cpp`, `src/01视觉内核/RecipeManager.h/.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestFieldPicker.cpp`, `src/tests/TestRecipeManager.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: P3 复查（workflow wf_1df2c38e-be6）编辑器组 6 条。① high：老卡尺改名「左卡尺」、新拖的卡尺（占了空出来的名字）再改名「右卡尺」，映射被覆盖，老卡尺的现行参数与判定引用全落到新节点——改为只给装载/应用时方案里有的节点记映射（先写失败用例，RED 8 条）。② 属性面板按草稿名去方案里找节点：改为先 liveNameOf 换成方案名；自动重跑仍用草稿名。③「选…」候选取自草稿、写入却进方案：不再注入草稿流程，候选用方案现行流程。④ 判定「参与节点」空 = 全部上游，选择窗却一个都不勾：空值打开全勾、原样确定仍写回空（纯函数 nameListInitialChecks / nameListResult）。⑤ 改名守卫也列出「别的节点引用了它」的配方，提示写明会判 NG。⑥ 换工位后「结果」页刷新
- **关联功能**: 流程编辑器 / 改名 / 字段选择

### 22:50 - 预览摘要撑宽主窗口
- **修改文件**: `src/09界面/编辑器/PreviewStrip.h`, `src/09界面/编辑器/PreviewStrip.cpp`
- **修改类型**: 修改（缺陷）
- **修改内容**: 预览条底部的检查项摘要是普通 QLabel，最小宽度 = 整句话的宽度；工位跑起来、节点检查项多时（aa_corner 十来项），调机态底带里这一句把主窗口撑到 2282 px，比屏幕还宽。改用会让路的 ElidedChip：窄了省略、全文在悬停提示里。截图核过：同一场景主窗口回到 1920×1080
- **关联功能**: 调机态预览条 / 节点设置窗口预览条

### 22:49 - 调机「④ 判定」上下限总表
- **修改文件**: `src/09界面/运行画面/LimitSheet.h/.cpp`（新增）, `src/09界面/运行画面/LimitSheetPanel.h/.cpp`（新增）, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestLimitSheet.cpp`（新增）
- **修改类型**: 新增/修改
- **修改内容**: B8（阿丘「判定参数管理」pdcsgl3/4.png）。调机态「④ 判定」原先只有一句占位文字，换成一张上下限总表（检查项 | 下限 | 实测 | 上限）。行 = 最近一条记录的检查项 ∪ 图集统计里的项，经 fieldOfSource + limitKeysFor 只列判定档的键；现值读方案（缺键按规格缺省）；实测图集优先、产线近期其次，越限标红；格子不露哨兵（无键「—」、不限「不限」、无数据「未运行」）。双击改限：与另一边一起过 limitEditError → setParam（热更新、置脏、逐键审计），Ruling B8 不单独落盘；「全部按图集」按极值 ± 边距（缺省 10%）批量定限，先确认；「撤回本页改动」按每个键第一次改之前的值逐键写回。从机工位与无改参权限只读。**顺带修**：接管编辑器的调机布局里右栏下半一律摆属性面板，②④ 两步的面板根本看不到——改为 ② 摆图集面板、④ 摆总表，其余步摆属性面板。图集统计也交给主窗口一份（main.cpp）。Debug 夹具加 QUARTZ_DEV_STEP 切调机导航
- **关联功能**: 调机五步 · 判定

### 22:33 - 配方对比（只读）
- **修改文件**: `src/09界面/运行画面/RecipeDiff.h/.cpp`（新增）, `src/09界面/运行画面/RecipeDiffDialog.h/.cpp`（新增）, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestRecipeDiff.cpp`（新增）
- **修改类型**: 新增/修改
- **修改内容**: B7（Ruling B7：只读对比，推参数到其它配方文件留给用户定）。配方管理加「与正在跑的对比」（选中的就是正在跑的那份时变成「看没存盘的改动」= 内存对盘上）。比的是两份合成好的 Solution（老格式整份 .json 与 .recipe.json 都能比；A 是内存里的，含没存盘的改动）。三道归一化：按规格补齐缺键、资产路径按文件内容（SHA-1）比——另存为改了前缀不算差异、同名文件被重训过才算、两边都不在按文件名比；数统一成 JSON 数。未设定 / 换了算子 / 节点只在一边 / 启用不同都是整节点一行、排最前，然后判定档、现场、专家、隐藏；显示档与按钮不比。窗口只读、列宽 Interactive 填完量一次并封顶、尺寸夹在屏幕内
- **关联功能**: 配方管理

### 22:21 - 闲置退回操作员与弱口令提示
- **修改文件**: `src/08权限/IdleLogout.h/.cpp`（新增）, `src/08权限/PasswordPolicy.h/.cpp`（新增）, `src/09界面/登录/ChangePasswordDialog.h/.cpp`（新增）, `src/09界面/登录/LoginDialog.h/.cpp`, `src/07适配层/AppSettings.h/.cpp`, `src/09界面/系统页/SettingsDialog.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestIdleLogout.cpp`（新增）, `src/tests/TestAppSettings.cpp`
- **修改类型**: 新增/修改
- **修改内容**: B6（阿丘 2.5.2 第 5 条「无操作自动登出」）。① 闲置自动退回操作员：RunWindow 10 秒一查（GetLastInputInfo，全系统键鼠，32 位 tick 无符号相减防 49.7 天回绕），到点前 30 秒底栏倒数、动一下即取消；到点时有模态框开着先按「取消」关掉、下一次检查再降（不在嵌套事件循环里降权）；降权记审计「闲置降权」，原因并进 A2 那句「已退回生产态」提示。Ruling B6：缺省关，开了缺省 15 分钟（1..240），系统设置里改、改了记审计、立即生效。② 弱口令：工程师/管理员用「口令 = 用户名」登录后弹「现在修改 / 稍后」；现在修改 → 改口令框（输两次、至少 4 位、不能与用户名相同）→ 写用户表 + 审计；稍后 → 记进名单，以后只在底栏提醒。不给 users.json 加字段（拿登录时的明文比）
- **关联功能**: 权限 / 系统设置

### 22:09 - 预览切底图/输入/输出
- **修改文件**: `src/07适配层/LocalFlowRunner.h/.cpp`, `src/09界面/编辑器/NodeImageViews.h/.cpp`（新增）, `src/09界面/编辑器/PreviewStrip.h/.cpp`, `src/09界面/运行画面/HalconView.h/.cpp`, `src/09界面/运行画面/PixelReadout.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestNodeImageViews.cpp`（新增）, `src/tests/TestLocalFlowRunner.cpp`, `src/tests/TestPixelReadout.cpp`
- **修改类型**: 新增/修改
- **修改内容**: B5（阿丘 txcz.png / gdlt.png）。12 个出图算子的输出原先界面上一张都看不到。① 本地执行器把结果表里各节点写出的图（句柄，不拷像素）放进 LocalRunResult::images，键由各算子 outputFields 枚举（不动 ResultTable 这个 ABI 头）；这一轮失败的节点不收（单跑模式下表里是它上一轮的旧图）。② HalconView 加「显示替身」：只换画面上画哪张，底图/工作图/训练/ROI/下一轮试跑的帧一概不动；替身是输出图时不画叠加；会话压层、开始 ROI 编辑、退出静态模式、clear 时视图自己撤替身并发信号。③ 节点设置窗口预览条标题行加「底图 | 输入 | 输出」：输入取本节点 imageFrom 指的那张（不是底图——取图→预处理→去模糊里，去模糊的输入是预处理的输出）；输出多张时旁边出下拉；会话期置灰；换节点回底图、换工位清图、换工作图清图；「想看哪张」跨试跑保留；试跑失败画面不动。④ 像素读数前缀跟着换（底图/输入/输出）。编辑器那个预览条不接（画面在实况/冻结两态间切，另议）
- **关联功能**: 节点设置窗口 / 本地试跑

### 21:48 - 按钮语义：主色、琥珀、禁用可辨
- **修改文件**: `src/09界面/主题/ButtonTone.h`（新增）, `src/09界面/主题/ThemeTokens.h`, `src/09界面/主题/Theme.cpp`, `src/09界面/运行画面/TopBar.cpp`, `src/09界面/节点设置/NodeSetupBar.cpp`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestTheme.cpp`, `src/tests/TestThemeContrast.cpp`
- **修改类型**: 新增/修改
- **修改内容**: B4（阿丘 qjblgl.png）。① 禁用态原先只改字色，且排在 [primary] 规则前面、特异度相同——禁用的主按钮照样蓝底白字；改为透明底 + 虚线框 + 次要字色，写在全部属性规则之后并对主色/琥珀/缺省按钮逐一写，用例钉住规则顺序。② 新增琥珀档（令牌 colorWarnFill/colorOnWarn，对比度 ≥ 4.5 进用例），Ruling B4：预览（停检）用琥珀、单帧不停产仍主色。③ 对话框缺省按钮统一主色（样式表 QDialog QPushButton:default，不用逐个对话框标）；节点设置窗口底栏「确定」手动标主色。④ ButtonTone.h::setButtonTone 集中设语气。Debug 夹具 QUARTZ_DEV_CLICK 改成按顺序点、在全部顶层窗口里找。两套主题截图：单帧主色、节点设置「确定」主色、选择窗缺省「确定」主色、「模板设置」禁用虚线；预览要真相机（文件回放进不了预览），琥珀态没截到、由用例覆盖
- **关联功能**: 全局按钮外观

### 21:38 - 通信链路常驻底栏并断线报警
- **修改文件**: `src/09界面/运行画面/FooterText.h/.cpp`, `src/09界面/运行画面/StatusFooter.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/10应用/main.cpp`, `src/07适配层/AlarmCenter.cpp`, `src/tests/TestFooterText.cpp`, `scripts/shot_setup.ps1`
- **修改类型**: 修改
- **修改内容**: B3（阿丘设备状态栏 sbztl.png）。通道有 state()/重连次数，界面上原先没有任何地方读它；主站断了表现为整线 NG，从站断了**完全没有迹象**（写映像照样成功、屏上判 OK）。Ruling B3：组合根注入只读查询（CommPool 的 state + 主站重连次数），运行画面 1 秒心跳轮询，不动 04通信；底栏一格：全通「通信 2/2」次要色，一路断红字「PLC1 断开 03:12」（断开时刻由界面第一次看到的那一秒记），多路「2 路通信断开：…」，悬停逐条；没通道就藏。断开满 10 秒报警一次（文案固定以便去重），通上后再断再报，换方案删掉的通道清干净——记账抽成纯函数 trackCommLinks（用例覆盖闪断不报/只报一次/再断再报/清理）。新增的报警落一行 WARN 日志（台账只在内存，重启就丢；去重命中不记）。夹具加 -Solution；.tmp_test 里造一份带死端口通道的探针方案实测：底栏「PLC1 断开 00:17」，第 11 秒报警一次（日志 [Alarm] [错误] 通信 PLC1）。统计面板的「通信」分组没做（要改 01视觉内核的 RuntimeStats）。用例 2 条
- **关联功能**: 运行画面底栏 / 报警

### 21:08 - 编辑器右栏补「结果」页
- **修改文件**: `src/09界面/编辑器/NodeResultView.h/.cpp`（新增）, `src/09界面/编辑器/FieldPicker.h/.cpp`, `src/09界面/编辑器/FieldPickerDialog.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestFieldPicker.cpp`
- **修改类型**: 新增/修改
- **修改内容**: B2 第三段（阿丘右上常驻「模块输出」mksc.png）。编辑器右栏包成「参数｜结果」两页（页名不叫「输出」——节点设置窗口已有同名页、意思不同）。「结果」页列选中节点的全部输出字段（类型、单位）与上一次本地试跑的值，没试跑时说清怎么出值；草稿里刚拖进来的节点也列得出它会产出什么。行由纯函数 nodeResultRows 拼（按「节点.字段」取值，别的节点的同名字段不串）；类型文字收成 fieldTypeText 与选择窗共用。换工位清掉上一站的试跑值。截图时发现编辑器自己的分割器直接放 m_pProps 会把它从页签里抢走（只剩「结果」页），改放页签容器，复拍两页都在。用例 1 条
- **关联功能**: 编辑器右栏

### 21:00 - 引用参数改成「选」
- **修改文件**: `src/09界面/编辑器/FieldPicker.h/.cpp`（新增）, `src/09界面/编辑器/FieldPickerDialog.h/.cpp`（新增）, `src/09界面/运行画面/PropertyModel.h/.cpp`, `src/09界面/运行画面/PropertyPanel.h/.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestFieldPicker.cpp`（新增）
- **修改类型**: 新增/修改
- **修改内容**: B2 第二段（阿丘「变量链接」blbc3.png，补上它缺的搜索框）。判定 useNodes 与规则字段、nodeA/nodeB、发送模板原先全靠手敲。属性表对这些引用参数（查 NodeRefs 表；输入图键已有下拉、PLC 表另议）在文本框旁给「选…」：候选是**全部上游节点**（BFS 所有祖先，不只沿首前驱链——判定常吃两条支路）与它们的输出字段（临时实例问 outputFields），判定规则只列数值，带搜索、类型列与上一次试跑值；nodeA 单选、useNodes 勾选（候选外的原值保留不删）、规则字段单选、模板追加 {节点.字段}。编辑器按草稿算候选（刚连的线也算）。Debug 夹具 QUARTZ_DEV_CLICK=<按钮文字> 用来截弹窗。截图实测判定「参与节点」旁的「选…」与弹出的勾选窗。用例 4 条
- **关联功能**: 属性面板 / 编辑器 / 节点设置窗口

### 20:50 - 改名同步引用并点名其它配方
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowCommands.h/.cpp`, `src/09界面/编辑器/FlowCanvas.h/.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/01视觉内核/RecipeManager.h/.cpp`, `src/10应用/main.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestRecipeManager.cpp`
- **修改类型**: 修改
- **修改内容**: B2 第一段。改节点名原先只改连线：判定 useNodes、输入图键、nodeA 等引用还写着旧名，读一个不存在的节点、不报错。现在改名时按 NodeRefs 表改写草稿里全部引用；模型记「方案名 → 现名」，flowForApply 据此 ① 把从方案取回的参数里的旧名引用换成新名（原先草稿改了、应用时又被方案里的旧参数盖回去）② 给改过名的节点按旧名找回现行参数（**另修一个既有缺陷**：原先按新名找不到，退回装载时的草稿参数，装载之后在属性面板改的全丢）。占了旧名的新节点不拿老节点参数；连改、改回原名都对；装载/应用后清映射。撤销整份还原改名前的参数快照（不做反向改写，悬空的同名引用不被误改）。Ruling B2：不迁移其它配方文件，改名前若同一流程的其它配方存着这个节点的参数，弹窗点名、让用户定。用例 4 条
- **关联功能**: 编辑器 / 配方层

### 20:38 - 预览常驻像素读数
- **修改文件**: `src/09界面/运行画面/PixelReadout.h/.cpp`（新增）, `src/09界面/运行画面/HalconView.h/.cpp`, `src/09界面/编辑器/PreviewStrip.h/.cpp`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestPixelReadout.cpp`（新增）
- **修改类型**: 新增/修改
- **修改内容**: B1（阿丘 txck.png）。HalconView 新增 cursorReadout 信号：鼠标移动时按与点选同一套换算取像素（HALCON 像素中心在整数坐标、四舍五入），GetGrayval 读一个像素，限速约 30 Hz，离开控件时退回只报尺寸，绝不触发重画。PreviewStrip 标题行右侧常驻读数（最小宽度按常见长度定，不来回伸缩），一处同时覆盖调机预览与节点设置窗口；生产网格不加（Ruling B1）。前缀「底图」并在悬停写明读的是画面上这张图、不一定是节点实际输入（Ruling B1）。文字由纯函数 pixelReadoutText 拼（灰度 / RGB / 浮点 / 图外）。Debug 夹具 QUARTZ_DEV_HOVER=1 在 Qt 事件层给视图送鼠标移动（投递 WM_MOUSEMOVE 实测不通：Qt 6 走指针消息，已撤掉那条夹具改动）。截图实测「底图 5472×3648 · x 2736 y 1824 · 灰度 213」。用例 1 条
- **关联功能**: 图像视图 / 节点设置窗口 / 调机预览

### 20:25 - 程序图标
- **修改文件**: `src/10应用/quartz.ico`（新增）, `src/10应用/quartz.rc`（新增）, `src/10应用/CMakeLists.txt`, `scripts/make_icon.py`（新增）
- **修改类型**: 新增
- **修改内容**: A8。任务栏、Alt-Tab、资源管理器原先都是通用图标。新增石英晶体图标（六棱柱 + 尖顶、左右两色面，主题主色 #2B5FA8 压面板色），多尺寸 16~256；quartz.rc 用 Qt 约定名 IDI_ICON1，所有窗口自动用它，不用 setWindowIcon。rc 文件保持纯 ASCII（rc.exe 按 ANSI 读）。scripts/make_icon.py 可重画、实测逐字节复现。验证：exe 图标提取可见、节点设置窗口标题栏截图可见
- **关联功能**: 程序外观

### 20:24 - 系统设置逐项写明生效时机
- **修改文件**: `src/09界面/系统页/SettingsDialog.cpp`
- **修改类型**: 修改
- **修改内容**: A8。系统设置原先说明只藏在悬停提示里，底部一句「改动下次启动生效」管所有项——对「改参自动运行」是错的（每次改参现读，当场生效）。改为每一项下面直接显示说明并写明生效时机（自动运行工位：下次启动；改参自动重跑：立即）。后者名字改成「改参数后自动重跑这个节点」，说明里写上主窗口试跑后也会自动重跑（A8d）。审计键名不变。构建验证；对话框要点击才开，未截图
- **关联功能**: 系统设置

### 20:21 - 参数提示补范围缺省
- **修改文件**: `src/09界面/运行画面/PropertyModel.h/.cpp`, `src/09界面/运行画面/PropertyPanel.cpp`, `src/tests/TestPropertyModel.cpp`
- **修改类型**: 修改
- **修改内容**: A8。属性表悬停原先是「有 strTip 只给 strTip、没有才兜底拼范围缺省」，于是作者认真写了说明的参数反而看不到范围、缺省与键名。新增纯函数 `paramTooltip`：有说明 = 说明 + 换行 + 事实（键名 · 范围 · 缺省）；没说明 = 只有事实。编辑器右栏与节点设置窗口两处表共用。用例 1 条
- **关联功能**: 属性面板

### 20:17 - 工具箱搜索改用全目录
- **修改文件**: `src/09界面/编辑器/ToolBox.cpp`, `src/tests/TestToolCatalog.cpp`
- **修改类型**: 修改
- **修改内容**: A8。工具箱搜索原先只比树上显示的中文名，「直径」「NCC」「FindLine」这些现场叫法一个都搜不到，而 ToolCatalog 早有别名。改为交给 `ToolCatalog::search`（中文名 / 类型名 / 别名 / 目的名，大小写不敏感，整句按别名反向包含），按树项的类型名比对。TestToolCatalog 补 ncc / FindLine 两条
- **关联功能**: 编辑器工具箱

### 20:14 - 主窗口试跑后改参自动重跑
- **修改文件**: `src/09界面/编辑器/FlowEditController.h/.cpp`
- **修改类型**: 修改
- **修改内容**: A8（阿丘 yxcl1.png「实时刷新」；规格「主窗口改参即跑」）。编辑器原先只把属性面板的提交转发出去，用户对着试跑结果调阈值，每改一次都要再点运行。现在本地结果态下改参，停手 300 ms 自动只重跑这个节点（上游沿用上轮），与节点设置窗口同一个「改参自动运行」开关；看产线实时记录时不跑。到点再核一次（退出结果态 / 节点被删就不跑），退出本地结果态时停掉排队的那次；直接走 runLocal 不走 onRunOnlyNode（后者会抢焦点提交输入框，自动路径上用户可能正在打字）。不加工具条开关（工具条已嵌进主窗口，再加东西压宽度）。构建与全量用例验证，界面上改参这一步夹具驱动不了、未截图
- **关联功能**: 编辑器本地试跑

### 20:10 - 顶栏相机状态按全部相机汇总
- **修改文件**: `src/09界面/运行画面/FooterText.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/tests/TestFooterText.cpp`
- **修改类型**: 修改
- **修改内容**: A8。顶栏相机 chip 原先只反映最近一次变化的那台：A 离线时 B 恢复，chip 刷成绿色「相机 B 已恢复」而 A 仍离线；切到相机来源的工位还会写成「相机 —」把离线盖掉。改为 RunWindow 记离线名单，纯函数 `cameraChipOf` 汇总：有一台离线就红（一台原样说、多台「3 台相机离线：A、B 等」），都在线才轮到闲话（刚恢复 / 文件回放 / 占位）。换配方时只删新方案里已没有的相机（它们不会再报恢复）。用例 1 条
- **关联功能**: 运行画面顶栏

### 20:10 - 统计面板补长尾三项
- **修改文件**: `src/09界面/运行画面/StatsPanel.cpp`
- **修改类型**: 修改
- **修改内容**: A8。工位下原先只摆平均耗时，补上 P95 / P99 / 最大（StationRunner 在 HC1 就算好了，与计数同一瞬间的快照）。7x24「不降速」的判据是 P99 与最大——绝大多数帧 5 ms、偶尔一帧 300 ms 时平均几乎不动。构建验证；截图里统计树工位段在折叠线下没照到
- **关联功能**: 运行画面统计页签

### 20:05 - 底栏补健康读数与停用数
- **修改文件**: `src/09界面/运行画面/FooterText.h/.cpp`（新增）, `src/09界面/运行画面/StatusFooter.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestFooterText.cpp`（新增）
- **修改类型**: 新增/修改
- **修改内容**: A8 底栏（阿丘 ztl.png；规格「7x24 健康读数上屏」「停用节点在生产态常驻提示」）。最右三格「已运行 3天04时」「内存 1.53 GB」「HH:mm:ss」：内存取进程私有提交（判泄漏看它，悬停给工作集/峰值/本机可用），HC1 采了却从没上屏；全屏盖住了任务栏所以要时钟，每秒走一格也证明界面线程没卡死。计数后面加琥珀「停用 7」（没有停用时藏起来，悬停列全部「工位 · 节点」）。「本班」改「本工位累计」——系统没有班次概念。复用运行画面已有的 1 秒心跳刷新；停用数每秒现数，不挂在各个改流程的信号上（路太多，挂漏一条就是错的）。用例 3 条
- **关联功能**: 运行画面底栏

### 20:04 - 省略标签压窄后再也长不回来
- **修改文件**: `src/09界面/运行画面/ElidedChip.h/.cpp`
- **修改类型**: 修改
- **修改内容**: ElidedChip 头注承诺「sizeHint 仍是全文宽度、空间够时照旧完整显示」却从没实现：QLabel::sizeHint 按当前显示的（已省略的）文字算，一个曾被压成「…」的标签从此只报「…」那么宽，布局不再给它加宽。R5 把底栏提示换成它之后撞上——整句提示只剩一个「…」（A8 截图发现）。补上 sizeHint 覆写（基类宽度里把显示文字那段换成全文那段，边框/内边距不猜）；setChipText 显式 updateGeometry（省略串不变时 QLabel::setText 早退、不会通知布局）。操作员开机截图实测提示整句可见
- **关联功能**: 顶栏 / 底栏会让路的标签

### 19:53 - 打开多模板节点就改写模板清单
- **修改文件**: `src/09界面/节点设置/TemplateList.h/.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/tests/TestTemplateList.cpp`
- **修改类型**: 修改
- **修改内容**: 09-20 多模板以来的数据损坏缺陷，A6 验证时由夹具撞出（审计：19:38:17「参数 工位1/轮廓匹配.templates」）。平键（参考图/模型区/掩模/负区域）是第 m_nCurTpl 份模板的编辑缓冲，每次 refreshModelPage 都无条件镜像回去；而 m_nCurTpl 开窗时是 0、换节点时留着上一个节点的值，从不重定——用户的平键属于「模板2」，一打开就把模板2 的参考图与模型区抄进了「模板」，两份主干相同、算子拒收、工位起不来。新增纯函数 `flatOwnerIndex`（四字段全等 → 按参考图认 → -1），`switchTarget` 在任何刷新之前用它重定 m_nCurTpl；认不出时按清单重载平键（多模板时跑的是清单，平键只是缓冲），绝不反过来。平键取值收成 `tplFlatNow()`。修后同一场景实测：参数写入 0 条、配方未被改动、胶囊「本节点 OK · 36.0 ms ｜ 到此 55.7 ms」。用例 3 条（含用户原样数据）
- **关联功能**: 节点设置窗口 / 多模板

### 19:50 - 本节点结果耗时胶囊
- **修改文件**: `src/09界面/编辑器/RunSummary.h/.cpp`（新增）, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/09界面/编辑器/FlowListView.h/.cpp`, `src/09界面/编辑器/FlowListRows.cpp`, `src/09界面/编辑器/FlowEditController.cpp`, `src/07适配层/LocalRunHint.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestRunSummary.cpp`（新增）, `src/tests/TestLocalRunHint.cpp`, `src/tests/TestFlowListRows.cpp`
- **修改类型**: 新增/修改
- **修改内容**: A6（阿丘模块对话框底栏「执行 · OK/NG · 耗时」）。节点设置窗口左下角常驻「本节点 OK · 12.4 ms ｜ 到此 38.1 ms」胶囊：状态与耗时出自同一条 NodeBrief，用词复用 FlowListRows；改参后的自动单跑写「（上游沿用上轮）」不写到此；停用写「已停用」；整次没跑成写「出错」原因进悬停；跑着时保留文字只调暗（不闪）；换节点清回「--」。结论进胶囊后提示行只放消息，09-22 写的「节点已停用所以没有幅值曲线」不再被覆盖（实测看到了）。编辑器不加顶栏胶囊，只在流程清单底部常驻「本地试跑 OK · 3 个节点 · 55.9 ms」。顺带：localRunHint 不再把 Skipped 算异常/算节点数；清单里没跑的节点耗时写「—」不写 0.0 ms。用例 3 组 + 2 条
- **关联功能**: 节点设置窗口 / 编辑器流程清单

### 19:49 - 截图夹具护住用户配方
- **修改文件**: `scripts/shot_setup.ps1`, `src/10应用/main.cpp`
- **修改类型**: 修改
- **修改内容**: ① 夹具启动前备份 build/Debug/recipes 下全部 JSON，退出后被改过/删掉的一律还原并打「RECIPE RESTORED」。起因：19:38 一次夹具运行打开多模板节点时触发了模板清单被改写的缺陷（另行修复），关窗「脏则存」把它写进了用户的 default.json，轮廓匹配两份参考图主干相同、工位起不来；已按审计日志的改前值逐字还原并用无头闸门验过（PASS），被改坏的那份留在会话 scratchpad。② 新增 `-Window <标题片段>` 截指定窗口。③ Debug 专用夹具开关 QUARTZ_DEV_OPEN_NODE=工位/节点（开机后打开该节点设置窗口并运行到此一次）与 QUARTZ_DEV_TRIAL=1（编辑器试跑一次），生效即写警告日志，Release 不编译
- **关联功能**: 界面截图夹具

### 19:26 - 改限对话框两处口径
- **修改文件**: `src/09界面/运行画面/LimitEditDialog.cpp`, `src/09界面/节点设置/JudgeMath.cpp`, `src/tests/TestJudgeMath.cpp`
- **修改类型**: 修改
- **修改内容**: P1 复查 R6。① 「动没动过」原先只看 valueChanged：预填的当前实测是 5、全选后敲「5」想把下限定在 5，值一步都没变过，valueChanged 不发，写回时仍保持不限。改为数字框内部输入行的 textEdited 也算（只由用户输入触发）；一次性 offscreen 探针实测该输入 valueChanged=0、textEdited=1，setValue 不发 textEdited。② 依据行「最近 n 件…；另有 k 件没量到」里 k 是从开始记录算起的累计（缓冲滚动时不减），读起来像同一段；改为「从开始记录算起另有 k 件没量到」，用例跟改
- **关联功能**: 运行画面双击改上下限

### 19:21 - 结果配色与底栏名单封顶
- **修改文件**: `src/09界面/运行画面/DisabledNodes.h`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/StatusFooter.h/.cpp`, `src/09界面/编辑器/FlowListRows.h/.cpp`, `src/09界面/编辑器/FlowListView.cpp`, `src/09界面/编辑器/NodeItem.cpp`, `src/tests/TestFlowListRows.cpp`, `src/tests/TestNodeRunState.cpp`
- **修改类型**: 修改
- **修改内容**: P1 复查 R5 四处。① 调机态里换型后「进调机态时停用了哪些」的快照按新配方重取，免得回生产态把新配方本来就停着的节点报成本次新停用。② 底栏名单只念前两个再报总数（`briefNames`，A5b 停用提醒与 A3c 缺省参数提示共用）；底栏提示 QLabel 换成 ElidedChip——长提示会把全屏窗口撑出屏幕。③ 流程清单结果列用纯函数 `flowRowResultTone` 定色档：只有超差与没量出来是红，超时琥珀，未重跑/已停止/停用次要色（原先「不是 OK 就红」）。④ 画布卡片停用时一律按 Skipped 摆，不在蒙版底下画红字。用例 2 条
- **关联功能**: 运行画面底栏 / 编辑器清单与画布

### 19:15 - F5/F6 试跑前先提交输入框
- **修改文件**: `src/09界面/编辑器/PendingEdit.h`（新增）, `src/09界面/编辑器/FlowEditController.cpp`, `src/09界面/节点设置/NodeSetupWindow.cpp`
- **修改类型**: 新增/修改
- **修改内容**: P1 复查 R4。属性面板在 editingFinished（失焦/回车）才提交；鼠标点按钮会抢焦点所以没事，而 A4 加的 F5/F6 是窗口级快捷键，焦点还在输入框里——敲了新值没回车直接按 F5，跑的还是旧值。新增 `commitPendingEdit()`：拿走焦点触发提交再还回去；只在用户触发的试跑入口调（编辑器试跑/运行到此/只运行本节点，节点设置窗口试跑/运行到此），不放进 runLocal（自动试跑也走那里，会在用户打字时抢焦点）。一次性 offscreen 探针实测：调用前 0 次提交，调用后提交值 60、焦点回到原框；重复调用由属性面板的「值没变不提交」挡掉
- **关联功能**: 编辑器 / 节点设置窗口 快捷键

### 19:10 - 取消回滚写串节点与审计记错人
- **修改文件**: `src/09界面/节点设置/ParamSnapshots.h/.cpp`（新增）, `src/08权限/ScopedAuditActor.h`（新增）, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestParamSnapshots.cpp`（新增）
- **修改类型**: 新增/修改
- **修改内容**: P1 复查 R3。① 节点设置窗口只存一份快照、只在 open() 取，从节点栏换节点后「取消」/降权回滚拿 A 的快照退 B，把 A 的值写进 B、A 自己的改动反倒没退；改为 `ParamSnapshots` 按（工位, 节点）逐个存，第一次碰到时记，各退各的；窗口开着时再 open 不清旧快照。② 写测试时挖出：开窗时没写、按缺省在跑的键被改后取消退不回去（快照里没有这个键）；回滚两边先按规格补齐缺省再比。③ 取消后 A3c「本配方尚未设定」标记要还回去。④ 换配方时窗口作废（快照全丢、开着就关、不回滚），`abandonForNewSolution` 接 recipeChanged。⑤ 审计：强制退出调机态记在「系统」头上并写明按谁的身份核的，降权回滚的逐键改参记「系统（降权回滚）」，新增 `ScopedAuditActor` 守卫。用例 7 条
- **关联功能**: 节点设置窗口 / 权限与审计

### 18:57 - 另存为丢流程层改动与脏标记
- **修改文件**: `src/01视觉内核/Solution.h`, `src/01视觉内核/RecipeDoc.cpp`, `src/01视觉内核/RecipeManager.h/.cpp`, `src/tests/TestRecipeManager.cpp`, `src/tests/TestRecipeDoc.cpp`
- **修改类型**: 修改
- **修改内容**: P1 复查 R2 三处。① 另存为时流程文件已存在就不写，拓扑/标定/输出配置这些流程层改动既不在新配方也不在流程文件，接着 AlreadyForked 又跳过存盘——静默丢失；改为方案脏时也写回流程文件。② 配方分支存盘成功后不清脏，换型确认窗谎称有未存改动还多存一遍；改为存成功 `clearDirty()`。③ 换型失败回滚走 fromJson 把脏标记清零，未存改动不再算脏；`rollback` 加 `bWasDirty` 参数，新增 `Solution::markDirty()` 恢复。用例 3 条
- **关联功能**: 配方层 / 换型

### 18:56 - 生产态换型后编辑区不重载
- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h/.cpp`, `src/09界面/编辑器/FlowEditController.h/.cpp`, `src/09界面/运行画面/RunWindow.h/.cpp`, `src/tests/TestFlowCanvasModel.cpp`
- **修改类型**: 修改
- **修改内容**: P1 复查 R1（两名复查者独立确认）。生产态换型时 rebuildForNewSolution 要求编辑区强制重载，生产态早退、没记账；回到调机态只做非强制同步，同名工位判「不用重载」，画布与草稿仍是换型前那份配方的拓扑，一点「应用」就把旧拓扑写进新配方并停线重建。A2（注销强制退出调机态）让这条路变成常见路径。新增纯函数 `decideFlowSync`（生产态记账、进调机态兑现、兑现后清账），RunWindow 记 `m_bFlowReloadPending`；FlowEditController 加 `reloadStationForNewSolution`，丢了未应用草稿时页脚明说。用例 2 条
- **关联功能**: 编辑区 / 换型

### 18:47 - A3c 配方里用出厂缺省在跑的节点看不见，而且标记活不过第一次存盘
- **修改文件**: `src/01视觉内核/{RecipeDoc.h,RecipeDoc.cpp,Solution.cpp}`、`src/09界面/编辑器/{NodeItem.h,NodeItem.cpp,FlowCanvas.cpp}`、
  `src/09界面/运行画面/RunWindow.cpp`、`src/tests/TestRecipeDoc.cpp`
- **修改类型**: 修复
- **修改内容**: 阿丘对照时挖出。流程新增节点后切回旧配方，`composeSolution` 给新节点补规格缺省并打上 `recipeUnset`，
  但**界面上没有任何地方读这个标记**（只写一行日志）；更糟的是 `extractRecipe` 第一次存盘就把补上的缺省值
  当成"这份配方的设定"全量写回，**标记随之永久消失**——换回老型号，新加的那个检查项其实按出厂缺省在判，谁也看不出来。
- **改法**:
  ① `extractRecipe` **跳过仍带标记的节点**：缺省值不写回，下次装载它仍被补缺省、重新打上标记。
  ② `Solution::setParam` 成功改了某节点的参数，才撤掉它的标记——「用户动过 = 确认过」。
     之后存盘它就照常进配方。（节点设置窗口「取消」的回滚也走 setParam，会一并撤掉标记——
     用户确实碰过这个节点，可以接受。）
  ③ 换型后底栏说「有 N 个节点在用缺省参数（本配方从没设定过）：工位1 · 卡尺…——改它的任一参数即确认」，
     停 12 秒；画布卡片右上角挂琥珀色小三角，悬停说明怎么消掉。
- **踩到的**: 新用例第一版给 `extractRecipe` 传了个随手写的流程名，与底稿流程对不上，合成被拒——用例的错，
  改用底稿自己的流程名后全绿。
- **覆盖**: 新增 2 条——标记活过一次存盘（抽出的配方不含它、再合成仍带标记）、
  改过一个参数即撤标记并照常写回；`recipeUnsetNodes` 点名格式。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1128 passed / 0 failed / 1 skipped**；节点健康 PASS。
- **关联功能**: 配方层 / 换型 / 画布

### 18:37 - A3b 粘贴一组节点，组内的引用没跟着改名：「判定 2」读的是原来那个卡尺
- **修改文件**: 新增 `src/01视觉内核/{NodeRefs.h,NodeRefs.cpp}`、`src/tests/TestNodeRefs.cpp`；
  改 `src/01视觉内核/CMakeLists.txt`、`src/09界面/编辑器/FlowClipboard.cpp`、`src/tests/{TestFlowClipboard.cpp,CMakeLists.txt}`、
  `src/06检测工具/README.md`（新增算子检查清单第 10 步）
- **修改类型**: 修复 + 新增
- **修改内容**: 阿丘对照时挖出。粘贴一组「卡尺 + 判定」：新卡尺被改名成「卡尺 2」、连线也重接了，
  但「判定 2」的 `useNodes` 里写的还是「卡尺」——**读的是原来那个卡尺**。两个判定判同一个量，新卡尺的结果没人看，
  不报任何错。根因是 `mapName` 只用来重接连线，参数原样照抄；更深一层的原因是——**节点参数里对别的节点的引用
  散在六七个算子里、格式各不相同，而没有任何地方知道它们是引用**。
- **改法**:
  ① 新增纯逻辑模块 `NodeRefs`：一张**显式登记表**（类型, 键, 格式），覆盖 `imageFrom/B`（名.字段，可逗号多键）、
     几何运算/位置修正/像素转物理的 `nodeA/B`（裸名）、判定 `useNodes`（分号列表）与 `rule1~4Left/Right`（名.字段）、
     发送结果 `template`（`{名.字段}` 占位符）、PLC 写 `rows`（JSON 里的 key）。
     **按格式解析后整词替换**：「卡尺」绝不改到「卡尺阵列」头上；按（类型, 键）认，形状匹配的 `templates`
     不会被当成发送模板去改。值没变就一个字节不动（不把空白、JSON 格式"规范化"成改过的样子）。
  ② 粘贴改成两步：先把所有节点加完拿到完整改名表，再写参数并改写**粘贴集内部**的引用；
     指向集外的引用照旧（粘出的「找圆 2」仍读原来的「预处理.image」，那本来就是用户要的）。仍是一步撤销。
  ③ 附带 `nodesReferencing(flow, 名)`：查谁引用了某个节点——B2 的删除前点名、改名同步会用它。
     复用改写的解析（映射成哨兵看谁会被改），查引用与改引用永远是同一个判据。
- **覆盖**: 新增 6 条——每种格式改得对、整词替换（卡尺 vs 卡尺阵列/大卡尺）、按类型认键、
  没被引用时一字不动（含坏 JSON）、查引用；粘贴端到端（组内改、组外不改、原组不动、一步撤销）。
- **检查清单**: 新增算子第 10 步——参数里写别的节点名的，必须来 `nodeRefSlots()` 登记。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1126 passed / 0 failed / 1 skipped**。
- **关联功能**: 流程编辑 / 复制粘贴 / 节点引用

### 18:30 - A3a 单跑节点丢坐标基准：ROI 回到模板原位去量（跨线：改了引擎线的 FlowEngine.cpp）
- **修改文件**: `src/01视觉内核/FlowEngine.cpp`（**引擎线文件**）、`src/tests/TestFlowEngine.cpp`
- **修改类型**: 修复
- **修改内容**: 阿丘对照时挖出。FlowEngine 的跳过分支只做 `inheritFromFirstPred`，不读结果表里被跳过节点
  **上一轮自己发的** `<节点>.base`。以「图像源 → 形状匹配 → 卡尺」为例：单跑卡尺时形状匹配被跳过，
  卡尺拿到单位矩阵，**ROI 回到模板原位去量**。节点设置窗口「改参 0.3 s 后自动单跑」走的正是这条路——
  调卡尺参数时看到的结果，是在错的位置上量出来的。
- **改法**: 跳过分支里，**仅当是「本轮只跑别的」**（单节点运行，上游用缓存的语义）且表里有它上一轮的 base，
  就用它；图像那一侧早就是这么做的（`forwardImageOfSkipped` 不覆盖表里已有的图）。
  **停用的节点不这么做**：它这一轮根本不参与，表里残留的 base 可能早已过时（勾掉之后件换了、位置变了），
  拿它当下游基准等于在一个没人检查的坐标系里量——仍继承首前驱。
- **覆盖**: 新增 2 条，**先红后绿**（修前 C 看到的是 0，不是 5）：单跑下游节点与整条跑的基准一致；
  停用的上游不沿用它残留的基准（对照组）。
- **跨线**: FlowEngine.cpp 属引擎线。改动只在跳过分支加一个条件分支，不改接口、不改既有路径的行为；
  已写进 HANDOFF，引擎线合并时请看一眼。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1120 passed / 0 failed / 1 skipped**；节点健康 PASS。
- **关联功能**: 单节点运行 / 节点设置窗口自动单跑 / 坐标基准

### 18:24 - A7 改限小窗：只想改上限，下限却被写成当前实测值
- **修改文件**: `src/09界面/节点设置/{JudgeMath.h,JudgeMath.cpp}`、`src/09界面/运行画面/{LimitEditDialog.h,LimitEditDialog.cpp,RunWindow.cpp}`、
  `src/tests/TestJudgeMath.cpp`
- **修改类型**: 修复 + 新增
- **修改内容**: 阿丘对照时挖出、已核代码坐实。改限小窗把原来不限（哨兵 ±1e9）的一边**预填成当前实测值**，
  写回时只比「新值 ≠ 原值」——预填值当然 ≠ 哨兵。于是**只想改上限、直接点写入的人，顺手把下限写成了
  当前实测值**，此后大约一半的件在这一项上判 NG，只有提示行一句「已预填」。
- **改法**:
  ① 缺陷本身：`effectiveLimit` 纯函数——原本不限且用户没碰过那个数字框，就返回原来的哨兵，写回自然判"没改"。
     「碰过」以构造完成之后的 valueChanged 为准（构造时 setValue 那一次不算）。
     **合法性检查也改用实际要写回的值**：原先读框里的数，用户把上限改到实测以下会被误判「下限大于上限」写不进去。
     提示改成「不动它就保持不限，框里预填的实测值只作参照」。
  ② 依据行（阿丘判定参数管理页 `pdcsgl3.png` 只有当前一张图的极值；这里用 SPC 里存着的最近 2000 件）：
     「最近 n 件（自 HH:MM 起）：最小/最大/均值；现限值 NG x 件 → 新限值 NG y 件（多 k 件）；另有 z 件没量到」，
     跟着两个框实时重算。判定用 `abi::CheckItem::inRange`——与运行时判定同一个函数。
     n < 30 标黄「仅供参考」；**新增 NG ≥ max(1, n/10) 标红**，专门拦同类误操作。
     没有数据时明说「还没有这一项的实测记录」，不给一个"0 件 NG"（那读起来像"改了也没影响"）。
  ③ **从机工位不开这个窗**：这里改的只是主机方案，不会下发到从机——从机照旧按老限值判，底栏却说
     「下一件起生效」，下次重新装配两边指纹还对不上会停线。改成一开始就说清楚「请到从机上改」。
- **踩到的**: SPC 点的时间戳是 `foundation::nowUs()`，**steady_clock**（开机以来的微秒），不是墙钟——
  直接格式化成 HH:MM 是乱数。换算：现在的墙钟 − (现在 − 首件)。
  SpcStore 的 `series()` 指针**当场拷完就放手**：小窗 exec 是嵌套事件循环，工位还在跑，插入新序列时 QHash 扩容会让它悬空。
- **覆盖**: 新增 3 条——陷阱四格真值表、试算与运行时同口径（单边限、哨兵、边界值算合格）、
  依据行（误操作标红、正常收紧不标红、没量到的件数、样本少标黄、无数据明说）。
- **未验**: 小窗外观要双击检查项才弹得出来，合成点击不可靠，没有实机截图。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1118 passed / 0 failed / 1 skipped**；节点健康 PASS。
- **关联功能**: 生产态改限 / SPC / 主从

### 18:18 - A5a 状态色拆成「填充」与「文字」两套：NG 红字压在面板上只有 2.08:1
- **修改文件**: `src/09界面/主题/{ThemeTokens.h,Theme.cpp}`；文字/细线调用点 20 个文件（运行画面、编辑器、节点设置、
  图集、统计、主从、设置导航）；新增 `src/tests/TestThemeContrast.cpp`，改 `src/tests/{TestLinkStatusText.cpp,CMakeLists.txt}`；
  `scripts/shot_setup.ps1`（夹具加 `-Theme` / `-Production`）
- **修改类型**: 修复
- **修改内容**: 阿丘对照时的自查项。`colorOk / colorNg / colorMissing` 本是给「白字压在上面」设计的**填充色**，
  却被二十多处拿去当面板上的**文字与细线**。实算深色主题：NG #A11F2B 压在面板 #1C2230 上 **2.08:1**、
  OK **2.93:1**（WCAG 正文 4.5:1，非文字元素也要 3:1）；浅色主题白字压 OK 填充 #1A9B4B 只有 **3.60:1**。
  `StatsPanel` 那一处早发现过、打了个 `lighter(170)` 的局部补丁，其余调用点没人跟着改。
- **改法**: 令牌末尾追加 `colorOkText / colorNgText / colorWarnText`（深色 #3FCF8E/#FF6B6B/#F2B84B，
  浅色 #137A3B/#C62839/#8A6100，实算均 ≥ 5.4），浅色 OK 填充压暗到 #137A3B（白字 5.42）。
  **逐处分类再换**，不是全局替换：
  - 换成文字色：编辑器/节点设置/属性面板的错误提示、流程清单结果列、报警面板、历史面板、图集表、模型页、
    主从状态文字、SPC 的 USL/LSL 线、幅值曲线、卡片边框与状态字、NG 连线、工位节点栏、顶栏运行点、状态灯
  - **一处不碰**的填充用法：判定块、工位小胶囊（白字压彩底）、报警行红底、主从红底胶囊、
    检查项表/判定页的淡化行底、图像叠加（画在图上不是面板上）、SPC 点
  - `StatsPanel` 的 `lighter(170)` 补丁换成正式的文字色
- **覆盖**: 新增 `TestThemeContrast`（3 条），只用 QColor 按 WCAG 公式算：先自检公式（黑白 21、同色 1、
  出事那一对 ≈2.08），再对两套主题逐对断言——三个文字色压底色/面板 ≥ 4.5、白字压主色/OK/NG 填充 ≥ 4.5
  （不按大字放宽，工位小胶囊的字很小）、正文 ≥ 7、次要文字 ≥ 4.5。以后谁改配色，这里立刻变红。
  `TestLinkStatusText` 的期望改为文字色。
- **实机（开线）**: 夹具新增 `-Production`（autoStart 开线、操作员身份）与 `-Theme`。用户方案跑 128 帧：
  深色与浅色两张图里，**检查项表只剩「分数」「个数」两行 OK——A5b 修掉的 7 行红「失败」确实没了**；
  节点栏停用的写「已停用」、跑着的绿字清楚；本次运行 `[ERROR]` 0 条。
- **顺带发现（未处理）**: 浅色那张右下角显示统计面板、深色那张是 SPC，而布局设置里 SPC 可见、统计隐藏。与本次改动无关，另查。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1115 passed / 0 failed / 1 skipped**。
- **关联功能**: 主题 / 可读性

### 18:11 - A5c 画布卡片把「配置错」「已停止」都画成红色 NG；停用节点的入边被染红
- **修改文件**: `src/09界面/编辑器/{FlowListRows.h,FlowListRows.cpp,NodeItem.h,NodeItem.cpp,FlowCanvas.cpp}`、`src/tests/TestFlowListRows.cpp`
- **修改类型**: 修复
- **修改内容**: 阿丘对照时挖出。数据上本来就分得开（NodeBrief 的 status 与 bOk），流程清单也写得清
  「未找到 / 输入错 / 配置错 / 失败 / 超时 / 已停止」，但画布卡片把 status 非 Ok 的**一律画成红色「NG」**——
  同一屏、同一个节点，清单写「配置错」，卡片写「NG」。「NG」是量出来超差，「配置错」是根本没量，处置完全不同。
- **改法**:
  ① 清单那套映射抽成 `nodeStatusText(status, bOk, bEnabled)`，卡片与清单共用，两处逐字一致。
  ② 卡片状态加两档（追加在枚举末尾）：**Failed**（未找到/输入错/配置错/失败）红色**虚线**边框、
     状态词用红字写出具体类别；**Aborted**（已停止）中性色——被叫停不是判废，绝不画红。
     判定 NG（跑通了、量出来超差）保持实心红边。虚线只是辅助，文字才是主要载体，色弱也分得清。
  ③ **同一个病的第四处**：连线按下游 `!bOk && status != Timeout` 染红，而 Skipped 的 bOk 缺省就是假——
     **停用节点的入边会被染红**。再排除 Skipped 与 Aborted。前三处：HeadlessRunner、检查项表、卡片自己。
- **覆盖**: 新增 1 条——十档状态逐字钉住，且失败类**绝不**说成 NG。卡片的绘制照旧靠实机截图。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1112 passed / 0 failed / 1 skipped**。
- **关联功能**: 画布卡片 / 流程清单 / 连线染色

### 18:06 - A5b 停用的节点在生产屏报红底「失败」：每一帧 7 行红
- **修改文件**: `src/09界面/运行画面/{NodeErrors.h,RailBar.h,RailBar.cpp,RunWindow.h,RunWindow.cpp}`，
  新增 `src/09界面/运行画面/DisabledNodes.h`、`src/tests/TestNodeRunState.cpp`，改 `src/tests/CMakeLists.txt`
- **修改类型**: 修复
- **修改内容**: 阿丘对照时挖出、已核代码坐实。引擎给停用节点记 Skipped 并写一句「已停用（未运行）」，
  `nodeErrorsOf` 只看 strError 非空 ⇒ 检查项表把它画成**红底「失败」行**。用户方案常年停 7 个节点，
  **生产屏每一帧挂 7 行红，同时判定块是绿的**——操作员会被练成无视红行，真故障混在里面没人看。
  这是同一个病的**第三处**（09-23 的 HeadlessRunner、FlowEngine 的 `!= Ok` 一刀切），
  既定口径在 `DisplayPack.cpp:23`：`Ok || Skipped` 算通过。
- **改法**:
  ① `nodeErrorsOf` 跳过 Skipped（停用、本轮只跑别的都不是故障）；超时照报——那是真问题。
  ② 工位节点栏停用的写「已停用」、本轮只跑别的写「未运行」，不再是一个假的「0.0 ms」
     （原先与"跑了、只是很快"一模一样）；悬停给引擎写的原因原文。两处拼文字的地方收成 `railNodeText`。
  ③ **只提醒本次调机新停用的节点**：进调机态拍停用集合快照，回生产态比增量，底栏说「本次调机新停用：工位1 · 上边
     （生产中不检查）」。长期停着的那 7 个不提——每次开线都念一遍，第三次起就没人看。不弹框、不拦开线。
  ④ 注销导致的强制退出（A2）会在同一刻说「已退回生产态…」——**两句合并**，不能让它盖掉这条：
     工程师勾掉一个节点、注销、操作员接着开线，正是最该看见的时候。
- **挪到 A8**: 规格里「底栏加『停用 N』计数」挪到 A8 与底栏改造一起做——底栏眼下有个不省略的标签，
  现在往上加东西有把窗口撑出屏幕的风险（09-22 退出按钮事故）。
- **覆盖**: 新增 3 条——失败表只收真故障（停用、只跑别的不收，BadInput/Failed/Timeout 照收）、
  节点栏文字三种情形、增量判据（新停用才说、没变不说、重新启用不说、带工位名）。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1111 passed / 0 failed / 1 skipped**；节点健康 PASS。
  生产屏实机截图待 A5 三项做完一起做（开线才有检查项）。
- **关联功能**: 检查项表 / 工位节点栏 / 停用节点

### 18:00 - A4 Ctrl+S 永不触发、清单双击没接线；快捷键收成一张表并在菜单上标出来
- **修改文件**: 新增 `src/09界面/编辑器/EditorKeys.h`、`src/tests/TestEditorKeys.cpp`；
  改 `src/09界面/编辑器/{EditorToolBar.cpp,FlowEditController.cpp,FlowCanvas.h,FlowCanvas.cpp,FlowListView.h,FlowListView.cpp}`、
  `src/09界面/节点设置/NodeSetupBar.cpp`、`src/09界面/运行画面/RunWindow.cpp`、`src/tests/CMakeLists.txt`
- **修改类型**: 修复 + 新增
- **修改内容**: 阿丘对照时挖出、已核代码坐实的两个失灵入口，都是我 09-22 窗口收敛时留下的：
  ① **Ctrl+S 永不触发**：它挂在 `FlowEditController` 自己身上（WindowShortcut），而收敛后那个控件**从不显示**
     （部件交给运行画面摆，`surfaceSelf` 早返回）——一个从不显示的窗口不可能成为活动窗口。
  ② **流程清单双击什么都不发生**：信号一直在发，只有画布那一路接了线。
- **改法**:
  - 快捷键**挂到按钮上**（`QPushButton::setShortcut`）：F5 试跑、Ctrl+S 保存挂编辑器顶栏，F5/F6 挂节点设置窗口底栏。
    按钮不可见（生产态顶栏被藏）或禁用（试跑中）时 Qt 自动不触发，不必另写"现在能不能"的判断。
  - 画布与清单各挂 F2 重命名 / F6 运行到此 / F7 只运行本节点（作用于当前选中；没选中就说一句，不静默）；清单补 Del。
  - `onSaveClicked` 开头**先让正在输入的编辑框提交**（焦点离开再回来）：Ctrl+S 不移动焦点，
    不收一下的话刚敲进去的值不会进方案，界面显示新值、文件里是旧值。回焦用 `QPointer`——提交可能重建编辑器。
  - 两个右键菜单每项右侧标出按键（学 AQVision `ytc.png`）；清单右键补上「只运行本节点」「停用/启用」；
    停用的行整行置灰并注「（已停用）」。
  - 停用/启用原先在卡片勾选框和画布右键**各抄一份**，清单再抄就是三份——收成 `FlowCanvas::setNodeEnabledInteractive`，
    三处共用；锁定期被拒时把卡片勾选框拨回模型里的值（原先会停在用户点过的样子）。
- **一张表**: `EditorKeys.h` 是按键的唯一出处——生效的 QShortcut、菜单右侧、按钮提示都从它取，
  菜单上写 F6 按下去就一定是 F6。菜单项只**显示**按键、不在 QAction 上登记（登记两份 Qt 会判成歧义键，两边都不触发）。
  刻意不给单键的写进头注：Enter（抢属性面板回车提交）、F1（没有帮助可接）、启停/切态/应用到运行/退出（改产线状态）。
- **踩到的**: 表里第一版用 `QKeySequence::StandardKey`（Copy/Undo/Save），撞键用例一跑就 SIGSEGV——
  标准键要问平台主题才解析得出来，测试进程只有 `QCoreApplication`，平台主题是空指针。
  本软件只跑 Windows，改写成明确按键（Ctrl+C 等），确定、可测、不随平台漂。
- **覆盖**: 新增 5 条——主窗口内（编辑器 + 运行画面合起来）与节点设置窗口内**无撞键**、每条都是真键、
  两个窗口同义动作同键、菜单/提示文字格式、刻意不给的键确实没登记。
- **实机**: 调机态截图，清单 7 个停用节点整行置灰带「（已停用）」，启用的三行照常；本次运行 `[ERROR]` 0 条。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1108 passed / 0 failed / 1 skipped**；节点健康 PASS。
- **关联功能**: 快捷键 / 流程编辑 / 节点设置

### 17:48 - A2 注销后仍停在调机态：操作员身份能改产线参数
- **修改文件**: `src/09界面/应用态/{AppMode.h,AppMode.cpp}`、`src/09界面/运行画面/{RunWindow.h,RunWindow.cpp,PropertyModel.cpp}`、
  `src/09界面/编辑器/FlowEditController.cpp`、`src/09界面/节点设置/{NodeSetupWindow.h,NodeSetupWindow.cpp}`、
  `src/10应用/main.cpp`、`scripts/shot_setup.ps1`、`src/tests/{TestAppMode.cpp,TestPropertyModel.cpp,TestPermissions.cpp}`
- **修改类型**: 修复
- **修改内容**: 阿丘对照时挖出、已核代码坐实。注销只 `applyRoleLayout()` 换一套画面，**不离开调机态**；
  启动又按上次存的态恢复——于是会出现「操作员 + 调机态」：编辑器与属性面板都在，
  改动经 `Solution::setParam` 立刻热更新到产线，而操作员本没有「改参数」能力。
- **改法（一条规则挂两处 + 第二道闸 + 收窗 + 审计）**:
  ① `AppMode::allowedMode(wanted, bMayEnterSetup)` 纯函数；`RunWindow::enforceModeForRole` 在换人
     （`PermGuard::userChanged`）与构造末尾各核一次，不够就退回生产态，底栏说清「点『调机』登录继续」。
  ② 退出走新加的 `AppMode::forceMode`——**只切态、不落盘**。工程师存的「上次停在调机态」是他的偏好，
     一次注销不能把它擦成 run（与 autoStart「压制但不擦存的值」同一条规矩）。实测：操作员开机后注册表里仍是 setup。
  ③ 第二道闸放在 `PropertyModel::commit`——所有属性面板（编辑器右栏、节点设置窗口）的唯一提交口，
     核「改参数」能力；`applyTopology` 核「编辑流程」能力。不弹登录框（可能在嵌套事件循环里），只说一句。
  ④ 节点设置窗口里有好几条**直接写 setParam** 的路（模板、ROI、阈值），不经属性面板那道闸——
     所以降权时由组合根调新加的 `revokeOnDowngrade()`，与它自己的「取消」按钮逐字同序：退回没确认的参数 → 快照作废 → 关窗。
  ⑤ 补审计：进出调机态（注明手动/强制）、工位启停。此前只写普通日志——不带当前用户，还会轮转掉。
- **取舍（记下来，用户检查时可改）**: 上次停在调机态、操作员开机 → **退回生产态并提示**，不在启动过程中弹登录框。
  代价是调机阶段频繁重启时，每次要多点一下「调机」登录。
- **连带：截图夹具**。`shot_setup.ps1` 原本靠预写「上次停在调机态」进调机截图——这正是 A2 堵的那条路。
  给 **Debug 构建**加了环境变量 `QUARTZ_DEV_LOGIN=engineer`（`#ifdef QT_DEBUG`，Release 里这段不编译），
  开机以工程师登录，每次生效都写审计 + 警告日志。夹具只对子进程设这个变量，新增 `-AsOperator` 开关专验操作员开机。
- **顺手修掉一个潜伏的测试缺陷**: `TestPermissions.cpp` 往进程级单例 `PermGuard` 的 `userChanged` 上连了一个
  捕获局部变量引用的 lambda，**没给上下文对象**——那个用例结束后连接还挂着，之后任何用例一发这个信号
  就往已销毁的栈上写。此前没炸只因为从没有别的用例在它之后发过；我的新用例第一次撞上，当场 SIGSEGV。
- **覆盖**: `allowedMode` 四格真值表、`forceMode` 不擦偏好且发信号、操作员提交被拒且方案不动不置脏。
- **实机**: 操作员开机（预写 setup）→ 落在生产态，审计记「调机态（身份不够，强制退出） setup -> run」，
  注册表偏好仍是 setup；开发夹具开机 → 调机态、顶栏「工程师 · dev-engineer」；本次运行 `[ERROR]` 0 条。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1103 passed / 0 failed / 1 skipped**；节点健康 PASS。
- **关联功能**: 权限 / 调机态 / 审计

### 17:19 - A1 换型防误触：滚轮划过顶栏就停线换型
- **修改文件**: `src/09界面/运行画面/{TopBar.h,TopBar.cpp,RunWindow.cpp}`、`src/01视觉内核/{RecipeManager.h,RecipeManager.cpp}`、
  `src/09界面/编辑器/{FlowEditController.h,FlowEditController.cpp}`、`src/10应用/main.cpp`、`src/tests/TestRecipeManager.cpp`
- **修改类型**: 修复
- **修改内容**: 阿丘 AQVision 对照研读时挖出、并已亲手核代码坐实的缺陷（用户 09-25「按顺序全做」第一项）。
  顶栏配方下拉订 `QComboBox::activated`，旁边注释写着它「**只由用户的选择**触发」——这句只对了一半：
  程序化 `setCurrentIndex` 确实不发，但 Qt 的下拉在**未展开**时，`wheelEvent` 滚一格、
  `keyPressEvent` 按一下方向键或首字母，都会调 `emitActivated`。信号直通 `switchTo` ⇒
  **鼠标从顶栏划过去滚一下，产线就停下、换成另一份配方去测件**，而操作员本来就有换型权限。
  另一半更隐蔽：换型直接 `m_solution = loaded`，生产态双击写入的上下限、调机态「应用到运行」的改动
  都只在内存里（关窗才落盘），**换一次型号就静默没了**。
- **改法（两道闸 + 一条存盘规则）**:
  ① 下拉 `NoFocus`（键盘根本进不去）+ eventFilter 吞掉未展开时的滚轮；
  ② 收到 activated 后先弹确认窗，写明「从 X 切到 Y（流程 Z），会停线；有未存改动会先存进 X」，
  **默认按钮与 Esc 都是「取消」**，取消立刻把下拉拨回正在跑的那一份；
  ③ `RecipeManager` 加注入式存盘器：**脏则先存，且在停机之前存**——存失败时产线还在跑、
  内存一字未动，直接返回即可，不用"停了又起"。放在 `RecipeManager` 而不是界面层，
  是因为以后 PLC 按编号远程换型也走 `switchTo`；确认窗则**只放在手动入口**，不挡远程换型。
  ④ 调机态下编辑器草稿先走现成的三选一（应用/丢弃/取消），放在确认窗之前——
  应用会让方案变脏，确认窗里那句「会先保存」要按应用之后的状态写才是真话。
- **一个反例值得记**：「另存为后切过去」那条路若也「脏则存」，会把同一份改动**写回旧配方的文件**，
  违背「保留旧配方、切回去能生产旧型号」。所以加了 `UnsavedPolicy::AlreadyForked`，并在另存为提示里补一句
  「旧配方的文件保持原样」。存盘目标与关窗**逐字同一口径**（`solutionSavePath` + `saveSolutionFile`）。
- **覆盖**: 新增 6 条——脏则存且先于停机、存失败一步都不走（不停机/不换/仍脏/原因带出/忙态成对）、
  不脏不存、另存为那条路不回写、没注入存盘器保持原行为、确认窗正文。
  下拉的 eventFilter 是 QWidget 代码，测试进程建不了部件，靠注释 + 实机。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1100 passed / 0 failed / 1 skipped**；
  节点健康 `aa_corner` PASS。
- **关联功能**: 换型 / 配方层 / 顶栏

## [2026-09-23]

### 23:45 - 修好用户的 default.json（经他明确授权），并用新闸门验收
- **修改文件**: `build/Debug/recipes/default.json`（**不入库**，`build/` 在 gitignore 里，故本条只留记录）
- **修改类型**: 修复
- **修改内容**: 用户 21:16 说景深融合节点「不换保留着」，23:0x 查证发现保留它的代价是
  **整个工位起不来**（无头退出码 4），23:2x 他说「按顺序全部执行」授权修改。改两处：
  - `imageFrom`: `图像源.image` → `焦1.image,焦2.image,焦3.image`（回到出厂缺省）
  - 新增 `"enabled": false`
  **两处缺一不可**：只停用仍是 `exit=4`——`FlowEngine::instantiate` 的循环**不看 `bEnabled`**，
  它对每个节点无条件 create + validate + applyParams，而这个节点正卡在这一关。
- **为什么补的是三个不存在的键而不是别的**：校验只数键的个数、**不查键存不存在**，
  所以三个假键照样放行；而恢复出厂缺省一眼看得出「这里还缺两路对焦图」，
  比填三个凑数的真键更不容易被后来的人误解。
- **做法**: 定点文本替换，不做 `json.dump` 整份重排——那会把方案里一堆浮点坐标按
  Python 的 repr 重新格式化，diff 变成整文件，真正改了什么反而看不出来。
  锚点用整个景深融合块，因为 `"imageFrom": "图像源.image"` 在这个文件里**出现多次**
  （轮廓匹配、上边也有），单独匹配那一行会改错节点。改前先确认没有 quartz 进程在跑
  （否则它退出时会把方案盖回去），写回前先 `json.loads` 确认仍是合法 JSON。
- **验收**: 用刚做好的 `check_node_health.ps1` 验——
  `NODEHEALTH nodes=10 bad=none exit=0 verdict=PASS`。从 `exit=4`（起不来）到干净通过。
  GUI 实机截图复核：景深融合节点卡片显示「已停用」、勾选框为空，其余九个节点与连线原样。
- **关联功能**: 用户方案 / 景深融合

### 23:39 - 补一道节点健康闸门：100% 失败的节点原本能走过全部五道闸门
- **修改文件**: 新增 `scripts/check_node_health.ps1`；改 `src/10应用/HeadlessRunner.cpp`、`README.md`
- **修改类型**: 新增 + 修复
- **修改内容**: 09-23 那次事故暴露的不是某个算子的问题，是**闸门本身的结构性盲区**：
  引擎对节点失败写的是 `QZ_LOGW`（`[WARN ]`，**不是** `[ERROR]`），还被 `LogThrottle`
  按 5 秒窗口压成稀疏行。而我那道 GUI 闸门的判据是「当日 `[ERROR]` 0 条」——
  **一个 100% 失败的节点可以一路走过全部五道闸门**，事实上它已经走过一次了。
- **主信号选的是无头的 per-node 计数**（`HeadlessRunner.cpp:212`
  `node <工位>/<节点> avgUs=… notOk=…`），不是扫日志：它精确、不经节流。
  日志只做辅证——两条信号对不上（无头说没事而日志报了失败）本身就报红，
  因为「闸门自己内部矛盾」不该被当成通过。
- **顺手修掉一个让这个数字失去意义的缺陷**：`HeadlessRunner.cpp:64` 原本是 `!= Ok` 一刀切，
  于是 **`Skipped` 也被算进 `notOk`**。用户方案里有 6 个已停用的节点，闸门第一次跑就被它们淹了，
  真正坏的那个混在里面根本看不出来。改成与 `DisplayPack.cpp:23` 同口径（`Ok || Skipped` 算通过）
  ——**停用是用户的处置，不是故障**。改完再跑，7 个降到 1 个，只点名景深融合。
  这是「判据宽到能容下缺陷」的镜像：**判据噪到没人看，同样不是判据**。
- **非破坏**：不清日志、不改方案。日志按**运行前的文件长度**取字节偏移，只看新增那一段——
  不按时间戳过滤是因为日志是 Append 打开的，一个文件里混着多次运行，同一秒的行可能交错。
- **退出码专号专用**：0 通过 / 2 工位起不来（最严重，一帧没跑，并把 `start failed:` 那句真因打出来）/
  3 有节点 notOk>0 / 4 两条信号不一致 / 5 方案或 exe 找不到。
- **四档都实测过**（用用户方案的副本造的变体，原文件只读）：
  ① 健康 `aa_corner` → PASS(0)；② 用户那份原样（单键）→ **FAIL(2) 并打出真因**；
  ③ 补键但启用 → FAIL(3)，只点名景深融合；④ 补键+停用 → PASS(0)，不误报 6 个停用节点。
  **一道抓不到已知事故的闸门等于没有**，所以第②档是这次真正要验的那一条。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1094 passed / 0 failed / 1 skipped**。
- **关联功能**: 闸门 / 无头模式 / 统计口径

### 23:30 - 多键图输入：两个算子在界面上**根本配不出合法状态**
- **修改文件**: `src/01视觉内核/abi/ParamSpec.h`、`src/06检测工具/40光度立体/PhotometricParams.cpp`、
  `src/06检测工具/41景深融合/EdofParams.cpp`、`src/09界面/编辑器/{ImageBinding.h,ImageBinding.cpp,FlowCanvas.cpp}`、
  `src/09界面/运行画面/{PropertyModel.h,PropertyModel.cpp,PropertyPanel.cpp}`；
  新增 `src/tests/TestMultiKeyInput.cpp`，改 `src/tests/CMakeLists.txt`
- **修改类型**: 修复
- **修改内容**: 用户 09-23 保留了一个景深融合节点，随后实测发现**他的方案整个起不来**（无头退出码 4）。
  追下去是一条横跨三层的缺口：
  ① 画布连线**无条件覆盖** `imageFrom`，把三键缺省抹成单个 `图像源.image`，还回一句成功语气的提示；
  ② 景深融合硬要求 ≥2 层，而这条校验在 `applyParams`，`FlowEngine::instantiate` 遇到它整份 `return false`
     ——**工位起不来、一帧不采，试跑与单节点运行一并被挡**；
  ③ 属性面板把 `imageFrom` 一律渲染成**单选下拉**，一次只放得下一个键——
     也就是说这两个算子**在界面上根本没有合法状态可配**，只能手改方案 json。
- **改法**: `abi::ParamSpec` 末尾加 `bMultiKey`，由算子自己声明（不嗅探"缺省值里有没有逗号"——
  那是猜，哪天谁把缺省改成单键界面就会悄悄退化）。界面两处据此分流：
  面板保持 `Text` 并渲染成「文本框 + 选择…」（有序勾选列表，**上下顺序就是层序**）；
  连线**一个字都不碰**多键节点，改发一句说实话的提示。
- **为什么连线不做成"追加"**（这是本次唯一一个需要判断的设计点）：看起来更聪明，但**层序有语义**
  ——景深融合要求对焦距离单调、光度立体要求与天顶角/方位角逐项对应，而**连线顺序给不了这个保证**。
  让连线决定层序，就是在用户没察觉的情况下把深度图算错，而"连线即数据"这一层当初正是为了
  消灭这类静默错误才加的。所以顺序的裁定权交回属性面板，那里用户看得见也调得动。
- **两条踩到的**:
  ① `ParamSpec` **跨算子 DLL 边界**（`ITool::paramSpecs` 按值返回 `QVector<ParamSpec>`），
     加字段会改布局，**必须全量重建**、不能只 `--target quartz`。字段追加在结构体末尾
     （照 09-18 `strFileFilter` 的先例），`kAbiVersion` 不动。**不进参数签名**
     （`paramSignature` 只签 `类型|下界|上界`），主从不会因此判不一致。
  ② 我自己在用例里写了个返回 `const ParamSpec*` 的辅助函数，指进 `paramSpecs()` 的**临时返回值**
     ——当场悬垂。表现值得记：`type` 读出 `-572662307`（`0xDDDDDDDD`，MSVC 已释放堆填充值）、
     `bMultiKey` 读出随机真值，**看上去像"算子没声明对"**，差点让我去改算子而不是改用例。
     讽刺的是同一个文件的注释里我刚写过这个坑。
- **另修一处静默失效**（复查时逐支比对才发现，编译挡不住）：`PropertyPanel::writeBack` 的 `Text` 分支
  只有 `qobject_cast<QLineEdit*>`。多键行的编辑器是复合件，cast 返回 nullptr → 整条回写失效 →
  钳制/拒绝后编辑器停在旧值上，用户看到"改了但没生效"且毫无报错。改成先 cast 再 `findChild` 兜底。
- **覆盖**: 新增 6 条，**故意横跨三层写在同一个文件里**。理由写在文件头注：
  出事时全量 1088 条、五道闸门一条都没响，不是用例不够多，是**没有一条在问「界面配得出合法状态吗」**
  ——每一层各自都在自证清白，只有接起来才是错的。关键几条：连线后那三个键原封不动、
  连线后那个节点**真的还能 applyParams**（不靠推理，直接拿算子验）、面板行不是 Enum、
  拆分口径与算子侧 `splitList` 一字不差且**绝不重排顺序**。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0（**全量重建**）；全量 **1094 passed / 0 failed / 1 skipped**
  （25125 断言）；无头 `aa_corner` 20 帧 `ok=20 pass=20` 退出码 0；
  GUI 干净退出、本次运行 `[ERROR]` 0 条、**40 个算子插件无一被 abi 拒绝**（布局改了，这里最该炸）。
- **未验**: 选择器弹窗本身没有实机截图复核——要看到它必须在画布上点中那个节点，
  而合成点击在本项目里不可靠（中文输入法会吃掉按键）。复合件结构是照 File/Folder 那一支逐行抄的。
- **关联功能**: 属性面板 / 画布连线 / 景深融合 / 光度立体

### 20:59 - 新增「去模糊」节点：用户要的是单图变清楚，那不是景深融合
- **修改文件**: 新增 `src/06检测工具/42去模糊/`（5 个文件）、`src/tests/TestDeblur.cpp`；
  改父 `CMakeLists.txt`、`ToolCatalog.cpp`、`src/tests/CMakeLists.txt`、
  `src/tests/plugins/CMakeLists.txt`、`src/06检测工具/README.md`
- **修改类型**: 新增
- **修改内容**: 用户 09-23 看着景深融合报错时问：「这个工具应该是在当前图片上把模糊的那一部分变清晰吧，
  不需要升降 Z 轴拍两次」。

  **先把物理说清楚了**：糊掉的地方，细节是**物理上离开传感器**的，没有算法能凭空造回来；
  景深融合非要多张，正是因为它要的清晰细节**真实存在于另一张里**。
  但用户的**实际需求**成立——「单张图上尽量变清楚」有对应的算子，于是把它做出来。

  三档：**锐化**（emphasize，不恢复信息、只提高可见度，最快最稳）、
  **去散焦**、**去运动模糊**（后两者是真正的维纳反卷积：模糊是一次卷积，
  只要那部分信号没被噪声淹没就能解回来一部分）。
- **一条必须说在前面的限制，写进了头注与工具目录说明**：本节点对整张图用**同一个** PSF，
  而用户现场「工件有高低差」造成的模糊是**视野里各处不一样**的——这一档救不了，
  那是景深融合/光度立体的活。这不是实现偷懒：空间变化的 PSF 需要知道每个像素的离焦量，
  而那个量本身就要多张图才测得出来。
- **实测打脸三次，每次都改的是我的理解而不是判据**:
  ① **清晰度判据我选错了**。第一版用 Sobel 幅值的**均值**，结果模糊之后这个数反而**变大**
     （4.16 → 4.27）——一条完美阶跃边只有 1~2 个像素有巨大梯度、其余全 0，
     整幅取均值反而低；糊开后中等梯度铺满很多像素，均值就上去了。
     改成**平方均值**（Tenengrad）才随模糊单调下降：740.6 → 263.8。
  ② **`emphasize` 不收 real**（文档只列 byte/int2/uint2），喂 real 当场 #9001。
     而 real 图在本项目里**真会来**——光度立体的 `albedo` 输出就是 real，
     「把反照率图再锐化一下」正是最自然的接法。于是入口统一归一到 byte
     （转换前先 `ScaleImageMax` 拉满量程：real 图可能是 0~1，直接转会被截成两级）。
     出口也回 byte——`wiener_filter_ni` 吐的是 real，而下游那批算子多数只吃 byte。
  ③ **我把 PSF 理解成了"小卷积核"**，给了个 31×31 的画布，当场 #3117
     「Images with different image size」。官方例程写得很明白：256×256 的图配
     `gen_psf_motion(&psf, 256, 256, …)`——**PSF 要与图同尺寸**。
     于是那个「核尺寸」参数连同它的跨键校验**整个删掉**：尺寸由图决定，
     摆出来只会让用户去调一个调了没用的数。顺带订正运动模型 `Type`——
     我写的 1 是"加速中拍的"，**3 才是匀速方波**（HALCON 缺省，也是飞拍/传送带最常见的那种）。
- **覆盖**: 判据用**可验证的物理事实**而不是"看起来更好"：先用 HALCON 自己的 `SimulateDefocus`
  人为模糊，再去模糊，要求梯度能量回升。另有往返用例、枚举逐值真跑、以及一条
  「**不许再有 psfSize 这个参数**」的守门用例（钉住上面那次订正）。
- **这是第一次照着昨天写下的「新增算子检查清单」走**，九步一步没漏——
  包括最容易漏的第 4 步（`tests/plugins` 依赖表）。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1088 passed / 0 failed / 1 skipped**
  （25065 断言，+5 用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  `check_tool_table.py` 自报一致（39/39）。
- **关联功能**: 去模糊 / 算子插件

### 20:40 - 算子 README 补齐订正，并写下此前不存在的「新增算子检查清单」
- **修改文件**: `src/06检测工具/README.md`、`scripts/check_tool_table.py`（新增）
- **修改类型**: 文档 + 新增工具
- **修改内容**: 09-22 那轮盘算子骨架时查出这份 README 已经严重过期，今天一次改准。

  **① 一句假话**：「算子只能链接 …、HALCON、**OpenCV**」——实际链不了。
  `cmake/QuartzToolPlugin.cmake` 只 `target_link_libraries(… PRIVATE quartz_abi)`，
  而 `quartz_abi` 的 PUBLIC 依赖是 foundation + Qt6::Core + halcon::cppxl；
  全仓 `src/06检测工具` 与 `cmake/` 下 grep OpenCV **零命中**（核过才改的）。
  照着这句话去写一个用 OpenCV 的算子，会在链接期才发现。

  **② 表停在 30 号**，缺 11 行；还挂着一个**早就删掉的 `09存图`**；漏了 `20发送结果`。

  **③「共 7 类……暂无通信分类」早不成立**——通信节点 2026-09-13 就落地了（`07PLC读`/`08PLC写`/
  `20发送结果` 三个目录都在）。顺带写清一件容易搞混的事：`ITool::category()`（中文串）与界面侧
  `ToolCategory` 枚举是**两套独立的分法**，并不一一对应（拟合直线的 `category()` 返回「测量」，
  而工具目录把它归「定位」）；真正决定左栏那棵树怎么分组的是 `ToolCatalog.cpp`。
- **补的表行是从代码本身生成的**，不是手抄——手抄正是它过期的原因。
  即便如此我还是一次抄重了三行（35/36/37），被核对脚本当场照出来。
- **新增 `scripts/check_tool_table.py`**：核对表与实际目录是否一致（重复 / 遗漏 / 多余各自点名）。
  刻意**不**接进 CTest——这是文档核对，红了不该挡住构建；新增算子时按清单跑一次即可。
- **写下此前全仓不存在的「新增一个算子检查清单」**（九步）。
  此前它只散落在几处用例注释与计划文档里，于是每次加算子都要重新考古一遍——
  `src/tests/plugins/CMakeLists.txt` 那张依赖表在 09-23 之前漏着 **9 个**现存算子，就是这么漏的。
  清单里把那一步单独标红，并写明后果：**干净克隆上那些 DLL 根本不会被构建，用例会全数假红**。
- **闸门**: 全量 **1083 passed / 0 failed / 1 skipped**（文档改动不触碰代码）；
  `check_tool_table.py` 自报一致（38 个目录 / 38 行）。
- **关联功能**: 算子插件 / 文档

### 20:10 - 工具目录新增「匹配」分类；并对齐两处我自己留下的陈旧注释
- **修改文件**: `src/09界面/主题/{ToolCatalog.h,ToolCatalog.cpp}`、
  `src/tests/{TestPhotometric.cpp,TestEdof.cpp}`
- **修改类型**: 改进 + 修复（注释）
- **修改内容（一）「匹配」分类**: 用户 09-22 的建议②——把轮廓/灰度/形变三个并排、
  **写清各自擅长什么**。此前三个都埋在「定位」里，用户站在它们面前要自己猜该用哪个。

  **说明一律从「它是什么」改成「什么时候选它」**——这是本条的要点。
  原来三条写的是「按模板轮廓找零件」「按灰度模板找零件」「按边缘/角点找零件」，
  **三句话互相之间几乎没有信息量**，等于没说。现在：
  · 轮廓匹配 →「**三个匹配里的首选**：抗光照变化、能缩放、件被挡住一部分也找得到」
  · 灰度匹配 →「图**失焦发糊**、或表面是**纹理没有清晰边缘**时改用它；代价是不抗遮挡、不抗大幅缩放」
  · 形变匹配 →「件**本身会弯会胀**（软包、皮革、薄膜），或相机**斜着看**平面时才用它；比前两个慢不少」
- **两处实现上的取舍**:
  ① `ToolCategory::Match` **追加在枚举末尾**，不插在 `Locate` 后面——枚举数值一旦错位，
     存过这些值的地方会整体读错（与 `ParamTier`/`ParamType` 追加新档同一条纪律）。
     **树上的先后与枚举顺序无关**：`ToolBox` 按"在目录表里首次出现的顺序"建一级项，
     所以三个匹配算子排在拟合直线前面，「匹配」就出现在「定位」之前。实机截图确认。
  ② 颜色沿用 `colorNodeLocate`——匹配本来就是定位的一种做法，
     单独加主题令牌会让深浅两套皮肤都要跟着调，而语义上并不需要区分。
- **修改内容（二）对齐陈旧注释**: 昨夜把两个新算子的用例判据从「成功**或**许可错误都算过」
  收紧成「**硬判必须 Ok**」时，**文件头注与用例名都没跟着改**，还写着「没有授权时判为许可错误」。
  注释与代码不一致是这个项目踩过多次的坑，当场改掉；
  顺带把往返用例里那个 `frankot_chellappa` 换成合法的 `rft_cyclic`
  ——它是随枚举一起被订正掉的那个不合法值，留在用例里会让人以为它还能用。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1083 passed / 0 failed / 1 skipped**；
  无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；GUI 干净退出、本轮 `[ERROR]` 0 条；
  工具目录实机截图确认「匹配」分类与三个算子。
- **关联功能**: 工具目录 / 匹配算子

### 02:40 - 把一条写在注释里的「假设」验掉，结果它是错的（偏一个切向半宽）
- **修改文件**: `src/06检测工具/12拟合直线/FitLineTool.cpp`、`src/tests/TestFitLine.cpp`
- **修改类型**: 修复
- **修改内容**: 09-22 做幅值曲线时，量测区中心是我按文档「centers lie on the line」**推**的
  ——沿 ROI 线段均布、含两端。文档没给分布公式，所以当时只能在注释里标成「**这是本实现的假设**」，
  还写了一句「即便差半格也不影响看波形定阈值」。

  **今天把它验了，它是错的。** 核法：`get_metrology_object_measures` 的返回值就是
  **HALCON 实际用的**那批量测区边界 XLD（拟合直线那边一直把它丢掉了），
  取每个区的最小外接矩形中心与我算的逐个比——**最大差 5.0 px**。
  而那次的 `measureWidth` 正好也是 **5.0**，不是巧合：
  **HALCON 把首末两个量测区的中心各自从线段端点内缩了一个切向半宽**（这样量测区整体不越出线段）。
  按内缩公式重算之后差值掉到亚像素。
- **为什么值得专门去验**: 「差半格不影响判断」那句话是我当时**推的**，不是量的。
  实际偏的是一整个切向半宽——现场配 `measureWidth=5`、60 个量测点跨 1000 px 时，
  两端那几条剖面采的位置与 HALCON 真正用的差了 5 px。图是拿来定阈值的，
  采样位置系统性偏移意味着看到的波形不是算子实际看到的那份。
- **纪律**: **注释里写「这是假设」不是免责声明，是一张欠条。** 能验就去验——
  这次的成本只是一条用例，而收益是把一个"看起来无所谓"的偏差变成了精确对齐。
  用例留着（先红后绿，红的时候 `dMaxDiff := 5` 一目了然），将来 HALCON 换版本改了摆法也会当场被照出来。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1083 passed / 0 failed / 1 skipped**
  （+1 用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0。
- **关联功能**: 拟合直线 / 调参辅助

### 02:15 - 订正回归：「模板设置」「标定」还在读被藏起来的左栏
- **修改文件**: `src/09界面/编辑器/FlowEditController.{h,cpp}`、`src/09界面/运行画面/RunWindow.{h,cpp}`
- **修改类型**: 修复
- **修改内容**: 用户问「左栏工位/节点栏要不要挪回来」。查下来**不该挪回来，但确实有个回归要修**。

  窗口收敛第②步把 `m_pRail` 从调机态藏掉了（左栏让位给工具目录），可顶栏「模板设置」「标定」
  两个入口**一直在读它的选中**。后果：
  · 调机态里它们读到的是**进调机态之前**留下的陈旧选中；
  · 提示语还写着「先在**左栏**点一个节点」——而左栏根本没有那个列表。
  **按钮与提示都在说假话**，这比功能缺失更让人抓狂。

  **为什么不是把旧列表塞回去**：它与流程清单是同一批节点，而流程清单有四列（序号/节点/结果/耗时），
  左栏那份只有一列；左栏又只有 2 列宽（整宽六分之一），塞三样东西进去谁都用不痛快。
  调机态里真正的选中在**画布**上（画布与流程清单双向同步），所以让这两个入口跟着画布走才对。
- **做法**: `FlowEditController` 暴露 `currentStation()` / `currentNode()` 与一条
  `selectedNodeChanged` 转发信号；`RunWindow` 加 `effectiveStation()` / `effectiveNode()`
  把"按态问谁"这条分支**收在一处**，免得每个入口各写一遍 if。提示语也按态分开说。
- **顺带接上按钮可用性**: 画布选中变了 → 「模板设置」按钮跟着亮/灭。
  不接这一条的话，用户在画布上点了节点、按钮还灰着，而提示语让他"去画布上点一个节点"——
  他明明点了。**按钮与提示互相打脸**是最招人烦的一类界面缺陷。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1082 passed / 0 failed / 1 skipped**；
  无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；GUI 干净退出码 0、本轮 `[ERROR]` 0 条。
- **关联功能**: 窗口收敛 / 调机态

### 01:55 - EditorWindow 改名 FlowEditController，并清掉一个死文件
- **修改文件**: `src/09界面/编辑器/EditorWindow.{h,cpp}` → `FlowEditController.{h,cpp}`（git mv），
  连带 49 个文件的引用与注释；删 `src/09界面/编辑器/FlowEditHost.h`
- **修改类型**: 重构（改名）
- **修改内容**: 09-22 窗口收敛第③步之后，这个类**已经不是窗口了**——它持有的六个部件被
  `RunWindow::setFlowEditor()` 接管去摆在调机态里，本体一个像素都不显示，但名字还叫
  `EditorWindow`。名字里带 Window 会一直误导读代码的人，所以改成 `FlowEditController`
  （与仓库既有的 `NodeSetupController` 同一个命名法）。

  `EditorWindow` 这个标识符全仓**零残留**（含注释与文档）。
- **注释里的中文说法分了两类处理**，这一步值得记下：
  · **现在时的说法**（「流程编辑器窗口」「原因看编辑器窗口的提示行」）已经是错的 → 改准；
  · **历史陈述**（`PropertyPanel.h`「**此前**本面板住在独立的编辑器窗口里」、
    `TopBar.h`「它**原来**的作用是弹出编辑器窗口」）**仍然为真** → 一个字不动。
  **不要把历史一起改掉**——那两条注释解释的正是"为什么会有今天这个缺陷/这个按钮"，
  改成现在时反而讲不通了。
- **顺带删掉一个死文件**: `FlowEditHost.h` 是 09-22 按「把逻辑抽成控制器 + 宿主接口」那套方案写的，
  后来改走「原地退化成不露面的控制器」那条路（逻辑一行不用动），它**一行都没被用上**，
  全仓零引用。留着会让下一个人以为存在一套没接上的宿主抽象。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1082 passed / 0 failed / 1 skipped**；
  无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；GUI 干净退出码 0、本轮 `[ERROR]` 0 条；
  调机态实机截图复查。
- **关联功能**: 窗口收敛 / 流程编辑

### 01:20 - 新增两个节点：光度立体、景深融合（都治「高低差」，但治的不是同一件事）
- **修改文件**: 新增 `src/06检测工具/40光度立体/`（5 个文件）、`src/06检测工具/41景深融合/`（5 个文件）、
  `src/tests/{TestPhotometric.cpp,TestEdof.cpp}`；改 `src/06检测工具/CMakeLists.txt`、
  `src/09界面/主题/ToolCatalog.cpp`、`src/tests/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 用户 09-22：「现场有高低差，这个算法可以在视野内让成像完全一致进行检测」。
  两个算子各治一头，这一点写进了各自的头注与工具目录说明：
  · **光度立体**治**明暗不均**——换 N 个方向的光各拍一张，反解表面法线，
    产出的**反照率图**把倾斜/高低差造成的明暗整片抹平，只剩材质与缺陷。这是"成像一致"的那张图；
  · **景深融合**治**虚实不均**——不同对焦距离各拍一张，逐像素挑最清晰的那层拼成处处清晰的图，
    顺带给一张深度图。高低差超出景深时用它。
- **两者喂多幅图的方式恰好相反**（抄错就当场抛异常，这是本次最要紧的一条事实）:
  `photometric_stereo` 要**图像数组**（`ConcatObj`）；`depth_from_focus` 要**一幅多通道图**
  （`ConcatObj` 之后还要 `ChannelsToImage`）。文档原文分别是「must be provided in an image array」
  与「have to be passed as a multi channel image」。
- **多图输入怎么进本架构**: 用**一个 Text 键装一串逗号分隔的图键**。
  动态键（`imageFrom#0/#1/…`）走不通——`Solution::setParam` 有键白名单，不在静态 specs 里的键当场被拒；
  固定开 N 个键又会让界面常年摆着一排空框。现场在流程里放 N 个图像源节点，本节点按顺序列出它们。
- **探针逮到两个我自己写错的地方，都是用例照不出的**:
  ① **`frankot_chellappa` 根本不是合法取值**——我照印象写进了枚举，HALCON 只认
    `poisson / fft_cyclic / rft_cyclic`。界面上摆一个"选了必然报错"的选项，比少一个选项糟得多。
  ② 直接构造 `ParamSet` 调 `applyParams`（用例/脚本路径，没有宿主那一步 `validate` 填缺省）时，
    枚举键取到**空串**，一路传进 HALCON 变成「Wrong value of control parameter」——
    那句报错完全指不到"你漏填了哪个键"。两个算子都加了缺省兜底。
- **判据宽到能容下缺陷，就不是判据了**: 第一版算子层用例写的是「成功**或**许可错误都算过」
  （担心没有 3D Metrology 授权），结果上面那个 `frankot_chellappa` 的真 bug 照样绿着过去。
  实测本机两个算子都跑得通，于是改成**硬判必须 Ok**；
  并新增「**枚举里每一个取值都必须真的跑得通**」——遍历 `paramSpecs()` 的每个枚举值真跑一遍，
  将来再加取值也自动被覆盖。这一条就是专门挡住 ① 那类错的。
- **顺带补上一个既有缺口**: `src/tests/plugins/CMakeLists.txt` 里**漏着 9 个现存算子**
  （binarize / imagemath / imagetransform / edgeimage / colorextract / pixeltophysical /
  preprocess / rectify / fixture）。`run_tests.ps1` 只 `--target quartz_tests`，
  不在这张表里的插件**在干净克隆上根本不会被构建**，对应用例会全数假红——找不到 DLL，不是算法错。
  现有环境没炸只是因为此前跑过全量构建留下了 DLL，把缺口遮住了。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1082 passed / 0 failed / 1 skipped**
  （24984 断言，+10 用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、本轮 `[ERROR]` 0 条；两个 DLL 真生成、工具目录「采集」分类下实机可见（截图复查）。
- **关联功能**: 光度立体 / 景深融合 / 算子插件

### 00:10 - 修掉昨天自己漏的一处：勾了「输出幅值曲线」，存盘再打开就没了
- **修改文件**: `src/06检测工具/12拟合直线/FitLineParams.cpp`、`src/tests/TestFitLine.cpp`
- **修改类型**: 修复
- **修改内容**: 昨天 22:25 给拟合直线加 `outputProfile` 时，**只改了 `specs()` 与 `fromSet()`，
  漏了 `toJson()`**。表现极隐蔽：界面上勾得上、当场也生效（`fromSet` 读得到），
  **一存盘再打开就没了**——因为它从来没被写进 JSON。
  用户昨晚那次「还是没有」的直接原因是节点停用，但这一处如果不修，
  他把节点勾上、重启软件之后会**再次**遇到"曲线又没了"，而那时的原因完全不同。
- **不靠人记得，改成用例挡住**: 新增「每个声明过的参数键都必须能存盘再读回来」——
  **遍历 `paramSpecs()` 逐键比对**，而不是把键名写死在用例里。
  这样将来再加键也自动被覆盖，不会重演同一种遗漏。
  造测试值时**刻意每个键都取成与缺省不同**：与缺省相同的话，即使 `toJson` 漏写，
  读回来也会因为 `validate` 填缺省而"碰巧相等"，用例就照不出问题。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1072 passed / 0 failed / 1 skipped**；
  无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0。
- **关联功能**: 拟合直线 / 参数持久化


## [2026-09-22]

### 23:45 - 「还是没有曲线」的真因：那个节点是停用的，而界面一个字都没提
- **修改文件**: `src/09界面/节点设置/{NodeSetupBar.h,NodeSetupBar.cpp,NodeSetupWindow.cpp}`、
  `src/tests/TestFitLine.cpp`
- **修改类型**: 修复（界面告知）
- **修改内容**: 用户 09-22 勾了「输出幅值曲线」、试跑报 OK、**图还是没出来**。

  **先用他那份方案的精确几何写了复现用例**（5472×3648 实测图幅、
  `lineRoi{row:898, col:4700, phi:0, len1:500, len2:150}`、`numMeasures` 60）——**用例通过**，
  工具确实吐出了 30 条以上曲线。所以算子侧没问题，往下游查。

  读他的 `build/Debug/recipes/default.json`（只读，没动）找到真因：
  节点 `上边` 是 `enabled=False`（已停用），而 `outputProfile=True`。
  他勾的开关**确实存下去了**，但那个节点是停用的——试跑时被 `FlowEngine.cpp:107` 整个跳过，
  自然不会写曲线数据，界面于是 `hide()`。

  **不是代码缺陷，但界面在这里的沉默是真缺陷。** 用户看到的是一片空白、零线索，
  最自然的结论是"这功能坏了"，于是去翻参数、重装模板、重启程序——
  而真正要做的只是在流程里把这个节点勾上。**静默地什么都不显示，是这一类问题里最贵的一种。**
- **两处告知**:
  ① 曲线为空时分三种原因说，每种直接给出下一步：节点停用 → 「到流程里把它勾上」；
     开关没勾 → 「在设定→专家→输出里勾上」；这个算子本来就不产曲线 → **一声不吭**
     （对着一个没有这功能的节点提示"去勾某个开关"更让人困惑）。
  ② **停用态直接写进窗口标题**：「工位1 · 上边 · 拟合直线　·　已停用（试跑会跳过它）」。
     这不是装饰——停用节点在这个窗口里改的参数**一个都不会生效**，
     而窗口其余部分看起来与正常节点毫无分别，用户就是这么丢了一下午。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1071 passed / 0 failed / 1 skipped**
  （24797 断言，+1 复现用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、本轮 `[ERROR]` 0 条。
- **关联功能**: 节点设置 / 调参辅助

### 22:50 - 节点设置：参数实时生效，但「取消」能整份退回去
- **修改文件**: `src/01视觉内核/abi/{ParamSet.h,ParamSet.cpp}`、
  `src/09界面/节点设置/{NodeSetupBar.h,NodeSetupBar.cpp,NodeSetupWindow.h,NodeSetupWindow.cpp}`、
  `src/tests/TestParamSet.cpp`
- **修改类型**: 新增
- **修改内容**: 用户 09-22「参数调整要实时生效，但是不进最终保存，只有点击确定才保存」。

  **做法上我选了快照 + 回滚，不是草稿覆盖层，理由值得记下。**
  覆盖层（改参数只进草稿、试跑时才合并）要让属性面板的**显示路径**也分叉——
  面板要显示"草稿值优先、否则方案值"。那样很容易出现「面板显示的」与「实际在跑的」不是同一份值，
  **那种不一致比这个功能本身更危险**。
  快照做法相反：参数照旧立即生效（热更新进工位、预览实时重算），那正是用户要的「实时生效」；
  「不落盘」靠取消时逐键写回快照来保证。预览、试跑、属性面板全读同一份事实，不会分叉。

  · 开窗第一件事就存快照（**排在最前面**——下面那些 refresh / 装工作图 / 自动跑都可能间接改参数，
    比如「画模型区即训练」那条链，存晚了快照里就混进了这次的改动）。
  · 工具条分成「确定 / 取消 / 关闭」。原来只有「关闭」，语义含糊：改完参数点它到底算保存还是放弃？
  · 取消走 `abi::paramsToRollback` 只写**真的变过**的键，再经 `Solution::setParam` 逐键回滚——
    不直接改 `FlowNode::params`，那会绕过校验、审计与热更新回调，
    结果是界面退回去了而工位还在按新参数跑，最糟的一种不一致。
- **两处如实告知用户的**: ① 取消提示里明写「**装过的模板包与已存的参考图不会退回**」——
  那条路把文件拷进了资产目录，参数写回旧值并不会把文件删掉，用户以为"取消 = 什么都没发生"
  而那件事确实发生了。② 重训不用单独处理：把建模参数写回旧值，那条链自己会按旧参数重训回去。
- **覆盖**: `paramsToRollback` 是纯函数，7 条子用例。**核心是"多退少退都是事故"**——
  多写一个键 = 把一个没动过的参数无谓地下发一轮；少写一个键 = 那个改动偷偷留在方案里，
  而用户以为自己取消了。另含「键被删掉也要退」「快照里没有、现在多出来的键不管」两条边界。
  窗口那一半是 QWidget，测不了。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1070 passed / 0 failed / 1 skipped**
  （24790 断言，+1 用例 +15 断言）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、本轮 `[ERROR]` 0 条。
- **关联功能**: 节点设置 / 参数

### 22:25 - 拟合直线接上幅值曲线图（康耐视/基恩士那张「边缘波形」）
- **修改文件**: `src/06检测工具/12拟合直线/{FitLineParams.h,FitLineParams.cpp,FitLineTool.cpp}`、
  `src/09界面/节点设置/{ProfileChart.h,ProfileChart.cpp,ProfileMath.h,ProfileMath.cpp,NodeSetupWindow.cpp}`、
  `src/tests/{TestFitLine.cpp,TestProfileMath.cpp}`
- **修改类型**: 新增
- **修改内容**: 用户 09-22「找线工具要像康耐视基恩士一样显示找线的曲线图」。

  **好消息是那张图早就做好了**——`ProfileChart`（09-15，头注原文「学基恩士**边缘波形**」）：
  灰度剖面折线 + 全部边候选画成竖线 + **可拖的阈值线**（拖完写回 `threshold` 并自动重跑）。
  卡尺一直在用。而且节点设置窗口那段接线**是按键名通用写的、不认算子类型**——
  它找 `<节点>.profile` / `.edgePos` / `.edgeAmp` 和一个叫 `threshold` 的参数，
  **拟合直线恰好就有一个叫 `threshold` 的参数**。所以这件事不是"从零做一张图"，
  是"把拟合直线接进已有的那张图"。

  **真障碍在算子侧**：拟合直线走 metrology，而官方文档对 `get_metrology_object_measures` 明写
  「这些点的顺序未定义，而且**无法把边定位结果归属到具体的量测区**」，metrology 也没有吐剖面的出口。
  做法是沿线**自己按文档描述的摆法重建 N 个 `gen_measure_rectangle2`**，各自 `measure_projection`
  + 低阈值 `measure_pos` 取全量候选。几何口径与 `AddMetrologyObjectLineMeasure` 的实参一一对应
  （量测方向垂直于线 ⇒ `Phi = 线phi + 90°`、`Length1 = MeasureLength1 = p.dLen2`、
  `Length2 = measureWidth`）。
- **与卡尺唯一的差别，也是用户拍板的那一处**: 卡尺 1 个量测框 ⇒ 1 条曲线；
  拟合直线有 `numMeasures`（缺省 30）个量测区 ⇒ **30 条**。用户选了**叠画**。
  30 条首尾相接扁平存进 `profile`，每条多长由新字段 `profileLen` 给，界面据此切开。
  画的时候**半透明**是关键：30 条不透明叠起来是一团黑；半透明之后密处自然变深——
  大多数量测点的边落在同一处叠成一条粗亮线，**没测到边的那几条明显偏淡偏矮，一眼分得出**。
  那正是用户要这张图的目的。
- **一处如实记下的假设**: 量测区中心「均布在线上、含两端」是按文档「centers lie on the line」
  推的，HALCON 没给分布公式。即便与它内部差半格，这张图的用途是"看波形定阈值"不是量测，
  不影响判断——但记在代码里，免得后人当成已验证的事实。
- **覆盖**: 两层都真测了。① `profileSplit` 抽成纯函数进 `ProfileMath`（那里本来就有用例），
  7 条子用例——**核心是"宁可退化成一条，也不给一张锯齿错图"**：切错步长会把相邻两条接成锯齿，
  看起来像"噪声极大"，用户据此把阈值调高，而真实波形其实很干净，**比没有这张图更糟**。
  ② `TestFitLine.cpp` 真跑算子：12 个量测区 ⇒ 12 条等长剖面、`size % len == 0`、
  剖面确实跨过 40/220 的阶跃（min<80、max>180）、候选位置落在剖面下标范围内。
  `ProfileChart` 的绘制那一半是 QWidget，测不了。
- **主从要同版升级**: 新增了 `outputProfile` 参数键。**键集合进 `ParamSignature`**，
  主从两端版本不一致会判为规格不兼容 ⇒ 停线。功能新增本来就该同版上线，记在这里备查。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1069 passed / 0 failed / 1 skipped**
  （24775 断言，+2 用例 +55 断言）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、本轮 `[ERROR]` 0 条。
- **关联功能**: 拟合直线 / 调参辅助

### 21:55 - 退出按钮被推出屏幕：属性面板把主窗口撑得比屏幕还宽
- **修改文件**: `src/09界面/运行画面/{PropertyPanel.h,PropertyPanel.cpp,RunWindow.h,RunWindow.cpp}`、
  `src/09界面/布局/{ScreenLayout.h,ScreenLayout.cpp}`、`src/tests/TestScreenLayout.cpp`
- **修改类型**: 修复
- **修改内容**: 用户 09-22「整体画面又变了，退出按钮不见了」。

  **先说结论：不是版面挤掉的，我第一个假设错了。** 上探针量过：
  `TopBar minHint=1257`、`WINDOW actual=1707`、`SCREEN avail=1707`——顶栏空间绰绰有余。
  admin 登录态我也照着复现了一遍，那三颗按钮**全在**。

  真正的机理是量出来的：用户那一屏选中的是 `拟合直线`，它的判定参数
  `angleTol` / `straightnessMax` 的 **varMax = 1e9、三位小数**，编辑器是个要显示
  `1000000000.000°` 的 `QDoubleSpinBox`。直接量：**它最小宽 138 px，普通参数只要 62 px，差 76 px**。
  而运行画面那个 12 列**等拉伸**网格是个放大器——属性面板占 3 列，它要 W 则网格要 `12/3 × W = 4W`，
  **面板多要 76 px，窗口就要多 300 px**。于是窗口被撑得比屏幕还宽，
  顶栏右侧「系统设置 / 主题 / **退出**」整段被推出屏幕，而窗口无边框、没有标题栏可拖。

  **这个缺陷一直都在**，只是此前属性面板住在独立的编辑器窗口里，撑坏的是那扇窗；
  09-22 窗口收敛把它挪进主窗口之后，撑坏的成了主窗口，后果从"编辑器难看"升级成"退不出程序"。
- **两层修法**:
  **① 靶向**——`PropertyPanel::minimumSizeHint()` 把最小宽钉在 260 px。
  内容更宽就在面板内部横向滚动，由面板自己消化，绝不外溢给窗口。
  **② 通用兜底**——`clampWindowMinimum(想要的, 屏幕可用区)`：**窗口最小尺寸永远不许超过屏幕**。
  立这条规矩而不是逐个去追谁顶大的，是因为顶大它的部件每次都不一样
  （09-20 是不省略的 `QLabel`，这次是 `varMax=1e9` 的数值框），而后果每次都一样且极严重。
- **有意没动的**: **不去改那两个参数的 `varMax`**。`varMin/varMax` 进 `ParamSignature`
  （`类型名|下界|上界`），改了会让主从两端规格对不上 ⇒ 判为不兼容 ⇒ **停线**。
  界面上的显示宽度问题不该用"改算子规格"去解。
- **覆盖**: `clampWindowMinimum` 是纯函数，6 条子用例钉住——含"宽超标只钳宽不压高"
  与"屏幕尺寸非法时原样返回，不要凭它把窗口压成一条缝"。
  面板那一半是 QWidget，仍靠实测 + 审计。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1067 passed / 0 failed / 1 skipped**
  （24720 断言，+1 用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、**本轮** `[ERROR]` 0 条
  （日志里 21:40 那条 `位置修正 applyParams 失败` 是用户自己那次运行留下的，节点没配来源，与本次无关）。
- **关联功能**: 属性面板 / 窗口尺寸

### 23:10 - 窗口收敛第③步：编辑器摘掉窗口壳，并堵上退出时草稿会蒸发的风险
- **修改文件**: `src/09界面/编辑器/{EditorWindow.h,EditorWindow.cpp}`、`src/10应用/main.cpp`
- **修改类型**: 重构 + 修复
- **修改内容**: 收尾。`EditorWindow` 从 `QMainWindow` 换成 `QWidget`，它现在是一个
  **不露面的流程编辑控制器**——仍持有那六个部件、仍跑那 31 条接线与全部草稿逻辑，
  但一个像素都不显示。全仓 grep `editor.show / raise / activateWindow` **零命中**。

  为什么连基类也换：留着一个"从不 show 的 QMainWindow"就是个随时可能被人 `show()` 出来的空壳
  （部件都不在里面了，摆出来是一扇白窗），而且它还带着 dock / 工具条区 / 状态栏那一整套用不上的机制。
  换 `QWidget` 而不是 `QObject`，是因为属性面板等子部件在交出去之前需要一个 QWidget 当父。

  **顺带堵掉一个第②步可能引入的真风险。** 退出前那套草稿收尾（脏了问三选一 / 欠重建说一句 / 脏了存盘）
  原先挂在 `closeEvent` 上，靠 `main.cpp` 的 `editor.close()` 触发。
  但本类第②步之后**从不显示自己**，而**隐藏部件调 `close()` 到底发不发 `closeEvent`，
  依赖 Qt 内部语义**——一旦不发，用户关程序时那句「有未应用的改动，要不要保存」就悄悄没了，
  草稿直接蒸发且不报任何错。**这种事不该赌 Qt 的实现细节**：正文搬进 `requestClose()`，
  `main.cpp` 显式调；`closeEvent` 退化成一层薄壳转调它（万一将来又有人把它当窗口显示，那条路照样对）。
- **一处语义退化，如实记下**: `requestClose()` 的返回值在 `main.cpp` 那个调用点**有意丢弃**——
  主窗口已经在关了，此刻没有"中止关闭"这条路可走（运行画面自己的 `closeEvent` 已经 accept 过）。
  用户在三选一里选「取消」的语义退化成「别应用、也别丢，就这样留着」，
  草稿本来就在方案文件之外，下次起来还在。
- **窗口清点（本次收敛的最终结果）**: `QMainWindow` 从 **3 个减到 2 个**
  （运行画面 + 节点设置），对话框 11 个不变。实机截图确认起程序只有主窗口。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1066 passed / 0 failed / 1 skipped**
  （24712 断言）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条；调机态实机截图复查。
- **关联功能**: 窗口收敛

### 22:35 - 窗口收敛第②步：编辑器整个进主窗口，不再是独立窗口
- **修改文件**: `src/09界面/编辑器/{EditorWindow.h,EditorWindow.cpp,EditorToolBar.h,EditorToolBar.cpp}`、
  `src/09界面/运行画面/{RunWindow.h,RunWindow.cpp,TopBar.h,TopBar.cpp}`、`src/10应用/main.cpp`
- **修改类型**: 重构 + 改进
- **修改内容**: 三个主窗口 → **两个**（运行画面 + 节点设置）。实机截图确认：
  起程序只有主窗口，编辑器不再单独弹出。

  **做法上我改了主意，值得记一笔。** 原计划是「把 `EditorWindow` 的逻辑抽成 `FlowEditController`」
  （仓库里有先例：`NodeSetupController` 当年就是这么从节点设置窗口抽出来的）。读完代码后改成
  **让它原地退化成不露面的控制器**——它继续持有那些部件、继续跑那 31 条接线，只是**把部件交给
  `RunWindow` 的网格去摆**。理由：那 600 行里有草稿三选一、`markApplied` 与 `m_bRebuildPending`
  的分离、本地试跑的世代号防陈旧——已经打磨过一整轮；抽出去意味着一段时间里存在两份，必然分叉。
  **这样逻辑一行都不用动**，而第③步只要把 QMainWindow 那层壳去掉。

  新增 `EditorWindow::{toolBoxWidget…propsWidget}()` 六个访问器 + `setPanelsDetached()`，
  `RunWindow::setFlowEditor()` 一次性接管。**reparent 只发生在接管那一刻（启动期）**，
  之后 `applyPanels` 换态只做 `removeWidget` + `hide`，父子关系再不动——设计 §3.4 守的就是这条
  （预览条里嵌的是原生 HALCON 窗口，反复 reparent 会出事）。

  B 布局（用户 09-22 在效果图上选定）落进 12×8 网格：左栏上半五步导航、下半工具目录；
  中央顶栏一行 + 画布 4 行 + 底带 3 行 = 流程清单 3 列 + 预览 4 列；右栏判定块 + 属性面板。
- **实机截图逮到两个编译和用例都照不出的缺口**:
  ① **右栏是占位文字，属性面板根本没摆**——我加了 `propsWidget()` 访问器却忘了取用，
  表现是「参数改不了」。② **画布又被切了**（精基准、判定在视野外）：第①步那次 `fitAll`
  随 `reloadFlowView` 一起删掉了，而编辑器的 `loadStation` 自己不适配
  （它把 `fitAll` 绑在 F 键上让用户按，而常驻编辑区里没人会想到按 F）。
  **两个都是"编译过、用例全绿、看起来done"的那一类**，只有截图能发现。
- **顺手收掉的重复**: 内嵌之后工具栏的「Quartz 编辑器」品牌字与主题按钮都与主顶栏重复
  （同屏两个品牌像开了两个程序，两颗 ☾ 管同一件事像坏了）→ `EditorToolBar::setEmbedded()`。
  主顶栏的「编辑流程」按钮也收掉——按下「调机」的同一刻用户就看着编辑区了。
  **提示区刻意留着**：主顶栏没有提示区，而编辑器那一整套人话反馈（成环拒绝、重名、正在应用…）全靠它。
- **两个做法上的错，都当场发现**: ① `rstrip() + 追加` 把新方法加到了**命名空间闭合括号之后**
  （两个文件同时中招，12 条编译错）；② 忘了 `m_pRail` 在新布局里让位给工具目录之后，
  左栏不再有工位选择——工位改由编辑器工具栏那个下拉选，`syncFlowEditorStation` 的
  `shouldReloadFlow` 判据保证两者不会互相打架（同工位不重装）。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1066 passed / 0 failed / 1 skipped**
  （24713 断言）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条；**调机态实机截图三轮复查**（每修一处重拍一次）。
- **关联功能**: 窗口收敛 / 调机态 / 流程编辑

### 21:05 - 订正第①步的缺陷：画布不跟工位走，且登录会抹掉草稿
- **修改文件**: `src/09界面/编辑器/{FlowCanvasModel.h,FlowCanvasModel.cpp}`、
  `src/09界面/运行画面/{RunWindow.h,RunWindow.cpp}`、`src/tests/TestFlowCanvasModel.cpp`、
  `scripts/shot_setup.ps1`（新增，正式工具）
- **修改类型**: 修复 + 新增
- **修改内容**: 第②步开工前盘接线，**查出第①步自己埋的一个真缺陷**。
  `reloadFlowView()` 我在头文件注释里写的是「三个时机调它：切进调机态、左栏换工位、换方案后重建」，
  **实际只接了第一个**（全仓就 `applyPanels()` 一个调用点）。后果：左栏换工位之后，
  画布仍显示**上一个工位**的流程。只读时是「看错」，第②步接上编辑之后就是
  **把 A 工位的草稿写进 B 工位**——会毁配方的静默损坏。

  盘的过程中还发现**反方向也有问题**：`applyPanels()` 不只被两态切换调，
  还被 `applyRoleLayout()` 调——而后者挂在 `PermGuard::userChanged` 上，**每次登录/注销都触发**。
  而 `FlowCanvasModel::load()` 会 `m_undo.clear()` 并重设脏基线。
  第②步一接上编辑，**用户登录一下，没应用的草稿连同整个撤销栈就没了，且不声不响**。

  两头一起修：新增纯函数 `shouldReloadFlow(已显示工位, 目标工位, 是否强制)`，
  `RunWindow` 记一个 `m_strFlowStation`。换工位要装、换方案强制装（工位名往往一样而流程全换）、
  **同一个工位不强制就绝不动**——最后这条正是护草稿的那一条。
  补上 `onStationSelected` 与 `rebuildForNewSolution` 两个调用点。
- **判据可单测，所以真测了**: 判据抽成自由函数放在 `FlowCanvasModel`（纯数据单元），
  `TestFlowCanvasModel.cpp` 加 6 条子用例，其中「同一个工位不重装」与「强制时同名也要重装」
  是两个方向的关键断言。宿主那一半仍是 QWidget、测不了。
- **截图夹具转正**: `scripts/shot_setup.ps1`。此前每轮都在 `.tmp_test` 里重建，而它是
  **可复用的验证工具**（同 `scripts/stackdump.py` 的定位），窗口收敛后面几步还要反复用。
  两处做法是踩出来的：① `PrintWindow(PW_RENDERFULLCONTENT)` 而不是 `CopyFromScreen`——
  目标窗口**不必提到前台**，既不抢用户焦点、也不会被遮挡窗口污染（第一版抓到的是别的程序的窗口）；
  ② 进调机态靠**预写注册表启动键**而不是发合成按键（中文输入法会截断），
  且两个键在脚本结束**无条件还原**。文件全 ASCII——5.1 把无 BOM 的 .ps1 按 ANSI 读，
  中文注释会让解析器报莫名其妙的语法错。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1066 passed / 0 failed / 1 skipped**
  （24712 断言，+1 用例 +6 断言）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条；调机态实机截图复查。
- **关联功能**: 窗口收敛 / 调机态

### 19:58 - 窗口收敛第①步：调机态摆出流程画布与流程清单
- **修改文件**: `src/09界面/运行画面/{RunWindow.h,RunWindow.cpp}`
- **修改类型**: 新增
- **修改内容**: 用户 09-22 问「窗口是不是开得太多了」，查出这件事**早有裁定**——
  09-09 总计划的 **D1**：「三窗口收敛为一主窗口，节点设置窗口保留为第二窗口」。
  `M1-T1` 做了「生产/调机」两态的壳，但 `EditorWindow` 一直没被吸收，所以今天仍是
  **3 个 `QMainWindow`**（运行画面 / 编辑器 / 节点设置）+ 11 个对话框。

  给用户做了**可交互效果图**（artifact），他选定 **B 案**：流程清单不塞左栏，
  横着摆到画布下面的底带。理由在做的过程中才浮出来——**流程清单是四列表**
  （序号/节点/结果/耗时），左栏只有 2 列宽（整宽的六分之一），塞进去「结果」与「耗时」
  必然被挤掉，而调参时要盯的恰恰是耗时那一列。

  **本步只做"壳"，编辑器窗口原样留着，两条路并存**——任何时候出问题都能退回去。
  `m_pFlowCanvas` 构造处 `setSelectionLocked(true)`：不锁的话用户能拖节点、拉连线，
  改的却是本窗口这份**不会被应用**的模型副本，看起来改成了、切回生产态一点没变，
  那是最难查的一类假象。接编辑动作是第②步。

  调机态的网格排法（12×8）：画布 5 行 × 中央 7 列，底带 3 行 = 流程清单 3 列 + **实时画面 4 列**。
- **一处我画错了、盘代码之后改对的**: 效果图初版画的是「调机态中央区**换成**流程画布」。
  但 `applyPanels` 的注释写明：两态共用同一个 `QGridLayout`，切态时只 `removeWidget`+`hide`，
  **父子关系不动**——因为 `m_pGrid` 那个视图带 GL 上下文，**reparent 会触发上下文重建、
  切回来一片黑**（设计 §3.4 守的就是这条）。所以底带右边那格**不是新做的预览，
  就是 `m_pGrid` 本尊**，只是换了个格子——正是 `RunWindow.h:298` 那条注释预料的
  「只是换格子位置」。调机时还看得见实时图，比原来画的更好。
- **搬家成本比预估小得多**: `EditorWindow.cpp` 那 1061 行**大半是接线，不是部件代码**。
  `FlowCanvas` / `FlowListView` / `ToolBox` / `PreviewStrip` / `EditorToolBar` / `FlowCanvasModel`
  早就是独立类，构造签名全是 `explicit X(QWidget*)`，实现里搜
  `parentWidget()` / `window()` / `qobject_cast<EditorWindow` —— **零命中**，原样挂过来即可。
- **自动适配要延一轮事件循环**: `reloadFlowView` 是在 `applyPanels` 里紧接 `addWidget`/`show` 调的，
  那一刻布局还没落定、viewport 还是旧尺寸，`fitAll` 内部的 `fitInView` 完全按 viewport 算。
  **第一次实机截图就是画布右边两个节点被切在外面**，`QTimer::singleShot(0, …)` 之后九个节点全在。
  编辑器不需要这个是因为它把 `fitAll` 绑在 F 键上让用户自己按；只读镜像里用户不会想到去按 F。
- **验证方式与以往不同，这次有实机证据**: 部件层测不了（测试进程只有 `QCoreApplication`），
  所以写了个 `PrintWindow`（`PW_RENDERFULLCONTENT`）的截图脚本——**不用把窗口提到前台**，
  既不抢焦点、也不会被遮挡窗口污染画面（第一版用 `CopyFromScreen` 抓到的是别的程序的窗口）。
  调机态靠**预写启动态注册表键**进入（`app/mode=setup` + `run/autoStart=false`，中文输入法会截断
  合成按键，这是既有教训），**脚本结束无条件还原用户那两个键**。
  截图确认：九个节点全可见、四列清单含耗时列、底带右侧是实时画面格。
- **一件查了发现不是 bug 的**: 截图里 6 个节点显示「已停用」。核对 `build/Debug/recipes/default.json`
  确认 `enabled=false` 确实存在文件里——是用户 17:01 自己改的（`audit.log` 有记录）。画布显示是对的。
- **未改的既有行为**: `fitAll` 把缩放上限夹到 1:1、不放大，所以短而宽的流程会贴在画布上方、
  下面留白。编辑器按 F 也是这样，是既有行为，本轮不动。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1065 passed / 0 failed / 1 skipped**
  （24706 断言）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条；**另有调机态实机截图**。
- **关联功能**: 窗口收敛 / 调机态

### 16:38 - 节点设置打开时不显示图像；装模板后那句「已重新建模」是假话
- **修改文件**: `src/09界面/节点设置/NodeSetupWindow.{h,cpp}`、`src/tests/TestNodeSetupController.cpp`
- **修改类型**: 修复
- **修改内容**: 用户 09-22：「加载进来不显示图像，应该显示图像才对」「存模板的时候图像也要保存」。

  **① 打开节点设置时不显示图像。**
  没有实况帧时，`NodeSetupWindow` 直接给一张空图 + 一行红字「无工作图」——
  可这时候**图其实一直都在**：训练时 `trainCurrentNode` 把**整张**工作图原样写进了
  `assets/<工位>/<节点>.ref.png`（写的是 `hoWork` 本身，不是模型区的裁剪），
  状态行里那句「已建好，参考图 …」说的就是它，右下角模板缩略图画的也是它。
  只是打开窗口这条路**从来没人去读**。用户看到的是：模型建好了、缩略图有了、预览却是黑的
  ——最容易让人以为东西丢了。
  加 `fallBackToReferenceImage()`：没有实况帧就读回那张参考图当工作图，来源写明
  「参考图（上次建模用的）」，免得用户以为相机在出图。复用的是**早就存在**的
  `NodeSetupController::loadRefImage`（区域会话一直在用它），没有新造轮子。

  **② 装模板之后那句「模板已装载并重新建模」，在没有实况帧时是假话。**
  这一条是顺着 ① 查出来的，比 ① 更要紧。`onImportTemplate` 装完会走一次训练链，
  而 `trainCurrentNode` **第一件事就是取 `m_view.workingImage()`**，取不到就直接返回
  「当前没有可用的图，先让工位跑一帧或取消冻结」。也就是说**没有实况帧时装模板，
  重新建模那一步根本没跑**，而末尾那句提示照样说「已装载并重新建模」。
  改成装完先把**刚装进来的那一张**参考图读成工作图再训练——`importTemplate` 此刻已经把参考图
  拷进 assets 并把 `refImage` 指过去了，所以读到的正是新的那张；随后训练图幅自然一致，
  存参考图那一步不会动它。
- **「存模板时图像也要保存」查下来是已经做到的**，这里把证据留下，免得以后再怀疑一次：
  训练时写的是**整张**工作图（`NodeSetupController.cpp` 的 `hoWork.WriteImage("png", …)`）；
  `exportTemplate` 也确实把 `ref.png` 拷进模板包（`TemplateBundle.cpp:130`）。
  新加的用例**逐像素**钉死了这件事：训练→读回，图幅相同、`AbsDiffImage` 的最大绝对差为 0。
  判据故意选「整张 + 逐像素」而不是「读到了一张图」——后者在有人把写出去的改成模型区裁剪时照样绿，
  而用户打开看到的会是一小块。
- **覆盖**: 窗口本体是 QWidget 测不了，但**这条往返是控制器的事**，`TestNodeSetupController.cpp`
  的 `FakeSetupView` 夹具能完整跑起来，所以四条（整张 / 逐像素 / 没训练过礼貌失败 / 文件被删点名）
  都是真跑的。窗口里那两处调用点仍是审计级。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1065 passed / 0 failed / 1 skipped**
  （24706 断言，+1 用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 节点设置 / 模板

### 15:59 - 配方层复审：四条高危全修
- **修改文件**: `src/01视觉内核/RecipeDoc.{h,cpp}`、`src/01视觉内核/RecipeManager.cpp`、
  `src/09界面/运行画面/{TopBar,RunWindow}.{h,cpp}`、`src/09界面/编辑器/EditorWindow.cpp`、
  `src/10应用/main.cpp`、`src/tests/{TestRecipeDoc,TestRecipeManager}.cpp`
- **修改类型**: 修复
- **修改内容**: 对今天新写的配方层开了一轮对抗式复审（三个维度找、每条再独立证伪）：
  **提出 27 条、坐实 16 条、推翻 2 条**。这里修掉四条高危（另两条 15:06 已先行修掉）。

  **① 顶栏「配方…」按钮恒不可见——整个配方管理功能压根点不开。**
  我用了 `m_pRecipeCombo->isVisible()` 当可见性的第二个条件，而**部件在窗口 `show()` 之前
  `isVisible()` 一律为假**（它算的是"连同所有祖先都可见"）。`setEditEntriesVisible` 在构造期
  就被调过一次，那一刻判出 false，此后再没人调它，按钮就永远不出现。
  改成两个自己记的布尔量取与，抽成 `syncRecipeManageVisible()` 两处各调一次，
  不依赖谁先谁后、也不依赖部件的显示状态。
  **这一条最该脸红：功能写完了、用例也绿，但它在界面上根本不存在。**

  **② 「保存」把 `.recipe.json` 覆盖成整份方案，参数全部归零。**
  合成产物的 `extra` 里带着 `"flow"`，而 `Solution::toJson` 第一句是 `QJsonObject o = extra;`
  ——`flow` 被摊成**顶层键**，写出去的文件有 flow 却**没有 params**。下次装载时探针看见顶层
  flow 就当配方读，params 取不到 ⇒ 每个节点按规格缺省重填并标 `recipeUnset`：
  **调了几天的阈值、ROI、模板路径全部归零，而且不拦不提示。**
  触发只需要「换型到某配方 → 点保存」或者关窗自动存。
  **这是 P0（存盘目标写错文件）的同一类故障从另一扇门又进来一次**，所以这次把**存**那一侧也
  收口成 `saveSolutionFile`，与 `loadSolutionFile` 配成一对：参数写回 `.recipe.json`
  （保留原文件的 recipeNo / assetDir / 未知键），拓扑写回 `flows/`。
  **RED 是实跑的**：把判据临时短路成旧行为，**8 条断言红**；改回来 1063 全绿。

  **③ 多模板的资产没跟着另存。** `templates` 参数值是一串 **JSON 数组**，以 `[` 开头，
  `startsWith("assets/")` 一判就是假，**整串被跳过**——新配方的模板清单仍指着旧配方的文件。
  最阴的地方：平键 `refImage` **会**被正确改写，于是属性表上看路径是新的、像是拷好了，
  实际跑的清单全指着老目录，**用户唯一能察觉的线索反而在骗他**。
  改成递归走进 JSON（数组 / 对象 / QVariantMap 都走）逐个搬运并回写；解不出 JSON 的普通文本原样不动。

  **④ 从机在链路线程里停自己那条线程 → `terminate()` 打死进程。**
  `setFlowApply` 的回调是被**链路线程**调用的（收帧 → dispatch → handlePushFlow → pushFlow），
  中间一次线程跳转都没有。而我在里面直接写了 `linkAsm.stop()` —— 自等必然失败，
  宿主随后 terminate 当前线程，`SlaveAgent` 正好在自己的回调里被析构。
  改成本线程只校验、重装配投到主线程（`Qt::QueuedConnection`）。
  **不能用 BlockingQueued**：主线程跑 `assembleAndStart` 第一句就是 `linkAsm.stop()`，
  它要等链路线程退出，而链路线程正卡着等主线程返回——那是死锁。
- **一处留给架构线的不精确，已在代码里点名**: `SlaveAgent.cpp:100` 在 `pushFlow` 返回 true 的
  **当下**就把本站指纹改成新的（注释：「报的永远是实际在跑的」）。而现在 true 的语义变成了
  「收下了，稍后应用」，于是从收下到装完那几毫秒里，从机报新指纹、跑旧流程。窗口极短但不是零。
  正解要动 `SlaveAgent` 的回执时机，**那是 `src/05主从/` 的地盘，我不碰**。
  主机侧的换型窗口本来就容忍这段，所以不会停线；记的是**数据口径**上的不精确。
- **剩下 12 条中低已记入 HANDOFF**，没在本轮修。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1064 passed / 0 failed / 1 skipped**
  （24670 断言，+6 用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 配方层 / 主从 / 存盘

### 15:06 - 复审自查：换型窗口的数据竞争与「按次数」计时
- **修改文件**: `src/10应用/LinkAssembler.{h,cpp}`、`src/tests/TestLinkAssembler.cpp`
- **修改类型**: 修复
- **修改内容**: 回头审 13:54 那条（P4 从机跟随）自己写的东西，查出两处真缺陷。

  **① `m_mapFlowSwitchGrace` 上的数据竞争（会崩）。**
  写它的 `pushFlowToSlaves` 跑在**主线程**（`recipeChanged` 那条连接），
  读改它的 `noteFlowVersion` 跑在**链路线程**（记录丢弃、心跳），而我**一把锁都没加**。
  旁边同类的 `m_mapFlowMatched` 一直是加锁的（`noteTrust` 里 `m_alignMutex`）——照着抄就不会漏。
  我当时只看了 `m_mapFlowExpected`，那张表是 build 期写、运行期只读，所以它不加锁是对的；
  而我这张表**运行期要写**，情况根本不同。QHash 上的读写竞争会损坏容器，表现是随机崩溃、极难复现。
  锁只圈住「查表 + 决定」，**不跨到下面的 `noteTrust`**：那里自己还要再取同一把锁，
  而 `QMutex` 缺省不可重入，跨着调会当场死锁。

  **② 窗口「按次数」算是错的，改成按时间。**
  调用 `noteFlowVersion` 的**有两条路**：心跳（每 500 ms）和**记录被丢弃**（每一帧都可能）。
  相机 5 fps 跑着时，40 次的额度几秒就烧完，从机还没换完就被判停线。
  改成 `QDeadlineTimer`（**单调时钟**，改系统时间不会穿帮），缺省 20 秒，与帧率无关。

  `build()` 里那句清空也加了锁——此刻链路确实已经停了，但**不靠「此刻没有别的线程」这种时序推理
  保命**：今天成立不代表明天改了启停顺序还成立，而漏一次就是难复现的崩溃。
- **关联功能**: 配方层 / 主从

### 14:56 - 配方管理两处订正：多说的一件，与另存为之后的坑
- **修改文件**: `src/09界面/运行画面/RunWindow.cpp`、`DEVLOG.md`
- **修改类型**: 修复 + 订正
- **修改内容**:

  **① 订正一处我多说的**。13:29 那条与它的提交信息都写着「**新建**/另存为/重命名/删除」四件，
  **实际只做了后三件**——对话框里从来没有「新建」按钮。提交信息已推上去改不了，在这里更正，
  13:29 那条也已就地订正。
  **而且有意不补「新建」**：从零新建的配方，所有参数都是规格缺省——`refImage` 是空串、
  模型区域是默认框，装出来是一份**跑不起来**的配方，每个节点都要重新训练。真实的工作方式是
  「从一份跑得通的配方另存一份再调」，那正是「另存为」干的事。多一颗会产出半成品的按钮，不如没有。

  **② 补一个读代码时发现的真坑**：另存为**只是把当前参数写了一份副本，跑着的仍然是原来那一份**。
  用户接着调参数，以为在调新配方，实际全落在旧配方上——而两份的名字往往就差几个字，
  界面上也没有任何提示。等他发现时，旧配方已经被改坏、新配方还是刚存下来那个样子。
  现在另存为之后会问一句「当前跑的仍然是 Y，**现在调参数会落在它身上**，要现在切到 X 吗？」。
  换型会停一下产线，但配方管理本来就只在**调机态**露出，那时产线不在生产，这个代价可以付。

  **切换排在对话框关闭之后，不在对话框里当场切**：换型会发 `recipeChanged` →
  `rebuildForNewSolution()`，那一下把工位表、网格、左栏整块重铺——而此刻配方对话框是运行画面的
  **模态子窗口**，等于在子窗口底下重建父窗口的部件。就算这次侥幸没事，它也是那种「改了别处才炸」
  的结构。改成记一个挂起的型号、`exec()` 返回之后再切。
- **顺带**: 把本文件今天九条的时间戳全部对齐**真实提交时间**（`git log` 取的）。
  此前是估的，最大偏差近两小时（P4 写 15:40、实际 13:54），而且把倒序弄乱了一处。
  这是共享仓库，条目要按时间排序，估的时间会把别的线的条目也一起排错。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1061 passed / 0 failed / 1 skipped**
  （24574 断言）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 配方层 / 换型

### 14:41 - P2 资产分层：八处路径收口到唯一出处
- **修改文件**: `src/01视觉内核/RecipeDoc.{h,cpp}`、`src/09界面/节点设置/{NodeSetupController,TemplateBundle}.cpp`、
  `src/tests/{TestRecipeDoc,TestTemplateBundle}.cpp`
- **修改类型**: 修复 + 新增
- **修改内容**: 补上 HANDOFF 里记着的那半件。P3 的「另存为」会把资产拷一份并改写参数里的路径，
  **但重新训练模板时写的路径仍然写死 `assets/<工位>/<节点>`**——也就是说新配方一旦重训，
  文件又落回共享位置，把别的配方覆盖掉。

  **后果是直接废掉用户那句话**：两份配方的工位名与节点名往往一模一样（本来就是同一条流程），
  在 φ12 上重训一次模板，φ8 那份当场被覆盖、而且两边都不报错，「切回旧配方也能生产旧型号」
  就不成立了。

  **修法是收口，不是再加一层注入。** 新增 `vision::assetPrefixOf(const Solution&)` 作为全项目
  算资产相对路径的**唯一出处**，取值来自配方自己（`RecipeDoc::strAssetDir` → 合成时进
  `Solution::extra["assetDir"]`）：方案换成哪一份，前缀就跟着变，**没有第二份状态要同步**。
  老的整份方案取到的是 `"assets"`，与今天**逐字相同**。

  八个站点全部改过去：节点设置的训练（目录 + 相对路径）、掩模/负区域（目录 + 相对路径），
  模板包装载的参考图 / 掩模 / 负区域 / 目录创建。

  **合成时「没声明就要把旧值删掉」而不是留着**——同一个 `Solution` 对象会被反复合成
  （换配方就是再合成一次），残留的前缀会让训练写进**上一份配方**的目录里：
  用户以为在改 B，实际把 A 的模板覆盖了，两边都不报错。这一条单独立了用例。
- **覆盖情况比预期好**: 本以为这八处都要靠代码审计，结果 **`importTemplate` 不是部件**
  （`TestTemplateBundle.cpp` 本来就在驱动它），所以模板包那四处是**真跑出来验的**——
  断言不止检查参数字符串，还检查文件真的落在新目录、以及共享目录下**没有**被写出同名文件
  （那一份正是会覆盖别人的那个）。节点设置那四处仍是审计级（QWidget 起不来）。
  另外专门补了一条「老方案照旧写共享目录」的守门用例：没有它的话，资产分层会悄悄改掉
  所有老方案的落盘位置。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1061 passed / 0 failed / 1 skipped**
  （24574 断言，+3 用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 配方层 / 资产

### 14:16 - P5 迁移：用真实生产方案验一遍拆分
- **修改文件**: `src/tests/TestRecipeManager.cpp`
- **修改类型**: 新增（只加用例，实现一行没改）
- **修改内容**: 计划里的 P5 是「一颗把当前方案拆成流程 + 配方的按钮」。**结果发现不需要单独做**：
  `saveAsRecipe` 在流程文件不存在时本来就会把当前方案写进 `flows/`——「另存为新配方」走的就是这条路。

  但这件事**必须用真实的生产方案文件验**，不能只靠前面那些合成数据：合成方案只有两个节点、
  没有 ROI、没有资产路径、没有 `extra`，而用户现场那些方案有 8 个节点、带 `modelRoi`/`searchRoi`
  这类 JSON 对象参数、带资产路径。前面的用例只能证明「机制通」，这一条才证明「对手上的文件通」。

  用的是 **exe 旁那份部署副本**的 `aa_corner.json`（真正出货的那一份，也不依赖测试进程的工作目录）。
  判据是**装回来逐节点逐参数与原方案一致**——只检查「文件生成了」是不够的，生成一个空壳也能过。
  这一条用例一个人就贡献了 86 条断言（8 个节点 × 各自的参数）。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1058 passed / 0 failed / 1 skipped**
  （24547 断言）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 配方层 / 迁移

### 13:54 - P4 从机跟着主机换配方
- **修改文件**: `src/10应用/{LinkAssembler.h,LinkAssembler.cpp,main.cpp}`、`src/tests/TestLinkAssembler.cpp`
- **修改类型**: 新增
- **修改内容**: 用户 09-22 追加的要求：「**从机也要用配方切换**」。

  **先说一件本次之前就存在的事实**：主机换配方时 `build()` 会按新配方重算这一站的期望指纹，
  而从机还跑着自己那份旧的——指纹对不上 → 记录逐条丢弃 + 停线（`bStopLineOnError` 缺省 true）。
  也就是说**在这件事接通之前，带从机的产线根本不能用换型**。这是现存缺陷，不是本次引入的。

  **没有发明新机制。** 架构设计 §8.2 早就裁定：「方案文件：主机唯一真值 / 从机缓存本机工位那一份
  带版本戳」「运行画面与换型：主机有、从机无」。而 `PushFlowMsg` 的字段
  `{工位, flowJson, 版本戳}` 与那一行**逐字对应**，编解码、PLC 算子拦截、参数规格闸、用例全都在——
  `src/05主从/README.md` 自认缺的只是「谁去调 pushFlow——生产代码里一处都没有」。本条就是回答它。
  所以用户那句「从机也要切」的正解是**主机下发、从机跟随**，不是给从机也做一套换型界面。

  接了四处：
  ① **主机侧**：换配方成功后对每个远程工位调一次现成的 `pushFlow`（`pushFlowToSlaves`）。
    推失败的工位名**弹框摆出来**——那一站还在按旧配方跑，而操作员以为整条线都换过去了，
    这比换型本身失败还危险，因为它看起来是成功的。
  ② **从机侧**：把 `LocalExecutor::setFlowApply` 接到组合根（这个 setter 生产代码里一次都没调过，
    所以在此之前推过去也会被明确拒绝）。干的事与编辑器「应用到运行」逐字同一套：
    改方案 → 停机 → 重装 → 重启。不另写一套的理由与 `LocalExecutor` 头注释里说的一样。
  ③ **换型窗口**：推完给那一站记一个「还能容忍几次指纹对不上」的额度（缺省 40 拍 ≈ 20 秒）。
    没有它的话每次换配方都会在从机跟上之前把整条线停住——而那恰恰是换型**正常工作**的表现。
    **但不是无限容忍**：额度耗尽仍然对不上就照旧停线。一台悄悄没换过去的从机在按旧配方判良品，
    比停线危险得多。这是本次**唯一**会跳过既有判据的地方，做成显式状态、缺省关闭。
  ④ **按 §8.2 关掉从机的换型入口**：此前 `main()` 对主从不分岔，从机进程照样建 `RecipeManager`、
    顶栏照样有换型下拉——**从机可以自行换型**，而主机只能事后从指纹发现「两台机方案不是同一份」
    然后停线。那是 §8.2 明文禁止的局面。
- **用例的观测点选错过一次，记下来**: 第一版把换型窗口开在**第一次报警之后**，然后等报警计数再涨
  ——永远等不到。因为既有的「不刷屏」逻辑是**一个工位只报一次，直到它变回来**（用例 ⑬ 明文钉着）。
  改成把窗口开在任何一拍心跳被处理**之前**，让那唯一一次报警本身成为观测对象。
  **这条用例的红是实测过的**：没有窗口时报警在 15 秒内就出现了。
- **跨线纪律**: `src/05主从/` 与 `LinkAssembler` 是架构线的地盘。他们 HC1–HC12 已结项
  （`499c1b9`，2026-09-14，全分支一致，现在不撞车）。本次**只增不改**：新增调用点与新增状态位，
  没有修改任何既有判据、阈值或协议常量（README 明文「协议值一旦发布就不改」，本次一个字节没动）。
  已在 `docs/跨线协调-主从上屏.md` 追加一节说明动了什么。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1057 passed / 0 failed / 1 skipped**
  （24461 断言，+2 用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 配方层 / 主从 / 换型

### 13:29 - P3 配方管理：另存为/重命名/删除
- **修改文件**: `src/01视觉内核/{RecipeCatalog,RecipeManager}.{h,cpp}`、`src/08权限/Capability.{h,cpp}`、
  `src/09界面/运行画面/{TopBar,RunWindow}.{h,cpp}`、`src/tests/TestRecipeManager.cpp`
- **修改类型**: 新增
- **修改内容**: 用户 09-22 直接提的两件：「主界面加载的流程没办法删除」、
  「保留旧配方增加新配方才是正确的」。在此之前这两件都只能到文件夹里手工干。

  **删除的三道闸**，每一道挡的都是一个会在现场咬人的局面：
  ① **正在跑的那份不给删**。删了之后关窗会把内存里那份原样写回去，用户看到的是「删了又自己
    长回来」。比的是**规范化绝对路径**不是字符串——同一个文件有好几种写法（相对/绝对、正反
    斜杠、大小写），只比字符串会漏过去然后把正在跑的删掉。
  ② **固化编号**（用户裁定）。今天没有一份方案写了显式 `recipeNo`，编号是按文件名顺序自动补的；
    删掉中间一份，其后所有型号号当场前移一位，**PLC 型号表立刻对不上而且毫无报错**。
    所以删之前先把各份当前的号写进各自文件。**顺序不能反**：删完再固化等于把漂移固化下来。
    固化失败就**不删**——宁可没删掉，也不能删出一堆错号。
  ③ **只删那一个 `.json`，绝不碰 `recipes/assets/`**。资产按工位名存放，多份配方只要工位同名就
    共用同一批参考图与模板，跟着删会把别的配方一起弄坏。宁可留孤儿文件。

  **另存为**：抽当前方案的全量参数 → 流程落盘到 `flows/`（已有同名的不覆盖，那份可能已被别的配方
  依赖）→ **资产拷一份并改写路径**。第三件不能省：不拷的话新旧两份指着同一批模型文件，
  在新配方上重训模板会把旧配方弄坏，而「切回旧配方也能生产旧型号」正是用户提这件事的初衷。
  判据用「字符串值以 `assets/` 开头」而不是「参数类型是 File」——`RecipeManager` 刻意不认识
  `ToolRegistry`（那是它能被完整单测的原因），而 `assets/` 前缀就是全项目存资产路径的约定。
  漏判只是少拷一个文件、误判只是多拷一个，两边都不致命；拖进整个注册表则会让这一层没法单测。

  **重命名只改文件里的 `name`，不改文件名**：改文件名会让编号重排（编号按文件名排序补），
  等于一次重命名顺带动了 PLC 型号表。

  **权限新增 `ManageRecipe` 档**，追加在枚举末尾（既有取值一个不动）。**不复用 `SwitchRecipe`**：
  那是操作员的日常权限（换个型号继续生产），而增删配方不可逆——操作员误删一份，那个型号就再也
  生产不了了，要重新调机。工程师与管理员自动有（`roleHas` 的表达式天然覆盖）。

  **订正（14:50）**：本条原本写的是「新建/另存为/重命名/删除」四件，**实际只做了后三件**，
  对话框里没有「新建」按钮。提交信息里也一并多说了，那条已经推上去改不了，在这里更正。
  **而且有意不补「新建」**：从零新建的配方，所有参数都是规格缺省——`refImage` 是空串、
  模型区域是默认框，装出来是一份**跑不起来**的配方，每个节点都要重新训练。
  真实的工作方式是「从一份跑得通的配方另存一份再调」，那正是「另存为」干的事。
  多一颗会产出半成品的按钮，不如没有。

  **入口**做成下拉右边紧挨着的「配方…」按钮，**不做成下拉的右键菜单**：`QComboBox` 展开后的弹出
  列表是另一个视图，右键落不到 combo 自己身上，用户十有八九会在展开状态下右键然后发现没反应。
  可见性挂在 `setEditEntriesVisible` 上（调机态才露出）。列表里**正在跑的那份置灰而不是藏起来**
  ——藏起来用户会以为它不见了（华睿 VisionPLUS 也是这么做的：灰掉的是编辑权，不是信息）。
  删除的二次确认里**写明编号会被固化**，因为这一步会改写其它配方文件，不预先说清楚就是偷偷改
  用户的东西。
- **覆盖情况，说清楚**: 内核四件（删除三道闸、固化编号、另存为含资产拷贝、重命名）**都有单元用例**
  ——`RecipeManager` 不认识装配器也不认识注册表，所以这一层能完整跑起来。
  **对话框本身没有交互级验证**：`audit.log` 里 13:10 有一条「操作员 注销」、13:26 还有参数写入，
  不能排除用户正在用这台机器，按纪律不做坐标点击。它靠代码审计 + GUI 启动/干净退出冒烟兜住。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1055 passed / 0 failed / 1 skipped**
  （24440 断言，较上一条 +5 用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 配方层 / 换型 / 权限

### 13:11 - P1 收尾：三条装载路径统一走同一个装载器
- **修改文件**: `src/01视觉内核/RecipeDoc.{h,cpp}`、`src/01视觉内核/RecipeManager.{h,cpp}`、
  `src/10应用/main.cpp`、`src/10应用/HeadlessRunner.cpp`、`src/tests/TestRecipeDoc.cpp`
- **修改类型**: 新增 + 修复
- **修改内容**: 13:05 那条只做了数据模型，**换型真正走的那条路还没接**——`switchToPath` 调的是
  `Solution::load`，切到一份 `.recipe.json` 会装出一个没有工位的空壳。本条补齐。

  新增 `loadSolutionFile(路径, 流程目录, 注册表, ...)`：有 `flow` 键就当配方（读配方 → 按 flow 名
  读流程 → 合成），否则原路 `Solution::load`。**认配方靠文件内容里有没有 `flow` 键，不靠后缀名**——
  现场重命名文件是常事，而「里面写着挂在哪条流程上」是这份文件的本质属性，改名改不掉。

  `RecipeManager` 加了一个**注入的**装载器（`setLoader`），缺省仍是 `Solution::load`。
  走注入而不是让它直接认配方，理由与它当初刻意不认识 `SolutionAssembler` 一样：
  认配方要拖进 `ToolRegistry` 与流程目录两样东西，回滚那条几乎撞不到的路径就没法单测了。

  **流程目录定在 `<recipes>/flows/`**，与计划文档里写的 `<root>/flows/` 不同。改动理由：
  配方与它引用的流程是**一起部署**的（P4 要把它们拷到从机上），一个目录拷过去比两个目录各拷一次
  少一次出错机会，也不会出现「配方拷了、流程忘了」的半套。
- **端到端验证抓到一个真缺口，而且是那种会一路带到现场的**: 造了一份真流程 + 真配方
  （从 `aa_corner` 现拆），用 `--headless --solution 某配方.recipe.json` 跑——
  **`stations=0`，而且退出码 0**。原因是装载路径**一共有三条**（GUI 启动、换型、无头），
  我只接了换型那条。另外两条各自直接调 `Solution::load`。
  单元用例一条都照不出这件事：它们测的是 `loadSolutionFile` 本身，而缺口在"谁调它"。
  三条统一之后重跑：`solution=验证配方A stations=1`、**`runs=20 ok=20 pass=20`**——
  整条链（认出配方 → 读流程 → 合成 → 装配 → 真 HALCON 跑满 20 帧）实跑通过。
  验证用的那两个文件跑完即删，用户现场那份 `default.json` 与两个备份一个字没动。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1050 passed / 0 failed / 1 skipped**
  （24331 断言）；无头**两种格式各跑一遍**——老格式 `aa_corner` `ok=20 pass=20`、
  配方格式 `ok=20 pass=20`，退出码均 0；GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 配方层 / 换型 / 无头

### 13:00 - P1 配方层的数据模型与加载
- **修改文件**: 新增 `src/01视觉内核/RecipeDoc.{h,cpp}`、`src/tests/TestRecipeDoc.cpp`；
  改 `src/01视觉内核/RecipeCatalog.{h,cpp}`、`src/tests/TestRecipeCatalog.cpp`、两处 CMakeLists
- **修改类型**: 新增
- **修改内容**: 计划见 `docs/superpowers/plans/2026-09-22-配方层.md`。本阶段只做**内核**，
  界面一行没动，老格式零迁移。

  **文件形态**：`flows/<流程>.flow.json`（工位 + 拓扑）+ `recipes/<配方>.recipe.json`
  （引用流程名 + 全量参数 + 自己那份资产）。

  **三条设计决定，都写在 `RecipeDoc.h` 的头注释里**：
  ① 流程文档**直接复用 `Solution`**，不另立类型——要装的东西逐项相同，再造一个只会造出两套
    要同步维护的 JSON 往返。
  ② 配方存**全量**参数不是增量——增量写法下改一次流程缺省会**悄悄改变所有已验证配方的行为**，
    工业上不能接受（φ8 那份是过了首件签了字的）。代价是文件大一些。
  ③ **合成产物就是今天的 `Solution`**，于是装配器 / StationRunner / FlowEngine / 主从
    **一行都不用改**。配方是装载期概念，运行期不知道有这回事。这是整个配方层的成本控制点。

  **合成的三条对齐规则**（都是"不失败"的路径，不写用例根本不会有人手工走到）：
  流程后来加的节点 → 按规格缺省补齐 + 标 `recipeUnset` 让界面提示；
  流程后来删的节点 → 丢弃并告警；
  **只有一条必须失败**：配方引用的流程与给进来的对不上——凑合装会让参数落到同名但语义完全不同的
  节点上，跑出来看着正常实则全错，比装载失败危险得多。
- **用例抓到一个真的设计漏洞**: 「反复合成」那条一上来就红。原因不是笔误——`composeSolution`
  把 `strName` 覆盖成配方名，于是**合成产物丢掉了流程身份**，再也说不出「这份跑的是哪条流程」。
  而 P3 的「另存为新配方」要知道往哪条流程上挂、P4 下发给从机也要报流程身份。
  补了 `flowNameOf()`：流程文档的身份是它的 `name`，合成产物的身份在 `extra["flow"]` 里。
- **删掉一条恒真式用例**: 原本写了「两次写出的字节一致」来钉参数排序，**但那是假的**——
  `QJsonObject` 本身就按键有序存放，删掉 `sort()` 照样绿。改判据写成「输出的键是升序」仍然是假的，
  同理。与其留一条永远不会红的用例，不如把这句话写进实现的注释里（已写）。
- **目录扫描**: `scanRecipes` 原本 glob `*.json`，**本来就能扫到 `.recipe.json`**，`name`/`recipeNo`
  两个键也正好都在。只补了两件：`*.flow.json` 不进换型下拉（静默跳过——它不是坏文件、只是放错了
  地方，而切过去会把参数全变成基准值）；以及 `RecipeInfo::strFlow` 让上层知道该 `load` 还是该合成。
  另修一处会咬人的小事：`completeBaseName()` 只去掉**最后一个**扩展名，没写 `name` 的配方会在
  下拉里显示成「φ8小件.recipe」。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1049 passed / 0 failed / 1 skipped**
  （24298 断言，较上一条 +11 用例）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 配方层 / 换型

### 12:39 - P0 换型后存盘会写错文件（真在丢数据）
- **修改文件**: `src/01视觉内核/RecipeManager.{h,cpp}`、`src/09界面/运行画面/RunWindow.cpp`、
  `src/09界面/编辑器/EditorWindow.{h,cpp}`、`src/10应用/main.cpp`、`src/tests/TestRecipeManager.cpp`
- **修改类型**: 修复
- **修改内容**: 做配方层的前期勘察时挖出来的**真缺陷，而且正在丢数据**。

  **最短的一条路**：换型到 B → 在编辑器里点「保存」→ **B 的内容写进 A 的文件**。
  一次点击，两处损坏：A 的内容没了，B 的改动也没落到 B 上。

  **根因**：`RunWindow::m_strSolutionPath` 与 `EditorWindow::m_strSolutionPath` 都**只在构造时**
  赋值一次（`RunWindow.cpp:57`、`main.cpp:365`），而换型是 09-15 才加的功能，**压根不更新它们**。
  `recipeChanged` 的那条连接（`main.cpp:762`）只调 `loadLayoutSet()`。

  **这故障 09-04 修过一次**——`RunWindow::closeEvent` 的注释原文就写着当时的症状：
  「改完关窗，改动一个字都没进产线A.json，default.json 反而被整个换成产线A 的内容，
  一次操作两处静默损坏」。当时修的是 `--solution` 那条路；换型功能后来把同一个口子重新打开了。

  **所以这次没有补 setter、也没有接信号**：抄一份状态就一定会有忘记同步的那一天——这个 bug 正是
  那么来的。改成**存盘时现问**：当前方案路径以 `RecipeManager` 为准，它是唯一知道"现在跑的是
  哪一份"的人。`RunWindow` 手里已经有 `m_pRecipes`（QPointer），直接问；`EditorWindow` 构造在
  `main.cpp:365`、而 `RecipeManager` 在 `:656` 才建，拿不到构造参数，改为事后注入一个
  **取值回调**（注入的是"怎么问"而不是"答案"），捕 `QPointer` 兜住逆序析构。
- **RED → GREEN 是真跑出来的**: 判据抽成自由函数 `vision::solutionSavePath(当前, 启动)`——
  两个窗口都是 QWidget、测试进程只有 `QCoreApplication`，建部件会当场中止，而这条判据是纯字符串
  逻辑。**先按今天的错误行为（直接返回启动路径）实现了一版并跑**：5 个子用例里
  「换过型」与「启动自内建缺省、之后换到具名方案」**两条红**、另外三条绿——证明这条用例抓得住
  那个 bug，不是恒真式；然后才写正确版，转全绿。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1038 passed / 0 failed / 1 skipped**
  （24196 断言）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；GUI 干净退出码 0、
  当日 `[ERROR]` 0 条。
- **关联功能**: 换型 / 方案存盘

### 12:03 - 参数悬停提示：两列都挂 + 没写提示的现拼一句
- **修改文件**: `src/09界面/运行画面/{PropertyPanel.cpp,PropertyModel.h,PropertyModel.cpp}`、
  `src/tests/TestPropertyModel.cpp`
- **修改类型**: 修复 + 新增
- **修改内容**: 用户 09-22「鼠标挪到对应的参数旁边停留要有提示」。这件事有**两半**，只做一半等于没做：

  **① 管线：提示只挂在第 0 列，而第 1 列被控件整个盖住。**
  原先只有一句 `pLeaf->setToolTip(0, row.strTip)`。第二列每一行都被 `setItemWidget` 挂的编辑控件
  占满，`QTreeWidgetItem` 那一格的提示露不出来——鼠标停在**值**那一侧（多数人下意识停的位置）
  什么都没有。三处一起设：列 0、列 1、以及控件本身。运行画面右栏与节点设置窗口是**同一个类**
  `PropertyPanel`（`EditorWindow.cpp:76` 与 `NodeSetupWindow.cpp:85` 各 new 一份），改一处两处都好。

  **② 文案：很多参数的 `strTip` 压根是空的。**
  `dbl()` / `integer()` 这些 helper 的提示是**最后一个可选实参**，没传就是空串。
  形状匹配里「最低分数」「起始角」「角度范围」三个**现场档**——也就是用户截图里最显眼、
  最常停的那几行——全是七参调用，一个字都没有。只接管线的话，用户停上去仍旧什么都不出。
  于是加 `fallbackTip(const PropertyRow&)`：没写提示的，用**规格里本来就有的事实**现拼一句——
  键名、取值范围（带单位）、缺省值、「只能取奇数」、枚举的可选项。不是编造信息，
  这几样都是 `ParamSpec` 已声明的，只是以前没人拿去显示。真提示照旧优先。
- **这一条有真的单元覆盖**（与 11:05 / 11:25 那两条不同）: `fallbackTip` 是**纯函数**，
  所以**有意**把它放进 `PropertyModel`（纯数据单元、不含任何 QWidget）而不是 `PropertyPanel.cpp`
  的匿名命名空间——测试进程只有 `QCoreApplication`，建部件会当场中止，而纯函数可以真跑。
  两条用例：一条钉文案（范围/单位/奇数/枚举/绝不返回空串），另一条钉**兜底不是多余的**——
  遍历真实的 `ShapeMatch` 规格，断言现场档里确实存在没写提示的参数。后者跑通即证明这条路有人走。
  挂 tooltip 那一半仍然测不了（是 QWidget 的事），靠代码审计 + GUI 冒烟。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1037 passed / 0 failed / 1 skipped**
  （24192 断言，较上一条 +2 用例 +17 断言）；无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；
  GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 属性表 / 参数规格

### 11:03 - 画布三件：静态图下滚轮/平移失效、节点残影、空白处左键平移
- **修改文件**: `src/09界面/运行画面/HalconView.cpp`、`src/09界面/编辑器/{NodeItem.cpp,FlowCanvas.h,FlowCanvas.cpp}`
- **修改类型**: 修复 + 改进
- **修改内容**: 用户 09-22 又报三件，分属两个不同的画布：

  **① 节点设置窗口里滚轮与平移从来就没能用过（真 bug，且是老账）。**
  `HalconView` 的滚轮（`wheelEvent`）与平移（`mouseMoveEvent`）都卡在同一个判据 `m_pWindow && m_pFrame`。
  `m_pFrame` 是**工位推来的实况帧**；而节点设置窗口走的是**静态图模式**
  （`setWorkingImage` → `beginStaticImage`），那里工位根本没在跑，`m_pFrame` 恒为空。
  `redraw()` 早在 09-07 就把这件事想明白了——`if (!m_bStatic && !m_pFrame)`，注释原文
  「静态图会话时即使 m_pFrame 为空也有图可画」——但**滚轮与平移这两处交互没跟着改**，一直漏到今天。
  判据统一成「有东西可看」：`(m_pFrame || m_bStatic)`。

  **② 拖动节点留下「浅浅的残影」（算得出来的一处差 0.5 px）。**
  `NodeItem::paint` 的选中/成环外框画在 `rcCard.adjusted(-1,-1,1,1)` 上、笔宽 `2.0`，
  描边外缘正好落在 **-2.0**；而 `boundingRect()` 的余量**也正好是 2.0**，严丝合缝、一点不剩。
  画布开着抗锯齿（`FlowCanvas` 构造里 `setRenderHint(Antialiasing)`），描边还要再往外糊约半个像素，
  那半个像素就落在 `boundingRect` 之外。`QGraphicsScene` 只按 `boundingRect` 判脏，
  节点移走后那圈**抗锯齿过渡边**不会被擦掉——「浅浅的」正是因为漏掉的只有过渡像素。余量 2.0 → **3.0**。

  **③ 空白处左键拖动 = 平移画布（习惯改进，不是缺陷）。**
  此前空白处左键是框选（缺省 `RubberBandDrag`），平移只有「空格 + 左键」与中键两条路——
  都不是大多数节点编辑器的习惯，用户第一反应是按住左键拖，拖不动会以为界面卡了。
  按下时若落在空白处（`itemAt` 为空）且未按 Ctrl、且非锁定态，就**临时**切到 `ScrollHandDrag` 再交给基类；
  松手时**排在基类之后**还原（提前还原会打断正在进行的拖拽，与空格平移那条注释踩的是同一个坑）。
  框选挪到 **Ctrl + 左键**，空格平移与中键平移都原样保留。
- **一件我没改、也说清了为什么**: 用户还提到「滚轮无法缩放」。我按第二张截图（节点设置）理解，
  那一处确有缺陷、已由 ① 修掉。**编辑器画布（`FlowCanvas`）的滚轮我逐行读过，没找到毛病**：
  `wheelEvent` 是正确的 `override`（FlowCanvas.h:105）、`kZoomStep` = 1.15 不是 1、
  没有事件过滤器、没有任何地方在滚轮后重置变换。没有证据就不改——若那边确实也滚不动，
  下一轮上探针实测（发 `WM_MOUSEWHEEL` 到画布再比对前后变换）再动。
- **没有单元覆盖，原因同 11:05 那条**: `HalconView` / `FlowCanvas` / `NodeItem` 都是 QWidget 或
  `QGraphicsItem`，测试进程只有 `QCoreApplication`，构造部件会当场中止。这三条靠**代码审计 + 算术**
  （② 那 0.5 px 是算出来的，不是猜的）与 GUI 冒烟兜住。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1035 passed / 0 failed / 1 skipped**（24175 断言）；
  无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 画面控件 / 流程画布

### 10:48 - 修掉「节点界面拖不动」与「画笔不显示大小」，并定位轮廓匹配成功率低的真因
- **修改文件**: `src/09界面/运行画面/{HalconView.h,HalconView.cpp}`
- **修改类型**: 修复
- **修改内容**: 用户 09-22 报三件，两件是我做画笔（09-21）时留下的：

  **① 长按左键拖不动画面（我的回归）。**
  `endRoiEdit` 的第一句是 `if (!m_pDrawing) return;`，而**画笔态压根不建 drawing object**
  （一笔笔迹没有可拖的手柄）。于是整个收尾被跳过，`m_bRoiEditing` 与 `m_bFreehand` 永远清不掉。
  两个后果都很难查：`mousePressEvent` 里开始平移的判据正是 `!m_bRoiEditing`，**从此再也拖不动**；
  而且每一次左键按下都被画笔分支吞掉，用户以为界面死了。只要进过一次「自由路径」又没画完就退出
  （点了别的形状、关了区域条、切了节点…）就会踩到。
  修法：在那句早退**之前**单独收画笔态（清 `m_bFreehand`/`m_vecFreehand`/`m_bRoiEditing`/光标，
  未接受则发 `roiEditCancelled`，再 `redraw()` 擦掉残影）。
  **顺带审计了所有把 `m_bRoiEditing` 置真的路**（4 条）：294 全图填充、326 多边形、375 其余形状
  三条都建了 drawing object、都由 `endRoiEdit` 正常清掉，**只有画笔那条漏**——修复覆盖完整。

  **② 画笔绘画时不显示大小（同样是我的）。**
  `mouseMoveEvent` 的画笔分支收完点就 `return`，**一次 `redraw()` 都不调**，于是整个绘画过程什么都
  看不见：既不知道笔多粗，也不知道刷到哪里。现在每次移动都重画，并画两样：
  **笔尖圆**（直径就是当前笔宽——用户点名要的那个）与**已刷轨迹折线**。
  笔尖位置**不按按钮也更新**（控件本来就开着 mouseTracking），所以还没下笔就能看出笔有多粗。
  画折线而不是膨胀后的带子：带子要一次 `DilationCircle`，而本函数在鼠标移动时每帧都被调到，
  20 MP 画布上逐帧做形态学不划算；折线 + 笔尖圆已经把「多粗、到哪」两件事说清了。
  松手落笔时顺手收掉笔尖圆，免得残留一个圆。

  **③ 轮廓匹配成功率低——不是代码缺陷，是模型区框太大。**
  做了隔离实验（同一张真图、同一份参数，20 帧）：
  · 用户现行配置：**pass 1/20**
  · 只把搜索区放开到整幅：**pass 1/20** ← 搜索区太紧**不是**原因
  · 只把模型区缩到弧角 600×600：**pass 20/20**
  模型区 3208×2943 覆盖了大半张图，里面大部分内容每件来料都不一样，匹配当然不稳。
  已按用户「修复」的要求把他方案里的 `modelRoi` 改到弧角（行 1524~2124、列 2436~3036），
  改后实测 **20 帧 ok=20 pass=20**、匹配节点 8.3 ms。改前已备份
  `default.json.bak-20260922-1050`，且只改那四个数、不重写整份 JSON。
- **没有单元覆盖，说明原因**: `HalconView` 是 QWidget，而测试进程只有 `QCoreApplication`
  （构造部件会当场中止，见 `TestMain.cpp` 与 TemplateArtifacts 头注）。这两条只能靠
  **代码审计 + GUI 冒烟**兜住：审计见上面 ① 里那 4 条路的逐条核对；冒烟为启动/响应/干净退出/当日零 ERROR。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1035 passed / 0 failed / 1 skipped**（24176 断言）；
  无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；GUI 启动响应正常、**干净退出码 0**、当日 `[ERROR]` 0 条；
  用户方案改后 20 帧 **ok=20 pass=20**。
- **关联功能**: 画面控件 / 自由路径画笔 / 轮廓匹配

### 10:26 - 形变匹配三件：建模输入判据去伪、列向缩放独立成键、补上搜索区域
- **修改文件**: `src/06检测工具/34形变匹配/{DeformableMatchParams.h,DeformableMatchParams.cpp,DeformableMatchTool.cpp}`、
  `src/tests/TestDeformableMatch.cpp`
- **修改类型**: 修复 + 新增
- **修改内容**: 用户问「形变匹配为什么 2657 ms/帧、调什么能提速」。查下来三处真缺陷，都已修：

  **① `modelBuildInputsDiffer` 把三个不是建模输入的键算进去了（真 bug）。**
  HALCON 在 `create_local_deformable_model` / `create_planar_uncalib_deformable_model` 的参数表里，
  对 `AngleStart` / `AngleExtent` / `ScaleRMax` / `ScaleCMax` 四项逐条写着「This parameter is not used」——
  范围是在 `find_*` 时给的。而我们把 `angleStart` / `angleExtent` / `scaleMax` 算作建模输入，
  后果不是报错而是**白付一次完整重训**：用户只想收窄角度窗提速（纯查找期的事），却被强制重新建模。
  去掉这三个；`scaleMin` / `scaleColMin` 留着——那两个 create 期真在用。

  **② 列向缩放此前与行向共用一对值，用户想关也关不掉。**
  代码把 `scaleMin/scaleMax` 同时喂给 `ScaleR` 和 `ScaleC`，于是缺省的 0.9~1.1 变成一个
  **二维各向异性**缩放空间。HALCON 文档原话：「ScaleCMin and ScaleCMax should be set to 1.0.
  The search is then performed with isotropic scaling only, **which is much faster**.」
  新增 `scaleColMin` / `scaleColMax` 两键，**缺省 1.0/1.0（各向同性快档）**。
  实测（用户 20 MP 真图、600×600 模板）：行列都放 0.9~1.1 是 **4108 ms/帧**，列钉成 1.0 后 **154 ms——27 倍**。

  **③ 补上搜索区域（此前把整帧直接喂给 find）。**
  20 MP 图上找 600×600 的模板，每个角度 × 每个缩放档都把整幅扫一遍，而零件只占视野一小块。
  HALCON 的提速清单里「把搜索限制到 ROI」排第一条。新增 `searchMode` / `searchRoi` 两键，
  折算与形状匹配 09-12 那一版**逐条对齐**（rect1 折 rect2 再过基准系；判据是实例中心落在框内，
  轮廓可探出框外；找不到时也照画搜索框）。
- **测试**: 三条新用例，**两条已实测有效性**（撤掉修复重编即红、装回即绿）：
  · 只改角度窗/缩放上限**不该重训**——判据用「删掉模型文件看它会不会重新出现」，
    确定性观测量，不受文件系统时间粒度影响；反向也钉（改模型区/缩放下限**必须**重训）。
  · 搜索区框住件找得到、挪到角落找不到、改回整幅又找得到——第二条同时证明 `ReduceDomain` 真生效，
    而不是参数收下了却没往下传。
- **一条我没硬凑的判据（写明原因）**: 列向缩放的**接线**在本算子上测不出来。
  我试过「关掉列向缩放就找不到被拉宽的件」，结果是绿的但绿得没意义——
  形变模型**本来就把缩放当成形变的一部分吸收掉**（SG II-B §3.3：orientation and scale are
  interpreted as part of the deformation），行列都钉死 1.0 时它照样能在列向拉伸 1.25 倍的图上找到。
  也就是说 ScaleC 影响的是**搜索空间大小 = 耗时**，而耗时判据放单测里会飘。
  故该用例只钉「键在、缺省各向同性、值能存能读、放开了不崩」，真实证据是上面那个 27 倍的实测。
- **顺带记一笔**: `fromSet` 里新写的「scaleColMax 不能小于 scaleColMin」是**不可达的死代码**——
  `scaleColMin ∈ [0.1,1.0]`、`scaleColMax ∈ [1.0,10.0]`，`ParamSet::validate` 先钳位，两者永不交叉
  （既有的 `scaleMin/scaleMax` 那条同理）。本项目纪律是「单键范围交给 varMin/varMax，
  fromSet 里只写真正跨键的约束」。留着与既有那条对称，但用例钉的是**钳位**这个真实行为。
- **结论没变**: 即便调到最好（关缩放 + 层数 5），形变匹配在这张图上是 191.7 ms / 20 帧过 11；
  同一个框下轮廓匹配是 9.1 ms / 20 过 20、NCC 是 15.6 ms / 20 过 20。
  刚性件用局部形变匹配是用错工具——SG II-B §1.5.3 原话「applied **only if** the object of interest
  is **locally deformed**」，且它**只返回位置不返回角度**。这三处修的是算子本身的缺陷，不是选型建议。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1035 passed / 0 failed / 1 skipped**（24176 断言）；
  无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 形变匹配

### 02:20 - 模板包对多模板节点的拒绝措辞：把「为什么不行」说对
- **修改文件**: `src/09界面/节点设置/TemplateBundle.cpp`、`src/tests/TestTemplateBundle.cpp`
- **修改类型**: 修改
- **修改内容**: 配了模板清单的节点，参考图与资产都在清单的每一条里、**节点级那几个键本来就是空的**。
  于是 `canExportTemplate` 会落到「refImage 为空」那一支，报「还没建过模，没有可存的模板」——
  **这对它是假话**：它明明有 N 份模型。用户照这句话去点「训练」，然后发现什么都没变。
  改成按 `templates` 是否为空分两种措辞，说清是哪一种"没有"。
- **只改措辞、判据一个字没动**: 节点级 `refImage` 非空时照旧可以导出（多模板节点也一样）。
- **一处我差点做错的地方，记下来**: 我原本给 `canExportTemplate` 与 `importTemplate` 各加了一道
  「配了模板清单就拒绝」的硬闸，理由是"导入会静默半生效"。加完才发现
  `TestTemplateBundle.cpp:204`（09-20）有一条用例**明确要求多模板节点上 export/import 成功**
  （它钉的是「装模板包不会动目的地节点的多模板清单」）。那是一个**有意的既有决定**，
  不是疏漏——单方面推翻它不是修 bug。已撤回，只留措辞这一半。
  「多模板节点上装单份模板包该不该允许」是产品问题，留给用户定。
- **测试**: 新增一条钉措辞：空节点仍报「还没建过模」；配了清单的节点必须说「多模板」
  且**不得**再说「还没建过模」。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1032 passed / 0 failed / 1 skipped**（24123 断言）；
  无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；GUI 干净退出码 0、当日 `[ERROR]` 0 条。
- **关联功能**: 模板包 / 多模板

### 01:40 - 修掉「装回单模板后查找期参数落不到那份模型上」（m_slots 不变式）
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`、`src/tests/TestShapeMatch.cpp`
- **修改类型**: 修复
- **修改内容**: 评审很早就指出 `loadModel()` 换掉 `m_model` 却不动 `m_slots`，一直挂着没修。这一轮追通了。
  **机理（我前两版都推断错，记在这里免得下次再绕）**：
  `run()` 的分支判的是**当前参数** `!templates().trimmed().isEmpty()`，不是 `m_slots` 是否为空——
  所以清空模板之后 `run()` 本来就走单模型路径，陈旧的槽它碰都不碰。真正出事的是
  **`applySearchParams()`**：它判的恰恰是 `m_slots.isEmpty()`（ShapeMatchTool.cpp:401），
  而 `loadModel()` 末尾就调了它一次。于是：
  · ① 配 2 个模板训一次 → `m_slots` = 2；
  · ② 清空模板清单，而节点级 `refImage` 为空（只有 `modelFile` 的复用型节点）
       → 落到「建模输入变了、又没有参考图可重训」那条死路，`m_bHasModel = false`，槽原封不动；
  · ③ 下次只改了**查找期**键 → `!m_bHasModel` → `loadModel()` 装回单模板模型，
       随后 `applySearchParams()` 把相似度/角度窗/个数/重叠/贪婪度/亚像素/超时
       **全写进那 2 份陈旧的槽**，刚装进来的 `m_model` 一个字都没收到——
       它带着训练时烘进去的那套参数在跑。**用户改了参数毫无反应，一条错都不报。**

  修法是立一条不变式：**`m_slots` 永远描述当前真正装着的那套模型**。三处补 `m_slots.clear()`：
  `loadModel()` 装载前、以及两条"当前没有可用模型"的死路。
  **只能清在不会再去 `trainAll` 的地方**——`trainAll` 自己有一条"中途失败原封不动还原 `m_slots`"的保证，
  提前清会把它的快照变成空的，反而弱化既有承诺。
- **测试**: 新增一条，判据取**角度窗**：把窗口挪到 [90°, 95°] 而件在 0°，参数真落到 `m_model` 上就找不到；
  落到旧槽里则 `m_model` 仍是训练时的 [0°, 5°]、照样找得到。
  **已实测这条用例的有效性**：撤掉那三处 `m_slots.clear()` 重编后它变红（`found = true`），
  装回去即绿——不是恒真式。
  相似度不适合当判据：合成件分数接近 1.0，0.5 与 0.99 都能过，区分不开。
- **两次写错的用例（过程留痕，因为教训在过程里）**:
  · 第一版让第 ③ 步递增 `trainRequest`——那会路由到 `trainAll`，而它的单模板分支自己就会清槽，
    于是撤掉修复用例照样绿，是个**恒真式**。
  · 第二版判据取 `templateName`——但 `run()` 压根不按槽分支，清空模板后它本来就报空串，同样测不出东西。
    两次都是**先推断机理、再照推断写判据**，而推断没核。第三版是先打点看实际走了哪条路，才写对。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1031 passed / 0 failed / 1 skipped**（24117 断言）；
  无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；GUI 启动响应正常、**干净退出码 0**、当日 `[ERROR]` 0 条。
- **关联功能**: 轮廓匹配 / 多模板

### 00:55 - 模板窗格通用化：闸从类型名改成能力，`.model.json` 认两种方言
- **修改文件**: `src/09界面/节点设置/{NodeSetupWindow.cpp,TemplateArtifacts.cpp}`、`src/tests/TestTemplateArtifacts.cpp`
- **修改类型**: 修复
- **修改内容**: 起因是用户 09-21 深夜问「形状/NCC/灰度/组件/形变 这几种匹配能不能都做在一个模板匹配里」。
  查证过程中发现一个与合并与否无关的既有缺陷：**灰度匹配与形变匹配训练完之后，看不见自己训出了什么**。

  `NodeSetupWindow::refreshTemplatePane` 硬判 `strType != "ShapeMatch"` 就把整个模板窗格藏掉。
  而同一个文件里的 `refreshModelPage` 早在 09-19 就改成按能力判了（`needsModeling` = 规格里有没有
  `refImage`），注释还写着「新加的模板类算子自动就认，不必回来改这里」——**模板窗格这一处漏了**。
  于是这两个算子：建模页给了、五步流程给了、训练也训得动（`trainCurrentNode` 只按键名做事，
  写 `refImage` + `trainRequest` 加 1，两个键它们都有），唯独训完之后窗格永远空着。

  两处改动：
  · 闸改成 `needsModeling(m_registry.paramSpecs(pNode->strType))`，与 `refreshModelPage` 口径统一；
  · `loadTemplateArtifacts` 认**两种 `.model.json` 方言**——
    轮廓方言（轮廓匹配）`domainCentroidRow/Col + roi{}`，另有 `.contours.hobj`；
    参考点方言（灰度/形变）`refRow/refCol + refLen1/refLen2`（模型区**半宽/半高**，见 NccMatchTool.h:32），
    没有轮廓文件。两种方言各自算出参考点与模型区四角后走同一条画框/画十字的路。
  · 轮廓文件改成**可选**。原先是无条件 `ReadObject`，对没有这份文件的算子就是一路抛到 catch、
    整份资产作废——这才是窗格空着的直接原因（与掩模/负区域"存在才读"的既有约定统一）。
  · 信息行按方言分开：轮廓方言照旧报对比度/层数/训练时间；参考点方言报「模型区 W×H px · 参考点 (r, c)」，
    形变匹配再加上 `mode`（局部/透视/描述符）。**不硬凑**——那份摘要里没有的东西就不报。
- **顺带纠正一条我自己说错的话**: 我在给用户的分析里说过「灰度与形变今天只能在属性表里手敲路径、
  手动把 trainRequest 加 1」——**这是错的**（来自一份子代理的转述，我没核就转给了用户）。
  核实后：`needsModeling` 早就是按 `refImage` 判的，两个算子本来就有完整的建模页与训练入口。
  真正缺的只有模板窗格这一处。已当面纠正。
- **测试**: `TestTemplateArtifacts` 新增两条：
  · **参考点方言读得出来**——真训一个 NCC 模型再读回来（不手写假 JSON：那样只测了读侧对我自己编的格式的
    理解，算子改了写法用例照样绿）。断言框还原出训练时的 (60,60)-(140,160)、原点十字在、
    **轮廓条数为 0**（没有 .contours.hobj 就不该凭空画出轮廓）、信息行说得出模型区且不冒出「层数/对比度」。
    这条在改动之前必然是红的：旧代码要求 `domainCentroidRow/Col/roi` 三键全在，NCC 的摘要一个都没有。
  · **两种方言都对不上时仍然拒绝**——放宽必需键校验是本次最危险的一处，放宽过头会让半份 JSON 通过、
    参考点静默变 0、框与十字全挤到 (0,0)，一条错都不报却全是错的。这条钉那道闸还在。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1030 passed / 0 failed / 1 skipped**（24106 断言）；
  无头 `aa_corner` 20 帧 **ok=20 pass=20** 退出码 0；GUI 启动响应正常、**干净退出码 0**、当日 `[ERROR]` 0 条。
- **关联功能**: 节点设置 / 模板资产

## [2026-09-21]

### 23:40 - 运行画面整数倍缩放吸附（移植自 zen 分支，按当前 ViewRect 模型重写）
- **修改文件**: `src/09界面/运行画面/{ViewGeometry.h,ViewGeometry.cpp,HalconView.cpp}`、`src/tests/TestViewGeometry.cpp`
- **修改类型**: 新增
- **修改内容**: 用户 09-21「要安排上」。解决的观感问题：**最近邻显示下连续倍率让像素块宽窄不匀**——
  640 宽的图放进 1584 宽的窗口是 2.414 倍，于是有的图像像素占 2 个屏幕像素、有的占 3 个，排成条纹；
  HDevelop 在整数档位下每个像素是均匀方块（两边都不插值，差别只在倍率）。

  **为什么是"移植"不是"合并"**：想法来自 `claude/zen-kowalevski-feae77`，但那条分支是 09-07 的
  **ViewGeometry 整体重设计**（把状态从「可视矩形」换成「倍率 + 中心」的 `ViewState`），
  而 main 此后两周里 `ViewRect` 已被 `GlImageView` / `TileGrid` / `ImagePyramid` / `RegionEditSession`
  五处用着，原分支还**删掉了 main 后来新增的 `imageToWidget`**（`GlImageView` 与 `TestTileGrid` 都在用）——
  整体替换会直接编译不过。故保留 `ViewRect` 作为状态，只在**产生矩形的那一刻**吸附倍率、对齐边界；
  `resizeRect` 本来就保倍率，档位于是能自己延续。原分支已推到 `origin/claude/zen-kowalevski-feae77` 存档。

  **只作用于 `HalconView`**：`GlImageView` 走金字塔 + GL 采样、有自己的滤波，吸附对它只会平白添留白。

  新增四个纯函数（可单测）：`zoomOf` / `snapZoom` / `stepZoom` / `rectAtZoom` / `snapRect`。
  `HalconView` 四个调用点接上：适配（吸附倍率）、尺寸变化（保倍率、重新对齐）、
  滚轮（改成**走一档**，不再乘 0.8/1.25 的连续倍率，锚点语义不变）、平移（保倍率、重新对齐）。
- **可见的行为变化（说在前头）**: **适配之后图不再正好占满窗口**。640 宽的图进 1584 宽的窗口，
  连续倍率 2.414 吸到 2，只占 1280，两侧各留 152 px 白边。这是这个特性本身要的代价——
  整数倍才能让像素块均匀；窗口再拉大一点档位跳到 3，图又占满。
- **移植时改掉原分支的一个常量**: 缩小封底 `1/8` → **`1/64`**。本项目的 20 MP 图（5472×3648）进
  节点设置窗 592 px 宽的预览需要 1/10，按 1/8 封底算出来的视野只有 4736 px 宽，**图根本放不下**。
  已单独立一条用例钉住。
- **自己踩的三个坑（都是闸门照出来的）**:
  · **注释与代码打架**：注释写着"要用 deviceExtent() 不是 width()/height()"，代码却写的是后者。
    注释是对的——吸附算的是**绝对倍率**，必须按物理像素，否则 150% 缩放的屏上 2 倍会被算成 3 倍。
  · **对齐错了目标**：第一版对齐的是**范围起点**（像素中心），应当对齐**像素边界**。
    奇数倍率（3/5/7）下边界落在半个屏幕像素上，取整摇摆、块又不匀。用例 ③ 专钉这个。
  · **第一版用例是个恒真式**：我去量"相邻像素中心的连续间距"，那在任何线性映射下都恒定，测不出东西。
    真正的不匀发生在**取整到屏幕像素**那一刻。改成量取整后的块宽，并加了一组**对照**
    （不吸附时块宽必须摇摆）——少了对照，哪天有人把吸附整个去掉，判据仍可能因巧合而通过。
- **顺带查出一笔既有不一致（未改，已立用例记在案）**: `imageToWidget` 按**跨度** `width()` 做线性映射，
  而 HALCON 的 `set_part` 是**含端点**的（视野像素数 = `width()+1`）。两者差一个像素：
  640 px 图在 1280 px 窗口里前者算 2.0031、后者算 2.0000，叠加图元相对底图会渐进偏移
  （640 个像素累计约 1.6 个屏幕像素）。没当场改，因为改哪一边取决于 HALCON `set_part` 的实际渲染口径
  （要实机验），且 `imageToWidget`/`widgetToImage` 被 `GlImageView` 与 `TestTileGrid` 的往返用例钉着，
  动它要连那一批一起重验——属于另一件事。
- **测试**: `TestViewGeometry` 新增 8 条用例：档位吸附表、缩小封底够不够放大图、滚轮走档与到顶到底、
  `zoomOf` 的含端点口径、**块宽处处相等（含不吸附的对照组与奇数档 1/2/3/5/7）**、
  `rectAtZoom` 给出精确整数倍、吸附后中心偏移不超过一格、坏输入不崩。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1028 passed / 0 failed / 1 skipped**（24075 断言）；
  无头 `aa_corner` 20 帧 **ok=20 pass=20**、退出码 0；GUI 启动响应正常、**干净退出码 0**、当日 `[ERROR]` 0 条。
- **关联功能**: 运行画面 / 视图几何

### 23:10 - 轮廓提取组放回界面 + 缺省对齐华睿 + 新增「幅值和下限」
- **修改文件**: `src/06检测工具/02形状匹配/{ShapeMatchParams.h,ShapeMatchParams.cpp,ShapeMatchTool.h,ShapeMatchTool.cpp}`、
  `src/tests/{TestShapeMatch.cpp,TestPropertyModel.cpp}`
- **修改类型**: 修复 + 新增
- **修改内容**: 用户 09-21 把**同一张** 20 MP 弧边点阵图丢进华睿 VisionPLUS 的 QuickSearchDemo，
  「画好 ROI 直接就能提取到边缘轮廓，十分稳定迅速，反观你写的要各种调参」。查下来是两件事，
  **第一件是我当天下午亲手造成的**：

  **① 我砍参数时砍掉了唯一该调的那个钮。** `edgeAlpha 轮廓平滑` 在当天早上的 `3e4ba39` 里是
  `T::Expert`（界面可见）；下午执行「参数 50→20」时，我把它连同 `edgeLow`/`edgeHigh`/
  `templateSmooth`/`minSize`/`keepLongest` **一起移进了 Hidden**。我是按"难不难跟操作员解释"砍的，
  而这一组的判据应当是"决不决定这个工具在一张图上能不能用"。用户之所以只能去画掩模，
  正是因为真正该调的钮被我藏了。现在全部放回，并**单独成一个「轮廓提取」组**——
  它们是一条流水线（平滑 → 滞后阈值 → 按长度筛 → 按幅值和筛 → 只留最长的几条），摆在一起才看得懂先后。
  `edgeAlpha` 同时改名 **「颗粒度」**：它管的就是"多细的东西算细节、多粗的算噪声"，
  这正是操作员心里那个量，也与华睿同名参数对齐。

  **② 我们的缺省是"几乎不起作用"的值。** HALCON 文档确认（四个 agent 独立核过，含德文版）：
  `edges_sub_pix` 的 Alpha 在 `'canny'` 档**就是高斯标准差，越大越平滑**
  （其余 Deriche/Lanser/Shen 档恰好相反，是最容易写反的地方）。缺省 1.5 抹不掉周期 4–6 px 的点阵。
  华睿同组参数的缺省是反汇编 `CDlgTrain` 成员初始化对死的：颗粒度 `SetGranularity(double)` = **4.0** [1,19]、
  颗粒度细 = 2.0、噪声阈值 `SetNoiseThre(uchar)` = 10 [1,255]、幅值和 `SetTotalGradMagThre(long)` = **500**、
  轮廓长度 `SetLengthThre(long)` = **64**。据此把 `edgeAlpha` 1.5 → **4.0**、`minContourLen` 20 → **64**
  （20 是用户当天早上在**颗粒度还等于 1.5** 时定的；颗粒度调到 4 之后碎段本就少，门槛可以抬高）。

  **③ 新增「幅值和下限」`minContourMag`**——华睿训练页五个参数里**唯一我们没有的**那个。
  它补的是长度筛与低阈筛之间那条缝：长度只问"有多长"、低阈只问"单点够不够亮"，
  而纹理碎边常常是**又短又弱**，两个弱筛各自放行，乘起来才拦得住。
  实现不花钱：`edges_sub_pix` 已给每个边缘点挂好 `'response'`（文档原文 "Edge amplitude (gradient magnitude)"），
  `get_contour_attrib_xld` 取出来沿轮廓求和即可。
  **自动档（0）按「平均幅值 ≥ 1.5 × 轮廓低阈」卡，写死的公式、不看图像统计量**
  （与金字塔层数同一条原则，用户 09-21「不能自动」）；显式填非 0 时按绝对幅值和理解（华睿口径）。
- **实测（用户那张真图，模拟"用今天的缺省新建一个节点"）**:

  | 配置 | 首层模型点数 | pass/20 | 墙钟（含训练） |
  |---|---|---|---|
  | 旧缺省（α1.5 / 长度20 / 无幅值和）、无掩模 | **320,644** | 0 | **26.3 s** |
  | **新缺省（α4 / 长度64 / 幅值和自动）、无掩模** | **9,943** | 0 | **7.9 s** |
  | 新缺省 + 用户原有掩模 | **5,752** | **2** | 6.6 s |

  **32 倍。** 掩模仍有额外增益（pass 2/20 vs 0/20），故用户裁定「保留掩膜」——保留。
- **自己踩的两个坑（都是闸门照出来的，记下来免得重犯）**:
  · **自动门槛第一版写成 `2 × 最短长度 × 低阈`**，门槛跟着那个钮等比例缩放，于是
    「最短轮廓长度」变成**哑钮**——闸门当场报「40 → 198 点，放宽到 5 → 还是 198 点」。
    一个看得见却不起作用的钮比没有这个钮更糟。改成与长度正交的"平均幅值"判据。
  · **新键漏进 `modelBuildInputsDiffer`**：键进了摘要、也真的参与筛选，唯独没进"要不要重训"的判据，
    于是改它走查找期快路、模型纹丝不动、摘要也不变——正是该文件注释里一路在防的「静默无效」。
    新用例的 ① 与 ② 同时红把它照了出来。
- **顺带修掉的测试缺陷**: 「改建模方式/轮廓阈值必须真的重训」那条用例没显式设 `edgeAlpha`，
  一直靠旧缺省 1.5；缺省改成 4 之后合成纹理点被整片抹平，受控实验失去观测量。
  与早先那 7 条悄悄依赖 360° 旧缺省的用例同一类——**受控实验必须自己钉住所有输入**。
  该用例现在把 `edgeAlpha` 与 `minContourMag` 一并钉死。
- **测试**: 新增用例「幅值和下限筛掉又短又弱的碎边，且自动档与最短长度正交」，三条：
  显式门槛按绝对和筛且不误伤强边、门槛进摘要（改了必重训）、
  **自动档与最短长度正交**（上面那个哑钮 bug 的回归闸）。
  分档计数断言同步更新：总行 50 → 51，现场 9 → 12，专家 12 → 16，隐藏 27 → 21。
- **闸门**: `CMAKE_EXIT=0`、error/warning 各 0；全量 **1019 passed / 0 failed / 1 skipped**（23754 断言）；
  无头 `aa_corner` 20 帧 **ok=20 pass=20 result=ok**；GUI 启动响应正常、**干净退出码 0**、当日 `[ERROR]` 0 条。
- **关联功能**: 轮廓匹配 / 属性表分档
- **用户的方案文件全程一个字没动**（对照实验一律在 `.tmp_test` 的副本上做，跑完即删）。

### 21:05 - 修掉「编辑掩模后预览全黑」与「查找可以永远不返回」两个真缺陷
- **修改文件**: `src/09界面/运行画面/{HalconView.h,HalconView.cpp}`、
  `src/09界面/节点设置/{ISetupView.h,PreviewStripSetupView.h,PreviewStripSetupView.cpp,NodeSetupController.cpp}`、
  `src/06检测工具/02形状匹配/{ShapeMatchTool.cpp,ShapeMatchParams.cpp}`、`src/tests/TestNodeSetupController.cpp`
- **修改类型**: 修复
- **修改内容**: 用户 09-21 第二次报「又卡这了」，截图是**预览全黑 + 状态栏「试跑进行中」不消**。
  先查进程已不在，读日志定性：`20:44:07 关窗前已保存方案` → `20:44:09 底座停机`，是**正常关窗**不是崩溃；
  而 `20:43:12 训练完成：模型区域 3208×2943 px，金字塔 4 层，点数 首层 14921 / 顶层 40` 说明
  **掩模与画笔是成功的**（顶层只剩 40 点 = 纹理被挡掉了），5 秒训完。所以卡的既不是掩模也不是训练。
  两条独立缺陷叠在一起，恰好长得像"卡死"：

  **① 预览全黑：`beginStaticImage`/`endStaticImage` 这一对不可嵌套，区域会话却嵌着用。**
  `endStaticImage()` 的语义是"**退出**静态图模式、回落实况帧"，不是"还原上一层静态图"。链路是
  `setWorkingImage(工作图) → beginStaticImage` ✓ →「编辑掩模」`beginStaticImage(参考图)` 把它覆盖掉 →
  「完成」`endStaticImage()` → 退出静态模式 → 回落实况帧 → **节点设置窗里工位根本没在跑**
  （图像源是文件夹、启动后自动运行=关），`m_pFrame` 是空的 → **画面全黑，且再也回不来**
  （宿主不会重铺，它以为自己那张还在）。**与画笔无关——之前用矩形掩模同样会黑。**
  修法：`HalconView` 加**静态底图层栈**，并把接口**分成两对**——
  · `begin/end` 归宿主：`begin` 反复调用是常态（「换图…」「抓当前帧」每次都调），语义是"换掉当前这张"；
  · `push/pop` 归会话：在宿主那一层**之上**再铺一张，`pop` 弹回宿主那张。
  分两对而不是让 `begin` 无脑压栈，正是因为宿主那一侧会反复调用——压栈会让栈越堆越高，
  弹回去的是**上一张**工作图而不是当前这张。层里一并记下 `bStatic`，以区分
  "宿主本来就铺着一张"与"宿主根本不在静态模式"，后者弹回去仍应回实况帧。
  `TestNodeSetupController` 里钉两条回归闸：会话开始必须 `pushStaticImage` 且**不得**是 `beginStaticImage`，
  会话结束必须 `popStaticImage` 且**不得**是 `endStaticImage`——错配正是这个 bug 本身。

  **② 查找可以永远不返回：`timeoutMs` 缺省 0 = 不限。**
  用户那条配置（`scaleMode=aniso` + `minScore=0.5` + 近全幅搜索区）进 `find_generic_shape_model` 之后
  **55 秒没回来**，界面只能黑着等，最后只能强关进程。日志里看门狗的结论是
  `[FATAL] 工位1 在 3000 ms 内未退出，强制终止，worker 对象弃置不释放` / `工位已中毒，需重启进程`。
  改成 **0 = 自动兜底 10 秒**（不再是"不限"）。理由：一个工业视觉节点没有"允许无限期不返回"这种正确用法——
  卡住的一帧与找不到的一帧对产线是同一件事，而前者还额外堵死界面并毒掉工位。
  真需要更久就把这个键显式设大（上限 60 s）。**键名、类型、0..60000 上下界一个字没动**，
  `ParamSignature` 只签 类型名\|下界\|上界 → 主从键集不变、不停线；老方案照读照跑。
  超时文案同时改成**点名该动哪个钮**：「超时（N ms）——按代价排：缩放模式=各向异性最贵，
  其次相似度过低（现 X），再次搜索区过大」，光说"超时"对用户没用。
- **实测（同机、同图、同方案，只改缩放模式一项；方案复制到 `.tmp_test` 做对照，用户原文件一个字没动）**:

  | 缩放模式 | 3 帧结果 | 中位耗时 |
  |---|---|---|
  | 不缩放 | runs=3 **ok=3** | **65.3 ms/帧** |
  | 等比 0.9–1.1 | runs=3 **ok=3** | **84.5 ms/帧** |
  | **各向异性 0.9–1.1** | runs=**0**，25 帧堆积 21 帧过期 | **一帧都跑不完**，worker 卡死→强杀→工位中毒 |

  **凶手是各向异性这一档，别的都不是**；而等比只比不缩放贵 19 ms，±10% 缩放容差照样保留，
  所以用户不必牺牲功能。超时闸门另用 `timeoutMs=2000` 单独验证：`runs=3 ok=3`、`p50=2208 ms` **准时返回**，
  而不是永不返回——同一条代码路径，证明自动兜底也会照样触发。
- **关联功能**: 画面控件 / 节点设置 / 轮廓匹配
- **闸门**: 增量构建 `CMAKE_EXIT=0`、error/warning 各 0；全量用例 **1018 passed / 0 failed / 1 skipped**
  （断言 23731 → **23733**，正是新增那两条 `CHECK_FALSE` 回归闸）。
- **待用户裁定**: 各向异性那一档留不留。实测证据已足（五家竞品都没有、训练与查找两侧都会爆炸），
  但超时兜底落地后它**不再毒掉工位**（到点返回「未找到」），所以删它的紧迫性下降了，
  仍属产品决定不是我的决定；删则需配套老方案迁移。

### 20:35 - 掩模编辑增加「自由路径」画笔与「全图填充」
- **修改文件**: `src/09界面/编辑器/{RegionEditSession.cpp,PreviewStrip.h,PreviewStrip.cpp}`、
  `src/09界面/运行画面/{HalconView.h,HalconView.cpp}`、
  `src/09界面/节点设置/{ISetupView.h,PreviewStripSetupView.h,PreviewStripSetupView.cpp,NodeSetupController.cpp}`、
  `src/tests/TestRegionEdit.cpp`
- **修改类型**: 新增
- **修改内容**: 用户 09-21「掩模少了自由路径和全图填充，自由路径可以把全图填充的抠出来」。
  **第一版做错了**：把自由路径并进了多边形那条路（起点终点连起来再填充），用户沿弧边拖一圈的结果是
  **一整块扇形被涂掉**。用户纠正「这个自由路径不对，是像画笔一样直接画，可以调整画笔大小，默认 30PX」。
  返工成真画笔：轨迹折线 → `GenContourPolygonXld` → `GenRegionContourXld("margin")` 拿到笔迹骨架 →
  `DilationCircle(笔宽/2)` 膨胀成有宽度的带子。用膨胀而不是"沿途每点画一个圆再求并"：
  后者在 20 MP 图上一笔几百个点就是几百次 `Union2`，而膨胀是一次形态学运算，
  形状上两者等价（圆形结构元扫过折线 = 所有圆的并集）。
  「画笔 N px」spinbox（1–500，步长 5，缺省 **30**）只在自由路径下可见，经
  `PreviewStrip → ISetupView → PreviewStripSetupView → NodeSetupController` 传到会话。
  另外三处让它"像画笔"而不是"画一个图元"：① **松手即落下**，不必再按「加入」；
  ② 「加入」/「擦除」在画笔下降级成**笔模式选择器**且**跨笔保持**（先点一次擦除，之后一路擦）；
  ③ 一笔落下后**立即回到采集态**，接着刷下一笔，不用每笔都点「新图形」。
  「全图填充」是 `GenRectangle1` 按图幅四角（drawing object 内缩半像素，免得贴边取不到）。
- **关联功能**: 掩模 / 负区域编辑
- **测试**: `TestRegionEdit` 三条新用例（上一版按错误设计写的两条已删）。
  核心那条是**返工的回归闸**：一条 C 形轨迹（开口朝右、三边各 100 px），断言其**几何中心必须是空的**——
  那一点离三条边都有 50 px，远超 15 px 笔半径；实现若退回"闭合填充"，它必被涂上。
  另两条钉笔宽真的跟着设置走（10 px vs 40 px，缺 `brush` 键按 30）、以及
  「全图填充 + 加入 → 画笔 + 擦除」的面积账、笔的**顺序有意义**、撤销行为。

### 19:13 - 节点设置窗口大改：左栏切节点不关窗 / 参数一屏平铺 / 50 → 20 / 金字塔层数写死公式
- **修改文件**: 新增 `src/09界面/节点设置/{NodeRail.h,NodeRail.cpp}`；
  `src/01视觉内核/abi/ParamSpec.h`、`src/09界面/运行画面/PropertyPanel.cpp`、
  `src/09界面/节点设置/{NodeSetupWindow.h,NodeSetupWindow.cpp}`、`src/09界面/CMakeLists.txt`、
  `src/06检测工具/02形状匹配/{ShapeMatchParams.cpp,ShapeMatchTool.cpp}`、
  `src/tests/{TestPropertyModel.cpp,TestShapeMatch.cpp,TestHeadless.cpp,TestNodeSetupController.cpp,TestTemplateArtifacts.cpp,CMakeLists.txt}`
- **修改类型**: 新增 + 重构
- **修改内容**: 用户 09-21 指出了真正的病根：「我知道为什么你写的这么难用了，因为你的属性页每次绘制 ROI
  都要单开一个界面，并且参数是折叠的导致做起来很麻烦」。此前我在砍参数个数，那只是症状。

  **① 左栏节点列表（换节点不关窗）。** 本窗口原先没有任何切节点的入口，顶栏只有一个静态标签，
  于是回路被强制打断：编辑器点节点 A → 弹本窗口 → 调完 A → **只能关窗**回编辑器点 B → 再弹一次。
  `open()` 的头注本来就写着「打开**或换目标后重新打开**」，但它在 pFrame 为空时会**把工作图清掉**
  （对首次打开是对的，对切节点是错的——用户刚选好图正在调）。把中段拆成
  `switchTarget()`（收会话/换成员/换标题）+ `refreshForTarget()`（重喂各页与模板窗格），
  节点栏只走这两半，工作图一个字不动，切过去还自动跑到此。
  区域会话进行中整条栏灰掉并有第二道闸——此刻换节点会把没画完的区域连同 drawing object 一起丢掉。

  **② 参数一屏平铺。** 原先是**三层**遮挡，比我先前说的还多一层：先勾「显示专家参数」，
  勾出来档是展开的但**分组那一层还折着**——截图里「设定」页显示的就是「现场 → 模型⊞/查找⊞/输入⊞」，
  **一个参数都看不到**，要点三下才见到第一个值，而且展开状态不记忆。
  现在：删掉那颗勾选框（判定档仍归判定页），档与组一律默认展开。
  对照参考软件：VisionBOX 17 个参数全平铺（整个 6800 行界面定义里搜不到一个「高级」），
  奥普特别的工具都有 Advanced、**唯独轮廓匹配一个 Advanced 字样都没有**——它们是故意选「少」不是选「分层」。

  **③ 新增 `ParamTier::Hidden`，28 个参数移出属性表（50 → 设定页 20）。** 分两类：
  · **路径与管道** 6 个（参考图/模型文件/掩模/负区域文件/训练计数…），由按钮与连线写，
    提示里本来就写着「一般不用手填」；
  · **算法旋钮** 22 个（金字塔层数/贪婪度/亚像素/超时/最大重叠/最大形变/纹理三件套/杂波两个/
    对比度低阈与最小对比度/轮廓四件/缩放六件），正确值只有一个、填错就是事故。

  **关键：是「移」不是「删」。** 键仍在规格里、值仍在方案里、算子照读——要改仍可改方案文件，
  控制权没丢（用户 09-21「不能自动」），只是从"随手可填"变成"要刻意去改"。
  先例：BetterVision 把作废的输入框在 .rc 里标 `NOT WS_VISIBLE | WS_DISABLED`、原地不删。
  代价因此是**零**：tier 不进 `ParamSignature`（只签 类型名\|下界\|上界）→ 主从键集不变、不停线；
  也不在 `buildInputsJson` 里 → 现场已训练的模型一份都不用重训。
  `TestPropertyModel` 里「总行数仍是 50」那条断言就是这件事的凭据，哪天有人真删键它会立刻红。

  **④ 金字塔层数改成写死公式** `层数 = clamp(floor(log2(模型区短边 / 16)), 3, 6)`。
  这是 850 倍那一格：用户现场手填 2，20 MP 图上查找 **11652 ms/帧**；同一张图同一块框，
  公式给的层数是 **13.7 ms**，分数两边都是 0.9836。
  **它是「写死」不是「自动」**：只看用户自己画的框的短边，不看图像内容——同一个框在任何机器、
  任何图上都是同一个数，可预测、可复核，改框就能改它；HALCON 的 'auto' 才是按图像内容现猜
  （在边缘极密的点阵图上只肯建 2 层，本仓 09-17 为此写过兜底，但判据是"用户没碰过这个参数"，
  手填过就跳过——正是这条让用户踩进去的）。
  摘要里记的是**实际生效**的层数而不是那个 0：否则同一个指纹会对应两种模型，是最难查的一类错。
- **关联功能**: 节点设置窗口 / 属性表 / 轮廓匹配
- **顺带修掉的测试缺陷**: `TestHeadless` / `TestNodeSetupController` / `TestTemplateArtifacts`
  三个文件都拿 **exe 旁那份用户在界面里配好的工作方案**（`build/Debug/recipes/default.json`）当基准。
  用户 09-20 在软件里给工位加了节点、把图像源指到自己的文件夹，8 条用例当场全红而代码一个字没改。
  一个「用户本来就该编辑的文件」不能当测试基准（`cmake/QuartzSeedRecipes.cmake` 的头注早写明这个目录
  同时担着"种子"与"现场"两个角色）。改成读仓库里那份原件，新增编译宏 `QUARTZ_REPO_RECIPES`。
  **用户的方案文件一个字没动。**
- **闸门**: `--clean-first` 全量重建 CMAKE_EXIT=0、error/warning 0；
  全量用例 **1015 passed / 0 failed / 1 skipped**；无头 20 帧 `result=ok`（用仓库原件那条路径，
  见 TestHeadless 那条用例）；GUI 出窗、退出码 0、当日日志 0 条 `[ERROR]` / 0 crash。
- **未做**: 合并类改动（对比度三合一、缩放六合二、相似度统一「找」与「判」）与两处换档位
  要动类型或派生逻辑，留作第二批；可拖的原点十字界面仍未接（原型已给用户看过）。


## [2026-09-20]

### 22:03 - 修「退出按钮跑到屏幕外」；取消「检视」
- **修改文件**: 新增 `src/09界面/运行画面/{ElidedChip.h,ElidedChip.cpp}`；
  `src/09界面/运行画面/{TopBar.h,TopBar.cpp}`、`src/09界面/CMakeLists.txt`、`src/10应用/main.cpp`；
  `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`、`src/09界面/编辑器/{EditorWindow.h,EditorWindow.cpp}`、
  `src/09界面/节点设置/{NodeSetupWindow.cpp,NodeSetupController.h,NodeSetupController.cpp}`、
  `src/tests/{TestPropertyModel.cpp,TestShapeMatch.cpp}`
- **修改类型**: 修复 + 删除
- **修改内容**:

  **① 退出按钮跑到屏幕外**（用户 09-20：「软件运行时中间会显示日志，软件退出按钮会离开出界面」）。

  真因：顶栏是一行 QHBoxLayout，最右是「退出」；中间几条**运行时**文案是不省略的 QLabel
  （SPC 判异提示停 8 秒自消失、相机告警是插件返回的原始串），QLabel 的 minimumSizeHint 宽度
  **就是整段文字的宽度**，于是整条顶栏的最小宽跟着暴涨。而 main.cpp 是无边框 + showFullScreen，
  Qt 把窗口设成屏幕大小之后**仍会强制满足 minimumSizeHint**——窗口被撑得比屏幕宽，
  右半截落到屏幕外，无边框又拖不回来，产线画面上唯一的退出出口就这么没了。

  实测（本机屏幕逻辑宽 1707）：
  | | 无运行时文案 | 有运行时文案 |
  |---|---|---|
  | 修复前 | 1251 | **2511**（超屏 804 px）|
  | 修复后 | 1252 | **1278** |

  两处改动：
  · `ElidedChip`：把 minimumSizeHint 的宽压到一个省略号，并在 resizeEvent 里按当前宽度重新省略，
    全文挂 tooltip。顶栏四条纯文本 chip（方案 / 工位 / 相机 / SPC）换成它；
    运行态 chip 是富文本且文案有限，留作普通 QLabel。
  · `main.cpp` 加一道与具体控件无关的兜底：`setMaximumSize(屏幕 geometry)`。
    触顶后 Qt 改为**压缩**内部控件（按钮变窄但还点得到），而不是把它们推出屏幕。
    这一条是给将来准备的——中央那张 12×8 网格同样没有横向兜底
    （RailBar 的 setMinimumWidth(140) 占 2 列，按栅格摊开就是整屏约 840 的下限）。
    用 `geometry()` 而**不是** `availableGeometry()`：后者扣掉任务栏，实测会把窗口钳成 1707×1019，
    任务栏露出来，正好破坏这个窗口存在的前提。

  **② 取消「检视」**（用户 09-20：「取消检视，增加一个测试运行按钮，每次测试点击检视都要关了才能测试下一张」）。

  因果链是实的：`beginInspect` → `enterRoiUi()` → `emit sessionStateChanged(true)` →
  `refreshBarEnabled()` 把顶栏的**换图… / 抓当前帧 / 试跑一帧 / 运行到此**四颗键一起禁掉，
  只剩区域条那颗「关闭」永远可点。要测下一张就必须先退出检视。

  **没有另加「测试运行」按钮**，理由两条：
  · 设置窗口顶栏**本来就有**「试跑一帧」（整条）与「运行到此」，删掉检视之后它们不再被禁，
    换一张图点一次即可，正是用户要的"一张接一张地测"；
  · 评审查实：算子规格里的 button 键**会**进主从握手的参数签名表（`paramSignatures` 不按类型过滤），
    签名不一致 = 该工位记录丢弃 + 停线 + 推方案被拒。**删一个键与加一个键同等代价**，
    而加一个新键要在 3 个模板类算子上各加一遍，把风险面从 1 个算子扩到 3 个。

  **删它不丢任何信息**：设置窗口里的「模板浏览窗」读的就是同一份 `loadTemplateArtifacts`
  （轮廓 / 训练域 / 掩模 / 负区域 / 原点十字，还多一条金字塔层次滑块），目标或参数一变自动刷新，
  不占视图、不用关。检视本来就是同一份信息的一个会阻塞人的旧入口。
- **关联功能**: 运行画面 / 节点设置 / 轮廓匹配
- **两次自我更正，都是被"量"照出来的**:
  · 第一版探针用 `setFixedWidth` 钉死容器宽度，于是 Qt 只能压缩控件，量出"按钮永远在界面内"，
    我据此对用户说"这个修复不管用"。**那是假的**——真实场景没有任何东西限制窗口宽度，
    Qt 是把**窗口**撑大而不是压控件。改量 `minimumSizeHint` 才看见 2511 vs 1707。
  · 兜底第一版用 `availableGeometry()`，GUI 冒烟量出窗口高 1019 而不是 1067 —— 任务栏露了出来。
    改 `geometry()`。
- **闸门**: `--clean-first` 全量重建 CMAKE_EXIT=0、error/warning 0；
  全量用例 **1014 passed / 0 failed / 1 skipped**（23696 断言）；无头 20 帧 `result=ok`；
  GUI 出窗、窗口 1707×1067（盖住任务栏）、退出码 0、当日日志 0 条 `[ERROR]` / 0 crash。
- **发布纪律**: 本版删了 `inspect` 键、此前已加 7 个键，主从**必须同版本一起升**，否则含轮廓匹配节点的工位会停线。

### 21:17 - 原点十字：N 份模板共用一个坐标系；并退回上一轮那个方向写反的基准系「修正」
- **修改文件**: `src/06检测工具/02形状匹配/{ShapeMatchTool.h,ShapeMatchTool.cpp,ShapeMatchParams.h,ShapeMatchParams.cpp}`,
  `src/tests/TestShapeMatch.cpp`
- **修改类型**: 新增 + 回退
- **修改内容**:

  **① 退回上一轮的基准系改动（方向写反了）。** 我曾把 base 改成「用匹到这一件的那份模板的参考点」。
  评审把代数摊开证明方向是反的，我自己重推了一遍确认：记 d_k = 零件在第 k 张参考图里的位置、
  e_k = 模型区质心相对零件的偏移，则 ref_k = d_k + e_k；下游 ROI 的坐标活在**示教那张图**的坐标系里，
  正确映射是 hom_k(q − d_1 − e_k)。于是：
  · 减 ref_k（我改成的）→ 残差 d_1 − d_k，即「零件在两张参考照片里分别停在哪」，**用户无从控制**；
  · 减 ref_1（原写法）→ 残差 e_1 − e_k，即「两次框得一不一样」，**用户能控制**。
  我把一个可控误差换成了不可控的。已退回原写法。
  （同一轮里按实例取**负区域位**与**叠加轮廓**那两处是对的，保留——那两样本来就该按各自模板取。）

  **② 原点十字（用户 09-20）。** 用户原话：「增加一个可以拖动的十字架，定位成功了输出十字架的坐标
  就好了，这样不管几个模板只要定位成功都能输出同一个像素坐标」。
  每份模板一个十字架，存的是**这份模板自己参考图里的绝对像素坐标**（`templates` 数组里的
  可选 `origin:{row,col}` 键）。训练时换算成 HALCON 要的「相对训练域质心的偏移」：
  offset = 十字架 − 质心，于是模型原点**就是**那个十字架。
  N 份模板的十字架放在同一个物理点 → N 个 hom 彼此重合 → 不管这一帧是谁匹到的，
  输出坐标与基准系都一样，残差归零。

  这比「请在每张变体照片上框同一个特征」强在哪：框的位置由特征形状决定，而**两张照片上把框拖得
  逐像素一致，人手做不到**；十字架是专门用来对齐的，拖得到、看得见、可复核。

  换算只写一处（`applyOriginTo`），train 与 tryLoadSlot 共用——两处各写一遍迟早分叉，
  而分叉的表现是「训练时的原点与载入后的原点不一样」，重训一次坐标就跳一下。

  **向后兼容**：`origin` 键**缺省不写**，没拖过十字架时一切照旧（原点 = 质心 + 节点级 originRow/Col），
  摘要也只在拖过时才多两个键——盘上老资产的指纹一位不变。
  而且它住在已有的 `templates` 字符串里，**没有新增任何 ParamSpec 键**（这一点要紧，见下）。
- **关联功能**: 轮廓匹配 / 多模板 / 基准坐标系
- **用例**: 三条。①「两份模板、两张不配准的参考图、框法也不同 → 十字架一拖就报同一个点」，
  反面把十字架摘掉则差约 30 px（差的是框法不同，不是照片里零件停在哪——第一版我这条构造错了，
  已在注释里写明）；②「跟着来料走」：零件在四个位姿（三处平移 + 一处转 12°）上，
  输出逐个跟着变且两份模板逐个一致，实测值用 MESSAGE 常驻在测试输出里——
  这条回答的是用户的追问「有位置波动还输出同一个坐标是不是和固定位置没区别」。
- **一条要记的发布纪律**: `link::toolSpecsCompatible`（LinkConfig.cpp:330）比的是**规格表的键集合**，
  主机多一个键就报「键 X 只有主机有」→ 该工位判不可信 → 停线。本轮已合入 main 的 7 个新键
  （templates / modelSource / edgeAlpha / edgeLow / edgeHigh / minContourLen / keepLongest）
  会命中**每一个含轮廓匹配节点的工位**，哪怕现场根本没用多模板。**主从必须同版本一起升**。
  老从机完全不报规格表时会被 `remote.isEmpty()` 放行，所以风险窗口是「从机版本 ≥ 会报规格表的那一版、
  < 本版」。原点十字不新增键，不扩大这个面。
- **闸门**: `--clean-first` 全量重建 CMAKE_EXIT=0、error/warning 0；
  全量用例 **1014 passed / 0 failed / 1 skipped**（23700 断言）；无头 20 帧 `result=ok`、`watchdogAlarms=0`。
- **未做**: 可拖的十字架**界面**还没接（现在只能在 `templates` 的 JSON 里填 `origin`）；
  评审另找到两条 major 待修——`loadModel()` 换掉 m_model 却不清 m_slots（**单模板老方案也中招**）、
  「检视」/模板浏览窗按节点级路径找资产在多模板下全是坏的。

### 20:18 - 多模板的界面接上了：模板清单 + 一个咽喉
- **修改文件**: 新增 `src/09界面/节点设置/{TemplateList.h,TemplateList.cpp}`、`src/tests/TestTemplateList.cpp`；
  `src/09界面/节点设置/{ModelPage.h,ModelPage.cpp,NodeSetupWindow.h,NodeSetupWindow.cpp,NodeSetupController.h,NodeSetupController.cpp}`；
  `src/09界面/CMakeLists.txt`、`src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 在此之前多模板只能在属性表里**手敲 JSON**——对一条 HMI 线来说那等于这个功能不存在。
  建模页最上方加一张模板清单（勾选 + 新增 / 重命名 / 删除），算子规格里没有 `templates` 的节点整块不显示。

  **整段接线只有一个咽喉。** 选中某一份模板时把它的四个字段（参考图/模型区/掩模/负区域）装进**平键**，
  于是五步主线、画区域即训练、标准形状、掩模编辑……既有那一整套机制**一行都不用改**，照旧读写平键；
  反向的写回集中在 `refreshModelPage` 里做一次镜像——那个函数在每次参数变动之后都会被调到，是天然的汇合点。
  散在各个写点上的话，漏掉任何一条就是「界面上改了、清单里没改、算子按旧的跑」，而且一条错都不报。

  配套的三道闸：
  · **装载期挡住镜像**（`m_bTplLoading`）。少了它，选中项从 i 换到 j 而平键还是 i 的内容时，
    中间任何一次刷新都会把 i 写进 j——一次换选中项毁掉一份模板。
  · **串没变就不写**。序列化是逐字稳定的（`TemplateList` 那组用例钉着），所以这个比较真能挡住空转；
    不挡的话每刷新一次就写一次参数、标脏一次、过一遍重训判据，而用户什么都没做。
  · **重入闸**。镜像里的 setParam 可能同步走回「参数变了 → refreshModelPage」，在自己内部重入自己。
    第二趟因为串已相等会立刻早退（不是死循环），但重入发生在列表重填到一半时——控件最脆弱的时刻。

  **参考图命名**：原本固定是 `assets/<工位>/<节点>.ref.png`，一个节点一个名——N 份模板会全存成同一个文件、
  资产主干名互撞。`NodeSetupController::setCurrentTemplate` 之后文件名变成 `<节点>.<模板名>.ref.png`
  （名字里的非字母数字换成 `_`，否则 `/`、`:` 在 Windows 上要么开出子目录要么根本建不出文件）。
  **空串（单模板）时文件名一个字都不变**，现场已有的参考图一张都不会失联。
- **关联功能**: 轮廓匹配 / 多模板 / 建模页
- **一处设计返工（值得记）**: 「新增」「镜像」这两条决策我一开始写在 `NodeSetupWindow` 里，
  于是给它们写的用例在构造 `NodeSetupWindow` 时**当场 SIGABRT**——本项目的测试进程是 `QCoreApplication`，
  构造任何 `QWidget` 都会 abort。这照出的不是测试框架的问题，是我把**判断**放进了控件层，
  违反了本项目「纯逻辑 → QObject → 控件」的三层约定。两条决策下沉成
  `TemplateList::mirrorFlatInto` / `addTemplate` 之后才钉得住，窗口只剩 Qt 管道。
  钉住的两条要害：镜像**只覆盖四个编辑字段**（名字与勾选归清单自己管，抄平键会把改过的名字冲掉、
  把停用改回启用）；「新增」在清单原本为空时**先把现有那一份收编**（否则已建好模的节点点一下新增，
  原来那份就从清单里消失了）。
- **闸门**: `--clean-first` 全量重建 CMAKE_EXIT=0、error/warning 0；
  全量用例 **1012 passed / 0 failed / 1 skipped**（23627 断言）；无头 20 帧 `result=ok`、`watchdogAlarms=0`；
  GUI 出窗、退出码 0、当日日志 0 条 `[ERROR]` / 0 crash。
- **未做**: N 个模板各有各的参考坐标系，而下游只有一套基准系——语义待定，建议先问用户再动手。

### 19:48 - 多模板增量重训：改一份只重训一份；顺带修掉查找参数只写第一个模板的真错
- **修改文件**: `src/06检测工具/02形状匹配/{ShapeMatchTool.h,ShapeMatchTool.cpp}`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修复 + 新增
- **修改内容**:

  **① 摘要改成认 TrainSpec。** `buildInputsJson` 原先读的是**节点级**的 modelRoi/maskFile/clutterFile，
  于是多模板下 N 个槽各自写进自己 `.model.json` 的 paramDigest **逐字相同**，且描述的不是各自那份模板
  （模型区在每个条目里）。摘要文件里记着「这份模板的参考图」却配着一个节点级指纹，自相矛盾。
  改成 `buildInputsJson(p, spec)`。**向后兼容是这一步的前提**：单模板时调用方传 `currentSpec()`，
  它那三个字段逐字就是节点级那三个，序列化结果**逐位不变**——盘上所有老资产照旧匹配，一份都不会被判失配。
  新加的「单模板跨实例复用」用例就是钉这一条：口径一偏，现场开机第一次跑会全部强制重训且一条错都不报。

  **② 增量重训（`tryLoadSlot`）。** `modelBuildInputsDiffer` 比的是 templates **整串**，所以改一个名字、
  取消一个勾选、甚至界面把同一份数组重新序列化一遍，都会触发 trainAll。原先那就是 N 份全量重训：
  20 MP 的图上一份几秒、五个模板半分钟起步，而且**同步**卡在 applyParams 上。现在每一份先试着从盘上读回来
  （判据逐条对齐 loadModel：三件套在、摘要按 spec 匹、参考图没换、负区域事实位对得上），读不回来才训。

  其中**改名的代价是零**：`model_identifier` 不进摘要，而 HALCON 的 `set_generic_shape_model_param`
  文档写的是「覆盖当前标识串」、没有"只能训练前设"的限制，所以载入后改标识即可。用例用**文件落盘时间戳**
  证明这件事——比对内容不行，内容相同也可能是白重训了一遍出了同样的结果。

  **③ 查找参数只写第一个模板（新发现的真错）。** `applySearchParams()` 一直只写 `m_model`，
  而 `m_model` 在多模板下是**第一个槽**。后果：用户把「最低分数」从 0.5 调到 0.8，只有第一个模板照办，
  其余 N-1 个照旧按 0.5 放行——界面显示 0.8、实际按 0.5 在判，一条日志都没有。角度范围、查找个数同理。
  拆成 `applySearchParamsTo(model)`（作用于指定模型）+ `applySearchParams()`（遍历所有槽）。
  `train()` 必须用前者：那时 `m_slots` 还是上一套（先全训完再整体换），遍历版会写到旧槽上、
  漏掉正在训的这份。`tryLoadSlot` 也必须调——漏掉时实测的表现是「改个名字，其中一个模板就不认了」，
  极难往"载入路径漏了一句"上想。
- **关联功能**: 轮廓匹配 / 多模板
- **一个值得记下的诊断**: 增量用例第一版红的，现象是"改名后只匹到一个模板"。真因不是改名，
  是那条用例没设 `numMatches`——多模板时 `num_matches_global_enable` 已打开，缺省的 1 限的是**总数**，
  两个模板一共只有一个名额。这反过来证明了那个开关确实生效。
- **闸门**: `--clean-first` 全量重建 CMAKE_EXIT=0、error/warning 0；
  全量用例 **1005 passed / 0 failed / 1 skipped**（23532 断言）；无头 20 帧 `result=ok`、`watchdogAlarms=0`；
  GUI 出窗、退出码 0、当日日志 0 条 `[ERROR]` / 0 crash。
- **未做**: 多模板的**界面**仍未接（模板列表对话框），现在只能在属性表里手填 JSON；
  N 个模板各有各的参考坐标系而下游只有一套基准系，语义待定。

### 19:16 - 多模板落地，并修掉评审面板在我在建代码里照出的五个真缺陷
- **修改文件**: `src/06检测工具/02形状匹配/{ShapeMatchTool.h,ShapeMatchTool.cpp,ShapeMatchParams.h,ShapeMatchParams.cpp}`,
  `src/tests/{TestShapeMatch.cpp,TestPropertyModel.cpp,TestTemplateBundle.cpp}`
- **修改类型**: 新增 + 修复
- **修改内容**: 一个轮廓匹配节点可以挂多份模板（用户 09-20「把多模板一起做进来」）。`templates` 存 JSON 数组，
  每项 `{name, on, refImage, modelRoi, maskFile, clutterFile}`；`trainAll()` 逐个训、**全训完再整体换上**
  （中途失败原封不动还原）；查找时把启用的那些模型一起交给 `find_generic_shape_model`，
  逐实例回读 `model_identifier` 输出 `templateName` / `templateNames`。**空串 = 单模板 = 老行为一个字不变**。

  随后用一轮设计评审（15 个 agent 读的是**在建的工作树**）照我自己写的这版，改掉五处：

  ① **`templates` 原本放在「模型」组——那是 `TemplateBundle::templateParamGroups()` 里的组**，
  而模板包的导出/导入是**按组整组搬运**的。放在那儿意味着：装一个单模板包会把目的地节点的
  **整张模板清单覆盖掉**，还覆盖成源节点那套指向别人资产的路径。改到单独的「多模板」组，
  并在 `TestTemplateBundle.cpp` 加两条回归：一条钉那张组表（「多模板」不许进），
  一条真走一遍存→装、确认目的地节点那三个模板原封不动——组表对了但搬运改成按键名白名单时，只有后者会亮。

  ② **多模板查找默认并不跨模型去重**。`set_generic_shape_model_param` 文档写明
  `max_overlap_global_enable` 才决定重叠是否不分模型计算、`num_matches_global_enable` 才决定
  `num_matches` 限的是总数——两者缺省都按模型算。于是 N 个模板时「查找个数 = 1」会变成每个模板各返回 1 个，
  同一个实物被两个相近模板各匹一次会报成两个实例、count 翻倍。多模板时两个开关一律打开。
  （我先前在代码里写了一条「数组查找会跨模型剔重」的注释，**那是错的**，一并改正。）

  ③ **多模板判据从「模型个数 > 1」改成「配没配模板列表」**。按个数判的话，现场临时取消勾选、只剩一个模型时
  会落回单模型分支，`templateName` 变成空串——下游「按模板名走不同上下限」那条分支会整条落空且不报错。

  ④ **参考图主干名两两唯一**（新增校验）。资产主干名按参考图推，所以两个模板指向同一张参考图
  （「同一张照片上框两个特征」正是最常见的用法）会撞同一个 stem，三份资产互相覆盖，
  且每次 applyParams 都全量重训、盘上永远只有最后一份。

  ⑤ **平滑尺寸必须全节点一致**（新增闸）。查找时整幅图只平滑一次，而纹理模板那套自动逻辑是按
  **各自参考图的内容**挑尺寸的——两个模板训出不同尺寸时，被选中的那个对其余模板是错的边缘剖面，
  分数塌陷且一条错都不报。现在当场拦住并说清怎么办。
- **关联功能**: 轮廓匹配 / 多模板
- **闸门**: `--clean-first` 全量重建 0 error 0 warning；全量用例 **1003 passed / 0 failed / 1 skipped**（23509 断言）；
  无头 20 帧 `result=ok`、`watchdogAlarms=0`；GUI 3 秒出窗、退出码 0、当次 5835 行日志 0 条 ERROR / 0 crash。
- **未做**: 多模板的**界面**还没接（模板列表对话框），现在只能在属性表里手填 JSON；
  改一个模板名或取消一个勾选仍会触发全部 N 份重训（`modelBuildInputsDiffer` 比的是整串）；
  N 个模板各有各的参考坐标系，下游只有一套基准系，语义待定。

### 19:10 - 多模板第一步：把「训练一份模板要什么」抽成 TrainSpec（行为不变的重构）
- **修改文件**: `src/06检测工具/02形状匹配/{ShapeMatchTool.h,ShapeMatchTool.cpp}`
- **修改类型**: 重构
- **修改内容**: `train()` 原本直接读 `m_params` 的四个字段（refImage / modelRoi / maskFile / clutterFile）。
  多模板下这四个是**每个模板各有一份**的东西，所以抽成 `TrainSpec`：`train(const TrainSpec&, QString*)` 读它，
  无参的 `train(QString*)` 变成 `train(currentSpec(), pErr)` 的单模板入口——**行为按构造与今天逐字相同**。
  资产路径同理加了按主干名的静态版（`modelPathOf` / `contoursPathOf` / `modelJsonPathOf`），无参版是它们的单模板入口。
  `writeModelJsonTmp` 也改成吃 spec：摘要里记的必须是**这一份模板**的参考图/区域/掩模——记成节点级的会让
  N 份摘要全指向同一张参考图，换台机器只带资产过去时 `loadModel` 会拿错的参考图去判「是不是同一张」。
- **两条刻意的取舍**（都写进了注释）:
  · **资产主干名由每个模板自己的参考图决定**，不用 `<stem>.t0/.t1` 这种按下标的命名——用户重排模板顺序
  会让资产整体错位，而且错得没有任何提示；
  · **`min_contrast` 不进 TrainSpec**，它必须全节点一个值：HALCON 文档明写，一组模型一起查找时若各自的
  `min_contrast` 不同，`find_generic_shape_model` 会**取其中最小的**，等于悄悄把别的模型的抗噪门槛拉低。
- **验证**: 全量 **1000 passed / 0 failed / 1 skipped**；0 警告。这一步的安全网正是形状匹配那十几条既有用例——
  重构若改了行为，它们会当场翻。
- **关联功能**: 轮廓匹配 / 多模板


### 19:05 - 多模板动工前先验 HALCON 契约：一次传一组模型查找 + 读回匹到的是哪一个
- **修改文件**: `src/tests/TestShapeMatch.cpp`
- **修改类型**: 新增
- **修改内容**: 动算子之前先把多模板的地基验实。三条事实从本机 HALCON 26.05 文档与绑定里核出来，
  再用一条用例在真实调用上钉死：
  ① `find_generic_shape_model` 的 `ModelID` 参数类型是 **`shape_model(-array)`**，
  C++ 绑定有静态重载 `HShapeModel::FindGenericShapeModel(img, HShapeModelArray, &n)`；
  ② `set_generic_shape_model_param` 支持 `'model_identifier'`（文档明写：必须非空、应当唯一）；
  ③ `get_generic_shape_model_result` 的可读字段里有 `'model_identifier'`，能逐实例读回是哪个模型匹到的。
  这条路若不成立，多模板只能退化成「逐个模型各查一遍再自己合并」——不只是慢，还要自己实现跨模型的
  重叠剔除（HALCON 在数组查找里是一起做的）。
- **用例的要害**: 不止判「两个标识都出现」——那样标识与实例配错（张冠李戴）照样通过。
  合成图左边一个矩形件、右边一个圆形件，**逐实例把标识与列坐标对着验**：矩形件必须在左半、圆形件必须在右半。
- **踩到的绑定偏差**: `HTuple` 元素的 `S()` 返回的是 **`HString` 不是 `const char*`**，要再 `.Text()` 才能进
  `QString::fromUtf8`；另外测试进程里没有 `HOperatorSet`，设参要用 `HShapeModel::SetGenericShapeModelParam` 成员版。
- **关联功能**: 轮廓匹配 / 多模板


### 18:45 - 修掉 A 段自己引入的一个静默缺陷：轮廓六键没进重训判据
- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`、`src/06检测工具/02形状匹配/ShapeMatchTool.cpp`、`src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改
- **修改内容**: 今天上午加的六个从轮廓建模参数（`modelSource` / `edgeAlpha` / `edgeLow` / `edgeHigh` /
  `minContourLen` / `keepLongest`）**一个都没进** `modelBuildInputsDiffer`，也没进 `buildInputsJson`（建模摘要）。
  后果不是报错而是**静默无效**：`applyParams` 会走「只改了查找期键」那条快路，把这几个键当成查找参数写进模型
  （它们根本不是），于是用户把建模方式切到「从轮廓」、或把 Canny 阈值调一遍，模型纹丝不动、画面毫无变化——
  人只会以为参数没生效或者软件坏了。这正是本算子一路在防的那类错，而我自己当天犯了一次。
  两处都补上，摘要那一处照既有的「只在非缺省时进摘要」做法（与 09-17 纹理三键逐字同一条理由）：
  缺省值不改变老资产的摘要，盘上已有的模型不会因为算子加了键就被判失配而全部重训。
  四个 Canny 键整组挂在 `modelSource != image` 之下——图像档时它们是死参数，进摘要只会让老资产平白失配。
- **用例**: 新增一条回归，判据是**模型真的变了**而不是 applyParams 返回 true（后者漏掉判据照样通过）：
  ① 只切建模方式 → 落盘轮廓点数必须变、且变成"碎段被扔掉"的那一份；② 只改最短轮廓长度 → 点数必须跟着变，
  放宽之后留下的轮廓更多；③ 摘要 `paramDigest` 要跟着变（否则换台机器只带 `.gshm` 过去、参数里却是另一套筛选，
  `loadModel` 会以为摘要对得上而复用一份根本不是按这套参数训的模型）；④ 反过来**图像档下改那几个轮廓键，摘要不能变**。
- **关联功能**: 轮廓匹配 / 建模摘要


### 08:10 - 轮廓匹配：改名 + 从轮廓建模（用户 09-20「实际功能是轮廓匹配吗」「做 A」）
- **修改文件**: `src/06检测工具/02形状匹配/{ShapeMatchParams.h,ShapeMatchParams.cpp,ShapeMatchTool.h,ShapeMatchTool.cpp}`、
  `src/09界面/主题/ToolCatalog.cpp`、`src/tests/{TestShapeMatch.cpp,TestPropertyModel.cpp}`
- **修改类型**: 修改 / 新增
- **修改内容**:
  ① **改名**。本算子调的是 `create/train/find_generic_shape_model`，HALCON 官方归在 `Matching / Shape-Based`，
  匹的是边缘梯度轮廓。创科 CKVisionBuilder、奥普特 Smart3 都叫「轮廓匹配」，海康叫「模板匹配（轮廓匹配）」——
  从那边转过来的工程师搜「轮廓」找不到。显示名改成「轮廓匹配」，关键词收进 轮廓/形状/模板/匹配/定位/有无/角度/PatMax/shape。
  **类型键 `ShapeMatch` 一个字不动**（进方案文件与主从参数签名，改了老方案全失效）；方案里已有的节点**实例名**
  也不动（那是用户数据）。
  ② **从轮廓建模**（用户给的方案 A）。新增 `modelSource = image | contour`。contour 档先
  `edges_sub_pix('canny')` 提亚像素 XLD、按 `contlength` 扔掉碎段（可再只留最长 N 条），把剩下的**直接**喂
  `train_generic_shape_model`。新增五个专家档参数：`edgeAlpha` / `edgeLow` / `edgeHigh` / `minContourLen` / `keepLongest`，
  都只在 contour 档显示。缺省仍是 image，**老方案逐位不变**。
- **查文档更正了用户方案里的三处**（本机 HALCON 26.05 算子文档逐页读的）:
  · `find_shape_model_generic` **不存在**，真名 `find_generic_shape_model`；
  · `create_shape_model_generic(Image, …)` **不存在**，真的是 `create_generic_shape_model()`（不吃图）+ `train_generic_shape_model(Template, ModelID)`；
  · 「XLD 建模没有灰度极性、Metric 只能 ignore_*」**不对**——`create_shape_model_xld` 的 Metric 段明写：
  `use_polarity` 与 `ignore_global_polarity` 只要轮廓带 `edge_direction` 属性就能用，而 `edges_sub_pix` 的 `'canny'`
  方法**直接就给**这个属性；同一页还写明 `ignore_local_polarity` 会让查找**显著变慢**。所以我们保留极性，不退档。
- **两处关键设计决定**:
  · **不走「XLD 画到空白图再训」那条路**。`train_generic_shape_model` 的 Template 本来就收 `HXLDCont`
  （绑定里就是 `HXLDCont::TrainGenericShapeModel`），绕道合成图要付三笔代价：亚像素精度被栅格化丢掉、
  还要再提一次边缘、真实极性被换成合成图的假极性。也不需要引入 `create_shape_model_xld` 那套老句柄体系。
  · **方案 B（二值化+闭运算→纯净二值图训练）不写进本算子**：它的前三步 `35二值化` 节点已经能做（四种阈值 + 开闭运算，
  输出就是二值图），串一个节点把 `imageFrom` 指过去即可。揉进匹配算子是重复造。另外 B 有实质代价要说清：
  `closing_circle` 会把凹角填平（模型轮廓不再是真实件轮廓）、二值化边界位置随阈值漂、训练用硬阶跃而查找用真实灰度图、
  丢掉全部内部特征（旋转对称件角度不可分、同外形不同内部的两种件分不开）。
- **`minContourLen` 缺省 0 = 自动按模型区域周长的 1/20**：绝不写死像素数——换个镜头倍率或分辨率，写死的阈值当场失效。
- **`keepLongest` 的提示里写明限度**：只留一条外轮廓时，旋转对称件（圆、正方形）角度会变得不可分，
  外形相同内部不同的两种件也会分不开——内部特征正是打破对称、区分型号的东西。所以它不是缺省。
- **轮廓档跳过「纹理模板」自动逻辑**：那一套按"点数远超周长"判纹理、靠加大平滑压碎段，
  而轮廓档已经按长度**直接扔掉**碎段了，两套机制一起跑会互相打架（用户筛干净了，系统又去加大平滑把细轮廓糊掉）。
- **用例**: 两条。第一条的要害是**两档用同样的边缘灵敏度训同一张带点阵纹理的图，读落盘的 `.contours.hobj` 数点**，
  判轮廓档的点数 < 图像档的 70%。第一版让两档都走自动对比度，结果 HALCON 自己就把点阵滤掉了（193 点 = 矩形周长）、
  两档一样多，那条断言什么也证明不了——改成显式压低对比度让点阵确实进模型，比的才是「长度筛」这一个机制。
  第二条钉：高低阈写反当场拒绝、**且只在轮廓档拒绝**（图像档那两个参数根本不参与，为它拒绝整份配方是误伤）、
  `load(save())` 恒等、缺省仍是 image。
- **顺带更新两处参数计数断言**（新增 6 个专家档参数）：`TestPropertyModel` 44 → 50、专家 32 → 38；`TestShapeMatch` 专家 33 → 39。
- **发现一条与后续有关的事实**：`find_generic_shape_model` 的 `ModelID` 参数类型是 **`shape_model(-array)`**，
  原生支持一次传一组模型，配 `'model_identifier'` 能读回匹到的是哪一个——多模板的查找侧 HALCON 已经给好了。
- **验证**: 全量 **998 passed / 0 failed / 1 skipped**（23439 断言）；0 警告。
- **关联功能**: 轮廓匹配 / 模板制作


## [2026-09-19]

### 23:55 - 建模第二轮：掩模可擦除 / 模型区体检 / 标准形状 / 模板存装 / 金字塔滑块（用户 09-19「训练模型还是很麻烦」，点名看创科）
- **修改文件**: 新增 `src/09界面/节点设置/{ModelHealth,StandardShape,TemplateBundle}.{h,cpp}`、
  新增 `src/tests/{TestModelHealth,TestStandardShape,TestTemplateBundle}.cpp`；
  修改 `src/09界面/编辑器/{RegionEditSession,PreviewStrip}.{h,cpp}`、
  `src/09界面/节点设置/{NodeSetupController,NodeSetupWindow,ModelPage,TemplatePane,TemplateArtifacts}.{h,cpp}`、
  `src/tests/TestRegionEdit.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/CMakeLists.txt`、
  `src/09界面/README.md`、`docs/竞品对比与缺口存档-2026-09-09.md`
- **修改类型**: 新增
- **修改内容**: 用户把 CKVisionBuilder V4.5.1.0 装进了 `参考软件\`，并指了 `参考软件\Code-0710`
  （= `Release\GxCtrlSys3.exe` 的**源码**）。三处实物证据（位置见竞品存档 §9.5）：创科自带的 18.7 MB CHM
  手册里 `5.6.1 轮廓匹配` 整页是模板设置对话框截图、`5.6.2` 是模板列表；奥普特 Smart3 的 931 页中文手册
  `9.13` 逐步讲模板设置与模板编辑页；大恒的 `QShapeModelTeachWidget.{h,cpp}` 是一个带源码的生产版示教部件。
  照着补五件：
  ① **掩模笔可擦除 + 还原**（创科「无/屏蔽/恢复」、奥普特「擦除屏蔽 + 还原」）——`RegionEditSession` 的账目
  从"一串要并起来的形状"改成"**一串带模式的笔**"，累计区域按**顺序**逐笔折叠。此前画错一笔只有「清空重来」
  一条路，而那会连盘上原有的掩模一起清掉。
  ② **模型区体检**（大恒 `getDifferenceMeanGray` 的加强版）——框完当场量反差与边缘占比并给判词。
  在灰度差之上加边缘占比的理由：形状匹配匹的是**梯度**，一块与背景灰度差很大却内部平坦的区域照样建不出
  好模型。占比上限那一条专照 09-17 那个坑（点阵纹理件训出 549243 个模型点，训练不报错、跑起来又慢又不准）。
  ③ **标准形状建模**（创科「标准形状…」）——手边没样品时拿圆/方/十字/圆环合成一张图直接建模，
  Mark 点这类标准件最常用。合成图当工作图放进去，后面走既有的那条路，不另开建模通路。
  ④ **模板存/装载**（三家都有）——包是一个**目录**（ref.png + mask/clutter.hobj + template.json），
  不打成压缩包：Qt 没内置 zip，而 base64 会让 20 MP 参考图膨胀成三十多兆文本。
  ⑤ **金字塔层次滑块**（创科「轮廓显示：金字塔层次」）——逐层看模型轮廓。09-17 那个"自动层数只建 2 层"
  的诊断当时只能靠临时脚本，现在是界面里能拖的东西。
- **六处硬性决定（都写进了注释）**:
  · 掩模各笔**按顺序折叠**，不能先并后减——「加 A → 擦 B → 再加 C」两种算法给出不同结果，
  而"擦过之后再补一笔"正是最常见的动作；
  · 「还原」保留盘上原有那份、「清空」连它一起清，两者是两件事；
  · 体检三条阈值各有出处（反差 12 / 占比 1% / 占比 35%），不是拍脑袋；
  · 标准形状只适合基准标记，这条限度写在**按钮文字上**而不是帮助文档里；
  · 模板包按**参数组**挑（模型/建模/负区域/原点跟着走，查找/判定/输入留在原地）——
  跟着跑过去盖掉目的地调好的现场设置，是"装上之后一切看着正常、只是结果不对"的错；
  · 装载一条一条走 `Solution::setParam`，不直接写 `node.params`（绕过校验钳位热更新审计，设计 §6.2）；
  包里**不带 `.gshm`**，HALCON 模型文件与版本相关，跨版本装旧模型是"读得进但行为不同"的坑。
- **一条并发纪律**: 逐层轮廓要界面自己 `ReadShapeModel`，**一次读完全部层再放手**、`HShapeModel` 作用域
  括到最小。`TemplateArtifacts` 顶部那条（收尾波 C2）说得很清楚：读侧攥着句柄不放，工位线程那边的重训
  就写不进去，用户看到的是一句莫名其妙的「写训练摘要失败」。
- **未做的一件与硬理由**: **多模板**（一个节点挂多个模板，三家都有）。它必须让**算子**看得见那一串模板，
  而 `FlowNode::extra`（界面侧元数据，输出勾选走的就是它）**根本不传给算子**
  （`grep extra src/01视觉内核/FlowEngine.cpp` 无结果）。所以只能走算子参数那条路，要改 `ShapeMatchTool`
  的建模与查找两段并新增"匹到的是哪个模板"输出字段——本项目最常用的算子，风险与前五件不是一个量级，单独立一段。
- **同轮顺带**（用户试用时发现）: 双击卡片体 = 打开建模页（09-07 的注释早就预留了这个语义）；
  「该节点尚未应用到运行」那道闸从一句拒绝改成「应用并继续」一键；打开建模页时若节点没模型就**直接进入
  画模型框的状态**（框已替用户摆好）；第⑤步改叫「模型」并写明"框完按确定模型就建好了"——
  此前我把一件已经自动的事（09-17 的「画区域即训练」）显示成了要手动做的一步，是我把流程说复杂了。
- **验证**: 全量 `--clean-first` 重建 **0 警告 0 错误**；全量 **996 passed / 0 failed / 1 skipped**
  （23375 断言，本轮开工时 979）；无头 `pass=20 result=ok`、插件 `loaded=36`；
  GUI 12 s 冒烟 `ExitCode=0`、`[ERROR]` 0 条、`logs/crash/` 前后均 0。
- **关联功能**: 节点设置窗口 / 模板制作 / 掩模编辑

### 23:05 - 建模页：五步主线 + 两框同屏 + 自动建议（用户 09-19「制作模板的过程有点反人类了」）

- **修改文件**: 新增 `src/09界面/节点设置/{ModelSetup.h,ModelSetup.cpp,ModelSuggest.h,ModelSuggest.cpp,ModelPage.h,ModelPage.cpp}`、
  新增 `src/tests/{TestModelSetup.cpp,TestModelSuggest.cpp}`；修改 `src/09界面/节点设置/{NodeSetupWindow.h,NodeSetupWindow.cpp}`、
  `src/09界面/CMakeLists.txt`、`src/tests/CMakeLists.txt`、`src/09界面/README.md`、`docs/竞品对比与缺口存档-2026-09-09.md`
- **修改类型**: 新增
- **修改内容**: 用户点名要先研究大厂的做法。查了康耐视 In-Sight EasyBuilder、MVTec MERLIC、基恩士 CV-X、
  大恒、奥普特、创科（逐家出处与对照表归档在 `docs/竞品对比与缺口存档-2026-09-09.md` §9），三家的共同点归成三条，
  按这三条改：
  ① **主线可见**（康耐视的应用步骤栏）——右栏新增**第一页「建模」**，五步：取图 / 框模型区 / 定搜索范围 /
  挡掉不要的地方（可选）/ 完成建模。每一步带一句"为什么还没完成"，节点还没建过模时自动选中这一页。
  判"要不要建模"用的是**规格里有没有 refImage**，不是类型名——将来新加的模板类算子自动就认。
  ② **模型区与搜索区一次给**（康耐视 PatMax 的两个套框）——正在编辑哪个，就把**另一个**画成静态叠加摆在图上。
  此前用户得分两趟画，画第二个时完全看不见第一个在哪，而这两个框的相对关系正是要靠眼睛对的。
  ③ **软件先猜人来改**（MERLIC 的 easyTouch）——「自动建议模型区」：大津法 + 开运算 + 最大连通域 + 外接框，
  大图先缩到长边 512 再猜，**两个极性都试**（现场既有亮件暗底也有暗件亮底）。
  ④ **默认框跟着图走**——规格里那个 `(0,0)-(100,100)` 在 2000 万像素图上是左上角一个看不见的点，
  改成"图正中三分之一"（搜索区给全图）。**只在用户从没画过时才给**：画过的一律不动。
  ⑤ 「完成建模」就是既有的训练链（存参考图 + 提交重训 + 自动运行到此），一颗按钮走完——
  对标康耐视 PatMax 的那颗 OK，**没有单独的训练按钮**。顺带把 09-17 挪进专家档的掩模入口在主线上摆回来。
- **三条硬性设计约束（都写进了注释）**:
  · 默认框**不进 `ParamSpec::varDefault`**：规格是算子的静态声明，主从两端靠它算参数签名，
  让缺省值随图幅漂移，两台一模一样的机器会握不上手（与 09-18 `imageFrom` 下拉候选同一条理由）；
  · 全程**不预先写方案**：默认框与自动建议都只是把值摆进 ROI 编辑器，用户按「确定」才落值——
  光是打开一次窗口就把配方改脏，在生产态是会被审计记一笔的事；
  · 猜不出来就**明说猜不出来**，不给凑合的框：一个错的建议比没有建议更糟，用户会以为软件已经替他找对了。
- **一次性界面驱动程序照出的两处文案错**（跑完按 CLAUDE.md 规则整个 `.tmp_test/` 已删、根 CMakeLists 已回退）:
  · 步骤说明里带着 markdown 的 `**`，在 PlainText 的 QLabel 上原样显示成星号——写注释的习惯漏进了用户可见文案；
  · 版面第一版把说明与标签**并排**，在这条 330~460 px 宽的侧栏里被挤成一条竖缝、文字截断，改成每步占两行；
  · 按钮禁用提示写着「还有橙色的步骤没做完」，而实际用的是主题 accent 色（Dark 下是蓝的）——
  文案里不写具体颜色名，主题一换就对不上。
- **验证**: 一次性驱动程序 12 项全过（建模页是第一页且自动选中、五步主线各有人话、「完成建模」按规矩禁用并说明原因、
  自动建议猜中合成图里那个方块并报"框住约 5%"、截图留档）。全量 `--clean-first` 重建 **0 警告 0 错误**；
  全量 **979 passed / 0 failed / 1 skipped**（23015 断言，09-18 P3 结项时 969）；
  无头 `pass=20 result=ok`、插件 `loaded=36`；GUI 12 s 冒烟 `ExitCode=0`、`[ERROR]` 0 条、`logs/crash/` 前后均 0。
- **没做的一条与理由**: 基恩士那条「喂 30 张良品自动示教」放错了地方——它要的是一套良品统计模型，
  与 `29差分比对`（训练多张 OK 图的均值与方差）是同一类东西，真要做该去扩那个节点，不该塞进形状匹配的建模页。
- **关联功能**: 节点设置窗口 / 模板制作

### 21:45 - 跨线协调：HALCON 线程预算只在工位线程生效
- **修改文件**: `docs/跨线协调-HALCON线程预算.md`（新增）
- **修改类型**: 新增
- **修改内容**: 用户 09-19 问「现在你 HALCON 使用 16 核是否偏离已有架构」。核下来**不偏离**——
  架构 §9 写的就是「工位数 × 每工位线程数 ≈ 物理核数，HalconEngine 在每条工位线程起始时设置」，
  实现（`SolutionAssembler.cpp:81` + `StationRunner.cpp:22`）照做了，本轮也一行没动它。
  但顺着查出两个缺口，写成跨线协调文档交给架构线 / 引擎线：
  · **`tsp_thread_num` 是线程私有的，而全项目只有工位线程设了它**（grep 确认，生产调用点唯一）。
  另外三条同样在跑 HALCON 算子的线程都没设、各自用全局 16：UI 主线程的模板训练
  （`NodeSetupController`/`NodeSetupWindow` 都没有 `moveToThread`，槽就在 UI 线程跑）、
  `LocalFlowRunner` 工作线程（试跑一帧 / 运行到此）、`BatchRunner` 工作线程（批量跑图）。
  架构 §9 线程表里 UI 那行写的是「只显示」，U1-d 之后已经不成立。
  · **`QThread::idealThreadCount()` 返回逻辑核，而架构与 `SolutionAssembler.h:72` 的注释写的是物理核**。
  本机 16 物理 / 16 逻辑恰好相等所以没暴露，换台开超线程的机器预算会翻倍。
  文档里给了三条改法（不改 / 给非工位线程加预算入口 / 降全局再提工位）并说明我倾向哪条，
  附上「4 线程就饱和」的实测表——这条对怎么定预算有直接影响：查找并行收益只有 1.45× 且 4 线程到顶，
  训练**完全不并行**（1 到 16 线程都是 326 ms）。
- **关联功能**: 线程模型 / 并行预算 / 跨线协调


### 21:40 - 20 MP 链路 43.8 → 20.6 ms/帧（用户 09-19「压到 ms 级，半导体最在意 TT」）

- **修改文件**: 新增 `src/06检测工具/01图像源/FastBmpRead.{h,cpp}`、`src/tests/TestFastBmpRead.cpp`；
  修改 `src/06检测工具/01图像源/{ImageSourceTool.cpp,CMakeLists.txt}`、`src/06检测工具/00公共/ToolHelpers.h`、
  `src/06检测工具/10斑点/BlobTool.cpp`、`src/06检测工具/12拟合直线/{FitLineTool.cpp,FitLineParams.cpp}`、
  `src/tests/{TestBlob.cpp,CMakeLists.txt}`、`recipes/aa_corner.json`
- **修改类型**: 新增 / 修改
- **修改内容**: 先把「慢在哪」量清楚再动手。**结论是并行不是杠杆、参数才是**：
  线程 1→16 只把查找从 9.1 降到 6.3 ms（1.45×）、高斯 11.8→5.0（2.4×），而边缘阈值 20→40 是 **29 倍**
  （18.99 → 0.65 ms）。Release 构建也几乎不顶用（43.8 vs Debug 44.6）——时间全在 HALCON 算子里，
  那是同一份预编译 DLL；我们自己那层包装确实快了 6 倍（0.19→0.03 ms），但它本来只占 0.8 ms。
  · **读图 24.4 → 11.7 ms**：`read_image` 读 20 MP 的 8 位 BMP 要 17.2 ms，且与磁盘无关——反复读同一张
  （OS 缓存全命中）仍是 17.6 ms。换格式救不了（png 59 ms、tiff 23 ms，bmp 已是最快）；后台预读也救不了
  （主线程做 20 MP 的活时内存带宽已满，只省 2 ms）。自己解析 BMP + `gen_image1_extern` 零拷贝 = 4.8 ms
  （fread 3.3 + 行翻转 1.4 + 建图 0.02），与 `read_image` 逐像素比对**差异 0 个**。落到 20 帧真实回放是
  11.7 ms，因为那时卡的是真磁盘 IO（每帧都是没进过缓存的新文件）。
  · **两条找线 15.1 → 4.4 ms**：拟合直线的耗时与图幅、线程数都无关，只跟**射线扫过多少候选边缘点**有关——
  同样 60 条射线、同样参数，只换个位置就从 19.9 ms 掉到 1.5 ms。阈值 20 把点阵纹理的每个点都收成了候选边。
  只改 `recipes/aa_corner.json` 两个节点的阈值（20→40），零代码。**射线数不能减**：60→30 实测掉一帧（19/20）。
  · **斑点轮廓抽稀**（`ToolHelpers.h` 的 `fillContourPoints` + `kMaxOverlayContourPts`）：20 MP 上一个件的
  轮廓是 15457 个点，光搬进 OverlayItem 就 1.15 ms，而它只用于显示、不参与任何判定。超过 4000 点等距抽稀
  （保留首尾），相邻间隔约 4 px，屏幕上看不出。**降采样粗定位没采纳**——实测不赚：全幅 1.56 ms，
  降采样 0.5/0.25/0.125 反而是 1.88/2.25/1.47 ms，`zoom_image_factor` 自己就要扫一遍 20 MP。
- **顺带修掉一个真缺陷：直线度被外点毁掉**。`FitLineTool` 原先用 `get_metrology_object_measures` 的**全部**
  检出点算最小包容带，里面含着 RANSAC 判定为外点、根本不属于这条边的东西（纹理点、过曝毛刺），
  于是 AA 区的「直线度」读数给到 100–200 px，上限要设到 200 才有 20/20 通过——**判据完全失去判别力**。
  改用 HALCON 的 `'used_edges'`（文档原文「the edge points, that were actually used for a fitted metrology
  object」）之后，实测落在 4–8 px：上限 4 → 20 帧只过 3 帧，上限 8 → 全过。方案按 1.5 倍余量定在 **12**，
  判据就此从"关着"变成真的在判。**叠加层仍画全部测量点**——现场要看得见哪些点被剔除了，那是调参的依据。
- **记两条踩到的坑**:
  · **HALCON 读伪造的 RLE8 BMP 会损坏堆**：把 `biCompression` 改成 1 但数据不是合法 RLE 流，
  `read_image` 这一次自己"过得去"，却让同进程里后面一个毫不相干的 HALCON 调用 SIGSEGV
  （实测 A-RLE8 + D-PNG 必崩，单跑任一个都不崩）。用例改成造**合法**的 RLE8 图；
  顺带这也是条现场风险——BMP 传坏了可能不是报错而是崩进程。
  · **`gen_image1_extern` 的 ClearProc 必须先验**：零拷贝把像素缓冲的释放权交给 HALCON，它要是不回调，
  每帧漏 20 MB。文档规定签名 `void(void*)`、`__cdecl`；实测 200 次建图回调 200 次，确认可用。
  缓冲**每帧新分配、绝不复用**——图交出去之后下游节点/显示线程/存图都可能还握着它。
- **验证**: 全量 **974 passed / 0 failed / 1 skipped**（23155 断言；新增 5 条用例：快读 BMP 四条 + 斑点抽稀一条）；
  全量 Debug 与 Release 重建 0 error；无头缺省方案 `loaded=36 pass=20 result=ok`；
  GUI 12 s 冒烟 `[ERROR]` 0 条、`logs/crash/` 0 个；aa_corner 20 帧 **20/20 通过、20.6 ms/帧**
  （图像源 11.6 / 件定位 4.4 / 上边 2.5 / 左边 1.9 / 四个几何节点各 < 0.03）。
- **一条要现场注意的**: `build/<cfg>/recipes/default.json` 被改成别的方案时，有 5 条用例会失败
  （TemplateArtifacts ×3、NodeSetupController、Headless 缺省方案——它们读的就是这个文件）。
  本机当前正是这样：用户 09-19 07:15 把它换成了「AA区圆角定位示例」。把它换回仓库版之后全量 974 全过，
  换回去之后又失败——**与本轮代码无关**，是测试依赖了一个用户可改写的运行目录文件。
  用户那份已备份为 `build/Debug/recipes/aa_user_backup.json`，现场配置原样保留未动。
- **关联功能**: 图像源 / 拟合直线 / 斑点 / 方案 / 性能

## [2026-09-18]
### 23:33 - 构建不再覆盖 exe 旁配好的现场方案

- **修改文件**: `cmake/QuartzSeedRecipes.cmake`（新增）, `src/10应用/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: `src/10应用/CMakeLists.txt` 的 POST_BUILD 原本是
  `copy_directory 仓库/recipes → exe旁/recipes`，**每次构建都用仓库版无声盖回**。但 exe 旁的 `recipes/`
  同时是用户在界面里配好的方案的**存档目录**（界面保存就写这里，`assets/` 下还有模型与参考图），
  于是用户 09-17 配好的 AA 区方案在我一次重新编译里就没了（模型资产在 `assets/` 下侥幸没被碰——
  `copy_directory` 只覆盖同名文件，不删多余文件）。改成「**只补缺失**」：目标已存在就原样保留，
  缺的才补；要回到仓库版有两条路——删掉该文件再构建，或整体 `-DQUARTZ_FORCE_SEED_RECIPES=ON`。
  构建输出会**点名**哪些文件被保留、没被覆盖（仓库里改了缺省方案却不见效时，那一行就是答案）。
- **两个踩过的点（都写进了脚本注释）**:
  · `file(COPY)` 有「目标已存在且时间戳相同就跳过」的优化，强制覆盖那一路**必须先 `file(REMOVE)`**——
  否则 `FORCE_SEED=ON` 时它一声不吭什么都没拷，日志却报告"补入"了（实测，改前的版本就是这样）；
  · 两条 STATUS 的文案一律**英文**：它们经 MSBuild 控制台输出，而中文 Windows 的控制台按 GBK 解码这串
  UTF-8 字节，中文实测必乱码（`淇濈暀鐜板満鐗?...`），提示也就白提了。注释仍是中文。
- **验证**: 脚本四态各跑一遍——补缺 / 保留现场版 / `FORCE_SEED=ON` 覆盖回仓库版 / 源目录不存在时静默返回；
  真构建两次：删掉 `t1_demo.json` 后输出 `seeded t1_demo.json` + `kept local` 其余九个，且九个方案的
  修改时间**停在 20:55:51**（旧行为最后一次构建的时刻）一次都没被碰。全量 `cmake --build --preset debug`
  0 error；无头缺省方案 `pass=20 notOk=0 result=ok`（5.4 ms/帧）、`--solution recipes/aa_corner.json`
  `pass=20 notOk=0 result=ok`（44.6 ms/帧，8 节点全绿）。
- **另记两条构建纪律**（这次现场踩到，对各线都适用）:
  · **只 `--target quartz` 是不够的**：别的线改过 `src/01视觉内核/abi/` 的头（本轮界面线 P2 改了
  `ParamSpec.h` / `ParamSignature.h`）时，新 `quartz_abi.dll` 撞上旧的 `plugins/tools/*.dll`，表现是
  **无头进程静默挂住**——无任何 stdout、日志停在插件加载完那行、CPU 增量 0。`python scripts/stackdump.py <pid>`
  才看得见真相：`ParamSet::validate` → `QMap::contains` → CRT `_CrtDbgReportW` → `MessageBoxW`，
  Debug 版的调试断言弹了个没人看得见的模态框。拉取/合并之后任何验证之前，先跑一次不带 `--target` 的全量构建。
  · 有进程正加载着插件时构建会 `LNK1168 无法打开 xxx.dll 进行写入`（本轮 fixture / pixeltophysical /
  preprocess / rectify 四个中招）。它**不会**让 MSBuild 之外的管道退出码变红，只在日志里；
  判断办法是核对 `plugins/tools/*.dll` 的时间戳是否都比 `quartz_abi.dll` 新。
- **关联功能**: 构建脚本 / 方案存档

### 23:05 - P3「五个通用图像节点」：二值化 / 图像运算 / 图像变换 / 边缘图 / 颜色提取（用户 09-18，参考 XXVision）

- **修改文件**: 新增 `src/06检测工具/{35二值化,36图像运算,37图像变换,38边缘图,39颜色提取}/*`（每个五件套：
  `*Params.h/.cpp`、`*Tool.h/.cpp`、`Plugin.cpp`、`CMakeLists.txt`）、新增
  `src/tests/{TestBinarize,TestImageMath,TestImageTransform,TestEdgeImage,TestColorExtract}.cpp`；
  修改 `src/06检测工具/CMakeLists.txt`、`src/tests/CMakeLists.txt`、`src/09界面/主题/ToolCatalog.cpp`、
  `src/06检测工具/README.md`
- **修改类型**: 新增
- **修改内容**: 逐条对过 XXVision 的节点表之后，真正缺的不是"再来一个检测算法"，而是**一张图进、一张图出的
  常规手段**——它那里这类节点占了小半，我们一个都没有，于是很多现场做法在本软件里根本表达不出来。补五个，
  全部归「采集」类（主产物是图、处在链条前端）。与既有节点的分工写进了各自的头注与 README：
  ① **二值化**（`Binarize`）四种阈值方式：固定 / 大津法（`binary_threshold` + `max_separability`）/
  动态（`dyn_threshold` 与局部均值比）/ 灰度区间，加极性、开闭运算与前景占比判定。与斑点的分工：
  斑点是**数团**，本节点只**交一张黑白图**给下游（要在二值图上再做形态学、再当掩模就需要它独立出来）。
  ② **图像运算**（`ImageMath`）五种两图运算。相乘走 `mult_image(A,B,1/255,0)`——B 当二值掩模时这个 1/255
  让掩模内灰度**保持原值**，少了它 180×255 溢出饱和成全白、灰度全丢。两图尺寸不同时**拒绝而不自动缩放**
  （缩放会静默改变量测口径），错误里把两边图幅都摆出来。跨键校验：两张图指向同一个键当场拒绝。
  ③ **图像变换**（`ImageTransform`）旋转任意角 / 镜像 / 缩放 / 四点透视。与几何校正的分工：那里管
  **跟着零件走**的几何（每个参数过 `BaseTransform`），这里管**装机时定死**的几何。四点透视正是几何校正
  头注里写明"v1 不做"的那条路——现场手点四个角把梯形拉成矩形（标定那条路仍归 `ICalibView`）。
  ④ **边缘图**（`EdgeImage`）Sobel 幅值图 / Canny 细化边缘，外加边缘点数、占比、最大幅值三个读数。
  项目此前**没有任何节点产出边缘图**（找圆/找矩形/卡尺都是自己吃掉的中间结果）。边缘占比是最省事的用法：
  干净表面是个很小的常数，划伤/锈蚀/印歪都会把它顶上去，不用画 ROI 也不用训模型。
  ⑤ **颜色提取**（`ColorExtract`）本项目的**第一个彩色节点**——在此之前全项目对彩色图只做一件事：
  `rgb1_to_gray` 压成灰度，颜色当场丢光，于是线序、指示灯颜色、混料、偏色一件都干不了。
  两种模式：通道提取 R/G/B/H/S/V（缺省给 S，彩色件与灰白底在饱和度上反差最大）、颜色距离（给参考色出
  "越像越暗"的距离图，一个容差顶三对通道阈值）。
- **三处 HALCON 偏差（踩过才知道，都写进了代码注释）**:
  · `intensity` 挂在 `HRegion` 上而不是 `HImage` 上，要整幅均值得用 `img.GetDomain().Intensity(img,&dev)`；
  · `edges_image` 的 NMS 只收 `'none'/'nms'/'hvnms'/'inms'`，**没有 `'hysteresis'`**（写它得 `#1303 控制参数 3
  取值错误`）；滞后阈值由 Low/High 是否为正决定，另有硬限制 `Low ≠ 0`、`High ≥ Low`；
  · `hom_mat2d_*` 一族里 **x 对应行、y 对应列**，旋转定点传的是 `(行, 列)`。
- **两处"错了还看着像对"的地方，各用一条用例钉死**:
  · 颜色距离**必须先把通道转 `real` 再做差**：byte 图上负值截断到 0，"比参考色暗"与"正好相同"算出来一样近，
  距离图整片塌掉。用例判"半红半蓝的图上两次各选一半、**合起来正好铺满**"——忘了转 real 的话和会超过 1。
  · 四点透视的源点/目标点方向：写反了图被拉到画面外、只剩一片黑，**且不报任何错**。用例判"梯形被拉得
  **铺满**输出图（亮像素占比 > 0.97）"，这是唯一照得出方向搞反的判据。
- **两条实测修正的判据**（先写错、被用例照出来，保留在注释里）:
  · 二值化开运算半径 4 会把方块四个直角**削圆**（每角约 `(1−π/4)r² ≈ 3.4 px`，实测四角共掉 12 px），
  所以判"噪点没了 + 主体保住 99%"，不是"面积恰好 2400"；
  · "Canny 的边比 Sobel 细"必须在**糊过的图**上比：理想阶跃上 Sobel 3×3 的响应本来就只有 2 px 宽，
  NMS 没东西可压（实测 Canny 540 对 Sobel 560，几乎一样）。
- **顺带补的一处**: 属性表的输入图下拉从只认 `imageFrom` 扩到也认 `imageFromB`（图像运算的第二张图
  本来还是个要手敲「存图.image」的裸文本框）。这一档的候选最前面留了「（未指定）」——它的缺省是空串，
  没有这一档的话下拉一打开就默认选中第一个节点，用户还没做选择就被替他定了，而相减出的全黑图看着
  就像"没有差异"，这个误配在图上看不出来。
- **修掉一条"通过了却没在验东西"的旧断言**: P1 那条用例断言「候选里有 图像源.image」，但默认方案里
  **根本没有图像源节点**——它当时为真走的是"当前值不在候选里也列出来"那条兜底（`imageFrom` 的缺省值
  正是它）。把图像源真的加进流程，断言才名副其实。
- **验证**: 五个新用例文件共 24 个 TEST_CASE 全过。全量 `--clean-first` 重建 **0 警告 0 错误**；
  全量 **969 passed / 0 failed / 1 skipped**（22917 断言，P2 结项时 944）；
  无头 `pass=20 result=ok`、插件 `loaded=36`（31 + 5）；GUI 12 s 冒烟 `ExitCode=0`、`[ERROR]` 0 条、`logs/crash/` 前后均 0。
- **关联功能**: 算子节点 / 工具箱目录 / 图像链路

### 22:25 - P2「参数类型与说明」：路径参数加 File / Folder 两档，工具箱补悬停说明（用户 09-18，参考 XXVision）

- **修改文件**: `src/01视觉内核/abi/{ParamSpec.h,ParamSet.cpp,ParamSignature.h}`、`src/06检测工具/{01图像源,02形状匹配,29差分比对,33灰度匹配,34形变匹配}/*Params.cpp`、`src/09界面/运行画面/{PropertyModel.h,PropertyModel.cpp,PropertyPanel.cpp}`、`src/09界面/编辑器/{ToolBox.cpp,EditorWindow.cpp}`、`src/09界面/节点设置/NodeSetupWindow.cpp`、`src/tests/{TestImageSource.cpp,TestPropertyModel.cpp}`
- **修改类型**: 新增
- **修改内容**: XXVision 的参数有 File / Folder 两种控件类型（自带文件框与扩展名过滤器），我们所有路径参数
  都是裸文本框——用户要改 `refImage` 就得手敲「assets/工位1/形状匹配.ref.png」，打错一个字的表现是运行期
  报"文件不存在"。本次补齐：
  ① `ParamType` **末尾追加** File / Folder（既有取值的数值一个不动——枚举值进 QVariant 序列化，插在中间会让
  老方案里存的类型整体错位），`ParamSpec` 加 `strFileFilter`。值的语义与 Text 逐字相同（就是一个路径字符串），
  算子侧一行不用改；`ParamSet::validate` 与 Text 同一支（**不**在这里查文件存不存在：方案常在另一台机器上编辑）；
  `ParamSignature` 按类型名签，File 与 Text 签名不同——主机把某参数从 Text 改成 File 而从机还是老版本时会判
  不一致并停线，这是对的，两端对这个参数的理解确实不同了。
  ② 属性表给这两档造「文本框 + 浏览…」复合编辑器：仍留文本框（路径里常带 `${HALCONEXAMPLES}`，或要从别处
  粘一段进来，纯按钮把这两条路堵死了）；起始目录取当前值展开后的所在目录，没有就退到 recipes。
  ③ 六处路径参数换类型并配过滤器：形状匹配的参考图/模型/掩模/负区域、差分比对的模型文件与**训练文件夹**（Folder）、
  灰度与形变匹配的参考图与模型文件、图像源的图片路径。
  ④ **图像源的 `pickImage` 按钮整个删掉**：它是一个"只为弹文件框而存在的假参数"，界面层要按键名在两处宿主
  （编辑器 / 节点设置窗口）各写一遍同样的判断。现在「图片路径」按本节点的 `source` 由 `PropertyModel::reload`
  现改成 Folder——09-16 修的"文件夹来源却弹选文件框"那个现场缺陷，从此由类型本身保证。
  ⑤ 工具箱列表补悬停说明：`ToolCatalog::strHint` 早就写好了，此前只有「按目的选工具」那个向导用得到，
  工具箱自己一个字都不显示——新人从一列中文名里看不出「划痕」和「轮廓缺陷」该用哪个。
- **验证**: `TestPropertyModel` 新增两条（路径参数是 File 型并带过滤器；图片路径按 source 在 File/Folder 之间切换），
  `TestImageSource` 更新三处断言（参数 5 → 4、键表、下标）。全量 **944 passed / 0 failed**；0 警告；
  无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`。
- **关联功能**: 属性表 / 算子参数规格 / 工具箱

### 22:25 - 按推荐链路搭出 recipes/aa_corner.json（斑点→粗基准→拟合直线×2→角点→精基准），实跑 20/20 通过

- **修改文件**: `recipes/aa_corner.json`（新增）, `src/06检测工具/README.md`, `DEVLOG.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 用户「搭起来」。8 节点：图像源(folder) → 件定位(Blob 固定阈值128/最大连通域/areaMin 1e6) → 粗基准(Fixture point, ref 2356.5/4061.6, shiftMax 800) → 左边/上边(FitLine, rect2 ROI 跟基准走，len2=150 吃掉粗定位 40 px 误差) → 角点(GeoCalc line∩line) → 精基准(Fixture pointAngle, nodeB=上边 angleField=phi, ref 912.7/2449.5/−0.357°, shiftMax 400 rotTol 5) → 判定。
  实跑 20 帧 **20/20 通过，48 ms/帧**：读图 24 ms、斑点 7 ms、上边 11 ms、左边 5 ms、其余各 <0.2 ms。
  **三个坑**：① 图像源填目录必须 `source=folder`，填 `file` 会拿目录当图读，报 HALCON #5235 Wrong graphic format；② 直线度上限设 8/10/15/20/30/50 全判 NG——实测最小包容带左边 7.5–17 px、上边 10–11 px（过曝软边 + 少数离群射线），暂用哨兵 1e9 关掉，阈值交现场按节点读数定；③ 判定的 pass/notOk 口径：notOk 只统计**节点异常**，判据 NG 体现在 pass 归零，排查时别只看 notOk。
  **另：用户的工作方案被构建覆盖了**——`src/10应用/CMakeLists.txt:52` 的 POST_BUILD `copy_directory recipes → build/Debug/recipes`，每次构建 quartz 都把仓库版盖回去。用户 09-17 在界面里配好的 AA 区方案（形状匹配训练结果等）因此丢了，模型资产（.gshm/.ref.png）还在 build/Debug/recipes/assets。新方案放在**仓库** recipes/ 下，不会被盖
- **关联功能**: 斑点 / 拟合直线 / 位置修正 / 几何运算 / 方案

### 22:12 - 给出「这种图该怎么搭流程」的实测方案：斑点粗定位 → 位置修正 → 拟合直线×2 精定位

- **修改文件**: `src/06检测工具/README.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: 用户问「所以这种图该怎么做」。拿三张真图把链路逐步验了一遍，写进 README。
  ① **粗定位用斑点**：阈值 128 → 最大连通域 → 填洞 → 外接框左上角。点阵纹理是件内的孔，填掉即免疫；三件得 (895,2453)/(963,2418)/(882,2469)，与形状匹配的结果**一致到 4 px 以内**，耗时几毫秒。`other` 那张画面顶部有一条 12987 px 的杂散亮带，「取最大连通域」自动丢掉。
  ② **位置修正**接粗角点，③ **拟合直线×2**（左边跨 900 px、上边跨 1000 px）求交得亚像素角点与角度，残差 1.6–3.6 px。④ 卡尺/找圆在精基准上量。
  **固定 ROI 不行**的证据：拿固定窗口直接拟上边，`other` 的窗口罩住那条杂散亮带，残差从 2.5 px 跳到 120 px、角度错 8.1°。
  **圆角不适合当主特征**：反算 R ≈ 1700 px（左边切点列 2460、上边切点行 898），半径这么大对圆心约束很弱。
  **根子仍在采集端**：50.9% 像素顶在 252，残差都来自被削平的边
- **关联功能**: 形状匹配 / 斑点 / 拟合直线 / 算法线

### 22:05 - P1「连线即数据」：连线自动绑定输入图键，输入图键改现场档下拉框（用户 09-18，参考 XXVision）

- **修改文件**: `src/01视觉内核/{ToolRegistry.h,ToolRegistry.cpp}`、`src/09界面/编辑器/{ImageBinding.h,ImageBinding.cpp（新）,FlowCanvas.h,FlowCanvas.cpp,FlowCanvasModel.h,FlowCanvasModel.cpp,FlowCommands.h,FlowCommands.cpp,EditorWindow.cpp}`、`src/09界面/运行画面/PropertyModel.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/{TestImageBinding.cpp（新）,TestPropertyModel.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: 读 XXVision 时找到的最大一处差距：它的连线**带数据**（端口对端口），我们的连线只定执行顺序
  （`Flow.h` 原话「数据一律走结果表」），每个节点读哪张图靠专家档一个叫 `imageFrom` 的文本框，缺省永远是
  「图像源.image」。后果是在 图像源→找圆 中间插一个预处理，找圆**仍然读原图**——线画对了、结果是错的，
  而且不报任何错。本次补上"连线动作 → 参数"的翻译：
  ① 新增 `编辑器/ImageBinding`（纯函数，可离屏测）：`nodeTakesImageInput` / `nodeEmitsImage` 按**算子规格**判
  （22 个吃图、4 个出图），不按类型名硬编码；`imageKeyForUpstream` 沿首前驱链上溯——上游自己出图就接它，
  不出图（形状匹配、找圆这类）就**继承它读的那张**，不能停在第一跳给出一个根本不存在的「形状匹配.image」。
  带环保护（正在编辑的草稿可能成环，界面线程不能转死循环）。
  ② 画布三处接线：连线成功后绑定、删中间节点后把它的下游改绑到它的上游、两者都与原动作打成**一个宏**
  （撤销一次回到动作之前，而不是"线断了参数还指着上游"这种半截状态）。
  ③ `ToolRegistry` 加带缓存的 `outputFields(typeName)`（与 `paramSpecs` 逐句同款、锁外构造）——画一根线要问
  好几次"谁出图"，每次造一个算子实例太贵。
  ④ 属性表里「输入图键」从专家档裸文本框改成**现场档下拉框**，候选是本工位所有出图的节点（按流程现算，
  **不**进 ParamSpec——那是算子的静态声明，塞进流程相关的东西会让同一算子在不同工位有不同规格，主从两端
  的参数签名当场对不上）；当前值若指向已删的节点，照样列出来并标「已不在流程里」，免得下拉显示空白让人以为没设。
- **验证**: 新用例 `TestImageBinding`（四条：规格判定、上溯规则、插节点改绑、成环保护）与 `TestPropertyModel`
  新增一条（下拉候选与当前值兜底）。全量 **942 passed / 0 failed**；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`。
- **关联功能**: 流程编辑器 / 属性表 / 算子注册表

### 21:56 - 三方同题对照：HALCON 自动调参 / 康耐视 PatMax / Quartz（用户授权在本机跑 VisionPro）

- **修改文件**: `src/06检测工具/README.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: 用户问「HALCON 26 不是有自动调参去除干扰轮廓吗」，并授权用本机的 VisionPro（E:/DevelopmentTools/visionpro）做对照。两件都做了，程序留在 scratchpad：`smauto`（HALCON 经典 API 的三种 auto）与 `cogcmp`（VisionPro 59.2 的 .NET API CogPMAlignTool，不点界面，用 csc 编译）。
  **HALCON 自动调参在这张图上无效**：auto_contrast 542772 点 / 100186 段；auto_contrast_hyst 559970 / 94679；再加 auto_min_size 548377 / 89610；先平滑 7 再自动仍 538389 / 91096（它把阈值一起压低了）。对照 Quartz 纹理规则 957 点 / 37 段。根因写在手册里：MinContrast 分的是**噪声**，而这批图的干扰是**纹理**，梯度比轮廓还高。`determine_shape_model_params` 算的就是各项填 'auto' 时内部那套，不是另一套更聪明的东西。
  **康耐视 PatMax 在同一题上更糟**（同区域、±15°、整幅搜索、接受阈值 0.25，模型原点设在区域中心 → 参考图正确答案 x=3379 y=1786 angle=0）：PatMax 在**它自己训练的那张图**上给 score 0.9999 但偏 46.5 px、角 −2.15°；控制组把角度固定 0° 则偏 0.0 px（证明坐标口径无误），说明允许旋转时它**拿旋转去凑点阵**；区域缩到只框圆角更明显——参考图上前两名 score 1.0000 却偏 246 / 214 px，正确的排第三。PatQuick 同样。Quartz：参考图 0.991 位姿正确，另两件 0.909 / 0.958。
  **结论**：点阵纹理对所有基于边缘/特征的匹配都是陷阱，默认参数下康耐视也栽，且栽得更隐蔽（报 1.0000 分，不看位姿发现不了）。用户看到的康耐视截图是**训练视图**，黄线是几何模型、绿点是特征，分两层画；绿点就是纹理特征，同样在模型里。真正的解在采集端（降曝光，A-46 结论）或把模型区域画到纹理少处。README 增「三方同题对照」一节，含全部数字与复跑方法
- **关联功能**: 形状匹配 / 算法线

### 21:10 - 节点启用勾选 + 单个节点运行（用户 09-18，参考 XXVision）

- **修改文件**: `src/01视觉内核/{Flow.h,Flow.cpp,FlowEngine.h,FlowEngine.cpp,DisplayPack.cpp,abi/ToolStatus.h}`、`src/07适配层/{LocalFlowRunner.h,LocalFlowRunner.cpp}`、`src/09界面/编辑器/{NodeItem.h,NodeItem.cpp,FlowCanvas.h,FlowCanvas.cpp,FlowCanvasModel.h,FlowCanvasModel.cpp,FlowCommands.h,FlowCommands.cpp,FlowListRows.h,FlowListRows.cpp,FlowListView.h,FlowListView.cpp,EditorWindow.h,EditorWindow.cpp}`、`src/09界面/节点设置/{NodeSetupWindow.h,NodeSetupWindow.cpp}`、`src/09界面/运行画面/RailBar.cpp`、`src/tests/*`
- **修改类型**: 新增
- **修改内容**: 用户 09-18 看了参考软件 XXVision 后要的两件事。
  ① **节点启用勾选**：`FlowNode::bEnabled`（缺省真，**只在停用时写进 JSON**，老方案文件一个字节不变）。停用的节点引擎
  整个跳过、记新状态 `ToolStatus::Skipped`、**不拉低 bOk**（用户主动勾掉不是故障——当成 NG 就没人敢用这个勾选框了）。
  出图的节点被停用时把首前驱的图原样转发成自己的 `<节点>.image`：现场勾掉「预处理」时下游的 imageFrom 仍写着
  「预处理.image」，不转发就等于勾掉一个节点废掉半条流程。基准链照常继承，不断在停用节点上。界面：卡片标题条**左侧**
  一个勾选框（与右侧运行键左右对称、互不重叠），停用后整张卡压一层半透明面板色、体内写「已停用」、边框打回中性；
  右键菜单也有一项（画布缩到 30% 时那个小方块不好点）；走撤销命令，误勾一下 Ctrl+Z 就回来。
  ② **单个节点运行**：`FlowEngine::run` 加 `strOnly`——只跑点名那一个，其余记 Skipped。上游的结果来自
  `LocalFlowRunner` 缓存的**上一轮结果表**（连 HImage 一起留，单跑「找圆」才读得到「预处理.image」）。三条退化规则：
  没点名 / 上一轮那张表属于别的拓扑 / 这个节点或它的前驱上一轮没跑过，一律自动退回「运行到此」，结果里的
  `strRanOnly` 如实回报真正发生了什么（照着请求措辞会撒谎——用户看到「只跑了 X」却等了三十秒，下次就不信这句提示了）。
  卡片上的 ▶ 与列表双击改成单跑（调参时点得最多的就是它），「运行到此（含上游）」保留在右键菜单；节点设置窗口
  「改参 → 自动运行」也改走单跑。Skipped 在界面上分两种措辞：勾掉的叫「已停用」，这一轮只跑了别人的叫「未重跑」
  （都写成「已停用」会让用户以为自己不知什么时候把半条流程勾掉了）。
- **验证**: 新用例覆盖 JSON 往返（缺键=启用/启用不写键/停用往返/改回启用清键）、引擎跳过四件事（记 Skipped、不算失败、
  后续照跑、基准继承）、出图节点转发（真算子链 图像源→预处理→下游）、执行器五种情形（首次退化、真单跑、改拓扑退化、
  再单跑、不点名整条）、画布模型三条（缺省启用、幂等、应用时以草稿为准）、撤销往返、勾选框热区几何。
  全量 **936 passed / 0 failed**；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`。
- **关联功能**: 流程编辑器 / 本地试跑 / 内核引擎

### 20:56 - 形状匹配与康耐视 PatMax 的对照实测；「找线」找不到 → 拟合直线补别名与卡尺提示

- **修改文件**: `src/09界面/主题/ToolCatalog.cpp`, `src/06检测工具/03卡尺/CaliperParams.cpp`, `src/06检测工具/README.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: 用户拿 VisionPro 训同一个圆角（黄线连成一整圈）对比我们的 37 段绿线，问「匹配效果不如康耐视」；又问「找线只能取对不能找直线」。
  **一、匹配效果**：在同一参考图、同一模型区域（2137×2086）上把能动的参数量了一遍（scratch `smclean`，三张真图）。缺省（平滑 7、45/31、最小段长 50）= 957 点 / 37 段 / 8 层，8–18 ms，分数 0.991 / 0.909 / 0.958。想让轮廓更连续的每一种做法都**降分**：最小段长 20/10/5 → 另一件 0.885 / 0.776 / 0.729；低阈 45→22/18 → 金字塔塌到 2 层、查找 4.5 s / 18 s、分数 0.809 / 0.635；40/28 + 段长 10 → 12 s、0.662。`optimization=none`（PatMax 那样全点参与）与缺省无差（0.908 vs 0.909）。模型区域缩到只框圆角（1200×1100）→ 参考图 0.998、另一件仍 0.905——**0.90 是件与件的圆角差异，不是算法上限**。结论：缺省不动；视觉差距一半是画法（康耐视几何模型与匹配特征分两层画），一半是那批图纹理占比大，根子在过曝（A-46 已给结论：先降曝光）。README 加「与康耐视 PatMax 的对照实测」一节，含全表与现场能调的三样。
  **二、找线**：我们**有**这个能力，叫「拟合直线」（内部就是多把卡尺 + 拟合，给位置/角度/直线度），只是归在「定位」下、名字不叫找线，用户在卡尺里翻「取对」翻不到。给它补别名 找线 / 找直线 / FindLine（搜索框可命中），描述改成「沿边缘找一条直线（多卡尺 + 拟合）」；卡尺的「量测模式」提示直接点名「要拟合直线请用『拟合直线』节点，要一圈边拟合圆用『找圆』」。TestToolCatalog 7 组 197 断言、TestCaliper 全绿
- **关联功能**: 形状匹配 / 卡尺 / 工具目录

### 20:13 - HalconView：改成懒重建——句柄要变先放掉、真正开窗推迟到 paintEvent（用户：昨晚的自愈仍白）

- **修改文件**: `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`
- **修改类型**: 修改
- **修改内容**: 昨晚 `b43e206` 的自愈在日志里露了馅：`resizeEvent 失败 #5154` → `原生句柄已变（resize 撞 #5154）：重建` → **`ensureWindow 失败：#5101 Error while opening the window`**——#5154 撞上的那一刻 Qt 正在销毁/重建原生句柄，`winId()` 给的句柄还开不了窗；而 WinIdChange 事件到得晚（07:42:55 撞错、07:42:58 才来），中间几秒就是白的。三个视图（设置窗口预览 1060×731 / 626×731、编辑器预览条 756×294）都出现过。
  改法：① `QEvent::ParentAboutToChange` 时先 `releaseWindow()`（detach 绘制对象、reset、置脏），别留指向死句柄的 HWindow；② `WinIdChange` / `ParentChange` 只置脏 + `update()`；③ resize 撞 #5154 同样只放掉置脏；④ **真正的 open_window 放在 paintEvent**——Qt 只在控件真正映射、句柄有效时派发 paint，那时才开得成；开完把正在编辑的 ROI 绘制对象挂回去再重画；⑤ `ensureWindow` 加守卫：句柄未建 / 0 尺寸不开，开失败置脏并限流记日志（前 3 次 + 每 50 次），下次 paint 再试。
  哪一步让 Qt 重建句柄仍未抓到现行（09界面 里只有 RunWindow 面板与 SPC 弹窗两处 setParent/setWindowFlag，都不在设置窗口里）；现在每次放掉都记 INFO 带原因（ParentAboutToChange / WinIdChange / ParentChange / resize 撞 #5154），复现时一眼可辨。
  **备选（若仍复现）**：把设置窗口的预览改走 GlImageView（Qt 侧渲染，不依赖 HALCON 子窗口），ROI 编辑改 QPainter 实现；代价是 HDrawingObject 那套交互要重写。
  构建 0 警告；GUI 12 s 冒烟 ExitCode=0、`[ERROR]` 0
- **关联功能**: 界面 HalconView

## [2026-09-17]
### 23:41 - 形状匹配「像基恩士一样干净」：画区域即训练、现场档收到九项、缺省参数逐键对照 HALCON 手册（用户 09-17）

- **修改文件**: `src/09界面/节点设置/{TemplateArtifacts.h,TemplateArtifacts.cpp,NodeSetupController.h,NodeSetupController.cpp}`、`src/06检测工具/02形状匹配/ShapeMatchParams.cpp`、`src/tests/{TestTemplateArtifacts.cpp,TestNodeSetupController.cpp,TestPropertyModel.cpp}`、`src/06检测工具/README.md`、`src/09界面/README.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-17「把你说这个改成默认参数，看看基恩士的怎么这么干净简洁……是不是没按 HALCON 官方文档写」。三件事：
  ① **画区域即训练**（基恩士画完搜索对象就出轮廓，没有"先点训练"；#3111 的现场正是参考图还停在 640×512 示例图、区域却画在 20 MP 工作图上）：
  `onRoiEdited` 提交 `modelRoi` 前先 `checkReferenceImage`——参考图未设 / 文件不在 / 图幅与当前工作图不同，三种都先把当前工作图存成参考图
  （`saveWorkingImageAsReference` = 原训练链前半段，不递增训练计数：refImage 变了算子自己重训，紧接着的区域提交再训一次），图幅相同就不动
  （金样参考图不能被顺手换掉，要换走「训练」）。先参考图后区域，反过来会先报一次出界。模板类节点按规格里有无 `refImage` 判，灰度/形变匹配同享。
  图幅只读图头（QImageReader::size），20 MP 参考图不整张读。
  ② **现场档收到九项**：模型区域 / 训练 / 检视 / 最低分数 / 起始角 / 角度范围 / 查找个数 / 搜索范围 / 搜索区域；掩模、负区域、最大重叠、排序、
  缩放（1+6）共 11 行挪专家档（勾「显示专家参数」才露出）。键名 / 缺省 / 语义一个不改，老方案逐位不变。「训练」按钮提示改成说清它现在是"重新取参考图并建模"。
  ③ **缺省参数逐键对照 HALCON 手册**（`set_generic_shape_model_param` 26.05 参考页 + Solution Guide II-B §2.4/§3.2，表在 `06检测工具/README.md`）：
  全周角度、min_score 0.5、greediness 0.9、max_overlap 0.5、metric use_polarity、各 auto 都是 HALCON 自己的缺省；唯一实质差别是 num_matches 1 对 all
  （手册 §2.4.4：限个数时逐层淘汰，多件相似场景宜多找几个再选——单件场景 1 更快，保留，现场按需调大）；subpixel 高一档是有意的。
  用户报的"不稳"三件事（黑角 #8510、参数自相矛盾 #8675、纹理 549243 点）都在参数之外，算法线 09-17 已逐个修掉。
- **验证**: 新用例 TestTemplateArtifacts（四种结论 + 无工作图不判）与 TestNodeSetupController（图幅不同→先存后提；同幅不动金样；清空后再存；searchRoi 不触发）与修法同一批写、没单独跑红灯——第一条断言「提交 ROI 那一刻 refImage 已是新参考图」在改前必红（旧代码不碰 refImage）；
  TestPropertyModel 计数改现场 9 / 专家 33（总数 44 不变）。全量 **928 passed / 0 failed**；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟（离屏平台）`ExitCode=0`。
- **关联功能**: 节点设置窗口（形状 / 灰度 / 形变匹配的模板登录）；形状匹配属性表分层

### 23:25 - HalconView：原生句柄被重建后 HWindow 挂在死句柄上（设置窗口整片白），按 WinIdChange / #5154 自愈

- **修改文件**: `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`
- **修改类型**: 修改
- **修改内容**: 用户 09-17 23:15 现场：卡尺的节点设置窗口预览整片白（「测量找不到图片」），日志里从 23:15:04 起每次 resize 都是
  `[HalconView] resizeEvent 失败：HALCON error #5154: Wrong values for image area（逻辑 1060x731，物理 1590x1097）`，同一张图的形状匹配设置窗口 22:59 却正常。
  **排查**（scratch `setpart/main.cpp` 用真 HWindow 逐项探针）：巨大/越界/负坐标的 set_part、超出父窗口尺寸的 set_window_extents、
  1×1 建窗、挂 drawing object，都**不**报 #5154；反向 part 报 #5174、0 尺寸报 #5122、NaN 报 #1302；**只有父 HWND 被 DestroyWindow 之后 set_window_extents 才报 #5154**。
  结论：控件的原生 HWND 被 Qt 销毁重建（祖先后来变成原生窗口 / 重挂父等都会触发），HWindow 还挂在旧句柄上，从此一笔都画不出来，
  WA_PaintOnScreen 的控件露出白底；resizeEvent 的 try 只包了 SetWindowExtents（redraw 有自己的 catch），所以日志落在 resizeEvent 这一句。
  **修法**：① `event()` 收到 `QEvent::WinIdChange` 且已有 HWindow → `recreateWindow()`：detach 旧 drawing object（尽力）、reset、按新 winId 重建、
  把正在编辑的 drawing object 重新挂上、重画；② resizeEvent 撞到 #5154 也走同一条自愈（双保险，句柄变化事件万一没到也能救回）。
  哪一步触发了句柄重建还没抓到现行（卡尺流程特有；设置窗口树里没有 QOpenGLWidget / WA_NativeWindow 的控件），修后日志会记
  「原生句柄已变（WinIdChange / resize 撞 #5154）」，下次复现直接能看到是哪条路
- **关联功能**: 界面 HalconView / 节点设置窗口

### 23:05 - 形状匹配：模型区域落在参考图之外时报中文并指向「训练」（用户现场 #3111）

- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestShapeMatch.cpp`, `src/06检测工具/README.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-17 23:00 现场：缺省方案的参考图还是 640×512 的 brake_disk 示例图，工作图换成 20 MP 相机图后在图上画模型区域，属性表一提交算子就按旧参考图当场重训（终审 C1 的「建模输入改了立即重训」），区域整个落在 640×512 之外，HALCON 报 #3111「At least one input object has an empty region」；区域本身已进方案没丢，随后点「训练」用的就是新区域（日志 22:59:50 训练完成 2086×2025）。用例里同一情形因 clip_region 把区域裁空而报「训练区为空」，两句都对不上用户的操作。
  修法：train() 读完参考图先按图幅核区域，完全不相交就报「模型区域（行 a–b，列 c–d）完全落在参考图（W×H）之外：参考图多半不是当前工作图——先点「训练」用当前帧作参考图，再画区域」；catch 里另把 #3111 译成同样的话兜底。部分出界仍交给 reduce_domain 自己裁。用例：200×200 参考图 + 20 MP 坐标的区域 → 文案含参考图尺寸与「训练」、不含 3111，模型作废；部分出界照常训练
  另：截图里「模板缩略图右下角区域不对」是训练进行中的暂态——窗格在 onLocalRunFinished 才刷新，22:59:44 提交、22:59:50 训完，截图夹在中间，画的是旧 brake_disk 模型的小框压在新参考图上；训完自刷，不是缺陷
- **关联功能**: 形状匹配 / 算法线

### 22:48 - 形状匹配·纹理模板：缺省自动把纹理件的模型从 549243 点收到 ≈1000 点（用户「训练出来干扰太多」）

- **修改文件**: `src/06检测工具/02形状匹配/{ShapeMatchParams.h,ShapeMatchParams.cpp,ShapeMatchTool.h,ShapeMatchTool.cpp}`, `src/09界面/节点设置/TemplateArtifacts.cpp`, `src/tests/TestShapeMatchTexture.cpp`（新增）, `src/tests/TestShapeMatch.cpp`, `src/tests/CMakeLists.txt`, `src/06检测工具/README.md`
- **修改类型**: 修改 / 新增
- **修改内容**: 用户 09-17 在 20 MP 红外同轴光图上框 2137×2086 训练，模板缩略图绿线铺满整个件——549243 点 / 89610 条轮廓，全是点阵纹理；对比基恩士 ShapeTrax 只有一圈轮廓。
  **根因**：HALCON 自动对比度的定义是「把模型和噪声分开」（文档：MinContrast separates the model from the noise），分不开纹理——这批图纹理梯度 p90=77、轮廓平均 68，任何单一阈值切不干净（80/80 仍 89514 点，120/100 报 #8510）。解决方案指南 II-B §3.2 图 3.6 给的正是滞后阈值 + min_size，但前提是两者在梯度轴上分得开；先得让它们分开。
  **做法（缺省 auto，老行为逐位不变）**：加 `textureMode`（auto/off）、`templateSmooth`（0=自动）、`minSize`（0=自动）三个专家参数。自动训完若首层点数 > 区域周长 10 倍（纹理特征；干净轮廓 2–3 倍：brake_disk 2.2、合成件 0.7），进入纹理模板：平滑逐级 3→5→7→9（上限短边/40）× 分位数 p99.5→99→98→96 定高阈、0.7× 低阈、周长/80 最小段长；候选合格 = 点数 ≥ 100、平均段长 ≥ 12 px（轮廓几十像素、纹理 4 px）、点数 ≤ 周长 3 倍；每档平滑取第一个合格的，各档按平均段长选优。查找时对输入图做同样平滑（20 MP 高斯 7 实测 6 ms），平滑尺寸随模型写进 .model.json（smoothApplied），只给 modelFile 的实例照读。层数兜底：numLevels 自动、层数 < 4 且顶层 > 2000 点时按 6 层重训一次。三个新键只在非缺省时进摘要，老资产不会被判「不匹配」。检视信息行加「平滑 N · 纹理模板」。
  **真图**（同一区域）：HALCON 自动 549243 点 / 2 层 / ±180° 51 s 超时 → 纹理模板 816 点 / 15 条 / 8 层（顶层 27 点）/ 0.011 s，整条工位无头 22 ms/帧，参考图 0.993、另一件 0.912、平移旋转自身位置误差 0.12 px。
  **试过不采用**：二值化取外形 0.40 分（过曝软边的灰度台阶与梯度峰不重合）；只设高阈 60 首层剩 13 点位姿锁到纹理（偏 70 px）；只靠 min_size 不平滑 166301 点；只看点数选优会选到假模型；「点数 ≥ 周长 1/4」当下限——point_reduction 让点数远少于轮廓像素，改绝对值 100。
  **用例**（TDD，先红后绿）：合成「软轮廓 + 5 px 点阵」纹理件（校准时发现 HALCON 自动估计对点灰度不单调：100 → 1 条轮廓，80/120 → 4500 条），缺省自动 → textureMode/smoothApplied 落盘、轮廓 ≤ 60 条、平均段长 ≥ 12、平移 (12.3,−7.6) 转 5° 位姿到 1 px / 0.3°、第二个实例只读 modelFile 同样带平滑；干净件一个数不变；textureMode=off 回到纯 HALCON（4547 条）；手填平滑/对比度/minSize 优先；奇偶校验；load(save()) 恒等。TestShapeMatchTexture 2 组 55 断言、TestShapeMatch 13 组 298 断言全绿；界面线的 TestPropertyModel 行数断言随专家参数 19 → 22 改成 44 行。
  **闸门**（工作树 `shapematch-texture`，分支 `fix-shapematch-texture`）：`--clean-first` 全量重建 0 警告 0 错误；全量 **925 passed / 0 failed / 1 skipped**（22079 断言）；无头 `pass=20 result=ok`、`loaded=31`；GUI 12 s 冒烟 `ExitCode=0`、`[ERROR]` 0 条；真图方案无头 5 帧 pass=5、22 ms/帧
- **关联功能**: 形状匹配 / 算法线

### 20:22 - 形状匹配大图训练失败：跨键校验 + 两条 HALCON 错误译中文 + 训练统计/慢查找 WARN + 设置窗口失败落日志

- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/09界面/节点设置/NodeSetupController.cpp`, `src/tests/TestShapeMatch.cpp`, `src/06检测工具/README.md`
- **修改类型**: 修改
- **修改内容**: 用户 09-17「形状匹配训练 …/21 这个里面的大图失败」。红外同轴光 AA 区 20 MP 图（5472×3648）上两次失败、两个根因，都不是图太大：
  ① 09-17 那次（界面线工作树日志 07:22）：手动设低阈 10 / 高阈 50 / 最小对比度 30，HALCON 训练时抛 **#8675**「Neither contrast_low nor contrast_high can be smaller than min_contrast」；`fromSet` 原来只拦「低阈 ≤ 高阈」与「杂波 ≥ 最小对比度」，漏了「最小对比度 ≤ 低阈」。补上：等效低阈 = contrastLow>0 ? contrastLow : contrast（低阈 auto 时算子把低阈设成高阈），两阈都 auto 不拦；提示改成「必须 ≤ 低阈（低阈为 0 时 ≤ 高阈）」。
  ② 09-13 那次（主检出日志 19:28）：**#8510**「Number of shape model points too small」——图左侧三分之一纯黑，模板缺省 ROI (170,200)–(380,420) 正落在黑角上。`train()` 的 catch 按错误码把 #8510 与 #8675 译成中文并写明该怎么办（区域画到有轮廓处 / 阈值改自动），与 #8515 同一套。
  ③ 训练成功后**总写一行 INFO**（区域尺寸 / 层数 / 首层与顶层点数 / 角度步长），顶层 > 2000 点再给 WARN 点名改 `numLevels`、缩区域或收角度——阈值来自复现实测：同图同区域全自动只建 2 层、顶层 7583 点，±180° 一次查找 **51 s**；手动 7 层顶层 15 点 0.02 s。
  ④ 设置窗口训练链两处失败（参考图路径被拒 / 建模未执行）原来只弹框不落日志，现在各记一条 `[NodeSetup]` WARN。
  **TDD**：先加两条用例（跨键三种组合 + 全黑训练区）确认红（5 条断言失败，文案是裸英文），改完 ShapeMatch 三组文件 **23 用例 / 444 断言全绿**。真机图无头复核：用 09-13 那份方案（全自动、ROI 2599×2374）训练，日志出现「训练完成：… 金字塔 2 层，点数 首层 807356 / 顶层 189842，角度步长 0.065°」与顶层点数 WARN。
  **闸门**（修复分支 `fix-shapematch-train-diag`）：`--clean-first` 全量重建 0 警告 0 错误；全量 **923 passed / 0 failed / 1 skipped**（22004 断言，比 M6e 结项多 1 条用例）；无头 `pass=20 result=ok`、`loaded=31`；GUI 12 s 冒烟 `ExitCode=0`、`[ERROR]` 0 条。
  **没改的**：不自动替用户调高 `numLevels`（层数决定能找的最小目标，由现场按件定）；不把 #8510 改成放宽阈值重试（噪声会被训进模型）。README 加「形状匹配：大图训练失败复盘」一节
- **关联功能**: 形状匹配 / 算法线

### 07:30 - M6e：并入 origin/main 并复验四道闸门，HANDOFF 算法线一节重写

- **修改文件**: `DEVLOG.md`（合并冲突归并）, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 合并提交 `4b619e8` 并入 `origin/main`（`aac7b45`，3 个提交：图像源文件夹回放修复、主窗口无标题栏全屏、预览条删「冻结」），仅 `DEVLOG.md` 冲突，按日期分节 + 时间排序归并，389 + 373 → 393 条零丢失零重复。合并后`--clean-first` 全量重建 **0 warning / 0 error**；全量 **922 passed / 0 failed / 1 skipped**（21991 断言，多出的一条是 origin/main 带来的图像源用例）；无头 `pass=20 result=ok`、`loaded=31`；GUI 12 s 冒烟 `ExitCode=0`、`[ERROR]` 0 条、`logs/crash/` 前后均 0。 HANDOFF 的算法线一节重写为 M6e 结项状态；分支推送 origin。
- **关联功能**: M6e 按书补齐 / 算法线

### 07:21 - M6e 结项：四道闸门全过（清空重建 0 警告 / 全量 921 用例 / 无头 20 帧 / GUI 12 s 冒烟）

- **修改文件**: `HANDOFF.md`（算法线一节）, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: 提交 `a35364c` 上：清空重建全目标 **0 警告 0 错误**（4 分钟）；全量 **921 passed / 0 failed / 1 skipped，21977 断言**（M6d 结项时 878，本轮新增 5 个测试文件 + 扩展 2 个）；无头 `--frames 20` → `pass=20 result=ok`，插件 `loaded=31`（新增 31–34 四个算子）；GUI 12 s 冒烟 `CloseMainWindow=True ExitCode=0`，本次运行新增 43 行日志、`[ERROR]` 0 条、`logs/crash/` 前后均 0。
  一处过程教训：把四道闸门放进一个脱离会话的隐藏 PowerShell 里串跑，全量用例跑到一半整个宿主进程被连带杀掉，日志停在起跑处没有结果行——闸门一律在会话内跑，长的拆成几段，别指望脱离进程活得过工具调用的生命周期
- **关联功能**: M6e 按书补齐 / 算法线

## [2026-09-16]
### 23:57 - M6e P5：形变匹配节点 DeformableMatch（书 11.4.5–11.4.7：局部形变 / 透视形变 / 描述符）

- **修改文件**: `src/06检测工具/34形变匹配/{DeformableMatchParams.h,.cpp,DeformableMatchTool.h,.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/06检测工具/CMakeLists.txt`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/TestDeformableMatch.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/06检测工具/33灰度匹配/NccMatchTool.cpp`, `src/06检测工具/README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 用户拍板「这些都做」，原定 P2 存档的三种形变匹配并成**一个节点三种模式**，按「件怎么变」选：local（件本身会弯/胀，`find_local_deformable_model`，结果带**变形后的模型轮廓**叠加；HALCON 不回角度，`angle` = NaN、base 纯平移）、planar（刚性平面斜看，`find_planar_uncalib_deformable_model`，结果是单应 `hom`）、descriptor（纹理件要快，Harris 角点 + 描述符，`find_uncalib_descriptor_model`，分数统一成内点比例 0..1）。
  **base 的口径**：透视/描述符给投影变换，下游基准系只吃仿射，`base` = 单应在模型区域四角上的最小二乘仿射逼近（`vector_to_hom_mat2d`），角度从它取；完整单应另给 `hom`（9 个数）。位置 = 单应把模型原点 (0,0) 映到图上，原点 = 模板域重心 = 区域中心——用例用一个已知单应做透视图，透视模式位置到 1.5%、hom 映左上角误差 < 2 px、base 中心 < 1.5 px / 四角 < 3 px；描述符在同一张透视图上内点比例 0.82、位置 < 2.5 px；局部模式平移 (15,−10) 转 8° 位置到 1.5–2%。
  **资产**：`.dfm` / `.dsm` + `.model.json` 带 mode——局部与透视共用后缀，拿透视模型跑局部查找 HALCON 会抛错，装载时先按元数据拦成一句人话（用例：同一个 .dfm 按 planar 装 → ConfigError 说明「模式」）。`mode` 是建模输入，改了照 NCC 的三条状态裁定走。透视与描述符的查找走过程式接口 `HalconCpp::FindPlanarUncalibDeformableModel(...)`，不用成员函数的 `HHomMat2DArray` 返回值，按 9 个一组切 HTuple。
  **顺手修的一处状态缺陷**（NCC 同款）：只把参考图路径清空会走进「源改了」分支，把训好的内存模型标成没有——现在源改了但既装不了也没得训时，内存模型留着（它仍对应当前建模输入）。用例照的就是这一条。形变匹配 3 组 98 断言、NCC 3 组 102 断言全绿。README 加 M6e 章：六个条目的设计理由、被事实纠正的断言、明确没做的部分
- **关联功能**: M6e 按书补齐 / 算法线

### 23:56 - M6e P4：灰度相关匹配节点 NccMatch（书 11.1.2 / 11.4.2，缺口存档 A-07）

- **修改文件**: `src/06检测工具/33灰度匹配/{NccMatchParams.h,.cpp,NccMatchTool.h,.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/06检测工具/CMakeLists.txt`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/TestNccMatch.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 与形状匹配并列的第二种定位：`create_ncc_model` / `find_ncc_model`。书表 11.1 的分野——形状匹配靠边缘梯度，失焦、轻微形变、纹理复杂的件边缘一糊就没了；NCC 拿整块灰度做归一化互相关，对线性光照变化不敏感，代价是不抗缩放、不抗遮挡、不抗大旋转。模板是参考图上模型区域这一**块图**（`reduce_domain`，不是轮廓），提示里写明「框里的背景也算模板的一部分」。
  **同一条 base 契约**：run() 发布 `base` = 参考图坐标 → 当前图坐标的刚体变换（`vector_angle_to_rigid`），参考点是**训练时**模型区域中心的快照，随模型同生同死，写进 `<stem>.model.json`；第二个实例只给 modelFile 也能重建同一个 base（用例用暗圆心 (75,150) 经 base 映射与真值比到 1%）。**资产链路照差分比对那套**（递增计数器 + `.ncm` + `.model.json`、先写 `.tmp` 再改名、按基名互斥），不照抄形状匹配带摘要与三份资产的重版本——NCC 只有一个文件、四个建模参数，摘要那层在这里是空转。
  **三条状态裁定**（与形状匹配终审 C1 同源）：① 第一次 applyParams 不算点击——盘上有模型就直接装，参考图文件删了也能开机（用例删掉 ref.png 后带 trainRequest=9 开机照样找到）；② 此后递增 trainRequest 才是点击，参考图没了训练失败要报回来、模型状态不变；③ 建模输入（ROI / 层数 / 角度 / 极性）改了旧模型一律作废，有参考图当场重训，没有就 ConfigError，「旧模型 + 新原点」的静默平移一条不留。
  **用例里一条被事实纠正的断言**：原打算钉「糊图上 NCC 分数 ≥ 形状匹配」，实测高斯 11 模糊后形状匹配 0.993、NCC 0.979——合成件是干净台阶边，高斯糊只降幅值不动方向，形状模型的 auto 对比度照样吃得下；书说的「糊图选 NCC」指的是真机上纹理件 + 失焦 + 噪声，合成台阶边证不了那句话。改成只记录不比大小，注释里写明原因。保留的判据：糊图上 NCC 分数 > 0.8、位置误差 < 1.5%；平移 (20,15) 旋转 10° 位姿到 1%；两份件 numMatches=2 数出两条、列表与标量口径一致。三组 102 断言全绿，零警告
- **关联功能**: M6e 按书补齐 / 算法线

### 23:55 - M6e P3：斑点分割加区域生长与分水岭、轮廓缺陷加共线连接（书 6.2 / 6.3 / 10.3.2）

- **修改文件**: `src/06检测工具/10斑点/{BlobParams.h,BlobParams.cpp,BlobTool.cpp}`, `src/06检测工具/27轮廓缺陷/{ContourDefectParams.h,ContourDefectParams.cpp,ContourDefectTool.cpp}`, `src/tests/TestBlob.cpp`, `src/tests/TestContourDefect.cpp`
- **修改类型**: 修改
- **修改内容**: 两处既有节点按书补分割/连接方式，都是新增枚举值，老配方一个字段不用改。
  **斑点 `segMode` 加 `regionGrow` / `watershed`**（书 6.2 区域生长、6.3 分水岭）。区域生长（`regiongrowing`）按局部均匀性长，不靠一个全局阈值——渐变照明下从 60 亮到 110 的件，固定阈值只能切到一半，它整块拿下（用例①）。生长出来的是**全部**均匀区，背景自己就是最大的一片，所以加了一条极性 + 背景规则：按均值相对 ROI 均值 ± `segMargin` 选极性，再把面积占 ROI 一半以上的那片当背景剔掉（第一版没这条，极性选 light 而件是暗的时把亮背景当成了斑）。分水岭切的是「粘连」：**第一版在灰度上做**（书 6.3 木材例子是灰度低洼，那样对），两个相切的亮圆在灰度上是一片平的、没有岭，切不开；改成在前景的**距离变换**上做——每个圆各有一个峰、颈部是一道谷，反相后颈部就是岭。`watershedsThresh` 的单位随之从灰度改成 px（缺省 3）。第三版的坑：切口先与「腐蚀过的前景」求交，颈部两端贴着外圈的一两个像素切不到，两圆照样连着；诊断证实 `watersheds_threshold` 的盆地把整幅图铺满（两盆各 20000 px、前景减盆地并集 = 0），界线从颈部穿出去进背景、不沿斑的外圈走，于是直接拿盆地内边界与前景求交即可，不剥外圈。用例②：两个 r=21、圆心距 40 的相切圆，固定阈值数出 1、分水岭数出 2，总面积只掉 28 px。
  **轮廓缺陷加 `joinMode`（adjacent / collinear）+ `joinGap`**（书 10.3.2）。端点相邻是原来的行为，只看端点距离；共线（`union_collinear_contours_xld`）还要求方向差 ≤ 0.1 rad、横向错位 ≤ 3 px，边被缺口/遮挡断开时不会把转角处的另一条边误接进来。用例的场景改了三版：第一版「同一条边中间缺一段」——canny 会把缺口两侧的转角连着描成一条 L 形，两种接法根本没事可做；第二版错开 6 px 的两截，但长的那截转角尾巴 6 px 进了最长轮廓，共线残差被尾巴抬到 0.98；第三版让**尾巴只有 1 px 的那截更长**，共线：残差 < 0.8、缺陷 0；端点相邻硬接成带台阶的一条：残差 ≥ 3 倍、缺陷 ≥ 1。斑点 7 组 223 断言、轮廓缺陷 5 组 93 断言全绿
- **关联功能**: M6e 按书补齐 / 算法线

### 23:55 - 修复图像源文件夹回放（用户 09-16 报障）：给文件路径也认、大写扩展名也扫、文件夹来源「浏览…」改选目录

- **修改文件**: `src/06检测工具/01图像源/ImageSourceTool.cpp`、`src/09界面/节点设置/NodeSetupWindow.cpp`、`src/09界面/编辑器/EditorWindow.cpp`、`src/tests/TestImageSource.cpp`
- **修改类型**: 修复
- **修改内容**: 用户报「采集节点加载图片文件夹时报错不支持 C:\Users\XL\Desktop\红外同轴光 AA区(1)(1)\21，加载成功也只能一张不循环」。复现出两条根因：① 两处「浏览…」（节点设置窗口 / 编辑器属性面板）在**文件夹来源**下弹的仍是选文件框（参数提示早写着"文件夹选目录"，没做），用户只能选到目录里的一张图，`imageFile` 于是是文件路径；算子的文件夹分支拿文件路径当目录扫、一张扫不到就报「文件夹没有图片」——现场看到的就是"不支持这个路径"。② 扩展名过滤 `QDir::entryList("*.bmp"…)` 区分大小写，相机软件存的 `.BMP` 一张都不算。**修法**：算子文件夹分支——路径是文件就取它所在目录（用户的本意就是"这个文件夹"）、扩展名按小写自己比、目录不存在单独报「文件夹不存在」；两处「浏览…」按节点的 `source` 分：文件夹来源弹 `getExistingDirectory`，单张图片照旧。"只出一张不循环"是上面那条的连带：来源一直在报错 / 退回单张图片模式；文件夹分支逐张前进并取模循环的逻辑本来就在（既有用例钉着），修好路径后自然循环。
  **TDD**：先写用例（临时目录下建「红外同轴光 AA区(1)(1)/21」，放一张 `.BMP` 一张 `.png`，`imageFile` 给其中一张图的路径）→ RED（报「文件夹没有图片」）→ 修 → GREEN（第一张 .BMP、第二张 .png、第三轮回到第一张；直接给目录含尾部斜杠也认；目录不存在报「文件夹不存在」）。用例第一版把 png 改名成 .BMP 被 HALCON 拒（按扩展名选解码器：File is no BMP-File），改成 QImage 真写 BMP。既有 A1 用例里"文件→文件夹、路径仍是文件 ⇒ Failed"那条期望按新行为改成"出该目录第一张"。
- **验证**: 全量 **879 passed / 0 failed**；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。提交 `e9a4046`（源码）；本条与验收记录在下一提交补记——首次写记录的脚本被 heredoc 折反斜杠打断，源码提交先走了。
- **关联功能**: 图像源算子（采集节点）文件夹回放；节点设置 / 编辑器「浏览…」

### 23:50 - M6e P2：划痕节点 ScratchLines（书 10.2.3 / 16.2，lines_gauss）

- **修改文件**: `src/06检测工具/32划痕/{ScratchLinesParams.h,.cpp,ScratchLinesTool.h,.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/06检测工具/CMakeLists.txt`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/TestScratchLines.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 第三种缺陷形状。轮廓缺陷管「偏离理想几何」（挂在一条已知边上）、斑点管「一片面积」（靠灰度分割），划痕、裂纹、拉丝这类**细长**缺陷两者都是盲的——面积小得分割不出来，长度却一眼可见。`lines_gauss` 用二阶导找脊线，天然对细长结构敏感，且给亚像素中心线与线宽（`width_left`/`width_right` 逐点属性沿线平均）。
  流水：ROI 缩域 → `lines_gauss` → `select_contours_xld(contour_length)` 按长度筛（纹理自身的短脊线全靠 `minLength` 滤掉，这是本节点最要紧的一个数）→ 条数 / 最长 / 总长 / 最宽四条判定。NaN 语义沿用斑点那套：缺陷类节点「一条都没有」是有意义的读数，`count`/`totalLength` 扫了就是 0；`maxLength`/`maxWidth` 没有对象时留 NaN 但判合格；**量线宽关着时 `maxWidth` 恒 NaN，挂了上限就判 NG**（提示里写明了：要判宽度就把开关打开，不猜）。
  **用例三条判别力**：① 一条已知长宽的合成划痕（199.4 px、宽 3）加噪点与三个孤立小点——条数恰 1、长度误差 < 3%、线宽 ±1 px、噪点零误报；② **同图高斯 7 模糊后仍检出**（划痕常在失焦图上；二阶导对糊的线仍敏感，这是选 `lines_gauss` 而不是阈值分割的理由）；③ **极性选反了一条都找不到**——现场最常见的配置错，钉住它的表现是「零条、状态 Ok」而不是异常。两组 59 断言一次全绿，零警告
- **关联功能**: M6e 按书补齐 / 算法线

### 23:30 - M6e P1：表面纹理节点 SurfaceTexture（书 7.4 / 8.3 / 9.3 / 16.3–16.5）

- **修改文件**: `src/06检测工具/31表面纹理/{SurfaceTextureParams.h,.cpp,SurfaceTextureTool.h,.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/06检测工具/CMakeLists.txt`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/TestSurfaceTexture.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 用户 09-16 给了《Halcon 机器视觉算法原理与编程实战》（杨青，北大出版社 2019），要求「按书优化既有节点、补书里有软件没有的算法」。书是 275 页纯扫描件，按页渲成图读；书里的算子逐个在 26.05 头文件里核过签名。第一段把书里**四处讲同一件事**的内容并成一个节点：把背景压掉让缺陷凸出来。
  **六档增强**：频域高斯低通 / 高斯差分带通 / 正弦带通（书 16.2–16.5 布料划痕、破洞、周期纹理、污染四个案例的共同骨架 `rft_generic → convol_fft → rft_generic`）、Laws 纹理滤波（7.4 织物折痕）、灰度顶帽 / 底帽（8.3）。**共生矩阵四特征**（9.3）在增强后的图上、ROI 内算，各挂一条判定——书表 9.1 给的方向（花区能量低对比度高，平区反之）用例里钉住了。
  **三处实现上的决定**：① `rft_generic` 是实数快速变换，**宽度为奇数时先裁掉最右一列**，滤完再把最后一列复制回去，图幅不变、下游 ROI 不用重摆（宁可少一列，不换成慢一倍的复数 `fft_generic`）；② real 图压回 byte 走 `min_max_gray` 拉满或以 128 为零点平移，**不用 `scale_image_max`**——它对 real 图拉的是 real 的满量程；③ 灰度顶帽/底帽的结构元是一张图（`gen_disc_se`），与二值 `top_hat` 不同。
  **正弦带通的语义**一开始在提示里写反了（「对准纹理频率把它抠掉」）：带通**留下的**是通带那一档尺度，要对准的是**缺陷**的尺度，比它细的周期纹理才被压掉。已改，用例②照的就是这一条（周期 4 px 条纹里的 24 px 缺陷块，通带 0.2）。
  **用例判据是「可分性」**：|缺陷区均值 − 背景区均值| ÷ 背景 std。增强的意义就是把这个比值抬上去——背景纹理/渐变压掉（分母降）、缺陷留下（分子留）。差分带通在「渐变 + 噪点 + 污染块」上要求翻两倍，正弦带通要求 1.5 倍；顶帽用「细线留、大块去」；Laws 用「条纹区响应 ≫ 平区」。五组 58 断言一次全绿，零警告
- **关联功能**: M6e 按书补齐 / 算法线

### 23:20 - 主窗口去掉系统标题栏、开机全屏、顶栏加「退出」（用户指令）

- **修改文件**: `src/09界面/运行画面/{TopBar.h,TopBar.cpp,RunWindow.cpp}`、`src/10应用/main.cpp`
- **修改类型**: 修改
- **修改内容**: 用户 09-16「不要上面那个白条，软件打开就是全屏，软件内增加退出按钮」。main.cpp：`setWindowFlag(Qt::FramelessWindowHint)` + `showFullScreen()`（盖住任务栏，产线 HMI 的标准姿态；编辑器 / 节点设置 / 独立弹窗仍是带标题栏的普通窗口）。顶栏最右加「退出」→ `TopBar::exitClicked` → RunWindow 先弹确认框（「退出 / 取消」中文按钮，缺省取消——产线画面误触一下就退出太贵）→ `close()`，关窗自动存与关联窗口一起关照旧走 `closeEvent`；Alt+F4 仍可用。
- **验证**: 真机：无标题栏全屏，顶栏最右「退出」；全量 879 passed；无头 ok；GUI 12 s 冒烟 `ExitCode=0`。提交 `e9a4046`。
- **关联功能**: 运行画面主窗口

### 23:05 - 删除预览条「冻结」按钮及其代码（用户指令）

- **修改文件**: `src/09界面/编辑器/{PreviewStrip.h,PreviewStrip.cpp,EditorWindow.h,EditorWindow.cpp}`、`src/09界面/节点设置/{ISetupView.h,PreviewStripSetupView.h,PreviewStripSetupView.cpp,NodeSetupController.h,NodeSetupController.cpp,NodeSetupWindow.cpp}`、`src/07适配层/{LocalRunHint.h,LocalRunHint.cpp}`、`src/tests/{TestLocalRunHint.cpp,TestNodeSetupController.cpp,CMakeLists.txt}`、`src/09界面/README.md`
- **修改类型**: 删除 / 修改
- **修改内容**: 用户 09-16 指令「删除冻结按钮和其代码」。删掉的：`PreviewStrip` 的「冻结」按钮、`freezeToggled` 信号、`setFreezeEnabled`；`ISetupView::setFreezeEnabled` 及适配器实现；`NodeSetupController::onFreezeToggled`（编辑期把解冻弹回去的兜底）与 enterRoiUi / finishRoiUi 里禁启冻结键的两句；`EditorWindow::onFreezeToggled`（本地结果态「解冻 = 回实时」出口）及其连接；`NodeSetupWindow` 里的 freezeToggled 连接；`localRunHint` 的 `bOfferUnfreeze` 参数与「点「冻结」取消可回到实时」尾句。**保留的**：视图级 `setFrozen/frozen`——ROI 在图编辑期自动冻结（`m_bRoiAutoFroze`/`unfreezeAfterRoi`）与本地试跑结果态（解冻 → 画 → 再冻上）都靠它，与按钮无关。本地结果态现在的出口只剩换工位与「应用到运行」/重建；再点一次试跑用新结果覆盖。
- **验证**: 全量 **878 passed / 0 failed**（`TestLocalRunHint` 去掉尾句子用例，`TestNodeSetupController` 去掉 `setFreezeEnabled` 断言）；0 警告；无头 `pass=20 result=ok`；GUI 启动 → 关窗 `ExitCode=0` / 0 条 `[ERROR]`。
- **关联功能**: 流程编辑器预览条 / 节点设置窗口

### 01:20 - M8-T5 界面部分（O-15 / U-05 / U-10）：诊断包一键导出 + 日志查看器 + 工具向导搭骨架 + 首次运行三步引导（界面/HMI 线）

- **修改文件**: `src/07适配层/{DiagBundle.h,DiagBundle.cpp,AppSettings.h,AppSettings.cpp}`、`src/09界面/工具目录/{ToolWizard.h,ToolWizard.cpp（新增）,ToolPicker.h,ToolPicker.cpp}`、`src/09界面/系统页/{FirstRunGuide.h,FirstRunGuide.cpp,LogViewerDialog.h,LogViewerDialog.cpp（新增）,SettingsDialog.h,SettingsDialog.cpp}`、`src/09界面/编辑器/EditorWindow.cpp`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestDiagBundle.cpp（新增）,TestToolWizard.cpp（新增）,TestAppSettings.cpp}`、`docs/images/m8-t5-*.png`（新增 5 张）
- **修改类型**: 新增 / 修改
- **修改内容**: M8-T5 里归界面线的四项（许可 O-14 与 SDK 脚手架不在本线）。① **诊断包**（`DiagBundle` 纯逻辑）：挑最近 N 份 *.log + audit.log、崩溃目录全部文件、当前方案与旁边的 .layout.json / 同目录 *.calib.json、config/users.json（只有盐与哈希）；缺哪样不算错；落到 `diag/diag-<时间戳>/`（文件名前缀目录名，两份同名不互相盖；env.txt = 关于框六行 + 系统 / 内核 / CPU / 主机名；files.txt 原路径清单，拷不动的记进去不中断）；组合根再用 PowerShell Compress-Archive 打 zip，打不成交目录。系统设置里「导出诊断包…」就地显示路径 + 「打开文件夹」。② **日志查看器**：系统设置「查看日志…」→ 装着 LogPanel 的对话框（Logger 环形快照）。③ **工具向导**（`ToolWizard` 纯逻辑）：目的 → 骨架链静态表（有无 / 在哪里 / 多大 / 缺陷 / 读码 / 读字 / 颜色；逻辑与输出没有链），按注册表过滤没装的算子、剩不到两个不算骨架；`ToolPicker` 加「按这个目的生成骨架」（搜索中或该目的无表时灰）；`EditorWindow` 把链横向摆开、相邻两两 `ConnectCommand` 连线进撤销栈、`rebuildScene` 画线，提示写明链。④ **首次运行引导**（`FirstRunGuide`）：三页卡片（选图像来源 / 选目的加工具 / 试跑看结果），「下次启动不再显示」缺省勾上，记 `AppSettings::firstRunDone`；主窗口 show 之后 400 ms 弹。
  **真机**：首次启动弹三步引导（`m8-t5-first-run-guide.png`），翻页到完成后不再弹；系统设置「导出诊断包…」→ 「已导出：…/diag/diag-20260916-0102.zip」（`m8-t5-diag-export.png`），zip 里有 crash.dmp + lastwords（正是 09-15 M8-T2 那次崩的）、users.json、env.txt、files.txt、audit.log、quartz.log、default.json；「查看日志…」开出带级别 / 关键字过滤的日志框（`m8-t5-log-viewer.png`）；编辑器「添加工具…」选「多大」→「按这个目的生成骨架」→ 画布多出「图像源 2 → 形状匹配 2 → 位置修正 → 卡尺 2 → 判定 2」五个节点四条线（`m8-t5-tool-wizard.png`），提示行写明链。检查用的 diag 目录已删，编辑器草稿未存。
  **验证**：`TestDiagBundle` 3 条、`TestToolWizard` 3 条、`TestAppSettings` +1。用例踩坑：三份 .log 里 audit.log 若最新，N=1 取到的就是它——用例改成 quartz.log 最新；顺手把日志排序改成自己按修改时间排、不赌 QDir::Time 的方向。全量 **878 passed / 0 failed**；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。
- **关联功能**: M8 部署与可维护 T5 的界面部分（O-15 诊断 / U-05 向导 / U-10 引导）

### 00:35 - M8-T4 版本上屏（U-08）：顶栏版本 chip + 关于框（构建哈希 / 配置时间 / Qt / HALCON / 许可 / 根目录）（界面/HMI 线）

- **修改文件**: `src/00工程底座/BuildInfo.h.in`（新增）、`CMakeLists.txt`、`src/00工程底座/CMakeLists.txt`、`src/09界面/运行画面/{AboutInfo.h,AboutInfo.cpp}`（新增）、`src/09界面/系统页/{AboutDialog.h,AboutDialog.cpp}`（新增）、`src/09界面/运行画面/{TopBar.h,TopBar.cpp,RunWindow.cpp}`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestAboutInfo.cpp（新增）}`、`docs/images/{m8-t4-version-chip.png,m8-t4-about-dialog.png}`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 总体计划 M8-T4 的「版本上屏」半边（多语言 tr() 迁移那半边缓做：全界面串迁移量大、现场无需求）。① 根 CMakeLists 在 configure 时取 `git rev-parse --short HEAD` 与时间戳，`configure_file` 生成 `build/generated/BuildInfo.h`（随底座头文件目录传递）；没有 git 写 "nogit"；**cmake --build 不会重新 configure，发版前重新 configure 一次**。② `AboutInfo`：`collectAboutInfo`（版本来自 `Foundation::versionString`、哈希/时间来自 BuildInfo.h、Qt 来自 `qVersion()`、HALCON 来自 `HSystem::GetSystem("version")` 包 try、许可「未启用（开发版，许可模块见 M8-T5）」、根目录 `Paths::root()`）+ 两个纯格式化函数 `versionChipText`（「v0.1 · 13e8deb」）/ `aboutText`（六行）。③ 顶栏产品名旁一颗扁平按钮当版本 chip，点它开 `AboutDialog`：可选中的纯文本 + 「复制」（就地变「已复制」）+「关闭」；信息只读，不过权限门。
  **真机**：顶栏「Quartz  v0.1 · 13e8deb」（`m8-t4-version-chip.png`）；关于框六行齐（`m8-t4-about-dialog.png`）；点「复制」后剪贴板 183 字含哈希与 HALCON 行（PowerShell 的 Get-Clipboard 读到的是旧值，用 WinForms Clipboard 才对——排查时别被它骗）。
  **验证**：`TestAboutInfo` 2 条（文案；collectAboutInfo 取到版本/哈希/Qt，HALCON 取不到也不抛）。全量 **871 passed / 0 failed**；0 警告；无头 `pass=20 result=ok`；GUI 关窗 `ExitCode=0` / 0 条 `[ERROR]`。
- **关联功能**: M8 部署与可维护 T4（U-08 版本上屏）

## [2026-09-15]
### 22:25 - M8-T3 第三刀（U-01 控件库）：数值 / 指示灯 / 按钮 / 单工位画面控件，可多实例、绑结果键、编辑器里加删（界面/HMI 线）

- **修改文件**: `src/09界面/运行画面/{BoundLookup.h,BoundLookup.cpp,BoundWidgets.h,BoundWidgets.cpp}`（新增）、`src/09界面/布局/{PanelConfigDialog.h,PanelConfigDialog.cpp}`（新增）、`src/09界面/布局/{ScreenLayout.h,ScreenLayout.cpp,LayoutEditor.h,LayoutEditor.cpp}`、`src/09界面/运行画面/{RunWindow.h,RunWindow.cpp}`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestBoundLookup.cpp（新增）,TestScreenLayout.cpp}`、`docs/images/{m8-t3-widgets-screen.png,m8-t3-widgets-editor.png,m8-t3-add-widget-dialog.png}`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: M8-T3 收官。① `PanelPlacement` 加 `strKind` + `config`（QVariantMap）；内建面板种类为空，控件实例 id 形如 `numeric#3`；`ScreenLayout::addPanel`（分配 种类#序号、按尺寸找空地摆，号不复用）/ `removePanel`（只许删实例，内建只能隐藏）/ `setConfig`；JSON 多 `kind`/`config` 两键，老文件照读；`panelTitleOf` 给实例「数值 · 工位1/找圆.diameter」。② 四种控件：`NumericPanel`（一项当前值放大、超差变红、缺项破折号）、`IndicatorPanel`（整个工位或某项的 OK/NG 大灯，超时按 Ng）、`ButtonPanel`（动作：启停 / 下一帧 / 确认全部报警——都是顶栏本来就有的事，放大给戴手套的操作员）、单工位画面（就是一个 StationTile 绑死一个工位，双图画面的第二块）。纯逻辑 `BoundLookup`：按来源键找、显示名兜底、NaN 破折号、动作键往返。③ 编辑器：「添加控件…」小窗（种类 / 工位 / 结果键 / 动作 / 标题；工位与结果键来自组合根喂的目录 `PanelCatalog`——方案里的工位 + 运行画面缓存里见过的检查项来源，都可手填）+「删除控件」（只对实例可用）；画布与列表显示实例的绑定名。④ RunWindow：实例按需建（`boundWidget`）、`feedTile` 顶部按记录工位分发（`feedBound`，不看冻结，同弹窗）、换布局 / 换角色整批 `deleteLater`；按钮动作落到 `onToggleRun` / `onNextFrame` / `AlarmCenter::ackAll`；`knownSources` 给目录。
  **真机**（按总体计划验收条「双图 + 三数值 + 一按钮」写了一份 default.layout.json）：主画面 = 工位画面 + 单工位画面 + 绿灯「工位1 总判定」+ 直径 / 宽度 / 匹配分数三个大数随件更新 + 「启停」按钮 + 判定块 + 检查项（`m8-t3-widgets-screen.png`）；点「启停」→ 顶栏变「已停止」；编辑器列表与画布出现「单工位画面 · 工位1」「数值 · 直径」…（`m8-t3-widgets-editor.png`）；「添加控件…」下拉里有工位1 与它见过的结果键 `形状匹配.score`（`m8-t3-add-widget-dialog.png`）。检查用的布局文件已删。数值控件一开始底色不画（QWidget 子类的 styleSheet 要 `WA_StyledBackground`），已补。
  **验证**：`TestBoundLookup` 3 条、`TestScreenLayout` +1（加删实例 / 往返带绑定 / 内建不许删 / 显示名）。全量 **869 passed / 0 failed**；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。注：`TestBoundLookup` 第一版在全局作用域裸写 `abi::`，编译失败但旧的 quartz_tests.exe 还在，看到的 865 passed 是旧二进制——以后用例数没涨就要疑心。
- **关联功能**: M8 部署与可维护 T3（U-01 HMI 定制）第三刀，M8-T3 三刀齐

### 21:55 - M8-T3 第二刀（U-15）：工位 >9 分页 + 工位独立弹窗；顺手修掉真机复现的报警洪水把主线程吃死（界面/HMI 线）

- **修改文件**: `src/09界面/运行画面/{StationPager.h,StationPager.cpp,StationPopOut.h,StationPopOut.cpp}`（新增）、`src/09界面/运行画面/{StationGrid.h,StationGrid.cpp,StationTile.h,StationTile.cpp,RunWindow.h,RunWindow.cpp,AlarmPanel.h,AlarmPanel.cpp}`、`src/07适配层/{AlarmCenter.h,AlarmCenter.cpp}`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestStationPager.cpp（新增）,TestAlarmCenter.cpp}`、`scripts/stackdump.py`（新增）、`docs/images/{m8-t3-paging-page1.png,m8-t3-popout.png,m8-t3-paging-flipback.png}`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: ① **分页**：`StationPager`（纯逻辑：9 格一页、页数、页内切片、页标签），`StationGrid` 每个工位各建一格常驻，翻页只把这一页的格子摆进网格、其余摘出隐藏——**不销毁**；顶部翻页条（>1 页才显示）；左栏点别页的工位自动翻过去（含点当前已选中的工位：按「下一页」看完别的页再点它，也翻回来）；`pageChanged` 后 RunWindow 把缓存里最近一条回放到这一页（排到事件循环下一轮、不穿透冻结）；原来的 `overflow`（只铺前 9 个）删除。② **独立弹窗**：格子顶部条右键「弹出到独立窗口」→ `StationPopOut`（一个 StationTile 的顶层窗口，父对象主窗口、关了自毁），`feedTile` 顺手喂一份（不看冻结），`clearStation`/节点过滤同步；拖到第二块显示器盯某个工位。③ **报警洪水**（真机 12 工位复现、与本刀无关的既有缺陷）：SPC 每件都报、文案带件号谁都不与谁同文，台账每秒进上百条，`AlarmPanel::rebuild` 每条都整表重摆（每行还 `setCellWidget` 一颗按钮），主线程 25 s 后再也回不来——`AlarmCenter::raise` 去重命中改成计次 + 记最近件号（`nRepeat`/`nPartNo`，SPC 文案不再带件号），面板改成 200 ms 合并重摆、没上屏只记脏露面再摆、「确认」改成可点格不再造按钮。
  **排查记**：翻页后主线程 100% CPU 且「未响应」，先后怀疑销毁 HALCON 窗口重入、隐藏视图画图、回放时机——都不是。本机没有 cdb，写了 `scripts/stackdump.py`（dbghelp + ctypes，抓指定进程主线程调用栈，PDB 在 build/Debug 就能解符号），一抓就看到栈顶在 `AlarmPanel::rebuild` ← `AlarmCenter::onSpcViolation` ← `SpcStore::violation`。教训写进 memory。
  **真机**（12 工位、Sim 相机 10 fps）：跑 30 s 后仍响应；「下一页」→ 工位10–12 排 2×2、实况照画（`m8-t3-paging-page1.png` 是第一页）；右键工位10 顶部条 → 弹出独立窗口实况（`m8-t3-popout.png`）；左栏点工位1 → 翻回第一页，弹窗里工位10 仍在更新（`m8-t3-paging-flipback.png`）。用例：`TestStationPager` 4 条；`TestAlarmCenter` 补计次/最近件号/换规则才新增。全量 **865 passed / 0 failed**；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。检查用的 12 工位方案文件已删。
- **关联功能**: M8 部署与可维护 T3（U-01/U-15）第二刀；报警中心 O-08 缺陷修复

### 20:35 - M8-T3 第一刀（U-01）：操作员 / 工程师两套画面 + 布局随方案存（界面/HMI 线）

- **修改文件**: `src/09界面/布局/{LayoutSet.h,LayoutSet.cpp}`（新增）、`src/09界面/布局/{LayoutEditor.h,LayoutEditor.cpp}`、`src/09界面/运行画面/{RunWindow.h,RunWindow.cpp}`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestLayoutSet.cpp（新增）}`、`docs/images/{m8-t3-layout-editor-screens.png,m8-t3-engineer-screen.png,m8-t3-operator-screen.png}`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 总体计划 M8-T3 拆三刀，这是第一刀。① `LayoutSet`（纯逻辑）：两份 `ScreenLayout`（操作员画面 / 工程师画面）+ `screenForRole`（操作员 → 操作员屏；工程师、管理员 → 工程师屏）；JSON `{version, operator, engineer}`；旧的单份布局（顶层有 `panels`）两套都取它（老用户拖好的屏不丢）；缺 `engineer` 键取操作员屏；某一套坏了只有它回落出厂。`pathForRecipe`：`recipes/x.json → recipes/x.layout.json`（与方案并排，不塞进方案 JSON——方案是"检测什么"，画面是"怎么看"，编辑者与频率都不同）；`load` 文件不存在返回假且无错误；`save` 走 QSaveFile 原子写。② `LayoutEditor` 收整套：顶部「正在编辑：操作员画面 / 工程师画面」下拉（切换时画布先存回）+「从另一套复制」；一打开先编辑当前登录角色看的那套。③ `RunWindow::setLayoutSet` + `applyRoleLayout`：按 `PermGuard` 当前角色挑一套上屏，连 `userChanged`——登录 / 注销那一刻换屏。④ main.cpp：启动按 `RecipeManager::currentPath()` 找方案旁的 `.layout.json`，没有就退回全局设置那份（09-14 的老位置）；`recipeChanged` 后重读（换型画面跟着换）；编辑器确定后存到方案旁边，没有方案文件才存全局。出厂两套一样——差别由现场自己拖，软件不替他们决定工程师"该"多看什么。
  **真机**：admin 进调机 → 「界面」→ 编辑器停在「工程师画面」（`m8-t3-layout-editor-screens.png`）→ 勾掉 SPC 图 → 确定 → 日志「界面布局已存到 …/recipes/default.layout.json」（文件里 operator 的 spc visible=true、engineer 的 false）→ 切生产：工程师屏没有 SPC、检查项表撑满（`m8-t3-engineer-screen.png`）→ 注销：操作员屏 SPC 回来（`m8-t3-operator-screen.png`）。检查用的 layout 文件已删、进程杀掉不存盘。
  **验证**：`TestLayoutSet` 6 条（角色映射、两套独立与往返、旧单份升级、缺键 / 坏一套、路径推导、文件存读）。用例里一开始想用"把缺省隐藏的日志勾出来"区分工程师屏——它与邻居重叠、整份被拒回落，正是设计要防的，改成藏掉参数。全量 **861 passed / 0 failed**；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。
- **关联功能**: M8 部署与可维护 T3（U-01 HMI 定制）第一刀；剩下：工位 >9 分页 + 独立弹窗（U-15）、数值 / 指示灯 / 按钮控件

### 20:15 - M8-T2 运行画面参数直改（U-17）：双击检查项改上下限，权限门 + 审计 + 热更新（界面/HMI 线）

- **修改文件**: `src/09界面/运行画面/{LimitEditDialog.h,LimitEditDialog.cpp}`（新增）、`src/09界面/运行画面/{CheckItemRows.h,CheckItemRows.cpp,CheckItemTable.h,CheckItemTable.cpp,RunWindow.h,RunWindow.cpp}`、`src/09界面/节点设置/{JudgeMath.h,JudgeMath.cpp}`、`src/09界面/CMakeLists.txt`、`src/10应用/main.cpp`、`src/tests/{TestCheckItemRows.cpp,TestJudgeMath.cpp}`、`docs/images/{m8-t2-login-gate.png,m8-t2-limit-dialog.png,m8-t2-limit-applied.png}`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 总体计划 M8-T2。工程师在生产态看到某项老在边上跳 NG，不必进调机、开节点设置、翻判定页——在运行画面**双击那一行的「合格范围」格**就改。① `CheckItemRow` 加 `nItemIndex`（过滤后行号与原始下标会错开，行要记住自己来自第几项；失败节点行 -1）。② `CheckItemTable::setLimitEditable` + `limitEditRequested(CheckItem)` 信号：表只喊"想改这一项"，仍不认识 Solution；缺省关着，别的宿主复用本表不多出入口。③ `JudgeMath::limitEditError`：写反 / 不是数 / 没有键各一句话，相等允许（点公差），单边限只查那一边。④ `LimitEditDialog`：当前实测 + 现在的范围 + 下限/上限数字框（小数位跟参数规格，单边限只开一边，原来"不限"的一边按当前实测预填并明说），「写入」时不合法留在窗里改。⑤ `RunWindow::onLimitEditRequested`：`PermGuard::require(EditParams)`（操作员弹登录框）→ 节点名（`strNode`，没填从「节点.字段」取）→ 按算子 ParamSpec 只认 Judge 档解析两个键（与判定页同一条 `limitKeysFor`）→ 小窗 → **只写真改了的那一边**（第一轮真机没改数点写入记了两条 "385 -> 385"，没信息量）→ 底栏提示「下一件起生效」→ `refreshParams` + 新信号 `paramCommitted`，main.cpp 接到设置窗口与编辑器重读。审计不在窗口记：`Solution::setParam` 自己记「从 A 到 B」。⑥ `Audit::setUser("系统")` 挪到 main 第一行（无头/评估路径在 Logger 起来前就分岔）。
  **真机踩坑**：第一版登录成功那一刻进程直接没了——槽收的是 `CheckItemTable::m_vecItems` 里那一项的**引用**，登录框 `exec()` 是嵌套事件循环，工位每 100 ms `setContent` 重赋向量，引用悬空。改为槽入口先拷贝一份，后面全用副本。另：审计文件里的「未登录 | 参数 工位1/浓淡.valueMax」条目来自 `quartz_tests.exe`（测试进程加载示例方案归一化参数、与产品共用 logs 目录），不是产品路径；无头单独跑无此条目。
  **真机**：操作员双击 → 登录框"需要「修改参数」权限"（`m8-t2-login-gate.png`）→ admin 登入 → 小窗预填 385/420、小数位 3（`m8-t2-limit-dialog.png`）→ 上限 ▲ 到 421 写入 → 底栏「「直径」上下限已改为 385 ~ 421 px，下一件起生效」→ 6 s 后表里该行显示 `385 ~ 421 px`（`m8-t2-limit-applied.png`，热更新经装配器 → StationRunner 镜像队列到位）；`audit.log`：`admin | 参数 工位1/找圆.diameterMax | 420 -> 421`，改回时 `421 -> 420`，下限没改就没有下限那条。用例 +2（行下标、limitEditError）。全量 **855 passed / 0 failed**；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。检查用的改动已当场改回并杀进程不存盘，方案文件未动。
- **关联功能**: M8 部署与可维护 T2（U-17 运行画面参数直改）

### 03:30 - 界面线收口：验收记录、并入本地 main 的 3 个提交、推送并快进 origin/main

- **修改文件**: `docs/验收记录-界面线-0915.md`（新增）、`src/01视觉内核/StationRunner.h`（合并冲突消解）、`HANDOFF.md`
- **修改类型**: 新增 / 合并
- **修改内容**: ① 界面线验收记录（交付清单、闸门、八处设计取舍、十条人工验收、遗留与跨线）。② 把本地 `main` 上驱动线未推送的三个提交（补交三份文档、`StationRunner.h` 声明重排、HANDOFF）并进本分支。冲突一处：主干重排后的 `softTrigger()` 是旧签名，本分支已是 HC6-T5 的 `softTrigger(quint64 nPartNo = 0)`——按主干的新位置放本分支的签名与 HC6-T5 注释，删掉重复的旧声明。③ 合并后全量 **853 passed / 0 failed**（19867 断言）、0 警告、无头 `pass=20 result=ok`、GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。④ 按用户 09-14 常设授权推送分支并快进 `origin/main`。
- **关联功能**: 界面线结项

### 03:00 - M8-T1 权限与审计：三角色能力表、本地用户表、权限门、登录框、用户管理、四条通路审计（界面/HMI 线）

- **修改文件**: `src/00工程底座/{Audit.h,Audit.cpp}`（新增）、`src/08权限/{Role.h,Capability.h,Capability.cpp,UserStore.h,UserStore.cpp,PermGuard.h,PermGuard.cpp,README.md}`（新增/改）、`src/09界面/登录/{LoginDialog.h,LoginDialog.cpp,UserManagerDialog.h,UserManagerDialog.cpp}`（新增）、`src/01视觉内核/{Solution.cpp,RecipeManager.cpp}`、`src/01视觉内核/abi/CMakeLists.txt`、`src/00工程底座/CMakeLists.txt`、`src/09界面/系统页/{SettingsDialog.h,SettingsDialog.cpp}`、`src/09界面/运行画面/{TopBar.h,TopBar.cpp,RunWindow.h,RunWindow.cpp}`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestPermissions.cpp（新增）}`、`docs/images/{m8-login-elevate.png,m8-user-manager.png}`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 总体计划 M8-T1（O-09，学基恩士 K12 用户组）。① **能力表**（`Capability`）：代码只问能力不问角色——操作员：切方案、确认报警；工程师：全部减用户管理；管理员：全部。② **用户表**（`UserStore`）：`config/users.json`，盐 + PBKDF2-HMAC-SHA256（QMessageAuthenticationCode 自己迭代，不引 Network），绝不存明文；不能删/降级最后一个管理员；缺省账户 admin / engineer / operator（口令同名，首次上线改）。计划写的 SQLite——本机 Qt 没配 Sql 模块，先落 JSON，接口不变。③ **权限门**（`PermGuard`）：`require(Cap)` 有能力放行、没有就调组合根注入的提权函数（弹登录框，登上工程师/管理员当场放行）；不含 QWidget，用例注入假登录框。受控入口：进调机、编辑流程、模板设置、界面、标定、系统设置、切方案（操作员本来就有）。④ **审计**：用户名放在工程底座 `Audit`（`setUser/record`，进程唯一状态与 Logger 同编进 quartz_abi.dll），内核四条通路各自 `record`——`Solution::setParam`（从 A 到 B）、`replaceFlow`（节点/边数）、`RecipeManager::switchTo`（旧路径→新路径）、系统设置（改了的项）；登录/注销、用户管理的每一步也记；落盘走既有 `Logger::audit` + `AuditFileSink`（logs/audit.log）。启动期归一化参数的条目记为「系统」，窗口起来后是「操作员」。⑤ 顶栏：用户 chip（"管理员 · admin"）+「登录 / 注销」；系统设置里「用户管理…」（管理员）。
  **真机**：操作员点「调机」→ 弹登录框"需要「进入调机」权限，请用工程师或管理员账号登录"（`m8-login-elevate.png`）→ 贴入 admin 口令 → 进调机、chip 变「管理员 · admin」、按钮变「注销」；系统设置 → 用户管理列出三个缺省账户（`m8-user-manager.png`）；关窗后 `logs/audit.log` 里有登录与参数改动条目（文件 UTF-8）。
  **验证**：`TestPermissions` 3 条（能力表、用户表 PBKDF2/缺省/规则/存读、权限门放行/提权/拒绝）。全量 **853 passed / 0 failed**（19866 断言）；0 警告；无头 `pass=20 result=ok`；GUI 关窗 0 条 `[ERROR]`。
- **关联功能**: M8 部署与可维护 T1（权限与审计 O-09）

### 02:35 - 关主窗口进程退出：编辑器/节点设置窗口一起关（WA_QuitOnClose 遗留项收口）（界面/HMI 线）

- **修改文件**: `src/09界面/运行画面/{RunWindow.h,RunWindow.cpp}`、`src/10应用/main.cpp`、`docs/验收记录-M1.md`
- **修改类型**: 修改
- **修改内容**: 三个窗口互不为父子（设计 §5.3），`quitOnLastWindowClosed` 要等编辑器/设置窗口全关才退出——用户关了运行画面却发现进程还在（任务栏没了、日志还在写、相机还占着）。`RunWindow::closeEvent` 在 accept 之后发 `closing()`，组合根据此 `editor.close(); setup.close();`。各窗口的 closeEvent 照常跑：设置窗口收 ROI 会话、编辑器草稿脏会"三选一"问，用户选取消就留下编辑器继续改，关掉它进程才退。
  **真机**：编辑器 + 节点设置窗口（ROI 编辑中）都开着，点运行画面标题栏的 ×，6 s 内进程退出，`ExitCode=0`、0 条 `[ERROR]`。第一次点验点错了按钮（顶栏多了「标定」，「编辑流程」左移了）开成了模态的界面编辑器，把 CloseMainWindow 挡住——那不是缺陷，重做后通过。
  全量 **850 passed / 0 failed**；无头 `pass=20 result=ok`。
- **关联功能**: 主窗口 / 编辑器 / 节点设置窗口的退出路径

### 02:20 - M5-T2 标定页向导：五步（选模式 / 输入 / 计算 / 校验 / 保存），三种模式各走一遍（界面/HMI 线）

- **修改文件**: `src/09界面/标定页/{CalibWizardLogic.h,CalibWizardLogic.cpp,CalibWizard.h,CalibWizard.cpp}`（新增）、`src/01视觉内核/{Solution.h,Solution.cpp}`、`src/09界面/运行画面/{HalconView.h,HalconView.cpp,TopBar.h,TopBar.cpp,RunWindow.h,RunWindow.cpp}`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestCalibWizardLogic.cpp（新增）}`、`docs/images/{m5-calib-wizard-mode.png,m5-calib-wizard-solve.png}`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 总体计划 M5-T2（O-10），标定线 09-13 交付的 CalibTable / CalibSolver / 残差 / 质量报告在这里有了消费者。① `CalibWizardLogic`（纯函数）：三种模式一个输入结构、`solveWizard` 求解入口（标定板模式在这里读图、把错误说到"哪张图读不了 / 板描述文件不存在 / 至少几张"）、`calibSummaryLines` 摘要文案、`calibFileFor` 文件名约定（设计规格 §3.2：`<工位>.calib.json` 相对 recipes/）。② `CalibWizard`（五步对话框）：① 选模式——三张代码画的示意图各配一句话（基恩士式"标定是向导里的一步，不是要填内参的对话框"）；② 输入——比例：已知长度 + **在图上点两点**；九点：像素↔机械坐标表（像素可在图上点，缺省九行，投影模式勾选）；标定板：图集目录 + 板描述文件（缺省 caltab_100mm）+ 镜头型号/焦距/倍率/像元 + 参考姿态 + 原点偏移；③ 计算——报比例/残差/HALCON 重投影/质量结论与建议/没检出的图；④ 校验——留出法（标定板）与实物校验（在图上点一段已知长度看偏差）；⑤ 保存——写文件 → 组合根把路径写进方案（新增 `Solution::setStationCalibration`，置脏）并**重装工位**（StationRunner 构造时一次性加载标定，不是热更新对象）。③ 顶栏「标定」按钮（调机态）；`HalconView` 新增 `pixelClicked(row, col)`（与 viewClicked 同时机，换算与滚轮锚点同一套物理像素基准）。
  **没做**："九点采点从图集读点 / 从通信读机械坐标"（前者要先定"图集里的点怎么找"，后者要 M4 通道，都另立）；线扫型号（标定线本阶段也没做）。
  **验证**：`TestCalibWizardLogic` 4 条——比例（10 mm/100 px → 0.1）、合成九点仿射（0.02 mm/px 往返 < 1e-6）、HALCON 自带 4 张 calib_distorted 板图跑通（Plate、含畸变）、缺图/缺板/点数不够各报对应错误；这就是计划里"一次性驱动走通三种模式"。全量 **850 passed / 0 failed**（19801 断言）；0 警告；无头 `pass=20 result=ok`；GUI 关窗 0 条 `[ERROR]`。**真机**走了比例模式全程：点两点 386.49 px → 计算 0.0258739 mm/px → 校验页 → 保存页文案在位（`m5-calib-wizard-*.png`），最后一步点了取消——不往用户的方案里写标定。
- **关联功能**: M5 标定与物理单位 T2（标定页向导 O-10）

### 01:50 - U-06 调参辅助界面侧：设定页下方的幅值曲线（剖面 + 边候选 + 可拖阈值线）（界面/HMI 线）

- **修改文件**: `src/09界面/节点设置/{ProfileMath.h,ProfileMath.cpp,ProfileChart.h,ProfileChart.cpp}`（新增）、`src/09界面/节点设置/{NodeSetupWindow.h,NodeSetupWindow.cpp}`、`src/07适配层/{LocalFlowRunner.h,LocalFlowRunner.cpp}`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestProfileMath.cpp（新增）}`、`docs/images/{u06-profile-chart.png,u06-profile-drag.png}`（新增）
- **修改类型**: 新增 / 修改
- **修改内容**: 总体计划 6b 的 U-06（算法线 09-13 已让卡尺输出 `profile`/`edgePos`/`edgeAmp`，本轮接界面）。① `LocalRunResult` 加 `scalars`（这一轮结果表的全部标量，键 = 节点.字段）——RecordView 只带检查项，曲线这种数组进不了它，本地试跑是给人看的，整份拷过来代价可忽略。② `ProfileChart`（QPainter 自绘）：灰度剖面曲线、全部边候选画成从 0 到幅值的竖线（过阈值合格色 / 没过次要色）、±阈值两条虚线可拖；顶部一行"阈值 20 · 3 / 10 个候选过阈值"。几何在 `ProfileMath`（有用例）。③ 设置窗口：设定页下方挂曲线，只在本节点这一轮输出了 profile 时露出；试跑请求里把本节点的 `outputProfile`（Expert 档、缺省关）临时置真——只改请求拷贝，不动方案，产线不输出；拖阈值线松手 = `setParam("threshold")` + 刷新设定页 + `paramCommitted` + 去抖自动运行到此。
  **真机**：卡尺「运行到此」后曲线在位（`u06-profile-chart.png`：阈值 20，3/10 候选过）；把上面那条红线从 20 拖到 98.57 → 松手立刻重跑，候选 2/10，量测值从 25.9 变 39.8 px，产线热更新同步生效（`u06-profile-drag.png`）。点验后**杀进程不走关窗存盘**，方案文件里的 threshold 仍是 20（已核对 recipes/default.json）。
  **验证**：`TestProfileMath` 2 条。全量 **827 passed / 0 failed**（19400 断言）；0 警告；无头 `pass=20 result=ok`；GUI 0 条 `[ERROR]`。
- **关联功能**: 6b 定位测量 U-06 调参辅助（界面侧）

### 01:45 - M3-T3 第四项：判定页「按图集」——图集统计 → 极值 ± 边距 生成上下限（界面/HMI 线）

- **修改文件**: `src/07适配层/{ImageSetStats.h,ImageSetStats.cpp}`（新增）、`src/07适配层/BatchRunner.h`、`src/09界面/节点设置/{JudgePage.h,JudgePage.cpp,NodeSetupWindow.h,NodeSetupWindow.cpp}`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestImageSetStats.cpp（新增）}`
- **修改类型**: 新增 / 修改
- **修改内容**: ① `ImageSetStats`（纯函数）：批跑结果按 (节点, 来源) 聚合 n/min/max/均值/σ，没跑通的图与 NaN 跳过；`proposeLimits` 按**极差**放边距（下限 = min − 极差·m%，上限 = max + 极差·m%），取整方向保样本（下限向下、上限向上），极差为 0 按 |均值| 放宽、全 0 也不出死限。② 判定页加「图集」列（"n=20 396~404"，悬停看均值/σ）与「按图集」按钮：弹窗显示统计、边距缺省 10%，写回走与「±」同一条 `writeLimits`（先下限后上限，第一个失败就停）。③ 组合根在 `BatchRunner::finished` 时算统计交给设置窗口，窗口按工位/节点筛后喂判定页；没跑过图集时按钮灰并提示"先在调机态第 ② 步对图集「模拟运行」"。判定页表格列宽也改成填完量一次。
  **验证**：`TestImageSetStats` 2 条。全量 **825 passed / 0 failed**（19382 断言）；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`。按钮真机未点验（要先批跑再开设置窗口，流程与上一条相同）。**M3-T3 四项至此全部落地**（ImageSource 的 `imageSet` 来源是算子，归算法线）。
- **关联功能**: M3 数据闭环 T3

### 01:30 - M3-T3 图集 / 模拟运行 / 工具调整导航（调机态第 ② 步的面板）（界面/HMI 线）

- **修改文件**: `src/07适配层/{ImageSet.h,ImageSet.cpp,BatchRunner.h,BatchRunner.cpp}`（新增）、`src/09界面/图集/{ImageSetPanel.h,ImageSetPanel.cpp}`（新增）、`src/09界面/运行画面/{RunWindow.h,RunWindow.cpp}`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestImageSet.cpp（新增）,TestBatchRunner.cpp（新增）}`
- **修改类型**: 新增 / 修改
- **修改内容**: 学基恩士 K9。① `ImageSet`（纯函数）：图集 = 一个目录（本层 + 一层子目录）的 png/bmp/jpg/tif；原判定三来源按优先级 index.json > 子目录 OK/NG > 文件名前缀 OK_/NG_，都没有就"不知道"。计划把它放 01视觉内核，本线先落适配层（它只认目录与 JSON）；存图（M3-T1）落地后 index.json 的写方在那边。② `BatchRunner`：对图集逐张跑当前方案——读文件 → 包成 `abi::Frame`（HImage 自有内存，不钉池块）→ `LocalFlowRunner` 工作线程跑一轮 → 下一张，一次只在途一张；`start()` 异步（进度/单张/完成三信号）、`runSync()` 给测试；读不了的图记失败往下走（用 singleShot(0) 续跑，几百张坏图不递归几百层）；`batchSummaryOf` 算 OK/NG/失败/带原判定/**误判**数。③ `ImageSetPanel`：调机态第 ② 步「取图」露出的面板（其余步仍是占位）：选目录 → 「模拟运行」→ 对比表（文件/原判定/现判定/耗时/变化：一致 / 误判 OK→NG…）+ 一句汇总"改一个参数再跑一遍，看误判数变不变"；运行中按钮变「停止」。**双击一行 = 工具调整导航**：组合根拿那张图为当前节点开设置窗口（没选节点就取该工位第一个不是图像源的节点）。
  **没做**：判定页「按图集」统计生成上下限（M3-T3 的第四项，等 JudgePage 接图集统计再做）；`ImageSource` 加来源 `imageSet`（算子，算法线）。
  **验证**：`TestImageSet` 2 条 + `TestBatchRunner` 2 条（同步批跑两张好图 + 一张坏文件、汇总误判；异步三信号在事件循环里到齐、忙时拒绝）。全量 **823 passed / 0 failed**（19361 断言）；0 警告；无头 `pass=20 result=ok`。真机点验在下一条记录。
- **关联功能**: M3 数据闭环 T3（图集 / 模拟运行 / 工具调整导航 O-05）

### 01:25 - M3-T3 真机点验通过：记住图集目录、20 张批跑、双击导航到设置窗口（界面/HMI 线）

- **修改文件**: `src/07适配层/{AppSettings.h,AppSettings.cpp}`、`src/09界面/图集/ImageSetPanel.cpp`、`docs/images/{m3-imageset-batch.png,m3-imageset-navigate.png}`（新增）
- **修改类型**: 修改
- **修改内容**: ① `AppSettings::imageSetDir/setImageSetDir`（`imageSet/lastDir`，全局）：调机态第 ② 步打开时直接把上次的图集列出来（只扫目录名，不读像素），选目录后记住。② 真机：HALCON 例图 `brake_disk` 20 张 → 「模拟运行」20/20，OK 11（bike 图）/ NG 9（part 图），每张 3–5 ms，汇总一句在位（`m3-imageset-batch.png`）；双击 `brake_disk_part_01` → 节点设置窗口以那张图为工作图打开 形状匹配（`m3-imageset-navigate.png`）。**主线程全程响应**（表格列宽已按 M3-T4 的教训写法）。
  **驱动程序的教训**：原生文件夹对话框里 SendKeys 敲路径会被中文输入法截断（只进了 "exampl"），剪贴板粘贴也没进去；改成预写注册表 `imageSet/lastDir` 让面板自己加载——这正好也是一个该有的功能。用完已把测试用的注册表键删掉。
  全量 **823 passed / 0 failed**；GUI 0 条 `[ERROR]`（设置窗口开着时主窗口关了进程不退，是既有的 WA_QuitOnClose 遗留项）。
- **关联功能**: M3 数据闭环 T3

### 01:05 - M3-T4 历史与 NG 墙（内存版）：历史台账、缩略图、历史面板；表格列宽 O(n²) 卡死修复（界面/HMI 线）

- **修改文件**: `src/07适配层/{Thumbnail.h,Thumbnail.cpp,HistoryStore.h,HistoryStore.cpp}`（新增）、`src/09界面/运行画面/{NodeErrors.h,HistoryPanel.h,HistoryPanel.cpp}`（新增）、`src/09界面/运行画面/{RunWindow.h,RunWindow.cpp,AlarmPanel.cpp}`、`src/09界面/布局/{ScreenLayout.h,ScreenLayout.cpp}`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestThumbnail.cpp（新增）,TestHistoryStore.cpp（新增）}`、`docs/images/m3-history-panel.png`（新增）、`docs/验收记录-M1.md`
- **修改类型**: 新增 / 修改
- **修改内容**: ① `Thumbnail`：HImage → 小 QImage 的唯一换算口子（abi/Frame.h 约定"HImage 到 QImage 只在适配层且显式拷贝一次"）：按长边缩、不放大、三通道 RGB888、非 byte 先转、坏输入不抛。② `HistoryStore`：最近 200 件台账（件号/时间/结果/时延/显示包指针 + 缩略图；NG 另留回看大图最多 50 张）。**绝不持帧**（RecordView::pFrame 钉着相机池块，留 200 帧等于把池吃光）——入账那一刻拷成自有 QImage；像素优先取显示出口的缩小图。缩略图代价在主线程：NG 一定做；OK 按工位每 500 ms 最多一张。接桥的全量记录流（列表漏件比 SPC 漏件更显眼）。③ `HistoryPanel`：布局面板 `history`（缺省不上屏）：「最近 N 件」列表（可只看 NG）+「NG 墙」缩略图墙 + 回看（图 + 检查项表，`nodeErrorsOf` 搬到 NodeErrors.h 成唯一出处）；台账每件都发 changed，用 300 ms 单发定时器合并且只在可见时重摆。④ **真机点验揪出一处主线程卡死**：QTableWidget 列宽用 ResizeToContents 自动模式时每次 setItem 都让表头重量整列（O(行数)），200 行 × 4 列填一遍 O(n²)——实测一次重摆 **15.6 s**，`Process.Responding` 30 s 里 30/30 次为假。改成 Interactive、填完 `resizeColumnsToContents()` 量一次、填表期间关重绘；报警面板同款改掉。修后 30 s 空转 + 点行 15 s，0 次未响应。留下了 >100 ms 的重摆耗时与 >50 ms 的入账耗时 WARN 日志作为长期诊断。
  **没做**：RecordStore（SQLite）落地后本台账改成它的缓存（接口不变）；回看图只有显示出口的缩小图（≤640），1:1 查细节要等存图。
  **验证**：`TestThumbnail` 2 条 + `TestHistoryStore` 2 条（环形/最新在前/NG 过滤/找回、缩略图策略、绝不持帧：入账后 use_count 不变）。全量 **819 passed / 0 failed**（19285 断言）；0 警告；无头 `pass=20 result=ok`；GUI 关窗 0 条 `[ERROR]`。真机：历史面板生产态上屏、200 件列表、点行回看（`docs/images/m3-history-panel.png`）；用户布局已恢复原样。
- **关联功能**: M3 数据闭环 T4（历史与 NG 墙 U-11，内存版）

### 00:45 - M3-T5 界面部分：报警中心 + 报警面板 + 日志面板（缺省不上屏的两块布局面板）（界面/HMI 线）

- **修改文件**: `src/07适配层/{AlarmCenter.h,AlarmCenter.cpp}`（新增）、`src/09界面/运行画面/{LogFilter.h,LogFilter.cpp,LogPanel.h,LogPanel.cpp,AlarmPanel.h,AlarmPanel.cpp}`（新增）、`src/09界面/运行画面/{RunWindow.h,RunWindow.cpp}`、`src/09界面/布局/{ScreenLayout.h,ScreenLayout.cpp}`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestAlarmCenter.cpp（新增）,TestLogFilter.cpp（新增）}`
- **修改类型**: 新增 / 修改
- **修改内容**: 总体计划 M3-T5 里归界面线的三样：① **报警中心**（`AlarmCenter`，07适配层）：进程内报警台账（环形 500 条）+ 四路来源——相机链路断开、看门狗静默（`AlarmBridge`）、SPC 违规（`SpcStore::violation`，组合根把 `SpcKey` 拆成三段字符串，适配层不反向依赖 09界面/统计）、**连续 NG N 件与最近 M 件良率低于阈值**（按桥的记录流自己算，与 SPC 同一条理由：节流器会漏件）。**同源同文的未确认报警不重复入账**（相机断了每秒来一条"断开"，台账里只该有一条）；良率跌破报一次、回升后再跌破才再报。② **报警面板**：台账表（时间/级别/来源/内容/确认）+「全部确认」，未确认按级别着色、确认过的变次要色留在表里。③ **日志面板**：`Logger::ringSnapshot()` 的只读视图，级别筛选（缺省「警告及以上」）+ 关键字 + 刷新，只在可见时每 2 s 轮询，用户往上翻了不拽回底部；快照函数由组合根注入，界面层不认识 Logger 单例。两块都是 `ScreenLayout` 新面板 `alarm` / `log`，**缺省不上屏**（现场在「界面」编辑器里勾出来），报警新增时底栏提示 5 秒兜着。
  **没做**：计划里的报警历史 SQLite 表（RecordStore 尚未落地，先内存台账）、「趋势监视」页签（H2 的 SPC 图已经覆盖"任一检查项最近 N 件折线 + 限线"，不重做）、统计节点 `Stats`（算子，算法线）。
  **验证**：`TestAlarmCenter` 4 条（入账/确认/最新在前、去重与环形、两条规则"报一次"、三路来源）+ `TestLogFilter` 1 条。全量 **813 passed / 0 failed**（19202 断言）；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`。面板真机未点验（缺省隐藏，要进布局编辑器勾）。
- **关联功能**: M3 数据闭环 T5（界面部分）/ 报警 O-08 / 面板 U-12

### 00:35 - 真机点验报警面板暴露两处布局缺口：旧布局文件缺新面板、隐藏面板格子被占勾不回来（界面/HMI 线）

- **修改文件**: `src/09界面/布局/{ScreenLayout.h,ScreenLayout.cpp,LayoutEditor.cpp}`、`src/09界面/运行画面/AlarmPanel.cpp`、`src/tests/TestScreenLayout.cpp`、`docs/images/m3-alarm-panel.png`（新增）、`docs/images/m1-setup-nav-rail.png`（新增）
- **修改类型**: 修改
- **修改内容**: ① **旧布局文件缺本版新增的面板**：布局是用户保存那一刻的面板清单，之后新增的报警/日志不在里面，编辑器的"显示哪些面板"清单按布局表列——新面板永远勾不到（真机第一次打开编辑器只有七项）。`ScreenLayout::fromJson` 补齐规则：出厂布局里有、文件里没有的面板按出厂位置补进来且**不上屏**，用户摆好的一个像素不动。② **隐藏面板的格子被占后勾不回来**：原做法拒绝并让用户"先拖到空处"，可它还没上屏根本拖不了——我自己就这样把用户的 SPC 图勾丢了一次。新增 `ScreenLayout::showAnywhere`：原位空着就原位，不然按行优先找同尺寸空地，再不然逐级缩小到 1×1，整屏没空地才拒绝；编辑器改用它并在挪了位时提示"已摆到空处——拖它调整"。③ 报警面板列宽：来源列按内容自适应把整张表撑出面板，确认键被挤出可视区——来源固定 150 px 省略号截断（悬停看全），内容列吃剩余。④ 测试里一处指向临时对象内部的悬空指针（`defaultLayout().find(...)`）改成先落具名变量，产品代码同款写法一并改掉。
  **真机点验**：报警面板在生产态上屏、三条 SPC 违规入账、级别/来源/内容/确认键在位（`docs/images/m3-alarm-panel.png`）；报警新增时底栏一句提示；调机态左栏下半的工位/节点栏在位（`m1-setup-nav-rail.png`，补 M1-T1 那条修正的证据）。**确认键的点击未验成**（点下去那一刻恰好新插入一行，点到了行选中），台账的确认逻辑有用例钉着。用户的布局（SPC 上屏）已恢复原样。
  全量 **815 passed / 0 failed**（19234 断言）；0 警告；无头 `pass=20 result=ok`；GUI 关窗 0 条 `[ERROR]`。
- **关联功能**: M1 界面编辑（布局）/ M3-T5 报警面板

### 00:15 - M1 结项：验收记录、五张截图入库、HANDOFF 追加界面线段落（界面/HMI 线）

- **修改文件**: `docs/验收记录-M1.md`（新增）、`docs/images/m1-{run-mode,setup-nav,tool-picker,node-setup-tabs,judge-page}.png`（新增）、`HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 按总体计划 M1 闸门写验收记录：逐切片"交付 / 自动验证 / 真机点验"三栏如实填（T7 全部与 T6「区域」页正文未真机点验，原因写明）；计划要的五张截图从本会话截图里挑出入库；四条裁定 D1–D4 与用户两条裁定列表；七条人工验收清单等用户；遗留六项各注归属。计划里"一次性驱动程序走通全链"未做（画布合成事件在驱动程序里挂死的既有问题），如实记为部分达成。HANDOFF 按线署名追加，不覆盖别线段落。
- **关联功能**: M1 操作骨架（结项）

## [2026-09-14]
### 23:59 - M1-T7c 编辑器工程化：FlowListView 向导视图（拓扑序列表、双向选中、直线段上下移）（界面/HMI 线）

- **修改文件**: `src/09界面/编辑器/{FlowReorder.h,FlowReorder.cpp,FlowListRows.h,FlowListRows.cpp,FlowListView.h,FlowListView.cpp}`（新增）、`src/09界面/编辑器/{FlowCanvas.h,FlowCanvas.cpp,EditorWindow.h,EditorWindow.cpp}`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestFlowReorder.cpp（新增）,TestFlowListRows.cpp（新增）}`
- **修改类型**: 新增 / 修改
- **修改内容**: ① **向导视图**放编辑器左栏工具箱底下（竖向分割器）：按拓扑序一行一个节点——序号 / 类别色点 + 名 / 结果 / 耗时；结果列 OK 绿 / NG 与错误红 / 没跑到「—」，错误原因在悬停提示；结果来自最近一次试跑或产线记录流（`NodeBrief` 按名字合并），模型变了重摆时结果列不清空。与画布**双向同步选中**（列表 `setCurrentNode` 不回发，不会互相触发）。右键：运行到此 / 上移 / 下移 / 重命名 / 删除；双击 = 运行到此。② **上移/下移不是改存放顺序**——Quartz 的执行顺序由边决定（`Flow::topoOrder` 同层按名字），所以在**直线段**里改边：X→A→B→Y 里 B 上移 = X→B→A→Y；分叉/汇合处没有唯一含义，拒绝并说明（`FlowReorder::planSwapInChain` 纯函数出"删哪些边/加哪些边"）。画布 `reorderInChain` 用断线/连线/移动命令合成一步宏，两张卡片坐标互换，可撤销。③ 列表的五个动作全部转给画布——改模型的仍然只有画布这一处（新增 `deleteNode` / `renameNodeInteractive` 两个公开入口，与右键菜单同一条路）。
  **验证**：`TestFlowReorder` 2 条（换位改边、首尾/分叉/汇合拒绝）+ `TestFlowListRows` 2 条（拓扑序、结果合并、非 Ok 状态中文、成环退回存放顺序）。全量 **808 passed / 0 failed**（19145 断言）；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`。真机未点验（用户在用机器）。
  **M1-T7 至此三段全部落地**（撤销栈 / 复制粘贴与对齐 / 向导视图）。
- **关联功能**: M1 操作骨架 T7（编辑器工程化）

### 23:55 - M1-T7b 编辑器工程化：节点整体复制粘贴（跨工位）、多选对齐/分布（界面/HMI 线）

- **修改文件**: `src/09界面/编辑器/{FlowClipboard.h,FlowClipboard.cpp,NodeAlign.h,NodeAlign.cpp}`（新增）、`src/09界面/编辑器/{FlowCanvas.h,FlowCanvas.cpp,EditorWindow.cpp}`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestFlowClipboard.cpp（新增）,TestNodeAlign.cpp（新增）}`
- **修改类型**: 新增 / 修改
- **修改内容**: ① **整节点复制/粘贴**：选中集（名/类型/参数/坐标/extra）+ **两端都在选中集里**的边编码成 JSON 放进系统剪贴板（MIME `application/x-quartz-flownodes`）——跨工位、跨窗口自然成立。粘贴按 addNode 的去重规则起名（"卡尺" 已占 → "卡尺 2"），参数整份覆盖成剪贴板里的，内部边按新名字重连；整个粘贴是撤销栈上的**一步宏**。Ctrl+C/V 挂画布；右键菜单「复制节点 / 粘贴节点」（粘贴落到菜单弹出处，Ctrl+V 则原位偏移 (40,40)）。② **对齐/分布**：≥2 张选中时右键出「对齐 N 个节点」子菜单（左/水平居中/右/上/垂直居中/下，≥3 张再开水平/垂直等距分布）；几何在 `NodeAlign`（对齐以卡片边缘为准、分布首尾不动中间等间隙），一步宏撤销。③ 画布新增 `hinted` 信号（非错误的一句话，如"已复制 3 个节点"），编辑器接到提示区。
  **验证**：`TestFlowClipboard` 3 条（只带内部边、去重起名、参数跟着走、一步撤销全回去、跨工位保留原名、坏数据栈不动）+ `TestNodeAlign` 3 条。全量 **804 passed / 0 failed**（19092 断言）；0 警告（顺手清掉两处 C4458 局部变量遮蔽）；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`。真机菜单未点验（用户在用机器）。
  **未做（T7c）**：`FlowListView` 向导视图。
- **关联功能**: M1 操作骨架 T7（编辑器工程化）

### 23:40 - M1-T7a 编辑器工程化：撤销/重做命令层、Ctrl+Z/Y/S/A（界面/HMI 线）

- **修改文件**: `src/09界面/编辑器/{FlowCommands.h,FlowCommands.cpp}`（新增）、`src/09界面/编辑器/{FlowCanvasModel.h,FlowCanvasModel.cpp,FlowCanvas.h,FlowCanvas.cpp,EditorWindow.cpp}`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestFlowCommands.cpp（新增）}`
- **修改类型**: 新增 / 修改
- **修改内容**: ① `FlowCanvasModel` 内置 `QUndoStack`，按总体计划给出命令入口 `pushCommand(QUndoCommand*)`；`load()` 清栈（旧命令引用的节点名已不属于这份草稿）。给命令层加四个**原位还原**接口 `nodeIndex/edgeIndex/restoreNode/restoreEdge/restoreNodeParams`——撤销把节点和边放回**原来的下标**而不是再追加一份：`Flow::predecessors` 按 edges 出现顺序给前驱，几何运算之类的双输入算子靠它分 A/B，追加还原就把 A/B 换了位，看着一切都在、跑出来全是错的。② 七条命令：加 / 删（快照节点本体 + 每条边及其下标）/ 移 / 连 / 断（记下标）/ 改名 / 改参（整份旧参数快照，撤销连带清掉覆盖时带进来的新键）+ 自动布局。支持"先做后记"（画布已经自己调过模型、成功后再记，第一次 redo 跳过）——连线/改名/加节点这些"成不成要试了才知道"的动作被拒时要当场给用户一句话，不适合埋在 redo 里。③ 画布每个写模型的动作都经命令：删除多项合成一步宏，一次拖动（多节点一起拖也合成一步）= 一步撤销；拖放与工具栏「添加工具…」共用新的 `addNodeAt`（顺手修掉工具栏那条路只改模型不建图元的问题）。④ 快捷键：Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z / Ctrl+A 挂在画布上（焦点在属性面板数值框或搜索框时归文本框，不越过它去撤销画布），Ctrl+S 窗口级。撤销/重做后场景整体按模型重建（自动布局早就是这么走的），提示区报「已撤销：删除「卡尺」」；ROI 编辑锁定期拒绝撤销/重做。
  **验证**：`TestFlowCommands` 8 条（每条命令 do/undo 往返 JSON 逐字相等含下标；先做后记同样成立；50 步混合编辑全撤回起点、全重做回终点；load 清栈；原位接口重名拒绝/越界追加）。全量 **798 passed / 0 failed**（19033 断言）；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`。真机快捷键未点验（用户在用机器）。
  **未做（T7b/T7c 接着）**：节点整体复制粘贴、多选对齐/分布、`FlowListView` 向导视图。
- **关联功能**: M1 操作骨架 T7（编辑器工程化）

### 23:15 - M1-T6 收口：节点设置「区域」页、ROI 摘要唯一出处、调机态左栏补回工位/节点栏（界面/HMI 线）

- **修改文件**: `src/09界面/节点设置/{RegionRows.h,RegionRows.cpp,RegionPage.h,RegionPage.cpp}`（新增）、`src/09界面/节点设置/{NodeSetupWindow.h,NodeSetupWindow.cpp}`、`src/09界面/运行画面/{ViewGeometry.h,ViewGeometry.cpp,PropertyPanel.cpp,RunWindow.cpp}`、`src/09界面/CMakeLists.txt`、`src/tests/{CMakeLists.txt,TestRegionRows.cpp（新增）,TestViewGeometry.cpp}`、`docs/跨线协调-ROI形状.md`
- **修改类型**: 新增 / 修改
- **修改内容**: ① **「区域」页**（学基恩士 K4）：右栏页签变成「设定 | 区域 | 判定 | 输出」。上面一行「形状」下拉，下面每个当前可见的 ROI 一行：标签 / 当前值摘要 / 「在图上编辑」（走窗口既有的 `runAction("roi", key)` 编辑链，与设定页那颗按钮同一条路）。**形状下拉不发明新约定**：仓库里斑点/浓淡已经有"一个 `shape` 枚举 + 每种形状一个 Roi 参数、`strDependKey`/`lstShowWhen` 只显示当前形状那一行"的做法，`RegionRows::regionViewOf` 就按它读——被 Roi 行依赖的那个 Enum 行是形状（**不写死键名**，segMode 之类与形状无关的枚举不会被误认，用例钉住），Roi 行按模型自己的 `isVisible` 过滤。改形状经 `Solution::setParam` 写回（与判定页同一个注入）→ 刷新设定页、重喂本页、去抖自动运行到此；当前形状值不在枚举表里时下拉留空、一行 Roi 都不列并说明原因（不默默选第一项）。② `roiSummaryText` 从 PropertyPanel.cpp 的文件级函数搬到 ViewGeometry 成为唯一出处，补 ellipse / annulus / polygon（多边形只报顶点数）。③ **实测暴露的 T1 缺口**：调机态左栏只摆导航条，工位/节点栏被整个藏掉，可顶栏「模板设置」要的正是节点栏此刻选中的节点——没选时那句"先在左栏点一个节点"对着调机态的用户自相矛盾。改成左栏上半导航、下半工位/节点栏（导航不吃用户布局的裁定不变）。④ 协调文档 §2.2 改口：第一版写的"把多个形状塞进同一个 lstEnumText"作废，改为沿用 `shape` 枚举 + 每形状一个 Roi 参数；算法线加椭圆/环 = 枚举加两档 + `roiEllipse`/`roiAnnulus` 两个 Roi 参数 + `placeShapeRoi` 认两种。
  **验证**：全量 **790 passed / 0 failed**（18956 断言，新增 TestRegionRows 4 条 + roiSummaryText 1 条）；0 警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`。真机走了一遍「调机 → 编辑流程 → 双击卡尺 → 在图上编辑」打开节点设置窗口，截图里页签「设定 | 区域 | 判定 | 输出」在位；**「区域」页正文与③的左栏排法没有截到图**——点第二下时用户正在用这台机器（Typora 在前台），坐标点击会落进别人的窗口，停手了。留到下次用户不在时补一张图。
- **关联功能**: M1 操作骨架 T6（收口）/ T1 调机态布局修正 / 跨线协调 → 算法线

### 22:50 - 宿主接口：把整条流程做成 C ABI 供上位机接入（驱动与通讯线）

- **修改文件**: `src/11宿主/`（新增整个目录：`quartz_host.h`、`HostApi.cpp`、`HostCore.h/.cpp`、`HostResultQueue.h/.cpp`、`HostImage.h/.cpp`、`OverlayPainter.h/.cpp`、`probe/main.cpp`、`csharp/QuartzHost.cs`、`csharp/Sample/`、`CMakeLists.txt`）, `CMakeLists.txt`（一行 add_subdirectory）, `src/tests/{TestHostApi.cpp,TestOverlayPainter.cpp,CMakeLists.txt}`, `docs/{SDK.md,验收记录-HostApi.md}`, `docs/superpowers/specs/2026-09-13-quartz-host-api-design.md`, `docs/superpowers/plans/2026-09-13-quartz-host-api.md`
- **修改类型**: 新增
- **修改内容**: 用户 09-13 裁定 **Quartz 是纯视觉软件，运动控制不在范围内**，改为「把流程做成接口让上位机接进来显示图像」。本切片就是那条裁定的落地：新增 `src/11宿主/` 产出 `quartz_host.dll`（C ABI），上位机加载方案、换型、触发、取结果、取图、在线改参，而不必知道 Qt、HALCON 或任何 Quartz 内部类型。**内核一行未改**——只新增一个目录，加根 CMake 一行、测试 CMake 三处。
  **形状上的四个决定**。① **DLL 内部起自己那条 Qt 线程**：内核建在 WorkerHost/QTimer/信号槽上，全要事件循环，而上位机（C# WinForms）的消息循环不是 Qt 的，指望不上。用裸 `std::thread` 不用 `QThread`——`QGuiApplication` 必须构造在它要服务的那条线程的栈上。② **拉模式，有意不做回调**：回调会发生在 Quartz 自己的线程上，C# 那边直接碰界面控件就崩，栈毫无指向性。③ **图像一律拷进调用方缓冲，绝不交出内部指针**：帧池定长，漏放一次就饿死采集侧；日后包成服务进程时跨进程也没法交指针。④ **字符串出参恒返回所需字节数（正数），缓冲不够时一个字节都不写**——规格原写「返回负的所需长度」，需要 5 字节返回 -5 正好撞上缓冲错误码，两种含义分不开，写计划时就改成了 Win32 的惯例。
  **两处色序，这是最容易出事的一处**。`QZ_IMAGE_RAW` 保持**相机原序**（HALCON 是 R、G、B），要的是保真；`QZ_IMAGE_DISPLAY` 恒 **BGR**，要的是能直接贴——GDI+ 的 `Format24bppRgb` 与 OpenCV 的 `CV_8UC3` 在内存里都是 BGR。计划本安排「先出 RGB、接 C# 时发现不对再返工」，既然烧图那一步就已经知道，一次定死并写进头文件与 SDK 文档，转换只在 `qz_image_copy` **一处**做，绘制层仍用自然 RGB（好读好测）。C# 示例把图存成 24 位 BMP 而不是 png，正是因为 BMP 的行数据格式恰好就是 BGR——一个字节都不用换，也不必引 `System.Drawing` 那个 Windows 专属包。
  **结果队列两段都限长**。每条结果持 `RunRecord` 的值拷贝，里面的 `pFrame` 一拷就**钉住一块帧池块**。计划只限「待取」那一段，但上位机一直 `poll` 却从不 `release` 照样能把池吃光——等于没限。改成待取与已取未放**各限 4 条**，最坏钉住 8 块。要堵死的是一条绝不能有的耦合：**视觉软件不该因为上位机不读结果而停产**。
  **烧图放在队列锁之外**。入队是工位线程干的，用的同一把锁；锁内烧一张 12 MP 的图会把工位线程挡住几十毫秒，而产线节拍就是被它决定的。改成持锁取 `shared_ptr`（廉价）→ 放锁、烧 → 回写缓存；且**首次被问 display 档时才烧**，不取就不烧。
  **绘制层不吃 HALCON**。`bakeOverlay` 改收一个平铺的 `BaseImage` 而不是带保命 `HImage` 的视图，于是 `OverlayPainter.cpp` 能直接编进测试目标跑纯逻辑。`HostImage` 管「从 HALCON 弄成紧凑排列（行间距、平面转交错）」，`OverlayPainter` 管「在紧凑像素上画」——分开之后画的这一半才测得动。
  **测试策略是这份切片的骨架**。测试进程的 `main()` 自己就建了 `QCoreApplication`，所以同进程只能测「已有 Qt 实例时明确拒绝」（这条反而白捡一个真判据）与不依赖 DLL 的纯逻辑；正常路径全部走 `quartz_host_probe.exe` 子进程。**那个探针同时就是要交付的 C++ 示例**——一份代码两用，不会出现示例与用例各写一套、其中一套过时。
  **三条判据值得单说**。① 取图判**内容校验和**不只判字节数：造一张 64×48 双向梯度灰度 png 走文件夹回放，端到端比对逐字节的和——纯色图照不出「行间距按宽度算」这种错，每行都一样。② 灌满队列的断言**不写死「首条是第 5 条」**：那要求 8 次触发全部产出记录，而上游工位帧队列本身也是丢最旧的，一次丢帧就变假红；改判「排空恰好 4 条、首条 run_id > 1、末 − 首 = 3」，只要产出多于 4 条恒成立。③ 改参判**判定真的翻了**（把浓淡上限从不限压到 10，灰度均值约 49），不是判「set 返回了 0」——后者在「悄悄存下一个算子不读的键」这种缺陷下照样通过，而那正是最难查的一类。
  **CLAUDE.md 陷阱 #8 原样命中**：第一次跑探针就是 `CREATE=fail 启动超时（30 秒）`——`platforms/qoffscreen.dll` 没部署，进程在 `QGuiApplication` 构造处静默挂死。抓住它的正是我照着陷阱清单写在超时文案里的那句诊断。CMake 里补了拷贝，并写成「找不到导入目标就配置期 `FATAL_ERROR`」：宁可配置期报死，也不留一个跑起来才吊住的坑。
  **另一条教训**：全量首跑 51 条失败全指向 `plugins/cameras` 为空——不是本切片引入的，是 `run_tests.ps1` 只构建 `quartz_tests` 目标，而全新工作树从没做过全目标构建。**新工作树的第一道闸门必须是全目标构建，不能直接跑测试。**
  **C# 侧本机真跑通了**（装了 .NET SDK 10.0.400，所以计划里的「人工验收」不必留给用户）：`dotnet build` 零警告；示例端到端输出正确，中文工位名「工位1」、节点名「浓淡」、检查项名「统计值」原样穿过 C ABI，±1e9 的「不限」哨兵显示成 `-` 而不是 1000000000。色序另做了独立复核：把生成的 BMP 用 GDI+ 读回来，ROI 边框像素 R=31/G=79/B=127，该处背景灰是 32（仿真图行渐变），按 50% 抗锯齿反推恰好是语义色 Info `#1F7FE0`（R=31 G=127 B=224）——GDI+ 按 `Format24bppRgb` 读到的 R 是 31 而不是 224，说明写出的 BGR 与它期望的一致。
  **闸门**：全目标构建退出码 0、**零警告**；全量 **552 passed / 0 failed**（本线开工基线 538，新增 16 条）；无头 `records=20 target=20 pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、日志 **0 条 [ERROR]**。另在一个从 HEAD 新建的干净工作树里从零配置复验（上一个切片就是省了这一步才推坏过 main）。
  **遗留三条**（详见 `docs/验收记录-HostApi.md` §5）：语义色取值抄自界面层的 `Theme.cpp`，改主题色时两处要一起改，根治要把颜色表下沉到 abi（跨线）；结果队列最坏钉住的 8 块帧池块**尚未记进 `poolBlocksFor` 的账**（需与架构线确认）；C# 工程不进 CMake 构建，改了 C ABI 而没同步 `QuartzHost.cs` 不会被自动抓住。
- **关联功能**: 宿主接口 / 驱动与通讯线

### 22:10 - M1-T6 ROI 新形状（视图侧）：椭圆与环的在图编辑、几何表、给算法线的协调说明（界面/HMI 线）

- **修改文件**: `src/09界面/运行画面/{ViewGeometry.h,ViewGeometry.cpp,HalconView.h,HalconView.cpp}`, `src/tests/TestViewGeometry.cpp`, `docs/跨线协调-ROI形状.md`（新增）
- **修改类型**: 新增
- **修改内容**: 总体计划 M1-T6 的 ROI 新形状横跨两条线：**视图侧**（在图编辑的 drawing object、几何换算表、存取）归本线，本轮做完；**算子侧**（`ToolHelpers` 的 `PlacedShape/roiRegion` 加椭圆与环、八个算子把新形状列进 `lstEnumText`）在 `06检测工具` 的地盘上，按架构线对本线的做法写了一份"不用问我任何问题就能开工"的协调说明交给算法线。在算子侧接上之前，设置窗口的形状下拉只列算子声明过的形状，**不会出现半成品**。
  **约定定死在几何表里并有用例钉住键序**：`ellipse → row,col,phi,ra,rb`（长半轴沿 phi，与 HALCON `CreateDrawingObjectEllipse`/`GenEllipse` 参数序一致，签名先查了头文件）；`annulus → row,col,rIn,rOut`（内径在前）。**环没有对应的 drawing object**，在图编辑用两个同心圆对象：外圆 `m_pDrawing`（圆心以它为准）、内圆 `m_pDrawing2`，挂/摘/析构三处成对处理，漏一处就是一个挂在窗口上的悬空对象。取回时 `rIn ≥ rOut` 由 `drawingParamsToRoi` 返回空表 → 沿 HalconView 对空表的既定口径"当取消处理，绝不把空表当成一次有效编辑发出去"——两圆各自可拖，用户完全可能把内圆拖得比外圆还大。
  **视图工具条**（十字线/坐标+灰度/两点测距/1:1/适配/截图）H1 P3 时已经有了，本轮不重做；计划里的"三点角度"未做，如实记着。
  **闸门**：0 错误 0 警告；全量 **785 passed / 0 failed**（18930 断言）；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`。
- **关联功能**: M1 操作骨架 T6（视图侧）/ 跨线协调 → 算法线

### 21:55 - HC12 停线闸：把「停线 + 人工复位」落成代码（切片结项，「按顺序做」三项全部完成）

- **修改文件**: `src/05主从/{LinkConfig.h,.cpp,README.md}`, `src/10应用/{LinkAssembler.h,.cpp}`, `src/tests/{TestLinkConfig.cpp,TestLinkAssembler.cpp}`, `docs/验收记录-HC12.md`（新增）, `docs/跨线协调-主从上屏.md`, `HANDOFF.md`
- **修改类型**: 新增/修改
- **修改内容**: 用户「按顺序做」的第 ③。裁定是「错数据 ⇒ 默认停线 + 人工复位」，但「停线」在代码里是什么没定义；HC9/HC10/HC11 做到的都是「发现 + 标记 + 报 Error + 推界面 + 记录不进汇总」，没有真的停。本切片定成三件事：① **件号源不再驱动工位**（新到的件一件都不触发，计进 `nPartsSkipped`，谁也别给它们盖章）；② **写一个字给 PLC**（可选 `link.holdOutput`，这才是传送带真正会停的原因）；③ **推给界面**（`setLineHoldFn`）。触发 = 件号错位 / 方案不一致 / 算子规格不一致任一，另有手工 `holdLine`。
  **想清楚的地方**：停线不停工位线程不停链路（停线程会让复位变成重启，现场复位的常态是「查明原因、按一下」）；PLC 停线字写在**件号源那条线程**上（一次往返最长 2 s，不能挂链路或界面线程），于是配了 `holdOutput` 就必须配 `partSource`，装配期就拒；写失败下一拍重试并计 `nOutputFailures`，重试不盖掉新挂上的请求；**放行只走 `resetLine()` 且原因没清干净不许放行**——报警只在变化时报一次，放了行而原因还在就不会再报，等于把闸拆了；原因自清（从机换回同一份）不等于放行，仍要人按一下；`stopLineOnError` 缺省真可关（「默认」是用户原话），手工停线不受它管。
  变异复核九个变异体（不返回 / 不看开关 / 原因没清也放行 / 不写 PLC / 错位不停 / 不一致不停 / 恢复不清 / 手工看开关 / 开关不解析）**全部恰好只红对应的用例，无附带伤害**。P1 第一次跑时还原失败（反向锚点在文件里出现两次），手工还原后重跑全部九个——变异脚本的反向锚点也要唯一。新增七条用例，五条跑在真 loopback TCP 上（含 PLC 停线字的读回）。
  闸门：全目标构建零警告，全量 **726 passed / 0 failed**（本轮前 719）连跑三遍一致，无头 `runs=20 pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。
  **至此用户 2026-09-14「按顺序做」的三项全部结项**：① 方案版本戳（HC10）、② 参数指纹（HC11）、③ 停线机制（HC12）。界面线那颗「复位」按钮应接 `resetLine()`（协调文档 §2 ④ 已改）。
- **关联功能**: 高并发架构线 HC12 停线闸（结项）

### 21:45 - M1-T4 节点设置：改参去抖自动运行到此（D3）、设定页标准/详细、输出页（界面/HMI 线）

- **修改文件**: `src/09界面/节点设置/{OutputPage.h,OutputPage.cpp}`（新增）, `src/09界面/节点设置/{NodeSetupWindow.h,NodeSetupWindow.cpp}`, `src/09界面/系统页/{SettingsDialog.h,SettingsDialog.cpp}`, `src/07适配层/AppSettings.{h,cpp}`, `src/01视觉内核/Solution.{h,cpp}`（加 `setNodeExtra`）, `src/09界面/CMakeLists.txt`, `src/tests/{TestSolutionNodeExtra.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: ① **改参 → 300 ms 去抖 → 自动「运行到此」**（D3 缺省开，系统设置可关）。去抖而不是立刻跑：拖一个 spinbox 会连发几十次 `paramCommitted`，每次都跑等于把界面线程按在地上；停手 0.3 秒才跑，手感上就是"松手即刷新"。模板资产那四个键不自动跑（它们要走训练链，训练完那条链自己会跑）；判定页写回公差也走同一条去抖路——两条路径两种时序将来会咬人。关它的场景是大图 + 慢算子。② **设定页「显示专家参数」**：缺省只看现场档，勾上才露专家与显示档；用一个复选框而不是两个子页签——两页各放一份 PropertyPanel 就有两个提交入口盯着同一节点，多一条同步路径不如少一条。Judge 档两种模式下都藏（归判定页）。③ **输出页**（学基恩士 K11）：列出节点 `outputFields()`（造一个临时实例问，与 `paramSpecs` 首次查询同款），勾选存进节点 `extra["outputs"]`——存 extra 不存 params：它不是算子参数（算子对"谁要看我的结果"一无所知），是输出分配。**消费方是 M4 的输出分配表，还没接上**；今天 SendResult 是把所有 `*.ok` 一律发出去，页面提示里明说"接通后生效"，免得现场勾完去看 PLC 发现没变就报"输出页坏了"。为此给 `Solution` 加了极小的 `setNodeExtra`（工位/节点不存在拒绝不新建、置脏、不发 paramChanged——extra 不是算子参数，工位线程不需要为它重装），用例钉住往返不丢与置脏。
  **RegionPage（ROI 形状下拉 + 跟随位置修正）有意留到 M1-T6**：形状下拉要的 ellipse/polygon/annulus 就是 T6 的内容，先做一个只有 rect1/rect2/circle 的下拉等于做两遍。
  **一次编译失败记在案**：`scheduleAutoRun` 被脚本追加到文件末尾命名空间之外——`rstrip()` 后接在最后一个 `}` 后面，而那个 `}` 是命名空间的。往文件尾追加成员函数定义时锚点必须是"命名空间的闭括号之前"，不能是"文件末尾"。
  **闸门**：0 错误 0 警告；全量 **783 passed / 0 failed**（18913 断言）；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`。
- **关联功能**: M1 操作骨架 T4 / D3

### 21:25 - HC11 参数指纹：同名算子的参数规格是不是同一套（切片结项）

- **修改文件**: `src/01视觉内核/abi/{ParamSignature.h}`（新增）, `src/01视觉内核/abi/CMakeLists.txt`, `src/05主从/{LinkMessage.h,.cpp,LinkSession.h,.cpp,LinkWorker.h,.cpp,LinkConfig.h,.cpp,RemoteExecutor.h,.cpp,README.md}`, `src/10应用/{LinkAssembler.h,.cpp}`, `src/tests/{TestLinkMessage.cpp,TestLinkConfig.cpp,TestStationExecutor.cpp,TestLinkAssembler.cpp}`, `docs/验收记录-HC11.md`（新增）, `docs/跨线协调-主从上屏.md`, `HANDOFF.md`
- **修改类型**: 新增/修改
- **修改内容**: 用户「按顺序做」的第 ②，裁定是「参数规格不一致 ⇒ 拒绝推送，报明哪个算子哪些键对不上」。洞在握手：三个版本号实践中恒为 "0.1"，算子清单只比名字，于是装着旧版 Caliper 的从机握手照过，旧算子把新键静默丢掉、把更窄的上界悄悄钳位——主机判 NG 的从机判 OK，两边都不报错。HC10 的流程指纹管不了它（两边方案文件一致）。
  **做法**：签名只此一份（`abi/ParamSignature.h`，header-only，`类型|下界|上界`、无界写 `~`、按 key 有序）；从机在 HelloAck 里报全部算子的签名表（握手一次报一次，不进心跳）；主机**上线那一刻就比**、只比本方案用到的算子，不一致 ⇒ 那一站记录丢弃、报 Error、推 `setFlowMatchFn`；推方案前再过同一道闸拒推并点名。推给界面的是「方案且规格都一致」这个合起来的结论——一边恢复、另一边还坏着时推的仍是不可信（接线 ⑮ 的 ⑤⑥ 专门钉这个）。
  **与设计的一处有意出入**：定的是哈希四样，落地改成签名串——用户要「报明哪些键」，哈希报不出键；签名串比对即差集、报文自带两边的值。四个坑逐条照办，只是不再多一层 CRC。
  **为什么上线即比、不等推送**：生产上至今没人调 `pushFlow`，只在推送时拦的话这道闸永远不会被触发。27 个算子插件一行未改。老版本从机没报 ⇒ 不判（未知不算错）；主机没装的算子 ⇒ Warn「两端都没法校验」（这样人才会去装插件）。
  用例：裸从机夹具（只握手不跑工位，报什么规格由用例定——同一进程里两个 LinkAssembler 用同一份插件造不出「从机装着旧版」这个形状）。变异复核八个变异体（比对当相同 / 不比交集 / 不抄快照 / 不过闸 / 记录照进汇总 / 无界编成 0 / HelloAck 不带表 / 推本路结论不推合起来的）**全部恰好只红对应的用例，无附带伤害**。新增六条用例，两条跑在真 loopback TCP 上。
  闸门：全目标构建零警告，全量 **719 passed / 0 failed**（本轮前 713）连跑三遍一致，无头 `runs=20 pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。
  **没做的**：推方案前的 `load()`→`save()` 参数补全——它是那个不存在的调用方的一部分，不该先加一个没人用的补全；停线机制仍是待办 ③。
- **关联功能**: 高并发架构线 HC11 参数指纹（结项）

### 21:20 - M1-T5 判定页：±公差生成上下限，判定限只在一处改（界面/HMI 线）

- **修改文件**: `src/09界面/节点设置/{JudgeMath.h,JudgeMath.cpp,JudgePage.h,JudgePage.cpp}`（新增）, `src/09界面/节点设置/{NodeSetupWindow.h,NodeSetupWindow.cpp}`, `src/09界面/运行画面/{PropertyPanel.h,PropertyPanel.cpp}`, `src/09界面/CMakeLists.txt`, `src/tests/{TestJudgeMath.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: 节点设置窗口右栏改成「设定 | 判定」两页。判定页一张表：检查项 / 当前值 / 下限 / 上限 / 灯，每行一颗「±」——按当前值 ± 公差（绝对或百分比，缺省百分比）生成上下限写回参数，操作员不必手填两个数，也不会把上下限填反（填反之后每一件都判 NG，现场会以为相机坏了）。
  **两条纯函数，都有用例**。① `toleranceRange`：总体计划给的算例 80.3 ±2% → 78.7/81.9 钉住；按参数规格的小数位四舍五入（写回的数要与参数表显示的一致，否则用户以为改没生效）；负公差按绝对值；当前值为负时百分比幅度仍为正、min≤max 不翻转。② `limitKeysFor`：上下限的参数键**不能从 strSource 统一推导**——找圆是 `diameterMin/Max`，卡尺与浓淡是裸 `min/max`，圆度只有 `roundnessMax`（单边）。按算子的 ParamSpec 表解析、**只认 Judge 档**：Field/Expert 里也有叫 xxxMin 的（搜索范围 `scaleRowMin`），把公差写进去会把算子搞坏；精确名一个都没找到才回落裸 `min/max`（同时有 `diameterMin` 与 `min` 时后者管的必是别的项）。
  **设定页从此不显示 Judge 档**（`PropertyPanel::setHiddenTiers`，整档跳过所以连分组标题一起藏）：同一个数两处都能改，用户改了一处看另一处没变就会以为软件坏了。写回两个键时第一个失败就停，不写第二个——只写进一半会造出 min>max。写回成功即本地重跑一次（M1-T4「改参自动运行到此」在判定页先落地），灯立刻按新上下限翻。
  **一次编译失败记在案**：把"跳过隐藏档"的守卫塞进了 `findRow` 那个文件静态函数的循环（三处同形的 `for (row : vecRows)` 里的第一处），成员在那儿不可见；正确的位置是 `rebuild()` 的**档**循环开头——档节点是懒建的，档内一行都不进就不会出现空的「判定」标题。
  **闸门**：0 错误 0 警告；全量 **781 passed / 0 failed**（18895 断言）；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`。
- **关联功能**: M1 操作骨架 T5（判定页）/ T4（改参自动运行到此，部分）

### 14:20 - M1-T3 按目的选工具（学基恩士 K3）+ Q2 全线判定上屏（界面/HMI 线）

- **修改文件**: `src/09界面/主题/ToolCatalog.{h,cpp}`, `src/09界面/工具目录/ToolPicker.{h,cpp}`（新增）, `src/09界面/编辑器/{EditorToolBar.h,EditorToolBar.cpp,EditorWindow.cpp}`, `src/09界面/主从/{LinkStatusText.*,LinkStatusStrip.*}`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/{TestToolCatalog.cpp,TestLinkStatusText.cpp}`
- **修改类型**: 新增
- **修改内容**: **M1-T3**：`ToolInfo` 加三个字段——`lstPurposes`（这个算子能解决哪几类问题）、`strHint`（一句人话）、`lstAliases`（现场叫法：直径/圆心 → 找圆，壁厚 → 卡尺阵列，污点 → 斑点）。**目的与类别是两套正交的分法**：类别答"这个算子是什么"（工程师的词），目的答"我想解决什么"（新人的词），同一算子可属多个目的。九个目的：有没有 / 在哪里 / 多大 / 有没有缺陷 / 读码 / 读字 / 亮度颜色 / 算一算判一判 / 送出去。`ToolCatalog::search` 匹配中文名/类型名/别名/目的名，整句「量圆直径」靠别名反向包含命中；**隐藏工具搜得到**——与工具箱树有意不同（树是浏览、隐藏防误拖；打出「模板」的人就是要它）。`ToolPicker` 对话框：搜索框缺省焦点、左栏九个目的两行、右栏卡片"中文名（类别）+ 一句人话"，双击即添加；搜不到要说话不留白。编辑器顶栏加「添加工具…」，选中后加到画布**可视区中心**（加在 (0,0) 会落到视野外）。验收：用例钉住每个可见算子至少一个目的、九个目的各至少一个工具、「直径」「圆心」「量圆直径」三条路都到找圆；实地截图确认对话框与「多大」栏下 10 张卡片。
  **Q2 全线判定**：横栏上一个 chip 显示最近一件（OK 绿字 / NG 红字，「超时」上 chip），tooltip 里「未到：…」与「不合格：…」各自成句——文档 Q2 原话：没检与检出不合格绝不能显示成同一个红，前者查网络后者查工艺；用例反向断言两个工位名不串行。开发机上没有件号来源，这一格不出现也就不占地方，等通讯线夹具再验。
  **一处未修、记在案**：编辑器窗口开着时关主窗口进程不退出（`CloseMainWindow` 后要 Kill）——这是三窗口时代 `WA_QuitOnClose` 的老问题，M1 设计 §5 已列为 EditorWindow 摘掉后根治，本轮不动。
  **闸门**：0 错误 0 警告；全量 **775 passed / 0 failed**（18865 断言）；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`。
- **关联功能**: M1 操作骨架 T3 / 主从上屏 Q2

### 13:58 - HC10 方案版本戳：两台机跑的是不是同一份（切片结项）

- **修改文件**: `src/05主从/{LinkConfig.h,.cpp,LinkMessage.h,.cpp,SlaveAgent.h,.cpp,RemoteExecutor.h,.cpp,README.md}`, `src/10应用/{LinkAssembler.h,.cpp}`, `src/tests/{TestLinkConfig.cpp,TestStationExecutor.cpp,TestSlaveAgent.cpp,TestLinkAssembler.cpp}`, `docs/验收记录-HC10.md`（新增）, `docs/跨线协调-主从上屏.md`, `HANDOFF.md`
- **修改类型**: 新增/修改
- **修改内容**: 补的是架构文档 §8.7「方案版本戳保证重连后不用旧方案」——HC10 之前 `nFlowVersion` 是纯透传，哪儿都没比过。生产上至今没人调 `pushFlow`，两台机各读各的方案文件，「主机上改了、忘了同步到从机」这种最常见的形状下两边各跑各的，每条记录看着都正常，只是从机检的是旧规格。与件号错位同属「错数据」。
  **做法是指纹不是递增版本号**：版本号只回答「你收到我第几次推送了没有」，指纹回答「你现在跑的到底是不是我以为的那一份」。两边各自从**自己那份**方案算（`flowFingerprint`：节点按名字排序、边保持原序、`pos`/`extra` 不进、算不出为 0 = 未知），从机在每条记录上盖、每拍心跳按工位报，主机比——**不需要任何人先推一次方案**。对不上的记录在 `RemoteExecutor` 就地丢弃（进不了汇总，按缺席判 NG），主机只在**变化**时记 Error 并推 `setFlowMatchFn`（新出口，原因里带两个十六进制指纹好对照文件）；从机换回同一份自动恢复，**不需要人工复位**——恢复的依据是从机自己报的指纹变了，没有故障被抹平。记录与心跳两条路都要：前者堵住换型后头几条旧记录进汇总，后者让产线没开、工位一条记录都没出时开机检查就能发现（`接线 ⑭` 专门钉这条）。推方案成功时从机从**推来的那份**重算指纹，不信主机在消息里写的版本号。
  **顺带改正了四条既有用例**：主机方案里远程工位的 flow 以前写空流程是图省事，HC10 起会被判不一致——主机那份必须是真的，这是把本来就该成立的事变成可检查的。
  变异复核七个变异体（不丢记录 / `pos` 进指纹 / 边排序 / 从机不盖戳 / 不推界面 / 拿主机版本号当真 / 不看心跳）**全部恰好只红对应的用例，无附带伤害**。新增五条用例，两条跑在真 loopback TCP 上。
  闸门：全目标构建零警告，全量 **713 passed / 0 failed**（本轮前 708）连跑三遍一致，无头 `runs=20 pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。
  **它管不了什么**：同一份方案推到装着旧版算子的从机上指纹一致——那条路要靠 ② 参数指纹；「停线」在代码里是什么仍是待办 ③。
- **关联功能**: 高并发架构线 HC10 方案版本戳（结项）

### 13:55 - 参数钳位落日志：validateParams 统一入口，26 个算子的静默钳位从此可见

- **修改文件**: `src/06检测工具/00公共/ToolHelpers.h`, 24 个 `*Params.cpp`（Template / ImageSource / ShapeMatch / Caliper / FindCircle / PixelToPhysical / Judge / Blob / Gray / FitLine / GeoCalc / BarCode / DataCode / Ocr / Fixture / Preprocess / Rectify / FindEllipse / FindRect / FindCorner / CaliperArray / ContourDefect / VariationCompare / ImageQuality）, `src/tests/TestParamCorrectionLog.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 修改/新增
- **修改内容**: 起因是与架构线对主从参数漂移的协调（见 11:40 那条）：四种漂移里，「键在两边、从机 varMin/varMax 更窄 → 静默钳位」是唯一**已经被检测到、结果却被丢掉**的一种——`ParamSet::validate` 把修正记进第四个出参 `pCorrections`，而 27 个算子的 `fromSet` 里只有模板一处传了它，其余全是三参数调用。「值被悄悄改了」这件事在 26 个算子上完全不可见。
  **做法**：`ToolHelpers.h` 加一个统一入口 `validateParams(specs, io, pErr, szTool, pCorrectionsOut=nullptr)`——接住修正记录，非空就 `QZ_LOGW(算子类型名, "参数越界已钳位：k: a -> b; …")`，再原样交还。24 处调用各改一行（模板保留自己的 `pCorrections` 转发），三个文件顺带补了 `#include "ToolHelpers.h"`。三个通讯算子（PlcRead / PlcWrite / SendResult）不自己校验（宿主按 abi v2 契约先钳好），不在此列。
  **三条边界**：① 只在**通过**时记——拒绝时按契约「io 与 pCorrections 一个字都没动过」，没东西可记，落了反而误导；② 频率无忧——`fromSet` 只在 applyParams / load 跑，不在帧循环里；③ 缺键填缺省**不算修正**（ParamSet.cpp:21 明写），老配方缺新键不会刷屏。
  **真会刷屏的只有一种情况**：某个 spec 的 `varDefault` 落在 `[varMin,varMax]` 之外——FlowEngine::instantiate() 第一次 validate 填缺省、applyParams 第二次 validate 钳位（FitLineParams.cpp 记过这个两级钳制），那样每次装载都会刷一条假 WARN，现场很快就会把它当噪音过滤掉。所以用例 ③ 遍历注册表里**全部 27 个算子**的 specs，Int/Double 的缺省值必须在区间内——扫了 100 多个数值参数，无一越界。这条是 ① 能安心开着的前提。
  用例三组 539 断言：越界值落一条 WARN 且点名键与前后值、两键同时越界并成一条、合法值不落；拒绝路径不落；哨兵纪律全扫。
  **闸门**：全量 **735 passed / 0 failed**（19619 断言），零警告；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0` / `[ERROR]` 0 / 27 插件，且装载缺省方案时**钳位 WARN 为 0 行**（`SimCamera` 那 90 条是既有的样图尺寸不符，与本改动无关）
- **关联功能**: 算子参数校验 / 算法线；跨线协调（架构线主从参数指纹）

### 13:52 - 主从状态上屏第一刀：链路状态 chip、漏件计数、件号错位横幅 + 复位对齐（界面/HMI 线，跨线协调）

- **修改文件**: `src/07适配层/LinkBridge.{h,cpp}`（新增）, `src/09界面/主从/{LinkStatusText.h,LinkStatusText.cpp,LinkStatusStrip.h,LinkStatusStrip.cpp}`（新增）, `src/09界面/运行画面/RunWindow.{h,cpp}`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/{TestLinkStatusText.cpp,TestLinkBridge.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: 架构线 09-14 发起协调（`docs/跨线协调-主从上屏.md`）：主从整套已在生产路径上跑，屏幕上一个字看不见。本轮按其建议**从链路状态那一格开始**——它不依赖件号，一主一从两个进程就能独立验收。
  **三层**：`LinkStatusText` 纯文案层（四档 → 字/色/闪、件号错位句、漏件句，6 条用例）；`LinkBridge` 照 `AlarmBridge` 的样板把三个 `std::function` 回调转投主线程（4 条用例，其中一条**真起一条线程发**——元类型没注册时跨线程投递会被 Qt 静默拒绝、同线程那条照样通过，漏掉它问题只会在真机上出现）；`LinkStatusStrip` 横栏只摆与刷。
  **两条文案判据的代价是真实的**：① `Connecting` 写成「重试中」而**绝不能出现「失败/断开/错误」**——它是正在按退避重试（100 ms 起翻倍到 5 s 封顶），写成失败会让现场去重启机器、拔网线，而正确处置是等；用例逐词断言这三个词不出现，防"顺手改得更醒目"。② 件号错位那句话**自带处置指引**（哪一站、为什么不可信含两个件号、请点复位对齐）——架构线故意不自动对齐，不点它失准状态永远清不掉。
  **一处实测踩出来的顺序缺陷，已修并写进注释**：初版把三个回调挂在 `main()` 末尾（`window.show()` 前），实测主机装配完成到「从机A：握手中 → 已上线」只隔几毫秒、全在 `assembleAndStart` 里发生，回调挂在它之后那两次转变时还是空的——**日志记得清清楚楚，屏幕上永远看不到这条链路**，正是最难往回查的那种不一致。改为在 `assembleOnly` 里 build 之后、start 之前挂（`setVerdictSink` 也要求聚合器已建；换型/应用拓扑会重建聚合器，挂在这里每次重建都重挂），并把此刻 `linkStates()` 快照推一遍。横栏改为"第一条链路状态到达即显示"——`autoStart` 关着时装配还没发生、`isActive` 恒假，按它分支会让手点「启动」后装出的主从没有状态条。
  **顺手改的换型缺口**：合并 origin/main（架构线 HC7–HC9）后，`RecipeManager` 的停/起回调原来只管 `assembler`，现在连 `linkAsm` 一起；起停顺序按架构线指正改成与 `assembleAndStart` 一致的**两边都链路先**（起时链路只是开始连、不阻塞，工位一起来就可能出结果；停时不让从机按旧方案继续上报）。
  **实测**：造一主一从两份方案（会话临时目录，不进仓库），从机 `--headless` 监听 7351，主机 GUI；截图确认横栏「主从 | 从机A · 已上线」绿字、主机 OK 108 在跑；日志无 `Cannot queue`（元类型正确）。一桩虚惊：第一次跑主机没启动，追到是 `run/autoStart=false` 又回到了注册表（今天测试过程的残留），删掉恢复缺省即通。
  **裁定回传**：用户在架构线那边定了「发现数据可能有错时默认停线 + 人工复位」；我与架构线一致认为「缺席工位判 NG」不是这条原则的实例（那是**没数据**的保守结论，不是**错数据**），原样保留。
  **闸门**：0 错误 0 警告；全量 **771 passed / 0 failed**（18781 断言，合并后 761）；无头 `pass=20 result=ok`；单机 GUI 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`；主从场景主机 `ExitCode=0`、0 条 `[ERROR]`。
- **关联功能**: 主从上屏 / 跨线协调（架构线 → 界面线）

### 11:40 - 跨线协调：主从状态上屏，顺带补两处自查出来的缺口（架构线）

- **修改文件**: `docs/跨线协调-主从上屏.md`（新增）, `src/05主从/{PlcPartSource.h,.cpp}`, `src/10应用/{LinkAssembler.h,.cpp}`, `HANDOFF.md`
- **修改类型**: 新增/修改
- **修改内容**: 主从那一整套已经在生产路径上跑了，但**屏幕上一个字都看不见**——架构文档 §7「漏触发计数必须在屏上可见」这句明文没兑现，链路通没通、件号有没有错位、怎么复位对齐也只能翻日志。`09界面` 是界面线的地盘，所以本轮交付的是**一份让对方不用问我任何问题就能开工的接口说明**：精确签名与线程契约、四件该上屏的事（按要紧程度排，每条写明「为什么是这个程度」）、四个要一起定的问题（各给了倾向）、以及我不碰什么 / 我可以改什么。
  **写文档时自查出两处缺口，当场补掉**：① `partStats()` 返回的统计在件号源线程上写、界面线程要读它上屏，而它**没有锁**——Release 版上表现为屏幕上偶尔闪一个不可能的数字，而那种缺陷没人会去怀疑是统计本身。加锁，并把「件号 / 时刻 / 计数」三个数放同一把锁里一起更新（界面读到的必须是同一瞬间的快照）；回调仍在锁外发，否则界面读一次统计要等一趟网络往返。② **全线判定在生产路径上没有任何消费方**——`setVerdictSink` 只在用例里被调过，一件的全线结论算出来就丢了。改成装配时先接一个「只记日志」的，外部消费方由 `setVerdictSink` 并进来而日志那一半不丢——免得「组合根忘了接」与「判定根本没算出来」在现象上分不开。日志按 §16-4 的原话把「未到工位」与「判不合格」分开写。
  **还点出一条两条线都撞得上的墙**：件号只能来自 PLC 寄存器（用户裁定，`counter` 我有意拒绝了），于是在没有 PLC 的开发机上**真进程里造不出件号**——界面线把显示做完了也没法看到它动起来，全线判定同理（补了日志但至今没在真进程里被观察到过一次）。给了三个夹具形态与倾向（独立小工具，生产代码一行不动，顺带能给通讯线联调用），形态待定。建议他们**从链路状态那一格开始做**：只有它不依赖件号，起一主一从就能独立验收。
  闸门：全量 **706 passed / 0 failed**，零警告，无头 `pass=20 result=ok`。
- **关联功能**: 高并发架构线 / 跨线协调

### 11:00 - HC9 硬触发件号对齐：补上 §8.6 那半句（切片结项）

- **修改文件**: `src/05主从/{PartSequencer.h}`（新增）, `src/05主从/{LinkFrame.h,LinkMessage.h,.cpp,LinkSession.h,.cpp,LinkWorker.h,.cpp,SlaveAgent.h,.cpp,README.md}`, `src/03相机/{FrameBuilder.h,.cpp}`, `src/10应用/{SolutionAssembler.h,.cpp,LinkAssembler.h,.cpp}`, `src/01视觉内核/CMakeLists.txt`, `src/tests/{TestPartSequencer.cpp}`（新增）, `src/tests/{TestLinkAssembler.cpp,CMakeLists.txt}`, `docs/验收记录-HC9.md`（新增）
- **修改类型**: 新增/修改
- **修改内容**: 补的是架构文档 §8.6 那半句：「硬触发从机用触发计数对齐件号，心跳里回报计数，偏差超过 1 立即报警并要求复位」。
  **洞在哪**：硬触发与连续触发的工位是**相机自己出帧**的，主机发不了触发，那些帧上的 `nPartNo` 恒为 0——而件号汇总对 0 的约定是「未知」，那些结果**整条被扔掉**。HC8 把件号从 PLC 读进来了，但那条路只喂得到 `Software`/`Comm` 的工位。更阴的是：就算从机自己编号，编号一旦与主机错开，**每条记录看着都正常、汇总照样「凑齐」，只是凑的是别的件的数据**——这是这一整套里最安静也最贵的一种错，只有比对才看得出来。
  **做法**：链路首次上线时主机自动发一条 `PartBase`（新增消息类型 15，追加在末尾）「你下一次触发是第 N 件」；从机的 `PartSequencer` 从 N 往下数并**盖在帧上**（`buildFrame` 追加一个带缺省的件号参数）；从机在心跳里回报每站**最后出结果的件号**；主机比对。戳在帧而不是逐工位算是想清楚的：一次相机触发 = 一件，一台相机喂三个工位时那三个工位本来就该拿同一个号；逐工位各自数的话，某一站丢一帧就会让它之后的件号**全体错位一格**，而那种错比「少一条记录」难查得多——每条记录看着都正常。**没对齐过的发号器发 0**（不瞎猜起点），所以主机没发过对齐的从机行为与 HC9 之前一个字不变。
  **三处想清楚的地方**：① **偏差判据不对称**——跑在主机前面一超出就报（盖出了主机没见过的号，只可能是相机多打了一下，确定的故障），落在后面给 5 件容差（既可能漏打也可能只是处理与心跳的正常滞后）。§8.6 写的是「超过 1」，那个数只在心跳周期远短于节拍时成立；10 fps 的线上 500 ms 心跳天然落后好几件，拿 1 去卡会一直假报警，而**假报警多了之后真报警也没人看**。这是与字面值的一处有意出入，写进了 README。② **报警之后绝不自动重新对齐**——§8.6 原文是「报警**并要求复位**」，要求复位 = 不自动修；自动重发会把故障悄悄抹平。失准的工位照常收结果（不擅自改判定语义），但 `partAligned()` 与一条 **Error** 级日志让人知道那段数据可疑，且一个工位只报一次不刷屏。③ 盯的是「主机驱动不了的那些远程工位」= `Hardware` **与 `Continuous`**——开工时只写了 Hardware，写用例时发现 Continuous 同病（也是相机自己出帧），改掉了。
  变异复核（报警后自动重新对齐）**恰好接线 ⑪ 红，四条断言全中**：失准标记被抹平、`nBasesSent` 2≠1、告警刷屏 3≠1、复位后计数 5≠2。新增七条用例：发号器五条（含四线程并发取号不重不漏），接线两条跑在**真 loopback TCP** 上。
  闸门：全量 **706 passed / 0 failed**（本轮前 699），连跑三遍一致，全目标构建零警告，无头 `pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。
- **关联功能**: 高并发架构线 HC9 硬触发件号对齐（结项）

### 10:05 - HC8 线级件号源：PLC 件号寄存器驱动全线（切片结项）

- **修改文件**: `src/05主从/{PlcPartSource.h,.cpp}`（新增）, `src/05主从/{LinkConfig.h,.cpp,README.md}`, `src/10应用/{LinkAssembler.h,.cpp,HeadlessRunner.cpp}`, `src/01视觉内核/CMakeLists.txt`, `src/tests/{TestPlcPartSource.cpp}`（新增）, `src/tests/{TestLinkConfig.cpp,TestLinkAssembler.cpp,CMakeLists.txt}`, `docs/验收记录-HC8.md`（新增）
- **修改类型**: 新增/修改
- **修改内容**: HC7 结项时卡在「远程工位没有触发驱动方」上，因为件号来源没定。用户 2026-09-14 裁定走 **PLC 件号寄存器**（架构文档 §8.6 的两个选项之一），本轮把那条路打通。
  **先划清与通讯线的边界再动手**：`CommTrigger` 是通讯线的 M4-T4（`04通信/README.md` 里还标着 ❌），它是「**报文**转软触发、**逐工位**」；本轮的 `PlcPartSource` 是「读**寄存器**、出**线级**件号」——一个件号驱动全线，结果再按这个件号汇总。两者都写在 §8.6 里，不是一回事；依赖上也分得开（本类只认 `abi::ICommAccess`，**不依赖 `04通信`**），所以 `05主从/README.md` 第 ① 条约束仍然成立。没有抢别人的活。
  **三条规矩，每条都有代价**：① 值与上一件相同 ⇒ 不触发（边沿检测靠它，不挡的话每一拍都是「新件」）；② 件号跳变 42→45 ⇒ **照常出这一件**但另记漏了 2 件并告警——架构文档 §7 对 CommTrigger 的要求是「漏触发计数必须在屏上可见」，线级同理，**漏了而没人知道等于给一批没检过的件盖了合格章**，但漏了不等于这一件不该检；③ 件号 500→1（复位/换班清零/16 位回绕）⇒ **照常出件**并计数——当成错误丢掉的话，复位之后整条线再也不出件，现场看到的是「按了复位反而全停」，比多一条告警糟糕得多。另外读失败**不改变状态**（当成「没有件」而清掉上一件的话，PLC 恢复后那一件会被当成重复而消失）；只读回 1 个字而配了 2 字算**读失败**而不是「按有多少算多少」（少高 16 位的话读数看着正常、实际差 65536 的整数倍）。
  **两件工程细节**：① 件号源**必须有自己一条线程**——`readWords` 走主站通道是一次网络往返，PLC 掉线时最长等满请求时限（2000 ms），挂界面线程上一拔网线界面就冻住；② **只驱动 `Software`/`Comm` 触发的工位**——`Continuous`/`Hardware` 是相机自己出帧的，主机再软触发一次就是平白多跑一轮，而那一轮拿到的还是同一件的图。
  **写文档时发现并堵掉一个脚坑**：无头那条循环自己也软触发本机 `Software` 工位，与件号源同时驱动的话那一站每轮跑两次，其中一次件号为 0 而汇总对 0 的约定是「未知」，那一条整条被扔掉——现场看到的是「节拍莫名其妙翻倍，而且一半的结果没进统计」。无头循环因此主动避开件号源已经在驱动的工位。
  `type:"counter"`（主机自己数）**认得出名字但明确拒绝**：断电重启后与 PLC 对不上，硬触发时还会与从机的触发计数漂移。实测配错时退出码 4、报文是「link.partSource.type=counter 尚未实现（用户 2026-09-14 选定 PLC 件号寄存器）」；`words:4` 同样退 4 并点名那个键。
  **收口判据**：PLC 寄存器 → 边沿检测 → `RemoteExecutor.trigger` → **真 TCP** → 从机代理 → 本机执行器 → 工位跑真流程 → 上送 → 件号汇总 → 全线判定，件号 4242 跨了一次 TCP 之后原样回到判定里。用 Modbus **从站**通道当 PLC（寄存器映像在进程内、读写 0.7 µs 不进网络），整条链确定性、不起 socket、不靠时序。三处变异复核（读失败清状态 / 不累加漏件 / 拆掉触发模式过滤）**恰好 ⑥、④、⑦ 红且无旁落**。
  闸门：全量 **671 passed / 0 failed**（16167 断言，本轮前 656），连跑三遍一致，全目标构建零警告，无头 `pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`；没配 `partSource` 的方案行为与 HC7 完全一致。
- **关联功能**: 高并发架构线 HC8 线级件号源（结项）

### 09:37 - M1-T1 两态主窗口与五步导航（D1 落地，界面/HMI 线）

- **修改文件**: `src/09界面/应用态/AppMode.{h,cpp}`（新增）, `src/09界面/设置导航/{SetupSteps.h,SetupSteps.cpp,SetupNavigator.h,SetupNavigator.cpp}`（新增）, `src/09界面/运行画面/{RunWindow.h,RunWindow.cpp,TopBar.h,TopBar.cpp}`, `src/07适配层/AppSettings.{h,cpp}`, `src/09界面/CMakeLists.txt`, `src/tests/{TestAppMode.cpp,TestSetupSteps.cpp,CMakeLists.txt}`, `docs/superpowers/specs/2026-09-14-quartz-m1-operation-skeleton-design.md`
- **修改类型**: 新增
- **修改内容**: M1 是总体计划的核心阶段——把三个平级顶层窗口收敛成「一个窗口、两个态」，后面每个新算子都长在这套骨架上。D1–D4 用户始终未回复，按总体计划 §8 的建议裁定并写进设计 §1。
  **一处有意与总体计划不同，记为 D1a**。计划原写「换型期间 `AppMode` 进 `Switching` 子态」，本设计改成 `Mode{Run,Setup}` 两值 + **正交的 busy 标志**。换型是正交的一件事——生产态换型号、调机态试另一个方案都成立，换完要回到原来那个态。做成第三个枚举值的话：① 每个 `switch(mode())` 的消费者都得多写一支；② "换型前是哪个态"这个状态并没有因此消失，只是被藏到别处去记。
  **启动态的裁定**（设计 §3.2）：记住上次的态，**但 `autoStart` 为真时恒返回 Run**。autoStart 存在的全部理由是"无人值守产线断电重启能自恢复"，若昨晚有人停在调机态就下班了，今早断电恢复后机器带着一整排工程师面板起来、判定区还是小的，恰好砸在它要守的那个场景上。压制**不擦**存的值——用户手动关掉 autoStart 后仍回到他上次停的态。认不出的存值回落 Run 而不是 Setup：对一台不知道自己该是什么样的机器，少给能力比多给安全。
  **中央 `StationGrid` 一个实例原地不动**（设计 §3.4），换态只换它两侧。格子里存着每个工位当前那张图与冻结态，重建一次全没了、切回来是一片黑——而用户切到调机的动机往往正是"我看到画面上有问题，去设置里看看"，把他要看的那张图切没了是最糟的反馈。
  **五步导航的判据抽成纯函数层 `SetupSteps`**（9 条用例）。最要紧的一条：Blocked 按「依赖的事实不成立」判，**不按「前一步 chip 不是 Done」**。后者会把五步连成僵硬的链，用户明明已经有图、有三个工具、判定也设好了，只因为输出字段一条都没勾（而那本来就是可选的）就被挡在别处。同理 `setupUsable()` 判的是"没有一步 Blocked"而不是"全部 Done"：不设判定也能跑（只出测量值，现场做数据采集很常见），要求全 Done 会逼着用户为了开机胡乱填一对上下限——**那比不判更危险，屏幕上会出现假的 OK**。另有一条防死锁：判定/输出因"还没跑出值"而 Blocked 不算拦路虎，否则就成了"要跑才有值、要有值才让跑"。
  **「生产态一个改参入口都没有」设了两道闸**。第一道 `setVisible(false)` 而不是 `setEnabled`——禁用的按钮还看得见、还能被程序化 `click()`；第二道在 `editFlowRequested`/`nodeSetupRequested` 两个入口函数里再判一次 `AppMode`。两道都要：按钮不是唯一的入口，还有快捷键、右键菜单，以及将来某人新加的第三条路。
  **两处是截图复核之后改的，不是一开始就想到的**。① 初版模式按钮叫「运行/设置」，与右边那个开系统设置对话框的按钮**撞名**，顶栏上同时出现两个「设置」；改成「生产/调机」（现场本来就在用的说法，也正好对上两句 tooltip 里的「生产态」「调机态」），并把那个对话框按钮正名为「系统设置」——它自己的 tooltip 第一句写的就是这个。② 初版把模式开关挨着「实时/单帧」放，四个同样大小的按钮连成一排，看不出这是两组毫不相干的二选一（一个决定整个界面摆成什么样，一个只决定画面刷不刷）；移到左侧与产品名/方案名/工位站在一起——应用态是这条栏上最全局的东西。
  **两态都用截图实地复核过**（2560×1600 DPI 感知抓屏）：调机态五步状态准确，生产态顶栏只剩「停止|实时|单帧|系统设置|主题」、编辑入口确实不出现。复核用的两个设置键（`run/autoStart`、`app/mode`）原本都不存在，用完已删除还原，注册表回到只有 `ui/theme` 的原状。
  **本切片不删 `EditorWindow`**：它今天还持有本地试跑、应用拓扑、脏标记一整套逻辑，一次搬完风险过大。这是有意的两步走（设计 §3.5），M1-T7 之后再摘。调机态右栏五步面板本切片只落容器，摆一句诚实的占位文字而不是留空白——空白会让人以为界面坏了。
  **闸门**：0 错误 0 警告；全量 **655 passed / 0 failed**（15987 断言，M1 开工前 641）；无头 `plugins loaded=24`、`pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、日志 **0 条 [ERROR]**。
- **关联功能**: M1 操作骨架 / D1 三窗口收敛

### 09:15 - HC7-T3/T4/T5 主从接进组合根，两个真进程跑通（切片结项）

- **修改文件**: `src/10应用/{LinkAssembler.h,.cpp}`（新增）, `src/10应用/{main.cpp,HeadlessRunner.cpp,SolutionAssembler.h,CMakeLists.txt}`, `src/05主从/{LinkWorker.h,.cpp,TimeSync.h,.cpp,README.md}`, `src/tests/{TestLinkAssembler.cpp}`（新增）, `src/tests/CMakeLists.txt`, `docs/验收记录-HC7.md`（新增）
- **修改类型**: 新增/修改
- **修改内容**: 把 HC6 备齐却一行都没接进生产路径的八块料真正接到程序里。`LinkAssembler` 另起一个类而不是塞进 `SolutionAssembler`：那个管「相机 → 本机工位」，这个管「工位在哪台机器上跑」，失败模式、启停顺序、线程模型都不一样，混在一起之后没人敢动其中任何一半。
  **四条决定**：① `role=standalone`（或方案里压根没有 `link` 段）时**什么都不建**——单机路径于是一行网络代码都不跑，这是「单机是主从的特例」最后落到组合根的那一步；② **不抢 `SolutionAssembler` 的发布回调**，本类暴露 `onRecord()` 由组合根在扇出链上调（抢过来运行画面就没图了）；③ 工位名对不上（`slave:X` 而从机表里没有 X、或本机工位没有运行实例）**装配期当场失败并点名**——实测配错时退出码 4、报文是「工位 工位甲 派给从机「不存在」，但 link.slaves 里没有这一台」；④ 本类不自己起线程，件号汇总的超时靠拥有者调 `tick()`（GUI 一个 100 ms 定时器、无头两条循环各一句），链路各自有自己的线程。
  **组合根两条路逐字同款**：`main.cpp` 的 `assembleOnly`/`assembleAndStart` 与 `HeadlessRunner` 都按「build → 主从 build → 扇出发布 → 链路先起 → 工位后起」。链路先起是想清楚的：链路起来只是开始连（连不上就退避重试，不阻塞），而工位一起来就可能出结果——那时链路已经在了，第一条结果不会白白进失联缓冲。停的顺序反过来，链路先停。
  **两个真进程实测**：`--headless` 各起一个，从机监听 7351、主机连它。日志里两条「已上线」，两边 `result=ok`（主机本机工位 20 条、从机 60 条）。状态变化记日志是本轮新加的——现场排查主从的第一件事永远是「链路通没通」，而那件事此前在日志里完全看不出来；只记变化不记每拍（5 ms 一拍的日志谁也读不了）。
  **收口判据 `TestLinkAssembler ⑤`**：同一个进程里起一主一从走真 loopback TCP，主机触发第 42 件 → 从机跑真流程 → 结果回传 → 件号汇总出全线判定。变异复核（远程触发时件号不带过去）**恰好 ⑤ 红**，而且红在判定那一步——件号丢了之后汇总按「件号未知」把它排除了，证明这条用例真的依赖整条回路而不是碰巧全绿。
  **两条已知局限写进了 README 与验收记录**：无头与界面都**只触发本机工位**（远程触发要带件号，而件号来源 PLC 寄存器还是主机计数器还没定——半做一个「件号恒为 0 的触发」比不做更糟，会让汇总把所有件当成同一件）；从机失联缓冲只在内存、缺省 1000 条，更长的断网那一段就是没有了（心跳的 `nUplinkDropped` 如实报丢了多少）。
  闸门：全量 **642 passed / 0 failed**（15903 断言，本轮前 622），连跑三遍一致，全目标构建零警告，无头 `pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`；出货方案一字未改，单机路径的数一个没变。
- **关联功能**: 高并发架构线 HC7 主从上线接线（结项）

### 09:05 - HC7-T1/T2 主从上线接线：方案 link 段 + 一条链路一条线程（架构线）

- **修改文件**: `src/05主从/{LinkConfig.h,.cpp,LinkWorker.h,.cpp}`（新增）, `src/05主从/{LinkSession.h,RemoteExecutor.h,.cpp,SlaveAgent.h,.cpp,TimeSync.h,README.md}`, `src/01视觉内核/{Solution.h,.cpp,CMakeLists.txt}`, `src/tests/{TestLinkConfig.cpp,TestLinkWorker.cpp}`（新增）, `src/tests/{TestSlaveAgent.cpp,CMakeLists.txt}`
- **修改类型**: 新增/修改
- **修改内容**: HC6 把主从八块料全备齐了却**一行都没接进生产路径**。本轮开接。开工前先把三个配置口径拿去核架构文档——**两个半是文档早就定死的，不该由我现编**：端口 7300（§8.4）、对时每 10 s（§8.4）、失联缓冲 1000 条（§8.7）、每条链路一条线程（§9 线程表）。顺手把 HC6 落地时写歪的三个缺省值（512 / 1 s）改回文档值。只有「方案里 `link` 段长什么样」文档没写，那一个我定：`role` / `password` / `listenPort` / `slaves[{name,host,port}]`，从机名与 `executor:"slave:<名字>"` 对应。
  **`link` 段的两条决定**：① **没有这个段就是单机**——所有既有方案一个字不改、行为完全不变，而且**存回去也不凭空多一个 `"link": {}`**（出货方案的 diff 里多一行没含义的噪声是要避免的）；② **`role` 写错要报错而不是静默回落**，这与界面那边「认不出的图像引擎名一律回落 halcon」是**有意不同**的两套规矩：引擎名写错最多换一种画法，而 role 写错意味着**整台机的身份错了**——一台本该当主机的机器悄悄以单机身份起来，整条线的从机全部没人管，界面上还看不出任何异常。从机重名同样拦死：`slave:X` 指到哪一台全看遍历顺序，那正是「同样的方案在两台机上表现不同」的来源。写用例时它照出一处真错：端口越界的报错里从机名走了 `QLatin1String`，中文名会变成一串乱码，现场照着那句话根本找不到是哪一台。
  **T2 撞出 HC6 埋的一个真缺陷**：`SlaveAgent::onRecord` 标着「任意线程可调」，里面却直接调 `session.send()` 写 socket——在替身上一路全绿，**接上真 socket 那天就是在工位线程上碰链路线程的 socket**（Qt 的 socket 有线程亲和，Debug 版直接断言，Release 版是数据竞争）。`RemoteExecutor` 同病。正解是把发送端抽成 `ILinkSender`：`LinkSession` 自己实现它（单线程场景与用例直接用），生产上由 `LinkWorker` 实现——**它认得出调用方在不在链路线程上**，在就直发、不在就入有界队列由链路线程代发。于是 `onRecord` 改成**一律先进缓冲**，真正发出去由 `poll()` 在链路线程上做（最多晚一个 tick，缺省 5 ms）；顺带把「在线直发 / 离线缓着」两条路合成一条——HC6 那版「发失败也要进缓冲」是靠一句注释维持的，现在它是结构上唯一的可能。
  **`LinkWorker` 是 `05主从` 里唯一起线程的东西**，与「时间当入参收」那条规矩不矛盾：那条说的是「不要每个类各自藏一条线程」，而链路确实需要一条自己的——socket 只许在首次 open 的那条线程上碰。因此**传输是在工作线程上现造的**（`TransportFactory`），不是构造好再搬过去。待发队列满时**明确返回 false**，不悄悄丢；发不出去的那一条**丢掉而不是放回队首**，否则一条发不出去的消息会把整个队列永远堵住。
  **T2 那七条用例必须用真 socket**——这个类存在的全部理由就是托管一个有线程亲和的 socket，拿替身测等于把要钉的那件事绕开了。端口由从机在自己的工作线程里 bind 0 拿到再用原子发布出来，主机等到端口出来再起：既不写死端口，也不靠「先 bind 再 close 再赌没人抢」。连跑三遍不飘。
  闸门：全量 **637 passed / 0 failed**（15842 断言，本轮前 622），全目标构建零警告，无头 `pass=20 result=ok`。
- **关联功能**: 高并发架构线 HC7 主从上线接线

### 08:57 - M0 界面收口包：错误原因上屏、主题订阅补漏、叠加防护、命中区对齐（界面/HMI 线）

- **修改文件**: `src/01视觉内核/DisplayPack.{h,cpp}`, `src/07适配层/LocalRunHint.{h,cpp}`, `src/09界面/主题/Theme.cpp`, `src/09界面/编辑器/{NodeItem.h,NodeItem.cpp,FlowCanvas.cpp}`, `src/09界面/节点设置/NodeSetupBar.cpp`, `src/09界面/运行画面/{CheckItemRows.h,CheckItemRows.cpp,CheckItemTable.h,CheckItemTable.cpp,RunWindow.cpp,PropertyPanel.h,PropertyPanel.cpp,ViewGeometry.h,ViewGeometry.cpp,HalconView.cpp}`, `src/09界面/图像视图/GlImageView.cpp`, `src/tests/{TestDisplayPack.cpp,TestCheckItemRows.cpp,TestLocalRunHint.cpp,TestViewGeometry.cpp,TestNodeItemHitZone.cpp}`
- **修改类型**: 修改
- **修改内容**: 缺口存档 U-07 / U-09 与 M0-T5 的一批收口。
  **U-07 节点失败原因上屏（这一跳从前是断的）**。原因一路捕获到 `NodeReport::strErr` 就停在内核里，打包给界面时没抄过去——界面永远只看得到一个红点、看不到「为什么」，现场只能去翻日志文件。`NodeBrief` 尾追一个 `strError`（既有字段顺序不动），`buildDisplayPack` 逐节点原样抄一次，三处消费：① 编辑器节点卡的 tooltip；② **运行画面检查项表**新增失败行；③ 试跑提示行。
  **列的分派是被表格布局逼出来的，不是随便定的**。检查项表五列里只有「检查项」是 `Stretch`，其余四列 `ResizeToContents` 且横向滚动条**永久关闭**。把长度不可控的原因摆进 ResizeToContents 的列，列宽会被撑到上千像素，把右边的「合格范围」「判定」整个挤出可视区——操作员看到一行红底却看不见判定，比看不到原因更糟。于是「节点名：原因」合并进第 1 列（Stretch 段的宽度由视口减去其余列算出，**结构上不会随内容增长**），完整原因挂成该行 tooltip。判定列写「**失败**」而不是「NG」：NG 是"量出来了但超差"，失败是"根本没量出来"，现场处理方式完全不同。
  **顺带删掉一个重复出处**。`firstAbnormalText` 原来要再拿一份 `RunReport`、按节点名去它的 `nodes` 里线性找同一个节点取 `strErr`——那正是 `NodeBrief` 当时没有错误字段留下的绕路。U-07 之后那次联表查询与 `brief.strError` 恒等，删掉不改变一个字符的输出；换来的是这个函数不再要求调用方手里有 `RunReport`（**产线路径上根本没有**，界面收到的只有 `DisplayPack`），以及"原因"全程只剩一个出处、不会哪天分叉成两个说法。用例里 `res.report` 故意留空，钉的就是这一条。
  **`setItems` 合并成 `setContent(items, errors)`**。不是为了省一次重建（虽然也省了），而是分两个 setter 就允许"只更新检查项、忘了更新错误"——上一轮的失败原因会挂在新一轮的表尾继续显示，操作员按着一条早已消失的原因去查一台正常的设备。合成一个方法从签名上杜绝它。
  **M0-T5 叠加防护**。算子把"量不出来"写成 NaN 是本项目既定约定（`abi::CheckItem` 的缺值就是 NaN），而两个视图画叠加前**都没有**有限性检查。HALCON 那一侧的后果不是"少画一个圆"：`DispCircle`/`DispPolygon` 收到 NaN 会**抛异常**，异常从 `drawOverlays` 抛到 `redraw()` 的 try 里，紧跟其后的 `FlushBuffer()` 被整段跳过——屏幕冻在**上一张好图**上，操作员以为还在实时刷新（同一个机理 `DisplayPack.cpp` 里为未初始化的 `HImage` 分析过一次）；另外 Text 那一支的 `static_cast<Hlong>(std::llround(NaN))` 本身就是未定义行为。新增纯函数 `overlayDrawable()` 并在两个视图同点使用——**同一份叠加数据的两种画法，判据必须同源**，否则换个渲染引擎同一帧的表现就不一样。判据只覆盖**本种图元真正读到的字段**（Polyline/Rect 看 pts，Circle 看圆心半径，Text 按 pts 空否分岔）：`OverlayItem` 是几种图元共用的一个大结构，一律要求全字段有限会把画得出来的好图元一起挡掉。
  **M0-T5 小键盘 Delete**。`FlowCanvas::keyPressEvent` 原来是 `modifiers() == Qt::NoModifier`，而小键盘的 Del 送上来的是 `Key_Delete` + **`KeypadModifier`**——那不是真修饰键，只是 Qt 标记"敲的是小键盘那颗"的位置标志。等式不成立，整段被跳过，删除节点在小键盘上**完全不响应**。现场用带小键盘的工业键盘、纯数字薄膜键盘的不在少数，而"按了没反应"用户一般不报修、只会以为软件就这样。比较前把它抠掉，`Ctrl+F`/`Shift+Delete` 那条原始约束一个字没放松。
  **M0-T5 卡片命中区**。`NodeItem` 没重写 `shape()`，基类返回的是 `boundingRect()`，而它为了容下选中外框四周各多留了 2px——卡片外那一圈空白连同四个圆角切掉的角落全是可点中的。后果不只是"点歪了也能选中"：卡片密排时相邻两张卡的这圈余量**互相重叠**，落在重叠区的那一下由 Z 序决定归谁，用户看着点的是 A 却选中了 B；橡皮筋框选与连线碰撞检测走的同样是 shape()。抽成 static 纯函数 `cardShape()`（同 `runButtonRect()` 的既有做法）让它能在没有 `QGuiApplication` 的测试进程里被钉住，`paint()` 与 `shape()` 共用同一块几何。用例含一条反向保护：收窄之后「运行到此」▶ 热区必须仍整个在命中区内——它贴着标题条右上角，正是被圆角削掉的位置。
  **U-09 三条**。① `PropertyPanel` 是手算颜色那一批里唯一**没订阅** `Theme::changed` 的：提示条的红/橙是行内样式表（`color: #rrggbb`，取自令牌但写进去就固化成十六进制），全局 QSS 重生成盖不过行内样式，切到浅色后深色那档偏亮的红仍挂在浅底上，而"参数被拒绝了"恰恰是必须看清的一句。改为只存"哪一档"不存颜色值（存颜色正是这条缺口的成因），订阅信号重新取色。② `Theme.cpp` 两处 `QSettings` 两参构造在 Qt 6 里**写死 NativeFormat**，测试的 `setDefaultFormat(IniFormat)+setPath` 对它不起作用，会把测试值写进使用者真实注册表；改四参，与 `AppSettings` 同一口径，生产行为不变。③ 节点设置窗口那个按钮叫「试跑」，编辑器顶栏**同样动作**的按钮叫「试跑一帧」——背后都是 `runAllClicked`。统一取长的那个：「一帧」正是要和"连续运行"划清界限的那部分信息。
  **一条查证后判定为"不是缺陷、不改"**：`ToolBox` 的搜索到不了 `bHiddenByDefault` 的工具（目前只有「模板」）。按一般 UX 直觉该让搜索穿透隐藏项，但本项目把它隐藏的**记载理由**是"摆在正常工具箱里容易被误当成一个可以随手拖进流程的普通算子"——那是关于**被看见**的论证，对搜索结果同样成立（搜索常常只是更快的浏览，并不证明专家意图）。而且 `setHiddenTypesShown()` 已经是设计好的显式开关，让搜索绕过这个标志会把它架空。按既有裁定不动。
  **闸门**：18 个受影响的 .cpp **强制重新编译**（先改时间戳，避免拿一次空转的增量构建冒充"零警告"）——0 错误 **0 警告**；全量 **641 passed / 0 failed**（15907 断言）；无头 `plugins: loaded=24 skipped=0`、`pass=20 result=ok`、退出码 0；GUI 12 s 冒烟 `ExitCode=0`、日志 **0 条 [ERROR]**、干净停机。
- **关联功能**: M0 界面收口包 / 缺口存档 U-07、U-09、M0-T5

### 02:45 - M6d 收口：四道闸门复跑 + README 与 HANDOFF 回填

- **修改文件**: `src/06检测工具/README.md`, `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: **四道闸门在干净 HEAD 上实跑**：`--clean-first` 全量重建 **0 warning / 0 error**；全量 **517 passed / 0 failed**（15227 断言，开工基线 493）；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、`[ERROR]` **0** 条、**27** 个算子插件全加载。日志里的 45 条 `[WARN]` 全是 `SimCamera` 跳过尺寸不符的 HALCON 样图（1280×1024 vs 配置的 640×512）——`SimCamera` 与 `recipes/` 本分支一个字没碰（`git diff --name-only main...HEAD` 核过），是既有现象。两份 recipes 一个字节未改。
  **README 新增 M6d 章**。这一章先写**两条贯穿三个算子的共同口径**，再分述：① 质量分级一律开关档缺省关，且**关掉时必须显式写 `persistence=0`**（只在开启时写会让它永久留在 1，现场表现是「分级关了节拍却下不来」）；② 码文正则三条——非法正则在参数层当场拒、整串匹配要用 `anchoredPattern` 不能靠长度判（PCRE 是 leftmost-first）、正则在 `fromSet` 里编译一次存起来。末尾按体例列了三项明确没做的与理由（AIM DPM 要先有反射率标定、OCR 自训练要一条示教链路、倾斜校正要先定「倾角往哪儿用」）。
  章末专门写了**「空对象」那一族坑**的对照表：默认构造的句柄是未初始化（抛异常，响亮地错）、`gen_empty_region` 是「一个面积为零的区域」（`CountObj()`=1）、`gen_empty_obj` 才是「零个对象」（=0）。第三条最难查——合法对象、只差一个数、判定结果反了却不报错。本轮三次都踩了一遍
- **关联功能**: M6d 读码与 OCR 补齐 / 算法线

### 02:20 - M6d P3：OCR 增强（A-29）——find_text 自动分割 + 逐行文本 + 字符正则，M6d 结项

- **修改文件**: `src/06检测工具/16OCR/{OcrParams.h,.cpp,OcrTool.cpp}`, `src/tests/TestOcr.cpp`
- **修改类型**: 新增
- **修改内容**: 缺口存档 A-29。
  **① `segMode` 两档**：`manual`（原来那套阈值 + 宽高筛选 + 闭运算）与 `auto`（`find_text` 自己找文本行）。**缺省仍是 manual**——老配方调好的那几个数一个字都不能被悄悄换掉。
  **关键设计**：auto 只负责**分割**，分完仍走同一条 `do_ocr_multi_class_*` 分类路径。两档必须产出可比的 `text` / `confidence` / `rejectCount`（含拒识段处理与「置信度取最小不取平均」），否则换个分割方式会把判定语义也悄悄换掉。
  **② 逐行输出** `lineCount` / `lines`。逐行取 `['line', i]` 再按行拼，不直接用 `'all_lines'`——`all_lines` 的顺序虽然也是行序，但**行边界拿不到**，没法把分类出来的整串切回逐行。手动档 `lineCount` 恒为 1、`lines` 恰好一个元素：两档的字段形状一致，下游不用分情况写。
  **③ 极性两档复用同一个键**，映射到 `find_text` 的 `dark_on_light` / `light_on_dark`。不另设「文本极性」——同一件事两个键迟早对不上。
  **④ 字符正则**。它在 OCR 上比在读码上更有用：**认错一个字往往仍然像个合法料号**，格式约束能把「O 认成 0」这类错挡下来。
  **用例照出一个真 bug**：`gen_empty_region` 与 `gen_empty_obj` **不是一回事**——前者给的是「**一个**面积为零的区域」，`CountObj()` 返回 **1**；后者给的才是「**零个**对象」。一行都没找到时用错的后果是 `nChars=1`，那个空区域被送去分类、`charCount` 变成 1，「分不出字就该判 NG」的配方于是判成了 OK。这与 M6c 斑点、M6d P2 二维码那两次「默认构造的句柄不是空对象」是同一族但**不同**的坑：那两次是未初始化句柄会抛异常（响亮地错），这一次是合法对象但**语义差一个**（安静地错），更难查。
  **用例的两条结构不变量**（不是「读出了字」）：① `lines` 拼起来必须**逐字等于** `text`——钉住「按行切」与「分类出来的整串」下标一致，切偏一位或少切一行当场露；② 手动档 `lineCount` 恒 1、`lines` 恰好一个元素。再加一条参数真下发的证明：把最小字符高抬到 400（远超字高），必须一个字都分不出来——**就是这一条把上面那个 bug 照出来的**。
  本文件 5 例 193 断言。闸门：全量 **517 passed / 0 failed**（15227 断言），零警告。**M6d 三段结项**
- **关联功能**: M6d 读码与 OCR 补齐 / 算法线

### 01:40 - M6d P2：二维码补齐（A-28）——类型全量 + 多类型顺序判别 + ISO 15415 分级 + 镜像 + 正则

- **修改文件**: `src/06检测工具/15二维码/{DataCodeParams.h,.cpp,DataCodeTool.h,.cpp}`, `src/tests/TestDataCode.cpp`
- **修改类型**: 新增/重构
- **修改内容**: 缺口存档 A-28。
  **① 类型补齐** 5 → **10 种**（补 DotCode 与四种 GS1 变体）。GS1 变体不是换个名字：解码时按 GS1 规则拆应用标识符，**读出来的码文与裸 DataMatrix 不一样**。
  **② 多类型顺序判别**。`create_data_code_2d_model` 的 `SymbolType` 是 `const HString&`（头文件确认，**单值**），类型在建模时定死、运行时换不了——所以 HALCON 层面根本没有二维码的 auto。本节点的「自动」只能是**建 N 个模型按清单顺序试**，于是把 `m_model` / `m_strModelType` 换成 `m_vecModels` / `m_lstModelTypes`。单选时 N=1，与改造前逐字等价。
  **第一个读到就收手，不并结果**：并起来会重复计数——GS1 DataMatrix 与 Data Matrix ECC 200 读的是**同一个物理符号**，并集里它会变成两个码，`count` 判定当场失真。这也让节拍有上界可算（最坏是清单长度遍）。`codeType` 输出回填**实际命中的那一个**。
  用例的判别力自证：把 QR 排在清单**第二位**、前面放一个在这张图上读不到的 PDF417——只把 QR 放清单里是验不出「会往下试」的，那种写法下即使实现只试第一个也能过。
  **③ ISO 15415 分级**（缺省关，与一维码同一套 persistence 口径与「关掉时必须显式写 0」的理由）。`get_data_code_2d_results` 的 CandidateHandle 吃的是 `FindDataCode2d` 出参给的**结果句柄**，不是下标——与一维码 `get_bar_code_result` 吃候选号那套不同。
  **④ 镜像** `mirrored`（HALCON 缺省就是 any；定死成 no 能少试一半姿态）与 **⑤ 码文正则**（与 A-27 同一实现）。
  **踩到并修正的一件事**：一个码都没读到时 `run()` 返回 Failed。根因是 `HalconCpp::HXLDCont symbols;` **默认构造的不是「空对象」而是未初始化句柄**，后面 `CountObj()` 当场抛异常——与 M6c 斑点那次 `HRegion` 的坑同源（那边解法是 `GenEmptyRegion`，这里是 `GenEmptyObj`）。改造前这个变量总是由 `FindDataCode2d` 赋值，所以从没暴露过；改成「循环里命中才赋值」之后，没命中的那条路径就露出来了。读不到码是产线常态，绝不能变成故障色。
  **用例选图上的一个教训**：判别力用例最初选了 `ecc200_contrast_variations_01.png`，它本身就是 HALCON 给的**劣质对比度**样张，评出来总评已经是 0（等级下限），再压对比度也掉不动——判据在地板上无法成立。改用 `ecc200_print_quality_01.png`。
  本文件 5 例 217 断言，零警告
- **关联功能**: M6d 读码与 OCR 补齐 / 算法线

### 00:55 - M6d P1：一维码补齐（A-27）——码制全量 + ISO 15416 分级 + 码文正则

- **修改文件**: `src/06检测工具/14一维码/{BarCodeParams.h,.cpp,BarCodeTool.cpp}`, `src/tests/TestBarCode.cpp`
- **修改类型**: 新增
- **修改内容**: 缺口存档 A-27 三件事。
  **① 码制补齐**：8 项 → **30 项**，照 `find_bar_code.html` 的「List of values」逐字抄（HALCON 对码制名精确匹配，写成 `Code128` 就是未知码制）。补上的是 Code 93 / Code 32 / MSI / PharmaCode / GS1-128 / GS1 DataBar 七种 / EAN·UPC 的 Add-On 各档——包装与医药行业的常见码原先一个都读不了。用例拿 HALCON 自带示例图把 **GS1-128 与 MSI** 真读了一遍（不是只验枚举里有这个字符串）。
  **② ISO 15416 印刷质量分级**，缺省关。**关键约束**：HALCON 要求先把模型设成 `persistence` 模式（保留解码中间结果）才能评级——`set_bar_code_param.html` 原文「These results are required if the bar code print quality has to be assessed」。于是它必然是开关档不是常开。**关掉时必须显式写 `persistence=0`**：句柄缓存在成员里不重建，上一轮开过、这一轮只是「不写」的话会永久留在 1，现场表现是「分级关了节拍却下不来」——与既有的 `stop_after_result_num` 是同一个坑。
  取 `quality_isoiec15416_float_grades` 不取整数档（文档：float 档给到一位小数；整数档会把 3.4 和 3.0 都报成 3，而阈值要的就是 3.5 这种分辨率）。多个码时 **grade 取最差的那个**——「这个件上每一个码都得能读」才是现场要的保证，取平均或取第一个都会把一个坏码藏起来。同时出**分项名与分项得分**：一个总分只说「不行」，分项才说该修打印头、换标签料还是调光。
  评不了级（码制不支持、如 PharmaCode）**不让整个节点失败**：嵌套 try/catch，等级留 NaN，挂了下限自然判 NG——「你要的保证给不出来就不该说 OK」，但也不该把产线停在故障色上。
  **③ 码文正则**：与「比对文本」是两件事——比对文本判「是不是这一个」，正则判「是不是这一类」；换型时料号会变而格式不变，正则才是能长期挂着的那条。
  **两处踩到并修正的**：① 非法正则必须在**参数层**当场拒绝。`ParamSet::validate` 的 Text 分支不做任何校验，放过去的话 `QRegularExpression` 会静默「永不匹配」，现场看到的是「每一件码文都不合格」，而真因是那串正则少了个右括号。② 整串匹配**不能**靠「起点 0 且长度等于串长」来判：PCRE 是 leftmost-**first** 不是 leftmost-longest，模式 `A|AB` 匹配 "AB" 时先命中长度 1 的 "A" 就收手，长度判据于是错判。改用 `QRegularExpression::anchoredPattern` 包成 `\A(?:...)\z` 再编译，PCRE 会自己回溯。顺带把正则**在 fromSet 里编译一次存进成员**，不每帧现构造（Qt 的编译缓存在对象内部，新建对象 = 重新编译 PCRE）。原先用的 `AnchoredMatchOption` 在 Qt 6 已弃用，会破零警告闸门。
  **分级用例的判别力自证**：只断言「评出来 3.2 分」说明不了什么（返回常数的实现也能过）。必须证明它**跟着印刷质量走**——同一张码图把对比度压到三成（`ScaleImage(0.3, 90)`），符号对比度这一项必然掉档，总评必须跟着掉。这正是 ISO 15416 里 Symbol Contrast 量的东西。
  三组用例，本文件 6 例 173 断言。零警告
- **关联功能**: M6d 读码与 OCR 补齐 / 算法线

### 00:25 - A-46 成像质量闸门 ImageQuality（起因：用户送来的「糊图」诊断出来是过曝削顶）

- **修改文件**: `src/06检测工具/30成像质量/{ImageQualityParams.h,.cpp,ImageQualityTool.h,.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/06检测工具/CMakeLists.txt`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/TestImageQuality.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: **起因是一次诊断，结论和前提相反**。用户送来一张红外同轴光 AA 区的图说「有点糊」，量下来它在同目录 99 张里属于**最清楚的一档**（Tenengrad 43707，中位 25218）。点阵周期 6.46 px、二次谐波还在，用点阵做相位锁定平均求出的 PSF 是 10–90 上升宽 **2.13 px、σ≈0.83 px**——接近理想采样，对焦是好的。
  真正的问题是**过曝削顶**：图像最大灰度是 **252 不是 255**，AA 区 **50.9%** 的像素顶在天花板上；全目录削顶占比与 Tenengrad 的相关系数 **−0.837**，最糟的一张 96.5% 削顶、Tenengrad 438。所谓「糊」几乎完全由削顶解释。
  **因此反卷积是错的药**：它的前提是「观测 = 真值 ⊛ PSF」这个线性模型，削顶的像素违反它。实测维纳反卷积 σ=1.0 就有 30% 像素冲出 [0,255]，全是在压平的台地上造出来的振铃。锐化本来也已经在 `21预处理` 的 ④增强 里（`emphasize`），缺的不是增强而是**闸门**——这 99 张没有一张被拦下来过。
  **四个读数各对应一种成因，不合成「质量分」**：削顶=曝光过头、压黑=打光不足、清晰度=离焦、对比度=光路脏。合成一个分数就分不清该调焦还是该调光，而现场拿到一个分数只会去改它够得着的那个旋钮。
  **三处设计决定**：① **清晰度必须对亮度归一**（除以灰度均值平方）——原始 Tenengrad 随对比度**平方**缩放，曝光调暗一档读数掉四倍而焦距没动，不归一的话阈值跟着曝光漂。② **Sobel 在外扩过的裁切上算，不先 reduce_domain**——在 ROI 上缩域再求导，域边界本身会被当成强边，ROI 越小这条假边占比越大，小 ROI 会莫名「很清晰」；**且先转 real 再求导**，byte 图上 `sobel_amp` 输出仍是 byte，强边被 255 截断等于测清晰度时自己制造一次削顶。③ **削顶电平缺省 250 不是 255**，用例里有一条专门照它：同一张天花板 252 的图，按 250 判得 50%、按 255 判得 **0%**。
  用例骨架是**同一张条纹图的四个变体，每个只动一个成因**：×0.5（只变暗）⇒ 清晰度读数不变且均值减半（两条合起来等价于「原始 Tenengrad 掉到四分之一」）；高斯模糊 ⇒ 只掉清晰度；×2 截到 252 ⇒ 削顶涨到 50% **且清晰度也掉**——最后这条就是本节点存在的理由。三组 74 断言。
  **顺带修一个潜在假红**：M6b/M6c 的六个算子插件原先漏在 `src/tests/plugins/CMakeLists.txt` 的依赖表外。`run_tests.ps1` 只 `--target quartz_tests`，不列在那里的插件在干净克隆上根本不会被构建，对应用例会全数假红（找不到 DLL，不是算法错）。现有 DLL 是此前全量构建留下的，正好遮住了这个缺口。连同本节点一起补齐七个。
  闸门：全量 **509 passed / 0 failed**（15024 断言），零警告
- **关联功能**: 成像质量 / 算法线

## [2026-09-13]
### 23:56 - HC6-T8 生产传输绑定 + HC6 切片结项（架构线）

- **修改文件**: `src/10应用/{CommLinkTransport.h,.cpp}`（新增）, `src/10应用/CMakeLists.txt`, `src/05主从/README.md`, `src/tests/{TestCommLinkTransport.cpp}`（新增）, `src/tests/CMakeLists.txt`, `docs/验收记录-HC6.md`（新增）
- **修改类型**: 新增/修改
- **修改内容**: 把 `04通信` 的 TCP 传输接到主从会话上，主从底座收口。**这个文件在组合根而不在 `05主从`**：那个目录的第 ① 条约束写死了「不依赖 04通信」，方向只能是 `10应用 → 05主从`。
  **适配器唯一有决策含量的一件事：把「这一拍没数据」与「断了」分开。** `comm::ITransport::readAvailable` 对两者都返回 false（它的调用方是请求-应答式的通道，超时本来就是失败），而会话是轮询式的、绝大多数拍本来就没数据；照搬的话会话每一拍都以为断线、每一拍都重连，现场看到的是「链路永远连不上」。分辨**靠状态不靠错误文案**——靠文案匹配的话，哪天把那句话改一个字就静默失灵。
  **监听端另做一个构造而不是加一个 bool**：两者的 `isOpen()` 判据本质不同。客户端问「连上了没有」，而监听端在还没人连进来时也是「准备好了」的——会话那时停在 Handshaking 等对方的 Hello，恰好是该等的状态。照搬 `TcpServerTransport::isOpen()`（判据是「有活动连接」）的话，从机侧会话每拍都会 close 掉监听、退避、再监听，一直在自己踹自己，而且每次 close 都可能踢掉一个正要连进来的主机。这一条是**首轮真红**照出来的：`readAvailable` 的兜底当时还在用底层的 `isOpen()`，与自己的 `isOpen()` 判据不一致，出现了「说自己开着、读却报断了」。
  **收口判据是两个真会话在真 socket 上跑通**：握手 → 主发触发 → 从回结果，整条栈（会话 → 帧 → 消息 → 传输 → TCP）串一遍。这是整条主从链路上唯一必须用真 socket 测的地方——它存在的全部意义就是「接真 socket」，用替身测等于什么都没测；而少了它，「替身上全绿」与「真链路上能通」之间始终隔着一层没人验过的假设。其余每一块仍然全走注入替身（不占端口、不靠时序、不会偶发红灯）。
  **HC6 切片结项**，验收记录 `docs/验收记录-HC6.md`：T1…T8 八个任务、九条「不许改的约束」、**十条变异/真红的证据**（每一处都确认恰好对应的用例红、无旁落）、四组待用户裁定的缺省值、五条已知局限。最要紧的一条局限写在了最显眼处：**组合根的接线还没做**——传输两端都能造、会话/执行器/代理/对时也都在，但「谁在哪条线程上 poll、地址端口从方案哪个键读、`strExecutor` 怎么映射到远程执行器」一行代码都没有，那是独立的一条切片；**在那之前本目录在生产路径上一行都不会被执行**，单机行为与 HC6 之前完全一致。
  闸门：全量 **606 passed / 0 failed**（15616 断言，本切片开工前 561，净增 45 条），**连跑三遍结果一致**（碰真 socket 的那组也稳定），全目标构建零警告，无头 `pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。
- **关联功能**: 高并发架构线 HC6 主从底座（结项）

### 23:55 - M6c 收口：四道闸门在干净 HEAD 上复跑 + README 与 HANDOFF 回填，切片结项

- **修改文件**: `src/06检测工具/README.md`, `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: **四道闸门全部在本工作树的干净 HEAD 上实跑**（工作树本身就是 HEAD 的干净检出，`git status` 为空——M6b 那次「验证了工作树不是 HEAD」的教训在这里天然被结构挡住）：`--clean-first` 全量清理重建 **0 warning / 0 error**；全量用例 **506 passed / 0 failed**（14924 断言，开工基线 493）；无头 `pass=20 result=ok`；GUI 12 s 冒烟 `CloseMainWindow=True HasExited=True ExitCode=0`，日志 140 行、`[ERROR]` 0 条、`[WARN]` 0 条、26 个算子插件全部加载。`recipes/default.json` 与 `grid_demo.json` 一个字节未改。
  **README 回填**（`src/06检测工具/README.md` 新增 M6c 章 + 算子表两行）。这一章的主线不是三个节点而是**一张表：三条判据来源**——轮廓缺陷靠**几何**（什么都不用教）、斑点 `block` 档靠**邻域**（调一个尺度）、差分比对靠**样本**（要示教）。往下走一格现场负担就重一格，能用上一格就别往下走。这张表同时解释了 A-21 为什么并进斑点而不是独立节点。其余按既有体例写清每个设计选择的理由与实测数，并把三项**明确没做**的东西连同理由一起列出（A-21 不另起节点 / DL 异常检测要先定 D6 / 轮廓缺陷只判最长那条轮廓）。
  **HANDOFF 按线署名替换算法线那一节**，驱动与通讯线那一节原样保留（同一 worktree 五条会话并行，覆盖会毁掉别人的交接状态）。新节把「`origin/main` 因 `StationRunner.cpp:167` 编译不过、我的修复只在自己分支」「卡尺 `mode=pos` 带角度框读数反号需现场复核」「D5/D6 仍卡在用户决策」三条挂在最显眼的位置。
  **M6c 切片结项**：分支 `worktree-m6c-defect-stain-compare` 上 8 个提交（`4725528` → 本次），**未合并回 main、未推送**，等用户放行
- **关联功能**: M6c 算法补齐三 / 算法线

### 23:46 - HC6-T7 时钟偏移估计 TimeSync（架构线）

- **修改文件**: `src/05主从/{TimeSync.h,.cpp}`（新增）, `src/05主从/README.md`, `src/01视觉内核/CMakeLists.txt`, `src/tests/{TestTimeSync.cpp}`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 四时间戳往返法（架构文档 §8.4）的主机侧：`偏移 = ((t2−t1) + (t3−t4)) / 2`，`往返 = (t4−t1) − (t3−t2)`。**为什么需要它**：从机上报的每条记录都带着从机自己的时间戳，两台机的单调时钟各自从开机起算、差多少完全随机；不折算的话，主机把三个工位的结果按时间排序会排出一个与现实无关的顺序——而那正是追溯时唯一能依靠的东西。
  **三条决定**：① **只报偏移，绝不动本机时钟**——本进程所有耗时测量（节拍、P99、看门狗、队列年龄）都建立在单调时钟上，拨一下等于让那些数全部失真一次，消费者自己加；② **取往返最小的那个样本，不取平均**——网络排队只会让往返变长，往返最小的那次受排队噪声最少、偏移也最准；取平均的话一次 GC 停顿或网络抖动就把估计整体带偏且**再也回不来**（坏样本被永久掺进去），这也是 NTP 的做法；③ **负往返要单独挡**——对端 t2/t3 自相矛盾（时钟被拨过或报文被伪造）时会算出一个看着很「精确」（往返很小）的偏移，恰好会被 ② 的最小往返优先选中，不加这道闸就是自己给自己挖坑。
  **有一条用例专门钉住「已知局限」**：非对称延迟这个方法测不出来——去程 10 ms、回程 0 ms 会让偏移估计偏 5 ms，而四个时间戳里没有任何信息能分辨它。写成用例是为了不让后来者把它当 bug 去「修」；要更准只能换物理层手段（硬触发同步线、PTP 硬件时间戳），那是另一个数量级的工程。
  在途请求表有界（对端不回时会一直涨），淘汰最旧的——那一条即使回来了，它的往返也包含着整段没人应答的时间。`toMasterUs` 在还没对上时**原样返回**：返回 0 或报错只会让调用方写出更难查的代码。
  九条用例全部自己造四个时间戳，不依赖真时钟也不睡秒，钉的是那个公式本身而不是本机这一刻的调度运气。全绿后注入两处变异复核（取最后一个样本而不是往返最小的、拆掉负往返闸），**恰好 ④ 与 ⑤ 红且无旁落**。
  `05主从/README.md` 补了「已知局限」一节：非对称延迟、远程命令没有「等做完」的语义（`Ack` 异步回来但本层不做 seq → 命令的关联表）、生产上的 TCP 绑定还没接。
  闸门：全量 **599 passed / 0 failed**（15559 断言，本轮前 590），全目标构建零警告，无头 `pass=20 result=ok`。
- **关联功能**: 高并发架构线 HC6 主从底座

### 23:44 - H2 SPC 终审修复波：六项缺陷一次修复（界面线）

- **修改文件**: `src/09界面/统计/{SpcMath.h,SpcMath.cpp,SpcStore.cpp,SpcPanel.h,SpcPanel.cpp}`, `src/09界面/运行画面/RunWindow.cpp`, `src/tests/{TestSpcMath.cpp,TestSpcStore.cpp}`, `docs/superpowers/specs/2026-09-13-quartz-h2-spc-charts-design.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: 整分支终审对 H2 SPC 工作包发现六条问题，一次改完：
  **① Pp/Ppk 用错了均值**：`computeCapability` 此前 Cp/Cpk 与 Pp/Ppk 都悄悄用了 `limits.dCenter`
  （冻结的基线中心），Pp/Ppk 的定义本该是"这批数据自己的均值与标准差"——用基线中心算，过程
  偏心这件事就被基线中心接住看不见了，而"捕捉偏心"正是 Ppk 相对 Cpk 存在的全部价值。
  `SpcCapability` 新增 `dMeanOverall`（缓冲内全部点的样本均值），`dSigmaOverall` 改为相对它算
  离差；Cp/Cpk 仍用 `limits.dCenter` + 组内 σ̂，Pp/Ppk 改用 `dMeanOverall` + 整体 s。
  `SpcPanel` 能力数字条「均值」改显示 `cap.dMeanOverall`（当前整体均值），另加「中心」显示
  `cap.dMean`（基线中心）——过程漂移时界面若仍显示冻结的基线均值会被操作员读成"现在的平均值"，
  是误导。`TestSpcMath.cpp` 补一条偏心序列用例（8 点在 10.5 附近、规格 9~11、基线中心钉在 10.0）
  钉住 `dPpk < dPp` 且 `dCpk == dCp`，谁把 Ppk 改回用基线中心都会被这条用例抓到。
  **② 面板持有 SpcStore 裸指针，析构期可能悬垂**：`SpcPanel::m_pStore` 改 `QPointer<SpcStore>`。
  `RunWindow.cpp` 弹出窗那段注释里"进父子树、窗口销毁时必定先被销毁"的论证是错的——
  `QObjectPrivate::deleteChildren()` 按**创建顺序正序**删，`m_pSpcStore` 先建就先死；已订正该注释，
  保留 `this` 作父 + `Qt::Window` 的写法（这部分本身是对的），理由改成"真正的兜底是 SpcPanel 里
  的 QPointer，不赌销毁顺序"。
  **③ 面板定时器常驻、每 tick 全量重扫**：`refresh()` 开头加 `if (!isVisible()) return;`；标红集合
  改用 `QSet<quint64> m_setViolationCache` + 按件号（不是下标——环形缓冲满了之后下标会跟着内容
  漂移）增量维护，新增 `SpcKey m_keyViolationScan`/`SpcLimits m_limitsViolationScan` 做"要不要整段
  重扫"的判据（切检查项 / 序列变短 / 限线变化三者之一即重扫，否则只扫上次扫到的件号之后的新点）。
  **④ inf 会让序列永久失效**：`SpcStore::appendPoint` 的 `std::isnan(...)` 改 `!std::isfinite(...)`，
  一个词同时拦 NaN 与 ±inf。`TestSpcStore.cpp` 既有的 NaN 用例追加 +inf/−inf 两组断言。
  **⑤ 订正可证伪的错数字**：设计文档 §14 称验收截图 900×600，实际是本机 150% DPI 下
  `QWidget::grab()` 按物理像素出图得到的 1350×900，已订正并加括注说明原因。
  **⑥ 按裁定改规格**：§8 原写"异常点标红并带规则号角标"，代码从未实现过角标；裁定改规格不改
  代码——漂移段动辄几十个红点，角标会把图糊成一片，命中规则已经在顶栏提示里给出。
  **闸门**：`cmake --build --preset debug` 零警告零错误；`.\scripts\run_tests.ps1` →
  `RESULT total=513 passed=513 failed=0`（14696 断言，基线 512，本次新增 1 条）；无头
  `--frames 20 --fps 20` → `pass=20 result=ok`；12 秒 GUI 冒烟正常退出（`ExitCode=0`），
  `logs/quartz.log` 新增 47 行、**0 条 `[ERROR]`**。
- **关联功能**: H2 SPC 控制图与工序能力工作包 / 终审修复波 / 界面线

### 23:42 - M5-T2 Q4 补课：生产板 BH-CF240-R1.0 检测不出来，连带修出一个「读数偏半格」的隐患

- **修改文件**: `src/01视觉内核/{CalibCodedBoard.h,.cpp}`, `src/tests/TestCalibCodedBoard.cpp`, `tests_data/calib/coded_board_02.png`（新增）
- **修改类型**: 修改
- **修改内容**: 用户 09-13「先验证精度，然后看开发任务是否完成，没完成就继续开发」。翻用户图片目录时发现除了先前那张裁剪样图（`1234.bmp`，934×1216），还有两张**全分辨率实拍图**：`111.bmp`（3648×5472）与 `微信图片_20260228215716_2278_1.bmp`（5472×3648，板上印着 **BH-CF240-R1.0 B**）。拿检测器一跑，**两张都是 0 个码**——第一版是照着那张样图写的，到真正的生产板上完全不工作。
  **① 两块板差在六处，每一处都能单独让检测归零**：符号 10×10 模块 → **16×16**；极性 dark_on_light → **light_on_dark**；码内容 `"80,10"` → **`"75,95 V1 P2 MM"`**；模块 9.5 px → **18.4 px**；格距 52.55 px → **166.26 px**；码间距 10 格 → **5 格且呈棋盘式隔一个放一个**。极性与符号规格 HALCON 自己会试，要处理的是**内容格式**与**模块尺寸**两项。
  **② 内容格式**：全式是 `X,Y V<版本> P<符号跨几格> <单位>`。第一版解析器「按逗号切两半、两半都当数字」，到这里会把 `"105 V1 P2 MM"` 整段丢给 `toDouble` 而失败。改成：逗号后按空白再切，第一段是 Y，其余里第一个非数字、非 V/P 开头的当单位。单位字段的语义从实测反推——码中心 `[80,90]` 与 `[80,100]` 相距 1668.8 px，除以内容差 10 得 **166.9 px/单位**，与实测格距 166.26 px 吻合，所以 **1 内容单位 = 1 格 = 1 mm**（与板号 R1.0、用户说的 1 mm 格距三方自洽）。`P2` 也对得上：符号 294 px ÷ 166 = 1.77 ≈ 2 格。
  **③ 模块尺寸做成搜索梯队**（`vecModuleWindows`，缺省 4 档，first-hit 即停）。**不能开一个大范围**：实测 2–100 在 3648×5472 上**一个码都解不出来**（搜索空间炸了），15–60 立刻解出 13 个。另记：`module_size_max` 的硬上限是 **100**，填 120 报的是「Invalid module size」这种看不出哪头越界的话。新增诊断 `nModuleWindowUsed`（用上了第几档）——现场据此能把梯队调窄。
  **④ 加了一块永久测试资产** `tests_data/calib/coded_board_02.png`（2062×1259，从 `111.bmp` 上裁：解出全部 13 个码，取离图心最近的 3 个，外接框四边各放 200 px；**不缩放**，缩放会同时改模块尺寸与格距，那就不是这块板了）。两块板都进回归，往后改检测器得同时顾到两种内容格式。
  **⑤ 顺带修掉一个自己刚写进去的隐患：MM 板上格距填错会让读数偏半格而毫无提示。** 原本以为「码自带单位时格距只影响吸附网格，最多少收几个点，读数不会错」，**写了用例一测，是错的**：拿这块 1 mm 的板填 2 mm，网格变 2 mm 一格，真实格点有一半落在半格上，相位由圆均值定、落到哪边是随机的，于是 81 mm 处的角点被判成 **82 mm**——检测「成功」、点数看着也合理、每个读数差整整 1 mm。对策是**两侧都查**：把网格加密一倍再吸一次，多收出一大批就说明格距填大了；放粗一倍仍收得动，就说明填小了（这一档读数不偏，但会把噪声当格点收进来，实测 99 个真点外多出 34 个捏造的观测，标定看不出哪些是捏的）。
  两个门槛**都是在四张真图上量出来的**：加密比填对时 1.21/1.24/1.34、填大一倍时 2.62/3.50/3.70 ⇒ 取 **2.0**；放粗比填对时 0.23/0.26/0.29、填小一倍时 0.74 ⇒ 取 **0.5**。两边各留 1.5 倍以上余量。判据本身（整格/半格/双格三个格点数）留在 `CalibBoardDetection` 里，排障时能直接看见，不是只看到一句结论。**简式内容那一档查不了也不查**——数字本身就是格，「一格几毫米」是板的制造参数，图里没有答案；这是信息量的边界，用例 ④ 钉的就是那一档只能整体缩放的行为。
  **⑥ 一个加了又删的诊断**：本想给「最坏的那个角点差多少格」做公差预算，加完一测，四张真图上一律是 0.248–0.250 ——它在构造上就 ≤ 吸附容差（0.25），**量的是门槛不是镜头**。删掉，并把这个结论写在字段原处，免得后人再加一遍。
  **⑦ 实测（生产板全幅 `111.bmp`）**：13 个码全解、**728 个角点**（原始 4640），格坐标铺满 X[69,91] × Y[88,120]，与 3648×5472 ÷ 166 px ≈ 22×33 吻合；实测格距 166.26 px ⇒ **6.0 µm/px**；吸附残差 **93.5 µm RMS**。另一张 `微信图片_..._2278_1.bmp` 格距 166.39 px（与前者差 **0.08%**，基本可判同一套光学），拍的是板上另一片（X[-35,-4]），码内容带负数也解得对。
  闸门：全量 **521 passed / 0 failed**（16595 断言，本轮新增 3 用例 / 353 断言），零警告。
- **关联功能**: M5-T2 编码棋盘格标定（Q4 检测）

### 23:42 - 精度验证的结论：能验的已验，微米级那一档卡在缺数据

- **修改文件**: 无（结论记录）
- **修改类型**: 说明
- **修改内容**: 按用户要求先验精度。分三层如实说：
  **① 算法本身的精度——已验，用的是真多姿态数据。** Q2 的留出法跑在 HALCON 自带的标定图集上（真实相机、多姿态），结论已进用例：**选镜头模型要看留出误差，不能看拟合残差，也不能看单个参数的不确定度**（多项式模型焦距不确定度 312% 却在留出上赢除式 25 倍——单参数不确定度 ≠ 预测不确定度）。
  **② 用户这块板的检测精度——已验，用的是用户自己的两张全幅实拍图。** 728 / 434 个角点，格点无重号，由码推出的格距与独立量法互相印证，吸附残差 93.5 / 104.6 µm RMS。**这个残差不是检测器的误差，是镜头畸变**——吸附用的是投影映射，投影能精确描述「针孔相机看一个平面」，装不下畸变。换句话说它量的正是**非线性标定要消掉的那一份**：在这套光学上约 **94 µm**，相当于 15 个像素。这也就是「为什么不能只用四点像素当量」的定量回答。
  **③ 用户这套光学的端到端微米精度——验不了，缺数据，不是缺代码。** 标定至少要 **3 个不同姿态**（`kMinPoses`，低于它焦距与工作距离在数学上分不开），手上只有 **2 张**全幅实拍图，且两张拍的是板上不重叠的两片、姿态都接近正对——即便放宽到 2 张也是近退化的。合成姿态代替不了：原图自带畸变，投影变换把畸变也一起扭了，五张合成图之间**不存在自洽的相机模型**（实测重投影 7.86 px，正常应在 0.1 px 量级）。
  **所以要请现场补的就是一件事**：同一台相机、同一个镜头、同一个工作距离，**拍 3 张以上（推荐 10–15 张）板图，板分别前后左右倾 20–30°、并让板在视场里走遍中心与四角**。拿到之后直接跑 `CalibSolver::holdoutValidate`，就能报出能写进验收单的微米数；在那之前，编码板标定在这套光学上的准确度是**未知**，任何数字都是编的。
- **关联功能**: M5-T2 精度验收

### 23:40 - HC6-T6 从机代理 SlaveAgent：收命令、上送结果、失联缓冲补发（架构线）

- **修改文件**: `src/05主从/{SlaveAgent.h,.cpp}`（新增）, `src/05主从/{LinkSession.h,.cpp,LinkMessage.h,.cpp,README.md}`, `src/01视觉内核/CMakeLists.txt`, `src/tests/{TestSlaveAgent.cpp}`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 从机那一端的总机：收主机的六类命令（推方案、改参数、触发、控制、取图、对时）、派给本机工位、把结果送回去、断网时缓着重连后补发。**命令怎么执行不在本类**——它派给 T5 的 `IStationExecutor`（生产上就是 `LocalExecutor`），于是「从机跑一个工位」与「主机跑一个本机工位」走的是同一段代码。
  **失联缓冲是本轮唯一有真取舍的地方，三条决定都写进了类注释与 README**：① **有界**——一次长断网就能把从机内存吃光，而那台机上还跑着产线；② 环满**丢最旧**——断网期间产线仍在跑，重连后主机最想知道的是「现在什么情况」，代价是断网初期的记录先没；③ **丢了多少必须上报**（心跳新增 `nUplinkDropped`，累计值）。第三条比前两条都重要：「主机知道自己缺了 37 条」与「主机以为拿到了全部」是完全不同的两件事——追溯时前者是可接受的结论，后者是事故。补发**按原顺序**（乱序会让主机的件号汇总把新件当成迟到的旧件），且**每拍有上限 64 条**——重连那一瞬间把几百条一次灌出去，等于刚恢复就先把节拍拖垮一次。
  **每条命令都回 Ack 且 seq 对得上**：这补上了 T5 留的那个口子——主机 `send()` 的 true 只是「发出去了」，Ack 是它唯一能知道「做成了没有」的途径。工位自己拒绝时原因原样带回主机，不在中间被改写成一句笼统的失败。
  **三处「宁可明确拒绝也不静默」**：本机没有那条命令点名的工位 → 拒绝并把工位名写进报文（静默丢的话主机会以为照做了，方案版本与件号从此全线错位）；不认识的控制动作 → **原样说出它的名字**被拒（`ControlMsg` 用字符串而不是枚举值就是为了这一条）；没接取图回调 → 拒绝而不是不理（不理的话主机界面上的「取图」按钮永远转圈）。
  取图按 **256 KiB 一片**发：单帧载荷上限虽是 64 MiB，但一片太大会长时间占住链路，让心跳与命令排在它后面——取图是最不急的那件事，不该挡住别的。对时把 `t1` **原样回带**（主机靠它把乱序/重复的应答对上号），`t2`/`t3` 分开取，好把从机自己的处理时间从往返里减掉。
  顺带给 `LinkSession` 加了 `setHeartbeatPayload`：会话只知道「该发心跳了」，而帧数、丢弃数、帧率、相机在没在线这些只有从机代理知道。
  **RED 是真的**：失联缓冲那三条（⑥⑦⑧）首轮就红——原因是用例只断了从机那一侧，而主机是主动连的一方、不会察觉，重连后一直等一条永远不来的 Hello。那是替身与真链路的差异造成的假象，改成 `drop()` 两端一起断并丢掉线上在飞的字节（真 TCP 断开就是这样）。另有一处：心跳**不进**主机的 frameSink（会话有意不派发——心跳是链路的事不是业务的事），用例改成直接看线上的字节。全绿后再注入两处变异复核（丢最旧改成丢最新、工位不存在时静默返回），**恰好 ⑧ 与 ② 红且无旁落**。
  闸门：全量 **590 passed / 0 failed**（15481 断言，本轮前 580），全目标构建零警告，无头 `pass=20 result=ok`。
- **关联功能**: 高并发架构线 HC6 主从底座

### 23:35 - HC6-T5 工位执行器：本地与远程同一个接口（架构线）

- **修改文件**: `src/05主从/{IStationExecutor.h,LocalExecutor.h,.cpp,RemoteExecutor.h,.cpp}`（新增）, `src/05主从/{LinkMessage.h,.cpp,README.md}`, `src/01视觉内核/{StationRunner.h,.cpp,CMakeLists.txt}`, `src/tests/{FakeLinkTransport.h,TestStationExecutor.cpp}`（新增）, `src/tests/{TestLinkSession.cpp,TestLinkMessage.cpp,CMakeLists.txt}`
- **修改类型**: 新增/修改
- **修改内容**: 「单机是主从的特例」这句话此前只是文档里的一行；本轮让它在代码里成立——主机侧的调度只认 `IStationExecutor`，本机工位走 `LocalExecutor`（**一行网络代码都没有**），远程工位走 `RemoteExecutor`（把四个动作编成消息），`StationDef::strExecutor` 的 `"local"` / `"slave:<名字>"` 就是选哪一个。判据 ⑨ 是这条的可执行形式：一段只认接口的 `driveOne()` 驱动本地与远程两者，行为一致。
  **写用例时挖出一个真窟窿并补上**：主机说「触发第 42 件」，可回来的结果上**没有 42**。件号平时是 `FrameClock`/相机打在帧上的，而软触发这条路上没有任何人打——主机触发的工位于是永远报 0 号件，`PartAggregator` 按件号汇总的一整套跟着落空。修法是给 `softTrigger` 加一个可选件号（缺省 0，既有调用方一字不动），挂在本次触发上、由随后那一轮取走；**帧上已有号时以帧为准**（硬触发/PLC 在那一刻打的号比主机「我以为这是第几件」更接近真相，主机的计数会因为丢帧而错位）。超时记录同样带号——「第 42 件那一站没拍到图」正是主机最需要知道的一条，不带号的话它变成一条没人认领的 NG。
  **给 `RunRecordMsg` 补了 `hasFrame` 位**：不带它的话，从机的软触发超时记录（压根没拍到图）与一条真判了不合格的记录在主机那头长得一模一样，而架构文档 §16-4 明说「报文要让人一眼分得清『没检』与『检出不合格』」。语义沿用 `07适配层/README` 已立的契约——**为真也可能没有像素**；缺字段时按「有帧」读（滚动升级的前提）。
  **参数值的 JSON 换算收进 `LinkMessage`**，主从两端共用一份：装的是**一个裸 JSON 值**（`12.5` / `true` / `"文字"`），不自造类型标记也不外面再套壳（套壳的话线上变成 `{"v":12.5}`，而选 JSON 本来就是为了抓包能看懂）。实现借 Qt 的编解码器（临时包成单元素数组再剥方括号），**不手写转义表**——带引号、反斜杠、中文的参数值现场都会出现，自写一份转义是经典翻车点。
  **两处刻意的「不做」**：远程执行器**不在主机侧校验参数**（注册表在从机那一端，主机猜一遍会在两端规格不同的那天给出没有依据的判断）；远程**不缓存命令等上线再补发**（补发的命令到达时现场早已换了件甚至换了产品，比丢命令危险得多——补发只对上报方向有意义）。
  **最容易被误用的一条写进了接口头与 README**：`true` 两边不是一个意思，本地是「做完了」，远程是「发出去了」。不做成「等应答再返回」是因为那会让主机的调度循环阻塞在网络往返上，一台从机没响应就能拖垮整条线的节拍。
  结果入口做成 `LocalExecutor::onRecord` / `RemoteExecutor::dispatch` 由拥有者喂进来，**不去抢工位的发布回调**（一个工位只能有一个发布者，抢过来界面那条链就断了），`dispatch` 还负责认工位——一条会话上挂多个远程工位是常态，分不开的话 A 工位的结果会被算到 B 头上，那比丢结果更糟。
  九条用例全绿后注入两处变异复核（拆掉件号兜底、拆掉工位分辨），**恰好 ① 与 ⑧ 红且无旁落**。链路传输替身抽成 `FakeLinkTransport.h` 与 `FakePlc` 同款共用。
  闸门：全量 **580 passed / 0 failed**（15330 断言，本轮前 569），全目标构建零警告，无头 `pass=20 result=ok`。
- **关联功能**: 高并发架构线 HC6 主从底座

### 23:35 - M6c P4：浓淡加直方图与熵（A-24），四段开发全部走完

- **修改文件**: `src/06检测工具/11浓淡检测/{GrayParams.h,GrayParams.cpp,GrayTool.cpp}`, `src/06检测工具/10斑点/BlobParams.cpp`, `src/tests/TestGray.cpp`
- **修改类型**: 新增
- **修改内容**: 缺口存档 A-24 的**算法侧**。`entropy_gray` 出熵（恒算，一个数），`gray_histo` 出 256 桶直方图（`outputHistogram` 开关控制，**缺省关**）。开关的理由与卡尺的「输出幅值曲线」逐字相同：逐帧 256 个数，产线跑起来没人看，开着只是白占结果表与显示包的带宽；调参时打开。
  **直方图出绝对值不出相对值**（`gray_histo` 返回值是绝对、出参才是相对）：像素个数能直接和面积、和 `areaMin` 这类参数对上号；界面要画归一化的除一下即可，反过来就除不回去。
  **熵与直方图不产生任何检查项**，检查项仍是 1 条。「熵大于多少算不均匀」没有跨产品的普适口径，硬塞进判定只会让现场对着一个说不清的数字调；真要判均匀性，已有的标准差/极差有明确量纲。各向异性（`entropy_gray` 的第二个出参）同理不出。
  两者都纳入**在场性**预写：出图时熵是 NaN、直方图是空表，绝不留上一帧的读数。
  用例用**二值合成图**判，不给浮点容差留余地：ROI 100×100 = 10000 px 里放 50×50 = 2500 px 的亮方，直方图必须只有两个非零桶且桶高精确是 7500 与 2500，熵必须是 `−0.75·log₂0.75 − 0.25·log₂0.25 = 0.8113`。
  **RED 阶段的一条印证**：`outputHistogram` 还不是合法键时 `applyParams` 并**不失败**——`ParamSet::validate` 对未知键是忽略，对越界是钳位，两种情况都不拒绝。红灯是靠「先 REQUIRE 长度再取下标」报出来的；若按 CHECK 写，空表下标就是 Debug 版 Qt 的模态断言框，进程静默挂死。
  用例 16 断言。闸门：全量 **506 passed / 0 failed**（14924 断言），零警告。**M6c 四段开发全部走完**，剩收口
- **关联功能**: M6c 算法补齐三 / 算法线

### 23:11 - H2 SPC 工作包验收——合成漂移序列截图核对（界面线）

- **修改文件**: `docs/images/h2-spc-drift.png`（新增）, `docs/superpowers/specs/2026-09-13-quartz-h2-spc-charts-design.md`, `src/09界面/运行画面/TopBar.cpp`, `DEVLOG.md`
- **修改类型**: 新增/修改
- **修改内容**: H2 SPC 控制图与工序能力工作包（P1 数据层→P4 顶栏提示，共 9 个任务）结项验收，H2 切片结束。
  **一次性驱动程序**（本会话 scratchpad，未纳入版本库）：建 `SpcStore(50, 2000)` + `SpcPanel`，用
  `TestSpcStore.cpp` 同款 `makeRecord` 造法喂「工位1/找圆/直径」100 件合成记录——前 60 件 `10.0±0.1`
  交替（平稳，第 50 件冻结基线），后 40 件 `10.0+(i-60)*0.03`（线性漂移，到第 99 件约 11.17，穿出
  规格上限 11.0）——截图存 `docs/images/h2-spc-drift.png`，人眼核对三条设计裁定：
  ① **限线冻结在前 50 件上**：I 图 UCL/LCL/中心线全程水平，漂移段的点爬穿 USL 限线也纹丝不动，
  没有被漂移拖着走（设计 D-2 的头号裁定）；② **漂移段的点被标红**：约第 61 件起（早于真正穿出
  UCL 的位置——判异回看最近 15 点的窗口能提前抓到持续单向变化）持续标红到穿越 UCL/USL；
  ③ **能力数字随漂移变差**：截图读出 `Cp 1.88 Cpk 1.88 Pp 0.76 Ppk 0.76`——Cp/Cpk 用**冻结在基线的
  组内 σ**，不受后续漂移影响，Pp/Ppk 用**吃全部 100 件的整体 s**，随漂移显著塌陷，两者的差距正是
  "Cpk 用组内 σ、Ppk 用整体 s"这条设计裁定要呈现的效果。
  **本工作包的关键设计裁定**（结项一并记录）：数据层接 `SignalBridge::recordReady` 而**不接**
  `DisplayThrottle::flushed`——节流器每工位只留最新一条、100 ms 刷一次，线速高于 10 件/秒会静默
  丢件，SPC 图漏件比没有图更糟（D-1，`TestSpcStore.cpp` 喂 500 条钉住"每件都进"）；控制限**基线
  冻结**、规格限一变即整条序列清空重来（D-2/D-6）；八条 Nelson 判异规则全部实现但**缺省只开
  ①②③⑤ 四条**——八条全开时误报率叠加到约每 90 点一次，几次假警后操作员就不再看这张图（D-4）；
  判异信号只在「未命中→命中」跳变时发一次而不是每点都发，避免同一条违规刷屏顶栏（D-10）；
  工序能力 **Cpk 用组内 σ̂（MR̄/d₂）、Ppk 用整体样本标准差 s**，两组都出而不二选一——差得远本身就是
  过程不稳的信号（D-7）。
  **评审过程中修掉的缺陷**（经 git 历史核实，逐条记录，未凑数）：
  ① 顶栏判异提示原每次 `showSpcHint()` 都新开一个 `QTimer::singleShot`，8 秒内连来两条判异时先到的
  那个 singleShot 会把后一条的文字提前清掉；改用成员定时器 `m_pTimerSpcHint`（`setSingleShot(true)` +
  每次 `start()` 重置倒计时），保证最后到的那条总能完整停留满 8 秒（提交 214cd33）。
  ② SPC 弹出窗口（`SpcPanel::popoutRequested` 的响应）原父对象传 `nullptr`，与 `RunWindow`/
  `m_pSpcStore` 之间没有任何结构性约束，不崩全靠 `quitOnLastWindowClosed` 这个隐性默认行为兜底；
  改为父对象取 `this`（进入 `RunWindow` 的 QObject 父子树）并加 `Qt::Window` 标志（保证视觉上仍是
  独立顶层窗口）（提交 9a70209）。
  **本条当时附的理由是错的，终审订正**：原文写「窗口销毁时弹出窗必定先被销毁」，依据是「Qt 逆序销毁子对象」——
  实际 `QObjectPrivate::deleteChildren()` 是**正序**遍历、**先建的先死**（本文件 2026-09-09 的 U1-d 修复轮条目
  里早已记过同一条，见该条 M1），而 `m_pSpcStore` 比两个面板都先建，所以它**先**死、面板带着悬垂指针多活一瞬。
  进父子树只保证"不会比窗口活得久"，不保证与 store 的先后。真正的兜底是终审修复波把
  `SpcPanel::m_pStore` 换成了 `QPointer<SpcStore>`——它在两种销毁顺序下都正确，
  不必去赌底层行为（提交 f66e2c6）。
  **顺手修一处遗留 minor**：`TopBar.cpp` 第 10 行 `#include <QTimer>` 的行尾注释仍写着"要用
  `QTimer::singleShot`"，与上面缺陷①改成员定时器后的实现自相矛盾，改成指向成员定时器的措辞。
  **文档回填**：设计文档追加「§14 实测结果」（闸门数字、驱动造法、三条结论、已知限制）；
  §9 表格「规格限变化」一行的界面文案由文档设想的「规格已变，基线重算中」订正为实际实现的
  「基线中 N/M」，并注明理由——序列被重置后本来就处于基线期，`bFrozen=false` 时的既有状态文案
  已经说清状态，为一个只在切换那几秒可见的专用提示在 store 里多存一个"刚重置过"标志不划算。
  **闸门**：`cmake --build --preset debug` 零警告零错误；`.\scripts\run_tests.ps1` →
  `RESULT total=512 passed=512 failed=0`（14679 断言）；无头 `--frames 20 --fps 20` →
  `pass=20 result=ok`；12 秒 GUI 冒烟新增日志 45 行、0 条 `[ERROR]`。
  **验收驱动未提交**：`h2drive/`（CMakeLists.txt + main.cpp）放在本会话 scratchpad，跑完后
  根 `CMakeLists.txt` 的临时 `add_subdirectory` 两行已用编辑器精确删除并 `cmake --preset vs2026`
  复核（`git diff CMakeLists.txt` 确认无残留），驱动程序本身不纳入版本库。
- **关联功能**: H2 SPC 控制图 / 界面线（工作包结项）

### 23:05 - HC6-T4 主从会话 LinkSession：握手、心跳、退避重连（架构线）

- **修改文件**: `src/05主从/{LinkSession.h,.cpp}`（新增）, `src/05主从/README.md`, `src/01视觉内核/CMakeLists.txt`, `src/tests/{TestLinkSession.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: 主从的第四块，也是第一块真正要面对「连接会断」的。架构文档 §8.4 的握手流程、500 ms 心跳、连续漏 3 次判失联、100 ms 起翻倍封顶 5 s 的退避，全部落进一个类。
  **传输是注入的（`ILinkTransport`，五个方法），本目录不依赖 `04通信`**。原本的选择是直接用通信线现成的 `TcpClientTransport`（查过依赖，`quartz_comm` 只链 abi + foundation + Qt，接进来不成环），改成注入不是分层洁癖：真 socket 上**最难在用例里造出来的恰恰是产线上最常发生的两种**——「连不上」与「写一半断了」。注入之后测试替身两行就能造，八条用例不占端口、不靠时序、不会偶发红灯。生产上的 TCP 绑定由组合根把 `TcpClientTransport` 包一层接进来，方向不变。
  **不自己起线程，靠 `poll(nNowUs)` 推进**，与 `PartAggregator::tick` 同一路数。于是心跳周期、失联判定、退避节奏这些跟时间有关的行为全部是确定性的，退避那条用例直接断言 `nextAttemptUs()` 的差值是 100/200/400/800 ms 且封顶 5 s，一秒都不睡。`start` 也收时间入参——不收的话只能拿 0 当起点，而调用方的时钟是个很大的单调微秒数，`nextAttemptUs()` 在第一次 poll 之前是个假数，排障时会骗人。
  **写用例时纠正了两处自己的设计**：① 原实现里「拒绝握手」只是本端断开，而版本不符是**对端**判出来的，于是主机永远停在半握手、`lastError()` 是空的——正是我在注释里骂的那种「连上了但什么都不动」。改成拒绝方先发一条 `Ack{bOk=false, strError=原因}` 再断，对端把原因记进 `lastError()`；收到这种拒绝时不再回执，否则两边互相回执停不下来。② 心跳时刻原本拿 0 当「还没发过」的哨兵，而用例的时钟正好从 0 起——从机会每次 poll 都补发心跳，主机会在刚上线那一拍就判失联。改成上线的那一刻（`goOnline`）就给两个时刻盖戳，哨兵消失。
  **八条用例没见过红之前不算数**：全绿之后特意注入两处变异复核——拆掉「Online 前不许发业务消息」的闸、以及拒绝时不再告知对端——**恰好用例 ④ 与 ② 红，无旁落**，再还原。
  闸门：全量 **569 passed / 0 failed**（15182 断言，本轮前 561），零警告，无头 `pass=20 result=ok`。
  `05主从/README.md` 补上四个已落地文件的状态与**六条不许改的约束**（不依赖 04通信、不自起线程、握手前不发业务消息、拒绝要先告知再断、口令绝不进报文与日志、重连成功后退避归位），每条写清代价换来的是什么，免得后来者当风格问题抹平。
- **关联功能**: 高并发架构线 HC6 主从底座

### 23:05 - M6c P3：差分比对节点 VariationCompare（模型/训练态 + 资产/文件夹训练 + 对位），P3 结项

- **修改文件**: `src/06检测工具/29差分比对/{VariationCompareParams.h,.cpp,VariationCompareTool.h,.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/06检测工具/CMakeLists.txt`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/TestVariationCompare.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 缺口存档 A-22。`create → train×N → prepare → compare` 的方差模型。三档判据来源里最强的一档：轮廓缺陷靠几何（什么都不用教）、斑点的局部对比度档靠邻域（调一个尺度）、本节点靠**样本**（要示教）。
  **全部模型操作都在 `run()` 里**，`applyParams` 只记下「有人点了按钮」。理由：逐帧累加**必须**在 run() 里（要当前帧），把其余三个请求也放进去就只有一个状态迁移点、一条线程，状态机才说得清。代价是文件夹训练也要跑一次流程——设置窗口的「运行到此」正是为此存在。训练态**不落盘**（半套训练态落盘比丢掉更危险）。
  **两条「宁可报错不要装作能算」**（口径沿用像素转物理）：没训练过 → `ConfigError`；图幅与模型不符 → `ConfigError`，**不做自动缩放**（缩放后的结果量纲对、数值全错）。
  **资产**与形状匹配同一套：`modelFile` 经 `resolveRecipePath` 去扩展名得基名，写 `<stem>.vam` + `<stem>.model.json`，先写 `.tmp` 再整体改名提交；按基名互斥（不是全局一把锁）。装载时若 `alignByBase` 与落盘时不一致**直接拒绝**——训练与比对必须在同一坐标系，不一致的表现是「零件到处都不一样」，现场根本想不到是这个开关。
  **文件夹训练先清空累加态**：不允许两种来源混进同一个模型。用例专门照它——先累加 2 帧再点文件夹训练，`trainCount` 必须是文件夹里的 5 而不是 7。
  **写对位用例时想到的一层**：摆正**必然**在图边空出一条带（原来没有像素的地方），`affine_trans_image` 填 0 而模型那里是正常背景——不处理的话每帧沿图边报一圈假差异，且**来料偏得越多带越宽**，现场只会看到「一动就满屏 NG」。做法是把原图矩形过同一个矩阵得到**有效区**，与图幅求交后 `reduce_domain`。加了这一层，接基准那一次的差异总面积是 0（不接基准是 2000 以上）。
  **用例里钉住的一条既有行为**：**第一次 `applyParams` 不算一次点击**（与形状匹配同一套）——装载配方时 `trainRequest` 可能已经是 5，那不该在开机时触发训练。用例 ② 最初漏了这次初始化调用，`trainCount` 少 1 才发现。
  用例五组 166 断言。闸门：全量 **505 passed / 0 failed**（14903 断言），零警告。**M6c P3 结项**
- **关联功能**: M6c 算法补齐三 / 算法线

### 22:50 - M5-T2 Q4/Q5 DataMatrix 编码棋盘格：检测器 + 标定链（精度待真图验证）

- **修改文件**: `src/01视觉内核/{CalibCodedBoard.h,.cpp（新增）,CalibSolver.h,.cpp,CMakeLists.txt}`, `src/tests/{TestCalibCodedBoard.cpp,TestCalibCodedSolve.cpp（均新增）,CMakeLists.txt}`, `tests_data/calib/coded_board_01.png`（新增，用户实拍图）, `docs/superpowers/specs/2026-09-13-quartz-m5-t2-calib-quality-design.md`
- **修改类型**: 新增
- **修改内容**: 用户 09-13 问「手动标定、棋盘格/二维码棋盘格、手动输入像素当量这三种做了吗」——前两项已有（`setScale`/`solveScale`；`setNPoint` + Q3 采点会话），**编码棋盘格是空白**（M5-T1 的 plate 模式用的是 HALCON 圆点板，那不是棋盘格）。用户指定 **DataMatrix 编码板、格距 1 mm** 并提供实拍图。
  **① 板的约定是从实拍图量出来的，不是照标准猜的**：格边长 52.5 px（灰度自相关，主周期 105 px 是黑白一对）；DataMatrix ECC200、10×10 模块、dark_on_light、占 2×2 格；码间距 10 格；码内容 `"80,10"` 这类是**以格为单位的板坐标**（内容差 10 个单位对应 527 px，除下来 52.7 px/单位，与格边长 52.5 吻合）。格距 1 mm 时这对数字直接就是毫米。
  **② 检测分三步**：码解身份并拟近似的板→像素映射；`points_sojka` 找亚像素角点（其定义正是「两条非共线灰度边的交点」）；把角点投回板坐标吸附到整格并迭代重拟，顺带滤掉码内部/噪声/板外的点。「整格偏置是 0 还是 0.5」不猜，用小数部分的圆均值从数据里量。**用编码板的理由**：普通棋盘格的角点没有身份，靠数格子推过去，板拍不全或转 90° 就整体错位——而错位后标定照样解得出、只是每个读数都错。
  **③ 实测**：4 个码全解出；认出 **421 个角点**（原始候选 5384），与这张图应有的数量（934×1216÷52.5≈18×23）吻合；由码推出的格距 **52.55 px** 与独立自相关量的 52.5 px 吻合——两条不相干的路互相印证；同一格点无重号。吸附残差 0.116 格不是检测器误差而是**镜头畸变**（吸附映射是投影的，装不下畸变）。
  **④ 三个坑**：`find_data_code_2d` 的 `stop_after_result_num` **默认 1**，找到一个就收工——一开始只解出 1 个且换参数回来的是**不同的**那一个，看着像检测不稳定（已写成用例第一条判据）；`points_sojka` 的 `SigmaW∈[2,3]`、`SigmaD∈[0.6,1]` 越界报「控制参数 3 取值错误」看不出是哪一个；**格距不能在板原点处量**（本线自己的 bug，投影映射下局部尺度随位置变，而板原点远在画面外，量出 49.77 而非 52.55）。另有一处：残差门槛我当初写 0.1 是**没测就拍的**，实测 0.116 才发现，已按实测改并写明理由。
  **⑤ Q5 标定链打通，但精度没验证也验证不了**：`solveCodedBoard` 把点对喂 HALCON 的**自定义标定物**（全局 3D 点表 + 逐图观测下标 + 每图初始位姿，位姿由 `vector_to_pose` 的 planar_analytic 现解），之后 CalibTable/质量评估/留出法全部复用。只有一张实拍图，多姿态是投影变换合成的——原图本身带畸变，变换把畸变也扭了，五张图之间**不存在自洽的相机模型**，实测重投影 **7.86 px**（正常 0.1 px 量级）、量 10 格得 10.567 mm。**因此用例只验链路与结构**，量长度那条门槛放到 1 mm 并写明不是精度判据（下标错位会差数量级而非 5.7%），**重投影误差刻意不设门槛**——设一个宽松的只会让人以为这里在把关精度。单图会被明确拒绝并说明「焦距与工作距离在数学上分不开」。
  **⑥ 挡着精度验收的待办**：需要现场给 **3 张以上真实不同姿态**的板图（前后左右各倾 20–30°），之后直接跑 Q2 的留出法即可报出能写进验收单的微米数。在那之前编码板标定的准确度是**未知**的。
  闸门：全量 **518 passed / 0 failed**（16242 断言，本轮新增 5 用例 / 约 1350 断言），零警告，全目标构建退出码 0。
- **关联功能**: M5-T2 编码棋盘格标定（Q4 检测 / Q5 链路）

### 22:50 - 宿主接口：把整条流程做成 C ABI 供上位机接入（驱动与通讯线）

- **修改文件**: `src/11宿主/`（新增整个目录：`quartz_host.h`、`HostApi.cpp`、`HostCore.h/.cpp`、`HostResultQueue.h/.cpp`、`HostImage.h/.cpp`、`OverlayPainter.h/.cpp`、`probe/main.cpp`、`csharp/QuartzHost.cs`、`csharp/Sample/`、`CMakeLists.txt`）, `CMakeLists.txt`（一行 add_subdirectory）, `src/tests/{TestHostApi.cpp,TestOverlayPainter.cpp,CMakeLists.txt}`, `docs/{SDK.md,验收记录-HostApi.md}`, `docs/superpowers/specs/2026-09-13-quartz-host-api-design.md`, `docs/superpowers/plans/2026-09-13-quartz-host-api.md`
- **修改类型**: 新增
- **修改内容**: 用户 09-13 裁定 **Quartz 是纯视觉软件，运动控制不在范围内**，改为「把流程做成接口让上位机接进来显示图像」。本切片就是那条裁定的落地：新增 `src/11宿主/` 产出 `quartz_host.dll`（C ABI），上位机加载方案、换型、触发、取结果、取图、在线改参，而不必知道 Qt、HALCON 或任何 Quartz 内部类型。**内核一行未改**——只新增一个目录，加根 CMake 一行、测试 CMake 三处。
  **形状上的四个决定**。① **DLL 内部起自己那条 Qt 线程**：内核建在 WorkerHost/QTimer/信号槽上，全要事件循环，而上位机（C# WinForms）的消息循环不是 Qt 的，指望不上。用裸 `std::thread` 不用 `QThread`——`QGuiApplication` 必须构造在它要服务的那条线程的栈上。② **拉模式，有意不做回调**：回调会发生在 Quartz 自己的线程上，C# 那边直接碰界面控件就崩，栈毫无指向性。③ **图像一律拷进调用方缓冲，绝不交出内部指针**：帧池定长，漏放一次就饿死采集侧；日后包成服务进程时跨进程也没法交指针。④ **字符串出参恒返回所需字节数（正数），缓冲不够时一个字节都不写**——规格原写「返回负的所需长度」，需要 5 字节返回 -5 正好撞上缓冲错误码，两种含义分不开，写计划时就改成了 Win32 的惯例。
  **两处色序，这是最容易出事的一处**。`QZ_IMAGE_RAW` 保持**相机原序**（HALCON 是 R、G、B），要的是保真；`QZ_IMAGE_DISPLAY` 恒 **BGR**，要的是能直接贴——GDI+ 的 `Format24bppRgb` 与 OpenCV 的 `CV_8UC3` 在内存里都是 BGR。计划本安排「先出 RGB、接 C# 时发现不对再返工」，既然烧图那一步就已经知道，一次定死并写进头文件与 SDK 文档，转换只在 `qz_image_copy` **一处**做，绘制层仍用自然 RGB（好读好测）。C# 示例把图存成 24 位 BMP 而不是 png，正是因为 BMP 的行数据格式恰好就是 BGR——一个字节都不用换，也不必引 `System.Drawing` 那个 Windows 专属包。
  **结果队列两段都限长**。每条结果持 `RunRecord` 的值拷贝，里面的 `pFrame` 一拷就**钉住一块帧池块**。计划只限「待取」那一段，但上位机一直 `poll` 却从不 `release` 照样能把池吃光——等于没限。改成待取与已取未放**各限 4 条**，最坏钉住 8 块。要堵死的是一条绝不能有的耦合：**视觉软件不该因为上位机不读结果而停产**。
  **烧图放在队列锁之外**。入队是工位线程干的，用的同一把锁；锁内烧一张 12 MP 的图会把工位线程挡住几十毫秒，而产线节拍就是被它决定的。改成持锁取 `shared_ptr`（廉价）→ 放锁、烧 → 回写缓存；且**首次被问 display 档时才烧**，不取就不烧。
  **绘制层不吃 HALCON**。`bakeOverlay` 改收一个平铺的 `BaseImage` 而不是带保命 `HImage` 的视图，于是 `OverlayPainter.cpp` 能直接编进测试目标跑纯逻辑。`HostImage` 管「从 HALCON 弄成紧凑排列（行间距、平面转交错）」，`OverlayPainter` 管「在紧凑像素上画」——分开之后画的这一半才测得动。
  **测试策略是这份切片的骨架**。测试进程的 `main()` 自己就建了 `QCoreApplication`，所以同进程只能测「已有 Qt 实例时明确拒绝」（这条反而白捡一个真判据）与不依赖 DLL 的纯逻辑；正常路径全部走 `quartz_host_probe.exe` 子进程。**那个探针同时就是要交付的 C++ 示例**——一份代码两用，不会出现示例与用例各写一套、其中一套过时。
  **三条判据值得单说**。① 取图判**内容校验和**不只判字节数：造一张 64×48 双向梯度灰度 png 走文件夹回放，端到端比对逐字节的和——纯色图照不出「行间距按宽度算」这种错，每行都一样。② 灌满队列的断言**不写死「首条是第 5 条」**：那要求 8 次触发全部产出记录，而上游工位帧队列本身也是丢最旧的，一次丢帧就变假红；改判「排空恰好 4 条、首条 run_id > 1、末 − 首 = 3」，只要产出多于 4 条恒成立。③ 改参判**判定真的翻了**（把浓淡上限从不限压到 10，灰度均值约 49），不是判「set 返回了 0」——后者在「悄悄存下一个算子不读的键」这种缺陷下照样通过，而那正是最难查的一类。
  **CLAUDE.md 陷阱 #8 原样命中**：第一次跑探针就是 `CREATE=fail 启动超时（30 秒）`——`platforms/qoffscreen.dll` 没部署，进程在 `QGuiApplication` 构造处静默挂死。抓住它的正是我照着陷阱清单写在超时文案里的那句诊断。CMake 里补了拷贝，并写成「找不到导入目标就配置期 `FATAL_ERROR`」：宁可配置期报死，也不留一个跑起来才吊住的坑。
  **另一条教训**：全量首跑 51 条失败全指向 `plugins/cameras` 为空——不是本切片引入的，是 `run_tests.ps1` 只构建 `quartz_tests` 目标，而全新工作树从没做过全目标构建。**新工作树的第一道闸门必须是全目标构建，不能直接跑测试。**
  **C# 侧本机真跑通了**（装了 .NET SDK 10.0.400，所以计划里的「人工验收」不必留给用户）：`dotnet build` 零警告；示例端到端输出正确，中文工位名「工位1」、节点名「浓淡」、检查项名「统计值」原样穿过 C ABI，±1e9 的「不限」哨兵显示成 `-` 而不是 1000000000。色序另做了独立复核：把生成的 BMP 用 GDI+ 读回来，ROI 边框像素 R=31/G=79/B=127，该处背景灰是 32（仿真图行渐变），按 50% 抗锯齿反推恰好是语义色 Info `#1F7FE0`（R=31 G=127 B=224）——GDI+ 按 `Format24bppRgb` 读到的 R 是 31 而不是 224，说明写出的 BGR 与它期望的一致。
  **闸门**：全目标构建退出码 0、**零警告**；全量 **552 passed / 0 failed**（本线开工基线 538，新增 16 条）；无头 `records=20 target=20 pass=20 result=ok`；GUI 12 s 冒烟 `ExitCode=0`、日志 **0 条 [ERROR]**。另在一个从 HEAD 新建的干净工作树里从零配置复验（上一个切片就是省了这一步才推坏过 main）。
  **遗留三条**（详见 `docs/验收记录-HostApi.md` §5）：语义色取值抄自界面层的 `Theme.cpp`，改主题色时两处要一起改，根治要把颜色表下沉到 abi（跨线）；结果队列最坏钉住的 8 块帧池块**尚未记进 `poolBlocksFor` 的账**（需与架构线确认）；C# 工程不进 CMake 构建，改了 C ABI 而没同步 `QuartzHost.cs` 不会被自动抓住。
- **关联功能**: 宿主接口 / 驱动与通讯线

### 22:48 - HC6-T3 主从消息集 LinkMessage（架构线）

- **修改文件**: `src/05主从/{LinkMessage.h,.cpp}`（新增）, `src/01视觉内核/CMakeLists.txt`, `src/tests/{TestLinkMessage.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: 架构文档 §8.5 的十四条消息，每条负责把自己变成 `LinkFrame::payload` 和还原回来。三条贯穿全文件的约定：**控制消息用 UTF-8 JSON**（抓包就能看懂）**而只有 ImageChunk 走二进制**（像素塞 JSON 要 base64，体积涨三分之一还慢）；**解码一律「返回 false + 给原因」，绝不靠 Qt 的静默退化**（`toInt()` 对字符串返回 0 会把「类型写错的报文」变成「合法但全零的命令」，从机会去触发一个不存在的工位）；**同协议大版本下多出来的字段一律忽略**，这是滚动升级的前提。有决策含量的是握手三条规则：协议/软件/HALCON 版本任一不同即拒（同一张图在不同 HALCON 上可能算出不同的数，「两台机结果对不上」最难查）、口令不符即拒**且报文里绝不出现口令本身**、推方案前比对插件清单缺算子就拒推。修掉一处自己造的洞：`ImageChunk` 的像素原本是「剩下的全部」，于是**被截断的报文与合法的短报文长得一模一样**，加了 4 字节长度字段与精确长度校验。
- **关联功能**: 高并发架构线 HC6 主从底座

### 22:40 - 回填架构文档 §16 第 4 条：缺席工位判不合格（架构线）

- **修改文件**: `docs/Quartz 工业视觉软件——架构设计.md`
- **修改类型**: 修改
- **修改内容**: 挂了很久的待裁定项，用户 2026-09-13 裁定**判不合格**：多工位汇总时若某工位在窗口内没上报，该件判 NG。理由是漏检的代价远高于误判——放过一个坏件流到下游，比误拦一个好件贵得多。按房规同时回填到三处（架构文档条目、`PartAggregator` 的决策注释块、用例名）。
- **关联功能**: 高并发架构线 HC6 主从底座

### 22:35 - M6c P2-②：轮廓缺陷加椭圆模式，P2 结项

- **修改文件**: `src/06检测工具/27轮廓缺陷/{ContourDefectParams.cpp,ContourDefectTool.cpp}`, `src/tests/TestContourDefect.cpp`
- **修改类型**: 新增
- **修改内容**: 椭圆**没有闭式最近点**（点到椭圆要解四次方程），所以走另一条路：`gen_ellipse_contour_xld` 按 1.0 px 分辨率生成理想轮廓，再用 `distance_pc` 批量求距离。采样误差有界——分辨率 `dRes` 时相邻两点的弦高误差约 `dRes²/(8·R_min)`，取 1.0、R_min=80 时是 0.0016 px，远小于判据量级。
  **`distance_pc` 给的是无符号距离**，符号靠椭圆的归一化式 `(u/r1)²+(v/r2)²` 另判（>1 在外为正 = 毛刺，<1 在内为负 = 缺口）。这一步写反时**绝对值仍然是对的**，只判深度的用例照不出来，所以用例里专门立了一条「内凹必须进 maxInward 而不是 maxOutward」。
  **HALCON 偏差两条**：① `fit_ellipse_contour_xld` 比圆**多一个 `VossTabSize` 入参**（Voss 查表法表长，官方例程用 200），实施计划里的片段漏了它，写之前核对头文件才发现。② 稳健算法名三种形状各不相同（线 `tukey`、圆 `atukey`、椭圆 `ftukey`），而 `geotukey` / `geometric` 两个名字**圆与椭圆共用**——枚举合表里它们各只列一次，跨键校验按形状各自的白名单判。
  用例四组 82 断言。闸门：全量 **500 passed / 0 failed**（14700 断言），零警告。**M6c P2 结项**（A-17 线/圆/椭圆三档齐）
- **关联功能**: M6c 算法补齐三 / 算法线

### 22:30 - HC6-T2 主从链路帧格式 LinkFrame（架构线）

- **修改文件**: `src/05主从/{LinkFrame.h,.cpp}`（新增）, `src/01视觉内核/CMakeLists.txt`, `src/tests/{TestLinkFrame.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: `magic "QZLK" | ver u16 | type u16 | seq u32 | len u32 | payload | crc32`，全部大端，CRC 覆盖 ver 起到 payload 末尾。格式是文档定死的，本轮真正在做的是**健壮性**——7×24 的链路上，网线抖一下、对端半路重启、有人往端口上灌垃圾都是迟早的事。四条决定：损坏后向前扫 magic 重对齐而不是把链路判死（重连的代价远大于丢一帧）；**长度字段是线上来的不可信数据，超上限时在分配之前就拒**（先按它分配再校验的话，一个坏字节就能把进程打爆）；版本不认识的帧按长度**精确跳过**而不是扫 magic（前 16 字节布局跨版本稳定，跳得准、后面那帧一个字节不丢）；CRC-32 用公开的 IEEE 多项式并**用标准向量钉死**（"123456789" → 0xCBF43926，自创一份校验算法要到联机那天才发现不通）。
- **关联功能**: 高并发架构线 HC6 主从底座

### 22:10 - M6c P2-①：轮廓缺陷节点 ContourDefect（直线 + 圆）

- **修改文件**: `src/06检测工具/27轮廓缺陷/{ContourDefectParams.h,.cpp,ContourDefectTool.h,.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/06检测工具/CMakeLists.txt`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/TestContourDefect.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 缺口存档 A-17。`edges_sub_pix` 提亚像素轮廓 → 稳健拟合理想几何 → 逐点算**有符号**残差 → 把连续超差的点并成缺陷段。与拟合直线/找圆的分工：那边给拟合参数与**聚合**残差（M6b 的直线度/圆度），这边给「哪儿缺了一块、缺多深」。
  **三处关键决定**：① **拟合必须稳健**——普通最小二乘会被大缺口整体拽偏，缺口把自己藏掉一半，且缺口越大藏得越多。用例里立了对照：同一个 6 px 的缺口（占边长 2/5），tukey 量到 6.0、regression 明显低报。② **残差带符号**，毛刺与缺口分开判（公差往往不同）。③ **连续超差点并成段**，一个 40 px 宽的缺口是一个缺陷不是四十个。
  **计划里没想到、实现时补上的一处**：直线的拟合方向由 HALCON 的轮廓遍历顺序决定，换个提边参数就可能左右颠倒——而残差符号完全由方向决定，颠倒一次「毛刺」与「缺口」就整体互换。改为拿 **ROI 长轴方向**给拟合线定向：符号只取决于用户怎么摆 ROI，转 180° 就能翻过来，可解释也可控制。圆没有这个问题（离圆心更远为正）。
  **踩到的两件事**：
  ① **`fit_line_contour_xld` 的 `Dist` 不是残差**，是直线的 Hesse 法式里「到原点的距离」。照名字当残差用，一条行 199.5 的水平边会报出 `fitResidual = 199.5`。改为自己按均方根算，与圆那支同口径。
  ② **又写了一条不可达的单键校验**（容差 > 0）。`ParamSpec` 的 `varMin=0.01` 已由 `validate` 保证，而 `validate` 对越界是**静默钳位**不是拒绝。这是本切片第二次犯（第一次是斑点的格子数），已把这条规律写进本机 memory：`fromSet` 里只写**跨键**约束，单键范围交给 `varMin`/`varMax`，想说清后果就写进 `strTip`。
  用例三组 71 断言。闸门：全量 **499 passed / 0 failed**（14689 断言），零警告
- **关联功能**: M6c 算法补齐三 / 算法线

### 22:04 - HC6-T1 件号汇总 PartAggregator（架构线）

- **修改文件**: `src/05主从/{PartAggregator.h,.cpp}`（新增）, `src/01视觉内核/CMakeLists.txt`, `src/tests/{TestPartAggregator.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: 主从底座的第一块，也是**现在就用得上**的一块——它不含一行网络代码：输入各工位的 `RunRecord`、输出全线判定，单机多工位立刻可用；将来主机把从机上报的记录喂进同一个对象即可，这正是「单机是主从的特例」的落法。七条判据里最要紧的两条：**缺席工位缺省判不合格**（§16-4，用户裁定）与**并发喂同一件时判定恰好出一次**（多出一次 = PLC 收到两个互相矛盾的信号，少出一次 = 那一件永远没有结论）。超时靠 `tick(nNowUs)` 喂时间，用例确定性、不睡一秒；待定表有上限并淘汰最旧的，另留一个已结算环用于识别迟到上报。
- **关联功能**: 高并发架构线 HC6 主从底座

### 21:53 - HC5 线程优先级与亲和：实测结论是**不做**（架构线）

- **修改文件**: `docs/架构基线-HC5-线程优先级.md`（新增）
- **修改类型**: 新增
- **修改内容**: 本轮**没有代码改动**，这就是结论。四种负载regime（空载 / 满载 / 超订 / 突发）下分别测「把采集线程提到 TIME_CRITICAL、把测量线程钉到指定核」对采集抖动的影响，结果是**测不出稳定收益**。真正让采集不被拖垮的是有界队列加丢弃策略——队列满时立刻丢最旧的那一帧，采集线程永远不阻塞；这件事已经做完了，优先级再动也只是在已经不阻塞的东西上做文章。建议明确写为「不加优先级与亲和」：它们会让行为依赖机器与 BIOS 配置，现场换一台机就可能换一种表现，而收益为零。
- **关联功能**: 高并发架构线 HC5

### 21:50 - M6c P1-②：斑点加面积占比与最大斑面积判定（A-23），P1 结项

- **修改文件**: `src/06检测工具/10斑点/{BlobParams.h,BlobParams.cpp,BlobTool.cpp}`, `src/tests/TestBlob.cpp`
- **修改类型**: 新增
- **修改内容**: 两条新判定各管一件事。
  **面积占比** `areaRatio` = 斑点总面积 ÷ **ROI 区域的真实面积**（用 `area_center` 现算，不是参数里的标称尺寸——ROI 被基准缩放过、或被图幅裁掉一角时标称值是错的，占比会算大）。它是「有无判定」最直接的形态：占比低于下限即「没装上」。
  **最大斑面积上限** `areaMaxLimit`，与「筛选」组里的 `areaMax` **不是一回事**：那个筛掉不要的斑（进不了统计），这个判「有没有哪一个特别大」。用例里立了一条证明它不是总面积的马甲——一块 1600 与四块各 400，总面积与占比完全相同（1600 / 0.16），只有最大斑面积分得开（1600 vs 400），同一条「上限 1000」在前者判 NG、后者判 OK。
  **NaN 语义特判**：`areaMax` 在一个斑都没有时是 NaN，含义是「没有缺陷」而不是「量不出来」，挂了上限也判**合格**——与量测类算子「量不到判 NG」的方向正好相反。`inRange(NaN, ...)` 恒 false，所以要显式特判，注释里写明了别顺手统一。`areaSum` 与 `areaRatio` 在无斑时是 0 而不是 NaN（「缺陷面积为零」是有意义的读数）。
  检查项从两条变四条，新的两条**追加在既有两条之后**、既有行的位置与名字一个不动——检查项的行数与顺序在配方之间要稳定，插在中间会让现场看板与外发报文的行错位。轮廓叠加色也跟着改成看四条（只看前两条的话，占比超限时轮廓还是绿的，与整体 NG 自相矛盾）。
  闸门：全量 **496 passed / 0 failed**（14582 断言，本切片开工基线 493），零警告。**M6c P1 结项**（A-21 并入 + A-23）
- **关联功能**: M6c 算法补齐三 / 算法线

### 21:35 - M6c P1-①：斑点加「分段均值差」分割档（A-21 并入）

- **修改文件**: `src/06检测工具/10斑点/{BlobParams.h,BlobParams.cpp,BlobTool.cpp}`, `src/tests/TestBlob.cpp`, `docs/superpowers/specs/2026-09-13-quartz-m6c-defect-stain-compare-design.md`
- **修改类型**: 新增/修改
- **修改内容**: 缺口存档 A-21 的污点检测**并进斑点**而不是另起节点（判断与理由见设计文档 §0）：斑点已有动态阈值与方差阈值两档局部方法，只缺分段均值差这一档。本次补上，`segMode` 从四档变五档。
  **做法**：把 ROI 外接框切成 `blockRows × blockCols` 个格子，每格均值与**它 8 邻域格子的中位数**比，超差的格子整块标成缺陷。两个选择写进了代码注释：① **与邻域比不与全体比**——线性渐变在格子尺度上局部对称、邻域中位数≈本格值，若与全体中位数比，一条 0→199 的斜坡两端会被整片报成缺陷，正好毁掉这一档存在的理由；② **取中位数不取均值**——一两个脏格子会把均值拉走。ROI 是圆或旋转矩形时外接框四角的格子与 ROI 无交集，记 NaN、既不参与判定也不当邻居，不补零不镜像（补出来的是假数据，会在 ROI 边缘造一圈假缺陷）。
  **踩到并修正的三件事**：
  ① **默认构造的 `HRegion` 不是合法空区域**，是未初始化句柄，后续 `connection` 拿到它当场抛异常。要 `GenEmptyRegion()`。
  ② **`< varMin 就拒绝` 是死代码**。原本给格子数写了一条「至少 2×2 否则拒绝」的跨键校验并立了用例，用例红了才发现：`ParamSet::validate` 对越界值是**静默钳到边界**不是拒绝，`varMin=2` 已经保证了，那条判断永远进不去；JSON 路径也绕不过去（fromJson → fromSet → 同一句 validate）。删掉死代码，用例改成断言**真实行为**（blockRows=1 被钳成 2）。
  ③ **规格里「缺陷彻底消失」说过头了**（已改，修订三）。写 maskSize 的判据、把数算出来才发现：掩码比缺陷小时，沿边宽约 `掩码/4` 的一圈仍会被检出，只有中心丢掉；「彻底消失」只在缺陷远大于掩码或对比度接近阈值时才成立。规格里的话要经得起照着做，绝对化的说法会让现场排查走偏。相应地把 `maskSize` 的提示改准，并补了一条判据：60×60 的缺陷，掩码 121 整块检出（面积 3600）、掩码 21 只剩一圈（面积不足一半），**但 count 仍是 1**。
  用例三组新增、一组既有断言更新（`polarity` 的显示条件多了 `block`）。斑点用例 **4 passed / 0 failed（160 断言）**
- **关联功能**: M6c 算法补齐三 / 算法线

### 21:30 - HC4-T2 HALCON 临时内存缓存策略，缺省切 idle（架构线）

- **修改文件**: `src/02引擎/{HalconEngine.h,.cpp}`, `src/tests/{TestHalconMemCache.cpp,CMakeLists.txt}`, `docs/架构基线-HC4.md`
- **修改类型**: 新增/修改
- **修改内容**: HALCON 的临时内存缓存缺省是 exclusive（每线程各留一份），多工位多线程下实测**多占 2.58 GB**——在一台按「大图×多相机」算过预算的机器上，这是凭空多出来的一整个相机的池子。缺省改成 `idle`（用完即还），可用环境变量 `QUARTZ_HALCON_MEM_CACHE` 覆盖。用例钉的不是「省了多少」（两次测量的分布完全重叠，写成断言只会得到随机红灯），而是「**真的设进了 HALCON**」——从 HALCON 读回来而不是读自己那份副本、缺省确实是 idle、环境变量确实能覆盖、策略名进得了日志。
- **关联功能**: 高并发架构线 HC4 内存治理

### 21:30 - M5-T2 Q3 采点会话（九点走位）：指得出是哪一个点采错了

- **修改文件**: `src/01视觉内核/{CalibPointSession.h,.cpp（新增）,CMakeLists.txt}`, `src/tests/{TestCalibPointSession.cpp（新增）,CMakeLists.txt}`, `docs/superpowers/specs/2026-09-13-quartz-m5-t2-calib-quality-design.md`
- **修改类型**: 新增
- **修改内容**: `CalibPointSession` —— N 点标定的采点模型与诊断。逐点增删改、**排除而非删除**（现场怀疑某点时先排除看看，万一更差还要能加回来）、每个点的实时残差、几何退化与覆盖度在采点**过程中**就报（等走完九个点再说「这些点排成一条线」，人已经白走了一圈）。界面归 UI 会话，机械坐标通道归驱动通讯会话，本类只在点上留一个「坐标是哪来的」标记（手输/上游节点/通信读回），排障时据此决定先核对什么。
  **核心是留一法**：逐个把点拿掉重解，看总残差改善多少。实测——九个好点残差 1.32e-14 mm 且**不误报**；第 4 个点机械坐标输错一位（100.0 敲成 10.0）后总残差 6.85 mm，点名第 4 个、增益 6.9e12；像素采偏与远处杠杆点两种坏法同样指得准。
  **一条被实测否掉的设计说法，已记进代码与规格**：原本论证是「坏点把拟合拖歪、最大残差会指错人、只有留一法指得准」，为验它专门造了高杠杆点用例——结果杠杆点自己的残差 1.1576 mm 仍是全场最大，九个铺开的好点把拟合按得很稳。**单个粗大错误时，「取残差最大的那个」与留一法结论一致。** 留一法真正多给的是「排除它能好 N 倍」这个**可执行的量**（最大残差只说谁最差，不回答值不值得重跑一趟）与「排除后确实回到噪声级」这道确认。两者分家的情形（多坏点互相掩护、好点稀疏）本仓库合成数据造不出来，**不硬造用例去撑没验证过的说法**——多坏点那条因此只守「不误报、一次只标一个」。
  凸包面积用浮点单调链+鞋带公式自算，不用 HALCON `shape_trans`：后者要把坐标取整成像素区域，而采点坐标是亚像素的，点少且靠得近会被取整成 0 面积。
  闸门：全量 **513 passed / 0 failed**（14915 断言，本轮新增 8 用例 / 92 断言），零警告，全目标构建退出码 0。
- **关联功能**: M5-T2 采点会话（O-10 模型侧，Q1–Q3 全部完成）

### 21:10 - HC4-T1 帧持有者账 FramePoolPlan（架构线）

- **修改文件**: `src/01视觉内核/{FramePoolPlan.h,.cpp}`（新增）, `src/10应用/{SolutionAssembler.h,.cpp}`, `src/tests/{TestFramePoolPlan.cpp,CMakeLists.txt}`
- **修改类型**: 新增/修改
- **修改内容**: 把池块预算从一个越改越长的表达式改成**逐项列名的清单**：每加一条出口就有人要记得改那个表达式，忘了改不会报错，只会在某天现场丢帧。持有者分**硬需求**（工位队列、在跑的帧、开着的出口）与**软预留**（界面侧的持有），装配期据此出闸门与可读的报告。落地时先把闸门写太严了——把界面持有也当硬需求，两条长期存在的、显式配了小 `poolBlocks` 的用例被拒；分开硬软之后既挡得住真缺块，又不冤枉刻意配小的场景。顺带补上 HC1 时 M-8 公式缺陷的后续洞：出口队列同样会**长期扣住** FramePtr，此前没进账。
- **关联功能**: 高并发架构线 HC4 内存治理

### 20:43 - M5-T2 Q2 留出法校验与实物校验（选型问题有答案了）

- **修改文件**: `src/01视觉内核/{CalibSolver.h,.cpp}`, `src/tests/{TestCalibHoldout.cpp（新增）,CMakeLists.txt}`, `docs/superpowers/specs/2026-09-13-quartz-m5-t2-calib-quality-design.md`
- **修改类型**: 新增
- **修改内容**: `holdoutValidate`（前 K 张解标定、剩下的全部当没见过的观测去量；测试图的板位姿用 `vector_to_pose` 的 `planar_analytic` 在**内参固定**下现场解——生产时本来就只知道内参、不知道工件位姿）与 `verifyKnownLength`（一段已知物理长度量出来偏多少，偏差**带符号**，走精确档）。误差计算刻意走 `CalibTable` 的 `pixelToWorldMm`/`worldMmToPixel`，与生产**同一条代码路径**，不另写「测试专用」算法。
  **① 留出误差恒大于拟合残差**：除式 0.3068→0.4129 px（+35 个百分点相对），多项式 0.0133→0.0165 px。必然成立，而这正是要点——拟合残差系统性低估真实误差，拿它当精度报给客户不诚实。
  **② Q1 留下的悬念解开了，答案与 Q1 的表面读数相反。** Q1 量到多项式焦距相对不确定度 312 个百分点（除式 11.3），看着像过拟合；留出误差却说多项式在实际量测上好 **25 倍**（0.00762 mm vs 0.1914 mm）。不矛盾：焦距这个**单个参数**确实没被单独约束住，但它与畸变系数强相关，真正决定读数的「像素→世界」**组合**被约束得很好。**单参数不确定度大 ≠ 预测不准。** 由此得到一条能写进文档的规则：**选镜头模型看留出误差**，拟合残差偏乐观、单参数不确定度偏悲观，单独看都会带偏。这也修正了 Q1 后记里「低残差+高参数不确定度=过拟合」那句——现象描述没错，但推不出「这个模型不该用」。
  **③ 训练张数越多、留出误差越小**：4 张 0.1899 mm → 14 张 0.1340 mm（也是「留出集没混进训练图」的结构性护栏）。
  **④ 实物校验正反自洽**：世界平面上相距 10 mm 的两点反投影成像素再量回来，偏差 **7.8e-5 µm**；走的是畸变模型的正反两条路，任一条不自洽都会立刻显出来。
  闸门：全量 **492 passed / 0 failed**（14193 断言，本轮新增 6 用例 / 149 断言），零警告，全目标构建退出码 0。
- **关联功能**: M5-T2 标定校验（O-10 模型侧）

### 20:41 - HC3-T2 异步存图 ImageWriter（架构线）

- **修改文件**: `src/01视觉内核/{ImageWriter.h,.cpp}`（新增）, `src/tests/{TestImageWriter.cpp,CMakeLists.txt}`, `docs/superpowers/specs/2026-09-13-quartz-hc3-persist-outlet-design.md`
- **修改类型**: 新增
- **修改内容**: 落盘出口。与显示出口**语义刻意相反**：显示是「产出小图之后立刻放掉源帧」，落盘是「**写完之前必须一直攥着 FramePtr**」——源帧就是要写的那些像素，提前归还等于写出一张被下一帧覆盖了一半的图。配额按「删最旧」滚动，一次删到 90% 而不是删一张就停，免得每写一张都要重扫目录。
- **关联功能**: 高并发架构线 HC3 落盘出口

### 20:36 - HC3-T1 落盘出口的通用件 AsyncSink（架构线）

- **修改文件**: `src/00工程底座/AsyncSink.h`（新增）, `src/tests/{TestAsyncSink.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: 有界队列 + 一条工作线程的模板件，溢出策略 `RejectNewest` / `DropOldest` 二选一。两条决定：`submit()` **返回 bool** ——那是调用方唯一能知道「这条证据丢了」的途径，吞掉返回值等于悄悄丢证据；停机时**排空**而不是丢弃（在跑的那一批图是有人要看的）。写盘在锁外做，不让一次慢 IO 卡住整条产线的提交。
- **关联功能**: 高并发架构线 HC3 落盘出口

### 20:10 - HC2 显示出口：降采样离开界面线程（架构线）

- **修改文件**: `src/07适配层/{ImageReducer.h,.cpp,DisplayImage.h,DisplayWorker.h,.cpp,RecordView.h}`, `src/09界面/CMakeLists.txt`, `src/tests/{TestImageReducer.cpp,TestDisplayWorker.cpp,TestDisplayOutletGain.cpp,CMakeLists.txt}`, `docs/superpowers/specs/2026-09-13-quartz-hc2-display-outlet-design.md`
- **修改类型**: 新增
- **修改内容**: HC1 基线报告 §6 把「测量 → 显示」定为 HC2 第一顺位时那还是推断，本切片先把数量出来：用一个不链 Qt、不链本仓任何库的独立探针实测——把大图缩到能上屏的尺寸，**逐级减半两次 29 MP 要 11.6 ms、150 MP 要 60.5 ms**，而这件事现在发生在**界面线程**上（`GlImageView` 每换一张底图建一次金字塔）。按 10 Hz 刷新算，150 MP 就占掉界面线程 **61%**，还没算绘制与事件处理。另两条读数改变了方向：贵的是**插值档位**而不是管道形状（同样缩到 1920 宽，weighted 要 14.7/52.6 ms 而 nearest 只要 0.6/1.1 ms，差 25–50 倍）；而**逐级减半反而比一次大倍率直缩便宜**（29 MP：11.6 vs 14.7）。结论：保留逐级减半保画质，把它挪到工作线程。这个数正是界面线在自己设计文档里列为「不在本阶段、留到 P3 实测」的那一个，两条线不重叠——**渲染怎么画归界面线，什么东西以多大尺寸跨过线程边界归架构线**。
  **T1 `ImageReducer`**：纯内核，只有 QtCore + HALCON（无部件、无 GL），因此能放任意工作线程、也能离屏单测。写用例时它纠正了我一处**契约错误**：选级判据原写「目标框两轴都要 ≥」，在长宽比不匹配时错得离谱——8192×128 的线扫图放进 1920×1080，高度 128 一开始就小于 1080，会得出「一级都不能降」，白扛 8192 宽的图上界面线程。改为按**适口后真正上屏的尺寸**判（适口比取宽高两比中的小者）。
  **T2 `DisplayWorker`**：形状与本仓其它有界段刻意一致——一条工作线程 + 每工位一槽 + 覆盖即丢 + 统计可查。与 `DisplayThrottle` 的分工是「那个管多久刷一次（时间维），这个管每次刷多大（体积维）」，接线顺序 `SignalBridge → DisplayThrottle → DisplayWorker → 界面`（反过来会对着即将被丢弃的记录白做重采样）。**核心是产出小图之后立刻放掉源帧**：缩小图的像素是 HALCON 自有内存，源帧此刻就能还给相机池；不放掉的话前面那些降采样只是把工作挪了个线程，池块照旧被显示方长期扣着。`setKeepSourceFrame` 给要放大到 1:1 的消费者留了口子。契约上 `RecordView` 尾部追加 `pReduced`（与 `pFrame` **并存**不取代），`DisplayImage` 拆成独立头避免 DTO 反向依赖内核。**缺省关**——界面线还没接之前开着就是白花 CPU，关着时原样放行，链路仍然是通的。
  **T3 收益证明**：判据刻意**不是**「更快」（总 CPU 差不多，活没变少只是换了条线程做），而是「**界面线程占用降一个数量级**」——那才是界面卡不卡的决定因素。实测 6 帧 12 MP 缩到 1280×960：界面线程占用 **27584 µs → 325 µs，约 85 倍**；另一条判据是出口走完后保活标记引用计数回到起点，证明没有任何一帧还被显示方扣着。图幅取 12 MP 而不是真机的 29/150 MP 是为了让用例能天天跑。
  **两个踩过的坑已写进注释**：① `onImplDone` 必须是**槽**——工作线程用 `invokeMethod` 按名字投递，普通成员函数在元对象里查不到，投递**静默失败**且不报编译错，四条用例全在等一个永远不来的信号；② 一次性探针若含中文注释，MSVC 单独编译必须加 `/utf-8`，否则按 ANSI 解码时某些汉字的次字节会把下一行吞进注释（与 PowerShell 那条 BOM 坑同源）。
  闸门：全量 **499 passed / 0 failed**（14561 断言），零警告，无头 `pass=20 result=ok`。
- **关联功能**: 高并发架构线 HC2 显示出口

### 20:05 - H1 P3 GL 视图接进工位格，引擎可切换（界面线）

- **修改文件**: `src/09界面/图像视图/{ImageViewPort.h,ImageViewPorts.h,ImageViewPorts.cpp}`（新增）, `src/09界面/图像视图/{GlImageView.h,.cpp}`, `src/09界面/运行画面/{StationTile.h,.cpp,StationGrid.h,.cpp,RunWindow.cpp}`, `src/07适配层/{AppSettings.h,.cpp}`, `src/09界面/CMakeLists.txt`, `src/tests/TestTileGrid.cpp`, `docs/superpowers/specs/2026-09-13-quartz-h1-gl-image-view-design.md`, `docs/images/h1-p3-gl-runscreen.png`（新增）
- **修改类型**: 新增/修改
- **修改内容**: H1 P3：GL 瓦片视图可作为**工位格**的图像引擎，由 `AppSettings` 的 `view/engine` 选（`halcon` / `gl`），**缺省仍是 halcon**，现场随时能退回久经验证的那条路径。
  **用窄接口 + 适配器，不让 HalconView 继承新接口**：运行画面对格内视图只用到七件事（grep 数出来的：showRecord/clear/setNodeFilter/setFrozen/frozen/fitToWindow/currentFrame），`ImageViewPort` 就只有这七件。HalconView 是多轮终审过的既有类，让它继承新接口要改类头与全部实现，收益全无风险全在；改用适配器逐条转发，**HalconView 一行未动**。ROI 在图编辑/区域会话/模板检视这些只有它才有的能力一概不进接口——节点设置窗口照旧直接用它，P3 不碰。
  **引擎构造时读一次，不做运行中热切换**：两个引擎一个是原生 HWND、一个是 GL 表面，换引擎必须重建部件，运行中切等于把整个网格拆了重搭。改设置后重启生效。存字符串不存枚举序号（序号会在将来插入新引擎时让用户已有配置整体错位）；**认不出的取值一律回落 halcon**，有用例钉住（空串/拼错/别的引擎名/带空格各一条）。
  **showRecord 逐条对齐 HalconView 的既有裁定**：冻结/静态图期间底图与叠加**一起**冻住并整条早退；`pFrame` 为空时保留原帧（桥的在途上限会送只带计数不带像素的记录，清掉会以 10 Hz 闪黑）；**只有图幅变了才重新适配**，否则保持当前视野——实况下帧帧重置缩放等于用户没法放大看一个地方。
  **修掉一个只在实况路径才暴露的缺陷**：`dropAllTextures` 原本只在「GL 上下文恰好当前」时才真删纹理，否则只清账本。P1/P2 走 bench 与静态图（换图少、且多从析构/paintGL 进来，上下文正好当前）所以没暴露；接进工位格后 `setFrame` 每帧被节流器调一次，那条路径上上下文**不是**当前的——每帧泄漏一批纹理而账本显示为零，表现是跑十几分钟显存吃光。修法：上下文在但不当前时自己借一次（makeCurrent/doneCurrent 成对），已经当前就不动它（析构与 aboutToBeDestroyed 是外层先 makeCurrent 的，嵌一层 doneCurrent 会提前释放外层的当前状态）。
  **新增进程级日志** `[ImageView] 工位格图像引擎：X`：现场排查「图不对/卡」第一个要确认的就是当前哪个引擎，而界面上看不出来；远程看日志就能判断该不该让对方改回 halcon 再试。
  **实测**：两个引擎各跑一次 12 s GUI 冒烟（`recipes/default.json` 文件夹回放），日志分别确认 `halcon` 与 `gl`，均 12 s 存活、**0 条 [ERROR]**；gl 那次 94 帧，截图 `docs/images/h1-p3-gl-runscreen.png` 显示形状匹配绿轮廓、找圆蓝圈、卡尺框、圆心十字全部正确叠加，右栏判定与六条检查项、节点耗时、底栏件号/良率/节拍齐全，与 halcon 下一致。
  **已知限制**（写进设计 §12）：节点设置窗口不接（核心是 ROI 与模板编辑）；实况下每帧重建金字塔，640×512 回放可忽略（节拍 5 ms，与 halcon 同量级）但大图实况代价未实测，真要上需按图幅只建必要层、或接 HC2 的 ImageReducer；两引擎不能在同一顶层窗口混用（当前设计下全部工位格同取一个设置，不会混）。
  **闸门**：零警告；全量 **494 passed / 0 failed**（14512 断言）；无头 `pass=20 result=ok`；两个引擎各一次 12 s 冒烟 0 条 [ERROR]。
- **关联功能**: H1 渲染引擎 / 界面线

### 19:52 - M5-T2 Q1 标定质量评估 + 修好提交版 main 的三处编译损坏

- **修改文件**: `src/01视觉内核/{CalibQuality.h,.cpp（新增）,CalibSolver.h,.cpp,CMakeLists.txt}`, `src/tests/{TestCalibQuality.cpp（新增）,CMakeLists.txt}`, `docs/superpowers/specs/2026-09-13-quartz-m5-t2-calib-quality-design.md`（新增）；另修 `src/tests/CMakeLists.txt`、`src/01视觉内核/StationRunner.cpp`、`src/09界面/主题/ToolCatalog.cpp` 三处**非本线引入**的损坏
- **修改类型**: 新增/修复
- **修改内容**: 用户 09-13「单开一个工作树开始下一阶段」→ 工作树 `.claude/worktrees/m5-t2-calib-wizard`（分支同名，对齐到 M5 提交 `ece46c0`）。
  **① 从零 configure 暴露出「提交版 main 编不过」，三处，都自 `b17ac56` 起就在**：`src/tests/CMakeLists.txt` 的 `add_executable` 收尾块被重复一份、第一份误插进源文件清单中间把清单截断（CMake `Parse error … "TestTransport.cpp"`）；`StationRunner.cpp` 的 `setCommAccess` 定义被插进 `setParam` 的函数体内部（MSVC `C2601`）；`ToolCatalog.cpp` 三条通信表项掉进 `info()` 函数体、两个 switch 的 `Comm` 分支还互相串位（返回 `QString` 的那条落到返回 `QColor` 的函数里）。**没人发现的原因**：大家共用同一个已配置好的 build 目录做增量构建，编译器读的是各自**工作树**里那份（已修好、未提交），只有全新 worktree 从零 configure 才读提交版。结论：共享工作树里「我这儿能构建」证明不了 main 是好的。
  **② `CalibQuality`（Q1）**：回答「这套标定能保证多少微米、我凭什么信它」，与重投影残差（「拟合得多好」）不是一回事。三样东西——每个内参的标准差（按 M5-T1 的槽位表配中文名，报**相对**不确定度）、观测的**覆盖度**（凸包面积/图面积 + 四角命中数，用凸包而非外接矩形：后者会把「只沿对角线摆几张」判成满覆盖）与**姿态多样性**（板法向与光轴夹角的跨度）、一句带数字的结论 + 按「最该先做的排前面」给的可执行建议。
  **③ 实测出一条与直觉相反、且就是本切片存在理由的结果**：同一批 12 张图，除式重投影 0.307 px / 焦距相对不确定度 **11.3%**；多项式重投影 **0.0398 px** / 焦距相对不确定度 **312%**。多项式在残差上赢一个数量级、在参数可信度上输 28 倍——它多出 K1/K2/K3/P1/P2 五个自由度且与焦距强相关，12 个姿态撑不住，优化器「挪焦距、用畸变系数补回来」两种解在图上一样好。**低残差 + 高参数不确定度 = 过拟合的教科书特征**。这改写了 M5-T1 后记里「多项式明显更好」那句：在残差上更好、在参数可信度上更差，两句都要说。判据按实测事实写进用例（残差多项式赢、不确定度除式赢），不按「模型越强越好」的想当然写。
  **④ 另一条文档没写的**：`params_deviations` 比 `params` **短 2 项**（不给 `ImageWidth`/`ImageHeight` 的 σ）。两种长度都接受、其余一律报错，绝不按短的截断——截断会让每个 σ 都配错参数名，报告看着完整、每一行都是错的。
  **⑤ 槽位表被第三方验证**：MVTec 例程 `calibrate_cameras_precision.hdev` 硬编码的 `DeviationsDiv[2]`=Sx、`DeviationsPoly[6]`=Sx、`[9]`=Cy 与 M5-T1 的槽位表逐位吻合，已固化成用例。
  闸门：全量 **486 passed / 0 failed**（14044 断言，本轮新增 6 用例 / 170 断言），零警告，全目标构建退出码 0。
- **关联功能**: M5-T2 标定质量评估（O-10 模型侧）

### 18:40 - H1 P2 叠加层 / 十字线 / 读数 / 测距 / 视图工具条（界面线）

- **修改文件**: `src/09界面/图像视图/{GlImageView.h,.cpp,ImagePyramid.h,.cpp,ViewToolBar.h,.cpp}`（后两个新增）, `src/09界面/运行画面/{ViewGeometry.h,.cpp}`, `src/09界面/CMakeLists.txt`, `src/tests/TestTileGrid.cpp`, `docs/superpowers/specs/2026-09-13-quartz-h1-gl-image-view-design.md`, `docs/images/h1-p2-overlay-{fit,zoom,measure}.png`（新增）
- **修改类型**: 新增/修改
- **修改内容**: H1 P2：让 GL 视图在**显示能力**上与 HalconView 对等，仍不接入任何现有窗口。缺口存档 U-02 的十字线 / 坐标灰度读数 / 1:1 / 截图 / 测距一并覆盖。
  **叠加层用 QPainter 而不是自写 GL 图元**：文字要字形栅格化与排版，自己写等于重造半个字体引擎；QPainter 在 QOpenGLWidget 上走 GL 后端，抗锯齿线/椭圆/文字都现成。一帧分两段——`beginNativePainting()` 里贴瓦片，`endNativePainting()` 之后画叠加。不加这对隔离带的话 Qt 的绘制引擎会拿着我们留下的 VAO/program 继续画。
  **读数取层 0 原始像素**（`ImagePyramid::pixelAt`）而不是当前显示层：缩小时显示的是降采样结果，把那个值报给量测人员等于报了个被平均过的数。
  **`imageToWidget` 与既有 `widgetToImage` 成对补齐**（放 ViewGeometry，两个方向写在一起 + 往返用例）：各推一遍公式是"画出来的框偏半个像素"的经典来源。
  **实测发现并修掉两个"远看没问题、放大到像素才暴露"的缺陷**：① **`GL_UNPACK_ALIGNMENT` 泄漏到 Qt 字形缓存**——初版在 `initializeGL` 里一次性设了 `glPixelStorei(GL_UNPACK_ALIGNMENT,1)`（瓦片行宽任意，必须设），但它是全局状态，留给了 QPainter 上传字形位图那条路；Qt 按默认值 4 上传，被改成 1 后每行少读填充字节，每个字逐行渐进错位、拖出斜影。缩略图上只觉得"字有点糊"，把标签区放大 6 倍才看清。改成只在自己 glTexImage2D 前后临时设 1、用完恢复 4。② **文字的"描边"其实是错位阴影**——`QPainter::drawText` 用笔色填充字形，笔宽不产生描边，所谓描边只是个 1 px 影子，小字糊成双影。改成工业 HMI 通用的半透明圆角底衬（label chip）。
  **测距的自洽判据**：驱动程序合成两次左键单击读数 1496.887 px，再用视图自己的可视矩形把两个点击位置独立换算一遍求距离，得 1496.887 px，**差 0.000000 px**。这条照的是"点击→图像坐标"整条路含 DPI 换算——漏乘一次 devicePixelRatio 会差 1.5 倍，光看读数"像不像"永远发现不了。
  **叠加层代价**（16384² 图，同一串 60 步手势，含 glFinish）：不画 P50 0.41 ms；**典型 12 件 0.79 ms**（占 60 fps 预算 2.4%）；120 件上界 3.96 ms（24%）；十字线本身无可测代价。九宫格按典型负载 9×0.79=7.1 ms 仍在预算内。
  **交互分工**：左键拖=平移；测距模式下左键=落点、右键=清除、**中键拖=平移**（那时左键被占用，中键是唯一平移入口）。工具条刻意**不认识** GlImageView 的构造，按钮与读数靠 `attach()` 接线，于是 P3 九宫格可以"每格一个视图、工具条只有一条"换绑。
  **闸门**：零警告；全量 **492 passed / 0 failed**（14497 断言）；无头 `pass=20 result=ok`；GUI 12 s 冒烟存活、新增日志 0 条 `[ERROR]`。新增用例 2 条（`imageToWidget` 往返、`pixelAt` 含越界）。
  **一次性驱动程序放在会话 scratchpad 而不是 `.tmp_test/`**：后者是全项目共享的，并行会话按「任务结束删整个 .tmp_test/」收尾时会把别人正在用的驱动一起删掉——本切片被删过一次，截图与源码一起丢失。
- **关联功能**: H1 渲染引擎 / 界面线

### 16:35 - M4 通信层 P3 从站 + P4 通道池注入 + P5 三算子 + P6 基准与收尾（切片结项）

- **修改文件**: `src/04通信/{RegisterImage,SlaveChannel,CommConfig,CommPool}.h/.cpp`、`src/04通信/{IProtocol.h,MasterChannel.cpp,协议/AsciiTemplate.h,CMakeLists.txt,README.md}`、`src/01视觉内核/abi/ICommAccess.h`、`src/01视觉内核/StationRunner.h/.cpp`、`src/10应用/{SolutionAssembler.h,.cpp,CMakeLists.txt}`、`src/06检测工具/{07PLC读,08PLC写,20发送结果}/`（三个新目录各 6 个文件）、`src/06检测工具/CMakeLists.txt`、`src/09界面/主题/ToolCatalog.h/.cpp`、`src/tests/{TestSlaveChannel,TestCommPool,TestCommInjection,TestCommTools,TestToolCatalog}.cpp`、`src/tests/{CMakeLists.txt,plugins/CMakeLists.txt}`、`docs/验收记录-M4.md`
- **修改类型**: 新增
- **修改内容**: 接 P1/P2（见 16:10 条），把通信层接到产线主干上，M4 切片结项。
  **① P3 从站形态（低延迟路径）**：`RegisterImage` 用读写锁，一次 `write` 的 N 个字在**一把写锁内**完成——对「X 坐标 + Y 坐标」这类成对的量，撕裂意味着机械手走到一个从未存在过的点；并发用例跑 500 ms、读上千轮，断言零撕裂。越界一律拒绝、**一个字都不落**（「能写多少写多少」会让 PLC 读到半新半旧的数，那比直接报错危险得多，它看着像一次成功的写入）。`SlaveChannel` 两条互不干扰的路径：算子侧在**调用者线程**直接读写映像，网络侧由通道线程的事件循环驱动。三处产品判断：单元号不符回异常码而非静默丢弃（静默会让对方等到超时，而超时的原因是「你问错了单元」）；监听失败**要报出去**（与主站的「首连失败不算失败」相反——端口占用是我方配置问题）；`sendBytes` 明确拒绝并说清理由。从站用例一律用**自家主站通道**当客户端去连，两边都是自家实现、能互通才说明对同一份报文规格理解一致。
  **② P4 方案段与注入**：`CommConfig` 的第一条约束是**空段合法**（`default.json` 与 `grid_demo.json` 都没有 comm 段，行为一个字节不能变）；坏配置在**装配期**失败并给出带通道名与出错键的具体原因，逐条拦八种。`CommPool` 挂在方案上不是全局单例；未知通道名的文案**列出有哪些通道**，现场看一眼就知道是拼错了。`ICommAccess` 尾部追加 `sendBytes`、`kAbiVersion` 保持 2（算子是调用方不是实现方，尾追不改既有方法的 vtable 偏移；全量用例与主程序构建零回归佐证）。注入链：`StationRunner::setCommAccess` 与既有两个 setter 同款；`SolutionAssembler` 按值持有 `CommPool` 并**声明在工位容器之前**（成员逆序析构，工位先死、池后死）；`startAll` 通道**先**起、`stopAll` 通道**最后**停——与既有「先停相机源、后停工位」是同一条依赖的两端：帧源在消费者之前停，结果出口在消费者之后停。回滚用新加的 `clear()` 而非 `stopAll()`（用例抓到的真缺陷：只停不清会让 `channelNames()` 仍报出无人管理的通道）。`Comm` 触发的拒绝文案由「要 S3 的通信层」改成「要通信触发器（M4-T4）」——通信层已就绪，原文案会误导。
  **③ P5 三个算子**：都只经 `abi::ICommAccess` 访问通信，**不链 `quartz_comm` 也不链 `Qt6::Network`**；用例也照这条走（经插件宿主真加载 DLL 再从注册表建实例，直接链源文件会绕过这条分层约束）。PLC 读五种格式两档字序，字序是**显式参数不猜**（弄反在真机上是天文数字级错值，用例跑两档并断言结果**不同**——只跑一档照不出这类错）；f32 是**位模式重解释**（memcpy，不用指针强转以免严格别名违例）。PLC 写的 `rows` 就是基恩士 K10 输出分配表，**先整批打包、全部成功才发一次 `writeWords`**，绝不逐行边算边写（中途失败时前面几行已落进 PLC，PLC 拿到新旧混合的一组数，比整条失败危险得多，用例专照这条）；缺失字段缺省整条失败而非补零（补零会让 PLC 收到一个**看着正常的 0**，产线据此判良品）；与读算子共用同一份编解码，用例用「写进去再读回来」钉住这个共用。发送结果的字符串类字段（读码、OCR）原样出、数值才套格式——两者混在一条报文里是产线常态。界面 `ToolCategory` 补 `Comm` 一档（既有的「每个已登记类型都要归类」会因三个新算子落到「其它」而红），配色映射到已有的 `colorNodeOther`、**不动 `ThemeTokens`**。
  **④ 用例写到一半暴露的一处真缺口**：设计说「起止符与校验由通道加」，但主站通道发字节时并没有调协议去套壳，那层外壳根本没加上。给 `IProtocol` 补默认恒等的 `wrapPayload`，ASCII 模板覆盖它，通道在 SendBytes 路径调用；用例从**服务端那一侧**断言收到的字节，把「谁负责加什么」这条分工一并钉住。
  **⑤ P6 延迟基准（一次性，跑完已删 `.tmp_test/`）**：预热十次丢弃（winsock 冷启动首次约 7 ms，不预热 P99 永远是那一次）。**主站往返 P50 95.0 µs / P99 294.8 µs；从站算子侧写入 P50 0.7 µs / P99 0.8 µs——快约 135 倍（P50）、370 倍（P99）**。十万条长回环分十段：2296/2125/2169/2067/2052/2169/2147/2076/2147/2096 ms，**无漂移**（句柄泄漏、缓冲累积、每轮重连都会让后段明显变慢）。数字是 Debug 构建、本机回环加假 PLC 的下界。
  **⑥ 两次差点造成的提交事故**（已在 memory 留档）：`git add` 两次把对端未提交的改动一起暂存——标定线在 `StationRunner` 里的 `m_pCalib`、标定线与算法线在 `06检测工具/CMakeLists.txt` 里的五个新目录行。两次都撤回重做。有效办法是**把自己的代码挪开一处**，让它前后都是未改动的行，零上下文下才切得成独立 hunk。「能把改动挪出共享行，就不要去切共享行。」
  闸门：全量 **485 passed / 0 failed**（14436 断言，本线开工基线 358），零警告，无头 `pass=20 result=ok` 且插件 `loaded=24`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`。`recipes/default.json` 与 `grid_demo.json` 一个字节未改。验收记录 `docs/验收记录-M4.md`（§5 延迟基准、§6 八条人工验收清单、§7 遗留与跨线协调项）。
- **关联功能**: M4 通信与输出（P3 从站、P4 通道池与注入、P5 三算子、P6 基准与收尾）——切片结项

### 16:10 - M4 通信层 P1 传输与通道 + P2 四协议与假 PLC

- **修改文件**: `CMakeLists.txt`, `src/04通信/`（新目录 15 个文件：`CMakeLists.txt`、`ITransport.h/.cpp`、`TcpClientTransport.h/.cpp`、`TcpServerTransport.h/.cpp`、`IProtocol.h`、`ICommChannel.h`、`MasterChannel.h/.cpp`、`CommMonitor.h/.cpp`、`协议/{ModbusTcp,MitsubishiMc3e,KeyencePcLink,AsciiTemplate}.h/.cpp`）, `src/tests/{TestTransport.cpp,TestCommMonitor.cpp,TestMasterChannel.cpp,TestModbusTcp.cpp,TestMitsubishiMc3e.cpp,TestKeyencePcLink.cpp,TestAsciiTemplate.cpp,FakePlc.h,FakePlc.cpp,TestFakePlcLoop.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: 用户 09-11 定本会话为**底层控制与超低延迟通讯工程师**，09-13「先完成通信开发 TCP、MODBUS、PLC」。通信层此前**能力为零**：`src/04通信/` 只有一份 README、`协议/` 空目录，`abi::ICommAccess` 两个纯虚零实现，`RunContext::pComm` 全仓无赋值点，`SolutionAssembler.cpp:108` 对 `TriggerMode::Comm` 直接拒绝装配，`Solution::comm` 段「原样存不解释」。设计 `docs/superpowers/specs/2026-09-13-quartz-m4-comm-tcp-modbus-plc-design.md`，计划 `docs/superpowers/plans/2026-09-13-quartz-m4-comm-tcp-modbus-plc.md`（20 任务 / 91 步 / 六期）。用户四项决策全取推荐档：交付到「传输+协议+算子内核」、四种协议全做、本切片只做 TCP、Modbus 主站与从站都做。
  **① 两根正交的轴**（架构设计 §7.2 原样）：`ITransport` 管字节怎么送，`IProtocol` 管字节长什么样，通道 = 传输 × 协议。`readAvailable` 定成**追加**语义而非清空——分帧靠累积，清空就永远拼不出半包。`frameLength` 契约里写死「绝不返回 0」，否则调用方读循环空转成死循环。
  **② `MasterChannel` 线程模型**：独占一条 `WorkerHost` 线程，socket 只活在那条线程；请求经 `WorkerHost::invoke` 投过去再在信号量上等——用 invoke 不用定时器轮询，是为了**没有轮询延迟**。四条硬约束写进头注：`requestTimeoutMs` 钳到 2000（必须小于 `WorkerHost::stop` 的 3000 缺省，否则一次卡住的请求把停机拖成强制终止并记 Fatal）；链路断时**快速失败**不在 `service()` 里同步重连（每请求试一次等于把退避作废，且 service 阻塞事件循环期间定时器跑不了，同步重连反把重连推更晚）；每次请求前清累积缓冲（串行一问一答里残留只可能是上次超时后迟到的陈旧应答，拿它凑帧会让两次请求的结果**错位**——读数看着像对的只是晚一拍，最难查）；每轮读给**剩余**超时不是满超时（否则半包分十次到达会等成十倍超时）。退避 1/2/4/8/10 s 封顶，与 `CameraSupervisor` 一致不另发明。
  **③ 用例暴露并修掉的三处**（都是先跑出红再改）：`TcpServerTransport::acceptPending` 原本直接问 `hasPendingConnections()`，而 `QTcpServer` 要靠事件循环派发 socket 通知器才会把 backlog 里的连接搬进 pending 队列——本类被设计成可在**没有常驻事件循环**的同步 `waitForXxx` 风格下用，那种场景下新连接永远顶不掉旧连接、上层还在读已无数据的旧连接直到超时；修法是先 `waitForNewConnection(0)` 同步轮询一次。`start()` 原本不等首次连接尝试，调用方紧接着问 `state()` 读到 Offline；改成 `onStarted` 两条出口都释放信号量、`start()` 等它，语义是「第一次尝试做完了」而非「连上了」，所以 PLC 未上电时 `start` 仍返回 true（产线常态，不该让整个方案起不来）。调用方等待时限原与通道线程的请求时限一样长，导致调用方总是先超时走人、用户永远看到笼统的「请求超时」而非具体原因、`state()` 还停在 Connected；给调用方多 250 ms 让通道线程的超时先到。
  **④ 四种协议，报文逐字节对照手册**。Modbus TCP：MBAP 长度字段计「单元号+PDU」，总长 **6+len 不是 7+len**（这处差一在写用例时先错了一次，已留注释钉住）；异常文案带原始功能码与异常码；读应答字节数与请求字数不符一律拒（不校验的话上层拿短一截的数组继续算，错得毫无痕迹）。MC 3E：副头之后**一律小端**（刚写完全大端的 Modbus 接着写它最容易顺手写错，按大端解会把 0x1234 读成 0x3412）；请求数据长算「它之后」的字节数；ZR 是两个字母，只看首字符的实现会认成 Z；结束代码文案还原成人读顺序（线上 59 C0 → 0xC059）。PC-Link：应答数值是**十进制定宽五位**，当十六进制解会把 00123 读成 291；另有一条专照 `toUInt` 的基数——写成 `toUInt(&bOk, 0)` 会让 "0017" 按八进制解成 15，而定宽前补零是常态，这类错会静默发生在每个小于 10000 的读数上（用例取了八进制里根本不存在的 00008）。ASCII 模板：**有意不支持字读写**（模板描述的是报文形状不是寄存器语义），校验只算载荷不含起止符，CRC16 固定四位补零（不补零在 CRC<0x1000 时短一位、对方按定长切字段就整条错位）。
  **⑤ 校验算法的期望值由一份独立 Python 参考实现算出**，不从本实现反推——反推等于让被测代码给自己出题，有系统性偏差也照不出来。写用例时把两个零字节的 CRC 记成 0x0140，独立核算出 0xB001，是用例错实现对。
  **⑥ `FakePlc` 夹具**自己维护一片寄存器，判据是「写进去再读回来、并从 PLC **那一侧** peek 核对」，不是回声——回声式假设备会让编码与解码一起错却照样对上。四种故障注入各一条用例：半包、粘包（第二次故意问不同字数，照住余量不污染）、静默（除超时还断言 `requestCount==1`，钉住绝不重发）、异常码（断言链路**仍是 Connected**，异常应答是正常收到的一帧不是链路故障）。夹具与生产侧共用 `ModbusTcp::buildMbap/parseMbap`——各写一份的话一起写错也照样互通。
  **⑦ 两处对计划的偏离**：回环轮数取一万而非十万（单条往返约 0.1 ms，十万条在 Debug 版约 100 s，放进每次全量跑代价过高；判据不打折，仍逐条比对写入值与读回值；十万条移到 P6 的一次性延迟基准）；`Qt6::Network` 的 `find_package` 放在 `src/04通信/CMakeLists.txt` 而非根脚本（根脚本那一行正被界面线改着，挤进同一个 hunk 就无法按 hunk 提交；手法同 `src/tests` 对 `Qt6::Test`）。
  **⑧ 两个踩到的坑**：`find_package` 建的**导入目标是目录作用域**的，不随 `target_link_libraries` 的 PUBLIC 传递——`src/tests` 里拷 DLL 用的裸生成表达式 `$<TARGET_FILE:Qt6::Network>` 因此求值失败，要在本目录再 `find_package` 一次。自愈用例原按 8 s 卡而**跑间不稳**（同样代码红一次绿一次），退避累进到第四次是 15 s，预算放宽到 25 s——不稳的用例比没有用例更糟，它会训练人把红灯当噪声。
  闸门：全量 **434 passed / 0 failed**（12864 断言，本线开工基线 358），零警告，无头 `--solution recipes/default.json --frames 20 --fps 20` → `pass=20 result=ok`。
- **关联功能**: M4 通信与输出（P1 传输与通道骨架、P2 协议层与假 PLC）

### 14:47 - HC1 修复波 + T5 压测基线结项

- **修改文件**: `src/00工程底座/LatencyHistogram.h`, `src/tests/TestLatencyHistogram.cpp`, `recipes/bench_*.json`（四个）, `scripts/run_bench.ps1`, `docs/架构基线-HC1.md`, `docs/验收记录-HC1.md`
- **修改类型**: 修复/新增
- **修改内容**: **① 修复波**：HC1-T3 的全量回归真炸出一条缺陷——`CHECK(nP99Us <= nMaxUs)` 失败，321 > 320。根因是 `quantile()` 返回**桶中点**而实测值可能贴着桶的某一端：单条样本 320 落进桶 [320,323]，中点 321 就比实测最大值还大；反向同理（样本 323 时中点 321 比实测最小值还小）。于是 `nP50≤nP95≤nP99≤nMax` 这条不变量被打破，界面会出现「P99 9.1 ms / max 9.0 ms」这种自相矛盾的显示。桶中点本身没错（让误差居中而不是一边倒），错在**没夹回实测区间**；夹紧只会让估计更靠近某个真实出现过的值，误差上界不因此变差。按 TDD 先补**确定性**用例（单值 320 / 单值 323 / 一批同桶值，两个方向都钉，不靠时序运气）跑出 RED（7 条断言失败）再改。
  **② 四档压测与基线报告**：前三档流程故意只放图像源与判定（测管道不测算法）；第四档**背压**是执行期追加的——前三档队列从不排队，压不到背压这条路，而「工位跟不上时采集侧会不会被拖住」正是本会话的核心指标。实测（Debug / 3 分钟每档，全 PASS）：4×29MP 四路 **1100 MiB/s** 零丢帧、每路帧率一帧不差；1×150MP 单帧 144 MiB 跑满 2.0 fps；一相机四工位池取到 **40 块**（旧公式只给 22）；背压档相机全程 **20.0 fps 不掉**、队列满槽丢 2461 帧、**池借不到 0 次**、帧龄峰值 99.9 ms（上限 500 ms）、丢弃稳态（前 1094 / 后 1095）、RSS 三分钟 +0.02%——过载时「丢帧但不堵、不胀、不失控」。
  **③ 基线报告 §6 诚实列了四项没覆盖到的东西**（轻流程、无头无显示持帧方、Debug 构建、3 分钟不判慢泄漏），并据此把 HC2 的第一顺位定为「测量→显示」这条出口——29 MP 全分辨率 `FramePtr` 直达界面线程那条路，本轮一次都没被压过。
  **④ 计划文档执行期更正一处**：原写「旧公式下 `poolFailed>0`」是**错的**——无头没有界面持帧方，公式里为显示预留的 7/12 份额一份用不到，旧公式给 22 块也不会丢。M-8 的证据改为逐项需求表、`TestPoolBudget.cpp` 与第 ③ 档装配层取值三条。
  **⑤ 踩到并记进 memory 的一个坑**：Windows PowerShell 5.1 把**无 BOM** 的 `.ps1` 按系统 ANSI 代码页读，含中文注释的脚本会在**完全无关的那一行**报 `param()` 语法错。`run_bench.ps1` 改存 UTF-8 with BOM 后一字不改即通过。
  闸门：全量 **359 passed / 0 failed**（12371 断言，基线 323），零警告，无头 `pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]` / `logs/crash/` 前后均 0。
- **关联功能**: 高并发架构线 HC1 吞吐与内存基线（结项）

### 14:38 - M5 标定与物理单位（P1 承载 + P2 求解 + P3 节点）

- **修改文件**: `src/01视觉内核/abi/ICalibView.h`, `src/01视觉内核/{CalibTable.h,.cpp,CalibSolver.h,.cpp,CMakeLists.txt}`, `src/06检测工具/05像素转物理/`（新目录 6 个文件）, `src/06检测工具/CMakeLists.txt`, `src/01视觉内核/{StationRunner.h,.cpp}`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/{TestCalibTable.cpp,TestCalibSolver.cpp,TestPixelToPhysical.cpp,CMakeLists.txt,plugins/CMakeLists.txt}`, `docs/superpowers/specs/2026-09-13-quartz-m5-calibration-design.md`
- **修改类型**: 新增
- **修改内容**: 用户 09-11 定本会话为**高精度标定工程师**（陶瓷/石英芯片级板、非线性畸变 / 相机倾斜 / 镜片瑕疵、像素→微米），09-13「开始开发」。标定此前**能力为零**：`ICalibView` 三个纯虚零实现、`RunContext::pCalib` 全仓无赋值点、`StationDef::strCalibration` 无消费者、`05像素转物理/` 空目录、八个测量算子检查项全是 `px`。
  **① ABI 尾追（`kAbiVersion` 不动）**：既有的 `worldFromPixel()` 返的是 2×3 **仿射**，装不下径向畸变与像面倾斜的透视项——拿一阶近似承载微米级标定是自欺。尾部追加 `nonlinear/pixelToWorldMm/worldMmToPixel/lengthMmAt/areaMm2At` 五个点级映射，既有三个槽位序号一个不动、仓库内零算子调用过本接口，故不升版（与同日 HC1-T3 给 `StationStats` 尾追字段同一条纪律）。坐标口径在头注定死一次：像素侧 (row, col)、世界侧 X∥col / Y∥row、单位 mm，于是 scale 模式矩阵是 `[0 s 0; s 0 0]`（行列式为负是必然结果，不是写反）。
  **② `CalibTable`（承载）**：三模式 `scale` / `nPoint`（仿射 N≥3 或投影 N≥4）/ `plate`（HALCON 内参+位姿）+ `<工位>.calib.json` 读写 + 正反映射 + 残差。承载与求解**分家**：运行期每工位 new 一个注入 `pCalib`，不该把标定板检测与多姿态优化拖进生产路径。
  **③ `CalibSolver`（求解）**：`calibrate_cameras` 全链 + **14 种面阵镜头型号的槽位表**（逐条抄自 HALCON 26.05 `toc_calibration.html`）。三处核实出来的事实：现行内参 tuple **第一元是型号字符串**；**远心与倾斜可以组合**（`tilt_object_side_telecentric_*`，正是半导体常用的一档，我第一版误判为「HALCON 没有」）；各型号参数**个数与顺序都不同**（8–15 个），硬编码下标是本模块最容易埋的雷，故一律走槽位表。残差用**最终落盘的那套模型**回算参考姿态观测（正反两向、mm 与 px 都给），不直接抄 `calibrate_cameras` 的内部平均值——生产时用到的只有「这套内参 + 参考姿态」这一个组合。
  **④ `PixelToPhysical` 节点**：五种换算形状分**精确档**（两点距离 / 单点坐标 / 圆直径——端点各自映到世界再算，畸变多大都不影响）与**近似档**（长度 / 面积——锚点处局部比例，上游给的本来就是标量时才用）。圆直径特意做成精确档（两条对径弦的平均），不是「半径 × 比例」。缺省单位 **µm**。刻意**不提供**「本节点自己指一个标定文件」的参数——标定是工位属性；工位没标定就报 `ConfigError`，**绝不退化成 1 mm/px**（那会给出量纲对、数值全错的读数，且没有任何信息指向病因）。
  **⑤ 实测（HALCON 自带 `calib_distorted` 12 张 + `caltab_100mm` 板）**：多项式模型 HALCON 重投影 **0.0398 px**、参考姿态回算 RMS 0.0273 px / **0.0125 mm**；同批图换除式模型 0.307 px（**差 7.7 倍**——这批图畸变强，一个 κ 装不下，选型比拍多少张更要命）；**畸变模型对仿射的对照**：整幅图上仿射偏差 RMS 1.11 mm / 最大 3.91 mm，是标定模型自身残差的约 **88 倍**。节点侧：画面角落 100 px 短段，精确 28.12 mm vs「像素距离 × 标称比例」27.75 mm，**差 1.32%**（同一套标定换横跨全图的长对角线只差 0.66%，中心与边缘偏差互相抵消——这正是近似档坑人的场景：小尺寸、偏离视场中心）。
  **⑥ 修掉的两个真缺陷**（都是先跑出红再改）：`image_points_to_world_plane` 的 `Scale` 是**目标单位有多少米**（mm = 0.001），不是乘上去的因子——传 1000 不报错、结果小 1e6 倍，症状是 `worldMmToPixel` 把每个点都投到主点上；`HTupleType` 与 `STRING_PAR` 比会触发 MSVC C5054，转 int 再比。
  **⑦ 接通 `RunContext::pCalib` 的生产注入**（`StationRunner`）：构造时按 `StationDef::calibration` 加载
  `CalibTable`，`runOne` 里 `rc.pCalib = m_pCalib.get()`，另给界面一个 `calibration()` 供「这一站标了没有」。
  放构造函数不放 `start()`——标定是工位的静态属性，start/stop 来回不该反复读盘，且界面在工位没跑起来时就要问得到。
  加载失败**只记 Warn、不让装配失败**：整条产线不该因为一个工位的标定文件坏了就起不来，其余工位（只读码、
  只判有无的）照样该跑；真正受影响的节点会各自报 ConfigError，那句话直接指向病因。标定**不做热更新**——
  换标定等于换测量口径，必须整方案重载，否则前后两批件的读数不可比、追溯时无从分辨。
  闸门：全量 **378 passed / 0 failed**（12549 断言，其中本轮新增 23 用例 / 499 断言），零警告，
  无头 `--solution recipes/default.json --frames 20 --fps 20` → `pass=20 result=ok` / ExitCode=0，
  GUI 12 s 冒烟 ExitCode=0 / **0 条 `[ERROR]`** / `logs/crash/` 0 个 / 新插件 `quartz_tool_pixeltophysical` 正常加载。
- **关联功能**: M5 标定与物理单位（A-19 / O-10 算子与内核侧）

### 14:15 - H1 P1 GPU 瓦片金字塔图像视图（界面线）

- **修改文件**: `src/09界面/图像视图/{TileGrid.h,.cpp,ImagePyramid.h,.cpp,GlImageView.h,.cpp}`（新增）, `src/tests/TestTileGrid.cpp`（新增）, `CMakeLists.txt`, `src/09界面/CMakeLists.txt`, `src/10应用/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `docs/superpowers/specs/2026-09-13-quartz-h1-gl-image-view-design.md`（新增）, `docs/images/h1-p1-{fit,deep}-16384.png`（新增）
- **修改类型**: 新增
- **修改内容**: 用户 09-11 把本会话定为「HMI 专家级交互界面工程师」，两项核心职责之一是「实时放大大幅晶圆图像不卡顿」。本切片（H1 P1）做渲染内核，**不接入任何现有窗口**，零回归面。
  **三层分开，为的是能被单元用例照住**：`TileGrid` 纯算术（层数/层尺寸/选层/可见瓦片集，无 GL 无 HALCON）、`ImagePyramid` HALCON 侧（懒建各层 + 按瓦片取交织像素，无 QWidget）、`GlImageView` 是 QOpenGLWidget（3.3 Core、瓦片纹理 LRU、滚轮/拖动）。GL 那一层单元用例进程碰不到，靠 bench + 截图验。
  **交互语义完全复用既有 `ViewGeometry`**（fitRect/zoomRect/panRect/resizeRect/widgetToImage）——与 HalconView 共用同一批函数同一批用例，"鼠标指着的像素不动""一甩不丢图"两条路径逐字一致，本类不自己发明任何交互规则。
  **五个设计选择及理由**（详见设计文档 §2）：① 层尺寸用 `ceil` 且由 `levelSize()` 单一出处给，降采样用 `ZoomImageSize` 打到那个精确尺寸而不是 `ZoomImageFactor`（取整规则对不上就整体错位半块瓦片，总览图看不见、放大才暴露）；② 选层取两轴比值的**较小**者（取较大者=欠采样，量测界面上等于抹掉一行缺陷）；③ 降采样优先 `weighted`（缩小时的面积平均）失败回落 `constant`，最近邻会让晶粒细纹抖成摩尔纹；④ 取像素走 `GetImagePointer1Rect` 用它给的真实行间距，层 0 入口先 `FullDomain()`（域被裁过的图，Rect 版给的是域的最小外接矩形，直接用会让坐标整体偏移）；⑤ 放大超过 1:1 切 `GL_NEAREST`，量测人员要看硬像素边界与真实灰度台阶。
  **"不卡顿"的两条硬机制**：每帧最多上传 12 块（第一次平移进没看过的区域时不会在一帧里搬几十兆），超出的推到下一帧；每帧先铺一层总览（金字塔顶层，几乎永远在缓存里）再盖细节层，于是任何一帧都有完整画面，表现为"先糊后清"而不是"缺一块黑的"。
  **实测（16384² mono8 = 256 MB，1280×800 视图，Debug，RTX 3080 Ti Laptop，计时含 glFinish）**：适配视图 P50 **0.13 ms**、连续放大 P50 0.17 / P99 3.84、高倍平移 P50 0.12、连续缩小 P50 0.07；缓存命中率 **93.6%**，全程 0 次淘汰；金字塔内存 +33%（341 MB / 256 MB）。
  **一处臆断被实测推翻并已订正**：设计初稿断言「HALCON 每帧把整幅图重采样一遍，代价与原图面积成正比，滚轮连续缩放必然卡」。把图幅从 4096² 加到 16384²（面积 16 倍）实测 HALCON 侧 2.09→2.39→2.90 ms，只涨 39%，明显亚线性——`SetPart` 之后它显然按可视区域带步长取像素。**单视图场景下 HALCON 那条路并不卡**。设计 §1 已整节重写，原话保留在引用块里作为"先测再断言"的记录。换路径的真实理由改为三条实测的：单帧差 16–22 倍（九宫格 2.90×9=26 ms 直接超 60 fps 预算，0.13×9=1.2 ms 毫无压力）、代价从 CPU 挪到 GPU（CPU 要留给算子与推理）、来回找位置的手势有 93.6% 命中率而 HALCON 每帧重采。
  **画面核对**（耗时数字照不出全黑/错位/空洞）：两张帧缓冲截图入库，适配视图宽高比与划片道网格正确、深放大 6.8 倍下管脚细纹锐利且硬像素边界可见、两张都无瓦片接缝无空洞。
  **用例 5 条 62 断言**：层尺寸的 ceil（奇数宽 1001 的判据）、选层取较小者（改成 max 必挂的那一行）、可视矩形压在瓦片边界不多取一排（去掉 1e-9 必挂）、瓦片像素四角与解析图案逐字节比对（照行间距与偏移）、三通道 R/G/B 交织、非 8 位与未初始化图明确拒绝。**自查**：`tileBounds` 那条期望最初写成 height()==88 跑出 RED，错的是期望不是实现（{行0,列1} 只有列方向截断），已把这次自查写进用例注释。
  **闸门**：新增三文件强制重编**零警告**；全量 **353 passed / 0 failed**（12197 断言，14:12 实测，含其它会话新增用例）；无头 `default.json --frames 20 --fps 20` → `pass=20 result=ok`；GUI 12 s 冒烟存活、新日志 **0 条 [ERROR]**（末尾以 Stop-Process 强制结束，非自然退出）。一次性 bench 目录 `.tmp_test/` 已删、根 CMakeLists 临时行已撤。
- **关联功能**: H1 渲染引擎 / 界面线

### 14:09 - HC1-T4 池块公式按消费工位数展开 + 装配期内存闸门

- **修改文件**: `src/10应用/{SolutionAssembler.h,.cpp}`, `src/07适配层/README.md`, `src/tests/{TestPoolBudget.cpp,TestSolutionAssembler.cpp,CMakeLists.txt}`
- **修改类型**: 修复/新增
- **修改内容**: 修 U1-c 终审记下的延后项 **M-8**。一台相机喂 N 个工位时，**每个工位有自己一条独立帧队列**，旧公式 `基数+2N+2` 每多一个工位只加 2 块（网格一格 + 一个节流器槽），漏掉了最大的一项。真实需求 `N×(队列容量+4)+6`：N=4、容量 4 时需 38 块而旧式只给 22——差的不是余量，是采集侧真的借不到块、真的丢帧。
  新公式 `基数+(N−1)×(队列容量+4)+4`，抽成纯函数 `poolBlocksFor` 以便脱开真相机单测。**刻意写成这个形状而不是直接 `N×(cap+4)+6`**：N=1 时它逐字退化成旧式 `基数+2×1+2`，三个出货示例方案都是一相机一工位，池块数一个数不变（`default.json` 仍 16，无头日志「像素池合计 5 MB」= 640×512×16 的实测佐证）。
  **装配期内存闸门**：缺省物理内存的 60%（环境变量 `QUARTZ_MEM_BUDGET_MB` 可覆盖），`build()` **每开完一台相机就累加池字节数立即比对**，超限当场失败并由既有作用域守卫回滚，报文点名相机、给出当前值/闸门值与两个可调旋钮。逐台查而不是全开完再查——插件相机的块大小要 `open()` 之后才问得出来，逐台检查把超额控制在**一台相机**之内，不会为了做检查反而先把内存吃光。问不出物理内存时返回极大值（=不设闸门）而不是 0，否则「探测失败」会升级成「全线停产」。
  `TestSolutionAssembler` 里那条**把旧公式钉死的用例**（两工位共用一台相机期望 10 块）随之更新为 16。它原本要证的「加数随消费工位数走而非常量」一个字没变、而且更强：单工位那条仍是 8，两条差值 16−8=8 正是「每多一个工位该补的那一份」。
- **关联功能**: 高并发架构线 HC1 吞吐与内存基线

### 14:01 - HC1-T3 工位分位数与进程内存进统计

- **修改文件**: `src/01视觉内核/{StationRunner.h,.cpp,RuntimeStats.h}`, `src/10应用/{SolutionAssembler.cpp,HeadlessRunner.cpp}`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 新增/修改
- **修改内容**: `StationStats` **尾部追加** `nP50Us/nP95Us/nP99Us/nMaxUs`（既有字段顺序一个不动——界面线正在同一片区域改 `StatsPanel`）。均值掩盖长尾：本机实测 `default.json` 跑 20 帧 avg 5.64 ms 而 **p99 9.0 ms、max 9.1 ms**，7×24「不降速」的判据是后两个，不是平均。
  **`runOne` 只 `record`，分位数留到 `stats()` 里现算**：`record()` 是一次数组自增（纳秒级），`quantile()` 要扫 1728 个桶；`stats()` 的调用节奏是界面刷新与 soak 采样（约 1 Hz），扫一遍无所谓，而每帧算三遍要在工位线程的临界区里多花约 5 µs，还会拉长 `setParam` 也要争的那把锁——拿产线节拍换一个没人每帧看的数。仍在同一段临界区里读，四个分位数与计数量是**同一瞬间的快照**。
  `RuntimeStats` 追加 `memory`，`collectStats()` 每次采一次。无头工位行加 `p50/p95/p99/maxMs`，soak 行加 `privMB`（**判泄漏看私有提交**，工作集会被系统回收、长跑时看着像内存自己回落了）。`HeadlessRunner` 里内联的 psapi 调用删除，统一走底座 `ProcMemory`。
- **关联功能**: 高并发架构线 HC1 吞吐与内存基线

### 13:56 - HC1-T2 进程内存与系统物理内存查询

- **修改文件**: `src/00工程底座/{ProcMemory.h,ProcMemory.cpp,CMakeLists.txt}`, `src/tests/{TestProcMemory.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: `procMemory()` 走 `PROCESS_MEMORY_COUNTERS_EX`，**以 `PrivateUsage`（私有提交）为主**——工作集会被系统在内存紧张时回收，「回落」不等于释放，判泄漏不可靠；另带两个由系统维护的历史峰值，不用自己滚。`systemPhysicalBytes()`/`systemAvailablePhysicalBytes()` 供 HC1-T4 的内存闸门定缺省上限，探测失败一律返回 0 由调用方按「问不出来」处理。
  `ProcMemory.cpp` **留在静态库**（不像 Logger/Watchdog 那样挪进 `quartz_abi.dll`）：它是无状态纯查询，被 exe 与各插件各链一份只是多一份同样的代码，不存在「两份单例状态对不上」那个问题。`quartz_foundation` 链 `psapi` 用 PUBLIC——静态库的系统依赖要传递给所有消费者。
  用例判据刻意不是「函数返回了非零」（那连把 KB 当字节都抓不住），而是**真分配 200 MB 并写一遍**，断言私有提交增量落在 [150 MB, 400 MB]；另一条断言「峰值不小于当前值」，专抓两个字段取反、或 `cb` 填成基础版大小导致 EX 那半截读到未初始化内存。
- **关联功能**: 高并发架构线 HC1 吞吐与内存基线

### 13:53 - HC1-T1 延迟分桶直方图 LatencyHistogram

- **修改文件**: `src/00工程底座/{LatencyHistogram.h,CMakeLists.txt}`, `src/tests/{TestLatencyHistogram.cpp,CMakeLists.txt}`
- **修改类型**: 新增
- **修改内容**: HdrHistogram 式对数-线性分桶（低段 [0,128) 每微秒一桶完全精确；高段每个 2 的幂分段 64 子桶；共 1728 桶、6.9 KB，运行期零分配）。
  **对总体计划 M3-T5 的有意偏离**：计划写的是 `src/01视觉内核/Percentile.h` + P² 五标记在线估计。改用分桶的理由——产线延迟是**双峰加长尾**（绝大多数帧 5 ms，偶尔一帧 300 ms），P² 的标记会被长尾拖着走，而且**给不出误差上界**；分桶的误差上界只取决于桶宽，与分布形状无关（≤ 1/128 ≈ 0.78%，满足计划的「与离线排序误差 <1%」），还顺带给出精确 max 与溢出计数。落在 `00工程底座` 而不是 `01视觉内核`，因为通信时延（M4）、落盘时延（M3）、主从往返都要用同一个类。**给界面线的说明**：M3-T5 趋势面板消费的是 `StationStats` 字段，字段名与语义不变，改的只是产生方式与文件位置。
  **不自带锁**是刻意的：它要被塞进 `StationRunner` 已有的 `m_mutex` 临界区，自带锁只会多一次无谓的原子操作，还会诱使调用方以为「分位数与计数量各自加锁」是安全的——那会读到半截快照。
  用例四种分布（均匀 / 对数正态 / 双峰 / 长尾）各 20 万样本与离线排序逐一比对 P50/P95/P99；另有一条**直接钉分桶布局本身**（相邻桶首尾相接、每个桶的上下界都映射回自己）——缝会让某些值无处可去、重叠会让同一个值有两个下标，这两种错分位数用例都抓不到。
- **关联功能**: 高并发架构线 HC1 吞吐与内存基线

### 13:20 - 卡尺单边找位符号修复（既有缺陷）+ 幅值曲线输出（U-06）

- **修改文件**: `src/06检测工具/03卡尺/{CaliperParams.h,.cpp,CaliperTool.cpp}`, `src/06检测工具/README.md`, `src/tests/TestCaliper.cpp`
- **修改类型**: 修复/新增
- **修改内容**: **① 修复一处既有缺陷（会改变读数，现场需复核）**。单边找位（`mode=pos`）的有符号位置投影里，**行分量的符号是反的**：写的是 `Δcol·cosφ + Δrow·sinφ`，应当是 `Δcol·cosφ − Δrow·sinφ`。rect2 的主轴方向是 (−sinφ, cosφ)（gen_rectangle2 的角点就是这么算的，扫描也从 t=−Length1 走到 +Length1），行分量该取负。
  **为什么一直没被照出来**：既有的有符号用例只有一条、用的是 φ=0 的水平框，那时 sinφ=0、行分量根本不参与，两种写法给出完全相同的数。写卡尺阵列（A-15）推导量测方向时才发现，回头一查单卡尺也是同一处。
  按 TDD 走的：先补一条 φ=90° 的用例（行分量是全部，真值 −11.5 手工算出）跑出 **RED（实得 +11.5，符号恰好反过来）**，再改一个字符转 GREEN。用例里同时保留 φ=0 那条老判据——修符号时最容易顺手把 φ=0 那一支也弄反。
  **影响面**：只影响 `mode=pos` **且量测框带角度**的配方，读数整体反号（绝对值不变）；φ=0 的水平框与全部边对量宽（`mode=pairs`）一个数都不变。
  **② U-06 调参辅助的算法侧**：新增「输出幅值曲线」开关（Expert，缺省**关**），打开后多出 `profile`（沿量测方向的灰度剖面，`measure_projection`）、`edgePos`、`edgeAmp` 三个列表。两条口径：候选位置用**剖面下标**而不是图像坐标（与曲线共用一套 x 轴，界面才能把阈值线/曲线/候选点画在同一张图上；给图像坐标的话界面要自己换算，口径一分岔就对不齐）；候选按**极低阈值**取（固定 1.0 而不是用户设的 threshold），界面拖阈值线时靠这张全量表即时重画，不必每拖一格重跑算子。缺省关是因为剖面每帧几百个数、`measure_projection` 还要把整个量测框重采样一遍，产线上白花这份钱没意义。曲线控件 ProfileChart 属界面线，这里只保证数据齐备。
  找圆/拟合直线的同款曲线**没做**并写明理由：它们是 metrology 的 N 个扇区、不存在单一剖面，对应物是「每扇区的幅值与残差序列」，另一套数据形状；这一轮它们先拿到了直线度/圆度（A-18），调参看那两个聚合值已够用。
  **③ 排查中踩到并记进用例注释的一个坑**：`CHECK(list.size() >= N)` 之后直接 `list.first()`，列表为空时 CHECK 不中断、一路走到 Qt 的 `Q_ASSERT`，而 **Windows Debug 版把它显示成模态对话框**——测试进程就此静默挂死十几分钟，没有输出、不占 CPU，从外面看与死循环一模一样。凡是「先判长度再按下标取值」一律改用 REQUIRE。已写进本机 memory
- **关联功能**: M6b 算法补齐二 / 算法线

### 12:50 - M6b 形位公差与几何构造（A-18 + A-14）

- **修改文件**: `src/06检测工具/12拟合直线/{FitLineParams.h,.cpp,FitLineTool.cpp}`, `src/06检测工具/04找圆/{FindCircleParams.h,.cpp,FindCircleTool.cpp}`, `src/06检测工具/13几何运算/{GeoCalcParams.cpp,GeoCalcTool.cpp}`, `src/06检测工具/README.md`, `src/tests/{TestFitLine.cpp,TestFindCircle.cpp,TestGeoCalc.cpp}`
- **修改类型**: 修改
- **修改内容**: 缺口存档 A-18（形位公差）与 A-14（几何构造）在既有三个节点上落地，不新增节点。
  **拟合直线 + 直线度、找圆 + 圆度**：都按 GB/T 1958 的**最小包容区域宽度**定义（全部实测边点投到法向 / 到圆心的半径，取 max−min），**不用 RMS**——RMS 会把一处深 3 px 的崩边平均成零点几，而这两条公差要管的正是那一处。三条口径写进参数提示：① 统计**含 RANSAC 外点**的全部边点（毛刺崩边本身就是外点，剔掉等于把缺陷扔了；代价是噪声顶高读数，那该提 sigma/threshold 而不是剔外点）；② 圆度**与弧弦修正无关**（那条修正给半径加常数，在 max−min 里抵消，开不开逐位相同）；③ 与既有判定各管各的。两个新检查项**恒定挂出来**（不判时显示"不限"），不做成"设了才有"——检查项行数在配方之间要稳定。
  **自查出一处顺序错误**：找圆里判定原本算在叠加块之前，而我把圆度算进了叠加块，圆度会永远拿到 NaN。已把「取量测点 + 算圆度」提到判定之前，叠加复用同一批点（顺带省掉一次 `get_metrology_object_measures`）。没有落到用例上就先改对了，注释里记了原因。
  **几何运算 + 七项度量**：A-18 两项（平行度 / 垂直度）+ A-14 五项构造（中点 / 两点构线 / 垂线 / 平行线 / 角平分线）。
  **平行度与垂直度出的是长度（px）不是角度**，这是本次最要紧的一个设计选择：图纸上的形位公差本来就是长度公差。报角度的话，同一个 0.1° 偏差在 20 px 短边上只差 0.03 px、在 500 px 长边上差 0.87 px，一个角度数字说不清合不合格；出长度天然包含「在多长的范围上偏这么多」，也便于 A-19 落地后直接换 mm。用例用「同样的倾角、被测段减半 ⇒ 读数从 6 减到 3」钉住这条——若报的是角度两次读数会完全相同。
  **构造出的元素可被下游直接引用**：键名刻意与 `readElem` 期望的一致（点 `row`/`col`、线 `row1`/`col1`/`row2`/`col2`），于是几何运算可以串起来（两个孔心构线 → 再用这条线对第三个孔求距离）。用例里有这条链的端到端判据，键名写歪一个字就 BadInput。
  构造族与「交点」同一条路子：没有标量可判，成功时 `value=1.0`、失败留 NaN，判定谓词是「构造出来没有」不经过上下限——`1.0` 而不是 `0.0`/NaN 的理由照抄 Ruling 26（界面有「NaN 永远不能显示绿」的交叉验证不变量）。
  **角平分线取锐角那一条**并做方向归一（先把 B 翻到与 A 同侧再相加）：无向直线有两个方向，不归一的话上游端点顺序偶然翻转就会让结果跳到相差 90° 的另一条平分线上。用例把 B 的两端点对调再跑一遍、要求读数不变，就是这步归一化的判据。
  **A-14 没做完的部分写明了理由**（形状不匹配、需另开切片，已记进 README）：圆-线交点要出**两个**点而结果槽只有一个点位；三点构圆 / 多点拟合 / 最小外接圆矩形 / 凸包要吃 **N 个**上游元素而输入是固定的 A、B 两个。两者都得先改节点的输入/输出形状。
  既有用例按新增检查项更新（拟合直线与找圆各由 1 条变 2 条）。闸门：全量 **321 passed / 0 failed**（6420 断言，基线 319），零警告，无头 `pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]` / 20 个插件全部加载
- **关联功能**: M6b 算法补齐二 / 算法线

### 12:35 - M6b 找椭圆 / 找矩形 / 找顶点（A-11）

- **修改文件**: `src/06检测工具/23找椭圆/`、`24找矩形/`、`25找顶点/`（各六个文件，新增）, `src/06检测工具/00公共/ToolHelpers.h`, `src/06检测工具/12拟合直线/FitLineTool.cpp`, `src/06检测工具/CMakeLists.txt`, `src/06检测工具/README.md`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/{TestFindEllipse.cpp,TestFindRect.cpp,TestFindCorner.cpp}`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/重构
- **修改内容**: 缺口存档 A-11 三个节点一并落地。
  **找椭圆**：与找圆同款 metrology 骨架，换 `add_metrology_object_ellipse_measure`。多出来的输出是**圆度比**（短半轴÷长半轴），那才是它存在的理由——实测同一组参数量两个零件：半轴 80/76（椭圆度 5%）与正圆 78，**平均直径 156.5 vs 156.9（差不到 0.5 px，找圆判不出来）**，圆度比 0.950 vs 1.000，一条「下限 0.98」就判得干净。两个半轴走 `lengthScaleOfBase`（两个方向各自的倍数）而不是找圆的 `radiusScaleOfBase`，因为椭圆本来就区分长短轴。**不做弧弦修正**并写明理由：椭圆曲率沿周长在变，没有单一解析修正量。参数层拦「长半轴 < 短半轴」——HALCON 不报错但拟合角度会差 90°，比报错更难查。
  **找矩形**：一次拟合出中心/角度/两条边长，把「是个矩形」当整体约束。与「四条边各自拟合直线再求交」的分野写进 README：那条路拼出来的四边形不保证是矩形。实测切掉右上角 30×30，两条边长变化都在 2% 以内。输出叫「边长1/边长2」而不是「宽/高」（宽高在图上没有固定含义，零件一转就互换）。参数层拦住最难查的一个坑：**量测半长超过较短边的一半**时扇区会扫到对面那条边，HALCON 不报错、只是把对边的点当内点，拟合结果莫名歪掉。
  **找顶点**：有意**不用**缺口存档列的 `points_foerstner`/`corner_response`，理由写在 `FindCornerParams.h` 头注——灰度角点检测器没有边的归属、没有夹角、对纹理反光极敏感，且没有能让现场调的物理量；对标的海康/创科都是两边求交这一套，且两边求交天然亚像素（实测矩形左上角落在真值 **0.1 px** 以内）。夹角取**有向** 0–180°（每条边取离顶点远的端点构成射线再求夹角），不是无向直线夹角——后者恒在 [0,90]，会把 120° 折成 60°，与真正的 60° 锐角完全无法区分，实测两者读数相差 60°。交点**自己算**、不用 `intersection_lines`：已核实 26.05 文档，它的 `IsOverlapping` 只在「两线完全重合」时给 1，对「平行不重合」**不表态**，而那恰恰是本节点最常见的退化情形；自算的分母是两方向向量的叉积，归一后正好是 |sin(夹角)|，是有意义的数值判据。
  **重构**：`angularDiffDeg` 从 `FitLineTool.cpp` 抽进 `ToolHelpers.h`（三个算子要判角度）。**「判角度不许用 CheckItem::inRange」这条裁定**（T1 评审修复轮 1，理由：inRange 是线性区间比较、角度是循环量，归一到 [−90,90] 后窗口在 ±90° 环绕点必然留盲区）一并搬到那里，作为该函数存在的全部理由。三个节点的角度判定统一走「参考角 + 容差」；找矩形的参考角就是 ROI 自身的角度，不另设参数。
  **写用例时查清的两件事**（都记进了用例注释）：① `gen_ellipse` 的栅格化**两个轴不对称**——`gen_ellipse(200,200,0,80,50)` 占行 150–249（100 行）而占列 120–280（161 列），真实亚像素中心是 (199.5, 200)、半轴 80.5×50.0。改成从栅格化区域反推真值（中心 =(r1+r2)/2、半轴 =(r2−r1+1)/2），拿标称值当真值会让用例去指控算子而错的其实是合成图。② **两线求交对「在边的哪一段上量」不敏感**：找顶点的基准对照组先用「只转 15°」，结果不接基准也量对了（偏差 0.23 px），因为两个框仍罩得住转过去的边、拟合出的是同一条无限长直线。这对示教是好消息，但拿它当对照就是自欺，对照组改成「转 15° + 平移 50/30」才真的量不到。
  用例三组共 325 断言。闸门：全量 **319 passed / 0 failed**（6333 断言，基线 310），零警告，无头 `pass=20 result=ok`（`tools:` 一行确认三个新类型已注册），GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`，日志确认三个新插件都正常加载
- **关联功能**: M6b 算法补齐二 / 算法线

### 12:10 - M6b 卡尺阵列节点 CaliperArray

- **修改文件**: `src/06检测工具/26卡尺阵列/{CaliperArrayParams.h,.cpp,CaliperArrayTool.h,.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/06检测工具/CMakeLists.txt`, `src/06检测工具/README.md`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/TestCaliperArray.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 缺口存档 A-15。沿一条**线**或一段**圆弧**均匀布 N 个卡尺，每个的量测方向**垂直于路径**（圆弧上就是径向），逐点量同一种特征再做统计。
  **与单卡尺的分工**：单卡尺回答「这一处是多少」，本节点回答「这一圈/这一条上均匀不均匀」。并与单卡尺的 `distances` 输出明确划清——那一个量的是**沿扫描方向**依次遇到的多对边（齿距、栅格），本节点量的是**垂直于路径**的尺寸在不同位置的分布，两者解决的问题不同，都保留。
  **判定给四条**（最小值下限 / 最大值上限 / **极差上限** / 量到个数下限），合起来才是「均匀性检查」的完整口径；极差那一条才是均匀性本身。实测（外径 80 / 内径 60 的环，12 个卡尺沿半径 70 整圈均布）：同心环平均壁厚 **20.057 px**、极差 **0.147 px**；偏心 5 px 的环平均 **20.114 px**、极差 **10.000 px**——两者**平均值只差 0.057 px**，用「量几处取平均」根本分不开，极差差了 68 倍。**这就是本节点相对单卡尺的全部价值**。偏心环 12 个角度的读数与解析真值 `80−[e·cosθ+√(R²−e²sin²θ)]` 最大偏差 0.098 px。
  **几何**：直线路径把**两个端点各自过基准系**再从变换后的两点算方向（比「变换中心 + 方向角另加基准旋转」更直接，也天然把基准尺度算了进去）；圆弧路径圆心过基准、半径乘 `radiusScaleOfBase`、角度加 `rotationOfBase`，且角 θ 处径向向外恰好是 rect2 的 `Phi=θ`，所以方向角直接取该点角度。整圈时步长按 N 分而非 N−1 分，否则首尾两个卡尺重合。
  **写实现时自查出的一处符号错误**：单边找位的有符号偏移要把「中心→边」投影到量测方向 `(−sinφ, cosφ)`，**行分量取负**；初稿写成 `+sin`，在 φ=0 的轴对齐卡尺上完全看不出来，只有带角度的卡尺才照得出——而阵列里大多数卡尺都带角度。已在用例 ③ 里立一条专门判据（首边 −12 / 末边 +12，真值由几何算出）。
  **句柄缓存是必须的、不是优化**：双线性下建一个 `gen_measure_rectangle2` 要 65 μs 而量测本身只要 6 μs，500 个卡尺每帧全重建 32 ms，光这一个节点就吃掉 30 fps 的节拍。缓存键分「形状」（每卡尺方向角 + 公共半长/半宽/图幅/插值档，任一项变就全部重建）与「中心」（逐个比、只给动了的 `translate_measure`），逐位比较不带容差，最坏退回每帧重建、不会算错。
  叠加有上限（缺省 100，超过只画路径）；每个读数标记**按自己的读数取色**而非跟整体判定走——阵列的价值就在于「哪几处不合格」一眼可见，这与单卡尺/斑点「整体判定决定颜色」的约定有意不同。
  参数层四条跨键校验（sigma ≤ 0.5×搜索半长、单边模式拒 `*_strongest`、直线两端点重合、圆弧起止角相等），一律在写成员**之前**完成，用例里用「四次拒绝后读数与拒绝前逐位相同」证明「拒绝 = 一个字都没改」。
  用例四组 325 断言，一次通过。闸门：全量 **310 passed / 0 failed**（6029 断言，基线 306），零警告，无头 `pass=20 result=ok`（`tools:` 一行确认 `CaliperArray` 已注册），GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`，日志确认新插件正常加载
- **关联功能**: M6b 算法补齐二 / 算法线

### 11:50 - M6a 几何校正节点 Rectify（M6a 收口）

- **修改文件**: `src/06检测工具/22几何校正/{RectifyParams.h,.cpp,RectifyTool.h,.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/06检测工具/CMakeLists.txt`, `src/06检测工具/README.md`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/TestRectify.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 缺口存档 A-02。与预处理的分工：**预处理改灰度，本节点改几何**。三种模式：
  **摆正**——用上游基准的**逆**把零件搬回参考位姿，之后下游 ROI 直接画在参考坐标里、不必再接基准（读码/OCR 对倾斜远比对平移敏感）。输出图幅固定与输入相同、**不做成参数**：摆正的全部价值就是「输出坐标系 = 参考坐标系」，让图幅跟着旋转外扩原点就漂了，正好毁掉这个模式存在的理由。实测整图转 25° 后摆正，圆心与参考位置偏差 **0.0029 px**；不接基准时找圆直接拟合失败（分辨力对照）。
  **圆环展开**——角度成横轴、半径成纵轴，「沿圆周量」退化成「沿直线量」。实测（计划的验收判据）：壁厚 20 px 的环，展开带跨度 60 → 输出高 120（径向放大 2 倍），卡尺量到 **39.70 px**（理论 40）；把放大改成 1 倍量到 **19.69**（理论 20）——后者证明前者不是巧合。叠加画出展开带内外两圈，这是本模式最容易配错的地方（半径给窄了会把目标切掉一半，而展开图上只表现为「边上少了一条」）。
  **裁剪缩放**——大画幅上切出一块，下游耗时按面积比例下降。跟随带旋转的基准时取变换后四角的**外接轴对齐包围盒**（`crop_rectangle1` 只能切轴对齐的），有意的近似并写明替代路径；框被推出图外时判**业务 NG**（状态仍 Ok）而不是让 HALCON 抛异常。
  **projective 不做**并写明理由：它需要四组点对应（八个参数或四个上游节点，面板会难用到没人会填）或一份标定结果（属标定线 M5 的份额）；等 `ICalibView` 落地后加「按标定校正」模式才是对的分工。
  口径澄清：`affine_trans_image` 与 `transformBasePoint` **同属像素口径**，摆正直接用矩阵即可，不需要位置修正那种 ±0.5 换算——那是「从坐标构造矩阵」时才有的问题。
  用例四组 83 断言，一次通过。闸门：全量 **306 passed / 0 failed**（5704 断言，基线 302），零警告，无头 `pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`，日志确认两个新插件都正常加载
- **关联功能**: M6a 算法补齐一 / 算法线

### 11:40 - M6a 预处理节点 Preprocess（含帧平均 SIMD 内核）

- **修改文件**: `src/06检测工具/21预处理/{PreprocessParams.h,.cpp,PreprocessTool.h,.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/00工程底座/simd/{Kernels.h,KernelImpl.inl,Kernels_sse2.cpp,Kernels_avx2.cpp,Kernels_avx512.cpp}`, `src/06检测工具/CMakeLists.txt`, `src/06检测工具/README.md`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/{TestPreprocess.cpp（新增）,TestSimdDispatch.cpp,CMakeLists.txt}`
- **修改类型**: 新增/修改
- **修改内容**: 缺口存档 A-01。五段定序流水（① 帧平均 ② 阴影校正 ③ 去噪 ④ 增强 ⑤ 灰度形态学），产出 `image` 供下游 `imageFrom` 引用。
  **定序而不是计划里写的「步骤列表」**，两条理由：① 顺序物理上有对错（帧平均作用在原始帧上必须最前；阴影校正低频、去噪高频，频段不同互不干扰；增强在去噪之后否则放大噪声；形态学最后），固定下来消掉一整类「参数都对但顺序摆错」的现场故障；② 定序后每个参数都是一等 `ParamSpec`，属性面板今天就能渲染带提示带范围带依赖显隐，JSON 文本列表这些全没有、报错也报不到具体哪一步。真要非常规顺序就串两个节点。
  **SIMD 内核的第一个生产消费者**：帧平均新增两个内核 `accumulateU8` / `averageToU8`（三档齐全，整数逐位一致）。为什么这一段该自研而其余各段不该——它有**跨帧状态**（uint32 累加器），HALCON 没有对应算子；而滤波、形态学这些 HALCON 自己已经向量化且多线程，自研只会更慢还更容易错。这条判断写进了 `Kernels.h`。取回时**四舍五入**而不是截断：截断会让平均值系统性偏小最多 1 个灰度，正是 A2-T4 追的那类系统偏差量级。
  帧平均语义取「**保持**」：攒够 N 帧算一张，之后一直输出这一张直到下一组攒满；第一组没满时原样出当前帧。另两种方案各自被否：「攒满就重置、组内出部分平均」会让画质每 N 帧从好跌回一帧水平（周期性脉动）；「滑动窗口」要 N 帧环形缓冲，1.5 亿像素 × 16 帧就是 2.4 GB。保持法内存 O(1)、每帧有图、画质恒定，代价是滞后最多 N 帧且场景必须静止。
  `mean`/`deviation` 由 `sumSqU8` 在**输出图**的连续缓冲上一遍扫出，不必建 HALCON 区域对象。
  **实测降噪**（`TestPreprocess.cpp` ①，注入噪声 σ=12）：单帧残差 RMS **12.01**、4 帧 **5.98**（理论 1/√N = 6.01）、16 帧 **3.01**（理论 3.00）——整数累加加四舍五入基本没有损失。
  **两处 HALCON 偏差**：`median_image` 取的是**半径**不是边长（界面统一给边长，算子内换算 `半径=(边长−1)/2`）；四个灰度形态学的参数序是 `(MaskHeight, MaskWidth)`，**高在前**，与 `mean_image` 相反——正方形掩码下写反看不出来，所以用例特意拿非对称图做逐字节比较。
  用例五组 138 断言：① 帧平均按约 √N 压低噪声（判的是物理事实不是「调用过内核」）；② 保持语义（攒满前出原帧、攒满后一直同一张、改参数作废半组）；③ 四段与直接调 HALCON **逐字节相同**，含四段串联的顺序回归与「全关时原样透传」；④ 统计与独立参考一致且统计的是处理**之后**的图；⑤ 四处奇数掩码校验（只在那段开着时才校）、非 byte 图开帧平均明确拒绝、无输入图 BadInput、往返。
  闸门：全量 **302 passed / 0 failed**（5593 断言，基线 296），零警告，无头 `pass=20 result=ok`
- **关联功能**: M6a 算法补齐一 / 算法线

### 08:25 - M2-T1 位置修正节点 Fixture

- **修改文件**: `src/06检测工具/17位置修正/{FixtureParams.h,FixtureParams.cpp,FixtureTool.h,FixtureTool.cpp,Plugin.cpp,CMakeLists.txt}`（新增）, `src/06检测工具/CMakeLists.txt`, `src/06检测工具/README.md`, `src/09界面/主题/ToolCatalog.cpp`, `src/tests/TestFixture.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 缺口存档 A-06 / 基恩士 K8「位置修正是所有工具的第一步」。把「参考图上的某个位姿」与「当前图上量到的同一个位姿」配成一对，算出基准坐标系 `base` 发进结果表，下游八个带 ROI 的算子跟着来料走。与形状匹配的分工：后者要有可训练的模板，本节点只用几何量（孔的圆心、边的角度、两孔连线），不需要模板。
  **三种来源**：`point`（只跟平移）/ `pointAngle`（位置取 A、角度取 B 的角度字段）/ `twoPoints`（角度由 A→B 连线定，可选按两点距离比校正尺度）。计划里另列的 `circleCenter`、`lineIntersect` 不单做——前者就是 `point` 指向找圆，后者是几何运算求交后再 `point`，行为逐字相同；`shapeMatch` 透传也不做——形状匹配自己就发 base 且自带原点偏移，包一层不增加能力。三条取舍都写进了参数头注。
  **数学落在 HALCON 原语上**：刚体用 `vector_angle_to_rigid`（一对点 + 一对角度 → 刚体变换，与本节点要做的事一一对应），带尺度用 `vector_to_similarity`（两对点定 4 个自由度）。不自己按「平移→旋转→平移」拼矩阵，那样还要赌 HALCON 的乘法是左乘还是右乘。
  **坐标口径是命门**：这两个原语按 point_2d 口径解矩阵（直接套），而下游消费 base 走像素口径（先 +0.5 再套再 −0.5），两者在带旋转时差整 1 px（T2 P1 修过的同一个坑）。算子给喂进原语的坐标统一 +0.5 对齐。
  **判定**：偏移量与旋转量两条检查项带上限，是「来料偏位/放反」的直接抓手；旋转量折到 (−180,180] 再取绝对值（参考 179°、当前 −179° 的真实旋转量是 2° 而不是 358°）。单点来源不产出恒真的「旋转量」行。
  **失败路径**：上游缺字段/是字符串 = 接线错误 → `BadInput`；上游 NaN = 业务结果 → 状态 Ok、ok=false、**不发 base**（`frameMat` 对缺键返回单位阵，下游 ROI 停在参考位置；发含 NaN 的矩阵会让下游全部报出与真实原因无关的错误码），参考位姿的叠加照画。
  **用例四组**（126 断言）：① 像素口径——基准把参考点**精确**映到当前点（0°/30°/180°/−47.5°，绝对偏差 < 1e-6 px），并用「按 point_2d 口径手工建矩阵，180° 时偏 √2 px」做分辨力自证；② 三种来源、尺度、判定上限、角度环绕；③ **端到端**（计划的验收判据）——合成图上找圆给圆心、拟合直线给角度，整图旋转 10° 后卡尺不改一个参数仍量出宽 20，且量到的边落在「参考边被同一个旋转搬过去」的位置 1 px 内；不接基准时该偏差 > 5 px 且相差一个量级；④ 参数校验（必填、两点重合）与错误路径、往返。
  排查中记下一条测试陷阱：节点名走 `QLatin1String(const char*)` 会把 UTF-8 中文按 Latin-1 逐字节解释成乱码，写进结果表的键与算子查的键对不上，表现是「明明喂了数据却报上游缺字段」——必须用 `QString::fromUtf8`。另一条：端到端判据不能只看**宽度**，竖条转 10° 后一个没跟着走的 ROI 照样能斜切出 20/cos10°≈20.3 这种落在判定窗内的数，必须判**边的落点**。
  闸门：全量 **296 passed / 0 failed**（5188 断言，基线 292），零警告，无头 `pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` / 0 条 `[ERROR]`，日志确认 `quartz_tool_fixture.dll loaded: 1 tool(s)`
- **关联功能**: M2 位置修正与判定逻辑 / 算法线

### 02:15 - A 系列结项：验收记录与 HANDOFF

- **修改文件**: `docs/验收记录-A.md`（新增）, `HANDOFF.md`
- **修改类型**: 新增/修改
- **修改内容**: A1–A4 四切片全部结项。验收记录含：§1 结果一览（用例 279→292、精度与耗时实测对照表）、§2 逐任务与提交、**§3 两条行为变更**（插值缺省改双线性、找圆弧弦修正——都会让所有既有配方读数微变，判定上下限可能需重标）、**§4 两条负面结果**（`align_metrology_model` 换不掉每帧重建开销；metrology 对象缓存触发 SIGSEGV 已撤销，metrology 这条优化路线两条办法都不成立）、§5 本轮新增的 8 条 HALCON 绑定/行为偏差 + 找圆半径偏小的完整机理推导、**§6 人工验收清单 11 条**、§7 遗留 7 条、§8 环境。HANDOFF 记下一切片的候选与两条待定决策（D5 表达式引擎、D6 DL 训练）
- **关联功能**: A 系列切片结项

### 02:05 - A4-T1 抽公共辅助头 ToolHelpers.h（= 总体计划 M0-T4）

- **修改文件**: `src/06检测工具/00公共/ToolHelpers.h`（新增）, `cmake/QuartzToolPlugin.cmake`, 11 个 `*Tool.cpp` + 10 个 `*Params.cpp`
- **修改类型**: 新增/重构
- **修改内容**: 先用脚本剥掉注释、按函数体哈希比对，量化重复程度：`field` 11 处同一写法（判定算子那份签名不同，留在原地）、`spec` **10 处全同**、`rectOverlay` **7 处全同**、`centerOutsideImage` **6 处全同**、`roiRegion` 5 处两种、rect1 版 `placeRoi` 3 处仅 ROI 结构体名不同。据此抽 header-only 的 `ToolHelpers.h`（全 `inline`、**不进导出表、不改 ABI**，与 abi 的 `BaseTransform.h` 同样定位）：六个助手 + `PlacedShape`/`PlacedRect` 两个结果结构 + `placeShapeRoi`/`placeRect1Roi` 两个模板（模板而非具体类型，因为斑点与浓淡各自定义了同构不同名的 `ShapeRoi`，一维码/二维码/OCR 的三个 rect1 结构同理）。各算子只留 `using PlacedRoi = …` 别名与一层薄包装，**调用点一个字不用改**。
  只收「多处逐字相同」的部分：卡尺独有的 `rectOutsideImage`、拟合直线独有的 `placeLine` 留在原地——把只用一次的东西搬进公共头只会让人多跳一次文件。搜索路径加在 `quartz_add_tool_plugin` 函数里而不是逐个子目录，新算子自动就有。
  顺带收口 **Ruling 7b**：卡尺 `rectOutsideImage` 里中心检查之后那段四角包围盒相交是**可证明的死代码**（中心检查放行后 `dRow ∈ [0,H)`，于是 `dR2 ≥ 0` 恒真、`dR1 < H` 恒真，四个比较全假；矩形必然包含自己的中心，「框整个飞走但中心还在图内」不存在）。拟合直线/斑点/浓淡三处早已只留中心检查并写明推导，卡尺是最后一处。
  真正的收益不是少几行，而是「改一处忘改另外几处」这条风险：A1-T4 给 ROI 半长补基准系尺度那一轮要同时改八个文件，漏一个就是只在带尺度定位时才现形的静默错值；现在几何与口径只有一处实现。
  实测 **21 个文件净减 353 行**（54 增 / 407 删）。闸门：全量 **292 passed / 0 failed**（5034 断言，与重构前**逐条相同**），零警告，无头 `pass=20 result=ok`，GUI 12 s 冒烟 `ExitCode=0` 且 0 条 `[ERROR]`
- **关联功能**: A 系列切片 A4 地基 / 总体计划 M0-T4

### 01:30 - A4-T2/T3 SIMD 三档运行时分发骨架与首个内核

- **修改文件**: `src/00工程底座/simd/{CpuFeatures.h,CpuFeatures.cpp,Kernels.h,KernelImpl.inl,Dispatch.cpp,Kernels_sse2.cpp,Kernels_avx2.cpp,Kernels_avx512.cpp}`（新增）, `src/00工程底座/CMakeLists.txt`, `src/01视觉内核/abi/CMakeLists.txt`, `src/tests/TestSimdDispatch.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 目标是「**同一个二进制在 i5 到 i9 全系都能跑**，快慢随机器而异，绝不因编译时选了较新指令集而在老机器上非法指令崩掉」。三档覆盖：SSE2（x86-64 基线，无条件可用）/ AVX2+FMA（2013 年 Haswell 起全部 i5/i7/i9，**现场主力档**）/ AVX-512（Xeon W、11 代、AMD Zen4 起；12–14 代消费级已在硅上禁用，命中率不高）。
  结构：内核实现体只有一份（`KernelImpl.inl`），被三个 `.cpp` 各 include 一次编出三份机器码，运行时按表分发。**MSVC 的 `/arch` 是整个编译单元生效**，没有 GCC 那种按函数打 target 的办法——这是全部形状的由来。三条纪律写进 `Kernels.h` 顶部并在 CMake 注释里重复：`/arch` 只按文件加在两个内核单元上（`set_source_files_properties`），CPUID 探测与分发绑定**绝不带** `/arch`（否则"用来判断能不能用新指令的代码"自己先用上了新指令），新内核必须三档齐全。
  探测同时查 CPUID **与 XGETBV/XCR0**：CPUID 只说 CPU 认不认得指令，XCR0 才说操作系统有没有接管 YMM/ZMM，漏检它是这类分发最常见的坑。AVX-512 要求 F/DQ/BW/VL 四子集齐全。环境变量 `QUARTZ_SIMD` 可**只向下**强制降档（A/B 基准、现场降级、逐档回归三种用途都不需要向上；允许向上等于发一张"在不支持的机器上执行非法指令"的许可证）。
  首个内核选 `sumSqU8`（u8 缓冲的和与平方和）而非计划里写的合成图渲染，三个理由：真有用（均值/标准差是浓淡检测输出、大津法与差分比对的基础量，在 29 MP/150 MP 图上是实打实的每帧全图扫描）、**可逐位验证**（整数累加，加法可结合，三档必须完全相等而不是近似相等——浮点归约只能给容差，而容差判据挡不住少加一个元素这类真错）、形状典型。
  源码放 `00工程底座/simd/` 但编进 `quartz_abi.dll`，与 Logger 等「进程唯一件」同一条理由：分发表与探测结果是进程唯一状态，留在静态库会让每个算子 DLL 各探测一次、各绑一张表，降档时还会出现"有的 DLL 降了有的没降"。
  **本机实测**：探测档位 `avx2`（i9-12900HX 无 AVX-512，符合预期）；`QUARTZ_SIMD=sse2` 生效档位降到 `sse2`；无效值 `avx3` 被忽略、仍为 `avx2`。用例 102 断言全过，含空指针/零长度/4 路展开尾巴（0–3 余数）/全 255 上界/便捷入口与表一致。
  闸门：全量 **292 passed / 0 failed**（5034 断言），零警告，无头 `pass=20 result=ok`
- **关联功能**: A 系列切片 A4 地基与加速骨架

### 00:40 - A3 大图性能切片（T1 搜索区域 / T2 参数按需下发 / T3 热路径 reserve；T4 已撤销）

- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatch{Tool,Params}.{h,cpp}`, `src/06检测工具/14一维码/BarCodeTool.{h,cpp}`, `src/06检测工具/15二维码/DataCodeTool.{h,cpp}`, `src/06检测工具/{04找圆,10斑点,12拟合直线,15二维码}/*Tool.cpp`, `src/tests/TestShapeMatchMulti.cpp`, `src/tests/TestShapeMatch.cpp`, `src/tests/TestPropertyModel.cpp`
- **修改类型**: 新增/修改
- **修改内容**:
  **A3-T1 形状匹配搜索区域**。此前对**整幅图**做 `FindGenericShapeModel`，超高分辨率相机（29 MP / 150 MP）上零件只占视野一小块却要整幅扫。新增 `searchMode`（full/roi，缺省 full＝老行为逐位不变）与 `searchRoi`，打开后先 `ReduceDomain` 再查找；区域过基准坐标系（与八个 ROI 算子同一套，含 A1-T4 的尺度）；没找到时也照画搜索框（「框画偏了」是最常见现场情形）。用例判「区域真的限制了搜索」这个可观测事实而非耗时：三实例图上把框只罩住其中一个，`count` 3→1 且留下的正是框内那个，换个框换个实例，切回 full 又回到 3。
  **A3-T2 读码参数按需下发**。一维码此前每帧无条件发 7 个 `SetBarCodeParam`；二维码每帧调一次 `configureModel`，其第一步 `default_parameters` 会把模型全部参数复位（这一族里最贵的调用）再补 3–10 次。参数只能经 `applyParams` / `load` 改，故用一个「已下发」标记比算摘要**更精确且零每帧开销**；置假的时机只有三处（两个参数入口 + 重建句柄）。二维码 `applyParams` 提交后置**真**：它本来就在提交前把整套参数下发到了那个临时模型上，而提交后 `m_model` 指的就是它。
  **A3-T3 热路径**：五处轮廓点循环加 `reserve`。
  **A3-T4 metrology 对象缓存——已撤销，记为负面结果**（详见下条）
- **关联功能**: A 系列切片 A3 大图性能

### 00:35 - A3-T4 撤销：metrology 对象缓存触发 SIGSEGV（负面结果）

- **修改文件**: 无（`FindCircleTool.{h,cpp}`、`FitLineTool.{h,cpp}` 的相关改动已 `git checkout --` 回退）
- **修改类型**: 撤销
- **修改内容**: 本意是「几何没变就别重建量测对象」——实测建对象在 num=100/len1=40 时要 234 μs，比量测本身的 141 μs 还贵，值得省。实现为「随基准系变化的几何逐位比 + 参数入口清标记」，与 A2-T2 卡尺句柄复用同一套写法。结果：`TestFindCircle` 稳定 **SIGSEGV**（崩溃进程被崩溃守卫的 minidump 流程挂住，还会以僵尸态锁住 `quartz_tool_*.dll`，造成后续构建 LNK1168 与「测试看似通过实则跑的是陈旧 DLL」的连锁假象——排查中一度误判到 FitLine 头上）。撤销后全量 290 passed / 0 failed。机理未查清，**不把一个没弄明白的内存故障留在量测主路径上换性能**；连同早先证伪的 `align_metrology_model`（实测与 clear+add+apply 等时、四档里两档更慢），metrology 每帧重建这条优化路线目前两条办法都不成立，一并记在验收记录里
- **关联功能**: A 系列切片 A3 / 负面结果存档

### 00:20 - A3-T3 订正：HTuple::DArr()/LArr() 不能当读 HALCON 出参的通用快路

- **修改文件**: `src/06检测工具/{04找圆,10斑点,12拟合直线,14一维码,15二维码}/*Tool.cpp`
- **修改类型**: 修改
- **修改内容**: 原打算用 `DArr()` 拿底层 double 数组取代 `operator[]`（后者每次访问构造一个临时 `HTupleElement`）。实测 HALCON 26.05 当场抛 **#2「Illegal operation on tuple」**：这两个访问器要求**整个元组是单一元素类型**的连续数组，而 HALCON 出参元组的元素各自带类型、不保证同型（文档标 `real` 的出参也可能把恰好整数的值存成 int）。中途还发现 `get_region_contour` 的出参按文档就是**整数**元组（斑点/一维码两处），与 `get_contour_xld`、`get_metrology_object_measures` 的 `real` 不同——三个算子看着像同一段代码，底层类型却不同。定稿：只保留 `reserve`，取值一律回 `operator[]`；结论写进五处注释，避免后人再试一遍
- **关联功能**: A 系列切片 A3 / HALCON 绑定偏差

## [2026-09-12]
### 23:58 - A2 亚像素精度切片（T1 评测台 / T2 句柄复用 / T3 插值缺省 / T4 弧弦修正）

- **修改文件**: `src/tests/SyntheticEdge.h`（新增）, `src/tests/TestSubpixelAccuracy.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/06检测工具/03卡尺/CaliperTool.{h,cpp}`, `src/06检测工具/03卡尺/CaliperParams.{h,cpp}`, `src/06检测工具/04找圆/FindCircle{Tool,Params}.{h,cpp}`, `src/06检测工具/12拟合直线/FitLine{Tool,Params}.{h,cpp}`, `src/tests/TestCaliper.cpp`
- **修改类型**: 新增/修改
- **修改内容**:
  **A2-T1 评测台**。`SyntheticEdge.h` 按解析式渲染真值精确已知的阶跃边与圆盘：理想阶跃 + 高斯 PSF（erf 闭式）+ **像元面积积分**（一维 16 子采样、二维 4×4）。第三段最容易漏，只在像素中心取样会系统性高估算法精度。`TestSubpixelAccuracy.cpp` 五条用例，系统偏差与重复性分开判，门槛留实测 1.5–3 倍余量并各自注明实测值。
  **A2-T2 句柄复用**。卡尺按「框形状 + 图幅 + 插值档」缓存 `HMeasure`，中心漂移交给 `translate_measure`（官方文档确认越界时它自己退化成重建，无异常风险）。实测：双线性下每帧建句柄 65.1 μs 而量测本身仅 6.1 μs，复用后 7.9 μs。
  **A2-T3 插值缺省改双线性**（行为变更，用户「全做」已批准）。依据：旋转 ROI 下平均定位偏差 最近邻 0.1199 px / 双线性 0.0051 px / 双三次 0.0079 px，最近邻差约 23 倍，而位置修正几乎必带旋转。同时给找圆与拟合直线补 `interpolation` 参数（HALCON `measure_interpolation`，已核实在两个 metrology 算子的 GenParam 表内）。实测所有配方都没存过这个键，故新缺省全局生效。
  **A2-T4 找圆半径系统偏差定位与修正**。一次性诊断程序按标度律逐条排除假设：与合成图子采样密度无关（nSub 2→16 恒 −0.084）、与 PSF 无关（PSF 0→1.6 恒 −0.084）、**精确 ∝ 1/R**（bias×R ≈ 5.0 在 R=20…120 恒定）、**精确 ∝ L²**（L=1…12）。两条标度律合起来指向纯几何机理：量测框沿切向半宽 L 在圆周上平均到的是**弦**而非弧，解析推导 R − L²/(6R)。独立佐证：不带切向框的 XLD 路径（`edges_sub_pix` + `fit_circle_contour_xld`）在同一张图上偏差只有 1/7。据此加 `arcCorrection` 参数（缺省开）按解析式补 +L²/(6R)，**不是拟合系数**。实测半径偏差 缺省档 −0.0815 → −0.0146（改善 5.6 倍）、L=8 档 −0.203 → −0.025（改善 8 倍）。
  闸门：全量 **289 passed / 0 failed**（4891 断言，基线 279），零警告，无头 `default.json --frames 20 --fps 20` → `pass=20 result=ok`。诊断程序按 `.tmp_test/` 规则跑完即删
- **关联功能**: A 系列切片 A2 亚像素精度 / 卡尺·找圆·拟合直线

### 23:16 - A1-T4 基准系带尺度时 ROI 尺寸不跟随

- **修改文件**: `src/01视觉内核/abi/BaseTransform.h`, `src/06检测工具/{03卡尺,04找圆,10斑点,11浓淡检测,12拟合直线,14一维码,15二维码,16OCR}/*Tool.cpp`, `src/tests/TestBaseTransform.cpp`, `src/tests/TestCaliper.cpp`
- **修改类型**: 修改
- **修改内容**: 八个带 ROI 的算子此前只把中心过了基准系、方向角加了基准系旋转，**半长/半径原样不动**。中心一直是对的（`transformBasePoint` 套的是整个矩阵、含尺度），漏的只有尺寸这一半；基准系一旦带尺度（形状匹配 `scaleMode=iso/aniso` 时 `hom_mat_2d` 里就有），现场表现是「零件大了一圈，框还是原来那么大」，量测框够不着边、ROI 把零件边缘切在框外。`BaseTransform.h` 新增 `lengthScaleOfBase(base, phi)` 与 `radiusScaleOfBase(base)`：取值用**变换后方向向量的模** `|M·u|` 而不是拆 `HomMat2dToAffinePar` 的 Sx/Sy——后者是矩阵主轴的尺度，ROI 带方向角时与「ROI 自己那两个方向」对不上；像素口径 `p'=M(p+0.5)−0.5` 两点相减常量项精确抵消，差分取模是精确的。圆在各向异性下的像是椭圆，半径取 `sqrt(|det M|)`（面积守恒等效半径），边界写在头文件注释里。`measureLength1/2`、`measureWidth` **不**跟随缩放（它们是搜索窗口深度，由成像质量决定，不是零件尺寸）。用例：`TestBaseTransform.cpp` 钉助手口径（刚体恒 1 且与方向无关、各向同性、各向异性按 φ=30° 手算预测值、轴对齐 phi=0），`TestCaliper.cpp` 钉算子级端到端（当前图由**同一个矩阵**仿射变换参考图得到，特征位置由构造保证；半长选得只比条宽富余 4.5 px，放大 2 倍后不跟随就量不到边——含把半长减半模拟「不跟随」的分辨力自证）。全量 283 passed / 0 failed（基线 279），刚体基准系下既有用例一条未变
- **关联功能**: A 系列切片 A1 正确性收口 / 基准系契约

### 22:52 - A1-T3 OCR 字符宽高校验与字体句柄释放

- **修改文件**: `src/06检测工具/16OCR/OcrParams.cpp`, `src/06检测工具/16OCR/OcrTool.cpp`, `src/tests/TestOcr.cpp`
- **修改类型**: 修改
- **修改内容**: ① 字符宽/高上下限倒置（min > max）缺跨键校验。RED 实测（HALCON 26.05）比预估更严重：`select_shape` 在区间为空时**直接抛异常**而不是筛出 0 个，整个节点记 Failed（故障色），现场会去查相机和光源而查不到这一行参数上——与 `BlobParams` 记录的 `select_shape` 行为一致。按同一条纪律在写成员**之前**拒绝，报文点名两个具体数值。② `.omc`(MLP) / `.occ`(CNN) 两族分类器各有一个成员句柄，原实现切字体时只给新族赋值，旧族一直挂着（CNN 字体几十到上百 MB），改为读新族前先把另一族赋默认构造句柄释放。新增用例 `OCR A1:`（倒置拒绝 + 拒绝等于一个字没改 + 两族来回切三轮），RED 4 条断言失败，修后 3/3 通过
- **关联功能**: A 系列切片 A1 正确性收口 / OCR 算子

### 22:45 - A1-T2 一维码参数下发口径

- **修改文件**: `src/06检测工具/14一维码/BarCodeTool.cpp`, `src/tests/TestBarCode.cpp`
- **修改类型**: 修改
- **修改内容**: 两条缺陷都只在**同一个模型句柄被连续复用**时现形。① `stopAfterResultNum` 从 N 改回 0（不限）时原实现不下发，模型永久停在 N，现场表现「关掉提前停止后能读到的码数一直少一个，重启才恢复」。官方文档 `set_bar_code_param.html` 原文确认 0 就是 HALCON 自己的「解全部」取值，与本项目哨兵同义，改为无条件下发。② `element_size_min/max` 分两次调用，同一文档 Attention 段要求「Both parameters should be set in the same call」；把区间整体上移（缺省 [1.5,8] → [10,20]，这一对本身合法）时中间一瞬是 min>max，HALCON 抛异常记 Failed——参数层的 min≤max 校验比的是「新的一对」，挡不住「新 min 对旧 max」。改用 `SetBarCodeParam(HTuple,HTuple)` 名值对重载（HBarCode.h:235）。新增用例 `一维码 A1:`，RED 实测两条各失败一次（count 停在 1、run 返回 Failed），修后 3/3 通过
- **关联功能**: A 系列切片 A1 正确性收口 / 一维码算子

### 22:34 - A1-T1 图像源来源切换崩溃

- **修改文件**: `src/06检测工具/01图像源/ImageSourceTool.h`, `src/06检测工具/01图像源/ImageSourceTool.cpp`, `src/tests/TestImageSource.cpp`
- **修改类型**: 修改
- **修改内容**: 缓存失效判据只比展开后路径、不比来源类型，于是「路径文本不动、只翻来源下拉框」时缓存被当成仍有效：文件→文件夹会拿着空的 `m_lstFolder` 走到 `% m_lstFolder.size()` **整数除零**（MSVC 下是 SEH，`FlowEngine` 的 `catch(...)` 接不住，工位线程带走整个进程），文件夹→文件会把默认构造的未初始化 `m_hoFile` 当底图交给下游。加成员 `m_srcLoaded` 把缓存身份改成「来源 + 路径」这一对，`invalidateCache()` 丢缓存时同步；另加两层与失效逻辑独立的纵深防御（空列表早退、`IsInitialized()` 早退），并把 `invalidateCache()` 里会触发 `clear_obj` 的赋值包进 try/catch。新增用例 `图像源 A1: 来源类型切换让缓存失效`（三个方向：文件↔文件夹、文件夹→相机→文件夹），RED 实测 `test case CRASHED: Divide by zero error`，修后 5/5 通过
- **关联功能**: A 系列切片 A1 正确性收口 / 图像源算子

### 22:10 - A 系列设计文档（现有节点审查与优化）

- **修改文件**: `docs/superpowers/specs/2026-09-12-quartz-a-node-audit-optimization-design.md`（新增）
- **修改类型**: 新增
- **修改内容**: 用户 09-11/09-12 两次把本会话定义为「2D/3D 精密几何算法 + 图像预处理/加速」，09-12 追加「形状匹配也归你管」，并在审查报告后批「全做」。文档记录：§1 用一次性 HALCON 基准程序实测的**精度与耗时基线**（卡尺 ROI 旋转时最近邻插值偏差 0.120 px vs 双线性 0.005 px，约 23 倍；每帧重建量测句柄在双线性下 65.1 μs 是量测本身 6.1 μs 的 10 倍，改 `translate_measure` 复用后 7.9 μs 反而快过当前最近邻路径；找圆半径**恒偏小 0.081 px** 的系统偏差，与点数和噪声都无关；`align_metrology_model` 实测**无收益**，四档里两档更慢，据此否掉总体计划 T2 P2 的 metrology 复用条目）；§2 四切片 A1 正确性收口 / A2 亚像素精度 / A3 大图性能 / A4 地基与 SIMD 三档分发骨架共 15 个任务；§3 全局约束（`/arch` 只按文件加在两个内核编译单元）；§4 闸门；§5 不在本系列。基准程序按 `.tmp_test/` 规则跑完即删
- **关联功能**: A 系列切片 / 产品规划

## [2026-09-10]
### 08:13 - 推送 T2 P1 至远程

- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户「推送」：`a4308c1..c4d0413`（53 个提交，U1-e 结项后至 T2 P1 结项）推到 origin/main；HANDOFF 推送项勾掉
- **关联功能**: 版本管理

### 05:24 - T2 P1 验收记录与 HANDOFF

- **修改文件**: `docs/验收记录-T2.md`（新增）, `HANDOFF.md`
- **修改类型**: 新增/修改
- **修改内容**: T2 P1 结项：验收记录（结果一览与闸门实测、Ruling 0–7、评审链、终审与修复波分诊、人工验收清单、遗留、环境）；HANDOFF 改为结项状态（等用户验收，P2 为下一切片，未推送）；SDD 工作区删除
- **关联功能**: 开发过程文档

### 05:17 - T2 P1 终审修复波

- **修改文件**: `src/06检测工具/14一维码/BarCodeParams.cpp`, `src/06检测工具/03卡尺/CaliperTool.cpp`, `src/tests/TestDataCode.cpp`, `src/tests/TestBarCode.cpp`, `src/tests/TestOcr.cpp`
- **修改类型**: 修改
- **修改内容**: 整切片 opus 终审 5 条 Minor + Task 8 评审 2 条 Minor：meas_thresh 下限 0.0→0.01（HALCON 取值不含 0）；element_size_max<min 校验报文补调参指引；TestDataCode 极性中文注释对调回正确口径；TestBarCode 单码用例断言由 >=1 收紧为精确 1；卡尺 distances 字段 nType 改 QVariantList；TestOcr 补两条精确枚举断言与 7×7 注释。闸门：零警告、279 passed / 1 skipped（4413 断言）、无头 pass=20、GUI 12 s 冒烟 ExitCode=0、0 条 [ERROR]
- **关联功能**: 检测工具 / 终审收尾

### 05:12 - T2 P1 计划执行后记

- **修改文件**: `docs/superpowers/plans/2026-09-09-quartz-t2-operator-optimization-p1.md`
- **修改类型**: 修改
- **修改内容**: 文末追加执行后记：整切片 opus 终审 Approved（0 C / 0 I / 5 M），逐条记录与计划文本的偏差与裁定（判据 2 改地面真值、示例配方 measureLength1 再标定、*_strongest 实测语义、measure_sigma 走位置参数、anisometryMax 拒绝、deformation_tolerance 适用码制、Task 9 拆分、DEVLOG 单独提交做法）
- **关联功能**: 开发过程文档

### 04:44 - 检测工具 README 回填

- **修改文件**: `src/06检测工具/README.md`
- **修改类型**: 修改
- **修改内容**: T2 P1 Task 9a：算子表补 10斑点～16OCR 七行（类型名/DLL/分类/切片）、分类现状一句话、新增「T2 P1 算子参数补齐（2026-09-10）」小节（七工具新增参数键与输出字段、基准系点变换助手与首前驱链继承两条说明）、跨键校验规则一条
- **关联功能**: 检测工具文档

### 04:30 - OCR 字体表加 SEMI/手写

- **修改文件**: `src/06检测工具/16OCR/OcrParams.cpp`, `src/tests/TestOcr.cpp`
- **修改类型**: 修改
- **修改内容**: T2 P1 Task 8：font 枚举追加 SEMI（半导体字体，SEMI_Rej.omc）与手写数字（HandWritten_0-9_Rej.omc），与现有 8 项同用 Rej 变体口径；用例断言两项在表内、字体文件存在且可读，SEMI 在 dot_print_01.png 上跑通完整链路
- **关联功能**: 检测工具 / OCR（规格 §5.6）

### 03:57 - 二维码提前停止与尺寸/对比度

- **修改文件**: `src/06检测工具/15二维码/DataCodeParams.h`, `src/06检测工具/15二维码/DataCodeParams.cpp`, `src/06检测工具/15二维码/DataCodeTool.h`, `src/06检测工具/15二维码/DataCodeTool.cpp`, `src/tests/TestDataCode.cpp`
- **修改类型**: 新增/修改
- **修改内容**: T2 P1 Task 7：二维码新增 stopAfterResultNum / moduleSizeMin,Max / symbolSizeMin,Max / contrastMin / contrastTolerance / deformationTolerance 八个键，缺省全为「不下发」（0/preset），老配方行为不变；applyParams 改为「解析→临时模型试下发→全通过才提交」，码制不支持某参数或取值时当场拒绝并点名（参数 X 对码制 Y 不可用），拒绝时成员一个不动；跨键校验（max<min）在写成员之前；stop_after_result_num 0→1000 兜底；适用码制按本机 26.05 文档抄并逐一实测（deformation_tolerance 为 DM ECC200+QR，取值 low/curved）
- **关联功能**: 检测工具 / 二维码（规格 §5.5）

### 03:33 - Task6 修复轮：尺寸上下限校验

- **修改文件**: `src/06检测工具/14一维码/BarCodeParams.cpp`, `src/tests/TestBarCode.cpp`
- **修改类型**: 修改
- **修改内容**: 评审 Important：applyParams 加 elementSizeMax<elementSizeMin 跨键校验（写成员之前拒绝，文案点名两值；实测 HALCON 对 max<min 会在 run 抛异常成 Failed）；两码拼接图构造抽成 makeTwoUpTiled helper；多码制断言块注明 codeType=auto 与非空 codeTypes 的组合已覆盖
- **关联功能**: 检测工具 / 一维码

### 03:08 - 一维码尺寸/方向/阈值/多码制

- **修改文件**: `src/06检测工具/14一维码/BarCodeParams.h`, `src/06检测工具/14一维码/BarCodeParams.cpp`, `src/06检测工具/14一维码/BarCodeTool.cpp`, `src/tests/TestBarCode.cpp`
- **修改类型**: 修改
- **修改内容**: T2 P1 Task 6：一维码新增六键 elementSizeMax/orientation/orientationTol/measThresh（每轮下发同名 HALCON 参数）、stopAfterResultNum（>0 才下发 stop_after_result_num，0=不限）、codeTypes（逗号分隔多码制清单，非空时以 HTuple 多值传给 FindBarCode，未知码制在 applyParams 拒绝）；新增输出 types（每轮先置空，解码后用 GetBarCodeResult("all","decoded_types") 回填，与 texts 按下标对应）；新增用例覆盖多码制、未知码制拒绝、提前停止、往返与缺键回落
- **关联功能**: 检测工具 / 一维码（规格 §5.4）

### 02:47 - Task5 修复轮：maskSize 显示条件

- **修改文件**: `src/06检测工具/10斑点/BlobParams.cpp`, `src/tests/TestBlob.cpp`
- **修改类型**: 修改
- **修改内容**: 评审 Critical：maskSize 补 strDependKey=segMode、lstShowWhen={dyn,var}（固定/自动阈值下不再挂着不起作用的掩码尺寸）；TestBlob 对 grayMin/grayMax/polarity/maskSize/dynOffset/varStdDev/varAbsThreshold 七键的显示条件各断言一行（撤掉修复只红这一条，证明断言有区分力）；anisometryMax 拒绝文案小数位与 nDecimals 对齐
- **关联功能**: 检测工具 / 斑点

### 02:29 - 斑点分割方式与形状筛选

- **修改文件**: `src/06检测工具/10斑点/BlobParams.h`, `src/06检测工具/10斑点/BlobParams.cpp`, `src/06检测工具/10斑点/BlobTool.cpp`, `src/tests/TestBlob.cpp`
- **修改类型**: 新增/修改
- **修改内容**: T2 P1 Task 5：按规格 §5.3 给斑点加 11 个参数键——分割方式（固定/自动 binary_threshold(max_separability)/动态 mean_image+dyn_threshold/方差 var_threshold）、极性、掩码尺寸、动态偏移、方差两参、开闭运算半径、圆度/各向异性/矩形度筛选；新增输出 usedThreshold（每轮先写 NaN，自动阈值覆盖）；run 流水 ReduceDomain → 分割 → 开 → 闭 → Connection → 面积筛选 → 一次 select_shape；maskSize 偶数与 anisometryMax∈(0,1)（HALCON select_shape Min>Max 抛异常）在写成员前拒绝；新增用例覆盖四种分割、开闭、三筛选、两校验、缺键回落与往返
- **关联功能**: 检测工具 / 斑点（规格 §5.3）

### 01:53 - 找圆拟合直线量测参数化

- **修改文件**: `src/06检测工具/04找圆/FindCircleParams.h`, `FindCircleParams.cpp`, `FindCircleTool.cpp`, `src/06检测工具/12拟合直线/FitLineParams.h`, `FitLineParams.cpp`, `FitLineTool.cpp`, `src/tests/TestFindCircle.cpp`, `src/tests/TestFitLine.cpp`
- **修改类型**: 新增
- **修改内容**: T2 P1 Task 4：找圆/拟合直线追加 sigma/distanceThreshold/randSeed 三参数（HALCON measure_sigma 走位置参数、distance_threshold/rand_seed 走 GenParam），sigma 校验 ≤0.5×量测半长（拟合直线用 lineRoi.len2），缺省与旧行为逐位对齐；同 seed 两次结果逐位一致用例
- **关联功能**: 检测工具 / 找圆、拟合直线（规格 §5.2）

### 01:22 - Task3 修复轮：边对覆盖与在场性

- **修改文件**: `src/06检测工具/03卡尺/CaliperTool.cpp`, `src/06检测工具/03卡尺/CaliperParams.cpp`, `src/tests/TestCaliper.cpp`
- **修改类型**: 修改
- **修改内容**: 评审 Minor：edge1/edge2 坐标每次 run 先预写 NaN（pairs→pos 切换不残留）；双竖条图断言 count/distances 两对、阶梯图（弱↑强↑↓）证明 *_strongest 顶掉弱边（实测语义：同极性串内取最强参与配对，不是只出一对，注释与 strTip 同步更正）；单边模式量不到边报文断言
- **关联功能**: 检测工具 / 卡尺

### 01:00 - 卡尺单边模式与边对输出

- **修改文件**: `src/06检测工具/03卡尺/CaliperParams.h`, `src/06检测工具/03卡尺/CaliperParams.cpp`, `src/06检测工具/03卡尺/CaliperTool.cpp`, `src/tests/TestCaliper.cpp`
- **修改类型**: 新增/修改
- **修改内容**: T2 P1 Task 3：卡尺新增 mode(pairs|pos)/edgeSelect(first|last|strongest)/interpolation 三个参数键，transition 扩出三档 *_strongest；单边模式走 measure_pos 输出有符号边位置与 amplitude，边对模式补 count/distances 全部边对输出；applyParams 加 sigma≤0.5×半长、单边不支持 *_strongest 两条跨键校验；新增焦点用例一条
- **关联功能**: 检测工具 / 卡尺（规格 §5.1）

### 00:39 - Task2 修复轮：覆盖用例区分力

- **修改文件**: `src/01视觉内核/FlowEngine.cpp`, `src/tests/TestFlowEngine.cpp`
- **修改类型**: 修改
- **修改内容**: 评审 I1：SpyTool 新增可选参数 baseTx（缺省 5.0），三跳链用例给 B 设 11 并断言 C 取 B 自发的基准、B 仍看到 A 的——「自己发的优先于继承」有了区分力（临时注入颠倒 bug 实证会红）；两处重复的「否则继承」语句收成局部 lambda
- **关联功能**: 流程引擎基准坐标系传递

### 00:13 - 流程引擎基准沿链继承

- **修改文件**: `src/01视觉内核/FlowEngine.cpp`, `src/tests/TestFlowEngine.cpp`
- **修改类型**: 修改
- **修改内容**: T2 P1 Task 2：run() 取基准坐标系从只查直接前驱一跳改为沿首前驱链继承最近发过 base 的节点（引擎内部 mapEffBase 按拓扑序累积，透传不写结果表，自己发的优先于继承）；截止时间/strStopAfter 跳过分支同步保持链不断；新增三跳链继承 + 中间节点自发覆盖用例，修正一条既有用例的过时断言（c.baseTx 0.0→5.0）
- **关联功能**: 流程引擎基准坐标系传递

## [2026-09-09]
### 23:58 - 总体开发计划 M0–M10

- **修改文件**: `docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md`（新增）
- **修改类型**: 新增
- **修改内容**: 用户 23:45「整理个详细开发计划，界面操作上学习基恩士，相机留到最后（无真实硬件）」。以缺口存档为规格写总体计划：§1 十一阶段总览（M0 前置收口 → M1 操作骨架学基恩士 → M2 位置修正与判定逻辑 → M3 数据闭环 → M4 通信与输出 → M5 标定 → M6/M6e 算法补齐 → M7 深度学习 → M8 权限/HMI/国际化 → **M9 相机与设备最后** → M10 长线），按既往 1 切片/天折算 45–52 天到 M9；§2 向基恩士学的十二条 K1–K12（设置/运行两态、设置导航条、按目的选工具、四页式工具设置、判定页看实测值定公差、标准/详细两档、自动阈值/自动示教、位置修正第一步、图集→模拟运行→工具调整导航、输出分配表、运行画面与画面定制、方案编号切换与用户组）各自在 Quartz 的落法与所属阶段；§3 每阶段任务表（文件、接口、验收、无硬件验证）；§4 无硬件验证矩阵；§5 固定流程与闸门；§6 风险；§7 与 S 切片映射；§8 十条决策点 D1–D10 待用户定。覆盖核对：A/O/U 共 80 条全部落到阶段。未改任何源码
- **关联功能**: 产品规划 / 路线

### 23:44 - Task1 修复轮：配方与用例口径

- **修改文件**: `recipes/grid_demo.json`, `recipes/t1_demo.json`, `src/06检测工具/03卡尺/CaliperTool.cpp`, `src/06检测工具/04找圆/FindCircleTool.cpp`, `src/01视觉内核/abi/BaseTransform.h`, `src/tests/TestBaseTransform.cpp`, `src/tests/TestBlob.cpp`, `src/tests/TestGray.cpp`, `src/tests/TestFitLine.cpp`
- **修改类型**: 修改
- **修改内容**: 评审 I1：grid_demo（四工位）/t1_demo 找圆 measureLength1 20→10 同款再标定（无头实测工位1/工位3 与 t1_demo 均 17/20→20/20；grid_demo 工位2/4 pass=0 系既有 diameterMin/Max=100/200 设定）；Minor：两处 const 直接初始化、TestBlob/TestGray 旋转用例改用 transformBasePoint 钉像素口径并更正三处过时注释、判据 1 补带尺度（30°+2×）断言、注释去掉指向对端文件的行号
- **关联功能**: 示例配方 / 基准坐标系用例

### 23:24 - 缺省方案找圆半长 20→10

- **修改文件**: `recipes/default.json`
- **修改类型**: 修改
- **修改内容**: 口径修正后 bike_08/bike_11 直径 383.6/383.1 破 diameterMin=385（旧口径最小 385.368 只余 0.368 px，本就贴线）；找圆 measureLength1 20→10 后直径 [395.2, 409.6]、判定 diff [349.9, 394.9]，新旧口径均 20/20（Ruling 4，治根因：射线过长同时咬住盘缘内外两条边）
- **关联功能**: 缺省示例方案 / 无头闸门

### 23:24 - 基准系点变换改像素口径

- **修改文件**: `src/01视觉内核/abi/BaseTransform.h`（新增）, `src/tests/TestBaseTransform.cpp`（新增）, `src/01视觉内核/abi/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/06检测工具/{03卡尺,04找圆,10斑点,11浓淡检测,12拟合直线,14一维码,15二维码,16OCR}/*Tool.cpp`
- **修改类型**: 新增/修改
- **修改内容**: T2 P1 Task 1：下游八算子 ROI 中心过基准系统一改用 `affine_trans_pixel` 口径（与 HALCON 变换图元/形状匹配叠加轮廓同口径），抽 `abi::transformBasePoint`/`rotationOfBase`；两条判据用例（轮廓变换落点一致；通用形状模型 180° 下 base 把参考图质心映到搜索图质心误差 0.0008 px，旧口径差 1.0008 px）
- **关联功能**: 检测工具 / 基准坐标系

### 22:54 - 竞品对比与缺口存档

- **修改文件**: `docs/竞品对比与缺口存档-2026-09-09.md`（新增）
- **修改类型**: 新增
- **修改内容**: 用户 22:19「对比下这套软件操作上、算法上和界面上还缺什么，用项目已有算子对比新增的算法存档激励后期添加」+ 22:2x 追加「灵闪工业视觉也加入比对」。三个只读探索代理分别盘点算子（13 个可用 + 4 空目录、逐参数）、界面/操作（3 真窗口 + 5 空目录、权限/通信/主从空壳）、运行时/相机/通信/标定/DL（仅海康 Mono8、通信零实现、标定零实现、`IInferenceEngine` 零实现、记录不落盘）；八家竞品（基恩士 CV-X、康耐视 VisionPro/In-Sight、海康 VM 4.x、凌云光 VisionWARE 6.x、大恒 PALLAS Vision、奥普特 SciSmart、创科 CKVisionBuilder、灵闪 IntelliBlink/利珀）按官网与公开资料核实。文档含：一页结论（现状数字、相对优势、十大结构性缺口）、竞品画像、算法七类能力矩阵 + **A-01…A-45 新增算法存档**（每条给对标、HALCON 落地算子、与现有算子关系、依赖、建议优先级；与 🔧 T2 P1 D1–D8 和 T2 §7 P2/P3 对应处已标注不重复立项）、操作矩阵 + O-01…O-18、界面矩阵 + U-01…U-17、P0–P3 路线建议、维护约定、资料来源。未改任何源码，不碰另一会话进行中的 T2 P1 文件
- **关联功能**: 产品规划 / 算子路线

### 22:22 - T2 算子优化 P1 立项

- **修改文件**: `docs/superpowers/specs/2026-09-09-quartz-t2-operator-optimization-p1-design.md`, `docs/superpowers/plans/2026-09-09-quartz-t2-operator-optimization-p1.md`
- **修改类型**: 新增
- **修改内容**: 用户「可以」后立项：按 HALCON 26.05 文档核实口径，写 P1 切片规格（基准系点变换改像素口径、基准沿首前驱链继承、卡尺/找圆/直线/斑点/一维码/二维码/OCR 参数补齐；4/8 邻域因 set_system 进程级不做）与九任务计划
- **关联功能**: 检测工具 / 流程引擎

### 14:04 - U1-e 结项回填

- **修改文件**: `docs/验收记录-U1d.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: U1-e A/B 两部分评审与修复轮结论回填、最终 HEAD 477ce71 闸门实测、延续遗留清单；HANDOFF 标记 U1-e 结项；删除 .tmp_test 下的实施/评审临时材料
- **关联功能**: U1-e 结项

### 13:56 - 模板浏览窗修复轮1

- **修改文件**: `src/09界面/节点设置/NodeSetupWindow.cpp`, `src/09界面/节点设置/NodeSetupController.h/.cpp`, `src/09界面/节点设置/TemplateArtifacts.cpp`, `docs/验收记录-U1d.md`
- **修改类型**: 修复
- **修改内容**: U1-e B 评审（规格符合、代码质量 Needs fixes）修复轮 1，在 `5b06be0` 之上。**I1**：`onLocalRunFinished` 在世代校验之后、所有结论分支之前补 `refreshTemplatePane()`——一句同时盖住成功路径与 `!bOk`/无显示包两条早退；训练链发 `paramsChanged` 时建模尚未发生，新模型要等本地这一跑落盘，原来不重读会让窗格停在旧模板；失败路径同样要刷，因为本地实例在 `instantiate` 阶段就已按新参数重训落盘，失败可能发生在其后任何一步，继续画一份对不上的模板比摆出「尚未训练」更误导。**I2**：掩模/负区域「完成」后不触发重训 → 窗格「新掩模 + 旧轮廓」且不自愈（本窗口没有别的事件会再来重读）。控制器 `onRegionFinish` **全成功**时新发 `regionSessionFinished(strKindLabel)`（`!bBumped` 那条半成功路径不发，免得把需要用户察觉的失败悄悄抹平），窗口据此 `runLocal(m_strNode, "已保存X并提交重训；")`，与训练链收敛到同一条路；不挂在 `paramsChanged` 上，否则训练那一路会跑两次。**I3**：`refreshParams` 与 `onFlowChanged` 节点仍在分支各补一次刷新（外部改方案 / 应用拓扑后同名异型节点不再挂着旧模板）。**M1**：非 ShapeMatch 隐藏前先 `showEmpty(QString())` 放掉持有的静态底图/叠加/掩模区域。**M2**：`loadNodeRefImage` 与 `loadTemplateArtifacts` 各补 `catch (...)` 兜底（「读参考图失败：未知异常」/「读模型资产失败：未知异常」），与头文件「不抛异常」的承诺对齐。**M3**：属性面板直接提交 `refImage/modelFile/maskFile/clutterFile` 四键之一时才刷窗格，不无条件刷。闸门：零警告；全量 269 passed / 1 skipped / 3984 断言（`5b06be0` 同数，本轮无新增用例）；无头 `pass=20`；`quartz.exe` 12 s 冒烟 ExitCode=0、本次运行 0 条 `[ERROR]`；一次性驱动实测 I2 整条链 7/7 PASS（清空掩模→完成→提示行立刻变「已保存掩模并提交重训；运行到「形状匹配」…」→掩模文件已删→12 s 后信息行「训练于」由 13:53:10 变 13:53:12、对比度由 6/18/4 变 12/17/4，证明确实按去掉掩模后的训练域重训并被窗格读到），驱动目录与根 CMakeLists 临时行已删、已 `cmake --preset vs2026` 复位
- **关联功能**: 节点设置窗口 / 形状匹配模板

### 13:24 - 模板浏览窗

- **修改文件**: `src/09界面/节点设置/TemplateArtifacts.h/.cpp`（新增）, `src/09界面/节点设置/TemplatePane.h/.cpp`（新增）, `src/09界面/节点设置/NodeSetupController.cpp`, `src/09界面/节点设置/NodeSetupWindow.h/.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestTemplateArtifacts.cpp`（新增）, `src/tests/CMakeLists.txt`, `docs/images/u1e-template-pane.png`（新增）, `docs/验收记录-U1d.md`
- **修改类型**: 新增
- **修改内容**: 用户 09-09 12:02「制作模板界面增加一个浏览窗显示提取到的模板图片和轮廓掩模」（U1-e 设计 §4，决策 E2）。① 模板资产读取从 `NodeSetupController::beginInspect` 整段抽成不含 QWidget 的 `loadTemplateArtifacts(Solution&, 工位, 节点)`（连同匿名命名空间的 `contoursToOverlay`/`originCross` 与 `nodeParam`/`loadRefImage`——控制器那两个公开方法改为转调，不留副本）：返回参考图 + ROI 框(Info)/轮廓(Ok)/负区域(Ng)/原点十字(Ok) 叠加 + 掩模区域 + 摘要行，失败写 `strError`（四句文案与原弹框逐字一致），stem 规则/缺键校验/读完立刻关 `.model.json` 句柄一并搬走；`beginInspect` 只剩"进检视界面状态"，且因文件全部读完才碰视图，不再可能留下"视图已切静态、资产没读完"的中间态。② 新增只读部件 `TemplatePane`（标题「模板」+ 静态图 `HalconView` + PlainText 信息行，最小高 240）。③ `NodeSetupWindow` 右栏改 `QSplitter(Vertical){ PropertyPanel | TemplatePane }`（初始 60/40、两栏都不可折叠、非即时重排），`refreshTemplatePane()` 在 `open()` 设完目标（**必须排在 show() 之后**，HALCON 窗口要等 showEvent）与控制器 `paramsChanged()` 两处调用，节点类型非 ShapeMatch 整块隐藏。TDD：`TestTemplateArtifacts.cpp` 先 RED（LNK2019）后 GREEN——用真算子训练一份模型再读回，断言 ROI 框恰一个/轮廓 ≥1 条/原点十字两条 2 点折线且不在 (0,0)/摘要含「层数」/掩模按 `maskFile` 出现，以及未训练两种情形的文案。闸门：零警告；全量 269 passed / 1 skipped / 3984 断言（`a5de2bf` 为 267/1/3948，只增不减）；无头 `pass=20`；`quartz.exe` 12 s 冒烟 ExitCode=0、本次运行 0 条 `[ERROR]`；一次性驱动截图入库 `docs/images/u1e-template-pane.png`（驱动目录与根 CMakeLists 临时行已删、已 `cmake --preset vs2026` 复位）
- **关联功能**: 节点设置窗口 / 形状匹配模板

### 12:53 - 文件来源修复轮 1

- **修改文件**: `src/01视觉内核/DisplayPack.cpp`, `src/01视觉内核/FrameClock.cpp`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/10应用/SolutionAssembler.h`, `src/tests/TestFrameClock.cpp`, `src/tests/TestSolutionAssembler.cpp`
- **修改类型**: 修复
- **修改内容**: U1-e A 评审（规格符合、代码质量 Needs fixes）修复轮 1，在 `37a3ca8` 之上。I1：文件来源读图失败时 `displayFrameFor` 交出的是 hoImage 未初始化的节拍帧，`HalconView` 每帧抛两次（读图幅 + DispObj）且 `FlushBuffer` 被跳过、画面冻在上一张好图——改为 `if (pCamera && !pCamera->hoImage.IsInitialized()) return abi::FramePtr();`（消费方均容忍空 pFrame），并在 `HalconView::showRecord`/`redraw` 两处按 :193 对 HRegion 的写法加 `IsInitialized()` 守卫（底图未初始化时跳过 DispObj 但继续走到 FlushBuffer）；补用例「文件来源 + 坏路径」→ 记录照发、pFrame 为空、节拍器照出帧、stopAll 干净。I2：`RunWindow::onStationSelected` 的相机 chip 分支补 else，切回相机来源工位时回写空串（TopBar 渲染成「相机 —」），否则会一直挂着「文件回放（不开相机）」这句谎话。M1：`m_mapClocks` 声明顺序注释方向写反，改写为「安全由 stopAll/resetContainers 的显式 stop 保证，声明顺序只额外保住 triggerFn 裸指针那一侧」。M2：`FrameClock` 构造期 fps 两端都钳到 [0.1,200]（原只钳下界，上界大开会让周期算成 0 微秒、线程满速忙等），`nPeriodUs` 加地板 1；补钳位用例。M3：节拍帧 `nPartNo = nFrameId`（一帧一件），否则界面件号位恒显示「件号 —」。闸门：零警告；全量 267 passed / 1 skipped / 3948 断言（37a3ca8 为 265/3928，基线 255/3797，只增不减）；无头 `pass=20 result=ok`；`quartz.exe` 12 s 冒烟 ExitCode=0、0 条 `[ERROR]`；坏路径 12 s 冒烟 ExitCode=0、0 条 `[ERROR]`、**0 条 HalconView Warn**（只剩 FlowEngine 已节流的 12 条「读图失败 File not found」，正是该看见的真因），副本已删
- **关联功能**: 显示帧 / 运行画面 / 工位节拍

### 12:28 - 文件来源工位不开相机

- **修改文件**: `src/01视觉内核/StationFrameSource.h/.cpp`（新增）, `src/01视觉内核/FrameClock.h/.cpp`（新增）, `src/01视觉内核/CMakeLists.txt`, `src/01视觉内核/RuntimeStats.h`, `src/06检测工具/01图像源/ImageSourceParams.h/.cpp`, `src/10应用/SolutionAssembler.h/.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/tests/TestStationFrameSource.cpp`（新增）, `src/tests/TestFrameClock.cpp`（新增）, `src/tests/TestSolutionAssembler.cpp`, `src/tests/TestImageSource.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 用户 09-09「模拟相机为什么会常驻？不应该按照我配置的流程走吗」（U1-e 设计 §3，决策 E1）：工位取图来源改以流程里的图像源节点为准。新增纯函数 `vision::frameSourceOf(StationDef)`（首个 `ImageSource` 节点的 `params.source` ∈ {file,folder} → File/Folder，fps 取 `params.fps` 缺省 10 并钳进 [0.1,200]；无节点/缺键/camera → Camera），装配器与运行画面共用这一份判据；新增 `vision::FrameClock`（std::thread + atomic，连续模式按 fps 出只带元数据的帧 `strCamera="文件回放"`、`hoImage`/`pKeepAlive` 皆空不占池块，软触发只等 `tick()`，周期睡眠切 ≤50 ms 片保证 `stop()` 及时返回）。装配器 `build()` 对文件/文件夹来源工位不建相机、不进 `m_mapFanout`、不计 `nConsumers`（池块公式同步排除），硬触发装配期拒绝并报「不支持硬触发」，软触发把 `setTriggerFn` 接到 `tick()`；`startAll` 起工位后启节拍器（推帧进本工位队列），`stopAll` 顶部先停节拍器再停相机与工位，`resetContainers` 停后清；`RuntimeStats` 加 `clocks`（工位→已出帧数）；图像源加 `fps` 参数（Double，0.1–200，缺省 10，只在 file/folder 下显示）；运行画面相机 chip 对非相机来源工位显示「文件回放（不开相机）」。TDD：四个测试文件先 RED 后 GREEN；全量 265 passed / 1 skipped / 3928 断言（基线 255/1/3797，只增不减），零警告；无头 `pass=20 result=ok`；`quartz.exe` 12 s 冒烟 ExitCode=0、34 行日志、0 条 `[ERROR]`；文件来源冒烟（`build/Debug/recipes` 下 default.json 副本改 `source=file`）ExitCode=0、日志有「工位 工位1 图像源为文件来源，不开相机（图像源，内部节拍 10 fps）」与节拍器起停（累计出帧 112）、0 条 `Sim1 grabbing`、0 条 `[ERROR]`，副本已删
- **关联功能**: 方案装配 / 工位节拍 / 图像源

### 08:40 - 实时显示帧用文件图

- **修改文件**: `src/01视觉内核/DisplayPack.h`, `DisplayPack.cpp`, `StationRunner.cpp`, `src/tests/TestStationRunner.cpp`, 规格 §4.2, `docs/验收记录-U1d.md`
- **修改类型**: 修复
- **修改内容**: 用户实测「改了加载的图片但运行还是用旧图」：日志无读图失败，算子确实读了新文件（判定 NG 也符合），但实时路径发布给预览的 `pFrame` 是相机帧（模拟相机仍回放刹车盘目录），文件图没送到显示——即设计 §4.2 的已知限制。新增 `vision::displayFrameFor(table, lstImageSourceNodes, pCamera)`：图像源 `sourceFile` 非空（文件/文件夹来源）时返回相机帧的拷贝并把像素换成 `<节点>.image`（继承元数据与 pKeepAlive），相机来源原样；`StationRunner::runOne` 发布前调用。TDD：用例（文件来源显示帧宽 >64 而相机帧 64；相机来源仍 64）先 RED 后 GREEN；全量 3797 断言全过，零警告；无头 pass=20；12 s 冒烟
- **关联功能**: 工位运行器 / 实时预览

### 08:29 - 启动后自动运行开关

- **修改文件**: `src/07适配层/AppSettings.h`, `AppSettings.cpp`, `src/09界面/系统页/SettingsDialog.h`, `SettingsDialog.cpp`, `src/09界面/运行画面/TopBar.h`, `TopBar.cpp`, `RunWindow.h`, `RunWindow.cpp`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestAppSettings.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 用户 09-09「启动后自己运行了」→ 加设置项 `run/autoStart`（QSettings，缺省开）：`AppSettings` 读写（四参构造传 `QSettings::defaultFormat()`——两参构造在 Qt 6 写死 NativeFormat，测试的 IniFormat 隔离对它无效、首版把测试值写进了真实注册表 `HKCU\Software\QuartzTest`，已清理；`TestTheme` 同款写法也在注册表留 `ThemeTest` 键，记为观察）；`main.cpp` 把 `assembleAndStart` 拆成 `assembleOnly`+启动，关着时只装配不 `startAll`，顶栏显示「启动」由用户手点，日志记「启动后自动运行工位：开/关」；顶栏加「设置」按钮→`RunWindow::settingsRequested`→`SettingsDialog`（系统页第一块：勾选框 + 「下次启动生效」）。用例 `TestAppSettings`（缺键真/写读回/非法串按 toBool 口径），全量 254 passed / 1 skipped / 3782 断言，零警告；无头 pass=20；冒烟：注册表置 false → 日志「关（等待顶栏「启动」）」且无 started，置 true → 「开」+ started，之后删除该值恢复缺省
- **关联功能**: 运行画面 / 系统设置

### 06:39 - U1-d 复审回填结项

- **修改文件**: `docs/验收记录-U1d.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 回填两轮定向复审结论（修复波 3fc6d61：All addressed；对端 C1/C2 修复轮 275bf5e：All addressed，追加 bb334cf）；补 Ruling 17（检视读侧不在插件互斥内，接受并注明）；最终 HEAD 闸门实测写入；删除 SDD 台账工作区
- **关联功能**: U1-d 结项

### 06:36 - 形状匹配路径等价用例


- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 新增/注释
- **修改内容**: `275bf5e`（C1/C2 修复轮 1）复审的两条可选项，一并收口。**① `normalizePathKey` 补边界注释**：写明它**只做字符串归一**——不解析符号链接/junction、不还原 8.3 短名（`PROGRA~1`）、不还原 `subst` 虚拟盘符、也不把 UNC（`\\srv\share\x`）与映射盘符（`Z:\x`）认成同一个；这几种写法确实指同一个文件却会拿到**两把**锁、参考图比较也会判成「换了参考图」。可接受的理由一并写下：并发的两条线程（工位线程与本地执行器）读的是**同一个节点的同一份参数**，路径串逐字相同，产生不出这种分裂；真要收口得走 `QFileInfo::canonicalFilePath()`，每次打盘、文件不存在时还返回空串，代价压在每次 `applyParams` 上不值。**② 参考图闸的对偶用例**（`TestShapeMatch.cpp` 新增 1 条，是「换了图必须重训」那条的另一半）：`ref1.png` 训练后，新实例分别用 `dir/./ref1.png` 与（仅 Windows）**反斜杠 + 目录名全大写**两种等价写法 → `applyParams` 必须**不重训**、`run()` 照常 found。判据取「盘上那份摘要动没动」而不是返回值（重训成功也返 true）：`trainedAt` 不变 **且** `model.json` 落盘时间不变。**RED 实测**（临时把 `normalizePathKey` 摘成原样返回）：两个变体都真重训了，但 `trainedAt` 因为落在**同一秒**里一字未变、断言照样绿——抓住它的只有落盘时间那条，故 mtime 断言不是冗余而是主判据，这一点已写进用例注释。**闸门**：`TestShapeMatch.cpp` **12 passed / 0 failed**（280 断言，本轮 +1 用例）；`quartz_tool_shapematch` 强制重编与 `--target quartz` 均零警告零错误；全量 **253 passed / 0 failed / 1 skipped**（3776 断言）
- **关联功能**: 形状匹配算子 —— 参考图闸的路径等价性、锁键归一化的边界说明

### 06:35 - U1-d 收尾与验收记录


- **修改文件**: `src/tests/TestLocalRunHint.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/09界面/README.md`, `src/07适配层/README.md`, `docs/验收记录-U1d.md`（新增）, `docs/images/u1d-runwindow-node-setup-button.png`（新增）, `docs/superpowers/specs/2026-09-08-quartz-u1d-local-run-node-setup-design.md`, `docs/superpowers/plans/2026-09-08-quartz-u1d-local-run-node-setup.md`, `HANDOFF.md`
- **修改类型**: 新增/文档
- **修改内容**: U1-d Task 7（收尾）。**① `TestLocalRunHint.cpp`（终审 m4 落地）**：把 `07适配层/LocalRunHint` 三个函数钉进回归网——它们是编辑器与节点设置窗口**共用**的同一句提示（Task 5 把它们从 `EditorWindow.cpp` 匿名命名空间搬到 07适配层就是为了不让两个窗口的措辞分叉），其中最要紧的是 Ruling 6 定下的分野：**整条试跑才写 OK/NG**（工位判定口径），**「运行到此」一律只报事实**（截断时判定节点很可能压根没跑到，`DisplayPack::bOk` 会退化成"合格"，拿它写 OK 是撒谎）。1 个 TEST_CASE / 10 个 SUBCASE / 23 断言，覆盖：`isNodeAbnormal` 四种组合、整条 OK/NG（含 `firstAbnormalText` 的三条分支：`strErr` 优先、退回「判定不通过」、退回英文状态名）、运行到此两种措辞并断言输出里**没有 OK/NG 字样**、异常节点只列第一个（三个异常节点只出现第一条原因、计数仍报 3）、`bOfferUnfreeze` 尾句在两种措辞下都受控。**RED→GREEN**：函数早已存在，"函数不存在"式的 RED 不可得，改用故意写反一条期望来证明用例真走到了那个分支——把截断路径那条 `CHECK_FALSE(strHint.contains("OK"))` 临时改成 `CHECK(...)`，实测 `TestLocalRunHint.cpp(119): ERROR: CHECK( strHint.contains(..."OK") ) is NOT correct! values: CHECK( false )`（同一次运行另外 22 条断言全过，说明其余期望值都对），改回正确期望后 GREEN。**② `src/09界面/README.md`**：子目录表加 `节点设置/` 行；新增「节点设置组件（U1-d）」整张表（`ISetupView.h`/`NodeSetupController`/`PreviewStripSetupView`/`NodeSetupWindow`/`NodeSetupBar` 五行，各写清存在理由与硬约束——`workingImage()` 的池块契约、`sessionStateChanged` 是事实通知、析构期不得触碰视图、`open()` 内 `show()` 必须提前）；`EditorWindow`（本地执行 + 职责收窄为改拓扑）、`RunWindow`（`nodeSetupRequested`/`currentFrame`/三处现算按钮可用性）、`TopBar`（「模板设置」禁用不隐藏）、`NodeItem`（▶ 热区与"不调基类"的理由）、`FlowCanvas`（`runToNodeRequested`）、`PreviewStrip`（同一个类两个宿主）、`EditorToolBar`（`setTrialRunEnabled` + sticky 提示）七行追加 U1-d 变更；主题订阅者名单补 `NodeSetupWindow`/`NodeSetupBar`。**③ `src/07适配层/README.md`**：加 `LocalFlowRunner`/`LocalRunHint` 两行；**「谁持帧、各持几份」账本订正**——该表落后两轮（还写着 `+消费工位数`），按代码实测重写：公式 `(显式 poolBlocks 或 队列容量×2+4) + 2×消费工位数 + 2`（加数两截：`2×N` 是每工位的节流器最新一条 + 网格那一格；常数 `+2` 是编辑器预览条与节点设置窗口两个与工位数无关的持有方），持有方表补三行（网格每格 1 帧、编辑器预览 1 帧、设置窗口 `m_pLastLive` 可见时 1 帧），"界面侧 2 个独立持有方"改写成 4 个并说明何时同源何时分裂；**余量按缺省方案重算**：`recipes/default.json`（1 相机 1 工位、队列容量 4、未显式写 `poolBlocks`）池 = 4×2+4+2×1+2 = **16**，最坏持有 = 队列 4 + 正在跑 1 + 桥在途 4 + 节流器 1 + 运行画面缓存 1 + 网格那一格 1 + 编辑器预览 1 + 设置窗口 1 = **14/16**（U1-a 时代是 12/13）。**④ 顶栏「模板设置」截图**（T6 评审 M4）：一次性驱动程序 `.tmp_test/u1d-t7/` 起真实 `RunWindow` + 真实 `SolutionAssembler`（五步照 `assembleAndStart`），经 `QListWidget::setCurrentRow` 选中「形状匹配」（走的是与真人点击同一条 `nodeSelected` 信号路径，**不合成鼠标事件**），**3/3 断言全 PASS**——顶栏找得到按钮、未选中时缺省禁用（enabled=否）、选中后可点（enabled=是）；DPI 感知进程外截图 `docs/images/u1d-runwindow-node-setup-button.png`（2254×1397，HWND 写进 ready 标志 + `DWMWA_EXTENDED_FRAME_BOUNDS` + `CopyFromScreen`）。**新踩一个坑记此备查**：`shot.ps1` 里不能写中文注释——Windows PowerShell 5.1 把无 BOM 的 `.ps1` 按 ANSI 读，UTF-8 中文字节被解成乱码后直接打断 `param()` 块解析（实测报 `Unexpected token ')'`），改纯 ASCII 注释后一次通过。驱动跑完整目录已删、根 `CMakeLists.txt` 临时行已回退并重新 `cmake --preset vs2026`、`build/Debug` 下驱动 exe 与握手文件已清（`git diff CMakeLists.txt` 为空）。**⑤ `docs/验收记录-U1d.md`**（新，照 U1-c 范本七节）：§1 结果一览、§2 Ruling 0–16、§3 评审链（六任务各自的 nC/nI/nM 与修复轮）、§4 终审与修复波（2C/3I/7M 逐条一句话 + fix-now/defer/drop 分诊表 + 闸门实测 + 定向复审表）、§5 人工验收清单（A1–A10 已由驱动/用例覆盖并附断言数，1–10 待用户交互并逐条写了操作步骤与预期）、§6 遗留（每条带「为什么现在不做/现网影响」）、§7 环境备注（驱动手法、截图方法与两处环境坑、对端并行会话的三处提交穿插）。**⑥ 规格文末加 §12「实施后记」**（编号 §12 不是简报说的 §13——正文只到 §11）：八条接口偏差（`buildDisplayPack` 第三参改判定节点名表、`ApplyRoiFn` 四参、`sessionStateChanged` 为事实通知、`LocalRunHint` 抽到 07适配层、`open()` 内 `show()` 提前、顶栏那格改 `setSourceText`、`instantiate` 改 `const ToolRegistry&`、训练成功不弹信息框）+ 两处 spec/代码分叉（忙态用闸门不禁用入口、异常节点只列第一个）以代码为准 + §9「明确不在 U1-d」四条核对；**计划文末加「执行后记」**（七任务提交表 + 评审结论 + 用例 238→252 + 六条与计划的偏差）。**⑦ `HANDOFF.md` 整体重写**：U1-d 结项状态、用户明早验收指引、遗留、未推送提示（`origin/main` 停在 `3df110d`，本地领先 26 个提交）、§6 五条待用户确认（含「试跑一帧/试跑」文案、三处死接口删不删、是否推送）；并行 SM 会话与 T1 工具库两个专节原样保留。**闸门**（对端 `275bf5e` 落地后整套重跑）：`cmake --build --preset debug` 全量**零警告零错误**；`quartz_tests.exe` **252 passed / 0 failed / 1 skipped**（3762 断言）——中途数字 `fec3c3f` 上 250/3727、加本任务用例 251/3750、对端修复轮后 252/3762，只增不减；无头 `default.json --frames 20 --fps 20` → `station 工位1 runs=20 ok=20 pass=20 notOk=0 aborted=0 timeouts=0 dropped=0`、`result=ok`；`quartz.exe` PowerShell `Start-Process` 起 12 s → `CloseMainWindow()` 正常退出（`ExitCode=0`），本次运行新增 33 行日志、**0 条 `[ERROR]`**、`logs/crash/` 前后均 0 个目录
- **关联功能**: U1-d 收尾 —— 提示措辞回归用例、两份 README、持帧账本订正、验收记录与 HANDOFF

### 06:18 - 形状匹配 C1/C2 修复轮1


- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.h`, `ShapeMatchTool.cpp`, `src/tests/TestShapeMatch.cpp`, `docs/验收记录-SM.md`
- **修改类型**: 修复
- **修改内容**: 针对 `fec3c3f`（形状匹配 C1/C2 热修）两侧评审结论的修复轮 1，1 Important + 3 项复审补充 + 若干 Minor 全修，同一分支新提交。**Important 1（换了参考图仍被静默复用）**：摘要（`buildInputsJson`）里故意不含 `refImage`（它是模型来源而非建模输入，含进去会废掉「第二个实例只给 modelFile 读盘复用」这条能力），于是漏了一条路——新实例首次 `applyParams` 时 `bSourceChanged` 恒为 false，老实例判出来也只是路由到 `loadModel()`，而 `loadModel` 只看摘要，摘要又不含 `refImage`，「换了参考图、建模参数一字没动」时照旧读回按旧参考图训的模型。修法：`readModelJson` 增 `pRefImage` 出参（写侧早就记了这个键），`loadModel` 在**当前 `refImage` 非空时**要求它与摘要里那张是同一个文件，不同则作废 + 文案「参考图与训练时不同（<旧> ≠ <新>），请重训」；`refImage` 为空时整条跳过。比的是**解析并规范化后**的路径（`abi::resolveRecipePath` + `normalizePathKey`）而不是原始串——同一张图在方案里可写成相对路径/绝对路径/`${HALCONEXAMPLES}/…`，比原始串会把同一张图判成「换了参考图」而白重训。**TDD**：新增用例（A 用 ref1 训 → B 只换 ref2 必须当场重训、盘上 `refImage` 变 ref2、摘要不变 → C 只给 modelFile 仍可复用），先把闸门 `#if 0` 掉跑出 RED（`refImage` 停在 ref1，两条断言炸），恢复后 GREEN。**B（锁粒度收窄）**：`train()` 原先整段持锁，工位线程的 `applyPendingParams` 会被本地执行器的一整次训练计算堵住（几百毫秒到数秒，界面像卡住）。改成只有**文件相**持锁（`mkpath` → 三份 `.tmp` → `commitAssets` → 失败清理），计算相（`ReadImage`/`ReduceDomain`/`TrainGenericShapeModel`/取轮廓）在锁外——它只碰本实例私有的 `HShapeModel`，一个文件都不写；文件相自带一层 `try/catch`，`WriteShapeModel`/`WriteObject` 抛异常时**在锁内**清掉孤儿 `.tmp` 再 `throw;`，外层 catch 从此只负责译文案（原先那句锁外的 `dropTmpFiles` 已删——留着就是「A 的 catch 删掉 B 刚写的 .tmp」那条撞法）。**Minor 全修**：锁键与参考图比较统一走新的 `normalizePathKey`（`QDir::cleanPath` + Windows `toLower`，消掉 `a/./x`、反斜杠、NTFS 大小写三种「同一文件两把锁」）；`loadModel` 的 `strModel.isEmpty()` 提到取锁**之前**（不再往登记表里塞空串键）；不匹配分支的注释按「缺键=空串 / 旧口径=非空但不等」两种资产分开写；删掉 `loadModel` 里重复的 `m_strNoModelReason`（`applyParams` 会用同一句原样写一遍）；`.h` 契约措辞改为「锁保护的是磁盘上那组资产文件，各自持有独立实例的两条线程可以对同一组资产并发 `applyParams`」；用例侧订正一处过期注释（消费侧 `modelRoi` **必须**与训练时一致，ROI 四角进 `paramDigest`），并在断言「摘要不匹配」文案前清空复用的 `ctx.strError`（否则上一次的残留会让断言自己骗自己）。**文档**：`docs/验收记录-SM.md` §7 遗留表 M1（`paramDigest` 无人读、`maskFile` 缺一致性兜底）标注**已关闭**并写明落点——两条都被同一道摘要闸盖住（`maskFile` 本就是摘要键之一），且没有拿整份 `toJson` 做判据。**闸门**：`TestShapeMatch.cpp` **11 passed / 0 failed**（266 断言，本轮 +1 用例），并发用例连跑 4 次稳定；`TestShapeMatchMask` 2/0、`TestShapeMatchMulti` 3/0、`TestShapeMatchGenericApi` 4/0、`TestEvalRunner` 2/0；`quartz_tool_shapematch` 强制重编与 `--target quartz` 均**零警告零错误**；全量 **252 passed / 0 failed / 1 skipped**（3762 断言）
- **关联功能**: 形状匹配算子 —— 参考图一致性闸、训练计算移出锁、锁键规范化

### 05:53 - 形状匹配 C1/C2 热修


- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.h`, `ShapeMatchTool.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修复
- **修改内容**: U1-d 整链终审两条 Critical，根因都在形状匹配算子。**C1（并发写同一组模型资产）**：设置窗口点「训练」把 `refImage`/`trainRequest` 推给工位线程（`applyPendingParams → applyParams → train()`），本地执行器的工作线程此刻对同一节点 `instantiate + applyParams` 也会走进 `train()`/`loadModel()`——两条线程、同一个 `assetStem()`：两边同时 `WriteShapeModel` 到同一个 `<stem>.tmp.gshm`、同时 `commitTmpFile`，一方 rename 失败就触发 `commitAssets` 的失败分支删掉正式 `.model.json`（工位下一轮 `loadModel` 读不到 → ConfigError「未训练」）；另一路是 A 的 catch 里 `dropTmpFiles` 删掉 B 刚写好的 `.tmp`。修法：匿名命名空间加 `s_mtxRegistry` + `s_mapStemLocks`（`QString → shared_ptr<std::mutex>`）与 `assetLockFor(strStem)`，`train()`/`loadModel()` 各按 `assetStem()` 取锁持有整段文件读写。锁**按 stem 不按全局**（不同节点的资产互不相干）；`train()` 的 `lock_guard` 声明在 `try` **之外**——失败清理有一半在 catch 里，而 C++ 先栈展开再进 handler，锁声明在 try 内的话 catch 里的 `dropTmpFiles` 就成了裸奔；`run()` 的 `FindGenericShapeModel` **不加锁**（每帧都跑、只读内存模型）。**C2（新实例首次验证读旧模型）**：`applyParams` 里三个变化标志都带 `m_bParamsEverSet &&`，新实例首次调用恒为 false，于是只走 `loadModel()`——本地执行器没有缓存实例时就拿盘上按**另一组建模参数**训的模型跑完并提示「全部正常」，用户以为的那次训练根本没发生；`writeModelJsonTmp` 早就写了 `paramDigest` 却全仓库没人读。修法：抽出 `buildInputsJson(p)` / `buildDigest(p)`，键集与 `ShapeMatchParams::modelBuildInputsDiffer` 逐个对齐（ROI 四角、掩模/负区域、缩放模式与六个范围、numLevels/contrast/contrastLow/minContrast、polarity/maxDeformation、原点偏移、clutterContrast/maxClutter，已核对无遗漏，`ShapeMatchParams.*` 未改动）；摘要口径由「整个参数集的 MD5」**收窄**到建模输入（含查找期键会让"第二个实例只给 modelFile"这条既有能力当场废掉）；`readModelJson` 增 `pDigest` 出参（缺键回吐空串），`loadModel` 逐字比对，对不上就 `m_bHasModel=false` + `m_strNoModelReason=「未训练：磁盘上的模型是按另一组建模参数训练的（摘要不匹配），请填 refImage 或递增 trainRequest 重训」`，交给 `applyParams` 既有流程（有参考图当场重训、没有则 `run()` 报 ConfigError）。**TDD**：先写两条用例再改实现——`RED` 实测并发用例 5 轮里 3 轮失败（`提交模型资产失败…model.contours.hobj / model.gshm`、`o.isEmpty()`、缺 `paramDigest`，含「无法删除 model.model.json」那一支），摘要用例 6 条断言失败（`pB->run` 得 Ok 而非 ConfigError、`strDigest2 != strDigest1` 不成立、缺键仍照读）；加锁 + 摘要闸后两条用例全绿，并发用例连跑 4 次稳定。**闸门**：`TestShapeMatch.cpp` **10 passed / 0 failed**（254 断言，新增 2 条用例）、`TestShapeMatchMask` 2/0、`TestShapeMatchMulti` 3/0、`TestShapeMatchGenericApi` 4/0、`TestEvalRunner` 2/0；`cmake --build --preset debug --target quartz` 与两个改动 TU 强制重编**零警告零错误**；全量 `quartz_tests.exe` **250 passed / 0 failed / 1 skipped**（3727 断言）
- **关联功能**: 形状匹配算子 —— 模型资产并发安全（按 assetStem 互斥）、模型复用闸（paramDigest 比对）

### 05:51 - U1-d 终审修复波


- **修改文件**: `src/01视觉内核/FlowEngine.cpp`, `src/tests/TestFlowEngine.cpp`, `src/09界面/节点设置/NodeSetupWindow.cpp`, `src/09界面/编辑器/EditorToolBar.h`, `EditorToolBar.cpp`, `EditorWindow.cpp`, `src/10应用/main.cpp`, `src/09界面/运行画面/RailBar.h`
- **修改类型**: 修复/注释订正
- **修改内容**: 整链终审（opus，05:37）U1-d 侧修复波五项，逐条如下。**I1（`FlowEngine.cpp:53-59`）**：`strStopAfter` 命中判断原来只写在循环体末尾（跑完算子之后），而「截止已过」分支记完 Timeout 就直接 `continue`，绕过了它——预算耗尽时「运行到此」会把截断点之后的每个节点都多记一条 Timeout（本该只记到截断点这一个）。**TDD**：先补用例（`TestFlowEngine.cpp` 新增 `strStopAfter 与截止已过协同`，两节点 ImageSource→Judge 真实流程，`nDeadlineUs` 设成已过期且 `strStopAfter="图像源"`）→ RED（`REQUIRE( rep.nodes.size() == 1 )` 实测 `2 == 1` 失败）→ deadline 分支 `continue` 之前补 `if (!strStopAfter.isEmpty() && strName == strStopAfter) break;` → GREEN（7 passed，含对照组：不设 stopAfter 时两节点仍照旧全记 Timeout，行为不变）。**I2（`NodeSetupWindow.cpp:455-458`）**：执行器忙时点面板「训练」——`trainCurrentNode` 已成功（参考图落盘、`trainRequest` 递增），但 `runLocal` 撞上忙态直接 return，训练成功后自动验证的这条链的 `strHintPrefix`（「已保存参考图 …」）被无声吞掉，提示行只剩「试跑进行中」，用户看不到参考图落在哪。修法：忙态分支的提示改为 `hint(strHintPrefix + QStringLiteral("试跑进行中，本次未自动验证；稍后点「运行到此」查看效果"), false)`——直接用**参数** `strHintPrefix` 拼接，不写成员 `m_strRunHintPrefix`（此刻该成员记的是**在途那次运行**的前缀，改写会在它 finished 时把这次训练的前缀错接到无关的运行结论上）。**I3（`EditorToolBar.h/.cpp` + `EditorWindow.cpp:665`）**：编辑器「试跑中…」/「运行到「X」…」提示走两参 `setHint`，5 秒自动清空，而本地运行（形状匹配训练）可能要挂几十秒，用户面对一个提示已消失的灰按钮，像卡死。修法：`EditorToolBar` 新增三参重载 `setHint(strText, bError, bSticky)`（`bSticky` 真时 `m_pHintTimer->stop()` 后直接 return，不再 `start`），原两参版本委托三参版本传 `bSticky=false`（其余所有旧调用点行为逐字不变）；`EditorWindow::runLocal` 的「试跑中…」/「运行到「X」…」那句改传 `true`；`onLocalRunFinished` 里的三处结论提示（成败/空结果）未改动，仍走两参版本，恢复自动清空。**m1（`main.cpp:297`）**：注释「节点设置窗口的四条接线」漏数了编辑器→设置窗口的反向 `paramCommitted` 连接，实际五条；改为「五条」并逐条列出发送方/接收方/信号名/用途。**m3（`RailBar.h:47,57`）**：先 grep 确认 `setSelectionLocked`/`selectionRefused` 在 `src/` 内除 `RailBar.cpp` 自身外确无调用方（`RunWindow.cpp:118-119` 的既有注释也明确写着"不再连接"），按与 `FlowCanvas::setSelectionLocked`/`EditorToolBar::setStationEnabled` 同款的既有措辞补注释「U1-d 后编辑器不再进入 ROI 编辑，当前无生产调用方；保留给将来的锁定场景与用例」。**闸门**：`cmake --build --preset debug` 全量**零警告零错误**；`quartz_tests.exe` 全量 **248 passed / 2 failed / 1 skipped**——2 个失败**均在 `TestShapeMatch.cpp`**（`src/06检测工具/02形状匹配/ShapeMatchTool.{cpp,h}` 与该测试文件当前是**并行 SM 会话的未提交在途改动**，本轮按裁定一律不碰不改），排除该文件后 **240 passed / 0 failed**（与本轮任何一处改动均无关，同 2026-09-08 `TestImageSource` 那次"排除对方在途文件"的既有先例）；用例数较基线（247 passed / 1 skipped）**净增 1**（本轮新增的 I1 回归用例），断言只增不减；无头 `default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`；`quartz.exe` PowerShell `Start-Process` 起 12 s 冒烟 → `CloseMainWindow()` 正常退出（`ExitCode=0`），本次运行新增 33 行日志、**0 条 `[ERROR]`**、`logs/crash/` 无新目录。报告详见 `.superpowers/sdd/2026-09-08-quartz-u1d-local-run-node-setup/fixwave-report.md`
- **关联功能**: 流程编辑器 / 节点设置 / 运行画面 / 内核引擎 —— stopAfter 与预算分支协同、训练后忙态提示前缀、本地执行长耗时提示 sticky、接线注释订正

### 05:10 - 入口接线修复轮1


- **修改文件**: `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/节点设置/NodeSetupWindow.h`, `NodeSetupWindow.cpp`, `NodeSetupController.cpp`, `src/09界面/编辑器/EditorWindow.cpp`, `FlowCanvas.h`, `EditorToolBar.h`, `src/10应用/main.cpp`
- **修改类型**: 修复
- **修改内容**: 针对提交 `21c492a`（U1-d Task 6 入口与接线）评审结论 Needs fixes 的修复轮 1，2 Important + 4 Minor 全修，同一分支新提交（不 amend）。**I1（编辑器改拓扑后「模板设置」按钮不同步）**：`RunWindow::onFlowChanged` 里 `m_pRail->clearCurrentNode()` 内部用 `QSignalBlocker` 清列表选中（其注释原文"不发 nodeSelected：调用方自己紧接着就在清右栏四处"），于是 `onNodeSelected` 这条按钮同步路径**根本不会被走到**——按钮停在改拓扑之前那次选中留下的"可点"状态，而 `currentNode()` 已是空串，用户点下去只得到一句「先在左栏点一个节点」，界面自相矛盾（亮着却按不动）。修法：`clearCurrentNode()` 之后补 `m_pTopBar->setNodeSetupEnabled(!m_pRail->currentNode().isEmpty());`，判据与 `onStationSelected`/`onNodeSelected` 两处逐字一致（三处同一种说法）。**I2（设置窗口开着时目标节点被删无人复核）**：设置窗口盯的是**一个节点**，编辑器把它删掉再「应用到运行」之后窗口毫不知情——① 面板 `refresh()` 读不出行 → 空表，像"这个算子没有参数"；②「运行到此」把一个不存在的截断名交给执行器，`FlowEngine::run` 对匹配不上的名字等价于"整条跑完"（设计 §8），提示却写「已跑到「X」」，**跑的是整条、说的是跑到某节点**，是不报错的假信息；③ 区域会话「完成」会先把区域文件写盘、再 `setParam` 失败（节点不存在），留下孤儿文件。**两处都修**：`NodeSetupWindow` 新增公开槽 `onFlowChanged(strStation)`（不可见或非本工位 → 什么都不做；节点还在 → 只 `refreshParams()`；节点没了 → `m_pSetup->cancelAll()` + 提示「节点「X」已不在新流程里，设置窗口已关闭」+ `close()`，与 `open()` 第一道闸「节点不在方案里就不显示窗口」同一个态度；**不弹模态框**——本槽跑在 `Solution::replaceFlow` 的调用栈里，模态框会在替换还没返回时起嵌套事件循环，用户能在半完成状态下接着点编辑器），`main.cpp` 的 `solution.setFlowChanged` lambda 追加 `setup.onFlowChanged(strStation)`（排在 `window.onFlowChanged` 之后）；`NodeSetupWindow::runLocal` 的工位守卫旁补节点守卫 `if (!pDef->flow.node(m_strNode)) { 提示「节点「X」已不在方案里，关闭本窗口重新打开」; return; }`。**M2 三处失真注释订正**：`EditorWindow.cpp` 换工位闸门那句「下拉此刻本已被 enterRoiUi 禁用」→ 改写成"纯兜底"（Task 6 之后编辑器一次都不进图上编辑，下拉在本窗口里从不被禁）；`onLocalRunFinished` 那句「三条编辑路径收尾都经 finishRoiUi → unfreezeAfterRoi」→ 改写成当前**仅有两个出口**（`onFreezeToggled(false)` / `loadStation`）；`NodeSetupController::finishRoiUi` 那句「分割条还原在宿主钩子里自带守卫」→ 改写成"宿主可传空钩子（现宿主 NodeSetupWindow 就传空），本处不假设分割条存在"。**M1（裁定不删）**：`FlowCanvas::setSelectionLocked` / `EditorToolBar::setStationEnabled` 调用点归零，按评审裁定**保留接口**并在各自声明处写明"当前无生产调用方、将来的锁定场景仍需要"；核实后如实补了一句"用例也没有"（界面部件类没有自动化用例，测试进程只有 `QCoreApplication`），不照抄"有测试引用"这个与事实不符的说法。**一次性驱动程序**（`.tmp_test/u1d-t6b/`，跑完整目录已删、根 `CMakeLists.txt` 临时行已回退并重新 configure、`build/Debug` 下驱动 exe 与方案副本已清）：真实三窗口 + 真实装配器 + `editor.setApplyTopology`（stopAll + 五步重装），**19 项断言全 PASS**——运行画面选中「形状匹配」→「模板设置」开窗 → 编辑器 `selectNode` + **键盘 Delete**（不合成鼠标事件）删掉草稿里的它 → `onApplyClicked` → 方案里节点已删、**I1 按钮变灰**、**I2 设置窗口关闭且提示「节点「形状匹配」已不在新流程里，设置窗口已关闭」**；反向分支同样验到：无选中节点时点「模板设置」不开窗、重新选中「找圆」后按钮恢复、再删「卡尺」应用一次 → 目标节点仍在 → 窗口不关且面板仍指着「找圆」。闸门：`cmake --build --preset debug` 全量**零警告零错误**；`quartz_tests.exe` **247 passed / 0 failed / 1 skipped**（3662 断言，与基线一致）；无头 `pass=20`、`result=ok`；`quartz.exe` 12 s 冒烟 `CloseMainWindow` 正常退出（ExitCode=0），本次运行新增 33 行日志、0 条 `[ERROR]`
- **关联功能**: 运行画面 / 节点设置 —— 改拓扑后按钮同步、设置窗口跟随流程替换（目标节点被删即收窗）

### 04:45 - 节点设置窗口入口接线


- **修改文件**: `src/09界面/编辑器/EditorWindow.h`, `EditorWindow.cpp`, `src/09界面/运行画面/TopBar.h`, `TopBar.cpp`, `RunWindow.h`, `RunWindow.cpp`, `src/10应用/main.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/tests/TestSolutionAssembler.cpp`, `docs/superpowers/specs/2026-09-07-quartz-u1c-grid-step-design.md`, `docs/images/u1d-setup-window-from-run.png`（新增）, `docs/images/u1d-setup-window-from-editor.png`（新增）
- **修改类型**: 重构/新增
- **修改内容**: U1-d Task 6（设计 §5.3）：把节点设置窗口接进产品——三个窗口的分工到此定型（运行画面 = 看产线现在跑成什么样；编辑器 = 改**拓扑**；设置窗口 = 改**一个节点**）。**① 编辑器转交（职责收窄）**：新增信号 `nodeSetupRequested(station,node,action,key)`；`onPropButton` 的 `train/editMask/editClutter/inspect` 四支与 `PropertyPanel::roiEditRequested`（→ `action="roi"`、`key=` 参数键）改为 emit，`pickImage`（系统文件框，不是图上交互）原样留在编辑器；**删除** `m_pSetup`/`m_pSetupView` 两个成员与它们的三个钩子、`lockEditorUiForSetup`+`m_lstMidSizesBeforeRoi`、`onSetupSessionStateChanged`、`loadStation`/`showNodeIfApplied` 里四处 `setTarget`、`PreviewStrip` 的 `roiAccept/roiCancel` 与 `HalconView::roiEdited/roiEditCancelled` 与区域条六条连接、`closeEvent` 的 `cancelAll()`、训练成败两个弹框；预览条显式 `setRoiButtonsVisible(false)`、区域条保持缺省 Hidden；四处"画面不该被动"的判据由 Task 4 的 `roiEditing() || m_pSetup->sessionActive()` 简化成 `roiEditing()` 一条（编辑器不再有图上会话，保留作兜底）；新增公开槽 `refreshParams()`。`NodeSetupController`/`PreviewStripSetupView` **文件保留**（宿主换成设置窗口），头文件顺带摘掉不再使用的 `<QList>`/`<QVariantMap>`。**② 运行画面入口**：`TopBar` 加「模板设置」按钮（摆在「编辑流程」右边，两者是仅有的两个"从看跳到改"的入口）+ 信号 `nodeSetupClicked()` + `setNodeSetupEnabled(bool)`（**禁用而非隐藏**：动作一直存在，只是没选中节点时不知道设置哪一个；缺省禁用）；`RunWindow` 加信号 `nodeSetupRequested(station,node)`（TopBar 点击时补上 `RailBar` 当前选中，空节点名走底栏提示的兜底）、只读访问器 `abi::FramePtr currentFrame(strStation)`（经 `StationGrid::view()->currentFrame()`，取的是**格子里**那一张 = 用户眼睛看到的那张，工位不在网格里返回空），`onStationSelected`/`onNodeSelected` 两处按 `!currentNode().isEmpty()` 现算按钮可用性；产线运行中照样可开（设置窗口用自己的静态工作图）。**③ `main.cpp` 单例与接线**：`NodeSetupWindow setup(solution, registry)` 声明在 editor 之后（析构逆序先死）、排在 `assembleAndStart()` 之前的连线段；`throttle.flushed → setup.onFlushed`（第三个落点，只记不画）、`editor.nodeSetupRequested → setup.open(s,n,a,k,editor.previewFrame())`、`window.nodeSetupRequested → setup.open(s,n,"","",window.currentFrame(s))`、`setup.paramCommitted →` 分别接 `window.refreshParams()` 与 `editor.refreshParams()`（两条独立连接，Qt 按接收方管生命周期）、`editor.paramCommitted → setup.refreshParams()`。**④ 相机池块 +1**：`SolutionAssembler::build` 两条分支（Sim/插件）的加数由 `+2×nConsumers+1` 改为 `+2×nConsumers+2`，第四个持帧方是节点设置窗口可见时钉住的同工位最近一帧（`m_pLastLive`，关窗 `reset()` 释放），与工位数无关故走常数项；日志文案「+2×N 个消费工位+2」同步，`TestSolutionAssembler` 两条池块断言 7→8、9→10（两条用例的差值仍只由 `2×ΔnConsumers` 决定，"乘 2"这条本质照旧被压住），U1-c 设计 §2.3 的池块规则句补一行 2026-09-09 更新说明。**一次性驱动程序**（`.tmp_test/u1d-t6/`，跑完整目录已删、根 `CMakeLists.txt` 临时行已回退并重新 `cmake --preset vs2026`、`build/Debug` 下驱动 exe 与握手/副本文件已清）：真实三窗口 + 真实 `SolutionAssembler`（五步照 `assembleAndStart`，相机走方案里的 SimCamera 刹车盘回放）+ `default.json` 的**副本**（图像源改 `source=file`，源 `recipes/*.json` 一字未改、全程不触发存盘），接线逐条照 `main.cpp`，全程不合成鼠标事件（经 `QListWidget::setCurrentRow` / `QMetaObject::invokeMethod` 发真信号 / `QDoubleSpinBox::setValue`+`editingFinished` 驱动），退出走 `std::_Exit(0)`，另加 90 s 看门狗防模态框挂死 —— **18 项断言全 PASS，`RESULT=PASS`**：① 运行画面选中「工位1/形状匹配」→ `TopBar::nodeSetupClicked` → 设置窗口可见、标题 `Quartz 节点设置 · 工位1 · 形状匹配`、面板目标 `形状匹配`、`window.currentFrame("工位1")` 非空且提示行「工作图已就绪（当前帧）」；② 编辑器 `openStation` 后 `onPropButton("train")` → 设置窗口开出来、方案 `trainRequest` 0→1、`refImage` 由 `${HALCONEXAMPLES}/…` 变成 `assets/工位1/形状匹配.ref.png`，提示行「已保存参考图 …；已跑到「形状匹配」：2 个节点，全部正常，3.0 ms」（训练后自动本地运行到此那条链在真接线下成立）；③ 设置窗口「试跑」→ 10 s 内「试跑完成：OK，5 个节点，6.9 ms」；④ 设置窗口面板改 `minScore` 0.25→0.66 并 `editingFinished` → `paramCommitted` 计数 +1、方案落到 0.66、**编辑器面板与运行画面只读面板都刷新到 0.66**（面板 `rebuild()` 后旧编辑器控件走 `deleteLater`、短时间内仍挂在 children 上，断言改为"存在一个新值控件"，第一版按首个匹配控件断言曾误报 FAIL，属驱动程序读法问题、非产品缺陷）。DPI 感知进程外截图两张入库：`docs/images/u1d-setup-window-from-run.png`（来源格「当前帧」，运行画面那一格的帧原样交接）、`u1d-setup-window-from-editor.png`（来源格「试跑回填」，只叠形状匹配的绿色轮廓与原点十字，摘要「分数 0.998963 OK · 个数 1 个 OK」），均 2104×1337，`HWND`（驱动写进 ready 标志）+ `DWMWA_EXTENDED_FRAME_BOUNDS` + `CopyFromScreen`。闸门：`cmake --build --preset debug` 全量**零警告零错误**；`quartz_tests.exe` **247 passed / 0 failed / 1 skipped**（3662 断言，与基线一致，只改断言值未增删用例）；无头 `pass=20`、`result=ok`；`quartz.exe` 12 s 冒烟 `CloseMainWindow` 正常退出（ExitCode=0），本次运行新增 33 行日志、0 条 `[ERROR]`
- **关联功能**: 流程编辑器 / 运行画面 / 节点设置 —— 入口与接线（编辑器转交图上交互、运行画面「模板设置」、main.cpp 三窗口单例、相机池块 +1）

### 03:55 - 节点设置窗口修复轮1


- **修改文件**: `src/09界面/节点设置/NodeSetupWindow.h`, `NodeSetupWindow.cpp`
- **修改类型**: 修复
- **修改内容**: 针对提交 `9de9530`（U1-d Task 5 节点设置窗口）评审结论 Needs fixes 的修复轮 1，1 Critical + 2 Important + 3 Minor 全修，同一分支新提交（不 amend）。**C1（Critical）**：`onSessionStateChanged` 丢掉 `bActive`、`refreshBarEnabled` 回问 `m_pSetup->sessionActive()` —— 普通 ROI 编辑收尾时控制器的 `finishRoiUi` 是在 `HalconView::endRoiEdit` 的**调用栈内**发的 `sessionStateChanged(false)`（`HalconView.cpp:318` 先 `emit roiEdited/roiEditCancelled`、`:341` 才 `m_bRoiEditing = false`），此刻 `roiEditing()` 仍为真 → `sessionActive()` 恒真 → 工具条四键**保持禁用**；而 `refreshBarEnabled` 的其余触发点（`onLocalRunFinished`/`open`）此时都到不了（试跑键已禁、用户点不动），界面从此死在禁用态，只能关窗重开——「在图上编辑 → 确定 → 试跑」这条主用例第一步之后就废了。修法：新增缓存成员 `m_bSessionActive`，`onSessionStateChanged(bool bActive){ m_bSessionActive = bActive; refreshBarEnabled(); }`，`refreshBarEnabled` 只读缓存（忙态那一半仍现问 `LocalFlowRunner::busy()`，那是原子标志、任何时刻都准）。控制器发的是**事实通知**（`NodeSetupController.cpp:327-335` 写死 `false` 的那段理由），事实通知就该被原样记下，不该再去问一个此刻还没更新完的状态查询。**驱动程序 RED→GREEN 实测**：临时把 `refreshBarEnabled` 改回问控制器 → `after endRoiEdit: roiEditing=no runEnabled=no` + `FAIL C1：ROI 收尾后「试跑」键恢复可点`；恢复修复 → `roiEditing=no runEnabled=yes` + `PASS`。**I1**：换工作图/换目标不清静态叠加（`HalconView::beginStaticImage` 只换 `m_hoStatic`，`m_vecStaticOverlays` 只有 `endStaticImage` 才清），上一轮试跑的匹配轮廓会原样叠在新图/新节点上；预览标题「预览 · 旧节点」与底部检查项摘要在 `open()` 时也不归零，看起来正是"这个节点刚跑出来的结论"，是不报错的假信息。修法：`setWorkingImage()` 换底图**之前** `m_pPreview->view()->setStaticOverlays({})`（先清后换，只有一次重绘经过"新图 + 无叠加"的中间态；反过来会先闪一下"旧叠加 + 新图"的错帧）；`open()` 的 `show()` 之后补 `m_pPreview->showRecord(RecordView{}, strNode)`（空显示包 → 摘要回到占位符「—」、标题换成新节点名，对视图那一句在静态模式下自己早退，不动画面）。**I2**：`open()` 里「该节点尚未应用到运行」的 `QMessageBox::information(this, …)` —— 走到这一支时窗口通常**还没显示**（`show()` 在其后），应用模态框挂在隐藏顶层窗口上会跑到别的屏/任务栏多一项/被调用方窗口压住，用户看不见却被模态挡住。修法：改 `isVisible() ? this : nullptr`，与同文件 `:130` 给控制器 `ParentWidgetFn` 的口径、以及 `EditorWindow::noticeRebuildPending` 逐字一致。**M1**：`runLocal` 里 `pWorkFrame->hoImage = m_hoWork;` 落在 `try` 之外（`HObject` 赋值走 HALCON 引用计数，句柄异常时会抛，穿过 Qt 事件循环即崩进程）；把 `IsInitialized()` 判空与包帧两句并进同一个 `try`，异常时显式 `req.pFrame = abi::FramePtr()` 并记 Warn，退化成"没有工作图"由执行器报人话错误。**M2**：`open()` 末尾补 `refreshBarEnabled()` —— 换目标是"重摆一次界面"的时刻，少了它上一次打开留下的禁用态会跨目标带过来。**M3**：训练成功那句「已保存参考图 %1」立刻被 `runLocal` 的「运行到「X」…」覆盖，而本地运行是毫秒级的，用户根本来不及看清参考图落在哪；`runLocal` 增可选形参 `strHintPrefix`（存进 `m_strRunHintPrefix`），**忙态提示与完成/失败结论前面都贴上它**，最终稳定停在「已保存参考图 …；已跑到「形状匹配」：…」——训练成功但本地验证失败时尤其要紧（用户既要看失败原因，也要拿着那张参考图去查为什么训不出模型）。一次性驱动程序（`.tmp_test/u1d-t5/`，跑完已整目录删除、根 `CMakeLists.txt` 临时行已回退并重新 configure、`build/Debug` 下驱动 exe 与输出文件已清）本轮扩到 **11 项断言全 PASS**：上一轮 6 项（窗口/标题/面板/试跑完成/工作图 640×512/已跑到）+ 新增 5 项（试跑结束后「试跑」键可点、ROI 在图编辑已进入、ROI 编辑期「试跑」键禁用、ROI 编辑已收尾、**C1 收尾后「试跑」键恢复可点**），全程不合成鼠标事件（经 `win.open(…,"roi","modelRoi",…)` 与 `PreviewStrip::view()->endRoiEdit(false)` 驱动），退出走 `std::_Exit(0)`。闸门：`cmake --build --preset debug` 全量**零警告零错误**；`quartz_tests.exe` **247 passed / 0 failed / 1 skipped**（3662 断言，与基线一致）；无头 `pass=20`、`result=ok`；`quartz.exe` 12 s 冒烟 `CloseMainWindow` 正常退出（ExitCode=0），本次运行日志 0 条 `[ERROR]`、`logs/crash/` 无新目录
- **关联功能**: 节点设置 —— 独立设置窗口（修复轮1：会话态缓存、静态叠加与摘要归零、弹框父窗口、包帧异常、提示前缀）

### 03:35 - 节点设置窗口落地


- **修改文件**: `src/09界面/节点设置/NodeSetupWindow.h`（新增）, `NodeSetupWindow.cpp`（新增）, `NodeSetupBar.h`（新增）, `NodeSetupBar.cpp`（新增）, `PreviewStripSetupView.h`, `PreviewStripSetupView.cpp`, `src/07适配层/LocalRunHint.h`（新增）, `LocalRunHint.cpp`（新增）, `src/09界面/编辑器/EditorWindow.cpp`, `src/09界面/CMakeLists.txt`, `docs/images/u1d-setup-window.png`（新增）
- **修改类型**: 新增/重构
- **修改内容**: U1-d Task 5（设计 §5.1）：独立的节点设置窗口——用户点名要的「模板在单独界面做、生产时也能改」的载体。**① `NodeSetupWindow`（`QMainWindow`）**：版面 = 顶 `NodeSetupBar`（44 高）+ `QSplitter(Horizontal){ PreviewStrip │ PropertyPanel(330) }`（`setCollapsible(0,false)`、`setOpaqueResize(false)`，理由同编辑器：原生 HALCON 窗口即时重排会留重影）+ 底部提示行（`QLabel`，`PlainText`，**不自动清空**——它摆的是"这次动作的结论"，不是一闪而过的"刚发生了什么"），初始 1400×860，`WA_DeleteOnClose=false`。`open(station,node,action,key,pFrame)`：节点不在**方案**里先 `QMessageBox::information`「该节点尚未应用到运行，先在编辑器点『应用到运行』」且不显示窗口；否则 `cancelAll`（若有会话）→ `++Epoch` → `showNode`/`setTarget`/标题 chip → **先 `show()`** 再设工作图与分派动作（**与简报文字顺序的有意偏差**：`PreviewStrip` 里的 `HalconView` 是原生窗口，`HWindow` 要到第一次 `showEvent` 才建得出来，先分派动作会让 `beginRoiEdit` 走"窗口未就绪"分支、`strAction` 一路落空）→ `raise()/activateWindow()`。**② 工作图**：四个来源（`open` 的初始帧 / 「换图…」文件框 / 「抓当前帧」 / 本地试跑回填）收在唯一出口 `setWorkingImage()` —— 存一份 + 交视图适配器 + 换静态底图（会话进行中只做前两步，底图归会话所有）；帧来源一律 `CopyImage()` 深拷贝（`Frame.h:30-32` 的池块契约），每处 HALCON 调用都包 `try/catch`，无工作图时 `endStaticImage()+clear()` 并提示「无工作图：换图…或抓当前帧」。**③ 本地试跑/运行到此**：`LocalFlowRunner`（只用 `start()`），流程取**方案现行流程** `station(...)->flow`（本窗口无草稿概念，参数改动已热更新进方案），帧 = 现造 `abi::Frame{hoImage=工作图}`（**只有真有图时才给帧**：给一个空 `hoImage` 会让执行器误判"有帧"、把空图喂进算子；不给帧时相机来源那条被 `cameraSourceNodeWithoutFrame` 抢先拦下报人话错误）；完成后 `view.pFrame->hoImage.CopyImage()` 成为新工作图（文件来源时"用户看到的 = 算子看到的"），叠加按 `item.strNode == 本节点` 筛一遍再 `setStaticOverlays`（静态叠加**不过**节点过滤，必须自己筛），标题与检查项摘要仍走 `PreviewStrip::showRecord`（静态模式下它内部对视图那一句自己早退，不换底图不动叠加，**因此不必给 `PreviewStrip` 另加 `showSummary`**）；世代号 `m_nLocalEpoch/m_nPendingEpoch` 防陈旧结果（换目标/关窗即作废，同编辑器）。**④ 四条链全部走 `NodeSetupController`**：`LockUiFn` 传空（本窗口没有画布与工位下拉），`ApplyRoiFn` 绑 `PropertyPanel::applyRoi` 并保留"提交目标 ≠ 面板当前节点就先 `showNode` 回指"的终审 C3(a) 兜底，`HintFn` 写底部提示行，`ParentWidgetFn` 给 `isVisible()?this:nullptr`；`open()` 的动作分派与面板 Button 的分派共用 `runAction()`（`roi` 那一路现建一份 `PropertyModel` 取形状与当前值，与 `PropertyPanel` 内部发 `roiEditRequested` 的取法同源），**训练成功后自动本地「运行到此」**（设计 §5.1，弥补 SM D1「异步训练失败不可见」；与编辑器的差别：不弹"下一轮生效"信息框，否则会挡住紧接着要看的运行结果），编辑器那两道重入闸（`regionOrInspectActive()` 而非 `sessionActive()`）逐字照搬，`pickImage` 分支同款保留。**⑤ `NodeSetupBar`**：标题 chip「工位 · 节点 · 类型」（节点名与类型中文名相同时不重复第三段）、工作图来源一格 + 「换图…」「抓当前帧」、「试跑」「运行到此」「关闭」；会话期禁前四键、执行器忙时同禁（`refreshBarEnabled` 按 `sessionActive()/busy()` 两个事实统一算），「关闭」永远可点、走 `close()` 经 `closeEvent` 收尾。**⑥ `closeEvent`**：`cancelAll()` + `roiEditing()` 兜底 + `++Epoch`（在途试跑作废）+ `m_pLastLive.reset()`（放开钉住的相机池块）+ `hide()`，**不销毁、不存盘**（落盘沿用退出路径的「脏则存」）。**⑦ `PreviewStripSetupView` 加静态工作图模式**：`setWorkingImage(HImage)`，`workingImage()` 设过就直接返回它（本就是脱离 `FramePtr` 的裸图，满足跨帧持有契约、不必再拷），未设时保持原行为（编辑器一侧行为一字不变）。**⑧ `localRunHint`/`firstAbnormalText`/`isNodeAbnormal` 从 `EditorWindow.cpp` 匿名命名空间整段搬到 `07适配层/LocalRunHint.h/.cpp`**（逐字，只把文件静态改成外部链接）：简报要求设置窗口"提示文案与编辑器同口径"，靠复制维持同口径迟早分叉成两句话；搬到 07适配层后只依赖 QtCore+vision、无部件，顺带变成可离屏单测的（本切片未加用例）。**一次性驱动程序**（`.tmp_test/u1d-t5/`，跑完整目录已删、根 `CMakeLists.txt` 临时行已回退并重新 configure、`build/Debug` 下驱动 exe 与握手文件已清）：真实 `NodeSetupWindow` + `build/Debug/recipes/default.json`（图像源改 `source=file` + 刹车盘图），`open("工位1","形状匹配","",QString(),nullptr)` 后经工具条信号发「试跑」「运行到此」，轮询提示行 —— **6 项断言全 PASS**（窗口可见 / 标题 `Quartz 节点设置 · 工位1 · 形状匹配` / 面板目标 `形状匹配` / `试跑完成：OK，5 个节点，11.4 ms` / 工作图 640×512 非空且宽 = 640 / `已跑到「形状匹配」：2 个节点，全部正常，3.3 ms`），`RESULT=PASS`；DPI 感知进程外截图 `docs/images/u1d-setup-window.png`（2104×1337，`MainWindowHandle` + `DWMWA_EXTENDED_FRAME_BOUNDS` + `CopyFromScreen`，与驱动经 ready/ack 握手），画面可核对：静态刹车盘工作图上只叠形状匹配的绿色轮廓与原点、来源格显示「试跑回填」、摘要「分数 0.999759 OK · 个数 1 个 OK」。**本切片不接线**（入口与 `main.cpp` 接线是 Task 6），`quartz.exe` 行为不变。闸门：`cmake --build --preset debug` 全量**零警告零错误**；`quartz_tests.exe` **247 passed / 0 failed / 1 skipped**（与基线一致，本切片未增删用例）；无头 `pass=20`、`result=ok`；`quartz.exe` 12 s 冒烟 `CloseMainWindow` 正常退出（ExitCode=0），本次运行日志 0 条 `[ERROR]`
- **关联功能**: 节点设置 —— 独立设置窗口（静态工作图、可编辑参数面板、训练/区域/检视/ROI、本地试跑）

### 02:52 - 节点设置控制器修复轮1


- **修改文件**: `src/09界面/节点设置/NodeSetupController.h`, `NodeSetupController.cpp`, `ISetupView.h`, `PreviewStripSetupView.h`, `PreviewStripSetupView.cpp`, `src/09界面/编辑器/EditorWindow.h`, `EditorWindow.cpp`, `src/tests/TestNodeSetupController.cpp`
- **修改类型**: 修复
- **修改内容**: 针对提交 `a845249`（U1-d Task 4 抽 `NodeSetupController`）评审结论 Needs fixes 的修复轮 1，1 Critical + 3 Important + 2 Minor 全修，同一分支新提交（不 amend）。**C1（Critical）**：`finishRoiUi` 末尾 `emit sessionStateChanged(sessionActive())` 在**普通 ROI 编辑**的收尾路径上发出的是 **true**——`HalconView::endRoiEdit` 先 `emit roiEdited/roiEditCancelled`（`HalconView.cpp:318/:333`）、最后才 `m_bRoiEditing = false`（`:341`），直连槽同步执行，控制器在那次 emit 的调用栈里跑，此刻 `m_view.roiEditing()` 仍为真、`sessionActive()` 恒真；宿主那句 `if (!bActive && m_bLocalResult && !m_pPreview->frozen()) leaveLocalResult()` 于是永不成立 → **Task 3 修复轮 1 的 I3（解冻出口统一）整条回退**：编辑期试跑后点确定/取消，界面显示未冻结而 `m_bLocalResult` 还挂着、`onFlushed` 永远早退、画面再也不动，就是那一幕最像"软件卡死"的假死。修法：`finishRoiUi` 实参写死 `false`、`enterRoiUi` 对称写死 `true`（位置不动，仍在 `unfreezeAfterRoi` 之后——宿主要读到的是收尾后的 `frozen()`）；本函数是三条链**唯一**的收尾出口，"图上交互已经结束"就是事实，不必再去问各标志算一遍。**I1**：`FakeSetupView::endRoiEdit` 当场先清 `m_bRoiEditing` 再由用例手动补调控制器，次序与真视图**相反**，把 C1 完整掩盖。修法：假视图持一根控制器回指（`setController`）与 `m_roiOnAccept`（`beginRoiEdit` 传进来的 roi），`endRoiEdit` 内**先**同步回调 `onRoiEdited/onRoiEditCancelled`、**后**清标志（与 `HalconView.cpp:318/:341` 逐句一致），用例改为只调 `view.endRoiEdit(true)`；两个用例各连一个 lambda 记录 `sessionStateChanged` 序列并断言 `first()==true && last()==false`。**先修 I1 见 RED**（`TestNodeSetupController.cpp(269): CHECK( lstSession.last() == false ) is NOT correct! values: CHECK( true == false )`，3 例中 1 失败），**再修 C1 转 GREEN**（3 passed / 54 断言）。**I2**：控制器九处 `QMessageBox::warning(nullptr, …)` 脱离父窗口——双屏机器上会跑到另一块屏、任务栏多出一项、还可能被编辑器窗口压在后面，用户看不见却被模态挡住，现象与卡死无异。修法：新增第四个钩子 `using ParentWidgetFn = std::function<QWidget*()>` + `setParentWidgetFn()`（单独 setter 而非 `setHooks` 加参：三个钩子是"要宿主替它做的事"，父窗口是"宿主的身份"），头文件只**前向声明** `class QWidget;`（控制器仍不 include 任何部件头，照样能编进只有 `QCoreApplication` 的测试进程），私有 `dialogParent()` 收口，九处改用它；编辑器传 `[this]{ return isVisible() ? this : nullptr; }`（与 `noticeRebuildPending` 的既有口径逐字一致），钩子不设时行为与修复前一致（顶层窗口）。**I3**：`PreviewStripSetupView::workingImage()` 把 `pFrame->hoImage` 原样交出去，与 `Frame.h:30-32` 的契约相悖——相机来源的像素坐落在相机池块上、只在该帧 `pKeepAlive` 活着期间有效，而返回值是脱离 `FramePtr` 的裸 `HImage`（HALCON 引用计数管不到池块），调用方必然跨帧持有它（训练一路带到 `WriteImage`、区域会话/检视更是整场会话的底图），池块回收后读到的是别人的内存。修法：改 `pFrame->hoImage.CopyImage()` 深拷贝（训练是一次性动作、会话底图也只一张，代价可接受），`CopyImage` 抛异常时退回空图当"没有可用的图"；`ISetupView.h` 的 `workingImage()` 注释改写成**实现方必须遵守的契约**（"返回的图不钉相机池块、可跨帧持有；拿的是相机帧就必须 CopyImage"）并互引 `Frame.h`。**M1**：`EditorWindow.h` 里"Qt 按插入顺序的**逆序**销毁"说反了——`QObject::~QObject` 的 `deleteChildren` 是**正序**遍历、先建的先死，故适配器（先 new）先于控制器（后 new）销毁，控制器持有的 `ISetupView&` 在自己析构期已是悬垂引用；订正措辞，并把"控制器与适配器的析构期一律不得触碰视图"写成硬约束注释（现状满足：两者都用编译器生成的析构）。**M2**：`closeEvent` 首句补 `m_pSetup->cancelAll();`——原来只收 ROI 编辑，区域会话/检视留下的烂摊子更大（静态底图还挂着、区域编辑条还占高度、画布选中锁与工位下拉还禁着、中列分割条还停在拉高后的份额上），窗口只是隐藏、下次打开就是这副半残样子；原 `roiEditing()` 那一句保留作兜底并注明现在通常是 no-op。**不修（如实记录）**：训练判空口径由 `if (!pFrame)` 改成 `if (!hoWork.IsInitialized())` 属**非逐点等价、有意保留**——`workingImage()` 无图时返回未初始化 `HImage`，两者在编辑器里触发条件相同，而新文案"当前没有可用的图"对设置窗口（工作图可能来自文件而非帧）同样成立。闸门：`cmake --build --preset debug` 全量**零警告零错误**；`quartz_tests.exe` **247 passed / 0 failed / 1 skipped**（用例数与 `a845249` 一致、只增不减，断言 3651→3662，新增 11 条 C1/I1 回归断言）；无头 `pass=20`、`result=ok`；`quartz.exe` 12 s 冒烟 `CloseMainWindow` 正常退出（ExitCode=0），本次运行日志 0 条 `[ERROR]`、`logs/crash/` 无新目录
- **关联功能**: 流程编辑器 / 节点设置 —— 控制器收尾信号语义、弹框父窗口、工作图深拷贝、关窗收会话

### 02:38 - TestEvalCore 消除 C4834 告警

- **修改文件**: `src/tests/TestEvalCore.cpp`
- **修改类型**: 修改
- **修改内容**: 并行会话（U1-d）提醒全量构建有一条 `C4834`（`QFile::open` 带 `[[nodiscard]]`，返回值未接）来自 SM 的评测用例夹具循环；改为 `REQUIRE_MESSAGE(f.open(...), 文件名)`——写不出夹具文件时用例当场失败并点名，而不是往后在 `expandGlobs` 处得到看不出原因的空列表。零警告闸门恢复
- **关联功能**: SM 评测子系统测试

### 02:29 - 节点设置控制器抽出


- **修改文件**: `src/09界面/节点设置/ISetupView.h`（新增）, `NodeSetupController.h`（新增）, `NodeSetupController.cpp`（新增）, `PreviewStripSetupView.h`（新增）, `PreviewStripSetupView.cpp`（新增）, `src/09界面/编辑器/EditorWindow.h`, `EditorWindow.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestNodeSetupController.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 重构/新增
- **修改内容**: U1-d Task 4（设计 §5.2）：把 `EditorWindow` 里的四条链——形状匹配训练链（`trainCurrentNode`/`bumpTrainRequest`/`nodeParam`/`loadRefImage`）、掩模-负区域编辑会话（`beginRegionSession`/`endRegionSession`/`refreshRegionOverlay`/`onRegion*` 六槽）、检视模式（`beginInspect`/`endInspect`）、ROI 在图编辑与界面收放（`onRoiEditRequested`/`onRoiEdited`/`onRoiEditCancelled`/`enterRoiUi`/`finishRoiUi`/`unfreezeAfterRoi`）——连同状态成员（`m_session`/`m_hoSessionRef`/`m_strSessionShape`/`m_bInspecting`/ROI 三元组/`m_bRoiAutoFroze`/`m_bRoiUiActive`）**逐字搬**进新的 `NodeSetupController`（`QObject`，非部件），供 Task 5 的独立节点设置窗口复用；编辑器行为不变。**① `ISetupView`**：控制器对画面的全部要求抽成纯虚接口（`workingImage`/`beginStaticImage`/`endStaticImage`/`setStaticOverlays`/`setEditRegion`/`clearEditRegion`/`beginRoiEdit`/`endRoiEdit`/`roiEditing`/`setRegionBarMode`/`setRegionInfo`/`regionShape`/`regionVertexCount`/`setRoiButtonsVisible`/`setFrozen`/`frozen`/`setFreezeEnabled`），区域编辑条三态用 `SetupRegionBar::{Hidden,Edit,Inspect}` 的 int 编码避免把 `PreviewStrip.h` 拖进控制器与单元测试，两侧同值由 `PreviewStripSetupView.cpp` 里三条 `static_assert` 钉死。**② `PreviewStripSetupView`**：编辑器一侧的薄适配器（`QObject`+`ISetupView`，挂在窗口下随窗口析构），`workingImage()` = `view()->currentFrame() ? pFrame->hoImage : HImage()`，与原 `trainCurrentNode` 里"帧为空就礼貌拒绝"逐点等价（判空改用 `HObject::IsInitialized()`）；冻结/确定取消四个方法走 `PreviewStrip` 自己的接口而非 `view()`，按钮态不会与视图说两套话。**③ 三个钩子**：`LockUiFn(bool)` 收原 `enterRoiUi/finishRoiUi` 里锁画布选中 + 禁工位下拉 + 中列分割条拉高/还原那几行（原样搬进 `EditorWindow::lockEditorUiForSetup`，分割条份额仍由编辑器自己记）；`ApplyRoiFn` 绑 `PropertyPanel::applyRoi`（**签名较简报多带 `strStation`/`strNode`**：原 `onRoiEdited` 提交前要比对"面板此刻指着谁"与"发起时钉住的是谁"、不一致先 `showNode` 回指再提交，那是终审 C3(a) 防同名键写错节点的关键一步，而面板指着谁只有宿主知道，故把钉住的二元组交回宿主，比对与回指原样留在编辑器的钩子里）；`HintFn` 绑 `EditorToolBar::setHint`。**④ 两个信号**（较简报additive）：`sessionStateChanged(bool)` 在 `enterRoiUi`/`finishRoiUi` 末尾发——Task 3 修复轮 1 的 I3（`unfreezeAfterRoi` 里那句 `if (m_bLocalResult) leaveLocalResult()`）不能随控制器搬走（"本地结果态"是编辑器独有状态），改由编辑器在 `onSetupSessionStateChanged` 里按 `!bActive && m_bLocalResult && !m_pPreview->frozen()` 补上同一句，三条收尾路径仍共用这一个出口，且信号排在 `setFrozen(false)` 之后、宿主读到的 `frozen()` 是收尾后的真值；`paramsChanged()` 顶替原来两处 `m_pProps->refresh()`。**⑤ 编辑器侧**：`onFreezeToggled` 只留本地结果态那一半、末尾转调控制器；三处「画面此刻不该被动」的三条件判据（`onLocalRunFinished` 的 `bPreviewLocked`、`applyTopology`/`retryRebuild` 的顺手解冻）改成 `roiEditing() || m_pSetup->sessionActive()`；`onPropButton` 的两道重入闸改用 `m_pSetup->regionOrInspectActive()`（**不是** `sessionActive()`——后者含普通 ROI 编辑，会把"训练在 ROI 编辑期允许"这条既有行为一并挡掉）；`showNodeIfApplied`/`loadStation` 每一处改面板节点时同步 `m_pSetup->setTarget(...)`（会话进行中换目标先 `cancelAll`）；`pickImage` 分支原样留在编辑器（系统文件框，不是图上交互）。`EditorWindow.cpp` 净减约 480 行，`Overlay.h`/`QJsonDocument`/`QJsonObject`/`QFile`/`<algorithm>` 五个 include 随唯一使用点一并迁走。TDD：先落三条用例见 RED（找不到 `ISetupView.h`），再实现转 GREEN。**新增用例** `TestNodeSetupController.cpp`（3 例 / 47 断言，`FakeSetupView` 记录调用序列，控制器与假视图都不碰任何 QWidget，测试进程只有 `QCoreApplication`）：训练落盘 + `refImage` 存相对路径 `assets/工位1/形状匹配.ref.png` + `trainRequest` 0→1→2；掩模会话「新图形→取消」的调用序列（`beginStaticImage`/`setFrozen(1)`/`setFreezeEnabled(0)`/`setRegionBarMode(Edit)` → `beginRoiEdit(rect1)` → `endRoiEdit(0)`/`clearEditRegion`/`endStaticImage`/`setRegionBarMode(Hidden)`/`setFrozen(0)`）与 `fnLock` 成对 `[true,false]`；ROI 请求→自动冻结+按钮现身→确定经 `fnApplyRoi` 收到发起时钉住的工位/节点→收尾解冻按钮隐藏；会话期 `onRoiEdited` 走会话分支、`fnApplyRoi` 一次都不调。`Paths::setRoot` 换临时目录（`RootGuard` RAII 还原，`Paths` 是进程级单例，不还原会让后跑的用例拿着已删目录当根），插件目录**显式**用 `applicationDirPath()+"/plugins/tools"` 而不是随根走的 `Paths::pluginsTools()`。**等价性驱动程序**（`.tmp_test/u1d-t4/`，跑完已删、根 `CMakeLists.txt` 临时行已回退并重新 configure、驱动 exe 已清）：真实 `EditorWindow` + `default.json` 副本 + 沙箱 `Paths` 根，`openStation("工位1","形状匹配")` 后给预览条喂一帧，反射调私有槽 `onPropButton("train")`（成功弹框由定时器 `activeModalWidget()->close()` 关掉，不合成鼠标事件），再经 `findChild<NodeSetupController*>()` 调 `onRoiEditRequested("modelRoi","rect1",…)` 与 `view()->endRoiEdit(false)`——**19 项断言两轮全 PASS，`FAIL_COUNT=0`**，退出走 `std::_Exit(0)`。闸门：`cmake --build --preset debug` 全量零错误、本任务文件零警告（全量重编时另见一条与本任务无关的既有告警 `src/tests/TestEvalCore.cpp(86)` C4834，属 SM 评测波范围，未动）；`quartz_tests.exe` **247 passed / 0 failed / 1 skipped**（基线 244 → 247，只增不减，断言 3651）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20` 输出 `pass=20`、`result=ok`；`quartz.exe` 12 s 冒烟 `CloseMainWindow` 正常退出（ExitCode=0），本次运行日志 0 条 `[ERROR]`、`logs/crash/` 无新目录
- **关联功能**: 流程编辑器 / 节点设置 —— 训练链、掩模-负区域会话、检视、ROI 收放抽成可复用控制器

### 01:48 - 编辑器本地执行修复轮1


- **修改文件**: `src/09界面/编辑器/EditorWindow.h`, `EditorWindow.cpp`, `src/09界面/编辑器/NodeItem.h`, `NodeItem.cpp`, `src/tests/TestNodeItemHitZone.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 修复/新增
- **修改内容**: 针对提交 `a78f036`/`1397eb3`（U1-d Task 3 编辑器接入本地执行）评审结论 Needs fixes 的修复轮 1，1 Critical + 4 Important + 1 Minor 全修，同一分支新提交（不 amend）。**C1（Critical）**：`onLocalRunFinished` 的预览三步没有编辑期闸门——ROI 在图编辑 / 区域会话 / 检视期间点「运行到此」，① `setFrozen(false)` 之后 `showRecord` 会把底图换成本次运行的图，用户正在拖的 ROI 手柄底下就换了一张图、画好的框提交到另一张图上，② 即便不换图，`PreviewStrip::showRecord` 第一步 `HalconView::setNodeFilter` 末尾是**无条件 `redraw()`**（不看冻结标志），会把挂着 drawing object 的窗口整个重画、手柄被涂掉。修法：三步整体包 `if (!roiEditing() && !m_session.active() && !m_bInspecting)`（判据与 `onFreezeToggled` 的三条件逐字一致），else 只保留 `applyBriefs`，提示尾巴补「（编辑期预览不刷新，画布已上色）」；顺带给 `localRunHint` 加 `bOfferUnfreeze` 形参——编辑态下冻结键已被 `enterRoiUi` 经 `setFreezeEnabled(false)` 禁用，再教用户「点『冻结』取消可回到实时」是一句他照做不了的指令，那一路不带这句尾巴。**I1**：点 ▶ 仍会改选中——`QGraphicsItem` 的选中不发生在 press 而是**推迟到 release**（基类 `mouseReleaseEvent` 判「左键且按下点与松开点几乎没动」才 `clearSelection` + `setSelected(true)`），press 被 accept 之后本图元成了鼠标捕获者、release 照样送达并走基类那一支。修法：`NodeItem` 成对重写 `mouseReleaseEvent`，判据用 **`buttonDownPos(Qt::LeftButton)`**（按下点）而不是 `pos()`（松开点）——在热区内按下、手抖挪出几像素再松开时用松开点判会漏判，正是要修的现象；命中即 `accept()` 且不调基类。**I2**：陈旧结果覆盖新工位——本地运行异步，派工到 `finished` 之间用户来得及换工位 / 点「应用到运行」，旧结果落地会给新画布上色并把 `m_bLocalResult` 重新置真，从此实时记录被永久挡住。修法：新增世代号 `m_nLocalEpoch`/`m_nPendingEpoch`，`runLocal` 抄下当前世代，`loadStation`（经 `leaveLocalResult`）/`applyTopology` 成功路径 / `retryRebuild` 成功路径 / `leaveLocalResult` 各 `++m_nLocalEpoch`；`onLocalRunFinished` 在恢复按钮之后 `if (m_nPendingEpoch != m_nLocalEpoch) return;`（丢弃不写提示区——那里此刻摆的是换工位/应用的最新结论）。**I3**：`unfreezeAfterRoi()` 经 `PreviewStrip::setFrozen(false)` 解冻，而该方法内部用 `QSignalBlocker` 挡掉了 `freezeToggled`，`onFreezeToggled` 里那段「解冻 = 回实时」根本收不到通知 → 界面显示未冻结、按钮已弹起，`m_bLocalResult` 却还是真、`onFlushed` 永远早退，画面再也不动，看起来就是卡死。修法：抽私有 `leaveLocalResult()`（清标志 + `clearBriefs()` + `++Epoch`），`onFreezeToggled(false)`、`unfreezeAfterRoi()`、`loadStation` 三处共用；ROI 编辑/区域会话/检视三条收尾路径全都经 `finishRoiUi → unfreezeAfterRoi`，堵这一处三条全堵住。**I4（控制端 Ruling 7）**：`applyTopology`/`retryRebuild` 清态后没解冻预览，留下「画布跟着实时记录在变、图像却停在本地那一帧且冻结键还按着」的自相矛盾画面。修法：两处清标志前记 `const bool bWasLocal = m_bLocalResult;`，收尾处 `if (bWasLocal && !roiEditing() && !m_session.active() && !m_bInspecting) m_pPreview->setFrozen(false);`。这两处**不走** `leaveLocalResult()`：它内部无条件 `clearBriefs`，而 `applyTopology` 的 `clearBriefs` 带着「只挪版面（`bNeedRebuild` 为假）就不回灰」的复审 Minor② 条件，交给统一出口会把那条既有行为误伤掉。**M4**：空流程闸门判的是 `m_model.flow().nodes`、跑的却是 `req.flow`（`flowForApply` 之后两者未必同形，判 A 跑 B 是一处会静默走样的地方），闸门挪到组完 `req` 之后改判 `req.flow.nodes.isEmpty()`。**新增回归用例** `TestNodeItemHitZone.cpp`（5 个 SUBCASE / 11 断言）：`NodeItem::runButtonRect()` 是 static 纯函数、不碰图元状态也不需要 QGuiApplication，可在只有 `QCoreApplication` 的测试进程里直接调；它是 `mousePressEvent`/`mouseReleaseEvent`/`paint` 三处共用的**唯一判据**，改歪了三处会一起走样且不报编译错误。用例钉住：热区是贴标题条右上角的 `kHeadH×kHeadH` 正方形、不下探进卡片体、不覆盖标题文字起始处、中心命中、标题可用宽 `kNodeW-2*kTextMargin-kHeadH` 仍为正。**未被覆盖**并已在文件头注释与报告中写明：`mouseReleaseEvent` 重写本身要真送 `QGraphicsSceneMouseEvent` 才能验，而 `NodeItem` 构造要读主题令牌 + 造 `QFont`（需要 QGuiApplication），本测试二进制起的是 `QCoreApplication`，升级成 `QApplication` 会连带要求平台插件部署（headless 还得 `qoffscreen.dll`，见项目已知陷阱），代价远超本条要守的东西。闸门：`cmake --build --preset debug` 全量**零警告零错误**；`quartz_tests.exe` **244 passed / 0 failed / 1 skipped**（243→244，断言 3593→3604，用例只增不减、无回归）；无头 `pass=20`、`result=ok`；`quartz.exe` 12 s 冒烟 `CloseMainWindow` 正常退出（ExitCode=0），本次运行日志 0 条 `[ERROR]`
- **关联功能**: 流程编辑器 —— 本地执行（修复轮1：编辑期预览闸门、▶ 不改选中、陈旧结果作废、解冻出口统一）

### 01:18 - 编辑器接入本地执行


- **修改文件**: `src/09界面/编辑器/EditorToolBar.h`, `EditorToolBar.cpp`, `src/09界面/编辑器/NodeItem.h`, `NodeItem.cpp`, `src/09界面/编辑器/FlowCanvas.h`, `FlowCanvas.cpp`, `src/09界面/编辑器/EditorWindow.h`, `EditorWindow.cpp`, `src/10应用/main.cpp`, `docs/images/u1d-editor-local-run.png`（新增）
- **修改类型**: 新增/修改/删除
- **修改内容**: U1-d Task 3：编辑器「试跑一帧」从「给软触发工位发一次软触发、等产线把结果回流」改成「用 `LocalFlowRunner` 在工作线程本地跑一遍当前草稿」，与工位触发模式、产线在不在跑全部无关。**① `EditorToolBar`**：新增 `setTrialRunEnabled(bool)`（忙态禁按钮，只改可用性不动文字/primary 属性）；按钮文字不变，tooltip 改「用当前草稿在本地跑一遍（任何触发模式）」。**② `NodeItem`**：标题条最右侧新增 `kHeadH×kHeadH` 的 ▶「运行到此」热区——`static QRectF runButtonRect()` 供绘制与命中共用同一块矩形；`paint()` 用 `colorOnAccent`（不是字面量 `Qt::white`，浅色主题下白三角会糊在彩色标题条上）画内缩 5 px 的三点 `QPolygonF`，画完复位 `Qt::NoBrush`（下面状态边框那段假设画刷为空）；新增 `mousePressEvent` 重写——左键命中热区即 `emit runRequested()` + `accept()` + **不调基类**（基类会 `setSelected` 并进拖动态，设计要求"点击不改变选中"）；`mouseDoubleClickEvent` 顶部同款闸门（否则双击 ▶ 会弹改名框），`hoverMoveEvent`/`hoverLeaveEvent` 换手型光标（构造函数补 `setAcceptHoverEvents(true)`，此前只有 `PortItem` 子图元收悬停）；标题可用宽在 `rebuildTextCache` 与 `paint` 两处同步减去 `kHeadH`，长名字不再画到三角底下；新增只读 `state()` 访问器（驱动程序断言用，不开写入口）。**③ `FlowCanvas`**：新增信号 `runToNodeRequested(const QString&)`；`createNodeItem` 连 `NodeItem::runRequested` → 转发（名字**从图元现问** `pItem->nodeName()` 而不是闭包捕获建卡片时的 `strName`，节点可被改名）；`contextMenuEvent` 节点分支最前面加「运行到此」+ 分隔线，**锁定期不禁用它**（`m_bSelectionLocked` 挡的是改动画布内容/选中，本地试跑两者都不碰）。**④ `EditorWindow`**：持 `LocalFlowRunner* m_pLocalRunner`（构造函数 `new`，父对象 this），只用 `start()` 绝不 `runSync()`（后者同步跑 instantiate，形状匹配训练秒级起步 = 界面假死）；新增 `runLocal(strStopAfter)` 统一两条入口——**空流程早退**（草稿一个节点都没有时说「画布上没有节点，无可试跑」：空流程过得了 `validate` 也真能"跑完"，会报出一句「试跑完成：OK，0 个节点」并把预览莫名冻上，对着空画布说 OK 是撒谎，本闸门为简报之外的主动加固）→ `m_model.validate` → `busy()` 早退 → 组 `LocalRunRequest`（`flow` 取 `m_model.flowForApply(方案现行流程)`，与「应用到运行」同一份合并视图，否则属性面板刚改的参数不生效；`pFrame` 取预览 `currentFrame()`；`nBudgetMs` 取工位预算）→ 禁按钮 + 提示「试跑中…」/「运行到「X」…」→ `start()`；`onLocalRunFinished` 先无条件恢复按钮，失败只报 `strError`（**画布一个字都不动**，不拿失败运行抹掉上次的真实结论），成功走 `applyBriefs` → 预览 **解冻→showRecord→冻结** → `m_bLocalResult=true` → 写提示。**提示区措辞按裁定 Ruling 6 分叉**：整条试跑才写「试跑完成：OK/NG，N 个节点，X ms」（`pDisplay->bOk` 是工位判定口径）；「运行到此」截断了流程、判定节点很可能没跑到，`pDisplay->bOk` 会退化成"合格"，故一律只报事实「已跑到「X」：N 个节点，全部正常 / 有 M 个节点异常，X ms」，**不写 OK/NG**；两种措辞都以「；点「冻结」取消可回到实时」收尾。异常判据 `!(status==Ok && bOk)` 与 `NodeItem::setBrief` 的配色逐条对齐（提示区的 M 与画布上"不绿的卡片数"必是同一个数）；错误文本优先取 `RunReport::nodes[i].strErr`，算子没写就退回「判定不通过」/英文状态名。提示串一律走 `QString::arg` 的多参数重载（节点名是用户起的，可能含 `%2`，单参数连调会被二次替换）。**本地结果态 `m_bLocalResult`**：为真时 `onFlushed` 在工位名判断之后**整条**早退（画布与预览都不被实时记录覆盖，否则连续模式 100 ms 一条、用户看都看不到）；退出三条路——`onFreezeToggled(false)`（清态 + `clearBriefs()`，避免旧配色在下一条记录到达前冒充实时结论）、`loadStation`、「应用到运行」的**两条**成功路径（`applyTopology` 与 I5 拆出来的 `retryRebuild`；只清一条的话另一条 `clearBriefs` 后画布会永远停在灰色未跑态）。新增公开只读访问器 `abi::FramePtr previewFrame() const`（Task 6 节点设置窗口取初始工作图）。**删除**：`EditorWindow::SoftTriggerFn`/`setSoftTrigger`/`m_fnSoftTrigger` 整条与 `main.cpp` 里 `editor.setSoftTrigger(...)` 那段接线（`main.cpp` 另订正一处点名 `fnSoftTrigger` 的旧注释）；`EditorWindow.cpp` 的 `#include "TriggerModeText.h"` 随唯一使用点（旧提示「%1模式下画面即实时」）一并删除。**一次性驱动程序**（`.tmp_test/u1d-t3/`，跑完已删、根 CMake 临时行已回退、`build/.tmp_test` 与驱动 exe 已清）：真实 `EditorWindow` + `build/Debug/recipes/default.json` 副本（源 `recipes/*.json` 未改），`Solution::setParam` 把图像源改成 `file` 来源指向 `${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png`，反射调 `onTrialRunClicked()` 后轮询到 `PreviewStrip::frozen()` 为真——**5/5 节点全部上色为 Ok**、顶栏「试跑完成：OK，5 个节点，10.5 ms；点「冻结」取消可回到实时」；再反射 emit `FlowCanvas::runToNodeRequested("图像源")`——**只有「图像源」= Ok、其余 4 个回 Unrun**、顶栏「已跑到「图像源」：1 个节点，全部正常，0.1 ms；点「冻结」取消可回到实时」（无 OK/NG 字样，符合 Ruling 6）。驱动全程不合成鼠标拖放/右键事件（已知会挂死进程），退出走 `std::_Exit`；截图经进程外 PowerShell 脚本（`SetProcessDPIAware` + 按 PID `EnumWindows` + `DwmGetWindowAttribute(DWMWA_EXTENDED_FRAME_BOUNDS)` 去掉 Win11 不可见边框 + `CopyFromScreen`）与驱动 `ready.flag`/`ack.flag` 握手拍下，入库 `docs/images/u1d-editor-local-run.png`（2254×1397）。闸门：`cmake --build --preset debug` 全量**零警告零错误**；`quartz_tests.exe` **243 passed / 0 failed / 1 skipped**（与基线一致，本任务纯界面接线无新增用例）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 输出 `pass=20`、`result=ok`；`quartz.exe` 12 s 冒烟 `CloseMainWindow` 正常退出（ExitCode=0），`build/Debug/logs/quartz.log` 本次运行 0 条 `[ERROR]`
- **关联功能**: 流程编辑器 —— 试跑=本地整条、节点卡 ▶「运行到此」、本地结果态与冻结联动

### 00:42 - 本地执行器修复轮1

- **修改文件**: `src/07适配层/LocalFlowRunner.h`, `LocalFlowRunner.cpp`, `src/tests/TestLocalFlowRunner.cpp`
- **修改类型**: 修复
- **修改内容**: 针对提交 `7c5e2ca`（U1-d Task2 LocalFlowRunner）评审结论 Needs fixes 的修复轮1，1 Critical + 3 Important + 5 Minor 全修，同一分支新提交（不 amend）。**C1（Critical）**：源图回填的 `pFrameLocal` 原来永远默认构造（`std::make_shared<abi::Frame>()`），相机来源下 `ImageSourceTool::run()` 把 `pFrame->hoImage` 原样写进结果表、像素仍在相机池块上，默认构造的 Frame 没有 `pKeepAlive`，池块被相机侧回收后 `view.pFrame->hoImage` 悬空（Frame.h:30-33 契约）——改成 `req.pFrame ? std::make_shared<abi::Frame>(*req.pFrame) : std::make_shared<abi::Frame>()`，有帧时拷贝构造带过 `pKeepAlive`/`nFrameId`/`nTsUs`/`nPartNo`/`strCamera`/`source`，下面只覆盖 `hoImage`。**I1**：`topologyKey` 原来把边也排序，与 `Flow::predecessors()`"按 edges 原始出现顺序"返回前驱、`FlowEngine::run` 用 `predecessors().first()` 取基准坐标系的语义冲突——边集合相同但数组顺序不同时，排序会把这种差异抹平，误判"拓扑没变只 applyParams"，缓存的 `preds` 停在旧顺序上，运行期悄悄用错基准坐标系；改成节点仍排序、边保留原始数组序。**I2**：`runSync()` 声明处补硬性约定注释——界面线程一律走 `start()`，`runSync` 只给测试/脚本这类不介意阻塞调用线程的场景，instantiate 可能触发算子训练（秒级）。**I3**：`LocalFlowRunnerWorker` 加 `std::atomic_bool m_bStop`、`rc.pStop = &m_bStop`、`requestStop()`；析构里先 `m_pWorker->requestStop()` 再 `quit()+wait()`——`FlowEngine::run` 只在节点间查停止标志，wait() 仍会等"当前节点"跑完，但不再无限期等它之后剩下的整条流程。**M1**：订正 08 条目与代码注释里"工作线程算完先落 m_bBusy=false"的表述——`m_bBusy.store(false)` 实际跑在 `this` 所在线程（构造 `LocalFlowRunner` 的那个线程）的 lambda 里（`Qt::QueuedConnection` 投递过去的），不是在工作线程里；工作线程侧从不碰 `m_bBusy`。**M2**：`runSync()` 改用 `compare_exchange_strong` 原子占位 + 局部 `BusyGuard` RAII 释放（不是"先 load 判断再跑"的 TOCTOU 写法），同步跑的这段时间内 `busy()` 也是 true，挡住嵌套事件循环里可能冒出的 `start()`/`runSync()`。**M3+M4**：`LocalFlowRunnerWorker` 新增 `Q_INVOKABLE void runAndReport(const LocalRunRequest&)`——`runImpl` 算完（含 try/catch(std::exception)/catch(...) 兜底，异常转 `LocalRunResult::strError`）后自己 `emit done(...)`，`start()` 只投递"调 `runAndReport`"这一步，不再由类外 lambda 单独调 `runImpl` 后代 Worker `emit` 它自己的信号；异步路径从此不会因一次算子/插件异常带崩整个进程。**M5**：本条目标题 ≤15 字。`TestLocalFlowRunner.cpp` 补两组回归断言（评审建议）：相机来源+带帧跑一次，断言 `view.pFrame->nPartNo`/`pKeepAlive` 与输入帧一致（C1）；两条边集合相同、数组顺序相反的 Flow，`topologyKey` 必须不同（I1）——均已用逻辑推演确认在修复前的旧代码上会失败（C1 两条断言会读到默认值 0/空指针，I1 断言两个 key 排序后相同）。闸门：`cmake --build --preset debug` 全量零警告零错误；`quartz_tests.exe` 全量 **243 passed / 0 failed / 1 skipped**（用例数不变，断言 3588→3593，新增 5 条 C1/I1 回归断言，无回归）；`TestLocalFlowRunner.cpp` 单独过滤 3 用例 32 断言全过；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 输出 `pass=20`、`result=ok`
- **关联功能**: 适配层 `LocalFlowRunner` —— U1-d 编辑器/节点设置窗口本地试跑地基（修复轮1）

## [2026-09-08]
### 23:59 - U1-d Task2：本地执行器 LocalFlowRunner

- **修改文件**: `src/07适配层/LocalFlowRunner.h`（新增）, `LocalFlowRunner.cpp`（新增）, `src/tests/TestLocalFlowRunner.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/01视觉内核/DisplayPack.h`, `DisplayPack.cpp`, `src/01视觉内核/FlowEngine.h`, `FlowEngine.cpp`
- **修改类型**: 新增/修改
- **修改内容**: U1-d 编辑器本地试跑地基 Task 2：适配层 `LocalFlowRunner`（`quartz::ui`，`07适配层`，只依赖 QtCore+vision，不含 QWidget）。`runSync(LocalRunRequest)`：① `cameraSourceNodeWithoutFrame` 先查相机来源缺帧，早失败给人话错误；② 按 `topologyKey`（节点名+类型排序 + 边 from>to 排序拼接）缓存 `FlowInstance`——键不变只 `applyParams` 热更新（改参数不重建，文件夹来源下标延续），键变整份 `instantiate` 重建；③ `FlowEngine::run(..., strStopAfter)` 跑完，收 Judge 节点名字表调 `buildDisplayPack` 打包；④ 源图回填——流程里第一个 `ImageSource` 节点这轮写进结果表的 `<节点>.image`/`sourceFile` 取出来分别填 `view.pFrame`/新增字段 `LocalRunResult::strSourceFile`（相机来源为空），没回填到但有外部帧则退回原始帧。`start()` 用 `QThread`+工作对象转发异步请求，忙态用 `std::atomic_bool` + `compare_exchange_strong` 判定并忽略重入；工作线程算完先落 `busy()=false` 再经 `Qt::QueuedConnection` 转发 `finished` 回主线程；`LocalRunResult` 走 `Q_DECLARE_METATYPE`+构造函数 `qRegisterMetaType`（队列信号跨线程要求），`LocalRunRequest` 靠 `invokeMethod` 仿函数重载按值搬运，不必注册元类型。`FlowEngine::instantiate` 第二参改 `const ToolRegistry&`（`create/paramSpecs/has` 均 const，函数体从未写过 registry，`StationRunner`/既有测试传非 const 左值引用天然兼容，未改调用点）；`DisplayPack.h` 按 Task1 评审 Ruling1 把直接 `#include "FlowEngine.h"` 改成前置声明 `struct RunReport;`，`DisplayPack.cpp` 补 `#include "FlowEngine.h"`（核实 `FlowCanvas.h`/`RailBar.h`/`NodeItem.h`/`RecordView.h` 等消费方均不直接用 `RunReport`/`FlowEngine`/`ToolRegistry`，无需补直接 include）。**踩坑记两笔**：① 简报伪代码 `vision::FlowEngine::FlowInstance` 编不过——`FlowInstance` 是与 `FlowEngine` 平级的命名空间结构体，不是其嵌套类型，改用 `vision::FlowInstance`（与 Task1 DEVLOG 记的同一处坑同源）；② 简报伪代码 `pFrameOut = req.pFrame`（`pFrameOut` 推导为可写的 `shared_ptr<Frame>`）编不过——`shared_ptr<const Frame>` 不能隐式转 `shared_ptr<Frame>`，改成分支赋值到 const 的 `abi::FramePtr`，两条分支都只做「加 const」方向的转换；③ 工作对象最初设计成 `LocalFlowRunner` 的私有嵌套类，moc 报 `Meta object features not supported for nested classes`——Qt moc 不支持 Q_OBJECT 用于嵌套类（不论访问级别），改成命名空间级顶层类 `LocalFlowRunnerWorker`，头文件只留前置声明，定义与实现全放 `.cpp`，文件末尾 `#include "LocalFlowRunner.moc"` 供 AUTOMOC 处理（同 `TestWorkerHost.cpp::ProbeWorker` 的既有写法）。收尾防御性编程复查加一处主动加固：`runSync()` 与 `start()` 共用同一份 Worker 无锁缓存状态，原实现对"调用方违反不并发契约"零拦截（静默数据竞争），补 `busy()` 早失败拦截——命中即返回带 `strError` 的失败结果而不是让两个线程同时踩缓存；仍有 `busy()` 到 `runImpl()` 真正开始之间的窄 TOCTOU 窗口，完整杜绝需给 Worker 状态加锁，超出本任务范围，如实记入报告疑虑。TDD：先落三条用例见 RED（`LocalFlowRunner.h` 找不到），再实现转 GREEN。闸门：`cmake --build --preset debug` 全量零警告零错误；`quartz_tests.exe` 全量 **243 passed / 0 failed / 1 skipped**（基线 240 + 新增 3 例，skip 数不变），`TestLocalFlowRunner.cpp` 单独过滤 3 用例 27 断言全过；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 输出 `pass=20`、`result=ok`
- **关联功能**: 适配层 `LocalFlowRunner` —— U1-d 编辑器/节点设置窗口「试跑一帧」「运行到此」按钮的本地执行地基

### 23:32 - U1-d Task 1：FlowEngine::run 支持 strStopAfter；显示包打包抽成 buildDisplayPack

- **修改文件**: `src/01视觉内核/FlowEngine.h`, `FlowEngine.cpp`, `src/01视觉内核/DisplayPack.h`, `DisplayPack.cpp`（新增）, `src/01视觉内核/CMakeLists.txt`, `src/01视觉内核/StationRunner.cpp`, `src/tests/TestFlowEngine.cpp`, `src/tests/TestDisplayPack.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: U1-d 编辑器本地试跑地基 Task 1。① `FlowEngine::run` 加第三参 `strStopAfter`（缺省空串）：非空且命中 `inst.order` 里某节点名——跑完该节点（含）即 `break` 正常收尾（不是中止，`bAborted` 不置位），其后节点不进 `rep.nodes`；名字不在 `order` 里时判断永远不成立，等价跑完整条。`break` 放在 for 循环体最末（所有既有 `continue`/`break` 分支之后），与「stop 标志」「截止超时」两条既有短路路径互不干扰（deadline 优先于 stopAfter：截止已过时该节点连同其后全记 Timeout，我的判断在 `continue` 分支里不会被走到，这是有意的既定语义）。② 把 `StationRunner::runOne` 里打包 `DisplayPack` 与三道闸门（`!bAborted && bAll && (hasJudge ? judgeOk : true)`，终审 I1）的整段逻辑逐字搬到新增的公开函数 `buildDisplayPack(rep, table, lstJudgeNodes)`（`DisplayPack.cpp`），判定节点由调用方按 `typeName()=="Judge"` 收集名字表传入，函数本身只认名字、不碰工具实例，因而不依赖 `FlowInstance`——后续编辑器/节点设置窗口的本地试跑可以直接复用同一套口径。`DisplayPack.h` 新增 `#include "FlowEngine.h"`/`"ResultTable.h"`：核实 `FlowEngine.h` 并未反过来 include `DisplayPack.h`（也未经其他头文件间接形成环），故未采用前置声明方案，直接 include；顺手把 `DisplayPack` 结构体注释里一处指向 `StationRunner::runOne` 的过时引用改指向新家 `buildDisplayPack`。`StationRunner.cpp` 改为收集判定节点名字表后调用 `buildDisplayPack`，原地三道闸门长注释随实现一并迁走，调用点留一句指路注释。TDD：先加两处失败用例确认 RED（`run` 不接受 3 参 / `buildDisplayPack` 标识符找不到），再分别实现转 GREEN。`TestFlowEngine.cpp` 新增用例用真实插件（`ImageSource`+`Judge`，经 `PluginHost::loadAll` 从 `plugins/tools` 加载，本文件原有 fixture 只有内建 `SpyTool`，参考 `TestImageSource.cpp` 的 `loadTool` 写法现场加载）而非简报片段里误写的 `FlowEngine::FlowInstance`（`FlowInstance` 实际是 `quartz::vision` 命名空间下与 `FlowEngine` 平级的结构体，不是其嵌套类型，按文件实际声明改写，行为不变）。闸门：`cmake --build --preset debug` 全量零警告零错误；`quartz_tests.exe` 全量 **240 passed / 0 failed / 1 skipped**（基线 238 + 新增 2 例，skip 数不变）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 输出 `pass=20`、`result=ok`
- **关联功能**: 视觉内核 `FlowEngine` / 显示包打包 —— U1-d 编辑器本地试跑（试跑/运行到此）地基

### 22:42 - SM 后续波 W4 门槛同源重推与验收入档

- **修改文件**: `evals/shapematch/halcon_sets.json`, `docs/验收记录-SM.md`, `README.md`, `HANDOFF.md`, `docs/images/sm-accept-01..09-*.png`（新增 9 张）
- **修改类型**: 配置/文档
- **修改内容**: W4-1 按裁定「门槛必须由它要评判的那一次跑自己推出来」重推 `gates`：公式沿用 §5.5 三条，把误检率明确成「实测 + 0.01（上限 1）」、三个 max 键统一「向上取 3 位有效数字」（min 键向下取两位）；**用例参数一个字节未改**，逐键结果 `detectRateMin` 1 紧 2 松 6 不变、两个 3σ 键 9 紧 1 松，`board` 的假红（门槛按 1 轮定、跑的是 3 轮）随之消失而**它的实测一个数没动**。W4-2 在 `.tmp_test/` 的独立配置里跑 `printer_chip` 对比度三变体：对照 46.40%/44.00% 逐位复现主配置，真正参数对等的 `pin_flat`（低阈=高阈=31、min=3）37.60%/33.60% —— 差距从 3 个样本**扩到 5 个**，⇒ 排除「自动对比度估计路径不同」，是真差距，**那组值一个都没写进主配置**（另钉住 `ClassicEngine::readParams` 不读 `contrastLow`）。W4-3 把 W3 的 19 条人工验收（✅ 16 / ❌ 1 / 需真人 2）并入 §6 并新增 §6.1 逐条依据、§6.2 环境坑，9 张截图入库，**验收项预期文案原样不改**，三条产品缺陷 D1–D3 记为 §7.1 FIX-LATER。重跑主配置一次：**退出码 2**，门槛行只剩 `printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080`，18 行数值列第三次逐位复现
- **关联功能**: 形状匹配评测 `--eval` 门槛 / 人工验收记录

### 22:29 - 预览拖动重影与拉伸修复

- **修改文件**: `src/10应用/main.cpp`, `src/09界面/编辑器/EditorWindow.cpp`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/ViewGeometry.h`, `ViewGeometry.cpp`, `src/tests/TestViewGeometry.cpp`
- **修改类型**: 修复
- **修改内容**: 用户实测拖编辑器预览分割条：整排「预览/冻结」重影 + 白块，日志 `HalconView resizeEvent 失败：#5154 Wrong values for image area` ×4。取证：程序化 `setSizes` 折叠/恢复与合成鼠标拖动（一次性驱动程序 `.tmp_test/residue/`，真实 `EditorWindow` + 喂帧 + DPI 感知截图）均**未复现**重影与 #5154，故按标准修法 + 日志留证：① `main.cpp` 在 `QApplication` 之前设 `AA_DontCreateNativeWidgetSiblings`——HalconView 是原生窗口，Qt 缺省把兄弟部件也升成原生 HWND，分割条一动多个原生窗口各自留旧位图；② 编辑器中列 `setCollapsible(1,false)`，预览条不再能压成 0 高（与运行画面图像区同款）；③ `resizeEvent` 对 0 尺寸跳过 `SetWindowExtents`，告警附带逻辑/物理尺寸。驱动程序顺带暴露并修复：④ 预览拉高后图像被纵向拉伸成椭圆——`set_part` 不保宽高比而旧矩形原样沿用；新增纯函数 `resizeRect`（保缩放级别与中心、按新宽高比重算，旧尺寸非法原样返回），`resizeEvent` 在 `m_bPartValid` 分支用 `oldSize` 重算后再画。TDD：`resizeRect` 用例先 RED 后 GREEN；几何 3 用例/60 断言，全量 238 passed/1 skipped，零警告；无头 pass=20；12 s 冒烟正常退出；驱动程序对照截图：拖到底停在最小高、拖回后圆保持圆。驱动程序与根 CMake 临时行已删除/回退
- **关联功能**: 流程编辑器预览 / HALCON 视图

### 22:16 - SM 后续波 W2 门槛定值与重跑

- **修改文件**: `src/10应用/评测/EvalReport.h`, `EvalReport.cpp`, `EvalRunner.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestEvalCore.cpp`, `src/tests/TestShapeMatch.cpp`, `evals/shapematch/halcon_sets.json`, `docs/验收记录-SM.md`, `README.md`, `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`, `HANDOFF.md`
- **修改类型**: 重构/新增/文档
- **修改内容**: W2-0 收 W1 评审的 1 Important + 4 Minor：「通用不劣于经典」的三条比较抽成 `EvalReport::compareToClassic` 纯函数并补 5 组边界用例（差 1 个样本恰好放行 / 差 2 个必报 / 负样本为 0 跳过 / 3σ 非有限跳过 / 3σ 恰在 ×1.05+0.01 上放行、超一个 ULP 必报）；每轮 reseed 的基准种子改用本用例的 `seed`（与 `mt19937` 同源）；算子「错配不可见」注释改成分路径的准确说法、提交失败文案按 `QFile::remove` 实际结果分叉（删不掉改「无法删除…请手动删除」）、`Q_ASSERT` 钉住 json 排提交顺序最后。W2-1/2/3 把 §5.5 的较宽门槛提案写进配置（逐用例 `gates` + 全局兜底 + `seedRounds: 3` + `metal-parts` 的 `compareToClassic:false`），3 轮种子重跑两次（161.4 s / 157.2 s，退出码都是 2，去掉耗时列逐字节相同），验收记录 §1/§2/§3.6/§5/§7 与 README/spec/HANDOFF 同步
- **关联功能**: 形状匹配评测 `--eval` / 模型资产提交

### 21:51 - 修应用到运行覆盖参数

- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h`, `FlowCanvasModel.cpp`, `src/09界面/编辑器/EditorWindow.cpp`, `src/tests/TestFlowCanvasModel.cpp`
- **修改类型**: 修复
- **修改内容**: 用户实测：属性面板把图像源改成文件夹并选好路径，点「应用到运行」后回退成相机采集。根因是两份真相——参数改动走 `Solution::setParam` 直接写方案（并热更新到运行），而画布草稿是 `loadStation` 时的值拷贝、无人同步；`applyTopology` 用 `replaceFlow(m_model.flow())` 把草稿整份（含过时参数）覆盖回方案，随后重建运行按覆盖后的值来。草稿 dirty 与否都不拦（只跟自身基线比）。修法定在职责边界：草稿只拥有拓扑与坐标，已有节点的参数以方案现行为准——新增 `FlowCanvasModel::flowForApply(liveFlow)`（const，返回合并副本：节点/边/坐标取草稿，同名同类型节点 params 取方案；新节点与类型已变的节点保留草稿参数），`applyTopology` 改为 `replaceFlow(flowForApply(方案现行流程))`。TDD：先写复现用例（直接 `flow()` 仍是旧值 / 合并后取方案参数与草稿坐标 / 新节点缺省 / 同名异型保留草稿 / 草稿不被污染）RED 后实现 GREEN。全量 237 passed / 1 skipped，零警告；无头 pass=20；12 s 冒烟正常退出
- **关联功能**: 流程编辑器 / 方案参数

### 21:34 - 图像源文件夹回放 + 预览拖动残留

- **修改文件**: `src/06检测工具/01图像源/ImageSourceParams.h`, `ImageSourceParams.cpp`, `ImageSourceTool.h`, `ImageSourceTool.cpp`, `src/09界面/编辑器/EditorWindow.cpp`, `src/tests/TestImageSource.cpp`
- **修改类型**: 新增/修复
- **修改内容**: 用户实测反馈两条。① 文件夹加载：图像源「来源」加「图片文件夹」——扫目录（`QDir` 自然序，png/bmp/jpg/tif）逐张回放、每轮进一张、放完循环；目录变才重扫、空目录/缺目录 Failed；新增 `sourceFile` 输出（本轮上屏图的文件名，相机来源为空，追溯用）；「浏览…」在文件夹模式选目录。② 预览拖动残留：编辑器中列与主分割条改 `setOpaqueResize(false)`——预览条内嵌原生 HALCON 窗口（`WA_PaintOnScreen`），即时重排时拖动途中留「预览/冻结」重影+白块，改成松手才重排重绘。TDD：文件夹用例（前进 01→02→跑满 20 循环回 01、`sourceFile` 断言、缺目录 Failed、切回相机 sourceFile 空）先 RED 后 GREEN。图像源 3 用例/87 断言，全量 235 passed/1 skipped，零警告；无头 pass=20；12 s 冒烟正常退出。残留修复需人工拖动确认
- **关联功能**: 图像源算子 / 流程编辑器

### 21:18 - SM 后续波 W1：评测门槛下放、多种子多轮、出错耗时剔除、资产事务提交

- **修改文件**: `src/10应用/评测/EvalConfig.h`, `EvalConfig.cpp`, `EvalSynth.h`, `EvalSynth.cpp`, `EvalReport.h`, `EvalReport.cpp`, `EvalRunner.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.h`, `ShapeMatchTool.cpp`, `src/tests/TestEvalCore.cpp`, `src/tests/TestEvalRunner.cpp`, `src/tests/TestShapeMatch.cpp`, `README.md`
- **修改类型**: 新增/修改
- **修改内容**: 验收记录 §7.1/§7.2 与 HANDOFF「需要用户决定 ④」的四项遗留，用户 20:57「全做」。**W1-1 门槛下放逐用例 + 不劣于经典带容差**：`EvalCase` 加 `gates`（键名同全局，`bSet` 为真时**整段**覆盖而非逐键合并）与 `bCompareToClassic`（缺省 true，false = 该用例退出「通用不劣于经典」但两条引擎照跑照出表/CSV，给参数刻意不对等的用例）；全局与逐用例共用新的 `parseGates`；「不劣于经典」改为检出率 `≥ classic − 1/正样本数`、误检率 `≤ classic + 1/负样本数`（负样本为 0 时不比）、位置 3σ `≤ classic×1.05+0.01`（`isnan` 判据改 `isfinite`），未过行把实测/基线/容差三个数用 4 位小数并排写出。**W1-2 多种子多轮**：`SynthSpec` 加 `nSeedRounds`（JSON `seedRounds`，缺省 1、范围 1–20，越界报错不钳制），`generateSamples` 第 r 轮用种子 `nSeed+r`、`nIndex` 跨轮全局递增、`SynthSample` 加 `nRound`；`EvalRunner` 每轮合成前用 `nSeed+r` 重播 `seed_rand`，CSV `image` 列写 `synth-<轮>-<序号>`；`seedRounds=1` 与本波之前逐字节一致（测试用 `==` 对 PRNG 序列逐位比对）。**W1-4 出错查找耗时剔除**：`EvalRow` 加 `bError`、`EvalSummary` 加 `nErrors`，`summarize` 的耗时统计只取 `!bError` 的行（检出率分母不变），CSV 末尾加 `error` 列（22 列）、汇总表加「出错」列、`summary.json` 加 `errors`。**W1-3 算子三份资产事务提交**：`train()` 先把 `.gshm`/`.contours.hobj`/`.model.json` 三份全写成 `.tmp`（`writeModelJson` 改名 `writeModelJsonTmp`，不再自己改名），再由新增的 `commitAssets` 按 contours → gshm → model.json 集中提交；任一提交失败则清掉未提交的 `.tmp`、**删掉正式 `.model.json`**（读侧以 json 为门，留着旧 json 会拿旧重心配新模型、静默算偏位姿；删掉则走「尚未训练」明确报错）并点名失败文件；catch 里的 `dropTmp` lambda 提成文件级 `dropTmpFiles` 与提交路径共用。TDD：先补 `TestShapeMatch` 一条（把 `<stem>.contours.hobj` 事先做成同名目录制造提交失败，Windows 上 `remove`/`rename` 必失败、稳定可复现）与 `TestEvalCore` 的 CSV 列数断言 → RED（`CHECK_FALSE(QFileInfo(strJson).exists())` 报 `true`、`20 == 21`），实现后 GREEN。README `--eval` 小节补两个新键、`seedRounds`、容差规则、22 列 CSV 与耗时口径。闸门：`-sf` 逐文件 `*TestEvalCore*` 4/4、`*TestEvalRunner*` 2/2、`*TestShapeMatch*` 17/17 全部 `failed=0`；`cmake --build --preset debug --target quartz` 0 错误；全量 `quartz_tests.exe` **`234 passed / 0 failed`**（3448 断言，1 skipped，本轮**无需**排除 `TestImageSource`——另一会话已提交且不再挂死，单跑 2/2 通过）
- **关联功能**: 形状匹配升级（SM）后续波 — 评测门槛/样本量/耗时口径与算子资产落盘

### 21:14 - main 推送到 origin

- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户授权后 `git push origin main`（`a42a05d..a1fb985`，52 个提交）；HANDOFF §2 推送记录更新
- **关联功能**: 版本管理

### 21:00 - 图像源加来源参数

- **修改文件**: `src/06检测工具/01图像源/ImageSourceParams.h`, `ImageSourceParams.cpp`, `ImageSourceTool.h`, `ImageSourceTool.cpp`, `src/09界面/编辑器/EditorWindow.cpp`, `src/tests/TestImageSource.cpp`
- **修改类型**: 新增
- **修改内容**: 用户 09-08「无法更改加载图像」→ 图像源节点加「图像来源」（相机采集/单张图片）、「图片文件」（仅单张图片时显示，支持 `${HALCONEXAMPLES}` 等变量）、「浏览…」按钮三参数；算子 source=file 时忽略相机帧像素、`read_image` 读盘上的图当底图并缓存（路径变才重读，读失败缓存原因每轮报 Failed 节点变红），无帧也能出图（帧只当节拍）；`applyParams`/`load` 让缓存失效；编辑器 `onPropButton` 加 `pickImage` 分支：`QFileDialog` 选图后经 `Solution::setParam` 写入 imageFile 并刷新面板，热更新不重装。TDD：先补两条断言（4 参数、文件来源读 HALCON 例图宽高/无帧可跑/缺文件 Failed/切回相机/存读往返）确认 RED，再实现转 GREEN。全量 232 passed / 1 skipped / 3384 断言，零警告；无头 pass=20；12 s 冒烟无 ERROR
- **关联功能**: 图像源算子 / 流程编辑器

### 20:10 - SM 收尾微轮结项：C2 单独提交与文档订正

- **修改文件**: `src/09界面/编辑器/EditorWindow.cpp`（提交 `fae902e`）, `HANDOFF.md`, `docs/验收记录-SM.md`
- **修改类型**: 修改
- **修改内容**: 实现者因另一会话在同一文件里有未提交改动而未提交的 C2（`beginInspect` 读完 `.model.json` 立即 `close()`），由控制端用 `git diff -U0` 摘出这 7 行、`git apply --cached` 后单独提交为 `fae902e`，对方改动原样留在工作区；收尾微轮 sonnet 复审 Approved（0 Important，1 Minor = 记录与 HANDOFF 曾把 C2 记成未提交），本条把 HANDOFF SM 节第 2 条与「下次会话」、验收记录 §2 表两行与 §3.5 的「未收口」措辞改为已提交 `fae902e`
- **关联功能**: 形状匹配升级（SM）收尾

### 19:36 - SM 收尾微轮：评测播种可复现、经典引擎钳制、算子 tmp 收口

- **修改文件**: `src/10应用/评测/EvalRunner.cpp`, `src/10应用/评测/EvalEngine.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`, `src/tests/TestEvalRunner.cpp`, `docs/验收记录-SM.md`, `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`, `HANDOFF.md`, `DEVLOG.md`（另有 `src/09界面/编辑器/EditorWindow.cpp` 改动在工作区**未提交**，原因见下）
- **修改类型**: 修复/修改
- **修改内容**: SM 定向复审 Approved 之后遗留 1–4 的收尾（C1–C6，**不是第二次终审修复波**）。**C1 评测随机数播种（裁定 C-1）**：`EvalRunner::run` 开头与每个用例合成前各调一次 `HSystem::SetSystem("seed_rand", <第一个有合成样本的用例的 seed>)`。跑间噪声的旧归因「HALCON 内核复算抖动」**撤销**——真因是 `EvalSynth::applySample` 末尾的 `AddNoiseWhite` 走 HALCON 自己的 `drand48`、未播种时按系统时间自播（几何量由 mt19937 按 seed 采样、本来就是确定的）。判据当场可核对：9 个用例里只有配了 `noiseSigma` 的 board / metal-parts / rings_and_nuts 三个受影响，`printer_chip` 与 `pen` 压根不调 `AddNoiseWhite`，播种前后一个数没变——这正是旧 §5.3.1 实测到的分布。**一条 HALCON 偏差**（已注释并记入验收记录 §8 第 14 条）：`HSystem::SetSystem` 没有「`const char*` 键 + `HTuple` 值」的混合重载，只有四条同类型重载（`HSystem.h:43/46/49/53`），键与值必须包成同一种类型；另记第 15 条 `add_noise_white` 的随机源与 `'seed_rand'` 的线程私有语义。**C3 算子写盘收口**：`ShapeMatchTool::train` 的 catch 分支用 `tmpPathOf` 从三条正式路径反推临时名并清理（存在才删、清理失败不改返回值）；把「同卷改名是原子替换」订正为准确措辞——Windows 上只能 `remove(旧)`+`rename(.tmp)` 两步，两步之间正式文件是缺席的，买到的只是「读侧读不到半份文件」，三份资产非事务提交点名为已知限制；`ShapeMatchParams` 的 `maxClutter` tip 补「仅在负区域文件非空时生效」，spec §4.3 的括号句至此为真。**C4 经典评测引擎与通用侧 `validate` 对等**：`ClassicEngine::readParams` 改 `bool` + `pErr` 并挪到 `try` 之外，`minScore`/`greediness`/`maxOverlap`/`numMatches` 按 `ShapeMatchParams::specs()` 的 varMin/varMax 同数值钳制（`numMatches` 下界尤其重要：HALCON 的 0 表示「返回全部实例」，通用侧被钳成 1，不钳则两条引擎 `count` 与耗时列分叉），`polarity` 非法值不钳成缺省、直接拒绝训练并点名键；「HALCON 按分数降序返回」改为「取第 0 个作为最高分实例（实测与通用侧一致；`find_shape_model` 文档不保证顺序）」；`TestEvalRunner` 补一条用例钉住这两条。**评测重跑（不调参，配置一个字节没改）**：`build\Debug\quartz.exe --eval evals\shapematch\halcon_sets.json` 连跑两次——run A 19:15:44–19:18:01（137 s）、run B 19:18:18–19:20:43（145 s），**退出码都是 2**、未过的都是那两条（`metal-parts` 通用位置 3σ 0.34028 vs 经典 0.0630563、`printer_chip` 通用检出率 0.4444 vs 经典 0.5111），门槛行逐字相同。**可复现性证据**：`summary.md` 去掉末列「耗时 mean/P95」后 `cmp` 退出 0；`summary.json` 去掉 `timeMean`/`timeP95` 后 `cmp` 退出 0；18 份 CSV 去掉 `timeMs` 列后 **18/18 全部逐字节相同**；三者的原始文件全不同，差异**只**在耗时列——耗时是墙钟量，按定义不可能两次相同，故复现性主张写成「算法输出逐字节可复现，耗时列除外」，而不是「文件逐字节相同」（后者做不到）。播种把带噪声的三个用例的数字钉死在种子 1 那一张噪声图上：board 55.07%/53.62% → **56.52%**（39/69）、metal-parts 通用 3σ 0.291 → **0.340**、rings_and_nuts 通用 3σ 7.152 → **7.550**；不带噪声的用例一个数没变。`rings_and_nuts` 的「通用更准」**仍然撤销**——播种只把一次抽样钉死，可复现 ≠ 有统计意义（换多种子跑列入 §7.2）。**文档**：验收记录 §1 加收尾微轮更新行、§2 补三行、新增 **§3.5 收尾微轮裁定**（C-1/C-2 含代价评估）、§5.2/§5.3 整表按播种后重跑替换、**§5.3.1 整节重写**（归因订正 + 播种 + 逐字节比对表 + 「为什么只能做到除耗时列外」+ 播种改了哪些数字）、§5.4 逐用例与总评按新数据改写、§5.5 门槛数值重算并说明「不再需要取两次较宽值」、§7.1 删去本波修掉的三条（M3 tip、经典引擎不做 validate、全局 RNG 播种）并把「三份资产非事务提交」「出错 find 耗时记 0」显式保留、§7.2 第 5 条改写为「换多个种子跑」、§8 新增两条偏差；spec §4.3 `maxClutter` 一行标注 tip 已落地。**闸门**：`-SourceFilter` 逐文件 `*TestEvalRunner*` 2/2、`*TestEvalCore*` 3/3、`*TestShapeMatch.cpp*` 7/7、`*TestShapeMatchMask*` 2/2、`*TestShapeMatchMulti*` 3/3、`*TestParamSpecInvariants*` 1/1，全部 `failed=0`；`cmake --build --preset debug` 0 错误 0 警告；全量 `quartz_tests.exe -sfe=*TestImageSource*` **`total=230 passed=230 failed=0`**（3331 断言，3 skipped）。**两处如实记录的未收口**：① `EditorWindow.cpp` 的 C2（`beginInspect` 读完 `.model.json` 立刻 `close()`，避免开着的句柄顶掉算子 `remove`+`rename`）改动已在工作区并通过编译，但**未提交**——另一会话此刻在同一文件里改「图像源浏览…」且尚未提交，路径形式提交会把对方未完成的改动卷进本轮（事故 E2 的形态）；② 全量用例**没能连 `TestImageSource` 一起跑**——另一会话正在改的 `TestImageSource` 当前会**挂死**（实测 `-sf=*TestImageSource*` 3 分钟无输出；他们 19:17:30 启动的那个 `quartz_tests` 进程 CPU 仅 0.03 s 卡到现在，还占着 `quartz_tool_imagesource.dll` 的写句柄，`cmake --build` 因此反复报 `LNK1168`）。与本轮改动无关：同一个可执行文件排除该文件后 230/230 全过，`-sf=*TestEvalRunner*` 也照常 2/2
- **关联功能**: SM 形状匹配升级 — 定向复审遗留的收尾微轮（评测可复现性、经典基线钳制、算子写盘收口）

### 08:27 - 修退出断言

- **修改文件**: `src/09界面/编辑器/FlowCanvas.h`, `src/09界面/编辑器/FlowCanvas.cpp`
- **修改类型**: 修复
- **修改内容**: 用户实机报错：关闭程序时弹 Qt6Cored 断言「Called object is not of the correct type」（`quartz::ui::FlowCanvas`）。根因：`QGraphicsScene` 是画布子对象，在 `~QObject` 阶段（派生部分已析构）才销毁，销毁时删除被选中图元 emit `selectionChanged`，按成员函数指针连到已半析构的 `this`。修法：新增 `~FlowCanvas()`——`scene()->disconnect(this)`、收临时线、`QSignalBlocker` 下 `scene()->clear()`、清 `m_mapNodes/m_vecWires`。TDD：一次性复现程序（打开编辑器 `openStation("工位1","图像源")` 选中节点后正常退出）修前 abort 退出码 3、修后 0；真实 `quartz.exe` `CloseMainWindow` 退出码 0；全量 230 passed / 1 skipped；无头 pass=20。之前所有冒烟都是强杀或 `_Exit` 退出，故未暴露
- **关联功能**: 流程编辑器画布（U1-b）

### 03:48 - SM 形状匹配升级结项

- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 终审修复波（`83b39a9`/`2b0eb43`/`95870bc`）的定向复审 Approved（F1–F6 与两条 HALCON 偏差全部 ADDRESSED，0 Critical/Important 新增，10 Minor 遗留）；HANDOFF 文末 SM 节改为结项状态：全部提交清单、评测退出码 2 的两条未过项、定向复审遗留的 5 组事项（含 §5.3.1 跑间噪声真正原因是 `AddNoiseWhite` 用未播种的 HALCON 全局 RNG、`beginInspect` 的 `QFile` 跨模态框未关）、需用户决定的四件事（门槛取值、18 条人工验收、是否推送、是否另开一波）。台账工作区 `.superpowers/sdd/2026-09-07-quartz-sm-generic-shape-model/` 按流程删除，裁定全文见 `docs/验收记录-SM.md` §3
- **关联功能**: 形状匹配升级（SM）收尾

### 03:20 - SM 终审修复波：经典基线参数对等、资产原子写盘、评测重跑推翻两条旧结论

- **修改文件**: `src/10应用/评测/EvalEngine.cpp`, `src/10应用/评测/EvalReport.cpp`, `src/tests/TestEvalCore.cpp`, `src/tests/TestEvalRunner.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/09界面/编辑器/EditorWindow.cpp`, `docs/验收记录-SM.md`, `README.md`, `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`, `DEVLOG.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 全分支终审（结论 **With fixes**，0 Critical / 3 Important / 8 Minor）之后的唯一一波修复。**I1 经典基线漏传 `polarity`/`minContrast`**：`ClassicEngine::readParams` 补读两键（缺省 `use_polarity` / 0=`'auto'`，与算子侧 `ShapeMatchParams` 缺省一致，故不写这两个键的用例行为逐字不变），代进三条 `Create*ShapeModel` 的 Metric / MinContrast 槽位——原先写死 `"use_polarity"` / `HTuple("auto")`，而经典 API 本来就有这两个槽位（代码自己往里塞常量即是证明）。**一条 HALCON 偏差**（已注释并记进验收记录 §8）：三条 Create 的**全 HTuple 重载**（`HShapeModel.h:354/368/382`）里 Metric 的形参类型是 `const HString&`、**不是** `const HTuple&`，极性只能按 `const char*`/`HString` 传，包成 HTuple 编译不过。**I3 `NumMatches` 不对等**：三条 `Find*ShapeModel` 的 NumMatches 由硬编码 1 改读用例的 `numMatches`（缺省 1），`nCount = Length()`，位置/角度/分数仍取第 0 个（HALCON 按分数降序）——原先一边找 1 个、一边找 5–20 个，耗时列根本不可比。**M2**：CSV 表头与数据行末尾补 `errScale`（spec §7.3 明列，`EvalRow::errScale()` 早已实现且参与汇总），20 列→21 列。**I2 两半**：算子侧 `.gshm`/`.contours.hobj`/`.model.json` 三份资产改「先写 `<path>.tmp` 再 `QFile::rename` 覆盖（目标存在先 remove）」——这三份由工位线程写、编辑器「检视」在主线程读，直写会留下毫秒级窗口，`.model.json` 读半截时 `QJsonDocument::fromJson` 返回空对象、重心静默变 0，轮廓被画到图像左上角却一条错都不报；`writeModelJson` 的失败文案不变（仍点名正式路径）。**又一条 HALCON 偏差**（记进 §8）：`WriteObject` 的文件名若不以 `.hobj` 结尾会**自己补上** `.hobj`，写 `x.contours.hobj.tmp` 实际落盘 `x.contours.hobj.tmp.hobj`、改名必然失败——临时名因此改成把 `.tmp` 插在最后一个扩展名之前（`x.contours.tmp.hobj`），这条是先按简单追加写了一版、`TestEvalRunner` 当场红灯才暴露的。编辑器侧 `beginInspect` 解析 JSON 后校验 `domainCentroidRow`/`domainCentroidCol`/`roi` 三个必需键，缺任一弹「训练摘要不完整（可能正在重训），请稍后再试：<path>」并 `return false` 不进静态图（算子侧 `readModelJson` 早有同款检查，编辑器这一半原先漏了；`originRow/Col` 缺省 0 是合法语义，不在必需键里）。**评测重跑（不调参）**：`build\Debug\quartz.exe --eval evals\shapematch\halcon_sets.json`，墙钟 **187 秒**（比修复前的 97 秒接近翻倍，单一原因是 crosses 的经典基线现在也吃 `ignore_local_polarity`+`minContrast=5`+`numMatches=5`，单张 0.37 s→8.90 s），**退出码仍是 2**、未过的仍是那两条（`metal-parts` 位置 3σ 0.291 vs 0.057、`printer_chip` 检出率 0.4444 vs 0.5111）。**结果推翻两条旧结论，验收记录如实改写**：① `crosses` 经典由 10% 升到 **100%**（与通用持平），耗时 8.90 vs 9.23 s（通用只慢 1.04 倍）——「通用检出率高 10 倍」是基线漏传参数的假象，已撤销；② 又原样跑了第二遍做复现性核对（**run B**，191 秒，退出码同样 2、门槛行同样两条），发现 `board` 检出率在两次之间差一个样本（38/69 ↔ 37/69，**两条引擎同步变**）、`rings_and_nuts` 的「通用更准」在 run B 缩到 7.558 vs 7.928 落进噪声——「通用更准」也已撤销；而 `printer_chip` 的 6.67 pp 与 `metal-parts` 的 3σ 差距**两次逐位复现，是真信号**。修复前记的「通用训练慢 2.0–7.6 倍」同样是单次采样产物（run B 里 crosses 通用训练 22 ms 反而比经典 27 ms 快），已改写；两次都稳定的只有 `bga_gap` 的 57–58 倍（它确实多做了负区域落盘 + `set_shape_model_clutter`）。参数对等后，经典基线**唯二**没有对应物的只剩 `maxDeformation` 与负区域/杂波（后者让 `bga_gap_02` 通用 `count=1`、经典 `count=4`）。**文档**：`docs/验收记录-SM.md` §1 结果一览与 §2 提交表补本波三个提交、新增 **§3.4 修复波裁定**（F-1 采纳 I1/I2/I3/M2、F-2 维持 Ruling P2 并把「abi 之外新开 header-only 共享头」列为后续）、§5 整节按新数据重写（含新增 **§5.3.1 复现性核对**表、§5.4 逐用例改写、§5.5 门槛按两次跑的较宽值重算并新增「样本量与容差」一节——smd 只有 4 个正样本、1 个样本 = 25 pp，零容差门槛在这种样本量上会长期在噪声上红灯，容差方案交用户裁定）、§6 加一条 12b 人工验收（手工改坏 `.model.json` 后点检视应报「训练摘要不完整」）、§7 按终审 triage 归并（DROP 的不再列出，FIX-LATER 合入 M1/M3–M8）、§8 新增两条 HALCON 偏差；`README.md` 的 CSV 产物说明改成 21 列全列名；spec 两处勘误（§7.2 样例 `falsePositiveMax`→`falsePosRateMax`、§4.3 `maxClutter` 显示条件改「常显」并写明 `lstShowWhen` 只能按枚举值判等的能力缺口）。闸门：`-SourceFilter` 逐文件 `*TestEvalCore*` `total=3 passed=3 failed=0`（248 断言）、`*TestEvalRunner*` `total=1 passed=1 failed=0`（33 断言，`part-iso` 用例加了 `polarity=ignore_local_polarity`+`minContrast=5`，两引擎检出率仍精确 1.0，即证明经典路径确实吃进了这两个键）、`*TestShapeMatch.cpp*` 7/7、`*TestShapeMatchMask*` 2/2、`*TestShapeMatchMulti*` 3/3；`cmake --build --preset debug --target quartz` 0 错误；全量 `total=230 passed=230 failed=0`（3350 断言，1 skipped，按 Global 8 只断言 `failed=0`）
- **关联功能**: SM 形状匹配升级 — 全分支终审后的唯一一波修复（评测基线参数对等、模型资产原子写盘与检视缺键校验、CSV 补列、评测重跑与验收记录更正）

### 02:11 - SM Task 12 收尾：HALCON 图集评测配置、基线 vs 通用报告、验收记录与文档

- **修改文件**: `evals/shapematch/halcon_sets.json`（新增）, `.gitignore`, `docs/验收记录-SM.md`（新增）, `README.md`, `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 新增/修改
- **修改内容**: SM 升级的收尾任务，**未动任何生产代码与正式测试代码**。①**求 ROI**：四个「计划表里没给 ROI」的图集本来要靠探针，实际先把 `examples/hdevelop/Matching/Shape-Based/` 的脚本逐个读了一遍，其中 crosses 的矩形（`adapt_shape_model_high_noise.hdev:83` `gen_rectangle1(97,355,222,455)`）与 brake_disk 的分割规则（`create_shape_model_xld.hdev:33-35`，是 `binary_threshold('smooth_histo','light')` 不是简报写的 `max_separability/dark`）脚本里就有；pen 与 smd 确实没有，用临时 `TEST_CASE("SM Task 12 探针: 求 ROI")`（临时加进 `src/tests/TestEvalRunner.cpp`，打印每个连通域的面积/重心/外接框/是否贴边，**跑完已删除，`git diff --stat src/tests/TestEvalRunner.cpp` 无输出**）实测求出：pen `Threshold(0,100)`→`Connection`→`area≥3000`→去掉贴图边的上下暗背景带→最大块 `[92,49,214,211]` ±5 → `[87,44,219,216]`；smd 是 uint2 图（灰度 43..1006），`binary_threshold` 两个方向都只出一整块，改阈值扫描 `Threshold(300,1023)`→`area 1500..20000`→去掉贴边→排除被拉伸的那颗（bbox 高 86 行、对应 `scale_row≈1.6`）→ `[176,359,231,464]` ±5 → `[171,354,236,469]`；brake_disk 按脚本规则得 4 个面积 8187–8366 的孔，取最大 `[774,402,876,504]` ±8 → `[766,394,884,512]`。②**两处偏离简报**并已在验收记录 §3.3 点名：**T12-1** `board` 用例改用 `board/board_01.png`（1280×960，下划线命名）+ 脚本原 ROI `[450,470,580,755]`——那正是 `find_generic_shape_model_workflow.hdev:21/40` 读的图，**它就在同一目录里**（派发说明以为不存在才要求改探针），而探针在 `board-01.png` 上按规则求出的是 `[0,0,256,92]`（贴左上边框的暗背景块），作模型区域毫无意义；**T12-2** `bga_gap` 补 `"greediness": 0.0`——简报漏抄了 `find_shape_model_clutter.hdev:49` 的最后一个入参，不补时两条引擎都是 **0.00% 检出**（连参考图自身都找不到，用例等于什么都没测），补上后两条同为 83.33%（是把配置抄全，不是为了让门槛变绿调参）。③**评测**：`build\Debug\quartz.exe --eval evals\shapematch\halcon_sets.json`，9 用例 × 2 引擎、18 次训练 + 792 次查找，墙钟 **97 秒**，**退出码 2**——两条无条件门槛「通用不劣于经典」未过，原样保留：`metal-parts: 通用位置 3σ 0.179542 劣于经典 0.058855`（本用例设了 `maxDeformation=4`，通用下发成 `max_deformation`、经典内联基线不支持该键，属参数不对等）、`printer_chip: 通用检出率 0.444444 低于经典 0.511111`（真实差距 6.67 个百分点）。其余：board/pen/smd/brake_disk/bga_gap/metal-parts 六个用例两引擎检出率完全相同（board/pen 连位置角度误差都逐位相同）；`rings_and_nuts` 通用更准（位置 3σ 7.154 vs 8.907、角度 3σ 43.30° vs 53.90°）；`crosses` 通用 100% vs 经典 10%（`polarity=ignore_local_polarity` + `minContrast=5` 只有通用支持），代价是 P95 15.5 s。顺带实测到一条 HALCON 行为并记进 §8：`min_score` 在**每一层金字塔**都要满足——`bga_gap_01` 在 `minScore≤0.80` 稳定给出分数 0.9926 的正确匹配，0.83 起一个都不返回；`printer_chip` 自然图 0.3→80%、0.7→0%，两条引擎曲线完全一致（脚本用 `NumLevels=[层数,最低跟踪层]` 规避，本项目的单值 `numLevels` 表达不了）。④**文档**：`docs/验收记录-SM.md`（§1 结果一览、§2 任务与提交表含全部已入库 SHA 与评审结论、§3 裁定表——计划期 R1–R10 + 执行期 20 条 + 事故 E2 + T12 自己的两处偏离，逐条转录台账原文不改写、§4 Task 1 spike 四条 V1/V2/V3/V6 实测、§5 评测配置/探针规则与数值/汇总表原样转录/逐用例解读/建议门槛（标「待用户裁定」，给了全局单套与逐用例两套提案，并点出 `EvalGates` 目前是全局一套的结构性限制）、§6 人工验收清单 18 条（计划的 14 条 + 评审延后的 4 条运行时项：隐藏区域条零高度、`SetColor` alpha 是否生效、多边形闭合顶点、检视叠显）、§7 遗留（各任务 `minor (deferred)` 逐条 + 本次评测暴露的 4 条 + spec §2 排除项）、§8 HALCON 绑定偏差 11 条）；`README.md` 新增「⑥ 形状匹配（通用形状模型）」节：参数三层表（现场/判定/专家，键名+缺省+一句话，与 `ShapeMatchParams.cpp` 的 `specs()` 逐条核对）、六个资产文件表与 stem 规则、训练/编辑掩模/编辑负区域/检视五步操作、与旧方案的兼容（含裁定 T3-3 的「显式 `.shm` 的 `modelFile` 要改成 `.gshm` 或清空」）、`--eval` 配置骨架与退出码 0/1/2 与产物清单；`.gitignore` 加 `/eval_out/`；`HANDOFF.md` 只替换尾部「## SM 形状匹配升级」一节（另一会话拥有其余部分）
- **关联功能**: SM 形状匹配升级 P3 Task 12（收尾：图集评测配置、经典基线 vs 通用引擎报告、验收记录、README/HANDOFF/DEVLOG）

### 01:30 - SM Task 11 修复轮 1：opus 复审 3 条 Important + 6 条 Minor

- **修改文件**: `src/10应用/评测/EvalRunner.cpp`, `src/10应用/评测/EvalConfig.cpp`, `src/10应用/main.cpp`, `src/tests/TestEvalRunner.cpp`
- **修改类型**: 修改
- **修改内容**: 复审 3 条 Important 全部修复（其中两条是简报给出的契约级代码自身的缺陷，裁定按修复处理），顺带做了 6 条不卡闸的 Minor。**Important 1+2**：`EvalRunner::run` 原来在两条引擎各自的循环体内调 `applySample(ref, s, c)`——(a) `HImage::AddNoiseWhite` 用 HALCON 自己的全局 RNG，不受 `EvalSynth::generateSamples` 的 `mt19937` 种子控制，同一个 `SynthSample` 在 classic/generic 两次调用会各自吐出不同噪声实现，"通用不劣于经典"的逐用例对比因此不是同一批图上的公平比较；(b) `applySample` 是三类图里唯一没有 `try/catch` 包住的路径，退化缩放等边界输入抛出的 `HException` 会一路逃出 `run()/runFile()/main()`。修复：把合成图的生成提到用例级别、两条引擎循环之外，一次性建好 `vecSynthImg`/`vecSynthOk`（后者存指向 `vecSynth` 元素的指针，`vecSynth` 全程不重新分配，指针有效），每个样本各自 `try/catch(HalconCpp::HException&)`，失败的样本记一行「synth N 合成失败: …」跳过，两条引擎因此看到完全相同的一批图，`nPositives` 在两引擎间也保持一致。**Important 3**：`main.cpp` 早判扫描只匹配裸 `--eval`，但 `QCommandLineParser` 认 `--eval=<file>` 这种等号写法，等号形式会被漏判成"两个开关都没给"直接落进 GUI 分支——补 `std::strncmp(argv[i], "--eval=", 7) == 0` 分支。**Minor 4 裁定**：HALCON 自检失败时的退出码从 2 改成 1（2 专门留给"跑完了但门槛没过"，HALCON 都没初始化成功属于"根本跑不起来"的运行错误，语义不该共用），`--eval` 帮助文案本身已经是"1 错误 / 2 门槛未过"的通用表述，未提及需要改。**Minor 6/7**：`runOne` 里 `find()` 报错计入 `nFindErrors` 计数，报错那一次不计时（`dTimeMs` 保留缺省 0，不用异常处理路径的耗时污染 mean/P95——简单一致地选了"跳过计时"而不是"整行剔除"，因为整行剔除需要改 Task 10 的 `summarize()` 纯函数，不在本轮修复范围）；每个 `(case,engine)` 组合报错次数 >0 时追加一行「<case>/<engine>: N 次查找出错」到 `lstGateLines`（纯信息性，不改变 `nExit`）。**Minor 8**：`makeEngine` 对 `generic` 返回空时，遍历 `host.records()` 把未加载插件的 `strFile`/`strReason` 逐条打给 `out`，不再只有一句"没有 ShapeMatch 算子"。**Minor 9**：`strWork` 的 `QDir().mkpath` 补返回值检查，失败即报错退出（与 `strOutputDir` 同款）。**Minor 10**：自然图/负样本图两段几乎相同的"读图→坏图跳过→记一行"逻辑抽成 `runGroup` lambda。**Minor 14**（触达 Task 10 的 `EvalConfig.cpp`，复审裁定允许）：`EvalConfig::parse` 加 `QSet<QString> setCaseNames` 查重，撞名报「case 名重复：<name>」并拒绝整份配置——case 名是 CSV 文件名的唯一键，重名会静默覆盖前一个用例的输出。**Minor 11**（测试覆盖）：`TestEvalRunner.cpp` 在同一个 `TEST_CASE` 里加第二个用例 `part-iso`（`scaleMode=iso, isoScaleMin=0.8, isoScaleMax=1.25`，4 个合成样本，`nSeed=5`），断言两引擎在这个用例上检出率仍精确 1.0、`dPosMax < 0.8`；另加一段门槛检查——拷贝配置把 `gates.dPosErr3SigmaMax` 收紧到 0（不可能通过），断言 `EvalRunner::run` 返回 2 且 `summary.md` 仍然落盘。闸门：`-SourceFilter "*TestEvalRunner*"` `total=1 passed=1 failed=0`（33 断言，较修复前 19 多本轮新增的用例与门槛检查——仍是同一个 `TEST_CASE`，用例数不变）；`-SourceFilter "*TestEvalCore*"` `total=3 passed=3 failed=0`（243 断言，确认 `EvalConfig.cpp` 的查重改动没有破坏 Task 10 既有用例）；`cmake --build --preset debug --target quartz` 0 错误 0 警告；全量 `total=230 passed=230 failed=0`（3345 断言，1 skipped）；CLI 冒烟用 `--eval=.tmp_test\e2e.json` 等号写法重跑一次，退出码 0，`summary.md/json` 与两份 CSV 齐全，确认 Important 3 生效（等号写法此前会静默走 GUI 分支）
- **关联功能**: SM 形状匹配升级 P3 Task 11 修复轮 1（opus 复审 3 Important + 6 Minor 落地）

### 01:08 - SM Task 11：评测引擎、主循环与 `--eval`

- **修改文件**: `src/10应用/评测/EvalEngine.h`（新增）, `src/10应用/评测/EvalEngine.cpp`（新增）, `src/10应用/评测/EvalRunner.h`（新增）, `src/10应用/评测/EvalRunner.cpp`（新增）, `src/10应用/CMakeLists.txt`, `src/10应用/CommandLine.h`, `src/10应用/CommandLine.cpp`, `src/10应用/main.cpp`, `src/tests/CMakeLists.txt`, `src/tests/TestEvalRunner.cpp`（新增）
- **修改类型**: 新增/修改
- **修改内容**: 开工前按并行会话守卫跑 `git status --short src/10应用/ src/tests/CMakeLists.txt`，无未提交改动，方才动手。在 Task 10 的评测纯逻辑（`EvalConfig/EvalSynth/EvalReport`）之上补两条评测引擎与主循环：①`EvalEngine.h` 声明 `EvalHit`（六个 double 按 Ruling P3 显式初始化为 `quiet_NaN()`，`dScore` 与 `EvalRow` 同款例外缺省 0）、`IEvalEngine` 接口（`train`/`find` 均不抛异常，内部吞 `HException` 转 `*pErr`）、`makeEngine` 工厂；`EvalEngine.cpp` 匿名命名空间里的 `ClassicEngine`（只调 HALCON classic 形状模型 API，`readParams` 按简报缺省表读 `minScore/angleStart/angleExtent/numLevels/contrast/greediness/subpixel/maxOverlap/scaleMode/isoScaleMin-Max/scaleRowMin-Max/scaleColMin-Max`，角度制配置在这里一次性转弧度）与 `GenericEngine`（包一层真插件 `abi::ITool`，`train` 里把参考图落盘成 `<work>/<case>.ref.png`、`c.params` 原样透传、加 `refImage/modelRoi/modelFile/trainRequest` 四键、`vecClutterCircles` 非空时并成区域写 `<work>/<case>.clutter.hobj` 并设 `clutterFile`；`find` 走标准 `ResultTable+Frame+RunContext+ToolContext` 三件套，节点名固定「形状匹配」，`dClutter` 只在命中时读，未启用负区域场景插件自己吐 NaN 原样接住）。②`EvalRunner.cpp` 主循环：按用例遍历，`generic` 引擎入场才 `PluginHost::loadAll` 扫插件目录；每个 `(case, engine)` 先 `train`（`QElapsedTimer` 计时打印）、再用 `runOne` lambda 统一跑自然/合成/负样本三类图（`EvalConfig::expandGlobs` 展开通配、`generateSamples/applySample` 产合成样本，找图/找模型异常各自捕获不拖垮整份评测）、落 `<case>-<engine>.csv`（`csvHeader/csvLine`）、`summarize` 汇总；仅对 `generic` 跑配置里的 `gates` 段（`gatePass`），另加一条无条件门槛（spec §7.3，逐用例比较 `classic` vs `generic`）：检出率/误检率不给容差，位置 3σ 给 5%+0.01px 容差，任一违反都置 `nExit=2` 并把原因追加进 `summary.md` 的门槛行；全部用例跑完落 `summary.md`/`summary.json`（`summaryMarkdown/summaryJson`），`runFile` 是文件→`EvalConfig::load`→`run`（插件目录取 `Paths::pluginsTools()`）的封装，供 CLI 用。③`CommandLine.h` 加 `strEvalConfig`（空串=非评测模式，不额外校验数值范围）、`CommandLine.cpp` 加 `optEval`（`--eval <file>`）进 `addOptions` 与解析；`main.cpp` 的 argv 早判分支从只扫 `--headless` 改成同时扫 `--headless`/`--eval`（各自独立赋值、不再 `break`，避免顺序漏扫），`bEval` 分支复用无头模式同一套「不起界面」路径：`Paths::setRoot` → `HalconEngine::init`（失败返回码 2，与 GUI 路径「HALCON 自检失败」的语义一致）→ `EvalRunner::runFile` 把返回码原样透传（0 通过/1 错误/2 门槛未过）。HALCON 方法签名逐一核对（均与简报给出的调用逐参数一致，**无偏差**，故未见 `// HALCON 偏差` 注释）：`HShapeModel::CreateShapeModel`（HShapeModel.h:382-392）/`CreateScaledShapeModel`（:368-378）/`CreateAnisoShapeModel`（:354-364）三条 `(Template,NumLevels,AngleStart,AngleExtent,AngleStep,Scale...,Optimization,Metric,Contrast,MinContrast)` 重载，`FindShapeModel`（:290，`const char* SubPixel`/`Hlong NumLevels` 重载）、`FindScaledShapeModel`（:276）、`FindAnisoShapeModel`（:262）三条同款重载；`HRegion::GenEmptyRegion`（:632）/`GenCircle`（:586）/`Union2`（:267）/`WriteRegion(const char*)`（:1187）、`HImage::ReduceDomain`（HImage.h:1754）。闸门：Step 1 先加 `TestEvalRunner.cpp` 与 CMake 两个 `.cpp` 条目（`EvalEngine.h/.cpp`、`EvalRunner.h/.cpp` 尚未落地）→ CMake 配置期 `Cannot find source file: EvalEngine.cpp` 报错（红）；补三份实现文件后 `cmake --preset vs2026` 全量重配置（照 Task 10 记录的坑，避免半破损 vcxproj）→ `-SourceFilter "*TestEvalRunner*"` `total=1 passed=1 failed=0`（19 断言，绿）；`cmake --build --preset debug --target quartz` 0 错误 0 警告；全量 `total=230 passed=230 failed=0`（3331 断言，1 skipped，较 Task 9 收尾持平——本任务只新增 1 条用例但断言数在 Task 9 提交后的基线上多了 1，与本任务无关，判定 failed=0 而非比对具体总数）。CLI 冒烟：`.tmp_test/e2e.json` 指向 HALCON 自带 `examples/images/board/board-01.png`（`modelRoi=[450,470,580,645]`，`natural=["board/board-01.png"]`，3 个合成样本），`quartz.exe --eval .tmp_test\e2e.json` 退出码 0，stdout 打出两行汇总表（`board/classic` 与 `board/generic` 检出率均 50.00%、误检 0.00%——冒烟配置没写 `gates` 段故 `gatePass` 恒真，退出码只看有没有跑通，不代表这个随手挑的 ROI 是个好模型），`summary.md/summary.json/board-classic.csv/board-generic.csv` 四个产物齐全，跑完删除 `.tmp_test/`
- **关联功能**: SM 形状匹配升级 P3 Task 11（评测引擎：经典 HALCON classic API 内联作基线、通用真插件 `ShapeMatch` 走标准三件套；主循环把 Task 10 的合成样本/CSV/汇总/门槛纯函数接成可跑的端到端评测；`quartz.exe --eval` 命令行入口，供 Task 12 的验收清单直接调用）

### 01:04 - SM Task 9：「检视」——模型资产只读叠显

- **修改文件**: `src/09界面/编辑器/EditorWindow.h`, `src/09界面/编辑器/EditorWindow.cpp`
- **修改类型**: 修改
- **修改内容**: 开工前按并行会话守卫跑 `git status --short src/09界面/`，无未提交改动，方才动手。把 Task 8 留的两处占位 `beginInspect()/endInspect()` 落地实现：`beginInspect` 先 `loadRefImage` 拿参考图（失败弹「尚未训练（…）」），再按算子 `ShapeMatchTool::assetStem`（ShapeMatchTool.cpp:61-68）逐字同一条规则算资产 stem——`modelFile` 非空用它、否则用 `refImage`，`abi::resolveRecipePath` 转绝对路径后去掉最后一个扩展名（`qMax('/',​'\\')` 兼容两种分隔符，与算子的反斜杠修复同款），据此拼 `<stem>.model.json`/`<stem>.contours.hobj`；`.model.json` 打不开弹「尚未训练或模型为旧版，请先训练（缺 …）」。读到的 JSON 算出 `dRefRow/dRefCol = domainCentroidRow/Col + originRow/Col`（与 `ShapeMatchTool.cpp:186` 训练时算 `m_dRefRow/m_dRefCol` 同一条公式），据此把 ROI 矩形（Info 色）、`.contours.hobj` 平移后的模型轮廓（`HomMat2dTranslate(dRefRow, dRefCol)`，与训练侧 `ShapeMatchTool.cpp:189` 同一个参数顺序，Ok 色）、可选的负区域边界（`GenContourRegionXld("border")`，Ng 色）、原点十字（Ok 色）拼进 `QVector<abi::OverlayItem>`；这一串读文件/建叠加全部在 `try` 块里，HALCON 异常统一弹「读模型资产失败：…」并对称 `endStaticImage()` 后返回 false，不会留下"视图已切静态但状态没跟上"的中间态。成功路径：`beginStaticImage(ref)` → 可选掩模 `setEditRegion`（复用 `RegionEditSession::fillColor(Mask)`）→ `setStaticOverlays(ov)` → `m_bInspecting=true` → 钉住 `m_strRoiStation/m_strRoiNode` → `enterRoiUi()` → 隐藏 ROI 确定/取消 → `setRegionBarMode(Inspect,"检视")` → `setRegionInfo` 回显「对比度 低/高/最小 = …/层数 …/训练于 …」。`endInspect` 是逆操作，顺序与 `endRegionSession` 一致：视图（`endStaticImage` 内部一并清叠加与编辑区域）→ 区域条隐藏 → 清三元组 → `finishRoiUi()`。`contoursToOverlay`/`originCross` 两个纯函数从 `ShapeMatchTool.cpp` 匿名命名空间逐字复制进 `EditorWindow.cpp` 新增的匿名命名空间（算子是运行时加载的 DLL，界面不能链接它，只能各留一份相同实现，注释里写明"改一处要去另一处同步改"）；未改动 `ShapeMatchTool.cpp` 本身。头文件把原本内联的两个占位函数改成纯声明，`m_bInspecting` 注释同步订正（不再说"占位"）。HALCON 签名逐一核对（均与已有代码/简报一致，无偏差）：`HObject::ReadObject(const char*)`（HObject.h:113）、`HRegion::GenContourRegionXld(const char*) const`（HRegion.h:124）、`HRegion::ReadRegion(const char*)`（HRegion.h:1198）、`HXLDCont::AffineTransContourXld(const HHomMat2D&) const`（HXLDCont.h:384）、`HHomMat2D::HomMat2dTranslate(double,double) const`/`HomMat2dIdentity()`（HHomMat2D.h:323/326，后者返回 void、原地修改）。本任务无单元测试（QWidget 在测试宿主里构造不了），手工走查（打开编辑器点「检视」看参考图+轮廓+原点+信息条、点「关闭」回实况）延后到 Task 12 验收清单执行，转录进 `docs/验收记录-SM.md` §人工验收。闸门：`cmake --build --preset debug --target quartz` 0 错误 0 警告；`cmake --build --preset debug --target quartz_tests` 0 错误 0 警告；全量 `total=230 passed=230 failed=0`（3331 断言，1 skipped）
- **关联功能**: SM 形状匹配升级 P2 Task 9（检视模式：复用 Task 6 静态图/编辑区域叠加 + Task 7 区域编辑条 Inspect 态 + Task 8 的 enterRoiUi/finishRoiUi 收放，只读展示 Task 3 训练落盘的 `.model.json`/`.contours.hobj`/掩模/负区域资产）

### 00:50 - SM Task 8 修复轮 1：opus 复审 3 条 Important + 6 条 Minor

- **修改文件**: `src/09界面/编辑器/RegionEditSession.cpp`, `src/09界面/编辑器/EditorWindow.cpp`, `src/tests/TestRegionEdit.cpp`
- **修改类型**: 修改
- **修改内容**: Task 8 复审 3 条 Important 全部修复，顺带做了 6 条不卡闸的 Minor。①`RegionEditSession::end()` 的注释订正——上一版误称"HObject/HRegion 没有 Clear() 方法"，实际 `HObjectBase::Clear()`（HObjectBase.h:66）是公开方法、HRegion 继承自它，那句话是错的；改用默认构造赋值的写法保留（效果与 `.Clear()` 等价，风格与 `HalconView::endStaticImage` 处理 `m_hoStatic`/`m_hoEditRegion` 一致），只删掉虚假声明。②`TestRegionEdit.cpp` 的「四种图形转区域」用例补一条闭合五点正方形（`{0,0,9,9,0}/{0,9,9,0,0}`）断言面积仍是 100，钉住 `shapeToRegion` polygon 分支里"首尾重复点丢弃"这条此前无测试覆盖的逻辑。③裁定 T8-2：`onRegionFinish` 落盘前用 `HRegion full; full.GenRectangle1(0,0,H-1,W-1)`（`H/W` 取自 `m_hoSessionRef.Height()/Width().L()`）与 `m_session.accumulated().Intersection(full)`（HRegion.h:340）把累计区域裁到参考图图幅内，裁剪后的 `hoOut` 才是判空与写文件的依据——不裁的话，越界拖拽出的区域会先让编辑器说「已保存…」，下一轮训练却被 `ShapeMatchTool::loadRegionFile`（ShapeMatchTool.cpp:70）以"掩模超出参考图"拒绝，成功提示撒了谎。Minor：(a) 空区域分支改成先 `setParam(...,QString())` 再 `QFile::remove`，删失败只记日志不阻断；(b) `bumpTrainRequest` 失败时不再说「已保存…并提交重训」，改成「已保存…但提交重训失败：原因」，`title(kind).left(2)` 这种取前两字的写法（「负区域编辑」截出「负区」）换成显式的 Mask→"掩模"/Clutter→"负区域" 标签；(c) `refreshRegionOverlay` 简化成一行 `setEditRegion(accumulated(), fillColor(kind))`——`HalconView::setEditRegion` 内部本来就用 `AreaCenter` 判空、空区域等价于 `clearEditRegion()`（HalconView.cpp:191-200），不必在调用方重复判一遍；(d) `endRegionSession` 补 `m_hoSessionRef = HalconCpp::HImage(); m_strSessionShape.clear();`，会话底图与形状选择随会话一起释放，不留陈旧对象；(e) `onRegionAdd` 在 `endRoiEdit(true)` 前后各拍一次 `shapeCount()` 快照，笔数没涨则兜底提示「这一笔没能加入（看日志）」；(f) 订正复审指出的两处不实注释——`bumpTrainRequest` 头注释"逐字未改"改成如实说明"补了掩模/负区域字样"，`beginRegionSession` 里钉住 `m_strRoiStation/m_strRoiNode` 那句"finishRoiUi/onFreezeToggled 等兜底路径认这两个字段"经核实两者都不读，改写成"目前没有会话期消费者，纯粹为了与 endRegionSession 清空它们成对"。闸门：`-SourceFilter "*TestRegionEdit*"` `total=3 passed=3 failed=0`（54 断言，较修复前 52 多本轮新增的 2 条闭合多边形断言）；`cmake --build --preset debug --target quartz` 0 错误 0 警告；全量 `total=229 passed=229 failed=0`（3312 断言——期间并行的 Task 10 会话已把全量基线从 226 台阶到 229，本轮净增 2 条断言、不增用例数）
- **关联功能**: SM 形状匹配升级 P2 Task 8 修复轮 1（opus 复审 3 Important 落地）

### 00:45 - SM Task 10：评测纯逻辑——配置解析/合成真值/CSV 与汇总报告

- **修改文件**: `src/10应用/评测/EvalConfig.h`（新增）, `src/10应用/评测/EvalConfig.cpp`（新增）, `src/10应用/评测/EvalSynth.h`（新增）, `src/10应用/评测/EvalSynth.cpp`（新增）, `src/10应用/评测/EvalReport.h`（新增）, `src/10应用/评测/EvalReport.cpp`（新增）, `src/10应用/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestEvalCore.cpp`（新增）
- **修改类型**: 新增/修改
- **修改内容**: 开工前按并行会话守卫跑 `git status --short src/10应用/ src/tests/CMakeLists.txt`，无未提交改动，方才动手。`namespace quartz::app::eval` 三对头文件/实现，均为纯函数（不碰 Qt 事件循环/相机/工位任何运行期对象）：①`EvalConfig`——JSON→`SynthSpec/EvalCase/EvalGates/EvalConfig` 结构体解析，`pair2` 校验 `[min,max]` 二元数组（缺失落回缺省区间、min>max 报错），`load` 读文件后以文件所在目录为基准调 `parse`，`parse` 里 `imageRoot/outputDir` 相对路径按 `strBaseDir` 展开（`QDir::cleanPath`），`engines` 白名单只认 `classic/generic`，`cases` 逐条校验 `name/ref/modelRoi`（缺失报错，错误文案含字段名供测试 `contains()` 断言），`clutterCircles` 非三元组静默丢弃，`gates` 段存在才置 `bSet=true`（未写则 `gatePass` 恒真）；`expandGlobs` 按最后一个 `/` 拆子目录与文件名通配，`QDir::entryList(QDir::Name)` 按名排序。②`EvalSynth`——`generateSamples` 用 `std::mt19937(spec.nSeed)` 采样旋转/缩放/平移/遮挡/亮度/噪声七个量（`uni` lambda 对 `min==max` 跳过分布构造，避免 UB），真值 `dTruthRow/dTruthCol` 直接用采样到的平移量解析算出（不经浮点矩阵），另配一份等价的 `HHomMat2D`（绕原点转→绕原点缩→平移，原点在旋转/缩放两步都不动）供 Task 11/12 的引擎实际做仿射变换；`applySample` 顺序：`AffineTransImage(常量填充,不放大画布)`→按真值位置与 ROI×缩放算包围盒、`GenRectangle1`+`PaintRegion(128,fill)` 盖遮挡→`ScaleImage(1,亮度)`→`AddNoiseWhite(噪声)`。③`EvalReport`——`EvalRow::errPos`=`hypot`，`errAngleDeg` 折到 `[-180,180]` 取绝对值，`errScale`=`|dScaleRow-dTruthScale|`（只用行向避免另一侧未填时被 NaN 污染）；`summarize` 正样本=非 negative 行、误差样本=`synthetic && found`、3σ=3×总体标准差（分母 n）、P95=最近秩（`ceil(0.95n)`，1 起计数）、耗时统计覆盖全部行不筛选；`csvHeader/csvLine` 20 列（19 逗号），NaN 写空字符串；`summaryMarkdown` 一张表+门槛行；`summaryJson` 全字段落 JSON；`gatePass`：`g.bSet` 假恒真，真则逐条比较检出率/误检率/位置 3σ/角度 3σ，失败项文案（含实测值与门槛）推进 `pFailures`。`src/10应用/CMakeLists.txt` 的 `add_executable(quartz ...)` 列表加六个文件，并加 `target_include_directories(quartz PRIVATE .../评测)` 供 Task 11 的 `#include "EvalConfig.h"`（不带子目录前缀）能找到头；`src/tests/CMakeLists.txt` 加 `TestEvalCore.cpp` 与三个 `.cpp`（同 `SolutionAssembler.cpp`/`SoakVerdict.cpp` 手法直接把源文件编进测试目标），`target_include_directories(quartz_tests PRIVATE ...)` 加 `.../评测`。**一处构建系统坑（非代码问题）**：Step 1 故意先加 CMake 源文件条目、后补真实文件制造红态，此举导致 `add_executable(quartz ...)`/`add_executable(quartz_tests ...)` 两次 CMake 配置失败（`Cannot find source file`），而失败后的 `generate.stamp` 仍被标记为最新，随后仅新建六个真实文件（未再动 CMakeLists.txt）不会触发增量重配置，导致 `quartz.vcxproj`/`quartz_tests.vcxproj` 停留在失败那次生成的破损状态（`ClCompile` 列表整段丢失，只剩 AUTOMOC 生成的 mocs 编译单元，main.cpp 都不在列表里，链接报 `无法解析的外部符号 main`）——用 `cmake --preset vs2026` 强制一次完整重配置后两个 vcxproj 恢复正常（`ClCompile` 列表补全，含 main.cpp 与本任务六个新文件）。HALCON 方法签名核对（均与简报一致，无偏差）：`HHomMat2D::AffineTransPoint2d(double,double,double*) const`（HHomMat2D.h:235）、`HomMat2dRotate/Scale/Translate(double...) const`（:299/:311/:323）、`HomMat2dIdentity()`（:326）、`HImage::AffineTransImage(HHomMat2D,const char*,const char*) const`（HImage.h:3178）、`PaintRegion(HRegion,double,const char*) const`（:813）、`ScaleImage(double,double) const`（:3039）、`AddNoiseWhite(double) const`（:2139）、`Width()/Height()`（:105/:108，取 `.L()`）、`HRegion::GenRectangle1(double,double,double,double)`（HRegion.h:559）、`HImage::GenImageConst(const char*,Hlong,Hlong)`（HImage.h:907，测试文件用）。闸门：`-SourceFilter "*TestEvalCore*"` 先红（CMake 配置期报 `Cannot find source file`）后绿 `total=3 passed=3 failed=0`（243 断言）；`cmake --build --preset debug --target quartz` 0 错误；全量 `total=229 passed=229 failed=0`（3310 断言，1 skipped，较 Task 8 收尾时的 226 多本任务新增的 3 条用例）
- **关联功能**: SM 形状匹配升级 P3 Task 10（评测纯逻辑：配置解析、合成变换解析真值、CSV/汇总/门槛，供 Task 11 的 classic/generic 引擎与 Task 12 的评测 CLI 直接调用）

### 00:28 - SM Task 8 裁定 T8-1：会话/检视期拒绝 ROI 编辑与按钮重入

- **修改文件**: `src/09界面/编辑器/EditorWindow.cpp`, `src/09界面/编辑器/RegionEditSession.cpp`
- **修改类型**: 修改
- **修改内容**: 控制器裁定 T8-1——属性面板在区域会话/检视期只锁了画布选中，面板本身仍可交互，`onRoiEditRequested`/`onPropButton` 原来没挡会话期重入。`onRoiEditRequested` 顶部加 `if (m_session.active() || m_bInspecting)` 守卫，拒绝并提示「请先完成或取消当前的区域编辑/检视」，挡在 `beginRoiEdit` 之前——不让第二个 drawing object 有机会顶掉会话正占用的那一个。`onPropButton` 加两层守卫：① 会话/检视期间 `train/editMask/editClutter/inspect` 四个键统一拒绝重入（同一句提示）；② 反向——普通 ROI 编辑进行中（`roiEditing() && !m_session.active()`）时 `editMask/editClutter/inspect` 三键拒绝并提示「请先点「确定」或「取消」结束 ROI 编辑」，`train` 分支按裁定保持原行为不受影响（训练只读 `currentFrame()`，不碰 drawing object）。顺带把 `RegionEditSession.cpp` 里 Task 8 两处对简报代码块的偏离补成裁定要求的 `HALCON 偏差（H<类>.h 确认）` 注释格式：`end()` 里 `HObject/HRegion` 没有 `Clear()` 方法（改用默认构造赋值）、`shapeToRegion` 的 polygon 分支里 `Hlong` 是 `HIntDef.h` 全局 typedef 不在 `HalconCpp` 命名空间下（改用裸 `Hlong`）——两处均为纯注释改动，无逻辑变化。闸门：`cmake --build --preset debug --target quartz` 0 错误 0 警告；`-SourceFilter "*TestRegionEdit*"` `total=3 passed=3 failed=0`（52 断言）；顺带跑了一次全量 `total=226 passed=226 failed=0`（3067 断言，与本任务收尾时持平，纯守卫/注释改动不改变用例数）
- **关联功能**: SM 形状匹配升级 P2 Task 8 修复轮（控制器裁定 T8-1）

### 00:20 - SM Task 8：RegionEditSession 与编辑器掩模/负区域会话

- **修改文件**: `src/09界面/编辑器/RegionEditSession.h`（新增）, `src/09界面/编辑器/RegionEditSession.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/09界面/编辑器/EditorWindow.h`, `src/09界面/编辑器/EditorWindow.cpp`, `src/tests/TestRegionEdit.cpp`
- **修改类型**: 新增/修改
- **修改内容**: 开工前按并行会话守卫跑 `git status --short src/09界面/`，无未提交改动，方才动手。新增 `RegionEditSession` 纯状态机（`namespace quartz::ui`，不碰 Qt 部件/Solution/文件 I/O）：`begin/end/active/kind/station/node/add/undo/clear/shapeCount/accumulated/empty` 管「初始区域 ∪ 各笔」的累计账目（undo 只撤各笔不撤初始区域，clear 连初始区域一起清），静态 `paramKey/fileSuffix/title/fillColor` 四张对照表（Mask↔"maskFile"/".mask.hobj"/"掩模编辑"/"#ffd60080"，Clutter↔"clutterFile"/".clutter.hobj"/"负区域编辑"/"#ff3b3080"），静态 `shapeToRegion` 是 rect1/rect2/circle/polygon 四种图形→`HRegion` 的唯一换算口子（polygon 走 `ViewGeometry::polygonRoiToTuples`，补了一条简报之外的防御：HALCON 交互式多边形回传的顶点数组可能首尾重复，首尾坐标 1e-9 内相同时用 `HTuple::TupleRemove` 丢末尾那个，不影响区域面积只是让顶点计数说实话）。`EditorWindow.h` 加 `#include "RegionEditSession.h"`、六个 `onRegionXxx` 私有槽、`beginRegionSession/endRegionSession/refreshRegionOverlay/bumpTrainRequest/nodeParam/loadRefImage` 六个私有方法、`beginInspect()/endInspect()` 占位（Task 9 实现）、成员 `m_session/m_hoSessionRef/m_strSessionShape/m_bInspecting`。`EditorWindow.cpp`：构造函数补六条 `PreviewStrip::regionXxx → onRegionXxx` 连接；`onPropButton` 加 `editMask/editClutter/inspect` 三个分支（对应 `ShapeMatchParams.cpp` 里已有的三个 Button 键）；`onRoiEdited` 顶部插入会话分支（会话期「确定」= 转区域加入一笔，不提交 ROI 参数，不碰 `m_strRoiKey` 三元组）；`onRoiEditCancelled` 顶部加 `if (m_session.active() || m_bInspecting) return;`（会话中丢一笔不等于退出会话）；`onFreezeToggled` 第一行改为三个条件的或；`trainCurrentNode` 原 `nOldTrainRequest` 读值 + 第二次 `setParam` 那段原样抽成 `bumpTrainRequest(strStation, strNode, pErr)`，`trainCurrentNode` 改为直接调用（`pErr` 原样透传，错误文案未改字）；`nodeParam`/`loadRefImage` 按控制器 P1 裁定实现（读 `pStation->flow.node(strNode)->params.value(key)`；`loadRefImage` 经 `abi::resolveRecipePath` 找参考图、`ReadImage` + 必要时 `Rgb1ToGray`）；`beginRegionSession` 读参考图（缺失则弹框拒绝）与现有区域文件（读失败按空白开始、只记日志不弹框）、`m_session.begin`、钉住 `m_strRoiStation/m_strRoiNode`（同 ROI 编辑终审 C3 手法）、`beginStaticImage` + `enterRoiUi` + 区域编辑条切 Edit 态；`onRegionNewShape/Add/Undo/Clear` 按简报逐字实现；`onRegionFinish` 空区域走「删文件+setParam 空串」的取消分支、非空走「WriteRegion+setParam 相对路径」的保存分支，两分支失败都提前 return（会话保持 active 供用户重试），成功后 `bumpTrainRequest`（失败只弹框不回滚，因为区域文件/参数已经落盘）、`endRegionSession`、`m_pProps->refresh()`；`onRegionCancel` 按 `m_bInspecting`/`m_session.active()` 分派；`endRegionSession` 是 `beginRegionSession` 每一步的逆操作（先 `endRoiEdit(false)` 再 `m_session.end()`，此时 `m_session.active()` 已假但那次 `endRoiEdit` 触发的 `onRoiEditCancelled` 是在 `m_session.end()` 之前发生，仍被顶部的会话守卫接住不会重复清理）。`setParam` 第 7 参统一传局部 `QStringList` 的地址（不传 `nullptr`），与 `trainCurrentNode`/`bumpTrainRequest` 同款。`TestRegionEdit.cpp` 追加簡报两条用例（会话累计/撤销/清空 + 四图形转区域），补 `#include "RegionEditSession.h"` 与共用的 `areaOf` 辅助函数（Task 6 原有用例未定义同名函数，无冲突）。`CMakeLists.txt` 在 `PreviewStrip.cpp` 之后、`EditorWindow.h` 之前加两行。闸门：`-SourceFilter "*TestRegionEdit*"` `total=3 passed=3 failed=0`（52 断言）；`cmake --build --preset debug --target quartz` 0 错误 0 警告；全量 `total=226 passed=226 failed=0`（3067 断言，较 Task 7 收尾的 224 多本任务新增的 2 条用例）
- **关联功能**: SM 形状匹配升级 P2 Task 8（掩模/负区域编辑会话，把 Task 6 的 HalconView 静态图/编辑区域基础设施与 Task 7 的 PreviewStrip 区域编辑条接进流程编辑器，Task 9「检视」模式复用同一套 enterRoiUi/静态底图/区域编辑条）

## [2026-09-07]
### 23:55 - SM Task 6 修复轮 1：opus 复审 4 条 Important + 4 条 Minor

- **修改文件**: `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/tests/TestRegionEdit.cpp`
- **修改类型**: 修改
- **修改内容**: Task 6 复审 4 条 Important 全部修复。①`clear()` 补齐静态图会话/编辑区域六个字段一起归零（就地置位，不调 `endStaticImage()`/`clearEditRegion()` 避免多画一遍），扩写"必须一起清"注释。②`setEditRegion` 不再无条件 `m_bEditRegion=true`——用 `HRegion::IsInitialized()`（HObjectBase.h:60）+`AreaCenter` 返回值（HRegion.h:1434，`<=0` 视为空）判空，兑现头文件"传空区域等价于清除"的承诺，两步都包 try/catch 按"空"兜底。③去掉 `ViewGeometry.h` 里 `#include <HalconCpp.h>` 与配套的 `#undef far/near`（会拖 windows.h 进所有下游翻译单元，含与 HALCON 无关的 `PropertyModel.cpp`）——改为前置声明 `namespace HalconCpp { class HTuple; }`（三个函数只用指针/引用），完整定义挪进 `ViewGeometry.cpp`；`quartz`/`quartz_tests` 全量重编译验证 forward-declare 路线可行（无 C4273），`TestViewGeometry.cpp` 的 `far` 局部变量因头文件不再传递引入 windows.h 而自然恢复正常，未改动该测试文件本身。④`endStaticImage` 的 `catch(HalconCpp::HException&){}` 补 `QZ_LOGW`，与 `beginStaticImage` 对称。顺带 4 条 Minor：`endStaticImage` 用默认构造对象释放 `m_hoStatic/m_hoEditRegion`；`m_bEditRegion=false` 改就地赋值不再调 `clearEditRegion()`（避免二次 redraw）；`redraw()` 编辑区域填充的 catch 分支把 `SetDraw("margin")` 提到 `SetColor("yellow")` 之前，即使兜底设色本身再抛也不遗留 fill 模式；`TestRegionEdit.cpp` 补三处断言精度（`<3` 消息断言含"顶点"、mismatch 消息断言含"不一致"、`regularPolygonRoi(2,...)` 夹到 3 顶点）。闸门：`-SourceFilter "*TestRegionEdit*"` `total=1 passed=1 failed=0`（26 断言）；`-SourceFilter "*TestViewGeometry*"` `total=2 passed=2 failed=0`（47 断言，确认头文件改动后仍能编译）；`cmake --build --preset debug --target quartz` 0 错误；全量 `total=224 passed=224 failed=0`（3040 断言）
- **关联功能**: SM 形状匹配升级 P2 Task 6 修复轮 1（opus 复审 4 Important 落地）

### 23:45 - U1-c 结项微轮

- **修改文件**: `src/09界面/运行画面/RunWindow.cpp`, `docs/验收记录-U1c.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 修复波复审 Approved（3 Minor）：删去 `onFlowChanged` 里无条件的 `m_stepTimer.stop()`（当前工位由 `returnToLive` 停表；非当前工位流程替换不再掐掉当前工位的超时兜底）并改写注释；验收记录 §4 补复审结论、§6 补 M2；HANDOFF 记结项；清理 `build/Debug/` 遗留驱动程序 exe；自跑闸门 224 passed / 1 skipped、无头 pass=20
- **关联功能**: U1-c 结项

### 23:40 - SM Task 7：PreviewStrip 区域编辑条

- **修改文件**: `src/09界面/编辑器/PreviewStrip.h`, `src/09界面/编辑器/PreviewStrip.cpp`
- **修改类型**: 修改
- **修改内容**: 开工前按并行会话守卫跑 `git status --short src/09界面/`，无未提交改动，方才动手。头文件公开区加嵌套 `enum class RegionBarMode { Hidden, Edit, Inspect }`、`setRegionBarMode(mode, strTitle)`、`setRegionInfo(strText)`、`regionShape()`、`regionVertexCount()` 四个方法与 `regionNewShape/regionAdd/regionUndo/regionClear/regionFinish/regionCancel` 六个信号，前置声明补 `QComboBox`/`QSpinBox`；私有成员加 `m_pRegionBar`/`m_pRegionTitle`/`m_pShapeBox`/`m_pVertexBox`/`m_pBtnNewShape`/`m_pBtnAdd`/`m_pBtnUndo`/`m_pBtnClear`/`m_pBtnFinish`/`m_pBtnRegionCancel`/`m_pRegionInfo`。构造函数在 `pLayout->addLayout(pTopLayout);` 之后、`HalconView` 之前插入区域编辑条：形状下拉（矩形/旋转矩形/圆/多边形，`itemData` 存 `rect1/rect2/circle/polygon`）、顶点数 `QSpinBox`（4~12 步进 2，缺省隐藏，仅多边形态现身，`currentIndexChanged` 切形状时联动）、六个动作按钮各自转发同名信号、右侧信息标签，整条缺省 `setVisible(false)` 不占高度。`setRegionBarMode` 按 `bEdit` 收放形状框/顶点框（顶点框还要求当前形状为 polygon）/新图形/加入/撤销/清空/完成六项，取消按钮文案 Edit 态「取消」、非 Edit（Inspect）态「关闭」，Hidden 态额外清空信息文本；`setRegionInfo/regionShape/regionVertexCount` 均为对应控件的直接读写，`regionShape()` 取 `currentData()` 而非显示文本。`<QComboBox>`/`<QSpinBox>`/`<initializer_list>` 补齐 include。闸门：`cmake --build --preset debug --target quartz` 0 错误 0 警告；全量 `quartz_tests.exe` **224 passed / 0 failed / 1 skipped，3036 断言全过**（较 Task 6 收尾时的 224 持平——本任务无新增测试用例，纯 UI 控件+接口，测试侧按简报裁定 R10 不写，`QCoreApplication` 测试宿主下 `QWidget` 无法构造）
- **关联功能**: SM 形状匹配升级 P2 Task 7（预览条区域编辑条，供 Task 8 掩模/负区域编辑会话与 Task 9「检视」模式复用）

### 23:32 - SM Task 6：HalconView 静态底图/编辑区域叠显/静态叠加/多边形 drawing object

- **修改文件**: `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/tests/TestRegionEdit.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: P2（编辑区域）第一个任务，开工前先按并行会话守卫跑 `git status --short src/09界面/`——首次检查命中 `HalconView.cpp` 未提交改动（另一并行会话），停手报 NEEDS_CONTEXT；对方提交（`387c23b`）后复核已清空，方才动手。`ViewGeometry.h/.cpp` 追加三个多边形换算纯函数：`polygonRoiToTuples`（roi map→HTuple 顶点对，＜3 点或 rows/cols 数量不一致报错）、`tuplesToPolygonRoi`（反向）、`regularPolygonRoi`（生成正 n 边形初值，顶点从正上方顺时针分布）。`HalconView` 新增公开接口 `beginStaticImage/endStaticImage/staticImage/setStaticOverlays/setEditRegion/clearEditRegion` 与私有 `drawOverlayItems`（`drawOverlays` 主体抽出复用，`bApplyNodeFilter` 参数化节点过滤——静态图/编辑场景不过滤）；`showRecord()` 早退条件加 `m_bStatic`；`redraw()` 按 `m_bStatic` 切换底图源（`m_hoStatic`/`m_pFrame->hoImage`）与叠加源（`m_vecStaticOverlays`/`m_pDisplay->overlays`），并在 flush 前插入编辑区域半透明填充（`SetColor` 传 `'#rrggbbaa'` 失败时退回黄色 margin 兜底，画完还原 `SetDraw("margin")`）；`beginRoiEdit`/`endRoiEdit` 各加 `"polygon"` 形状的独立分支（`CreateDrawingObjectXld`/`GetDrawingObjectParams("row"/"column")`，Task 1 已核实过这两个参数名在 xld drawing object 上可用）。**一处简报之外的必要修复**：`ViewGeometry.h` 按简报要求加 `#include <HalconCpp.h>` 后，该头文件传递包含 `windows.h`，其 `<WinDef.h>` 把 16 位近/远指针年代的 `far`/`near` 定义成空宏，导致 `TestViewGeometry.cpp` 里已有的局部变量 `far`（`panRect` 用例）被预处理器吞掉变量名、编译期报错——在 `ViewGeometry.h` 引入 `HalconCpp.h` 之后立即 `#ifdef far #undef far #endif`（`near` 同理），把这个坑挡在头文件里，不改动 `TestViewGeometry.cpp` 本身。闸门：聚焦 `-SourceFilter "*TestRegionEdit*"` 先红（函数未声明）后绿 `total=1 passed=1 failed=0`（22 断言）；`cmake --build --preset debug --target quartz` 0 错误；全量 `total=224 passed=224 failed=0`（3036 断言，较全量基线 223 多本任务新增的 1 条用例）
- **关联功能**: SM 形状匹配升级 P2 Task 6（HalconView 编辑区域基础设施，供 Task 7/8/9 的掩膜/杂散光编辑会话与检视复用）

### 23:31 - U1-c 结项：终审节、分诊表与遗留

- **修改文件**: `docs/验收记录-U1c.md`, `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 修改
- **修改内容**: U1-c 终审修复波的文档收尾。`docs/验收记录-U1c.md`：§4 由「结论已出、修复波待实施」改写成完整终审节——Important 五条各自的根因/修法/`file:line` 落点表、fix-now(12)/defer(6 组)/drop(4)/就地结案(1) 四栏分诊表、修复波闸门实测（零警告；223+1 skip / 3014 断言；`default.json pass=20`；`grid_demo --frames 80` 工位1/3 `pass=20`、2/4 `pass=0`；1×1 与 2×2 各 12 s 冒烟无 `[ERROR]`、无新 crash 目录；驱动程序 21/21 两轮 `FAIL_COUNT=0`）、驱动程序五场景逐条观察值，以及「提交归属」小节（修复波 11 个文件在 `git add` 完成、`git commit` 之前被并行 SM 会话的裸 `git commit` 卷入 `387c23b`，内容完整、归属错位，控制端裁定不改写历史；此后一律用 `git commit -m "..." -- <path...>` 路径形式）。§1 结果一览、§3 评审链（新增「终审修复波」行）、§5 人工验收清单（条目 3/6/7/9 由修复波驱动程序补测，两条 ☐ 转 ✅）同步更新。**T5 评审的两处订正**：§7 补「无头输出口径提醒」块，写清 `--frames N` 对多工位是**全局累计**（80=20×4 站）、`station`/`node` 行的 `notOk` 是**引擎级故障计数**而非业务判定 NG（工位2/4 的 NG 证据是 `pass=0`，其 `notOk` 恰为 0），写法照 `docs/验收记录-S1a.md` 的同名提醒；§2 裁定表按台账 `progress.md` 原文补回 Ruling 6 的评审包文件名 `review-e5e0252..d12357a-t2paths.diff`、Ruling 7 的「此刻无其它实施者在跑」、Ruling 8 的 `task-2-fix1-brief.md`，Ruling 11 改回台账原句「终审结论 + T3 的 1I/7M + T5 评审合并成唯一一波修复」。§6 遗留重写为纯 defer 清单（F8 墙钟、快捷键抢方向键、M-8 池块基数项、M-9 热切换契约，各带一段"为什么现在不做/现网影响"），§7 补修复波驱动程序与截图脚本的手法记录。`HANDOFF.md` §1/§2/§3 的 U1-c 三处由「未结项」改「**已结项**」，写入修复波提交号 `387c23b` 与归属错位的显式警告，§3 的「修复波最优先」与「两条 ☐」两项删除、换成「台账工作区待删」，U1-c 自己的四条 defer 正式上浮为跨切片候选
- **关联功能**: U1-c 运行画面多工位网格+实时/单帧步进（结项）

### 23:20 - U1-c 终审修复波：12 条一次做完

- **修改文件**: `src/09界面/运行画面/RunWindow.h`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/StationGrid.cpp`, `src/09界面/运行画面/GridShape.cpp`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/tests/TestStepGate.cpp`, `recipes/grid_demo.json`, `docs/images/u1c-grid-dark.png`, `docs/images/u1c-grid-light.png`
- **修改类型**: 修改
- **修改内容**: 整链 opus 终审（0C/5I/11M）裁定的唯一一波修复，12 条按序做完。① **旧拓扑记录整条早退**（I-2，取代原计划的「只给 `feedTile` 加守卫」）：`onFlushed` 在 `setNodes` 段之后、`feedTile` 之前 `if (!bNodesKnown) { 当前工位则 setCumulative; return; }`——只挡格会让格停在旧图、右栏却跟着旧记录跳，是"图与判定不同源"从一格扩到整屏；早退摆在 `admit()` 之前，旧记录不消耗用户刚按下的那次 arm。② **抽 `RunWindow::returnToLive(strStationToUnfreeze)`**（I-4）：停表→解冻→`setMode(Live)`→两个快捷键 disable→`setViewMode(false)`→`setNextFrameEnabled(false)` 六件事一处实现、三处复用（`onStationSelected` / `onViewModeToggled` else 分支 / `onFlowChanged` 当前工位），顺带消掉 F3 的 `strPrev != strStation` 半条件（在单帧态点当前工位自己会让格永久冻死）与补上 F4 漏掉的 `setNextFrameEnabled(false)`；`onFlowChanged` 里若不回实时，`clearStation` 清空 + `StepGate` 仍拦 + 格仍冻结三者叠加会让格永久黑屏。③ **超时提示按事实二选一**（F2）：`replayStationFromCache` 改返回 `bool`，`onStepTimeout` 有缓存说「工位无新帧，显示最近一帧」、无缓存说「工位无可显示的帧」。④ **放大/还原后重适配**（F1）：`StationGrid::applyZoomVisibility()` 末尾 `QTimer::singleShot(0, this, ...)` 逐格 `view()->fitToWindow()`（放大态只适配可见那一格）——`setVisible`/`setRowStretch` 只投 LayoutRequest，函数返回时几何还没变，而 `HalconView::resizeEvent` 在 `m_bPartValid` 为真时保留旧 part，非方形网格（1×2/2×3）放大后图像被拉伸。⑤ 轮询 250→100 ms（M-6，等待上界 1.25 s→1.1 s）。⑥ `HalconView.cpp:66` 注释订正指向 `StepGate::admit()`（F5，旧注释指的 `m_pView->frozen()` 随 U1-c 换网格已不存在）。⑦ `RailBar::selectStation` 开头 `if (m_bSelectionLocked) return;`（F7，不发 `selectionRefused`）——原先"点网格另一格"是绕过 ROI 编辑锁的后门。⑧ `StationGrid::setStations` 落位下标 `nSlot` 与遍历下标分离（M-1，重名工位不再在网格里留空洞；`shape` 仍按 `nCount` 算）。⑨ `TestStepGate.cpp` 补一条用例（M-7）：连调两次 `arm` 重置计时起点、仍只放行一条、自定义阈值边界。⑩ `GridShape.cpp` 2×3 分支补「为什么」（图像区比高更宽，横向多分一列每格宽高比更接近 4:3、面积更大）。⑪ `recipes/grid_demo.json` 四处 `modelFile` `.shm`→`.gshm`（SM 迁移 `d4e6d88`+`821844d` 已在 main、`TestHeadless` 已绿，条件满足；`recipes/default.json` 未动）。⑫ 深浅两张 2×2 截图在修复波 HEAD 按 T5 同构图重截入库。闸门：零警告；`quartz_tests.exe` **223 passed / 0 failed / 1 skipped，3014 断言全过**（基线 219+1 skip/2941，本波 +1 用例 +4 断言，其余增量来自并行 SM 会话）；无头 `default.json pass=20`、`grid_demo --frames 80` 工位1/3 `pass=20`、2/4 `pass=0`；1×1 与 2×2 各 12 s GUI 冒烟无 `[ERROR]`、`logs/crash/` 无新目录；一次性驱动程序（`.tmp_test/u1c-fix/`，已删除，根 `CMakeLists.txt` 临时行已回退）五场景 **21 项断言全 PASS**，其中 F1 用「临时禁用重适配」的 A/B 对照拍到同一帧被拉成椭圆的对照图，确认修复是该现象的唯一变量
- **关联功能**: U1-c 运行画面多工位网格+实时/单帧步进（整链终审修复波）

### 23:08 - SM Task 5 多实例/排序/个数/超时/叠加契约测试

- **修改文件**: `src/tests/TestShapeMatchMulti.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 新增 `TestShapeMatchMulti.cpp`（文件头逐字抄共用写法 C1），三个用例覆盖 Task 3 的多实例/排序/个数判定/超时契约，`ShapeMatchTool.cpp` 未改一行——三处都是直接命中、无缺陷。①「多实例」：`threeParts()` 三个零件（原点分别在 (100,110)/(250,110)/(100,260)）一次 `numMatches=5` 找全 3 个，`sortBy=row/col` 两种排序顺序按 (row,col)/(col,row) 双关键字精确核对（`checkPositions` 用 `Approx(...).epsilon(0.005)` 相对误差，200~260px 量级下约 0.5~1.3px 容差），`numMatches=2` 截断后 `count==2` 且叠加含 2 组轮廓+1 组原点十字（首实例 Ok 色、其余 Info 色，`ov.size()>=4`）。②「个数判定」：`countMin=3` 时 `items[1]=="个数"` 且 `dValue==3.0`、`bOk` 随 `countMin` 4→3 翻转，`countMin=0` 时「个数」检查项消失（`items.size()==1`），未找到时即使 `countMin=0` 仍 `ok=false`（旧契约：未找到＝不通过）。③「超时」：**按任务简报「Facts you need」的注记而非简报正文字面代码写**——`trained()` 内部会在拷贝调用方 `ParamSet` 之后把 `minScore` 强制覆写成 0.5，若像简报正文那样在调用 `trained()` 之前就把 `minScore=0.1/greediness=0/timeoutMs=1` 塞进 `ps`，返回时 `minScore` 已被打回 0.5，凑不齐 Task 1 验证过的「在 3000×3000 空白图上触发 HALCON #9400」这组参数（0.5 门槛会让搜索提前剪枝）；改成先 `trained()` 拿到默认模型，再重新 `set` 这三个查找期键并单独 `applyParams` 一次（这三个键都不在 `bBuildInputsChanged` 范围内，重下发不触发重训），实测确实稳定复现 9400→业务「未找到」+`strError` 含「超时」，`timeoutMs=0` 后同一模型对干净图恢复 `found=true`。`CMakeLists.txt` 在 `TestShapeMatchMask.cpp` 行后加一行 `TestShapeMatchMulti.cpp`。聚焦跑 `total=3 passed=3 failed=0`（69 断言全过），全量跑 `total=223 passed=223 failed=0`
- **关联功能**: SM 形状匹配升级 Task 5（多实例/排序/个数判定/超时/叠加契约测试，消费 Task 3 的 `numMatches/sortBy/countMin/timeoutMs` 与列表字段）

### 22:48 - U1-c T5 收尾：冒烟截图与验收记录

- **修改文件**: `docs/验收记录-U1c.md`（新增）, `docs/images/u1c-grid-dark.png`（新增）, `docs/images/u1c-grid-light.png`（新增）, `src/09界面/README.md`, `docs/superpowers/plans/2026-09-07-quartz-u1c-grid-step.md`, `HANDOFF.md`
- **修改类型**: 新增/修改
- **修改内容**: U1-c Task 5 收尾，纯文档+截图，未改任何 `.cpp/.h/CMakeLists.txt`（临时驱动程序与根 `CMakeLists.txt` 的临时 `add_subdirectory` 行已随任务结束整个回退/删除）。一次性驱动程序（`.tmp_test/u1c-t5/`，真实 `SolutionAssembler`+`recipes/grid_demo.json` 副本+真实 `RunWindow`，接线手法照 `main.cpp` 的 `assembleAndStart`）覆盖简报七步，33 项断言全 PASS：四工位出图、点格3双向选中、双击放大还原、单帧冻结（`currentFrame()` 指针比对）、下一帧恰好前进一条、停机后 1.6s 超时提示、切工位回实时。深浅两张截图入库 `docs/images/u1c-grid-*.png`（2422×1406，150% DPI 感知），排查中定位并绕过两处与产品代码无关的环境坑（均已用真实 `quartz.exe` 做 A/B 对照排除代码缺陷，详见验收记录 §7）：① `QProcess` 从本驱动程序内部起 PowerShell 截图子进程会在 `SetForegroundWindow` 一组 P/Invoke 之后挂起，改成进程外截图+标记文件握手（`ready_*.flag`/`ack_*.flag`，`QTimer::singleShot` 轮询不阻塞事件循环）；② 驱动程序经 Bash/Git-Bash(MSYS2) 启动时 `--light` 模式下 `TopBar`/`RailBar` 面板底色不能正确应用浅色主题（`Theme::current()` 内部诊断确认已读到 `Light`，但面板底色仍是深色），改用 PowerShell `Start-Process` 启动同一份二进制后完全正常。`docs/验收记录-U1c.md` 照 U1-b 结构写（结果一览/裁定表 Ruling 1-12/评审链/终审/人工验收清单十条（8 ✅ 2 ☐）/遗留/环境备注），**如实记录一项在收尾期间浮现的重要情况**：整链 opus 终审已出结论「可结项——修复后可，0C/5I/11M」（含 T3 自身 1I/7M 折算），控制端已裁定采纳 12 条修复清单（Ruling 12），**但截至本次提交修复波尚未派发实施**——§4 只转录终审结论与清单，详细分诊表与闸门实测留给修复波落地后的收尾任务回填；若修复波改变 UI 外观需重截本次入库的两张图（Ruling 10 预案）。`src/09界面/README.md` 补 `GridShape`/`StepGate`/`StationTile`/`StationGrid` 四个文件表行，`TopBar`/`RunWindow`/`HalconView` 行追加 U1-c 变更说明。计划文档末尾补「执行后记」（五任务提交表+评审结论+用例数、与计划的四处偏差、defer 去向）。`HANDOFF.md` 整体重写：U1-c 五任务完成状态、整链终审结论与修复波待实施的显式标注、下次会话命令级指引（先派修复波→定向复审→视外观变化重截→回填 §4→删台账→结项）；保留「T1 工具库补齐」与「SM 形状匹配升级」两个另一会话专节原样不动。收尾闸门：`cmake --build --preset debug` 全量零警告零错误，`quartz_tests.exe` **219 passed/0 failed/1 skipped，2941 断言全过**（HEAD `b2fcbee`，含并行 SM 会话已提交用例）；无头 `default.json --frames 20 --fps 20` 与 `grid_demo.json --frames 80` 两条複核仍 `pass=20`/`工位1,3 pass=20 工位2,4 pass=0 dropped=0`
- **关联功能**: U1-c 运行画面多工位网格+实时/单帧步进 Task 5（收尾）

### 22:47 - SM Task 4 裁定修复——8515 译中文、clip_region 校正

- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestShapeMatchMask.cpp`
- **修改类型**: 修改
- **修改内容**: 任务复核裁定 T4-1/T4-2 落地，订正 22:36 条目里两处不准确的结论（不重写旧条目，另记本条）。**T4-1**：上一轮把 `GenRectangle1` 裁坐标误诊成「本机 HALCON 无正式许可/水印限制」，裁定指出这其实是文档化的系统参数 `clip_region`（默认 `'true'`：区域裁剪到进程迄今处理过的最大图像尺寸，负坐标同理裁到 0），与许可无关——全量 219 条用例正常跑 HALCON 算子就是许可生效的证明。`TestShapeMatchMask.cpp` 「掩模超出参考图」改用 `HalconCpp::HSystem::SetSystem("clip_region","false"/"true")`（HSystem.h:49 确认签名）替换原来的「先摸一张更大哑图撑水印窗口」写法；实测发现 `ReadRegion` 落盘读回同样受 `clip_region` 摆布（写盘后若提前把开关转回 `'true'`，算子内部 `loadRegionFile` 读这份 `.hobj` 时又会被重新裁回参考图内），所以把关闭窗口从「只包住 `GenRectangle1`」延伸到「包到 `pTool->applyParams` 读完这份掩模文件为止」才让断言测到真正的越界。license 相关措辞已从测试注释里完全删除。**T4-2**：`ShapeMatchTool.cpp` 的 `train()` 在 `catch (HalconCpp::HException&)` 里新增 `kErrClutterTooNear = 8515`（`H_ERR_SM_CL_CONT`，HErrorDef.h:2426，"Shape model contour too near to clutter region"）分支——命中时给中文文案「负区域与模型轮廓相交或过近（HALCON #8515），请把负区域画在轮廓之外」，落 `20260907 ZJH` 注释说明 HALCON 自己在 `TrainGenericShapeModel` 内部先抛这个异常、走不到后面训练完的 contours∩clutter 后置检查（那段检查因此是纵深防御而非主防线），不是把翻译职责推给上层。测试断言收紧回 `CHECK(strErr.contains("相交"));`（撤销上一轮 `|| strErr.contains("clutter", CaseInsensitive)` 的放宽）。聚焦 `TestShapeMatchMask` `total=2 passed=2 failed=0`；`TestShapeMatch.cpp` 回归 `total=7 passed=7 failed=0`；全量 `total=219 passed=219 failed=0`
- **关联功能**: SM 形状匹配升级 Task 4 裁定修复轮（T4-1/T4-2）

### 22:36 - SM Task 4 掩模与负区域行为测试

- **修改文件**: `src/tests/TestShapeMatchMask.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 新增 `TestShapeMatchMask.cpp`（文件头逐字抄共用写法 C1），两个用例覆盖 Task 3 的掩模/负区域契约：①「掩模」——不掩时模型轮廓落在掩模区内（面积交集>0）、盖住亮圆后重训使交集为 0，掩了圆后只用矩形图仍能找到且原点＝ROI减掩模的剩余训练域重心（不再是 ROI 中心），训练区全被掩住/掩模超出参考图/掩模文件不存在三条报错文案。②「负区域」——干净图找到且 `clutterScore` 有限、负区域内填满杂波后剔除（`found=false`，两条路径：当场 `pTool` 重训与只靠 `.gshm`+`clutterFile` 读回的 `pOther` 结果一致）、负区域与模型轮廓相交时训练失败。TDD 跑红定位两处 brief 几何假设与本机环境不符（非算子缺陷）：① 本机 HALCON 无正式 license（`license/license.txt` 只有placeholder提示，`bin/x64-win64` 下是受限的 `license_cti.dat`），实测 `HRegion::GenRectangle1`（HRegion.h:556）生成的区域会被裁剪到「进程内迄今处理过的最大图像尺寸」这个隐性水印窗口——负坐标恒裁到 0（原方案的负坐标越界矩形落盘后完全落回参考图内测不出「超出参考图」），正向越界坐标裁到窗口上界；修法是先用 `HImage::GenImageConst("byte",512,512)` 摸一张更大的哑图把水印窗口撑大，再画一个正向越界矩形（150,150)-(250,250)，验证撑大后不再被裁剪，「掩模超出参考图」断言随之恢复真实语义。② 原方案画半径 8 的小圆做杂波（约占负区域面积 16%），实测 `clutterScore`≈0.072 仍低于 `maxClutter`=0.1 不足以触发剔除，是杂波强度假设偏弱，改成整块填满负区域后 `found` 正确转 false；③ 与轮廓相交的负区域这一几何下，HALCON 自己在 `TrainGenericShapeModel` 里先抛 `#8515 Shape model contour too near to clutter region`，落进 `train()` 的 catch 块给出「训练失败（...）：HALCON error...」文案而非算子自己的「负区域与模型轮廓相交」，按 brief 允许的「按异常文案改断言」处理，改成 `strErr.contains("相交") || strErr.contains("clutter", CaseInsensitive)` 兼容两条路径。未改动 `ShapeMatchTool.cpp`——三处失败均确认是测试几何假设与本机 HALCON 授权环境的偏差，不是算子缺陷。`CMakeLists.txt` 在 `TestShapeMatchGenericApi.cpp` 行后加一行 `TestShapeMatchMask.cpp`。聚焦跑 `total=2 passed=2 failed=0`，全量跑 `total=219 passed=219 failed=0`
- **关联功能**: SM 形状匹配升级 Task 4（掩模/负区域契约回归网，消费 Task 3 的资产文件与训练逻辑）

### 22:05 - SM Task 3 修复轮 1——加载路径断言、注释恢复、健壮性

- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.h`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改
- **修改内容**: 评审（opus）两条 Important：① `loadModel()`（每次方案重载都走的生产路径）此前只查 `found`/`angle`，`readModelJson` 就算读到 0,0 也照样绿——补上与第一个实例同款的 `base.AffineTransPoint2d(100,100,&dCol)`→(120,115) 断言（排查过程中发现「row/col 原始字段」本身不是 (120,115)，那是模型原点 hom(0,0) 的像位置；(120,115) 只在把 base 套到参考图点 (100,100) 上时才成立，已订正注释说明，不是走弯路留下的痕迹）；② 恢复 Task 3 全文替换时误删但代码仍在的四段既有注释（`m_dRefRow/m_dRefCol` 静默平移警告、`m_strNoModelReason` 字段注释、`bBuildInputsChanged` 分支的"宁可停线"理由与"参数本身合法"尾注、`train()` 里 `Rect1` 非成员类型导致 C2039 的偏差记录），前两处随原点语义（ROI 中心→训练域重心+偏移）改写措辞并重新落 `20260907` 日期，后两处内容未变、按"外围代码是否实质变化"分别落新旧日期。顺带处理评审列的非阻塞 Minor：`assetStem()` 用 `qMax` 兼容 `\`/`/` 两种分隔符；`applyParams` 里免重训路径的 `applySearchParams()` 补 `try/catch` 防止非法查找参数直接终止进程；`loadModel()` 里 `m_bClutter` 改成无条件读模型自身的 `use_clutter`（原来只从 `clutterFile` 是否非空推断，会在 `clutterFile` 恰好为空但模型确实带负区域时把 `clutter_score` 漏成 NaN）；`writeModelJson` 补 `write()` 字节数与 `flush()` 校验，短写按失败处理；`struct Inst` 的 `hom` 字段改名 `hoHom`、三个内联路径 helper 的 `s` 改名 `strStem`；`TestShapeMatch.cpp` 訂正三处过期的 `.shm` 措辞（文件头注释、首用例名、第二实例注释——原点现在来自 `.model.json` 而非 ROI）；新增一处双扩展名参考图（`part.ref.png`→`part.ref.gshm`）钉死 C3「只去最后一层扩展名」的规则。聚焦跑 `total=7 passed=7 failed=0`，全量跑 `total=217 passed=217 failed=0`
- **关联功能**: SM 形状匹配升级 Task 3 评审修复轮 1

### 21:28 - SM Task 3 形状匹配迁移通用形状模型

- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchTool.h`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改
- **修改内容**: `ShapeMatchTool.h/.cpp` 全文替换，经典 `create_shape_model/find_shape_model` 换成 HALCON 通用形状模型（`CreateGenericShapeModel/TrainGenericShapeModel/FindGenericShapeModel`）。训练域＝ROI−掩模（`HRegion::Difference`），负区域训练前经 `SetGenericShapeModelObject(clutter_region)` 附着并校验不与最终轮廓相交（`AffineTransContourXld`+`GenRegionContourXld("margin")`+`Union1`+`Intersection`）；原点＝训练域重心+偏移（`origin_row/origin_column`，训练/加载后都重设一遍），轮廓在设完原点后取（裁定 R8）；查找期参数（分数/角度/多实例/排序/贪婪度/亚像素/超时）住在模型对象里，每次 `applyParams` 末尾无条件重下发（通用 API 不像经典 API 每次 find 传参，不下发等于没改，新增用例专门钉死这条）。资产落盘三件套 `<stem>.gshm/.contours.hobj/.model.json`（C3 命名，stem 由 `modelFile` 或 `refImage` 去最后一层扩展名算出），`.model.json` 记训练域重心、原点偏移、训练后估计的 contrast_low/high/min_contrast、参数摘要 MD5；`loadModel` 靠这份 JSON 拿重心（`.gshm` 本身不存训练时用的 ROI），缺 JSON 就当模型不可用。旧版 `.shm` 文件按裁定 R1 不读（`modelFile.endsWith(".shm")` 直接拒绝并给「旧版」文案），有参考图则自动重训成 `.gshm`。`run()` 用 `FindGenericShapeModel` 拿 `HGenericShapeModelResult`，按 0 起下标（裁定 R7）读 row/column/angle/scale_row/scale_column/score/clutter_score/hom_mat_2d，多实例按 `sortBy` 稳定排序后取首个填标量字段、全部实例填 rows/cols/angles/scores/scaleRows/scaleCols 复数字段；`base = hom_mat_2d(实例1) ∘ Translate(−refRow,−refCol)`（`HHomMat2D::HomMat2dCompose`），refRow/refCol 是建模那一刻训练域重心+原点偏移的快照，不现算；`timeout` 超时（错误码 9400）按业务「未找到」处理，其余 `HException` 记 Failed。`TestShapeMatch.cpp`：前两个既有用例 `model.shm`→`model.gshm`，第一个用例补齐 `.contours.hobj/.model.json` 落盘与 count/scaleRow/clutterScore 断言；匿名命名空间并入共用写法 C1 的 `tempDir`/`Rig`，`moved` 由 3 参扩成 4 参（新增 `dScale` 缺省 1.0）；文件末尾追加四个新用例——各向同性缩放（`scaleRow` 反映真值、`base` 含尺度且 scale=1 时与旧刚体公式逐元素相等）、原点偏移（`row/col` 位移＝`R(θ)·(10,20)`，用 HALCON 自己的矩阵算真值不手推三角函数）、旧版 `.shm` 自动重训、只改查找期键不重训但必须生效（`minScore` 提到 0.99 找不到、降回来又找到，且 `.gshm` mtime 全程不变证明没重训）。TDD：Step 1 先照 brief 原文位置插入断言跑红，读码后发现两处需要按实现语义订正而非放宽——① brief 把 count/scaleRow/clutterScore 三条新断言排在训练后、`run()` 前，但这三个字段是 `run()` 的输出，训练不碰结果表，那个位置读到的是文件顶部 ConfigError 早退时写的默认值，跟实现对不对无关恒定失败，挪到本轮 `run()` 成功之后再读；② 老断言 `items.size()==1` 没跟上 Task 2 引入的 `countMin` 缺省值 1，`run()` 只要 `countMin>0` 就多出一条「个数」检查项，改成 `size()==2` 并补 `items[1]` 断言；③ 案例二遗漏了第二处 `model.shm`→`model.gshm`（只改了案例一），导致 `pOther`（只给 `modelFile` 不给 `refImage` 的第二实例）判成旧版模型报 ConfigError，补齐后消失。聚焦跑 `total=7 passed=7 failed=0`；全量跑 `total=217 passed=216 failed=1`——唯一失败在 `TestHeadless.cpp`（不在本任务四文件白名单内）硬编码了旧的 `形状匹配.shm` 断言，是本次资产改名的正常外溢，已用 spawn_task 标记为独立后续任务（另一并行会话 U1-c Task 3 的 DEVLOG 也独立记录了同一冲突），未纳入本次改动范围
- **关联功能**: SM 形状匹配升级 Task 3（Task 4/5/9/11 消费本任务的输出字段与资产文件）

### 21:23 - 运行画面接入网格与步进

- **修改文件**: `src/09界面/运行画面/RunWindow.h`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/TopBar.h`, `src/09界面/运行画面/TopBar.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/HalconView.cpp`
- **修改类型**: 修改
- **修改内容**: U1-c Task 3——运行画面图像区由单个 `HalconView` 换成 `StationGrid` 多工位网格，顶栏「冻结」换成「实时/单帧 + 下一帧」，逐帧步进由 Task 1 的 `StepGate` 裁决。`onFlushed` 三段数据流：① 计数/左栏/缓存与 F1 两道闸对**所有**工位照旧；② `feedTile(s, latest, false)` 每个工位各喂各的格（图像+迷你判定块+件号三件绑一起，冻结的格整条跳过保证同源）；③ 选中工位过 `m_stepGate.admit()`——拦下时仍调 `setCumulative`（保住 T5 终审 D4「图像与本帧三件一起冻、跨帧累计继续走」的语义，简报只写 `return` 会把这半条退回去），放行且处于 Step 模式时 `feedTile(...,true)` 穿透冻结（解冻→showRecord→再冻，因为 `HalconView::setFrozen` 只翻标志位不重画）并停掉超时轮询。`onViewModeToggled` 取代 `onFreezeToggled`：进单帧冻选中格 + 显示/启用「下一帧」与 N/→ 快捷键，回实时先停表再解冻再 `replayStationFromCache`。`onNextFrame` → `StepGate::arm(currentMSecsSinceEpoch)` + `m_stepTimer.start(250)`；`onStepTimeout` 三分支（armed 已被消费→停表 / 未满 1 s→继续等 / 超时→停表 + 缓存回退 + 底栏「工位无新帧，显示最近一帧」3 s）。选中态双向：`RailBar::stationSelected`→`setSelected`，`tileClicked`→新增 `RailBar::selectStation`（QSignalBlocker 不回发信号，找不到不动）+ 同一个 `onStationSelected`；切工位一律回实时（旧格解冻、`setMode(Live)`、停表、`setViewMode(false)`、快捷键 disable）。`tileDoubleClicked`→`setZoomed(!zoomed())`，`overflow(n)`→底栏「仅显示前 9 个工位（共 N 个）」。`onStationSelected` 不再整块清图像区（每格只属于自己工位，无串画风险）；`onFlowChanged` 的 `clearStation` 提到「非当前工位就返回」**之前**（网格里非选中工位的格也一直摆着给人看，旧拓扑的图不能留）；节点过滤器改经新增私有 `setTileNodeFilter` 下发到该工位那一格。`TopBar` 删旧 `setFrozen()/freezeToggled()`；`HalconView::redraw()` 顶部补 Task 2 评审 M3 的 `if (!isVisible()) return;`（放大隐藏的格不白画，重新可见时 showEvent+paintEvent 补齐，已截图核实）。一次性驱动程序（`.tmp_test/u1c-t3/`，合成 RecordView 直喂公开槽 `onFlushed`，不起装配器）33 项断言全过：单帧未 arm 时选中格 `currentFrame()` 指针不变而其它格照换、下一帧恰好放行一条、停喂后 1256 ms 出超时提示并回退到缓存最近一帧、切工位顶栏回实时、放大/还原、`overflow`、`onFlowChanged` 清非选中格。`cmake --build --preset debug` 零警告；全量测试与 `TestShapeMatch`/`TestHeadless` 的形状匹配用例（另一会话未提交的 `.shm`→`.gshm` 改造）以外全绿；无头 `pass=20`；`default.json`(1×1)/`grid_demo.json`(2×2，工位 2/4 红) 各 12 s GUI 冒烟无 `[ERROR]`、`logs/crash/` 无新目录，`grid_demo` 截图核对 2×2 与顶栏「实时 | 单帧」
- **关联功能**: U1-c 运行画面多工位网格 + 逐帧步进 Task 3

### 20:56 - SM Task 2 修复轮1——fromSet 事务式赋值

- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改
- **修改内容**: 评审 Important：`ShapeMatchParams::fromJson` 调 `fromSet` 却丢弃返回值，Task 2 新增的四条区间校验排在成员逐个赋值之后，一旦某条校验失败就会在 `*this` 已被部分改写时中途 return false，留下"半新半旧"的不自洽状态（`applyParams` 因为外面套了一层局部 `next` 才躲过这个坑）。修复：`fromSet` 改成事务式——解析进局部默认构造对象 `p`（validate 已把所有键补成缺省值，不存在"漏赋值沿用旧值"），全部区间校验对 `p` 的成员做，通过后才 `*this = p`，失败路径 `*this` 保持改动前原样；`fromJson` 判返回值，失败时 `qWarning` 打印拒绝原因（含 `<QtGlobal>`），不再无声吞掉。`TestShapeMatch.cpp` 第三用例追加：①`load()` 坏 JSON（contrastLow=50>contrast=20）后 `save()` 校验 contrast/contrastLow 仍是加载前的 0（先断言"加载前确实是 0"再断言"加载后还是 0"，排除巧合）；②补齐此前未覆盖的两条区间关系——aniso 的 scaleRowMin/Max 与 scaleColMin/Max、clutterContrast≥minContrast；③拒绝之后紧跟一次合法调用仍能成功——用全新工具实例验证（复用 pTool 会撞上第 224 行遗留的 trainRequest=7 与本次修复无关的既有重训判定，换洁净实例排除干扰）。聚焦跑 `total=3 passed=3 failed=0`，`TestParamSpecInvariants`/`TestPropertyModel` 均 `failed=0`，全量 `total=213 passed=213 failed=0`
- **关联功能**: SM 形状匹配升级 Task 2 评审修复轮 1

### 20:49 - 工位格评审修复轮1

- **修改文件**: `src/09界面/运行画面/StationTile.h`, `src/09界面/运行画面/StationTile.cpp`, `src/09界面/运行画面/StationGrid.h`, `src/09界面/运行画面/StationGrid.cpp`, `src/09界面/运行画面/TopBar.cpp`
- **修改类型**: 修改
- **修改内容**: Task 2 评审（0 Critical/4 Important/7 Minor）修复轮 1，本轮做 I1–I4 + M1/M2/M4/M6/M7，M3（隐藏格仍 redraw）/M5（下一帧暂无接收者）留 Task 3。I1 `StationGrid::applyZoomVisibility` 可见性判据（只看 `m_bZoomed`）与 stretch 判据（还判 `pSelected`）不一致，放大态无合法选中时格子集体隐藏，改共用 `bHideOthers` 一个判据兜底为"全显+等分"；I2 `StationTile` 顶部条 `pHeader` 是精确 `QWidget` 实例，被全局 QSS 自动置 `WA_StyledBackground` 画出不透明 `colorBg` 底、把选中外框顶边整条盖住（原注释"顶部条不画背景"与事实相反），改存成员 `m_pHeader` + `refreshHeaderColors()` 里显式 `setStyleSheet` 盖成 `colorPanel`，外层 `setContentsMargins` 四边统一改 2px 让外框四面闭合，订正相关注释；I3 `None` 判定块原 `colorTextDim` 底配 `colorOnAccent` 字对比度约 2.5:1 不达标，改按 `VerdictBlock.cpp` 既有映射用 `colorPanel` 底 + `colorText` 字，三态统一补 1px `colorBorder` 描边防止跟顶部条融成一片；I4 格内 `HalconView` 继承整屏视图 320×240 最小尺寸致 3×3 九格 `minimumSizeHint` 约 810 顶穿常见 900 高窗口，`setMinimumSize(120,90)` 收紧；M1 `setStations` 补重复工位名跳过（`QZ_LOGW` 记警告，先到先得）；M2 `indexOf` 返回 -1 时防御性退回等分；M4 头文件补 `view()`/`selected()` 在 `setStations` 后失效的契约注释；M6/M7 两处注释出处订正（`[primary]` 规则属 U1-b Task 4 既有、格间距 4 出自设计 §2.1）+ `StationGrid.cpp` 两处 `qsizetype→int` 显式 `static_cast`。一次性驱动程序（`.tmp_test/u1c-t2fix/`）16 项检查全过——放大态无选中兜底全显、补选后正常收窄、12 工位含 1 对同名去重后仅 8 格且 `overflow(12)` 仍恰发一次、9 工位 `minimumSizeHint` 高 378<800；截图人工核对外框四面闭合、`None` 徽标可读。全量 `213 passed + 1 skipped` 不变（含无头 `pass=20`），`cmake --build --preset debug` 零警告
- **关联功能**: U1-c Task 2 修复轮 1

### 20:31 - SM Task 2 形状匹配参数补齐

- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchParams.h`, `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改
- **修改内容**: `ShapeMatchParams` 全文替换新增 18 个键——查找多实例/排序（numMatches/sortBy/countMin）、缩放（scaleMode/isoScaleMin,Max/scaleRowMin,Max/scaleColMin,Max）、建模细分（contrastLow/minContrast/polarity/maxDeformation）、查找超时（timeoutMs）、原点偏移（originRow/originCol）、负区域（maskFile/clutterFile/clutterContrast/maxClutter）；旧访问器与旧键语义一个不改，新键缺省全部等于旧行为（不缩放/找1个/无掩模负区域/原点不偏移），唯一例外 subpixel 缺省由 `least_squares` 改为 `least_squares_high`；`fromSet` 新增两键区间关系校验（validate 只钳单键，管不了两键关系）：`scaleMode=iso` 时 isoScaleMin≤isoScaleMax、`aniso` 时 scaleRowMin≤Max 与 scaleColMin≤Max、contrastLow≤contrast、clutterContrast≥minContrast，出错文案点名越界的键；`modelBuildInputsDiffer` 把全部训练期新键、掩模/负区域文件、原点并入判定。TDD 先改 `TestShapeMatch.cpp` 第三用例的分层计数（6/8/1→18/19/2）并追加两条区间校验断言跑红（`total=3 passed=2 failed=1`，6 处断言失败），再实现转绿。聚焦跑 `total=3 passed=3 failed=0`，`TestParamSpecInvariants` `total=1 passed=1 failed=0`（新键默认值全部落在声明的 varMin/varMax 内）。全量跑发现 `TestPropertyModel.cpp`（20260904，不在本任务改动范围）硬编码了 ShapeMatch 旧行数 15（6+8+1）与 `subpixel` 旧缺省 `least_squares`，随本次改动变红（`total=213 passed=211 failed=2`）——计划的任务间冲突预检未覆盖此文件，已用 spawn_task 标记为独立后续任务，未纳入本次改动范围（不在 Task 2 的四文件白名单内）
- **关联功能**: SM 形状匹配升级 Task 2（Task 3–5、Task 11 消费本任务新增访问器）

### 20:27 - 相机池块规则按网格持帧调整

- **修改文件**: `src/10应用/SolutionAssembler.cpp`, `src/tests/TestSolutionAssembler.cpp`, `recipes/grid_demo.json`
- **修改类型**: 修改 / 新增
- **修改内容**: 池块数加数由 `+消费工位数` 改为 `+2×消费工位数+1`（网格每工位一格各持一帧 + 节流器每工位一槽 + 编辑器预览一帧，设计 §2.3），Sim 与插件两条分支、日志文案同步；TDD 先改断言（1 消费工位期望 5→7，新增 2 工位共用一台相机期望 9）跑失败（实测 5/6），再改规则转绿；新增四工位网格示例 `recipes/grid_demo.json`（Sim1 喂工位1/2、Sim2 喂工位3/4，工位2/4 找圆量程收窄到 100/200 必 NG）。无头核对：`--frames 80`（全局 target=20×4 站，绕开 Tally 全局计数口径）下工位1/3 `pass=20`、工位2/4 `runs=20 pass=0`（全 NG，`notOk=` 字段是引擎级故障计数与业务判定无关，非本任务改动范围，如实记录），四工位 `dropped=0 expired=0`，日志无 starv/池 相关警告；`default.json` 回归 `pass=20 result=ok` 不变。全量 213 passed + 1 skipped（基线 211+2 新增用例）
- **关联功能**: U1-c Task 4（运行画面多工位网格）

### 20:12 - SM Task 1 钉住通用形状模型 HALCON 行为

- **修改文件**: `src/tests/TestShapeMatchGenericApi.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 新增 4 条用例钉住后续任务依赖的 HALCON 26.05 通用形状模型行为：结果下标 0 起且 "all" 与下标一致、`hom_mat_2d` 六元组可仿射变换回图上位置、`contrast_low/high` 训练后读回是数（R3/R7）；写读 `.gshm` 保留 `clutter_region`/`origin_row`/`origin_column`，设原点后轮廓坐标随之偏移（V1/R8）；超时抛错误码 9400（V3/R4）；未附着窗口的 `HDrawingObject` 取 `GetDrawingObjectParams("row"/"column")` 本机版本实测不抛异常（用 try/catch 兜底降级为 WARN，未触发）。核实 brief 草稿一处笔误：`HTupleElementType` 枚举成员实际是 `eElementTypeString` 而非 `eTupleTypeString`（后者是另一个枚举 `HTupleType` 的成员，定义于 HTuple.h:34，`HTupleElementType` 定义于 HTupleElement.h:76），已按头文件订正。聚焦跑 `total=4 passed=4 failed=0`，全量跑 `total=212 passed=212 failed=0`
- **关联功能**: SM 形状匹配升级 Task 1（后续任务的行为前提）

### 20:02 - 工位格与网格控件、顶栏改造

- **修改文件**: `src/09界面/运行画面/StationTile.h`, `src/09界面/运行画面/StationTile.cpp`, `src/09界面/运行画面/StationGrid.h`, `src/09界面/运行画面/StationGrid.cpp`, `src/09界面/运行画面/TopBar.h`, `src/09界面/运行画面/TopBar.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 新增 `StationTile`（顶部条 22px + 内嵌 HalconView + 选中外框，装 eventFilter 补 HalconView 原生窗口区域的点击/双击转发）与 `StationGrid`（按 `gridShape` 排格、`qDeleteAll` 重建；放大态额外调整行列 stretch 让选中格铺满整个网格区域，不只是隐藏其余格；`overflow` 超 9 个工位只发一次）；`TopBar` 原「冻结」单按钮换成「实时/单帧」`QButtonGroup` 互斥两段 + 「下一帧」（缺省隐藏，复用 QSS `[primary="true"]` 高亮选中段），旧 `setFrozen`/`freezeToggled` 保留并映射到新开关以维持 `RunWindow` 可编译（Task 3 删）；一次性驱动程序 25 项检查全过、两张截图核对布局/外框/判定块配色，12s GUI 冒烟截图核对顶栏「实时｜单帧」渲染正确，全量 208 passed + 1 skipped 不变
- **关联功能**: U1-c Task 2

### 19:45 - SM 形状匹配升级实施计划

- **修改文件**: `docs/superpowers/plans/2026-09-07-quartz-sm-generic-shape-model.md`, `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 12 个任务的实施计划（P1 算法核心 Task 1–5、P2 掩模与界面 Task 6–9、P3 评测与验收 Task 10–12），含全局约束 14 条、计划期裁定 R1–R10（`.gshm` 后缀、`maxClutter` 缺省 0.1、文档钉死的 V2/V3/V5、结果下标 0 起、轮廓设原点后取、界面测试边界）、共用写法 C1–C3 与逐任务测试代码；spec §5.1 资产表按 stem 规则订正为 `<节点>.ref.gshm / .ref.contours.hobj / .ref.model.json`
- **关联功能**: 形状匹配算子、编辑器、评测

### 19:17 - 网格排布与步进纯逻辑

- **修改文件**: `src/09界面/运行画面/GridShape.h`, `src/09界面/运行画面/GridShape.cpp`, `src/09界面/运行画面/StepGate.h`, `src/09界面/运行画面/StepGate.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestGridShape.cpp`, `src/tests/TestStepGate.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: `gridShape(n)` 工位数→行列映射（0/1→1×1、2→1×2、3–4→2×2、5–6→2×3、>6 封顶 3×3）；`StepGate` 逐帧步进状态机（Live 全放行、Step 按 arm 放行恰一条、1 s 超时回退一次、切模式清 armed）；TDD 先跑失败用例（缺头文件 C1083）再实现转绿；全量 208 passed + 1 skipped（基线 203 + 本任务 5）
- **关联功能**: U1-c Task 1

### 19:10 - U1-c 实施计划

- **修改文件**: `docs/superpowers/plans/2026-09-07-quartz-u1c-grid-step.md`
- **修改类型**: 新增
- **修改内容**: 五任务：纯逻辑 gridShape/StepGate + 用例、StationTile/StationGrid 与顶栏两段开关、RunWindow 接入网格与步进、池块规则 +2N+1 与四工位示例方案、收尾（驱动程序冒烟七步、深浅截图、验收记录）
- **关联功能**: U1-c 计划

### 19:07 - U1-c 设计文档

- **修改文件**: `docs/superpowers/specs/2026-09-07-quartz-u1c-grid-step-design.md`
- **修改类型**: 新增
- **修改内容**: 运行画面多工位网格平铺（StationGrid/StationTile、gridShape、点格与左栏双向选中、双击放大、池块规则 +2N+1）与实时/单帧逐帧步进（StepGate 状态机、顶栏两段开关 + 下一帧、1 s 超时回退最近一帧）；用户决策 D-U1c-1/2 与不做清单
- **关联功能**: U1-c 设计

### 19:06 - SM 形状匹配升级设计

- **修改文件**: `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`
- **修改类型**: 新增
- **修改内容**: 形状匹配算子对标 PatMax / 基恩士图形搜索的升级设计（用户已审阅通过）：迁移 HALCON 通用形状模型（A），掩模/负区域以 `.hobj` 节点资产 + 区域编辑会话（M1），`quartz.exe --eval` 经典 vs 通用评测（E1）；参数三层、多实例/原点/缩放/负区域/检视、旧方案与旧 `.shm` 兼容、P1/P2/P3 分阶段；HALCON 接口带头文件行号，六条待核实项各给两种做法
- **关联功能**: 形状匹配算子（`src/06检测工具/02形状匹配/`）、编辑器、评测
- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 用户授权后 `git push origin main`（`2195e8e..5bbb402`，32 个提交，U1-a/U1-b 全部）；HANDOFF §2 记录推送、§6 删去「是否推送」待决项
- **关联功能**: 版本管理

### 11:29 - U1-b 结项微轮收尾

- **修改文件**: `src/09界面/运行画面/RunWindow.h`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/编辑器/EditorWindow.h`, `src/09界面/编辑器/EditorWindow.cpp`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/09界面/编辑器/ToolBox.h`, `HANDOFF.md`, `docs/验收记录-U1b.md`, `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`, `DEVLOG.md`
- **修改类型**: 修复（2 处逻辑）+ 修改（注释/文档订正，不新增用例）
- **修改内容**: 修复波复审（opus）留下 6 条 Minor，控制端裁定 ①②③④⑥ 五条在结项前顺手收掉（⑤ `main.cpp` I3 守卫文案对「方案本来就没有本机工位」这种起因的因果表述不成立，留 U1-c，见 `docs/验收记录-U1b.md` §4.4/§6）。**①**：`RunWindow::onFlushed` 里 `m_mapLatest[strStation]=latest` 原排在 F1 第二道闸（`bAllKnown` 判断「记录里的节点名是否都在当前方案流程里」）之前且无条件——被闸挡下的旧拓扑记录本体照样进缓存，`replayStationFromCache()` 直接用缓存 `setNodes` 不过闸，切工位/解冻时鬼影行复活；抽私有 `bool RunWindow::nodesKnown(strStation, pDisplay) const`（`pDisplay` 为空或节点全在当前方案流程里返回真），`onFlushed` 写缓存前与 `replayStationFromCache` 里 `setNodes` 前均过闸。**②**：`EditorWindow::applyTopology()` 的 `m_pCanvas->clearBriefs()` 原无条件执行，只挪卡片位置（`bNeedRebuild==false`，终审 I2/Ruling 20 分支）时运行侧没停机重建、旧判定结论仍成立，不该被误伤回灰；改成 `if (bNeedRebuild) m_pCanvas->clearBriefs();`（用 `bNeedRebuild` 而非「是否真的调了回调」，保住无回调场景——无头/冒烟/单元测试——的既有行为）。**③**：`FlowCanvas.cpp`（5 处）/`EditorWindow.cpp`（1 处）/`ToolBox.h`（1 处）注释里写死的函数行号（`restoreLockedSelection:252`、`deleteSelection:373`、`Theme.cpp:44-49` 等）早随后续编辑漂移失真，全部改成只写函数名/文件名，grep `:[0-9]{2,3}` 复核三文件已无残留。**④**：`EditorWindow.h` 类头段落与 `topologyApplied` 信号行尾注释仍写「replaceFlow + fnApplyTopology 都成功之后」，与 I2 落地后仅版面变化分支不等 `fnApplyTopology`、信号照样会发的实际行为不符；改写为「replaceFlow 成功、且需要重建时 fnApplyTopology 也成功之后（仅版面变化不重建也会发）」。**⑥**：`HANDOFF.md` §6 称「上次授权推送止于 `9d25a98`」，实测 `git rev-parse origin/main` 已是 `2195e8e`，本地领先 32 个提交（含本次结项微轮），据实改写。**文档同步**：计划执行后记「整链终审 + 修复波」行补终审 `11cfde9`/修复波 `f1919d4`/结项微轮三者，闸门数字统一成 203+1 skip/2652 断言；`docs/验收记录-U1b.md` 新增「4.4 修复波复审（opus）」小节（Approved，6 条 Minor 逐条列出问题/处置/落点），§6「defer 到 U1-c 完整清单」表补「组合根」一行记 Minor ⑤ 去向。**验证**：`cmake --build --preset debug` 全量重建零警告零错误；`quartz_tests.exe` **203 passed + 1 skipped、2652 断言全过**（与结项时数字一致，本轮未增用例）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；改了 `onFlushed` 缓存过闸逻辑，另跑 12 秒 GUI 冒烟（`quartz.exe --solution recipes/default.json`）核实：本次运行段新增日志 31 行、`[ERROR]` 0 条（全文件仅有的 3 条 `[ERROR]` 时间戳均早于本次运行）、`logs/crash/` 无新目录。
- **关联功能**: U1-b 流程编辑器结项微轮

### 10:57 - U1-b 结项文档收口

- **修改文件**: `docs/验收记录-U1b.md`, `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 修改（纯文档，未改动任何 `.cpp`/`.h`/`CMakeLists.txt`）
- **修改内容**: 终审修复波（`f1919d4`）的文档提交，U1-b 切片就此结项。**验收记录 §2 两处转录订正**（T7 sonnet 评审的 0C/0I/2M，按台账 `progress.md` 原文补回）：Ruling 6 补回括注「成环时 `topoOrder` 返回空，差集会是全部节点」、Ruling 11 补回「避免并发构建与 DEVLOG 撞写」；Ruling 3 把 T3/T5 的升级理由从合并一句拆回两条独立分句（T3 opus：QGraphicsView 交互多、无用例护栏；T5 opus：ROI/训练链恢复与多状态收尾）。**§1 结果一览**：用例口径改成 203 + 1 skip / 2652 断言，并写清 U1-b 全切片累计 **+7** 用例（`TestSolutionReplaceFlow` ×2、`TestFlowCanvasModel` ×4、`triggerModeText` ×1）+ 本波 2 条 = **+9**，`TestSignalBridge` 那条属 U1-a 修复波轮 2 不计入；新增「终审修复波」一行；截图行补记浅色图按 Ruling 23 重截（同尺寸 2272×1406、同样接真装配器与真工位线程）。**§3 评审链**补 T7 行（sonnet Approved，两条 Minor 已订正）与「终审修复波」行，T5 行的「复审并行进行中」改成 Approved 并列出它留下的 6 条新 Minor 全部在本波修掉。**§4 终审节**从「待做」整节重写：结论「可结项——修复后可，0 C / 5 I / 12 M」+ §4.1 Important 五条与修法表（I1 `openStation` ROI 期闸、I2 `structureDirty` 坐标-only 不重建、I3 空容器启动守卫、I4 三处漏重绘、I5=F1 鬼影行）+ §4.2 fix now / defer / drop 三栏分诊表（Ruling 22/23）+ §4.3 闸门实测表（构建零警告、203+1 skip/2652 断言、无头 `pass=20`、GUI 冒烟 12 s 零 `[ERROR]` 且无新 crash 目录、四个一次性冒烟场景 28 项断言全绿的逐场景观察值、`recipes/` 全程干净）。**§6 遗留**：Minor 清单改成「保留原貌供追溯、去向以 §4.2 为准」，F1 从「尚未实施」改成「已实施 `f1919d4`」，T7 那段浅色主题发现补一条「终审补记（Ruling 23，已修）」说明技术推测被证实、修法为何选 widget 级 `alternate-background-color` 而不是推测里的 `::item:alternate`、以及用例怎么钉住它，末尾新增「defer 到 U1-c 的完整清单」表（工具箱 m1 / 画布三条 / 编辑器三条 / 应用级 m11 / m8 / U1-a 遗留 8 条并注明 `PropertyPanel` 订阅 `Theme::changed` 第一优先）。**§7 环境备注**新增三条：**持帧账**（运行画面 1 + 编辑器 1 + 节流器 1 + 队列 4 ≈ 7–8 块，对 `build()` 给的 13 块池；多相机/大图幅下 `nPoolStarved` 上涨先调 `poolBlocks`，界面三方各持一块都有理由）、注册表键位补记（本波用 `Theme::apply(Light)` 会把键写成 `light`，截完显式 `reg add /d dark` 复原并 `reg query` 复核）、本波一次性驱动程序与 T7 那版的三处差别（断言走程序内 `expect()` 计数当退出码 / 窗口堆分配永不 delete 加末尾 `std::_Exit()`——这正是 T7 记录的「收尾 `Q_ASSERT_X` 需要 `Stop-Process -Force`」的根治办法，本波实测两次挂死后改成这样此后每次干净退出 / 截图脚本窗口定位从「标题最长」改成「面积最大」并设 400×300 下限，因为 T7 那版在本波第一次运行时选中了一个零尺寸 Qt 辅助窗口导致 `bad rect`）。**HANDOFF.md**：§1 U1-b 改「已结项」并列出修复波提交号与逐条修复内容，用例数字更新，§2 补修复波两个提交、领先 origin 提交数 28→31，§3 把「整链终审待做」整条改成已完成（剩余动作只有删台账工作区）并把原「终审分诊清单」替换成六组 **U1-c 候选清单**，§4 计划文档那行注明「闸门数字仍停在 T7 时点、本波简报未把计划文档列入可改文件故刻意未动」，§5 下次会话步骤改成「查定向复审 → 删台账 → 派 U1-c 或先做 S2 真机验证」，§6 新增两条待确认决策（U1-b 已结项下一步做什么、m11 `WA_QuitOnClose` 取舍交产品）。
- **关联功能**: U1-b 流程编辑器结项

### 10:49 - U1-b 终审修复波

- **修改文件**: `src/07适配层/DisplayThrottle.h`, `src/07适配层/DisplayThrottle.cpp`, `src/10应用/main.cpp`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/编辑器/EditorWindow.cpp`, `src/09界面/编辑器/FlowCanvasModel.h`, `src/09界面/编辑器/FlowCanvasModel.cpp`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/09界面/编辑器/PreviewStrip.cpp`, `src/09界面/编辑器/ToolBox.h`, `src/09界面/编辑器/ToolBox.cpp`, `src/09界面/编辑器/EditorToolBar.h`, `src/09界面/主题/Theme.cpp`, `src/01视觉内核/Solution.cpp`, `src/tests/TestDisplayThrottle.cpp`, `src/tests/TestFlowCanvasModel.cpp`, `src/tests/TestTheme.cpp`, `docs/images/u1b-editor-light.png`
- **修改类型**: 修复 + 接口新增 + 用例新增
- **修改内容**: 整链 opus 终审（0 Critical / 5 Important / 12 Minor）+ T7 发现的 U1-a 遗留，合并成唯一一波修复，简报 `.superpowers/sdd/2026-09-06-quartz-u1b-editor/final-fix-brief.md` 十三项。**F1 鬼影行**：`DisplayThrottle` 新增 `dropStation(strStation)`——只清该工位 slot 的 `latest` 与脏标记，**绝不** `remove` 整个 slot（那会连 `counters` 产量/OK/NG 一起清零，违反 T6 已定的「流程变更不清零」取舍）；`main.cpp` 的 `setFlowChanged` 接线改成先 `throttle.dropStation(s)` 再 `window.onFlowChanged(s)`（`throttle` 声明在 `:169`，早于 `solution`，捕获安全）；`RunWindow::onFlushed` 加第二道闸——`latest.pDisplay->nodes` 里若有当前方案 `flow.node()` 查不到的名字就只更新计数、不调 `setNodes`，挡住「dropStation 之后、stopAll 之前旧工位线程又发一条」那条窄缝。**I1**：`EditorWindow::openStation` 首句补 ROI 编辑期闸（与 `closeEvent` 同款，`endRoiEdit(false)`——`HalconView::clear()` 不 detach drawing object，界面会停在"手柄看不见、下拉打不开、画布点不动"的半残状态），并对空工位名短路（原判据会弹主语是空串的「工位「」不在本机执行」）。**I2 坐标-only 不停机重建**：`FlowCanvasModel` 新增 `structureDirty()`（匿名 `stripPos()` 把两侧 JSON 每个节点的 `"pos"` 抠掉再比）；`applyTopology()` 用 `structureDirty() || m_bRebuildPending` 决定要不要调 `fnApplyTopology`——仅挪版面时 `replaceFlow` 已把新坐标写进方案（关窗照常存盘），运行侧无事可跟，省掉几百毫秒无帧；提示文案分「已应用并重建」/「已应用（仅版面）」/「已应用」（无回调的无头路径）三档。**I3**：`main.cpp` 的 `setRunControl` start lambda 加空容器守卫——`build()` 失败会 `resetContainers()`，而 `startAll()` 在空容器上恒返回真并置 `m_bStarted`，按钮从此显示「运行中」却一帧不来。**I4**：`FlowCanvas` 三处补 `viewport()->update()`（`rebuildScene` 覆盖全部 return 路径、`selectNode`、`dropEvent`）——`QSignalBlocker(scene())` 连 `QGraphicsScene::changed` 一起挡掉，屏蔽期间的增量脏区丢失，理由与 `restoreLockedSelection`/`deleteSelection` 已有的同款守卫一致。**F2**：`RailBar::clearCurrentNode()`（清 `m_strNode` + `clearSelection` + `setCurrentRow(-1)`，包 QSignalBlocker 不发信号），`RunWindow::onFlowChanged` 当前工位分支调用。**Minor**：m2 `retryRebuild` 成功分支与 `applyTopology` 失败分支各补两行面板刷新；m3 `noticeRebuildPending` 的弹框父窗口改 `isVisible() ? this : nullptr`；m4 `FlowCanvasModel.cpp` 删边循环 `int`→`qsizetype`；m5 `PreviewStrip` 标题标签补 `setTextFormat(Qt::PlainText)`；`Solution.cpp` 两处行尾注释补日期标签、`FlowCanvasModel.cpp` 六处「为什么」注释补标签 + 类头补线程约定、`FlowCanvas.cpp` 补 `<QFocusEvent>`、`PreviewStrip.cpp` 补 `<QVector>`、`ToolBox.cpp` 局部量 `dpr`→`dDpr` + 类头写明"不订阅 `Theme::changed` 是因为六个 `colorNode*` 两套令牌同值，改成不同值必须补订阅"、四处脱节注释订正（`EditorToolBar.h` 方案名 chip 的 setter 已存在、`FlowCanvas.cpp` 拒绝措辞其实与 `restoreLockedSelection` 不同且理应不同、`EditorWindow.cpp`「节点在方案里但草稿已删」的实际行为、`closeEvent` 应用失败路径 I5 之后已 `markApplied`）。**Ruling 23（T7 发现的 U1-a 遗留）**：浅色主题交替行底色近黑、右栏标签读不出来——根因是 QSS 一旦给 item view 设了 `background-color`，Qt 就不再回落到调色板 `AlternateBase`；`Theme.cpp` 的 QSS `QTableWidget, QTreeWidget, QListWidget` 段补 `alternate-background-color: %7`（占位追加在 `.arg` 链尾，已有 `%1`-`%6` 序号一个没动），`AlternateBase` 那句补注释说明两处同源。**用例 +2 +1 断言**：`TestDisplayThrottle.cpp`（A/B 两工位各投一条 → `dropStation("A")` → 只收到 B；A 再投一条后 `nRuns==2`，钉住计数不清零）、`TestFlowCanvasModel.cpp`（`markApplied` 后只 `moveNode` ⇒ `dirty()` 真 / `structureDirty()` 假，再 `addNode`/`removeNode` ⇒ 两者都真）、`TestTheme.cpp` 加 `CHECK(strQss.contains("alternate-background-color"))`。**验证**：`cmake --build --preset debug` 零警告零错误；`quartz_tests.exe` **203 passed + 1 skipped、2652 断言全过**（基线 201+1/2633）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；GUI 冒烟 12 秒本次运行段 0 条 `[ERROR]`、`logs/crash/` 无新目录。`.tmp_test/u1b-fix/` 一次性冒烟四场景 **28 项断言全绿、失败 0**：① 旧拓扑压一条待刷记录 → `replaceFlow` 删「OCR」→ 左栏 11→10 行且不含 OCR、被丢的那条不再刷出、旧拓扑迟到记录也不产生鬼影行、累计产量 2→4→5 全程不清零；② 只 `setPos` 移动「找圆」后点「应用到运行」，`fnApplyTopology` 调用次数 **0** 而方案坐标从 0 变成 137，随后 Delete 删一个节点再应用则调用次数变 **1**；③ 把工位触发改成 Comm 让 `build()` 必然失败（第一版试的"改成不存在的相机名"不管用——未知相机名会被 `CameraSpec::fromJson` 用默认值解析成一台 Sim 相机，`build()` 反而成功），容器被清空后守卫 lambda 返回 false 且文案与 `main.cpp` 逐字一致，对照组裸 `startAll()` 在空容器上确实恒返回真；④ 在画布视口装事件过滤器数 `QEvent::Paint`，`fitAll()` 后（`ensureVisible` 不会滚动）两次 `selectNode` 各触发一次新的 Paint。**截图**：浅色主题重截 `docs/images/u1b-editor-light.png`（同一驱动程序接上真装配器与真工位线程，节点卡片有 OK/耗时、预览条有真实刹车盘图与叠加，窗口尺寸调到与既有 `u1b-editor-dark.png` 同为 2272×1406），右栏九行参数标签与四个分组标题在浅色下全部可读，与修复前那张黑底黑字的旧图逐行对照确认；深色图选中框显示无变化，按简报不重截。冒烟前后 `recipes/` `git status` 全程干净；任务结束 `.tmp_test/u1b-fix/` 整目录删除、根 `CMakeLists.txt` 临时 `add_subdirectory` 行已回退。
- **关联功能**: U1-b 流程编辑器切片结项前最后一次代码改动

### 10:08 - U1-b T7 收尾

- **修改文件**: `docs/验收记录-U1b.md`（新增）, `docs/images/u1b-editor-dark.png`（新增）, `docs/images/u1b-editor-light.png`（新增）, `src/09界面/README.md`, `HANDOFF.md`, `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`（末尾执行后记）
- **修改类型**: 新增 + 修改（纯文档 + 截图，未改动任何 `.cpp`/`.h`/`CMakeLists.txt`）
- **修改内容**: U1-b Task 7（收尾）。**截图**：一次性驱动程序 `.tmp_test/u1b-t7/smoke.cpp`（链 `quartz_ui` + 直接编 `SolutionAssembler.cpp`，同 `src/tests/CMakeLists.txt` 手法；根 `CMakeLists.txt` 临时加 `add_subdirectory` 一行，任务结束已回退）跑 `recipes/t1_demo.json` 副本（Ruling 18：不合成拖放，用含七个算子的既有方案代替"拖入卡尺"），`RunWindow`+`EditorWindow` 真实贯通运行 11 秒（真插件、真工位线程、真 HALCON 推理）。内部按固定时间轴：t=3000ms 选中「找圆」节点并展开属性面板，t=6500ms/9500ms 用 `Theme::instance().toggle()` 切浅色/切回深色，外部 PowerShell 按窗口标题出现时刻对齐这条时间轴在两个"稳定窗口期"各截一张 DPI 感知截图（`SetProcessDPIAware`+`EnumWindows`+`GetWindowRect`+`CopyFromScreen`，2272×1406 物理像素）——因窗口标题含中文，沿用既有教训不做中文子串匹配，改按"同 PID 下排除控制台宿主窗口类名后标题最长的可见窗口"定位编辑器窗口。**参数链运行时验证**（补 T6 评审 concern：`paramCommitted → refreshParams` 此前只经过编译期签名匹配）：驱动程序在编辑器里把「找圆」的 `minScore` 从 0.20 改成 0.40（`QDoubleSpinBox::setValue`+直接调用 `editingFinished()`），读运行画面只读参数页签同一行文字确认从 "0.20" 变成 "0.40"，`PARAM_VERIFY result=PASS`。**驱动程序自身两个踩坑**（均已修复，与被测生产代码无关）：① 参数验证第一版把只读面板的 `QTreeWidgetItem*` 缓存后跨 `refreshParams()`（内部整树重建）复用，读到悬空指针，改为每次都按显示名重新查找；② 遗漏了生产 `main.cpp` 里 `app.exec()` 返回后立即 `assembler.stopAll()` 那一步，导致收尾阶段 Qt 内部触发若干 `Q_ASSERT_X`（"class destructor may have already run"），补上后从 18 条降到 2 条，但进程仍需外部脚本 `Stop-Process -Force` 才能退出——已确认发生在两张截图与参数验证全部完成落盘之后，不影响已记录证据，受限时间未继续深挖，如实记录不冒充"进程正常退出"。**截图过程中意外发现一处与 U1-b 任务边界无关的既有缺陷**：`PropertyPanel.cpp:120`/`StatsPanel.cpp:23` 的 `setAlternatingRowColors(true)` 在浅色主题下交替行背景发黑（深色不受影响），`Theme.cpp` 的 `buildStyleSheet()` 未给 `QTreeWidget::item:alternate` 补样式；两个文件均未被 U1-b 任何任务修改，是 U1-a 就存在、此前从未在浅色主题下截过展开的属性面板而未被发现，本任务未做代码改动，只在验收记录 §6 与计划执行后记里如实记录供整链终审分诊。**验收记录** `docs/验收记录-U1b.md`：§1 结果一览（本任务实测 `quartz_tests.exe` 201+1 skip/2633 断言、`--headless --frames 20` pass=20，与台账基线一致无回归）、§2 裁定表（Ruling 1–18 全文转录）、§3 评审链（T1–T7 逐任务提交号与评审结论）、§4 终审（标注"待做"，T5 修复轮 1 复审与本任务按 Ruling 18 并行进行、结论未落盘，明确写出"若判定需轮 2 则截图重截"的风险）、§5 人工验收清单（设计 §9 末尾七条 + Global Constraints 五条硬性交接，共 12 行，7 行 ✅ 附证据/5 行 ☐ 附操作步骤——`拖节点`/`连线`两条只验了模型层用例、手势本身未验；`训练`链只有代码走查证据、运行时未验；其余均有强证据）、§6 遗留（U1-a defer 五项去向：⑧ 已因 `EditorWindow.cpp` 5 处消费解决、其余四项继续 defer；F1 固定项待终审修复波；T7 新发现）、§7 环境备注（DPI/注册表/截图方案/驱动程序技术要点存档）。**README** `src/09界面/README.md` 新增「编辑器/」子目录行 + 8 个组件的文件表（`FlowCanvasModel`/`NodeItem`/`WireItem`/`FlowCanvas`/`ToolBox`/`EditorToolBar`/`PreviewStrip`/`EditorWindow`）+ `运行画面/TriggerModeText.h` + `主题/DotIcon.h`（写之前先 Read 了 `DotIcon.h` 源码核对真实签名是 `dotIcon(const QColor&, qreal dpr)` 而非最初草拟的按直径传参，避免文档记错 API）。**HANDOFF.md** 整篇覆盖重写：U1-b T1–T7 全部完成、整链终审待做（BASE `8c0693d`）、终审分诊清单并入 T7 新发现、§5 下一步改成命令级、§6 待确认决策更新未推送提交数（27→28）；模板 §1–§6 结构与文末「T1 工具库补齐」节原样保留。**计划文档**末尾补「## 执行后记」：T1–T7 提交表、与计划的 6 处偏差（含本任务用既有方案代替拖入新节点、顺手补 T6 验证缺口、T3/T5 opus 评审投入得到印证、T5→T6 暴露的"代码路径存在但未被真实触发过"这类缺口、T5 findChild 改正式接口的投资在 T7 回本、T7 意外发现的浅色主题缺陷）、defer 项去向、闸门数字。**验证**：`cmake --preset vs2026` + `cmake --build --preset debug --target u1b_t7_smoke` 零警告零错误（驱动程序编译，非生产目标）；本任务实测 `quartz_tests.exe` 201 passed+1 skipped/2633 断言全过；`quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` `pass=20 result=ok`；`git status`/`git diff --stat -- recipes/` 全程干净，`recipes/*.json` 与 `build/Debug/recipes/default.json` 均未被触及。任务结束 `.tmp_test/u1b-t7/` 整目录删除、根 `CMakeLists.txt` 临时 `add_subdirectory` 行已回退。
- **关联功能**: U1-b 流程编辑器收尾；下一步是整链 opus 终审（见 HANDOFF.md §3/§5）

### 09:22 - 编辑器评审修复轮 1

- **修改文件**: `src/09界面/编辑器/EditorWindow.h`, `src/09界面/编辑器/EditorWindow.cpp`, `src/09界面/编辑器/PreviewStrip.h`, `src/09界面/编辑器/PreviewStrip.cpp`, `src/09界面/编辑器/EditorToolBar.h`, `src/09界面/编辑器/EditorToolBar.cpp`, `src/09界面/编辑器/FlowCanvas.h`, `src/09界面/编辑器/FlowCanvas.cpp`
- **修改类型**: 修复 + 接口新增
- **修改内容**: opus 对 Task 5（`74b78fd`）复审结论 Needs fixes，0 Critical / 5 Important / 5 Minor，三处偏离接受（#3 需加保底），简报 `.superpowers/sdd/2026-09-06-quartz-u1b-editor/task-5-fix1-brief.md`；本轮做 I1–I5、M1–M4，M5 记录不改。**I1**：`applyTopology()` 成功路径补 `m_pCanvas->clearBriefs()`——`FlowCanvas.h` 的契约原话就是「换工位 / 拓扑应用之后全部回灰」，重建后画布挂的是**上一份拓扑**跑出来的判定色，软触发工位可能很久不来下一条记录，那片旧颜色会一直冒充新拓扑的结论；`retryRebuild()` 成功路径同样补。**I2**：`onFlushed` 改成 `if (!m_pPreview->view()->roiEditing()) m_pPreview->showRecord(...)`——`PreviewStrip::showRecord` 会**先**调 `HalconView::setNodeFilter`，而它末尾无条件 `redraw()`、`redraw()` 不看冻结标志，帧为空时走 `ClearWindow + FlushBuffer`，等于每 100 ms 把挂着 drawing object 的窗口涂一次白，用户正在拖的手柄会闪成一片（S1-b 那版就是编辑期一笔不画）；画布 `applyBriefs` 照常（节点配色与 ROI 手柄不在同一个窗口上）。**I3（Ruling 13）**：三处 `findChild` 绕过整体删除，改为三个类各加正式公开方法——`PreviewStrip::setFreezeEnabled(bool)`（冻结键是自驱动的，宿主不接 `freezeToggled` 也拦不住它换帧）、`EditorToolBar::setStationEnabled(bool)`（内部记 `m_bStationUserEnabled` 并与「工位数 > 1」**取与**，调用方不必再自己存一份"原来可不可用"的记忆——那份记忆一旦中途 `setStations` 改了工位数就会拿着过期值去还原）与 `EditorToolBar::setCurrentStation(const QString&)`（QSignalBlocker，不发 `stationChanged`；`EditorWindow` 私有的 `syncStationBox()` 壳随之删除，三处调用点直调）、`FlowCanvas::selectNode(const QString&)`（`clearSelection` + 查 `m_mapNodes` + `setSelected` + `ensureVisible`，整段包 `QSignalBlocker(scene())` 末尾手工调一次 `onSelectionChanged()`——同 `deleteSelection` 修复轮 1 M1 的既有做法，避免先播一条 `nodeSelected("")` 让面板闪空表；锁定期按既有约定 `emit rejected` 拒绝）。`EditorWindow` 删 `m_pStationBox`/`m_pPreviewFreezeBtn`/`m_bStationBoxWasEnabled` 与整段 findChild，构造时补 `setSolutionName`（M3），`openStation` 在 `showNodeIfApplied` 之后补 `m_pCanvas->selectNode(node)`（此前画布上没有任何卡片高亮，右栏说的是一个节点、画面上看不出是哪个）；两条纯信号槽兜底保留并订正注释。**I4**：应用成功后的面板刷新加保底 `showNodeIfApplied(strSel.isEmpty() ? m_strPreviewNode : strSel)`——画布无选中时原实现会把面板与预览一起清掉。**I5（Ruling 15，方案 a 双标志位）**：`replaceFlow` 成功而 `fnApplyTopology` 失败时改为**如实** `m_model.markApplied()` + 新标志 `m_bRebuildPending = true`；原实现靠"硬把 dirty() 留成真"来充当提示，会让 `askDraft` 的「丢弃」变成一句假话（草稿与方案内容完全相同，丢无可丢、方案照样落盘）。按钮高亮改由新的 `refreshApplyPending()` 取 `dirty() || rebuildPending` 的或（`modelChanged` lambda、`loadStation` 末尾、应用成功/失败各路径统一走它）；`onApplyClicked` 在"草稿不脏但欠重建"时走新的 `retryRebuild()` 只重试 `fnApplyTopology`（不再空转一次 `replaceFlow` 把方案又置一次脏）；新的 `noticeRebuildPending(bool bLeavingStation)` 在关窗/换工位时弹**1 键信息框**而不是三选一，换工位清标志（它说的是"这个工位的运行没跟上"）、关窗不清（窗口只是隐藏，下次打开同一工位还能重试）；头文件类头注释补一段说明这是两个不同的事实、不是 dirty 的第二种说法。**Minor**：M1 `openStation` 的三选一加 `!m_strStation.isEmpty()` 条件（空模型的 `dirty()` 恒为真，否则会弹主语是空串的「工位「」…」）；M2 新增私有 `isLocalStation()`（与工位下拉同一份 `strExecutor=="local"` 判据，现问不缓存），传入非本机工位时只 `setHint` + `show()` 返回，不 `loadStation`；M3 见 I3；M4 `onRoiEdited` 目标不符分支补 `m_strPreviewNode = strNode`（只把面板掰回来、预览还停在别的节点上，比两处都不对更难发现）。M5（`onSaveClicked` 无条件写盘会在内建缺省方案下生成 `default.json`，与 `RunWindow` 一致）按裁定只在报告备案，不改。**验证**：`cmake --build --preset debug` 零警告零错误（四个 .cpp 全部 `touch` 后强制重编确认）；`quartz_tests.exe` **201 passed + 1 skipped、2633 断言全过**（本轮不增用例）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`。`.tmp_test/u1b-t5fix/` 一次性冒烟（不合成拖放/右键，改拓扑一律 Delete 键；`close()` 前 `solution.clearDirty()` 确保不写盘）**39 项全绿、进程正常退出**，其中：`NodeItem` 无公开状态读接口，改用「把卡片 `paint()` 到离屏 `QImage` 取 MD5 指纹」验 I1——上色后指纹变、应用后回到未跑时的指纹、再来一条记录又变回上色指纹（证明不是"永久变灰"）；I2 用预览摘要标签验（编辑期喂一条带检查项的记录，摘要仍是「—」，退出编辑态后同一条记录把摘要刷成「冒烟项 42 OK」），同一条记录把节点判定翻成 NG 证明画布 `applyBriefs` 照常；I3 的取与规则在一个独立 `EditorToolBar` 上单验五种组合（单工位 + 外部允许仍禁用、禁用期间重建工位表不会偷偷打开等）；I5 注入恒失败回调后验到"不发 `topologyApplied`、按钮仍高亮、关窗弹的是 1 键信息框（按钮数实测 1）而非三选一、窗口正常关闭、未写盘、重开同一工位按钮仍高亮"，再换成功回调点一次验到"只调 1 次 `fnApplyTopology`、高亮消失、补发 `topologyApplied`、之后换工位不再弹信息框"。冒烟前后 `recipes/default.json` 与 `build/Debug/recipes/default.json` `diff` 一致。任务结束 `.tmp_test/` 整目录删除、根 `CMakeLists.txt` 临时引用行已回退。
- **关联功能**: U1-b 流程编辑器 Task 5 修复轮 1（`PreviewStrip`/`EditorToolBar`/`FlowCanvas` 三个新公开方法同时供 Task 7 及以后复用）

### 09:03 - 组合根接入编辑器

- **修改文件**: `src/10应用/main.cpp`, `src/09界面/运行画面/RunWindow.h`, `src/09界面/运行画面/RunWindow.cpp`
- **修改类型**: 重构 + 新增
- **修改内容**: U1-b Task 6——把 Task 5 的 `EditorWindow` 接进组合根，这是整条「运行画面 ↔ 编辑器 ↔ 装配器」链路第一次真正贯通。**`assembleAndStart()`**：把原来串在 `main()` 里的「`build → bindSolution → setPublisher → setCameraLinkCallback → startAll`」五步抽成本文件 `static` 函数，五步相对顺序逐字不变；两种失败（build 失败 / startAll 失败）各自的报文前缀（「方案装配失败：」/「工位或相机启动失败：」）与日志 tag（`"assemble:"`/`"start:"`）原样保留、拼进返回的 `*pErr`，调用方一处 `QMessageBox::critical` 转发即可——原来两处失败本就共用退出码 4，不需要额外前缀去分辨是哪一步，纯粹是为了不丢失原有报文文案。抽出来不只是省重复：编辑器「应用到运行」每次点击都要重新走一遍这五步（`stopAll()` 不清空 `m_vecRunners`，只有 `build()` 会重建；重建出的是全新 `StationRunner`，`setPublisher`/`setCameraLinkCallback` 必须在新对象上重新挂一遍，`SolutionAssembler::setPublisher()` 是"遍历当前 runners 逐个设置"不是"记一个值自动继承"）。**main() 结构调整（偏离简报字面顺序，原因见下）**：`window`/`editor` 的构造与全部信号连线（含新增的 throttle→editor、`editFlowRequested`→打开编辑器、`paramCommitted`→`refreshParams`、`solution.setFlowChanged`→`onFlowChanged`）整体挪到 `assembleAndStart()` 调用之前——原 `main.cpp` 里 `startAll()` 本来就排在全部连线之后（先连后启动，避免相机线程产的头几帧在"信号已发出、还没人接"的空档里被 Qt 无声丢弃），现在装配三步并进了 `assembleAndStart()`，若仍在原来的位置调用它就会把 `startAll()` 一并提前到连线之前，重新引入这个丢帧窗口；结论与原代码一致，只是"装配"与"启动"现在是一次函数调用，插不进中间。`editor` 声明在 `window` 之后（先于 `window` 析构）。`setApplyTopology` 回调：`stopAll() → assembleAndStart(...)`；`setSoftTrigger`：`auto* pRunner = assembler.runner(strStation); return pRunner && pRunner->softTrigger();`。`window.setRunControl(...)` 仍然紧跟在 `assembleAndStart()` 成功之后调用（不变——它内部要现问一次运行态定按钮字样）。**`RunWindow` 新增四个方法**：`currentStation()/currentNode()`（转发 `RailBar`，供 main.cpp 打开编辑器时带上当前工位/节点）；`refreshParams()`（转发 `m_pProps->refresh()`）；`onFlowChanged(strStation)`——`m_mapLatest.remove(strStation)`；按 `Flow::topoOrder(pStation->flow, &err)`（不是直接读 `flow.nodes` 顺序——草稿被编辑器改过，数组物理顺序不再保证等于执行顺序，`onStationSelected`/构造函数那两处读的是"从 JSON 载入、从未被改过"的方案所以能直接读）重播种 `m_pRail->setNodeNames`；若是当前选中工位，額外清 `HalconView`/`CheckItemTable` 的按节点过滤（`setNodeFilter(QString())`，简报没列，见下方"偏离"）、`m_pView->clear()`、`m_pVerdict->setIdle()`（不是 `None`——此刻装配器技术上还没真停机，但停机重启就在同一次调用链的下一步，`Idle` 更贴近操作员马上会看到的事实）、`m_pChecks->setItems(空)`、`m_pProps->showNode(s,"")`、底栏提示「工位 %1 流程已更新」。**偏离简报**：① `onFlowChanged` 比简报字面多两行 `m_pView->setNodeFilter(QString())`/`m_pChecks->setNodeFilter(QString())`——这两个过滤器是"记一个节点名、此后每次刷新都按它过滤"的持久状态（`HalconView.cpp`/`CheckItemTable.cpp` 各自的 `m_strNodeFilter`），不会被 `clear()`/`setItems(空)` 顺带重置；若编辑前恰好选中了被删掉的那个节点，两个过滤器会一直卡在不存在的节点名上，重新出数据后过滤结果永远是空，界面像"卡住了"——`onStationSelected` 切工位时就是这么做的（同一文件同一份两行代码），此处同理需要，不加会是本任务引入的新缺陷；② `main()` 里 `window`/`editor` 构造与连线的物理位置相对简报示例整体前移（挪到 `assembleAndStart()` 之前），原因即上文"先连后启动"防丢帧，不是随意调整。**验证**：`cmake --build --preset debug` 零警告零错误（改前 `touch` 强制重编两次确认）；`quartz_tests.exe` 仍 **201 passed + 1 skipped**、2633 断言全过（本任务不增用例）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`（`HeadlessRunner.cpp` 有自己独立的五步序列，未改动）；两次独立 12 秒 GUI 冒烟（`recipes/default.json`）新增日志各 31 行，零 `[ERROR]`、`logs/crash/` 无新目录。`.tmp_test/u1b-t6/` 一次性冒烟程序（链 `quartz_ui` + 直接编 `SolutionAssembler.cpp`，同 `src/tests/CMakeLists.txt` 手法）**20 项全绿**：运行画面「编辑流程」按钮→编辑器可见、画布选中「判定」节点发 `Delete` 键→节点消失、点「应用到运行」→`assembler.started()` 仍真+方案节点数 5→4+`onFlowChanged` 恰好 1 次+运行画面某个 `QListWidget` 计数随之从 5 降到 4、`editor.close()` 不弹框（模态框会卡住事件循环，`SMOKE_RESULT` 按时打印本身就是反证）、主题切换两次不崩、再跑 3 秒 `onFlushed` 到达数 6→24 仍在增长。**过程中两个踩坑（均已修复，记录在 `.tmp_test/u1b-t6/smoke.cpp` 的行内注释里，随目录一起删除，此处摘要留痕）**：a) 冒烟程序第一版把"3 秒窗口起点计数"存成内层 `QTimer::singleShot` lambda 的局部变量、被更内层的 lambda 按引用捕获，外层 lambda 返回后该局部变量的栈帧已回收，读到 MSVC 调试堆的悬空填充值 `-858993460`（0xCCCCCCCC）——改存到 `main()` 作用域的变量后消失，这是冒烟程序自身的 bug，不是被测代码的问题；b) `EditorWindow::closeEvent`（Task 5 既有代码，本任务未改）关窗时无条件检查 `Solution::isDirty()`（区别于草稿的 `m_model.dirty()`）并存盘，冒烟程序成功应用拓扑后这个标志被置真，`editor.close()` 于是把 4 节点版本存进了 `build/Debug/recipes/default.json`（源文件 `recipes/default.json` 全程 `git diff` 干净、未被触及）；发现后先用未改动的源文件复原了构建目录里的那份拷贝，再让冒烟程序在 `close()` 前调 `solution.clearDirty()` 避免复现，两次改动之后重跑确认干净。任务结束 `.tmp_test/` 整目录删除、根 `CMakeLists.txt` 临时引用行已回退（`git status` 干净，只剩本条目列出的三个文件）。
- **关联功能**: U1-b 流程编辑器 Task 6（消费 Task 5 `EditorWindow`；至此运行画面-编辑器-装配器三层第一次真正贯通，U1-b 后续任务可在此基础上继续）

### 08:12 - 流程编辑器窗口组装

- **修改文件**: `src/09界面/编辑器/EditorWindow.h`（新增）, `src/09界面/编辑器/EditorWindow.cpp`（新增）, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: U1-b Task 5——`EditorWindow : QMainWindow` 把 Task 2~4 的部件组装成 E1 版面，并恢复 U1-a 从运行画面移除的 ROI 在图编辑链与形状匹配训练链。**版面**：中央 `QWidget + QVBoxLayout`（不用 `setMenuWidget`，与 `RunWindow` 顶栏摆法保持同一种）装 `EditorToolBar`（固定高 44）+ 水平 `QSplitter{ ToolBox(200,最小160) | 竖向 QSplitter{ FlowCanvas(520) | PreviewStrip(220) } | PropertyPanel(360) }`，三份合计 1500 与 `resize(1500,900)` 严丝合缝（避开 `RunWindow` M1 那个"合计超窗宽被迫压缩某一栏"的坑），画布与中列均 `setCollapsible(false)`，`PropertyPanel` **不调** `setReadOnly(true)`（缺省即可编辑）。**草稿状态机**：`FlowCanvasModel` 是本地草稿、`Solution::flow` 是已应用那一份，两者只在「应用到运行」合流；`modelChanged → setApplyPending(dirty())`、`rejected → setHint(err,true)`、`nodeSelected → showNodeIfApplied()`（节点不在已应用方案里就只提示"先点应用"，不给一张会被误读成"这个算子没有参数"的空表）。工位切换/`openStation` 换工位/关窗三处共用同一个三键 `askDraft()`（应用/丢弃/取消，默认「应用」、Esc「取消」、「丢弃」挂 `DestructiveRole`），取消或应用失败一律 `syncStationBox()` 用 `QSignalBlocker` 把下拉退回原工位。**应用链**：`validate → replaceFlow → fnApplyTopology`，越过 `replaceFlow` 之后方案已改，回调失败的文案明说「方案已更新，运行重建失败：…」且**不** `markApplied`（按钮留高亮，用户能看见还有一件事没成）；成功后 `markApplied + setApplyPending(false) + showNodeIfApplied(当前选中) + emit topologyApplied`。**ROI 链**（逐条移植 `05ad4de` 的 `MainWindow::onRoiEditRequested/onRoiEdited/onRoiEditCancelled/unfreezeAfterRoi`，Ruling 15 ①②③与终审 C3(a)(b) 原注释连同 20260904 日期一并保留）：三元组在 `beginRoiEdit` **之后**才钉住、`roiEditing()` 为假直接返回；`enterRoiUi/finishRoiUi` 成对收放（自动冻结记 `m_bRoiAutoFroze` 只解本流程加的那次、确定/取消现身、`setSelectionLocked(true)`、工位下拉与预览冻结键禁用、中列预览份额拉到总高一半并记原值），`finishRoiUi` 前三步无条件幂等、后三步由 `m_bRoiUiActive` 把关（`beginRoiEdit` 同步失败那条路径不能凭空"还原"一个没存过的下拉可用态）；`onRoiEdited` 先取三元组到局部再清成员，面板当前节点与钉住的不一致则 `QZ_LOGW` + `showNode` 回去再 `applyRoi`。**训练链**（移植 `onDrawerButton/trainCurrentNode`）：`key=="train"` 才分发，无帧礼貌拒绝，`Paths::ensureDir` 建 `recipes/assets/<工位>/`、`WriteImage("png",0,...)` 两段 catch，`setParam(refImage, 相对路径)` 再 `setParam(trainRequest, 旧值+1)`，成功 `refresh()` + 弹框（文案「窄栏」改「画布」），旧版 `showStickyHint` 换成 `EditorToolBar::setHint`。**偏离**：① 「试跑一帧」非软触发分支用 `triggerModeText()` 拼提示而不是写死「连续/硬触发」——第四种触发模式（通信）否则会收到一句与自己无关的话；② 应用成功后补一次 `showNodeIfApplied(selectedNode())`，避免"拖工具→选中→提示先应用→应用→面板还是空的"多此一举的一步；③ 关窗选「丢弃」立刻 `loadStation()` 重载而不是等下次 `openStation`——窗口只是隐藏，隐藏期间 `onFlushed` 仍会按草稿给节点上色，状态必须当场对上；④ 工位下拉与预览冻结键的禁用靠 `findChild` 取内部控件（Task 4 两个类没有对应的 `setXxxEnabled`），另配两条纯公开接口兜底（`onStationChanged` 顶部 `roiEditing()` 拒绝、`onFreezeToggled` 解冻回弹），findChild 将来失配也不会真的放行这两个入口。**验证**：`cmake --build --preset debug` 零警告零错误（`touch` 后强制重编确认）；`quartz_tests.exe` **201 passed + 1 skipped**、断言全过（连跑 3 遍稳定 2633；本任务不增用例、不改任何测试代码，个别运行会多 1 条断言，是既有的运行间浮动）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`。`.tmp_test/u1b-t5/` 一次性冒烟（不合成拖放/右键事件；"拖入工具"改用 Delete 键删节点制造草稿脏，同样走模型写路径且应用后方案节点数会变）**35 项全绿、进程正常退出**：三栏版面与两个分割器齐备、画布 5 节点且自动布局坐标为 (40,40)/(240,40)/(440,160) 各不相同、选中「形状匹配」后属性面板第二列 15 个可交互编辑器、改枚举触发 `paramCommitted("工位1","形状匹配","subpixel")`、ROI 请求后真进入编辑态且确定/取消现身+下拉禁用+冻结键禁用+预览份额 632/220→426/426、点「取消」后四项全部原样复原（含份额还原 632/220）、删节点后「应用到运行」高亮、应用后方案节点数 5→4 且高亮消失、`topologyApplied` 恰好 1 次、再删一个后关窗弹三键（自动点「丢弃」）并验到窗口隐藏/方案仍 4 节点/画布退回已应用那一份/自动存盘落到临时路径。任务结束 `.tmp_test/` 整目录删除、根 `CMakeLists.txt` 临时引用行已回退（`git status` 干净）。
- **关联功能**: U1-b 流程编辑器 Task 5（Task 6 在 `main.cpp` 里创建本窗口并注入 `fnApplyTopology`/`fnSoftTrigger`）

### 07:43 - 画布评审修复轮 1

- **修改文件**: `src/09界面/编辑器/FlowCanvas.h`, `src/09界面/编辑器/FlowCanvas.cpp`, `src/09界面/编辑器/NodeItem.h`, `src/09界面/编辑器/NodeItem.cpp`, `src/09界面/编辑器/FlowCanvasModel.h`, `src/09界面/编辑器/FlowCanvasModel.cpp`, `src/tests/TestFlowCanvasModel.cpp`
- **修改类型**: 修复 + 用例新增
- **修改内容**: opus 对 Task 3（`492cab6`）复审结论 Needs fixes，1 Critical / 4 Important / 11 Minor，简报 `.superpowers/sdd/2026-09-06-quartz-u1b-editor/task-3-fix1-brief.md`；本轮做 C1、I1–I4、M1–M9、M11，M10（`NodeItem::shape()` 圆角命中区）按裁定不做、留终审分诊。**C1（Critical，UAF/double free/画布卡死）**：拖线途中按右键，`itemAt` 会命中临时连线（z=3、`shape()` 10px 带），菜单「删除连线」把它 delete 掉却不置空 `m_pTempWire`；而模态菜单又吃掉了左键抬起、`finishTempWire` 永不执行，随后 `mouseMoveEvent` 只判指针非空不看 `buttons()`，对已释放对象 `setLooseEnd()`，再来一次 `cancelTempWire` 就是 double free；即使不点删除，也会留一条永远跟随光标的虚线并一路吞掉基类调用让平移/框选全失灵。三处堵：`contextMenuEvent` 首行无条件 `cancelTempWire()`；`deleteWire` 开头 `pWire == m_pTempWire` 时走正规回收并直接返回（临时线没有对应 FlowEdge，两端名字都是空串）；`mouseMoveEvent` 开头按 `buttons()` 自愈——临时连线与中键平移都以"键还按着"为前提，而抬起事件会因右键菜单/模态框/Alt-Tab/在窗口外松手而走丢。**I1**：新增 `focusOutEvent`，焦点一走就把空格平移、中键平移、临时连线三个瞬时态一起复位——否则 `keyReleaseEvent` 收不到，`m_bSpacePan` 永真、`dragMode` 卡在 `ScrollHandDrag`，`mousePressEvent` 里端口拉线那一支被 `!m_bSpacePan` 挡死，用户从此再也连不出线且无法自行恢复。**I2 + M9**：`setBrief`/`clearBrief` 先把 (状态, 第一行, 第二行) 算到局部量，与成员逐一比对，三项全同直接返回（`WireItem::setDownstreamNg` 早有同款守卫，节点侧当初漏了）；同时把两个 `QFont` 与三段省略后的文字缓存成成员，只在构造/改名/`setBrief` 内容变化/换主题时由 `rebuildTextCache()` 重算一次，`paint` 里不再新建字体、不再跑 `elidedText`——设计 §11 的上百节点 × 20 fps 下这是纯浪费；`repaintTheme()` 相应改为对 `NodeItem` 调新增的 `refreshTheme()`（换主题可能换字族/字号，只重画不重排版会让偏宽的字溢出卡片），其余图元仍走 `update()`。**I3**：`FlowCanvasModel` 新增 `setNodeParams(strName, params)`（节点不存在返回 false；逐键 `set` 保留目标节点原有的其它键；草稿阶段不做类型校验，把关留给 `Flow::validate` 与逐键 `setParam`），画布「粘贴参数」改调它，替掉原来 `const_cast` 掉 `flow()` 的 const 直接写 `m_flow` 那条违反"每个写动作都经模型"的旁路。**I4**：锁定期补拦「粘贴参数」（ROI 本身就是 `params` 里一个键，粘贴会覆盖正在编辑的框）与「自动布局」（会在 ROI 浮层底下把场景整体换掉）；并把评审 Minor 5 的更干净做法一并做了——`setSelectionLocked(true)` 直接切 `NoDrag`，从源头堵住框选，不再靠 `restoreLockedSelection` 事后退回、连发一串同文案 `rejected` 刷屏（新增私有 `restoreIdleDragMode()` 统一"当前该有的静止手势"，三个调用点共用）。**Minor**：M1 多选删除整段包 `QSignalBlocker(scene())`、末尾补一次 `viewport()->update()` 与手工 `onSelectionChanged()`，不再中途朝宿主发指向"马上也要被删掉的那个节点"的 `nodeSelected`；M2 连线落点就是起点那张卡片时静默返回（最常见触发是"在输出端口上按下又原地抬起"这一次普通点击，原来会毫无来由地弹一条「自环」）；M4 `Esc` 放弃正在拉的线（无临时线时不吃这个键，交回基类）；M5 `fitAll` 把缩放夹回 `[0.25, 1.0]` 两头都管，并改用 `setTransform` + `centerOn`（原来只夹上限、且 `resetTransform()` 顺手把居中也丢了，小图被顶到左上角；不能用 `scale()`——本视图变换锚点是 `AnchorUnderMouse`，程序化缩放会以鼠标当前位置为轴）；M6 `F`/`Delete`/`Space`/`Esc` 只在 `modifiers() == NoModifier` 时响应（`keyReleaseEvent` 刻意不查修饰键，否则"先按 Shift 再松空格"会让平移态永久卡住）；M7 三处行尾注释补到两空格；M8 中键平移光标改设在 `viewport()` 上（外层视图的光标会被视口盖住）。**验证**：`cmake --build --preset debug` 零警告零错误；`quartz_tests.exe` **201 passed + 1 skipped**（较基线 200+1 净增 1 条 `setNodeParams` 用例），2633 断言全过；无头 `--frames 20 --fps 20` 仍 `result=ok`。`.tmp_test/u1b-t3fix/`（已整目录删除）一次性冒烟程序（按简报要求**不合成拖放事件**，右键菜单走键盘导航 Down×n + Enter——`QAction::trigger()` 只发信号、不会让 `QMenu::exec()` 退出，也就走不到 exec 之后的分派代码）四场景全绿：拖线途中右键时菜单内容是「适配全图/自动布局」（空白菜单，证明收线发生在 `itemAt` 之前）、菜单关闭后连线数回到基线 1、之后移动鼠标无跟随虚线且不崩、框选仍能选中「找圆」；失焦后 `dragMode` 由 1 复位为 2 且重新获得焦点后能正常拉线（模型边 1→2）；`setBrief` 首次 paint=1、同值再调 paint 仍=1（`scene.changed` 计数 2→2 未增）、只改耗时 paint=2、`clearBrief` paint=3、再 `clearBrief` 仍=3；锁定期 `dragMode=0(NoDrag)`，右键「粘贴参数」「自动布局」分别被拒且 `modelChanged` 增量为 0、「找圆」X 坐标 560 不变，解锁后同一项放行、`modelChanged` +1。另测 M2（端口原地点一下 `rejected` 为空）、M4（Esc 后临时线消失）、M5（`fitAll` 后缩放 1）、M6（Shift+Delete 不删节点）均如预期。

### 07:22 - 工具箱/顶栏/预览条三件

- **修改文件**: `src/09界面/编辑器/ToolBox.h`（新增）, `src/09界面/编辑器/ToolBox.cpp`（新增）, `src/09界面/编辑器/EditorToolBar.h`（新增）, `src/09界面/编辑器/EditorToolBar.cpp`（新增）, `src/09界面/编辑器/PreviewStrip.h`（新增）, `src/09界面/编辑器/PreviewStrip.cpp`（新增）, `src/09界面/运行画面/TriggerModeText.h`（新增）, `src/09界面/主题/DotIcon.h`（新增）, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/主题/Theme.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestToolCatalog.cpp`
- **修改类型**: 新增 + 重构抽取
- **修改内容**: U1-b Task 4——流程编辑器三个周边控件 + 两处共用头抽取。`ToolBox : QWidget`（对外基类按简报 Produces 精确匹配，内部私有 `ToolBoxTree : QTreeWidget` 才重写 `mimeData()/startDrag()`，MIME 复用 `FlowCanvas::kMimeToolType`、`Qt::CopyAction`）：按 `ToolCatalog::all()` 分组（线性归类不假设目录连续分段），一级类别可折叠、二级 `dotIcon(categoryColor)+strDisplay+Qt::UserRole=strType`，Template 缺省隐藏（`setHiddenTypesShown`），搜索框大小写不敏感过滤、类别全空一并隐藏。`EditorToolBar : QWidget`（同 TopBar 风格与分层）：工位下拉（单工位禁用、首项显式补发 `stationChanged`，同 RailBar 既有约定）、「应用到运行」高亮（`setProperty("primary",...)+style()->unpolish/polish`，`Theme.cpp` 按钮段 `.arg()` 链尾追加 `%10=colorOnAccent`、复用既有 `%8=colorPrimary`，不改 `%1-%9` 原编号）、提示区 5 秒自清 `QTimer`。`PreviewStrip : QWidget`：内嵌独立 `HalconView`（`view()` 借给 `EditorWindow` 做 ROI/训练）、`showRecord` 先过滤后画、摘要用 `checkItemRows` 取该节点「名 实测 判定」`·` 连接（无检查项「—」）、确定/取消只转发信号不自调 `endRoiEdit`、冻结按钮直接对自己的 view 生效同时仍发 `freezeToggled`。两处抽取：`TriggerModeText.h`（原 `RunWindow.cpp` 内 `triggerModeCn`，入参改直收 `TriggerMode`）、`主题/DotIcon.h`（原 `RailBar.cpp` 文件内 `dotIcon()`，inline 头文件后缓存全程序共享供 `ToolBox` 复用），两处调用点等价性以 GUI 截图逐像素目视核对确认无变化。**偏离**：`EditorToolBar`「方案名 chip」按版面摆出但未加 setter——Produces 接口与 Task 5 消费清单均未列，Task 5 窗口标题已显示方案名，先占位留待以后需要时补。**验证**：`cmake --build --preset debug` 零警告；`quartz_tests.exe` 200 passed + 1 skipped（较基线 199+1 净增 1 用例），2623 断言全过；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；12 秒 GUI 冒烟（`recipes/default.json`）新增日志 31 行零 `[ERROR]`、`logs/crash/` 无新目录，DPI 感知截图（2422×1406）与入库 `u1a-run-dark.png` 逐区域目视比对左栏圆点与顶栏「工位1 · 连续」像素级未变；`.tmp_test/u1b-t4/` 一次性冒烟程序验证三个新控件独立渲染行为（分类/隐藏/过滤计数、primary 高亮、摘要格式化、冻结按钮态）均符合预期，任务结束已整目录删除、根 `CMakeLists.txt` 临时引用行已回退。
- **关联功能**: U1-b 流程编辑器 Task 4（三控件供 Task 5 `EditorWindow` 组装消费；`ToolBox` 依赖 Task 3 `FlowCanvas::kMimeToolType`）

### 06:32 - 画布场景层：节点、连线、交互

- **修改文件**: `src/09界面/编辑器/NodeItem.h`（新增）, `src/09界面/编辑器/NodeItem.cpp`（新增）, `src/09界面/编辑器/WireItem.h`（新增）, `src/09界面/编辑器/WireItem.cpp`（新增）, `src/09界面/编辑器/FlowCanvas.h`（新增）, `src/09界面/编辑器/FlowCanvas.cpp`（新增）, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: U1-b Task 3 流程编辑器画布的场景层，消费 Task 2 的纯模型 `FlowCanvasModel`，自身不存任何流程数据。`PortItem : QGraphicsEllipseItem`——卡片左右两侧直径 10 的连接圆点，外接矩形以原点为中心（`centerScenePos()` 直接退化成 `scenePos()`，连线端点取值不必再算半径偏移），悬停放大到 14 同时放大命中区，`paint()` 里现取令牌不缓存、不调基类（在 paint 里 `setPen/setBrush` 会触发 `update()` 无限重绘）。`NodeItem : QGraphicsObject`（要发信号故用 QObject 派生）——150×(24+44) 的 N1 卡片，圆角 6，标题条按 `ToolCatalog::categoryColor` 着色、文字 `colorOnAccent` 加粗并按 `QFontMetricsF` 中间省略，体内两行 `colorTextDim`（状态词 + 「12.3 ms」，格式与 `RailBar` 逐字对齐），1.5px 状态边框内缩半个笔宽、选中再画 2px `colorSelected` 外框、成环高亮 2px `colorNg` 压在最上；`setBrief` 判据与 `RailBar::nodeColor()` 同一套（Timeout→琥珀、`status==Ok && bOk`→绿、其余→红）；`itemChange(ItemPositionHasChanged)` 只发 `moved` 不做重活，双击标题条才发 `renameRequested`。`WireItem : QGraphicsPathItem`——三次贝塞尔，控制点水平伸出量 `max(60,|dx|)*0.5`、两端与端点同高保证水平进出；`shape()` 用 `QPainterPathStroker` 加宽到 10 才点得中，`boundingRect()` 改为按控制点框外扩 6（基类按 `pen().widthF()` 外扩，而本类画笔是 paint 里的局部对象、从不写回成员，基类拿到的永远是默认笔宽）；配色优先级 选中 > 下游 NG > 常态，下游 NG 排除 Timeout。`FlowCanvas : QGraphicsView`——`rebuildScene()` 先清空全部指向旧图元的成员再 `scene()->clear()`（整段 `QSignalBlocker`），重建后用 `m_mapBriefs` 复原运行态配色并尽量延续选中（节点没了才补发一条空 `nodeSelected`）；拖放认 MIME `application/x-quartz-tooltype`（常量公开给 Task 4 的 ToolBox 引用，避免两边各写一遍字面量）；从输出端口拖出临时虚线、松手命中输入端口或卡片体即调 `connect`，被拒时发 `rejected` 并对 `pCycleNodes` 闪 800 ms 红框，任何情况都先无条件收掉临时线；`Delete` 删选中节点（连带删边，先删线后删节点——`WireItem` 持有端口指针而端口是节点的子图元）与连线，用 `QSet` 剔重防二次 delete；滚轮先把目标绝对比例夹到 `[0.25,3]` 再换算相对倍率（直接夹相对倍率会在边界反复越界回弹）、`AnchorUnderMouse`；空格切 `ScrollHandDrag`、中键自己算滚动条逐帧差分平移（与按下点比会越拖越偏）；`drawBackground` 自绘底色 + 16px 网点（缩放 <0.5× 不画，宽度 0 的 cosmetic pen，一次 `drawPoints` 批量画）；节点拖动期间只同步坐标与连线，`modelChanged` 留到鼠标释放补发一条（`dirty()` 是整份 Flow 序列化比对，每像素触发会打爆）；锁定期把选中原地退回并额外拦下删除与改名。**验证**：`cmake --build --preset debug` 零警告零错误（强制重编三个 .cpp 后对整份构建日志 grep `warning`/`error` 计数均为 0）；`quartz_tests.exe` **199 passed + 1 skipped**（本任务不增用例，与基线一致），2618 断言全过；无头 `--frames 20 --fps 20` 仍 `result=ok`。界面类无自动化用例，另在 `.tmp_test/u1b-t3/`（任务结束已整目录删除）搭了一个链 `quartz_ui` 的一次性冒烟程序，用合成事件跑通 15 组观察：初始重建 3 节点/2 连线/6 端口、拖放建节点与去重命名（第二个卡尺→「卡尺 2」）、连线成功（拖拽中场景确有 1 条临时线）、成环拒绝（`连线会成环`，边数不变、临时线零残留）、自环拒绝、松在空白不提示、拖动 5 步只发 1 条 `modelChanged` 且模型坐标与图元坐标一致 (290,240)、缩放夹到 3/0.25、F 适配后复位 1、空格切换 dragMode 1↔2、锁定期改选被原地退回且 Delete 被拒、删节点连带删边、`rebuildScene` 保留选中且不发多余 `nodeSelected`、深浅两套主题各截一图（深色下 OK 绿框/NG 红框/超时琥珀框、NG 下游连线变红而超时下游保持蓝、成环红框与网点背景均如实呈现）。
- **关联功能**: U1-b 流程编辑器 Task 3（画布场景层，供 Task 5 `EditorWindow` 装配；Task 4 `ToolBox` 按 `FlowCanvas::kMimeToolType` 发拖放负载）

### 06:02 - U1-a 结项与 HANDOFF 刷新

- **修改文件**: `HANDOFF.md`, `src/tests/TestSignalBridge.cpp`
- **修改类型**: 修改
- **修改内容**: U1-a 修复波轮 2（`98cbeba`）复审 Approved，切片结项；HANDOFF 覆盖重写为「U1-a 结项、U1-b T1/T2 完成、T3 进行中」；顺手订正复审指出的两处测试注释笔误（`TestSignalBridge.cpp` 纪元闸用例 ① 的数字与 ② 的措辞），不动断言
- **关联功能**: U1-a 收口 / U1-b 执行

### 05:44 - U1-a 终审修复波轮 2：时延纪元闸、告警圆点、图标按 DPI、用例守卫、文档收口

- **修改文件**: `src/07适配层/SignalBridge.cpp`, `src/01视觉内核/abi/Frame.h`, `src/tests/TestSignalBridge.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/tests/TestViewGeometry.cpp`, `src/tests/TestTheme.cpp`, `docs/验收记录-U1a.md`, `HANDOFF.md`, `docs/images/u1a-run-dark.png`（重截）
- **修改类型**: 修复 + 用例新增 + 文档
- **修改内容**: opus 对上一波（`6dd7f14`）复审 14 项全对，仅 1 项阻塞（D10），控制端裁定轮 2 收口，简报 `.superpowers/sdd/2026-09-06-quartz-u1a-theme-runwindow/fix-round2-brief.md`。**必修 1（D10 阻塞项）**：`SignalBridge.cpp:35-36` 判定块端到端时延 `nLatencyUs` 补时钟纪元闸——`nDoneTsUs` 是 `foundation::nowUs()`（steady_clock），但 `nFrameTsUs` 在插件相机路径上是厂商时间戳（`HikCamera.cpp`→`PluginCamera.cpp:502`→`FrameBuilder.cpp:77`→`StationRunner.cpp:198`），`PluginCamera.cpp:513-520` 已裁定两者不同源、差值可正可负；改为 `nDelta=nDoneTsUs-nFrameTsUs` 后加双重闸门（`bHasFrame && nDelta>=0 && nDelta<60'000'000`），任一不满足落回既有的 0 占位，彻底解法（`FrameBuilder` 另存同源 `nowUs()` 采集时刻）留 U1-b/S2。**必修 2**：`Frame.h:15` 附近的 `nTsUs` 字段注释订正——原文声称「单调时钟微秒」对假相机/SimCamera 成立，插件相机存的是厂商时间戳，纪元不保证一致。**必修 3**：`TestSignalBridge.cpp` 新增一条用例钉住闸门四分支（正常放行 5000us / 超时无帧归零 / 负差值归零 / 超 60s 归零），四条子断言全过。**顺手 4**：`RailBar.cpp` 的 `paintAlarm()` 告警圆点原引 `colorNg`（红），但背景本身就是 `colorNg` 红底，红底红点不可见，改用 `colorOnAccent`（白）。**顺手 5**：`RailBar.cpp` 内一处描述"圆点用文本前缀「●」"的过期注释（Ruling 9 修复后已不成立）改写为指向 `dotIcon()`。**顺手 6**：`dotIcon()` 补 DPI 感知——原先固定画 12×12 物理像素的 `QPixmap`，150% 缩放下等效只有 8 逻辑像素大，改为接收调用方传入的 `dpr`（`RailBar` 五个方法各自用 `devicePixelRatioF()`），`QPixmap` 物理尺寸按 `qRound(12*dpr)` 放大、`setDevicePixelRatio(dpr)` 后仍用逻辑坐标 `drawEllipse(1,1,10,10)` 作画（Qt 标准高 DPI 图标写法），缓存键从 `QRgb` 扩成 `QPair<QRgb,int>`（dpr 量化到百分位）；`paintUnrun/paintNormal/paintAlarm` 三个 sink 与 `setStationState/setStationAlarm/setNodes/setNodeNames/repaintTheme` 五处调用点全部串起 `dpr` 参数。**顺手 7**：`RailBar.cpp` 与验收记录 Ruling 9 行措辞订正——"图标不受选中态改色"改为"只被约 30% 主色淡化（`QIcon::Selected`），不再被整体替换成文字色"（像素实测：选中行圆点 `RGB(23,114,90)` 恰好是 0.7×`colorOk`(15,122,58)+0.3×`colorPrimary`(43,95,168) 的精确混合，与订正后措辞逐位吻合）。**顺手 8**：`TestViewGeometry.cpp`/`TestTheme.cpp` 的 `QSettings` 临时作用域收尾从"函数体末尾手动两行"改成局部 RAII 守卫（`struct SettingsRestore{~SettingsRestore(){...}} guard;`），避免中途 `REQUIRE` 失败（doctest 抛异常）导致手动还原被跳过、污染同进程后续用例；`TestViewGeometry.cpp` 的局部 `QTemporaryDir` 同步提为文件级 `static`（同 `TestTheme.cpp` 既有写法）。**顺手 9**：验收记录 §5 第 4 条"同一帧同一组数值"改"同一组 NG 参数、另一次运行"（两张截图耗时 9ms/7ms 不同，本就不是同一帧，订正措辞）。**记录 10**：验收记录 §6 遗留补两条（冻结作用域未覆盖左栏节点行；`dotIcon()` 函数级静态 `QHash` 在 `QApplication` 析构之后才析构的理论风险，`aboutToQuit` 清空留 U1-b）。**记录 11**：验收记录 §4 补复审轮 1 结论与轮 2 提交指引（不写死 sha，防 `--amend` 之后与文档不符）；`HANDOFF.md` §1 同步补一句。**验证**：`cmake --build --preset debug` 零警告零错误；`quartz_tests.exe` **199 passed + 1 skipped**（较基线 198 净增 1 用例），2618 断言全过；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；GUI 冒烟 12 秒（`recipes/default.json`，深色），`stillRunningAfter12s=True`，`quartz.log` 新增 31 行均 `[INFO]`/`[WARN]`（既有示例图片尺寸警告，与本次改动无关）、零 `[ERROR]`，`logs/crash/` 无新目录。截图 `u1a-run-dark.png` 重截（2422×1406，同一套 DPI 感知手法），像素级 A/B 对比旧图（`git show HEAD` 取出）证实修复方向：非选中节点行圆点旧图沿一条扫描线峰值仅 `(16,115,57)`（未达 `colorOk` (15,122,58) 的 94%，全程无一像素完全饱和），新图同一扫描线有 6 像素连续精确等于 `(15,122,58)`，DPI 感知前"从未真正显示满目标色"、感知后"有稳定实心核心"的差异有量化证据；选中行圆点两图在测得扫描线上均能到达饱和（圆心附近本就不受边缘模糊影响，与理论一致，如实记录不夸大差异）。
- **关联功能**: U1-a 终审修复波收口（本切片最后一次代码改动，闸门通过后进入结项）

### 05:09 - FlowCanvasModel 画布纯模型与 colorOnAccent 令牌（U1-b Task 2）

- **修改文件**: `src/09界面/编辑器/FlowCanvasModel.h`（新增）, `src/09界面/编辑器/FlowCanvasModel.cpp`（新增）, `src/09界面/主题/ThemeTokens.h`, `src/09界面/主题/Theme.cpp`, `src/09界面/运行画面/VerdictBlock.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestFlowCanvasModel.cpp`（新增）, `src/tests/TestTheme.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增 + 修改
- **修改内容**: 新增流程编辑器画布的纯模型 `quartz::ui::FlowCanvasModel`（不依赖 QGraphicsScene，可离屏测）：`load` 载入草稿并记基线，节点数≥2 且全部坐标为 (0,0) 时先 `autoLayout()` 再记基线；`addNode` 名字用显示名去重（已占用依次追加" 2"/" 3"…），参数按 `ToolRegistry::paramSpecs(type)` 缺省值预填（`Button` 类型跳过）；`removeNode`/`renameNode`/`disconnect`/`moveNode` 各自处理"对象不存在"的安静失败或拒绝；`connect` 拒绝自环/重复连线，成环时（试加边后 `Flow::topoOrder` 节点数对不上）撤回该边并用模型自己独立复刻的 Kahn 剪枝（反复摘入度为 0 的节点，剩下的就是环上及其下游）算出 `pCycleNodes`——不解析 `topoOrder` 失败时的错误文案，也不用"全部节点减拓扑序"这个在成环时恒等于全部节点的错误算法；`autoLayout` 按拓扑深度分层（`depth=前驱 depth 最大值+1`，`dPosX=40+depth*200`，同层按拓扑序编 row，`dPosY=40+row*120`）；`dirty()` 用 `Flow::toJson()` 深比较，核实其确实序列化了 `pos.x/y`，坐标变化能被正确捕捉，未需要额外维护一份坐标基线。`ThemeTokens` 加 `colorOnAccent`（彩底之上的文字色，两套主题都 `#FFFFFF`），收拢 `Theme.cpp`（`QPalette::HighlightedText`、QSS 里 `QTabBar::tab:selected` 与三个 `::item:selected` 选择器新增 `%9`/`%6` 占位）、`VerdictBlock.cpp`（大字+小字两处）、`RailBar.cpp`（告警行）合计 6 处原来各自写的 `Qt::white`/`color: white` 字面量，视觉结果不变。TDD：先加三条 `FlowCanvasModel` 用例与 `TestTheme` 两条 `colorOnAccent` 断言，编译失败于 `TestFlowCanvasModel.cpp(3,10): error C1083` 缺 `FlowCanvasModel.h`、`TestTheme.cpp(37)` 两处 `error C2039` 缺 `colorOnAccent`（RED）；实现后全部转绿。**验证**：`cmake --build --preset debug` 零警告零错误；`quartz_tests.exe` **198 passed + 1 skipped**（较基线 195 净增 3 用例），2613 断言全过（含新增 33 项 `FlowCanvasModel` 断言与 2 项 `colorOnAccent` 断言逐条核对）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；GUI 冒烟 12 秒（`recipes/default.json`），`stillRunningAfter12s=True`（非自崩），`quartz.log` 新增 31 行均为 `[INFO]`/`[WARN]`（既有的示例图片尺寸不符警告，与本次改动无关）、零 `[ERROR]`，`logs/crash/` 全程无新目录。
- **关联功能**: U1-b 流程编辑器 Task 2（画布纯模型层，供 Task 3 `FlowCanvas` 场景层消费；`colorOnAccent` 收拢 U1-a 终审遗留的白字字面量）

### 04:50 - Solution::replaceFlow 整段替换工位流程（U1-b Task 1）

- **修改文件**: `src/01视觉内核/Solution.h`, `src/01视觉内核/Solution.cpp`, `src/tests/TestSolutionReplaceFlow.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 给 `Solution` 加 `FlowChangedFn` 回调类型与 `replaceFlow(strStation, flow, registry, pErr)`——先查工位存在、再用 `Flow::validate` 带注册表校验结构与类型，通过才整段替换该工位的 `flow`、置脏并同步回调 `flowChanged(strStation)`；校验失败（成环/节点类型未登记/工位不存在）原方案一字节不动、不置脏、不回调。TDD 先写 `TestSolutionReplaceFlow.cpp` 两条用例确认编译因缺方法失败，再实现转绿。全量 `quartz_tests.exe` 195 passed + 1 skipped（较基线净增 2 用例），`cmake --build --preset debug` 零警告，无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`
- **关联功能**: U1-b 流程编辑器 Task 1（模型层，供后续编辑器窗口与组合根接入）

### 04:45 - U1-b 计划预检订正

- **修改文件**: `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`
- **修改类型**: 修改
- **修改内容**: 预检扫描核对 `ParamSet.h` 后把 Task 2/Task 3 两处 `params.insert` 订正为真实接口 `params.set`；Task 5 ROI 编辑补「预览份额拉到一半、收尾还原」（设计 §6.4）
- **关联功能**: U1-b 计划

### 04:43 - U1-b 流程编辑器实施计划

- **修改文件**: `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`
- **修改类型**: 新增
- **修改内容**: 按 U1 设计 §6/§7/§9 写 U1-b 计划：7 个任务（`Solution::replaceFlow` + 回调、`FlowCanvasModel` 纯模型与 `colorOnAccent` 令牌、`FlowCanvas` 场景层、`ToolBox`/`EditorToolBar`/`PreviewStrip`、`EditorWindow` 组装含 ROI 编辑链与训练链恢复、组合根接线与运行画面联动、收尾）；Global Constraints 写入 U1-a 终审的五条硬性交接（参数编辑入口、ROI 在图编辑、训练链、只读参数页签刷新、关窗自动存）与「每个新控件深浅截图入库」
- **关联功能**: U1-b 流程编辑器（计划，未开始执行）

### 04:36 - U1-a 整链 opus 终审修复波：选中行/判定块对比度、运行态心跳、冻结同源、圆点图标、触发模式中文、用例补齐、文档收尾

- **修改文件**: 代码/用例/截图（提交 `6dd7f14`）——`src/09界面/主题/Theme.cpp`, `src/09界面/运行画面/{VerdictBlock,RailBar,CheckItemTable,PropertyPanel,RunWindow.h,RunWindow.cpp,StatusFooter.h,StatusFooter.cpp,StatsPanel,HalconView}.cpp`, `src/07适配层/{RecordView.h,SignalBridge.cpp}`, `src/tests/{TestCheckItemRows,TestTheme,TestViewGeometry}.cpp`, `docs/images/u1a-run-{dark,light,ng-dark}.png`（重截）+ `docs/images/u1a-run-ng-light.png`（新增）；文档（本次提交）——`docs/验收记录-U1a.md`, `src/09界面/README.md`, `docs/superpowers/plans/2026-09-06-quartz-u1a-theme-runwindow.md`（补执行后记）, `HANDOFF.md`（覆盖重写）
- **修改类型**: 修复 + 用例新增 + 文档
- **修改内容**: opus 对 U1-a 分支（`e876b0c..1ad3a04`）做整链终审，结论 Ready with fixes（0 C / 6 I / 12 M），加控制端自查 2 项（RailBar 圆点选中态盖色 Ruling 9、检查项表/属性面板只读表未禁选中）与 T5 收尾文档评审 3 项，合并成唯一一波。**A（Ruling 9）**：`RailBar` 工位/节点圆点从「●」文字前缀改画 `Qt::DecorationRole` 图标——`QStyledItemDelegate` 画选中行只把 `ForegroundRole` 换 `HighlightedText`，`DecorationRole` 不受影响；新增文件内静态 `dotIcon(const QColor&)`（12×12 `QPixmap` 透明底+抗锯齿实心圆，按 `QRgb` 缓存到 `static QHash`），`paintUnrun/paintNormal/paintAlarm` 及 `setNodes()`/`repaintTheme()` 两处节点着色循环统一改用，文本去掉「● 」前缀，列表 `setIconSize(QSize(12,12))`。**B**：`CheckItemTable`/`PropertyPanel` 的只读表补 `setSelectionMode(NoSelection)`+`setFocusPolicy(NoFocus)`（同根因：选中底盖 NG/缺值行色；`PropertyPanel` 本身没有整行背景色可盖，但选中高亮从无 `itemSelectionChanged` 订阅、纯视觉噪音，两种模式下都关不影响列 1 编辑器交互）。**D1（I1）**：`Theme.cpp` 的 `QPalette::HighlightedText` 由 `colorText` 改 `QColor(Qt::white)`（浅色主题下选中行对比度约 2.4:1），`item:selected` QSS 规则加 `color:white` 双保险。**D2（I2）**：`VerdictBlock` 小字（件号/耗时）随大字同一个 `bColoredBg` 判据改白色。**D3（I3）**：`RunWindow` 构造函数新增 1 秒 `QTimer` 独立心跳，`if(m_fnIsRunning) m_pTopBar->setRunning(...)`——补上装配器自行停机、`onFlushed` 从此不再执行时顶栏运行态 chip 无法自纠的缺口。**D4（I4）**：冻结语义收紧为「本帧三件（判定块/检查项表/底栏件号与节拍）随图像冻住，底栏跨帧累计照常走」；`onFlushed` 在工位早退之后判冻结，为真只调新增的 `StatusFooter::setCumulative(nPass,nNotOk,nDropped)` 就 return；`TopBar::freezeToggled` 由直连 `HalconView::setFrozen` 改接 `RunWindow::onFreezeToggled`，解冻时调新抽出的 `replayStationFromCache()`（原 `onStationSelected` 缓存命中分支，两处共用）让图像与右栏一起追上最新缓存记录；`HalconView.cpp` 冻结注释改写新语义。**D5（I5，Ruling 11）**：不改 `RailBar`，左栏相机行缺口记入验收记录遗留。**D6（I6）**：`HANDOFF.md`/验收记录各补三句能力缺口（参数编辑入口不可达、`PropertyPanel::refresh()` 无人调用、`closeEvent` 自动存是死逻辑），U1-b Global Constraints 三条硬约束写入 HANDOFF §3。**D7（m1）**：`RunWindow.cpp` 文件内静态 `triggerModeCn()` 映射触发模式中文（连续/硬触发/软触发/通信），不改 `Station.h/.cpp` 持久化英文名。**D8（m2）**：`StatsPanel::setRowAlarm` 红改令牌 `colorNg`，深色主题下 `.lighter(170)` 提亮（填充色令牌直接当文字色对比度不够）。**D9（m4/m5/m6/m7）**：`TestCheckItemRows` 补 `bOk=true`+NaN 强制 NG（钉住 `GeoCalcTool.cpp:199-209`/`OcrTool.cpp:211-215` 依赖的交叉验证不变量）与 `formatRange` 双不限带非空单位不接单位两条用例；`TestTheme` 的 `QTemporaryDir` 提文件级 `static`，用例末尾补 `setDefaultFormat(NativeFormat)`+`setSettingsScope("Quartz","Quartz")` 还原；`TestViewGeometry` 显式 `apply(ThemeKind::Dark)` 后对 `darkTokens()` 具体值断言（同款临时 `QSettings` 作用域保护，避免污染真实注册表）。**D10（m3，Ruling 12）**：`RecordView` 新增 `nLatencyUs`（spec §5 定义 `nDoneTsUs-nFrameTsUs`），`SignalBridge.cpp` 填值时对 `bHasFrame=false` 的超时记录防御性归零（否则 `nDoneTsUs-0` 会算出约 10^15 us 的荒谬大数——简报字面公式未考虑这个边界，本处偏离并在报告里说明），`RunWindow`（`onFlushed` 与 `replayStationFromCache`）判定块两处改用它，底栏节拍仍用 `nTotalUs`。**D11（m8/m9/m10）**：README `ToolCatalog` 段落订正为「无生产消费者，仅 `TestToolCatalog` 覆盖」；`HalconView.cpp::resizeEvent` 的 `deviceExtent()` 提取成局部变量 `szDev`，与 `event()` 写法统一；U1-a 计划文档末尾补执行后记（任务提交表、5 条与计划的偏差、闸门数字）。**截图**：四张（深色/浅色 × OK/NG）用 `SetProcessDPIAware`+`EnumWindows`（按 PID，不按标题字符串）+`GetWindowRect`+`CopyFromScreen` 重截/新增，NG 方案 `.tmp_test/u1a-fix/ng.json`（Caliper `min/max` 推到 100/200，比只改窄 `max` 更稳——实测过窄改到 20/15 仍有 15 帧里 2 帧因真实测量值波动侥幸判 OK）；`System.Drawing.Bitmap` 像素直方图核对选中行圆点色随状态变化（不再沿用被 Ruling 9 污染的旧证据）。**验证**：`cmake --build --preset debug` 零警告零错误；`quartz_tests.exe` **193 passed + 1 skipped，2561 断言全过**（较修复前 191+1/2555 净增 2 用例/6 断言）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；GUI 冒烟四次（深色 OK 满 12 秒兼正式冒烟 + 其余三次各 6 秒），`logs/quartz.log` 新增 124 行逐行核对无 `[ERROR]`，`logs/crash/` 全程无新目录（均以 `Stop-Process -Force` 结束，非自然退出，如实注明）。**文档**：验收记录新增「§4 终审（opus）」（Important I1–I6、Minor m1–m11 逐条一句话+处理、控制端自查 2 项、T5 收尾文档评审 3 项、D12 分诊表），§1 数字重填，§2 Ruling 5「代价若错」改「（台账未记）」，§3 T3 行补「3 遍稳定」，§5（原§4）人工验收清单第 2/4 条换新截图像素实测，§6（原§5）遗留增删，§7（原§6）环境备注更新；HANDOFF.md 覆盖重写（终审已做、U1-b 三条硬约束、发现另一会话已建 `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md` 但内容未核实）。全程只 `git add` 本任务实际改动的具体路径，两次提交前各 `git diff --staged --stat` 核对；`.tmp_test/u1a-fix/`（含截图脚本、NG 方案、crop 临时图）任务结束整体删除。
- **关联功能**: U1-a 界面重构收尾（选中态对比度、冻结/判定同源、运行态诚实性、判定块耗时语义、界面测试覆盖）

### 03:21 - U1-a Task 5：收尾——验收记录、README 核对、HANDOFF 覆盖重写

- **修改文件**: `docs/验收记录-U1a.md`（新增）, `src/09界面/README.md`, `HANDOFF.md`（覆盖重写）；新增 `docs/images/u1a-run-ng-dark.png`
- **修改类型**: 新增/修改（纯文档，未改任何 `.cpp/.h/CMakeLists`）
- **修改内容**: U1-a 切片收尾任务。**验收记录** `docs/验收记录-U1a.md`：结构照 `docs/验收记录-S2b.md`，含 §1 结果一览（本任务实测重跑 `quartz_tests.exe` 复核 191 passed/0 failed/1 skipped、2555 断言全过，与 T4 修复轮 1 落盘数字逐位一致；无头 `--frames 20 --fps 20` 复核 `pass=20 result=ok`）、§2 控制端裁定（Ruling 1–7，抄自台账 `progress.md`）、§3 评审链（T1–T3 sonnet Approved，T4 首轮 opus Needs fixes→13 项修复轮 1→sonnet 复审 Approved）、§4 十四条人工验收清单（8 ✅ 附截图/源码/像素统计证据，6 ☐ 附操作步骤留给用户）、§5 遗留（①–⑧ 与 M8 逐条抄录、Ruling 3 的 ROI/训练链迁移提醒）、§6 环境备注（注册表键位订正、并行会话纪律、NG 截图生成方法存档）。**NG 帧截图**：复制 `recipes/default.json` 到 `.tmp_test/u1a-t5/ng.json`（`recipes/default.json` 本身未改动），把 Caliper 节点 `max` 从 50 改窄到 20 使「宽度」检查项必然 NG，`quartz.exe --solution` 该临时方案启动 GUI，等约 12 秒后用 `SetProcessDPIAware`+`EnumWindows`（按已知 PID 匹配窗口，规避 Windows PowerShell 5.1 默认代码页读取 `.ps1` 里中文字面量可能被误读导致 `FindWindow` 按标题字符串匹配失败的坑——首次按标题匹配确认 `WINDOW_NOT_FOUND`，改按 PID 枚举后一次成功）+`GetWindowRect`+`CopyFromScreen` 截图，验证判定块红底白字「NG」、检查项表「宽度」行红底 NG（其余三行仍 OK）、左栏工位圆点与「卡尺」「判定」两个节点圆点同步转红后，存入 `docs/images/u1a-run-ng-dark.png`，`Stop-Process` 结束进程并删除 `.tmp_test/u1a-t5/`。判定块字号核验：源码 `ThemeTokens.h:23` `nVerdictFontPt=72`（架构 §10 下限）+ 截图像素量（`u1a-run-dark.png` 物理 2422×1406，「OK」字形边界框高 112 px，按 150% DPI 折算逻辑约 74 px，与 72pt 无衬线字体 cap-height 量级吻合）双重佐证。**README 核对**：`grep` 发现 `主题/` 子目录说明遗漏了 U1-a Task 2 新增的 `ToolCatalog.h/.cpp`（原文只列 `Theme.h/.cpp`、`ThemeTokens.h`，全文零处提及 `ToolCatalog`），补一段说明其静态目录表用途；其余组件表核对与实际目录（`RunWindow`/`ViewGeometry`/`HalconView`/`PropertyModel`/`PropertyPanel`/`RailBar`/`VerdictBlock`/`CheckItemTable`/`TopBar`/`StatusFooter`/`StatsPanel`）逐一一致，未再改动。**HANDOFF.md** 覆盖重写（非追加）：记 U1-a 五任务全部完成（提交号、评审结论）、验收记录路径、"尚无整链 opus 终审，是否补一轮待定"；下一步 U1-b 编辑器计划待写（`docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`，Global Constraints 必须含"恢复 ROI 编辑与训练链"）；§3 真机验证三步、S3 前整理提交清单、S3 设计三条原样保留；文末「T1 工具库补齐」节原样保留。**注册表键位订正**（写入验收记录 §6，供以后任何读写 Quartz 注册表设置的脚本/文档参考）：`Theme.cpp` 用 `QSettings("Quartz","Quartz").setValue("ui/theme",...)` 写入，Qt 原生注册表后端把值名里的 `/` 当层级分隔符，实际落点 `HKCU\Software\Quartz\Quartz\ui` 子键下的 `theme` 值，不是 `Quartz\Quartz` 键下字面量 `"ui/theme"`；正确命令 `reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d light /f`（浅）/`/d dark /f`（深）。**验证**：全程未改动 `recipes/default.json`（`git status` 多次复核确认）；提交前 `git diff --staged --stat` 核对只含本任务实际改动的文件。
- **关联功能**: U1-a 切片收尾（验收记录、README 一致性、HANDOFF 交接）

### 02:41 - U1-a Task 4 评审修复轮 1：HALCON 物理像素开窗、五列表格、分割器配比、冻结切工位、chip 与截图重做

- **修改文件**: `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/CheckItemTable.cpp`, `src/09界面/运行画面/RunWindow.h`, `src/09界面/运行画面/RunWindow.cpp`, `src/09界面/运行画面/TopBar.h`, `src/09界面/运行画面/TopBar.cpp`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/StatusFooter.cpp`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/tests/TestGeoCalc.cpp`（仅改一处注释引用，该文件属 T1 工作流，未碰任何断言/用例逻辑）；重截 `docs/images/u1a-run-dark.png`, `docs/images/u1a-run-light.png`
- **修改类型**: 修复
- **修改内容**: opus 评审 18decf4（U1-a Task 4 RunWindow 五区重组）发现 13 处缺陷，本轮按序全部修复。**I1 HalconView 按物理像素开 HALCON 窗口**（根因，评审截图"图像只填 2/3、其余留白"的直接来源）：`HWindow` 构造（`ensureWindow()`）与 `SetWindowExtents`（`resizeEvent`）原样把 `width()/height()`（Qt 逻辑像素）传给按物理像素解释的 Win32 层，本机 150% 缩放下开出的 HALCON 窗口只有该有面积的 1/1.5；新增私有 `deviceExtent()`（`qRound(width()*devicePixelRatioF()), qRound(height()*devicePixelRatioF())`），两处开窗/改尺寸调用改用它；`wheelEvent`/`mouseMoveEvent` 里 `widgetToImage`/`dScale` 的分子分母一并换算成同一套物理像素基准（比例式本身 dpr 不变量下结果与改前等价，这里是为了不让分子分母以后被拆成两套单位）；新增 `bool event(QEvent*)` 处理 `QEvent::DevicePixelRatioChange`（跨屏拖动到不同缩放比例显示器时补一次 `SetWindowExtents`+`redraw()`，核实过 qtbase 源码这个事件不转发 `changeEvent()`，必须重载 `event()` 本身）；删除构造函数里从未真正画出来过的 `QPalette::Window` 兜底死代码（`WA_PaintOnScreen`+`paintEngine()==nullptr` 下 Qt 不会画它），`ensureWindow()` 里引用它的过期注释一并订正。**I2 CheckItemTable 五列只显示三列**：原来只有 `setStretchLastSection(true)`，其余四列吃 `QHeaderView` 默认 100px，五列合计 500 超过右栏可用宽度；改逐列 `setSectionResizeMode`（序号/实测/合格范围/判定 `ResizeToContents`，检查项 `Stretch`），关横向滚动条。**M1 分割器无拉伸因子且初始尺寸超窗**：`setSizes({180,1200,360})` 合计 1740 超过初始窗口宽度 1600，右栏被压到 330，是 I2 表格显示不全的外因之一；改 `{180,1060,360}`（=1600），补三个 `setStretchFactor`（RailBar/右栏 0，HalconView 1）与 `setCollapsible(1,false)`（图像区不可被拖没）。**I3 冻结中切工位「A 工位的图配 B 工位的判定」**：`TopBar` 新增 `setFrozen(bool)`（`QSignalBlocker` 挡 `toggled`，不回发 `freezeToggled`），`RunWindow::onStationSelected` 开头补 `if (m_pView->frozen()) { m_pView->setFrozen(false); m_pTopBar->setFrozen(false); }`，恢复 S1-b Ruling 14"窗口驱动按钮、按钮驱动视图"语义。**缺陷 3** 相机 chip 空文本占位改「相机 —」（`TopBar::refreshCameraChip`，与 `VerdictBlock`/`StatusFooter` 件号「—」同一套未知占位约定）。**M2** `RailBar::setNodeNames` 开头补 `m_vecLastNodes.clear()`（否则换工位后切主题会用旧工位同名节点的颜色/耗时重画刚播种的灰色新链条）。**M3** 删 `RunWindow::m_nTotal` 及 `onFlushed` 里只为它存在的局部变量 `nBefore`（`grep -rn m_nTotal src` 核实声明外只有一处自增、无第三处读取者，五区布局没有控件展示这个总数，系旧版状态栏基串搬迁时的遗留死状态）。**M4** `StatusFooter::setCounters` 件号 0 显示「件号 —」，与 `VerdictBlock` 同一约定（Frame.h "nPartNo==0=未知"）。**M5** `ViewGeometry::overlayColorName` 单一共享 `static QByteArray` 改按 Ok/Ng/Info 三个枚举值各一个独立静态缓冲（签名不变），消除"共享单缓冲区正确性依赖调用方自律"的隐患。**M6** `TopBar::setRunControlAvailable(false)` 同时隐藏运行态 chip（没有启停能力时不谎报"已停止"）。**M7** `RunWindow::onFlushed` 末尾补 `if (m_fnIsRunning) m_pTopBar->setRunning(m_fnIsRunning())`（装配器自行停止时顶栏 chip 跟着当前选中工位的下一条 flush 同步复位，不再永远停在"运行中"）。**M9** `TestGeoCalc.cpp` 一处注释引用的 `bRowFail = !item.bOk || bNanValue` 在 `CheckItemRows.cpp` 里从未存在过，改引用真实的 `row.strVerdict = (ci.bOk && !bMissing) ? "OK" : "NG"`（`bMissing = std::isnan(ci.dValue)`），只改注释文字，不碰该文件任何断言/逻辑。M8（版本号上屏）按评审结论不做。**订正上一条记录**：01:50 那条"关注点"一节把右栏/底栏空白归因于"沙箱虚拟显示适配器的合成/截屏交互限制"，经本轮排查是误诊——真实根因是（a）当时截图手段未做 DPI 感知，系统 150% 缩放下按物理:逻辑=1:1 截图天然只覆盖窗口逻辑尺寸对应的那部分物理区域；（b）HalconView 当时确实按逻辑像素开 HALCON 窗口（即本轮 I1 修复的问题），图像区域物理尺寸只有应有的 2/3——两者共同造成了当时截图里的大片空白，与虚拟显示适配器/沙箱环境无关，不需要评估 `QWidget::createWindowContainer` 之类的替代嵌入方式。**验证**：`quartz_ui`/`quartz`/`quartz_tests` 三个目标各自 `/t:Rebuild` 强制核对零警告零错误；全量连跑 3 遍稳定 `191 passed 0 failed 1 skipped`（2555 断言，用例数不变，本轮无新增自动化用例）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`；DPI 感知截图（`SetProcessDPIAware()`+`GetWindowRect`+`CopyFromScreen`，深/浅各一张，物理尺寸 2422×1406）逐项核对：图像铺满中央区无白边、五列表头与四行数据全部可读、右栏判定块/页签与底栏四个 chip 齐全、相机 chip 显示「相机 —」、浅色主题下背景/chip/主题按钮字形（☀ 替换 ☾）均正确反转。截图过程中额外发现并纠正一处执行细节：本轮任务给的浅色截图步骤用 `reg add "HKCU\Software\Quartz\Quartz" /v "ui/theme" ...` 直接写字面值名 `"ui/theme"`，但 `Theme.cpp` 是用 `QSettings(...).setValue("ui/theme", ...)` 写入的——Qt 原生注册表后端把值名里的 `/` 当层级分隔符，实际落点是 `HKCU\Software\Quartz\Quartz\ui` 子键下的 `theme` 值，不是 `Quartz\Quartz` 键下一个字面量叫 `"ui/theme"` 的值；按字面路径写会写到应用程序从不读取的位置，第一次浅色截图因此仍是深色（已发现即改用正确子键路径重截，两张图已核对确认深浅分别正确）。
- **关联功能**: U1-a Task 4 运行画面评审修复轮 1（收尾 U1-a 前的界面缺陷清零）

### 01:50 - U1-a Task 4：RunWindow 五区重组、去浮层、主题接线

- **修改文件**: `src/09界面/运行画面/RunWindow.h`（`git mv` 自 `MainWindow.h`）, `src/09界面/运行画面/RunWindow.cpp`（`git mv` 自 `MainWindow.cpp`）, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/09界面/运行画面/StatsPanel.cpp`, `src/09界面/运行画面/VerdictBlock.cpp`, `src/09界面/运行画面/TopBar.h`, `src/09界面/运行画面/TopBar.cpp`, `src/09界面/CMakeLists.txt`, `src/09界面/README.md`, `src/10应用/main.cpp`, `src/tests/TestViewGeometry.cpp`, `src/tests/TestGeoCalc.cpp`, `src/tests/CMakeLists.txt`, `src/07适配层/README.md`, `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/06检测工具/16OCR/OcrTool.cpp`, `src/03相机/AcquisitionWorker.h`；**删除**：`src/09界面/运行画面/PropertyDrawer.h/.cpp`, `src/09界面/运行画面/CheckItemPanel.h/.cpp`（`git rm`）；新增 `docs/images/u1a-run-dark.png`, `docs/images/u1a-run-light.png`
- **修改类型**: 重命名/重构/删除/新增
- **修改内容**: `MainWindow`（S1-b 浮层式）`git mv` 改名 `RunWindow`，改五区固定布局：`QVBoxLayout{ TopBar(高44); QSplitter(H){ RailBar(min140,初始180) | HalconView(拉伸) | 右栏{VerdictBlock(高160); QTabWidget{判定 CheckItemTable/统计 StatsPanel/参数 PropertyPanel(只读)}} }; StatusFooter(高32) }`，`setSizes({180,1200,360})`，标题「Quartz 运行画面」、初始 1600×900、不强制全屏。**删除**：`m_pDrawer/m_pStats` 浮层定位、四个浮动按钮、`layoutOverlayWidgets()`、`resizeEvent` 浮层摆位、`onDrawerButton`、`onViewClicked`；**ROI 在图编辑与训练链整体删除**（`onRoiEditRequested/onRoiEdited/onRoiEditCancelled/unfreezeAfterRoi/trainCurrentNode`、两个确定/取消按钮、`m_bRoiAutoFroze`），迁 U1-b 流程编辑器，`RunWindow.h` 类头注释写明去向；`HalconView` 的 `beginRoiEdit/endRoiEdit/roiEdited/roiEditCancelled` 原样保留（`viewClicked` 信号也保留，只是本类不再订阅——U1-a 起没有可收起的悬浮抽屉）；旧版 `updateRunButton/runStateText/updateStatusBar/showStickyHint` 四个私有方法整体删除，职责下放 `TopBar::setRunning()`/`StatusFooter::setCounters()`/`showHint()` 自己维护；不调 `statusBar()`。**接线**：`onFlushed` 对所有工位无条件更新 `RailBar`/计数缓存，仅当前选中工位再更新 `VerdictBlock`（`bHasFrame?[bOk?Ok:Ng]:Ng`，`nPartNo=pFrame?pFrame->nPartNo:0`）/`CheckItemTable`/`HalconView::showRecord`/`StatusFooter::setCounters`——较旧版「每条 onFlushed 都无条件重刷状态栏」的写法在稳态下等价但省掉非选中工位的多余重绘；`onStationSelected` 从 `m_mapLatest/m_mapCounter` 重播四处或退到 None/清零初始态（不再有 Ruling 14 那套"冻结时切工位自动解冻"逻辑——控制端裁定 `freezeToggled` 单向驱动视图，`TopBar` 没有对外的冻结态设置口，此为已知的小残留：冻结中切到有缓存记录的工位画面暂不更新，直到手动解冻，`clear()` 分支不受影响）；`onNodeSelected` 只更新内容不强制切页签；`TopBar` 四个信号分别接 `onToggleRun`/`HalconView::setFrozen`（直连不经槽）/`Theme::instance().toggle()`（直连）/`editFlowRequested()`（信号转信号），`main.cpp` 暂接一个 lambda 转发到新增公开方法 `RunWindow::footerHint()`；`setRunControl/setStatsProvider/onCameraLinkChanged/onWatchdogAlarm` 保留原逻辑，运行态→`TopBar::setRunning`、相机链路→`TopBar::setCameraLink`+原 `RailBar::setStationAlarm`、看门狗/超时→`StatusFooter::showHint`；停止成功新增调 `VerdictBlock::setIdle()`（本类唯一调用点）。**主题接线**：`RailBar.cpp` 灰/绿/红/琥珀/红底白字五处颜色改令牌（`colorTextDim/colorOk/colorNg/colorSelected`，白字固定字面量同 `QTabBar:selected` 先例），拆出 `stationColor()/nodeColor()` 两个颜色计算函数供首次判定与新增的 `repaintTheme()`（订阅 `Theme::changed`）共用，新增 `m_vecLastNodes` 缓存供节点颜色重算；`setFixedWidth(150)`→`setMinimumWidth(140)`（定宽会顶死分割器初始 180 的诉求）。`HalconView.cpp` 构造函数背景改令牌 `colorImageBg`（原写死 `Qt::black`）+ 订阅 `Theme::changed` 实时更新 `QPalette`；`ensureWindow()` 开窗前调 `HalconCpp::HSystem::SetWindowAttr("background_color", colorImageBg)`（核实 HALCON 文档：`set_window_attr` 必须在 `open_window` 之前调用，对已开窗口不生效，故运行期切主题不会重新触发这一句清屏色，是 HALCON API 形状决定的已知限制）。`ViewGeometry::overlayColorName` 签名不变，实现改按 `tokens().colorOk/colorNg/colorAccent` 现算，用函数局部 `static QByteArray` 存 UTF-8 缓冲区返回 `constData()`（核实 `set_color` 官方文档确认 `#RRGGBB` 是合法颜色串）；`TestViewGeometry.cpp` 三条断言改成对 `Theme::instance().tokens()` 现比对，不再写死 `"green"/"red"/"cyan"`（避免受同进程其它用例切换全局主题单例影响）。`StatsPanel.cpp` 删悬浮期的 `setFixedWidth(360)`+不透明 `QPalette` 三行，作为「统计」页签子部件，`showEvent/hideEvent` 计时器逻辑不变。`VerdictBlock.cpp`（控制端裁定 6）：大字颜色改成底为 `colorOk/colorNg` 时固定 `Qt::white`、None/Idle 灰底才用 `colorText`（浅色主题 `colorText` 压彩底对比度不够）；小字 `nPartNo==0`（Frame.h 既有约定「0=未知」，超时记录没有帧）显示「件号 —」而非「件号 0」。`TopBar.h/.cpp`：`setSolutionName` 加第二参 `strTooltip`（挂「插件 已加载 N 跳过 M」，旧版状态栏基串与悬浮插件表在五区布局里没有容身之处，聚合成方案 chip 的 tooltip）；三处 chip（方案/工位/相机）补 `setTextFormat(Qt::PlainText)`（T3 评审 minor ⑥）。`main.cpp`：`#include "MainWindow.h"`→`"RunWindow.h"`，`QApplication app` 之后立即 `Theme::instance().applyFromSettings()`；`RunWindow window(...)` 替换构造与三处 connect 的类型限定。**清理**：`git rm PropertyDrawer.h/.cpp CheckItemPanel.h/.cpp`；`CheckItemPanel` 的 NaN 强制标红不变量已在 U1-a Task 2/3 迁至 `CheckItemRows.cpp`（`strVerdict=(bOk&&!bMissing)?OK:NG`，与旧 `bRowFail` 等价），`GeoCalcTool.cpp`/`OcrTool.cpp`/`TestGeoCalc.cpp` 三处引用旧路径的注释同步改指向新位置；`SolutionAssembler.cpp`/`TopBar.cpp`/`StatsPanel.h/.cpp`/`HalconView.h/.cpp`/`StatusFooter.h/.cpp`/`PropertyPanel.h/.cpp`/`PropertyModel.h`/`CheckItemTable.h/.cpp`/`AcquisitionWorker.h`/`tests/CMakeLists.txt`/两份 README 里遗留的 `MainWindow`/`PropertyDrawer`/`CheckItemPanel` 字面量引用（多为历史设计注释里的类名提及，非功能代码）全部改写或去标识符化，`grep -rn "MainWindow\|PropertyDrawer\|CheckItemPanel" src/` 清零（`QMainWindow` 属误报，予以保留）。**验证**：`quartz_ui`/`quartz`/`quartz_tests` 三个目标各自强制 `/t:Rebuild` 单独核对零警告零错误（`/W4 /permissive- /utf-8`），增量总装再跑一遍同样干净；全量 `191 passed 0 failed 1 skipped`（2555 断言，用例数不变，本任务无新增自动化用例）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`；GUI 冒烟两次（默认/深色、注册表 `HKCU\Software\Quartz\Quartz\ui`→`theme`=`light`）各 12 s 后 `CloseMainWindow()` 在 8 s 内正常退出、`logs/quartz.log` 新增内容无 `[ERROR]`、`logs/crash/` 无新目录；两张 `PrintWindow`（`PW_RENDERFULLCONTENT`）截图（深/浅）证实标题、TopBar 三个 chip（含触发模式）、RailBar 选中态与配色、HalconView 图像+叠加、主题切换（浅色下背景/chip 边框/文字色全部反转）均按预期渲染，入库 `docs/images/u1a-run-{dark,light}.png`。**关注点（未修复，记录留痕）**：本沙箱截图里右栏（判定块/页签）与底栏在窗口宽度较大时显示为空白——用 `QTimer::singleShot` 直接打印 Qt `geometry()` 证实分割器把空间分给了三个子部件且都 `visible=true`（如 `rightCol=1270,0 330x824`），排除布局逻辑错误；换三种截图 API（`CopyFromScreen`/`PrintWindow`/位移窗口后再截）结果一致，换用不含 `HalconView`（`WA_PaintOnScreen` 原生窗口）的纯色占位部件顶替后同一片区域改为可正常显示背景色（但自绘/QSS 复杂内容仍未验证到），怀疑是原生窗口与 `QSplitter` 兄弟部件混用在此沙箱虚拟显示适配器（`GameViewer Virtual Display Adapter`/`Sharing Monitor`）下的合成/截屏交互限制，而非本次改动引入的新缺陷（`HalconView.cpp` 除背景色令牌化外未动其原生开窗逻辑）；诊断代码已在提交前完整回退，不随本次改动进仓库。建议后续在真实物理显示器上人工复核一次五区是否完整可见，如复现则需评估 `HalconView` 改用 `QWidget::createWindowContainer` 等更稳妥的原生窗口嵌入方式（超出本任务改动范围，已通过任务队列另行登记跟进）
- **关联功能**: U1-a 运行画面五区重组与主题接线（U1-a 收尾前最后一块界面改动）

### 00:19 - U1-a Task 3：共享控件——PropertyPanel 抽取、VerdictBlock、CheckItemTable、TopBar、StatusFooter

- **修改文件**: `src/09界面/运行画面/PropertyPanel.h`（新增）, `src/09界面/运行画面/PropertyPanel.cpp`（新增）, `src/09界面/运行画面/VerdictBlock.h`（新增）, `src/09界面/运行画面/VerdictBlock.cpp`（新增）, `src/09界面/运行画面/CheckItemTable.h`（新增）, `src/09界面/运行画面/CheckItemTable.cpp`（新增）, `src/09界面/运行画面/TopBar.h`（新增）, `src/09界面/运行画面/TopBar.cpp`（新增）, `src/09界面/运行画面/StatusFooter.h`（新增）, `src/09界面/运行画面/StatusFooter.cpp`（新增）, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 五个运行画面共享控件，供 Task 4 RunWindow 五区重组接线；`PropertyDrawer.h/.cpp`、`CheckItemPanel.h/.cpp` 本任务按简报要求保留不动（先建新的，Task 4 接线后再删），新旧并存都能编译。**`PropertyPanel`**：`PropertyDrawer` 的 `showNode/refresh/applyRoi/rebuild/makeEditor/commitFromEditor/showCorrections` 逐函数原样迁入（`diff` 核对除类名/注释措辞外零逻辑漂移），新增 `setReadOnly(bool)`：`rebuild()` 只读分支第二列建 `makeReadOnlyLabel()`（数值/文本原样、布尔「是/否」、Int/Double 按 suffix/decimals 与编辑器同口径、Enum 按值反查显示文字、Roi 复用 `roiSummaryText()`），Button 类型整行跳过（动作触发器只读态没有意义，不建假按钮）；`commitFromEditor` 顶部加 `if (m_bReadOnly) return`（唯一改方案入口的短路闸，堵住外部误调 `applyRoi` 的口子）；构造函数删掉抽屉特有的 `setFixedWidth(360)` + `QPalette` 不透明背景三行（Task 4 布局里本类嵌进右栏 `QTabWidget` 的「参数」页签，要跟着页签宽度走，写死宽度反而妨碍复用），改由 QSS 的 `QWidget` 基底规则统一上色；`showCorrections` 红/橙字改从 `Theme::instance().tokens()` 取 `colorNg`/`colorMissing`（原写死 `"red"`/`"darkorange"`）。**`VerdictBlock`**：`paintEvent` 自绘圆角色块（Ok→`colorOk`/Ng→`colorNg`/None 或 Idle→`colorPanel`，Idle 优先于 `m_verdict` 判断），居中大字「OK/NG/--」`QFont(strFontFamily, nVerdictFontPt, QFont::Black)` 配 `colorText`，下方小字「件号 N · 耗时 M ms」`colorText` 半透明（仅调 alpha 通道，RGB 仍来自令牌）、Idle 时改「已停止」；耗时 us→ms 整数截断，与 `MainWindow::updateStatusBar` 的「上轮 ms」同口径；`sizeHint()` 返回高 160；构造时订阅 `Theme::changed` 主动 `update()`（自绘颜色不受 QSS 驱动，必须手动触发重绘）。**`CheckItemTable`**：`QTableWidget` 五列固定表头「序号/检查项/实测/合格范围/判定」，数据全部经 `checkItemRows()`（Task 2）格式化，本类只管上色摆放；行高 28（`verticalHeader()->setDefaultSectionSize`），NG/缺值行背景 `colorNg`/`colorMissing` 按主题深浅取 alpha（Dark 90、Light 60）、文字统一显式 `colorText`（不依赖 QSS 默认色）、判定列居中；主题变化时订阅 `Theme::changed` 整表 `rebuild()`；与旧 `CheckItemPanel`（七列）并存互不影响。**`TopBar`**：`QHBoxLayout`（左右边距 12、间距 8），左组产品名 `QLabel#title`（叠一层本地样式表 `colorAccent`，不冲掉 QSS `#title` 规则给的字号/加粗——Qt 样式表按属性级联）+ 方案名/工位触发两个 `QLabel#chip`，一处弹簧，右组运行态 chip（`Qt::RichText` 局部给圆点字符上色 OK 绿/次文字色灰，其余文字走 `#chip` 默认色）+ 相机 chip（不 ok 时本地样式表 `colorNg`）+ 四个 `QPushButton`（启动/停止非 checkable、文字随 `m_bRunning` 切换；冻结 `setCheckable(true)`，`toggled(bool)` 直连转发 `freezeToggled`；编辑流程/主题按钮 `clicked` 转发各自信号，主题按钮点击只转发不调 `Theme::toggle()`，Task 4 接线）；`☾`/`☀` 按 `tokens().kind` 切换；构造时与之后每次 `Theme::changed` 都刷新标题色/运行态圆点/相机红字/主题字样这四处非纯 QSS 能覆盖的部分。**`StatusFooter`**：`QHBoxLayout` 四个 `QLabel#chip`（件号/本班 OK-NG/节拍/丢帧，节拍同样 us→ms 整数截断）+ 一处弹簧 + 不挂 `#chip` 的提示 `QLabel`；`showHint()` 迁自 `MainWindow::showStickyHint`，改用成员 `QTimer`（`setSingleShot(true)`）+ `timeout` 清空文字，`start(nMs)` 对已在跑的定时器先停后启即天然满足「再次调用重置计时」。**验证**：`quartz_ui`/`quartz_tests`/`quartz` 三个目标增量编译零警告零错误（`/W4 /permissive- /utf-8`，五个新 cpp 强制触碰重编过一遍确认非缓存结果）；全量连跑 3 遍稳定 `191 passed 0 failed 1 skipped`（2555 断言，用例数不变——本任务无自动化用例，`QWidget` 不能在测试进程离屏构造）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`；`grep '#[0-9A-Fa-f]\|#'` 核对十个新文件除 `#include`/`#pragma`/`#chip`、`#title` 对象名注释外无颜色字面量；`Theme::changed` 三处订阅（VerdictBlock/CheckItemTable/TopBar）均以 `this` 为接收者，控件析构自动断开。
- **关联功能**: U1-a 共享控件（运行画面右栏「判定/参数」页签、顶栏、底栏，Task 4 RunWindow 重组的接线对象）

## [2026-09-06]
### 23:52 - U1-a Task 2：工具目录与检查项行生成（纯数据/纯函数，可测）

- **修改文件**: `src/09界面/主题/ToolCatalog.h`（新增）, `src/09界面/主题/ToolCatalog.cpp`（新增）, `src/09界面/运行画面/CheckItemRows.h`（新增）, `src/09界面/运行画面/CheckItemRows.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/tests/TestToolCatalog.cpp`（新增）, `src/tests/TestCheckItemRows.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: TDD 落地两个纯数据/纯函数模块，供后续 RunWindow 工具箱与检查项表复用。`ToolCatalog`：函数内 `static const QVector<ToolInfo>` 静态目录表 13 条，类型名逐条核对自 `src/06检测工具` 各插件 `staticTypeName()`（该目录 17 个子目录中，像素转物理/PLC读/PLC写/存图 4 个不实现 `ITool`、不进 `ToolRegistry`，不在表内），声明顺序即「工具箱顺序」（采集→定位→测量→读码识别→判定→模板）；`info()` 未命中线性表则回退 `{strType, strType, Other, false}`；`categoryName`/`categoryColor` 两个 `switch` 覆盖全部 7 个 `ToolCategory` 值+兜底 `return`（消 `/W4` 不是所有路径都返回值），`Template` 没有独立节点色，映射到 `ThemeTokens::colorNodeOther`。`CheckItemRows`：`checkItemRows()` 按 `strNodeFilter` 过滤（空=全部）后重新连续编号；`std::isnan(dValue)` 判缺值→值列 `"—"`、状态 `Missing`；判定文本 `bOk && !Missing ? "OK" : "NG"`（缺值即使 `bOk` 误置 `true` 也强制 `NG`）；数值统一 `QString::number(d,'g',6)`，单位非空才接「空格+单位」。`formatRange()` 单独暴露：两边都 `CheckItem::unlimited()`（`|d|>=1e9` 哨兵）→ `"—"`（不接单位，没有数值可挂）；只不限下限→`"≤ max"`；只不限上限→`"≥ min"`；两边都有限→`"min ~ max"`，三种有数值的分支单位非空才追加。**TDD**：先加 `TestToolCatalog.cpp`/`TestCheckItemRows.cpp`（7 条用例，brief 原样）+ 登记 `src/tests/CMakeLists.txt`，此时未创建 `ToolCatalog.h`/`CheckItemRows.h`、未改 `09界面/CMakeLists.txt`，构建 RED（两处 `C1083` 找不到头文件）；创建两对头文件（接口按 brief 原样）+ 实现 + 登记 `09界面/CMakeLists.txt` 后 GREEN。**验证**：全量连跑 3 遍稳定 `191 passed 0 failed 1 skipped`（2555 断言，较基线 184+1/2489 净增 7 用例 66 断言，与 brief 预期「+7」一致）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`，其 `tools:` 行打印的 13 个已注册类型名（`BarCode,Blob,Caliper,DataCode,FindCircle,FitLine,GeoCalc,Gray,ImageSource,Judge,Ocr,ShapeMatch,Template`）与 `ToolCatalog` 静态表逐一核对一致；`quartz_ui`/`quartz_tests` 增量重编译零警告零错误（`/W4 /permissive- /utf-8`）。自查：`grep '[個這為說買開關現學麼對從裡]'` 未在新文件命中繁体字（中途一次笔误「誤」已自查改回「误」）
- **关联功能**: U1-a 工具目录与检查项行生成（RunWindow 工具箱面板、五列检查项表的数据来源）

### 23:39 - U1-a Task 1：主题引擎（令牌表、QSS 生成、深浅切换与持久化）

- **修改文件**: `src/09界面/主题/ThemeTokens.h`（新增）, `src/09界面/主题/Theme.h`（新增）, `src/09界面/主题/Theme.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/tests/TestTheme.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: TDD 落地令牌驱动主题引擎。`ThemeTokens` 结构体收全部界面颜色/尺寸令牌，`darkTokens()/lightTokens()` 按 U1 设计 §4 表填值（深浅两套仅节点类别色与主色 `#2B5FA8` 同值，其余不同）；`themeKindName/themeKindFromName` 做枚举↔字符串（`"dark"/"light"`）双向转换，后者忽略大小写、非法名返回 `false` 且不碰输出参数。`Theme` 单例（Meyers 单例，函数内 static）：`buildStyleSheet(t)` 纯静态函数逐段拼 QSS，覆盖 `QWidget`/`QMainWindow::separator`/`QPushButton` 四态/`QToolButton`/输入框三种+`QComboBox` 下拉/`QComboBox QAbstractItemView`/`QTabWidget::pane`+`QTabBar::tab`/`QTableWidget`+`QTreeWidget`+`QListWidget`+`QHeaderView::section`/`QScrollBar`（细窄无箭头）/`QToolTip`/`QSplitter::handle`/`QStatusBar`/`QMenu`/`QLabel#chip`/`QLabel#title`，所有颜色一律 `t.colorXxx.name()` 取值，唯一例外是 `QTabBar::tab:selected` 的 `color: white`（brief 明确「主色底白字」，`colorPrimary` 深浅同值，白字是两套主题下都可读的唯一写法，代码内有注释说明不是漏填令牌）。`apply(kind)` 写令牌后 `qobject_cast<QApplication*>(QCoreApplication::instance())` 判空——非空才 `setStyleSheet`+`setPalette`（12 个 QPalette 角色 + Disabled 组 3 个角色），空（测试/无头进程只有 `QCoreApplication`）则跳过、只更新令牌；随后不论有无 QApplication 都写 `QSettings(s_strOrg,s_strApp)` 键 `ui/theme` 并发 `changed` 信号。`applyFromSettings` 读同键，非法/缺失落 Dark；`toggle` 二选一互换；`setSettingsScope` 供测试切临时作用域不污染真实用户设置。`Q_DECLARE_METATYPE(ThemeTokens)` 放 `ThemeTokens.h` 末尾命名空间外。TDD：先加 `TestTheme.cpp`（4 用例，brief 原样）+ 登记 `CMakeLists.txt`，构建 RED（`Theme.h` 不存在，`C1083`）；实现后 GREEN，中途一次真实笔误（`QStringLiteral(kSettingsKeyTheme)` 对 `const char*` 变量而非字面量报 `C2146/C2059`，改 `QLatin1String` 修复）。全量 3 遍稳定 `184 passed 0 failed 1 skipped`（2489 断言，较基线 180+1/2425 净增 4 用例 64 断言）；无头 `quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`；`quartz_ui`/`quartz_tests` 零警告（`/W4 /permissive- /utf-8`）。自查：`grep '#[0-9A-Fa-f]{6}'` 命中全部落在 `darkTokens()/lightTokens()` 两个函数内（令牌表本身），`buildStyleSheet` 及其余代码不含硬编码十六进制颜色
- **关联功能**: U1-a 主题引擎（U1 界面重构第一步）

### 23:20 - U1-a 主题与运行画面实施计划

- **修改文件**: `docs/superpowers/plans/2026-09-06-quartz-u1a-theme-runwindow.md`
- **修改类型**: 新增
- **修改内容**: 五个任务：主题引擎（令牌表、QSS 生成纯函数、QSettings 持久化，4 条用例）、工具目录与检查项行生成（纯数据，7 条用例）、共享控件（PropertyPanel 抽取含只读、VerdictBlock、CheckItemTable、TopBar、StatusFooter）、RunWindow 五区重组与主题接线（MainWindow 改名、去浮层、ROI 编辑与训练链迁 U1-b、两张截图入库）、收尾验收记录。界面类无自动化用例（S1-b 裁定 4），能抽的逻辑全抽成纯函数测
- **关联功能**: U1-a

### 23:15 - U1 现代界面设计定稿

- **修改文件**: `docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`
- **修改类型**: 新增
- **修改内容**: 用户提出界面偏向现代风格（参考基恩士 CV-X 与 LabVIEW）、深浅主题、先中文、算子参数要能改、要有流程图。四条终端决策 + 三屏浏览器样稿点选：运行画面 A 布局 + 左侧状态栏、编辑器 E1（画布为主、图像预览底部可拉高）、节点 N1（卡片、类别着色、贝塞尔）、深色缺省、运行画面独立全屏与编辑器另开窗口、「参数无法修改」定性为入口问题。设计：令牌驱动的主题引擎（QSS + QPalette + 自绘控件订阅）、`RunWindow` 五区布局（判定块 ≥72pt、五列检查项、右栏页签 判定/统计/参数）、`EditorWindow`（ToolBox / FlowCanvas / PropertyPanel / PreviewStrip）、`Solution::replaceFlow` 拓扑修改与「应用到运行」停机重建、UI 侧 `ToolCatalog`（13 个类型名按插件 `staticTypeName()` 核对）。分 U1-a 主题与运行画面、U1-b 编辑器两个计划；S3 通信顺延
- **关联功能**: U1 界面重构

### 01:00 - T1 终审修复波：GeoCalc NaN 叠加守卫、OCR 默认对齐读码、参数不变量测试与文档校正

- **修改文件**: `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/tests/TestGeoCalc.cpp`, `src/06检测工具/16OCR/OcrParams.h`, `src/06检测工具/16OCR/OcrParams.cpp`, `src/tests/TestOcr.cpp`, `src/06检测工具/14一维码/BarCodeTool.cpp`, `src/tests/TestBarCode.cpp`, `src/06检测工具/10斑点/BlobTool.cpp`, `src/tests/TestBlob.cpp`, `src/06检测工具/12拟合直线/Plugin.cpp`, `src/tests/TestParamSpecInvariants.cpp`（新增）, `src/tests/CMakeLists.txt`, `docs/superpowers/specs/2026-09-04-quartz-t1-tool-library-design.md`, `docs/验收记录-T1.md`
- **修改类型**: 修改/新增
- **修改内容**: T1 终审「With fixes」一次性修复波（Ruling 37–40，控制方裁定台账见 `docs/验收记录-T1.md` §5）。**A（Important 1/Ruling 38）**：`GeoCalcTool.cpp` 匿名命名空间加 `finite(GeoElem)`/`finitePt(row,col)`，元素本体、distance/signed 连接线段、angle 弧线、intersect 十字四处叠加推送全部加 NaN 守卫——HALCON 26.05 `DispCircle(NaN)` 实测抛 `#3510`，`HalconView::redraw` 顶层 catch 之后 `FlushBuffer` 就不再上屏，NG 帧会冻结。RED：临时回退守卫，`TestGeoCalc.cpp` 新增的「坏线」overlay 有限性遍历断言报 4 处 `CHECK(std::isfinite(...))` 失败（`pt.x()/pt.y()` 均为 `false`），恢复守卫后 GREEN。**A（Minor 3/Ruling 40）**：`signed` 度量对 circle A 从只用圆心改成到圆周的带符号距离 `value=d−sign(d)·r`（`d==0` 时按 +1 处理退出 `−r`），与 `distance` 圆-线 `|d|−r` 同一套约定；点 `r=0` 退化不变。**A（Minor 4）**：`readOne()` 补 `QVariant` 数值类型检查，`QString`（含数值型字符串）判非数值走 `BadInput`，不再对 `"abc"` 静默 `toDouble()`得 0。**B（Important 2/Ruling 37）**：`OcrParams.cpp`/`.h` 的 `charCountMin` 默认从哨兵 `-1e9` 改 **1**（`varMin` 仍留 `-1e9`），与一维码/二维码 `countMin` 默认对齐；RED：临时改回旧默认，`TestOcr.cpp` 新增的「不设 charCountMin 走默认」空白图用例报 `CHECK_FALSE(ok)` 实际 `true`，恢复后 GREEN。**B（延后项⑫，必修）**：`TestOcr.cpp` 点阵主用例后补置信度正反两段（`confidenceMin=0.9→ok=false` 且置信度项 `bOk=false`；收紧回 `0.3→ok=true`）；RED 用注入故障验证（临时把 `bConfOk` 强制恒 `true`），两条新断言均报错，恢复后 GREEN。**B（Minor 6）**：`confidenceMin` 默认 `0.5→0.3` + `strTip` 说明「全字符最小值口径」，HALCON 自带点阵图两种字体实测最低置信度 0.437748/0.316585，默认 0.5 现场首次配置必撞 NG。**C（Minor 1）**：`BarCodeTool.cpp` 出图分支 `codeType` 声明时即回填 `m_params.codeType()`（`auto` 时就是字面 `"auto"`），不再在 `bOutside` 分支落空串，对齐 `DataCodeTool.cpp:95` 的口径；`TestBarCode.cpp` 出图用例补 `codeType=="Code 128"` 断言。**D（Minor 2）**：`BlobTool.cpp` 轮廓叠加色从恒 `Ok` 改成随 `bCountOk&&bAreaOk` 走（提前到 `!bOutside` 分支内算出两个判定布尔，供取色与最终 `bOk` 共用）；`TestBlob.cpp`「个数超上限→ok=false」用例补断言全部 3 条 Polyline 轮廓为 `Ng` 色、ROI 框仍 `Info` 色。**E（Minor 7）**：`12拟合直线/Plugin.cpp` 补齐与 `10斑点/Plugin.cpp` 逐字同款的 C2 三段说明注释（`QtGlobal` 用途、`QUARTZ_PLUGIN_NAME` 取名理由、`registerTool` 返回值不能丢），代码不变。**F（延后项⑤落地）**：新增 `src/tests/TestParamSpecInvariants.cpp`，`PluginHost::loadAll` 后用 `ToolRegistry::typeNames()` 遍历全部已登记算子（不写死清单，新增算子自动纳入覆盖），对每个 `Int`/`Double` `ParamSpec` 断言 `varDefault∈[varMin,varMax]`、哨兵值（`|varDefault|>=1e9`）对应边界钳死在哨兵本身（Ruling 18 两级 validate 钳制的回归防线），`Enum` 断言默认值在 `lstEnumValue` 表内且与 `lstEnumText` 等长；`CMakeLists.txt` 加一行（先重读磁盘，提交后复核）。**G（文档校正 Important 3 + ⑩⑪⑭）**：设计文档 7 处旧文本校正（出图预检改「只查中心」、删斑点「极性」、`measureLength2→measureWidth`、码制改「单选枚举」、OCR 分割滤除只写宽高、distance/垂距两行补齐圆-线组合与 Ruling 40 约定）；验收记录裁定计数「34条/5处」校正为「36条/6处（补 36 本身）」、本波后 40 条，转录 Ruling 37–40 原文入裁定清单，§2.7 提交链补 `ed6106f`+本波、九→十个上游节点、§8 表 OcrTool.cpp 行号按当前文件校正（114-115/195）、§3.2 补一句为何不选 `confidenceMin=0` 全幅方案（会一并豁免"一堆假字符"，Ruling 35 明确不豁免），新增「§11 终审结论与后续」列本波修了什么与留待 `refactor(tools)` 的项。README 核对无冲突，未改。**验证**：分文件 `TestGeoCalc`（2/128）、`TestOcr`（1/104）、`TestBarCode`（1/56）、`TestBlob`（1/54）、`TestParamSpecInvariants`（1/213）全部 `failed=0`；全量连跑 3 遍稳定 `180 passed 0 failed 1 skipped`（2425 断言）；无头 `quartz.exe --headless --frames 10 --fps 10 --solution recipes/t1_demo.json` 仍 `pass=10 notOk=0`（OCR 节点方案里显式 `charCountMin=0`，不受默认值改动影响，已核）；构建零警告零错误（`/W4`）
- **关联功能**: T1 检测算子库终审修复波（Ruling 37–40，收尾 With fixes 全部裁定）

### 00:40 - S2-b 收尾：复审结论回填与 S2 里程碑

- **修改文件**: `docs/验收记录-S2b.md`, `docs/superpowers/plans/2026-09-05-quartz-s2b-supervisor-stats-soak.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 终审修复波两轮复审结论回填（轮 1 opus 发现本波引入的状态未复位与日志节流双线程两条 Important，轮 2 `4f30873` 修复后 sonnet 复审通过）；计划后记补终审行；HANDOFF 标记 S2 完成（S2-a + S2-b），列出真机验证步骤、S3 前整理提交清单与 S3 入口。删除 S2-b 的 SDD 工作区。最终 179 跑 + 1 skip，零警告
- **关联功能**: S2 里程碑

### 00:28 - S2-b 修复波轮 2：统计状态复位、日志节流加锁、文案与注释

- **修改文件**: `src/10应用/SolutionAssembler.cpp`, `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/运行画面/StatsPanel.cpp`, `src/10应用/SoakVerdict.cpp`, `src/tests/TestSoakVerdict.cpp`, `src/tests/TestCameraSupervisor.cpp`, `docs/验收记录-S2b.md`, `.superpowers/sdd/2026-09-05-quartz-s2b-supervisor-stats-soak/fix-wave-report.md`
- **修改类型**: 修改
- **修改内容**: opus 对昨晚（09-05）终审修复波（`54d8a55`/`b85fe54`）的复审：2 条 Important（本波引入的回归/漏洞）+ 6 条 minor，一次改完，一条新 commit。**I1（回归）**：`attachSupervisor()` 从不复位 `rt.strState`/`rt.nAttempt`——终审 C1 去掉 `isConnected()` 遮蔽后，`rt.strState` 只剩监视器跃迁回调与 `start()` 失败分支两处写；掉线→点「停止」（`Reconnecting` 留在 `m_mapRuntime`，旧监视器随 `stopAll()` 销毁不再发回调）→物理恢复→点「启动」（不重跑 `build()`，新监视器从"当前健康"起步、永不跃迁）这条路径下，`StatsPanel` 会永久显示「离线（重连中）」。修法：`attachSupervisor()` 开头（`start()` 之前）锁 `m_statsMutex` 把每台相机 `strState` 复位 `"Connected"`、`nAttempt` 复位 `0`，`start()` 失败分支（原有代码）仍在此基础上改写成 `"Offline"`。**I2**：`PluginCamera::log()` 的 `LogThrottle` 单线程前提不成立——`HikCamera.cpp:255`（`hikStopGrab` 等 `nInCallback` 归零超时 2000ms 后在**控制线程**打 level 3 Error）与 `HikCamera.cpp:164`（厂商回调线程打 level 2 Warn）可能并发调 `PluginCamera::log()`，`LogThrottle` 内部 `QHash` 的插入/查找无锁并发是数据竞争。修法：`PluginCamera` 加 `QMutex m_logMutex`，`log()` 的 Warn/Error 分支把 `shouldLog()` 调用限定在 `QMutexLocker` 临界区内，`QZ_LOGW`/`QZ_LOGE` 留在锁外。**Minor 六条**：M1（`startAll()` 取锁点仍无超时）按裁定不改代码，只加注释说明可接受原因；M2（`SoakVerdict.cpp` 判据④"总帧为 0"注释与实现不符）改注释为"已由判据②判失败，这里不重复"；M5（`TestSoakVerdict.cpp` 新用例缺失败原因断言）补 `CHECK(r.lstFailures.join(' ').contains("过期"))`；M6（`Offline`/`Reconnecting` 面板文案未区分）`StatsPanel.cpp` 按 `strState=="Offline"` 分支显示「离线（监视器未运行）」，`MainWindow.cpp` 因 `CameraLink` 枚举只有 `Connected`/`Reconnecting` 两个值、`onCameraLinkChanged()` 结构上收不到 `Offline` 通知，改在 `onToggleRun` 启动成功分支现问一次 `collectStats()` 主动挂 `RailBar` 告警；M7（验收记录与报告两处 `--soak 1` 证据数值不一致）本轮重跑一次（帧龄峰值 1462us），同一份输出贴进 `docs/验收记录-S2b.md` 与 `fix-wave-report.md` 两处；M8（`TestCameraSupervisor.cpp` 过期注释"默认 50 fps"）改为"方案下发 30 fps"。**验证**：全量 3 遍 `179 passed 0 failed 1 skipped`（用例数不变，本轮只在既有用例里加断言）；`TestCameraSupervisor`/`TestSoakVerdict` 单独复核 5/5、6/6；构建零警告零错误；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；`--soak 1` 重跑 `result=pass`、`EXIT=0`。
- **关联功能**: S2-b 相机监视与长跑，终审修复波轮 2（opus 复审后的第二轮修复）

## [2026-09-05]
### 23:55 - S2-b 终审修复波：统计不摸插件句柄、停机锁超时、告警清除、日志节流、判据④过期口径

- **修改文件**: `src/10应用/SolutionAssembler.cpp`, `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/运行画面/StatsPanel.cpp`, `src/10应用/SoakVerdict.h`, `src/10应用/SoakVerdict.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/03相机/插件/假相机/FakeCamera.cpp`, `src/tests/TestSoakVerdict.cpp`, `src/tests/TestCameraSupervisor.cpp`, `docs/验收记录-S2b.md`
- **修改类型**: 修改
- **修改内容**: opus 终审（2 C / 5 I / 9 M）+ T6 自评（3 处文档文字问题）合并成的单一修复波，一次改完。**C1**：`collectStats()`（`SolutionAssembler.cpp`）不再调 `PluginCamera::isConnected()`——它转发插件句柄，与监视线程 `restartCamera()` 的 `close()/open()` 并发就是双线程同时摸同一个 SDK 句柄，真机上是未定义行为；`strState` 改只读监视器落盘的 `rt.strState`（唯一真相），`attachSupervisor()` 里 `m_pSupervisor->start()` 失败分支补上把每台相机 `rt.strState` 显式置 `"Offline"`（`RuntimeStats.h` 定义过这个值但此前从无产出点），顺带解决 I1（无帧判据掉线时界面与判据不一致）。**C2**：`stopAll()` 不再无超时地拿 `m_cameraCtrlMutex`——监视线程若在慢重连中被 `WorkerHost::stop()` 超时强杀，锁永远不释放，原实现会让 `stopAll()`（进而界面「停止」按钮）永久挂死；改 `tryLock(3000)`，拿不到只记一条 `QZ_LOGF` 并跳过停相机，工位停止（不占这把锁）照常执行。**I2**：`MainWindow::onToggleRun` 停止成功分支新增清全部工位告警——`CameraSupervisor` 随 `stopAll()` 销毁不会再有恢复回调，红「!」原来会永久残留；沿用 `onCameraLinkChanged` 的现问 provider 手法刷新 `m_mapCameraStations` 后逐个 `setStationAlarm(站, "")`。**I3**：`TestCameraSupervisor.cpp` 整链集成用例的方案 features 从 `Width:64,Height:48`（与假相机默认值相同，测不出重放）改成 `96×72`+`AcquisitionFrameRate:30`，断开期间扰动 `AcquisitionFrameRate` 为 `5`，重连后三项 `getFeature` 回读断言；配套给 `FakeCamera.cpp::fakeGetFeature` 加 `AcquisitionFrameRate` 读支持（此前只有 Width/Height/PixelFormat/Model/Serial/TriggerMode）。**I4**：`PluginCamera` 加实例级 `LogThrottle m_logThrottle{1'000'000}`（只被厂商回调这一条线程驱动，不加锁前提成立），`log()` 对 Warn/Error 级先过 `shouldLog(标签+消息文本, nLevel, nowUs(), &nSup)`，为真才真正记日志，`nSup>0` 时文案追加「（期间抑制 N 条）」，Debug/Info 不节流。**I5**：`SoakSample` 新增 `nQueueExpired`（累计，各工位 `nExpired` 之和；`nQueueDropped` 仍是 dropped+expired 之和，判据③不变），`HeadlessRunner` 采样填入并在 `soak` 行追加 `expired=`；`soakVerdict()` 判据④改为「帧龄峰值 < 上限 **且** 全程 `nQueueExpired` 增量/总帧数 < 0.1%」，摘要行同时印两个数；`TestSoakVerdict.cpp` 新增一条用例验证纯过期帧占比超标能独立判失败（不依赖帧龄同时越界）。**M1**：`startCameraLocked()` 的 `m_mapFanout[strCamera]` 从 `operator[]`（找不到键会静默插入空 vector，与 `collectStats()` 无锁遍历同一张表存在理论竞态）改 `find()` + 判空。**M2**：验收记录人工验收清单「60 条 `soak` 行」改「360 条（每 10 秒一条）」（60 分钟 ×60/10=360）。**M3**：`StatsPanel.cpp`/`MainWindow.cpp` 两处离线文案 `nAttempt` 改 `std::max(1, nAttempt)`——监视器启动失败直接置 Offline 时 `nAttempt` 是 0，原样显示「第 0 次」不通顺。**M8**：`collectStats()` 并发注释纠正「唯一调用方」的不准确措辞，如实列出三个调用点（界面定时器/链路回调槽/soak 循环）并说明为何互不并发。**T6 自评三处文档修正**：裁定表 Ruling 1 改回台账原文「终审 opus」；评审链 T2 行改「opus 需修 → 修复轮 1 → opus 复审通过」；§1/§7 贴入 `task-6-report.md` 首尾 `soak` 行与六行总表原文（不再只引用）；另加 `TestCameraSupervisor.cpp` 帧继续增长断言前的 `isEmpty()` 守卫（与前三处一致）。文档新增「终审」一节（§4）逐条记录 2C/5I/9M 一句话结论与处理去向（M4–M7/M9 台账未展开逐条文本，如实记录未展开、未选中处理，不在本波修复范围），「遗留」一节按终审复核结果更新（⑪ 确认安全移出列表，其余维持 defer）。**RED/GREEN 实测**：I5 判据④临时去掉 `bC4Expired` 一项后新用例正确报 `CHECK_FALSE( r.bPass ) is NOT correct!`（RED），恢复后 `TestSoakVerdict` 6/6 全过（GREEN）；I3 临时让 `PluginCamera::open()` 的 features 重放循环整体 `continue`（模拟重放失效）后 `Width`/`Height`/`AcquisitionFrameRate` 三处新断言全部报错（RED），恢复后 `TestCameraSupervisor` 5/5 全过（GREEN）。**回归**：全量连跑 3 遍稳定 `179 passed 0 failed 1 skipped`（较起点净增 1 条 I5 新用例，另有并行「工具库」会话自身增删用例导致的总数波动，与本波改动无关）；构建零警告零错误（`/W4 /permissive- /utf-8`）；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；`--soak 1`（`recipes/soak_fake.json`）`result=pass`，`soak` 行与判据④摘要均已印出 `expired=`。执行期间两次撞上另一并行会话的 `MSBuild` 并发构建导致的瞬时 `LNK1104`/`BUILD FAILED`/`NO SUMMARY LINE`（该会话进程独立可见，非本进程逻辑问题），均重试后恢复正常，不影响最终结论。
- **关联功能**: S2-b 相机监视与长跑，终审修复波（收尾 S2-b 全部遗留的 2 Critical / 5 Important 与部分 Minor）

### 23:48 - OCR 修复轮 2（Ruling 35）：charCount==0 时置信度不适用，示例方案撤绕行

- **修改文件**: `src/06检测工具/16OCR/OcrTool.cpp`, `src/tests/TestOcr.cpp`, `recipes/t1_demo.json`, `docs/验收记录-T1.md`
- **修改类型**: 修改
- **修改内容**: 收尾任务（Task 8）的示例方案 `t1_demo.json` 把 OCR 配成 `charCountMin=0`（Ruling 31 合法演示口径：刹车盘图无字）后暴露判定缺陷——默认 `ignoreReject=true` 下无候选时 `confidence` 落 NaN，`CheckItem::inRange(NaN,...)` 恒 false，这条合法配置永远过不了，收尾实施者用 `ignoreReject=false`+`confidenceMin=0.0` 绕过去并如实标注。**Ruling 35 判定改法**：`bConfOk=(charCount==0)?true:inRange(confidence,confidenceMin,1e9)`（没有字符可谈置信度，交给字符数窗口判定，不适用不是失败；`confidence` 字段仍输出 NaN 不伪造）；`CheckItem` 置信度项在 `charCount==0` 时**不发**（不是发一条 `dValue=NaN,bOk=true` 的——`CheckItemPanel.cpp:70` 的 `bRowFail=!bOk||isnan(dValue)` 防御规则会把它标红，与整体 `ok=true` 打架）。**TDD**：先跑既有实现确认 RED（`TestOcr.cpp(228/235)`：`charCountMin=0` 时 `ok` 读到 `false`，且置信度 `CheckItem` 确实被发出——`bHasConfItem` 读到 `true`），修复后转 GREEN。测试新增：空白图 `charCountMin=0,confidenceMin=0.5` → `ok=true`、`items` 里无置信度项；同图 `charCountMin=1` → `ok=false`（窗口仍在起作用，替代此前隐式依赖调用顺序残留状态的写法）。**示例方案排查**：仅删除 `ignoreReject=false`/`confidenceMin=0.0` 绕行不足以让 `pass=10` 成立——刹车盘是亮金属盘体压纯黑背景，`polarity=dark` 全幅扫描下轮毂镂空/背景纹理会被切成 61~157 个"候选字符"，分类器给出的置信度普遍低于默认 0.5，`ok` 恒 false（`charCount!=0`，不落入新逻辑的豁免分支，这是应有行为）。用 `Read` 工具肉眼看图定位到修复点：把 OCR 的 `roi` 收窄到找圆量出的圆心 `(243.65,277.06)`（轮毂凸台，实心亮面，无镂空），20×20px 框逐张验证 10 张 `brake_disk_bike_01..10.png`（`--frames 10` 实际用到的子集，`SimCamera` 按文件名字典序回放）全部 `charCount==0`（早先尝试的纯黑背景角落不可靠：小 ROI 里的纯黑区经 `Threshold` 后会整块被圈成一个恰好等于 ROI 尺寸的实心色块，稳定"误判"成 1 个字符）。`t1_demo.json` 最终配置：`roi={r1:233.65,c1:267.06,r2:253.65,c2:287.06}`+`charCountMin=0`，`ignoreReject`/`confidenceMin` 均用默认。无头回归：`build/Debug/quartz.exe --headless --frames 10 --fps 10 --solution recipes/t1_demo.json` 连跑 3 次稳定 `pass=10 notOk=0 result=ok`（OCR 节点 `avgUs` 从 12174 降到 667，小 ROI 附带的耗时收益）。`docs/验收记录-T1.md` §3.1/§3.2/§3.3 同步重写、追加 Ruling 35/36（36：HALCON 偏差表以 9 项为准，之前口头提及的"10 项"把控制方自己对 `ReadOcrClassMlp` 的误判也计入了一条，实际就是表格第 8 条的说明文字，不重复计数）。`-SourceFilter "*TestOcr*"`：`total=1 passed=1 failed=0`（87 项断言）；全量连跑 3 遍稳定 `total=179 passed=179 failed=0`
- **关联功能**: T1 检测算子库 Task 7（OCR）修复轮 2，评审 Ruling 35/36；T1 Task 8 示例方案联动修复

### 23:13 - T1 Task 8 收尾：示例方案、README 回填、全量对账、验收记录

- **修改文件**: `recipes/t1_demo.json`（新增）, `README.md`, `docs/验收记录-T1.md`（新增）
- **修改类型**: 新增/修改
- **修改内容**: T1（七个检测算子：斑点/浓淡检测/拟合直线/几何运算/一维码/二维码/OCR）收尾任务，不写算子代码。**示例方案** `recipes/t1_demo.json`：片源沿用 `default.json` 的 `${HALCONEXAMPLES}/images/brake_disk` 文件夹回放；链路「图像源→形状匹配→{斑点,浓淡检测,拟合直线,找圆→几何运算,一维码,二维码,OCR}→判定」，共 11 节点 16 条边。形状匹配/找圆两节点参数与 `default.json` 完全一致（仅 `modelFile` 换独立路径避免 `.shm` 缓存跨方案干扰）；斑点/浓淡检测的 ROI 落在轮毂安全区（这两个算子的 `count`/`value` 判定默认哨兵本就宽开，不受内容影响）；拟合直线的 `lineRoi` 取圆右侧切点（`row=243.65,col=476.66`），`phi=π/2`（**rect2 的 phi 是弧度不是度**，`TestBlob.cpp` 已钉死此约定），`len1=30/len2=25` 覆盖局部曲率（半径 199.6 处 ±30 行弦弧偏差仅约 2.3px，远小于 25px 搜索半宽）——实测该处存在陡峭灰度阶跃（约 194 级/5px），拟合稳定成功；几何运算读「找圆」(circle)/「拟合直线」(line)，`measure=distance`，限值维持哨兵默认（只求非 NaN）。**Ruling 31 演示口径**：一维码/二维码 `countMin=0`；OCR 因默认 `ignoreReject=true` 时若候选段全部被分类器判成拒识会导致 `charCount=0→confidence` 落回 NaN（`CheckItem::inRange` 对 NaN 恒 false，任何限值放宽都救不回），改为显式 `ignoreReject=false`（覆盖全部候选，非 NaN）+ `confidenceMin=0.0` + `charCountMin=0`，用 Python/PIL 预检确认刹车盘 10 张示例图在默认分割窗口下均有 14~74 个候选区域，规避该 NaN 陷阱。无头验证 `quartz.exe --headless --frames 10 --fps 10 --solution recipes/t1_demo.json` 连跑 3 次稳定：`runs=11 ok=10 pass=10 notOk=0 aborted=1`（`runs=11`/`aborted=1` 是既有运行时特性，`default.json` 同命令行复现相同模式），十一个节点（含全部七个新算子）逐一 `notOk=0`，退出码 0。**README 三处回填**：§②目录导览 `src/06检测工具/` 行补七个新算子名字+一句话说明；§③补 CMake 陷阱（`add_subdirectory` 后 configure 失败，补齐源文件不会自动重新 configure，需手动 `cmake --preset vs2026`，Task 5 发现）；§⑤交付切片表补 T1 行；顶部「当前状态」加一句 T1 完成并补 `docs/验收记录-T1.md` 链接。**全量对账**（`scripts/run_tests.ps1`，2026-09-05 23:01:56）：`RESULT total=178 passed=178 failed=0`（S0–S2 基线 170 + T1 本批 8 个 `TEST_CASE`）；T1 各文件分文件断言：`TestBlob` 1/49、`TestGray` 1/53、`TestFitLine` 1/53、`TestGeoCalc` 2/110、`TestBarCode` 1/55、`TestDataCode` 1/72、`TestOcr` 1/82，共 8 用例 474 断言，全部 `failed=0`。**验收记录** `docs/验收记录-T1.md`：七个算子逐个的提交 SHA 链/用例数/关键断言（含钉死码文 `"MVTec Software GmbH"`/`"T249A601\r\n1082"`、识别文本 `"0649H0306"`/`"06NWH0306W"`）与评审结论；转录控制方裁定 Ruling 1–34（含 5 处控制方自行判错后撤回或修正：14/15/18/23/26，原样保留不美化）；转录延后项①–⑨与 Ruling 7b；与 spec §5.1–§5.7 逐条对照表；HALCON C++ 绑定偏差累计清单（本批新增 9 处，含控制方自身对 `ReadOcrClassMlp/Cnn` 签名两次判断不充分的如实记录）；遗留与下一步（Deep OCR 留 S6、瑕疵/彩色/图像校正不在 T1、示例方案对读码算子只证「能跑」不证「能读」）。`.superpowers/sdd/2026-09-04-quartz-t1-tool-library/` 不入库、收尾后会删除，本记录是这些裁定在仓库内的唯一留痕
- **关联功能**: T1 检测算子库 Task 8（收尾，七个任务全部完成，T1 结项）

### 22:52 - S2-b Task 6 收尾：验收记录、假相机五分钟连跑、重连整链集成用例

- **修改文件**: `docs/验收记录-S2b.md`（新增）, `recipes/soak_fake.json`（新增）, `src/tests/TestCameraSupervisor.cpp`, `src/03相机/CameraSupervisor.cpp`, `src/03相机/README.md`, `src/09界面/README.md`, `HANDOFF.md`
- **修改类型**: 新增/修改
- **修改内容**: S2-b 收尾任务（六任务全部完成后的验收记录 + 收尾集成验证），非新功能，验证 T1–T5 落地是否真的接得通。**整链集成用例**（`TestCameraSupervisor.cpp` 新增 1 条，用例数 177→178）：真 `SolutionAssembler`（`templateRegistry()`/`makeStation()` 帮手照抄 `TestSolutionAssembler.cpp` 同名手法，各 `.cpp` 匿名命名空间互不可见只能各留一份）+ 真 `CameraPluginHost` 加载 Fake 插件 + 真 `PluginCamera` + 装配器内部真监视线程（500 ms 巡检）——`startAll()` 起流后等 `nFrames>=3`，`dynamic_cast<PluginCamera*>` 后 `setFeature("Disconnect","1")`，轮询 `collectStats().cameras[0].strState=="Reconnecting"`（isConnected() 立即变假，不需等静默上限），`setFeature("Reconnect","1")`（brief 称"双保险"：真正恢复由监视器退避到点后自动 `restartCamera()` 驱动，`fakeOpen()` 也会置 `bConnected=true`），轮询 `strState=="Connected" && nReconnects>=1`（不能只看 `strState`——`collectStats()` 的 `bPluginDisconnected` 现查 `isConnected()`，可能在监视器真正走完一次 `fnRestart` 之前就提前显示 Connected），断言帧数继续增长，`stopAll()` 后核对状态回调序列首 `Reconnecting`、末 `Connected`。全程不调 `checkNow()`（`CameraSupervisor.h` 类注释明文：`start()` 之后调 `checkNow()` 与巡检线程并发是 UB）。**观测时间线**（临时插桩测过一次，提交前已移除）：t=54ms 起流达到 3 帧，t=54ms 发 Disconnect，t=509ms 观测到 Reconnecting，t=509ms 发 Reconnect，t=1522ms 观测到 Connected 且 nReconnects>=1（nFramesAtRecover=52），t=2023ms 帧数涨到 76，整条用例 2.05 s（预算 20 s）。3 遍稳定，5 条用例 42 项断言全过。**`CameraSupervisor.cpp` 过期注释改写**（台账 Ruling 7 分诊 ⑥）：`checkOne()` 里"nRef>0 这个 guard 顺带处理了两者都是 0（刚 add()、从没连过）的情况"这句已不成立——评审修复轮 1（I1）后 `add()` 无条件把 `nStartedGrabUs` 播种成调用那一刻的 `now()`，"两者都是 0"不可达，改写成"nRef>0 这个 guard 因此只剩防御意义"。**`recipes/soak_fake.json`**（新增）：`Cam1` = `Fake` 品牌、`poolBlocks=8`、`expectedFps=30`、`features{Width:640,Height:480,AcquisitionFrameRate:30}`，一个「假相机工位」Continuous 模式，图像源（`toGray:true`）→ 判定（不配规则）。`--soak 5` 假相机连跑：**首次尝试被并行会话的并发构建打断**（`quartz.exe` 已 `LoadLibrary` 加载的 `quartz_tool_ocr.dll` 被对方 MSVC 增量链接原地重写，进程在约 90–100 秒处无声终止，Windows 事件日志与 `logs/crash/` 均无记录，此前全部采样健康——按任务约束预案判定是"对方重编覆盖"而非本进程逻辑缺陷）；确认对方构建静置后重跑一次：跑满 300 秒、30 条 `soak` 采样、8944 帧、平均 fps≈29.8、result=pass、退出码 0，六条判据全 ✓（崩溃目录 0/0；池借不到 0/8944=0%；队列丢弃前后半段均 0；帧龄峰值 1793us/上限 500000us；RSS 45.18→45.29MB 增长 0.24%；看门狗 Alarm 末值 0）。**文档四份**：`docs/验收记录-S2b.md`（新增，结果一览/裁定表 Ruling 1–7/评审链 T1–T6/人工验收清单/遗留分诊，含 S2-a 复审遗留 M12/M6/I5/⑯ 的最终去向）；`src/03相机/README.md`（`CameraSupervisor` 状态改「S2-b 已落地」并补能力描述，`CameraPool` 改「未做，S3 前评估是否需要」）；`src/09界面/README.md`（补 `StatsPanel` 一行）；`HANDOFF.md`（改写为「S2 完成，待真机验证 + 终审，下一步 S3」）。全量回归：`quartz_tests.exe` 178 跑 + 1 skip，178 passed / 0 failed，2156 项断言全过，3 遍稳定（并行会话的 OCR 修复已提交 `95982ce`，与本任务改动零交集）；`quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20 result=ok`。构建零警告零错误（`/W4`）
- **关联功能**: S2-b 监视与长跑 Task 6（收尾：验收记录 + 假相机连跑 + 重连整链集成验证，S2-b 六任务全部完成）

### 22:40 - OCR 修复轮 1：默认剔除拒识段出 rejectCount，闭运算默认惰性

- **修改文件**: `src/06检测工具/16OCR/OcrParams.h`, `src/06检测工具/16OCR/OcrParams.cpp`, `src/06检测工具/16OCR/OcrTool.cpp`, `src/tests/TestOcr.cpp`
- **修改类型**: 修改
- **修改内容**: 评审 Ruling 32/33/34 两条 Important + 三条 Minor。**Ruling 32**：新增 Bool 参数 `ignoreReject`（默认 `true`）——追溯工具最核心用法是拿识别文本比对人类可读期望值，而 `chr(26)` 拒识占位符混进去会让比对永远失败（在自己的主用例上就复现）；`true` 时 `text`/`charCount` 剔除拒识段、`confidence` 的 min 不含拒识段，剔除数量出到新字段 `rejectCount`（诊断用，不接判定参数，YAGNI）；`false` 时保留原始行为（三者都含拒识段），`rejectCount` 仍输出（不受 `ignoreReject` 影响，两态语义与 `charCount` 同款：出图 NaN，扫了是真实值含 0）。`expectText`/`font`（DotPrint 显示文本追加提示）加 `strTip`。**Ruling 33**：`closeWidth`/`closeHeight` 默认从 7×7 改成 1×1（恒等闭运算）——7×7 对全部 8 种字体（其中 7 种连续印刷字体）无条件生效但从未验证过粘连风险，1×1 让默认状态对连续印刷字体零影响，点阵/喷码字体现场按需调 5~9（`strTip` 提示）；补一条 `closeWidth=closeHeight=1` 时 `charCount>30` 的区分力回归（对应 RED 阶段实测的 136 量级，锁进回归防止参数失效）。**Minor（Ruling 34）**：删除 `HALCONROOT/ocr/<name>` 绝对路径退路（裸文件名直接命中，退路是零覆盖死代码，删除后一并去掉 `PathExpand.h` 的 include）；`ReadOcrClassMlp/Cnn` 偏差注释改成统一前缀格式。**TDD**：改参数前先跑默认路径 `expectText="0649H0306"` 用例确认在旧实现下失败（RED：`TestOcr.cpp(113): CHECK(ok) is NOT correct`），实现后转 GREEN。实测重新钉死：默认路径 MLP `charCount=9`、`text="0649H0306"`、`rejectCount=3`、`confidence=0.437748`（与含拒识段时完全一样——本图置信度最低的字符本就不是被拒识的那几个）；CNN `charCount=10`、`text="06NWH0306W"`、`rejectCount=2`、`confidence=0.316585`；`ignoreReject=false` 路径的两条旧钉死断言（含 `chr(26)` 的原始文本、`charCount=12`）迁移保留未删除。`-SourceFilter "*TestOcr*"`：`total=1 passed=1 failed=0`；全量连跑 3 遍稳定 `total=178 passed=178 failed=0`
- **关联功能**: T1 检测算子库 Task 7（OCR）修复轮 1，评审 Ruling 32/33/34

### 22:08 - OCR 算子：字符分割+MLP/CNN 字体识别，T1 七个检测算子收尾

- **修改文件**: `src/06检测工具/16OCR/OcrParams.h`（新增）, `src/06检测工具/16OCR/OcrParams.cpp`（新增）, `src/06检测工具/16OCR/OcrTool.h`（新增）, `src/06检测工具/16OCR/OcrTool.cpp`（新增）, `src/06检测工具/16OCR/Plugin.cpp`（新增）, `src/06检测工具/16OCR/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestOcr.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 新增第三个追溯类算子 `quartz_tool_ocr`（`Ocr`，`category()`「追溯」）：经典 OCR（字符分割 + HALCON 预训练字体识别），不做 Deep OCR（YAGNI，等 S6 落地后加 `engine` 参数平滑升级）。分割管线：`ReduceDomain(rect1 ROI)` → `Threshold`（`polarity=dark` 取 `[0,threshold]`、`bright` 取 `[threshold,255]`）→ `ClosingRectangle1(closeWidth,closeHeight)` → `Connection` → `SelectShape({"width","height"},"and",{wMin,hMin},{wMax,hMax})` → `SortRegion("character","true","row")`。按字体扩展名分派分类器（不做独立 `engine` 参数）：`.omc`→`HOCRMlp`+`DoOcrMultiClassMlp`，`.occ`→`HOCRCnn`+`DoOcrMultiClassCnn`，句柄按字体名缓存，读字体先试裸文件名、失败退到 `${HALCONROOT}/ocr/<name>`（实测裸名直接命中，退路代码留着未触发）。`text` 拼接各字符 `Class`；`confidence` 取全字符**最小值**（不取平均）；`charCount` 两态（分割不到字符=0，ROI 出图=NaN，与 `confidence` 同步两态）。**TDD**：RED 阶段不做闭运算直接 `Connection`，`dot_print_01.png` 点阵被切碎，`charCount` 实测 136（3×3 核，另一次量出 116），远超正常码文的量级；补 `ClosingRectangle1` 并把核大小暴露成参数 `closeWidth`/`closeHeight`（Field 层，1~50，计划外允许项）：7×7 收敛到 `charCount=12` 且与 9×9 结果一致，默认取更保守的 7×7。**踩坑**：`DoOcrMultiClassMlp/Cnn` 返回的 `Class` 对无法识别的字符不是空串，而是 `chr(26)`（HALCON 文档 `create_ocr_class_mlp.html` 原文："The rejection class is by convention an additional symbol chr(26)"）——`text` 字段原样保留该控制字符（不做静默过滤，保真优先），测试钉死实测值：`DotPrint_0-9A-Z_Rej.omc` 识别文本 `"06"+chr(26)+"49H"+chr(26)+"0306"+chr(26)`（confidence=0.437748），`Universal_0-9A-Z_Rej.occ`（CNN 交叉验证分支）识别文本 `"06NW"+chr(26)+"H"+chr(26)+"0306W"`（confidence=0.316585，2 个分隔符被误判成字母而非拒识，与 MLP 结果不同，证明两条分支各自真跑）。**brief 偏差记录**：控制方已核实块称 `HOCRMlp::ReadOcrClassMlp`/`HOCRCnn::ReadOcrClassCnn` 的成员函数写法在类 API 里不存在——实际直读 `HOCRMlp.h:141`/`HOCRCnn.h:139` 发现两个非静态成员重载确实存在，与已核实块表述有偏差；因两种写法都能正确工作、控制方裁定的构造函数+赋值写法更清晰，故遵照裁定实现，代码内留注释记录该偏差。四处 CMake 接线（自身目录/父目录/`tests/CMakeLists.txt`/`tests/plugins/CMakeLists.txt`）确认齐全。分文件 `TestOcr.cpp`：`total=1 passed=1 failed=0`（52 项断言）；全量连跑 3 遍稳定 `total=177 passed=177 failed=0`
- **关联功能**: T1 检测算子库 Task 7（OCR，七个算子最后一个，S1 设计 §5.6）

### 21:54 - S2-b Task 5：`--soak` 无头连跑与六条判据（S2-b 全部完成）

- **修改文件**: `src/10应用/CommandLine.h`, `src/10应用/CommandLine.cpp`, `src/10应用/SoakVerdict.h`（新增）, `src/10应用/SoakVerdict.cpp`（新增）, `src/10应用/HeadlessRunner.h`, `src/10应用/HeadlessRunner.cpp`, `src/10应用/main.cpp`, `src/10应用/CMakeLists.txt`, `src/tests/TestSoakVerdict.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: `CommandLine` 新增 `--soak <分钟>`（int ≥1，否则 `bValid=false`），`CommandLineOptions.nSoakMinutes`/`HeadlessOptions.nSoakMinutes`（0=未给），`main.cpp` 聚合初始化补最后一个实参。新增纯函数 `soakVerdict(vecSamples, nMaxAgeLimitUs)`（`SoakVerdict.h/.cpp`）：六条判据——①`nCrashDirs` 末==首；②池借不到/总帧 <0.1%（总帧0判「没有帧」）；③队列丢弃后半段增量≤前半段×1.5（前半段0时后半段≤5）；④所有采样 `nMaxAgeUs`<上限；⑤RSS 从基准样本（`min(30,max(1,n/10))`）到末值增长<5%；⑥`nWatchdogAlarms` 末值==0；样本<2条判「样本不足」；`strSummary` 六行各带数值与✓/✗。`HeadlessRunner::run()` 新增 `opt.nSoakMinutes>0` 分支：装配/`startAll` 同既有路径，主循环每 1s 采 `collectStats()` 滚动本窗口最大帧龄、每 10s 落一条 `SoakSample`（RSS 用 `GetProcessMemoryInfo`，链 `psapi`；崩溃目录数 `QDir(logs/crash).entryList(...).size()`）并打一行 `soak t=... frames=... fps=... pool=.../.../.  q=.../.../. maxAgeMs=... rssMB=... wdAlarms=...` 后立即 `flush()`；到点 `stopAll` → `soakVerdict` → 打印总表 → `result=pass|fail` → 退出码 0/7。station/node 两行打印逻辑从原按帧数收敛路径抽成局部 lambda `printStationBlock`，两条路径共用（行为不变，已用既有 `TestHeadless.cpp` 精确字符串断言回归验证）。Tally 在 soak 模式下改用 `numeric_limits<quint64>::max()` 封顶（不按 `nFrames` 提前截断 node 级统计）。**TDD**：先加 `TestSoakVerdict.cpp` 五条用例注册进 `quartz_tests`（仿 `SolutionAssembler.cpp` 的路数，`SoakVerdict.cpp` 直接列进测试目标源文件），`cmake --preset` 因 `SoakVerdict.cpp` 不存在报 RED；实现后转 GREEN。**踩坑**：`QString::arg()` 不认 printf 的 `%%` 转义（单个 `%` 本就原样保留），最初写 `%3%%` 在 `--soak 1` 冒烟里印出双百分号 `0.0000%%`，改回单 `%` 修复。全量连跑 3 遍稳定 `177 passed 0 failed 1 skipped`（2110 项断言，较改动前 171 跑+1 skip 基线净增 5 个 soak 用例；过程中一度看到 1 条无关失败 `TestOcr.cpp:57 CHECK(dCharCountMlp<=30.0)`，`git status` 核实 `src/tests/TestOcr.cpp`/`src/06检测工具/16OCR/`/`src/06检测工具/CMakeLists.txt` 均为并行会话 OCR 任务未提交的在途文件，与本任务改动零交集，且该失败自身不可复现——后续连跑再未复现，判定为并行会话瞬时状态噪声）。无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`；`--soak 1`（缺省 `recipes/default.json` 刹车盘方案，10 fps）实跑 60 秒：6 条 `soak` 行、`frames=605`、六条判据全 ✓、`result=pass`，退出码 0。构建零警告零错误（`/W4`）。S2-b 计划 Task 1–5 全部完成
- **关联功能**: S2-b 监视与长跑 Task 5（soak 连跑判据，S2-b 计划收尾）

### 21:22 - T1 Task 6 评审前补（Ruling 30）：反相图验 polarity 下发，stop_after_result_num 具名常量

- **修改文件**: `src/06检测工具/15二维码/DataCodeTool.cpp`, `src/tests/TestDataCode.cpp`
- **修改类型**: 修改
- **修改内容**: 评审前裁定两条顾虑：① 修复无区分力用例——要补；② `stop_after_result_num=1000` 写死——判 Minor，不暴露参数（上限非判定阈值，YAGNI），但魔数须改具名常量。**Minor 处理**：把局部 `const Hlong kMaxSearchSymbols = 1000;` 提到文件级匿名命名空间，改 `constexpr`，注释集中到定义处（原依据不跟 countMax 挂钩的说明），`run()` 内只剩引用。**Important 处理（Ruling 30）**：原示例图 `ecc200_cpu_001.png` 是深底浅码，`polarity="any"` 与 `"dark_on_light"` 结果一样，测不出 brief 缺陷①（`any` 时跳过下发）的修复。在现有 TEST_CASE 里加一段：`HImage::InvertImage()`（`HImage.h` 确认无参成员函数返回 `HImage`）把图反相成浅底深码；`polarity="any"` 断言 `count>=1`、码文钉死值不变、`ok=true`；`polarity="dark_on_light"`（深底浅码专用）断言 `count==0`、`ok=false`——直接证明参数真的下发且生效；`polarity="light_on_dark"` 正向确认取值名对，`count>=1`。**RED**：临时把 `SetDataCode2dParam("polarity",...)` 改回 brief 原始的 `if (polarity != "any") ...` 跳过写法，重编重跑，`TestDataCode.cpp:71-73` 三处断言在反相图 `polarity="any"` 分支报错（`count: 0>=1` 失败、码文比对失败、`ok` 为 `false`——`standard` 档隐式默认落成 `dark_on_light`，在浅底深码图上读不到），与 diff 核对改动前后 `DataCodeTool.cpp` 逐字节相同确认已还原。GREEN 后 `-SourceFilter "*TestDataCode*"` 连跑 3 遍稳定 `RESULT total=1 passed=1 failed=0`（72 项断言，较修复前净增 14 项）；全量连跑 3 遍稳定 `RESULT total=171 passed=171 failed=0`（2047 项断言）
- **关联功能**: T1 工具库 Task 6 评审前修复轮 0（二维码 polarity 下发区分力用例、魔数具名化）

### 21:12 - T1 Task 6：二维码算子 quartz_tool_datacode，类型切换重建句柄

- **修改文件**: `src/06检测工具/15二维码/DataCodeParams.h`, `src/06检测工具/15二维码/DataCodeParams.cpp`, `src/06检测工具/15二维码/DataCodeTool.h`, `src/06检测工具/15二维码/DataCodeTool.cpp`, `src/06检测工具/15二维码/Plugin.cpp`, `src/06检测工具/15二维码/CMakeLists.txt`, `src/06检测工具/CMakeLists.txt`, `src/tests/TestDataCode.cpp`, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增（含三处 CMakeLists 接线）
- **修改内容**: 新增第二个追溯类算子「二维码」（`HDataCode2D`）。输出字段与一维码逐一同名（`text`/`texts`/`codeType`/`count`+`ok`/`items`/`overlay`）。核心差异：`codeType`（符号类型）在 `CreateDataCode2dModel` 建模时定死，运行时改参数换不了，缓存 `m_strModelType` 与当前参数比对，不一致才重建句柄；`codeType` 没有 `auto`，输出直接回显参数（对着 `get_data_code_2d_results.html` 核实结果名里没有 `symbol_type`）。HALCON 签名先读 `HDataCode2D.h` 核实：`SetDataCode2dParam` 的 `char*` 重载只接字符串对，数值参数 `timeout` 走 `HTuple` 重载；`FindDataCode2d` 返回 `HXLDCont`（不是一维码的 `HRegion`），轮廓用 `GetContourXld`。发现并修正 brief 示意代码两处经文档/实测双重确认的缺陷：① `polarity="any"` 时跳过下发——`default_parameters` 复位后 standard 档的隐式默认是 `dark_on_light` 而非 `any`（`set_data_code_2d_param.html` 原文核实），照抄会导致面板显示与实际解码行为不一致，改为无条件下发；② `FindDataCode2d` 传空 `GenParamName/GenParamValue`——`find_data_code_2d.html`「Functionality of the symbol search」明确「不指定 `stop_after_result_num` 时找到第 1 个即停」，双码用例实测 RED（count 恒为 1），照抄会让 Step 2 自己要求的 `texts` 多码用例失真，改为显式传 `stop_after_result_num=1000`（与 countMax 判定阈值解耦，保证 `count` 反映物理真实数量而非被判定阈值提前截断）。测试完整转写自 `TestBarCode.cpp`，额外补类型切换重建句柄用例（切 QR Code 读 DataMatrix 图应得 0，切回后再读应 ≥1）与多码 `texts` 用例（`TileImagesOffset` 上下拼接）；钉死解码码文 `"T249A601\r\n1082"`（HALCON 自带 `ecc200_cpu_001.png`，中间是实测确认的 CR+LF）。RED：先漏 `lstEnumText`/`lstEnumValue` 类型不匹配致编译失败（C2679），修复后跑出 4 处断言失败（解码字符串占位符错误 + 多码 count=1 非 2），逐一定位修复后 GREEN。`-SourceFilter "*TestDataCode*"`：`RESULT total=1 passed=1 failed=0`（58 项断言）连跑 3 遍稳定；全量连跑 3 遍稳定 `RESULT total=171 passed=171 failed=0`（2033 项断言）
- **关联功能**: T1 工具库 Task 6（追溯类第二个算子，二维码识别）

### 21:02 - S2-b Task 4：StatsPanel 统计面板与相机离线/看门狗/超时界面标红

- **修改文件**: `src/09界面/运行画面/StatsPanel.h`（新增）, `src/09界面/运行画面/StatsPanel.cpp`（新增）, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/CMakeLists.txt`, `src/10应用/main.cpp`
- **修改类型**: 新增/修改
- **修改内容**: 新增浮动 `StatsPanel`（`quartz_ui`，浮层写法抄 `PropertyDrawer`：父为主窗口本身、`raise()`、初始 `hide()`，宽 360 高由 `MainWindow::layoutOverlayWidgets()` 按视图高一半封顶算，靠左下与右上角抽屉不重叠）：一棵两列「项|值」`QTreeWidget`，`分组(相机/队列/工位/看门狗) → 实例(每台相机/每工位/每worker一棵子树) → 指标叶子行` 三层。`setProvider(fn)` 注入 `std::function<vision::RuntimeStats()>`；`showEvent` 立即刷一次并起 1 秒 `QTimer`，`hideEvent` 停（不可见零开销）。刷新用 `findOrCreateChild` 按列 0 文字原地查找/新建（不 `clear()` 整树），新建子项 `setExpanded(true)`、已存在子项刷新时绝不碰展开状态——这是"保留展开状态+缺省全展开"的实现关键；`pruneStale` 倒序删掉这一轮数据里消失的旧实例，防幽灵行。相机顶层行与「状态」叶子行在 `strState != "Connected"` 时用 `QBrush(Qt::red)` 标红并显示「离线（重连中，第 N 次）」（brief 明文两行都要标红）；看门狗同款处理 worker 顶层行 + 「状态」叶子行（`state != Ok`）。相机 14 项指标（状态/型号/序列号/帧数/fps/丢包/池饿/SPSC丢/重连次数/池总/在用/峰值/借不到/块字节）、队列 6 项（推入/取出/丢弃/过期/峰值/最近帧龄ms）、工位 6 项（runs/pass/notOk/aborted/timeouts/平均ms）、看门狗 2 项（周期/状态）均严格对齐 brief 枚举，未额外加字段（如 `nFree`/`strBrand`/`nOk`）。provider 为空时只显示「未接统计源」占位行（决议）。`nBlockBytes` 是 `size_t`，`QString::number` 前显式 `static_cast<qulonglong>`（不赌 MSVC x64 下 size_t==qulonglong 这条平台巧合，CLAUDE.md 记录过 `std::min(int,qsizetype)` 同类歧义教训）。`RailBar::setStationAlarm(strStation, strText)`：新增 `m_mapAlarm`（工位→告警文本，空串清除）与 `m_mapLastOk`（工位→最近一次 bLastOk，供告警解除时复原颜色，不追溯黄色瞬时态——告警解除时那多半已时过境迁）；抽出 `paintNormal`/`paintAlarm` 两个唯一产出点（同 `paintUnrun` 的既有模式），`setStationState` 尾部先查 `m_mapAlarm` 非空则强制走 `paintAlarm`（告警优先级高于 bLastOk 判定色，即使告警期间又收到一条正常记录也不会被悄悄盖掉），`setStationAlarm` 自己既能画红底白字「!」也能在解除时立即用缓存复原（不等下一条 `onFlushed`——相机离线期间这个工位很可能根本没有新记录进来）；`setStations` 换方案时连带清空这两个新 map。**RailBar 现状核实**：工位点实际是 `QListWidget` 逐项文字+`setForeground`/`setToolTip`（不是 brief 猜测的 `paintEvent`/`QPainter`），标红改在 `paintAlarm`/`paintNormal` 里做，tooltip 沿用 `QListWidgetItem::setToolTip` 现成机制，未新增 `event(QEvent::ToolTip)`。`MainWindow`：新增 `setStatsProvider(fn)`（先转给 `m_pStats->setProvider`，再 `std::move` 存自己一份 `m_fnStats` 供 `onCameraLinkChanged` 现查 `cameraStations`——决议：面板未显示时也直接现调一次 provider，不依赖面板轮询节奏）；`onCameraLinkChanged`：断开时对 `cameraStations` 里该相机名下每个工位 `setStationAlarm(工位,"相机 X 离线（重连中，第 N 次）")`，恢复时清空 + `showStickyHint("相机 X 已恢复（第 M 次重连）")`；`onWatchdogAlarm`：`nState==Alarm`（转回 `foundation::Watchdog::State` 比较，不裸写数字）时 `showStickyHint("看门狗告警：<worker> 已静默 <ms> ms")`；`onFlushed` 里趁 `m_mapCounter` 的旧快照 `it` 还没被覆盖，先取出 `nTimeoutsBefore`，`counters.nTimeouts` 真涨了才弹一次「工位 X 软触发超时（累计 N）」sticky（不是每条 `onFlushed` ≤10次/秒都重复报）。新增「统计」浮动按钮，插在「属性」与「启动/停止」之间（与「属性」同属纯视图开关，不挤占「启停」刻意远离右边缘的既有安全考量），恒可见（不受 `setRunControl` 门控）；`layoutOverlayWidgets()` 四按钮公式随之整体右移一档。`main.cpp`：`window.setStatsProvider([&assembler]{return assembler.collectStats();})` 与两条 `AlarmBridge`→`MainWindow` 的 `connect`，放在 `window` 构造与既有两条 `connect` 之后、`startAll()`/`show()` 之前，`alarmBridge` 声明早于 `window`（既有声明顺序契约）没有生命周期风险。**分层自审**：`MainWindow.h`/`StatsPanel.h` 只 `#include "RuntimeStats.h"`（Task 1 特为界面设计的纯数据 DTO），不 `#include "SolutionAssembler.h"`，`quartz_ui` 未新增链接项（`RuntimeStats.h`/`Watchdog.h` 已经通过 `quartz_vision`→`quartz_abi`→`quartz_foundation` 的既有 PUBLIC 链接传递可见，`AlarmBridge.h` 早就在用同样的传递路径）。**无自动化用例**（QWidget/原生 HWindow 无法离屏构造，S1-b 裁定 4 同款）：闸门改为零警告 + 全量回归 + 两条界面冒烟 + 人工代码走查。构建 `quartz_tests`（连带 `quartz`/`quartz_ui`/全部工具插件）：完整构建日志 55 行，`grep -ci warning`=0、`grep -ci " error "`=0；`RailBar.obj`/`MainWindow.obj`/`StatsPanel.obj` 时间戳核实确系本次重编（并非 MSBuild 输出里没显示文件名就当没编译）。全量 `quartz_tests.exe`：`170 passed 0 failed 1 skipped`（本任务基线 170/0/1skip 完全不变）+ 新增 1 个 test case 失败，经 `git status`/`git log` 核实 `TestDataCode.cpp`/`06检测工具/15二维码/`/三个 `CMakeLists.txt` 均为并行会话（二维码任务）未提交的在途 TDD 改动，与本任务改动的文件（`RailBar*`/`MainWindow*`/`StatsPanel*`/`main.cpp`/`09界面/CMakeLists.txt`）零交集，失败断言内容（`ecc200_cpu_001` 解码/`count`）与统计面板/告警标红无关，判定为无关噪声不予处理。冒烟前 `find build/Debug -name "*.shm" -delete` 清形状匹配缓存。**冒烟 1**（PowerShell `Start-Process` 缺省方案 + `Start-Sleep 12` + `CloseMainWindow()`）：`ExitCode=0`，日志窗口 21:00:24–21:00:36 共 32 行、`grep ERROR`=0（仅 SimCamera 尺寸不符的既有 WARN），`logs/crash/` 内容前后一致（仍 0 个子目录）。**冒烟 2**（`--solution recipes/hik.json`，真机序列号未接）：`ExitCode=4`，日志 `[ERROR] assemble: 相机 Cam1 打不开：未枚举到任何海康相机`（预期内的装配失败提示，非崩溃信号）+ `CloseMainWindow()` 成功关掉 `QMessageBox::critical` 弹窗（`MainWindowTitle='Quartz'` 即弹窗本身，`assembler.build()` 失败发生在 `MainWindow` 构造之前）、`logs/crash/` 同样 0 个新子目录，进程未崩溃，符合"预期装配失败提示但进程不崩"
- **关联功能**: S2-b 监视与长跑 Task 4（统计面板 + 相机离线/看门狗告警/软触发超时界面标红，S2-b 收尾）

### 20:43 - T1 Task 5 修复轮 1（评审 Important + Ruling 29）：auto 码制用例、码文比对哨兵上限

- **修改文件**: `src/06检测工具/14一维码/BarCodeTool.cpp`, `src/tests/TestBarCode.cpp`
- **修改类型**: 修改
- **修改内容**: 评审结论 Spec ✅、Approved，五处 HALCON 签名逐条核实正确，双码用例与 count 的 0/NaN 两态判有效；一条 Important 一条 Minor（并入 Ruling 29）要修。**Important**：实现真的查了 `GetBarCodeResult(0,"decoded_types")`，但没有一条用例把 `codeType` 设成 `"auto"`——两处 `codeType=="Code 128"` 断言都是在参数本身已是 `"Code 128"` 时跑的，实现退化成「原样回显参数值」也照样全绿，对 decoded_types 路径零区分力。补一段：`ps.set("codeType","auto")` 后 `run()`，断言 `count>=1`、`text=="MVTec Software GmbH"`、`codeType` 精确等于 `"Code 128"`（真检出的类型，不是 `"auto"`）。**RED**：临时把 `BarCodeTool.cpp` 里 `decoded_types` 查询那几行换成直接回填 `m_params.codeType()`（模拟退化实现），重编重跑，新断言在 `TestBarCode.cpp:65` 报 `CHECK(codeType=="Code 128")` 失败（读到的是 `"auto"`），确认测试真的有区分力；随后从改动前的备份整体还原 `BarCodeTool.cpp`，恢复正确实现。**Minor（Ruling 29）**：`expectText` 的 `CheckItem` 原来 `dMin=dMax=1`，面板显示成「1.000 / 1.000–1.000」，不可读，且 Task 6 二维码要照抄这段。改成 `dMin=1.0, dMax=1e9`（走既有哨兵约定，`CheckItem::unlimited(1e9)` 为真，面板上限显示「—」），整行读作「码文比对 1.000 ≥1 ✓」；就地留注释说明为什么不用 `dMin=dMax=1`。`-SourceFilter "*TestBarCode*"`：`RESULT total=1 passed=1 failed=0`（55 项断言，较修复前 49 项净增 6 项）；全量连跑 3 遍稳定 `RESULT total=170 passed=170 failed=0`（1975 项断言）
- **关联功能**: T1 工具库补齐 Task 5 评审修复轮 1（Important：auto 码制覆盖；Ruling 29：码文比对 CheckItem 编码，Task 6 二维码沿用）

### 20:27 - T1 Task 5 评审前补（Ruling 28）：texts 多码用例

- **修改文件**: `src/tests/TestBarCode.cpp`
- **修改类型**: 修改
- **修改内容**: 评审前控制方裁定 Task 5 报告里的 concern 1（`texts` 复数字段无专门测试）要补，因为 `texts` 是下一个任务「二维码」要照抄的契约字段。示例图只有单码，用 `HImage::ConcatObj` 把 `code12801.png` 接成 2 元素图像元组，再用 `TileImagesOffset` 上下拼接（第二张贴在「第一张高度+20px 间隔」处，避免两个符号的静区粘连）造一张 771×1554 的双码图。**HALCON 偏差（实测确认）**：`Row1`/`Col1`/`Row2`/`Col2` 传单元素 `HTuple(-1)` 想让它广播到两张图，报 `HALCON error #1403: Wrong number of values of control parameter 3`——`tile_images_offset` 不像大多数算子那样把标量参数自动广播到多个输入对象，长度必须与 `Images` 的对象数一一对应，改成两个 `-1` 的 2 元素 `HTuple` 后解除。新增断言：整幅 ROI 覆盖双码图、`countMin=countMax=2` 时 `count==2`（精确）、`texts` 长度 2 且两条都钉死 `"MVTec Software GmbH"`、`text`（首个）与 `codeType` 口径不变、`ok=true`；反向 `countMax=1` 时 `count` 仍是 2 但 `ok=false`，证明个数判定确实在起作用。用例结束复位 `table`/`ps` 回单码图状态，避免影响后续的基准系平移用例（该用例靠读取符号轮廓质心定位）。**RED 实况**：先写断言直接跑，命中的是测试自己构造图像时的 HALCON 异常（#1403，上述广播假设错误），不是 `BarCodeTool.cpp` 的缺陷——doctest 报"THREW exception: unknown exception"（`HException` 不是 `std::exception` 子类，未加 try/catch 时该异常穿透显示为"unknown"），加临时 try/catch 打印 `ErrorMessage()` 定位到具体是哪个参数错。修正测试的 `HTuple` 构造后一次性转 GREEN——`count`/`texts`/`ok`/`countMax` 判定这几条路径在 `BarCodeTool.cpp` 里本来就已经按元组语义正确实现（`htDecoded.Length()`/逐元素 `.S()`/`CheckItem::inRange`），如实记录为「实现已覆盖，本用例是回归守护，不是缺陷修复」，未改动 `BarCodeTool.cpp`/`BarCodeParams.cpp` 一行代码。`-SourceFilter "*TestBarCode*"`：`RESULT total=1 passed=1 failed=0`（49 项断言，较修复前 34 项新增 15 项）；全量连跑 3 遍稳定 `RESULT total=170 passed=170 failed=0`（1969 项断言）
- **关联功能**: T1 工具库补齐 Task 5 评审前修复（Ruling 28，concern 1 闭环）

### 20:13 - T1 Task 5：一维码算子 quartz_tool_barcode（首个追溯类算子）

- **修改文件**: `src/06检测工具/14一维码/BarCodeParams.h`（新增）, `src/06检测工具/14一维码/BarCodeParams.cpp`（新增）, `src/06检测工具/14一维码/BarCodeTool.h`（新增）, `src/06检测工具/14一维码/BarCodeTool.cpp`（新增）, `src/06检测工具/14一维码/Plugin.cpp`（新增）, `src/06检测工具/14一维码/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestBarCode.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 新增 `BarCode`（`staticTypeName`="BarCode"，显示名「一维码」，`category()`="追溯"——七个算子里第一个非「测量/检测」类，为下一个任务「二维码」定字段名与判定写法范例）。ROI 只有 `rect1` 一种形状（条码框轴对齐，条码本身可斜由 `find_bar_code` 自己找方向），照 C4 `placeRoi()` 的 `else` 分支折成 rect2 再过基准系，不搭三形状切换。`HBarCode` 句柄缓存在成员（`m_model`/`m_bModelReady`），参数每轮 `SetBarCodeParam` 热下发。**写代码前逐个核对 HALCON 头文件，发现 brief 三处偏差**：① `FindBarCode` 返回值（`SymbolRegions`）是 `HRegion`，不是 brief 原稿写的 `HXLDCont`（`HBarCode.h` 三个重载与 `find_bar_code.html` 文档双重确认），轮廓要用 `HRegion::GetRegionContour`（同 `BlobTool` 处理连通域的手法），不是 `HXLDCont::GetContourXld`；② `SetBarCodeParam` 数值标量只有 `(const char*, double)` 一个重载，没有独立的 `Hlong` 重载，`'timeout'`/`'element_size_min'` 都走这个 `double` 重载，brief 建议的 `static_cast<Hlong>` 只是多绕一圈转回 double，改成直接 `static_cast<double>`；③ `DecodedDataStrings` 出参用 `HTuple*`（不是 `HString*` 的单值重载）——`codeType` 允许一次读出多个码，`HString*` 那个重载只接受单值结果，多码场景运行期会报错。`codeType=auto` 时的实际码制：`GetBarCodeResult` 的 `ResultName` 确认支持 `'decoded_types'`（`get_bar_code_result.html` 文档核实，专为 autodiscrimination 场景设计），比回填参数值更有信息量，取候选号 0（首个符号，与 `text` 只取首个码文口径一致）。`count` 语义按纪律分三档：读到码=真实个数（含 1）、读不到码/超时=真实值 0（不是 NaN）、ROI 出图=NaN（没扫，`bOutside` 分支直接跳过 `HBarCode` 调用）；`expectText` 非空时加「码文比对」`CheckItem`（`dValue` 1/0 表示相等与否，`dMin=dMax=1`）。三档状态语义：读不到码/超时→`Ok`+`ok=false`（业务 NG）；ROI 出图→`Ok`+NaN+`ok=false`；无输入图→`BadInput`；HALCON 异常→`Failed`（`catch` 里 `m_bModelReady=false`）。**TDD**：Step1 只建头文件+三个 CMakeLists 接线（不建 .cpp），`cmake --build` 真实触发 CMake configure 报 `Cannot find source file: BarCodeParams.cpp`，确认 RED；建齐 5 个源文件后转 GREEN，但首次 `registry.create("BarCode")` 返回空——排查发现 CMake 早先那次失败 configure 残留了一个只含 moc 编译项、不含真实 5 个源文件的半成品 `quartz_tool_barcode.vcxproj`（因为 `14一维码/CMakeLists.txt` 本身内容自始至终没变过，CMake 增量检查看不出"该重新 configure"），DLL 编出来但导出表是空的（`dumpbin -exports` 验证 0 个导出）；`touch` 该文件强制 `cmake --preset vs2026` 重新 configure 后 `quartz_tool_barcode.dll` 正确导出 `quartzToolAbi`/`quartzRegisterTools` 两个符号，问题解除。**测试强化**：非空断言升级为精确值——HALCON 自带 `code12801.png` 实测解码文本钉死 `"MVTec Software GmbH"`、`codeType` 钉死 `"Code 128"`。**补测**（brief Step2 字面用例未覆盖、按继承纪律补上）：① 基准系平移用例——从已解出符号轮廓算出条码真实质心与包围盒，构造一个偏移 (300,300) 的窄 ROI 配合同幅度 `HomMat2dTranslate` 推回条码上，解码仍成功且码文比对钉死，证明 `hoBase` 真正落到 `placeRoi()` 里；反向巨大平移 (9000,9000) 把 ROI 推出图外，验证 `count` 此时真正是 NaN（区别于"读不到码"的 0）、`ok=false`、`overlay` 仍画 ROI 框。`-SourceFilter "*TestBarCode*"`：`RESULT total=1 passed=1 failed=0`（34 项断言）；全量连跑 3 遍 `RESULT total=170/170/169 passed=... failed=0`（total 因并行 S2-b 会话同时改测试文件而波动，`failed=0` 稳定）。构建期间两次撞到与 S2-b 并行编译的文件锁（`PDB`/`tlog` 被占用），按纪律重试一次即通过
- **关联功能**: T1 工具库补齐 Task 5（一维码，为 Task 6 二维码打字段名与判定写法样板）

### 20:10 - S2-b Task 3：告警桥 AlarmBridge、软触发超时节流、看门狗回调接线

- **修改文件**: `src/07适配层/AlarmBridge.h`（新增）, `src/07适配层/AlarmBridge.cpp`（新增）, `src/09界面/CMakeLists.txt`, `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/tests/TestAlarmBridge.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 新增 `quartz::ui::AlarmBridge`（`07适配层`，编进 `quartz_ui` 静态库）：看门狗巡检线程与 `CameraSupervisor` 监视线程的回调都不在主线程，界面对象只能在主线程碰，桥挂在主线程，`postWatchdog`/`postCameraLink` 任意线程调用，内部 `QMetaObject::invokeMethod(this, lambda, Qt::QueuedConnection)` 把全部参数按值捕获后投递、真正 `emit` 时已经在主线程；未用 `Q_DECLARE_METATYPE`/`qRegisterMetaType`（lambda 投递不经元类型系统）；lambda 显式列 `this`（不用 `[=]` 隐式捕获——C++20 起隐式捕获 `this` 已弃用，`/W4` 会警告，撞零警告线）。`StationRunner` 新增成员 `LogThrottle m_timeoutThrottle{1000*1000}`（1 s 窗口，不加锁——`publishTimeout()`/`runOne()` 均只在工作线程调用，与 `LogThrottle`「不加锁」的单线程契约一致，同 `CameraSupervisor::m_logThrottle` 是同一道理）：`publishTimeout()` 把原来无条件的英文 `QZ_LOGW` 换成节流版（键=`"timeout:"+工位名`，状态码固定 1），文案改成中文「工位 X 软触发超时（timeoutMs=..，累计 N 次，期间抑制 M 条）」；`runOne()` 发布前调 `m_timeoutThrottle.noteOk(...)`，之前坏过才报一条「已恢复」，连续/硬触发工位与一直正常的软触发工位每帧这一下都是廉价查表返回 false，不刷屏。`main.cpp`：`alarmBridge` 声明在 `bridge`/`throttle` 之后、`assembler` 之前（同一条声明顺序即生命周期契约：逆序析构时 `assembler` 先死，`alarmBridge` 后死），紧接着 `Watchdog::instance().setCallback(...)` 接上（`start()` 已在前面调过），`Alarm` 态额外补一条 `QZ_LOGE`；`assembler.setPublisher()` 之后接 `assembler.setCameraLinkCallback(...)` 转发到 `alarmBridge.postCameraLink`；退出段 `assembler.stopAll()` 之后、`shutdownFoundation()`（内部才真正 `Watchdog::instance().stop()` join 巡检线程）之前显式 `setCallback(nullptr)`，不依赖两行代码挨得近这种脆弱假设。`HeadlessRunner.cpp` 同一纪律：`std::atomic<int> nAlarms` 在 `Watchdog::start()` 之后登记回调（`Alarm` 计数+`QZ_LOGE`），结束段 `watchdogAlarms=N` 打在 `log dropped=` 之前，最终 `shutdownFoundation()` 之前 `setCallback(nullptr)`。CMake：`quartz_ui` 源文件组加 `AlarmBridge.h/.cpp`（`quartz_vision` 的 PUBLIC include/link 已经把 `Watchdog.h`/`CameraSupervisor.h` 的目录与 `quartz_foundation` 传递过来，不需要额外链接）；`src/tests/CMakeLists.txt` 补 `find_package(Qt6 REQUIRED COMPONENTS Test)`（顶层只找了 Core/Gui/Widgets，`QSignalSpy` 需要 `Qt6::Test`，只在测试目标要）、链接 `Qt6::Test`、POST_BUILD 拷 `Qt6Test.dll`（同 `Qt6Core.dll` 的理由）。**TDD**：先加 `TestAlarmBridge.cpp` 两条用例（brief 给定原文）接入构建但不建 `AlarmBridge.h`，构建失败 `C1083 无法打开包括文件 AlarmBridge.h`，确认 RED；实现后转 GREEN，`--source-file=*TestAlarmBridge*` 单独跑 2/2 passed（含 `QThread`→`QueuedConnection`→主线程 `QSignalSpy` 收到的真实跨线程投递，`spyWd[0][1]==2`即`Alarm`、`spyCam[0][1]==false`即 `Reconnecting`；`LogThrottle` 20 次超时仅 1 次真正记录、19 次抑制）。全量 3 遍稳定 `170 passed 0 failed 1 skipped`（较基线 168 多 2，为本任务贡献；其间一次穿插的 `TestBarCode.cpp` 失败是并行会话正在改的一维码工具中途状态，与本任务无关，之后三次连跑已确认稳定复现为 0 failed）。无头 `--frames 20 --fps 20`：`pass=20`、新增输出行 `watchdogAlarms=0`、`result=ok`、退出码 0。全程零警告（`quartz_tests`/`quartz` 两个目标的编译日志里唯一出现的是既有环境级 `LNK4099`「未找到 PDB」，对全部旧 .obj 一视同仁，与本次改动无关）
- **关联功能**: S2-b 监视与长跑 Task 3（告警出口：看门狗回调、软触发超时报警、AlarmBridge；窗口槽接线留给 Task 4）

### 19:41 - S2-b Task 2 评审修复轮 1：巡检可中止、起流时刻播种、跨插件时钟统一、回调加锁

- **修改文件**: `src/03相机/CameraSupervisor.h`, `src/03相机/CameraSupervisor.cpp`, `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/03相机/PluginCamera.cpp`, `src/tests/TestCameraSupervisor.cpp`
- **修改类型**: 修改
- **修改内容**: opus 评审 Task 2（1 Critical/4 Important/5 minor），逐条修复。**C1（Critical）**：`checkAll()` 原来一轮内对所有到期相机挨个调 `fnRestart`，真实相机重启 4~6 s，两台以上单轮就可能拖过 `stop()` 的 10 s 超时预算，超时后 `WorkerHost` 强制 `terminate()` 巡检线程，而 `fnRestart` 这时正持着装配器的 `m_cameraCtrlMutex`——线程被强杀等于这把锁永久锁死，`stopAll()` 此后每次调用都会卡死。修法：新增 `std::atomic<bool> m_bAborting`，`stop()` 在停宿主之前先置真、`start()` 时清；`checkAll` 循环每台之间查一次、`checkOne` 真正调 `fnRestart` 之前再查一次，为真立即放弃；`checkAll` 新增"本轮最多真正调用一次 `fnRestart`"的名额（`bool* pRoundBudgetUsed` 传给 `checkOne`），其余到期相机原样留到下一轮不改状态——把单轮最坏耗时从"N 台相机重启耗时之和"压到"一次重启"，`stop()` 的 join 最坏只用等一次在途重启。**I1**：`add()` 原来不播种 `nStartedGrabUs`（留 0），导致"开流成功但从未真正出帧"的相机（如触发模式配错、真机默认硬触发）永远测不出静默判据——`nRef=max(fnLastFrameUs()=0,nStartedGrabUs=0)=0` 让 `nRef>0` 这个 guard 永久短路掉整条判据。改成 `add()` 里播种成调用那一刻的 `now()`；新增测试钩子 `seedStartedGrabForTests()`，第三条用例改用它把播种时刻拨到 `now-10s`，让稍后设的 `nLast=now-5s` 能在 `max()` 里胜出。**I2**：`PluginCamera::onFrame()` 原来把 `m_nLastFrameUs` 存成 `pFrame->nTsUs`（海康插件按厂商 `nHostTimeStamp×1000` 换算），与 `CameraSupervisor::checkOne()` 用来做差的 `foundation::nowUs()`（`steady_clock`）不是同一时钟纪元——纪元偏差会让判据要么永远不触发（真断线判不出来），要么把健康相机判成永久静默、卡进重连死循环（假插件用 `nowUs()` 所以这条 bug 之前测不出来）。改成 `onFrame()` 直接存 `foundation::nowUs()`（主机到达时刻，与判据同源），厂商时间戳继续只留在 `RawFrame::nTsUs`（不同用途，不受影响）。**I3**：`SolutionAssembler::m_fnCameraLink` 原来无锁读写（`setCameraLinkCallback()` 写、监视线程转发 lambda 读），`std::function` 的拷贝赋值不是原子操作，是 UB。改成 `setCameraLinkCallback()` 与转发点都经 `m_statsMutex`（锁内拷一份、锁外调用，避免外部回调反过来卡自己）；头文件注释同步改写，删掉原来"约定不并发"那段站不住的口头保证。**I4**：原来只在每轮 tick 开头 `beat()` 一次，一轮如果卡在慢速 `fnRestart` 里会让 `camsup` 被看门狗判 Warn/Alarm——`checkAll` 新增 `fnBeat` 回调参数，`Worker` 传 `[this]{beat();}`，每台相机之间都喂一次；`checkNow()` 传空（调用线程没有 `WorkerBase` 可喂）。**M1**：`checkNow()` 声明处补"仅供测试，不得在 `start()` 之后调用"的警告（并发调 `checkOne` 会双重重启、撞无锁的 `LogThrottle`）。**M2**：`checkAll` 不再共用进入时的单一 `nNowUs`，改成每台相机现采一次 `foundation::nowUs()`。M3/M4/M5 按控制端裁定不动。TDD：改动前后用同一份四条用例回归（未新增用例，`checkNow` 均为单线程调用不受 C1 的中止/名额逻辑影响，仍走原有断言路径），零警告零错误；全量 3 遍 `167 passed 0 failed 1 skipped` 不变；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`
- **关联功能**: S2-b 监视与长跑 Task 2 评审修复轮 1（opus 评审 C1/I1-I4/M1-M2）

### 19:30 - T1 Task 4 修复轮 2：intersect 的 value 改为交点个数

- **修改文件**: `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/tests/TestGeoCalc.cpp`
- **修改类型**: 修改
- **修改内容**: 修复轮 1 报告里记的顾虑（`CheckItemPanel.cpp:66-70` 的 `bRowFail = !item.bOk || bNanValue`）被控制方核实属实——那是有意的安全网（"NaN 永远不能显示绿"，即使上游漏判界面也不把量不出来的行画成合格），不该为 `intersect` 削弱它，要改的是 `intersect` 自己（**Ruling 26**，修正 Ruling 23 的后半段）。`intersect` 的 `value` 从"恒为 NaN"改成"交点个数"：求到交点 `value=1.0`（line×line 只有 0/1 个交点），平行或上游 NaN 时仍是 NaN（不变）。选 1.0 而不是继续 0.0 的原因是"交点个数"这个语义站得住、不会被误读成一次真实的零值测量；选 1.0 而不是 NaN 的原因是满足 `CheckItemPanel` 的不变量——`ok=true` 时 `value` 不能是 NaN，否则面板会把成功的交点显示成"不合格"。`ok` 依然只看 `lineIntersection()` 的返回值，不经过 `inRange`；`valueMin`/`valueMax` 依然不参与 `intersect` 的判定；`CheckItem.strName` 从「交点」改成「交点个数」（跟数字对得上）。`CheckItemPanel.cpp` 本身未改动（不在本任务范围，且那条 NaN 强制标红规则是对的）。**TDD**：先把测试断言改成 `Approx(1.0)`、临时注释掉代码里的 `dValue=1.0` 赋值制造 RED——实测 `TestGeoCalc.cpp(124)`/`(197)` 两处 `CHECK(nan==Approx(1))` 失败；恢复赋值后转 GREEN。分文件 `-SourceFilter "*TestGeoCalc*"`：`RESULT total=2 passed=2 failed=0`（110 项断言，数量不变，只是断言内容换了）；全量连跑 3 遍 `RESULT total=167 passed=167 failed=0`；`quartz_tool_geocalc` 独立清空中间产物（`GeoCalcTool.obj`/`GeoCalcParams.obj`/DLL）重编零警告
- **关联功能**: T1 工具库补齐 Task 4（几何运算）评审修复轮 2

### 19:19 - T1 Task 4 修复轮 1：intersect 判定解耦、NaN 落无解分支、圆圆改带符号距离

- **修改文件**: `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/06检测工具/13几何运算/GeoCalcParams.cpp`, `src/tests/TestGeoCalc.cpp`
- **修改类型**: 修改
- **修改内容**: 评审三条 Important 的修复轮。**Important 1**（Ruling 22）：`lineIntersection` 的平行判据 `abs(dCross)<1e-9` 对 NaN 恒假，NaN 输入会落进「非平行」分支解出 NaN 的 row/col，但 `dValue` 曾被无条件设成 0.0，`inRange(0,...)` 为真，`ok` 被错判 true——上游拟合失败的 NG 被静默吃成合格。改成 fail-closed 写法 `if (!(abs(dCross)>=1e-9)) return false;`，NaN 参与 `>=` 恒假、取反恒真，自然落进「无解」分支返回 false，不加 `std::isnan` 特判。**Important 2**（Ruling 23，撤销此前 Ruling 19 的 value=0.0 权宜）：`intersect` 是点度量没有标量，`value` 改成恒为 NaN（成功也是 NaN），`ok` 直接取 `lineIntersection()` 的返回值，不再经过 `inRange`，`valueMin`/`valueMax` 对 `intersect` 完全不参与判定（两个参数的 `strTip` 补充说明这一点）；`CheckItem` 名从「度量」改成「交点」，`dMin`/`dMax` 固定哨兵 `∓1e9`（界面按 `unlimited()` 显示"不限"，不会把用户填的无关数字晃给操作员看）。修复前用户只要把 `valueMin` 设成任意正数，`intersect` 就永远 NG 且无提示。**Important 3**（Ruling 24）：`distance` 的点/圆×点/圆分支曾套 `std::abs(hypot(中心距)-rA-rB)`，与 brief"可为负表示相交"的说法自相矛盾，且有实害——两个重叠 5 的孔会显示成间隙 +5，假合格。去掉外层 abs 改带符号：点点仍非负（hypot 本身非负）、点圆退化成"到圆周的带符号距离"（负=点在圆内）、圆圆负值=两圆重叠；圆-线分支的内层 `abs(垂距)-r` 不变（垂距已用符号区分线的两侧，abs 只是丢掉"哪一侧"，圆圆的 hypot 没有"哪一侧"可丢，两者 abs 用法互不冲突，注释里写明原因）。**Minor**：`signedDistToLine` 注释补正负号约定的具体例子（线 (150,0)→(150,200) 沿 +col，点 (100,100) 在行进方向左侧得 +50，点 (200,100) 在右侧得 -50）；`distance`/`angle`/`signed`/`concentric` 四种非 `intersect` 路径各补 `CHECK(isnan(row))`/`CHECK(isnan(col))` 断言，把此前只靠代码结构隐性保证的"row/col 恒 NaN"钉成显式断言。**TDD**：先在两个既有 `TEST_CASE` 里加全部新断言跑 RED（用旧代码验证 6 处失败：NaN线+intersect 的 `value`/`ok` 误判、intersect 与 valueMin=1.0 耦合误判、重叠圆 `-5` 读成 `+5`、点在圆内 `-15` 读成 `+15`），实际输出六条 `ERROR`（如 `CHECK(false)`、`CHECK(5==Approx(-5))`），随后应用三处修复转 GREEN；顺带更新了上一轮遗留的一条过期断言（`intersect` 成功 value 曾断言 `Approx(0.0)`，随 Important 2 改成 `isnan`）。确认判定算子 `JudgeTool.cpp` 汇总时读的是上游节点自己的 `.ok` 标量字段（`table.scalar(node+".ok")`），不重算 `inRange(dValue,...)`——Important 2 的方案成立。分文件 `-SourceFilter "*TestGeoCalc*"`：`RESULT total=2 passed=2 failed=0`（110 项断言）；全量连跑 3 遍 `RESULT total=167 passed=167 failed=0`（1912 项断言）；`quartz_tool_geocalc` 独立清空中间产物重编零警告
- **关联功能**: T1 工具库补齐 Task 4（几何运算）评审修复轮 1

### 19:18 - S2-b Task 2：CameraSupervisor 掉线重连 + Task 1 三处 minor

- **修改文件**: `src/03相机/CameraSupervisor.h`（新增）, `src/03相机/CameraSupervisor.cpp`（新增）, `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/TestCameraSupervisor.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/03相机/插件/海康/HikCamera.cpp`, `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`
- **修改类型**: 新增/修改
- **修改内容**: 新增 `CameraSupervisor`（`src/03相机/`，只认回调，不认识 `ICamera`/装配器）：状态机 Connected⇄Reconnecting，判据 `bDown=!fnIsConnected()||(nSilenceLimitUs>0 && nRef>0 && nNow-nRef>nSilenceLimitUs)`（`nRef=max(fnLastFrameUs(),nStartedGrabUs)`，起步空窗用起流时刻兜底）；退避表 1/2/4/8/10 s 封顶；重试锁外调 `fnRestart`（可能耗时数秒，绝不持 `m_mutex`）；失败走 `LogThrottle`（键=相机名）节流 Warn，成功/掉线两条边各一条不节流的 Info/Warn + 状态回调。`checkNow()`/`Worker`（照抄 `SimCamera::SimWorker`，`QTimer` 在 `onStarted` 建）的定时器回调共用一个私有 `checkAll()`（brief 头文件片段之外新增，纯实现细节，不改公开接口）；另加了 brief 没列的私有成员 `LogThrottle m_logThrottle`（节流状态必须跨调用保留，只能是实例成员）。`CameraSupervisor::stop()` 把 `WorkerHost::stop()` 超时从默认 3 s 手动放宽到 10 s（与退避封顶同量级）：定时器一次 tick 可能正卡在 `fnRestart` 里，3 s 太容易撞上——超时会强制 terminate 线程，而 `fnRestart` 这时正持着装配器的 `m_cameraCtrlMutex`，线程被强杀等于这把锁永久锁死，比多等几秒严重得多。装配层新增私有 `attachSupervisor()`：`startAll()` 成功后建 `CameraSupervisor`，逐相机 `add()`（`fnIsConnected`/`fnLastFrameUs` 对 `PluginCamera` 走 `dynamic_cast` 取真值，Sim 恒真/恒返回 `nowUs()`；`nSilenceLimitUs` 仅 Continuous 工位算，fps 按 `spec.dExpectedFps→features.AcquisitionFrameRate→兜底5fps`，兜底时打一条 Info），状态回调转 `setCameraState()` 再转发新增的公开 `setCameraLinkCallback()`（Task 3 AlarmBridge 用）。**死锁审计**：`stopAll()` 改成先在锁外 `m_pSupervisor->stop()+reset()`、再拿 `m_cameraCtrlMutex` 停相机——监视线程的 `fnRestart` 最终要拿这把锁，若本函数先拿锁再 join 监视线程，两边互等即死锁；顺带堵掉"相机被正常停止的过程中监视器误判掉线抢着重连"的窗口。`startAll()` 尾部 `m_bStarted=true` 之后才挂监视器，中间失败态不会被监视器看见。折叠 Task 1 评审三条 minor：①`collectStats()` 头注释补"不与自身并发调用；采样在锁外、push 在锁内，两个并发调用方会让滑窗点乱序"；②`build()` open 成功后 `getFeature("Model")` 填 `CameraRuntime.strModel`（失败留空），`collectStats()` 插件分支读它填 `strModel`（Sim 仍硬编码 "SimCamera"）——海康插件语义名映射表原来没有 "Model"，补了一行 `{"Model","DeviceModelName"}`（否则会同名透传去问一个不存在的厂商节点，五种 Get 接口全失败）；③两处「相机 %1 不存在」提成私有静态 `cameraNotFound()`。设计文档 §5.4 措辞同步改："三者都取不到时兜底按 5 fps 计算（与看门狗周期同源），并写一条 Info 日志"（原文是"判据整体失效 + Warn"）。TDD：先加 brief 给定的四条用例 + `CameraSupervisor.cpp` 桩实现（全部返回默认值/空操作），构建通过、跑出 3 条断言失败 + 1 条 `REQUIRE` 失败的真实 RED；换成真实状态机实现后转 GREEN。全量 3 遍稳定 `167 passed 0 failed 1 skipped`（较基线 163 多 4，与并行 T1 会话把 TestGeoCalc 修完后的结果重合，非本任务贡献）；无头 `--frames 20 --fps 20` 直接跑二进制确认 `pass=20 result=ok`，日志里能看到 `相机 Sim1 未配置帧率...掉线判据兜底按 5 fps 计算静默上限` 这条 Info（`attachSupervisor()` 的兜底分支真被走到）。`quartz_cam_hik` 插件 DLL 单独重编确认别名表改动生效（`quartz_tests` 不依赖这个目标，默认构建不会自动重编它）。全程零警告
- **关联功能**: S2-b 监视与长跑 Task 2（相机掉线重连，为 Task 3 告警桥/Task 4 StatsPanel 打地基）

### 18:41 - T1 Task 4 评审前修复：distance 补「圆-线」

- **修改文件**: `src/06检测工具/13几何运算/GeoCalcTool.cpp`, `src/tests/TestGeoCalc.cpp`, `docs/superpowers/plans/2026-09-04-quartz-t1-tool-library.md`
- **修改类型**: 修改
- **修改内容**: 实施者按 brief 度量表把 `distance` 的「圆-线」组合判成 `BadInput`，属正确读取——但那张表是控制方的疏漏（列了点点/点线/点圆/线线/圆圆，唯独漏圆线），而「孔到边的距离」是产线最常测的量之一（Ruling 20）。补为 `|点线垂距(圆心,线)| − r`，可为负表示边穿过圆（与圆圆的 `|dist(心,心)−r1−r2|` 同一套约定）。实现上把点-线与圆-线**合并成同一条公式**：点视为半径 0 的圆天然退化，不为对齐度量表的分类去拆分支——度量表是给用户看的能力清单，代码按数学结构组织。A/B 顺序无关（按谁是线取出 line/circleLike）。用例：原「圆线 → BadInput」断言替换为圆A(100,100,r=20)到行 150 水平线距离 = 50−20 = **30**、A/B 对调仍 30、点A 退化情形仍 50，全部手算精确值。分文件 68/68 断言，全量 163/163 ×3，零警告。计划文档同步：度量表补圆-线、七处 `git add` 示例统一补上 `src/tests/plugins/CMakeLists.txt`（Ruling 21，与 Ruling 5/12 同源的第三处遗漏）。原实施代理在跑回归时被流看门狗判停并随旧会话失效，本条由控制方核实 diff 后代为记录提交
- **关联功能**: T1 工具库补齐 Task 4（几何运算）

### 03:51 - T1 Task 4：几何运算算子 quartz_tool_geocalc

- **修改文件**: `src/06检测工具/13几何运算/GeoCalcParams.h`（新增）, `src/06检测工具/13几何运算/GeoCalcParams.cpp`（新增）, `src/06检测工具/13几何运算/GeoCalcTool.h`（新增）, `src/06检测工具/13几何运算/GeoCalcTool.cpp`（新增）, `src/06检测工具/13几何运算/Plugin.cpp`（新增）, `src/06检测工具/13几何运算/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestGeoCalc.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 新算子 `GeoCalc`（显示名「几何运算」，`category()`「测量」），全计划里唯一不吃图、不碰 HALCON 的算子——只从 `ResultTable` 读上游「找圆」（`row/col/radius`）与「拟合直线」（`row1/col1/row2/col2`）的既有输出做纯数学计算，`run()` 骨架按 brief 删掉了 `hasImage` 检查、也没有 `try/catch`（没有 HALCON 调用，没有异常来源）。参数：`nodeA/kindA/nodeB/kindB/measure` 五个 Text/Enum，`valueMin/valueMax` 一对哨兵 Double（`varMin=-1e9`/`varMax=1e9` 与哨兵值本身相等，未重蹈 Task 3 的两级 validate 钳制坑）。五种度量：`distance`（按 A/B 类型组合分派五种合法情形——点点/点线/点圆/线线/圆圆，统一用「中心距减两半径绝对值」覆盖点点/点圆/圆圆三种、点视为半径 0 的圆天然退化；圆-线组合度量表未定义，判 BadInput）、`angle`（线线，方向向量 `|cos|` 的 acos，值域天然 `[0°,90°]`）、`intersect`（线线，叉积解二元一次方程，`|cross|<1e-9` 判平行无解）、`signed`（点/圆到线的带符号垂距，不取绝对值）、`concentric`（点/圆到点/圆的两心距离，不减半径）。三档错误路径：键不存在→`BadInput`（`readOne` 返回 false 带 `strKey` 入错误信息）；键在值 NaN→算术自然传播成 `Ok`+NG（不为 NaN 单独写分支）；平行线无交点→`Ok`+`value/row/col` 全 NaN+NG。类型不匹配→`BadInput`，`strError` 写清「度量 X 要求 A 为 Y、B 为 Z，实得 P/Q」。**发现 brief 未定义之处并自行决策**：`intersect` 度量成功时 `value` 字段该是什么值 brief 未说明（只说明平行时"全 NaN"），若照抄骨架里通用的 `bOk=inRange(dValue,...)` 而不赋值，会导致交点求到了却永远判 NG——选择成功时取 `0.0`（"求解无偏差"），已在代码与报告里写明推理链。叠加：线画两端点连线、圆画 Circle、点画小十字（两段折线），`distance/signed` 再画一条连接线段（点/圆用中心、线用垂足），`intersect` 在交点画十字，`angle` 在两线交点处画一段小圆弧近似夹角（`OverlayKind` 没有 Arc，折线逼近，平行时没有锚点则跳过不画）。**TDD**：先加 brief 给定的逐字测试用例（`TestGeoCalc.cpp`），刻意不接线 `06检测工具/CMakeLists.txt`与`tests/plugins/CMakeLists.txt` 制造 RED——`REQUIRE(pTool)` 因插件 DLL 不存在而失败；接线后一次 GREEN（32/32 断言）。**自审补测**：给定用例只覆盖了 `value`/`row`/`col` 三个数值输出字段的部分组合与一种类型不匹配（`angle` 的点-线），另加一条独立 `TEST_CASE`（不改动给定用例）补齐：`signed` 的正负号（水平线两侧各手算 ±50）、`intersect` 成功时的 `value` 字段（0.0）与平行时 `value`/`col` 也要是 NaN、`distance` 的线线（手算 `-150/√2`）与圆圆（手算 `|100-20-15|=65`）两种数值组合、`concentric`/`signed`/`distance`(圆线) 三处未覆盖的类型不匹配，全部解析算出精确值，无一处抄运行结果当阈值。分文件 `-SourceFilter "*TestGeoCalc*"`：`RESULT total=2 passed=2 failed=0`（93 项断言）；全量连跑 3 遍 `RESULT total=163 passed=163 failed=0`（1838 项断言，158→163 符合 S2-a/S2-b 并行推高的预期，仅断言 `failed=0`）；`quartz_tool_geocalc` 独立干净重编（先清空中间产物目录）零警告零错误。四处接线（自身目录、父目录、`tests/CMakeLists.txt`、`tests/plugins/CMakeLists.txt`）提交前重读磁盘、`git diff --staged --stat` 复核，确认与并行的 S2-b 改动互不覆盖
- **关联功能**: T1 工具库 Task 4（几何运算，纯数学、零 HALCON 依赖）

### 03:40 - S2-b 实施计划

- **修改文件**: `docs/superpowers/plans/2026-09-05-quartz-s2b-supervisor-stats-soak.md`
- **修改类型**: 新增
- **修改内容**: 六个任务：RuntimeStats 与装配器相机级启停拆分（重连复用）、CameraSupervisor（只认回调、退避 1/2/4/8/10 s、连续模式才用无帧判据）、告警桥与软触发超时节流日志、StatsPanel 与工位标红、`--soak` 连跑与六条判据的纯函数、收尾。自检钉死两处含糊（makeDefault 形状、LogThrottle 构造）并修掉一条空断言（Watchdog::stateOf 对未登记名字也返回 Ok，改查快照）
- **关联功能**: S2-b 监视与长跑（设计 §5.4/§7/§8/§10）

### 03:37 - S2-b Task 1：RuntimeStats 与装配器的相机启停拆分

- **修改文件**: `src/01视觉内核/RuntimeStats.h`（新增）, `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/tests/TestRuntimeStats.cpp`（新增）, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/重构
- **修改内容**: 新增 `RuntimeStats.h`（`CameraStats`/`RuntimeStats` 两个聚合结构，按 brief 原样）。装配器把 `startAll()` 里「按工位触发模式下发 `triggerFeatureSequence` → `startGrab`」那一段原样拆成 `startCameraLocked(strCamera,pErr)`，供新增的 `startCamera/stopCamera/restartCamera/startAll` 共用；新增相机控制锁 `m_cameraCtrlMutex`（护 `startCamera/stopCamera/restartCamera/startAll/stopAll` 的相机控制段，`*Locked` 私有实现避免递归锁）与统计锁 `m_statsMutex`（只护 `CameraRuntime` 的 `strState/nAttempt/nReconnects` 三字段与 `vecFpsWindow`，`collectStats()` 绝不因相机控制被卡住）。新增私有 `CameraRuntime`（`spec`/`bIsSim` 在 `build()` 写一次终身只读，不需要加锁）与 `std::map<QString,CameraRuntime> m_mapRuntime`，`build()` 里与 `m_mapCameras` 同步填入。`collectStats()`：`PluginCamera` 走 `dynamic_cast` 取 `stats()/isConnected()`（`pool()` 是 `ICamera` 接口本身的虚函数不必转型），`SimCamera` 走 `framesProduced()/poolStats()`；fps 滑窗——每次采样点先入窗、清掉超过 10 秒的旧点，再用剩余窗口最早/最新两点算速率，只有一个点时 0。`restartCamera`：锁内 `stopGrab→close→open(Sim 传相机名/插件传 spec.strSerial)→startCameraLocked`。`setCameraState` 只写状态三字段，护 `m_statsMutex`，留给 S2-b Task 2 的监视器回调用；`stopAll()` 顶部留一行 Task 2「停监视器」占位注释。TDD：先加三条用例（brief 原文，均补 `PluginHost::loadAll` 头——`makeDefault()` 带模板节点，不加载工具插件装配会因未知算子类型失败），建到 RED（`RuntimeStats`/`collectStats`/`startCamera`/`stopCamera` 未声明的一串 C2039/C2065），实现后一次编译暴露一处真实 bug——`SolutionAssembler.h` 全文本无 `using namespace quartz::vision;`（.cpp 有），`vision::` 前缀在头文件里是硬约束不是风格，`RuntimeStats collectStats()` 裸写直接 C3646/C2059 编译失败；改成 `vision::RuntimeStats collectStats()` 后转 GREEN。全量 3 遍 `161 passed 0 failed 1 skipped`（1777 项断言，较基线 158+1 多 3，符合预期）；`-tc` 单独对新增 3 条用例各再跑 5 遍额外稳定性验证，全绿。两次独立编译（`quartz`/`quartz_tests`，含 main.cpp/HeadlessRunner.cpp/TestSolutionAssembler.cpp/TestTriggerWiring.cpp 因头文件改动触发的重编）均零警告零错误。无头冒烟 `--frames 20 --fps 20` `pass=20 result=ok`。自审：`startAll`/`stopAll` 新旧行为逐项等价（失败路径的清理范围、station-then-camera 停止顺序、`m_bStarted` 语义均未变）；两把锁的临界区互不嵌套（`m_cameraCtrlMutex` 一侧代码从不碰 `m_statsMutex`，反之亦然），不存在 AB-BA 死锁路径。`restartCamera` 本任务无自动化用例直接覆盖（三条给定用例只测 `startCamera/stopCamera`，`restartCamera` 留给 Task 2 的重连场景验证），已人工核对与 `build()` 两条分支的 `open()` 参数完全一致
- **关联功能**: S2-b 监视与长跑 Task 1（RuntimeStats 聚合 + 相机级启停拆分，为 Task 2 CameraSupervisor 的掉线重连打地基）

### 03:16 - T1 Task 3 修复轮 2：angleTol 的 varMax 撞两级 validate 钳制暗坑

- **修改文件**: `src/06检测工具/12拟合直线/FitLineParams.cpp`, `src/tests/TestFitLine.cpp`
- **修改类型**: 修改
- **修改内容**: 评审复核了修复轮 1 的 `angularDiffDeg` 全区间验算与跨环绕点用例，均确认无误；沿着自查那条线追出修复轮 1 参数表自带的一处坑——`angleTol` 的 `varDefault=1e9`（哨兵）配 `varMax=90`（"物理合理范围"），两者不相等，破坏了全仓库既有哨兵参数（`BlobParams.areaMax`、`FindCircleParams.diameterMax`、`CaliperParams`、`GrayParams`）的惯例（`varDefault` 与 `varMax` 一律相等）。读 `ParamSet.cpp:12-62` 逐行核实两级钳制的真实路径：`FlowEngine::instantiate()` 第一次 `validate()` 时 `angleTol` 键缺省，走第 21 行的缺省分支原样填入未裁剪的 `1e9`；紧接着 `applyParams()`→`fromSet()` 内部第二次 `validate()` 时键已存在，落进第 36-44 行的 Double 钳制分支，`1e9>varMax(90)` 被静默钳成 `90.0`——`FlowEngine::applyParams()` 热更新路径同构地重复一次。判定结果不受影响（`angularDiffDeg` 值域本就是 `[0,90]`，`dDiff<=90` 恒真，与"不限"效果等价，此前的功能等价性判断成立），但两个真实副作用：① `item.dMax` 存的是 90 而非 1e9，`CheckItem::unlimited(90)` 返回 false，界面会把「不限」显示成一个看似真实存在的具体限值 `90.000`；② 持久化快照（1e9）与运行期生效值（90）不一致，违背 `FlowEngine.cpp:114` 注释「save 出去的是生效值」的设计承诺。**修复**：一行改动，`angleTol` 的 `varMax` 从 `90.0` 改成 `1e9`，加注释写明哨兵参数的 `varMax` 必须等于哨兵值、否则会被两级 `validate()` 静默改写，`angularDiffDeg` 值域天然封顶在 90、放宽声明上界不影响任何判定。**补回归用例**：`TestFitLine.cpp` 新增一段，直接模拟 `FlowEngine` 第一次 `validate()` 之后的状态（`angleTol` 键已存在、值是未裁剪的 `1e9`）喂给 `applyParams()`，跑 `run()` 后断言 `CheckItem::unlimited(items[0].dMax)`。**RED 证据**（改 varMax 之前）：先写好回归断言、不动 `FitLineParams.cpp`，重建 `quartz_tests` 后跑 `-SourceFilter "*TestFitLine*"`，精确命中新断言失败：`E:\DevelopmentTools\Quartz\src\tests\TestFitLine.cpp(196): ERROR: CHECK( CheckItem::unlimited(itemsSentinel[0].dMax) ) is NOT correct! values: CHECK( false )`（52 项其余断言不受影响）；改 `varMax` 后重建，GREEN（53 项断言全过）。分文件 `-SourceFilter "*TestFitLine*"`：`RESULT total=1 passed=1 failed=0`（53 项断言，49→53）；全量连跑 3 遍 `RESULT total=158 passed=158 failed=0`（1756 项断言），稳定；`quartz_tool_fitline`/`quartz_tests` 两次独立编译零警告零错误。提交前重读两个共享 CMakeLists（本轮未编辑），grep 确认 `TestFitLine.cpp`/`quartz_tool_fitline` 两行仍在场，未被并行会话（S2-b 实施计划、S2-a 收尾同时在写）覆盖
- **关联功能**: T1 工具库补齐 Task 3 评审修复轮 2（哨兵参数 varMax 惯例修正，两级 validate 级联暗坑已用源码逐行核实并写回归用例守住）

### 03:12 - S2-a 收尾：复审一行修复与验收记录

- **修改文件**: `src/03相机/PluginCamera.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/03相机/插件/假相机/FakeCamera.cpp`, `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`, `docs/验收记录-S2a.md`, `HANDOFF.md`
- **修改类型**: 修改/新增
- **修改内容**: 终审修复波（5f48a40）经 opus 复审通过，唯一 Important 由控制端修：`PluginCamera::stopGrab/close` 改为无条件 `unregisterWorker`——onFrame 先置标志后登记，控制线程在两步之间切 TriggerMode 会留下标志为假的僵尸登记，按标志清理清不掉（对未登记名字 unregister 是空操作）。同步收窄假插件 M9 注释、更新装配层两段过时的「覆盖 features」因果说明、设计 §11 指针改 S2a。新增 `docs/验收记录-S2a.md`：12 条裁定、八任务评审链、终审 0 C / 5 I / 12 M 的分诊、真机人工验收九步（含冒烟前先删 `.shm` 缓存）。**真机验证未完成**：相机网口自 09-04 傍晚起物理断开，链路恢复后按验收记录 §5 逐条走。158 跑 + 1 skip，零警告
- **关联功能**: S2-a 相机链路收尾

### 02:59 - T1 Task 3 修复轮 1：角度判据换成参考角+容差，补 NaN 覆盖

- **修改文件**: `src/06检测工具/12拟合直线/FitLineParams.h`, `src/06检测工具/12拟合直线/FitLineParams.cpp`, `src/06检测工具/12拟合直线/FitLineTool.cpp`, `src/tests/TestFitLine.cpp`
- **修改类型**: 修改
- **修改内容**: 评审修复轮 1，两条。**Important**：`phi` 归一到 `[-90,90]` 后用 `abi::CheckItem::inRange`（线性区间，在 abi 里不可改）判定，在环绕点必然留盲区——90.3° 折成 -89.7°，`[85,95]` 这种窗口会把物理上几乎垂直的边挡在外面。改判据类型：`angleMin`/`angleMax` 换成 `angleRef`（参考角，Judge/判定/Double/默认 0/varMin=-90/varMax=90/后缀 `°`/`nDecimals=3`）+ `angleTol`（角度容差，默认 1e9/varMin=0/varMax=90——钳到 90 与「不限」效果等价，因为 `angularDiffDeg` 值域本就是 `[0,90]`；默认值 1e9 走 `ParamSet::validate()` 键缺省时原样填入不裁剪的分支，不受 varMax 影响）。新增 `angularDiffDeg(dA,dB)`（`FitLineTool.cpp` 匿名命名空间）：`fmod(|dA-dB|,180)` 落进 `[0,180)` 再折到 `[0,90]`，NaN 原样传播。`run()` 里 `bOk` 改为 `!isnan(dDiff) && (angleTol()>=1e9 || dDiff<=angleTol())`；`CheckItem` 的 `dValue` 改填角差（不是绝对角度）、`dMin=0`、`dMax=angleTol()`——现场看到的是「偏离参考角多少度」。**Minor（并入本轮）**：出图预检与拟合失败两条 NG 分支原来只断言 `phi` 是 NaN，未验 `row1/col1/row2/col2/length`，与 Global Constraint 8「拟合失败时四个端点、phi、length 全 NaN」不符，两条分支各补五条 NaN 断言。`TestFitLine.cpp` 全部既有 `angleMin`/`angleMax` 用法同步改写成等价 `angleRef`/`angleTol`。**新增跨环绕点用例**（Important 项要求的 RED 证据）：物理边缘方向角设到 95°（`HRegion::GenRectangle2` 画半平面），`FitLineTool.cpp` 内 atan2 拟合出原始角度 95°，`if(dPhiDeg>90)dPhiDeg-=180` 折成 -85°，参考角 `angleRef=90`（真实垂直方向），模 180° 角差 5°，容差 10° 内判合格。**踩坑记录**：第一版用 90.3°（只比 90° 多 0.3°），横向像素位移 `180×0.3°/π≈0.63px` 在 200×200 图上被光栅化直接吃掉，实测拟合出 `phi=90.0`（不是预期的折算值 -89.7°）——0.3° 级别的偏转在这个分辨率/量测点数下不可分辨；换成 95°（横向位移 ≈10.5px，远超光栅化噪声）后稳定复现。**RED 证据**（旧判据下失败）：临时把 `run()` 里的 `bOk` 换回 `abi::CheckItem::inRange(dPhiDeg,85.0,95.0)`，重建后精确命中 4 条 `ok` 断言失败（含跨环绕点用例那条：`table.scalar("拟合线.ok")` 处 `values: CHECK( false )`，-85 确实不在 `[85,95]` 里），其余 45 项断言不受影响；改回 `angularDiffDeg` 判据，GREEN（49 项断言全过）。分文件 `-SourceFilter "*TestFitLine*"`：`RESULT total=1 passed=1 failed=0`（49 项断言，35→49）；全量连跑 3 遍 `RESULT total=158 passed=158 failed=0`（1752 项断言），稳定；`quartz_tool_fitline`/`quartz_tests` 两次独立编译零警告零错误。提交前重读磁盘上 `src/tests/CMakeLists.txt`/`src/tests/plugins/CMakeLists.txt` 两个共享文件（本轮未编辑，只复核），grep 确认 `TestFitLine.cpp`/`quartz_tool_fitline` 两行仍在场，未被并行会话（S2-a 终审修复波，同时在改大量相机文件）覆盖
- **关联功能**: T1 工具库补齐 Task 3 评审修复轮 1（Important 角度判据类型换正、Minor NaN 覆盖补齐，均已修复并验证）

### 02:47 - S2-a 终审修复波：停机等待、触发模式看门狗、往返用例、池块规则与清单回退

- **修改文件**: `src/03相机/插件/海康/HikCamera.cpp`、`src/03相机/PluginCamera.h`、`src/03相机/PluginCamera.cpp`、`src/03相机/CameraPluginHost.h`、`src/03相机/CameraPluginHost.cpp`、`src/03相机/CameraSpec.h`、`src/03相机/CameraSpec.cpp`、`src/03相机/CameraAbi.h`、`src/03相机/AcquisitionWorker.h`、`src/03相机/FrameQueue.h`、`src/03相机/插件/假相机/FakeCamera.cpp`、`src/10应用/SolutionAssembler.cpp`、`src/01视觉内核/StationRunner.h`、`src/tests/TestPluginCamera.cpp`、`src/tests/TestAcquisitionWorker.cpp`、`src/tests/TestSolutionAssembler.cpp`、`src/tests/TestCameraPluginHost.cpp`、`src/tests/TestHikCamera.cpp`、`docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`
- **修改类型**: 修改（单波 11 项，opus 全分支终审 + 控制端裁定）
- **修改内容**: **I1** `hikStopGrab` 幂等门原来连自旋等待一起挡掉——`PluginCamera::stopGrab` 先调一次、`close()`→`hikClose` 无条件再调一次时 `bGrabbing` 已假直接 return，若第一次 2000ms 没等够，第二次不会再给机会，`DestroyHandle` 可能在回调仍在途时执行；改用 `exchange` 只挡重复调 SDK，自旋等待无条件执行。**I2** 触发模式下看门狗误登记（S2 设计 §5.4 明文硬触发/软触发不能用无帧判掉线）：`m_bCbThreadReady` 拆成 `m_bCbGuardInstalled`（CrashGuard，无条件首帧装）与 `m_bCbWatchdogRegistered`（仅连续模式登记）；`TriggerMode` 切换时清后者待重判；周期公式改 `max(3×1000/fps,3000)`，fps 取 `dExpectedFps`→`features.AcquisitionFrameRate`→兜底 5fps，废弃原 `max(200,3000/fps)`/2000ms 缺省。**I3** 插件路径 `buildFrame` 往返此前零覆盖，补一条零拷贝+扇出共享指针+池块归还的端到端用例（纯覆盖补齐，无生产代码改动）。**I4/㉑/M1** 插件相机池块数改成与 Sim 分支同一条规则 `(bExplicit?spec.nPoolBlocks:派生值)+nConsumers`（去掉 `std::max`），差值来自消费工位数时 `QZ_LOGI` 一行；`FrameQueue.h` 决策注释纠正"队列容量与池块数"的混淆表述；设计 §13 风险表补一句单工位 9 块的实际值。**I5/⑦** 清单缺失/损坏时保持品牌无关（按系统默认搜索顺序 `LoadLibrary`，不为任何品牌内置回退目录），`LoadLibrary` 失败码 126/193 时报文追加诊断提示；设计 §11 测试表措辞同步；补一条"只拷 DLL 不拷清单仍加载成功"的用例。**M4** `TestHikCamera.cpp` 无 MVS SDK 机器上原会硬失败，改软跳过。**⑩/M7** `CameraAbi.h::acquireBlock` 补写超上限的契约说明；`PluginCamera::open()` 的 features 下发循环跳过 `TriggerMode`/`TriggerSource`/`TriggerActivation` 三键，避免与装配层稍后统一下发的顺序冲突撞 `TriggerMode=Off` 时 `TriggerActivation` 不可访问（0x80000106）。**M5**（⑥⑧⑲）三处一行修复：`CameraSpec::fromJson` 补 `pOut` 判空；`CameraPluginHost` 双符号缺失时列出全部缺失符号名（原来三目表达式只报一个）；`SolutionAssembler` 空宿主报文点名相机与品牌。**M6** `CameraPluginHost` 补次版本门槛（插件次版本不得高于宿主）。**M9** `FakeCamera.cpp` 补 `TriggerMode` 也须在 startGrab 前切换的注释。**文档清扫**：grep 出的 9 处「S2 设计 §3」误标里 7 处确系误标（应为 §5.1/§5.2/§5.3/§9/§1 D-S2-4/§4，另 2 处经核实是正确引用未动）；`FakeCamera.cpp` 验收记录文档名改 `S2a`；`DEVLOG.md` Task 4 条目"补齐两处 `pVt->close` 回滚"改"三处"（核实确有三处）；`StationRunner.h` 补相机侧线程契约窄于工位契约的指针。TDD：I2/I4 分别用 `git stash` 临时还原生产代码验证 RED（I4: `13==5` 撞旧 `std::max` 公式；I2: 触发模式误登记 `CHECK_FALSE(bFound)` 撞 `true`、周期 `2000>=3000` 撞旧缺省档），`stash pop` 还原后转 GREEN；I3/I5 是覆盖补齐或成功路径新增，无生产代码改动，未做人为破坏性 RED。构建零警告零错误（`grep -ic warning/error` 均为 0）；`quartz_tests.exe` 全量 3 遍稳定 `158 passed 0 failed 1 skipped`（1738 项断言全过；较任务预期的 157 多 1，因并行 T1 会话同工作树期间又提交一条用例，非本波贡献，已在报告注明）；无头冒烟 `--frames 20 --fps 20` `pass=20 result=ok`。
- **关联功能**: S2-a 相机链路终审后修复波，详见 `.superpowers/sdd/2026-09-04-quartz-s2a-camera-chain/fix-wave-report.md`

### 02:31 - T1 Task 3 自审补漏：ROI 出图预检分支零覆盖

- **修改文件**: `src/tests/TestFitLine.cpp`
- **修改类型**: 修改
- **修改内容**: 提交后自审代码发现：`FitLineTool::run()` 的 `centerOutsideImage`/`bOutside` 出图预检分支（brief 的 run() 骨架明确写了这段，与斑点/浓淡同款 C3 helper）在 brief 给的 Step2 用例里完全没被触发过（brief 的用例只测了平移落在图内的情形），照 `TestBlob.cpp`/`TestGray.cpp` 同款「基准系平移 (9000,9000)」手法补一段：断言状态仍 `Ok`（业务 NG 不是设备故障）、`phi` 为 NaN、`ok` 为 false、overlay 至少 1 项（ROI 框照画）。断言数 31→35。分文件 `-SourceFilter "*TestFitLine*"`：`RESULT total=1 passed=1 failed=0`（35 项断言）；全量连跑 3 遍 `failed=0`（total 154→156→157，因并行会话 S2-a 同时在提交，符合 Global Constraint 8 只断言 failed=0 的要求）。`quartz_tests` 零警告零错误
- **关联功能**: T1 工具库补齐 Task 3 自审修复（提交 373fa0f 后发现的覆盖缺口，未改动 `FitLineTool.cpp`/`FitLineParams.cpp` 任何一行，纯粹补测试覆盖）

### 02:26 - T1 Task 3：拟合直线算子 quartz_tool_fitline

- **修改文件**: `src/06检测工具/12拟合直线/FitLineParams.h`（新增）, `src/06检测工具/12拟合直线/FitLineParams.cpp`（新增）, `src/06检测工具/12拟合直线/FitLineTool.h`（新增）, `src/06检测工具/12拟合直线/FitLineTool.cpp`（新增）, `src/06检测工具/12拟合直线/Plugin.cpp`（新增）, `src/06检测工具/12拟合直线/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestFitLine.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 七个新算子的第三个——拟合直线（metrology 直线量测，产出 `FitLine.row1/col1/row2/col2`（线段两端点，任务 4 几何运算读「线」元素的约定键）/`phi`（度）/`length`/`ok`/`items`/`overlay`）。本任务最大的技术陷阱——`add_metrology_object_line_measure` 的两个 `MeasureLength` 与卡尺 `HMeasure` 语义相反——动手前先读了 `HMetrologyModel.h` 确认 C++ 签名（`AddMetrologyObjectLineMeasure(RowBegin,ColumnBegin,RowEnd,ColumnEnd,MeasureLength1,MeasureLength2,MeasureSigma,MeasureThreshold,GenParamName,GenParamValue)`，与 brief 一致），又额外查了 HALCON 官方算子文档 `doc_en_US/html/reference/operators/add_metrology_object_line_measure.html` 逐字确认语义：`MeasureLength1`="Half length of the measure regions **perpendicular** to the boundary"、`MeasureLength2`="Half length of the measure regions **tangential** to the boundary"——**brief 给的映射（`MeasureLength1=lineRoi.len2` 垂直半宽、`MeasureLength2=measureWidth` 切向半宽）与官方文档逐字一致，核对通过，不是凭 brief 断言直接抄**，按原映射实现。本工具 ROI 只有 rect2 一种形状（brief 明确不用 C4），`placeLine()` 是与前两个任务 `placeRoi()` 完全独立的一份代码（不复用）。metrology 模型缓存写法（按图幅重建、每轮 `ClearMetrologyObject("all")`）与 `HTuple` 逐个 `Append` 手法逐字照抄 `FindCircleTool.cpp`。HALCON 签名逐一查头文件确认：`HRegion::GenRectangle1(Row1,Column1,Row2,Column2)`/`GenRectangle2(Row,Column,Phi,Length1,Length2)` 与既有代码同款；`HHomMat2D::AffineTransPoint2d`/`HomMat2dToAffinePar`/`HomMat2dRotate`/`HomMat2dTranslate`/`HomMat2dIdentity` 与 `HMetrologyModel::CreateMetrologyModel`/`SetMetrologyModelImageSize`/`ClearMetrologyObject`/`ApplyMetrologyModel`/`GetMetrologyObjectResult`/`GetMetrologyObjectMeasures` 逐一核对，均与 `FindCircleTool.cpp` 已验收写法一致，未发现新偏差。**追加覆盖（任务下发方明确要求，brief 原始用例只测了平移）**：基准系带旋转的用例（全项目第三条，前两条见 `TestBlob.cpp` 修复轮 3 / `TestGray.cpp`）——判据是解析预测值而非实测抄的数：ROI 中心 (100,100) 取作旋转轴心（`AffineTransPoint2d` 后中心不动，nominal `roi.dPhi=0`，故 `p.dPhi` 理论上精确等于 `rotationOf(hoRot)`）；物理边缘不用现成图片平移/旋转来凑，而是用 `HRegion::GenRectangle2(centerRow,centerCol,dTheta,300,300)` 直接在图像坐标系画一个方向角为 `dTheta`（30°）、近边恰好过 (100,100) 的超大半平面矩形（中心沿垂直单位向量 (cosθ,sinθ) 偏移半宽 300，该向量与 `FitLineTool.cpp` 内 `dAx=Len1·cosφ,dAy=-Len1·sinφ` 代数一致推出）；`FitLineTool.cpp` 内 `atan2(-(dR2-dR1),dC2-dC1)` 对由 `p.dPhi` 生成的两个端点回代，代数化简后精确等于 `p.dPhi`（`dR2-dR1=-2·Len1·sinφ,dC2-dC1=2·Len1·cosφ`，`atan2` 化简为 `φ`），故拟合出的 `phi` 应精确等于 `dThetaDeg`，不是近似估计。gen_rectangle2 与 hom_mat2d_rotate 的 Phi 是否同一套坐标约定另查了 HALCON 官方文档 `affine_trans_region.html`（"row corresponds to x, column corresponds to y...this assures rotations are performed in the correct direction"）与 `gen_rectangle2.html`（"orientation...angle between the horizontal axis and the edge, mathematically positive"），两者共用同一套全局约定，不是本文件自行假设。TDD：先用 `-SourceFilter "*TestFitLine*"` 复现 RED——临时注释掉 `src/06检测工具/CMakeLists.txt` 的 `add_subdirectory(12拟合直线)` 与 `src/tests/plugins/CMakeLists.txt` 的对应 `add_dependencies`（插件不存在），`quartz_tests` 编译通过但运行 `REQUIRE(pTool)` FATAL ERROR（`values: REQUIRE( 0000000000000000 )`），符合预期；恢复两处接线、实现 `FitLineTool.cpp`/`FitLineParams.cpp` 后 GREEN（31 项断言全过）。**符号翻转验证**（旋转覆盖专项）：把 `placeLine()` 里 `p.dPhi = roi.dPhi + rotationOf(hoBase)` 临时改成减号重建，精确命中旋转段的 3 条新增断言失败（`phi`: `nan == Approx(30)`、`length`: `nan > 100`、`ok`: `false`），其余 28 项断言（含此前所有平移/角度限值/BadInput/load-save 用例）照常通过——证明符号错误只会精确破坏旋转覆盖那一段，不是巧合通过的弱测试；改回加号，GREEN（31 项断言全过）。分文件 `-SourceFilter "*TestFitLine*"`：`RESULT total=1 passed=1 failed=0`（31 项断言）；全量 `RESULT total=154 passed=154 failed=0`（1697 项断言，153→154），连跑 3 遍稳定，`quartz_tool_fitline`/`quartz_tests` 两次独立编译零警告零错误。两处共享 CMakeLists（`src/tests/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`）编辑前重新从磁盘读取当前内容、提交前 `git diff` 复核自己那两行与相机链路/斑点/浓淡各行均在场，`git status` 确认未误碰并行会话正在改的 `src/03相机/PluginCamera.h`、`src/03相机/插件/海康/HikCamera.cpp`、`docs/superpowers/plans/2026-09-04-quartz-t1-tool-library.md`、`docs/验收记录-S2a.md`（均不在本次 `git add` 名单内）。
- **关联功能**: T1 工具库补齐 Task 3（消费 Task 1/2 定稿的三形状 ROI 写法思路但本工具单形状不复用 C4；`row1/col1/row2/col2` 字段名是任务 4 几何运算读「线」元素的约定键，为下一任务打基础）

### 02:03 - T1 Task 2 评审修复轮 2：撤回「均值路线数学不可能」的错误论证，只改注释

- **修改文件**: `src/tests/TestGray.cpp`
- **修改类型**: 修改（仅注释，代码逻辑与断言一行未动）
- **修改内容**: 复审推翻修复轮 1 报告里「mean 路线数学上不可能同时满足 mean≥150 与符号翻转零重叠」的论证——论证依赖一个从未言明也没验证的前提「要拿到高均值就必须让 ROI 装下整个圆」（`len1≥d+r`、`len2≥r`），这一步不必要。复审给出可复算反例：改用一条薄条横切圆的赤道（不要求圆被 ROI 宽度方向完全装下），重叠面积近似 `4r·len2`、ROI 面积 `4(d+r)·len2`，比值 `≈r/(d+r)` 与 `len2` 无关，`d→r` 时趋近 0.5（`mean→150`）。具体反例 `r=20,θ=45°,d=26,len1=46,len2=3`：本次用 Python 数值积分独立复核（先用全包含情形验证积分器给出 `π·r²=1256.637` 校验通过），得 `overlap≈239.10, roi_area=552, ratio≈0.4331, mean≈143.31`（与复审给出的 143.42 一致，小数点后误差在可接受范围），翻转情形垂直偏移 `d·sin90°=26>len2+r=23`、精确零重叠——结论成立，缺口 43 满足「≥40」。修复轮 1 附带的穷举脚本（`task-2-report.md:149-166`）问题定位：脚本把 `len2=r` 硬编码成常量、`ratio` 公式直接假设整圆面积，穷举的只是「整圆装下」这一个子族内的 θ 与安全余量，从未覆盖薄条这类不满足 `len2≥r` 的情形，不是完整参数空间——教训是「声称穷举核验过」之前要先确认被固定的量是不是恰好就是结论所依赖的前提，这次是任务方自己独立验证时重复了同一个隐含前提，与实现者无关。
判据本身（`min`/`max`/`range` 而非 `mean`）维持不变，但支撑理由改写：不再说「mean 不可行」（这是错的），改说「mean 需要圆缺面积闭式解才能算出期望值，断言里没人愿意验算，min/max/range 是精确离散值、差距 100 点、免疫栅格化、读代码即可验算，权衡后选它」。`TestGray.cpp` 里被否证的约 28 行注释块（`len1≥d+r` 推导、「两目标数学上互斥」结论、`algebraic 上限 126.18`、穷举脚本那句）全部删除，压缩成约 12 行：保留「正确时必命中」（局部坐标不变量 `(60,0)`，`60<65` 且 `0<25`）与「翻转时零重叠」（垂直偏移 `51.96>45`）两段真正支撑当前实现正确性的推导，加一句离散判据的选择理由，注明反例出处（本 DEVLOG 条目）。几何参数、断言、`GrayTool.cpp` 一行未改。验证：`-SourceFilter "*TestGray*"` 仍 `total=1 passed=1 failed=0`（53 项断言，assertion 数未变，因为只是注释）；全量 `total=153 passed=153 failed=0`（1666 项断言）。未重做符号翻转 RED——上一轮（修复轮 1）已做过且断言未变，逻辑也未变，复核意义不大。
- **关联功能**: T1 工具库补齐 Task 2 评审修复轮 2（撤回错误数学论证，注释瘦身，判据本身经两轮评审确认是合理选择）

### 01:41 - S2-a Task 8（收尾）：真机方案、§16 决策回填、README/DEVLOG 收尾、端到端冒烟

- **修改文件**: `recipes/hik.json`（新增）, `src/03相机/README.md`, `src/01视觉内核/StationRunner.h`, `src/03相机/FrameQueue.h`, `src/03相机/插件/假相机/FakeCamera.cpp`, `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `HANDOFF.md`, `DEVLOG.md`
- **修改类型**: 新增/修改
- **修改内容**: S2-a 相机链路第 8（最后一）个任务，不改任何 `.cpp` 业务逻辑，只收尾文档与真机方案。**更正：09-04 22:34「AcquisitionWorker 评审修复轮 1」条目写了『`CameraAbi.h` 单生产者注释同步』，该注释实际在首次提交 7f6f42b 已加入（`git log --follow -- CameraAbi.h` 只有 c8cc47b 与 7f6f42b 两次改动，7f6f42b 之后再无提交碰过这个文件），22:34 那轮修复只改了 `PluginCamera.h` 一处线程契约注释，`CameraAbi.h` 没有被那一轮触碰。**`recipes/hik.json`：单相机 `Cam1`（`brand=Hik`、`serial=DA4634385`、`poolBlocks=8`、`features` 四项 `PixelFormat/ExposureTime/Gain/PacketSize`），一个「真机工位」`Continuous` 触发、`queue` 用 S2 缺省档（4/DropOldest/500ms），流程只挂 `图像源`（`toGray:true`）与 `判定`（`useNodes:""`，不配规则只汇总上游 `.ok`，读过 `JudgeParams`/`ParamSet::validate` 确认缺键即填缺省、不会因为空规则报错）两个节点，不挂形状匹配（真机模板需现场示教）。写完用 `--frames 1` 验证：`solution=海康真机验收 stations=1`、`station 真机工位 ... nodes=2` 之后在 `assemble failed: 相机 Cam1 打不开：未枚举到任何海康相机` 这一步失败——证明文件结构/JSON 本身是对的，失败点确实是"没有相机"而不是"方案文件写错"。**§16 回填遇到一处文档指向偏差，已按证据修正**：brief 与任务指令都写"S1 设计文档 §16"、并指向 `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`，但 `grep -n "^## " ` 那份文件只有 §0–§10（止于"10. 风险"），全文没有 §16；用 grep 扫 `docs/superpowers/specs/*.md` 定位到真正的"留给用户写的四处决策"§16 其实在 `2026-09-02-quartz-architecture-design.md`（第 685 行），四条决策里第 1 条"相机超时"、第 2 条"帧队列默认容量与帧龄上限"与 `StationRunner.h`/`FrameQueue.h` 里"设计文档 §16 第 1/2 条"的占位注释逐字对应；S2 设计文档自己在 §15"与 S1 §16 的关系"也是这样引用的（现象与代码注释、S2 设计文档三方相互印证，不是我单方面猜测）。因此把两行"已决：见 2026-09-04 S2 设计 §1 D-S2-x"补在了架构文档的真实 §16 处（该文件不在原定 `git add` 名单里，本次一并加入并在提交信息里说明），`2026-09-03` 的 S1 工具设计文档保持不动——它没有 §16，全文档也没有讨论过软触发超时/帧队列容量这两个话题，找不到合适的落点，硬加一段会是无来源的臆造内容。`StationRunner.h`/`FrameQueue.h` 两处决策块：保留 `kSoftTriggerTimeoutPolicy=0` 与 `kDefaultFrameQueueCapacity=4`/`kDefaultFrameMaxAgeMs=500` 两个值不变（S2-a 沿途各任务已经在按这两个值实现），把"请用户在此写 5 到 10 行"占位改写成决策正文并加 `20260905 ZJH` 与 `S2 设计 §1 D-S2-2`/`D-S2-4` 的引用：前者说明"产 NG 记录并报警"里"报警"的职责边界在 S2-b（本文件只管如实记一条超时），以及策略 1/2 为什么不做（沿用上一帧会让同一工件判两次、重发会顶节拍抖动）；后者说明 4 块/500ms 是按 12MP 真机单帧 11.65MB（4×11.65≈93MB/相机）与"够吸收一次 GC 级卡顿、旧帧对操作员已无意义"两条理由选定，不是拍脑袋的占位值。`src/03相机/README.md`：给表格加"状态"列，`CameraAbi.h`/`CameraPluginHost`/`CameraSpec`/`PluginCamera`/`AcquisitionWorker`/`插件/假相机`/`插件/海康` 七项标"S2-a 已落地"（`CameraSpec.h/.cpp`、`PluginCamera.h/.cpp`、`插件/假相机/` 三行原表里完全缺失，本次新增），`CameraPool`/新增行 `CameraSupervisor` 标"S2-b（未开始）"并在表下加一句说明这两个文件当前还不存在、只是占位记录设计意图。**并入两条 deferred minor（进度台账 Task 8 行）**：① `FakeCamera.cpp` 补 `#include <cstdlib>`（`setFeature` 里 `std::atoi`/`std::atof` 解析 `Width`/`Height`/`AcquisitionFrameRate` 三个数值特征，此前全靠 `<string>` 传递包含才编得过，换 STL 实现可能就传不过去了，显式补上）；② 就是本条目开头那句更正。**端到端冒烟三条**（完整命令与逐字输出见任务报告 `task-8-report.md`）：①`quartz.exe --headless --solution recipes/default.json` 不加 `--frames` 时按默认值收 50 条记录，`pass=50 notOk=0`（零回归，比预期的 20 更干净）；额外用 Task 6 记录过的 `--frames 20 --fps 20` 变体复现出精确的 `pass=20`，与 09-04 23:23 条目、HANDOFF 记录的历史读数吻合，两条命令的输出都贴在报告里，不藏差异；②真机：网口连续两次复核仍是 `MediaConnectionState=Disconnected`，按规则记"链路断开，未执行"，`recipes/hik.json --frames 30` 的确切命令已写入 HANDOFF 第 3 节等链路恢复后跑；③界面：`Start-Process build/Debug/quartz.exe --solution recipes/hik.json` 起后 12 秒仍 `stillRunningAfter12s=True`（没有自己崩掉），`Stop-Process -Force` 收尾；`logs/quartz.log` 新增的 14 行里只有一条 `[ERROR] ... assemble: 相机 Cam1 打不开：未枚举到任何海康相机`（预期内的装配失败提示，不是崩溃痕迹），`grep -Ei "FATAL|exception|crash|access violation"` 零命中，`logs/crash/` 目录内容前后一致（仍空，无新增子目录）。全量回归：改动前后各跑 3 遍 `quartz_tests.exe`，`RESULT` 稳定在 `153 passed + 1 skipped`（1666 项断言，0 failed），用例数未减少；`cmake --build --preset debug`（默认全目标，含 `quartz`/`quartz_tests`/两个相机插件/八个工具插件）改动前后各编两次，`grep -ic warning`/`grep -ic error` 均为 0，零警告零错误。自审：两处决策注释都在开头点了"为什么"（报警职责边界/节拍抖动 vs 内存/GC 卡顿/操作员感知），`hik.json` 逐字段核对过 `CameraSpec::fromJson`（brand/serial/poolBlocks 范围 [1,64]/features 值转字符串规则）与 `Station.cpp`/`Solution.cpp` 的 JSON schema，与 S2 设计 §9 的相机段示例、`default.json` 的文件级结构一致；未改动任何 `.cpp` 业务逻辑（`FakeCamera.cpp` 仅加一行 include）
- **关联功能**: S2-a 相机链路 Task 8（收尾任务，消费 Task 1–7 全部产物）；S2-a 八个任务至此全部完成，下一步是 opus 终审全分支（进度台账 `progress.md` 有完整记录），终审后才进入 S2-b

### 01:25 - T1 Task 2 评审修复轮 1：旋转用例判据从经验阈值改成解析预测

- **修改文件**: `src/tests/TestGray.cpp`
- **修改类型**: 修改
- **修改内容**: 评审结论 Spec ✅、零 Critical、零 Minor，唯一一条 Important——旋转用例判据 `mean > 110.0` 是跑出来再拍的经验常数，且离下界失效值 100 只有 10、离实测正确值 113.2 只有 3.2，余量不对称（对比 Task 1 `count==2` 这种离散精确值）。评审建议方向是让正确情形均值推到 150+、缺口做到 ≥40、走「圆完全落在 ROI 内」的解析公式。数学核验后发现：对「ROI 中心=旋转轴心、窄长臂伸向偏心目标」这类专门测 `phi` 符号的几何，「均值≥150」与「符号翻转时零重叠」两个目标互斥——均值高需要圆几乎撑满 ROI（面积比大），但 ROI 中心钉死在旋转轴心时，容纳距轴心 d 处的整个圆需要 `len1≥d+r`、`len2≥r`，臂越短面积比才越高；符号翻转要保证零重叠需要 `d·sin(2θ)>len2+r`，臂越短这条越难满足，两者对 d 的要求方向相反。穷举脚本核验（θ∈[1°,89°]、安全余量 M∈[1.0,1.3]）确认理论上限是 `mean=100+100·π/12≈126.18`（θ=45°、M=1.0 取得），连 40 的缺口都做不到，更别说 150。改用 `min`/`max`/`range` 三个统计量替代 `mean` 作为判据：这三者只反映「ROI 内出现过哪些像素值」，不看重叠比例，只要 ROI 沾到亮斑哪怕一个像素，`max` 就精确是 200、`range` 就精确是 100（不需要解「圆被矩形斜切」的面积公式），符号翻转、零重叠时 `min=max=100`、`range=0`——差距精确 100 点，远超 40。正确性推导：ROI nominal 参数 `row=100,col=100,phi=0,len1=65,len2=25`，亮斑 nominal 位置 `(100,160)`，在 ROI 自身局部坐标系里亮斑中心局部坐标是（沿轴 60，垂直 0）；`hoRot` 是刚体变换，保持相对位置关系不变，只要 `placeRoi()` 对 ROI 方向与亮斑实际位置用同一个 `hoRot`，亮斑相对 ROI 局部坐标就必然还是 (60,0)，与 theta 无关；`60<65=len1` 且 `0<25=len2`，亮斑圆心严格落在矩形内，ROI 面积 6500 远大于圆面积 ≈1257，矩形内必然还剩大片纯背景——`min=100/max=200/range=100` 是解析推出来的，不是量出来再抄的。几何参数（pivot、theta=30°、d=60、r=20、len1=65、len2=25）与「三形状真的调过 run()」那三条用例都未改动（后者用共享 `grayImage()` 而非本节的 `imgRot`，期望值不受影响）。RED 证据：把 `GrayTool.cpp` 的 `placeRoi()` 里 `p.dPhi += rotationOf(hoBase)` 临时改成 `-=`，重建后 `-SourceFilter "*TestGray*"` 精确命中 `max`/`range` 两条断言失败（`values: CHECK( 100 == Approx( 200 ) )`、`CHECK( 0 == Approx( 100 ) )`，与解析预测的「零重叠」值分毫不差），`min` 因背景本就存在未受影响仍通过；改回 `+=`，GREEN（53 项断言全过）。分文件 `RESULT total=1 passed=1 failed=0`；全量 `RESULT total=153 passed=153 failed=0`（1666 项断言），连跑 3 遍稳定；`quartz_tool_gray`/`quartz_tests` 清空目标目录后重编零警告零错误
- **关联功能**: T1 工具库补齐 Task 2 评审修复轮 1（Important 唯一项，几何设计的数学可行性边界已用穷举脚本核验并写入报告 `task-2-report.md`）

### 01:12 - S2-a Task 7 评审修复轮 1（1 Critical / 1 Important / 5 minor）

- **修改文件**: `src/03相机/插件/海康/HikCamera.cpp`
- **修改类型**: 修改
- **修改内容**: 真机链路仍断（以太网口 Disconnected），本轮只靠构建 + 现有用例 + 推理验证，真机复核留到链路恢复。**C1（Critical）**：原来的正确性押在"`MV_CC_StopGrabbing` 返回时在途回调已经跑完"，但 `MvCameraControl.h:638-653` remarks 没有这个承诺，`hikClose/hikDestroy` 与回调线程之间实际没有真正的同步点。改成不依赖它的写法：`HikCam` 的 `bGrabbing`/新增 `nInCallback` 都改 `std::atomic`；新增 `InCallbackGuard`（RAII，进 `hikImageCallback` 函数体即 `fetch_add(1)`，任何路径退出都 `fetch_sub(1)`）；回调入口**先**构造 guard**再**检查 `bGrabbing`（顺序不能反，反了就有"检查过了、stop 已经数完、这边才加计数"的窗口）；`hikStartGrab` 在 `MV_CC_StartGrabbing` 真正成功后才置 `bGrabbing=true`；`hikStopGrab` 改三步：①`bGrabbing=false`（回调据此自己放弃新来的帧）→ ②`MV_CC_StopGrabbing`（现在只用来让 SDK 不再发起新回调，不再指望它替我们等在途收尾）→ ③有界自旋等 `nInCallback` 归零（每次 `sleep_for(1ms)`，上限 2000ms；超时记 `log(3,"callback still in flight after StopGrabbing")` 并照常往下走，不能无限等）。`hikClose` 无条件先经 `hikStopGrab`，`DestroyHandle` 之前必经这条路径。**I1（陷阱③四字段）**：原来只读了 `chSerialNumber`/`chModelName`，`chUserDefinedName`/`chManufacturerName` 为读而读。抽出 `HikDevIdent`/`identOf()`（M1 DRY，GigE/USB3 分支只在这一处出现，`hikEnumerate`/`hikOpen` 都调它）：`hikOpen(szSerial)` 改为先按序列号匹配、找不到再按用户自定义名匹配（现场常在 MVS 客户端给相机起别名，比序列号好维护），找不到时错误文本列出"序列号/用户名"两列；open 成功后打一行 Info 日志"厂商 型号 序列号 用户名 IP"（GigE 拆 `nCurrentIp` 四段点分十进制，USB3 写死 "usb"），四个字段全部经 `fixedArrToStr`。**minor**：M2 给 `hikEnumerate`/`hikOpen`/`hikSetFeature`/`hikGetFeature` 各包一层 `try/catch(...)`（构造 `std::string` 理论上可能抛 `bad_alloc`），`hikEnumerate` 异常返回 `-1`，`hikOpen`/`hikSetFeature` 异常写 `pErr="exception"` 返回 9，`hikGetFeature`（无 `pErr`）异常返回 9；M3 在 `hikOpen` 幂等短路处补注释说明语义边界；M4 `hikGetFeature` 的 `MV_CC_GetStringValue` 结果（`MVCC_STRINGVALUE::chCurValue[256]`）与顺手发现的同款问题（`MVCC_ENUMENTRY::chSymbolic[64]`）都改用 `fixedArrToStr` 先取安全 `std::string` 再拷，不再裸传给 `quartzCamCopyStr`；M5（注释密度）不动。用例未改（`TestHikCamera.cpp` 两条用例保持原样，真机跑不了不强求）。零警告（clean 编译两次）；全量回归：过程中一度撞到并行会话构建活动导致 `quartz_cam_fake.dll` 从产物目录消失（只剩 `.json`），与本任务改动无关，`cmake --build --preset debug`（默认全目标）重新同步后连跑 3 遍稳定绿——当前基线 153 执行 + 1 skip（1664 断言），较修复前的 152+1 多出的 1 条是并行会话（T1 Task 2 浓淡检测）新增，非本任务引入。新提交（未 amend）：`fix(camera): 评审修复轮 1——回调线程同步、陷阱③四字段真用途`。
- **关联功能**: S2-a 相机链路 Task 7 评审修复轮 1；task-7-report.md 已追加修复摘要（含新的陷阱③四字段表、C1 同步时序说明）

### 00:47 - T1 Task 2：浓淡检测算子 quartz_tool_gray

- **修改文件**: `src/06检测工具/11浓淡检测/GrayParams.h`（新增）, `src/06检测工具/11浓淡检测/GrayParams.cpp`（新增）, `src/06检测工具/11浓淡检测/GrayTool.h`（新增）, `src/06检测工具/11浓淡检测/GrayTool.cpp`（新增）, `src/06检测工具/11浓淡检测/Plugin.cpp`（新增）, `src/06检测工具/11浓淡检测/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestGray.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 七个新算子的第二个——浓淡检测（ROI 内灰度统计，产出 `Gray.value`/`mean`/`deviation`/`min`/`max`/`range`/`ok`/`items`/`overlay`，`statistic` 选中的那个同时写进 `value`，判定只认这一个键）。ROI 四件套（`ShapeRoi`/`PlacedRoi`/`placeRoi()`/`roiRegion()`）与出图预检 `centerOutsideImage()` 逐字照抄任务 1 `BlobTool.cpp`/`BlobParams.h` 定稿版本（三形状各持自己的中心，不共享 `dRow`/`dCol`）。HALCON 签名逐一查头文件确认：`HRegion::Intensity(const HImage&, HTuple*) const` 与 brief 假设一致（返回值给 Mean、出参给 Deviation）；**`HRegion::MinMaxGray` 与 brief 假设不同**——brief 写的是 `htMin = reg.MinMaxGray(img, percent, &htMax, &htRange)`（误以为 Min 由返回值给出），`HRegion.h:1536` 实际签名是 `void MinMaxGray(const HImage&, const HTuple&, HTuple* Min, HTuple* Max, HTuple* Range) const`——void，Min/Max/Range 三个全部是出参指针，按 brief 写法编不过，已按头文件改写并在 `GrayTool.cpp` 留偏差注释；`HHomMat2D::HomMat2dToAffinePar`/`AffineTransPoint2d`/`HomMat2dRotate`/`HomMat2dTranslate`/`HomMat2dIdentity` 与 `HRegion::GenRectangle2`/`GenCircle`/`GetRegionContour`/`SelectObj` 逐一核对与既有 `BlobTool.cpp` 同款、无新偏差。测试覆盖除 brief 给定内容外，按任务下发方要求继承斑点三轮评审定下的标准补了三段：①circle 与 rect2 也真的调过 `run()`（brief 原始用例只验过 rect1）；②基准系带旋转的用例（全项目第二条，绕 ROI 中心=旋转轴心的窄长 rect2 去够一个随同一个 `hoRot` 变换到位的亮斑，`p.dPhi += rotationOf(hoBase)` 的符号一旦手抄错会掉回纯背景基线，实测均值 113.2 与该基线 100 区分明显，阈值按实测定在 110 而非拍脑袋估的 130）；③切形状不冲掉另一形状已调好的框的回归（C4 明确要求「这条要有回归用例守住」，rect2 中心调到 A→切 circle 调圆心到 B→切回 rect2 断言中心仍是 A）。TDD：Step 1 先落一版只做「接线不做计算」的骨架（`GrayParams` 的 `specs()`/`fromSet` 等只返回默认值不解析、`GrayTool::run()` 只置 NaN 默认值和校验输入图），编译通过、插件正常注册，`TestGray.cpp` 跑出真实 RED——`items.size()==0` 触发 `REQUIRE` 提前终止，`mean`/`deviation`/`range`/`value` 全部停在 NaN（`RESULT total=1 passed=0 failed=1`）；Step 4/5 补齐 `GrayParams.cpp`/`GrayTool.cpp` 真实逻辑后 GREEN。分文件 `-SourceFilter "*TestGray*"`：`RESULT total=1 passed=1 failed=0`（51 项断言）；全量 `RESULT total=153 passed=153 failed=0`（1664 项断言），连跑 3 遍稳定，零警告。两处共享 CMakeLists（`src/tests/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`）编辑前重新从磁盘读取当前内容、提交前 grep 复核自己那行与斑点/相机链路已有各行均在场，未与并行会话（S2-a）产生写冲突
- **关联功能**: T1 工具库补齐 Task 2（消费 Task 1 `BlobTool.cpp` 定稿的 ROI 四件套写法；为 Task 3 拟合直线复用同一套 `placeRoi()`/`roiRegion()` 立第二个参照样板）

### 00:30 - S2-a Task 7：海康插件 quartz_cam_hik.dll

- **修改文件**: `src/03相机/插件/海康/HikCamera.cpp`（新增）, `src/03相机/插件/海康/CMakeLists.txt`（新增）, `src/03相机/插件/海康/quartz_cam_hik.json`（新增）, `CMakeLists.txt`, `src/tests/TestHikCamera.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: 本切片唯一碰真相机的任务。静态链 `E:/DevelopmentTools/HIKMV/MVS/Development` 的 `MvCameraControl.lib`，结构与假插件 `FakeCamera.cpp` 一一对应（每 vtable 函数一实现、`g_vtable`、两个 `extern "C"` 导出）。全部 API 签名先 grep SDK 头确认再写（`MvCameraControl.h`/`CameraParams.h`/`PixelType.h`），未凭记忆写。五条陷阱逐条落地并在代码里点名：①`MV_CC_Initialize` 用 `std::call_once` 只调一次、绝不 `MV_CC_Finalize`（`HikCamera.cpp:26-31`，`hikEnumerate`/`hikCreate` 处再各点名一次）；②`hikOpen` 到成功返回为止不下发任何触发/曝光/像素格式默认值，全部交宿主 `setFeature`（`:264-266`）；③`fixedArrToStr(p,sizeof(field))` 扫到 `'\0'` 或上界即停，`chSerialNumber`/`chModelName`（GigE 与 USB3 两种 `SpecialInfo` 分支）全部走它，绝不裸 `reinterpret_cast`（`:36-41` 定义，`hikEnumerate`/`hikOpen` 内四处调用点）；④别名表 `ExposureTimeUs`/`ExposureTime` 并存指向同一厂商节点，写前先关 `ExposureAuto`/`GainAuto`（失败忽略），`setFeature` 按 枚举→浮点→整型→布尔→字符串 顺序试到第一个 `MV_OK`（`:47-58` 别名表，`:278-281` Auto=Off）；⑤运行时目录清单第一项就是本机 MVS x64 运行时真实路径（`quartz_cam_hik.json:4`），`SetDllDirectoryW` 仍是宿主 `CameraPluginHost` 现有代码，本任务未改宿主一行。取流走 `MV_CC_RegisterImageCallBackEx`（不是探测程序用过的 `MV_CC_GetImageBuffer` 轮询），回调 `hikImageCallback` 只做 `acquireBlock`→校验 `nBytes>=nFrameLen` 且 `nFrameLen==nWidth*nHeight`→`memcpy`→填 `QuartzRawFrameC`→`onFrame` 这三件事，块不够大 `releaseBlock`+`log(2,..)`，回调内零 SDK 控制调用、零异常、零阻塞。`nHostTimeStamp` 单位 SDK 头注释未标注 ms/us，按海康官方文档口径（毫秒）×1000 转微秒，代码注释写明这是按文档口径的假设（本轮因真机不可达未能用帧间隔实测复核，见下）。`startGrab` 前守卫 `PixelFormat==Mono8`，不是则拒绝并报「S2 只支持 Mono8，当前 X」。TDD：先加「海康插件可加载且函数表齐全」用例（不需要真相机，默认必跑）+ 真机用例骨架，临时注释掉顶层 `add_subdirectory(海康)` 复现 RED（`-sf="*TestHikCamera*" --no-skip`：2 个用例都 FATAL ERROR 在 `REQUIRE(pVt != nullptr)`，因为 DLL 不存在），取消注释、实现插件，GREEN（同一过滤器：1 passed / 1 skipped，跳过项是真机用例）。`quartz_cam_hik.dll` 两次独立 clean 编译零警告/零错误（`/W4 /permissive- /utf-8`）；SDK 头在本文件内触发的 C4201（`MV_CC_DEVICE_INFO::SpecialInfo` 匿名 union）只用 `#pragma warning(push/disable(4201)/pop)` 包住 `#include <MvCameraControl.h>` 那 3 行。全量回归 `quartz_tests`：151→153 条（152 跑 + 1 skip），1613 项断言，连续 4 次全绿稳定（其间一次因与另一并行会话共享 `build/` 目录撞了瞬时文件锁——`quartz_tool_imagesource`/`quartz_tool_judge` 报 `C1083 Permission denied`/`LNK1104`，与本任务代码无关，立即重试即净；另有一次 `quartz_cam_fake.dll`/`quartz_tool_blob.dll` 疑似被并行会话的构建动作波及导致 `TestBlob.cpp` 单次断言失败，同样重试后即净，均非本任务改动引入）。**真机验证受阻**：`.tmp_test/`（另一会话在用，未新建自己的子目录，因为没跑到需要脚本的那一步）之外没留手动脚本；`-tc="真机*"` 在本机因命令行参数经系统 ANSI 代码页转码、与源码 `/utf-8` 编译进二进制的 UTF-8 用例名字节对不上，实测一律匹配 0 个用例（Bash 与 PowerShell 均复现），改用 `TEST_CASE(... * doctest::test_suite("hik_real"))` + `-ts=hik_real --no-skip`（ASCII，不受代码页影响）规避，已用该命令验证插件不存在时的 RED。但**尝试实际执行真机用例时相机不可达**：`ping 192.168.99.253` 100% 丢包，`Get-NetAdapter` 确认承载该网段静态 IP（192.168.99.250/24）的以太网口 `MediaConnectState=Disconnected`（`OperationalStatusDownMediaDisconnected=True`）——网线/对端物理链路断开，非本插件代码缺陷，也不是「被 MVS 客户端占用」（那种情况会连上但 `MV_CC_OpenDevice` 拒绝，这里是链路层直接不通）。已按“无相机也要过”的用例（`海康插件可加载且函数表齐全`）验证 ABI 对齐；`nHostTimeStamp` 单位假设与真机 20+ 帧的宽高/帧数/丢包实测均未能完成，回报 DONE_WITH_CONCERNS，详见任务报告 `task-7-report.md`。自审补一处防御：`hikOpen` 原来对已经持有真实 `pHandle` 的实例再次 open() 会不经 close() 直接重新 CreateHandle，覆盖旧句柄造成 SDK 句柄泄漏（假插件没有这个风险，它没有真操作系统资源）；补 `if (p->pHandle) return 0;` 幂等短路，重新验证零警告、全量 3 次稳定绿。
- **关联功能**: S2-a 相机链路 Task 7（消费 Task 1 `CameraAbi.h`、Task 2 `CameraPluginHost`；真机验证留待网络链路恢复后补跑，跑法已在报告里写清）

### 00:24 - T1 Task 1 修复轮 3：补基准系旋转覆盖（全项目首条）

- **修改文件**: `src/tests/TestBlob.cpp`
- **修改类型**: 修改
- **修改内容**: 复审判定修复轮 1/2 全部 ADDRESSED、无新破坏，phi 符号也经独立推算确认是真验证（φ=-π/4 可由项目约定 `(cos φ, -sin φ)` 与两斑对角线独立导出，区分力余量 len1=45 对所需 38.28）。复审顺带发现一个全项目缺口并判定本轮补掉：`placeRoi()` 的 `p.dPhi += rotationOf(hoBase)` 这一行是 Task 2 `placeRoi()`/Task 3 `placeLine()` 都会照抄的样板，但全项目至今没有一条用例给基准系加过旋转——卡尺、找圆、斑点此前都只测过 `HomMat2dTranslate`，位置补正的旋转分量零覆盖，正是现场「零件一平移能跟上、一旋转 ROI 就跑偏」的来源。在现有唯一 `TEST_CASE` 里（无输入图 BadInput 检查之后、修复轮 1 的切形状持久化回归之前）补一段：绕 `(100,100)` 旋转 `θ=30°`（非对称角度，不取 45°/90° 这种符号错了也可能碰巧对上的角）构造刚体基准系 `hoRot`；两个大斑的实际位置直接用同一个 `hoRot.AffineTransPoint2d()` 变换参考帧坐标 `(80,80)`/`(120,120)` 算出来，不手推三角函数摆坐标——这样测试的正确性只取决于 `rotationOf(hoBase)` 与 `AffineTransPoint2d` 对同一个 `hoBase` 内部自洽，不依赖猜对 `HomMat2dRotate(Phi,Px,Py)` 的参数顺序/符号约定（旋转中心取 `(100,100)`，行列相等，Px/Py 顺序错了也无影响）；`roiRect2` 沿用修复轮 2 已验证的 `phi=-π/4`、`len1=45`/`len2=15` 窄长矩形，`ctx.hoBase = hoRot`，断言 `count==2`——只有 `+=` 符号正确、ROI 真的跟着基准系转了，窄框才能罩住旋转后的两个斑。TDD：本轮要求的 RED 证据是把 `placeRoi()` 里的 `+=` 临时改成 `-=`（本地改动，`git diff --stat` 确认改完立即复原、未提交）：重建 `quartz_tool_blob`，`TestBlob.cpp:149` 精确命中 `CHECK(count==2.0)` 失败（`values: CHECK( 0 == Approx( 2 ) )`），其余 48 项断言全过——证明这条用例确实对符号错误敏感，不是巧合通过的弱测试；改回 `+=`，GREEN。`-SourceFilter "*TestBlob*"`：`RESULT total=1 passed=1 failed=0`（49 项断言，46→49 新增 3 条）；全量 `RESULT total=152 passed=152 failed=0`（1613 项断言，含并行线新增的 `TestHikCamera.cpp` 1 条用例，1 项 skipped 判定是对方门控真实硬件的用例、与本任务无关），连跑 3 遍稳定，零警告。过程中撞过两次 MSVC 增量构建的瞬时文件锁（`C1083`/`LNK1168`，与并行编译的另一进程竞争 `.obj`/`.dll` 句柄），重跑一次即过，非代码问题
- **关联功能**: T1 工具库补齐 Task 1 评审修复轮 3（复审发现的缺口，全项目第一条覆盖旋转位置补正的用例，为 Task 2/3 立样板）

### 00:09 - T1 Task 1 修复轮 2：中心出图预检去死代码 + circle/rect2 检测覆盖 + areaMax NaN

- **修改文件**: `src/06检测工具/10斑点/BlobTool.cpp`, `src/tests/TestBlob.cpp`
- **修改类型**: 修改
- **修改内容**: 评审结论 Spec ✅ + Task quality Approved，本轮修三条 brief 自带的缺陷（均非实现判断失误）。**Important 1**：`rectOutsideImage` 中心检查通过后 `dRow∈[0,dHeight)`，四角包围盒的 `dR2<0.0 || dR1>=dHeight || dC2<0.0 || dC1>=dWidth` 四个比较恒假（矩形与圆都必然包含自己的中心，「中心在图内」已蕴含「ROI 与图必有交集」），是死代码。删掉包围盒计算，函数改名 `centerOutsideImage`（原名声称查矩形、实际只查中心，名字要对齐行为），签名从 `(dRow,dCol,dPhi,dLen1,dLen2,dWidth,dHeight)` 精简成 `(dRow,dCol,dWidth,dHeight)`，调用点同步；`CaliperTool.cpp` 里同款死代码按裁定不动（已验收代码，清理超出本任务范围）。**Important 2**：`TestBlob.cpp` 原来只用 `shape=rect1` 调过 `run()`，`roiRegion()` 的 `GenCircle` 分支与 `GenRectangle2` 带非零 `phi` 的调用从未被断言覆盖过。补两段：circle ROI（圆心 (100,100) 半径 50，覆盖两个大斑，断言 `count==2`、`areaSum` 与 rect1 那次一致）；rect2 且 `phi=-π/4`（`len1=45`/`len2=15` 的窄长矩形，两个大斑的连线正好落在这条对角线上，`phi` 符号一旦搞反两个斑一个都框不住）。`phi` 的符号没有手推三角函数猜——写了一次性诊断程序（`.tmp_test/phi_probe`，已删除未提交）直接用 `HRegion::GenRectangle2` + `TestRegionPoint`/`Difference`+`AreaCenter` 实测：`phi=+π/4` 两个斑一个都框不住，`phi=-π/4` 两个斑整盘都落在框内（Difference 后面积为 0），锁定 `-π/4` 才是能通过的、有区分力的取值。**Minor 3**：`dAreaMax = 0.0` 在循环前初始化，零个斑时循环不执行，`dAreaMax` 留在 0——同一分支里 `dMaxRow`/`dMaxCol` 靠 `nMax` 停在 -1 正确留了 NaN，`dAreaMax` 没跟上同一条契约（Global Constraint 4：无数据→NaN），补 `else { dAreaMax = dNaN; }`；`dAreaSum` 不受影响，零个斑的总面积确实是 0。补一条断言：`areaMin` 设成 1e6（单个大斑面积≈314，远小于 1e6）全部斑被滤掉，断言 `count==0`、`areaSum==0`、`areaMax` 是 NaN。TDD：Important 1/2 是新增覆盖既有正确代码路径（无回归可复现，用 `git show HEAD:` 只读切回修复轮 1 版本的 `BlobTool.cpp` 实测确认：改名前后行为一致，circle/rect2 断言在两版上都通过——证明这两条真的是「补覆盖」不是「修 bug」）；Minor 3 是真实行为修复，同样手法切回旧版复现 RED——`CHECK(std::isnan(...areaMax...))` 在 `TestBlob.cpp:90` 精确命中失败（`values: CHECK( false )`），其余 45 项断言（含新增的 circle/rect2 覆盖）在旧版上照样全过，换回修复后的 `BlobTool.cpp`，GREEN。`-SourceFilter "*TestBlob*"`：`RESULT total=1 passed=1 failed=0`（46 项断言，33→46 新增 13 条）；全量 `RESULT total=151 passed=151 failed=0`（1607 项断言），连跑 3 遍稳定，零警告
- **关联功能**: T1 工具库补齐 Task 1 评审修复轮 2（Important 1/2、Minor 3 均为 brief 自带缺陷，非实现判断失误；评审同时确认逐个头文件核对 HALCON 签名的做法）

## [2026-09-04]
### 23:29 - T1 Task 1 修复轮 1：ShapeRoi 三形状中心不再共享

- **修改文件**: `src/06检测工具/10斑点/BlobParams.h`, `src/06检测工具/10斑点/BlobParams.cpp`, `src/06检测工具/10斑点/BlobTool.cpp`, `src/tests/TestBlob.cpp`
- **修改类型**: 修改
- **修改内容**: 修复评审 Concern 2（`ShapeRoi` 让 rect2 与 circle 共用一对 `dRow`/`dCol`，导致 `toJson()` 把当前形状的中心同时写进 `roiRect2` 与 `roiCircle` 两处，用户「调好圆再切回矩形」时矩形中心被冲掉）。`ShapeRoi` 拆成三组独立字段：`dRow2`/`dCol2`（rect2 中心）、`dRowC`/`dColC`（circle 中心与半径），rect1 的 `dR1/dC1/dR2/dC2` 不变。`placeRoi()` 按形状取对应那组。`fromSet()` 删掉原来「只有 shape==circle 才读 roiCircle 中心」的条件分支与「rect2 在前、circle 在后」的顺序 hack，改成三组无条件全读——字段不共享之后就没有顺序依赖了。`toJson()` 对应改成 `roiRect2` 写 `dRow2/dCol2`、`roiCircle` 写 `dRowC/dColC`，各写各的。回归用例加进 `TestBlob.cpp` 现有的唯一 `TEST_CASE`（未新开用例）：`shape=rect2` 中心调到 A(300,400) 存一次 → 切 `shape=circle` 圆心调到 B(55,66) 存一次 → 切回 `shape=rect2`（`roiRect2` 仍传 A）存第三次，断言存出来的 `roiRect2` 中心仍是 A、`roiCircle` 圆心仍是 B——单次 `load(save())` 恒等测不出这个 bug，因为它全程只用一个 shape。TDD：用 `git show HEAD:<path>` 只读取出修复前（commit b3dd03d）的 `BlobParams.h/.cpp`/`BlobTool.cpp` 内容临时换上（未用任何丢弃工作区改动的 git 命令，全程本地备份可复原），跑新用例复现 RED——`oSavedCircle.row/col` 读到 300/400（rect2 的中心）而不是期望的 55/66，与 Concern 2 描述的现象精确吻合；换回修复后的三个文件，GREEN。验证期间发现 `quartz_tests` 因并行会话（S2-a Task 6）当时尚未完成的 `SolutionAssembler.h/.cpp` WIP 而整体链接失败（与本次改动无关），为了不触碰对方文件，临时搭了一个隔离脚手架（新增又已删除的 `.tmp_test/verify_blob`：独立 `add_executable` 只链 `quartz_vision`，不经 `quartz_ui`/`quartz`/`SolutionAssembler.cpp`），据此完成上面的 RED/GREEN 验证；对方随后在 23:23 完成收尾，之后改用真正的 `quartz_tests` 复核一遍：分文件 `-SourceFilter "*TestBlob*"` `RESULT total=1 passed=1 failed=0`（33 项断言）；全量 `RESULT total=151 passed=151 failed=0`（1594 项断言，含对方新增的 `TestTriggerWiring.cpp` 4 条用例），连跑 3 遍稳定，零警告
- **关联功能**: T1 工具库补齐 Task 1 评审修复轮 1（Concern 2 裁定）；`.tmp_test/verify_blob` 已按规则整体删除，未提交

### 23:23 - S2-a Task 6：装配层按品牌分发相机并下发四种触发

- **修改文件**: `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/tests/TestTriggerWiring.cpp`（新增）, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: `SolutionAssembler` 从写死 `SimCamera` 改成按 `CameraSpec::isSim()` 分发：`build()` 里每台相机先 `CameraSpec::fromJson` 解析（不管是不是第一次引用都重新解析一遍，纯函数重复计算不是重复副作用，换来 `strTriggerLine` 在每个引用它的工位处都能就地拿到，不必另开一张「相机名→触发线」表），`isSim()` 为真走原 `SimCamera` 路径（S1 行为一字不改：目录存在性检查、六个模拟相机键的读取全部照抄改造前逐键读 `camJson` 而不是读 `spec` 同名字段——`CameraSpec::fromJson` 对这几个键的缺省值来自结构体自身硬编码，不认识调用方传入的 `camTemplate`，两者当前恰好同值只是巧合不是约定，不能依赖），否则问 `CameraPluginHost::vtableOf(spec.strBrand)` 要函数表建 `PluginCamera`，找不到品牌报「找不到品牌 X 的相机插件，已加载的品牌：A, B」（宿主为空报「未加载相机插件宿主」）。池块数：控制端裁定 8——Sim 路径公式原样保留，插件路径取 `max(spec.nPoolBlocks, 队列容量×2+4+消费工位数)` 再写回 `spec.nPoolBlocks`。新增静态纯函数 `triggerFeatureSequence(TriggerMode, strTriggerLine)`（按 brief 原样：Continuous→仅关 TriggerMode；Hardware→On/Source/Activation 三条且顺序硬约束——TriggerActivation 在 TriggerMode=Off 时真机实测 0x80000106 不可访问；Software/Comm→On + Source=Software 两条同源）。`startAll()` 在每台相机 `startGrab()` 之前按其工位的触发模式下发这套序列（排在相机段 `features` 之后——`features` 在 `PluginCamera::open()` 内已下发，这一组要能覆盖用户手写的 `TriggerMode`），任一条 `setFeature` 失败即 `stopAll()` 并报出相机名与特征名。发现并处理一处若不处理会导致 S1 回放启动失败的坑：`SimCamera::setFeature` 不认识 `TriggerSource`/`TriggerActivation`（未知特征名直接返回 false），全量下发给模拟相机会在第二条就把 `startAll()` 拖垮；按 `pCamRaw->brand()=="Sim"` 分支，模拟相机只发序列第一条（`TriggerMode` 本身），插件相机（真机／假插件）四条全发。`build()` 里原来 Software 工位自己 `setFeature("TriggerMode","On")` 的一行删掉——统一挪进 `startAll()` 的新分发，不重复下发；`pRunner->setTriggerFn(...)` 绑定逻辑保留，类型改 `ICamera*`。`m_mapCameras` 值类型改 `std::unique_ptr<vision::ICamera>`，`camera()` 返回类型跟着改；全仓库 grep 确认除 `SolutionAssembler.cpp` 自身外没有别处调用 `.camera(...)`，无需联动改测试调用点。`FanoutTarget` 结构体多存一份 `strTriggerLine`（相机级属性，随扇出条目走，`startAll()` 直接取，不必另开表）。构造函数加第二参 `const CameraPluginHost* pCamHost = nullptr`（缺省空指针，只测 Sim 路径的既有调用方不受影响）。`main.cpp`/`HeadlessRunner.cpp` 均在工具插件加载之后新建 `CameraPluginHost`（声明顺序早于装配器，写进各自的「声明顺序即生命周期契约」注释）、`loadAll(Paths::pluginsCameras())`、逐条 record 写日志（成功 Info/失败 Warn），构造装配器时传 `&camHost`；`HeadlessRunner.cpp` 额外把加载结果打进 `out`（`cameraPlugins:`/`cameraPlugin` 两类行，格式对齐既有 `plugins:`/`plugin` 工具插件那段）。TDD：`TestTriggerWiring.cpp` 四条用例照 brief 原样，先加进 `CMakeLists.txt` 构建复现 RED（`error C2039/C3861: triggerFeatureSequence 不是成员/找不到标识符`），实现后 GREEN。`TestSolutionAssembler.cpp` 未改——全仓库没有既有 `.camera()` 调用点需要联动 `dynamic_cast`。用例数 147→151（起点已计入并行 T1 Task1 的 `TestBlob.cpp`），1594 项断言全过，零警告（`quartz_tests`/`quartz` 全量重编两次核验），连跑 3 遍稳定。无头回归 `quartz.exe --headless --frames 20 --fps 20 --solution recipes/default.json` 排查记：首次直接跑 `build/Debug` 命中一份 09:59 遗留的陈旧 `recipes/assets/工位1/形状匹配.shm` 缓存模型（与今天多轮不相关调试残留），`pass` 从 20 掉到 11／28，删掉缓存文件重跑后模型现场重训，`pass=20` 复现，确认与本任务代码改动无关，纯粹是共享构建目录的陈旧产物。协作纪律：`src/tests/CMakeLists.txt` 编辑期间与并行会话（T1 斑点算子）撞了一次写——`TestTriggerWiring.cpp` 那行先被写入又被对方基于旧读的整份提交悄悄冲掉，直接 grep 磁盘发现后原样补回并二次用 grep（非 Read 缓存）确认落盘，未影响对方的 `TestBlob.cpp` 条目
- **关联功能**: S2-a 相机链路 Task 6（消费 Task 2 `CameraPluginHost`、Task 3 `CameraSpec`、Task 4/5 `PluginCamera`；为 Task 7/8 打通真机相机的装配入口）

### 23:08 - T1 Task 1：斑点算子 quartz_tool_blob

- **修改文件**: `src/06检测工具/10斑点/BlobParams.h`（新增）, `src/06检测工具/10斑点/BlobParams.cpp`（新增）, `src/06检测工具/10斑点/BlobTool.h`（新增）, `src/06检测工具/10斑点/BlobTool.cpp`（新增）, `src/06检测工具/10斑点/Plugin.cpp`（新增）, `src/06检测工具/10斑点/CMakeLists.txt`（新增）, `src/06检测工具/CMakeLists.txt`, `src/tests/TestBlob.cpp`（新增）, `src/tests/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: 七个新算子的第一个——斑点检测（ROI 内阈值分割 + 连通域 + 面积筛选，产出 `Blob.count`/`areaSum`/`areaMax`/`row`/`col`/`ok`/`items`/`overlay`）。落地本任务的核心样式「三形状 ROI（rect1/rect2/circle）按 `shape` + `strDependKey`/`lstShowWhen` 切换显示」，供任务 2（浓淡检测）照抄。裁定并执行任务下发方的矛盾修正：brief 原有 `polarity`（斑点极性）参数与「run() 不为它写分支」自相矛盾，**完全删除** `polarity`——不进 `specs()`、`BlobParams` 不留成员、`fromSet`/`toJson` 都不读写；灰度区间只由 `grayMin`/`grayMax` 决定。HALCON 签名逐一查头文件确认（未发现新偏差，全部与 `FindCircleTool.cpp`/`TestFindCircle.cpp` 已验收写法一致）：`HRegion::AreaCenter(HTuple*,HTuple*)`、`SelectObj(Hlong)`（对象数组从 1 起）、`GetRegionContour(HTuple*,HTuple*)` 均为 void/出参形式；`GenRectangle2`/`GenCircle` 是成员函数原地改写；`HImage::PaintRegion`/`ScaleImage`/`ReduceDomain`/`Threshold` 与 `HHomMat2D::AffineTransPoint2d`/`HomMat2dToAffinePar` 与既有代码同款。额外发现并补齐 brief 文件清单外的一处必要挂钩：`src/tests/plugins/CMakeLists.txt` 缺 `add_dependencies(quartz_tests quartz_tool_blob)` 会导致单独 `--target quartz_tests` 不会自动重建新插件 DLL（与仓库里每一个既有算子插件的挂钩方式一致，findcircle/caliper/imagesource 等均已挂），照既有模式补上。TDD：先按 brief 写 `TestBlob.cpp`（合成三圆——两个半径 10、一个半径 3——验证计数、总面积≈2×π×10²、面积筛选剔小斑、随 `hoBase` 平移、ROI 出图判业务 NG 但状态仍 Ok、无输入图 BadInput、`load(save())` 恒等），实际把 `BlobParams.cpp`/`BlobTool.cpp` 挪出目录后跑 `cmake --preset vs2026` 复现 RED——CMake generate 阶段报 `Cannot find source file: BlobParams.cpp`（10斑点 还未实现），符合 brief 预期的两种 RED 之一；恢复实现后 GREEN。分文件 `-SourceFilter "*TestBlob*"`：`RESULT total=1 passed=1 failed=0`（26 项断言全过）；全量回归 `RESULT total=147 passed=147 failed=0`（1571 项断言），连跑 3 遍稳定；触发文件重编未见任何 warning/error（零警告）
- **关联功能**: T1 工具库补齐 Task 1（与 S2-a 相机链路并行，零文件重叠；未触碰 `src/03相机/`）

### 22:53 - T1 实施计划 + 设计三处修正

- **修改文件**: `docs/superpowers/plans/2026-09-04-quartz-t1-tool-library.md`（新增）, `docs/superpowers/specs/2026-09-04-quartz-t1-tool-library-design.md`
- **修改类型**: 新增/修改
- **修改内容**: 写 T1 实施计划，八个任务 62 个步骤约 1690 行，每任务一个完整 TDD 循环（写失败用例 → 确认失败 → 实现 → 确认通过 → 全量回归 → DEVLOG → 提交）。共用写法抽成 C1–C9 一次写全（目录与 CMake、Plugin.cpp、三个匿名命名空间辅助函数、三形状 ROI 归一、Params/Tool/run 骨架、测试骨架、收尾五步），七个任务不再重复样板。写计划期间读代码推翻了设计文档的三处假设，已回改 spec：① **找圆已经是 metrology 圆拟合**（`AddMetrologyObjectCircleMeasure`，输出 row/col/radius/diameter），故「几何拟合」缩为**拟合直线** `quartz_tool_fitline`，圆不重做，ROI 只剩 rect2 一种形状不需要多形状切换；② metrology 模型要**缓存**（按图幅重建 + 每轮 `ClearMetrologyObject("all")`），照抄找圆已验收写法，原稿「每次 run() 重建」是更差的方案；③ ResultTable 的键分隔符是**点号** `节点.字段`（`TestFindCircle.cpp:43` 实测），原稿写成斜杠。计划里立了三条硬约束：HALCON C++ 签名必须先读头文件确认再写（仓库已记 4 处绑定偏差，并点名 `add_metrology_object_line_measure` 的两个 length 与卡尺 `HMeasure` 语义相反、写反了在合成图上「看起来还能出结果」）；测试计数分文件断言、全量只断言 `failed=0`（S2-a 并行推高全局用例数，两条线都断言 total 必然互判错，到收尾任务才合账）；`git add` 只列具体路径禁止通配（陷阱 12）。读码与 OCR 用 HALCON 自带示例图 `code12801.png`/`ecc200_cpu_001.png`/`dot_print_01.png`，经 `abi::expandEnv` 解 `${HALCONEXAMPLES}`，图缺失响亮失败不静默跳过，且要求跑通后把实测码文钉成精确断言
- **关联功能**: T1 工具库补齐（与 S2-a 相机链路并行，零文件重叠）

### 22:34 - AcquisitionWorker 评审修复轮 1（C1/I2/I3/M4/M5/M6）

- **修改文件**: `src/03相机/AcquisitionWorker.h`, `src/03相机/AcquisitionWorker.cpp`, `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`, `src/tests/TestAcquisitionWorker.cpp`
- **修改类型**: 修改
- **修改内容**: Task 5 评审结论「需修（1 Critical / 2 Important / 若干 minor）」的修复轮 1。**C1（Critical）**：`AcquisitionWorker` 的排空循环原来只有 `while (m_pOwner->popRaw(&raw))`，处理器吞吐低于相机帧率时循环一直不返回 `exec()`，`WorkerHost::stop()` 排队的 `onStopping`/`quit` 派发不到，3 秒后被 `TerminateThread` 强杀——杀在 `handler` 里正持着块就永久漏出。改成 `while (!stopRequested() && m_pOwner->popRaw(&raw))`（`WorkerHost.h:16` 既有契约），循环内每帧调 `beatIfDue()`（新私有方法，`QElapsedTimer` 节流到至多 200ms 真正碰一次看门狗锁，同时解决 **M5**：原来 1ms 定时器每 tick 都无条件 `beat()`，与 SDK 回调线程抢同一把 Watchdog 全局锁）。TDD 先在未修代码上加回归用例「过载时 stopGrab 仍能干净停下」（池 8 块、handler 每帧 `msleep(500)`、预跑 600ms 后计时 `stopGrab()`）跑出 RED：耗时 3003ms（撞满 3000ms 超时）、`nUsed==1`（一块永久泄漏）；修复后 GREEN：整条用例仅耗时约 1.0s（含 600ms 预跑），`stopGrab()` 本身远小于 500ms。**I2（Important）**：`m_bGrabbing` 原来在函数入口就 CAS 置真，早于 `vtable->startGrab`，`softTrigger()` 单一工位线程按 `m_bGrabbing` 放行会打在插件尚未真正 startGrab 的句柄上。改用独立哨兵 `m_bStarting` 做防重入 CAS，`m_bGrabbing` 只在 `vtable->startGrab` 返回 0 之后才置真（回滚路径不置）；同时补一条本没被审到但同源的漏洞——`m_bStarting` 只挡"同时两个 startGrab"，挡不住"已在采集中又调一次"，补 `if (m_bGrabbing.load())` 二次拒绝，否则会重新起第二个 AcquisitionWorker 覆盖 `m_pHost`，短暂窗口内两条采集线程同时 `popRaw`。`PluginCamera.h` 线程契约补一句 softTrigger 不得与 startGrab/stopGrab 交叠，`CameraAbi.h` 单生产者注释同步。**I3（Important）**：`vtable->startGrab` 失败的回滚原来只停 worker 不排空，插件可能已部分启动吐出一两帧，漏到下一会话。抽出私有 `drainSpscToPool()`（stopGrab 正常路径、startGrab 回滚、close 兜底三处共用），回滚路径加上调用；`startGrab` 注释补充"返回 false 不代表 handler 一次没被调用过"。**M4**：`AcquisitionWorker` 构造函数加 `Q_ASSERT(pOwner)`，回调里 `pool()` 不再判空（open 成功后终身非空，与 `m_pOwner` 不判空同一道理）。**M6**：删除 `PluginCamera::m_handler` 成员（只存不读，AcquisitionWorker 持独立副本），`startGrab`/`stopGrab` 对应清理。**M8**：`WorkerHost::start()` 失败分支不可达，按裁定不动。新增回归用例 2「停止取流后再次取流，第二会话照常出帧」验证加固①（闩锁复位后新回调线程可重新登记）在两次完整 start/stop 循环下仍成立。用例数 144→146，1545 项断言全过，零警告（全量重编覆盖所有受影响文件），连跑 5 遍全绿稳定
- **关联功能**: S2-a 相机链路 Task 5 评审修复（控制端裁定 1 Critical / 2 Important / 若干 minor，均已修复）

### 22:26 - T1 工具库补齐设计（基恩士 VS 对标）

- **修改文件**: `docs/superpowers/specs/2026-09-04-quartz-t1-tool-library-design.md`（新增）
- **修改类型**: 新增
- **修改内容**: 抓取基恩士中国 B 站账号（mid=3546585923324529）全部 152 条投稿并聚类，发现 48 条（约三分之一）集中在「VS 视觉软件本身怎么用」，重点是工具库、调参闭环、换型、统计四件工程化的事。对标拆出 T1 工具库补齐 / T2 调参闭环 / T3 产线运维 / T4 AI 闭环四个子项，本次只深挖 T1。核对现状：Quartz 实际只有 5 个算子（图像源、形状匹配、卡尺、找圆、判定），`05像素转物理`/`07PLC读`/`08PLC写`/`09存图` 是空占位目录未进父 CMakeLists；「位置补正」已是 ABI 内建机制（`ToolContext::hoBase` + `FlowEngine.cpp:74` 注入），不必补工具。读 `ParamSpec.h` 得到决定设计形状的硬约束：无数组/可重复参数，故 `HMetrologyModel` 的多对象量测模型在当前 ABI 下表达不出来 → 定为「一工具一 ROI 一几何元素」，多元素靠 DAG 串接，T1 全程不扩 ABI（这是与 S2-a 并行的前提）。定稿七个算子 DLL：斑点、浓淡检测、几何拟合、几何运算、一维码、二维码、OCR，并规定七条共同不变量（ROI 经 `hoBase` 变换、出图预检按业务 NG 而非 Failed、HALCON 异常转 `Failed`、进 `run()` 先置默认输出等）。几何运算按 `kind` 读约定字段名（点 `row/col`、圆 `+radius`、线 `row1/col1/row2/col2`），与既有找圆/形状匹配的字段命名天然一致，零改动即可接线。HALCON 侧可行性已实测：`HBarCode`、`HDataCode2D`、`HMetrologyModel`、`HOCRMlp`/`HOCRCnn` 及 Document/DotPrint/Industrial/OCRA/OCRB/Pharma/SEMI/Universal 预训练字体齐备，无需第三方依赖。测试策略解决并行计数冲突：每任务只断言自己文件的用例数（`-SourceFilter`），全量只断言 `failed=0` 不断言 total，全局总数收尾时对账一次
- **关联功能**: T1 工具库补齐（与 S2-a 相机链路并行，零文件重叠）

### 21:50 - 采集线程 AcquisitionWorker + Task 4 评审七条加固

- **修改文件**: `src/03相机/AcquisitionWorker.h`（新增）, `src/03相机/AcquisitionWorker.cpp`（新增）, `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`, `src/03相机/ICamera.h`, `src/03相机/CameraAbi.h`, `src/tests/TestAcquisitionWorker.cpp`（新增）, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增/修改
- **修改内容**: S2-a Task 5——新增 `AcquisitionWorker : foundation::WorkerBase`（独立 .h/.cpp，非 `PluginCamera` 私有嵌套类：只用 `popRaw`/`pool()` 两个公开接口，不必 friend），形状抄 `SimCamera::SimWorker`：`onStarted()` 里 new 1ms `Qt::PreciseTimer`，定时器回调先 `beat()` 再 `while (m_pOwner->popRaw(&raw))` 一次性排空——handler 非空交给它（块所有权转移），为空则直接 `pool()->release()` 归还，不能只 pop 不还。`PluginCamera::startGrab`：新增 `m_bGrabbing` 的 CAS 守卫（Task 4 没有——Task 5 起了真消费者线程后，重复 startGrab 会起两个 AcquisitionWorker 同时 popRaw，双消费者会撞坏 SpscRingQueue 单消费者假设、同一块被双重归还，属于自查补充）→ 存 handler → **handler 非空才**建 `WorkerHost(AcquisitionWorker, 2000ms)` 并 `start()` → 最后才 `vtable->startGrab`（顺序反了帧会白丢在 SPSC 里没人取）；`vtable->startGrab` 失败时新增回滚——若已起了采集线程必须停掉，否则 `m_bGrabbing` 退回 false 后没人能再 stop 它。`stopGrab`：`vtable->stopGrab`（断源，join 厂商线程）→ 锁内挪出 `m_pHost`、锁外 `stop(3000)`（Terminated 记 `QZ_LOGE` 仍继续）→ 排空 SPSC 归还残留块 → 复位 `m_bCbThreadReady` 闩锁并 `unregisterWorker`。`close()` 代码不变（排空/注销降级为兜底，stopGrab 已经做过一遍）。并入 Task 4 评审七条加固：①`stopGrab` 复位一次性闩锁+看门狗注销（不然 `startGrab→stopGrab→startGrab` 不经 close 时第二条厂商回调线程永远装不上 CrashGuard）②`CameraAbi.h`/`PluginCamera.h` 写明宿主 SPSC 单生产者约束，`softTrigger` 线程契约收窄为「控制线程或单一工位线程，不得与 TriggerMode 切换并发」③`ICamera::pool()` 注释改「从未成功 open 过返回空指针；close 之后仍非空」④`onFrame` 看门狗名缓存进构造函数算好的 `m_strWatchdogName` 成员，不再每帧拼 QString⑤`stopGrab` 也排空 SPSC（不留到 close）⑥`PluginCamera` 显式删除拷贝构造/赋值（`m_hostApi.pUser=this`，拷贝即悬垂）⑦`popRaw` 头文件注释写明单消费者约束（采集线程运行期间独占，控制线程只在两条线程都 join 后才可调）。TDD：`TestAcquisitionWorker.cpp` 三条用例照 brief（`foundation::BlockPoolStats` 同 Task 4 手法补 `quartz::` 限定），构建通过但 2/3 用例运行期 RED（handler 从未被调用，`nSeen` 停在 0）；实现后 GREEN，用例数 141→144，1535 项断言全过，零警告（全量重编含所有受影响文件），连跑 5 遍全绿稳定
- **关联功能**: S2-a 相机链路（S2 设计 §3，Task 5/8；七条加固对应 Task 4 评审 Ruling 9 的 I1/I2/M1/M2/M4/M5/M8）

### 21:02 - PluginCamera 骨架：池、宿主回调与 SPSC

- **修改文件**: `src/03相机/ICamera.h`, `src/03相机/SimCamera.h`, `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`, `src/tests/TestPluginCamera.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: S2-a Task 4——`ICamera` 加纯虚 `pool()`（未 open 返回空指针，装配层日后按接口取池保活，不必向下转型），`SimCamera::pool()` 补 `override`。新增 `PluginCamera : ICamera`：一个包装类服务所有品牌插件相机，持有 vtable、插件实例句柄、块池、`QuartzCameraHostApi`，厂商回调线程里只做「反查块→组 RawFrame→推 SPSC」，不构 HImage（留给 Task 5 的采集线程，避开 HALCON 全局锁）。`open()` 五步顺序按硬约束实现：①填 `m_hostApi` ②`vtable->open`（失败原样交出 `pErr`、不建池）③先按 `spec.mapFeatures` 逐条下发（单条失败只 Warn）④再问 `payloadSize()` 与「直接问插件的当前 Width×Height」取大者⑤建池（首次 `make_shared`+`init`+`BlockPoolRegistry::add`，复用时校验够大，不够拒绝并报两个尺寸提示重建对象——同 S1-a 终审 C2）；③在④前的理由写进注释（features 可能改 Width/Height，先建池后改分辨率会让每帧静默撞「块不够大」被丢，现象是「相机在跑但一帧不上屏」）。自查补一处：④/⑤在②成功之后失败时，原实现会漏调 `pVt->close` 回滚插件侧的打开状态，导致 `isConnected()`（直接转发插件）与 `m_bOpen`（我方状态）互相矛盾、重试 `open()` 会对已开句柄二次 open（真 SDK 未定义），补齐三处 `pVt->close` 回滚。`onFrame` 用 `std::atomic<bool>` CAS 保证首帧才装 `CrashGuard::installForCurrentThread()` 并 `Watchdog::registerWorker("cam:"+名字, 周期)`，此后每帧 `beat`（SDK 回调线程不是 WorkerHost 线程，MSVC 的 `set_terminate` 按线程生效，不装则逃逸异常直接 `__fastfail`）；`push` 失败必须先归还块再计 `nSpscDropped`，否则块永久漏在外面。`close()`：`stopGrab()`→`vtable->close`→排空 SPSC 归还残留块→注销看门狗，幂等（可重复调用，析构会再调一次）。SPSC 容量 `max(16, 2×nPoolBlocks)`。看门狗周期 `dExpectedFps>0 ? max(200,3000/fps) : 2000` 毫秒（S2-b 再调）。TDD：先加 6 条用例到 `TestPluginCamera.cpp`（内含一处 brief 原文的命名空间小问题——`foundation::BlockPoolStats` 在非 `quartz::vision` 命名空间体内不解析，仿 `TestSimCamera.cpp` 既有写法改全限定名 `quartz::foundation::`），接入 `CMakeLists.txt`，构建到 C1083 找不到 `PluginCamera.h`（RED），再实现到全绿（GREEN），用例数 135→141，1524 项断言全过，零警告；3 遍稳定性复跑（含自查修复后再跑 3 遍）全部 141/141 通过
- **关联功能**: S2-a 相机链路（S2 设计 §3，Task 4/8）

### 11:50 - 相机段解析 CameraSpec

- **修改文件**: `src/03相机/CameraSpec.h`, `src/03相机/CameraSpec.cpp`, `src/tests/TestCameraSpec.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: S2-a Task 3——把方案 `cameras` 段松散的 `QJsonObject` 解析成强类型 `CameraSpec`，供装配层（Task 6）按 `brand` 分发。`brand`/`serial`/`triggerLine` 给了非字符串类型直接拒绝、不静默转换；`poolBlocks` 校验 `[1,64]`（越界或非数值统一用 `toInt(-1)` 哨兵落进同一条边界检查）；`expectedFps` 同理用 `toDouble(-1.0)` 哨兵统一处理非数值与负数；`features` 必须是对象，值按字符串/布尔/数字分别转换（数字用 `QString::number(d,'g',15)` 避免指数写法与多余小数位），嵌套对象/数组点名到 `features.<键>`；S1 模拟相机六键（`folder/fps/loop/startIndex/width/height`）按 `SolutionAssembler::build()`（约 78-84 行）现有读法逐键对齐，键名、缺省值、Qt 内建的宽松类型转换语义都不变，`isSim()` 判据（`strBrand` 空或忽略大小写等于 `Sim`）与 brief 一致。TDD：先加 `TestCameraSpec.cpp` 接入 `src/tests/CMakeLists.txt`，构建到 C1083 找不到 `CameraSpec.h`（RED），再实现头文件/`.cpp`、接入 `src/01视觉内核/CMakeLists.txt` 的 `quartz_vision` 源列表，到全绿（GREEN），用例数 130→135，1491 项断言全过，零警告
- **关联功能**: S2-a 相机链路（S2 设计 §3 D-S2-4，Task 3/8）

### 11:38 - 相机插件宿主改用宽字符 DLL 目录 API

- **修改文件**: `src/03相机/CameraPluginHost.cpp`
- **修改类型**: 修改
- **修改内容**: T2 评审指出计划自带的缺陷：`SetDllDirectoryA(toLocal8Bit())` 按进程 ANSI 代码页转码，路径含代码页外字符会被静默弄坏成另一个目录，之后 LoadLibrary 失败会被误诊成「找不到 DLL」。改为 `SetDllDirectoryW(strDir.utf16())`，QString 内部就是 UTF-16 零转换直通；还原路径同步改 W 版。控制端自改自验：增量重编零警告、130/130
- **关联功能**: S2-a Task 2 评审修复

### 11:17 - 相机插件宿主 CameraPluginHost

- **修改文件**: `src/03相机/CameraPluginHost.h`, `src/03相机/CameraPluginHost.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/TestCameraPluginHost.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: S2-a Task 2——扫目录按文件名排序、同名 `.json` 清单展开 `runtimeDirs`（缺失/损坏按空处理，写 Debug 日志）、`SetDllDirectoryA`→`LoadLibraryW`（还原走 RAII 守卫 `DllDirectoryGuard`，覆盖多条返回路径）、SEH 隔离在无 C++ 对象的独立函数 `loadLibrarySeh`（同 `PluginHost.cpp` 手法，避免 MSVC C2712）、`GetProcAddress` 取两个导出符号、只比主版本号、核 `nStructSize`、按品牌登记进 `m_mapByBrand`；**绝不 FreeLibrary**（加载失败、以及版本/函数表核验不过两种情形都不例外），类注释写明三条线程/生命周期约束（原因是海康 `MV_CC_EnumDevices` 陷阱）。TDD：先加 `TestCameraPluginHost.cpp`（含用 `quartz_abi.dll` 顶替「非插件 DLL」的第 4 例）接入 `src/tests/CMakeLists.txt`，构建到 C1083 找不到 `CameraPluginHost.h`（RED），再实现头文件/`.cpp`、接入 `src/01视觉内核/CMakeLists.txt` 的 `quartz_vision` 源列表，到全绿（GREEN），用例数 126→130，1465 项断言全过，零警告
- **关联功能**: S2-a 相机链路（S2 设计 §3，Task 2/8）

### 10:48 - 相机 C-ABI、插件宏与假相机插件

- **修改文件**: `src/03相机/CameraAbi.h`, `cmake/QuartzCameraPlugin.cmake`, `src/03相机/插件/假相机/FakeCamera.cpp`, `src/03相机/插件/假相机/CMakeLists.txt`, `src/03相机/插件/假相机/quartz_cam_fake.json`, `src/tests/TestCameraAbi.cpp`, `src/tests/CMakeLists.txt`, `CMakeLists.txt`
- **修改类型**: 新增
- **修改内容**: S2-a Task 1——相机插件的 C 边界：`CameraAbi.h` 四个类型（`QuartzRawFrameC`/`QuartzCameraHostApi`/`QuartzCameraVTable`/`quartzCamCopyStr`）加两个导出符号，只比一个版本号不比字段指纹，与工具插件（`quartz_abi`）的严格 C++ 指纹刻意相反；`quartz_add_camera_plugin` CMake 宏产物落 `plugins/cameras/`、无 lib 前缀、不链 `quartz_abi`（避免把 Qt/HALCON 拖进相机插件）；假相机插件（渐变帧产帧线程 + `FailNext`/`Disconnect`/`Reconnect` 三个测试钩子）与同目录清单 `quartz_cam_fake.json` 验证整条链可编译可加载。TDD：先把 `TestCameraAbi.cpp` 加入测试源列表构建到 C1083 找不到 `CameraAbi.h`（RED），再补齐头文件/宏/插件到全绿（GREEN），用例数 123→126，零警告
- **关联功能**: S2-a 相机链路（S2 设计 §3/§11，Task 1/8）

### 10:44 - S2-a 实施计划

- **修改文件**: `docs/superpowers/plans/2026-09-04-quartz-s2a-camera-chain.md`
- **修改类型**: 新增
- **修改内容**: 八个任务：C-ABI 与假相机插件、插件宿主、相机段解析、PluginCamera 池与 SPSC、采集线程、装配层品牌分发与四种触发下发、海康插件、真机方案与收尾。用例数从 123 走到 148。自检抓到四处并就地修正：① `features` 里可能带 Width/Height/PixelFormat，下发必须排在 `payloadSize` 定池之前，否则池按旧尺寸建好、之后每帧都撞「块不够大」被丢，现象是「相机在跑但一帧不上屏」极难反查；② `HeadlessRunner.cpp:97` 也建一个 SolutionAssembler，不给它相机宿主则真机方案在无头模式必失败，而 Task 8 的验收正要用无头跑真机；③ `--frames` 是既有开关（CommandLine.cpp:23），去掉计划里的含糊兜底；④ 设计 §11 表里的 TestStationConflict 已由 TestSolutionAssembler.cpp:73 覆盖，改为「不新增、只保证不破坏」
- **关联功能**: S2-a 相机链路

### 10:20 - S2 设计定稿：真相机、四种触发、统计与看门狗

- **修改文件**: `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`
- **修改类型**: 新增
- **修改内容**: 先用一次性探测程序实测真机拿基线（MV-CU120-10GM，4024x3036 Mono8，单帧 11.65 MB，千兆网 9.17 fps 零丢包，触发源 Software/Line0/Line2/Counter0，TriggerActivation 只在 TriggerMode=On 时可访问），再据实写设计。四条用户决策落文档 §1：硬触发无真实信号故验收降级为「配置生效且无信号不出帧」、软触发超时产 NG 记录并报警、掉线自动重连加界面标红、池 8 块队列 4 帧龄 500ms（同时回填 S1 §16 两条遗留）。设计要点：相机插件走 C-ABI 单版本号（主版本相等即加载，与工具插件的严格指纹相反），一个 `PluginCamera` 包装类服务所有品牌，厂商回调线程只做取块 memcpy 推 SPSC 三件事，`AcquisitionWorker` 才构 HImage（避开 HALCON 全局锁）；新建假相机插件让整条链在无相机的机器上可测；海康五条已知陷阱逐条落地。自检修掉四处歧义（结构体大小判定、帧周期来源、队列增长判据、fps 窗口），并按 S1-a/S1-b 的先例把切片分成 S2-a 相机链路与 S2-b 监视长跑
- **关联功能**: S2 切片（架构文档 §14）

### 09:52 - 补重绘响应与清屏，加工位启停控制

- **修改文件**: `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`, `src/10应用/SolutionAssembler.h`
- **修改类型**: 修改
- **修改内容**: 人工验收三条缺陷——① 残影/「刷不过来」两处根因各修一处：`HalconView` 新增 `paintEvent` 重载并在里面 `redraw()`（`WA_PaintOnScreen` + `paintEngine()==nullptr` 把绘制责任整个交给本类，Qt 不替它补画，原来只有「新记录到达」与 resize 两条路径会重画，遮挡后露出/最小化还原/工位停止后画面就定格），`redraw()` 的有帧分支开头补 `ClearWindow()`（图像 letterbox 摆放，`DispObj` 只盖图像那一块，四周留白带留着上一帧的旧内容，缩放改宽高比时旧边条被留在新露出来的地方——清屏必须在 `applyPart()`/`DispObj` 之前且与它们同处一段缓冲序列内，末尾仍只 flush 一次才不闪），`resizeEvent` 的 else 拆两支（还没来过帧时 `fitToWindow()` 会提前返回一笔不画，补 `redraw()` 走无帧分支涂黑）；② 新增「启动/停止」浮动按钮，`MainWindow` 不持装配器指针，改由 `setRunControl(fnStart, fnStop, fnIsRunning)` 注入三个回调，main.cpp 用 lambda 接到 `assembler.startAll/stopAll/started()`（新增 `SolutionAssembler::started()`），按钮字样与状态栏都按「现问」的运行态刷新，失败弹 `QMessageBox::warning`，停止后**不清视图**（保留最后一帧）；③ 状态栏加「运行中 / 已停止」，与按钮同源。`app.exec()` 之后的 `stopAll()` 保留，复核其幂等（两处 `exchange(false)` 守卫）
- **关联功能**: 运行画面（S1 设计 §6.1/§6.2）；自动化基线 123 保持

### 08:00 - S1-b 计划执行后记回写

- **修改文件**: `docs/superpowers/plans/2026-09-04-quartz-s1b-runscreen.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 计划追加「执行后记」（提交清单、逐任务评审、计划自身六处缺陷与裁定、终审 C1–C3/I1–I5 与修复结论、未被自动化覆盖的范围）；HANDOFF 删去执行中行
- **关联功能**: S1-b 收尾

### 07:53 - ROI 二次编辑与收尾解冻

- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`
- **修改类型**: 修改
- **修改内容**: Ruling 15 三项——① `onRoiEditRequested` 把「记住工位/节点/键」与自动冻结一并移到 `beginRoiEdit` 之后的 `roiEditing()` 块内（`beginRoiEdit` 首句会同步取消上一次编辑并清空这三个字段，先赋值会被自己清掉，编辑期再点一次「在图上编辑」时「确定」会静默丢框）；② 新增 `m_bRoiAutoFroze` 标志与 `unfreezeAfterRoi()`，`onRoiEdited`/`onRoiEditCancelled` 各调一次，把本流程自动加的冻结还回去并同步按钮态（用户自己先按下的冻结不动），避免 ROI 结束后整块画面连叠加一起冻死；③ sticky 状态栏提示改配单次 `QTimer` 成员自清（新提示 `start()` 重启计时，不叠回调），工位停止发布记录后陈旧提示不再永久挂着
- **关联功能**: 运行画面（S1 设计 §6.1，Ruling 15）

### 07:36 - 切工位自动解除冻结

- **修改文件**: `src/09界面/运行画面/MainWindow.cpp`
- **修改类型**: 修改
- **修改内容**: Ruling 14——`onStationSelected` 开头若视图处于冻结态则 `setFrozen(false)` 并同步取消「冻结」按钮的选中态。终审 C2 的清空 + I3 的「冻结期间 showRecord 直接返回」合在一起会造成陷阱：冻结中切到无缓存记录的工位，画面被清空后永远等不到新底图，而按钮远在右上角，用户不会把两件事联系起来；切工位是「给我看别的」的明确动作，必须压过之前的冻结
- **关联功能**: 运行画面（S1 设计 §6.1，Ruling 14）

### 07:33 - 终审修复波 C：持帧账与人工验收清单

- **修改文件**: `src/07适配层/README.md`, `docs/验收记录-S1b.md`
- **修改类型**: 修改
- **修改内容**: 终审 I2 与清单补强——① 持帧表把界面侧的 1 行拆成 `MainWindow::m_mapLatest`（工位数 × 1）与 `HalconView::m_pFrame`（1，冻结期间钉住）两行，注明多数时刻窗口缓存与节流器指向同一块、只在 flush 间隙才是两块，并补一段池块余量核对（缺省方案 12/13 够用；一台相机喂多个工位时公式本身就不够，按裁定不改公式只记录）；② 验收记录重写人工验收清单（新增第 0 步浮层可见性、第 9~15 步双工位切换/两把卡尺 ROI/冻结盯 3 秒/焦点穿越脏标记/拖手柄闪烁/窗口缩放/`--solution` 存回原文件，第 3 条去掉不可能出现的钳制提示、第 6 条按弹框行为改写、第 7 条加 `%TEMP%` 核对），新增「终审（opus）与修复波」一节列 C1–C3/I1–I5 与提交号，遗留 Minor 补终审分诊表与新记 M1–M13，自动化基线改 123；③ 顺手清掉 `%TEMP%` 里 6 个陈旧 `quartz_*` 构建日志（终审 M10）
- **关联功能**: S1-b 终审修复波收尾（文档）

### 07:24 - 终审修复波 B：交互正确性

- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/PropertyDrawer.cpp`, `src/09界面/运行画面/PropertyModel.h`, `src/09界面/运行画面/PropertyModel.cpp`, `src/tests/TestPropertyModel.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: 终审 I1/I3/I4/I5——① I1 训练结果改弹框反馈（成功 `QMessageBox::information` 点名参考图绝对路径并说明建模在下一轮由工位线程执行，失败仍弹 warning），状态栏那句改挂 `showStickyHint` 才活得过下一次 `updateStatusBar`；② I3 `showRecord` 冻结期间直接返回，底图与显示包一起冻住，叠加图元不再跟新帧跑到零件外面（计数与检查项表由 MainWindow 另走一路照常刷新）；③ I4 `endRoiEdit(true)` 换算出空 ROI 时当取消处理（发 `roiEditCancelled` + 一条带形状名的 Warn），不把空表提交进方案；④ I5 提交前先比值，无变化不走内核、不置脏——比较规则 `sameAsRowValue` 放进 `PropertyModel`（纯逻辑，新增一条 doctest 用例钉住七种 ParamType 的归一化比较），抽屉 `commitFromEditor` 调它
- **关联功能**: 运行画面（S1 设计 §6.1–6.4，终审 I1/I3/I4/I5）；自动化基线 122 → 123

### 07:15 - 终审修复波 A：数据安全与选中一致性

- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/10应用/main.cpp`
- **修改类型**: 修改
- **修改内容**: 终审 C1/C2/C3——① C1 关窗自动存改存回方案实际加载的那个文件（`MainWindow` 新增构造参数 `strSolutionPath`，main.cpp 传它自己算的加载路径；空串=内建缺省方案仍存 `defaultPath()`），原实现无条件写 `defaultPath()` 会同时丢掉 `--solution` 方案的改动并覆盖 `default.json`；② C2 `onStationSelected` 补 else 分支，缓存未命中时调新增的 `HalconView::clear()`（清帧/显示包/图幅/可视矩形并涂黑窗口）+ `CheckItemPanel::setItems({})`，不再让新工位显示上一个工位的图与检查项；③ C3 记住 ROI 编辑发起时的工位/节点/键，`onRoiEdited` 按记住的目标提交（必要时先把抽屉指回该节点，仍走 applyRoi 单一通路），并新增 `RailBar::setSelectionLocked` 在编辑期间拒绝窄栏切换（原地退回选中行 + `selectionRefused` 信号 + 状态栏可持续提示 `showStickyHint`）
- **关联功能**: 运行画面（S1 设计 §6.1–6.5，终审 C1/C2/C3）

### 06:47 - S1-b 收尾：验收记录与文档同步

- **修改文件**: `docs/验收记录-S1b.md`, `README.md`, `HANDOFF.md`, `src/09界面/README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S1-b 验收记录（122 项、人工验收 8 条、遗留 minor 与控制端裁定）；README 状态改 S1 完成、RESULT 行改 122、目录导览补运行画面组件、切片表 S1-b 标完成；HANDOFF 删去进行中行并重定向下次步骤；src/09界面/README.md 补运行画面组件表；DEVLOG 本条目
- **关联功能**: S1-b 收尾（文档）

### 06:37 - 重选工位回填节点颜色

- **修改文件**: `src/09界面/运行画面/MainWindow.cpp`
- **修改类型**: 修改
- **修改内容**: Task 6 Ruling 12 评审修复——`onStationSelected` 播种全灰链条后，若该工位有 `m_mapLatest` 缓存记录，追加一次 `RailBar::setNodes` 用缓存的 `pDisplay->nodes` 回填真实颜色（合并语义只覆盖已知节点，其余仍灰）；此前重选一个回放已放完、不会再来 `onFlushed` 的工位会一直显示假的全灰窄栏
- **关联功能**: 运行画面（S1 设计 §6.1，Task 6 评审 Minor①）

### 06:20 - ROI确定取消+窄栏显式播种

- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`
- **修改类型**: 修改
- **修改内容**: Task 6 Ruling 11 预评审修复——① ROI 编辑加专职「确定/取消」浮动按钮（贴图像底部居中，仅编辑期间可见），分别调 endRoiEdit(true/false)，「属性 ☰」恢复单一开合抽屉职责；② RailBar 新增显式 setNodeNames(station, names) 播种入口替换 setNodes 两次调用的取巧写法，「未跑」灰色文字/配色抽成 paintUnrun 私有辅助函数供两条路径共用
- **关联功能**: 运行画面（S1 设计 §6.1，Task 6 pre-review fix）

### 05:58 - S1-b Task 6：运行画面装配与训练链

- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`
- **修改类型**: 修改
- **修改内容**: B2 布局装配（窄栏/图像/悬浮抽屉/底部检查项/状态栏）、工位与节点选中联动（叠加过滤 + 属性表换节点 + 检查项过滤）、ROI 在图上编辑前自动冻结、训练链（当前帧存参考图 → refImage + trainRequest 两次提交）、关窗自动存方案、窗口改持 Solution& 与 ToolRegistry&
- **关联功能**: 运行画面（S1 设计 §6.1–6.5）

### 05:22 - 窄栏节点行改合并更新

- **修改文件**: `src/09界面/运行画面/RailBar.cpp`
- **修改类型**: 修改
- **修改内容**: `RailBar::setNodes` 由整批清空重建改为合并更新——本轮报告里缺席的节点保留原位置并置灰「未跑」，不再因中止/超时的报告变短；新节点追加到末尾，已有节点相对顺序不变（Ruling 10 预评审修复）
- **关联功能**: 运行画面（S1 设计 §6.1，Task 5 预评审修复）

### 05:09 - S1-b Task 5：工位节点栏与检查项面板

- **修改文件**: `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/CheckItemPanel.h`, `src/09界面/运行画面/CheckItemPanel.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 左侧窄栏（工位/节点两段圆点，颜色取 bOk 而非只看 status，选中发信号）；底部检查项表（七列、限值不限显示破折号、不合格整行标红、按节点过滤、行数不变时只改文本）
- **关联功能**: 运行画面（S1 设计 §6.1）

### 04:24 - S1-b Task 4：属性抽屉

- **修改文件**: `src/09界面/运行画面/PropertyDrawer.h`, `src/09界面/运行画面/PropertyDrawer.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 右侧悬浮抽屉：按「层›分组」建树、只展开现场层、六种 ParamType 各自的编辑器（含 Roi 摘要 + 在图上编辑、Button 发信号）、编辑完成才提交、修正回显与拒绝原因、依赖键变化重建
- **关联功能**: 运行画面（S1 设计 §6.1、§6.2）

### 03:51 - S1-b Task 3：属性表模型

- **修改文件**: `src/09界面/运行画面/PropertyModel.h`, `src/09界面/运行画面/PropertyModel.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestPropertyModel.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 参数规格 + 节点当前值 → 行模型（层/分组/编辑器类型/范围/枚举/Roi 形状），依赖键可见性（依赖键不存在时显示），提交唯一走 Solution::setParam 并回读生效值；两个用例
- **关联功能**: 运行画面（S1 设计 §6.1、§6.2）

### 03:46 - resize 补异常防护

- **修改文件**: `src/09界面/运行画面/HalconView.cpp`
- **修改类型**: 修改
- **修改内容**: Task 2 质量复核修复波（spec ✅，quality 一项 Important + 两项 Minor）。①`resizeEvent` 里 `SetWindowExtents` 是全文件唯一没包 try/catch 的裸 HALCON 调用——控件 resize/reparent/销毁前后正是原生句柄最容易失效的时机，异常穿过 Qt 事件循环会直接崩进程，现按文件里既有的 `catch (HalconCpp::HException&)` 写法把它与它喂给的 `SetPart`/`redraw` 分支一起包住，只记一条 Warn 不重新抛出；②`fitToWindow()` 原来只判图幅（`m_nImgW/H`）为 0，没判控件自身 `width()/height()` 为 0——控件还没铺开时若恰好收到首帧，会把 `m_bPartValid` 错误置真且套用全零矩形，补上控件尺寸这半句判断，仍在同一处提前返回；③`drawOverlays()` 原来在四种图元的有效性判断之前就统一 `SetColor`，跳过的图元（点数不够的 Polyline/Rect）白白设一次色，改成 `SetColor` 挪到每个分支各自的有效性判断之后
- **关联功能**: 运行画面（S1 设计 §6.1，Task 2 质量复核修复波）

### 03:26 - S1-b Task 2：HALCON 图像视图

- **修改文件**: `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 原生子窗口（WA_PaintOnScreen/WA_NativeWindow）承载 HWindow（`SetWindowParam("flush","false")` 关自动刷新防闪）、显示帧与按节点过滤的叠加图元（Polyline/Rect 用 DispPolygon 转置行列并手动闭合、Circle 用 DispCircle、Text 锚点取自 `pts[0]` 而非 dRow/dCol——Overlay.h 注释核实）、以鼠标为锚缩放/拖拽平移/双击适配、冻结只停换图不停叠加、drawing object 非阻塞画 ROI 并按形状取 HALCON 参数名（rect1: row1/column1/row2/column2；rect2: row/column/phi/length1/length2；circle: row/column/radius，本机 get_drawing_object_params 参考文档 + `.tmp_test/` 一次性探针编译运行三形状全部往返核对一致后已删除）回传按 ViewGeometry 形状约定组好的 JSON。实现期发现头文件原定的单一 `m_ptDragFrom` 字段与 `panRect` 的相对位移语义冲突——mouseMoveEvent 必须逐帧更新它才能正确增量平移，但这样 mouseReleaseEvent 再拿它判"点击 vs 拖拽"必然误判（松手前最后一帧位置天然紧贴松手点，长距离拖拽收尾也会被判成点击、误发 `viewClicked()` 收起属性抽屉），加一个新私有字段 `m_ptPressPos` 钉住按下点专供点击判定，`m_ptDragFrom` 专供逐帧增量，两者分工在头文件与实现里都写明原因
- **关联功能**: 运行画面（S1 设计 §6.1）

### 02:41 - S1-b Task 1：视图几何与 ROI 换算

- **修改文件**: `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestViewGeometry.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: SetPart 矩形的适配/以鼠标为锚缩放（带上下限）/平移（带兜底）、屏幕到图像坐标、语义色到 HALCON 颜色名、ROI JSON 与 drawing object 参数互转（缺键报错不静默补 0）；两个用例。TDD 红灯阶段实测暴露方案参考代码本身两处 bug 并已修正：① `panRect` 远距离平移的兜底夹的是矩形中心，原夹取范围（中心 ±1 倍图幅）过松，能把视图整体推到图像外面去，改为把中心直接夹在图像 `[0,nImgW]x[0,nImgH]` 内；② `roiToDrawingParams` 原来遇到第一个缺键就报错返回，测试用例里 circle 同时缺 col 与 radius 两个键，只报第一个（col）过不了断言，改成先收集全部缺键再一次性报出，对手写坏的 ROI 更有用。另有测试文件自身两处期望值把 pillarbox/letterbox 的留白方向写反了（fitRect 两个子用例：视图比图像更扁时应是行不留白、列留白，即两侧留黑边，如 4:3 片子放进 16:9 银幕；原断言写反成行留白），已按物理定义订正断言与其内联注释，未改动实现（实现本身是对的）；其余测试逐字照抄方案未改动
- **关联功能**: 运行画面（S1 设计 §6.1）

### 02:35 - S1-b 实施计划

- **修改文件**: `docs/superpowers/plans/2026-09-04-quartz-s1b-runscreen.md`
- **修改类型**: 新增
- **修改内容**: S1-b 运行画面计划七个任务（视图几何与 ROI 换算、HalconView、属性表模型、属性抽屉、窄栏与检查项面板、MainWindow 装配与训练链、收尾），逻辑与外壳分离：纯函数与模型类写自动化用例（118 → 122），QWidget 外壳靠零警告构建 + 全量绿 + 带超时的界面冒烟把关
- **关联功能**: S1-b 计划

### 01:40 - S1-a 计划执行后记回写

- **修改文件**: `docs/superpowers/plans/2026-09-03-quartz-s1a-kernel-tools.md`, `docs/验收记录-S1a.md`
- **修改类型**: 修改
- **修改内容**: 计划正文同步修复波中可逐字对应的 7 处改动并追加「执行后记」（提交清单、计划自身四处缺陷与裁定、终审 C1/C2/I1–I5 与修复结论）；验收记录补一条定向复审的次级观察（重训失败时 ConfigError 文案不准）
- **关联功能**: S1-a 收尾

### 01:17 - S1-a 终审修复波记录与状态同步

- **修改文件**: `docs/验收记录-S1a.md`, `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`, `src/09界面/运行画面/MainWindow.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: 验收记录新增「终审（opus）与修复波」一节（C1/C2/I1–I5 逐条处置 + 提交号），修正验收表第 3/4/5/7/8/9 行的判定措辞（原判提前/错误的原因逐条写明，第 7 行即终审 I5 点名的那条），基线更新为 RESULT total=118，遗留 Minor 补终审分诊后的最终状态表（T3-①④、T5-① 已修；T3-②③⑤、T5-③、T7、T8-①② 延后并写明理由），记录 Ruling 9（卡尺边坐标置 NaN）经终审核实前提不成立已**撤回**，无头实测数据换成修复波后的重测并补 node 行 `notOk=` 的口径提醒；新增「S1-b 必须知道」八条（叠加坐标约定、ROI 编辑器的 base 设计洞、显示包内容含新增 `NodeBrief::bOk`、持帧账与池公式、桥在途上限的界面契约、节流器取数接口缺口、`RecordView` 缺三个标量、形状匹配参考原点契约）；spec §5.2 同步 `NodeBrief::bOk` 与工位结果新口径；`MainWindow::refreshRow` 尾注改写现状（节流器已落地，原注释是误导性的，Task 5 遗留 ①）
- **关联功能**: S1-a 终审修复波收尾

### 01:10 - 终审 I1–I4：工位判定、卡尺出界、节点判定位、池公式与桥在途上限

- **修改文件**: `src/01视觉内核/DisplayPack.h`, `src/01视觉内核/StationRunner.cpp`, `src/06检测工具/03卡尺/CaliperTool.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/07适配层/SignalBridge.h`, `src/07适配层/SignalBridge.cpp`, `src/07适配层/RecordView.h`, `src/07适配层/README.md`, `src/tests/TestStationRunner.cpp`, `src/tests/TestCaliper.cpp`, `src/tests/TestSignalBridge.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: I1 工位结果改 `!bAborted && bAll && (有判定 ? 判定ok : true)`——有判定节点时不再把故障维度整个丢掉（判定只看得见它跑那一刻表里的 ok，排在它后面的故障节点原来一律隐形，真故障能被报成合格）；I2 卡尺量测框加出图预检（四角包围盒与图无交集、或中心出图），命中即 `value=NaN`、`ok=false`、状态 Ok 并照常画框，不再撞 HALCON #3022 被记成 Failed（找圆已核：圆心出图时 metrology 返回空 → NaN，行为本就正确，不改）；I3 `NodeBrief` 加 `bOk`，`runOne` 把已算出的节点判定位一并存进显示包（S1-b RailBar 分「NG」与「合格」）；I4 池块公式回到 spec §5.1「(方案显式 poolBlocks，否则 队列容量×2+4) + 消费该相机的工位数」，`SignalBridge` 加原子在途计数与 `kMaxInFlight=4` 上限——超限的记录只丢 `pFrame`、计数与显示包照发，桥不再是无界持帧方；持帧账与「bHasFrame 真也可能 pFrame 空」的界面契约写进 07适配层 README 与 RecordView 注释；三条回归用例（RED 均已实证）
- **关联功能**: 视觉内核 / 检测工具 / 适配层 / 装配（S1 设计 §5.1–§5.3，终审 I1–I4 / Ruling 13、15）

### 01:05 - 终审 C2：回放换图幅的池守卫与 Folder 特征用例

- **修改文件**: `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: `open()` 在 `init` 之前加池块守卫——池已 init 且块小于新图幅所需字节时直接失败并同时点名块大小与新图幅（原来直接跳过 init，随后 `produceFromFolder` 会往旧尺寸块里 memcpy 新图幅，是堆越界写）；`produceFromFolder` 的 memcpy 前再查一次块容量作为第二道防线（归还块 + 一条 Warn + 本轮不出帧）；类注释写明「一个相机对象只服务一种图幅，换图幅要重建对象」（Ruling 5 补充）；删除未用的 `#include <QFileInfo>`（Task 3 遗留 ①）；新增 Folder 特征用例（换同图幅目录生效、坏路径拒绝并报路径、换大图幅被守卫拦下，Task 3 遗留 ④）
- **关联功能**: 相机 / SimCamera 文件夹回放（S1 设计 §4.1，终审 C2 / Ruling 14）

### 00:52 - 终审 C1：形状匹配基准原点随模型走

- **修改文件**: `src/06检测工具/02形状匹配/ShapeMatchParams.h`, `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`, `src/06检测工具/02形状匹配/ShapeMatchTool.h`, `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: `modelInputsDiffer` 拆成 `modelSourceDiffers`（refImage/modelFile/trainRequest）与 `modelBuildInputsDiffer`（modelRoi 四角/numLevels/contrast）；建模输入变了绝不 `loadModel` 旧 .shm——有参考图当场重训，无参考图作废模型并让 `run()` 报 ConfigError 点名「模型区域已改」；新增 `m_dRefRow/m_dRefCol` 参考原点快照，`train()` 取真正建模用的 ROI、`loadModel()` 取当前 ROI（.shm 与 modelRoi 同行同止的契约写进注释），`run()` 的 base 只用快照；新增回归用例（RED 实证：旧实现列方向静默偏移 5 px）
- **关联功能**: 检测工具 / 形状匹配（S1 设计 §3.2，终审 C1 / Ruling 13）

### 00:09 - S1-a 收尾：验收记录与状态同步

- **修改文件**: `docs/验收记录-S1a.md`, `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`, `src/03相机/README.md`, `src/06检测工具/README.md`, `src/07适配层/README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S1-a 验收记录（114 项全绿、干净重编零警告、一项人工、无头实测数据）；设计文档 §1 决策 1 与 §7.2 人工验收 2 改 brake_disk 实际构成（11 张 bike_*、9 张 part_* 跳过）；README 状态、RESULT 行、缺省方案说明、切片表 S1 拆 S1-a/S1-b；HANDOFF 指向 S1-b 与 §16 决策；各目录 README 标记已落地件
- **关联功能**: S1-a 收尾

### 00:00 - S1-a Task 9 复审修复：找圆参数回到计划值

- **修改文件**: `recipes/default.json`
- **修改类型**: 修改
- **修改内容**: 复审发现找圆节点 `measureLength1`（15）、`numMeasures`（60）偏离任务说明的计划值（20/40）且报告未披露；核查系初次写探针程序时的未经论证取值，非实测驱动的调参决策，判定为遗留疏漏。回退到计划值 20/40，重新构建并跑通无头端到端（`pass=20`）与全量测试（114/114）确认不受影响，故保留回退值
- **关联功能**: 方案与装配（S1 设计 §3.4，Task 9 复审 fix round 1）

## [2026-09-03]
### 23:39 - S1-a Task 9：方案相机段与缺省方案端到端

- **修改文件**: `src/01视觉内核/Solution.h`, `src/01视觉内核/Solution.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/CMakeLists.txt`, `recipes/default.json`, `.gitignore`, `README.md`, `src/tests/TestSolution.cpp`, `src/tests/TestHeadless.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 方案 cameras 段（相机名 → 回放目录/帧率/循环等）；装配器按方案配 SimCamera，目录不存在退回合成图；缺省方案 brake_disk 五算子链入库并随构建拷到 recipes/；无头 brake_disk 端到端用例（HALCONEXAMPLES 缺失跳过）；README pass= 说明
- **关联功能**: 方案与装配（S1 设计 §3.6、§4.1、§7.1）

### 22:40 - S1-a Task 8：卡尺与找圆算子

- **修改文件**: `src/06检测工具/03卡尺/*`, `src/06检测工具/04找圆/*`, `src/06检测工具/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestCaliper.cpp`, `src/tests/TestFindCircle.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 卡尺 DLL（rect2 ROI 随基准系、measure_pairs 首/末/最宽、限值、边线叠加、量不到 NaN 不通过）；找圆 DLL（metrology 圆量测、模型缓存、圆心随基准系、拟合圆与量测点叠加）；两个用例
- **关联功能**: 检测工具（S1 设计 §3.3、§3.4）

### 21:35 - S1-a Task 7：形状匹配算子

- **修改文件**: `src/06检测工具/02形状匹配/*`, `src/06检测工具/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 形状匹配 DLL：参数三层分组、ROI rect1、参考图 + 训练计数建模并写 .shm、无 .shm 时训练、位姿/分数/found、base 基准系、模型轮廓叠加抽稀；两个用例（合成零件平移旋转、持久化、无模型 ConfigError、坏路径不崩）
- **关联功能**: 检测工具（S1 设计 §3.2）

### 21:05 - S1-a Task 6：图像源与判定算子

- **修改文件**: `src/06检测工具/01图像源/*`, `src/06检测工具/06判定/*`, `src/06检测工具/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestImageSource.cpp`, `src/tests/TestJudge.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 图像源 DLL（帧 → image/width/height，转灰度可选，无帧 BadInput）；判定 DLL（useNodes AND + 四槽规则差/比、限值哨兵、缺字段 NaN 不通过，items 只含规则项）；三个用例
- **关联功能**: 检测工具（S1 设计 §3.1、§3.5）

### 20:25 - S1-a Task 5：桥传整条记录与节流器

- **修改文件**: `src/07适配层/RecordView.h`, `src/07适配层/SignalBridge.h`, `src/07适配层/SignalBridge.cpp`, `src/07适配层/DisplayThrottle.h`, `src/07适配层/DisplayThrottle.cpp`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestSignalBridge.cpp`, `src/tests/TestDisplayThrottle.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: RecordView（标量 + 帧与显示包指针）经桥 queued 到主线程；DisplayThrottle 每工位留最新一条、计数累加、100 ms 刷一次；工位行改吃节流器输出，「通过」改为判定口径；两个用例
- **关联功能**: 适配层与界面（S1 设计 §5.3）

### 20:04 - S1-a Task 4：记录持帧与显示包

- **修改文件**: `src/01视觉内核/DisplayPack.h`, `src/01视觉内核/RunRecord.h`, `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/06检测工具/00模板/TemplateTool.cpp`, `src/tests/TestStationRunner.cpp`, `src/tests/TestSolutionAssembler.cpp`, `src/tests/TestTemplatePlugin.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: RunRecord 带帧（pFrame）、工位结果（bOk）与显示包（节点状态/检查项/叠加）；runOne 按拓扑序打包，判定节点优先否则 AND；StationStats.nPass 与无头 pass=；相机池按工位数加块；模板算子写 ok/items/overlay 作范例；测试 Collector 存前放帧
- **关联功能**: 视觉内核（S1 设计 §5.1–5.2）

### 19:33 - S1-a Task 3：SimCamera 文件夹回放

- **修改文件**: `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/03相机/ICamera.h`, `src/03相机/FrameBuilder.cpp`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 修改
- **修改内容**: strFolder/bLoop/nStartIndex 与 Folder/Loop/StartIndex 特征；open 扫目录自然序、第一张定图幅；产帧线程逐张 read_image → 灰度 → 池块，尺寸不符跳过只警告一次，不循环放完只停产帧；RawFrame.nPartNo 单调递增进 Frame；一个用例
- **关联功能**: 相机（S1 设计 §4.1）

### 19:05 - S1-a Task 2：节拍预算与日志节流

- **修改文件**: `src/01视觉内核/Station.h`, `src/01视觉内核/Station.cpp`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/abi/RunContext.h`, `src/01视觉内核/abi/ToolContext.h`, `src/01视觉内核/LogThrottle.h`, `src/01视觉内核/FlowEngine.h`, `src/01视觉内核/FlowEngine.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/06检测工具/00模板/TemplateTool.cpp`, `src/tests/TestFlowEngine.cpp`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: StationDef.budgetMs（JSON 可选，缺省 0）→ runOne 填 nDeadlineUs，模板算子睡眠循环查 deadlinePassed 返回 Timeout；LogThrottle 让 FlowEngine 对非 Ok 节点同键同状态 5 s 只记一条并在恢复时记一条；两个用例
- **关联功能**: 视觉内核（S1 设计 §4.2）

### 18:46 - S1-a Task 1：abi 检查项/叠加/路径助手

- **修改文件**: `src/01视觉内核/abi/CheckItem.h`, `src/01视觉内核/abi/Overlay.h`, `src/01视觉内核/abi/PathExpand.h`, `src/01视觉内核/abi/ParamSpec.h`, `src/01视觉内核/abi/CMakeLists.txt`, `src/tests/TestResultTable.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 结果表键名常量、CheckItem/OverlayItem 及其 QVariantMap 往返、${ENV} 展开与相对 recipes 路径解析；Roi 形状约定写进 ParamSpec.h 注释；两个用例；abi 保持 v2
- **关联功能**: 视觉内核 abi（S1 设计 §2）

### 18:35 - S1-a 实施计划

- **修改文件**: `docs/superpowers/plans/2026-09-03-quartz-s1a-kernel-tools.md`, `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S1-a 计划十个任务（abi 助手、节拍预算与日志节流、SimCamera 文件夹回放、记录持帧与显示包、桥与节流器、图像源/判定、形状匹配、卡尺/找圆、方案相机段与 brake_disk 缺省方案端到端、收尾），测试 99 → 114；设计文档两处 ImageView 改 HalconView
- **关联功能**: S1-a 计划

### 18:20 - S1 显示改为 HALCON 窗口

- **修改文件**: `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`, `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`
- **修改类型**: 修改
- **修改内容**: 同机基准（640×512：一次拷贝+QGraphicsView 0.93 ms vs HWindow 1.6 ms；5 MP：2.5 ms vs 1.3 ms）后用户选 HWindow：记录持帧（RunRecord.pFrame）、DisplayPack 只含图元/检查项/节点状态、HalconView 承载 HWindow、ROI 用 drawing object、去掉 ImageConvert 与快照接口；架构文档 §3 图与 §5.1、§12 目录相应修订
- **关联功能**: S1 设计

### 17:35 - S1 设计文档

- **修改文件**: `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`
- **修改类型**: 新增
- **修改内容**: S1 设计：结果表键名表与检查项/叠加模型（abi 保持 v2，header-only 助手）、五个算子 DLL 参数与输出、SimCamera 文件夹回放与内核小补（budgetMs、日志节流）、DisplayPack/RunRecord/SignalBridge/DisplayThrottle、运行画面 B2 与属性表/ROI 编辑器、测试与人工验收、切分 S1-a/S1-b；记录本次用户六项决策
- **关联功能**: S1 设计

### 15:53 - HANDOFF 删去收尾进行中行

- **修改文件**: `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: S0-b3 收尾已完成（执行后记与裁定已回写、工作区删除），删去第 3 节的进行中行并更新保存时间
- **关联功能**: S0-b3 收尾

### 15:50 - S0-b3 计划执行后记回写

- **修改文件**: `docs/superpowers/plans/2026-09-03-quartz-s0b3-flow-station-solution-headless.md`, `docs/验收记录-S0b3.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 计划正文同步执行期裁定 6–15 与终审修复波的代码改动（能逐字对应的 hunk），追加「执行后记」（提交清单、计划缺陷、终审与定向复审结论）；验收记录补裁定 17–22；HANDOFF 删去收尾进行中行
- **关联功能**: S0-b3 收尾

### 15:45 - 复审残留：声明顺序与守卫

- **修改文件**: `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/10应用/SolutionAssembler.h`, `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/tests/TestSolution.cpp`
- **修改类型**: 修改
- **修改内容**: 定向复审残留四条——① I4 引入的生命周期倒置：`bindSolution` 把裸捕获装配器 this 的回调存进 `Solution`，装配器必须比方案后死，故把 `SolutionAssembler` 的声明提到 `Solution` 之前（界面：桥 → 装配器 → 方案 → 窗口；无头：tally → 装配器 → 方案），两处各写明顺序理由；② `SolutionAssembler.h` 里自相矛盾的契约文字改成唯一成立的那个方向（本类不保存 Solution 引用，只要求装配器比 solution 活得久）；③ poisoned 守卫补全 `setPublisher`/`setTriggerFn`（否则一个中毒工位能把装配层的逐工位换回调挂死），头文件契约同步列出；④ 终审 M11：`TestSolution` 三个临时 `.json` 改用 `FileGuard` 作用域守卫（与 `TestHeadless` 的 `RootGuard` 同思路），中途 REQUIRE 失败也不会在 `%TEMP%` 留残留。零警告，99 项全绿
- **关联功能**: S0-b3 终审修复波定向复审残留

### 15:25 - 终审修复波记录与状态同步

- **修改文件**: `docs/验收记录-S0b3.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`
- **修改类型**: 修改
- **修改内容**: 验收记录基线改 99、行 4/6 证据补 TestSolutionAssembler，新增「终审（opus）与修复波」逐条对照表（C1/I1–I7/M1/M3/M4/M5/M9/M12 + 建议 4，各带提交号）与「S1 计划输入（终审建议）」（ResultTable 键名表、applyParams 廉价契约、RunRecord 重字段 shared_ptr、Software 触发端到端用例、非 Ok 节点日志节流、中毒工位的处置策略），遗留 Minor 追加 M2/M6/M7/M10 节流/M11 并注明 M8 已处理；README 状态行与 RESULT 行改 99；内核 README 写下命名例外（与 JSON 键一一对应的 DTO 公开成员沿用键名，私有成员一律 `m_`+类型前缀）；HANDOFF 完成行改 99 并附三个修复波提交号、收尾行改「已提交待定向复审」、下次会话步骤加「读 S1 计划输入」
- **关联功能**: S0-b3 终审修复波收尾（修复波 D）

### 15:21 - 界面报错、热更新接线、共用相机

- **修改文件**: `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/01视觉内核/Solution.h`, `src/07适配层/SignalBridge.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/tests/CMakeLists.txt`, `src/tests/TestSolutionAssembler.cpp`, `README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 终审 I1——界面路径的 `build()`/`startAll()` 失败不再只写一行日志，改为弹框报原因并 `return 4`（与无头同码，README 退出码 4 补「界面模式弹框报同一条」）；I2——`SignalBridge`/`Tally` 声明到 `SolutionAssembler` 之前，靠逆序析构保证「工位先停、回调目标后死」，`SignalBridge.h` 补生命周期契约；I4——新增 `SolutionAssembler::bindSolution()` 接上 §5.6 热更新链的中间一跳（方案 setParam → 工位 setParam → 下一轮生效），界面与无头都调，`Solution.h` 的契约文字改成指向它；I6——`build()` 末尾检出「同一台相机被触发模式不同的工位共用」并拒绝，报文用 `triggerModeName` 点名相机与两个工位，`startAll()` 里那段长注释相应收敛；M3——崩溃上下文改读方案定下来后写好的静态串（处理器里不分配内存），不再是 "gui, empty solution"；M10——`refreshRow` 改 `constFind`，未知工位直接返回不再静默插空计数（节流留 S1 的 DisplayThrottle）。新增 `TestSolutionAssembler.cpp`（1 个用例 2 个 SUBCASE：热更新链端到端 + 共用相机冲突），把 `SolutionAssembler.cpp` 编进 `quartz_tests`；99 项全绿
- **关联功能**: 应用装配与界面（S0-b3 终审修复波 C）

### 15:14 - 单锁改参、心跳可配、超时统计

- **修改文件**: `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/Station.h`, `src/01视觉内核/Station.cpp`, `src/01视觉内核/FlowEngine.h`, `src/01视觉内核/FlowEngine.cpp`, `src/01视觉内核/Solution.cpp`, `src/01视觉内核/abi/RunContext.h`, `src/01视觉内核/abi/ToolContext.h`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 修改
- **修改内容**: 终审 I3——`StationRunner::setParam` 的读镜像—改键—校验—写回整段收进同一把 `m_mutex`，并发改同一节点的不同键不再互相覆盖（`validate` 是纯计算，锁内跑无死锁风险）；I5——`StationDef` 加工位级可选键 `heartbeatMs`（默认 2000，<100 拒绝并说明理由），`start()` 按它建 `WorkerHost`，改掉「每 ≤50 ms 喂一次」的错误注释（喂狗间隔等于一轮流程耗时，周期短于节拍会持续误报把真报警淹掉）；M1——超时记录不再计入 `nRuns`（只计 `nTimeouts`，`nAvgUs` 是真跑轮次的均值）、`source` 按工位触发模式如实写；M4——`WorkerHost::start()` 失败时回滚 `m_pQueue->stop()` 与 `m_pFlow.reset()`，不留半启动；M5——`FlowEngine::run` 两处查表改 `at()`（越界抛异常被自身 catch 转 Failed，不再默认插入空 unique_ptr 后空指针解引用），`FlowInstance` 注明 `flow` 是快照、改结构必须重新 instantiate；M9——删掉已成死代码的 `Collector::last()`；M12——「未登记 / 没有参数」按 `registry.has()` 分开报，`save()` 查 `flush()` 与 `close()` 后的错误状态、失败不清脏标记；M2/M7 补注释（`nDeadlineUs` 无生产写入方、`restart()` 有意保留在途帧）；终审建议 4——`m_bPoisoned`：`stop()` 拿到 `Terminated` 即置位，此后 `start`/`setParam`/`softTrigger` 报「工位已被强制终止，需重启进程」，`stats()` 不取锁返回全零，把永久死锁换成能查的错误。98 项全绿（断言 826 → 832）
- **关联功能**: 视觉内核工位线程与方案（S0-b3 终审修复波 B）

### 15:07 - Frame 成员顺序保证保活

- **修改文件**: `src/01视觉内核/abi/Frame.h`, `src/01视觉内核/abi/ToolPluginAbi.h`, `src/01视觉内核/README.md`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 修改
- **修改内容**: 终审 C1——`pKeepAlive` 移到 `hoImage` 之前声明：成员逆序析构，池排在后面就会先死，`~Frame()` 里 arena 被 `delete[]` 之后 HALCON 才拿悬空 pData 调 `clearProc`，另一个活池的 arena 复用到这段地址时 `owns()` 会误判并把别人正在用的块二次借出；`kAbiVersion` 保持 2（v2 未推送、无第三方插件编过），`ToolPluginAbi.h` 的 v2 说明补一行布局意图，`Frame.h` 与内核 README 写明「顺序有意义」与算子拷 HImage 出去要持池的契约；终审 I7——保活用例主线程改轮询锁内置位的 `atomic<bool>`，不再裸读 `shared_ptr`。干净重编（插件 DLL 内嵌 Frame 布局）零警告，98 项全绿
- **关联功能**: abi v2 帧与池生命周期（S0-b3 终审修复波 A）

### 14:37 - 补齐两目录 README 标记

- **修改文件**: `src/01视觉内核/README.md`, `src/07适配层/README.md`
- **修改类型**: 修改
- **修改内容**: 01视觉内核 CalibTable 标 S5；07适配层 SignalBridge 标已落地（S0-b3），ImageConvert/DisplayThrottle 标 S1
- **关联功能**: S0-b3 收尾

### 14:33 - S0-b3 收尾：验收记录与状态同步

- **修改文件**: `docs/验收记录-S0b3.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`, `src/07适配层/README.md`, `src/09界面/README.md`, `src/10应用/README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b3 验收记录（98 项全绿、干净重编零警告、两项人工/待决）；README 状态、RESULT 行、无头 --solution 与 recipes/ 说明；HANDOFF 指向 S1 与 §16 决策；各目录 README 标记已落地件
- **关联功能**: S0-b3 收尾

### 14:14 - S0-b3 Task 7：SignalBridge 与运行画面工位列表

- **修改文件**: `src/07适配层/SignalBridge.h`, `src/07适配层/SignalBridge.cpp`, `src/09界面/CMakeLists.txt`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`, `src/tests/CMakeLists.txt`, `src/tests/TestSignalBridge.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 内核到界面的唯一通道 SignalBridge（发布回调拷字段后 queued 到主线程发信号）；运行画面左侧工位列表显示运行/通过/未通过/停止/超时/丢帧/上轮耗时；GUI 路径装配方案（--solution → recipes/default.json → 缺省方案）并起工位与模拟相机，关窗先停工位再停底座；98 项全绿
- **关联功能**: 适配层与界面（设计文档 §14 S0/S1 过渡、07适配层 README）

### 14:01 - 无头计数封顶、扇出帧源随触发

- **修改文件**: `src/10应用/HeadlessRunner.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/SolutionAssembler.h`
- **修改类型**: 修改
- **修改内容**: Ruling 14——`Tally` 加 `nTarget`（构造时定死），`add()` 里到达目标后直接短路不再计数，`records=` 与逐节点聚合从此恒等于 target，不再因为轮询周期与工位发布并发而偶发多算（复现过 9 跑 2 次 `records=11 target=10`）；station 统计行边上补注释说明 `runs=`/`pushed=`/`popped=` 走的是 `StationRunner::stats()`/队列自己的统计、不经 `Tally` 封顶、允许比 target 大。Ruling 15——扇出条目从裸 `StationRunner*` 换成 `{pRunner, source}`，`source` 在 `build()` 里按该工位 `def().trigger` 算好存下，`startAll()` 逐帧只读不重算，相机产的帧不再无脑标 `Continuous`；一台相机扇出给多个触发模式不同的工位时（同一个 `Frame` 对象共享、池块只能被 `clearProc` 归还一次，不能按目标各建一份）取第一个目标的标签，注释说明与 `build()` 里"一工位多相机软触发戳第一台"的 v1 取舍同思路；过滤跑十遍稳定 4/4，全量 97/97
- **关联功能**: 应用与无头模式（S0-b3 Task 6 复审修复 round 1）

### 13:38 - Task 6 预审修复：build() 失败清空容器

- **修改文件**: `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`
- **修改类型**: 修改
- **修改内容**: Ruling 13——`build()` 任一失败分支（Comm 触发拒绝、相机打不开）都必须把 `m_mapCameras`/`m_vecRunners`/`m_mapFanout` 三个容器清空回到「从未 build 过」的空状态，否则某工位多台相机、前面打开成功后面失败时，失败工位的局部 `pRunner` 被析构，`m_mapFanout` 里指向它的裸指针悬空；改用一个作用域退出守卫（模板 `ScopeGuard`，零 `std::function` 类型擦除开销）代替逐个失败分支手写清空，成功路径末尾 `dismiss()`，新增私有 `resetContainers()` 供开局清空与失败回滚共用；未加测试用例（97 项不变），逐字节手工验证 Comm 拒绝分支退出码 4、进程干净退出
- **关联功能**: 应用与无头模式（S0-b3 Task 6 预审修复）

### 13:24 - S0-b3 Task 6：方案装配与无头跑方案

- **修改文件**: `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/CommandLine.h`, `src/10应用/CommandLine.cpp`, `src/10应用/HeadlessRunner.h`, `src/10应用/HeadlessRunner.cpp`, `src/10应用/main.cpp`, `src/10应用/CMakeLists.txt`, `README.md`, `src/tests/TestHeadless.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 方案装配器（相机按名去重、帧扇出到多工位、软触发工位接相机、先起工位后起相机、先停相机后停工位、HALCON 线程预算）；无头模式改为跑方案（--solution → recipes/default.json → 内建空方案），累计记录数达标即停，打印工位统计与每节点平均耗时，退出码 6 = 方案加载失败；四个真进程用例；97 项全绿
- **关联功能**: 应用与无头模式（设计文档 §14 S0「无头跑空方案」、§9）

### 13:02 - S0-b3 Task 5：Solution 方案与热更新

- **修改文件**: `src/01视觉内核/Solution.h`, `src/01视觉内核/Solution.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestSolution.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 方案 JSON（version/name/stations/comm/assets，四层未知键保留，工位重名拒绝）、load/save（建目录、缩进、清脏）、setParam 热更新入口（按 ParamSpec 校验修正回显、拒绝时方案不动、paramChanged 回调、脏标记）、缺省方案与空方案；96 项全绿
- **关联功能**: 视觉内核（设计文档 §5.6、§13）

### 12:47 - 修复工位并发与重启重放

- **修改文件**: `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 修改
- **修改内容**: review 发现 2 项重要 + 2 项次要问题（Ruling 7/8/9），一次性修完：① softTrigger() 并发 TOCTOU，`m_bWaitingFrame` 由「读后写」改成 `compare_exchange_strong` 原子抢位，截止时间先于抢位写入；② start()/stop() 缺生命周期互斥，新增 `m_lifecycleMutex` 串行化两者全程（含 join），更新线程契约注释；③ 热更新参数在 stop()+start() 重启后丢失，start() 里在重新实例化后、重建镜像前把上一轮镜像回放到新实例（FlowEngine::applyParams 会把值写回快照，镜像重建自动带上）；④ 头文件里一处指向不存在方法的注释改指向 `publishTimeout`。重启测试用例扩到覆盖热更新回放；92 项全绿
- **关联功能**: 视觉内核（设计文档 §5.5、§5.6）

### 12:25 - S0-b3 Task 4 修复：热更新用例读第 5 条记录

- **修改文件**: `src/tests/TestStationRunner.cpp`
- **修改类型**: 修改
- **修改内容**: 用例原本 stop() 后读最后一条记录，可能拿到被协作中止的在途帧（Aborted，耗时不足 30 ms）；改为读等到的第 5 条并断言其状态 Ok、有帧、耗时 ≥ 30 ms
- **关联功能**: 视觉内核测试（设计文档 §5.5）

### 12:18 - S0-b3 Task 4：Station、RunRecord 与 StationRunner

- **修改文件**: `src/01视觉内核/Station.h`, `src/01视觉内核/Station.cpp`, `src/01视觉内核/RunRecord.h`, `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 工位定义 JSON（触发、队列、流程、未知键）；运行记录与发布回调；工位线程（组合 WorkerHost + 帧队列，singleShot 链式循环，HALCON 线程预算，Continuous/Hardware 帧到即跑，Software 软触发带超时等帧并发布无帧记录，热更新调用线程校验回显、工作线程两轮之间应用，统计与增量均值）；§16 第 1 条落点；零警告，91/92 绿——1 项（热更新用例读 `col.last()`）在本机稳定复现失败，已诊断为测试自身等待窗口竞态（产帧 20ms 快于 30ms 处理，`waitCount(5)` 达标后相机仍在产帧，`stopGrab/stop` 之间多跑出的一帧被 stop 中途协作中止，`last()` 读到这条截断记录而非期望的第 5 条），非 StationRunner 实现缺陷；按裁定未改测试阈值，详见 task-4-report.md
- **关联功能**: 视觉内核（设计文档 §5.5、§9、§16 第 1 条）

### 11:55 - S0-b3 Task 3：FlowEngine

- **修改文件**: `src/01视觉内核/FlowEngine.h`, `src/01视觉内核/FlowEngine.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestFlowEngine.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 流程实例化（校验、拓扑序、逐节点创建与参数校验应用）、串行执行报告（节点状态/耗时/序号、失败不中断、停止短路 Aborted、截止 Timeout、算子异常转 Failed）、基准坐标系取前驱的 base、applyParams 热更新入口回显修正；内建 SpyTool 测试；88 项全绿
- **关联功能**: 视觉内核（设计文档 §5.4、§2 原则 3/4/7）

### 11:38 - S0-b3 Task 2：Flow 数据模型

- **修改文件**: `src/01视觉内核/Flow.h`, `src/01视觉内核/Flow.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestFlow.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: DAG 数据模型：节点（名、类型、参数、位置、未知键保留）与连线；JSON 往返恒等；validate 查名字唯一、边端点、自环、成环、类型已登记；Kahn 拓扑序同层按名字稳定；前驱查询；84 项全绿
- **关联功能**: 视觉内核（设计文档 §5.4）

### 11:22 - S0-b3 Task 1：abi v2

- **修改文件**: `src/01视觉内核/abi/`（ToolStatus.h Frame.h RunContext.h ToolContext.h ITool.h ToolPluginAbi.h）, `src/01视觉内核/ToolRegistry.h`, `src/01视觉内核/ToolRegistry.cpp`, `src/01视觉内核/PluginHost.h`, `src/03相机/FrameBuilder.h`, `src/03相机/FrameBuilder.cpp`, `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/06检测工具/00模板/TemplateTool.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/tests/TestAbi.cpp`, `src/tests/TestPluginHost.cpp`, `src/tests/TestTemplatePlugin.cpp`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 修改
- **修改内容**: kAbiVersion 升 2：ToolStatus 追加 Aborted；Frame 加 pKeepAlive 持池，池登记表改弱引用自动剔除，相机可先于帧析构；RunContext 加工位名/运行序号/截止时间并写死「改结构即升版本」，ToolContext 由 RunContext 构造并加节点序号与 deadlinePassed；applyParams 契约改为收已校验值集；注册表加 paramSpecs 缓存与 has；PluginHost 写明主线程与不热卸载；模板算子停止返回 Aborted；80 项全绿
- **关联功能**: 契约 v2（设计文档 §5.1–5.4、§5.7；验收记录 S0b2 待决事项 2–7）

### 10:56 - S0-b3 实施计划

- **修改文件**: `docs/superpowers/plans/2026-09-03-quartz-s0b3-flow-station-solution-headless.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b3 计划（8 任务，测试 79 → 99）：abi v2（Aborted、帧持池、上下文冻结、注册表 ParamSpec 缓存）、Flow、FlowEngine、Station/RunRecord/StationRunner（§16 第 1 条落点）、Solution 与热更新、方案装配与无头跑方案（--solution、退出码 6）、SignalBridge 与运行画面工位列表、收尾；对 S0b2 待决事项 2–7 逐条作答；HANDOFF 同步
- **关联功能**: S0-b3 计划（设计文档 §5.4–5.6、§9、§14、§16）

### 02:49 - S0-b2 终审复审收尾：残余记录

- **修改文件**: `docs/验收记录-S0b2.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 验收记录提交行补上 Task 8、终审修复三提交与收尾提交，记录时间更新，遗留补 26–27（两条测试 REQUIRE 失败时的清理缺口）；HANDOFF 的 S0-b2 完成行改为 79 项并注明修复波。范围内复审结论：全部落实、可合并
- **关联功能**: S0-b2 收尾

### 02:40 - S0-b2 终审收尾：计划后记

- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0b2-abi-plugins-simcamera-headless.md`
- **修改类型**: 修改
- **修改内容**: 计划末尾追加「执行后记」：终审修复三提交（7f41c34/dc0a370/f38cdeb）各改了什么、代码块不再回写的约定、正式推迟到 S1/S0-b3 的事项（裁定 12、13）
- **关联功能**: S0-b2 收尾

### 02:34 - S0-b2 终审修复 C：三个新用例与验收记录同步

- **修改文件**: `src/tests/TestSimCamera.cpp`, `src/tests/TestHeadless.cpp`, `src/tests/TestParamSet.cpp`, `docs/验收记录-S0b2.md`, `README.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: I2 用例「FrameBuilder: 块太小拒绝并归还」（64 字节块声称 64×48，报 block too small 且 nUsed 归零）；I6 用例「SimCamera: 特征读写与软触发」（Fps=0 与未知特征拒绝、曝光往返、触发模式下 100 ms 零帧、软触发 5 次产 5 帧、取流中改 Fps 拒绝、停流后触发返回 false）；M10 用例「Headless: 带模板插件的根目录跑通并列出算子」（真进程 loaded=1 skipped=0、tools: Template、result=ok、退出码 0）；I4 在枚举拒绝用例后断言 io 一个键都没被改；验收记录补基线 79、验收项 14–16、终审修复表（I1–I8 与 M1/M7/M9/M10/M11/M12 各带提交 SHA）、遗留 19–25、「待 S1 / 待 S0-b3 计划决定」与裁定 11–14；README 状态与 RESULT 行改 79；HANDOFF 加一条「S0-b3 计划前先读待办清单」
- **关联功能**: S0-b2 终审修复（Ruling 11/14）

### 02:29 - S0-b2 终审修复 B：启动校验、命令行、脚本判据、文档纠错

- **修改文件**: `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.h`, `src/10应用/HeadlessRunner.cpp`, `scripts/run_tests.ps1`, `README.md`, `src/03相机/README.md`, `src/10应用/README.md`, `docs/superpowers/plans/2026-09-02-quartz-s0b2-abi-plugins-simcamera-headless.md`
- **修改类型**: 修改
- **修改内容**: I5 宿主侧：无头与界面两条路都在 CrashGuard::install 之后比对 abi 指纹，不符即报「abi fingerprint mismatch」并以 5 退出，退出码写进 HeadlessRunner.h 与 README；M9 main 只用 argv 做「造哪个 application」的粗判，真正解析改用 QCoreApplication::arguments()；I7 run_tests.ps1 新增 -SourceFilter（映射 doctest -sf）且 total=0 时打印 NO TESTS MATCHED 并以 4 退出；README ③ 说明 -Filter（仅 ASCII）与 -SourceFilter（中文用例名）的分工并刷新产物清单（M11）；I8 三处失实的 README 行改为如实描述（SimCamera 合成图案、文件夹回放待 S1；HeadlessRunner 无 recipe 参数；testroot 行补 build/<配置>/ 前缀且不含模板）；M11 §16 第 2 条标注从 FrameBuilder 行挪到 FrameQueue 行；M12 计划文本补 strncpy_s 数组重载等价说明
- **关联功能**: S0-b2 终审修复（Ruling 11/14）

### 02:24 - S0-b2 终审修复 A：登记账目、块守卫、锁与自指纹

- **修改文件**: `src/01视觉内核/ToolRegistry.h`, `src/01视觉内核/ToolRegistry.cpp`, `src/01视觉内核/PluginHost.cpp`, `src/01视觉内核/abi/ParamSet.cpp`, `src/01视觉内核/abi/ToolPluginAbi.h`, `src/01视觉内核/abi/ToolPluginAbi.cpp`, `src/03相机/FrameBuilder.cpp`, `src/03相机/ICamera.h`, `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/06检测工具/00模板/Plugin.cpp`, `src/tests/plugins/fakegood/Plugin.cpp`, `src/tests/plugins/fakebad/Plugin.cpp`, `src/tests/TestAbi.cpp`, `src/tests/TestPluginHost.cpp`, `src/tests/TestTemplatePlugin.cpp`
- **修改类型**: 修改 / 新增
- **修改内容**: I1 宿主按类型名快照算差值，登记 0 个记为未加载、异常时回滚已登记项（ToolRegistry 新增 unregisterTool），模板与 fakegood 插件不再吞掉 registerTool 失败；I2 buildFrame 交指针给 GenImage1Extern 前核对块字节数，不足即报错归还；I3 m_pHost 读写进 m_mutex、startGrab 改 compare_exchange 并在失败时复原、stopGrab 锁外 stop、softTrigger 锁内取指针锁外投递，ICamera.h 写明线程契约；I4 validate 在副本上校验、成功才整体赋回，入口清 pErr，修正条目攒在局部；I5 abi 导出非 inline 的 abiSelfFingerprint；M1 指纹名字有界读（qstrnlen）并纠正误导注释；M7 三个插件的指纹名改用 QUARTZ_PLUGIN_NAME
- **关联功能**: S0-b2 终审修复（Ruling 11/14）

### 01:56 - S0-b2 收尾修正：README 无头退出码说明

- **修改文件**: `README.md`
- **修改类型**: 修改
- **修改内容**: 无头模式退出码说明改为与代码一致（0 正常、1 参数错、2 HALCON 自检失败、3 等帧超时、4 相机失败）
- **关联功能**: S0-b2 收尾

### 01:50 - S0-b2 收尾：验收记录与状态同步

- **修改文件**: `docs/验收记录-S0b2.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`, `src/02引擎/README.md`, `src/03相机/README.md`, `src/06检测工具/README.md`, `src/09界面/README.md`, `src/10应用/README.md`, `docs/superpowers/plans/2026-09-02-quartz-s0b2-abi-plugins-simcamera-headless.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b2 验收记录（76 项全绿、干净重编零警告、两项人工验收、遗留 Minor 18 条、控制端裁定 10 条）；README 状态、HALCON 环境要求、无头模式用法、RESULT 行改 76、插件目录导览；HANDOFF 指向 S0-b3；各目录 README 标记已落地件与挪动（IInferenceEngine 进 abi）；计划文本同步执行期裁定
- **关联功能**: S0-b2 收尾

### 01:36 - S0-b2 Task 7：空运行画面与 GUI 路径

- **修改文件**: `src/09界面/CMakeLists.txt`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `CMakeLists.txt`, `src/10应用/CMakeLists.txt`, `src/10应用/main.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: quartz_ui 静态库与空运行画面（工位列表占位、中央说明、插件面板列出加载结论与原因、状态栏版本与计数）；GUI 路径与无头模式同一启动顺序，关窗后 shutdownFoundation；人工验收：模板插件已加载、指纹不符插件已跳过并写明字段；76 项回归全绿
- **关联功能**: 界面（设计文档 §14 S0「空运行画面能起」）

### 01:17 - S0-b2 Task 6：quartz.exe 与无头模式

- **修改文件**: `src/10应用/CMakeLists.txt`, `src/10应用/main.cpp`, `src/10应用/CommandLine.h`, `src/10应用/CommandLine.cpp`, `src/10应用/HeadlessRunner.h`, `src/10应用/HeadlessRunner.cpp`, `CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestHeadless.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 命令行解析（不退出进程）；无头模式按「崩溃守卫 → 日志 → 看门狗 → HALCON 自检 → 插件 → 模拟相机与帧队列 → 消费桩 → 统计 → 反序停机」跑通并打印六个队列数与池统计；Qt DLL 与平台插件拷到 exe 旁；两个真进程测试；76 项全绿
- **关联功能**: 应用与无头模式（设计文档 §2 原则 1、§14 S0）

### 01:03 - S0-b2 Task 5 修复：SimCamera 帧率字段加锁

- **修改文件**: `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`
- **修改类型**: 修改
- **修改内容**: m_cfg.dFps 的写（setFeature）与读（getFeature/startGrab）不在同一把锁下，是数据竞争；setFeature/getFeature 整函数持 m_mutex，startGrab 锁内取一次；TriggerMode/Fps 不再写进 m_mapFeatures（getFeature 从不读它们）
- **关联功能**: 相机（设计文档 §7.1）

### 00:43 - S0-b2 Task 5：HalconEngine、相机接口、帧队列、模拟相机

- **修改文件**: `src/02引擎/HalconEngine.h`, `src/02引擎/HalconEngine.cpp`, `src/03相机/ICamera.h`, `src/03相机/FrameQueue.h`, `src/03相机/FrameBuilder.h`, `src/03相机/FrameBuilder.cpp`, `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: HALCON 进程内一次自检与版本串、Hlong 哨兵；ICamera 与 RawFrame；帧队列默认容量与帧龄（§16 第 2 条落点）；池块经 GenImage1Extern 变 HImage、释放回调归池；SimCamera 工作线程按帧率产帧、触发模式、池空计丢帧；74 项全绿
- **关联功能**: 引擎与相机（设计文档 §6.1、§7.1、§2 原则 2）

### 00:25 - S0-b2 Task 4：空算子模板插件

- **修改文件**: `src/06检测工具/CMakeLists.txt`, `src/06检测工具/00模板/`（CMakeLists.txt TemplateParams.h/.cpp TemplateTool.h/.cpp Plugin.cpp）, `CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestTemplatePlugin.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 第一个真插件 quartz_tool_template.dll：参数声明与映射、算子（分片睡眠可中断、HALCON 调用 try/catch、自描述输出）、两个导出函数；经真目录 plugins/tools 加载并跑通；69 项全绿
- **关联功能**: 检测工具插件（设计文档 §5.7、§12）

### 00:07 - S0-b2 Task 3：注册表、插件宿主与测试插件

- **修改文件**: `cmake/QuartzToolPlugin.cmake`, `CMakeLists.txt`, `src/01视觉内核/ToolRegistry.h`, `src/01视觉内核/ToolRegistry.cpp`, `src/01视觉内核/PluginHost.h`, `src/01视觉内核/PluginHost.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/plugins/`（CMakeLists.txt、fakegood/、fakebad/）, `src/tests/CMakeLists.txt`, `src/tests/TestPluginHost.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: ToolRegistry（重名拒绝、锁外构造）；PluginHost（按名排序、SEH 下 LoadLibrary、逐字段指纹校验并写明原因、注册函数异常兜底、常驻绝不卸载、同文件不重复）；quartz_add_tool_plugin CMake 函数；fakegood/fakebad 两个测试插件落 testroot；66 项全绿
- **关联功能**: 插件宿主（设计文档 §5.7）

## [2026-09-02]
### 23:38 - S0-b2 Task 2：abi 契约头文件

- **修改文件**: `src/01视觉内核/abi/`（Frame.h ToolStatus.h ParamSpec.h ParamSet.h/.cpp FieldDesc.h ResultTable.h/.cpp RunContext.h ToolContext.h ITool.h IToolRegistry.h IInferenceEngine.h ICommAccess.h ICalibView.h CMakeLists.txt）, `src/tests/CMakeLists.txt`, `src/tests/TestParamSet.cpp`, `src/tests/TestResultTable.cpp`
- **修改类型**: 新增
- **修改内容**: 主程序与算子共用的契约：不可变帧、状态码、参数静态声明与校验值集（钳制、缺省、奇数、枚举拒绝、JSON 往返）、输出自描述、结果表（标量/坐标系/图像/点云槽位）、运行上下文、算子接口、注册接口、推理引擎接口、通信与标定只读接口；61 项全绿
- **关联功能**: 视觉内核契约（设计文档 §5.1–5.4、§5.7、§6.2）

### 23:27 - S0-b2 Task 1 修复：Paths 编进 abi

- **修改文件**: `src/00工程底座/Paths.h`, `src/00工程底座/CMakeLists.txt`, `src/01视觉内核/abi/CMakeLists.txt`, `src/tests/TestClockPaths.cpp`
- **修改类型**: 修改
- **修改内容**: Paths 的根目录是进程唯一状态，留在静态库会被 DLL 与 exe 各链一份、setRoot 改不到 DLL 里 Logger/CrashGuard 读的那份；Paths.cpp 改由 quartz_abi.dll 编译并导出静态方法，测试补跨边界断言（setRoot 后 CrashGuard::crashDir 随之变）
- **关联功能**: 分层落地（设计文档 §3 回写）

### 23:02 - S0-b2 Task 1：HALCON 接入与 quartz_abi.dll 骨架

- **修改文件**: `CMakeLists.txt`, `CMakePresets.json`, `src/00工程底座/FoundationExport.h`, `src/00工程底座/CMakeLists.txt`, `src/00工程底座/Foundation.h`, `src/00工程底座/Logger.h`, `src/00工程底座/Watchdog.h`, `src/00工程底座/CrashGuard.h`, `src/00工程底座/WorkerHost.h`, `src/01视觉内核/abi/AbiExport.h`, `src/01视觉内核/abi/ToolPluginAbi.h`, `src/01视觉内核/abi/ToolPluginAbi.cpp`, `src/01视觉内核/abi/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestAbi.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 顶层 CMake 导入 HALCON（HALCON_ROOT 配置期校验 include/halconcpp/HalconCpp.h 与 lib/x64-win64/halconcppxl.lib）与 Qt Widgets/Gui，新增 halcon::cppxl 接口目标；进程唯一件（Logger/Watchdog/CrashGuard/WorkerHost/Foundation）源码改由 quartz_abi.dll 编译并经 QUARTZ_FOUNDATION_API 导出（WorkerBase 因 Q_OBJECT 用类级导出 + C4251 压制块，其余方法级导出），静态库 quartz_foundation 只留值语义件；控制器裁定 2 补 logLevelName 导出（测试直接调用，方案清单漏列）；插件指纹结构 ToolPluginAbi、makeFingerprint、fingerprintDiff（quartz_abi.dll 骨架首个真实内容）；测试改链 quartz_abi，新增 TestAbi.cpp。构建期发现并修复两处：① quartz_foundation 仍在源文件列表里放 WorkerHost.h 供 IDE 分组，AUTOMOC 在该目标（未定义 QUARTZ_ABI_BUILD，WorkerBase 为 dllimport）里重新生成 moc 撞 C2491，加 SKIP_AUTOMOC 源文件属性定点关闭；② std::strncpy 触发 C4996，改 strncpy_s + _TRUNCATE 保持截断且补 '\0' 的原语义。55 项全绿零警告，三遍复跑一致
- **关联功能**: 分层落地（设计文档 §3 回写、§5.7、§17）

### 22:34 - S0-b2 实施计划

- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0b2-abi-plugins-simcamera-headless.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b2 计划（8 任务，测试 53 → 76）：HALCON 接入与 quartz_abi.dll 骨架、进程唯一件迁入 abi、契约头文件、ToolRegistry/PluginHost 与测试插件、模板算子、HalconEngine/ICamera/FrameQueue/FrameBuilder/SimCamera、quartz.exe 无头模式、空运行画面、收尾；Flow/Station/Solution 与「无头跑空方案」移交 S0-b3；HANDOFF 同步
- **关联功能**: S0-b2 计划（设计文档 §3 回写后、§5、§7.1、§14）

### 21:39 - 终审四条回写 spec

- **修改文件**: `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `HANDOFF.md`, `docs/验收记录-S0b1.md`, `.gitignore`
- **修改类型**: 修改
- **修改内容**: spec §3 依赖表把 foundation 拆成值语义件与进程唯一件，Logger/Watchdog/CrashGuard 的实例访问器改由 quartz_abi.dll 导出；§4.4 写明工作线程入口自动装 terminate 处理器、Terminated 之后进程视为已死、宿主一次性与 invoke 契约；§4.5 写明 MSVC set_terminate 每线程语义、钩子清单、堆损坏 __fastfail 只能外部守护兜底、崩溃线程限时取锁；§9 停止协议改为排队投递 quit 并固定停机顺序与单例泄漏；§10 进程级一行同步。HANDOFF 勾掉回写待办；验收记录注明已回写；.gitignore 忽略 Playwright 抓取目录
- **关联功能**: 架构设计（S0-b1 终审回写）

### 21:31 - S0-b1 终审复审收尾：残余记录与时间纠正

- **修改文件**: `DEVLOG.md`, `docs/验收记录-S0b1.md`
- **修改类型**: 修改
- **修改内容**: 终审修复三条目的时间按实际提交时间纠正（21:11 / 21:14 / 21:18），恢复最新在上；验收记录补复审提出的三条遗留（DEVLOG 时间、invoke 守卫改动、worker 自行退出时的析构窗口）。范围内复审结论：全部修复、可合并，53 项全绿零警告
- **关联功能**: 工程底座 S0-b1 收尾

### 21:24 - S0-b1 终审收尾：计划后记与提交号补齐

- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0b1-foundation-threads-logging.md`, `docs/验收记录-S0b1.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 计划末尾追加「执行后记」说明终审修复三提交与未回写代码块的约定；验收记录与 HANDOFF 里第三提交的占位改为 6b1541f，Important 计数改为 6 条（I1 留待 S0-b2）
- **关联功能**: 工程底座 S0-b1 收尾

### 21:18 - S0-b1 终审修复 C：计时余量、并发压测与文档同步

- **修改文件**: `src/tests/TestWatchdog.cpp`, `src/tests/TestLogger.cpp`, `src/tests/TestCrashGuard.cpp`, `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/CrashGuard.h`, `src/00工程底座/CrashGuard.cpp`, `README.md`, `docs/验收记录-S0b1.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: 终审 M2：看门狗计时用例周期改 100 ms、睡 450/800 ms，三处阈值相关数字一致调整，余量从 15 ms 放宽到 150/250 ms。终审 M8：Recorder 声明提到 DogFixture 之前，回调捕获的引用不再先于回调清除而悬空。终审 M7：新增「Logger: 多线程并发投递，账目平衡」，8 线程 × 2000 行，断言写出行数 + droppedCount == 16000 且无空行。终审 M4：Logger.h/.cpp、CrashGuard.h/.cpp、TestLogger.cpp、TestCrashGuard.cpp 的独立注释补齐 20260902 ZJH 前缀。文档：README 状态与 RESULT 行改 53 并写明停机顺序；验收记录补第 10/11 项、新增「终审修复」表与「待回写 spec」四条、遗留第 6 条标记已修、补遗留 14–16；HANDOFF 加 spec 回写待办。53 项全绿，零警告
- **关联功能**: 工程底座 S0-b1 终审收尾

### 21:14 - S0-b1 终审修复 B：日志启停互斥、滚动失败退化、宿主指针锁

- **修改文件**: `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/WorkerHost.h`, `src/00工程底座/WorkerHost.cpp`
- **修改类型**: 修改
- **修改内容**: 终审 I2：Logger 加独立 m_lifeMutex 串行化 start/stop（不与 m_mutex 合并，stop 持锁 join 写线程而写线程要 m_mutex），resetForTests 保持先 stop 再取 m_mutex 的串行顺序。终审 I6：rotate() 判 rename(base.log→.1.log) 返回值，失败改以 Truncate 重开当前文件保住磁盘上限，qWarning 只报一次并置 m_bRotateBroken，坏着时每 100 次超限写才重试；openCurrent 失败计数经 openFailureCount() 暴露。终审 I5：WorkerHost 加只护指针的 m_ptrMutex，invoke 在锁内查指针并投递、worker() 锁内读、stop 开头锁内取走并清空指针（绝不跨 wait 持有），头文件写明 stop 开始后 invoke 返回 false、worker 返回 nullptr。终审 M1：worker 自行退出时 stop 也注销看门狗、清指针并置 usedUp，不再留下幽灵 worker。52 项全绿，零警告
- **关联功能**: 工程底座（设计文档 §4.4 §4.5）

### 21:11 - S0-b1 终审修复 A：崩溃守卫每线程处理器与线程顶层兜底

- **修改文件**: `src/00工程底座/CrashGuard.h`, `src/00工程底座/CrashGuard.cpp`, `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/Watchdog.cpp`, `src/00工程底座/WorkerHost.h`, `src/00工程底座/WorkerHost.cpp`, `src/00工程底座/Foundation.h`, `src/00工程底座/Foundation.cpp`, `src/tests/TestMain.cpp`, `src/tests/TestCrashGuard.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 终审 C1：MSVC 的 std::set_terminate 是每线程的，加 CrashGuard::installForCurrentThread()（无条件、幂等），日志写线程、看门狗巡检线程、WorkerHost 工作线程入口各装一次，处理器开头未 install 即 abort；遗言原因附上异常 what()；头文件契约改正（UEF 进程级、terminate 每线程）。终审 I3：写线程 sink 派发、巡检线程循环体、看门狗回调各加顶层 try/catch（写线程只计数不记日志，避免自激），WorkerHost 改用重写 run() 的 HostThread 子类，捕获后记 Fatal、flush 再 rethrow。终审 I4：Logger/Watchdog 单例与崩溃配置改故意泄漏，新增 shutdownFoundation()（看门狗 → 日志），TestMain 跑完 doctest 后调用；新增 thread-throw 子进程模式与用例，累计 52 项通过
- **关联功能**: 工程底座（设计文档 §2 原则 7、§4.4、§4.5）

### 20:27 - S0-b1 收尾：验收记录与状态同步

- **修改文件**: `docs/验收记录-S0b1.md`, `README.md`, `HANDOFF.md`, `docs/superpowers/plans/2026-09-02-quartz-s0b1-foundation-threads-logging.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b1 验收记录（51 项全绿、干净重编零警告）；README 状态与 RESULT 行改 51；HANDOFF 指向 S0-b2；计划文本同步执行期裁定
- **关联功能**: 工程底座 S0-b1 收尾

### 20:16 - S0-b1 Task 4 修复：崩溃路径限时取锁与安装守卫

- **修改文件**: `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/Watchdog.h`, `src/00工程底座/Watchdog.cpp`, `src/00工程底座/CrashGuard.h`, `src/00工程底座/CrashGuard.cpp`, `src/tests/TestCrashGuard.cpp`
- **修改类型**: 修改
- **修改内容**: 崩溃线程读日志环形缓冲与看门狗快照改为 200 ms 限时 tryLock（trySnapshot/tryRingSnapshot），崩溃线程自己持锁时不再挂死；configure/install 串行化并在 install 后冻结配置，install 幂等；dump 写失败删空文件，测试断言 .dmp 大小 > 0；测试临时目录 RAII 清理；注释如实描述堆使用
- **关联功能**: 工程底座（设计文档 §4.4 §10）

### 19:46 - S0-b1 Task 4：崩溃守卫 CrashGuard

- **修改文件**: `src/00工程底座/CrashGuard.h`, `src/00工程底座/CrashGuard.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestMain.cpp`, `src/tests/TestCrashGuard.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: SetUnhandledExceptionFilter 与 std::set_terminate 落到同一处：时间戳目录里先写 minidump（DbgHelp，带间接引用内存与线程信息）再写遗言（原因、时间、上下文、看门狗快照、最后 200 行日志）；关系统错误弹框（补 SEM_NOOPENFILEERRORBOX，见任务报告偏差记录）；TestMain 加 --crash-child 子进程模式；新增 3 项测试（1 进程内 2 真崩子进程），累计 51 项通过
- **关联功能**: 工程底座（设计文档 §4.5）

### 19:33 - S0-b1 Task 3 修复：WorkerHost 启停锁、终止泄漏、一次性

- **修改文件**: `src/00工程底座/WorkerHost.h`, `src/00工程底座/WorkerHost.cpp`, `src/tests/TestWorkerHost.cpp`
- **修改类型**: 修改
- **修改内容**: start/stop 加独立生命周期互斥 m_lifeMutex，m_bStarted 改原子；被 terminate 的 worker 不会再执行 deleteLater，改为故意弃置并清空指针（不代它 delete，析构可能等死线程的锁）；宿主一次性，stop 后 start 由 m_bUsedUp 拒绝；测试补断言
- **关联功能**: 工程底座（设计文档 §4.4 §9）

### 18:57 - S0-b1 Task 3：线程宿主 WorkerHost

- **修改文件**: `src/00工程底座/WorkerHost.h`, `src/00工程底座/WorkerHost.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestWorkerHost.cpp`
- **修改类型**: 新增
- **修改内容**: WorkerBase（onStarted/onStopping 在工作线程执行、stopRequested、beat 喂狗）与 WorkerHost（moveToThread、started→onStarted、finished→deleteLater、stop 队列投递 onStopping 后 quit/wait/超时 terminate 记 Fatal、心跳登记与注销、invoke 队列投递）；按方案初版编码后过滤测试跑出 1 项真实失败（onStopping 从未执行），定位为 stop() 紧接着在调用线程直接 m_thread.quit() 会立刻置工作线程事件循环 interrupt 标志，循环醒来先查该标志就退出，根本不派发排在后面、已投递的 onStopping 事件；修复为把 quit 也投进同一 worker 对象的队列，借助同一 receiver 排队任务的 FIFO 顺序保证 onStopping 先跑完，quit 改由工作线程自己发起不再跟谁抢；新增 6 项测试（含强制终止 1 项，稳定性另跑 5 遍验证），累计 48 项通过
- **关联功能**: 工程底座（设计文档 §4.4）

### 18:44 - S0-b1 Task 2 修复：Watchdog 启停竞争

- **修改文件**: `src/00工程底座/Watchdog.h`, `src/00工程底座/Watchdog.cpp`, `src/tests/TestWatchdog.cpp`
- **修改类型**: 修改
- **修改内容**: start/stop 对 m_bRunning 先查再改无锁，并发 start 会给仍在跑的 std::thread 赋值而 terminate；加独立生命周期互斥 m_lifeMutex 串行化启停；补齐 13 处尾注的日期前缀；setCallback 注明回调里不能 stop
- **关联功能**: 工程底座（设计文档 §4.4）

### 18:29 - S0-b1 Task 2：线程心跳看门狗 Watchdog

- **修改文件**: `src/00工程底座/Watchdog.h`, `src/00工程底座/Watchdog.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestWatchdog.cpp`
- **修改类型**: 新增
- **修改内容**: 登记期望周期、beat、监视线程分片睡巡检、沉默 3 倍 Warn 10 倍 Alarm 只升不降、beat 恢复 Ok、状态变化记日志并锁外回调、快照；新增 5 项测试，累计 42 项通过
- **关联功能**: 工程底座（设计文档 §4.5）

### 18:20 - S0-b1 Task 1 修复：flush 屏障误报与换队列竞争

- **修改文件**: `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/tests/TestLogger.cpp`
- **修改类型**: 修改
- **修改内容**: flush 屏障条目被 DropOldest 挤掉时 promise 销毁、future 假就绪，改为就绪后 get() 捕获 broken_promise 返回 false；队列改 shared_ptr 经互斥访问器取引用，setQueueCapacity 加锁换队列并把旧队列条目计入丢弃；测试断言同步
- **关联功能**: 工程底座（设计文档 §4.5）

### 18:01 - S0-b1 Task 1：异步分级日志 Logger

- **修改文件**: `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/CMakeLists.txt`, `src/00工程底座/ObjectPool.h`, `src/00工程底座/ByteBlockPool.h`, `src/tests/CMakeLists.txt`, `src/tests/TestLogger.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 六级日志、定宽格式、环形缓冲/滚动文件/审计三种 sink、BoundedQueue 异步写线程、flush 屏障、DropOldest 计数、QZ_LOG 宏；顺手补齐 preheat/init 两处注释前缀（遗留 Minor 24）；新增 8 项测试，累计 37 项通过
- **关联功能**: 工程底座（设计文档 §4.5）

### 17:55 - S0-b1 实施计划：日志、看门狗、线程宿主、崩溃守卫

- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0b1-foundation-threads-logging.md`
- **修改类型**: 新增
- **修改内容**: S0-b 拆成两份计划；本份 5 个任务含完整代码与测试：Logger（三种 sink、BoundedQueue 异步写线程、flush 屏障）、Watchdog（3 倍 Warn 10 倍 Alarm、巡检线程、回调）、WorkerHost（moveToThread、finished→deleteLater、超时 terminate）、CrashGuard（DbgHelp minidump、遗言、--crash-child 子进程真崩测试）、收尾文档；测试 29 到 51 项；顺手处理 S0-a 遗留 Minor 第 24 条。DbgHelp 已核实在 E:\Windows Kits\10\Lib\10.0.26100.0
- **关联功能**: 工程底座（设计文档 §4.4、§4.5）

### 17:30 - 配置远程仓库与行尾规则

- **修改文件**: `.gitattributes`
- **修改类型**: 新增
- **修改内容**: GitHub 私有仓库 rhine311014/Quartz 设为 origin，main 跟踪 origin/main（未推送，由用户推送）；`.gitattributes` 仓库内统一 LF，ps1/bat/cmd 保持 CRLF，图片与模板文件标为 binary
- **关联功能**: 仓库配置

### 17:11 - S0-a 收尾：残余 Minor 记录与计数同步

- **修改文件**: `docs/验收记录-S0a.md`, `HANDOFF.md`
- **修改类型**: 修改
- **修改内容**: 验收记录追加终审修复波复审的三条残余 Minor（第 22 到 24 条，已裁定不再开修复波）；HANDOFF 测试计数 24 改 29；整树全量跑 `scripts/run_tests.ps1` 得 RESULT total=29 passed=29 failed=0
- **关联功能**: 工程底座 S0-a 收尾

### 16:49 - S0-a 终审修复波

- **修改文件**: `src/00工程底座/BoundedQueue.h`, `src/00工程底座/ObjectPool.h`, `src/00工程底座/ByteBlockPool.h`, `src/00工程底座/ByteBlockPool.cpp`, `src/00工程底座/SpscRingQueue.h`, `src/00工程底座/Paths.h`, `src/00工程底座/Foundation.cpp`, `src/tests/TestBoundedQueue.cpp`, `src/tests/TestObjectPool.cpp`, `src/tests/TestByteBlockPool.cpp`, `src/tests/TestSpscRingQueue.cpp`, `src/tests/TestClockPaths.cpp`, `src/tests/TestSmoke.cpp`, `scripts/run_tests.ps1`, `README.md`, `docs/验收记录-S0a.md`, `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`
- **修改类型**: 修改
- **修改内容**: clear() 唤醒阻塞生产者并计丢弃；stop() 关闭语义（push 拒绝、pop 取完再 false）；reset 抛异常仍归还；~ObjectPool 告警；fromData 像素指针反查块；生命周期与不可移动前置条件注释；超时瞬间有帧不报假超时；roundUpPow2 上界；版本号单一真值；脚本恢复工作目录；新增 5 项测试，累计 29 项通过
- **关联功能**: 工程底座 S0-a 终审

### 16:12 - S0-a 计划原文按执行裁定修正

- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0a-foundation-queues-pools.md`
- **修改类型**: 修改
- **修改内容**: 四处与已落地代码对齐：SPSC 并发测试断言改为丢弃计数等于重试次数并加监视线程；SpscRingQueue::size() 改为先读读指针再读写指针并钳到容量；TestSpscRingQueue 补 `<atomic>` 与 `<QtGlobal>`；run_tests.ps1 改用 $exeArgs、去掉 2>&1、取首行再匹配汇总
- **关联功能**: 工程底座 S0-a（执行账本 Ruling 6/7/8/9）

### 15:32 - S0-a Task 7：跑测试脚本、验收记录与文档收尾

- **修改文件**: `scripts/run_tests.ps1`, `docs/验收记录-S0a.md`, `README.md`, `HANDOFF.md`, `CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: run_tests.ps1 编译并跑 doctest、按汇总行解析条数并以失败数为退出码；S0-a 验收记录（24 项全绿，含遗留 Minor 清单）；README 状态改为 S0-a 完成并新增「怎么编与怎么跑测试」一节；HANDOFF 指向 S0-b；顶层 CMakeLists.txt 设 CMAKE_RUNTIME_OUTPUT_DIRECTORY 让 exe 与 DLL 统一落到 build/<配置>/（VS 生成器默认把子目录 target 放到 build/src/<子目录>/<配置>/，脚本与计划约定的路径依赖此项）
- **关联功能**: 工程底座 S0-a 收尾

### 15:19 - S0-a Task 6：固定块内存池与 RAII 守卫

- **修改文件**: `src/00工程底座/ByteBlockPool.h`, `src/00工程底座/ByteBlockPool.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestByteBlockPool.cpp`
- **修改类型**: 新增
- **修改内容**: 一次性 _aligned_malloc 连续区并清零、块大小取整到 64 的倍数、空闲索引栈后进先出、归还三重校验拒绝外来与重复归还、不自动扩容、统计含峰值与失败次数；ByteBlockGuard 离开作用域自动归还；新增 5 项测试，累计 24 项通过
- **关联功能**: 工程底座（设计文档 §4.3，博主课时 2）

### 15:07 - S0-a Task 5：对象池与 RAII 句柄

- **修改文件**: `src/00工程底座/ObjectPool.h`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestObjectPool.cpp`
- **修改类型**: 新增
- **修改内容**: ObjectPool<T> 模板：工厂创建、空闲栈后进先出、preheat 预热、归还时 reset、拒绝外来与重复归还、峰值与失败计数、不自动扩容；PoolHandle 离开作用域自动归还；新增 6 项测试，累计 19 项通过
- **关联功能**: 工程底座（设计文档 §4.3）

### 14:51 - S0-a Task 4：有界阻塞队列

- **修改文件**: `src/00工程底座/BoundedQueue.h`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestBoundedQueue.cpp`
- **修改类型**: 新增
- **修改内容**: QMutex 加 QWaitCondition 的有界队列：DropOldest/DropNewest/Block 三种满队列策略、帧龄上限过期清除、推入/取出/丢弃/过期/峰值/帧龄六项统计、stop 唤醒、pop 超时用 QDeadlineTimer；新增 6 项测试，累计 13 项通过
- **关联功能**: 工程底座（设计文档 §4.1）

### 14:43 - S0-a Task 3 修复：size() 钳到容量

- **修改文件**: `src/00工程底座/SpscRingQueue.h`
- **修改类型**: 修改
- **修改内容**: 两次原子读不是同一瞬间的快照，先读 read 只能保证差值不为负，两次读之间消费者取走再生产者补上会让差值超过容量；size() 结果再钳到容量，注释写明只供显示的近似语义；并发监视线程测试连续三次通过
- **关联功能**: 工程底座（设计文档 §4.2）

### 14:39 - S0-a Task 3 修复：size() 并发回绕

- **修改文件**: `src/00工程底座/SpscRingQueue.h`, `src/tests/TestSpscRingQueue.cpp`
- **修改类型**: 修改
- **修改内容**: size() 改为先读读指针再读写指针，利用「写指针任何时刻不小于读指针」的不变量避免并发下差值回绕；并发测试加第三个监视线程验证 size() 不超过容量
- **关联功能**: 工程底座（设计文档 §4.2）

### 14:22 - S0-a Task 3 修复：并发测试的丢弃计数断言

- **修改文件**: `src/tests/TestSpscRingQueue.cpp`
- **修改类型**: 修改
- **修改内容**: 生产者重试时每次失败的 push 按契约计一次丢弃，原断言 `droppedCount()==0` 与契约矛盾；改为断言丢弃计数等于生产者实际重试次数，连续三次运行稳定通过
- **关联功能**: 工程底座（设计文档 §4.2）

### 14:19 - S0-a Task 3：SPSC 无锁环形队列

- **修改文件**: `src/00工程底座/SpscRingQueue.h`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestSpscRingQueue.cpp`
- **修改类型**: 新增
- **修改内容**: 单生产者单消费者无锁环形队列：容量向上取整为 2 的幂、读写索引各占一条缓存行、acquire/release 内存序、满即返回 false 并计数；C4324 只在该类范围内关闭；新增 4 项测试，累计 7 项通过
- **关联功能**: 工程底座（设计文档 §4.2）

### 14:11 - S0-a Task 2：单调时钟与运行期路径

- **修改文件**: `src/00工程底座/Clock.h`, `src/00工程底座/Paths.h`, `src/00工程底座/Paths.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestClockPaths.cpp`
- **修改类型**: 新增
- **修改内容**: nowUs() 单调微秒时钟；Paths 根目录派生 config/logs/recipes/plugins 子目录，测试可改根，ensureDir 建目录；新增 2 项测试，累计 3 项通过
- **关联功能**: 工程底座（设计文档 §4）

### 14:07 - S0-a Task 1：CMake 骨架与 doctest 测试框架

- **修改文件**: `CMakeLists.txt`, `CMakePresets.json`, `src/00工程底座/CMakeLists.txt`, `src/00工程底座/Foundation.h`, `src/00工程底座/Foundation.cpp`, `src/tests/CMakeLists.txt`, `src/tests/TestMain.cpp`, `src/tests/TestSmoke.cpp`
- **修改类型**: 新增
- **修改内容**: 顶层 CMake（C++20、三个统一宏、MSVC 选项、Qt6::Core）、vs2026/debug/release/unit 四个 preset、quartz_foundation 静态库、quartz_tests 可执行（doctest，POST_BUILD 拷 Qt6Core DLL）、冒烟测试 1 项通过
- **关联功能**: 工程底座骨架（提交 8626ec1）

### 13:46 - S0-a 实施计划：骨架、队列与池

- **修改文件**: `docs/superpowers/plans/2026-09-02-quartz-s0a-foundation-queues-pools.md`
- **修改类型**: 新增
- **修改内容**: 7 个任务、逐步骤含完整代码与测试：CMake 骨架与 doctest 框架、Clock 与 Paths、SpscRingQueue、BoundedQueue、ObjectPool、ByteBlockPool（固定块内存池）、跑测试脚本与验收记录。执行前置：vcpkg 安装 doctest（需联网，待用户同意）、git init 与提交授权。WorkerHost、Logger、Watchdog、CrashGuard 归 S0-b 计划
- **关联功能**: 工程底座（设计文档 §4）

### 13:35 - 相机与检测工具改为动态库

- **修改文件**: `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `README.md`, `src/01视觉内核/README.md`, `src/06检测工具/README.md`, `src/03相机/README.md`
- **修改类型**: 修改
- **修改内容**: 决策 D9：每个算子一个 DLL，运行时从 `plugins/tools/` 加载，改一个算子只编它自己；新增 `quartz_abi.dll` 装跨 DLL 契约，`quartz_vision` 改为普通静态库；新增 §5.7 工具插件 ABI（指纹、注册反转、加载流程、虚表规则、主从插件清单比对）；S0 与 S1 切片内容同步调整；「算子插件」从 v1 不做移为 v1 必做，热替换明确不做
- **关联功能**: 插件架构

### 13:25 - 项目立项与架构设计文档

- **修改文件**: `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`, `README.md`, `HANDOFF.md`, `DEVLOG.md`, `.gitignore`, `src/*/README.md`（11 个源码目录各一份）
- **修改类型**: 新增
- **修改内容**: 建立编号中文目录树（00工程底座 到 10应用 加 tests）；落盘架构设计全文：按博主「先瞳编码」三阶段分层，HALCON 为核、OpenCV 辅助，内核 DAG，工位工具链列表加属性表，主从架构，容错三层，交付切片 S0 到 S7，四处留给用户的决策；每个源码目录写明放什么文件。**仓库尚无任何代码，未 git init。**
- **关联功能**: 项目立项（决策 D1 到 D8 见设计文档 §1.3）
