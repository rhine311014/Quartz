# M6c 轮廓缺陷 / 差分比对 + 斑点与浓淡扩展 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 给 Quartz 补上「看外观」的两个检测节点（轮廓缺陷 / 差分比对），并把 A-21 的缺口、面积占比与浓淡直方图并进既有的斑点与浓淡节点。

**Architecture:** 两个新算子插件，各自独立的 `src/06检测工具/NN名字/` 目录，按既有 `ITool` 插件骨架实现。A-21（污点）**不另起节点**——斑点已有动态阈值与方差阈值两档局部方法，只补它没有的「分段均值差」档；详见规格 §0 修订记录。两处既有节点（斑点、浓淡）做加法式扩展，既有输出、既有判定、既有分割档一个都不动。

**Tech Stack:** C++17 / MSVC、Qt 6.10.1（仅 QtCore）、HALCON 26.05 Progress XL（`halconcppxl.lib`）、doctest、CMake preset `vs2026`。

**Spec:** `docs/superpowers/specs/2026-09-13-quartz-m6c-defect-stain-compare-design.md`

## Global Constraints

以下为全仓库既有纪律，**每个任务都隐含包含**，不再逐任务重复：

- 注释一律简体中文，以 `20260913 ZJH ` 开头；行尾注释与代码之间至少两个空格；多行注释块用 `//` 不用 `/* */`。
- 命名：camelCase；成员 `m_`、全局 `g_`、静态 `s_`；类型前缀 `n`(int) `d`(double) `b`(bool) `str`(QString) `p`(指针) `vec`/`lst`(容器) `ho`(HImage/HRegion/HXLDCont) `ht`(HTuple)。
- 算子只许链 `quartz_abi` / `quartz_foundation` / `Qt6::Core` / HALCON。**不许**链 `quartz_vision`、`Qt6::Widgets`。
- 所有 HALCON 调用包在 `try/catch (HalconCpp::HException& e)` 里，转 `ToolStatus::Failed` 并把 `e.ErrorMessage().Text()` 写进 `ctx.strError`。
- **在场性**：`run()` 开头把本算子的**全部**输出字段预写成「没量到」的样子（标量 NaN、列表空、`ok=false`），再让分支覆盖。
- **哨兵纪律**：`ParamSpec::varDefault` 取 ∓1e9 时，`varMin` / `varMax` **必须原样等于该哨兵值**，不得写成看似合理的较小上下界（两级 `validate()` 会静默钳掉）。
- **跨键校验一律在写成员之前完成**——拒绝 = 一个字都没改。
- ROI 过基准系一律走 `ToolHelpers.h` 的 `placeShapeRoi()` / `roiRegion()`（像素口径）；ROI 中心被推出图外判**业务 NG**（状态仍 `Ok`），不让 HALCON 抛异常。
- 判定只由本算子产出 `CheckItem`，最终 OK/NG 汇总由 `Judge` 节点负责。
- 一次性验证文件建在**本会话独占**的 scratchpad 目录，**绝不**用 `.tmp_test/`（全项目共享，已被误删过一次）。
- 提交用 `git commit -- <具体路径>`，不用 `-A` / `.`。
- 每完成一个任务后更新 `DEVLOG.md`；四段全部完成后更新 `HANDOFF.md` 与 `src/06检测工具/README.md`。
- **闸门在干净检出的 HEAD 上验证**：全量测试零失败、编译零警告、无头 `pass=20 result=ok`、GUI 12 s 冒烟 `ExitCode=0` 且零 `[ERROR]`。

**本工作树的固定命令：**

```bash
cd "E:/DevelopmentTools/Quartz/.claude/worktrees/m6c-defect-stain-compare"
cmake --build build --config Debug                          # 构建
./build/Debug/quartz_tests.exe -sf="*TestBlob.cpp"          # 按源文件名跑（-tc 拿中文用例名匹配不到）
./build/Debug/quartz_tests.exe                              # 全量
./build/Debug/quartz.exe --headless --frames 20 --fps 100   # 无头闸门
```

> **测试进程挂住时先 `tasklist | grep quartz_tests`**：Debug 版 Qt 容器越界断言在 Windows 上是**模态对话框**，进程会静默吊住十几分钟、看上去像死循环。凡是「先判长度再按下标取值」一律用 `REQUIRE` 不用 `CHECK`。

---

## 文件结构

| 文件 | 职责 |
|---|---|
| `src/06检测工具/10斑点/BlobParams.{h,cpp}`、`BlobTool.cpp` | 改。加「分段均值差」分割档、`areaRatio` 输出与判定、最大斑面积判定（A-21 + A-23） |
| `src/06检测工具/27轮廓缺陷/ContourDefectParams.{h,cpp}` | 新建。ROI、提边、拟合、并段、判定参数 |
| `src/06检测工具/27轮廓缺陷/ContourDefectTool.{h,cpp}` | 新建。提边 → 稳健拟合 → 有符号残差 → 并段 |
| `src/06检测工具/27轮廓缺陷/{Plugin.cpp,CMakeLists.txt}` | 新建 |
| `src/06检测工具/29差分比对/VariationCompareParams.{h,cpp}` | 新建。训练来源、阈值、对位、资产路径、判定 |
| `src/06检测工具/29差分比对/VariationCompareTool.{h,cpp}` | 新建。训练态机 + 资产 + 比对 + 自带收口 |
| `src/06检测工具/29差分比对/{Plugin.cpp,CMakeLists.txt}` | 新建 |
| `src/06检测工具/11浓淡检测/GrayParams.{h,cpp}`、`GrayTool.cpp` | 改。加 `histogram`（开关控制）与 `entropy`（A-24） |
| `src/06检测工具/CMakeLists.txt` | 改。两行 `add_subdirectory` |
| `src/09界面/主题/ToolCatalog.cpp` | 改。两条类型名登记 |
| `src/tests/TestBlob.cpp` | 改。分段均值差、面积占比、最大斑面积三组判据 |
| `src/tests/TestContourDefect.cpp` | 新建 |
| `src/tests/TestVariationCompare.cpp` | 新建 |
| `src/tests/TestGray.cpp` | 改。直方图与熵 |
| `src/tests/CMakeLists.txt` | 改。两个新用例文件 |

---

# 第一段 P1：斑点扩展（A-21 + A-23）

## Task 1：斑点加「分段均值差」分割档

**Files:**
- Modify: `src/06检测工具/10斑点/BlobParams.h`、`BlobParams.cpp`、`BlobTool.cpp`
- Test: `src/tests/TestBlob.cpp`

**Interfaces:**
- Consumes: `BlobTool.cpp` 里已有的 `segment()`（本文件 static，按 `segMode` 分派的那个函数）与 `roiImg`
- Produces: `segMode` 枚举多一档 `block`；参数 `blockRows` / `blockCols` / `blockOffset`

- [x] **Step 1：写失败的用例**

在 `src/tests/TestBlob.cpp` 末尾追加。**先读该文件顶部的辅助函数**——
`loadBlob(registry)`、`scalarAt0(table, "斑点.count")`、`rampScene()` 都已存在，逐字沿用，不要另起一套。

```cpp
// 20260913 ZJH M6c Task 1：分段均值差（A-21 并入斑点的第一样）。
// 用既有的 rampScene()：列向斜坡底（灰度=列号 0→199）上放三块「当地底色 +40」的 20×20 亮方。
// 三块的绝对灰度分别落在 70–89 / 140–159 / 200–219，任何固定灰度区间都不可能只框住这三块。
//
// 本档的判别力自证有两条，缺一不可：
//   · 三块全取到（说明它能检出「比邻域亮 40」的东西）；
//   · **斜坡两端不被误报**（说明它确实是与邻域比、不是与全局比）。
//     只有第一条的话，一个"与全局中位数比"的错误实现也能通过——那种实现会把斜坡两端
//     整片报成缺陷，而那正是这一档存在的理由所反对的
TEST_CASE("斑点: 分段均值差——三块全取到，且斜坡两端不误报") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), rampScene());
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("斑点");

    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
    ps.set("segMode", QStringLiteral("block"));
    ps.set("blockRows", 20);          // 200/20 = 每格 10 px，20×20 的方块正好覆盖 2×2 格
    ps.set("blockCols", 20);
    ps.set("blockOffset", 20.0);      // 亮方比邻域高 40，斜坡相邻格只差 10 ⇒ 20 分得开
    ps.set("polarity", QStringLiteral("light"));
    ps.set("openRadius", 0.0);
    ps.set("areaMin", 50.0);
    ps.set("areaMax", 1e9);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);

    INFO("分段均值差检出 " << scalarAt0(table, "斑点.count") << " 个（三块亮方，斜坡两端不该算）");
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(3.0));

    // **与邻域比、不与全局比**的判据：把亮方全部拿掉，只剩纯斜坡，必须一个都检不出。
    // "与全局中位数比"的实现会在这里把斜坡两端整片报出来
    HImage pureRamp;
    pureRamp.GenImageSurfaceFirstOrder("byte", 0.0, 1.0, 0.0, 0.0, 0.0, 200, 200);
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), pureRamp);
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    INFO("纯斜坡检出 " << scalarAt0(table, "斑点.count") << " 个（必须为 0——这一条照的是"与邻域比"）");
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(0.0));

    // 极性：把极性换成 dark，同一张带亮方的图应当一个都检不出
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), rampScene());
    ps.set("polarity", QStringLiteral("dark"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(0.0));

    // 参数校验：格子数至少 2×2（1×1 没有邻域可比）
    ps.set("polarity", QStringLiteral("light"));
    ps.set("blockRows", 1);
    QString e;
    CHECK_FALSE(pTool->applyParams(ps, &e));
    CHECK(e.contains(QStringLiteral("格子")));

    // JSON 往返
    ps.set("blockRows", 20);
    ps.set("blockOffset", 22.5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value(QStringLiteral("segMode")).toString() == QStringLiteral("block"));
    CHECK(o.value(QStringLiteral("blockOffset")).toDouble() == doctest::Approx(22.5));
}
```

- [x] **Step 2：跑一次确认失败**

Run: `cmake --build build --config Debug --target quartz_tests` 然后 `./build/Debug/quartz_tests.exe -sf="*TestBlob.cpp"`
Expected: FAIL——`applyParams` 拒绝 `segMode=block`（枚举里没有这一档）

- [x] **Step 3：参数层加三个键**

`BlobParams.cpp` 里 `segMode` 那条的枚举加第五档：

```cpp
        sm.lstEnumText = {QStringLiteral("固定阈值"), QStringLiteral("自动阈值"), QStringLiteral("动态阈值"),
                          QStringLiteral("方差阈值"), QStringLiteral("分段均值差")};
        sm.lstEnumValue = {QStringLiteral("fixed"), QStringLiteral("auto"), QStringLiteral("dyn"),
                           QStringLiteral("var"), QStringLiteral("block")};
```

三个新参数，都挂 `strDependKey="segMode"` / `lstShowWhen={"block"}`：

```cpp
        // 20260913 ZJH M6c / A-21：分段均值差。把 ROI 外接框切成格子，每格均值与**它 8 邻域格子的
        // 中位数**比，超差的格子整块标成缺陷。
        // 与邻域比（不与全体比）是这一档抗渐变的关键：线性渐变在格子尺度上局部对称，
        // 邻域中位数≈本格值、差值≈0；若与全体中位数比，一条 0→199 的斜坡两端会被整片报成缺陷。
        // 取中位数不取均值：一两个脏格子会把均值拉走，中位数不会
        abi::ParamSpec br = spec("blockRows", "格子行数", T::Field, "分割", P::Int, 16);
        br.varMin = 2; br.varMax = 256;
        br.strDependKey = QStringLiteral("segMode"); br.lstShowWhen = {QStringLiteral("block")};
        br.strTip = QStringLiteral("格子越细定位越准、越容易被噪声带偏；格子必须比待检缺陷大，"
                                   "否则缺陷会占满整个邻域、与邻域的差就没了");
        v.push_back(br);
        abi::ParamSpec bc = spec("blockCols", "格子列数", T::Field, "分割", P::Int, 16);
        bc.varMin = 2; bc.varMax = 256;
        bc.strDependKey = QStringLiteral("segMode"); bc.lstShowWhen = {QStringLiteral("block")};
        v.push_back(bc);
        abi::ParamSpec bo = spec("blockOffset", "格子灰度差", T::Field, "分割", P::Double, 15.0);
        bo.varMin = 1.0; bo.varMax = 255.0;
        bo.strDependKey = QStringLiteral("segMode"); bo.lstShowWhen = {QStringLiteral("block")};
        bo.strTip = QStringLiteral("本格均值与邻域中位数相差超过它就算缺陷。下限由照明渐变定——"
                                   "相邻格子之间本来就有的灰度差，要比它小");
        v.push_back(bo);
```

`fromSet()` 的跨键校验（**写成员之前**）：

```cpp
    // 20260913 ZJH 格子数至少 2×2：1×1 没有邻域可比，这一档就退化成"与自己比"、恒不报缺陷。
    // ParamSpec 的 varMin 已经卡了 2，但配方是从 JSON 读进来的、绕得过界面，这里再拦一道
    if (c.value(QStringLiteral("segMode")).toString() == QStringLiteral("block")) {
        const int nBr = c.value(QStringLiteral("blockRows")).toInt();
        const int nBc = c.value(QStringLiteral("blockCols")).toInt();
        if (nBr < 2 || nBc < 2) {
            if (pErr) *pErr = QStringLiteral("格子数至少 2×2（当前 %1×%2）：1×1 没有邻域可比，恒不报缺陷")
                                  .arg(nBr).arg(nBc);
            return false;
        }
    }
```

`BlobParams.h` 加三个成员与三个 getter（`int blockRows() const` / `int blockCols() const` /
`double blockOffset() const`），`toJson` / `fromSet` 里各补一行。

- [x] **Step 4：算子加一条分割分支**

`BlobTool.cpp` 里那个按 `segMode` 分派的 `segment()` 函数（当前在文件顶部的匿名命名空间里，
`strMode == "auto"` / `"dyn"` / `"var"` 三个分支加一个 `fixed` 兜底），加第五个分支：

```cpp
    if (strMode == QStringLiteral("block")) return blockMeanSegment(roiImg, roiReg, params);
```

`blockMeanSegment()` 写在同一个匿名命名空间里：

```cpp
// 20260913 ZJH M6c / A-21：分段均值差。每格均值与**它 8 邻域格子的中位数**比。
// 与邻域比而不是与全体比，是这一档抗照明渐变的全部关键（规格 §4.1 修订二记了为什么）：
// 线性渐变在格子尺度上局部对称，邻域中位数≈本格值、差值≈0；与全体中位数比的话，
// 一条 0→199 的斜坡两端会被整片报成缺陷，正好毁掉这一档存在的理由。
// 取中位数不取均值：一两个脏格子会把均值拉走，中位数不会。
// 图边的格子邻居不足八个，按**实有的邻居**算（不补零、不镜像——补出来的邻居是假数据）
static HalconCpp::HRegion blockMeanSegment(const HalconCpp::HImage& roiImg,
                                           const HalconCpp::HRegion& roiReg,
                                           const BlobParams& params) {
    HalconCpp::HTuple htR1, htC1, htR2, htC2;
    roiReg.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
    const double dTop = htR1[0].D(), dLeft = htC1[0].D();
    const double dH = htR2[0].D() - dTop + 1.0, dW = htC2[0].D() - dLeft + 1.0;
    const int nR = params.blockRows(), nC = params.blockCols();
    // 逐格算均值；格子与 ROI 没有交集时记 NaN（ROI 是圆或旋转矩形时四角的格子会落空）
    std::vector<double> vecMean(static_cast<std::size_t>(nR) * nC, std::numeric_limits<double>::quiet_NaN());
    std::vector<HalconCpp::HRegion> vecCell(static_cast<std::size_t>(nR) * nC);
    for (int i = 0; i < nR; ++i) {
        for (int j = 0; j < nC; ++j) {
            HalconCpp::HRegion cell;
            cell.GenRectangle1(dTop + dH * i / nR, dLeft + dW * j / nC,
                               dTop + dH * (i + 1) / nR - 1.0, dLeft + dW * (j + 1) / nC - 1.0);
            const HalconCpp::HRegion inter = cell.Intersection(roiReg);
            HalconCpp::HTuple htArea, htRow, htCol;
            htArea = inter.AreaCenter(&htRow, &htCol);
            if (htArea.Length() == 0 || htArea[0].D() <= 0.0) continue;
            HalconCpp::HTuple htDev;
            vecCell[static_cast<std::size_t>(i) * nC + j] = inter;
            vecMean[static_cast<std::size_t>(i) * nC + j] = inter.Intensity(roiImg, &htDev).D();
        }
    }
    const double dOff = params.blockOffset();
    const QString strPol = params.polarity();
    HalconCpp::HRegion out;
    bool bAny = false;
    for (int i = 0; i < nR; ++i) {
        for (int j = 0; j < nC; ++j) {
            const std::size_t k = static_cast<std::size_t>(i) * nC + j;
            if (std::isnan(vecMean[k])) continue;
            std::vector<double> vecNb;
            for (int di = -1; di <= 1; ++di) {
                for (int dj = -1; dj <= 1; ++dj) {
                    if (di == 0 && dj == 0) continue;
                    const int ni = i + di, nj = j + dj;
                    if (ni < 0 || ni >= nR || nj < 0 || nj >= nC) continue;
                    const double d = vecMean[static_cast<std::size_t>(ni) * nC + nj];
                    if (!std::isnan(d)) vecNb.push_back(d);
                }
            }
            if (vecNb.empty()) continue;   // 孤立格子没有参照，不判
            std::nth_element(vecNb.begin(), vecNb.begin() + vecNb.size() / 2, vecNb.end());
            const double dMedian = vecNb[vecNb.size() / 2];
            const double d = vecMean[k] - dMedian;
            const bool bHit = strPol == QStringLiteral("light") ? (d >  dOff)
                            : strPol == QStringLiteral("dark")  ? (d < -dOff)
                                                                : (std::abs(d) > dOff);
            if (!bHit) continue;
            out = bAny ? out.Union2(vecCell[k]) : vecCell[k];
            bAny = true;
        }
    }
    return bAny ? out : HalconCpp::HRegion();
}
```

`BlobTool.cpp` 顶部补 `#include <algorithm>`、`#include <vector>`、`#include <cmath>`（若尚未包含）。

> `polarity` 的取值在斑点里已是 `light` / `dark` / `not_equal`（`dyn_threshold` 用的那三个），
> 这里直接沿用，不另起一套。

- [x] **Step 5：把 `maskSize` 那条反直觉的提示补上（规格 §4.2）**

这是既有参数的**提示补完**，不改行为。`maskSize` 当前被动态阈值与方差阈值共用，
现在再加上分段均值差之外的两档，它决定「多大的东西才算缺陷」这件事必须写在提示里：

```cpp
        ms.strTip = QStringLiteral("动态阈值/方差阈值的邻域边长。**它决定「多大的东西才算缺陷」**：
"
                                   "参考图是被检图自身的模糊版，比掩模还大的污点会连同背景一起被模糊进参考图，"
                                   "两者一减等于零、缺陷**彻底消失**——现场表现是「明明有一大块脏，软件说没有」，"
                                   "而且越大的脏越查不出来。经验规则：取「最大待检缺陷尺寸」的 2–3 倍");
```

用例里对应的判据（同一个 40 px 的斑，掩模 81 检得出、掩模 21 检不出）写在 Step 1 的
`TestBlob.cpp` 追加块之后——**若既有用例已经覆盖了动态阈值的掩模行为就不必重复**，
先 `grep -n "maskSize" src/tests/TestBlob.cpp` 确认；没覆盖就补一条。

- [x] **Step 6：跑用例确认通过**

Run: `./build/Debug/quartz_tests.exe -sf="*TestBlob.cpp"`
Expected: 全部通过。
若「纯斜坡检出 0 个」这条不过，说明邻域那一步写成了全局——**不要**靠调大 `blockOffset` 蒙混过去，
那条判据正是这一档的价值所在。

- [x] **Step 7：提交 + DEVLOG**

```bash
git commit -- src/06检测工具/10斑点 src/tests/TestBlob.cpp DEVLOG.md
```

提交信息写明：A-21 并入斑点而非另起节点的理由（斑点已有 dyn/var 两档），
以及「与邻域比不与全体比」这条判据。

---

## Task 2：斑点加面积占比与最大斑面积判定

**Files:**
- Modify: `src/06检测工具/10斑点/BlobParams.h`、`BlobParams.cpp`、`BlobTool.cpp`
- Test: `src/tests/TestBlob.cpp`

**Interfaces:**
- Consumes: `BlobTool::run()` 里已有的 `reg`（`roiRegion(p)` 的结果）、`blobs`、`htArea`
- Produces: 输出字段 `areaRatio`；参数 `areaRatioMin` / `areaRatioMax` / `areaMaxLimit`；
  检查项从两条变四条（个数 / 总面积 / 最大斑面积 / 面积占比）

- [x] **Step 1：写失败的用例 + 改既有断言**

既有用例 `TestBlob.cpp:119` 的 `REQUIRE(items.size() == 2)` 改成 4，并补两行名字断言
（改的时候在行尾注释写明为什么多两行）：

```cpp
    // 20260913 ZJH M6c Task 2：检查项从两条变四条——加了「最大斑面积」与「面积占比」。
    // 检查项的行数与顺序在配方之间要稳定，所以新的两条**插在既有两条之后**，不插在中间
    REQUIRE(items.size() == 4);
    CHECK(items[0].strName == "个数");
    CHECK(items[1].strName == "总面积");
    CHECK(items[2].strName == "最大斑面积");
    CHECK(items[3].strName == "面积占比");
```

末尾追加新用例：

```cpp
// 20260913 ZJH M6c Task 2：面积占比与最大斑面积（A-23，并入 A-21 一起做）。
// 判据用精确可算的组合：ROI 100×100 = 10000 px，图里一块 40×40 = 1600 px 的亮方 ⇒ 占比 0.16。
// 两条新判定各自的意义：
//   · 面积占比 → 「有无判定」最直接的形态：占比低于下限即"没装上"；
//   · 最大斑面积 → 「有没有哪一个特别大」。它与总面积是两回事：
//     一百个小点和一个大坑的总面积可以相同，严重程度天差地别
TEST_CASE("斑点: 面积占比与最大斑面积——两条新判定各管一件事") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    QString strErr;
    // 暗底 30，ROI 取 (50,50)-(149,149)，里面放一块 (80,80)-(119,119) 的亮方（40×40 = 1600 px）
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion sq; sq.GenRectangle1(80.0, 80.0, 119.0, 119.0);
    img = img.PaintRegion(sq, 220.0, "fill");
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("斑点");

    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 50.0}, {"c1", 50.0}, {"r2", 149.0}, {"c2", 149.0}});
    ps.set("segMode", QStringLiteral("fixed"));
    ps.set("grayMin", 128.0); ps.set("grayMax", 255.0);
    ps.set("openRadius", 0.0); ps.set("closeRadius", 0.0);
    ps.set("areaMin", 100.0); ps.set("areaMax", 1e9);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);

    // ROI 面积 100×100 = 10000，斑 1600 ⇒ 占比 0.16
    INFO("占比 " << scalarAt0(table, "斑点.areaRatio") << "（真值 0.16）");
    CHECK(scalarAt0(table, "斑点.areaRatio") == doctest::Approx(0.16).epsilon(0.01));
    CHECK(scalarAt0(table, "斑点.areaMax") == doctest::Approx(1600.0).epsilon(0.01));

    // 「有无判定」：占比下限 0.2 ⇒ 判 NG（"没装上"）；下限 0.1 ⇒ 判 OK
    ps.set("areaRatioMin", 0.2);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar(QStringLiteral("斑点.ok"))[0].toBool());
    ps.set("areaRatioMin", 0.1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar(QStringLiteral("斑点.ok"))[0].toBool());

    // 最大斑面积与总面积是两回事：把一块 1600 换成四块各 400，
    // 总面积同为 1600、占比同为 0.16，但最大斑面积从 1600 掉到 400。
    // 「最大斑面积上限 1000」在前者判 NG、在后者判 OK——这一条证明它不是总面积的马甲
    ps.set("areaMaxLimit", 1000.0);
    ps.set("areaRatioMin", -1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar(QStringLiteral("斑点.ok"))[0].toBool());

    HImage img4; img4.GenImageConst("byte", 200, 200); img4 = img4.ScaleImage(0.0, 30.0);
    HRegion q1; q1.GenRectangle1(60.0, 60.0, 79.0, 79.0);      // 20×20 = 400
    HRegion q2; q2.GenRectangle1(60.0, 110.0, 79.0, 129.0);
    HRegion q3; q3.GenRectangle1(110.0, 60.0, 129.0, 79.0);
    HRegion q4; q4.GenRectangle1(110.0, 110.0, 129.0, 129.0);
    img4 = img4.PaintRegion(q1.Union2(q2).Union2(q3).Union2(q4), 220.0, "fill");
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img4);
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    INFO("四小块：总面积 " << scalarAt0(table, "斑点.areaSum")
         << "，最大斑 " << scalarAt0(table, "斑点.areaMax"));
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(1600.0).epsilon(0.01));
    CHECK(scalarAt0(table, "斑点.areaMax") == doctest::Approx(400.0).epsilon(0.01));
    CHECK(table.scalar(QStringLiteral("斑点.ok"))[0].toBool());

    // 一个斑都没有时：areaSum 与 areaRatio 是 0（有意义的读数），areaMax 是 NaN（没有"最大的那一个"）
    HImage blank; blank.GenImageConst("byte", 200, 200); blank = blank.ScaleImage(0.0, 30.0);
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), blank);
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(0.0));
    CHECK(scalarAt0(table, "斑点.areaRatio") == doctest::Approx(0.0));
    CHECK(std::isnan(scalarAt0(table, "斑点.areaMax")));
}
```

- [x] **Step 2：跑一次确认失败**

Expected: FAIL——既有用例的 `items.size() == 4` 先红（当前是 2），新用例的 `areaRatio` 读不到

- [x] **Step 3：参数与输出字段**

`BlobParams` 加三个 Judge 参数（哨兵纪律：`varMin`/`varMax` 原样 ∓1e9）：

```cpp
        // 20260913 ZJH M6c / A-23：面积占比。「有无判定」最直接的形态——占比低于下限即"没装上"
        abi::ParamSpec rrmin = spec("areaRatioMin", "面积占比下限", T::Judge, "判定", P::Double, -1e9);
        rrmin.varMin = -1e9; rrmin.varMax = 1e9; rrmin.nDecimals = 4;
        rrmin.strTip = QStringLiteral("斑点总面积 ÷ ROI 面积。做「有无」判定时填它最直接");
        v.push_back(rrmin);
        abi::ParamSpec rrmax = spec("areaRatioMax", "面积占比上限", T::Judge, "判定", P::Double, 1e9);
        rrmax.varMin = -1e9; rrmax.varMax = 1e9; rrmax.nDecimals = 4; v.push_back(rrmax);
        // 20260913 ZJH M6c / A-21：最大斑面积**判定**。注意与「筛选」组里的 areaMax 不是一回事——
        // 那个是筛掉不要的斑，这个是判"有没有哪一个特别大"。一百个小点和一个大坑的总面积可以相同，
        // 严重程度天差地别，所以总面积那条判定替代不了它
        abi::ParamSpec aml = spec("areaMaxLimit", "最大斑面积上限", T::Judge, "判定", P::Double, 1e9);
        aml.varMin = -1e9; aml.varMax = 1e9; aml.strSuffix = QStringLiteral("px2");
        aml.strTip = QStringLiteral("与「筛选」组的面积上限不同：那个筛掉不要的斑，这个判"有没有哪一个特别大"");
        v.push_back(aml);
```

`BlobTool::outputFields()` 在 `usedThreshold` 之后、`ok` 之前插入：

```cpp
            field("areaRatio", "面积占比", QMetaType::Double),
```

（`areaMax` 输出已经存在，名字是 `areaMax`——**先读一遍 `outputFields()` 确认**，
若既有名字是别的，用例里的键名要跟着改，不要新增一个同义字段。）

- [x] **Step 4：算子**

在场性：`run()` 开头把 `areaRatio` 也预写成 NaN。

算完 `htArea` 之后：

```cpp
            // 20260913 ZJH M6c / A-23：面积占比 = 斑点总面积 ÷ **ROI 区域的真实面积**。
            // 不用参数里的标称尺寸——ROI 被基准缩放过、或被图幅裁掉一角时标称值是错的，占比会算大。
            // 一个斑都没有时占比是 0（有意义的读数）而不是 NaN；areaMax 才是 NaN（没有"最大的那一个"）
            HalconCpp::HTuple htRoiRow, htRoiCol;
            const HalconCpp::HTuple htRoiArea = reg.AreaCenter(&htRoiRow, &htRoiCol);
            const double dRoiArea = htRoiArea.Length() > 0 ? htRoiArea[0].D() : 0.0;
            dAreaRatio = dRoiArea > 0.0 ? dAreaSum / dRoiArea : dNaN;
```

判定：在既有两条检查项之后**追加**两条（顺序固定，不插在中间——检查项的行数与顺序
在配方之间要稳定，插在中间会让现场看板的行错位）：

```cpp
    // 最大斑面积：一个斑都没有时是 NaN，含义是"没有缺陷"而不是"量不出来"，挂了上限也判合格
    const bool bAreaMaxOk = std::isnan(dAreaMax) ? true
                          : abi::CheckItem::inRange(dAreaMax, -1e9, m_params.areaMaxLimit());
    const bool bRatioOk = abi::CheckItem::inRange(dAreaRatio, m_params.areaRatioMin(), m_params.areaRatioMax());
```

整体 `ok` = 既有两条 && 这两条。

- [x] **Step 5：跑用例 + 全量**

Run: `./build/Debug/quartz_tests.exe -sf="*TestBlob.cpp"` 再 `./build/Debug/quartz_tests.exe`
Expected: 全部通过。全量要跑——检查项条数变了，别的用例（无头流程、判定节点）可能也断言过。

- [x] **Step 6：提交 + DEVLOG**

---

# 第二段 P2：轮廓缺陷

---

## Task 3：轮廓缺陷（直线 + 圆）

**Files:**
- Create: `src/06检测工具/27轮廓缺陷/ContourDefectParams.{h,cpp}`、`ContourDefectTool.{h,cpp}`、`Plugin.cpp`、`CMakeLists.txt`
- Modify: `src/06检测工具/CMakeLists.txt`、`src/09界面/主题/ToolCatalog.cpp`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestContourDefect.cpp`

**Interfaces:**
- Consumes: `ToolHelpers.h`（`spec`/`field`/`placeShapeRoi`/`roiRegion`/`centerOutsideImage`）
- Produces: 类型名 `ContourDefect`，输出 `count` / `maxOutward` / `maxInward` / `maxLength` / `totalLength` / `row` / `col` / `fitResidual` + `ok` / `items` / `overlay`

- [x] **Step 1：写失败的用例**

创建 `src/tests/TestContourDefect.cpp`：

```cpp
// 20260913 ZJH M6c Task 3：轮廓缺陷（直线 + 圆）。三组用例：
//   ① **稳健拟合的判别力自证**——这是本节点成败的关键。同一个已知深度的缺口，
//      稳健拟合（tukey）量到真值，非稳健拟合（regression）被缺口拽偏、明显低报。
//      只测"量到了 3.0"说明不了拟合是稳健的：非稳健拟合在小缺口上也接近对，
//      必须把两者摆在一起比才照得出。
//   ② 毛刺与缺口分开报（有符号残差），完好边上个数为 0。
//   ③ 圆模式、跟随基准、参数校验与 JSON 往返。
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {
constexpr double kPi = 3.14159265358979323846;

std::unique_ptr<ITool> loadTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ContourDefect"));
}
HHomMat2D identity() { HHomMat2D m; m.HomMat2dIdentity(); return m; }

// 20260913 ZJH 一条水平的亮暗交界：行 ≥ 200 为亮（220），行 < 200 为暗（40），
// 所以亚像素边落在**行 199.5**。可选在列 [dNotchC1, dNotchC2] 处把边往下压 dDepth 行（缺口），
// 或往上凸 dDepth 行（毛刺）。缺口深度的真值精确等于 dDepth
HImage edgeWithNotch(double dDepth = 0.0, double dNotchC1 = 180.0, double dNotchC2 = 220.0,
                     bool bOutward = false) {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    HRegion bright; bright.GenRectangle1(200.0, 0.0, 399.0, 399.0);
    if (dDepth > 0.0) {
        HRegion patch;
        if (bOutward) {   // 毛刺：亮区往上多占 dDepth 行
            patch.GenRectangle1(200.0 - dDepth, dNotchC1, 199.0, dNotchC2);
            bright = bright.Union2(patch);
        } else {          // 缺口：亮区在这一段往下缩 dDepth 行
            patch.GenRectangle1(200.0, dNotchC1, 200.0 + dDepth - 1.0, dNotchC2);
            bright = bright.Difference(patch);
        }
    }
    return img.PaintRegion(bright, 220.0, "fill");
}
ToolStatus runTool(ITool* pTool, ResultTable& table, const HImage& img, const HHomMat2D& hoBase = identity()) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("缺陷");
    ctx.hoBase = hoBase;
    return pTool->run(ctx);
}
double res(const ResultTable& t, const char* szField) {
    return t.scalar(QStringLiteral("缺陷.") + QLatin1String(szField))[0].toDouble();
}
// 直线模式缺省参数：ROI 罩住整条边，容差 1.0 px
ParamSet lineParams() {
    ParamSet ps;
    ps.set("shape", QStringLiteral("line"));
    ps.set("roi", QVariantMap{{"row", 199.5}, {"col", 200.0}, {"phi", 0.0}, {"len1", 190.0}, {"len2", 20.0}});
    ps.set("edgeAlpha", 1.0);
    ps.set("edgeLow", 20.0);
    ps.set("edgeHigh", 40.0);
    ps.set("minContourLength", 10.0);
    ps.set("fitAlgorithm", QStringLiteral("tukey"));
    ps.set("tolerance", 1.0);
    ps.set("gapMax", 2);
    ps.set("minDefectLength", 3.0);
    return ps;
}
}   // namespace

// ============================================================================
// ① 稳健拟合的判别力自证
// ============================================================================
TEST_CASE("轮廓缺陷 ①: 稳健拟合量到真实缺口深度，非稳健拟合被缺口拽偏而低报") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "ContourDefect");
    CHECK(pTool->displayName() == "轮廓缺陷");
    QString strErr;
    ResultTable tab;

    // 缺口：列 180–220（占整条边的 1/9）往下 6 px。真值：缺口深度 6.0
    const HImage img = edgeWithNotch(6.0, 180.0, 220.0, false);

    ParamSet psRobust = lineParams();
    REQUIRE_MESSAGE(pTool->applyParams(psRobust, &strErr), strErr.toStdString());
    REQUIRE(runTool(pTool.get(), tab, img) == ToolStatus::Ok);
    const double dRobust = res(tab, "maxInward");
    INFO("稳健拟合量到缺口深度 " << dRobust << "（真值 6.0）");
    CHECK(dRobust == doctest::Approx(6.0).epsilon(0.05));
    CHECK(res(tab, "count") == doctest::Approx(1.0));
    CHECK(res(tab, "maxOutward") < 1.0);        // 没有毛刺

    // 同一张图，换成非稳健拟合：拟合线被缺口整体拽下去，量到的深度明显小于 6
    ParamSet psPlain = lineParams();
    psPlain.set("fitAlgorithm", QStringLiteral("regression"));
    REQUIRE(pTool->applyParams(psPlain, &strErr));
    REQUIRE(runTool(pTool.get(), tab, img) == ToolStatus::Ok);
    const double dPlain = res(tab, "maxInward");
    INFO("非稳健拟合量到 " << dPlain << "（被缺口拽偏，应明显小于 " << dRobust << "）");
    CHECK(dPlain < dRobust - 0.3);
}

// ============================================================================
// ② 毛刺与缺口分开报；完好边零缺陷
// ============================================================================
TEST_CASE("轮廓缺陷 ②: 毛刺进 maxOutward、缺口进 maxInward，完好边零缺陷") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;
    REQUIRE_MESSAGE(pTool->applyParams(lineParams(), &strErr), strErr.toStdString());

    // 毛刺 4 px：只进 maxOutward，maxInward 接近 0
    REQUIRE(runTool(pTool.get(), tab, edgeWithNotch(4.0, 180.0, 220.0, true)) == ToolStatus::Ok);
    INFO("毛刺：outward " << res(tab, "maxOutward") << "，inward " << res(tab, "maxInward"));
    CHECK(res(tab, "maxOutward") == doctest::Approx(4.0).epsilon(0.08));
    CHECK(res(tab, "maxInward") < 1.0);

    // 完好边：零缺陷。没有这一条，上面的读数可能只是把边缘噪声当成了缺陷
    REQUIRE(runTool(pTool.get(), tab, edgeWithNotch(0.0)) == ToolStatus::Ok);
    INFO("完好边检出 " << res(tab, "count") << " 个缺陷（必须为 0）");
    CHECK(res(tab, "count") == doctest::Approx(0.0));
    CHECK(tab.scalar("缺陷.ok")[0].toBool());
    // 拟合残差在完好边上应当只剩亚像素抖动
    CHECK(res(tab, "fitResidual") < 0.5);

    // 一个 40 px 宽的缺口是**一个**缺陷不是四十个
    REQUIRE(runTool(pTool.get(), tab, edgeWithNotch(5.0, 180.0, 220.0, false)) == ToolStatus::Ok);
    CHECK(res(tab, "count") == doctest::Approx(1.0));
    INFO("缺口弧长 " << res(tab, "maxLength") << "（真值约 41）");
    CHECK(res(tab, "maxLength") == doctest::Approx(41.0).epsilon(0.2));

    // 判定：缺口深度上限 3 ⇒ 5 px 的缺口判 NG，且只有那一条不合格
    ParamSet ps = lineParams();
    ps.set("inwardMax", 3.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, edgeWithNotch(5.0, 180.0, 220.0, false)) == ToolStatus::Ok);
    CHECK_FALSE(tab.scalar("缺陷.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(tab.scalar("缺陷.items"));
    REQUIRE(items.size() == 4);
    CHECK(items[0].strName == "毛刺高度");
    CHECK(items[1].strName == "缺口深度");
    CHECK(items[2].strName == "缺陷个数");
    CHECK(items[3].strName == "最长缺陷");
    CHECK(items[0].bOk);
    CHECK_FALSE(items[1].bOk);
}

// ============================================================================
// ③ 圆模式 / 基准 / 校验 / 往返
// ============================================================================
TEST_CASE("轮廓缺陷 ③: 圆模式 / 跟随基准 / 参数校验 / JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    SUBCASE("圆模式：亮圆盘边上啃掉一块，缺口深度可算") {
        // 半径 100 的亮圆盘，在角度 0 附近啃掉一个深 5 的缺口
        HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
        HRegion disc; disc.GenCircle(200.0, 200.0, 100.0);
        HRegion bite; bite.GenRectangle1(190.0, 295.0, 210.0, 320.0);   // 把 r=95..120 那一段啃掉
        img = img.PaintRegion(disc.Difference(bite), 220.0, "fill");

        ParamSet ps;
        ps.set("shape", QStringLiteral("circle"));
        ps.set("roi", QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 120.0}, {"len2", 120.0}});
        ps.set("edgeAlpha", 1.0); ps.set("edgeLow", 20.0); ps.set("edgeHigh", 40.0);
        ps.set("minContourLength", 20.0);
        ps.set("fitAlgorithm", QStringLiteral("atukey"));
        ps.set("tolerance", 1.5); ps.set("gapMax", 2); ps.set("minDefectLength", 3.0);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        REQUIRE(runTool(pTool.get(), tab, img) == ToolStatus::Ok);
        INFO("圆上缺口深度 " << res(tab, "maxInward") << "（真值 5），个数 " << res(tab, "count"));
        CHECK(res(tab, "count") >= 1.0);
        CHECK(res(tab, "maxInward") == doctest::Approx(5.0).epsilon(0.2));
    }

    SUBCASE("跟随基准平移：图与基准同挪，缺口深度不变；不接基准则 ROI 罩不住边") {
        REQUIRE(pTool->applyParams(lineParams(), &strErr));
        const HImage img = edgeWithNotch(6.0, 180.0, 220.0, false);
        REQUIRE(runTool(pTool.get(), tab, img) == ToolStatus::Ok);
        const double dRef = res(tab, "maxInward");
        HHomMat2D hoShift; hoShift.HomMat2dIdentity();
        hoShift = hoShift.HomMat2dTranslate(80.0, 0.0);
        const HImage imgMoved = img.AffineTransImage(hoShift, HString("nearest_neighbor"), HString("false"));
        REQUIRE(runTool(pTool.get(), tab, imgMoved, hoShift) == ToolStatus::Ok);
        CHECK(res(tab, "maxInward") == doctest::Approx(dRef).epsilon(0.1));
        // 分辨力自证：不接基准，ROI 还在行 199.5，那里已经是纯亮区，提不出边
        REQUIRE(runTool(pTool.get(), tab, imgMoved, identity()) == ToolStatus::Ok);
        INFO("不接基准：count=" << res(tab, "count") << "，maxInward=" << res(tab, "maxInward"));
        CHECK((res(tab, "count") == doctest::Approx(0.0) || std::isnan(res(tab, "maxInward"))));
    }

    SUBCASE("参数校验：拟合算法名按形状分表，跨用会被拒") {
        {   // 20260913 ZJH HALCON 偏差：稳健算法名三种形状各不相同——
            // 线 tukey/huber、圆 atukey/geotukey、椭圆 ftukey/geotukey。给圆填 tukey 会被 HALCON 拒
            ParamSet ps = lineParams();
            ps.set("shape", QStringLiteral("circle"));
            ps.set("fitAlgorithm", QStringLiteral("tukey"));
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("atukey")));
        }
        {   // 容差必须为正，否则每一点都超差、整条边报成一个缺陷
            ParamSet ps = lineParams(); ps.set("tolerance", 0.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("容差")));
        }
        {   // 提边的高阈值必须大于低阈值（canny 的滞后阈值）
            ParamSet ps = lineParams(); ps.set("edgeLow", 50.0); ps.set("edgeHigh", 30.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("阈值")));
        }
    }

    SUBCASE("上游缺图判 BadInput；JSON 往返不丢参数") {
        ParamSet ps = lineParams();
        ps.set("tolerance", 2.25);
        ps.set("inwardMax", 3.5);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable empty;
        RunContext rc; rc.pTable = &empty;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("缺陷");
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        QJsonObject o; pTool->save(o);
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("ContourDefect"));
        REQUIRE(pOther);
        pOther->load(o);
        QJsonObject o2; pOther->save(o2);
        CHECK(o == o2);
        CHECK(o.value(QStringLiteral("tolerance")).toDouble() == doctest::Approx(2.25));
    }
}
```

- [x] **Step 2：接进构建跑一次确认失败**

`src/tests/CMakeLists.txt` 加 `TestContourDefect.cpp`。
Run: 同 Task 2 Step 2 的形式
Expected: FAIL，`REQUIRE(pTool)` 为空

- [x] **Step 3：写参数层**

| 键 | 类型 | 档 | 缺省 | 约束 |
|---|---|---|---|---|
| `imageFrom` | Text | Expert | `图像源.image` | — |
| `shape` | Enum | Field | `line` | line / circle（椭圆在 Task 4 加） |
| `roi` | Roi | Field | rect2 | `lstEnumText={"rect2"}`；圆模式下 len1/len2 当外接半宽用 |
| `edgeAlpha` | Double | Field | 1.0 | 0.2–10，`edges_sub_pix` 的平滑 |
| `edgeLow` / `edgeHigh` | Double | Field | 20 / 40 | 1–255，**high > low** |
| `minContourLength` | Double | Field | 10.0 | 1–1000，短碎片丢掉 |
| `fitAlgorithm` | Enum | Field | `tukey` | **按 shape 分表**：line → tukey/huber/regression；circle → atukey/geotukey/algebraic/geometric |
| `tolerance` | Double | Field | 1.0 | **> 0**，超过它算缺陷 |
| `gapMax` | Int | Field | 2 | 0–50，并段时允许的断开点数 |
| `minDefectLength` | Double | Field | 3.0 | 0–1000，短于它的段丢掉 |
| `maxOverlay` | Int | Expert | 100 | — |
| `outwardMax` / `inwardMax` / `countMax` / `lengthMax` | Double | Judge | 全 1e9 | 哨兵纪律 |

跨键校验三条（写成员之前）：

```cpp
    // ① 拟合算法按形状分表。HALCON 的稳健算法名三种形状各不相同——线 tukey/huber、
    // 圆 atukey/geotukey、椭圆 ftukey/geotukey。照着线的名字给圆填 tukey 会被 HALCON 直接拒绝，
    // 而那是运行期异常、整个节点记 Failed（故障色）；在参数层拦住，现场当场能改回来
    static const QStringList s_lstLine{"tukey", "huber", "regression"};
    static const QStringList s_lstCircle{"atukey", "geotukey", "algebraic", "geometric"};
    const QString strShape = c.value(QStringLiteral("shape")).toString();
    const QString strAlgo = c.value(QStringLiteral("fitAlgorithm")).toString();
    const QStringList& lstOk = (strShape == QStringLiteral("line")) ? s_lstLine : s_lstCircle;
    if (!lstOk.contains(strAlgo)) {
        if (pErr) *pErr = QStringLiteral("形状 %1 不支持拟合算法 %2，可选：%3")
                              .arg(strShape, strAlgo, lstOk.join(QStringLiteral(" / ")));
        return false;
    }
    // ② 容差必须为正：为 0 时每一点都"超差"，整条边会报成一个缺陷
    const double dTol = c.value(QStringLiteral("tolerance")).toDouble();
    if (!(dTol > 0.0)) {
        if (pErr) *pErr = QStringLiteral("容差必须大于 0（当前 %1）：为 0 时每一点都超差，整条边会报成一个缺陷").arg(dTol);
        return false;
    }
    // ③ canny 的滞后阈值必须高 > 低
    const double dLow = c.value(QStringLiteral("edgeLow")).toDouble();
    const double dHigh = c.value(QStringLiteral("edgeHigh")).toDouble();
    if (dHigh <= dLow) {
        if (pErr) *pErr = QStringLiteral("提边高阈值 %1 必须大于低阈值 %2").arg(dHigh, 0, 'f', 1).arg(dLow, 0, 'f', 1);
        return false;
    }
```

- [x] **Step 4：写算子——提边与选点**

```cpp
        const HalconCpp::HRegion hoRoi = roiRegion(p);
        // 20260913 ZJH 提边在 ROI 内做（reduce_domain 之后 edges_sub_pix 只在域内算，
        // 既省时间又避免把 ROI 外的边引进来）
        const HalconCpp::HXLDCont hoEdges = img.ReduceDomain(hoRoi).EdgesSubPix(
            "canny", m_params.edgeAlpha(), m_params.edgeLow(), m_params.edgeHigh());
        // 20260913 ZJH 选点：edges_sub_pix 在一条边上常因噪声断成几截，所以**不挑"最长的那一条"**，
        // 而是把长度 ≥ minContourLength 的轮廓**全部保留**、点合到一起去拟合。
        // "只有想拟合的那条边在 ROI 内"由用户画 ROI 保证——与卡尺/拟合直线同一条约定，
        // 不在算子里另做"挑哪条边"的猜测（猜错了现场根本看不出来）
        const HalconCpp::HXLDCont hoSel = hoEdges.SelectContoursXld(
            "contour_length", m_params.minContourLength(), 1e9, -0.5, 0.5);
        HalconCpp::HTuple htRows, htCols;
        hoSel.GetContourXld(&htRows, &htCols);   // 全部轮廓的点合在一起
        if (htRows.Length() < 5) {
            ctx.strError = QStringLiteral("ROI 内提不到足够的边点（得到 %1 个）：检查提边阈值与 ROI 位置")
                               .arg(static_cast<int>(htRows.Length()));
            return abi::ToolStatus::Ok;   // 业务 NG，不是设备故障
        }
```

> `GetContourXld` 对多条轮廓会把点**依次拼接**。并段时要注意跨轮廓的接缝——
> 用 `SelectObj` 逐条取、逐条并段，段不跨轮廓。实现时按轮廓条数循环，见下一步。

- [x] **Step 5：写算子——拟合与有符号残差**

```cpp
// 20260913 ZJH 一条轮廓上的一段缺陷
struct DefectSeg {
    double dPeak = 0.0;      // 有符号峰值（正 = 毛刺，负 = 缺口）
    double dLength = 0.0;    // 弧长（px）
    double dRow = 0.0, dCol = 0.0;   // 峰值点
};

// 20260913 ZJH 直线：有符号垂距。符号约定与 GeoCalcTool::signedDistToLine 同一套
// （以拟合方向为行进方向，左侧为正），不另立约定
static double signedResidualLine(double dR, double dC, double dR1, double dC1, double dR2, double dC2) {
    const double dDR = dR2 - dR1, dDC = dC2 - dC1;
    const double dLen = std::hypot(dDR, dDC);
    if (!(dLen > 1e-12)) return std::numeric_limits<double>::quiet_NaN();
    return ((dC - dC1) * dDR - (dR - dR1) * dDC) / dLen;
}
// 20260913 ZJH 圆：离圆心更远为正（外法向为正），与直线那条"左侧为正"合起来就是
// "沿理想几何的外法向为正"这一条统一约定
static double signedResidualCircle(double dR, double dC, double dCr, double dCc, double dRad) {
    return std::hypot(dR - dCr, dC - dCc) - dRad;
}
```

拟合调用（注意两种形状的出参形态不同）：

```cpp
        double dFitR1 = 0, dFitC1 = 0, dFitR2 = 0, dFitC2 = 0;   // line
        double dCr = 0, dCc = 0, dRad = 0;                        // circle
        const std::string strAlgo = m_params.fitAlgorithm().toStdString();
        if (bLine) {
            double dNr = 0, dNc = 0, dDist = 0;
            hoSel.FitLineContourXld(strAlgo.c_str(), -1, 0, 5, 2.0,
                                    &dFitR1, &dFitC1, &dFitR2, &dFitC2, &dNr, &dNc, &dDist);
            dFitResidual = dDist;   // 加权平均残差，直接当 fitResidual 输出
        } else {
            double dStart = 0, dEnd = 0;
            HalconCpp::HString hsOrder;
            hoSel.FitCircleContourXld(strAlgo.c_str(), -1, 0.0, 0, 3, 2.0,
                                      &dCr, &dCc, &dRad, &dStart, &dEnd, &hsOrder);
            // 圆拟合不直接给残差，自己按残差的均方根算
        }
```

> 先 `grep -n "FitLineContourXld" E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress/include/halconcpp/HXLDCont.h`
> 核对 `double*` 那一组重载的**参数个数与顺序**再写——`FitCircleContourXld` 的
> `double*` 重载最后一个出参是 `HString* PointOrder`（不是 `HTuple*`），写错编不过。

- [x] **Step 6：写算子——并段**

```cpp
// 20260913 ZJH 把连续超差的点并成段。**不逐点计数**：一个 40 px 宽的缺口是一个缺陷不是四十个。
// nGapMax 允许段内断开若干点，免得边缘噪声把一个缺口切成两半；
// 段的弧长小于 dMinLength 的丢弃（单点毛刺多半是噪声）。
// 逐条轮廓调用——段不跨轮廓，否则两条不相邻的轮廓会被接缝粘成一段
static QVector<DefectSeg> groupSegments(const HalconCpp::HTuple& htRows, const HalconCpp::HTuple& htCols,
                                        const std::vector<double>& vecResidual,
                                        double dTol, int nGapMax, double dMinLength) {
    QVector<DefectSeg> out;
    const Hlong nN = htRows.Length();
    Hlong i = 0;
    while (i < nN) {
        if (std::abs(vecResidual[static_cast<std::size_t>(i)]) <= dTol) { ++i; continue; }
        Hlong nBegin = i, nEnd = i, nGap = 0;
        DefectSeg seg;
        seg.dPeak = vecResidual[static_cast<std::size_t>(i)];
        seg.dRow = htRows[i].D(); seg.dCol = htCols[i].D();
        for (Hlong j = i + 1; j < nN; ++j) {
            const double d = vecResidual[static_cast<std::size_t>(j)];
            if (std::abs(d) > dTol) {
                nEnd = j; nGap = 0;
                if (std::abs(d) > std::abs(seg.dPeak)) {
                    seg.dPeak = d; seg.dRow = htRows[j].D(); seg.dCol = htCols[j].D();
                }
            } else if (++nGap > nGapMax) {
                break;
            }
        }
        // 弧长按首末点之间沿轮廓的折线长度算（不是直线距离——弯曲的边上两者差很多）
        double dLen = 0.0;
        for (Hlong k = nBegin; k < nEnd; ++k)
            dLen += std::hypot(htRows[k + 1].D() - htRows[k].D(), htCols[k + 1].D() - htCols[k].D());
        seg.dLength = dLen;
        if (dLen >= dMinLength) out.push_back(seg);
        i = nEnd + 1;
    }
    return out;
}
```

- [x] **Step 7：写算子——输出、判定、叠加**

```cpp
        double dMaxOut = 0.0, dMaxIn = 0.0, dMaxLen = 0.0, dTotalLen = 0.0;
        double dPeakRow = dNaN, dPeakCol = dNaN, dPeakAbs = 0.0;
        for (const DefectSeg& s : vecSegs) {
            if (s.dPeak > dMaxOut) dMaxOut = s.dPeak;
            if (-s.dPeak > dMaxIn) dMaxIn = -s.dPeak;
            if (s.dLength > dMaxLen) dMaxLen = s.dLength;
            dTotalLen += s.dLength;
            if (std::abs(s.dPeak) > dPeakAbs) { dPeakAbs = std::abs(s.dPeak); dPeakRow = s.dRow; dPeakCol = s.dCol; }
        }
```

四条检查项：毛刺高度（`maxOutward` ≤ `outwardMax`）、缺口深度（`maxInward` ≤ `inwardMax`）、
缺陷个数（`count` ≤ `countMax`）、最长缺陷（`maxLength` ≤ `lengthMax`）。
判定逻辑**在本文件内自己写**，不与斑点或差分比对共用——这里的四条口径完全不同
（有符号极值与弧长 vs 面积），强行共用会让三边的语义互相拖累。
但 **NaN 语义保持一致**：无缺陷时极值为 0（不是 NaN），挂了上限也判合格。

叠加：理想几何（Info 折线：直线画拟合线段、圆画 `OverlayKind::Circle`）、
实测轮廓（Info 折线，点数超过 2000 时按步长抽稀，免得把显示包撑大）、
每段缺陷（Ng 折线）、峰值点（十字）。

- [x] **Step 8：`Plugin.cpp`、`CMakeLists.txt`、登记**

同 Task 2 Step 5–6 的形式，类型名 `ContourDefect`、中文名「轮廓缺陷」、目录 `27轮廓缺陷`、
目标名 `quartz_tool_contourdefect`，`ToolCatalog` 里排在 `Gray`（浓淡检测）之后——
三者都是「这一片对不对」而不是「这是多少」，挨着排现场好找。

- [x] **Step 9：跑用例确认通过**

Run: `./build/Debug/quartz_tests.exe -sf="*TestContourDefect.cpp"`
Expected: 3 test cases、0 failed。
用例 ① 是本任务的命门：若 `dPlain < dRobust - 0.3` 不成立，说明稳健拟合没生效——
先确认 `fitAlgorithm` 真的传进了 HALCON（打印实参），**不要**放宽这条判据。

- [x] **Step 10：提交 + DEVLOG**

---

---

## Task 4：轮廓缺陷加椭圆模式

**Files:**
- Modify: `src/06检测工具/27轮廓缺陷/ContourDefectParams.{h,cpp}`、`ContourDefectTool.cpp`
- Test: `src/tests/TestContourDefect.cpp`（追加一个 TEST_CASE）

**Interfaces:**
- Consumes: Task 3 的 `DefectSeg` / `groupSegments()` / 参数骨架
- Produces: `shape` 枚举多一档 `ellipse`；`fitAlgorithm` 多一张椭圆算法表

- [x] **Step 1：追加失败的用例**

在 `TestContourDefect.cpp` 末尾追加：

```cpp
// 20260913 ZJH M6c Task 4：椭圆模式。椭圆没有闭式最近点（要解四次方程），
// 改用 gen_ellipse_contour_xld 生成稠密理想轮廓 + distance_pc 求距离，符号另判。
// 判据同直线/圆：已知深度的缺口必须量到真值；另加一条"距离是无符号的、符号确实另判对了"——
// 缺口（内凹）必须进 maxInward 而不是 maxOutward，这一条专照符号那一步
TEST_CASE("轮廓缺陷 ④: 椭圆模式，缺口深度可算且符号正确") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    // 长短半轴 120/80 的亮椭圆，在长轴右端啃掉一个深 6 的缺口
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    HRegion ell; ell.GenEllipse(200.0, 200.0, 0.0, 120.0, 80.0);
    HRegion bite; bite.GenRectangle1(190.0, 314.0, 210.0, 340.0);
    img = img.PaintRegion(ell.Difference(bite), 220.0, "fill");

    ParamSet ps;
    ps.set("shape", QStringLiteral("ellipse"));
    ps.set("roi", QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 140.0}, {"len2", 100.0}});
    ps.set("edgeAlpha", 1.0); ps.set("edgeLow", 20.0); ps.set("edgeHigh", 40.0);
    ps.set("minContourLength", 20.0);
    ps.set("fitAlgorithm", QStringLiteral("ftukey"));
    ps.set("tolerance", 1.5); ps.set("gapMax", 2); ps.set("minDefectLength", 3.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(runTool(pTool.get(), tab, img) == ToolStatus::Ok);
    INFO("椭圆缺口深度 " << res(tab, "maxInward") << "（真值 6），毛刺 " << res(tab, "maxOutward"));
    CHECK(res(tab, "count") >= 1.0);
    CHECK(res(tab, "maxInward") == doctest::Approx(6.0).epsilon(0.25));
    // **符号判对了**：内凹的缺口必须进 maxInward。distance_pc 给的是无符号距离，
    // 符号靠归一化式 (u/r1)²+(v/r2)² 另判；这一步写反的话缺口会跑到 maxOutward 里
    CHECK(res(tab, "maxOutward") < 2.0);

    // 拟合算法按形状分表：给椭圆填圆的 atukey 会被拒
    ps.set("fitAlgorithm", QStringLiteral("atukey"));
    QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("ftukey")));
}
```

- [x] **Step 2：跑一次确认失败**

Run: `./build/Debug/quartz_tests.exe -sf="*TestContourDefect.cpp"`
Expected: FAIL——`shape=ellipse` 不在枚举里，`applyParams` 返回 false

- [x] **Step 3：参数层加椭圆档**

`shape` 枚举加 `ellipse`（中文「椭圆」）；`fitAlgorithm` 的分表加第三张：

```cpp
    static const QStringList s_lstEllipse{"ftukey", "geotukey", "fitzgibbon", "geometric"};
```

校验里按 `strShape` 三选一取表；错误文案把该形状的可选值列出来（用例判据靠它）。

- [x] **Step 4：算子加椭圆残差路径**

```cpp
        } else {   // ellipse
            double dEr = 0, dEc = 0, dPhi = 0, dR1 = 0, dR2 = 0, dStart = 0, dEnd = 0;
            HalconCpp::HString hsOrder;
            hoSel.FitEllipseContourXld(strAlgo.c_str(), -1, 0.0, 0, 3, 2.0, 0.0,
                                       &dEr, &dEc, &dPhi, &dR1, &dR2, &dStart, &dEnd, &hsOrder);
            // 20260913 ZJH 椭圆没有闭式最近点（要解四次方程）。做法：按细分辨率生成理想椭圆轮廓，
            // 再用 distance_pc 批量求距离。采样误差有界——分辨率 dRes 时相邻两点的弦高误差约
            // dRes²/(8·R_min)，取 1.0 px、R_min=80 时是 0.0016 px，远小于缺陷判据的量级
            HalconCpp::HXLDCont hoIdeal;
            hoIdeal.GenEllipseContourXld(dEr, dEc, dPhi, dR1, dR2, 0.0, 6.28318530717958647692,
                                         "positive", 1.0);
            HalconCpp::HTuple htMin, htMax;
            hoIdeal.DistancePc(htRows, htCols, &htMin, &htMax);
            // **distance_pc 给的是无符号距离**，符号必须另判：把点转进椭圆自身坐标系，
            // 代进归一化式 (u/r1)²+(v/r2)²，大于 1 在外（正 = 毛刺）、小于 1 在内（负 = 缺口）
            const double dCos = std::cos(dPhi), dSin = std::sin(dPhi);
            vecResidual.resize(static_cast<std::size_t>(htRows.Length()));
            for (Hlong k = 0; k < htRows.Length(); ++k) {
                const double dDr = htRows[k].D() - dEr, dDc = htCols[k].D() - dEc;
                const double u = dDc * dCos - dDr * dSin;    // 沿长轴
                const double v = dDc * dSin + dDr * dCos;    // 沿短轴
                const double dNorm = (u / dR1) * (u / dR1) + (v / dR2) * (v / dR2);
                vecResidual[static_cast<std::size_t>(k)] = (dNorm >= 1.0 ? 1.0 : -1.0) * htMin[k].D();
            }
        }
```

> 写之前先 `grep -n "FitEllipseContourXld" HXLDCont.h` 核对 `double*` 重载的参数个数——
> 它比圆多两个出参（Phi、Radius2）且多一个入参 `MaxNumPoints` 之外的 `Rho`，顺序必须对上。

- [x] **Step 5：跑用例确认通过**

Run: `./build/Debug/quartz_tests.exe -sf="*TestContourDefect.cpp"`
Expected: 4 test cases、0 failed

- [x] **Step 6：提交 + DEVLOG**

---

---

# 第三段 P3：差分比对

## Task 5：模型、训练态与比对

**Files:**
- Create: `src/06检测工具/29差分比对/VariationCompareParams.{h,cpp}`、`VariationCompareTool.{h,cpp}`、`Plugin.cpp`、`CMakeLists.txt`
- Modify: `src/06检测工具/CMakeLists.txt`、`src/09界面/主题/ToolCatalog.cpp`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestVariationCompare.cpp`

**Interfaces:**
- Consumes: `ToolHelpers.h` 的 `spec()` / `field()`；无跨任务依赖
- Produces: 类型名 `VariationCompare`，输出 `count` / `areaSum` / `areaMax` / `row` / `col` / `areaRatio` / `trainCount` + `ok` / `items` / `overlay`；
  私有成员函数 `void resetModel()`（清空 `m_model` / `m_bTraining` / `m_bReady` / `m_nTrainCount` / `m_nModelW` / `m_nModelH`，Task 6 也要调）

- [x] **Step 1：写失败的用例**

创建 `src/tests/TestVariationCompare.cpp`：

```cpp
// 20260913 ZJH M6c Task 5：差分比对的模型与训练态。三组用例：
//   ① **方差模型的意义自证**——训练 8 张带噪 OK 图后，同分布的 OK 图零差异，
//      而带已知缺陷的图检得出。只测"检出了缺陷"不够：必须同时证明它**容忍噪声**，
//      否则一个把所有噪声都报出来的实现也能通过。
//   ② 训练态机：累加计数、完成训练、清空；没训练过报 ConfigError（不是 NG、不是 Failed）；
//      图幅不符报 ConfigError。
//   ③ 参数校验与 JSON 往返。
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QDir>
#include <QFile>
#include <HalconCpp.h>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {
std::unique_ptr<ITool> loadTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("VariationCompare"));
}
HHomMat2D identity() { HHomMat2D m; m.HomMat2dIdentity(); return m; }

// 20260913 ZJH 标准件：256×256，中间一个亮方块（灰 180），底 60；nSeed 控制叠加的高斯噪声，
// 同一个零件每次成像都略有不同——方差模型要学会容忍这个差别
// 20260913 ZJH 扰动用**确定性**的正弦面，不用 add_noise_white——后者没有种子入参
//（已核实 HImage.h：`HImage AddNoiseWhite(double Amp) const`），用例会在 CI 上随机红。
// 用例的可复现性优先于"像真噪声"：方差模型要学的是"同一个零件每次成像略有不同"，
// 一个随 nSeed 平移的 ±4 灰度正弦面同样能表达这件事，而且每次跑都一样
HImage okPart(int nSeed) {
    HImage img; img.GenImageConst("byte", 256, 256); img = img.ScaleImage(0.0, 60.0);
    HRegion block; block.GenRectangle1(80.0, 80.0, 175.0, 175.0);
    HImage clean = img.PaintRegion(block, 180.0, "fill");
    // 沿列的一阶斜面，斜率与截距都随 nSeed 变：幅度控制在 ±4 灰度以内，
    // 远小于缺陷的 120 灰度落差，但足以让方差模型学到"这里允许有波动"
    const double dPhase = 0.7 * nSeed;
    // GenImageSurfaceFirstOrder(Type, Alpha, Beta, Gamma, Row, Column, Width, Height)
    // 生成的面是 Alpha*(r−Row) + Beta*(c−Column) + Gamma（**八个参数**，已核实 HImage.h:3362）
    HImage wobble;
    wobble.GenImageSurfaceFirstOrder("byte", 0.0, 8.0 / 256.0,
                                     128.0 + 4.0 * std::sin(dPhase), 0.0, 0.0, 256, 256);
    // AddImage(Image2, Mult, Add)：按 (I1 + I2)*Mult + Add 合成（HImage.h:3057）。
    // 取 Mult=1、Add=−128，等价于"在 clean 上叠加 wobble−128"，即 ±4 的确定性扰动
    return clean.AddImage(wobble, 1.0, -128.0);
}
// 缺陷件：同一个零件，在方块右下角挖掉一个 20×20 的坑（灰 60）
HImage defectPart(int nSeed) {
    HImage img = okPart(nSeed);
    HRegion hole; hole.GenRectangle1(150.0, 150.0, 169.0, 169.0);
    return img.PaintRegion(hole, 60.0, "fill");
}
ToolStatus runTool(ITool* pTool, ResultTable& table, const HImage& img, const HHomMat2D& hoBase = identity()) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("比对");
    ctx.hoBase = hoBase;
    return pTool->run(ctx);
}
double res(const ResultTable& t, const char* szField) {
    return t.scalar(QStringLiteral("比对.") + QLatin1String(szField))[0].toDouble();
}
ParamSet baseParams() {
    ParamSet ps;
    ps.set("modelFile", QStringLiteral(""));    // 本组用例只在内存里训练，不落盘
    ps.set("absThreshold", 20.0);
    ps.set("varThreshold", 2.0);
    ps.set("alignByBase", false);               // 对位单独在 Task 7 测
    ps.set("openRadius", 1.0);
    ps.set("areaMin", 20.0);
    return ps;
}
// 20260913 ZJH 训练一轮：递增 trainRequest 再跑一帧，算子在 run() 里把这一帧并进模型
void trainOne(ITool* pTool, ResultTable& tab, const HImage& img, int nCounter) {
    ParamSet ps = baseParams();
    ps.set("trainRequest", nCounter);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool, tab, img) == ToolStatus::ConfigError);   // 训练期间还没有可用模型
}
}   // namespace
```

TEST_CASE 三组（写全，不留占位）：

```cpp
TEST_CASE("差分比对 ①: 训练后容忍噪声、检出缺陷") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "VariationCompare");
    CHECK(pTool->displayName() == "差分比对");
    QString strErr;
    ResultTable tab;

    // 没训练过：ConfigError（不是 NG、也不是 Failed）——与像素转物理"没有标定就报错"同一口径
    REQUIRE(pTool->applyParams(baseParams(), &strErr));
    CHECK(runTool(pTool.get(), tab, okPart(0)) == ToolStatus::ConfigError);

    // 训练 8 张带噪 OK 图
    for (int i = 0; i < 8; ++i) trainOne(pTool.get(), tab, okPart(i), i + 1);
    // 完成训练
    ParamSet psFinish = baseParams();
    psFinish.set("trainRequest", 8);
    psFinish.set("finishRequest", 1);
    REQUIRE(pTool->applyParams(psFinish, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(100)) == ToolStatus::Ok);
    CHECK(res(tab, "trainCount") == doctest::Approx(8.0));

    // **容忍噪声**：同分布的新 OK 图零差异
    INFO("OK 图检出 " << res(tab, "count") << " 个（必须为 0）");
    CHECK(res(tab, "count") == doctest::Approx(0.0));
    CHECK(tab.scalar("比对.ok")[0].toBool());

    // **检出缺陷**：20×20 的坑必须报出来，面积接近 400
    REQUIRE(runTool(pTool.get(), tab, defectPart(101)) == ToolStatus::Ok);
    INFO("缺陷图检出 " << res(tab, "count") << " 个，最大面积 " << res(tab, "areaMax"));
    CHECK(res(tab, "count") >= 1.0);
    CHECK(res(tab, "areaMax") == doctest::Approx(400.0).epsilon(0.3));
}

TEST_CASE("差分比对 ②: 训练态机与两条 ConfigError") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    for (int i = 0; i < 3; ++i) trainOne(pTool.get(), tab, okPart(i), i + 1);
    ParamSet ps = baseParams();
    ps.set("trainRequest", 3);
    ps.set("finishRequest", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(50)) == ToolStatus::Ok);
    CHECK(res(tab, "trainCount") == doctest::Approx(3.0));

    SUBCASE("清空后回到未训练态") {
        ParamSet psClear = ps;
        psClear.set("clearRequest", 1);
        REQUIRE(pTool->applyParams(psClear, &strErr));
        CHECK(runTool(pTool.get(), tab, okPart(51)) == ToolStatus::ConfigError);
    }

    SUBCASE("图幅与模型不符报 ConfigError，不做自动缩放") {
        // 20260913 ZJH 差分模型与图幅死绑（create_variation_model 就要 W/H）。
        // 缩放后的比对结果量纲对、数值全错，比直接报错危险得多——所以这里必须是 ConfigError
        HImage small; small.GenImageConst("byte", 128, 128); small = small.ScaleImage(0.0, 60.0);
        CHECK(runTool(pTool.get(), tab, small) == ToolStatus::ConfigError);
    }
}

TEST_CASE("差分比对 ③: 参数校验与 JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    {   // 方差倍数必须为正
        ParamSet ps = baseParams(); ps.set("varThreshold", 0.0);
        QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("方差")));
    }
    ParamSet ps = baseParams();
    ps.set("absThreshold", 33.5);
    ps.set("areaSumMax", 999.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable empty;
    RunContext rc; rc.pTable = &empty;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("比对");
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);   // 缺图先于缺模型
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o == o2);
    CHECK(o.value(QStringLiteral("absThreshold")).toDouble() == doctest::Approx(33.5));
}
```

- [x] **Step 2：跑一次确认失败**

Run: `./build/Debug/quartz_tests.exe -sf="*TestVariationCompare.cpp"`
Expected: FAIL，`REQUIRE(pTool)` 为空

- [x] **Step 3：参数层**

| 键 | 类型 | 档 | 缺省 | 说明 |
|---|---|---|---|---|
| `imageFrom` | Text | Expert | `图像源.image` | — |
| `modelFile` | Text | Field | 空 | 资产路径（Task 6 用）；空串 = 只在内存里训练 |
| `trainRequest` | Int | Expert | 0 | **递增计数器**，与形状匹配同一套：界面点一次加一 |
| `finishRequest` | Int | Expert | 0 | 同上，完成训练 |
| `clearRequest` | Int | Expert | 0 | 同上，清空训练态 |
| `folderTrainRequest` | Int | Expert | 0 | 同上（Task 6 用） |
| `trainFolder` | Text | Field | 空 | 文件夹训练的目录（Task 6 用） |
| `absThreshold` | Double | Field | 20.0 | 0–255，`prepare_variation_model` |
| `varThreshold` | Double | Field | 2.0 | **> 0**，同上 |
| `alignByBase` | Bool | Field | true | Task 7 用；提示写「上游已串几何校正摆正时要关掉」 |
| `openRadius` | Double | Field | 1.0 | 0–20，0 = 不做开运算 |
| `areaMin` / `areaMax` | Double | Field | 20 / 1e9 | 差异区域的面积筛 |
| `maxOverlay` | Int | Expert | 100 | 画几块差异区域 |
| `countMax` / `areaMaxLimit` / `areaSumMax` / `areaRatioMax` | Double | Judge | 全 1e9 | 哨兵纪律 |

- [x] **Step 4：算子——状态与训练态机**

```cpp
class VariationCompareTool : public abi::ITool {
    // ...
private:
    VariationCompareParams m_params;
    bool m_bParamsEverSet = false;
    // 20260913 ZJH 四个请求计数器的上一次取值。与形状匹配同一套：靠"与上次不同"检测点击，
    // m_bParamsEverSet 保证第一次 applyParams 不会被当成一次点击
    int m_nLastTrain = 0, m_nLastFinish = 0, m_nLastClear = 0, m_nLastFolder = 0;
    bool m_bPendingTrain = false, m_bPendingFinish = false, m_bPendingClear = false, m_bPendingFolder = false;
    // 训练态：**不落盘**。中途换参数/换配方/重启就没了——这是有意的，
    // 半套训练态落盘比丢掉更危险（现场不知道模型里到底有什么）
    HalconCpp::HVariationModel m_model;
    bool  m_bTraining = false;    // 已 create、正在累加
    bool  m_bReady = false;       // 已 prepare，可以比对
    int   m_nTrainCount = 0;
    Hlong m_nModelW = 0, m_nModelH = 0;
};
```

`applyParams()` **只latch 计数器变化**，不做任何模型操作：

```cpp
bool VariationCompareTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    VariationCompareParams next;
    if (!next.fromSet(params, pErr)) return false;
    if (m_bParamsEverSet) {
        // 20260913 ZJH **全部模型操作都在 run() 里做**，applyParams 只记下"有人点了按钮"。
        // 理由：逐帧累加**必须**在 run() 里（要当前帧），把其余三个也放进 run() 就只有
        // 一个状态迁移点、一条线程，状态机才说得清。代价是文件夹训练也要跑一次流程——
        // 设置窗口的「运行到此」正是为此存在
        m_bPendingTrain  = m_bPendingTrain  || next.trainRequest()  != m_nLastTrain;
        m_bPendingFinish = m_bPendingFinish || next.finishRequest() != m_nLastFinish;
        m_bPendingClear  = m_bPendingClear  || next.clearRequest()  != m_nLastClear;
        m_bPendingFolder = m_bPendingFolder || next.folderTrainRequest() != m_nLastFolder;
    }
    m_nLastTrain = next.trainRequest();
    m_nLastFinish = next.finishRequest();
    m_nLastClear = next.clearRequest();
    m_nLastFolder = next.folderTrainRequest();
    m_params = next;
    m_bParamsEverSet = true;
    return true;
}
```

`run()` 的状态迁移段（在取到图之后、比对之前）：

```cpp
        if (m_bPendingClear) { resetModel(); m_bPendingClear = false; }
        if (m_bPendingFolder) { m_bPendingFolder = false; if (!trainFromFolder(&ctx.strError)) return abi::ToolStatus::ConfigError; }
        if (m_bPendingTrain) {
            m_bPendingTrain = false;
            if (!m_bTraining) {
                // 20260913 ZJH 模型与图幅死绑：用**第一帧**的尺寸 create
                m_model.CreateVariationModel(nImgW, nImgH, "byte", "standard");
                m_nModelW = nImgW; m_nModelH = nImgH;
                m_bTraining = true; m_bReady = false; m_nTrainCount = 0;
            }
            if (nImgW != m_nModelW || nImgH != m_nModelH) {
                ctx.strError = QStringLiteral("训练中途图幅变了（模型 %1×%2，本帧 %3×%4）：请先清空再重训")
                                   .arg(m_nModelW).arg(m_nModelH).arg(nImgW).arg(nImgH);
                return abi::ToolStatus::ConfigError;
            }
            m_model.TrainVariationModel(imgUse);
            ++m_nTrainCount;
        }
        if (m_bPendingFinish) {
            m_bPendingFinish = false;
            if (m_nTrainCount == 0) {
                ctx.strError = QStringLiteral("还没有训练过任何一帧，无法完成训练");
                return abi::ToolStatus::ConfigError;
            }
            m_model.PrepareVariationModel(m_params.absThreshold(), m_params.varThreshold());
            m_bReady = true;
            if (!m_params.modelFile().isEmpty() && !saveAssets(&ctx.strError)) return abi::ToolStatus::ConfigError;
        }
        if (!m_bReady) {
            ctx.strError = m_bTraining
                ? QStringLiteral("正在示教（已训 %1 帧）：请点「完成训练」").arg(m_nTrainCount)
                : QStringLiteral("尚未示教：请先送 OK 件点「训练」，或填训练文件夹");
            return abi::ToolStatus::ConfigError;
        }
        if (nImgW != m_nModelW || nImgH != m_nModelH) {
            ctx.strError = QStringLiteral("图幅与模型不符（模型 %1×%2，本帧 %3×%4）：差分模型与图幅死绑，"
                                          "换相机或加裁剪后必须重训——不做自动缩放，缩放后的结果量纲对、数值全错")
                               .arg(m_nModelW).arg(m_nModelH).arg(nImgW).arg(nImgH);
            return abi::ToolStatus::ConfigError;
        }
        const HalconCpp::HRegion hoRaw = m_model.CompareVariationModel(imgUse);
```

（Task 5 里 `trainFromFolder` / `saveAssets` 先写成「返回 false 并说明未实现」的桩，Task 6 补齐；
`m_params.modelFile()` 为空时不会走到 `saveAssets`，本任务的用例都填空串。）

> **桩不是占位符**：桩要写成明确的错误返回（`*pErr = "文件夹训练尚未实现"; return false;`），
> 不是 `// TODO`。Task 6 的用例会先红在这条错误上，正好成为它的 RED。

收口段**在本文件内自己写**（规格 §2.2：取消污点节点后共享单元只剩一个消费者，不值得抽；
斑点的检查项名与顺序和这里不同，也不并过去）：

```cpp
        // 20260913 ZJH 收口：清噪 → 连通域 → 面积筛 → 统计。顺序有意义——开运算必须在
        // connection 之前，先删碎点再数个数，才不会把噪点数进来（与斑点同一条约定）
        HalconCpp::HRegion hoDefects = hoRaw;
        if (m_params.openRadius() > 0.0) hoDefects = hoDefects.OpeningCircle(m_params.openRadius());
        hoDefects = hoDefects.Connection().SelectShape("area", "and", m_params.areaMin(), m_params.areaMax());
        HalconCpp::HTuple htRow, htCol;
        const HalconCpp::HTuple htArea = hoDefects.AreaCenter(&htRow, &htCol);
        const Hlong nN = htArea.Length();
        int nCount = static_cast<int>(nN);
        double dAreaSum = 0.0, dAreaMax = dNaN, dRowMax = dNaN, dColMax = dNaN;
        Hlong nMax = 0;
        for (Hlong i = 0; i < nN; ++i) {
            dAreaSum += htArea[i].D();
            if (htArea[i].D() > htArea[nMax].D()) nMax = i;
        }
        if (nN > 0) { dAreaMax = htArea[nMax].D(); dRowMax = htRow[nMax].D(); dColMax = htCol[nMax].D(); }
        // 比的是整幅图（本节点不带 ROI），占比分母就是图幅面积
        const double dAreaRatio = dAreaSum / (static_cast<double>(nImgW) * static_cast<double>(nImgH));
```

四条检查项（缺陷个数 / 最大面积 / 总面积 / 面积占比）逐条挂出来，不判时上限用哨兵 ∓1e9、
界面按 `unlimited()` 显示「不限」。**NaN 语义**：`dAreaMax` 是 NaN 表示**没有缺陷**
（不是「量不出来」），所以挂了上限也判**合格**——这与量测类算子的 NaN 方向正好相反，
在代码注释里写明，免得下一个人"顺手统一"成判 NG。

叠加：每个缺陷用 `GetRegionContour` 取边界画成折线（整体判定取色），受 `maxOverlay` 约束。

> `get_region_contour` 返回的是**整数**元组（与 `get_contour_xld` 的 real 不同，A3-T3 踩过一次）。
> 逐元素 `.D()` 对整数元素同样安全，不要图快改用 `DArr()`。

- [x] **Step 5：Plugin / CMake / 登记 / 跑用例**

目标名 `quartz_tool_variationcompare`，目录 `29差分比对`，`ToolCatalog` 里排在 `ContourDefect` 之后。

Run: `./build/Debug/quartz_tests.exe -sf="*TestVariationCompare.cpp"`
Expected: 3 test cases、0 failed

- [x] **Step 6：提交 + DEVLOG**

---

---

## Task 6：资产落盘与文件夹训练

**Files:**
- Modify: `src/06检测工具/29差分比对/VariationCompareTool.{h,cpp}`
- Test: `src/tests/TestVariationCompare.cpp`（追加一个 TEST_CASE）

**Interfaces:**
- Consumes: Task 5 的 `m_model` / `m_bReady` / `m_nTrainCount` / `m_nModelW` / `m_nModelH`
- Produces: `bool saveAssets(QString* pErr)`、`bool loadAssets(QString* pErr)`、`bool trainFromFolder(QString* pErr)`

- [x] **Step 1：追加失败的用例**

```cpp
// 20260913 ZJH M6c Task 6：资产与文件夹训练。三条判据：
//   · 训练完落盘，换一个新实例 load 后能直接比对（不必重训）；
//   · 文件夹训练**先清空**当前累加的训练态——不允许两种来源混进同一个模型；
//   · 元数据里的 trainCount 与实际训练张数一致（现场判断"这个模型靠不靠谱"的第一手依据）。
TEST_CASE("差分比对 ④: 资产落盘/装载，文件夹训练先清空累加态") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    // 用本会话独占的 scratchpad 目录，**不用 .tmp_test/**（那是全项目共享的，已被误删过一次）
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_m6c_vc");
    QDir().mkpath(strDir);
    const QString strModel = strDir + QStringLiteral("/vm.vam");
    const QString strImgDir = strDir + QStringLiteral("/ok");
    QDir().mkpath(strImgDir);
    for (int i = 0; i < 5; ++i)
        okPart(i).WriteImage("png", 0, (strImgDir + QStringLiteral("/ok%1.png").arg(i)).toStdString().c_str());

    // ① 逐帧训练 4 张 → 完成 → 落盘
    ParamSet ps = baseParams();
    ps.set("modelFile", strModel);
    for (int i = 0; i < 4; ++i) {
        ps.set("trainRequest", i + 1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runTool(pTool.get(), tab, okPart(i)) == ToolStatus::ConfigError);
    }
    ps.set("finishRequest", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(50)) == ToolStatus::Ok);
    CHECK(res(tab, "trainCount") == doctest::Approx(4.0));
    CHECK(QFile::exists(strModel));
    CHECK(QFile::exists(strDir + QStringLiteral("/vm.model.json")));

    // ② 新实例装载后直接可用，不必重训
    std::unique_ptr<ITool> pFresh = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pFresh);
    ParamSet psLoad = baseParams();
    psLoad.set("modelFile", strModel);
    REQUIRE_MESSAGE(pFresh->applyParams(psLoad, &strErr), strErr.toStdString());
    ResultTable tab2;
    REQUIRE(runTool(pFresh.get(), tab2, okPart(60)) == ToolStatus::Ok);
    CHECK(tab2.scalar("比对.count")[0].toDouble() == doctest::Approx(0.0));
    CHECK(tab2.scalar("比对.trainCount")[0].toDouble() == doctest::Approx(4.0));

    // ③ **文件夹训练先清空累加态**：先累加 2 帧（不完成），再点文件夹训练，
    // 结果的 trainCount 必须是文件夹里的 5，不是 2+5=7
    std::unique_ptr<ITool> pMix = registry.create(QStringLiteral("VariationCompare"));
    REQUIRE(pMix);
    ParamSet psMix = baseParams();
    psMix.set("modelFile", QStringLiteral(""));
    psMix.set("trainFolder", strImgDir);
    ResultTable tab3;
    for (int i = 0; i < 2; ++i) {
        psMix.set("trainRequest", i + 1);
        REQUIRE(pMix->applyParams(psMix, &strErr));
        REQUIRE(runTool(pMix.get(), tab3, okPart(i)) == ToolStatus::ConfigError);
    }
    psMix.set("folderTrainRequest", 1);
    REQUIRE(pMix->applyParams(psMix, &strErr));
    REQUIRE(runTool(pMix.get(), tab3, okPart(70)) == ToolStatus::Ok);
    INFO("混用后 trainCount = " << tab3.scalar("比对.trainCount")[0].toDouble() << "（必须是 5，不是 7）");
    CHECK(tab3.scalar("比对.trainCount")[0].toDouble() == doctest::Approx(5.0));

    QDir(strDir).removeRecursively();
}
```

> 用例顶部补 `#include <QDir>` 与 `#include <QFile>`。

- [x] **Step 2：跑一次确认失败**

Expected: FAIL 在「文件夹训练尚未实现」这条桩的错误上（Task 5 Step 4 留的）

- [x] **Step 3：实现三个函数**

```cpp
// 20260913 ZJH 资产基名：与形状匹配 assetStem() 逐字同款。参数给的模型文件路径经
// abi::resolveRecipePath 解析（相对路径按配方目录解），去掉扩展名。
// 分隔符 '/' 与 '\\' 都认——形状匹配在这里修过一次 Windows 反斜杠的坑：
// 只找 '/' 会在反斜杠路径下把 nSlash 算小，反斜杠之后的 '.' 被误当成扩展名分界点
QString VariationCompareTool::assetStem() const {
    const QString strBase = abi::resolveRecipePath(m_params.modelFile());
    if (strBase.isEmpty()) return QString();
    const int nSlash = qMax(strBase.lastIndexOf(QLatin1Char('/')), strBase.lastIndexOf(QLatin1Char('\\')));
    const int nDot = strBase.lastIndexOf(QLatin1Char('.'));
    return nDot > nSlash ? strBase.left(nDot) : strBase;
}
```

`saveAssets()`：先写 `<stem>.tmp.vam` 与 `<stem>.tmp.model.json`，两份都成功再整体改名提交
（`QFile::remove` 旧的 + `QFile::rename`）；任一步失败就把两个 `.tmp` 都删掉并返回 false。
元数据 JSON：`trainCount` / `width` / `height` / `absThreshold` / `varThreshold` / `alignByBase` /
`trainedAt`（ISO 日期）/ `source`（`"frames"` 或 `"folder"`）。

`loadAssets()`：在 `applyParams` 里、`modelFile` 变了且非空时调用；读 `.model.json` 取图幅与
`alignByBase`，**`alignByBase` 与当前参数不一致就返回 false 并说明**（训练与比对必须在同一坐标系里，
否则模型与被检图对不上）；再 `ReadVariationModel` 并置 `m_bReady = true`。

`trainFromFolder()`：

```cpp
    // 20260913 ZJH **先清空**当前累加的训练态。不允许两种来源混进同一个模型——
    // 攒了一半又混一批，模型里到底有什么就说不清了，而这种模型出的误判在现场根本查不出原因。
    // 这一条写在参数提示里，用例 ④ 第三段专门照它
    resetModel();
    QDir dir(abi::resolveRecipePath(m_params.trainFolder()));
    const QStringList lstFiles = dir.entryList({"*.png", "*.bmp", "*.jpg", "*.jpeg", "*.tif", "*.tiff"},
                                               QDir::Files, QDir::Name);
    if (lstFiles.isEmpty()) { *pErr = QStringLiteral("训练文件夹里没有图片：%1").arg(dir.absolutePath()); return false; }
```

逐张 `ReadImage` → 首张决定图幅并 `CreateVariationModel` → 后续图幅不符就整体失败
（说清是哪一张），全部训完后 `PrepareVariationModel` 并置 `m_bReady`。

`assetStem` 互斥：照 `ShapeMatchTool` 的 `assetLockFor(QString)` 做一张
`static std::map<QString, std::shared_ptr<std::mutex>>` 登记表 + 一把保护登记表的锁，
`saveAssets` / `loadAssets` 全程持该锁。**按 assetStem 而不是全局一把锁**——
不同节点/不同产品的模型文件互不相干，全局锁会让 A 工位的训练平白等 B 工位训完。

- [x] **Step 4：跑用例确认通过**

Run: `./build/Debug/quartz_tests.exe -sf="*TestVariationCompare.cpp"`
Expected: 4 test cases、0 failed

- [x] **Step 5：提交 + DEVLOG**

---

---

## Task 7：按基准对位

**Files:**
- Modify: `src/06检测工具/29差分比对/VariationCompareTool.cpp`
- Test: `src/tests/TestVariationCompare.cpp`（追加一个 TEST_CASE）

**Interfaces:**
- Consumes: Task 5 的 `run()` 骨架与 `imgUse` 这个中间变量
- Produces: 无新公开接口，行为由 `alignByBase` 参数控制

- [x] **Step 1：追加失败的用例**

```cpp
// 20260913 ZJH M6c Task 7：对位。差分比对是**逐像素**比，来料偏一点就满屏差异。
// 判据：同一个零件平移 5 px，接基准零差异、不接基准满屏误报。
// 这是本节点最容易配错的地方，而且配错的表现（整幅偏移导致的假差异）看上去很像"零件真的不一样"
TEST_CASE("差分比对 ⑤: 对位——平移 5 px 后接基准零差异、不接基准满屏误报") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    ParamSet ps = baseParams();
    ps.set("alignByBase", true);
    for (int i = 0; i < 6; ++i) {
        ps.set("trainRequest", i + 1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runTool(pTool.get(), tab, okPart(i)) == ToolStatus::ConfigError);
    }
    ps.set("finishRequest", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, okPart(60)) == ToolStatus::Ok);
    CHECK(res(tab, "count") == doctest::Approx(0.0));

    // 零件平移 (5, 5)，基准同样给 (5, 5)：摆正后与模型对得上 ⇒ 零差异
    HHomMat2D hoShift; hoShift.HomMat2dIdentity();
    hoShift = hoShift.HomMat2dTranslate(5.0, 5.0);
    const HImage imgMoved = okPart(61).AffineTransImage(hoShift, HString("nearest_neighbor"), HString("false"));
    REQUIRE(runTool(pTool.get(), tab, imgMoved, hoShift) == ToolStatus::Ok);
    INFO("接基准检出 " << res(tab, "count") << " 个（应为 0）");
    CHECK(res(tab, "areaSum") < 200.0);   // 重采样边缘会留一点残差，但远小于"满屏"

    // **分辨力自证**：同一张挪过的图不接基准 ⇒ 方块四条边整圈报差异
    REQUIRE(runTool(pTool.get(), tab, imgMoved, identity()) == ToolStatus::Ok);
    INFO("不接基准检出总面积 " << res(tab, "areaSum") << "（方块边长 96，四条边各宽 5 ⇒ 约 1900）");
    CHECK(res(tab, "areaSum") > 1000.0);
}
```

- [x] **Step 2：跑一次确认失败**

Expected: FAIL——`alignByBase` 还没生效，两次读数相同

- [x] **Step 3：实现**

在 `run()` 取到 `img` 之后、任何训练/比对之前插入：

```cpp
        // 20260913 ZJH 差分比对是逐像素比，来料偏一点就满屏差异。缺省按基准把图摆正到参考系
        // 再比（与几何校正 align 模式同一套矩阵与像素口径：affine_trans_image 与
        // transformBasePoint 同属像素口径，直接用矩阵的逆，不需要 ±0.5 换算）。
        // **上游已经串了几何校正摆正时必须关掉它**，否则会校正两次——那是本节点最容易配错的地方，
        // 而且配错的表现（整幅偏移导致的假差异）看上去很像"零件真的不一样"。
        // 训练与比对必须用同一个设置，否则模型与被检图不在同一个坐标系里；
        // 该设置记进 .model.json，装载时不一致直接报 ConfigError（见 loadAssets）
        HalconCpp::HImage imgUse = img;
        if (m_params.alignByBase()) {
            imgUse = img.AffineTransImage(ctx.hoBase.HomMat2dInvert(), HString("bilinear"), HString("false"));
        }
```

后续全部用 `imgUse`（训练、比对都要），**不要**混用 `img`。

- [x] **Step 4：跑用例确认通过 + 提交 + DEVLOG**

---

---

# 第四段 P4：浓淡扩展

## Task 8：浓淡加直方图与熵

**Files:**
- Modify: `src/06检测工具/11浓淡检测/GrayParams.{h,cpp}`、`GrayTool.cpp`
- Test: `src/tests/TestGray.cpp`

**Interfaces:**
- Consumes: `GrayTool::run()` 里已有的 `reg`（`roiRegion(p)`）与 `img`
- Produces: 输出字段 `histogram`（QVariantList）、`entropy`（Double）；参数 `outputHistogram`（Bool）

- [x] **Step 1：追加失败的判据**

```cpp
// 20260913 ZJH M6c Task 8：直方图与熵（A-24）。
// 直方图用**二值合成图**判：只有两个非零桶，桶高精确等于各自的像素数——
// 这种判据不给浮点容差留余地，接错了图或算错了区域立刻就露。
// 开关缺省**关**，与卡尺的幅值曲线同一条理由：每帧 256 个数，产线上没人看，
// 开着白占结果表与显示包的带宽；调参时打开
TEST_CASE("浓淡: 直方图与熵——开关缺省关，打开后桶高精确可算") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadGray(registry);
    REQUIRE(pTool);
    QString strErr;
    // ROI 取 (50,50)-(149,149) = 10000 px。里面放一块 (50,50)-(99,99) 的 50×50 = 2500 px 亮方（灰 200），
    // 其余 7500 px 是底色 50。两个灰度、占比 0.25 / 0.75
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 50.0);
    HRegion sq; sq.GenRectangle1(50.0, 50.0, 99.0, 99.0);
    img = img.PaintRegion(sq, 200.0, "fill");
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("浓淡");

    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 50.0}, {"c1", 50.0}, {"r2", 149.0}, {"c2", 149.0}});
    ps.set("statistic", QStringLiteral("mean"));
    ps.set("valueMin", -1e9); ps.set("valueMax", 1e9);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);

    // 缺省：直方图为空表（开关没开），但熵**恒算**（一个数，代价可忽略）
    CHECK(table.scalar(QStringLiteral("浓淡.histogram")).isEmpty());
    // 两个灰度、占比 0.75 / 0.25 ⇒ H = −0.75·log2(0.75) − 0.25·log2(0.25) = 0.8113
    INFO("熵 " << table.scalar(QStringLiteral("浓淡.entropy"))[0].toDouble() << "（真值 0.8113）");
    CHECK(table.scalar(QStringLiteral("浓淡.entropy"))[0].toDouble() == doctest::Approx(0.8113).epsilon(0.01));

    // 打开开关：长度 256，第 50 桶 = 7500、第 200 桶 = 2500，其余全 0
    ps.set("outputHistogram", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const QVariantList lstHisto = table.scalar(QStringLiteral("浓淡.histogram"));
    // 20260913 ZJH 先判长度再按下标取，**必须用 REQUIRE**：Debug 版 Qt 容器越界是 Q_ASSERT，
    // 在 Windows 上是模态对话框，CHECK 不中断会让整个测试进程静默挂死十几分钟
    REQUIRE(lstHisto.size() == 256);
    CHECK(lstHisto[50].toDouble() == doctest::Approx(7500.0));
    CHECK(lstHisto[200].toDouble() == doctest::Approx(2500.0));
    CHECK(lstHisto[100].toDouble() == doctest::Approx(0.0));
    CHECK(lstHisto[0].toDouble() == doctest::Approx(0.0));

    // 判定**不受影响**：熵与直方图是调参辅助不是判据，检查项条数不变
    const QVector<CheckItem> items = checkItemsFromList(table.scalar(QStringLiteral("浓淡.items")));
    CHECK(items.size() == 1);

    // JSON 往返
    QJsonObject o; pTool->save(o);
    CHECK(o.value(QStringLiteral("outputHistogram")).toBool());
}
```

- [x] **Step 2：跑一次确认失败**

Run: `cmake --build build --config Debug --target quartz_tests` 然后 `./build/Debug/quartz_tests.exe -sf="*TestGray.cpp"`
Expected: FAIL——`applyParams` 拒绝未知键 `outputHistogram`

- [x] **Step 3：实现**

`GrayParams` 加 `outputHistogram`（Bool，Expert，缺省 `false`），提示逐字照抄卡尺
`outputProfile` 那条的口径（每帧 256 个数、产线上没人看、调参时打开）。

`GrayTool::outputFields()` 加：

```cpp
            field("entropy", "熵", QMetaType::Double),
            field("histogram", "直方图", QMetaType::QVariantList, "", true),
```

`run()` 里（`reg` 已就绪之后）：

```cpp
            // 20260913 ZJH M6c / A-24：熵恒算（一个数，代价可忽略），直方图受开关约束。
            // **C++ 形态要留意**：gray_histo 与 entropy_gray 是 **HRegion 的成员**、参数是图像
            //（不是 HImage 的成员），浓淡本来就持有 ROI 区域，直接可用
            HalconCpp::HTuple htAniso;
            dEntropy = reg.EntropyGray(img, &htAniso).D();
            if (m_params.outputHistogram()) {
                HalconCpp::HTuple htRelative;
                const HalconCpp::HTuple htAbs = reg.GrayHisto(img, &htRelative);
                QVariantList lstHisto;
                lstHisto.reserve(static_cast<int>(htAbs.Length()));
                for (Hlong i = 0; i < htAbs.Length(); ++i) lstHisto.push_back(htAbs[i].D());
                table.setScalar(ctx.strNode, QStringLiteral("histogram"), lstHisto);
            }
```

判定**不加新条目**——熵与直方图是调参辅助，不是判据（A-24 在缺口存档里标的是 P2，
判定页的直方图控件属界面线）。

- [x] **Step 4：跑用例 + 全量 + 提交 + DEVLOG**

---

---

# 收尾

## Task 9：闸门、README、HANDOFF

- [x] **Step 1：干净检出上跑全部闸门**

```bash
cmake --build build --config Debug 2>&1 | grep -iE "error|warning"     # 必须为空
./build/Debug/quartz_tests.exe                                          # 全量，0 failed
./build/Debug/quartz.exe --headless --frames 20 --fps 100               # pass=20 result=ok
```

GUI 冒烟：起 `quartz.exe`、12 秒后 `CloseMainWindow()`，检查 `ExitCode=0` 与
`logs/quartz.log` 里零条 `[ERROR]`，并确认三个新插件都在日志里 `loaded`。

> **本片开工时踩过的坑**：不要在主检出的工作树上验证——那里带着其他会话未提交的改动，
> 会掩盖 HEAD 本身的问题（见 `b3ba20c`）。就在本工作树的干净检出上跑。

- [x] **Step 2：回填 `src/06检测工具/README.md`**

算子表加两行（`27轮廓缺陷` / `29差分比对`），并追加一节写清：
三档判据来源（几何 / 局部 / 样本）与选用顺序、**A-21 为什么并进斑点而不是另起节点**、
稳健拟合那条判别力实测数、分段均值差「与邻域比不与全体比」那条、掩模尺寸那条反直觉性质、
差分比对两种示教的边界与两条 ConfigError、对位开关与几何校正的分工，以及明确不做的部分与理由。
斑点与浓淡两节也要补上本片新增的参数与输出。

- [x] **Step 3：更新 `HANDOFF.md`**

**按线署名追加**，不要覆盖其他会话那几节（当天同一仓库五条会话并行）。

- [x] **Step 4：提交**

```bash
git commit -- src/06检测工具/README.md HANDOFF.md DEVLOG.md
```
