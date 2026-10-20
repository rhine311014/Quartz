# Quartz

工业机器视觉检测软件。HALCON 为核、OpenCV 辅助，按「工程底座 → 视觉内核与经典算法 → AI 推理」三层搭建，内核是 DAG，界面是工位工具链列表加属性表，支持主从多机，检测优先，对位后期扩展。

当前状态：**S1 完成**（五个算子 DLL、文件夹回放、记录持帧与显示包、运行画面与属性表热更新，122 项测试全绿），S2 真海康相机进行中，**T1 完成**（七个检测算子：斑点、浓淡检测、拟合直线、几何运算、一维码、二维码、OCR；示例方案 [`recipes/t1_demo.json`](recipes/t1_demo.json)），**SM 完成**（形状匹配迁到 HALCON 通用形状模型，补齐掩模/负区域/缩放/多实例/原点偏移/检视与 `--eval` 评测，见下面的「⑥ 形状匹配（通用形状模型）」一节）。架构设计见 [`docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`](docs/superpowers/specs/2026-09-02-quartz-architecture-design.md)，逐日改动见 [`DEVLOG.md`](DEVLOG.md)，会话便签见 [`HANDOFF.md`](HANDOFF.md)，验收记录见 [`docs/验收记录-S0a.md`](docs/验收记录-S0a.md)、[`docs/验收记录-S0b1.md`](docs/验收记录-S0b1.md)、[`docs/验收记录-S0b2.md`](docs/验收记录-S0b2.md)、[`docs/验收记录-S0b3.md`](docs/验收记录-S0b3.md)、[`docs/验收记录-S1a.md`](docs/验收记录-S1a.md)、[`docs/验收记录-S1b.md`](docs/验收记录-S1b.md)、[`docs/验收记录-T1.md`](docs/验收记录-T1.md) 和 [`docs/验收记录-SM.md`](docs/验收记录-SM.md)。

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

加新算子或新品牌相机 / IO：`scripts/new_tool.ps1`（从模板算子生成一套源码与用例并登记六处）、`scripts/new_camera.ps1`（从假相机 / 假 IO 生成 C 边界插件并登记），
约定（`ITool` 契约、结果表、引用登记、国际化、深度学习节点、相机 C 接口）见 [`docs/SDK-插件.md`](docs/SDK-插件.md)。界面有中文 / English 两种（系统设置里切，重启生效），译文在 `resources/i18n/`，流程见 `scripts/i18n.py` 文件头。

---

## ② 目录导览

编号按依赖自底向上，只许向下依赖。

| 目录 | 库 | 放什么 |
|---|---|---|
| `src/00工程底座/` | `quartz_foundation` | 有界队列、无锁环形队列、对象池、字节块池、线程宿主、日志、崩溃守卫、看门狗。不认识 HALCON |
| `src/01视觉内核/abi/` | `quartz_abi.dll` | 跨 DLL 的契约：Frame、ITool、ParamSpec、结果表、上下文、注册表接口、插件指纹。主程序与全部算子 DLL 共用同一份 |
| `src/01视觉内核/` | `quartz_vision` | 注册表、插件宿主、Flow、FlowEngine、工位与工位线程、方案、标定表 |
| `src/02引擎/` | `quartz_vision` | HALCON 引擎：进程内初始化与自检、每工位线程预算、运行时与授权信息、FFT 优化数据（OpenCV 桥与推理引擎规划中，见该目录 README） |
| `src/03相机/` | `quartz_vision` + `quartz_cam_<品牌>.dll` | 相机接口、C-ABI 宿主、模拟相机、海康插件，产物在 `plugins/cameras/` |
| `src/04通信/` | `quartz_comm` | 传输乘协议两根轴、通道、通道池、通信触发、三菱 MC 3E、基恩士 PC-Link；算子看不见本库，只经 abi 的 `ICommAccess` 访问通信 |
| `src/05主从/` | `quartz_vision` | 链路帧与消息、执行器接口、本地与远程执行器、从机代理、件号汇总、时间同步 |
| `src/06检测工具/` | `quartz_tool_<名字>.dll` 每算子一个 | 每个子目录一个 SHARED target，两对文件 `XxxTool` 与 `XxxParams` 加 `Plugin.cpp`，产物在 `plugins/tools/`。S1 五个：图像源、形状匹配、卡尺、找圆、判定；T1 新增七个：斑点（`Blob`，灰度阈值分割后按面积筛选计数）、浓淡检测（`Gray`，区域灰度统计量：均值/标准差/极值/极差）、拟合直线（`FitLine`，metrology 直线量测与参考角+容差判定）、几何运算（`GeoCalc`，点/线/圆两两之间距离/夹角/交点/垂距/同心度的纯数学度量）、一维码（`BarCode`，Code128/EAN/UPC 等条码解码）、二维码（`DataCode`，Data Matrix/QR/PDF417 等二维码解码）、OCR（`Ocr`，MLP/CNN 字符识别，含点阵字符闭运算与拒识剔除） |
| `build/<配置>/plugins/tools/` | | 编译产物落点：`quartz_tool_*.dll`，主程序启动时扫描加载 |
| `build/<配置>/testroot/plugins/tools/` | | 测试插件落点：`quartz_tool_fakegood.dll`、`quartz_tool_fakebad.dll`（测试插件，不含模板） |
| `recipes/` | | 示例方案 JSON；`default.json` 是缺省方案；`assets/` 训练产物不入库 |
| `src/07适配层/` | `quartz_ui` | 跨线程信号桥、记录视图、显示降频、本地试跑执行器与通信替身 |
| `src/08权限/` | `quartz_ui` | 角色、能力表、权限闸、审计 |
| `src/09界面/` | `quartz_ui` | 运行画面（视图几何、HALCON 窗口、属性表模型、属性抽屉、窄栏、检查项面板）、工位页、设备页、标定页、系统页、向导、登录 |
| `src/10应用/` | `quartz.exe` | main（组合根）、方案与主从装配、无头与长跑、评测、结果落库与存图 |
| `src/11宿主/` | `quartz_host.dll` | 给上位机加载的纯 C 接口：在上位机进程里装配一套内核，取结果与图像（说明见 `docs/SDK.md`） |
| `src/12通讯插件/` | `quartz_comm_eventlogger` / `quartz_comm_tcptext` / `quartz_comm_mqtt` / `quartz_comm_rest` / `quartz_comm_saveresults` / `quartz_comm_opcua`（出厂插件 DLL） | 通讯插件的 C 边界 `CommAbi.h`（纯 C、header-only；宿主在 `10应用/CommPluginHost`）、插件工具头 `CommPluginKit.h`（Q15c）、出厂插件 `插件/事件记录`、`插件/TCP文本`、`插件/MQTT`（Q15d）、`插件/REST`（Q15e）、`插件/存结果`（Q15f）、`插件/OPCUA`（Q15g）；插件产物 `quartz_comm_<名>.dll` 放 `plugins/comm/`（说明见 `docs/SDK-插件.md` §10） |
| `src/tests/` | `quartz_tests.exe` | `Test*.cpp` 与 `Fake*.h` |
| `docs/superpowers/specs/` | | 设计文档，文件名 `YYYY-MM-DD-<主题>-design.md` |
| `docs/superpowers/plans/` | | 实施计划 |
| `docs/验收记录-S*.md` | | 每个交付切片一份 |
| `config/` | | 默认配置：角色 master/slave、日志级别、路径 |
| `recipes/` | | 示例方案 JSON |
| `model/` | | 模板与模型的临时落点，不入库 |
| `resources/` | | 图标、QSS、rc |
| `scripts/` | | 跑测试、压测、节点健康闸门、截图夹具、打包 |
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

可执行文件与 DLL 落在 `build\Debug\`：`quartz.exe`、`quartz_tests.exe`、`quartz_abi.dll`、`Qt6Cored.dll`、`Qt6Guid.dll`、`Qt6Widgetsd.dll`（自动拷贝）、`platforms\qwindowsd.dll`（Qt 平台插件，缺了 GUI 起不来）、`plugins\tools\`（主程序的算子 DLL）、`testroot\plugins\tools\`（测试用的假插件）；宿主接口 `quartz_host.dll` 与其示例 `quartz_host_probe.exe` 也在这里；静态库 `quartz_foundation.lib`、`quartz_vision.lib`、`quartz_comm.lib`、`quartz_ui.lib` 留在各自的 `build\src\<目录>\Debug\`，运行期不需要它们。

支持两种过滤器，用途不同：

```powershell
# 按用例名过滤（doctest -tc 表达式）。仅限 ASCII 前缀：本项目的用例名是中文，
# 控制台的 ANSI 代码页与源文件里的 UTF-8 字面量对不上，中文通配匹配不到任何用例
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -Filter "*ByteBlockPool*"

# 按源文件名过滤（doctest -sf）。中文用例名一律用这个，文件名全是 ASCII，稳
powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1 -SourceFilter "*TestSimCamera*"
```

测试通过的判据是脚本末行打印的 `RESULT total=122 passed=122 failed=0`，不是退出码。过滤器一条都没匹配上时脚本打印 `NO TESTS MATCHED` 并以 4 退出，不会拿 `total=0` 冒充全绿。

无头模式：`build\Debug\quartz.exe --headless --frames 50 --fps 30 [--width 640 --height 480 --root <目录>] [--solution <文件>]`，装崩溃守卫、起日志与看门狗、HALCON 自检、加载 plugins/tools 下的算子、装配方案跑 StationRunner 并消费约定记录数后有序停机，统计行打到 stdout。退出码：0 = 正常停机；1 = 命令行参数错误；2 = HALCON 自检失败；3 = 等帧超时；4 = 方案装配失败（Comm 触发的工位、相机打不开）或工位/取流启动失败（界面模式不退出：产线进出错态、报警台账记原因、顶栏按钮变「复位」，Q13a 起）；5 = `quartz_abi.dll` 的指纹与 `quartz.exe` 不符（装错版本的 DLL，界面模式弹框报同一条）；6 = 方案加载失败（界面模式不退出：退回临时空方案（不存盘）、产线进出错态，Q13b 起）。`--solution <文件>` 指定方案；缺省用 `recipes/default.json`，没有则跑内建空方案；`--frames` 是累计记录数。缺省方案 `recipes/default.json` 用 `${HALCONEXAMPLES}` 指向 HALCON 示例图，目录不存在退回合成图。

产线控制块（PLC 远程启停、复位、停机，Q13a 起）：本机配置 `config/line_control.json`（不随配方走），没有这个文件就不启用、界面照常直接控制；启用后界面的启停、换型、进调机要先「接管产线」。字段、命令码、握手、错误码与和 MERLIC 的差异见 [`docs/reference/line-control-block.md`](docs/reference/line-control-block.md)。

操作员界面设计（Q14a 起）：调机态顶栏「界面」就地打开界面设计页（照 MERLIC Designer：左上控件库、左下属性、右边视图页签与工作区）——从控件库拖控件进工作区、按像素摆、可重叠（右键改层次）、属性面板改了就生效、停手 0.5 s 自动存到这份方案旁边的 `<方案>.layout.json`；每种角色（操作员 / 工程师 / 管理员）各选一个运行视图，生产态按比例铺满中央区。旧的 12 × 8 格布局文件读的时候自动换算（与原来相差 1–2 px）。细节见 [`src/09界面/README.md`](src/09界面/README.md)「布局/」一行与 ADR 0033。
Q14b 起控件库多了「系统」一类：执行控制（单次 / 启动·停止·复位两颗圆按钮）、执行状态（按产线状态换字与底色），「交互」里多了接管开关；
按钮的「启动 / 停止」跟着产线状态换字、受控没接管时灰，新加「金标巡检」动作（装配工位、以及没有「先停线再测」提醒的检测工位能在生产中巡）。规则与顶栏同一份（ADR 0034）。
Q14c 起「交互」里多了数字调整框、复选框、组合框，连方案里的开放参数（按名字连，属性面板的下拉按控件能改的类型过滤）：操作员改了写进方案、记审计、下一件起生效
（要「修改参数」，操作员弹登录框；受控没接管、从机工位、锁定的参数只读）；标签与正常 / 异常灯也能连开放参数或开放结果（ADR 0035）。
Q14d 起每个视图按角色给访问权限（不能访问 / 只读 / 读写，设计页没选控件时的属性里设），控件库多了「视图选择」：对话框按钮（把另一个视图弹成对话框）、
选项卡视图（几个视图做成页签，按角色滤掉不能访问的）；只读视图里改参数与控制执行的控件灰（ADR 0036）。
Q14e 起「数据可视化」多了表格（格子连开放参数 / 结果，多个值往后铺）与函数图（最近 N 件的趋势、或本件的一串值），「样式」多了图片框；
视图可设背景图，运行画面画视图的背景色与背景图；开放结果的多个值整串到界面（只给显示，PLC 结果区照旧只要首值，ADR 0037）。
Q14f 起「交互」补齐滑动条、单选按钮组、文本框（都连开放参数，改了走同一条「修改参数」的路）。
Q14g 起设计页里写的界面文字可以翻译（属性面板直接填，或导出 / 导入 Qt 的 `.ts`），「语言选择」控件在运行画面当场切（程序自己的文字照旧下次启动换）；设计页工作区多一个「100%」档位（Ctrl+0）。

主从统一启停（Q13f 起）：从机受主机控制——开机不自动运行，主机在连续运行时按从机心跳里的产线状态带它起，主机停止 / 中止 / 停机 / 复位与退出时带它停（等从机应答再停链路）；从机的链路随装配起，停着也连得上；硬触发 / 连续触发的远程工位，件号基准在从机开始连续运行那一拍立；主机主从状态条显示每台从机的产线状态，从机出错进主机报警台账（从机停机时链路随之拆掉，主机看到离线）。细节见 [`src/05主从/README.md`](src/05主从/README.md)「主从统一启停」一节。

IO 控制线（PLC 经数字 I/O 线单次运行、准备配方、复位、启停，Q13e 起）：本机配置 `config/line_io.json`，没有这个文件就不启用；设备由 Quartz 自己开、全程常驻，方案的 `io.devices` 不能再用同一台。可与产线控制块同时启用。信号、时序、Ready / Error 的口径与和 MERLIC 数字 I/O 插件的差异，以及装配工位的数字 I/O 触发（向导「触发来源」选「数字 I/O」），见 [`docs/reference/line-io.md`](docs/reference/line-io.md)。

通讯插件（MQTT / REST / OPC UA / TCP 文本 / 存结果……，Q15 起，照 MERLIC 通讯插件）：插件放 `plugins/comm/`，实例配在本机 `config/comm_plugins.json`（编号、插件、名字、启用、访问等级 monitor / control / both、日志级别、参数；没有这个文件就没有实例），启用的开机就起。
插件收事件（状态、就绪、配方、作业开始、结果、错误、动作做完）、发动作（码同 PLC 命令码，来源记「插件:<实例名>」）；运行着的 control 实例算受控来源：界面启停与重装要先接管，**开机也不自动运行**（等插件的启动动作）。写插件见 [`docs/SDK-插件.md`](docs/SDK-插件.md) §10。
出厂插件（Q15c 起）：`tcptext`（TCP 文本行协议：PLC / 机器人 / 上位机发 `START` / `STOP` / `PREPARE <号>` / `STATUS`…，回 `OK` / `ERR`，结果按模板推一行；服务端或客户端；对接方看 [`docs/通讯插件-TCP文本.md`](docs/通讯插件-TCP文本.md)）、
`eventlogger`（事件记录示例：每个事件写进实例日志、可选按日写文件）、`mqtt`（Q15d 起：连 MQTT broker，主题与 JSON 照 MERLIC MQTT 插件，对接方看 [`docs/通讯插件-MQTT.md`](docs/通讯插件-MQTT.md)）、`rest`（Q15e 起：内嵌 HTTP 服务，缺省 `http://127.0.0.1:8040/`，端点照 MERLIC REST 插件，对接方看 [`docs/通讯插件-REST.md`](docs/通讯插件-REST.md)）、`saveresults`（Q15f 起：每条结果写一行 CSV，缺省目录 `%LOCALAPPDATA%\Quartz\results`，格式照 MERLIC save-results，看 [`docs/通讯插件-存结果.md`](docs/通讯插件-存结果.md)）、`opcua`（Q15g 起：内嵌 OPC UA 服务器，缺省 `opc.tcp://127.0.0.1:48010`，节点与方法照 MERLIC OPC UA 插件，只 None + 匿名，看 [`docs/通讯插件-OPCUA.md`](docs/通讯插件-OPCUA.md)；依赖 quartz.exe 旁的 open62541.dll；构建机的 vcpkg 没装 open62541 时 CMake 跳过这个插件）。
新插件用 `scripts/new_comm_plugin.ps1` 起步。
现场在设备窗口「通讯」页（Q15b 起，照 MERLIC「通讯」选项卡）加实例、按插件声明的参数分组改、启停、看实例日志；改了就生效（运行中的停手 1.5 秒重起一次），校验有错的不生效；增删改启停要「通讯设置」权限、记审计（密码打码）。产线控制块、IO 控制线作为内置条目只看状态。

缺省配方与上次用的配方（Q13b 起）：本机 `config/recipes.json`，配方管理里「设为缺省」；界面模式开机顺序 `--solution` → 缺省配方 → 上次配方 → `recipes/default.json` → 内建缺省（无头照旧：`--solution` → `recipes/default.json`）。配置里点名的文件不在了才往下退；**文件在、但装不上不往下退**：退回临时空方案（不存盘）、产线进出错态，修好之后在顶栏换到它。方案库只认配方（`.recipe.json` 或带 `stations` 的整份方案），扫描时把配方号写死进文件；同一份配方拷出来的副本撞号时用临时号（PLC 换不到），在配方管理里「重新分号」或删掉。

生成本机 FFT 优化数据：`build\Debug\quartz.exe --optimize-fft=宽x高[,宽x高] [--root <目录>]`，逐个图幅跑 `optimize_rft_speed`（每个图幅几秒），写进 `<root>/config/halcon_fft_optimization.dat` 后退出（0 = 成功；1 = 参数错或生成失败）。之后每次启动自动读，表面纹理节点的 FFT 模式在大图上快 16–20%。每台机器生成一次，换机器或升级 HALCON 后重新生成。部署前必读 [`docs/部署红线-HALCON.md`](docs/部署红线-HALCON.md)（加密狗机器必须装 CodeMeter Runtime、任何 HALCON 线程不许实时优先级、授权到期提示等）；29 门讲义精读的结论与落地情况见 [`docs/HALCON讲义精读汇总-2026-09-29.md`](docs/HALCON讲义精读汇总-2026-09-29.md)。

统计行示例（`recipes/default.json` 的刹车盘五算子链，`--frames 20 --fps 20`）：

```
station 工位1 runs=20 ok=20 pass=20 notOk=0 aborted=0 timeouts=0 avgUs=6303 pushed=20 popped=20 dropped=0 expired=0 peak=1
node 工位1/判定 avgUs=135 notOk=0
node 工位1/形状匹配 avgUs=3803 notOk=0
```

`pass=` 是判定算子/各节点 AND 的通过数，`ok=` 是引擎「全部节点 Ok」的数——两者口径不同：一个节点抛异常/超时会让 `ok` 减少，但只有判定算子判不合格（或它的上游节点判不合格）才会让 `pass` 减少。

`node …/… notOk=` 是**每节点**的精确失败计数，**不经任何节流**，而且**已停用的节点不算**（`Skipped` 与 `Ok` 并列算通过，口径同 `DisplayPack.cpp:23`——停用是用户的处置，不是故障）。

**节点健康闸门**：

```powershell
powershell -ExecutionPolicy Bypass -File scripts\check_node_health.ps1 -Solution recipes\aa_corner.json
```

判据是末行 `NODEHEALTH nodes=8 bad=none exit=0 verdict=PASS`。退出码专号专用：`0` 通过；`2` 工位起不来（最严重，一帧都没跑，脚本会把 `start failed:` 那句真因打出来）；`3` 有节点 `notOk > 0`；`4` 无头说没事而日志里有节点失败 WARN（两条信号不一致，不放过）；`5` 方案或 exe 找不到。

**为什么需要这道闸门**：引擎对节点失败写的是 `QZ_LOGW`（`[WARN ]`，**不是** `[ERROR]`），还被 `LogThrottle` 按 5 秒窗口压成稀疏行。也就是说——**一个 100% 失败的节点能一路走过「当日 `[ERROR]` 0 条」那道闸门**。09-23 就这么漏过去一次：用户方案里一个景深融合节点配成单键，整个工位起不来，而全量构建、1088 条用例、GUI 干净退出、实机截图四道闸门一条都没响。

底座的 `Logger` 与 `Watchdog` 单例故意泄漏、永不析构（析构顺序由首次调用决定，崩溃处理器与巡检线程可能在静态析构期还在用它们），所以进程退出前必须显式调一次 `quartz::foundation::shutdownFoundation()`：顺序是崩溃守卫不停 → 工位线程由应用自己停 → 看门狗 → 日志垫底（日志最后停，前面几步的停机日志才落得了盘）。

---

## ④ 编码约定

- 变量 camelCase；成员 `m_` 加类型前缀（`m_nWidth`、`m_strPath`、`m_pScene`、`hoImage`、`htRow`）；文件 PascalCase。
- 注释以 `YYYYMMDD ZJH` 开头，逐行写「为什么」不写「做了什么」。
- 算子里所有 HALCON 调用必须 `try/catch (HException&)` 转成 `ToolStatus::Failed`，异常穿出 `run()` 在工作线程里等于 terminate 整个进程。
- 源文件在 `CMakeLists.txt` 里显式列举，不用 GLOB。
- 一次性验证脚本一律放 `.tmp_test/`，任务结束删除。
- 测试通过的判据是**条数**不是退出码。
- 格式：仓库根的 `.clang-format`（clang-format 22，VS 自带 `VC\Tools\Llvm\x64\bin\clang-format.exe`）**只用于新写与改动的行**——`git clang-format`（只改暂存区里改过的行）或 `git clang-format --diff`（只看）；前提是把 VS 的 `VC\Tools\Llvm\x64\bin` 加进 PATH（同目录带着 `git-clang-format` 与 `.bat` 包装）。不整文件格式化、VS 里不开「保存时格式化」：存量里手工对齐与一行多语句的写法很多，整文件格式化会改动约两成的行，淹没真改动、制造合并冲突。
- 编辑器：`.editorconfig` 统一 UTF-8、结尾换行、去行尾空白、4 空格缩进；`.ps1` 一律**带 BOM** 的 UTF-8（Windows PowerShell 5.1 把无 BOM 脚本按 ANSI 读，中文注释会让脚本报莫名的语法错）。换行符交给 `.gitattributes`。
- 告警：`/W4` 之外顶层还定义了 `QT_CC_WARNINGS`（否则 Qt 头会替你关掉 C4244 / C4800 / C4706 收窄告警）并开了 `/w44062`（switch 漏处理枚举值且没有 default）。一律零告警。
- 分层与注释规则由用例 `src/tests/TestSourceRules.cpp` 钉住：include 方向按设计文档 §3、检测工具插件之间不互相依赖、界面层只有 `HalconView` 直接调 HALCON 绘图算子、注释里不写本项目文件的「文件:行号」（改引用函数 / 成员名）。存量违例列在用例的例外清单里，只许越收越短。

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
| SM | 形状匹配升级到 HALCON 通用形状模型：掩模、负区域、缩放容差、多实例、原点偏移、模型检视、`quartz.exe --eval` 评测（见 ⑥） |
| P7 | 深度学习推理（S6 的推理部分）：接姊妹项目 QuartzDeepLearningTool 的交付包，分类 / 异常检测 / 分割三个节点（`44`–`46`），CPU / GPU / TensorRT 包；中央推理引擎、投票与降级、样本页另立（设计 [`docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md`](docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md)，验收 [`docs/验收记录-P7.md`](docs/验收记录-P7.md)） |
| P8 | M6e 剩余：趋势边缘（`47`，沿一条边逐点找边看走势——缺口 / 毛刺 / 突变）、OCR 的字模比对 OCV（逐字查缺笔 / 多墨）；脚本节点与「不做脚本」原则冲突，用户定为不做（设计 [`docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md`](docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md)，验收 [`docs/验收记录-P8.md`](docs/验收记录-P8.md)） |

---

## ⑥ 形状匹配（通用形状模型）

`src/06检测工具/02形状匹配/` 的 `ShapeMatch` 算子从 HALCON 经典形状模型 API（`create_shape_model` / `find_shape_model` 家族）迁到**通用形状模型**（`create_generic_shape_model` + `train_generic_shape_model` + `find_generic_shape_model`）。**旧键一个没改，旧方案 JSON 原样能读**；新键的缺省值就是升级前的行为。设计见 [`docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`](docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md)，验收与实测数字见 [`docs/验收记录-SM.md`](docs/验收记录-SM.md)。

### 参数三层

属性表按 `ParamTier` 分三层显示：**现场层**（默认展开）、**判定层**（合格判据）、**专家层**（折起）。角度对外一律**度**，内部才换算弧度。

**现场层**

| 键 | 缺省 | 一句话 |
|---|---|---|
| `modelRoi` | `0,0,100,100`（rect1） | 参考图上的模型区域，可在图上画 |
| `train` / `editMask` / `editClutter` / `inspect` | — | 四个按钮：训练、编辑掩模、编辑负区域、模型检视 |
| `minScore` | 0.5（0.1–1） | 查找阈值 → `min_score` |
| `angleStart` / `angleExtent` | −180° / 360° | 角度搜索区间，内部换算 `angle_end` |
| `maxOverlap` | 0.5（0–1） | 多实例允许的重叠率 |
| `numMatches` | 1（1–100） | 最多返回几个实例；标量输出永远是第 1 个 |
| `sortBy` | `score` | 实例排序：`score` / `row` / `col` |
| `scaleMode` | `none` | `none` 不缩放（旧行为）/ `iso` 各向同性 / `aniso` 各向异性 |
| `isoScaleMin` / `isoScaleMax` | 0.9 / 1.1 | `scaleMode=iso` 时显示 |
| `scaleRowMin` / `scaleRowMax` / `scaleColMin` / `scaleColMax` | 0.9 / 1.1 / 0.9 / 1.1 | `scaleMode=aniso` 时显示 |

**判定层**

| 键 | 缺省 | 一句话 |
|---|---|---|
| `scoreMin` | 0.7（0–1） | 实例 1 的分数下限 |
| `countMin` | 1（0–100） | 找到个数下限；0 = 不判个数 |

**专家层**

| 键 | 缺省 | 一句话 |
|---|---|---|
| `imageFrom` | `图像源.image` | 输入图在结果表里的键 |
| `refImage` / `modelFile` / `maskFile` / `clutterFile` | 空 | 四个资产路径（相对 `recipes/`），由编辑器写，手改后果自负 |
| `trainRequest` | 0 | 训练计数，编辑器每次「训练/完成」+1，算子据此重训 |
| `numLevels` | 0（0–10） | 金字塔层数，0 = auto |
| `contrast` / `contrastLow` | 0 / 0（0–255） | 滞后阈值的高阈 / 低阈，0 = auto；`contrastLow ≤ contrast` |
| `minContrast` | 0（0–255） | 查找时边缘至少要有的对比度，抗噪；0 = auto |
| `polarity` | `use_polarity` | → `metric`：`use_polarity` / `ignore_global_polarity` / `ignore_local_polarity` |
| `maxDeformation` | 0（0–32） | → `max_deformation`，像素 |
| `greediness` | 0.9（0–1） | 0 = 穷举（慢但不漏），1 = 最贪婪（快但可能漏） |
| `subpixel` | `least_squares_high` | 五档；**唯一一个缺省与升级前不同的键**（原 `least_squares`） |
| `timeoutMs` | 0（0–60000） | 毫秒，0 = 不限；超时按「未找到」处理，状态仍是 Ok |
| `originRow` / `originCol` | 0 / 0（±10000） | 原点偏移，相对训练域重心、参考图方向、像素 |
| `clutterContrast` | 0（0–255） | 负区域内计杂波的对比度门槛，0 = auto；须 ≥ `minContrast` |
| `maxClutter` | 0.1（0–1） | 负区域内杂波分数超过它的实例被剔除 |

### 资产文件

都落在 `recipes/assets/<工位>/`，方案里存相对路径，读侧走 `abi::resolveRecipePath`；`recipes/assets/` 不入库。公共 stem = `modelFile` 去最后一个扩展名（`modelFile` 为空时用 `refImage` 去最后一个扩展名，即 `<节点>.ref`）。

| 文件 | 谁写 | 谁读 | 内容 |
|---|---|---|---|
| `<节点>.ref.png` | 编辑器「训练」 | 算子 | 参考图 |
| `<节点>.ref.gshm` | 算子 `train()` | 算子 `loadModel()` | 通用形状模型（后缀 `.gshm`，区别于经典 `.shm`） |
| `<节点>.ref.contours.hobj` | 算子 `train()` | 「检视」 | 第 1 层模型轮廓，**设完原点之后**取，模型坐标系 |
| `<节点>.ref.model.json` | 算子 `train()` | 「检视」 | 训练摘要：训练域重心、原点、ROI、对比度低/高/最小、层数、训练时刻 |
| `<节点>.mask.hobj` | 编辑器掩模会话 | 算子 `train()`、「检视」 | 掩模区域（参考图坐标）；训练域 = ROI − 掩模 |
| `<节点>.clutter.hobj` | 编辑器负区域会话 | 算子 `train()`、「检视」 | 负区域（参考图坐标） |

### 训练 / 编辑掩模 / 编辑负区域 / 检视

1. 工位页选中形状匹配节点，运行画面**冻结**一帧（或已有参考图），在图上画出 `modelRoi`。
2. 点**「训练」**：当前冻结帧存成 `<节点>.ref.png`，`trainRequest` +1；算子下一次 `applyParams` 时建模，落 `.gshm` / `.ref.contours.hobj` / `.ref.model.json`。
3. 点**「编辑掩模」**：底图切到参考图、预览条变成区域编辑条、冻结键与工位下拉禁用。选形状（矩形/圆/多边形，多边形先在下拉里选 4/6/8/12 个初始顶点）→「新图形」在图上画 →「加入」把它并进累计区域（半透明叠显）→ 可以继续画下一个形状再「加入」→「撤销」去掉最后一笔、「清空」全清 →「完成」把累计区域裁到参考图图幅后写 `<节点>.mask.hobj`、回填 `maskFile`、`trainRequest` +1（触发重训）；「取消」不改文件也不改参数。再次进入会载入现有区域，可继续追加。
4. 点**「编辑负区域」**：操作与掩模完全一样，只是颜色不同、写的是 `<节点>.clutter.hobj` 与 `clutterFile`。负区域若与模型轮廓相交或过近，HALCON 训练时抛 #8515，算子把它译成中文提示（文案含「相交」）。
5. 点**「检视」**：在参考图上只读叠显模型轮廓、训练域矩形、掩模、负区域与原点十字，信息条回显自动估计出来的对比度（低/高/最小）、金字塔层数与训练时刻；点「关闭」回到实况。会话期与检视期一律拒绝 ROI 编辑与其它按钮，避免叠加两个编辑态。

### 与旧方案的兼容

- 旧方案 JSON 直接能开，形状匹配节点会多出「缩放」组与几个专家键，缺省值 = 旧行为（`scaleMode=none`、`numMatches=1`、无掩模/负区域、原点偏移 0、`polarity=use_polarity`）。
- 模型文件后缀改成 `.gshm`。旧 `.shm` **不再读取**：有参考图时首次运行自动重训出 `.gshm`（与「第一次还没有模型」的路径完全相同），无参考图则报 ConfigError，文案含「旧版」。
- **注意**：若旧方案里 `modelFile` 显式填了以 `.shm` 结尾的路径，它每次加载都会被判成旧版而重训一次、永不收敛（裁定 T3-3）。把该键改成 `.gshm` 或**直接清空**（清空时 stem 由 `refImage` 派生），一次改完即可。
- 唯一的行为差异是 `subpixel` 缺省从 `least_squares` 提到 `least_squares_high`：旧方案里显式存过 `subpixel` 的按存的走，没存的会换到更高精度档。

### `quartz.exe --eval`：经典基线 vs 通用引擎

`build\Debug\quartz.exe --eval <config.json>` 不开界面，按配置在图集上把**经典 API 内联基线**（`classic`）与**真插件**（`generic`，走 `PluginHost` 加载 `quartz_tool_shapematch.dll`）跑同一批图，输出对比报告。仓库里的配置是 [`evals/shapematch/halcon_sets.json`](evals/shapematch/halcon_sets.json)（9 个 HALCON 示例图集）。

```json
{
  "imageRoot": "<图集根目录，绝对路径>",
  "outputDir": "../../eval_out/sm",
  "engines": ["classic", "generic"],
  "cases": [
    { "name": "board",                                   // 唯一，同时是 CSV 文件名
      "ref": "board/board_01.png",                       // 参考图，相对 imageRoot
      "modelRoi": [450, 470, 580, 755],                  // [r1, c1, r2, c2]
      "params": { "minScore": 0.6 },                     // 键名与算子参数完全一致，两条引擎共用
      "natural":   ["board/board_0*.png"],               // 自然图（无真值），通配
      "negatives": ["pen/pen-0*.png"],                   // 负样本，found=true 记误检
      "clutterCircles": [[700.6, 548.6, 21.6]],          // 可选，[row, col, radius]，并成负区域喂给通用引擎
      "synthetic": { "count": 60, "seed": 1,             // 可选，合成样本带解析真值
                     "seedRounds": 3,                    // 可选，缺省 1，范围 1–20：第 r 轮用种子 seed+r 再采 count 个
                     "rotDeg": [-180, 180], "scale": [1, 1], "shiftPx": [-60, 60],
                     "occlusion": [0, 0.25], "brightness": [-40, 40], "noiseSigma": [0, 8] },
      "gates": { "detectRateMin": 0.85 },                // 可选，逐用例门槛：键名同全局，写了就**整段**覆盖全局
      "compareToClassic": false }                        // 可选，缺省 true；false = 该用例不参与「通用不劣于经典」
  ],
  "gates": { "detectRateMin": 0.9, "falsePosRateMax": 0.0,
             "posErr3SigmaMax": 0.5, "angleErr3SigmaMax": 0.5 }   // 可选；不写则只跑「通用不劣于经典」
}
```

（上面的 `//` 只是说明，真配置文件里不能有注释。）`outputDir` 相对**配置文件所在目录**解析。

- **`cases[].gates`**：键名与全局 `gates` 完全相同，写了就**整段**覆盖全局（不是逐键合并——否则「只想放宽检出率」的用例会悄悄继承全局其余三条，读配置时分不清哪条在生效）。不写则落回全局。图集难度差得远时用它，别去松全局那条线。
- **`cases[].compareToClassic`**：缺省 `true`。为 `false` 时该用例**不参与**「通用不劣于经典」的无条件门槛，但两条引擎照跑、汇总表与 CSV 照出。给的是参数刻意不对等的用例（例如只给通用侧 `maxDeformation`，经典 API 根本没有这个参数）——比的不是同一件事，硬比只会得到一个必然的假红。
- **`synthetic.seedRounds`**：缺省 1（= 只用 `seed` 采一轮，与之前逐字节一致）。第 r 轮（r 从 0 起）用种子 `seed + r` 重采 `count` 个样本，总样本数 = `count × seedRounds`，CSV 的 `image` 列写成 `synth-<轮>-<全局序号>`。用途是把样本量拉上去而不必改 `count`：下面「不劣于经典」的容差是「1 个样本」，样本越多这条容差能藏住的真实差距越小。越界（<1 或 >20）直接报配置错误，不静默钳制。
  - 几何量（旋转/缩放/平移/遮挡/亮度/噪声幅值）走 `std::mt19937(seed + r)`，噪声图本身走 HALCON 的 `set_system('seed_rand', seed + r)`——**两者用的是同一个用例自己的 `seed` 加同一个轮号**，所以一轮里的几何与噪声同源、单个用例可以脱离整批单独复现（改别的用例的 `count` 不会影响它）。
- **仓库里的那份配置**（`evals/shapematch/halcon_sets.json`）：9 个用例都写了 `synthetic.seedRounds: 3`（有合成谱的 5 个）与逐用例 `gates`，全局 `gates` 是各用例里最宽的一套（只在用例漏写 `gates` 时兜底）；`metal-parts` 写了 `compareToClassic: false`（只有它给了通用侧 `maxDeformation=4`，经典 API 没有对应槽位）。门槛数值的来源与口径见 [`docs/验收记录-SM.md`](docs/验收记录-SM.md) §5.5。
- **那批门槛是怎么推出来的**（要改门槛、或给新图集配门槛时照这个来）——实测列一律取跑批产出的 `summary.json` 里该用例的 **`generic` 行**（`gates` 只卡通用引擎）：

  | 键 | 公式 | 取整方向 | 缺省 |
  |---|---|---|---|
  | `detectRateMin` | 实测 `detectRate` **− 0.02** | **向下**取两位小数 | 必写 |
  | `falsePosRateMax` | 实测 `falsePosRate` **+ 0.01**（上限 1） | **向上**取 3 位有效数字 | 必写 |
  | `posErr3SigmaMax` | 实测 `pos3Sigma` **× 1.5** | **向上**取 3 位有效数字 | 实测为 0 或非有限 ⇒ **不写该键** |
  | `angleErr3SigmaMax` | 实测 `ang3Sigma` **× 1.5** | **向上**取 3 位有效数字 | 同上 |

  两条纪律：① **min 门槛向下取、max 门槛向上取**——取整这一步本身绝不能把一条刚好压线的用例判红；② **门槛必须与它要评判的那一次跑同源**。样本量一变（例如把 `seedRounds` 从 1 改成 3）检出率与 3σ 就会跟着变，拿旧门槛卡新跑批只会得到一次假红。**但同源也有代价**：任何一次跑都能给自己推出一套全绿的门槛，所以这套值证明的是「这一次跑内部自洽」，**不能**证明没有退化——要看退化得比历次的**实测值**，不是比门槛。所以门槛应当**定死一次之后只跑不改**，再改就当成一次显式的基线变更。全局 `gates` 取各用例里每个键最宽的那一个值。
- **退出码**：`0` = 跑完且门槛全过；`2` = 跑完了但有门槛未过（`gates` 只卡 `generic`，用例级优先于全局；另有一条无条件门槛「通用不劣于经典」，见下条）；`1` = 配置错误、图读不出、训练失败、插件加载不上等运行错误。
- **「通用不劣于经典」的容差**：检出率 `generic ≥ classic − 1/正样本数`、误检率 `generic ≤ classic + 1/负样本数`（负样本为 0 时这一条不比）、位置 3σ `generic ≤ classic × 1.05 + 0.01`（两侧都是有限数时才比）。前两条的「1 个样本」容差是实测定下的：两条引擎在同一批图上仍会有个别落在 `minScore` 线附近的样本一个找到、一个没找到，那是亚像素细化与金字塔层数的实现差异，不是回归；差到 2 个样本就一定报。门槛未过的行会把实测值、基线值和容差三个数一起写出来（例：`board: 通用检出率 0.4444 低于经典 0.5111 超出 1 个样本的容差 0.0222`）。
- **产物**：`<outputDir>/<case>-<engine>.csv`（每图一行，22 列：`case,engine,image,kind,truthRow,truthCol,truthAngle,truthScale,row,col,angle,scaleRow,scaleCol,score,clutterScore,count,found,timeMs,errPos,errAngle,errScale,error`；未命中/该引擎不产出的量写空单元格；末列 `error` = 这一次 `find` 本身是否报错，0/1）、`summary.md`（每 `case×engine` 一行的汇总表 + 末尾门槛未过的原因行）、`summary.json`（同样的数字，机器可读）、`work/`（通用引擎训练时落的中间资产）。`eval_out/` 已在 `.gitignore` 里，不入库。
- **耗时口径**：`timeMean`/`timeP95` 与汇总表的「耗时」列**只统计 `error=0` 的行**——出错那一次的耗时是异常路径提前返回的时间，混进去只会把耗时拉低、看着像变快了。被剔掉了几行看汇总表的「出错」列（`summary.json` 里是 `errors`）。检出率的分母不受影响：出错仍然算「这个正样本没找到」。
