# Quartz SM 形状匹配升级 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把「形状匹配」算子从 HALCON 经典 API 迁到通用形状模型，补齐掩模、负区域、缩放容差、多实例、原点偏移、模型检视，并用 `quartz.exe --eval` 在 HALCON 示例图集上给出经典 vs 通用的客观对比。

**Architecture:** 同一插件 `quartz_tool_shapematch` 原地升级（旧键一个不改，新键缺省 = 旧行为）；掩模/负区域是 `recipes/assets/<工位>/<节点>.mask.hobj / .clutter.hobj` 区域文件，训练域 = ROI − 掩模；算子训练时把模型轮廓与训练摘要写成文件（`.contours.hobj` / `.model.json`），编辑器「检视」只读文件；编辑器复用 ROI 在图编辑链，加一层「区域编辑会话」；评测模块在 `src/10应用/评测/`，经典引擎内联做基线、通用引擎加载真插件 DLL。三个阶段 P1 算法核心 → P2 掩模与界面 → P3 评测与验收，用户已一次确认，阶段间不再停下审批。

**Tech Stack:** C++20 / MSVC (VS2026 x64) / CMake ≥3.25 / Qt 6.10.1 / HALCON 26.05 Progress XL / doctest

**Spec:** [`docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`](../specs/2026-09-07-quartz-sm-generic-shape-model-design.md)

---

## Global Constraints

适用于本计划**每一个**任务，不再逐任务重复。

1. **三个编译宏全项目每个 target 都要带**：`HC_LARGE_IMAGES`、`NOMINMAX`、`WIN32_LEAN_AND_MEAN`。由顶层 `CMakeLists.txt:18` 统一下发，任务里不要动。
2. **不改 `src/01视觉内核/abi/` 下的任何文件。** `ParamSpec` 没有 hidden/readOnly 字段，也不加——状态键（`refImage/modelFile/maskFile/clutterFile/trainRequest`）继续当普通 Expert 层 Text/Int 显示。若某任务非改 ABI 不可，**停下来报告**。
3. **HALCON C++ 签名必须先读头文件确认，不许照抄本计划的 C++ 写法。** 本计划给的是算子级契约。写代码前对每个 HALCON 类方法先 `Read` `E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress/include/halconcpp/H<类名>.h`。已知偏差（仓库已记录）：`AffineTransPoint2d(Px,Py,*Qy)` 一个出参、`HomMat2dToAffinePar` 五个出参指针、`VectorAngleToRigid` 是 void 原地改写、`HTuple` 没有三个 `const char*` 的构造、`HRegion::MinMaxGray` void + 3 出参、`HRegion::AreaCenter(double*,double*)` 返回 `Hlong` 面积（HRegion.h:1434）、`HRegion::Area()` 返回 `HTuple`（HRegion.h:107）、`HHomMat2D(const HTuple&)` 是 explicit 构造（HHomMat2D.h:31）。发现新偏差时按头文件写，并留 `// 20260907 ZJH HALCON 偏差（H<类>.h 确认）：…` 注释。
4. **所有 HALCON 调用包在 `try/catch (HalconCpp::HException&)` 里**，转 `abi::ToolStatus::Failed` 并把 `e.ErrorMessage().Text()` 写进 `ctx.strError`；界面侧同 `HalconView.cpp` 的 `HException + (...)` 两段式。
5. **编码约定**：变量 camelCase；成员 `m_` 加类型前缀（`m_nWidth`、`m_strPath`、`m_dMin`、`hoImage`、`htRow`）；文件 PascalCase；注释以 `20260907 ZJH` 开头写「为什么」；行尾注释与代码间至少两个空格；多行注释块用 `//`。
6. **源文件在 `CMakeLists.txt` 里显式列举，不用 GLOB。** 界面新文件要加进 `src/09界面/CMakeLists.txt` 的 `add_library(quartz_ui STATIC …)` 列表；评测 `.cpp` 要同时加进 `src/10应用/CMakeLists.txt` 与 `src/tests/CMakeLists.txt`（后者不许加 `main.cpp`/`HeadlessRunner.cpp`）。
7. **`git add` 只列本任务实际新建/修改的具体路径。** 禁止 `git add -A` / `git add .` / `git add <目录>/`。另一会话正在同一 `main` 上做 U1-c（工作区已见其未跟踪的 `docs/superpowers/specs/2026-09-07-quartz-u1c-grid-step-design.md`），通配符 add 会卷走它的文件。提交前 `git diff --staged --stat` 复核 staged 集合等于预期集合。
8. **测试计数用分文件断言，不断言全局总数。**
   - 分文件：`powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*Test<名>*"` → 断言该文件 `total=` 等于预期、`failed=0`
   - 全量：`powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1` → **只断言 `failed=0`**
   判据是脚本末行 `RESULT total=… passed=… failed=…`。过滤器零匹配时打印 `NO TESTS MATCHED` 并以 4 退出。用例名是中文，必须用 `-SourceFilter`。
9. **构建命令**：`cmake --build --preset debug --target quartz_tool_shapematch`（单插件）、`--target quartz_tests`、`--target quartz`（主程序，P2/P3 需要）。
10. **一次性验证脚本放 `.tmp_test/`，任务结束删除整个目录。**
11. **每个任务结束必须更新 `DEVLOG.md`**：在 `## [YYYY-MM-DD]`（本机日期）下按时间**倒序**插入 `### HH:MM - 概述` + 修改文件/修改类型/修改内容/关联功能四项，时间取本机系统时间。
12. **测试判据只用解析值**：位置/角度/尺度允差写明数值；布尔与计数精确；不用「分数 > 0.9」当唯一判据（可以当附带断言）。
13. **通用模型参数分两类**（决定重训与否）：训练期 = `num_levels / optimization / metric / contrast_low / contrast_high / min_contrast / iso_scale_* / scale_row_* / scale_column_* / max_deformation / clutter_region / clutter_contrast / max_clutter`；查找期 = `angle_start / angle_end / min_score / num_matches / max_overlap / greediness / subpixel / timeout`；`origin_row/column` 可随时设但按训练期键处理（与 `.model.json` 快照绑定）。
14. **弧度/角度**：方案与结果表对外一律**度**，HALCON 一律**弧度**，只在算子边界换算（`kPi / 180.0`）。

---

## 计划期裁定（写代码前已定，执行时不再讨论）

| # | 裁定 | 依据 |
|---|---|---|
| R1 | 新模型文件后缀 `.gshm`；`modelFile` 以 `.shm` 结尾视为旧版：有参考图自动重训（写同 stem 的 `.gshm`），无参考图 ConfigError 文案含「旧版」 | spec §10 |
| R2 | `maxClutter` 缺省 **0.1**（HALCON 缺省 0.0 是关闭态占位，开启负区域后 0.0 等于「一丝杂波都不行」；示例脚本 `find_shape_model_clutter.hdev` 用 0.09/0.18） | spec §4.3 留给 spike 的 V5 |
| R3 | V2 成立：训练后 `get_generic_shape_model_param` 直接返回 `'auto'` 参数的估计值，加 `_param` 后缀取设定值（文档 get_generic_shape_model_param 原文） | 文档 |
| R4 | V3：超时错误码 `H_ERR_TIMEOUT = 9400`（HErrorDef.h:2929）；`timeout` 单位毫秒，`'false'` 关闭 | 文档 + 头文件 |
| R5 | V5：`clutter_contrast` 缺省 `'auto'`（接受 auto）；HALCON 缺省 `max_deformation=0`、`greediness=0.9`、`max_overlap=0.5`、`subpixel=least_squares` | 文档 |
| R6 | 多边形：初始顶点数由界面下拉选（4/6/8/12），不依赖 V4（能否交互加点）；V4 成立时是额外福利 | spec §3.2 V4 兜底 |
| R7 | 结果选择器：用整数下标（0 起）取单实例；Task 1 用 `'all'` 与下标 0 交叉核对一次 | spec §5.3 |
| R8 | 模型轮廓在**设完原点之后**再取（`GetShapeModelContours(1)`），保证与 `hom_mat_2d` 同一原点；`.contours.hobj` 也存这份 | HALCON 文档：contours relative to origin |
| R9 | `PropertyPanel` 没有「只读单键」能力：`maskFile/clutterFile` 与 `refImage/modelFile` 一样是可编辑 Text，手改路径的后果与手改 `refImage` 相同（读不到就训练失败报文案） | 探索结论 |
| R10 | 界面（P2）无法用 doctest 构造 QWidget（`TestMain` 是 `QCoreApplication`），P2 的自动测试只覆盖 `RegionEditSession` 与 `ViewGeometry` 多边形换算两个纯类；窗口行为走 `docs/验收记录-SM.md` §人工验收清单 | 探索结论 |

---

## 文件结构

| 阶段 | 文件 | 职责 |
|---|---|---|
| P1 | `src/06检测工具/02形状匹配/ShapeMatchParams.h/.cpp`（改） | 参数声明、fromSet 校验、两类变更谓词 |
| P1 | `src/06检测工具/02形状匹配/ShapeMatchTool.h/.cpp`（改） | 通用模型训练/加载/查找、资产文件、多实例、基准系 |
| P1 | `src/tests/TestShapeMatchGenericApi.cpp`（新） | 钉住依赖的 HALCON 行为（V1/V3/V6/R7/R8） |
| P1 | `src/tests/TestShapeMatch.cpp`（改）、`TestShapeMatchMask.cpp`（新）、`TestShapeMatchMulti.cpp`（新） | 算子行为测试 |
| P2 | `src/09界面/运行画面/HalconView.h/.cpp`（改） | 静态底图、编辑区域叠显、静态叠加、多边形 drawing object |
| P2 | `src/09界面/运行画面/ViewGeometry.h/.cpp`（改） | 多边形 ROI ↔ HTuple 换算 |
| P2 | `src/09界面/编辑器/PreviewStrip.h/.cpp`（改） | 区域编辑条 |
| P2 | `src/09界面/编辑器/RegionEditSession.h/.cpp`（新） | 累加/撤销/清空/图形→区域 的纯状态机 |
| P2 | `src/09界面/编辑器/FlowEditController.h/.cpp`（改） | 三个按钮分发、区域会话、检视 |
| P2 | `src/tests/TestRegionEdit.cpp`（新） | 会话状态机与多边形换算 |
| P3 | `src/10应用/评测/EvalConfig.h/.cpp`、`EvalSynth.h/.cpp`、`EvalReport.h/.cpp` | 配置、合成变换真值、CSV/汇总 |
| P3 | `src/10应用/评测/EvalEngine.h/.cpp`、`EvalRunner.h/.cpp` | 经典/通用引擎、主循环、门槛 |
| P3 | `src/10应用/CommandLine.h/.cpp`、`main.cpp`、`CMakeLists.txt`（改） | `--eval` |
| P3 | `src/tests/TestEvalCore.cpp`、`TestEvalRunner.cpp`（新） | 评测纯逻辑与端到端 |
| P3 | `evals/shapematch/halcon_sets.json`（新）、`.gitignore`（改） | 图集配置、`eval_out/` 忽略 |
| P3 | `docs/验收记录-SM.md`（新）、`README.md`、`HANDOFF.md`（改） | 验收记录、文档 |

---

## 共用写法

### C1. 测试文件公共头（每个新测试文件逐字抄）

```cpp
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
#include <QJsonDocument>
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
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_sm_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    return strDir;
}
// 20260907 ZJH 合成零件（与 TestShapeMatch.cpp 同一份）：200×200 暗底（30），中央 60×40 亮矩形 + 右上角亮圆打破旋转对称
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
// 20260907 ZJH 绕 (100,100) 转 dAngleDeg、按 dScale 缩放、再平移 (dRow, dCol)。HomMat2dTranslate(Tx,Ty) 的 Tx 对应行（TestShapeMatch.cpp 已证）
HImage moved(const HImage& src, double dRow, double dCol, double dAngleDeg, double dScale = 1.0) {
    HHomMat2D mat;
    mat.HomMat2dIdentity();
    mat = mat.HomMat2dRotate(dAngleDeg * 3.14159265358979 / 180.0, 100.0, 100.0);
    mat = mat.HomMat2dScale(dScale, dScale, 100.0, 100.0);
    mat = mat.HomMat2dTranslate(dRow, dCol);
    return src.AffineTransImage(mat, "constant", "false");
}
QVariantMap roi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
// 20260907 ZJH 一套「训练完可跑」的上下文：表 + 帧 + 上下文，节点名固定「形状匹配」
struct Rig {
    ResultTable table;
    std::shared_ptr<Frame> pFrame = std::make_shared<Frame>();
    RunContext rc;
    ToolContext ctx;
    explicit Rig(const HImage& img) : ctx(rc) {
        pFrame->hoImage = img;
        table.setImage("图像源", "image", img);
        rc.frame = pFrame; rc.pTable = &table;
        ctx.strNode = "形状匹配";
    }
    void setImage(const HImage& img) { table.setImage("图像源", "image", img); }
    double d(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField))[0].toDouble(); }
    bool b(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField))[0].toBool(); }
    int n(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField))[0].toInt(); }
    QVariantList lst(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField)); }
};
}
```

`Rig` 里 `ToolContext ctx(rc)` 的初始化顺序依赖成员声明顺序（`rc` 在 `ctx` 前），不要调换。

### C2. 算子内的 HALCON 参数辅助（`ShapeMatchTool.cpp` 匿名命名空间，Task 3 写入）

```cpp
constexpr double kPi = 3.14159265358979323846;
constexpr Herror kErrTimeout = 9400;   // 20260907 ZJH H_ERR_TIMEOUT（HErrorDef.h:2929）：查找超时按业务未找到处理
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260907 ZJH 0 = auto 的整型参数：HALCON 这些参数既收整数也收字符串 'auto'，两种类型只能在 HTuple 这层合流
HalconCpp::HTuple autoOr(int n) { return n > 0 ? HalconCpp::HTuple(static_cast<Hlong>(n)) : HalconCpp::HTuple("auto"); }
void setParam(const HalconCpp::HShapeModel& model, const char* szName, const HalconCpp::HTuple& htValue) { model.SetGenericShapeModelParam(HalconCpp::HTuple(szName), htValue); }
// 20260907 ZJH XLD 轮廓 → 折线图元；超过 500 点按步长抽稀（沿用旧实现）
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
// 20260907 ZJH 原点十字：两条 12 px 折线
QVector<abi::OverlayItem> originCross(double dRow, double dCol, abi::OverlayColor color) {
    abi::OverlayItem h; h.kind = abi::OverlayKind::Polyline; h.color = color; h.pts = {QPointF(dCol - 6, dRow), QPointF(dCol + 6, dRow)};
    abi::OverlayItem v; v.kind = abi::OverlayKind::Polyline; v.color = color; v.pts = {QPointF(dCol, dRow - 6), QPointF(dCol, dRow + 6)};
    return {h, v};
}
```

### C3. 资产文件命名（算子与编辑器两边都按这张表，不各写各的）

算子侧 stem = `modelFile` 非空 ? `resolveRecipePath(modelFile)` 去最后一个 `.` 后缀 : `resolveRecipePath(refImage)` 去最后一个 `.` 后缀。编辑器写参考图叫 `assets/<工位>/<节点>.ref.png`，所以**只去一层扩展名**后 stem 是 `…/<节点>.ref`，算子产物就是 `<节点>.ref.gshm / <节点>.ref.contours.hobj / <节点>.ref.model.json`——「检视」（Task 9）按同一条规则从 `refImage/modelFile` 参数值算 stem，不要硬编码 `<节点>.model.json`。掩模/负区域是编辑器另起的名字（存进参数 `maskFile/clutterFile`），与 stem 无关。

| 文件 | 编辑器保存的形状匹配节点里的实际文件名 | 写方 |
|---|---|---|
| 参考图 | `assets/<工位>/<节点>.ref.png` | 编辑器 |
| 模型 | `assets/<工位>/<节点>.ref.gshm` | 算子 |
| 模型轮廓 | `assets/<工位>/<节点>.ref.contours.hobj` | 算子 |
| 训练摘要 | `assets/<工位>/<节点>.ref.model.json` | 算子 |
| 掩模 | `assets/<工位>/<节点>.mask.hobj` | 编辑器 |
| 负区域 | `assets/<工位>/<节点>.clutter.hobj` | 编辑器 |

测试里 `refImage = <dir>/ref.png` → 产物 `<dir>/ref.gshm / ref.contours.hobj / ref.model.json`；`modelFile = <dir>/model.gshm` → `model.gshm / model.contours.hobj / model.model.json`（Task 3 用例的断言按此写）。

---

# P1 算法核心

### Task 1: 钉住依赖的 HALCON 行为（TestShapeMatchGenericApi）

**Files:**
- Create: `src/tests/TestShapeMatchGenericApi.cpp`
- Modify: `src/tests/CMakeLists.txt`（`add_executable(quartz_tests …)` 列表里 `TestShapeMatch.cpp` 之后加一行）

**Interfaces:**
- Consumes: 仅 HALCON。
- Produces: 五条被后续任务当前提的事实，写进用例断言；任一不成立时**停下报告**（后续任务的兜底分支见 spec §3.2）。

- [ ] **Step 1: 写测试（同时就是 spike）**

```cpp
// 20260907 ZJH SM Task 1：本文件不测 Quartz 代码，测的是本计划依赖的 HALCON 26.05 通用形状模型行为。
// 任一条断言失败 = 计划前提不成立，先停下报告，不要改断言凑绿（spec §3.2 V1/V3/V6、裁定 R7/R8）
#include <doctest/doctest.h>
#include <QDir>
#include <QUuid>
#include <HalconCpp.h>
#include <cmath>
using namespace HalconCpp;
namespace {
HImage synthPart() {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;  dot.GenCircle(70.0, 140.0, 8.0);
    return img.PaintRegion(rect, 220.0, "fill").PaintRegion(dot, 220.0, "fill");
}
HShapeModel trainGeneric(const HImage& ref, const HRegion& domain) {
    HShapeModel model;
    model.CreateGenericShapeModel();
    model.SetGenericShapeModelParam(HTuple("metric"), HTuple("use_polarity"));
    model.TrainGenericShapeModel(ref.ReduceDomain(domain));
    return model;
}
}
TEST_CASE("HALCON 通用模型: 结果下标 0 起、'all' 与下标一致、hom_mat_2d 六元组、contrast 估计值可读（R3/R7）") {
    const HImage ref = synthPart();
    HRegion domain; domain.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    HShapeModel model = trainGeneric(ref, domain);
    model.SetGenericShapeModelParam(HTuple("min_score"), HTuple(0.6));
    Hlong nCount = 0;
    HGenericShapeModelResult res = model.FindGenericShapeModel(ref, &nCount);
    REQUIRE(nCount == 1);
    const HTuple htAll = res.GetGenericShapeModelResult(HTuple("all"), "row");
    const HTuple htOne = res.GetGenericShapeModelResult(HTuple(static_cast<Hlong>(0)), "row");
    REQUIRE(htAll.Length() == 1);
    CHECK(htOne[0].D() == doctest::Approx(htAll[0].D()));
    CHECK(htOne[0].D() == doctest::Approx(100.0).epsilon(0.01));   // 原点 = 训练域重心 (100,110)
    const HTuple htHom = res.GetGenericShapeModelResult(HTuple(static_cast<Hlong>(0)), "hom_mat_2d");
    REQUIRE(htHom.Length() == 6);
    HHomMat2D hom(htHom);
    double dCol = 0;
    const double dRow = hom.AffineTransPoint2d(0.0, 0.0, &dCol);   // 模型原点 → 图上位置
    CHECK(dRow == doctest::Approx(100.0).epsilon(0.01));
    CHECK(dCol == doctest::Approx(110.0).epsilon(0.01));
    // R3：'auto' 的对比度训练后读回是数
    const HTuple htLow = model.GetGenericShapeModelParam(HTuple("contrast_low"));
    const HTuple htHigh = model.GetGenericShapeModelParam(HTuple("contrast_high"));
    CHECK(htLow[0].Type() != HTupleElementType::eTupleTypeString);
    CHECK(htHigh[0].D() >= htLow[0].D());
}
TEST_CASE("HALCON 通用模型: 写读 .shm 保留负区域与原点（V1）") {
    const HImage ref = synthPart();
    HRegion domain; domain.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    HShapeModel model;
    model.CreateGenericShapeModel();
    HRegion clutter; clutter.GenRectangle1(80.0, 160.0, 120.0, 190.0);   // 零件右侧，不与轮廓相交
    model.SetGenericShapeModelObject(clutter, HTuple("clutter_region"));
    model.TrainGenericShapeModel(ref.ReduceDomain(domain));
    model.SetGenericShapeModelParam(HTuple("origin_row"), HTuple(10.0));
    model.SetGenericShapeModelParam(HTuple("origin_column"), HTuple(20.0));
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_sm_api_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    const QString strFile = strDir + QStringLiteral("/m.gshm");
    model.WriteShapeModel(strFile.toStdString().c_str());
    HShapeModel back;
    back.ReadShapeModel(strFile.toStdString().c_str());
    CHECK(QString::fromUtf8(back.GetGenericShapeModelParam(HTuple("use_clutter"))[0].S().Text()) == QStringLiteral("true"));
    CHECK(back.GetGenericShapeModelParam(HTuple("origin_row"))[0].D() == doctest::Approx(10.0));
    CHECK(back.GetGenericShapeModelParam(HTuple("origin_column"))[0].D() == doctest::Approx(20.0));
    // R8：设了原点之后轮廓相对原点——原点上移 10、左移 20 等价于轮廓下移右移
    const HXLDCont cont = back.GetShapeModelContours(1);
    HTuple rows, cols;
    cont.SelectObj(1).GetContourXld(&rows, &cols);
    double dMinRow = 1e9;
    for (Hlong i = 0; i < rows.Length(); ++i) dMinRow = std::min(dMinRow, rows[i].D());
    CHECK(dMinRow < 0.0);   // 矩形上沿在原点上方：原点在重心 (100,110)+(10,20)，矩形上沿 row 80 → 相对 -30
    QDir(strDir).removeRecursively();
}
TEST_CASE("HALCON 通用模型: 超时抛 9400（V3/R4）") {
    HImage big; big.GenImageConst("byte", 3000, 3000);
    big = big.ScaleImage(0.0, 30.0);
    const HImage part = synthPart();
    HRegion domain; domain.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    HShapeModel model = trainGeneric(part, domain);
    model.SetGenericShapeModelParam(HTuple("min_score"), HTuple(0.05));
    model.SetGenericShapeModelParam(HTuple("greediness"), HTuple(0.0));
    model.SetGenericShapeModelParam(HTuple("timeout"), HTuple(static_cast<Hlong>(1)));
    Herror nCode = 0;
    try {
        Hlong n = 0;
        model.FindGenericShapeModel(big, &n);
    } catch (HException& e) {
        nCode = e.ErrorCode();
    }
    CHECK(nCode == 9400);
}
TEST_CASE("HALCON drawing object: 多边形 xld 参数名 row/column（V6）") {
    HDrawingObject poly;
    HTuple rows, cols;
    rows.Append(10.0).Append(10.0).Append(50.0).Append(50.0);
    cols.Append(10.0).Append(50.0).Append(50.0).Append(10.0);
    poly.CreateDrawingObjectXld(rows, cols);
    const HTuple htRows = poly.GetDrawingObjectParams("row");
    const HTuple htCols = poly.GetDrawingObjectParams("column");
    CHECK(htRows.Length() == 4);
    CHECK(htCols.Length() == 4);
    CHECK(htRows[2].D() == doctest::Approx(50.0));
}
```

`HTupleElementType` 的枚举名请到 `HTuple.h`/`HTupleType.h` 里确认（Global 3）；不确定时改用 `htLow[0].Type() == HTupleElementType::eTupleTypeLong || … eTupleTypeDouble` 的等价写法。多边形 drawing object 若不附着窗口就不能取参数，把该用例改为 `WARN` 级并在台账记「V6 需在 P2 窗口内核实」。

- [ ] **Step 2: 接线并跑**

`src/tests/CMakeLists.txt` 在 `TestShapeMatch.cpp` 行下加 `    TestShapeMatchGenericApi.cpp`。

Run: `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestShapeMatchGenericApi*"`
Expected: `RESULT total=4 passed=4 failed=0`。任一失败：记录失败断言原文，**停下报告**，由主会话按 spec §3.2 的「若不成立」列裁定后再继续。

- [ ] **Step 3: DEVLOG + 提交**

```bash
git add src/tests/TestShapeMatchGenericApi.cpp src/tests/CMakeLists.txt DEVLOG.md
git diff --staged --stat
git commit -m "test(tools): SM Task 1 钉住通用形状模型的下标/hom_mat_2d/写读保留/超时码/多边形参数行为"
```

---

### Task 2: ShapeMatchParams 新键、校验与变更谓词

**Files:**
- Modify: `src/06检测工具/02形状匹配/ShapeMatchParams.h`（全文替换）
- Modify: `src/06检测工具/02形状匹配/ShapeMatchParams.cpp`（全文替换）
- Modify: `src/tests/TestShapeMatch.cpp:194-226`（第三个用例的计数与新增校验断言）

**Interfaces:**
- Produces（Task 3–5、Task 11 都用）：
  ```cpp
  int numMatches() const; QString sortBy() const; int countMin() const;
  QString scaleMode() const; double isoScaleMin() const; double isoScaleMax() const;
  double scaleRowMin() const; double scaleRowMax() const; double scaleColMin() const; double scaleColMax() const;
  int contrastLow() const; int minContrast() const; QString polarity() const; int maxDeformation() const; int timeoutMs() const;
  double originRow() const; double originCol() const; int clutterContrast() const; double maxClutter() const;
  QString maskFile() const; QString clutterFile() const;
  bool modelSourceDiffers(const ShapeMatchParams&) const;      // refImage / modelFile / trainRequest
  bool modelBuildInputsDiffer(const ShapeMatchParams&) const;  // ROI + 全部训练期键 + 原点 + 掩模/负区域文件
  ```
- 旧访问器一个不动。

- [ ] **Step 1: 先改测试（红）**

`TestShapeMatch.cpp` 第三个用例把 `CHECK(nField == 6); CHECK(nExpert == 8); CHECK(nJudge == 1);` 改为：

```cpp
    CHECK(nField == 18);   // 模型5(modelRoi train editMask editClutter inspect) + 查找6(minScore angleStart angleExtent maxOverlap numMatches sortBy) + 缩放7(scaleMode iso×2 row×2 col×2)
    CHECK(nExpert == 19);  // 输入1 + 模型5(refImage modelFile maskFile clutterFile trainRequest) + 建模6(numLevels contrast contrastLow minContrast polarity maxDeformation) + 查找3(greediness subpixel timeoutMs) + 原点2 + 负区域2
    CHECK(nJudge == 2);    // scoreMin countMin
```

并在该用例末尾追加区间校验断言：

```cpp
    // 20260907 ZJH SM Task 2：两键区间关系 validate 管不了，fromSet 自己补；文案要点名键
    ParamSet psBad;
    psBad.set("scaleMode", "iso"); psBad.set("isoScaleMin", 1.2); psBad.set("isoScaleMax", 0.8);
    CHECK_FALSE(pTool->applyParams(psBad, &strErr));
    CHECK(strErr.contains("isoScaleMin"));
    ParamSet psBad2;
    psBad2.set("contrastLow", 50); psBad2.set("contrast", 20);
    CHECK_FALSE(pTool->applyParams(psBad2, &strErr));
    CHECK(strErr.contains("contrastLow"));
```

Run: `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestShapeMatch.cpp*"`
Expected: 计数三条与新增断言 FAIL（`failed=1`，同一用例）。注意过滤器写 `*TestShapeMatch.cpp*`，否则 `*TestShapeMatch*` 会连带匹配 Task 1 的文件。

- [ ] **Step 2: 写 `ShapeMatchParams.h`**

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
// 20260907 ZJH SM 升级（设计 §4）：旧键一个不改、语义不改（contrast 定为 contrast_high，与经典单值 Contrast 的高阈一致）；
// 新键缺省 = 旧行为（不缩放、找 1 个、无掩模/负区域、原点不偏移、用极性）。唯一例外 subpixel 缺省提到 least_squares_high
class ShapeMatchParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString imageFrom() const { return m_strImageFrom; }
    QString refImage() const { return m_strRefImage; }
    QString modelFile() const { return m_strModelFile; }
    QString maskFile() const { return m_strMaskFile; }
    QString clutterFile() const { return m_strClutterFile; }
    int     trainRequest() const { return m_nTrainRequest; }
    Rect1   modelRoi() const { return m_roi; }
    double  minScore() const { return m_dMinScore; }
    double  angleStartDeg() const { return m_dAngleStart; }
    double  angleExtentDeg() const { return m_dAngleExtent; }
    double  maxOverlap() const { return m_dMaxOverlap; }
    int     numMatches() const { return m_nNumMatches; }
    QString sortBy() const { return m_strSortBy; }
    int     countMin() const { return m_nCountMin; }
    QString scaleMode() const { return m_strScaleMode; }
    double  isoScaleMin() const { return m_dIsoScaleMin; }
    double  isoScaleMax() const { return m_dIsoScaleMax; }
    double  scaleRowMin() const { return m_dScaleRowMin; }
    double  scaleRowMax() const { return m_dScaleRowMax; }
    double  scaleColMin() const { return m_dScaleColMin; }
    double  scaleColMax() const { return m_dScaleColMax; }
    int     numLevels() const { return m_nNumLevels; }
    int     contrast() const { return m_nContrast; }          // = contrast_high；0 = auto
    int     contrastLow() const { return m_nContrastLow; }    // 0 = auto
    int     minContrast() const { return m_nMinContrast; }    // 0 = auto
    QString polarity() const { return m_strPolarity; }        // → metric
    int     maxDeformation() const { return m_nMaxDeformation; }
    double  greediness() const { return m_dGreediness; }
    QString subpixel() const { return m_strSubpixel; }
    int     timeoutMs() const { return m_nTimeoutMs; }        // 0 = 不限
    double  originRow() const { return m_dOriginRow; }
    double  originCol() const { return m_dOriginCol; }
    int     clutterContrast() const { return m_nClutterContrast; }   // 0 = auto
    double  maxClutter() const { return m_dMaxClutter; }
    double  scoreMin() const { return m_dScoreMin; }
    // 20260904 ZJH 终审 C1：两类变化分开判——① 模型来源变了 = 磁盘上换了一份模型，重读是对的；
    // ② 建模输入变了 = 磁盘上那份已过期，只能重训或作废。SM 升级把全部训练期键（Global 13）、掩模/负区域文件与原点并入 ②
    bool modelSourceDiffers(const ShapeMatchParams& other) const;
    bool modelBuildInputsDiffer(const ShapeMatchParams& other) const;
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    QString m_strRefImage, m_strModelFile, m_strMaskFile, m_strClutterFile;
    int     m_nTrainRequest = 0;
    Rect1   m_roi;
    double  m_dMinScore = 0.5, m_dAngleStart = -180.0, m_dAngleExtent = 360.0, m_dMaxOverlap = 0.5;
    int     m_nNumMatches = 1, m_nCountMin = 1;
    QString m_strSortBy = QStringLiteral("score");
    QString m_strScaleMode = QStringLiteral("none");
    double  m_dIsoScaleMin = 0.9, m_dIsoScaleMax = 1.1, m_dScaleRowMin = 0.9, m_dScaleRowMax = 1.1, m_dScaleColMin = 0.9, m_dScaleColMax = 1.1;
    int     m_nNumLevels = 0, m_nContrast = 0, m_nContrastLow = 0, m_nMinContrast = 0, m_nMaxDeformation = 0, m_nTimeoutMs = 0, m_nClutterContrast = 0;
    QString m_strPolarity = QStringLiteral("use_polarity");
    double  m_dGreediness = 0.9;
    QString m_strSubpixel = QStringLiteral("least_squares_high");
    double  m_dOriginRow = 0.0, m_dOriginCol = 0.0, m_dMaxClutter = 0.1;
    double  m_dScoreMin = 0.7;
};
}
```

- [ ] **Step 3: 写 `ShapeMatchParams.cpp`**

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
abi::ParamSpec dbl(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, double dDef, double dMin, double dMax, const char* szTip = "") {
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, abi::ParamType::Double, dDef); s.varMin = dMin; s.varMax = dMax; s.strTip = QString::fromUtf8(szTip); return s;
}
abi::ParamSpec integer(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, int nDef, int nMin, int nMax, const char* szTip = "") {
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, abi::ParamType::Int, nDef); s.varMin = nMin; s.varMax = nMax; s.strTip = QString::fromUtf8(szTip); return s;
}
abi::ParamSpec button(const char* szKey, const char* szLabel, const char* szTip) {
    abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Field, "模型", abi::ParamType::Button, QVariant()); s.strTip = QString::fromUtf8(szTip); return s;
}
// 20260907 ZJH 缩放范围键只在对应模式下显示（PropertyModel::isVisible 按 lstShowWhen 判）
abi::ParamSpec scaleRange(const char* szKey, const char* szLabel, double dDef, const char* szMode) {
    abi::ParamSpec s = dbl(szKey, szLabel, abi::ParamTier::Field, "缩放", dDef, 0.1, 10.0); s.strDependKey = QStringLiteral("scaleMode"); s.lstShowWhen = {QString::fromUtf8(szMode)}; return s;
}
}
const QVector<abi::ParamSpec>& ShapeMatchParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // ---- 现场 / 模型 ----
        abi::ParamSpec roi = spec("modelRoi", "模型区域", T::Field, "模型", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};
        roi.strTip = QStringLiteral("参考图上的模型区域；在图上画或填四个数");
        v.push_back(roi);
        v.push_back(button("train", "训练", "用当前冻结帧作参考图，按模型区域建模"));
        v.push_back(button("editMask", "编辑掩模", "在参考图上画要忽略的区域（可累加多个图形）"));
        v.push_back(button("editClutter", "编辑负区域", "在参考图上画不该出现东西的区域；找到的实例若此处有杂波则按 maxClutter 剔除"));
        v.push_back(button("inspect", "检视", "在参考图上叠显模型轮廓、训练域、掩模、负区域与原点，并回显自动估计的对比度"));
        // ---- 现场 / 查找 ----
        v.push_back(dbl("minScore", "最低分数", T::Field, "查找", 0.5, 0.1, 1.0));
        abi::ParamSpec a0 = dbl("angleStart", "起始角", T::Field, "查找", -180.0, -180.0, 180.0); a0.strSuffix = QStringLiteral("°"); a0.nDecimals = 1; v.push_back(a0);
        abi::ParamSpec ae = dbl("angleExtent", "角度范围", T::Field, "查找", 360.0, 0.0, 360.0); ae.strSuffix = QStringLiteral("°"); ae.nDecimals = 1; v.push_back(ae);
        v.push_back(dbl("maxOverlap", "最大重叠", T::Field, "查找", 0.5, 0.0, 1.0));
        v.push_back(integer("numMatches", "查找个数", T::Field, "查找", 1, 1, 100, "最多返回多少个实例；标量字段永远是第 1 个"));
        abi::ParamSpec sb = spec("sortBy", "排序", T::Field, "查找", P::Enum, QStringLiteral("score"));
        sb.lstEnumText = {QStringLiteral("分数"), QStringLiteral("行"), QStringLiteral("列")}; sb.lstEnumValue = {QStringLiteral("score"), QStringLiteral("row"), QStringLiteral("col")}; v.push_back(sb);
        // ---- 现场 / 缩放 ----
        abi::ParamSpec sm = spec("scaleMode", "缩放模式", T::Field, "缩放", P::Enum, QStringLiteral("none"));
        sm.lstEnumText = {QStringLiteral("不缩放"), QStringLiteral("各向同性"), QStringLiteral("各向异性")}; sm.lstEnumValue = {QStringLiteral("none"), QStringLiteral("iso"), QStringLiteral("aniso")}; v.push_back(sm);
        v.push_back(scaleRange("isoScaleMin", "缩放下限", 0.9, "iso"));
        v.push_back(scaleRange("isoScaleMax", "缩放上限", 1.1, "iso"));
        v.push_back(scaleRange("scaleRowMin", "行缩放下限", 0.9, "aniso"));
        v.push_back(scaleRange("scaleRowMax", "行缩放上限", 1.1, "aniso"));
        v.push_back(scaleRange("scaleColMin", "列缩放下限", 0.9, "aniso"));
        v.push_back(scaleRange("scaleColMax", "列缩放上限", 1.1, "aniso"));
        // ---- 判定 ----
        v.push_back(dbl("scoreMin", "分数下限", T::Judge, "判定", 0.7, 0.0, 1.0));
        v.push_back(integer("countMin", "个数下限", T::Judge, "判定", 1, 0, 100, "0 = 不判个数"));
        // ---- 专家 ----
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        v.push_back(spec("refImage", "参考图", T::Expert, "模型", P::Text, QString()));
        v.push_back(spec("modelFile", "模型文件", T::Expert, "模型", P::Text, QString()));
        v.push_back(spec("maskFile", "掩模文件", T::Expert, "模型", P::Text, QString()));
        v.push_back(spec("clutterFile", "负区域文件", T::Expert, "模型", P::Text, QString()));
        v.push_back(integer("trainRequest", "训练计数", T::Expert, "模型", 0, 0, 1000000000));
        v.push_back(integer("numLevels", "金字塔层数", T::Expert, "建模", 0, 0, 10, "0 = auto"));
        v.push_back(integer("contrast", "对比度（高阈）", T::Expert, "建模", 0, 0, 255, "0 = auto；滞后阈值的高阈"));
        v.push_back(integer("contrastLow", "对比度（低阈）", T::Expert, "建模", 0, 0, 255, "0 = auto；必须 ≤ 高阈"));
        v.push_back(integer("minContrast", "最小对比度", T::Expert, "建模", 0, 0, 255, "0 = auto；查找时边缘至少要有的对比度，抗噪用"));
        abi::ParamSpec po = spec("polarity", "极性", T::Expert, "建模", P::Enum, QStringLiteral("use_polarity"));
        po.lstEnumText = {QStringLiteral("使用极性"), QStringLiteral("忽略全局极性"), QStringLiteral("忽略局部极性")};
        po.lstEnumValue = {QStringLiteral("use_polarity"), QStringLiteral("ignore_global_polarity"), QStringLiteral("ignore_local_polarity")}; v.push_back(po);
        v.push_back(integer("maxDeformation", "最大形变", T::Expert, "建模", 0, 0, 32, "像素；0 = 不允许形变"));
        v.push_back(dbl("greediness", "贪婪度", T::Expert, "查找", 0.9, 0.0, 1.0));
        abi::ParamSpec sp = spec("subpixel", "亚像素", T::Expert, "查找", P::Enum, QStringLiteral("least_squares_high"));
        sp.lstEnumText = {QStringLiteral("无"), QStringLiteral("插值"), QStringLiteral("最小二乘"), QStringLiteral("最小二乘（高）"), QStringLiteral("最小二乘（极高）")};
        sp.lstEnumValue = {QStringLiteral("none"), QStringLiteral("interpolation"), QStringLiteral("least_squares"), QStringLiteral("least_squares_high"), QStringLiteral("least_squares_very_high")}; v.push_back(sp);
        v.push_back(integer("timeoutMs", "超时", T::Expert, "查找", 0, 0, 60000, "毫秒；0 = 不限。超时按「未找到」处理"));
        v.push_back(dbl("originRow", "原点行偏移", T::Expert, "原点", 0.0, -10000.0, 10000.0, "相对训练域重心，参考图方向，像素"));
        v.push_back(dbl("originCol", "原点列偏移", T::Expert, "原点", 0.0, -10000.0, 10000.0));
        v.push_back(integer("clutterContrast", "杂波对比度", T::Expert, "负区域", 0, 0, 255, "0 = auto；必须 ≥ 最小对比度"));
        v.push_back(dbl("maxClutter", "杂波上限", T::Expert, "负区域", 0.1, 0.0, 1.0, "负区域内杂波分数超过它的实例被剔除"));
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
    m_strMaskFile = c.value(QStringLiteral("maskFile")).toString();
    m_strClutterFile = c.value(QStringLiteral("clutterFile")).toString();
    m_nTrainRequest = c.value(QStringLiteral("trainRequest")).toInt();
    const QVariantMap r = c.value(QStringLiteral("modelRoi")).toMap();
    m_roi.dR1 = r.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = r.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r.value(QStringLiteral("c2")).toDouble();
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_dAngleStart = c.value(QStringLiteral("angleStart")).toDouble();
    m_dAngleExtent = c.value(QStringLiteral("angleExtent")).toDouble();
    m_dMaxOverlap = c.value(QStringLiteral("maxOverlap")).toDouble();
    m_nNumMatches = c.value(QStringLiteral("numMatches")).toInt();
    m_strSortBy = c.value(QStringLiteral("sortBy")).toString();
    m_nCountMin = c.value(QStringLiteral("countMin")).toInt();
    m_strScaleMode = c.value(QStringLiteral("scaleMode")).toString();
    m_dIsoScaleMin = c.value(QStringLiteral("isoScaleMin")).toDouble(); m_dIsoScaleMax = c.value(QStringLiteral("isoScaleMax")).toDouble();
    m_dScaleRowMin = c.value(QStringLiteral("scaleRowMin")).toDouble(); m_dScaleRowMax = c.value(QStringLiteral("scaleRowMax")).toDouble();
    m_dScaleColMin = c.value(QStringLiteral("scaleColMin")).toDouble(); m_dScaleColMax = c.value(QStringLiteral("scaleColMax")).toDouble();
    m_nNumLevels = c.value(QStringLiteral("numLevels")).toInt();
    m_nContrast = c.value(QStringLiteral("contrast")).toInt();
    m_nContrastLow = c.value(QStringLiteral("contrastLow")).toInt();
    m_nMinContrast = c.value(QStringLiteral("minContrast")).toInt();
    m_strPolarity = c.value(QStringLiteral("polarity")).toString();
    m_nMaxDeformation = c.value(QStringLiteral("maxDeformation")).toInt();
    m_dGreediness = c.value(QStringLiteral("greediness")).toDouble();
    m_strSubpixel = c.value(QStringLiteral("subpixel")).toString();
    m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();
    m_dOriginRow = c.value(QStringLiteral("originRow")).toDouble(); m_dOriginCol = c.value(QStringLiteral("originCol")).toDouble();
    m_nClutterContrast = c.value(QStringLiteral("clutterContrast")).toInt();
    m_dMaxClutter = c.value(QStringLiteral("maxClutter")).toDouble();
    m_dScoreMin = c.value(QStringLiteral("scoreMin")).toDouble();
    // 20260907 ZJH 两键区间关系 validate 管不了（它只按单键 varMin/varMax 钳）；这里用 fail-closed 写法 !(a <= b)，NaN 也拦住
    if (m_strScaleMode == QStringLiteral("iso") && !(m_dIsoScaleMin <= m_dIsoScaleMax)) { if (pErr) *pErr = QStringLiteral("isoScaleMin 必须 ≤ isoScaleMax"); return false; }
    if (m_strScaleMode == QStringLiteral("aniso")) {
        if (!(m_dScaleRowMin <= m_dScaleRowMax)) { if (pErr) *pErr = QStringLiteral("scaleRowMin 必须 ≤ scaleRowMax"); return false; }
        if (!(m_dScaleColMin <= m_dScaleColMax)) { if (pErr) *pErr = QStringLiteral("scaleColMin 必须 ≤ scaleColMax"); return false; }
    }
    if (m_nContrastLow > 0 && m_nContrast > 0 && m_nContrastLow > m_nContrast) { if (pErr) *pErr = QStringLiteral("contrastLow 必须 ≤ contrast（高阈）"); return false; }
    if (m_nClutterContrast > 0 && m_nMinContrast > 0 && m_nClutterContrast < m_nMinContrast) { if (pErr) *pErr = QStringLiteral("clutterContrast 必须 ≥ minContrast"); return false; }
    return true;
}
bool ShapeMatchParams::modelSourceDiffers(const ShapeMatchParams& o) const {
    return m_strRefImage != o.m_strRefImage || m_strModelFile != o.m_strModelFile || m_nTrainRequest != o.m_nTrainRequest;
}
bool ShapeMatchParams::modelBuildInputsDiffer(const ShapeMatchParams& o) const {
    return m_roi.dR1 != o.m_roi.dR1 || m_roi.dC1 != o.m_roi.dC1 || m_roi.dR2 != o.m_roi.dR2 || m_roi.dC2 != o.m_roi.dC2
        || m_strMaskFile != o.m_strMaskFile || m_strClutterFile != o.m_strClutterFile
        || m_strScaleMode != o.m_strScaleMode
        || m_dIsoScaleMin != o.m_dIsoScaleMin || m_dIsoScaleMax != o.m_dIsoScaleMax
        || m_dScaleRowMin != o.m_dScaleRowMin || m_dScaleRowMax != o.m_dScaleRowMax || m_dScaleColMin != o.m_dScaleColMin || m_dScaleColMax != o.m_dScaleColMax
        || m_nNumLevels != o.m_nNumLevels || m_nContrast != o.m_nContrast || m_nContrastLow != o.m_nContrastLow || m_nMinContrast != o.m_nMinContrast
        || m_strPolarity != o.m_strPolarity || m_nMaxDeformation != o.m_nMaxDeformation
        || m_dOriginRow != o.m_dOriginRow || m_dOriginCol != o.m_dOriginCol
        || m_nClutterContrast != o.m_nClutterContrast || m_dMaxClutter != o.m_dMaxClutter;
}
void ShapeMatchParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("refImage"), m_strRefImage);
    o.insert(QStringLiteral("modelFile"), m_strModelFile);
    o.insert(QStringLiteral("maskFile"), m_strMaskFile);
    o.insert(QStringLiteral("clutterFile"), m_strClutterFile);
    o.insert(QStringLiteral("trainRequest"), m_nTrainRequest);
    o.insert(QStringLiteral("modelRoi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("angleStart"), m_dAngleStart);
    o.insert(QStringLiteral("angleExtent"), m_dAngleExtent);
    o.insert(QStringLiteral("maxOverlap"), m_dMaxOverlap);
    o.insert(QStringLiteral("numMatches"), m_nNumMatches);
    o.insert(QStringLiteral("sortBy"), m_strSortBy);
    o.insert(QStringLiteral("countMin"), m_nCountMin);
    o.insert(QStringLiteral("scaleMode"), m_strScaleMode);
    o.insert(QStringLiteral("isoScaleMin"), m_dIsoScaleMin); o.insert(QStringLiteral("isoScaleMax"), m_dIsoScaleMax);
    o.insert(QStringLiteral("scaleRowMin"), m_dScaleRowMin); o.insert(QStringLiteral("scaleRowMax"), m_dScaleRowMax);
    o.insert(QStringLiteral("scaleColMin"), m_dScaleColMin); o.insert(QStringLiteral("scaleColMax"), m_dScaleColMax);
    o.insert(QStringLiteral("numLevels"), m_nNumLevels);
    o.insert(QStringLiteral("contrast"), m_nContrast);
    o.insert(QStringLiteral("contrastLow"), m_nContrastLow);
    o.insert(QStringLiteral("minContrast"), m_nMinContrast);
    o.insert(QStringLiteral("polarity"), m_strPolarity);
    o.insert(QStringLiteral("maxDeformation"), m_nMaxDeformation);
    o.insert(QStringLiteral("greediness"), m_dGreediness);
    o.insert(QStringLiteral("subpixel"), m_strSubpixel);
    o.insert(QStringLiteral("timeoutMs"), m_nTimeoutMs);
    o.insert(QStringLiteral("originRow"), m_dOriginRow); o.insert(QStringLiteral("originCol"), m_dOriginCol);
    o.insert(QStringLiteral("clutterContrast"), m_nClutterContrast);
    o.insert(QStringLiteral("maxClutter"), m_dMaxClutter);
    o.insert(QStringLiteral("scoreMin"), m_dScoreMin);
}
void ShapeMatchParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 20260903 ZJH 同一条校验路径：坏值钳回来，load(save()) 恒等
}
}
```

- [ ] **Step 4: 编译 + 跑（绿）**

Run: `cmake --build --preset debug --target quartz_tool_shapematch`，然后 `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestShapeMatch.cpp*"`
Expected: `RESULT total=3 passed=3 failed=0`。再跑 `-SourceFilter "*TestParamSpecInvariants*"` 确认新键的哨兵缺省全部落在 varMin/varMax 内（`failed=0`）。

- [ ] **Step 5: DEVLOG + 提交**

```bash
git add src/06检测工具/02形状匹配/ShapeMatchParams.h src/06检测工具/02形状匹配/ShapeMatchParams.cpp src/tests/TestShapeMatch.cpp DEVLOG.md
git diff --staged --stat
git commit -m "feat(tools): SM Task 2 形状匹配参数补齐——缩放/多实例/原点/负区域/对比度三键与区间校验"
```

---

### Task 3: ShapeMatchTool 迁移到通用形状模型（训练 / 加载 / 查找 / 资产文件）

**Files:**
- Modify: `src/06检测工具/02形状匹配/ShapeMatchTool.h`（全文替换）
- Modify: `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`（全文替换）
- Modify: `src/tests/TestShapeMatch.cpp`（三个既有用例改后缀与文件断言；新增四个用例）

**Interfaces:**
- Consumes: Task 2 的全部访问器；C2 辅助函数；C3 命名。
- Produces（Task 4/5/9/11 依赖）：
  - 输出字段：`base row col angle score scaleRow scaleCol clutterScore count found rows cols angles scores scaleRows scaleCols ok items overlay`
  - 资产：`<stem>.gshm`、`<stem>.contours.hobj`（模型坐标系、原点已偏移）、`<stem>.model.json`（键：`refImage maskFile clutterFile roi{r1,c1,r2,c2} domainCentroidRow domainCentroidCol originRow originCol contrastLow contrastHigh minContrast numLevels trainedAt paramDigest`），stem = `resolveRecipePath(modelFile 非空 ? modelFile : refImage)` 去掉最后一个扩展名（`x.ref.png` → `x.ref`）
  - 基准系：`base = hom_mat_2d(实例1) ∘ Translate(−refRow, −refCol)`，`refRow/Col = 训练域重心 + 原点偏移`（参考图坐标）

- [ ] **Step 1: 改既有测试（红）**

`TestShapeMatch.cpp` 前两个用例：`strModel` 从 `model.shm` 改为 `model.gshm`；第一个用例 `CHECK(QFile::exists(strModel));` 后追加：

```cpp
    CHECK(QFile::exists(strDir + QStringLiteral("/model.contours.hobj")));
    CHECK(QFile::exists(strDir + QStringLiteral("/model.model.json")));
    CHECK(table.scalar("形状匹配.count")[0].toInt() == 1);
    CHECK(table.scalar("形状匹配.scaleRow")[0].toDouble() == doctest::Approx(1.0).epsilon(0.01));
    CHECK(std::isnan(table.scalar("形状匹配.clutterScore")[0].toDouble()));   // 未启用负区域 = NaN
```

文件末尾追加四个用例（C1 里的 `Rig`/`moved`/`tempDir` 若本文件没有，把 C1 的那几个辅助函数补进本文件匿名命名空间；`synthPart/moved/roi` 已在）：

```cpp
TEST_CASE("形状匹配: 各向同性缩放——scaleRow 反映真值、base 含尺度且 scale=1 时与刚体公式一致") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("scale");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1);
    ps.set("minScore", 0.5); ps.set("scaleMode", "iso"); ps.set("isoScaleMin", 0.8); ps.set("isoScaleMax", 1.4);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(moved(synthPart(), 5.0, -8.0, 15.0, 1.2));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.b("found"));
    CHECK(rig.d("scaleRow") == doctest::Approx(1.2).epsilon(0.02));
    CHECK(rig.d("scaleCol") == doctest::Approx(1.2).epsilon(0.02));
    CHECK(rig.d("angle") == doctest::Approx(15.0).epsilon(0.02));
    // 20260907 ZJH 真值：参考图点 (100,110)（训练域重心）经同一变换应落到哪——用 HALCON 自己的矩阵算，不手推三角函数
    HHomMat2D truth; truth.HomMat2dIdentity();
    truth = truth.HomMat2dRotate(15.0 * 3.14159265358979 / 180.0, 100.0, 100.0);
    truth = truth.HomMat2dScale(1.2, 1.2, 100.0, 100.0);
    truth = truth.HomMat2dTranslate(5.0, -8.0);
    double dTc = 0; const double dTr = truth.AffineTransPoint2d(100.0, 110.0, &dTc);
    const HHomMat2D base = rig.table.frameMat("形状匹配.base");
    double dBc = 0; const double dBr = base.AffineTransPoint2d(100.0, 110.0, &dBc);
    CHECK(dBr == doctest::Approx(dTr).epsilon(0.003));   // 约 0.3 px
    CHECK(dBc == doctest::Approx(dTc).epsilon(0.003));
    // 尺度 1 时 base 与旧刚体公式逐元素相等
    ps.set("scaleMode", "none");
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 建模输入变了：当场重训
    rig.setImage(moved(synthPart(), 20.0, 15.0, 10.0));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const HHomMat2D base2 = rig.table.frameMat("形状匹配.base");
    HHomMat2D rigid; rigid.VectorAngleToRigid(100.0, 110.0, 0.0, rig.d("row"), rig.d("col"), rig.d("angle") * 3.14159265358979 / 180.0);
    const HTuple htA = base2.ConvertToTuple(), htB = rigid.ConvertToTuple();
    REQUIRE(htA.Length() == 6);
    for (Hlong i = 0; i < 6; ++i) CHECK(htA[i].D() == doctest::Approx(htB[i].D()).epsilon(1e-6));
}
TEST_CASE("形状匹配: 原点偏移——row/col 相对无偏移恰好移动 R(θ)·(10,20)") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("origin");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1); ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(moved(synthPart(), 20.0, 15.0, 30.0));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const double dRow0 = rig.d("row"), dCol0 = rig.d("col"), dAngle = rig.d("angle") * 3.14159265358979 / 180.0;
    ps.set("originRow", 10.0); ps.set("originCol", 20.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    // 20260907 ZJH 原点在模型坐标系里向 (+10 行, +20 列) 偏移，找到的原点位置 = 无偏移位置 + R(θ)·(10,20)。
    // HALCON 行列系的旋转：row' = row·cosθ − col·sinθ，col' = row·sinθ + col·cosθ（与 hom_mat2d_rotate 一致，角度正向 = 逆时针）
    const double dExpRow = dRow0 + 10.0 * std::cos(dAngle) - 20.0 * std::sin(dAngle);
    const double dExpCol = dCol0 + 10.0 * std::sin(dAngle) + 20.0 * std::cos(dAngle);
    CHECK(rig.d("row") == doctest::Approx(dExpRow).epsilon(0.001));
    CHECK(rig.d("col") == doctest::Approx(dExpCol).epsilon(0.001));
    // 同一张图，base 把参考图上「偏移后的原点」(110,130) 映到找到的 row/col
    const HHomMat2D base = rig.table.frameMat("形状匹配.base");
    double dBc = 0; const double dBr = base.AffineTransPoint2d(110.0, 130.0, &dBc);
    CHECK(dBr == doctest::Approx(rig.d("row")).epsilon(0.001));
    CHECK(dBc == doctest::Approx(rig.d("col")).epsilon(0.001));
}
TEST_CASE("形状匹配: 旧版 .shm——有参考图自动重训成 .gshm，无参考图 ConfigError 含「旧版」") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("legacy");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    // 真做一份经典 .shm，模拟升级前留下的文件
    HImage ref; ref.ReadImage(strRef.toStdString().c_str());
    HRegion r; r.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    HShapeModel old; old.CreateShapeModel(ref.ReduceDomain(r), HTuple("auto"), -3.14, 6.28, HTuple("auto"), HTuple("auto"), "use_polarity", HTuple("auto"), HTuple("auto"));
    const QString strOld = strDir + QStringLiteral("/model.shm");
    old.WriteShapeModel(strOld.toStdString().c_str());
    ParamSet ps;
    ps.set("modelFile", strOld); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));   // 参数合法；没有可用模型是状态，run 报
    Rig rig(synthPart());
    CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.ctx.strError.contains("旧版"));
    ps.set("refImage", strRef);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strDir + QStringLiteral("/model.gshm")));
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}
TEST_CASE("形状匹配: 只改查找期键不重训但必须生效——minScore 提到 0.99 就找不到，降回来又找到") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("search");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1); ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const QFileInfo fi(strDir + QStringLiteral("/ref.gshm"));
    const QDateTime tTrained = fi.lastModified();
    Rig rig(moved(synthPart(), 3.0, 3.0, 5.0).AddNoiseWhite(40.0));   // 加噪让分数明显低于 0.99
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.b("found"));
    ps.set("minScore", 0.99);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(QFileInfo(strDir + QStringLiteral("/ref.gshm")).lastModified() == tTrained);   // 没重训
    ps.set("minScore", 0.5);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}
```

需要 `#include <QDateTime>`、`#include <QFileInfo>`。`HHomMat2D::ConvertToTuple()` 的名字请在 HHomMat2D.h 里确认（Global 3；HDataBase 派生类通常提供）。

Run: `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestShapeMatch.cpp*"`
Expected: 编译通过、多条 FAIL（`.gshm` 不存在、`count` 缺键、`scaleRow` 缺键等）。

- [ ] **Step 2: 写 `ShapeMatchTool.h`**

```cpp
#pragma once
#include "ITool.h"
#include "ShapeMatchParams.h"
#include <HalconCpp.h>
#include <memory>
namespace quartz::tools {
// 20260907 ZJH 形状匹配 SM 升级（设计 §3/§5）：HALCON 通用形状模型。模型在 applyParams 里建（唯一允许的重活，一次点击一次），
// 落盘 <stem>.gshm + <stem>.contours.hobj + <stem>.model.json；训练域 = ROI − 掩模；负区域训练前设置；原点 = 训练域重心 + 偏移。
// base = hom_mat_2d(实例 1) ∘ Translate(−refRow, −refCol)，refRow/refCol 是**建这份模型时**训练域重心加原点偏移的快照（终审 C1 的契约不变）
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
    bool train(QString* pErr);
    bool loadModel(QString* pErr);
    void applyTrainParams(const HalconCpp::HShapeModel& model) const;   // 训练期参数（Global 13）→ 训练前的模型
    void applySearchParams() const;                                       // 查找期参数 → m_model；模型是状态机，每次 applyParams 末尾都要写
    bool loadRegionFile(const QString& strRel, const HalconCpp::HImage& ref, const char* szWhat, HalconCpp::HRegion* pOut, QString* pErr) const;
    bool isLegacyModelFile() const;                                       // modelFile 以 .shm 结尾（裁定 R1）
    QString assetStem() const;                                            // C3：去掉最后一个扩展名
    QString modelPath() const { const QString s = assetStem(); return s.isEmpty() ? s : s + QStringLiteral(".gshm"); }
    QString contoursPath() const { const QString s = assetStem(); return s.isEmpty() ? s : s + QStringLiteral(".contours.hobj"); }
    QString modelJsonPath() const { const QString s = assetStem(); return s.isEmpty() ? s : s + QStringLiteral(".model.json"); }
    bool writeModelJson(double dCentRow, double dCentCol, QString* pErr) const;
    bool readModelJson(double* pCentRow, double* pCentCol, QString* pErr) const;
    ShapeMatchParams          m_params;
    HalconCpp::HShapeModel    m_model;
    HalconCpp::HXLDCont       m_contours;      // 模型轮廓（模型坐标系，原点已偏移），画叠加用
    bool                      m_bHasModel = false;
    bool                      m_bParamsEverSet = false;
    bool                      m_bClutter = false;   // 当前这份模型训练时带了负区域
    double                    m_dRefRow = 0.0;      // 参考图上的原点位置（训练域重心 + 偏移）快照
    double                    m_dRefCol = 0.0;
    QString                   m_strNoModelReason;
};
}
```

- [ ] **Step 3: 写 `ShapeMatchTool.cpp`**

先放 C2 的匿名命名空间辅助函数，然后：

```cpp
QVector<abi::FieldDesc> ShapeMatchTool::outputFields() const {
    return {field("base", "基准坐标系", QMetaType::UnknownType),
            field("row", "行", QMetaType::Double, "px"), field("col", "列", QMetaType::Double, "px"), field("angle", "角度", QMetaType::Double, "°"),
            field("score", "分数", QMetaType::Double), field("scaleRow", "行尺度", QMetaType::Double), field("scaleCol", "列尺度", QMetaType::Double),
            field("clutterScore", "杂波分数", QMetaType::Double), field("count", "个数", QMetaType::Int), field("found", "找到", QMetaType::Bool),
            field("rows", "行（全部）", QMetaType::QVariantList, "px", true), field("cols", "列（全部）", QMetaType::QVariantList, "px", true),
            field("angles", "角度（全部）", QMetaType::QVariantList, "°", true), field("scores", "分数（全部）", QMetaType::QVariantList, "", true),
            field("scaleRows", "行尺度（全部）", QMetaType::QVariantList, "", true), field("scaleCols", "列尺度（全部）", QMetaType::QVariantList, "", true),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
bool ShapeMatchTool::isLegacyModelFile() const { return m_params.modelFile().endsWith(QStringLiteral(".shm"), Qt::CaseInsensitive); }
QString ShapeMatchTool::assetStem() const {
    const QString strBase = !m_params.modelFile().isEmpty() ? abi::resolveRecipePath(m_params.modelFile()) : abi::resolveRecipePath(m_params.refImage());
    if (strBase.isEmpty()) return QString();
    const int nSlash = strBase.lastIndexOf(QLatin1Char('/'));
    const int nDot = strBase.lastIndexOf(QLatin1Char('.'));
    return nDot > nSlash ? strBase.left(nDot) : strBase;
}
bool ShapeMatchTool::loadRegionFile(const QString& strRel, const HalconCpp::HImage& ref, const char* szWhat, HalconCpp::HRegion* pOut, QString* pErr) const {
    const QString strPath = abi::resolveRecipePath(strRel);
    if (!QFile::exists(strPath)) { if (pErr) *pErr = QStringLiteral("%1文件不存在：%2").arg(QString::fromUtf8(szWhat), strPath); return false; }
    pOut->ReadRegion(strPath.toStdString().c_str());
    double dR = 0, dC = 0;
    if (pOut->AreaCenter(&dR, &dC) <= 0) { if (pErr) *pErr = QStringLiteral("%1为空：%2").arg(QString::fromUtf8(szWhat), strPath); return false; }
    // 20260907 ZJH 区域必须整个落在参考图内：与全图矩形做差，剩下面积 > 0 就是画到图外了
    HalconCpp::HRegion full;
    full.GenRectangle1(0.0, 0.0, static_cast<double>(ref.Height().L() - 1), static_cast<double>(ref.Width().L() - 1));
    if (pOut->Difference(full).AreaCenter(&dR, &dC) > 0) { if (pErr) *pErr = QStringLiteral("%1超出参考图：%2").arg(QString::fromUtf8(szWhat), strPath); return false; }
    return true;
}
void ShapeMatchTool::applyTrainParams(const HalconCpp::HShapeModel& model) const {
    setParam(model, "num_levels", autoOr(m_params.numLevels()));
    setParam(model, "optimization", HalconCpp::HTuple("auto"));
    setParam(model, "metric", HalconCpp::HTuple(m_params.polarity().toUtf8().constData()));
    // 20260907 ZJH 经典单值 Contrast 等于「低阈 = 高阈」；旧方案只有 contrast 时沿用这个语义，别让低阈悄悄变成 auto
    const int nLow = m_params.contrastLow() > 0 ? m_params.contrastLow() : m_params.contrast();
    setParam(model, "contrast_high", autoOr(m_params.contrast()));
    setParam(model, "contrast_low", autoOr(nLow));
    setParam(model, "min_contrast", autoOr(m_params.minContrast()));
    if (m_params.scaleMode() == QStringLiteral("iso")) {
        setParam(model, "iso_scale_min", HalconCpp::HTuple(m_params.isoScaleMin()));
        setParam(model, "iso_scale_max", HalconCpp::HTuple(m_params.isoScaleMax()));
    } else if (m_params.scaleMode() == QStringLiteral("aniso")) {
        setParam(model, "scale_row_min", HalconCpp::HTuple(m_params.scaleRowMin()));
        setParam(model, "scale_row_max", HalconCpp::HTuple(m_params.scaleRowMax()));
        setParam(model, "scale_column_min", HalconCpp::HTuple(m_params.scaleColMin()));
        setParam(model, "scale_column_max", HalconCpp::HTuple(m_params.scaleColMax()));
    }
    setParam(model, "max_deformation", HalconCpp::HTuple(static_cast<Hlong>(m_params.maxDeformation())));
}
void ShapeMatchTool::applySearchParams() const {
    const double dStart = m_params.angleStartDeg() * kPi / 180.0;
    setParam(m_model, "angle_start", HalconCpp::HTuple(dStart));
    setParam(m_model, "angle_end", HalconCpp::HTuple(dStart + m_params.angleExtentDeg() * kPi / 180.0));   // 通用 API 叫 angle_end，不是 extent
    setParam(m_model, "min_score", HalconCpp::HTuple(m_params.minScore()));
    setParam(m_model, "num_matches", HalconCpp::HTuple(static_cast<Hlong>(m_params.numMatches())));
    setParam(m_model, "max_overlap", HalconCpp::HTuple(m_params.maxOverlap()));
    setParam(m_model, "greediness", HalconCpp::HTuple(m_params.greediness()));
    setParam(m_model, "subpixel", HalconCpp::HTuple(m_params.subpixel().toUtf8().constData()));
    setParam(m_model, "timeout", m_params.timeoutMs() > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_params.timeoutMs())) : HalconCpp::HTuple("false"));
}
bool ShapeMatchTool::writeModelJson(double dCentRow, double dCentCol, QString* pErr) const {
    const Rect1 r = m_params.modelRoi();
    QJsonObject o;
    o.insert(QStringLiteral("refImage"), m_params.refImage());
    o.insert(QStringLiteral("maskFile"), m_params.maskFile());
    o.insert(QStringLiteral("clutterFile"), m_params.clutterFile());
    o.insert(QStringLiteral("roi"), QJsonObject{{"r1", r.dR1}, {"c1", r.dC1}, {"r2", r.dR2}, {"c2", r.dC2}});
    o.insert(QStringLiteral("domainCentroidRow"), dCentRow);
    o.insert(QStringLiteral("domainCentroidCol"), dCentCol);
    o.insert(QStringLiteral("originRow"), m_params.originRow());
    o.insert(QStringLiteral("originCol"), m_params.originCol());
    // 20260907 ZJH 裁定 R3：训练后读回的是估计值（'auto' 已被替换成数）
    o.insert(QStringLiteral("contrastLow"), m_model.GetGenericShapeModelParam(HalconCpp::HTuple("contrast_low"))[0].D());
    o.insert(QStringLiteral("contrastHigh"), m_model.GetGenericShapeModelParam(HalconCpp::HTuple("contrast_high"))[0].D());
    o.insert(QStringLiteral("minContrast"), m_model.GetGenericShapeModelParam(HalconCpp::HTuple("min_contrast"))[0].D());
    o.insert(QStringLiteral("numLevels"), static_cast<qint64>(m_model.GetGenericShapeModelParam(HalconCpp::HTuple("num_levels"))[0].L()));
    o.insert(QStringLiteral("trainedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    QJsonObject build; m_params.toJson(build);
    o.insert(QStringLiteral("paramDigest"), QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(build).toJson(QJsonDocument::Compact), QCryptographicHash::Md5).toHex()));
    QFile f(modelJsonPath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (pErr) *pErr = QStringLiteral("写训练摘要失败：%1").arg(f.fileName()); return false; }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return true;
}
bool ShapeMatchTool::readModelJson(double* pCentRow, double* pCentCol, QString* pErr) const {
    QFile f(modelJsonPath());
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QStringLiteral("训练摘要不存在：%1").arg(f.fileName()); return false; }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (!o.contains(QStringLiteral("domainCentroidRow")) || !o.contains(QStringLiteral("domainCentroidCol"))) { if (pErr) *pErr = QStringLiteral("训练摘要缺重心：%1").arg(f.fileName()); return false; }
    *pCentRow = o.value(QStringLiteral("domainCentroidRow")).toDouble();
    *pCentCol = o.value(QStringLiteral("domainCentroidCol")).toDouble();
    return true;
}
bool ShapeMatchTool::train(QString* pErr) {
    const QString strRef = abi::resolveRecipePath(m_params.refImage());
    if (strRef.isEmpty()) { if (pErr) *pErr = QStringLiteral("refImage 为空，无法训练"); return false; }
    try {
        HalconCpp::HImage ref;
        ref.ReadImage(strRef.toStdString().c_str());
        if (ref.CountChannels() > 1) ref = ref.Rgb1ToGray();
        const Rect1 r = m_params.modelRoi();
        HalconCpp::HRegion roi;
        roi.GenRectangle1(r.dR1, r.dC1, r.dR2, r.dC2);
        HalconCpp::HRegion domain = roi;
        if (!m_params.maskFile().isEmpty()) {
            HalconCpp::HRegion mask;
            if (!loadRegionFile(m_params.maskFile(), ref, "掩模", &mask, pErr)) { m_bHasModel = false; return false; }
            domain = roi.Difference(mask);   // 20260907 ZJH 训练域 = ROI − 掩模：HALCON 以模板图的 domain 为模型 ROI，掩模不需要别的 API
        }
        double dCentRow = 0, dCentCol = 0;
        if (domain.AreaCenter(&dCentRow, &dCentCol) <= 0) { if (pErr) *pErr = QStringLiteral("训练区为空（被掩模全部遮住或区域尺寸为 0）"); m_bHasModel = false; return false; }
        HalconCpp::HRegion clutter;
        m_bClutter = !m_params.clutterFile().isEmpty();
        if (m_bClutter && !loadRegionFile(m_params.clutterFile(), ref, "负区域", &clutter, pErr)) { m_bHasModel = false; return false; }
        HalconCpp::HShapeModel model;
        model.CreateGenericShapeModel();
        applyTrainParams(model);
        if (m_bClutter) {
            // 20260907 ZJH 训练前设负区域：文档保证此时按模板坐标给、变换自动估计；训练后再设就得自己给 clutter_hom_mat_2d
            model.SetGenericShapeModelObject(clutter, HalconCpp::HTuple("clutter_region"));
            setParam(model, "clutter_contrast", autoOr(m_params.clutterContrast()));
            setParam(model, "max_clutter", HalconCpp::HTuple(m_params.maxClutter()));
        }
        model.TrainGenericShapeModel(ref.ReduceDomain(domain));
        setParam(model, "origin_row", HalconCpp::HTuple(m_params.originRow()));
        setParam(model, "origin_column", HalconCpp::HTuple(m_params.originCol()));
        const HalconCpp::HXLDCont contours = model.GetShapeModelContours(1);   // 裁定 R8：设完原点再取
        const double dRefRow = dCentRow + m_params.originRow(), dRefCol = dCentCol + m_params.originCol();
        if (m_bClutter) {
            // 20260907 ZJH 文档：负区域不得与最终模型轮廓相交。轮廓从模型坐标系搬回参考图（平移到原点位置），转区域后与负区域求交
            HalconCpp::HHomMat2D t; t.HomMat2dIdentity(); t = t.HomMat2dTranslate(dRefRow, dRefCol);
            const HalconCpp::HRegion contReg = contours.AffineTransContourXld(t).GenRegionContourXld("margin").Union1();
            double dR = 0, dC = 0;
            if (contReg.Intersection(clutter).AreaCenter(&dR, &dC) > 0) { if (pErr) *pErr = QStringLiteral("负区域与模型轮廓相交，请把负区域画在轮廓之外"); m_bHasModel = false; return false; }
        }
        m_model = model;
        m_contours = contours;
        applySearchParams();
        const QString strModel = modelPath();
        if (!strModel.isEmpty()) {
            const int nSlash = strModel.lastIndexOf(QLatin1Char('/'));
            if (nSlash > 0) QDir().mkpath(strModel.left(nSlash));
            m_model.WriteShapeModel(strModel.toStdString().c_str());
            m_contours.WriteObject(contoursPath().toStdString().c_str());
            if (!writeModelJson(dCentRow, dCentCol, pErr)) { m_bHasModel = false; return false; }
        }
        m_dRefRow = dRefRow;
        m_dRefCol = dRefCol;
        m_strNoModelReason.clear();
        m_bHasModel = true;
        return true;
    } catch (HalconCpp::HException& e) {
        m_bHasModel = false;
        if (pErr) *pErr = QStringLiteral("训练失败（%1）：%2").arg(strRef, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
}
bool ShapeMatchTool::loadModel(QString* pErr) {
    if (isLegacyModelFile()) return false;   // 裁定 R1：旧 .shm 不读
    const QString strModel = modelPath();
    if (strModel.isEmpty() || !QFile::exists(strModel)) return false;
    try {
        double dCentRow = 0, dCentCol = 0;
        if (!readModelJson(&dCentRow, &dCentCol, pErr)) return false;   // 没有摘要就不知道原点在参考图哪里，不能拿 ROI 中心冒充
        m_model.ReadShapeModel(strModel.toStdString().c_str());
        m_bClutter = !m_params.clutterFile().isEmpty();
        if (m_bClutter) {
            // 20260907 ZJH V1 兜底（spec §5.4）：读回的模型若没带负区域，宁可重训也不能带着「以为有负区域」的模型跑
            const HalconCpp::HTuple ht = m_model.GetGenericShapeModelParam(HalconCpp::HTuple("use_clutter"));
            if (QString::fromUtf8(ht[0].S().Text()) != QStringLiteral("true")) { if (pErr) *pErr = QStringLiteral("模型文件未保存负区域，请重新训练"); return false; }
        }
        setParam(m_model, "origin_row", HalconCpp::HTuple(m_params.originRow()));
        setParam(m_model, "origin_column", HalconCpp::HTuple(m_params.originCol()));
        m_contours = m_model.GetShapeModelContours(1);
        applySearchParams();
        m_dRefRow = dCentRow + m_params.originRow();
        m_dRefCol = dCentCol + m_params.originCol();
        m_strNoModelReason.clear();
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
    const bool bTrainRequested = m_bParamsEverSet && next.trainRequest() != m_params.trainRequest();
    const bool bSourceChanged = m_bParamsEverSet && next.modelSourceDiffers(m_params);
    const bool bBuildInputsChanged = m_bParamsEverSet && next.modelBuildInputsDiffer(m_params);
    m_params = next;
    m_bParamsEverSet = true;
    QString strErr;
    if (bTrainRequested) {
        if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
        return true;
    }
    if (bBuildInputsChanged) {
        m_bHasModel = false;
        if (!m_params.refImage().isEmpty()) {
            if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
            return true;
        }
        m_strNoModelReason = QStringLiteral("未训练：模型区域/建模参数已改，而磁盘上的模型是按旧输入训的（不能复用），又没有参考图可重训 —— 请填 refImage 或递增 trainRequest 重训");
        return true;
    }
    if (!m_bHasModel || bSourceChanged) {
        m_bHasModel = false;
        if (loadModel(&strErr)) return true;
        if (!m_params.refImage().isEmpty()) {
            if (!train(&strErr)) { if (pErr) *pErr = strErr; return false; }
            return true;
        }
        if (isLegacyModelFile()) m_strNoModelReason = QStringLiteral("未训练：模型文件 %1 是旧版经典模型（.shm），本版本不再读取，请填 refImage 并点「训练」重建").arg(m_params.modelFile());
        else if (!strErr.isEmpty()) m_strNoModelReason = QStringLiteral("未训练：%1").arg(strErr);
        return true;
    }
    // 20260907 ZJH 只改了查找期键：经典 API 每次 find 传参，通用 API 的参数住在模型里，不写进去等于没改
    applySearchParams();
    return true;
}
abi::ToolStatus ShapeMatchTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("found"), {false});
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("score"), {0.0});
    for (const char* szKey : {"row", "col", "angle", "scaleRow", "scaleCol", "clutterScore"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    for (const char* szKey : {"rows", "cols", "angles", "scores", "scaleRows", "scaleCols"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    if (!m_bHasModel) {
        ctx.strError = m_strNoModelReason.isEmpty() ? QStringLiteral("未训练：没有模型文件也没有参考图") : m_strNoModelReason;
        return abi::ToolStatus::ConfigError;
    }
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        Hlong nCount = 0;
        const HalconCpp::HGenericShapeModelResult res = m_model.FindGenericShapeModel(img, &nCount);
        if (nCount <= 0) {
            ctx.strError = QStringLiteral("未找到（minScore=%1）").arg(m_params.minScore());
            return abi::ToolStatus::Ok;   // 找不到是业务结果
        }
        struct Inst { double dRow, dCol, dAngle, dSr, dSc, dScore, dClutter; HalconCpp::HHomMat2D hom; };
        QVector<Inst> vec;
        for (Hlong i = 0; i < nCount; ++i) {
            const HalconCpp::HTuple sel(i);   // 裁定 R7：0 起下标
            Inst in;
            in.dRow = res.GetGenericShapeModelResult(sel, "row")[0].D();
            in.dCol = res.GetGenericShapeModelResult(sel, "column")[0].D();
            in.dAngle = res.GetGenericShapeModelResult(sel, "angle")[0].D();
            in.dSr = res.GetGenericShapeModelResult(sel, "scale_row")[0].D();
            in.dSc = res.GetGenericShapeModelResult(sel, "scale_column")[0].D();
            in.dScore = res.GetGenericShapeModelResult(sel, "score")[0].D();
            in.dClutter = m_bClutter ? res.GetGenericShapeModelResult(sel, "clutter_score")[0].D() : dNaN;
            in.hom = HalconCpp::HHomMat2D(res.GetGenericShapeModelResult(sel, "hom_mat_2d"));
            vec.push_back(in);
        }
        // 20260907 ZJH 排序：score 保持 HALCON 顺序（分数降序）；row/col 按位置，stable 保证并列时仍按分数
        if (m_params.sortBy() == QStringLiteral("row")) std::stable_sort(vec.begin(), vec.end(), [](const Inst& a, const Inst& b) { return a.dRow != b.dRow ? a.dRow < b.dRow : a.dCol < b.dCol; });
        else if (m_params.sortBy() == QStringLiteral("col")) std::stable_sort(vec.begin(), vec.end(), [](const Inst& a, const Inst& b) { return a.dCol != b.dCol ? a.dCol < b.dCol : a.dRow < b.dRow; });
        const Inst& first = vec.front();
        // 20260907 ZJH base：参考图坐标 → 当前图坐标 = 先把参考图点平移到模型坐标系（原点在 refRow/refCol），再套 HALCON 的 hom_mat_2d（含尺度）
        HalconCpp::HHomMat2D toModel; toModel.HomMat2dIdentity(); toModel = toModel.HomMat2dTranslate(-m_dRefRow, -m_dRefCol);
        const HalconCpp::HHomMat2D base = first.hom.HomMat2dCompose(toModel);
        table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), base);
        QVariantList rows, cols, angles, scores, srs, scs;
        for (const Inst& in : vec) { rows << in.dRow; cols << in.dCol; angles << in.dAngle * 180.0 / kPi; scores << in.dScore; srs << in.dSr; scs << in.dSc; }
        table.setScalar(ctx.strNode, QStringLiteral("row"), {first.dRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {first.dCol});
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {first.dAngle * 180.0 / kPi});
        table.setScalar(ctx.strNode, QStringLiteral("score"), {first.dScore});
        table.setScalar(ctx.strNode, QStringLiteral("scaleRow"), {first.dSr});
        table.setScalar(ctx.strNode, QStringLiteral("scaleCol"), {first.dSc});
        table.setScalar(ctx.strNode, QStringLiteral("clutterScore"), {first.dClutter});
        table.setScalar(ctx.strNode, QStringLiteral("count"), {static_cast<int>(nCount)});
        table.setScalar(ctx.strNode, QStringLiteral("found"), {true});
        table.setScalar(ctx.strNode, QStringLiteral("rows"), rows); table.setScalar(ctx.strNode, QStringLiteral("cols"), cols);
        table.setScalar(ctx.strNode, QStringLiteral("angles"), angles); table.setScalar(ctx.strNode, QStringLiteral("scores"), scores);
        table.setScalar(ctx.strNode, QStringLiteral("scaleRows"), srs); table.setScalar(ctx.strNode, QStringLiteral("scaleCols"), scs);
        const bool bScoreOk = abi::CheckItem::inRange(first.dScore, m_params.scoreMin(), 1e9);
        const bool bCountOk = m_params.countMin() <= 0 || nCount >= m_params.countMin();
        const bool bOk = bScoreOk && bCountOk;
        QVector<abi::CheckItem> items;
        abi::CheckItem itScore; itScore.strName = QStringLiteral("分数"); itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("score"));
        itScore.dValue = first.dScore; itScore.dMin = m_params.scoreMin(); itScore.bOk = bScoreOk; items.push_back(itScore);
        if (m_params.countMin() > 0) {
            abi::CheckItem itCount; itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
            itCount.dValue = static_cast<double>(nCount); itCount.dMin = m_params.countMin(); itCount.strUnit = QStringLiteral("个"); itCount.bOk = bCountOk; items.push_back(itCount);
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        QVector<abi::OverlayItem> ov;
        for (int i = 0; i < vec.size(); ++i) {
            const abi::OverlayColor color = i == 0 ? (bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng) : abi::OverlayColor::Info;
            ov += contoursToOverlay(m_contours.AffineTransContourXld(vec[i].hom), color);
        }
        ov += originCross(first.dRow, first.dCol, bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        if (e.ErrorCode() == kErrTimeout) {
            // 20260907 ZJH 裁定 R4：超时是业务「未找到」，不是设备故障；表里的缺省值（found=false、count=0）已经在函数头写好
            ctx.strError = QStringLiteral("超时（timeoutMs=%1）").arg(m_params.timeoutMs());
            return abi::ToolStatus::Ok;
        }
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
```

需要的 include：`"CheckItem.h" "Overlay.h" "PathExpand.h" <QCryptographicHash> <QDateTime> <QDir> <QFile> <QJsonDocument> <QJsonObject> <QMetaType> <algorithm> <cmath> <limits>`。`HRegion::Union1()`、`HTupleElement::S()`、`HGenericShapeModelResult` 的拷贝语义请按头文件确认（Global 3）。

- [ ] **Step 4: 编译 + 跑（绿）**

Run: `cmake --build --preset debug --target quartz_tool_shapematch`，再 `-SourceFilter "*TestShapeMatch.cpp*"`
Expected: `RESULT total=7 passed=7 failed=0`。然后全量 `run_tests.ps1` → `failed=0`（`TestParamSpecInvariants`、`TestFlowEngine` 等会一起过一遍）。

- [ ] **Step 5: DEVLOG + 提交**

```bash
git add src/06检测工具/02形状匹配/ShapeMatchTool.h src/06检测工具/02形状匹配/ShapeMatchTool.cpp src/tests/TestShapeMatch.cpp DEVLOG.md
git diff --staged --stat
git commit -m "feat(tools): SM Task 3 形状匹配迁移通用形状模型——训练域/原点/缩放/多实例/基准系含尺度/资产文件/旧版处理"
```

---

### Task 4: 掩模与负区域（文件驱动）行为测试

**Files:**
- Create: `src/tests/TestShapeMatchMask.cpp`
- Modify: `src/tests/CMakeLists.txt`（`TestShapeMatchGenericApi.cpp` 行下加一行）
- Modify（仅当测试暴露缺陷时）: `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`

**Interfaces:**
- Consumes: Task 3 的 `maskFile / clutterFile` 训练逻辑与资产文件（`.contours.hobj` 在模型坐标系，`.model.json` 的 `domainCentroidRow/Col`）。
- Produces: 无新接口；本任务是掩模/负区域契约的回归网。

- [ ] **Step 1: 写测试**

文件头逐字抄 C1，然后：

```cpp
namespace {
// 20260907 ZJH 把算子写出的模型轮廓搬回参考图坐标（平移到原点位置），转成区域——"轮廓有没有落进某块区域"用面积精确回答
HRegion contoursOnRef(const QString& strStem) {
    HXLDCont cont;
    cont.ReadObject((strStem + QStringLiteral(".contours.hobj")).toStdString().c_str());
    QFile f(strStem + QStringLiteral(".model.json"));
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const double dRow = o.value("domainCentroidRow").toDouble() + o.value("originRow").toDouble();
    const double dCol = o.value("domainCentroidCol").toDouble() + o.value("originCol").toDouble();
    HHomMat2D t; t.HomMat2dIdentity(); t = t.HomMat2dTranslate(dRow, dCol);
    return cont.AffineTransContourXld(t).GenRegionContourXld("margin").Union1();
}
Hlong area(const HRegion& r) { double a = 0, b = 0; return r.AreaCenter(&a, &b); }
}
TEST_CASE("形状匹配 掩模: 盖住亮圆后模型轮廓与掩模区域面积交集为 0；不盖时 > 0；训练区全被掩住报错") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("mask");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    // 20260907 ZJH 掩模 (58,131)-(82,152)：整个盖住亮圆（行 62–78、列 132–148），与亮矩形（行 80–119、列 70–129）隔一列
    HRegion mask; mask.GenRectangle1(58.0, 131.0, 82.0, 152.0);
    const QString strMask = strDir + QStringLiteral("/mask.hobj");
    mask.WriteRegion(strMask.toStdString().c_str());
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1); ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(area(contoursOnRef(strDir + QStringLiteral("/ref")).Intersection(mask)) > 0);   // 不掩：圆的轮廓在掩模区里
    ps.set("maskFile", strMask);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 建模输入变了：当场重训
    CHECK(area(contoursOnRef(strDir + QStringLiteral("/ref")).Intersection(mask)) == 0);
    // 掩了圆之后，只有矩形的图也能找到，且原点 = 剩余训练域重心（不再是 ROI 中心）
    HImage rectOnly; rectOnly.GenImageConst("byte", 200, 200); rectOnly = rectOnly.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    rectOnly = rectOnly.PaintRegion(rect, 220.0, "fill");
    Rig rig(rectOnly);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    HRegion roiReg; roiReg.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    double dCr = 0, dCc = 0; roiReg.Difference(mask).AreaCenter(&dCr, &dCc);
    CHECK(rig.d("row") == doctest::Approx(dCr).epsilon(0.01));
    CHECK(rig.d("col") == doctest::Approx(dCc).epsilon(0.01));
    // 训练区全被掩住
    HRegion all; all.GenRectangle1(0.0, 0.0, 199.0, 199.0);
    all.WriteRegion((strDir + QStringLiteral("/all.hobj")).toStdString().c_str());
    ps.set("maskFile", strDir + QStringLiteral("/all.hobj"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains("训练区为空"));
    // 掩模超出参考图
    HRegion outside; outside.GenRectangle1(-10.0, -10.0, 20.0, 20.0);
    outside.WriteRegion((strDir + QStringLiteral("/out.hobj")).toStdString().c_str());
    ps.set("maskFile", strDir + QStringLiteral("/out.hobj"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains("超出参考图"));
    // 掩模文件不存在
    ps.set("maskFile", strDir + QStringLiteral("/nope.hobj"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains("nope.hobj"));
}
TEST_CASE("形状匹配 负区域: 区域内有杂波则剔除、无杂波则找到且 clutterScore 有限；与轮廓相交的负区域训练失败") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("clutter");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    HRegion clutter; clutter.GenRectangle1(80.0, 160.0, 120.0, 190.0);   // 零件右侧空白处
    const QString strClutter = strDir + QStringLiteral("/clutter.hobj");
    clutter.WriteRegion(strClutter.toStdString().c_str());
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1); ps.set("minScore", 0.5);
    ps.set("clutterFile", strClutter); ps.set("maxClutter", 0.1);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(synthPart());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK_FALSE(std::isnan(rig.d("clutterScore")));
    CHECK(rig.d("clutterScore") < 0.1);
    HRegion blob; blob.GenCircle(100.0, 175.0, 8.0);
    rig.setImage(synthPart().PaintRegion(blob, 220.0, "fill"));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    // 第二个实例只靠 .gshm + clutterFile 读回（V1 成立时 use_clutter=true 直接可用；否则会走重训——两种路径结果一致）
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    REQUIRE_MESSAGE(pOther->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pOther->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    // 与轮廓相交
    HRegion bad; bad.GenRectangle1(75.0, 65.0, 90.0, 80.0);   // 压住矩形左上角
    bad.WriteRegion((strDir + QStringLiteral("/bad.hobj")).toStdString().c_str());
    ps.set("clutterFile", strDir + QStringLiteral("/bad.hobj"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains("相交"));
}
```

- [ ] **Step 2: 接线、跑、修**

`src/tests/CMakeLists.txt` 加 `    TestShapeMatchMask.cpp`。

Run: `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestShapeMatchMask*"`
Expected: `RESULT total=2 passed=2 failed=0`。若失败在算子侧（不是测试写错），修 `ShapeMatchTool.cpp` 并在注释里点名是哪条断言暴露的；若 HALCON 对相交负区域自己抛异常（在我们的检查之前），把检查提前或按异常文案改断言，并记台账。

- [ ] **Step 3: DEVLOG + 提交**

```bash
git add src/tests/TestShapeMatchMask.cpp src/tests/CMakeLists.txt DEVLOG.md
# 若改了算子： git add src/06检测工具/02形状匹配/ShapeMatchTool.cpp
git diff --staged --stat
git commit -m "test(tools): SM Task 4 掩模与负区域契约——轮廓不进掩模、杂波剔除、越界/空/相交报错"
```

---

### Task 5: 多实例、排序、个数判定、超时、叠加

**Files:**
- Create: `src/tests/TestShapeMatchMulti.cpp`
- Modify: `src/tests/CMakeLists.txt`
- Modify（仅当测试暴露缺陷时）: `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`

**Interfaces:**
- Consumes: Task 3 的 `numMatches / sortBy / countMin / timeoutMs` 与列表字段。

- [ ] **Step 1: 写测试**

文件头逐字抄 C1，然后：

```cpp
namespace {
// 20260907 ZJH 三个零件：原点（训练域重心）分别在 (100,110)、(250,110)、(100,260)——行相同的两个靠列区分，列相同的靠行区分，三种排序结果都唯一
HImage threeParts() {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 30.0);
    const double offs[3][2] = {{0.0, 0.0}, {150.0, 0.0}, {0.0, 150.0}};
    for (const auto& o : offs) {
        HRegion rect; rect.GenRectangle1(80.0 + o[0], 70.0 + o[1], 119.0 + o[0], 129.0 + o[1]);
        HRegion dot;  dot.GenCircle(70.0 + o[0], 140.0 + o[1], 8.0);
        img = img.PaintRegion(rect, 220.0, "fill").PaintRegion(dot, 220.0, "fill");
    }
    return img;
}
std::unique_ptr<ITool> trained(ToolRegistry& registry, const QString& strDir, ParamSet* pPs) {
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    pPs->set("refImage", strRef); pPs->set("modelRoi", roi(60, 60, 140, 160)); pPs->set("trainRequest", 1); pPs->set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(*pPs, &strErr), strErr.toStdString());
    return pTool;
}
void checkPositions(const Rig& rig, const double exp[3][2]) {
    const QVariantList rows = rig.lst("rows"), cols = rig.lst("cols");
    REQUIRE(rows.size() == 3);
    REQUIRE(cols.size() == 3);
    for (int i = 0; i < 3; ++i) {
        CHECK(rows[i].toDouble() == doctest::Approx(exp[i][0]).epsilon(0.005));   // 0.5 px
        CHECK(cols[i].toDouble() == doctest::Approx(exp[i][1]).epsilon(0.005));
    }
    CHECK(rig.d("row") == doctest::Approx(rows[0].toDouble()));   // 标量 = 列表第 1 个
    CHECK(rig.d("col") == doctest::Approx(cols[0].toDouble()));
}
}
TEST_CASE("形状匹配 多实例: 找到 3 个、三种排序顺序精确、numMatches 截断") {
    ToolRegistry registry;
    const QString strDir = tempDir("multi");
    DirGuard guard{strDir};
    ParamSet ps;
    ps.set("numMatches", 5);
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    Rig rig(threeParts());
    QString strErr;
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 3);
    CHECK(rig.lst("scores").size() == 3);
    CHECK(rig.lst("angles").size() == 3);
    ps.set("sortBy", "row");
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const double byRow[3][2] = {{100.0, 110.0}, {100.0, 260.0}, {250.0, 110.0}};
    checkPositions(rig, byRow);
    ps.set("sortBy", "col");
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const double byCol[3][2] = {{100.0, 110.0}, {250.0, 110.0}, {100.0, 260.0}};
    checkPositions(rig, byCol);
    ps.set("sortBy", "score");
    ps.set("numMatches", 2);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 2);
    CHECK(rig.lst("rows").size() == 2);
    // 叠加：2 个实例各一组轮廓 + 原点十字 2 条；第 1 个 Ok 色、其余 Info 色
    const QVector<OverlayItem> ov = overlaysFromList(rig.lst("overlay"));
    REQUIRE(ov.size() >= 4);
    CHECK(ov.front().color == OverlayColor::Ok);
    int nInfo = 0; for (const OverlayItem& it : ov) if (it.color == OverlayColor::Info) ++nInfo;
    CHECK(nInfo >= 1);
}
TEST_CASE("形状匹配 个数判定: countMin 决定 ok 与「个数」检查项；countMin=0 不生成该项") {
    ToolRegistry registry;
    const QString strDir = tempDir("count");
    DirGuard guard{strDir};
    ParamSet ps;
    ps.set("numMatches", 5); ps.set("countMin", 3);
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    Rig rig(threeParts());
    QString strErr;
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("ok"));
    QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
    REQUIRE(items.size() == 2);
    CHECK(items[1].strName == "个数");
    CHECK(items[1].dValue == doctest::Approx(3.0));
    CHECK(items[1].bOk);
    ps.set("countMin", 4);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("ok"));
    items = checkItemsFromList(rig.lst("items"));
    REQUIRE(items.size() == 2);
    CHECK_FALSE(items[1].bOk);
    ps.set("countMin", 0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("ok"));
    CHECK(checkItemsFromList(rig.lst("items")).size() == 1);
    // 未找到 + countMin=0 仍然 ok=false（「未找到 = 不通过」的旧契约）
    HImage blank; blank.GenImageConst("byte", 200, 200);
    rig.setImage(blank);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK_FALSE(rig.b("ok"));
    CHECK(rig.n("count") == 0);
    CHECK(std::isnan(rig.d("row")));
    CHECK(rig.lst("rows").isEmpty());
}
TEST_CASE("形状匹配 超时: timeoutMs=1 大图 → 状态 Ok、found=false、文案含「超时」") {
    ToolRegistry registry;
    const QString strDir = tempDir("timeout");
    DirGuard guard{strDir};
    ParamSet ps;
    ps.set("timeoutMs", 1); ps.set("minScore", 0.1); ps.set("greediness", 0.0);
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    HImage big; big.GenImageConst("byte", 3000, 3000); big = big.ScaleImage(0.0, 30.0);
    Rig rig(big);
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.ctx.strError.contains("超时"));
    ps.set("timeoutMs", 0);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    rig.setImage(synthPart());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}
```

`trained()` 里 `minScore` 会覆盖调用方设的值——超时用例要的 0.1 必须在 `trained()` 之后再 `set` 一次并 `applyParams`（写测试时照此调整：先 `trained`，再 `ps.set("minScore", 0.1); applyParams`）。

- [ ] **Step 2: 接线、跑、修**

`src/tests/CMakeLists.txt` 加 `    TestShapeMatchMulti.cpp`。

Run: `-SourceFilter "*TestShapeMatchMulti*"` → Expected `RESULT total=3 passed=3 failed=0`；再全量 → `failed=0`。

- [ ] **Step 3: DEVLOG + 提交 + P1 里程碑**

```bash
git add src/tests/TestShapeMatchMulti.cpp src/tests/CMakeLists.txt DEVLOG.md
git diff --staged --stat
git commit -m "test(tools): SM Task 5 多实例排序/个数判定/超时/叠加契约"
```

P1 完成后主会话更新 `HANDOFF.md`（里程碑），再进 P2。

---

# P2 掩模与界面

### Task 6: HalconView 静态底图、编辑区域叠显、静态叠加、多边形 drawing object

**Files:**
- Modify: `src/09界面/运行画面/ViewGeometry.h`（末尾追加三个函数声明）、`ViewGeometry.cpp`（实现）
- Modify: `src/09界面/运行画面/HalconView.h`（公开接口 + 成员）、`HalconView.cpp`（`showRecord :56-92`、`beginRoiEdit :132-178`、`endRoiEdit :180-237`、`redraw :441-471`、`drawOverlays :473-522`）
- Create: `src/tests/TestRegionEdit.cpp`（本任务只放多边形换算用例；Task 8 追加会话用例）
- Modify: `src/tests/CMakeLists.txt`

**Interfaces:**
- Produces（Task 7/8/9 用）：
  ```cpp
  // ViewGeometry.h
  bool polygonRoiToTuples(const QVariantMap& roi, HalconCpp::HTuple* pRows, HalconCpp::HTuple* pCols, QString* pErr);   // roi{"rows":[..],"cols":[..]}，≥3 点
  QVariantMap tuplesToPolygonRoi(const HalconCpp::HTuple& htRows, const HalconCpp::HTuple& htCols);
  QVariantMap regularPolygonRoi(int nVertices, double dCenterRow, double dCenterCol, double dRadius);   // 顶点 k：row = cr − r·cos(2πk/n)，col = cc + r·sin(2πk/n)
  // HalconView.h
  void beginStaticImage(const HalconCpp::HImage& hoImage);           // 底图换成静态图并忽略节流器新帧
  void endStaticImage();                                              // 恢复最近一帧
  bool staticImage() const;
  void setStaticOverlays(const QVector<abi::OverlayItem>& vec);      // 静态图期间画这些（不过节点过滤）
  void setEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor);   // 半透明填充；空区域等于清除
  void clearEditRegion();
  // beginRoiEdit 新形状 "polygon"：roiInit = {"rows":[...],"cols":[...]}；roiEdited 回同样结构
  ```

- [ ] **Step 1: 写多边形换算测试（红）**

`src/tests/TestRegionEdit.cpp`：

```cpp
// 20260907 ZJH SM P2：区域编辑的纯逻辑——多边形 ROI 换算（Task 6）与累加会话状态机（Task 8）。界面本体无法在 QCoreApplication 下构造，走人工验收
#include <doctest/doctest.h>
#include "ViewGeometry.h"
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::ui;
using namespace HalconCpp;
TEST_CASE("多边形 ROI: 正多边形生成 → HTuple → 回 map 恒等；少于 3 点拒绝") {
    const QVariantMap sq = regularPolygonRoi(4, 100.0, 100.0, 50.0);
    const QVariantList rows = sq.value("rows").toList(), cols = sq.value("cols").toList();
    REQUIRE(rows.size() == 4);
    CHECK(rows[0].toDouble() == doctest::Approx(50.0));  CHECK(cols[0].toDouble() == doctest::Approx(100.0));   // 顶
    CHECK(rows[1].toDouble() == doctest::Approx(100.0)); CHECK(cols[1].toDouble() == doctest::Approx(150.0));   // 右
    CHECK(rows[2].toDouble() == doctest::Approx(150.0)); CHECK(cols[2].toDouble() == doctest::Approx(100.0));   // 底
    CHECK(rows[3].toDouble() == doctest::Approx(100.0)); CHECK(cols[3].toDouble() == doctest::Approx(50.0));    // 左
    HTuple htR, htC; QString strErr;
    REQUIRE(polygonRoiToTuples(sq, &htR, &htC, &strErr));
    CHECK(htR.Length() == 4);
    const QVariantMap back = tuplesToPolygonRoi(htR, htC);
    for (int i = 0; i < 4; ++i) {
        CHECK(back.value("rows").toList()[i].toDouble() == doctest::Approx(rows[i].toDouble()));
        CHECK(back.value("cols").toList()[i].toDouble() == doctest::Approx(cols[i].toDouble()));
    }
    QVariantMap two{{"rows", QVariantList{0.0, 1.0}}, {"cols", QVariantList{0.0, 1.0}}};
    CHECK_FALSE(polygonRoiToTuples(two, &htR, &htC, &strErr));
    CHECK(strErr.contains("3"));
    QVariantMap mismatch{{"rows", QVariantList{0.0, 1.0, 2.0}}, {"cols", QVariantList{0.0, 1.0}}};
    CHECK_FALSE(polygonRoiToTuples(mismatch, &htR, &htC, &strErr));
}
```

`src/tests/CMakeLists.txt` 加 `    TestRegionEdit.cpp`。Run `-SourceFilter "*TestRegionEdit*"` → 编译失败（函数未声明）即为红。

- [ ] **Step 2: ViewGeometry 三个函数**

`ViewGeometry.h` 末尾（命名空间内）追加声明（含 `#include <HalconCpp.h>`），`ViewGeometry.cpp`：

```cpp
bool polygonRoiToTuples(const QVariantMap& roi, HalconCpp::HTuple* pRows, HalconCpp::HTuple* pCols, QString* pErr) {
    const QVariantList rows = roi.value(QStringLiteral("rows")).toList(), cols = roi.value(QStringLiteral("cols")).toList();
    if (rows.size() < 3) { if (pErr) *pErr = QStringLiteral("多边形至少 3 个顶点，收到 %1 个").arg(rows.size()); return false; }
    if (rows.size() != cols.size()) { if (pErr) *pErr = QStringLiteral("多边形 rows/cols 数量不一致（%1/%2）").arg(rows.size()).arg(cols.size()); return false; }
    HalconCpp::HTuple htR, htC;
    for (int i = 0; i < rows.size(); ++i) { htR.Append(HalconCpp::HTuple(rows[i].toDouble())); htC.Append(HalconCpp::HTuple(cols[i].toDouble())); }
    *pRows = htR; *pCols = htC;
    return true;
}
QVariantMap tuplesToPolygonRoi(const HalconCpp::HTuple& htRows, const HalconCpp::HTuple& htCols) {
    QVariantList rows, cols;
    const Hlong n = std::min(htRows.Length(), htCols.Length());
    for (Hlong i = 0; i < n; ++i) { rows << htRows[i].D(); cols << htCols[i].D(); }
    return QVariantMap{{QStringLiteral("rows"), rows}, {QStringLiteral("cols"), cols}};
}
QVariantMap regularPolygonRoi(int nVertices, double dCenterRow, double dCenterCol, double dRadius) {
    QVariantList rows, cols;
    const int n = std::max(3, nVertices);
    for (int k = 0; k < n; ++k) {
        const double dTheta = 2.0 * 3.14159265358979323846 * k / n;   // 20260907 ZJH 从正上方顺时针：row 用 −cos，col 用 +sin
        rows << dCenterRow - dRadius * std::cos(dTheta);
        cols << dCenterCol + dRadius * std::sin(dTheta);
    }
    return QVariantMap{{QStringLiteral("rows"), rows}, {QStringLiteral("cols"), cols}};
}
```

Run `-SourceFilter "*TestRegionEdit*"` → `RESULT total=1 passed=1 failed=0`。

- [ ] **Step 3: HalconView 静态底图 / 编辑区域 / 静态叠加**

`HalconView.h` 在 `fitToWindow()` 后加公开接口（见 Interfaces），私有加：

```cpp
    void drawOverlayItems(const QVector<abi::OverlayItem>& items, bool bApplyNodeFilter);   // 20260907 ZJH drawOverlays 的主体抽出来，静态叠加复用
    HalconCpp::HImage          m_hoStatic;
    bool                       m_bStatic = false;
    QVector<abi::OverlayItem>  m_vecStaticOverlays;
    HalconCpp::HRegion         m_hoEditRegion;
    bool                       m_bEditRegion = false;
    QString                    m_strEditColor;
```

`HalconView.cpp` 改动点：

1. `showRecord()` 第一行 `if (m_bFrozen) return;` 改为 `if (m_bFrozen || m_bStatic) return;`，并加注释：静态图会话期间新帧一律不接，底图换成别的图，用户正在画的区域就落到另一张图上了。
2. 新增：

```cpp
void HalconView::beginStaticImage(const HalconCpp::HImage& hoImage) {
    m_hoStatic = hoImage;
    m_bStatic = true;
    try {
        const int nW = static_cast<int>(hoImage.Width().L()), nH = static_cast<int>(hoImage.Height().L());
        if (nW != m_nImgW || nH != m_nImgH) { m_nImgW = nW; m_nImgH = nH; fitToWindow(); return; }   // fitToWindow 内部 redraw
    } catch (HalconCpp::HException& e) {
        QZ_LOGW("HalconView", QStringLiteral("静态图尺寸读取失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
    redraw();
}
void HalconView::endStaticImage() {
    m_bStatic = false;
    m_vecStaticOverlays.clear();
    clearEditRegion();
    // 20260907 ZJH 回到实况帧：尺寸可能与静态图不同，按 showRecord 同一套规则重新适配
    if (m_pFrame) {
        try {
            const int nW = static_cast<int>(m_pFrame->hoImage.Width().L()), nH = static_cast<int>(m_pFrame->hoImage.Height().L());
            if (nW != m_nImgW || nH != m_nImgH) { m_nImgW = nW; m_nImgH = nH; fitToWindow(); return; }
        } catch (HalconCpp::HException&) {}
    }
    redraw();
}
void HalconView::setStaticOverlays(const QVector<abi::OverlayItem>& vec) { m_vecStaticOverlays = vec; redraw(); }
void HalconView::setEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor) {
    m_hoEditRegion = hoRegion; m_strEditColor = strColor; m_bEditRegion = true; redraw();
}
void HalconView::clearEditRegion() { m_bEditRegion = false; redraw(); }
```

3. `redraw()`：`if (!m_pFrame)` 改为 `if (!m_bStatic && !m_pFrame)`；`DispObj(m_pFrame->hoImage)` 改为 `DispObj(m_bStatic ? m_hoStatic : m_pFrame->hoImage)`；`drawOverlays()` 改为 `if (m_bStatic) drawOverlayItems(m_vecStaticOverlays, false); else drawOverlays();`；其后、`FlushBuffer()` 之前插入：

```cpp
        if (m_bEditRegion) {
            // 20260907 ZJH 累计区域半透明填充：HALCON set_color 接受 '#rrggbbaa'；老驱动不认 alpha 时退回实心边框，不让会话画不出来
            try { m_pWindow->SetColor(m_strEditColor.toUtf8().constData()); m_pWindow->SetDraw("fill"); m_pWindow->DispObj(m_hoEditRegion); }
            catch (HalconCpp::HException&) { m_pWindow->SetColor("yellow"); m_pWindow->SetDraw("margin"); m_pWindow->DispObj(m_hoEditRegion); }
            m_pWindow->SetDraw("margin");   // ensureWindow 设的缺省，画完还回去
        }
```

4. `drawOverlays()` 主体整体搬进 `drawOverlayItems(items, bApplyNodeFilter)`，过滤行改为 `if (bApplyNodeFilter && !m_strNodeFilter.isEmpty() && item.strNode != m_strNodeFilter) continue;`；`drawOverlays()` 变成 `if (!m_pDisplay) return; drawOverlayItems(m_pDisplay->overlays, true);`（`overlays` 的容器类型以 `DisplayPack` 头为准，不是 `QVector` 就改签名）。

- [ ] **Step 4: 多边形形状**

`beginRoiEdit()` 在 `roiToDrawingParams` 调用之前插入：

```cpp
    if (strShape == QStringLiteral("polygon")) {
        HalconCpp::HTuple htRows, htCols;
        QString strPolyErr;
        if (!polygonRoiToTuples(roiInit, &htRows, &htCols, &strPolyErr)) { QZ_LOGW("HalconView", QStringLiteral("beginRoiEdit 取消：%1").arg(strPolyErr)); emit roiEditCancelled(); return; }
        try {
            m_pDrawing = std::make_unique<HalconCpp::HDrawingObject>();
            m_pDrawing->CreateDrawingObjectXld(htRows, htCols);
            m_pWindow->AttachDrawingObjectToWindow(*m_pDrawing);
            m_bRoiEditing = true;
            m_strRoiShape = strShape;
        } catch (HalconCpp::HException& e) {
            m_pDrawing.reset();
            QZ_LOGW("HalconView", QStringLiteral("beginRoiEdit 多边形失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
            emit roiEditCancelled();
        }
        return;
    }
```

`endRoiEdit()` 的 `bAccept` 分支开头插入多边形专用路径（其余形状走原来的 `htNames` 逻辑）：

```cpp
        if (m_strRoiShape == QStringLiteral("polygon")) {
            try {
                const QVariantMap mapRoi = tuplesToPolygonRoi(m_pDrawing->GetDrawingObjectParams("row"), m_pDrawing->GetDrawingObjectParams("column"));   // V6：参数名 row/column
                if (mapRoi.value(QStringLiteral("rows")).toList().size() < 3) emit roiEditCancelled(); else emit roiEdited(mapRoi);
            } catch (HalconCpp::HException& e) {
                QZ_LOGW("HalconView", QStringLiteral("endRoiEdit 多边形取参数失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
                emit roiEditCancelled();
            }
        } else {
            … 原有 htNames 逻辑 …
        }
```

- [ ] **Step 5: 编译主程序 + 跑测试 + 提交**

Run: `cmake --build --preset debug --target quartz` → 0 错误；`run_tests.ps1` 全量 → `failed=0`。

```bash
git add src/09界面/运行画面/ViewGeometry.h src/09界面/运行画面/ViewGeometry.cpp src/09界面/运行画面/HalconView.h src/09界面/运行画面/HalconView.cpp src/tests/TestRegionEdit.cpp src/tests/CMakeLists.txt DEVLOG.md
git diff --staged --stat
git commit -m "feat(ui): SM Task 6 HalconView 静态底图/编辑区域叠显/静态叠加与多边形 drawing object"
```

---

### Task 7: PreviewStrip 区域编辑条

**Files:**
- Modify: `src/09界面/编辑器/PreviewStrip.h`、`PreviewStrip.cpp`（构造函数 `:16-71` 在顶行之后、视图之前插一行）

**Interfaces:**
- Produces（Task 8/9 用）：
  ```cpp
  enum class RegionBarMode { Hidden, Edit, Inspect };
  void setRegionBarMode(RegionBarMode mode, const QString& strTitle);   // Edit：全部控件；Inspect：标题 + 信息 + 「关闭」
  void setRegionInfo(const QString& strText);                           // 右侧信息文本
  QString regionShape() const;          // "rect1" / "rect2" / "circle" / "polygon"
  int     regionVertexCount() const;    // 4 / 6 / 8 / 12
  signals: void regionNewShape(); void regionAdd(); void regionUndo(); void regionClear(); void regionFinish(); void regionCancel();
  ```

- [ ] **Step 1: 头文件**

`PreviewStrip.h` 公开区加上面的枚举、方法与信号；私有成员加：

```cpp
    QWidget*     m_pRegionBar    = nullptr;   // 20260907 ZJH 区域编辑条：掩模/负区域会话与检视共用，缺省隐藏
    QLabel*      m_pRegionTitle  = nullptr;
    QComboBox*   m_pShapeBox     = nullptr;
    QSpinBox*    m_pVertexBox    = nullptr;   // 只在 polygon 时可见（裁定 R6）
    QPushButton* m_pBtnNewShape  = nullptr;
    QPushButton* m_pBtnAdd       = nullptr;
    QPushButton* m_pBtnUndo      = nullptr;
    QPushButton* m_pBtnClear     = nullptr;
    QPushButton* m_pBtnFinish    = nullptr;
    QPushButton* m_pBtnRegionCancel = nullptr;   // Edit 模式文案「取消」，Inspect 模式「关闭」
    QLabel*      m_pRegionInfo   = nullptr;
```

- [ ] **Step 2: 构造函数里建条**

在 `pLayout->addLayout(pTopLayout);`（`PreviewStrip.cpp:55`）之后插入：

```cpp
    // 20260907 ZJH SM P2：区域编辑条。放在视图上方而不是下方——用户的视线在图上，按钮在图的上沿离手近；缺省隐藏，不占高度
    m_pRegionBar = new QWidget(this);
    auto* pBar = new QHBoxLayout(m_pRegionBar);
    pBar->setContentsMargins(0, 0, 0, 0);
    pBar->setSpacing(6);
    m_pRegionTitle = new QLabel(m_pRegionBar);
    m_pRegionTitle->setTextFormat(Qt::PlainText);
    pBar->addWidget(m_pRegionTitle);
    m_pShapeBox = new QComboBox(m_pRegionBar);
    m_pShapeBox->addItem(QStringLiteral("矩形"), QStringLiteral("rect1"));
    m_pShapeBox->addItem(QStringLiteral("旋转矩形"), QStringLiteral("rect2"));
    m_pShapeBox->addItem(QStringLiteral("圆"), QStringLiteral("circle"));
    m_pShapeBox->addItem(QStringLiteral("多边形"), QStringLiteral("polygon"));
    pBar->addWidget(m_pShapeBox);
    m_pVertexBox = new QSpinBox(m_pRegionBar);
    m_pVertexBox->setRange(4, 12); m_pVertexBox->setSingleStep(2); m_pVertexBox->setValue(4);
    m_pVertexBox->setPrefix(QStringLiteral("顶点 "));
    m_pVertexBox->setVisible(false);
    pBar->addWidget(m_pVertexBox);
    connect(m_pShapeBox, &QComboBox::currentIndexChanged, this, [this](int) { m_pVertexBox->setVisible(regionShape() == QStringLiteral("polygon")); });
    m_pBtnNewShape = new QPushButton(QStringLiteral("新图形"), m_pRegionBar);
    m_pBtnAdd = new QPushButton(QStringLiteral("加入"), m_pRegionBar);
    m_pBtnUndo = new QPushButton(QStringLiteral("撤销"), m_pRegionBar);
    m_pBtnClear = new QPushButton(QStringLiteral("清空"), m_pRegionBar);
    m_pBtnFinish = new QPushButton(QStringLiteral("完成"), m_pRegionBar);
    m_pBtnRegionCancel = new QPushButton(QStringLiteral("取消"), m_pRegionBar);
    for (QPushButton* p : {m_pBtnNewShape, m_pBtnAdd, m_pBtnUndo, m_pBtnClear, m_pBtnFinish, m_pBtnRegionCancel}) pBar->addWidget(p);
    connect(m_pBtnNewShape, &QPushButton::clicked, this, &PreviewStrip::regionNewShape);
    connect(m_pBtnAdd, &QPushButton::clicked, this, &PreviewStrip::regionAdd);
    connect(m_pBtnUndo, &QPushButton::clicked, this, &PreviewStrip::regionUndo);
    connect(m_pBtnClear, &QPushButton::clicked, this, &PreviewStrip::regionClear);
    connect(m_pBtnFinish, &QPushButton::clicked, this, &PreviewStrip::regionFinish);
    connect(m_pBtnRegionCancel, &QPushButton::clicked, this, &PreviewStrip::regionCancel);
    pBar->addStretch(1);
    m_pRegionInfo = new QLabel(m_pRegionBar);
    m_pRegionInfo->setTextFormat(Qt::PlainText);
    pBar->addWidget(m_pRegionInfo);
    m_pRegionBar->setVisible(false);
    pLayout->addWidget(m_pRegionBar, 0);
```

方法：

```cpp
void PreviewStrip::setRegionBarMode(RegionBarMode mode, const QString& strTitle) {
    const bool bEdit = mode == RegionBarMode::Edit;
    m_pRegionBar->setVisible(mode != RegionBarMode::Hidden);
    m_pRegionTitle->setText(strTitle);
    for (QWidget* p : std::initializer_list<QWidget*>{m_pShapeBox, m_pBtnNewShape, m_pBtnAdd, m_pBtnUndo, m_pBtnClear, m_pBtnFinish}) p->setVisible(bEdit);
    m_pVertexBox->setVisible(bEdit && regionShape() == QStringLiteral("polygon"));
    m_pBtnRegionCancel->setText(bEdit ? QStringLiteral("取消") : QStringLiteral("关闭"));
    if (mode == RegionBarMode::Hidden) m_pRegionInfo->clear();
}
void PreviewStrip::setRegionInfo(const QString& strText) { m_pRegionInfo->setText(strText); }
QString PreviewStrip::regionShape() const { return m_pShapeBox->currentData().toString(); }
int PreviewStrip::regionVertexCount() const { return m_pVertexBox->value(); }
```

include：`<QComboBox> <QSpinBox> <QHBoxLayout>`。

- [ ] **Step 3: 编译 + 提交**

Run: `cmake --build --preset debug --target quartz` → 0 错误。

```bash
git add src/09界面/编辑器/PreviewStrip.h src/09界面/编辑器/PreviewStrip.cpp DEVLOG.md
git diff --staged --stat
git commit -m "feat(ui): SM Task 7 预览条区域编辑条（形状/顶点数/新图形/加入/撤销/清空/完成/取消）"
```

---

### Task 8: RegionEditSession 与编辑器掩模/负区域会话

**Files:**
- Create: `src/09界面/编辑器/RegionEditSession.h`、`RegionEditSession.cpp`
- Modify: `src/09界面/CMakeLists.txt`（`编辑器/FlowEditController.cpp` 之前加两行）
- Modify: `src/09界面/编辑器/FlowEditController.h`（槽与成员）、`FlowEditController.cpp`（构造函数 connect、`onPropButton :682`、`onRoiEdited :619`、`onRoiEditCancelled :653`、`onFreezeToggled :666`、`trainCurrentNode :699` 抽出 `bumpTrainRequest`）
- Modify: `src/tests/TestRegionEdit.cpp`（追加会话用例）

**Interfaces:**
- Produces：
  ```cpp
  class RegionEditSession {
  public:
      enum class Kind { None, Mask, Clutter };
      void begin(Kind kind, const QString& strStation, const QString& strNode, const HalconCpp::HRegion& hoInitial, bool bHasInitial);
      void end();
      bool active() const; Kind kind() const; QString station() const; QString node() const;
      void add(const HalconCpp::HRegion& hoShape);
      bool undo();                 // 无可撤销返回 false
      void clear();                // 含初始区域一起清
      int  shapeCount() const;
      HalconCpp::HRegion accumulated() const;   // 初始 ∪ 各笔；无内容返回 GenEmptyRegion
      bool empty() const;
      static QString paramKey(Kind kind);       // "maskFile" / "clutterFile"
      static QString fileSuffix(Kind kind);     // ".mask.hobj" / ".clutter.hobj"
      static QString title(Kind kind);          // 「掩模编辑」/「负区域编辑」
      static QString fillColor(Kind kind);      // "#ffd60080" / "#ff3b3080"
      static bool shapeToRegion(const QString& strShape, const QVariantMap& roi, HalconCpp::HRegion* pOut, QString* pErr);
  };
  ```

- [ ] **Step 1: 会话测试（红）**

`TestRegionEdit.cpp` 追加：

```cpp
#include "RegionEditSession.h"
namespace { Hlong areaOf(const HRegion& r) { double a = 0, b = 0; return r.AreaCenter(&a, &b); } }
TEST_CASE("区域会话: 加/撤销/清空的累计面积精确；初始区域参与累计但清空一并清掉") {
    RegionEditSession s;
    CHECK_FALSE(s.active());
    HRegion init; init.GenRectangle1(0.0, 0.0, 4.0, 9.0);   // 50 px
    s.begin(RegionEditSession::Kind::Mask, "工位1", "形状匹配", init, true);
    CHECK(s.active());
    CHECK(areaOf(s.accumulated()) == 50);
    HRegion a; a.GenRectangle1(20.0, 20.0, 29.0, 29.0);    // 100 px
    HRegion b; b.GenRectangle1(40.0, 40.0, 49.0, 49.0);    // 100 px，与 a 不交
    s.add(a); CHECK(areaOf(s.accumulated()) == 150); CHECK(s.shapeCount() == 1);
    s.add(b); CHECK(areaOf(s.accumulated()) == 250);
    CHECK(s.undo()); CHECK(areaOf(s.accumulated()) == 150);
    CHECK(s.undo()); CHECK(areaOf(s.accumulated()) == 50);
    CHECK_FALSE(s.undo());                                 // 初始区域不是「一笔」，撤不掉
    s.add(a); s.clear();
    CHECK(s.empty()); CHECK(areaOf(s.accumulated()) == 0); CHECK(s.shapeCount() == 0);
    s.end(); CHECK_FALSE(s.active());
    CHECK(RegionEditSession::paramKey(RegionEditSession::Kind::Clutter) == "clutterFile");
    CHECK(RegionEditSession::fileSuffix(RegionEditSession::Kind::Mask) == ".mask.hobj");
}
TEST_CASE("区域会话: 四种图形转区域面积精确") {
    HRegion r; QString strErr;
    REQUIRE(RegionEditSession::shapeToRegion("rect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 9.0}, {"c2", 9.0}}, &r, &strErr));
    CHECK(areaOf(r) == 100);
    REQUIRE(RegionEditSession::shapeToRegion("rect2", QVariantMap{{"row", 50.0}, {"col", 50.0}, {"phi", 0.0}, {"len1", 4.5}, {"len2", 4.5}}, &r, &strErr));
    HRegion ref2; ref2.GenRectangle2(50.0, 50.0, 0.0, 4.5, 4.5);
    CHECK(areaOf(r) == areaOf(ref2));
    REQUIRE(RegionEditSession::shapeToRegion("circle", QVariantMap{{"row", 50.0}, {"col", 50.0}, {"radius", 10.0}}, &r, &strErr));
    HRegion refC; refC.GenCircle(50.0, 50.0, 10.0);
    CHECK(areaOf(r) == areaOf(refC));
    REQUIRE(RegionEditSession::shapeToRegion("polygon", QVariantMap{{"rows", QVariantList{0.0, 0.0, 9.0, 9.0}}, {"cols", QVariantList{0.0, 9.0, 9.0, 0.0}}}, &r, &strErr));
    CHECK(areaOf(r) == 100);
    CHECK_FALSE(RegionEditSession::shapeToRegion("hexagon", QVariantMap{}, &r, &strErr));
}
```

- [ ] **Step 2: RegionEditSession**

`RegionEditSession.h`（`namespace quartz::ui`，见 Interfaces；成员 `Kind m_kind = Kind::None; QString m_strStation, m_strNode; HalconCpp::HRegion m_hoInitial; bool m_bHasInitial = false; QVector<HalconCpp::HRegion> m_vecShapes;`）。`RegionEditSession.cpp` 要点：

```cpp
HalconCpp::HRegion RegionEditSession::accumulated() const {
    HalconCpp::HRegion acc;
    acc.GenEmptyRegion();
    if (m_bHasInitial) acc = acc.Union2(m_hoInitial);
    for (const HalconCpp::HRegion& r : m_vecShapes) acc = acc.Union2(r);   // 20260907 ZJH 每次重算：笔数少（几十以内），换清晰不换缓存
    return acc;
}
bool RegionEditSession::undo() { if (m_vecShapes.isEmpty()) return false; m_vecShapes.removeLast(); return true; }
void RegionEditSession::clear() { m_vecShapes.clear(); m_bHasInitial = false; }
bool RegionEditSession::empty() const { double a = 0, b = 0; return accumulated().AreaCenter(&a, &b) <= 0; }
bool RegionEditSession::shapeToRegion(const QString& strShape, const QVariantMap& roi, HalconCpp::HRegion* pOut, QString* pErr) {
    try {
        if (strShape == QStringLiteral("rect1")) { pOut->GenRectangle1(roi.value("r1").toDouble(), roi.value("c1").toDouble(), roi.value("r2").toDouble(), roi.value("c2").toDouble()); return true; }
        if (strShape == QStringLiteral("rect2")) { pOut->GenRectangle2(roi.value("row").toDouble(), roi.value("col").toDouble(), roi.value("phi").toDouble(), roi.value("len1").toDouble(), roi.value("len2").toDouble()); return true; }
        if (strShape == QStringLiteral("circle")) { pOut->GenCircle(roi.value("row").toDouble(), roi.value("col").toDouble(), roi.value("radius").toDouble()); return true; }
        if (strShape == QStringLiteral("polygon")) {
            HalconCpp::HTuple htR, htC;
            if (!polygonRoiToTuples(roi, &htR, &htC, pErr)) return false;
            pOut->GenRegionPolygonFilled(htR, htC);
            return true;
        }
    } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }
    if (pErr) *pErr = QStringLiteral("未知图形：%1").arg(strShape);
    return false;
}
```

`rect2` 的键名（`row/col/phi/len1/len2`）以 `ParamSpec.h:10-14` 的 Roi 约定为准；`ViewGeometry::drawingParamsToRoi` 产出的就是这套键。

- [ ] **Step 3: FlowEditController 会话**

`FlowEditController.h`：`#include "RegionEditSession.h"`；private slots 加 `onRegionNewShape / onRegionAdd / onRegionUndo / onRegionClear / onRegionFinish / onRegionCancel`；private 加：

```cpp
    bool beginRegionSession(RegionEditSession::Kind kind);
    void endRegionSession();
    void refreshRegionOverlay();
    bool bumpTrainRequest(const QString& strStation, const QString& strNode, QString* pErr);   // 从 trainCurrentNode 抽出：读旧计数 +1 提交
    QString nodeParam(const QString& strStation, const QString& strNode, const QString& strKey) const;   // 读方案里的参数（同 trainCurrentNode 读 trainRequest 的路径）
    bool loadRefImage(const QString& strStation, const QString& strNode, HalconCpp::HImage* pOut, QString* pErr) const;   // refImage → 绝对路径 → 读图
    RegionEditSession m_session;
    HalconCpp::HImage m_hoSessionRef;   // 会话底图（算初始图形的中心/半径用）
    QString           m_strSessionShape;   // 「新图形」时选的形状，「加入」时按它转区域
```

`FlowEditController.cpp`：

1. 构造函数 connect 段（`:128` 之后）加六条 `connect(m_pPreview, &PreviewStrip::regionXxx, this, &FlowEditController::onRegionXxx);`。
2. `onPropButton`：

```cpp
void FlowEditController::onPropButton(const QString& strKey) {
    if (strKey == QStringLiteral("editMask")) { beginRegionSession(RegionEditSession::Kind::Mask); return; }
    if (strKey == QStringLiteral("editClutter")) { beginRegionSession(RegionEditSession::Kind::Clutter); return; }
    if (strKey == QStringLiteral("inspect")) { beginInspect(); return; }   // Task 9 实现；本任务先声明并留空实现返回 false
    if (strKey != QStringLiteral("train")) return;
    … 原有训练分支不变 …
}
```

3. `onRoiEdited` 顶部插入：

```cpp
    if (m_session.active()) {
        // 20260907 ZJH 会话期的「确定」是「加入一笔」，不是提交 ROI 参数：转区域并入累计，界面留在会话里
        HalconCpp::HRegion shape; QString strErr;
        if (!RegionEditSession::shapeToRegion(m_strSessionShape, roi, &shape, &strErr)) { m_pToolBar->setHint(QStringLiteral("图形无效：%1").arg(strErr), true); return; }
        m_session.add(shape);
        refreshRegionOverlay();
        m_pPreview->setRegionInfo(QStringLiteral("已加入 %1 笔").arg(m_session.shapeCount()));
        return;
    }
```

`onRoiEditCancelled` 顶部插入 `if (m_session.active() || m_bInspecting) return;`（会话里丢弃一笔不等于退出会话）。`onFreezeToggled` 的第一行改为 `if (!m_pPreview->view()->roiEditing() && !m_session.active() && !m_bInspecting) return;`。

4. 会话本体：

```cpp
bool FlowEditController::beginRegionSession(RegionEditSession::Kind kind) {
    const QString strStation = m_pProps->station(), strNode = m_pProps->node();
    QString strErr;
    if (!loadRefImage(strStation, strNode, &m_hoSessionRef, &strErr)) { QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("请先点「训练」保存参考图（%1）").arg(strErr)); return false; }
    HalconCpp::HRegion init; bool bHasInit = false;
    const QString strExisting = abi::resolveRecipePath(nodeParam(strStation, strNode, RegionEditSession::paramKey(kind)));
    if (!strExisting.isEmpty() && QFile::exists(strExisting)) {
        try { init.ReadRegion(strExisting.toStdString().c_str()); bHasInit = true; } catch (HalconCpp::HException& e) { QZ_LOGW("FlowEditController", QStringLiteral("读现有区域失败，按空白开始：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()))); }
    }
    m_session.begin(kind, strStation, strNode, init, bHasInit);
    m_strRoiStation = strStation; m_strRoiNode = strNode;   // 与 ROI 编辑同款钉住（终审 C3）
    m_pPreview->view()->beginStaticImage(m_hoSessionRef);
    enterRoiUi();
    m_pPreview->setRoiButtonsVisible(false);
    m_pPreview->setRegionBarMode(PreviewStrip::RegionBarMode::Edit, RegionEditSession::title(kind));
    m_pPreview->setRegionInfo(bHasInit ? QStringLiteral("已载入现有区域，可继续追加") : QStringLiteral("选形状 → 新图形 → 拖好 → 加入"));
    refreshRegionOverlay();
    return true;
}
void FlowEditController::refreshRegionOverlay() {
    if (m_session.empty()) m_pPreview->view()->clearEditRegion();
    else m_pPreview->view()->setEditRegion(m_session.accumulated(), RegionEditSession::fillColor(m_session.kind()));
}
void FlowEditController::onRegionNewShape() {
    if (!m_session.active()) return;
    if (m_pPreview->view()->roiEditing()) m_pPreview->view()->endRoiEdit(false);   // 上一笔没加入就丢掉
    m_strSessionShape = m_pPreview->regionShape();
    double dH = 100, dW = 100;
    try { dH = static_cast<double>(m_hoSessionRef.Height().L()); dW = static_cast<double>(m_hoSessionRef.Width().L()); } catch (HalconCpp::HException&) {}
    const double dCr = dH / 2, dCc = dW / 2, dR = std::min(dH, dW) / 4;
    QVariantMap init;
    if (m_strSessionShape == QStringLiteral("rect1")) init = {{"r1", dCr - dR}, {"c1", dCc - dR}, {"r2", dCr + dR}, {"c2", dCc + dR}};
    else if (m_strSessionShape == QStringLiteral("rect2")) init = {{"row", dCr}, {"col", dCc}, {"phi", 0.0}, {"len1", dR}, {"len2", dR / 2}};
    else if (m_strSessionShape == QStringLiteral("circle")) init = {{"row", dCr}, {"col", dCc}, {"radius", dR}};
    else init = regularPolygonRoi(m_pPreview->regionVertexCount(), dCr, dCc, dR);
    m_pPreview->view()->beginRoiEdit(m_strSessionShape, init);
    if (!m_pPreview->view()->roiEditing()) m_pToolBar->setHint(QStringLiteral("画不出图形（看日志）"), true);
}
void FlowEditController::onRegionAdd() {
    if (!m_session.active()) return;
    if (!m_pPreview->view()->roiEditing()) { m_pToolBar->setHint(QStringLiteral("先点「新图形」在图上画一笔"), true); return; }
    m_pPreview->view()->endRoiEdit(true);   // → roiEdited → 会话分支加入
}
void FlowEditController::onRegionUndo() { if (!m_session.active()) return; if (!m_session.undo()) m_pToolBar->setHint(QStringLiteral("没有可撤销的图形"), true); refreshRegionOverlay(); }
void FlowEditController::onRegionClear() { if (!m_session.active()) return; m_session.clear(); refreshRegionOverlay(); }
void FlowEditController::onRegionFinish() {
    if (!m_session.active()) return;
    if (m_pPreview->view()->roiEditing()) m_pPreview->view()->endRoiEdit(false);
    const QString strStation = m_session.station(), strNode = m_session.node();
    const RegionEditSession::Kind kind = m_session.kind();
    const QString strRel = QStringLiteral("assets/%1/%2%3").arg(strStation, strNode, RegionEditSession::fileSuffix(kind));
    const QString strFull = foundation::Paths::recipes() + QLatin1Char('/') + strRel;
    QString strErr;
    if (m_session.empty()) {
        QFile::remove(strFull);   // 20260907 ZJH 空区域「完成」= 取消掩模/负区域：删文件、键置空，算子按「没有」重训
        if (!m_solution.setParam(strStation, strNode, RegionEditSession::paramKey(kind), QString(), m_registry, &strErr, nullptr)) { QMessageBox::warning(this, QStringLiteral("Quartz"), strErr); return; }
    } else {
        if (!foundation::Paths::ensureDir(foundation::Paths::recipes() + QStringLiteral("/assets/") + strStation, &strErr)) { QMessageBox::warning(this, QStringLiteral("Quartz"), strErr); return; }
        try { m_session.accumulated().WriteRegion(strFull.toStdString().c_str()); }
        catch (HalconCpp::HException& e) { QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("写区域文件失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()))); return; }
        if (!m_solution.setParam(strStation, strNode, RegionEditSession::paramKey(kind), strRel, m_registry, &strErr, nullptr)) { QMessageBox::warning(this, QStringLiteral("Quartz"), strErr); return; }
    }
    if (!bumpTrainRequest(strStation, strNode, &strErr)) { QMessageBox::warning(this, QStringLiteral("Quartz"), strErr); }
    endRegionSession();
    m_pProps->refresh();
    m_pToolBar->setHint(QStringLiteral("已保存%1并提交重训 %2/%3").arg(RegionEditSession::title(kind).left(2), strStation, strNode), false);
}
void FlowEditController::onRegionCancel() { if (m_bInspecting) { endInspect(); return; } if (m_session.active()) endRegionSession(); }
void FlowEditController::endRegionSession() {
    if (m_pPreview->view()->roiEditing()) m_pPreview->view()->endRoiEdit(false);
    m_session.end();
    m_pPreview->view()->clearEditRegion();
    m_pPreview->view()->endStaticImage();
    m_pPreview->setRegionBarMode(PreviewStrip::RegionBarMode::Hidden, QString());
    m_strRoiStation.clear(); m_strRoiNode.clear();
    finishRoiUi();
}
```

`setParam` 的第 7 个参数是 `QStringList* lstFixes`，按 `trainCurrentNode` 里的用法传一个局部 `QStringList`（不是 `nullptr`，除非头文件允许）。`endInspect()` 与 `m_bInspecting` 在 Task 9 实现，本任务先声明 `bool beginInspect() { return false; }` / `void endInspect() {}` 占位并加成员 `bool m_bInspecting = false;`——这是唯一允许的占位，因为 Task 9 紧接着填。

5. `bumpTrainRequest`：把 `trainCurrentNode` 的 `:754-772`（读旧 `trainRequest` + `setParam(... +1)`）原样搬进去，`trainCurrentNode` 改为调用它。

- [ ] **Step 4: CMake、编译、跑、提交**

`src/09界面/CMakeLists.txt` 在 `编辑器/FlowEditController.h` 前加 `    编辑器/RegionEditSession.h` 与 `    编辑器/RegionEditSession.cpp`（带一行 `# 20260907 ZJH SM Task 8：区域编辑会话纯状态机` 注释）。

Run: `cmake --build --preset debug --target quartz` → 0 错误；`-SourceFilter "*TestRegionEdit*"` → `RESULT total=3 passed=3 failed=0`；全量 `failed=0`。

```bash
git add src/09界面/编辑器/RegionEditSession.h src/09界面/编辑器/RegionEditSession.cpp src/09界面/CMakeLists.txt src/09界面/编辑器/FlowEditController.h src/09界面/编辑器/FlowEditController.cpp src/tests/TestRegionEdit.cpp DEVLOG.md
git diff --staged --stat
git commit -m "feat(ui): SM Task 8 掩模/负区域区域编辑会话——累加/撤销/清空/完成写 .hobj 并提交重训"
```

---

### Task 9: 「检视」

**Files:**
- Modify: `src/09界面/编辑器/FlowEditController.h`、`FlowEditController.cpp`（填 `beginInspect / endInspect`）

**Interfaces:**
- Consumes: Task 3 的 `.model.json` / `.contours.hobj`；Task 6 的 `setStaticOverlays / setEditRegion`；Task 7 的 Inspect 模式。

- [ ] **Step 1: 实现**

```cpp
bool FlowEditController::beginInspect() {
    const QString strStation = m_pProps->station(), strNode = m_pProps->node();
    QString strErr;
    HalconCpp::HImage ref;
    if (!loadRefImage(strStation, strNode, &ref, &strErr)) { QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("尚未训练（%1）").arg(strErr)); return false; }
    // 20260907 ZJH stem 与算子 ShapeMatchTool::assetStem 同一条规则：modelFile 非空用它，否则用 refImage；去掉最后一个扩展名
    const QString strModelRel = nodeParam(strStation, strNode, QStringLiteral("modelFile"));
    QString strStem = abi::resolveRecipePath(strModelRel.isEmpty() ? nodeParam(strStation, strNode, QStringLiteral("refImage")) : strModelRel);
    const int nSlash = strStem.lastIndexOf(QLatin1Char('/')), nDot = strStem.lastIndexOf(QLatin1Char('.'));
    if (nDot > nSlash) strStem = strStem.left(nDot);
    QFile fJson(strStem + QStringLiteral(".model.json"));
    if (!fJson.open(QIODevice::ReadOnly)) { QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("尚未训练或模型为旧版，请先训练（缺 %1）").arg(fJson.fileName())); return false; }
    const QJsonObject o = QJsonDocument::fromJson(fJson.readAll()).object();
    const double dRefRow = o.value("domainCentroidRow").toDouble() + o.value("originRow").toDouble();
    const double dRefCol = o.value("domainCentroidCol").toDouble() + o.value("originCol").toDouble();
    QVector<abi::OverlayItem> ov;
    try {
        const QJsonObject r = o.value("roi").toObject();
        abi::OverlayItem roiItem; roiItem.kind = abi::OverlayKind::Rect; roiItem.color = abi::OverlayColor::Info;
        roiItem.pts = {QPointF(r.value("c1").toDouble(), r.value("r1").toDouble()), QPointF(r.value("c2").toDouble(), r.value("r1").toDouble()),
                       QPointF(r.value("c2").toDouble(), r.value("r2").toDouble()), QPointF(r.value("c1").toDouble(), r.value("r2").toDouble())};
        ov.push_back(roiItem);
        HalconCpp::HXLDCont cont;
        cont.ReadObject((strStem + QStringLiteral(".contours.hobj")).toStdString().c_str());
        HalconCpp::HHomMat2D t; t.HomMat2dIdentity(); t = t.HomMat2dTranslate(dRefRow, dRefCol);
        ov += contoursToOverlay(cont.AffineTransContourXld(t), abi::OverlayColor::Ok);   // 与 ShapeMatchTool.cpp 同一份抽稀逻辑，复制到 FlowEditController.cpp 匿名命名空间
        const QString strClutter = abi::resolveRecipePath(nodeParam(strStation, strNode, QStringLiteral("clutterFile")));
        if (!strClutter.isEmpty() && QFile::exists(strClutter)) {
            HalconCpp::HRegion clutter; clutter.ReadRegion(strClutter.toStdString().c_str());
            ov += contoursToOverlay(clutter.GenContourRegionXld("border"), abi::OverlayColor::Ng);
        }
        ov += originCross(dRefRow, dRefCol, abi::OverlayColor::Ok);
        const QString strMask = abi::resolveRecipePath(nodeParam(strStation, strNode, QStringLiteral("maskFile")));
        m_pPreview->view()->beginStaticImage(ref);
        if (!strMask.isEmpty() && QFile::exists(strMask)) { HalconCpp::HRegion mask; mask.ReadRegion(strMask.toStdString().c_str()); m_pPreview->view()->setEditRegion(mask, RegionEditSession::fillColor(RegionEditSession::Kind::Mask)); }
    } catch (HalconCpp::HException& e) {
        QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("读模型资产失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        m_pPreview->view()->endStaticImage();
        return false;
    }
    m_pPreview->view()->setStaticOverlays(ov);
    m_bInspecting = true;
    m_strRoiStation = strStation; m_strRoiNode = strNode;
    enterRoiUi();
    m_pPreview->setRoiButtonsVisible(false);
    m_pPreview->setRegionBarMode(PreviewStrip::RegionBarMode::Inspect, QStringLiteral("检视"));
    m_pPreview->setRegionInfo(QStringLiteral("对比度 低/高/最小 = %1/%2/%3 · 层数 %4 · 训练于 %5")
                                  .arg(o.value("contrastLow").toDouble(), 0, 'f', 0).arg(o.value("contrastHigh").toDouble(), 0, 'f', 0).arg(o.value("minContrast").toDouble(), 0, 'f', 0)
                                  .arg(o.value("numLevels").toInt()).arg(o.value("trainedAt").toString()));
    return true;
}
void FlowEditController::endInspect() {
    m_bInspecting = false;
    m_pPreview->view()->endStaticImage();   // 内部清静态叠加与编辑区域
    m_pPreview->setRegionBarMode(PreviewStrip::RegionBarMode::Hidden, QString());
    m_strRoiStation.clear(); m_strRoiNode.clear();
    finishRoiUi();
}
```

`HRegion::GenContourRegionXld(const char* Mode)` 返回 `HXLDCont`（HRegion.h 确认）。

- [ ] **Step 2: 编译、人工走查、提交**

Run: `cmake --build --preset debug --target quartz` → 0 错误。启动 `build\Debug\quartz.exe`，打开编辑器，对一个训练过的形状匹配节点点「检视」——应看到参考图 + 轮廓 + 原点十字 + 信息条；点「关闭」回到实况。把走查结果（成功/异常现象）写进任务报告，Task 12 转录进 `docs/验收记录-SM.md` §人工验收。

```bash
git add src/09界面/编辑器/FlowEditController.h src/09界面/编辑器/FlowEditController.cpp DEVLOG.md
git diff --staged --stat
git commit -m "feat(ui): SM Task 9 模型检视——参考图叠显轮廓/训练域/掩模/负区域/原点并回显估计对比度"
```

P2 完成后主会话更新 `HANDOFF.md`（里程碑），再进 P3。

---

# P3 评测与验收

### Task 10: 评测纯逻辑——配置、合成真值、报告

**Files:**
- Create: `src/10应用/评测/EvalConfig.h`、`EvalConfig.cpp`、`EvalSynth.h`、`EvalSynth.cpp`、`EvalReport.h`、`EvalReport.cpp`
- Modify: `src/10应用/CMakeLists.txt`（`add_executable(quartz …)` 列表加六个文件）、`src/tests/CMakeLists.txt`（加三个 `.cpp` 与 `TestEvalCore.cpp`；`target_include_directories` 加 `${CMAKE_SOURCE_DIR}/src/10应用/评测`）
- Create: `src/tests/TestEvalCore.cpp`

**Interfaces:**
- Produces（Task 11/12 用），全部在 `namespace quartz::app::eval`：
  ```cpp
  // EvalConfig.h
  struct SynthSpec { int nCount = 0; unsigned nSeed = 1; double dRotMin = 0, dRotMax = 0, dScaleMin = 1, dScaleMax = 1, dShiftMin = 0, dShiftMax = 0, dOcclMin = 0, dOcclMax = 0, dBrightMin = 0, dBrightMax = 0, dNoiseMin = 0, dNoiseMax = 0; };
  struct EvalCase { QString strName, strRef; double dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0; QVariantMap params; QStringList lstNatural, lstNegatives; SynthSpec synth; QVector<QVector<double>> vecClutterCircles; /* [row,col,radius]… → 通用引擎的 clutterFile */ };
  struct EvalGates { bool bSet = false; double dDetectRateMin = 0, dFalsePosRateMax = 1, dPosErr3SigmaMax = 1e9, dAngleErr3SigmaMax = 1e9; };
  struct EvalConfig {
      QString strImageRoot, strOutputDir; QStringList lstEngines; QVector<EvalCase> vecCases; EvalGates gates;
      static bool load(const QString& strPath, EvalConfig* pOut, QString* pErr);                       // 读文件 → parse；相对路径相对配置文件目录
      static bool parse(const QJsonObject& o, const QString& strBaseDir, EvalConfig* pOut, QString* pErr);
      static QStringList expandGlobs(const QString& strRoot, const QStringList& lstPatterns);        // "dir/name-*.png" → 相对 root 的路径，按名排序
  };
  // EvalSynth.h
  struct SynthSample { int nIndex = 0; double dRotDeg = 0, dScale = 1, dShiftRow = 0, dShiftCol = 0, dOcclusion = 0, dBright = 0, dNoise = 0, dTruthRow = 0, dTruthCol = 0; HalconCpp::HHomMat2D mat; };
  QVector<SynthSample> generateSamples(const SynthSpec& spec, double dOriginRow, double dOriginCol);   // std::mt19937(seed)，同参同果；真值 = 原点 + 平移（绕原点旋转/缩放不动原点）
  HalconCpp::HImage applySample(const HalconCpp::HImage& ref, const SynthSample& s, const EvalCase& c);   // AffineTransImage(constant) → 遮挡矩形(灰 128) → ScaleImage(1, bright) → AddNoiseWhite(noise)
  // EvalReport.h
  struct EvalRow { QString strCase, strEngine, strImage, strKind; /* natural | synthetic | negative */ double dTruthRow, dTruthCol, dTruthAngle, dTruthScale, dRow, dCol, dAngle, dScaleRow, dScaleCol, dScore = 0, dClutter; int nCount = 0; bool bFound = false; double dTimeMs = 0;
                   double errPos() const; double errAngleDeg() const; /* 折到 [-180,180] 取绝对值 */ double errScale() const; };   // 双精度成员缺省 NaN
  struct EvalSummary { QString strCase, strEngine; int nPositives = 0, nFound = 0, nNegatives = 0, nFalsePos = 0; double dDetectRate = 0, dFalsePosRate = 0, dPosMean, dPos3Sigma, dPosMax, dAngMean, dAng3Sigma, dAngMax, dScaleMean, dScale3Sigma, dTimeMean = 0, dTimeP95 = 0; };
  EvalSummary summarize(const QString& strCase, const QString& strEngine, const QVector<EvalRow>& rows);   // 误差只统计 synthetic 且 found 的行；3σ = 3×总体标准差；P95 = 最近秩
  QString csvHeader(); QString csvLine(const EvalRow& r);   // 20 列，逗号分隔，NaN 写空
  QString summaryMarkdown(const QVector<EvalSummary>& vec, const QStringList& lstGateLines);
  QJsonObject summaryJson(const EvalSummary& s);
  bool gatePass(const EvalSummary& s, const EvalGates& g, QStringList* pFailures);   // g.bSet 为假恒真
  ```

- [ ] **Step 1: 写测试（红）**

`src/tests/TestEvalCore.cpp`：

```cpp
// 20260907 ZJH SM Task 10：评测纯逻辑。判据全是解析值：真值 = 原点 + 平移；汇总的 mean/3σ/检出率用手算的固定行集核对
#include <doctest/doctest.h>
#include "EvalConfig.h"
#include "EvalReport.h"
#include "EvalSynth.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::app::eval;
using namespace HalconCpp;
namespace {
const char* kJson = R"({
  "imageRoot": "imgs", "outputDir": "out", "engines": ["classic", "generic"],
  "cases": [{ "name": "a", "ref": "a/ref.png", "modelRoi": [10, 20, 110, 220], "params": {"minScore": 0.6},
              "natural": ["a/img-*.png"], "negatives": ["b/*.png"],
              "synthetic": {"count": 3, "seed": 7, "rotDeg": [-30, 30], "scale": [0.9, 1.1], "shiftPx": [-5, 5], "occlusion": [0, 0.2], "brightness": [-10, 10], "noiseSigma": [0, 4]},
              "clutterCircles": [[700.5, 548.6, 21.6]] }],
  "gates": {"detectRateMin": 0.99, "falsePosRateMax": 0.0, "posErr3SigmaMax": 0.3, "angleErr3SigmaMax": 0.3}
})";
EvalRow row(const char* szKind, bool bFound, double dErrRow, double dErrCol, double dErrAngle, double dMs) {
    EvalRow r; r.strKind = szKind; r.bFound = bFound; r.dTruthRow = 100; r.dTruthCol = 100; r.dTruthAngle = 10; r.dTruthScale = 1;
    r.dRow = 100 + dErrRow; r.dCol = 100 + dErrCol; r.dAngle = 10 + dErrAngle; r.dScaleRow = 1; r.dTimeMs = dMs; return r;
}
}
TEST_CASE("评测配置: JSON 解析字段齐全、相对路径按配置目录、非法引擎与缺 ROI 报错、通配展开按名排序") {
    EvalConfig cfg; QString strErr;
    REQUIRE_MESSAGE(EvalConfig::parse(QJsonDocument::fromJson(kJson).object(), "C:/base", &cfg, &strErr), strErr.toStdString());
    CHECK(cfg.strImageRoot == "C:/base/imgs");
    CHECK(cfg.strOutputDir == "C:/base/out");
    CHECK(cfg.lstEngines == QStringList{"classic", "generic"});
    REQUIRE(cfg.vecCases.size() == 1);
    const EvalCase& c = cfg.vecCases[0];
    CHECK(c.strName == "a"); CHECK(c.dR1 == 10); CHECK(c.dC2 == 220);
    CHECK(c.params.value("minScore").toDouble() == 0.6);
    CHECK(c.synth.nCount == 3); CHECK(c.synth.nSeed == 7); CHECK(c.synth.dRotMin == -30); CHECK(c.synth.dNoiseMax == 4);
    REQUIRE(c.vecClutterCircles.size() == 1); CHECK(c.vecClutterCircles[0][2] == doctest::Approx(21.6));
    CHECK(cfg.gates.bSet); CHECK(cfg.gates.dPosErr3SigmaMax == 0.3);
    QJsonObject bad = QJsonDocument::fromJson(kJson).object(); bad.insert("engines", QJsonArray{"halcon"});
    CHECK_FALSE(EvalConfig::parse(bad, "C:/base", &cfg, &strErr)); CHECK(strErr.contains("engines"));
    QJsonObject noRoi = QJsonDocument::fromJson(kJson).object();
    QJsonArray cases = noRoi.value("cases").toArray(); QJsonObject c0 = cases[0].toObject(); c0.remove("modelRoi"); cases[0] = c0; noRoi.insert("cases", cases);
    CHECK_FALSE(EvalConfig::parse(noRoi, "C:/base", &cfg, &strErr)); CHECK(strErr.contains("modelRoi"));
    const QString strDir = QDir::tempPath() + "/quartz_eval_glob_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir + "/a");
    for (const char* sz : {"img-3.png", "img-1.png", "img-2.png", "other.png"}) { QFile f(strDir + "/a/" + sz); f.open(QIODevice::WriteOnly); f.write("x"); }
    CHECK(EvalConfig::expandGlobs(strDir, {"a/img-*.png"}) == QStringList{"a/img-1.png", "a/img-2.png", "a/img-3.png"});
    QDir(strDir).removeRecursively();
}
TEST_CASE("合成样本: 同种子同果、范围内、真值 = 原点 + 平移（解析）、变换矩阵把原点映到真值") {
    SynthSpec s; s.nCount = 20; s.nSeed = 11; s.dRotMin = -45; s.dRotMax = 45; s.dScaleMin = 0.8; s.dScaleMax = 1.2; s.dShiftMin = -30; s.dShiftMax = 30;
    const QVector<SynthSample> a = generateSamples(s, 100.0, 110.0), b = generateSamples(s, 100.0, 110.0);
    REQUIRE(a.size() == 20);
    for (int i = 0; i < 20; ++i) {
        CHECK(a[i].dRotDeg == b[i].dRotDeg); CHECK(a[i].dShiftRow == b[i].dShiftRow);
        CHECK(a[i].dRotDeg >= -45); CHECK(a[i].dRotDeg <= 45); CHECK(a[i].dScale >= 0.8); CHECK(a[i].dScale <= 1.2);
        CHECK(a[i].dTruthRow == doctest::Approx(100.0 + a[i].dShiftRow).epsilon(1e-12));
        CHECK(a[i].dTruthCol == doctest::Approx(110.0 + a[i].dShiftCol).epsilon(1e-12));
        double dC = 0; const double dR = a[i].mat.AffineTransPoint2d(100.0, 110.0, &dC);
        CHECK(dR == doctest::Approx(a[i].dTruthRow).epsilon(1e-9)); CHECK(dC == doctest::Approx(a[i].dTruthCol).epsilon(1e-9));
    }
    HImage img; img.GenImageConst("byte", 300, 200);
    EvalCase c; c.dR1 = 50; c.dC1 = 50; c.dR2 = 150; c.dC2 = 250;
    SynthSample smp = a[0]; smp.dOcclusion = 0.3; smp.dBright = 20; smp.dNoise = 5;
    const HImage out = applySample(img, smp, c);
    CHECK(out.Width().L() == 300); CHECK(out.Height().L() == 200);   // 尺寸不变（AdaptImageSize=false）
}
TEST_CASE("汇总: 固定行集的检出率/误检率/误差 mean/3σ/max/P95 精确；门槛判定") {
    QVector<EvalRow> rows;
    rows << row("synthetic", true, 0.3, 0.4, 0.1, 10) << row("synthetic", true, 0.0, 0.0, -0.3, 30) << row("synthetic", false, 0, 0, 0, 20)
         << row("natural", true, 0, 0, 0, 40) << row("negative", true, 0, 0, 0, 5) << row("negative", false, 0, 0, 0, 5);
    const EvalSummary s = summarize("a", "generic", rows);
    CHECK(s.nPositives == 4); CHECK(s.nFound == 3); CHECK(s.dDetectRate == doctest::Approx(0.75));
    CHECK(s.nNegatives == 2); CHECK(s.nFalsePos == 1); CHECK(s.dFalsePosRate == doctest::Approx(0.5));
    // 位置误差只看 synthetic 且 found：0.5 与 0.0 → mean 0.25，总体 σ 0.25 → 3σ 0.75，max 0.5
    CHECK(s.dPosMean == doctest::Approx(0.25)); CHECK(s.dPos3Sigma == doctest::Approx(0.75)); CHECK(s.dPosMax == doctest::Approx(0.5));
    CHECK(s.dAngMean == doctest::Approx(0.2)); CHECK(s.dAngMax == doctest::Approx(0.3));
    CHECK(s.dTimeMean == doctest::Approx(110.0 / 6.0));
    CHECK(s.dTimeP95 == doctest::Approx(40.0));   // 6 个样本最近秩 ceil(0.95×6)=6 → 第 6 大 = 40
    EvalGates g; g.bSet = true; g.dDetectRateMin = 0.99; g.dFalsePosRateMax = 0.0; g.dPosErr3SigmaMax = 0.3; g.dAngleErr3SigmaMax = 5;
    QStringList lstFail;
    CHECK_FALSE(gatePass(s, g, &lstFail));
    CHECK(lstFail.size() == 3);   // 检出率、误检率、位置 3σ
    g.bSet = false; CHECK(gatePass(s, g, &lstFail));
    CHECK(csvLine(rows[0]).count(',') == 19);
    CHECK(summaryMarkdown({s}, {}).contains("generic"));
}
```

`src/tests/CMakeLists.txt`：`add_executable` 列表加 `TestEvalCore.cpp` 与 `${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalConfig.cpp`、`EvalSynth.cpp`、`EvalReport.cpp`；`target_include_directories(quartz_tests PRIVATE …)` 加 `${CMAKE_SOURCE_DIR}/src/10应用/评测`。Run `-SourceFilter "*TestEvalCore*"` → 编译失败即红。

- [ ] **Step 2: 实现**

`EvalConfig.cpp` 要点：

```cpp
static bool pair2(const QJsonObject& o, const char* szKey, double* pMin, double* pMax, double dDefMin, double dDefMax, QString* pErr) {
    if (!o.contains(QLatin1String(szKey))) { *pMin = dDefMin; *pMax = dDefMax; return true; }
    const QJsonArray a = o.value(QLatin1String(szKey)).toArray();
    if (a.size() != 2) { if (pErr) *pErr = QStringLiteral("%1 必须是 [min, max]").arg(QLatin1String(szKey)); return false; }
    *pMin = a[0].toDouble(); *pMax = a[1].toDouble();
    if (!(*pMin <= *pMax)) { if (pErr) *pErr = QStringLiteral("%1 的 min 必须 ≤ max").arg(QLatin1String(szKey)); return false; }
    return true;
}
static QString absPath(const QString& strBase, const QString& strIn) { return QDir::isAbsolutePath(strIn) ? QDir::cleanPath(strIn) : QDir::cleanPath(strBase + QLatin1Char('/') + strIn); }
bool EvalConfig::parse(const QJsonObject& o, const QString& strBaseDir, EvalConfig* pOut, QString* pErr) {
    EvalConfig cfg;
    if (!o.contains("imageRoot")) { if (pErr) *pErr = QStringLiteral("缺 imageRoot"); return false; }
    cfg.strImageRoot = absPath(strBaseDir, o.value("imageRoot").toString());
    cfg.strOutputDir = absPath(strBaseDir, o.value("outputDir").toString(QStringLiteral("eval_out")));
    for (const QJsonValue& v : o.value("engines").toArray()) {
        const QString s = v.toString();
        if (s != QStringLiteral("classic") && s != QStringLiteral("generic")) { if (pErr) *pErr = QStringLiteral("engines 只认 classic/generic，收到 %1").arg(s); return false; }
        cfg.lstEngines << s;
    }
    if (cfg.lstEngines.isEmpty()) { if (pErr) *pErr = QStringLiteral("engines 为空"); return false; }
    for (const QJsonValue& v : o.value("cases").toArray()) {
        const QJsonObject c = v.toObject();
        EvalCase ec;
        ec.strName = c.value("name").toString(); ec.strRef = c.value("ref").toString();
        if (ec.strName.isEmpty() || ec.strRef.isEmpty()) { if (pErr) *pErr = QStringLiteral("case 缺 name/ref"); return false; }
        const QJsonArray roi = c.value("modelRoi").toArray();
        if (roi.size() != 4) { if (pErr) *pErr = QStringLiteral("case %1 缺 modelRoi [r1,c1,r2,c2]").arg(ec.strName); return false; }
        ec.dR1 = roi[0].toDouble(); ec.dC1 = roi[1].toDouble(); ec.dR2 = roi[2].toDouble(); ec.dC2 = roi[3].toDouble();
        ec.params = c.value("params").toObject().toVariantMap();
        for (const QJsonValue& p : c.value("natural").toArray()) ec.lstNatural << p.toString();
        for (const QJsonValue& p : c.value("negatives").toArray()) ec.lstNegatives << p.toString();
        for (const QJsonValue& cc : c.value("clutterCircles").toArray()) { QVector<double> v3; for (const QJsonValue& d : cc.toArray()) v3 << d.toDouble(); if (v3.size() == 3) ec.vecClutterCircles << v3; }
        if (c.contains("synthetic")) {
            const QJsonObject s = c.value("synthetic").toObject();
            ec.synth.nCount = s.value("count").toInt(); ec.synth.nSeed = static_cast<unsigned>(s.value("seed").toInt(1));
            if (!pair2(s, "rotDeg", &ec.synth.dRotMin, &ec.synth.dRotMax, 0, 0, pErr) || !pair2(s, "scale", &ec.synth.dScaleMin, &ec.synth.dScaleMax, 1, 1, pErr)
             || !pair2(s, "shiftPx", &ec.synth.dShiftMin, &ec.synth.dShiftMax, 0, 0, pErr) || !pair2(s, "occlusion", &ec.synth.dOcclMin, &ec.synth.dOcclMax, 0, 0, pErr)
             || !pair2(s, "brightness", &ec.synth.dBrightMin, &ec.synth.dBrightMax, 0, 0, pErr) || !pair2(s, "noiseSigma", &ec.synth.dNoiseMin, &ec.synth.dNoiseMax, 0, 0, pErr)) return false;
        }
        cfg.vecCases << ec;
    }
    if (cfg.vecCases.isEmpty()) { if (pErr) *pErr = QStringLiteral("cases 为空"); return false; }
    if (o.contains("gates")) {
        const QJsonObject g = o.value("gates").toObject();
        cfg.gates.bSet = true;
        cfg.gates.dDetectRateMin = g.value("detectRateMin").toDouble(0); cfg.gates.dFalsePosRateMax = g.value("falsePosRateMax").toDouble(1);
        cfg.gates.dPosErr3SigmaMax = g.value("posErr3SigmaMax").toDouble(1e9); cfg.gates.dAngleErr3SigmaMax = g.value("angleErr3SigmaMax").toDouble(1e9);
    }
    *pOut = cfg;
    return true;
}
QStringList EvalConfig::expandGlobs(const QString& strRoot, const QStringList& lstPatterns) {
    QStringList out;
    for (const QString& p : lstPatterns) {
        const int nSlash = p.lastIndexOf(QLatin1Char('/'));
        const QString strSub = nSlash >= 0 ? p.left(nSlash) : QString(), strName = nSlash >= 0 ? p.mid(nSlash + 1) : p;
        const QDir dir(strRoot + (strSub.isEmpty() ? QString() : QLatin1Char('/') + strSub));
        for (const QString& f : dir.entryList({strName}, QDir::Files, QDir::Name)) out << (strSub.isEmpty() ? f : strSub + QLatin1Char('/') + f);
    }
    return out;
}
```

`EvalSynth.h` 顶部定义 `inline constexpr double kPi = 3.14159265358979323846;`（`namespace quartz::app::eval`），`EvalSynth.cpp` 与 Task 11 的 `EvalEngine.cpp` 共用；`EvalSynth.cpp` 需 `#include <random>`。

`EvalSynth.cpp`：

```cpp
QVector<SynthSample> generateSamples(const SynthSpec& spec, double dOriginRow, double dOriginCol) {
    std::mt19937 rng(spec.nSeed);
    auto uni = [&rng](double a, double b) { return a >= b ? a : std::uniform_real_distribution<double>(a, b)(rng); };   // 20260907 ZJH min==max 时不构造分布（UB）
    QVector<SynthSample> vec;
    for (int i = 0; i < spec.nCount; ++i) {
        SynthSample s; s.nIndex = i;
        s.dRotDeg = uni(spec.dRotMin, spec.dRotMax); s.dScale = uni(spec.dScaleMin, spec.dScaleMax);
        s.dShiftRow = uni(spec.dShiftMin, spec.dShiftMax); s.dShiftCol = uni(spec.dShiftMin, spec.dShiftMax);
        s.dOcclusion = uni(spec.dOcclMin, spec.dOcclMax); s.dBright = uni(spec.dBrightMin, spec.dBrightMax); s.dNoise = uni(spec.dNoiseMin, spec.dNoiseMax);
        s.mat.HomMat2dIdentity();
        s.mat = s.mat.HomMat2dRotate(s.dRotDeg * kPi / 180.0, dOriginRow, dOriginCol);   // 绕原点转、绕原点缩：原点不动
        s.mat = s.mat.HomMat2dScale(s.dScale, s.dScale, dOriginRow, dOriginCol);
        s.mat = s.mat.HomMat2dTranslate(s.dShiftRow, s.dShiftCol);
        s.dTruthRow = dOriginRow + s.dShiftRow; s.dTruthCol = dOriginCol + s.dShiftCol;   // 解析真值，不经浮点矩阵
        vec << s;
    }
    return vec;
}
HalconCpp::HImage applySample(const HalconCpp::HImage& ref, const SynthSample& s, const EvalCase& c) {
    HalconCpp::HImage img = ref.AffineTransImage(s.mat, "constant", "false");
    if (s.dOcclusion > 0.0) {
        // 20260907 ZJH 遮挡：以真值为中心、按 ROI 尺寸×尺度算零件包围盒，从顶部盖住 occlusion 比例的高度
        const double dH = (c.dR2 - c.dR1) * s.dScale, dW = (c.dC2 - c.dC1) * s.dScale;
        HalconCpp::HRegion occ; occ.GenRectangle1(s.dTruthRow - dH / 2, s.dTruthCol - dW / 2, s.dTruthRow - dH / 2 + dH * s.dOcclusion, s.dTruthCol + dW / 2);
        img = img.PaintRegion(occ, 128.0, "fill");
    }
    if (s.dBright != 0.0) img = img.ScaleImage(1.0, s.dBright);
    if (s.dNoise > 0.0) img = img.AddNoiseWhite(s.dNoise);
    return img;
}
```

`EvalReport.cpp`：`errPos = hypot(dRow−dTruthRow, dCol−dTruthCol)`；`errAngleDeg`：`d = dAngle − dTruthAngle; while (d > 180) d -= 360; while (d < -180) d += 360; return fabs(d)`；`summarize`：positives = kind ≠ negative；误差样本 = synthetic ∧ found；mean/3σ（总体）/max；时间 mean 与 P95（排序后取 `ceil(0.95·n)` 位）；`csvHeader` = `case,engine,image,kind,truthRow,truthCol,truthAngle,truthScale,row,col,angle,scaleRow,scaleCol,score,clutterScore,count,found,timeMs,errPos,errAngle`（20 列）；`summaryMarkdown` 一张表：`| case | engine | 检出率 | 误检率 | 位置 mean/3σ/max | 角度 mean/3σ/max | 尺度 mean/3σ | 耗时 mean/P95 |` + 门槛行；`gatePass` 逐条比较并把失败项文案（含实测值与门槛）推进 `pFailures`。

- [ ] **Step 3: 跑（绿）+ 提交**

Run `-SourceFilter "*TestEvalCore*"` → `RESULT total=3 passed=3 failed=0`；`cmake --build --preset debug --target quartz` → 0 错误（六个文件已进主程序列表，虽然还没人调用）。

```bash
git add src/10应用/评测/EvalConfig.h src/10应用/评测/EvalConfig.cpp src/10应用/评测/EvalSynth.h src/10应用/评测/EvalSynth.cpp src/10应用/评测/EvalReport.h src/10应用/评测/EvalReport.cpp src/10应用/CMakeLists.txt src/tests/CMakeLists.txt src/tests/TestEvalCore.cpp DEVLOG.md
git diff --staged --stat
git commit -m "feat(app): SM Task 10 评测纯逻辑——配置解析、合成变换解析真值、CSV/汇总/门槛"
```

---

### Task 11: 评测引擎、主循环与 `--eval`

**Files:**
- Create: `src/10应用/评测/EvalEngine.h`、`EvalEngine.cpp`、`EvalRunner.h`、`EvalRunner.cpp`
- Modify: `src/10应用/CMakeLists.txt`、`src/tests/CMakeLists.txt`（加两个 `.cpp` 与 `TestEvalRunner.cpp`）
- Modify: `src/10应用/CommandLine.h`（加 `QString strEvalConfig;`）、`CommandLine.cpp`（加 `--eval <file>` 选项）、`main.cpp:92-108`（早判加 `--eval`）
- Create: `src/tests/TestEvalRunner.cpp`

**Interfaces:**
- Produces：
  ```cpp
  struct EvalHit { bool bFound = false; double dRow, dCol, dAngleDeg, dScaleRow, dScaleCol, dClutter; double dScore = 0; int nCount = 0; };   // double 缺省 NaN
  class IEvalEngine { public: virtual ~IEvalEngine() = default; virtual QString name() const = 0;
      virtual bool train(const HalconCpp::HImage& ref, const EvalCase& c, const QString& strWorkDir, QString* pErr) = 0;
      virtual bool find(const HalconCpp::HImage& img, EvalHit* pHit, QString* pErr) = 0; };
  std::unique_ptr<IEvalEngine> makeEngine(const QString& strName, quartz::vision::ToolRegistry& registry, QString* pErr);
  class EvalRunner { public:
      static int runFile(const QString& strConfigPath, QTextStream& out);                                   // 0 通过 / 1 配置或运行错误 / 2 门槛未过
      static int run(const EvalConfig& cfg, const QString& strPluginDir, QTextStream& out, QVector<EvalSummary>* pSummaries); };
  ```
- 经典引擎参数映射：`minScore angleStart angleExtent numLevels contrast greediness subpixel maxOverlap scaleMode isoScaleMin/Max scaleRow*/scaleCol*`，其余键忽略（经典 API 没有）。通用引擎把 `params` 原样透传给插件，外加 `refImage`（绝对路径）、`modelRoi`、`modelFile = <workDir>/<case>.gshm`、`trainRequest = 1`；有 `clutterCircles` 时先把圆并成区域写 `<workDir>/<case>.clutter.hobj` 并设 `clutterFile`。

- [ ] **Step 1: 端到端测试（红）**

`src/tests/TestEvalRunner.cpp`：

```cpp
// 20260907 ZJH SM Task 11：评测端到端——合成零件 + 6 个合成样本 + 1 张自然图 + 1 张空白负样本，两引擎检出率必须精确 1.0、误检 0
#include <doctest/doctest.h>
#include "EvalConfig.h"
#include "EvalReport.h"
#include "EvalRunner.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QUuid>
#include <HalconCpp.h>
using namespace quartz::app::eval;
using namespace HalconCpp;
namespace {
HImage synthPart() {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;  dot.GenCircle(70.0, 140.0, 8.0);
    return img.PaintRegion(rect, 220.0, "fill").PaintRegion(dot, 220.0, "fill");
}
}
TEST_CASE("评测端到端: 两引擎在合成用例上检出率 1.0、误检 0、位置误差 < 0.5 px，产出 CSV 与 summary") {
    const QString strDir = QDir::tempPath() + "/quartz_eval_e2e_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir + "/imgs/neg"));
    synthPart().WriteImage("png", 0, (strDir + "/imgs/ref.png").toStdString().c_str());
    HImage blank; blank.GenImageConst("byte", 200, 200);
    blank.WriteImage("png", 0, (strDir + "/imgs/neg/blank.png").toStdString().c_str());
    EvalConfig cfg;
    cfg.strImageRoot = strDir + "/imgs"; cfg.strOutputDir = strDir + "/out"; cfg.lstEngines = {"classic", "generic"};
    EvalCase c; c.strName = "part"; c.strRef = "ref.png"; c.dR1 = 60; c.dC1 = 60; c.dR2 = 140; c.dC2 = 160;
    c.params = {{"minScore", 0.5}}; c.lstNatural = {"ref.png"}; c.lstNegatives = {"neg/*.png"};
    c.synth.nCount = 6; c.synth.nSeed = 3; c.synth.dRotMin = -30; c.synth.dRotMax = 30; c.synth.dShiftMin = -15; c.synth.dShiftMax = 15; c.synth.dScaleMin = 1; c.synth.dScaleMax = 1;
    cfg.vecCases << c;
    QString strLog; QTextStream out(&strLog);
    QVector<EvalSummary> vec;
    const int nExit = EvalRunner::run(cfg, QCoreApplication::applicationDirPath() + "/plugins/tools", out, &vec);
    INFO(strLog.toStdString());
    CHECK(nExit == 0);
    REQUIRE(vec.size() == 2);
    for (const EvalSummary& s : vec) {
        CHECK(s.nPositives == 7); CHECK(s.nFound == 7); CHECK(s.dDetectRate == doctest::Approx(1.0));
        CHECK(s.nNegatives == 1); CHECK(s.nFalsePos == 0);
        CHECK(s.dPosMax < 0.5);
        CHECK(QFile::exists(strDir + "/out/part-" + s.strEngine + ".csv"));
    }
    CHECK(QFile::exists(strDir + "/out/summary.md"));
    CHECK(QFile::exists(strDir + "/out/summary.json"));
    QDir(strDir).removeRecursively();
}
```

- [ ] **Step 2: 引擎**

`EvalEngine.cpp` 经典引擎（只列契约级代码，签名按 HShapeModel.h:284-294 与 `FindScaledShapeModel`/`FindAnisoShapeModel` 各自的声明写）：

```cpp
class ClassicEngine final : public IEvalEngine {
public:
    QString name() const override { return QStringLiteral("classic"); }
    bool train(const HalconCpp::HImage& ref, const EvalCase& c, const QString&, QString* pErr) override {
        try {
            readParams(c.params);
            HalconCpp::HRegion roi; roi.GenRectangle1(c.dR1, c.dC1, c.dR2, c.dC2);
            const HalconCpp::HImage tmpl = ref.ReduceDomain(roi);
            const HalconCpp::HTuple htLevels = m_nNumLevels > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_nNumLevels)) : HalconCpp::HTuple("auto");
            const HalconCpp::HTuple htContrast = m_nContrast > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_nContrast)) : HalconCpp::HTuple("auto");
            if (m_strScaleMode == QStringLiteral("iso")) m_model.CreateScaledShapeModel(tmpl, htLevels, m_dAngleStart, m_dAngleExtent, HalconCpp::HTuple("auto"), m_dIsoMin, m_dIsoMax, HalconCpp::HTuple("auto"), HalconCpp::HTuple("auto"), "use_polarity", htContrast, HalconCpp::HTuple("auto"));
            else if (m_strScaleMode == QStringLiteral("aniso")) m_model.CreateAnisoShapeModel(tmpl, htLevels, m_dAngleStart, m_dAngleExtent, HalconCpp::HTuple("auto"), m_dRowMin, m_dRowMax, HalconCpp::HTuple("auto"), m_dColMin, m_dColMax, HalconCpp::HTuple("auto"), HalconCpp::HTuple("auto"), "use_polarity", htContrast, HalconCpp::HTuple("auto"));
            else m_model.CreateShapeModel(tmpl, htLevels, m_dAngleStart, m_dAngleExtent, HalconCpp::HTuple("auto"), HalconCpp::HTuple("auto"), "use_polarity", htContrast, HalconCpp::HTuple("auto"));
            return true;
        } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }
    }
    bool find(const HalconCpp::HImage& img, EvalHit* pHit, QString* pErr) override {
        try {
            HalconCpp::HTuple r, c, a, sr, sc, s;
            if (m_strScaleMode == QStringLiteral("iso")) { m_model.FindScaledShapeModel(img, m_dAngleStart, m_dAngleExtent, m_dIsoMin, m_dIsoMax, m_dMinScore, 1, m_dMaxOverlap, m_strSubpixel.toUtf8().constData(), 0, m_dGreediness, &r, &c, &a, &sr, &s); sc = sr; }
            else if (m_strScaleMode == QStringLiteral("aniso")) m_model.FindAnisoShapeModel(img, m_dAngleStart, m_dAngleExtent, m_dRowMin, m_dRowMax, m_dColMin, m_dColMax, m_dMinScore, 1, m_dMaxOverlap, m_strSubpixel.toUtf8().constData(), 0, m_dGreediness, &r, &c, &a, &sr, &sc, &s);
            else { m_model.FindShapeModel(img, m_dAngleStart, m_dAngleExtent, m_dMinScore, 1, m_dMaxOverlap, m_strSubpixel.toUtf8().constData(), 0, m_dGreediness, &r, &c, &a, &s); sr = HalconCpp::HTuple(1.0); sc = sr; }
            EvalHit hit; hit.nCount = static_cast<int>(s.Length()); hit.bFound = hit.nCount > 0;
            if (hit.bFound) { hit.dRow = r[0].D(); hit.dCol = c[0].D(); hit.dAngleDeg = a[0].D() * 180.0 / kPi; hit.dScaleRow = sr[0].D(); hit.dScaleCol = sc[0].D(); hit.dScore = s[0].D(); }
            *pHit = hit; return true;
        } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }
    }
private:
    void readParams(const QVariantMap& p);   // 键缺省：minScore 0.5、angleStart −180、angleExtent 360、numLevels 0、contrast 0、greediness 0.9、subpixel least_squares_high、maxOverlap 0.5、scaleMode none、iso 0.9/1.1、row/col 0.9/1.1；角度这里转弧度
    HalconCpp::HShapeModel m_model; double m_dMinScore = 0.5, m_dAngleStart = -kPi, m_dAngleExtent = 2 * kPi, m_dMaxOverlap = 0.5, m_dGreediness = 0.9, m_dIsoMin = 0.9, m_dIsoMax = 1.1, m_dRowMin = 0.9, m_dRowMax = 1.1, m_dColMin = 0.9, m_dColMax = 1.1;
    int m_nNumLevels = 0, m_nContrast = 0; QString m_strSubpixel = QStringLiteral("least_squares_high"), m_strScaleMode = QStringLiteral("none");
};
```

通用引擎：

```cpp
class GenericEngine final : public IEvalEngine {
public:
    explicit GenericEngine(std::unique_ptr<quartz::abi::ITool> pTool) : m_pTool(std::move(pTool)) {}
    QString name() const override { return QStringLiteral("generic"); }
    bool train(const HalconCpp::HImage& ref, const EvalCase& c, const QString& strWorkDir, QString* pErr) override {
        const QString strRef = strWorkDir + QLatin1Char('/') + c.strName + QStringLiteral(".ref.png");
        try { ref.WriteImage("png", 0, strRef.toStdString().c_str()); } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }
        quartz::abi::ParamSet ps;
        for (auto it = c.params.cbegin(); it != c.params.cend(); ++it) ps.set(it.key(), it.value());
        ps.set(QStringLiteral("refImage"), strRef);   // 绝对路径：resolveRecipePath 原样放行
        ps.set(QStringLiteral("modelRoi"), QVariantMap{{"r1", c.dR1}, {"c1", c.dC1}, {"r2", c.dR2}, {"c2", c.dC2}});
        ps.set(QStringLiteral("modelFile"), strWorkDir + QLatin1Char('/') + c.strName + QStringLiteral(".gshm"));
        ps.set(QStringLiteral("trainRequest"), 1);
        if (!c.vecClutterCircles.isEmpty()) {
            HalconCpp::HRegion clutter; clutter.GenEmptyRegion();
            for (const QVector<double>& v : c.vecClutterCircles) { HalconCpp::HRegion circ; circ.GenCircle(v[0], v[1], v[2]); clutter = clutter.Union2(circ); }
            const QString strClutter = strWorkDir + QLatin1Char('/') + c.strName + QStringLiteral(".clutter.hobj");
            try { clutter.WriteRegion(strClutter.toStdString().c_str()); } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }
            ps.set(QStringLiteral("clutterFile"), strClutter);
        }
        return m_pTool->applyParams(ps, pErr);
    }
    bool find(const HalconCpp::HImage& img, EvalHit* pHit, QString* pErr) override {
        quartz::abi::ResultTable table;
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
        auto pFrame = std::make_shared<quartz::abi::Frame>(); pFrame->hoImage = img;
        quartz::abi::RunContext rc; rc.frame = pFrame; rc.pTable = &table;
        quartz::abi::ToolContext ctx(rc); ctx.strNode = QStringLiteral("形状匹配");
        const quartz::abi::ToolStatus st = m_pTool->run(ctx);
        if (st != quartz::abi::ToolStatus::Ok) { if (pErr) *pErr = ctx.strError; return false; }
        auto d = [&table](const char* sz) { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(sz))[0].toDouble(); };
        EvalHit hit; hit.bFound = table.scalar(QStringLiteral("形状匹配.found"))[0].toBool(); hit.nCount = table.scalar(QStringLiteral("形状匹配.count"))[0].toInt();
        if (hit.bFound) { hit.dRow = d("row"); hit.dCol = d("col"); hit.dAngleDeg = d("angle"); hit.dScaleRow = d("scaleRow"); hit.dScaleCol = d("scaleCol"); hit.dScore = d("score"); hit.dClutter = d("clutterScore"); }
        *pHit = hit; return true;
    }
private:
    std::unique_ptr<quartz::abi::ITool> m_pTool;
};
std::unique_ptr<IEvalEngine> makeEngine(const QString& strName, quartz::vision::ToolRegistry& registry, QString* pErr) {
    if (strName == QStringLiteral("classic")) return std::make_unique<ClassicEngine>();
    if (strName == QStringLiteral("generic")) {
        std::unique_ptr<quartz::abi::ITool> pTool = registry.create(QStringLiteral("ShapeMatch"));
        if (!pTool) { if (pErr) *pErr = QStringLiteral("插件目录里没有 ShapeMatch 算子"); return nullptr; }
        return std::make_unique<GenericEngine>(std::move(pTool));
    }
    if (pErr) *pErr = QStringLiteral("未知引擎 %1").arg(strName);
    return nullptr;
}
```

- [ ] **Step 3: 主循环**

`EvalRunner.cpp`：

```cpp
int EvalRunner::run(const EvalConfig& cfg, const QString& strPluginDir, QTextStream& out, QVector<EvalSummary>* pSummaries) {
    quartz::vision::ToolRegistry registry;
    quartz::vision::PluginHost host;
    if (cfg.lstEngines.contains(QStringLiteral("generic"))) host.loadAll(strPluginDir, registry);
    QString strErr;
    if (!QDir().mkpath(cfg.strOutputDir)) { out << "cannot create " << cfg.strOutputDir << "\n"; return 1; }
    const QString strWork = cfg.strOutputDir + QStringLiteral("/work");
    QDir().mkpath(strWork);
    QVector<EvalSummary> vecAll;
    QStringList lstGateLines;
    int nExit = 0;
    for (const EvalCase& c : cfg.vecCases) {
        HalconCpp::HImage ref;
        try { ref.ReadImage((cfg.strImageRoot + QLatin1Char('/') + c.strRef).toStdString().c_str()); if (ref.CountChannels() > 1) ref = ref.Rgb1ToGray(); }
        catch (HalconCpp::HException& e) { out << c.strName << ": read ref failed: " << e.ErrorMessage().Text() << "\n"; return 1; }
        const double dOriginRow = (c.dR1 + c.dR2) / 2.0, dOriginCol = (c.dC1 + c.dC2) / 2.0;   // 两引擎原点都是矩形训练域重心 = 中心（评测不用掩模）
        const QVector<SynthSample> vecSynth = generateSamples(c.synth, dOriginRow, dOriginCol);
        const QStringList lstNatural = EvalConfig::expandGlobs(cfg.strImageRoot, c.lstNatural), lstNeg = EvalConfig::expandGlobs(cfg.strImageRoot, c.lstNegatives);
        QMap<QString, EvalSummary> mapByEngine;
        for (const QString& strEngine : cfg.lstEngines) {
            std::unique_ptr<IEvalEngine> pEngine = makeEngine(strEngine, registry, &strErr);
            if (!pEngine) { out << strErr << "\n"; return 1; }
            QElapsedTimer t; t.start();
            if (!pEngine->train(ref, c, strWork, &strErr)) { out << c.strName << "/" << strEngine << ": train failed: " << strErr << "\n"; return 1; }
            out << c.strName << "/" << strEngine << ": trained in " << t.elapsed() << " ms\n";
            QVector<EvalRow> rows;
            auto runOne = [&](const HalconCpp::HImage& img, const QString& strImage, const char* szKind, const SynthSample* pS) {
                EvalRow r; r.strCase = c.strName; r.strEngine = strEngine; r.strImage = strImage; r.strKind = QLatin1String(szKind);
                if (pS) { r.dTruthRow = pS->dTruthRow; r.dTruthCol = pS->dTruthCol; r.dTruthAngle = pS->dRotDeg; r.dTruthScale = pS->dScale; }
                EvalHit hit; QElapsedTimer tf; tf.start();
                if (!pEngine->find(img, &hit, &strErr)) out << "  find error on " << strImage << ": " << strErr << "\n";
                r.dTimeMs = tf.nsecsElapsed() / 1e6;
                r.bFound = hit.bFound; r.nCount = hit.nCount; r.dRow = hit.dRow; r.dCol = hit.dCol; r.dAngle = hit.dAngleDeg; r.dScaleRow = hit.dScaleRow; r.dScaleCol = hit.dScaleCol; r.dScore = hit.dScore; r.dClutter = hit.dClutter;
                rows << r;
            };
            for (const QString& f : lstNatural) { HalconCpp::HImage img; try { img.ReadImage((cfg.strImageRoot + QLatin1Char('/') + f).toStdString().c_str()); if (img.CountChannels() > 1) img = img.Rgb1ToGray(); } catch (HalconCpp::HException&) { continue; } runOne(img, f, "natural", nullptr); }
            for (const SynthSample& s : vecSynth) runOne(applySample(ref, s, c), QStringLiteral("synth-%1").arg(s.nIndex), "synthetic", &s);
            for (const QString& f : lstNeg) { HalconCpp::HImage img; try { img.ReadImage((cfg.strImageRoot + QLatin1Char('/') + f).toStdString().c_str()); if (img.CountChannels() > 1) img = img.Rgb1ToGray(); } catch (HalconCpp::HException&) { continue; } runOne(img, f, "negative", nullptr); }
            QFile fCsv(cfg.strOutputDir + QLatin1Char('/') + c.strName + QLatin1Char('-') + strEngine + QStringLiteral(".csv"));
            if (fCsv.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) { QTextStream ts(&fCsv); ts << csvHeader() << "\n"; for (const EvalRow& r : rows) ts << csvLine(r) << "\n"; }
            const EvalSummary s = summarize(c.strName, strEngine, rows);
            mapByEngine.insert(strEngine, s);
            vecAll << s;
            QStringList lstFail;
            if (strEngine == QStringLiteral("generic") && !gatePass(s, cfg.gates, &lstFail)) { nExit = 2; for (const QString& l : lstFail) lstGateLines << c.strName + QStringLiteral(": ") + l; }
        }
        // 20260907 ZJH 无条件门槛（spec §7.3）：通用不劣于经典。浮点噪声给 5% + 0.01 px 的余量，检出率/误检率不给余量
        if (mapByEngine.contains(QStringLiteral("classic")) && mapByEngine.contains(QStringLiteral("generic"))) {
            const EvalSummary& a = mapByEngine[QStringLiteral("classic")]; const EvalSummary& b = mapByEngine[QStringLiteral("generic")];
            if (b.dDetectRate < a.dDetectRate) { nExit = 2; lstGateLines << QStringLiteral("%1: 通用检出率 %2 低于经典 %3").arg(c.strName).arg(b.dDetectRate).arg(a.dDetectRate); }
            if (b.dFalsePosRate > a.dFalsePosRate) { nExit = 2; lstGateLines << QStringLiteral("%1: 通用误检率 %2 高于经典 %3").arg(c.strName).arg(b.dFalsePosRate).arg(a.dFalsePosRate); }
            if (!std::isnan(a.dPos3Sigma) && !std::isnan(b.dPos3Sigma) && b.dPos3Sigma > a.dPos3Sigma * 1.05 + 0.01) { nExit = 2; lstGateLines << QStringLiteral("%1: 通用位置 3σ %2 劣于经典 %3").arg(c.strName).arg(b.dPos3Sigma).arg(a.dPos3Sigma); }
        }
    }
    QFile fMd(cfg.strOutputDir + QStringLiteral("/summary.md"));
    if (fMd.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) { QTextStream ts(&fMd); ts << summaryMarkdown(vecAll, lstGateLines); }
    QJsonArray arr; for (const EvalSummary& s : vecAll) arr << summaryJson(s);
    QFile fJson(cfg.strOutputDir + QStringLiteral("/summary.json"));
    if (fJson.open(QIODevice::WriteOnly | QIODevice::Truncate)) fJson.write(QJsonDocument(arr).toJson());
    out << summaryMarkdown(vecAll, lstGateLines);
    if (pSummaries) *pSummaries = vecAll;
    return nExit;
}
int EvalRunner::runFile(const QString& strConfigPath, QTextStream& out) {
    EvalConfig cfg; QString strErr;
    if (!EvalConfig::load(strConfigPath, &cfg, &strErr)) { out << "config error: " << strErr << "\n"; return 1; }
    return run(cfg, quartz::foundation::Paths::pluginsTools(), out, nullptr);
}
```

- [ ] **Step 4: `--eval`**

`CommandLine.h` 加 `QString strEvalConfig;   // 20260907 ZJH SM：非空 = 评测模式，走 QCoreApplication 跑完退出`。`CommandLine.cpp` 加 `const QCommandLineOption optEval(QStringLiteral("eval"), QStringLiteral("评测模式：按配置跑形状匹配经典 vs 通用引擎，写 CSV 与 summary 后退出（0 通过 / 1 错误 / 2 门槛未过）"), QStringLiteral("file"));`，加进 `addOptions`，解析处 `opt.strEvalConfig = parser.value(optEval);`。`main.cpp:96-108` 改为：

```cpp
    bool bHeadless = false, bEval = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless") == 0) bHeadless = true;
        if (std::strcmp(argv[i], "--eval") == 0) bEval = true;
    }
    if (bHeadless || bEval) {
        QCoreApplication app(argc, argv);
        QTextStream out(stdout);
        const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(QCoreApplication::arguments());
        if (!opt.bValid) { out << "usage error: " << opt.strError << "\n"; out.flush(); return 1; }
        if (bEval) {
            // 20260907 ZJH 评测与无头一样不起界面；插件目录取自 --root（缺省 exe 目录），HALCON 自检与 GUI 路径一致
            quartz::foundation::Paths::setRoot(opt.strRoot);
            QString strErr;
            if (!quartz::vision::HalconEngine::init(&strErr)) { out << "halcon init failed: " << strErr << "\n"; out.flush(); return 2; }
            const int nCode = quartz::app::eval::EvalRunner::runFile(opt.strEvalConfig, out);
            out.flush();
            return nCode;
        }
        return quartz::app::HeadlessRunner::run({opt.nFrames, opt.dFps, opt.nWidth, opt.nHeight, opt.strRoot, opt.strSolution, opt.nSoakMinutes}, out);
    }
```

`HalconEngine::init` 的头文件与命名空间按 `main.cpp:136` 现有调用抄。

- [ ] **Step 5: CMake、跑、提交**

`src/10应用/CMakeLists.txt` 加四个文件；`src/tests/CMakeLists.txt` 加 `TestEvalRunner.cpp`、`${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalEngine.cpp`、`EvalRunner.cpp`。

Run: `-SourceFilter "*TestEvalRunner*"` → `RESULT total=1 passed=1 failed=0`；`cmake --build --preset debug --target quartz` → 0 错误；命令行冒烟：把测试里那份配置写成 `.tmp_test/e2e.json`（`imageRoot` 指向 `.tmp_test/imgs`），跑 `build\Debug\quartz.exe --eval .tmp_test\e2e.json` → 退出码 0、stdout 有汇总表；结束删 `.tmp_test/`。

```bash
git add src/10应用/评测/EvalEngine.h src/10应用/评测/EvalEngine.cpp src/10应用/评测/EvalRunner.h src/10应用/评测/EvalRunner.cpp src/10应用/CMakeLists.txt src/10应用/CommandLine.h src/10应用/CommandLine.cpp src/10应用/main.cpp src/tests/CMakeLists.txt src/tests/TestEvalRunner.cpp DEVLOG.md
git diff --staged --stat
git commit -m "feat(app): SM Task 11 评测引擎（经典内联/通用真插件）、主循环与 quartz --eval"
```

---

### Task 12: HALCON 图集配置、基线 vs 通用报告、验收记录与文档

**Files:**
- Create: `evals/shapematch/halcon_sets.json`
- Modify: `.gitignore`（加 `/eval_out/`）
- Create: `docs/验收记录-SM.md`
- Modify: `README.md`（形状匹配节：参数三层、资产文件、掩模/负区域/检视操作、`--eval` 用法）、`HANDOFF.md`

**Interfaces:**
- Consumes: Task 11 的 `quartz.exe --eval`。

- [ ] **Step 1: 求 ROI（脚本里没有的四个图集）**

`.tmp_test/find_roi.cpp` 不需要——用 `quartz_tests` 已有的 HALCON 环境更省事：写一个临时 doctest 文件 `.tmp_test/RoiProbe.cpp`？不行，测试列表是显式的。改用 HDevelop（本机装了 HALCON 26.05）：打开 `E:\DevelopmentTools\halcon\MvTec26\HALCON-26.05-Progress\examples\images\<set>\<第一张>`，按下面规则求矩形并抄进配置，规则与数值都记进 `docs/验收记录-SM.md` §评测配置：

| 图集 | 参考图 | ROI 规则 |
|---|---|---|
| pen | `pen/pen-01.png` | `threshold(0,100)` → `connection` → `select_shape('area','and',3000,1e9)` 最大连通域 → `smallest_rectangle1` 外扩 5 px |
| smd | `smd/smd_capacitors_01.png` | `threshold(0,110)` → `connection` → 面积最大的一个电容 → `smallest_rectangle1` 外扩 5 px |
| crosses | `crosses/crosses_01.png` | 目视选一个完整十字，`draw_rectangle1` 取整 |
| brake_disk | `brake_disk/brake_disk_part_01.png` | `binary_threshold` → 孔（面积 5000–10000）任取一个 → `smallest_rectangle1` 外扩 8 px（同 `create_shape_model_xld.hdev:33-38`） |

脚本里已有的直接用：board `[450,470,580,755]`（先核对 `board-01.png` 646×492 是否容得下，列 755 > 646 时改用该图右侧对齐的等宽矩形并记录）、metal-parts `[165,265,320,485]`、printer_chip `[310,390,670,920]`、rings_and_nuts `[60,60,200,200]`、bga_gap 圆 `(753.869,551.624,r28.4027)` 的外接矩形 `[725,523,782,580]`。

- [ ] **Step 2: 写配置**

`evals/shapematch/halcon_sets.json`（`imageRoot` 用绝对路径，本机 HALCON 装在 `E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress/examples/images`；`outputDir` 相对配置目录 → `eval_out/sm`）：

```json
{
  "imageRoot": "E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress/examples/images",
  "outputDir": "../../eval_out/sm",
  "engines": ["classic", "generic"],
  "cases": [
    { "name": "board", "ref": "board/board-01.png", "modelRoi": [450, 470, 580, 645], "params": {"minScore": 0.6},
      "natural": ["board/board-*.png"], "negatives": ["pen/pen-0*.png"],
      "synthetic": {"count": 60, "seed": 1, "rotDeg": [-180, 180], "shiftPx": [-60, 60], "occlusion": [0, 0.25], "brightness": [-40, 40], "noiseSigma": [0, 8]} },
    { "name": "metal-parts", "ref": "metal-parts/metal-parts-01.png", "modelRoi": [165, 265, 320, 485], "params": {"minScore": 0.45, "maxDeformation": 4},
      "natural": ["metal-parts/metal-parts-*.png"], "negatives": ["board/board-0*.png"],
      "synthetic": {"count": 60, "seed": 2, "rotDeg": [-180, 180], "shiftPx": [-60, 60], "occlusion": [0, 0.3], "noiseSigma": [0, 10]} },
    { "name": "printer_chip", "ref": "printer_chip/printer_chip_01.png", "modelRoi": [310, 390, 670, 920],
      "params": {"minScore": 0.7, "scaleMode": "aniso", "scaleRowMin": 0.9, "scaleRowMax": 1.1, "scaleColMin": 0.9, "scaleColMax": 1.1},
      "natural": ["printer_chip/printer_chip_*.png"],
      "synthetic": {"count": 40, "seed": 3, "rotDeg": [-180, 180], "scale": [0.92, 1.08], "shiftPx": [-80, 80]} },
    { "name": "rings_and_nuts", "ref": "rings_and_nuts.png", "modelRoi": [60, 60, 200, 200], "params": {"minScore": 0.5, "angleStart": -22.0, "angleExtent": 68.0},
      "natural": ["rings_and_nuts.png"],
      "synthetic": {"count": 60, "seed": 4, "rotDeg": [-20, 45], "shiftPx": [-40, 40], "brightness": [-150, 0], "noiseSigma": [0, 60]} },
    { "name": "bga_gap", "ref": "bga_gap/bga_gap_01.png", "modelRoi": [725, 523, 782, 580],
      "params": {"minScore": 0.83, "angleStart": 0.0, "angleExtent": 0.0, "scaleMode": "aniso", "scaleRowMin": 0.95, "scaleRowMax": 1.05, "scaleColMin": 0.95, "scaleColMax": 1.05, "numMatches": 20, "maxOverlap": 0.0, "maxClutter": 0.09},
      "clutterCircles": [[700.655, 548.666, 21.6273], [810.655, 550.611, 21.6273]],
      "natural": ["bga_gap/bga_gap_*.png"] },
    { "name": "pen", "ref": "pen/pen-01.png", "modelRoi": [0, 0, 0, 0], "params": {"minScore": 0.6, "scaleMode": "iso", "isoScaleMin": 0.8, "isoScaleMax": 1.2},
      "natural": ["pen/pen-*.png"], "negatives": ["board/board-0*.png"],
      "synthetic": {"count": 60, "seed": 5, "rotDeg": [-180, 180], "scale": [0.85, 1.15], "shiftPx": [-40, 40]} },
    { "name": "smd", "ref": "smd/smd_capacitors_01.png", "modelRoi": [0, 0, 0, 0],
      "params": {"minScore": 0.7, "angleStart": -10.0, "angleExtent": 20.0, "scaleMode": "aniso", "scaleRowMin": 0.9, "scaleRowMax": 1.7, "scaleColMin": 0.9, "scaleColMax": 1.1, "numMatches": 10},
      "natural": ["smd/smd_capacitors_*.png"] },
    { "name": "crosses", "ref": "crosses/crosses_01.png", "modelRoi": [0, 0, 0, 0],
      "params": {"minScore": 0.4, "angleStart": -50.0, "angleExtent": 100.0, "scaleMode": "iso", "isoScaleMin": 0.75, "isoScaleMax": 1.25, "minContrast": 5, "numMatches": 5, "maxOverlap": 0.0, "greediness": 0.0, "polarity": "ignore_local_polarity"},
      "natural": ["crosses/crosses_*.png"] },
    { "name": "brake_disk", "ref": "brake_disk/brake_disk_part_01.png", "modelRoi": [0, 0, 0, 0], "params": {"minScore": 0.7, "angleStart": 0.0, "angleExtent": 90.0, "polarity": "ignore_local_polarity"},
      "natural": ["brake_disk/brake_disk_part_*.png"] }
  ]
}
```

`[0, 0, 0, 0]` 的四个 ROI 由 Step 1 的数值替换后才算写完；配置提交前用 `quartz.exe --eval` 跑通。`gates` 先不写（裁定由用户在看到基线后做，spec §7.3）。

- [ ] **Step 3: 跑 + 写验收记录**

Run: `build\Debug\quartz.exe --eval evals\shapematch\halcon_sets.json`，退出码 0 或 2（2 = 「不劣于经典」未过，把哪几条写进记录，**不改参数凑绿**）。把 `eval_out/sm/summary.md` 整表转录进 `docs/验收记录-SM.md` §5，并对每个 case 写一句解读（经典 vs 通用差在哪、可能原因）。

`docs/验收记录-SM.md` 结构（对齐 `docs/验收记录-T1.md`）：
§1 范围与路线（A + M1 + E1）；§2 任务与提交表（Task 1–12 的 SHA、评审结论）；§3 裁定表（计划期 R1–R10 + 执行期新增）；§4 Task 1 spike 结果（四条断言的实测）；§5 评测结果（summary 表 + 解读 + 建议门槛，标「待用户裁定」）；§6 人工验收清单（下列 14 条，勾选状态由用户填）；§7 遗留与后续。

人工验收清单：
1. 旧方案（升级前保存的 `recipes/*.json`）加载不报错，形状匹配节点参数树多出「缩放」组与专家层新键，缺省值如 spec §4
2. 旧 `.shm` 节点首次运行自动重训出 `.gshm`，无参考图时 ConfigError 文案含「旧版」
3. 「训练」后 `assets/<工位>/<节点>.ref.contours.hobj` 与 `.ref.model.json` 出现
4. 「编辑掩模」：底图切到参考图、编辑条出现、冻结键与工位下拉禁用
5. 画矩形→「加入」→ 累计区域半透明显示；再画圆「加入」→ 两块并集
6. 「撤销」去掉最后一笔，「清空」全空
7. 「完成」：`assets/<工位>/<节点>.mask.hobj` 出现、参数树 `maskFile` 更新、`trainRequest` +1、画布节点颜色随重训变化
8. 再次「编辑掩模」载入现有区域可继续追加
9. 「取消」不改文件不改参数
10. 「编辑负区域」同 4–9，颜色不同；与轮廓相交时训练失败弹框含「相交」
11. 多边形：选顶点数 6 →「新图形」出六边形，可拖顶点
12. 「检视」：轮廓/训练域/掩模/负区域/原点十字叠显，信息条回显对比度与训练时间，「关闭」回到实况
13. `numMatches=3` 时运行画面叠加三组轮廓，检查项多一行「个数」（countMin>0）
14. `timeoutMs=1` 在大图上状态为 Ok、结果「未找到」文案含「超时」，不是故障色

- [ ] **Step 4: README、.gitignore、HANDOFF、DEVLOG、提交**

README 形状匹配节补：参数三层表（从 spec §4 精简）、资产文件表（C3）、三个按钮的操作步骤、`--eval` 一段（配置骨架 + 退出码）。`.gitignore` 加 `/eval_out/`。`HANDOFF.md` 里程碑：SM 全部结项、验收记录位置、待用户裁定的门槛。

```bash
git add evals/shapematch/halcon_sets.json .gitignore docs/验收记录-SM.md README.md HANDOFF.md DEVLOG.md
git diff --staged --stat
git commit -m "docs(tools): SM Task 12 HALCON 图集评测配置、基线 vs 通用报告、验收记录与文档"
```

---

## 自查记录（写计划时做过的三项核对）

1. **spec 覆盖**：§3 架构 → Task 3/6/8；§3.2 V1/V3/V6 → Task 1，V2/V5 → 裁定 R3/R5，V4 → R6；§4 参数 → Task 2；§5.1 资产 → Task 3（C3）；§5.2–5.4 → Task 3；§5.5 输出 → Task 3/5；§5.6 错误分级 → Task 3/4/5 用例；§6.1–6.2 → Task 6/7/8；§6.4 检视 → Task 9；§7 评测 → Task 10/11/12；§8 测试 → 每任务；§9 分阶段 → P1/P2/P3；§10 兼容 → Task 3 旧版用例 + Task 12 清单 1–2；§11 风险 → R1/R6 与 Task 3 的 V1 兜底。
2. **占位扫描**：唯一允许的占位是 Task 8 里 `beginInspect/endInspect` 的空实现（Task 9 紧接着填），已在文中点名。
3. **类型一致**：`ShapeMatchParams` 访问器名在 Task 2 定义、Task 3/11 使用；`RegionEditSession` 接口在 Task 8 定义、Task 9 使用 `fillColor/Kind`；`PreviewStrip::RegionBarMode` 在 Task 7 定义、Task 8/9 使用；`EvalCase/EvalSummary/EvalGates` 在 Task 10 定义、Task 11 使用；`contoursToOverlay/originCross` 在 C2 定义、Task 3 与 Task 9（复制到 FlowEditController.cpp）使用。
