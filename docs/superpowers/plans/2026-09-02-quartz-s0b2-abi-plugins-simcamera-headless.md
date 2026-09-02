# S0-b2 实施计划：quartz_abi.dll 契约、插件宿主与指纹、模板算子、SimCamera、无头模式、空运行画面

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 主程序、算子 DLL、测试三方共用一份契约（`quartz_abi.dll`），插件按指纹校验加载、不符者跳过且写明原因；内建模拟相机把帧送进有界队列；`quartz.exe --headless` 不起界面跑通「装钩子 → 起日志 → 加载插件 → 采帧 → 统计 → 有序停机」；空运行画面能起并显示插件面板。

**Architecture:** 三条线。① 分层落地：`quartz_foundation` 只留值语义件（队列、池、Clock、Paths），进程唯一件（Logger、Watchdog、CrashGuard、WorkerHost）的源码仍在 `00工程底座/` 但编进 `quartz_abi.dll`，实例访问器经 `QUARTZ_FOUNDATION_API` 导出，插件与主程序拿到的是同一份（spec §3 回写后的规则）。② 契约：`abi/` 下 Frame、ToolStatus、ParamSpec/ParamSet、FieldDesc/ResultTable、RunContext/ToolContext、ITool、IToolRegistry、ToolPluginAbi、IInferenceEngine、ICommAccess/ICalibView 全部进 DLL；插件指纹由 `inline makeFingerprint()` 在各自编译单元里按编译期宏生成，主程序逐字段比对。③ 运行链：`SimCamera`（WorkerHost 工作线程按帧率产帧）→ `FrameBuilder`（池块变 `HImage`，释放回调归池）→ `FrameQueue`（DropOldest + 帧龄）→ 无头模式的消费桩；GUI 路径只做空壳与插件面板。Flow/FlowEngine/Station/Solution 与「无头跑空方案」留给 S0-b3。

**Tech Stack:** C++20、Qt 6.10.1（Core、Gui、Widgets）、HALCON 26.05 Progress XL（`halconcppxl.lib` + `halconxl.lib`，运行时 DLL 走安装器写入的 PATH）、doctest、CMake 3.25+ 预设、MSVC / VS 2026。

**Spec:** `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`（§3 分层与依赖【2026-09-02 回写后】、§5.1–5.3、§5.7、§6.2、§7.1、§10、§12、§14 S0、§16 第 2 条、§17）。上一切片：`docs/superpowers/plans/2026-09-02-quartz-s0b1-foundation-threads-logging.md` 与 `docs/验收记录-S0b1.md`。

## Global Constraints

- 依赖只许向下：`ui → adapter → vision → foundation`；`abi` 只准依赖 foundation、QtCore、HALCON；tool 插件只准链接 `quartz_abi`、foundation 值语义件、QtCore、HALCON、OpenCV，**不得链接 `quartz_vision`，不得出现 QtGui/QtWidgets**（spec §3 表）。
- 全部 target 统一 `HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN`（顶层 CMake 已下发，任何新 target 不得自行取消）；MSVC `/W4 /permissive- /utf-8 /Zc:__cplusplus /MP`，**零警告**。
- `HALCON_ROOT` 由 `CMakePresets.json` 与环境变量 `HALCONROOT` 提供，写错在配置期就 `FATAL_ERROR`（spec §17）。本机值：`E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress`；头文件 `include/halconcpp/HalconCpp.h`，库 `lib/x64-win64/halconcppxl.lib` 与 `halconxl.lib`，运行时 `bin/x64-win64` 已在 PATH。
- 插件指纹字段：`nStructSize nAbiVersion nMsvcVersion nQtVersion nHalconMajor nHalconMinor nDebugBuild szPluginName[32] szPluginVersion[16]`，主程序要求**逐字段严格相等**，任一不等即跳过并写明是哪个字段；`nAbiVersion` 本切片为 `1`。已加载的 DLL **绝不 `FreeLibrary`**（spec §5.7）。
- `ITool` 与 abi 里任何被插件继承或使用的类：新虚函数只准追加在末尾。
- 命名：camelCase；成员 `m_` + 类型前缀（`m_nX m_strX m_bX m_pX m_vecX m_mapX m_hoImage m_htTuple`）；全局 `g_`；静态 `s_`；局部带类型前缀；类与文件 PascalCase；HALCON 对象 `ho` 前缀、`HTuple` 用 `ht`。
- 注释一律以 `20260902 ZJH ` 开头并说明为什么（含短尾注）；简体中文；UTF-8 无 BOM。
- 每次代码修改后 `DEVLOG.md` 顶部加条目（`### HH:MM - 概述`，时间取 `Get-Date -Format HH:mm` 当下值，最新在上）；**每个任务的提交都带 DEVLOG 条目**。
- 提交只 `git add` 本任务的具体路径，绝不 `-A`/`.`；提交信息末尾空一行加 `Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>`；不推送。
- 测试：doctest 单 exe `quartz_tests.exe`；`scripts\run_tests.ps1` 末行 `RESULT total=N passed=N failed=0` 是判据；本切片计数 53 → 55 → 61 → 66 → 69 → 74 → 76；每任务全量跑三遍确认稳定；崩溃与无头测试不得在 `%TEMP%` 留下 `quartz_*` 目录。
- 算子 `run()` 绝不抛异常：HALCON 调用包在 `try/catch (HalconCpp::HException&)` 里转 `ToolStatus::Failed` 并写 `ctx.strError`。
- 界面无自动化测试（QtTest 留到 S1 与工位页一起上），空运行画面按人工验收记「部分」。

---

## 文件结构

| 路径 | 职责 | 任务 |
|---|---|---|
| `CMakeLists.txt`、`CMakePresets.json` | HALCON 导入目标 `halcon::cppxl`、`HALCON_ROOT` 校验、Qt Gui/Widgets、新增子目录 | T1 |
| `cmake/QuartzToolPlugin.cmake` | `quartz_add_tool_plugin()`：算子 DLL 的统一链接、产物目录、前缀 | T3 |
| `src/00工程底座/FoundationExport.h` | `QUARTZ_FOUNDATION_API` 导出宏（编 abi 时 dllexport，其余 dllimport） | T1 |
| `src/00工程底座/CMakeLists.txt` | 静态库只留值语义件；单例源码改由 abi 编译 | T1 |
| `src/00工程底座/{Foundation,Logger,Watchdog,CrashGuard,WorkerHost}.h` | 公开方法加导出宏 | T1 |
| `src/01视觉内核/abi/AbiExport.h` | `QUARTZ_ABI_API` | T1 |
| `src/01视觉内核/abi/ToolPluginAbi.h/.cpp` | 指纹结构、`kAbiVersion`、`makeFingerprint()`、`fingerprintDiff()`、两个导出函数的签名 | T1 |
| `src/01视觉内核/abi/CMakeLists.txt` | `quartz_abi` SHARED | T1 |
| `src/01视觉内核/abi/{Frame,ToolStatus,ParamSpec,FieldDesc,RunContext,ToolContext,ITool,IToolRegistry,IInferenceEngine,ICommAccess,ICalibView}.h`、`ParamSet.h/.cpp`、`ResultTable.h/.cpp` | 契约 | T2 |
| `src/01视觉内核/ToolRegistry.h/.cpp`、`PluginHost.h/.cpp`、`src/01视觉内核/CMakeLists.txt` | `quartz_vision` 静态库：注册表、插件宿主 | T3 |
| `src/tests/plugins/fakegood/`、`src/tests/plugins/fakebad/` | 两个测试插件 DLL，产物在 `build/<配置>/testroot/plugins/tools/` | T3 |
| `src/06检测工具/00模板/`、`src/06检测工具/CMakeLists.txt` | `quartz_tool_template.dll`：空算子模板 | T4 |
| `src/02引擎/HalconEngine.h/.cpp` | 进程内一次初始化、自检、版本串、`thread_num` | T5 |
| `src/03相机/{ICamera,FrameQueue}.h`、`FrameBuilder.h/.cpp`、`SimCamera.h/.cpp` | 相机接口、帧队列（§16 第 2 条落点）、池块变 HImage、模拟相机 | T5 |
| `src/10应用/{main.cpp,CommandLine.h/.cpp,HeadlessRunner.h/.cpp,CMakeLists.txt}` | `quartz.exe`，无头模式 | T6 |
| `src/09界面/运行画面/MainWindow.h/.cpp`、`src/09界面/CMakeLists.txt` | `quartz_ui` 静态库：空运行画面与插件面板 | T7 |
| `src/tests/Test{Abi,ParamSet,ResultTable,PluginHost,TemplatePlugin,SimCamera,Headless}.cpp` | 测试 | T1–T6 |
| `docs/验收记录-S0b2.md`、`README.md`、`HANDOFF.md`、各目录 `README.md` | 收尾 | T8 |

---

### Task 1: HALCON 接入、`quartz_abi.dll` 骨架、进程唯一件迁入 abi、指纹

**Files:**
- Modify: `CMakeLists.txt`（顶层）、`CMakePresets.json`
- Create: `src/00工程底座/FoundationExport.h`
- Modify: `src/00工程底座/CMakeLists.txt`、`Foundation.h`、`Logger.h`、`Watchdog.h`、`CrashGuard.h`、`WorkerHost.h`
- Create: `src/01视觉内核/abi/AbiExport.h`、`ToolPluginAbi.h`、`ToolPluginAbi.cpp`、`CMakeLists.txt`
- Modify: `src/tests/CMakeLists.txt`
- Test: `src/tests/TestAbi.cpp`

**Interfaces:**
- Consumes: 现有 `quartz::foundation::{Logger,Watchdog,CrashGuard,WorkerHost,WorkerBase,versionString,shutdownFoundation}`（签名不变）。
- Produces: CMake 目标 `halcon::cppxl`（INTERFACE IMPORTED）、`quartz_abi`（SHARED，PUBLIC 链接 `quartz_foundation`、`Qt6::Core`、`halcon::cppxl`）；宏 `QUARTZ_FOUNDATION_API`、`QUARTZ_ABI_API`；`namespace quartz::abi { inline constexpr quint32 kAbiVersion = 1; struct ToolPluginAbi; inline ToolPluginAbi makeFingerprint(const char* szName, const char* szVersion); QUARTZ_ABI_API QString fingerprintDiff(const ToolPluginAbi& mine, const ToolPluginAbi& theirs); }`；导出函数签名 `using QuartzToolAbiFn = const ToolPluginAbi* (*)(); using QuartzRegisterToolsFn = void (*)(IToolRegistry&);`（`IToolRegistry` 在 Task 2 定义，本任务只前置声明）。

- [ ] **Step 1: 顶层 CMake 接入 HALCON 与 Qt Widgets**

把 `CMakeLists.txt` 里 `find_package(Qt6 REQUIRED COMPONENTS Core)` 及其后改为：

```cmake
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

# 20260902 ZJH HALCON 不走 vcpkg：根目录来自预设或环境变量，写错在配置期就报错（设计文档 §17）
if(NOT HALCON_ROOT)
    set(HALCON_ROOT "$ENV{HALCONROOT}" CACHE PATH "HALCON 安装根目录")
endif()
file(TO_CMAKE_PATH "${HALCON_ROOT}" HALCON_ROOT)
if(NOT EXISTS "${HALCON_ROOT}/include/halconcpp/HalconCpp.h")
    message(FATAL_ERROR "HALCON_ROOT 无效：'${HALCON_ROOT}'，找不到 include/halconcpp/HalconCpp.h；请在 CMakePresets.json 或环境变量 HALCONROOT 里指向 HALCON 26.05 安装目录")
endif()
if(NOT EXISTS "${HALCON_ROOT}/lib/x64-win64/halconcppxl.lib")
    message(FATAL_ERROR "HALCON_ROOT 下缺少 lib/x64-win64/halconcppxl.lib：本项目要求 XL 版（HC_LARGE_IMAGES）")
endif()
# 20260902 ZJH 一个接口目标承载头文件目录与两个 XL 库；运行时 DLL 在 bin/x64-win64，由安装器写进 PATH，不拷贝（每个 100 MB 以上）
add_library(halcon::cppxl INTERFACE IMPORTED)
target_include_directories(halcon::cppxl INTERFACE "${HALCON_ROOT}/include" "${HALCON_ROOT}/include/halconcpp")
target_link_libraries(halcon::cppxl INTERFACE
    "${HALCON_ROOT}/lib/x64-win64/halconcppxl.lib"
    "${HALCON_ROOT}/lib/x64-win64/halconxl.lib")
message(STATUS "HALCON: ${HALCON_ROOT}")

include(cmake/QuartzToolPlugin.cmake OPTIONAL)

enable_testing()
add_subdirectory(src/00工程底座)
add_subdirectory(src/01视觉内核/abi)
add_subdirectory(src/tests)
```

`CMakePresets.json` 的 `cacheVariables` 加一行：`"HALCON_ROOT": "E:/DevelopmentTools/halcon/MvTec26/HALCON-26.05-Progress"`。

- [ ] **Step 2: 导出宏**

`src/00工程底座/FoundationExport.h`：

```cpp
#pragma once
// 20260902 ZJH 进程唯一件（Logger、Watchdog、CrashGuard、WorkerHost）源码在本目录，但编进 quartz_abi.dll：
// 静态库里的单例会在每个插件 DLL 里各来一份（spec §3 回写）。编 abi 时导出，其余地方导入。
// 只标在公开成员函数上，不标在类上：类级导出会对 std::shared_ptr、std::thread 这类成员报 C4251
#if defined(QUARTZ_ABI_BUILD)
#  define QUARTZ_FOUNDATION_API __declspec(dllexport)
#else
#  define QUARTZ_FOUNDATION_API __declspec(dllimport)
#endif
```

`src/01视觉内核/abi/AbiExport.h`：

```cpp
#pragma once
// 20260902 ZJH quartz_abi.dll 的导出宏（spec §17）。同样只标公开成员函数与自由函数
#if defined(QUARTZ_ABI_BUILD)
#  define QUARTZ_ABI_API __declspec(dllexport)
#else
#  define QUARTZ_ABI_API __declspec(dllimport)
#endif
```

- [ ] **Step 3: 给进程唯一件的公开方法加导出宏**

在四个头文件里 `#include "FoundationExport.h"`，然后：

`Foundation.h`：`QUARTZ_FOUNDATION_API const char* versionString();` 与 `QUARTZ_FOUNDATION_API void shutdownFoundation();`。

`Logger.h`：`ILogSink` 不动（纯虚接口，虚表随对象走）。`class Logger` 的每个 public 方法前加 `QUARTZ_FOUNDATION_API`：`instance start stop isRunning log audit setMinLevel minLevel flush ringSnapshot tryRingSnapshot droppedCount sinkErrorCount addSink setQueueCapacity resetForTests`。`formatLogLine` 若是自由函数且测试引用了它，也加。`LoggerConfig`、`LogEntry`、`LogLevel` 是纯数据，不加。`QZ_LOG*` 宏不改。

`Watchdog.h`：`instance registerWorker unregisterWorker beat start stop isRunning stateOf snapshot trySnapshot setCallback checkNow resetForTests stateName` 前加宏。

`CrashGuard.h`：全部 static 方法前加宏。

`Paths.h`：全部 static 方法前加宏（执行期 Ruling 5：`Paths` 的根目录是进程唯一状态，`Paths.cpp` 若留在静态库会被 DLL 与 exe 各链一份，exe 里 `setRoot()` 改不到 DLL 里 `CrashGuard`/`Logger` 读的那份）。

`Logger.h` 里若有被测试直接调用的自由函数（如 `logLevelName`），一并加宏（Ruling 2）。

`WorkerHost.h`：`WorkerBase` 带 `Q_OBJECT`，moc 生成的 `staticMetaObject` 必须随类导出，所以它用**类级**导出：`class QUARTZ_FOUNDATION_API WorkerBase : public QObject`，并在类前后包
```cpp
#pragma warning(push)
#pragma warning(disable: 4251)   // 20260902 ZJH std::atomic<bool> 成员没有 dll 接口；它只在本类内部访问，导出类不会跨边界拷贝它
...
#pragma warning(pop)
```
`WorkerHost` 用方法级导出：构造、析构、`start stop isRunning worker invoke` 前加宏（`thread()` 是 inline，不加；`HostThread` 是私有嵌套类，不加）。

- [ ] **Step 4: 静态库只留值语义件**

`src/00工程底座/CMakeLists.txt` 改为：

```cmake
# 20260902 ZJH 静态库只留值语义件；Logger/Watchdog/CrashGuard/WorkerHost 的 .cpp 由 ../01视觉内核/abi 编进 quartz_abi.dll，
# 否则每个插件 DLL 里都会各有一份单例（spec §3 回写）。头文件仍在本目录，导出宏见 FoundationExport.h
add_library(quartz_foundation STATIC
    FoundationExport.h
    Foundation.h
    Clock.h
    Paths.h
    SpscRingQueue.h
    BoundedQueue.h
    ObjectPool.h
    ByteBlockPool.h
    ByteBlockPool.cpp
    Logger.h
    Watchdog.h
    WorkerHost.h
    CrashGuard.h
)
# 20260902 ZJH WorkerHost.h 的 Q_OBJECT 类 WorkerBase 由 abi 那边经 WorkerHost.cpp 同名配对触发 moc；这里若再 moc 一次，
# moc 产物在导入侧编译会报 C2491（dllimport 的符号不能定义），所以只关掉这一个头的 AUTOMOC
set_source_files_properties(WorkerHost.h PROPERTIES SKIP_AUTOMOC ON)
target_include_directories(quartz_foundation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(quartz_foundation PUBLIC Qt6::Core)
```

- [ ] **Step 5: 指纹结构与 abi 目标**

`src/01视觉内核/abi/ToolPluginAbi.h`：

```cpp
#pragma once
#include "AbiExport.h"
#include <QtGlobal>
#include <QString>
#include <cstring>
#include <HVersNum.h>   // 20260902 ZJH HLIB_MAJOR_NUM / HLIB_MINOR_NUM：指纹里的 HALCON 版本来自编译期，不靠运行时查

namespace quartz::abi {

class IToolRegistry;   // Task 2 定义

// 20260902 ZJH 任何契约（ITool、ResultTable、ParamSpec……）改动即 +1，主程序要求严格相等
inline constexpr quint32 kAbiVersion = 1;

// 20260902 ZJH 插件指纹（spec §5.7）：只准尾部增长，全部字段 trivially copyable，跨 DLL 按字节比
struct ToolPluginAbi {
    quint32 nStructSize;
    quint32 nAbiVersion;
    quint32 nMsvcVersion;    // _MSC_VER
    quint32 nQtVersion;      // QT_VERSION
    quint32 nHalconMajor;
    quint32 nHalconMinor;
    quint32 nDebugBuild;     // 1 = _DEBUG；Debug 与 Release 绝不混装
    char    szPluginName[32];
    char    szPluginVersion[16];
};
static_assert(std::is_trivially_copyable_v<ToolPluginAbi>, "指纹必须能按字节跨 DLL 传递");

// 20260902 ZJH inline 而不是导出函数：宏值要取「调用方自己这个编译单元」的，插件编它自己的、主程序编主程序的，
// 若做成 DLL 里的导出函数，所有人拿到的都是 DLL 的编译环境，指纹就失去意义
inline ToolPluginAbi makeFingerprint(const char* szName, const char* szVersion) {
    ToolPluginAbi fp{};
    fp.nStructSize   = static_cast<quint32>(sizeof(ToolPluginAbi));
    fp.nAbiVersion   = kAbiVersion;
    fp.nMsvcVersion  = static_cast<quint32>(_MSC_VER);
    fp.nQtVersion    = static_cast<quint32>(QT_VERSION);
    fp.nHalconMajor  = static_cast<quint32>(HLIB_MAJOR_NUM);
    fp.nHalconMinor  = static_cast<quint32>(HLIB_MINOR_NUM);
#if defined(_DEBUG)
    fp.nDebugBuild = 1;
#else
    fp.nDebugBuild = 0;
#endif
    // 20260902 ZJH 定长数组必须保证 '\0' 结尾；用 strncpy_s(_TRUNCATE)：超长就截断并补零，且不触发 MSVC 的 C4996
    // 20260903 ZJH 实现用的是数组模板重载 strncpy_s(dest, src, _TRUNCATE)，与此四参形式等价
    strncpy_s(fp.szPluginName, sizeof(fp.szPluginName), szName ? szName : "", _TRUNCATE);
    strncpy_s(fp.szPluginVersion, sizeof(fp.szPluginVersion), szVersion ? szVersion : "", _TRUNCATE);
    return fp;
}

// 20260902 ZJH 逐字段比对，返回第一个不等字段的说明（含双方值）；空串表示全等。名字与版本不参与比对
QUARTZ_ABI_API QString fingerprintDiff(const ToolPluginAbi& mine, const ToolPluginAbi& theirs);

// 20260902 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（extern "C"，名字不修饰）
using QuartzToolAbiFn       = const ToolPluginAbi* (*)();
using QuartzRegisterToolsFn = void (*)(IToolRegistry&);
inline constexpr const char* kToolAbiFnName       = "quartzToolAbi";
inline constexpr const char* kRegisterToolsFnName = "quartzRegisterTools";

}
```

`src/01视觉内核/abi/ToolPluginAbi.cpp`：

```cpp
#include "ToolPluginAbi.h"

namespace quartz::abi {

QString fingerprintDiff(const ToolPluginAbi& mine, const ToolPluginAbi& theirs) {
    // 20260902 ZJH 先比结构大小：对方结构更大说明它是新版本，字段含义都对不上，其它字段不必再看
    if (mine.nStructSize != theirs.nStructSize)
        return QStringLiteral("nStructSize %1 != %2").arg(mine.nStructSize).arg(theirs.nStructSize);
    const auto diff = [](const char* szField, quint32 a, quint32 b) {
        return QStringLiteral("%1 %2 != %3").arg(QLatin1String(szField)).arg(a).arg(b);
    };
    if (mine.nAbiVersion  != theirs.nAbiVersion)  return diff("nAbiVersion",  mine.nAbiVersion,  theirs.nAbiVersion);
    if (mine.nMsvcVersion != theirs.nMsvcVersion) return diff("nMsvcVersion", mine.nMsvcVersion, theirs.nMsvcVersion);
    if (mine.nQtVersion   != theirs.nQtVersion)   return diff("nQtVersion",   mine.nQtVersion,   theirs.nQtVersion);
    if (mine.nHalconMajor != theirs.nHalconMajor) return diff("nHalconMajor", mine.nHalconMajor, theirs.nHalconMajor);
    if (mine.nHalconMinor != theirs.nHalconMinor) return diff("nHalconMinor", mine.nHalconMinor, theirs.nHalconMinor);
    if (mine.nDebugBuild  != theirs.nDebugBuild)  return diff("nDebugBuild",  mine.nDebugBuild,  theirs.nDebugBuild);
    return QString();
}

}
```

`src/01视觉内核/abi/CMakeLists.txt`：

```cmake
# 20260902 ZJH 契约共享库：主程序、全部算子 DLL、测试都链接它。源文件显式列举
set(QZ_FOUNDATION_DIR "${CMAKE_SOURCE_DIR}/src/00工程底座")
add_library(quartz_abi SHARED
    AbiExport.h
    ToolPluginAbi.h
    ToolPluginAbi.cpp
    # 20260902 ZJH 进程唯一件：头文件留在 00工程底座，源码由本 DLL 编译，保证每进程只有一份单例
    ${QZ_FOUNDATION_DIR}/Foundation.cpp
    ${QZ_FOUNDATION_DIR}/Paths.cpp
    ${QZ_FOUNDATION_DIR}/Logger.cpp
    ${QZ_FOUNDATION_DIR}/Watchdog.cpp
    ${QZ_FOUNDATION_DIR}/CrashGuard.cpp
    ${QZ_FOUNDATION_DIR}/WorkerHost.cpp
)
# 20260902 ZJH QUARTZ_ABI_BUILD 只在编本 DLL 时定义：两个导出宏靠它切换 dllexport / dllimport
target_compile_definitions(quartz_abi PRIVATE QUARTZ_ABI_BUILD)
target_include_directories(quartz_abi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# 20260902 ZJH dbghelp 随 CrashGuard 一起搬过来；HALCON 从这里起对全部下游可见
target_link_libraries(quartz_abi PUBLIC quartz_foundation Qt6::Core halcon::cppxl PRIVATE dbghelp)
```

- [ ] **Step 6: 测试目标改链 abi，写指纹测试**

`src/tests/CMakeLists.txt`：链接行改为 `target_link_libraries(quartz_tests PRIVATE quartz_abi doctest::doctest Qt6::Core)`（foundation 经 abi 的 PUBLIC 传递），源文件列表加 `TestAbi.cpp`。POST_BUILD 的 Qt 拷贝保留。

`src/tests/TestAbi.cpp`：

```cpp
// 20260902 ZJH 指纹来自编译期宏：测试进程与插件 DLL 由同一工具链编出，这里的值就是主程序要求的值
#include <doctest/doctest.h>
#include "ToolPluginAbi.h"
#include "Foundation.h"

using namespace quartz::abi;

TEST_CASE("Abi: 指纹字段来自编译期宏") {
    const ToolPluginAbi fp = makeFingerprint("test", "0.1");
    CHECK(fp.nStructSize == static_cast<quint32>(sizeof(ToolPluginAbi)));
    CHECK(fp.nAbiVersion == kAbiVersion);
    CHECK(fp.nMsvcVersion == static_cast<quint32>(_MSC_VER));
    CHECK(fp.nQtVersion == static_cast<quint32>(QT_VERSION));
    CHECK(fp.nHalconMajor == 26u);
    CHECK(fp.nHalconMinor == 5u);
#if defined(_DEBUG)
    CHECK(fp.nDebugBuild == 1u);
#else
    CHECK(fp.nDebugBuild == 0u);
#endif
    CHECK(QString::fromLatin1(fp.szPluginName) == QStringLiteral("test"));
    CHECK(QString::fromLatin1(fp.szPluginVersion) == QStringLiteral("0.1"));
    // 20260902 ZJH 31 个字符以上的名字截断且仍以 '\0' 结尾
    const ToolPluginAbi fpLong = makeFingerprint("0123456789012345678901234567890123456789", "1");
    CHECK(std::strlen(fpLong.szPluginName) == 31);
    CHECK(quartz::foundation::versionString() == QStringLiteral("0.1"));   // abi 导出的 foundation 符号可用
}

TEST_CASE("Abi: 指纹比对逐字段报差异") {
    const ToolPluginAbi mine = makeFingerprint("host", "0.1");
    ToolPluginAbi theirs = makeFingerprint("plugin", "9.9");
    CHECK(fingerprintDiff(mine, theirs).isEmpty());          // 名字与版本不参与比对
    theirs.nQtVersion += 1;
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nQtVersion")));
    theirs = mine;
    theirs.nAbiVersion = 999;
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nAbiVersion 1 != 999")));
    theirs = mine;
    theirs.nStructSize += 4;
    CHECK(fingerprintDiff(mine, theirs).startsWith(QStringLiteral("nStructSize")));
    theirs = mine;
    theirs.nDebugBuild ^= 1u;
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nDebugBuild")));
}
```

- [ ] **Step 7: 重新配置、编译、跑全量**

Run: `cmake --preset vs2026` 然后 `cmake --build --preset debug --target quartz_tests`
Expected: 配置输出含 `HALCON: E:/DevelopmentTools/halcon/...`；零警告；`build\Debug\` 下出现 `quartz_abi.dll`。
Run: `build\Debug\quartz_tests.exe`（三遍）
Expected: `test cases: 55 | 55 passed | 0 failed | 0 skipped`。若报 `LNK2019` 找不到某个 `Logger::xxx`，就是漏加导出宏；若报 C4251，就是把宏加到类上而不是方法上（WorkerBase 除外）。

- [ ] **Step 8: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b2 Task 1：HALCON 接入与 quartz_abi.dll 骨架
- **修改文件**: `CMakeLists.txt`, `CMakePresets.json`, `src/00工程底座/FoundationExport.h`, `src/00工程底座/CMakeLists.txt`, `src/00工程底座/Foundation.h`, `src/00工程底座/Logger.h`, `src/00工程底座/Watchdog.h`, `src/00工程底座/CrashGuard.h`, `src/00工程底座/WorkerHost.h`, `src/01视觉内核/abi/AbiExport.h`, `src/01视觉内核/abi/ToolPluginAbi.h`, `src/01视觉内核/abi/ToolPluginAbi.cpp`, `src/01视觉内核/abi/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestAbi.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 顶层 CMake 导入 HALCON（HALCON_ROOT 配置期校验）与 Qt Widgets；进程唯一件源码改由 quartz_abi.dll 编译并经 QUARTZ_FOUNDATION_API 导出，静态库只留值语义件；插件指纹结构、makeFingerprint、fingerprintDiff；测试改链 abi，55 项全绿
- **关联功能**: 分层落地（设计文档 §3 回写、§5.7、§17）
```

```powershell
git add CMakeLists.txt CMakePresets.json "src/00工程底座/FoundationExport.h" "src/00工程底座/CMakeLists.txt" "src/00工程底座/Foundation.h" "src/00工程底座/Logger.h" "src/00工程底座/Watchdog.h" "src/00工程底座/CrashGuard.h" "src/00工程底座/WorkerHost.h" "src/01视觉内核/abi/AbiExport.h" "src/01视觉内核/abi/ToolPluginAbi.h" "src/01视觉内核/abi/ToolPluginAbi.cpp" "src/01视觉内核/abi/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestAbi.cpp DEVLOG.md
git commit -m "feat(abi): HALCON 接入与 quartz_abi.dll 骨架，进程唯一件迁入 abi

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 2: abi 契约头文件：Frame、ToolStatus、ParamSpec/ParamSet、FieldDesc/ResultTable、RunContext/ToolContext、ITool、IToolRegistry、IInferenceEngine、ICommAccess/ICalibView

**Files:**
- Create: `src/01视觉内核/abi/Frame.h`、`ToolStatus.h`、`ParamSpec.h`、`ParamSet.h`、`ParamSet.cpp`、`FieldDesc.h`、`ResultTable.h`、`ResultTable.cpp`、`RunContext.h`、`ToolContext.h`、`ITool.h`、`IToolRegistry.h`、`IInferenceEngine.h`、`ICommAccess.h`、`ICalibView.h`
- Modify: `src/01视觉内核/abi/CMakeLists.txt`（源文件列表）、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestParamSet.cpp`、`src/tests/TestResultTable.cpp`

**Interfaces:**
- Consumes: Task 1 的 `QUARTZ_ABI_API`、`halcon::cppxl`。
- Produces（全部在 `namespace quartz::abi`）：`enum class TriggerSource`、`struct Frame`、`using FramePtr = std::shared_ptr<const Frame>`；`enum class ToolStatus { Ok, NotFound, BadInput, ConfigError, Failed, Timeout }` 与 `const char* toolStatusName(ToolStatus)`；`enum class ParamTier`、`enum class ParamType`、`struct ParamSpec`；`class ParamSet { set value contains keys toJson fromJson validate }`；`struct FieldDesc`；`class ResultTable { keyOf setScalar scalar hasScalar scalarKeys setFrameMat frameMat hasFrameMat setImage image hasImage setPointCloud pointCloud clear }`；`struct RunContext`；`struct ToolContext { strNode pRun hoBase strError table() frame() stopRequested() }`；`class ITool`；`class IToolRegistry { using Factory = std::function<std::unique_ptr<ITool>()>; registerTool }`；`class IInferenceEngine` 与 `ModelDesc InferRequest InferResult`；`class ICommAccess`；`class ICalibView`。

- [ ] **Step 1: 写头文件（纯数据与接口）**

`Frame.h`：

```cpp
#pragma once
#include <QString>
#include <QtGlobal>
#include <memory>
#include <HalconCpp.h>

namespace quartz::abi {

enum class TriggerSource { Continuous, Hardware, Software, Comm };

// 20260902 ZJH 不可变帧（spec §5.1）：跨线程只传 FramePtr；HImage 引用池块或 HALCON 自有内存，
// HImage 到 QImage 的转换只在适配层且显式拷贝一次
struct Frame {
    quint64            nFrameId = 0;                       // 相机内递增
    qint64             nTsUs    = 0;                       // 采集时刻，单调时钟微秒（Clock.h 的 nowUs）
    quint64            nPartNo  = 0;                       // 件号，0 表示未知
    QString            strCamera;                          // 相机名
    TriggerSource      source   = TriggerSource::Continuous;
    HalconCpp::HImage  hoImage;
};
using FramePtr = std::shared_ptr<const Frame>;

}
```

`ToolStatus.h`：

```cpp
#pragma once
namespace quartz::abi {
enum class ToolStatus { Ok, NotFound, BadInput, ConfigError, Failed, Timeout };
// 20260902 ZJH 日志与清单里显示用；新增枚举值只准追加在末尾并同步这里
inline const char* toolStatusName(ToolStatus s) {
    switch (s) {
    case ToolStatus::Ok:          return "Ok";
    case ToolStatus::NotFound:    return "NotFound";
    case ToolStatus::BadInput:    return "BadInput";
    case ToolStatus::ConfigError: return "ConfigError";
    case ToolStatus::Failed:      return "Failed";
    case ToolStatus::Timeout:     return "Timeout";
    }
    return "?";
}
}
```

`ParamSpec.h`（spec §5.2 原文，层级与分组必填）：

```cpp
#pragma once
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>

namespace quartz::abi {

enum class ParamTier { Field, Judge, Expert, Display };   // 现场 / 判定 / 专家 / 显示
enum class ParamType { Bool, Int, Double, Text, Enum, Button, Roi };

// 20260902 ZJH 算子静态声明参数（spec §2 原则 4）：界面按它渲染，没有手写的算子对话框；
// Roi 由界面层的在图编辑器处理，值以 JSON 存
struct ParamSpec {
    QString      strKey;
    QString      strLabel;
    ParamTier    tier = ParamTier::Field;
    QString      strGroup;
    ParamType    type = ParamType::Double;
    QVariant     varDefault, varMin, varMax;
    int          nDecimals = 2;
    QStringList  lstEnumText;
    QVariantList lstEnumValue;
    QString      strSuffix;
    QString      strTip;
    QString      strDependKey;
    QVariantList lstShowWhen;
    bool         bOddOnly = false;
};

}
```

`ParamSet.h`：

```cpp
#pragma once
#include "AbiExport.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QVariantMap>
#include <QVector>

namespace quartz::abi {

// 20260902 ZJH 校验后的参数值集（spec §5.2 / §5.6）：算子的 applyParams 只收它；未知键原样保留（前向兼容）
class ParamSet {
public:
    QUARTZ_ABI_API void     set(const QString& strKey, const QVariant& value);
    QUARTZ_ABI_API QVariant value(const QString& strKey, const QVariant& varDefault = QVariant()) const;
    QUARTZ_ABI_API bool     contains(const QString& strKey) const;
    QUARTZ_ABI_API QStringList keys() const;
    QUARTZ_ABI_API QJsonObject toJson() const;
    QUARTZ_ABI_API static ParamSet fromJson(const QJsonObject& o);
    // 20260902 ZJH 热更新语义（spec §5.6）：能自动修正的修正并回显（钳到边界、偶数加一、缺省填入），
    // 不能的拒绝并给原因（枚举值不在表内）。pCorrections 每条形如 "key: 旧 -> 新"
    QUARTZ_ABI_API static bool validate(const QVector<ParamSpec>& specs, ParamSet& io, QString* pErr, QStringList* pCorrections = nullptr);
private:
    QVariantMap m_map;
};

}
```

`ParamSet.cpp`：

```cpp
#include "ParamSet.h"

namespace quartz::abi {

void ParamSet::set(const QString& strKey, const QVariant& value) { m_map.insert(strKey, value); }
QVariant ParamSet::value(const QString& strKey, const QVariant& varDefault) const { return m_map.value(strKey, varDefault); }
bool ParamSet::contains(const QString& strKey) const { return m_map.contains(strKey); }
QStringList ParamSet::keys() const { return m_map.keys(); }
QJsonObject ParamSet::toJson() const { return QJsonObject::fromVariantMap(m_map); }
ParamSet ParamSet::fromJson(const QJsonObject& o) { ParamSet ps; ps.m_map = o.toVariantMap(); return ps; }

bool ParamSet::validate(const QVector<ParamSpec>& specs, ParamSet& io, QString* pErr, QStringList* pCorrections) {
    for (const ParamSpec& spec : specs) {
        if (!io.contains(spec.strKey)) { io.set(spec.strKey, spec.varDefault); continue; }   // 20260902 ZJH 缺省填入不算修正
        const QVariant varOld = io.value(spec.strKey);
        switch (spec.type) {
        case ParamType::Int: {
            qlonglong n = varOld.toLongLong();
            if (spec.varMin.isValid() && n < spec.varMin.toLongLong()) n = spec.varMin.toLongLong();
            if (spec.varMax.isValid() && n > spec.varMax.toLongLong()) n = spec.varMax.toLongLong();
            // 20260902 ZJH 奇数约束：偶数加一；加一越上界就减二，仍是奇数且不越界
            if (spec.bOddOnly && n % 2 == 0) { n += 1; if (spec.varMax.isValid() && n > spec.varMax.toLongLong()) n -= 2; }
            if (n != varOld.toLongLong()) {
                io.set(spec.strKey, n);
                if (pCorrections) *pCorrections << QStringLiteral("%1: %2 -> %3").arg(spec.strKey).arg(varOld.toLongLong()).arg(n);
            }
            break;
        }
        case ParamType::Double: {
            double d = varOld.toDouble();
            if (spec.varMin.isValid() && d < spec.varMin.toDouble()) d = spec.varMin.toDouble();
            if (spec.varMax.isValid() && d > spec.varMax.toDouble()) d = spec.varMax.toDouble();
            if (d != varOld.toDouble()) {
                io.set(spec.strKey, d);
                if (pCorrections) *pCorrections << QStringLiteral("%1: %2 -> %3").arg(spec.strKey).arg(varOld.toDouble()).arg(d);
            }
            break;
        }
        case ParamType::Enum: {
            // 20260902 ZJH 枚举没有「最近的合法值」，改不了就拒绝，让界面回显原因
            if (!spec.lstEnumValue.contains(varOld)) {
                if (pErr) *pErr = QStringLiteral("键 %1 的值 %2 不在枚举表内").arg(spec.strKey, varOld.toString());
                return false;
            }
            break;
        }
        case ParamType::Bool: case ParamType::Text: case ParamType::Button: case ParamType::Roi:
            break;
        }
    }
    return true;
}

}
```

`FieldDesc.h`：

```cpp
#pragma once
#include <QString>
namespace quartz::abi {
// 20260902 ZJH 算子输出自描述（spec §5.3）：清单与判定算子按它找字段，不猜
struct FieldDesc {
    QString strName;
    QString strDisplay;
    int     nType = 0;         // QMetaType::Type
    QString strUnit;
    bool    bMultiRow = false;
};
}
```

`ResultTable.h`：

```cpp
#pragma once
#include "AbiExport.h"
#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <HalconCpp.h>

namespace quartz::abi {

// 20260902 ZJH 结果表（spec §5.3）：键固定为「节点名.字段名」；标量值一律 QVariantList（单值即 N=1）；
// 坐标系表存 HHomMat2D，图像表存 HImage，点云只留槽位。每次运行新建一张，由工位线程独占写，运行结束冻结，所以不加锁
class ResultTable {
public:
    QUARTZ_ABI_API static QString keyOf(const QString& strNode, const QString& strField);
    QUARTZ_ABI_API void         setScalar(const QString& strNode, const QString& strField, const QVariantList& values);
    QUARTZ_ABI_API QVariantList scalar(const QString& strKey) const;          // 缺键返回空表
    QUARTZ_ABI_API bool         hasScalar(const QString& strKey) const;
    QUARTZ_ABI_API QStringList  scalarKeys() const;
    QUARTZ_ABI_API void                 setFrameMat(const QString& strNode, const QString& strField, const HalconCpp::HHomMat2D& hoMat);
    QUARTZ_ABI_API HalconCpp::HHomMat2D frameMat(const QString& strKey) const;   // 缺键返回单位阵
    QUARTZ_ABI_API bool                 hasFrameMat(const QString& strKey) const;
    QUARTZ_ABI_API void              setImage(const QString& strNode, const QString& strField, const HalconCpp::HImage& hoImage);
    QUARTZ_ABI_API HalconCpp::HImage image(const QString& strKey) const;      // 缺键返回空 HImage
    QUARTZ_ABI_API bool              hasImage(const QString& strKey) const;
    QUARTZ_ABI_API void       setPointCloud(const QString& strNode, const QString& strField, const QByteArray& raw);   // 槽位：只存不解释
    QUARTZ_ABI_API QByteArray pointCloud(const QString& strKey) const;
    QUARTZ_ABI_API void clear();
private:
    QHash<QString, QVariantList>          m_mapScalar;
    QHash<QString, HalconCpp::HHomMat2D>  m_mapFrameMat;
    QHash<QString, HalconCpp::HImage>     m_mapImage;
    QHash<QString, QByteArray>            m_mapCloud;
};

}
```

`ResultTable.cpp`：

```cpp
#include "ResultTable.h"

namespace quartz::abi {

QString ResultTable::keyOf(const QString& strNode, const QString& strField) { return strNode + QLatin1Char('.') + strField; }
void ResultTable::setScalar(const QString& strNode, const QString& strField, const QVariantList& values) { m_mapScalar.insert(keyOf(strNode, strField), values); }
QVariantList ResultTable::scalar(const QString& strKey) const { return m_mapScalar.value(strKey); }
bool ResultTable::hasScalar(const QString& strKey) const { return m_mapScalar.contains(strKey); }
QStringList ResultTable::scalarKeys() const { return m_mapScalar.keys(); }
void ResultTable::setFrameMat(const QString& strNode, const QString& strField, const HalconCpp::HHomMat2D& hoMat) { m_mapFrameMat.insert(keyOf(strNode, strField), hoMat); }
HalconCpp::HHomMat2D ResultTable::frameMat(const QString& strKey) const {
    const auto it = m_mapFrameMat.constFind(strKey);
    if (it != m_mapFrameMat.constEnd()) return it.value();
    HalconCpp::HHomMat2D hoIdentity;
    hoIdentity.HomMat2dIdentity();   // 20260902 ZJH 缺键给单位阵：算子里不许出现「有没有基准坐标系」的分支（spec §5.4）
    return hoIdentity;
}
bool ResultTable::hasFrameMat(const QString& strKey) const { return m_mapFrameMat.contains(strKey); }
void ResultTable::setImage(const QString& strNode, const QString& strField, const HalconCpp::HImage& hoImage) { m_mapImage.insert(keyOf(strNode, strField), hoImage); }
HalconCpp::HImage ResultTable::image(const QString& strKey) const { return m_mapImage.value(strKey); }
bool ResultTable::hasImage(const QString& strKey) const { return m_mapImage.contains(strKey); }
void ResultTable::setPointCloud(const QString& strNode, const QString& strField, const QByteArray& raw) { m_mapCloud.insert(keyOf(strNode, strField), raw); }
QByteArray ResultTable::pointCloud(const QString& strKey) const { return m_mapCloud.value(strKey); }
void ResultTable::clear() { m_mapScalar.clear(); m_mapFrameMat.clear(); m_mapImage.clear(); m_mapCloud.clear(); }

}
```

`ICommAccess.h`（S3 实现）：

```cpp
#pragma once
#include <QString>
#include <QVector>
#include <QtGlobal>
namespace quartz::abi {
// 20260902 ZJH 算子访问通信的只读接口，实现在主程序（CommPool），算子看不见实现类（spec §5.7）。S3 才有实现
class ICommAccess {
public:
    virtual ~ICommAccess() = default;
    virtual bool readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) = 0;
    virtual bool writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) = 0;
    // 新虚函数只准追加在末尾
};
}
```

`ICalibView.h`（S5 实现）：

```cpp
#pragma once
#include <HalconCpp.h>
namespace quartz::abi {
// 20260902 ZJH 算子访问标定的只读接口（对位扩展的落点，spec §15）。S5 才有实现；没有标定时 hasScale 为 false
class ICalibView {
public:
    virtual ~ICalibView() = default;
    virtual bool hasScale() const = 0;
    virtual double mmPerPixel() const = 0;
    virtual HalconCpp::HHomMat2D worldFromPixel() const = 0;
    // 新虚函数只准追加在末尾
};
}
```

`IInferenceEngine.h`（spec §6.2 原文；放在 abi 而不是 02引擎：`ToolContext` 要持它的指针，算子看得见的类型只能在 abi。02引擎 的 README 在 Task 8 同步）：

```cpp
#pragma once
#include "Frame.h"
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <future>
#include <HalconCpp.h>

namespace quartz::abi {

struct ModelDesc    { QString strId; QString strPath; QString strKind; int nVersion = 0; };   // kind: classify / anomaly / segment / detect
struct InferRequest { FramePtr frame; HalconCpp::HRegion hoRoi; QString strModelId; int nTimeoutMs = 0; };
struct InferResult  { bool bOk = false; QString strError; QVariantMap values; HalconCpp::HRegion hoRegion; qint64 nUs = 0; };

// 20260902 ZJH 推理引擎接口：submit 不阻塞工位线程，结果经 future 回来。HalconDlEngine 在 S6，OnnxEngine 在 S7
class IInferenceEngine {
public:
    virtual ~IInferenceEngine() = default;
    virtual bool loadModel(const ModelDesc& desc, QString* pErr) = 0;
    virtual void unloadModel(const QString& strId) = 0;
    virtual std::future<InferResult> submit(const InferRequest& req) = 0;
    virtual QStringList loadedModels() const = 0;
    // 新虚函数只准追加在末尾
};

}
```

`RunContext.h`：

```cpp
#pragma once
#include "Frame.h"
#include "ResultTable.h"
#include <atomic>
namespace quartz::abi {
class ICommAccess; class ICalibView; class IInferenceEngine;
// 20260902 ZJH 一次运行共享的东西（spec §5.4），由 StationRunner 准备；算子经 ToolContext 间接访问
struct RunContext {
    FramePtr           frame;
    ResultTable*       pTable = nullptr;
    std::atomic_bool*  pStop  = nullptr;
    ICommAccess*       pComm  = nullptr;
    const ICalibView*  pCalib = nullptr;
    IInferenceEngine*  pInfer = nullptr;
};
}
```

`ToolContext.h`：

```cpp
#pragma once
#include "RunContext.h"
#include <QString>
namespace quartz::abi {
// 20260902 ZJH 单个节点的运行上下文（spec §5.4）：RunContext 全部内容加节点名、基准坐标系、错误文本。
// hoBase 默认单位阵：算子里不许出现「有没有基准坐标系」的分支
struct ToolContext {
    QString               strNode;
    RunContext*           pRun = nullptr;
    HalconCpp::HHomMat2D  hoBase;
    QString               strError;
    ToolContext() { hoBase.HomMat2dIdentity(); }
    ResultTable& table() const { return *pRun->pTable; }
    const Frame* frame() const { return pRun ? pRun->frame.get() : nullptr; }
    bool stopRequested() const { return pRun && pRun->pStop && pRun->pStop->load(); }
};
}
```

`ITool.h`（spec §5.2 原文）：

```cpp
#pragma once
#include "FieldDesc.h"
#include "ParamSet.h"
#include "ParamSpec.h"
#include "ToolContext.h"
#include "ToolStatus.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::abi {
// 20260902 ZJH 算子唯一接口。新虚函数只准追加在末尾，改签名或插在中间必须升 kAbiVersion
class ITool {
public:
    virtual ~ITool() = default;
    virtual QString typeName() const = 0;
    virtual QString displayName() const = 0;
    virtual QString category() const = 0;                       // 采集 / 定位 / 测量 / 判定 / 通信 / 输出
    virtual const QVector<ParamSpec>& paramSpecs() const = 0;   // 静态声明，不跑也能问
    virtual QVector<FieldDesc> outputFields() const = 0;
    virtual bool applyParams(const ParamSet& params, QString* pErr) = 0;
    virtual ToolStatus run(ToolContext& ctx) = 0;              // 绝不抛异常
    virtual void save(QJsonObject& o) const = 0;
    virtual void load(const QJsonObject& o) = 0;
};
}
```

`IToolRegistry.h`（spec §5.7 原文）：

```cpp
#pragma once
#include "ITool.h"
#include <functional>
#include <memory>
namespace quartz::abi {
// 20260902 ZJH 注册反转（spec §5.7）：主程序实现并递给插件，插件不链接主程序的注册表符号
class IToolRegistry {
public:
    using Factory = std::function<std::unique_ptr<ITool>()>;
    virtual ~IToolRegistry() = default;
    virtual bool registerTool(const QString& strTypeName, Factory factory, QString* pErr) = 0;   // 重名一律拒绝
};
}
```

- [ ] **Step 2: 加进 abi 的源文件列表与测试列表**

`src/01视觉内核/abi/CMakeLists.txt` 的 `add_library(quartz_abi SHARED ...)` 里在 `ToolPluginAbi.cpp` 之后加：`Frame.h ToolStatus.h ParamSpec.h ParamSet.h ParamSet.cpp FieldDesc.h ResultTable.h ResultTable.cpp RunContext.h ToolContext.h ITool.h IToolRegistry.h IInferenceEngine.h ICommAccess.h ICalibView.h`。`src/tests/CMakeLists.txt` 加 `TestParamSet.cpp` 与 `TestResultTable.cpp`。

- [ ] **Step 3: 写测试**

`src/tests/TestParamSet.cpp`：

```cpp
// 20260902 ZJH 参数校验是热更新的闸门：钳制、缺省、奇数、枚举拒绝、JSON 往返
#include <doctest/doctest.h>
#include "ParamSet.h"

using namespace quartz::abi;

static QVector<ParamSpec> makeSpecs() {
    ParamSpec a; a.strKey = "threshold"; a.strLabel = "阈值"; a.tier = ParamTier::Field;  a.strGroup = "边缘"; a.type = ParamType::Int;    a.varDefault = 30;     a.varMin = 1;   a.varMax = 255;
    ParamSpec b; b.strKey = "kernel";    b.strLabel = "核";   b.tier = ParamTier::Expert; b.strGroup = "滤波"; b.type = ParamType::Int;    b.varDefault = 3;      b.varMin = 1;   b.varMax = 31; b.bOddOnly = true;
    ParamSpec c; c.strKey = "mode";      c.strLabel = "模式"; c.tier = ParamTier::Field;  c.strGroup = "通用"; c.type = ParamType::Enum;   c.varDefault = "fast"; c.lstEnumText = {"快", "准"}; c.lstEnumValue = {"fast", "accurate"};
    ParamSpec d; d.strKey = "score";     d.strLabel = "分数"; d.tier = ParamTier::Judge;  d.strGroup = "判定"; d.type = ParamType::Double; d.varDefault = 0.7;    d.varMin = 0.0; d.varMax = 1.0;
    return {a, b, c, d};
}

TEST_CASE("ParamSet: 缺省填入与范围钳制并回显修正") {
    ParamSet ps;
    ps.set("threshold", 999);
    ps.set("score", -0.5);
    QString strErr; QStringList fixes;
    REQUIRE(ParamSet::validate(makeSpecs(), ps, &strErr, &fixes));
    CHECK(ps.value("threshold").toInt() == 255);
    CHECK(ps.value("score").toDouble() == doctest::Approx(0.0));
    CHECK(ps.value("kernel").toInt() == 3);                  // 20260902 ZJH 缺省填入
    CHECK(ps.value("mode").toString() == "fast");
    REQUIRE(fixes.size() == 2);
    CHECK(fixes[0].contains("threshold"));
    CHECK(fixes[1].contains("score"));
}

TEST_CASE("ParamSet: 枚举值不在表内拒绝并给原因") {
    ParamSet ps;
    ps.set("mode", "turbo");
    QString strErr;
    CHECK_FALSE(ParamSet::validate(makeSpecs(), ps, &strErr));
    CHECK(strErr.contains("mode"));
    CHECK(strErr.contains("turbo"));
}

TEST_CASE("ParamSet: 奇数约束偶数加一；JSON 往返恒等") {
    ParamSet ps;
    ps.set("kernel", 4);
    ps.set("extra", "keep me");                               // 20260902 ZJH 未知键原样保留
    QString strErr; QStringList fixes;
    REQUIRE(ParamSet::validate(makeSpecs(), ps, &strErr, &fixes));
    CHECK(ps.value("kernel").toInt() == 5);
    CHECK(ps.value("extra").toString() == "keep me");
    REQUIRE(fixes.size() == 1);
    CHECK(fixes[0] == "kernel: 4 -> 5");
    const QJsonObject o = ps.toJson();
    const ParamSet back = ParamSet::fromJson(o);
    CHECK(back.toJson() == o);
    CHECK(back.keys().size() == 5);
}
```

`src/tests/TestResultTable.cpp`：

```cpp
// 20260902 ZJH 结果表是算子之间唯一的数据通道，键格式与三种表的存取必须钉死
#include <doctest/doctest.h>
#include "ResultTable.h"

using namespace quartz::abi;

TEST_CASE("ResultTable: 标量键为 节点.字段，单值即 N=1") {
    ResultTable t;
    t.setScalar("卡尺", "width", {12.5});
    t.setScalar("找圆", "radius", {3.0, 3.1});
    CHECK(ResultTable::keyOf("卡尺", "width") == "卡尺.width");
    REQUIRE(t.hasScalar("卡尺.width"));
    CHECK(t.scalar("卡尺.width").size() == 1);
    CHECK(t.scalar("卡尺.width")[0].toDouble() == doctest::Approx(12.5));
    CHECK(t.scalar("找圆.radius").size() == 2);
    CHECK(t.scalarKeys().size() == 2);
}

TEST_CASE("ResultTable: 坐标系表与图像表存取") {
    ResultTable t;
    HalconCpp::HHomMat2D hoMat;
    hoMat.HomMat2dIdentity();
    hoMat = hoMat.HomMat2dTranslate(10.0, 20.0);
    t.setFrameMat("匹配", "base", hoMat);
    REQUIRE(t.hasFrameMat("匹配.base"));
    const HalconCpp::HTuple ht = t.frameMat("匹配.base").ConvertToTuple();
    REQUIRE(ht.Length() == 6);
    CHECK(ht[2].D() == doctest::Approx(10.0));               // 20260902 ZJH 平移 x 是第 3 个元素
    CHECK(t.frameMat("没有.这个").ConvertToTuple()[0].D() == doctest::Approx(1.0));   // 缺键给单位阵
    HalconCpp::HImage hoImg;
    hoImg.GenImageConst("byte", 32, 16);
    t.setImage("源", "image", hoImg);
    REQUIRE(t.hasImage("源.image"));
    CHECK(t.image("源.image").Width() == 32);
}

TEST_CASE("ResultTable: 缺键返回空并 has 为 false；点云槽位只存不解释") {
    ResultTable t;
    CHECK_FALSE(t.hasScalar("x.y"));
    CHECK(t.scalar("x.y").isEmpty());
    CHECK_FALSE(t.hasFrameMat("x.y"));
    CHECK_FALSE(t.hasImage("x.y"));
    t.setPointCloud("3d", "cloud", QByteArray("raw"));
    CHECK(t.pointCloud("3d.cloud") == QByteArray("raw"));
    t.clear();
    CHECK(t.scalarKeys().isEmpty());
}
```

- [ ] **Step 4: 编译、跑全量**

Run: `cmake --build --preset debug --target quartz_tests`；`build\Debug\quartz_tests.exe`（三遍）
Expected: 零警告；`test cases: 61 | 61 passed | 0 failed | 0 skipped`。HALCON 授权缺失时 `GenImageConst` 会抛 `HException`，那是环境问题，记入报告而不是改测试。

- [ ] **Step 5: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b2 Task 2：abi 契约头文件
- **修改文件**: `src/01视觉内核/abi/`（Frame.h ToolStatus.h ParamSpec.h ParamSet.h/.cpp FieldDesc.h ResultTable.h/.cpp RunContext.h ToolContext.h ITool.h IToolRegistry.h IInferenceEngine.h ICommAccess.h ICalibView.h CMakeLists.txt）, `src/tests/CMakeLists.txt`, `src/tests/TestParamSet.cpp`, `src/tests/TestResultTable.cpp`
- **修改类型**: 新增
- **修改内容**: 主程序与算子共用的契约：不可变帧、状态码、参数静态声明与校验值集（钳制、缺省、奇数、枚举拒绝、JSON 往返）、输出自描述、结果表（标量/坐标系/图像/点云槽位）、运行上下文、算子接口、注册接口、推理引擎接口、通信与标定只读接口；61 项全绿
- **关联功能**: 视觉内核契约（设计文档 §5.1–5.4、§5.7、§6.2）
```

```powershell
git add "src/01视觉内核/abi" src/tests/CMakeLists.txt src/tests/TestParamSet.cpp src/tests/TestResultTable.cpp DEVLOG.md
git commit -m "feat(abi): 契约头文件与 ParamSet、ResultTable

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

（`src/01视觉内核/abi` 是本任务的专属目录，里面只有 Task 1 已提交的文件与本任务新增文件，算「具体路径」。）

---

### Task 3: ToolRegistry、PluginHost（SEH 加载、指纹校验、绝不卸载）、算子 DLL 的 CMake 函数、两个测试插件

**Files:**
- Create: `cmake/QuartzToolPlugin.cmake`
- Modify: `CMakeLists.txt`（`include(cmake/QuartzToolPlugin.cmake)` 去掉 `OPTIONAL`；`add_subdirectory(src/01视觉内核)`）
- Create: `src/01视觉内核/ToolRegistry.h`、`ToolRegistry.cpp`、`PluginHost.h`、`PluginHost.cpp`、`src/01视觉内核/CMakeLists.txt`
- Create: `src/tests/plugins/CMakeLists.txt`、`src/tests/plugins/fakegood/FakeTool.h`、`FakeTool.cpp`、`Plugin.cpp`、`src/tests/plugins/fakebad/Plugin.cpp`
- Modify: `src/tests/CMakeLists.txt`
- Test: `src/tests/TestPluginHost.cpp`

**Interfaces:**
- Consumes: Task 1 的 `makeFingerprint fingerprintDiff kToolAbiFnName kRegisterToolsFnName QuartzToolAbiFn QuartzRegisterToolsFn`；Task 2 的 `ITool IToolRegistry ToolContext RunContext ResultTable ParamSet ParamSpec FieldDesc`；foundation 的 `QZ_LOGI/QZ_LOGW`。
- Produces（`namespace quartz::vision`）：`class ToolRegistry : public abi::IToolRegistry { registerTool create typeNames count clear }`；`struct PluginRecord { strFile strName strVersion bLoaded strReason nToolsRegistered }`；`class PluginHost { static hostFingerprint(); static QString checkFingerprint(const abi::ToolPluginAbi&); int loadAll(const QString& strDir, ToolRegistry& registry); QVector<PluginRecord> records() const; }`；CMake 函数 `quartz_add_tool_plugin(NAME SOURCES ... [OUTPUT_DIR dir])`；测试插件 `quartz_tool_fakegood.dll`（登记 `FakeTool`，运行后写 `节点.answer = 42`）与 `quartz_tool_fakebad.dll`（`nAbiVersion = 999`），产物在 `build/<配置>/testroot/plugins/tools/`。

- [ ] **Step 1: CMake 函数与 vision 静态库**

`cmake/QuartzToolPlugin.cmake`：

```cmake
# 20260902 ZJH 算子 DLL 的统一写法（spec §5.7、§12、§17）：产物落 plugins/tools/，无 lib 前缀，
# 只链 abi（经它传递 foundation、QtCore、HALCON）；不许链 quartz_vision。宏由顶层统一下发，这里不动
function(quartz_add_tool_plugin NAME)
    cmake_parse_arguments(P "" "OUTPUT_DIR" "SOURCES" ${ARGN})
    add_library(${NAME} SHARED ${P_SOURCES})
    target_link_libraries(${NAME} PRIVATE quartz_abi)
    if(NOT P_OUTPUT_DIR)
        set(P_OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/tools")
    endif()
    set_target_properties(${NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${P_OUTPUT_DIR}" PREFIX "")
    target_compile_definitions(${NAME} PRIVATE QUARTZ_PLUGIN_NAME="${NAME}")
endfunction()
```

顶层 `CMakeLists.txt`：`include(cmake/QuartzToolPlugin.cmake OPTIONAL)` 改为 `include(cmake/QuartzToolPlugin.cmake)`；在 `add_subdirectory(src/01视觉内核/abi)` 之后加 `add_subdirectory(src/01视觉内核)`。

`src/01视觉内核/CMakeLists.txt`：

```cmake
# 20260902 ZJH 主程序自己用的内核（spec §3）：注册表、插件宿主；Task 5 起把 02引擎 与 03相机 的源文件也列进来。算子看不见它
add_library(quartz_vision STATIC
    ToolRegistry.h
    ToolRegistry.cpp
    PluginHost.h
    PluginHost.cpp
)
target_include_directories(quartz_vision PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(quartz_vision PUBLIC quartz_abi Qt6::Core)
```

- [ ] **Step 2: ToolRegistry**

`ToolRegistry.h`：

```cpp
#pragma once
#include "IToolRegistry.h"
#include <QMap>
#include <QMutex>
#include <QStringList>

namespace quartz::vision {

// 20260902 ZJH IToolRegistry 的唯一实现，只存在于主程序（注册反转，spec §5.7）。加锁：插件加载在主线程，
// 但 create 会在工位线程被调，两边都可能同时来
class ToolRegistry : public abi::IToolRegistry {
public:
    bool registerTool(const QString& strTypeName, Factory factory, QString* pErr) override;
    std::unique_ptr<abi::ITool> create(const QString& strTypeName) const;   // 20260902 ZJH 未知类型返回空，不抛
    QStringList typeNames() const;
    int count() const;
    void clear();
private:
    mutable QMutex           m_mutex;
    QMap<QString, Factory>   m_mapFactories;
};

}
```

`ToolRegistry.cpp`：

```cpp
#include "ToolRegistry.h"
#include "Logger.h"

namespace quartz::vision {

bool ToolRegistry::registerTool(const QString& strTypeName, Factory factory, QString* pErr) {
    if (strTypeName.isEmpty() || !factory) {
        if (pErr) *pErr = QStringLiteral("类型名或工厂为空");
        return false;
    }
    QMutexLocker locker(&m_mutex);
    // 20260902 ZJH 重名一律拒绝：两个 DLL 抢同一个类型名时，方案文件里的 type 就指不清是谁
    if (m_mapFactories.contains(strTypeName)) {
        if (pErr) *pErr = QStringLiteral("重名：类型 %1 已登记").arg(strTypeName);
        return false;
    }
    m_mapFactories.insert(strTypeName, std::move(factory));
    return true;
}

std::unique_ptr<abi::ITool> ToolRegistry::create(const QString& strTypeName) const {
    Factory factory;
    {
        QMutexLocker locker(&m_mutex);
        const auto it = m_mapFactories.constFind(strTypeName);
        if (it == m_mapFactories.constEnd()) return nullptr;
        factory = it.value();
    }
    return factory();   // 20260902 ZJH 锁外构造：算子构造可能很慢（建模型、开设备），不能锁着注册表
}

QStringList ToolRegistry::typeNames() const { QMutexLocker locker(&m_mutex); return m_mapFactories.keys(); }
int ToolRegistry::count() const { QMutexLocker locker(&m_mutex); return static_cast<int>(m_mapFactories.size()); }
void ToolRegistry::clear() { QMutexLocker locker(&m_mutex); m_mapFactories.clear(); }

}
```

- [ ] **Step 3: PluginHost**

`PluginHost.h`：

```cpp
#pragma once
#include "ToolPluginAbi.h"
#include "ToolRegistry.h"
#include <QSet>
#include <QString>
#include <QVector>

namespace quartz::vision {

// 20260902 ZJH 面板要显示的每个 DLL 的结论：加载与否、原因（是哪个指纹字段不等）
struct PluginRecord {
    QString strFile;
    QString strName;
    QString strVersion;
    bool    bLoaded = false;
    QString strReason;
    int     nToolsRegistered = 0;
};

// 20260902 ZJH 插件宿主（spec §5.7 加载流程）：按文件名排序扫描、SEH 下 LoadLibrary、逐字段比指纹、调注册函数、
// 已加载的 DLL 进程内常驻绝不 FreeLibrary（HALCON 与 Qt 对象仍活在里面时卸载等于崩溃）
class PluginHost {
public:
    static const abi::ToolPluginAbi& hostFingerprint();          // 20260902 ZJH 主程序自己的指纹，在本编译单元展开
    static QString checkFingerprint(const abi::ToolPluginAbi& theirs);   // 空串 = 合格
    int loadAll(const QString& strDir, ToolRegistry& registry);  // 20260902 ZJH 返回本次成功加载的个数；目录不存在返回 0
    QVector<PluginRecord> records() const { return m_vecRecords; }
private:
    QVector<PluginRecord> m_vecRecords;
    QSet<QString>         m_setSeen;   // 20260902 ZJH 同一文件绝不加载两次：LoadLibrary 会增引用计数，注册函数会再跑一遍
};

}
```

`PluginHost.cpp`：

```cpp
#include "PluginHost.h"
#include "Foundation.h"
#include "Logger.h"
#include <QDir>
#include <QFileInfo>
#include <vector>
#include <windows.h>

namespace quartz::vision {
namespace {

// 20260902 ZJH SEH 必须放在没有 C++ 对象（会析构的局部变量）的函数里，否则 MSVC 报 C2712；
// 返回 nullptr 时 *pdwLastError 或 *pdwSehCode 有值
HMODULE loadLibrarySeh(const wchar_t* szPath, DWORD* pdwLastError, DWORD* pdwSehCode) {
    __try {
        HMODULE hModule = LoadLibraryW(szPath);
        if (!hModule) *pdwLastError = GetLastError();
        return hModule;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *pdwSehCode = GetExceptionCode();
        return nullptr;
    }
}

// 20260902 ZJH 常驻句柄表：只进不出，表本身也故意泄漏（静态析构期不能碰它们）
std::vector<HMODULE>& residentModules() {
    static std::vector<HMODULE>* s_pModules = new std::vector<HMODULE>;
    return *s_pModules;
}

}

const abi::ToolPluginAbi& PluginHost::hostFingerprint() {
    static const abi::ToolPluginAbi s_host = abi::makeFingerprint("host", foundation::versionString());
    return s_host;
}

QString PluginHost::checkFingerprint(const abi::ToolPluginAbi& theirs) {
    return abi::fingerprintDiff(hostFingerprint(), theirs);
}

int PluginHost::loadAll(const QString& strDir, ToolRegistry& registry) {
    QDir dir(strDir);
    if (!dir.exists()) {
        QZ_LOGW("PluginHost", QStringLiteral("plugin dir missing: %1").arg(strDir));
        return 0;
    }
    // 20260902 ZJH 按文件名排序：加载顺序稳定，重名冲突时输的一方每次都一样
    const QStringList lstFiles = dir.entryList({QStringLiteral("quartz_tool_*.dll")}, QDir::Files, QDir::Name);
    int nLoaded = 0;
    for (const QString& strFile : lstFiles) {
        const QString strPath = dir.absoluteFilePath(strFile);
        if (m_setSeen.contains(strPath)) continue;
        m_setSeen.insert(strPath);
        PluginRecord rec;
        rec.strFile = strFile;
        DWORD dwLastError = 0, dwSehCode = 0;
        const std::wstring wstrPath = strPath.toStdWString();
        HMODULE hModule = loadLibrarySeh(wstrPath.c_str(), &dwLastError, &dwSehCode);
        if (!hModule) {
            rec.strReason = dwSehCode ? QStringLiteral("LoadLibrary 触发异常 0x%1").arg(dwSehCode, 8, 16, QLatin1Char('0'))
                                      : QStringLiteral("LoadLibrary 失败，错误码 %1").arg(dwLastError);
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        residentModules().push_back(hModule);   // 20260902 ZJH 从这一刻起绝不卸载，哪怕后面指纹不符
        const auto pAbiFn = reinterpret_cast<abi::QuartzToolAbiFn>(GetProcAddress(hModule, abi::kToolAbiFnName));
        const auto pRegFn = reinterpret_cast<abi::QuartzRegisterToolsFn>(GetProcAddress(hModule, abi::kRegisterToolsFnName));
        if (!pAbiFn || !pRegFn) {
            rec.strReason = QStringLiteral("缺少导出函数 %1").arg(QLatin1String(!pAbiFn ? abi::kToolAbiFnName : abi::kRegisterToolsFnName));
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        const abi::ToolPluginAbi* pTheirs = pAbiFn();
        if (!pTheirs) {
            rec.strReason = QStringLiteral("quartzToolAbi 返回空");
            m_vecRecords.push_back(rec);
            continue;
        }
        // 20260902 ZJH 先只读 nStructSize 再决定读多少：对方结构更小时不能整个拷贝
        rec.strName    = QString::fromLatin1(pTheirs->szPluginName);
        rec.strVersion = QString::fromLatin1(pTheirs->szPluginVersion);
        const QString strDiff = checkFingerprint(*pTheirs);
        if (!strDiff.isEmpty()) {
            rec.strReason = QStringLiteral("指纹不符：%1").arg(strDiff);
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        const int nBefore = registry.count();
        try {
            pRegFn(registry);
        } catch (const std::exception& e) {
            rec.strReason = QStringLiteral("quartzRegisterTools 抛异常：%1").arg(QString::fromUtf8(e.what()));
        } catch (...) {
            rec.strReason = QStringLiteral("quartzRegisterTools 抛非标准异常");
        }
        if (!rec.strReason.isEmpty()) {
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        rec.nToolsRegistered = registry.count() - nBefore;
        rec.bLoaded = true;
        ++nLoaded;
        QZ_LOGI("PluginHost", QStringLiteral("%1 loaded: %2 %3, %4 tool(s)").arg(strFile, rec.strName, rec.strVersion).arg(rec.nToolsRegistered));
        m_vecRecords.push_back(rec);
    }
    return nLoaded;
}

}
```

- [ ] **Step 4: 两个测试插件**

`src/tests/plugins/fakegood/FakeTool.h`：

```cpp
#pragma once
#include "ITool.h"

namespace quartz::tests {

// 20260902 ZJH 测试用假算子：一个 Expert 层整型参数 answer，运行时把它写进结果表
class FakeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FakeTool"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("假算子"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override;
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override;
    void load(const QJsonObject& o) override;
private:
    int m_nAnswer = 42;
};

}
```

`src/tests/plugins/fakegood/FakeTool.cpp`：

```cpp
#include "FakeTool.h"
#include <QMetaType>

namespace quartz::tests {

const QVector<abi::ParamSpec>& FakeTool::paramSpecs() const {
    // 20260902 ZJH 静态声明：不跑也能问，函数内静态只构造一次
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        abi::ParamSpec spec;
        spec.strKey = QStringLiteral("answer");
        spec.strLabel = QStringLiteral("答案");
        spec.tier = abi::ParamTier::Expert;
        spec.strGroup = QStringLiteral("测试");
        spec.type = abi::ParamType::Int;
        spec.varDefault = 42;
        spec.varMin = 0;
        spec.varMax = 100;
        return QVector<abi::ParamSpec>{spec};
    }();
    return s_vecSpecs;
}

QVector<abi::FieldDesc> FakeTool::outputFields() const {
    abi::FieldDesc f;
    f.strName = QStringLiteral("answer");
    f.strDisplay = QStringLiteral("答案");
    f.nType = QMetaType::Int;
    return {f};
}

bool FakeTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_nAnswer = checked.value(QStringLiteral("answer")).toInt();
    return true;
}

abi::ToolStatus FakeTool::run(abi::ToolContext& ctx) {
    ctx.table().setScalar(ctx.strNode, QStringLiteral("answer"), {m_nAnswer});
    return abi::ToolStatus::Ok;
}

void FakeTool::save(QJsonObject& o) const { o.insert(QStringLiteral("answer"), m_nAnswer); }
void FakeTool::load(const QJsonObject& o) { m_nAnswer = o.value(QStringLiteral("answer")).toInt(42); }

}
```

`src/tests/plugins/fakegood/Plugin.cpp`：

```cpp
// 20260902 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "FakeTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"

namespace {
// 20260902 ZJH 在本 DLL 的编译单元里展开 makeFingerprint：拿到的是本 DLL 的 MSVC/Qt/HALCON/Debug
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint("fakegood", "0.1");
}

extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    QString strErr;
    registry.registerTool(quartz::tests::FakeTool::staticTypeName(),
                          [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tests::FakeTool); }, &strErr);
}
```

`src/tests/plugins/fakebad/Plugin.cpp`：

```cpp
// 20260902 ZJH 指纹故意不符的插件：nAbiVersion 改成 999，主程序必须跳过它且面板写明「nAbiVersion 1 != 999」
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"

namespace {
const quartz::abi::ToolPluginAbi s_abi = [] {
    quartz::abi::ToolPluginAbi fp = quartz::abi::makeFingerprint("fakebad", "0.1");
    fp.nAbiVersion = 999;
    return fp;
}();
}

extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    // 20260902 ZJH 永远不该被调到：调到了就登记一个可疑名字，让测试看得见
    QString strErr;
    registry.registerTool(QStringLiteral("ShouldNeverRegister"), [] { return std::unique_ptr<quartz::abi::ITool>(); }, &strErr);
}
```

`src/tests/plugins/CMakeLists.txt`：

```cmake
# 20260902 ZJH 测试插件不落 plugins/tools/（那是主程序的真插件目录），落 testroot/plugins/tools/，
# 测试把 Paths 根指到 testroot 或直接传目录
set(QZ_TESTROOT_TOOLS "${CMAKE_BINARY_DIR}/$<CONFIG>/testroot/plugins/tools")
quartz_add_tool_plugin(quartz_tool_fakegood
    SOURCES fakegood/FakeTool.h fakegood/FakeTool.cpp fakegood/Plugin.cpp
    OUTPUT_DIR ${QZ_TESTROOT_TOOLS})
quartz_add_tool_plugin(quartz_tool_fakebad
    SOURCES fakebad/Plugin.cpp
    OUTPUT_DIR ${QZ_TESTROOT_TOOLS})
# 20260902 ZJH 只编 quartz_tests 也要把两个插件带上，否则 TestPluginHost 找不到 DLL
add_dependencies(quartz_tests quartz_tool_fakegood quartz_tool_fakebad)
```

`src/tests/CMakeLists.txt`：源文件列表加 `TestPluginHost.cpp`；链接行改为 `target_link_libraries(quartz_tests PRIVATE quartz_vision doctest::doctest Qt6::Core)`（abi 与 foundation 经 vision 传递）；文件末尾加 `add_subdirectory(plugins)`（必须在 `add_executable(quartz_tests ...)` 之后，`add_dependencies` 才找得到目标）。

- [ ] **Step 5: 测试**

`src/tests/TestPluginHost.cpp`：

```cpp
// 20260902 ZJH 插件宿主：排序与过滤、指纹不符跳过并写明字段、合格插件登记、重名拒绝、目录缺失、同文件不重复加载
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QUuid>

using namespace quartz::vision;
using namespace quartz::abi;

static QString testPluginDir() {
    return QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/tools");
}

TEST_CASE("PluginHost: 扫描目录按文件名排序并只认 quartz_tool_*.dll") {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_plugins_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    for (const char* szName : {"quartz_tool_b.dll", "quartz_tool_a.dll", "other.dll", "quartz_tool_c.txt"}) {
        QFile f(strDir + QLatin1Char('/') + QLatin1String(szName));
        REQUIRE(f.open(QIODevice::WriteOnly));   // 20260902 ZJH 0 字节文件：LoadLibrary 返回 193（不是有效的 Win32 应用），不会崩
        f.close();
    }
    PluginHost host;
    ToolRegistry registry;
    CHECK(host.loadAll(strDir, registry) == 0);
    const auto recs = host.records();
    REQUIRE(recs.size() == 2);
    CHECK(recs[0].strFile == "quartz_tool_a.dll");
    CHECK(recs[1].strFile == "quartz_tool_b.dll");
    CHECK_FALSE(recs[0].bLoaded);
    CHECK(recs[0].strReason.contains("LoadLibrary"));
    CHECK(registry.count() == 0);
    QDir(strDir).removeRecursively();
}

TEST_CASE("PluginHost: 指纹不符的插件被跳过且原因写明字段") {
    PluginHost host;
    ToolRegistry registry;
    host.loadAll(testPluginDir(), registry);
    const auto recs = host.records();
    auto it = std::find_if(recs.begin(), recs.end(), [](const PluginRecord& r) { return r.strFile == "quartz_tool_fakebad.dll"; });
    REQUIRE(it != recs.end());
    CHECK_FALSE(it->bLoaded);
    CHECK(it->strName == "fakebad");
    CHECK(it->strReason.contains("nAbiVersion 1 != 999"));
    CHECK_FALSE(registry.typeNames().contains("ShouldNeverRegister"));
}

TEST_CASE("PluginHost: 合格插件登记工厂，重名拒绝，同文件不重复加载") {
    PluginHost host;
    ToolRegistry registry;
    CHECK(host.loadAll(testPluginDir(), registry) == 1);
    const auto recs = host.records();
    auto it = std::find_if(recs.begin(), recs.end(), [](const PluginRecord& r) { return r.strFile == "quartz_tool_fakegood.dll"; });
    REQUIRE(it != recs.end());
    CHECK(it->bLoaded);
    CHECK(it->nToolsRegistered == 1);
    CHECK(it->strVersion == "0.1");
    REQUIRE(registry.typeNames().contains("FakeTool"));
    QString strErr;
    CHECK_FALSE(registry.registerTool("FakeTool", [] { return std::unique_ptr<ITool>(); }, &strErr));
    CHECK(strErr.contains("重名"));
    std::unique_ptr<ITool> pTool = registry.create("FakeTool");
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "FakeTool");
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx; ctx.strNode = "假"; ctx.pRun = &rc;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("假.answer")[0].toInt() == 42);
    // 20260902 ZJH 第二次扫同一目录：一个都不再加载，记录数不变
    CHECK(host.loadAll(testPluginDir(), registry) == 0);
    CHECK(host.records().size() == recs.size());
}

TEST_CASE("PluginHost: 目录不存在返回 0 且不报错") {
    PluginHost host;
    ToolRegistry registry;
    CHECK(host.loadAll(QStringLiteral("Z:/quartz/no/such/dir"), registry) == 0);
    CHECK(host.records().isEmpty());
}

TEST_CASE("ToolRegistry: create 未知类型返回空") {
    ToolRegistry registry;
    CHECK(registry.create("Nope") == nullptr);
    CHECK(registry.count() == 0);
    QString strErr;
    CHECK_FALSE(registry.registerTool("", [] { return std::unique_ptr<ITool>(); }, &strErr));
}
```

- [ ] **Step 6: 编译、跑全量**

Run: `cmake --preset vs2026`（新增子目录要重新配置）；`cmake --build --preset debug --target quartz_tests`；确认 `build\Debug\testroot\plugins\tools\` 下有 `quartz_tool_fakegood.dll` 与 `quartz_tool_fakebad.dll`；`build\Debug\quartz_tests.exe`（三遍）
Expected: 零警告；`test cases: 66 | 66 passed | 0 failed | 0 skipped`。测试插件加载后会常驻测试进程，这是设计。

- [ ] **Step 7: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b2 Task 3：注册表、插件宿主与测试插件
- **修改文件**: `cmake/QuartzToolPlugin.cmake`, `CMakeLists.txt`, `src/01视觉内核/ToolRegistry.h`, `src/01视觉内核/ToolRegistry.cpp`, `src/01视觉内核/PluginHost.h`, `src/01视觉内核/PluginHost.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/plugins/`（CMakeLists.txt、fakegood/、fakebad/）, `src/tests/CMakeLists.txt`, `src/tests/TestPluginHost.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: ToolRegistry（重名拒绝、锁外构造）；PluginHost（按名排序、SEH 下 LoadLibrary、逐字段指纹校验并写明原因、注册函数异常兜底、常驻绝不卸载、同文件不重复）；quartz_add_tool_plugin CMake 函数；fakegood/fakebad 两个测试插件落 testroot；66 项全绿
- **关联功能**: 插件宿主（设计文档 §5.7）
```

```powershell
git add cmake/QuartzToolPlugin.cmake CMakeLists.txt "src/01视觉内核/ToolRegistry.h" "src/01视觉内核/ToolRegistry.cpp" "src/01视觉内核/PluginHost.h" "src/01视觉内核/PluginHost.cpp" "src/01视觉内核/CMakeLists.txt" src/tests/plugins src/tests/CMakeLists.txt src/tests/TestPluginHost.cpp DEVLOG.md
git commit -m "feat(vision): ToolRegistry 与 PluginHost，指纹校验与测试插件

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 4: 空算子模板插件 `quartz_tool_template.dll`

**Files:**
- Create: `src/06检测工具/CMakeLists.txt`、`src/06检测工具/00模板/CMakeLists.txt`、`TemplateParams.h`、`TemplateParams.cpp`、`TemplateTool.h`、`TemplateTool.cpp`、`Plugin.cpp`
- Modify: `CMakeLists.txt`（`add_subdirectory(src/06检测工具)`，放在 `src/01视觉内核` 之后、`src/tests` 之前）、`src/tests/plugins/CMakeLists.txt`（`add_dependencies(quartz_tests quartz_tool_template)`）、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestTemplatePlugin.cpp`

**Interfaces:**
- Consumes: Task 2 契约；Task 3 的 `quartz_add_tool_plugin`、`PluginHost`、`ToolRegistry`；foundation 的 `Clock.h::nowUs()`。
- Produces: 算子类型名 `Template`（显示名「模板算子」，分类「输出」），参数 `delayMs`（Int，Expert，0..1000，缺省 0）与 `simulateFail`（Bool，Expert，缺省 false），输出字段 `elapsedUs`（LongLong）与 `width`（LongLong，有帧时写）；DLL 落 `build/<配置>/plugins/tools/quartz_tool_template.dll`。S1 的五个算子照这三对文件的分工写。

- [ ] **Step 1: 参数与算子**

`src/06检测工具/00模板/TemplateParams.h`：

```cpp
#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QVector>

namespace quartz::tools {

// 20260902 ZJH 参数声明与「ParamSet 到成员」的映射单独一对文件（06检测工具 README 的分工）：算法文件里不出现字符串键
class TemplateParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    int  delayMs() const { return m_nDelayMs; }
    bool simulateFail() const { return m_bSimulateFail; }
private:
    int  m_nDelayMs = 0;
    bool m_bSimulateFail = false;
};

}
```

`TemplateParams.cpp`：

```cpp
#include "TemplateParams.h"

namespace quartz::tools {

const QVector<abi::ParamSpec>& TemplateParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        abi::ParamSpec delay;
        delay.strKey = QStringLiteral("delayMs");
        delay.strLabel = QStringLiteral("模拟耗时");
        delay.tier = abi::ParamTier::Expert;
        delay.strGroup = QStringLiteral("调试");
        delay.type = abi::ParamType::Int;
        delay.varDefault = 0;
        delay.varMin = 0;
        delay.varMax = 1000;
        delay.strSuffix = QStringLiteral("ms");
        delay.strTip = QStringLiteral("运行时睡这么久，用来验证工位耗时统计");
        abi::ParamSpec fail;
        fail.strKey = QStringLiteral("simulateFail");
        fail.strLabel = QStringLiteral("模拟失败");
        fail.tier = abi::ParamTier::Expert;
        fail.strGroup = QStringLiteral("调试");
        fail.type = abi::ParamType::Bool;
        fail.varDefault = false;
        return QVector<abi::ParamSpec>{delay, fail};
    }();
    return s_vecSpecs;
}

bool TemplateParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet checked = params;   // 20260902 ZJH 校验会钳制与填缺省，在副本上做
    if (!abi::ParamSet::validate(specs(), checked, pErr, pCorrections)) return false;
    m_nDelayMs = checked.value(QStringLiteral("delayMs")).toInt();
    m_bSimulateFail = checked.value(QStringLiteral("simulateFail")).toBool();
    return true;
}

void TemplateParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("delayMs"), m_nDelayMs);
    o.insert(QStringLiteral("simulateFail"), m_bSimulateFail);
}

void TemplateParams::fromJson(const QJsonObject& o) {
    m_nDelayMs = o.value(QStringLiteral("delayMs")).toInt(0);
    m_bSimulateFail = o.value(QStringLiteral("simulateFail")).toBool(false);
}

}
```

`TemplateTool.h`：

```cpp
#pragma once
#include "ITool.h"
#include "TemplateParams.h"

namespace quartz::tools {

// 20260902 ZJH 空算子模板：不做任何视觉处理，只演示算子的全部义务——静态参数、自描述输出、
// HALCON 调用包 try/catch、绝不抛异常、load(save()) 恒等。S1 的算子复制这三对文件改名即可
class TemplateTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Template"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("模板算子"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return TemplateParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    TemplateParams m_params;
};

}
```

`TemplateTool.cpp`：

```cpp
#include "TemplateTool.h"
#include "Clock.h"
#include <QMetaType>
#include <QThread>
#include <HalconCpp.h>

namespace quartz::tools {

QVector<abi::FieldDesc> TemplateTool::outputFields() const {
    abi::FieldDesc elapsed;
    elapsed.strName = QStringLiteral("elapsedUs");
    elapsed.strDisplay = QStringLiteral("耗时");
    elapsed.nType = QMetaType::LongLong;
    elapsed.strUnit = QStringLiteral("us");
    abi::FieldDesc width;
    width.strName = QStringLiteral("width");
    width.strDisplay = QStringLiteral("图宽");
    width.nType = QMetaType::LongLong;
    width.strUnit = QStringLiteral("px");
    return {elapsed, width};
}

bool TemplateTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    return m_params.fromSet(params, pErr);
}

abi::ToolStatus TemplateTool::run(abi::ToolContext& ctx) {
    const qint64 nStart = foundation::nowUs();
    // 20260902 ZJH 模拟耗时分片睡：停止请求来了立刻退出，不让工位线程等满整段
    for (int nLeft = m_params.delayMs(); nLeft > 0; nLeft -= 10) {
        if (ctx.stopRequested()) { ctx.strError = QStringLiteral("stop requested"); return abi::ToolStatus::Failed; }
        QThread::msleep(static_cast<unsigned long>(nLeft < 10 ? nLeft : 10));
    }
    if (m_params.simulateFail()) { ctx.strError = QStringLiteral("simulateFail"); return abi::ToolStatus::Failed; }
    // 20260902 ZJH 所有 HALCON 调用包在 try/catch 里转状态码（spec §2 原则 7）：有帧就报图宽，没帧不算错
    if (const abi::Frame* pFrame = ctx.frame()) {
        try {
            const qlonglong nWidth = static_cast<qlonglong>(pFrame->hoImage.Width());
            ctx.table().setScalar(ctx.strNode, QStringLiteral("width"), {nWidth});
        } catch (HalconCpp::HException& e) {
            ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
            return abi::ToolStatus::Failed;
        }
    }
    ctx.table().setScalar(ctx.strNode, QStringLiteral("elapsedUs"), {static_cast<qlonglong>(foundation::nowUs() - nStart)});
    return abi::ToolStatus::Ok;
}

}
```

`Plugin.cpp`：

```cpp
// 20260902 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "IToolRegistry.h"
#include "TemplateTool.h"
#include "ToolPluginAbi.h"

namespace {
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint("template", "0.1");
}

extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    QString strErr;
    registry.registerTool(quartz::tools::TemplateTool::staticTypeName(),
                          [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::TemplateTool); }, &strErr);
}
```

- [ ] **Step 2: CMake**

`src/06检测工具/CMakeLists.txt`：

```cmake
# 20260902 ZJH 每个子目录一个 SHARED target（spec §12）；S1 起在这里逐个 add_subdirectory
add_subdirectory(00模板)
```

`src/06检测工具/00模板/CMakeLists.txt`：

```cmake
quartz_add_tool_plugin(quartz_tool_template
    SOURCES TemplateParams.h TemplateParams.cpp TemplateTool.h TemplateTool.cpp Plugin.cpp)
```

顶层 `CMakeLists.txt`：`add_subdirectory(src/01视觉内核)` 之后加 `add_subdirectory(src/06检测工具)`。`src/tests/plugins/CMakeLists.txt` 末尾加 `add_dependencies(quartz_tests quartz_tool_template)`。`src/tests/CMakeLists.txt` 源文件列表加 `TestTemplatePlugin.cpp`。

- [ ] **Step 3: 测试**

`src/tests/TestTemplatePlugin.cpp`：

```cpp
// 20260902 ZJH 真插件走真目录（exe 旁的 plugins/tools，就是 Paths::pluginsTools() 的缺省根）
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <HalconCpp.h>

using namespace quartz::vision;
using namespace quartz::abi;

static std::unique_ptr<ITool> loadTemplateTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Template"));
}

TEST_CASE("模板插件: 从 plugins/tools 加载并创建 Template 算子") {
    PluginHost host;
    ToolRegistry registry;
    REQUIRE(host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry) >= 1);
    const auto recs = host.records();
    auto it = std::find_if(recs.begin(), recs.end(), [](const PluginRecord& r) { return r.strFile == "quartz_tool_template.dll"; });
    REQUIRE(it != recs.end());
    CHECK(it->bLoaded);
    CHECK(it->strName == "template");
    std::unique_ptr<ITool> pTool = registry.create("Template");
    REQUIRE(pTool);
    CHECK(pTool->displayName() == "模板算子");
    CHECK(pTool->category() == "输出");
    CHECK(pTool->paramSpecs().size() == 2);
    CHECK(pTool->paramSpecs()[0].tier == ParamTier::Expert);   // 20260902 ZJH 层级必填：没有分层的参数界面画不出来
    CHECK(pTool->outputFields().size() == 2);
}

TEST_CASE("模板插件: run 写出 elapsedUs 与 width 且状态 Ok；simulateFail 转 Failed") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTemplateTool(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("delayMs", 5);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx; ctx.strNode = "模板"; ctx.pRun = &rc;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("模板.elapsedUs")[0].toLongLong() >= 5000);
    CHECK(table.scalar("模板.width")[0].toLongLong() == 64);
    ps.set("simulateFail", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Failed);
    CHECK(ctx.strError == "simulateFail");
}

TEST_CASE("模板插件: load(save()) 恒等与参数校验回显") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTemplateTool(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("delayMs", 5000);                                  // 越上界，应钳到 1000
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value("delayMs").toInt() == 1000);
    std::unique_ptr<ITool> pOther = registry.create("Template");
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}
```

- [ ] **Step 4: 编译、跑全量**

Run: `cmake --preset vs2026`；`cmake --build --preset debug --target quartz_tests`；确认 `build\Debug\plugins\tools\quartz_tool_template.dll` 存在；`build\Debug\quartz_tests.exe`（三遍）
Expected: 零警告；`test cases: 69 | 69 passed | 0 failed | 0 skipped`。

- [ ] **Step 5: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b2 Task 4：空算子模板插件
- **修改文件**: `src/06检测工具/CMakeLists.txt`, `src/06检测工具/00模板/`（CMakeLists.txt TemplateParams.h/.cpp TemplateTool.h/.cpp Plugin.cpp）, `CMakeLists.txt`, `src/tests/plugins/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestTemplatePlugin.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 第一个真插件 quartz_tool_template.dll：参数声明与映射、算子（分片睡眠可中断、HALCON 调用 try/catch、自描述输出）、两个导出函数；经真目录 plugins/tools 加载并跑通；69 项全绿
- **关联功能**: 检测工具插件（设计文档 §5.7、§12）
```

```powershell
git add "src/06检测工具/CMakeLists.txt" "src/06检测工具/00模板" CMakeLists.txt src/tests/plugins/CMakeLists.txt src/tests/CMakeLists.txt src/tests/TestTemplatePlugin.cpp DEVLOG.md
git commit -m "feat(tools): 空算子模板插件 quartz_tool_template

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 5: HalconEngine、ICamera、FrameQueue、FrameBuilder、SimCamera

**Files:**
- Create: `src/02引擎/HalconEngine.h`、`HalconEngine.cpp`
- Create: `src/03相机/ICamera.h`、`FrameQueue.h`、`FrameBuilder.h`、`FrameBuilder.cpp`、`SimCamera.h`、`SimCamera.cpp`
- Modify: `src/01视觉内核/CMakeLists.txt`（把 02引擎 与 03相机 的源文件与 include 目录并进 `quartz_vision`）、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestSimCamera.cpp`

**Interfaces:**
- Consumes: foundation 的 `ByteBlockPool ByteBlock BlockPoolStats BoundedQueue DropPolicy QueueStats WorkerHost WorkerBase nowUs QZ_LOG*`；Task 2 的 `Frame FramePtr TriggerSource`。
- Produces（`namespace quartz::vision`）：`class HalconEngine { static bool init(QString*); static bool isInitialized(); static QString versionString(); static bool setThreadNum(int, QString*); }`；`struct CameraInfo`、`struct RawFrame`、`class ICamera`（spec §7.1 原文）；`using FrameQueue = foundation::BoundedQueue<abi::FramePtr>`、`kDefaultFrameQueueCapacity = 4`、`kDefaultFrameMaxAgeMs = 500`、`std::unique_ptr<FrameQueue> makeFrameQueue(int, qint64)`；`class BlockPoolRegistry { static add remove release }`；`abi::FramePtr buildFrame(const RawFrame&, const QString& strCamera, abi::TriggerSource, QString* pErr)`；`struct SimCameraConfig { strName nWidth nHeight dFps nPoolBlocks }`；`class SimCamera : public ICamera { … poolStats() framesProduced() }`。

- [ ] **Step 1: HalconEngine**

`src/02引擎/HalconEngine.h`：

```cpp
#pragma once
#include <QString>
#include <HalconCpp.h>

// 20260902 ZJH HC_LARGE_IMAGES 的 ODR 哨兵（spec §6.1、§17）：哪个 target 少了这个宏，Hlong 就是 4 字节，这里编不过
static_assert(sizeof(Hlong) == 8, "HC_LARGE_IMAGES 没生效：Hlong 必须是 8 字节，检查顶层 CMake 的 add_compile_definitions");

namespace quartz::vision {

// 20260902 ZJH 进程内一次初始化：跑一个最小算子做授权与运行时自检（启动自检，spec §10），版本串来自编译期宏，
// 每条工位线程起始时按并行预算设置线程数（spec §9）
class HalconEngine {
public:
    static bool    init(QString* pErr);              // 幂等；自检失败返回 false 并给 HALCON 的错误文本
    static bool    isInitialized();
    static QString versionString();                  // "26.5"
    static bool    setThreadNum(int nThreads, QString* pErr);   // 当前线程的自动并行线程数（tsp_thread_num）
};

}
```

`src/02引擎/HalconEngine.cpp`：

```cpp
#include "HalconEngine.h"
#include "Logger.h"
#include <HVersNum.h>
#include <atomic>

namespace quartz::vision {
namespace {
std::atomic<bool> g_bInitialized{false};
}

bool HalconEngine::init(QString* pErr) {
    if (g_bInitialized.load()) return true;
    try {
        // 20260902 ZJH 最小算子：没授权、运行时 DLL 版本不对、XL 与非 XL 混装都会在这里抛 HException，比跑到工位里才炸强
        HalconCpp::HImage hoProbe;
        hoProbe.GenImageConst("byte", 8, 8);
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QStringLiteral("HALCON self-check failed (%1): %2").arg(e.ErrorCode()).arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
    g_bInitialized.store(true);
    QZ_LOGI("HalconEngine", QStringLiteral("HALCON %1 ready").arg(versionString()));
    return true;
}

bool HalconEngine::isInitialized() { return g_bInitialized.load(); }

QString HalconEngine::versionString() {
    return QStringLiteral("%1.%2").arg(static_cast<int>(HLIB_MAJOR_NUM)).arg(static_cast<int>(HLIB_MINOR_NUM));
}

bool HalconEngine::setThreadNum(int nThreads, QString* pErr) {
    try {
        // 20260902 ZJH tsp_thread_num 是线程专属的设置，thread_num 是全局的；预算按工位线程分配，所以用前者
        HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("tsp_thread_num"), HalconCpp::HTuple(static_cast<Hlong>(nThreads < 1 ? 1 : nThreads)));
        return true;
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;
    }
}

}
```

- [ ] **Step 2: ICamera 与 FrameQueue**

`src/03相机/ICamera.h`（spec §7.1 原文加 `CameraInfo`）：

```cpp
#pragma once
#include "ByteBlockPool.h"
#include <QString>
#include <QVariant>
#include <QVector>
#include <functional>

namespace quartz::vision {

struct CameraInfo { QString strSerial; QString strModel; QString strBrand; };

// 20260902 ZJH SDK 回调线程交出的原始帧（spec §7.1）：像素已拷入池块，HImage 释放时归池
struct RawFrame {
    foundation::ByteBlock* pBlock = nullptr;
    int     nWidth = 0, nHeight = 0, nChannels = 1;
    quint64 nFrameId = 0;
    qint64  nTsUs = 0;
};

class ICamera {
public:
    using FrameHandler = std::function<void(const RawFrame&)>;   // 回调线程调用
    virtual ~ICamera() = default;
    virtual QString brand() const = 0;
    virtual QVector<CameraInfo> enumerate() = 0;
    virtual bool open(const QString& strSerial, QString* pErr) = 0;
    virtual void close() = 0;
    virtual bool setFeature(const QString& strName, const QVariant& v, QString* pErr) = 0;   // ExposureTime / Gain / TriggerMode / TriggerSource
    virtual bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) = 0;
    virtual bool startGrab(FrameHandler handler, QString* pErr) = 0;
    virtual void stopGrab() = 0;
    virtual bool softTrigger() = 0;
};

}
```

`src/03相机/FrameQueue.h`：

```cpp
#pragma once
#include "BoundedQueue.h"
#include "Clock.h"
#include "Frame.h"
#include <memory>

namespace quartz::vision {

// ======================= 用户决策（设计文档 §16 第 2 条） =======================
// 20260902 ZJH 帧队列默认容量与帧龄上限。下面两个数是占位值，请用户在此写 5 到 10 行说明为何取这两个数：
// 容量太小连续触发会丢帧，太大则一帧从采到判的延迟变长；帧龄上限决定「拍完多久还算新鲜」，
// 超过就直接清掉不再检。方案文件里每个工位可覆盖（spec §5.6 的 queue 段）。
inline constexpr int    kDefaultFrameQueueCapacity = 4;
inline constexpr qint64 kDefaultFrameMaxAgeMs      = 500;
// ==============================================================================

// 20260902 ZJH 每工位一条有界帧队列（spec §2 原则 2）：满了丢最旧，帧有年龄上限，六个数在界面可见
using FrameQueue = foundation::BoundedQueue<abi::FramePtr>;

inline std::unique_ptr<FrameQueue> makeFrameQueue(int nCapacity = kDefaultFrameQueueCapacity, qint64 nMaxAgeMs = kDefaultFrameMaxAgeMs) {
    return std::make_unique<FrameQueue>(nCapacity, foundation::DropPolicy::DropOldest, nMaxAgeMs * 1000,
                                        [](const abi::FramePtr& p) { return foundation::nowUs() - p->nTsUs; });
}

}
```

- [ ] **Step 3: FrameBuilder（池块变 HImage，释放回调归池）**

`src/03相机/FrameBuilder.h`：

```cpp
#pragma once
#include "Frame.h"
#include "ICamera.h"
#include <QString>

namespace quartz::vision {

// 20260902 ZJH HALCON 的 ClearProc 只拿到像素指针，靠登记表反查是哪个池再归还。池必须比它产出的所有帧活得久：
// 池先析构则块内存已释放，之后再有帧释放只是找不到池（安全），但仍持有帧的人读到的是野内存
class BlockPoolRegistry {
public:
    static void add(foundation::ByteBlockPool* pPool);
    static void remove(foundation::ByteBlockPool* pPool);
    static bool release(void* pData);   // 找到拥有它的池并归还；找不到返回 false
};

// 20260902 ZJH RawFrame → Frame：GenImage1Extern 引用池块，不拷贝；失败时自己把块归还并返回空
abi::FramePtr buildFrame(const RawFrame& raw, const QString& strCamera, abi::TriggerSource source, QString* pErr);

}
```

`src/03相机/FrameBuilder.cpp`：

```cpp
#include "FrameBuilder.h"
#include <QMutex>
#include <vector>

namespace quartz::vision {
namespace {

QMutex& registryMutex() { static QMutex* s_pMutex = new QMutex; return *s_pMutex; }
std::vector<foundation::ByteBlockPool*>& registryPools() { static auto* s_pPools = new std::vector<foundation::ByteBlockPool*>; return *s_pPools; }

// 20260902 ZJH HALCON 在图像最后一个引用消失时调它，可能在任何线程；只做归还，不碰 Qt 对象
void clearProc(void* pData) { BlockPoolRegistry::release(pData); }

}

void BlockPoolRegistry::add(foundation::ByteBlockPool* pPool) {
    QMutexLocker locker(&registryMutex());
    registryPools().push_back(pPool);
}

void BlockPoolRegistry::remove(foundation::ByteBlockPool* pPool) {
    QMutexLocker locker(&registryMutex());
    auto& pools = registryPools();
    pools.erase(std::remove(pools.begin(), pools.end(), pPool), pools.end());
}

bool BlockPoolRegistry::release(void* pData) {
    QMutexLocker locker(&registryMutex());
    for (foundation::ByteBlockPool* pPool : registryPools()) {
        if (pPool->owns(pData)) return pPool->release(pPool->fromData(pData));
    }
    return false;
}

abi::FramePtr buildFrame(const RawFrame& raw, const QString& strCamera, abi::TriggerSource source, QString* pErr) {
    if (!raw.pBlock || raw.nWidth <= 0 || raw.nHeight <= 0) {
        if (pErr) *pErr = QStringLiteral("bad raw frame");
        if (raw.pBlock) BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    if (raw.nChannels != 1) {   // 20260902 ZJH S0 只做 8 位单通道；彩色相机 S2 再加 GenImage3Extern
        if (pErr) *pErr = QStringLiteral("unsupported channels: %1").arg(raw.nChannels);
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    auto pFrame = std::make_shared<abi::Frame>();
    try {
        pFrame->hoImage.GenImage1Extern("byte", static_cast<Hlong>(raw.nWidth), static_cast<Hlong>(raw.nHeight),
                                        raw.pBlock->pData, reinterpret_cast<void*>(&clearProc));
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    pFrame->nFrameId  = raw.nFrameId;
    pFrame->nTsUs     = raw.nTsUs;
    pFrame->strCamera = strCamera;
    pFrame->source    = source;
    return pFrame;
}

}
```

- [ ] **Step 4: SimCamera**

`src/03相机/SimCamera.h`：

```cpp
#pragma once
#include "ICamera.h"
#include "WorkerHost.h"
#include <QMutex>
#include <QVariantMap>
#include <atomic>
#include <memory>

namespace quartz::vision {

struct SimCameraConfig {
    QString strName = QStringLiteral("Sim1");
    int     nWidth = 640;
    int     nHeight = 480;
    double  dFps = 30.0;
    int     nPoolBlocks = 8;   // 20260902 ZJH 采集队列容量 + 工位队列容量 + 2（spec §4.3）
};

// 20260902 ZJH 内建模拟相机（spec §5.7 的内建例外）：一条 WorkerHost 工作线程按帧率产帧，图案是行渐变加一条移动竖条，
// 帧号写进图里便于肉眼核对顺序。TriggerMode=On 时只在 softTrigger 产帧。相机对象必须比它产出的所有帧活得久
class SimCamera : public ICamera {
public:
    explicit SimCamera(const SimCameraConfig& cfg);
    ~SimCamera() override;
    QString brand() const override { return QStringLiteral("Sim"); }
    QVector<CameraInfo> enumerate() override;
    bool open(const QString& strSerial, QString* pErr) override;
    void close() override;
    bool setFeature(const QString& strName, const QVariant& v, QString* pErr) override;   // TriggerMode(Off/On) Fps ExposureTime
    bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) override;
    bool startGrab(FrameHandler handler, QString* pErr) override;
    void stopGrab() override;
    bool softTrigger() override;
    foundation::BlockPoolStats poolStats() const { return m_pool.stats(); }
    quint64 framesProduced() const { return m_nFrameId.load(); }
private:
    class SimWorker;
    friend class SimWorker;
    void produce();   // 20260902 ZJH 只在工作线程调用：取块、填图案、回调；池空只计数不等
    SimCameraConfig                        m_cfg;
    foundation::ByteBlockPool              m_pool;
    std::unique_ptr<foundation::WorkerHost> m_pHost;
    FrameHandler                           m_handler;
    mutable QMutex                         m_mutex;           // 20260903 ZJH 护 m_handler、m_mapFeatures 与 m_cfg.dFps（其余 m_cfg 字段 open 之后只读）
    QVariantMap                            m_mapFeatures;
    std::atomic<bool>                      m_bOpen{false};
    std::atomic<bool>                      m_bGrabbing{false};
    std::atomic<bool>                      m_bTriggerMode{false};
    std::atomic<quint64>                   m_nFrameId{0};
};

}
```

`src/03相机/SimCamera.cpp`：

```cpp
#include "SimCamera.h"
#include "Clock.h"
#include "FrameBuilder.h"
#include "Logger.h"
#include <QTimer>
#include <cstring>

namespace quartz::vision {

// 20260902 ZJH 工作线程对象：QTimer 必须在 onStarted 里建（spec §4.4），它才归工作线程
class SimCamera::SimWorker : public foundation::WorkerBase {
public:
    SimWorker(SimCamera* pOwner, const QString& strName, int nIntervalMs)
        : WorkerBase(strName), m_pOwner(pOwner), m_nIntervalMs(nIntervalMs) {}
    void onStarted() override {
        m_pTimer = new QTimer(this);
        m_pTimer->setTimerType(Qt::PreciseTimer);
        connect(m_pTimer, &QTimer::timeout, this, [this] {
            beat();
            if (!m_pOwner->m_bTriggerMode.load()) m_pOwner->produce();   // 20260902 ZJH 触发模式下定时器只喂狗不产帧
        });
        m_pTimer->start(m_nIntervalMs);
    }
    void onStopping() override { if (m_pTimer) m_pTimer->stop(); }
private:
    SimCamera* m_pOwner;
    int        m_nIntervalMs;
    QTimer*    m_pTimer = nullptr;
};

SimCamera::SimCamera(const SimCameraConfig& cfg) : m_cfg(cfg) {
    BlockPoolRegistry::add(&m_pool);
}

SimCamera::~SimCamera() {
    stopGrab();
    BlockPoolRegistry::remove(&m_pool);
}

QVector<CameraInfo> SimCamera::enumerate() {
    return {CameraInfo{m_cfg.strName, QStringLiteral("SimCamera"), brand()}};
}

bool SimCamera::open(const QString& strSerial, QString* pErr) {
    if (strSerial != m_cfg.strName) { if (pErr) *pErr = QStringLiteral("no such camera: %1").arg(strSerial); return false; }
    if (m_bOpen.load()) return true;
    // 20260902 ZJH 池只能 init 一次；关了再开复用同一个池
    if (m_pool.stats().nTotal == 0 && !m_pool.init(static_cast<size_t>(m_cfg.nWidth) * static_cast<size_t>(m_cfg.nHeight), m_cfg.nPoolBlocks, pErr)) return false;
    m_bOpen.store(true);
    return true;
}

void SimCamera::close() { stopGrab(); m_bOpen.store(false); }

bool SimCamera::setFeature(const QString& strName, const QVariant& v, QString* pErr) {
    QMutexLocker locker(&m_mutex);   // 20260903 ZJH 一把锁盖住整个函数：dFps 是普通 double，写它与 getFeature/startGrab 读它必须互斥，不能只护住 map（执行期 Ruling 9）
    if (strName == QStringLiteral("TriggerMode")) {
        const QString s = v.toString();
        if (s != QStringLiteral("On") && s != QStringLiteral("Off")) { if (pErr) *pErr = QStringLiteral("TriggerMode must be On/Off"); return false; }
        m_bTriggerMode.store(s == QStringLiteral("On"));
        return true;
    }
    if (strName == QStringLiteral("Fps")) {
        if (v.toDouble() <= 0.0) { if (pErr) *pErr = QStringLiteral("Fps must be > 0"); return false; }
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("Fps cannot change while grabbing"); return false; }
        m_cfg.dFps = v.toDouble();
        return true;
    }
    if (strName != QStringLiteral("ExposureTime") && strName != QStringLiteral("Gain")) {
        if (pErr) *pErr = QStringLiteral("unknown feature: %1").arg(strName);
        return false;
    }
    m_mapFeatures.insert(strName, v);   // 20260903 ZJH 模拟相机只记住曝光与增益，不影响图案
    return true;
}

bool SimCamera::getFeature(const QString& strName, QVariant* pOut, QString* pErr) {
    QMutexLocker locker(&m_mutex);
    if (strName == QStringLiteral("TriggerMode")) { if (pOut) *pOut = m_bTriggerMode.load() ? QStringLiteral("On") : QStringLiteral("Off"); return true; }
    if (strName == QStringLiteral("Fps")) { if (pOut) *pOut = m_cfg.dFps; return true; }
    if (!m_mapFeatures.contains(strName)) { if (pErr) *pErr = QStringLiteral("unknown feature: %1").arg(strName); return false; }
    if (pOut) *pOut = m_mapFeatures.value(strName);
    return true;
}

bool SimCamera::startGrab(FrameHandler handler, QString* pErr) {
    if (!m_bOpen.load()) { if (pErr) *pErr = QStringLiteral("camera not open"); return false; }
    if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("already grabbing"); return false; }
    double dFps = 0.0;
    { QMutexLocker locker(&m_mutex); dFps = m_cfg.dFps; m_handler = std::move(handler); }   // 20260903 ZJH 锁内取一次 dFps：setFeature 可能同时在改它
    const int nIntervalMs = static_cast<int>(1000.0 / dFps + 0.5) < 1 ? 1 : static_cast<int>(1000.0 / dFps + 0.5);
    // 20260902 ZJH 宿主一次性：每次 startGrab 新建一个，上一次的已在 stopGrab 里停掉；心跳周期给定时器留两倍余量
    m_pHost = std::make_unique<foundation::WorkerHost>(std::make_unique<SimWorker>(this, m_cfg.strName + QStringLiteral("-grab"), nIntervalMs),
                                                       nIntervalMs * 2 < 20 ? 20 : nIntervalMs * 2);
    if (!m_pHost->start()) { if (pErr) *pErr = QStringLiteral("worker start failed"); m_pHost.reset(); return false; }
    m_bGrabbing.store(true);
    QZ_LOGI("SimCamera", QStringLiteral("%1 grabbing at %2 fps, %3x%4").arg(m_cfg.strName).arg(m_cfg.dFps).arg(m_cfg.nWidth).arg(m_cfg.nHeight));
    return true;
}

void SimCamera::stopGrab() {
    if (!m_bGrabbing.exchange(false)) return;
    if (m_pHost) {
        // 20260902 ZJH 先停线程再清回调：回调可能正在工作线程里跑，清早了它会拿到空的 std::function
        const foundation::StopResult result = m_pHost->stop(2000);
        if (result == foundation::StopResult::Terminated) QZ_LOGF("SimCamera", QStringLiteral("%1 grab thread terminated").arg(m_cfg.strName));
        m_pHost.reset();
    }
    QMutexLocker locker(&m_mutex);
    m_handler = nullptr;
}

bool SimCamera::softTrigger() {
    if (!m_bGrabbing.load() || !m_pHost) return false;
    return m_pHost->invoke([this] { produce(); });
}

void SimCamera::produce() {
    foundation::ByteBlock* pBlock = m_pool.acquire();
    if (!pBlock) return;   // 20260902 ZJH 池空即丢帧，池的 nFailed 就是丢帧数（spec §4.3），绝不等
    const quint64 nId = m_nFrameId.fetch_add(1) + 1;
    const int nW = m_cfg.nWidth, nH = m_cfg.nHeight;
    quint8* pPixels = pBlock->pData;
    // 20260902 ZJH 图案：每行灰度 = 行号 * 255 / 高（行渐变），再画一条随帧号右移的 16 像素白竖条，肉眼能看出顺序
    const int nBarX = static_cast<int>((nId * 8) % static_cast<quint64>(nW));
    for (int y = 0; y < nH; ++y) {
        std::memset(pPixels + static_cast<size_t>(y) * static_cast<size_t>(nW), static_cast<int>(y * 255 / (nH > 1 ? nH - 1 : 1)), static_cast<size_t>(nW));
        for (int x = nBarX; x < nBarX + 16 && x < nW; ++x) pPixels[static_cast<size_t>(y) * static_cast<size_t>(nW) + static_cast<size_t>(x)] = 255;
    }
    RawFrame raw;
    raw.pBlock = pBlock; raw.nWidth = nW; raw.nHeight = nH; raw.nChannels = 1;
    raw.nFrameId = nId; raw.nTsUs = foundation::nowUs();
    FrameHandler handler;
    { QMutexLocker locker(&m_mutex); handler = m_handler; }
    if (handler) handler(raw);
    else m_pool.release(pBlock);   // 20260902 ZJH 没人接就立刻归还，块不能凭空消失
}

}
```

- [ ] **Step 5: CMake**

`src/01视觉内核/CMakeLists.txt` 改为：

```cmake
# 20260902 ZJH 主程序自己用的内核（spec §3、§12）：01 其余、02引擎、03相机 都在这一个静态库里；算子看不见它
set(QZ_ENGINE_DIR "${CMAKE_SOURCE_DIR}/src/02引擎")
set(QZ_CAMERA_DIR "${CMAKE_SOURCE_DIR}/src/03相机")
add_library(quartz_vision STATIC
    ToolRegistry.h
    ToolRegistry.cpp
    PluginHost.h
    PluginHost.cpp
    ${QZ_ENGINE_DIR}/HalconEngine.h
    ${QZ_ENGINE_DIR}/HalconEngine.cpp
    ${QZ_CAMERA_DIR}/ICamera.h
    ${QZ_CAMERA_DIR}/FrameQueue.h
    ${QZ_CAMERA_DIR}/FrameBuilder.h
    ${QZ_CAMERA_DIR}/FrameBuilder.cpp
    ${QZ_CAMERA_DIR}/SimCamera.h
    ${QZ_CAMERA_DIR}/SimCamera.cpp
)
target_include_directories(quartz_vision PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${QZ_ENGINE_DIR} ${QZ_CAMERA_DIR})
target_link_libraries(quartz_vision PUBLIC quartz_abi Qt6::Core)
```

`src/tests/CMakeLists.txt` 源文件列表加 `TestSimCamera.cpp`。

- [ ] **Step 6: 测试**

`src/tests/TestSimCamera.cpp`：

```cpp
// 20260902 ZJH 模拟相机走真线程、真池、真 HImage：帧率、归池、池空丢帧、队列丢最旧与帧龄、HALCON 自检
#include <doctest/doctest.h>
#include "FrameBuilder.h"
#include "FrameQueue.h"
#include "HalconEngine.h"
#include "SimCamera.h"
#include <QMutex>
#include <QThread>
#include <atomic>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;

static SimCameraConfig smallCam(const QString& strName, double dFps, int nBlocks) {
    SimCameraConfig cfg;
    cfg.strName = strName; cfg.nWidth = 64; cfg.nHeight = 48; cfg.dFps = dFps; cfg.nPoolBlocks = nBlocks;
    return cfg;
}

TEST_CASE("SimCamera: 枚举、打开、连续取流按帧率产帧") {
    SimCamera cam(smallCam("SimA", 100.0, 8));
    REQUIRE(cam.enumerate().size() == 1);
    CHECK(cam.enumerate()[0].strSerial == "SimA");
    QString strErr;
    CHECK_FALSE(cam.open("Nope", &strErr));
    REQUIRE(cam.open("SimA", &strErr));
    std::atomic<int> nCount{0};
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        ++nCount;
        BlockPoolRegistry::release(raw.pBlock->pData);   // 20260902 ZJH 不构帧，直接归还
    }, &strErr));
    CHECK_FALSE(cam.startGrab([](const RawFrame&) {}, &strErr));   // 已在取流
    QThread::msleep(300);
    cam.stopGrab();
    const int nAtStop = nCount.load();
    CHECK(nAtStop >= 15);                                 // 100 fps × 0.3 s，给调度留一半余量
    CHECK(nAtStop <= 45);
    CHECK(cam.framesProduced() == static_cast<quint64>(nAtStop));
    QThread::msleep(50);
    CHECK(nCount.load() == nAtStop);                      // 停了就不再回调
    CHECK(cam.poolStats().nUsed == 0);
}

TEST_CASE("SimCamera: 帧经 FrameBuilder 变 HImage，释放后块归池") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCamera cam(smallCam("SimB", 100.0, 8));
    QString strErr;
    REQUIRE(cam.open("SimB", &strErr));
    QMutex mutex;
    std::vector<FramePtr> vecFrames;
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        QString strBuildErr;
        FramePtr p = buildFrame(raw, "SimB", TriggerSource::Continuous, &strBuildErr);
        QMutexLocker locker(&mutex);
        if (p && vecFrames.size() < 3) vecFrames.push_back(p);   // 20260902 ZJH 只留 3 帧，其余的 FramePtr 随即销毁→块归池
    }, &strErr));
    QThread::msleep(200);
    cam.stopGrab();
    REQUIRE(vecFrames.size() == 3);
    CHECK(vecFrames[0]->hoImage.Width() == 64);
    CHECK(vecFrames[0]->hoImage.Height() == 48);
    CHECK(vecFrames[0]->strCamera == "SimB");
    CHECK(vecFrames[1]->nFrameId == vecFrames[0]->nFrameId + 1);
    CHECK(vecFrames[0]->hoImage.GetGrayval(47, 0).L() >= 240);   // 最后一行接近白
    CHECK(cam.poolStats().nUsed == 3);                          // 只有留下的 3 帧占块
    vecFrames.clear();
    CHECK(cam.poolStats().nUsed == 0);                          // 释放帧即归池（clearProc）
}

TEST_CASE("SimCamera: 池空时计丢帧不阻塞") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCamera cam(smallCam("SimC", 100.0, 2));
    QString strErr;
    REQUIRE(cam.open("SimC", &strErr));
    QMutex mutex;
    std::vector<FramePtr> vecHeld;
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        FramePtr p = buildFrame(raw, "SimC", TriggerSource::Continuous, nullptr);
        QMutexLocker locker(&mutex);
        if (p) vecHeld.push_back(p);                               // 20260902 ZJH 全都扣住不放：两块用完后产帧必须失败而不是等
    }, &strErr));
    QThread::msleep(200);
    cam.stopGrab();
    CHECK(vecHeld.size() == 2);
    CHECK(cam.poolStats().nFailed >= 10);
    CHECK(cam.framesProduced() == 2);                            // 借不到块不算产出
    vecHeld.clear();
    CHECK(cam.poolStats().nUsed == 0);
}

TEST_CASE("FrameQueue: 消费慢时 DropOldest 且帧龄过期可见") {
    REQUIRE(HalconEngine::init(nullptr));
    auto pQueue = makeFrameQueue(4, 500);
    for (quint64 i = 1; i <= 10; ++i) {
        auto p = std::make_shared<Frame>();
        p->nFrameId = i; p->nTsUs = quartz::foundation::nowUs();
        p->hoImage.GenImageConst("byte", 8, 8);
        pQueue->push(p);
    }
    quartz::foundation::QueueStats st = pQueue->stats();
    CHECK(st.nPushed == 10);
    CHECK(st.nDropped == 6);
    CHECK(st.nPeak == 4);
    CHECK(pQueue->size() == 4);
    FramePtr pOut;
    REQUIRE(pQueue->pop(pOut, 10));
    CHECK(pOut->nFrameId == 7);                                  // 1..6 被丢，7 最旧
    pQueue->clear();
    auto pStale = std::make_shared<Frame>();
    pStale->nFrameId = 100; pStale->nTsUs = quartz::foundation::nowUs() - 600 * 1000;   // 600 ms 前
    auto pFresh = std::make_shared<Frame>();
    pFresh->nFrameId = 101; pFresh->nTsUs = quartz::foundation::nowUs();
    pQueue->push(pStale);
    pQueue->push(pFresh);
    REQUIRE(pQueue->pop(pOut, 10));
    CHECK(pOut->nFrameId == 101);                                // 过期的被清掉
    CHECK(pQueue->stats().nExpired >= 1);
}

TEST_CASE("HalconEngine: 初始化一次、版本串与 Hlong 8 字节") {
    QString strErr;
    REQUIRE(HalconEngine::init(&strErr));
    CHECK(strErr.isEmpty());
    CHECK(HalconEngine::init(&strErr));                          // 幂等
    CHECK(HalconEngine::isInitialized());
    CHECK(HalconEngine::versionString() == "26.5");
    CHECK(sizeof(Hlong) == 8);
    CHECK(HalconEngine::setThreadNum(2, &strErr));
}
```

- [ ] **Step 7: 编译、跑全量**

Run: `cmake --build --preset debug --target quartz_tests`；`build\Debug\quartz_tests.exe -tc="*SimCamera*,*FrameQueue*,*HalconEngine*"` 三遍；全量三遍
Expected: 零警告；过滤 5/5；`test cases: 74 | 74 passed | 0 failed | 0 skipped`。帧率断言若在本机偏出 [15, 45]，把观察值写进报告，不改阈值。

- [ ] **Step 8: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b2 Task 5：HalconEngine、相机接口、帧队列、模拟相机
- **修改文件**: `src/02引擎/HalconEngine.h`, `src/02引擎/HalconEngine.cpp`, `src/03相机/ICamera.h`, `src/03相机/FrameQueue.h`, `src/03相机/FrameBuilder.h`, `src/03相机/FrameBuilder.cpp`, `src/03相机/SimCamera.h`, `src/03相机/SimCamera.cpp`, `src/01视觉内核/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestSimCamera.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: HALCON 进程内一次自检与版本串、Hlong 哨兵；ICamera 与 RawFrame；帧队列默认容量与帧龄（§16 第 2 条落点）；池块经 GenImage1Extern 变 HImage、释放回调归池；SimCamera 工作线程按帧率产帧、触发模式、池空计丢帧；74 项全绿
- **关联功能**: 引擎与相机（设计文档 §6.1、§7.1、§2 原则 2）
```

```powershell
git add "src/02引擎/HalconEngine.h" "src/02引擎/HalconEngine.cpp" "src/03相机/ICamera.h" "src/03相机/FrameQueue.h" "src/03相机/FrameBuilder.h" "src/03相机/FrameBuilder.cpp" "src/03相机/SimCamera.h" "src/03相机/SimCamera.cpp" "src/01视觉内核/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestSimCamera.cpp DEVLOG.md
git commit -m "feat(vision): HalconEngine、ICamera、FrameQueue、FrameBuilder 与 SimCamera

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 6: `quartz.exe` 与无头模式

**Files:**
- Create: `src/10应用/CMakeLists.txt`、`main.cpp`、`CommandLine.h`、`CommandLine.cpp`、`HeadlessRunner.h`、`HeadlessRunner.cpp`
- Modify: `CMakeLists.txt`（`add_subdirectory(src/10应用)`，放在 `src/06检测工具` 之后、`src/tests` 之前）、`src/tests/CMakeLists.txt`（源文件加 `TestHeadless.cpp`；`add_dependencies(quartz_tests quartz)`）
- Test: `src/tests/TestHeadless.cpp`

**Interfaces:**
- Consumes: foundation 的 `Paths CrashGuard Logger LoggerConfig Watchdog shutdownFoundation nowUs`；Task 3 `PluginHost ToolRegistry`；Task 5 `HalconEngine SimCamera SimCameraConfig makeFrameQueue buildFrame BlockPoolRegistry kDefaultFrameQueueCapacity`。写代码前 Read `Logger.h` 确认 `LoggerConfig` 的字段名（目录字段、基名、上限）。
- Produces（`namespace quartz::app`）：`struct CommandLineOptions { bHeadless nFrames dFps nWidth nHeight strRoot bValid strError }`、`CommandLineOptions parseCommandLine(const QStringList& args)`；`struct HeadlessOptions { nFrames dFps nWidth nHeight strRoot }`、`class HeadlessRunner { static int run(const HeadlessOptions&, QTextStream& out); }`，退出码：0 成功、1 参数错、2 HALCON 自检失败、3 等帧超时、4 相机失败；可执行 `build/<配置>/quartz.exe`（控制台子系统；S1 再切 WIN32 子系统并 AttachConsole）。

- [ ] **Step 1: 命令行**

`CommandLine.h`：

```cpp
#pragma once
#include <QString>
#include <QStringList>

namespace quartz::app {

// 20260902 ZJH 解析不退出进程：错误写进 strError 由 main 决定怎么打印，测试也能直接调
struct CommandLineOptions {
    bool    bHeadless = false;
    int     nFrames   = 50;
    double  dFps      = 30.0;
    int     nWidth    = 640;
    int     nHeight   = 480;
    QString strRoot;             // 空 = exe 所在目录（Paths 缺省根）
    bool    bValid    = true;
    QString strError;
};

CommandLineOptions parseCommandLine(const QStringList& args);

}
```

`CommandLine.cpp`：

```cpp
#include "CommandLine.h"
#include <QCommandLineParser>

namespace quartz::app {

CommandLineOptions parseCommandLine(const QStringList& args) {
    CommandLineOptions opt;
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Quartz industrial vision"));
    const QCommandLineOption optHeadless(QStringLiteral("headless"), QStringLiteral("不起界面：装钩子、起日志、加载插件、模拟相机采帧、打印统计后退出"));
    const QCommandLineOption optFrames(QStringLiteral("frames"), QStringLiteral("无头模式消费多少帧后退出"), QStringLiteral("n"), QStringLiteral("50"));
    const QCommandLineOption optFps(QStringLiteral("fps"), QStringLiteral("模拟相机帧率"), QStringLiteral("f"), QStringLiteral("30"));
    const QCommandLineOption optWidth(QStringLiteral("width"), QStringLiteral("模拟相机图宽"), QStringLiteral("w"), QStringLiteral("640"));
    const QCommandLineOption optHeight(QStringLiteral("height"), QStringLiteral("模拟相机图高"), QStringLiteral("h"), QStringLiteral("480"));
    const QCommandLineOption optRoot(QStringLiteral("root"), QStringLiteral("运行根目录（config/logs/plugins 的父目录）"), QStringLiteral("dir"));
    parser.addOptions({optHeadless, optFrames, optFps, optWidth, optHeight, optRoot});
    // 20260902 ZJH parse 而不是 process：process 遇错直接 exit，测试与无头模式都需要拿到错误文本自己处理
    if (!parser.parse(args)) { opt.bValid = false; opt.strError = parser.errorText(); return opt; }
    opt.bHeadless = parser.isSet(optHeadless);
    bool bOk = false;
    opt.nFrames = parser.value(optFrames).toInt(&bOk);
    if (!bOk || opt.nFrames < 1) { opt.bValid = false; opt.strError = QStringLiteral("--frames must be >= 1"); return opt; }
    opt.dFps = parser.value(optFps).toDouble(&bOk);
    if (!bOk || opt.dFps <= 0.0 || opt.dFps > 1000.0) { opt.bValid = false; opt.strError = QStringLiteral("--fps must be in (0, 1000]"); return opt; }
    opt.nWidth = parser.value(optWidth).toInt(&bOk);
    if (!bOk || opt.nWidth < 8) { opt.bValid = false; opt.strError = QStringLiteral("--width must be >= 8"); return opt; }
    opt.nHeight = parser.value(optHeight).toInt(&bOk);
    if (!bOk || opt.nHeight < 8) { opt.bValid = false; opt.strError = QStringLiteral("--height must be >= 8"); return opt; }
    opt.strRoot = parser.value(optRoot);
    return opt;
}

}
```

- [ ] **Step 2: 无头模式**

`HeadlessRunner.h`：

```cpp
#pragma once
#include <QString>
#include <QTextStream>

namespace quartz::app {

struct HeadlessOptions {
    int     nFrames = 50;
    double  dFps    = 30.0;
    int     nWidth  = 640;
    int     nHeight = 480;
    QString strRoot;
};

// 20260902 ZJH 无头模式（spec §2 原则 1：运行时不依赖界面）。顺序就是 main 的顺序：崩溃守卫 → 日志 → 看门狗 → HALCON 自检 →
// 插件 → 相机与队列 → 消费桩 → 统计 → 反序停机。S0-b3 把「消费桩」换成 StationRunner 跑真流程
class HeadlessRunner {
public:
    static int run(const HeadlessOptions& opt, QTextStream& out);   // 0 成功；2 HALCON 自检失败；3 等帧超时；4 相机失败
};

}
```

`HeadlessRunner.cpp`：

```cpp
#include "HeadlessRunner.h"
#include "Clock.h"
#include "CrashGuard.h"
#include "Foundation.h"
#include "FrameBuilder.h"
#include "FrameQueue.h"
#include "HalconEngine.h"
#include "Logger.h"
#include "Paths.h"
#include "PluginHost.h"
#include "SimCamera.h"
#include "ToolRegistry.h"
#include "Watchdog.h"
#include <atomic>
#include <thread>

namespace quartz::app {

using namespace quartz::foundation;
using namespace quartz::vision;

int HeadlessRunner::run(const HeadlessOptions& opt, QTextStream& out) {
    Paths::setRoot(opt.strRoot);
    QString strErr;
    Paths::ensureDir(Paths::logs(), &strErr);
    out << "root=" << Paths::root() << "\n";

    // 20260902 ZJH 崩溃守卫最先装：后面任何一步崩了都要有 dump；contextProvider 给遗言写「无头模式」
    CrashGuardConfig crashCfg;
    crashCfg.strCrashDir = Paths::logs() + QStringLiteral("/crash");
    crashCfg.contextProvider = [] { return QStringLiteral("headless"); };
    if (!CrashGuard::install(crashCfg, &strErr)) out << "crashguard: " << strErr << "\n";

    LoggerConfig logCfg;                       // 20260902 ZJH 字段名以 Logger.h 为准：目录、基名、上限
    logCfg.strDir = Paths::logs();
    if (!Logger::instance().start(logCfg, &strErr)) out << "logger: " << strErr << "\n";
    Watchdog::instance().start(500);
    QZ_LOGI("Headless", QStringLiteral("start frames=%1 fps=%2 %3x%4").arg(opt.nFrames).arg(opt.dFps).arg(opt.nWidth).arg(opt.nHeight));

    if (!HalconEngine::init(&strErr)) {
        out << "halcon init failed: " << strErr << "\n";
        out.flush();
        shutdownFoundation();
        return 2;
    }
    out << "halcon=" << HalconEngine::versionString() << "\n";

    ToolRegistry registry;
    PluginHost host;
    const int nLoaded = host.loadAll(Paths::pluginsTools(), registry);
    const auto records = host.records();
    out << "plugins: loaded=" << nLoaded << " skipped=" << (records.size() - nLoaded) << "\n";
    for (const PluginRecord& rec : records) {
        out << "plugin " << rec.strFile << " " << (rec.bLoaded ? "loaded" : "skipped") << " " << rec.strName << " " << rec.strVersion;
        if (!rec.strReason.isEmpty()) out << " " << rec.strReason;
        out << "\n";
    }
    out << "tools: " << registry.typeNames().join(QLatin1Char(',')) << "\n";

    SimCameraConfig camCfg;
    camCfg.strName = QStringLiteral("Sim1");
    camCfg.nWidth = opt.nWidth; camCfg.nHeight = opt.nHeight; camCfg.dFps = opt.dFps;
    camCfg.nPoolBlocks = kDefaultFrameQueueCapacity + 4;   // 20260902 ZJH 队列容量 + 在途 + 余量（spec §4.3 的估法）
    SimCamera cam(camCfg);
    std::unique_ptr<FrameQueue> pQueue = makeFrameQueue();
    if (!cam.open(camCfg.strName, &strErr)) { out << "camera open failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 4; }
    std::atomic<quint64> nBuildFailed{0};
    if (!cam.startGrab([&](const RawFrame& raw) {
            QString strBuildErr;
            abi::FramePtr p = buildFrame(raw, camCfg.strName, abi::TriggerSource::Continuous, &strBuildErr);
            if (!p) { ++nBuildFailed; return; }
            pQueue->push(std::move(p));                    // 20260902 ZJH 满了丢最旧，丢弃计入队列统计，采集绝不被处理拖住
        }, &strErr)) {
        out << "camera start failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 4;
    }

    // 20260902 ZJH 消费桩：S0-b3 之前没有工位线程，用一条普通线程模拟「取帧 → 处理」，并喂看门狗
    std::atomic<int> nConsumed{0};
    std::atomic<bool> bTimeout{false};
    const qint64 nDeadlineUs = nowUs() + static_cast<qint64>(opt.nFrames / opt.dFps * 1000.0 + 5000.0) * 1000;
    Watchdog::instance().registerWorker(QStringLiteral("station-stub"), 500);
    std::thread consumer([&] {
        CrashGuard::installForCurrentThread();   // 20260902 ZJH 应用自己起的线程要自己装每线程处理器（spec §4.5）
        while (nConsumed.load() < opt.nFrames) {
            abi::FramePtr p;
            if (pQueue->pop(p, 200)) { ++nConsumed; }
            Watchdog::instance().beat(QStringLiteral("station-stub"));
            if (nowUs() > nDeadlineUs) { bTimeout.store(true); break; }
        }
    });
    consumer.join();
    cam.stopGrab();
    Watchdog::instance().unregisterWorker(QStringLiteral("station-stub"));

    const QueueStats st = pQueue->stats();
    const BlockPoolStats pst = cam.poolStats();
    out << "frames=" << nConsumed.load() << " pushed=" << st.nPushed << " popped=" << st.nPopped << " dropped=" << st.nDropped
        << " expired=" << st.nExpired << " peak=" << st.nPeak << " buildFailed=" << nBuildFailed.load() << "\n";
    out << "pool total=" << pst.nTotal << " free=" << pst.nFree << " peakUsed=" << pst.nPeakUsed << " failed=" << pst.nFailed << "\n";
    out << "log dropped=" << Logger::instance().droppedCount() << "\n";
    out << "result=" << (bTimeout.load() ? "timeout" : "ok") << "\n";
    out.flush();
    QZ_LOGI("Headless", QStringLiteral("done frames=%1 result=%2").arg(nConsumed.load()).arg(bTimeout.load() ? QStringLiteral("timeout") : QStringLiteral("ok")));
    pQueue->stop();
    pQueue.reset();          // 20260902 ZJH 先放帧再让相机析构：帧的块归的是相机的池
    shutdownFoundation();
    return bTimeout.load() ? 3 : 0;
}

}
```

`main.cpp`：

```cpp
// 20260902 ZJH 入口（10应用 README）：崩溃守卫先装，再起日志，再读配置。无头与界面用不同的 application 类，
// 所以解析前先扫一眼参数决定造哪个；界面路径在 Task 7 填 MainWindow
#include "CommandLine.h"
#include "HeadlessRunner.h"
#include <QApplication>
#include <QCoreApplication>
#include <QTextStream>
#include <cstdio>

int main(int argc, char* argv[]) {
    QStringList args;
    for (int i = 0; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    const bool bHeadless = args.contains(QStringLiteral("--headless"));
    if (bHeadless) {
        QCoreApplication app(argc, argv);
        QTextStream out(stdout);
        const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(args);
        if (!opt.bValid) { out << "usage error: " << opt.strError << "\n"; out.flush(); return 1; }
        return quartz::app::HeadlessRunner::run({opt.nFrames, opt.dFps, opt.nWidth, opt.nHeight, opt.strRoot}, out);
    }
    QApplication app(argc, argv);
    QTextStream out(stdout);
    out << "GUI mode arrives in Task 7\n";   // 20260902 ZJH 占位：Task 7 换成 MainWindow
    out.flush();
    return 0;
}
```

- [ ] **Step 3: CMake**

`src/10应用/CMakeLists.txt`：

```cmake
# 20260902 ZJH 主程序：控制台子系统，无头模式的输出直接进 stdout（S1 切 WIN32 子系统再 AttachConsole）
add_executable(quartz
    main.cpp
    CommandLine.h
    CommandLine.cpp
    HeadlessRunner.h
    HeadlessRunner.cpp
)
target_link_libraries(quartz PRIVATE quartz_vision Qt6::Core Qt6::Widgets)
# 20260902 ZJH Qt 的三个 DLL 与平台插件拷到 exe 旁：双击、测试、脚本都不依赖 PATH；插件目标名带配置后缀由 Qt 自己处理
add_custom_command(TARGET quartz POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Core> $<TARGET_FILE:Qt6::Gui> $<TARGET_FILE:Qt6::Widgets> $<TARGET_FILE_DIR:quartz>
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:quartz>/platforms
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::QWindowsIntegrationPlugin> $<TARGET_FILE_DIR:quartz>/platforms)
```

顶层 `CMakeLists.txt`：`add_subdirectory(src/06检测工具)` 之后加 `add_subdirectory(src/10应用)`。`src/tests/CMakeLists.txt`：源文件加 `TestHeadless.cpp`，`add_subdirectory(plugins)` 之前加 `add_dependencies(quartz_tests quartz)`（无头测试要跑 `quartz.exe`）。

- [ ] **Step 4: 测试**

`src/tests/TestHeadless.cpp`：

```cpp
// 20260902 ZJH 无头模式走真进程：起崩溃守卫、日志、看门狗、HALCON、插件、模拟相机，消费 20 帧退出 0
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QUuid>

static QString quartzExe() { return QCoreApplication::applicationDirPath() + QStringLiteral("/quartz.exe"); }

TEST_CASE("Headless: 空插件目录跑 20 帧退出 0 并打印统计") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strRoot = QDir::tempPath() + QStringLiteral("/quartz_headless_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strRoot));
    QProcess proc;
    proc.setProgram(quartzExe());
    proc.setArguments({"--headless", "--frames", "20", "--fps", "100", "--width", "64", "--height", "48", "--root", strRoot});
    proc.start();
    REQUIRE(proc.waitForStarted(5000));
    REQUIRE(proc.waitForFinished(20000));
    const QString strOut = QString::fromUtf8(proc.readAllStandardOutput());
    INFO(strOut.toStdString());
    CHECK(proc.exitStatus() == QProcess::NormalExit);
    CHECK(proc.exitCode() == 0);
    CHECK(strOut.contains("halcon=26.5"));
    CHECK(strOut.contains("plugins: loaded=0 skipped=0"));   // 20260902 ZJH 临时根下没有 plugins/tools
    CHECK(strOut.contains("frames=20"));
    CHECK(strOut.contains("result=ok"));
    CHECK(QFile::exists(strRoot + QStringLiteral("/logs/quartz.log")));   // 日志落在 --root 下
    QDir(strRoot).removeRecursively();
}

TEST_CASE("Headless: 参数非法退出码 1 并给原因") {
    REQUIRE(QFile::exists(quartzExe()));
    QProcess proc;
    proc.setProgram(quartzExe());
    proc.setArguments({"--headless", "--fps", "0"});
    proc.start();
    REQUIRE(proc.waitForStarted(5000));
    REQUIRE(proc.waitForFinished(10000));
    const QString strOut = QString::fromUtf8(proc.readAllStandardOutput());
    CHECK(proc.exitCode() == 1);
    CHECK(strOut.contains("usage error"));
    CHECK(strOut.contains("--fps"));
}
```

- [ ] **Step 5: 编译、手工跑一次、跑全量**

Run: `cmake --preset vs2026`；`cmake --build --preset debug --target quartz_tests`（依赖会把 `quartz.exe` 一起编出来）；手工 `build\Debug\quartz.exe --headless --frames 30 --fps 60`
Expected: 输出 `halcon=26.5`、`plugins: loaded=1 skipped=0`（真目录下有模板插件）、`tools: Template`、`frames=30`、`result=ok`，退出码 0；`build\Debug\logs\quartz.log` 有内容。然后 `build\Debug\quartz_tests.exe` 三遍：`test cases: 76 | 76 passed | 0 failed | 0 skipped`，零警告；`%TEMP%` 下无 `quartz_headless_*` 残留。

- [ ] **Step 6: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b2 Task 6：quartz.exe 与无头模式
- **修改文件**: `src/10应用/CMakeLists.txt`, `src/10应用/main.cpp`, `src/10应用/CommandLine.h`, `src/10应用/CommandLine.cpp`, `src/10应用/HeadlessRunner.h`, `src/10应用/HeadlessRunner.cpp`, `CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestHeadless.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 命令行解析（不退出进程）；无头模式按「崩溃守卫 → 日志 → 看门狗 → HALCON 自检 → 插件 → 模拟相机与帧队列 → 消费桩 → 统计 → 反序停机」跑通并打印六个队列数与池统计；Qt DLL 与平台插件拷到 exe 旁；两个真进程测试；76 项全绿
- **关联功能**: 应用与无头模式（设计文档 §2 原则 1、§14 S0）
```

```powershell
git add "src/10应用" CMakeLists.txt src/tests/CMakeLists.txt src/tests/TestHeadless.cpp DEVLOG.md
git commit -m "feat(app): quartz.exe 与无头模式

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 7: 空运行画面（`quartz_ui`）与 GUI 路径

**Files:**
- Create: `src/09界面/CMakeLists.txt`、`src/09界面/运行画面/MainWindow.h`、`MainWindow.cpp`
- Modify: `CMakeLists.txt`（`add_subdirectory(src/09界面)`，放在 `src/06检测工具` 之后、`src/10应用` 之前）、`src/10应用/CMakeLists.txt`（链接 `quartz_ui`）、`src/10应用/main.cpp`（GUI 路径）
- Test: 无自动化测试（Global Constraints 最后一条）；人工验收步骤在 Step 4，结果记进 Task 8 的验收记录

**Interfaces:**
- Consumes: Task 3 `PluginRecord`；Task 5 `HalconEngine::versionString()`；foundation `versionString()`；Task 6 的 `parseCommandLine` 与启动顺序。
- Produces（`namespace quartz::ui`）：`class MainWindow : public QMainWindow { explicit MainWindow(const QVector<vision::PluginRecord>& records, const QStringList& toolTypes, QWidget* pParent = nullptr); }`；静态库 `quartz_ui`（链接 `quartz_vision`、`Qt6::Widgets`）。

- [ ] **Step 1: MainWindow**

`src/09界面/运行画面/MainWindow.h`：

```cpp
#pragma once
#include "PluginHost.h"
#include <QMainWindow>
#include <QStringList>
#include <QVector>

namespace quartz::ui {

// 20260902 ZJH 空运行画面（spec §14 S0）：三块占位——左侧工位列表（S0-b3 填）、中央判定区（S1 填）、底部插件面板（本切片就是真的）。
// 面板把 PluginHost 的结论原样列出：哪个 DLL、加载与否、原因是哪个指纹字段
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QVector<vision::PluginRecord>& records, const QStringList& toolTypes, QWidget* pParent = nullptr);
};

}
```

`src/09界面/运行画面/MainWindow.cpp`：

```cpp
#include "MainWindow.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include <QDockWidget>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QStatusBar>
#include <QTableWidget>

namespace quartz::ui {

MainWindow::MainWindow(const QVector<vision::PluginRecord>& records, const QStringList& toolTypes, QWidget* pParent)
    : QMainWindow(pParent) {
    setWindowTitle(QStringLiteral("Quartz"));
    resize(1280, 800);

    // 20260902 ZJH 中央：S1 起放判定大字与检查项清单，现在只说明它是什么
    auto* pCenter = new QLabel(QStringLiteral("运行画面\nS1 起在这里显示判定与检查项清单"), this);
    pCenter->setAlignment(Qt::AlignCenter);
    setCentralWidget(pCenter);

    // 20260902 ZJH 左侧：工位列表，S0-b3 读方案后填
    auto* pStationDock = new QDockWidget(QStringLiteral("工位"), this);
    auto* pStations = new QListWidget(pStationDock);
    pStations->addItem(QStringLiteral("（空方案，S0-b3 起显示工位）"));
    pStations->setEnabled(false);
    pStationDock->setWidget(pStations);
    addDockWidget(Qt::LeftDockWidgetArea, pStationDock);

    // 20260902 ZJH 底部：插件面板，指纹不符的插件在这里写明原因（spec §5.7 加载流程第 3 步）
    auto* pPluginDock = new QDockWidget(QStringLiteral("插件"), this);
    auto* pTable = new QTableWidget(static_cast<int>(records.size()), 5, pPluginDock);
    pTable->setHorizontalHeaderLabels({QStringLiteral("文件"), QStringLiteral("名称"), QStringLiteral("版本"), QStringLiteral("状态"), QStringLiteral("原因")});
    pTable->horizontalHeader()->setStretchLastSection(true);
    pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    int nLoaded = 0;
    for (int i = 0; i < records.size(); ++i) {
        const vision::PluginRecord& rec = records[i];
        if (rec.bLoaded) ++nLoaded;
        pTable->setItem(i, 0, new QTableWidgetItem(rec.strFile));
        pTable->setItem(i, 1, new QTableWidgetItem(rec.strName));
        pTable->setItem(i, 2, new QTableWidgetItem(rec.strVersion));
        pTable->setItem(i, 3, new QTableWidgetItem(rec.bLoaded ? QStringLiteral("已加载") : QStringLiteral("已跳过")));
        pTable->setItem(i, 4, new QTableWidgetItem(rec.strReason));
    }
    pPluginDock->setWidget(pTable);
    addDockWidget(Qt::BottomDockWidgetArea, pPluginDock);

    statusBar()->showMessage(QStringLiteral("Quartz %1 | HALCON %2 | 插件 已加载 %3 跳过 %4 | 算子 %5")
                                 .arg(QLatin1String(foundation::versionString()), vision::HalconEngine::versionString())
                                 .arg(nLoaded).arg(records.size() - nLoaded)
                                 .arg(toolTypes.isEmpty() ? QStringLiteral("（无）") : toolTypes.join(QLatin1Char(','))));
}

}
```

- [ ] **Step 2: CMake**

`src/09界面/CMakeLists.txt`：

```cmake
# 20260902 ZJH 界面静态库（spec §12：07 到 09 都进 quartz_ui）；AUTOMOC 顶层已开，Q_OBJECT 类自动 moc
add_library(quartz_ui STATIC
    运行画面/MainWindow.h
    运行画面/MainWindow.cpp
)
target_include_directories(quartz_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/运行画面)
target_link_libraries(quartz_ui PUBLIC quartz_vision Qt6::Widgets)
```

顶层 `CMakeLists.txt`：`add_subdirectory(src/06检测工具)` 之后加 `add_subdirectory(src/09界面)`。`src/10应用/CMakeLists.txt` 的链接行改为 `target_link_libraries(quartz PRIVATE quartz_ui quartz_vision Qt6::Core Qt6::Widgets)`。

- [ ] **Step 3: GUI 路径**

`src/10应用/main.cpp` 里把 `QApplication app(argc, argv);` 之后的占位换成：

```cpp
    QApplication app(argc, argv);
    const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(args);
    if (!opt.bValid) { QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("参数错误：%1").arg(opt.strError)); return 1; }
    using namespace quartz::foundation;
    Paths::setRoot(opt.strRoot);
    QString strErr;
    Paths::ensureDir(Paths::logs(), &strErr);
    // 20260902 ZJH 与无头模式同一顺序：崩溃守卫 → 日志 → 看门狗 → HALCON 自检 → 插件
    CrashGuardConfig crashCfg;
    crashCfg.strCrashDir = Paths::logs() + QStringLiteral("/crash");
    crashCfg.contextProvider = [] { return QStringLiteral("gui, empty solution"); };
    CrashGuard::install(crashCfg, &strErr);
    LoggerConfig logCfg;
    logCfg.strDir = Paths::logs();
    Logger::instance().start(logCfg, &strErr);
    Watchdog::instance().start(500);
    if (!quartz::vision::HalconEngine::init(&strErr)) {
        QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("HALCON 自检失败：%1").arg(strErr));
        shutdownFoundation();
        return 2;
    }
    quartz::vision::ToolRegistry registry;
    quartz::vision::PluginHost host;
    host.loadAll(Paths::pluginsTools(), registry);
    quartz::ui::MainWindow window(host.records(), registry.typeNames());
    window.show();
    const int nExit = app.exec();
    shutdownFoundation();   // 20260902 ZJH 窗口关了再停底座：停机日志要落盘
    return nExit;
```

并补 `#include "CrashGuard.h" "Foundation.h" "HalconEngine.h" "Logger.h" "MainWindow.h" "Paths.h" "PluginHost.h" "ToolRegistry.h" "Watchdog.h" <QMessageBox>`。

- [ ] **Step 4: 编译、人工验收、全量回归**

Run: `cmake --preset vs2026`；`cmake --build --preset debug --target quartz`；双击或命令行起 `build\Debug\quartz.exe`
Expected（人工，逐条记进验收记录）：
1. 窗口标题 Quartz，左侧「工位」停靠窗显示「（空方案…）」，中央说明文字，底部「插件」表有一行 `quartz_tool_template.dll | template | 0.1 | 已加载 |`，状态栏显示 `Quartz 0.1 | HALCON 26.5 | 插件 已加载 1 跳过 0 | 算子 Template`。
2. 把 `build\Debug\testroot\plugins\tools\quartz_tool_fakebad.dll` 拷到 `build\Debug\plugins\tools\`，重启：表里多一行 `已跳过`，原因列写 `指纹不符：nAbiVersion 1 != 999`；程序照常起。**验收后删掉这份拷贝**，否则无头测试的 `plugins:` 行会变。
3. 关窗后进程退出，`build\Debug\logs\quartz.log` 末尾有 `shutdownFoundation` 的停机日志。
然后 `build\Debug\quartz_tests.exe` 三遍：仍是 `test cases: 76 | 76 passed | 0 failed | 0 skipped`，零警告。

- [ ] **Step 5: DEVLOG 与提交**

DEVLOG 顶部：
```
### HH:MM - S0-b2 Task 7：空运行画面与 GUI 路径
- **修改文件**: `src/09界面/CMakeLists.txt`, `src/09界面/运行画面/MainWindow.h`, `src/09界面/运行画面/MainWindow.cpp`, `CMakeLists.txt`, `src/10应用/CMakeLists.txt`, `src/10应用/main.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: quartz_ui 静态库与空运行画面（工位列表占位、中央说明、插件面板列出加载结论与原因、状态栏版本与计数）；GUI 路径与无头模式同一启动顺序，关窗后 shutdownFoundation；人工验收：模板插件已加载、指纹不符插件已跳过并写明字段；76 项回归全绿
- **关联功能**: 界面（设计文档 §14 S0「空运行画面能起」）
```

```powershell
git add "src/09界面/CMakeLists.txt" "src/09界面/运行画面/MainWindow.h" "src/09界面/运行画面/MainWindow.cpp" CMakeLists.txt "src/10应用/CMakeLists.txt" "src/10应用/main.cpp" DEVLOG.md
git commit -m "feat(ui): 空运行画面与插件面板，GUI 启动路径

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 8: 验收记录与文档收尾

**Files:**
- Create: `docs/验收记录-S0b2.md`
- Modify: `README.md`、`HANDOFF.md`、`DEVLOG.md`、`src/01视觉内核/README.md`、`src/02引擎/README.md`、`src/03相机/README.md`、`src/06检测工具/README.md`、`src/09界面/README.md`、`src/10应用/README.md`

- [ ] **Step 1: 全量跑一遍并干净重编**

Run: `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1`
Expected: `RESULT total=76 passed=76 failed=0`，退出码 0。再 `cmake --build --preset debug --clean-first --target quartz_tests`，输出里搜不到 "warning"。`Get-ChildItem $env:TEMP -Directory -Filter "quartz_*"` 为空。

- [ ] **Step 2: 写 docs/验收记录-S0b2.md**

```markdown
# S0-b2 验收记录：abi 契约、插件宿主与指纹、模板算子、SimCamera、无头模式、空运行画面

> 记录时间：（实际时间）
> 对应计划：docs/superpowers/plans/2026-09-02-quartz-s0b2-abi-plugins-simcamera-headless.md
> 自动化基线：scripts/run_tests.ps1 → RESULT total=76 passed=76 failed=0；干净重编零警告
> 提交：（Task 1–7 各自的提交号）

| # | 验收项 | 判定 | 证据 |
|---|---|---|---|
| 1 | 指纹字段来自编译期宏，逐字段比对并报差异 | 通过 | TestAbi |
| 2 | 进程唯一件（Logger/Watchdog/CrashGuard/WorkerHost）经 quartz_abi.dll 导出，原 53 项测试改链 abi 后仍全绿 | 通过 | 全量回归 |
| 3 | ParamSet：缺省填入、钳制回显、奇数加一、枚举拒绝、JSON 往返、未知键保留 | 通过 | TestParamSet |
| 4 | ResultTable：节点.字段 键、单值 N=1、坐标系表、图像表、点云槽位 | 通过 | TestResultTable |
| 5 | 插件宿主：按名排序、只认 quartz_tool_*.dll、SEH 下加载、指纹不符跳过并写明字段、重名拒绝、同文件不重复、常驻不卸载 | 通过 | TestPluginHost |
| 6 | 模板算子 DLL 从真目录加载、run 写结果、simulateFail 转 Failed、load(save()) 恒等、越界参数钳制 | 通过 | TestTemplatePlugin |
| 7 | HALCON 进程内一次自检、版本串、Hlong 8 字节哨兵 | 通过 | TestSimCamera |
| 8 | SimCamera：枚举、打开、按帧率产帧、停流即停、块经 HImage 释放回池、池空计丢帧不阻塞 | 通过 | TestSimCamera |
| 9 | 帧队列：DropOldest 丢最旧、峰值、帧龄过期 | 通过 | TestSimCamera |
| 10 | 无头模式：崩溃守卫→日志→看门狗→HALCON→插件→相机→消费→统计→反序停机，退出码约定 | 通过 | TestHeadless |
| 11 | 空运行画面能起，插件面板列出模板插件为已加载 | 部分 | 人工（截图或描述） |
| 12 | 指纹不符的插件被跳过且面板写明原因 | 部分 | 人工：拷 fakebad 后重启，面板原因列为「指纹不符：nAbiVersion 1 != 999」 |
| 13 | 无头跑空方案（Flow/Station/Solution） | 不适用 | 移交 S0-b3 |

## 遗留 Minor（本切片评审记录）

（执行时由评审结论填写）

## 控制端裁定（执行期）

（执行时由台账填写）
```

- [ ] **Step 3: 更新 README.md、HANDOFF.md、各目录 README**

README：状态段改为「当前状态：**S0-b2 完成**（abi 契约、插件宿主与指纹、模板算子、SimCamera、无头模式、空运行画面，76 项测试全绿），S0-b3 进行中。」并把验收记录链接加上 S0b2；① 环境一节加一行「HALCON 26.05 Progress XL：`CMakePresets.json` 的 `HALCON_ROOT` 或环境变量 `HALCONROOT`，运行时 `bin/x64-win64` 须在 PATH」；③ 节末行 `RESULT total=53 ...` 改为 `RESULT total=76 passed=76 failed=0`，并加一段「无头模式：`build\Debug\quartz.exe --headless --frames 50 --fps 30`，退出码 0/1/2/3/4 的含义」；② 目录导览加 `build/<配置>/plugins/tools/`、`testroot/plugins/tools/` 两行说明。

HANDOFF：第 2 节加 `- [x] S0-b2 完成：quartz_abi.dll、插件宿主与指纹、模板算子、SimCamera、无头模式、空运行画面，76 项测试全绿，验收记录 docs/验收记录-S0b2.md`；第 3 节改为 `- [ ] 写 S0-b3 计划：Flow/FlowEngine、Station/StationRunner、Solution JSON 与热更新、无头跑空方案、运行画面工位列表`；第 5 节：1. 读验收记录 S0b2 的遗留；2. 写 S0-b3 计划；3. 每次改动后更新 DEVLOG.md。头部时间与触发原因更新。

各目录 README：`01视觉内核`——abi 表加 `IInferenceEngine.h`（从 02引擎 挪来，原因：ToolContext 持它的指针）、`AbiExport.h` 与 `ToolPluginAbi.h/.cpp` 标「已落地」，其余表标 ToolRegistry/PluginHost 已落地、Flow 等 S0-b3；`02引擎`——`IInferenceEngine.h` 行改为「已挪到 01视觉内核/abi」，HalconEngine 标已落地；`03相机`——加 `FrameQueue.h`（§16 第 2 条落点）、`FrameBuilder.h/.cpp`（池块变 HImage、池登记表）两行，SimCamera 标已落地，`AcquisitionWorker` 标 S2；`06检测工具`——表首加 `00模板 | Template | quartz_tool_template | 输出 | S0-b2`；`09界面`——运行画面行加「S0-b2 空壳与插件面板」；`10应用`——`CompositionRoot` 标 S0-b3，其余标已落地。

DEVLOG 顶部：
```
### HH:MM - S0-b2 收尾：验收记录与状态同步
- **修改文件**: `docs/验收记录-S0b2.md`, `README.md`, `HANDOFF.md`, `src/01视觉内核/README.md`, `src/02引擎/README.md`, `src/03相机/README.md`, `src/06检测工具/README.md`, `src/09界面/README.md`, `src/10应用/README.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b2 验收记录（76 项全绿、干净重编零警告、两项人工验收）；README 状态、HALCON 环境要求、无头模式用法、RESULT 行改 76；HANDOFF 指向 S0-b3；各目录 README 标记已落地件与挪动（IInferenceEngine 进 abi）
- **关联功能**: S0-b2 收尾
```

- [ ] **Step 4: 提交**

```powershell
git add "docs/验收记录-S0b2.md" README.md HANDOFF.md DEVLOG.md "src/01视觉内核/README.md" "src/02引擎/README.md" "src/03相机/README.md" "src/06检测工具/README.md" "src/09界面/README.md" "src/10应用/README.md"
git commit -m "docs: S0-b2 验收记录与状态更新

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

## 自查

**规格覆盖（§14 S0 行）**：`quartz_abi.dll` → Task 1、2；插件宿主与指纹校验 → Task 3；一个空算子插件模板 → Task 4；SimCamera → Task 5；空运行画面能起 → Task 7（人工验收）；无头模式 → Task 6；「无头跑空方案」需要 Flow/Station/Solution，**移交 S0-b3**（验收记录第 13 项记「不适用」并注明）。§3 回写后的「进程唯一件经 abi 导出」→ Task 1；§5.1–5.3、§5.7、§6.2 契约 → Task 2；§7.1 相机接口 → Task 5；§16 第 2 条落点 → `FrameQueue.h`；§17 HALCON_ROOT 配置期报错 → Task 1；§10 启动自检里的 HALCON 授权 → `HalconEngine::init`。

**占位符扫描**：验收记录里「（实际时间）」「（Task 1–7 各自的提交号）」「（执行时由评审结论填写）」是运行期填写项；`LoggerConfig` 的目录字段名以 `Logger.h` 为准（Task 6 Interfaces 已要求先 Read）；其余无 TBD。

**类型一致性**：`PluginRecord{strFile strName strVersion bLoaded strReason nToolsRegistered}` 在 Task 3 定义、Task 6/7 使用一致；`makeFrameQueue(int, qint64)` 与 `FrameQueue::pop(FramePtr&, int)`/`stats()`/`stop()` 与 foundation 的 `BoundedQueue` 签名一致；`buildFrame(const RawFrame&, const QString&, abi::TriggerSource, QString*)` 在 Task 5 定义、Task 6 调用一致；`HalconEngine::versionString()` 返回 `"26.5"` 在 Task 5 测试、Task 6 输出 `halcon=26.5`、Task 7 状态栏一致；`ToolPluginAbi` 字段名在 Task 1 结构、`fingerprintDiff` 文本、Task 3 测试断言 `nAbiVersion 1 != 999` 一致；`SimCamera::poolStats()` 返回 `foundation::BlockPoolStats{nTotal nFree nUsed nPeakUsed nFailed nBlockBytes}` 与 `ByteBlockPool.h` 一致；测试计数 53 → 55 → 61 → 66 → 69 → 74 → 76 与各任务 Expected 一致。

---

## 执行后记（2026-09-03 终审修复）

计划正文里的代码块已在执行期按裁定 2–10 同步；终审（整条分支复审）之后又做了一波修复，共三次提交，代码块**未**再回写，以 `docs/验收记录-S0b2.md` 的「终审修复」一节与当前源码为准：

- `7f41c34` I1 插件登记账目（`ToolRegistry::unregisterTool`，零登记记为跳过并写明原因，注册中途抛异常回滚）；I2 `buildFrame` 块大小守卫；I3 `SimCamera` 的 `m_pHost` 读写进 `m_mutex`、`startGrab` 用 `compare_exchange`、`ICamera.h` 写明线程契约；I4 `ParamSet::validate` 拒绝时不改 `io`；I5 `abiSelfFingerprint()`；M1 定长名字限长读取；M7 插件用 `QUARTZ_PLUGIN_NAME`。
- `dc0a370` I5 启动时校验 abi DLL 指纹（退出码 5）；M9 命令行改 `QCoreApplication::arguments()`；I7 `run_tests.ps1` 零匹配即失败并支持 `-SourceFilter`；I8/M11 README 三处失实与产物清单纠正；M12 本文的 `strncpy_s` 说明。
- `f38cdeb` 新增三条用例（块太小拒绝、相机特征与软触发、带模板插件的无头链路），测试 76 → 79；验收记录、README、HANDOFF 同步。

正式裁定推迟的：SimCamera 文件夹回放 → S1（Ruling 12）；RunContext/ToolContext 冻结与 `kAbiVersion` 规则、协作停止状态码、`applyParams` 回显契约、Frame 持池、`ToolRegistry` 契约、`setThreadNum` 在工位线程入口 → S0-b3 计划（Ruling 13）。
