# Quartz CPK 统计设计（2026-11-09）

## 1. 起因与用户拍板

- 11-09 14:08，用户说「还要增加 CPK 统计功能」。
- 14:1x 第一轮问答，四项都选了最全的那档：
  - 统计对象：对位结果、检测项、测量工具输出，三类都要。
  - 在哪看：生产画面常驻、独立统计页、导出报表，三处都要。
  - 数据：存盘，按时间段算。
  - 规格限：在 CPK 页单独填，与判 OK/NG 的公差分开。
- 14:2x 第二轮：
  - 规格存在**配方**；统计项清单存在**方案**，全配方共用。
  - 班次：两班，可改，最多三班。缺省白班 08:00–20:00、夜班 20:00–08:00。
  - 导出 CSV。
  - P1–P4 连续做完，最后一次交测。

## 2. 现状（11-09 摸底，路径相对 src/）

- **记录库**：`10应用/存储/RecordStore`，SQLite 文件 `<数据根>/db/records.sqlite`。
  - 写入：单写线程（AsyncSink）。保留期缺省 30 天（`StorageConfig::nRecordDays`），闲时分块修剪。
  - 表 `runs`：`ts_ms, day, station, recipe, part_no, ok, items TEXT, fails, skips, …`，`kSchemaVersion = 1`。
  - `recipe` 列装的其实是**方案名**（`SolutionAssembler.cpp:252`）。
  - `items` 是检查项 JSON 数组，键为 `n` 节点、`i` 名、`s` 来源、`v` 值（NaN 存 null）、`lo` / `hi`、`u`、`ok` 等（`RecordStore.cpp:40-69`）。
  - 索引 `runs_station_ts(station, ts_ms)`。
  - 只读读者：`RecordExport::exportRecordsCsv`（按日 + 工位）、`RecentImages`。
- **检查项**：`abi::CheckItem{strNode, strName, strSource（"节点.字段"）, dValue, dMin, dMax, strUnit, bOk, nInstance, bCavity, …}`。不限一侧用 ±1e9（`kUnlimited`）。
- **工具输出**：
  - 在结果表里，键为 `<节点>.<字段>`。
  - 设成检查项的进 `items`。
  - 开放结果（`ExposedValue`，`RecordView::vecExposed`）不落盘。
- **对位结果**：
  - `AsmVarsData::poseProduct / poseResidual` 只留最近一次（vars.json）。
  - 贴合残差：`AsmTriggerHub::m_vecResiduals` 只留最近 50 件，只在内存里，来自 OK 的复检 / 全流程完成（`AsmTriggerHub.cpp:537-539`）。
  - 复检节点出 `dX, dY, dD`（`AsmToolsSteps.cpp:437-444`）；完成结构是 `AsmCompletion::poseDev`。
  - 以上都**不是检查项**，不进 `items`。装配工位也有 `runs` 行（origin = file），但没有这些数。
- **SPC**（`09界面/统计/`）：
  - `SpcMath` 算 Cp / Cpk（组内 σ̂ = MR̄ / 1.128，中心为基线）、Pp / Ppk（整体样本 σ，n−1，中心为整体均值），支持单侧规格，带 I-MR 与 Nelson 判异。
  - `SpcStore` 只在内存里（50 点基线、2000 点缓冲）；`SpcPanel` 出厂隐藏。
  - **本设计复用 SpcMath 的能力计算与 SpcChart，不另写一套。**
- **右栏页签**：`uiSideTabsPages`（`布局/UiDoc.cpp:270-280`）收 `kTplStatus, kHistory, kAlarm, kChecks` 里这个视图没单独摆的；`SideTabsPanel::adopt`。
- **系统页**：`SystemSettingsPage` 的 `enum Section {General, Storage, Users, Logs}` 写死。
- **导出**：`RecordExport` 写 UTF-8 BOM CSV（`csvField`）。

## 3. 概念

- **统计项**（`CpkItem`）：一条要算能力的值。存在**方案**。字段：
  - `strId`：稳定 id，改名不丢规格。
  - `strStation`：工位。
  - `eKind`：`CheckItem` / `ToolField` / `Assembly`。
  - `strKey`：取值的键。
    - 检查项：节点 + 检查项名，与 `items` 里的 `n` + `i` 对应。分穴的项按穴位号再分（`nInstance`），P1 先合并全部穴位，与 SPC 的「全部穴位合并」口径一致。
    - 工具字段：`<节点>.<字段>`。
    - 对位：固定一组键，`asm.dx / asm.dy / asm.dtheta`（本件产品偏差 P），`asm.res.x / asm.res.y / asm.res.theta`（贴合残差），`asm.rck.dx / asm.rck.dy / asm.rck.dd`（复检偏差）。最终名字以实现时读到的结构为准，写进本文。
  - `strName`：显示名，缺省按来源拼。
  - `strUnit`：单位。
- **规格**（`CpkSpec`）：存在**配方**（`RecipeDoc::extra` 下一键，按统计项 id 索引）。字段：
  - `USL`、`LSL`：可只填一侧。
  - `Cpk 门槛`：缺省 1.33。
  - 配方里没填 = 只出 n / 均值 / σ，Cpk 写「未填规格」。
- **能力数字**：n、均值、σ_within（MR̄ / d₂）、σ_overall（n−1）、Cp、Cpk、Pp、Ppk、最小、最大、超规格件数。
  - 时间段统计的中心一律取这段的均值，Cpk 与 Ppk 只差 σ 的口径。
  - n < 30 时数字照出，状态写「样本少」，用灰色，不标红。
  - Cpk < 门槛标红；规格无效（LSL ≥ USL）提示。
- **P1 定（存放与名字）**：
  - 数据层在内核 `01视觉内核/CpkConfig.h`：`vision::CpkItem`、`vision::CpkSpec`、`CpkSpecMap`（id → 规格，QMap 键序固定）。
  - 统计项存 **`StationDef::extra["cpkItems"]`**（数组；随流程文件存、全配方共用；工位改名跟着走、删工位一起没）。
    每条 `{id, kind, node, key, name?, unit?}`；`kind` = `check` / `field` / `asm`；`strStation` 不存盘，读出时按所在工位填。
    检查项：`node` = items 的 `n`，`key` = items 的 `i`。读不出的条目（新版本的 kind、没 id）跳过、写回时原样留在末尾；对象里不认识的键进 `extra` 原样往返。
  - id = `c` + 8 位十六进制随机串（`newCpkItemId`，与方案里的统计项、规格键都不撞）。不用「最大号 + 1」：删掉再加会复用旧号，别的配方给旧号填的规格会挂到新那一条上。
  - 规格存 **`RecipeDoc::extra["cpkSpecs"]`**：`{id: {lsl?, usl?, target}}`，不限的一侧不写（内存里 ±1e9 哨兵，同 CheckItem / SpcMath）；门槛不是正数按 1.33。
    运行期合成方案里在 **`Solution::extra["cpkSpecs"]`**：`composeSolution` 从配方带进来（配方没有就删旧值，同 assetDir）、`saveSolutionFile` 以内存为准写回配方（有写、清空删）、
    `flowDocOf` 不进流程文件、`extractRecipe` 带上（另存为新配方照这份起步）。老的整份方案没有两层，就在它自己的顶层。
  - 撤销：两个键都**不算结构**——`Solution::applySnapshotStep` 比结构时去掉它们（`cpkStripForStructure`），只差参数 / CPK 的一步走热更新那一支、只换回这两个键（`applyCpkStep`），不重装产线。
  - 能力计算 `09界面/统计/CpkStats.h` 的 `computeCpk`：薄包装 `computeLimits`（中心 = 这段均值、σ_within = MR̄/d₂）+ `computeCapability`（单边口径照旧）；
    规格无效时两侧按不限交给它（不出负 Cp）。状态先后：没有数据 → 未填规格 → 规格无效 → 样本少（n < 30）→ 低于门槛 / 达标；
    σ = 0（常数序列）时 Cpk / Ppk 不显示，全在规格内算达标、有超规格的算低于门槛。超规格不含等于限值。
  - 取值：节点 + 检查项名都对上；同一项在一件里出现几次（分穴 / 逐个）按出现先后全部合并；库里 `v` 为 null、运行时值不是有限数都跳过。
- **P2 定（三类统计项）**：
  - `kind = field`（工具字段）：`node` = 节点名、`key` = 字段名；取值的键 = `节点.字段`（同结果表的键，`cpkFieldValueKey`）。
    存盘多一个可选键 `since`（加进来那一刻的墙钟毫秒，`CpkItem::nSinceMs`）：工具字段只存选进统计项之后的件，页签状态写「从 HH:MM 起有数据」、设置页提示行同说。
    `name` 存加进来时候选的显示字（「节点 · 字段显示名」，按当时界面语言）。
  - `kind = asm`（对位结果）：`node` 空、`key` 是下面九个固定键之一（`CpkConfig.h` 的 `kCpkAsm*`，**改名 = 改库格式**）；`name` 不存，显示名按界面语言现取（`cpkAsmKeyName`）。

    | 键 | 显示名 | 单位 | 取自（对位工位结果表） | 哪些件有 |
    |---|---|---|---|---|
    | `asm.dx` / `asm.dy` / `asm.dtheta` | 产品偏差 ΔX / ΔY / Δθ | mm / mm / ° | 超限与精度判定 `dX / dY / dD`（换算过轴向的输出版，同 PLC 回复、`AsmVarsData::poseProduct`） | 只「计算」那一件（全流程走闭环，闭环里的「最后偏差」是收敛余量、不是来料偏差，不记） |
    | `asm.rck.dx` / `asm.rck.dy` / `asm.rck.dd` | 复检偏差 X / Y / D | mm / mm / ° | 复检 `dX / dY / dD`（`AsmCompletion::poseDev`） | 每次复检（复检、全流程有复检段），**含超容差判 NG 的那一件** |
    | `asm.res.x` / `asm.res.y` / `asm.res.theta` | 贴合残差 X / Y / θ（只计 OK 件） | mm / mm / ° | 同复检那一组数 | 只这一件判 OK 时（同触发中枢残差环 / A 面看板散点）——只看它算 Cpk 偏乐观（NG 的被截掉），算能力用复检偏差 |

  - 取值分发（`CpkStats.cpp dispatchValue`）认三种：检查项 ← `items`（节点 + 名）；工具字段 ← `vals`（键 = 节点.字段）；对位 ← `vals`（键）。检查项不吃 `vals`、另两种不吃 `items`。
  - 设置页「添加」候选三类（`CpkSeenItem` 加 `eKind` 与显示字 `strDisplay`，同种类 + 节点 + 名认同一项）：
    见过的检查项（数据层的 + 最近一次的）、对位工位的九个对位键、流程里各节点的数值输出（注册表输出规格：单值的整数 / 浮点，不含 `ok` / `err`；`RunWindow::cpkCandidates`）。

## 4. 存储

- **P1：不改库。** 检测项（检查项）从 `runs.items` 读。
- **P2：库升级到 schema 2**（`ALTER TABLE`，老库自动升级，老行新列为空）。
  - ~~`recipe_name TEXT`：本件用的配方名。原 `recipe` 列语义不动。~~（P2 核实后不加，见下「P2 定」：`recipe` 列即配方名）
  - `vals TEXT`：JSON 对象 `{键: 值}`。装两类：
    - 对位工位每件的对位结果键（总共十来个数，每件都存）；
    - 被选进统计项的工具字段（只存选中的，库不膨胀）。
  - 对位数要挂到那一件的记录上：复检 / 全流程完成那一刻的数据，随那一件的 `RunRecord` 一起进 PersistService。实现时读 `AsmTriggerHub` / `RunRecord` 的现有结构定。
  - 统计项清单变了，工具字段从下一件起开始存；之前的没有，页面写「从 HH:MM 起有数据」。
- **读**：独立的只读连接，查询不在界面线程跑（`QtConcurrent` 或专用读线程），结果排回界面线程。
  - 按 `station + ts_ms` 走索引，配方筛选用 `recipe_name`。
  - 一次最多读 N 件（缺省 20 万），超了截断并明说。
- **P1 定（读库）**：
  - `10应用/存储/CpkRecords.h`：`app::fetchCpkRecords(库路径, ui::CpkFetchRequest, 取消标志) → ui::CpkFetchResult`。
    `SELECT ts_ms, items FROM runs WHERE station = ? AND aborted = 0 AND has_frame = 1 [AND ts_ms >= 起] [AND ts_ms <= 止] ORDER BY ts_ms DESC, id DESC LIMIT n+1`，
    交回时间升序；多取的那一件 = 超了（只在上限造成时标 `bTruncated`，「最近 N 件」本来就只要 N 件）。逐行看取消标志；库文件还不在 = 读成、一件没有。
  - 页签数据层 `09界面/统计/CpkStore`：读库函数由组合根注入（`CpkFetchFn`，库路径在注入时按值抓），在数据层自己的 `BackgroundIo` 线程上跑（第一次要读才起线程），收尾回界面线程。
    请求带 `nToMs` = 发请求那一刻；回填途中来的件先记下，回来后接在库数据后面。一件 = 一条记录（中止、没帧的不算，同库那边）；这件里没有某项也算一件（最近 N 件按件数）。
  - **P1 不按配方筛**（照本文 P1 范围）。摸底补一句：`runs.recipe` 存的是 `SolutionAssembler` 装配时的 `solution.strName`——合成方案的 strName 就是**配方名**，
    所以 P2 加 `recipe_name` 之前其实已能按它筛分层方案的配方（老的整份方案是方案名）。P2 定夺。
- **P2 定（存储）**：
  - **`recipe` 列即配方名，不加 `recipe_name`**。核实：检测工位与对位工位（装配工位、它的位置 / 记录工位）都由同一个 `SolutionAssembler::build(solution)`
    开头 `IRunPersist::beginAssembly(solution.strName)` 定这一列（对位工位没有另一条落库路径：它的 `runs` 行就是运行器发布的记录，origin = file）；
    界面与无头两条装配路径给的都是合成方案。合成方案 `composeSolution` 里 `out.strName = recipe.strName`（配方没名字才退回流程名）；
    老的整份方案没有配方层，就是它自己的名字（等价于「一份方案一个配方」）。两点注意：配方**改名**不重装，之后的行仍记旧名，直到下一次装配；
    要跨改名统计，P3 可按配方号映射（配方号不复用）。
  - 库 `kSchemaVersion` 1 → 2：`runs` 加 `vals TEXT`，同 `skips` 一律在开库时按 `PRAGMA table_info` 幂等补（新老库同一条路）；补完把 `meta.schema` 改写成 2（只往上改）。
    **代价**：升过的库，回滚到 schema 1 的旧程序就不写了（旧程序见到更新的版本一行不写）；要回滚得换数据根。
  - `vals`：`{键: 值}`，键序固定（QJsonObject），NaN / 无穷写 null；这一件没有随件落盘的数写 NULL（检测工位没选工具字段时每行都是 NULL，不写 `{}`）。
  - **随件落盘的数怎么跟着一件走**：工位线程跑完一轮（`StationRunner::runOne`）、工位判定已定、回复与发布**之前**，按两组「随件落盘的数」（`RecordValueSpec`：存盘键、节点、字段、只要 OK 件）
    从这一轮的结果表抄进 `RunRecord::mapVals`（`captureRecordValues`：结果表没这个键不写、多值不写、不是数写 NaN）；同一条记录随后进 `PersistService`（→ `RunRow::mapVals` → `vals`）
    与界面桥（→ `RecordView::mapVals`）。不另开跨线程的共享状态：对位数与它那一件的记录在同一条工位线程、同一张结果表上交汇。
    - 固定组：对位工位的九个键（`assembly::asmRecordValueSpecs()`），`AssemblyAssembler` 给装配工位的运行器注入，每件都存；
    - 选中组：被选进统计项的工具字段（`cpkFieldValueSpecs`：同键一条），运行器构造时按工位定义读；改统计项不重装——`setCpkItems` / `applyCpkStep`（撤 / 重做）写完经方案回调
      `Solution::setCpkItemsChanged`（带发通知的方案对象：副本上试改不算），`SolutionAssembler::bindSolution` 接上、按此刻方案换那个工位运行器的选中组。
    - 两组各是一份**不可变快照**（`std::shared_ptr<const RecordValueSpecs>`），`std::atomic<std::shared_ptr>` 原子读写：工位线程每轮只读两个指针、不取锁；换的一方整份换、没变不换。
      下一轮生效（`TestSolutionAssembler`「CPK2」钉住：同一个运行器、下一件起带新字段、换了字段旧的不再存）。
  - 读库（`fetchCpkRecords`）多读 `run_seq` 与 `vals`（`cpkValuesOfRow` 与 `items` 一起抽）；写库线程还没给老库补列时按 `NULL` 读、不报错；请求加 `strRecipe`（非空 = `AND recipe = ?`，P3 按配方筛用）。
  - **回填与来件交界不丢不重**（补 P1 已知缺口）：一件按（墙钟毫秒, 运行序号）认——库里 `ts_ms + run_seq` = 来件 `RecordView::nWallMs + nRunSeq`（桥原样转 `RunRecord::nWallMs`）。
    回填回来时窗口 = 库里那一份 ∪ 此刻窗口里库里没有的件（还在写库队列里没落盘的、没落库的、认不出的一律留下），按（时刻, 序号）稳定排序后再按范围删；
    之后来的件窗口里已有同一件就不再加；换方案 / 配方重查（`reload`）窗口不清空，同样按件合并。来件的时刻改用它自己的墙钟（「今天」窗口与库同一个数）；
    没有墙钟的件（老发布方 / 用例直造）照旧按收到那一刻记、不去重。

## 5. 界面

- **右栏页签「CPK」（P1）**：
  - 生产画面右栏页签多一页（`uiSideTabsPages` 固定列表加 `kCpk`，`panelWidget` / `panelTitle` 接上）。
  - 表格列：统计项 | n | 均值 | σ | Cpk | Ppk | 状态。工位多于一个时加工位列。
  - 范围下拉：最近 N 件（缺省 125）/ 今天；P3 起加「本班」。
  - 数据来源：启动 / 换型时从库里异步回填，之后来一件加一件（`recordReady`），不定时全量重查。
  - 只读。右上一个「设置…」跳到统计页（P3 之前跳 P1 的设置区）。
- **CPK 设置（P1 起）**：统计项清单与本配方规格放在同一张表里，改了就生效、每一步都能撤销（进现有撤销栈），不需要应用按钮。
  - 新增：从下拉挑值，选项是这个工位见过的检查项、工具数值字段、对位结果键。
  - 每行可填 USL / LSL / 门槛。
  - P1 先放在调机态的一个页里（就近挂，不新开窗口）；P3 搬进独立统计页，功能搬全。
- **P1 定（界面）**：
  - 内建面板 `PanelId::kCpk = "cpk"`，标题「CPK」，`UiCatalog` 运行面板一类（单例）；`uiSideTabsPages` 候选末尾加它——出厂视图没单独摆，于是进右栏页签最后一页。
    部件 `09界面/统计/CpkPanel`（`RunWindow::cpkPanel()`）：[工位] | 统计项 | n | 均值 | σ（组内）| Cpk | Ppk | 状态；工位列在有统计项的工位多于一个时才露；
    低于门槛整行 `colorNgText`、样本少 `colorTextDim`、规格无效 `colorWarnText`（都取主题令牌、切主题重画）；整体 σ、Cp、Pp、最小 / 最大、超规格、规格在行悬停里。
    范围下拉：最近 N 件（数字框，缺省 125）/ 今天。来件合并成约 200 ms 重画一次；改规格、回填回来当场重画。
  - 数据：组合根接 `SignalBridge::recordReady → CpkStore::onRecord`（同 SpcStore），`RunWindow::rebuildForNewSolution`（启动、换方案、换配方）里 `reload()` 异步回填。
  - **CPK 设置挂在调机态检测工位「判定」步骤页的页底**（`JudgeStepPage::setFootBlock`，上下限总表下面）：可折叠的一块「CPK 统计项（N）」，缺省收起只占一行。
    部件 `09界面/统计/CpkSettingsPanel`：一个工位一张表（统计项 | 单位 | LSL | USL | 门槛 | 删除），跟判定页同一个工位；LSL / USL 空 = 不限、门槛空 = 1.33。
    添加：下拉里是这个工位见过的检查项（数据层从库里与来件里收的 + 最近一次的检查项），去掉已加的。
    改了就生效：每一步经 `RunWindow::commitCpkStep`（「改参数」权限 → 核对栈外写入 → 写方案 → 调机态登记一步撤销，同一格 1 s 内连改合成一步 → 页签重算）；
    删一条统计项连同本配方里它的规格一步删、一步撤回。没有「改参数」权限只读。
  - 页签右上「设置…」→ `RunWindow::openCpkSettings`：进调机态（闸门框）→ 工作台 → 那个工位 →「判定」页、展开 CPK 统计项；对位工位 / 没接编辑器时底栏说去哪。
- **P2 定（界面）**：
  - **对位工位的 CPK 设置挂在调机六步页「④ 闭环试对」页底**（`AsmWizardPage::setLoopFootBlock`，拾取示教下面、末尾弹簧之上；同检测工位的判定页底，缺省收起只占一行）——
    对位结果出在这一步的计算与复检；不新开窗口。是 `CpkSettingsPanel` 的第二个实例（`RunWindow::cpkSettingsPanelAsm()`），与检测那一块共用一套提交（权限、撤销登记、通知页签）与候选；
    跟着六步页此刻的对位工位（`placeSetupCenter` 打开工位时同步），没有「改参数」权限只读。
  - 页签「设置…」对位工位：进调机态 → 六步页 ④ → 展开 CPK 统计项；没接六步页时底栏说「检测工位在判定页、对位工位在 ④ 闭环试对页下面改」。页签悬停与空状态的说明同改。
  - 工具字段还没有数据时页签状态写「从 HH:MM 起有数据」（行悬停带日期），设置页那一格悬停同说；加进来那一刻提示行说一句。对位键那一格悬停写「对位工位每件都存」。
- **独立统计页「统计」（P3）**：
  - 主窗口一页，不弹窗，最多两级窗口。
  - 左边是筛选：时间段（今天 / 本班 / 昨天 / 近 7 天 / 自定义）、班次、配方、工位、统计项。
  - 右边上半：汇总表（同页签那几列，多 Cp / Pp / 最小 / 最大 / 超规格数）。
  - 右边下半：选中项的直方图（叠正态曲线、USL / LSL / 均值线），加单值图、移动极差图（复用 SpcChart）。
  - 编辑统计项和规格要工程师权限，按现有用户 / 权限体系。
- **班次（P3）**：系统页「常规」里设一到三班（名称、起止时刻，可跨零点）。存机台级配置，不进方案 / 配方。缺省白班 08:00–20:00、夜班 20:00–08:00。
- **导出（P4）**：统计页按当前筛选导出两份 CSV（UTF-8 BOM，复用 `csvField`）：
  - `*_cpk汇总.csv`：每项一行，带规格、门槛、达标与否。
  - `*_cpk明细.csv`：每件一行，时间、件号、工位、配方、值、OK。
  - 文件名带时间段。

## 6. 分段（竖切，每段可独立验收）

| 段 | 内容 | 验收 |
|---|---|---|
| P1 | 统计项 + 配方规格（存取、撤销）；从 `runs.items` 读检查项算能力；右栏页签「CPK」 | 检测方案跑一批 → 页签出 Cpk；重启还在；改规格当场重算；Cpk 低于门槛标红 |
| P2 | 库 schema 2（`vals`；P2 定：`recipe` 列即配方名、不加 `recipe_name`）；对位结果、选中的工具字段每件落盘；页签能统计这两类；对位工位设置入口；回填交界不丢不重 | 对位跑一批 → ΔX / ΔY / Δθ、残差有 Cpk；老库升级不丢数据 |
| P3 | 独立统计页 + 班次 + 直方图 / 正态曲线 / 单值图、移动极差图；CPK 设置搬进来（功能搬全） | 按时间段 / 班次 / 配方筛出的 n 与库里逐件对得上；图上规格线对 |
| P4 | 导出汇总 + 明细 CSV | Excel 打开中文正常；汇总数与页面一致 |

每段都走：先红后绿 → 评审 → 变异 → 闸门（全目标 0 警告 + 全量 ×2）→ 本地提交。四段做完一次交测，不推送。
