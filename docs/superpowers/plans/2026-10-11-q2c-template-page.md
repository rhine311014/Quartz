# Q2c 模板制作页、训练统一入口、模板版本与回测、对位模板、方案保护 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans（本计划按任务粒度写：接口、文件、用例名与验收写全，代码在执行时按测试先行写——
> 设计是权威，计划是它的论证；偏离一律在台账记 Ruling）。

**Goal:** 调机态加「模板制作」子页：一处列出全方案要训练的东西，图上改模型框 / 掩模 / 原点，训练出候选后自动回测、通过才生效并留版本、可一键撤回；对位 Mark 按品种；工作台的训练入口全部转来这里；方案可加密码保护。

**Architecture:** 纯逻辑放 `src/09界面/模板制作/`（能力表、清单、条目读写、候选、页面控制器）、`src/01视觉内核/模板版本/`（版本清单）、`src/07适配层/TemplateEval`（离线评估与回测作业，专用执行器自带线程）、`src/10应用/存储/RecentImages`（记录库只读查询）、`src/08权限/SolutionLock`（口令哈希）；部件只摆与转发；外部服务一律经钩子注入，控制器用例全驱动。

**Tech Stack:** C++20、Qt 6.10（Widgets、Sql）、HALCON 26、doctest。

**Spec:** `docs/superpowers/specs/2026-10-11-quartz-q2c-template-page-design.md`

## Global Constraints
- 注释 `// 20261011 ZJH …` 中文逐行；成员 `m_` + 类型前缀；文件名全仓唯一；日志 / 审计串标 `// i18n: skip`，界面串 tr()。
- 改了就生效、就地（主窗口内）不弹窗；例外：方案口令输入框（模态，ADR 0009）。
- 写方案一律走 `Solution::setParam / setParams`（校验、钳位、热更新、审计同一条路）；一次生效 = 一批写。
- 候选与版本文件**从不覆盖**已有文件；产线资产主干名与候选不撞。
- 回测 / 评估只在专用执行器的工作线程上跑；界面线程不读大图、不训练。
- 预览条（原生 HALCON 窗口）只在启动时换父一次；窗口最小尺寸不得变大；装运行时文字的标签用 ElidedChip。
- 界面子进程用例：设置作用域 + IniFormat 临时目录 + Paths::setRoot 临时根；`std::_Exit` 收尾。
- 全目标构建 0 警告；全量两遍；i18n check 0、两份 .ts 零未完成；节点健康 PASS。

## Review Focus
1. 生效不卡产线、不碰产线资产：候选离线训练只写候选主干；单模板形状匹配产线换参先读盘；多模板生效时平键同步（否则工作台一次镜像就把刚生效的模板改回去）；BV 经 editSlot 写槽。
2. 回测判据在真实样本上可用：缺省只存 NG 的库（NG 图里常没有 Mark）首次训练与重训都能过，只有「旧版本找得到、新版本找不到」才拦；样本文件被清盘删了、库没开、只有回放图时都有话说、不崩。
3. 撤回：文件被改 / 删时拒绝并点名；撤回后线上识别正确；撤回不新增版本、不卡产线。
4. 保护闸：顶栏、BV 改模板入口、启动恢复、换人、生产态开模板设置窗口、配方对比 / 推送全拦住；生产装载 / 无头不问；换型与换人后重新上锁；口令不进审计与日志。
5. 版面与生命周期：工作台 ⇄ 模板制作 ⇄ 生产态、换工位 / 换型，部件不丢不叠、预览条不换父；回测进行中换页 / 换型 / 退出不崩（作业线程收尾、候选文件清掉）。

---

### Task 1: 形状匹配换参先读盘；界面模板条目带原点
**Files:** Modify `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`（applyParams 建模输入分支）、`src/09界面/节点设置/TemplateList.h/.cpp`（TemplateItem.origin）；Test `src/tests/TestShapeMatchReuse.cpp`（新）、`src/tests/TestTemplateList.cpp`（补）；CMake tests 登记。
**Produces:** 单模板、参考图路径与建模输入**同时**变时先 `loadModel()`（摘要 + 参考图路径都对才用），否则照旧 `trainAll`；只改建模输入（路径不变）行为不变。`TemplateItem{…, bool bHasOrigin; double dOriginRow, dOriginCol}`，键 `origin:{row,col}`，序列化键序 name/on/refImage/modelRoi/maskFile/clutterFile/origin，缺省不写。
**Tests:** 「另一实例先建好候选模型、删掉候选参考图后产线实例换参不报错且找得到」；「只改模型框（路径不变）照旧重训：删掉参考图后换参报错」；原点往返逐字稳定、没有原点不写键、mirrorFlatInto 保留原点、与算子认的键集逐字相同（7 个）。

### Task 2: 训练能力表与清单条目（纯函数）
**Files:** Create `src/09界面/模板制作/TrainKinds.h/.cpp`、`TemplateEntries.h/.cpp`；Test `TestTrainKinds.cpp`、`TestTemplateEntries.cpp`；CMake（09界面源与 include、tests）。
**Produces:**
- `enum class TrainKind { None, Template, BvSlot, Counter, Package }`；`struct TrainKeys { QStringList lstLive, lstModel, lstThreshold; QString strScore, strScores, strRoiKey, strMaskKey; bool bOrigin=false; }`
- `TrainKind trainKindOf(const QString& strType, const QVector<abi::ParamSpec>& specs)`（BvRoughLocate → BvSlot；有 refImage → Template；有 trainFolder + finishRequest → Counter；有 modelDir → Package）
- `TrainKeys trainKeysOf(const QString& strType, const QVector<abi::ParamSpec>& specs)`（已知类型查表，未知 Template 类型保守取交集）
- `struct TemplateEntry { TrainKind eKind; QString strStation, strNode, strToolType, strTemplate, strGroup, strLabel; int nTemplate=-1, nProduct=-1, nSlot=0; QString key() const; QString fileKey() const; }`
- `QVector<TemplateEntry> templateEntries(const vision::Solution&, const vision::ToolRegistry&, int nProduct)`（nProduct = 装配按品种条目按哪个品种列）；`QStringList assemblyProductNames(const vision::Solution&)`；`int assemblyCurrentProduct(const vision::Solution&)`
**Tests:** 能力表逐键核插件规格（键在、类型对：形状 / 灰度 / 形变 / BV / 差分 / 三个深度学习）；检测工位按流程顺序列、多模板逐份、None 不列、Counter / Package 列；装配工位按位置表顺序「位置1 · 目标 · 点1」、不分品种一条模板 0、按品种按所选品种列模板 0 + 已配候补；键稳定（同输入同键）、文件键净化（`/ : * ? " < > |` 与空白）、中文保留；空方案空表不崩。

### Task 3: 条目读写
**Files:** Create `src/09界面/模板制作/TemplateAccess.h/.cpp`；Test `TestTemplateAccess.cpp`。
**Consumes:** Task 1 TemplateItem（origin）、Task 2 TemplateEntry / TrainKeys、`BvTemplateEditor`（selectTarget / mirror / productSets / createSlot / copyProduct）。
**Produces:** `QVariantMap readEntryModel(const vision::Solution&, const vision::ToolRegistry&, const TemplateEntry&)`；`QVariantMap readEntryLive(...)`；`double passThreshold(const vision::Solution&, const vision::ToolRegistry&, const TemplateEntry&)`；`bool writeEntryModel(vision::Solution*, const vision::ToolRegistry&, BvTemplateEditor*, const TemplateEntry&, const QVariantMap& model, QString* pErr)`；`bool writeEntryLive(同上, const QString& strKey, const QVariant& value, QString* pErr)`。
**Tests:** 单份写节点键；多模板只换第 i 份、其余逐字不变、平键属于第 i 份时同批跟上、不属于时不碰；单份 / 多模板一次只入队一批参数；BV 不分品种写顶层；BV 按品种写 (p,j) 后 products 里那一份变了、editSlot 记成它、缓冲与它相等；查找期键写进 BV 槽而不是顶层；门限 = max(minScore, scoreMin)（BV = acceptScore）。

### Task 4: 模板版本库
**Files:** Create `src/01视觉内核/模板版本/TemplateVersions.h/.cpp`；Test `TestTemplateVersions.cpp`；CMake（01 源与 include）。
**Produces:** `struct TemplateFileRef { QString strPath, strMd5; }`；`struct TemplateVersion { int nVersion=0; qint64 nTimeMs=0; QString strUser, strNote, strKind; QVariantMap params; QVector<TemplateFileRef> files; QJsonObject backtest; }`；`class TemplateVersionStore { TemplateVersionStore(QString strRecipesDir, QString strAssetPrefix); QString manifestPath(const QString& station, const QString& fileKey) const; bool load(station, fileKey, QVector<TemplateVersion>*, QJsonObject* pLastBacktest, QString* pErr) const; bool append(station, fileKey, TemplateVersion* pV /*填号*/, QString* pErr); bool setLastBacktest(station, fileKey, const QJsonObject&, QString* pErr); }`；`bool sameModelParams(const QVariantMap&, const QVariantMap&)`；`int onlineVersion(const QVector<TemplateVersion>&, const QVariantMap& current)`；`QString fileMd5(const QString& strAbs)`；`bool verifyVersionFiles(const TemplateVersion&, const QString& strRecipesDir, QString* pWhy)`。
**Tests:** 追加 / 读回往返；号递增（删版不复用）；文件坏了 load 报错不当空；不存在 = 空表；线上 = 最新一个相同的；805 与 805.0、ROI 键序不同判相同；指纹核对：缺文件 / 改过内容点名；清单路径中文可用、非法字符替换；原子写（写一半的临时文件不影响旧清单）。

### Task 5: 候选
**Files:** Create `src/09界面/模板制作/TemplateCandidate.h/.cpp`；Test `TestTemplateCandidate.cpp`。
**Consumes:** Task 2–4。
**Produces:** `struct TemplateDraft { bool bRoi=false; QVariantMap roi; bool bMask=false; bool bMaskCleared=false; HalconCpp::HRegion hoMask; bool bOrigin=false; double dOriginRow=0, dOriginCol=0; QVariantMap modelParams; bool dirty() const; }`；`struct CandidateImage { HalconCpp::HImage hoImage; QString strSourceFile; QString strLabel; }`；`struct CandidateBuild { QVariantMap model; QStringList lstWritten; QString strTag; }`；`bool buildCandidate(const TemplateEntry&, const TrainKeys&, const QVariantMap& onlineModel, const TemplateDraft&, const CandidateImage&, const QString& strRecipesDir, const QString& strAssetPrefix, int nVersion, const QDateTime& now, CandidateBuild*, QString* pErr)`；`void discardCandidate(const CandidateBuild&, const QString& strRecipesDir)`（连同参考图主干派生的 `<主干>.*`）；`bool originOffset(const QVariantMap& roi, const HalconCpp::HRegion* pMask, double dRow, double dCol, double* pRowOff, double* pColOff)`；`QStringList candidateFiles(const CandidateBuild&)`。
**Tests:** 命名带标签、同名已存在报错不覆盖；有源文件就拷（字节相同）、没有写 png；掩模没改沿用、改了写新名、清空置空；单模板原点 = 相对训练域重心的偏移；多模板原点写 origin；BV 参考图按内容命名；丢弃删干净（含派生模型文件）、不碰别的文件；形状匹配候选 modelFile 置空。

### Task 6: 最近生产图
**Files:** Create `src/10应用/存储/RecentImages.h/.cpp`；Test `TestRecentImages.cpp`。
**Produces:** `struct RecentImage { QString strPath; bool bOk=false; qint64 nTsMs=0; QString strOrigin; }`；`QVector<RecentImage> listRecentImages(const QString& strDbPath, const QString& strDataRoot, const QString& strStation, const QString& strRecipe, int nMax, bool bNgOnly, QString* pErr)`（只读独立连接、连接名唯一、用完 removeDatabase）。
**Tests:** 新到旧；按工位与配方筛；image_state ≠ 1 不要；文件不在跳过且不占名额；只要 NG；库不存在返回空并说原因；与写端同时开不互锁。

### Task 7: 离线评估与回测作业
**Files:** Create `src/07适配层/TemplateEval.h/.cpp`、`src/07适配层/BacktestJudge.h/.cpp`；Test `TestBacktestJudge.cpp`（纯）、`TestTemplateEval.cpp`（真形状匹配插件 + 合成图）。
**Produces:**
- `struct EvalTarget { vision::Flow flow; QString strStation, strNode, strCalibration; QVariantMap overrides; QString strScoreKey, strScoresKey; double dThreshold=0.5; QString strFloorKey; double dFloor=0.2; }`；`struct EvalOutcome { bool bRan=false; bool bFound=false; double dScore=0; QString strError; RecordView view; }`
- `vision::Flow prepareEvalFlow(const vision::Flow&, const QString& strNode, const QVariantMap& overrides)`（全部图像源改相机来源）
- `class ITemplateEvaluator { public: virtual ~ITemplateEvaluator(); virtual EvalOutcome evaluate(const EvalTarget&, const HalconCpp::HImage&) = 0; }`；`class LocalTemplateEvaluator : public ITemplateEvaluator`（自带 LocalFlowRunner，runSync 在调用线程上跑；调用线程设 HALCON 线程预算）
- `struct BacktestSample { QString strPath; bool bOldRan=false, bOldFound=false; double dOld=0; bool bNewRan=false, bNewFound=false; double dNew=0; QString strError; }`；`struct BacktestInputs { bool bHasOnline=false; double dThreshold=0; EvalOutcome train; QVector<BacktestSample> samples; QVariantMap roi; bool bHasMask=false; HalconCpp::HRegion hoMask; QString strWhat; bool bStopped=false; }`；`struct BacktestResult { bool bPass=false, bStopped=false; QString strReason, strSummary; int nSamples=0, nNewFound=0, nOldFound=0; double dMin=0, dMean=0, dTrainScore=0; QStringList lstRegressed; QJsonObject toJson() const; }`；`BacktestResult judgeBacktest(const BacktestInputs&)`；`QString explainTrainFailure(const QVariantMap& roi, bool bHasMask, const HalconCpp::HRegion& mask, const QString& strWhat)`
- `class TemplateBacktestJob : public QObject`（自己的线程；`start(EvalTarget online, EvalTarget candidate, CandidateImage train, QStringList samples)`；`stop()`；信号 `progress(int nDone, int nTotal)`、`finished(BacktestInputs)`；析构等线程收尾）
**Tests（判据）:** §6.3 表每一行；原因次序；首次训练 / 没有样本 / 停止的话；退步点名前 3 张。**（评估）:** 线上模型与候选在同一张合成图上的分数；候选框在空白处 → 训练图找不到；候选只写候选主干（产线主干文件指纹不变）；停止在两张之间生效；图像源是文件夹来源的流程也喂得进帧；读坏图记错误不崩。

### Task 8: 页面控制器
**Files:** Create `src/09界面/模板制作/TemplatePageController.h/.cpp`；Test `TestTemplatePageController.cpp`（假评估器、真方案与注册表、临时 recipes 目录）。
**Consumes:** Task 2–7。
**Produces:** `enum class TplImageSource { Train, Current, LatestNg }`；`enum class TplTool { Box, Mask, Origin }`；`struct TemplatePageHooks { std::function<QStringList(const QString& station, int nMax, bool bNgOnly)> fnRecentImages; std::function<abi::FramePtr(const QString& station)> fnCurrentFrame; std::function<bool(Capability)> fnPermit; std::function<QString()> fnUser; std::function<QString()> fnRecipesDir; BvTemplateEditor* pBv=nullptr; std::function<ITemplateEvaluator*()> fnEvaluator; }`；`class TemplatePageController : public QObject`：`refresh()`、`select(const QString& key)`、`setProduct(int)`、`setImageSource(TplImageSource)`、`setTool(TplTool)`、`onRoiDrawn/onRoiEdited(const QVariantMap&)`、`onMaskFinished(const HalconCpp::HRegion&)`、`onOriginClicked(double, double)`、`discardDraft()`、`train()`、`stop()`、`revertTo(int)`、`copyToProducts()`、`splitByProduct()`、`addTemplate()`、`removeTemplate()`、`setLive(const QString& key, const QVariant&)`、`counterAction(const QString& key)`；读：`entries()`、`current()`、`draft()`、`versions()`、`lastBacktest()`、`statusText()`、`pillOf(const QString& key)`、`busy()`；信号 `changed()`、`imageReady(HImage, RecordView)`、`progress(int,int)`、`message(QString, int level)`。
**Tests:** 缺省图像来源（有训练图选训练图）；草稿改了标「已改未训练」、放弃回线上；训练通过：一批写参数、清单 v1（原有）+ v2、审计一条、线上 = v2、候选文件留着；不过：参数不动、候选文件删光、lastBacktest 记下、提示原因；停止：同不过但话不同；撤回：参数回去、不新增版本、审计；指纹不对拒撤回；查找期参数立刻写、不出版本；拷给其他品种：每个品种一版；按品种分开：装配全部品种各一份；多模板新增是草稿、训练通过才进清单；删到只剩一份拒绝；没权限什么都不动并提示；回测进行中再点训练被拒。

### Task 9: 模板制作页部件、调机子页切换、组合根、主干按品种
**Files:** Create `src/09界面/模板制作/TemplatePage.h/.cpp`；Modify `src/09界面/运行画面/TopBar.h/.cpp`（调机态「工作台 | 模板制作」两段，取代「模板设置」键）、`RunWindow.h/.cpp`（子页状态、placeSetupLayout 分支、换工位 / 换型 / 换模式同步）、`src/10应用/main.cpp`（评估器、最近图片、当前帧、权限、用户、BV 编辑器、装配品种）、`src/01视觉内核/装配/AsmStepCore.cpp`（按品种取模板）；Test `TestTemplatePageUi.cpp`（子进程场景 + 截图）、装配用例补一条。
**Tests:** 子进程：进调机态 → 点「模板制作」→ 三栏都在、清单分组对；选条目 → 中图有图、右栏有版本；换「当前帧」→ 状态行变；拖框 → 「已改未训练」；训练（假评估器通过）→ 右栏出 v2、「线上」、撤回键；回「工作台」→ 工作台部件都回来、预览条没换父；窗口最小尺寸 ≤ 1600×900；截图 `docs/superpowers/screenshots/2026-10-11-q2c-template-page.png`。装配：按品种的 Mark 按当前品种取模板（端口收到的 nProduct = 当前品种），不分品种仍 −1。

### Task 10: 训练统一入口
**Files:** Modify `src/09界面/编辑器/FlowEditController.h/.cpp`（train / editMask / editClutter 与差分比对计数按钮 → `templatePageRequested`；没建模卡片双击；框选条滤掉模型区类 ROI）、`RunWindow.cpp`（切页、选中、按下工具）；Test 扩 `TestTemplatePageUi.cpp` 场景。
**Tests:** 属性面板点「训练」→ 切到模板制作页、选中该节点条目、工具 = 模型框；「编辑掩模」→ 工具 = 掩模；多模板节点选中的是平键那一份；框选条没有形状匹配的「模型区域」、仍有「搜索区域」；差分比对「训练」也转过来。

### Task 11: 方案保护
**Files:** Create `src/08权限/SolutionLock.h/.cpp`、`src/09界面/登录/ProtectionDialogs.h/.cpp`、`docs/adr/0009-solution-protection-not-encryption.md`；Modify `RunWindow.cpp`（进调机态闸、BV 改模板入口闸、启动 / 换人兜底、生产态开模板设置窗口闸、配方对比 / 推送闸、配方管理加「保护」键、标题后缀）、`TopBar` / `EditorToolBar`（「（已保护）」）、`main.cpp`（解锁状态随换型 / 换人清）；Test `TestSolutionLock.cpp`、扩 `TestTemplatePageUi.cpp` 保护场景。
**Produces:** `QJsonObject makeProtection(const QString& strPassword)`；`bool verifyProtection(const QJsonObject&, const QString& strPassword)`；`bool isProtected(const vision::Solution&)`；`QString protectionId(const vision::Solution&)`；`bool setProtection(vision::Solution*, const QString& strPassword, QString* pErr)`；`bool clearProtection(vision::Solution*, const QString& strPassword, QString* pErr)`；`class SolutionUnlocks { bool unlocked(const QString& id) const; void markUnlocked(const QString& id); void clear(); }`；`QString protectionPasswordProblem(const QString&)`（至少 4 位）。
**Tests:** 哈希往返、错口令、改了盐 / 迭代 / 算法名拒、空口令拒；常量时间比较对长度不同不提前返回；保护随方案 JSON 往返、配方格式合成后还在、另存为带着；子进程：受保护方案点「调机」→ 弹口令框（测试注入口令）→ 错的留在生产态、对的进调机态；换型后再上锁；启动恢复调机态被强制回生产态；审计里没有口令原文。

### Task 12: 收尾
**Files:** `resources/i18n/quartz_en.ts`（及中文 .ts）、`CONTEXT.md`（模板制作页、模板版本、线上版本、回测、方案保护）、`DEVLOG.md`、`HANDOFF.md`、`docs/superpowers/specs/2026-10-11-quartz-q2c-rulings.md`（台账导出）。
**Steps:** 译文与术语；闸门（全目标 0 警告、全量两遍、i18n 0、节点健康）；整分支评审（最强模型、新上下文）；修正轮（严重 / 重要逐条 RED→GREEN）；裁定文档；本地合并 main（--no-ff，不推送）；删工作树与分支。
