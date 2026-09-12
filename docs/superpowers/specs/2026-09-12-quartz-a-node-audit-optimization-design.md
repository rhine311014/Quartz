# Quartz A 系列：现有节点审查与优化（A1–A4）

> 日期：2026-09-12　基线：`main` @ `8407365`（T2 P1 已推送）
> 会话角色：2D/3D 精密几何算法 + 图像预处理/加速（用户 09-11、09-12 两次定义）
> 授权：用户 09-12 22:21「全做」——四个切片全做，两条行为变更（插值缺省、找圆半径偏差）均接受
> 领地：`src/06检测工具/**`（含 `02形状匹配`，用户 09-12 明确划入本会话）、`src/01视觉内核/abi/` 只读为主

**Goal:** 在开新算子之前，先把现有 13 个算子的**亚像素精度**、**大图性能**与**已知缺陷**收口，并立起两样地基：公共辅助头 `ToolHelpers.h` 与运行时 SIMD 三档分发骨架。之后 M2/M6 的新算子直接长在这套地基上。

**Spec 依据：** 本文件 §1 的实测数据（2026-09-12 用一次性 HALCON 基准程序在本机 HALCON 26.05 上测得，程序按 `.tmp_test/` 规则跑完即删）。

---

## 1. 实测基线（改动前）

### 1.1 亚像素精度

合成图 400×400，阶跃边与圆盘按 16 子采样做面积积分，高斯点扩散 σ=0.8 px，灰度 40 对 220，八个亚像素相位（0.00 … 0.87）。

| 场景 | 平均偏差 | 最坏 | 判断 |
|---|---|---|---|
| 卡尺 `measure_pos` ROI 不旋转，无噪声 | 0.014 px | 0.029 px | 优于 1/30 px |
| 卡尺 ROI 旋转 0.3 rad，**最近邻**（当前缺省） | **0.120 px** | 0.206 px | 劣于 1/5 px |
| 卡尺 ROI 旋转 0.3 rad，双线性 | 0.005 px | 0.012 px | 优于 1/80 px |
| 卡尺 ROI 旋转 0.3 rad，双三次 | 0.008 px | 0.015 px | 不如双线性 |
| 找圆 metrology 圆心 | 0.005 – 0.040 px | — | 可接受 |
| 找圆 metrology **半径** | **恒偏小 0.081 px** | — | 系统偏差，直径差 0.16 px |
| 拟合直线 metrology 位置 | 偏小 0.023 – 0.029 px | — | 系统偏差，量级小一半 |

**关键结论 1：** ROI 一带旋转，最近邻插值把偏差放大约 23 倍。位置修正（M2-T1 Fixture）几乎必带旋转，所以现场跑的就是最差那一档。

**关键结论 2：** 找圆半径偏差与量测点数（30/100）和噪声（0/3/8 灰度）都无关，稳定在 −0.081 px，是**系统性**的，不是随机误差。拟合直线同方向偏小但只有一半量级。两者都指向边缘定位在「亮暗跳变」上的一致偏置，需单独定位（见 A2-T3）。

### 1.2 噪声下的重复性

同一真值 x0=200.37，30 帧不同噪声种子。

| 噪声 σ（灰度） | 平滑 σ=1.0 | 平滑 σ=2.0 |
|---|---|---|
| 3 | bias −0.024 px, std 0.010 px | bias −0.010 px, std 0.008 px |
| 8 | bias −0.026 px, std 0.027 px | bias −0.011 px, std 0.021 px |

加大平滑 σ 同时改善 bias 与 std，代价是分辨不开靠得很近的两条边。缺省 σ=1.0 保持不变，但提示文案要写清这个权衡（A2-T4）。

### 1.3 耗时

单位微秒，取 300 次（卡尺）/ 60 次（metrology）的中位数。2048² 与 5120² 结果一致（卡尺与 metrology 的成本只跟 ROI 走，与图幅无关）。

| 卡尺操作 | 最近邻 | 双线性 | 双三次 |
|---|---|---|---|
| 每帧 `gen_measure_rectangle2` 重建句柄 | 6.9 | **65.1** | 104.4 |
| `measure_pairs` 本身 | 2.9 | 6.1 | 10.6 |
| 复用句柄 + `translate_measure` + 量测 | 4.0 | **7.9** | 14.5 |

**关键结论 3：** 换到双线性后，每帧重建句柄的开销是实际测量的 **10 倍**。改成复用加 `translate_measure` 后单个卡尺 7.9 μs，比现在的最近邻路径（6.9 + 2.9 = 9.8 μs）**还快**。精度与性能在这里是同一处修改。

| metrology 场景 | 现状 clear+add+apply | align+apply |
|---|---|---|
| 圆 num=30 len1=20 | 72 | 82 |
| 圆 num=30 len1=40 | 137 | 130 |
| 圆 num=100 len1=20 | 207 | 210 |
| 圆 num=100 len1=40 | 390 | 399 |
| 直线 num=30 | 51 | 47 |

**关键结论 4（负面结果）：** 总体计划 T2 P2 里的「metrology 对象复用（`align_metrology_model`）」**实测没有收益**，四档里两档更慢。成本在 `apply` 本身（42–154 μs）与 `add` 本身（30–244 μs），`align` 换不掉任何一项。该条从计划里划掉，改为 A3-T4 的「按 ROI 未变时跳过 add」另行验证。

---

## 2. 切片划分

### A1 正确性收口

| 任务 | 内容 | 文件 |
|---|---|---|
| A1-T1 | 图像源来源切换不失效缓存 → 空列表取模**除零**（SEH，引擎 `catch(...)` 接不住，工位线程带走进程）；反向切换交出未初始化 `HImage` | `01图像源/ImageSourceTool.{h,cpp}`、`TestImageSource.cpp` |
| A1-T2 | 一维码 `stop_after_result_num` 从 N 改回 0（不限）后模型永久停在 N；`element_size_min/max` 分两次下发违反 HALCON「同一次调用」要求 | `14一维码/BarCodeTool.cpp`、`TestBarCode.cpp` |
| A1-T3 | OCR 字符宽高缺 min≤max 配对校验（倒置静默筛零字符）；`.occ`/`.omc` 切换后另一族字体句柄不释放 | `16OCR/OcrParams.cpp`、`OcrTool.{h,cpp}`、`TestOcr.cpp` |
| A1-T4 | 基准系带缩放时八个算子的 ROI 半长不缩放：`BaseTransform.h` 加 `scaleOfBase`，各算子按需乘 | `abi/BaseTransform.h`、八个 `*Tool.cpp`、`TestBaseTransform.cpp` |

### A2 亚像素精度（核心）

| 任务 | 内容 | 文件 |
|---|---|---|
| A2-T1 | **精度评测台先行**（TDD 的 RED）：`TestSubpixelAccuracy.cpp` 把 §1.1/§1.2 的合成图生成与判据固化成回归用例，钉住改动前后的偏差与 std 上界 | `src/tests/TestSubpixelAccuracy.cpp`、`src/tests/SyntheticEdge.h` |
| A2-T2 | 卡尺 `HMeasure` 句柄复用 + `translate_measure`：ROI 几何（phi/len1/len2/插值/图幅）未变、只有基准系平移时走 translate，其余重建 | `03卡尺/CaliperTool.{h,cpp}`、`TestCaliper.cpp` |
| A2-T3 | 插值缺省 `nearest_neighbor` → `bilinear`（**行为变更 1**，用户已接受）；找圆/拟合直线补同款 `interpolation` 参数（metrology `set_metrology_object_param` 的 `measure_interpolation`） | 三个 `*Params.cpp`、`*Tool.cpp` |
| A2-T4 | 找圆半径系统偏差定位：先用评测台区分「HALCON 固有」与「我方合成模型偏置」，再决定是否补偿（**行为变更 2** 的前置）；提示文案补平滑 σ 的权衡 | `TestSubpixelAccuracy.cpp`、`04找圆/`、`12拟合直线/` |

### A3 大图性能

| 任务 | 内容 | 文件 |
|---|---|---|
| A3-T1 | 形状匹配加**搜索区域**参数（可选，跟随基准系），`ReduceDomain` 后再 `FindGenericShapeModel`；不填=全图（老方案不变） | `02形状匹配/ShapeMatchParams.*`、`ShapeMatchTool.cpp` |
| A3-T2 | 一维码 7 个参数、二维码 `default_parameters` + 3–10 个参数每帧无条件重发 → 按参数摘要变更才下发 | `14一维码/`、`15二维码/` |
| A3-T3 | 热路径分配收敛：结果表键缓存、叠加点 `reserve`、`HTuple::DArr()` 取代逐元素 `operator[]`、OCR 逐字符 `QString` 构造 | 多个 `*Tool.cpp`、`ToolHelpers.h` |
| A3-T4 | metrology 「ROI 未变则跳过 add」验证（替代被否掉的 align 方案）；不成立就如实记录并关闭该方向 | `04找圆/`、`12拟合直线/` |

### A4 地基与加速骨架

| 任务 | 内容 | 文件 |
|---|---|---|
| A4-T1 | 抽 `00公共/ToolHelpers.h`（header-only、无导出、非 ABI）：`rotationOf`/`rectOverlay`/`centerOutsideImage`/`placeRoi`/`roiRegion`/`field`/`spec`；八份 DLL 改 include；清 `CaliperTool.cpp:29-37` 死代码（= 总体计划 M0-T4） | 新建 `00公共/ToolHelpers.h`、八个 `*Tool.cpp` |
| A4-T2 | SIMD 三档运行时分发骨架：`00工程底座/simd/` 下 `CpuFeatures.{h,cpp}`（CPUID + `_xgetbv`，不带 `/arch`）、`KernelTable.h`、三份 `Kernels_{sse2,avx2,avx512}.cpp`（CMake 按文件给 `/arch:AVX2`、`/arch:AVX512`）、`QUARTZ_SIMD` 环境变量强制档位 | 新建 `src/00工程底座/simd/*`、根 `CMakeLists.txt`、`TestSimdDispatch.cpp` |
| A4-T3 | 第一个内核落地验证机制：A2 评测台需要的合成图渲染（阶跃边面积积分）三档实现 + 三档逐位一致判据 | `simd/Kernels_*.cpp`、`TestSimdDispatch.cpp` |

---

## 3. 全局约束（本系列所有任务）

- 算子只链 `quartz_abi`、`quartz_foundation`、QtCore、HALCON、OpenCV；不得链 `quartz_vision`，不得出现 QtWidgets。
- 所有 HALCON 调用在 `try/catch (HException&)` 内，转 `ToolStatus::Failed`；判定只由 Judge 发布。
- 新参数一律**追加**在 `specs()` 现有条目之后；缺省值必须使老方案 JSON 加载后行为**逐位不变**，A2-T3 的插值缺省除外（那是经用户批准的行为变更，须在验收记录里单列）。
- 哨兵参数纪律：`varDefault` 是 ∓1e9 时 `varMin`/`varMax` 必须原样等于哨兵（两级 validate 级联会静默钳制）。
- 跨键校验必须在写任何成员**之前**完成（拒绝 = 一个字都没改）。
- `/arch` **绝不**加在全局或任何算子 target 上，只按文件加在 `Kernels_avx2.cpp` / `Kernels_avx512.cpp` 两个编译单元；CPUID 检测文件不带任何 `/arch`。
- 提交一律 `git commit -- <具体路径>`，不 `-A`/`.`；不推送。
- 一次性验证程序放 `.tmp_test/`，任务结束删除；每次修改后更新 `DEVLOG.md`。

## 4. 闸门

零警告；全量用例只增不减（基线见验收记录）；无头 `recipes/default.json --frames 20 --fps 20` → `pass=20`；`quartz.exe` 12 s GUI 冒烟 `ExitCode=0` 且 0 条 `[ERROR]`；`TestParamSpecInvariants` 自动覆盖新参数。

## 5. 不在本系列

新算子（Fixture、Calc、Preprocess 等，归 M2/M6）、3D 与点云、GPU/CUDA 路径（A4 只立 CPU 三档骨架，GPU 留后续切片）、界面侧的 profile 曲线控件（M6b，归界面线）、标定（归标定线）。
