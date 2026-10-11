# Q4 设计：平台运动学——UVW 正逆解、轴增量、奇点防护、标定走位；θXY 构型

> 依据：桌面《机器视觉探索.md》§6.2 路线表 Q4 行（「UVW 两种滑块的正逆解、轴增量、奇点防护、标定走位（2.2 节）；XYθ 等其它平台构型｜验收 2.2 节测试向量」）、§2.2、D4（UVW 提前到 Q4）、D8（平台轴位 mm / 度，写出时按协议换算）；
> BV 规格 `docs/reference/bettervision/02-对位算法库与标定数学.md` §2.2.6、§2.8.4，`10-复刻规格与缺陷清单.md` S-OUT-07、S-PF-02、X-05、X-06、QZ-03、C-15。
> 代码摸底：`docs/superpowers/research/2026-10-11-q4-code-survey.md`（行号以 Q3 分支尖为准）。
> 用户 10-11：「直接从Q2开始开发到Q16不是Q10」——中途不停不问，裁定记台账，Q16 结束一次交用户测。
> 分支 `worktree-q4-platform-kin`，从 `worktree-q3-a-face` 的 `f729756` 开（Q3 还没合进 main：桌面会话写不了主检出，见 HANDOFF）。术语以 `CONTEXT.md` 为准。

## 0. 范围

做：

1. **数学库**（`quartz_align_math`）新增运控平台构型的严格正逆解（纯 C++ 标准库，返回 `AlignStatus`）：
   - **UVW**：三种构型 X1X2Y / XY1Y2 / X1X2Y1Y2 × 两种滑块（固定滑块 = BV 缺省 / 移动滑块）；每根轴的连接点与方向 σ；照 BV 约定（方向换算、π̃ = 3.14159265、轴序）；
   - **θXY**（θ 转台在下、XY 在上）：严格解，没有奇点；
   - 逆解（位姿 → 轴）、正解（轴 → 位姿：无实根、增根、四轴读数矛盾一律报错且不写输出——BV X-06 是静默不写）、轴增量（两次逆解相减）、奇点防护（UVW 超出允许转角报错——BV X-05 没有防护）。
   - 验收：§2.2 与 BV 02 §2.8.4 的 10 组测试向量逐位（1e-6）、增量例、往返 < 1e-9。
2. **架构照 BV**（02 §2.2.6、§2.8.4）：**逻辑平台恒为 XYD，物理平台只在运动输出那一层换算**。像素 → 世界、补偿、求解、判定、标定走位、a0、Q 全在**虚拟 XYD 空间**（平台坐标：X 右、Y 下、D 顺时针，mm / 度）；UVW / θXY 工位的逻辑轴向固定 (+1, +1, +1)、直接驱动，物理方向全在 σ / 物理轴向里。
3. **装配引擎接线**：
   - 工位定义 `platform.type` 收 `"XYD"` / `"UVW"` / `"DXY"`（θXY）；
   - 运动输出分两层：**实轴驱动** `IAsmAxisDrive`（仿真平台 1–4 根轴、PLC 3 / 4 根轴）+ **平台换算** `AsmStageMotion`（实现 `IAsmMotion`：下发前逆解、读轴后正解）；**XYθ 不经换算**，老路径逐字节不变；
   - PLC 通用映射加第 4 轴扩展字（B+48..53，只在四轴时用，0..47 的老布局不动）；
   - 运动输出节点、闭环对位节点加**实轴字段**（实轴目标、实轴增量、轴名）；PLC「计算 / 全流程」回复写实轴；
   - 标定走位：虚拟 XYD 的 12 点 / 求精 3 点照旧生成，经换算逐点逆解成实轴下发；
   - 虚拟场景：仿真平台存实轴，到位后正解成虚拟位姿再画。
4. **界面**：向导第 1 步「UVW 模组」「θXY 模组」可选，UVW 带构型、滑块、连接点、σ、允许转角；看板运动输出按实轴列（X1 / X2 / Y …）。

不做（记明白）：

- **缺轴平台**（XY / X / Y / XD / YD）与**分体平台**（XDPY / XDPY1 / XYPD）：它们改的不是运动学，而是求解（只平移、θ 只记账）、标定（10 / 6 / 4 点、没有旋转中心）与清零规则 Z——BV 逻辑平台的语义。随 BV 兼容线、或现场真有这种平台时再做（裁定 Q4-R6）。
- **BV 兼容线**（AlignEngine / BvLink）里的 UVW 中间平台：数学库开放后它直接调；BV 寄存器（B+64..70、单字模式 B+26..32）、X / Y 指数整数化、四轴镜像增量式 ∓2ΔY0 − ΔY1 随兼容线做。
- 机械手（Q9）、随动安装（Q10）、EWMA（Q7）。

## 1. 数学（`src/01视觉内核/对位/数学/AlignStage.h/.cpp`）

### 1.1 类型

```cpp
inline constexpr int kStageAxisMax = 4;                    // 实轴最多 4 根（X1X2Y1Y2）
inline constexpr double kPiBv = 3.14159265;                // BV vsUVW 的截断 π（正逆一致，只用于 UVW）
struct AxisVec { int nCount = 0; std::array<double, kStageAxisMax> arrV{}; };   // 实轴读数 / 指令（mm；θXY 的 θ 轴为度）
enum class StageKind : int { Xyd = 0, Uvw = 1, Dxy = 2 };   // 运控平台构型（XYθ / UVW / θXY）
enum class UvwLayout : int { X1X2Y = 1, XY1Y2 = 2, X1X2Y1Y2 = 14 };   // 整数值 = BV PlatformType
enum class UvwSlider : int { Fixed = 0, Moving = 1 };                 // 整数值 = BV SliderType
struct UvwAxis { Vec2 vLink; int nSigma = 1; };   // 连接点（mm，相对旋转中心，按算法方向 Y 向上，BV 口径不翻）+ 方向 σ
struct UvwParam {
    UvwLayout eLayout = UvwLayout::X1X2Y;
    UvwSlider eSlider = UvwSlider::Fixed;
    std::array<UvwAxis, kStageAxisMax> arrAxis;   // 轴序见下；缺省 = BV 缺省连接点
    double dMaxDeg = 10.0;    // 允许转角（奇点防护，(0, 45]）
    double dAgreeMm = 0.05;   // 四轴读数允许的矛盾（(0, 10]，只四轴用）
};
struct StageParam { StageKind eKind = StageKind::Xyd; UvwParam uvw; AxisSign dxySign; };   // dxySign：θXY 的物理轴向（口径同 XYD）
```

- **轴序**（= BV PLC 字段顺序）：X1X2Y = [X1, X2, Y]；XY1Y2 = [X, Y1, Y2]；X1X2Y1Y2 = [X1, X2, Y1, Y2]；θXY = [X, Y, θ]；XYθ = [X, Y, D]。
- **缺省连接点**（BV vsUVW.h）：X1X2Y：X1(67.5, −57)、X2(67.5, 57)、Y(−57, 67.5)；XY1Y2：X(70, −78.5)、Y1(−78.5, 79)、Y2(78.5, 79)；X1X2Y1Y2：X1(67.5, −57)、X2(−67.5, 57)、Y1(57, 67.5)、Y2(−57, −67.5)。
- `uvwDefaultParam(layout)`、`stageAxisCount(param)`、`stageAxisNames(param)`（"X1"、"X2"、"Y" …，数据不翻译）、`validateStageParam(param)`。

### 1.2 UVW

- **方向**：输入输出的位姿 `Pose` 是平台坐标（X 右、Y 下、D 顺时针，mm / 度）= BV 标准方向。入口 x = X0、y = −Y0、θ = −D0·π̃/180；出口反做。
- **逆解**：

  | 滑块 | X 类轴 | Y 类轴 |
  |---|---|---|
  | 移动（转动副在台面上） | u = (c−1)·ax − s·ay + x | w = s·ax + (c−1)·ay + y |
  | 固定（转动副在滑座上，BV 缺省） | u = k·ax − t·ay + t·y + x | w = t·ax + k·ay − t·x + y |

  c、s、t = cosθ、sinθ、tanθ，k = secθ − 1；最后乘 σ。|D0| > dMaxDeg → `OutOfRange`，不写输出。
- **正解**：开头乘 σ；两根同类轴之差定 θ。把 Y 类对写成 X 类的形状（(P, Q) = (ΔA, ΔB) 对 X 类、(ΔB, −ΔA) 对 Y 类，ΔA / ΔB 为两连接点 x / y 之差，d 为两读数之差），统一解
  - 移动滑块：P·cosθ − Q·sinθ = d + P —— R = √(P² + Q²)，|d + P| > R 无实根；
  - 固定滑块：P·secθ − Q·tanθ = d + P —— P = 0 时 tanθ = −d / Q；否则平方成 (P² − Q²)t² − 2(d+P)Q·t + P² − (d+P)² = 0（P² = Q² 时退成一次）；判别式 < 0 无实根；
  - 无实根 → `NoSolution`；平方引入的增根代回原式剔掉；剩下的取 |θ| 最小（BV「取绝对值小者」）；|θ| > dMaxDeg → `OutOfRange`。
  - x、y：所有 X 类轴、所有 Y 类轴各给一个方程（系数相同），各取平均即最小二乘——三轴时与 BV 用一根 X 类 + 一根 Y 类等价；固定滑块 x = (A − tB)/(1 + t²)、y = (B + tA)/(1 + t²)。
  - 四轴：再逆解回去核四根读数，差 > dAgreeMm → `Inconsistent`（BV 的 Y2 完全不参与，读数矛盾看不出来）。
- **轴增量**：`stageIncrement(param, poseEnd, poseDelta)` = IK(P_end) − IK(P_end − Δ)（两次逆解相减，不对偏差直接逆解）。
- **参数校验**：连接点有限；σ ∈ {±1}；同类两根轴的连接点不能重合到定不出 θ（R ≈ 0 / P、Q 同为 0）；dMaxDeg ∈ (0, 45]；dAgreeMm ∈ (0, 10]。

### 1.3 θXY（θ 在下、XY 在上）

- 推导：转台中心 O 固定；工作台点 q 在基座里 = R(θ)(q + 轴平移) = R(θ)q + R(θ)·轴平移；与虚拟 XYD「绕 O 转 θ 再平移 (x, y)」对上要 (x, y) = R(θ)·轴平移。
- 平台坐标是左手系（Y 下、D 顺时针），旋转矩阵写法与右手系逆时针相同，直接在平台坐标算：**逆解** (Xp, Yp) = R(−D)·(x, y)，Dp = D；轴量 = s ⊙ (Xp, Yp, Dp)。**正解**反做。没有奇点，不设允许转角（转台可以大角度）。
- 轴向 s 的口径与 XYθ 相同（平台量 = s ⊙ 轴量），向导用同一组「X / Y / θ ±」按钮。

### 1.4 统一入口与状态码

- `stageInverse(StageParam, Pose, AxisVec*)`、`stageForward(StageParam, AxisVec, Pose*)`、`stageIncrement(StageParam, Pose end, Pose delta, AxisVec*)`；XYθ 原样（3 根，D 原样）。
- `AlignStatus` 末尾追加 `NoSolution = 8`（正解无实根：读数与机构参数对不上）、`Inconsistent = 9`（四轴读数互相矛盾）；四处穷举 switch（AsmCalibCore、AsmPipeline、BvLink、AlignEngineCalib）补上。

## 2. 装配

### 2.1 工位定义（`AssemblyDef`）

- 新字段 `align::StageParam stage`。JSON（`platform` 对象）：
  - XYθ：`{"type":"XYD","signX":1,"signY":-1,"signD":-1}`——不变，老文件写回逐字节不变；
  - UVW：`{"type":"UVW","layout":"X1X2Y","slider":"fixed","axes":[{"x":67.5,"y":-57,"sigma":1},…],"maxDeg":10,"agreeMm":0.05}`；
  - θXY：`{"type":"DXY","signX":1,"signY":-1,"signD":-1}`（物理轴向）。
- 读入 UVW / θXY：`stage` 记物理构型；逻辑 `platform` = XYD、轴向 (+1, +1, +1)、直接驱动。`validate`：UVW / θXY 时逻辑轴向必须全 +1、直接驱动（直线驱动只对 XYθ 有意义）；UVW 参数按 §1.2 校验，错误点名到轴。

### 2.2 运动输出

- `IAsmAxisDrive`（新）：`axisCount()`、`moveAxes(AxisVec, 超时, 停止旗, …)`、`readAxes(AxisVec*)`。
- `AsmSimStage`：内部存 `AxisVec`（XYθ 3 根，逐轴 axis += gain·(target − axis)，数值与原来逐位相同）；走到率在**实轴空间**插值；到位回调交实轴。起始 `axisStart` 照旧是虚拟位姿，UVW / θXY 由组合根逆解成实轴。同时实现 `IAsmMotion`（XYθ 直接用）与 `IAsmAxisDrive`。
- `AsmPlcMotion`：轴数 3 / 4；第 4 轴：当前 B+48..49、下发目标 B+52..53（四相握手不变）。
- `AsmStageMotion`（新，`IAsmMotion`）：`moveAbsolute(虚拟)` = 逆解 → `moveAxes`；`currentAxis` = `readAxes` → 正解。失败点名（「UVW 逆解：目标转角 1.20° 超出允许的 ±1.00°」「UVW 正解无解：X1、X2 读数之差超出机构几何」「四轴读数矛盾：Y2 差 0.080 mm」）。读轴失败 → 拍照失败（现有路径，AsmStepCore.cpp:57-64），不会拿 0 当轴位。
- 组合根（`AssemblyAssembler`）：XYθ 照旧直接接；UVW / θXY 包一层 `AsmStageMotion`。

### 2.3 计算输出与 PLC 回复

- 运动输出节点加字段：`stageAxis1..4`（实轴目标 = IK(A)）、`stageInc1..4`（实轴增量 = IK(A) − IK(a0)）、`stageAxes`（轴名，逗号分隔）、`stageAxisCount`。XYθ 时实轴 = 虚拟轴（X / Y / D），字段照样写。逆解失败（转角超出允许）→ **判 NG，错误码 8 超限**（「平台转不到」），不新开错误码（裁定 Q4-R5）。
- 闭环对位节点同加 `stageAxis1..4`（最后一次下发的实轴）。
- 中枢：`AsmCompletion` 加实轴（含第 4 轴）；回复按实轴写 B+20..25，第 4 轴写 B+50..51。
- 重放（`AsmReplay`）同步字段。

### 2.4 标定

- 走位与求精照旧在虚拟 XYD 生成（逻辑轴向 +1：虚拟步长 = 平台位移），经 `AsmStageMotion` 逐点逆解下发；Q = 虚拟基准位姿（基准实轴的正解）。
- BV 四轴在第 9、10 点先回第 0 点再转：我们下发绝对位、四轴逐轴逆解、任一位姿直达，**不照搬**（裁定 Q4-R7）。

### 2.5 虚拟场景

- UVW / θXY：场景用逻辑轴向 (+1, +1, +1)；仿真到位回调交实轴 → 组合根正解成虚拟位姿 → `renderAt`。

## 3. 界面

- **向导第 1 步**：平台选项「XYθ 模组」「UVW 模组」「θXY 模组」「机械手（Q9，灰）」。
  - UVW：构型下拉（X1X2Y / XY1Y2 / X1X2Y1Y2）、滑块下拉（固定 / 移动）、轴表（轴名、连接点 x / y mm、方向 ±）、允许转角（°）；换构型时连接点回 BV 缺省；表下一行小字「连接点相对旋转中心、Y 向上（BV 口径）」。
  - θXY：X / Y / θ 三颗方向按钮（同 XYθ）。
- `AsmCreate` 的合并 / 比较 / 审计带上构型与参数（审计一句话：「平台 UVW(X1X2Y 固定滑块 允许 ±10°)」）。
- **看板运动输出**：按实轴列「轴名 · 实轴目标 · 本次增量」（目标 = IK(A)，增量 = IK(A) − IK(当前虚拟位姿)）；逆解失败一行写原因；脚注照旧。

## 4. 用例

- 数学：10 组测试向量与增量例；σ = −1 一组（逐轴取反）；往返（三构型 × 两滑块 × 随机位姿；一般连接点走一元二次那支）；θXY 往返与一组手算；奇点（逆解 |θ| > 允许转角）；正解无实根；增根剔除；四轴矛盾；参数非法；XYθ 原样。
- 定义：UVW / θXY 往返；老 XYD 文件写回逐字节不变；validate 点名；读入后逻辑轴向强制 +1。
- 运动：仿真 4 轴走到率；PLC 4 轴握手（第 4 轴写在 B+52、读 B+48）；换算层下发 / 读回 / 失败点名。
- 端到端：UVW 仿真平台（三构型各一）全流程闭环收敛（N = 2 图像级）；标定（UVW 仿真走位 → 九点 H 与旋转中心与同场景 XYθ 一致）；PLC「计算」回复写实轴（含第 4 轴）；θXY 全流程。
- 界面：向导选 UVW 建工位（子进程场景、截图）；看板 UVW 行。
- XYθ 回归：TestAsmVsAlignEngine 逐位不变；「非 XYD 被拒」的锚点翻成「UVW / θXY 收下」。

## 5. 裁定（开工前定的，执行中新增的记台账）

- **Q4-R1** 照 BV：逻辑平台 XYD + 物理平台在运动输出层换算；计算链与标定不分平台。代价：计算链的「轴位」在 UVW / θXY 下是虚拟位姿，看实轴要看新加的实轴字段。
- **Q4-R2** UVW / θXY 的逻辑轴向固定 +1，物理方向全在 σ（UVW）/ 物理轴向（θXY）。代价：从 XYθ 改成 UVW 时原来的轴向不带过去（物理方向要重设）。
- **Q4-R3** BV 正解静默不写输出（X-06）改报错；奇点防护（X-05）加允许转角，缺省 10°。代价：转角真超过 10° 的现场要先把允许转角调大。
- **Q4-R4** 四轴正解的 x、y 用全部四轴最小二乘、再核一致性（BV 只用三轴、Y2 不参与）。代价：四轴读数有毫米级矛盾时我们拍照失败，BV 照算（拿错位姿）。
- **Q4-R5** 逆解失败在运动输出节点判 NG（错误码 8 超限），不新开错误码。代价：PLC 只看码分不清「超限位」与「转不到」，原因在界面与日志。
- **Q4-R6** 缺轴 / 分体平台不在 Q4（见 §0）。代价：XY 只平移等平台要等 BV 兼容线或现场需要。
- **Q4-R7** 四轴标定第 9、10 点不先回基准。代价：现场四轴台若对合成运动敏感，到时加「先回基准」开关。
- **Q4-R8** PLC 第 4 轴放扩展字 B+48..53（不动 0..47）。代价：四轴现场的 PLC 程序要多映射 6 个字。
- **Q4-R9** θXY 的轴向口径同 XYθ（平台量 = s ⊙ 轴量）；UVW 照 BV（σ 乘在算法方向、连接点 Y 向上）。代价：两种口径并存，向导分别说明。
- **Q4-R10** π：UVW 用 BV 截断值 3.14159265（与 BV 逐位一致），θXY 用 kPi。代价：无（差 1e-9 量级）。
