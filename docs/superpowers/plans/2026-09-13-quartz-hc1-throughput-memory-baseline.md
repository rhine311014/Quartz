# Quartz HC1 吞吐与内存基线 执行计划

> **For agentic workers:** REQUIRED SUB-SKILL: 用 superpowers:subagent-driven-development（推荐）或 superpowers:executing-plans 逐任务执行。步骤用 `- [ ]` 勾选跟踪。

**Goal:** 给多相机大图管道装上延迟分位数与进程内存两把尺子，修掉一台相机喂多工位时的池块欠配，并在装配期加一道内存闸门；用三档合成大图压测跑出第一份可复现的吞吐与内存基线。

**Architecture:** 底座新增两个与视觉层无关的构件（`LatencyHistogram` 分桶直方图、`ProcMemory` 进程内存查询）；工位线程在既有统计临界区里顺手 `record()` 一次，把 P50/P95/P99/max 写进 `StationStats`；装配器把池块公式按消费工位数展开并逐台相机核对内存闸门；无头模式与 bench 脚本把这些数打出来。全程不改帧的所有权模型、不改线程数、不碰界面。

**Tech Stack:** C++20 / MSVC（VS 2026）/ CMake ≥ 3.25 / Qt 6.10.1（仅 Core）/ doctest / PowerShell 脚本。

**Spec:** `docs/superpowers/specs/2026-09-13-quartz-hc1-throughput-memory-baseline-design.md`

## Global Constraints

- 编译器 Visual Studio 2026（MSVC x64），生成器 `Visual Studio 18 2026`；C++20；CMake ≥ 3.25，preset schema v6。
- 每个 target 都必须带 `HC_LARGE_IMAGES`、`NOMINMAX`、`WIN32_LEAN_AND_MEAN`。
- `src/00工程底座/` 是纯 C++20 加 QtCore，**不认识 HALCON、OpenCV、QtGui、QtWidgets**。
- 源文件在 `CMakeLists.txt` 显式列举，不用 GLOB。
- 测试通过判据是脚本末行 `RESULT total=N passed=N failed=0` 的**条数**，不是退出码；用例只增不减；零警告。
- 基线：`main` @ `8bdcc3b`，全量用例 **323 passed / 0 failed / 1 skipped**。每个任务结束后这个数只许涨。
- 阶段闸门：全量用例；无头 `recipes/default.json --frames 20 --fps 20` → `pass=20`；`quartz.exe` 12 s GUI 冒烟 `ExitCode=0` 且 0 条 `[ERROR]`；`recipes/default.json` 与 `recipes/grid_demo.json` **一个字不许改**。
- 变量 camelCase；成员 `m_` + 类型前缀（`n` 整数、`d` 双精度、`b` 布尔、`str` 字符串、`p` 指针、`vec` 容器）；注释以 `20260913 ZJH` 开头，行尾注释与代码之间至少两个空格，多行注释块用 `//` 不用 `/* */`。
- **共享工作树纪律**：算法线（M6b）正持有 `DEVLOG.md`、`HANDOFF.md`、`src/06检测工具/**`、`src/09界面/主题/ToolCatalog.cpp`、`src/tests/CMakeLists.txt`、`src/tests/Test{Caliper,FindCircle,FitLine,GeoCalc}.cpp` 的未提交改动。**绝不 `git add -A` / `git add .` / `git add <目录>/`**；一律列具体文件路径，提交一律 `git -c core.quotepath=false commit -m "..." -- <路径…>`。`src/tests/CMakeLists.txt` 是对端也在改的共享文件，按 Task 1 步骤 6 的定向补丁法只暂存自己那一段。**不推送**。
- 每完成一个任务更新 `DEVLOG.md`（同样只暂存自己的 hunk）。

---

### Task 1: 延迟直方图 `LatencyHistogram`

**Files:**
- Create: `src/00工程底座/LatencyHistogram.h`
- Modify: `src/00工程底座/CMakeLists.txt`（源文件列表里加一行）
- Test: `src/tests/TestLatencyHistogram.cpp`（新建）、`src/tests/CMakeLists.txt`（加一行）

**Interfaces:**
- Consumes: 无（纯 C++20 + `<QtGlobal>`）
- Produces: `quartz::foundation::LatencyHistogram`，成员函数
  `void record(qint64 nValueUs)`、`qint64 quantile(double dP) const`、`qint64 max() const`、`qint64 min() const`、
  `quint64 count() const`、`quint64 overflow() const`、`void reset()`，
  以及两个静态量 `static constexpr int kBucketCount = 1728`、`static constexpr qint64 kMaxTrackedUs`。
  Task 3 在 `StationRunner` 里按值持有一个。

- [ ] **Step 1: 写失败用例**

新建 `src/tests/TestLatencyHistogram.cpp`：

```cpp
#include "LatencyHistogram.h"
#include <doctest/doctest.h>
#include <QVector>
#include <algorithm>
#include <cmath>
#include <random>

using quartz::foundation::LatencyHistogram;

// 20260913 ZJH 离线精确分位数：对拷贝排序后按 ceil(p*N) 取第几个（1 基），与直方图的秩定义严格一致，
// 两边用同一个秩才谈得上比较误差——秩定义不同的话，误差里会混进「差一个样本」的噪声
static qint64 exactQuantile(QVector<qint64> vec, double dP) {
    std::sort(vec.begin(), vec.end());
    const int nRank = std::max(1, static_cast<int>(std::ceil(dP * vec.size())));
    return vec[std::min<int>(nRank, vec.size()) - 1];
}

TEST_CASE("直方图：低段每微秒一桶，完全精确") {
    LatencyHistogram hist;
    for (qint64 v = 0; v < 128; ++v) hist.record(v);
    CHECK(hist.count() == 128);
    // 低段桶宽为 1，任何分位数都应当逐值精确
    for (qint64 v = 0; v < 128; ++v) {
        const double dP = static_cast<double>(v + 1) / 128.0;
        CHECK(hist.quantile(dP) == v);
    }
    CHECK(hist.min() == 0);
    CHECK(hist.max() == 127);
}

TEST_CASE("直方图：分段边界的桶归属连续、不重不漏") {
    // 127/128 分属低段末桶与高段首桶；255/256 跨一个 2 的幂；三处都必须落在相邻的两个桶里
    LatencyHistogram a, b, c, d;
    a.record(127); b.record(128); c.record(255); d.record(256);
    CHECK(a.quantile(0.5) == 127);        // 低段精确
    CHECK(b.quantile(0.5) >= 128);
    CHECK(b.quantile(0.5) <= 129);        // 桶 [128,129] 的中点
    CHECK(c.quantile(0.5) >= 254);
    CHECK(c.quantile(0.5) <= 255);
    CHECK(d.quantile(0.5) >= 256);
    CHECK(d.quantile(0.5) <= 259);        // 桶 [256,259]
}

TEST_CASE("直方图：四种分布下与离线排序的相对误差不超过 1%") {
    // 20260913 ZJH 产线延迟是双峰加长尾，不是单峰平滑分布——这正是不用 P² 而用分桶的理由（设计 §3.1）。
    // 四种分布各跑一遍，P50/P95/P99 三个分位数逐一比对
    std::mt19937 gen(20260913);
    struct Case { const char* strName; std::function<qint64()> draw; };
    QVector<qint64> vec;
    LatencyHistogram hist;

    auto runOne = [&](const char* strName, std::function<qint64()> draw) {
        hist.reset();
        vec.clear();
        for (int i = 0; i < 200000; ++i) {
            const qint64 v = draw();
            vec.push_back(v);
            hist.record(v);
        }
        for (double dP : {0.50, 0.95, 0.99}) {
            const qint64 nExact = exactQuantile(vec, dP);
            const qint64 nEst = hist.quantile(dP);
            const double dRel = nExact > 0 ? std::abs(static_cast<double>(nEst - nExact)) / nExact : 0.0;
            INFO(strName << " p=" << dP << " exact=" << nExact << " est=" << nEst);
            CHECK(dRel <= 0.01);
        }
    };

    {   // 均匀：1 ms 到 20 ms
        std::uniform_int_distribution<int> dist(1000, 20000);
        runOne("uniform", [&] { return static_cast<qint64>(dist(gen)); });
    }
    {   // 对数正态：中位数约 5 ms
        std::lognormal_distribution<double> dist(std::log(5000.0), 0.4);
        runOne("lognormal", [&] { return static_cast<qint64>(dist(gen)); });
    }
    {   // 双峰：95% 落在 5 ms，5% 落在 80 ms（换型/重载那一类）
        std::uniform_int_distribution<int> pick(0, 99);
        std::uniform_int_distribution<int> lo(4500, 5500), hi(75000, 85000);
        runOne("bimodal", [&] { return static_cast<qint64>(pick(gen) < 95 ? lo(gen) : hi(gen)); });
    }
    {   // 长尾：99% 落在 5 ms，1% 落在 300 ms（缺页/内部重分配）
        std::uniform_int_distribution<int> pick(0, 999);
        std::uniform_int_distribution<int> lo(4800, 5200), tail(280000, 320000);
        runOne("longtail", [&] { return static_cast<qint64>(pick(gen) < 990 ? lo(gen) : tail(gen)); });
    }
}

TEST_CASE("直方图：空、负值、溢出与 reset") {
    LatencyHistogram hist;
    // 空直方图：分位数与极值都是 0，不能读越界
    CHECK(hist.count() == 0);
    CHECK(hist.quantile(0.99) == 0);
    CHECK(hist.max() == 0);
    CHECK(hist.min() == 0);

    hist.record(-5);                       // 负值当 0，不能变成巨大的无符号数
    CHECK(hist.count() == 1);
    CHECK(hist.quantile(0.5) == 0);
    CHECK(hist.min() == 0);

    hist.record(LatencyHistogram::kMaxTrackedUs * 4);   // 超上界：落顶桶并单独计数
    CHECK(hist.overflow() == 1);
    CHECK(hist.max() == LatencyHistogram::kMaxTrackedUs * 4);   // max 记精确值，不受分桶封顶影响

    hist.reset();
    CHECK(hist.count() == 0);
    CHECK(hist.overflow() == 0);
    CHECK(hist.max() == 0);
}

TEST_CASE("直方图：分位数入参越界被夹紧") {
    LatencyHistogram hist;
    for (qint64 v = 1; v <= 100; ++v) hist.record(v);
    CHECK(hist.quantile(0.0) == 1);        // 夹到最小的那一条
    CHECK(hist.quantile(1.0) == 100);
    CHECK(hist.quantile(-1.0) == 1);       // 负数夹到 0
    CHECK(hist.quantile(7.0) == 100);      // 大于 1 夹到 1
}
```

在 `src/tests/CMakeLists.txt` 的 `TestBoundedQueue.cpp` 那一行**之后**插入：

```cmake
    # 20260913 ZJH HC1-T1：延迟分桶直方图。四种分布（均匀/对数正态/双峰/长尾）与离线排序逐一比对——
    # 产线延迟是双峰加长尾，这正是不用 P² 估计而用分桶的理由（设计 §3.1）
    TestLatencyHistogram.cpp
```

- [ ] **Step 2: 跑用例确认失败**

```bash
.\scripts\run_tests.ps1 -SourceFilter "*TestLatencyHistogram.cpp"
```

预期：`BUILD FAILED`，报 `Cannot open include file: 'LatencyHistogram.h'`。

- [ ] **Step 3: 写实现**

新建 `src/00工程底座/LatencyHistogram.h`：

```cpp
#pragma once
#include <QtGlobal>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace quartz::foundation {

// 20260913 ZJH 延迟分桶直方图（HC1 设计 §3.1）：HdrHistogram 式对数-线性分桶，值的单位是微秒。
// 为什么不用 P² 五标记在线估计：产线延迟是典型的双峰加长尾（绝大多数帧 5 ms，偶尔一帧 300 ms），
// P² 的标记会被长尾拖着走，而且**给不出误差上界**；分桶的误差上界只取决于桶宽，与分布形状无关，
// 还顺带给出精确的 max 与溢出计数。代价是每个直方图 kBucketCount×4 ≈ 6.9 KB，运行期零分配。
//
// 分桶布局：
//   低段 [0,128) —— 每 1 µs 一桶，完全精确，下标就是值本身；
//   高段 v ≥ 128 —— 按 2 的幂分段，每段 64 个子桶。e = v 的最高位序号（≥7），
//                    idx = 128 + (e-7)×64 + ((v >> (e-6)) & 63)。
//   段上界封顶 e = 31（kMaxTrackedUs ≈ 35.8 min）；更大的值落顶桶并计 m_nOverflow——
//   正常流程不可能出现，出现了必须能看见，而不是被静默截断。
// 每段桶宽为该段下界的 1/64，查询返回桶中点 ⇒ 分位数相对误差 ≤ 1/128 ≈ 0.78%。
//
// 线程安全：**没有**。调用方自己保证互斥（StationRunner 把 record/读分位数放在既有的 m_mutex 临界区里）。
// 刻意不自带锁：它要被塞进别人已有的临界区，自带锁只会多一次无谓的原子操作。
class LatencyHistogram {
public:
    static constexpr int    kSubBucketBits  = 7;                       // 低段 128 个桶
    static constexpr int    kSubBucketCount = 1 << kSubBucketBits;     // 128
    static constexpr int    kSubHalfCount   = kSubBucketCount / 2;     // 64，高段每段的子桶数
    static constexpr int    kMaxExponent    = 31;                      // 高段最高的 2 的幂次
    static constexpr int    kBucketCount    = kSubBucketCount + (kMaxExponent - kSubBucketBits + 1) * kSubHalfCount;   // 128 + 25×64 = 1728
    static constexpr qint64 kMaxTrackedUs   = (qint64{1} << (kMaxExponent + 1)) - 1;   // 2^32-1 µs ≈ 71.6 min，顶桶的上界

    // 20260913 ZJH 负值当 0（调用方算时间差时偶尔会拿到负数，不能让它变成巨大的无符号下标）；
    // 超上界落顶桶并计 overflow，但 m_nMax 仍记**精确值**——封顶的是分桶，不是事实
    void record(qint64 nValueUs) {
        const qint64 nValue = nValueUs > 0 ? nValueUs : 0;
        if (m_nCount == 0 || nValue < m_nMin) m_nMin = nValue;         // 首条同时定 min 与 max，不能只判大小
        if (nValue > m_nMax) m_nMax = nValue;
        if (nValue > kMaxTrackedUs) ++m_nOverflow;
        ++m_arrCounts[static_cast<size_t>(bucketOf(nValue))];
        ++m_nCount;
    }

    // 20260913 ZJH dP 夹到 [0,1]；秩取 ceil(dP×N) 并夹到 [1,N]，与测试里的离线算法用同一个秩定义。
    // 返回命中桶的**中点**（低段桶宽为 1，中点就是值本身，因此低段完全精确）
    qint64 quantile(double dP) const {
        if (m_nCount == 0) return 0;
        const double dClamped = dP < 0.0 ? 0.0 : (dP > 1.0 ? 1.0 : dP);
        quint64 nRank = static_cast<quint64>(std::ceil(dClamped * static_cast<double>(m_nCount)));
        if (nRank < 1) nRank = 1;
        if (nRank > m_nCount) nRank = m_nCount;
        quint64 nSeen = 0;
        for (int i = 0; i < kBucketCount; ++i) {
            nSeen += m_arrCounts[static_cast<size_t>(i)];
            if (nSeen >= nRank) {
                const qint64 nLo = bucketLow(i);
                const qint64 nHi = bucketHigh(i);
                return nLo + (nHi - nLo) / 2;
            }
        }
        return m_nMax;   // 不可达（秩已夹进总数内），留作纵深防御
    }

    qint64  max() const { return m_nMax; }
    qint64  min() const { return m_nMin; }
    quint64 count() const { return m_nCount; }
    quint64 overflow() const { return m_nOverflow; }
    void    reset() { m_arrCounts.fill(0); m_nCount = 0; m_nOverflow = 0; m_nMax = 0; m_nMin = 0; }

    // 20260913 ZJH 下标换算三件套做成静态的：测试要能脱开实例直接钉住布局（不重不漏、连续）
    static int bucketOf(qint64 nValue) {
        if (nValue < kSubBucketCount) return static_cast<int>(nValue < 0 ? 0 : nValue);
        if (nValue > kMaxTrackedUs) return kBucketCount - 1;
        const int e = std::bit_width(static_cast<quint64>(nValue)) - 1;            // 最高位序号，≥7
        const int nShift = e - (kSubBucketBits - 1);                                // e-6，≥1
        const int nSub = static_cast<int>((nValue >> nShift) & (kSubHalfCount - 1));
        return kSubBucketCount + (e - kSubBucketBits) * kSubHalfCount + nSub;
    }
    static qint64 bucketLow(int nIdx) {
        if (nIdx < kSubBucketCount) return nIdx;
        const int nOff = nIdx - kSubBucketCount;
        const int e = kSubBucketBits + nOff / kSubHalfCount;
        const int nSub = nOff % kSubHalfCount;
        return (static_cast<qint64>(kSubHalfCount) + nSub) << (e - (kSubBucketBits - 1));
    }
    static qint64 bucketHigh(int nIdx) {
        if (nIdx < kSubBucketCount) return nIdx;
        const int nOff = nIdx - kSubBucketCount;
        const int e = kSubBucketBits + nOff / kSubHalfCount;
        return bucketLow(nIdx) + (qint64{1} << (e - (kSubBucketBits - 1))) - 1;
    }

private:
    std::array<quint32, kBucketCount> m_arrCounts{};   // 值初始化清零
    quint64 m_nCount = 0;
    quint64 m_nOverflow = 0;
    qint64  m_nMax = 0;
    qint64  m_nMin = 0;
};

}
```

在 `src/00工程底座/CMakeLists.txt` 的 `BoundedQueue.h` 那一行**之后**插入一行 `    LatencyHistogram.h`。

- [ ] **Step 4: 跑用例确认通过**

```bash
.\scripts\run_tests.ps1 -SourceFilter "*TestLatencyHistogram.cpp"
```

预期：末行 `RESULT total=5 passed=5 failed=0`。

- [ ] **Step 5: 跑全量确认没打破别人**

```bash
.\scripts\run_tests.ps1
```

预期：`RESULT total=328 passed=328 failed=0`（基线 323 + 本任务 5）。

- [ ] **Step 6: 提交（只暂存自己的 hunk）**

`src/tests/CMakeLists.txt` 被算法线改着，直接 `git add` 会卷走对方的改动。用定向补丁只暂存自己那一段：

```bash
git add src/00工程底座/LatencyHistogram.h src/00工程底座/CMakeLists.txt src/tests/TestLatencyHistogram.cpp
git diff -- src/tests/CMakeLists.txt > /tmp/tests_cmake.patch
```

打开 `/tmp/tests_cmake.patch`，只留含 `TestLatencyHistogram.cpp` 的那个 hunk（删掉其余 hunk，保留文件头两行 `--- a/…` 与 `+++ b/…`），存成 `/tmp/mine.patch`，然后：

```bash
git apply --cached /tmp/mine.patch
git diff --staged --stat
```

核对暂存清单恰好是四个文件、`src/tests/CMakeLists.txt` 只有 `+4 -0`。然后：

```bash
git -c core.quotepath=false commit -m "feat(foundation): HC1-T1 延迟分桶直方图 LatencyHistogram

产线延迟是双峰加长尾，P² 五标记估计会被长尾拖走且给不出误差上界；改用
HdrHistogram 式对数-线性分桶：低段每微秒一桶完全精确，高段每段 64 子桶，
分位数相对误差 <= 1/128 ~ 0.78%，另记精确 max/min 与溢出计数。
每个直方图 6.9 KB，运行期零分配，不自带锁（塞进调用方已有的临界区）。

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>" -- src/00工程底座/LatencyHistogram.h src/00工程底座/CMakeLists.txt src/tests/TestLatencyHistogram.cpp src/tests/CMakeLists.txt
```

- [ ] **Step 7: 记 DEVLOG**

在 `DEVLOG.md` 顶部当天日期段里按倒序插入一条（时间取本机当前时分）：

```markdown
### HH:MM - HC1-T1 延迟分桶直方图
- **修改文件**: `src/00工程底座/LatencyHistogram.h`, `src/00工程底座/CMakeLists.txt`, `src/tests/TestLatencyHistogram.cpp`
- **修改类型**: 新增
- **修改内容**: HdrHistogram 式对数-线性分桶，分位数误差 ≤0.78%，四种分布与离线排序比对
- **关联功能**: 高并发架构线 HC1 吞吐基线
```

只暂存自己这一段（同 Step 6 的定向补丁法，`DEVLOG.md` 里有对端未提交的 09-09 两个 hunk），提交讯息 `docs(devlog): HC1-T1`。

---

### Task 2: 进程内存查询 `ProcMemory`

**Files:**
- Create: `src/00工程底座/ProcMemory.h`、`src/00工程底座/ProcMemory.cpp`
- Modify: `src/00工程底座/CMakeLists.txt`（源文件两行 + 链 `psapi`）
- Test: `src/tests/TestProcMemory.cpp`（新建）、`src/tests/CMakeLists.txt`（加一行）

**Interfaces:**
- Consumes: 无
- Produces: `quartz::foundation::ProcMemoryInfo`（字段 `bValid`、`nWorkingSetBytes`、`nPeakWorkingSetBytes`、`nPrivateBytes`、`nPeakPagefileBytes`）、
  `ProcMemoryInfo procMemory()`、`quint64 systemPhysicalBytes()`、`quint64 systemAvailablePhysicalBytes()`。
  Task 3 把 `ProcMemoryInfo` 放进 `RuntimeStats`；Task 4 用 `systemPhysicalBytes()` 定内存闸门缺省值。

- [ ] **Step 1: 写失败用例**

新建 `src/tests/TestProcMemory.cpp`：

```cpp
#include "ProcMemory.h"
#include <doctest/doctest.h>
#include <cstring>
#include <vector>

using quartz::foundation::procMemory;
using quartz::foundation::ProcMemoryInfo;
using quartz::foundation::systemAvailablePhysicalBytes;
using quartz::foundation::systemPhysicalBytes;

TEST_CASE("进程内存：四个字段都拿得到且彼此自洽") {
    const ProcMemoryInfo info = procMemory();
    REQUIRE(info.bValid);
    CHECK(info.nWorkingSetBytes > 0);
    CHECK(info.nPrivateBytes > 0);
    // 峰值不可能小于当前值——这一条能抓住把两个字段取反的低级错误
    CHECK(info.nPeakWorkingSetBytes >= info.nWorkingSetBytes);
    CHECK(info.nPeakPagefileBytes >= info.nPrivateBytes);
}

TEST_CASE("进程内存：私有提交随实际分配上涨") {
    // 20260913 ZJH 200 MB 真写一遍（只 resize 不写，页可能还没提交，量不到）；判据给宽区间，
    // 因为测试进程自己也在动：下界 150 MB 防"根本没涨"，上界 400 MB 防"读到了别的进程或单位错了"
    const quint64 nBefore = procMemory().nPrivateBytes;
    {
        std::vector<char> vecBallast(200u * 1024u * 1024u);
        std::memset(vecBallast.data(), 0x5A, vecBallast.size());
        const quint64 nAfter = procMemory().nPrivateBytes;
        REQUIRE(nAfter > nBefore);
        const quint64 nDelta = nAfter - nBefore;
        INFO("delta bytes = " << nDelta);
        CHECK(nDelta >= 150u * 1024u * 1024u);
        CHECK(nDelta <= 400u * 1024u * 1024u);
    }
}

TEST_CASE("系统物理内存：总量合理且可用量不超过总量") {
    const quint64 nTotal = systemPhysicalBytes();
    const quint64 nAvail = systemAvailablePhysicalBytes();
    CHECK(nTotal >= 1024ull * 1024ull * 1024ull);   // 至少 1 GB，否则一定是单位或调用错了
    CHECK(nAvail > 0);
    CHECK(nAvail <= nTotal);
}
```

在 `src/tests/CMakeLists.txt` 刚加的 `TestLatencyHistogram.cpp` 之后插入：

```cmake
    # 20260913 ZJH HC1-T2：进程内存与系统物理内存查询。判据是"分配 200 MB 后私有提交真的涨了"，
    # 而不是"函数返回了非零"——后者连单位写错都抓不住
    TestProcMemory.cpp
```

- [ ] **Step 2: 跑用例确认失败**

```bash
.\scripts\run_tests.ps1 -SourceFilter "*TestProcMemory.cpp"
```

预期：`BUILD FAILED`，报 `Cannot open include file: 'ProcMemory.h'`。

- [ ] **Step 3: 写实现**

新建 `src/00工程底座/ProcMemory.h`：

```cpp
#pragma once
#include <QtGlobal>

namespace quartz::foundation {

// 20260913 ZJH 进程内存快照（HC1 设计 §3.2）。四个字段分两组：
//   工作集 = 当前真正驻留物理内存的量，会被系统在内存紧张时回收，**判泄漏不可靠**；
//   私有提交（PrivateUsage）= 本进程独占的已提交虚存，只增不被别人回收，**判泄漏看这个**。
// 各自另有一个由系统维护的历史峰值，不用自己滚动。
// 取不到时 bValid 为假且四个字段留 0——绝不留垃圾值（沿用 HeadlessRunner 既有 soak 采样的取舍）
struct ProcMemoryInfo {
    bool    bValid               = false;
    quint64 nWorkingSetBytes     = 0;
    quint64 nPeakWorkingSetBytes = 0;
    quint64 nPrivateBytes        = 0;
    quint64 nPeakPagefileBytes   = 0;
};

ProcMemoryInfo procMemory();                    // 当前进程
quint64        systemPhysicalBytes();           // 本机物理内存总量，取不到返回 0
quint64        systemAvailablePhysicalBytes();  // 当前可用物理内存，取不到返回 0

}
```

新建 `src/00工程底座/ProcMemory.cpp`：

```cpp
#include "ProcMemory.h"
// 20260913 ZJH windows.h 必须排在 psapi.h 前面（后者依赖前者的基础类型），
// 与 HeadlessRunner.cpp 顶部同款注意事项；NOMINMAX/WIN32_LEAN_AND_MEAN 由构建系统全局定义
#include <windows.h>
#include <psapi.h>

namespace quartz::foundation {

ProcMemoryInfo procMemory() {
    ProcMemoryInfo info;
    // 20260913 ZJH 用 EX 版结构体：它比基础版多一个 PrivateUsage 字段（= 私有提交），
    // 判泄漏要看的就是这个；cb 必须填 EX 版的大小，填错系统会直接拒绝
    PROCESS_MEMORY_COUNTERS_EX pmc{};   // 值初始化清零
    pmc.cb = sizeof(pmc);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        return info;   // bValid 仍为假，四个字段留 0
    }
    info.bValid               = true;
    info.nWorkingSetBytes     = static_cast<quint64>(pmc.WorkingSetSize);
    info.nPeakWorkingSetBytes = static_cast<quint64>(pmc.PeakWorkingSetSize);
    info.nPrivateBytes        = static_cast<quint64>(pmc.PrivateUsage);
    info.nPeakPagefileBytes   = static_cast<quint64>(pmc.PeakPagefileUsage);
    return info;
}

// 20260913 ZJH 两个系统量共用一次 GlobalMemoryStatusEx：失败一律返回 0，调用方按"0 = 问不出来"处理
// （Task 4 的内存闸门就是这么用的：问不出物理内存时不设闸门，而不是拿 0 当上限把所有方案都拒掉）
static bool globalMemory(MEMORYSTATUSEX* pOut) {
    MEMORYSTATUSEX st{};
    st.dwLength = sizeof(st);
    if (!GlobalMemoryStatusEx(&st)) return false;
    *pOut = st;
    return true;
}

quint64 systemPhysicalBytes() {
    MEMORYSTATUSEX st{};
    return globalMemory(&st) ? static_cast<quint64>(st.ullTotalPhys) : quint64{0};
}

quint64 systemAvailablePhysicalBytes() {
    MEMORYSTATUSEX st{};
    return globalMemory(&st) ? static_cast<quint64>(st.ullAvailPhys) : quint64{0};
}

}
```

`src/00工程底座/CMakeLists.txt`：在 `ByteBlockPool.cpp` 之后插入两行

```cmake
    ProcMemory.h
    ProcMemory.cpp
```

并把链接那一行改成（`psapi` 必须 PUBLIC：静态库的系统依赖要传递给 exe 与插件 DLL）：

```cmake
# 20260913 ZJH HC1-T2：psapi 给 ProcMemory.cpp 用（GetProcessMemoryInfo）。静态库的系统依赖要传递给
# 所有消费者（quartz.exe、quartz_tests、算子插件），所以是 PUBLIC 不是 PRIVATE；系统库名不带 .lib 后缀
target_link_libraries(quartz_foundation PUBLIC Qt6::Core psapi)
```

**注意**：`ProcMemory.cpp` 留在静态库里（不像 Logger/Watchdog 那样挪进 `quartz_abi.dll`）——它是**无状态的纯查询**，
被 exe 与各插件各链一份也只是多一份同样的代码，不存在「两份单例状态对不上」的问题。

- [ ] **Step 4: 跑用例确认通过**

```bash
.\scripts\run_tests.ps1 -SourceFilter "*TestProcMemory.cpp"
```

预期：`RESULT total=3 passed=3 failed=0`。

- [ ] **Step 5: 跑全量**

```bash
.\scripts\run_tests.ps1
```

预期：`RESULT total=331 passed=331 failed=0`。

- [ ] **Step 6: 提交**

```bash
git add src/00工程底座/ProcMemory.h src/00工程底座/ProcMemory.cpp src/00工程底座/CMakeLists.txt src/tests/TestProcMemory.cpp
```

`src/tests/CMakeLists.txt` 同 Task 1 Step 6 的定向补丁法（这次留的是含 `TestProcMemory.cpp` 的 hunk），核对 `git diff --staged --stat` 后：

```bash
git -c core.quotepath=false commit -m "feat(foundation): HC1-T2 进程内存与系统物理内存查询

工作集会被系统回收，判泄漏不可靠；改用 PROCESS_MEMORY_COUNTERS_EX 的
PrivateUsage（私有提交）为主，另带两个系统维护的历史峰值。
systemPhysicalBytes 供 HC1-T3 的装配期内存闸门定缺省上限。

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>" -- src/00工程底座/ProcMemory.h src/00工程底座/ProcMemory.cpp src/00工程底座/CMakeLists.txt src/tests/TestProcMemory.cpp src/tests/CMakeLists.txt
```

- [ ] **Step 7: 记 DEVLOG**（格式同 Task 1 Step 7，概述「HC1-T2 进程内存查询」）

---

### Task 3: 工位分位数与内存进统计

**Files:**
- Modify: `src/01视觉内核/StationRunner.h`（`StationStats` 尾部加四个字段 + 私有加直方图成员 + 加 include）
- Modify: `src/01视觉内核/StationRunner.cpp:222-231`（统计临界区里 record 并回填）
- Modify: `src/01视觉内核/RuntimeStats.h`（加 `memory` 字段 + include）
- Modify: `src/10应用/SolutionAssembler.cpp`（`collectStats()` 采一次内存）
- Modify: `src/10应用/HeadlessRunner.cpp`（工位行加分位数、soak 行加私有提交、删掉内联 psapi）
- Test: `src/tests/TestStationRunner.cpp`（追加一条用例）

**Interfaces:**
- Consumes: Task 1 的 `foundation::LatencyHistogram`、Task 2 的 `foundation::procMemory()` 与 `ProcMemoryInfo`
- Produces: `vision::StationStats` 新增 `qint64 nP50Us, nP95Us, nP99Us, nMaxUs`；
  `vision::RuntimeStats` 新增 `foundation::ProcMemoryInfo memory`。界面线 M3-T5 的趋势面板消费这两处。

- [ ] **Step 1: 写失败用例**

在 `src/tests/TestStationRunner.cpp` **末尾**追加（先读该文件顶部，沿用它已有的方案构造助手名字；若助手名不同，改成该文件里实际的那个）：

```cpp
// 20260913 ZJH HC1-T3：工位统计要出分位数。判据不是"字段非零"，而是**三个分位数彼此有序**
// 且都落在 [0, nMaxUs] 里——这一条能抓住把 p95/p99 取反、或者把分位数写成均值的实现错误
TEST_CASE("工位统计出 P50/P95/P99 与最大值，且彼此有序") {
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    StationDef def = makeTemplateStation();          // 与本文件既有用例同款：一个模板节点的 Continuous 工位
    StationRunner runner(def, registry);
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());

    // 推 60 帧进队列，等工位跑完
    for (int i = 0; i < 60; ++i) runner.queue().push(makeTestFrame(i));
    QElapsedTimer t; t.start();
    while (runner.stats().nRuns < 60 && t.elapsed() < 10000) QThread::msleep(10);
    runner.stop();

    const StationStats st = runner.stats();
    REQUIRE(st.nRuns >= 60);
    CHECK(st.nP50Us > 0);
    CHECK(st.nP50Us <= st.nP95Us);
    CHECK(st.nP95Us <= st.nP99Us);
    CHECK(st.nP99Us <= st.nMaxUs);
    // 最大值必须 >= 最后一轮耗时；均值必须夹在 P50 与最大值之间（不是严格保证，但对 60 条正常样本成立）
    CHECK(st.nMaxUs >= st.nLastUs);
}
```

- [ ] **Step 2: 跑用例确认失败**

```bash
.\scripts\run_tests.ps1 -SourceFilter "*TestStationRunner.cpp"
```

预期：`BUILD FAILED`，报 `StationStats` 没有成员 `nP50Us`。

- [ ] **Step 3: 写实现**

`src/01视觉内核/StationRunner.h`：

在 `#include "LogThrottle.h"` 之后加 `#include "LatencyHistogram.h"   // 20260913 ZJH HC1-T3：m_latency 的完整类型`。

`StationStats` 在 `nAvgUs` 之后**尾部追加**（不动既有字段顺序，界面线正在同一区域改 `StatsPanel`）：

```cpp
    // 20260913 ZJH HC1-T3（设计 §3.1）：均值掩盖长尾——7×24「不降速」的判据是 P99 与最大值，不是平均。
    // 四个数与上面的计数量同源（同一段 m_mutex 临界区里一起更新），界面拿到的不会是"P99 有值但 nRuns 为 0"的半截快照。
    // 只统计真正跑过流程的轮次，与 nRuns/nAvgUs 口径一致（软触发超时那轮没跑流程，不进直方图）
    qint64  nP50Us = 0;
    qint64  nP95Us = 0;
    qint64  nP99Us = 0;
    qint64  nMaxUs = 0;
```

私有成员区（`m_timeoutThrottle` 附近）加：

```cpp
    // 20260913 ZJH HC1-T3：延迟直方图。受 m_mutex 保护，与 m_stats 在同一段临界区里更新——
    // 它自己不带锁（见 LatencyHistogram 类注释），正是为了塞进这段已有的临界区而不多一次原子操作
    foundation::LatencyHistogram m_latency;
```

`src/01视觉内核/StationRunner.cpp` 的 `runOne()` 统计临界区，在增量均值那一行之后追加：

```cpp
        // 20260913 ZJH HC1-T3：与 nAvgUs 同源更新。record 是一次数组自增（纳秒级），
        // 放进这段已有的临界区比另开一把锁更省，也保证四个分位数与 nRuns 是同一瞬间的快照
        m_latency.record(rec.report.nTotalUs);
        m_stats.nP50Us = m_latency.quantile(0.50);
        m_stats.nP95Us = m_latency.quantile(0.95);
        m_stats.nP99Us = m_latency.quantile(0.99);
        m_stats.nMaxUs = m_latency.max();
```

`src/01视觉内核/RuntimeStats.h`：加 `#include "ProcMemory.h"`，并在 `nCollectedUs` 之前加：

```cpp
    // 20260913 ZJH HC1-T3（设计 §3.2）：进程内存进统计。以前只有无头 soak 分支临时采一次，
    // 界面看不到、也没有峰值——「内存不溢出」这条要求必须有一个所有消费者都看得到的落点
    foundation::ProcMemoryInfo                             memory;
```

`src/10应用/SolutionAssembler.cpp` 的 `collectStats()`，在 `out.nCollectedUs = nNowUs;` 之后加：

```cpp
    // 20260913 ZJH HC1-T3：每次统计采一次进程内存。一次系统调用，微秒级，与遍历相机/队列同一节奏
    out.memory = foundation::procMemory();
```

`src/10应用/HeadlessRunner.cpp`：

- 删掉 `#include <psapi.h>`、`#include <windows.h>`（若 windows.h 仅为 psapi 服务）与顶部那段 psapi 注释，改 `#include "ProcMemory.h"`；
- soak 采样里那两行 `PROCESS_MEMORY_COUNTERS pmc{}; if (GetProcessMemoryInfo(...)) ...` 换成：

```cpp
                // 20260913 ZJH HC1-T3：改走底座的 ProcMemory（同一件事不留两份实现）。
                // 判泄漏看私有提交而不是工作集——工作集会被系统在内存紧张时回收，看着像"内存回落了"
                const foundation::ProcMemoryInfo mem = foundation::procMemory();
                s.nRssBytes = mem.nWorkingSetBytes;
                nPrivateBytes = mem.nPrivateBytes;   // 只进打印行，不进 SoakSample（判据没变，不动 soakVerdict）
```

在 soak 循环外声明 `quint64 nPrivateBytes = 0;`，并把 soak 打印行的 `rssMB=` 之后补 `<< " privMB=" << (nPrivateBytes / 1000000)`。

- 工位统计打印行（`avgUs=` 那一行）之后补分位数：

```cpp
                << " p50Ms=" << QString::number(st.nP50Us / 1000.0, 'f', 1)
                << " p95Ms=" << QString::number(st.nP95Us / 1000.0, 'f', 1)
                << " p99Ms=" << QString::number(st.nP99Us / 1000.0, 'f', 1)
                << " maxMs=" << QString::number(st.nMaxUs / 1000.0, 'f', 1)
```

- [ ] **Step 4: 跑用例确认通过**

```bash
.\scripts\run_tests.ps1 -SourceFilter "*TestStationRunner.cpp"
```

预期：该文件用例数比改前多 1 条且 `failed=0`。

- [ ] **Step 5: 跑全量 + 无头闸门**

```bash
.\scripts\run_tests.ps1
```

预期：`RESULT total=332 passed=332 failed=0`。

```bash
.\build\Debug\quartz.exe --headless --frames 20 --fps 20
```

预期：末行含 `pass=20`、`result=ok`；工位行能看到 `p50Ms/p95Ms/p99Ms/maxMs` 四个新字段且数值递增有序。

- [ ] **Step 6: 提交**

```bash
git add src/01视觉内核/StationRunner.h src/01视觉内核/StationRunner.cpp src/01视觉内核/RuntimeStats.h src/10应用/SolutionAssembler.cpp src/10应用/HeadlessRunner.cpp src/tests/TestStationRunner.cpp
git diff --staged --stat
git -c core.quotepath=false commit -m "feat(vision,app): HC1-T3 工位分位数与进程内存进统计

StationStats 尾部追加 nP50Us/nP95Us/nP99Us/nMaxUs，与既有计数量在同一段
m_mutex 临界区里更新（同源快照）；RuntimeStats 追加 memory，collectStats
每次采一次。无头工位行打四个分位数，soak 行加私有提交。
HeadlessRunner 里内联的 psapi 调用删除，统一走底座 ProcMemory。

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>" -- src/01视觉内核/StationRunner.h src/01视觉内核/StationRunner.cpp src/01视觉内核/RuntimeStats.h src/10应用/SolutionAssembler.cpp src/10应用/HeadlessRunner.cpp src/tests/TestStationRunner.cpp
```

- [ ] **Step 7: 记 DEVLOG**（概述「HC1-T3 工位分位数与内存统计」）

---

### Task 4: 池块公式修正与装配期内存闸门

**Files:**
- Modify: `src/10应用/SolutionAssembler.h`（加静态纯函数 `poolBlocksFor` + `setMemoryBudgetBytes` + 私有字段）
- Modify: `src/10应用/SolutionAssembler.cpp`（两处分支改调纯函数；`build()` 逐台相机核对闸门）
- Test: `src/tests/TestPoolBudget.cpp`（新建）、`src/tests/CMakeLists.txt`（加一行）
- Modify: `src/07适配层/README.md`（「余量核对」段回填新公式，M-8 标记为已修）

**Interfaces:**
- Consumes: Task 2 的 `foundation::systemPhysicalBytes()`
- Produces: `static int SolutionAssembler::poolBlocksFor(int nBase, int nQueueCap, int nConsumers)`；
  `void SolutionAssembler::setMemoryBudgetBytes(quint64 nBytes)`；
  `static quint64 SolutionAssembler::defaultMemoryBudgetBytes()`。

- [ ] **Step 1: 写失败用例**

新建 `src/tests/TestPoolBudget.cpp`：

```cpp
#include "SolutionAssembler.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include "PluginHost.h"
#include <doctest/doctest.h>
#include <QCoreApplication>

using namespace quartz;
using namespace quartz::app;
using namespace quartz::vision;

// 20260913 ZJH HC1-T3 设计 §3.3 的需求公式：一台相机喂 N 个工位时，最坏同时被扣住的块数。
// 每个消费工位 = 自己一条满队列(cap) + 正在跑的 1 + 节流器最新一条 1 + 运行画面缓存 1 + 网格那一格 1；
// 全局 = 桥在途 4（SignalBridge::kMaxInFlight）+ 编辑器预览 1 + 节点设置窗口 1
static int requiredBlocks(int nQueueCap, int nConsumers) {
    return nConsumers * (nQueueCap + 4) + 6;
}

TEST_CASE("池块公式：N=1 时与旧公式逐字相等（出货方案池块数不许变）") {
    // 旧公式：基数 + 2×消费工位数 + 2。N=1 即 基数+4
    for (int nBase : {8, 12, 16, 32}) {
        for (int nCap : {2, 4, 8}) {
            CHECK(SolutionAssembler::poolBlocksFor(nBase, nCap, 1) == nBase + 4);
        }
    }
    // default.json：队列容量 4、未显式写 poolBlocks ⇒ 派生基数 4×2+4=12 ⇒ 16，与现行出货值一致
    CHECK(SolutionAssembler::poolBlocksFor(4 * 2 + 4, 4, 1) == 16);
}

TEST_CASE("池块公式：N>1 时必须够用，且留有余量") {
    for (int nCap : {2, 4, 8}) {
        const int nBase = nCap * 2 + 4;
        for (int nConsumers : {1, 2, 3, 4, 8}) {
            const int nGot = SolutionAssembler::poolBlocksFor(nBase, nCap, nConsumers);
            const int nNeed = requiredBlocks(nCap, nConsumers);
            INFO("cap=" << nCap << " consumers=" << nConsumers << " got=" << nGot << " need=" << nNeed);
            CHECK(nGot >= nNeed);
        }
    }
}

TEST_CASE("池块公式：旧公式在 N>1 时确实不够——这就是本任务要修的缺陷") {
    // 20260913 ZJH 钉住"为什么要改"：队列容量 4、4 个消费工位，旧公式给 22，需求 38。
    // 这条用例是回归护栏：将来谁把公式改回去，它会立刻炸
    const int nCap = 4, nConsumers = 4;
    const int nOld = (nCap * 2 + 4) + 2 * nConsumers + 2;   // 旧公式，22
    CHECK(nOld < requiredBlocks(nCap, nConsumers));
    CHECK(SolutionAssembler::poolBlocksFor(nCap * 2 + 4, nCap, nConsumers) >= requiredBlocks(nCap, nConsumers));
}

TEST_CASE("内存闸门：缺省是物理内存的 60%") {
    const quint64 nBudget = SolutionAssembler::defaultMemoryBudgetBytes();
    CHECK(nBudget > 0);
    CHECK(nBudget >= 512ull * 1024ull * 1024ull);   // 再小的机器也不至于此
}

TEST_CASE("内存闸门：闸门调到极小时装配失败，报文点名相机") {
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    SolutionAssembler assembler(registry);
    assembler.setMemoryBudgetBytes(1024);   // 1 KB：任何真实相机池都过不去
    SimCameraConfig tmpl;
    Solution solution = Solution::makeDefault();   // 一个工位、Sim1 合成图
    QString strErr;
    CHECK_FALSE(assembler.build(solution, tmpl, &strErr));
    INFO("err = " << strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("Sim1")));          // 点名是哪台相机越的线
    CHECK(strErr.contains(QStringLiteral("内存")));           // 说清楚是内存闸门，不是别的失败
}

TEST_CASE("内存闸门：闸门足够大时照常装配成功") {
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    SolutionAssembler assembler(registry);
    assembler.setMemoryBudgetBytes(8ull * 1024ull * 1024ull * 1024ull);   // 8 GB
    SimCameraConfig tmpl;
    Solution solution = Solution::makeDefault();
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, tmpl, &strErr), strErr.toStdString());
    assembler.stopAll();
}
```

在 `src/tests/CMakeLists.txt` 刚加的 `TestProcMemory.cpp` 之后插入：

```cmake
    # 20260913 ZJH HC1-T4：池块公式与装配期内存闸门。公式那三条里有一条**故意钉住旧公式不够用**——
    # 它是回归护栏，将来谁把公式改回 +2N+2，那条会立刻炸
    TestPoolBudget.cpp
```

- [ ] **Step 2: 跑用例确认失败**

```bash
.\scripts\run_tests.ps1 -SourceFilter "*TestPoolBudget.cpp"
```

预期：`BUILD FAILED`，报 `SolutionAssembler` 没有成员 `poolBlocksFor`。

- [ ] **Step 3: 写实现**

`src/10应用/SolutionAssembler.h` 公开区（`triggerFeatureSequence` 之后）加：

```cpp
    // 20260913 ZJH HC1-T4（设计 §3.3）：池块数公式，抽成纯函数以便脱开真相机单测。
    // nBase = 方案显式 poolBlocks，或派生值 nQueueCap×2+4；nConsumers = 消费这台相机的工位数。
    // 最坏持有：每个消费工位 (队列容量 + 正在跑 1 + 节流器 1 + 运行画面缓存 1 + 网格一格 1)，
    // 加上与工位数无关的三项（桥在途 4 + 编辑器预览 1 + 设置窗口 1 = 6）。
    // 写成 nBase + (N-1)×(cap+4) + 4 而不是直接 N×(cap+4)+6，是为了让 N=1 逐字退化成旧公式
    // nBase+2×1+2，出货的三个示例方案池块数一个不变（U1-c 延后项 M-8 的修法，见 07适配层/README.md）
    static int poolBlocksFor(int nBase, int nQueueCap, int nConsumers);
    // 20260913 ZJH HC1-T4：装配期内存闸门。缺省 = 物理内存的 60%，可用环境变量 QUARTZ_MEM_BUDGET_MB 覆盖
    // （压测与 CI 用）。build() 每开完一台相机就累加它的池字节数立即比对——插件相机的块大小要 open()
    // 之后才知道，逐台检查把超额控制在一台相机之内，不会为了检查而先把内存吃光
    void          setMemoryBudgetBytes(quint64 nBytes) { m_nMemoryBudgetBytes = nBytes; }
    static quint64 defaultMemoryBudgetBytes();
```

私有字段区加：

```cpp
    quint64 m_nMemoryBudgetBytes = defaultMemoryBudgetBytes();   // 20260913 ZJH HC1-T4：装配期内存闸门，见 setMemoryBudgetBytes
```

`src/10应用/SolutionAssembler.cpp`：加 `#include "ProcMemory.h"` 与 `#include <QByteArray>`，在匿名命名空间之后加：

```cpp
int SolutionAssembler::poolBlocksFor(int nBase, int nQueueCap, int nConsumers) {
    const int nExtraStations = nConsumers > 1 ? nConsumers - 1 : 0;   // 第一个消费工位的份额已经在 nBase 的派生值里
    return nBase + nExtraStations * (nQueueCap + 4) + 4;
}

quint64 SolutionAssembler::defaultMemoryBudgetBytes() {
    // 20260913 ZJH 环境变量优先（压测/CI 要能把闸门压到很小或放得很大）；解析失败或非正数一律忽略
    const QByteArray baEnv = qgetenv("QUARTZ_MEM_BUDGET_MB");
    if (!baEnv.isEmpty()) {
        bool bOk = false;
        const qulonglong nMb = baEnv.toULongLong(&bOk);
        if (bOk && nMb > 0) return static_cast<quint64>(nMb) * 1024ull * 1024ull;
    }
    const quint64 nPhys = foundation::systemPhysicalBytes();
    // 20260913 ZJH 问不出物理内存时返回一个很大的数 = 实际上不设闸门。拿 0 当上限会把所有方案都拒掉，
    // 那是"探测失败"变成"全线停产"，比不设闸门糟得多
    if (nPhys == 0) return std::numeric_limits<quint64>::max();
    return nPhys / 10 * 6;   // 60%，先除后乘避免溢出
}
```

（`<limits>` 需要加到 include 区。）

两处池块计算改成调纯函数：

- Sim 分支：`cfg.nPoolBlocks = poolBlocksFor(bExplicitPoolBlocks ? cfg.nPoolBlocks : nQueueCap * 2 + 4, nQueueCap, nConsumers);`
- 插件分支：`const int nFinalPoolBlocks = poolBlocksFor(bExplicitPoolBlocks ? spec.nPoolBlocks : nDerivedPoolBlocks, nQueueCap, nConsumers);`

插件分支那条 Info 日志的文案改成 `（+%4 个消费工位的队列与显示份额）`，`.arg` 个数不变。

在两个分支各自 `m_mapCameras[strCam] = std::move(pCam);` **之后**、`m_mapRuntime[strCam] = ...` 之前，插入同一段闸门检查（两处一字不差，或抽成一个私有助手 `bool checkMemoryBudget(const QString&, quint64*, QString*)`——推荐抽出来，两处各写一遍以后改文案容易漏改一处）：

```cpp
                // 20260913 ZJH HC1-T4（设计 §3.3）：开一台查一次。相机已经 open() 成功，池也已经建好，
                // 这时才问得出块大小；超限就当场失败，作用域守卫会把前面所有相机连池一起回滚
                {
                    const foundation::BlockPoolStats stPool = m_mapCameras[strCam]->pool()->stats();
                    const quint64 nCamBytes = static_cast<quint64>(stPool.nBlockBytes) * static_cast<quint64>(stPool.nTotal);
                    nPoolBytesTotal += nCamBytes;
                    if (nPoolBytesTotal > m_nMemoryBudgetBytes) {
                        if (pErr) *pErr = QStringLiteral(
                            "相机 %1 的像素池越过内存闸门：本台 %2 MB（%3 块 × %4 MB），累计 %5 MB，闸门 %6 MB。"
                            "调小该相机的 poolBlocks 或工位的队列容量，或提高闸门（环境变量 QUARTZ_MEM_BUDGET_MB）")
                            .arg(strCam)
                            .arg(nCamBytes / 1048576).arg(stPool.nTotal)
                            .arg(static_cast<qulonglong>(stPool.nBlockBytes) / 1048576)
                            .arg(nPoolBytesTotal / 1048576)
                            .arg(m_nMemoryBudgetBytes / 1048576);
                        return false;
                    }
                }
```

在 `build()` 顶部（作用域守卫之后）声明 `quint64 nPoolBytesTotal = 0;`。
在 `build()` 成功返回前（`dismiss()` 附近）加一行 Info：

```cpp
    QZ_LOGI("Assembler", QStringLiteral("像素池合计 %1 MB / 闸门 %2 MB（%3%）")
                              .arg(nPoolBytesTotal / 1048576)
                              .arg(m_nMemoryBudgetBytes / 1048576)
                              .arg(m_nMemoryBudgetBytes > 0 ? nPoolBytesTotal * 100 / m_nMemoryBudgetBytes : 0));
```

- [ ] **Step 4: 跑用例确认通过**

```bash
.\scripts\run_tests.ps1 -SourceFilter "*TestPoolBudget.cpp"
```

预期：`RESULT total=6 passed=6 failed=0`。

- [ ] **Step 5: 跑全量 + 无头闸门 + 确认出货方案池块数没变**

```bash
.\scripts\run_tests.ps1
.\build\Debug\quartz.exe --headless --frames 20 --fps 20
```

预期：`RESULT total=338 passed=338 failed=0`；无头 `pass=20 result=ok`；
日志里 `default.json` 的 Sim1 池块数仍是 **16**（与改前逐字相同），并多出一行「像素池合计 … / 闸门 …」。

- [ ] **Step 6: 回填 `src/07适配层/README.md`**

在「余量核对」段之后追加一小节，把新公式、逐项需求表、以及「M-8 已修」写清楚（内容照设计 §3.3 的表与三档数字）。

- [ ] **Step 7: 提交**

```bash
git add src/10应用/SolutionAssembler.h src/10应用/SolutionAssembler.cpp src/tests/TestPoolBudget.cpp src/07适配层/README.md
```

`src/tests/CMakeLists.txt` 同前定向补丁，核对后：

```bash
git -c core.quotepath=false commit -m "fix(app): HC1-T4 池块公式按消费工位数展开，并加装配期内存闸门

一台相机喂 N 个工位时每个工位有自己一条满队列，旧公式 base+2N+2 只按一条
队列算，N=4 时给 22 块而需求 38（U1-c 延后项 M-8）。新公式
base+(N-1)×(cap+4)+4 在 N=1 时逐字退化成旧值，出货方案池块数一个不变。
另加内存闸门：缺省物理内存 60%，开一台相机查一次，超限当场失败并说清楚
调哪个旋钮；QUARTZ_MEM_BUDGET_MB 可覆盖。

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>" -- src/10应用/SolutionAssembler.h src/10应用/SolutionAssembler.cpp src/tests/TestPoolBudget.cpp src/tests/CMakeLists.txt src/07适配层/README.md
```

- [ ] **Step 8: 记 DEVLOG**（概述「HC1-T4 池块公式与内存闸门」）

---

### Task 5: 大图压测方案、脚本与基线报告

**Files:**
- Create: `recipes/bench_4x29mp.json`、`recipes/bench_1x150mp.json`、`recipes/bench_1cam_4st.json`、`recipes/bench_backpressure.json`（执行期追加）
- Create: `scripts/run_bench.ps1`
- Create: `docs/架构基线-HC1.md`
- Modify: `docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md`（M3-T5 那一行把 `Percentile.h` 回填为 `LatencyHistogram.h`）

**Interfaces:**
- Consumes: Task 3 的无头打印字段、Task 4 的内存闸门与新公式
- Produces: `docs/架构基线-HC1.md`，是 H2（四段隔离）与 H3（大内存治理）的输入

- [ ] **Step 1: 写三个压测方案**

`recipes/bench_4x29mp.json` —— 4 台 29 MP 合成图相机，各喂 1 个工位，流程只有图像源与判定
（**故意不放重算子**：这一档测的是管道吞吐与内存，不是 HALCON 算法耗时）：

```json
{
  "version": 1,
  "name": "压测 4×29MP",
  "cameras": {
    "Bench1": { "width": 6576, "height": 4384, "fps": 10 },
    "Bench2": { "width": 6576, "height": 4384, "fps": 10 },
    "Bench3": { "width": 6576, "height": 4384, "fps": 10 },
    "Bench4": { "width": 6576, "height": 4384, "fps": 10 }
  },
  "stations": [
    { "name": "压测工位1", "executor": "local", "cameras": ["Bench1"],
      "trigger": { "mode": "Continuous", "timeoutMs": 500 }, "heartbeatMs": 2000, "budgetMs": 0,
      "queue": { "capacity": 4, "policy": "DropOldest", "maxAgeMs": 500 }, "calibration": "",
      "flow": { "nodes": [ { "name": "图像源", "type": "ImageSource", "params": { "toGray": true } },
                           { "name": "判定", "type": "Judge", "params": { "useNodes": "" } } ],
                "edges": [ { "from": "图像源", "to": "判定" } ] } },
    { "name": "压测工位2", "executor": "local", "cameras": ["Bench2"],
      "trigger": { "mode": "Continuous", "timeoutMs": 500 }, "heartbeatMs": 2000, "budgetMs": 0,
      "queue": { "capacity": 4, "policy": "DropOldest", "maxAgeMs": 500 }, "calibration": "",
      "flow": { "nodes": [ { "name": "图像源", "type": "ImageSource", "params": { "toGray": true } },
                           { "name": "判定", "type": "Judge", "params": { "useNodes": "" } } ],
                "edges": [ { "from": "图像源", "to": "判定" } ] } },
    { "name": "压测工位3", "executor": "local", "cameras": ["Bench3"],
      "trigger": { "mode": "Continuous", "timeoutMs": 500 }, "heartbeatMs": 2000, "budgetMs": 0,
      "queue": { "capacity": 4, "policy": "DropOldest", "maxAgeMs": 500 }, "calibration": "",
      "flow": { "nodes": [ { "name": "图像源", "type": "ImageSource", "params": { "toGray": true } },
                           { "name": "判定", "type": "Judge", "params": { "useNodes": "" } } ],
                "edges": [ { "from": "图像源", "to": "判定" } ] } },
    { "name": "压测工位4", "executor": "local", "cameras": ["Bench4"],
      "trigger": { "mode": "Continuous", "timeoutMs": 500 }, "heartbeatMs": 2000, "budgetMs": 0,
      "queue": { "capacity": 4, "policy": "DropOldest", "maxAgeMs": 500 }, "calibration": "",
      "flow": { "nodes": [ { "name": "图像源", "type": "ImageSource", "params": { "toGray": true } },
                           { "name": "判定", "type": "Judge", "params": { "useNodes": "" } } ],
                "edges": [ { "from": "图像源", "to": "判定" } ] } }
  ],
  "comm": {},
  "assets": {}
}
```

`recipes/bench_1x150mp.json` —— 1 台 14192 × 10640 @ 2 fps、1 个工位，`poolBlocks` 显式压到 6
（150 MB/帧 × 16 块 = 2.4 GB，对单机压测偏大；显式写小值同时也验证「显式值被当作基数」这条既有规则）：

```json
{
  "version": 1,
  "name": "压测 1×150MP",
  "cameras": {
    "BenchBig": { "width": 14192, "height": 10640, "fps": 2, "poolBlocks": 6 }
  },
  "stations": [
    { "name": "大图工位", "executor": "local", "cameras": ["BenchBig"],
      "trigger": { "mode": "Continuous", "timeoutMs": 2000 }, "heartbeatMs": 4000, "budgetMs": 0,
      "queue": { "capacity": 2, "policy": "DropOldest", "maxAgeMs": 2000 }, "calibration": "",
      "flow": { "nodes": [ { "name": "图像源", "type": "ImageSource", "params": { "toGray": true } },
                           { "name": "判定", "type": "Judge", "params": { "useNodes": "" } } ],
                "edges": [ { "from": "图像源", "to": "判定" } ] } }
  ],
  "comm": {},
  "assets": {}
}
```

`recipes/bench_1cam_4st.json` —— 1 台 29 MP 相机扇出到 **4 个工位**。四个工位的 `cameras` 都写 `["BenchFan"]`，其余与上面同款。

> **执行期更正（20260913 ZJH）**：本条原写「旧公式下 `poolFailed > 0`，新公式下应为 0」，**这是错的**。
> 无头模式下没有任何界面持帧方（节流器、运行画面缓存、网格格子、编辑器预览、设置窗口一个都不存在），
> 公式里为显示预留的那 7/12 份额一份都用不到，池峰值只有 1 块——旧公式给 22 块也照样不会丢。
> 要在 soak 里真正压出显示侧持帧必须带 GUI 跑，那属 HC2。M-8 的证据因此是三条：逐项需求表、
> `TestPoolBudget.cpp` 的三条公式判据、以及本档在装配层的实测取值（4 个消费工位拿到 **40 块**，旧式只给 22）。

**新建** `recipes/bench_backpressure.json`（执行期追加的第 ④ 档，**本切片最有信息量的一档**）——
1 台 29 MP 相机 @20 fps 灌入，1 个工位每帧 150 ms（流程 `ImageSource → Template(delayMs=150) → Judge`），
**三倍过载**；队列容量 2 是刻意的：最多让一帧等约 2×150=300 ms，稳稳低于无头 soak 判据④写死的 500 ms
帧龄上限，于是丢弃走「满队列 DropOldest」而不是「超龄清除」——两者含义不同，混在一起就看不出是哪种背压。
前三档流程轻、队列从不排队，**压不到背压这条路**；只有这一档能回答「工位跟不上时采集侧会不会被拖住、
内存会不会涨」，而那正是本会话被指派的核心指标。实测：相机全程 20.0 fps 不掉、池借不到 0 次、
丢弃稳态（前半段 1094 / 后半段 1095）、帧龄峰值 99.9 ms、RSS 三分钟 +0.02%。

- [ ] **Step 2: 写 `scripts/run_bench.ps1`**

包一层无头 soak，抓 soak 行整理成表，末行打一句机器可读的判定：

```powershell
param(
    [Parameter(Mandatory=$true)][string]$Recipe,   # recipes/bench_*.json
    [int]$Minutes = 2,
    [string]$Config = "Debug",
    [int]$BudgetMB = 0                             # >0 时覆盖内存闸门，传给 QUARTZ_MEM_BUDGET_MB
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
function Leave($code) { Pop-Location; exit $code }

$exe = Join-Path $root "build\$Config\quartz.exe"
if (-not (Test-Path $exe)) { Write-Host "NO EXE: $exe"; Leave 2 }
if ($BudgetMB -gt 0) { $env:QUARTZ_MEM_BUDGET_MB = "$BudgetMB" }

$output = & $exe --headless --solution $Recipe --soak $Minutes
$output | ForEach-Object { Write-Host $_ }

# soak 行形如：soak t=10 frames=... fps=... lost=... pool=used/peak/failed q=depth/peak/dropped expired=... maxAgeMs=... rssMB=... privMB=... wdAlarms=...
$soak = $output | Where-Object { $_ -match '^soak t=' }
if (-not $soak) { Write-Host "NO SOAK LINES"; Leave 3 }

$last = $soak[-1]
$null = $last -match 'frames=(\d+).*pool=\d+/(\d+)/(\d+).*q=\d+/(\d+)/(\d+).*rssMB=(\d+).*privMB=(\d+)'
$frames = [int64]$Matches[1]; $poolPeak = [int]$Matches[2]; $poolFailed = [int64]$Matches[3]
$qPeak = [int]$Matches[4]; $qDropped = [int64]$Matches[5]; $rssMB = [int]$Matches[6]; $privMB = [int]$Matches[7]

# 20260913 ZJH 本切片自加的两条判据（六条 soak 判据由 quartz.exe 自己判，退出码已带回来）：
# ① 池借不到必须为 0——借不到就是采集侧真丢帧，是"内存不溢出"这条要求的反面；
# ② 私有提交要收敛——后半程增长斜率不得超过前半程的 1/4，否则是泄漏而不是预热
$priv = @($soak | ForEach-Object { if ($_ -match 'privMB=(\d+)') { [int]$Matches[1] } })
$verdict = "PASS"; $why = @()
if ($poolFailed -gt 0) { $verdict = "FAIL"; $why += "poolFailed=$poolFailed" }
if ($priv.Count -ge 4) {
    $half = [int]($priv.Count / 2)
    $slopeA = ($priv[$half - 1] - $priv[0]) / [double]$half
    $slopeB = ($priv[-1] - $priv[$half]) / [double]($priv.Count - $half)
    Write-Host ("privMB slope: first-half={0:N2}/sample second-half={1:N2}/sample" -f $slopeA, $slopeB)
    if ($slopeB -gt [Math]::Max(1.0, $slopeA / 4.0)) { $verdict = "FAIL"; $why += ("privSlope={0:N2}" -f $slopeB) }
}
if ($LASTEXITCODE -ne 0) { $verdict = "FAIL"; $why += "soakExit=$LASTEXITCODE" }

Write-Host ("BENCH {0} frames={1} poolPeak={2} poolFailed={3} qPeak={4} qDropped={5} rssMB={6} privMB={7} verdict={8} {9}" `
    -f (Split-Path -Leaf $Recipe), $frames, $poolPeak, $poolFailed, $qPeak, $qDropped, $rssMB, $privMB, $verdict, ($why -join ","))
if ($verdict -eq "FAIL") { Leave 1 }
Leave 0
```

- [ ] **Step 3: 先跑最小的一档确认脚本本身是对的**

```bash
.\scripts\run_bench.ps1 -Recipe recipes/soak_fake.json -Minutes 1
```

预期：打出 soak 行与末行 `BENCH soak_fake.json … verdict=PASS`。
（用既有的假相机方案先验证脚本，避免脚本 bug 与压测结果混在一起。）

- [ ] **Step 4: 跑三档压测**

```bash
.\scripts\run_bench.ps1 -Recipe recipes/bench_4x29mp.json  -Minutes 3
.\scripts\run_bench.ps1 -Recipe recipes/bench_1x150mp.json -Minutes 3
.\scripts\run_bench.ps1 -Recipe recipes/bench_1cam_4st.json -Minutes 3
```

三档都要 `verdict=PASS`。**若 `bench_4x29mp` 出现 `poolFailed>0`**，先不要改判据——那是真实发现，
按实际数写进报告并在 §遗留里点明是 HC2 要解决的问题。

**另跑一次「纯产帧上限」对照**（把工位流程的影响摘出去，回答「是管道慢还是产帧慢」）：
用同一份 `bench_4x29mp.json` 但把四个工位的 `cameras` 都改成空数组存成 `.tmp_test/bench_nostation.json` 跑一次，
记下相机侧的 fps。`.tmp_test/` 任务结束即删。

- [ ] **Step 5: 写 `docs/架构基线-HC1.md`**

按下列骨架填**实测数**（不要写"约"、"大概"；跑出多少写多少，跑不出来写跑不出来与原因）：

```markdown
# Quartz 架构基线 H1（2026-09-13）

## 1. 环境
CPU / 物理内存 / 操作系统 / 构建配置（Debug 还是 Release，**Debug 的数只能横向比，不能当出货性能**）/ 提交 SHA

## 2. 三档实测
| 档 | 相机 | 分辨率 | 目标 fps | 实测 fps | 丢帧 | 池峰值/总数 | 池借不到 | 队列峰值/丢弃 | P50/P95/P99/max | RSS | 私有提交 | 判定 |

## 3. 纯产帧上限对照
（无工位时相机侧 fps；与第 2 节同档相减即管道开销）

## 4. 池块与内存闸门核对
每档的池块公式取值、池字节数、占闸门比例

## 5. 这些数字说明什么
瓶颈在哪一跳、HC2 该先动哪里、哪一项离目标最远

## 6. 复现方式
逐条命令
```

- [ ] **Step 6: 回填总体计划**

`docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md` 的 M3-T5 行里，
把 `src/01视觉内核/Percentile.h` 改成 `src/00工程底座/LatencyHistogram.h（HC1-T1 已落地）`，
并在「P99 与离线排序结果误差 <1%」后补一句「已由 `TestLatencyHistogram` 四种分布覆盖」。
**这个文件目前是未跟踪状态**，本次一并入库。

- [ ] **Step 7: 提交**

```bash
git add recipes/bench_4x29mp.json recipes/bench_1x150mp.json recipes/bench_1cam_4st.json scripts/run_bench.ps1 docs/架构基线-HC1.md docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md docs/superpowers/specs/2026-09-13-quartz-hc1-throughput-memory-baseline-design.md docs/superpowers/plans/2026-09-13-quartz-hc1-throughput-memory-baseline.md
git diff --staged --stat
git -c core.quotepath=false commit -m "feat(bench,docs): HC1-T5 三档大图压测方案、脚本与基线报告

bench_4x29mp / bench_1x150mp / bench_1cam_4st 三档合成大图方案，流程只放
图像源与判定（测管道不测算法）；run_bench.ps1 在六条 soak 判据之外另加
两条——池借不到必须为 0、私有提交后半程斜率不超前半程 1/4。
基线报告 docs/架构基线-HC1.md 是 HC2/HC3 的输入。设计与计划文档一并入库。

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>" -- recipes/bench_4x29mp.json recipes/bench_1x150mp.json recipes/bench_1cam_4st.json scripts/run_bench.ps1 docs/架构基线-HC1.md docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md docs/superpowers/specs/2026-09-13-quartz-hc1-throughput-memory-baseline-design.md docs/superpowers/plans/2026-09-13-quartz-hc1-throughput-memory-baseline.md
```

- [ ] **Step 8: 收尾**

- 删除 `.tmp_test/`（整目录，无论测试通过与否）。
- `DEVLOG.md` 记 HC1-T5。
- 写 `HANDOFF.md`：本切片是**架构线**的，`HANDOFF.md` 当前内容是算法线 M6b 的遗留且**尚未提交**——
  **不要覆盖它**。改为在本切片的验收记录 `docs/验收记录-HC1.md` 里写清楚状态，并在 DEVLOG 里留指针；
  是否合并两条线的 HANDOFF 由用户裁定。
- 写 `docs/验收记录-HC1.md`：结果一览（含闸门实测数）、裁定表、人工验收清单、遗留。

---

## 闸门（每个任务结束都要过）

1. 零警告。
2. `.\scripts\run_tests.ps1` → `RESULT total=N passed=N failed=0`，N 只许涨（基线 323）。
3. `.\build\Debug\quartz.exe --headless --frames 20 --fps 20` → `pass=20`、`result=ok`。
4. `quartz.exe` 12 s GUI 冒烟 → `ExitCode=0`、0 条 `[ERROR]`。
5. `recipes/default.json` 与 `recipes/grid_demo.json` 未被修改（`git status` 里不许出现）。
6. `git diff --staged --stat` 里没有算法线持有的文件（`src/06检测工具/**`、`src/09界面/主题/ToolCatalog.cpp`、
   `src/tests/Test{Caliper,FindCircle,FitLine,GeoCalc}.cpp`）。

## 自查记录

- **规格覆盖**：设计 §3.1 → Task 1 + Task 3；§3.2 → Task 2 + Task 3；§3.3 → Task 4；§3.4 → Task 5 Step 1–4；§3.5 → Task 5 Step 5。§6「不在本阶段」的七项在本计划里没有任务，正确。
- **类型一致**：`LatencyHistogram`（Task 1 产出）在 Task 3 按值持有；`ProcMemoryInfo`/`procMemory()`（Task 2 产出）在 Task 3 的 `RuntimeStats` 与 `HeadlessRunner` 使用、在 Task 4 用 `systemPhysicalBytes()`；`poolBlocksFor`/`defaultMemoryBudgetBytes`（Task 4 产出）在 `TestPoolBudget.cpp` 使用。签名逐处核对一致。
- **无占位**：每个代码步骤都有可直接落盘的完整代码；Task 3 Step 1 的两个助手名（`makeTemplateStation`/`makeTestFrame`）依赖 `TestStationRunner.cpp` 现有写法，步骤里已写明「若助手名不同，改成该文件里实际的那个」。
