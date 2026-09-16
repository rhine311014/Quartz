# 跨线协调 — ROI 新形状（界面线 → 算法线）

> 2026-09-14，界面线（M1-T6）发起。
> **这份文档的目标是：算法线不用问我任何问题就能开工。** 有答不上的地方是我没写清楚，直接找我。

## 0. 一句话

总体计划 M1-T6 要给 ROI 加两种形状：**椭圆**（`ellipse`）与**环**（`annulus`）。
视图侧（在图编辑、几何换算表、存取）我已做完；**算子侧**——把这两种形状变成 `HRegion`、
以及八个带 ROI 的算子把它们列进允许的形状——在 `06检测工具` 的地盘上，归你们。
在你们接上之前，用户在设置窗口里选不到这两种形状（下拉只列算子声明过的），**不会出现半成品**。

## 1. 我这边已经定死的约定（你们照着写就行）

### 1.1 JSON 键（`ViewGeometry.cpp` 的形状表，有用例钉住键序）

| 形状 | 键 | 含义 |
|---|---|---|
| `ellipse` | `row, col, phi, ra, rb` | 圆心、长轴方向（弧度，HALCON 约定）、长半轴、短半轴。**ra 沿 phi** |
| `annulus` | `row, col, rIn, rOut` | 圆心、内径、外径。**内径在前**；`rIn ≥ rOut` 在界面侧就被当取消处理，不会写进方案 |

与既有三种同一个存法：ROI 参数的值是一个 JSON 对象，`strShape` 由 `ParamSpec::lstEnumText` 决定
（S1 设计 §2.4：abi 不加字段、不升版）。

### 1.2 HALCON 侧的对应（我核过头文件）

* 椭圆：`HRegion::GenEllipse(Row, Column, Phi, Radius1, Radius2)`（`HRegion.h:574`），参数序与 1.1 一致。
* 环：HALCON 没有一步生成环的算子。做法：`GenCircle(rOut)` 减 `GenCircle(rIn)`（`Difference`）。
  在图编辑那边我用的也是两个同心圆 drawing object，取回时**圆心以外圆为准**——
  所以你们收到的 `row/col` 永远是外圆的，不必再对齐。

## 2. 请你们做的三件事（都在 `src/06检测工具/`）

### 2.1 `00公共/ToolHelpers.h`：`PlacedShape` 与 `roiRegion` 加两支

今天 `PlacedShape` 是"三形状归一"（`bCircle` + rect2 的五个数）。建议不要再加两个 bool，
改成一个小枚举 `kind { Rect2, Circle, Ellipse, Annulus }`，字段按需增两个（`dRb` 给椭圆短半轴、
`dRIn` 给环内径；环的外径复用 `dRadius`）。`roiRegion(const PlacedShape&)` 相应加两支：

```
case Ellipse: reg.GenEllipse(p.dRow, p.dCol, p.dPhi, p.dLen1 /*ra*/, p.dRb);
case Annulus: { HRegion o, i; o.GenCircle(p.dRow, p.dCol, p.dRadius); i.GenCircle(p.dRow, p.dCol, p.dRIn); reg = o.Difference(i); }
```

`placeShapeRoi` 里基准系变换那段：椭圆的 `phi` 随基准旋转叠加（同 rect2 的 phi），`ra/rb` 按
`lengthScaleOfBase` 缩放（同 rect2 的 len1/len2）；环的 `rIn/rOut` 按 `radiusScaleOfBase`（同 circle）。
出图预检（`centerOutsideImage` / 外接框）椭圆按 `max(ra, rb)` 的外接正方形算、环按 `rOut`——够用且偏保守，
与今天 circle 的做法一致。

### 2.2 让用户能选形状：沿用斑点/浓淡已有的做法（`shape` 枚举 + 每种形状一个 Roi 参数）

**本文第一版这里写的是"把允许的形状全部列进同一个 `lstEnumText`"——作废。** 仓库里已经有一条既定做法
（`10斑点/BlobParams.cpp`、`11浓淡检测/GrayParams.cpp`）：一个 `shape` 枚举参数（`lstEnumText` 中文名 /
`lstEnumValue` 形状名）+ **每种形状一个 Roi 参数**，Roi 参数用 `strDependKey = "shape"` + `lstShowWhen`
只显示当前形状那一行。每个 Roi 参数的 `lstEnumText` 仍是**单一形状**（`roiShapeOf()` 取 `first()` 不变），
算子按 `shape` 的值决定读哪个 Roi 键。界面的「区域」页就是照这条做法读的：找被 Roi 行依赖的那个枚举做
形状下拉（不写死键名 `shape`），列出当前可见的 Roi 行——所以你们一接上，下拉里就出现新形状，界面不用改。

于是加椭圆/环 = 给 `shape` 枚举加两档 + 加 `roiEllipse` / `roiAnnulus` 两个 Roi 参数（`lstShowWhen` 各指自己那档）
+ `placeShapeRoi` 认这两种。今天只有一种形状的算子（卡尺 rect2、找圆 circle 等）保持原样；
若要让它允许多种形状，也按这条做法加一个形状枚举。哪些算子该允许哪些形状由你们定，我的倾向：

| 算子 | 建议允许 | 理由 |
|---|---|---|
| 斑点 / 浓淡检测 / 预处理 | rect1, rect2, circle, ellipse, annulus | 区域类：任何形状都说得通，环正是"只看法兰这一圈"的常见诉求 |
| 找圆 / 找椭圆 | circle, annulus, ellipse | 环 = "只在这一圈找边"，是找圆最自然的 ROI |
| 卡尺 / 卡尺阵列 / 拟合直线 / 找矩形 / 找顶点 | rect2（不变） | 量测框有方向，椭圆/环没有"沿哪个方向量"这个语义 |
| 形状匹配 | rect1, rect2, circle, ellipse | 搜索区域 |

### 2.3 `ParamSet::validate` 的 Roi 分支

它今天对 Roi 是空 `break`（Ruling 8 记录的缺口）。**不要求本轮补**；但若你们顺手补，
请按 1.1 的键表校验键是否齐全、`annulus` 的 `rIn < rOut`——界面侧已经拦了一道，算子侧再拦一道
才是完整的（方案文件可以手改，不一定经过界面）。

## 3. 我这边已经做了什么、怎么验

* `ViewGeometry`：形状表 + `drawingParamsToRoi` 两支 + 用例（键序、往返、`rIn ≥ rOut` 返回空表）。
* `HalconView::beginRoiEdit/endRoiEdit`：`ellipse` 用 `CreateDrawingObjectEllipse`；`annulus` 用两个同心圆
  drawing object（外圆 `m_pDrawing`、内圆 `m_pDrawing2`），挂/摘/析构三处成对处理。
* 节点设置窗口的「区域」页（`RegionRows` 纯逻辑 + `RegionPage`）：形状下拉 = 被 Roi 行依赖的那个枚举，
  Roi 行 = 当前可见的那些；每行一颗「在图上编辑」走既有的 ROI 编辑链。2.2 一接上，下拉里就会出现新形状，
  界面不用再改。

**验收建议**（给你们）：每种形状一条「区域面积与解析值一致」用例——总体计划 M1-T6 原文的口径：
椭圆 `π·ra·rb`、环 `π·(rOut²−rIn²)`，与 `Area` 算子读数比对，允差按像素离散化给 1%。

## 4. 我不碰什么

`06检测工具/` 下一行不改。`abi` 不加字段、不升版（形状仍走 `lstEnumText[0]` 那条既定约定）。
