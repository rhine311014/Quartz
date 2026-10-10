# Q2 调研：模板、训练、回测样本与方案加密的现有基础

> 只读子代理 10-11 调研原文（分支 worktree-q2-align-bface，基于 main 50e0ad3）。行号会随代码变，用前核对。

下面是只读调研结果。我没有改任何文件，也没有构建。

路径均相对 `E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface\src\`。

### 1. 现有「模板设置」窗口与主界面就地训练
**结论**：窗口只是个外壳，训练、掩模、ROI 几条链都在 `NodeSetupController` 里，经 `ISetupView` 接画面。09-30 起主界面 `FlowEditController` 用同一个控制器就地做，窗口只剩一个入口。

- **入口**：顶栏按钮或生产态左栏双击 → `RunWindow::requestNodeSetup(st,node)`（09界面/运行画面/RunWindow.cpp:1462；装配主干在 :1476 拒开，生产态在 :1484 记审计）→ 10应用/main.cpp:863 调 `setup.open(st,node,"","",window.currentFrame(st))`。
- **窗口**：`NodeSetupWindow::open(station,node,action,key,FramePtr)`（09界面/节点设置/NodeSetupWindow.h:66,79）。
  - 左栏 `NodeRail` 列出本工位全部节点。
  - 工作图 `m_hoWork`（:371）来自开窗时的帧、换图、抓当前帧（`m_pLastLive`，:378）或参考图。
- **清单**：只有形状匹配节点的 `templates`（JSON）这一份，由 `TemplateList` 解析（TemplateList.h:22,39,47）。窗口把选中那份载进节点的平铺参数当编辑缓冲，改完再写回清单（NodeSetupWindow.h:232-246）。
- **图上编辑**：
  - `commitRoi` 提交模型框之前先核对参考图，这就是「画区域即训练」（NodeSetupController.h:115，.cpp:443）。
  - 掩模走 `beginRegionSession(Kind)`（.h:106）→ `onRegionFinish`：写 .hobj → `setParam` → `bumpTrainRequest`（.cpp:765-885）。
- **训练**：`trainCurrentNode(QString*,QString*,bool*)`（.cpp:94）= `saveWorkingImageAsReference`（:139，写 png 并 `setParam(refImage)`）+ `bumpTrainRequest`（:221）。
  - 真正建模发生在产线工位线程：`StationRunner::applyPendingParams`（01视觉内核/StationRunner.cpp:304）→ `ShapeMatchTool::applyParams`（06检测工具/02形状匹配/ShapeMatchTool.cpp:1170）。
  - 重训是同步的，训完直接落盘（:798-817）。
- **试跑与取消**：`NodeSetupWindow::runLocal`（.cpp:1049）用方案现行流程加工作图，交给 `LocalFlowRunner`。「取消」靠 `ParamSnapshots`，只能退参数值。
- **主界面就地做（09-30 起）**：
  - `trainInline()`、`beginInlineRegion(bool)`、`resolveInlineTemplate`、`syncTemplateList`、`onNodeCardActivated`（09界面/编辑器/FlowEditController.cpp:1059 / 1105 / 1017 / 1040 / 1146）。
  - 框选用 `RoiLive`，松手就写进参数（.h:482-498）。
  - BV 按品种的模板另走右栏 `BvTemplateBar` + `BvTemplateEditor`；在窗口里是只读的（`setupWindowLockReason`，09界面/对位页/BvTemplateEdit.h:229）。

### 2. 哪些节点要模板 / 训练
**结论**：插件 ABI 里没有 needsTraining 之类的能力声明，全靠参数键名推断，各处口径不一。

- `ITool`（01视觉内核/abi/ITool.h:17）和 `ParamSpec`（abi/ParamSpec.h:36）都没有标志位。改其中任何一个都要升 `kAbiVersion`（现为 4，abi/ToolPluginAbi.h:22），并重编全部插件。
- 界面判据是 `needsModeling(specs)`：参数规格里有 `refImage` 就算（09界面/节点设置/ModelSetup.h:41）。命中的有形状匹配、灰度匹配、形变匹配、BV 粗定位。
- 训练怎么触发，各节点不一样：
  - 「训练 / 编辑掩模」按钮只有形状匹配（06检测工具/02形状匹配/ShapeMatchParams.cpp:47-52）和 BV（06检测工具/48粗定位/BvRoughLocateParams.cpp:381,385）有。
  - 差分比对用四个计数器（06检测工具/29差分比对/VariationCompareParams.cpp:30-33）。
  - OCR 的字模比对有 `ocvTeachRequest`（06检测工具/16OCR/OcrParams.cpp:113）。所以「读码类不需要模板」要把这一项排除出来单独定。
- **BV 多模板**：`products` 的结构是 {品种下标: 铺平的模板 0 + `candidates[1..4]`}。
  - 解析只有一份实现：`abi::bvproducts::parse/toText`（abi/BvProductTable.h:32,69）。
  - 编辑缓冲当前属于哪一份，由 `editSlot` 记录；类型是 `BvSlotRef{nProduct,nSlot}`（BvTemplateEdit.h:93）。
  - 「位置 × 对象 / 目标」由 `bvTemplateEntries(alignSegment,ws)`（:267）给出，品种由 `productChoices`（:169，数据来自 AlignDataStore）给出。
- **Q1 装配**：位置的 Mark 节点也是 BV 粗定位（01视觉内核/装配/AsmTrunk.cpp:268），但请求里写死了 `nProduct=-1`，注释写明「品种模板在 Q2」（AsmStepCore.cpp:48）。
  - 装配的品种表在 `AssemblyDef::lstProducts`（AssemblyDef.h:60），`BvTemplateEditor` 不认识它。

### 3. 模板文件与审计
**结论**：模板文件放在 `<recipes>/<assetPrefixOf>/<工位>/`。非 BV 的文件名固定、原地覆盖；BV 的按内容命名、不覆盖。审计只记参数。

- 前缀只有一个出处：`vision::assetPrefixOf(sol)`（01视觉内核/RecipeDoc.h:101）。
- **非 BV 的文件**（方案里存相对路径）：
  - 参考图 `<节点>[.<模板名>].ref.png`（NodeSetupController.cpp:159-168）。
  - 掩模 / 负区域 `.mask.hobj` / `.clutter.hobj`（:816）。
  - 模型 `<参考图去扩展名>.gshm / .model.json（含 paramDigest）/ .contours.hobj`（ShapeMatchTool.cpp:209, 300-318）。
- **BV 的文件**：
  - 训练图 `<节点>.p<k>c<j>_<MD5前12位>.ref.png`（`writeContentNamed`，NodeSetupController.cpp:492）。
  - 导入的资产在 `assets/align/<BV工位>/`，品种表在 `recipes/align/<BV工位>/`（01视觉内核/对位/配置/AlignDataStore.h:5-8）。
  - BV 模型只在内存里懒训练（BvRoughLocateTool.cpp:327,495），不落盘。
- 读取用 `loadTemplateArtifacts` / `loadNodeRefImage`（09界面/节点设置/TemplateArtifacts.h:48,53）；模板包导入导出用 `exportTemplate` / `importTemplate`（TemplateBundle.h:39,47）。
- **审计**：`Solution::setParam` 每个键调一次 `Audit::record`（01视觉内核/Solution.cpp:284-295），`products` 只记差异摘要（Solution.h:140）。审计落在纯文本的 `logs/audit.log`（00工程底座/Logger.cpp:122）。
  - 文件名固定时重训，refImage 前后值一样，旧参考图被覆盖后不留痕迹。

### 4. 「最近 N 张生产图」从哪拿
**结论**：图在盘上，库里也有索引，但没有读接口；内存里也没有全分辨率的帧缓存。

- **写入链**：`PersistService::onRecord`（10应用/存储/PersistService.h:58）→ `RecordStore`，后者只有 `submit()`（RecordStore.h:102），没有查询。
- **表结构**：`runs(ts_ms, station, recipe, run_seq, ok, image, image_state, items…)`，有索引 `runs_station_ts`，`runs_image` 是部分索引（RecordStore.cpp:253-262）；库路径由 `dbPath()` 给出（PersistService.h:51）。
- **现有唯一读路**：`exportRecordsCsv` 开一个独立只读连接（RecordExport.h:12）。照着它写一个「按工位取最近 N 条、image_state=1」的查询就行。
- **存了哪些图**：缺省策略是 `NgOnly`，NG 存 bmp；只有改成全存 / 只存 OK / 抽样时才存 OK，存成 jpeg（01视觉内核/StorageConfig.h:19,28-35）。
  - 路径格式见 PersistPolicy.h:11,47。
  - 停线、换型打断的那一轮不存图；被清盘删掉的标为 Purged。
- **存的内容**：存的是相机原图。`RunRecord` 里没有品种 / 候补字段（RunRecord.h:14-34）。BV 位置拍照经 `requestRun` 也照常落盘（StationRunner.h:186）。
- **内存里有的**：
  - `DisplayThrottle` 每个工位只留最新一条。
  - `RunWindow::currentFrame(st)`（RunWindow.cpp:2050）可取当前帧。
  - `HistoryStore` 只有 ≤640 px 的 NG 预览，而且不带盘上路径（07适配层/HistoryStore.h:22-33）。
  - 再多留帧要计入相机池块预算（10应用/SolutionAssembler.cpp:332-337）。

### 5. 在给定图像上离线跑一个节点
**结论**：用 `LocalFlowRunner` 的「运行到此」逐张跑最合适。

- 接口：`LocalFlowRunner::start/runSync(const LocalRunRequest&)`（07适配层/LocalFlowRunner.h:102,108）。
  - `flow` 是一份拷贝，可以在拷贝里换上候选模板、调低阈值，不影响方案。
  - `strStopAfter` 填节点名，跑到这个节点就停。
  - 分数从 `LocalRunResult::scalars["节点.score"]` 取（:69）。
- 有两个坑：
  - 图像来源是文件 / 文件夹时，图像源节点不读传进来的帧（LocalFlowRunner.cpp:313-315），要在拷贝里把来源改成相机。
  - 本地实例训练时写的是同一组模型文件名；候选参考图如果和线上同名，会盖掉产线的模型文件。
- `BatchRunner::start(flow,station,entries)`（07适配层/BatchRunner.h:40）跑整条流程、只留显示结果，不支持跑到某节点为止，也取不到分数，要扩展才能用。
- 直接调 `tool->run(ToolContext&)` 需要自己拼运行上下文和上游结果（abi/ToolContext.h:8；对应的引擎接口是 `FlowEngine::run(inst,rc,strStopAfter)`，01视觉内核/FlowEngine.h:122），不划算。

### 6. 现有版本 / 撤回机制
**结论**：没有模板版本机制，只有零散的快照和备份。

- **内存快照**：模板设置窗口的 `ParamSnapshots::rollback`（ParamSnapshots.h:45）；换型失败时的 `RecipeManager::rollback`（01视觉内核/RecipeManager.cpp:404-407,484）。
- **盘上备份**：
  - 推参数到其他配方前，先存一份 `.recipe.json.bak-时间`（`backupPathFor`，09界面/运行画面/RecipePush.h:60）。
  - BV 导入保留最近 5 批（01视觉内核/对位/导入/BvConfigImporter.h:62）。
  - 模板文件本身没有 .bak。
- **存盘与脏标记**：`setParam` 只置脏（Solution.cpp:277），退出、换型、编辑器保存时才真正落盘（RunWindow.cpp:2885；main.cpp:1952）。
  - `Solution::save` 用 QFile 截断写，不是原子写（Solution.cpp:219）；`RecipeDoc::save` 用的是原子写（QSaveFile）。
- 节点 extra 存在流程文件里，被多份配方共用（RecipeDoc.h:132-134）。所以版本记录不能放在节点 extra 里。

### 7. 方案存读入口与「方案加密」挂点
**结论**：现在没有加密、签名或校验和，只有文件格式版本检查。存读都收口在 `loadSolutionFile/saveSolutionFile`，但绕过它直接读写文件的地方不少。

- **入口**：
  - `Solution::fromJson/toJson/load/save`（Solution.h:46-49）。
  - `vision::loadSolutionFile/saveSolutionFile`（RecipeDoc.h:112,130）。
  - 版本检查 `formatTooNew/refuseOverwriteNewer`（01视觉内核/FileFormat.h:20,29）。
- **可复用的**：`UserStore::pbkdf2`（08权限/UserStore.h:56）可以拿来存口令哈希。Qt 本身没有 AES。
- **绕过收口的地方**：
  - `RecipeCatalog` 扫描配方名、固化编号时直接读写文件（RecipeCatalog.cpp:23,136）。
  - `RecipeManager::renameRecipe`（:340）。
  - 诊断包会把当前配方原样打包进去。
  - 主从同步时 `PushFlowMsg` 明文传流程（05主从/LinkMessage.h:61,88）。
- **建议分两层做**：
  - **限制查看 / 修改**：把口令哈希放在配方文件顶层 extra 里（不认识的键读写时会原样保留）。然后在 `PermGuard::require(EnterSetup/EditParams/EditFlow/ManageRecipe)` 和 RecipeManager 的增删改名处，各加一道「本配方已解锁」检查。
  - **真加密**：文件格式改成「明文头 + 密文体」，加解密放在 FileFormat 这一层，上面那些直读点都改走它。参考图和模型文件不在方案 JSON 里，要不要一起加密需要另定。

### 8. 模板制作页最大的 5 个风险
1. **「回测通过才生效」和现有链路正面冲突。** 现在的情况是：
   - `setParam` 一写就热更新到产线，产线线程同步重训（ShapeMatchTool.cpp:1173-1199）；
   - 框选松手就写参数，每次松手都触发一次重训；
   - BV 改完后，该品种在产线帧里现场训练，可能超时导致定位失败（BvRoughLocateTool.cpp:987-997）；
   - 非 BV 模板文件是固定名原地覆盖。

   要改成：候选模板文件另起名字 → 用独立实例训练并回测 → 通过后用一次 `Solution::setParams` 切换、存盘、记版本。
2. **回测样本可能拿不到，或者不可信。**
   - 记录库没有读接口。
   - 缺省只存 NG 图，有的 NG 图本来就没有 Mark，「20 张全过」永远达不到。
   - 记录里没有品种字段，没法按品种挑图。
   - 找不到目标时分数记为 0（ShapeMatchTool.cpp:1239）；要写出「分数不够」这类原因，得用调低阈值的拷贝去跑。
3. **三套模板体系要合并。** 分别是模板设置窗口的「平铺参数当缓冲」、`BvTemplateEditor` 的记账和延迟写回、Q1 装配的品种。
   - 「平铺参数当缓冲」的写回以前出过事故（TemplateList.h:81-86）。
   - 还有一个现存问题：`parseTemplates` 只认六个键（TemplateList.cpp:49-88），而算子已经支持每份模板单独的 `origin`（ShapeMatchParams.cpp:456-463）。写回清单时这个键会被静默丢掉，正好撞上「原点单击设」这个需求。
4. **版本功能没有基础。**
   - 方案只在退出时保存，审计是纯文本。
   - 版本记录要放在配方资产目录旁的独立文件里；模板文件必须不可变，还要防止清理时删掉旧版本引用的文件。
   - 如果程序在「模板文件已写、方案还没存」之间崩溃，两边会对不上。
5. **「训练模式统一入口」没有接口约定可依。**
   - 判断哪些节点要训练，依据散落在各处的参数键名里。在插件接口里加能力声明就要升 ABI 版本、重编全部插件；不升的话，就得在界面侧维护一张按节点类型的描述表，并用测试用例把它和插件实际的参数键对齐。
   - 另外，20 张 20 MP 的图要在一次只接一个请求、HALCON 只给 2 线程的本地执行器上跑（LocalFlowRunner.h:111），会和产线抢 CPU，必须做成异步、可取消。
