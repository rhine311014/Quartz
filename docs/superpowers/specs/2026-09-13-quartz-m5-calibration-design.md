# Quartz M5 标定与物理单位 — 设计规格

> 立项：2026-09-13 · 负责线：高精度标定 / 计量（Calibration Engineer / Metrology Specialist）
> 对应总体计划 `docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md` §M5（A-19 / O-10，缺口存档均标 **P0**）
> 前置：无（只动 `05像素转物理/`、`01视觉内核` 的标定两对文件、`src/tests/`，可与 M1–M4 并行）

---

## 0. 用户口径与本规格自定的缺省

用户 2026-09-11 21:47 给的角色原话：**「利用高精密陶瓷或石英标定板（带有芯片级微观图案），开发针对非线性畸变、
相机倾斜、镜片瑕疵的超高精度校正矩阵，将像素完美转化为实际的微米单位。」**

用户 09-13「开始开发」时未回四个待定项，本规格按半导体口径自定缺省，逐条标注，**用户改哪条我改哪条**：

| # | 待定项 | 本规格缺省 | 理由 |
|---|---|---|---|
| ① | 标定板类型 | HALCON 标准圆点板（`.descr` v2 / `.cpd` v3），本机 `%HALCONROOT%\calib\` 已有 **`caltab_650um.descr`**（板宽 650 µm、点间距 140 µm、点半径 50 µm）与 `caltab_2500um.descr` | 这两块正是芯片级微观图案的量级，可直接当半导体基线；自定义陶瓷/石英板图案要么改写 `.descr`（几何同构，本方案已支持），要么自研提取器（**不在本阶段**，见 §7） |
| ② | 镜头模型 | **十四种面阵型号全开**，缺省 `area_scan_division` | 逐条核对 HALCON 26.05 文档得到的面阵全集（§2.3）。半导体常用的「物侧远心 + 像面倾斜」`area_scan_tilt_object_side_telecentric_*` **存在**，是本线的重点型号 |
| ③ | 精度口径 | ABI 与标定文件一律 **mm**；节点输出单位可选 `mm` / `µm`，缺省 **µm** | 一个接口只留一种单位，换算只发生在最外层。命名 `mmPerPixel` 沿用既有 ABI，不改名 |
| ④ | 开工时机 | 现在并行开 | M5 核心不依赖 M1–M4；`RunContext::pCalib` 的注入点由架构线接，节点侧设计成「注入了就用、没注入就自己读文件」，两种都能跑 |

## 1. 要解决的问题

现状（09-13 核实）：**标定能力为零**。`abi/ICalibView.h` 有三个纯虚函数但零实现；`RunContext::pCalib`
全仓无赋值点；`StationDef::strCalibration` 读得进存得出却无消费者；`05像素转物理/` 与 `09界面/标定页/`
是空目录；八个测量算子的检查项单位**全是 `px`**。

于是软件目前**不能交付任何测量类项目**——现场要的是「这个孔 249.8 µm 合不合格」，不是「这个孔 41.6 px」。

## 2. 标定模型

### 2.1 三种模式（由现场条件决定用哪种，不是精度档位）

| 模式 | 输入 | 数学 | 能纠正什么 | 典型场合 |
|---|---|---|---|---|
| `scale` | 一段已知长度 + 它的像素长度 | 单一比例 mm/px | **只有**比例。畸变、倾斜、透视一概不管 | 远心镜头 + 正对 + 小视场，或只要个粗略读数 |
| `nPoint` | N 组「像素点 ↔ 世界点」（N≥3 仿射 / N≥4 投影） | `vector_to_hom_mat2d` / `hom_vector_to_proj_hom_mat2d` | 比例 + 旋转 + 剪切 + 各向异性；投影另加**平面透视**（相机没正对工件） | 九点走位标定（机械手/平台带着标记走 N 个已知坐标） |
| `plate` | 标定板多姿态图（≥3 张，推荐 10–15 张） | `calibrate_cameras` → 内参 + 位姿；`image_points_to_world_plane` | **全部**：径向/切向非线性畸变、镜头倾斜（Scheimpflug）、远心/超远心、透视 | 半导体微米级测量的**唯一**正解 |

用户要的「非线性畸变 + 相机倾斜 + 镜片瑕疵」只有 `plate` 能给。前两种保留，是因为现场大量工位并不需要
（且没有板），强迫所有人拍 15 张板图是把软件做窄。

### 2.2 为什么仿射矩阵不够 — 本规格最要紧的一条

既有 `ICalibView::worldFromPixel()` 返回 `HHomMat2D`，是 **2×3 仿射**。仿射只能表达比例、旋转、平移、剪切，
**装不下**径向畸变（`r` 的偶次项）与倾斜带来的透视项。拿它去承载 `plate` 模式，等于把标定结果先压扁成
一阶近似再交给下游——微米级要求下这是自欺。

因此本规格在 `ICalibView` **尾部追加点级映射**（§3.1）。`worldFromPixel()` **保留不动**，语义改为
「**一阶近似**，只给需要一个矩阵的旧调用方（如叠加层预览）用」，并由新增的 `nonlinear()` 明说它是不是近似。

### 2.3 镜头模型（逐条核对 HALCON 26.05 文档 `doc/html/reference/operators/toc_calibration.html`）

面阵共 **14 种**，全部支持。线扫另有 4 种（`line_scan_*`），与面阵不同构，不在本阶段。

| 型号 | 首参 | 畸变 | 倾斜 |
|---|---|---|---|
| `area_scan_division` / `_polynomial` | 焦距 | κ / K1K2K3P1P2 | 无 |
| `area_scan_telecentric_division` / `_polynomial` | **放大倍率** | 同上 | 无 |
| `area_scan_tilt_division` / `_polynomial` | 焦距 | 同上 | `ImagePlaneDist` `Tilt` `Rot` |
| `area_scan_tilt_object_side_telecentric_division` / `_polynomial` | **放大倍率** | 同上 | `ImagePlaneDist` `Tilt` `Rot` |
| `area_scan_tilt_bilateral_telecentric_division` / `_polynomial` | **放大倍率** | 同上 | `Tilt` `Rot`（无 `ImagePlaneDist`） |
| `area_scan_tilt_image_side_telecentric_division` / `_polynomial` | 焦距 | 同上 | `Tilt` `Rot`（无 `ImagePlaneDist`） |
| `area_scan_hypercentric_division` / `_polynomial` | 焦距 | 同上 | 无 |

**三条容易记错、代码里也写了的**：

1. 现行内参 tuple 的**第一元是型号字符串**，其后才是数值。不带型号的老形式仍被 HALCON 接受，
   但 `area_scan_division` 与 `area_scan_telecentric_division` 都是 8 个数、长度相同，存进文件读回来
   就分不清是哪种。本项目统一用带型号的形式，`CalibPlateData` 里型号与数值分开存。
2. **远心与倾斜可以组合**（`tilt_object_side_telecentric` / `tilt_bilateral_telecentric`），
   而那正是半导体高精度测量最常用的一档。不要按「二选一」设计界面。
3. 各型号的参数**个数与顺序都不同**（8 到 15 个数）。硬编码某一种型号的下标是本模块最容易埋的雷
   ——换型号后 `Cx` 的位置被 `Tilt` 占了，程序照跑、读数静默地错。所以代码里用**槽位表**
   （`calibCamParSlots`）：校验长度、拼起始值、将来向导按名字填参数，都走同一份数据，加型号只加一行。

起始内参由现场三个数推出，不让用户填一串陌生数字：**焦距（或放大倍率）· 像元尺寸 · 图像宽高**。
主点起始取图心，畸变系数起始取 0，`ImagePlaneDist` 起始取焦距，`Tilt`/`Rot` 起始取 0。

### 2.4 世界坐标原点

`calibrate_cameras` 给的位姿以**标定板自身**为原点。生产要的是「工件坐标」，所以支持
`set_origin_pose(dx, dy, dz)` 把原点挪到用户指定处（缺省不挪）。这是标定文件里的一个字段，不是运行期参数。

## 3. 契约

### 3.1 `abi/ICalibView.h` 尾追（ABI 变更）

既有三个纯虚函数**一个不动**，尾部追加：

```cpp
virtual bool   nonlinear() const = 0;                                   // worldFromPixel() 是否只是一阶近似
virtual bool   pixelToWorldMm(double r, double c, double* pX, double* pY) const = 0;
virtual bool   worldMmToPixel(double x, double y, double* pR, double* pC) const = 0;
virtual double lengthMmAt(double r, double c, double dLenPx, double dDirRad) const = 0;
virtual double areaMm2At (double r, double c, double dAreaPx2) const = 0;
```

**安全性论证**（这条要给架构线看）：追加虚函数改的是 vtable **尾部**。既有三个函数的槽位序号不变，
仓库内**零个**算子调用过 `ICalibView`，且新槽位老插件根本不知道其存在、无法调用。头文件原注释
「新虚函数只准追加在末尾」正是为此写的，故 **`kAbiVersion` 不动**（保持 2）。若架构线判定要升版，
改一个常量即可，本线无异议。

### 3.2 标定文件 `<工位>.calib.json`

由 `StationDef::strCalibration` 指向（该字段已存在、已能读写，本阶段起有消费者）。相对路径按
`abi::resolveRecipePath` 相对 `recipes/` 解析。全文单位 **mm**。`load(save())` 恒等有单测钉住。

### 3.3 结果表与检查项

`PixelToPhysical` 节点输出 `value`（物理量）、`x` / `y`（世界坐标）、`mmPerPixel`、`unit`，以及标准的
`ok` / `items` / `overlay`。检查项 `strUnit` 写 `mm` 或 `um`，判定上下限就按物理单位填——这就是
「判定页可选按 mm 定上下限」在算子侧的落法。

八个测量算子自身改出 `valueMm` 需要 `RunContext::pCalib` 注入（架构线的 `StationRunner`），
**不在本阶段**（§7）；本阶段用 `PixelToPhysical` 节点承接，现场把它挂在测量节点后面即可拿到物理量。

## 4. 精度指标与无硬件验证

全部判据用 HALCON 自带资产与合成数据，**不需要任何相机或真板**。

| 判据 | 做法 | 门槛 |
|---|---|---|
| 标定板重投影误差 | `%HALCONEXAMPLES%\images\calib\calib_distorted_01..10.png` 跑 `calibrate_cameras` | RMS **< 0.05 px**（计划原文） |
| 九点仿射往返 | 合成一组点，正映射再反映射 | 往返误差 **< 1e-6 px** |
| 投影模式优于仿射 | 同一组带透视的点，两种解法比残差 | 投影残差显著低于仿射 |
| **非线性确实被纠正** | 用标定出的内参把畸变图上的点映到世界平面，量已知的板上点间距 | 与真值 140 µm 的偏差 **< 1 µm**；并与「只用仿射」的对照拉开差距 |
| 单位换算 | mm ↔ µm 往返 | 精确到浮点 |
| `load(save())` | 三种模式各存读一轮 | 逐字段相等 |

**关键一条是「与仿射的对照」**：只报「我算出来 0.05 px」证明不了模型有用，必须证明**换成仿射就明显更差**，
否则这一整套非线性机制可能根本没生效而没人看得出来。

## 5. 交付物与分期

| 期 | 内容 | 文件 | 状态 |
|---|---|---|---|
| **P1** | `ICalibView` 尾追；`CalibTable`（三模式承载 + calib.json 读写 + 正反映射 + 局部长度/面积换算） | `abi/ICalibView.h`、`01视觉内核/CalibTable.h/.cpp`、`TestCalibTable.cpp` | ✅ 2026-09-13 |
| **P2** | `CalibSolver`（`scale` / `nPoint` 解析解 + `plate` 走 HALCON 十四种面阵镜头模型 + 残差报告） | `01视觉内核/CalibSolver.h/.cpp`、`TestCalibSolver.cpp` | ✅ 2026-09-13 |
| **P3** | `PixelToPhysical` 节点（五种换算形状）+ 工具目录登记 | `06检测工具/05像素转物理/`、`TestPixelToPhysical.cpp`、`ToolCatalog.cpp` | ✅ 2026-09-13 |

### 5.1 执行后记 — 实测结果（2026-09-13）

用 HALCON 自带的 `calib_distorted_01..12` + `caltab_100mm.descr`，起始参数抄自 MVTec 例程
`calibrate_cameras_precision.hdev`（焦距 5 mm、像元 9.3 µm）。全量回归 **371 passed / 0 failed**
（12503 断言，其中本切片新增 22 用例 / 485 断言），零警告。

| 项 | 实测 | §4 的门槛 |
|---|---|---|
| 多项式模型 HALCON 重投影误差 | **0.0398 px** | < 0.05 px ✅ |
| 参考姿态回算残差（最终落盘模型） | 0.0273 px / **0.0125 mm** | — |
| 除式模型同批图 | 0.307 px | 见下 |
| 畸变模型 vs 仿射（整幅图偏差 / 模型自身残差） | 1.11 mm / 0.0125 mm ≈ **88 倍** | 显著优于 ✅ |
| 节点精确档 vs 近似档（角落 100 px 段） | 28.12 vs 27.75 mm，**差 1.32%** | 有分辨力 ✅ |

**三条与规格预期不同、值得记下来的**：

1. **计划原写的「标定误差 < 0.05 px」只有多项式模型达得到**。同一批图用除式模型是 0.307 px，
   差 7.7 倍。这批图畸变很强，单参数 κ 装不下。结论：**镜头模型选得对不对，比标定拍多少张图更要命**，
   这一条已固化成 `TestCalibSolver` 的一个用例，也是标定向导要给现场的选型提示。
2. **「非线性残差沿半径单调增」是错的**。第一版把判据写成「外圈偏差 > 内圈 ×3」，实测恰好相反
   （内圈 0.81 mm、外圈 0.50 mm）——整幅图上的最小二乘仿射会在中心与边缘之间折中，扣掉它之后的
   残差沿半径**非单调**。判据改成不依赖形状的两条：偏差**矢量**的均值远小于偏差**大小**的均方根
   （径向场自相抵消 ⇒ 不是刚性错位），且场内最大值远大于最小值（⇒ 不是常量）。
3. **近似档在长距离上反而不明显**：横跨全图的长对角线，精确与近似只差 0.66%（中心与边缘的偏差
   互相抵消），角落上的 100 px 短段却差 1.32%。所以近似档真正坑人的场景是**小尺寸、偏离视场中心**
   的量测——正是半导体的典型工况。这条写进了节点参数的提示文本。

## 6. 学基恩士/竞品的具体点

- **基恩士**：标定是向导里的一步，不是一个要填内参的对话框——所以本规格把现场输入压到
  「焦距 / 像元尺寸 / 图像宽高」三个看得懂的数，其余全部由求解器给起始值。
- **灵闪 IntelliBlink**（缺口存档里标定最全的一家）：四点 / 九点 / 棋盘格 / 分散式 XY / 自定义矩阵 / 畸变 / 广角。
  本规格的 `scale` / `nPoint`(仿射|投影) / `plate`(八种镜头模型) 覆盖其中除「分散式 XY 缩放」外全部；
  分散式 XY 是 `nPoint` 仿射的特例（各向异性缩放本来就在仿射里）。
- **康耐视 / 海康**：标定结果随方案存储并可校验 → 本规格的残差字段与 §4 的对照判据。

## 7. 不在本阶段

1. **标定页向导界面**（M5-T2 / O-10）：Widget 归 UI 会话。本线出模型、求解器与残差，向导消费它们。
2. ~~**`RunContext::pCalib` 注入**~~ → **执行期已做**：`StationRunner` 构造时按 `StationDef::calibration`
   加载 `CalibTable`，`runOne` 注入 `rc.pCalib`，并给界面留了 `calibration()`。没动
   `SolutionAssembler`——工位自己按定义加载即可，装配器不必参与，也就不必碰架构线正在改的那个文件。
   **标定不做热更新**：换标定等于换测量口径，必须整方案重载，否则前后两批件的读数不可比。
3. **八个测量算子直接出 `valueMm`**：现在要物理量得在测量节点后面挂一个 `PixelToPhysical`。
   让卡尺/找圆自己出 `valueMm` 需要改它们的输出字段与判定页，属另一个切片。
4. **手眼标定 A-45**（`calibrate_hand_eye`）：需要机械坐标通道（驱动通讯线），排 M9 之后。
5. **整图畸变校正出图**：`gen_image_to_world_plane_map` + `map_image`。`22几何校正` 节点已由算法线做完，
   本线只提供参数，不重复造一个出图节点。
6. **自定义陶瓷/石英板的图案提取器**：若用户的板不是圆点阵，需要另写提取器（角点/十字/芯片图案），
   单独立切片。本阶段的 `plate` 走 HALCON `find_calib_object`，接受任何符合 `.descr`/`.cpd` 的圆点板。
7. **线扫标定**：`line_scan` 型号与面阵不同构，另立。
