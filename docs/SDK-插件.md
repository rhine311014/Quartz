# Quartz 插件 SDK（检测工具 / 相机 / IO）

> 这份讲**往 Quartz 里加东西**：新的检测算子、新品牌的相机或 IO 设备。**上位机调用 Quartz** 的接口（quartz_host.dll）见 [`SDK.md`](SDK.md)。
> 设计依据：[`superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`](superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md)（P6i、国际化裁定 P6-a … P6-n）、
> 架构 [`superpowers/specs/2026-09-02-quartz-architecture-design.md`](superpowers/specs/2026-09-02-quartz-architecture-design.md) §5.7（插件 ABI）。

## 0. 两种插件，边界完全不同

| | 检测工具插件 | 相机 / IO 插件 |
|---|---|---|
| 边界 | **C++ 对象**（`ITool` 虚接口，`src/01视觉内核/abi/`） | **C 函数表**（`src/03相机/CameraAbi.h` / `IoAbi.h`） |
| 版本校验 | 指纹**逐字段严格相等**：同工具链、同 Qt、同 HALCON、同 Debug/Release、同 `kAbiVersion` | 只比一个版本号：主版本相等、次版本 ≤ 宿主 |
| 能用什么 | Qt Core、HALCON（经 `quartz_abi` 传递），`src/06检测工具/00公共/` 的头文件 | 只有 C / C++ 标准库与厂商 SDK——**不链 Qt、不链 HALCON** |
| 产物 | `build/<配置>/plugins/tools/quartz_tool_<名>.dll` | `plugins/cameras/quartz_cam_<名>.dll` 或 `plugins/io/quartz_io_<名>.dll`，旁边一份同名 `.json` 清单 |
| 起步 | `scripts/new_tool.ps1` | `scripts/new_camera.ps1` |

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
- `ParamTier`：`Field`（现场档）/ `Judge`（判定档，上下限，节点设置的判定页改）/ `Expert`（专家档）/ `Display` / `Hidden`（不上属性表，键仍在、值仍在、算子照读）。
- `strGroup` 分组、`strTip` 悬停提示（写「为什么调、往哪调」，范围与缺省属性表会自己补）、`strSuffix` 单位、`lstEnumText / lstEnumValue` 枚举文字与取值、
  `strDependKey + lstShowWhen` 依赖键（取值不在里面时这一行藏起来、这个参数不读）、`bOddOnly` 只收奇数。
- 输入图参数统一叫 `imageFrom`（值「节点.image」，缺省「图像源.image」）：连线会自动改绑，不用手填。

线程：一个算子实例只在一个工位线程上跑；不要用全局可变状态。节拍敏感：`run()` 里不做文件 I/O 以外的阻塞等待。

## 3. 结果表约定

- 键是「节点名.字段名」（`ResultTable`）。字段名不能带点。
- `outputFields()` 声明每个字段：`FieldDesc{strName, strDisplay, nType, strUnit, bMultiRow, nElemType, strAxis}`。列表字段必须声明元素类型（`nElemType`）与轴（`strAxis`，同轴的列表等长同序）；标量不带元素类型与轴（`TestFieldDecl` 逐个查）。
- 保留字段（`abi/CheckItem.h`）：`ok`（bool，本节点判定）、`items`（检查项列表）、`overlay`（叠加列表）、`base`（基准坐标系）。
- **检查项**（`CheckItem`）：`strName` 是 **SPC / 改限 / 记录的键**——用固定的中文原文，**不要**随界面语言变（英文界面在显示处查表）；`strUnit` 单位；`dMin / dMax` 上下限；
  `dValue` 为 NaN 表示没量出来（界面画红）；`strNote` 说明（给人看的，在产生处译，见 §5）。上下限参数放 `ParamTier::Judge`，判定页与运行画面的「改限」就能改。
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

## 8. 相机 / IO 插件

```powershell
powershell -NoProfile -File scripts/new_camera.ps1 -Name Basler -Display 巴斯勒 [-Kind Camera|Io] [-Brand Basler] `
    [-RuntimeDir "C:\Program Files\Basler\pylon 7\Runtime\x64"] [-DryRun]
```

它把假相机（或假 IO）复制成新品牌的插件：改结构体名、函数前缀、品牌串，剥掉假相机验 1.0 兼容用的那几段条件编译，写清单，登记到根 `CMakeLists.txt`。
生成的插件能加载、能枚举出一台模拟设备、能取模拟帧；之后把枚举 / 打开 / 取流 / 参数读写换成厂商 SDK。约定（`CameraAbi.h` 头注写得最全）：

- 导出两个函数：`quartzCameraAbiVersion()` 与 `quartzCameraVTable()`（函数表首字段是表的大小，宿主据此判断插件按哪一版头编译）。
- **插件永不分配像素内存**：宿主给 `acquireBlock`（可能返回空：池空就丢这一帧，不许自己 malloc）→ 插件拷像素 → `onFrame` 交回；块容量以 `*pnBytes` 为硬上限。
- `acquireBlock / onFrame` 单生产者：同一时刻只许一条线程在产帧（软触发在调用者线程同步产帧时要自己避开定时器 / 回调线程）。
- C++ 异常不许穿过 `extern "C"` 边界：分配、起线程的地方包 `try/catch`。
- 清单 `quartz_cam_<名>.json`：`{"brand": "...", "runtimeDirs": ["..."]}`——宿主加载前把厂商运行时目录置前（`SetDllDirectory`）；同品牌只认先登记的那个插件。
- IO 插件同理（`IoAbi.h`）：输入 / 输出 / 光源通道数、读写、脉冲、频闪，设备名枚举。

厂商 SDK 的已知坑（海康 MVS 踩过、别的品牌多半也有）：枚举后**绝不 `FreeLibrary`**（后台发现线程会异步访问已卸载的代码页）；上电默认可能是硬触发（连续采集要先关触发）；
定长字符数组不保证 `'\0'` 结尾（按字段大小有界转换）；曝光 / 增益在自动模式下只读（先关 Auto 再写）；x64 进程要把 x64 运行时目录置前（PATH 上常先命中 32 位版）。

## 9. 交付清单

- [ ] `new_tool.ps1` / `new_camera.ps1` 生成，六处（或根 CMake）登记齐，`cmake --preset` 重配
- [ ] 算法写进 `run()`，全部 HALCON 调用 try/catch，业务 NG 与真失败分开
- [ ] 参数：层级、分组、提示、上下限（判定档）、依赖键；跨键约束写在 `applyParams`
- [ ] 输出字段声明齐（列表带元素类型与轴）；检查项名固定中文
- [ ] 引用别的节点的参数在 `NodeRefs.cpp` 登记
- [ ] 报错在产生处 `translate`；`scripts/i18n.py check` 0 处漏包；`update` / `tools-update` 后把新串翻完（`TestI18n` 查两份译文表没有未译条目、工具目录全英文）
- [ ] 用例先红后绿；全目标构建 0 警告；全量测试 0 失败
