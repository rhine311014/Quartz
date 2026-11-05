# A6-app 审核报告（src/10应用，含 存储 / 评测）

> 审核员：A6-app。只读审核，提交 d533c496（分支 p3-visual-system）。
> 严重度：严重 0 条、重要 3 条、次要 3 条。

---

### 1. 标定保存（及标定的撤销 / 重做）后的重装在产线「忙」时被拒，既不记欠装、也不报警，工位一直用旧标定
- 严重度：重要（工位继续用旧的像素当量 / 标定出测量值，可能判错合格；现场看不出来）
- 把握：可能（代码路径确定；要产线正处在「忙」的窗口才会触发）
- 位置：
  - `src/10应用/main.cpp:1795-1799`（向导保存后 `lineRt.reassemble(..., ReassemblePath::Calibration ...)`，失败只 `QZ_LOGW`）
  - `src/10应用/main.cpp:1857-1860`（撤销 / 重做 `fnPutCalib`：重装失败照样返回真，只把原因写进 pWhy）
  - 依据所在：`src/01视觉内核/运行时/LineRuntime.cpp:1000-1003`（`busy()` 时直接返回假，**不调 `owe()`**）
  - 同类：`src/10应用/AssemblyAssembler.cpp:644-647`（改拍照位置表）、`:666-669`（改卡槽）；`main.cpp:2259-2263` 的 `fnReassembleAll`（新建 / 删除 / 改装配工位设置）
- 触发：产线正「忙」——停止在等装配动作做完（`m_bGraceful`）、停止在等单次运行做完（`m_bSingleStopping`）、换型中（`m_bSwitching`）——这时在标定向导里点「保存」（向导是模态框，嵌套事件循环里产线状态照常推进）。
  执行顺序是：①标定文件已经原子换掉；②`setStationCalibration` 改了方案；③`reassemble` 回「忙：…」，不记欠装；④只写一行警告日志，没有报警、没有提示。
  忙结束后产线停在就绪。下一次「启动」走 `lineStart`，它不重装（`fnBeforeStart` 只补编辑器自己欠的那次重装），
  所以 `StationRunner`（构造时一次性加载标定，见 main.cpp:1748 的注释）一直用旧标定出测量值，要等到下一次因为别的原因重装才会换。
- 依据：
  ```cpp
  // LineRuntime.cpp:1000
  if (m_bShutdown || busy()) { if (pErr) *pErr = ... tr("忙：%1") ...; return false; }   // 不 owe
  // main.cpp:1796
  if (!lineRt.reassemble(..., ReassemblePath::Calibration, false), true, &strErr)) {
      QZ_LOGW("main", QStringLiteral("标定保存后重装工位失败：%1").arg(strErr));   // 只记日志
  }
  ```
  同一个文件里，加工位 / 删工位已经修过这个问题：`main.cpp:2844-2850` 的 `fnLineGate` 先判 `lineRt.busy()` 再改方案，注释写着「评审 A-4：……那时重装直接失败、不记欠装，方案与运行对不上没人补」。标定、改表、改卡槽、新建 / 删除 / 改装配工位这几条路没有加这道闸。
  用例：`TestLineSteps.cpp:245` 只核了策略映射，没有用例覆盖「忙时标定重装」。
- 建议修法：二选一。①在动方案之前先过 `uiMayControl` + `busy()` 闸，与 `fnLineGate` 同口径；向导可以在打开前就拒绝。②界面来源的重装在忙时改走 `reassembleWhenIdle`，或者在 `reassemble` 的忙分支里 `owe(..., bAuto=true)`。另外，重装失败要进报警台账，不能只写日志。

### 2. 工位改名的「收回源」一步用 `QDir::removeRecursively` 删用户的资产目录，遇到联接点会删掉别的盘上的真文件
- 严重度：重要（数据丢失）
- 把握：可能（要求资产目录里有联接点；Qt 6 的这个行为本项目 09-27 实测核过）
- 位置：`src/10应用/StationRename.cpp:506`（`bDrop` 分支）。相关的还有 `:80-94` 的 `copyDirRecursive` 和 `:310-333` 的 `treeMatches`：两者用 `QDirIterator(..., Subdirectories)` 递归，同样会钻进联接点。
- 触发：先做一次「拷出去的改名」（别的流程也有同名工位，`bCopyDirs` 为真，资产目录是拷而不是搬），再撤销。撤销时 `planStationRename` 发现目标已有一份对得上的，就生成 `bDrop` 步骤去删源目录 `recipes/<前缀>/<旧名>`。
  如果现场把这个目录里的大子目录（模板图、金样等）挪到别的盘、再用 `mklink /J` 链回来：`treeMatches` 递归进联接点逐个比对文件（拷过去的那份本来就是按普通目录拷的内容，所以比得上）；随后 `removeRecursively` 也钻进联接点，把**目标盘上的原文件**删掉。
- 依据：
  ```cpp
  const bool bOk = d.bFile ? QFile::remove(d.strFrom) : QDir(d.strFrom).removeRecursively();   // :506
  ```
  同一个模块里早有现成的安全写法：`src/10应用/AlignImport.cpp:146-167` 的 `removeTreeNoFollow`，注释原话「QDir::removeRecursively 在 Windows 上会钻进联接点删目标里的东西」。`DiskJanitor.h:16` 与存储设计 R20 也明文禁用 `removeRecursively`。
  用例：`TestStationRename.cpp` 里没有任何联接点用例（grep 不到 isJunction / mklink）。
- 建议修法：`bDrop` 分支改用 `removeTreeNoFollow`（挪到公共处共用）。`copyDirRecursive` 与 `treeMatches` 遇到 `isSymLink() || isJunction()` 时拒绝，或者整步失败，不往里递归。

### 3. HALCON 线程预算：工位分满全部逻辑处理器，再加上常驻试跑线程各自预留的 2 个，总和必然超核数，后设的线程静默落空
- 严重度：重要（产线节拍抖动、CPU 超订；不影响判定正确性）
- 把握：可能（依据是 Q12b 10-15 实测：预算总和超过逻辑处理器数时，后设的线程读回 −1 而且不抛异常）
- 位置：`src/10应用/SolutionAssembler.cpp:139-143`（`halconThreadsPerStation = idealThreadCount / n`）、`:261`；读回缺失在 `src/02引擎/HalconEngine.cpp:288-297`
- 触发：开机时 main.cpp:395 建的 `batchRunner`、编辑器、节点设置窗口各自带一个 `LocalFlowRunner`，构造时就起线程，并在 `QThread::started` 里设 `tsp_thread_num=2`（`LocalFlowRunner.cpp:167-172`）。这样产线还没起，就已经预留了约 6 个。
  装配时工位按「逻辑处理器数 ÷ 工位数」再分满。例如 16 核、4 个工位：工位合计 16，加上试跑线程，总数 22 > 16。最后设的那几条工位线程 `SetSystem` 不抛异常但没生效，读回 −1，于是按全局 `thread_num`=16 跑。几条工位线程各自以为能用 16 个核，CPU 超订。
- 依据：`setThreadNum` 只 `SetSystem`、不读回；`StationRunner.cpp:30` 只在抛异常时告警。项目记忆 halcon-tsp-thread-num-silent-cap 写着「生产按『逻辑处理器数 ÷ 工位数』分满，试跑线程再设的 2 可能落空」，代码至今没改。brief「HALCON」一节点名的正是这个坑。
- 建议修法：`halconThreadsPerStation` 先扣掉非工位线程的预留（常驻试跑线程数 × 2）再分。`setThreadNum` 设完要读回，与所设值不一致就记 WARN 并返回假。

### 4. 装配时等写图队列清空，在界面线程上最多忙等 5 s，没有走 ResponsiveWait
- 严重度：次要（界面冻结 / 「未响应」；PLC 的排队命令要等界面线程放手才回）
- 把握：确定
- 位置：`src/10应用/存储/PersistService.cpp:181-187`；调用点 `src/10应用/SolutionAssembler.cpp:229-231`（`build()` 开头，在 `resetContainers` 之前，ResponsiveWait 之外）
- 触发：产线开着「全部存 / 只存 NG」，存大图（20 MP BMP）到慢盘或网络盘，在跑着的时候换型、应用拓扑或重装。工位停下时，写图队列里每台相机还有最多 K 张没写完，`beginAssembly` 就在界面线程上 `QThread::msleep(10)` 轮询 `m_pInFlightTotal`，最长等 `m_nQuiesceMs`（5000 ms）。
- 依据：HC13 设计 R2-4 写明「只包纯等待——stopAll 里停……那一段、build 里逐台开非模拟相机」。这一段同样是只读一个原子量的纯等待，却漏包了。同在 build 里开相机那一段已经用了 `ResponsiveWait::run`（SolutionAssembler.cpp:530）。
- 建议修法：`SolutionAssembler::build` 里把 `m_pPersist->beginAssembly` 的等待部分包进 `ResponsiveWait::run`。等待只读原子量，可以放到临时线程上；改写 `m_mapStations` 的那几行留在调用线程。

### 5. 设备窗口点动不核任何软限位，单步最大 100 mm / 100°
- 严重度：次要（设备误动作，有撞机的可能）
- 把握：可能（要看运动插件或控制器自己有没有限位兜底）
- 位置：`src/10应用/DeviceMotionHooks.cpp:113-117`（只核「非零有限」）、`:149-152`（目标 = 当前 + 步长，直接 `moveAbs`）；步长输入框在 `src/09界面/设备页/DeviceWindow.cpp:1418-1419`（`setRange(0.001, 100.0)`）
- 触发：工程师把步长调到 100、点一下 θ 轴或 UVW 轴的 +。平台直接走 100° / 100 mm，没有任何一层软件核目标位置。
  对照：精度体检走位（`PrecisionWiring.cpp:615-646`）会先核装配定义的 `isAxisMoveOverRun(def.limits)` 和平台逆解，点动这两样都不核。
- 建议修法：点动下发前，凡是用到这根轴的装配工位，都按它定义里的行程或限位核一次目标；没有限位定义时，步长上限收小，或者超过阈值先二次确认。

### 6. 设备窗口 IO 页手动写输出，不看产线在不在跑，也不看这根线是不是被结果线、同步线、塔灯、装配握手线占着
- 严重度：次要（可能给 PLC 一个假的 OK/NG 信号，或打出一次假的硬触发同步脉冲）
- 把握：可能（手动 IO 也可能是有意保留的调试能力，但现在没有任何提示或拦截）
- 位置：`src/10应用/DeviceIoHooks.cpp:35-44`（只核设备在不在、记审计）；界面一侧 `DeviceWindow.cpp:1291-1296` 只核权限
- 触发：调机态下产线照常运行（调机态不停线），工程师在 IO 页点了一根输出线，而这根线正好是某个工位的 `nOkLine` / `nNgLine`、硬触发同步线 `nSyncLine`、塔灯线，或者 Q13e 装配工位数字 I/O 的握手线。PLC 会收到一次假结果或假应答，相机也可能被多触发一次。装配期对同一根线「只许一个写者」做过核对（`asmCheckIoLineClaims`），手动写这条路绕过了它。
- 建议修法：产线在跑时，手动写出被占用的线要拒绝，或者二次确认并点名「这是 X 工位的 OK 线」。占用表可以复用装配期 `asmCheckIoLineClaims` 那一套口径。

---

## 违反模块规定

没有找到与 `src/10应用/README.md` 原文直接冲突的地方：README 里逐条写的 AlignWiring / AlignImport / LineSteps / 落盘出口等约定，实际代码都照做了。

有两处偏离设计文档原意，列出来供参考，不算硬违规：
- 存储设计 `docs/superpowers/specs/2026-09-27-quartz-result-storage-design.md:209` 写着「禁用 removeRecursively 与递归迭代器」。这条原本只约束清盘，但同模块的 `StationRename.cpp:506/82/312` 删的、遍历的同样是现场数据目录（见问题 2）。同一个模块里 `AlignImport.cpp` 已经照这条精神写了 `removeTreeNoFollow`。
- HC13 设计 R2-4「停线 / 装配里的纯等待离开界面线程」：`PersistService::beginAssembly` 的 5 s 等待没有纳入（见问题 4）。

## 覆盖范围

**逐行精读**：
- `main.cpp`：除 1600–1747 与 2550–2716 两段 `#ifdef QT_DEBUG` 夹具外，其余全读，包括声明顺序、析构顺序、停机序列、换型 / 存盘 / 标定 / 预检的接线。
- `存储/` 全部：RecordStore、PersistService、DiskJanitor、RecordExport、RecentImages。
- LineSteps、LineControlService、LineIoService、AlignWiring、StationRename、StationEdit、HeadlessRunner、CommandLine、QuartzApplication、SoakVerdict、ManualPickBroker、DeviceMotionHooks、DeviceIoHooks、TrialCommAdapter、TextLineIo、CommLinkTransport、AlignProductOps、BvTemplateWiring。

**部分精读**：
- SolutionAssembler.cpp：180–300、300–840、960–1120（build / bindSolution / startCamera / stopAll / 重入闸）
- CommPluginHost.cpp：215–475、800–1205（共享状态、宿主表回调、起停、动作）
- AssemblerPositionPort.cpp：1270–1350、1490–1718（结果映射、切曝光、图像尺寸）
- AlignAssembler.cpp：840–928（start / stop / beforeTeardown）
- AssemblyAssembler.cpp：520–700（start / stop / beforeTeardown、改表 / 改卡槽）
- LinkAssembler.cpp：157–170、960–1100、1180–1284（build / start / stop / tick / sendControlToSlaves）
- AlignImport.cpp：80–190、1120–1271（旁路、落盘、回滚）
- PrecisionWiring.cpp：580–690（走位与限位）
- AcqSequenceRunner.cpp：200–523
- CommPluginModel.cpp：34–215、650–690
- AsmMachineWiring.cpp：120–226
- 评测/：EvalEngine、EvalConfig 片段

**为核实调用方顺带看过的区外代码**（不在本区范围、不报）：
- `01视觉内核/运行时/LineRuntime.cpp` 的 busy / reassemble / owe / shutdown
- `01视觉内核/RecipeManager.cpp` 的 solutionSavePath 与当前路径赋值
- `01视觉内核/Solution.cpp` 的 renameStation
- `00工程底座/ResponsiveWait.cpp`
- `02引擎/HalconEngine.cpp` 的 setThreadNum
- `07适配层/LocalFlowRunner.cpp` 的构造
- `09界面/对位页/AlignPageModel.cpp` 的 applyStructure
- `09界面/设备页/DeviceWindow.cpp` 的点动 / IO 入口
- `09界面/编辑器/FlowEditController.cpp` 的 shutdownTrialSend

**没读或只 grep 过**：
- SolutionAssembler.cpp 其余部分（1–180、840–960、1120–1896：预览、在线改参、触发相机、IO 沿、统计）
- AssemblerPositionPort.cpp 的 snapAndSearch / runPass 主体（约 1–1270）
- AlignAssembler.cpp 的 build（1–840）
- AssemblyAssembler.cpp 1–520
- LinkAssembler.cpp 的 buildMaster / buildSlave（170–960）
- AlignImport.cpp 190–1120
- CommPluginHost.cpp 的 loadAll 与配置增删改（475–800）
- DeviceCommHooks.cpp（只 grep）
- PrecisionWiring.cpp 其余部分
- AcqSequenceRunner.cpp 1–200
- 评测/AsmBench、EvalRunner、EvalReport、EvalSynth 的主体
- 各 .h（只读了用到的几个）

这些没读的部分里如果有问题，本报告覆盖不到。
