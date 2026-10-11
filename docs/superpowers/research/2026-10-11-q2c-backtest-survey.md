# Q2c「模板回测 + 版本」代码摸底（只读子代理 10-11 08:0x，基于 HEAD 222d3c3）

> 路径根是 `src/`，下文 `xx/…:行` 都相对它。行号会随代码变，用前核对。前一份调研 `docs/superpowers/research/2026-10-11-q2c-code-survey.md` 里写过的内容不再重复。

## 1. 生产图存在哪

**现状**
- **出口**：落盘出口 `PersistService` 管三条线程：写图、写库、清盘（`10应用/存储/PersistService.h:4-12`）。界面在 `10应用/main.cpp:510-523` 建它，无头模式走同一个出口（`10应用/HeadlessRunner.cpp:179`）。配置是机器级的 `config/storage.json`，不跟配方走，也不进流程指纹（`01视觉内核/StorageConfig.h:4-8,78`）。
- **开关**：
  - 总开关 `bEnabled`、写库开关 `bRecords`；库里的行缺省留 30 天（`StorageConfig.h:48-51`）。
  - 存图模式有 Off / All / NgOnly / OkOnly / Sample 五种，**缺省是 NgOnly**（`:19,29`）。NG 缺省存 bmp，OK 缺省存 jpeg 90（`:32-34`）。
  - 可按工位覆盖：`stationOverrides` 经 `policyFor` 生效（`:61,70`）。
  - 超时和中止的那一轮不存图（`01视觉内核/PersistPolicy.cpp:10-11`）。
  - 模拟相机和文件来源的工位缺省也落盘，但进 `images_replay`，行里 origin 写 sim / file（`StorageConfig.h:52-56`；`PersistService.cpp:282-284,303`）。
- **路径和文件名**（固定，不能做模板）：`<数据根>/<images|images_replay>/<yyyy-MM-dd>/<工位目录>/<OK|NG>/<OK|NG>_<HHmmss>_<zzz>[_P件号]_S序号.<ext>`（`PersistPolicy.h:10-13,45-48`）。
  - 工位目录名经 `stationDirName` 净化（`:38-40`），数据根缺省是 `<程序目录>/data`（`StorageConfig.h:48`）。
  - 存的是**相机原帧** `rec.pFrame->hoImage`（`PersistService.cpp:321-323`），16 位图改存 png（`01视觉内核/ImageWriter.h:77-80`）。
- **保留和清理**：没有「按张数保留」。
  - 按天删：OK 留 7 天，NG 留 30 天。按容量：上限 50 GB。按剩余：数据盘至少剩 20 GB。容量压力下 NG 至少保 7 天（`StorageConfig.h:37-45`）。
  - 删除顺序是回放图 → OK → NG（`DiskJanitor.h:9-13`），60 秒内写的文件不碰（`:96`）。
- **记录库**：`<数据根>/db/records.sqlite`（`RecordStore.h:72`）。
  - `runs` 表有 station、recipe、run_seq、ok、aborted、origin、image、image_state、items 等列（`RecordStore.cpp:253-257`），并有 (station, ts_ms) 索引和只收有图行的部分索引（`:259-262`）。
  - image_state：1 = 已交写（没有后续回报就是写成了），2 被拒，3 写失败，4 已清理，5 闸门关着（`RecordStore.h:25-32`）。回报只改 state=1 的行（`RecordStore.cpp:287`）。
  - items JSON 里带 `s` = 节点.字段 和 `v` = 值（`RecordStore.cpp:40-52`），所以**每张生产图当时的分数已经在库里**。
- **读库**：目前唯一的读者是 CSV 导出，它开一条独立只读连接（`10应用/存储/RecordExport.cpp:114-151`），由组合根注入界面（`main.cpp:980-987`）。
  - 这样做是因为界面层看不见 10应用 的头文件（`01视觉内核/PersistStatus.h:3-4`）。
  - 数据根取 `PersistStatus::strDataRoot`（`:15`），库路径取 `PersistService::dbPath()`（`PersistService.h:51`）。
- **图集**：`ImageSetPanel` 由用户用 QFileDialog 选目录，记在 `AppSettings::imageSetDir`（`09界面/图集/ImageSetPanel.cpp:57-59,101-105`）。
  - `scanImageSet` 扫本层加一层子目录，按 OK/NG 子目录名或 OK_/NG_ 前缀认原判定（`07适配层/ImageSet.cpp:19-31,48-61`）。`PersistPolicy.h:9` 明说 `<日期>/<工位>` 这一级可以直接当图集用。
  - `BatchRunner` 的 entries 只有这一个来源（`ImageSetPanel.cpp:115`），跑的流程是方案里的现行流程（`RunWindow.cpp:1752-1758`）。
- **其它地方都不能用来回测**：内存台账 `HistoryStore` 只留缩略图和 NG 大图，长边 ≤ 640 px（`07适配层/HistoryStore.h:31-32`；`main.cpp:461`）。诊断包只收日志、崩溃文件、方案、标定和 users.json，不含图（`07适配层/DiagBundle.h:3-5`）。

**要动哪里**
- **最可靠的来源是记录库 `runs` 表**，但**没有现成的列举函数**。
- 最近 20 张：`WHERE station=? AND origin='camera' AND image IS NOT NULL AND image_state=1 ORDER BY ts_ms DESC LIMIT 20`。最近一张 NG 再加 `AND ok=0 AND aborted=0`，然后用 `QFile::exists(strDataRoot+'/'+image)` 过滤。
- 建议照 `exportRecordsCsv` 的只读连接写法，在 `10应用/存储` 加一个 `listRecentImages(dbPath, station, n, bNgOnly, strRecipe)`，由组合根注入界面。
- 库关了（`bRecords=false`）时的退路：用公开纯函数 `stationDirName` / `isDayDirName` / `isPersistImageName`（`PersistPolicy.h:40,51,53`）倒序扫 `images/<日期>/<工位目录>/{OK,NG}`。排序要剥掉 OK_/NG_ 前缀再按时间段比。
- 拿到路径后直接组 `ImageSetEntry`（`ImageSet.h:13-18`），nHint 按 OK/NG 目录给。

**风险**
- 缺省只存 NG，所以「最近 20 张」几乎没有 OK 样本，回测有偏（`StorageConfig.h:29`）；OK 图是有损 JPEG（`:33`）。
- 被拒、闸门关、写失败的 NG 没有图（`RecordStore.h:28-31`）。
- 本机回放工位的图在 `images_replay`（`PersistService.cpp:282-283`）。
- 清盘可能在回测途中删掉旧图。
- 换过型后库里混着别的配方的图，要按 recipe 列筛（`RecordStore.cpp:254`）。

## 2. 离线跑一张图到某个节点并取分数

**现状**
- **`LocalFlowRunner` 请求**：Flow 是**值拷贝**，另有 `strStopAfter`（运行到此）、`strOnly`（只跑这一个）、`pFrame`、`comm`、`strCalibration`、`nOnlyInstance`（`07适配层/LocalFlowRunner.h:33-54`）。
- **结果**：`res.bOk` 表示流程走完，`view.bOk` 才是判定（`.cpp:440,445`）。`scalars` 是整张结果表的标量，键是 `节点.字段`（`.h:66-69`；`.cpp:401`）。
- **只跑这一个**：要求上一轮的表同拓扑、同工位、同标定、**同一帧**，换一张图就自动退回「运行到此」（`.cpp:283-309`）。
- **线程**：每个执行器一条 QThread，界面线程只许调 `start()`（`.h:95-108`），HALCON 线程预算是 2（`.h:111`）。实例按 `topologyKey`（节点名 + 类型 + 边，不含参数）缓存，命中时只做 `applyParams`（`.cpp:100-116,252-276`）。
- **执行器一共 3 个**：`BatchRunner` 里一个（全进程只有 `main.cpp:463` 这一个 BatchRunner）、编辑器一个（`FlowEditController.cpp:449`）、模板设置窗口一个（`NodeSetupWindow.cpp:395`）。
- **`BatchRunner`**：
  - `start(flow, station, entries)` 异步、一次一张、忙则拒（`BatchRunner.cpp:74-119`）。
  - 读图 `frameFromFile` 跑在主线程上（`:32-45,100-102`）；通信一律拦截，按工位注入标定（`:115-117`）。
  - **不设 `strStopAfter`**，整条流程都跑（`:113-118`）。
  - `fromLocal` **丢掉了 scalars**，只留 `pDisplay`（`:47-56`；`.h:16-23`）。
- **取分数**：
  - 检查项「分数」的来源键是 `节点.score`，`numMatches≠1` 时是 `节点.scores`；值是全部实例里的最低分（`ShapeMatchTool.cpp:1437-1447`）。
  - **没找到时 score 写 0、检查项为空、状态仍是 Ok**（`:1239,1333-1339`）。
  - `NodeBrief` 里没有分数（`01视觉内核/DisplayPack.h:26-50`）。`ImageSetStats` 已经按来源键聚合（`ImageSetStats.h:13-29`）。
- **候选参数**：`LocalRunRequest` **没有参数覆盖字段**。现成的做法都是直接改请求里那份 Flow 拷贝：
  - 编辑器给 BV 节点加 `showCalipers`（`FlowEditController.cpp:2338-2340`）；
  - 穴位示教用 `cavityTeachFlow` / `prepareTeachParams`（`NodeSetupWindow.cpp:1560-1566`）。
  - 改过的参数在引擎里照样过 `ParamSet::validate`（`FlowEngine.cpp:177,1225`）。底稿可取方案流程，或编辑器的合并视图 `flowForApply`（`FlowEditController.cpp:2336`）。
- **离线跑会训练**：
  - 实例化时第一次 `applyParams` 会训练（`FlowEngine.cpp:181`）。
  - 缓存命中时，trainRequest 变了、refImage/modelFile 变了、或建模输入变了，都会触发 `trainAll`（`ShapeMatchTool.cpp:1170-1213`）。
  - 训练在执行器的工作线程上跑。20 MP 图实测 4–26 秒（`ShapeMatchParams.cpp:188-192`），各向异性缩放可能卡几分钟（`:90-96`）。
  - 同一组参数只训一次，后面各张不再训。

**要动哪里**
- 回测**另建**一个 `BatchRunner` / `LocalFlowRunner`，不复用 `main.cpp:463` 那个。
- 给 `BatchRunner` 加两项：`strStopAfter`，以及「要带回哪些标量键」（`BatchRunner.cpp:113-118,47-56`）。
- 在请求的 Flow 拷贝里做四件事：
  1. 目标节点写入候选键；
  2. 候选 refImage / 掩模存到**独立路径**，modelFile 置空或改到候选目录；
  3. 图像源节点的 source 改成 camera，因为文件/文件夹来源根本不读帧（`ImageSourceTool.cpp:149-158`）；
  4. 要看低分就临时调低 `minScore`，否则低于它的一律记 0。
- A/B 两组参数分两批跑；同一个执行器来回切参数，每切一次都会重训。

**风险**
- **离线训练会写盘**：
  - 形状匹配的资产主干名取 modelFile，没有就取 refImage 去掉扩展名（`ShapeMatchTool.cpp:300-308`）；`train` 一定会写 `<stem>.gshm/.contours.hobj/.model.json`（`:793-847`）。
  - 候选和生产用同一路径时，会直接盖掉生产资产。重启后 `loadModel` 只比建模输入摘要和参考图**路径**（`:1099-1120`），会静默复用候选模型。
  - 灰度/形变匹配只要 modelFile 非空就会写 `.ncm` / `.dfm`（`NccMatchTool.cpp:35-41,75-108`；`DeformableMatchTool.cpp:40-46,104`）。
  - `applyParams` 拿不到运行上下文，`RunContext` 里也没有「试跑」标记（`abi/RunContext.h:9-16`），加字段要升 `kAbiVersion=4`（`abi/ToolPluginAbi.h:22`）。所以只能靠改路径挡住。
- 共享的 `BatchRunner` 一跑完，就把统计无条件灌给判定页和运行画面（`main.cpp:718-728`），逐张结果还会写进图集面板（`ImageSetPanel.cpp:73-79,119-122`）。
- 多帧工位 `frameIndex>0` 时，喂单帧存图会报 BadInput（`ImageSourceTool.cpp:170-173`）。

## 3. 训练入口现状细节

**主界面就地训练的调用顺序**
1. `onPropButton("train")`（`FlowEditController.cpp:2566-2568`）进 `trainInline`。
2. 区域会话进行中或执行器忙，直接拒绝（`:1114-1122`）。
3. `wrapUpActiveRoi`（`:1123`）→ `bvInlineAllowed`（`:1124`）→ `resolveInlineTemplate`（`:1126`）→ `setTarget`（`:1127`）→ `beginBvWorkImage`（`:1132`）。
4. **`trainCurrentNode`**（`:1134`），内部依次：
   - 写闸 "train"（`NodeSetupController.cpp:103-107`）；
   - **`saveWorkingImageAsReference`**（`:115`）：取工作图（`:146`），写到 `<assetPrefix>/<工位>/<节点>[.<模板>].ref.png`，固定名**原地覆盖**（`:159-168,193`；BV 按内容命名，`:181-188`），再 `setParam(refImage)`（`:209`）；
   - 回到 `trainCurrentNode` 判 `bUnchanged`（`:119`）；
   - 非 BV 节点，或 BV 输入没变时，才调 **`bumpTrainRequest`**：读旧值 +1 后 `setParam(trainRequest)`（`:221-246`）。
5. `endBvWorkImage` → `syncInlineEdits`（`:1143`）→ `paramCommitted`（`:1145`）→ `runLocal` 自动运行到此（`:1152`）。

**其它入口**
- 模板设置窗口走同一条链，然后再 `runLocal`（`NodeSetupWindow.cpp:812-831`）。
- 画模型区域：`commitRoi` 先补存参考图，再提交 modelRoi，靠「建模输入变了」重训，**不递增计数**（`NodeSetupController.cpp:430-459`；`ShapeMatchTool.cpp:1183-1191`）。
- 掩模/负区域点「完成」：写 `.mask.hobj` / `.clutter.hobj`，然后 setParam 加 bump（`NodeSetupController.cpp:816-870`；`RegionEditSession.cpp:110-116`）。

**参数键名**

| 工具 | 查找阈值 | 判定阈值 | 角度键 | 分数输出 |
|---|---|---|---|---|
| 形状匹配 | `minScore` 0.5，即 HALCON min_score（`ShapeMatchParams.cpp:62`；`ShapeMatchTool.cpp:404`） | `scoreMin` 0.7（`:128`） | `angleStart` 0 / `angleExtent` 5，查找期，写成 angle_start / angle_end（`:69-70`；`ShapeMatchTool.cpp:400-403`） | `score` / `scores`（`ShapeMatchTool.cpp:281,288`） |
| 灰度匹配 | `minScore` 0.5（`NccMatchParams.cpp:45`） | `scoreMin` 0.7（`:94`） | `angleStart` -30 / `angleExtent` 60，**是建模输入，改了就重训**（`:31,35`；`NccMatchParams.h:49-52`） | `score`（`NccMatchTool.cpp:187`） |
| 形变匹配 | `minScore` 0.5（`DeformableMatchParams.cpp:90`） | `scoreMin` 0.6（`:134`） | `angleStart` / `angleExtent` 是查找期，只有 `angleStep` 进建模（`:38,43`；`.h:60-75`） | `score`（`DeformableMatchTool.cpp:214`） |
| BV 粗定位 | `acceptScore` 0.8（`BvRoughLocateParams.cpp:154`） | 同左 | `trainAngleLow/High` 是区域方式的建模键（`:124-127`）；`searchAngleLow/High` 是几何方式的查找键（`:156-158`）；每个候补和品种模板里还有同名键（`BvRoughModel.h:470-480`） | `score` / `scores`（`BvRoughLocateTool.cpp:133,159`） |

## 4. 版本快照要带哪些东西

**现状：每种工具的模型键和盘上资产**
- **形状匹配**：
  - 模型来源键：refImage / modelFile / trainRequest（`ShapeMatchParams.cpp:469-471`）。
  - 建模输入：modelRoi、mask、clutter、缩放 7 键、层数和对比度、polarity、maxDeformation、原点、杂波、纹理 3 键、轮廓 7 键、templates（`:472-498`），摘要的原像在 `ShapeMatchTool.cpp:209-267`。
  - 多模板每项是 {name, on, refImage, modelRoi, maskFile, clutterFile, origin}（`ShapeMatchParams.cpp:154,443-463`），各模板资产按自己的主干名存（`ShapeMatchTool.cpp:309-318`）。
  - 盘上：ref.png、`.mask.hobj`、`.clutter.hobj`，加上 `<stem>.gshm/.contours.hobj/.model.json`（`ShapeMatchTool.h:120-127`；摘要内容见 `.cpp:417-444`）。
- **灰度匹配**：建模键见 `NccMatchParams.h:49-52`；资产是 `<modelFile 主干>.ncm/.model.json`（`NccMatchTool.cpp:80`），modelFile 为空时只在内存里。
- **形变匹配**：建模键见 `DeformableMatchParams.h:68-75`；资产是 `.dfm` 或 `.dsm`，加 `.model.json`（`DeformableMatchTool.cpp:38,104`）。
- **BV 粗定位**：refImage / modelRoi / geoRoi / maskFile，加 candidates 和 products（`BvRoughLocateParams.cpp:65-83,309,401`）。模型不落盘（`BvRoughLocateTool.h:17`）；训练图和掩模按内容命名，不覆盖也不删（`NodeSetupController.cpp:178-188,831`）。
- **现成可借的 TemplateBundle 不能直接当版本键集**：它按 模型 / 建模 / 负区域 / 原点 四组导出（`TemplateBundle.cpp:54-56,114-115`），**不含「缩放」组**，而缩放 7 键是建模输入（`ShapeMatchParams.cpp:475-477`）。

**撤回时只恢复参数够不够：不够**
- **运行中的工位实例**：trainRequest 用 `!=` 判（`ShapeMatchTool.cpp:1173`），所以退回旧值也会触发重训。但重训读的是参考图**当前的文件**，而非 BV 节点的参考图是固定名原地覆盖的，结果就是「新图配旧参数」。现有的「取消」正是这样，界面自己也写明了「已存的参考图不会退回」（`NodeSetupWindow.cpp:385-388`；`ParamSnapshots.h:33-37`）。
- **重启或重装后的新实例**：第一次 applyParams 走 `loadModel`，只比建模输入摘要和参考图路径（`ShapeMatchTool.cpp:1099-1120`）。路径和框都没变时，盘上那份新模型会被静默当成旧版本。灰度/形变匹配的 `loadAssets` 连摘要都不比（`NccMatchTool.cpp:111-137,168-171`）。
- **BV**：摘要里含训练图路径（`BvRoughLocateTool.cpp:181`），内容命名下只退参数就能用旧图重训（`:504-506`），前提是旧文件还在。

**要动哪里**
- 快照 = 参数（modelSource ∪ modelBuildInputs 的键集，加查找/判定阈值）+ 文件拷贝（ref / mask / clutter，以及模型三件或 `.ncm` / `.dfm`）。
- 撤回顺序：先拷回文件 → 用 `setParams` 一批写回参数 → trainRequest **单调 +1**（不要写回旧值）。
- 归档点插在三处之前：训练（`NodeSetupController.cpp:115`）、画模型区域（`:443`）、掩模/负区域完成（`:816`）。

**风险**
- `importTemplate` 同样是「拷到固定名 + 按包里的值写回 trainRequest」（`TemplateBundle.cpp:200-242`）。包里的计数恰好等于现值、框又没变时，工位不会重训。
- 配方「另存为」只拷参数里引用到的 `assets/…` 文件（`RecipeManager.cpp:199-215,246-282`），版本目录不会跟着走。templates JSON 里的路径要一起改写。

## 5. 审计与权限

**现状**
- `setParam` 每次都记一条 `参数 工位/节点.键`，从旧值到新值都过 `auditValueText`；cavities / products 记摘要（`Solution.cpp:282-295`）。`setParams` 可以合成一条（`:329-341`）。走 `Audit::record`，用户名由上下文补（`Audit.h:12-18`；`main.cpp:1108`）。
- 训练一次记两条：refImage 固定名时记成 A→A，**看不出图换了**；trainRequest 记 N→N+1（`NodeSetupController.cpp:209,236`）。
- **权限**：`EditParams` 只在 `PropertyModel::commit` 和编辑器若干处核（`PropertyModel.cpp:213-216`；`FlowEditController.cpp:1228,1405`）。**训练链直接写 `Solution::setParam`，不核 EditParams**（`FlowEditController.cpp:1109-1153`），只靠进调机态的 `EnterSetup` 间接挡（`RunWindow.cpp:381`）。工程师除用户管理外全有（`Capability.cpp:29-31`）。配方文件操作要 `ManageRecipe`（`RunWindow.cpp:682`）。
- **试跑拦不住训练写资产**：TrialComm 只拦经 ICommAccess 的对外输出，明写「形状匹配训练写资产（试跑今天就会写）」不在拦截范围（`TrialComm.h:15-16`）。

**要动哪里**
- 归档和撤回用 `setParams` 合成一条审计（例如「版本 v3→v2」），把文件 MD5 写进审计文本。
- 回测、归档、撤回入口加 `PermGuard::require(EditParams)`。

**风险**
- 审计里没有文件内容指纹，事后对不上用的是哪张参考图。
- 回测写资产不留审计。

## 6. 方案保护的界面入口

**现状**
- **进调机态的路径**：
  - 顶栏 `appModeToggled` → `require(EnterSetup)`，不过就拨回 → 记审计「调机态（手动）」→ `AppMode::setMode`（`RunWindow.cpp:379-395`）。
  - BV 改模板入口 `openBvTemplateEditor`：两道权限都过才 setMode（`:972-992`）。
  - 启动时按上次的态恢复，随后 `enforceModeForRole` 核身份（`:503-512,1509-1526`），换人时也会触发（`:131`）。
  - Debug 夹具另有一处（`main.cpp:1166`）；动作级的第二道闸是 `guardSetupOnly`（`RunWindow.cpp:1500-1507`）。
  - `setMode` 会落盘，`forceMode` 不落盘（`AppMode.h:35-39`）。
- **登录框不能直接拿来问方案密码**：`LoginDialog` 绑死了 `UserStore`（有用户下拉，`onTry` 调 `verify`），静态 `login` 成功后还会调 `PermGuard::login`（`LoginDialog.h:15-36`；`LoginDialog.cpp:16-52,61-82`）。要么抽一个「只有口令框 + 校验回调」的变体，要么另写小框。`ChangePasswordDialog`（输两次 + `newPasswordProblem`）可以借（`ChangePasswordDialog.h:13-25`；`PasswordPolicy.h:13-20`）。
- **PBKDF2**：`static QByteArray UserStore::pbkdf2(const QByteArray& baPassword, const QByteArray& baSalt, int nIterations, int nLength = 32)`，声明在 `08权限/UserStore.h:54-56`，实现在 `UserStore.cpp:59-77`。
  - 盐是 16 字节 `QRandomGenerator::system`，迭代 10000 次（`:79-85`）。
  - 它编进 quartz_ui（`09界面/CMakeLists.txt:487-502`），01 内核和宿主 DLL 用不到。
  - `verify` 用的是普通字符串比较，不是常量时间（`:112-120`）。
- **系统设置窗口没有方案级设置页**：它是机器级的，只读写 AppSettings，子功能都靠组合根注入函数（`SettingsDialog.h:2-4,17-24`；`main.cpp:1005-1038`）。最接近方案级的是「配方管理」对话框：另存为 / 重命名 / 删除 / 对比，入口过 `guardSetupOnly` 和 `ManageRecipe`（`RunWindow.cpp:677-684,689-721`）。

**要动哪里**
- 「保护方案 / 改密码 / 移除保护」三颗按钮放进配方管理那一行，或在 SettingsDialog 照 `setStorageFn` 注入一颗（`SettingsDialog.h:24`）。
- 口令校验挂在三处：顶栏 require 之后、BV gate 之后、modeChanged / `enforceModeForRole` 兜底（未解锁就 `forceMode(Run)`）。
- 「本会话已解锁」标记在换型（`RunWindow.cpp:515`）和换人（`:131`）时清掉。

**风险**
- 只挂顶栏一处，会漏掉 BV 改模板入口和启动恢复这两条路。
- 直接复用 `LoginDialog` 会附带 `PermGuard::login`，方案口令和账号登录会混在一起。
- 闲置降权会先 reject 开着的模态框（`main.cpp:1067`），问口令的框也会被关掉。
