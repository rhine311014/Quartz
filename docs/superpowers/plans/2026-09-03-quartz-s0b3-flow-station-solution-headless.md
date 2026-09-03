# S0-b3 实施计划：abi v2、Flow/FlowEngine、Station/StationRunner、Solution 与热更新、无头跑方案、运行画面工位列表

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让一份方案 JSON 真正跑起来：加载方案 → 每个工位一条线程、一条有界帧队列 → 相机帧进队 → 按拓扑序跑算子链 → 发布 `RunRecord` → 属性表改值下一轮生效；`quartz.exe --headless --solution x.json` 无头跑通空方案与带模板算子的方案；运行画面左侧列出工位并显示实时计数。

**Architecture:** 先把 S0-b2 终审留下的 ABI 决定一次做完并把 `kAbiVersion` 升到 2（`ToolStatus::Aborted`、`Frame` 持池保活、`RunContext`/`ToolContext` 一次加齐字段并写死「改结构即升版本」、`ToolContext` 由 `RunContext` 构造、注册表缓存 `ParamSpec`）。内核按 spec §5.4–5.6 分四件：`Flow`（DAG 数据模型 + JSON，未知键保留）、`FlowEngine`（全静态可重入，v1 串行，节点间查停止标志与截止时间，基准坐标系取自上游节点的 `base` 坐标系表项）、`StationRunner`（组合一个 `WorkerHost` 工作线程 + 一条 `FrameQueue`，Continuous/Hardware 走「有帧就跑」，Software 走「软触发后带超时等帧」，热更新在两轮之间应用，发布走 `std::function`）、`Solution`（JSON 读写、`setParam` 校验修正回显、脏标记、`paramChanged` 回调）。应用层无头模式把方案装配成「相机 → 工位」对象图；界面层加 `SignalBridge` 把发布回调转成 Qt 信号，运行画面左侧工位列表显示计数。Comm 触发、从机执行器、判定算子、标定都不在本切片。

**Tech Stack:** C++20、Qt 6.10.1（Core、Gui、Widgets）、HALCON 26.05 Progress XL、doctest、CMake 预设、MSVC / VS 2026。

**Spec:** `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`（§2 原则 2/3/4/7、§4.4、§5.1–5.6、§9、§10、§13、§14 S0/S1、§16 第 1 条、§17）。前置：`docs/验收记录-S0b2.md`「待 S1 / 待 S0-b3 计划决定」（本计划对第 2–7 条的回答见 Task 1 的裁定段）与「遗留 Minor」#4、#5、#6。

## Global Constraints

- 依赖只许向下：`ui → adapter → vision → foundation`；`abi` 只准依赖 foundation、QtCore、HALCON；算子插件只链 `quartz_abi`；`quartz_vision` 不得出现 QtGui/QtWidgets；`quartz_ui` 可依赖 vision/abi/QtWidgets，不许直接调 HALCON 绘图算子。
- **ABI 规则**：`RunContext`、`ToolContext`、`Frame`、`ToolStatus`、`ITool`、`IToolRegistry`、`ParamSpec`、`FieldDesc`、`ResultTable` 任一改动即升 `kAbiVersion`；本切片升到 **2**（Task 1），之后本切片不再改 abi。`ToolStatus` 只准尾部追加；`ITool` 新虚函数只准尾部追加。
- 判据只有一份（spec §2 原则 3）：`RunReport.bOk` 只是「全部节点 Ok」的汇总，**不是**产品判定；判定算子是 S1 的事，本切片任何地方不得再造一个「OK/NG」。
- 参数只有一处可改（§2 原则 4）：`Solution::setParam` 是唯一入口，按 `ParamSpec` 校验修正并回显；`ITool::applyParams` 收到的是已校验值集，算子可防御性再校验但不得依赖它回显。
- 异常不穿线程（§2 原则 7）：算子 `run()` 绝不抛；`FlowEngine::run` 把算子抛出的异常（不该发生）转成 `Failed` 并记录；工位线程顶层由 `WorkerHost::HostThread` 兜底。
- 每工位一条有界帧队列（§2 原则 2）：容量与帧龄来自方案的 `queue` 段，缺省用 `FrameQueue.h` 的两个常量；六个队列数随 `RunRecord` 一起发布。
- §16 第 1 条（相机超时）的落点在 `StationRunner.h` 的 `kSoftTriggerTimeoutPolicy` 注释块，本切片实现「超时发布一条无帧的 Timeout 记录」并在注释里留位置给用户写决策。
- 全部 target 统一 `HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN`；MSVC `/W4 /permissive- /utf-8`，**零警告**。
- 命名：camelCase；成员 `m_` + 类型前缀（`m_nX m_strX m_bX m_pX m_vecX m_mapX m_hoX`）；全局 `g_`；静态 `s_`；局部带类型前缀；类与文件 PascalCase；HALCON 对象 `ho`、`HTuple` 用 `ht`。
- 注释一律以 `20260903 ZJH ` 开头并说明为什么（含短尾注）；简体中文；UTF-8 无 BOM。
- 每次代码修改后 `DEVLOG.md` 顶部当日段加条目（时间取 `Get-Date -Format HH:mm`）；**每个任务的提交都带 DEVLOG 条目**；提交只 `git add` 本任务的具体路径；提交信息末尾空一行加 `Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>`；不推送。
- 测试：doctest 单 exe；过滤验证一律 `-sf="*Test<文件>*"`；`scripts\run_tests.ps1` 末行 `RESULT total=N passed=N failed=0` 是判据（匹配 0 条会以 4 退出）；本切片计数 79 → 80 → 84 → 88 → 92 → 96 → 97 → 98；每任务全量跑三遍；`%TEMP%` 不得残留 `quartz_*`。
- 界面无自动化测试（工位列表按人工验收记「部分」）；`SignalBridge` 用 `QCoreApplication` 级测试。
- 计时类测试给足余量（周期 ≥ 50 ms、等待用「上限轮询」而非固定 sleep），避免 CI 抖动。

---

## 本计划对「待 S0-b3 计划决定」的回答（执行期视为裁定）

| # | 事项 | 决定 |
|---|---|---|
| 2 | `RunContext`/`ToolContext` 冻结 | Task 1 一次加齐：`RunContext{ strStation, nRunSeq, nDeadlineUs }`，`ToolContext{ nNodeIndex }`；`ToolContext` 只能由 `RunContext&` 构造；`RunContext.h` 写明「改这两个结构 = 升 kAbiVersion」；`kAbiVersion = 2` |
| 3 | 协作停止状态码 | 两者都做：追加 `ToolStatus::Aborted`（算子在长循环里看见 `stopRequested()` 返回它），`FlowEngine` 在节点间查 `pStop` 短路；`RunReport.bAborted` 与 `bOk` 分开，停止不算失败 |
| 4 | 校验与回显归属 | 宿主（`Solution::setParam`）唯一校验并回显修正；`applyParams` 契约改为「收到已校验值集」，签名不变 |
| 5 | 帧与池生命周期 | `Frame` 加 `std::shared_ptr<void> pKeepAlive` 持住池；`SimCamera` 的池改 `shared_ptr`；`BlockPoolRegistry` 改持 `weak_ptr` 并自动剔除已死的池；相机先于帧析构不再是错误 |
| 6 | `ToolRegistry` 契约 | v1 不做热卸载；`PluginHost::loadAll` 只在主线程、启动时调一次，写进头文件；注册表加 `paramSpecs(type)` 缓存与 `has(type)` |
| 7 | `setThreadNum` | `StationRunner` 的工作线程 `onStarted` 里调，线程数由装配方按 `物理核数 / 工位数` 算，最小 1 |

---

## 文件结构

| 路径 | 职责 | 任务 |
|---|---|---|
| `src/01视觉内核/abi/{ToolStatus,Frame,RunContext,ToolContext,ITool,ToolPluginAbi}.h` | abi v2 | T1 |
| `src/01视觉内核/ToolRegistry.h/.cpp`、`PluginHost.h` | `paramSpecs` 缓存、`has`、契约注释 | T1 |
| `src/03相机/FrameBuilder.h/.cpp`、`SimCamera.h/.cpp`、`src/10应用/HeadlessRunner.cpp`、`src/tests/TestSimCamera.cpp`、`TestPluginHost.cpp`、`TestTemplatePlugin.cpp` | 池 `shared_ptr`、`buildFrame` 加池参数、`ToolContext` 构造改法、指纹断言 | T1 |
| `src/06检测工具/00模板/TemplateTool.cpp` | 停止返回 `Aborted` | T1 |
| `src/01视觉内核/Flow.h/.cpp` | DAG 模型、JSON、validate、topoOrder、predecessors | T2 |
| `src/01视觉内核/FlowEngine.h/.cpp` | `FlowInstance`、`instantiate`、`run`、`NodeReport/RunReport` | T3 |
| `src/01视觉内核/Station.h/.cpp`、`RunRecord.h`、`StationRunner.h/.cpp` | 工位定义、运行记录、工位线程 | T4 |
| `src/01视觉内核/Solution.h/.cpp` | 方案 JSON、`setParam` 热更新、脏标记、缺省方案 | T5 |
| `src/10应用/{CommandLine,HeadlessRunner}.h/.cpp`、`SolutionAssembler.h/.cpp` | `--solution`、方案装配（相机 → 工位）、统计输出 | T6 |
| `src/07适配层/SignalBridge.h/.cpp`、`src/09界面/运行画面/MainWindow.h/.cpp`、`src/09界面/CMakeLists.txt`、`src/10应用/main.cpp` | 发布回调转 Qt 信号、工位列表与计数 | T7 |
| `src/tests/Test{Flow,FlowEngine,StationRunner,Solution,SignalBridge}.cpp`、`TestHeadless.cpp` | 测试 | T2–T7 |
| `docs/验收记录-S0b3.md`、`README.md`、`HANDOFF.md`、各目录 `README.md` | 收尾 | T8 |

---

### Task 1: abi v2 —— `Aborted`、帧持池、上下文冻结、注册表缓存

**Files:**
- Modify: `src/01视觉内核/abi/ToolStatus.h`、`Frame.h`、`RunContext.h`、`ToolContext.h`、`ITool.h`、`ToolPluginAbi.h`
- Modify: `src/01视觉内核/ToolRegistry.h`、`ToolRegistry.cpp`、`PluginHost.h`
- Modify: `src/03相机/FrameBuilder.h`、`FrameBuilder.cpp`、`SimCamera.h`、`SimCamera.cpp`
- Modify: `src/06检测工具/00模板/TemplateTool.cpp`
- Modify: `src/10应用/HeadlessRunner.cpp`（`buildFrame` 调用）
- Modify: `src/tests/TestSimCamera.cpp`、`TestPluginHost.cpp`、`TestTemplatePlugin.cpp`、`TestAbi.cpp`
- Test: `src/tests/TestSimCamera.cpp` 新增一例

**Interfaces:**
- Consumes: S0-b2 的 abi/vision 现状（见上表）。
- Produces: `enum class ToolStatus { Ok, NotFound, BadInput, ConfigError, Failed, Timeout, Aborted }`；`struct Frame { …; std::shared_ptr<void> pKeepAlive; }`；`struct RunContext { FramePtr frame; ResultTable* pTable; std::atomic_bool* pStop; ICommAccess* pComm; const ICalibView* pCalib; IInferenceEngine* pInfer; QString strStation; quint64 nRunSeq; qint64 nDeadlineUs; }`；`struct ToolContext { explicit ToolContext(RunContext& run); QString strNode; int nNodeIndex; RunContext* pRun; HHomMat2D hoBase; QString strError; table() frame() stopRequested() deadlinePassed() }`；`kAbiVersion = 2`；`ToolRegistry::paramSpecs(const QString&) const -> QVector<abi::ParamSpec>`、`ToolRegistry::has(const QString&) const`；`BlockPoolRegistry::add(const std::shared_ptr<foundation::ByteBlockPool>&)`（无 `remove`）；`abi::FramePtr buildFrame(const RawFrame&, const std::shared_ptr<foundation::ByteBlockPool>& pPool, const QString& strCamera, abi::TriggerSource, QString* pErr)`；`std::shared_ptr<foundation::ByteBlockPool> SimCamera::pool() const`。

- [ ] **Step 1: abi 头文件**

`ToolStatus.h` 的枚举与名字函数改为（只在尾部追加）：

```cpp
enum class ToolStatus { Ok, NotFound, BadInput, ConfigError, Failed, Timeout, Aborted };
// 20260903 ZJH Aborted：算子在长循环里看见 stopRequested() 主动退出。它不是失败，引擎把它记成「本轮被停止」而非 NG
inline const char* toolStatusName(ToolStatus s) {
    switch (s) {
    case ToolStatus::Ok:          return "Ok";
    case ToolStatus::NotFound:    return "NotFound";
    case ToolStatus::BadInput:    return "BadInput";
    case ToolStatus::ConfigError: return "ConfigError";
    case ToolStatus::Failed:      return "Failed";
    case ToolStatus::Timeout:     return "Timeout";
    case ToolStatus::Aborted:     return "Aborted";
    }
    return "?";
}
```

`Frame.h` 的结构体末尾加一个字段（其余不动）：

```cpp
    HalconCpp::HImage  hoImage;
    // 20260903 ZJH 持住像素所在的池：帧活着池就不会死（S0-b2 终审建议 4）。类型用 void 是因为 abi 不认识 ByteBlockPool，
    // 也不该认识；谁建帧谁往里放自己的池
    std::shared_ptr<void> pKeepAlive;
```

`RunContext.h` 改为：

```cpp
#pragma once
#include "Frame.h"
#include "ResultTable.h"
#include <QString>
#include <atomic>
namespace quartz::abi {
class ICommAccess; class ICalibView; class IInferenceEngine;
// 20260903 ZJH 一次运行共享的东西（spec §5.4），由 StationRunner 准备；算子经 ToolContext 间接访问。
// ABI 规则：本结构与 ToolContext 的任何字段增删改序 = 升 kAbiVersion。S0-b3 一次加齐可预见字段后冻结（abi v2）
struct RunContext {
    FramePtr           frame;
    ResultTable*       pTable = nullptr;
    std::atomic_bool*  pStop  = nullptr;
    ICommAccess*       pComm  = nullptr;
    const ICalibView*  pCalib = nullptr;
    IInferenceEngine*  pInfer = nullptr;
    QString            strStation;        // 20260903 ZJH 工位名：日志与记录用
    quint64            nRunSeq = 0;       // 20260903 ZJH 工位内运行序号，单调递增
    // 20260903 ZJH 本轮截止（nowUs 单位），0 = 无限
    // 20260903 ZJH 终审 M2：S0-b3 **没有生产写入方**——StationRunner::runOne 组 RunContext 时不设它，StationDef 也
    // 还没有节拍预算字段，所以线上恒为 0，ToolContext::deadlinePassed() 恒返回 false，引擎里那条 Timeout 分支只有
    // 单测走得到。S1 给 StationDef 加节拍预算后由 runOne 填（nowUs() + 预算），算子那时写的提前退出才真正生效
    qint64             nDeadlineUs = 0;
};
}
```

`ToolContext.h` 改为：

```cpp
#pragma once
#include "RunContext.h"
#include "../../00工程底座/Clock.h"
#include <QString>
namespace quartz::abi {
// 20260903 ZJH 单个节点的运行上下文（spec §5.4）。只能由 RunContext 构造：pRun 永不为空；pTable 由引擎保证非空。
// hoBase 默认单位阵：算子里不许出现「有没有基准坐标系」的分支。ABI 规则见 RunContext.h
struct ToolContext {
    explicit ToolContext(RunContext& run) : pRun(&run) { hoBase.HomMat2dIdentity(); }
    QString               strNode;
    int                   nNodeIndex = -1;   // 20260903 ZJH 拓扑序里的位置，报告与界面用
    RunContext*           pRun;
    HalconCpp::HHomMat2D  hoBase;
    QString               strError;
    ResultTable& table() const { Q_ASSERT(pRun->pTable); return *pRun->pTable; }
    const Frame* frame() const { return pRun->frame.get(); }
    bool stopRequested() const { return pRun->pStop && pRun->pStop->load(); }
    // 20260903 ZJH 终审 M2：S0-b3 的 nDeadlineUs 没有生产写入方（恒为 0），所以本函数在线上恒返回 false；
    // S1 由 StationDef 的节拍预算填上之后才会真正生效。算子照常在长循环里查它（写法不用改），只是现在还不会触发
    bool deadlinePassed() const { return pRun->nDeadlineUs > 0 && quartz::foundation::nowUs() > pRun->nDeadlineUs; }
};
}
```

（`Clock.h` 在 foundation 的 include 目录里，abi 已 PUBLIC 链接 foundation，写 `#include "Clock.h"` 即可；上面相对路径只是提醒它来自 00工程底座，实际写 `#include "Clock.h"`。）

`ITool.h` 里 `applyParams` 的注释改为：

```cpp
    // 20260903 ZJH 收到的是宿主（Solution::setParam）已按 ParamSpec 校验并修正过的值集；算子可防御性再校验，
    // 但回显修正是宿主的事，算子不得依赖这里报错来提示用户（abi v2 契约）
    virtual bool applyParams(const ParamSet& params, QString* pErr) = 0;
```

`ToolPluginAbi.h`：

```cpp
// 20260903 ZJH v2（S0-b3）：ToolStatus 追加 Aborted；Frame 加 pKeepAlive；RunContext 加 strStation/nRunSeq/nDeadlineUs；
// ToolContext 改由 RunContext 构造并加 nNodeIndex。任何契约改动即 +1，主程序要求严格相等
inline constexpr quint32 kAbiVersion = 2;
```

- [ ] **Step 2: 注册表缓存与宿主契约**

`ToolRegistry.h` 的 public 段加两个方法、private 段加缓存：

```cpp
    // 20260903 ZJH 静态参数声明按类型缓存：Solution::setParam 校验时不必为了问 ParamSpec 造一个算子；
    // 首次查询构造一次实例取 paramSpecs() 后释放。未知类型返回空表
    QVector<abi::ParamSpec> paramSpecs(const QString& strTypeName) const;
    bool has(const QString& strTypeName) const;
private:
    mutable QMutex                                  m_mutex;
    QMap<QString, Factory>                          m_mapFactories;
    mutable QHash<QString, QVector<abi::ParamSpec>> m_mapSpecCache;   // 20260903 ZJH 同一把 m_mutex 保护
```

`ToolRegistry.cpp` 追加（`unregisterTool` 里同时 `m_mapSpecCache.remove(strTypeName)`）：

```cpp
QVector<abi::ParamSpec> ToolRegistry::paramSpecs(const QString& strTypeName) const {
    {
        QMutexLocker locker(&m_mutex);
        const auto it = m_mapSpecCache.constFind(strTypeName);
        if (it != m_mapSpecCache.constEnd()) return it.value();
    }
    std::unique_ptr<abi::ITool> pTool = create(strTypeName);   // 20260903 ZJH 锁外构造
    if (!pTool) return {};
    const QVector<abi::ParamSpec> vecSpecs = pTool->paramSpecs();
    QMutexLocker locker(&m_mutex);
    m_mapSpecCache.insert(strTypeName, vecSpecs);
    return vecSpecs;
}

bool ToolRegistry::has(const QString& strTypeName) const {
    QMutexLocker locker(&m_mutex);
    return m_mapFactories.contains(strTypeName);
}
```

`PluginHost.h` 的类注释加一段：

```cpp
// 20260903 ZJH 线程契约（S0-b2 终审建议 5）：loadAll 只在主线程、启动时调一次，自身不加锁；v1 不做运行中热卸载
// （Windows 锁住已加载的 DLL，且 HALCON/Qt 对象仍活在里面时卸载等于崩溃）。改插件 → 重启主程序
```

- [ ] **Step 3: 帧持池，登记表改弱引用**

`FrameBuilder.h` 改为：

```cpp
#pragma once
#include "ByteBlockPool.h"
#include "Frame.h"
#include "ICamera.h"
#include <QString>
#include <memory>

namespace quartz::vision {

// 20260903 ZJH HALCON 的 ClearProc 只拿到像素指针，靠登记表反查是哪个池再归还。登记表只持弱引用：
// 池由相机与帧共同持有（Frame::pKeepAlive），谁最后放手谁释放；已死的池在下一次 release 时自动剔除
class BlockPoolRegistry {
public:
    static void add(const std::shared_ptr<foundation::ByteBlockPool>& pPool);
    static bool release(void* pData);   // 找到拥有它的活池并归还；找不到返回 false
    static int  liveCount();            // 20260903 ZJH 测试用：剔除已死后还剩几个
};

// 20260903 ZJH RawFrame → Frame：GenImage1Extern 引用池块，不拷贝；帧持住 pPool 保活；失败时自己把块归还并返回空
abi::FramePtr buildFrame(const RawFrame& raw, const std::shared_ptr<foundation::ByteBlockPool>& pPool,
                         const QString& strCamera, abi::TriggerSource source, QString* pErr);

}
```

`FrameBuilder.cpp` 改为：

```cpp
#include "FrameBuilder.h"
#include <QMutex>
#include <algorithm>
#include <vector>

namespace quartz::vision {
namespace {

QMutex& registryMutex() { static QMutex* s_pMutex = new QMutex; return *s_pMutex; }
std::vector<std::weak_ptr<foundation::ByteBlockPool>>& registryPools() {
    static auto* s_pPools = new std::vector<std::weak_ptr<foundation::ByteBlockPool>>;
    return *s_pPools;
}

// 20260903 ZJH 锁内调用：剔除已经析构的池
void pruneLocked() {
    auto& pools = registryPools();
    pools.erase(std::remove_if(pools.begin(), pools.end(), [](const std::weak_ptr<foundation::ByteBlockPool>& w) { return w.expired(); }), pools.end());
}

// 20260903 ZJH HALCON 在图像最后一个引用消失时调它，可能在任何线程；只做归还，不碰 Qt 对象
void clearProc(void* pData) { BlockPoolRegistry::release(pData); }

}

void BlockPoolRegistry::add(const std::shared_ptr<foundation::ByteBlockPool>& pPool) {
    if (!pPool) return;
    QMutexLocker locker(&registryMutex());
    pruneLocked();
    registryPools().push_back(pPool);
}

bool BlockPoolRegistry::release(void* pData) {
    QMutexLocker locker(&registryMutex());
    pruneLocked();
    for (const auto& w : registryPools()) {
        if (const std::shared_ptr<foundation::ByteBlockPool> p = w.lock(); p && p->owns(pData)) return p->release(p->fromData(pData));
    }
    return false;
}

int BlockPoolRegistry::liveCount() {
    QMutexLocker locker(&registryMutex());
    pruneLocked();
    return static_cast<int>(registryPools().size());
}

abi::FramePtr buildFrame(const RawFrame& raw, const std::shared_ptr<foundation::ByteBlockPool>& pPool,
                         const QString& strCamera, abi::TriggerSource source, QString* pErr) {
    if (!raw.pBlock || raw.nWidth <= 0 || raw.nHeight <= 0 || !pPool) {
        if (pErr) *pErr = QStringLiteral("bad raw frame");
        if (raw.pBlock) BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    if (raw.nChannels != 1) {   // 20260903 ZJH S0 只做 8 位单通道；彩色相机 S2 再加 GenImage3Extern
        if (pErr) *pErr = QStringLiteral("unsupported channels: %1").arg(raw.nChannels);
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    const size_t nNeed = static_cast<size_t>(raw.nWidth) * static_cast<size_t>(raw.nHeight) * static_cast<size_t>(raw.nChannels);
    if (nNeed > raw.pBlock->nBytes) {   // 20260903 ZJH 块比图小：越界读会走 __fastfail 连 dump 都没有，这里先拦
        if (pErr) *pErr = QStringLiteral("block too small: need %1, have %2").arg(nNeed).arg(raw.pBlock->nBytes);
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    auto pFrame = std::make_shared<abi::Frame>();
    try {
        pFrame->hoImage.GenImage1Extern("byte", static_cast<Hlong>(raw.nWidth), static_cast<Hlong>(raw.nHeight),
                                        raw.pBlock->pData, reinterpret_cast<void*>(&clearProc));
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    pFrame->nFrameId   = raw.nFrameId;
    pFrame->nTsUs      = raw.nTsUs;
    pFrame->strCamera  = strCamera;
    pFrame->source     = source;
    pFrame->pKeepAlive = pPool;   // 20260903 ZJH 帧活着池就不会死；相机先析构也没事
    return pFrame;
}

}
```

`SimCamera.h`：`foundation::ByteBlockPool m_pool;` 改为 `std::shared_ptr<foundation::ByteBlockPool> m_pPool;`，`poolStats()` 改为 `return m_pPool->stats();`，public 段加 `std::shared_ptr<foundation::ByteBlockPool> pool() const { return m_pPool; }   // 20260903 ZJH 给 buildFrame 保活用`。

`SimCamera.cpp`：构造函数改为 `SimCamera::SimCamera(const SimCameraConfig& cfg) : m_cfg(cfg), m_pPool(std::make_shared<foundation::ByteBlockPool>()) { BlockPoolRegistry::add(m_pPool); }`；析构只剩 `stopGrab();`（**删掉** `BlockPoolRegistry::remove` 调用）；`open()` 里 `m_pool.` 全部改 `m_pPool->`；`produce()` 里 `m_pool.acquire()`/`m_pool.release(pBlock)` 改 `m_pPool->…`。`SimCamera.h` 的类注释里「相机对象必须比它产出的所有帧活得久」改为「帧持住池，相机可以先于帧析构（abi v2）」。

`HeadlessRunner.cpp` 的取流回调里 `buildFrame(raw, camCfg.strName, …)` 改为 `buildFrame(raw, cam.pool(), camCfg.strName, …)`。

- [ ] **Step 4: 模板算子的停止语义**

`TemplateTool.cpp` 的 `run()` 里停止分支改为 `if (ctx.stopRequested()) { ctx.strError = QStringLiteral("stop requested"); return abi::ToolStatus::Aborted; }`，注释 `// 20260903 ZJH 协作停止返回 Aborted：引擎记「本轮被停止」，不是 NG（abi v2）`。

- [ ] **Step 5: 测试同步与新增**

- `TestAbi.cpp`：`CHECK(fp.nAbiVersion == kAbiVersion);` 保留；再加 `CHECK(kAbiVersion == 2u);`（钉住本切片升版）。
- `TestPluginHost.cpp`：`"nAbiVersion 1 != 999"` 改 `"nAbiVersion 2 != 999"`；两处 `ToolContext ctx; ctx.strNode = …; ctx.pRun = &rc;` 改为 `ToolContext ctx(rc); ctx.strNode = …;`。
- `TestTemplatePlugin.cpp`：同样改 `ToolContext ctx(rc);`。
- `TestSimCamera.cpp`：`buildFrame(raw, "SimB", …)` 等三处加池参数 `buildFrame(raw, cam.pool(), "SimB", …)`；「块太小拒绝并归还」用例里的局部池改为 `auto pPool = std::make_shared<quartz::foundation::ByteBlockPool>();`，`BlockPoolRegistry::add(pPool)`，删掉末尾的 `remove`，`buildFrame(raw, pPool, …)`；`REQUIRE` 之前不再需要登记（弱引用不会留野指针）。新增：

```cpp
TEST_CASE("SimCamera: 相机先析构，帧仍持有像素（abi v2 帧持池）") {
    REQUIRE(HalconEngine::init(nullptr));
    FramePtr pHeld;
    {
        SimCamera cam(smallCam("SimD", 100.0, 4));
        QString strErr;
        REQUIRE(cam.open("SimD", &strErr));
        QMutex mutex;
        REQUIRE(cam.startGrab([&](const RawFrame& raw) {
            FramePtr p = buildFrame(raw, cam.pool(), "SimD", TriggerSource::Continuous, nullptr);
            QMutexLocker locker(&mutex);
            if (p && !pHeld) pHeld = p;                        // 20260903 ZJH 只留第一帧，其余随即归池
        }, &strErr));
        for (int i = 0; i < 50 && !pHeld; ++i) QThread::msleep(10);
        cam.stopGrab();
        REQUIRE(pHeld);
        CHECK(cam.poolStats().nUsed == 1);
    }                                                          // 相机死了，池被帧持住
    CHECK(pHeld->hoImage.Width() == 64);
    CHECK(pHeld->hoImage.GetGrayval(47, 0).L() >= 240);        // 像素仍可读
    pHeld.reset();                                             // 最后一个引用放手：clearProc → 登记表里池已死或归还成功，都不能崩
    CHECK(BlockPoolRegistry::liveCount() >= 0);
}
```

- [ ] **Step 6: 编译、跑全量**

Run: `cmake --build --preset debug --target quartz_tests`（abi 头改动会重编所有插件与测试）；`build\Debug\quartz_tests.exe -sf="*TestSimCamera*"` 三遍；全量三遍
Expected: 零警告；`test cases: 80 | 80 passed | 0 failed | 0 skipped`；fakebad 仍被跳过且原因变成 `nAbiVersion 2 != 999`。

- [ ] **Step 7: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b3 Task 1：abi v2
- **修改文件**: `src/01视觉内核/abi/`（ToolStatus.h Frame.h RunContext.h ToolContext.h ITool.h ToolPluginAbi.h）, `src/01视觉内核/ToolRegistry.h`, `src/01视觉内核/ToolRegistry.cpp`, `src/01视觉内核/PluginHost.h`, `src/03相机/FrameBuilder.h`, `src/03相机/FrameBuilder.cpp`, `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/06检测工具/00模板/TemplateTool.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/tests/TestAbi.cpp`, `src/tests/TestPluginHost.cpp`, `src/tests/TestTemplatePlugin.cpp`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 修改
- **修改内容**: kAbiVersion 升 2：ToolStatus 追加 Aborted；Frame 加 pKeepAlive 持池，池登记表改弱引用自动剔除，相机可先于帧析构；RunContext 加工位名/运行序号/截止时间并写死「改结构即升版本」，ToolContext 由 RunContext 构造并加节点序号与 deadlinePassed；applyParams 契约改为收已校验值集；注册表加 paramSpecs 缓存与 has；PluginHost 写明主线程与不热卸载；模板算子停止返回 Aborted；80 项全绿
- **关联功能**: 契约 v2（设计文档 §5.1–5.4、§5.7；验收记录 S0b2 待决事项 2–7）
```

```powershell
git add "src/01视觉内核/abi" "src/01视觉内核/ToolRegistry.h" "src/01视觉内核/ToolRegistry.cpp" "src/01视觉内核/PluginHost.h" "src/03相机/FrameBuilder.h" "src/03相机/FrameBuilder.cpp" "src/03相机/SimCamera.h" "src/03相机/SimCamera.cpp" "src/06检测工具/00模板/TemplateTool.cpp" "src/10应用/HeadlessRunner.cpp" src/tests/TestAbi.cpp src/tests/TestPluginHost.cpp src/tests/TestTemplatePlugin.cpp src/tests/TestSimCamera.cpp DEVLOG.md
git commit -m "feat(abi): v2 —— Aborted、帧持池、上下文冻结、注册表 ParamSpec 缓存

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 2: Flow —— DAG 数据模型、JSON、validate、topoOrder

**Files:**
- Create: `src/01视觉内核/Flow.h`、`Flow.cpp`
- Modify: `src/01视觉内核/CMakeLists.txt`（源文件列表）、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestFlow.cpp`

**Interfaces:**
- Consumes: `abi::ParamSet`（`fromJson/toJson`）；Task 1 的 `ToolRegistry::has(type)`。
- Produces（`namespace quartz::vision`）：`struct FlowNode { QString strName; QString strType; abi::ParamSet params; double dPosX, dPosY; QJsonObject extra; }`；`struct FlowEdge { QString strFrom; QString strTo; }`；`class Flow { QVector<FlowNode> nodes; QVector<FlowEdge> edges; QJsonObject extra; bool fromJson(const QJsonObject&, QString*); QJsonObject toJson() const; const FlowNode* node(const QString&) const; FlowNode* node(const QString&); QStringList predecessors(const QString&) const; static bool validate(const Flow&, const ToolRegistry*, QString*); static QStringList topoOrder(const Flow&, QString*); }`。JSON 形态：`{"nodes":[{"name","type","params":{…},"pos":{"x","y"},…未知键}],"edges":[{"from","to"}],…未知键}`。

- [ ] **Step 1: 头文件**

`src/01视觉内核/Flow.h`：

```cpp
#pragma once
#include "ParamSet.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

class ToolRegistry;

// 20260903 ZJH 节点：名字进方案文件也进结果表键；type 是算子类型名；pos 画布后期用，v1 只存不画；extra 保留未知键（前向兼容）
struct FlowNode {
    QString       strName;
    QString       strType;
    abi::ParamSet params;
    double        dPosX = 0.0;
    double        dPosY = 0.0;
    QJsonObject   extra;
};

struct FlowEdge {
    QString strFrom;
    QString strTo;
};

// 20260903 ZJH DAG 数据模型（spec §5.4）：连线只定执行顺序，数据一律走结果表。validate 检查无环、名字唯一、类型已注册；
// v1 界面把拓扑序渲染成工具链列表，画布后期读同一模型
class Flow {
public:
    QVector<FlowNode> nodes;
    QVector<FlowEdge> edges;
    QJsonObject       extra;

    bool        fromJson(const QJsonObject& o, QString* pErr);   // 20260903 ZJH 结构错（缺 name/type、边缺端点）返回 false
    QJsonObject toJson() const;
    const FlowNode* node(const QString& strName) const;
    FlowNode*       node(const QString& strName);
    QStringList     predecessors(const QString& strName) const;   // 20260903 ZJH 按 edges 里出现的顺序
    // 20260903 ZJH pRegistry 为空时不检查类型（只看结构）；非空时每个节点的 type 必须已登记
    static bool        validate(const Flow& flow, const ToolRegistry* pRegistry, QString* pErr);
    // 20260903 ZJH Kahn 拓扑序：同一层按名字字典序，保证稳定；成环时返回空并在 pErr 列出环上节点
    static QStringList topoOrder(const Flow& flow, QString* pErr);
};

}
```

- [ ] **Step 2: 实现**

`src/01视觉内核/Flow.cpp`：

```cpp
#include "Flow.h"
#include "ToolRegistry.h"
#include <QJsonArray>
#include <QSet>
#include <algorithm>
#include <map>

namespace quartz::vision {
namespace {
const QString kNodes  = QStringLiteral("nodes");
const QString kEdges  = QStringLiteral("edges");
const QString kName   = QStringLiteral("name");
const QString kType   = QStringLiteral("type");
const QString kParams = QStringLiteral("params");
const QString kPos    = QStringLiteral("pos");
const QString kFrom   = QStringLiteral("from");
const QString kTo     = QStringLiteral("to");
}

bool Flow::fromJson(const QJsonObject& o, QString* pErr) {
    nodes.clear();
    edges.clear();
    extra = QJsonObject();
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (it.key() != kNodes && it.key() != kEdges) extra.insert(it.key(), it.value());   // 20260903 ZJH 未知键原样保留
    }
    const QJsonArray arrNodes = o.value(kNodes).toArray();
    for (int i = 0; i < arrNodes.size(); ++i) {
        const QJsonObject on = arrNodes.at(i).toObject();
        FlowNode node;
        node.strName = on.value(kName).toString();
        node.strType = on.value(kType).toString();
        if (node.strName.isEmpty() || node.strType.isEmpty()) {
            if (pErr) *pErr = QStringLiteral("nodes[%1]: name 与 type 必填").arg(i);
            return false;
        }
        node.params = abi::ParamSet::fromJson(on.value(kParams).toObject());
        const QJsonObject pos = on.value(kPos).toObject();
        node.dPosX = pos.value(QStringLiteral("x")).toDouble(0.0);
        node.dPosY = pos.value(QStringLiteral("y")).toDouble(0.0);
        for (auto it = on.constBegin(); it != on.constEnd(); ++it) {
            if (it.key() != kName && it.key() != kType && it.key() != kParams && it.key() != kPos) node.extra.insert(it.key(), it.value());
        }
        nodes.push_back(node);
    }
    const QJsonArray arrEdges = o.value(kEdges).toArray();
    for (int i = 0; i < arrEdges.size(); ++i) {
        const QJsonObject oe = arrEdges.at(i).toObject();
        FlowEdge edge{oe.value(kFrom).toString(), oe.value(kTo).toString()};
        if (edge.strFrom.isEmpty() || edge.strTo.isEmpty()) {
            if (pErr) *pErr = QStringLiteral("edges[%1]: from 与 to 必填").arg(i);
            return false;
        }
        edges.push_back(edge);
    }
    return true;
}

QJsonObject Flow::toJson() const {
    QJsonObject o = extra;   // 20260903 ZJH 先放未知键，再用已知键覆盖：已知键永远以内存里的为准
    QJsonArray arrNodes;
    for (const FlowNode& node : nodes) {
        QJsonObject on = node.extra;
        on.insert(kName, node.strName);
        on.insert(kType, node.strType);
        on.insert(kParams, node.params.toJson());
        QJsonObject pos;
        pos.insert(QStringLiteral("x"), node.dPosX);
        pos.insert(QStringLiteral("y"), node.dPosY);
        on.insert(kPos, pos);
        arrNodes.push_back(on);
    }
    QJsonArray arrEdges;
    for (const FlowEdge& edge : edges) {
        QJsonObject oe;
        oe.insert(kFrom, edge.strFrom);
        oe.insert(kTo, edge.strTo);
        arrEdges.push_back(oe);
    }
    o.insert(kNodes, arrNodes);
    o.insert(kEdges, arrEdges);
    return o;
}

const FlowNode* Flow::node(const QString& strName) const {
    for (const FlowNode& n : nodes) if (n.strName == strName) return &n;
    return nullptr;
}

FlowNode* Flow::node(const QString& strName) {
    for (FlowNode& n : nodes) if (n.strName == strName) return &n;
    return nullptr;
}

QStringList Flow::predecessors(const QString& strName) const {
    QStringList lst;
    for (const FlowEdge& e : edges) if (e.strTo == strName) lst << e.strFrom;
    return lst;
}

bool Flow::validate(const Flow& flow, const ToolRegistry* pRegistry, QString* pErr) {
    QSet<QString> setNames;
    for (const FlowNode& n : flow.nodes) {
        if (n.strName.isEmpty()) { if (pErr) *pErr = QStringLiteral("节点名不能为空"); return false; }
        if (setNames.contains(n.strName)) { if (pErr) *pErr = QStringLiteral("节点名重复：%1").arg(n.strName); return false; }
        setNames.insert(n.strName);
        if (pRegistry && !pRegistry->has(n.strType)) {
            if (pErr) *pErr = QStringLiteral("节点 %1 的类型 %2 未登记（插件未加载？）").arg(n.strName, n.strType);
            return false;
        }
    }
    for (const FlowEdge& e : flow.edges) {
        if (!setNames.contains(e.strFrom) || !setNames.contains(e.strTo)) {
            if (pErr) *pErr = QStringLiteral("连线 %1 -> %2 引用了不存在的节点").arg(e.strFrom, e.strTo);
            return false;
        }
        if (e.strFrom == e.strTo) { if (pErr) *pErr = QStringLiteral("节点 %1 自环").arg(e.strFrom); return false; }
    }
    QString strTopoErr;
    if (topoOrder(flow, &strTopoErr).size() != flow.nodes.size()) {   // 20260903 ZJH 空流程拓扑序也是空，size 相等即无环
        if (pErr) *pErr = strTopoErr;
        return false;
    }
    return true;
}

QStringList Flow::topoOrder(const Flow& flow, QString* pErr) {
    // 20260903 ZJH std::map 按名字有序：同一层里字典序小的先出，顺序与节点在 JSON 里的书写顺序无关，稳定可复现
    std::map<QString, int> mapIndegree;
    std::map<QString, QStringList> mapSucc;
    for (const FlowNode& n : flow.nodes) { mapIndegree[n.strName] = 0; mapSucc[n.strName] = QStringList(); }
    for (const FlowEdge& e : flow.edges) {
        if (!mapIndegree.count(e.strFrom) || !mapIndegree.count(e.strTo)) continue;   // 悬空边由 validate 报，这里跳过
        ++mapIndegree[e.strTo];
        mapSucc[e.strFrom] << e.strTo;
    }
    std::map<QString, int> mapReady;   // 用作有序集合
    for (const auto& [strName, nDeg] : mapIndegree) if (nDeg == 0) mapReady[strName] = 0;
    QStringList lstOrder;
    while (!mapReady.empty()) {
        const QString strName = mapReady.begin()->first;
        mapReady.erase(mapReady.begin());
        lstOrder << strName;
        for (const QString& strNext : mapSucc[strName]) {
            if (--mapIndegree[strNext] == 0) mapReady[strNext] = 0;
        }
    }
    if (lstOrder.size() != static_cast<qsizetype>(mapIndegree.size())) {
        QStringList lstCycle;
        for (const auto& [strName, nDeg] : mapIndegree) if (nDeg > 0) lstCycle << strName;
        if (pErr) *pErr = QStringLiteral("流程成环，环上节点：%1").arg(lstCycle.join(QStringLiteral(", ")));
        return QStringList();
    }
    return lstOrder;
}

}
```

- [ ] **Step 3: CMake**

`src/01视觉内核/CMakeLists.txt` 的源文件列表在 `PluginHost.cpp` 之后加 `Flow.h` `Flow.cpp`；`src/tests/CMakeLists.txt` 加 `TestFlow.cpp`。

- [ ] **Step 4: 测试**

`src/tests/TestFlow.cpp`：

```cpp
// 20260903 ZJH 流程模型：JSON 往返与未知键、结构校验、稳定拓扑序、前驱查询
#include <doctest/doctest.h>
#include "Flow.h"
#include "ToolRegistry.h"
#include <QJsonArray>
#include <QJsonDocument>

using namespace quartz::vision;

static QJsonObject parse(const char* szJson) { return QJsonDocument::fromJson(QByteArray(szJson)).object(); }

static Flow chainFlow() {
    Flow f;
    REQUIRE(f.fromJson(parse(R"({
        "nodes": [
            {"name": "图像源", "type": "A", "params": {}},
            {"name": "形状匹配", "type": "A", "params": {"minScore": 0.7}},
            {"name": "卡尺", "type": "A", "params": {"threshold": 30}},
            {"name": "判定", "type": "A", "params": {}}
        ],
        "edges": [
            {"from": "图像源", "to": "形状匹配"},
            {"from": "形状匹配", "to": "卡尺"},
            {"from": "卡尺", "to": "判定"}
        ]
    })"), nullptr));
    return f;
}

TEST_CASE("Flow: JSON 往返恒等且未知键保留") {
    const QJsonObject o = parse(R"({
        "canvas": {"zoom": 1.5},
        "nodes": [{"name": "n1", "type": "A", "params": {"k": 1}, "pos": {"x": 10, "y": 20}, "note": "keep"}],
        "edges": []
    })");
    Flow f;
    QString strErr;
    REQUIRE(f.fromJson(o, &strErr));
    CHECK(f.extra.value("canvas").toObject().value("zoom").toDouble() == doctest::Approx(1.5));
    REQUIRE(f.nodes.size() == 1);
    CHECK(f.nodes[0].extra.value("note").toString() == "keep");
    CHECK(f.nodes[0].dPosX == doctest::Approx(10.0));
    CHECK(f.nodes[0].params.value("k").toInt() == 1);
    const QJsonObject back = f.toJson();
    Flow f2;
    REQUIRE(f2.fromJson(back, &strErr));
    CHECK(f2.toJson() == back);                                          // 20260903 ZJH load(save()) 恒等
    CHECK(back.value("canvas").toObject().value("zoom").toDouble() == doctest::Approx(1.5));
    CHECK(back.value("nodes").toArray().at(0).toObject().value("note").toString() == "keep");
    Flow bad;
    CHECK_FALSE(bad.fromJson(parse(R"({"nodes":[{"name":"x"}]})"), &strErr));   // 缺 type
    CHECK(strErr.contains("type"));
    CHECK_FALSE(bad.fromJson(parse(R"({"nodes":[],"edges":[{"from":"a"}]})"), &strErr));   // 缺 to
}

TEST_CASE("Flow: validate 拒绝重名、悬空边、自环、成环与未登记类型") {
    ToolRegistry registry;
    QString strErr;
    REQUIRE(registry.registerTool("A", [] { return std::unique_ptr<quartz::abi::ITool>(); }, &strErr));
    Flow f = chainFlow();
    CHECK(Flow::validate(f, &registry, &strErr));
    CHECK(Flow::validate(f, nullptr, &strErr));                           // 不查类型也过
    Flow dup = chainFlow();
    dup.nodes[1].strName = "图像源";
    CHECK_FALSE(Flow::validate(dup, nullptr, &strErr));
    CHECK(strErr.contains("重复"));
    Flow dangling = chainFlow();
    dangling.edges.push_back({"卡尺", "不存在"});
    CHECK_FALSE(Flow::validate(dangling, nullptr, &strErr));
    CHECK(strErr.contains("不存在"));
    Flow self = chainFlow();
    self.edges.push_back({"卡尺", "卡尺"});
    CHECK_FALSE(Flow::validate(self, nullptr, &strErr));
    CHECK(strErr.contains("自环"));
    Flow cyc = chainFlow();
    cyc.edges.push_back({"判定", "图像源"});
    CHECK_FALSE(Flow::validate(cyc, nullptr, &strErr));
    CHECK(strErr.contains("成环"));
    Flow unknown = chainFlow();
    unknown.nodes[0].strType = "Nope";
    CHECK_FALSE(Flow::validate(unknown, &registry, &strErr));
    CHECK(strErr.contains("未登记"));
    Flow empty;
    CHECK(Flow::validate(empty, &registry, &strErr));                     // 20260903 ZJH 空流程合法：无头跑空方案靠它
}

TEST_CASE("Flow: topoOrder 稳定且同层按名字打破平局") {
    const Flow chain = chainFlow();
    QString strErr;
    CHECK(Flow::topoOrder(chain, &strErr) == QStringList{"图像源", "形状匹配", "卡尺", "判定"});
    Flow diamond;
    REQUIRE(diamond.fromJson(parse(R"({
        "nodes": [{"name":"汇","type":"A"},{"name":"b","type":"A"},{"name":"源","type":"A"},{"name":"a","type":"A"}],
        "edges": [{"from":"源","to":"a"},{"from":"源","to":"b"},{"from":"a","to":"汇"},{"from":"b","to":"汇"}]
    })"), &strErr));
    CHECK(Flow::topoOrder(diamond, &strErr) == QStringList{"源", "a", "b", "汇"});   // 书写顺序被打乱也一样
    Flow cyc = chainFlow();
    cyc.edges.push_back({"判定", "形状匹配"});
    CHECK(Flow::topoOrder(cyc, &strErr).isEmpty());
    CHECK(strErr.contains("形状匹配"));
    CHECK(Flow::topoOrder(Flow(), &strErr).isEmpty());                     // 空流程
}

TEST_CASE("Flow: predecessors 与 node 查找") {
    Flow f = chainFlow();
    CHECK(f.predecessors("卡尺") == QStringList{"形状匹配"});
    CHECK(f.predecessors("图像源").isEmpty());
    REQUIRE(f.node("卡尺") != nullptr);
    CHECK(f.node("卡尺")->params.value("threshold").toInt() == 30);
    CHECK(f.node("没有") == nullptr);
    f.node("卡尺")->params.set("threshold", 40);
    CHECK(f.node("卡尺")->params.value("threshold").toInt() == 40);
}
```

- [ ] **Step 5: 编译、跑全量**

Run: `cmake --build --preset debug --target quartz_tests`；`build\Debug\quartz_tests.exe -sf="*TestFlow*"` 三遍；全量三遍
Expected: 零警告；`test cases: 84 | 84 passed | 0 failed | 0 skipped`。

- [ ] **Step 6: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b3 Task 2：Flow 数据模型
- **修改文件**: `src/01视觉内核/Flow.h`, `src/01视觉内核/Flow.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestFlow.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: DAG 数据模型：节点（名、类型、参数、位置、未知键保留）与连线；JSON 往返恒等；validate 查名字唯一、边端点、自环、成环、类型已登记；Kahn 拓扑序同层按名字稳定；前驱查询；84 项全绿
- **关联功能**: 视觉内核（设计文档 §5.4）
```

```powershell
git add "src/01视觉内核/Flow.h" "src/01视觉内核/Flow.cpp" "src/01视觉内核/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestFlow.cpp DEVLOG.md
git commit -m "feat(vision): Flow 数据模型、JSON 往返、validate 与拓扑序

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 3: FlowEngine —— 实例化、串行执行、报告、热更新入口

**Files:**
- Create: `src/01视觉内核/FlowEngine.h`、`FlowEngine.cpp`
- Modify: `src/01视觉内核/CMakeLists.txt`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestFlowEngine.cpp`（内建测试算子 `SpyTool`，spec §5.7「测试用的假算子内建在测试里」）

**Interfaces:**
- Consumes: Task 1 的 `RunContext`（`pStop`、`nDeadlineUs`、`pTable`）、`ToolContext(RunContext&)`、`ToolStatus::Aborted`、`ToolRegistry::create/paramSpecs/has`；Task 2 的 `Flow`（`validate/topoOrder/predecessors/node`）；`ResultTable::keyOf/hasFrameMat/frameMat`；`nowUs()`。
- Produces（`namespace quartz::vision`）：`struct NodeReport { QString strName; abi::ToolStatus status; qint64 nUs; QString strErr; }`；`struct RunReport { bool bOk; bool bAborted; qint64 nTotalUs; QVector<NodeReport> nodes; }`；`struct FlowInstance { Flow flow; QStringList order; std::map<QString, std::unique_ptr<abi::ITool>> tools; std::map<QString, QStringList> preds; }`；`class FlowEngine { static bool instantiate(const Flow&, ToolRegistry&, FlowInstance&, QString*); static RunReport run(FlowInstance&, abi::RunContext&); static bool applyParams(FlowInstance&, const QString& strNode, const abi::ParamSet&, QString* pErr, QStringList* pCorrections); }`。约定：算子若为下游提供基准坐标系，写结果表坐标系项 `<节点名>.base`；引擎给每个节点的 `hoBase` = 第一个前驱的 `<前驱>.base`（无则单位阵）。

- [ ] **Step 1: 头文件**

`src/01视觉内核/FlowEngine.h`：

```cpp
#pragma once
#include "Flow.h"
#include "ITool.h"
#include "RunContext.h"
#include "ToolRegistry.h"
#include <QString>
#include <QStringList>
#include <QVector>
#include <map>
#include <memory>

namespace quartz::vision {

// 20260903 ZJH 一次运行的报告（spec §5.4）：bOk 只是「全部节点 Ok」的汇总，不是产品判定（判定归判定算子，§2 原则 3）；
// bAborted 与 bOk 分开：被停止不是失败
struct NodeReport {
    QString         strName;
    abi::ToolStatus status = abi::ToolStatus::Ok;
    qint64          nUs = 0;
    QString         strErr;
};
struct RunReport {
    bool                bOk = false;
    bool                bAborted = false;
    qint64              nTotalUs = 0;
    QVector<NodeReport> nodes;
};

// 20260903 ZJH 实例化后的流程：算子有状态（模板、缓存），一个工位线程独占一份；flow 是实例化时的参数快照
// 20260903 ZJH 终审 M5：`flow` 只是实例化那一刻的快照。改它**不会**同步 `order`/`tools`/`preds`——
// 加节点、删节点、改连线之后必须重新 instantiate，否则 run() 按老的 order 走、在 tools/preds 里查不到新名字
// （查不到会抛 std::out_of_range，被 run() 自己接住转成 Failed）。热更新参数走 applyParams，那条路才会同步快照
struct FlowInstance {
    Flow                                              flow;
    QStringList                                       order;   // 拓扑序
    std::map<QString, std::unique_ptr<abi::ITool>>    tools;   // 20260903 ZJH std::map：QHash 要求值可拷贝，unique_ptr 不行
    std::map<QString, QStringList>                    preds;   // 每节点的前驱（按连线顺序）
};

// 20260903 ZJH 全静态无成员，可重入（spec §5.4）。v1 串行；节点间查停止标志与截止时间
class FlowEngine {
public:
    // 20260903 ZJH validate → 拓扑序 → 逐节点 create、按 ParamSpec 校验参数、applyParams；任一失败返回 false 并说明节点
    static bool instantiate(const Flow& flow, ToolRegistry& registry, FlowInstance& out, QString* pErr);
    // 20260903 ZJH 停止标志置位：当前节点记 Aborted、后面不跑、bAborted=true；截止已过：该节点记 Timeout、继续记后面的；
    // 节点 Failed 不中断后续（判定算子要看见缺值）；算子抛出的异常（不该发生）转 Failed 并记文本
    static RunReport run(FlowInstance& inst, abi::RunContext& rc);
    // 20260903 ZJH 热更新入口：按该算子的 ParamSpec 校验修正后 applyParams，并把修正后的值写回 inst.flow 的快照；两轮之间调
    static bool applyParams(FlowInstance& inst, const QString& strNode, const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);
};

}
```

- [ ] **Step 2: 实现**

`src/01视觉内核/FlowEngine.cpp`：

```cpp
#include "FlowEngine.h"
#include "Clock.h"
#include "Logger.h"
#include "ResultTable.h"
#include <exception>

namespace quartz::vision {

bool FlowEngine::instantiate(const Flow& flow, ToolRegistry& registry, FlowInstance& out, QString* pErr) {
    if (!Flow::validate(flow, &registry, pErr)) return false;
    FlowInstance inst;
    inst.flow = flow;
    inst.order = Flow::topoOrder(flow, pErr);
    if (inst.order.size() != flow.nodes.size()) return false;
    for (const QString& strName : inst.order) {
        FlowNode* pNode = inst.flow.node(strName);
        std::unique_ptr<abi::ITool> pTool = registry.create(pNode->strType);
        if (!pTool) { if (pErr) *pErr = QStringLiteral("节点 %1：无法创建类型 %2").arg(strName, pNode->strType); return false; }
        // 20260903 ZJH 参数在宿主侧校验修正（§2 原则 4）；修正后的值写回快照，算子拿到的就是它
        abi::ParamSet params = pNode->params;
        QString strParamErr;
        if (!abi::ParamSet::validate(pTool->paramSpecs(), params, &strParamErr)) {
            if (pErr) *pErr = QStringLiteral("节点 %1 参数无效：%2").arg(strName, strParamErr);
            return false;
        }
        if (!pTool->applyParams(params, &strParamErr)) {
            if (pErr) *pErr = QStringLiteral("节点 %1 applyParams 失败：%2").arg(strName, strParamErr);
            return false;
        }
        pNode->params = params;
        inst.preds[strName] = flow.predecessors(strName);
        inst.tools[strName] = std::move(pTool);
    }
    out = std::move(inst);
    return true;
}

RunReport FlowEngine::run(FlowInstance& inst, abi::RunContext& rc) {
    RunReport rep;
    const qint64 nStart = foundation::nowUs();
    bool bAllOk = true;
    for (int i = 0; i < inst.order.size(); ++i) {
        const QString& strName = inst.order[i];
        NodeReport nr;
        nr.strName = strName;
        if (rc.pStop && rc.pStop->load()) {
            nr.status = abi::ToolStatus::Aborted;
            nr.strErr = QStringLiteral("stop requested");
            rep.nodes.push_back(nr);
            rep.bAborted = true;
            break;
        }
        if (rc.nDeadlineUs > 0 && foundation::nowUs() > rc.nDeadlineUs) {
            nr.status = abi::ToolStatus::Timeout;   // 20260903 ZJH 截止已过：不跑但记下来，后面每个节点都记，判定算子看得见缺了什么
            nr.strErr = QStringLiteral("deadline passed");
            rep.nodes.push_back(nr);
            bAllOk = false;
            continue;
        }
        abi::ToolContext ctx(rc);
        ctx.strNode = strName;
        ctx.nNodeIndex = i;
        qint64 nNodeStart = foundation::nowUs();
        try {
            // 20260903 ZJH 终审 M5：两处查表用 at() 而不是 operator[]。非 const 的 operator[] 在键不存在时会**默认插入**：
            // tools 里插进一个空 unique_ptr，紧接着 pTool->run(ctx) 就是空指针解引用——发生在工位线程，
            // WorkerHost 的 try 只接异常接不住访问违例，结果是带 dump 的进程崩溃，栈顶在引擎里，看不出根因是
            // 「有人改了 inst.flow 却没重新 instantiate」。at() 抛 std::out_of_range，被下面自己的 catch 转成 Failed
            // 并把节点名与异常文本记进报告，定位立刻清楚
            const QStringList& lstPreds = inst.preds.at(strName);
            if (!lstPreds.isEmpty()) {
                // 20260903 ZJH 基准坐标系取第一个前驱的 <前驱>.base；没有就是单位阵，算子里不许出现「有没有基准」的分支
                const QString strKey = abi::ResultTable::keyOf(lstPreds.first(), QStringLiteral("base"));
                if (rc.pTable && rc.pTable->hasFrameMat(strKey)) ctx.hoBase = rc.pTable->frameMat(strKey);
            }
            abi::ITool* pTool = inst.tools.at(strName).get();
            nNodeStart = foundation::nowUs();   // 20260903 ZJH 查表与取基准坐标系不算进节点耗时：nUs 的口径仍是「算子自己跑了多久」
            nr.status = pTool->run(ctx);
        } catch (const std::exception& e) {   // 20260903 ZJH 算子契约是绝不抛；真抛了也不许穿透工位线程（§2 原则 7）
            nr.status = abi::ToolStatus::Failed;
            ctx.strError = QStringLiteral("exception: %1").arg(QString::fromUtf8(e.what()));
        } catch (...) {
            nr.status = abi::ToolStatus::Failed;
            ctx.strError = QStringLiteral("non-std exception");
        }
        nr.nUs = foundation::nowUs() - nNodeStart;
        nr.strErr = ctx.strError;
        rep.nodes.push_back(nr);
        if (nr.status == abi::ToolStatus::Aborted) { rep.bAborted = true; break; }
        if (nr.status != abi::ToolStatus::Ok) {
            bAllOk = false;
            QZ_LOGW("FlowEngine", QStringLiteral("%1/%2 node %3 %4: %5").arg(rc.strStation).arg(rc.nRunSeq).arg(strName, QLatin1String(abi::toolStatusName(nr.status)), nr.strErr));
        }
    }
    rep.nTotalUs = foundation::nowUs() - nStart;
    rep.bOk = bAllOk && !rep.bAborted;
    return rep;
}

bool FlowEngine::applyParams(FlowInstance& inst, const QString& strNode, const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    const auto it = inst.tools.find(strNode);
    if (it == inst.tools.end()) { if (pErr) *pErr = QStringLiteral("节点不存在：%1").arg(strNode); return false; }
    abi::ParamSet checked = params;
    if (!abi::ParamSet::validate(it->second->paramSpecs(), checked, pErr, pCorrections)) return false;
    if (!it->second->applyParams(checked, pErr)) return false;
    if (FlowNode* pNode = inst.flow.node(strNode)) pNode->params = checked;   // 快照跟着走，save 出去的是生效值
    return true;
}

}
```

- [ ] **Step 3: CMake**

`src/01视觉内核/CMakeLists.txt` 加 `FlowEngine.h` `FlowEngine.cpp`；`src/tests/CMakeLists.txt` 加 `TestFlowEngine.cpp`。

- [ ] **Step 4: 测试（内建 SpyTool）**

`src/tests/TestFlowEngine.cpp`：

```cpp
// 20260903 ZJH 引擎：实例化、串行报告、基准坐标系传递、失败不中断、停止短路、截止超时、热更新
#include <doctest/doctest.h>
#include "FlowEngine.h"
#include "HalconEngine.h"
#include <QJsonDocument>
#include <QThread>
#include <atomic>

using namespace quartz::vision;
using namespace quartz::abi;

namespace quartz::tests {

// 20260903 ZJH 内建测试算子：可睡、可失败、可为下游发基准坐标系；把自己看到的基准 x 平移与节点序号写进结果表
class SpyTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("Spy"); }
    QString displayName() const override { return QStringLiteral("侦察"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vecSpecs = [] {
            ParamSpec delay; delay.strKey = "delayMs"; delay.strLabel = "睡"; delay.tier = ParamTier::Expert; delay.strGroup = "测试"; delay.type = ParamType::Int; delay.varDefault = 0; delay.varMin = 0; delay.varMax = 1000;
            ParamSpec fail;  fail.strKey = "fail";     fail.strLabel = "失败"; fail.tier = ParamTier::Expert; fail.strGroup = "测试"; fail.type = ParamType::Bool; fail.varDefault = false;
            ParamSpec base;  base.strKey = "emitBase"; base.strLabel = "发基准"; base.tier = ParamTier::Expert; base.strGroup = "测试"; base.type = ParamType::Bool; base.varDefault = false;
            return QVector<ParamSpec>{delay, fail, base};
        }();
        return s_vecSpecs;
    }
    QVector<FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_nDelayMs = checked.value("delayMs").toInt();
        m_bFail = checked.value("fail").toBool();
        m_bEmitBase = checked.value("emitBase").toBool();
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        for (int nLeft = m_nDelayMs; nLeft > 0; nLeft -= 10) {
            if (ctx.stopRequested()) return ToolStatus::Aborted;
            QThread::msleep(static_cast<unsigned long>(nLeft < 10 ? nLeft : 10));
        }
        ctx.table().setScalar(ctx.strNode, "index", {ctx.nNodeIndex});
        ctx.table().setScalar(ctx.strNode, "baseTx", {ctx.hoBase.ConvertToTuple()[2].D()});
        if (m_bEmitBase) {
            HalconCpp::HHomMat2D hoMat;
            hoMat.HomMat2dIdentity();
            ctx.table().setFrameMat(ctx.strNode, "base", hoMat.HomMat2dTranslate(5.0, 7.0));
        }
        if (m_bFail) { ctx.strError = "spy fail"; return ToolStatus::Failed; }
        return ToolStatus::Ok;
    }
    void save(QJsonObject& o) const override { o.insert("delayMs", m_nDelayMs); o.insert("fail", m_bFail); o.insert("emitBase", m_bEmitBase); }
    void load(const QJsonObject& o) override { m_nDelayMs = o.value("delayMs").toInt(); m_bFail = o.value("fail").toBool(); m_bEmitBase = o.value("emitBase").toBool(); }
private:
    int  m_nDelayMs = 0;
    bool m_bFail = false;
    bool m_bEmitBase = false;
};

}

static ToolRegistry& spyRegistry() {
    static ToolRegistry s_registry;
    if (!s_registry.has("Spy")) {
        QString strErr;
        s_registry.registerTool("Spy", [] { return std::unique_ptr<ITool>(new quartz::tests::SpyTool); }, &strErr);
    }
    return s_registry;
}

static Flow chain(const char* szJson) {
    Flow f;
    QString strErr;
    REQUIRE_MESSAGE(f.fromJson(QJsonDocument::fromJson(QByteArray(szJson)).object(), &strErr), strErr.toStdString());
    return f;
}

static const char* kChain = R"({
    "nodes": [{"name":"a","type":"Spy","params":{}},{"name":"b","type":"Spy","params":{}},{"name":"c","type":"Spy","params":{}}],
    "edges": [{"from":"a","to":"b"},{"from":"b","to":"c"}]
})";

TEST_CASE("FlowEngine: 实例化与串行运行，报告含每节点状态、耗时与序号") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst;
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::instantiate(chain(kChain), spyRegistry(), inst, &strErr), strErr.toStdString());
    CHECK(inst.order == QStringList{"a", "b", "c"});
    CHECK(inst.tools.size() == 3);
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    rc.strStation = "工位1";
    rc.nRunSeq = 7;
    const RunReport rep = FlowEngine::run(inst, rc);
    CHECK(rep.bOk);
    CHECK_FALSE(rep.bAborted);
    REQUIRE(rep.nodes.size() == 3);
    CHECK(rep.nodes[1].strName == "b");
    CHECK(rep.nodes[1].status == ToolStatus::Ok);
    CHECK(rep.nodes[1].nUs >= 0);
    CHECK(rep.nTotalUs >= rep.nodes[0].nUs);
    CHECK(table.scalar("b.index")[0].toInt() == 1);
    CHECK(table.scalar("c.index")[0].toInt() == 2);
}

TEST_CASE("FlowEngine: 基准坐标系取自第一个前驱的 base，否则单位阵") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = chain(kChain);
    f.node("a")->params.set("emitBase", true);
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(f, spyRegistry(), inst, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    REQUIRE(FlowEngine::run(inst, rc).bOk);
    CHECK(table.scalar("a.baseTx")[0].toDouble() == doctest::Approx(0.0));   // 没有前驱：单位阵
    CHECK(table.scalar("b.baseTx")[0].toDouble() == doctest::Approx(5.0));   // a 发了 base
    CHECK(table.scalar("c.baseTx")[0].toDouble() == doctest::Approx(0.0));   // b 没发：回到单位阵，不继承
}

TEST_CASE("FlowEngine: 失败不中断后续；停止短路记 Aborted；截止已过记 Timeout") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = chain(kChain);
    f.node("b")->params.set("fail", true);
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(f, spyRegistry(), inst, &strErr));
    {
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        const RunReport rep = FlowEngine::run(inst, rc);
        CHECK_FALSE(rep.bOk);
        CHECK_FALSE(rep.bAborted);
        REQUIRE(rep.nodes.size() == 3);
        CHECK(rep.nodes[1].status == ToolStatus::Failed);
        CHECK(rep.nodes[1].strErr == "spy fail");
        CHECK(table.hasScalar("c.index"));                                    // 20260903 ZJH b 失败了 c 照跑
    }
    {
        ResultTable table;
        std::atomic_bool bStop{true};
        RunContext rc;
        rc.pTable = &table;
        rc.pStop = &bStop;
        const RunReport rep = FlowEngine::run(inst, rc);
        CHECK(rep.bAborted);
        CHECK_FALSE(rep.bOk);
        REQUIRE(rep.nodes.size() == 1);
        CHECK(rep.nodes[0].status == ToolStatus::Aborted);
        CHECK_FALSE(table.hasScalar("a.index"));                              // 一个节点都没跑
    }
    {
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        rc.nDeadlineUs = quartz::foundation::nowUs() - 1;
        const RunReport rep = FlowEngine::run(inst, rc);
        CHECK_FALSE(rep.bOk);
        CHECK_FALSE(rep.bAborted);
        REQUIRE(rep.nodes.size() == 3);
        for (const NodeReport& nr : rep.nodes) CHECK(nr.status == ToolStatus::Timeout);
    }
}

TEST_CASE("FlowEngine: instantiate 拒绝未登记类型；applyParams 热更新生效并回显修正") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow bad = chain(kChain);
    bad.node("a")->strType = "Nope";
    FlowInstance instBad;
    QString strErr;
    CHECK_FALSE(FlowEngine::instantiate(bad, spyRegistry(), instBad, &strErr));
    CHECK(strErr.contains("未登记"));
    FlowInstance inst;
    REQUIRE(FlowEngine::instantiate(chain(kChain), spyRegistry(), inst, &strErr));
    ParamSet ps;
    ps.set("delayMs", 5000);                                                  // 越界，钳到 1000
    QStringList fixes;
    REQUIRE(FlowEngine::applyParams(inst, "a", ps, &strErr, &fixes));
    REQUIRE(fixes.size() == 1);
    CHECK(fixes[0].contains("delayMs"));
    CHECK(inst.flow.node("a")->params.value("delayMs").toInt() == 1000);       // 快照记的是生效值
    CHECK_FALSE(FlowEngine::applyParams(inst, "没有", ps, &strErr));
    ps.set("delayMs", 30);
    REQUIRE(FlowEngine::applyParams(inst, "a", ps, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    const RunReport rep = FlowEngine::run(inst, rc);
    CHECK(rep.bOk);
    CHECK(rep.nodes[0].nUs >= 30000);                                          // 20260903 ZJH 新参数下一轮生效
}
```

- [ ] **Step 5: 编译、跑全量**

Run: `cmake --build --preset debug --target quartz_tests`；`build\Debug\quartz_tests.exe -sf="*TestFlowEngine*"` 三遍；全量三遍
Expected: 零警告；`test cases: 88 | 88 passed | 0 failed | 0 skipped`。

- [ ] **Step 6: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b3 Task 3：FlowEngine
- **修改文件**: `src/01视觉内核/FlowEngine.h`, `src/01视觉内核/FlowEngine.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestFlowEngine.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 流程实例化（校验、拓扑序、逐节点创建与参数校验应用）、串行执行报告（节点状态/耗时/序号、失败不中断、停止短路 Aborted、截止 Timeout、算子异常转 Failed）、基准坐标系取前驱的 base、applyParams 热更新入口回显修正；内建 SpyTool 测试；88 项全绿
- **关联功能**: 视觉内核（设计文档 §5.4、§2 原则 3/4/7）
```

```powershell
git add "src/01视觉内核/FlowEngine.h" "src/01视觉内核/FlowEngine.cpp" "src/01视觉内核/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestFlowEngine.cpp DEVLOG.md
git commit -m "feat(vision): FlowEngine 实例化、串行执行报告与热更新入口

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 4: Station、RunRecord、StationRunner —— 工位线程

**Files:**
- Create: `src/01视觉内核/Station.h`、`Station.cpp`、`RunRecord.h`、`StationRunner.h`、`StationRunner.cpp`
- Modify: `src/01视觉内核/CMakeLists.txt`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestStationRunner.cpp`（用真模板插件 `Template`，从 `plugins/tools` 加载）

**Interfaces:**
- Consumes: Task 2 `Flow`；Task 3 `FlowEngine::instantiate/run/applyParams`、`FlowInstance`、`RunReport`；Task 1 `RunContext`、`ToolRegistry::paramSpecs`；foundation `WorkerHost/WorkerBase`、`BoundedQueue::pop/stats`、`nowUs`、`QZ_LOG*`；`FrameQueue`/`makeFrameQueue`；`HalconEngine::setThreadNum`。
- Produces（`namespace quartz::vision`）：`enum class TriggerMode { Continuous, Hardware, Software, Comm }` + `triggerModeName/triggerModeFromName`；`struct StationDef { strName strExecutor lstCameras trigger nTriggerTimeoutMs nQueueCapacity nQueueMaxAgeMs strCalibration flow extra; fromJson toJson }`；`struct RunRecord { strStation nRunSeq nFrameId nPartNo nFrameTsUs nDoneTsUs source bHasFrame report queueStats }`、`using RecordPublisher = std::function<void(const RunRecord&)>`；`struct StationStats { nRuns nOk nNotOk nAborted nTimeouts nLastUs nAvgUs }`；`class StationRunner { StationRunner(const StationDef&, ToolRegistry&, int nHalconThreads); bool start(QString*); StopResult stop(int); bool isRunning() const; FrameQueue& queue(); void setPublisher(RecordPublisher); void setTriggerFn(std::function<bool()>); bool softTrigger(); bool setParam(node, key, value, QString* pErr, QStringList* pCorrections); StationStats stats() const; const StationDef& def() const; }`。JSON 形态（spec §5.6）：`{"name","executor","cameras":[…],"trigger":{"mode":"Hardware","timeoutMs":500},"queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},"calibration":"…","flow":{…},…未知键}`。

- [ ] **Step 1: Station 与 RunRecord**

`src/01视觉内核/Station.h`：

```cpp
#pragma once
#include "Flow.h"
#include "FrameQueue.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace quartz::vision {

// 20260903 ZJH 四种触发共用一条通路（spec §5.5）：Continuous/Hardware 帧到即跑，Software 软触发后带超时等帧，Comm 由 S3 的 CommTrigger 转成软触发
enum class TriggerMode { Continuous, Hardware, Software, Comm };
const char* triggerModeName(TriggerMode mode);
bool        triggerModeFromName(const QString& strName, TriggerMode* pOut);
// 20260903 ZJH 工位配的触发模式（vision::TriggerMode）→ 帧上要写的触发来源标签（abi::TriggerSource）。
// 两个枚举分属不同层（工位配置 vs 帧元数据），故意不合并成一个类型——任一层以后各自演化（比如 abi 给回放/调试帧
// 加一个新来源）都不牵连另一层；写成显式 switch 而不是 static_cast，多出来的枚举值忘了改这里时不会「数值凑巧对上」。
// 放在这里而不是各调用方本地一份：终审 M1 之后 StationRunner（超时记录）与 SolutionAssembler（扇出标签）都要用它，
// 两份一样的 switch 迟早会改歪一边
abi::TriggerSource triggerSourceOf(TriggerMode mode);

// 20260903 ZJH 工位定义（spec §5.5）：名字、执行器（local 或 slave:<名字>）、相机列表、触发、队列、标定引用、流程；未知键保留
struct StationDef {
    QString     strName;
    QString     strExecutor = QStringLiteral("local");
    QStringList lstCameras;
    TriggerMode trigger = TriggerMode::Continuous;
    int         nTriggerTimeoutMs = 500;
    // 20260903 ZJH 终审 I5：工位线程喂看门狗的期望周期（JSON 可选键 heartbeatMs，工位级）。喂狗间隔 = 一轮流程
    // 的耗时（取到帧就一路跑到发布记录才回到循环顶），周期定得比现场节拍短就会每轮 Warn、十轮升 Alarm，把真报警
    // 全淹掉（WorkerHost 幽灵 worker 那次的教训）。缺省 2000 ms 对得上 v1 模板算子 delayMs 上界 1000 ms 的两倍余量；
    // S1 的形状匹配/卡尺在大图上单轮过秒是常态，现场按实际节拍往上调
    int         nHeartbeatMs = 2000;
    int         nQueueCapacity = kDefaultFrameQueueCapacity;
    qint64      nQueueMaxAgeMs = kDefaultFrameMaxAgeMs;
    QString     strCalibration;
    Flow        flow;
    QJsonObject extra;

    bool        fromJson(const QJsonObject& o, QString* pErr);   // 20260903 ZJH queue.policy 只认 DropOldest（v1）
    QJsonObject toJson() const;
};

}
```

`src/01视觉内核/Station.cpp`：

```cpp
#include "Station.h"
#include <QJsonArray>

namespace quartz::vision {

const char* triggerModeName(TriggerMode mode) {
    switch (mode) {
    case TriggerMode::Continuous: return "Continuous";
    case TriggerMode::Hardware:   return "Hardware";
    case TriggerMode::Software:   return "Software";
    case TriggerMode::Comm:       return "Comm";
    }
    return "?";
}

abi::TriggerSource triggerSourceOf(TriggerMode mode) {
    switch (mode) {
    case TriggerMode::Continuous: return abi::TriggerSource::Continuous;
    case TriggerMode::Hardware:   return abi::TriggerSource::Hardware;
    case TriggerMode::Software:   return abi::TriggerSource::Software;
    case TriggerMode::Comm:       return abi::TriggerSource::Comm;
    }
    return abi::TriggerSource::Continuous;   // 20260903 ZJH 理论到不了：四个 case 已覆盖全部枚举值，纯粹堵 /W4 C4715
}

bool triggerModeFromName(const QString& strName, TriggerMode* pOut) {
    for (TriggerMode m : {TriggerMode::Continuous, TriggerMode::Hardware, TriggerMode::Software, TriggerMode::Comm}) {
        if (strName == QLatin1String(triggerModeName(m))) { if (pOut) *pOut = m; return true; }
    }
    return false;
}

bool StationDef::fromJson(const QJsonObject& o, QString* pErr) {
    static const QStringList s_lstKnown = {QStringLiteral("name"), QStringLiteral("executor"), QStringLiteral("cameras"), QStringLiteral("trigger"),
                                           QStringLiteral("queue"), QStringLiteral("calibration"), QStringLiteral("flow"), QStringLiteral("heartbeatMs")};
    strName = o.value(QStringLiteral("name")).toString();
    if (strName.isEmpty()) { if (pErr) *pErr = QStringLiteral("工位缺 name"); return false; }
    strExecutor = o.value(QStringLiteral("executor")).toString(QStringLiteral("local"));
    lstCameras.clear();
    for (const QJsonValue& v : o.value(QStringLiteral("cameras")).toArray()) lstCameras << v.toString();
    const QJsonObject trig = o.value(QStringLiteral("trigger")).toObject();
    const QString strMode = trig.value(QStringLiteral("mode")).toString(QStringLiteral("Continuous"));
    if (!triggerModeFromName(strMode, &trigger)) { if (pErr) *pErr = QStringLiteral("工位 %1：未知触发模式 %2").arg(strName, strMode); return false; }
    nTriggerTimeoutMs = trig.value(QStringLiteral("timeoutMs")).toInt(500);
    // 20260903 ZJH 终审 I5：心跳周期是可选键，方案里没写就用结构体默认值（2000 ms），不改变已有方案文件的语义。
    // 下界 100 ms 是硬拒绝而不是钳位：喂狗间隔等于一轮流程耗时，比 100 ms 还短的期望周期在真实工位上一定是配错了，
    // 悄悄改成一个用户没写的数字，只会让「工位一直红着」变成一桩查不出来的悬案
    nHeartbeatMs = o.value(QStringLiteral("heartbeatMs")).toInt(nHeartbeatMs);
    if (nHeartbeatMs < 100) { if (pErr) *pErr = QStringLiteral("工位 %1：heartbeatMs 不得小于 100（当前 %2），喂狗间隔等于一轮流程耗时，周期比节拍短会持续误报").arg(strName).arg(nHeartbeatMs); return false; }
    const QJsonObject q = o.value(QStringLiteral("queue")).toObject();
    nQueueCapacity = q.value(QStringLiteral("capacity")).toInt(kDefaultFrameQueueCapacity);
    nQueueMaxAgeMs = static_cast<qint64>(q.value(QStringLiteral("maxAgeMs")).toDouble(static_cast<double>(kDefaultFrameMaxAgeMs)));
    const QString strPolicy = q.value(QStringLiteral("policy")).toString(QStringLiteral("DropOldest"));
    if (strPolicy != QStringLiteral("DropOldest")) { if (pErr) *pErr = QStringLiteral("工位 %1：v1 队列策略只支持 DropOldest").arg(strName); return false; }
    if (nQueueCapacity < 1 || nQueueMaxAgeMs < 0) { if (pErr) *pErr = QStringLiteral("工位 %1：队列容量或帧龄非法").arg(strName); return false; }
    strCalibration = o.value(QStringLiteral("calibration")).toString();
    QString strFlowErr;
    if (!flow.fromJson(o.value(QStringLiteral("flow")).toObject(), &strFlowErr)) { if (pErr) *pErr = QStringLiteral("工位 %1 流程：%2").arg(strName, strFlowErr); return false; }
    extra = QJsonObject();
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) if (!s_lstKnown.contains(it.key())) extra.insert(it.key(), it.value());
    return true;
}

QJsonObject StationDef::toJson() const {
    QJsonObject o = extra;
    o.insert(QStringLiteral("name"), strName);
    o.insert(QStringLiteral("executor"), strExecutor);
    QJsonArray arrCams;
    for (const QString& s : lstCameras) arrCams.push_back(s);
    o.insert(QStringLiteral("cameras"), arrCams);
    QJsonObject trig;
    trig.insert(QStringLiteral("mode"), QLatin1String(triggerModeName(trigger)));
    trig.insert(QStringLiteral("timeoutMs"), nTriggerTimeoutMs);
    o.insert(QStringLiteral("trigger"), trig);
    o.insert(QStringLiteral("heartbeatMs"), nHeartbeatMs);   // 20260903 ZJH 终审 I5：始终写出，往返恒等；读回时缺键才用默认值
    QJsonObject q;
    q.insert(QStringLiteral("capacity"), nQueueCapacity);
    q.insert(QStringLiteral("policy"), QStringLiteral("DropOldest"));
    q.insert(QStringLiteral("maxAgeMs"), static_cast<double>(nQueueMaxAgeMs));
    o.insert(QStringLiteral("queue"), q);
    o.insert(QStringLiteral("calibration"), strCalibration);
    o.insert(QStringLiteral("flow"), flow.toJson());
    return o;
}

}
```

`src/01视觉内核/RunRecord.h`：

```cpp
#pragma once
#include "BoundedQueue.h"
#include "FlowEngine.h"
#include "Frame.h"
#include <QString>
#include <functional>

namespace quartz::vision {

// 20260903 ZJH 一次运行的冻结结果（spec §5.5）。v1 只有引擎报告与队列统计；检查项列表、叠加图元、缩略图随判定算子在 S1 加。
// bHasFrame=false 是软触发超时的记录（§16 第 1 条的落点在 StationRunner.h）
struct RunRecord {
    QString                  strStation;
    quint64                  nRunSeq = 0;
    quint64                  nFrameId = 0;
    quint64                  nPartNo = 0;
    qint64                   nFrameTsUs = 0;
    qint64                   nDoneTsUs = 0;
    abi::TriggerSource       source = abi::TriggerSource::Continuous;
    bool                     bHasFrame = false;
    RunReport                report;
    foundation::QueueStats   queueStats;
};

// 20260903 ZJH 发布走 std::function（spec §5.5）：在工位线程上调用，接收方必须线程安全且不阻塞；适配层转成 Qt 信号
using RecordPublisher = std::function<void(const RunRecord&)>;

}
```

- [ ] **Step 2: StationRunner**

`src/01视觉内核/StationRunner.h`：

```cpp
#pragma once
#include "FlowEngine.h"
#include "FrameQueue.h"
#include "RunRecord.h"
#include "Station.h"
#include "ToolRegistry.h"
#include "WorkerHost.h"
#include <QMutex>
#include <QVariant>
#include <atomic>
#include <functional>
#include <memory>

namespace quartz::vision {

// ======================= 用户决策（设计文档 §16 第 1 条） =======================
// 20260903 ZJH 软触发后相机在 timeoutMs 内没给帧怎么办：停线报警、沿用上一帧、还是重发触发？本切片实现的是
// 「发布一条无帧的超时记录（bHasFrame=false），计入 nTimeouts，不重发」。请用户在此写 5 到 10 行决策，
// 并按决策改 kSoftTriggerTimeoutPolicy 的取值与 StationRunner::publishTimeout 的分支
inline constexpr int kSoftTriggerTimeoutPolicy = 0;   // 0 = 无帧超时记录；1 = 沿用上一帧；2 = 重发触发（后两者待决策后实现）
// ==============================================================================

struct StationStats {
    quint64 nRuns = 0;
    quint64 nOk = 0;
    quint64 nNotOk = 0;
    quint64 nAborted = 0;
    quint64 nTimeouts = 0;
    qint64  nLastUs = 0;
    qint64  nAvgUs = 0;
};

// 20260903 ZJH 工位线程（spec §5.5）：组合一个 WorkerHost（不继承：宿主一次性，每次 start 新建）加一条有界帧队列；
// 循环「等触发 → 取帧 → 跑 FlowEngine → 打包 RunRecord → 发布」。热更新在两轮之间应用：setParam 在调用线程同步校验回显，
// 校验过的值集入队，工作线程下一轮开跑前 applyParams。线程契约：start/stop 彼此串行（m_lifecycleMutex 串行化整个函数体，
// 含 join）；setParam/softTrigger/stats 与它们并发无妨；queue() 的 push 任意线程；发布回调在工作线程上执行；
// stop() 不得在工作线程上调用（例如发布回调内部）——那会让工作线程等自己 join 自己，死锁
// 20260903 ZJH 终审 I3：setParam 之间也可并发——整段「读镜像 → 改一个键 → 校验 → 写回镜像并入队」在同一把
// m_mutex 里做，两个线程各改一个键不会互相覆盖（S1 属性表、S3 远程改参就是第二、第三个调用方）
// 20260903 ZJH 终审建议 4：stop() 拿到 Terminated（工作线程被 TerminateThread 强杀）就置 m_bPoisoned。被杀的
// 线程可能正持着 m_mutex（runOne 的统计段、publish 的取回调段都在锁内），那把锁永远不会被释放，此后任何取锁的
// 成员都会永久死锁。所以中毒之后：start/setParam 直接返回 false 并说明「工位已被强制终止，需重启进程」，
// softTrigger 返回 false，stats() 返回全零且**不取锁**——报错比死锁强得多
class StationRunner {
public:
    using TriggerFn = std::function<bool()>;   // 20260903 ZJH Software 模式：让相机发一次软触发

    StationRunner(const StationDef& def, ToolRegistry& registry, int nHalconThreads = 1);
    ~StationRunner();
    StationRunner(const StationRunner&) = delete;
    StationRunner& operator=(const StationRunner&) = delete;

    bool start(QString* pErr);                        // 20260903 ZJH 实例化流程失败返回 false；已在跑返回 false
    foundation::StopResult stop(int nTimeoutMs = 3000);
    bool isRunning() const;
    FrameQueue& queue() { return *m_pQueue; }
    void setPublisher(RecordPublisher fn);            // 任意时刻可换，锁内拷贝
    void setTriggerFn(TriggerFn fn);
    bool softTrigger();                               // 20260903 ZJH 非 Software 模式或未运行返回 false
    bool setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections = nullptr);
    StationStats stats() const;                       // 20260903 ZJH 中毒（见类注释）后返回全零且不取锁
    const StationDef& def() const { return m_def; }

private:
    class Worker;
    friend class Worker;
    void loopOnce();                                  // 工作线程：一轮
    void applyPendingParams();                        // 工作线程
    void runOne(const abi::FramePtr& pFrame);         // 工作线程
    void publishTimeout();                            // 工作线程：软触发超时
    void publish(const RunRecord& rec);

    StationDef                                 m_def;
    ToolRegistry&                              m_registry;
    int                                        m_nHalconThreads;
    std::unique_ptr<FrameQueue>                m_pQueue;
    std::unique_ptr<FlowInstance>              m_pFlow;             // 20260903 ZJH start 时在调用线程建，之后只有工作线程碰
    std::unique_ptr<foundation::WorkerHost>    m_pHost;
    mutable QMutex                             m_mutex;             // 20260903 ZJH 护 m_publisher、m_triggerFn、m_stats、m_vecPending、m_mapParamMirror、m_pHost
    QMutex                                      m_lifecycleMutex;    // 20260903 ZJH 串行化 start/stop 全程（含 join）；工作线程从不取它，不会死锁
    RecordPublisher                            m_publisher;
    TriggerFn                                  m_triggerFn;
    StationStats                               m_stats;
    QVector<QPair<QString, abi::ParamSet>>     m_vecPending;        // 待应用的（节点，已校验值集）
    QMap<QString, abi::ParamSet>               m_mapParamMirror;    // 20260903 ZJH 每节点当前生效值的镜像：setParam 在调用线程校验用
    std::atomic<bool>                          m_bStop{false};      // 20260903 ZJH 兼作 RunContext::pStop
    std::atomic<bool>                          m_bRunning{false};
    std::atomic<bool>                          m_bPoisoned{false};  // 20260903 ZJH 工作线程被强杀过：m_mutex 可能永远拿不到，见类注释
    std::atomic<bool>                          m_bWaitingFrame{false};
    std::atomic<qint64>                        m_nWaitDeadlineUs{0};
    std::atomic<quint64>                       m_nRunSeq{0};
};

}
```

`src/01视觉内核/StationRunner.cpp`：

```cpp
#include "StationRunner.h"
#include "Clock.h"
#include "CrashGuard.h"
#include "HalconEngine.h"
#include "Logger.h"
#include <QTimer>

namespace quartz::vision {

// 20260903 ZJH 工作线程对象：onStarted 设 HALCON 线程预算并启动自驱动循环；用 singleShot(0) 链式调度而不是死循环，
// 让事件循环能处理 invoke 与 quit（spec §4.4）
class StationRunner::Worker : public foundation::WorkerBase {
public:
    Worker(StationRunner* pOwner, const QString& strName) : WorkerBase(strName), m_pOwner(pOwner) {}
    void onStarted() override {
        QString strErr;
        if (!HalconEngine::setThreadNum(m_pOwner->m_nHalconThreads, &strErr)) QZ_LOGW("StationRunner", QStringLiteral("%1 setThreadNum: %2").arg(name(), strErr));
        scheduleNext();
    }
    void onStopping() override { m_bStopping = true; }
private:
    void scheduleNext() {
        if (m_bStopping || stopRequested()) return;
        QTimer::singleShot(0, this, [this] { beat(); m_pOwner->loopOnce(); scheduleNext(); });
    }
    StationRunner* m_pOwner;
    bool           m_bStopping = false;
};

StationRunner::StationRunner(const StationDef& def, ToolRegistry& registry, int nHalconThreads)
    : m_def(def), m_registry(registry), m_nHalconThreads(nHalconThreads < 1 ? 1 : nHalconThreads)
    , m_pQueue(makeFrameQueue(def.nQueueCapacity, def.nQueueMaxAgeMs)) {}

StationRunner::~StationRunner() { stop(); }

bool StationRunner::start(QString* pErr) {
    QMutexLocker lifecycle(&m_lifecycleMutex);   // 20260903 ZJH Ruling 7：start/stop 全程互斥（含 join），工作线程从不取它，不会死锁
    // 20260903 ZJH 终审建议 4：上一次 stop() 是强杀收场的，被杀线程可能正持着 m_mutex，下面任何取锁的动作都会永久
    // 挂住（连这把生命周期锁一起赔进去）。宁可在这里明确拒绝，让上层看见「需重启进程」，也不要挂死在锁上
    if (m_bPoisoned.load()) { if (pErr) *pErr = QStringLiteral("工位已被强制终止，需重启进程"); return false; }
    if (m_bRunning.load()) { if (pErr) *pErr = QStringLiteral("already running"); return false; }
    auto pFlow = std::make_unique<FlowInstance>();
    if (!FlowEngine::instantiate(m_def.flow, m_registry, *pFlow, pErr)) return false;
    // 20260903 ZJH Ruling 8：把上一轮 setParam 生效过的值集回放到这个新实例上，重启不能悄悄丢掉热更新（spec §5.6「下一轮生效」
    // 一直生效到下次改，不是到下次重启）；持久化进方案文件是 Task 5 的事，这里只保证同进程内 stop()+start() 不丢刚生效的值。
    // FlowEngine::applyParams 校验通过后会把值写回 inst.flow 节点的 params 快照（见 FlowEngine.cpp），所以下面重建镜像时
    // 会自然带上这些回放值，不需要再手工塞回镜像；首次 start 时镜像是空的，回放循环什么也不做
    QMap<QString, abi::ParamSet> mapPrevMirror;
    { QMutexLocker locker(&m_mutex); mapPrevMirror = m_mapParamMirror; }
    for (auto it = mapPrevMirror.constBegin(); it != mapPrevMirror.constEnd(); ++it) {
        QString strReplayErr;
        if (!FlowEngine::applyParams(*pFlow, it.key(), it.value(), &strReplayErr)) QZ_LOGW("StationRunner", QStringLiteral("%1 重启回放 %2 失败：%3").arg(m_def.strName, it.key(), strReplayErr));
    }
    {
        QMutexLocker locker(&m_mutex);
        m_mapParamMirror.clear();
        for (const FlowNode& n : pFlow->flow.nodes) m_mapParamMirror.insert(n.strName, n.params);   // 实例化后的生效值（已含上面回放的热更新值）
        m_vecPending.clear();
    }
    m_pFlow = std::move(pFlow);
    m_bStop.store(false);
    m_bWaitingFrame.store(false);
    // 20260903 ZJH 终审 M7：restart() 只把停止标志放回来，队列里停机前残留的在途帧仍在。这是有意保留的——
    // 换型/改配置重启工位时，停机瞬间已经采到的帧继续跑完比丢掉更符合现场直觉，超龄的由队列的 maxAgeMs
    // （默认 500 ms）自动清掉兜底。S1 若需要「重启即清空」的语义，再给 FrameQueue 加 clear() 并在这里调
    m_pQueue->restart();
    // 20260903 ZJH 终审 I5：心跳周期取工位配的 heartbeatMs，不再写死。原注释「循环每 ≤50 ms 喂一次」只在没帧可跑时
    // 成立——有帧时 beat() 之间隔的是一整轮流程（取帧 + 跑完 FlowEngine + 发布），也就是**喂狗间隔等于一轮流程的
    // 耗时**。周期定得比现场节拍短，看门狗就会每轮 Warn、十轮升 Alarm，工位一直红着，真报警反而没人信了
    auto pHost = std::make_unique<foundation::WorkerHost>(std::make_unique<Worker>(this, m_def.strName), m_def.nHeartbeatMs);
    if (!pHost->start()) {
        // 20260903 ZJH 终审 M4：失败路径必须回滚到「从未 start 过」。上面 restart() 已经把队列放开、m_pFlow 也换了新的，
        // 而 m_bRunning 还是 false，stop() 会走 NotRunning 直接返回，队列从此再没人 stop——相机若已在推帧就一直堆到丢弃
        m_pQueue->stop();
        m_pFlow.reset();
        if (pErr) *pErr = QStringLiteral("worker start failed");
        return false;
    }
    { QMutexLocker locker(&m_mutex); m_pHost = std::move(pHost); }
    m_bRunning.store(true);
    QZ_LOGI("StationRunner", QStringLiteral("%1 started, trigger=%2, nodes=%3").arg(m_def.strName, QLatin1String(triggerModeName(m_def.trigger))).arg(m_pFlow->order.size()));
    return true;
}

foundation::StopResult StationRunner::stop(int nTimeoutMs) {
    QMutexLocker lifecycle(&m_lifecycleMutex);   // 20260903 ZJH Ruling 7：与 start() 共享同一把生命周期锁；绝不能在工作线程（发布回调内）调用本函数，否则工作线程会等自己 join 自己
    if (!m_bRunning.exchange(false)) return foundation::StopResult::NotRunning;
    m_bStop.store(true);                      // 20260903 ZJH 引擎在节点间看它，长算子在 stopRequested 里看它
    m_pQueue->stop();                         // 唤醒卡在 pop 里的工作线程
    std::unique_ptr<foundation::WorkerHost> pHost;
    { QMutexLocker locker(&m_mutex); pHost = std::move(m_pHost); }
    const foundation::StopResult result = pHost ? pHost->stop(nTimeoutMs) : foundation::StopResult::NotRunning;
    if (result == foundation::StopResult::Terminated) {
        // 20260903 ZJH 终审建议 4：被 TerminateThread 杀掉的线程可能正持着 m_mutex（runOne 的统计段、publish 的
        // 取回调段都在锁内），那把锁再也不会被释放。置毒标志让后续 start/setParam/softTrigger 直接报错、stats() 走
        // 不取锁的零值分支，把「永久死锁」换成「一条能查的错误」。恢复只有一条路：重启进程
        m_bPoisoned.store(true);
        QZ_LOGF("StationRunner", QStringLiteral("%1 worker terminated，工位已中毒，需重启进程").arg(m_def.strName));
    }
    QZ_LOGI("StationRunner", QStringLiteral("%1 stopped").arg(m_def.strName));
    return result;
}

bool StationRunner::isRunning() const { return m_bRunning.load(); }
void StationRunner::setPublisher(RecordPublisher fn) { QMutexLocker locker(&m_mutex); m_publisher = std::move(fn); }
void StationRunner::setTriggerFn(TriggerFn fn) { QMutexLocker locker(&m_mutex); m_triggerFn = std::move(fn); }

bool StationRunner::softTrigger() {
    // 20260903 ZJH 终审建议 4：中毒的工位不再接受触发（下面要取 m_mutex 拿触发函数，可能永远拿不到）
    if (m_bPoisoned.load() || !m_bRunning.load() || m_def.trigger != TriggerMode::Software) return false;
    TriggerFn fn;
    { QMutexLocker locker(&m_mutex); fn = m_triggerFn; }
    // 20260903 ZJH 截止时间必须先于抢位写入（Ruling 7）：工作线程（loopOnce）只有看到 waiting=true 才会去读这个截止时间，
    // 先写后抢就不会出现「抢到位但读到的还是上一轮的旧截止时间」而误发假超时；抢位失败的一方白写了几微秒的截止时间，无害
    m_nWaitDeadlineUs.store(foundation::nowUs() + static_cast<qint64>(m_def.nTriggerTimeoutMs) * 1000);
    bool bExpected = false;
    if (!m_bWaitingFrame.compare_exchange_strong(bExpected, true)) return false;   // 20260903 ZJH 原子抢占等帧位：并发调用只有一个赢家，不会双发触发
    if (fn && !fn()) { m_bWaitingFrame.store(false); return false; }
    return true;
}

bool StationRunner::setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections) {
    // 20260903 ZJH 终审建议 4：中毒的工位下面取不到 m_mutex，直接说清楚，别挂死在锁上
    if (m_bPoisoned.load()) { if (pErr) *pErr = QStringLiteral("工位已被强制终止，需重启进程"); return false; }
    const FlowNode* pNode = m_def.flow.node(strNode);   // 20260903 ZJH m_def 是构造后只读的副本，不需要锁
    if (!pNode) { if (pErr) *pErr = QStringLiteral("节点不存在：%1").arg(strNode); return false; }
    const QVector<abi::ParamSpec> vecSpecs = m_registry.paramSpecs(pNode->strType);   // 20260903 ZJH 注册表自带锁与缓存，锁外查
    bool bKnownKey = false;
    for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == strKey) { bKnownKey = true; break; }
    if (!bKnownKey) { if (pErr) *pErr = QStringLiteral("节点 %1 没有参数 %2").arg(strNode, strKey); return false; }
    // 20260903 ZJH 终审 I3：读镜像—改一个键—校验—写回镜像并入队，整段必须在同一把锁里。分成两段（锁外改与校验）时，
    // 两个线程各改同一节点的一个键，都读到同一份旧镜像、各自写回**整套**值集，后写者会把先写者的键覆盖回旧值——
    // 丢的是配置，现场表现为「我明明改了，跑起来还是老值」，比崩溃难查。ParamSet::validate 是纯计算：不回调、不阻塞、
    // 不取别的锁，放锁内跑没有死锁风险，代价只是几微秒。校验失败时 validate 保证 params 不动，镜像也没写，事务语义完整
    QMutexLocker locker(&m_mutex);
    abi::ParamSet params = m_mapParamMirror.value(strNode, pNode->params);
    params.set(strKey, value);
    if (!abi::ParamSet::validate(vecSpecs, params, pErr, pCorrections)) return false;   // 在调用线程同步校验回显（§2 原则 4）
    m_mapParamMirror.insert(strNode, params);
    m_vecPending.push_back({strNode, params});   // 校验过的整套值入队，工作线程两轮之间应用
    return true;
}

StationStats StationRunner::stats() const {
    // 20260903 ZJH 终审建议 4：中毒后**不取锁**——被强杀的工作线程可能正持着 m_mutex，这里一取就是永久挂起，
    // 而 stats() 的调用方是界面刷新与无头统计行，挂住主线程比读到一行零值糟糕得多
    if (m_bPoisoned.load()) return StationStats{};
    QMutexLocker locker(&m_mutex);
    return m_stats;
}

void StationRunner::applyPendingParams() {
    QVector<QPair<QString, abi::ParamSet>> vecPending;
    { QMutexLocker locker(&m_mutex); vecPending.swap(m_vecPending); }
    for (const auto& [strNode, params] : vecPending) {
        QString strErr;
        if (!FlowEngine::applyParams(*m_pFlow, strNode, params, &strErr)) QZ_LOGE("StationRunner", QStringLiteral("%1 applyParams %2: %3").arg(m_def.strName, strNode, strErr));
    }
}

void StationRunner::loopOnce() {
    applyPendingParams();
    const bool bSoftware = m_def.trigger == TriggerMode::Software;
    if (bSoftware && !m_bWaitingFrame.load()) { QThread::msleep(5); return; }   // 20260903 ZJH 没触发就不取帧；小睡让出 CPU
    abi::FramePtr pFrame;
    if (m_pQueue->pop(pFrame, 50)) {
        m_bWaitingFrame.store(false);
        runOne(pFrame);
        return;
    }
    if (bSoftware && foundation::nowUs() > m_nWaitDeadlineUs.load()) {
        m_bWaitingFrame.store(false);
        publishTimeout();
    }
}

void StationRunner::runOne(const abi::FramePtr& pFrame) {
    abi::ResultTable table;
    abi::RunContext rc;
    rc.frame = pFrame;
    rc.pTable = &table;
    rc.pStop = &m_bStop;
    rc.strStation = m_def.strName;
    rc.nRunSeq = m_nRunSeq.fetch_add(1) + 1;
    RunRecord rec;
    rec.strStation = m_def.strName;
    rec.nRunSeq = rc.nRunSeq;
    rec.nFrameId = pFrame->nFrameId;
    rec.nPartNo = pFrame->nPartNo;
    rec.nFrameTsUs = pFrame->nTsUs;
    rec.source = pFrame->source;
    rec.bHasFrame = true;
    rec.report = FlowEngine::run(*m_pFlow, rc);
    rec.nDoneTsUs = foundation::nowUs();
    rec.queueStats = m_pQueue->stats();
    {
        QMutexLocker locker(&m_mutex);
        ++m_stats.nRuns;
        if (rec.report.bAborted) ++m_stats.nAborted;
        else if (rec.report.bOk) ++m_stats.nOk;
        else ++m_stats.nNotOk;
        m_stats.nLastUs = rec.report.nTotalUs;
        m_stats.nAvgUs = m_stats.nAvgUs + (rec.report.nTotalUs - m_stats.nAvgUs) / static_cast<qint64>(m_stats.nRuns);   // 增量均值
    }
    publish(rec);
}

void StationRunner::publishTimeout() {
    RunRecord rec;
    rec.strStation = m_def.strName;
    rec.nRunSeq = m_nRunSeq.fetch_add(1) + 1;
    rec.bHasFrame = false;
    rec.nDoneTsUs = foundation::nowUs();
    // 20260903 ZJH 终审 M1：超时记录的触发源要如实写这个工位是怎么被触发的（Ruling 15 刚立的规矩），不能留默认的
    // Continuous——超时只可能发生在软触发工位上，标成连续触发会让界面/日志里的这条记录指向错误的排查方向。
    // nFrameTsUs 保持 0：这一轮根本没有帧，没有采集时刻可写，读的人靠 bHasFrame=false 分辨
    rec.source = triggerSourceOf(m_def.trigger);
    rec.report.bOk = false;
    rec.queueStats = m_pQueue->stats();
    // 20260903 ZJH 终审 M1：超时**不计入 nRuns**，只计 nTimeouts。nRuns 是「真正跑过流程的轮次」，nAvgUs 是这些轮次
    // 的增量均值（见 runOne）；超时那轮没跑流程、没有耗时可算，计进 nRuns 却不更新 nAvgUs，就会让均值的分母被污染，
    // 超时越多均值被拉得越低。两个数各管各的：nRuns/nAvgUs 说「跑起来有多快」，nTimeouts 说「有多少次压根没跑成」
    { QMutexLocker locker(&m_mutex); ++m_stats.nTimeouts; }
    QZ_LOGW("StationRunner", QStringLiteral("%1 soft trigger timeout after %2 ms").arg(m_def.strName).arg(m_def.nTriggerTimeoutMs));
    publish(rec);
}

void StationRunner::publish(const RunRecord& rec) {
    RecordPublisher fn;
    { QMutexLocker locker(&m_mutex); fn = m_publisher; }
    if (!fn) return;
    try { fn(rec); }
    catch (const std::exception& e) { QZ_LOGE("StationRunner", QStringLiteral("publisher threw: %1").arg(QString::fromUtf8(e.what()))); }
    catch (...) { QZ_LOGE("StationRunner", QStringLiteral("publisher threw")); }
}

}
```

- [ ] **Step 3: CMake**

`src/01视觉内核/CMakeLists.txt` 加 `Station.h Station.cpp RunRecord.h StationRunner.h StationRunner.cpp`；`src/tests/CMakeLists.txt` 加 `TestStationRunner.cpp`。

- [ ] **Step 4: 测试**

`src/tests/TestStationRunner.cpp`：

```cpp
// 20260903 ZJH 工位线程：连续模式取帧跑流程并发布、热更新下一轮生效、软触发一次一条与超时记录、停止与统计
#include <doctest/doctest.h>
#include "FrameBuilder.h"
#include "HalconEngine.h"
#include "PluginHost.h"
#include "SimCamera.h"
#include "StationRunner.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

ToolRegistry& templateRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

StationDef templateStation(const QString& strName, TriggerMode mode) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "工位1", "cameras": ["Sim1"],
        "trigger": {"mode": "Continuous", "timeoutMs": 200},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}
    })").object(), &strErr));
    def.strName = strName;
    def.trigger = mode;
    return def;
}

struct Collector {
    QMutex mutex;
    std::vector<RunRecord> vec;
    RecordPublisher publisher() { return [this](const RunRecord& r) { QMutexLocker l(&mutex); vec.push_back(r); }; }
    size_t count() { QMutexLocker l(&mutex); return vec.size(); }
    // 20260903 ZJH 终审 M9：不提供 last()。停机时在途的那一帧会被协作中止（Aborted、耗时不足），最后一条记录
    // 天生不稳定，Ruling 6/8 已经把两处断言都改成读固定下标；把这个取法留在工具类里只会等着下一个用例误用
    RunRecord at(size_t i) { QMutexLocker l(&mutex); return vec.at(i); }
};

bool waitCount(Collector& c, size_t n, int nMaxMs) {
    for (int i = 0; i < nMaxMs / 10; ++i) { if (c.count() >= n) return true; QThread::msleep(10); }
    return c.count() >= n;
}

struct CamFeed {   // 20260903 ZJH 把模拟相机的帧灌进工位队列
    SimCamera cam;
    explicit CamFeed(double dFps, bool bTrigger) : cam([&] { SimCameraConfig c; c.strName = "Sim1"; c.nWidth = 64; c.nHeight = 48; c.dFps = dFps; c.nPoolBlocks = 8; return c; }()) {
        QString strErr;
        REQUIRE(cam.open("Sim1", &strErr));
        if (bTrigger) REQUIRE(cam.setFeature("TriggerMode", "On", &strErr));
    }
    void feed(StationRunner& runner) {
        QString strErr;
        REQUIRE(cam.startGrab([this, &runner](const RawFrame& raw) {
            FramePtr p = buildFrame(raw, cam.pool(), "Sim1", TriggerSource::Continuous, nullptr);
            if (p) runner.queue().push(std::move(p));
        }, &strErr));
    }
};

}

TEST_CASE("StationRunner: 连续模式取帧跑流程并发布记录") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位A", TriggerMode::Continuous), templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    CHECK_FALSE(runner.start(&strErr));                                     // 已在跑
    CamFeed feed(100.0, false);
    feed.feed(runner);
    REQUIRE(waitCount(col, 10, 3000));
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    CHECK_FALSE(runner.isRunning());
    const RunRecord r0 = col.at(0), r1 = col.at(1);
    CHECK(r0.strStation == "工位A");
    CHECK(r0.bHasFrame);
    CHECK(r1.nRunSeq == r0.nRunSeq + 1);
    CHECK(r1.nFrameId > r0.nFrameId);
    CHECK(r0.report.bOk);
    REQUIRE(r0.report.nodes.size() == 1);
    CHECK(r0.report.nodes[0].strName == "模板");
    CHECK(r0.queueStats.nPushed >= 1);
    CHECK(r0.nDoneTsUs >= r0.nFrameTsUs);
    const StationStats st = runner.stats();
    CHECK(st.nRuns == col.count());
    CHECK(st.nOk == st.nRuns);
    CHECK(st.nAvgUs >= 0);
}

TEST_CASE("StationRunner: 热更新下一轮生效并回显修正，未知键拒绝") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位B", TriggerMode::Continuous), templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE(runner.start(&strErr));
    QStringList fixes;
    REQUIRE(runner.setParam("模板", "delayMs", 5000, &strErr, &fixes));   // 越界：钳到 1000 并回显
    REQUIRE(fixes.size() == 1);
    CHECK(fixes[0] == "delayMs: 5000 -> 1000");
    CHECK_FALSE(runner.setParam("模板", "nope", 1, &strErr));
    CHECK(strErr.contains("没有参数"));
    CHECK_FALSE(runner.setParam("没有", "delayMs", 1, &strErr));
    REQUIRE(runner.setParam("模板", "delayMs", 30, &strErr, &fixes));     // 生效值 30 ms
    CamFeed feed(50.0, false);
    feed.feed(runner);
    REQUIRE(waitCount(col, 5, 3000));
    feed.cam.stopGrab();
    runner.stop();
    // 20260903 ZJH 读第 5 条而不是最后一条（执行期 Ruling 6）：stop() 置停止标志后，在途的那一帧会被算子协作中止（Aborted，耗时不足 30 ms）
    // 并作为末条发布；waitCount 等到 5 条时这 5 条都已完整跑完，且待应用参数在首轮开跑前就已生效
    const RunRecord fifth = col.at(4);
    CHECK(fifth.bHasFrame);
    REQUIRE(fifth.report.nodes.size() == 1);
    CHECK(fifth.report.nodes[0].status == ToolStatus::Ok);
    CHECK(fifth.report.nodes[0].nUs >= 30000);                             // 新参数已生效
}

TEST_CASE("StationRunner: 软触发模式每次触发一条记录，超时发布无帧记录") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位C", TriggerMode::Software), templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    CamFeed feed(100.0, true);                                              // 相机触发模式：只在软触发时产帧
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    QString strErr;
    REQUIRE(runner.start(&strErr));
    feed.feed(runner);
    QThread::msleep(150);
    CHECK(col.count() == 0);                                                // 没触发就没有记录
    for (int i = 0; i < 3; ++i) {
        REQUIRE(runner.softTrigger());
        REQUIRE(waitCount(col, static_cast<size_t>(i + 1), 1000));
    }
    CHECK(col.count() == 3);
    CHECK(col.at(2).bHasFrame);
    runner.setTriggerFn([] { return true; });                               // 20260903 ZJH 触发「成功」但相机不给帧 → 超时
    REQUIRE(runner.softTrigger());
    CHECK_FALSE(runner.softTrigger());                                      // 等帧期间不叠加
    REQUIRE(waitCount(col, 4, 1500));
    const RunRecord t = col.at(3);
    CHECK_FALSE(t.bHasFrame);
    CHECK_FALSE(t.report.bOk);
    CHECK(runner.stats().nTimeouts == 1);
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    CHECK_FALSE(runner.softTrigger());                                      // 停了就拒绝
}

TEST_CASE("StationRunner: 非 Software 模式拒绝软触发；无效流程 start 失败；重启可行") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位D", TriggerMode::Continuous), templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    QString strErr;
    CHECK_FALSE(runner.softTrigger());
    REQUIRE(runner.start(&strErr));
    CHECK_FALSE(runner.softTrigger());
    REQUIRE(runner.setParam("模板", "delayMs", 30, &strErr));                // 20260903 ZJH Ruling 8：热更新值要能扛过 stop()+start() 重启
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    const size_t nCountAtRestart = col.count();                             // 20260903 ZJH 重启前已发布的记录数：重启后第一条记录的下标
    REQUIRE(runner.start(&strErr));                                         // 20260903 ZJH 宿主一次性，但工位可重启（每次新建宿主）
    CHECK(runner.isRunning());
    CamFeed feed(50.0, false);
    feed.feed(runner);
    REQUIRE(waitCount(col, nCountAtRestart + 2, 3000));                     // 20260903 ZJH 重启后至少收到 2 条，避免只等到马上要被 stop() 打断的那条
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    // 20260903 ZJH 取重启后第一条而非最后一条（同 126 行注释的教训）：stop() 可能把在途帧协作中止成 Aborted、耗时不足 30 ms
    const RunRecord firstAfterRestart = col.at(nCountAtRestart);
    CHECK(firstAfterRestart.bHasFrame);
    REQUIRE(firstAfterRestart.report.nodes.size() == 1);
    CHECK(firstAfterRestart.report.nodes[0].status == ToolStatus::Ok);
    CHECK(firstAfterRestart.report.nodes[0].nUs >= 30000);                  // 20260903 ZJH Ruling 8：重启前设的 delayMs=30 在重启后依然生效
    StationDef bad = templateStation("工位E", TriggerMode::Continuous);
    bad.flow.nodes[0].strType = "Nope";
    StationRunner badRunner(bad, templateRegistry(), 1);
    CHECK_FALSE(badRunner.start(&strErr));
    CHECK(strErr.contains("未登记"));
    CHECK_FALSE(badRunner.isRunning());
    // 20260903 ZJH 终审 I5：心跳周期是工位级可选键。JSON 里没写就用默认 2000 ms（老方案文件语义不变），
    // 写了就要能往返；低于 100 ms 直接拒绝而不是钳位——喂狗间隔等于一轮流程耗时，比 100 ms 还短的期望周期
    // 在真实工位上一定是配错的，悄悄改成用户没写过的数字只会让「工位一直红着」变成查不出来的悬案
    StationDef beat = templateStation("工位F", TriggerMode::Continuous);
    CHECK(beat.nHeartbeatMs == 2000);
    beat.nHeartbeatMs = 4000;
    StationDef beatBack;
    REQUIRE(beatBack.fromJson(beat.toJson(), &strErr));
    CHECK(beatBack.nHeartbeatMs == 4000);
    QJsonObject oTooFast = beat.toJson();
    oTooFast.insert("heartbeatMs", 50);
    StationDef rejected;
    CHECK_FALSE(rejected.fromJson(oTooFast, &strErr));
    CHECK(strErr.contains("heartbeatMs"));
}
```

- [ ] **Step 5: 编译、跑全量**

Run: `cmake --build --preset debug --target quartz_tests`；`build\Debug\quartz_tests.exe -sf="*TestStationRunner*"` 三遍；全量三遍
Expected: 零警告；`test cases: 92 | 92 passed | 0 failed | 0 skipped`。若软触发用例在本机抖动，记录观察值，不改阈值。

- [ ] **Step 6: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b3 Task 4：Station、RunRecord 与 StationRunner
- **修改文件**: `src/01视觉内核/Station.h`, `src/01视觉内核/Station.cpp`, `src/01视觉内核/RunRecord.h`, `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 工位定义 JSON（触发、队列、流程、未知键）；运行记录与发布回调；工位线程（组合 WorkerHost + 帧队列，singleShot 链式循环，HALCON 线程预算，Continuous/Hardware 帧到即跑，Software 软触发带超时等帧并发布无帧记录，热更新调用线程校验回显、工作线程两轮之间应用，统计与增量均值）；§16 第 1 条落点；92 项全绿
- **关联功能**: 视觉内核（设计文档 §5.5、§9、§16 第 1 条）
```

```powershell
git add "src/01视觉内核/Station.h" "src/01视觉内核/Station.cpp" "src/01视觉内核/RunRecord.h" "src/01视觉内核/StationRunner.h" "src/01视觉内核/StationRunner.cpp" "src/01视觉内核/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestStationRunner.cpp DEVLOG.md
git commit -m "feat(vision): Station、RunRecord 与 StationRunner 工位线程

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 5: Solution —— 方案 JSON、setParam 热更新、脏标记、缺省方案

**Files:**
- Create: `src/01视觉内核/Solution.h`、`Solution.cpp`
- Modify: `src/01视觉内核/CMakeLists.txt`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestSolution.cpp`

**Interfaces:**
- Consumes: Task 4 `StationDef`、`TriggerMode`；Task 2 `Flow`；Task 3 `FlowEngine::instantiate`（仅测试）；Task 1 `ToolRegistry::paramSpecs/has`；foundation `Paths::recipes/ensureDir`。
- Produces（`namespace quartz::vision`）：`class Solution { int nVersion; QString strName; QVector<StationDef> stations; QJsonObject comm, assets, extra; using ParamChangedFn = std::function<void(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value)>; bool fromJson(const QJsonObject&, QString*); QJsonObject toJson() const; bool load(const QString& strPath, QString*); bool save(const QString& strPath, QString*); StationDef* station(const QString&); const StationDef* station(const QString&) const; bool setParam(strStation, strNode, strKey, value, const ToolRegistry&, QString* pErr, QStringList* pCorrections); void setParamChanged(ParamChangedFn); bool isDirty() const; void clearDirty(); static Solution makeEmpty(const QString& strName); static Solution makeDefault(); static QString defaultPath(); }`。JSON 形态即 spec §5.6 草案（`version name stations comm assets` + 未知键）。

- [ ] **Step 1: 头文件**

`src/01视觉内核/Solution.h`：

```cpp
#pragma once
#include "Station.h"
#include "ToolRegistry.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <functional>

namespace quartz::vision {

// 20260903 ZJH 方案（spec §5.6）：可读 JSON，未知键原样保留（前向兼容），模板/标定/模型只存相对路径（S1 起）。
// 热更新语义：setParam 按 ParamSpec 校验 → 能自动修正的修正并回显，不能的拒绝并给原因 → 写进方案 → 发 paramChanged → 置脏。
// 谁调 setParam 谁负责把回调接到 StationRunner::setParam，本类不认识工位线程。
// 20260903 ZJH 终审 I4：这一跳由装配层的 SolutionAssembler::bindSolution(*this) 接上（build() 成功后调一次），
// 界面/无头都走它，不要在界面层自己去持 StationRunner*——那会绕过「内核到界面只有一条通道」的分层约束
class Solution {
public:
    using ParamChangedFn = std::function<void(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value)>;

    int                 nVersion = 1;
    QString             strName;
    QVector<StationDef> stations;
    QJsonObject         comm;      // 20260903 ZJH S3 才解释，现在原样存
    QJsonObject         assets;    // 20260903 ZJH S1 才解释，现在原样存
    QJsonObject         extra;

    bool        fromJson(const QJsonObject& o, QString* pErr);
    QJsonObject toJson() const;
    bool        load(const QString& strPath, QString* pErr);          // 20260903 ZJH 文件不存在、JSON 坏、结构错都返回 false 并给原因
    bool        save(const QString& strPath, QString* pErr);          // 20260903 ZJH 建父目录、缩进写出，成功后清脏
    StationDef*       station(const QString& strStation);
    const StationDef* station(const QString& strStation) const;

    bool setParam(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value,
                  const ToolRegistry& registry, QString* pErr, QStringList* pCorrections = nullptr);
    void setParamChanged(ParamChangedFn fn) { m_paramChanged = std::move(fn); }
    bool isDirty() const { return m_bDirty; }
    void clearDirty() { m_bDirty = false; }

    static Solution makeEmpty(const QString& strName);   // 20260903 ZJH 零工位：无头跑空方案用
    static Solution makeDefault();                        // 20260903 ZJH 一个工位「工位1」、相机 Sim1、Continuous、一个模板节点「模板」
    static QString  defaultPath();                        // Paths::recipes() + "/default.json"

private:
    ParamChangedFn m_paramChanged;
    bool           m_bDirty = false;
};

}
```

- [ ] **Step 2: 实现**

`src/01视觉内核/Solution.cpp`：

```cpp
#include "Solution.h"
#include "Paths.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

namespace quartz::vision {
namespace {
const QStringList kKnown = {QStringLiteral("version"), QStringLiteral("name"), QStringLiteral("stations"), QStringLiteral("comm"), QStringLiteral("assets")};
}

bool Solution::fromJson(const QJsonObject& o, QString* pErr) {
    nVersion = o.value(QStringLiteral("version")).toInt(1);
    strName = o.value(QStringLiteral("name")).toString();
    stations.clear();
    const QJsonArray arr = o.value(QStringLiteral("stations")).toArray();
    for (int i = 0; i < arr.size(); ++i) {
        StationDef def;
        QString strErr;
        if (!def.fromJson(arr.at(i).toObject(), &strErr)) { if (pErr) *pErr = QStringLiteral("stations[%1]: %2").arg(i).arg(strErr); return false; }
        for (const StationDef& other : stations) {
            if (other.strName == def.strName) { if (pErr) *pErr = QStringLiteral("工位名重复：%1").arg(def.strName); return false; }
        }
        stations.push_back(def);
    }
    comm = o.value(QStringLiteral("comm")).toObject();
    assets = o.value(QStringLiteral("assets")).toObject();
    extra = QJsonObject();
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) if (!kKnown.contains(it.key())) extra.insert(it.key(), it.value());
    m_bDirty = false;
    return true;
}

QJsonObject Solution::toJson() const {
    QJsonObject o = extra;
    o.insert(QStringLiteral("version"), nVersion);
    o.insert(QStringLiteral("name"), strName);
    QJsonArray arr;
    for (const StationDef& def : stations) arr.push_back(def.toJson());
    o.insert(QStringLiteral("stations"), arr);
    o.insert(QStringLiteral("comm"), comm);
    o.insert(QStringLiteral("assets"), assets);
    return o;
}

bool Solution::load(const QString& strPath, QString* pErr) {
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QStringLiteral("打不开方案文件：%1（%2）").arg(strPath, f.errorString()); return false; }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (pErr) *pErr = QStringLiteral("方案 JSON 无效：%1 @%2").arg(parseErr.errorString()).arg(parseErr.offset);
        return false;
    }
    return fromJson(doc.object(), pErr);
}

bool Solution::save(const QString& strPath, QString* pErr) {
    if (!foundation::Paths::ensureDir(QFileInfo(strPath).absolutePath(), pErr)) return false;
    QFile f(strPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (pErr) *pErr = QStringLiteral("写不了方案文件：%1（%2）").arg(strPath, f.errorString()); return false; }
    const QByteArray bytes = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (f.write(bytes) != bytes.size()) { if (pErr) *pErr = QStringLiteral("方案文件写入不完整：%1").arg(strPath); return false; }
    // 20260903 ZJH 终审 M12：write() 只是把字节交给 QFile 的写缓冲，磁盘满、网络盘断开、U 盘拔掉这类错误往往要到
    // flush/close 才现形。原来写完直接 close() 不看返回值、照样 return true 并清脏标记——用户以为存上了，文件其实
    // 是半截的，而脏标记一清，关窗时连「要不要保存」都不会再问。方案存网络盘或 U 盘是产线常规做法，这是真会丢数据。
    // QFileDevice::close() 只在 flush 与引擎关闭都成功时才 unsetError()，所以关完再查 error() 能同时兜住这两种失败
    const bool bFlushed = f.flush();
    f.close();
    if (!bFlushed || f.error() != QFileDevice::NoError) {
        if (pErr) *pErr = QStringLiteral("方案文件落盘失败：%1（%2）").arg(strPath, f.errorString());
        return false;   // 20260903 ZJH 失败不清脏标记：内存里的改动还没安全落盘，方案就还是脏的
    }
    m_bDirty = false;
    return true;
}

StationDef* Solution::station(const QString& strStation) {
    for (StationDef& d : stations) if (d.strName == strStation) return &d;
    return nullptr;
}

const StationDef* Solution::station(const QString& strStation) const {
    for (const StationDef& d : stations) if (d.strName == strStation) return &d;
    return nullptr;
}

bool Solution::setParam(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value,
                        const ToolRegistry& registry, QString* pErr, QStringList* pCorrections) {
    StationDef* pStation = station(strStation);
    if (!pStation) { if (pErr) *pErr = QStringLiteral("工位不存在：%1").arg(strStation); return false; }
    FlowNode* pNode = pStation->flow.node(strNode);
    if (!pNode) { if (pErr) *pErr = QStringLiteral("工位 %1 没有节点 %2").arg(strStation, strNode); return false; }
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);
    if (vecSpecs.isEmpty()) {
        // 20260903 ZJH 终审 M12：「插件没加载」与「这个算子本来就没有参数」是两种完全不同的处境——前者要去插件面板
        // 看指纹为什么不符，后者是用户点错了节点。合成一句「未登记或没有参数」等于把排查方向留给读的人猜
        if (pErr) *pErr = registry.has(pNode->strType) ? QStringLiteral("类型 %1 没有任何参数").arg(pNode->strType)
                                                       : QStringLiteral("类型 %1 未登记：算子插件没加载（看插件面板的跳过原因）").arg(pNode->strType);
        return false;
    }
    bool bKnown = false;
    for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == strKey) { bKnown = true; break; }
    if (!bKnown) { if (pErr) *pErr = QStringLiteral("节点 %1 没有参数 %2").arg(strNode, strKey); return false; }
    abi::ParamSet params = pNode->params;
    params.set(strKey, value);
    if (!abi::ParamSet::validate(vecSpecs, params, pErr, pCorrections)) return false;   // 20260903 ZJH 拒绝时方案不变（validate 保证 io 不动）
    pNode->params = params;
    m_bDirty = true;
    if (m_paramChanged) m_paramChanged(strStation, strNode, strKey, params.value(strKey));   // 回调拿到的是修正后的值
    return true;
}

Solution Solution::makeEmpty(const QString& strName) {
    Solution s;
    s.strName = strName;
    return s;
}

Solution Solution::makeDefault() {
    Solution s;
    s.strName = QStringLiteral("示例线");
    StationDef def;
    def.strName = QStringLiteral("工位1");
    def.lstCameras << QStringLiteral("Sim1");
    def.trigger = TriggerMode::Continuous;
    FlowNode node;
    node.strName = QStringLiteral("模板");
    node.strType = QStringLiteral("Template");
    def.flow.nodes.push_back(node);
    s.stations.push_back(def);
    return s;
}

QString Solution::defaultPath() { return foundation::Paths::recipes() + QStringLiteral("/default.json"); }

}
```

- [ ] **Step 3: CMake**

`src/01视觉内核/CMakeLists.txt` 加 `Solution.h Solution.cpp`；`src/tests/CMakeLists.txt` 加 `TestSolution.cpp`。

- [ ] **Step 4: 测试**

`src/tests/TestSolution.cpp`：

```cpp
// 20260903 ZJH 方案：四层未知键往返、setParam 校验回显与回调、缺省方案可实例化、空方案与坏文件
#include <doctest/doctest.h>
#include "FlowEngine.h"
#include "HalconEngine.h"
#include "PluginHost.h"
#include "Solution.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>

using namespace quartz::vision;

namespace {
ToolRegistry& templateRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
QString tempFile(const char* szTag) {
    return QDir::tempPath() + QStringLiteral("/quartz_solution_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".json");
}
}

TEST_CASE("Solution: load(save()) 恒等且四层未知键保留") {
    const QByteArray json = R"({
        "version": 1, "name": "示例线", "site": "车间A",
        "stations": [{
            "name": "工位1", "executor": "local", "cameras": ["Cam1"], "operatorNote": "keep",
            "trigger": {"mode": "Hardware", "timeoutMs": 500},
            "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
            "calibration": "calib/工位1.json",
            "flow": {"layout": "grid", "nodes": [{"name": "图像源", "type": "ImageSource", "params": {}, "color": "red"}], "edges": []}
        }],
        "comm": {"channels": []}, "assets": {"models": [], "templates": []}
    })";
    Solution s;
    QString strErr;
    REQUIRE_MESSAGE(s.fromJson(QJsonDocument::fromJson(json).object(), &strErr), strErr.toStdString());
    CHECK(s.strName == "示例线");
    REQUIRE(s.stations.size() == 1);
    CHECK(s.stations[0].trigger == TriggerMode::Hardware);
    CHECK(s.stations[0].strCalibration == "calib/工位1.json");
    CHECK(s.extra.value("site").toString() == "车间A");
    CHECK(s.stations[0].extra.value("operatorNote").toString() == "keep");
    CHECK(s.stations[0].flow.extra.value("layout").toString() == "grid");
    CHECK(s.stations[0].flow.nodes[0].extra.value("color").toString() == "red");
    const QString strPath = tempFile("rt");
    REQUIRE(s.save(strPath, &strErr));
    Solution back;
    REQUIRE(back.load(strPath, &strErr));
    CHECK(back.toJson() == s.toJson());                                      // 20260903 ZJH load(save()) 恒等
    const QJsonObject o = back.toJson();
    CHECK(o.value("site").toString() == "车间A");
    CHECK(o.value("stations").toArray().at(0).toObject().value("operatorNote").toString() == "keep");
    QFile::remove(strPath);
}

TEST_CASE("Solution: setParam 校验修正回显、拒绝未知工位/节点/键、回调与脏标记") {
    REQUIRE(HalconEngine::init(nullptr));
    Solution s = Solution::makeDefault();
    QString strErr;
    QStringList fixes;
    struct Seen { QString strStation, strNode, strKey; QVariant value; int nCalls = 0; } seen;
    s.setParamChanged([&seen](const QString& a, const QString& b, const QString& c, const QVariant& v) { seen = {a, b, c, v, seen.nCalls + 1}; });
    CHECK_FALSE(s.isDirty());
    REQUIRE(s.setParam("工位1", "模板", "delayMs", 5000, templateRegistry(), &strErr, &fixes));
    REQUIRE(fixes.size() == 1);
    CHECK(fixes[0] == "delayMs: 5000 -> 1000");
    CHECK(s.station("工位1")->flow.node("模板")->params.value("delayMs").toInt() == 1000);
    CHECK(seen.nCalls == 1);
    CHECK(seen.strStation == "工位1");
    CHECK(seen.strNode == "模板");
    CHECK(seen.value.toInt() == 1000);                                       // 回调拿修正后的值
    CHECK(s.isDirty());
    CHECK_FALSE(s.setParam("没有", "模板", "delayMs", 1, templateRegistry(), &strErr));
    CHECK(strErr.contains("工位不存在"));
    CHECK_FALSE(s.setParam("工位1", "没有", "delayMs", 1, templateRegistry(), &strErr));
    CHECK_FALSE(s.setParam("工位1", "模板", "nope", 1, templateRegistry(), &strErr));
    CHECK(strErr.contains("没有参数"));
    CHECK(seen.nCalls == 1);                                                 // 被拒绝的不回调
    const QString strPath = tempFile("dirty");
    REQUIRE(s.save(strPath, &strErr));
    CHECK_FALSE(s.isDirty());                                                // 存过就不脏
    QFile::remove(strPath);
}

TEST_CASE("Solution: 缺省方案通过校验并能实例化") {
    REQUIRE(HalconEngine::init(nullptr));
    const Solution s = Solution::makeDefault();
    REQUIRE(s.stations.size() == 1);
    CHECK(s.stations[0].strName == "工位1");
    CHECK(s.stations[0].lstCameras == QStringList{"Sim1"});
    CHECK(s.stations[0].nQueueCapacity == kDefaultFrameQueueCapacity);
    QString strErr;
    CHECK(Flow::validate(s.stations[0].flow, &templateRegistry(), &strErr));
    FlowInstance inst;
    CHECK_MESSAGE(FlowEngine::instantiate(s.stations[0].flow, templateRegistry(), inst, &strErr), strErr.toStdString());
    CHECK(inst.order == QStringList{"模板"});
    CHECK(Solution::defaultPath().endsWith("/recipes/default.json"));
}

TEST_CASE("Solution: 空方案往返；文件缺失与 JSON 损坏报错；工位重名拒绝") {
    Solution empty = Solution::makeEmpty("空");
    CHECK(empty.stations.isEmpty());
    Solution back;
    QString strErr;
    REQUIRE(back.fromJson(empty.toJson(), &strErr));
    CHECK(back.strName == "空");
    CHECK(back.toJson() == empty.toJson());
    CHECK_FALSE(back.load(QDir::tempPath() + "/quartz_no_such_solution.json", &strErr));
    CHECK(strErr.contains("打不开"));
    const QString strBad = tempFile("bad");
    { QFile f(strBad); REQUIRE(f.open(QIODevice::WriteOnly)); f.write("{ not json"); }
    CHECK_FALSE(back.load(strBad, &strErr));
    CHECK(strErr.contains("无效"));
    QFile::remove(strBad);
    Solution dup;
    CHECK_FALSE(dup.fromJson(QJsonDocument::fromJson(R"({"stations":[{"name":"x","flow":{}},{"name":"x","flow":{}}]})").object(), &strErr));
    CHECK(strErr.contains("重复"));
}
```

- [ ] **Step 5: 编译、跑全量**

Run: `cmake --build --preset debug --target quartz_tests`；`build\Debug\quartz_tests.exe -sf="*TestSolution*"` 三遍；全量三遍
Expected: 零警告；`test cases: 96 | 96 passed | 0 failed | 0 skipped`；`%TEMP%` 无 `quartz_solution_*.json` 残留。

- [ ] **Step 6: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b3 Task 5：Solution 方案与热更新
- **修改文件**: `src/01视觉内核/Solution.h`, `src/01视觉内核/Solution.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestSolution.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 方案 JSON（version/name/stations/comm/assets，四层未知键保留，工位重名拒绝）、load/save（建目录、缩进、清脏）、setParam 热更新入口（按 ParamSpec 校验修正回显、拒绝时方案不动、paramChanged 回调、脏标记）、缺省方案与空方案；96 项全绿
- **关联功能**: 视觉内核（设计文档 §5.6、§13）
```

```powershell
git add "src/01视觉内核/Solution.h" "src/01视觉内核/Solution.cpp" "src/01视觉内核/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestSolution.cpp DEVLOG.md
git commit -m "feat(vision): Solution 方案 JSON、setParam 热更新与缺省方案

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 6: 方案装配与无头跑方案（`--solution`）

**Files:**
- Create: `src/10应用/SolutionAssembler.h`、`SolutionAssembler.cpp`
- Modify: `src/10应用/CommandLine.h`、`CommandLine.cpp`、`HeadlessRunner.h`、`HeadlessRunner.cpp`、`src/10应用/CMakeLists.txt`、`README.md`（退出码一句）、`src/tests/TestHeadless.cpp`

**Interfaces:**
- Consumes: Task 5 `Solution`（`load/makeEmpty/makeDefault/defaultPath/stations`）；Task 4 `StationRunner`、`StationDef`、`TriggerMode`、`RunRecord`、`RecordPublisher`、`StationStats`；Task 1 `buildFrame(raw, pool, …)`、`SimCamera::pool/setFeature/softTrigger`；`PluginHost/ToolRegistry`；foundation `Paths/CrashGuard/Logger/Watchdog/shutdownFoundation`。
- Produces（`namespace quartz::app`）：`CommandLineOptions::strSolution`（`--solution <file>`）；`HeadlessOptions::strSolution`；`class SolutionAssembler { explicit SolutionAssembler(vision::ToolRegistry&); bool build(const vision::Solution&, const vision::SimCameraConfig& camTemplate, QString*); bool startAll(QString*); void stopAll(); void setPublisher(vision::RecordPublisher); QStringList stationNames() const; vision::StationRunner* runner(const QString&); vision::SimCamera* camera(const QString&); static int halconThreadsPerStation(int nStations); }`；无头退出码新增 **6 = 方案加载失败**；无头输出新增行 `solution=<名> stations=<n>`、`station <名> trigger=<模式> nodes=<k>`、`records=<总> target=<frames>`、`station <名> runs= ok= notOk= aborted= timeouts= avgUs= pushed= popped= dropped= expired= peak=`、`node <工位>/<节点> avgUs= notOk=`。方案来源优先级：`--solution` 指定的文件 → `Paths::recipes()/default.json`（存在时）→ 内建空方案（零工位，直接 `records=0 result=ok`）。`--frames` 语义改为「累计收到多少条记录后停」。

- [ ] **Step 1: 装配器**

`src/10应用/SolutionAssembler.h`：

```cpp
#pragma once
#include "Frame.h"   // 20260903 ZJH Ruling 15：FanoutTarget 直接点名 abi::TriggerSource，不指望靠 RunRecord.h 传递可见
#include "RunRecord.h"
#include "SimCamera.h"
#include "Solution.h"
#include "StationRunner.h"
#include "ToolRegistry.h"
#include <QString>
#include <QStringList>
#include <map>
#include <memory>
#include <vector>

namespace quartz::app {

// 20260903 ZJH 组合根的 v1（10应用 README 的 CompositionRoot 在主从落地时再拆）：把方案装成「相机 → 工位」对象图。
// 每个相机名一台 SimCamera（S2 起按品牌走相机插件），每个 executor==local 的工位一个 StationRunner，
// 相机帧扇出到所有列出它的工位（同一个 FramePtr 进多条队列，帧不可变所以安全）。slave:* 工位记日志跳过（S4）
class SolutionAssembler {
public:
    explicit SolutionAssembler(vision::ToolRegistry& registry);
    ~SolutionAssembler();
    SolutionAssembler(const SolutionAssembler&) = delete;
    SolutionAssembler& operator=(const SolutionAssembler&) = delete;

    bool build(const vision::Solution& solution, const vision::SimCameraConfig& camTemplate, QString* pErr);
    // 20260903 ZJH 终审 I4：§5.6 热更新链的中间一跳。方案侧 setParam 校验修正过之后要有人把值转给对应工位的运行实例，
    // 否则「属性表改值 → 下一轮生效」这条链在装配层断掉，界面只能自己去持 StationRunner*，绕过分层。
    // build() 成功之后调一次；solution 必须比本装配器活得久（回调裸捕获 this，本装配器也必须比 solution 活得久）
    void bindSolution(vision::Solution& solution);
    bool startAll(QString* pErr);   // 20260903 ZJH 先起工位再起相机取流：帧不会丢进没人消费的队列
    void stopAll();                 // 20260903 ZJH 先停相机（源）再停工位
    void setPublisher(vision::RecordPublisher fn);
    QStringList stationNames() const;
    vision::StationRunner* runner(const QString& strStation);
    vision::SimCamera* camera(const QString& strCamera);
    static int halconThreadsPerStation(int nStations);   // 20260903 ZJH 物理核数 / 工位数，最小 1（spec §9 预算）

private:
    // 20260903 ZJH Ruling 13：build() 开局清空、失败回滚清空共用一份实现，避免每处失败分支各写一遍三行 clear()；
    // 见 SolutionAssembler.cpp 里 build() 的作用域守卫注释
    void resetContainers();
    // 20260903 ZJH Ruling 15：扇出目标带上这一站自己的触发源标签，build() 时按 def().trigger 算好存进来，
    // startAll() 的逐帧回调里只读不算——RunRecord.source 要如实反映"这帧是怎么触发出来的"（S1 界面要显示），
    // 不能不看工位配的什么触发模式，一律写死 Continuous
    struct FanoutTarget {
        vision::StationRunner* pRunner;
        abi::TriggerSource     source;
    };
    vision::ToolRegistry&                                        m_registry;
    std::map<QString, std::unique_ptr<vision::SimCamera>>        m_mapCameras;
    std::vector<std::unique_ptr<vision::StationRunner>>          m_vecRunners;
    std::map<QString, std::vector<FanoutTarget>>                  m_mapFanout;   // 相机名 → 消费它的工位（各自带触发源标签）
    bool                                                         m_bStarted = false;
};

}
```

`src/10应用/SolutionAssembler.cpp`：

```cpp
#include "SolutionAssembler.h"
#include "FrameBuilder.h"
#include "Logger.h"
#include <QThread>

namespace quartz::app {

using namespace quartz::vision;

namespace {
// 20260903 ZJH Ruling 13：build() 里除了「已在跑」那条早退，往下任何一条 return false 都必须让三个容器回到清空
// 状态再走——某工位有多台相机、前面几台 open() 成功、后面一台失败时，这一站的局部 pRunner（还没 push 进
// m_vecRunners）在失败分支返回时被析构，但它的裸指针可能已经塞进了前面成功那台相机的 m_mapFanout 条目，
// 不清空就是悬空指针。用一个通用的作用域退出守卫代替在每条 return false 前手写三行 clear()：构造时记下要做的
// 收尾动作，析构时如果没被 dismiss() 就执行；唯一的成功路径（return true 之前）显式 dismiss()，其余分支
// （含以后新增的失败分支）离开作用域时自动收尾，不用每处都记得改。模板而非 std::function：闭包类型在编译期
// 确定，没有类型擦除开销，也不需要额外 #include <functional>
template <typename Fn>
class ScopeGuard {
public:
    explicit ScopeGuard(Fn fn) : m_fn(std::move(fn)) {}
    ~ScopeGuard() { if (m_bArmed) m_fn(); }
    ScopeGuard(const ScopeGuard&) = delete;
    ScopeGuard& operator=(const ScopeGuard&) = delete;
    void dismiss() { m_bArmed = false; }
private:
    Fn   m_fn;
    bool m_bArmed = true;
};
template <typename Fn> ScopeGuard<Fn> makeScopeGuard(Fn fn) { return ScopeGuard<Fn>(std::move(fn)); }
}
// 20260903 ZJH Ruling 15 的触发模式 → 帧触发来源映射原来在这里本地一份；终审 M1 之后 StationRunner 的超时记录
// 也要同一份映射，两处各写一个 switch 迟早改歪一边，故上移到 Station.h/.cpp 的 triggerSourceOf()，理由写在那边

SolutionAssembler::SolutionAssembler(ToolRegistry& registry) : m_registry(registry) {}
SolutionAssembler::~SolutionAssembler() { stopAll(); }

int SolutionAssembler::halconThreadsPerStation(int nStations) {
    const int nCores = QThread::idealThreadCount() > 0 ? QThread::idealThreadCount() : 1;
    const int nPer = nStations > 0 ? nCores / nStations : nCores;
    return nPer < 1 ? 1 : nPer;
}

void SolutionAssembler::resetContainers() {
    // 20260903 ZJH build() 开局清空与失败回滚共用这一份：三个容器永远同生共死，不能只清一部分
    m_mapCameras.clear();
    m_vecRunners.clear();
    m_mapFanout.clear();
}

bool SolutionAssembler::build(const Solution& solution, const SimCameraConfig& camTemplate, QString* pErr) {
    if (m_bStarted) { if (pErr) *pErr = QStringLiteral("already started"); return false; }
    resetContainers();
    // 20260903 ZJH Ruling 13：从这里开始任何一条失败 return 都要让三个容器回到空状态，见上面 ScopeGuard 的注释；
    // 只有函数末尾成功路径会 dismiss()
    auto guard = makeScopeGuard([this] { resetContainers(); });
    int nLocal = 0;
    for (const StationDef& def : solution.stations) if (def.strExecutor == QStringLiteral("local")) ++nLocal;
    const int nThreads = halconThreadsPerStation(nLocal);
    for (const StationDef& def : solution.stations) {
        if (def.strExecutor != QStringLiteral("local")) {
            QZ_LOGW("Assembler", QStringLiteral("station %1 executor %2 not supported yet, skipped").arg(def.strName, def.strExecutor));
            continue;
        }
        if (def.trigger == TriggerMode::Comm) {
            if (pErr) *pErr = QStringLiteral("工位 %1：Comm 触发要 S3 的通信层").arg(def.strName);
            return false;
        }
        auto pRunner = std::make_unique<StationRunner>(def, m_registry, nThreads);
        for (const QString& strCam : def.lstCameras) {
            if (!m_mapCameras.count(strCam)) {
                SimCameraConfig cfg = camTemplate;
                cfg.strName = strCam;
                auto pCam = std::make_unique<SimCamera>(cfg);
                QString strErr;
                if (!pCam->open(strCam, &strErr)) { if (pErr) *pErr = QStringLiteral("相机 %1 打不开：%2").arg(strCam, strErr); return false; }
                m_mapCameras[strCam] = std::move(pCam);
            }
            // 20260903 ZJH Ruling 15：这一站的触发源标签在这里算好存进扇出条目，startAll() 的逐帧回调直接读，不用每帧现算
            m_mapFanout[strCam].push_back({pRunner.get(), triggerSourceOf(def.trigger)});
            if (def.trigger == TriggerMode::Software) {
                // 20260903 ZJH 软触发工位：相机切触发模式，工位的触发函数直接戳相机；一个工位多台相机时戳第一台（v1）
                QString strErr;
                m_mapCameras[strCam]->setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr);
                if (strCam == def.lstCameras.first()) {
                    SimCamera* pCam = m_mapCameras[strCam].get();
                    pRunner->setTriggerFn([pCam] { return pCam->softTrigger(); });
                }
            }
        }
        m_vecRunners.push_back(std::move(pRunner));
    }
    // 20260903 ZJH 终审 I6：同一台相机被多个工位共用时，触发模式必须一致。TriggerMode 是相机自己仅有一份的属性，
    // 一个 Software 工位把它切成 On，共用同一台相机的 Continuous 工位就永远等不到帧——`startAll()` 照样返回 true，
    // 进程照样在跑，那个工位的计数永远是 0，一条错误都不打。「工位安静地不工作」在现场最难查，排查方向还会被
    // 指向相机或算子。装配器是唯一看得见全局扇出关系的地方，检测成本只是一个循环，那就在装配期直接拒绝。
    // 放在这里（guard.dismiss() 之前）：拒绝时守卫照常把三个容器清空回「从未 build 过」
    for (const auto& [strCam, vecTargets] : m_mapFanout) {
        for (size_t i = 1; i < vecTargets.size(); ++i) {
            if (vecTargets[i].source == vecTargets.front().source) continue;
            // 20260903 ZJH 报文用 triggerModeName 而不是把枚举转成整数：现场看到的要是「Continuous 与 Software」，
            // 不是「0 与 2」。工位名从扇出条目里的运行实例反查，两边都点名，用户一眼知道改哪两处
            const StationDef& defFirst = vecTargets.front().pRunner->def();
            const StationDef& defOther = vecTargets[i].pRunner->def();
            if (pErr) *pErr = QStringLiteral("相机 %1 被触发模式不同的工位共用（工位 %2 是 %3，工位 %4 是 %5），v1 不支持")
                                  .arg(strCam, defFirst.strName, QLatin1String(triggerModeName(defFirst.trigger)),
                                       defOther.strName, QLatin1String(triggerModeName(defOther.trigger)));
            return false;
        }
    }
    guard.dismiss();   // 20260903 ZJH 走到这里说明全部工位都装配成功，容器保留，不回滚
    return true;
}

void SolutionAssembler::bindSolution(Solution& solution) {
    // 20260903 ZJH 终审 I4：§5.6 热更新链的中间一跳——方案侧校验通过后，把值转给对应工位的运行实例，下一轮生效。
    // 回调在调用线程（界面/控制线程）同步执行，StationRunner::setParam 自己再校验一次并入队，工作线程两轮之间应用。
    // 回调裸捕获 this：本装配器必须比 solution 活得久（谁调 bindSolution 谁保证声明顺序）
    solution.setParamChanged([this](const QString& strStation, const QString& strNode,
                                    const QString& strKey, const QVariant& value) {
        StationRunner* pRunner = runner(strStation);
        if (!pRunner) return;   // 20260903 ZJH 工位没装配（slave:* 执行器 / 本机不跑它）：方案里改了，本机没有运行实例可通知，不是错误
        QString strErr;
        if (!pRunner->setParam(strNode, strKey, value, &strErr))
            QZ_LOGW("Assembler", QStringLiteral("%1/%2/%3 热更新失败：%4").arg(strStation, strNode, strKey, strErr));
    });
}

bool SolutionAssembler::startAll(QString* pErr) {
    if (m_bStarted) return true;
    for (auto& pRunner : m_vecRunners) {
        if (!pRunner->start(pErr)) { stopAll(); return false; }
    }
    for (auto& [strCam, pCam] : m_mapCameras) {
        SimCamera* pCamRaw = pCam.get();
        const QString strName = strCam;
        std::vector<FanoutTarget> vecTargets = m_mapFanout[strCam];
        // 20260903 ZJH Ruling 15：一台相机的一帧只建一个 Frame 对象、扇出给所有目标共用同一个 FramePtr——池块的归还
        // 回调（FrameBuilder.cpp 的 clearProc）挂在 HImage 身上，同一块内存建两个 HImage 就是两次归还、双重释放。
        // 所以触发源标签只能整帧共用一个值，取第一个目标工位算好的那个；触发模式不一致的共用相机已经在 build() 里
        // 被拒绝（终审 I6），走到这里的目标标签必然全都一样，取哪个都相同
        const abi::TriggerSource source = vecTargets.empty() ? abi::TriggerSource::Continuous : vecTargets.front().source;
        if (!pCamRaw->startGrab([pCamRaw, strName, vecTargets, source](const RawFrame& raw) {
                QString strBuildErr;
                abi::FramePtr p = buildFrame(raw, pCamRaw->pool(), strName, source, &strBuildErr);
                if (!p) return;
                for (const FanoutTarget& target : vecTargets) target.pRunner->queue().push(p);   // 20260903 ZJH 同一帧扇出；满了各自丢最旧
            }, pErr)) {
            stopAll();
            return false;
        }
    }
    m_bStarted = true;
    return true;
}

void SolutionAssembler::stopAll() {
    for (auto& [strCam, pCam] : m_mapCameras) pCam->stopGrab();   // 20260903 ZJH 先停源：工位停了以后没人再往队列推
    for (auto& pRunner : m_vecRunners) pRunner->stop();
    m_bStarted = false;
}

void SolutionAssembler::setPublisher(RecordPublisher fn) {
    for (auto& pRunner : m_vecRunners) pRunner->setPublisher(fn);
}

QStringList SolutionAssembler::stationNames() const {
    QStringList lst;
    for (const auto& pRunner : m_vecRunners) lst << pRunner->def().strName;
    return lst;
}

StationRunner* SolutionAssembler::runner(const QString& strStation) {
    for (auto& pRunner : m_vecRunners) if (pRunner->def().strName == strStation) return pRunner.get();
    return nullptr;
}

SimCamera* SolutionAssembler::camera(const QString& strCamera) {
    const auto it = m_mapCameras.find(strCamera);
    return it == m_mapCameras.end() ? nullptr : it->second.get();
}

}
```

- [ ] **Step 2: 命令行与无头模式**

`CommandLine.h`：`CommandLineOptions` 加 `QString strSolution;   // 20260903 ZJH 空 = recipes/default.json（存在时）或内建空方案`。`CommandLine.cpp`：加选项 `const QCommandLineOption optSolution(QStringLiteral("solution"), QStringLiteral("方案文件；缺省用 recipes/default.json，没有则跑空方案"), QStringLiteral("file"));`，`addOptions` 里加上，`opt.strSolution = parser.value(optSolution);`；`--frames` 的说明改为「累计收到多少条记录后退出」。

`HeadlessRunner.h`：`HeadlessOptions` 加 `QString strSolution;`；退出码注释改为 `0 成功；2 HALCON 自检失败；3 等记录超时；4 相机失败；5 abi 指纹不符；6 方案加载失败`。

`HeadlessRunner.cpp` 整体改为：

```cpp
#include "HeadlessRunner.h"
#include "Clock.h"
#include "CrashGuard.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include "Logger.h"
#include "Paths.h"
#include "PluginHost.h"
#include "Solution.h"
#include "SolutionAssembler.h"
#include "ToolPluginAbi.h"
#include "ToolRegistry.h"
#include "Watchdog.h"
#include <QFile>
#include <QMutex>
#include <QThread>
#include <atomic>
#include <map>

namespace quartz::app {

using namespace quartz::foundation;
using namespace quartz::vision;

namespace {
// 20260903 ZJH 记录汇总：发布回调在工位线程上跑，只做加锁累加；每节点平均耗时用增量均值
// 20260903 ZJH Ruling 14：多个工位各自的发布回调各在自己的工位线程上跑，主线程只按 nPeriodMs 周期醒来看一眼
// nRecords 有没有到 nTarget——轮询醒来之前工位线程可能又发布了好几条，不封顶的话 records 经常比 target 多
// （复现过 9 次跑里 2 次 records=11 target=10）。修法是 Tally 自己在 nTarget 处封顶：add() 里先看是否已到
// nTarget，到了就直接返回、这条记录一次都不算——nRecords 本身、每工位每节点的 avgUs/notOk 聚合，全部只统计
// 「排在前 nTarget 条」的记录，不多不少，所以打印出来的 records=、以及每一条 node 聚合，都是恰好 nTarget 条
// 记录算出来的，不再依赖轮询醒来的时机快慢。但下面打印 station 统计行时用的 runs=/pushed=/popped= 等不是从
// 这里来的，是直接问 StationRunner::stats()/队列自己的统计——工位线程只知道"我自己又跑完一帧"，不知道"全局
// 记录数是否已经达标"，所以主线程判定达标、真正调 stopAll() 让工位停下来之前，工位还会继续跑、继续累加自己的
// runs/pushed/popped，这些数字可能比 target 大，是预期行为，不是 bug（station 输出行边上也有一句同样的话）
struct Tally {
    // 20260903 ZJH nTarget 用构造函数强制"一造出来就定好"：不给默认值再指望调用方另外赋值——那样默认值 0 会让
    // add() 从第一条记录起就直接短路返回，是比忘记设置更隐蔽的坑
    explicit Tally(quint64 nTargetIn) : nTarget(nTargetIn) {}
    QMutex         mutex;
    quint64        nRecords = 0;
    const quint64  nTarget;
    std::map<QString, std::map<QString, std::pair<quint64, qint64>>> mapNode;   // 工位 → 节点 → (次数, 平均 us)
    std::map<QString, std::map<QString, quint64>> mapNodeNotOk;
    void add(const RunRecord& rec) {
        QMutexLocker locker(&mutex);
        if (nRecords >= nTarget) return;   // 20260903 ZJH 已封顶：这条记录不计数，避免 records 超过 target
        ++nRecords;
        for (const NodeReport& nr : rec.report.nodes) {
            auto& [nCount, nAvg] = mapNode[rec.strStation][nr.strName];
            ++nCount;
            nAvg = nAvg + (nr.nUs - nAvg) / static_cast<qint64>(nCount);
            if (nr.status != abi::ToolStatus::Ok) ++mapNodeNotOk[rec.strStation][nr.strName];
        }
    }
};
}

int HeadlessRunner::run(const HeadlessOptions& opt, QTextStream& out) {
    Paths::setRoot(opt.strRoot);
    QString strErr;
    if (!Paths::ensureDir(Paths::logs(), &strErr)) out << "logs dir: " << strErr << "\n";
    out << "root=" << Paths::root() << "\n";

    CrashGuardConfig crashCfg;
    crashCfg.strCrashDir = Paths::logs() + QStringLiteral("/crash");
    crashCfg.contextProvider = [] { return QStringLiteral("headless"); };
    if (!CrashGuard::install(crashCfg, &strErr)) out << "crashguard: " << strErr << "\n";
    const QString strAbiDiff = abi::fingerprintDiff(abi::makeFingerprint("host", versionString()), abi::abiSelfFingerprint());
    if (!strAbiDiff.isEmpty()) { out << "abi fingerprint mismatch: " << strAbiDiff << "\n"; out.flush(); return 5; }

    LoggerConfig logCfg;
    logCfg.strDir = Paths::logs();
    if (!Logger::instance().start(logCfg, &strErr)) out << "logger: " << strErr << "\n";
    Watchdog::instance().start(500);
    QZ_LOGI("Headless", QStringLiteral("start target=%1 fps=%2 %3x%4 solution=%5").arg(opt.nFrames).arg(opt.dFps).arg(opt.nWidth).arg(opt.nHeight).arg(opt.strSolution));

    if (!HalconEngine::init(&strErr)) { out << "halcon init failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 2; }
    out << "halcon=" << HalconEngine::versionString() << "\n";

    ToolRegistry registry;
    PluginHost host;
    const int nLoaded = host.loadAll(Paths::pluginsTools(), registry);
    const auto records = host.records();
    out << "plugins: loaded=" << nLoaded << " skipped=" << (records.size() - nLoaded) << "\n";
    for (const PluginRecord& rec : records) {
        out << "plugin " << rec.strFile << " " << (rec.bLoaded ? "loaded" : "skipped") << " " << rec.strName << " " << rec.strVersion;
        if (!rec.strReason.isEmpty()) out << " " << rec.strReason;
        out << "\n";
    }
    out << "tools: " << registry.typeNames().join(QLatin1Char(',')) << "\n";

    // 20260903 ZJH 方案来源：--solution → recipes/default.json → 内建空方案
    Solution solution;
    if (!opt.strSolution.isEmpty()) {
        if (!solution.load(opt.strSolution, &strErr)) { out << "solution load failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 6; }
    } else if (QFile::exists(Solution::defaultPath())) {
        if (!solution.load(Solution::defaultPath(), &strErr)) { out << "solution load failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 6; }
    } else {
        solution = Solution::makeEmpty(QStringLiteral("空方案"));
    }
    out << "solution=" << solution.strName << " stations=" << solution.stations.size() << "\n";
    for (const StationDef& def : solution.stations) {
        out << "station " << def.strName << " trigger=" << triggerModeName(def.trigger) << " nodes=" << def.flow.nodes.size() << "\n";
    }
    if (solution.stations.isEmpty()) {   // 20260903 ZJH 空方案：什么都不用起，跑通即成功
        out << "records=0 target=" << opt.nFrames << "\n" << "result=ok\n";
        out.flush();
        shutdownFoundation();
        return 0;
    }

    SimCameraConfig camTemplate;
    camTemplate.nWidth = opt.nWidth; camTemplate.nHeight = opt.nHeight; camTemplate.dFps = opt.dFps;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;   // 20260903 ZJH 一台相机可能喂多条队列
    // 20260903 ZJH 终审 I2：tally 必须声明在 assembler **之前**。作用域逆序析构，tally 排在后面就会先死，而 assembler
    // 还拥有着可能正在调发布回调（回调里 tally.add 要取 tally.mutex）的工位线程——那是往已释放的互斥量上加锁。
    // 现在靠声明顺序保证「工位先停、tally 后死」，此后谁在 setPublisher 与 stopAll 之间加提前 return 都自动安全
    Tally tally(static_cast<quint64>(opt.nFrames));   // 20260903 ZJH Ruling 14：造出来就把封顶值定死，见 Tally 定义处注释
    SolutionAssembler assembler(registry);
    if (!assembler.build(solution, camTemplate, &strErr)) { out << "assemble failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 4; }
    // 20260903 ZJH 终审 I4：无头模式没有属性表，这一跳挂上去也不会有人触发；照样调，是为了让两条路径（界面与无头）
    // 的装配步骤逐字一致——以后谁改其中一条，另一条的差异一眼可见，不会出现「只在界面里才接得上的链」
    assembler.bindSolution(solution);
    assembler.setPublisher([&tally](const RunRecord& rec) { tally.add(rec); });
    if (!assembler.startAll(&strErr)) { out << "start failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 4; }

    // 20260903 ZJH 软触发工位没有别人戳它，无头模式按帧率替它戳；其它模式等记录累计到目标
    const qint64 nDeadlineUs = nowUs() + static_cast<qint64>(opt.nFrames / opt.dFps * 1000.0 + 5000.0) * 1000;
    const int nPeriodMs = static_cast<int>(1000.0 / opt.dFps + 0.5) < 1 ? 1 : static_cast<int>(1000.0 / opt.dFps + 0.5);
    bool bTimeout = false;
    while (true) {
        { QMutexLocker locker(&tally.mutex); if (tally.nRecords >= tally.nTarget) break; }
        if (nowUs() > nDeadlineUs) { bTimeout = true; break; }
        for (const QString& strStation : assembler.stationNames()) {
            StationRunner* pRunner = assembler.runner(strStation);
            if (pRunner && pRunner->def().trigger == TriggerMode::Software) pRunner->softTrigger();
        }
        QThread::msleep(static_cast<unsigned long>(nPeriodMs));
    }
    assembler.stopAll();

    quint64 nRecords = 0;
    { QMutexLocker locker(&tally.mutex); nRecords = tally.nRecords; }
    out << "records=" << nRecords << " target=" << opt.nFrames << "\n";   // 20260903 ZJH Ruling 14：Tally::add() 在 nTarget 处封顶过，这行绝不会比 target 大
    for (const QString& strStation : assembler.stationNames()) {
        StationRunner* pRunner = assembler.runner(strStation);
        const StationStats st = pRunner->stats();
        const QueueStats qs = pRunner->queue().stats();
        // 20260903 ZJH Ruling 14：下面这些数字直接问 StationRunner::stats()/队列自己的统计，不经过 Tally 的封顶——
        // 主线程判定 records 达标到真正调 stopAll() 让工位停下来之间工位还在跑，runs=/pushed=/popped= 等可能比 target 大，是预期行为
        out << "station " << strStation << " runs=" << st.nRuns << " ok=" << st.nOk << " notOk=" << st.nNotOk << " aborted=" << st.nAborted
            << " timeouts=" << st.nTimeouts << " avgUs=" << st.nAvgUs << " pushed=" << qs.nPushed << " popped=" << qs.nPopped
            << " dropped=" << qs.nDropped << " expired=" << qs.nExpired << " peak=" << qs.nPeak << "\n";
        QMutexLocker locker(&tally.mutex);
        for (const auto& [strNode, pairStat] : tally.mapNode[strStation]) {
            out << "node " << strStation << "/" << strNode << " avgUs=" << pairStat.second << " notOk=" << tally.mapNodeNotOk[strStation][strNode] << "\n";
        }
    }
    out << "log dropped=" << Logger::instance().droppedCount() << "\n";
    out << "result=" << (bTimeout ? "timeout" : "ok") << "\n";
    out.flush();
    QZ_LOGI("Headless", QStringLiteral("done records=%1 result=%2").arg(nRecords).arg(bTimeout ? QStringLiteral("timeout") : QStringLiteral("ok")));
    shutdownFoundation();
    return bTimeout ? 3 : 0;
}

}
```

`main.cpp` 的无头分支把 `opt.strSolution` 传进 `HeadlessOptions`（按现有的聚合初始化顺序追加字段，或改为逐字段赋值）。

`src/10应用/CMakeLists.txt` 加 `SolutionAssembler.h SolutionAssembler.cpp`。

`README.md` 无头段的退出码句子在 `5 = abi DLL 指纹不符` 后追加 `；6 = 方案加载失败`，并补一句「`--solution <文件>` 指定方案；缺省用 `recipes/default.json`，没有则跑内建空方案；`--frames` 是累计记录数」。

- [ ] **Step 3: 测试**

`src/tests/TestHeadless.cpp` 改为四个用例（原三个改写，新增一个）：

```cpp
// 20260903 ZJH 无头模式走真进程：空方案、指定方案（带模板算子）、损坏方案退出码 6、参数错退出码 1
#include <doctest/doctest.h>
#include "Solution.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QUuid>

using namespace quartz::vision;

namespace {
QString quartzExe() { return QCoreApplication::applicationDirPath() + QStringLiteral("/quartz.exe"); }
QString tempRoot(const char* szTag) {
    const QString s = QDir::tempPath() + QStringLiteral("/quartz_headless_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(s));
    return s;
}
struct RootGuard { QString strDir; ~RootGuard() { QDir(strDir).removeRecursively(); } };   // 20260903 ZJH REQUIRE 失败也清理
struct Run { int nExit = -1; QString strOut; };
Run runHeadless(const QStringList& args) {
    QProcess proc;
    proc.setProgram(quartzExe());
    proc.setArguments(args);
    proc.start();
    Run r;
    if (!proc.waitForStarted(5000) || !proc.waitForFinished(30000)) return r;
    r.nExit = proc.exitCode();
    r.strOut = QString::fromUtf8(proc.readAllStandardOutput());
    return r;
}
}

TEST_CASE("Headless: 无方案文件时跑内建空方案，stations=0 退出 0") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strRoot = tempRoot("empty");
    RootGuard guard{strRoot};
    const Run r = runHeadless({"--headless", "--frames", "5", "--fps", "100", "--root", strRoot});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains("plugins: loaded=0 skipped=0"));
    CHECK(r.strOut.contains("solution=空方案 stations=0"));
    CHECK(r.strOut.contains("records=0"));
    CHECK(r.strOut.contains("result=ok"));
    CHECK(QFile::exists(strRoot + QStringLiteral("/logs/quartz.log")));
}

TEST_CASE("Headless: 缺省方案（模板算子）跑到目标记录数并打印工位与节点统计") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strRoot = tempRoot("default");
    RootGuard guard{strRoot};
    REQUIRE(QDir().mkpath(strRoot + QStringLiteral("/plugins/tools")));
    REQUIRE(QFile::copy(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools/quartz_tool_template.dll"),
                        strRoot + QStringLiteral("/plugins/tools/quartz_tool_template.dll")));
    Solution s = Solution::makeDefault();
    QString strErr;
    REQUIRE(s.save(strRoot + QStringLiteral("/recipes/default.json"), &strErr));   // 20260903 ZJH 走「缺省路径」分支
    const Run r = runHeadless({"--headless", "--frames", "10", "--fps", "100", "--width", "64", "--height", "48", "--root", strRoot});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains("plugins: loaded=1 skipped=0"));
    CHECK(r.strOut.contains("solution=示例线 stations=1"));
    CHECK(r.strOut.contains("station 工位1 trigger=Continuous nodes=1"));
    CHECK(r.strOut.contains("records=10 target=10"));
    CHECK(r.strOut.contains("station 工位1 runs="));
    CHECK(r.strOut.contains("node 工位1/模板 avgUs="));
    CHECK(r.strOut.contains("result=ok"));
}

TEST_CASE("Headless: --solution 指定空方案文件退出 0；损坏文件退出 6") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strRoot = tempRoot("solution");
    RootGuard guard{strRoot};
    Solution empty = Solution::makeEmpty("空壳");
    QString strErr;
    const QString strEmpty = strRoot + QStringLiteral("/empty.json");
    REQUIRE(empty.save(strEmpty, &strErr));
    const Run ok = runHeadless({"--headless", "--frames", "3", "--fps", "100", "--root", strRoot, "--solution", strEmpty});
    INFO(ok.strOut.toStdString());
    CHECK(ok.nExit == 0);
    CHECK(ok.strOut.contains("solution=空壳 stations=0"));
    const QString strBad = strRoot + QStringLiteral("/bad.json");
    { QFile f(strBad); REQUIRE(f.open(QIODevice::WriteOnly)); f.write("{ nope"); }
    const Run bad = runHeadless({"--headless", "--frames", "3", "--fps", "100", "--root", strRoot, "--solution", strBad});
    INFO(bad.strOut.toStdString());
    CHECK(bad.nExit == 6);
    CHECK(bad.strOut.contains("solution load failed"));
}

TEST_CASE("Headless: 参数非法退出码 1 并给原因") {
    REQUIRE(QFile::exists(quartzExe()));
    const Run r = runHeadless({"--headless", "--fps", "0"});
    CHECK(r.nExit == 1);
    CHECK(r.strOut.contains("usage error"));
    CHECK(r.strOut.contains("--fps"));
}
```

- [ ] **Step 4: 编译、手工跑、跑全量**

Run: `cmake --build --preset debug --target quartz_tests`；手工 `build\Debug\quartz.exe --headless --frames 20 --fps 60`（`build\Debug\recipes\` 不存在 → 空方案：`stations=0`、退出 0）；再 `build\Debug\quartz.exe --headless --frames 20 --fps 60 --solution <临时保存的 makeDefault 方案>` → `records=20`、`node 工位1/模板 avgUs=`；`build\Debug\quartz_tests.exe -sf="*TestHeadless*"` 三遍；全量三遍
Expected: 零警告；`test cases: 97 | 97 passed | 0 failed | 0 skipped`；`%TEMP%` 无 `quartz_headless_*`。

- [ ] **Step 5: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b3 Task 6：方案装配与无头跑方案
- **修改文件**: `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/CommandLine.h`, `src/10应用/CommandLine.cpp`, `src/10应用/HeadlessRunner.h`, `src/10应用/HeadlessRunner.cpp`, `src/10应用/main.cpp`, `src/10应用/CMakeLists.txt`, `README.md`, `src/tests/TestHeadless.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 方案装配器（相机按名去重、帧扇出到多工位、软触发工位接相机、先起工位后起相机、先停相机后停工位、HALCON 线程预算）；无头模式改为跑方案（--solution → recipes/default.json → 内建空方案），累计记录数达标即停，打印工位统计与每节点平均耗时，退出码 6 = 方案加载失败；四个真进程用例；97 项全绿
- **关联功能**: 应用与无头模式（设计文档 §14 S0「无头跑空方案」、§9）
```

```powershell
git add "src/10应用/SolutionAssembler.h" "src/10应用/SolutionAssembler.cpp" "src/10应用/CommandLine.h" "src/10应用/CommandLine.cpp" "src/10应用/HeadlessRunner.h" "src/10应用/HeadlessRunner.cpp" "src/10应用/main.cpp" "src/10应用/CMakeLists.txt" README.md src/tests/TestHeadless.cpp DEVLOG.md
git commit -m "feat(app): 方案装配器与无头跑方案（--solution）

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 7: SignalBridge 与运行画面工位列表

**Files:**
- Create: `src/07适配层/SignalBridge.h`、`SignalBridge.cpp`
- Modify: `src/09界面/CMakeLists.txt`（把 07适配层 并入 `quartz_ui`）、`src/09界面/运行画面/MainWindow.h`、`MainWindow.cpp`、`src/10应用/main.cpp`（GUI 路径装配方案）、`src/tests/CMakeLists.txt`（链接 `quartz_ui`，加 `TestSignalBridge.cpp`）
- Test: `src/tests/TestSignalBridge.cpp`

**Interfaces:**
- Consumes: Task 4 `RunRecord`、`RecordPublisher`；Task 5 `Solution`；Task 6 `SolutionAssembler`；S0-b2 的 `MainWindow(records, toolTypes)`。
- Produces（`namespace quartz::ui`）：`class SignalBridge : public QObject { explicit SignalBridge(QObject* = nullptr); vision::RecordPublisher publisher(); signals: void recordPublished(const QString& strStation, quint64 nRunSeq, bool bOk, bool bAborted, bool bHasFrame, qint64 nTotalUs, quint64 nQueueDropped); }`（回调可在任意线程调，信号在 bridge 所在线程发出）；`MainWindow(const QVector<vision::PluginRecord>&, const QStringList& toolTypes, const QStringList& stations, QWidget* = nullptr)` 与槽 `void onRecord(const QString& strStation, quint64 nRunSeq, bool bOk, bool bAborted, bool bHasFrame, qint64 nTotalUs, quint64 nQueueDropped)`。

- [ ] **Step 1: SignalBridge**

`src/07适配层/SignalBridge.h`：

```cpp
#pragma once
#include "RunRecord.h"
#include <QObject>
#include <QString>

namespace quartz::ui {

// 20260903 ZJH 内核到界面的唯一通道（07适配层 README）：发布回调在工位线程上跑，这里把需要显示的字段拷出来，
// queued 投递到本对象所在线程再发信号。不传 RunRecord 整体：界面只要计数与耗时，图像与结果表留在内核
// 20260903 ZJH 终审 I2 生命周期契约：publisher() 返回的回调**裸捕获 this**。桥必须比所有持有该回调的
// StationRunner 活得久，或者调用方保证桥析构之前已经 stopAll()。最省事的做法是声明顺序上让桥排在
// SolutionAssembler（工位线程的拥有者）**之前**——作用域逆序析构，工位先停、桥后死，此后任何新增的提前 return
// 都自动安全，不必靠「记得先 stopAll」
class SignalBridge : public QObject {
    Q_OBJECT
public:
    explicit SignalBridge(QObject* pParent = nullptr) : QObject(pParent) {}
    vision::RecordPublisher publisher();   // 20260903 ZJH 返回的回调可在任意线程调用；寿命见类注释
signals:
    void recordPublished(const QString& strStation, quint64 nRunSeq, bool bOk, bool bAborted, bool bHasFrame, qint64 nTotalUs, quint64 nQueueDropped);
};

}
```

`src/07适配层/SignalBridge.cpp`：

```cpp
#include "SignalBridge.h"
#include <QMetaObject>

namespace quartz::ui {

vision::RecordPublisher SignalBridge::publisher() {
    return [this](const vision::RunRecord& rec) {
        // 20260903 ZJH 先拷字段再跨线程：回调返回后 rec 就没了；Qt::QueuedConnection 让 lambda 在 bridge 的线程执行
        const QString strStation = rec.strStation;
        const quint64 nRunSeq = rec.nRunSeq;
        const bool bOk = rec.report.bOk;
        const bool bAborted = rec.report.bAborted;
        const bool bHasFrame = rec.bHasFrame;
        const qint64 nTotalUs = rec.report.nTotalUs;
        const quint64 nDropped = rec.queueStats.nDropped;
        QMetaObject::invokeMethod(this, [this, strStation, nRunSeq, bOk, bAborted, bHasFrame, nTotalUs, nDropped] {
            emit recordPublished(strStation, nRunSeq, bOk, bAborted, bHasFrame, nTotalUs, nDropped);
        }, Qt::QueuedConnection);
    };
}

}
```

- [ ] **Step 2: 运行画面工位列表**

`MainWindow.h` 改为：

```cpp
#pragma once
#include "PluginHost.h"
#include <QMainWindow>
#include <QMap>
#include <QStringList>
#include <QVector>

class QListWidget;

namespace quartz::ui {

// 20260903 ZJH 空运行画面 + 工位列表（spec §14 S0/S1 之间的过渡）：左侧列出方案里的工位与实时计数（运行/通过/未通过/停止/超时/丢帧），
// 中央判定区 S1 填，底部插件面板不变。判据只有一份：这里显示的「通过」是引擎的 bOk 汇总，S1 换成判定算子的结果
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QVector<vision::PluginRecord>& records, const QStringList& toolTypes, const QStringList& stations, QWidget* pParent = nullptr);
public slots:
    void onRecord(const QString& strStation, quint64 nRunSeq, bool bOk, bool bAborted, bool bHasFrame, qint64 nTotalUs, quint64 nQueueDropped);
private:
    struct Counter { quint64 nRuns = 0, nOk = 0, nNotOk = 0, nAborted = 0, nTimeouts = 0, nDropped = 0; qint64 nLastUs = 0; };
    void refreshRow(const QString& strStation);
    QListWidget*             m_pStations = nullptr;
    QMap<QString, int>       m_mapRow;       // 工位名 → 列表行
    QMap<QString, Counter>   m_mapCounter;
    quint64                  m_nTotal = 0;
};

}
```

`MainWindow.cpp`：构造函数签名加 `stations`；左侧停靠窗的列表改为每个工位一行，无工位时仍放一行「（空方案）」并禁用；保存 `m_pStations`；每行文本由 `refreshRow` 生成：`"%1  运行 %2 | 通过 %3 | 未通过 %4 | 停止 %5 | 超时 %6 | 丢帧 %7 | 上轮 %8 ms"`；`onRecord` 累加计数（`bHasFrame=false` 计超时；`bAborted` 计停止；否则按 `bOk`），`m_nTotal` 加一并在状态栏末尾追加 `| 记录 N`；其余（中央、插件面板、状态栏前半）沿用 S0-b2 的代码。

```cpp
void MainWindow::onRecord(const QString& strStation, quint64 nRunSeq, bool bOk, bool bAborted, bool bHasFrame, qint64 nTotalUs, quint64 nQueueDropped) {
    Q_UNUSED(nRunSeq);
    Counter& c = m_mapCounter[strStation];
    ++c.nRuns;
    if (!bHasFrame) ++c.nTimeouts;
    else if (bAborted) ++c.nAborted;
    else if (bOk) ++c.nOk;
    else ++c.nNotOk;
    c.nDropped = nQueueDropped;
    c.nLastUs = nTotalUs;
    ++m_nTotal;
    refreshRow(strStation);
    statusBar()->showMessage(m_strStatusBase + QStringLiteral(" | 记录 %1").arg(m_nTotal));   // m_strStatusBase 在构造时保存
}

void MainWindow::refreshRow(const QString& strStation) {
    if (!m_pStations || !m_mapRow.contains(strStation)) return;
    const Counter& c = m_mapCounter[strStation];
    m_pStations->item(m_mapRow[strStation])->setText(QStringLiteral("%1  运行 %2 | 通过 %3 | 未通过 %4 | 停止 %5 | 超时 %6 | 丢帧 %7 | 上轮 %8 ms")
        .arg(strStation).arg(c.nRuns).arg(c.nOk).arg(c.nNotOk).arg(c.nAborted).arg(c.nTimeouts).arg(c.nDropped).arg(c.nLastUs / 1000));
}
```

（把状态栏的基础文本存进成员 `QString m_strStatusBase;`，在 `MainWindow.h` 的 private 段补上。）

- [ ] **Step 3: GUI 路径装配方案**

`src/10应用/main.cpp` GUI 分支在 `host.loadAll(...)` 之后改为：

```cpp
    // 20260903 ZJH 方案：--solution → recipes/default.json → 内建缺省方案（GUI 要有东西可看，所以不是空方案）
    quartz::vision::Solution solution;
    const QString strSolutionPath = !opt.strSolution.isEmpty() ? opt.strSolution
                                  : (QFile::exists(quartz::vision::Solution::defaultPath()) ? quartz::vision::Solution::defaultPath() : QString());
    if (!strSolutionPath.isEmpty()) {
        if (!solution.load(strSolutionPath, &strErr)) {
            QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("方案加载失败：%1").arg(strErr));
            shutdownFoundation();
            return 6;
        }
    } else {
        solution = quartz::vision::Solution::makeDefault();
    }
    quartz::vision::SimCameraConfig camTemplate;
    camTemplate.dFps = 10.0;   // 20260903 ZJH 界面演示用低帧率，肉眼能看见计数在走
    quartz::app::SolutionAssembler assembler(registry);
    if (!assembler.build(solution, camTemplate, &strErr)) QZ_LOGE("main", QStringLiteral("assemble: %1").arg(strErr));
    quartz::ui::SignalBridge bridge;
    assembler.setPublisher(bridge.publisher());
    quartz::ui::MainWindow window(host.records(), registry.typeNames(), assembler.stationNames());
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordPublished, &window, &quartz::ui::MainWindow::onRecord);
    if (!assembler.startAll(&strErr)) QZ_LOGE("main", QStringLiteral("start: %1").arg(strErr));
    window.show();
    const int nExit = app.exec();
    assembler.stopAll();      // 20260903 ZJH 先停工位与相机，再停底座
    shutdownFoundation();
    return nExit;
```

并补 `#include "SignalBridge.h" "Solution.h" "SolutionAssembler.h" <QFile>`。

- [ ] **Step 4: CMake**

`src/09界面/CMakeLists.txt` 改为：

```cmake
# 20260903 ZJH 界面静态库（spec §12：07 到 09 都进 quartz_ui）；07适配层 是内核到界面的唯一通道，只依赖 QtCore 与 vision
set(QZ_ADAPTER_DIR "${CMAKE_SOURCE_DIR}/src/07适配层")
add_library(quartz_ui STATIC
    ${QZ_ADAPTER_DIR}/SignalBridge.h
    ${QZ_ADAPTER_DIR}/SignalBridge.cpp
    运行画面/MainWindow.h
    运行画面/MainWindow.cpp
)
target_include_directories(quartz_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/运行画面 ${QZ_ADAPTER_DIR})
target_link_libraries(quartz_ui PUBLIC quartz_vision Qt6::Widgets)
```

`src/10应用/CMakeLists.txt` 已链接 `quartz_ui`；`src/tests/CMakeLists.txt` 链接行改为 `target_link_libraries(quartz_tests PRIVATE quartz_ui doctest::doctest Qt6::Core)`（vision/abi 经 ui 传递；Widgets 的 DLL 由 quartz 目标的 POST_BUILD 拷到同一目录，`add_dependencies(quartz_tests quartz)` 已保证先于测试构建），源文件加 `TestSignalBridge.cpp`。

- [ ] **Step 5: 测试**

`src/tests/TestSignalBridge.cpp`：

```cpp
// 20260903 ZJH 桥：工位线程上的发布回调 → 主线程信号，字段原样到达
#include <doctest/doctest.h>
#include "SignalBridge.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <thread>

using namespace quartz::vision;

TEST_CASE("SignalBridge: 跨线程发布在主线程发信号且字段正确") {
    quartz::ui::SignalBridge bridge;
    int nCalls = 0;
    QString strLastStation;
    quint64 nLastSeq = 0;
    bool bLastOk = false;
    Qt::HANDLE hSignalThread = nullptr;
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordPublished, &bridge,
                     [&](const QString& strStation, quint64 nRunSeq, bool bOk, bool, bool, qint64, quint64) {
                         ++nCalls; strLastStation = strStation; nLastSeq = nRunSeq; bLastOk = bOk; hSignalThread = QThread::currentThreadId();
                     });
    RecordPublisher publish = bridge.publisher();
    std::thread worker([&] {
        for (quint64 i = 1; i <= 5; ++i) {
            RunRecord rec;
            rec.strStation = "工位X";
            rec.nRunSeq = i;
            rec.bHasFrame = true;
            rec.report.bOk = (i % 2 == 1);
            publish(rec);
        }
    });
    worker.join();
    QElapsedTimer timer;
    timer.start();
    while (nCalls < 5 && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);   // 20260903 ZJH 信号是 queued 的，要泵事件
    CHECK(nCalls == 5);
    CHECK(strLastStation == "工位X");
    CHECK(nLastSeq == 5);
    CHECK(bLastOk);
    CHECK(hSignalThread == QThread::currentThreadId());   // 在主线程发出，不在 worker 线程
}
```

（需要 `#include <QThread>`。）

- [ ] **Step 6: 编译、人工验收、全量回归**

Run: `cmake --preset vs2026`（09界面 目标源文件变化）；`cmake --build --preset debug --target quartz_tests`；起 `build\Debug\quartz.exe`
Expected（人工，记进验收记录）：左侧「工位」停靠窗有一行 `工位1  运行 N | 通过 N | …`，N 每秒约加 10；状态栏末尾 `记录 N` 同步增加；关窗后 `build\Debug\logs\quartz.log` 末尾依次有 `StationRunner 工位1 stopped`、`SimCamera` 停流、`底座停机`。全量三遍：`test cases: 98 | 98 passed | 0 failed | 0 skipped`，零警告。

- [ ] **Step 7: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b3 Task 7：SignalBridge 与运行画面工位列表
- **修改文件**: `src/07适配层/SignalBridge.h`, `src/07适配层/SignalBridge.cpp`, `src/09界面/CMakeLists.txt`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`, `src/tests/CMakeLists.txt`, `src/tests/TestSignalBridge.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 内核到界面的唯一通道 SignalBridge（发布回调拷字段后 queued 到主线程发信号）；运行画面左侧工位列表显示运行/通过/未通过/停止/超时/丢帧/上轮耗时；GUI 路径装配方案（--solution → recipes/default.json → 缺省方案）并起工位与模拟相机，关窗先停工位再停底座；98 项全绿
- **关联功能**: 适配层与界面（设计文档 §14 S0/S1 过渡、07适配层 README）
```

```powershell
git add "src/07适配层/SignalBridge.h" "src/07适配层/SignalBridge.cpp" "src/09界面/CMakeLists.txt" "src/09界面/运行画面/MainWindow.h" "src/09界面/运行画面/MainWindow.cpp" "src/10应用/main.cpp" src/tests/CMakeLists.txt src/tests/TestSignalBridge.cpp DEVLOG.md
git commit -m "feat(ui): SignalBridge 与运行画面工位列表，GUI 路径装配方案

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 8: 验收记录与文档收尾

**Files:**
- Create: `docs/验收记录-S0b3.md`
- Modify: `README.md`、`HANDOFF.md`、`DEVLOG.md`、`src/01视觉内核/README.md`、`src/07适配层/README.md`、`src/09界面/README.md`、`src/10应用/README.md`

- [ ] **Step 1: 全量跑一遍并干净重编**

Run: `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1`
Expected: `RESULT total=98 passed=98 failed=0`，退出码 0。再 `cmake --build --preset debug --clean-first --target quartz_tests`，输出里搜不到 "warning"。`Get-ChildItem $env:TEMP -Directory -Filter "quartz_*"` 与 `-Filter "quartz_*" -File` 都为空。

- [ ] **Step 2: 写 docs/验收记录-S0b3.md**

```markdown
# S0-b3 验收记录：abi v2、Flow/FlowEngine、Station/StationRunner、Solution 与热更新、无头跑方案、运行画面工位列表

> 记录时间：（实际时间）
> 对应计划：docs/superpowers/plans/2026-09-03-quartz-s0b3-flow-station-solution-headless.md
> 自动化基线：scripts/run_tests.ps1 → RESULT total=98 passed=98 failed=0；干净重编零警告
> 提交：（Task 1–7 各自的提交号）

| # | 验收项 | 判定 | 证据 |
|---|---|---|---|
| 1 | abi v2：Aborted、Frame 持池（相机先析构帧仍可读）、RunContext/ToolContext 冻结、kAbiVersion=2 且旧指纹插件被拒 | 通过 | TestAbi、TestSimCamera、TestPluginHost |
| 2 | Flow：JSON 往返恒等、四层未知键保留、名字唯一/悬空边/自环/成环/未登记类型拒绝、稳定拓扑序 | 通过 | TestFlow |
| 3 | FlowEngine：实例化校验参数、串行报告（状态/耗时/序号）、基准坐标系取前驱 base、失败不中断、停止短路 Aborted、截止 Timeout、热更新回显 | 通过 | TestFlowEngine |
| 4 | StationRunner：连续模式取帧发布记录、热更新下一轮生效、软触发一次一条、超时无帧记录、停止与重启 | 通过 | TestStationRunner |
| 5 | Solution：load(save()) 恒等、setParam 校验修正回显与回调、脏标记、缺省方案可实例化、坏文件报错 | 通过 | TestSolution |
| 6 | 无头跑方案：空方案 stations=0 退出 0；缺省方案跑到目标记录数并打印工位与节点统计；--solution 指定；损坏方案退出 6 | 通过 | TestHeadless |
| 7 | SignalBridge 跨线程到主线程信号 | 通过 | TestSignalBridge |
| 8 | 运行画面工位列表实时计数 | 部分 | 人工（描述） |
| 9 | §16 第 1 条相机超时策略 | 部分 | 落点在 StationRunner.h，用户决策待写；当前行为：无帧超时记录 |
| 10 | Comm 触发、从机执行器、判定算子、标定 | 不适用 | S3 / S4 / S1 / S5 |

## 遗留 Minor（本切片评审记录）

（执行时由评审结论填写）

## 控制端裁定（执行期）

（执行时由台账填写；含本计划「对待决事项的回答」表的 2–7 条）
```

- [ ] **Step 3: 更新 README、HANDOFF、各目录 README**

README：状态段改为「当前状态：**S0-b3 完成**（abi v2、Flow/FlowEngine、Station/StationRunner、Solution 与热更新、无头跑方案、运行画面工位列表，98 项测试全绿），S1 进行中。」并把验收记录链接加上 S0b3；③ 节 `RESULT total=98 …`/`total=76` 改为 `RESULT total=98 passed=98 failed=0`；无头段补 `--solution` 与退出码 6（Task 6 已写则核对）；② 目录导览加 `recipes/`（方案文件，`default.json` 是缺省方案）一行。

HANDOFF：第 2 节加 `- [x] S0-b3 完成：abi v2、Flow/FlowEngine、Station/StationRunner、Solution 与热更新、无头跑方案、运行画面工位列表，98 项测试全绿，验收记录 docs/验收记录-S0b3.md`；第 3 节改为 `- [ ] 写 S1 计划：五个算子 DLL（图像源、形状匹配、卡尺、找圆、判定）、SimCamera 文件夹回放（裁定 12）、运行画面清单与属性表热更新、RunRecord 检查项与叠加图元` 与 `- [ ] 用户写 §16 第 1 条（StationRunner.h）与第 2 条（FrameQueue.h）的决策`；第 5 节：1. 读验收记录 S0b3 遗留；2. 写 S1 计划；3. 每次改动后更新 DEVLOG.md；第 6 节：推送与 §16 决策。

各目录 README：`01视觉内核` 表标 Flow/FlowEngine/Station/StationRunner/RunRecord/Solution 已落地（S0-b3），CalibTable S5；`07适配层` SignalBridge 已落地，ImageConvert/DisplayThrottle S1；`09界面` 运行画面行加「S0-b3 工位列表与计数」；`10应用` 加 `SolutionAssembler.h/.cpp | 方案装配：相机去重、帧扇出、软触发接线（S0-b3）`，CompositionRoot 标 S4。

DEVLOG 顶部：
```
### HH:MM - S0-b3 收尾：验收记录与状态同步
- **修改文件**: `docs/验收记录-S0b3.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`, `src/07适配层/README.md`, `src/09界面/README.md`, `src/10应用/README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b3 验收记录（98 项全绿、干净重编零警告、两项人工/待决）；README 状态、RESULT 行、无头 --solution 与 recipes/ 说明；HANDOFF 指向 S1 与 §16 决策；各目录 README 标记已落地件
- **关联功能**: S0-b3 收尾
```

- [ ] **Step 4: 提交**

```powershell
git add "docs/验收记录-S0b3.md" README.md HANDOFF.md DEVLOG.md "src/01视觉内核/README.md" "src/07适配层/README.md" "src/09界面/README.md" "src/10应用/README.md"
git commit -m "docs: S0-b3 验收记录与状态更新

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

## 自查

**规格覆盖**：§5.4 Flow 与 FlowEngine → Task 2、3（含 NodeReport/RunReport、基准坐标系、可重入）；§5.5 Station/StationRunner/RunRecord → Task 4（Comm 触发 → S3；RunRecord 的检查项、叠加图元、缩略图随判定算子在 S1）；§5.6 Solution JSON 与热更新语义 → Task 5（`assets`/`comm` 原样存，S1/S3 解释；「关窗自动存」在界面有编辑入口时做，S1）；§14 S0「无头跑空方案」→ Task 6；§9 `setThreadNum` 在工位线程入口 → Task 4；§16 第 1 条落点 → Task 4；验收记录 S0b2 待决事项 2–7 → Task 1 与本计划的回答表；§2 原则 3（判据只有一份）→ Global Constraints 与 MainWindow 注释明示「通过」是 bOk 汇总，S1 换判定算子。

**占位符扫描**：验收记录里「（实际时间）」「（Task 1–7 各自的提交号）」「（执行时由评审结论填写）」「（执行时由台账填写）」是运行期填写项；MainWindow.cpp 只给了改动点与两个函数的完整代码，构造函数其余部分沿用 S0-b2 已有代码（实施者可读现有文件）；其余无 TBD。

**类型一致性**：`ToolContext(RunContext&)` 在 Task 1 定义、Task 3 引擎与 Task 1 测试改法一致；`buildFrame(raw, pool, name, source, pErr)` 在 Task 1 定义、Task 4 测试与 Task 6 装配器一致；`FlowEngine::applyParams(inst, node, params, pErr, pCorrections)` 在 Task 3 定义、Task 4 `applyPendingParams` 调用一致；`StationRunner::queue()/def()/stats()/setPublisher()/setTriggerFn()/softTrigger()/setParam()` 在 Task 4 定义、Task 6 装配器与无头模式使用一致；`RunRecord{strStation nRunSeq bHasFrame report queueStats}` 在 Task 4 定义、Task 6 Tally 与 Task 7 SignalBridge 使用一致；`Solution::load/save/defaultPath/makeEmpty/makeDefault/stations` 在 Task 5 定义、Task 6/7 使用一致；`SimCameraConfig` 字段沿用 S0-b2；测试计数 79 → 80 → 84 → 88 → 92 → 96 → 97 → 98 与各任务 Expected 一致。

---

## 执行后记（2026-09-03，子代理驱动执行）

**提交**：T1 04783b6 · T2 61f77b6 · T3 fc0502d · T4 d9b3991 + 1320bd0 + f96faac · T5 7f24422 · T6 8fe9b8b + 23f436f + 44184a6 · T7 17408f9 · T8 6ba4b06（+ 目录 README 补齐提交）。测试 79 → 98，零警告，`RESULT total=98 passed=98 failed=0`。

**计划本身的缺陷（执行期发现并已按裁定改正，正文已同步）**：
1. Task 4 热更新用例读 `col.last()`，stop() 后可能读到被协作中止的在途记录 → 改读第 5 条（裁定 6）。
2. Task 4 `softTrigger()` 用 load+store 判「等帧中」可双发触发；`start()` 只在末尾置 running，并发 start 对 `m_pFlow` 无保护 → 截止时间先写再 CAS 抢位；新增 `m_lifecycleMutex` 串行化 start/stop（裁定 7）。热更新值在 stop+start 后被原值覆盖 → start() 重放镜像（裁定 8）。§16 注释引用了不存在的 `Worker::onTriggerTimeout`（裁定 9）。
3. Task 5 `station(strName)` 形参遮蔽成员触发 C4458 → 改名 `strStation`（裁定 10）。
4. Task 6 起的测试计数把「换 4 例」算成净增 2：98/99 应为 97/98（裁定 11）；`build()` 中途失败留下悬空 `StationRunner*` → ScopeGuard 清容器（裁定 13）；无头 `records` 由主线程轮询、各工位线程发布，达标到停机之间会超出 target，精确断言 2/9 抖动 → Tally 锁内达标封顶（裁定 14）；扇出帧 source 硬编码 Continuous → 按目标工位触发模式映射，一帧只 build 一次（裁定 15）。
5. 派工附注两处措辞与计划相反（过滤名、停机顺序），计划文本为准（裁定 12）。

**评审形态**：每任务 sonnet 评审（T4、T6 各一轮修复 + 定向复审，T6 另有一次评审前小修），全部 spec ✅ / Approved；遗留 minor 12 条与裁定 1–17 记在 `docs/验收记录-S0b3.md`。

**终审（opus，整支 3f2a505..17408f9 + docs）**：With fixes，C=1 / I=7 / M=12。C1：`Frame::pKeepAlive` 声明在 `hoImage` 之后，逆序析构使池先于 HImage 释放，abi v2 刚立的帧持池保活在自己的析构函数里失效（v2 未推送，改成员顺序不升版本）。I1 界面吞掉装配/启动失败；I2 发布回调目标（Tally/SignalBridge）声明在装配器之后；I3 `StationRunner::setParam` 读改校验写不在一把锁内；I4 §5.6 热更新链缺 `setParamChanged` 接线；I5 心跳周期写死 500 ms 慢流程误报；I6 共用相机触发模式冲突静默；I7 保活用例无锁轮询。修复波一波（opus，裁定 18–21）：5ae1ba3（abi：C1/I7）、c8730ca（内核：I3/I5 `StationDef.heartbeatMs` 缺省 2000/M1/M4/M5/M9/M12/poisoned runner）、1bae097（应用与界面：I1/I2/I4 `SolutionAssembler::bindSolution`/I6/M3/M10 + 新用例 `TestSolutionAssembler.cpp`，计数 98 → 99）、b99325e（docs）。推迟：M2（仅注释，S1 由 StationDef 节拍预算填）、M6、M7（注释写明有意保留 + maxAgeMs 兜底）、M10 节流（S1 DisplayThrottle）；终审建议 2/3/4 作为「S1 计划输入」写进验收记录。计划正文已回写修复波中能逐字对应的 23 处 hunk；`Frame.h`、`ToolPluginAbi.h`、`MainWindow.cpp`、`main.cpp`、`tests/CMakeLists.txt`、`TestSimCamera.cpp` 在正文里只有改动点摘录，其终审修复以提交为准。

**定向复审（opus）**：C1/I1–I7/M1/M3/M4/M5/M9/M10/M12/poisoned/M2/M7/docs 全部确认修复；残留三小项——I4 接线引入的生命周期倒置（Solution 声明在装配器之前，回调裸捕获装配器 this）、poisoned 守卫漏掉 setPublisher/setTriggerFn、M11 未做——由同一实施者以残留提交 d8fd5a5 补齐（裁定 22），控制端自行核对：零警告、99/99 ×2、`*TestSolution*` 5/5 ×3、无头退出 0、%TEMP% 无残留。最终：`RESULT total=99 passed=99 failed=0`。
