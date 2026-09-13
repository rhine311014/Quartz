# Quartz 宿主接口实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: 用 superpowers:subagent-driven-development（推荐）或 superpowers:executing-plans 逐任务执行。步骤用 `- [ ]` 复选框跟踪。

**Goal:** 让上位机（C# WinForms / WPF）把 Quartz 当视觉引擎用——加载方案、换型、触发、取结果、取图、在线改参——而不必知道 Qt、HALCON 或任何 Quartz 内部类型。

**Architecture:** 新增 `src/11宿主/`，产出 `quartz_host.dll`（C ABI）。DLL 内部起一条 Qt 线程，`QGuiApplication` 与整套内核（`ToolRegistry` / `PluginHost` / `SolutionAssembler` / `StationRunner`）活在那条线程上；导出的 `qz_*` 函数把调用编组过去并同步等结果。**内核一行不改。**

**Tech Stack:** C++20 / MSVC（VS 2026）/ CMake ≥ 3.25 / Qt 6.10.1（Core + Gui）/ HALCON 26.05 XL / doctest / C#（.NET，仅包装与示例）。

**Spec:** `docs/superpowers/specs/2026-09-13-quartz-host-api-design.md`

## Global Constraints

- 编译器 Visual Studio 2026（MSVC x64），生成器 `Visual Studio 18 2026`；C++20；CMake ≥ 3.25。
- 每个 target 都必须带 `HC_LARGE_IMAGES`、`NOMINMAX`、`WIN32_LEAN_AND_MEAN`（根 `CMakeLists.txt` 的 `add_compile_definitions` 全局下发，新 target 自动获得）。
- **`quartz_host.h` 是交付给客户的那份头：纯 C，绝不 include Qt、HALCON 或任何 C++ 头**，只用 `int` / `long long` / `char*` / 不透明句柄。
- **异常绝不越过 C ABI 边界。** 每个导出函数最外层 `catch (...)` 转成 `QZ_ERR_INTERNAL`。
- **字符串一律 UTF-8。** 输出字符串类函数**恒返回所需字节数（含结尾 0）**；不够时**一个字节都不写**，仍返回该数；`cap = 0` 可探长度。不用负数表示缓冲不足（会与错误码撞车）。
- **返回值：负数一律是错误码，非负数是结果本身。** 只有成败之分的动作返回 `QZ_OK`（0）。
- **强制 x64。** 上位机必须是 x64 进程。
- 源文件在 `CMakeLists.txt` 显式列举，不用 GLOB；新增子目录后必须手动重新 `cmake --preset vs2026`。
- 测试通过判据是脚本末行 `RESULT total=N passed=N failed=0` 的**条数**，不是退出码；用例只增不减；**零警告**。
- 阶段闸门：全量用例、无头 `--solution recipes/default.json --frames 20 --fps 20` → `pass=20`、`quartz.exe` 12 s GUI 冒烟 `ExitCode=0` 且 0 条 `[ERROR]`；`recipes/default.json` 与 `recipes/grid_demo.json` **不许改**。
- 变量 camelCase；成员 `m_` 加类型前缀；注释以 `20260913 ZJH` 开头、中文、行尾注释与代码间至少两个空格。
- **提交纪律**（并行会话共用 `main`）：优先把改动挪出共享行；共享文件提交前逐行复核 `git diff --staged -- <文件>`，不能只看 `--stat`；**绝不用 `git apply --cached --unidiff-zero`**（零上下文补丁会静默贴错位置，已推坏过一次 main）。**不推送**，等用户指令。
- **切片结项前必须在干净工作树里从 HEAD 完整构建并跑全量**——工作区的绿不代表提交的绿。

---

## 测试策略（先读这一节，它决定每个任务的用例长什么样）

`src/tests/TestMain.cpp` 的 `main()` **创建了 `QCoreApplication`**。于是：

- **同进程（quartz_tests 内）只能测两类东西**：① `qz_create` 对「进程已有 Qt 应用实例」的拒绝——这条白捡，是真判据；② 不依赖 DLL 的纯逻辑（`OverlayPainter` 的源文件直接编进测试目标，照 `SolutionAssembler.cpp` 的既有做法）。
- **正常路径必须走子进程**。照 `TestHeadless.cpp` 测 `quartz.exe` 的既有做法：建一个控制台程序 `quartz_host_probe.exe`，它 `LoadLibrary` 自己的 DLL、驱动完整流程、把结果打成**机器可读的行**；`TestHostApi.cpp` 用 `QProcess` 起它并断言输出。

**探针程序同时就是要交付的 C++ 示例**——客户照着它就知道怎么调。一份代码两用，不会出现「示例与用例各写一套、其中一套过时」。

---

## 文件结构

**新建**

| 文件 | 职责 |
|---|---|
| `src/11宿主/CMakeLists.txt` | `quartz_host`（SHARED）与 `quartz_host_probe`（可执行） |
| `src/11宿主/quartz_host.h` | **交付给客户的 C 头**。纯 C |
| `src/11宿主/HostApi.cpp` | 导出函数：校验参数、编组到 Qt 线程、`catch (...)` 兜底 |
| `src/11宿主/HostCore.h/.cpp` | Qt 线程上的那一半：应用实例、底座、HALCON、插件、装配器、全部动词 |
| `src/11宿主/HostResultQueue.h/.cpp` | 定长结果队列（缺省 4），丢最旧 |
| `src/11宿主/HostImage.h/.cpp` | HALCON `HImage` → 裸像素描述与拷出 |
| `src/11宿主/OverlayPainter.h/.cpp` | `DisplayPack` 叠加 → RGB888 缓冲（QPainter） |
| `src/11宿主/probe/main.cpp` | 探针 / C++ 示例 |
| `src/11宿主/csharp/QuartzHost.cs` | C# 包装 |
| `src/11宿主/csharp/Sample/` | C# 示例工程 |
| `src/tests/TestHostApi.cpp` | 子进程驱动探针 + 同进程测拒绝 |
| `src/tests/TestOverlayPainter.cpp` | 烧图纯逻辑 |
| `docs/SDK.md` | 交付文档 |
| `docs/验收记录-HostApi.md` | 验收记录 |

**修改**

| 文件 | 改什么 | 冲突风险 |
|---|---|---|
| `CMakeLists.txt`（根） | 一行 `add_subdirectory(src/11宿主)`，**插在两条已提交的行之间** | 多会话共享 |
| `src/tests/CMakeLists.txt` | 加两个用例文件、编入 `OverlayPainter.cpp`、`add_dependencies` 探针 | 多会话共享 |

---

## Task 1：库骨架、C 头、生命周期与「拒绝已有 Qt 实例」

**Files:**
- Create: `src/11宿主/CMakeLists.txt`、`src/11宿主/quartz_host.h`、`src/11宿主/HostCore.h`、`src/11宿主/HostCore.cpp`、`src/11宿主/HostApi.cpp`
- Create: `src/tests/TestHostApi.cpp`
- Modify: `CMakeLists.txt`（根）、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `quartz_host.h` 的全部声明（本任务只实现 `qz_version` / `qz_create` / `qz_destroy`，其余留到后续任务）；`quartz::host::HostCore` 类

- [x] **Step 1：写 `src/11宿主/quartz_host.h`（完整声明，一次写全）**

```c
#ifndef QUARTZ_HOST_H
#define QUARTZ_HOST_H
/* 20260913 ZJH Quartz 宿主接口。**纯 C**：绝不 include Qt / HALCON / 任何 C++ 头。
 * 上位机（C# / C++）只看得到基本类型与不透明句柄。
 *
 * 三条贯穿全文件的约定：
 *   ① 返回值：**负数一律是错误码**，非负数是结果本身。只有成败之分的动作返回 QZ_OK。
 *   ② 字符串一律 UTF-8。输出字符串类函数**恒返回所需字节数（含结尾 0）**；缓冲不够时
 *      **一个字节都不写**、仍返回该数；cap = 0 可探长度。不用负数表示缓冲不足——那会与
 *      错误码撞车（需要 5 字节返回 -5，正好是缓冲错误码，两种含义分不开）。
 *   ③ 图像**一律拷进调用方给的缓冲**，绝不交出内部指针。帧池是定长的，漏一次释放就会
 *      饿死采集侧；且日后包成服务进程时跨进程根本没法交指针。
 */
#ifdef __cplusplus
extern "C" {
#endif

#ifdef QUARTZ_HOST_BUILDING
#  define QZ_API __declspec(dllexport)
#else
#  define QZ_API __declspec(dllimport)
#endif

/* ---- 错误码 ---- */
#define QZ_OK              0
#define QZ_ERR_ARG        -1   /* 参数非法（空指针、容量为负…） */
#define QZ_ERR_STATE      -2   /* 状态不对（未 start 就 trigger、重复 create…） */
#define QZ_ERR_QT_EXISTS  -3   /* 本进程已存在 Qt 应用实例，无法在同一进程内加载 */
#define QZ_ERR_NOT_FOUND  -4   /* run_id / 工位 / 节点 / 参数键 不存在 */
#define QZ_ERR_FAILED     -5   /* 操作失败，原因见 err 缓冲 */
#define QZ_ERR_INTERNAL   -6   /* 内部异常（不该发生；发生了就是缺陷） */

/* ---- 图像种类 ---- */
#define QZ_IMAGE_RAW      0    /* 原图裸像素，通道数与相机一致 */
#define QZ_IMAGE_DISPLAY  1    /* 烧好叠加的显示图，恒 RGB888 */

typedef struct QzInstance_ QzInstance;

/* 20260913 ZJH 三个 POD 只含定长字段与定长字符数组、不含指针，
 * 便于 C# 用 [StructLayout(LayoutKind.Sequential)] 直接映射 */
typedef struct {
    long long run_id;         /* 结果句柄。用它取检查项与图像，用完 qz_release_result */
    char      station[64];    /* 工位名，UTF-8，以 0 结尾 */
    long long part_no;
    int       ok;             /* 1 = 工位判定通过 */
    long long frame_id;
    long long done_ts_us;     /* 单调时钟微秒 */
    int       item_count;
} QzResult;

typedef struct {
    char   node[64];
    char   name[64];
    char   unit[16];
    double value;
    double min;               /* |min| >= 1e9 视为不限 */
    double max;
    int    ok;
} QzItem;

typedef struct {
    int width;
    int height;
    int channels;             /* 1 = 灰度；3 = RGB888 */
    int stride;               /* 每行字节数 */
    int bytes;                /* 总字节数 = stride * height */
} QzImage;

/* ---- 生命周期 ---- */
QZ_API int          qz_version(char* buf, int cap);
/* 20260913 ZJH root 是 Quartz 的根目录（下有 plugins/ recipes/ logs/）。传 NULL 用 DLL 所在目录。
 * 本进程已有 Qt 应用实例时返回 NULL 并在 err 里说明——**绝不硬闯**，硬闯会崩在 Qt 深处、栈毫无指向性 */
QZ_API QzInstance*  qz_create(const char* root_utf8, char* err, int errcap);
/* 20260913 ZJH 同步等 Qt 线程退出后才返回。不等的话上位机卸载 DLL 时线程还在跑，必崩 */
QZ_API void         qz_destroy(QzInstance* h);

/* ---- 方案与换型 ---- */
QZ_API int qz_open_recipe  (QzInstance* h, const char* path_utf8, char* err, int errcap);
QZ_API int qz_recipe_path  (QzInstance* h, char* buf, int cap);
QZ_API int qz_station_names(QzInstance* h, char* buf, int cap);   /* 换行分隔 */

/* ---- 运行 ---- */
QZ_API int qz_start  (QzInstance* h, char* err, int errcap);
QZ_API int qz_stop   (QzInstance* h);
QZ_API int qz_running(QzInstance* h);                              /* 1 / 0 */
QZ_API int qz_trigger(QzInstance* h, const char* station_utf8, char* err, int errcap);

/* ---- 结果：拉模式 ---- */
/* 20260913 ZJH 返回 1 = 取到、0 = 超时内无结果、负数 = 错误。
 * 有意不做回调：回调会发生在 Qt 线程上，C# 那边直接碰界面控件就崩，且栈毫无指向性 */
QZ_API int  qz_poll_result   (QzInstance* h, QzResult* out, int timeout_ms);
QZ_API int  qz_item          (QzInstance* h, long long run_id, int index, QzItem* out);
QZ_API void qz_release_result(QzInstance* h, long long run_id);

/* ---- 图像 ---- */
QZ_API int qz_image_info(QzInstance* h, long long run_id, int kind, QzImage* out);
QZ_API int qz_image_copy(QzInstance* h, long long run_id, int kind, unsigned char* buf, int cap);

/* ---- 在线改参 ---- */
QZ_API int qz_param_get(QzInstance* h, const char* station, const char* node, const char* key,
                        char* buf, int cap);
QZ_API int qz_param_set(QzInstance* h, const char* station, const char* node, const char* key,
                        const char* value_utf8, char* err, int errcap);

#ifdef __cplusplus
}
#endif
#endif /* QUARTZ_HOST_H */
```

- [x] **Step 2：写失败用例 `src/tests/TestHostApi.cpp`（本任务只写拒绝那一条）**

```cpp
// 20260913 ZJH 宿主接口。测试策略见计划文档「测试策略」一节：
// 本测试进程的 main() 创建了 QCoreApplication，所以**同进程只能测拒绝路径**；
// 正常路径由 quartz_host_probe.exe 子进程覆盖（Task 2 起）
#include <doctest/doctest.h>
#include "quartz_host.h"
#include <QCoreApplication>
#include <QFile>

TEST_CASE("宿主接口：版本号取得到，且缓冲不足时不写一个字节") {
    // 20260913 ZJH cap = 0 探长度：这是本接口所有字符串出参的通用用法
    const int nNeed = qz_version(nullptr, 0);
    REQUIRE(nNeed > 1);

    char small[2] = {'\x7F', '\x7F'};
    CHECK(qz_version(small, 1) == nNeed);   // 仍返回所需长度
    // 20260913 ZJH 关键：缓冲不够时**一个字节都不许写**。截断写入会让上位机拿到半截字符串
    CHECK(small[0] == '\x7F');
    CHECK(small[1] == '\x7F');

    QByteArray buf(nNeed, '\0');
    CHECK(qz_version(buf.data(), nNeed) == nNeed);
    CHECK(qstrlen(buf.constData()) == static_cast<uint>(nNeed - 1));
}

TEST_CASE("宿主接口：本进程已有 Qt 应用实例时，qz_create 明确拒绝而不是硬闯") {
    // 20260913 ZJH 本测试进程的 main() 建了 QCoreApplication，这一条天然覆盖。
    // 硬闯的后果是崩在 Qt 深处，栈完全没有指向性——现场根本查不出是「不能同进程加载」
    REQUIRE(QCoreApplication::instance() != nullptr);

    char err[512] = {0};
    QzInstance* p = qz_create(nullptr, err, sizeof(err));
    CHECK(p == nullptr);
    CHECK(QString::fromUtf8(err).contains(QString::fromUtf8("Qt")));
}
```

- [x] **Step 3：跑用例确认失败**

```powershell
.\scripts\run_tests.ps1 -SourceFilter "*TestHostApi.cpp"
```

期望：编译失败，找不到 `quartz_host.h`。

- [x] **Step 4：写 `HostCore.h`**

```cpp
#pragma once
// 20260913 ZJH 宿主核心：**活在 DLL 自己那条 Qt 线程上**的那一半。
// 它持有应用实例与整套内核；HostApi 的每个导出函数把调用编组过来再同步等结果。
//
// 【为什么要自己的线程】内核建在 WorkerHost / QTimer / 信号槽上，全都要事件循环。
// 上位机（C# WinForms）自己的消息循环不是 Qt 的，指望不上，只能自己起一条。
#include <QString>
#include <memory>

class QGuiApplication;

namespace quartz::vision { class ToolRegistry; class PluginHost; class Solution; }
namespace quartz::app    { class SolutionAssembler; }

namespace quartz::host {

class HostCore {
public:
    HostCore();
    ~HostCore();
    HostCore(const HostCore&) = delete;
    HostCore& operator=(const HostCore&) = delete;

    // 20260913 ZJH 起线程、在那条线程上建应用实例与内核，等它就绪后返回。
    // 失败时 pErr 给出人读的原因
    bool start(const QString& strRoot, QString* pErr);
    // 20260913 ZJH **同步**停：等 Qt 线程真正退出才返回。不等的话上位机卸载 DLL 时线程还在跑，必崩
    void stop();

    // 20260913 ZJH 把一件事编组到 Qt 线程上执行并等它做完。所有动词都经它。
    // 返回 false 表示线程没在跑（fn 未被执行）
    bool invokeSync(const std::function<void()>& fn);

private:
    struct Impl;
    std::unique_ptr<Impl> m_pImpl;
};

}   // namespace quartz::host
```

- [x] **Step 5：写 `HostCore.cpp`**

要点，逐条照做：

1. `Impl` 持 `std::thread`（不用 `QThread`——建 `QGuiApplication` 必须在那条线程的栈上，用裸线程最直接）、`QGuiApplication*`、`ToolRegistry`、`PluginHost`、`SolutionAssembler`、以及一个 `std::promise<bool>` 用于「就绪或失败」的握手。
2. **线程函数的顺序**（照 `HeadlessRunner::run` 的既有序列，逐条对齐，别自创）：
   `Paths::setRoot` → `ensureDir(logs)` → `CrashGuard::install` → `Logger::instance().start` → `Watchdog::instance().start(500)` → `HalconEngine::init` → `PluginHost::loadAll(Paths::pluginsTools(), registry)` → `CameraPluginHost::loadAll(Paths::pluginsCameras())`。
   **在 `Paths::setRoot` 之前**先建 `QGuiApplication`（`Paths` 缺省要用 `applicationDirPath()`）。
3. **建 `QGuiApplication` 之前设 `QT_QPA_PLATFORM=offscreen`**：`qputenv("QT_QPA_PLATFORM", "offscreen")`。DLL 里没有窗口，但烧叠加图的文字要字体数据库，而字体数据库要平台插件。**缺 `qoffscreen.dll` 时进程会在构造处静默挂死**（无错误、无日志，见 CLAUDE.md 陷阱 #8）——所以 Task 8 的部署步骤必须拷它。
4. `argc/argv` 用静态的 `static int s_argc = 1; static char s_arg0[] = "quartz_host"; static char* s_argv[] = {s_arg0, nullptr};`——`QGuiApplication` 要求 argc 是左值且活得比它久。
5. 握手：线程里把成功或失败连同原因塞进 promise；`start()` 等 future（上限 30 s），拿到失败就 join 线程并返回 false。
6. `invokeSync`：`QMetaObject::invokeMethod(pContextObject, fn, Qt::BlockingQueuedConnection)`。`pContextObject` 是线程里建的一个普通 `QObject`。**调用方绝不能是 Qt 线程自己**（会死锁），本设计里调用方永远是上位机线程，安全。
7. `stop()`：`invokeSync` 一件「停装配器」的事 → `QCoreApplication::quit()` → `join()` → `shutdownFoundation()`。幂等。

- [x] **Step 6：写 `HostApi.cpp`（本任务只实现三个函数）**

```cpp
// 20260913 ZJH 导出层：校验参数 → 编组到 Qt 线程 → catch(...) 兜底。
// **异常绝不越过 C ABI 边界**——那是未定义行为
#define QUARTZ_HOST_BUILDING
#include "quartz_host.h"
#include "HostCore.h"
#include <QCoreApplication>
#include <QByteArray>

namespace {

// 20260913 ZJH 所有字符串出参共用这一份：恒返回所需字节数（含结尾 0），
// 缓冲不够时**一个字节都不写**。写成一个函数，免得十几个出口各写一遍、其中一处写漏
int writeUtf8(const QByteArray& utf8, char* buf, int cap) {
    const int nNeed = utf8.size() + 1;
    if (!buf || cap < nNeed) return nNeed;   // 不够：不写，仍报所需
    std::memcpy(buf, utf8.constData(), utf8.size());
    buf[utf8.size()] = '\0';
    return nNeed;
}

void writeErr(char* err, int errcap, const QString& strMsg) {
    if (err && errcap > 0) writeUtf8(strMsg.toUtf8().left(errcap - 1), err, errcap);
}

}   // namespace

struct QzInstance_ {
    quartz::host::HostCore core;
};

extern "C" {

QZ_API int qz_version(char* buf, int cap) {
    try {
        return writeUtf8(QByteArrayLiteral("Quartz Host API 0.1"), buf, cap);
    } catch (...) { return QZ_ERR_INTERNAL; }
}

QZ_API QzInstance* qz_create(const char* root_utf8, char* err, int errcap) {
    try {
        // 20260913 ZJH 一个进程只能有一个 Qt 应用实例。上位机自己是 Qt 程序时必须明确拒绝
        if (QCoreApplication::instance() != nullptr) {
            writeErr(err, errcap, QStringLiteral("本进程已存在 Qt 应用实例，无法在同一进程内加载 Quartz；"
                                                 "请改用独立进程形态"));
            return nullptr;
        }
        auto p = std::make_unique<QzInstance_>();
        QString strErr;
        const QString strRoot = root_utf8 ? QString::fromUtf8(root_utf8) : QString();
        if (!p->core.start(strRoot, &strErr)) { writeErr(err, errcap, strErr); return nullptr; }
        return p.release();
    } catch (...) { writeErr(err, errcap, QStringLiteral("内部异常")); return nullptr; }
}

QZ_API void qz_destroy(QzInstance* h) {
    try {
        if (!h) return;
        h->core.stop();     // 同步等线程退出
        delete h;
    } catch (...) { /* 析构路径不抛 */ }
}

}   // extern "C"
```

- [x] **Step 7：写 `src/11宿主/CMakeLists.txt`**

```cmake
# 20260913 ZJH 宿主接口（设计 §2）。产出 quartz_host.dll（C ABI）与 quartz_host_probe.exe。
# Qt6::Gui 是 QPainter 与字体数据库要的；本 DLL 不建窗口，走 offscreen 平台插件
find_package(Qt6 REQUIRED COMPONENTS Gui)

add_library(quartz_host SHARED
    quartz_host.h
    HostApi.cpp
    HostCore.h
    HostCore.cpp
)
target_include_directories(quartz_host PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(quartz_host PRIVATE ${CMAKE_SOURCE_DIR}/src/10应用)
target_link_libraries(quartz_host PRIVATE quartz_vision quartz_comm Qt6::Core Qt6::Gui)
target_compile_definitions(quartz_host PRIVATE QUARTZ_HOST_BUILDING)
set_target_properties(quartz_host PROPERTIES PREFIX "")
```

`SolutionAssembler.cpp` 属 `quartz` 可执行目标、没有独立库可链，与 `src/tests` 的既有做法一致：把那一个源文件也编进本库。在 `add_library` 的源文件表里加一行 `${CMAKE_SOURCE_DIR}/src/10应用/SolutionAssembler.cpp`。

- [x] **Step 8：接进根 `CMakeLists.txt`**

在 `add_subdirectory(src/09界面)` 与 `add_subdirectory(src/10应用)` 之间加：

```cmake
# 20260913 ZJH 宿主接口：C ABI 的 DLL，供上位机加载。排在应用之前——它编入 SolutionAssembler.cpp
add_subdirectory(src/11宿主)
```

**两条相邻行都是已提交的**，所以这一处新增在零上下文下自成一个 hunk，与别的会话切得开。

- [x] **Step 9：接进 `src/tests/CMakeLists.txt`**

源文件表加 `TestHostApi.cpp`；`target_link_libraries` 加 `quartz_host`；末尾加 `add_dependencies(quartz_tests quartz_host)`。

- [x] **Step 10：重新 configure 并跑用例**

```powershell
cmake --preset vs2026
.\scripts\run_tests.ps1 -SourceFilter "*TestHostApi.cpp"
```

期望：`RESULT total=2 passed=2 failed=0`。

- [x] **Step 11：提交**

```bash
git add src/11宿主 src/tests/TestHostApi.cpp CMakeLists.txt src/tests/CMakeLists.txt
git commit -m "feat(host): 宿主接口骨架——C 头、Qt 线程与生命周期"
```

---

## Task 2：探针程序、方案与启停

**Files:**
- Create: `src/11宿主/probe/main.cpp`
- Modify: `src/11宿主/CMakeLists.txt`、`src/11宿主/HostCore.h/.cpp`、`src/11宿主/HostApi.cpp`、`src/tests/TestHostApi.cpp`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1 的 `HostCore::invokeSync`、`quartz_host.h`
- Produces: `qz_open_recipe` / `qz_recipe_path` / `qz_station_names` / `qz_start` / `qz_stop` / `qz_running` 的实现；`quartz_host_probe.exe`，命令行 `probe <root> <recipe.json> <动作…>`，每个动作打一行 `KEY=VALUE`

- [x] **Step 1：写探针程序 `src/11宿主/probe/main.cpp`**

它**同时是交付给客户的 C++ 示例**，所以要写得像示例：显式检查每个返回值、注释说明为什么这么调。

```cpp
// 20260913 ZJH quartz_host_probe：宿主接口的 C++ 示例，同时是自动化用例的载体。
// 用法：quartz_host_probe <root> <recipe.json> [--trigger N] [--image] [--param s/n/k=v]
// 每个动作打一行 KEY=VALUE 到 stdout，供 TestHostApi.cpp 断言。
//
// **本程序有意不创建任何 Qt 对象**——它模拟的是真实上位机：一个不知道 Qt 存在的宿主。
#include "quartz_host.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
// 20260913 ZJH 字符串出参的标准用法：先 cap=0 探长度，再按长度取。
// 这是本接口所有字符串函数的通用套路，客户照抄即可
std::string getStr(int (*fn)(QzInstance*, char*, int), QzInstance* h) {
    const int nNeed = fn(h, nullptr, 0);
    if (nNeed <= 0) return std::string();
    std::vector<char> buf(static_cast<size_t>(nNeed));
    if (fn(h, buf.data(), nNeed) != nNeed) return std::string();
    return std::string(buf.data());
}
}   // namespace

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("usage: probe <root> <recipe.json> [...]\n"); return 2; }

    char err[1024] = {0};
    QzInstance* h = qz_create(argv[1], err, sizeof(err));
    if (!h) { std::printf("CREATE=fail %s\n", err); return 3; }
    std::printf("CREATE=ok\n");
    std::printf("VERSION=%s\n", getStr(qz_version_shim, h).c_str());

    if (qz_open_recipe(h, argv[2], err, sizeof(err)) != QZ_OK) {
        std::printf("OPEN=fail %s\n", err);
        qz_destroy(h);
        return 4;
    }
    std::printf("OPEN=ok\n");
    std::printf("STATIONS=%s\n", getStr(qz_station_names, h).c_str());

    if (qz_start(h, err, sizeof(err)) != QZ_OK) {
        std::printf("START=fail %s\n", err);
        qz_destroy(h);
        return 5;
    }
    std::printf("START=ok RUNNING=%d\n", qz_running(h));

    /* 后续任务在这里追加 --trigger / --image / --param 的处理 */

    qz_stop(h);
    std::printf("STOP=ok RUNNING=%d\n", qz_running(h));
    qz_destroy(h);
    std::printf("DESTROY=ok\n");
    return 0;
}
```

`qz_version` 的签名是 `(char*, int)` 而不是 `(QzInstance*, char*, int)`，与 `getStr` 的函数指针类型不符。**实现时把 `getStr` 拆成两个重载**（一个收 `QzInstance*`、一个不收），不要为了凑模板去改 `qz_version` 的签名——版本号在 create 之前就该问得到。

- [x] **Step 2：写失败用例（追加到 `TestHostApi.cpp`）**

```cpp
#include <QDir>
#include <QProcess>
#include <QUuid>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

QString probeExe() { return QCoreApplication::applicationDirPath() + QStringLiteral("/quartz_host_probe.exe"); }

// 20260913 ZJH 造一个临时根目录：plugins/ 从测试目录软链不方便，直接把 root 指向测试目录本身，
// 这样 Paths::pluginsTools() 正好指到已经建好的 plugins/tools
QString testRoot() { return QCoreApplication::applicationDirPath(); }

// 20260913 ZJH 造一个**只有一个模板节点、不需要相机**的最小方案：Task 2 只验方案与启停，
// 不该被相机或图像源的行为牵扯。文件落到临时目录，用完删
QString writeMinimalRecipe(const QString& strDir) {
    QJsonObject node;
    node.insert(QStringLiteral("name"), QStringLiteral("模板"));
    node.insert(QStringLiteral("type"), QStringLiteral("Template"));
    QJsonObject flow;
    flow.insert(QStringLiteral("nodes"), QJsonArray{node});
    QJsonObject station;
    station.insert(QStringLiteral("name"), QStringLiteral("工位1"));
    station.insert(QStringLiteral("trigger"), QStringLiteral("Software"));
    station.insert(QStringLiteral("flow"), flow);
    QJsonObject sol;
    sol.insert(QStringLiteral("name"), QStringLiteral("probe"));
    sol.insert(QStringLiteral("stations"), QJsonArray{station});

    const QString strPath = strDir + QStringLiteral("/probe.json");
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(sol).toJson());
    return strPath;
}

struct Run { int nExit = -1; QString strOut; };
Run runProbe(const QStringList& args) {
    QProcess proc;
    proc.setProgram(probeExe());
    proc.setArguments(args);
    proc.start();
    Run r;
    if (!proc.waitForStarted(5000) || !proc.waitForFinished(60000)) return r;
    r.nExit = proc.exitCode();
    r.strOut = QString::fromUtf8(proc.readAllStandardOutput());
    return r;
}

}   // namespace

TEST_CASE("宿主接口：探针子进程能创建、开方案、启停") {
    REQUIRE(QFile::exists(probeExe()));
    const QString strDir = QDir::tempPath() + QStringLiteral("/qz_host_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    const QString strRecipe = writeMinimalRecipe(strDir);

    const Run r = runProbe({testRoot(), strRecipe});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains(QStringLiteral("CREATE=ok")));
    CHECK(r.strOut.contains(QStringLiteral("OPEN=ok")));
    CHECK(r.strOut.contains(QString::fromUtf8("STATIONS=工位1")));
    CHECK(r.strOut.contains(QStringLiteral("START=ok RUNNING=1")));
    CHECK(r.strOut.contains(QStringLiteral("STOP=ok RUNNING=0")));
    CHECK(r.strOut.contains(QStringLiteral("DESTROY=ok")));

    QDir(strDir).removeRecursively();
}

TEST_CASE("宿主接口：坏方案路径要失败并给出原因") {
    REQUIRE(QFile::exists(probeExe()));
    const Run r = runProbe({testRoot(), QStringLiteral("Z:/no/such/recipe.json")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 4);
    CHECK(r.strOut.contains(QStringLiteral("OPEN=fail")));
}
```

- [x] **Step 3：跑用例确认失败**（探针还不存在）

- [x] **Step 4：在 `HostCore` 上加四个动词**

`openRecipe(path, pErr)` / `recipePath()` / `stationNames()` / `startAll(pErr)` / `stopAll()` / `isRunning()`。
`openRecipe` 的内部顺序照 `HeadlessRunner::run` 的既有序列：`Solution::load` → `SolutionAssembler::build` → `bindSolution` → `setPublisher`。
**`build` 之前若已 `startAll`，先 `stopAll`**——换型就是这条路径。

- [x] **Step 5：在 `HostApi.cpp` 实现六个导出函数**，每个都 `catch (...)` 兜底、经 `invokeSync` 编组。

- [x] **Step 6：`CMakeLists.txt` 加探针目标**

```cmake
add_executable(quartz_host_probe probe/main.cpp)
target_link_libraries(quartz_host_probe PRIVATE quartz_host)
set_target_properties(quartz_host_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>")
```

`src/tests/CMakeLists.txt` 加 `add_dependencies(quartz_tests quartz_host_probe)`。

- [x] **Step 7：跑用例确认通过**，期望 4 条。

- [x] **Step 8：提交**

```bash
git add src/11宿主 src/tests/TestHostApi.cpp src/tests/CMakeLists.txt
git commit -m "feat(host): 探针程序与方案启停，正常路径走子进程验证"
```

---

## Task 3：触发与结果拉取

**Files:**
- Create: `src/11宿主/HostResultQueue.h`、`src/11宿主/HostResultQueue.cpp`
- Modify: `src/11宿主/HostCore.h/.cpp`、`HostApi.cpp`、`probe/main.cpp`、`CMakeLists.txt`、`src/tests/TestHostApi.cpp`

**Interfaces:**
- Consumes: Task 2 的 `HostCore` 动词
- Produces:

```cpp
namespace quartz::host {
// 20260913 ZJH 定长结果队列。每条持一个 FramePtr——**等于钉住一块帧池块**，
// 而帧池是定长的（架构线 HC1 的 poolBlocksFor 是唯一口径）。满了丢最旧：
// 保证采集侧不被饿死，代价是丢结果。上位机应当尽快 release
class HostResultQueue {
public:
    struct Entry {
        long long                              nRunId = 0;
        quartz::vision::RunRecord              record;    // 值拷贝（含检查项）
        std::shared_ptr<const QImage>          pDisplay;  // 烧过才有，见 Task 5
    };
    explicit HostResultQueue(int nCapacity = 4);
    long long push(const quartz::vision::RunRecord& rec);   // 返回新 run_id
    bool      popFront(Entry* pOut);                        // 取走队首
    Entry*    find(long long nRunId);                       // 已 pop 但未 release 的那些
    void      release(long long nRunId);
    int       liveCount() const;
};
}
```

- [x] **Step 1：写失败用例（追加到 `TestHostApi.cpp`）**

```cpp
TEST_CASE("宿主接口：触发后能拉到结果与检查项") {
    REQUIRE(QFile::exists(probeExe()));
    const QString strDir = QDir::tempPath() + QStringLiteral("/qz_host_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    const QString strRecipe = writeMinimalRecipe(strDir);

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--trigger"), QStringLiteral("3")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    // 20260913 ZJH 三次触发要拿到三条结果，run_id 严格递增
    CHECK(r.strOut.count(QStringLiteral("RESULT=")) == 3);
    CHECK(r.strOut.contains(QString::fromUtf8("station=工位1")));
}

TEST_CASE("宿主接口：队列满时丢最旧，且帧池不被耗尽") {
    // 20260913 ZJH 容量 4 的队列连续触发 8 次只 poll 一次：拿到的应当是第 5 条
    //（最旧的四条已被挤掉），而且**之后还能继续出图**——这一条照的是「上位机不 release
    // 也不会把采集侧饿死」，那正是丢最旧策略存在的理由
    REQUIRE(QFile::exists(probeExe()));
    const QString strDir = QDir::tempPath() + QStringLiteral("/qz_host_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    const QString strRecipe = writeMinimalRecipe(strDir);

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--flood"), QStringLiteral("8")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains(QStringLiteral("FLOOD_FIRST_SEQ=5")));   // 前四条被挤掉
    CHECK(r.strOut.contains(QStringLiteral("FLOOD_AFTER=ok")));      // 之后仍能触发并拿到结果
}
```

- [x] **Step 2：跑用例确认失败** → **Step 3：实现 `HostResultQueue`** → **Step 4：`HostCore` 的发布回调入队** → **Step 5：`HostApi` 实现三个函数** → **Step 6：探针加 `--trigger` / `--flood`** → **Step 7：确认通过**

发布回调要点：`SolutionAssembler::setPublisher` 的回调**在工位线程上执行**，`HostResultQueue` 必须自己加锁。回调里**只做入队**，绝不做烧图或拷像素——那会拖慢工位线程。

- [x] **Step 8：提交**

```bash
git add src/11宿主 src/tests/TestHostApi.cpp
git commit -m "feat(host): 结果队列与拉模式取结果，满时丢最旧"
```

---

## Task 4：图像——原图

**Files:**
- Create: `src/11宿主/HostImage.h`、`src/11宿主/HostImage.cpp`
- Modify: `HostApi.cpp`、`probe/main.cpp`、`CMakeLists.txt`、`src/tests/TestHostApi.cpp`

**Interfaces:**
- Produces:

```cpp
namespace quartz::host {
// 20260913 ZJH 从 HALCON 图取裸像素。用 GetImagePointer1Rect 而不是 GetImagePointer1：
// 定义域被裁过的图前者给的是**有效矩形**内的指针与真实行间距，后者的语义在那种图上不明确。
// 界面线的 ImagePyramid.cpp 对同一件事有更详细的注释，那边是权威说明
struct RawImageView {
    const unsigned char* pData = nullptr;
    int nWidth = 0, nHeight = 0, nChannels = 0, nStride = 0;
};
// 20260913 ZJH 返回的视图只在 hoImage 活着期间有效
bool describeImage(const HalconCpp::HImage& hoImage, RawImageView* pOut, QString* pErr);
// 20260913 ZJH 按行拷出（源可能有行间距填充，目标是紧凑排列）
bool copyImage(const RawImageView& view, unsigned char* pBuf, int nCap, QString* pErr);
}
```

- [x] **Step 1：写失败用例**

```cpp
TEST_CASE("宿主接口：取原图，尺寸与像素对得上") {
    // 20260913 ZJH 用**文件夹回放**方案：图像内容是已知的，可以断言具体像素值。
    // 模板节点那条方案没有真图，验不了这一条
    REQUIRE(QFile::exists(probeExe()));
    const QString strDir = QDir::tempPath() + QStringLiteral("/qz_host_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    const QString strRecipe = writeFolderRecipe(strDir, 64, 48);   // 见下

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--trigger"), QStringLiteral("1"),
                            QStringLiteral("--image"), QStringLiteral("raw")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains(QStringLiteral("IMAGE_RAW=64x48x1")));
    // 20260913 ZJH 断言拷出的字节数与 info 报的一致——两者不一致意味着行间距处理错了，
    // 而那种错在小图上看不出来、在大图上会花屏
    CHECK(r.strOut.contains(QStringLiteral("IMAGE_RAW_COPIED=3072")));
}

TEST_CASE("宿主接口：release 之后再取图返回 NOT_FOUND 而不是崩") {
    REQUIRE(QFile::exists(probeExe()));
    const QString strDir = QDir::tempPath() + QStringLiteral("/qz_host_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    const QString strRecipe = writeFolderRecipe(strDir, 64, 48);
    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--trigger"), QStringLiteral("1"),
                            QStringLiteral("--use-after-release")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains(QStringLiteral("AFTER_RELEASE=-4")));   // QZ_ERR_NOT_FOUND
}
```

`writeFolderRecipe(dir, w, h)`：在 `dir/images/` 里用 HALCON 生成一张 `w×h` 的灰度图存成 png，再写一个 `ImageSource` 节点、`source=folder` 指向它的方案。**实现这个辅助函数时先 Read `src/06检测工具/01图像源/ImageSourceParams.h`** 确认键名，不要凭记忆写。

- [x] **Step 2：跑用例确认失败** → **Step 3：实现 `HostImage`** → **Step 4：`HostApi` 实现两个函数（kind 只支持 RAW）** → **Step 5：探针加 `--image raw` 与 `--use-after-release`** → **Step 6：确认通过**

- [x] **Step 7：提交**

```bash
git add src/11宿主 src/tests/TestHostApi.cpp
git commit -m "feat(host): 取原图裸像素，按行拷出处理行间距"
```

---

## Task 5：图像——烧好叠加的显示图

**Files:**
- Create: `src/11宿主/OverlayPainter.h`、`src/11宿主/OverlayPainter.cpp`、`src/tests/TestOverlayPainter.cpp`
- Modify: `HostApi.cpp`、`HostCore.cpp`、`probe/main.cpp`、`CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces:

```cpp
namespace quartz::host {
// 20260913 ZJH 把叠加图元烧进一张 RGB888。底图先由灰度/彩色原图转成 RGB，再用 QPainter 画。
// 语义色映射：Ok → 绿、Ng → 红、Info → 青，与界面保持一致
QImage bakeOverlay(const RawImageView& base, const QVector<abi::OverlayItem>& overlays);
}
```

- [x] **Step 1：写失败用例 `src/tests/TestOverlayPainter.cpp`**

```cpp
// 20260913 ZJH 烧叠加图的纯逻辑。源文件直接编进测试目标（照 SolutionAssembler.cpp 的既有做法），
// 不经过 DLL——这一层不需要 Qt 应用实例就能测形状。
// **文字不在这里测**：drawText 要字体数据库、要 QGuiApplication，本测试进程只有 QCoreApplication；
// 文字由探针子进程覆盖（它内部的 DLL 有 QGuiApplication）
#include <doctest/doctest.h>
#include "OverlayPainter.h"

TEST_CASE("烧叠加图：画过的地方变了，没画的地方逐字节未变") {
    // 20260913 ZJH 造一张 64×64 全黑灰度底图
    std::vector<unsigned char> pixels(64 * 64, 0);
    quartz::host::RawImageView base;
    base.pData = pixels.data();
    base.nWidth = 64; base.nHeight = 64; base.nChannels = 1; base.nStride = 64;

    quartz::abi::OverlayItem circle;
    circle.kind = quartz::abi::OverlayKind::Circle;
    circle.color = quartz::abi::OverlayColor::Ok;
    circle.dRow = 32; circle.dCol = 32; circle.dRadius = 20;

    const QImage img = quartz::host::bakeOverlay(base, {circle});
    REQUIRE(img.width() == 64);
    REQUIRE(img.height() == 64);
    REQUIRE(img.format() == QImage::Format_RGB888);

    // 20260913 ZJH 圆周上（行 32、列 12 附近）应当被画到
    bool bTouched = false;
    for (int c = 10; c <= 14 && !bTouched; ++c) {
        if (img.pixel(c, 32) != qRgb(0, 0, 0)) bTouched = true;
    }
    CHECK(bTouched);

    // 20260913 ZJH 远离圆周的角落必须**逐字节未变**。只断言「画了东西」照不出画错位置——
    // 一个画在错误坐标上的圆同样能让上面那条过
    CHECK(img.pixel(1, 1) == qRgb(0, 0, 0));
    CHECK(img.pixel(62, 62) == qRgb(0, 0, 0));
    CHECK(img.pixel(32, 32) == qRgb(0, 0, 0));   // 圆心不该被填充（只描边）
}

TEST_CASE("烧叠加图：三种语义色互不相同") {
    std::vector<unsigned char> pixels(32 * 32, 0);
    quartz::host::RawImageView base;
    base.pData = pixels.data();
    base.nWidth = 32; base.nHeight = 32; base.nChannels = 1; base.nStride = 32;

    auto lineOf = [](quartz::abi::OverlayColor c) {
        quartz::abi::OverlayItem it;
        it.kind = quartz::abi::OverlayKind::Polyline;
        it.color = c;
        it.pts = {QPointF(0, 16), QPointF(31, 16)};
        return it;
    };
    const QRgb ok   = quartz::host::bakeOverlay(base, {lineOf(quartz::abi::OverlayColor::Ok)}).pixel(16, 16);
    const QRgb ng   = quartz::host::bakeOverlay(base, {lineOf(quartz::abi::OverlayColor::Ng)}).pixel(16, 16);
    const QRgb info = quartz::host::bakeOverlay(base, {lineOf(quartz::abi::OverlayColor::Info)}).pixel(16, 16);
    CHECK(ok != ng);
    CHECK(ok != info);
    CHECK(ng != info);
}
```

- [x] **Step 2：跑用例确认失败** → **Step 3：实现 `OverlayPainter`** → **Step 4：`HostApi` 的 `kind = QZ_IMAGE_DISPLAY` 分支**

烧图**推迟到 `qz_image_info` 首次被问 display 档时**才做，做完缓存在该 `run_id` 的 `Entry::pDisplay` 上。理由：上位机很可能只在界面可见时取图，每帧都烧是白烧 CPU。

- [x] **Step 5：探针加 `--image display`；用例断言显示图是 `64x48x3`**

- [x] **Step 6：确认通过** → **Step 7：提交**

```bash
git add src/11宿主 src/tests/TestOverlayPainter.cpp src/tests/TestHostApi.cpp src/tests/CMakeLists.txt
git commit -m "feat(host): 烧好叠加的显示图，按需生成并缓存"
```

---

## Task 6：在线改参

**Files:** Modify `HostCore.h/.cpp`、`HostApi.cpp`、`probe/main.cpp`、`src/tests/TestHostApi.cpp`

**Interfaces:**
- Consumes: `quartz::vision::Solution::setParam(station, node, key, QVariant, registry, pErr, pCorrections)`

- [x] **Step 1：写失败用例**

```cpp
TEST_CASE("宿主接口：改判定上下限后，下一轮结果的 ok 随之变化") {
    // 20260913 ZJH 这一条走的是完整的 setParam 热更新链（校验 → 回显修正 → 入队 → 下一轮生效），
    // 不是只把值存起来。断言 ok 真的翻了，而不是「set 返回了 0」
    REQUIRE(QFile::exists(probeExe()));
    const QString strDir = QDir::tempPath() + QStringLiteral("/qz_host_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    const QString strRecipe = writeJudgeRecipe(strDir);   // 模板节点 + 判定节点，限值可改

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--param-flip")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains(QStringLiteral("OK_BEFORE=1")));
    CHECK(r.strOut.contains(QStringLiteral("OK_AFTER=0")));
}

TEST_CASE("宿主接口：改不存在的节点或参数键返回 NOT_FOUND") {
    REQUIRE(QFile::exists(probeExe()));
    const QString strDir = QDir::tempPath() + QStringLiteral("/qz_host_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    const QString strRecipe = writeMinimalRecipe(strDir);
    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--param-bad")});
    INFO(r.strOut.toStdString());
    CHECK(r.strOut.contains(QStringLiteral("PARAM_BAD_NODE=-4")));
    CHECK(r.strOut.contains(QStringLiteral("PARAM_BAD_KEY=-4")));
}
```

`writeJudgeRecipe` 造一个模板节点加一个判定节点的方案，判定的某条规则限值使得初始为 ok。**写它之前先 Read `src/06检测工具/06判定/JudgeParams.h`** 确认四槽规则的键名（`rule1Left` / `rule1Min` 之类），不要凭记忆写。

- [x] **Step 2：确认失败** → **Step 3：实现两个函数** → **Step 4：探针加两个动作** → **Step 5：确认通过** → **Step 6：提交**

值从字符串转 `QVariant`：直接 `QVariant(QString)` 交给 `setParam`，内核的 `ParamSet::validate` 会按 `ParamSpec` 的类型转换与钳制。**不要自己按类型分支去转**——那等于把内核的校验逻辑抄一遍，两份迟早不一致。

---

## Task 7：C# 包装与示例

**Files:** Create `src/11宿主/csharp/QuartzHost.cs`、`src/11宿主/csharp/Sample/Program.cs`、`src/11宿主/csharp/Sample/Sample.csproj`

- [x] **Step 1：写 `QuartzHost.cs`**

要点：

1. `[DllImport("quartz_host.dll", CallingConvention = CallingConvention.Cdecl)]`，字符串参数用 `byte[]`（自己 `Encoding.UTF8.GetBytes` 并补 0），**不要用 `string` + `CharSet.Ansi`**——那会按 ANSI 代码页转，中文工位名直接乱码。
2. 三个 POD 用 `[StructLayout(LayoutKind.Sequential)]`，定长字符数组用 `[MarshalAs(UnmanagedType.ByValArray, SizeConst = 64)] public byte[] station;`，再自己 `Encoding.UTF8.GetString` 到第一个 0 为止。
3. 类 `QuartzHost : IDisposable`，`Dispose` 里调 `qz_destroy`。
4. `GetDisplayImage(long runId, ...)`：调 `qz_image_info` 拿尺寸 → 分配 `byte[]` → `qz_image_copy`。

> **执行更正（2026-09-13）**：本条原写「Task 5 先出 RGB888，到这里发现 GDI+ 的 `Format24bppRgb` 其实是 BGR 序，再回头改 `OverlayPainter` 的输出格式并同步改 Task 5 的用例与头注释」。既然在 Task 5 就已经知道这件事，那次返工**已经提前做掉**，做法与原设想不同：绘制层仍产自然的 `Format_RGB888`（好读好测），色序转换收在 `qz_image_copy` 的显示图分支里一次做完。`quartz_host.h` 已写明两档色序——`QZ_IMAGE_RAW` 保持相机原序（保真），`QZ_IMAGE_DISPLAY` 恒 BGR（能直接贴）。所以本任务**不需要**再动 C++ 侧任何一行，C# 侧也不需要交换 R 与 B。

- [x] **Step 2：写最小示例 `Sample/Program.cs`**：控制台程序，打开方案 → 启动 → 触发 3 次 → 打印每次的 ok 与检查项 → 把显示图存成 png → 停止。

- [x] **Step 3：人工验收**：在装了 .NET SDK 的机器上 `dotnet run`，确认能跑通。**C# 工程不进 CMake 构建**（CI 里没有 .NET），只作为交付物随源码走。

- [x] **Step 4：提交**

---

## Task 8：部署、文档、闸门与验收记录

**Files:** Modify `src/11宿主/CMakeLists.txt`；Create `docs/SDK.md`、`docs/验收记录-HostApi.md`；Modify `DEVLOG.md`

- [x] **Step 1：部署 `qoffscreen.dll` 与 Qt DLL**

```cmake
# 20260913 ZJH 平台插件必须随 DLL 部署。**缺它时进程会在构造 QGuiApplication 处静默挂死**——
# 无错误、无日志、无栈（CLAUDE.md 陷阱 #8，本仓库踩过）。这是本模块最容易漏且最难查的一处
add_custom_command(TARGET quartz_host POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:quartz_host>/platforms
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>
        $<TARGET_FILE_DIR:quartz_host>/platforms)
add_custom_command(TARGET quartz_host POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Gui> $<TARGET_FILE_DIR:quartz_host>)
```

若 `Qt6::QOffscreenIntegrationPlugin` 这个导入目标不存在（Qt 版本差异），改为从 `${Qt6_DIR}/../../../plugins/platforms/qoffscreen*.dll` 直接拷，并在注释里写明为什么。

- [x] **Step 2：写 `docs/SDK.md`**

必须包含：第一页写清**三条硬约束**（x64、HALCON 运行时、DLL 与 Quartz 界面是两个独立实例且不能共用相机）；依赖清单与部署清单；三条通用约定（返回值、字符串出参、图像拷贝）；一张动词表；**「上位机应当尽快 `qz_release_result`」**及其理由（每条结果钉住一块帧池块，队列满了丢最旧）；C++ 与 C# 各一段最小示例。

- [x] **Step 3：跑四道闸门**

```powershell
cmake --build --preset debug 2>&1 | Select-String -Pattern "warning|error"
.\scripts\run_tests.ps1
.\build\Debug\quartz.exe --headless --solution recipes\default.json --frames 20 --fps 20
```

零警告；全量只增不减；`pass=20 result=ok`；GUI 冒烟 12 s `ExitCode=0` 且 0 条 `[ERROR]`。

- [x] **Step 4：在干净工作树里从 HEAD 复验**

这一步**不能省**。上一个切片就是因为只在有别人未提交改动的工作区里验过，推了四处贴错位置的损坏上 main。

- [x] **Step 5：写 `docs/验收记录-HostApi.md`**（结果一览、裁定、缺陷、人工验收清单、遗留）与 `DEVLOG.md`，各自单独提交。

---

## 自审记录

**规格覆盖核对**

| 设计文档节 | 落在 |
|---|---|
| §0 定位裁定 | 计划头部与 `docs/SDK.md` |
| §1 四项决策 | Task 1（D1 进程无关的 C ABI）、Task 6（D2 改参）、Task 4/5（D3 两种图）、Task 7（D4 C#） |
| §2.1 文件结构 | Task 1–7 逐个落 |
| §2.2 依赖与约束 | Task 1 Step 7、Task 8 Step 1/2 |
| §3.1 三条约定 | Task 1 的 `quartz_host.h` 与 `writeUtf8` |
| §3.2 动词 | Task 1（生命周期）、2（方案启停）、3（结果）、4/5（图像）、6（改参） |
| §3.3 四个判断 | ① Task 4 的拷贝语义；② Task 3 的拉模式；③ Task 6 的字符串传参；④ Task 3 的定长队列 |
| §4 数据流 | Task 3 Step 4（回调只入队）、Task 5 Step 4（烧图推迟） |
| §5 错误处理 | Task 1（Qt 实例、缓冲）、2（坏方案）、3（未 start）、4（release 后取图）、6（键不存在） |
| §6 风险 R1–R5 | R1 Task 1 用例；R2 Task 8 Step 1；R3/R4 `docs/SDK.md`；R5 Task 1 的 `stop()` 同步等 |
| §7 判据 1–8 | 1→Task 2/3/4；2→Task 1；3→Task 4；4→Task 3；5→Task 5；6→Task 6；7→Task 1；8→Task 7 |
| §8 不在本切片 | 计划中无对应任务，正确 |
| §9 跨会话边界 | Task 1 Step 8/9 的插入位置说明 |

无遗漏。

**类型一致性核对**：`QzInstance` / `QzResult` / `QzItem` / `QzImage` 在 Task 1 定义，后续任务只用不改；`RawImageView` 在 Task 4 定义、Task 5 的 `bakeOverlay` 消费；`HostResultQueue::Entry::pDisplay` 在 Task 3 声明、Task 5 填充；`HostCore::invokeSync` 在 Task 1 定义、Task 2 起全用它。

**执行时会撞上的三处，撞上就停下报告，别自行绕开**

1. **`bakeOverlay` 的输出格式**：Task 5 先写 `Format_RGB888`，Task 7 Step 1 发现 GDI+ 要 BGR 后改成 `Format_BGR888`，并要回头同步 Task 5 的用例与 C 头注释。**这是计划里有意留的一次返工**——把它写明，好过让实现者在 Task 7 才发现并偷偷改掉前面的用例。
2. **`writeFolderRecipe` / `writeJudgeRecipe` 的 JSON 键名**：必须先 Read `ImageSourceParams.h` 与 `JudgeParams.h` 确认，不要凭记忆写（项目规约第 7 条）。
3. **`Qt6::QOffscreenIntegrationPlugin` 导入目标可能不存在**：见 Task 8 Step 1 的替代写法。
