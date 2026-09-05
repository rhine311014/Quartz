# Quartz T1 检测工具库补齐 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 给 Quartz 补七个检测算子 DLL——斑点、浓淡检测、拟合直线、几何运算、一维码、二维码、OCR——把软件从「只能定位与尺寸」推到「能做外观计数与追溯」。

**Architecture:** 七个独立 SHARED target，各自一个子目录，走现成的 `quartz_add_tool_plugin` 与插件契约，产物落 `plugins/tools/`。**全程不改 `quartz_abi.dll` 的任何头**——这是与 S2-a 相机链路并行的前提。多几何元素靠 DAG 串节点，不靠单工具内的对象列表（`ParamSpec` 无数组参数）。

**Tech Stack:** C++20 / MSVC (VS2026 x64) / CMake ≥3.25 / Qt 6.10.1 / HALCON 26.05 Progress XL / doctest

**Spec:** [`docs/superpowers/specs/2026-09-04-quartz-t1-tool-library-design.md`](../specs/2026-09-04-quartz-t1-tool-library-design.md)

---

## Global Constraints

适用于本计划**每一个**任务，不再逐任务重复。

1. **三个编译宏全项目每个 target 都要带**：`HC_LARGE_IMAGES`、`NOMINMAX`、`WIN32_LEAN_AND_MEAN`。由顶层统一下发，任务里不要动。
2. **不改 `src/01视觉内核/abi/` 下的任何文件。** 若你认为某任务非改 ABI 不可，**停下来报告**，不要自行扩展——改 ABI 会让全项目重编、插件指纹全变，与并行前提冲突。
3. **HALCON C++ 签名必须先读头文件确认，不许照抄本计划的 C++ 写法。**
   本仓库已记录至少四处 HALCON C++ 绑定与直觉不符的地方（`AffineTransPoint2d` 只有一个出参、`HomMat2dToAffinePar` 只有 5 个出参指针、`VectorAngleToRigid` 是 void 原地改写、`HTuple` 没有三个 `const char*` 的构造重载）。
   本计划给出的是**算子级契约**：算子名、输入、输出、参数含义与调用顺序。写代码前，对每个用到的 HALCON 类方法，先 `Read` 对应的 `E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress/include/halconcpp/H<类名>.h` 确认真实 signature。发现偏差时，**按头文件写，并在代码里留一行 `// YYYYMMDD ZJH HALCON 偏差（H<类>.h 确认）：…` 注释**，与既有算子同款。
4. **所有 HALCON 调用包在 `try/catch (HalconCpp::HException&)` 里**，转 `abi::ToolStatus::Failed` 并把 `e.ErrorMessage().Text()` 写进 `ctx.strError`。异常穿出 `run()` 在工作线程里等于 terminate 整个进程。
5. **编码约定**：变量 camelCase；成员 `m_` 加类型前缀（`m_nWidth`、`m_strPath`、`m_dMin`、`hoImage`、`htRow`）；文件 PascalCase；注释以 `20260904 ZJH` 开头，写「为什么」不写「做了什么」；行尾注释与代码间至少两个空格；多行注释块用 `//` 不用 `/* */`。
6. **源文件在 `CMakeLists.txt` 里显式列举，不用 GLOB。**
7. **`git add` 只列本任务实际新建/修改的具体路径。** 禁止 `git add -A`、`git add .`、`git add <目录>/`——S2-a 的代理正在并行修改 `src/03相机/` 与 `src/tests/TestAcquisitionWorker.cpp`，通配符 add 会把它未提交的改动一并卷走，commit 归属错位。提交前必须 `git diff --staged --stat` 复核 staged 文件集合等于预期集合。
8. **测试计数用分文件断言，不断言全局总数。**
   S2-a 正在并行把全局用例数往上推（146 → 150）。本计划每个任务：
   - 分文件跑：`powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*Test<名>*"` → 断言该文件的 `total=` 等于本任务新增数、`failed=0`
   - 全量跑：`powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1` → **只断言 `failed=0`，不断言 `total`**
   判据是脚本末行打印的 `RESULT total=… passed=… failed=…`，不是退出码。过滤器一条没匹配上时脚本打印 `NO TESTS MATCHED` 并以 4 退出。
   源文件过滤器必须用，因为用例名是中文，控制台 ANSI 代码页与源文件 UTF-8 字面量对不上，`-Filter` 的中文通配匹配不到任何用例。
9. **构建命令**：`cmake --build --preset debug --target <target名>` 只编单个算子；`cmake --build --preset debug --target quartz_tests` 编测试。
10. **一次性验证脚本放 `.tmp_test/`，任务结束删除。**
11. **每个任务结束必须更新 `DEVLOG.md`**：在 `## [2026-09-04]`（或当天日期）下按时间**倒序**插入一条，格式为 `### HH:MM - 概述` + 修改文件/修改类型/修改内容/关联功能四项。时间取本机系统时间，精确到分钟。

---

## 共用写法（每个任务都要用，写全一次不重复）

### C1. 目录与 CMake

每个算子一个子目录，目录名带两位序号，编号接在既有 `09存图` 之后：

| 任务 | 目录 | target | `staticTypeName()` | 显示名 | `category()` |
|---|---|---|---|---|---|
| 1 | `src/06检测工具/10斑点/` | `quartz_tool_blob` | `Blob` | 斑点 | 检测 |
| 2 | `src/06检测工具/11浓淡检测/` | `quartz_tool_gray` | `Gray` | 浓淡检测 | 检测 |
| 3 | `src/06检测工具/12拟合直线/` | `quartz_tool_fitline` | `FitLine` | 拟合直线 | 测量 |
| 4 | `src/06检测工具/13几何运算/` | `quartz_tool_geocalc` | `GeoCalc` | 几何运算 | 测量 |
| 5 | `src/06检测工具/14一维码/` | `quartz_tool_barcode` | `BarCode` | 一维码 | 追溯 |
| 6 | `src/06检测工具/15二维码/` | `quartz_tool_datacode` | `DataCode` | 二维码 | 追溯 |
| 7 | `src/06检测工具/16OCR/` | `quartz_tool_ocr` | `Ocr` | OCR | 追溯 |

`category()` 现有取值是「测量」（找圆/卡尺）。新增「检测」与「追溯」两类是有意的：界面按 category 分组算子清单，读码与 OCR 属于追溯而非测量。

子目录的 `CMakeLists.txt`（以任务 1 为例，其余照此改名）：

```cmake
quartz_add_tool_plugin(quartz_tool_blob
    SOURCES BlobParams.h BlobParams.cpp BlobTool.h BlobTool.cpp Plugin.cpp)
```

父 `src/06检测工具/CMakeLists.txt` 追加一行（**只加自己那一行**）：

```cmake
add_subdirectory(10斑点)
```

**还有第三个 CMakeLists 要改，别漏**：`src/tests/plugins/CMakeLists.txt` 末尾追加一行，否则 `--target quartz_tests` 单独编时不会带上新算子的 DLL，测试跑起来 `registry.create(...)` 返回空指针。每个既有算子都有这么一行：

```cmake
# 20260904 ZJH 斑点落主程序真目录 plugins/tools（非 testroot），同样只编 quartz_tests 也要带上
add_dependencies(quartz_tests quartz_tool_blob)
```

所以**每个算子任务实际要改三个 CMakeLists**：自己目录的、父目录的、`src/tests/plugins/` 的；加上 `src/tests/CMakeLists.txt` 的测试源列表，共四处接线。

### C2. `Plugin.cpp`（每个算子一份，只改两处名字）

以任务 1 为例。`XxxTool.h` 与 `quartz::tools::XxxTool` 是仅有的两处需要替换的地方。

```cpp
// 20260904 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "IToolRegistry.h"
#include "BlobTool.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>   // 20260904 ZJH qWarning：登记失败时插件自己喊一声，不依赖宿主的 Logger

namespace {
// 20260904 ZJH 名字取 CMake 下发的 QUARTZ_PLUGIN_NAME：手写字面量与 DLL 目标名会各改各的，
// 面板上「哪个文件登记了哪个名字」就对不上；宏的值就是 target 名，等于 DLL 文件名去掉扩展名
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}

extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    QString strErr;
    // 20260904 ZJH 返回值不能丢：重名被拒时插件一声不吭，宿主只看到「表没变大」，
    // 用户面对的就是一个没有原因的空插件
    if (!registry.registerTool(quartz::tools::BlobTool::staticTypeName(),
                               [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::BlobTool); }, &strErr)) {
        qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3")
                                      .arg(QLatin1String(QUARTZ_PLUGIN_NAME),
                                           quartz::tools::BlobTool::staticTypeName(), strErr)));
    }
}
```

### C3. 三个共用的文件内匿名命名空间辅助函数

任务 1、2、3 的 `XxxTool.cpp` 都要在 `namespace quartz::tools { namespace { … } }` 里放这几个。**逐字照抄**——它们的注释记录了 HALCON 偏差，删掉注释等于把坑重踩一遍。

```cpp
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260904 ZJH 基准系的旋转角：HomMat2dToAffinePar 拆出 Phi（刚体变换 Theta=0、Sx=Sy=1）
// 20260904 ZJH HALCON 偏差（HHomMat2D.h 确认）：HomMat2dToAffinePar 实际只有 5 个出参指针（Sy/Phi/Theta/Tx/Ty），
// 第一个输出 Sx 由返回值给出，不是 6 出参形式；本函数只要 Phi，sx 拿到即弃，标 [[maybe_unused]] 避免 /W4 C4189
double rotationOf(const HalconCpp::HHomMat2D& mat) {
    double sy = 1, phi = 0, theta = 0, tx = 0, ty = 0;
    [[maybe_unused]] const double sx = mat.HomMat2dToAffinePar(&sy, &phi, &theta, &tx, &ty);
    return phi;
}
abi::OverlayItem rectOverlay(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Rect; it.color = abi::OverlayColor::Info;
    const double c = std::cos(dPhi), s = std::sin(dPhi);
    // 20260904 ZJH 矩形四角（列=x 行=y）：长轴沿 phi，短轴垂直
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    it.pts = {QPointF(dCol - ax - bx, dRow - ay - by), QPointF(dCol + ax - bx, dRow + ay - by), QPointF(dCol + ax + bx, dRow + ay + by), QPointF(dCol - ax + bx, dRow - ay + by)};
    return it;
}
// 20260904 ZJH 出图预检：ROI 被基准系推出图外是正常业务情形（零件缺失、来料偏位、定位到别处），
// 判业务 NG 而不是让 HALCON 抛异常记 Failed——现场看错误码看不懂，运行画面会画成故障色而非 NG 色，notOk 统计也串味。
// 判据只有一条「中心是否出图」，这就够了：矩形与圆都必然包含自己的中心，所以「中心在图内」已经蕴含
// 「ROI 与图必有交集」。既有 CaliperTool.cpp 在中心检查之后还算了一遍四角包围盒与 [0,H)×[0,W) 的相交，
// 并注释说它「盖住框整个飞走」——那段是死代码：中心检查放行后 dRow∈[0,H)，于是
// dR2 = dRow+|ay|+|by| ≥ 0 恒真、dR1 = dRow−|ay|−|by| < H 恒真，列同理，四个比较全假。
// 「框整个飞走但中心还在图内」这种情形不存在，不要把那段抄过来
bool centerOutsideImage(double dRow, double dCol, double dWidth, double dHeight) {
    return dRow < 0.0 || dRow >= dHeight || dCol < 0.0 || dCol >= dWidth;
}
```

### C4. 三形状 ROI 的统一表示（任务 1、2 用）

`ParamSpec` 的 `Roi` 形状是静态声明的，一个 ROI 参数只能是一种形状。所以声明**三个** ROI 参数，用 `strDependKey` + `lstShowWhen` 按 `shape` 枚举切换显示，界面只渲染当前生效的那个。

参数侧用一个结构承下全部字段（`rect2` 与 `circle` 共用 `dRow`/`dCol`）：

```cpp
// 20260904 ZJH 三形状共用一个结构：按 strShape 只取其中几个字段。
// 分三个结构体要写三套解析与三条变换路径，而形状之间只差两三个字段，不值得
// 20260904 ZJH 但三个形状各自持有自己的中心，**不许共用一对 dRow/dCol**：
// 共用的话 toJson() 只能把当前形状的中心同时写进 roiRect2 与 roiCircle 两处，
// 用户「切到圆调好 → 切回旋转矩形」时，之前调好的矩形中心已经被圆的中心冲掉了。
// 三套字段各存各的，fromSet 无条件读满三组、toJson 各写各的，切形状无损
struct ShapeRoi {
    QString strShape = QStringLiteral("rect1");            // rect1 / rect2 / circle
    double  dR1 = 60, dC1 = 60, dR2 = 140, dC2 = 140;      // rect1：左上、右下
    double  dRow2 = 100, dCol2 = 100;                      // rect2 的中心
    double  dPhi = 0, dLen1 = 40, dLen2 = 40;              // rect2：方向角（弧度）与两个半长
    double  dRowC = 100, dColC = 100, dRadius = 40;        // circle 的中心与半径
};
```

**统一归一到「旋转矩形或圆」再变换**——`rect1` 在旋转基准系下不再是轴对齐矩形，直接按 `r1c1r2c2` 生成会画错，必须先折成 `rect2`：

```cpp
// 20260904 ZJH 把三形状归一成「中心 + 方向 + 两个半长」或「中心 + 半径」，再统一过基准系。
// rect1 折成 rect2（phi=0）的理由：基准系带旋转时轴对齐矩形会变成旋转矩形，
// 按 r1c1r2c2 直接生成会得到一个方向错误的框，现场表现是「ROI 不跟着零件转」
struct PlacedRoi { bool bCircle = false; double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0, dRadius = 0; };
PlacedRoi placeRoi(const ShapeRoi& roi, const HalconCpp::HHomMat2D& hoBase) {
    PlacedRoi p;
    double dRow0 = 0, dCol0 = 0;
    if (roi.strShape == QLatin1String("circle")) {
        p.bCircle = true; dRow0 = roi.dRowC; dCol0 = roi.dColC;
        p.dRadius = roi.dRadius;                           // 基准系是刚体变换（无缩放），半径不变
        p.dLen1 = p.dLen2 = roi.dRadius;                   // 出图预检按外接正方形算，够用且偏保守
    } else if (roi.strShape == QLatin1String("rect2")) {
        dRow0 = roi.dRow2; dCol0 = roi.dCol2; p.dPhi = roi.dPhi; p.dLen1 = roi.dLen1; p.dLen2 = roi.dLen2;
    } else {
        dRow0 = (roi.dR1 + roi.dR2) * 0.5; dCol0 = (roi.dC1 + roi.dC2) * 0.5;
        p.dPhi = 0.0;
        // 20260904 ZJH gen_rectangle2 的 Length1 是沿 phi 的半长、Length2 是垂直方向半宽；
        // phi=0 时 Length1 沿列（x）、Length2 沿行（y），所以列差配 Len1、行差配 Len2，别写反
        p.dLen1 = std::abs(roi.dC2 - roi.dC1) * 0.5; p.dLen2 = std::abs(roi.dR2 - roi.dR1) * 0.5;
    }
    // 20260904 ZJH HALCON 偏差（HHomMat2D.h 确认）：double 重载 AffineTransPoint2d(Px,Py,*Qy) 只带一个出参，
    // 变换后的第一个坐标由返回值给出，不是四参数形式
    p.dRow = hoBase.AffineTransPoint2d(dRow0, dCol0, &p.dCol);
    p.dPhi += rotationOf(hoBase);
    return p;
}
```

生成 HALCON 区域（**签名先查 `HRegion.h`**：`GenRectangle2`/`GenCircle` 在既有测试里是成员函数原地改写自身，见 `TestFindCircle.cpp:24` 的 `HRegion disc; disc.GenCircle(...)`）：

```cpp
HalconCpp::HRegion roiRegion(const PlacedRoi& p) {
    HalconCpp::HRegion reg;
    if (p.bCircle) reg.GenCircle(p.dRow, p.dCol, p.dRadius);
    else           reg.GenRectangle2(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2);
    return reg;
}
```

对应的三个 ROI `ParamSpec` 声明（放在 `specs()` 里）：

```cpp
abi::ParamSpec shape = spec("shape", "区域形状", T::Field, "区域", P::Enum, QStringLiteral("rect1"));
shape.lstEnumText = {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")};
shape.lstEnumValue = {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")};
v.push_back(shape);
abi::ParamSpec r1 = spec("roiRect1", "矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 140.0}});
r1.lstEnumText = {QStringLiteral("rect1")}; r1.strDependKey = QStringLiteral("shape"); r1.lstShowWhen = {QStringLiteral("rect1")}; v.push_back(r1);
abi::ParamSpec r2 = spec("roiRect2", "旋转矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
r2.lstEnumText = {QStringLiteral("rect2")}; r2.strDependKey = QStringLiteral("shape"); r2.lstShowWhen = {QStringLiteral("rect2")}; v.push_back(r2);
abi::ParamSpec rc = spec("roiCircle", "圆区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 40.0}});
rc.lstEnumText = {QStringLiteral("circle")}; rc.strDependKey = QStringLiteral("shape"); rc.lstShowWhen = {QStringLiteral("circle")}; v.push_back(rc);
```

`fromSet()` 里三组**无条件读满**、`toJson()` 里三组**各写各的字段**——不能只存当前形状那一组，也不能让两个形状共用一对中心；否则用户切形状再切回来，之前调好的框就丢了。

**这条要有回归用例守住**（`load(save())` 的单次往返测不出来）：设 `shape=rect2` 把中心调到 A → 切 `shape=circle` 把圆心调到 B → 切回 `shape=rect2` → 断言中心仍是 A。

### C5. `XxxParams` 类的骨架

每个算子一个，四个成员函数的职责固定。`spec()` 辅助函数逐字照抄。

```cpp
// XxxParams.cpp 顶部
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s; s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault; return s;
}
}
const QVector<abi::ParamSpec>& XxxParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        /* …逐个 push_back… */
        return v;
    }();
    return s_vecSpecs;
}
bool XxxParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    /* …逐个 c.value("键").toXxx()… */
    return true;
}
void XxxParams::toJson(QJsonObject& o) const { /* …逐个 o.insert… */ }
void XxxParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
```

**`ParamTier` 分层**：现场调的放 `Field`，判定限值放 `Judge`，`imageFrom` 之类接线放 `Expert`。

**`toJson`/`fromJson` 必须覆盖 `specs()` 里的每一个键**——测试的 `load(save())` 恒等检查会抓漏。

### C6. `XxxTool` 类的骨架

```cpp
#pragma once
#include "XxxParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
class XxxTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Xxx"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("显示名"); }
    QString category() const override { return QStringLiteral("分类"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return XxxParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    XxxParams m_params;
};
}
```

### C7. `run()` 的固定骨架

**顺序不能改**：先把全部输出置默认，再检查输入，再进 `try`。这样任何提前 `return` 的分支下结果表都是完整的，下游读到的是 NaN 而不是「键不存在」。

```cpp
abi::ToolStatus XxxTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    /* …每个数值输出字段置 dNaN，每个文本输出字段置空串… */
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        /* …本算子的逻辑… */
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
```

### C8. 测试文件的骨架

`src/tests/Test<名>.cpp`，并在 `src/tests/CMakeLists.txt` 的 `add_executable(quartz_tests …)` 源列表里**只加自己那一行**。

结果表的键是 **`节点.字段`（点号）**，不是斜杠。

```cpp
// 20260904 ZJH <一句话说明本文件覆盖什么>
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
std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const QString& strType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(strType);
}
}
```

每个工具的最后一条断言固定是 `load(save())` 恒等：

```cpp
QJsonObject o; pTool->save(o);
std::unique_ptr<ITool> pOther = registry.create("Xxx");
pOther->load(o);
QJsonObject o2; pOther->save(o2);
CHECK(o2 == o);
```

### C9. 每个任务的收尾五步（步骤里不再重复）

1. 分文件跑测试，断言本文件 `total=` 与 `failed=0`
2. 全量跑测试，只断言 `failed=0`
3. 连跑 3 遍全量确认稳定（无偶发）
4. 更新 `DEVLOG.md`
5. `git add <具体路径列表>` → `git diff --staged --stat` 复核 → `git commit`

---

## File Structure

| 文件 | 职责 |
|---|---|
| `src/06检测工具/CMakeLists.txt` | **修改**：追加 7 行 `add_subdirectory`，每任务一行 |
| `src/tests/CMakeLists.txt` | **修改**：追加 7 行测试源，每任务一行 |
| `src/06检测工具/10斑点/{BlobParams,BlobTool}.{h,cpp}` `Plugin.cpp` `CMakeLists.txt` | 阈值分割 + 连通域 + 面积筛选，出个数与面积 |
| `src/06检测工具/11浓淡检测/{GrayParams,GrayTool}.{h,cpp}` `Plugin.cpp` `CMakeLists.txt` | ROI 内灰度统计量 |
| `src/06检测工具/12拟合直线/{FitLineParams,FitLineTool}.{h,cpp}` `Plugin.cpp` `CMakeLists.txt` | metrology 直线拟合，出线段端点与角度 |
| `src/06检测工具/13几何运算/{GeoCalcParams,GeoCalcTool}.{h,cpp}` `Plugin.cpp` `CMakeLists.txt` | 读两个上游几何元素，算距离/夹角/交点/垂距/同心度 |
| `src/06检测工具/14一维码/{BarCodeParams,BarCodeTool}.{h,cpp}` `Plugin.cpp` `CMakeLists.txt` | 一维条码解码 |
| `src/06检测工具/15二维码/{DataCodeParams,DataCodeTool}.{h,cpp}` `Plugin.cpp` `CMakeLists.txt` | 二维码解码 |
| `src/06检测工具/16OCR/{OcrParams,OcrTool}.{h,cpp}` `Plugin.cpp` `CMakeLists.txt` | 字符分割 + 预训练字体识别 |
| `src/tests/Test{Blob,Gray,FitLine,GeoCalc,BarCode,DataCode,Ocr}.cpp` | 各算子的用例 |
| `recipes/t1_demo.json` | **新建**：七算子端到端示例方案 |

拆分依据是 spec §3 的硬约束——一工具一 ROI 一几何元素，一个 DLL 一个职责。`Params` 与 `Tool` 分开是既有成例：参数的校验/序列化与算法逻辑分别演化，放一起会让文件很快变大。

---

## Task 1: 斑点 `quartz_tool_blob`

**排第一是有意的**：它要立起「三形状 ROI 按 `shape` 切换」这个任务 2 也要用的写法，本任务的评审结论会成为后续的成例。

**Files:**
- Create: `src/06检测工具/10斑点/BlobParams.h`
- Create: `src/06检测工具/10斑点/BlobParams.cpp`
- Create: `src/06检测工具/10斑点/BlobTool.h`
- Create: `src/06检测工具/10斑点/BlobTool.cpp`
- Create: `src/06检测工具/10斑点/Plugin.cpp`
- Create: `src/06检测工具/10斑点/CMakeLists.txt`
- Modify: `src/06检测工具/CMakeLists.txt`（追加 `add_subdirectory(10斑点)`）
- Test: `src/tests/TestBlob.cpp`
- Modify: `src/tests/CMakeLists.txt`（追加 `TestBlob.cpp`）
- Modify: `src/tests/plugins/CMakeLists.txt`（追加 `add_dependencies(quartz_tests quartz_tool_blob)`）

**Interfaces:**
- Consumes: `abi::ITool`、`abi::ToolContext`（`hoBase`、`table()`、`strNode`、`strError`）、`abi::ResultTable`、`abi::CheckItem::inRange`、`abi::OverlayItem`、`abi::ParamSet::validate`。共用写法 C2–C8。
- Produces: 结果表字段 `Blob.count`(double)、`Blob.areaSum`(double)、`Blob.areaMax`(double)、`Blob.row`(double)、`Blob.col`(double)、`Blob.ok`(bool)、`Blob.items`、`Blob.overlay`。
  `ShapeRoi` / `PlacedRoi` / `placeRoi()` / `roiRegion()`（C4）在本任务定稿，**任务 2 会照抄一份到自己的文件里**——两个 DLL 各自编译，不共享头文件（不许为它们新建公共头，那会变成事实上的第二个 ABI）。

**参数表**（`BlobParams::specs()`，顺序即界面顺序）：

| key | 标签 | tier | group | type | 默认 | min/max | 说明 |
|---|---|---|---|---|---|---|---|
| `shape` | 区域形状 | Field | 区域 | Enum | `rect1` | — | 矩形/旋转矩形/圆，见 C4 |
| `roiRect1` | 矩形区域 | Field | 区域 | Roi | r1=60,c1=60,r2=140,c2=140 | — | `shape==rect1` 时显示 |
| `roiRect2` | 旋转矩形区域 | Field | 区域 | Roi | row=100,col=100,phi=0,len1=40,len2=40 | — | `shape==rect2` 时显示 |
| `roiCircle` | 圆区域 | Field | 区域 | Roi | row=100,col=100,radius=40 | — | `shape==circle` 时显示 |
| `grayMin` | 灰度下限 | Field | 分割 | Double | 0 | 0/255 | |
| `grayMax` | 灰度上限 | Field | 分割 | Double | 128 | 0/255 | |
| `areaMin` | 单斑面积下限 | Field | 筛选 | Double | 20 | 1/1e9 | 非零默认值是防噪保护，见风险 R5 |
| `areaMax` | 单斑面积上限 | Field | 筛选 | Double | 1e9 | 1/1e9 | |
| `imageFrom` | 输入图键 | Expert | 输入 | Text | `图像源.image` | — | |
| `maxOverlay` | 叠加轮廓上限 | Expert | 显示 | Int | 50 | 0/500 | 超限只画 ROI 框，防一帧上万条轮廓拖垮显示 |
| `countMin` | 个数下限 | Judge | 判定 | Double | -1e9 | ±1e9 | ±1e9 视为不限 |
| `countMax` | 个数上限 | Judge | 判定 | Double | 1e9 | ±1e9 | |
| `areaSumMin` | 总面积下限 | Judge | 判定 | Double | -1e9 | ±1e9 | 后缀 `px²`，`nDecimals=1` |
| `areaSumMax` | 总面积上限 | Judge | 判定 | Double | 1e9 | ±1e9 | 后缀 `px²`，`nDecimals=1` |

- [ ] **Step 1: 建目录与六个文件的骨架，接进两个 CMakeLists**

按 C1 建 `src/06检测工具/10斑点/CMakeLists.txt`：

```cmake
quartz_add_tool_plugin(quartz_tool_blob
    SOURCES BlobParams.h BlobParams.cpp BlobTool.h BlobTool.cpp Plugin.cpp)
```

`src/06检测工具/CMakeLists.txt` 末尾追加一行 `add_subdirectory(10斑点)`。

`Plugin.cpp` 按 C2 逐字写（`BlobTool.h` / `quartz::tools::BlobTool`）。

`BlobParams.h`：

```cpp
#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260904 ZJH 三形状共用一个结构：按 strShape 只取其中几个字段。分三个结构体要写三套解析与三条变换路径，
// 而形状之间只差两三个字段，不值得
struct ShapeRoi {
    QString strShape = QStringLiteral("rect1");
    double  dR1 = 60, dC1 = 60, dR2 = 140, dC2 = 140;
    double  dRow = 100, dCol = 100;
    double  dPhi = 0, dLen1 = 40, dLen2 = 40;
    double  dRadius = 40;
};
// 20260904 ZJH 斑点参数（T1 设计 §5.1）：阈值分割 + 连通域 + 面积筛选
class BlobParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString  imageFrom() const { return m_strImageFrom; }
    ShapeRoi roi() const { return m_roi; }
    double   grayMin() const { return m_dGrayMin; }
    double   grayMax() const { return m_dGrayMax; }
    double   areaMin() const { return m_dAreaMin; }
    double   areaMax() const { return m_dAreaMax; }
    int      maxOverlay() const { return m_nMaxOverlay; }
    double   countMin() const { return m_dCountMin; }
    double   countMax() const { return m_dCountMax; }
    double   areaSumMin() const { return m_dAreaSumMin; }
    double   areaSumMax() const { return m_dAreaSumMax; }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");
    ShapeRoi m_roi;
    double   m_dGrayMin = 0.0, m_dGrayMax = 128.0;
    double   m_dAreaMin = 20.0, m_dAreaMax = 1e9;
    int      m_nMaxOverlay = 50;
    double   m_dCountMin = -1e9, m_dCountMax = 1e9;
    double   m_dAreaSumMin = -1e9, m_dAreaSumMax = 1e9;
};
}
```

`BlobTool.h` 按 C6，`staticTypeName()` 返回 `"Blob"`、`displayName()` 返回 `"斑点"`、`category()` 返回 `"检测"`，私有成员只有 `BlobParams m_params;`。

`src/tests/CMakeLists.txt` 的源列表追加 `TestBlob.cpp`（加在 `TestFindCircle.cpp` 之后，与算子的排列顺序一致）。

- [ ] **Step 2: 写失败的测试**

`src/tests/TestBlob.cpp`：

```cpp
// 20260904 ZJH 斑点：合成三个实心圆 → 个数 3、总面积≈3πr²；面积筛选剔掉小斑；随基准系平移；
// ROI 出图判业务 NG；无输入图 BadInput；load(save()) 恒等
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
std::unique_ptr<ITool> loadBlob(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Blob"));
}
// 20260904 ZJH 亮底（200）上挖三个暗斑（20）：两个半径 10、一个半径 3。
// 面积下限设在两者之间就能验证筛选确实生效，而不是「碰巧数对了」
HImage blobImage(double dOffRow, double dOffCol) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 200.0);
    HRegion a, b, c;
    a.GenCircle(80.0 + dOffRow, 80.0 + dOffCol, 10.0);
    b.GenCircle(120.0 + dOffRow, 120.0 + dOffCol, 10.0);
    c.GenCircle(100.0 + dOffRow, 100.0 + dOffCol, 3.0);
    return img.PaintRegion(a.Union2(b).Union2(c), 20.0, "fill");
}
}
TEST_CASE("斑点: 计数与总面积、面积筛选、随基准系平移、出图判 NG、无输入图 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "Blob");
    CHECK(pTool->category() == "检测");
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 40.0}, {"c1", 40.0}, {"r2", 160.0}, {"c2", 160.0}});
    ps.set("grayMin", 0.0); ps.set("grayMax", 128.0);
    ps.set("areaMin", 50.0);                      // 半径 3 的斑面积≈28，被这条剔掉
    ps.set("countMin", 2.0); ps.set("countMax", 2.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", blobImage(0.0, 0.0));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "斑点";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(2.0));
    // 20260904 ZJH 两个半径 10 的圆：面积≈2×π×100≈628。离散化误差给 5% 余量
    CHECK(table.scalar("斑点.areaSum")[0].toDouble() == doctest::Approx(628.0).epsilon(0.05));
    CHECK(table.scalar("斑点.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("斑点.items"));
    REQUIRE(items.size() == 2);
    CHECK(items[0].strName == "个数");
    CHECK(items[1].strName == "总面积");
    // 20260904 ZJH 放开面积下限，半径 3 的小斑回来 → 个数 3，撞上限 2 判不合格
    ps.set("areaMin", 10.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(3.0));
    CHECK_FALSE(table.scalar("斑点.ok")[0].toBool());
    // 20260904 ZJH 基准系平移 (+20,+15)：斑点跟着移，ROI 也跟着移，计数应回到平移前的结果
    ps.set("areaMin", 50.0); ps.set("countMax", 2.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    table.setImage("图像源", "image", blobImage(20.0, 15.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(20.0, 15.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(2.0));
    CHECK(table.scalar("斑点.ok")[0].toBool());
    // 20260904 ZJH ROI 被推出图外：业务 NG（状态仍是 Ok），数值 NaN，但 ROI 框照画
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(9000.0, 9000.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("斑点.areaSum")[0].toDouble()));
    CHECK_FALSE(table.scalar("斑点.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("斑点.overlay")).size() >= 1);
    // 20260904 ZJH 无输入图：BadInput 且 strError 指名缺哪个键
    ResultTable empty;
    RunContext rc2; rc2.pTable = &empty;
    ToolContext ctx2(rc2); ctx2.strNode = "斑点";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    CHECK(ctx2.strError.contains("图像源.image"));
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("Blob");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
```

**先查头文件**：`HRegion::Union2`、`HImage::PaintRegion`、`HImage::ScaleImage` 的确切签名查 `HRegion.h` / `HImage.h`。`GenImageConst`/`GenCircle`/`PaintRegion`/`ScaleImage` 的用法在 `TestFindCircle.cpp:22-26` 有已验收的先例，照那个写。

- [ ] **Step 3: 跑测试确认它失败**

```bash
cmake --build --preset debug --target quartz_tests
```

Expected: 编译失败 `C1083: 无法打开源文件` 或链接期找不到 —— 因为 `10斑点` 还没有实现。若已能编译，则运行时 `registry.create("Blob")` 返回空指针，`REQUIRE(pTool)` 失败。**两种都算 RED，但必须实际看到失败输出再往下走。**

- [ ] **Step 4: 实现 `BlobParams.cpp`**

按 C5 骨架 + 上面的参数表。三个 ROI 参数按 C4 声明。`fromSet()` 里三个 ROI 全读：

```cpp
bool BlobParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_roi.strShape = c.value(QStringLiteral("shape")).toString();
    const QVariantMap r1 = c.value(QStringLiteral("roiRect1")).toMap();
    m_roi.dR1 = r1.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r1.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = r1.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r1.value(QStringLiteral("c2")).toDouble();
    const QVariantMap r2 = c.value(QStringLiteral("roiRect2")).toMap();
    m_roi.dRow2 = r2.value(QStringLiteral("row")).toDouble(); m_roi.dCol2 = r2.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r2.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = r2.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r2.value(QStringLiteral("len2")).toDouble();
    // 20260904 ZJH 三组无条件读满，不看当前 shape：只读当前形状那一组的话，
    // 另外两组会退回默认值，toJson 再写回去就把用户调好的框冲掉了
    const QVariantMap rc = c.value(QStringLiteral("roiCircle")).toMap();
    m_roi.dRowC = rc.value(QStringLiteral("row")).toDouble(); m_roi.dColC = rc.value(QStringLiteral("col")).toDouble();
    m_roi.dRadius = rc.value(QStringLiteral("radius")).toDouble();
    m_dGrayMin = c.value(QStringLiteral("grayMin")).toDouble(); m_dGrayMax = c.value(QStringLiteral("grayMax")).toDouble();
    m_dAreaMin = c.value(QStringLiteral("areaMin")).toDouble(); m_dAreaMax = c.value(QStringLiteral("areaMax")).toDouble();
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();
    m_dCountMin = c.value(QStringLiteral("countMin")).toDouble(); m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();
    m_dAreaSumMin = c.value(QStringLiteral("areaSumMin")).toDouble(); m_dAreaSumMax = c.value(QStringLiteral("areaSumMax")).toDouble();
    return true;
}
```

`toJson()` 把上面每一个键都写出去，三个 ROI 各写成一个 `QJsonObject`。

- [ ] **Step 5: 实现 `BlobTool.cpp`**

`outputFields()`：

```cpp
QVector<abi::FieldDesc> BlobTool::outputFields() const {
    return {field("count", "个数", QMetaType::Double), field("areaSum", "总面积", QMetaType::Double, "px2"),
            field("areaMax", "最大斑面积", QMetaType::Double, "px2"), field("row", "最大斑行", QMetaType::Double, "px"), field("col", "最大斑列", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
```

`run()` 按 C7 骨架，`try` 内的逻辑：

```cpp
const HalconCpp::HImage img = table.image(m_params.imageFrom());
const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
// 20260904 ZJH 出图预检在生成区域之前：ReduceDomain 到一个完全在图外的区域，
// 后续 Threshold/Connection 的行为依 HALCON 版本而异，不如自己先拦下来判业务 NG
const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
QVector<abi::OverlayItem> ov;
if (p.bCircle) { abi::OverlayItem c; c.kind = abi::OverlayKind::Circle; c.color = abi::OverlayColor::Info; c.dRow = p.dRow; c.dCol = p.dCol; c.dRadius = p.dRadius; ov.push_back(c); }
else            ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));
double dCount = dNaN, dAreaSum = dNaN, dAreaMax = dNaN, dMaxRow = dNaN, dMaxCol = dNaN;
if (!bOutside) {
    const HalconCpp::HRegion reg = roiRegion(p);
    const HalconCpp::HImage roiImg = img.ReduceDomain(reg);
    const HalconCpp::HRegion segmented = roiImg.Threshold(m_params.grayMin(), m_params.grayMax());
    const HalconCpp::HRegion blobs = segmented.Connection().SelectShape("area", "and", m_params.areaMin(), m_params.areaMax());
    HalconCpp::HTuple htArea, htRow, htCol;
    // 20260904 ZJH 先查 HRegion.h：AreaCenter 对多连通域返回面积 HTuple、行列走出参；
    // 空区域时三个 HTuple 长度都是 0，不能直接下标
    htArea = blobs.AreaCenter(&htRow, &htCol);
    dCount = static_cast<double>(htArea.Length());
    dAreaSum = 0.0; dAreaMax = 0.0;
    Hlong nMax = -1;
    for (Hlong i = 0; i < htArea.Length(); ++i) {
        const double dA = htArea[i].D();
        dAreaSum += dA;
        if (dA > dAreaMax) { dAreaMax = dA; nMax = i; }
    }
    if (nMax >= 0) { dMaxRow = htRow[nMax].D(); dMaxCol = htCol[nMax].D(); }
    // 20260904 ZJH 叠加轮廓上限：噪声图上斑点能上万，全画会把显示包撑爆、拖垮界面线程。
    // 超限就只留 ROI 框，现场看到「框在但没画斑」就知道该收紧面积下限
    if (htArea.Length() <= static_cast<Hlong>(m_params.maxOverlay())) {
        /* 逐个 blobs.SelectObj(i+1) 取单个区域 → GetRegionContour 拿行列 HTuple → 组 Polyline 叠加。
           先查 HRegion.h 确认 SelectObj 的索引基数（HALCON 对象数组从 1 起）与 GetRegionContour 的出参形式 */
    }
}
const bool bCountOk = abi::CheckItem::inRange(dCount, m_params.countMin(), m_params.countMax());
const bool bAreaOk  = abi::CheckItem::inRange(dAreaSum, m_params.areaSumMin(), m_params.areaSumMax());
const bool bOk = bCountOk && bAreaOk;
table.setScalar(ctx.strNode, QStringLiteral("count"), {dCount});
table.setScalar(ctx.strNode, QStringLiteral("areaSum"), {dAreaSum});
table.setScalar(ctx.strNode, QStringLiteral("areaMax"), {dAreaMax});
table.setScalar(ctx.strNode, QStringLiteral("row"), {dMaxRow});
table.setScalar(ctx.strNode, QStringLiteral("col"), {dMaxCol});
abi::CheckItem itCount;
itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
itCount.dValue = dCount; itCount.dMin = m_params.countMin(); itCount.dMax = m_params.countMax(); itCount.bOk = bCountOk;
abi::CheckItem itArea;
itArea.strName = QStringLiteral("总面积"); itArea.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("areaSum"));
itArea.dValue = dAreaSum; itArea.dMin = m_params.areaSumMin(); itArea.dMax = m_params.areaSumMax();
itArea.strUnit = QStringLiteral("px2"); itArea.bOk = bAreaOk;
table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itCount, itArea}));
table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
return abi::ToolStatus::Ok;
```

**注意 `dCount` 在出图分支下必须留 NaN**，不能置 0——0 会让 `countMin=0` 的方案误判合格，而「框飞出图」应当无条件不合格。

- [ ] **Step 6: 跑测试确认通过**

```bash
cmake --build --preset debug --target quartz_tests
```

然后：

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestBlob*"
```

Expected: `RESULT total=1 passed=1 failed=0`（本文件一个 `TEST_CASE`）

- [ ] **Step 7: 全量回归 + 稳定性**

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1
```

Expected: `failed=0`。**不要断言 `total` 的具体数字**——S2-a 在并行加用例。连跑 3 遍确认无偶发。

- [ ] **Step 8: DEVLOG + 提交**

`DEVLOG.md` 的 `## [2026-09-04]` 下按倒序插入一条（时间取本机系统时间）。

```bash
git add src/06检测工具/10斑点/BlobParams.h src/06检测工具/10斑点/BlobParams.cpp src/06检测工具/10斑点/BlobTool.h src/06检测工具/10斑点/BlobTool.cpp src/06检测工具/10斑点/Plugin.cpp src/06检测工具/10斑点/CMakeLists.txt src/06检测工具/CMakeLists.txt src/tests/TestBlob.cpp src/tests/CMakeLists.txt src/tests/plugins/CMakeLists.txt DEVLOG.md
git diff --staged --stat
```

复核 staged 恰好是上面 10 个文件、没有 `src/03相机/` 下的任何东西，再：

```bash
git commit -m "feat(tools): 斑点算子，三形状 ROI 与面积筛选

Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>"
```

---

## Task 2: 浓淡检测 `quartz_tool_gray`

**Files:**
- Create: `src/06检测工具/11浓淡检测/GrayParams.h` `GrayParams.cpp` `GrayTool.h` `GrayTool.cpp` `Plugin.cpp` `CMakeLists.txt`
- Modify: `src/06检测工具/CMakeLists.txt`（追加 `add_subdirectory(11浓淡检测)`）
- Test: `src/tests/TestGray.cpp`
- Modify: `src/tests/CMakeLists.txt`（追加 `TestGray.cpp`）
- Modify: `src/tests/plugins/CMakeLists.txt`（追加 `add_dependencies(quartz_tests quartz_tool_gray)`，见 C1 的四处接线）

**Interfaces:**
- Consumes: 共用写法 C2–C8。`ShapeRoi`/`PlacedRoi`/`placeRoi()`/`roiRegion()` 在任务 1 定稿，**照抄一份到 `GrayParams.h` 与 `GrayTool.cpp`**——两个 DLL 各自编译，不共享头文件。不许为它们新建公共头，那会变成事实上的第二个 ABI（Global Constraint 2）。
- Produces: `Gray.mean` `Gray.deviation` `Gray.min` `Gray.max` `Gray.range` `Gray.value`（全 double）、`Gray.ok` `Gray.items` `Gray.overlay`。

**参数表**：

| key | 标签 | tier | group | type | 默认 | 取值 |
|---|---|---|---|---|---|---|
| `shape` `roiRect1` `roiRect2` `roiCircle` | 区域四件套 | Field | 区域 | — | 同任务 1 | 按 C4 逐字照抄 |
| `statistic` | 统计量 | Field | 统计 | Enum | `mean` | 均值`mean`/标准差`deviation`/最小`min`/最大`max`/极差`range` |
| `percent` | 极值百分位 | Field | 统计 | Double | 0 | 0/50 |
| `imageFrom` | 输入图键 | Expert | 输入 | Text | `图像源.image` | — |
| `valueMin` | 下限 | Judge | 判定 | Double | -1e9 | ±1e9 |
| `valueMax` | 上限 | Judge | 判定 | Double | 1e9 | ±1e9 |

`percent` 是 `min_max_gray` 的百分位：0 取真正的极值，取 1~5 可以把单像素噪声排除在外。它只影响 `min`/`max`/`range`，不影响 `mean`/`deviation`。

**`value` 字段的意义**：`statistic` 选中的那个统计量的值同时写进 `value`。判定只看 `value`，下游也只需认一个键，不必知道用户选了哪个统计量。五个具体统计量仍全部输出，方便现场对照。

- [ ] **Step 1: 建目录与文件骨架，接进两个 CMakeLists**

`src/06检测工具/11浓淡检测/CMakeLists.txt`：

```cmake
quartz_add_tool_plugin(quartz_tool_gray
    SOURCES GrayParams.h GrayParams.cpp GrayTool.h GrayTool.cpp Plugin.cpp)
```

父 `CMakeLists.txt` 追加 `add_subdirectory(11浓淡检测)`；`src/tests/CMakeLists.txt` 追加 `TestGray.cpp`；`src/tests/plugins/CMakeLists.txt` 追加 `add_dependencies(quartz_tests quartz_tool_gray)`（C1 的第四处接线，漏了它单独编 quartz_tests 不带新 DLL）。
`Plugin.cpp` 按 C2（`GrayTool.h` / `quartz::tools::GrayTool`）。
`GrayTool.h` 按 C6：`staticTypeName()` 返回 `"Gray"`、`displayName()` 返回 `"浓淡检测"`、`category()` 返回 `"检测"`，私有成员只有 `GrayParams m_params;`。

- [ ] **Step 2: 写失败的测试**

`src/tests/TestGray.cpp`：

```cpp
// 20260904 ZJH 浓淡检测：均匀底 100 上一个亮斑 200。纯背景 ROI → 均值 100、标准差 0、极差 0；
// 覆盖亮斑的 ROI → 均值升高、极差 100；统计量切换；随基准系平移；出图判 NG；无输入图 BadInput；load(save()) 恒等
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
std::unique_ptr<ITool> loadGray(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Gray"));
}
// 20260904 ZJH 底 100、半径 20 的亮斑 200：左上角 40x40 纯背景，中心区域含斑。
// 两个 ROI 就能把「统计量确实是按 ROI 内像素算的」验死，不依赖浮点巧合
HImage grayImage(double dOffRow, double dOffCol) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 100.0);
    HRegion spot; spot.GenCircle(100.0 + dOffRow, 100.0 + dOffCol, 20.0);
    return img.PaintRegion(spot, 200.0, "fill");
}
}
TEST_CASE("浓淡检测: 均值/标准差/极差、统计量切换、随基准系平移、出图判 NG、无输入图 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadGray(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "Gray");
    CHECK(pTool->category() == "检测");
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 10.0}, {"c1", 10.0}, {"r2", 50.0}, {"c2", 50.0}});   // 纯背景
    ps.set("statistic", QStringLiteral("mean"));
    ps.set("valueMin", 99.0); ps.set("valueMax", 101.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", grayImage(0.0, 0.0));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "浓淡";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.mean")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK(table.scalar("浓淡.deviation")[0].toDouble() == doctest::Approx(0.0).scale(1.0));
    CHECK(table.scalar("浓淡.range")[0].toDouble() == doctest::Approx(0.0).scale(1.0));
    CHECK(table.scalar("浓淡.value")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK(table.scalar("浓淡.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("浓淡.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].bOk);
    // 20260904 ZJH ROI 挪到覆盖亮斑：均值必然高于 100，极差正好 100（200-100）
    ps.set("roiRect1", QVariantMap{{"r1", 80.0}, {"c1", 80.0}, {"r2", 120.0}, {"c2", 120.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.mean")[0].toDouble() > 100.0);
    CHECK(table.scalar("浓淡.range")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK_FALSE(table.scalar("浓淡.ok")[0].toBool());          // 均值已超出 [99,101]
    // 20260904 ZJH 统计量切到极差：value 应等于 range 而不是 mean
    ps.set("statistic", QStringLiteral("range"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.value")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK(table.scalar("浓淡.ok")[0].toBool());
    // 20260904 ZJH 基准系平移 (+20,+15)：亮斑与 ROI 同步移动，均值应与平移前一致
    ps.set("statistic", QStringLiteral("mean")); ps.set("valueMin", -1e9); ps.set("valueMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    const double dBefore = table.scalar("浓淡.mean")[0].toDouble();
    table.setImage("图像源", "image", grayImage(20.0, 15.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(20.0, 15.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.mean")[0].toDouble() == doctest::Approx(dBefore).epsilon(0.02));
    // 20260904 ZJH ROI 被推出图外：业务 NG（状态仍 Ok）、数值 NaN、ROI 框照画
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(9000.0, 9000.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("浓淡.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("浓淡.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("浓淡.overlay")).size() >= 1);
    // 20260904 ZJH 无输入图：BadInput 且 strError 指名缺哪个键
    ResultTable empty;
    RunContext rc2; rc2.pTable = &empty;
    ToolContext ctx2(rc2); ctx2.strNode = "浓淡";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    CHECK(ctx2.strError.contains("图像源.image"));
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("Gray");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
```

- [ ] **Step 3: 跑测试确认它失败**

```bash
cmake --build --preset debug --target quartz_tests
```

Expected: 编译失败，或运行时 `REQUIRE(pTool)` 失败（`registry.create("Gray")` 返回空）。必须实际看到失败输出再往下走。

- [ ] **Step 4: 实现 `GrayParams.cpp`**

按 C5 骨架 + 上面的参数表。ROI 四件套的 `specs()`/`fromSet()`/`toJson()` 与任务 1 逐字一致（含「rect2 在前、circle 在后」的赋值顺序注释）。

- [ ] **Step 5: 实现 `GrayTool.cpp`**

`outputFields()`：

```cpp
QVector<abi::FieldDesc> GrayTool::outputFields() const {
    return {field("value", "统计值", QMetaType::Double), field("mean", "均值", QMetaType::Double), field("deviation", "标准差", QMetaType::Double),
            field("min", "最小", QMetaType::Double), field("max", "最大", QMetaType::Double), field("range", "极差", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
```

`run()` 骨架同 C7；出图预检与 ROI 叠加与任务 1 一致；`try` 内的核心：

```cpp
double dMean = dNaN, dDev = dNaN, dMin = dNaN, dMax = dNaN, dRange = dNaN;
if (!bOutside) {
    const HalconCpp::HRegion reg = roiRegion(p);
    // 20260904 ZJH 先查 HRegion.h 与 HImage.h：intensity / min_max_gray 在 C++ 里是挂在 HRegion 上
    // 还是挂在 HImage 上、返回值给哪个输出、出参有几个，三处都要确认后再写；
    // 与 HALCON 算子文档的参数顺序（Regions, Image, …）不一定一致
    HalconCpp::HTuple htDev;
    const HalconCpp::HTuple htMean = reg.Intensity(img, &htDev);
    HalconCpp::HTuple htMax, htRange;
    const HalconCpp::HTuple htMin = reg.MinMaxGray(img, m_params.percent(), &htMax, &htRange);
    // 20260904 ZJH 空区域时这些 HTuple 长度是 0，直接下标会越界；ROI 与图相交为空（预检没拦住的边界情形）会走到这
    if (htMean.Length() > 0) { dMean = htMean[0].D(); dDev = htDev[0].D(); }
    if (htMin.Length() > 0)  { dMin = htMin[0].D(); dMax = htMax[0].D(); dRange = htRange[0].D(); }
}
// 20260904 ZJH 选中的统计量同时写进 value：判定只认一个键，下游也只认一个键，
// 不必知道用户选了哪个统计量
const QString strStat = m_params.statistic();
double dValue = dNaN;
if      (strStat == QStringLiteral("mean"))      dValue = dMean;
else if (strStat == QStringLiteral("deviation")) dValue = dDev;
else if (strStat == QStringLiteral("min"))       dValue = dMin;
else if (strStat == QStringLiteral("max"))       dValue = dMax;
else                                             dValue = dRange;
const bool bOk = abi::CheckItem::inRange(dValue, m_params.valueMin(), m_params.valueMax());
```

随后把六个字段写进表、组一条名为「统计值」的 `CheckItem`（`strSource` 用 `keyOf(ctx.strNode, "value")`）、写叠加与 `ok`，返回 `Ok`。

- [ ] **Step 6: 跑测试确认通过**

```bash
cmake --build --preset debug --target quartz_tests
```

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestGray*"
```

Expected: `RESULT total=1 passed=1 failed=0`

- [ ] **Step 7: 全量回归 + 稳定性**

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1
```

Expected: `failed=0`。**不断言 `total`**——S2-a 在并行加用例。连跑 3 遍确认无偶发。

- [ ] **Step 8: DEVLOG + 提交**

```bash
git add src/06检测工具/11浓淡检测/GrayParams.h src/06检测工具/11浓淡检测/GrayParams.cpp src/06检测工具/11浓淡检测/GrayTool.h src/06检测工具/11浓淡检测/GrayTool.cpp src/06检测工具/11浓淡检测/Plugin.cpp src/06检测工具/11浓淡检测/CMakeLists.txt src/06检测工具/CMakeLists.txt src/tests/TestGray.cpp src/tests/CMakeLists.txt src/tests/plugins/CMakeLists.txt DEVLOG.md
git diff --staged --stat
```

复核 staged 恰好是这 10 个文件、没有 `src/03相机/` 下的任何东西，再提交（subject `feat(tools): 浓淡检测算子，五个统计量与统一 value 键`，正文末尾带 `Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>`）。

---

## Task 3: 拟合直线 `quartz_tool_fitline`

**只做直线不做圆**：找圆（`src/06检测工具/04找圆/FindCircleTool.cpp`）已经是 metrology 圆拟合，参数与输出都齐了；再做一个能拟合圆的工具是纯重复。真正的空洞只有直线——没有它就没法量角度、没法量点到边的距离。

**Files:**
- Create: `src/06检测工具/12拟合直线/FitLineParams.h` `FitLineParams.cpp` `FitLineTool.h` `FitLineTool.cpp` `Plugin.cpp` `CMakeLists.txt`
- Modify: `src/06检测工具/CMakeLists.txt`（追加 `add_subdirectory(12拟合直线)`）
- Test: `src/tests/TestFitLine.cpp`
- Modify: `src/tests/CMakeLists.txt`（追加 `TestFitLine.cpp`）
- Modify: `src/tests/plugins/CMakeLists.txt`（追加 `add_dependencies(quartz_tests quartz_tool_fitline)`，见 C1 的四处接线）

**Interfaces:**
- Consumes: 共用写法 C2、C3、C5、C6、C7、C8。**不用 C4**——本工具 ROI 只有 `rect2` 一种形状。
  参考实现：`src/06检测工具/04找圆/FindCircleTool.cpp` 的 metrology 模型缓存写法与 `HTuple` 逐个 `Append` 的手法，**照抄，不要自创**。
- Produces: `FitLine.row1` `FitLine.col1` `FitLine.row2` `FitLine.col2`（线段两端点，px）、`FitLine.phi`（度）、`FitLine.length`（px）、`FitLine.ok` `FitLine.items` `FitLine.overlay`。
  **字段名 `row1/col1/row2/col2` 是任务 4 几何运算读「线」元素的约定键，不许改名。**

**参数表**：

| key | 标签 | tier | group | type | 默认 | min/max |
|---|---|---|---|---|---|---|
| `lineRoi` | 直线区域 | Field | 量测 | Roi（`rect2`） | row=100,col=100,phi=0,len1=60,len2=20 | — |
| `measureWidth` | 量测切向半宽 | Field | 量测 | Double | 5 | 1/100 |
| `numMeasures` | 量测点数 | Field | 量测 | Int | 30 | 5/360 |
| `threshold` | 边幅值阈值 | Field | 边提取 | Double | 20 | 1/255 |
| `transition` | 边极性 | Field | 边提取 | Enum | `all` | 全部`all`/暗→亮`positive`/亮→暗`negative` |
| `minScore` | 拟合分数下限 | Field | 量测 | Double | 0.5 | 0/1 |
| `imageFrom` | 输入图键 | Expert | 输入 | Text | `图像源.image` | — |
| `angleRef` | 参考角 | Judge | 判定 | Double | 0 | -90/90，后缀 `°`，`nDecimals=3` |
| `angleTol` | 角度容差 | Judge | 判定 | Double | 1e9 | **0/1e9**，后缀 `°`，`nDecimals=3`（≥1e9 视为不限） |

**`varMax` 必须等于哨兵值 `1e9`，不能写成物理上合理的 `90`。** 这是全仓库既有哨兵参数的隐式惯例（`areaMax`、`diameterMax`、`areaSumMax` 的 `varDefault` 与 `varMax` 都是 `1e9`），破坏它会触发一条两级钳制的暗坑：`FlowEngine::instantiate()` 先调一次 `ParamSet::validate()`，键不存在时把默认值 `1e9` **未裁剪**写进 `params`；紧接着 `applyParams()` → `fromSet()` **再调一次** `validate()`，此时键已存在、落进 Double 钳制分支，被钳成 `varMax`。结果是运行期实际值 90、持久化快照 1e9，界面把「不限」显示成一个看似真实的 `90.000` 限值。`angularDiffDeg` 值域天然封顶在 90，声明上界放宽到 `1e9` 不影响任何判定。

**判定用「参考角 ± 容差」而不是「上下限」**：角度是**循环量**（无向直线模 180° 是同一条），线性区间套在循环量上必然在环绕点留盲区——归一到 `[-90,90]` 时 90.3° 会变成 −89.7°，于是「验证垂直边」的窗口 `[85,95]` 接受 89.7° 却拒绝 90.3°，物理上几乎相同的两条边一半被静默判 NG；改成 `[0,180)` 只是把盲区搬到水平边，不解决问题。

判据是模 180° 的角差：

```cpp
// 20260905 ZJH 无向直线的角差：先取模 180 落进 [0,180)，再折到 [0,90]——
// 一条线与它反向是同一条线，所以 179° 与 1° 的差是 2° 而不是 178°。
// NaN 原样传播：拟合失败时 dPhiDeg 是 NaN，角差也是 NaN，比较为 false，自然判不合格
double angularDiffDeg(double dA, double dB) {
    double d = std::fmod(std::abs(dA - dB), 180.0);
    return d > 90.0 ? 180.0 - d : d;
}
```

参数键名 `numMeasures`/`threshold`/`transition`/`minScore` 与找圆逐一对齐，现场从找圆切到拟合直线不用重新学。

**ROI 到 metrology 对象的映射（最容易写反的一处）**

`lineRoi` 是旋转矩形：中心 `(row,col)`、方向 `phi`、`len1` 沿线方向半长、`len2` 垂直方向半宽。线段两端点按 C3 `rectOverlay` 的同一套几何：

```cpp
// 20260904 ZJH 与 rectOverlay 同一套几何（列=x 行=y、长轴沿 phi）：
// 保证「拟合用的线段」与「画出来的框」是同一个东西，现场看到的框就是实际扫描的范围
const double dCos = std::cos(p.dPhi), dSin = std::sin(p.dPhi);
const double dAx = p.dLen1 * dCos, dAy = -p.dLen1 * dSin;
const double dRowBegin = p.dRow - dAy, dColBegin = p.dCol - dAx;
const double dRowEnd   = p.dRow + dAy, dColEnd   = p.dCol + dAx;
```

**`add_metrology_object_line_measure` 的两个 length 与卡尺 `HMeasure` 的语义相反**：metrology 的 `MeasureLength1` 是**垂直于对象**的半长（沿边扫描的搜索距离），`MeasureLength2` 是**沿对象切向**的半长（每个测量矩形的宽度）；而卡尺 `HMeasure(row,col,phi,len1,len2,…)` 的 `len1` 是沿 phi 的半长。
**写之前必须在 `HMetrologyModel.h` 与 HALCON 文档里确认这两个参数的顺序与含义**——写反了会得到一条完全错误的拟合线，而且在测试用的合成图上它可能「看起来还能出结果」。
本工具的映射：`MeasureLength1 = lineRoi.len2`（垂直搜索半宽）、`MeasureLength2 = measureWidth`（切向半宽）。

`p` 由 C4 的 `placeRoi()` 得到——但本工具只有 `rect2` 一种形状，所以**不要照搬整个 C4**，只把 `rect2` 那一支的变换逻辑内联进来：

```cpp
// 20260904 ZJH 只有 rect2 一种形状，不需要 C4 的三形状归一：中心过基准系、方向角加基准系旋转
struct PlacedLine { double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0; };
PlacedLine placeLine(const Rect2Roi& roi, const HalconCpp::HHomMat2D& hoBase) {
    PlacedLine p;
    p.dRow = hoBase.AffineTransPoint2d(roi.dRow, roi.dCol, &p.dCol);
    p.dPhi = roi.dPhi + rotationOf(hoBase);
    p.dLen1 = roi.dLen1; p.dLen2 = roi.dLen2;   // 刚体变换无缩放，半长不变
    return p;
}
```

- [ ] **Step 1: 建目录与文件骨架，接进两个 CMakeLists**

```cmake
quartz_add_tool_plugin(quartz_tool_fitline
    SOURCES FitLineParams.h FitLineParams.cpp FitLineTool.h FitLineTool.cpp Plugin.cpp)
```

父 `CMakeLists.txt` 追加 `add_subdirectory(12拟合直线)`；`src/tests/CMakeLists.txt` 追加 `TestFitLine.cpp`；`src/tests/plugins/CMakeLists.txt` 追加 `add_dependencies(quartz_tests quartz_tool_fitline)`（C1 的第四处接线，漏了它单独编 quartz_tests 不带新 DLL）。
`FitLineParams.h` 里定义 `struct Rect2Roi { double dRow = 100, dCol = 100, dPhi = 0, dLen1 = 60, dLen2 = 20; };`。
`FitLineTool.h` 按 C6，私有成员**与 `FindCircleTool.h` 逐字一致**：

```cpp
private:
    FitLineParams                 m_params;
    HalconCpp::HMetrologyModel    m_model;
    bool                          m_bModelReady = false;
    Hlong                         m_nModelWidth = 0, m_nModelHeight = 0;
```

- [ ] **Step 2: 写失败的测试**

`src/tests/TestFitLine.cpp`：

```cpp
// 20260904 ZJH 拟合直线：上暗下亮的水平阶跃边（行 100）→ 拟合出 row≈100、phi≈0；
// 角度限值判定；随基准系平移；平坦图拟合失败判 NG；无输入图 BadInput；load(save()) 恒等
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
std::unique_ptr<ITool> loadFitLine(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("FitLine"));
}
// 20260904 ZJH 底 40，从 dEdgeRow 行往下整片涂 220：一条干净的水平阶跃边。
// 拟合结果的行坐标应当就是 dEdgeRow，与量测点数、阈值都无关，判据不含浮点巧合
HImage edgeImage(double dEdgeRow) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 40.0);
    HRegion lower; lower.GenRectangle1(dEdgeRow, 0.0, 199.0, 199.0);
    return img.PaintRegion(lower, 220.0, "fill");
}
}
TEST_CASE("拟合直线: 水平边行坐标与角度、角度限值、随基准系平移、拟合失败判 NG、无输入图 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFitLine(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "FitLine");
    CHECK(pTool->category() == "测量");
    ParamSet ps;
    // 20260904 ZJH ROI 骑在边上：中心行 100 就是边所在行，phi=0 让长轴沿列方向铺开 ±60 列，
    // 垂直搜索半宽 20 行足够跨过阶跃
    ps.set("lineRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
    ps.set("angleRef", 0.0); ps.set("angleTol", 1.0);          // 水平边：参考角 0°，容差 1°
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", edgeImage(100.0));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "拟合线";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("拟合线.row1")[0].toDouble() == doctest::Approx(100.0).epsilon(0.02));
    CHECK(table.scalar("拟合线.row2")[0].toDouble() == doctest::Approx(100.0).epsilon(0.02));
    CHECK(table.scalar("拟合线.phi")[0].toDouble() == doctest::Approx(0.0).scale(1.0));
    CHECK(table.scalar("拟合线.length")[0].toDouble() > 100.0);
    CHECK(table.scalar("拟合线.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("拟合线.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].strName == "角度");
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("拟合线.overlay"));
    REQUIRE(ov.size() >= 2);                                   // 拟合线段 + 量测点折线
    // 20260904 ZJH 角度窗口挪到 [45,90]：水平边的 0° 落在窗外，判不合格
    ps.set("angleRef", 60.0); ps.set("angleTol", 5.0);         // 参考角挪到 60°：水平边的 0° 角差 60°>5°，判不合格
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("拟合线.ok")[0].toBool());
    // 20260904 ZJH 基准系平移 (+30,0)：边挪到行 130，ROI 跟着走，仍应拟合到边上
    ps.set("angleRef", 0.0); ps.set("angleTol", 1.0);          // 水平边：参考角 0°，容差 1°
    REQUIRE(pTool->applyParams(ps, &strErr));
    table.setImage("图像源", "image", edgeImage(130.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(30.0, 0.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("拟合线.row1")[0].toDouble() == doctest::Approx(130.0).epsilon(0.02));
    CHECK(table.scalar("拟合线.ok")[0].toBool());
    // 20260904 ZJH 平坦图无边可拟合：端点与角度全 NaN、不通过、状态仍是 Ok（业务 NG 不是设备故障）
    HImage flat; flat.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", flat);
    ctx.hoBase.HomMat2dIdentity();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("拟合线.phi")[0].toDouble()));
    CHECK_FALSE(table.scalar("拟合线.ok")[0].toBool());
    // 20260904 ZJH 无输入图：BadInput 且 strError 指名缺哪个键
    ResultTable empty;
    RunContext rc2; rc2.pTable = &empty;
    ToolContext ctx2(rc2); ctx2.strNode = "拟合线";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    CHECK(ctx2.strError.contains("图像源.image"));
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("FitLine");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
```

**先查头文件**：`HRegion::GenRectangle1` 的参数顺序（Row1, Column1, Row2, Column2）在 `HRegion.h` 确认。

- [ ] **Step 3: 跑测试确认它失败**

```bash
cmake --build --preset debug --target quartz_tests
```

Expected: 编译失败或 `REQUIRE(pTool)` 失败。必须实际看到失败输出。

- [ ] **Step 4: 实现 `FitLineParams.cpp`**

按 C5 + 上面的参数表。`lineRoi` 一个 ROI 参数，`lstEnumText = {QStringLiteral("rect2")}`，无 `strDependKey`：

```cpp
abi::ParamSpec roi = spec("lineRoi", "直线区域", T::Field, "量测", P::Roi,
                          QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
roi.lstEnumText = {QStringLiteral("rect2")};
roi.strTip = QStringLiteral("相对基准坐标系的期望直线：长轴沿边、短轴是垂直搜索半宽");
v.push_back(roi);
```

- [ ] **Step 5: 实现 `FitLineTool.cpp`**

`outputFields()`：

```cpp
QVector<abi::FieldDesc> FitLineTool::outputFields() const {
    return {field("row1", "起点行", QMetaType::Double, "px"), field("col1", "起点列", QMetaType::Double, "px"),
            field("row2", "终点行", QMetaType::Double, "px"), field("col2", "终点列", QMetaType::Double, "px"),
            field("phi", "角度", QMetaType::Double, "deg"), field("length", "长度", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
```

`run()` 的 `try` 内（模型缓存段**逐字照抄 `FindCircleTool.cpp:27-34`**）：

```cpp
const HalconCpp::HImage img = table.image(m_params.imageFrom());
const Hlong nW = img.Width(), nH = img.Height();
if (!m_bModelReady || nW != m_nModelWidth || nH != m_nModelHeight) {
    m_model.CreateMetrologyModel();
    m_model.SetMetrologyModelImageSize(nW, nH);
    m_nModelWidth = nW; m_nModelHeight = nH; m_bModelReady = true;
} else {
    m_model.ClearMetrologyObject("all");   // 20260904 ZJH 线的位置随基准系每轮不同：清掉重加，一个对象的开销可忽略
}
const PlacedLine p = placeLine(m_params.roi(), ctx.hoBase);
// …按上面的几何算出 dRowBegin/dColBegin/dRowEnd/dColEnd…
// 20260904 ZJH 出图预检：与卡尺同口径，框飞出图判业务 NG 而不是撞 HALCON 异常
const double dWidth = static_cast<double>(nW), dHeight = static_cast<double>(nH);
const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
QVector<abi::OverlayItem> ov{rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2)};
double dR1 = dNaN, dC1 = dNaN, dR2 = dNaN, dC2 = dNaN, dPhiDeg = dNaN, dLength = dNaN;
if (!bOutside) {
    // 20260904 ZJH HALCON 偏差（HTuple.h 确认）：HTuple 没有三个 const char* 的构造重载，
    // 逐个 Append 拼，与找圆同手法
    HalconCpp::HTuple htNames;
    htNames.Append("num_measures");
    htNames.Append("measure_transition");
    htNames.Append("min_score");
    HalconCpp::HTuple htValues;
    htValues.Append(static_cast<Hlong>(m_params.numMeasures()));
    htValues.Append(m_params.transition().toStdString().c_str());
    htValues.Append(m_params.minScore());
    // 20260904 ZJH MeasureLength1 是垂直于对象的搜索半长（= ROI 短轴），MeasureLength2 是沿对象切向的半宽。
    // 与卡尺 HMeasure 的 len1/len2 语义相反，签名与含义已在 HMetrologyModel.h 确认过再写的
    const Hlong nIndex = m_model.AddMetrologyObjectLineMeasure(dRowBegin, dColBegin, dRowEnd, dColEnd,
                                                              p.dLen2, m_params.measureWidth(), 1.0, m_params.threshold(), htNames, htValues);
    m_model.ApplyMetrologyModel(img);
    const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(nIndex, "all", "result_type", "all_param");
    if (htResult.Length() >= 4) {
        dR1 = htResult[0].D(); dC1 = htResult[1].D(); dR2 = htResult[2].D(); dC2 = htResult[3].D();
        // 20260904 ZJH 行向下为正，所以行差取负号再 atan2，与 rectOverlay 的 phi 约定一致；
        // 归一到 [-90,90]：一条直线的方向与它反向是同一条线，180° 翻转不该让判定窗口失效
        constexpr double kRadToDeg = 57.295779513082320876798154814105;   // 180/π，MSVC 默认不给 M_PI，不要 include <math.h> 靠它
        dPhiDeg = std::atan2(-(dR2 - dR1), dC2 - dC1) * kRadToDeg;
        if (dPhiDeg > 90.0)  dPhiDeg -= 180.0;
        if (dPhiDeg < -90.0) dPhiDeg += 180.0;
        dLength = std::hypot(dR2 - dR1, dC2 - dC1);
        abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline;
        seg.pts = {QPointF(dC1, dR1), QPointF(dC2, dR2)};
        ov.push_back(seg);                                   // 颜色在判定算出后再定，见下
        // 20260904 ZJH 量测点折线（青）：现场看得出哪一段没量到，照找圆 FindCircleTool.cpp:67-71
        HalconCpp::HTuple htMRow, htMCol;
        m_model.GetMetrologyObjectMeasures(nIndex, "all", &htMRow, &htMCol);
        abi::OverlayItem pts; pts.kind = abi::OverlayKind::Polyline; pts.color = abi::OverlayColor::Info;
        for (Hlong i = 0; i < htMRow.Length(); ++i) pts.pts.push_back(QPointF(htMCol[i].D(), htMRow[i].D()));
        if (pts.pts.size() >= 2) ov.push_back(pts);
    } else {
        ctx.strError = QStringLiteral("直线拟合失败（minScore=%1）").arg(m_params.minScore());
    }
}
// 20260905 ZJH 角度是循环量，不能用线性区间判：先算模 180 的角差再取到最近方向的那一侧
const double dDiff = angularDiffDeg(dPhiDeg, m_params.angleRef());   // NaN 传播：拟合失败时结果为 NaN
const bool bOk = !(std::isnan(dDiff)) && (m_params.angleTol() >= 1e9 || dDiff <= m_params.angleTol());
// 20260904 ZJH 拟合线段的颜色要等判定出来才知道：上面先 push 了 Info 色，这里回填
for (abi::OverlayItem& it : ov) if (it.kind == abi::OverlayKind::Polyline && it.pts.size() == 2) it.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
```

随后六个字段写表、组一条名为「角度」（`strUnit = "deg"`）的 `CheckItem`、写叠加与 `ok`，返回 `Ok`。`catch` 里除了填 `strError` 还要 `m_bModelReady = false`（模型状态不明就重建），与找圆一致。

- [ ] **Step 6: 跑测试确认通过**

```bash
cmake --build --preset debug --target quartz_tests
```

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestFitLine*"
```

Expected: `RESULT total=1 passed=1 failed=0`

- [ ] **Step 7: 全量回归 + 稳定性**

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1
```

Expected: `failed=0`（不断言 `total`）。连跑 3 遍。

- [ ] **Step 8: DEVLOG + 提交**

```bash
git add src/06检测工具/12拟合直线/FitLineParams.h src/06检测工具/12拟合直线/FitLineParams.cpp src/06检测工具/12拟合直线/FitLineTool.h src/06检测工具/12拟合直线/FitLineTool.cpp src/06检测工具/12拟合直线/Plugin.cpp src/06检测工具/12拟合直线/CMakeLists.txt src/06检测工具/CMakeLists.txt src/tests/TestFitLine.cpp src/tests/CMakeLists.txt src/tests/plugins/CMakeLists.txt DEVLOG.md
git diff --staged --stat
```

复核后提交（subject `feat(tools): 拟合直线算子，metrology 直线量测与角度判定`，正文末尾带 `Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>`）。

---

## Task 4: 几何运算 `quartz_tool_geocalc`

本工具**不吃图**，只读上游节点的几何输出做纯计算。因此它是全计划里唯一不碰 HALCON 的算子，测试可以完全用手工构造的 `ResultTable` 驱动，判据是精确数字而非近似。

**Files:**
- Create: `src/06检测工具/13几何运算/GeoCalcParams.h` `GeoCalcParams.cpp` `GeoCalcTool.h` `GeoCalcTool.cpp` `Plugin.cpp` `CMakeLists.txt`
- Modify: `src/06检测工具/CMakeLists.txt`（追加 `add_subdirectory(13几何运算)`）
- Test: `src/tests/TestGeoCalc.cpp`
- Modify: `src/tests/CMakeLists.txt`（追加 `TestGeoCalc.cpp`）
- Modify: `src/tests/plugins/CMakeLists.txt`（追加 `add_dependencies(quartz_tests quartz_tool_geocalc)`，见 C1 的四处接线）

**Interfaces:**
- Consumes: 共用写法 C2、C5、C6、C8。**C7 的骨架要改一处**——本工具不需要输入图，删掉 `hasImage` 检查那一行。
  上游字段约定（**任务 3 已产出，找圆与形状匹配天生符合**）：
  - `kind=点` → 读 `<节点>.row`、`<节点>.col`
  - `kind=圆` → 读 `<节点>.row`、`<节点>.col`、`<节点>.radius`
  - `kind=线` → 读 `<节点>.row1`、`<节点>.col1`、`<节点>.row2`、`<节点>.col2`
  键的分隔符是**点号**，用 `abi::ResultTable::keyOf(strNode, strField)` 拼，不要手写字符串拼接。
- Produces: `GeoCalc.value`（度量值）、`GeoCalc.row` `GeoCalc.col`（`measure=intersect` 时是交点，否则 NaN）、`GeoCalc.ok` `GeoCalc.items` `GeoCalc.overlay`。

**参数表**：

| key | 标签 | tier | group | type | 默认 | 取值 |
|---|---|---|---|---|---|---|
| `nodeA` | 元素 A 节点 | Field | 输入 | Text | 空 | 上游节点名 |
| `kindA` | 元素 A 类型 | Field | 输入 | Enum | `point` | 点`point`/线`line`/圆`circle` |
| `nodeB` | 元素 B 节点 | Field | 输入 | Text | 空 | 上游节点名 |
| `kindB` | 元素 B 类型 | Field | 输入 | Enum | `line` | 同上 |
| `measure` | 度量 | Field | 计算 | Enum | `distance` | 距离`distance`/夹角`angle`/交点`intersect`/垂距`signed`/同心度`concentric` |
| `valueMin` | 下限 | Judge | 判定 | Double | -1e9 | ±1e9 |
| `valueMax` | 上限 | Judge | 判定 | Double | 1e9 | ±1e9 |

**度量定义与类型要求**（照抄 spec §6，实现时逐条对齐）：

| `measure` | A / B 类型要求 | 定义 |
|---|---|---|
| `distance` | 点-点 / 点-线 / 点-圆 / **圆-线** / 线-线 / 圆-圆 | 点点为欧氏距离；点线为垂距的绝对值；点圆为 dist(点,心) − r（带符号，负值 = 点在圆内）；线线取 A 起点到 B 的垂距（两线不平行时该值无物理意义，但仍照算，由用户负责）；圆线为 \|点线垂距(心,线)\| − r（孔到边的距离，产线常测，可为负表示边穿过圆）；圆圆为 dist(心,心) − r1 − r2（**带符号，不取绝对值**：负值 = 两圆重叠；取 abs 会把重叠 −5 显示成间隙 +5，查最小间隙时假合格） |
| `angle` | 线-线 | 两方向向量夹角，归一到 [0°, 90°] |
| `intersect` | 线-线 | 无穷直线交点，写进 `row`/`col`。**这是点度量，没有测量标量**：`value` = **交点个数**（求到 = 1.0，平行或上游 NaN = NaN），`ok` = 是否求到交点，`valueMin`/`valueMax` 对本度量不参与判定（两参数 `strTip` 注明），`CheckItem` 名「交点个数」。成功时 `value` 不能是 NaN：`CheckItemPanel.cpp` 有条有意的防御规则 `bRowFail = !bOk || isnan(value)`（NaN 永不显示绿，防上游漏判），恒 NaN 会让成功的交点在面板上标红；1.0 既满足该不变量又不像 0.000 那样被误读成零值测量。平行判据写成 fail-closed 的 `!(\|叉积\| >= 1e-9)`，让 NaN 落进「无解」分支而不需要 isnan 特判 |
| `signed` | 点-线 | 带符号垂距（点在线的哪一侧） |
| `concentric` | 圆-圆 / 点-圆 | 两心距离（点视为半径 0 的圆） |

不满足类型要求的组合 → `BadInput`，`strError` 写明「度量 <名> 要求 A 为 <类型>、B 为 <类型>，实得 <A实类型>/<B实类型>」。

**三条错误路径的分档**（容易写混，明确下来）：

| 情形 | 状态 | 原因 |
|---|---|---|
| 上游键不存在（节点名写错、上游没跑） | `BadInput` | 接线错误，不是运行故障 |
| 上游键存在但值是 NaN（上游本轮拟合失败） | `Ok` + `value=NaN` + `ok=false` | 业务 NG，上游 NG 应当顺着传下来，不该升级成接线错误 |
| 几何上无解（平行线求交点） | `Ok` + `value=NaN` + `ok=false` | 业务 NG |

- [ ] **Step 1: 建目录与文件骨架，接进两个 CMakeLists**

```cmake
quartz_add_tool_plugin(quartz_tool_geocalc
    SOURCES GeoCalcParams.h GeoCalcParams.cpp GeoCalcTool.h GeoCalcTool.cpp Plugin.cpp)
```

父 `CMakeLists.txt` 追加 `add_subdirectory(13几何运算)`；`src/tests/CMakeLists.txt` 追加 `TestGeoCalc.cpp`；`src/tests/plugins/CMakeLists.txt` 追加 `add_dependencies(quartz_tests quartz_tool_geocalc)`（C1 的第四处接线，漏了它单独编 quartz_tests 不带新 DLL）。
`GeoCalcTool.h` 按 C6：`staticTypeName()` 返回 `"GeoCalc"`、`displayName()` 返回 `"几何运算"`、`category()` 返回 `"测量"`，私有成员只有 `GeoCalcParams m_params;`。**头文件不需要 `#include <HalconCpp.h>`**（本工具不碰 HALCON），但 `ITool.h` 链上可能已经带进来了，按实际编译结果决定。

- [ ] **Step 2: 写失败的测试**

`src/tests/TestGeoCalc.cpp`：

```cpp
// 20260904 ZJH 几何运算：手工构造上游结果表（不吃图、不碰 HALCON），判据是精确数字。
// 点到线距离 50；两线夹角 45°；交点；平行线无交点判 NG；上游 NaN 顺传 NG；缺键 BadInput；
// 类型不匹配 BadInput；load(save()) 恒等
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <cmath>
#include <limits>
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
std::unique_ptr<ITool> loadGeoCalc(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("GeoCalc"));
}
// 20260904 ZJH 上游「找圆」：圆心 (100,100) 半径 20。既能当点用（读 row/col），也能当圆用（再读 radius）
void putCircle(ResultTable& t, const char* szNode, double dRow, double dCol, double dRadius) {
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("row"), {dRow});
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("col"), {dCol});
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("radius"), {dRadius});
}
// 20260904 ZJH 上游「拟合直线」：两端点
void putLine(ResultTable& t, const char* szNode, double dR1, double dC1, double dR2, double dC2) {
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("row1"), {dR1});
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("col1"), {dC1});
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("row2"), {dR2});
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("col2"), {dC2});
}
}
TEST_CASE("几何运算: 点线距离/夹角/交点、平行无解判 NG、上游 NaN 顺传、缺键与类型不匹配 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadGeoCalc(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "GeoCalc");
    CHECK(pTool->category() == "测量");
    ResultTable table;
    putCircle(table, "找圆", 100.0, 100.0, 20.0);
    putLine(table, "拟合线", 150.0, 0.0, 150.0, 200.0);        // 行 150 的水平线
    putLine(table, "斜线", 0.0, 0.0, 200.0, 200.0);            // 45° 斜线
    putLine(table, "平行线", 170.0, 0.0, 170.0, 200.0);        // 与「拟合线」平行
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "几何";
    ParamSet ps;
    // 20260904 ZJH 点(100,100) 到行 150 水平线的垂距正好 50，无浮点余量问题
    ps.set("nodeA", QStringLiteral("找圆")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("拟合线")); ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("distance"));
    ps.set("valueMin", 49.0); ps.set("valueMax", 51.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(50.0).epsilon(1e-9));
    CHECK(table.scalar("几何.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("几何.items"));
    REQUIRE(items.size() == 1);
    // 20260904 ZJH 圆心到线距离：|50 - 20| = 30，验证 kindA=circle 确实多读了 radius
    ps.set("kindA", QStringLiteral("circle")); ps.set("kindB", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("找圆"));
    ps.set("measure", QStringLiteral("concentric"));
    ps.set("valueMin", -1e9); ps.set("valueMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(0.0).scale(1.0));   // 自己跟自己同心
    // 20260904 ZJH 水平线与 45° 斜线的夹角正好 45°
    ps.set("nodeA", QStringLiteral("拟合线")); ps.set("kindA", QStringLiteral("line"));
    ps.set("nodeB", QStringLiteral("斜线"));   ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("angle"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(45.0).epsilon(1e-6));
    // 20260904 ZJH 交点：行 150 水平线与 45° 斜线交于 (150,150)
    ps.set("measure", QStringLiteral("intersect"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.row")[0].toDouble() == doctest::Approx(150.0).epsilon(1e-6));
    CHECK(table.scalar("几何.col")[0].toDouble() == doctest::Approx(150.0).epsilon(1e-6));
    // 20260904 ZJH 平行线求交点：几何无解 → NaN + 不通过，但状态仍是 Ok（业务 NG 不是故障）
    ps.set("nodeB", QStringLiteral("平行线"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("几何.row")[0].toDouble()));
    CHECK_FALSE(table.scalar("几何.ok")[0].toBool());
    // 20260904 ZJH 上游本轮拟合失败（键在、值是 NaN）：NG 顺着传下来，不升级成 BadInput
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    putLine(table, "坏线", dNaN, dNaN, dNaN, dNaN);
    ps.set("nodeB", QStringLiteral("坏线")); ps.set("measure", QStringLiteral("angle"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("几何.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("几何.ok")[0].toBool());
    // 20260904 ZJH 节点名写错：键不存在 → BadInput，strError 指名缺哪个键
    ps.set("nodeB", QStringLiteral("不存在的节点"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains("不存在的节点"));
    // 20260904 ZJH 类型不匹配：夹角要求两条线，给了点 → BadInput
    ps.set("nodeB", QStringLiteral("找圆")); ps.set("kindB", QStringLiteral("point"));
    ps.set("measure", QStringLiteral("angle"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("GeoCalc");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
```

- [ ] **Step 3: 跑测试确认它失败**

```bash
cmake --build --preset debug --target quartz_tests
```

Expected: 编译失败或 `REQUIRE(pTool)` 失败。必须实际看到失败输出。

- [ ] **Step 4: 实现 `GeoCalcParams.cpp`**

按 C5 + 上面的参数表。全是 `Text`/`Enum`/`Double`，没有 ROI。

- [ ] **Step 5: 实现 `GeoCalcTool.cpp`**

元素读取（放在文件内匿名命名空间）：

```cpp
// 20260904 ZJH 一个几何元素的统一表示：点只用 dRow/dCol；圆多一个 dRadius；线用四个端点坐标。
// 三种形态塞一个结构而不是继承体系——这是纯数据，虚函数只会让调用点变复杂
struct GeoElem {
    QString strKind;
    double  dRow = 0, dCol = 0, dRadius = 0;                     // point / circle
    double  dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0;                  // line
};
// 20260904 ZJH 缺键返回 false（→ BadInput，接线错误）；键在但值是 NaN 返回 true 并把 NaN 带出去
//（→ 业务 NG 顺传）。两者分档的理由见任务说明的错误路径表
bool readOne(const abi::ResultTable& table, const QString& strNode, const QString& strField, double* pOut, QString* pErr) {
    const QString strKey = abi::ResultTable::keyOf(strNode, strField);
    if (!table.hasScalar(strKey)) { *pErr = QStringLiteral("上游缺字段：%1").arg(strKey); return false; }
    const QVariantList lst = table.scalar(strKey);
    if (lst.isEmpty()) { *pErr = QStringLiteral("上游字段为空：%1").arg(strKey); return false; }
    *pOut = lst[0].toDouble();
    return true;
}
bool readElem(const abi::ResultTable& table, const QString& strNode, const QString& strKind, GeoElem* pOut, QString* pErr) {
    pOut->strKind = strKind;
    if (strKind == QStringLiteral("line"))
        return readOne(table, strNode, QStringLiteral("row1"), &pOut->dR1, pErr)
            && readOne(table, strNode, QStringLiteral("col1"), &pOut->dC1, pErr)
            && readOne(table, strNode, QStringLiteral("row2"), &pOut->dR2, pErr)
            && readOne(table, strNode, QStringLiteral("col2"), &pOut->dC2, pErr);
    if (!readOne(table, strNode, QStringLiteral("row"), &pOut->dRow, pErr)) return false;
    if (!readOne(table, strNode, QStringLiteral("col"), &pOut->dCol, pErr)) return false;
    // 20260904 ZJH 点视为半径 0 的圆：同心度等度量对两者可以走同一条公式，不必分支
    if (strKind == QStringLiteral("circle")) return readOne(table, strNode, QStringLiteral("radius"), &pOut->dRadius, pErr);
    pOut->dRadius = 0.0;
    return true;
}
// 20260904 ZJH 点到无穷直线的带符号垂距：叉积除以线长。线退化成一点（长度 0）时返回 NaN 而不是除零
double signedDistToLine(double dRow, double dCol, const GeoElem& line) {
    const double dDR = line.dR2 - line.dR1, dDC = line.dC2 - line.dC1;
    const double dLen = std::hypot(dDR, dDC);
    if (!(dLen > 1e-12)) return std::numeric_limits<double>::quiet_NaN();
    return ((dCol - line.dC1) * dDR - (dRow - line.dR1) * dDC) / dLen;
}
```

`run()`（**没有 `hasImage` 检查**，其余按 C7）：

```cpp
abi::ToolStatus GeoCalcTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dNaN});
    GeoElem a, b;
    if (!readElem(table, m_params.nodeA(), m_params.kindA(), &a, &ctx.strError)) return abi::ToolStatus::BadInput;
    if (!readElem(table, m_params.nodeB(), m_params.kindB(), &b, &ctx.strError)) return abi::ToolStatus::BadInput;
    const QString strM = m_params.measure();
    // 20260904 ZJH 类型要求先查，查不过是接线错误（BadInput），不是业务 NG——
    // 现场把「点」接到要求「线」的口上，应该立刻看到一条说得清的错误，而不是一个永远 NG 的节点
    auto typeErr = [&](const char* szWantA, const char* szWantB) {
        ctx.strError = QStringLiteral("度量 %1 要求 A 为 %2、B 为 %3，实得 %4/%5")
                           .arg(strM, QString::fromUtf8(szWantA), QString::fromUtf8(szWantB), a.strKind, b.strKind);
        return abi::ToolStatus::BadInput;
    };
    double dValue = dNaN, dRow = dNaN, dCol = dNaN;
    if (strM == QStringLiteral("angle") || strM == QStringLiteral("intersect")) {
        if (a.strKind != QStringLiteral("line") || b.strKind != QStringLiteral("line")) return typeErr("line", "line");
        /* …夹角：两方向向量单位化后取 |点积| 的 acos，转度，归一到 [0,90]；
             交点：解二元一次方程，叉积绝对值 < 1e-9 视为平行 → 全 NaN… */
    } else if (strM == QStringLiteral("signed")) {
        if (b.strKind != QStringLiteral("line") || a.strKind == QStringLiteral("line")) return typeErr("point/circle", "line");
        dValue = signedDistToLine(a.dRow, a.dCol, b);
    } else if (strM == QStringLiteral("concentric")) {
        if (a.strKind == QStringLiteral("line") || b.strKind == QStringLiteral("line")) return typeErr("point/circle", "point/circle");
        dValue = std::hypot(b.dRow - a.dRow, b.dCol - a.dCol);
    } else {   // distance
        /* …按 A/B 的类型组合分派：点点、点线、点圆、线线、圆圆，公式见任务说明的度量表… */
    }
    const bool bOk = abi::CheckItem::inRange(dValue, m_params.valueMin(), m_params.valueMax());
    /* …写 value/row/col、组一条名为「度量」的 CheckItem、画叠加（两个元素 + 度量本身）、写 ok… */
    return abi::ToolStatus::Ok;
}
```

**注意**：`angle` 与 `intersect` 分支里，若上游端点是 NaN，所有算术自然产生 NaN，`inRange` 对 NaN 返回 false——**不要为 NaN 单独写分支**，让它自然传播即可。这正是测试里「上游 NaN 顺传」那一条要验的。

叠加：`kind=线` 画 Polyline 两端点，`kind=圆` 画 Circle，`kind=点` 画一个小十字（Polyline 两段）；`measure=distance/signed` 再画一条连接线段，`intersect` 在交点画十字。

- [ ] **Step 6: 跑测试确认通过**

```bash
cmake --build --preset debug --target quartz_tests
```

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestGeoCalc*"
```

Expected: `RESULT total=1 passed=1 failed=0`

- [ ] **Step 7: 全量回归 + 稳定性**

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1
```

Expected: `failed=0`（不断言 `total`）。连跑 3 遍。

- [ ] **Step 8: DEVLOG + 提交**

```bash
git add src/06检测工具/13几何运算/GeoCalcParams.h src/06检测工具/13几何运算/GeoCalcParams.cpp src/06检测工具/13几何运算/GeoCalcTool.h src/06检测工具/13几何运算/GeoCalcTool.cpp src/06检测工具/13几何运算/Plugin.cpp src/06检测工具/13几何运算/CMakeLists.txt src/06检测工具/CMakeLists.txt src/tests/TestGeoCalc.cpp src/tests/CMakeLists.txt src/tests/plugins/CMakeLists.txt DEVLOG.md
git diff --staged --stat
```

复核后提交（subject `feat(tools): 几何运算算子，五种度量与三档错误路径`）。

---

## Task 5: 一维码 `quartz_tool_barcode`

**Files:**
- Create: `src/06检测工具/14一维码/BarCodeParams.h` `BarCodeParams.cpp` `BarCodeTool.h` `BarCodeTool.cpp` `Plugin.cpp` `CMakeLists.txt`
- Modify: `src/06检测工具/CMakeLists.txt`（追加 `add_subdirectory(14一维码)`）
- Test: `src/tests/TestBarCode.cpp`
- Modify: `src/tests/CMakeLists.txt`（追加 `TestBarCode.cpp`）
- Modify: `src/tests/plugins/CMakeLists.txt`（追加 `add_dependencies(quartz_tests quartz_tool_barcode)`，见 C1 的四处接线）

**Interfaces:**
- Consumes: 共用写法 C2、C3、C5、C6、C7、C8。ROI 只有 `rect1` 一种形状（条码框是轴对齐矩形；条码本身可以是斜的，`find_bar_code` 自己会找方向）。
  ROI 变换仍要过基准系：`rect1` 折成 `rect2`（照 C4 里 `placeRoi` 的 `else` 分支），因为基准系带旋转时轴对齐框会变成旋转框。
- Produces: `BarCode.text`（首个码文，QString）、`BarCode.texts`（全部码文，QVariantList）、`BarCode.codeType`（QString）、`BarCode.count`（double）、`BarCode.ok` `BarCode.items` `BarCode.overlay`。

**参数表**：

| key | 标签 | tier | group | type | 默认 | 取值 |
|---|---|---|---|---|---|---|
| `roi` | 读码区域 | Field | 区域 | Roi（`rect1`） | r1=0,c1=0,r2=479,c2=639 | 缺省覆盖整幅常见分辨率 |
| `codeType` | 码制 | Field | 解码 | Enum | `auto` | `auto`/`Code 128`/`Code 39`/`EAN-13`/`EAN-8`/`UPC-A`/`2/5 Interleaved`/`Codabar` |
| `elementSizeMin` | 最小模块宽 | Field | 解码 | Double | 1.5 | 1/50 |
| `timeoutMs` | 解码超时 | Field | 解码 | Int | 100 | 1/5000 |
| `expectText` | 比对文本 | Judge | 判定 | Text | 空 | 非空时要求首个码文与之相等 |
| `imageFrom` | 输入图键 | Expert | 输入 | Text | `图像源.image` | — |
| `countMin` | 个数下限 | Judge | 判定 | Double | 1 | ±1e9 |
| `countMax` | 个数上限 | Judge | 判定 | Double | 1e9 | ±1e9 |

**超时按业务 NG 不按故障**：读不到码在产线上是正常的 NG（来料没贴标、标签脏了），不是设备故障。`set_bar_code_param(handle,'timeout',ms)` 超时后 `find_bar_code` 返回空结果，走 `count=0` → 判不合格，状态仍是 `Ok`。

**`codeType=auto` 的落法**：HALCON 的 `find_bar_code` 的 `CodeType` 入参传 `'auto'` 表示试所有已知码制。`auto` 慢于指定码制，但对现场调试友好，故作默认。

- [ ] **Step 1: 建目录与文件骨架，接进两个 CMakeLists**

```cmake
quartz_add_tool_plugin(quartz_tool_barcode
    SOURCES BarCodeParams.h BarCodeParams.cpp BarCodeTool.h BarCodeTool.cpp Plugin.cpp)
```

父 `CMakeLists.txt` 追加 `add_subdirectory(14一维码)`；`src/tests/CMakeLists.txt` 追加 `TestBarCode.cpp`；`src/tests/plugins/CMakeLists.txt` 追加 `add_dependencies(quartz_tests quartz_tool_barcode)`（C1 的第四处接线，漏了它单独编 quartz_tests 不带新 DLL）。
`BarCodeTool.h` 按 C6：`staticTypeName()` 返回 `"BarCode"`、`displayName()` 返回 `"一维码"`、`category()` 返回 `"追溯"`。
成员除 `BarCodeParams m_params;` 外加 `HalconCpp::HBarCode m_model;` 与 `bool m_bModelReady = false;`——句柄按 `codeType` 无关地复用，参数每轮 `SetBarCodeParam` 下发。

- [ ] **Step 2: 写失败的测试**

用 HALCON 自带示例图，路径经 `abi::expandEnv` 解 `${HALCONEXAMPLES}`。

`src/tests/TestBarCode.cpp`：

```cpp
// 20260904 ZJH 一维码：HALCON 自带 Code 128 示例图 → 至少读到 1 个码、码文非空、codeType 正确；
// 比对文本不符判 NG；空白图读不到码判 NG（状态仍 Ok）；无输入图 BadInput；load(save()) 恒等
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadBarCode(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("BarCode"));
}
}
TEST_CASE("一维码: 示例图解码、比对文本、读不到码判 NG、无输入图 BadInput、load(save()) 恒等") {
    // 20260904 ZJH 示例图缺失要响亮地失败，不能静默跳过——静默跳过等于这条用例常年不跑却一直显示绿
    const QString strImg = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/barcode/code128/code12801.png"));
    REQUIRE_MESSAGE(QFileInfo::exists(strImg), "HALCON 示例图缺失，检查 HALCONEXAMPLES 环境变量: " << strImg.toStdString());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBarCode(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "BarCode");
    CHECK(pTool->category() == "追溯");
    HImage img; img.ReadImage(strImg.toStdString().c_str());
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "读码";
    ParamSet ps;
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", static_cast<double>(img.Height() - 1)}, {"c2", static_cast<double>(img.Width() - 1)}});
    ps.set("codeType", QStringLiteral("Code 128"));
    ps.set("countMin", 1.0); ps.set("countMax", 1e9);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);
    const QString strDecoded = table.scalar("读码.text")[0].toString();
    CHECK_FALSE(strDecoded.isEmpty());
    CHECK(table.scalar("读码.codeType")[0].toString() == "Code 128");
    CHECK(table.scalar("读码.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("读码.overlay")).size() >= 1);
    // 20260904 ZJH 比对文本给一个必然不符的值：判不合格，但状态仍是 Ok
    ps.set("expectText", QStringLiteral("__绝不可能的码文__"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("读码.ok")[0].toBool());
    // 20260904 ZJH 空白图：读不到码 → count=0、text 空、不通过，状态仍是 Ok（业务 NG 不是设备故障）
    ps.set("expectText", QString());
    REQUIRE(pTool->applyParams(ps, &strErr));
    HImage blank; blank.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", blank);
    ps.set("roi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(0.0));
    CHECK(table.scalar("读码.text")[0].toString().isEmpty());
    CHECK_FALSE(table.scalar("读码.ok")[0].toBool());
    // 20260904 ZJH 无输入图：BadInput 且 strError 指名缺哪个键
    ResultTable empty;
    RunContext rc2; rc2.pTable = &empty;
    ToolContext ctx2(rc2); ctx2.strNode = "读码";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    CHECK(ctx2.strError.contains("图像源.image"));
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("BarCode");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
```

**测试强化（GREEN 之后必做）**：第一次跑通后，把实际解码出的字符串从测试输出里取出来，把 `CHECK_FALSE(strDecoded.isEmpty())` 升级成精确断言 `CHECK(strDecoded == "<实际码文>")`，并在该行加一条注释说明这是从 HALCON 示例图实测钉下的值。非空断言只能防「完全没读到」，钉死值才能防「读成了别的」。

- [ ] **Step 3: 跑测试确认它失败**

```bash
cmake --build --preset debug --target quartz_tests
```

Expected: 编译失败或 `REQUIRE(pTool)` 失败。必须实际看到失败输出。

- [ ] **Step 4: 实现 `BarCodeParams.cpp`**

按 C5 + 上面的参数表。`roi` 的 `lstEnumText = {QStringLiteral("rect1")}`。

- [ ] **Step 5: 实现 `BarCodeTool.cpp`**

`outputFields()`：

```cpp
QVector<abi::FieldDesc> BarCodeTool::outputFields() const {
    return {field("text", "码文", QMetaType::QString), field("texts", "全部码文", QMetaType::QVariantList, "", true),
            field("codeType", "码制", QMetaType::QString), field("count", "个数", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
```

`run()` 的 `try` 内：

```cpp
// 20260904 ZJH 句柄只建一次：CreateBarCodeModel 的开销远大于 SetBarCodeParam，
// 而参数每轮都可能被属性表热改，所以建模型缓存、参数每轮下发
if (!m_bModelReady) { m_model.CreateBarCodeModel(HalconCpp::HTuple(), HalconCpp::HTuple()); m_bModelReady = true; }
// 20260904 ZJH 先查 HBarCode.h：SetBarCodeParam 的重载（单参数 vs HTuple 名值对）与
// FindBarCode 的出参形式（返回值给什么、CodeType 是入参还是出参）都要确认后再写
m_model.SetBarCodeParam("element_size_min", m_params.elementSizeMin());
m_model.SetBarCodeParam("timeout", static_cast<Hlong>(m_params.timeoutMs()));
const HalconCpp::HImage roiImg = img.ReduceDomain(roiRegion(p));
HalconCpp::HTuple htDecoded;
const HalconCpp::HXLDCont symbols = m_model.FindBarCode(roiImg, m_params.codeType().toStdString().c_str(), &htDecoded);
```

随后：`count = htDecoded.Length()`；`text` 取第 0 个（空则空串）；`texts` 逐个转 `QString` 装 `QVariantList`；`codeType` 直接回填参数值（`auto` 时应改为从结果查询实际码制——**先查 `HBarCode.h` 有无 `GetBarCodeResult("all","decoded_types")` 一类接口**，有就用实际值，没有就回填参数值并在注释里写明这个限制）。

判定两项：`count` 的 `inRange`；`expectText` 非空时加一条「码文比对」的 `CheckItem`（`dValue` 用 1/0 表示相等与否，**`dMin=1`、`dMax=1e9`**——上限走既有哨兵约定在面板显示成「—」，整行读作「码文比对 1.000 ≥1 ✓」；不要写 `dMin=dMax=1`，那会显示成不可读的「1.000–1.000」，Ruling 29）。

叠加：ROI 框 + 每个符号的 XLD 轮廓（`symbols` 逐个取轮廓点，照找圆里 `GetMetrologyObjectMeasures` 组 Polyline 的手法；**先查 `HXLDCont.h` 的 `GetContourXld` 出参形式**）。

- [ ] **Step 6: 跑测试确认通过，并把码文钉死**

```bash
cmake --build --preset debug --target quartz_tests
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestBarCode*"
```

Expected: `RESULT total=1 passed=1 failed=0`。然后按 Step 2 末尾的「测试强化」把实际码文钉进断言，再跑一遍。

- [ ] **Step 7: 全量回归 + 稳定性**

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1
```

Expected: `failed=0`（不断言 `total`）。连跑 3 遍。

- [ ] **Step 8: DEVLOG + 提交**

```bash
git add src/06检测工具/14一维码/BarCodeParams.h src/06检测工具/14一维码/BarCodeParams.cpp src/06检测工具/14一维码/BarCodeTool.h src/06检测工具/14一维码/BarCodeTool.cpp src/06检测工具/14一维码/Plugin.cpp src/06检测工具/14一维码/CMakeLists.txt src/06检测工具/CMakeLists.txt src/tests/TestBarCode.cpp src/tests/CMakeLists.txt src/tests/plugins/CMakeLists.txt DEVLOG.md
git diff --staged --stat
```

复核后提交（subject `feat(tools): 一维码算子，超时与读不到码按业务 NG`）。

---

## Task 6: 二维码 `quartz_tool_datacode`

**Files:**
- Create: `src/06检测工具/15二维码/DataCodeParams.h` `DataCodeParams.cpp` `DataCodeTool.h` `DataCodeTool.cpp` `Plugin.cpp` `CMakeLists.txt`
- Modify: `src/06检测工具/CMakeLists.txt`（追加 `add_subdirectory(15二维码)`）
- Test: `src/tests/TestDataCode.cpp`
- Modify: `src/tests/CMakeLists.txt`（追加 `TestDataCode.cpp`）
- Modify: `src/tests/plugins/CMakeLists.txt`（追加 `add_dependencies(quartz_tests quartz_tool_datacode)`，见 C1 的四处接线）

**Interfaces:**
- Consumes: 共用写法 C2、C3、C5、C6、C7、C8；ROI 只有 `rect1`，变换同任务 5。
- Produces: `DataCode.text` `DataCode.texts` `DataCode.codeType` `DataCode.count` `DataCode.ok` `DataCode.items` `DataCode.overlay`——**输出字段与任务 5 逐一同名**，让下游（存图命名、PLC 写、追溯汇总）不必区分一维还是二维。

**与任务 5 分成两个 DLL 的理由**：`HBarCode` 与 `HDataCode2D` 的 API 与参数完全不相交（前者有 `element_size_min`、码制列表；后者有符号尺寸、模块大小、`polarity`、识别档位）。合并会让参数表长一倍且永远有一半是灰的。基恩士 VS 也是分开的两个工具。

**参数表**：

| key | 标签 | tier | group | type | 默认 | 取值 |
|---|---|---|---|---|---|---|
| `roi` | 读码区域 | Field | 区域 | Roi（`rect1`） | r1=0,c1=0,r2=479,c2=639 | — |
| `codeType` | 类型 | Field | 解码 | Enum | `Data Matrix ECC 200` | `Data Matrix ECC 200`/`QR Code`/`Micro QR Code`/`PDF417`/`Aztec Code` |
| `preset` | 识别档位 | Field | 解码 | Enum | `standard_recognition` | `standard_recognition`/`enhanced_recognition`/`maximum_recognition` |
| `polarity` | 极性 | Field | 解码 | Enum | `any` | `any`/`dark_on_light`/`light_on_dark` |
| `timeoutMs` | 解码超时 | Field | 解码 | Int | 200 | 1/5000 |
| `expectText` | 比对文本 | Judge | 判定 | Text | 空 | — |
| `imageFrom` | 输入图键 | Expert | 输入 | Text | `图像源.image` | — |
| `countMin` | 个数下限 | Judge | 判定 | Double | 1 | ±1e9 |
| `countMax` | 个数上限 | Judge | 判定 | Double | 1e9 | ±1e9 |

`preset` 是以速度换识别率：`standard` 最快、`maximum` 最能啃脏码。默认给 `standard`，现场读不出来再往上调——反过来（默认 `maximum`）会让节拍在没人察觉的情况下变慢。

**`codeType` 改了必须重建句柄**：`create_data_code_2d_model` 的类型是建模时定死的，不像一维码可以运行时换。所以缓存句柄时要记住上次的 `codeType`，不一致就重建：

```cpp
private:
    DataCodeParams              m_params;
    HalconCpp::HDataCode2D      m_model;
    bool                        m_bModelReady = false;
    QString                     m_strModelType;      // 20260904 ZJH 建模时的类型：与当前参数不一致就得重建句柄
```

- [ ] **Step 1: 建目录与文件骨架，接进两个 CMakeLists**

```cmake
quartz_add_tool_plugin(quartz_tool_datacode
    SOURCES DataCodeParams.h DataCodeParams.cpp DataCodeTool.h DataCodeTool.cpp Plugin.cpp)
```

父 `CMakeLists.txt` 追加 `add_subdirectory(15二维码)`；`src/tests/CMakeLists.txt` 追加 `TestDataCode.cpp`；`src/tests/plugins/CMakeLists.txt` 追加 `add_dependencies(quartz_tests quartz_tool_datacode)`（C1 的第四处接线，漏了它单独编 quartz_tests 不带新 DLL）。
`DataCodeTool.h` 按 C6 + 上面的私有成员：`staticTypeName()` 返回 `"DataCode"`、`displayName()` 返回 `"二维码"`、`category()` 返回 `"追溯"`。

- [ ] **Step 2: 写失败的测试**

**把任务 5 的 `TestBarCode.cpp` 完整转写一份**（不是引用、不是缩写——本文件要能独立读懂），只改这三处：

1. 示例图路径 → `${HALCONEXAMPLES}/images/datacode/ecc200/ecc200_cpu_001.png`
2. `registry.create` 与 `loadBarCode` 里的类型名 → `"DataCode"`（辅助函数一并改名 `loadDataCode`）
3. `codeType` 参数 → `"Data Matrix ECC 200"`，对应断言改成 `CHECK(table.scalar("读码.codeType")[0].toString() == "Data Matrix ECC 200")`

其余每一行——示例图存在性的 `REQUIRE_MESSAGE`、`ReadImage`、`ResultTable`/`RunContext`/`ToolContext` 的搭建、ROI 的整幅覆盖、`count >= 1`、码文非空、叠加非空——都照原样写出来。

额外加一条任务 5 没有的用例——**切换 `codeType` 后句柄重建**：

```cpp
// 20260904 ZJH create_data_code_2d_model 的类型是建模时定死的，运行时换不了。
// 把类型切到 QR Code 再切回来，都必须能正常工作——句柄没重建的话第二次会拿着 QR 模型去读 DataMatrix，
// 表现为「参数改回去了但就是读不出来」，是最难查的一类现场问题
ps.set("codeType", QStringLiteral("QR Code"));
REQUIRE(pTool->applyParams(ps, &strErr));
CHECK(pTool->run(ctx) == ToolStatus::Ok);
CHECK(table.scalar("读码.count")[0].toDouble() == doctest::Approx(0.0));   // DataMatrix 图上读不到 QR
ps.set("codeType", QStringLiteral("Data Matrix ECC 200"));
REQUIRE(pTool->applyParams(ps, &strErr));
CHECK(pTool->run(ctx) == ToolStatus::Ok);
CHECK(table.scalar("读码.count")[0].toDouble() >= 1.0);                    // 切回来必须又能读到
```

其余（比对文本、空白图、无输入图、`load(save())`）与任务 5 同构，逐条写出，不要写「同任务 5」。

- [ ] **Step 3: 跑测试确认它失败**

```bash
cmake --build --preset debug --target quartz_tests
```

Expected: 编译失败或 `REQUIRE(pTool)` 失败。必须实际看到失败输出。

- [ ] **Step 4: 实现 `DataCodeParams.cpp`**

按 C5 + 上面的参数表。

- [ ] **Step 5: 实现 `DataCodeTool.cpp`**

`outputFields()` 与任务 5 逐字相同（`text` / `texts` / `codeType` / `count` + 三个约定字段）。

`run()` 的 `try` 内：

```cpp
// 20260904 ZJH 类型变了必须重建：create_data_code_2d_model 建模时定死类型，
// 运行时 set_data_code_2d_param 换不了。不重建的表现是「参数改回去了但就是读不出来」
if (!m_bModelReady || m_strModelType != m_params.codeType()) {
    m_model.CreateDataCode2dModel(m_params.codeType().toStdString().c_str(), HalconCpp::HTuple(), HalconCpp::HTuple());
    m_strModelType = m_params.codeType(); m_bModelReady = true;
}
// 20260904 ZJH 先查 HDataCode2D.h：SetDataCode2dParam 的重载、default_parameters 的取值名、
// FindDataCode2d 的出参个数与顺序（符号 XLD、结果句柄、解码字符串）都要确认后再写
m_model.SetDataCode2dParam("default_parameters", m_params.preset().toStdString().c_str());
// 20260905 ZJH polarity 必须无条件下发，包括 "any"：standard_recognition 档的隐式默认是 dark_on_light 不是 any，
// "any 时跳过"等于强制深底浅码，浅底深码的现场永远读不到（Task 6 实测 + set_data_code_2d_param.html 确认）
m_model.SetDataCode2dParam("polarity", m_params.polarity().toStdString().c_str());
m_model.SetDataCode2dParam("timeout", static_cast<Hlong>(m_params.timeoutMs()));
const HalconCpp::HImage roiImg = img.ReduceDomain(roiRegion(p));
HalconCpp::HTuple htHandles, htDecoded;
// 20260905 ZJH 不能传空参数：find_data_code_2d 的 stop_after_result_num 缺省是 1，只找一个符号就停，
// 与多码用例矛盾（find_data_code_2d.html 明文）。显式给一个远大于任何合理 countMax 的上限，判定仍由 countMax 决定
constexpr Hlong kMaxSymbols = 1000;   // 上限不是判定阈值，暴露成参数属 YAGNI
const HalconCpp::HXLDCont symbols = m_model.FindDataCode2d(roiImg, HalconCpp::HTuple("stop_after_result_num"), HalconCpp::HTuple(kMaxSymbols), &htHandles, &htDecoded);
```

随后与任务 5 同样地填 `count`/`text`/`texts`/`codeType`、两项判定、ROI 框 + 符号轮廓叠加。`catch` 里除填 `strError` 外把 `m_bModelReady = false`（句柄状态不明就重建）。

- [ ] **Step 6: 跑测试确认通过，并把码文钉死**

```bash
cmake --build --preset debug --target quartz_tests
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestDataCode*"
```

Expected: `RESULT total=1 passed=1 failed=0`。跑通后把实测码文钉进精确断言，再跑一遍。

- [ ] **Step 7: 全量回归 + 稳定性**

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1
```

Expected: `failed=0`（不断言 `total`）。连跑 3 遍。

- [ ] **Step 8: DEVLOG + 提交**

```bash
git add src/06检测工具/15二维码/DataCodeParams.h src/06检测工具/15二维码/DataCodeParams.cpp src/06检测工具/15二维码/DataCodeTool.h src/06检测工具/15二维码/DataCodeTool.cpp src/06检测工具/15二维码/Plugin.cpp src/06检测工具/15二维码/CMakeLists.txt src/06检测工具/CMakeLists.txt src/tests/TestDataCode.cpp src/tests/CMakeLists.txt src/tests/plugins/CMakeLists.txt DEVLOG.md
git diff --staged --stat
```

复核后提交（subject `feat(tools): 二维码算子，类型切换重建句柄`）。

---

## Task 7: OCR `quartz_tool_ocr`

**Files:**
- Create: `src/06检测工具/16OCR/OcrParams.h` `OcrParams.cpp` `OcrTool.h` `OcrTool.cpp` `Plugin.cpp` `CMakeLists.txt`
- Modify: `src/06检测工具/CMakeLists.txt`（追加 `add_subdirectory(16OCR)`）
- Test: `src/tests/TestOcr.cpp`
- Modify: `src/tests/CMakeLists.txt`（追加 `TestOcr.cpp`）
- Modify: `src/tests/plugins/CMakeLists.txt`（追加 `add_dependencies(quartz_tests quartz_tool_ocr)`，见 C1 的四处接线）

**Interfaces:**
- Consumes: 共用写法 C2、C3、C5、C6、C7、C8；ROI 只有 `rect1`，变换同任务 5。
- Produces: `Ocr.text`（识别文本）、`Ocr.confidence`（全字符最小置信度）、`Ocr.charCount`（double）、`Ocr.rejectCount`（double，被剔除的拒识段数，Ruling 32）、`Ocr.ok` `Ocr.items` `Ocr.overlay`。

**参数表**：

| key | 标签 | tier | group | type | 默认 | 取值 |
|---|---|---|---|---|---|---|
| `roi` | 识别区域 | Field | 区域 | Roi（`rect1`） | r1=0,c1=0,r2=479,c2=639 | — |
| `font` | 字体 | Field | 识别 | Enum | `Universal_0-9A-Z_Rej.occ` | 见下表 |
| `polarity` | 字符极性 | Field | 分割 | Enum | `dark` | 暗字`dark`/亮字`bright` |
| `threshold` | 分割阈值 | Field | 分割 | Double | 128 | 0/255 |
| `closeWidth` | 闭运算核宽 | Field | 分割 | Int | **1** | 1/50 | 点阵/喷码字体设 5~9 把点连成字符；连续印刷字体保持 1（惰性），Ruling 33 |
| `closeHeight` | 闭运算核高 | Field | 分割 | Int | **1** | 1/50 | 同上 |
| `ignoreReject` | 忽略拒识段 | Field | 识别 | Bool | true | — | reject 占位符 `chr(26)` 按分类器语义是「分割出但不是字符」：为 true 时从 `text`/`charCount` 剔除、不参与 `confidence` 的 min，数量出 `rejectCount`；为 false 保留原始串，Ruling 32 |
| `charWidthMin` | 字符最小宽 | Field | 分割 | Double | 3 | 1/500 |
| `charWidthMax` | 字符最大宽 | Field | 分割 | Double | 200 | 1/500 |
| `charHeightMin` | 字符最小高 | Field | 分割 | Double | 5 | 1/500 |
| `charHeightMax` | 字符最大高 | Field | 分割 | Double | 200 | 1/500 |
| `expectText` | 比对文本 | Judge | 判定 | Text | 空 | — |
| `imageFrom` | 输入图键 | Expert | 输入 | Text | `图像源.image` | — |
| `charCountMin` | 字符数下限 | Judge | 判定 | Double | -1e9 | ±1e9 |
| `charCountMax` | 字符数上限 | Judge | 判定 | Double | 1e9 | ±1e9 |
| `confidenceMin` | 置信度下限 | Judge | 判定 | Double | 0.5 | 0/1 |

**字体枚举**（实测 HALCON 26.05 装机自带，位于 `$HALCONROOT/ocr/`）。`.omc` 是 MLP 分类器，`.occ` 是 CNN 分类器：

| 值 | 显示 | 分类器 |
|---|---|---|
| `Universal_0-9A-Z_Rej.occ` | 通用 数字+大写 | CNN |
| `Universal_0-9_Rej.occ` | 通用 纯数字 | CNN |
| `Industrial_0-9A-Z_Rej.omc` | 工业 数字+大写 | MLP |
| `DotPrint_0-9A-Z_Rej.omc` | 点阵 数字+大写 | MLP |
| `Document_0-9A-Z_Rej.omc` | 文档 数字+大写 | MLP |
| `OCRA_0-9A-Z_Rej.omc` | OCR-A | MLP |
| `OCRB_0-9A-Z_Rej.omc` | OCR-B | MLP |
| `Pharma_0-9_Rej.omc` | 医药 纯数字 | MLP |

**按扩展名分派分类器**——这是本工具唯一的分支，不要做成额外的 `engine` 参数（用户选字体就已经隐含了分类器，再给一个开关只会让两者不一致时行为不可预测）：

```cpp
// 20260904 ZJH .omc 是 MLP 分类器、.occ 是 CNN 分类器，两套算子不通用。
// 分类器不做成独立参数：用户选字体就已经隐含选了分类器，再给一个开关只会让两者不一致时行为不可预测。
// 先查 HOCRMlp.h / HOCRCnn.h 确认 ReadOcrClassMlp / ReadOcrClassCnn 是构造函数、成员函数还是静态工厂
const bool bCnn = m_params.font().endsWith(QStringLiteral(".occ"), Qt::CaseInsensitive);
```

句柄按字体名缓存（字体变了才重读）：

```cpp
private:
    OcrParams               m_params;
    HalconCpp::HOCRMlp      m_mlp;
    HalconCpp::HOCRCnn      m_cnn;
    bool                    m_bFontReady = false;
    QString                 m_strLoadedFont;   // 20260904 ZJH 读字体是磁盘 IO，每帧读会把节拍拖垮；字体名变了才重读
```

**不做 Deep OCR**：`HDlModelOcr` 与 `pretrained_deep_ocr_*.hdl` 装机就有，但要 DL 运行时、首次加载慢、CPU 推理每帧几十到上百毫秒。T1 的前提是与 S6 完全解耦，故 v1 只做经典 OCR。等 S6 的 DL 引擎落地后，本工具加一个 `engine` 参数即可平滑升级（旧方案因参数有默认值而向后兼容）。**现在加这个开关属于 YAGNI，不要加。**

- [ ] **Step 1: 建目录与文件骨架，接进两个 CMakeLists**

```cmake
quartz_add_tool_plugin(quartz_tool_ocr
    SOURCES OcrParams.h OcrParams.cpp OcrTool.h OcrTool.cpp Plugin.cpp)
```

父 `CMakeLists.txt` 追加 `add_subdirectory(16OCR)`；`src/tests/CMakeLists.txt` 追加 `TestOcr.cpp`；`src/tests/plugins/CMakeLists.txt` 追加 `add_dependencies(quartz_tests quartz_tool_ocr)`（C1 的第四处接线，漏了它单独编 quartz_tests 不带新 DLL）。
`OcrTool.h` 按 C6 + 上面的私有成员：`staticTypeName()` 返回 `"Ocr"`、`displayName()` 返回 `"OCR"`、`category()` 返回 `"追溯"`。

- [ ] **Step 2: 写失败的测试**

`src/tests/TestOcr.cpp`，用 `${HALCONEXAMPLES}/images/ocr/dot_print_01.png`（点阵喷码，正好对应 `DotPrint` 字体族）：

```cpp
// 20260904 ZJH OCR：HALCON 自带点阵喷码示例图 → 分割出若干字符、识别文本非空、置信度过线；
// 字符数限值判 NG；比对文本不符判 NG；空白图分割不到字符判 NG（状态仍 Ok）；无输入图 BadInput；load(save()) 恒等
```

用例骨架与任务 5 的 `TestBarCode.cpp` 同构（示例图存在性 `REQUIRE_MESSAGE`、`ReadImage`、`ResultTable`、`RunContext`、`ToolContext`），断言换成：

```cpp
ps.set("font", QStringLiteral("DotPrint_0-9A-Z_Rej.omc"));
ps.set("polarity", QStringLiteral("dark"));
ps.set("charCountMin", 1.0); ps.set("charCountMax", 1e9);
ps.set("confidenceMin", 0.1);            // 20260904 ZJH 先给一个宽松值让 GREEN 成立，跑通后按实测收紧
REQUIRE(pTool->applyParams(ps, &strErr));
CHECK(pTool->run(ctx) == ToolStatus::Ok);
CHECK(table.scalar("识别.charCount")[0].toDouble() >= 1.0);
CHECK_FALSE(table.scalar("识别.text")[0].toString().isEmpty());
CHECK(table.scalar("识别.ok")[0].toBool());
```

并逐条写出：字符数窗口收到 `[1,1]` 判不合格；`expectText` 给必然不符的值判不合格；空白图 `charCount=0`、`text` 空、不通过且状态 `Ok`；无输入图 `BadInput` 且 `strError` 含 `图像源.image`；`load(save())` 恒等。

**关于分割参数**：点阵喷码的字符是断开的点，`connection` 会把每个点切成一个区域。**先用 `HRegion::Dilation` 或 `closing_rectangle1` 把点连成字符再 `connection`**——这一步的必要性在 RED 阶段就会暴露（`charCount` 会大得离谱）。发现后在 `run()` 里补上形态学闭运算，并加一个 `closeWidth`/`closeHeight` 参数暴露给现场（**默认 1×1 惰性**，7/8 的连续印刷字体默认零影响；点阵用例显式设 7，并加一条 close=1 时 charCount 远大于期望的区分力断言，Ruling 33）。**这是允许的计划外补充**，因为它是 TDD 过程中由失败驱动发现的真实需求，不是范围扩张；补完在报告里说明。

**测试强化（GREEN 之后必做）**：跑通后把实际识别出的文本与实测置信度记下来，把非空断言升级成精确断言、把 `confidenceMin` 收紧到实测值下方一点。

- [ ] **Step 3: 跑测试确认它失败**

```bash
cmake --build --preset debug --target quartz_tests
```

Expected: 编译失败或 `REQUIRE(pTool)` 失败。必须实际看到失败输出。

- [ ] **Step 4: 实现 `OcrParams.cpp`**

按 C5 + 上面的参数表与字体枚举表。

- [ ] **Step 5: 实现 `OcrTool.cpp`**

`outputFields()`：

```cpp
QVector<abi::FieldDesc> OcrTool::outputFields() const {
    return {field("text", "识别文本", QMetaType::QString), field("confidence", "置信度", QMetaType::Double), field("charCount", "字符数", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
```

`run()` 的 `try` 内，四步：

1. **分割**：`ReduceDomain(roiRegion(p))` → `Threshold`（`polarity==dark` 取 `[0, threshold]`，`bright` 取 `[threshold, 255]`）→ 形态学闭运算（把点阵连成字符）→ `Connection()` → `SelectShape` 按 `charWidthMin/Max`、`charHeightMin/Max` 过滤（特征用 `"width"` 与 `"height"`，`Operation` 用 `"and"`）→ `SortRegion("character", "true", "row")` 排成阅读顺序。
   **`SortRegion` 的三个参数含义先查 `HRegion.h`**：排序模式、是否行优先、行列顺序，写错会得到乱序文本。
2. **读字体**（缓存）：

```cpp
if (!m_bFontReady || m_strLoadedFont != m_params.font()) {
    if (bCnn) m_cnn.ReadOcrClassCnn(m_params.font().toStdString().c_str());
    else      m_mlp.ReadOcrClassMlp(m_params.font().toStdString().c_str());
    m_strLoadedFont = m_params.font(); m_bFontReady = true;
}
```

3. **识别**：`DoOcrMultiClassCnn` 或 `DoOcrMultiClassMlp`，出参是 `Class`（HTuple of string）与 `Confidence`（HTuple of double）。
4. **汇总**：`text` 把各 `Class` 拼起来；`confidence` 取**最小值**（不是平均——一个字识错就足以让整条码文作废，平均值会把它稀释掉）；`charCount` 是字符个数。

判定三项：`charCount` 的 `inRange`、`confidence ≥ confidenceMin`、`expectText` 非空时的相等比对。`catch` 里把 `m_bFontReady = false`。

叠加：ROI 框 + 每个字符区域的外接框（Rect），Ok/Ng 配色。

- [ ] **Step 6: 跑测试确认通过，并把文本与置信度钉死**

```bash
cmake --build --preset debug --target quartz_tests
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestOcr*"
```

Expected: `RESULT total=1 passed=1 failed=0`。跑通后按 Step 2 末尾把实测值钉进断言，再跑一遍。

- [ ] **Step 7: 全量回归 + 稳定性**

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1
```

Expected: `failed=0`（不断言 `total`）。连跑 3 遍。

- [ ] **Step 8: DEVLOG + 提交**

```bash
git add src/06检测工具/16OCR/OcrParams.h src/06检测工具/16OCR/OcrParams.cpp src/06检测工具/16OCR/OcrTool.h src/06检测工具/16OCR/OcrTool.cpp src/06检测工具/16OCR/Plugin.cpp src/06检测工具/16OCR/CMakeLists.txt src/06检测工具/CMakeLists.txt src/tests/TestOcr.cpp src/tests/CMakeLists.txt src/tests/plugins/CMakeLists.txt DEVLOG.md
git diff --staged --stat
```

复核后提交（subject `feat(tools): OCR 算子，按字体扩展名分派 MLP 与 CNN 分类器`）。

---

## Task 8: 收尾——示例方案、README 回填、全量对账、验收记录

**Files:**
- Create: `recipes/t1_demo.json`
- Modify: `README.md`（§② 目录导览的算子清单、§⑤ 交付切片表）
- Create: `docs/验收记录-T1.md`
- Modify: `DEVLOG.md`

**Interfaces:**
- Consumes: 任务 1–7 的全部七个算子（类型名 `Blob` `Gray` `FitLine` `GeoCalc` `BarCode` `DataCode` `Ocr`）。

- [ ] **Step 1: 写 `recipes/t1_demo.json`**

把七个算子串成一条链，片源用合成图或 HALCON 示例图（不依赖真相机——这是 T1 能与 S2-a 并行的另一半原因）：

```
图像源 → 形状匹配（出基准系）
        ├→ 斑点
        ├→ 浓淡检测
        ├→ 拟合直线 ─┐
        ├→ 找圆      ─┴→ 几何运算（圆心到线的距离）
        ├→ 一维码
        ├→ 二维码
        └→ OCR
                      → 判定
```

格式照 `recipes/default.json`（**先 `Read` 它确认方案 JSON 的实际 schema**：`stations`、`nodes`、`cameras` 各段的键名与嵌套）。相机段用 Sim 相机 + 文件夹回放。

- [ ] **Step 2: 无头模式跑通示例方案**

```bash
build\Debug\quartz.exe --headless --frames 10 --fps 10 --solution recipes\t1_demo.json
```

Expected: 退出码 0，stdout 出现 `station … runs=10 ok=10`，且每个新算子各有一行 `node …/… avgUs=…`。
退出码 4 = 方案装配失败、6 = 方案加载失败，都说明 JSON 写错了，回到 Step 1。

- [ ] **Step 3: README 回填**

§② 目录导览里 `src/06检测工具/` 那一行的说明补上七个新算子；§⑤ 交付切片表加一行：

```
| T1 | 七个检测算子：斑点、浓淡检测、拟合直线、几何运算、一维码、二维码、OCR |
```

- [ ] **Step 4: 全量对账**

```bash
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1
```

记下此刻的 `RESULT total=N passed=N failed=0`。**此时才第一次断言全局总数**——S2-a 的进度也已计入，两条线在这里合账。把 N 与「T1 新增 7 条 + S2-a 当时的基线」核对，对不上就查是谁的用例没被编进去。

- [ ] **Step 5: 写 `docs/验收记录-T1.md`**

照 `docs/验收记录-S1b.md` 的体例（**先 `Read` 它确认章节结构**）。至少覆盖：七个算子各自的用例数与关键断言、示例方案的无头统计行、全量用例数、与 spec 的逐条对照、遗留问题。

- [ ] **Step 6: DEVLOG + 提交**

```bash
git add recipes/t1_demo.json README.md docs/验收记录-T1.md DEVLOG.md
git diff --staged --stat
```

复核后提交（subject `docs(tools): T1 收尾——示例方案、README 回填与验收记录`）。

---

## 计划自检

**规格覆盖**：spec §5.1 → 任务 1；§5.2 → 任务 2；§5.3 → 任务 3；§5.4 → 任务 4；§5.5 → 任务 5；§5.6 → 任务 6；§5.7 → 任务 7；§6 接线约定 → 任务 4 的 Interfaces 与度量表；§7 CMake → C1 与每任务 Step 1；§8 示例方案 → 任务 8 Step 1–2；§9 测试策略 → Global Constraint 8 与每任务 Step 6–7；§10 执行纪律 → Global Constraint 7 与每任务 Step 8；§11 不在范围 → 已在任务 7 说明里写明不做 Deep OCR，其余（瑕疵/彩色/图像校正）本计划不含任何任务；§12 风险 R5 → 任务 1 的 `areaMin` 非零默认值与 `maxOverlay` 上限。**无遗漏。**

**类型一致性**：`ShapeRoi`/`PlacedRoi`/`placeRoi()`/`roiRegion()` 在 C4 定义，任务 1、2 使用；任务 3 用自己的 `Rect2Roi`/`PlacedLine`/`placeLine()`（已说明不复用 C4 并给出完整代码）；任务 5、6、7 用 C4 的 `rect1` 分支。`FitLine` 的输出字段 `row1/col1/row2/col2` 与任务 4 `readElem()` 读「线」的字段名一致。`BarCode` 与 `DataCode` 的输出字段名逐一相同（`text`/`texts`/`codeType`/`count`），任务 6 已写明这是有意为之。

**已知的计划外补充点**：任务 7 的形态学闭运算（点阵字符连通）是 TDD 过程中预期会被 RED 暴露的真实需求，已在该任务里预先说明并允许补充。

---

## 执行方式

计划已保存到 `docs/superpowers/plans/2026-09-04-quartz-t1-tool-library.md`。两种执行方式：

1. **子代理驱动（推荐）** — 每个任务派一个全新子代理，任务之间评审，迭代快
2. **本会话内联执行** — 用 executing-plans 在当前会话批量执行，带检查点

T1 内部必须**串行**（七个任务都要改父 `CMakeLists.txt` 与 `src/tests/CMakeLists.txt`，并行会撞同一文件）；T1 与 S2-a 之间才是并行。
