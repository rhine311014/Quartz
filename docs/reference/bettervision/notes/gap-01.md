# gap-01 补读：Include/svFeature.h 第 72–80 行（scFeaturelet::GetAngleMod）

> 补读来源：覆盖率核查（_coverage.md 对 `Include/svFeature.h` 的缺口）。
> 本分片只负责 svFeature.h:72-80；为了把这 9 行讲清楚，顺带核对了同文件 19-70（scFeaturelet 类声明）、160-230（链集合中与"模 180"相关的声明）以及 svAngle.h:62-122（scRadian 规范化函数声明）、svMath.h:10-13（π 常量）。这些上下文行在 svlib-01 已有覆盖，此处只引用、不重复展开。
> 编码：svFeature.h 与 svAngle.h 都是 **GBK** 头文件，Read 直接看中文注释是乱码；已用 gbk 解码另存 `_tmp/svFeature_gbk.h`、`_tmp/svAngle_gbk.h` 后逐行核对。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| scFeaturelet::GetAngleMod | svFeature.h:72-80 | 按特征是否"模 180°"把梯度方向角规范化：模 180 时返回 [0, π)，否则返回 [0, 2π)；只读、不改成员 |

上下文（不在本分片范围，仅供理解，已由 svlib-01 覆盖）：

| 条目 | 行号 | 与本函数的关系 |
|---|---|---|
| scFeaturelet::GetAngleMod 声明 + 值域注释 | svFeature.h:38-39 | 注释写明两种值域 [0,π) / [0,2π) |
| 成员 m_Angle / m_bIsMod180 | svFeature.h:66, 69 | 本函数唯一读取的两个成员 |
| 构造函数 / SetAngle / SetMod180 | svFeature.h:24-27, 36, 51 | 角度写入时**不做规范化**，模 180 标志缺省 false |
| scRadian::Norm / NormMod180 声明 | svAngle.h:72, 75 | 本函数调用的两个规范化函数（实现在 svCore 二进制里，源码树中没有） |

## 工作原理

### 1. 数据结构背景

`scFeaturelet` 是"边缘特征点"（形状匹配训练出的轮廓采样点）的最小单元，五个字段（svFeature.h:65-69）：

| 字段 | 类型 | 含义 | 缺省 |
|---|---|---|---|
| m_VectorPos | sc2Vector | 亚像素位置（图像坐标，x 右、y 下） | (0,0) |
| m_Angle | scRadian | 梯度方向角（弧度），**垂直于轮廓切线**（svFeature.h:53-57 的注释：切线方向 = angle − 90°） | 0 |
| m_dMagnitude | double | 梯度幅值，SetMagnitude 时钳到 ≥ 0（svFeature.h:43） | 0 |
| m_dWeight | double | 权重 | 1 |
| m_bIsMod180 | bool | 是否"模 180°"——方向只有轴向意义、不区分正反（极性无关） | false |

关键点：构造函数（svFeature.h:24-27）与 `SetAngle`（svFeature.h:36）都**原样保存**传入的弧度，不做任何规范化；所以 `m_Angle` 可以是任意实数（负数、大于 2π 都可能）。`GetAngle()`（svFeature.h:35）也原样返回。**规范化只发生在 GetAngleMod 里，而且是返回副本，不回写成员。**

### 2. 算法（svFeature.h:72-80）

设 θ = m_Angle（弧度）。

- 若 m_bIsMod180 为真（svFeature.h:74）：返回 `θ.NormMod180()`（svFeature.h:76），值域 [0, π)（svAngle.h:75 注释；svFeature.h:38 注释一致）。
- 否则：返回 `θ.Norm()`（svFeature.h:79），值域 [0, 2π)（svAngle.h:72 注释）。

数学上（以值域注释为准，实现体在 svCore 二进制、源码树里搜不到 `scRadian::Norm` 定义——【推断】采用通常的地板取模）：

$$
\operatorname{Norm}(\theta)=\theta-2\pi\left\lfloor\frac{\theta}{2\pi}\right\rfloor\in[0,2\pi),\qquad
\operatorname{NormMod180}(\theta)=\theta-\pi\left\lfloor\frac{\theta}{\pi}\right\rfloor\in[0,\pi)
$$

其中 π 取 svMath.h:10 的 `skPI = 3.14159265358979323846`，2π 为 `sk2PI = skPI*2.0`（svMath.h:11）。

函数是 `inline const`，无副作用、无错误码、无异常路径；两条分支都返回新的 `scRadian` 值。

### 3. 数值样例（复刻时可直接作单元测试）

| θ（原值） | m_bIsMod180 = false → Norm | m_bIsMod180 = true → NormMod180 |
|---|---|---|
| 0 | 0 | 0 |
| π/4（45°） | π/4（45°） | π/4（45°） |
| π（180°） | π（180°） | 0（半开区间，π 归到 0） |
| 3π/2（270°） | 3π/2（270°） | π/2（90°） |
| 2π（360°） | 0 | 0 |
| −π/4（−45°） | 7π/4（315°） | 3π/4（135°） |
| −π（−180°） | π（180°） | 0 |
| 5π/2（450°） | π/2（90°） | π/2（90°） |

### 4. "模 180°"的语义

- 梯度方向 θ 与 θ+π 只差一个边缘极性（暗→亮 与 亮→暗）。`m_bIsMod180 = true` 表示这个特征**不关心极性**，因此其方向只在 [0, π) 内有意义。【推断：对应形状训练时"忽略极性"选项；源码里没有直接把训练参数写进 featurelet 的代码，构造发生在 svQuickSearch / svGeomSearch 的二进制里】
- 同文件其它声明与此一致：
  - `ReverseFeatureletOrientations` 把角度 +180° 并按 360° 取模（svFeature.h:185-191）——对模 180 特征而言，经 GetAngleMod 后结果不变。
  - `ProportionPositiveCrossProduct` 的求和里模 180 特征贡献 0、分母也不计它（svFeature.h:203-222），因为它没有确定的"朝向侧"，叉积符号无意义。
  - `AnyFeatureletIsMod180`（svFeature.h:193-197）判断链里是否（按注释是"全部"）为模 180 特征。

### 5. 角度方向约定

图像坐标 y 向下，`sc2Vector(r, θ) = (r·cosθ, r·sinθ)`，所以**角度正方向在屏幕上是顺时针**（详见 svlib-03.md 第 129 行的整理，出处 svVector.h:22）。GetAngleMod 的返回值沿用这一约定，只改值域、不改方向。

### 6. 与 PLC / 持久化的关系

- **不涉及 PLC 指令、寄存器、结果码、整数化倍率**：scFeaturelet 在应用层只作为"训练特征链"被取出来显示或编辑（见下节调用关系），不进入对位计算、也不下发给 PLC。
- 无配置键：m_bIsMod180 不由任何 .ini / 配置项直接写入（源码树 .cpp 中没有 `SetMod180` 调用，grep 结果 0）。训练特征若随模板文件持久化，也是 svQuickSearch / svGeomSearch 二进制的内部格式，源码里看不到。

## 接口与调用关系

**本范围调用：**

- `scRadian::NormMod180()`（声明 svAngle.h:75，实现位于 svCore DLL，源码不可见）
- `scRadian::Norm()`（声明 svAngle.h:72，同上）

**谁调用本范围：**

- 在整个 BetterVision 源码树（*.cpp / *.h）中 grep `GetAngleMod`，只命中 svFeature.h:39 的声明与 72 的定义——**应用层没有任何调用**。可能的调用者只剩二进制库内部（例如 `scGuiFeaturelet` 画特征方向、`scFeatureletChainSet` 的比较或映射），无法从源码确认。
- 应用层对特征链的唯一用法是"取出来交给 GUI 显示/编辑"：
  - QuickSearchTool.cpp:766-767 `GetTrainFeaturesFullImage` 取训练大图特征 → 778 `scGuiFeaturelet::SetFeaturelet` 显示；
  - QuickSearchTool.cpp:785-789 `GetTrainFeatures` → `m_GuiTrainFeaturelet.SetFeaturelet`；
  - 另有 15 个 `BaseRough*Tool.cpp`（BaseRoughSearchTool、BaseRoughCombineSearchTool、BaseRoughSpeciPickSearchTool 等）共 36 处 `GetTrainFeatures*` / `SetEditedFeatures*` / `GetContour` 调用，形态相同。
  - 源码树 .cpp 中没有任何 `.Featurelets(` / `.Featurelet(` / `NumFeaturelets` 调用——应用层从不逐点读取 featurelet 字段。
- 相关接口声明：svQuickSearch.h:90-96、svGeomSearch.h:248-254、svContourDetect.h:37、svGuiFeaturelet.h:14-65。

## 复刻要点

1. **值域与半开端点**：模 180 → [0, π)，否则 → [0, 2π)。端点 π（模 180）与 2π（非模 180）必须折回 0，不能返回 π / 2π。
2. **不回写**：规范化只作用于返回值；原始角度保留（GetAngle 仍返回未规范化值）。Quartz 若做等价结构，`angleMod()` 应为 const 纯函数，不要在 setter 里提前规范化，否则 `GetAngle` 语义会变。
3. **推荐实现**（C++，与地板取模等价，并兜住浮点边界）：
   - `r = x - period * std::floor(x / period); if (r >= period) r -= period; if (r < 0) r = 0;`
   - 兜底那两行是为了处理 x 为极小负数（如 −1e−17）时 `x + 2π` 舍入成恰好 2π 的情况。BV 二进制实现是否兜底不可见；该函数不在 PLC 数值链路上，末位 ulp 差异无业务影响。
4. **角度方向**：BV 角度屏幕顺时针为正；从 HALCON 取边缘方向（如 XLD 轮廓的方向属性）时要先核对 HALCON 26.05 文档里该属性的值域与正方向，再取反/平移到 BV 约定后规范化（取反规则见 svlib-03.md 第 267 行）。
5. **比较模 180 角度要用圆周差**：GetAngleMod 返回的 1° 与 179° 原值差 178°，真实轴向差只有 2°；Quartz 若要比较特征方向，差值应再按周期 π 折到 [−π/2, π/2)（即 `SignedNormMod180`，svAngle.h:76）后取绝对值。
6. **复刻优先级低**：应用层只拿特征链做显示，GetAngleMod 在源码里零调用。Quartz 用 HALCON 形状模型（`get_shape_model_contours`）显示训练轮廓即可满足等价界面；只有在 Quartz 要画"梯度方向小箭头"或做极性无关的特征比对时才需要这条规则。

## 疑点与缺陷

1. **实现不可见**：`scRadian::Norm` / `NormMod180` 的函数体不在源码树（只有 svAngle.h:72,75 的声明与注释），本笔记的公式以注释给出的值域为准，地板取模是【推断】；浮点边界（是否会返回恰好 2π / π）无法从源码确认。
2. **应用层死代码**：GetAngleMod 在全部 .cpp 中零调用，`SetMod180` 零调用；它只可能被 svCore / svGui 二进制内部使用。
3. **operator== 的角度比较口径不明**：svFeature.h:60-61 注释说"所有信息相等才相等"，【推断】很可能直接比 m_Angle 原值而非 GetAngleMod，于是 θ 与 θ+2π（或模 180 特征的 θ 与 θ+π）会被判为不等。实现不可见，复刻时若需要相等比较应自己定口径。
4. **值域与"有符号"系列不配套**：GetAngleMod 用的是无符号区间 [0, π) / [0, 2π)，而应用层对位代码普遍用 `SignedNorm`（[−π, π)）或 `SignedNormMod180`（[−π/2, π/2)）（例如 vsXYDAlignTool.cpp:1214、vsAlignBase.cpp:323）。两套值域混用时，0 附近的特征角在 GetAngleMod 下会跳到接近 π 或 2π，直接相减会出大跳变。
5. **文件编码**：svFeature.h、svAngle.h 为 GBK 编码，与工程多数 UTF-8（带 BOM）源文件不一致，直接用 UTF-8 打开中文注释全是乱码（本次即需先转码才能核对 svFeature.h:38 的值域注释）。
6. 旁证（不在本分片范围，svlib-01 已记）：svFeature.h:193-197 `AnyFeatureletIsMod180` 名字是"任一"、注释却说"全部"；svAngle.h:170-178 `scAngle16(scRadian/scDegree)` 强转 `unsigned char` 丢掉高 8 位。
