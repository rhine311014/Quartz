# Quartz 插件 SDK（检测工具 / 相机 / IO / 运动 / 通讯）

> 这份讲**往 Quartz 里加东西**：新的检测算子、新品牌的相机、IO 设备、运动控制器或对外通讯方式（通讯插件，§10）。**上位机调用 Quartz** 的接口（quartz_host.dll）见 [`SDK.md`](SDK.md)。
> 设计依据：[`superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`](superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md)（P6i、国际化裁定 P6-a … P6-n）、
> 架构 [`superpowers/specs/2026-09-02-quartz-architecture-design.md`](superpowers/specs/2026-09-02-quartz-architecture-design.md) §5.7（插件 ABI）。

## 0. 两种插件，边界完全不同

| | 检测工具插件 | 相机 / IO / 运动 / 通讯插件 |
|---|---|---|
| 边界 | **C++ 对象**（`ITool` 虚接口，`src/01视觉内核/abi/`） | **C 函数表**（`src/03相机/CameraAbi.h` / `IoAbi.h` / `MotionAbi.h`、`src/12通讯插件/CommAbi.h`） |
| 版本校验 | 指纹**逐字段严格相等**：同工具链、同 Qt、同 HALCON、同 Debug/Release、同 `kAbiVersion` | 只比一个版本号：主版本相等、次版本 ≤ 宿主 |
| 能用什么 | Qt Core、HALCON（经 `quartz_abi` 传递），`src/06检测工具/00公共/` 的头文件 | 只有 C / C++ 标准库与厂商 SDK——**不链 Qt、不链 HALCON** |
| 产物 | `build/<配置>/plugins/tools/quartz_tool_<名>.dll` | `plugins/cameras/quartz_cam_<名>.dll`、`plugins/io/quartz_io_<名>.dll`、`plugins/motion/quartz_motion_<名>.dll` 或 `plugins/comm/quartz_comm_<名>.dll`，旁边一份同名 `.json` 清单 |
| 起步 | `scripts/new_tool.ps1` | `scripts/new_camera.ps1`；通讯插件 `scripts/new_comm_plugin.ps1`（§10） |

指纹不符的工具插件会被跳过，原因写在系统页与日志里；相机插件主版本不符同理。改一个算子只编它自己的 target，重启 `quartz.exe` 即生效。

## 1. 新算子：一条命令起步

```powershell
powershell -NoProfile -File scripts/new_tool.ps1 -Name EdgeCount -Display 数边 -Hint "数一数边缘有几条" `
    -Category Measure -Purpose Dimension,Defect -Aliases 边,计数 [-PerInstance Eligible] [-DryRun]
```

它从 `src/06检测工具/00模板` 复制一套 `XxxTool.h/.cpp`、`XxxParams.h/.cpp`、`Plugin.cpp`、`CMakeLists.txt`（目录 `NN显示名`，序号自动取下一个），
从 `src/tests/TestTemplatePlugin.cpp` 复制一份用例，并登记六处：

| 登记处 | 作用 |
|---|---|
| `src/06检测工具/CMakeLists.txt` | `add_subdirectory` |
| `src/tests/plugins/CMakeLists.txt` | `add_dependencies(quartz_tests quartz_tool_<名>)`——只编 `quartz_tests` 也会带上它，不然干净克隆上用例找不到 DLL |
| `src/tests/CMakeLists.txt` | 用例源文件 |
| `src/09界面/主题/ToolCatalog.cpp` | 工具箱：显示名、类别、按目的选的标签、说明、搜索别名（`QT_TRANSLATE_NOOP` 包着，英文界面按它译） |
| `src/01视觉内核/InstanceRegions.cpp` | 逐个检测时怎么对待它（`Eligible` 能逐个跑 / `Consumer` 在外面用结果 / `Cannot` 要多张图或单一参考）——没登记的类型体检会报「没登记能不能逐个跑」 |
| `src/tests/TestFieldDecl.cpp` | 算子总数钉死（加了算子就要改，顺带想一想输出字段声明对不对） |

生成的算子行为与模板算子相同（能加载、能跑、`load(save())` 恒等），所以生成完立刻是绿的：

```bash
cmake --preset vs2026
cmake --build build --config Debug
build/Debug/quartz_tests.exe -sf="*TestEdgeCount*"
```

然后把算法写进 `run()`、参数写进 `XxxParams`，用例改成验算法。**新子目录必须重跑 `cmake --preset`**（VS 生成器不会自己发现配置过期，见 README「CMake 陷阱」）。
脚本不改 README 与 `NodeRefs.cpp`（见 §4），也不碰译文表（见 §5）。

## 2. 算子的契约（`ITool`）

| 成员 | 约定 |
|---|---|
| `typeName()` | 类型名，**进方案文件与主从参数签名**——定了就别改（显示名随便改） |
| `displayName()` / `category()` | 界面用的中文原文（英文界面在显示处查表，见 §5） |
| `paramSpecs()` | **静态**声明（函数内 static 表），不跑也能问；界面按它渲染属性表，没有手写的算子对话框。用 `00公共/ToolHelpers.h` 的 `spec(...)` 建 |
| `outputFields()` | 自描述输出字段（§3） |
| `applyParams(params, pErr)` | 收到的是宿主**已按规格校验、钳位过**的值集（`ParamSet::validate` 是钳位不是拒绝）。单键范围交给 `varMin / varMax`，这里只写**跨键约束**（例：`scaleMax ≥ scaleMin`），不满足就 `*pErr` 说清并返回 false |
| `run(ctx)` | **绝不抛异常**：全部 HALCON 调用 `try { … } catch (HalconCpp::HException& e)` 转成 `ToolStatus::Failed` + `ctx.strError`；异常穿出 `run()` 在工作线程里等于结束整个进程。业务上「没找到 / 不合格」是 `Ok` + `ok=false`，`Failed` 只给真出错 |
| `save(o)` / `load(o)` | `load(save())` 恒等（用例会查） |

参数规格要点（`src/01视觉内核/abi/ParamSpec.h`）：

- `ParamType`：`Bool / Int / Double / Text / Enum / Button / Roi / File / Folder`；`Roi` 的形状写在 `lstEnumText[0]`（`rect1` / `rect2` / `circle`），值是 JSON 对象。
- `ParamTier`：`Field`（现场档）/ `Judge`（判定档，上下限，在调机态「④ 判定」上下限总表里改；原来的节点设置窗口判定页已于 20261111 撤掉）/ `Expert`（专家档）/ `Display` / `Hidden`（不上属性表，键仍在、值仍在、算子照读）。
- `strGroup` 分组、`strTip` 悬停提示（写「为什么调、往哪调」，范围与缺省属性表会自己补）、`strSuffix` 单位、`lstEnumText / lstEnumValue` 枚举文字与取值、
  `strDependKey + lstShowWhen` 依赖键（取值不在里面时这一行藏起来、这个参数不读）、`bOddOnly` 只收奇数。
- 输入图参数统一叫 `imageFrom`（值「节点.image」，缺省「图像源.image」）：连线会自动改绑，不用手填。

线程：一个算子实例只在一个工位线程上跑；不要用全局可变状态。节拍敏感：`run()` 里不做文件 I/O 以外的阻塞等待。

**示教 / 训练这类「点一下做一次」的请求用递增计数器**（`ParamType::Int`、专家档、缺省 0；界面点一次加一）：`applyParams` 只记下「与上次不同 = 点了」——
第一次装参数（打开配方，计数器早就不是 0）不算；两次装参数之间没跑过 `run()` 时用 `||` 累积，别让后一次冲掉前一次。真正的动作放进 `run()` 拿当前帧做、做完清掉，
失败就说清是哪一帧、为什么（配置错误），不悄悄留到下一帧。落盘的资产先写临时文件再改名、按路径互斥：设置窗口与本地执行器可能是同一节点的两个实例在读写同一个文件。
现成的例子：差分比对的四个计数器、OCR 的 `ocvTeachRequest`（`16OCR/OcvTemplates.*`）。

**可复用的公共件**（`00公共/`，header-only 的直接包含，带 `.cpp` 的编进自己的插件）：`ToolHelpers.h`（`spec` / `field` / ROI 摆放 / 叠加）、
`CaliperPath.h`（沿线 / 圆弧均布卡尺、量测方向垂直于路径、有符号单边位置、量测句柄缓存——卡尺阵列与趋势边缘共用）、
`TrendAnalysis.h`（一串边位置的走势：拟合 / 中位数基准、缺陷段、突变，纯函数、不碰 HALCON）、`DlPackage.*` / `DlNode.h`（§8）。
计算规则的表达式引擎与规则解析（`Expr.*` / `CalcRules.*`）在 `01视觉内核/abi/`、编进 `quartz_abi.dll`——界面、内核、计算插件三方共用，链 `quartz_abi` 即得。

## 3. 结果表约定

- 键是「节点名.字段名」（`ResultTable`）。字段名不能带点。
- `outputFields()` 声明每个字段：`FieldDesc{strName, strDisplay, nType, strUnit, bMultiRow, nElemType, strAxis}`。列表字段必须声明元素类型（`nElemType`）与轴（`strAxis`，同轴的列表等长同序）；标量不带元素类型与轴（`TestFieldDecl` 逐个查）。
- 保留字段（`abi/CheckItem.h`）：`ok`（bool，本节点判定）、`items`（检查项列表）、`overlay`（叠加列表）、`base`（基准坐标系）。
- **检查项**（`CheckItem`）：`strName` 是 **SPC / 改限 / 记录的键**——用固定的中文原文，**不要**随界面语言变（英文界面在显示处查表）；`strUnit` 单位；`dMin / dMax` 上下限；
  `dValue` 为 NaN 表示没量出来（界面画红）；`strNote` 说明（给人看的，在产生处译，见 §5）。上下限参数放 `ParamTier::Judge`，键按「检查项来源字段 + `Min` / `Max`」起名（如来源 `找圆.diameter` → `diameterMin` / `diameterMax`，找不到再回落到裸的 `min` / `max`），判定页与运行画面的「改限」才找得到、才能改。
- 叠加（`OverlayItem`）：画在图上的框、点、文字。固定的字（如「OK」「边1」）写中文原文、显示处查表；带参数的字在产生处译。

## 4. 引用别的节点

`imageFrom` / `imageFromB` 已对所有算子通用登记。其它「引用别的节点」的参数（节点名、「节点.字段」、名单、模板串、JSON 行…）要在
`src/01视觉内核/NodeRefs.cpp` 的 `nodeRefSlots()` 登记一行（类型名、键、格式 `NodeRefFormat`）——**改名跟随、编辑期体检、属性表的「选…」按钮都靠它**，没登记的引用改名后会悄悄悬空。

## 5. 国际化（界面有中文 / English 两种，重启切换）

| 字 | 怎么写 | 英文怎么来 |
|---|---|---|
| 显示串：参数名、分组、提示、枚举文字、单位、字段显示名、检查项名、显示名 / 类别、固定的叠加字 | **中文原文**，插件源码不包翻译（裁定 P6-d） | 界面显示时查 `resources/i18n/tools_en.ts`（上下文 Tools）。新算子要重导：`QUARTZ_TOOLSTR_OUT=<导出.json> build/Debug/quartz_tests.exe -tc=P6g_dump_tool_strings --no-skip` → `python scripts/i18n.py tools-update <导出.json>` → `python scripts/i18n.py --tools todo` 翻好 → `--tools fill` |
| 报错 / 说明：`ctx.strError`、`*pErr`、`CheckItem::strNote`、带参数的叠加字 | 在产生处 `QCoreApplication::translate("<源文件名>", "中文…").arg(…)`（裁定 P6-e） | `python scripts/i18n.py update`（lupdate）→ `todo` 翻好 → `fill`。`python scripts/i18n.py check` 会盯报错目录里漏包的报错句 |
| 报错里引用参数名 | `abi::toolText(spec.strLabel)`（`abi/ToolText.h`，查同一张 Tools 表） | 同显示串 |
| 日志句子（`QZ_LOG*`）、审计 | 中文原文，不翻译（P6-g / P6-j） | — |

没装译文（用例、无头、上位机接口）时一切照旧是中文——所以用例里断言中文原文不用改。英文界面下检查项名、节点名、方案名这类**数据**照样是中文原文。

## 6. 构建与调试

- 只编自己：`cmake --build build --config Debug --target quartz_tool_<名>`；三个编译宏 `HC_LARGE_IMAGES / NOMINMAX / WIN32_LEAN_AND_MEAN` 由顶层下发，不要自己改。
- 全目标 **/W4 零警告**。改了 abi 头（`src/01视觉内核/abi/`）一定全目标重编——只编主程序会让旧插件撞新 abi。
- 调试：`quartz.exe` 附加进程，或 `quartz_tests.exe -sf="*TestXxx*"` 单跑；HALCON 运行时目录 `bin/x64-win64` 要在 PATH。

## 7. 测试

- doctest，放 `src/tests/TestXxx.cpp`；用 `PluginHost::loadAll(<exe 目录>/plugins/tools, registry)` 装真插件、`registry.create("Xxx")` 建算子。
- 用合成图（`HImage::GenImageConst`、画几何图形）验算法，判据写成「换一种错误实现就会红」的形状；先写失败用例、看它红，再实现。
- 过滤用例用 ASCII 的 `-sf=<文件名>`：Windows 上中文用例名的 `-tc=` 过滤匹配 0 例、却返回 0（没跑像绿）。

## 8. 深度学习节点（接姊妹项目的交付包）

三个现成节点：深度学习分类（`DlClassify`）、深度学习异常检测（`DlAnomaly`）、深度学习分割（`DlSegment`），设计与裁定见
[`superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md`](superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md)（P7-a … P7-i）。
模型不在 Quartz 里训练：姊妹项目 QuartzDeepLearningTool 导出**交付包**（一个目录：`model.hdl` + `manifest.json` + 校核报告 + `README.txt`），
节点参数「模型交付包」指这个目录（相对路径按配方目录解）。预处理参数、类别名、异常阈值全在清单里，节点上不重复一份。

| 事 | 在哪 | 约定 |
|---|---|---|
| 读包、校验 | `00公共/DlPackage.h` 的 `readManifest` | 只认 `qdl_version` 1、`format` hdl（ONNX 留 M10）；`preprocess` 非空不认；每种不对一句原因 |
| 预处理 | `preprocess` | 逐步照抄姊妹项目：通道对齐 → 直接拉伸 → real → 按值域线性映射，16 位图不先压 8 位。**别自己改**：与训练不一致的预处理会让模型「能跑、判得全错」 |
| 设备与模型 | `DlModelCache` / `DlSession` | 首次运行时载（改参不载），权重路径 + 修改时间 + 设备没变不重载；TensorRT 包（精度 fp16 / int8，或带 TensorRT 版本）只能 GPU，而且要用 AI² 的 TensorRT 加速器设备（`query_available_dl_devices('ai_accelerator_interface', 'tensorrt')`，设普通 GPU 设备报 #7742）；清单类别数与模型 `class_ids` 核对，类别号按 `class_ids` 的位置取名 |
| 检测框 | `cropRect1` / `wholeImage` / `regionToImage` | 框画在标准件坐标里，按基准连旋转与尺度一起摆正后裁（一次 `affine_trans_image_size`）；推理出的区域按拉伸比缩回裁剪图、再过裁剪矩阵的逆回原图 |
| 节点骨架 | `00公共/DlNode.h`（header-only） | 共用五个参数（交付包、设备、检测区域、检测框、输入图键）与 `dlRun`：取图 → 准备会话（失败 = `ConfigError`）→ 框中心出图 = 业务 NG 不推理 → 裁剪 → 开跑前查停止与截止 → 预处理 + 推理 |

**新加一种 DL 节点**（比如以后的检测、深度 OCR）：`new_tool.ps1` 起步；插件 `CMakeLists.txt` 把 `../00公共/DlPackage.h`、`DlPackage.cpp`、`DlNode.h` 编进来（与 44 / 45 / 46 同样写法）；
`Params::specs()` 里先 `dl::DlCommonParams::appendSpecs(v)` 再加自己的判定参数；`run()` 调 `dl::dlRun(ctx, common, ctx.hoBase, DlKind::…, m_session, &out)` 拿结果字典，只写「从字典取什么、怎么判」；
在 `src/01视觉内核/NodeRefs.cpp` 的 `baseFollowerSpecs()` 登记 `{类型, "region", {"rect"}}`（矩形模式才读基准：进逐个检测区；全图不进区）——`TestFieldDecl` 扫 `*Tool.cpp` 里的 `ctx.hoBase` 对账，
所以基准要在节点源码里显式传给 `dlRun`；判定参数的键按「检查项来源字段 + Min/Max」起名（`confidenceMin`、`scoreMax`、`classAreasMax`），判定页与运行画面的「改限」才找得到。
节点自己持模型（一个节点实例一份，只在工位线程上用）；推理不能中途放弃，节拍在节点之间查（裁定 P7-a）。

**测试**：用 `src/tests/DlTestSupport.h` 拿 HALCON 自带的预训练模型现场拼包、跑 CPU——不依赖 GPU 与姊妹项目的目录；姊妹项目的真包只在验收时用。
HALCON 自带模型的几个实测事实（09-30 hrunxl）：分类 / 检测模型的 `class_ids` 是只读派生值（写了报 #1302），分割模型的可写；分割的 `segmentation_image` 是 real 图（按号 ± 0.5 取阈值）；
`pretrained_dl_anomaly_global_context.hdl` 没训练也能推理、分数 = 异常图最大值；`initial_dl_anomaly_*.hdl` 没训练推理报 #7881。

## 9. 相机 / IO / 运动插件

```powershell
powershell -NoProfile -File scripts/new_camera.ps1 -Name Basler -Display 巴斯勒 [-Kind Camera|Io|Motion] [-Brand Basler] `
    [-RuntimeDir "C:\Program Files\Basler\pylon 7\Runtime\x64"] [-DryRun]
```

它把假相机（或假 IO、假运动）复制成新品牌的插件（假运动里只给用例的宏块——用例设备、核验变体——不进骨架）：改结构体名、函数前缀、品牌串，剥掉假相机验 1.0 兼容用的那几段条件编译，写清单，登记到根 `CMakeLists.txt`。
生成的插件能加载、能列出模拟设备：相机能取模拟帧、IO 能读写模拟线、运动插件能在设备窗口「运动」页点动 / 停止 / 复位（评审 B-M7）；之后把枚举 / 打开 / 取流 / 参数读写（运动插件：下发 / 读位置 / 状态 / 中止）换成厂商 SDK。约定（`CameraAbi.h` 头注写得最全）：

- 导出两个函数：`quartzCameraAbiVersion()` 与 `quartzCameraVTable()`（函数表首字段是表的大小，宿主据此判断插件按哪一版头编译）。
- **插件永不分配像素内存**：宿主给 `acquireBlock`（可能返回空：池空就丢这一帧，不许自己 malloc）→ 插件拷像素 → `onFrame` 交回；块容量以 `*pnBytes` 为硬上限。
- `acquireBlock / onFrame` 单生产者：同一时刻只许一条线程在产帧（软触发在调用者线程同步产帧时要自己避开定时器 / 回调线程）。
- C++ 异常不许穿过 `extern "C"` 边界：分配、起线程的地方包 `try/catch`。
- 清单 `quartz_cam_<名>.json`：`{"brand": "...", "runtimeDirs": ["..."]}`——宿主加载前把厂商运行时目录置前（`SetDllDirectory`）；同品牌只认先登记的那个插件。
- IO 插件同理（`IoAbi.h`）：输入 / 输出 / 光源通道数、读写、脉冲、频闪，设备名枚举。
- 运动插件（`MotionAbi.h`，ADR 0023）：厂商运动控制器（ACS、PMAC、倍福 ADS、机器人控制器 SDK…）。设备名枚举、开 / 关、轴数与轴名，
  **轴操作一律带轴号数组**（一台控制器的几根轴可以分给不同的装配工位）：`moveAbs`（不阻塞；**返回前清掉这几根轴的到位位**；几根轴要么全收、要么一根都不动）、
  `readPos`（成功时写满）、`status`（给定几根轴合起来报就绪 / 到位 / 故障 / 运动中，故障码取第一根故障轴的；走的途中就绪保持 1）、
  `halt`（中止、不续走，之后照收新指令）、`resetFault`（可空）。**`moveAbs` 报错 = 一根都没送到**（拿不准时先中止再报错）。
  单位直线轴 mm、旋转轴度（脉冲由插件换算）；除建 / 毁 / 开 / 关以外的函数**必须线程安全**（装配工位线程与设备窗口同时调），
  而且**都要在有限时间内返回**（给 SDK 设通信超时，建议 ≤ 1 s；界面线程也调，卡住就是整个程序无响应——宿主关设备时等不到在途调用就把设备停用）。
  缺了 halt 等必需函数的插件宿主不加载（点名缺哪个）。`close` 只中止本句柄下发过、还在走的轴（每次全量重装都会 close 再 open）。
  设备窗口的「停止」锁存在宿主侧（插件不用管），一台控制器在方案里只配一项。
  方案里在 `motion.devices` 配设备（`{"M1": {"brand": "Acs", "device": "…"}}`），装配工位的运动输出选「运动插件」引用它；
  设备窗口「运动」页能看各轴、点动、停止、复位故障——新插件先在这一页把下发、到位、中止、故障走一遍。

厂商 SDK 的已知坑（海康 MVS 踩过、别的品牌多半也有）：枚举后**绝不 `FreeLibrary`**（后台发现线程会异步访问已卸载的代码页）；上电默认可能是硬触发（连续采集要先关触发）；
定长字符数组不保证 `'\0'` 结尾（按字段大小有界转换）；曝光 / 增益在自动模式下只读（先关 Auto 再写）；x64 进程要把 x64 运行时目录置前（PATH 上常先命中 32 位版）。

## 10. 通讯插件

对外通讯的一种方式（MQTT、REST、OPC UA、TCP 文本、存结果……），照 MERLIC 通讯插件：**收事件、发动作、自己声明参数**（设计 `docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md`，ADR 0039）。
边界是 `src/12通讯插件/CommAbi.h`（纯 C）：导出 `quartzCommAbiVersion()` 与 `quartzCommVTable()`，函数表
`name / version / description / capabilities / paramSpecs / validate / create / destroy / start / stop`。一个插件可以开多个**实例**（各自一份参数，配在 `config/comm_plugins.json`）。

- **生命周期**：宿主起实例 = `create` → `start(h, 配置 JSON, 宿主表, …)`（在里面起自己的线程、立即返回 0）；停 = 宿主先往该实例的队列放一个 `Shutdown` 事件、再调 `stop`（在里面 join，返回时线程必须已停，之后不许再碰宿主表）→ `destroy`。
  `stop` 要很快返回（在界面线程上调，卡住就是整个程序无响应）；Shutdown 之后队列空了 `waitEvent` 立即返回 NULL。每次起都是新句柄，状态要跨起停就自己写盘。
  宿主调进插件的每一次都包 SEH：起实例时（paramSpecs / capabilities / validate / create / start）或停时崩了，这个实例拉黑，重启程序前不再碰它；只校验时崩了只报一条 error。
- **线程**：`name / version / description / capabilities / paramSpecs / validate / create / destroy / start / stop` 都在界面线程上调；`validate` 可能在本插件的实例正在运行时被调到，要与自己的线程线程安全。
  `start` / `validate` 收到的配置字符串只在这一次调用期间有效，要留就自己拷。
- **演进**：宿主只在末尾追加事件类型、在 JSON 里加字段——**不认识的事件类型与字段一律忽略**。新起的实例不补发当前状态，起来先 `getStatus` 对齐。
- **配置 JSON**：`{"id", "name", "access", "logLevel", "params": {…}}`，`params` 已按 `paramSpecs()` 收拾过（只留声明过的键、缺的补缺省、类型不符取缺省、越界钳）。
- **参数声明** `paramSpecs()`：`[{key, title, category, type: int|real|bool|text|password|enum, default, min, max, step, items: [{value, title}], suffix, hint}]`——宿主按它收拾配置、界面按它生成配置页；
  `validate(配置, 输出, 字节)` 写 `{messages: [{level, text}], fields: {key: level}, disabled: [key]}`（有 error 的配置不让启动）。
  设备窗口「通讯」页（Q15b）怎么用这两样：类别空的归「常规」，分组按类别第一次出现的次序；实数框的小数位按 `step`（0.5 → 1 位，没写 `step` 是 3 位），`suffix` 前面自动补一个空格；`password` 用不回显的框，审计里写 `****`。
  界面上**每改一项就调一次 `validate`**（停着、运行中都调，所以它要快、不连对端）：`fields` 的级别给那一项着色（error 红、warning 琥珀），`disabled` 的项压灰，`messages` 进右栏底部的消息条；
  有 error 的改动不存盘、不重起，实例照旧跑；没有 error 的：停着的停手 0.3 s 存盘，运行中的停手 1.5 s 按新参数停了再起（断开重连一次）。
- **事件**：插件线程循环调宿主表的 `waitEvent(ctx, 超时, &类型)`（只许一条线程调，返回的指针有效到下一次）。类型 `QUARTZ_COMM_EVENT_*`：
  `STATE_CHANGED {from, to, stateCode, busy, takenOver}`（状态名照 MERLIC：`Preoperational / Initialized / Ready / SingleExecution / ContinuousExecution / Error / Halted`；状态码变了也发：接管 / 交还时 from = to、状态码 264 进出）、
  `READY {jobId}`（每次进就绪都发；jobId = 刚结束的作业，开机 / 复位 / 准备配方之后 = 0）、`RECIPE_PREPARED / RECIPE_UNPREPARED {recipeNo}`、
  `JOB_STARTED {jobId, recipeNo, continuous, measId, partId}`（进了运行中 / 单次运行之后才发）、`RESULT_READY`（结果记录：`resultId, jobId, recipeNo, state, judge, station, timestamp, jobStart, measId, partId, timing, values: [{name, type, slot, valid, value, values?}]`，
  时间是 ISO 8601 UTC；`jobStart` 是作业开始的墙钟，连续运行里每条都一样；`timing` 是这一件的计时 `{execStart, execEnd, acqMs, procMs}`（Q15f 起：执行起止 ISO——连续运行从帧到达、单次运行从作业开始算，结束恒等于 `timestamp`；采集耗时 = 执行跨度里不在流程里的毫秒、处理耗时 = 流程总耗时毫秒（单次运行多工位求和）；没有计时为 null，口径见 `docs/通讯插件-存结果.md` §4））、
  `RECIPES_CHANGED {}`（Q15d、ABI 1.1：配方表的号与名字变了；旧插件忽略；靠它的插件按 1.1 编，在 1.0 宿主上会被拒载而不是永远等不到）、`LAYOUT_CHANGED {}`（Q15g、ABI 1.2：结果区清单换了——装配完、开放标记改了、换型；之后的结果按新清单排，getLayout 取新的）、`ERROR {code, why, source}`（source = `Ui / Plc / Io / Boot / Recipe / Reassemble / Link / Plugin`；自己动作出的错看 ActionDone）、`ACTION_DONE {actionId, userId, action, ok, code, why, jobId}`（只回给发动作的实例）、`SHUTDOWN`。
  事件发给全部运行着的实例（control 级也收）。每个实例一条有界队列（256）：插件太慢时丢最旧的，下一个事件带 `dropped` 字段说丢了几个——**插件必须容忍丢事件**。
- **动作**（访问等级有 control 才收）：`queueAction(ctx, JSON, &动作号, 原因, 字节)`，JSON `{"action": "SelectModeAutomatic|PrepareRecipe|UnprepareRecipe|StartSingleJob|StartContinuous|Halt|Reset|Stop|Abort", "recipeId": n, "measId": "…", "partId": "…", "userId": 任意}`。
  入队即回 0 和动作号（每次起实例从 1 起）；宿主排到界面线程交产线运行时（审计记「插件:<实例名>」），做完以 `ACTION_DONE` 带动作号、`userId` 与它起的作业号回给发的那个实例（停了的实例不再收）。
  产线忙时照旧拒（`code` = 0x2404），要重试插件自己重试；界面接管时拒（0x2403）。`recipeId`：PrepareRecipe 必带；StartSingleJob / StartContinuous / UnprepareRecipe 带了的话（1.1 起；UnprepareRecipe 自 Q15e），宿主在**执行那一刻**核对是不是准备着的那个，不是就不执行、ActionDone 带 0x2402「配方 N 没准备（准备着的是 M）」——先发 PrepareRecipe 紧跟着发开始也行（按次序执行）。
  当场被拒返回非 0（只看是不是 0）：1 只有监视权限、2 实例正在停、3 JSON / 动作 / 字段不对、4 宿主已退出、5 在途动作超过 64 个。
- **查询**（任何线程）：`getStatus`（`{state, stateName, stateCode, busy, takenOver, remote, recipeNo, jobId, lastResultId}`，`stateName` 是中文原文）、`getRecipes`（`[{recipeNo, name, prepared}]`）、`getResult(号)`（0 = 最近一条）、`getResults(n)`（最近 n 条，旧的在前，宿主留 100 条；没有运行着的实例时结果不进仓库）、`getLayout`（Q15g、ABI 1.2，宿主表末尾追加：此刻的结果区清单 `[{name, type, slot}]`，次序 = RESULT_READY 里 values 的次序；在第一件结果之前就能建结果布局，OPC UA 插件靠它；按 1.2 编的插件在 1.1 宿主上被拒载）。**按新头重编**的插件 `quartzCommAbiVersion()` 自动报 1.2（返回 `QUARTZ_COMM_ABI_VERSION`），即使没用 getLayout / LayoutChanged 也会被 1.1 宿主拒；要让同一个 DLL 也能装到旧宿主上，就显式返回 `(1u << 16) | 1u` 并且不碰 `getLayout`（1.1 宿主的表没有这个字段）。
  查询类返回需要的字节数（含结尾 0），缓冲不够只写一个结尾 0；内容在两次调用之间会变，所以**循环**：返回值 > 缓冲就按返回值开够了再调（`quartzCommPutStr` 是这个写法）。
- **日志**：`log(ctx, 级别, 文字)` 进实例日志（界面看最近 200 条）与程序日志（模块「通讯插件」），低于实例日志级别的不记（宿主自己写的行也按这个级别）。
- **访问等级**：`capabilities()` 声明能做什么（`QUARTZ_COMM_ACCESS_MONITOR / CONTROL`），实际授予 = 声明 ∩ 实例配置，`start` 时宿主表的 `nAccess` 告诉插件。运行着的 control 实例算受控来源：界面启停与重装要先接管，**开机也不自动运行**。
- **起步**（Q15c）：`powershell -NoProfile -File scripts/new_comm_plugin.ps1 -Name LineMes -Display 产线MES [-PluginName linemes] [-Control] [-DryRun]`——
  拷出厂示例「事件记录」（`src/12通讯插件/插件/事件记录/EventLogger.cpp`）成新插件、改插件名 / 版本 / 说明 / 结构体名，`-Control` 时能力加控制；生成 `CMakeLists.txt`；登记根 `CMakeLists.txt`。
  生成的插件编得过、能加载、起来就把事件写进实例日志；之后改源码里标了【改这里】的几处（参数声明、校验、事件处理；发动作的示范在事件循环里那段注释）。
- **构建**：`quartz_add_comm_plugin(<目标> SOURCES … [LIBS ws2_32 …])`（`cmake/QuartzCommPlugin.cmake`）：共享库、带 `src/12通讯插件` 的头、**不链 Qt / HALCON**、产物落 `build/<配置>/plugins/comm`。
- **工具头** `src/12通讯插件/CommPluginKit.h`（C++17、header-only、只用标准库，可以不用）：`parseJson` / `JsonValue`（严格解析、`\uXXXX` 与代理对、深度上限、数照原文留一份）、
  `jsonQuote` / `JsonObjectWriter` / `jsonDump`（写；`jsonDump` 可缩进）、`hostStatus` / `hostRecipes` / `hostResult` / `hostResults` / `hostLayout`（查询循环已写好；`hostLayout` 要按 1.2 编）、`hostLog`、`parseInstanceConfig`（取 `id / name / access / logLevel / params.*`）、`eventName`、`isValidUtf8`（对端发来的原文拼进 JSON 前先核，Q15d）。
- **出厂插件**：`eventlogger`（事件记录，只要监视；示例兼脚手架模板）、`tcptext`（TCP 文本行协议，监视 + 控制；对接方看 `docs/通讯插件-TCP文本.md`）、
  `mqtt`（Q15d：自写 MQTT 3.1.1 客户端，主题与 JSON 照 MERLIC MQTT 插件；对接方看 `docs/通讯插件-MQTT.md`；编解码 `插件/MQTT/MqttCodec.h` 可以照着用）、`rest`（Q15e：内嵌最小 HTTP/1.1 服务端，路径与 JSON 照 MERLIC REST 插件的 OpenAPI；对接方看 `docs/通讯插件-REST.md`；HTTP 拆包 `插件/REST/RestHttp.h`、内存数据库 `RestStore.h` 可以照着用；OpenAPI 由 `scripts/gen_rest_openapi.py` 生成，别手改）、`saveresults`（Q15f：只监视，每条结果写一行 CSV，表头与行照 MERLIC save-results；对接方看 `docs/通讯插件-存结果.md`；纯逻辑 `插件/存结果/SaveResultsCsv.h`）、`opcua`（Q15g：内嵌 OPC UA 服务器，链 open62541（MPL 2.0，vcpkg），节点 / 方法 / 事件照 MERLIC OPC UA 插件；只 None + 匿名；对接方看 `docs/通讯插件-OPCUA.md`；纯逻辑 `插件/OPCUA/OpcUaModel.h`；**插件依赖的第三方 DLL 放 quartz.exe 旁边、不要放进 plugins/comm**——宿主把那里的 DLL 都当插件加载，vcpkg 的 applocal 自动拷依赖时要在插件的 CMake 里关掉）。
  写网络插件可以照 `src/12通讯插件/插件/TCP文本/`：Winsock 非阻塞 + `select`，一个插件线程轮流处理网络与事件（`waitEvent` 超时 0 取空队列），纯逻辑单独放 header-only 文件让用例直接测。
- 用例里的假插件 `src/tests/plugins/假通讯/FakeComm.cpp` 全是测试开关（崩溃、短函数表、没名字……），不要照它写。

## 11. 交付清单

- [ ] `new_tool.ps1` / `new_camera.ps1`（`-Kind Camera|Io|Motion`）生成，六处（或根 CMake）登记齐，`cmake --preset` 重配
- [ ] 算法写进 `run()`，全部 HALCON 调用 try/catch，业务 NG 与真失败分开
- [ ] 参数：层级、分组、提示、上下限（判定档）、依赖键；跨键约束写在 `applyParams`
- [ ] 输出字段声明齐（列表带元素类型与轴）；检查项名固定中文
- [ ] 引用别的节点的参数在 `NodeRefs.cpp` 登记
- [ ] 通讯插件（§10）：用 `new_comm_plugin.ps1` 起步、自己补用例（脚手架不登记用例）；不认识的事件 / 字段忽略、容忍丢事件、`stop` 很快返回、查询循环到放得下、配置字符串要留就拷、自己的线程里不许崩（宿主只接得住它调进去的那几次）
- [ ] 报错在产生处 `translate`；`scripts/i18n.py check` 0 处漏包；`update` / `tools-update` 后把新串翻完（`TestI18n` 查两份译文表没有未译条目、工具目录全英文）
- [ ] 用例先红后绿；全目标构建 0 警告；全量测试 0 失败
