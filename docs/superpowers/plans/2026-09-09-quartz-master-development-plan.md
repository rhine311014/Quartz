# Quartz 总体开发计划（M0–M10，界面操作学基恩士，相机放最后）

> **For agentic workers:** 这是**总体计划（roadmap）**，粒度到「阶段 → 切片 → 任务」。每个阶段开工前，先用 superpowers:brainstorming 出该阶段的设计 `docs/superpowers/specs/YYYY-MM-DD-quartz-mN-<主题>-design.md`，再用 superpowers:writing-plans 出到「步骤」粒度（含用例代码）的执行计划，然后 superpowers:subagent-driven-development 执行。本文件不含步骤级代码，**不要直接照本文件写代码**。
>
> 日期：2026-09-09　基线：`main` @ `ec2792f`（U1-e 结项；T2 P1 另一会话执行中，工作区已出现 `BaseTransform.h`）
> 状态：草案，待用户确认阶段顺序与 §8 决策点

**Goal:** 在不依赖真实相机的前提下，把 Quartz 从「13 个算子 + 3 个窗口的算法内核演示」推进到「能联机、能换型、能存图追溯、能出物理单位、操作像基恩士一样简单」的可交付工业视觉软件；相机与设备接入放在最后一个阶段。

**Architecture:** 保持现有三层（工程底座 → 视觉内核与算子 DLL → 界面）与「每算子一个 DLL、参数由 `ParamSpec` 驱动、判定只由 Judge 发布、连线只定顺序数据走结果表」的契约不变。新增能力按「先操作骨架、再判定逻辑、再数据闭环、再通信、再标定、再算法数量、再 DL、再权限与 HMI、最后相机」的顺序叠上去，每一阶段结束都能用**文件夹回放 + 假相机 + 本机 TCP 回环**完整演示。

**Tech Stack:** C++20 / MSVC（VS 2026）/ CMake ≥ 3.25 / Qt 6.10.1（Core、Gui、Widgets；本计划新增 Network、Sql、SerialPort）/ HALCON 26.05 Progress XL / OpenCV 4.x（仅辅助）/ doctest + QtTest。

**Spec:** `docs/竞品对比与缺口存档-2026-09-09.md`（A-01…A-45 / O-01…O-18 / U-01…U-17 的缺口清单与对标）、`docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`（三层架构与 S 切片）、`docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`（U1 界面总设计）。

## Global Constraints

- 编译器 Visual Studio 2026（MSVC x64），生成器 `Visual Studio 18 2026`；C++20；CMake ≥ 3.25，preset schema v6。
- Qt 6.10.1 msvc2022_64 `E:/DevelopmentTools/QT/6.10.1/msvc2022_64`；HALCON 26.05 Progress **XL**，链接 `halconcppxl.lib`；运行时 `bin/x64-win64` 须在 PATH。
- 每个 target 都必须带 `HC_LARGE_IMAGES`、`NOMINMAX`、`WIN32_LEAN_AND_MEAN`，算子 DLL 也在内。
- 算子只能链接 `quartz_abi.dll`、`quartz_foundation`、QtCore、HALCON、OpenCV；**不得链接 `quartz_vision`，不得出现 QtWidgets**。
- 算子里所有 HALCON 调用必须 `try/catch (HException&)` 转成 `ToolStatus::Failed`；判定只由 `Judge` 发布。
- 源文件在 `CMakeLists.txt` 显式列举，不用 GLOB；新增算子子目录后必须手动重新 `cmake --preset vs2026`。
- 测试通过判据是脚本末行 `RESULT total=N passed=N failed=0` 的**条数**，不是退出码；用例只增不减；零警告。
- 每阶段闸门：全量用例、无头 `recipes/default.json --frames 20 --fps 20` → `pass=20`、`quartz.exe` 12 s GUI 冒烟 `ExitCode=0` 且 0 条 `[ERROR]`；`recipes/default.json` 与 `recipes/grid_demo.json` **不许改**。
- 两条线共用 `main`：`git add` 一律列具体路径，提交一律 `git -c core.quotepath=false commit -m "..." -- <路径…>`，不 `-A`/`.`；不推送，推送等用户指令。
- 界面先中文（`QStringLiteral` 硬编中文沿用到 M8 国际化再统一迁 `tr()`）；变量 camelCase、成员 `m_` + 类型前缀；注释 `YYYYMMDD ZJH` 开头。
- 一次性验证脚本一律放 `.tmp_test/`，任务结束删除；每次代码修改后更新 `DEVLOG.md`；里程碑写 `HANDOFF.md`；每阶段一份 `docs/验收记录-Mx.md`。
- **相机约束（用户 09-09 23:45）**：手上无真实硬件，相机与设备类工作全部放到 M9；M0–M8 一律用文件夹回放（`ImageSource.source=folder`）、假相机插件 `quartz_cam_fake.dll`、内建 `SimCamera`、HALCON 示例图 `${HALCONEXAMPLES}/images/` 验证。
- **操作约束（用户 09-09 23:45）**：界面操作向基恩士 CV-X 学习其交互模式（§2 十二条），**不复制其界面素材、图标、文案与品牌**；节点画布保留为「工程师视图」，基恩士式列表流作为「向导视图」，两者同一模型。

---

## 1. 阶段总览

估算依据：本仓库既往速度——U1 五个切片 09-06 → 09-09（4 天）、T1 七算子 2 天、SM 十二任务 2 天，**约 1 切片 / 天**（含设计、评审、修复波、验收记录）。下表「天」按此折算，是区间不是承诺。

| 阶段 | 主题 | 覆盖条目 | 切片 | 估天 | 前置 | 可演示物（无硬件） |
|---|---|---|---|---|---|---|
| **M0** | 前置收口 | U-07、U-09、T1/SM 遗留、T2 P1 收尾 | 1 | 1–2 | T2 P1 落地 | 节点错误原因上屏 |
| **M1** | 操作骨架·学基恩士 | O-01、U-02、U-03、U-04、U-05（部分）、U-14（系统页部分） | 7 | 7–8 | M0 | 设置 / 运行两态、设置导航条、方案新建打开切换、工具目录按目的选、四页式工具设置、判定页实测值定公差 |
| **M2** | 位置修正与判定逻辑 | A-06、A-39、A-41 | 3 | 3 | M1 | 找圆圆心建基准 → 下游全跟随；表达式判定；条件跳过分支 |
| **M3** | 数据闭环 | A-43、A-44、O-05、O-06、O-07、O-08、U-11、U-12 | 5 | 5 | M1 | NG 自动存图 → 图集 → 模拟运行 → 工具调整导航；SQLite 记录；良率 / P99 / 趋势；报警历史 |
| **M4** | 通信与输出 | O-02、O-03、A-42、PLC读 / 写、O-04（接口） | 5 | 5–6 | M2 | 本机 TCP 回环 + 假 PLC：报文触发 → 结果按输出分配表回发；Modbus TCP / MC 3E / PC-Link 报文用例；通信换型 |
| **M5** | 标定与物理单位 | A-19、O-10 | 2 | 2–3 | M1 | HALCON 示例标定板图 → mm 输出；九点向导（合成点） |
| **M6** | 算法补齐一 | A-01、A-02、A-11、A-14、A-15、A-17、A-18、A-21、A-22、A-23、A-24、A-27、A-28、A-29、U-06 | 7 | 7–8 | M1、M2 | HALCON 示例图上：预处理链、椭圆 / 矩形、卡尺阵列、轮廓缺陷、污点、差分比对（经典版自动示教）、读码质量、OCR 自动分割、边缘幅值曲线 |
| **M6e** | 算法补齐二（可选） | A-07、A-16、A-25、A-40 | 2 | 2 | M6 | NCC 匹配、趋势边缘、OCV、JS 脚本节点 |
| **M7** | 深度学习 | A-33、A-34、A-35、A-30、A-36 | 5 | 5–6 | M3、M6 | HALCON DL 示例集：异常检测热图、分类、Deep OCR 中文；样本采集页 |
| **M8** | 权限 / HMI / 国际化 / 商业化 | O-09、U-13、U-01、U-15、U-17、O-16、O-13、O-14、O-15、U-08、U-05（其余）、U-10 | 5 | 5–6 | M3 | 三级用户；操作员画面 vs 工程师画面；中英切换；许可状态；SDK 包 |
| **M9** | **相机与设备（最后）** | O-11、O-12、O-04、A-04、A-05、A-03、O-18、线扫 | 5 + 真机 | 5 + 真机验证 | M4、M8、**用户接回相机** | GenICam 通用插件、彩色、设备页；S2-a 九步 / S2-b 1 h soak 真机清单 |
| **M10** | 长线 | A-20、O-17、A-37、A-38、A-45、A-08、A-09、A-10、A-12、A-13、A-26、A-32、U-16 | 按需 | — | M9 | 3D / 主从 / ONNX / 对位引导 |

累计到 M9（不含真机时间、M6e 与 M10）：**约 45–52 个切片 / 工作日**；含 M6e 约 47–54。

覆盖核对：缺口存档 A-01…A-45、O-01…O-18、U-01…U-17 共 80 条，每条都落在上表某一阶段（A-31 颜色工具族随 M9-T2 彩色采集落地；A-44 统计节点在 M3-T5；O-04 IO 在 M4 只做接口、M9-T4 做实现）。

### 1.1 排序理由

1. **相机最后**是用户约束；恰好现有架构把「帧从哪来」收敛在 `frameSourceOf()` 一处，文件夹回放与假相机能覆盖 M0–M8 的全部功能验证，只有触发线序、像素格式、掉线重连的真机行为要等硬件。
2. **操作骨架（M1）先于算法数量（M6）**：基恩士被广泛接受的不是算法多，而是「任何人都知道下一步点哪」。骨架先立，之后每个新算子都自动长在四页式设置 + 判定页 + 输出分配表上，不用逐个补界面。
3. **判定逻辑（M2）与数据闭环（M3）先于通信（M4）**：通信层要发的是「判定结果 + 输出分配表」，要触发的是「换型 + 件号」，这两样先有再接线；而且 M3 的图集是 M6 / M7 调参与 DL 样本的来源。
4. **标定（M5）小而独立**，插在通信后、算法前，因为 M6 的测量类算子要输出 mm。
5. **DL（M7）放在 M6 后**：HALCON DL 的输入预处理、ROI 裁图、样本落盘都复用 M3 存图与 M6 预处理节点。
6. **权限 / HMI（M8）放在功能齐后**：权限门控要有东西可门控；HMI 定制要有结果字段可绑定。

---

## 2. 向基恩士学的十二条（K1–K12）与在 Quartz 的落法

以下是 CV-X 的交互模式（据其 Setup Guide「Acquiring Images and Creating Programs / Communications / Utilities（Program settings management、NG image output、Image archival、Tool adjustment navigation）」、训练视频工具清单与 XG 系列用户组 / 密码锁 FAQ 归纳），逐条对应 Quartz 的实现位置。

| # | 基恩士做法 | Quartz 现状 | 落法 | 阶段 |
|---|---|---|---|---|
| K1 | **设置模式 / 运行模式两态**明确分离：运行态只看结果、只能切程序；设置态才出现工具与参数 | 运行画面 + 编辑器 + 设置窗口三个独立窗口，运行画面参数页固定只读 | 顶栏一个总开关 `AppMode{Run, Setup}`；Run 态隐藏工具箱 / 属性编辑、放大判定区；Setup 态在同一主窗口内展开导航条与工具面板。三窗口收敛为「一主窗口 + 节点设置窗口」（`WA_QuitOnClose` 问题随之消解） | M1-T1 |
| K2 | **设置导航条**从左到右：拍摄 → 工具 → 输出 → 画面 → 保存，当前步高亮，永远知道在哪一步 | 无导航；功能散在三窗口 | `SetupNavigator`：五步 chip（① 拍摄 ② 位置修正 ③ 工具 ④ 判定与输出 ⑤ 画面与保存），点 chip 切右侧面板；导航条只是视图入口，不改变 DAG 模型 | M1-T1 |
| K3 | **工具目录按「要检查什么」选**（有无 / 位置 / 尺寸 / 瑕疵 / 读码 / 字符 / 颜色），每项带示意图与一句话 | 工具箱按算法分类（采集 / 定位 / 测量 / 读码识别 / 判定） | `ToolCatalog` 加 `purpose` 与 `strHint` 字段、`resources/tool_icons/*.svg` 自绘示意；`ToolPicker` 对话框两栏：左「目的」右「工具卡」，搜索同时匹配目的与算法名，隐藏算子可搜到 | M1-T3 |
| K4 | **每个工具四页：区域 → 设定 → 判定 → 输出**，改任何一项图上立即刷新 | 设置窗口是「属性面板 + 预览 + 模板窗」，参数按层折叠，试跑要手点 | `NodeSetupWindow` 改 `QTabWidget{区域 | 设定 | 判定 | 输出}`：区域页 = ROI 在图编辑 + 形状选择；设定页 = `ParamTier::Field`（标准）与 `Expert`（详细）两个子 tab；判定页 = K5；输出页 = 该节点结果字段勾选（供 M4 输出分配表）。**参数提交后 300 ms 去抖自动「运行到此」**，不再手点 | M1-T4 |
| K5 | **判定页看着实测值定上下限**：显示当前测量值、上下限输入、「以当前值 ± 公差生成」、「用登记的图像统计自动设定」 | `Judge` 层参数只是两个 SpinBox，看不到实测值 | 判定页每行：检查项名 / 当前值（本地试跑回填）/ 下限 / 上限 / OK-NG 灯 / 「±」按钮（弹公差输入，绝对或百分比）/ 「按图集」按钮（M3 图集上跑 N 张取 min–max 再加边距） | M1-T5（图集统计 M3-T3 补） |
| K6 | 参数分**标准 / 详细**两档，默认只看标准 | 四层折叠列表，「现场」层默认展开 | 设定页两个子 tab；`Judge` 层单独进判定页；`Display` 层并入详细 | M1-T4 |
| K7 | **自动阈值 / 自动示教**按钮：一键从当前图算阈值；仅 OK 样本学习 | 无 | Blob / 污点 / 像素统计的分割阈值旁加「自动」（`binary_threshold max_separability`）；差分比对节点的「示教」按钮从图集取 OK 图训练 `variation_model`（经典版自动示教）；DL 版在 M7 | M6-T3、M7-T2 |
| K8 | **位置修正是所有工具的第一步**，之后的工具默认跟随 | 只有形状匹配隐式发 `base`，且只传一跳 | 新节点 `Fixture`（A-06）；导航条第 ② 步专门放它；`ToolPicker` 加工具时若流程无基准，提示「先加位置修正？」；基准沿首前驱链传递由 T2 D2 落地 | M2-T1 |
| K9 | **图像存档 → 模拟运行 → 工具调整导航**：NG 图自动存；用存档图重跑当前程序；对误判图逐个看是哪个工具判错、调参后立即复验 | 只有文件夹当采集源 | `ImageSave` 节点 + 全局「NG 自动存图」开关；`ImageSet`（图集）= 目录 + 索引 JSON（件号、时间、结果、每节点 ok）；「模拟运行」= 以图集为 `ImageSource` 来源跑当前方案并生成对比表；「工具调整导航」= 表里点一行 → 设置窗口打开该图 + 该节点 | M3-T1/T3 |
| K10 | **输出分配表**：一张表把结果字段映射到 PLC 地址 / 报文字段顺序，不写代码 | 无 | `OutputMap`（方案级 JSON）：行 = {结果键, 类型, 目标通道, 偏移 / 字段序, 缩放}；界面是表格；M4 的发送节点 / PLC写 按表打包 | M4-T3 |
| K11 | **运行画面**：大字 OK/NG、总数与良率、工具结果列表、趋势监视；**画面定制**先靠布局模板 + 显示项勾选 | 五区固定；有大字与检查项表；无良率 % / 趋势 | Run 态：判定区放大、底栏加良率 % 与节拍 P95；「趋势监视」页签（M3）；「画面设置」= 布局模板（单图 / 双图 / 九宫）+ 显示项勾选 + 每个图像窗绑定工位（M1 做模板与勾选，自由拖放留 M8 U-01） | M1-T1、M3-T5、M8-T3 |
| K12 | **程序（方案）编号切换**：界面下拉 / PLC / IO 切换；**用户组**：操作员只能切程序看结果，工程师改参数，管理员管用户 | 只能改命令行重启；无权限 | `RecipeManager`：`recipes/` 目录扫描、编号（`recipeNo`）、当前方案、切换 = 停 → 换 → 装配 → 启，带「换型中」状态；Run 态顶栏下拉；通信换型 M4；用户组 M8 | M1-T2、M4-T5、M8-T1 |

**不学的**：CV-X 的固定列表式流程（无分支、无并行）——Quartz 保留 DAG 画布作为工程师视图；CV-X 的封闭二开——Quartz 保持算子 DLL 与 ABI 开放；CV-X 的界面素材与文案——全部自绘自写。

---

## 3. 各阶段详细

每个任务给出：目标、涉及文件（新建 / 修改）、接口产出、验收标准、无硬件验证方式。步骤级（RED → GREEN → REFACTOR → 提交）在各阶段执行计划里展开。

### M0 前置收口（1 切片）

目标：把已知的小缺陷与 T2 P1 收尾一起清掉，给 M1 一个干净起点。

| 任务 | 内容 | 文件 | 验收 |
|---|---|---|---|
| M0-T1 | 等 T2 P1 另一会话落地（D1–D8，九任务），回收其验收记录 | `docs/验收记录-T2.md` | 全量用例只增不减；`TestBaseTransform` 两判据一致 |
| M0-T2 | **U-07 节点错误原因上屏**：`ctx.strError` 进 `DisplayPack::NodeBrief.strError`；节点卡 tooltip、检查项表末行、设置窗口提示行三处显示；区域会话重训失败回读（SM D1） | 修改 `src/01视觉内核/DisplayPack.h/.cpp`、`src/09界面/编辑器/NodeItem.cpp`、`src/09界面/运行画面/CheckItemTable.cpp`、`src/09界面/节点设置/NodeSetupWindow.cpp`；测试 `src/tests/TestDisplayPack.cpp` | 用 `Template.simulateFail=true` 的方案，三处都能看到「模拟失败」文案 |
| M0-T3 | **U-09 三条**：`PropertyPanel` / `NodeSetupWindow` 订阅 `Theme::changed`；`Theme.cpp` 改四参 `QSettings`；「试跑一帧 / 试跑」文案统一为「试跑一帧」；三处归零锁定接口按用户裁定删或留 | `src/09界面/编辑器/PropertyPanel.cpp`、`src/09界面/主题/Theme.cpp`、`src/09界面/节点设置/NodeSetupBar.cpp` | 切主题面板配色即时跟随；`TestTheme` 不再写真实注册表 |
| M0-T4 | 抽 `src/06检测工具/00公共/ToolHelpers.h`（header-only）：`rotationOf` / `rectOverlay` / `centerOutsideImage` / `placeRoi` / `roiRegion` / `field` / `spec`，七份 DLL 改为 include；顺手清 `CaliperTool.cpp:34-42` 死代码 | 新建 `00公共/ToolHelpers.h`；修改七个 `XxxTool.cpp` | 剥注释比对零漂移；全量用例不变 |
| M0-T5 | 工具箱搜索含隐藏算子（U1-b m1）；`HalconView::drawOverlays` 非有限坐标过滤（T1 ⑮）；小键盘 Delete；`NodeItem::shape()` 圆角命中区 | `src/09界面/编辑器/ToolBox.cpp`、`FlowCanvas.cpp`、`NodeItem.cpp`、`src/09界面/运行画面/HalconView.cpp` | 各补一条用例 |

### M1 操作骨架·学基恩士（7 切片）

目标：把 K1–K6、K11（模板 + 勾选）、K12（界面切换）落地；这是整个计划的**核心阶段**，后续每个新算子都长在这套骨架上。开工前 brainstorming 要定的设计问题见 §8-D1…D4。

**文件结构（新增）**

```
src/09界面/
  应用态/AppMode.h/.cpp               # Run/Setup 两态，QObject 信号 modeChanged
  设置导航/SetupNavigator.h/.cpp      # 五步 chip 条
  设置导航/SetupPanels.h/.cpp         # 五步各自的右侧面板容器
  工具目录/ToolPicker.h/.cpp          # 按目的选工具对话框
  工具目录/ToolPurpose.h              # 目的枚举与 purpose→算子 映射
  方案/RecipeDialog.h/.cpp            # 新建/打开/另存/最近
  节点设置/SetupTabs.h/.cpp           # 区域|设定|判定|输出 四页容器
  节点设置/RegionPage.h/.cpp          # ROI 形状选择 + 在图编辑
  节点设置/SettingsPage.h/.cpp        # 标准|详细 两子 tab（包 PropertyPanel）
  节点设置/JudgePage.h/.cpp           # 实测值/上下限/±公差/按图集
  节点设置/OutputPage.h/.cpp          # 结果字段勾选（M4 输出分配表消费）
  运行画面/ViewToolBar.h/.cpp         # 十字线/读数/测距/1:1/截图
  运行画面/ScreenLayout.h/.cpp        # 布局模板 + 显示项勾选
  编辑器/FlowListView.h/.cpp          # 向导视图（列表流），与 FlowCanvas 同模型
  编辑器/FlowCommands.h/.cpp          # QUndoCommand 集合
src/01视觉内核/
  RecipeManager.h/.cpp                # 方案库：扫描/编号/当前/切换（不含 Qt Widgets）
  abi/ParamSpec.h                     # ROI 形状表加 ellipse / polygon / annulus
resources/tool_icons/*.svg            # 自绘示意图
```

| 任务 | 内容 | 接口产出 | 验收 | 无硬件验证 |
|---|---|---|---|---|
| **M1-T1 两态与导航** | `AppMode` 单例（`Run`/`Setup`，QSettings 记住）；主窗口 = 顶栏（模式开关、方案下拉、启停、主题、设置）+ Setup 态左侧 `SetupNavigator` 五步 + 中央图像区（复用 `StationGrid`）+ 右侧 `SetupPanels`；Run 态隐藏导航与面板、判定区放大、底栏加良率 %；`FlowEditController` 的画布并入第 ③ 步面板作为「工程师视图」切换项 | `AppMode::instance().mode()` / `setMode()` / `modeChanged(Mode)`；`SetupNavigator::stepChanged(int)` | 切态 <100 ms；Run 态无任何可改参入口；`TestAppMode` 覆盖持久化 | 文件夹回放方案 `recipes/t1_demo.json` 改 folder 来源 |
| **M1-T2 方案管理与换型** | `RecipeManager`：扫 `recipes/*.json`，读 `name`/`recipeNo`（新增键，缺省按文件名序）；`current()`/`open(path)`/`saveAs(path)`/`create(name, 模板)`/`switchTo(recipeNo)`；切换流程 `stopAll → Solution::load → build → startAll`，期间 `AppMode` 进 `Switching` 子态、界面灰化并显示「换型中：X」；失败回滚到原方案；`RecipeDialog` 四个入口 + 最近列表；Run 态顶栏下拉即 `switchTo` | `RecipeManager::switchTo(int nRecipeNo, QString* pErr)`；信号 `recipeChanged(const RecipeInfo&)`、`switching(bool)` | 两个方案来回切 20 次无泄漏（soak 判据）；切换失败（坏 JSON）回滚且提示；`TestRecipeManager` | `recipes/` 放两个文件夹回放方案 |
| **M1-T3 工具目录按目的** | `ToolPurpose{Presence, Position, Dimension, Defect, Code, Text, Color, Logic, Output}`；`ToolCatalog` 每条加 `lstPurposes`、`strHint`、`strIcon`；`ToolPicker` 双栏对话框（目的 → 工具卡：图 + 名 + 一句话），搜索匹配目的 / 名称 / 别名，隐藏算子可搜；选中后加节点到当前工位末尾（向导视图）或画布光标处（工程师视图） | `ToolPicker::pick(QWidget*, QString* pType)` | 新人测试：不看文档能找到「量圆直径」；`TestToolCatalog` 断言每个可见算子至少一个目的 | — |
| **M1-T4 四页式节点设置 + 自动运行到此** | `NodeSetupWindow` 改 `SetupTabs`：区域页（`RegionPage`：形状下拉 + 在图编辑 + 「跟随位置修正」勾选）、设定页（`SettingsPage`：标准 = Field，详细 = Expert + Display）、判定页（M1-T5）、输出页（`OutputPage`：该节点 `outputFields()` 勾选，写入方案 `outputs` 键）；任一提交 → 300 ms 去抖 → `runLocal(node)`；忙态灰化 + tooltip（U1-d m7） | `SetupTabs::setNode(station, node)`；`OutputPage::selectedFields()` | 改阈值后 <0.5 s 图上刷新（本地缓存实例）；`TestNodeSetupController` 加去抖用例 | — |
| **M1-T5 判定页** | `JudgePage` 表格：检查项 / 当前值 / 下限 / 上限 / 灯；「±」弹窗（绝对 / 百分比），按当前值生成上下限并 `setParam`；「按图集」按钮预留（M3-T3 接）；`Judge` 层参数不再出现在设定页 | `JudgePage::applyTolerance(const QString& strItem, double dTol, bool bPercent)` | 找圆直径当前值 80.3，±2% → 78.7 / 81.9 写回 `diameterMin/Max`；`TestJudgePage`（逻辑层纯函数 `toleranceRange()`） | — |
| **M1-T6 ROI 形状与视图工具** | `ParamSpec` ROI 形状加 `ellipse{row,col,phi,ra,rb}`、`polygon{rows[],cols[]}`、`annulus{row,col,rIn,rOut}`；`HalconView::beginRoiEdit` 支持 ellipse / polygon（`create_drawing_object_ellipse` / `_xld`）、annulus 用两圆；`ToolHelpers::roiRegion` 统一生成 `HRegion`；八个带 ROI 的算子的 `shape` 枚举扩展；`ViewToolBar`：十字线、鼠标坐标 + 灰度、两点测距 / 三点角度（临时叠加）、1:1、适配、截图（`dump_window_image` 到 `captures/`） | `abi::roiRegion(const QVariantMap&, const HHomMat2D&) -> HRegion` | 每种形状一条「区域面积与解析值一致」用例；截图文件存在且尺寸正确 | HALCON 示例图 |
| **M1-T7 编辑器工程化** | `QUndoStack` + `FlowCommands`（加 / 删 / 移 / 连 / 断 / 改参 / 改名）；Ctrl+Z/Y/S/C/V/A、Delete；节点整体复制粘贴（含参数，跨工位）；多选对齐 / 分布；`FlowListView` 向导视图（按拓扑序列表，每行：序号 / 图标 / 名 / 结果 / 耗时，支持上下移与右键），与画布双向同步选中 | `FlowCanvasModel` 命令入口 `pushCommand(QUndoCommand*)` | 撤销 50 步不崩；`TestFlowCommands` 每命令 do/undo 往返模型相等 | — |

闸门：`docs/验收记录-M1.md`；截图 `docs/images/m1-*.png`（Run 态、Setup 导航、ToolPicker、四页设置、判定页）；一次性驱动程序走通「新建方案 → 选目的加工具 → 画 ROI → 改参自动刷新 → 定公差 → 保存 → 切 Run 态 → 切换方案」全链。

### M2 位置修正与判定逻辑（3 切片）

| 任务 | 内容 | 文件 | 接口 / 验收 |
|---|---|---|---|
| **M2-T1 位置修正节点 A-06** | 新算子 `Fixture`（`src/06检测工具/17位置修正/`）：参数 `sourceKind{shapeMatch, point+angle, twoPoints, circleCenter, lineIntersect}`、`nodeA/nodeB`、`offsetRow/Col/Angle`、`scaleFrom`；计算并发布 `base`（用 `abi::BaseTransform` 像素口径）；叠加画基准十字与角；`ToolPicker` 在流程无 `base` 发布者时提示先加它；导航条第 ② 步专属 | `17位置修正/FixtureTool.*`、`FixtureParams.*`、`Plugin.cpp`；`src/tests/TestFixture.cpp` | 找圆圆心 + 拟合直线角建基准，图像旋转 90° 后下游卡尺 ROI 跟随（合成图用例） |
| **M2-T2 表达式判定 / 计算节点 A-39** | 新算子 `Calc`（`18计算/`）：`rules` 为 JSON 文本参数（每条 {name, expr, min, max, level}），表达式引擎支持 `+ - * / % ^`、比较、`&& \|\| !`、`abs min max round sqrt`、字符串 `== contains regex`、引用 `节点.字段`；分级 `OK/NG/Warn`；`Judge` 保留并可选用 `useCalc`；判定页支持编辑表达式行 | `18计算/CalcTool.*`、`00公共/Expr.h/.cpp`（header-only 递归下降解析器，或 exprtk——§8-D5）；`src/tests/TestExpr.cpp`、`TestCalc.cpp` | 100 条表达式用例（含错误提示行列号）；性能 1000 次 <1 ms |
| **M2-T3 条件分支 A-41** | `FlowEdge` 加 `strCondition`（表达式，空 = 无条件）；`FlowEngine::run` 对条件为假的边所指子图标 `Skipped`，`Judge` 对 Skipped 节点按「不参与」处理；画布连线上显示条件标签；向导视图显示缩进 | `src/01视觉内核/Flow.h/.cpp`、`FlowEngine.cpp`、`abi/ToolStatus`（加 `Skipped`）；`TestFlowEngine.cpp` | 「读码失败 → 走 OCR」分支用例；无头 `pass=20` 不变 |

### M3 数据闭环（5 切片）

| 任务 | 内容 | 文件 | 验收 |
|---|---|---|---|
| **M3-T1 存图节点 A-43** | 新算子 `ImageSave`（复用 `09存图/`）：条件 `{all, ng, ok, sample1ofN}`、格式 `{png, bmp, jpg(quality), tiff}`、命名模板 `{station}_{partNo}_{yyyyMMdd_hhmmss_zzz}_{result}`、`withOverlay`、目录、配额（GB）与滚动删除、异步写线程（`WorkerHost`）+ 有界队列 DropOldest；全局「NG 自动存图」开关（系统页）在装配期自动给每工位末尾挂一个 | `09存图/ImageSaveTool.*`、`src/01视觉内核/ImageWriter.h/.cpp`（异步写盘，算子只入队）；`TestImageSave.cpp` | 1000 帧 30 fps 全存不丢帧（假相机）；配额 100 MB 滚动删除生效 |
| **M3-T2 记录落盘 O-06** | `RecordStore`（SQLite via `Qt6::Sql`）：表 `runs(id, station, partNo, ts, ok, latencyUs, imagePath)`、`items(runId, node, name, value, min, max, ok)`；异步写；CSV 导出（按日期范围）；保留天数 | `src/01视觉内核/RecordStore.h/.cpp`；根 `CMakeLists.txt` 加 `Qt6::Sql`（注意 vcpkg 子集陷阱，见 CLAUDE.md #9）；`TestRecordStore.cpp` | 每秒 100 条写入不阻塞工位线程；CSV 与 UI 检查项表逐字一致 |
| **M3-T3 图集 / 模拟运行 / 工具调整导航 O-05（K9）** | `ImageSet`：目录 + `index.json`（来自 M3-T1/T2）；「模拟运行」= 对图集逐张跑当前方案（`LocalFlowRunner` 批模式），生成对比表（原判定 vs 现判定，逐节点）；「工具调整导航」= 表里双击 → 设置窗口打开该图与该节点；判定页「按图集」= 对图集统计 min/max/均值/σ 生成上下限（边距可选 %）；`ImageSource` 加来源 `imageSet` | `src/01视觉内核/ImageSet.h/.cpp`、`src/07适配层/BatchRunner.h/.cpp`、`src/09界面/图集/ImageSetPanel.*`；`TestImageSet.cpp`、`TestBatchRunner.cpp` | 50 张图集模拟运行出对比表；改一个阈值重跑，误判数变化可见 |
| **M3-T4 历史与 NG 墙 U-11** | Run 态右栏「历史」页签：最近 200 件列表（件号 / 时间 / 结果 / 耗时），点击回看图 + 检查项（从 `RecordStore` + 存图）；NG 缩略图墙（`QListView` IconMode，懒加载） | `src/09界面/运行画面/HistoryPanel.*`、`NgWall.*` | 回看 <200 ms |
| **M3-T5 统计看板与趋势 O-07 / A-44 / 报警 O-08 / 面板 U-12** | `RuntimeStats::StationStats` 加 P50/P95/P99（**已由架构线 HC1-T1/T3 落地**，分桶直方图而非 P²，见下）、良率、班次计数（班次表在系统页）；「趋势监视」页签：任一检查项的最近 N 件折线 + 上下限线（`QPainter` 自绘，不引第三方图表）；统计节点 `Stats`（滑窗均值 / 极差 / σ / CPK）；报警源接口 `IAlarmSource`（NG、连续 NG N 次、良率低于阈值、磁盘配额、看门狗、相机）+ 报警历史表（SQLite）+ 确认；报警 / 日志面板（`RingSink` 快照） | ~~`src/01视觉内核/Percentile.h`~~ → `src/00工程底座/LatencyHistogram.h`（HC1-T1 已落地）、`RuntimeStats.h`（分位数字段 HC1-T3 已落地）、`src/07适配层/AlarmCenter.*`、`src/09界面/运行画面/TrendPanel.*`、`AlarmPanel.*`、`LogPanel.*`；`19统计/StatsTool.*`；~~`TestPercentile.cpp`~~ → `TestLatencyHistogram.cpp`（已有）、`TestAlarmCenter.cpp` | P99 与离线排序结果误差 <1%（**已达成**：分桶误差上界 ≤0.78%，四种分布已覆盖）；连续 NG 3 次报警且历史可查 |

### M4 通信与输出（5 切片）

目标：O-02 / O-03 / A-42 / PLC读写，全部用**本机 TCP 回环 + 测试夹具假 PLC** 验证，不需要硬件。

**文件结构（按 `src/04通信/README.md` 既定命名）**

```
src/04通信/
  ITransport.h                 # open/close/send/recv/isOpen，QObject 信号 received/stateChanged
  TcpClientTransport.h/.cpp    # 主动连（重连退避复用 CameraSupervisor 策略）
  TcpServerTransport.h/.cpp    # 监听，单活动连接
  SerialTransport.h/.cpp       # QSerialPort（Qt6::SerialPort）
  IProtocol.h                  # frameLength(缓冲) / encode(报文) / decode(帧) / readWords / writeWords
  协议/AsciiTemplate.h/.cpp    # 自定义 ASCII：起止符、分隔符、字段序、校验(BCC/CRC16)
  协议/ModbusTcp.h/.cpp        # FC03/06/16，寄存器映射
  协议/MitsubishiMc3e.h/.cpp   # 3E 帧二进制，D/M 软元件批量读写
  协议/KeyencePcLink.h/.cpp    # KV 上位链路 ASCII（RD/WR）
  CommChannel.h/.cpp           # 传输×协议 一根通道，线程独占
  CommPool.h/.cpp              # 通道池，按名字取；实现 abi::ICommAccess
  CommTrigger.h/.cpp           # 报文→软触发（含件号提取、换型号提取）
  OutputMap.h/.cpp             # 输出分配表（方案级）：行→(键,类型,通道,偏移/字段序,缩放)
  CommMonitor.h/.cpp           # 收发流水环形缓冲，供界面通信监视窗
src/tests/FakePlc.h/.cpp       # 测试夹具：本机 TCP 假 PLC，能应答 Modbus/MC3E/PC-Link，可注入断线
```

| 任务 | 内容 | 验收（无硬件） |
|---|---|---|
| **M4-T1 传输层** | `ITransport` + TCP Client / Server + Serial；状态机 Connected / Reconnecting / Offline，退避 1/2/4/8/10 s；`CommMonitor` | 回环 10 万条报文零丢；拔线（`FakePlc` 主动断）30 s 内自动恢复；`TestTransport.cpp` |
| **M4-T2 协议层** | `IProtocol` + 四种协议；`frameLength` 分帧；报文用例对照官方手册逐字节（MC 3E 的 0x5000 头、PC-Link 的 `RDS DM100 2\r`、Modbus 的 MBAP） | 每协议 ≥20 条编码 / 解码往返用例；`FakePlc` 应答 |
| **M4-T3 输出分配表 A-42（K10）** | `OutputMap` 模型 + 界面表格（拖入结果键，选通道 / 地址 / 类型 / 缩放）；`SendResult` 节点（`20发送结果/`）按表打包发送；`PlcRead` / `PlcWrite` 算子（`07PLC读` / `08PLC写`）实现 `ICommAccess`；`CommPool` 注入 `RunContext::pComm` | 找圆直径 → D100（×100 取整）→ `FakePlc` 寄存器值正确；`TestOutputMap.cpp`、`TestPlcTools.cpp` |
| **M4-T4 通信触发与件号 O-03** | `CommTrigger`：匹配规则（前缀 / 正则）→ `setTriggerFn`；从报文提取件号 / 条码写 `Frame::nPartNo` / `strPartId`；`TriggerMode::Comm` 装配放行；工位结果按件号回发 | `FakePlc` 发 `T,1234\r` → 工位跑一帧 → 收到 `R,1234,OK,80.3\r`；`TestCommTrigger.cpp` |
| **M4-T5 通信换型与设备页雏形 O-12** | 报文 / 寄存器换型 → `RecipeManager::switchTo`；设备页第一版：通信通道列表（状态灯、收发计数）、通信监视窗（K 的「通信 & I/O」）、报文测试发送框；`ICommAccess` 扩展为字节 / 字符串通道（保持 16 位字接口兼容） | 假 PLC 写 D200=2 → 切到 2 号方案 → 回写 D201=2 确认；`TestRecipeSwitchByComm.cpp` |

### M5 标定与物理单位（2 切片）

| 任务 | 内容 | 验收（无硬件） |
|---|---|---|
| **M5-T1 像素转物理算子 A-19** | `PixelToPhysical`（`05像素转物理/`）：模式 `{scale, nPoint, calibPlate}`；`scale` = 已知长度 / 像素长度；`nPoint` = 九点（像素 ↔ 世界）`vector_to_hom_mat2d`；`calibPlate` = 标定板 `calibrate_cameras` + `image_to_world_plane` 畸变校正；产物 `<工位>.calib.json` 由 `StationDef::strCalibration` 指向；实现 `abi::ICalibView`（`hasScale/mmPerPixel/worldFromPixel`）并注入 `RunContext::pCalib`；测量类算子（卡尺、找圆、拟合直线、几何运算、卡尺阵列）检查项加 `strUnit=mm` 与 `valueMm` 输出，判定页可选按 mm 定上下限 | HALCON 示例 `${HALCONEXAMPLES}/images/calib/` 标定板图 → 标定误差 <0.05 px；合成九点仿射往返 1e-6；`TestPixelToPhysical.cpp`、`TestCalibView.cpp` |
| **M5-T2 标定页向导 O-10** | `src/09界面/标定页/CalibWizard.*`：步进式（选模式 → 采点 / 选板 → 计算 → 校验 → 保存），每步一张说明图；九点采点支持从图集读点、从通信读机械坐标（M4 通道）；结果页显示残差与比例；标定结果与方案一起另存 | 一次性驱动走通三种模式；截图入库 |

### M6 算法补齐一（7 切片，分四波）

每个新算子沿 T1 模板（`XxxTool` / `XxxParams` / `Plugin.cpp` + `TestXxx.cpp` + `TestParamSpecInvariants` 自动覆盖）+ M1 四页式设置 + `ToolCatalog` 目的映射。验证全部用 HALCON 示例图。

| 波 | 算子 | 目录 | 关键 HALCON | 验收要点 |
|---|---|---|---|---|
| **6a 预处理** | A-01 `Preprocess`（滤波 / 形态学 / 二值化 / 图像运算 / 帧平均 / 阴影校正，可串多步的「步骤列表」参数）；A-02 `Rectify`（仿射 / 透视 / 极坐标展开 / 裁剪缩放，可跟随 `base`） | `21预处理/`、`22几何校正/` | `mean_image` `median_image` `gauss_filter` `gray_opening_rect` `emphasize` `threshold` `abs_diff_image` `illuminate`；`affine_trans_image` `projective_trans_image` `polar_trans_image_ext` | 圆环展开后卡尺量宽用例；输出 `image` 被下游 `imageFrom` 引用 |
| **6b 定位测量** | A-11 `FindEllipse` / `FindRect` / `FindCorner`；A-14 `GeoCalc` 扩展（中点 / 垂线 / 平行线 / 三点圆 / 多点拟合 / 最小外接圆矩形 / 圆线交点）；A-15 `CaliperArray`（沿线 / 弧 N 卡尺，pitch 输出）；A-18 `FitLine` / `FindCircle` 残差输出 + `GeoCalc` 平行度 / 垂直度；**U-06 调参辅助**：卡尺 / 找圆 / 拟合直线输出 `profile`（幅值曲线）与边缘候选列表，设置窗口设定页下方加曲线控件（`ProfileChart`，`QPainter` 自绘），阈值线可拖 | `23找椭圆/`、`24找矩形/`、`25找顶点/`、`26卡尺阵列/`；修改 `13几何运算/` `04找圆/` `12拟合直线/` `03卡尺/`；新建 `src/09界面/节点设置/ProfileChart.*` | metrology ellipse / rectangle2；`points_foerstner`；`gen_measure_arc`；`get_metrology_object_measures`；`measure_projection` | 连接器引脚 pitch 用例（HALCON `images/pcb*`）；三点圆与 metrology 圆一致 1e-3；拖阈值线后边缘候选即时变化 |
| **6c 检测** | A-17 `ContourDefect`（拟合线 / 圆 / 椭圆 → `distance_pc` 残差 → 缺口 / 毛刺区域）；A-21 `Stain`（分段均值差 / `dyn_threshold` / `var_threshold`，输出瑕疵数 / 最大 / 总面积）；A-22 `VariationCompare`（`create/train/prepare/compare_variation_model`，「示教」按钮从图集取 OK 图，K7 经典版自动示教）；A-23 `Blob` 加 `areaRatio` / `Gray` 加面积占比；A-24 `Gray` 加直方图输出 + 判定页直方图辅助 | `27轮廓缺陷/`、`28污点/`、`29差分比对/`；修改 `10斑点/` `11浓淡检测/` | `fit_line_contour_xld` `distance_pc` `dyn_threshold` `var_threshold` `compare_variation_model` `gray_histo` | HALCON `images/pen*`（污点）、`images/board*`（差分）用例 |
| **6d 读码 OCR** | A-27 `BarCode`：Code 93 / GS1 DataBar / GS1-128 / MSI / Pharmacode / ITF-14、`train`、`quality_iso15416`、正则校验；A-28 `DataCode`：`auto` 多模型并行、GS1 DM / DotCode / Micro PDF、镜像、`quality_isoiec15415` / AIM DPM；A-29 `Ocr`：`find_text` 分割模式、倾斜校正、多行分组、正则 / 掩码、自训练字体（样本采集页 → `write_ocr_trainf` → `trainf_ocr_class_cnn`） | 修改 `14一维码/` `15二维码/` `16OCR/`；新建 `src/09界面/节点设置/OcrTrainPage.*` | `set_bar_code_param("quality_iso15416")` `create_text_model_reader` `find_text` `trainf_ocr_class_cnn` | HALCON `images/barcode/*` `datacode/*` `ocr/*`；质量等级与 HALCON 例程一致 |

### M6e 算法补齐二（可选，2 切片）

| 算子 | 内容 | 目录 / 关键 HALCON | 验收 |
|---|---|---|---|
| A-07 `NccMatch` | 灰度相关匹配，参数与资产链路复用 `ShapeMatch`（训练 / 检视 / 设置窗口模板窗），发布 `base` | `34NCC匹配/`；`create_ncc_model` `find_ncc_model` | HALCON 示例图旋转 ±10° 找回；`TestNccMatch.cpp` |
| A-16 `TrendEdge` | 沿线 / 圆 / 环扫描边缘，输出位置曲线、max / min / 突变点与突变区域 | `35趋势边缘/`；`gen_measure_arc` + `measure_pos` 扫描 | 合成缺口图：突变位置误差 <1 px |
| A-25 OCV | `Ocr` 加 `ocvMode`：分割后每字与图集示教字模 `compare_variation_model`，输出逐字差异面积 | 修改 `16OCR/`；复用 M6c 的 `VariationCompare` 内核 | 缺笔画字符检出 |
| ~~A-40 `Script`~~ | ~~JS 脚本节点（`QJSEngine`，Qt 自带）：暴露 `results.get(key)` / `results.set(key, v)` / `log()`，超时 50 ms 中止，禁用文件网络~~ **用户 09-30 定：不做**——与架构原则 5「不做脚本」冲突，「计算」节点（P5）已覆盖读值、算、判（P8 设计裁定 P8-f） | ~~`36脚本/`；算子 DLL 链接 `Qt6::Qml`（仅引擎，不含 Quick）~~ | — |

### M7 深度学习（5 切片）

| 任务 | 内容 | 验收（无硬件） |
|---|---|---|
| **M7-T1 推理引擎 A-33** | `src/02引擎/HalconDlEngine.h/.cpp` 实现 `abi::IInferenceEngine`；`InferenceWorker` 每模型常驻线程 + 有界队列；`read_dl_model` / `set_dl_model_param("device")`（CPU 缺省，GPU 可选）/ `apply_dl_model`；模型资产 `recipes/assets/<工位>/<节点>.hdl`；`RunContext::pInfer` 注入；`--headless` 自检打印可用设备 | HALCON 预训练 `pretrained_dl_classifier_compact.hdl` 推理一张图 <50 ms（CPU）；`TestHalconDlEngine.cpp` |
| **M7-T2 异常检测节点 A-34** | `AnomalyDetect`（`30异常检测/`）：参数 模型文件 / 阈值 / ROI；输出 异常分数、热图（`setImage`）、异常区域叠加；「示教」= 从图集 OK 图训练（`train_dl_model_anomaly_dataset`，CPU 可训小样本；是否软件内训练见 §8-D6） | HALCON `images/pill/` 示例集：OK 30 张训练，NG 检出率 ≥ HALCON 例程 |
| **M7-T3 分类 / 分割 / 检测节点 A-35** | `DlClassify` / `DlSegment` / `DlDetect`（`31`–`33`）：统一 `DlNodeBase` 骨架（预处理参数从 `.hdl` 读、ROI 裁图、结果映射回原图坐标） | 各用 HALCON 示例模型一条端到端用例 |
| **M7-T4 Deep OCR A-30** | `Ocr` 加 `engine=deep`（`create_deep_ocr` / `apply_deep_ocr`，检测 + 识别），含中文；结果字段与经典 OCR 同名 | HALCON `images/ocr/` + 中文示例图 |
| **M7-T5 样本采集与训练对接 A-36** | 设置窗口「样本」页：从图集按当前 ROI 裁图并按 OK/NG/类别落盘为 MVTec Deep Learning Tool 可导入的目录结构；训练在 DLT 完成后「导入模型」按钮回读 `.hdl`；异常检测的软件内训练按 §8-D6 | 导出目录被 DLT 正常打开（人工）；导入模型后节点即时生效 |

### M8 权限 / HMI / 国际化 / 商业化（5 切片）

| 任务 | 内容 | 验收 |
|---|---|---|
| **M8-T1 权限与审计 O-09（K12 用户组）** | `src/08权限/`：`Role{Operator, Engineer, Admin}`、`Capability` 表、`PermGuard::require(cap)`、`AuditLog`（走已有 `Logger::audit` + `AuditFileSink`）；在 `Solution::setParam` / `replaceFlow` / `RecipeManager::switchTo` / 系统设置四个通路埋审计；登录框 `src/09界面/登录/LoginDialog.*`；用户管理（本地 SQLite，密码 PBKDF2）；Run 态操作员只能切方案看结果；按钮按能力灰化 | 操作员改参被拒且审计文件有记录；`TestPermGuard.cpp` |
| **M8-T2 运行画面参数直改 U-17** | 工程师权限下 Run 态可改判定上下限（只开放 `Judge` 层） | 审计记录含旧值新值 |
| **M8-T3 HMI 定制 U-01（K11 进阶）+ U-15** | `ScreenLayout` 从「模板 + 勾选」升级为控件拖放（图像窗 / 大字判定 / 结果表 / 数值 / 指示灯 / 按钮 / 趋势），布局 JSON 随方案存；操作员画面与工程师画面两套；工位 >9 分页与工位独立弹窗（多显示器） | 一次性驱动搭一个双图 + 三数值 + 一按钮的画面并保存；12 工位方案两页切换 |
| **M8-T4 国际化 O-16 + 版本上屏 U-08** | 全部 `QStringLiteral` 界面串迁 `tr()`；`lupdate` 生成 `resources/i18n/quartz_en.ts`；运行时切换；顶栏版本号 + 关于对话框（构建号、HALCON 版本、许可状态） | 中英切换无漏译（脚本扫描未 `tr()` 的中文字面量为 0） |
| **M8-T5 许可 O-14 + 诊断 O-15 + 工具向导 U-05 / U-10 + SDK 包 O-13** | 机器码绑定许可文件（签名校验，试用期）；诊断包一键导出（日志 + minidump + 方案 + 环境）；系统页日志查看；`ToolPicker` 加「向导」：按目的生成节点链骨架（有无 = 图像源 → 位置修正 → 像素统计 → 判定）；首次运行新手引导（三步：选图像来源 → 选目的 → 试跑）；SDK 包：`scripts/new_tool.ps1` 算子脚手架（生成 `XxxTool/XxxParams/Plugin.cpp/TestXxx.cpp` 并登记 CMake）、相机插件模板、`docs/SDK.md`（ABI 契约、参数规范、结果表约定、构建与调试） | 许可过期只允许 Run 态；诊断包 zip 可解；脚手架生成的空算子能编译加载并通过 `TestParamSpecInvariants` |

### M9 相机与设备（最后；5 切片 + 真机验证）

前置：用户接回相机（网口 192.168.99.250 自 09-04 起断开）。M9 之前所有阶段不得依赖真机。

| 任务 | 内容 | 验收 |
|---|---|---|
| **M9-T1 真机验证 O-18** | 先跑 S2-a 九步（`docs/验收记录-S2a.md` §5）与 S2-b 1 h soak（`-S2b.md` §5）：枚举、连续、软触发、超时、硬触发（Line0 序列）、拔网线重连、时间戳单位核对；清 `.shm` / `.gshm` 缓存 | 两份清单全部有判定；`nHostTimeStamp` 单位确认 |
| **M9-T2 GenICam 通用插件与彩色 O-11 / A-05** | `quartz_cam_genicam.dll`：HALCON `open_framegrabber("GenICamTL")` 兜底任意 GenTL 相机；海康插件放开 Mono8 硬拒，支持 Bayer / RGB8 / Mono10-12；`FrameBuilder` 多格式；`ImageSource` 输出彩色并可选转灰；颜色工具族 A-31 随之落地 | 假相机插件模拟 Bayer 帧 → 颜色抽取用例；真机彩色取流 |
| **M9-T3 设备页 / 工位页 O-12** | `src/09界面/设备页/`：相机枚举、打开、实时预览、曝光 / 增益 / ROI / 触发模式 / 触发线 / 延时 在线调（K2 第 ① 步「拍摄」落到这里）、IO 监视、光源通道；工位页：工位 ↔ 相机 ↔ 触发 绑定表 | 真机改曝光即时生效；假相机全流程用例 |
| **M9-T4 IO 卡与光源 O-04 / A-04** | 第二类设备插件 C-ABI（`IoAbi.h`）：IO 卡（输入触发 / 输出结果 / 塔灯蜂鸣）、光源控制器（串口 / 网口通道亮度、频闪）；`LightControl` 节点；报警塔灯经 IO 输出 | 假 IO 插件用例；真机按用户手头设备 |
| **M9-T5 多图合成与光度立体 A-03；线扫（可选）** | 多帧触发序列（同一工位 N 帧不同光源 / 曝光）→ `MultiCapture` 节点 → HDR / `photometric_stereo`；线扫：`FrameBuilder` 行拼帧 + 编码器触发参数 | HALCON `images/photometric_stereo/` 示例先验证算法；真机按硬件 |

### M10 长线（按需立项）

A-45 对位 / 引导输出（相机→机器人坐标、dx / dy / dθ，依赖 M5 标定 + M9 真机 + 手眼标定）、A-20 3D（结构光 / 激光线 / 双目，`ResultTable::pointCloud` 真消费）、O-17 主从多机（`src/05主从/` 按 README 九组文件）、A-37 ONNX Runtime、A-38 AI+规则（DL 粗定位 + 经典精定位）、A-08 局部可变形匹配、A-09 多模型查找、A-10 DXF 建模、A-12 路径提取、A-13 拼接、A-26 纹理特征、A-32 图像检索、U-16 触摸 / Web 看板。每项单独 brainstorming。

---

## 4. 无硬件验证矩阵

| 手段 | 位置 | 覆盖阶段 |
|---|---|---|
| 文件夹回放（`ImageSource.source=folder` + `FrameClock`） | 已有 | M0–M8 全部界面与算子 |
| 假相机插件（`quartz_cam_fake.dll`，可注入 FailNext / Disconnect） | `src/03相机/插件/假相机/` | 相机链路状态、报警、soak |
| 内建 `SimCamera`（合成图 / 文件夹） | `src/03相机/SimCamera.*` | 无头闸门 |
| HALCON 示例图 `${HALCONEXAMPLES}/images/`（barcode、datacode、ocr、calib、pcb、pill、board、photometric_stereo…） | 本机 HALCON 安装 | M5、M6、M7、M9-T5 算法侧 |
| HALCON 预训练 DL 模型与示例数据集 | `%HALCONROOT%/dl_models`、`examples/` | M7 |
| 假 PLC 夹具 `FakePlc`（本机 TCP，应答 Modbus / MC 3E / PC-Link，可断线） | 新建 `src/tests/FakePlc.*` | M4 |
| 合成几何图（旋转 / 缩放 / 平移已知量） | 各 `Test*.cpp` 既有做法 | M2、M5、M6 |
| 一次性 GUI 驱动程序 + 截图（`.tmp_test/`，跑完删） | U1 系列既有做法 | 每阶段验收记录 |

---

## 5. 每阶段固定流程与闸门

1. **设计**：superpowers:brainstorming → `docs/superpowers/specs/YYYY-MM-DD-quartz-mN-<主题>-design.md`；设计里必须有「学基恩士的具体点」「无硬件验证方式」「不在本阶段」三节。
2. **计划**：superpowers:writing-plans → `docs/superpowers/plans/…`，任务粒度到步骤（RED / GREEN / 提交），每任务列具体文件路径。
3. **执行**：superpowers:subagent-driven-development，一任务一提交，`git add` 列具体路径；对端领地（另一会话正在改的文件）只读。
4. **评审**：每任务规格符合 + 代码质量两段评审；阶段末整链终审 + 一波修复。
5. **闸门**：零警告；全量用例只增不减；无头 `default.json --frames 20 --fps 20` → `pass=20`；12 s GUI 冒烟 0 `[ERROR]`；新增用例覆盖每个新参数的往返与校验；`TestParamSpecInvariants` 自动覆盖新算子。
6. **收尾**：`docs/验收记录-Mx.md`（结果一览 / 裁定 / 评审链 / 人工验收清单 / 遗留）、截图 `docs/images/mN-*.png`、`src/*/README.md` 回填、`DEVLOG.md`、`HANDOFF.md`；`.tmp_test/` 删除；`.superpowers/sdd/` 台账在回填后删除。
7. **本文件维护**：阶段完成后在 §1 总览表该行追加「✅ 提交 SHA / 验收记录」，缺口存档对应条目改为 `✅ 已做`。

---

## 6. 风险与对策

| 风险 | 影响 | 对策 |
|---|---|---|
| M1 把三窗口收敛成一主窗口是大改，可能牵动 U1 全部接线（`main.cpp` 五条接线、`SignalBridge`、`AppSettings`） | 回归面大 | M1-T1 先做「壳」：新主窗口内嵌现有 `RunWindow` 中央区与 `FlowEditController` 画布，逐步搬迁；每搬一块跑全量用例 + 冒烟 |
| `ParamSpec` ROI 形状扩展与 `Calc` 的 JSON 文本参数触到 ABI 契约 | 算子 DLL 指纹不符 | 只加枚举值与文本键，不改结构体；`kAbiVersion` 不动；`TestAbi` 钉住布局 |
| Qt 新模块（Network / Sql / SerialPort）在 vcpkg 子集里可能缺 | 链接失败 | 沿用 CLAUDE.md #9 的检测 + 从系统 Qt 拷 DLL 的 CMake 写法；M3-T2 第一件事就是验证 `find_package(Qt6 COMPONENTS Sql)` |
| 表达式引擎选型（自研 vs exprtk） | 自研工期 vs 第三方 header 体积（exprtk 单头 1.5 MB，编译慢） | §8-D5 由用户定；建议自研递归下降（功能集有限、100 条用例可钉住） |
| DL 软件内训练占 CPU、与产线线程抢 | 产线卡顿 | 训练走独立进程或限 `tsp_thread_num`；缺省只对接 DLT，软件内训练仅异常检测且需用户确认 |
| 通信协议无真 PLC 验证 | 现场首次联机风险 | 报文用例逐字节对照官方手册；`FakePlc` 覆盖断线 / 半包 / 粘包；M9 真机阶段留一天联机 |
| 相机真机行为（硬触发线序、时间戳单位、掉线）与假相机不同 | M9 返工 | M0–M8 不改 `03相机/` 与海康插件；M9-T1 先跑既有真机清单再动代码 |
| 两条线共用 `main` 的提交冲突（T2 P1 与 M0/M1 并行） | 卷走对方文件 | `git commit -- <路径>`；评审包按 SHA + 路径限定 |

---

## 7. 与既有 S 切片的映射

| 架构文档 S 切片 | 本计划 |
|---|---|
| S3 通信 / 换型 | M1-T2（换型）+ M4 |
| S4 主从 / 系统页 | M10（主从）、M1 / M8（系统页） |
| S5 权限 / 向导 / 审计 / 标定页 / 像素转物理 | M5（标定）+ M8（权限 / 向导） |
| S6 HALCON DL 引擎 / 异常检测 / 投票降级 / 样本落盘 | M7 |
| S7 对位 / 画布 / ONNX | A-45 对位归 M9 后（需 M5 + 真机），ONNX 归 M10 |
| T2 P2 / P3（`contour_pruning`、metrology 复用、读码 train 与 ISO 15415、`find_text`、Deep OCR、预处理、直方图） | M6-6c/6d、M7-T4、M6-6a |

---

## 8. 需要用户确认的决策点

| # | 决策 | 建议 |
|---|---|---|
| D1 | **三窗口收敛为一主窗口**（Run / Setup 两态在同一窗口内切换），节点设置窗口保留为第二窗口 | 建议收敛：这是基恩士「永远知道在哪」的前提，也一并解决 `WA_QuitOnClose` 与三窗口互刷 |
| D2 | **向导视图（列表流）与工程师视图（画布）并存**，还是只保留一个 | 建议并存、同模型；操作员 / 新人默认列表，工程师可切画布 |
| D3 | **参数自动运行到此**（改参 300 ms 后自动试跑）是否作为缺省 | 建议缺省开，设置页可关；形状匹配训练类按钮仍手动 |
| D4 | **方案编号制**（`recipeNo` 写进 JSON）与 PLC 换型号一一对应 | 建议采用，缺省按文件名序自动编号 |
| D5 | **表达式引擎**：自研递归下降（约 600 行 + 100 用例）vs exprtk header-only | 建议自研，功能集限定在 §M2-T2 列出的运算 |
| D6 | **DL 训练是否进软件**：只对接 MVTec DLT（架构 v1 决定）vs 异常检测软件内 CPU 训练 | 建议异常检测允许软件内训练（它是「仅 OK 样本示教」这一卖点的载体），其余对接 DLT |
| D7 | **数据库**：SQLite（`Qt6::Sql`）单机 vs 预留 MySQL | 建议 SQLite 起步，`RecordStore` 接口不绑定方言 |
| D8 | **通信第一批协议范围**：TCP 自定义 ASCII + Modbus TCP + 三菱 MC 3E + 基恩士 PC-Link（本计划），欧姆龙 FINS / 西门子 S7 是否进 M4 | 建议四种先落，FINS / S7 按现场需求追加 |
| D9 | **许可方案**（M8-T5）：自签名许可文件 vs 加密狗 | 建议先自签名文件 + 机器码，加密狗留接口 |
| D10 | **估算口径**：按「1 切片 / 天」推 45–52 天到 M9，是否接受；或指定某阶段优先压缩 | 由用户定 |

确认 D1–D4 后即可开 M0；M0 一天内可完成，M1 设计（brainstorming）随后启动。
