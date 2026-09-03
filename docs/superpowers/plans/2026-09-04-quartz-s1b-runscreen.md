# Quartz S1-b 运行画面 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把 S1-a 的内核成果变成能操作的运行画面：HALCON 窗口显示当前帧与叠加图元，左侧窄栏切工位与节点，右侧悬浮抽屉按参数规格渲染属性表并热更新，底部检查项表显示实测与限值，「训练」按钮用当前帧重建形状模型，关窗自动存方案。

**Architecture:** 布局 B2（左窄图标栏 + 满幅图像 + 右悬浮抽屉 + 底部可折叠面板）。所有**判断逻辑**抽成不依赖 QWidget 的纯函数与模型类（`ViewGeometry`、`PropertyModel`），由自动化用例覆盖；QWidget 与 HALCON 窗口只是它们的外壳，靠零警告构建、全量用例仍绿、以及一次带超时的真界面冒烟（起进程 → 看日志 → 杀进程）来把关。界面只持 `Solution&` 与 `ToolRegistry&`，改参数一律走 `Solution::setParam`，绝不直接碰 `StationRunner`。

**Tech Stack:** C++20 / VS 2026（MSVC 14.52）/ CMake preset `vs2026`（构建预设 `debug`）/ Qt 6.10.1 msvc2022_64（Widgets）/ HALCON 26.05 Progress XL（`HC_LARGE_IMAGES`，`HWindow` 原生窗口 + drawing object）/ doctest

**Spec:** `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`（§6 全部、§2.3 叠加、§2.4 ROI 形状约定、§5.3 节流器、§7.2 人工验收）；上位 `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`（§2 原则 3/4、§7 适配层、§9 停机顺序、§11 现场层）

## Global Constraints

- 编译：`/W4 /permissive- /utf-8`，零警告；全局定义 `HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN`；`cmake --build --preset debug` 全量
- 界面只依赖 `quartz_ui`（内含 07适配层 + 09界面）已有的依赖：`quartz_vision`（PUBLIC）与 `Qt6::Widgets`；不新增第三方库
- **界面 → 内核只有一条路**：属性表提交 → `Solution::setParam(工位, 节点, 键, 值, registry, &err, &corrections)` → 装配器已接好的 `bindSolution` 回调 → `StationRunner::setParam`。界面不持 `StationRunner*`、不持 `SolutionAssembler*` 的运行接口（只在 `main.cpp` 里连线）
- **判据只有一份**（架构 §2 原则 3）：界面显示的「通过」一律取 `RecordView::bOk` / `NodeBrief::bOk`，不自己重算
- **帧可能为空**：`RecordView::bHasFrame` 为真时 `pFrame` 仍可能是空（桥的在途上限，见 `07适配层/README.md` 的持帧账）；此时只更新计数与检查项，不换图，绝不解引用空指针
- 逻辑与外壳分离：凡是能不依赖 QWidget/HWindow 算出来的，都放进 `ViewGeometry`/`PropertyModel` 并写用例；QWidget 里只留摆放、信号槽与调用
- HALCON C++ 方法名与参数顺序以 26.05 头文件（`E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress/include/halconcpp/`）为准；与计划不符时按头文件改，报告写明，不算偏离
- 命名 camelCase；成员 `m_`、静态 `s_`、类型前缀 `n/d/b/str/p/vec/map/ho/ht`；HALCON 对象成员用 `m_ho…`
- 注释以执行当天日期开头（`20260904 ZJH`，跨日改当天）并解释为什么；信号与槽必须注明触发时机与携带数据
- 每次提交前在 `DEVLOG.md` 当日段顶部加条目（时间取 `Get-Date`，概述 ≤ 15 字）；日期段不存在就新建
- 测试：doctest 单 exe；过滤一律 `-sf="*Test<文件>*"`；全量三遍；`scripts\run_tests.ps1` 末行 `RESULT total=N passed=N failed=0` 是判据；`%TEMP%` 无 `quartz_*` 残留；测试计数 118 → 120 → 120 → 123 → 123 → 124 → 124 → 124
- 界面冒烟（Task 2 起每个改界面的任务都要做一次）：
  ```powershell
  $p = Start-Process build\Debug\quartz.exe -PassThru
  Start-Sleep -Seconds 12
  if (-not $p.HasExited) { $p.CloseMainWindow() | Out-Null; Start-Sleep -Seconds 3 }
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
  Get-Content build\Debug\logs\quartz.log -Tail 40
  ```
  日志里必须出现工位 started、SimCamera 取流、关窗后 stopped 与底座停机，且没有 Fatal；把这段日志贴进报告
- 提交：每任务一个提交，只 `git add` 本任务改的具体路径（绝不 `-A`/`.`），结尾 `Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>`；不推送

---

## 文件结构

| 路径 | 职责 | 任务 |
|---|---|---|
| `src/09界面/运行画面/ViewGeometry.h/.cpp`（新） | 纯函数：缩放/平移/适配算 `SetPart` 矩形、屏幕↔图像坐标、ROI JSON ↔ HALCON drawing object 参数、叠加语义色 → HALCON 颜色名 | T1 |
| `src/09界面/运行画面/HalconView.h/.cpp`（新） | QWidget 承载 `HWindow`：显示帧与叠加、滚轮缩放、拖拽平移、双击适配、冻结、drawing object 画 ROI | T2 |
| `src/09界面/运行画面/PropertyModel.h/.cpp`（新） | 参数规格 → 行模型（层›分组、可见性、编辑器类型），提交走 `Solution::setParam` 并回显修正 | T3 |
| `src/09界面/运行画面/PropertyDrawer.h/.cpp`（新） | 右侧悬浮抽屉：`QTreeWidget` 外壳 + 每种 `ParamType` 的编辑器 | T4 |
| `src/09界面/运行画面/RailBar.h/.cpp`（新） | 左侧窄栏：工位圆点 + 当前工位的节点圆点，颜色随状态，点选发信号 | T5 |
| `src/09界面/运行画面/CheckItemPanel.h/.cpp`（新） | 底部可折叠检查项表 | T5 |
| `src/09界面/运行画面/MainWindow.h/.cpp` | B2 布局装配、选中联动、训练链、关窗自动存、状态栏 | T6 |
| `src/10应用/main.cpp` | 把 `Solution&`、`ToolRegistry&` 传给窗口；关窗保存后再停机 | T6 |
| `src/09界面/CMakeLists.txt` | 新增源文件 | T1–T5 |
| `src/tests/TestViewGeometry.cpp`（新）、`TestPropertyModel.cpp`（新）、`src/tests/CMakeLists.txt` | 自动化用例 | T1、T3 |
| `docs/验收记录-S1b.md`（新）、`README.md`、`HANDOFF.md`、`src/09界面/README.md` | 收尾 | T7 |

## 各任务的接口约定

- **T1 产出**：`namespace quartz::ui`：`struct ViewRect { double dRow1, dCol1, dRow2, dCol2; }`；`ViewRect fitRect(int nImgW, int nImgH, int nViewW, int nViewH)`；`ViewRect zoomRect(const ViewRect&, double dFactor, double dAnchorRow, double dAnchorCol, int nImgW, int nImgH)`；`ViewRect panRect(const ViewRect&, double dDeltaRow, double dDeltaCol, int nImgW, int nImgH)`；`void widgetToImage(const ViewRect&, int nViewW, int nViewH, int nX, int nY, double* pRow, double* pCol)`；`const char* overlayColorName(abi::OverlayColor)`；`QString roiShapeOf(const abi::ParamSpec&)`；`bool roiToDrawingParams(const QString& strShape, const QVariantMap& roi, QVector<double>* pOut, QString* pErr)`；`QVariantMap drawingParamsToRoi(const QString& strShape, const QVector<double>& params)`
- **T2 产出**：`class HalconView : public QWidget`：`void showRecord(const RecordView&)`、`void setNodeFilter(const QString&)`、`void setFrozen(bool)`、`bool frozen() const`、`void beginRoiEdit(const QString& strShape, const QVariantMap& roiInit)`、`void endRoiEdit(bool bAccept)`、信号 `roiEdited(const QVariantMap&)`、`roiEditCancelled()`、`abi::FramePtr currentFrame() const`
- **T3 产出**：`struct PropertyRow { QString strKey, strLabel, strGroup, strTip; abi::ParamTier tier; abi::ParamType type; QVariant varValue, varMin, varMax, varDefault; int nDecimals; QStringList lstEnumText; QVariantList lstEnumValue; QString strSuffix; bool bOddOnly; QString strRoiShape; }`；`class PropertyModel`：`void setNode(const vision::Solution&, const vision::ToolRegistry&, const QString& strStation, const QString& strNode)`、`QVector<PropertyRow> rows() const`、`bool isVisible(const PropertyRow&) const`、`bool commit(vision::Solution&, const vision::ToolRegistry&, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections)`、`QVariant value(const QString& strKey) const`
- **T4 产出**：`class PropertyDrawer : public QWidget`：`void showNode(const QString& strStation, const QString& strNode)`、`void refresh()`、信号 `roiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi)`、`buttonPressed(const QString& strKey)`、`paramCommitted(const QString& strKey)`
- **T5 产出**：`class RailBar : public QWidget`：`void setStations(const QStringList&)`、`void setNodes(const QString& strStation, const QVector<vision::NodeBrief>&)`、`void setStationState(const QString&, const StationCounters&)`、信号 `stationSelected(const QString&)`、`nodeSelected(const QString& strStation, const QString& strNode)`；`class CheckItemPanel : public QWidget`：`void setItems(const QVector<abi::CheckItem>&)`、`void setNodeFilter(const QString&)`
- **T6 产出**：`MainWindow(vision::Solution&, vision::ToolRegistry&, const QVector<vision::PluginRecord>&, QWidget*)`，槽 `onFlushed(...)` 不变

---
### Task 1: 视图几何与 ROI 换算（纯函数）

**Files:**
- Create: `src/09界面/运行画面/ViewGeometry.h`、`ViewGeometry.cpp`
- Modify: `src/09界面/CMakeLists.txt`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestViewGeometry.cpp`

**Interfaces:**
- Consumes: `abi::OverlayColor`（`abi/Overlay.h`）、`abi::ParamSpec`（`abi/ParamSpec.h`，ROI 形状写在 `lstEnumText[0]`）
- Produces: `ViewRect`、`fitRect`、`zoomRect`、`panRect`、`widgetToImage`、`overlayColorName`、`roiShapeOf`、`roiToDrawingParams`、`drawingParamsToRoi`

- [ ] **Step 1: 写失败的测试**

新建 `src/tests/TestViewGeometry.cpp`：

```cpp
// 20260904 ZJH 视图几何：HALCON SetPart 矩形的缩放/平移/适配、屏幕到图像坐标、ROI JSON 与 drawing object 参数互转
#include <doctest/doctest.h>
#include "ViewGeometry.h"
#include <QVariantMap>
#include <cmath>
using namespace quartz::ui;
using namespace quartz::abi;

TEST_CASE("ViewGeometry: 适配、缩放、平移都夹在图像范围内") {
    // 20260904 ZJH 适配：宽高比不同时按较小的缩放比来，短边留白居中；SetPart 的矩形允许超出图像，HALCON 自己填背景
    const ViewRect fit = fitRect(640, 480, 800, 400);   // 视图更扁：以宽为准，行方向留白
    CHECK(fit.dCol1 == doctest::Approx(0.0));
    CHECK(fit.dCol2 == doctest::Approx(639.0));
    CHECK((fit.dRow1 + fit.dRow2) / 2.0 == doctest::Approx(239.5));           // 居中
    CHECK(fit.dRow2 - fit.dRow1 == doctest::Approx((639.0) * 400.0 / 800.0)); // 视图宽高比
    const ViewRect fit2 = fitRect(640, 480, 400, 800);   // 视图更瘦：以高为准
    CHECK(fit2.dRow1 == doctest::Approx(0.0));
    CHECK(fit2.dRow2 == doctest::Approx(479.0));
    CHECK((fit2.dCol1 + fit2.dCol2) / 2.0 == doctest::Approx(319.5));

    // 20260904 ZJH 缩放：锚点（鼠标下那个图像点）在缩放前后落在同一处，这是「以鼠标为中心缩放」的定义
    const ViewRect base{0.0, 0.0, 479.0, 639.0};
    const ViewRect zoomed = zoomRect(base, 0.5, 100.0, 200.0, 640, 480);      // 0.5 = 放大一倍（矩形变小）
    CHECK(zoomed.dRow2 - zoomed.dRow1 == doctest::Approx(479.0 * 0.5));
    CHECK(zoomed.dCol2 - zoomed.dCol1 == doctest::Approx(639.0 * 0.5));
    const double dAnchorFracRow = (100.0 - base.dRow1) / (base.dRow2 - base.dRow1);
    const double dAnchorFracRow2 = (100.0 - zoomed.dRow1) / (zoomed.dRow2 - zoomed.dRow1);
    CHECK(dAnchorFracRow2 == doctest::Approx(dAnchorFracRow));

    // 20260904 ZJH 缩放上限：不许把矩形缩到 1 像素以下（再缩就只剩噪点，鼠标也无法退出来）
    ViewRect tiny = base;
    for (int i = 0; i < 40; ++i) tiny = zoomRect(tiny, 0.5, 240.0, 320.0, 640, 480);
    CHECK(tiny.dRow2 - tiny.dRow1 >= 1.0);
    CHECK(tiny.dCol2 - tiny.dCol1 >= 1.0);
    // 20260904 ZJH 缩放下限：最多缩到图像的 8 倍外框，再缩没有意义
    ViewRect huge = base;
    for (int i = 0; i < 40; ++i) huge = zoomRect(huge, 2.0, 240.0, 320.0, 640, 480);
    CHECK(huge.dRow2 - huge.dRow1 <= 480.0 * 8.0 + 1.0);

    // 20260904 ZJH 平移：整体挪动，尺寸不变；挪到离图像太远时被拉回来（图像至少留一半在视野里）
    const ViewRect moved = panRect(base, 30.0, -20.0, 640, 480);
    CHECK(moved.dRow2 - moved.dRow1 == doctest::Approx(base.dRow2 - base.dRow1));
    CHECK(moved.dRow1 == doctest::Approx(30.0));
    CHECK(moved.dCol1 == doctest::Approx(-20.0));
    const ViewRect far = panRect(base, 100000.0, 0.0, 640, 480);
    CHECK(far.dRow1 < 480.0);   // 没被推到图像外面去
}

TEST_CASE("ViewGeometry: 屏幕坐标转图像坐标、语义色、ROI 与 drawing object 参数互转") {
    const ViewRect part{0.0, 0.0, 479.0, 639.0};
    double dRow = 0, dCol = 0;
    widgetToImage(part, 640, 480, 0, 0, &dRow, &dCol);
    CHECK(dRow == doctest::Approx(0.0));
    CHECK(dCol == doctest::Approx(0.0));
    widgetToImage(part, 640, 480, 320, 240, &dRow, &dCol);
    CHECK(dRow == doctest::Approx(479.0 * 240.0 / 480.0));
    CHECK(dCol == doctest::Approx(639.0 * 320.0 / 640.0));
    // 20260904 ZJH 视图被拉伸时按各自方向的比例换算，不假设等比
    widgetToImage(part, 1280, 240, 640, 120, &dRow, &dCol);
    CHECK(dCol == doctest::Approx(639.0 * 0.5));
    CHECK(dRow == doctest::Approx(479.0 * 0.5));

    CHECK(std::string(overlayColorName(OverlayColor::Ok)) == "green");
    CHECK(std::string(overlayColorName(OverlayColor::Ng)) == "red");
    CHECK(std::string(overlayColorName(OverlayColor::Info)) == "cyan");

    ParamSpec spec;
    spec.type = ParamType::Roi;
    spec.lstEnumText = {QStringLiteral("rect2")};
    CHECK(roiShapeOf(spec) == "rect2");
    ParamSpec noShape;
    noShape.type = ParamType::Roi;
    CHECK(roiShapeOf(noShape) == "rect1");   // 20260904 ZJH 没写形状按最常见的 rect1 兜底，不让界面崩

    // 20260904 ZJH rect1：JSON 四个角 ↔ HALCON create_drawing_object_rectangle1(row1,col1,row2,col2)
    QVector<double> params;
    QString strErr;
    REQUIRE(roiToDrawingParams("rect1", QVariantMap{{"r1", 10.0}, {"c1", 20.0}, {"r2", 110.0}, {"c2", 220.0}}, &params, &strErr));
    REQUIRE(params.size() == 4);
    CHECK(params[0] == doctest::Approx(10.0));
    CHECK(params[3] == doctest::Approx(220.0));
    const QVariantMap back = drawingParamsToRoi("rect1", params);
    CHECK(back.value("r2").toDouble() == doctest::Approx(110.0));
    CHECK(back.size() == 4);

    // 20260904 ZJH rect2：row,col,phi,len1,len2（phi 弧度，HALCON 原样）
    REQUIRE(roiToDrawingParams("rect2", QVariantMap{{"row", 100.0}, {"col", 200.0}, {"phi", 0.5}, {"len1", 40.0}, {"len2", 8.0}}, &params, &strErr));
    REQUIRE(params.size() == 5);
    CHECK(params[2] == doctest::Approx(0.5));
    CHECK(drawingParamsToRoi("rect2", params).value("len2").toDouble() == doctest::Approx(8.0));

    // 20260904 ZJH circle：row,col,radius
    REQUIRE(roiToDrawingParams("circle", QVariantMap{{"row", 50.0}, {"col", 60.0}, {"radius", 30.0}}, &params, &strErr));
    REQUIRE(params.size() == 3);
    CHECK(drawingParamsToRoi("circle", params).value("radius").toDouble() == doctest::Approx(30.0));

    // 20260904 ZJH 缺键按 0 补齐但要报出来：方案里手写坏了的 ROI 不能静默变成一个畸形框
    CHECK_FALSE(roiToDrawingParams("circle", QVariantMap{{"row", 50.0}}, &params, &strErr));
    CHECK(strErr.contains("radius"));
    CHECK_FALSE(roiToDrawingParams("nope", QVariantMap{}, &params, &strErr));
    CHECK(strErr.contains("nope"));
    CHECK(drawingParamsToRoi("rect1", QVector<double>{1.0}).isEmpty());   // 参数不够：返回空表，调用方保留原值
}
```

`src/tests/CMakeLists.txt` 的源清单里 `TestDisplayThrottle.cpp` 之后加 `TestViewGeometry.cpp`。

- [ ] **Step 2: 跑测试确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译错误——找不到 `ViewGeometry.h`。

- [ ] **Step 3: 写 `ViewGeometry.h`**

```cpp
#pragma once
#include "Overlay.h"
#include "ParamSpec.h"
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

// 20260904 ZJH HALCON 窗口的可视矩形（set_part 的四个数，图像坐标，含端点）。行在前列在后，与 HALCON 一致；
// 允许越出图像边界——HALCON 会用背景色填，缩小到比图像还大时正是这种情况
struct ViewRect {
    double dRow1 = 0.0, dCol1 = 0.0, dRow2 = 0.0, dCol2 = 0.0;
    double height() const { return dRow2 - dRow1; }
    double width() const { return dCol2 - dCol1; }
};

// 20260904 ZJH 适配：整幅图完整落进视图且居中，长边贴边、短边留白（保持像素不变形）
ViewRect fitRect(int nImgW, int nImgH, int nViewW, int nViewH);

// 20260904 ZJH 以图像点 (dAnchorRow, dAnchorCol) 为锚缩放：dFactor < 1 放大（可视矩形变小）。
// 锚点在缩放前后位于矩形内同一相对位置，也就是「鼠标指着的像素不动」。夹在 [1 像素, 8 倍图幅] 之间
ViewRect zoomRect(const ViewRect& part, double dFactor, double dAnchorRow, double dAnchorCol, int nImgW, int nImgH);

// 20260904 ZJH 平移：尺寸不变整体挪；限制到「图像至少一半还在视野里」，免得一甩就丢了图找不回来
ViewRect panRect(const ViewRect& part, double dDeltaRow, double dDeltaCol, int nImgW, int nImgH);

// 20260904 ZJH 控件像素坐标 → 图像坐标：按可视矩形在两个方向各自线性映射（视图被拉伸时两向比例不同）
void widgetToImage(const ViewRect& part, int nViewW, int nViewH, int nX, int nY, double* pRow, double* pCol);

// 20260904 ZJH 语义色 → HALCON 颜色名：算子只说「合格/不合格/参考」，配色归界面（设计 §2.3）
const char* overlayColorName(abi::OverlayColor color);

// 20260904 ZJH ROI 形状写在 ParamSpec::lstEnumText[0]（设计 §2.4）；没写按 rect1 兜底
QString roiShapeOf(const abi::ParamSpec& spec);

// 20260904 ZJH ROI JSON ↔ HALCON drawing object 的参数序列
//   rect1  → row1, col1, row2, col2
//   rect2  → row, col, phi, len1, len2
//   circle → row, col, radius
// 缺键返回 false 并把缺的键名写进 pErr（方案手写坏了要看得见，不能静默补 0）
bool roiToDrawingParams(const QString& strShape, const QVariantMap& roi, QVector<double>* pOut, QString* pErr);
// 20260904 ZJH 反向：参数个数不对返回空表，调用方保留原值
QVariantMap drawingParamsToRoi(const QString& strShape, const QVector<double>& params);

}
```

- [ ] **Step 4: 写 `ViewGeometry.cpp`**

```cpp
#include "ViewGeometry.h"
#include <algorithm>

namespace quartz::ui {
namespace {
// 20260904 ZJH 可视矩形的尺寸上下限：小于 1 像素就只剩噪点且鼠标再也退不出来；大于 8 倍图幅纯属浪费
constexpr double kMinExtent = 1.0;
constexpr double kMaxScale = 8.0;
}

ViewRect fitRect(int nImgW, int nImgH, int nViewW, int nViewH) {
    ViewRect part;
    if (nImgW <= 0 || nImgH <= 0 || nViewW <= 0 || nViewH <= 0) return part;
    const double dImgW = nImgW - 1.0, dImgH = nImgH - 1.0;
    const double dViewAspect = static_cast<double>(nViewW) / static_cast<double>(nViewH);
    const double dImgAspect = (dImgW + 1.0) / (dImgH + 1.0);
    if (dImgAspect > dViewAspect) {
        // 20260904 ZJH 图比视图宽：以宽为准，行方向按视图宽高比补足并居中
        part.dCol1 = 0.0; part.dCol2 = dImgW;
        const double dH = dImgW / dViewAspect;
        const double dCenter = dImgH / 2.0;
        part.dRow1 = dCenter - dH / 2.0; part.dRow2 = dCenter + dH / 2.0;
    } else {
        part.dRow1 = 0.0; part.dRow2 = dImgH;
        const double dW = dImgH * dViewAspect;
        const double dCenter = dImgW / 2.0;
        part.dCol1 = dCenter - dW / 2.0; part.dCol2 = dCenter + dW / 2.0;
    }
    return part;
}

ViewRect zoomRect(const ViewRect& part, double dFactor, double dAnchorRow, double dAnchorCol, int nImgW, int nImgH) {
    const double dH = part.height(), dW = part.width();
    if (dH <= 0.0 || dW <= 0.0 || dFactor <= 0.0) return part;
    double dNewH = dH * dFactor, dNewW = dW * dFactor;
    const double dMaxH = std::max(1.0, nImgH * kMaxScale), dMaxW = std::max(1.0, nImgW * kMaxScale);
    // 20260904 ZJH 两个方向同比例夹紧，避免夹了一边把宽高比弄歪
    const double dClamp = std::min({1.0, dMaxH / dNewH, dMaxW / dNewW});
    dNewH *= dClamp; dNewW *= dClamp;
    const double dGrow = std::max({1.0, kMinExtent / dNewH, kMinExtent / dNewW});
    dNewH *= dGrow; dNewW *= dGrow;
    // 20260904 ZJH 锚点相对位置守恒：新矩形的起点 = 锚点 - 锚点原来的相对位置 × 新尺寸
    const double dFracRow = (dAnchorRow - part.dRow1) / dH;
    const double dFracCol = (dAnchorCol - part.dCol1) / dW;
    ViewRect out;
    out.dRow1 = dAnchorRow - dFracRow * dNewH;
    out.dCol1 = dAnchorCol - dFracCol * dNewW;
    out.dRow2 = out.dRow1 + dNewH;
    out.dCol2 = out.dCol1 + dNewW;
    return out;
}

ViewRect panRect(const ViewRect& part, double dDeltaRow, double dDeltaCol, int nImgW, int nImgH) {
    ViewRect out{part.dRow1 + dDeltaRow, part.dCol1 + dDeltaCol, part.dRow2 + dDeltaRow, part.dCol2 + dDeltaCol};
    // 20260904 ZJH 兜底：可视矩形的中心不许跑到图像外一整幅之远，否则用户会「把图甩丢」再也找不回来
    const double dCenterRow = (out.dRow1 + out.dRow2) / 2.0, dCenterCol = (out.dCol1 + out.dCol2) / 2.0;
    const double dLimRow = nImgH * 1.0, dLimCol = nImgW * 1.0;
    const double dFixRow = std::clamp(dCenterRow, -dLimRow, nImgH + dLimRow) - dCenterRow;
    const double dFixCol = std::clamp(dCenterCol, -dLimCol, nImgW + dLimCol) - dCenterCol;
    out.dRow1 += dFixRow; out.dRow2 += dFixRow;
    out.dCol1 += dFixCol; out.dCol2 += dFixCol;
    return out;
}

void widgetToImage(const ViewRect& part, int nViewW, int nViewH, int nX, int nY, double* pRow, double* pCol) {
    if (pRow) *pRow = nViewH > 0 ? part.dRow1 + part.height() * (static_cast<double>(nY) / static_cast<double>(nViewH)) : part.dRow1;
    if (pCol) *pCol = nViewW > 0 ? part.dCol1 + part.width() * (static_cast<double>(nX) / static_cast<double>(nViewW)) : part.dCol1;
}

const char* overlayColorName(abi::OverlayColor color) {
    switch (color) {
    case abi::OverlayColor::Ok:   return "green";
    case abi::OverlayColor::Ng:   return "red";
    case abi::OverlayColor::Info: return "cyan";
    }
    return "cyan";   // 20260904 ZJH 三个 case 已覆盖全部枚举值，这一行纯粹堵 /W4 C4715
}

QString roiShapeOf(const abi::ParamSpec& spec) {
    return spec.lstEnumText.isEmpty() ? QStringLiteral("rect1") : spec.lstEnumText.first();
}

bool roiToDrawingParams(const QString& strShape, const QVariantMap& roi, QVector<double>* pOut, QString* pErr) {
    static const QVector<QPair<QString, QStringList>> s_vecShapes = {
        {QStringLiteral("rect1"),  {QStringLiteral("r1"), QStringLiteral("c1"), QStringLiteral("r2"), QStringLiteral("c2")}},
        {QStringLiteral("rect2"),  {QStringLiteral("row"), QStringLiteral("col"), QStringLiteral("phi"), QStringLiteral("len1"), QStringLiteral("len2")}},
        {QStringLiteral("circle"), {QStringLiteral("row"), QStringLiteral("col"), QStringLiteral("radius")}},
    };
    for (const auto& [strName, lstKeys] : s_vecShapes) {
        if (strName != strShape) continue;
        QVector<double> vec;
        for (const QString& strKey : lstKeys) {
            if (!roi.contains(strKey)) { if (pErr) *pErr = QStringLiteral("ROI 缺键 %1（形状 %2）").arg(strKey, strShape); return false; }
            vec.push_back(roi.value(strKey).toDouble());
        }
        if (pOut) *pOut = vec;
        return true;
    }
    if (pErr) *pErr = QStringLiteral("未知 ROI 形状：%1").arg(strShape);
    return false;
}

QVariantMap drawingParamsToRoi(const QString& strShape, const QVector<double>& params) {
    QVariantMap out;
    if (strShape == QStringLiteral("rect1") && params.size() >= 4) {
        out.insert(QStringLiteral("r1"), params[0]); out.insert(QStringLiteral("c1"), params[1]);
        out.insert(QStringLiteral("r2"), params[2]); out.insert(QStringLiteral("c2"), params[3]);
    } else if (strShape == QStringLiteral("rect2") && params.size() >= 5) {
        out.insert(QStringLiteral("row"), params[0]); out.insert(QStringLiteral("col"), params[1]);
        out.insert(QStringLiteral("phi"), params[2]); out.insert(QStringLiteral("len1"), params[3]); out.insert(QStringLiteral("len2"), params[4]);
    } else if (strShape == QStringLiteral("circle") && params.size() >= 3) {
        out.insert(QStringLiteral("row"), params[0]); out.insert(QStringLiteral("col"), params[1]); out.insert(QStringLiteral("radius"), params[2]);
    }
    return out;   // 20260904 ZJH 形状不认识或参数不够：空表，调用方保留原值
}

}
```

`src/09界面/CMakeLists.txt` 的源清单里 `运行画面/MainWindow.cpp` 之前加 `运行画面/ViewGeometry.h` 与 `运行画面/ViewGeometry.cpp`。

- [ ] **Step 5: 编译并跑测试**

Run: `cmake --build --preset debug`；`build\Debug\quartz_tests.exe -sf="*TestViewGeometry*"` ×3；全量 ×1
Expected: 零警告；过滤 2/2；全量 `test cases: 120 | 120 passed | 0 failed | 0 skipped`。

- [ ] **Step 6: DEVLOG 与提交**

```
### HH:MM - S1-b Task 1：视图几何与 ROI 换算
- **修改文件**: `src/09界面/运行画面/ViewGeometry.h`, `src/09界面/运行画面/ViewGeometry.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestViewGeometry.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: SetPart 矩形的适配/以鼠标为锚缩放（带上下限）/平移（带兜底）、屏幕到图像坐标、语义色到 HALCON 颜色名、ROI JSON 与 drawing object 参数互转（缺键报错不静默补 0）；两个用例
- **关联功能**: 运行画面（S1 设计 §6.1）
```

```powershell
git add "src/09界面/运行画面/ViewGeometry.h" "src/09界面/运行画面/ViewGeometry.cpp" "src/09界面/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestViewGeometry.cpp DEVLOG.md
git commit -m "feat(ui): 视图几何与 ROI 换算纯函数

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>"
```

---
### Task 2: HalconView — HALCON 窗口承载、叠加、缩放平移冻结、ROI 编辑

**Files:**
- Create: `src/09界面/运行画面/HalconView.h`、`HalconView.cpp`
- Modify: `src/09界面/CMakeLists.txt`
- Test: 无自动化用例（真窗口句柄不可离屏构造）；本任务的闸门是零警告构建 + 全量用例仍绿 + 界面冒烟日志

**Interfaces:**
- Consumes: T1 的 `ViewGeometry`（全部）、`quartz::ui::RecordView`（`07适配层/RecordView.h`）、`abi::OverlayItem/OverlayKind`、`abi::FramePtr`
- Produces: `class HalconView : public QWidget`，接口见 Step 3 的头文件

**HALCON 26.05 用到的调用（写之前先在头文件里核对：`HWindow.h`、`HDrawingObject.h`）**：`HWindow(Hlong row, Hlong col, Hlong width, Hlong height, Hlong fatherWindow, const char* mode, const char* machine)`、`SetWindowExtents`、`SetPart`、`SetColor`、`SetLineWidth`、`SetDraw`、`ClearWindow`、`DispObj`、`DispPolygon`、`DispCircle`、`DispRectangle1`、`SetTposition` + `WriteString`、`FlushBuffer`、`SetWindowParam("flush","false")`、`AttachDrawingObjectToWindow`、`DetachDrawingObjectFromWindow`、`HDrawingObject::CreateDrawingObjectRectangle1/Rectangle2/Circle`、`GetDrawingObjectParams`。签名与本计划不符时按头文件改并在报告写明。

- [ ] **Step 1: 写 `HalconView.h`**

```cpp
#pragma once
#include "RecordView.h"
#include "ViewGeometry.h"
#include <QPoint>
#include <QString>
#include <QVariantMap>
#include <QWidget>
#include <memory>
#include <HalconCpp.h>

namespace quartz::ui {

// 20260904 ZJH 运行画面的图像视图（设计 §6.1，用户决策 6）：一个原生子窗口，直接把 HALCON 的 HWindow 画在上面，
// 不转 QImage。为什么用原生窗口：HWindow 要一个 HWND 当父窗口，Qt 的合成绘制拿不到；代价是它不参与 Qt 的绘制栈，
// 所以浮在它上面的按钮必须是独立的顶层无边框部件（见 MainWindow），不能是它的子部件。
// 线程：只在主线程用。帧的所有权在 RecordView 里，本类只借出去画，不持有到下一帧之后。
class HalconView : public QWidget {
    Q_OBJECT
public:
    explicit HalconView(QWidget* pParent = nullptr);
    ~HalconView() override;

    // 20260904 ZJH 节流器每 100 ms 给一条：冻结时只更新叠加与内部状态、不换底图；view.pFrame 可能为空（桥的在途上限）
    void showRecord(const RecordView& view);
    void setNodeFilter(const QString& strNode);   // 空串 = 显示全部节点的图元
    void setFrozen(bool bFrozen);
    bool frozen() const { return m_bFrozen; }
    abi::FramePtr currentFrame() const { return m_pFrame; }   // 训练用：把当前这张写成参考图
    void fitToWindow();

    // 20260904 ZJH ROI 编辑：非阻塞。挂一个 HALCON drawing object 到窗口上，用户拖手柄，确定时取参数发信号
    void beginRoiEdit(const QString& strShape, const QVariantMap& roiInit);
    void endRoiEdit(bool bAccept);
    bool roiEditing() const { return m_bRoiEditing; }

signals:
    void roiEdited(const QVariantMap& roi);   // 20260904 ZJH 确定：携带按形状约定组好的 JSON（设计 §2.4）
    void roiEditCancelled();
    void viewClicked();                        // 20260904 ZJH 点空白处：MainWindow 用它收起属性抽屉

protected:
    // 20260904 ZJH 原生窗口：Qt 不替它画，这两个属性让它拿到自己的 HWND；paintEvent 不做事，重绘走 HALCON
    QPaintEngine* paintEngine() const override { return nullptr; }
    void showEvent(QShowEvent* pEvent) override;
    void resizeEvent(QResizeEvent* pEvent) override;
    void wheelEvent(QWheelEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseMoveEvent(QMouseEvent* pEvent) override;
    void mouseReleaseEvent(QMouseEvent* pEvent) override;
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;

private:
    void ensureWindow();     // 20260904 ZJH 第一次 show 时建 HWindow（此前 winId() 还没有真句柄）
    void redraw();           // 底图 + 叠加 + flush，一次性画完防闪
    void drawOverlays();
    void applyPart();

    std::unique_ptr<HalconCpp::HWindow>        m_pWindow;
    std::unique_ptr<HalconCpp::HDrawingObject> m_pDrawing;
    abi::FramePtr                              m_pFrame;
    std::shared_ptr<const vision::DisplayPack> m_pDisplay;
    ViewRect                                   m_part;
    QString                                    m_strNodeFilter;
    QString                                    m_strRoiShape;
    QPoint                                     m_ptDragFrom;
    int                                        m_nImgW = 0, m_nImgH = 0;
    bool                                       m_bFrozen = false;
    bool                                       m_bDragging = false;
    bool                                       m_bRoiEditing = false;
    bool                                       m_bPartValid = false;
};

}
```

- [ ] **Step 2: 写 `HalconView.cpp`**

要点（逐条实现，注释写明为什么）：

1. 构造：`setAttribute(Qt::WA_PaintOnScreen); setAttribute(Qt::WA_NativeWindow); setAttribute(Qt::WA_OpaquePaintEvent); setMouseTracking(true); setMinimumSize(320, 240);` 背景设黑。
2. `ensureWindow()`：`m_pWindow` 已有就返回；否则 `m_pWindow = std::make_unique<HWindow>(0, 0, width(), height(), static_cast<Hlong>(winId()), "visible", "")`，随后 `SetWindowParam("flush", "false")`（双缓冲，防闪）、`SetDraw("margin")`、`SetLineWidth(2)`。整段包 try/catch，失败时 `m_pWindow.reset()` 并在控件上留一句「HALCON 窗口创建失败」（用 `QWidget::setToolTip` 记原因，日志由 MainWindow 记——本类在 quartz_ui 里可以用 `QZ_LOGE`，因为它不是插件）。
3. `showEvent` → `ensureWindow()`；`resizeEvent` → 有窗口就 `SetWindowExtents(0, 0, width(), height())`，然后若 `m_bPartValid` 重设 `SetPart` 并 `redraw()`，否则 `fitToWindow()`。
4. `showRecord(view)`：先存 `m_pDisplay = view.pDisplay`；若 `!m_bFrozen && view.pFrame` 则 `m_pFrame = view.pFrame`，并在图幅变化（`Width()/Height()` 与 `m_nImgW/H` 不同）时 `fitToWindow()`；然后 `redraw()`。**冻结时不换 `m_pFrame`，但叠加照旧更新**——现场要能冻住一张图慢慢看，同时看新一轮的判定。`view.pFrame` 为空（在途上限）时不换图不报错。
5. `redraw()`：没有窗口或没有帧就 `ClearWindow()` 后 `FlushBuffer()` 返回；否则 `applyPart()` → `DispObj(m_pFrame->hoImage)` → `drawOverlays()` → `FlushBuffer()`。全程 try/catch，异常只记一条 Warn 不抛。
6. `drawOverlays()`：遍历 `m_pDisplay->overlays`，`m_strNodeFilter` 非空时只画 `strNode` 相符的；按 `kind`：
   - `Polyline`：`HTuple` 收行列后 `DispPolygon`（点数 < 2 跳过）
   - `Circle`：`DispCircle(dRow, dCol, dRadius)`
   - `Rect`：四个角连成闭合折线用 `DispPolygon`（比 `DispRectangle1` 通用，旋转矩形也画得出）
   - `Text`：`SetTposition(row, col)` + `WriteString(text)`
   每项先 `SetColor(overlayColorName(item.color))`。
7. `applyPart()`：`m_bPartValid` 为假时 `fitToWindow()`；否则 `SetPart(round(m_part.dRow1), round(m_part.dCol1), round(m_part.dRow2), round(m_part.dCol2))`（`SetPart` 收 `Hlong`）。
8. `fitToWindow()`：`m_part = fitRect(m_nImgW, m_nImgH, width(), height()); m_bPartValid = true;` 再 `redraw()`。图幅为 0 时不做事。
9. `wheelEvent`：`ensureWindow` 已有窗口且有帧才处理；`widgetToImage` 取锚点 → `zoomRect(m_part, angleDelta().y() > 0 ? 0.8 : 1.25, ...)` → `redraw()`；`accept()`。
10. `mousePressEvent`：左键且不在 ROI 编辑中 → 记 `m_ptDragFrom`、`m_bDragging = true`；ROI 编辑中不拦截（交给 drawing object）。`mouseMoveEvent`：拖拽时按控件位移换算成图像位移（用 `m_part.height()/height()` 比例）调 `panRect` 并 `redraw()`。`mouseReleaseEvent`：结束拖拽；若位移小于 3 像素视为点击，发 `viewClicked()`。`mouseDoubleClickEvent`：`fitToWindow()`。
11. `beginRoiEdit(strShape, roiInit)`：已有 `m_pDrawing` 先 `endRoiEdit(false)`；`roiToDrawingParams` 失败就发 `roiEditCancelled()` 返回；按形状 `HDrawingObject::CreateDrawingObjectRectangle1/Rectangle2/Circle(params…)`；`m_pWindow->AttachDrawingObjectToWindow(*m_pDrawing)`；`m_bRoiEditing = true; m_strRoiShape = strShape;`。
12. `endRoiEdit(bAccept)`：有 drawing object 时，接受则 `GetDrawingObjectParams` 取回参数（按形状取对应的键名 tuple，例如 rect1 取 `"row1","column1","row2","column2"`——**以头文件/文档为准**，用 `HTuple` 名字列表一次取回）→ `drawingParamsToRoi` → `emit roiEdited(roi)`；否则 `emit roiEditCancelled()`；随后 `DetachDrawingObjectFromWindow` 并 `m_pDrawing.reset()`，`m_bRoiEditing = false`，`redraw()`。
13. 析构：先 `m_pDrawing.reset()`（若还挂着先 detach），再 `m_pWindow.reset()`。**顺序有意义**：窗口先死会让 detach 失败并抛。

`src/09界面/CMakeLists.txt` 加 `运行画面/HalconView.h`、`运行画面/HalconView.cpp`。

- [ ] **Step 3: 编译与冒烟**

Run: `cmake --build --preset debug`；全量用例 ×1（应仍是 120，本任务不加用例）；然后 Global Constraints 里的界面冒烟脚本。
Expected: 零警告；`test cases: 120 | 120 passed | 0 failed | 0 skipped`；冒烟日志里有工位 started/stopped 与底座停机、无 Fatal。
说明：本任务的 `HalconView` 还没被 `MainWindow` 用上（T6 才装），冒烟只验证「加了这个类之后程序照常起停」。在报告里写明这一点。

- [ ] **Step 4: DEVLOG 与提交**

```
### HH:MM - S1-b Task 2：HALCON 图像视图
- **修改文件**: `src/09界面/运行画面/HalconView.h`, `src/09界面/运行画面/HalconView.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 原生子窗口承载 HWindow（双缓冲防闪）、显示帧与按节点过滤的叠加图元、以鼠标为锚缩放/拖拽平移/双击适配、冻结只停换图不停叠加、drawing object 非阻塞画 ROI 并按形状约定回传 JSON
- **关联功能**: 运行画面（S1 设计 §6.1）
```

```powershell
git add "src/09界面/运行画面/HalconView.h" "src/09界面/运行画面/HalconView.cpp" "src/09界面/CMakeLists.txt" DEVLOG.md
git commit -m "feat(ui): HalconView 承载 HALCON 窗口与 ROI 编辑

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>"
```

---

### Task 3: PropertyModel — 参数行模型与提交通路

**Files:**
- Create: `src/09界面/运行画面/PropertyModel.h`、`PropertyModel.cpp`
- Modify: `src/09界面/CMakeLists.txt`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestPropertyModel.cpp`

**Interfaces:**
- Consumes: `vision::Solution`（`station()`、`setParam`）、`vision::ToolRegistry::paramSpecs`、`abi::ParamSpec/ParamSet`、T1 的 `roiShapeOf`
- Produces: `PropertyRow`、`class PropertyModel`（见 Global Constraints 的接口约定）

- [ ] **Step 1: 写失败的测试**

新建 `src/tests/TestPropertyModel.cpp`：

```cpp
// 20260904 ZJH 属性表模型：参数规格 → 行（层/分组/编辑器类型/当前值），依赖键控制可见性，提交走 Solution::setParam 并回显修正
#include <doctest/doctest.h>
#include "PropertyModel.h"
#include "PluginHost.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QVariantMap>
using namespace quartz::ui;
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
ToolRegistry& toolRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
// 20260904 ZJH 一个带形状匹配节点的方案：它的参数覆盖了 Roi/Button/Enum/Double/Int/Text 六种类型与三个层
Solution shapeSolution() {
    Solution s = Solution::makeDefault();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    FlowNode node;
    node.strName = QStringLiteral("形状匹配");
    node.strType = QStringLiteral("ShapeMatch");
    pDef->flow.nodes.push_back(node);
    return s;
}
}
TEST_CASE("PropertyModel: 行按层与分组产出，类型与范围齐全，Roi 带形状") {
    Solution s = shapeSolution();
    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    const QVector<PropertyRow> rows = model.rows();
    REQUIRE(rows.size() == 15);   // 形状匹配：现场 6 + 专家 8 + 判定 1
    int nField = 0, nExpert = 0, nJudge = 0;
    bool bFoundRoi = false, bFoundButton = false, bFoundEnum = false;
    for (const PropertyRow& r : rows) {
        CHECK_FALSE(r.strGroup.isEmpty());
        CHECK_FALSE(r.strLabel.isEmpty());
        if (r.tier == ParamTier::Field) ++nField; else if (r.tier == ParamTier::Expert) ++nExpert; else if (r.tier == ParamTier::Judge) ++nJudge;
        if (r.strKey == QStringLiteral("modelRoi")) { bFoundRoi = true; CHECK(r.type == ParamType::Roi); CHECK(r.strRoiShape == QStringLiteral("rect1")); CHECK(r.varValue.toMap().contains(QStringLiteral("r1"))); }
        if (r.strKey == QStringLiteral("train")) { bFoundButton = true; CHECK(r.type == ParamType::Button); }
        if (r.strKey == QStringLiteral("subpixel")) { bFoundEnum = true; CHECK(r.lstEnumText.size() == r.lstEnumValue.size()); CHECK(r.lstEnumText.size() >= 3); }
        if (r.strKey == QStringLiteral("minScore")) { CHECK(r.type == ParamType::Double); CHECK(r.varMin.toDouble() == doctest::Approx(0.1)); CHECK(r.varMax.toDouble() == doctest::Approx(1.0)); }
    }
    CHECK(nField == 6);
    CHECK(nExpert == 8);
    CHECK(nJudge == 1);
    CHECK(bFoundRoi);
    CHECK(bFoundButton);
    CHECK(bFoundEnum);
    // 20260904 ZJH 未知节点/未知工位：空表，不崩
    PropertyModel empty;
    empty.setNode(s, toolRegistry(), QStringLiteral("没有这个工位"), QStringLiteral("x"));
    CHECK(empty.rows().isEmpty());
    empty.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("没有这个节点"));
    CHECK(empty.rows().isEmpty());
}
TEST_CASE("PropertyModel: 提交走 Solution::setParam，钳制回显、拒绝不改值、置脏") {
    Solution s = shapeSolution();
    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    CHECK_FALSE(s.isDirty());
    QString strErr;
    QStringList lstFixes;
    // 20260904 ZJH 越上界：validate 钳到 1.0 并回显，模型里的值跟着变成钳后的
    REQUIRE(model.commit(s, toolRegistry(), QStringLiteral("minScore"), 5.0, &strErr, &lstFixes));
    CHECK_FALSE(lstFixes.isEmpty());
    CHECK(model.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(1.0));
    CHECK(s.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(1.0));
    CHECK(s.isDirty());
    // 20260904 ZJH 未知键：拒绝且不动方案
    s.clearDirty();
    CHECK_FALSE(model.commit(s, toolRegistry(), QStringLiteral("nope"), 1.0, &strErr, &lstFixes));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(s.isDirty());
    // 20260904 ZJH Roi 提交：整个 QVariantMap 原样进方案
    const QVariantMap roi{{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 4.0}};
    REQUIRE(model.commit(s, toolRegistry(), QStringLiteral("modelRoi"), roi, &strErr, &lstFixes));
    CHECK(model.value(QStringLiteral("modelRoi")).toMap().value(QStringLiteral("c2")).toDouble() == doctest::Approx(4.0));
    // 20260904 ZJH 依赖键可见性：没有 strDependKey 的行永远可见；有的按当前值判断
    for (const PropertyRow& r : model.rows()) if (r.strKey == QStringLiteral("minScore")) CHECK(model.isVisible(r));
    PropertyRow fake;
    fake.strKey = QStringLiteral("fake");
    fake.strDependKey = QStringLiteral("subpixel");
    fake.lstShowWhen = {QStringLiteral("least_squares")};
    CHECK(model.isVisible(fake));                                  // 当前值就是 least_squares
    fake.lstShowWhen = {QStringLiteral("none")};
    CHECK_FALSE(model.isVisible(fake));
    fake.strDependKey = QStringLiteral("不存在的键");
    CHECK(model.isVisible(fake));                                  // 20260904 ZJH 依赖键不存在时显示，别把参数藏没了
}
```

`src/tests/CMakeLists.txt` 加 `TestPropertyModel.cpp`。

- [ ] **Step 2: 跑测试确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 找不到 `PropertyModel.h`。

- [ ] **Step 3: 写 `PropertyModel.h`**

```cpp
#pragma once
#include "ParamSpec.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QString>
#include <QVariant>
#include <QVector>

namespace quartz::ui {

// 20260904 ZJH 属性表的一行：算子的静态规格 + 这个节点当前的值。界面照它渲染，不写死任何算子的对话框（设计 §6.1）
struct PropertyRow {
    QString          strKey, strLabel, strGroup, strTip, strSuffix;
    abi::ParamTier   tier = abi::ParamTier::Field;
    abi::ParamType   type = abi::ParamType::Double;
    QVariant         varValue, varMin, varMax, varDefault;
    int              nDecimals = 2;
    QStringList      lstEnumText;
    QVariantList     lstEnumValue;
    QString          strDependKey;
    QVariantList     lstShowWhen;
    bool             bOddOnly = false;
    QString          strRoiShape;   // 20260904 ZJH 仅 Roi 类型有效：rect1 / rect2 / circle
};

// 20260904 ZJH 属性表模型（不含任何 QWidget，方便离屏测）：一个节点的行集合、可见性规则、提交通路。
// 提交只走 Solution::setParam——校验修正回显、置脏、发 paramChanged 都在那里，装配器再转给工位（设计 §6.2）
class PropertyModel {
public:
    void setNode(const vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode);
    QVector<PropertyRow> rows() const { return m_vecRows; }
    QString station() const { return m_strStation; }
    QString node() const { return m_strNode; }
    QVariant value(const QString& strKey) const;
    // 20260904 ZJH 依赖键控制显示：没写依赖键就一直显示；依赖键不在本节点里也显示（宁可多显示，别把参数藏没了）
    bool isVisible(const PropertyRow& row) const;
    // 20260904 ZJH 提交：成功时把钳制后的值回写进本模型（界面据此刷新编辑器），失败时模型与方案都不动
    bool commit(vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections);

private:
    void reload(const vision::Solution& solution, const vision::ToolRegistry& registry);
    QString              m_strStation, m_strNode;
    QVector<PropertyRow> m_vecRows;
};

}
```

- [ ] **Step 4: 写 `PropertyModel.cpp`**

```cpp
#include "PropertyModel.h"
#include "ViewGeometry.h"

namespace quartz::ui {

void PropertyModel::setNode(const vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode) {
    m_strStation = strStation;
    m_strNode = strNode;
    reload(solution, registry);
}

void PropertyModel::reload(const vision::Solution& solution, const vision::ToolRegistry& registry) {
    m_vecRows.clear();
    const vision::StationDef* pStation = solution.station(m_strStation);
    if (!pStation) return;
    const vision::FlowNode* pNode = pStation->flow.node(m_strNode);
    if (!pNode) return;
    // 20260904 ZJH 值取「节点里存的」，缺键退回规格的缺省：方案文件只写改过的键是允许的（未知键保留、缺键用缺省）
    for (const abi::ParamSpec& spec : registry.paramSpecs(pNode->strType)) {
        PropertyRow row;
        row.strKey = spec.strKey; row.strLabel = spec.strLabel; row.strGroup = spec.strGroup; row.strTip = spec.strTip; row.strSuffix = spec.strSuffix;
        row.tier = spec.tier; row.type = spec.type;
        row.varMin = spec.varMin; row.varMax = spec.varMax; row.varDefault = spec.varDefault;
        row.nDecimals = spec.nDecimals; row.lstEnumText = spec.lstEnumText; row.lstEnumValue = spec.lstEnumValue;
        row.strDependKey = spec.strDependKey; row.lstShowWhen = spec.lstShowWhen; row.bOddOnly = spec.bOddOnly;
        row.varValue = pNode->params.contains(spec.strKey) ? pNode->params.value(spec.strKey) : spec.varDefault;
        if (spec.type == abi::ParamType::Roi) row.strRoiShape = roiShapeOf(spec);
        m_vecRows.push_back(row);
    }
}

QVariant PropertyModel::value(const QString& strKey) const {
    for (const PropertyRow& r : m_vecRows) if (r.strKey == strKey) return r.varValue;
    return QVariant();
}

bool PropertyModel::isVisible(const PropertyRow& row) const {
    if (row.strDependKey.isEmpty()) return true;
    bool bDependExists = false;
    QVariant varDepend;
    for (const PropertyRow& r : m_vecRows) if (r.strKey == row.strDependKey) { bDependExists = true; varDepend = r.varValue; break; }
    if (!bDependExists) return true;   // 20260904 ZJH 依赖键不在本节点：显示，别把参数藏没了
    if (row.lstShowWhen.isEmpty()) return true;
    for (const QVariant& v : row.lstShowWhen) if (v == varDepend) return true;
    return false;
}

bool PropertyModel::commit(vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections) {
    if (pCorrections) pCorrections->clear();
    // 20260904 ZJH 唯一通路（设计 §6.2）：校验、修正、置脏、通知工位全在 Solution::setParam 里，界面不自己算
    if (!solution.setParam(m_strStation, m_strNode, strKey, value, registry, pErr, pCorrections)) return false;
    // 20260904 ZJH 回读方案里落下的值而不是把入参写回去：钳制/偶数加一之后的值以方案为准，编辑器要显示真正生效的那个
    if (const vision::StationDef* pStation = solution.station(m_strStation)) {
        if (const vision::FlowNode* pNode = pStation->flow.node(m_strNode)) {
            for (PropertyRow& r : m_vecRows) if (r.strKey == strKey && pNode->params.contains(strKey)) r.varValue = pNode->params.value(strKey);
        }
    }
    return true;
}

}
```

`src/09界面/CMakeLists.txt` 加两个文件。

- [ ] **Step 5: 编译并跑测试**

Run: `cmake --build --preset debug`；`-sf="*TestPropertyModel*"` ×3；全量 ×1
Expected: 零警告；过滤 2/2；全量 `test cases: 122 | 122 passed | 0 failed | 0 skipped`。

- [ ] **Step 6: DEVLOG 与提交**

```
### HH:MM - S1-b Task 3：属性表模型
- **修改文件**: `src/09界面/运行画面/PropertyModel.h`, `src/09界面/运行画面/PropertyModel.cpp`, `src/09界面/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestPropertyModel.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 参数规格 + 节点当前值 → 行模型（层/分组/编辑器类型/范围/枚举/Roi 形状），依赖键可见性（依赖键不存在时显示），提交唯一走 Solution::setParam 并回读生效值；两个用例
- **关联功能**: 运行画面（S1 设计 §6.1、§6.2）
```

```powershell
git add "src/09界面/运行画面/PropertyModel.h" "src/09界面/运行画面/PropertyModel.cpp" "src/09界面/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestPropertyModel.cpp DEVLOG.md
git commit -m "feat(ui): 属性表模型与提交通路

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>"
```

---
### Task 4: PropertyDrawer — 右侧悬浮抽屉与各类型编辑器

**Files:**
- Create: `src/09界面/运行画面/PropertyDrawer.h`、`PropertyDrawer.cpp`
- Modify: `src/09界面/CMakeLists.txt`
- Test: 无自动化用例（QWidget 外壳，逻辑已由 T3 覆盖）；闸门是零警告构建 + 全量仍绿 + 界面冒烟

**Interfaces:**
- Consumes: T3 的 `PropertyModel`/`PropertyRow`、`vision::Solution&`、`vision::ToolRegistry&`
- Produces: `class PropertyDrawer : public QWidget`（接口见 Global Constraints）

- [ ] **Step 1: 写 `PropertyDrawer.h`**

```cpp
#pragma once
#include "PropertyModel.h"
#include <QMap>
#include <QString>
#include <QVariantMap>
#include <QWidget>

class QTreeWidget;
class QTreeWidgetItem;
class QLabel;

namespace quartz::ui {

// 20260904 ZJH 属性抽屉（设计 §6.1 的 B2 布局）：右侧悬浮，盖在图像上，点图像空白处收起。
// 只认 PropertyModel 的行，不认识任何具体算子；编辑完成（回车/失焦/选中变化）才提交，提交结果回显钳制后的值。
// 生命周期：持 Solution& 与 ToolRegistry& 的引用，两者都活得比窗口久（main.cpp 的声明顺序保证）
class PropertyDrawer : public QWidget {
    Q_OBJECT
public:
    PropertyDrawer(vision::Solution& solution, const vision::ToolRegistry& registry, QWidget* pParent = nullptr);
    void showNode(const QString& strStation, const QString& strNode);   // 空节点名 = 清空
    void refresh();                                                      // 重新读方案里的值（训练后、外部改参后）
    QString station() const { return m_model.station(); }
    QString node() const { return m_model.node(); }

signals:
    // 20260904 ZJH 用户点了 Roi 行的「在图上编辑」：MainWindow 转给 HalconView 挂 drawing object
    void roiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi);
    // 20260904 ZJH 用户点了 Button 类型参数（形状匹配的「训练」）：MainWindow 执行训练链
    void buttonPressed(const QString& strKey);
    // 20260904 ZJH 一个键提交成功：MainWindow 用它更新状态栏的脏标记
    void paramCommitted(const QString& strKey);

public slots:
    // 20260904 ZJH ROI 编辑确定后由 MainWindow 调回来：把新 ROI 提交进方案（与手改数值同一条通路）
    void applyRoi(const QString& strKey, const QVariantMap& roi);

private:
    void rebuild();                                    // 按行模型重建整棵树
    QWidget* makeEditor(const PropertyRow& row);       // 按 ParamType 造编辑器
    void commitFromEditor(const QString& strKey, const QVariant& value);
    void showCorrections(const QStringList& lstFixes, const QString& strErr);

    vision::Solution&            m_solution;
    const vision::ToolRegistry&  m_registry;
    PropertyModel                m_model;
    QTreeWidget*                 m_pTree = nullptr;
    QLabel*                      m_pHint = nullptr;     // 20260904 ZJH 底部提示条：显示修正回显或拒绝原因
    QMap<QString, QWidget*>      m_mapEditors;          // 键 → 编辑器，refresh 时按值回写
};

}
```

- [ ] **Step 2: 写 `PropertyDrawer.cpp`**

要点：

1. 构造：竖直布局 = 标题 `QLabel`（「<工位> / <节点>」）+ `QTreeWidget`（两列：参数、值；`setHeaderLabels`；`setColumnWidth(0, 150)`；`setAlternatingRowColors(true)`）+ `m_pHint`（自动换行，默认空）。`setAutoFillBackground(true)` 并设一个不透明背景色（它悬浮在 HALCON 原生窗口旁边，必须自己画底）。宽度 `setFixedWidth(360)`。
2. `showNode`：`m_model.setNode(m_solution, m_registry, strStation, strNode)` → `rebuild()`。节点名空时清树、标题写「未选中节点」。
3. `rebuild()`：清 `m_mapEditors` 与树；按「层 → 分组」两级建顶层项：层的顺序固定为 现场 / 判定 / 专家 / 显示（`ParamTier` 的枚举顺序不是这个，要显式排），只有「现场」层默认 `setExpanded(true)`（设计 §6.1）；每层下按 `strGroup` 分子项；每个可见行（`m_model.isVisible(row)` 为真）建一个叶子项，第 0 列写 `strLabel`（`setToolTip(strTip)`），第 1 列 `setItemWidget` 挂编辑器。层或分组下没有可见行时不建该节点。
4. `makeEditor(row)` 按类型：
   - `Bool` → `QCheckBox`，`toggled` → `commitFromEditor`
   - `Int` → `QSpinBox`（`setRange(varMin.toInt(), varMax.toInt())`、`setSuffix(strSuffix)`、`bOddOnly` 时 `setSingleStep(2)`）；`editingFinished` 提交
   - `Double` → `QDoubleSpinBox`（`setDecimals(nDecimals)`、范围、后缀）；`editingFinished` 提交
   - `Text` → `QLineEdit`；`editingFinished` 提交
   - `Enum` → `QComboBox`，`addItem(lstEnumText[i], lstEnumValue[i])`，按当前值选中；`currentIndexChanged` 提交 `currentData()`
   - `Button` → `QPushButton(strLabel)`；`clicked` → `emit buttonPressed(strKey)`（不提交任何值）
   - `Roi` → 一个 `QWidget` 里横排：`QLabel` 显示数值摘要（如 `r1,c1,r2,c2 = 10,20,110,220`，按形状拼）+ `QPushButton(「在图上编辑」)`，点击 `emit roiEditRequested(strKey, row.strRoiShape, varValue.toMap())`
   每个编辑器 `setProperty("qzKey", strKey)` 便于回写，并存进 `m_mapEditors`。范围为空 `QVariant` 时给合理兜底（Int：`INT_MIN/INT_MAX`；Double：`-1e9/1e9`），否则 `QSpinBox` 会把值卡在 0..99。
5. `commitFromEditor(key, value)`：`QString strErr; QStringList lstFixes;` 调 `m_model.commit(...)`；成功 → `showCorrections(lstFixes, {})`、把模型里的生效值回写进编辑器（**先阻塞信号**，避免回写又触发一次提交）、`emit paramCommitted(key)`、若该键被别的行依赖则 `rebuild()`（依赖键变化会改变可见性）；失败 → `showCorrections({}, strErr)` 并把编辑器复原成 `m_model.value(key)`。
6. `applyRoi(key, roi)`：等价于 `commitFromEditor(key, roi)`，成功后刷新那一行的摘要文字。
7. `refresh()`：`m_model.setNode(m_solution, m_registry, m_model.station(), m_model.node())` 后 `rebuild()`。
8. `showCorrections`：有修正就用醒目色显示「已修正：<逐条>」；有错误显示「拒绝：<原因>」；都没有就清空。

`src/09界面/CMakeLists.txt` 加两个文件。

- [ ] **Step 3: 编译与冒烟**

Run: `cmake --build --preset debug`；全量 ×1（仍 122）；界面冒烟脚本
Expected: 零警告；`test cases: 122 | 122 passed | 0 failed | 0 skipped`；冒烟日志正常（抽屉本任务还没装进窗口，T6 才装，报告写明）。

- [ ] **Step 4: DEVLOG 与提交**

```
### HH:MM - S1-b Task 4：属性抽屉
- **修改文件**: `src/09界面/运行画面/PropertyDrawer.h`, `src/09界面/运行画面/PropertyDrawer.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 右侧悬浮抽屉：按「层›分组」建树、只展开现场层、六种 ParamType 各自的编辑器（含 Roi 摘要 + 在图上编辑、Button 发信号）、编辑完成才提交、修正回显与拒绝原因、依赖键变化重建
- **关联功能**: 运行画面（S1 设计 §6.1、§6.2）
```

```powershell
git add "src/09界面/运行画面/PropertyDrawer.h" "src/09界面/运行画面/PropertyDrawer.cpp" "src/09界面/CMakeLists.txt" DEVLOG.md
git commit -m "feat(ui): 属性抽屉与各类型编辑器

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>"
```

---

### Task 5: RailBar 与 CheckItemPanel

**Files:**
- Create: `src/09界面/运行画面/RailBar.h`、`RailBar.cpp`、`CheckItemPanel.h`、`CheckItemPanel.cpp`
- Modify: `src/09界面/CMakeLists.txt`
- Test: 无自动化用例（纯外壳）；闸门同 T4

**Interfaces:**
- Consumes: `vision::NodeBrief`（`DisplayPack.h`，含 `bOk`）、`ui::StationCounters`、`abi::CheckItem`、`abi::ToolStatus`
- Produces: `class RailBar`、`class CheckItemPanel`（接口见 Global Constraints）

- [ ] **Step 1: 写 `RailBar.h/.cpp`**

```cpp
#pragma once
#include "DisplayPack.h"
#include "RecordView.h"
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QListWidget;
class QListWidgetItem;

namespace quartz::ui {

// 20260904 ZJH 左侧窄栏（设计 §6.1 的 B2）：上段每个工位一个圆点，下段是当前工位的节点圆点。
// 颜色：灰=未跑 / 绿=通过 / 红=不通过或 Failed / 黄=超时或中止。节点用 NodeBrief::bOk 而不是只看 status——
// 「跑通了但判 NG」的 status 也是 Ok，只有 bOk 能区分（终审 I3 就是为这个加的字段）
class RailBar : public QWidget {
    Q_OBJECT
public:
    explicit RailBar(QWidget* pParent = nullptr);
    void setStations(const QStringList& lstStations);
    void setStationState(const QString& strStation, const StationCounters& counters, bool bLastOk);
    void setNodes(const QString& strStation, const QVector<vision::NodeBrief>& vecNodes);
    QString currentStation() const { return m_strStation; }
    QString currentNode() const { return m_strNode; }

signals:
    void stationSelected(const QString& strStation);                          // 20260904 ZJH 点工位：叠加显示全部节点
    void nodeSelected(const QString& strStation, const QString& strNode);     // 20260904 ZJH 点节点：属性抽屉换节点、叠加只显示它

private:
    QListWidget* m_pStations = nullptr;
    QListWidget* m_pNodes = nullptr;
    QString      m_strStation, m_strNode;
};

}
```

实现要点：
- 竖直布局：`QLabel("工位")` + `m_pStations` + `QLabel("节点")` + `m_pNodes`，`setFixedWidth(150)`。用 `QListWidget` 而不是自绘：一行「● 名字」，圆点用彩色 `QIcon`（`QPixmap` 画实心圆）或直接在文本前放「●」并 `setForeground` 着色——**取后者**，简单且省一次绘制。
- `setStations`：清空重建，第一项自动选中并发 `stationSelected`。
- `setStationState`：按 `counters` 与 `bLastOk` 着色（`nRuns==0` 灰；`nTimeouts` 或 `nAborted` 增长且是最近一条 → 黄；`bLastOk` 真 → 绿；否则红），并在文本后追加「N/M」（通过/运行）。
- `setNodes`：只在 `strStation == m_strStation` 时更新，按 `NodeBrief` 着色（`status != Ok` 且是 Timeout → 黄；`status != Ok` → 红；`bOk` 真 → 绿；否则红），文本「● 节点名 12.3 ms」。保持当前选中项（按名字找回来），找不到就清空选中并发 `nodeSelected(station, "")`。
- 选中变化 → 发对应信号；工位切换时清空节点列表并发 `stationSelected`。

- [ ] **Step 2: 写 `CheckItemPanel.h/.cpp`**

```cpp
#pragma once
#include "CheckItem.h"
#include <QString>
#include <QVector>
#include <QWidget>

class QTableWidget;

namespace quartz::ui {

// 20260904 ZJH 底部检查项表（设计 §6.1）：名称 / 来源 / 实测 / 下限 / 上限 / 单位 / 结果；不合格行整行标红。
// 数据来自显示包，每 100 ms 随节流器刷新一次；按选中节点过滤（空 = 全部）
class CheckItemPanel : public QWidget {
    Q_OBJECT
public:
    explicit CheckItemPanel(QWidget* pParent = nullptr);
    void setItems(const QVector<abi::CheckItem>& vecItems);
    void setNodeFilter(const QString& strNode);

private:
    void rebuild();
    QTableWidget*             m_pTable = nullptr;
    QVector<abi::CheckItem>   m_vecItems;
    QString                   m_strNodeFilter;
};

}
```

实现要点：
- `QTableWidget` 7 列，`setEditTriggers(NoEditTriggers)`，最后一列拉伸，`verticalHeader()->setVisible(false)`。
- `rebuild()`：按过滤器筛 `m_vecItems`，逐行填；实测值按 `unlimited()` 决定下限/上限显示为「—」还是数字；数值用 `QString::number(d, 'f', 3)`；`NaN` 显示「—」并整行标红；结果列写「合格 / 不合格」。不合格行 `setBackground(QColor(255, 220, 220))`。
- 行数变化时才 `setRowCount`，否则只改文本（每 100 ms 刷一次，别每次重建整表）。

`src/09界面/CMakeLists.txt` 加四个文件。

- [ ] **Step 3: 编译与冒烟**

Run: `cmake --build --preset debug`；全量 ×1（仍 122）；界面冒烟脚本
Expected: 零警告；122/122；冒烟正常。

- [ ] **Step 4: DEVLOG 与提交**

```
### HH:MM - S1-b Task 5：工位节点栏与检查项面板
- **修改文件**: `src/09界面/运行画面/RailBar.h`, `src/09界面/运行画面/RailBar.cpp`, `src/09界面/运行画面/CheckItemPanel.h`, `src/09界面/运行画面/CheckItemPanel.cpp`, `src/09界面/CMakeLists.txt`
- **修改类型**: 新增 / 修改
- **修改内容**: 左侧窄栏（工位/节点两段圆点，颜色取 bOk 而非只看 status，选中发信号）；底部检查项表（七列、限值不限显示破折号、不合格整行标红、按节点过滤、行数不变时只改文本）
- **关联功能**: 运行画面（S1 设计 §6.1）
```

```powershell
git add "src/09界面/运行画面/RailBar.h" "src/09界面/运行画面/RailBar.cpp" "src/09界面/运行画面/CheckItemPanel.h" "src/09界面/运行画面/CheckItemPanel.cpp" "src/09界面/CMakeLists.txt" DEVLOG.md
git commit -m "feat(ui): 工位节点窄栏与检查项面板

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>"
```

---
### Task 6: MainWindow 装配、选中联动、训练链、关窗自动存

**Files:**
- Modify: `src/09界面/运行画面/MainWindow.h`、`MainWindow.cpp`、`src/10应用/main.cpp`
- Test: 无自动化用例（装配层）；闸门是零警告构建 + 全量仍绿 + **完整界面冒烟**（本任务的冒烟是真验收：日志里要能看到工位跑、关窗保存、有序停机）

**Interfaces:**
- Consumes: T2 `HalconView`、T4 `PropertyDrawer`、T5 `RailBar`/`CheckItemPanel`、`ui::RecordView`/`StationCounters`、`vision::Solution&`、`vision::ToolRegistry&`
- Produces: `MainWindow(vision::Solution&, vision::ToolRegistry&, const QVector<vision::PluginRecord>&, QWidget*)`；槽 `onFlushed(const QString&, const RecordView&, const StationCounters&)`

- [ ] **Step 1: 改 `MainWindow.h`**

替换整个类声明为：

```cpp
#pragma once
#include "CheckItemPanel.h"
#include "HalconView.h"
#include "PluginHost.h"
#include "PropertyDrawer.h"
#include "RailBar.h"
#include "RecordView.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QMainWindow>
#include <QMap>
#include <QVector>

class QPushButton;

namespace quartz::ui {

// 20260904 ZJH 运行画面（设计 §6，布局 B2）：左窄栏切工位与节点，中间是 HALCON 图像视图，右侧属性抽屉悬浮，
// 底部检查项面板可折叠，状态栏显示记录数/丢帧/上轮耗时/方案脏标记。
// 界面只持 Solution& 与 ToolRegistry&（两者都比窗口活得久，见 main.cpp 的声明顺序），改参数一律走 PropertyDrawer →
// Solution::setParam → 装配器 → 工位（设计 §6.2），窗口不认识 StationRunner
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(vision::Solution& solution, const vision::ToolRegistry& registry,
               const QVector<vision::PluginRecord>& records, QWidget* pParent = nullptr);

public slots:
    // 20260904 ZJH 接 DisplayThrottle::flushed（主线程，每工位 ≤ 10 次/秒）：更新窄栏计数、图像与叠加、检查项表、状态栏
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);

protected:
    void closeEvent(QCloseEvent* pEvent) override;   // 20260904 ZJH 关窗自动存（设计 §6.5）
    void resizeEvent(QResizeEvent* pEvent) override; // 抽屉与浮动按钮跟着挪

private slots:
    void onStationSelected(const QString& strStation);
    void onNodeSelected(const QString& strStation, const QString& strNode);
    void onRoiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi);
    void onRoiEdited(const QVariantMap& roi);
    void onRoiEditCancelled();
    void onDrawerButton(const QString& strKey);      // 训练链
    void onViewClicked();                            // 点图像空白处收起抽屉
    void onToggleFreeze();

private:
    void layoutOverlayWidgets();   // 悬浮抽屉与浮动按钮按当前窗口尺寸摆位
    void updateStatusBar();
    bool trainCurrentNode(QString* pErr);   // 20260904 ZJH 把当前帧写成参考图并递增 trainRequest（设计 §6.4）

    vision::Solution&           m_solution;
    const vision::ToolRegistry& m_registry;
    HalconView*                 m_pView = nullptr;
    RailBar*                    m_pRail = nullptr;
    PropertyDrawer*             m_pDrawer = nullptr;
    CheckItemPanel*             m_pChecks = nullptr;
    QPushButton*                m_pBtnDrawer = nullptr;   // 20260904 ZJH 浮在图像右上角：开合抽屉
    QPushButton*                m_pBtnFreeze = nullptr;
    QMap<QString, StationCounters> m_mapCounter;
    QMap<QString, RecordView>      m_mapLatest;
    QString                     m_strRoiKey;              // 正在图上编辑的 Roi 参数键
    quint64                     m_nTotal = 0;
    QString                     m_strStatusBase;
};

}
```

- [ ] **Step 2: 改 `MainWindow.cpp`**

要点：

1. 构造：
   - 中央部件 = `m_pView`（`HalconView`）；`setCentralWidget(m_pView)`。
   - 左侧 `QDockWidget("工位/节点")` 装 `m_pRail`，`setStations(方案里 executor==local 的工位名)`。工位名从 `m_solution.stations` 取（`strExecutor == "local"`），空方案时窄栏为空。
   - 底部 `QDockWidget("检查项")` 装 `m_pChecks`，`setFeatures(DockWidgetClosable | DockWidgetMovable)`（可折叠 = 可关闭）。
   - 插件面板保留 S0-b2 那份（`QDockWidget("插件")` + `QTableWidget`），代码原样搬过来。
   - `m_pDrawer = new PropertyDrawer(m_solution, m_registry, this)`：**父是窗口而不是 `m_pView`**（HalconView 是原生窗口，子部件会被它盖住），`raise()`，初始 `hide()`。
   - `m_pBtnDrawer`（「属性 ☰」）、`m_pBtnFreeze`（「冻结」，`setCheckable(true)`）同理以窗口为父并 `raise()`。
   - 连接：rail 的两个信号；drawer 的 `roiEditRequested`/`buttonPressed`/`paramCommitted`；view 的 `roiEdited`/`roiEditCancelled`/`viewClicked`；两个按钮。
   - 状态栏基串同 S0-b3（版本/HALCON/插件/算子），存进 `m_strStatusBase`。
2. `onFlushed`：
   - `m_mapCounter[strStation] = counters;` 增量累加 `m_nTotal`（与 S0-b3 同法）；`m_mapLatest[strStation] = latest;`
   - `m_pRail->setStationState(strStation, counters, latest.bOk)`；若 `strStation == m_pRail->currentStation() && latest.pDisplay` 则 `m_pRail->setNodes(strStation, latest.pDisplay->nodes)`。
   - 当前工位才更新图像与检查项：`m_pView->showRecord(latest)`；`m_pChecks->setItems(latest.pDisplay ? latest.pDisplay->items : QVector<abi::CheckItem>{})`。
   - `updateStatusBar()`。
3. `onStationSelected`：`m_pView->setNodeFilter({})`；`m_pChecks->setNodeFilter({})`；`m_pDrawer->showNode(strStation, {})`（清空）；用 `m_mapLatest` 里该工位的最近一条立刻刷一次图与表（切过去不该是黑屏）。
4. `onNodeSelected`：`m_pView->setNodeFilter(strNode)`；`m_pChecks->setNodeFilter(strNode)`；`m_pDrawer->showNode(strStation, strNode)` 并 `show()`+`raise()`。
5. `onRoiEditRequested`：记 `m_strRoiKey = strKey`；若视图没冻结先自动冻结（`m_pBtnFreeze->setChecked(true); m_pView->setFrozen(true);`——**在动的图上画框没法对齐**），再 `m_pView->beginRoiEdit(strShape, roi)`；抽屉暂时 `hide()` 让出画面。
6. `onRoiEdited(roi)`：`m_pDrawer->applyRoi(m_strRoiKey, roi)`；`m_strRoiKey.clear()`；抽屉 `show()`。`onRoiEditCancelled`：清键、抽屉 `show()`。
7. `onDrawerButton(strKey)`：只处理 `strKey == "train"`：调 `trainCurrentNode(&err)`，失败弹 `QMessageBox::warning`。
8. `trainCurrentNode`：
   - 取 `m_pView->currentFrame()`；空 → 「当前没有可用的图，先让工位跑一帧或取消冻结」。
   - 路径 `Paths::recipes() + "/assets/" + 工位 + "/" + 节点 + ".ref.png"`；`QDir().mkpath` 父目录；`pFrame->hoImage.WriteImage("png", 0, 路径.toStdString().c_str())` 包 try/catch。
   - 参考图路径要**写成相对 recipes 的相对路径**（`assets/<工位>/<节点>.ref.png`），方案要能搬机器（`abi::resolveRecipePath` 负责还原）。
   - `m_pDrawer->applyRoi` 不适用，这里直接走两次提交：`m_solution.setParam(工位, 节点, "refImage", 相对路径, m_registry, &err, &fixes)`，再 `setParam("trainRequest", 旧值 + 1, …)`（旧值从 `PropertyModel` 的当前值取，缺省 0）。两次都成功后 `m_pDrawer->refresh()` 并在状态栏提示「已训练」。
   - **两次提交之间任一失败都要报出来**：形状匹配的 `applyParams` 会在 `trainRequest` 那一次真正建模，失败信息经装配器记 ERROR，界面这里也要弹框。
9. `onViewClicked`：抽屉可见就 `hide()`。`onToggleFreeze`：`m_pView->setFrozen(m_pBtnFreeze->isChecked())`。
10. `resizeEvent`/`layoutOverlayWidgets`：抽屉贴右边（`setGeometry(width() - 360 - 8, menuBarHeight + 8, 360, height() - 底部面板高 - 40)`，用 `m_pView` 的几何换算更稳），两个按钮贴 `m_pView` 右上角。
11. `closeEvent`：脏就存：`if (m_solution.isDirty())`：路径取 `Solution::defaultPath()`（S1-b 不引入「另存为」）；`save` 失败 → `QMessageBox::warning` 但**不阻止退出**（设计 §6.5）；成功记一条 Info。随后 `pEvent->accept()`。
12. `updateStatusBar`：`m_strStatusBase + " | 记录 N | 丢帧 D | 上轮 X ms" + (m_solution.isDirty() ? " | ●" : "")`。

- [ ] **Step 3: 改 `src/10应用/main.cpp`**

- `MainWindow window(solution, registry, host.records());` —— 注意声明顺序不能变：桥、节流器 → 装配器 → 方案 → 窗口。窗口现在持 `solution` 的引用，而方案声明在窗口之前，析构时窗口先死，引用不会悬空。
- 删掉传 `registry.typeNames()` 与 `assembler.stationNames()` 的旧参数（窗口自己从方案取工位名）；状态栏里的算子清单改成窗口内部从 `m_registry.typeNames()` 取。
- 关窗保存发生在 `window` 的 `closeEvent` 里（`app.exec()` 返回之前），`stopAll()` 仍在 `app.exec()` 之后——**顺序有意义**：保存时工位还在跑，方案对象只被主线程读写（`setParam` 也在主线程），安全；停机顺序不变（架构 §9）。

- [ ] **Step 4: 编译、全量与完整界面冒烟**

Run: `cmake --build --preset debug`；全量 ×3；Global Constraints 的界面冒烟脚本（这次要看到完整链路）
Expected: 零警告；`test cases: 122 | 122 passed | 0 failed | 0 skipped` ×3；冒烟日志里依次有：插件加载、工位 started、SimCamera 回放取流、关窗后 `StationRunner 工位1 stopped`、`SimCamera` 停流、底座停机，无 Fatal。把日志尾部 40 行贴进报告。

- [ ] **Step 5: DEVLOG 与提交**

```
### HH:MM - S1-b Task 6：运行画面装配与训练链
- **修改文件**: `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `src/10应用/main.cpp`
- **修改类型**: 修改
- **修改内容**: B2 布局装配（窄栏/图像/悬浮抽屉/底部检查项/状态栏）、工位与节点选中联动（叠加过滤 + 属性表换节点 + 检查项过滤）、ROI 在图上编辑前自动冻结、训练链（当前帧存参考图 → refImage + trainRequest 两次提交）、关窗自动存方案、窗口改持 Solution& 与 ToolRegistry&
- **关联功能**: 运行画面（S1 设计 §6.1–6.5）
```

```powershell
git add "src/09界面/运行画面/MainWindow.h" "src/09界面/运行画面/MainWindow.cpp" "src/10应用/main.cpp" DEVLOG.md
git commit -m "feat(ui): 运行画面装配、选中联动、训练链与关窗自动存

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>"
```

---

### Task 7: 验收记录与文档收尾

**Files:**
- Create: `docs/验收记录-S1b.md`
- Modify: `README.md`、`HANDOFF.md`、`DEVLOG.md`、`src/09界面/README.md`

- [ ] **Step 1: 全量跑一遍并干净重编**

Run: `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1`
Expected: `RESULT total=122 passed=122 failed=0`，退出码 0。再 `cmake --build --preset debug --clean-first`，输出里搜不到 "warning"。`Get-ChildItem $env:TEMP -Filter "quartz_*"` 为空。最后再跑一次界面冒烟并贴日志。

- [ ] **Step 2: 写 docs/验收记录-S1b.md**

```markdown
# S1-b 验收记录：运行画面（HALCON 视图、窄栏、属性抽屉、检查项、训练链）

> 记录时间：（实际时间）
> 对应计划：docs/superpowers/plans/2026-09-04-quartz-s1b-runscreen.md
> 设计：docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md §6
> 自动化基线：scripts/run_tests.ps1 → RESULT total=122 passed=122 failed=0；干净重编零警告
> 提交：（Task 1–6 各自的提交号）

| # | 验收项 | 判定 | 证据 |
|---|---|---|---|
| 1 | 视图几何：适配/以鼠标为锚缩放（带上下限）/平移兜底/屏幕转图像坐标 | 通过 | TestViewGeometry |
| 2 | ROI JSON ↔ drawing object 参数三种形状互转、缺键报错 | 通过 | TestViewGeometry |
| 3 | 属性表模型：层/分组/六种编辑器类型/依赖键可见性 | 通过 | TestPropertyModel |
| 4 | 提交唯一走 Solution::setParam，钳制回显、拒绝不改值、置脏 | 通过 | TestPropertyModel |
| 5 | HALCON 窗口显示帧与叠加、缩放平移冻结 | 部分 | 人工：冒烟起停正常；交互见下方人工验收 |
| 6 | 窄栏工位/节点着色与选中联动 | 部分 | 人工 |
| 7 | 检查项表实测/限值/不合格标红 | 部分 | 人工 |
| 8 | 训练链：当前帧存参考图 → trainRequest 递增 → 重建模型 | 部分 | 人工 |
| 9 | 关窗自动存方案、停机顺序 | 通过 | 冒烟日志（保存 + stopped + 底座停机） |
| 10 | 只重编卡尺 DLL 重启即生效（架构 §14 验收句） | 部分 | 人工 |

## 人工验收（用户执行，逐条打勾）

1. 起 `build\Debug\quartz.exe`：左栏出现「工位1」与五个节点圆点，图像区实时显示刹车盘并有绿色轮廓/圆/卡尺框叠加，底部检查项表三行（分数/直径/宽度）随帧刷新
2. 点某个节点：叠加只剩该节点的图元，右侧抽屉出现该算子的参数（只展开「现场」层），底部只剩该节点的检查项
3. 改卡尺上限到一个会 NG 的值：抽屉提示钳制（若越界），窄栏该节点变红，检查项那行标红，工位行「通过」不再增长
4. 点「冻结」：图像停住，计数继续走；再点取消冻结，图像跟上
5. 形状匹配节点 → 「模型区域」→「在图上编辑」：图像自动冻结并出现可拖手柄的矩形，拖好后确定，抽屉里的摘要数字变了
6. 点「训练」：`recipes/assets/工位1/形状匹配.ref.png` 出现，下一轮匹配分数仍正常
7. 关窗：`recipes/default.json` 的修改被保存，`build\Debug\logs\quartz.log` 末尾依次是工位 stopped、SimCamera 停流、底座停机
8. 改 `src/06检测工具/03卡尺/CaliperParams.cpp` 里一个缺省值 → `cmake --build --preset debug --target quartz_tool_caliper` → 重启 `quartz.exe`，属性表里该参数的缺省值已变

## 遗留 Minor（本切片评审记录）

（执行时由评审结论填写）

## 控制端裁定（执行期）

（执行时由台账填写）
```

- [ ] **Step 3: 更新 README、HANDOFF、09界面 README**

README：状态段改为「当前状态：**S1 完成**（五个算子 DLL、文件夹回放、记录持帧与显示包、运行画面与属性表热更新，122 项测试全绿），S2 真海康相机进行中。」；③ 节 RESULT 行改 122；② 目录导览 `src/09界面/` 一行补「运行画面：HalconView / RailBar / PropertyDrawer / CheckItemPanel」；⑤ 交付切片表 S1-b 行标完成。

HANDOFF：第 2 节加 `- [x] S1-b 完成：运行画面（HALCON 视图、窄栏、属性抽屉、检查项、训练链、关窗自动存），122 项测试全绿，验收记录 docs/验收记录-S1b.md`；第 3 节改为 `- [ ] 用户按 docs/验收记录-S1b.md 的「人工验收」逐条走一遍` 与 `- [ ] 写 S2 计划（真海康相机、四种触发、池与队列统计、连跑 1 小时）` 与 `- [ ] 用户写 §16 第 1、2 条决策`；第 5 节指向验收记录与 S2。

`src/09界面/README.md`：表里加 `ViewGeometry.h/.cpp`（视图几何与 ROI 换算）、`HalconView.h/.cpp`（HALCON 窗口承载）、`PropertyModel.h/.cpp`（属性行模型）、`PropertyDrawer.h/.cpp`、`RailBar.h/.cpp`、`CheckItemPanel.h/.cpp`，并标「已落地（S1-b）」。

DEVLOG 顶部加收尾条目。

- [ ] **Step 4: 提交**

```powershell
git add "docs/验收记录-S1b.md" README.md HANDOFF.md DEVLOG.md "src/09界面/README.md"
git commit -m "docs: S1-b 验收记录与状态更新

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>"
```

---

## 自查

**规格覆盖**：设计 §6.1 的五个控件 → T2（HalconView）、T4（PropertyDrawer）、T5（RailBar、CheckItemPanel）、T6（状态栏）；§6.2 唯一通路 → T3 的 `PropertyModel::commit` + T4 的编辑器提交；§6.3 选中联动 → T6；§6.4 训练链 → T6 的 `trainCurrentNode`；§6.5 关窗自动存 → T6 的 `closeEvent`；§2.4 ROI 形状约定 → T1；§7.2 人工验收四条 → 验收记录的人工清单（扩成 8 条，更细）。**未覆盖**：Software 触发工位的端到端用例（S1-a 遗留，仍留给 S2 一并做，验收记录里写明）。

**占位符扫描**：验收记录里「（实际时间）」「（Task 1–6 各自的提交号）」「（执行时由评审结论填写）」「（执行时由台账填写）」是运行期填写项；T2/T4/T5 的 `.cpp` 用「实现要点」逐条列出而不是贴完整代码——这些是 Qt 外壳代码，要点已到「哪个信号连哪个槽、哪个属性设什么值」的粒度，且逻辑部分全部在 T1/T3 的完整代码里；其余无 TBD。

**类型一致性**：`ViewRect`/`fitRect`/`zoomRect`/`panRect`/`widgetToImage`/`overlayColorName`/`roiShapeOf`/`roiToDrawingParams`/`drawingParamsToRoi` 在 T1 定义，T2 消费；`PropertyRow`/`PropertyModel::setNode/rows/isVisible/commit/value` 在 T3 定义，T4 消费；`HalconView::showRecord/setNodeFilter/setFrozen/currentFrame/beginRoiEdit/endRoiEdit` 与信号 `roiEdited/roiEditCancelled/viewClicked` 在 T2 定义，T6 消费；`RailBar::setStations/setStationState/setNodes` 与 `CheckItemPanel::setItems/setNodeFilter` 在 T5 定义，T6 消费；`PropertyDrawer::showNode/refresh/applyRoi` 与信号 `roiEditRequested/buttonPressed/paramCommitted` 在 T4 定义，T6 消费；`MainWindow` 新构造签名在 T6 定义，`main.cpp` 同任务改；测试计数 118 → 120 → 120 → 122 → 122 → 122 → 122 与各任务 Expected 一致。

---

## 执行后记（2026-09-04，子代理驱动执行）

**提交**：T1 920401d · T2 2f8ba5a + b3fa532 · T3 3fe7941 · T4 fff5938 · T5 c2c1198 + 321d6e0 · T6 8fdc7e1 + ec52d57 + 7784e90 · T7 1439412。终审修复波：1c0beb9 · 4f6adcd · 774ee98 · 788400d · badd66c。测试 118 → 123，干净重编零警告，无头缺省方案仍 `pass=20`，界面起停干净（退出码 0、无强杀、无 Fatal）。

**逐任务评审**：全部 spec ✅ / quality Approved。T2 一轮修复（resize 路径缺异常防护），T5 与 T6 各一次评审前小修（节点行合并更新、ROI 确定/取消按钮与显式灰播种），T6 另有一条评审后小修（重选工位回填节点颜色）。

**计划本身的缺陷（执行期发现并已按裁定改正）**：
1. T1 用例把 `fitRect` 的留白轴写反（640×480 图进 800×400 窗口应行精确、列撑开），实现正确、用例错（裁定 6）。
2. T1 参考实现两处 bug：`panRect` 的夹持会让整幅图移出视野；`roiToDrawingParams` 只报第一个缺键。
3. T2 头文件把「增量平移的上一点」与「本次按下的起点」混成一个成员，拖拽结束会误发点击信号（裁定 7）。
4. T4 计划称 `ParamTier` 枚举顺序与显示顺序不同，实为相同（裁定 9）。
5. T5 `setNodes` 整批替换，中止时链条会变短（裁定 10）。
6. **计划从未安排任何地方调用 `endRoiEdit()`**——ROI 编辑无法结束；设计 §6.1 原文有「确定/取消按钮浮在控件上」，计划漏接（裁定 11）。

**终审（opus，整支 0d9c358..7784e90 + docs）**：With fixes，C=3 / I=5 / M=13。
- C1 关窗保存写死 `defaultPath()`：`--solution` 加载的方案改动全丢且覆盖缺省方案（丢数据）。
- C2 切到无记录的工位时图像与检查项仍是上一工位的数据。
- C3 ROI 编辑期切节点，「确定」提交到另一个节点；同名键（两把卡尺）静默写错配方。
- I1 训练无反馈；I2 持帧账与实现不符；I3 冻结只冻底图叠加继续跳；I4 可提交空 ROI；I5 焦点穿越即置脏。
- 修复波（裁定 13–15）五个提交全部修完；定向复审 Approved，另发现并修掉「ROI 二次编辑静默丢弃」，顺带补上「编辑结束自动解冻」与「状态栏提示自清」。

**未被自动化覆盖的部分**：`HalconView`、`PropertyDrawer`、`RailBar`、`CheckItemPanel`、`MainWindow` 五个类没有自动化用例（原生 HWND 与 QWidget 无法离屏构造，裁定 4），闸门是零警告构建 + 全量用例 + 带超时的界面冒烟；全部鼠标交互、ROI 确定/取消、训练链、抽屉编辑器均只经代码复核。`docs/验收记录-S1b.md` 的人工验收清单（16 步，含第 0 步浮层可见性）就是补这块的。
