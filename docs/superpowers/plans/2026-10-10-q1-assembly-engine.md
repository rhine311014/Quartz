# Q1 装配工艺引擎底座 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 在现有流程引擎上做出装配工位：锁定主干（真节点）、拍照位置表 1–16、引擎变量、触发中枢（手动 / PLC / IO）、闭环对位复合节点、工步追踪，外加仿真平台、虚拟场景、演示方案与阶段板界面。

**Architecture:** 装配工位 = 不带相机的软触发工位，节拍器出帧；动作经 `requestRun` 临时参数下发，主干用 `Condition` 门按动作放行；主干工步是进程内内置工具，按工位名从运行时目录取服务；拍照委托位置工位并行取图定位；计算复用 `quartz_align_math`，顺序照 `AlignEngine` FACO。

**Tech Stack:** C++20、Qt 6.10.1、HALCON 26.05、VS2026（`cmake --preset vs2026`）、doctest（单一 `quartz_tests`）。

**Spec:** `docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md`（下称「设计」）；术语 `CONTEXT.md`；取舍 `docs/adr/0001`–`0007`。

## Global Constraints

沿用 `docs/superpowers/plans/2026-10-05-bv-align-p1.md`「全局约束」，按本期改写：
- 构建：新增子目录后先 `cmake --preset vs2026`；验收一律全目标 `cmake --build --preset debug`；/W4 零警告（收窄转换显式 `static_cast`；枚举 switch 不写 default）。性能闸门另建 `--preset release` 的评测目标。
- 测试：doctest，测试文件手工加进 `src/tests/CMakeLists.txt`；过滤只用 `-sf="*TestAsm*"`（中文 `-tc` 匹配 0 例）；阶段收尾跑全量两遍（`TestSourceRules` / `TestFieldDecl` / `TestToolCatalog` / `TestI18n` 是源码扫描对账用例）。
- 分层：装配代码放 `src/01视觉内核/装配/`（模块 01：可含 00、01abi、02、03、05，**不可含 04**）；用到通信的实现放组合根 `src/10应用/`；界面 `src/09界面/装配/`（可含 01）。全仓文件名唯一，新文件名带 `Asm` / `Assembly` 前缀。
- 代码规范：注释 `// 20261010 ZJH …` 中文、写为什么，逐行详注；`m_` + 类型前缀；POD 字段带类型前缀不带 `m_`；常量 `k` 前缀；`enum class` PascalCase；命名空间 `quartz::assembly`；`bool fn(…, QString* pErr)` 不跨模块抛异常；注释里不写本项目「文件:行号」。
- i18n：01 / 09 是 `ERROR_DIRS`，流向报错 / 界面的中文字面量用 `QCoreApplication::translate("<上下文>", "…")` 或 `tr()`，日志原文行尾 `// i18n: skip`；改完 `python scripts/i18n.py update` + 补译文。
- 数值：长度 mm、角度度（D8）；PLC 32 位值 × 1000、低字在前、四舍五入远离零；角度屏幕顺时针为正（与对位库同口径）。
- 不碰用户现场：用例一律临时 root（`Paths::setRoot` 指临时目录），不写 `build/Debug/recipes/`、不读桌面文件；演示方案经仓库 `recipes/` 种子拷贝（只补缺）。
- 每段收尾：DEVLOG 一条、本地提交（`git add` 显式路径、`git diff --staged --stat` 复核）、HANDOFF 进度。推送 / PR / 合并等用户验证最终版本后另问。

## Review Focus

1. **动作与门**：同一触发只跑本动作那几段；未知动作（0 / 6）全部门关、不判落空、回「未知命令」——`TestAsmEngine` 覆盖 0、1–5、6。
2. **点号配对残缺**：缺目标 / 缺对象 / 点号重复 / 17 个位置 / 随动 → 校验拒绝并点名——`TestAsmDef`。
3. **拍照部分失败**：两个位置一个没找到 → 拍照工步 Failed、找到的那个照样记进引擎变量、计算报「缺对象 / 目标」——`TestAsmTools`。
4. **忙时再触发与中止**：闭环在等到位时又来命令（拒、错误码「忙」）、停工位（闭环协作退出、回「被中止」、PLC 状态 4 / 12）——`TestAsmTrigger`、`TestAsmLoop`。
5. **引擎变量文件坏 / 品种切换**：坏 JSON 不覆盖、按空起并告警；切品种后读另一份——`TestAsmVars`。

---

## P1 模型

### Task 1: 库骨架与装配工位定义

**Files:**
- Create: `src/01视觉内核/装配/CMakeLists.txt`、`AsmTypes.h`、`AsmTypes.cpp`、`AssemblyDef.h`、`AssemblyDef.cpp`
- Modify: `src/01视觉内核/CMakeLists.txt`（末尾 `add_subdirectory(装配)`）、`src/01视觉内核/Station.h/.cpp`（`kAssemblyKey`、`isAssemblyStation`）、`src/tests/CMakeLists.txt`（加用例与链接 `quartz_assembly`）
- Test: `src/tests/TestAsmDef.cpp`

**Interfaces:**
- Produces:
```cpp
namespace quartz::vision { inline constexpr const char* kAssemblyKey = "assembly"; bool isAssemblyStation(const StationDef& def); }
namespace quartz::assembly {
enum class AsmAction : int { None = 0, Target = 1, Object = 2, Compute = 3, Recheck = 4, Full = 5 };
enum class AsmSource : int { Unknown = 0, Manual = 1, Plc = 2, Io = 3, Robot = 4 };
enum class AsmRole : int { Target = 0, Object = 1 };
enum class AsmMount : int { Fixed = 0, Follow = 1 };
enum class AsmMotionKind : int { None = 0, Sim = 1, Plc = 2 };
enum class AsmErr : int { None = 0, Busy = 1, UnknownCommand = 2, ProductOutOfRange = 3, CaptureFailed = 4, NoCalib = 5,
                          MissingMarks = 6, ComputeFailed = 7, OverRun = 8, MotionTimeout = 9, NotConverged = 10,
                          RecheckOutOfTol = 11, Aborted = 12, Config = 13 };
inline constexpr int kAsmMaxPositions = 16; inline constexpr int kAsmMaxPoints = 8;
QString actionText(AsmAction e); QString sourceText(AsmSource e); QString errText(AsmErr e);
bool actionFromInt(int n, AsmAction* pOut);
struct AsmPosition { QString strName; QString strCamera; AsmRole eRole = AsmRole::Target; int nPoint = 1;
                     AsmMount eMount = AsmMount::Fixed; QString strStation; QString strMarkNode = QStringLiteral("Mark"); };
struct AsmSimDef { double dGain = 1.0; int nDelayMs = 0; align::Axis3 axisStart; QJsonObject scene; };
struct AsmMotionDef { AsmMotionKind eKind = AsmMotionKind::None; QString strChannel; int nBase = 100; int nTimeoutMs = 10000; AsmSimDef sim; };
struct AsmPlcDef { bool bEnabled = false; QString strChannel; int nBase = 100; int nPollMs = 20; };
struct AssemblyDef {
    int nVersion = 1; QString strTemplate = QStringLiteral("guidePlace"); QStringList lstProducts; int nProduct = 0;
    QVector<AsmPosition> vecPositions; align::PlatformParam platform; align::AxisMoveLimit limits;
    AsmMotionDef motion; AsmPlcDef plc; QJsonObject extra;
    static bool fromJson(const QJsonObject& o, AssemblyDef* pOut, QString* pErr);
    QJsonObject toJson() const;
    bool validate(QString* pErr) const;            // 设计 §3.1 全部规则
    QVector<int> points() const;                   // 升序点号
    const AsmPosition* position(AsmRole eRole, int nPoint) const;
    QString productName() const;                   // 当前品种名
};
bool assemblyDefOf(const vision::StationDef& def, AssemblyDef* pOut, QString* pErr);
void storeAssemblyDef(vision::StationDef* pDef, const AssemblyDef& def);
}
```

- [ ] 写 `TestAsmDef`：JSON 往返（含 extra 透传）、缺省值、`validate` 拒绝（0 / 17 个位置、缺对象、缺目标、点号重复、点号 0 / 9、名字重复、相机空、随动、品种越界）且错误点名位置；`points()` 升序；`isAssemblyStation`。
- [ ] 跑 `-sf="*TestAsmDef*"` 确认编译失败 / 红。
- [ ] 实现；重新 `cmake --preset vs2026`；跑绿。
- [ ] 提交 `feat(装配): Q1-1 库骨架与装配工位定义`。

### Task 2: 主干生成与位置工位增删

**Files:**
- Create: `src/01视觉内核/装配/AsmTrunk.h/.cpp`
- Test: `src/tests/TestAsmTrunk.cpp`

**Interfaces:**
- Consumes: Task 1 全部。
- Produces:
```cpp
namespace quartz::assembly {
namespace trunk {   // 节点名（界面与用例共用）
inline const QString kAction = QStringLiteral("动作");
inline const QString kGateTarget = QStringLiteral("门·拍目标"), kCapTarget = QStringLiteral("拍照定位·目标");
inline const QString kGateObject = QStringLiteral("门·拍对象"), kCapObject = QStringLiteral("拍照定位·对象");
inline const QString kGateCompute = QStringLiteral("门·计算"), kSolve = QStringLiteral("对位计算");
inline const QString kGateLoop = QStringLiteral("门·闭环"), kLoop = QStringLiteral("闭环对位");
inline const QString kGateRecheck = QStringLiteral("门·复检"), kRecheck = QStringLiteral("复检");
}
inline constexpr const char* kTypeAction = "AsmAction"; inline constexpr const char* kTypeCapture = "AsmCapture";
inline constexpr const char* kTypeSolve = "AsmSolve"; inline constexpr const char* kTypeLoop = "AsmClosedLoop";
inline constexpr const char* kTypeRecheck = "AsmRecheck"; inline constexpr const char* kTypeCondition = "Condition";
struct AsmTrunkStep { QString strNode; QString strType; int nStage = 0; bool bGate = false; QVector<AsmAction> vecActions; };
QVector<AsmTrunkStep> trunkSteps(const AssemblyDef& def);                         // 主干清单（阶段板据此排卡片）
vision::Flow generateTrunk(const AssemblyDef& def, const vision::Flow* pOld);     // 同名节点保留参数与位置
bool trunkMatches(const vision::Flow& flow, const AssemblyDef& def, QString* pWhy);
QString positionStationName(const QString& strAsm, const QString& strPosition);   // 「装配1·位置1」
vision::StationDef makePositionStation(const QString& strName, const QString& strCamera, const QString& strOwner);
struct AsmTableChange { QStringList lstAdded; QStringList lstRemoved; QStringList lstKept; };
bool applyPositionTable(vision::Solution* pSol, const QString& strAsm, const AssemblyDef& defNew, AsmTableChange* pChange, QString* pErr);
}
```
- [ ] 写 `TestAsmTrunk`：节点 / 连线 / 门参数（`op=isTrue`、`source=动作.doXxx`、`allowNone=true`）逐个钉住；N = 1 / 2 / 4 生成同一结构；改表后同名节点参数保留；`trunkMatches` 对删节点 / 改连线 / 改类型报不一致；`applyPositionTable` 增删位置工位（只删本装配工位拥有的、`extra.assemblyOwner`）且已有位置工位原样保留；位置工位是软触发、相机正确、流程 = 图像源 + 粗定位「Mark」。
- [ ] 跑红 → 实现 → 跑绿 → 提交 `feat(装配): Q1-2 主干生成与位置工位增删`。

### Task 3: 引擎变量与标定存取

**Files:**
- Create: `src/01视觉内核/装配/AsmVars.h/.cpp`、`AsmCalibStore.h/.cpp`
- Test: `src/tests/TestAsmVars.cpp`

**Interfaces:**
```cpp
namespace quartz::assembly {
struct AsmMark { bool bValid = false; double dX = 0, dY = 0, dAngle = 0, dScore = 0; align::Axis3 axis; qint64 nTsMs = 0; QString strPosition; };
struct AsmVarsData {
    QMap<int, AsmMark> mapTargets; QMap<int, AsmMark> mapObjects; align::OffsetEntry offset;
    bool bHasOutput = false; align::Axis3 axisOutput; align::Pose poseProduct;
    bool bHasResidual = false; align::Pose poseResidual; align::Axis3 axisCurrent; QJsonObject extra;
    QJsonObject toJson() const; static bool fromJson(const QJsonObject& o, AsmVarsData* pOut, QString* pErr);
};
class AsmVarsStore {                      // 线程安全
public:
    explicit AsmVarsStore(const QString& strDir);           // recipes/assembly/<工位>
    bool load(const QString& strProduct, QString* pWarn);    // 文件缺 = 空；坏 = 空 + 告警（不覆盖坏文件，另存 .bad）
    QString product() const; AsmVarsData snapshot() const; quint64 revision() const;
    void update(const std::function<void(AsmVarsData&)>& fn);
    bool save(QString* pErr);                                // 临时文件 + 改名
    QString filePath() const;
};
class AsmCalibStore {
public:
    explicit AsmCalibStore(const QString& strFile);          // recipes/assembly/<工位>/calib.json
    bool load(QString* pWarn); bool save(QString* pErr);
    bool calib(const QString& strPosition, align::CalibInfo* pOut) const;
    void setCalib(const QString& strPosition, const align::CalibInfo& info);
};
}
```
- [ ] 写用例：往返（含 NaN 拒收）、坏文件不覆盖、切品种两份互不影响、并发 update/snapshot（两线程 1000 次）、标定往返逐位相同。
- [ ] 红 → 实现 → 绿 → 提交 `feat(装配): Q1-3 引擎变量与标定存取`。
- [ ] **P1 收尾**：全目标构建零警告、全量两遍、DEVLOG、HANDOFF。

## P2 引擎

### Task 4: 运行器钩子与节拍器帧源

**Files:**
- Modify: `src/01视觉内核/StationRunner.h/.cpp`（`setNodeStartFn`、`setRunDoneFn`）、`src/01视觉内核/StationFrameSource.h/.cpp`（`FrameSourceKind::Tick`）、`src/10应用/SolutionAssembler.cpp`（`Tick` 与文件来源同走节拍器，不开相机）
- Test: `src/tests/TestAsmRunnerHooks.cpp`

**Interfaces:**
```cpp
using NodeStartFn = std::function<void(quint64 nRunSeq, const QString& strNode)>;   // 工作线程上调
using RunDoneFn = std::function<void(const RunRecord& rec)>;                          // 发布之前、工作线程上调
void StationRunner::setNodeStartFn(NodeStartFn fn);   // start 之前设
void StationRunner::setRunDoneFn(RunDoneFn fn);
enum class FrameSourceKind { Camera, File, Folder, Tick };   // Tick = 装配工位：没有像素的节拍帧
```
- [ ] 用例：钩子按节点顺序带轮次号、跳过的节点不报开始、超时记录也调 RunDone；装配工位 `frameSourceOf` = Tick、经 `SolutionAssembler` 装出来软触发一次跑一轮、`requestRun` 临时参数生效并恢复。
- [ ] 红 → 实现 → 绿 → 提交 `feat(引擎): Q1-4 运行器两个钩子与装配工位节拍帧源`。

### Task 5: 装配运行时、追踪与动作门控

**Files:**
- Create: `src/01视觉内核/装配/AsmTrace.h/.cpp`、`AsmRuntime.h/.cpp`、`AsmMotion.h`（接口）、`AsmToolsAction.h/.cpp`、`AsmToolRegistry.h/.cpp`
- Test: `src/tests/TestAsmEngine.cpp`

**Interfaces:**
```cpp
namespace quartz::assembly {
struct AsmTraceSub { int nRound = 0; QString strStep; qint64 nStartUs = 0; qint64 nUs = 0; bool bOk = true; QString strNote; };
struct AsmTraceNode { QString strNode; qint64 nStartUs = -1; qint64 nUs = 0; abi::ToolStatus status = abi::ToolStatus::Ok;
                      vision::SkipReason skip = vision::SkipReason::None; QString strErr; QVector<AsmTraceSub> vecSub; };
struct AsmTraceEntry { quint64 nRunSeq = 0; AsmAction eAction = AsmAction::None; AsmSource eSource = AsmSource::Unknown;
                       QString strProduct; quint64 nPartNo = 0; qint64 nWallMs = 0; qint64 nTotalUs = 0; bool bOk = false;
                       bool bAborted = false; QString strSummary; QVector<AsmTraceNode> vecNodes; };
class AsmTraceRing { public: explicit AsmTraceRing(int nCap = 50); void push(AsmTraceEntry e);
                     QVector<AsmTraceEntry> snapshot() const; quint64 revision() const; };
class IAsmMotion { public: virtual ~IAsmMotion() = default;
    virtual bool moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, QString* pErr) = 0;
    virtual bool currentAxis(align::Axis3* pOut, QString* pErr) = 0; };
class AsmRuntime {
public:
    AsmRuntime(const QString& strStation, const AssemblyDef& def, const QString& strDataDir);
    const QString& station() const; AssemblyDef def() const; bool selectProduct(int nIndex, QString* pErr);
    AsmVarsStore& vars(); AsmCalibStore& calib(); AsmTraceRing& trace();
    void setPositionPort(align::IPositionPort* p); align::IPositionPort* positionPort() const;
    void setMotion(std::shared_ptr<IAsmMotion> p); IAsmMotion* motion() const;
    void noteAction(quint64 nRunSeq, AsmAction eAction, AsmSource eSource, quint64 nPartNo);   // 动作节点调
    void noteNodeStart(quint64 nRunSeq, const QString& strNode);                               // 运行器钩子
    void noteSub(quint64 nRunSeq, const QString& strNode, const AsmTraceSub& sub);             // 复合节点调
    void finishRun(const vision::RunRecord& rec);                                              // 运行器钩子：成条进环
};
class AsmRuntimeDirectory { public: void add(std::shared_ptr<AsmRuntime> p); void remove(const QString& strStation);
    std::shared_ptr<AsmRuntime> runtime(const QString& strStation) const; QStringList stations() const; void clear(); };
bool registerAssemblyTools(vision::ToolRegistry& reg, std::shared_ptr<AsmRuntimeDirectory> pDir, QString* pErr);
}
```
`AsmAction` 工具：参数 `action`（枚举 0–5，专家档）、`source`（0–4，隐藏）；输出 `action`、`actionName`、`doTarget / doObject / doCompute / doLoop / doRecheck`、`ok`。动作非 1–5 时五个布尔全假、`ok = false`、`err = 2`。
- [ ] 用例（注册表 = 内置工具 + 从 `plugins/tools` 载入的条件插件；拍照 / 计算 / 闭环 / 复检先用「间谍」同名类型替身）：动作 1–5 各自只跑对应段（报告里其余工步 `Skipped/Branch`）、动作 0 与 6 全关不落空；追踪一条记录的节点顺序、开始偏移单调、跳过的无开始；环满 50 后丢最旧；目录没有该工位时动作节点报配置错。
- [ ] 红 → 实现 → 绿 → 提交 `feat(装配): Q1-5 运行时、工步追踪与动作门控`。
- [ ] **P2 收尾**（同 P1）。

## P3 触发与运动

### Task 6: 运动输出适配器

**Files:** Create `src/01视觉内核/装配/AsmSimStage.h/.cpp`、`AsmPlcMotion.h/.cpp`、`AsmPlcCodec.h/.cpp`（32 位 × 1000 编解码、地址表常量）；Test `src/tests/TestAsmMotion.cpp`

**Interfaces:**
```cpp
class AsmSimStage : public IAsmMotion { public: explicit AsmSimStage(const AsmSimDef& def);
    align::Axis3 axis() const; void setAxis(const align::Axis3& a); void setGain(double d); void setDelayMs(int n);
    using MovedFn = std::function<void(const align::Axis3&)>; void setMovedFn(MovedFn fn);   // 到位后、返回前调（虚拟场景重画）
    int moveCount() const; /* + IAsmMotion */ };
class AsmPlcMotion : public IAsmMotion { public: AsmPlcMotion(align::IBvWordIo* pIo, int nBase, int nPollMs); /* + IAsmMotion */ };
namespace plcmap { inline constexpr int kCmd = 0, kProduct = 1, kPartNo = 2, kAxisCur = 4, kStatus = 10, kErr = 11, kEcho = 12,
                   kAxisOut = 20, kDev = 26, kLoops = 32, kMoveTarget = 40, kMoveReq = 46, kInPos = 47, kSpan = 48; }
QVector<quint16> encodeAxis(const align::Axis3& a); bool decodeAxis(const QVector<quint16>& w, int nOff, align::Axis3* pOut);
qint32 scaleToInt(double d); double intToScale(qint32 n);
```
- [ ] 用例：编解码（负数、四舍五入远离零、溢出拒）；仿真平台增益 / 延时 / 停止旗；PLC 运动在内存字 IO 上的握手（写目标 → 请求 1 → 等到位 1 → 请求 0）、超时、停止旗、到位后读当前轴位。
- [ ] 红 → 实现 → 绿 → 提交 `feat(装配): Q1-6 运动输出适配器`。

### Task 7: 触发中枢与 PLC 通用映射

**Files:** Create `src/01视觉内核/装配/AsmTriggerHub.h/.cpp`、`AsmPlcPoller.h/.cpp`；Test `src/tests/TestAsmTrigger.cpp`

**Interfaces:**
```cpp
struct AsmRequest { AsmAction eAction = AsmAction::None; AsmSource eSource = AsmSource::Manual; int nProduct = -1; quint64 nPartNo = 0; };
struct AsmCompletion { quint64 nReqId = 0; AsmRequest req; vision::RunOutcome outcome = vision::RunOutcome::Rejected; bool bOk = false;
                       AsmErr eErr = AsmErr::None; QString strErr; bool bHasAxis = false; align::Axis3 axisOut;
                       bool bHasDev = false; align::Pose poseDev; int nLoops = 0; quint64 nRunSeq = 0; };
class IAsmRunPort { public: virtual ~IAsmRunPort() = default;
    virtual bool requestRun(const vision::RunRequest& req, vision::RunReplyFn fn, QString* pErr) = 0; virtual void abortRequest(quint64 nReqId) = 0; };
class AsmTriggerHub {
public:
    AsmTriggerHub(std::shared_ptr<AsmRuntime> pRt, IAsmRunPort* pPort);
    bool fire(const AsmRequest& req, quint64* pReqId, AsmErr* pErr, QString* pMsg);
    bool busy() const; void abort();
    using CompletionFn = std::function<void(const AsmCompletion&)>; int addListener(CompletionFn fn); void removeListener(int nId);
    AsmCompletion last() const;
};
class AsmPlcPoller { public: AsmPlcPoller(AsmTriggerHub* pHub, align::IBvWordIo* pIo, int nBase, int nPollMs);
    bool start(QString* pErr); void stop(); void pollOnce(); };   // pollOnce 可在用例里同步调
```
- [ ] 用例（假运行口：可延时、可回 Timeout / Rejected / Aborted）：忙拒、完成后可再触发、品种越界、未知命令、各结局映射成错误码；PLC 握手全程（状态 0→1→2/3/4、命令清 0 后状态回 0、忙时新命令回 4/1、结果字在状态字之前写）；`FakePlc`（Modbus）端到端一轮。
- [ ] 红 → 实现 → 绿 → 提交 `feat(装配): Q1-7 触发中枢与 PLC 通用映射`。
- [ ] **P3 收尾**。

## P4 主干工步

### Task 8: 计算核心

**Files:** Create `src/01视觉内核/装配/AsmCompute.h/.cpp`；Test `src/tests/TestAsmCompute.cpp`

**Interfaces:**
```cpp
struct AsmPointIn { int nPoint = 0; bool bValid = false; align::CoordPos img; align::Axis3 axis; align::CalibInfo calib; };
struct AsmComputeIn { QVector<AsmPointIn> vecTargets; QVector<AsmPointIn> vecObjects;   // 按点号升序、等长
                      align::PlatformParam plat; align::OffsetEntry offset; align::AxisMoveLimit limit; };
struct AsmComputeOut { align::AlignOutputs out; bool bOverrun = false; int nBranch = -1; };
AsmErr computeAssembly(const AsmComputeIn& in, AsmComputeOut* pOut, QString* pDetail);
```
- [ ] 用例：N = 2、4 与「直接按 FACO 顺序调数学函数」逐位相同；N = 1 用角度（纯旋转输入：输出 D = 角差）；N = 6 走刚体最小二乘、角度归一；无标定 / 标定无效 / 点无效 / N 不等 / N > 5 且有补偿 → 各自错误码；超限判 C。
- [ ] 红 → 实现 → 绿 → 提交 `feat(装配): Q1-8 计算核心`。

### Task 9: 拍照、计算、闭环、复检工步

**Files:** Create `src/01视觉内核/装配/AsmToolsCapture.h/.cpp`、`AsmToolsSolve.h/.cpp`、`AsmToolsLoop.h/.cpp`、`AsmToolsRecheck.h/.cpp`、`AsmStepCore.h/.cpp`（拍照与计算两步给工具与复合节点共用）；Test `src/tests/TestAsmTools.cpp`、`src/tests/TestAsmLoop.cpp`、`src/tests/AsmTestSupport.h`

**Interfaces:**
```cpp
struct AsmCaptureResult { bool bAllOk = false; QVector<AsmMark> vecMarks; QVector<int> vecPoints; QStringList lstFailed; QString strErr; };
bool captureRole(AsmRuntime& rt, AsmRole eRole, int nTimeoutMs, const std::atomic_bool& bStop, AsmCaptureResult* pOut);   // 写引擎变量
AsmErr computeFromVars(AsmRuntime& rt, AsmComputeOut* pOut, QString* pDetail);
```
工具输出（多行字段按点号升序）：拍照 `point / position / x / y / angle / score / found / axisX / axisY / axisD / ok / err`；计算 `dX / dY / dD / axisX / axisY / axisD / overrun / ok / err`；
闭环 `loops / converged / dX / dY / dD / axisX / axisY / axisD / ok / err`；复检 `dX / dY / dD / ok / err`。
- [ ] `AsmTestSupport.h`：像素级虚拟平台（与 `VirtualXydPlatform` 同一套世界模型，按位置表给出每个位置的相机、目标 / 对象 Mark）+ 实现 `IPositionPort` 的假端口 + 仿真平台联动。
- [ ] 用例：拍照全成 / 部分失败 / 端口超时 / 停止旗；计算读变量；闭环 N = 1、2、4、一台相机两个位置，起始偏差（0.3, −0.2, 0.8°）三轮内收敛、复检残差 < 0.005；增益 0.9 欠冲仍收敛；maxTimes = 1 判没收敛；停工位中途退出；追踪子步齐全。
- [ ] 红 → 实现 → 绿 → 提交 `feat(装配): Q1-9 拍照、计算、闭环与复检工步`。
- [ ] **P4 收尾**。

## P5 端到端与性能

### Task 10: 与 AlignEngine FACO 逐位比对

**Files:** Test `src/tests/TestAsmVsAlignEngine.cpp`
- [ ] `AlignEngineRig`（N = 2、4，不分离）+ `VirtualXydPlatform` 跑 FTGT → FOBJ → FACO 取回复的 A；装配侧同一组像素、轴位、真标定经主干「拍目标 → 拍对象 → 计算」得 A；逐位相同（`==`，不放容差）。
- [ ] 提交 `test(装配): Q1-10 与 AlignEngine FACO 逐位比对`。

### Task 11: 组合根、虚拟场景与图像级端到端

**Files:**
- Create: `src/01视觉内核/装配/AsmSceneRenderer.h/.cpp`、`src/10应用/AssemblyAssembler.h/.cpp`
- Modify: `src/10应用/main.cpp`、`src/10应用/HeadlessRunner.cpp`、`src/10应用/CMakeLists.txt`、`src/11宿主/CMakeLists.txt`（如需）
- Test: `src/tests/TestAsmAssembler.cpp`

**Interfaces:**
```cpp
class AsmSceneRenderer { public:
    static bool fromJson(const QJsonObject& scene, const QString& strDir, AsmSceneRenderer* pOut, QString* pErr);
    bool renderAt(const align::Axis3& axis, QString* pErr);                  // 写各相机 frame.png（临时文件 + 改名）
    bool writeReference(QString* pErr);                                        // 起始位姿 → 各相机 ref.png
    bool trueCalib(const QString& strCamera, const align::Axis3& q, align::CalibInfo* pOut) const; };
class AssemblyAssembler { public:
    explicit AssemblyAssembler(std::shared_ptr<assembly::AsmRuntimeDirectory> pDir);
    void setDataRoot(const QString& strRecipesDir);
    bool prepare(const vision::Solution& sol, QString* pErr);                  // SolutionAssembler::build 之前：画参考图与首帧、补真标定
    bool build(const vision::Solution& sol, SolutionAssembler& sa, QString* pErr);
    bool start(QString* pErr); void stop(); bool isActive() const;
    QStringList stations() const; assembly::AsmTriggerHub* hub(const QString& strStation);
    std::shared_ptr<assembly::AsmRuntime> runtime(const QString& strStation) const; QStringList warnings() const; };
```
- [ ] 用例（临时 root、模拟相机文件夹、粗定位节点、仿真平台 + 虚拟场景）：N = 1、2、4 与「一台相机两个位置」各跑一次全流程，收敛且复检残差 < 0.005 mm；同一方案里同时有对位工位时两边互不干扰；装配校验拒绝主干被改过的方案并点名。
- [ ] 红 → 实现 → 绿 → 提交 `feat(装配): Q1-11 组合根、虚拟场景与图像级端到端`。

### Task 12: 性能闸门

**Files:** Create `src/10应用/评测/AsmBench.cpp`（独立可执行目标 `quartz_asm_bench`，只链 `quartz_assembly` 与依赖）
- [ ] 同一组输入：基线 = 直接调 FACO 那串函数 1000 次；装配 = `FlowEngine::run` 跑主干「计算」1000 次；另测「中枢 fire → 回复」端到端 200 次。Release 下出均值 / P99 / 差值；差值 ≤ 1 ms 判过。结果写进 `docs/reference/q1-assembly-bench.md`。
- [ ] 提交 `perf(装配): Q1-12 性能闸门`。
- [ ] **P5 收尾**。

## P6 界面与演示

### Task 13: 阶段板、动作条与工步追踪面板

**Files:** Create `src/09界面/装配/AssemblyHooks.h`、`AsmStageBoard.h/.cpp`、`AsmTracePanel.h/.cpp`、`src/09界面/装配/CMakeLists.txt`（或并入 `09界面/CMakeLists.txt`）；Modify `RunWindow.h/.cpp`、`FlowEditController.h/.cpp`、`main.cpp`

**Interfaces:**
```cpp
struct AsmStatusView { bool bBusy = false; QString strProduct; QStringList lstProducts; assembly::AsmCompletion last; quint64 nTraceRev = 0; };
struct AssemblyHooks {
    std::function<bool(const QString&)> fnIsAssembly;
    std::function<bool(const QString&, assembly::AsmAction, QString*)> fnFire;
    std::function<AsmStatusView(const QString&)> fnStatus;
    std::function<QVector<assembly::AsmTraceEntry>(const QString&)> fnTrace;
    std::function<bool(const QString&, int, QString*)> fnSelectProduct;
    std::function<bool(const QString&, const assembly::AssemblyDef&, QString*)> fnApplyTable; };
```
- [ ] 子进程界面用例（offscreen）：装配工位时画布格换成阶段板、预览格换成追踪面板；点卡片选中节点、属性面板显示该节点参数；按「全流程」后追踪面板出一条、节点条数对。
- [ ] 红 → 实现 → 绿 → 提交 `feat(界面): Q1-13 阶段板、动作条与工步追踪`。

### Task 14: 拍照位置表编辑

**Files:** Create `src/09界面/装配/AsmPositionTable.h/.cpp`；Modify `AsmStageBoard`
- [ ] 用例：增删行（1–16 边界按钮灰）、随动不可选并提示 Q10、改相机 / 用途 / 点号后经 `fnApplyTable` 重生成，审计里有一条「拍照位置表」。
- [ ] 提交 `feat(界面): Q1-14 拍照位置表编辑`。

### Task 15: 演示方案与收尾

**Files:** Create `recipes/demo_assembly.json`；Test `src/tests/TestAsmDemo.cpp`（演示方案能装、主干与生成器一致、一轮全流程收敛）
- [ ] 截图（`scripts/shot_setup.ps1 -Solution recipes\demo_assembly.json`）看阶段板与追踪；全目标构建零警告、全量两遍、节点健康；评审（只读子代理，规范 + 设计两轴）→ 修正；DEVLOG、HANDOFF（叠放新节）、memory。
- [ ] 起软件给用户验证最终版本；推送 / PR 等用户点头。
