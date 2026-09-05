# Quartz

工业机器视觉检测软件。HALCON 为核、OpenCV 辅助，按「工程底座 → 视觉内核与经典算法 → AI 推理」三层搭建，内核是 DAG，界面是工位工具链列表加属性表，支持主从多机，检测优先，对位后期扩展。

当前状态：**S1 完成**（五个算子 DLL、文件夹回放、记录持帧与显示包、运行画面与属性表热更新，122 项测试全绿），S2 真海康相机进行中，**T1 完成**（七个检测算子：斑点、浓淡检测、拟合直线、几何运算、一维码、二维码、OCR；示例方案 [`recipes/t1_demo.json`](recipes/t1_demo.json)）。架构设计见 [`docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`](docs/superpowers/specs/2026-09-02-quartz-architecture-design.md)，逐日改动见 [`DEVLOG.md`](DEVLOG.md)，会话便签见 [`HANDOFF.md`](HANDOFF.md)，验收记录见 [`docs/验收记录-S0a.md`](docs/验收记录-S0a.md)、[`docs/验收记录-S0b1.md`](docs/验收记录-S0b1.md)、[`docs/验收记录-S0b2.md`](docs/验收记录-S0b2.md)、[`docs/验收记录-S0b3.md`](docs/验收记录-S0b3.md)、[`docs/验收记录-S1a.md`](docs/验收记录-S1a.md)、[`docs/验收记录-S1b.md`](docs/验收记录-S1b.md) 和 [`docs/验收记录-T1.md`](docs/验收记录-T1.md)。

---

## ① 环境要求（定稿）

| 项 | 版本 / 路径 |
|---|---|
| 编译器 | Visual Studio 2026（MSVC，x64），生成器 `Visual Studio 18 2026` |
| CMake | 3.25 以上，preset schema v6 |
| C++ 标准 | C++20 |
| Qt | 6.10.1 msvc2022_64，`E:/DevelopmentTools/QT/6.10.1/msvc2022_64`，组件 Core、Network、Widgets、Test |
| HALCON | 26.05 Progress **XL**，`E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress`，链接 `halconcppxl.lib`；`CMakePresets.json` 的 `HALCON_ROOT` 或环境变量 `HALCONROOT`，运行时 `bin/x64-win64` 须在 PATH |
| OpenCV | 4.x，仅辅助，`E:/DevelopmentTools/OPENCV` |
| 单测 | doctest 单头文件（底座与内核）、QtTest（界面） |

三个不能改的编译约束，全项目每个 target 都要带：`HC_LARGE_IMAGES`、`NOMINMAX`、`WIN32_LEAN_AND_MEAN`，算子 DLL 也在内。

相机与检测工具都是运行时加载的动态库：改一个算子只编译它自己的 target（例如 `cmake --build --preset debug --target quartz_tool_caliper`），产物落在 `build/<配置>/plugins/tools/`，重启 `quartz.exe` 即生效，主程序和其它算子不重编。主程序与算子 DLL 必须同一工具链、同一 Qt 与 HALCON、同一 Debug/Release，指纹不符的插件会被跳过并在系统页写明原因。

---

## ② 目录导览

编号按依赖自底向上，只许向下依赖。

| 目录 | 库 | 放什么 |
|---|---|---|
| `src/00工程底座/` | `quartz_foundation` | 有界队列、无锁环形队列、对象池、字节块池、线程宿主、日志、崩溃守卫、看门狗。不认识 HALCON |
| `src/01视觉内核/abi/` | `quartz_abi.dll` | 跨 DLL 的契约：Frame、ITool、ParamSpec、结果表、上下文、注册表接口、插件指纹。主程序与全部算子 DLL 共用同一份 |
| `src/01视觉内核/` | `quartz_vision` | 注册表、插件宿主、Flow、FlowEngine、工位与工位线程、方案、标定表 |
| `src/02引擎/` | `quartz_vision` | HALCON 引擎、OpenCV 桥、推理引擎接口与 HALCON DL 实现 |
| `src/03相机/` | `quartz_vision` + `quartz_cam_<品牌>.dll` | 相机接口、C-ABI 宿主、模拟相机、海康插件，产物在 `plugins/cameras/` |
| `src/04通信/` | `quartz_vision` | 传输乘协议两根轴、通道、通道池、通信触发、三菱 MC 3E、基恩士 PC-Link |
| `src/05主从/` | `quartz_vision` | 链路帧与消息、执行器接口、本地与远程执行器、从机代理、件号汇总、时间同步 |
| `src/06检测工具/` | `quartz_tool_<名字>.dll` 每算子一个 | 每个子目录一个 SHARED target，两对文件 `XxxTool` 与 `XxxParams` 加 `Plugin.cpp`，产物在 `plugins/tools/`。S1 五个：图像源、形状匹配、卡尺、找圆、判定；T1 新增七个：斑点（`Blob`，灰度阈值分割后按面积筛选计数）、浓淡检测（`Gray`，区域灰度统计量：均值/标准差/极值/极差）、拟合直线（`FitLine`，metrology 直线量测与参考角+容差判定）、几何运算（`GeoCalc`，点/线/圆两两之间距离/夹角/交点/垂距/同心度的纯数学度量）、一维码（`BarCode`，Code128/EAN/UPC 等条码解码）、二维码（`DataCode`，Data Matrix/QR/PDF417 等二维码解码）、OCR（`Ocr`，MLP/CNN 字符识别，含点阵字符闭运算与拒识剔除） |
| `build/<配置>/plugins/tools/` | | 编译产物落点：`quartz_tool_*.dll`，主程序启动时扫描加载 |
| `build/<配置>/testroot/plugins/tools/` | | 测试插件落点：`quartz_tool_fakegood.dll`、`quartz_tool_fakebad.dll`（测试插件，不含模板） |
| `recipes/` | | 示例方案 JSON；`default.json` 是缺省方案；`assets/` 训练产物不入库 |
| `src/07适配层/` | `quartz_ui` | 信号桥、HImage 转 QImage、显示降频 |
| `src/08权限/` | `quartz_ui` | 角色、能力表、权限闸、审计 |
| `src/09界面/` | `quartz_ui` | 运行画面（视图几何、HALCON 窗口、属性表模型、属性抽屉、窄栏、检查项面板）、工位页、设备页、标定页、系统页、向导、登录 |
| `src/10应用/` | `quartz.exe` | main、组合根、无头模式、命令行 |
| `src/tests/` | `quartz_tests.exe` | `Test*.cpp` 与 `Fake*.h` |
| `docs/superpowers/specs/` | | 设计文档，文件名 `YYYY-MM-DD-<主题>-design.md` |
| `docs/superpowers/plans/` | | 实施计划 |
| `docs/验收记录-S*.md` | | 每个交付切片一份 |
| `config/` | | 默认配置：角色 master/slave、日志级别、路径 |
| `recipes/` | | 示例方案 JSON |
| `model/` | | 模板与模型的临时落点，不入库 |
| `resources/` | | 图标、QSS、rc |
| `scripts/` | | 跑测试、压测、打包 |
| `build/` | | 构建产物，不入库 |

每个源码目录里有一份 `README.md` 说明它放什么，目录还空着时以那份说明为准。

---

## ③ 怎么编与怎么跑测试

编译底座和所有 target：

```bash
cmake --preset vs2026
cmake --build --preset debug --target quartz_tests
```

**CMake 陷阱（T1 任务 5 发现）**：新增一个算子子目录后，若那次 `add_subdirectory` 触发的 configure 失败过一次（例如子目录的 `CMakeLists.txt` 还没写全、源文件还没补齐），Visual Studio 生成器**不会在源文件补齐后自动重新 configure**——`cmake --build` 会一直拿着失败前的旧构建图跑，新增/修改的源文件不会被编译，报错也可能文不对题。补完源文件与 `CMakeLists.txt` 后必须手动重新跑一次 `cmake --preset vs2026`，再 `cmake --build`，不能指望增量构建自己发现"配置已经过期"。

跑测试：

```powershell
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1
```

可执行文件与 DLL 落在 `build\Debug\`：`quartz.exe`、`quartz_tests.exe`、`quartz_abi.dll`、`Qt6Cored.dll`、`Qt6Guid.dll`、`Qt6Widgetsd.dll`（自动拷贝）、`platforms\qwindowsd.dll`（Qt 平台插件，缺了 GUI 起不来）、`plugins\tools\`（主程序的算子 DLL）、`testroot\plugins\tools\`（测试用的假插件）；静态库 `quartz_foundation.lib`、`quartz_vision.lib`、`quartz_ui.lib` 留在各自的 `build\src\<目录>\Debug\`，运行期不需要它们。

支持两种过滤器，用途不同：

```powershell
# 按用例名过滤（doctest -tc 表达式）。仅限 ASCII 前缀：本项目的用例名是中文，
# 控制台的 ANSI 代码页与源文件里的 UTF-8 字面量对不上，中文通配匹配不到任何用例
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -Filter "*ByteBlockPool*"

# 按源文件名过滤（doctest -sf）。中文用例名一律用这个，文件名全是 ASCII，稳
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestSimCamera*"
```

测试通过的判据是脚本末行打印的 `RESULT total=122 passed=122 failed=0`，不是退出码。过滤器一条都没匹配上时脚本打印 `NO TESTS MATCHED` 并以 4 退出，不会拿 `total=0` 冒充全绿。

无头模式：`build\Debug\quartz.exe --headless --frames 50 --fps 30 [--width 640 --height 480 --root <目录>] [--solution <文件>]`，装崩溃守卫、起日志与看门狗、HALCON 自检、加载 plugins/tools 下的算子、装配方案跑 StationRunner 并消费约定记录数后有序停机，统计行打到 stdout。退出码：0 = 正常停机；1 = 命令行参数错误；2 = HALCON 自检失败；3 = 等帧超时；4 = 方案装配失败（Comm 触发的工位、相机打不开）或工位/取流启动失败（界面模式弹框报同一条并退出 4）；5 = `quartz_abi.dll` 的指纹与 `quartz.exe` 不符（装错版本的 DLL，界面模式弹框报同一条）；6 = 方案加载失败。`--solution <文件>` 指定方案；缺省用 `recipes/default.json`，没有则跑内建空方案；`--frames` 是累计记录数。缺省方案 `recipes/default.json` 用 `${HALCONEXAMPLES}` 指向 HALCON 示例图，目录不存在退回合成图。

统计行示例（`recipes/default.json` 的刹车盘五算子链，`--frames 20 --fps 20`）：

```
station 工位1 runs=20 ok=20 pass=20 notOk=0 aborted=0 timeouts=0 avgUs=6303 pushed=20 popped=20 dropped=0 expired=0 peak=1
node 工位1/判定 avgUs=135 notOk=0
node 工位1/形状匹配 avgUs=3803 notOk=0
```

`pass=` 是判定算子/各节点 AND 的通过数，`ok=` 是引擎「全部节点 Ok」的数——两者口径不同：一个节点抛异常/超时会让 `ok` 减少，但只有判定算子判不合格（或它的上游节点判不合格）才会让 `pass` 减少。

底座的 `Logger` 与 `Watchdog` 单例故意泄漏、永不析构（析构顺序由首次调用决定，崩溃处理器与巡检线程可能在静态析构期还在用它们），所以进程退出前必须显式调一次 `quartz::foundation::shutdownFoundation()`：顺序是崩溃守卫不停 → 工位线程由应用自己停 → 看门狗 → 日志垫底（日志最后停，前面几步的停机日志才落得了盘）。

---

## ④ 编码约定

- 变量 camelCase；成员 `m_` 加类型前缀（`m_nWidth`、`m_strPath`、`m_pScene`、`hoImage`、`htRow`）；文件 PascalCase。
- 注释以 `YYYYMMDD ZJH` 开头，逐行写「为什么」不写「做了什么」。
- 算子里所有 HALCON 调用必须 `try/catch (HException&)` 转成 `ToolStatus::Failed`，异常穿出 `run()` 在工作线程里等于 terminate 整个进程。
- 源文件在 `CMakeLists.txt` 里显式列举，不用 GLOB。
- 一次性验证脚本一律放 `.tmp_test/`，任务结束删除。
- 测试通过的判据是**条数**不是退出码。

---

## ⑤ 交付切片

| 切片 | 交付物 |
|---|---|
| S0 | CMake 骨架、`quartz_abi.dll`、插件宿主与指纹校验、空算子插件模板、SimCamera、空运行画面、无头模式 |
| S1-a | 五个算子 DLL：图像源、形状匹配、卡尺、找圆、判定；SimCamera 文件夹回放；记录持帧与显示包；缺省方案 brake_disk 端到端 |
| S1-b | 运行画面（视图几何、HALCON 窗口、属性表与 ROI 编辑）、窄栏与检查项、训练链、关窗自动存 ✓ |
| S2 | 真海康相机、四种触发、池与队列统计、日志与崩溃守卫、看门狗 |
| S3 | MC 3E 与 PC-Link、PLC 读写算子、通信触发、换型 |
| S4 | 主从：链路、执行器、方案分发、件号汇总、失联缓冲、时间同步 |
| S5 | 权限、向导、审计、标定页、像素转物理 |
| S6 | HALCON DL 引擎、异常检测工具、投票与降级、样本落盘 |
| S7 | 对位、画布、ONNX，按需单独立项 |
| T1 | 七个检测算子：斑点、浓淡检测、拟合直线、几何运算、一维码、二维码、OCR；示例方案 `recipes/t1_demo.json` |
