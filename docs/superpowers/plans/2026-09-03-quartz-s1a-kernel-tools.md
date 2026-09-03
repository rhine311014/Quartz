# Quartz S1-a 内核与算子 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让 Quartz 第一次能检测真实零件：五个算子 DLL（图像源、形状匹配、找圆、卡尺、判定）串成链，SimCamera 回放 HALCON 自带的 brake_disk 图，无头模式跑缺省方案 20 条记录全部通过；记录持帧并带检查项与叠加图元，桥与节流器把它们送到界面（界面控件本身在 S1-b）。

**Architecture:** abi 保持 v2，新增的检查项/叠加/路径助手全是 header-only；算子只链 `quartz_abi`，每个算子一个 DLL；`StationRunner` 在发布前把帧（`FramePtr`）与显示包（图元/检查项/节点状态）装进 `RunRecord`；`SignalBridge` 把整条记录 queued 到主线程，`DisplayThrottle` 每工位只留最新一条；`Solution` 新增 `cameras` 段，装配器按它配置每台 SimCamera（文件夹回放）。

**Tech Stack:** C++20 / VS 2026（MSVC 14.52）/ CMake preset `vs2026`（构建预设 `debug`）/ Qt 6.10.1 msvc2022_64（内核只用 Core，界面 Widgets）/ HALCON 26.05 Progress XL（`HC_LARGE_IMAGES`）/ doctest

**Spec:** `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`（§2–§5、§7；§6 界面归 S1-b）；上位 `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`

## Global Constraints

- 编译：`/W4 /permissive- /utf-8`，零警告；全局定义 `HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN`；`cmake --build --preset debug` 全量（`quartz`、`quartz_tests`、全部算子 DLL）
- abi：`kAbiVersion == 2` 不变；不改 `abi/` 下任何已有结构的布局与导出符号；本切片新增的 `CheckItem.h`、`Overlay.h`、`PathExpand.h` 都是 header-only，只加进 `abi/CMakeLists.txt` 的源文件清单
- 算子：目录 `src/06检测工具/<序号名字>/`，用 `quartz_add_tool_plugin(quartz_tool_<name> SOURCES …)`，只链 `quartz_abi`（经它可见 foundation 的 `Paths.h`/`Clock.h`）；`run()` 全程 `try/catch (HalconCpp::HException&)` 转 `Failed`，绝不抛；每轮开头清本节点 `ok/items/overlay`；`typeName()` 定了不改；插件里不用 `QZ_LOG*`（宿主日志不属于算子），错误走 `ctx.strError`
- 结果表键名（spec §2.1）：`节点.ok`（bool×1）、`节点.items`（`CheckItem::toVariant()` 列表）、`节点.overlay`（`OverlayItem::toVariant()` 列表）、`节点.base`（HHomMat2D）；限值 `±1e9` 视为不限；ROI 参数形状写在 `ParamSpec::lstEnumText[0]`（`rect1`/`rect2`/`circle`）
- HALCON C++ 调用：计划里的 `HalconCpp` 方法名与参数顺序按 26.05 的 `include/halconcpp/*.h` 实际重载为准；与计划有出入时按头文件改，报告写明，不算偏离
- 命名：camelCase；成员 `m_`、静态 `s_`、全局 `g_`；类型前缀 `n/d/f/b/str/p/vec/map/ho/ht`；与 JSON 键一一对应的 DTO 公开成员沿用键名（`src/01视觉内核/README.md` 已写的例外）
- 注释：新注释以执行当天日期开头（`YYYYMMDD ZJH`，本计划示例写 `20260903`，实施者按当天改），解释为什么
- 记录：每次提交前在 `DEVLOG.md` 的当日段顶部加条目（`HH:MM - 概述`，概述 ≤ 15 字）；日期段不存在就新建（最新在上）
- 测试：doctest 单 exe；过滤验证一律 `-sf="*Test<文件>*"`；全量三遍 `build\Debug\quartz_tests.exe`；`scripts\run_tests.ps1` 末行 `RESULT total=N passed=N failed=0` 是判据；`%TEMP%` 无 `quartz_*` 残留；测试计数 99 → 101 → 103 → 104 → 105 → 106 → 109 → 111 → 113 → 114
- 记录持帧：谁囤 `RunRecord` 谁占池块——测试里的 Collector 存记录前 `rec.pFrame.reset()`；无头 Tally 只聚合
- 提交：每个任务一个提交（Task 9 允许两个），只 `git add` 本任务改的具体路径，结尾 `Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>`；不推送

---

## 文件结构

| 路径 | 职责 | 任务 |
|---|---|---|
| `src/01视觉内核/abi/CheckItem.h`、`Overlay.h`、`PathExpand.h`（新）、`ParamSpec.h`（注释）、`abi/CMakeLists.txt` | 检查项、叠加图元、`${ENV}` 展开与相对路径解析 | T1 |
| `src/01视觉内核/Station.h/.cpp`、`StationRunner.cpp`、`LogThrottle.h`（新）、`FlowEngine.h/.cpp`、`01视觉内核/CMakeLists.txt` | `budgetMs` → `nDeadlineUs`；非 Ok 节点日志节流 | T2 |
| `src/03相机/SimCamera.h/.cpp` | 文件夹回放：扫描、自然序、读图转灰度、循环/停流、软触发逐张 | T3 |
| `src/01视觉内核/DisplayPack.h`（新）、`RunRecord.h`、`StationRunner.h/.cpp`、`src/10应用/SolutionAssembler.cpp`、`src/10应用/HeadlessRunner.cpp` | 记录持帧 `pFrame`、`bOk`、显示包打包；池块数按工位数加；无头 `pass=` | T4 |
| `src/07适配层/RecordView.h`（新）、`SignalBridge.h/.cpp`、`DisplayThrottle.h/.cpp`（新）、`src/09界面/运行画面/MainWindow.h/.cpp`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt` | 桥改传整条记录；节流器；S0-b3 工位行改吃节流器输出 | T5 |
| `src/06检测工具/01图像源/*`、`06判定/*`、`06检测工具/CMakeLists.txt` | 图像源与判定算子 | T6 |
| `src/06检测工具/02形状匹配/*` | 形状匹配算子（训练链、模型持久化） | T7 |
| `src/06检测工具/03卡尺/*`、`04找圆/*` | 卡尺与找圆算子 | T8 |
| `src/01视觉内核/Solution.h/.cpp`、`src/10应用/SolutionAssembler.h/.cpp`、`recipes/default.json`（新）、`src/10应用/CMakeLists.txt` | 方案 `cameras` 段；装配器按方案配相机；缺省方案入库并拷到构建目录 | T9 |
| `src/tests/*.cpp`、`src/tests/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt` | 每任务的测试 | T1–T9 |
| `docs/验收记录-S1a.md`（新）、`README.md`、`HANDOFF.md`、`DEVLOG.md`、各目录 `README.md` | 收尾 | T10 |

## 各任务的接口约定（实施者只看本任务时的对照表）

- T1 产出：`quartz::abi::CheckItem{strNode,strName,strSource,dValue,dMin,dMax,strUnit,bOk; toVariant(); static fromVariant(); static unlimited(double)}`；`quartz::abi::OverlayItem{strNode,kind,color,pts,dRow,dCol,dRadius,strText; toVariant(); static fromVariant()}`；`enum class OverlayKind{Polyline,Circle,Rect,Text}`；`enum class OverlayColor{Ok,Ng,Info}`；`QString quartz::abi::expandEnv(const QString&)`；`QString quartz::abi::resolveRecipePath(const QString&)`；键名常量 `kFieldOk="ok"`、`kFieldItems="items"`、`kFieldOverlay="overlay"`、`kFieldBase="base"`
- T2 产出：`StationDef::nBudgetMs`（JSON `budgetMs`）；`quartz::vision::LogThrottle{bool shouldLog(const QString& strKey, int nState, qint64 nNowUs, int* pSuppressed)}`；`FlowInstance::throttle`
- T3 产出：`SimCameraConfig::strFolder/bLoop/nStartIndex`；`SimCamera::fileCount()`；特征 `Folder`/`Loop`/`StartIndex`
- T4 产出：`quartz::vision::NodeBrief`、`DisplayPack`；`RunRecord::bOk/pFrame/pDisplay`；`SolutionAssembler` 池块数；无头输出 `station … pass=N`
- T5 产出：`quartz::ui::RecordView`；`SignalBridge::recordReady(const RecordView&)`；`quartz::ui::StationCounters`；`DisplayThrottle{onRecord(const RecordView&); flushed(const QString&, const RecordView&, const StationCounters&); setPeriodMs(int)}`
- T6/T7/T8 产出：算子类型名 `ImageSource`、`Judge`、`ShapeMatch`、`Caliper`、`FindCircle`，参数键与输出字段按 spec §3
- T9 产出：`Solution::cameras`（`QJsonObject`，相机名 → `{folder, loop, fps, width, height, startIndex}`）；`SolutionAssembler::build` 按它配相机；`recipes/default.json`

---
### Task 1: abi header-only 助手——检查项、叠加图元、路径展开

**Files:**
- Create: `src/01视觉内核/abi/CheckItem.h`、`src/01视觉内核/abi/Overlay.h`、`src/01视觉内核/abi/PathExpand.h`
- Modify: `src/01视觉内核/abi/ParamSpec.h`（Roi 形状约定注释）、`src/01视觉内核/abi/CMakeLists.txt`（源文件清单）
- Test: `src/tests/TestResultTable.cpp`（追加 2 个用例）

**Interfaces:**
- Consumes: `abi::ResultTable::setScalar/scalar`（既有）、`foundation::Paths::recipes()`（既有，经 abi 传递可见）
- Produces: `CheckItem`、`OverlayItem`、`OverlayKind`、`OverlayColor`、`checkItemsToList/checkItemsFromList`、`overlaysToList/overlaysFromList`、`expandEnv`、`resolveRecipePath`、键名常量 `kFieldOk/kFieldItems/kFieldOverlay/kFieldBase`

- [ ] **Step 1: 写失败的测试**

在 `src/tests/TestResultTable.cpp` 末尾追加（文件顶部 `#include` 区加 `#include "CheckItem.h"`、`#include "Overlay.h"`、`#include "PathExpand.h"`、`#include "Paths.h"`、`#include <QDir>`、`#include <cmath>`）：

```cpp
TEST_CASE("CheckItem/OverlayItem: toVariant/fromVariant 往返，经 ResultTable 标量表存取") {
    using namespace quartz::abi;
    CheckItem item;
    item.strName = "直径"; item.strSource = "找圆.diameter"; item.dValue = 42.5; item.dMin = 40.0; item.dMax = 44.0; item.strUnit = "px"; item.bOk = true;
    CheckItem unlimited;
    unlimited.strName = "分数"; unlimited.strSource = "形状匹配.score"; unlimited.dValue = 0.9; unlimited.dMin = 0.7;   // dMax 缺省 1e9 = 不限
    ResultTable table;
    table.setScalar("找圆", kFieldItems, checkItemsToList({item, unlimited}));
    const QVector<CheckItem> back = checkItemsFromList(table.scalar("找圆.items"));
    REQUIRE(back.size() == 2);
    CHECK(back[0].strName == "直径");
    CHECK(back[0].strSource == "找圆.diameter");
    CHECK(back[0].dValue == doctest::Approx(42.5));
    CHECK(back[0].dMin == doctest::Approx(40.0));
    CHECK(back[0].strUnit == "px");
    CHECK(back[0].bOk);
    CHECK(CheckItem::unlimited(back[1].dMax));
    CHECK_FALSE(CheckItem::unlimited(back[1].dMin));
    CHECK(CheckItem::inRange(42.5, 40.0, 44.0));
    CHECK_FALSE(CheckItem::inRange(45.0, 40.0, 44.0));
    CHECK(CheckItem::inRange(123456.0, -1e9, 1e9));                 // 不限
    CHECK_FALSE(CheckItem::inRange(std::nan(""), -1e9, 1e9));      // 20260903 ZJH NaN 永远不在范围内：量不到就是不合格
    OverlayItem poly;
    poly.kind = OverlayKind::Polyline; poly.color = OverlayColor::Ok; poly.pts = {QPointF(1.5, 2.5), QPointF(3.0, 4.0)};
    OverlayItem circle;
    circle.kind = OverlayKind::Circle; circle.color = OverlayColor::Ng; circle.dRow = 10; circle.dCol = 20; circle.dRadius = 5;
    OverlayItem text;
    text.kind = OverlayKind::Text; text.color = OverlayColor::Info; text.pts = {QPointF(7, 8)}; text.strText = "OK";
    table.setScalar("找圆", kFieldOverlay, overlaysToList({poly, circle, text}));
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("找圆.overlay"));
    REQUIRE(ov.size() == 3);
    CHECK(ov[0].kind == OverlayKind::Polyline);
    CHECK(ov[0].color == OverlayColor::Ok);
    REQUIRE(ov[0].pts.size() == 2);
    CHECK(ov[0].pts[1] == QPointF(3.0, 4.0));
    CHECK(ov[1].kind == OverlayKind::Circle);
    CHECK(ov[1].dRadius == doctest::Approx(5.0));
    CHECK(ov[2].strText == "OK");
    CHECK(ov[2].pts.first() == QPointF(7, 8));
    CHECK(OverlayItem::fromVariant(QVariantMap()).kind == OverlayKind::Polyline);   // 空 map 不崩，取缺省
}

TEST_CASE("PathExpand: ${ENV} 展开、未设置的保留原样、相对路径落到 recipes 目录") {
    using namespace quartz::abi;
    qputenv("QZ_PATHEXPAND_TEST", "E:/somewhere");
    CHECK(expandEnv("${QZ_PATHEXPAND_TEST}/images") == "E:/somewhere/images");
    CHECK(expandEnv("plain/path") == "plain/path");
    CHECK(expandEnv("${QZ_PATHEXPAND_UNSET_XYZ}/a") == "${QZ_PATHEXPAND_UNSET_XYZ}/a");   // 20260903 ZJH 未设置就保留，让错误看得见
    qunsetenv("QZ_PATHEXPAND_TEST");
    CHECK(resolveRecipePath("assets/工位1/形状匹配.shm") == quartz::foundation::Paths::recipes() + "/assets/工位1/形状匹配.shm");
    CHECK(resolveRecipePath("E:/abs/x.png") == "E:/abs/x.png");
    CHECK(resolveRecipePath("") == "");
}
```

- [ ] **Step 2: 跑测试确认编译失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译错误——找不到 `CheckItem.h` 等头文件。

- [ ] **Step 3: 写 `abi/CheckItem.h`**

```cpp
#pragma once
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <cmath>

namespace quartz::abi {

// 20260903 ZJH 结果表键名约定（S1 设计 §2.1）：所有算子共用这四个字段名，清单/判定/界面按它们找，不猜
inline constexpr const char* kFieldOk      = "ok";        // bool ×1：本节点判定
inline constexpr const char* kFieldItems   = "items";     // CheckItem 列表
inline constexpr const char* kFieldOverlay = "overlay";   // OverlayItem 列表
inline constexpr const char* kFieldBase    = "base";      // HHomMat2D：基准坐标系（S0-b3 已定）

// 20260903 ZJH 检查项：一条「实测值对限值」的判定，算子产出、判定算子汇总、界面列表显示。header-only，
// 不进 abi 的导出表与结构布局（kAbiVersion 保持 2）。存进 ResultTable 时用 toVariant() 变成 QVariantMap，
// 键名固定，两边都不手写字符串
struct CheckItem {
    QString strNode;        // 打包时由工位线程填，算子留空
    QString strName;        // 显示名，如「直径」
    QString strSource;      // 节点.字段，如「找圆.diameter」
    double  dValue = 0.0;
    double  dMin = -1e9;    // 20260903 ZJH ±1e9 视为不限：Double 参数没有「空」，用哨兵而不是另加一个 bool
    double  dMax = 1e9;
    QString strUnit;
    bool    bOk = false;

    static bool unlimited(double d) { return d <= -1e9 || d >= 1e9; }
    // 20260903 ZJH NaN 永远不在范围内：卡尺量不到边、找圆拟合失败时 value 是 NaN，必须判不合格而不是「没有限值就合格」
    static bool inRange(double dValue, double dMin, double dMax) {
        if (std::isnan(dValue)) return false;
        if (!unlimited(dMin) && dValue < dMin) return false;
        if (!unlimited(dMax) && dValue > dMax) return false;
        return true;
    }
    QVariantMap toVariant() const {
        QVariantMap m;
        m.insert(QStringLiteral("name"), strName);
        m.insert(QStringLiteral("source"), strSource);
        m.insert(QStringLiteral("value"), dValue);
        m.insert(QStringLiteral("min"), dMin);
        m.insert(QStringLiteral("max"), dMax);
        m.insert(QStringLiteral("unit"), strUnit);
        m.insert(QStringLiteral("ok"), bOk);
        return m;
    }
    static CheckItem fromVariant(const QVariantMap& m) {
        CheckItem it;
        it.strName = m.value(QStringLiteral("name")).toString();
        it.strSource = m.value(QStringLiteral("source")).toString();
        it.dValue = m.value(QStringLiteral("value"), 0.0).toDouble();
        it.dMin = m.value(QStringLiteral("min"), -1e9).toDouble();
        it.dMax = m.value(QStringLiteral("max"), 1e9).toDouble();
        it.strUnit = m.value(QStringLiteral("unit")).toString();
        it.bOk = m.value(QStringLiteral("ok"), false).toBool();
        return it;
    }
};

inline QVariantList checkItemsToList(const QVector<CheckItem>& vec) {
    QVariantList lst;
    for (const CheckItem& it : vec) lst.push_back(it.toVariant());
    return lst;
}
inline QVector<CheckItem> checkItemsFromList(const QVariantList& lst) {
    QVector<CheckItem> vec;
    for (const QVariant& v : lst) vec.push_back(CheckItem::fromVariant(v.toMap()));
    return vec;
}

}
```

- [ ] **Step 4: 写 `abi/Overlay.h`**

```cpp
#pragma once
#include <QPointF>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

namespace quartz::abi {

enum class OverlayKind  { Polyline, Circle, Rect, Text };
enum class OverlayColor { Ok, Ng, Info };   // 20260903 ZJH 语义色不是 RGB：界面定绿/红/青，算子只说「这是通过的还是不通过的」

// 20260903 ZJH 叠加图元（S1 设计 §2.3）：算子在 run() 里把 XLD 轮廓用 get_contour_xld 抽成点序列放进来，主线程永远看不到
// HALCON 对象；坐标是原图像素坐标（col = x, row = y）。header-only，不进 abi 导出表（kAbiVersion 保持 2）
struct OverlayItem {
    QString          strNode;                          // 打包时填
    OverlayKind      kind = OverlayKind::Polyline;
    OverlayColor     color = OverlayColor::Info;
    QVector<QPointF> pts;                              // Polyline：顶点序列；Rect：左上、右上、右下、左下；Text：锚点
    double           dRow = 0.0, dCol = 0.0, dRadius = 0.0;   // Circle
    QString          strText;                          // Text

    QVariantMap toVariant() const {
        QVariantMap m;
        m.insert(QStringLiteral("type"), static_cast<int>(kind));
        m.insert(QStringLiteral("color"), static_cast<int>(color));
        QVariantList lstPts;   // 20260903 ZJH 扁平 [x0,y0,x1,y1,…]：QVariantList 装 double 最省事，不依赖 QPointF 的元类型
        for (const QPointF& p : pts) { lstPts.push_back(p.x()); lstPts.push_back(p.y()); }
        m.insert(QStringLiteral("pts"), lstPts);
        m.insert(QStringLiteral("row"), dRow);
        m.insert(QStringLiteral("col"), dCol);
        m.insert(QStringLiteral("radius"), dRadius);
        m.insert(QStringLiteral("text"), strText);
        return m;
    }
    static OverlayItem fromVariant(const QVariantMap& m) {
        OverlayItem it;
        it.kind = static_cast<OverlayKind>(m.value(QStringLiteral("type"), 0).toInt());
        it.color = static_cast<OverlayColor>(m.value(QStringLiteral("color"), 2).toInt());
        const QVariantList lstPts = m.value(QStringLiteral("pts")).toList();
        for (int i = 0; i + 1 < lstPts.size(); i += 2) it.pts.push_back(QPointF(lstPts[i].toDouble(), lstPts[i + 1].toDouble()));
        it.dRow = m.value(QStringLiteral("row"), 0.0).toDouble();
        it.dCol = m.value(QStringLiteral("col"), 0.0).toDouble();
        it.dRadius = m.value(QStringLiteral("radius"), 0.0).toDouble();
        it.strText = m.value(QStringLiteral("text")).toString();
        return it;
    }
};

inline QVariantList overlaysToList(const QVector<OverlayItem>& vec) {
    QVariantList lst;
    for (const OverlayItem& it : vec) lst.push_back(it.toVariant());
    return lst;
}
inline QVector<OverlayItem> overlaysFromList(const QVariantList& lst) {
    QVector<OverlayItem> vec;
    for (const QVariant& v : lst) vec.push_back(OverlayItem::fromVariant(v.toMap()));
    return vec;
}

}
```

- [ ] **Step 5: 写 `abi/PathExpand.h`**

```cpp
#pragma once
#include "Paths.h"
#include <QDir>
#include <QRegularExpression>
#include <QString>

namespace quartz::abi {

// 20260903 ZJH 路径里的 ${NAME} 换成环境变量（S1 设计 §4.1）：缺省方案用 ${HALCONEXAMPLES}/images/brake_disk 指向 HALCON
// 自带的图，不把别人机器上的绝对路径写进仓库。未设置的变量**保留原样**而不是换成空串——换成空串会得到一个看似合法、
// 实际指向别处的路径，错误被藏起来；保留 ${…} 让后面的「目录不存在」报错里直接看见是哪个变量没设
inline QString expandEnv(const QString& strIn) {
    static const QRegularExpression s_re(QStringLiteral("\\$\\{([A-Za-z_][A-Za-z0-9_]*)\\}"));
    QString strOut = strIn;
    int nOffset = 0;
    QRegularExpressionMatch m = s_re.match(strOut, nOffset);
    while (m.hasMatch()) {
        const QByteArray baName = m.captured(1).toUtf8();
        if (qEnvironmentVariableIsSet(baName.constData())) {
            const QString strVal = qEnvironmentVariable(baName.constData());
            strOut.replace(m.capturedStart(0), m.capturedLength(0), strVal);
            nOffset = m.capturedStart(0) + strVal.size();
        } else {
            nOffset = m.capturedEnd(0);
        }
        m = s_re.match(strOut, nOffset);
    }
    return strOut;
}

// 20260903 ZJH 方案里的相对路径一律相对 recipes 目录（spec §5.6「模板/标定/模型只存相对路径」）：算子拿到 modelFile
// 这类参数先过这里；绝对路径与空串原样返回
inline QString resolveRecipePath(const QString& strIn) {
    const QString strExpanded = expandEnv(strIn);
    if (strExpanded.isEmpty() || !QDir::isRelativePath(strExpanded)) return strExpanded;
    return quartz::foundation::Paths::recipes() + QLatin1Char('/') + strExpanded;
}

}
```

- [ ] **Step 6: `ParamSpec.h` 加 Roi 形状约定注释，`abi/CMakeLists.txt` 加三个头文件**

`ParamSpec.h` 在 `enum class ParamType` 那行上面加：

```cpp
// 20260903 ZJH Roi 类型的值是 JSON 对象，形状写在 ParamSpec::lstEnumText[0]（S1 设计 §2.4；abi 不加字段、不升版）：
//   "rect1"  → {"r1","c1","r2","c2"}（轴对齐矩形）
//   "rect2"  → {"row","col","phi","len1","len2"}（旋转矩形，phi 弧度）
//   "circle" → {"row","col","radius"}
// 属性表与 HalconView 按它选编辑器；算子的 Params 类按它解析
```

`abi/CMakeLists.txt` 的 `add_library(quartz_abi SHARED` 清单里 `ICalibView.h` 之后加：

```cmake
    # 20260903 ZJH S1 的 header-only 助手：不进导出表，不改布局，kAbiVersion 保持 2
    CheckItem.h
    Overlay.h
    PathExpand.h
```

- [ ] **Step 7: 编译并跑测试**

Run: `cmake --build --preset debug --target quartz_tests` 然后 `build\Debug\quartz_tests.exe -sf="*TestResultTable*"` ×3，再全量 ×1
Expected: 零警告；过滤 5/5；全量 `test cases: 101 | 101 passed | 0 failed | 0 skipped`。

- [ ] **Step 8: DEVLOG 与提交**

DEVLOG 当日段顶部：

```
### HH:MM - S1-a Task 1：abi 检查项/叠加/路径助手
- **修改文件**: `src/01视觉内核/abi/CheckItem.h`, `src/01视觉内核/abi/Overlay.h`, `src/01视觉内核/abi/PathExpand.h`, `src/01视觉内核/abi/ParamSpec.h`, `src/01视觉内核/abi/CMakeLists.txt`, `src/tests/TestResultTable.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 结果表键名常量、CheckItem/OverlayItem 及其 QVariantMap 往返、${ENV} 展开与相对 recipes 路径解析；Roi 形状约定写进 ParamSpec.h 注释；两个用例；abi 保持 v2
- **关联功能**: 视觉内核 abi（S1 设计 §2）
```

```powershell
git add "src/01视觉内核/abi/CheckItem.h" "src/01视觉内核/abi/Overlay.h" "src/01视觉内核/abi/PathExpand.h" "src/01视觉内核/abi/ParamSpec.h" "src/01视觉内核/abi/CMakeLists.txt" src/tests/TestResultTable.cpp DEVLOG.md
git commit -m "feat(abi): 检查项、叠加图元与路径展开 header-only 助手

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---
### Task 2: 工位节拍预算 `budgetMs` 与非 Ok 节点日志节流

**Files:**
- Create: `src/01视觉内核/LogThrottle.h`
- Modify: `src/01视觉内核/Station.h`、`Station.cpp`、`StationRunner.cpp`（`runOne` 填截止）、`abi/RunContext.h`（注释）、`FlowEngine.h`（`FlowInstance::throttle`）、`FlowEngine.cpp`（节流）、`01视觉内核/CMakeLists.txt`、`src/06检测工具/00模板/TemplateTool.cpp`（睡眠循环查 `deadlinePassed()`）
- Test: `src/tests/TestFlowEngine.cpp`（+1：LogThrottle）、`src/tests/TestStationRunner.cpp`（+1：预算超时）

**Interfaces:**
- Consumes: `abi::ToolContext::deadlinePassed()`、`abi::RunContext::nDeadlineUs`（既有）
- Produces: `StationDef::nBudgetMs`（JSON `budgetMs`，缺省 0=不限，< 0 拒绝）；`quartz::vision::LogThrottle`；`FlowInstance::throttle`

- [ ] **Step 1: 写失败的测试（LogThrottle）**

`src/tests/TestFlowEngine.cpp` 顶部加 `#include "LogThrottle.h"`，末尾追加：

```cpp
TEST_CASE("LogThrottle: 同键同状态窗口内只放行一条，状态变化立即放行，恢复 Ok 报一次并带略过计数") {
    quartz::vision::LogThrottle th(5'000'000);   // 5 s 窗口
    int nSup = -1;
    CHECK(th.shouldLog("卡尺", 4, 1'000'000, &nSup));        // 第一条 Failed：放行
    CHECK(nSup == 0);
    CHECK_FALSE(th.shouldLog("卡尺", 4, 2'000'000, &nSup));  // 1 s 后同状态：压住
    CHECK_FALSE(th.shouldLog("卡尺", 4, 3'000'000, &nSup));
    CHECK(th.shouldLog("卡尺", 2, 3'500'000, &nSup));        // 状态变了（BadInput）：立即放行，带上略过的 2 条
    CHECK(nSup == 2);
    CHECK_FALSE(th.shouldLog("卡尺", 2, 4'000'000, &nSup));
    CHECK(th.shouldLog("卡尺", 2, 9'000'000, &nSup));        // 窗口到期：放行，略过 1 条
    CHECK(nSup == 1);
    CHECK(th.shouldLog("找圆", 4, 9'000'000, &nSup));        // 不同键互不影响
    CHECK(nSup == 0);
    CHECK_FALSE(th.shouldLog("卡尺", 2, 9'500'000, &nSup));
    CHECK(th.noteOk("卡尺", &nSup));                         // 恢复 Ok：报一次，期间略过 1 条
    CHECK(nSup == 1);
    CHECK_FALSE(th.noteOk("卡尺", &nSup));                   // 一直 Ok：不报
    CHECK_FALSE(th.noteOk("从没坏过", &nSup));
    CHECK(th.shouldLog("卡尺", 4, 9'600'000, &nSup));        // 恢复后再坏：立即放行（窗口从头算）
    CHECK(nSup == 0);
}
```

- [ ] **Step 2: 写失败的测试（预算超时）**

`src/tests/TestStationRunner.cpp` 末尾追加（`ToolStatus` 已 `using namespace quartz::abi`）：

```cpp
TEST_CASE("StationRunner: budgetMs 节拍预算超时，算子在长循环里看 deadlinePassed 返回 Timeout") {
    REQUIRE(HalconEngine::init(nullptr));
    StationDef def = templateStation("工位F", TriggerMode::Continuous);
    def.nBudgetMs = 20;                                                     // 20260903 ZJH 20 ms 预算
    def.flow.nodes[0].params.set("delayMs", 60);                            // 算子要睡 60 ms，必超
    StationRunner runner(def, templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE(runner.start(&strErr));
    CamFeed feed(50.0, false);
    feed.feed(runner);
    REQUIRE(waitCount(col, 3, 3000));
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    const RunRecord first = col.at(0);                                      // 20260903 ZJH 读第一条，不读最后一条（Ruling 6 的教训）
    REQUIRE(first.report.nodes.size() == 1);
    CHECK(first.report.nodes[0].status == ToolStatus::Timeout);
    CHECK(first.report.nodes[0].nUs >= 15000);                              // 至少跑到了预算附近
    CHECK(first.report.nodes[0].nUs < 55000);                               // 没睡满 60 ms：在循环里提前退出
    CHECK_FALSE(first.report.bOk);
    CHECK(runner.stats().nNotOk >= 1);
    // 20260903 ZJH JSON 往返：budgetMs 写出、读回、缺省 0、负数拒绝
    QJsonObject o = def.toJson();
    CHECK(o.value("budgetMs").toInt() == 20);
    StationDef back;
    REQUIRE(back.fromJson(o, &strErr));
    CHECK(back.nBudgetMs == 20);
    o.remove("budgetMs");
    REQUIRE(back.fromJson(o, &strErr));
    CHECK(back.nBudgetMs == 0);
    o.insert("budgetMs", -5);
    CHECK_FALSE(back.fromJson(o, &strErr));
    CHECK(strErr.contains("budgetMs"));
}
```

- [ ] **Step 3: 跑测试确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译错误（`LogThrottle.h` 不存在、`nBudgetMs` 不是成员）。

- [ ] **Step 4: 写 `src/01视觉内核/LogThrottle.h`**

```cpp
#pragma once
#include <QHash>
#include <QString>
#include <QtGlobal>

namespace quartz::vision {

// 20260903 ZJH 非 Ok 节点的日志节流（S0-b3 遗留 6 / 终审建议 3）：S1 起判定算子返回非 Ok 是**正常业务结果**（NG 件），
// 30 fps 的 NG 批次每秒 30 条 Warn 会把 Logger 队列刷满、真正的告警被 droppedCount 吞掉。规则：同一键同一状态在窗口内
// 只放行一条，期间计数；状态一变立即放行并带上略过数；恢复 Ok 报一次「恢复」。不加锁：一个 FlowInstance 只被一条工位
// 线程用
class LogThrottle {
public:
    explicit LogThrottle(qint64 nWindowUs = 5'000'000) : m_nWindowUs(nWindowUs) {}

    // 返回 true 表示该记这一条；*pSuppressed 是上一条放行之后被压住的条数
    bool shouldLog(const QString& strKey, int nState, qint64 nNowUs, int* pSuppressed) {
        Entry& e = m_map[strKey];
        const bool bStateChanged = !e.bBad || e.nState != nState;
        const bool bExpired = nNowUs - e.nLastLogUs >= m_nWindowUs;
        if (bStateChanged || bExpired) {
            if (pSuppressed) *pSuppressed = e.nSuppressed;
            e.bBad = true;
            e.nState = nState;
            e.nLastLogUs = nNowUs;
            e.nSuppressed = 0;
            return true;
        }
        ++e.nSuppressed;
        if (pSuppressed) *pSuppressed = e.nSuppressed;
        return false;
    }

    // 节点这一轮 Ok：之前坏过就返回 true（记一条「恢复」，*pSuppressed 是坏的期间被压住的条数），并清状态
    bool noteOk(const QString& strKey, int* pSuppressed) {
        const auto it = m_map.find(strKey);
        if (it == m_map.end() || !it->bBad) { if (pSuppressed) *pSuppressed = 0; return false; }
        if (pSuppressed) *pSuppressed = it->nSuppressed;
        m_map.erase(it);
        return true;
    }

private:
    struct Entry { bool bBad = false; int nState = 0; qint64 nLastLogUs = 0; int nSuppressed = 0; };
    QHash<QString, Entry> m_map;
    qint64                m_nWindowUs;
};

}
```

- [ ] **Step 5: `StationDef` 加 `nBudgetMs`**

`Station.h` 在 `int nHeartbeatMs = 2000;` 之后加：

```cpp
    // 20260903 ZJH S1 节拍预算（JSON 可选键 budgetMs，工位级，缺省 0 = 不限）：runOne 组 RunContext 时填 nDeadlineUs =
    // nowUs + budgetMs，引擎在节点间查、算子在长循环里查 deadlinePassed()。S0-b3 终审 M2 指出这个 abi 字段没有生产写入方，
    // 这里就是那个写入方。与 heartbeatMs 的关系：预算是「一轮该多快」，心跳是「多久没喂狗算失联」，前者应明显小于后者
    int         nBudgetMs = 0;
```

`Station.cpp`：`s_lstKnown` 末尾加 `QStringLiteral("budgetMs")`；`heartbeatMs` 校验之后加：

```cpp
    nBudgetMs = o.value(QStringLiteral("budgetMs")).toInt(0);
    if (nBudgetMs < 0) { if (pErr) *pErr = QStringLiteral("工位 %1：budgetMs 不得为负（当前 %2）").arg(strName).arg(nBudgetMs); return false; }
```

`toJson()` 在 `heartbeatMs` 那行之后加 `o.insert(QStringLiteral("budgetMs"), nBudgetMs);`。

- [ ] **Step 6: `runOne` 填截止；`RunContext.h` 注释改口**

`StationRunner.cpp` 的 `runOne` 里 `rc.nRunSeq = …;` 之后加：

```cpp
    // 20260903 ZJH S1：节拍预算进截止时间（S0-b3 终审 M2 的生产写入方）。0 = 不限，引擎与算子都按 nDeadlineUs > 0 判断
    rc.nDeadlineUs = m_def.nBudgetMs > 0 ? foundation::nowUs() + static_cast<qint64>(m_def.nBudgetMs) * 1000 : 0;
```

`abi/RunContext.h` 里那段「终审 M2：S0-b3 没有生产写入方……」注释整段替换为：

```cpp
    // 20260903 ZJH 本轮截止（nowUs 单位），0 = 无限。S1 起由 StationRunner::runOne 按 StationDef.budgetMs 填（S0-b3 终审 M2 的
    // 生产写入方）；引擎在节点间查它，算子在长循环里查 ToolContext::deadlinePassed()
```

`abi/ToolContext.h` 里 `deadlinePassed()` 上方那段「终审 M2」注释替换为：

```cpp
    // 20260903 ZJH S1 起有生产写入方（StationDef.budgetMs → runOne）：长循环里查它，过期就返回 Timeout（模板算子是范例）
```

- [ ] **Step 7: 模板算子在睡眠循环里查预算**

`src/06检测工具/00模板/TemplateTool.cpp` 的 `run()` 里睡眠循环改为：

```cpp
    for (int nLeft = m_params.delayMs(); nLeft > 0; nLeft -= 10) {
        // 20260903 ZJH 协作停止返回 Aborted：引擎记「本轮被停止」，不是 NG（abi v2）
        if (ctx.stopRequested()) { ctx.strError = QStringLiteral("stop requested"); return abi::ToolStatus::Aborted; }
        // 20260903 ZJH 节拍预算到了返回 Timeout（S1）：这是 S1 五个算子长循环的范例——过期就收手，别把工位拖过节拍
        if (ctx.deadlinePassed()) { ctx.strError = QStringLiteral("deadline passed"); return abi::ToolStatus::Timeout; }
        QThread::msleep(static_cast<unsigned long>(nLeft < 10 ? nLeft : 10));
    }
```

- [ ] **Step 8: FlowEngine 接节流器**

`FlowEngine.h`：`#include "LogThrottle.h"`；`FlowInstance` 里 `preds` 之后加 `LogThrottle throttle;   // 20260903 ZJH 非 Ok 节点日志节流，每实例一份（工位线程独占）`。

`FlowEngine.cpp` 的 `run()` 里，把

```cpp
        if (nr.status != abi::ToolStatus::Ok) {
            bAllOk = false;
            QZ_LOGW("FlowEngine", QStringLiteral("%1/%2 node %3 %4: %5").arg(rc.strStation).arg(rc.nRunSeq).arg(strName, QLatin1String(abi::toolStatusName(nr.status)), nr.strErr));
        }
```

改为

```cpp
        if (nr.status != abi::ToolStatus::Ok) {
            bAllOk = false;
            // 20260903 ZJH 节流（S0-b3 遗留 6）：判定类非 Ok 是正常业务结果，NG 批次不能每帧刷一条 Warn 把真告警淹掉。
            // 同节点同状态 5 s 内只记一条，状态变化立即记，期间略过的条数带在文案里
            int nSuppressed = 0;
            if (inst.throttle.shouldLog(strName, static_cast<int>(nr.status), foundation::nowUs(), &nSuppressed)) {
                QZ_LOGW("FlowEngine", QStringLiteral("%1/%2 node %3 %4: %5（期间略过 %6 条）").arg(rc.strStation).arg(rc.nRunSeq).arg(strName, QLatin1String(abi::toolStatusName(nr.status)), nr.strErr).arg(nSuppressed));
            }
        } else {
            int nSuppressed = 0;
            if (inst.throttle.noteOk(strName, &nSuppressed)) QZ_LOGI("FlowEngine", QStringLiteral("%1/%2 node %3 恢复 Ok（期间略过 %4 条）").arg(rc.strStation).arg(rc.nRunSeq).arg(strName).arg(nSuppressed));
        }
```

`01视觉内核/CMakeLists.txt` 的源清单里 `FlowEngine.cpp` 之后加 `LogThrottle.h`。

- [ ] **Step 9: 编译并跑测试**

Run: `cmake --build --preset debug`（模板 DLL 也改了，全量）；`build\Debug\quartz_tests.exe -sf="*TestFlowEngine*"` ×3、`-sf="*TestStationRunner*"` ×3、`-sf="*TestTemplatePlugin*"` ×1；全量 ×1
Expected: 零警告；TestFlowEngine 5/5、TestStationRunner 5/5；全量 `test cases: 103 | 103 passed | 0 failed | 0 skipped`。

- [ ] **Step 10: DEVLOG 与提交**

```
### HH:MM - S1-a Task 2：节拍预算与日志节流
- **修改文件**: `src/01视觉内核/Station.h`, `src/01视觉内核/Station.cpp`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/abi/RunContext.h`, `src/01视觉内核/abi/ToolContext.h`, `src/01视觉内核/LogThrottle.h`, `src/01视觉内核/FlowEngine.h`, `src/01视觉内核/FlowEngine.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/06检测工具/00模板/TemplateTool.cpp`, `src/tests/TestFlowEngine.cpp`, `src/tests/TestStationRunner.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: StationDef.budgetMs（JSON 可选，缺省 0）→ runOne 填 nDeadlineUs，模板算子睡眠循环查 deadlinePassed 返回 Timeout；LogThrottle 让 FlowEngine 对非 Ok 节点同键同状态 5 s 只记一条并在恢复时记一条；两个用例
- **关联功能**: 视觉内核（S1 设计 §4.2）
```

```powershell
git add "src/01视觉内核/Station.h" "src/01视觉内核/Station.cpp" "src/01视觉内核/StationRunner.cpp" "src/01视觉内核/abi/RunContext.h" "src/01视觉内核/abi/ToolContext.h" "src/01视觉内核/LogThrottle.h" "src/01视觉内核/FlowEngine.h" "src/01视觉内核/FlowEngine.cpp" "src/01视觉内核/CMakeLists.txt" "src/06检测工具/00模板/TemplateTool.cpp" src/tests/TestFlowEngine.cpp src/tests/TestStationRunner.cpp DEVLOG.md
git commit -m "feat(vision): 工位节拍预算 budgetMs 与非 Ok 节点日志节流

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---
### Task 3: SimCamera 文件夹回放

**Files:**
- Modify: `src/03相机/SimCamera.h`、`src/03相机/SimCamera.cpp`、`src/03相机/ICamera.h`（`RawFrame::nPartNo`）、`src/03相机/FrameBuilder.cpp`（件号进 Frame）
- Test: `src/tests/TestSimCamera.cpp`（+1）

**Interfaces:**
- Consumes: `abi::expandEnv`（T1）、`foundation::ByteBlockPool`（既有）、`HalconCpp::HImage::ReadImage/CountChannels/Rgb1ToGray/ConvertImageType/GetImagePointer1`
- Produces: `SimCameraConfig::strFolder/bLoop/nStartIndex`；`SimCamera::fileCount()`、`folderDone()`；特征 `Folder`/`Loop`/`StartIndex`（停流时可改）；`RawFrame::nPartNo`（回放时 1 起单调递增，合成图模式为 0）

- [ ] **Step 1: 写失败的测试**

`src/tests/TestSimCamera.cpp` 顶部 `#include` 区加 `#include <QDir>`、`#include <QUuid>`、`#include <QMutex>`、`#include <vector>`（已有的不重复）。文件里已有 `smallCam(...)` 助手；末尾追加：

```cpp
namespace {
// 20260903 ZJH 回放用例的临时图目录：三张 64×48 灰度 PNG（名字故意 1/2/10，考自然序）+ 一张 32×32 img_bad.png（尺寸不符要跳过；排最后，别抢第一张的图幅）
struct FolderGuard { QString strDir; ~FolderGuard() { QDir(strDir).removeRecursively(); } };
QString makeImageFolder() {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_simfolder_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    const int nGray[3] = {50, 100, 150};
    const char* szName[3] = {"img_1.png", "img_2.png", "img_10.png"};
    for (int i = 0; i < 3; ++i) {
        HalconCpp::HImage img;
        img.GenImageConst("byte", 64, 48);
        img = img.ScaleImage(0.0, static_cast<double>(nGray[i]));   // 常量图：0 * 0 + gray
        img.WriteImage("png", 0, (strDir + QLatin1Char('/') + QLatin1String(szName[i])).toStdString().c_str());
    }
    HalconCpp::HImage bad;
    bad.GenImageConst("byte", 32, 32);
    bad.WriteImage("png", 0, (strDir + QStringLiteral("/img_bad.png")).toStdString().c_str());   // 20260903 ZJH 名字要排在 img_* 之后：自然序里 bad_* 会排到最前面，成为 open() 定图幅的第一张（Ruling 7）
    return strDir;
}
struct Seen { QMutex mutex; std::vector<std::pair<quint64, int>> vec; };   // (件号, 左上角灰度)
ICamera::FrameHandler collectInto(Seen& seen, SimCamera& cam) {
    return [&seen, &cam](const RawFrame& raw) {
        { QMutexLocker l(&seen.mutex); seen.vec.push_back({raw.nPartNo, static_cast<int>(raw.pBlock->pData[0])}); }
        cam.pool()->release(raw.pBlock);   // 20260903 ZJH 不建 Frame，直接归还
    };
}
size_t seenCount(Seen& s) { QMutexLocker l(&s.mutex); return s.vec.size(); }
}

TEST_CASE("SimCamera: 文件夹回放——自然序、件号递增、尺寸不符跳过、循环/停流、软触发逐张") {
    REQUIRE(HalconEngine::init(nullptr));
    const QString strDir = makeImageFolder();
    FolderGuard guard{strDir};
    SimCameraConfig cfg;
    cfg.strName = "SimF"; cfg.dFps = 100.0; cfg.nPoolBlocks = 4;
    cfg.strFolder = strDir;                                           // 20260903 ZJH 尺寸由第一张图决定，cfg 的 640×480 会被覆盖
    SimCamera cam(cfg);
    QString strErr;
    REQUIRE(cam.open("SimF", &strErr));
    CHECK(cam.fileCount() == 4);                                       // 扫描收了 4 个文件，尺寸不符的在产帧时跳过
    Seen seen;
    REQUIRE(cam.startGrab(collectInto(seen, cam), &strErr));
    for (int i = 0; i < 100 && seenCount(seen) < 7; ++i) QThread::msleep(10);
    cam.stopGrab();
    REQUIRE(seenCount(seen) >= 7);
    {
        QMutexLocker l(&seen.mutex);
        // 20260903 ZJH 顺序 1,2,10 → 灰度 50,100,150，bad_5 被跳过，然后循环
        CHECK(seen.vec[0].second == 50);
        CHECK(seen.vec[1].second == 100);
        CHECK(seen.vec[2].second == 150);
        CHECK(seen.vec[3].second == 50);
        for (size_t i = 0; i < seen.vec.size(); ++i) CHECK(seen.vec[i].first == i + 1);   // 件号 1 起单调，跨循环不回绕
    }
    // 20260903 ZJH 不循环：放完就不再产帧（线程照常喂狗），folderDone 为真
    REQUIRE(cam.setFeature("Loop", false, &strErr));
    REQUIRE(cam.setFeature("StartIndex", 0, &strErr));
    Seen once;
    REQUIRE(cam.startGrab(collectInto(once, cam), &strErr));
    for (int i = 0; i < 60; ++i) QThread::msleep(10);
    cam.stopGrab();
    CHECK(seenCount(once) == 3);
    CHECK(cam.folderDone());
    // 20260903 ZJH 软触发：每触发出下一张
    REQUIRE(cam.setFeature("Loop", true, &strErr));
    REQUIRE(cam.setFeature("TriggerMode", "On", &strErr));
    Seen trig;
    REQUIRE(cam.startGrab(collectInto(trig, cam), &strErr));
    QThread::msleep(50);
    CHECK(seenCount(trig) == 0);
    REQUIRE(cam.softTrigger());
    for (int i = 0; i < 50 && seenCount(trig) < 1; ++i) QThread::msleep(10);
    REQUIRE(cam.softTrigger());
    for (int i = 0; i < 50 && seenCount(trig) < 2; ++i) QThread::msleep(10);
    cam.stopGrab();
    REQUIRE(seenCount(trig) == 2);
    { QMutexLocker l(&trig.mutex); CHECK(trig.vec[0].second == 50); CHECK(trig.vec[1].second == 100); }
    // 20260903 ZJH 空目录 / 不存在的目录：open 失败并报路径
    SimCameraConfig bad = cfg; bad.strName = "SimG"; bad.strFolder = strDir + QStringLiteral("/nope");
    SimCamera camBad(bad);
    CHECK_FALSE(camBad.open("SimG", &strErr));
    CHECK(strErr.contains("nope"));
}
```

- [ ] **Step 2: 跑测试确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译错误（`strFolder`、`fileCount`、`nPartNo` 不存在）。

- [ ] **Step 3: `RawFrame` 加件号，`buildFrame` 带进 Frame**

`ICamera.h` 的 `RawFrame` 里 `nTsUs` 之后加：

```cpp
    quint64 nPartNo = 0;   // 20260903 ZJH S1：文件夹回放时 1 起单调递增（一张图一件），合成图/真相机为 0 = 未知（件号归 S3 通信层）
```

`FrameBuilder.cpp` 的 `buildFrame` 里，给 `Frame` 赋 `nFrameId` 的那一行旁边加 `pFrame->nPartNo = raw.nPartNo;`（若已有同名赋值则保留原样）。

- [ ] **Step 4: `SimCamera.h` 改动**

`SimCameraConfig` 里 `nPoolBlocks` 之后加：

```cpp
    // 20260903 ZJH S1 文件夹回放（设计 §4.1）：非空即回放模式，图幅由第一张图决定（覆盖 nWidth/nHeight）；支持 ${ENV}
    QString strFolder;
    bool    bLoop = true;
    int     nStartIndex = 0;
```

类注释末尾补一句「回放模式：open 扫目录一次、自然序，产帧线程逐张 read_image → 灰度 → 拷进池块；放完不循环时只停产帧不停线程（工作线程不能 join 自己），folderDone() 为真」。公开接口加：

```cpp
    int  fileCount() const { return m_lstFiles.size(); }      // 20260903 ZJH 回放模式下扫描到的文件数（含尺寸不符的）
    bool folderDone() const { return m_bFolderDone.load(); }  // 20260903 ZJH 不循环且已放完
```

私有成员加：

```cpp
    QStringList                            m_lstFiles;         // 20260903 ZJH open 时扫一次，自然序；只在控制线程写，产帧线程只读
    std::atomic<int>                       m_nNextIndex{0};    // 下一张的下标
    std::atomic<quint64>                   m_nPartNo{0};
    std::atomic<bool>                      m_bFolderDone{false};
    QSet<int>                              m_setSizeWarned;    // 20260903 ZJH 尺寸不符只警告一次（产帧线程独占）
    bool produceFromFolder(foundation::ByteBlock* pBlock, RawFrame* pRaw);   // 20260903 ZJH 工作线程：读下一张进块；返回 false 表示这轮不出帧（块已归还）
    static QStringList scanFolder(const QString& strFolder, QString* pErr);
```

（`#include <QSet>`、`#include <QStringList>`。）

- [ ] **Step 5: `SimCamera.cpp` 改动**

顶部 `#include` 加 `"PathExpand.h"`、`<QCollator>`、`<QDir>`、`<QFileInfo>`、`<algorithm>`。

`scanFolder`：

```cpp
QStringList SimCamera::scanFolder(const QString& strFolder, QString* pErr) {
    const QString strDir = abi::expandEnv(strFolder);
    QDir dir(strDir);
    if (!dir.exists()) { if (pErr) *pErr = QStringLiteral("回放目录不存在：%1").arg(strDir); return {}; }
    QStringList lst = dir.entryList({QStringLiteral("*.png"), QStringLiteral("*.bmp"), QStringLiteral("*.tif"), QStringLiteral("*.tiff"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg")}, QDir::Files);
    if (lst.isEmpty()) { if (pErr) *pErr = QStringLiteral("回放目录里没有图片：%1").arg(strDir); return {}; }
    // 20260903 ZJH 自然序：img_2 排在 img_10 前面，与人看文件夹的顺序一致（QCollator numeric）
    QCollator collator;
    collator.setNumericMode(true);
    std::sort(lst.begin(), lst.end(), [&collator](const QString& a, const QString& b) { return collator.compare(a, b) < 0; });
    for (QString& s : lst) s = dir.absoluteFilePath(s);
    return lst;
}
```

`open()` 改为：

```cpp
bool SimCamera::open(const QString& strSerial, QString* pErr) {
    if (strSerial != m_cfg.strName) { if (pErr) *pErr = QStringLiteral("no such camera: %1").arg(strSerial); return false; }
    if (m_bOpen.load()) return true;
    if (!m_cfg.strFolder.isEmpty()) {
        // 20260903 ZJH 回放模式：先扫目录、用第一张图定图幅，池按它 init；第一张读不出来就当目录坏了
        m_lstFiles = scanFolder(m_cfg.strFolder, pErr);
        if (m_lstFiles.isEmpty()) return false;
        try {
            HalconCpp::HImage first;
            first.ReadImage(m_lstFiles.first().toStdString().c_str());
            m_cfg.nWidth = static_cast<int>(first.Width());
            m_cfg.nHeight = static_cast<int>(first.Height());
        } catch (HalconCpp::HException& e) {
            if (pErr) *pErr = QStringLiteral("读第一张图失败 %1：%2").arg(m_lstFiles.first(), QString::fromUtf8(e.ErrorMessage().Text()));
            return false;
        }
        m_nNextIndex.store(m_cfg.nStartIndex < 0 || m_cfg.nStartIndex >= m_lstFiles.size() ? 0 : m_cfg.nStartIndex);
        m_bFolderDone.store(false);
        QZ_LOGI("SimCamera", QStringLiteral("%1 回放 %2 张，%3x%4，loop=%5").arg(m_cfg.strName).arg(m_lstFiles.size()).arg(m_cfg.nWidth).arg(m_cfg.nHeight).arg(m_cfg.bLoop));
    }
    // 20260903 ZJH 池只能 init 一次；关了再开复用同一个池
    if (m_pPool->stats().nTotal == 0 && !m_pPool->init(static_cast<size_t>(m_cfg.nWidth) * static_cast<size_t>(m_cfg.nHeight), m_cfg.nPoolBlocks, pErr)) return false;
    m_bOpen.store(true);
    return true;
}
```

`setFeature` 在 `Fps` 分支之后、`ExposureTime/Gain` 判断之前加三个分支（都要求未取流）：

```cpp
    } else if (strName == QStringLiteral("Folder")) {
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("Folder cannot change while grabbing"); return false; }
        m_cfg.strFolder = v.toString();
        QStringList lst = scanFolder(m_cfg.strFolder, pErr);   // 20260903 ZJH 改目录立刻重扫，坏路径当场报
        if (lst.isEmpty()) return false;
        m_lstFiles = lst;
        m_nNextIndex.store(0);
        m_bFolderDone.store(false);
        return true;
    } else if (strName == QStringLiteral("Loop")) {
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("Loop cannot change while grabbing"); return false; }
        m_cfg.bLoop = v.toBool();
        m_bFolderDone.store(false);
        return true;
    } else if (strName == QStringLiteral("StartIndex")) {
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("StartIndex cannot change while grabbing"); return false; }
        const int n = v.toInt();
        if (n < 0 || (m_lstFiles.size() > 0 && n >= m_lstFiles.size())) { if (pErr) *pErr = QStringLiteral("StartIndex out of range"); return false; }
        m_cfg.nStartIndex = n;
        m_nNextIndex.store(n);
        m_bFolderDone.store(false);
        return true;
```

`getFeature` 加 `Folder`（`m_cfg.strFolder`）、`Loop`、`StartIndex` 三个返回。

`startGrab` 的 `QZ_LOGI` 文案末尾加 `.arg(m_cfg.strFolder.isEmpty() ? QStringLiteral("synthetic") : QStringLiteral("folder"))`（对应加一个 `%5`）。

`produceFromFolder`：

```cpp
bool SimCamera::produceFromFolder(foundation::ByteBlock* pBlock, RawFrame* pRaw) {
    // 20260903 ZJH 工作线程独占本函数：m_lstFiles 在 open/setFeature（停流时）写、这里只读；尺寸不符的文件跳过并只警告一次；
    // 连续跳过一整轮说明没有一张能用，退出避免死循环
    for (int nTried = 0; nTried < m_lstFiles.size(); ++nTried) {
        int nIdx = m_nNextIndex.load();
        if (nIdx >= m_lstFiles.size()) {
            if (!m_cfg.bLoop) {
                if (!m_bFolderDone.exchange(true)) QZ_LOGI("SimCamera", QStringLiteral("%1 回放结束（不循环）").arg(m_cfg.strName));
                m_pPool->release(pBlock);
                return false;   // 20260903 ZJH 只停产帧不停线程：工作线程不能 join 自己，stopGrab 归控制线程
            }
            nIdx = 0;
        }
        m_nNextIndex.store(nIdx + 1);
        try {
            HalconCpp::HImage img;
            img.ReadImage(m_lstFiles[nIdx].toStdString().c_str());
            if (img.CountChannels() > 1) img = img.Rgb1ToGray();
            HalconCpp::HString strType;
            Hlong nW = 0, nH = 0;
            img.GetImagePointer1(&strType, &nW, &nH);
            if (std::string(strType.Text()) != "byte") img = img.ConvertImageType("byte");
            if (nW != m_cfg.nWidth || nH != m_cfg.nHeight) {
                if (!m_setSizeWarned.contains(nIdx)) { m_setSizeWarned.insert(nIdx); QZ_LOGW("SimCamera", QStringLiteral("%1 跳过尺寸不符的 %2（%3x%4，期望 %5x%6）").arg(m_cfg.strName, m_lstFiles[nIdx]).arg(nW).arg(nH).arg(m_cfg.nWidth).arg(m_cfg.nHeight)); }
                continue;
            }
            // 20260904 ZJH 终审 C2 的第二道防线：上面 open() 的池守卫本该让这条永不成立，但 memcpy 一旦越界就是
            // 无声的堆破坏（既不抛也不崩在当场），代价与「多一次整数比较」完全不对等，所以在交指针之前再拦一次。
            // 拦下时归还块并返回 false（与「这轮不出帧」的既有契约一致），调用方 produce() 不会重复归还
            const size_t nCopyBytes = static_cast<size_t>(nW) * static_cast<size_t>(nH);
            if (pBlock->nBytes < nCopyBytes) {
                QZ_LOGW("SimCamera", QStringLiteral("%1 池块 %2 字节装不下 %3（%4x%5，需 %6 字节），本轮不出帧")
                            .arg(m_cfg.strName).arg(static_cast<qulonglong>(pBlock->nBytes)).arg(m_lstFiles[nIdx]).arg(nW).arg(nH).arg(static_cast<qulonglong>(nCopyBytes)));
                m_pPool->release(pBlock);
                return false;
            }
            void* pSrc = img.GetImagePointer1(&strType, &nW, &nH);
            std::memcpy(pBlock->pData, pSrc, nCopyBytes);   // 20260903 ZJH 一次拷贝进池块，与真相机 SDK 回调同形
        } catch (HalconCpp::HException& e) {
            QZ_LOGW("SimCamera", QStringLiteral("%1 读图失败 %2：%3").arg(m_cfg.strName, m_lstFiles[nIdx], QString::fromUtf8(e.ErrorMessage().Text())));
            continue;
        }
        pRaw->nPartNo = m_nPartNo.fetch_add(1) + 1;
        return true;
    }
    m_pPool->release(pBlock);
    return false;
}
```

`produce()` 改为：

```cpp
void SimCamera::produce() {
    foundation::ByteBlock* pBlock = m_pPool->acquire();
    if (!pBlock) return;   // 20260903 ZJH 池空即丢帧，池的 nFailed 就是丢帧数（spec §4.3），绝不等
    const int nW = m_cfg.nWidth, nH = m_cfg.nHeight;
    RawFrame raw;
    raw.pBlock = pBlock; raw.nWidth = nW; raw.nHeight = nH; raw.nChannels = 1;
    if (!m_lstFiles.isEmpty()) {
        if (!produceFromFolder(pBlock, &raw)) return;   // 块已在里面归还
    } else {
        quint8* pPixels = pBlock->pData;
        const quint64 nIdForBar = m_nFrameId.load() + 1;
        // 20260903 ZJH 图案：每行灰度 = 行号 * 255 / 高（行渐变），再画一条随帧号右移的 16 像素白竖条，肉眼能看出顺序
        const int nBarX = static_cast<int>((nIdForBar * 8) % static_cast<quint64>(nW));
        for (int y = 0; y < nH; ++y) {
            std::memset(pPixels + static_cast<size_t>(y) * static_cast<size_t>(nW), static_cast<int>(y * 255 / (nH > 1 ? nH - 1 : 1)), static_cast<size_t>(nW));
            for (int x = nBarX; x < nBarX + 16 && x < nW; ++x) pPixels[static_cast<size_t>(y) * static_cast<size_t>(nW) + static_cast<size_t>(x)] = 255;
        }
    }
    raw.nFrameId = m_nFrameId.fetch_add(1) + 1;
    raw.nTsUs = foundation::nowUs();
    FrameHandler handler;
    { QMutexLocker locker(&m_mutex); handler = m_handler; }
    if (handler) handler(raw);
    else m_pPool->release(pBlock);   // 20260903 ZJH 没人接就立刻归还，块不能凭空消失
}
```

（原 `produce()` 里帧号在填图案之前取，现在改到填完之后统一取；合成图的竖条位置用「下一帧号」算，肉眼顺序不变。）

- [ ] **Step 6: 编译并跑测试**

Run: `cmake --build --preset debug`；`build\Debug\quartz_tests.exe -sf="*TestSimCamera*"` ×3；全量 ×1
Expected: 零警告；TestSimCamera 9/9；全量 `test cases: 104 | 104 passed | 0 failed | 0 skipped`；`%TEMP%` 无 `quartz_simfolder_*`。

- [ ] **Step 7: DEVLOG 与提交**

```
### HH:MM - S1-a Task 3：SimCamera 文件夹回放
- **修改文件**: `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/03相机/ICamera.h`, `src/03相机/FrameBuilder.cpp`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 修改
- **修改内容**: strFolder/bLoop/nStartIndex 与 Folder/Loop/StartIndex 特征；open 扫目录自然序、第一张定图幅；产帧线程逐张 read_image → 灰度 → 池块，尺寸不符跳过只警告一次，不循环放完只停产帧；RawFrame.nPartNo 单调递增进 Frame；一个用例
- **关联功能**: 相机（S1 设计 §4.1）
```

```powershell
git add "src/03相机/SimCamera.h" "src/03相机/SimCamera.cpp" "src/03相机/ICamera.h" "src/03相机/FrameBuilder.cpp" src/tests/TestSimCamera.cpp DEVLOG.md
git commit -m "feat(camera): SimCamera 文件夹回放（自然序、件号、循环/停流、软触发逐张）

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---
### Task 4: 记录持帧与显示包

**Files:**
- Create: `src/01视觉内核/DisplayPack.h`
- Modify: `src/01视觉内核/RunRecord.h`、`StationRunner.h`（`StationStats::nPass`）、`StationRunner.cpp`（打包）、`01视觉内核/CMakeLists.txt`、`src/10应用/SolutionAssembler.cpp`（池块数）、`src/10应用/HeadlessRunner.cpp`（`pass=`）、`src/06检测工具/00模板/TemplateTool.cpp`（写 ok/items/overlay，作范例）
- Test: `src/tests/TestStationRunner.cpp`（+1，另改 Collector 与用例 3）、`src/tests/TestSolutionAssembler.cpp`（改 Collector）、`src/tests/TestTemplatePlugin.cpp`（输出字段数）

**Interfaces:**
- Consumes: `abi::CheckItem/OverlayItem/kField*`（T1）、`RunReport`（既有）
- Produces: `quartz::vision::NodeBrief{strNode,status,nUs}`、`DisplayPack{overlays,items,nodes,bOk}`；`RunRecord::bOk/pFrame/pDisplay`；`StationStats::nPass`；无头输出 `station … pass=N`

- [ ] **Step 1: 写失败的测试**

`src/tests/TestStationRunner.cpp`：

1. `Collector::publisher()` 改为存记录前放掉帧（记录持帧的代价，Global Constraints）：

```cpp
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            RunRecord copy = r;
            copy.pFrame.reset();   // 20260903 ZJH 记录持帧：测试囤记录会把相机池占空，存之前放掉帧，显示包留着
            QMutexLocker l(&mutex);
            vec.push_back(std::move(copy));
        };
    }
```

2. 用例 3（软触发）里断言超时记录 `t` 的地方追加：

```cpp
    CHECK_FALSE(t.pFrame);
    CHECK_FALSE(t.pDisplay);
    CHECK_FALSE(t.bOk);
```

3. 末尾追加：

```cpp
TEST_CASE("StationRunner: 记录持帧与显示包——节点状态、检查项、叠加、工位结果") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位G", TriggerMode::Continuous), templateRegistry(), 1);
    // 20260903 ZJH 这里的 Collector 不放帧：专门验证 pFrame 真的到了发布方且持住像素
    struct HoldingCollector { QMutex mutex; std::vector<RunRecord> vec; size_t count() { QMutexLocker l(&mutex); return vec.size(); } } hold;
    runner.setPublisher([&hold](const RunRecord& r) { QMutexLocker l(&hold.mutex); if (hold.vec.size() < 2) hold.vec.push_back(r); });
    QString strErr;
    REQUIRE(runner.start(&strErr));
    CamFeed feed(50.0, false);
    feed.feed(runner);
    for (int i = 0; i < 300 && hold.count() < 2; ++i) QThread::msleep(10);
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    REQUIRE(hold.count() == 2);
    const RunRecord rec = hold.vec[0];
    REQUIRE(rec.pFrame);
    CHECK(rec.pFrame->hoImage.Width() == 64);                      // 帧持池，相机停了像素仍在
    REQUIRE(rec.pDisplay);
    REQUIRE(rec.pDisplay->nodes.size() == 1);
    CHECK(rec.pDisplay->nodes[0].strNode == "模板");
    CHECK(rec.pDisplay->nodes[0].status == ToolStatus::Ok);
    CHECK(rec.pDisplay->nodes[0].nUs >= 0);
    REQUIRE(rec.pDisplay->items.size() == 1);                      // 模板算子写一条「耗时」检查项
    CHECK(rec.pDisplay->items[0].strNode == "模板");
    CHECK(rec.pDisplay->items[0].strName == "耗时");
    CHECK(rec.pDisplay->items[0].bOk);
    REQUIRE(rec.pDisplay->overlays.size() == 1);                   // 一条文字图元
    CHECK(rec.pDisplay->overlays[0].strNode == "模板");
    CHECK(rec.pDisplay->overlays[0].kind == quartz::abi::OverlayKind::Text);
    CHECK(rec.pDisplay->bOk);
    CHECK(rec.bOk);
    CHECK(runner.stats().nPass >= 1);
    // 20260903 ZJH 没有判定节点时工位结果 = 各节点 ok 的 AND：让模板失败，ok 变 false
    StationDef defFail = templateStation("工位H", TriggerMode::Continuous);
    defFail.flow.nodes[0].params.set("simulateFail", true);
    StationRunner runnerFail(defFail, templateRegistry(), 1);
    Collector col;
    runnerFail.setPublisher(col.publisher());
    REQUIRE(runnerFail.start(&strErr));
    CamFeed feed2(50.0, false);
    feed2.feed(runnerFail);
    REQUIRE(waitCount(col, 2, 3000));
    feed2.cam.stopGrab();
    CHECK(runnerFail.stop() == quartz::foundation::StopResult::Clean);
    const RunRecord bad = col.at(0);
    REQUIRE(bad.pDisplay);
    CHECK_FALSE(bad.bOk);
    CHECK(bad.pDisplay->nodes[0].status == ToolStatus::Failed);
    CHECK(runnerFail.stats().nPass == 0);
}
```

`src/tests/TestSolutionAssembler.cpp` 的 `Collector::publisher()` 同样改成拷贝后 `copy.pFrame.reset()` 再存。

`src/tests/TestTemplatePlugin.cpp` 里 `CHECK(pTool->outputFields().size() == 2);` 改为 `== 5`（elapsedUs、width、ok、items、overlay）。

- [ ] **Step 2: 跑测试确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译错误（`pFrame`、`pDisplay`、`nPass` 不存在）。

- [ ] **Step 3: 写 `src/01视觉内核/DisplayPack.h`**

```cpp
#pragma once
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolStatus.h"
#include <QString>
#include <QVector>

namespace quartz::vision {

// 20260903 ZJH 左栏圆点用的节点摘要：名字、状态、耗时（来自 RunReport）
// 20260904 ZJH 终审 I3：加 bOk = 这个节点**自己的判定**（结果表里的 `节点.ok`，算子没写就退回「状态 Ok 即通过」）。
// 只有 status 不够画 S1-b 的 RailBar：设计 §6.1 要「灰未跑 / 绿 Ok / 红 NG 或 Failed / 黄 Timeout」，
// 而「跑通了但判 NG」与「跑通了且合格」的 status 都是 Ok，两者只能靠 bOk 区分；从 items 反推也不行——
// 图像源这类节点一条检查项都没有。工位线程本来就算出了这个值（拿去推工位结果），顺手存下来，别让 S1-b 半路回头改内核
struct NodeBrief {
    QString         strNode;
    abi::ToolStatus status = abi::ToolStatus::Ok;
    qint64          nUs = 0;
    bool            bOk = false;
};

// 20260903 ZJH 显示包（S1 设计 §5.2）：一次运行给界面看的全部非像素内容。像素不在这里——帧本身随 RunRecord::pFrame 走，
// 界面直接把 HImage 交给 HALCON 窗口（用户决策 6）。按拓扑序打包，每项带 strNode，界面可按选中节点过滤。
// 工位线程建、之后只读，所以不加锁；用 shared_ptr<const> 传，桥与节流器零拷贝
struct DisplayPack {
    QVector<abi::OverlayItem> overlays;
    QVector<abi::CheckItem>   items;
    QVector<NodeBrief>        nodes;
    // 20260904 ZJH 工位结果（终审 I1 收紧）：!bAborted && 各节点 ok 的 AND && (有判定节点 ? 该判定的 ok : true)。
    // 故障维度（bAll）与判据维度（判定）是两条正交的闸门，缺一条就可能把真故障读成合格，理由见 StationRunner::runOne
    bool                      bOk = false;
};

}
```

- [ ] **Step 4: `RunRecord.h` 与 `StationStats`**

`RunRecord.h`：`#include "DisplayPack.h"`、`#include "Frame.h"`、`#include <memory>`；`struct RunRecord` 里 `queueStats` 之后加：

```cpp
    // 20260903 ZJH S1（设计 §5.1）：记录持帧——帧持池，界面持到下一帧替换为止；谁囤记录谁占池块（Collector 存之前放掉）。
    // bOk 是工位结果（判定算子或各节点 AND），与 report.bOk（引擎「全部节点 Ok」）分开：NG 件 report.bOk 为真而 bOk 为假
    bool                              bOk = false;
    abi::FramePtr                     pFrame;
    std::shared_ptr<const DisplayPack> pDisplay;   // 超时记录为空
```

`StationRunner.h` 的 `StationStats` 里 `nOk` 之后加 `quint64 nPass = 0;   // 20260903 ZJH 工位结果 bOk 为真的轮次（判定口径），nOk 是引擎口径`。

- [ ] **Step 5: `StationRunner.cpp` 打包**

`#include "CheckItem.h"`、`"Overlay.h"`、`"ResultTable.h"`（若已经经 FlowEngine.h 可见，仍显式写）。在 `runOne` 里 `rec.report = FlowEngine::run(*m_pFlow, rc);` 之后、`rec.nDoneTsUs = …` 之前加：

```cpp
    // 20260903 ZJH S1 显示包（设计 §5.2）：按拓扑序（report.nodes 的顺序）收各节点的 ok/items/overlay，节点状态与耗时来自报告。
    // 节点没写 ok（S0 的算子）就按「状态 Ok 即通过」；有判定节点（Judge）工位结果取它，否则各节点 AND。不碰 HALCON、不抛
    {
        auto pPack = std::make_shared<DisplayPack>();
        bool bAll = true;
        bool bHasJudge = false, bJudgeOk = false;
        for (const NodeReport& nr : rec.report.nodes) {
            pPack->nodes.push_back({nr.strName, nr.status, nr.nUs});
            const QString strOkKey = abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldOk));
            bool bNodeOk = nr.status == abi::ToolStatus::Ok;
            if (table.hasScalar(strOkKey)) { const QVariantList lst = table.scalar(strOkKey); bNodeOk = bNodeOk && !lst.isEmpty() && lst.first().toBool(); }
            for (abi::CheckItem it : abi::checkItemsFromList(table.scalar(abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldItems))))) { it.strNode = nr.strName; pPack->items.push_back(it); }
            for (abi::OverlayItem ov : abi::overlaysFromList(table.scalar(abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldOverlay))))) { ov.strNode = nr.strName; pPack->overlays.push_back(ov); }
            const auto itTool = m_pFlow->tools.find(nr.strName);
            if (itTool != m_pFlow->tools.end() && itTool->second && itTool->second->typeName() == QStringLiteral("Judge")) { bHasJudge = true; bJudgeOk = bNodeOk; }
            bAll = bAll && bNodeOk;
        }
        pPack->bOk = !rec.report.bAborted && (bHasJudge ? bJudgeOk : bAll);
        rec.bOk = pPack->bOk;
        rec.pFrame = pFrame;
        rec.pDisplay = std::move(pPack);
    }
```

统计段里 `else ++m_stats.nNotOk;` 之后加 `if (rec.bOk) ++m_stats.nPass;`。

- [ ] **Step 6: 模板算子写 ok/items/overlay（S1 算子范例）**

`TemplateTool.cpp`：`#include "CheckItem.h"`、`#include "Overlay.h"`。`outputFields()` 追加三条 `FieldDesc`：`ok`（显示「通过」，`QMetaType::Bool`）、`items`（「检查项」，`QMetaType::QVariantList`，`bMultiRow=true`）、`overlay`（「叠加」，`QMetaType::QVariantList`，`bMultiRow=true`）。`run()` 开头（睡眠循环之前）清三个键：

```cpp
    // 20260903 ZJH S1 约定（设计 §2.1）：每轮先清本节点的 ok/items/overlay，失败路径下游看到的是「没有」而不是上一轮的旧值
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
```

`run()` 末尾 `return abi::ToolStatus::Ok;` 之前加：

```cpp
    const qlonglong nElapsed = foundation::nowUs() - nStart;
    ctx.table().setScalar(ctx.strNode, QStringLiteral("elapsedUs"), {nElapsed});
    // 20260903 ZJH 范例：一条检查项（不限值，恒通过）+ 一条文字图元；S1 的五个算子照这个形状写
    abi::CheckItem item;
    item.strName = QStringLiteral("耗时"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("elapsedUs"));
    item.dValue = static_cast<double>(nElapsed); item.strUnit = QStringLiteral("us"); item.bOk = abi::CheckItem::inRange(item.dValue, item.dMin, item.dMax);
    abi::OverlayItem text;
    text.kind = abi::OverlayKind::Text; text.color = abi::OverlayColor::Info; text.pts = {QPointF(10, 10)}; text.strText = QStringLiteral("Template");
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList({text}));
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
    return abi::ToolStatus::Ok;
```

（原来末尾那句 `elapsedUs` 的 `setScalar` 删掉，避免写两次。）

- [ ] **Step 7: 池块数与无头 `pass=`**

`SolutionAssembler.cpp` 的 `build()` 里 `SimCameraConfig cfg = camTemplate; cfg.strName = strCam;` 之后加：

```cpp
                // 20260903 ZJH S1 记录持帧：界面每工位最多多持 1 帧、桥队列里还可能排着 1 帧，池按工位数加块，否则显示会把相机池占空
                cfg.nPoolBlocks = camTemplate.nPoolBlocks + 2 * static_cast<int>(solution.stations.size());
```

`HeadlessRunner.cpp` 的 station 输出行 `" ok=" << st.nOk` 之后加 `<< " pass=" << st.nPass`；上方 Ruling 14 注释里补一句「pass= 是判定口径（rec.bOk），ok= 是引擎口径」。README 无头段的 station 行示例在 Task 10 同步。

`01视觉内核/CMakeLists.txt` 源清单里 `RunRecord.h` 之前加 `DisplayPack.h`。

- [ ] **Step 8: 编译并跑测试**

Run: `cmake --build --preset debug`；`-sf="*TestStationRunner*"` ×3（6/6）、`-sf="*TestTemplatePlugin*"`、`-sf="*TestSolutionAssembler*"`、`-sf="*TestHeadless*"` ×3；全量 ×1；`build\Debug\quartz.exe --headless --frames 20`（输出行含 `pass=`）
Expected: 零警告；全量 `test cases: 105 | 105 passed | 0 failed | 0 skipped`。

- [ ] **Step 9: DEVLOG 与提交**

```
### HH:MM - S1-a Task 4：记录持帧与显示包
- **修改文件**: `src/01视觉内核/DisplayPack.h`, `src/01视觉内核/RunRecord.h`, `src/01视觉内核/StationRunner.h`, `src/01视觉内核/StationRunner.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/HeadlessRunner.cpp`, `src/06检测工具/00模板/TemplateTool.cpp`, `src/tests/TestStationRunner.cpp`, `src/tests/TestSolutionAssembler.cpp`, `src/tests/TestTemplatePlugin.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: RunRecord 带帧（pFrame）、工位结果（bOk）与显示包（节点状态/检查项/叠加）；runOne 按拓扑序打包，判定节点优先否则 AND；StationStats.nPass 与无头 pass=；相机池按工位数加块；模板算子写 ok/items/overlay 作范例；测试 Collector 存前放帧
- **关联功能**: 视觉内核（S1 设计 §5.1–5.2）
```

```powershell
git add "src/01视觉内核/DisplayPack.h" "src/01视觉内核/RunRecord.h" "src/01视觉内核/StationRunner.h" "src/01视觉内核/StationRunner.cpp" "src/01视觉内核/CMakeLists.txt" "src/10应用/SolutionAssembler.cpp" "src/10应用/HeadlessRunner.cpp" "src/06检测工具/00模板/TemplateTool.cpp" src/tests/TestStationRunner.cpp src/tests/TestSolutionAssembler.cpp src/tests/TestTemplatePlugin.cpp DEVLOG.md
git commit -m "feat(vision): RunRecord 持帧与显示包，工位结果 pass 统计

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---
### Task 5: 桥传整条记录、节流器、工位行改吃节流器

**Files:**
- Create: `src/07适配层/RecordView.h`、`src/07适配层/DisplayThrottle.h`、`src/07适配层/DisplayThrottle.cpp`
- Modify: `src/07适配层/SignalBridge.h/.cpp`、`src/09界面/运行画面/MainWindow.h/.cpp`、`src/10应用/main.cpp`、`src/09界面/CMakeLists.txt`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestSignalBridge.cpp`（重写用例，计数不变）、`src/tests/TestDisplayThrottle.cpp`（新，+1）

**Interfaces:**
- Consumes: `RunRecord::bOk/pFrame/pDisplay`（T4）
- Produces: `quartz::ui::RecordView`、`quartz::ui::StationCounters`、`SignalBridge::recordReady(const RecordView&)`、`DisplayThrottle{onRecord, flushed, setPeriodMs, flushNow}`、`MainWindow::onFlushed(...)`

- [ ] **Step 1: 写失败的测试**

`src/tests/TestSignalBridge.cpp` 整体替换为：

```cpp
// 20260903 ZJH 桥：工位线程上的发布回调 → 主线程信号，整条记录（含帧与显示包指针）零拷贝到达
#include <doctest/doctest.h>
#include "SignalBridge.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>
#include <thread>
using namespace quartz::vision;
TEST_CASE("SignalBridge: 跨线程发布在主线程发信号，记录字段、帧与显示包指针原样到达") {
    quartz::ui::SignalBridge bridge;
    int nCalls = 0;
    quartz::ui::RecordView last;
    Qt::HANDLE hSignalThread = nullptr;
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &bridge,
                     [&](const quartz::ui::RecordView& v) { ++nCalls; last = v; hSignalThread = QThread::currentThreadId(); });
    RecordPublisher publish = bridge.publisher();
    auto pFrame = std::make_shared<quartz::abi::Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    std::thread worker([&] {
        for (quint64 i = 1; i <= 5; ++i) {
            RunRecord rec;
            rec.strStation = "工位X";
            rec.nRunSeq = i;
            rec.bHasFrame = true;
            rec.report.bOk = true;
            rec.bOk = (i % 2 == 1);
            rec.pFrame = pFrame;
            auto pPack = std::make_shared<DisplayPack>();
            pPack->bOk = rec.bOk;
            pPack->nodes.push_back({QStringLiteral("模板"), quartz::abi::ToolStatus::Ok, 100});
            rec.pDisplay = pPack;
            publish(rec);
        }
    });
    worker.join();
    QElapsedTimer timer;
    timer.start();
    while (nCalls < 5 && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);   // 20260903 ZJH 信号是 queued 的，要泵事件
    CHECK(nCalls == 5);
    CHECK(last.strStation == "工位X");
    CHECK(last.nRunSeq == 5);
    CHECK(last.bOk);
    CHECK(last.bEngineOk);
    REQUIRE(last.pFrame);
    CHECK(last.pFrame->hoImage.Width() == 64);
    REQUIRE(last.pDisplay);
    CHECK(last.pDisplay->nodes.size() == 1);
    CHECK(pFrame.use_count() == 2);                            // 20260903 ZJH 只有测试自己 + last 持着：队列里的 4 份已随事件消费释放
    CHECK(hSignalThread == QThread::currentThreadId());        // 在主线程发出，不在 worker 线程
}
```

新建 `src/tests/TestDisplayThrottle.cpp`：

```cpp
// 20260903 ZJH 节流器：每工位只留最新一条，计数累加，周期到才刷一次；被替换的记录的帧随之释放
#include <doctest/doctest.h>
#include "DisplayThrottle.h"
#include <QCoreApplication>
#include <QElapsedTimer>
using namespace quartz::ui;
using namespace quartz::vision;
namespace {
RecordView makeView(quint64 nSeq, bool bOk, bool bHasFrame = true) {
    RecordView v;
    v.strStation = "工位T"; v.nRunSeq = nSeq; v.bOk = bOk; v.bEngineOk = bHasFrame; v.bHasFrame = bHasFrame; v.nTotalUs = 1000 * static_cast<qint64>(nSeq);
    if (bHasFrame) { auto p = std::make_shared<quartz::abi::Frame>(); p->hoImage.GenImageConst("byte", 8, 8); v.pFrame = p; }
    return v;
}
}
TEST_CASE("DisplayThrottle: 周期内多条只刷一次且计数齐全，旧记录的帧被释放，flushNow 立即刷") {
    DisplayThrottle th(100);
    int nFlushes = 0;
    QString strLastStation;
    RecordView lastView;
    StationCounters lastCounters;
    QObject::connect(&th, &DisplayThrottle::flushed, &th, [&](const QString& s, const RecordView& v, const StationCounters& c) { ++nFlushes; strLastStation = s; lastView = v; lastCounters = c; });
    RecordView v1 = makeView(1, true);
    const quartz::abi::FramePtr pFirst = v1.pFrame;
    th.onRecord(v1);
    v1.pFrame.reset();                         // 20260903 ZJH 放掉测试自己那份：下面只看 pFirst 与节流器两处引用
    th.onRecord(makeView(2, false));
    th.onRecord(makeView(3, true));
    th.onRecord(makeView(4, false, false));   // 超时记录：无帧
    th.onRecord(makeView(5, true));
    CHECK(pFirst.use_count() == 1);            // 20260903 ZJH 第 1 条已被替换，节流器不再持它的帧
    CHECK(nFlushes == 0);                      // 周期没到不刷
    QElapsedTimer timer; timer.start();
    while (nFlushes < 1 && timer.elapsed() < 1000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    CHECK(nFlushes == 1);
    CHECK(strLastStation == "工位T");
    CHECK(lastView.nRunSeq == 5);
    CHECK(lastCounters.nRuns == 5);
    CHECK(lastCounters.nPass == 3);
    CHECK(lastCounters.nNotOk == 1);
    CHECK(lastCounters.nTimeouts == 1);
    CHECK(lastCounters.nLastUs == 5000);
    th.onRecord(makeView(6, true));
    th.flushNow();
    CHECK(nFlushes == 2);
    CHECK(lastCounters.nRuns == 6);
    th.flushNow();                             // 没有新记录：不刷
    CHECK(nFlushes == 2);
}
```

`src/tests/CMakeLists.txt` 源清单里 `TestSignalBridge.cpp` 之后加 `TestDisplayThrottle.cpp`。

- [ ] **Step 2: 跑测试确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译错误（`RecordView`、`recordReady`、`DisplayThrottle` 不存在）。

- [ ] **Step 3: 写 `src/07适配层/RecordView.h`**

```cpp
#pragma once
#include "DisplayPack.h"
#include "Frame.h"
#include <QMetaType>
#include <QString>
#include <memory>

namespace quartz::ui {

// 20260903 ZJH 桥递给界面的一条记录（S1 设计 §5.3）：标量拷一份，帧与显示包只拷指针。bOk 是工位结果（判定口径），
// bEngineOk 是引擎「全部节点 Ok」（S0-b3 的口径），两者都给，界面按 §2 原则 3 只显示 bOk
struct RecordView {
    QString strStation;
    quint64 nRunSeq = 0;
    bool    bOk = false;
    bool    bEngineOk = false;
    bool    bAborted = false;
    bool    bHasFrame = false;
    qint64  nTotalUs = 0;
    quint64 nQueueDropped = 0;
    abi::FramePtr                              pFrame;     // 帧持池；节流器每工位只留最新一条，旧的随之释放
    std::shared_ptr<const vision::DisplayPack> pDisplay;
};

// 20260903 ZJH 节流器给界面的计数快照：nPass 判定口径，nNotOk = 有帧、未中止、判定不通过
struct StationCounters {
    quint64 nRuns = 0, nPass = 0, nNotOk = 0, nAborted = 0, nTimeouts = 0, nDropped = 0;
    qint64  nLastUs = 0;
};

}
Q_DECLARE_METATYPE(quartz::ui::RecordView)
Q_DECLARE_METATYPE(quartz::ui::StationCounters)
```

- [ ] **Step 4: `SignalBridge` 改传 `RecordView`**

`SignalBridge.h`：`#include "RecordView.h"`；类注释第一段改为「把整条记录（标量拷贝 + 帧与显示包的 shared_ptr）queued 投递到本对象所在线程再发信号；像素不拷（用户决策 6）」；构造函数里注册元类型；信号改为：

```cpp
public:
    explicit SignalBridge(QObject* pParent = nullptr) : QObject(pParent) {
        // 20260903 ZJH queued 信号带自定义类型必须先注册，否则连接时静默失败、一条记录都到不了
        qRegisterMetaType<quartz::ui::RecordView>("quartz::ui::RecordView");
        qRegisterMetaType<quartz::ui::StationCounters>("quartz::ui::StationCounters");
    }
    vision::RecordPublisher publisher();
signals:
    void recordReady(const quartz::ui::RecordView& view);
```

`SignalBridge.cpp`：

```cpp
vision::RecordPublisher SignalBridge::publisher() {
    return [this](const vision::RunRecord& rec) {
        // 20260903 ZJH 标量拷出来、帧与显示包只加引用；回调返回后 rec 就没了，但 shared_ptr 把帧与显示包留住了
        RecordView v;
        v.strStation = rec.strStation;
        v.nRunSeq = rec.nRunSeq;
        v.bOk = rec.bOk;
        v.bEngineOk = rec.report.bOk;
        v.bAborted = rec.report.bAborted;
        v.bHasFrame = rec.bHasFrame;
        v.nTotalUs = rec.report.nTotalUs;
        v.nQueueDropped = rec.queueStats.nDropped;
        v.pFrame = rec.pFrame;
        v.pDisplay = rec.pDisplay;
        QMetaObject::invokeMethod(this, [this, v = std::move(v)] { emit recordReady(v); }, Qt::QueuedConnection);
    };
}
```

- [ ] **Step 5: 写 `DisplayThrottle.h/.cpp`**

`DisplayThrottle.h`：

```cpp
#pragma once
#include "RecordView.h"
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>

namespace quartz::ui {

// 20260903 ZJH 节流器（S1 设计 §5.3 / S0-b3 终审 M10）：桥每条记录都到，界面不能每条都画。每工位只留最新一条记录
// （旧的随之释放帧，池块不被显示占住），计数在内存里累加，周期到把「最新记录 + 计数快照」刷给界面一次。
// 住在主线程，槽由桥的信号直连调用
class DisplayThrottle : public QObject {
    Q_OBJECT
public:
    explicit DisplayThrottle(int nPeriodMs = 100, QObject* pParent = nullptr);
    void setPeriodMs(int nPeriodMs) { m_nPeriodMs = nPeriodMs < 10 ? 10 : nPeriodMs; }
    void flushNow();   // 20260903 ZJH 有脏工位就立刻刷（测试与「冻结解除」用）
public slots:
    void onRecord(const quartz::ui::RecordView& view);
signals:
    void flushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);
private:
    struct Slot { RecordView latest; StationCounters counters; };
    void flush();
    QMap<QString, Slot> m_mapSlots;
    QSet<QString>       m_setDirty;
    QTimer              m_timer;
    int                 m_nPeriodMs;
};

}
```

`DisplayThrottle.cpp`：

```cpp
#include "DisplayThrottle.h"

namespace quartz::ui {

DisplayThrottle::DisplayThrottle(int nPeriodMs, QObject* pParent) : QObject(pParent), m_nPeriodMs(nPeriodMs < 10 ? 10 : nPeriodMs) {
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &DisplayThrottle::flush);
}

void DisplayThrottle::onRecord(const RecordView& view) {
    Slot& slot = m_mapSlots[view.strStation];
    StationCounters& c = slot.counters;
    ++c.nRuns;
    // 20260903 ZJH 四个互斥桶（与 S0-b3 工位行一致）：没帧（软触发超时）优先于中止，中止优先于判定；判定用工位结果 bOk
    if (!view.bHasFrame) ++c.nTimeouts;
    else if (view.bAborted) ++c.nAborted;
    else if (view.bOk) ++c.nPass;
    else ++c.nNotOk;
    c.nDropped = view.nQueueDropped;   // 队列累计值，覆盖即最新
    c.nLastUs = view.nTotalUs;
    slot.latest = view;                // 20260903 ZJH 覆盖即释放上一条的帧与显示包
    m_setDirty.insert(view.strStation);
    if (!m_timer.isActive()) m_timer.start(m_nPeriodMs);
}

void DisplayThrottle::flushNow() { m_timer.stop(); flush(); }

void DisplayThrottle::flush() {
    if (m_setDirty.isEmpty()) return;
    const QSet<QString> setDirty = m_setDirty;   // 20260903 ZJH 先拷一份再发信号：接收方槽里可能再喂记录进来
    m_setDirty.clear();
    for (const QString& strStation : setDirty) {
        const auto it = m_mapSlots.constFind(strStation);
        if (it != m_mapSlots.constEnd()) emit flushed(strStation, it->latest, it->counters);
    }
}

}
```

- [ ] **Step 6: `MainWindow` 改吃节流器输出**

`MainWindow.h`：`#include "RecordView.h"`；`public slots` 里的 `onRecord(...)` 声明整条换成：

```cpp
    // 20260903 ZJH S1：接 DisplayThrottle::flushed（主线程，≤ 10 次/秒/工位）；一次刷新拿到的是计数快照与最新记录，
    // 记录里的帧与显示包本任务不用（HalconView/检查项面板在 S1-b 接），只更新工位行与状态栏
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);
```

私有 `struct Counter` 删掉，`m_mapCounter` 类型改为 `QMap<QString, quartz::ui::StationCounters>`，`m_nTotal` 保留。

`MainWindow.cpp`：`onRecord` 整个函数替换为：

```cpp
void MainWindow::onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters) {
    Q_UNUSED(latest);   // 20260903 ZJH 帧与显示包 S1-b 才画
    const auto it = m_mapCounter.constFind(strStation);
    const quint64 nBefore = it == m_mapCounter.constEnd() ? 0 : it->nRuns;
    m_mapCounter.insert(strStation, counters);
    m_nTotal += counters.nRuns - nBefore;   // 20260903 ZJH 总记录数按增量累加：每工位的 nRuns 是累计值
    refreshRow(strStation);
    statusBar()->showMessage(m_strStatusBase + QStringLiteral(" | 记录 %1").arg(m_nTotal));
}
```

`refreshRow` 里 `const Counter cZero;` 改为 `const quartz::ui::StationCounters cZero;`，`const Counter& c` 改为 `const quartz::ui::StationCounters& c`，文本里的「通过」取 `c.nPass`（判定口径，§2 原则 3），其余字段名同名不变。头文件类注释里「显示的『通过』是引擎的 bOk 汇总，S1 换成判定算子的结果」改为「显示的『通过』是工位结果 bOk（判定算子或各节点 AND）」。

- [ ] **Step 7: `main.cpp` 接线与 CMake**

`main.cpp`：`#include "DisplayThrottle.h"`；在 `quartz::ui::SignalBridge bridge;` 之后加 `quartz::ui::DisplayThrottle throttle;   // 20260903 ZJH 桥 → 节流器 → 窗口；与桥同寿命，声明在装配器之前`；把 `QObject::connect(&bridge, &SignalBridge::recordPublished, &window, &MainWindow::onRecord);` 换成两条：

```cpp
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &throttle, &quartz::ui::DisplayThrottle::onRecord);
    QObject::connect(&throttle, &quartz::ui::DisplayThrottle::flushed, &window, &quartz::ui::MainWindow::onFlushed);
```

声明顺序注释里的「桥 → 装配器 → 方案 → 窗口」改为「桥、节流器 → 装配器 → 方案 → 窗口」。

`src/09界面/CMakeLists.txt` 源清单加 `${QZ_ADAPTER_DIR}/RecordView.h`、`${QZ_ADAPTER_DIR}/DisplayThrottle.h`、`${QZ_ADAPTER_DIR}/DisplayThrottle.cpp`。

- [ ] **Step 8: 编译并跑测试**

Run: `cmake --build --preset debug`；`-sf="*TestSignalBridge*"` ×3、`-sf="*TestDisplayThrottle*"` ×3；全量 ×1；`build\Debug\quartz.exe --headless --frames 20` 退出 0
Expected: 零警告；全量 `test cases: 106 | 106 passed | 0 failed | 0 skipped`。不启动交互界面。

- [ ] **Step 9: DEVLOG 与提交**

```
### HH:MM - S1-a Task 5：桥传整条记录与节流器
- **修改文件**: `src/07适配层/RecordView.h`, `src/07适配层/SignalBridge.h`, `src/07适配层/SignalBridge.cpp`, `src/07适配层/DisplayThrottle.h`, `src/07适配层/DisplayThrottle.cpp`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/TestSignalBridge.cpp`, `src/tests/TestDisplayThrottle.cpp`, `src/tests/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: RecordView（标量 + 帧与显示包指针）经桥 queued 到主线程；DisplayThrottle 每工位留最新一条、计数累加、100 ms 刷一次；工位行改吃节流器输出，「通过」改为判定口径；两个用例
- **关联功能**: 适配层与界面（S1 设计 §5.3）
```

```powershell
git add "src/07适配层/RecordView.h" "src/07适配层/SignalBridge.h" "src/07适配层/SignalBridge.cpp" "src/07适配层/DisplayThrottle.h" "src/07适配层/DisplayThrottle.cpp" "src/09界面/运行画面/MainWindow.h" "src/09界面/运行画面/MainWindow.cpp" "src/10应用/main.cpp" "src/09界面/CMakeLists.txt" src/tests/TestSignalBridge.cpp src/tests/TestDisplayThrottle.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(ui): 桥传整条记录，DisplayThrottle 节流，工位行改判定口径

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---
### Task 6: 图像源与判定算子 DLL

**Files:**
- Create: `src/06检测工具/01图像源/CMakeLists.txt`、`Plugin.cpp`、`ImageSourceParams.h/.cpp`、`ImageSourceTool.h/.cpp`；`src/06检测工具/06判定/CMakeLists.txt`、`Plugin.cpp`、`JudgeParams.h/.cpp`、`JudgeTool.h/.cpp`
- Modify: `src/06检测工具/CMakeLists.txt`（两个 `add_subdirectory`）、`src/tests/plugins/CMakeLists.txt`（`add_dependencies`）、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestImageSource.cpp`（+1）、`src/tests/TestJudge.cpp`（+2）

**Interfaces:**
- Consumes: `abi::CheckItem/OverlayItem/kField*`（T1）、`abi::ResultTable::setImage/scalar/scalarKeys`（既有）
- Produces: 算子类型名 `ImageSource`（输出 `image`、`width`、`height`、`ok`、`items`、`overlay`）与 `Judge`（输出 `ok`、`rule1Value…rule4Value`、`items`（只含规则项）、`overlay`（空））

**本任务的两条裁定（计划层面细化 spec §3.5）**：判定算子的 `items` **只含规则项**——上游各节点的检查项由工位线程打包时按节点收（T4），判定再复制一份会让显示包重复；`useNodes` 为空时「全部上游」= 结果表里带 `节点.ok` 键的所有节点（判定自己除外），不需要拓扑信息。

- [ ] **Step 1: 写失败的测试**

`src/tests/TestImageSource.cpp`：

```cpp
// 20260903 ZJH 图像源：帧 → 结果表 image/width/height，多通道转灰度；没帧 BadInput；ok/items/overlay 键齐全
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <HalconCpp.h>
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const QString& strType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(strType);
}
}
TEST_CASE("图像源: 灰度直通、RGB 转灰度、无帧 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    CHECK(pTool->category() == "采集");
    CHECK(pTool->paramSpecs().size() == 1);
    CHECK(pTool->paramSpecs()[0].strKey == "toGray");
    CHECK(pTool->paramSpecs()[0].tier == ParamTier::Field);
    CHECK_FALSE(pTool->paramSpecs()[0].strGroup.isEmpty());
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "图像源";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.hasImage("图像源.image"));
    CHECK(table.image("图像源.image").Width() == 64);
    CHECK(table.scalar("图像源.width")[0].toLongLong() == 64);
    CHECK(table.scalar("图像源.height")[0].toLongLong() == 48);
    CHECK(table.scalar("图像源.ok")[0].toBool());
    CHECK(table.hasScalar("图像源.items"));
    CHECK(table.hasScalar("图像源.overlay"));
    // 20260903 ZJH RGB 三通道 → 灰度单通道
    auto pRgb = std::make_shared<Frame>();
    HalconCpp::HImage r, g, b;
    r.GenImageConst("byte", 32, 32); g.GenImageConst("byte", 32, 32); b.GenImageConst("byte", 32, 32);
    pRgb->hoImage = r.Compose3(g, b);
    rc.frame = pRgb;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").CountChannels() == 1);
    ps.set("toGray", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").CountChannels() == 3);
    // 20260903 ZJH 没帧：BadInput，ok=false
    rc.frame.reset();
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK_FALSE(table.scalar("图像源.ok")[0].toBool());
    CHECK_FALSE(ctx.strError.isEmpty());
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("ImageSource");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    CHECK(o.value("toGray").toBool() == false);
}
```

`src/tests/TestJudge.cpp`：

```cpp
// 20260903 ZJH 判定：上游 ok 的 AND + 四槽规则（差/比、限值、缺字段 NaN 不通过）；items 只含规则项
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
std::unique_ptr<ITool> loadJudge(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Judge"));
}
// 20260903 ZJH 造一张带两个上游节点的结果表：找圆 diameter=42、卡尺 value=9，各自 ok 可指定
ResultTable makeTable(bool bCircleOk, bool bCaliperOk) {
    ResultTable t;
    t.setScalar("找圆", "diameter", {42.0});
    t.setScalar("找圆", kFieldOk, {bCircleOk});
    CheckItem d; d.strName = "直径"; d.dValue = 42.0; d.bOk = bCircleOk;
    t.setScalar("找圆", kFieldItems, checkItemsToList({d}));
    t.setScalar("卡尺", "value", {9.0});
    t.setScalar("卡尺", kFieldOk, {bCaliperOk});
    t.setScalar("图像源", kFieldOk, {true});
    return t;
}
}
TEST_CASE("判定: 上游 AND、规则差值在限内通过、缺字段 NaN 不通过、useNodes 显式指定") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadJudge(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "判定");
    bool bHasRule4Name = false;
    for (const ParamSpec& s : pTool->paramSpecs()) { if (s.strKey == "rule4Name") { bHasRule4Name = true; CHECK(s.tier == ParamTier::Judge); CHECK(s.strGroup == "规则4"); } }
    CHECK(bHasRule4Name);
    ParamSet ps;
    ps.set("rule1Left", "找圆.diameter"); ps.set("rule1Right", "卡尺.value"); ps.set("rule1Op", "diff");
    ps.set("rule1Min", 30.0); ps.set("rule1Max", 36.0); ps.set("rule1Name", "直径−环宽");
    ps.set("rule2Left", "找圆.diameter"); ps.set("rule2Right", "卡尺.value"); ps.set("rule2Op", "ratio"); ps.set("rule2Name", "直径/环宽");   // 不限：恒通过
    ps.set("rule3Left", "找圆.nope"); ps.set("rule3Right", "卡尺.value"); ps.set("rule3Op", "diff"); ps.set("rule3Name", "缺字段");
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table = makeTable(true, true);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "判定";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);                              // 20260903 ZJH 业务结果不是故障：状态永远 Ok
    CHECK_FALSE(table.scalar("判定.ok")[0].toBool());                        // 规则 3 缺字段 → 工位不通过
    CHECK(table.scalar("判定.rule1Value")[0].toDouble() == doctest::Approx(33.0));
    CHECK(table.scalar("判定.rule2Value")[0].toDouble() == doctest::Approx(42.0 / 9.0));
    CHECK(std::isnan(table.scalar("判定.rule3Value")[0].toDouble()));
    CHECK(ctx.strError.contains("找圆.nope"));
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("判定.items"));
    REQUIRE(items.size() == 3);                                             // 只含规则项，不复制上游的「直径」
    CHECK(items[0].strName == "直径−环宽"); CHECK(items[0].bOk); CHECK(items[0].dValue == doctest::Approx(33.0));
    CHECK(items[1].bOk);
    CHECK_FALSE(items[2].bOk);
    // 20260903 ZJH 去掉规则 3：全通过
    ps.set("rule3Left", ""); ps.set("rule3Right", ""); ps.set("rule3Name", "");
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("判定.ok")[0].toBool());
    // 20260903 ZJH 上游卡尺不通过 → AND 为假；只勾找圆则不受卡尺影响
    ResultTable t2 = makeTable(true, false);
    rc.pTable = &t2;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(t2.scalar("判定.ok")[0].toBool());
    ps.set("useNodes", "找圆");
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(t2.scalar("判定.ok")[0].toBool());
    ps.set("useNodes", "找圆;不存在");
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(t2.scalar("判定.ok")[0].toBool());                          // 点名的节点没有 ok 键：当不通过并说明
    CHECK(ctx.strError.contains("不存在"));
}
TEST_CASE("判定: 规则限值越界钳制回显，load(save()) 恒等，空槽跳过") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadJudge(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("rule1Min", -5e9);                                               // 越下界 → 钳到 -1e9（不限）
    QStringList fixes;
    QString strErr;
    ParamSet checked = ps;
    REQUIRE(ParamSet::validate(pTool->paramSpecs(), checked, &strErr, &fixes));
    CHECK(checked.value("rule1Min").toDouble() == doctest::Approx(-1e9));
    CHECK_FALSE(fixes.isEmpty());
    REQUIRE(pTool->applyParams(checked, &strErr));
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("Judge");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    ResultTable t; t.setScalar("A", kFieldOk, {true});
    RunContext rc; rc.pTable = &t;
    ToolContext ctx(rc); ctx.strNode = "判定";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(t.scalar("判定.ok")[0].toBool());                                  // 没有规则、上游全 ok
    CHECK(checkItemsFromList(t.scalar("判定.items")).isEmpty());
}
```

`src/tests/CMakeLists.txt` 源清单加 `TestImageSource.cpp`、`TestJudge.cpp`；`src/tests/plugins/CMakeLists.txt` 末尾加 `add_dependencies(quartz_tests quartz_tool_imagesource quartz_tool_judge)`。

- [ ] **Step 2: 跑测试确认失败**

Run: `cmake --build --preset debug --target quartz_tests` 后 `build\Debug\quartz_tests.exe -sf="*TestImageSource*"`
Expected: 编译通过（测试只用 abi 类型），运行时 `registry.create("ImageSource")` 为空 → `REQUIRE(pTool)` 失败。

- [ ] **Step 3: 图像源算子**

`src/06检测工具/01图像源/CMakeLists.txt`：

```cmake
quartz_add_tool_plugin(quartz_tool_imagesource
    SOURCES ImageSourceParams.h ImageSourceParams.cpp ImageSourceTool.h ImageSourceTool.cpp Plugin.cpp)
```

`Plugin.cpp`（与模板同形，只换类名）：

```cpp
// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "ImageSourceTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>
namespace {
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    QString strErr;
    if (!registry.registerTool(quartz::tools::ImageSourceTool::staticTypeName(),
                               [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::ImageSourceTool); }, &strErr)) {
        qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3").arg(QLatin1String(QUARTZ_PLUGIN_NAME), quartz::tools::ImageSourceTool::staticTypeName(), strErr)));
    }
}
```

`ImageSourceParams.h`：

```cpp
#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QVector>
namespace quartz::tools {
// 20260903 ZJH 图像源参数：只有一个「转灰度」；参数声明与映射与算法文件分开（06检测工具 README 的分工）
class ImageSourceParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    bool toGray() const { return m_bToGray; }
private:
    bool m_bToGray = true;
};
}
```

`ImageSourceParams.cpp`：

```cpp
#include "ImageSourceParams.h"
namespace quartz::tools {
const QVector<abi::ParamSpec>& ImageSourceParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        abi::ParamSpec gray;
        gray.strKey = QStringLiteral("toGray");
        gray.strLabel = QStringLiteral("转灰度");
        gray.tier = abi::ParamTier::Field;
        gray.strGroup = QStringLiteral("采集");
        gray.type = abi::ParamType::Bool;
        gray.varDefault = true;
        gray.strTip = QStringLiteral("多通道相机图转单通道灰度；S1 的四个算子都只吃灰度");
        return QVector<abi::ParamSpec>{gray};
    }();
    return s_vecSpecs;
}
bool ImageSourceParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!abi::ParamSet::validate(specs(), checked, pErr)) return false;
    m_bToGray = checked.value(QStringLiteral("toGray")).toBool();
    return true;
}
void ImageSourceParams::toJson(QJsonObject& o) const { o.insert(QStringLiteral("toGray"), m_bToGray); }
void ImageSourceParams::fromJson(const QJsonObject& o) { m_bToGray = o.value(QStringLiteral("toGray")).toBool(true); }
}
```

`ImageSourceTool.h`：

```cpp
#pragma once
#include "ITool.h"
#include "ImageSourceParams.h"
namespace quartz::tools {
// 20260903 ZJH 图像源（S1 设计 §3.1）：每条流程的头节点，把帧交进结果表 image，后面的算子都从它取图
class ImageSourceTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ImageSource"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("图像源"); }
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ImageSourceParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    ImageSourceParams m_params;
};
}
```

`ImageSourceTool.cpp`：

```cpp
#include "ImageSourceTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <HalconCpp.h>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
}
QVector<abi::FieldDesc> ImageSourceTool::outputFields() const {
    return {field("image", "图像", QMetaType::UnknownType), field("width", "图宽", QMetaType::LongLong, "px"), field("height", "图高", QMetaType::LongLong, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus ImageSourceTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    // 20260903 ZJH S1 约定：每轮先清本节点的三个键
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    const abi::Frame* pFrame = ctx.frame();
    if (!pFrame) { ctx.strError = QStringLiteral("no frame"); return abi::ToolStatus::BadInput; }
    try {
        HalconCpp::HImage img = pFrame->hoImage;
        if (m_params.toGray() && img.CountChannels() > 1) img = img.Rgb1ToGray();   // 20260903 ZJH 三通道转灰度；单通道原样引用，不拷贝
        table.setImage(ctx.strNode, QStringLiteral("image"), img);
        table.setScalar(ctx.strNode, QStringLiteral("width"), {static_cast<qlonglong>(img.Width())});
        table.setScalar(ctx.strNode, QStringLiteral("height"), {static_cast<qlonglong>(img.Height())});
    } catch (HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
    return abi::ToolStatus::Ok;
}
}
```

- [ ] **Step 4: 判定算子**

`src/06检测工具/06判定/CMakeLists.txt`：

```cmake
quartz_add_tool_plugin(quartz_tool_judge
    SOURCES JudgeParams.h JudgeParams.cpp JudgeTool.h JudgeTool.cpp Plugin.cpp)
```

`Plugin.cpp` 同图像源，把 `ImageSourceTool` 换成 `JudgeTool`、头文件换成 `JudgeTool.h`。

`JudgeParams.h`：

```cpp
#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QStringList>
#include <QVector>
#include <array>
namespace quartz::tools {
// 20260903 ZJH 判定参数（S1 设计 §3.5，用户决策 3）：useNodes 与固定 4 槽规则，每槽 6 个键 rule{K}Left/Right/Op/Min/Max/Name
struct JudgeRule {
    QString strLeft, strRight, strOp = QStringLiteral("diff"), strName;
    double  dMin = -1e9, dMax = 1e9;
    bool empty() const { return strLeft.isEmpty() && strRight.isEmpty(); }
};
class JudgeParams {
public:
    static constexpr int kRules = 4;
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    const QStringList& useNodes() const { return m_lstUseNodes; }
    const std::array<JudgeRule, kRules>& rules() const { return m_rules; }
private:
    static QString key(int nRule, const char* szSuffix) { return QStringLiteral("rule%1%2").arg(nRule + 1).arg(QLatin1String(szSuffix)); }
    QStringList                   m_lstUseNodes;
    std::array<JudgeRule, kRules> m_rules;
};
}
```

`JudgeParams.cpp`：

```cpp
#include "JudgeParams.h"
namespace quartz::tools {
const QVector<abi::ParamSpec>& JudgeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        QVector<abi::ParamSpec> vec;
        abi::ParamSpec use;
        use.strKey = QStringLiteral("useNodes"); use.strLabel = QStringLiteral("参与节点"); use.tier = abi::ParamTier::Field; use.strGroup = QStringLiteral("汇总");
        use.type = abi::ParamType::Text; use.varDefault = QString(); use.strTip = QStringLiteral("参与 AND 的上游节点名，分号分隔；空 = 全部上游");
        vec.push_back(use);
        for (int i = 0; i < kRules; ++i) {
            const QString strGroup = QStringLiteral("规则%1").arg(i + 1);
            auto add = [&](const char* szSuffix, const char* szLabel, abi::ParamType type, const QVariant& varDefault) {
                abi::ParamSpec s;
                s.strKey = key(i, szSuffix); s.strLabel = QString::fromUtf8(szLabel); s.tier = abi::ParamTier::Judge; s.strGroup = strGroup; s.type = type; s.varDefault = varDefault;
                if (type == abi::ParamType::Double) { s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; }
                if (type == abi::ParamType::Enum) { s.lstEnumText = {QStringLiteral("差值（左−右）"), QStringLiteral("比值（左÷右）")}; s.lstEnumValue = {QStringLiteral("diff"), QStringLiteral("ratio")}; }
                vec.push_back(s);
            };
            add("Left", "左字段", abi::ParamType::Text, QString());
            add("Right", "右字段", abi::ParamType::Text, QString());
            add("Op", "运算", abi::ParamType::Enum, QStringLiteral("diff"));
            add("Min", "下限", abi::ParamType::Double, -1e9);
            add("Max", "上限", abi::ParamType::Double, 1e9);
            add("Name", "显示名", abi::ParamType::Text, QString());
        }
        return vec;
    }();
    return s_vecSpecs;
}
bool JudgeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!abi::ParamSet::validate(specs(), checked, pErr)) return false;
    m_lstUseNodes.clear();
    for (const QString& s : checked.value(QStringLiteral("useNodes")).toString().split(QLatin1Char(';'), Qt::SkipEmptyParts)) m_lstUseNodes << s.trimmed();
    for (int i = 0; i < kRules; ++i) {
        JudgeRule& r = m_rules[static_cast<size_t>(i)];
        r.strLeft = checked.value(key(i, "Left")).toString().trimmed();
        r.strRight = checked.value(key(i, "Right")).toString().trimmed();
        r.strOp = checked.value(key(i, "Op")).toString();
        r.dMin = checked.value(key(i, "Min")).toDouble();
        r.dMax = checked.value(key(i, "Max")).toDouble();
        r.strName = checked.value(key(i, "Name")).toString();
    }
    return true;
}
void JudgeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("useNodes"), m_lstUseNodes.join(QLatin1Char(';')));
    for (int i = 0; i < kRules; ++i) {
        const JudgeRule& r = m_rules[static_cast<size_t>(i)];
        o.insert(key(i, "Left"), r.strLeft); o.insert(key(i, "Right"), r.strRight); o.insert(key(i, "Op"), r.strOp);
        o.insert(key(i, "Min"), r.dMin); o.insert(key(i, "Max"), r.dMax); o.insert(key(i, "Name"), r.strName);
    }
}
void JudgeParams::fromJson(const QJsonObject& o) {
    abi::ParamSet ps = abi::ParamSet::fromJson(o);
    QString strErr;
    fromSet(ps, &strErr);   // 20260903 ZJH 走同一条校验：坏值钳回来，load(save()) 仍恒等
}
}
```

`JudgeTool.h`：

```cpp
#pragma once
#include "ITool.h"
#include "JudgeParams.h"
namespace quartz::tools {
// 20260903 ZJH 判定（S1 设计 §3.5）：不读图；工位 ok = 参与节点 ok 的 AND 且各规则 ok；items 只含规则项（上游检查项由工位线程按节点打包）
class JudgeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Judge"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("判定"); }
    QString category() const override { return QStringLiteral("判定"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return JudgeParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    JudgeParams m_params;
};
}
```

`JudgeTool.cpp`：

```cpp
#include "JudgeTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <QStringList>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.bMultiRow = bMulti; return f;
}
// 20260903 ZJH 取一个「节点.字段」的第一个数值；缺键或非数值返回 NaN 并把键名记进 lstMissing
double scalarOf(const abi::ResultTable& table, const QString& strKey, QStringList& lstMissing) {
    if (!table.hasScalar(strKey)) { lstMissing << strKey; return std::numeric_limits<double>::quiet_NaN(); }
    const QVariantList lst = table.scalar(strKey);
    bool bOk = false;
    const double d = lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst.first().toDouble(&bOk);
    if (!bOk) { lstMissing << strKey; return std::numeric_limits<double>::quiet_NaN(); }
    return d;
}
}
QVector<abi::FieldDesc> JudgeTool::outputFields() const {
    QVector<abi::FieldDesc> vec{field(abi::kFieldOk, "通过", QMetaType::Bool)};
    for (int i = 1; i <= JudgeParams::kRules; ++i) vec.push_back(field(QStringLiteral("rule%1Value").arg(i).toUtf8().constData(), "规则值", QMetaType::Double));
    vec.push_back(field(abi::kFieldItems, "检查项", QMetaType::QVariantList, true));
    vec.push_back(field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, true));
    return vec;
}
abi::ToolStatus JudgeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    QStringList lstMissing;
    // 20260903 ZJH 参与节点：显式列表，或结果表里所有带 .ok 的节点（自己除外）——不需要拓扑信息，上游跑过的都在表里
    QStringList lstNodes = m_params.useNodes();
    if (lstNodes.isEmpty()) {
        const QString strSuffix = QLatin1Char('.') + QLatin1String(abi::kFieldOk);
        for (const QString& strKey : table.scalarKeys()) {
            if (!strKey.endsWith(strSuffix)) continue;
            const QString strNode = strKey.left(strKey.size() - strSuffix.size());
            if (strNode != ctx.strNode) lstNodes << strNode;
        }
    }
    bool bAll = true;
    for (const QString& strNode : lstNodes) {
        const QString strKey = abi::ResultTable::keyOf(strNode, QLatin1String(abi::kFieldOk));
        if (!table.hasScalar(strKey)) { bAll = false; lstMissing << strKey; continue; }   // 点名的节点没跑/没 ok：当不通过
        const QVariantList lst = table.scalar(strKey);
        if (lst.isEmpty() || !lst.first().toBool()) bAll = false;
    }
    QVector<abi::CheckItem> vecItems;
    for (int i = 0; i < JudgeParams::kRules; ++i) {
        const JudgeRule& r = m_params.rules()[static_cast<size_t>(i)];
        const QString strValueKey = QStringLiteral("rule%1Value").arg(i + 1);
        if (r.empty()) { table.setScalar(ctx.strNode, strValueKey, {}); continue; }
        const double dLeft = scalarOf(table, r.strLeft, lstMissing);
        const double dRight = scalarOf(table, r.strRight, lstMissing);
        double dValue = std::numeric_limits<double>::quiet_NaN();
        if (r.strOp == QStringLiteral("ratio")) { if (dRight != 0.0) dValue = dLeft / dRight; }   // 除零 → NaN → 不通过
        else dValue = dLeft - dRight;
        abi::CheckItem item;
        item.strName = r.strName.isEmpty() ? QStringLiteral("规则%1").arg(i + 1) : r.strName;
        item.strSource = abi::ResultTable::keyOf(ctx.strNode, strValueKey);
        item.dValue = dValue; item.dMin = r.dMin; item.dMax = r.dMax;
        item.bOk = abi::CheckItem::inRange(dValue, r.dMin, r.dMax);
        bAll = bAll && item.bOk;
        vecItems.push_back(item);
        table.setScalar(ctx.strNode, strValueKey, {dValue});
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(vecItems));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bAll});
    if (!lstMissing.isEmpty()) ctx.strError = QStringLiteral("缺字段：%1").arg(lstMissing.join(QLatin1String(", ")));
    return abi::ToolStatus::Ok;   // 20260903 ZJH 不通过是业务结果，不是故障；缺字段也只在 strError 说明
}
}
```

`src/06检测工具/CMakeLists.txt` 加 `add_subdirectory(01图像源)`、`add_subdirectory(06判定)`。

- [ ] **Step 5: 编译并跑测试**

Run: `cmake --build --preset debug`；`-sf="*TestImageSource*"` ×3、`-sf="*TestJudge*"` ×3、`-sf="*TestHeadless*"` ×1（真插件目录多了两个 DLL，空目录用例走临时根不受影响）；全量 ×1
Expected: 零警告；全量 `test cases: 109 | 109 passed | 0 failed | 0 skipped`；`build\Debug\plugins\tools\` 下有 `quartz_tool_imagesource.dll`、`quartz_tool_judge.dll`。

- [ ] **Step 6: DEVLOG 与提交**

```
### HH:MM - S1-a Task 6：图像源与判定算子
- **修改文件**: `src/06检测工具/01图像源/*`, `src/06检测工具/06判定/*`, `src/06检测工具/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestImageSource.cpp`, `src/tests/TestJudge.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 图像源 DLL（帧 → image/width/height，转灰度可选，无帧 BadInput）；判定 DLL（useNodes AND + 四槽规则差/比、限值哨兵、缺字段 NaN 不通过，items 只含规则项）；三个用例
- **关联功能**: 检测工具（S1 设计 §3.1、§3.5）
```

```powershell
git add "src/06检测工具/01图像源" "src/06检测工具/06判定" "src/06检测工具/CMakeLists.txt" src/tests/plugins/CMakeLists.txt src/tests/CMakeLists.txt src/tests/TestImageSource.cpp src/tests/TestJudge.cpp DEVLOG.md
git commit -m "feat(tools): 图像源与判定算子 DLL

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---
### Task 7: 形状匹配算子 DLL（训练链与模型持久化）

**Files:**
- Create: `src/06检测工具/02形状匹配/CMakeLists.txt`、`Plugin.cpp`、`ShapeMatchParams.h/.cpp`、`ShapeMatchTool.h/.cpp`
- Modify: `src/06检测工具/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestShapeMatch.cpp`（+2）

**Interfaces:**
- Consumes: `abi::resolveRecipePath`（T1）、`abi::CheckItem/OverlayItem`（T1）、`ResultTable::setFrameMat/setImage/image`（既有）
- Produces: 算子类型名 `ShapeMatch`；输出 `base`（HHomMat2D）、`row`、`col`、`angle`（°）、`score`、`found`、`ok`、`items`（「分数」）、`overlay`（模型轮廓）；参数键按 spec §3.2

**坐标系约定（本任务定，卡尺/找圆按它用）**：`base` 是「参考图坐标 → 当前图坐标」的刚体变换。HALCON 把模型原点放在 ROI 区域的重心（`rect1` 即几何中心 `((r1+r2)/2, (c1+c2)/2)`），找到位姿 `(row, col, angle)` 时该点落到 `(row, col)`，所以 `base = VectorAngleToRigid(refRow, refCol, 0, row, col, angle)`；下游把定义在参考图上的 ROI 经 `base` 变换到当前图。角度对外一律**度**，进 HALCON 时乘 `π/180`。

- [ ] **Step 1: 写失败的测试**

`src/tests/TestShapeMatch.cpp`：

```cpp
// 20260903 ZJH 形状匹配：合成参考图训练（applyParams 里的唯一重活）→ 平移旋转后的图上找到并给出位姿/基准系；
// .shm 落盘后第二个实例只靠 modelFile 就能用；无模型 ConfigError；load(save()) 恒等
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QUuid>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadShapeMatch(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ShapeMatch"));
}
struct DirGuard { QString strDir; ~DirGuard() { QDir(strDir).removeRecursively(); } };
// 20260903 ZJH 合成零件：200×200 暗底，中央一块 60×40 亮矩形 + 右上角一个亮圆（打破旋转对称，角度才唯一）
HImage synthPart() {
    HImage img;
    img.GenImageConst("byte", 200, 200);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;  dot.GenCircle(70.0, 140.0, 8.0);
    img = img.PaintRegion(rect, 220.0, "fill");
    img = img.PaintRegion(dot, 220.0, "fill");
    return img;
}
// 20260903 ZJH 绕 (100,100) 转 angleDeg 再平移 (dRow, dCol)：HALCON 自己的约定生成，找到的角度就该等于 angleDeg
HImage moved(const HImage& src, double dRow, double dCol, double dAngleDeg) {
    HHomMat2D mat;
    mat.HomMat2dIdentity();
    mat = mat.HomMat2dRotate(dAngleDeg * 3.14159265358979 / 180.0, 100.0, 100.0);
    mat = mat.HomMat2dTranslate(dRow, dCol);
    return src.AffineTransImage(mat, "constant", "false");
}
QVariantMap roi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
}
TEST_CASE("形状匹配: 训练 → 位姿与基准系正确 → .shm 落盘 → 第二个实例直接读模型；无模型 ConfigError") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "定位");
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_shapematch_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/model.shm");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));                          // 没参考图也没模型：允许，run 时 ConfigError
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage = synthPart();
    ResultTable table;
    table.setImage("图像源", "image", pFrame->hoImage);
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "形状匹配";
    CHECK(pTool->run(ctx) == ToolStatus::ConfigError);
    CHECK(ctx.strError.contains("未训练"));
    // 20260903 ZJH 训练：refImage + ROI + trainRequest 变化
    ps.set("refImage", strRef);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    ps.set("minScore", 0.6);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strModel));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);                          // 原图上找：位姿 (100,100,0)
    CHECK(table.scalar("形状匹配.found")[0].toBool());
    CHECK(table.scalar("形状匹配.row")[0].toDouble() == doctest::Approx(100.0).epsilon(0.02));
    CHECK(table.scalar("形状匹配.col")[0].toDouble() == doctest::Approx(110.0).epsilon(0.02));   // ROI 几何中心 (100,110)
    CHECK(std::abs(table.scalar("形状匹配.angle")[0].toDouble()) < 1.0);
    CHECK(table.scalar("形状匹配.score")[0].toDouble() > 0.9);
    CHECK(table.scalar("形状匹配.ok")[0].toBool());
    REQUIRE(table.hasFrameMat("形状匹配.base"));
    // 20260903 ZJH 平移 (20,15) 旋转 10°：位姿跟着走，base 把参考图上的点映射到当前图
    HImage img2 = moved(synthPart(), 20.0, 15.0, 10.0);
    table.setImage("图像源", "image", img2);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.found")[0].toBool());
    CHECK(table.scalar("形状匹配.angle")[0].toDouble() == doctest::Approx(10.0).epsilon(0.15));
    CHECK(table.scalar("形状匹配.score")[0].toDouble() > 0.8);
    const HHomMat2D base = table.frameMat("形状匹配.base");
    double dRow = 0, dCol = 0;
    base.AffineTransPoint2d(100.0, 100.0, &dRow, &dCol);                // 旋转中心 (100,100) 只平移
    CHECK(dRow == doctest::Approx(120.0).epsilon(0.02));
    CHECK(dCol == doctest::Approx(115.0).epsilon(0.02));
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("形状匹配.overlay"));
    REQUIRE(!ov.isEmpty());
    CHECK(ov[0].kind == OverlayKind::Polyline);
    CHECK(ov[0].color == OverlayColor::Ok);
    CHECK(ov[0].pts.size() >= 20);
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("形状匹配.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].strName == "分数");
    CHECK(items[0].bOk);
    // 20260903 ZJH 找不到：空白图 → found=false、ok=false、状态仍 Ok（业务结果）、轮廓红色画在上一次位姿? 不——不画
    HImage blank; blank.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", blank);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("形状匹配.found")[0].toBool());
    CHECK_FALSE(table.scalar("形状匹配.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("形状匹配.overlay")).isEmpty());
    // 20260903 ZJH 第二个实例：只给 modelFile 与 ROI（重建 base 用的参考原点），不给 refImage，直接读 .shm
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    ParamSet ps2;
    ps2.set("modelFile", strModel);
    ps2.set("modelRoi", roi(60, 60, 140, 160));
    ps2.set("minScore", 0.6);
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());
    table.setImage("图像源", "image", img2);
    ToolContext ctx2(rc); ctx2.strNode = "形状匹配";
    CHECK(pOther->run(ctx2) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.found")[0].toBool());
    CHECK(table.scalar("形状匹配.angle")[0].toDouble() == doctest::Approx(10.0).epsilon(0.15));
}
TEST_CASE("形状匹配: 参数分层与 load(save()) 恒等；坏参考图路径报错但不崩") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    int nField = 0, nExpert = 0, nJudge = 0;
    bool bRoiShape = false;
    for (const ParamSpec& s : pTool->paramSpecs()) {
        if (s.tier == ParamTier::Field) ++nField; else if (s.tier == ParamTier::Expert) ++nExpert; else if (s.tier == ParamTier::Judge) ++nJudge;
        if (s.strKey == "modelRoi") { CHECK(s.type == ParamType::Roi); bRoiShape = !s.lstEnumText.isEmpty() && s.lstEnumText[0] == "rect1"; }
        CHECK_FALSE(s.strGroup.isEmpty());
    }
    CHECK(nField == 6);   // modelRoi minScore angleStart angleExtent maxOverlap train
    CHECK(nExpert == 8);  // imageFrom refImage modelFile trainRequest numLevels contrast greediness subpixel
    CHECK(nJudge == 1);   // scoreMin
    CHECK(bRoiShape);
    ParamSet ps;
    ps.set("minScore", 5.0);                                            // 钳到 1
    ps.set("angleExtent", 360.0);
    ps.set("subpixel", "least_squares");
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("minScore").toDouble() == doctest::Approx(1.0));
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    ps.set("refImage", "Z:/nope/nothing.png");
    ps.set("modelRoi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 50.0}, {"c2", 50.0}});
    ps.set("trainRequest", 7);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));                       // 读不到参考图：applyParams 报错，不抛
    CHECK(strErr.contains("nothing.png"));
}
```

`src/tests/CMakeLists.txt` 加 `TestShapeMatch.cpp`；`src/tests/plugins/CMakeLists.txt` 的 `add_dependencies` 加 `quartz_tool_shapematch`。

- [ ] **Step 2: 跑测试确认失败**

Run: `cmake --build --preset debug --target quartz_tests` 后 `build\Debug\quartz_tests.exe -sf="*TestShapeMatch*"`
Expected: `registry.create("ShapeMatch")` 为空 → `REQUIRE(pTool)` 失败。

- [ ] **Step 3: 参数类**

`src/06检测工具/02形状匹配/CMakeLists.txt`：

```cmake
quartz_add_tool_plugin(quartz_tool_shapematch
    SOURCES ShapeMatchParams.h ShapeMatchParams.cpp ShapeMatchTool.h ShapeMatchTool.cpp Plugin.cpp)
```

`Plugin.cpp` 同 Task 6 的写法，类名 `ShapeMatchTool`。

`ShapeMatchParams.h`：

```cpp
#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260903 ZJH 形状匹配参数（S1 设计 §3.2）。ROI rect1 存成四个 double；角度对外是度
struct Rect1 { double dR1 = 0, dC1 = 0, dR2 = 100, dC2 = 100; double centerRow() const { return (dR1 + dR2) / 2.0; } double centerCol() const { return (dC1 + dC2) / 2.0; } };
class ShapeMatchParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString imageFrom() const { return m_strImageFrom; }
    QString refImage() const { return m_strRefImage; }
    QString modelFile() const { return m_strModelFile; }
    int     trainRequest() const { return m_nTrainRequest; }
    Rect1   modelRoi() const { return m_roi; }
    double  minScore() const { return m_dMinScore; }
    double  angleStartDeg() const { return m_dAngleStart; }
    double  angleExtentDeg() const { return m_dAngleExtent; }
    double  maxOverlap() const { return m_dMaxOverlap; }
    int     numLevels() const { return m_nNumLevels; }
    int     contrast() const { return m_nContrast; }
    double  greediness() const { return m_dGreediness; }
    QString subpixel() const { return m_strSubpixel; }
    double  scoreMin() const { return m_dScoreMin; }
    // 20260904 ZJH 终审 C1：原来一个 modelInputsDiffer 把两类完全不同的变化混在一起，applyParams 只能一视同仁地
    // 「作废模型 → 重新 loadModel」，于是改了模型区域也会把**按旧区域训出来的**那份 .shm 原样读回来，
    // 而 run() 的参考原点又取的是**新区域**中心 —— base 就带上两个中心之差的常量平移，一声不吭，下游 ROI 全体偏移。
    // 所以拆成两个谓词，各自对应一种正确处置：
    // ① 模型来源（refImage / modelFile / trainRequest）变了 = 磁盘上换了一份模型，重新读它是对的；
    // ② 建模输入（modelRoi 四角 / numLevels / contrast）变了 = 磁盘上那份已经过期，只能重训或作废，绝不许 loadModel
    bool modelSourceDiffers(const ShapeMatchParams& other) const;
    bool modelBuildInputsDiffer(const ShapeMatchParams& other) const;
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    QString m_strRefImage, m_strModelFile;
    int     m_nTrainRequest = 0;
    Rect1   m_roi;
    double  m_dMinScore = 0.5, m_dAngleStart = -180.0, m_dAngleExtent = 360.0, m_dMaxOverlap = 0.5;
    int     m_nNumLevels = 0, m_nContrast = 0;
    double  m_dGreediness = 0.9;
    QString m_strSubpixel = QStringLiteral("least_squares");
    double  m_dScoreMin = 0.7;
};
}
```

`ShapeMatchParams.cpp`：

```cpp
#include "ShapeMatchParams.h"
#include <QVariantMap>
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s;
    s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault;
    return s;
}
}
const QVector<abi::ParamSpec>& ShapeMatchParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec roi = spec("modelRoi", "模型区域", T::Field, "模型", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};   // 20260903 ZJH Roi 形状约定（ParamSpec.h 注释）
        roi.strTip = QStringLiteral("参考图上的模型区域；在图上画或填四个数");
        v.push_back(roi);
        abi::ParamSpec minScore = spec("minScore", "最低分数", T::Field, "查找", P::Double, 0.5); minScore.varMin = 0.1; minScore.varMax = 1.0; v.push_back(minScore);
        abi::ParamSpec a0 = spec("angleStart", "起始角", T::Field, "查找", P::Double, -180.0); a0.varMin = -180.0; a0.varMax = 180.0; a0.strSuffix = QStringLiteral("°"); a0.nDecimals = 1; v.push_back(a0);
        abi::ParamSpec ae = spec("angleExtent", "角度范围", T::Field, "查找", P::Double, 360.0); ae.varMin = 0.0; ae.varMax = 360.0; ae.strSuffix = QStringLiteral("°"); ae.nDecimals = 1; v.push_back(ae);
        abi::ParamSpec ov = spec("maxOverlap", "最大重叠", T::Field, "查找", P::Double, 0.5); ov.varMin = 0.0; ov.varMax = 1.0; v.push_back(ov);
        abi::ParamSpec train = spec("train", "训练", T::Field, "模型", P::Button, QVariant()); train.strTip = QStringLiteral("用当前冻结帧作参考图，按模型区域建模（界面动作，见设计 §6.4）"); v.push_back(train);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        v.push_back(spec("refImage", "参考图", T::Expert, "模型", P::Text, QString()));
        v.push_back(spec("modelFile", "模型文件", T::Expert, "模型", P::Text, QString()));
        abi::ParamSpec tr = spec("trainRequest", "训练计数", T::Expert, "模型", P::Int, 0); tr.varMin = 0; tr.varMax = 1000000000; v.push_back(tr);
        abi::ParamSpec lv = spec("numLevels", "金字塔层数", T::Expert, "建模", P::Int, 0); lv.varMin = 0; lv.varMax = 10; lv.strTip = QStringLiteral("0 = auto"); v.push_back(lv);
        abi::ParamSpec ct = spec("contrast", "对比度", T::Expert, "建模", P::Int, 0); ct.varMin = 0; ct.varMax = 255; ct.strTip = QStringLiteral("0 = auto"); v.push_back(ct);
        abi::ParamSpec gr = spec("greediness", "贪婪度", T::Expert, "查找", P::Double, 0.9); gr.varMin = 0.0; gr.varMax = 1.0; v.push_back(gr);
        abi::ParamSpec sp = spec("subpixel", "亚像素", T::Expert, "查找", P::Enum, QStringLiteral("least_squares"));
        sp.lstEnumText = {QStringLiteral("无"), QStringLiteral("插值"), QStringLiteral("最小二乘")}; sp.lstEnumValue = {QStringLiteral("none"), QStringLiteral("interpolation"), QStringLiteral("least_squares")}; v.push_back(sp);
        abi::ParamSpec sm = spec("scoreMin", "分数下限", T::Judge, "判定", P::Double, 0.7); sm.varMin = 0.0; sm.varMax = 1.0; v.push_back(sm);
        return v;
    }();
    return s_vecSpecs;
}
bool ShapeMatchParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strRefImage = c.value(QStringLiteral("refImage")).toString();
    m_strModelFile = c.value(QStringLiteral("modelFile")).toString();
    m_nTrainRequest = c.value(QStringLiteral("trainRequest")).toInt();
    const QVariantMap r = c.value(QStringLiteral("modelRoi")).toMap();
    m_roi.dR1 = r.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = r.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r.value(QStringLiteral("c2")).toDouble();
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_dAngleStart = c.value(QStringLiteral("angleStart")).toDouble();
    m_dAngleExtent = c.value(QStringLiteral("angleExtent")).toDouble();
    m_dMaxOverlap = c.value(QStringLiteral("maxOverlap")).toDouble();
    m_nNumLevels = c.value(QStringLiteral("numLevels")).toInt();
    m_nContrast = c.value(QStringLiteral("contrast")).toInt();
    m_dGreediness = c.value(QStringLiteral("greediness")).toDouble();
    m_strSubpixel = c.value(QStringLiteral("subpixel")).toString();
    m_dScoreMin = c.value(QStringLiteral("scoreMin")).toDouble();
    return true;
}
// 20260904 ZJH 终审 C1 ①「模型来源」：指向哪一份模型变了。磁盘上换了一份 .shm（或换了参考图重新推导出的 .shm
// 路径），重新 loadModel/train 都是对的，不会产生「模型与参考原点错配」
bool ShapeMatchParams::modelSourceDiffers(const ShapeMatchParams& o) const {
    return m_strRefImage != o.m_strRefImage || m_strModelFile != o.m_strModelFile || m_nTrainRequest != o.m_nTrainRequest;
}
// 20260904 ZJH 终审 C1 ②「建模输入」：同一份 .shm 已经过期。modelRoi 四角决定 HALCON 的模型原点（ROI 外接矩形中心，
// 也就是 run() 里 base 的参考原点），numLevels/contrast 决定金字塔与边缘提取 —— 这三样任一变化，磁盘上那份
// 都不再是「用当前区域训出来的模型」，读回来就是静默系统偏移，只能重训或作废
bool ShapeMatchParams::modelBuildInputsDiffer(const ShapeMatchParams& o) const {
    return m_roi.dR1 != o.m_roi.dR1 || m_roi.dC1 != o.m_roi.dC1 || m_roi.dR2 != o.m_roi.dR2 || m_roi.dC2 != o.m_roi.dC2
        || m_nNumLevels != o.m_nNumLevels || m_nContrast != o.m_nContrast;
}
void ShapeMatchParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("refImage"), m_strRefImage);
    o.insert(QStringLiteral("modelFile"), m_strModelFile);
    o.insert(QStringLiteral("trainRequest"), m_nTrainRequest);
    o.insert(QStringLiteral("modelRoi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("angleStart"), m_dAngleStart);
    o.insert(QStringLiteral("angleExtent"), m_dAngleExtent);
    o.insert(QStringLiteral("maxOverlap"), m_dMaxOverlap);
    o.insert(QStringLiteral("numLevels"), m_nNumLevels);
    o.insert(QStringLiteral("contrast"), m_nContrast);
    o.insert(QStringLiteral("greediness"), m_dGreediness);
    o.insert(QStringLiteral("subpixel"), m_strSubpixel);
    o.insert(QStringLiteral("scoreMin"), m_dScoreMin);
}
void ShapeMatchParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 20260903 ZJH 同一条校验路径：坏值钳回来，load(save()) 恒等
}
}
```

- [ ] **Step 4: 算子类**

`ShapeMatchTool.h`：

```cpp
#pragma once
#include "ITool.h"
#include "ShapeMatchParams.h"
#include <HalconCpp.h>
#include <memory>
namespace quartz::tools {
// 20260903 ZJH 形状匹配（S1 设计 §3.2）：create/find_shape_model；模型在 applyParams 里建（唯一允许的重活，一次点击一次），
// 落盘 .shm；base = VectorAngleToRigid(refRow, refCol, 0, row, col, angle)，refRow/refCol 是**建这份模型时**的
// ROI 外接矩形中心（HALCON 的模型原点）的快照 m_dRefRow/m_dRefCol，不是每轮现算的 m_params.modelRoi()（终审 C1）
class ShapeMatchTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ShapeMatch"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("形状匹配"); }
    QString category() const override { return QStringLiteral("定位"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ShapeMatchParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    bool train(QString* pErr);       // 参考图 + ROI → 模型 → 写 .shm
    bool loadModel(QString* pErr);   // 读 .shm
    QString modelPath() const;       // modelFile 为空时取 refImage 换后缀
    ShapeMatchParams          m_params;
    HalconCpp::HShapeModel    m_model;
    HalconCpp::HXLDCont       m_contours;      // 模型轮廓（模型坐标系），画叠加用
    bool                      m_bHasModel = false;
    bool                      m_bParamsEverSet = false;
    // 20260904 ZJH 终审 C1：**当前这份模型**建立时用的参考原点（= 当时 modelRoi 外接矩形中心，也就是 HALCON 的模型原点）。
    // run() 的 base 只许用这两个快照，绝不能用 m_params.modelRoi() 现算 —— 参数随时可能被属性表改成另一个区域，
    // 而模型还是老的，现算就是「旧模型 + 新原点」的静默平移。快照在 train()/loadModel() 成功时更新，与模型同生同死
    double                    m_dRefRow = 0.0;
    double                    m_dRefCol = 0.0;
    // 20260904 ZJH 模型作废的具体原因，run() 报 ConfigError 时原样吐出来。空 = 从来没有过模型（沿用旧文案）；
    // 非空 = 建模输入变了但没有参考图可重训，现场要看到的是「改了区域要重训」而不是笼统的「未训练」
    QString                   m_strNoModelReason;
};
}
```

`ShapeMatchTool.cpp`：

```cpp
#include "ShapeMatchTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include <QFile>
#include <QMetaType>
#include <cmath>
namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260903 ZJH XLD 轮廓 → 折线图元；超过 500 点按步长抽稀，界面画得动
QVector<abi::OverlayItem> contoursToOverlay(const HalconCpp::HXLDCont& cont, abi::OverlayColor color) {
    QVector<abi::OverlayItem> vec;
    const Hlong nObj = cont.CountObj();
    for (Hlong i = 1; i <= nObj; ++i) {
        HalconCpp::HTuple rows, cols;
        cont.SelectObj(i).GetContourXld(&rows, &cols);
        const Hlong n = rows.Length();
        if (n < 2) continue;
        const Hlong nStep = n > 500 ? n / 500 : 1;
        abi::OverlayItem item; item.kind = abi::OverlayKind::Polyline; item.color = color;
        for (Hlong k = 0; k < n; k += nStep) item.pts.push_back(QPointF(cols[k].D(), rows[k].D()));
        vec.push_back(item);
    }
    return vec;
}
}
QVector<abi::FieldDesc> ShapeMatchTool::outputFields() const {
    return {field("base", "基准坐标系", QMetaType::UnknownType), field("row", "行", QMetaType::Double, "px"), field("col", "列", QMetaType::Double, "px"),
            field("angle", "角度", QMetaType::Double, "°"), field("score", "分数", QMetaType::Double), field("found", "找到", QMetaType::Bool),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
QString ShapeMatchTool::modelPath() const {
    if (!m_params.modelFile().isEmpty()) return abi::resolveRecipePath(m_params.modelFile());
    const QString strRef = abi::resolveRecipePath(m_params.refImage());
    if (strRef.isEmpty()) return QString();
    const int nDot = strRef.lastIndexOf(QLatin1Char('.'));
    return (nDot > 0 ? strRef.left(nDot) : strRef) + QStringLiteral(".shm");
}
bool ShapeMatchTool::train(QString* pErr) {
    const QString strRef = abi::resolveRecipePath(m_params.refImage());
    if (strRef.isEmpty()) { if (pErr) *pErr = QStringLiteral("refImage 为空，无法训练"); return false; }
    try {
        HalconCpp::HImage ref;
        ref.ReadImage(strRef.toStdString().c_str());
        if (ref.CountChannels() > 1) ref = ref.Rgb1ToGray();
        const ShapeMatchParams::Rect1 r = m_params.modelRoi();
        HalconCpp::HRegion region;
        region.GenRectangle1(r.dR1, r.dC1, r.dR2, r.dC2);
        HalconCpp::HImage tmpl = ref.ReduceDomain(region);
        const HalconCpp::HTuple htLevels = m_params.numLevels() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.numLevels())) : HalconCpp::HTuple("auto");
        const HalconCpp::HTuple htContrast = m_params.contrast() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.contrast())) : HalconCpp::HTuple("auto");
        // 20260903 ZJH 角度范围与查找一致；AngleStep/Optimization/MinContrast 全 auto——现场调的是分数与角度，不是这些
        m_model.CreateShapeModel(tmpl, htLevels, m_params.angleStartDeg() * kPi / 180.0, m_params.angleExtentDeg() * kPi / 180.0, "auto", "auto", "use_polarity", htContrast, "auto");
        m_contours = m_model.GetShapeModelContours(1);
        const QString strModel = modelPath();
        if (!strModel.isEmpty()) {
            const int nSlash = strModel.lastIndexOf(QLatin1Char('/'));
            if (nSlash > 0) QDir().mkpath(strModel.left(nSlash));
            m_model.WriteShapeModel(strModel.toStdString().c_str());
        }
        m_bHasModel = true;
        return true;
    } catch (HalconCpp::HException& e) {
        m_bHasModel = false;
        if (pErr) *pErr = QStringLiteral("训练失败（%1）：%2").arg(strRef, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
}
bool ShapeMatchTool::loadModel(QString* pErr) {
    const QString strModel = modelPath();
    if (strModel.isEmpty() || !QFile::exists(strModel)) return false;
    try {
        m_model.ReadShapeModel(strModel.toStdString().c_str());
        m_contours = m_model.GetShapeModelContours(1);
        m_bHasModel = true;
        return true;
    } catch (HalconCpp::HException& e) {
        m_bHasModel = false;
        if (pErr) *pErr = QStringLiteral("读模型失败（%1）：%2").arg(strModel, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
}
bool ShapeMatchTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    ShapeMatchParams next;
    if (!next.fromSet(params, pErr)) return false;
    // 20260903 ZJH 重建条件：训练计数变了（界面点了「训练」）或首次拿到参数。建模是 applyParams 唯一允许的重活（设计 §3.2），
    // 一次点击一次；其它键（分数、角度范围）变化不重建。首次：有 .shm 就读，没有但有参考图就训练，都没有就等 run 报「未训练」
    const bool bTrainRequested = m_bParamsEverSet && next.trainRequest() != m_params.trainRequest();
    const bool bModelInputsChanged = m_bParamsEverSet && next.modelInputsDiffer(m_params);
    m_params = next;
    m_bParamsEverSet = true;
    QString strErr;
    if (bTrainRequested) {
        if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
        return true;
    }
    if (!m_bHasModel || bModelInputsChanged) {
        m_bHasModel = false;
        if (loadModel(&strErr)) return true;
        if (!m_params.refImage().isEmpty()) { if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; } }
    }
    return true;
}
abi::ToolStatus ShapeMatchTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("found"), {false});
    if (!m_bHasModel) { ctx.strError = QStringLiteral("未训练：没有模型文件也没有参考图"); return abi::ToolStatus::ConfigError; }
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        HalconCpp::HTuple htRow, htCol, htAngle, htScore;
        m_model.FindShapeModel(img, m_params.angleStartDeg() * kPi / 180.0, m_params.angleExtentDeg() * kPi / 180.0, m_params.minScore(), 1, m_params.maxOverlap(),
                               m_params.subpixel().toStdString().c_str(), 0, m_params.greediness(), &htRow, &htCol, &htAngle, &htScore);
        if (htScore.Length() == 0) {
            table.setScalar(ctx.strNode, QStringLiteral("score"), {0.0});
            ctx.strError = QStringLiteral("未找到（minScore=%1）").arg(m_params.minScore());
            return abi::ToolStatus::Ok;   // 20260903 ZJH 找不到是业务结果：ok=false、found=false，下游看见缺值自己判
        }
        const double dRow = htRow[0].D(), dCol = htCol[0].D(), dAngle = htAngle[0].D(), dScore = htScore[0].D();
        // 20260903 ZJH base：参考图坐标 → 当前图坐标。模型原点 = ROI 几何中心（HALCON 把原点放在模型区域重心）
        const ShapeMatchParams::Rect1 r = m_params.modelRoi();
        HalconCpp::HHomMat2D base;
        base = base.VectorAngleToRigid(r.centerRow(), r.centerCol(), 0.0, dRow, dCol, dAngle);
        table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), base);
        table.setScalar(ctx.strNode, QStringLiteral("row"), {dRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dCol});
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {dAngle * 180.0 / kPi});
        table.setScalar(ctx.strNode, QStringLiteral("score"), {dScore});
        table.setScalar(ctx.strNode, QStringLiteral("found"), {true});
        const bool bOk = abi::CheckItem::inRange(dScore, m_params.scoreMin(), 1e9);
        abi::CheckItem item;
        item.strName = QStringLiteral("分数"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("score"));
        item.dValue = dScore; item.dMin = m_params.scoreMin(); item.bOk = bOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
        // 20260903 ZJH 叠加：模型轮廓（模型坐标系）经找到的位姿变到当前图
        HalconCpp::HHomMat2D pose;
        pose = pose.VectorAngleToRigid(0.0, 0.0, 0.0, dRow, dCol, dAngle);
        const HalconCpp::HXLDCont placed = m_contours.AffineTransContourXld(pose);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(contoursToOverlay(placed, bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng)));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
```

（`#include <QDir>` 放进 `ShapeMatchTool.cpp` 顶部。`CreateShapeModel`/`FindShapeModel` 的重载以 `HShapeModel.h` 为准：若 `NumLevels`/`Contrast` 不接受 `"auto"` 字符串 `HTuple`，改成对应数值重载并在报告写明。）

`src/06检测工具/CMakeLists.txt` 加 `add_subdirectory(02形状匹配)`。

- [ ] **Step 5: 编译并跑测试**

Run: `cmake --build --preset debug`；`-sf="*TestShapeMatch*"` ×3；全量 ×1
Expected: 零警告；全量 `test cases: 111 | 111 passed | 0 failed | 0 skipped`；`%TEMP%` 无 `quartz_shapematch_*`。

- [ ] **Step 6: DEVLOG 与提交**

```
### HH:MM - S1-a Task 7：形状匹配算子
- **修改文件**: `src/06检测工具/02形状匹配/*`, `src/06检测工具/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestShapeMatch.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 形状匹配 DLL：参数三层分组、ROI rect1、参考图 + 训练计数建模并写 .shm、无 .shm 时训练、位姿/分数/found、base 基准系、模型轮廓叠加抽稀；两个用例（合成零件平移旋转、持久化、无模型 ConfigError、坏路径不崩）
- **关联功能**: 检测工具（S1 设计 §3.2）
```

```powershell
git add "src/06检测工具/02形状匹配" "src/06检测工具/CMakeLists.txt" src/tests/plugins/CMakeLists.txt src/tests/CMakeLists.txt src/tests/TestShapeMatch.cpp DEVLOG.md
git commit -m "feat(tools): 形状匹配算子 DLL（训练链、.shm 持久化、基准坐标系）

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---
### Task 8: 卡尺与找圆算子 DLL

**Files:**
- Create: `src/06检测工具/03卡尺/CMakeLists.txt`、`Plugin.cpp`、`CaliperParams.h/.cpp`、`CaliperTool.h/.cpp`；`src/06检测工具/04找圆/CMakeLists.txt`、`Plugin.cpp`、`FindCircleParams.h/.cpp`、`FindCircleTool.h/.cpp`
- Modify: `src/06检测工具/CMakeLists.txt`、`src/tests/plugins/CMakeLists.txt`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestCaliper.cpp`（+1）、`src/tests/TestFindCircle.cpp`（+1）

**Interfaces:**
- Consumes: `ToolContext::hoBase`（引擎从前驱 `base` 装入；无前驱单位阵）、`abi::CheckItem/OverlayItem`
- Produces: `Caliper`（输出 `value`、`edge1Row/edge1Col/edge2Row/edge2Col`、`ok`、`items`「宽度」、`overlay`）；`FindCircle`（输出 `row`、`col`、`radius`、`diameter`、`ok`、`items`「直径」、`overlay`）

**基准系用法（与 Task 7 约定一致）**：ROI 参数定义在参考图坐标；每轮把 ROI 中心经 `hoBase.AffineTransPoint2d` 变到当前图，方向角加上 `hoBase` 的旋转角（`HomMat2dToAffinePar` 的 `Phi`）。无前驱时 `hoBase` 是单位阵，ROI 即当前图坐标。

- [ ] **Step 1: 写失败的测试**

`src/tests/TestCaliper.cpp`：

```cpp
// 20260903 ZJH 卡尺：合成竖条（列 80..119 亮）→ 沿列方向量宽 40；限值判定；跟基准系平移；量不到边 → NaN 不通过但状态 Ok
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadCaliper(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Caliper"));
}
HImage barImage(double dColShift = 0.0) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion bar; bar.GenRectangle1(0.0, 80.0 + dColShift, 199.0, 119.0 + dColShift);
    return img.PaintRegion(bar, 220.0, "fill");
}
QVariantMap rect2(double row, double col, double phi, double len1, double len2) { return {{"row", row}, {"col", col}, {"phi", phi}, {"len1", len1}, {"len2", len2}}; }
}
TEST_CASE("卡尺: 量宽 40、限值判定、随基准系平移、量不到边 NaN、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "测量");
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10));
    ps.set("min", 35.0); ps.set("max", 45.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", barImage());
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "卡尺";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(79.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.edge2Col")[0].toDouble() == doctest::Approx(119.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("卡尺.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].strName == "宽度"); CHECK(items[0].strUnit == "px"); CHECK(items[0].bOk);
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("卡尺.overlay"));
    CHECK(ov.size() == 3);                                                 // 量测矩形 + 两条边
    CHECK(ov[0].kind == OverlayKind::Rect);
    // 20260903 ZJH 上限收紧到 38：不通过但状态 Ok
    ps.set("max", 38.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("卡尺.ok")[0].toBool());
    ps.set("max", 45.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260903 ZJH 基准系平移 (0, +30)：条也右移 30，ROI 跟着走仍量到 40
    table.setImage("图像源", "image", barImage(30.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(0.0, 30.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(109.5).epsilon(0.02));
    // 20260903 ZJH 均匀图：量不到边 → value NaN、ok=false、状态 Ok（业务结果不是故障）
    HImage flat; flat.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", flat);
    ctx.hoBase.HomMat2dIdentity();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("卡尺.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("卡尺.ok")[0].toBool());
    CHECK(checkItemsFromList(table.scalar("卡尺.items")).size() == 1);
    // 20260903 ZJH 没有输入图：BadInput
    ResultTable empty; rc.pTable = &empty;
    ToolContext ctx2(rc); ctx2.strNode = "卡尺";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("Caliper");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
```

`src/tests/TestFindCircle.cpp`：

```cpp
// 20260903 ZJH 找圆：合成实心圆半径 40 → 直径 80；限值；随基准系平移；空图不通过
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadFindCircle(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("FindCircle"));
}
HImage discImage(double dRow, double dCol) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion disc; disc.GenCircle(dRow, dCol, 40.0);
    return img.PaintRegion(disc, 220.0, "fill");
}
}
TEST_CASE("找圆: 直径 80、限值判定、随基准系平移、空图不通过、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFindCircle(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "测量");
    ParamSet ps;
    ps.set("circleRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 42.0}});
    ps.set("diameterMin", 75.0); ps.set("diameterMax", 85.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", discImage(100.0, 100.0));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "找圆";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("找圆.diameter")[0].toDouble() == doctest::Approx(80.0).epsilon(0.03));
    CHECK(table.scalar("找圆.row")[0].toDouble() == doctest::Approx(100.0).epsilon(0.01));
    CHECK(table.scalar("找圆.col")[0].toDouble() == doctest::Approx(100.0).epsilon(0.01));
    CHECK(table.scalar("找圆.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("找圆.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].strName == "直径"); CHECK(items[0].bOk);
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("找圆.overlay"));
    REQUIRE(ov.size() >= 2);                                               // 拟合圆 + 量测点折线
    CHECK(ov[0].kind == OverlayKind::Circle);
    CHECK(ov[0].dRadius == doctest::Approx(40.0).epsilon(0.03));
    ps.set("diameterMax", 78.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("找圆.ok")[0].toBool());
    ps.set("diameterMax", 85.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260903 ZJH 基准系平移 (+20, +15)：圆也移过去，ROI 跟着走
    table.setImage("图像源", "image", discImage(120.0, 115.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(20.0, 15.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("找圆.row")[0].toDouble() == doctest::Approx(120.0).epsilon(0.01));
    CHECK(table.scalar("找圆.diameter")[0].toDouble() == doctest::Approx(80.0).epsilon(0.03));
    // 20260903 ZJH 空图：拟合失败 → NaN、不通过、状态 Ok
    HImage flat; flat.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", flat);
    ctx.hoBase.HomMat2dIdentity();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("找圆.diameter")[0].toDouble()));
    CHECK_FALSE(table.scalar("找圆.ok")[0].toBool());
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("FindCircle");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
```

`src/tests/CMakeLists.txt` 加两个文件；`src/tests/plugins/CMakeLists.txt` 的 `add_dependencies` 加 `quartz_tool_caliper quartz_tool_findcircle`。

- [ ] **Step 2: 跑测试确认失败**

Run: `cmake --build --preset debug --target quartz_tests` 后 `-sf="*TestCaliper*"`、`-sf="*TestFindCircle*"`
Expected: `REQUIRE(pTool)` 失败。

- [ ] **Step 3: 卡尺**

`src/06检测工具/03卡尺/CMakeLists.txt`：`quartz_add_tool_plugin(quartz_tool_caliper SOURCES CaliperParams.h CaliperParams.cpp CaliperTool.h CaliperTool.cpp Plugin.cpp)`。`Plugin.cpp` 同 Task 6 写法，类名 `CaliperTool`。

`CaliperParams.h`：

```cpp
#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
struct Rect2 { double dRow = 256, dCol = 320, dPhi = 0, dLen1 = 100, dLen2 = 10; };
// 20260903 ZJH 卡尺参数（S1 设计 §3.3）：量测矩形（参考图坐标）、边提取参数、取对方式、限值
class CaliperParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString imageFrom() const { return m_strImageFrom; }
    Rect2   roi() const { return m_roi; }
    double  sigma() const { return m_dSigma; }
    double  threshold() const { return m_dThreshold; }
    QString transition() const { return m_strTransition; }
    QString pairSelect() const { return m_strPairSelect; }
    double  min() const { return m_dMin; }
    double  max() const { return m_dMax; }
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    Rect2   m_roi;
    double  m_dSigma = 1.0, m_dThreshold = 20.0;
    QString m_strTransition = QStringLiteral("all"), m_strPairSelect = QStringLiteral("widest");
    double  m_dMin = -1e9, m_dMax = 1e9;
};
}
```

`CaliperParams.cpp`：

```cpp
#include "CaliperParams.h"
#include <QVariantMap>
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s; s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault; return s;
}
}
const QVector<abi::ParamSpec>& CaliperParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec roi = spec("measureRoi", "量测矩形", T::Field, "量测", P::Roi, QVariantMap{{"row", 256.0}, {"col", 320.0}, {"phi", 0.0}, {"len1", 100.0}, {"len2", 10.0}});
        roi.lstEnumText = {QStringLiteral("rect2")}; roi.strTip = QStringLiteral("相对基准坐标系；phi 为弧度，len1 沿量测方向的半长"); v.push_back(roi);
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Field, "边提取", P::Double, 1.0); sg.varMin = 0.4; sg.varMax = 10.0; v.push_back(sg);
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0); th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")}; tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")}; v.push_back(tr);
        abi::ParamSpec sel = spec("pairSelect", "取对", T::Field, "边提取", P::Enum, QStringLiteral("widest"));
        sel.lstEnumText = {QStringLiteral("首对"), QStringLiteral("末对"), QStringLiteral("最宽")}; sel.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("widest")}; v.push_back(sel);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec mn = spec("min", "宽度下限", T::Judge, "判定", P::Double, -1e9); mn.varMin = -1e9; mn.varMax = 1e9; mn.strSuffix = QStringLiteral("px"); mn.nDecimals = 3; v.push_back(mn);
        abi::ParamSpec mx = spec("max", "宽度上限", T::Judge, "判定", P::Double, 1e9); mx.varMin = -1e9; mx.varMax = 1e9; mx.strSuffix = QStringLiteral("px"); mx.nDecimals = 3; v.push_back(mx);
        return v;
    }();
    return s_vecSpecs;
}
bool CaliperParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    const QVariantMap r = c.value(QStringLiteral("measureRoi")).toMap();
    m_roi.dRow = r.value(QStringLiteral("row")).toDouble(); m_roi.dCol = r.value(QStringLiteral("col")).toDouble(); m_roi.dPhi = r.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = r.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r.value(QStringLiteral("len2")).toDouble();
    m_dSigma = c.value(QStringLiteral("sigma")).toDouble();
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_strTransition = c.value(QStringLiteral("transition")).toString();
    m_strPairSelect = c.value(QStringLiteral("pairSelect")).toString();
    m_dMin = c.value(QStringLiteral("min")).toDouble();
    m_dMax = c.value(QStringLiteral("max")).toDouble();
    return true;
}
void CaliperParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("measureRoi"), QJsonObject{{"row", m_roi.dRow}, {"col", m_roi.dCol}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    o.insert(QStringLiteral("sigma"), m_dSigma); o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("transition"), m_strTransition); o.insert(QStringLiteral("pairSelect"), m_strPairSelect);
    o.insert(QStringLiteral("min"), m_dMin); o.insert(QStringLiteral("max"), m_dMax);
}
void CaliperParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
```

`CaliperTool.h`：

```cpp
#pragma once
#include "CaliperParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260903 ZJH 卡尺（S1 设计 §3.3）：gen_measure_rectangle2 + measure_pairs；ROI 相对基准系，每轮变换后重建 HMeasure（矩形位置每帧不同）
class CaliperTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Caliper"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("卡尺"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return CaliperParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    CaliperParams m_params;
};
}
```

`CaliperTool.cpp`：

```cpp
#include "CaliperTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260903 ZJH 基准系的旋转角：HomMat2dToAffinePar 拆出 Phi（刚体变换 Theta=0、Sx=Sy=1）
double rotationOf(const HalconCpp::HHomMat2D& mat) {
    double sx = 1, sy = 1, phi = 0, theta = 0, tx = 0, ty = 0;
    mat.HomMat2dToAffinePar(&sx, &sy, &phi, &theta, &tx, &ty);
    return phi;
}
abi::OverlayItem rectOverlay(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Rect; it.color = abi::OverlayColor::Info;
    const double c = std::cos(dPhi), s = std::sin(dPhi);
    // 20260903 ZJH 矩形四角（列=x 行=y）：长轴沿 phi，短轴垂直
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    it.pts = {QPointF(dCol - ax - bx, dRow - ay - by), QPointF(dCol + ax - bx, dRow + ay - by), QPointF(dCol + ax + bx, dRow + ay + by), QPointF(dCol - ax + bx, dRow - ay + by)};
    return it;
}
// 20260904 ZJH 终审 I2：量测框被基准系推出图外时，是否该判「业务 NG」而不是交给 HALCON 抛异常。
// 终审实测（HALCON 26.05，200×200 图）：矩形中心在图内、哪怕框已经探出图边，measure_pairs 都正常返回 0 对边；
// 中心一旦落到图外（如 (100,400)、(-500,-500)）就抛 #3022 "Wrong size of filter for Gauss"。
// 所以判据是「四角包围盒与图像完全不相交」**或**「中心已经出图」——两条都是确定性的整数/浮点比较，不靠异常：
// 前者盖住「框整个飞走」，后者盖住「框还压着图边但中心出去了」这个 HALCON 真正会抛的形状。
// 二者都不成立时才交给 HALCON，外层 try/catch 仍留着当最后一道网（真出别的异常还是记 Failed）
bool rectOutsideImage(double dRow, double dCol, double dPhi, double dLen1, double dLen2, double dWidth, double dHeight) {
    if (dRow < 0.0 || dRow >= dHeight || dCol < 0.0 || dCol >= dWidth) return true;   // 中心出图：HALCON 必抛
    const double c = std::cos(dPhi), s = std::sin(dPhi);
    // 20260904 ZJH 四角与 rectOverlay 同一套几何（长轴沿 phi、短轴垂直），保证「拦下来的框」与「画出来的框」是同一个
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    const double dR1 = dRow - std::abs(ay) - std::abs(by), dR2 = dRow + std::abs(ay) + std::abs(by);
    const double dC1 = dCol - std::abs(ax) - std::abs(bx), dC2 = dCol + std::abs(ax) + std::abs(bx);
    return dR2 < 0.0 || dR1 >= dHeight || dC2 < 0.0 || dC1 >= dWidth;   // 包围盒与 [0,H)×[0,W) 无交集
}
abi::OverlayItem edgeOverlay(double dRow, double dCol, double dPhi, double dLen2, abi::OverlayColor color) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Polyline; it.color = color;
    const double bx = dLen2 * std::sin(dPhi), by = dLen2 * std::cos(dPhi);
    it.pts = {QPointF(dCol - bx, dRow - by), QPointF(dCol + bx, dRow + by)};
    return it;
}
}
QVector<abi::FieldDesc> CaliperTool::outputFields() const {
    return {field("value", "宽度", QMetaType::Double, "px"), field("edge1Row", "边1行", QMetaType::Double, "px"), field("edge1Col", "边1列", QMetaType::Double, "px"),
            field("edge2Row", "边2行", QMetaType::Double, "px"), field("edge2Col", "边2列", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus CaliperTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const Rect2 roi = m_params.roi();
        // 20260903 ZJH ROI 定义在参考图坐标：中心经基准系变换，方向角加上基准系旋转
        double dRow = 0, dCol = 0;
        ctx.hoBase.AffineTransPoint2d(roi.dRow, roi.dCol, &dRow, &dCol);
        const double dPhi = roi.dPhi + rotationOf(ctx.hoBase);
        HalconCpp::HMeasure measure(dRow, dCol, dPhi, roi.dLen1, roi.dLen2, img.Width(), img.Height(), "nearest_neighbor");
        HalconCpp::HTuple r1, c1, a1, r2, c2, a2, intra, inter;
        const char* szSelect = m_params.pairSelect() == QStringLiteral("first") ? "first" : m_params.pairSelect() == QStringLiteral("last") ? "last" : "all";
        measure.MeasurePairs(img, m_params.sigma(), m_params.threshold(), m_params.transition().toStdString().c_str(), szSelect, &r1, &c1, &a1, &r2, &c2, &a2, &intra, &inter);
        QVector<abi::OverlayItem> ov{rectOverlay(dRow, dCol, dPhi, roi.dLen1, roi.dLen2)};
        double dValue = dNaN;
        Hlong nPick = -1;
        if (intra.Length() > 0) {
            nPick = 0;
            if (m_params.pairSelect() == QStringLiteral("widest")) { for (Hlong i = 1; i < intra.Length(); ++i) if (intra[i].D() > intra[nPick].D()) nPick = i; }   // 20260903 ZJH 「最宽」HALCON 没有，从 all 里挑
            dValue = intra[nPick].D();
        }
        const bool bOk = abi::CheckItem::inRange(dValue, m_params.min(), m_params.max());
        if (nPick >= 0) {
            table.setScalar(ctx.strNode, QStringLiteral("edge1Row"), {r1[nPick].D()}); table.setScalar(ctx.strNode, QStringLiteral("edge1Col"), {c1[nPick].D()});
            table.setScalar(ctx.strNode, QStringLiteral("edge2Row"), {r2[nPick].D()}); table.setScalar(ctx.strNode, QStringLiteral("edge2Col"), {c2[nPick].D()});
            const abi::OverlayColor color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
            ov.push_back(edgeOverlay(r1[nPick].D(), c1[nPick].D(), dPhi, roi.dLen2, color));
            ov.push_back(edgeOverlay(r2[nPick].D(), c2[nPick].D(), dPhi, roi.dLen2, color));
        } else {
            ctx.strError = QStringLiteral("量不到边对（threshold=%1）").arg(m_params.threshold());
        }
        table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});
        abi::CheckItem item;
        item.strName = QStringLiteral("宽度"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
        item.dValue = dValue; item.dMin = m_params.min(); item.dMax = m_params.max(); item.strUnit = QStringLiteral("px"); item.bOk = bOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;   // 20260903 ZJH 量不到是业务结果：ok=false、value=NaN、状态 Ok
    } catch (HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
```

（`HMeasure` 构造与 `MeasurePairs` 的重载以 `HMeasure.h` 为准。）

- [ ] **Step 4: 找圆**

`src/06检测工具/04找圆/CMakeLists.txt`：`quartz_add_tool_plugin(quartz_tool_findcircle SOURCES FindCircleParams.h FindCircleParams.cpp FindCircleTool.h FindCircleTool.cpp Plugin.cpp)`。`Plugin.cpp` 同上，类名 `FindCircleTool`。

`FindCircleParams.h`：

```cpp
#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
struct CircleRoi { double dRow = 256, dCol = 320, dRadius = 40; };
// 20260903 ZJH 找圆参数（S1 设计 §3.4）：metrology 圆量测
class FindCircleParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString   imageFrom() const { return m_strImageFrom; }
    CircleRoi roi() const { return m_roi; }
    double    measureLength1() const { return m_dLen1; }
    double    measureLength2() const { return m_dLen2; }
    int       numMeasures() const { return m_nNumMeasures; }
    double    threshold() const { return m_dThreshold; }
    QString   transition() const { return m_strTransition; }
    double    minScore() const { return m_dMinScore; }
    double    diameterMin() const { return m_dDiameterMin; }
    double    diameterMax() const { return m_dDiameterMax; }
private:
    QString   m_strImageFrom = QStringLiteral("图像源.image");
    CircleRoi m_roi;
    double    m_dLen1 = 20.0, m_dLen2 = 5.0;
    int       m_nNumMeasures = 30;
    double    m_dThreshold = 20.0;
    QString   m_strTransition = QStringLiteral("all");
    double    m_dMinScore = 0.5;
    double    m_dDiameterMin = -1e9, m_dDiameterMax = 1e9;
};
}
```

`FindCircleParams.cpp`（`spec()` 助手同卡尺）：

```cpp
#include "FindCircleParams.h"
#include <QVariantMap>
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s; s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault; return s;
}
}
const QVector<abi::ParamSpec>& FindCircleParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec roi = spec("circleRoi", "圆区域", T::Field, "量测", P::Roi, QVariantMap{{"row", 256.0}, {"col", 320.0}, {"radius", 40.0}});
        roi.lstEnumText = {QStringLiteral("circle")}; roi.strTip = QStringLiteral("相对基准坐标系的期望圆：圆心与半径"); v.push_back(roi);
        abi::ParamSpec l1 = spec("measureLength1", "量测半长", T::Field, "量测", P::Double, 20.0); l1.varMin = 2.0; l1.varMax = 500.0; v.push_back(l1);
        abi::ParamSpec l2 = spec("measureLength2", "量测半宽", T::Field, "量测", P::Double, 5.0); l2.varMin = 1.0; l2.varMax = 100.0; v.push_back(l2);
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30); nm.varMin = 5; nm.varMax = 360; v.push_back(nm);
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0); th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")}; tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")}; v.push_back(tr);
        abi::ParamSpec ms = spec("minScore", "拟合分数下限", T::Field, "量测", P::Double, 0.5); ms.varMin = 0.0; ms.varMax = 1.0; v.push_back(ms);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec dmin = spec("diameterMin", "直径下限", T::Judge, "判定", P::Double, -1e9); dmin.varMin = -1e9; dmin.varMax = 1e9; dmin.strSuffix = QStringLiteral("px"); dmin.nDecimals = 3; v.push_back(dmin);
        abi::ParamSpec dmax = spec("diameterMax", "直径上限", T::Judge, "判定", P::Double, 1e9); dmax.varMin = -1e9; dmax.varMax = 1e9; dmax.strSuffix = QStringLiteral("px"); dmax.nDecimals = 3; v.push_back(dmax);
        return v;
    }();
    return s_vecSpecs;
}
bool FindCircleParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    const QVariantMap r = c.value(QStringLiteral("circleRoi")).toMap();
    m_roi.dRow = r.value(QStringLiteral("row")).toDouble(); m_roi.dCol = r.value(QStringLiteral("col")).toDouble(); m_roi.dRadius = r.value(QStringLiteral("radius")).toDouble();
    m_dLen1 = c.value(QStringLiteral("measureLength1")).toDouble(); m_dLen2 = c.value(QStringLiteral("measureLength2")).toDouble();
    m_nNumMeasures = c.value(QStringLiteral("numMeasures")).toInt();
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_strTransition = c.value(QStringLiteral("transition")).toString();
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_dDiameterMin = c.value(QStringLiteral("diameterMin")).toDouble(); m_dDiameterMax = c.value(QStringLiteral("diameterMax")).toDouble();
    return true;
}
void FindCircleParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("circleRoi"), QJsonObject{{"row", m_roi.dRow}, {"col", m_roi.dCol}, {"radius", m_roi.dRadius}});
    o.insert(QStringLiteral("measureLength1"), m_dLen1); o.insert(QStringLiteral("measureLength2"), m_dLen2);
    o.insert(QStringLiteral("numMeasures"), m_nNumMeasures); o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("transition"), m_strTransition); o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("diameterMin"), m_dDiameterMin); o.insert(QStringLiteral("diameterMax"), m_dDiameterMax);
}
void FindCircleParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
```

`FindCircleTool.h`：

```cpp
#pragma once
#include "FindCircleParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260903 ZJH 找圆（S1 设计 §3.4）：metrology 模型缓存在算子里（图幅变了才重建），每轮清掉对象、按基准系变换后的圆心重新加一个
class FindCircleTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FindCircle"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("找圆"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FindCircleParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    FindCircleParams              m_params;
    HalconCpp::HMetrologyModel    m_model;
    bool                          m_bModelReady = false;
    Hlong                         m_nModelWidth = 0, m_nModelHeight = 0;
};
}
```

`FindCircleTool.cpp`：

```cpp
#include "FindCircleTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
}
QVector<abi::FieldDesc> FindCircleTool::outputFields() const {
    return {field("row", "圆心行", QMetaType::Double, "px"), field("col", "圆心列", QMetaType::Double, "px"), field("radius", "半径", QMetaType::Double, "px"), field("diameter", "直径", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus FindCircleTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("diameter"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const Hlong nW = img.Width(), nH = img.Height();
        if (!m_bModelReady || nW != m_nModelWidth || nH != m_nModelHeight) {
            m_model.CreateMetrologyModel();
            m_model.SetMetrologyModelImageSize(nW, nH);
            m_nModelWidth = nW; m_nModelHeight = nH; m_bModelReady = true;
        } else {
            m_model.ClearMetrologyObject("all");   // 20260903 ZJH 圆心随基准系每轮不同：清掉重加，一个对象的开销可忽略
        }
        const CircleRoi roi = m_params.roi();
        double dRow = 0, dCol = 0;
        ctx.hoBase.AffineTransPoint2d(roi.dRow, roi.dCol, &dRow, &dCol);
        const HalconCpp::HTuple htNames("num_measures", "measure_transition", "min_score");
        HalconCpp::HTuple htValues;
        htValues.Append(static_cast<Hlong>(m_params.numMeasures()));
        htValues.Append(m_params.transition().toStdString().c_str());
        htValues.Append(m_params.minScore());
        const HalconCpp::HTuple htIndex = m_model.AddMetrologyObjectCircleMeasure(dRow, dCol, roi.dRadius, m_params.measureLength1(), m_params.measureLength2(), 1.0, m_params.threshold(), htNames, htValues);
        m_model.ApplyMetrologyModel(img);
        const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(htIndex, "all", "result_type", "all_param");
        QVector<abi::OverlayItem> ov;
        double dFitRow = dNaN, dFitCol = dNaN, dRadius = dNaN;
        if (htResult.Length() >= 3) { dFitRow = htResult[0].D(); dFitCol = htResult[1].D(); dRadius = htResult[2].D(); }
        else ctx.strError = QStringLiteral("圆拟合失败（minScore=%1）").arg(m_params.minScore());
        const double dDiameter = std::isnan(dRadius) ? dNaN : dRadius * 2.0;
        const bool bOk = abi::CheckItem::inRange(dDiameter, m_params.diameterMin(), m_params.diameterMax());
        if (!std::isnan(dRadius)) {
            abi::OverlayItem circle; circle.kind = abi::OverlayKind::Circle; circle.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
            circle.dRow = dFitRow; circle.dCol = dFitCol; circle.dRadius = dRadius;
            ov.push_back(circle);
            // 20260903 ZJH 量测到的边缘点连成折线（青）：现场看得出哪一段没量到
            HalconCpp::HTuple htMRow, htMCol;
            m_model.GetMetrologyObjectMeasures(htIndex, "all", &htMRow, &htMCol);
            abi::OverlayItem pts; pts.kind = abi::OverlayKind::Polyline; pts.color = abi::OverlayColor::Info;
            for (Hlong i = 0; i < htMRow.Length(); ++i) pts.pts.push_back(QPointF(htMCol[i].D(), htMRow[i].D()));
            if (pts.pts.size() >= 2) ov.push_back(pts);
        }
        table.setScalar(ctx.strNode, QStringLiteral("row"), {dFitRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dFitCol});
        table.setScalar(ctx.strNode, QStringLiteral("radius"), {dRadius});
        table.setScalar(ctx.strNode, QStringLiteral("diameter"), {dDiameter});
        abi::CheckItem item;
        item.strName = QStringLiteral("直径"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("diameter"));
        item.dValue = dDiameter; item.dMin = m_params.diameterMin(); item.dMax = m_params.diameterMax(); item.strUnit = QStringLiteral("px"); item.bOk = bOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        m_bModelReady = false;   // 20260903 ZJH 模型状态不明就重建
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
```

（`HMetrologyModel` 的 `AddMetrologyObjectCircleMeasure`/`GetMetrologyObjectResult`/`GetMetrologyObjectMeasures` 重载以 `HMetrologyModel.h` 为准；`GetMetrologyObjectMeasures` 若返回轮廓对象而不是行列 tuple，改用返回轮廓的 `GetContourXld` 抽点。）

`src/06检测工具/CMakeLists.txt` 加 `add_subdirectory(03卡尺)`、`add_subdirectory(04找圆)`。

- [ ] **Step 5: 编译并跑测试**

Run: `cmake --build --preset debug`；`-sf="*TestCaliper*"` ×3、`-sf="*TestFindCircle*"` ×3；全量 ×1
Expected: 零警告；全量 `test cases: 113 | 113 passed | 0 failed | 0 skipped`。

- [ ] **Step 6: DEVLOG 与提交**

```
### HH:MM - S1-a Task 8：卡尺与找圆算子
- **修改文件**: `src/06检测工具/03卡尺/*`, `src/06检测工具/04找圆/*`, `src/06检测工具/CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestCaliper.cpp`, `src/tests/TestFindCircle.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 卡尺 DLL（rect2 ROI 随基准系、measure_pairs 首/末/最宽、限值、边线叠加、量不到 NaN 不通过）；找圆 DLL（metrology 圆量测、模型缓存、圆心随基准系、拟合圆与量测点叠加）；两个用例
- **关联功能**: 检测工具（S1 设计 §3.3、§3.4）
```

```powershell
git add "src/06检测工具/03卡尺" "src/06检测工具/04找圆" "src/06检测工具/CMakeLists.txt" src/tests/plugins/CMakeLists.txt src/tests/CMakeLists.txt src/tests/TestCaliper.cpp src/tests/TestFindCircle.cpp DEVLOG.md
git commit -m "feat(tools): 卡尺与找圆算子 DLL

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---
### Task 9: 方案相机段、缺省方案与 brake_disk 端到端

**Files:**
- Create: `recipes/default.json`（仓库根）
- Modify: `src/01视觉内核/Solution.h/.cpp`（`cameras` 段）、`src/10应用/SolutionAssembler.cpp`（按方案配相机、目录不存在退回合成图）、`src/10应用/CMakeLists.txt`（POST_BUILD 拷 `recipes/`）、`README.md` 无头段的 station 行示例（`pass=`）
- Test: `src/tests/TestSolution.cpp`（扩展既有往返用例断言，不加 TEST_CASE）、`src/tests/TestHeadless.cpp`（+1：brake_disk 端到端，`${HALCONEXAMPLES}` 缺失时跳过）

**Interfaces:**
- Consumes: `SimCameraConfig::strFolder/bLoop/nStartIndex`（T3）、五个算子（T6–T8）、`abi::expandEnv`（T1）
- Produces: `Solution::cameras`（`QJsonObject`，相机名 → `{folder, loop, fps, width, height, startIndex, poolBlocks}`，键都可选）；`recipes/default.json`；构建目录里的 `recipes/default.json`

**本任务的裁定（计划层面细化 spec §3.6）**：参考图不入库——`refImage` 指向 `${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png`；`.shm` 不入库——`modelFile` 是相对 recipes 的 `assets/工位1/形状匹配.shm`，首次装配时由形状匹配算子从参考图训练生成。方案里的 ROI 数值是**起点**，实施者在 `brake_disk_bike_01.png` 上核对并调到 20 张全通过，最终数值写进报告与验收记录。

- [ ] **Step 1: 写失败的测试**

`src/tests/TestSolution.cpp` 的 `load(save())` 往返用例里，构造方案时加 `s.cameras = QJsonObject{{"Sim1", QJsonObject{{"folder", "${HALCONEXAMPLES}/images/brake_disk"}, {"fps", 10.0}, {"loop", true}}}};`，往返后追加：

```cpp
    CHECK(back.cameras.value("Sim1").toObject().value("fps").toDouble() == doctest::Approx(10.0));
    CHECK(back.cameras.value("Sim1").toObject().value("folder").toString() == "${HALCONEXAMPLES}/images/brake_disk");
    CHECK_FALSE(back.extra.contains("cameras"));   // 20260903 ZJH 已是已知键，不进 extra
```

`src/tests/TestHeadless.cpp` 末尾追加：

```cpp
TEST_CASE("Headless: 缺省方案 brake_disk 回放五算子链，20 条记录全部通过") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strExamples = qEnvironmentVariable("HALCONEXAMPLES");
    if (strExamples.isEmpty() || !QDir(strExamples + QStringLiteral("/images/brake_disk")).exists()) {
        MESSAGE("skipped: HALCONEXAMPLES 未设置或没有 images/brake_disk");   // 20260903 ZJH 别的机器上没有示例图：跳过并说明，不算失败
        CHECK(true);
        return;
    }
    const QString strRoot = tempRoot("brake");
    RootGuard guard{strRoot};
    REQUIRE(QDir().mkpath(strRoot + QStringLiteral("/plugins/tools")));
    REQUIRE(QDir().mkpath(strRoot + QStringLiteral("/recipes")));
    const QString strBin = QCoreApplication::applicationDirPath();
    for (const char* szDll : {"quartz_tool_imagesource.dll", "quartz_tool_shapematch.dll", "quartz_tool_findcircle.dll", "quartz_tool_caliper.dll", "quartz_tool_judge.dll"}) {
        REQUIRE(QFile::copy(strBin + QStringLiteral("/plugins/tools/") + QLatin1String(szDll), strRoot + QStringLiteral("/plugins/tools/") + QLatin1String(szDll)));
    }
    REQUIRE(QFile::copy(strBin + QStringLiteral("/recipes/default.json"), strRoot + QStringLiteral("/recipes/default.json")));   // 构建目录里的缺省方案
    const Run r = runHeadless({"--headless", "--frames", "20", "--fps", "20", "--root", strRoot});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains("plugins: loaded=5 skipped=0"));
    CHECK(r.strOut.contains("solution=刹车盘示例 stations=1"));
    CHECK(r.strOut.contains("station 工位1 trigger=Continuous nodes=5"));
    CHECK(r.strOut.contains("records=20 target=20"));
    CHECK(r.strOut.contains(" pass=20 "));                          // 20260903 ZJH 判定口径：五节点链 20 张全通过
    CHECK(r.strOut.contains("node 工位1/形状匹配 avgUs="));
    CHECK(r.strOut.contains("node 工位1/判定 avgUs="));
    CHECK(r.strOut.contains("result=ok"));
    CHECK(QFile::exists(strRoot + QStringLiteral("/recipes/assets/工位1/形状匹配.shm")));   // 首次装配训练出来的模型
}
```

- [ ] **Step 2: 跑测试确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: `TestSolution.cpp` 编译错误（`cameras` 不是成员）。

- [ ] **Step 3: `Solution::cameras`**

`Solution.h` 在 `QJsonObject comm;` 之前加：

```cpp
    // 20260903 ZJH S1：相机段（设计 §3.6 / §4.1），相机名 → {folder, loop, fps, width, height, startIndex, poolBlocks}，键都可选；
    // 装配器按它配每台 SimCamera，缺的键用命令行/缺省模板补。S2 真相机时再加品牌与序列号
    QJsonObject         cameras;
```

`Solution.cpp`：`kKnown` 加 `QStringLiteral("cameras")`；`fromJson` 里 `comm = …` 之前加 `cameras = o.value(QStringLiteral("cameras")).toObject();`；`toJson` 里 `comm` 之前加 `o.insert(QStringLiteral("cameras"), cameras);`；`makeDefault()` 不动（它仍是模板算子的最小方案，无头用例 2 与装配器用例靠它）。

- [ ] **Step 4: 装配器按方案配相机**

`SolutionAssembler.cpp` 的 `build()` 里 `SimCameraConfig cfg = camTemplate; cfg.strName = strCam;` 与池块数那行之间加：

```cpp
                // 20260903 ZJH S1：方案 cameras 段覆盖模板；回放目录不存在就退回合成图并记警告，程序照常起（设计 §7.1）
                const QJsonObject camJson = solution.cameras.value(strCam).toObject();
                if (camJson.contains(QStringLiteral("folder"))) cfg.strFolder = camJson.value(QStringLiteral("folder")).toString();
                if (camJson.contains(QStringLiteral("loop"))) cfg.bLoop = camJson.value(QStringLiteral("loop")).toBool(true);
                if (camJson.contains(QStringLiteral("fps"))) cfg.dFps = camJson.value(QStringLiteral("fps")).toDouble(cfg.dFps);
                if (camJson.contains(QStringLiteral("width"))) cfg.nWidth = camJson.value(QStringLiteral("width")).toInt(cfg.nWidth);
                if (camJson.contains(QStringLiteral("height"))) cfg.nHeight = camJson.value(QStringLiteral("height")).toInt(cfg.nHeight);
                if (camJson.contains(QStringLiteral("startIndex"))) cfg.nStartIndex = camJson.value(QStringLiteral("startIndex")).toInt(0);
                if (camJson.contains(QStringLiteral("poolBlocks"))) cfg.nPoolBlocks = camJson.value(QStringLiteral("poolBlocks")).toInt(cfg.nPoolBlocks);
                if (!cfg.strFolder.isEmpty() && !QDir(abi::expandEnv(cfg.strFolder)).exists()) {
                    QZ_LOGW("Assembler", QStringLiteral("相机 %1 的回放目录不存在（%2），退回合成图").arg(strCam, cfg.strFolder));
                    cfg.strFolder.clear();
                }
```

（`#include "PathExpand.h"`、`#include <QDir>`、`#include <QJsonObject>`。池块数那行改成在此之后：`cfg.nPoolBlocks += 2 * static_cast<int>(solution.stations.size());`——保留 Task 4 的加块逻辑，只是把基数改为「模板或方案给的 poolBlocks」。）

- [ ] **Step 5: 缺省方案与拷贝**

`recipes/default.json`（仓库根新建；UTF-8；数值是起点，Step 7 调到 20 张全通过）：

```json
{
  "version": 1,
  "name": "刹车盘示例",
  "cameras": {
    "Sim1": { "folder": "${HALCONEXAMPLES}/images/brake_disk", "fps": 10, "loop": true }
  },
  "stations": [
    {
      "name": "工位1",
      "executor": "local",
      "cameras": ["Sim1"],
      "trigger": { "mode": "Continuous", "timeoutMs": 500 },
      "heartbeatMs": 2000,
      "budgetMs": 0,
      "queue": { "capacity": 4, "policy": "DropOldest", "maxAgeMs": 500 },
      "calibration": "",
      "flow": {
        "nodes": [
          { "name": "图像源", "type": "ImageSource", "params": { "toGray": true } },
          { "name": "形状匹配", "type": "ShapeMatch", "params": {
              "modelRoi": { "r1": 200, "c1": 240, "r2": 290, "c2": 335 },
              "refImage": "${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png",
              "modelFile": "assets/工位1/形状匹配.shm",
              "minScore": 0.5, "angleStart": -180, "angleExtent": 360, "maxOverlap": 0.5,
              "numLevels": 0, "contrast": 0, "greediness": 0.9, "subpixel": "least_squares", "scoreMin": 0.6 } },
          { "name": "找圆", "type": "FindCircle", "params": {
              "circleRoi": { "row": 245, "col": 288, "radius": 213 },
              "measureLength1": 20, "measureLength2": 5, "numMeasures": 40, "threshold": 20, "transition": "all", "minScore": 0.5,
              "diameterMin": 410, "diameterMax": 440 } },
          { "name": "卡尺", "type": "Caliper", "params": {
              "measureRoi": { "row": 54, "col": 288, "phi": 1.5708, "len1": 40, "len2": 8 },
              "sigma": 1.0, "threshold": 20, "transition": "all", "pairSelect": "widest",
              "min": 30, "max": 55 } },
          { "name": "判定", "type": "Judge", "params": {
              "useNodes": "",
              "rule1Left": "找圆.diameter", "rule1Right": "卡尺.value", "rule1Op": "diff", "rule1Min": 350, "rule1Max": 410, "rule1Name": "直径−环宽" } }
        ],
        "edges": [
          { "from": "图像源", "to": "形状匹配" },
          { "from": "形状匹配", "to": "找圆" },
          { "from": "形状匹配", "to": "卡尺" },
          { "from": "找圆", "to": "判定" },
          { "from": "卡尺", "to": "判定" }
        ]
      }
    }
  ],
  "comm": {},
  "assets": {}
}
```

（`edges` 既定顺序也定基准系来源：引擎取「第一个前驱的 base」，找圆不写 `base`，所以卡尺的第一个前驱必须是形状匹配而不是找圆——上面的连线就是这么写的；拓扑序为 图像源、形状匹配、找圆、卡尺、判定（Kahn 按名字排序时找圆先于卡尺）。）

`src/10应用/CMakeLists.txt` 的 POST_BUILD 加一条：

```cmake
    # 20260903 ZJH S1：仓库里的 recipes/ 拷到 exe 旁（Paths::recipes() 的缺省根），缺省方案随构建走
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/recipes $<TARGET_FILE_DIR:quartz>/recipes
```

`.gitignore` 加一行 `/recipes/assets/`（训练出来的 `.shm` 与参考图副本不入库）。

- [ ] **Step 6: 编译、跑无头冒烟并调 ROI**

Run: `cmake --build --preset debug`；`build\Debug\quartz.exe --headless --frames 20 --fps 20`（走构建目录里的 `recipes/default.json`）
看 `station 工位1 … pass=N`、`node 工位1/形状匹配 … notOk=`。若 `pass < 20`：用 `.tmp_test/` 下的临时 HDevelop/HALCON C++ 小程序在 `brake_disk_bike_01.png` 上核对模型 ROI（毂心）、外圆圆心半径、卡尺矩形位置（落在外环实心带上、避开小孔），改 `recipes/default.json` 再跑；调到 `pass=20` 后删掉 `.tmp_test/`。调不到 20 就把用例断言改成 `pass>=18` 并在报告里写明是哪两张、为什么（评审会核对）。

- [ ] **Step 7: 跑测试**

Run: `-sf="*TestSolution*"` ×3、`-sf="*TestHeadless*"` ×3；全量 ×1
Expected: 零警告；全量 `test cases: 114 | 114 passed | 0 failed | 0 skipped`；`%TEMP%` 无 `quartz_headless_*`。

- [ ] **Step 8: README 无头段 station 行示例加 `pass=`，DEVLOG 与提交**

`README.md` ③ 节无头输出示例的 station 行在 `ok=` 后加 `pass=`（判定口径），并加一句「`pass=` 是判定算子/各节点 AND 的通过数，`ok=` 是引擎『全部节点 Ok』的数」。

```
### HH:MM - S1-a Task 9：方案相机段与缺省方案端到端
- **修改文件**: `src/01视觉内核/Solution.h`, `src/01视觉内核/Solution.cpp`, `src/10应用/SolutionAssembler.cpp`, `src/10应用/CMakeLists.txt`, `recipes/default.json`, `.gitignore`, `README.md`, `src/tests/TestSolution.cpp`, `src/tests/TestHeadless.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 方案 cameras 段（相机名 → 回放目录/帧率/循环等）；装配器按方案配 SimCamera，目录不存在退回合成图；缺省方案 brake_disk 五算子链入库并随构建拷到 recipes/；无头 brake_disk 端到端用例（HALCONEXAMPLES 缺失跳过）；README pass= 说明
- **关联功能**: 方案与装配（S1 设计 §3.6、§4.1、§7.1）
```

```powershell
git add "src/01视觉内核/Solution.h" "src/01视觉内核/Solution.cpp" "src/10应用/SolutionAssembler.cpp" "src/10应用/CMakeLists.txt" recipes/default.json .gitignore README.md src/tests/TestSolution.cpp src/tests/TestHeadless.cpp DEVLOG.md
git commit -m "feat(app): 方案相机段、brake_disk 缺省方案与无头端到端

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 10: 验收记录与文档收尾

**Files:**
- Create: `docs/验收记录-S1a.md`
- Modify: `README.md`、`HANDOFF.md`、`DEVLOG.md`、`src/01视觉内核/README.md`、`src/03相机/README.md`、`src/06检测工具/README.md`、`src/07适配层/README.md`

- [ ] **Step 1: 全量跑一遍并干净重编**

Run: `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1`
Expected: `RESULT total=114 passed=114 failed=0`，退出码 0。再 `cmake --build --preset debug --clean-first`，输出里搜不到 "warning"。`Get-ChildItem $env:TEMP -Directory -Filter "quartz_*"` 与 `-Filter "quartz_*" -File` 都为空。

- [ ] **Step 2: 写 docs/验收记录-S1a.md**

```markdown
# S1-a 验收记录：内核与算子——五个算子 DLL、文件夹回放、记录持帧与显示包、缺省方案端到端

> 记录时间：（实际时间）
> 对应计划：docs/superpowers/plans/2026-09-03-quartz-s1a-kernel-tools.md
> 设计：docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md
> 自动化基线：scripts/run_tests.ps1 → RESULT total=114 passed=114 failed=0；干净重编零警告
> 提交：（Task 1–9 各自的提交号）

| # | 验收项 | 判定 | 证据 |
|---|---|---|---|
| 1 | abi 助手：CheckItem/OverlayItem 往返、${ENV} 展开与相对 recipes 路径；kAbiVersion 仍为 2 | 通过 | TestResultTable、TestAbi |
| 2 | 节拍预算 budgetMs → Timeout；非 Ok 节点日志节流与恢复 | 通过 | TestStationRunner、TestFlowEngine |
| 3 | SimCamera 文件夹回放：自然序、件号、尺寸不符跳过、循环/停流、软触发逐张 | 通过 | TestSimCamera |
| 4 | 记录持帧与显示包：pFrame、节点状态、检查项、叠加、工位结果；pass 统计 | 通过 | TestStationRunner、TestHeadless |
| 5 | 桥传整条记录；节流器每工位留最新一条、旧帧释放；工位行判定口径 | 通过 | TestSignalBridge、TestDisplayThrottle |
| 6 | 图像源、判定（四槽规则、缺字段不通过） | 通过 | TestImageSource、TestJudge |
| 7 | 形状匹配：训练、位姿与 base、.shm 持久化、无模型 ConfigError | 通过 | TestShapeMatch |
| 8 | 卡尺与找圆：宽度/直径、限值、随基准系、量不到 NaN | 通过 | TestCaliper、TestFindCircle |
| 9 | 缺省方案 brake_disk 五算子链无头 20 条全通过 | 通过 | TestHeadless（HALCONEXAMPLES 存在时） |
| 10 | 只重编卡尺 DLL 后重启即生效（spec §14 验收句） | 部分 | 人工：改 CaliperParams 一个缺省值，`cmake --build --preset debug --target quartz_tool_caliper`，重启 quartz.exe 看属性表/无头输出变化 |
| 11 | 运行画面显示帧/叠加/检查项、属性表、ROI 编辑器 | 不适用 | S1-b |

## 遗留 Minor（本切片评审记录）

（执行时由评审结论填写）

## 控制端裁定（执行期）

（执行时由台账填写）

## 待 S1-b

- HalconView（HWindow 承载、叠加图元、ROI drawing object）、RailBar、PropertyDrawer、CheckItemPanel、训练按钮链路、关窗自动存
- 人工验收 1–4（设计 §7.2）
```

- [ ] **Step 3: 更新 README、HANDOFF、各目录 README**

README：状态段改为「当前状态：**S1-a 完成**（五个算子 DLL、SimCamera 文件夹回放、记录持帧与显示包、brake_disk 缺省方案无头 20/20，114 项测试全绿），S1-b 运行画面进行中。」；③ 节 `RESULT total=99 …` 改为 `RESULT total=114 passed=114 failed=0`；无头段补「缺省方案 `recipes/default.json` 用 `${HALCONEXAMPLES}` 指向 HALCON 示例图，目录不存在退回合成图」；② 目录导览 `recipes/` 一行补「`assets/` 训练产物不入库」；⑤ 交付切片表 S1 行拆成 S1-a（完成）/S1-b（进行中）。

HANDOFF：第 2 节加 `- [x] S1-a 完成：…，114 项测试全绿，验收记录 docs/验收记录-S1a.md`；第 3 节改为 `- [ ] 写 S1-b 计划（运行画面：HalconView/RailBar/PropertyDrawer/CheckItemPanel/训练链/关窗自动存，设计 §6）` 与 `- [ ] 用户写 §16 第 1、2 条决策`；第 5 节：1. 读验收记录 S1a 遗留；2. 写 S1-b 计划；第 6 节：推送。

各目录 README：`01视觉内核` 表加 `DisplayPack.h`、`LogThrottle.h` 行，`abi/` 段加 `CheckItem.h`、`Overlay.h`、`PathExpand.h`；`03相机` SimCamera 行补「文件夹回放（S1）」；`06检测工具` 表把 01图像源/02形状匹配/03卡尺/04找圆/06判定 标「已落地（S1-a）」，05像素转物理 标 S5，07–09 标 S3；`07适配层` 加 `RecordView.h`、`DisplayThrottle.h/.cpp` 已落地，`ImageConvert` 改为「不做（实时显示走 HWindow）」。

DEVLOG 顶部：

```
### HH:MM - S1-a 收尾：验收记录与状态同步
- **修改文件**: `docs/验收记录-S1a.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`, `src/03相机/README.md`, `src/06检测工具/README.md`, `src/07适配层/README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S1-a 验收记录（114 项全绿、干净重编零警告、一项人工）；README 状态、RESULT 行、缺省方案说明、切片表；HANDOFF 指向 S1-b 与 §16 决策；各目录 README 标记已落地件
- **关联功能**: S1-a 收尾
```

- [ ] **Step 4: 提交**

```powershell
git add "docs/验收记录-S1a.md" README.md HANDOFF.md DEVLOG.md "src/01视觉内核/README.md" "src/03相机/README.md" "src/06检测工具/README.md" "src/07适配层/README.md"
git commit -m "docs: S1-a 验收记录与状态更新

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

## 自查

**规格覆盖**：设计 §2.1–2.4（键名、CheckItem、Overlay、Roi 形状约定）→ Task 1；§3.1 图像源、§3.5 判定 → Task 6；§3.2 形状匹配 → Task 7；§3.3 卡尺、§3.4 找圆 → Task 8；§3.6 缺省方案 → Task 9（参考图与 .shm 不入库的细化写在任务头）；§4.1 文件夹回放 → Task 3；§4.2 budgetMs、日志节流 → Task 2；§5.1 记录持帧、§5.2 显示包 → Task 4；§5.3 桥、节流器 → Task 5；§7.1 自动化各行 → 对应任务的测试；§7.2 人工验收 1–4 与 §6 全部 → S1-b；§7.3 切分 → 本计划即 S1-a。终审建议：Software 触发端到端用例（设计 §7.1「软触发端到端」行）——**本计划未覆盖**，理由：装配器接线在 S0-b3 已由 TestSolutionAssembler 覆盖，无头替软触发工位戳触发那段需要一份带 Software 工位的方案，随 S1-b 的属性表用例一起做；记入验收记录「待 S1-b」。

**占位符扫描**：验收记录里「（实际时间）」「（Task 1–9 各自的提交号）」「（执行时由评审结论填写）」「（执行时由台账填写）」是运行期填写项；缺省方案 ROI 数值是起点、Task 9 Step 6 调定；HalconCpp 重载差异按 Global Constraints 的规则处理；其余无 TBD。

**类型一致性**：`CheckItem::inRange/unlimited`、`checkItemsToList/checkItemsFromList`、`overlaysToList/overlaysFromList`、`kFieldOk/kFieldItems/kFieldOverlay/kFieldBase` 在 Task 1 定义，Task 4/6/7/8 使用一致；`expandEnv/resolveRecipePath` Task 1 定义，Task 3（SimCamera）、Task 7（模型路径）、Task 9（装配器）使用一致；`RawFrame::nPartNo` Task 3 加，`buildFrame` 带进 `Frame::nPartNo`；`DisplayPack{overlays,items,nodes,bOk}`/`NodeBrief` Task 4 定义，Task 5 `RecordView` 与测试使用一致；`RunRecord::bOk/pFrame/pDisplay` Task 4 定义，Task 5 桥与 Task 4/9 测试一致；`StationStats::nPass` Task 4 定义，Task 4 无头 `pass=` 与 Task 9 用例一致；`StationDef::nBudgetMs` Task 2 定义，Task 9 方案 JSON 写 `budgetMs`；`Solution::cameras` Task 9 定义，装配器同任务使用；测试计数 99 → 101 → 103 → 104 → 105 → 106 → 109 → 111 → 113 → 114 与各任务 Expected 一致。

---

## 执行后记（2026-09-03 至 09-04，子代理驱动执行）

**提交**：T1 6bb6bbf · T2 8992ef1 · T3 bbab3df · T4 b4674ce · T5 4c9243e · T6 8c993e5 · T7 6cf4820 · T8 cec736a · T9 586ad86 + 269143e · T10 336ca4f（另有控制端提交 c2a866a 更正 DEVLOG 时间戳）。终审修复波：9de47d6 · 862a4b6 · e21de18 · ae5f7a5。测试 99 → 118，干净重编零警告，无头缺省方案 `records=20 target=20 pass=20`，五节点 `notOk=0`。

**每任务评审**：全部 spec ✅ / quality Approved；只有 Task 9 触发一轮修复（缺省方案里两个找圆参数是探针程序的误留默认值，未在调参表披露，已恢复计划值并重跑）。

**计划本身的缺陷（执行期发现并已按裁定改正）**：
1. Task 3 的测试夹具 `bad_5.png` 在自然序里排在 `img_*` 之前，会成为 `open()` 定图幅的第一张，反转用例意图 → 改名 `img_bad.png`（裁定 7，正文已同步）。
2. Task 5 的 `TestDisplayThrottle` 断言 `use_count == 1`，但局部变量 `v1` 仍持帧 → 在 `onRecord(v1)` 后加 `v1.pFrame.reset()`（裁定 4，正文已同步）。
3. Task 8 的 `AffineTransPoint2d`/`HomMat2dToAffinePar` 调用形式与 HALCON 26.05 头文件不符（返回首个坐标而非双出参）→ 派工时直接给了真实签名（裁定 3）。
4. 设计文档与本计划都把 HALCON 的 `brake_disk` 目录当成「20 张同一零件」，实为 11 张 `brake_disk_bike_*`（640×512）加 9 张 `brake_disk_part_*`（1280×1024，另一个零件）；20 条记录来自 11 张唯一图循环，另 9 张按图幅跳过（裁定 10，spec §1、§7.2 已改准）。

**终审（opus，整支 0bcc503..269143e + docs）**：With fixes，C=2 / I=5 / M=15。
- C1 `ShapeMatchTool`：只改 `modelRoi` 不点训练时重载旧 `.shm` 却用新 ROI 中心当参考原点，`base` 静默带系统性偏移（RED 复现为 5 px 列偏移）。
- C2 `SimCamera`：`close()` 后换更大图幅的目录再 `open()`，池仍是旧块尺寸，`memcpy` 越界。
- I1 工位判定在有判定节点时丢弃 `bAll`（RED 复现：判定之后的 Failed 节点仍报 pass）；I2 卡尺量测框出界抛 #3022 被当故障；I3 `NodeBrief` 缺 `bOk`；I4 池公式偏离 spec §5.1 且桥的已投递事件是无界持帧方；I5 台账与代码不符。
- 修复波一波（裁定 13–17）四个提交全部修完，定向复审 Approved 无新缺陷；遗留 minor 的分诊与「S1-b 必须知道」写进 `docs/验收记录-S1a.md`。裁定 9（卡尺边坐标置 NaN）被终审撤销：结果表每轮新建，陈值不会外泄。

**正文同步范围**：修复波中能逐字对应的 7 处 hunk 已回写进本计划；`StationRunner.cpp`、`SimCamera.cpp/.h`、`ShapeMatchTool.cpp`、`CaliperTool.cpp`、`SignalBridge.cpp/.h`、`MainWindow.cpp`、`SolutionAssembler.cpp` 在正文里只有改动点摘录，其终审修复以提交为准。
