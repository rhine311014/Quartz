# H2 SPC 控制图与工序能力 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让操作员在零件变成 NG 之前看见漂移——每个检查项一张 I-MR 控制图加一行能力指标，异常点当场标红并说明命中了哪条规则。

**Architecture:** 三层，与 H1 同一分法。`SpcMath` 是纯函数（限线、能力指标、八条判异规则），无 Qt 部件、无 HALCON，单元用例可用精确期望值逐个钉住；`SpcStore` 是主线程上的 QObject，接 `SignalBridge::recordReady`（**不是** `DisplayThrottle::flushed`，后者会丢件），维护每个检查项的环形缓冲与冻结的基线限线；`SpcChart` / `SpcPanel` 是 `QPainter` 自绘控件，按 100 ms 从 store **拉**数据重画。

**Tech Stack:** C++20 / MSVC（VS 2026）/ CMake ≥ 3.25 / Qt 6.10.1（Core、Gui、Widgets）/ doctest。不引第三方图表库。

**Spec:** `docs/superpowers/specs/2026-09-13-quartz-h2-spc-charts-design.md`

## Global Constraints

- 编译器 Visual Studio 2026（MSVC x64），生成器 `Visual Studio 18 2026`；C++20；CMake ≥ 3.25，preset schema v6。
- Qt 6.10.1 msvc2022_64 `E:/DevelopmentTools/QT/6.10.1/msvc2022_64`；本工作包不新增 Qt 模块。
- 每个 target 都必须带 `HC_LARGE_IMAGES`、`NOMINMAX`、`WIN32_LEAN_AND_MEAN`（由既有 CMake 统一加，新增文件不需要额外处理）。
- 源文件在 `CMakeLists.txt` 显式列举，不用 GLOB。
- 测试通过判据是脚本末行 `RESULT total=N passed=N failed=0` 的**条数**，不是退出码；用例只增不减；**零警告**。
- 闸门：全量用例、无头 `recipes/default.json --frames 20 --fps 20` → `pass=20`、`quartz.exe` 12 s GUI 冒烟 `ExitCode=0` 且 0 条 `[ERROR]`；`recipes/default.json` 与 `recipes/grid_demo.json` **不许改**。
- 界面先中文（`QStringLiteral` 硬编中文，M8 国际化再统一迁 `tr()`）；变量 camelCase、成员 `m_` + 类型前缀；注释以 `20260913 ZJH` 开头。
- 一次性验证脚本放**本会话独占的 scratchpad**，不要用项目内共享的 `.tmp_test/`（会被并行会话整目录删掉）。
- 跑测试用 `.\scripts\run_tests.ps1 -SourceFilter "*TestXxx.cpp"`；doctest 的 `-tc` 拿中文用例名匹配在本机控制台代码页下永远匹配不到。
- 「先判长度再按下标取值」一律用 `REQUIRE` 不用 `CHECK`——Debug 版 Qt 容器越界断言在 Windows 上是模态对话框，进程会静默挂死十几分钟，从外面看与死循环一样。

---

## 文件结构

| 文件 | 职责 |
|---|---|
| `src/09界面/统计/SpcMath.h` / `.cpp` | 纯函数：`SpcLimits`、`SpcCapability`、`computeLimits`、`computeCapability`、`evaluateRules`、`spcRuleName`。无 Qt 部件、无 HALCON |
| `src/09界面/统计/SpcStore.h` / `.cpp` | `SpcKey`、`SpcPoint`、`SpcSeries`、`SpcStore`（QObject）。接记录、环形缓冲、基线冻结、判异跳变信号 |
| `src/09界面/统计/SpcChart.h` / `.cpp` | 单张图（I 图或 MR 图）的自绘控件 |
| `src/09界面/统计/SpcPanel.h` / `.cpp` | 检查项下拉 + I 图 + MR 图 + 能力数字条 + 重算基线/弹出 |
| `src/tests/TestSpcMath.cpp` | 纯函数用例，全部精确期望值 |
| `src/tests/TestSpcStore.cpp` | 合成记录序列用例 |
| 修改 `src/09界面/CMakeLists.txt` | 列新文件 + 加 `统计` include 目录 |
| 修改 `src/tests/CMakeLists.txt` | 列两个新用例文件 |
| 修改 `src/09界面/运行画面/RunWindow.h` / `.cpp` | 右栏第四页签、store 接线、判异提示 |
| 修改 `src/09界面/运行画面/TopBar.h` / `.cpp` | 判异提示位 |

---

### Task 1: SpcMath —— I-MR 限线

**Files:**
- Create: `src/09界面/统计/SpcMath.h`, `src/09界面/统计/SpcMath.cpp`
- Create: `src/tests/TestSpcMath.cpp`
- Modify: `src/09界面/CMakeLists.txt`（源文件列表末尾 + `target_include_directories` 追加 `统计`）
- Modify: `src/tests/CMakeLists.txt`（源文件列表里 `TestTileGrid.cpp` 之后）

**Interfaces:**
- Consumes: 无
- Produces:
  - `struct quartz::ui::SpcLimits { bool bValid; double dCenter, dMrBar, dSigmaWithin, dUclI, dLclI, dUclMr; int nPoints; }`
  - `SpcLimits quartz::ui::computeLimits(const QVector<double>& vecValues)`
  - `constexpr double quartz::ui::kD2 = 1.128; kA2I = 2.660; kD4 = 3.267;`

- [ ] **Step 1: 写失败用例**

新建 `src/tests/TestSpcMath.cpp`：

```cpp
// 20260913 ZJH H2 P1：SPC 纯函数。全部用**手算的精确期望值**——SPC 的每个常数都有出处
// （d₂=1.128、I 图 3/d₂=2.660、MR 图 D₄=3.267），用"自洽往返"式的判据照不出常数写错。
// 基准序列刻意选成算出来是整数的那种：X̄=10.0、整体 s=0.2 恰好，便于手工复核。
#include <doctest/doctest.h>
#include "SpcMath.h"
#include <QVector>

using namespace quartz::ui;

namespace {
// 20260913 ZJH 基准序列：8 点，X̄ = 80.0/8 = 10.0；
// MR = 0.2 0.4 0.3 0.2 0.4 0.6 0.3（7 个），ΣMR = 2.4，MR̄ = 2.4/7 = 0.342857142857…
QVector<double> baseSeries() {
    return {10.0, 10.2, 9.8, 10.1, 9.9, 10.3, 9.7, 10.0};
}
}   // namespace

TEST_CASE("SpcMath: I-MR 限线与常数") {
    const SpcLimits lim = computeLimits(baseSeries());
    REQUIRE(lim.bValid);
    CHECK(lim.nPoints == 8);
    CHECK(lim.dCenter == doctest::Approx(10.0));
    CHECK(lim.dMrBar == doctest::Approx(2.4 / 7.0));
    // 20260913 ZJH σ̂ = MR̄/d₂，d₂ = 1.128（n=2 的标准常数）
    CHECK(lim.dSigmaWithin == doctest::Approx((2.4 / 7.0) / 1.128));
    // 20260913 ZJH **常数判据**：2.660 = 3/1.128。这两行在有人把 2.660 写成 2.66 以外的值、
    // 或误用 X-bar/R 的 A₂ 常数时必然失败
    CHECK(lim.dUclI == doctest::Approx(10.0 + 2.660 * (2.4 / 7.0)));
    CHECK(lim.dLclI == doctest::Approx(10.0 - 2.660 * (2.4 / 7.0)));
    CHECK(lim.dUclI == doctest::Approx(10.912));    // 手算值，与上一行互为独立复核
    CHECK(lim.dLclI == doctest::Approx(9.088));
    // 20260913 ZJH MR 图：UCL = D₄·MR̄ = 3.267·MR̄；LCL 在 n=2 时 D₃=0，恒为 0（结构里不单独存）
    CHECK(lim.dUclMr == doctest::Approx(3.267 * (2.4 / 7.0)));
}

TEST_CASE("SpcMath: 点数不足与全同值") {
    // 20260913 ZJH 少于 2 点连一个移动极差都算不出来 → 无效
    CHECK_FALSE(computeLimits(QVector<double>{}).bValid);
    CHECK_FALSE(computeLimits(QVector<double>{5.0}).bValid);
    // 20260913 ZJH 全部点取值相同：MR̄ = 0 → σ̂ = 0，限线退化成一条线。
    // 这种情况**不是错误**（量的是同一个恒定值），但能力指标会除零，故单独标出来：
    // bValid 为真、dSigmaWithin 为 0，由 computeCapability 决定不出 Cp/Cpk
    const SpcLimits lim = computeLimits(QVector<double>{7.0, 7.0, 7.0, 7.0});
    REQUIRE(lim.bValid);
    CHECK(lim.dCenter == doctest::Approx(7.0));
    CHECK(lim.dSigmaWithin == doctest::Approx(0.0));
    CHECK(lim.dUclI == doctest::Approx(7.0));
    CHECK(lim.dLclI == doctest::Approx(7.0));
}
```

- [ ] **Step 2: 跑用例确认失败**

Run: `.\scripts\run_tests.ps1 -SourceFilter "*TestSpcMath.cpp"`
Expected: 编译失败，找不到 `SpcMath.h`

- [ ] **Step 3: 写实现**

新建 `src/09界面/统计/SpcMath.h`：

```cpp
#pragma once
// 20260913 ZJH H2 P1：SPC 的**纯算术**层（设计 §7）。这里没有 Qt 部件、没有 HALCON、没有任何状态，
// 于是每一条公式都能在单元用例里用手算值钉住——SPC 里最容易错的恰恰是常数与口径，
// 而这两样都照不出"自洽往返"式的判据（算错的常数往返依然自洽）。
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260913 ZJH n=2 的标准 SPC 常数（设计 §7 的常数表）。写成具名常量而不是散落的字面量：
// 评审只要核对这三行就够，不必在实现里逐处找
constexpr double kSpcD2 = 1.128;     // 移动极差 → σ 的换算：σ̂ = MR̄/d₂
constexpr double kSpcA2I = 2.660;    // I 图限线系数 = 3/d₂
constexpr double kSpcD4 = 3.267;     // MR 图 UCL 系数（n=2 时 D₃=0，LCL 恒为 0）

// 20260913 ZJH 一条 I-MR 图的中心线与限线。bValid 为假表示点数不足，界面据此显示「基线中 N/M」
struct SpcLimits {
    bool   bValid = false;
    double dCenter = 0.0;        // X̄
    double dMrBar = 0.0;         // MR̄
    double dSigmaWithin = 0.0;   // σ̂ = MR̄/d₂；全同值时为 0（合法，不是错误）
    double dUclI = 0.0;
    double dLclI = 0.0;
    double dUclMr = 0.0;         // MR 图 LCL 恒为 0，不单独存
    int    nPoints = 0;          // 参与计算的单值点数
};

// 20260913 ZJH 从一段单值序列算 I-MR 限线。少于 2 点返回 bValid=false（一个移动极差都算不出来）
SpcLimits computeLimits(const QVector<double>& vecValues);

}
```

新建 `src/09界面/统计/SpcMath.cpp`：

```cpp
// 20260913 ZJH H2 P1：SPC 纯算术的实现。见 SpcMath.h 头注说明这一层为什么要单独存在。
#include "SpcMath.h"
#include <cmath>

namespace quartz::ui {

SpcLimits computeLimits(const QVector<double>& vecValues) {
    SpcLimits out;
    const int nCount = static_cast<int>(vecValues.size());
    if (nCount < 2) return out;      // 20260913 ZJH 少于 2 点没有移动极差，限线无从谈起

    double dSum = 0.0;
    for (double dV : vecValues) dSum += dV;
    out.dCenter = dSum / nCount;

    // 20260913 ZJH 移动极差：相邻两点差的绝对值，共 nCount-1 个
    double dMrSum = 0.0;
    for (int i = 1; i < nCount; ++i) dMrSum += std::fabs(vecValues[i] - vecValues[i - 1]);
    out.dMrBar = dMrSum / (nCount - 1);

    out.dSigmaWithin = out.dMrBar / kSpcD2;
    // 20260913 ZJH 用 kSpcA2I·MR̄ 而不是 3·σ̂：两者数学上等价（2.660 = 3/1.128），
    // 但前者与教科书和现场表格的写法一致，评审对得上
    out.dUclI = out.dCenter + kSpcA2I * out.dMrBar;
    out.dLclI = out.dCenter - kSpcA2I * out.dMrBar;
    out.dUclMr = kSpcD4 * out.dMrBar;
    out.nPoints = nCount;
    out.bValid = true;
    return out;
}

}
```

修改 `src/09界面/CMakeLists.txt`，在源文件列表末尾 `图像视图/ImageViewPorts.cpp` 之后加：

```cmake
    # 20260913 ZJH H2 P1：SPC 控制图（设计 docs/superpowers/specs/2026-09-13-quartz-h2-spc-charts-design.md）。
    # SpcMath 是纯算术（无 Qt 部件、无 HALCON），单元用例用手算值逐条钉住常数与口径
    统计/SpcMath.h
    统计/SpcMath.cpp
```

同文件把 `target_include_directories(quartz_ui PUBLIC ...)` 那一行末尾追加 `${CMAKE_CURRENT_SOURCE_DIR}/统计`。

修改 `src/tests/CMakeLists.txt`，在 `TestTileGrid.cpp` 之后加：

```cmake
    # 20260913 ZJH H2 P1：SPC 纯函数。全部精确期望值——SPC 的常数（d₂/A₂/D₄）写错时
    # "自洽往返"式的判据照不出来，只有手算值能照出
    TestSpcMath.cpp
```

- [ ] **Step 4: 跑用例确认通过**

Run: `.\scripts\run_tests.ps1 -SourceFilter "*TestSpcMath.cpp"`
Expected: `RESULT total=2 passed=2 failed=0`

- [ ] **Step 5: 提交**

```bash
git add src/09界面/统计/SpcMath.h src/09界面/统计/SpcMath.cpp src/tests/TestSpcMath.cpp src/09界面/CMakeLists.txt src/tests/CMakeLists.txt
git commit -m "feat(ui): H2 SpcMath I-MR 限线，常数由手算用例钉住"
```

---

### Task 2: SpcMath —— 工序能力指标

**Files:**
- Modify: `src/09界面/统计/SpcMath.h`（追加 `SpcCapability` 与 `computeCapability`）
- Modify: `src/09界面/统计/SpcMath.cpp`
- Modify: `src/tests/TestSpcMath.cpp`（追加两个 TEST_CASE）

**Interfaces:**
- Consumes: Task 1 的 `SpcLimits`、`computeLimits`
- Produces:
  - `struct quartz::ui::SpcCapability { bool bHasCp, bHasCpk, bHasPp, bHasPpk, bOneSided; double dCp, dCpk, dPp, dPpk, dMean, dSigmaOverall; }`
  - `SpcCapability quartz::ui::computeCapability(const QVector<double>& vecValues, const SpcLimits& limits, double dLsl, double dUsl)`
  - `bool quartz::ui::specUnlimited(double d)`

- [ ] **Step 1: 写失败用例**

在 `src/tests/TestSpcMath.cpp` 末尾追加：

```cpp
TEST_CASE("SpcMath: 能力指标 Cp/Cpk 用组内 σ、Pp/Ppk 用整体 s") {
    const QVector<double> vec = baseSeries();
    const SpcLimits lim = computeLimits(vec);
    REQUIRE(lim.bValid);
    // 20260913 ZJH 规格 9.0 ~ 11.0，正好以 X̄=10.0 居中
    const SpcCapability cap = computeCapability(vec, lim, 9.0, 11.0);

    CHECK(cap.dMean == doctest::Approx(10.0));
    // 20260913 ZJH 整体样本标准差（n−1 分母）：偏差平方和 = 0.28，/7 = 0.04，开方 = 0.2 **恰好**
    CHECK(cap.dSigmaOverall == doctest::Approx(0.2));

    const double dSigmaW = (2.4 / 7.0) / 1.128;
    REQUIRE(cap.bHasCp);
    CHECK(cap.dCp == doctest::Approx(2.0 / (6.0 * dSigmaW)));
    REQUIRE(cap.bHasCpk);
    CHECK(cap.dCpk == doctest::Approx(1.0 / (3.0 * dSigmaW)));   // 居中时 Cpu = Cpl = Cpk
    // 20260913 ZJH **这两行是 D-7 的判据**：Pp/Ppk 必须用整体 s（0.2）而不是组内 σ̂（≈0.304）。
    // 两者混用时下面两条会算出与 Cp/Cpk 相同的值而失败
    REQUIRE(cap.bHasPp);
    CHECK(cap.dPp == doctest::Approx(2.0 / (6.0 * 0.2)));        // = 1.6667
    REQUIRE(cap.bHasPpk);
    CHECK(cap.dPpk == doctest::Approx(1.0 / (3.0 * 0.2)));       // = 1.6667
    CHECK_FALSE(cap.bOneSided);
}

TEST_CASE("SpcMath: 单边规格、无规格、σ=0 三种边界") {
    const QVector<double> vec = baseSeries();
    const SpcLimits lim = computeLimits(vec);
    const double dSigmaW = (2.4 / 7.0) / 1.128;

    // 20260913 ZJH 只有上限（下限是哨兵 -1e9 = 不限）：Cp 无定义，Cpk 取单边 Cpu
    const SpcCapability capUpper = computeCapability(vec, lim, -1e9, 11.0);
    CHECK_FALSE(capUpper.bHasCp);
    REQUIRE(capUpper.bHasCpk);
    CHECK(capUpper.bOneSided);
    CHECK(capUpper.dCpk == doctest::Approx(1.0 / (3.0 * dSigmaW)));

    // 20260913 ZJH 只有下限：对称地取 Cpl
    const SpcCapability capLower = computeCapability(vec, lim, 9.0, 1e9);
    CHECK_FALSE(capLower.bHasCp);
    REQUIRE(capLower.bHasCpk);
    CHECK(capLower.bOneSided);
    CHECK(capLower.dCpk == doctest::Approx(1.0 / (3.0 * dSigmaW)));

    // 20260913 ZJH 两侧都不限：一个能力指标都出不来（而不是给 0 或无穷大）
    const SpcCapability capNone = computeCapability(vec, lim, -1e9, 1e9);
    CHECK_FALSE(capNone.bHasCp);
    CHECK_FALSE(capNone.bHasCpk);
    CHECK_FALSE(capNone.bHasPp);
    CHECK_FALSE(capNone.bHasPpk);

    // 20260913 ZJH σ=0（全同值）：**不显示**而不是给无穷大（设计 §9）
    const QVector<double> vecFlat{7.0, 7.0, 7.0, 7.0};
    const SpcCapability capFlat = computeCapability(vecFlat, computeLimits(vecFlat), 6.0, 8.0);
    CHECK_FALSE(capFlat.bHasCp);
    CHECK_FALSE(capFlat.bHasCpk);
    CHECK_FALSE(capFlat.bHasPp);
    CHECK_FALSE(capFlat.bHasPpk);
}
```

- [ ] **Step 2: 跑用例确认失败**

Run: `.\scripts\run_tests.ps1 -SourceFilter "*TestSpcMath.cpp"`
Expected: 编译失败，`computeCapability` 未声明

- [ ] **Step 3: 写实现**

在 `src/09界面/统计/SpcMath.h` 的 `computeLimits` 声明之后追加：

```cpp
// 20260913 ZJH 规格限的「不限」哨兵，与 abi::CheckItem 同一口径（±1e9）。
// 不复用 CheckItem::unlimited 是为了让本文件保持零依赖（它在 abi 里，拖进来会把 abi 的头文件链带进纯算术层）
bool specUnlimited(double d);

// 20260913 ZJH 工序能力（设计 D-7）：Cp/Cpk 用**组内** σ̂（MR̄/d₂，回答"过程稳定时能力如何"），
// Pp/Ppk 用**整体**样本标准差 s（回答"这批实际做出来如何"）。两者差得远本身就是过程不稳的信号，
// 所以要摆在一起给，而不是二选一。
// 每个指标各带一个 bHasXxx：σ=0、规格单边或两侧都不限时**不显示**，而不是给 0 或无穷大
struct SpcCapability {
    bool   bHasCp = false;   double dCp = 0.0;
    bool   bHasCpk = false;  double dCpk = 0.0;
    bool   bHasPp = false;   double dPp = 0.0;
    bool   bHasPpk = false;  double dPpk = 0.0;
    bool   bOneSided = false;          // 只有一侧规格限，Cpk/Ppk 是单边值
    double dMean = 0.0;
    double dSigmaOverall = 0.0;        // 样本标准差，n−1 分母
};

SpcCapability computeCapability(const QVector<double>& vecValues, const SpcLimits& limits,
                                double dLsl, double dUsl);
```

在 `src/09界面/统计/SpcMath.cpp` 末尾（`}` 之前）追加：

```cpp
bool specUnlimited(double d) { return d <= -1e9 || d >= 1e9; }

SpcCapability computeCapability(const QVector<double>& vecValues, const SpcLimits& limits,
                                double dLsl, double dUsl) {
    SpcCapability out;
    const int nCount = static_cast<int>(vecValues.size());
    if (nCount < 2 || !limits.bValid) return out;

    out.dMean = limits.dCenter;
    // 20260913 ZJH 整体样本标准差，n−1 分母（样本而非总体：我们看到的是过程的一个样本）
    double dSumSq = 0.0;
    for (double dV : vecValues) {
        const double dDelta = dV - out.dMean;
        dSumSq += dDelta * dDelta;
    }
    out.dSigmaOverall = std::sqrt(dSumSq / (nCount - 1));

    const bool bHasLsl = !specUnlimited(dLsl);
    const bool bHasUsl = !specUnlimited(dUsl);
    if (!bHasLsl && !bHasUsl) return out;          // 20260913 ZJH 没有规格就没有"能力"可言
    out.bOneSided = !(bHasLsl && bHasUsl);

    // 20260913 ZJH σ 为 0 时所有指标都要除零——不显示（设计 §9）。两个 σ 各判各的：
    // 组内为 0 而整体不为 0 是可能的（数据被排过序），那时 Pp/Ppk 仍然有意义
    const double dSw = limits.dSigmaWithin;
    const double dSo = out.dSigmaOverall;

    auto fill = [&](double dSigma, bool& bHasC, double& dC, bool& bHasK, double& dK) {
        if (dSigma <= 0.0) return;
        if (bHasLsl && bHasUsl) { bHasC = true; dC = (dUsl - dLsl) / (6.0 * dSigma); }
        // 20260913 ZJH 单边时 Cpk 就是存在的那一侧；两侧都有时取较小者（离哪边近就受哪边限制）
        double dK1 = 0.0;
        bool bAny = false;
        if (bHasUsl) { dK1 = (dUsl - out.dMean) / (3.0 * dSigma); bAny = true; }
        if (bHasLsl) {
            const double dLow = (out.dMean - dLsl) / (3.0 * dSigma);
            dK1 = bAny ? std::min(dK1, dLow) : dLow;
            bAny = true;
        }
        if (bAny) { bHasK = true; dK = dK1; }
    };
    fill(dSw, out.bHasCp, out.dCp, out.bHasCpk, out.dCpk);
    fill(dSo, out.bHasPp, out.dPp, out.bHasPpk, out.dPpk);
    return out;
}
```

并在 `SpcMath.cpp` 顶部的 `#include <cmath>` 之后追加 `#include <algorithm>`（`std::min`）。

- [ ] **Step 4: 跑用例确认通过**

Run: `.\scripts\run_tests.ps1 -SourceFilter "*TestSpcMath.cpp"`
Expected: `RESULT total=4 passed=4 failed=0`

- [ ] **Step 5: 提交**

```bash
git add src/09界面/统计/SpcMath.h src/09界面/统计/SpcMath.cpp src/tests/TestSpcMath.cpp
git commit -m "feat(ui): H2 工序能力指标——Cpk 用组内 σ、Ppk 用整体 s，两组都出"
```

---

### Task 3: SpcMath —— 八条判异规则

**Files:**
- Modify: `src/09界面/统计/SpcMath.h`、`.cpp`
- Modify: `src/tests/TestSpcMath.cpp`

**Interfaces:**
- Consumes: Task 1 的 `SpcLimits`
- Produces:
  - `enum class quartz::ui::SpcRule { R1Beyond3Sigma = 1, R2NineSameSide, R3SixTrend, R4FourteenAlternating, R5TwoOfThree, R6FourOfFive, R7FifteenInC, R8EightOutC }`
  - `constexpr quint32 quartz::ui::kSpcDefaultRuleMask`
  - `quint32 quartz::ui::spcRuleBit(SpcRule)`
  - `QVector<SpcRule> quartz::ui::evaluateRules(const QVector<double>& vecRecent, const SpcLimits& limits, quint32 nEnabledMask)`
  - `QString quartz::ui::spcRuleName(SpcRule)`

- [ ] **Step 1: 写失败用例**

在 `src/tests/TestSpcMath.cpp` 末尾追加：

```cpp
namespace {
// 20260913 ZJH 造一条限线固定的"标尺"：中心 0、σ̂ = 1，于是点的数值直接就是它偏离中心几个 σ，
// 用例里一眼看得出每个点落在哪个区带。computeLimits 是从数据反推限线的，这里要的是反过来——
// 先钉死限线再喂点，才能精确构造"恰好命中/差一点不命中"的序列
SpcLimits rulerLimits() {
    SpcLimits lim;
    lim.bValid = true;
    lim.dCenter = 0.0;
    lim.dSigmaWithin = 1.0;
    lim.dMrBar = 1.128;            // 使 σ̂ = MR̄/d₂ = 1.0 自洽
    lim.dUclI = 3.0;
    lim.dLclI = -3.0;
    lim.dUclMr = 3.267 * 1.128;
    lim.nPoints = 50;
    return lim;
}
bool hasRule(const QVector<SpcRule>& vec, SpcRule r) { return vec.contains(r); }
}   // namespace

TEST_CASE("SpcMath: 判异规则 ①②③⑤ 各有恰好命中与差一点不命中") {
    const SpcLimits lim = rulerLimits();
    const quint32 nAll = 0xFFFFFFFFu;

    // ① 超 3σ：3.0 是限线本身（不算超），3.01 才算
    CHECK_FALSE(hasRule(evaluateRules({0.0, 3.0}, lim, nAll), SpcRule::R1Beyond3Sigma));
    CHECK(hasRule(evaluateRules({0.0, 3.01}, lim, nAll), SpcRule::R1Beyond3Sigma));
    CHECK(hasRule(evaluateRules({0.0, -3.01}, lim, nAll), SpcRule::R1Beyond3Sigma));

    // ② 连续 9 点同侧：8 点不报，第 9 点报。值取 0.5σ，绝不会触发别的规则
    QVector<double> vecEight(8, 0.5);
    CHECK_FALSE(hasRule(evaluateRules(vecEight, lim, nAll), SpcRule::R2NineSameSide));
    QVector<double> vecNine(9, 0.5);
    CHECK(hasRule(evaluateRules(vecNine, lim, nAll), SpcRule::R2NineSameSide));
    // 20260913 ZJH 正好落在中心线上的点**不算任何一侧**，会打断连续计数
    QVector<double> vecBroken(9, 0.5);
    vecBroken[4] = 0.0;
    CHECK_FALSE(hasRule(evaluateRules(vecBroken, lim, nAll), SpcRule::R2NineSameSide));

    // ③ 连续 6 点单调：5 点不报，6 点报；相等**不算**递增
    CHECK_FALSE(hasRule(evaluateRules({0.1, 0.2, 0.3, 0.4, 0.5}, lim, nAll), SpcRule::R3SixTrend));
    CHECK(hasRule(evaluateRules({0.1, 0.2, 0.3, 0.4, 0.5, 0.6}, lim, nAll), SpcRule::R3SixTrend));
    CHECK(hasRule(evaluateRules({0.6, 0.5, 0.4, 0.3, 0.2, 0.1}, lim, nAll), SpcRule::R3SixTrend));
    CHECK_FALSE(hasRule(evaluateRules({0.1, 0.2, 0.3, 0.3, 0.4, 0.5}, lim, nAll), SpcRule::R3SixTrend));

    // ⑤ 连续 3 点中 2 点超同侧 2σ：末点必须是其中之一，否则这条规则会在无关的点上反复报
    CHECK(hasRule(evaluateRules({2.5, 0.1, 2.6}, lim, nAll), SpcRule::R5TwoOfThree));
    CHECK_FALSE(hasRule(evaluateRules({2.5, 2.6, 0.1}, lim, nAll), SpcRule::R5TwoOfThree));
    // 20260913 ZJH 一上一下不算：规则要求**同侧**
    CHECK_FALSE(hasRule(evaluateRules({2.5, 0.1, -2.6}, lim, nAll), SpcRule::R5TwoOfThree));
}

TEST_CASE("SpcMath: 缺省只开四条，其余四条实现但默认关") {
    const SpcLimits lim = rulerLimits();
    // 20260913 ZJH ⑦ 连续 15 点全在 ±1σ 内：全开时报，缺省掩码下不报（设计 D-4：
    // 八条全开误报率叠加到约每 90 点一次，操作员会被淹没）
    const QVector<double> vecFifteen(15, 0.2);
    CHECK(hasRule(evaluateRules(vecFifteen, lim, 0xFFFFFFFFu), SpcRule::R7FifteenInC));
    CHECK_FALSE(hasRule(evaluateRules(vecFifteen, lim, kSpcDefaultRuleMask), SpcRule::R7FifteenInC));
    // 20260913 ZJH 缺省掩码恰好是 ①②③⑤ 四条
    CHECK(kSpcDefaultRuleMask == (spcRuleBit(SpcRule::R1Beyond3Sigma) | spcRuleBit(SpcRule::R2NineSameSide)
                                  | spcRuleBit(SpcRule::R3SixTrend) | spcRuleBit(SpcRule::R5TwoOfThree)));
    // 20260913 ZJH 每条规则都要有中文名，界面直接显示（顶栏提示要说清命中的是哪一条）
    CHECK_FALSE(spcRuleName(SpcRule::R1Beyond3Sigma).isEmpty());
    CHECK_FALSE(spcRuleName(SpcRule::R8EightOutC).isEmpty());
    // 20260913 ZJH 限线无效时一条都不报（基线还没冻结就报警是假警）
    SpcLimits invalid;
    CHECK(evaluateRules({10.0, -10.0}, invalid, 0xFFFFFFFFu).isEmpty());
}
```

- [ ] **Step 2: 跑用例确认失败**

Run: `.\scripts\run_tests.ps1 -SourceFilter "*TestSpcMath.cpp"`
Expected: 编译失败，`SpcRule` 未声明

- [ ] **Step 3: 写实现**

在 `src/09界面/统计/SpcMath.h` 末尾（命名空间 `}` 之前）追加：

```cpp
// 20260913 ZJH 判异规则（Nelson 编号，设计 D-4）。缺省只开 ①②③⑤ 四条：
// 八条全开时误报率叠加到约每 90 点一次（单看 ① 是 1/370），几次假警之后操作员就再不看这张图了。
// 其余四条实现但默认关，留给需要的现场自己开
enum class SpcRule {
    R1Beyond3Sigma = 1,      // 1 点超 3σ
    R2NineSameSide,          // 连续 9 点在中心线同侧
    R3SixTrend,              // 连续 6 点单调升或降
    R4FourteenAlternating,   // 连续 14 点上下交替
    R5TwoOfThree,            // 连续 3 点中 2 点超同侧 2σ
    R6FourOfFive,            // 连续 5 点中 4 点超同侧 1σ
    R7FifteenInC,            // 连续 15 点全在 ±1σ 内
    R8EightOutC,             // 连续 8 点全在 ±1σ 外
};
constexpr int kSpcRuleCount = 8;

constexpr quint32 spcRuleBit(SpcRule rule) { return 1u << (static_cast<int>(rule) - 1); }
constexpr quint32 kSpcDefaultRuleMask =
    spcRuleBit(SpcRule::R1Beyond3Sigma) | spcRuleBit(SpcRule::R2NineSameSide) |
    spcRuleBit(SpcRule::R3SixTrend) | spcRuleBit(SpcRule::R5TwoOfThree);

// 20260913 ZJH 评估**以 vecRecent 末点结尾**的窗口命中了哪些规则。
// 传"最近若干点"而不是"整个序列 + 下标"：这样函数保持纯粹、用例能精确构造边界序列，
// 而调用方（SpcStore）本来就有现成的环形缓冲可以切片。窗口不足规则所需长度时该规则自然不报。
// limits.bValid 为假（基线未冻结）时返回空——基线还没定就报警是假警
QVector<SpcRule> evaluateRules(const QVector<double>& vecRecent, const SpcLimits& limits, quint32 nEnabledMask);

// 20260913 ZJH 规则的中文短语，界面直接显示（顶栏提示要说清命中的是哪一条）
QString spcRuleName(SpcRule rule);
```

并在 `SpcMath.h` 顶部把 `#include <QString>` 保留、确认已含 `#include <QtGlobal>`（`quint32`）。

在 `src/09界面/统计/SpcMath.cpp` 末尾追加：

```cpp
namespace {

// 20260913 ZJH 点相对中心线偏了几个 σ（带符号）。σ 为 0 时返回 0——那时所有点都在中心线上，
// 区带判断没有意义，各规则据此自然不报
double sigmaOffset(double dValue, const SpcLimits& lim) {
    if (lim.dSigmaWithin <= 0.0) return 0.0;
    return (dValue - lim.dCenter) / lim.dSigmaWithin;
}

}   // namespace

QVector<SpcRule> evaluateRules(const QVector<double>& vecRecent, const SpcLimits& limits, quint32 nEnabledMask) {
    QVector<SpcRule> vecHit;
    if (!limits.bValid || vecRecent.isEmpty()) return vecHit;
    const int n = static_cast<int>(vecRecent.size());

    // 20260913 ZJH 先把全部点换算成"偏离几个 σ"，下面八条规则都只看这个数组
    QVector<double> vecZ;
    vecZ.reserve(n);
    for (double dV : vecRecent) vecZ.push_back(sigmaOffset(dV, limits));
    const double dLast = vecZ.last();

    auto enabled = [&](SpcRule r) { return (nEnabledMask & spcRuleBit(r)) != 0; };
    // 20260913 ZJH 末尾连续 nLen 个点是否都满足 pred
    auto lastRun = [&](int nLen, auto pred) {
        if (n < nLen) return false;
        for (int i = n - nLen; i < n; ++i) if (!pred(vecZ[i])) return false;
        return true;
    };

    // ① 1 点超 3σ。用 > 3.0 而不是 >= ：限线上的点不算超（与教科书一致）
    if (enabled(SpcRule::R1Beyond3Sigma) && std::fabs(dLast) > 3.0) vecHit.push_back(SpcRule::R1Beyond3Sigma);

    // ② 连续 9 点同侧。正好落在中心线上的点不算任何一侧，会打断连续计数
    if (enabled(SpcRule::R2NineSameSide)) {
        if (lastRun(9, [](double z) { return z > 0.0; }) || lastRun(9, [](double z) { return z < 0.0; })) {
            vecHit.push_back(SpcRule::R2NineSameSide);
        }
    }

    // ③ 连续 6 点单调。相等不算递增/递减（现场恒定读数会被误报成趋势）
    if (enabled(SpcRule::R3SixTrend) && n >= 6) {
        bool bUp = true, bDown = true;
        for (int i = n - 5; i < n; ++i) {
            if (!(vecZ[i] > vecZ[i - 1])) bUp = false;
            if (!(vecZ[i] < vecZ[i - 1])) bDown = false;
        }
        if (bUp || bDown) vecHit.push_back(SpcRule::R3SixTrend);
    }

    // ④ 连续 14 点上下交替
    if (enabled(SpcRule::R4FourteenAlternating) && n >= 14) {
        bool bAlt = true;
        for (int i = n - 13; i < n; ++i) {
            const double dPrevDelta = (i >= 2) ? (vecZ[i - 1] - vecZ[i - 2]) : 0.0;
            const double dDelta = vecZ[i] - vecZ[i - 1];
            if (i > n - 13 && dDelta * dPrevDelta >= 0.0) { bAlt = false; break; }
            if (dDelta == 0.0) { bAlt = false; break; }
        }
        if (bAlt) vecHit.push_back(SpcRule::R4FourteenAlternating);
    }

    // ⑤ 连续 3 点中 2 点超同侧 2σ。**末点必须是其中之一**，否则这条会在无关的点上反复报
    if (enabled(SpcRule::R5TwoOfThree) && n >= 3 && std::fabs(dLast) > 2.0) {
        const double dSign = dLast > 0.0 ? 1.0 : -1.0;
        int nBeyond = 0;
        for (int i = n - 3; i < n; ++i) if (vecZ[i] * dSign > 2.0) ++nBeyond;
        if (nBeyond >= 2) vecHit.push_back(SpcRule::R5TwoOfThree);
    }

    // ⑥ 连续 5 点中 4 点超同侧 1σ，末点必须是其中之一
    if (enabled(SpcRule::R6FourOfFive) && n >= 5 && std::fabs(dLast) > 1.0) {
        const double dSign = dLast > 0.0 ? 1.0 : -1.0;
        int nBeyond = 0;
        for (int i = n - 5; i < n; ++i) if (vecZ[i] * dSign > 1.0) ++nBeyond;
        if (nBeyond >= 4) vecHit.push_back(SpcRule::R6FourOfFive);
    }

    // ⑦ 连续 15 点全在 ±1σ 内（过程方差被低估或数据被修饰的信号）
    if (enabled(SpcRule::R7FifteenInC) && lastRun(15, [](double z) { return std::fabs(z) < 1.0; })) {
        vecHit.push_back(SpcRule::R7FifteenInC);
    }

    // ⑧ 连续 8 点全在 ±1σ 外（双峰/混料的信号）
    if (enabled(SpcRule::R8EightOutC) && lastRun(8, [](double z) { return std::fabs(z) > 1.0; })) {
        vecHit.push_back(SpcRule::R8EightOutC);
    }
    return vecHit;
}

QString spcRuleName(SpcRule rule) {
    switch (rule) {
    case SpcRule::R1Beyond3Sigma:    return QStringLiteral("超出控制限（3σ）");
    case SpcRule::R2NineSameSide:    return QStringLiteral("连续 9 点在中心线同侧");
    case SpcRule::R3SixTrend:        return QStringLiteral("连续 6 点单调");
    case SpcRule::R4FourteenAlternating: return QStringLiteral("连续 14 点上下交替");
    case SpcRule::R5TwoOfThree:      return QStringLiteral("3 点中 2 点超同侧 2σ");
    case SpcRule::R6FourOfFive:      return QStringLiteral("5 点中 4 点超同侧 1σ");
    case SpcRule::R7FifteenInC:      return QStringLiteral("连续 15 点全在 1σ 内");
    case SpcRule::R8EightOutC:       return QStringLiteral("连续 8 点全在 1σ 外");
    }
    return QStringLiteral("未知规则");
}
```

- [ ] **Step 4: 跑用例确认通过**

Run: `.\scripts\run_tests.ps1 -SourceFilter "*TestSpcMath.cpp"`
Expected: `RESULT total=6 passed=6 failed=0`

- [ ] **Step 5: 提交**

```bash
git add src/09界面/统计/SpcMath.h src/09界面/统计/SpcMath.cpp src/tests/TestSpcMath.cpp
git commit -m "feat(ui): H2 八条判异规则，缺省只开四条"
```

---

### Task 4: SpcStore —— 环形缓冲、基线冻结、规格变更重置

**Files:**
- Create: `src/09界面/统计/SpcStore.h`, `src/09界面/统计/SpcStore.cpp`
- Create: `src/tests/TestSpcStore.cpp`
- Modify: `src/09界面/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1–3 的 `SpcLimits`/`computeLimits`/`evaluateRules`；`quartz::ui::RecordView`（`RecordView.h`）；`quartz::vision::DisplayPack`（`items` 字段）；`quartz::abi::CheckItem`
- Produces:
  - `struct quartz::ui::SpcKey { QString strStation, strNode, strItem; bool operator==(const SpcKey&) const; }` + `size_t qHash(const SpcKey&, size_t)`
  - `struct quartz::ui::SpcPoint { double dValue; qint64 nTsUs; quint64 nPartNo; bool bOk; }`
  - `struct quartz::ui::SpcSeries { QVector<SpcPoint> vecPoints; double dLsl, dUsl; QString strUnit; SpcLimits limits; bool bFrozen; int nInvalid; }`
  - `class quartz::ui::SpcStore : public QObject`，含 `SpcStore(int nBaseline=50, int nCapacity=2000, QObject* =nullptr)`、`onRecord(const RecordView&)`（public slot）、`keys()`、`series(const SpcKey&)`、`recomputeBaseline(const SpcKey&)`、`clear()`

- [ ] **Step 1: 写失败用例**

新建 `src/tests/TestSpcStore.cpp`：

```cpp
// 20260913 ZJH H2 P1：SPC 存储。三条最要紧的判据——**每件都进**（这条钉住设计 D-1 选的接入点）、
// **基线冻结后限线逐位不变**（钉住 D-2）、**规格一变即重置**（钉住 D-6）。
#include <doctest/doctest.h>
#include "SpcStore.h"
#include "DisplayPack.h"
#include <QSignalSpy>
#include <QVector>
#include <cmath>
#include <limits>   // 20260913 ZJH std::numeric_limits<double>::quiet_NaN()
#include <memory>

using namespace quartz::ui;

namespace {
// 20260913 ZJH 造一条只带检查项、不带帧的记录。SPC 只吃 pDisplay->items，帧是空指针无妨
// （桥在在途超限时送来的正是这种"只有计数与显示包、没有像素"的记录）
RecordView makeRecord(const QString& strStation, const QString& strNode, const QString& strItem,
                      double dValue, double dLsl, double dUsl, quint64 nPartNo) {
    auto pPack = std::make_shared<quartz::vision::DisplayPack>();
    quartz::abi::CheckItem item;
    item.strNode = strNode;
    item.strName = strItem;
    item.dValue = dValue;
    item.dMin = dLsl;
    item.dMax = dUsl;
    item.bOk = quartz::abi::CheckItem::inRange(dValue, dLsl, dUsl);
    pPack->items.push_back(item);
    RecordView v;
    v.strStation = strStation;
    v.nRunSeq = nPartNo;
    v.bOk = item.bOk;
    v.pDisplay = pPack;
    return v;
}
const SpcKey kKey{QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径")};
}   // namespace

TEST_CASE("SpcStore: 每一件都进缓冲，不丢件") {
    // 20260913 ZJH 这条是设计 D-1 的判据：若将来有人把接入点改回 DisplayThrottle::flushed
    // （每工位只留最新一条、100 ms 刷一次），这里的 500 会变成个位数
    SpcStore store(50, 2000);
    for (int i = 0; i < 500; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.0, 11.0,
                                  static_cast<quint64>(i + 1)));
    }
    const SpcSeries* pSeries = store.series(kKey);
    REQUIRE(pSeries != nullptr);
    CHECK(pSeries->vecPoints.size() == 500);
    CHECK(pSeries->vecPoints.first().nPartNo == 1);
    CHECK(pSeries->vecPoints.last().nPartNo == 500);
}

TEST_CASE("SpcStore: 基线冻结后限线不再变") {
    SpcStore store(50, 2000);
    // 20260913 ZJH 前 50 件在 10.0 附近小幅波动
    for (int i = 0; i < 50; ++i) {
        const double dV = 10.0 + ((i % 2 == 0) ? 0.1 : -0.1);
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, dV, 9.0, 11.0,
                                  static_cast<quint64>(i + 1)));
    }
    const SpcSeries* pSeries = store.series(kKey);
    REQUIRE(pSeries != nullptr);
    REQUIRE(pSeries->bFrozen);
    const SpcLimits frozen = pSeries->limits;
    REQUIRE(frozen.bValid);

    // 20260913 ZJH 之后 200 件一路漂到 12.0。若限线跟着重算，UCL 会被漂移抬上去、
    // 点永远落在限内——那正是设计 D-2 要防的"漂移被自己的限线吸收"
    for (int i = 0; i < 200; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0 + i * 0.01, 9.0, 11.0,
                                  static_cast<quint64>(51 + i)));
    }
    const SpcSeries* pAfter = store.series(kKey);
    REQUIRE(pAfter != nullptr);
    CHECK(pAfter->limits.dCenter == doctest::Approx(frozen.dCenter));
    CHECK(pAfter->limits.dUclI == doctest::Approx(frozen.dUclI));
    CHECK(pAfter->limits.dLclI == doctest::Approx(frozen.dLclI));
    CHECK(pAfter->vecPoints.size() == 250);

    // 20260913 ZJH 「重算基线」按钮：拿最近的点重新算，限线必须变（否则按钮是死的）
    store.recomputeBaseline(kKey);
    const SpcSeries* pRecomputed = store.series(kKey);
    REQUIRE(pRecomputed != nullptr);
    REQUIRE(pRecomputed->limits.bValid);
    CHECK(pRecomputed->limits.dCenter != doctest::Approx(frozen.dCenter));
}

TEST_CASE("SpcStore: NaN 不进缓冲但计无效点；规格一变即重置；环形缓冲满后丢最旧") {
    SpcStore store(50, 100);   // 20260913 ZJH 容量取 100 便于验环形
    for (int i = 0; i < 10; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.0, 11.0,
                                  static_cast<quint64>(i + 1)));
    }
    // 20260913 ZJH NaN（卡尺量不到边、拟合失败）不能当 0 处理——那会把中心线拉走
    store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem,
                              std::numeric_limits<double>::quiet_NaN(), 9.0, 11.0, 11));
    const SpcSeries* pSeries = store.series(kKey);
    REQUIRE(pSeries != nullptr);
    CHECK(pSeries->vecPoints.size() == 10);
    CHECK(pSeries->nInvalid == 1);

    // 20260913 ZJH 规格限变了 = 换了一把尺，旧数据对新规格没有意义（设计 D-6）
    store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.5, 10.5, 12));
    const SpcSeries* pReset = store.series(kKey);
    REQUIRE(pReset != nullptr);
    CHECK(pReset->vecPoints.size() == 1);
    CHECK(pReset->nInvalid == 0);
    CHECK(pReset->dLsl == doctest::Approx(9.5));
    CHECK(pReset->dUsl == doctest::Approx(10.5));

    // 20260913 ZJH 环形：喂满 100 之后长度不再增长，最旧的被丢掉
    for (int i = 0; i < 200; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.0, 9.5, 10.5,
                                  static_cast<quint64>(100 + i)));
    }
    const SpcSeries* pFull = store.series(kKey);
    REQUIRE(pFull != nullptr);
    CHECK(pFull->vecPoints.size() == 100);
    CHECK(pFull->vecPoints.last().nPartNo == 299);
}

TEST_CASE("SpcStore: 同名检查项分节点各走各的，pDisplay 为空整条跳过") {
    SpcStore store(50, 2000);
    // 20260913 ZJH 「直径」在找圆与找椭圆上各有一个，绝不能混进同一张图（设计 D-8）
    store.onRecord(makeRecord(QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径"), 10.0, 9.0, 11.0, 1));
    store.onRecord(makeRecord(QStringLiteral("工位1"), QStringLiteral("找椭圆"), QStringLiteral("直径"), 20.0, 19.0, 21.0, 1));
    CHECK(store.keys().size() == 2);
    const SpcSeries* pCircle = store.series({QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径")});
    REQUIRE(pCircle != nullptr);
    REQUIRE(pCircle->vecPoints.size() == 1);
    CHECK(pCircle->vecPoints.first().dValue == doctest::Approx(10.0));

    // 20260913 ZJH pDisplay 为空（异常路径）：整条跳过，不崩、不计无效点
    RecordView vEmpty;
    vEmpty.strStation = QStringLiteral("工位1");
    store.onRecord(vEmpty);
    CHECK(store.keys().size() == 2);
}
```

- [ ] **Step 2: 跑用例确认失败**

Run: `.\scripts\run_tests.ps1 -SourceFilter "*TestSpcStore.cpp"`
Expected: 编译失败，找不到 `SpcStore.h`

- [ ] **Step 3: 写实现**

新建 `src/09界面/统计/SpcStore.h`：

```cpp
#pragma once
// 20260913 ZJH H2 P1：SPC 数据层（设计 §6）。住在主线程，接 SignalBridge::recordReady——
// **不是** DisplayThrottle::flushed：节流器每工位只留最新一条、100 ms 刷一次，线速高于 10 件/秒
// 会静默丢件，而 SPC 图漏件会少报违规，比没有图更糟（设计 D-1）。
// 本类不含任何 QWidget，单元用例进程（只有 QCoreApplication）能直接跑。
#include "RecordView.h"
#include "SpcMath.h"
#include <QHash>
#include <QObject>
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260913 ZJH 一条序列的身份：工位 + 节点 + 检查项名（设计 D-8）。
// 同一个显示名（如「直径」）会在不同节点上重复出现，只用名字作键会把两个零件特征混进一张图
struct SpcKey {
    QString strStation;
    QString strNode;
    QString strItem;
    bool operator==(const SpcKey& o) const {
        return strStation == o.strStation && strNode == o.strNode && strItem == o.strItem;
    }
};
inline size_t qHash(const SpcKey& key, size_t seed = 0) noexcept {
    return ::qHash(key.strStation, seed) ^ (::qHash(key.strNode, seed) << 1) ^ (::qHash(key.strItem, seed) << 2);
}

struct SpcPoint {
    double  dValue = 0.0;
    qint64  nTsUs = 0;
    quint64 nPartNo = 0;
    bool    bOk = false;
};

struct SpcSeries {
    QVector<SpcPoint> vecPoints;          // 环形：满 nCapacity 后丢最旧
    double    dLsl = -1e9;                // 规格下限（哨兵 ±1e9 = 不限），来自检查项的 dMin
    double    dUsl = 1e9;
    QString   strUnit;
    SpcLimits limits;                     // 基线冻结后的限线
    bool      bFrozen = false;
    int       nInvalid = 0;               // NaN 点计数（不进缓冲，但要让人知道有多少件没量到）
};

class SpcStore : public QObject {
    Q_OBJECT
public:
    // 20260913 ZJH 基线件数与缓冲深度是构造参数，本切片不做界面设置项（设计 D-9）
    explicit SpcStore(int nBaseline = 50, int nCapacity = 2000, QObject* pParent = nullptr);

    QVector<SpcKey> keys() const;                       // 当前有数据的全部序列，按加入顺序
    const SpcSeries* series(const SpcKey& key) const;   // 无该序列返回 nullptr
    void recomputeBaseline(const SpcKey& key);          // 「重算基线」按钮：拿缓冲里现有的点重算限线
    void clear();                                       // 换方案/停机时清空
    int baseline() const { return m_nBaseline; }
    void setRuleMask(quint32 nMask) { m_nRuleMask = nMask; }
    quint32 ruleMask() const { return m_nRuleMask; }

public slots:
    void onRecord(const quartz::ui::RecordView& view);

signals:
    // 20260913 ZJH 判异信号在「未命中 → 命中」的跳变时发一次，不是每点都发（设计 D-10）：
    // 同一条规则连续成立时只在第一次发，否则顶栏提示会被同一条违规刷屏
    void violation(const quartz::ui::SpcKey& key, int nRule, quint64 nPartNo);

private:
    void appendPoint(const SpcKey& key, SpcSeries& s, const abi::CheckItem& item, quint64 nPartNo);

    QHash<SpcKey, SpcSeries> m_mapSeries;
    QVector<SpcKey>          m_vecOrder;      // keys() 的稳定顺序（QHash 的遍历序不稳定，下拉框会乱跳）
    QHash<SpcKey, quint32>   m_mapActiveRules;// 每条序列当前已成立的规则位，用于 D-10 的跳变判定
    int      m_nBaseline = 50;
    int      m_nCapacity = 2000;
    quint32  m_nRuleMask = kSpcDefaultRuleMask;
};

}
Q_DECLARE_METATYPE(quartz::ui::SpcKey)
```

新建 `src/09界面/统计/SpcStore.cpp`：

```cpp
// 20260913 ZJH H2 P1：SPC 数据层实现。见 SpcStore.h 头注说明为什么接的是 recordReady。
#include "SpcStore.h"
#include "Clock.h"
#include "DisplayPack.h"
#include <algorithm>   // 20260913 ZJH std::max（取最近 N 点的起点）
#include <cmath>

namespace quartz::ui {

SpcStore::SpcStore(int nBaseline, int nCapacity, QObject* pParent)
    : QObject(pParent)
    , m_nBaseline(nBaseline < 2 ? 2 : nBaseline)      // 20260913 ZJH 少于 2 点算不出移动极差
    , m_nCapacity(nCapacity < 10 ? 10 : nCapacity) {
    qRegisterMetaType<quartz::ui::SpcKey>("quartz::ui::SpcKey");
}

QVector<SpcKey> SpcStore::keys() const { return m_vecOrder; }

const SpcSeries* SpcStore::series(const SpcKey& key) const {
    auto it = m_mapSeries.constFind(key);
    return it == m_mapSeries.constEnd() ? nullptr : &it.value();
}

void SpcStore::clear() {
    m_mapSeries.clear();
    m_vecOrder.clear();
    m_mapActiveRules.clear();
}

void SpcStore::recomputeBaseline(const SpcKey& key) {
    auto it = m_mapSeries.find(key);
    if (it == m_mapSeries.end()) return;
    SpcSeries& s = it.value();
    // 20260913 ZJH 拿缓冲里现有的点重算（最多取最近 m_nBaseline 个）。换型/换批之后用
    QVector<double> vecVals;
    const int nFrom = std::max(0, static_cast<int>(s.vecPoints.size()) - m_nBaseline);
    for (int i = nFrom; i < s.vecPoints.size(); ++i) vecVals.push_back(s.vecPoints[i].dValue);
    s.limits = computeLimits(vecVals);
    s.bFrozen = s.limits.bValid;
    m_mapActiveRules[key] = 0;   // 20260913 ZJH 限线换了，旧的"已成立"状态作废，下次命中重新发信号
}

void SpcStore::onRecord(const RecordView& view) {
    // 20260913 ZJH pDisplay 为空（异常路径）：整条跳过。不计无效点——那是"没量到"，这是"没有记录"
    if (!view.pDisplay) return;
    const quint64 nPartNo = view.pFrame ? view.pFrame->nPartNo : view.nRunSeq;
    for (const abi::CheckItem& item : view.pDisplay->items) {
        const SpcKey key{view.strStation, item.strNode, item.strName};
        auto it = m_mapSeries.find(key);
        if (it == m_mapSeries.end()) {
            SpcSeries s;
            s.dLsl = item.dMin;
            s.dUsl = item.dMax;
            s.strUnit = item.strUnit;
            it = m_mapSeries.insert(key, s);
            m_vecOrder.push_back(key);
        }
        appendPoint(key, it.value(), item, nPartNo);
    }
}

void SpcStore::appendPoint(const SpcKey& key, SpcSeries& s, const abi::CheckItem& item, quint64 nPartNo) {
    // 20260913 ZJH 规格限变了 = 换了一把尺（设计 D-6）：旧数据算出来的限线与能力指标对新规格没有意义。
    // 这条判据自成闭环，不需要外部接线告诉 SPC「配方换了」
    if (!qFuzzyCompare(1.0 + s.dLsl, 1.0 + item.dMin) || !qFuzzyCompare(1.0 + s.dUsl, 1.0 + item.dMax)) {
        s.vecPoints.clear();
        s.nInvalid = 0;
        s.limits = SpcLimits();
        s.bFrozen = false;
        s.dLsl = item.dMin;
        s.dUsl = item.dMax;
        m_mapActiveRules[key] = 0;
    }
    s.strUnit = item.strUnit;

    // 20260913 ZJH NaN（卡尺量不到边、拟合失败）不进缓冲——当 0 处理会把中心线拉走（设计 §9）
    if (std::isnan(item.dValue)) { ++s.nInvalid; return; }

    SpcPoint pt;
    pt.dValue = item.dValue;
    pt.nTsUs = foundation::nowUs();
    pt.nPartNo = nPartNo;
    pt.bOk = item.bOk;
    s.vecPoints.push_back(pt);
    // 20260913 ZJH 环形：满了丢最旧。removeFirst 是 O(n) 的 memmove（2000×32 字节 = 64 KB），
    // 30 件/秒下约 2 MB/s，可忽略；换来的是"图表拿到的永远是一段连续有序的数组"，不必解环
    while (s.vecPoints.size() > m_nCapacity) s.vecPoints.removeFirst();

    // 20260913 ZJH 基线：攒够 m_nBaseline 件算一次限线，此后**冻住**（设计 D-2）
    if (!s.bFrozen && s.vecPoints.size() >= m_nBaseline) {
        QVector<double> vecVals;
        vecVals.reserve(m_nBaseline);
        for (int i = 0; i < m_nBaseline; ++i) vecVals.push_back(s.vecPoints[i].dValue);
        s.limits = computeLimits(vecVals);
        s.bFrozen = s.limits.bValid;
    }
    if (!s.bFrozen) return;   // 基线还没冻结就不判异——那是假警

    // 20260913 ZJH 判异只看最近 15 点（八条规则里窗口最长的是 ⑦ 的 15 点）
    QVector<double> vecRecent;
    const int nFrom = std::max(0, static_cast<int>(s.vecPoints.size()) - 15);
    for (int i = nFrom; i < s.vecPoints.size(); ++i) vecRecent.push_back(s.vecPoints[i].dValue);
    const QVector<SpcRule> vecHit = evaluateRules(vecRecent, s.limits, m_nRuleMask);

    quint32 nNow = 0;
    for (SpcRule r : vecHit) nNow |= spcRuleBit(r);
    const quint32 nWas = m_mapActiveRules.value(key, 0);
    // 20260913 ZJH 只在「未命中 → 命中」的跳变时发（设计 D-10）。图上的标红不受此限，每个越界点都标
    for (SpcRule r : vecHit) {
        const quint32 nBit = spcRuleBit(r);
        if ((nWas & nBit) == 0) emit violation(key, static_cast<int>(r), nPartNo);
    }
    m_mapActiveRules[key] = nNow;
}

}
```

修改 `src/09界面/CMakeLists.txt`，在 `统计/SpcMath.cpp` 之后加：

```cmake
    # 20260913 ZJH H2 P1：SPC 数据层。接 SignalBridge::recordReady（不是节流器，那会丢件），
    # 每序列一条环形缓冲 + 冻结的基线限线。含 Q_OBJECT，靠顶层 CMAKE_AUTOMOC 处理
    统计/SpcStore.h
    统计/SpcStore.cpp
```

修改 `src/tests/CMakeLists.txt`，在 `TestSpcMath.cpp` 之后加：

```cmake
    # 20260913 ZJH H2 P1：SPC 存储。三条最要紧的判据——每件都进（钉住接入点选择）、
    # 基线冻结后限线逐位不变、规格一变即重置
    TestSpcStore.cpp
```

- [ ] **Step 4: 跑用例确认通过**

Run: `.\scripts\run_tests.ps1 -SourceFilter "*TestSpcStore.cpp"`
Expected: `RESULT total=4 passed=4 failed=0`

- [ ] **Step 5: 提交**

```bash
git add src/09界面/统计/SpcStore.h src/09界面/统计/SpcStore.cpp src/tests/TestSpcStore.cpp src/09界面/CMakeLists.txt src/tests/CMakeLists.txt
git commit -m "feat(ui): H2 SpcStore——每件都进、基线冻结、规格变更重置"
```

---

### Task 5: SpcStore —— 判异跳变信号的用例

**Files:**
- Modify: `src/tests/TestSpcStore.cpp`（追加一个 TEST_CASE）

**Interfaces:**
- Consumes: Task 4 的 `SpcStore::violation` 信号
- Produces: 无新接口（本任务只补判据）

- [ ] **Step 1: 写失败用例**

在 `src/tests/TestSpcStore.cpp` 末尾追加：

```cpp
TEST_CASE("SpcStore: 判异信号只在未命中→命中的跳变时发一次") {
    SpcStore store(50, 2000);
    qRegisterMetaType<quartz::ui::SpcKey>("quartz::ui::SpcKey");
    QSignalSpy spy(&store, &SpcStore::violation);

    // 20260913 ZJH 前 50 件在中心线两侧交替，基线算出一个对称的限线
    for (int i = 0; i < 50; ++i) {
        const double dV = 10.0 + ((i % 2 == 0) ? 0.1 : -0.1);
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, dV, 9.0, 11.0,
                                  static_cast<quint64>(i + 1)));
    }
    REQUIRE(spy.count() == 0);   // 20260913 ZJH 基线期不报

    // 20260913 ZJH 第 51 件起连续 12 点都在中心线上方（+0.1，绝不超 3σ，只会触发规则 ②）。
    // 第 9 个同侧点时成立一次，第 10、11、12 点仍成立但**不再发**——这就是 D-10
    for (int i = 0; i < 12; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 10.1, 9.0, 11.0,
                                  static_cast<quint64>(51 + i)));
    }
    REQUIRE(spy.count() == 1);
    const QList<QVariant> args = spy.at(0);
    REQUIRE(args.size() == 3);
    CHECK(args.at(1).toInt() == static_cast<int>(SpcRule::R2NineSameSide));

    // 20260913 ZJH 回到另一侧打断连续，再凑满 9 点才发第二次
    for (int i = 0; i < 9; ++i) {
        store.onRecord(makeRecord(kKey.strStation, kKey.strNode, kKey.strItem, 9.9, 9.0, 11.0,
                                  static_cast<quint64>(63 + i)));
    }
    CHECK(spy.count() == 2);
}
```

- [ ] **Step 2: 跑用例确认失败或通过**

Run: `.\scripts\run_tests.ps1 -SourceFilter "*TestSpcStore.cpp"`
Expected: 若 Task 4 的跳变逻辑写对则直接 PASS；若发了 4 次则说明 `m_mapActiveRules` 没生效，回 Task 4 修

- [ ] **Step 3: 若失败则修实现**

检查 `SpcStore::appendPoint` 末尾：必须在发信号**之后**才写回 `m_mapActiveRules[key] = nNow;`，
且比对用的是**写回之前**读出来的 `nWas`。常见写错法是先写回再比对，那样一次都不会发。

- [ ] **Step 4: 跑用例确认通过**

Run: `.\scripts\run_tests.ps1 -SourceFilter "*TestSpcStore.cpp"`
Expected: `RESULT total=5 passed=5 failed=0`

- [ ] **Step 5: 提交**

```bash
git add src/tests/TestSpcStore.cpp
git commit -m "test(ui): H2 判异信号跳变语义的判据"
```

---

### Task 6: SpcChart —— 单张控制图的自绘控件

**Files:**
- Create: `src/09界面/统计/SpcChart.h`, `src/09界面/统计/SpcChart.cpp`
- Modify: `src/09界面/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1–4 的 `SpcLimits`、`SpcPoint`
- Produces: `class quartz::ui::SpcChart : public QWidget`，含
  `void setData(const QVector<SpcPoint>& vecPoints, const SpcLimits& limits, bool bMovingRange)`、
  `void setSpec(double dLsl, double dUsl)`、`void setViolationPoints(const QSet<quint64>& setPartNos)`

- [ ] **Step 1: 写控件**

新建 `src/09界面/统计/SpcChart.h`：

```cpp
#pragma once
// 20260913 ZJH H2 P2：一张控制图（I 图或 MR 图）的自绘控件。用 QPainter 而不是第三方图表库——
// 总体计划 M3-T5 的既定口径（「QPainter 自绘，不引第三方图表」），而且控制图要画的东西很少：
// 一条折线、三条水平线、几个标红的点。引一个图表库反而要为它的坐标系与主题适配写更多代码。
#include "SpcMath.h"
#include "SpcStore.h"
#include <QSet>
#include <QVector>
#include <QWidget>

namespace quartz::ui {

class SpcChart : public QWidget {
    Q_OBJECT
public:
    explicit SpcChart(QWidget* pParent = nullptr);

    // 20260913 ZJH bMovingRange 为真时画移动极差图：数据由本控件自己从单值序列算（相邻差的绝对值），
    // 不要求调用方准备两套数据——两张图本来就来自同一条序列，分两套容易对不齐
    void setData(const QVector<SpcPoint>& vecPoints, const SpcLimits& limits, bool bMovingRange);
    void setSpec(double dLsl, double dUsl);                    // 规格限，画成虚线；哨兵 ±1e9 不画
    void setViolationPoints(const QSet<quint64>& setPartNos);  // 这些件号的点标红
    QSize sizeHint() const override { return QSize(320, 140); }

protected:
    void paintEvent(QPaintEvent* pEvent) override;

private:
    QVector<SpcPoint> m_vecPoints;
    SpcLimits m_limits;
    bool      m_bMovingRange = false;
    double    m_dLsl = -1e9;
    double    m_dUsl = 1e9;
    QSet<quint64> m_setViolations;
};

}
```

新建 `src/09界面/统计/SpcChart.cpp`：

```cpp
// 20260913 ZJH H2 P2：控制图自绘。见 SpcChart.h 头注说明为什么不引图表库。
#include "SpcChart.h"
#include "Theme.h"
#include <QPainter>
#include <QPaintEvent>
#include <algorithm>
#include <cmath>

namespace quartz::ui {

SpcChart::SpcChart(QWidget* pParent) : QWidget(pParent) {
    setMinimumHeight(110);
    // 20260913 ZJH 订阅主题（U-09 的教训：不订阅就要重开窗口才跟随）
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { update(); });
}

void SpcChart::setData(const QVector<SpcPoint>& vecPoints, const SpcLimits& limits, bool bMovingRange) {
    m_vecPoints = vecPoints;
    m_limits = limits;
    m_bMovingRange = bMovingRange;
    update();
}

void SpcChart::setSpec(double dLsl, double dUsl) { m_dLsl = dLsl; m_dUsl = dUsl; update(); }
void SpcChart::setViolationPoints(const QSet<quint64>& setPartNos) { m_setViolations = setPartNos; update(); }

void SpcChart::paintEvent(QPaintEvent*) {
    const ThemeTokens& t = Theme::instance().tokens();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), t.colorPanel);

    // 20260913 ZJH MR 图的数据由单值序列现算：相邻两点差的绝对值，第一个点没有前驱故从第 2 点起
    QVector<double> vecY;
    QVector<quint64> vecPart;
    if (m_bMovingRange) {
        for (int i = 1; i < m_vecPoints.size(); ++i) {
            vecY.push_back(std::fabs(m_vecPoints[i].dValue - m_vecPoints[i - 1].dValue));
            vecPart.push_back(m_vecPoints[i].nPartNo);
        }
    } else {
        for (const SpcPoint& p : m_vecPoints) { vecY.push_back(p.dValue); vecPart.push_back(p.nPartNo); }
    }
    if (vecY.isEmpty()) {
        painter.setPen(t.colorTextDim);
        painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("暂无数据"));
        return;
    }

    // 20260913 ZJH 纵轴范围：数据 + 限线 + 规格限三者的并集再留 8% 余量。
    // 只按数据取范围会让超限的点贴在边框上看不出"超了多少"
    double dMin = *std::min_element(vecY.begin(), vecY.end());
    double dMax = *std::max_element(vecY.begin(), vecY.end());
    auto include = [&](double d) { dMin = std::min(dMin, d); dMax = std::max(dMax, d); };
    if (m_limits.bValid) {
        if (m_bMovingRange) { include(0.0); include(m_limits.dUclMr); }
        else { include(m_limits.dLclI); include(m_limits.dUclI); include(m_limits.dCenter); }
    }
    if (!m_bMovingRange) {
        if (!specUnlimited(m_dLsl)) include(m_dLsl);
        if (!specUnlimited(m_dUsl)) include(m_dUsl);
    }
    if (dMax - dMin < 1e-9) { dMax += 0.5; dMin -= 0.5; }   // 全同值：给一个可见的高度
    const double dPad = (dMax - dMin) * 0.08;
    dMin -= dPad; dMax += dPad;

    const QRectF rectPlot = rect().adjusted(38, 6, -6, -16);
    auto toY = [&](double dV) { return rectPlot.bottom() - (dV - dMin) / (dMax - dMin) * rectPlot.height(); };
    auto toX = [&](int i) {
        if (vecY.size() == 1) return rectPlot.center().x();
        return rectPlot.left() + rectPlot.width() * i / (vecY.size() - 1);
    };

    // 20260913 ZJH 限线：中心线实线、控制限点划线、规格限虚线。三者视觉上必须能分开——
    // 操作员要一眼看出"超的是控制限（过程不稳）还是规格限（这件废了）"
    auto drawHLine = [&](double dV, const QColor& color, Qt::PenStyle style, const QString& strLabel) {
        painter.setPen(QPen(color, 1.0, style));
        const double dY = toY(dV);
        painter.drawLine(QPointF(rectPlot.left(), dY), QPointF(rectPlot.right(), dY));
        painter.setPen(color);
        painter.drawText(QRectF(0, dY - 8, 36, 16), Qt::AlignRight | Qt::AlignVCenter, strLabel);
    };
    if (m_limits.bValid) {
        if (m_bMovingRange) {
            drawHLine(m_limits.dMrBar, t.colorTextDim, Qt::SolidLine, QStringLiteral("MR̄"));
            drawHLine(m_limits.dUclMr, t.colorAccent, Qt::DashDotLine, QStringLiteral("UCL"));
        } else {
            drawHLine(m_limits.dCenter, t.colorTextDim, Qt::SolidLine, QStringLiteral("X̄"));
            drawHLine(m_limits.dUclI, t.colorAccent, Qt::DashDotLine, QStringLiteral("UCL"));
            drawHLine(m_limits.dLclI, t.colorAccent, Qt::DashDotLine, QStringLiteral("LCL"));
            if (!specUnlimited(m_dUsl)) drawHLine(m_dUsl, t.colorNg, Qt::DashLine, QStringLiteral("USL"));
            if (!specUnlimited(m_dLsl)) drawHLine(m_dLsl, t.colorNg, Qt::DashLine, QStringLiteral("LSL"));
        }
    }

    // 20260913 ZJH 折线 + 点。命中判异的件号标红并画大一点——那是操作员唯一需要注意的东西
    QPolygonF poly;
    for (int i = 0; i < vecY.size(); ++i) poly.push_back(QPointF(toX(i), toY(vecY[i])));
    painter.setPen(QPen(t.colorPrimary, 1.2));
    painter.drawPolyline(poly);
    for (int i = 0; i < vecY.size(); ++i) {
        const bool bBad = m_setViolations.contains(vecPart[i]);
        painter.setPen(Qt::NoPen);
        painter.setBrush(bBad ? t.colorNg : t.colorPrimary);
        painter.drawEllipse(poly[i], bBad ? 3.5 : 1.8, bBad ? 3.5 : 1.8);
    }
}

}
```

修改 `src/09界面/CMakeLists.txt`，在 `统计/SpcStore.cpp` 之后加：

```cmake
    # 20260913 ZJH H2 P2：控制图自绘控件（I 图与 MR 图共用一个类，靠 bMovingRange 区分）。
    # 含 Q_OBJECT，靠顶层 CMAKE_AUTOMOC 处理
    统计/SpcChart.h
    统计/SpcChart.cpp
```

- [ ] **Step 2: 编译确认零警告**

Run: `cmake --build --preset debug --target quartz_ui`
Expected: 零 error 零 warning

- [ ] **Step 3: 提交**

```bash
git add src/09界面/统计/SpcChart.h src/09界面/统计/SpcChart.cpp src/09界面/CMakeLists.txt
git commit -m "feat(ui): H2 控制图自绘控件"
```

---

### Task 7: SpcPanel —— 右栏第四页签

**Files:**
- Create: `src/09界面/统计/SpcPanel.h`, `src/09界面/统计/SpcPanel.cpp`
- Modify: `src/09界面/CMakeLists.txt`
- Modify: `src/09界面/运行画面/RunWindow.h`、`RunWindow.cpp`

**Interfaces:**
- Consumes: Task 4 的 `SpcStore`、Task 6 的 `SpcChart`
- Produces: `class quartz::ui::SpcPanel : public QWidget`，含 `explicit SpcPanel(SpcStore* pStore, QWidget* =nullptr)`、`void refresh()`、信号 `void popoutRequested()`

- [ ] **Step 1: 写控件**

新建 `src/09界面/统计/SpcPanel.h`：

```cpp
#pragma once
// 20260913 ZJH H2 P2：运行画面右栏「SPC」页签（设计 §8）。
// 一次只画一个检查项——右栏窄，而且 CV-X 的趋势监视也是"一次盯一个值"，那是操作员真正的用法。
// **拉不推**：每 100 ms 从 store 取一次当前选中项的数据重画，而不是每来一件就重绘。
// 30 件/秒时推模式纯属浪费（人眼看不到 30 Hz 的折线变化）。
#include <QString>
#include <QTimer>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

namespace quartz::ui {

class SpcStore;
class SpcChart;

class SpcPanel : public QWidget {
    Q_OBJECT
public:
    explicit SpcPanel(SpcStore* pStore, QWidget* pParent = nullptr);
    void refresh();                  // 20260913 ZJH 立刻重画一次（定时器也调它）

signals:
    void popoutRequested();          // 「弹出」按钮：由 RunWindow 开独立窗口

private:
    void rebuildItemList();          // 检查项下拉：序列集合变了才重建，否则下拉会在用户选择时被重置

    SpcStore*    m_pStore = nullptr;
    QComboBox*   m_pCombo = nullptr;
    SpcChart*    m_pChartI = nullptr;
    SpcChart*    m_pChartMr = nullptr;
    QLabel*      m_pLblCap = nullptr;      // 能力数字条
    QLabel*      m_pLblState = nullptr;    // 「基线中 32/50」「规格已变，基线重算中」
    QPushButton* m_pBtnRebase = nullptr;
    QPushButton* m_pBtnPopout = nullptr;
    QTimer       m_timer;
    int          m_nKeyCount = -1;         // 上次重建下拉时的序列数，用来判断要不要重建
};

}
```

新建 `src/09界面/统计/SpcPanel.cpp`：完整实现见下（构造装配 + `rebuildItemList` + `refresh`）。

> **与规格 §9 的一处措辞偏差**：规格写的是规格限变化后界面标注「规格已变，基线重算中」。
> 实现里统一用「基线中 N/M」——序列被重置之后本来就处于基线期，这一句已经说清了状态，
> 再多一个只在几秒内出现的专用文案，要为它在 store 里多存一个"上一次是因为什么重置的"标志，
> 不划算。Task 9 回填文档时把规格 §9 那一行改成实际措辞。

```cpp
// 20260913 ZJH H2 P2：SPC 页签实现。见 SpcPanel.h 头注说明为什么是"拉"不是"推"。
#include "SpcPanel.h"
#include "SpcChart.h"
#include "SpcStore.h"
#include "Theme.h"
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>
#include <algorithm>   // 20260913 ZJH std::max（标红回看窗口的起点）
#include "Clock.h"     // 20260913 ZJH foundation::nowUs()，判「已停更」用

namespace quartz::ui {
namespace {
// 20260913 ZJH 下拉里显示「节点 · 检查项」：同名检查项在不同节点上会重复，只显示名字用户分不出
QString keyText(const SpcKey& key) { return QStringLiteral("%1 · %2").arg(key.strNode, key.strItem); }
}   // namespace

SpcPanel::SpcPanel(SpcStore* pStore, QWidget* pParent) : QWidget(pParent), m_pStore(pStore) {
    m_pCombo = new QComboBox;
    m_pBtnRebase = new QPushButton(QStringLiteral("重算基线"));
    m_pBtnRebase->setToolTip(QStringLiteral("用最近的点重新算控制限。换型、换批、改过判定上下限之后用"));
    m_pBtnPopout = new QPushButton(QStringLiteral("弹出"));
    QHBoxLayout* pTop = new QHBoxLayout;
    pTop->setContentsMargins(0, 0, 0, 0);
    pTop->addWidget(m_pCombo, 1);
    pTop->addWidget(m_pBtnRebase);
    pTop->addWidget(m_pBtnPopout);

    m_pChartI = new SpcChart;
    m_pChartMr = new SpcChart;
    m_pLblCap = new QLabel;
    m_pLblCap->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 现场要抄数
    m_pLblCap->setWordWrap(true);
    m_pLblState = new QLabel;

    QVBoxLayout* pLay = new QVBoxLayout(this);
    pLay->setContentsMargins(6, 6, 6, 6);
    pLay->setSpacing(4);
    pLay->addLayout(pTop);
    pLay->addWidget(m_pChartI, 3);
    pLay->addWidget(m_pChartMr, 2);
    pLay->addWidget(m_pLblCap);
    pLay->addWidget(m_pLblState);

    connect(m_pBtnPopout, &QPushButton::clicked, this, &SpcPanel::popoutRequested);
    connect(m_pBtnRebase, &QPushButton::clicked, this, [this] {
        if (!m_pStore || m_pCombo->currentIndex() < 0) return;
        m_pStore->recomputeBaseline(m_pStore->keys().value(m_pCombo->currentIndex()));
        refresh();
    });
    connect(m_pCombo, &QComboBox::currentIndexChanged, this, [this](int) { refresh(); });
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { refresh(); });

    // 20260913 ZJH 100 ms 跟着节流器的节奏拉一次
    m_timer.setInterval(100);
    connect(&m_timer, &QTimer::timeout, this, &SpcPanel::refresh);
    m_timer.start();
}

void SpcPanel::rebuildItemList() {
    if (!m_pStore) return;
    const QVector<SpcKey> vecKeys = m_pStore->keys();
    // 20260913 ZJH 只在序列集合变了时重建。每次 refresh 都重建的话，用户刚选的项会被立刻重置回第一项
    if (vecKeys.size() == m_nKeyCount) return;
    const QString strKeep = m_pCombo->currentText();
    m_pCombo->blockSignals(true);
    m_pCombo->clear();
    for (const SpcKey& k : vecKeys) m_pCombo->addItem(keyText(k));
    const int nIdx = m_pCombo->findText(strKeep);
    m_pCombo->setCurrentIndex(nIdx >= 0 ? nIdx : 0);
    m_pCombo->blockSignals(false);
    m_nKeyCount = static_cast<int>(vecKeys.size());
}

void SpcPanel::refresh() {
    if (!m_pStore) return;
    rebuildItemList();
    const QVector<SpcKey> vecKeys = m_pStore->keys();
    const int nIdx = m_pCombo->currentIndex();
    if (nIdx < 0 || nIdx >= vecKeys.size()) {
        m_pLblState->setText(QStringLiteral("暂无检查项数据"));
        return;
    }
    const SpcKey key = vecKeys.at(nIdx);
    const SpcSeries* pS = m_pStore->series(key);
    if (!pS) return;

    QVector<double> vecVals;
    vecVals.reserve(pS->vecPoints.size());
    for (const SpcPoint& p : pS->vecPoints) vecVals.push_back(p.dValue);

    // 20260913 ZJH 标红的点：对每个点回看它结尾的 15 点窗口是否命中规则。
    // 与 store 里判"要不要发信号"是两件事——那边只在跳变时发一次，这里**每个越界点都标**（设计 D-10）
    QSet<quint64> setBad;
    if (pS->bFrozen) {
        for (int i = 0; i < pS->vecPoints.size(); ++i) {
            const int nFrom = std::max(0, i - 14);
            QVector<double> vecWin;
            for (int k = nFrom; k <= i; ++k) vecWin.push_back(pS->vecPoints[k].dValue);
            if (!evaluateRules(vecWin, pS->limits, m_pStore->ruleMask()).isEmpty()) {
                setBad.insert(pS->vecPoints[i].nPartNo);
            }
        }
    }
    m_pChartI->setSpec(pS->dLsl, pS->dUsl);
    m_pChartI->setViolationPoints(setBad);
    m_pChartI->setData(pS->vecPoints, pS->limits, false);
    m_pChartMr->setViolationPoints({});
    m_pChartMr->setData(pS->vecPoints, pS->limits, true);

    const SpcCapability cap = computeCapability(vecVals, pS->limits, pS->dLsl, pS->dUsl);
    auto num = [](bool bHas, double d) { return bHas ? QString::number(d, 'f', 2) : QStringLiteral("—"); };
    m_pLblCap->setText(QStringLiteral("均值 %1 %2　σ %3　Cp %4　Cpk %5　Pp %6　Ppk %7")
                           .arg(QString::number(cap.dMean, 'f', 3), pS->strUnit,
                                QString::number(pS->limits.dSigmaWithin, 'f', 3),
                                num(cap.bHasCp, cap.dCp), num(cap.bHasCpk, cap.dCpk),
                                num(cap.bHasPp, cap.dPp), num(cap.bHasPpk, cap.dPpk)));

    QString strState = pS->bFrozen
        ? QStringLiteral("n %1　基线 %2 件（已冻结）").arg(pS->vecPoints.size()).arg(m_pStore->baseline())
        : QStringLiteral("基线中 %1/%2").arg(pS->vecPoints.size()).arg(m_pStore->baseline());
    if (cap.bOneSided) strState += QStringLiteral("　规格单边");
    if (pS->nInvalid > 0) strState += QStringLiteral("　无效点 %1").arg(pS->nInvalid);
    // 20260913 ZJH 设计 §9 的「工位/节点被删 → 下拉里标注已停更」：不另存状态，
    // 直接看最后一点的时间戳。5 秒没有新点就认为这条序列不再更新（产线最慢的节拍也远快于 5 秒）
    if (!pS->vecPoints.isEmpty()) {
        const qint64 nAgeUs = foundation::nowUs() - pS->vecPoints.last().nTsUs;
        if (nAgeUs > 5'000'000) strState += QStringLiteral("　已停更 %1 s").arg(nAgeUs / 1'000'000);
    }
    m_pLblState->setText(strState);
}

}
```

修改 `src/09界面/CMakeLists.txt`，在 `统计/SpcChart.cpp` 之后加 `统计/SpcPanel.h` 与 `统计/SpcPanel.cpp` 两行（注释：右栏 SPC 页签，含 Q_OBJECT）。

- [ ] **Step 2: 接进 RunWindow**

在 `RunWindow.h` 的私有成员区加：

```cpp
    // 20260913 ZJH H2 P2：SPC 存储与页签。store 接的是桥的 recordReady（每件都到），
    // **不是** onFlushed（那条每工位只留最新一条、100 ms 一次，会丢件）
    SpcStore* m_pSpcStore = nullptr;
    SpcPanel* m_pSpcPanel = nullptr;
```

并在文件顶部的前置声明区加 `class SpcStore; class SpcPanel;`。

在 `RunWindow.cpp` 构造函数里，右栏 `QTabWidget` 装完「参数」页之后加：

```cpp
    // 20260913 ZJH H2 P2：第四个页签。store 由本窗口持有（与窗口同生命周期），接线在 main.cpp
    m_pSpcStore = new SpcStore(50, 2000, this);
    m_pSpcPanel = new SpcPanel(m_pSpcStore, this);
    pTabs->addTab(m_pSpcPanel, QStringLiteral("SPC"));
    connect(m_pSpcPanel, &SpcPanel::popoutRequested, this, [this] {
        // 20260913 ZJH 弹出窗口复用同一个 store，只是另开一个面板实例看大图。
        // 用 WA_DeleteOnClose + 独立顶层窗口：关掉就没了，不必在本类里记一个指针
        SpcPanel* pBig = new SpcPanel(m_pSpcStore, nullptr);
        pBig->setAttribute(Qt::WA_DeleteOnClose);
        pBig->setWindowTitle(QStringLiteral("SPC 控制图"));
        pBig->resize(900, 600);
        pBig->show();
    });
```

并在 `RunWindow.h` 暴露一个给 `main.cpp` 接线的访问器：

```cpp
    SpcStore* spcStore() { return m_pSpcStore; }   // 20260913 ZJH main.cpp 用它把桥的 recordReady 接过来
```

在 `src/10应用/main.cpp` 里，紧挨既有的 `QObject::connect(&bridge, &SignalBridge::recordReady, &throttle, ...)` 那一行之后加：

```cpp
    // 20260913 ZJH H2 P2：SPC 接**桥**而不是节流器——节流器每工位只留最新一条、100 ms 刷一次，
    // 线速高于 10 件/秒会丢件，而 SPC 图漏件会少报违规（H2 设计 D-1）
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady,
                     window.spcStore(), &quartz::ui::SpcStore::onRecord);
```

- [ ] **Step 3: 编译并跑闸门**

Run: `cmake --build --preset debug`，然后 `.\scripts\run_tests.ps1`
Expected: 零警告；全量用例只增不减、0 失败

- [ ] **Step 4: GUI 冒烟看画面**

Run: `.\build\Debug\quartz.exe --solution recipes\default.json`，切到右栏「SPC」页签
Expected: 下拉里有六个检查项；选「找圆 · 直径」后 I 图出点、50 件后限线出现；底部能力数字有值

- [ ] **Step 5: 提交**

```bash
git add src/09界面/统计/SpcPanel.h src/09界面/统计/SpcPanel.cpp src/09界面/CMakeLists.txt src/09界面/运行画面/RunWindow.h src/09界面/运行画面/RunWindow.cpp src/10应用/main.cpp
git commit -m "feat(ui): H2 SPC 页签接进运行画面右栏，数据接桥不接节流器"
```

---

### Task 8: 顶栏判异提示

**Files:**
- Modify: `src/09界面/运行画面/TopBar.h`、`TopBar.cpp`
- Modify: `src/09界面/运行画面/RunWindow.cpp`

**Interfaces:**
- Consumes: Task 4 的 `SpcStore::violation`、Task 3 的 `spcRuleName`
- Produces: `void TopBar::showSpcHint(const QString& strText)`

- [ ] **Step 1: 加提示位**

在 `TopBar.h` 的公开方法区加：

```cpp
    // 20260913 ZJH H2 P2：SPC 判异提示。不弹框、不打断——操作员正在看零件，弹框会挡住画面；
    // 一条顶栏文字停留 8 秒后自己消失。判异不影响判定、不停线（用户 09-13 明确）
    void showSpcHint(const QString& strText);
```

在 `TopBar.h` 的私有成员区加 `QLabel* m_pLblSpc = nullptr;`（与既有的相机 chip 标签并列）；
在 `TopBar.cpp` 顶部补 `#include <QTimer>`（`singleShot` 要用），构造函数里把 `m_pLblSpc` 建出来
并 `addWidget` 到相机 chip 之后、缺省 `setVisible(false)`。实现：

```cpp
void TopBar::showSpcHint(const QString& strText) {
    m_pLblSpc->setText(strText);
    m_pLblSpc->setVisible(!strText.isEmpty());
    // 20260913 ZJH 8 秒后自动清掉：判异是"提个醒"，不是需要人去确认的报警（报警中心是 M3-T5）
    QTimer::singleShot(8000, this, [this] { m_pLblSpc->clear(); m_pLblSpc->setVisible(false); });
}
```

- [ ] **Step 2: 接线**

在 `RunWindow.cpp` 构造函数里 SPC 页签那一段之后加：

```cpp
    connect(m_pSpcStore, &SpcStore::violation, this,
            [this](const SpcKey& key, int nRule, quint64 nPartNo) {
                m_pTopBar->showSpcHint(QStringLiteral("SPC：%1 · %2 %3（件号 %4）")
                                           .arg(key.strNode, key.strItem,
                                                spcRuleName(static_cast<SpcRule>(nRule)))
                                           .arg(nPartNo));
            });
```

- [ ] **Step 3: 编译并冒烟**

Run: `cmake --build --preset debug --target quartz`，跑 12 s GUI 冒烟
Expected: 零警告；日志 0 条 `[ERROR]`

- [ ] **Step 4: 提交**

```bash
git add src/09界面/运行画面/TopBar.h src/09界面/运行画面/TopBar.cpp src/09界面/运行画面/RunWindow.cpp
git commit -m "feat(ui): H2 顶栏判异提示，8 秒自动消失、不打断"
```

---

### Task 9: 验收——合成漂移序列的截图核对与文档回填

**Files:**
- Create（本会话 scratchpad，跑完删）: `<scratchpad>/h2drive/CMakeLists.txt`、`main.cpp`
- Modify: 根 `CMakeLists.txt`（临时 `add_subdirectory`，跑完删掉并重新 configure 复核）
- Create: `docs/images/h2-spc-drift.png`
- Modify: `docs/superpowers/specs/2026-09-13-quartz-h2-spc-charts-design.md`（追加「实测结果」一节）
- Modify: `DEVLOG.md`

**Interfaces:**
- Consumes: 全部前序任务
- Produces: 无代码接口

- [ ] **Step 1: 写一次性驱动**

驱动程序构造一个 `SpcStore` 与 `SpcPanel`，喂一段**前 60 件平稳、之后线性漂移 40 件**的合成序列，
然后 `grabFramebuffer` 式截图（`QWidget::grab()`）存到 `docs/images/h2-spc-drift.png`：

```cpp
// 20260913 ZJH H2 验收驱动：合成"平稳 60 件 + 漂移 40 件"的序列，核对三件事——
// 限线冻结在前 50 件上（不跟着漂移走）、漂移段的点被标红、能力数字随漂移变差。
// 放在本会话 scratchpad 而不是项目内的 .tmp_test/：后者是全项目共享的，
// 并行会话按「任务结束删整个 .tmp_test/」收尾时会把这里正在用的驱动一起删掉
```

喂点用与 `TestSpcStore.cpp` 同样的 `makeRecord` 造法（值：前 60 件 `10.0 ± 0.1` 交替，
后 40 件 `10.0 + (i-60)*0.03`）。

- [ ] **Step 2: 跑驱动并人眼核对截图**

Expected: I 图上前 60 点在限内、后段穿出 UCL 并标红；MR 图平稳；能力数字条 Cpk 明显低于 Pp/Ppk 之外的初值

- [ ] **Step 3: 回填设计文档与 DEVLOG**

在设计文档追加「§14 实测结果」：闸门数字、截图路径、已知限制。
`DEVLOG.md` 按既有格式加一条（时间、修改文件、修改类型、修改内容、关联功能）。

- [ ] **Step 4: 清理临时行并跑完整闸门**

Run: 删掉根 `CMakeLists.txt` 的临时 `add_subdirectory`（**用编辑器精确删，不要 `git checkout --`**，
那会连带抹掉别人未提交的改动）→ `cmake --preset vs2026` → `cmake --build --preset debug` →
`.\scripts\run_tests.ps1` → 无头 `--frames 20 --fps 20` → 12 s GUI 冒烟
Expected: 零警告；全量用例 0 失败；`pass=20 result=ok`；冒烟 0 条 `[ERROR]`

- [ ] **Step 5: 提交**

```bash
git add docs/images/h2-spc-drift.png docs/superpowers/specs/2026-09-13-quartz-h2-spc-charts-design.md DEVLOG.md
git commit -m "docs: H2 验收——合成漂移序列截图、实测结果与开发记录"
```
