# Quartz S0-a 工程底座（骨架、队列与池）实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 建起 Quartz 的 CMake 骨架与 doctest 测试框架，并交付工程底座里不依赖线程宿主的六个件：单调时钟、路径、SPSC 无锁环形队列、有界阻塞队列、对象池、固定块内存池。

**Architecture:** 全部代码进 `src/00工程底座/`，编成静态库 `quartz_foundation`（只依赖 C++20 与 QtCore，不认识 HALCON 与 OpenCV）。测试进 `src/tests/`，编成 `quartz_tests.exe`。每个件先写失败测试，再写最小实现，再跑绿，再提交。

**Tech Stack:** C++20、MSVC（Visual Studio 18 2026）、CMake 4.2.3 与 presets、Qt 6.10.1 msvc2022_64（Core）、doctest（vcpkg x64-windows）。

**Spec:** `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`，本计划实现 §4（工程底座）中除 WorkerHost、Logger、CrashGuard、Watchdog 以外的部分；这四个件在 S0-b 计划。

## Global Constraints

- C++20；生成器 `Visual Studio 18 2026`，x64；CMake 3.25 以上（本机 4.2.3）。
- Qt 路径 `E:/DevelopmentTools/QT/6.10.1/msvc2022_64`；vcpkg 路径 `E:/DevelopmentTools/vcpkg`，triplet `x64-windows`。
- 全部 target 统一定义 `HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN`，编译选项 `/W4 /permissive- /utf-8 /Zc:__cplusplus`。
- `quartz_foundation` 禁止包含 HALCON、OpenCV、QtGui、QtWidgets 的任何头文件。
- 命名：变量 camelCase；成员 `m_` 加类型前缀（`m_nCount`、`m_vecFree`、`m_pArena`、`m_bStopped`、`m_strRoot`）；静态成员 `s_`；常量 `k` 前缀；文件 PascalCase；命名空间 `quartz::foundation`。
- 注释以 `20260902 ZJH` 开头，写「为什么」；落地时按 CLAUDE.md 逐行详注补齐本计划里省略的行注释。
- 源文件在 CMake 里显式列举，不用 GLOB。`#include` 只写文件名（目录名含中文，靠 `target_include_directories` 找到）。
- 写文件一律用编辑器或 Write 工具，不用 shell heredoc（含中文内容会乱码）。
- 测试通过的判据是 doctest 打印的**条数**（`test cases: N | N passed | 0 failed`），不是退出码。
- 一次性验证脚本放 `.tmp_test/`，任务结束删除。
- **git 提交需要用户许可**：执行本计划前先请用户 `git init` 并给一次性授权；未授权时把每个任务末尾的 commit 步骤改为只 `git add`，不 `commit`。提交信息结尾带 `Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>`。

## 前置条件（执行前确认）

1. doctest 本机没有。运行前需要联网下载，**先征得用户同意**再执行：
   ```powershell
   E:\DevelopmentTools\vcpkg\vcpkg.exe install doctest:x64-windows
   ```
   成功判据：`E:\DevelopmentTools\vcpkg\installed\x64-windows\include\doctest\doctest.h` 存在。
2. 仓库尚未初始化：
   ```powershell
   cd E:\DevelopmentTools\Quartz
   git init -b main
   ```
3. 本计划不需要 HALCON 与 OpenCV，`CMakePresets.json` 里暂不写它们的路径，S0-b 再加。

## 文件结构

| 文件 | 职责 | 任务 |
|---|---|---|
| `CMakeLists.txt` | 顶层：语言标准、三个宏、编译选项、找 Qt6::Core、子目录 | 1 |
| `CMakePresets.json` | vs2026 / debug / release / unit 四个 preset，写死 Qt 与 vcpkg 路径 | 1 |
| `src/00工程底座/CMakeLists.txt` | `quartz_foundation` 静态库，显式列源文件 | 1，之后每任务加一行 |
| `src/tests/CMakeLists.txt` | `quartz_tests.exe`，链 doctest 与 foundation，拷 Qt6Core.dll | 1，之后每任务加一行 |
| `src/tests/TestMain.cpp` | doctest 入口，先起 QCoreApplication | 1 |
| `src/tests/TestSmoke.cpp` | 框架冒烟 | 1 |
| `src/00工程底座/Clock.h` | `nowUs()` 单调时钟 | 2 |
| `src/00工程底座/Paths.h/.cpp` | 根目录与各子目录，测试可改根 | 2 |
| `src/tests/TestClockPaths.cpp` | | 2 |
| `src/00工程底座/SpscRingQueue.h` | 单生产者单消费者无锁环形队列 | 3 |
| `src/tests/TestSpscRingQueue.cpp` | | 3 |
| `src/00工程底座/BoundedQueue.h` | 有界阻塞队列：三种丢弃策略、帧龄过期、六项统计 | 4 |
| `src/tests/TestBoundedQueue.cpp` | | 4 |
| `src/00工程底座/ObjectPool.h` | 对象池模板与 RAII 句柄 | 5 |
| `src/tests/TestObjectPool.cpp` | | 5 |
| `src/00工程底座/ByteBlockPool.h/.cpp` | 固定块内存池与 RAII 守卫 | 6 |
| `src/tests/TestByteBlockPool.cpp` | | 6 |
| `scripts/run_tests.ps1` | 编译并跑测试，打印条数 | 7 |
| `docs/验收记录-S0a.md` | 走查记录 | 7 |

---

### Task 1: CMake 骨架与 doctest 测试框架

**Files:**
- Create: `CMakeLists.txt`
- Create: `CMakePresets.json`
- Create: `src/00工程底座/CMakeLists.txt`
- Create: `src/00工程底座/Foundation.cpp`（静态库至少要一个翻译单元，放版本常量）
- Create: `src/00工程底座/Foundation.h`
- Create: `src/tests/CMakeLists.txt`
- Create: `src/tests/TestMain.cpp`
- Create: `src/tests/TestSmoke.cpp`

**Interfaces:**
- Produces: target `quartz_foundation`（PUBLIC include 目录 = `src/00工程底座`，PUBLIC 链接 `Qt6::Core`）；target `quartz_tests`；`quartz::foundation::kVersion`。

- [ ] **Step 1: 写顶层 CMakeLists.txt**

```cmake
cmake_minimum_required(VERSION 3.25)
project(Quartz VERSION 0.1.0 LANGUAGES CXX)

# 20260902 ZJH C++20：设计文档 §17 定稿；关掉扩展让 /permissive- 有意义
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# 20260902 ZJH S0-b 的 WorkerHost 要用 QObject，AUTOMOC 现在就开，避免届时改顶层
set(CMAKE_AUTOMOC ON)

# 20260902 ZJH 三个全项目统一的宏（设计文档 §17）：
#   HC_LARGE_IMAGES  HALCON 的 Hlong 变 8 字节，少一个 target 就是 ODR 违例
#   NOMINMAX         windows.h 不定义 min/max 宏，否则 std::max 被展开坏
#   WIN32_LEAN_AND_MEAN 精简 windows.h
add_compile_definitions(HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
    # 20260902 ZJH /utf-8 让含中文注释与字符串的源码在 MSVC 下按 UTF-8 编译；/MP 多进程编译
    add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus /MP)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core)

enable_testing()
add_subdirectory(src/00工程底座)
add_subdirectory(src/tests)
```

- [ ] **Step 2: 写 CMakePresets.json**

```json
{
  "version": 6,
  "cmakeMinimumRequired": { "major": 3, "minor": 25, "patch": 0 },
  "configurePresets": [
    {
      "name": "vs2026",
      "displayName": "VS 2026 x64",
      "generator": "Visual Studio 18 2026",
      "architecture": "x64",
      "binaryDir": "${sourceDir}/build",
      "cacheVariables": {
        "CMAKE_PREFIX_PATH": "E:/DevelopmentTools/QT/6.10.1/msvc2022_64",
        "CMAKE_TOOLCHAIN_FILE": "E:/DevelopmentTools/vcpkg/scripts/buildsystems/vcpkg.cmake",
        "VCPKG_TARGET_TRIPLET": "x64-windows"
      }
    }
  ],
  "buildPresets": [
    { "name": "debug",   "configurePreset": "vs2026", "configuration": "Debug" },
    { "name": "release", "configurePreset": "vs2026", "configuration": "Release" }
  ],
  "testPresets": [
    { "name": "unit", "configurePreset": "vs2026", "configuration": "Debug",
      "output": { "outputOnFailure": true } }
  ]
}
```

- [ ] **Step 3: 写 src/00工程底座/CMakeLists.txt、Foundation.h、Foundation.cpp**

`src/00工程底座/CMakeLists.txt`：
```cmake
# 20260902 ZJH 静态库。源文件显式列举，不用 GLOB：GLOB 在增删文件后不会自动重新配置
add_library(quartz_foundation STATIC
    Foundation.h
    Foundation.cpp
)
# 20260902 ZJH PUBLIC：让使用者 #include "Foundation.h" 直接命中，不必在 include 里写中文目录名
target_include_directories(quartz_foundation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(quartz_foundation PUBLIC Qt6::Core)
```

`src/00工程底座/Foundation.h`：
```cpp
#pragma once
// 20260902 ZJH 工程底座库的版本号，测试冒烟用；也是 S0-b 插件指纹里「软件版本」的来源
namespace quartz::foundation {
inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 1;
const char* versionString();   // "0.1"
}
```

`src/00工程底座/Foundation.cpp`：
```cpp
#include "Foundation.h"
namespace quartz::foundation {
const char* versionString() { return "0.1"; }
}
```

- [ ] **Step 4: 写 src/tests/CMakeLists.txt、TestMain.cpp、TestSmoke.cpp**

`src/tests/CMakeLists.txt`：
```cmake
find_package(doctest CONFIG REQUIRED)

add_executable(quartz_tests
    TestMain.cpp
    TestSmoke.cpp
)
target_link_libraries(quartz_tests PRIVATE quartz_foundation doctest::doctest Qt6::Core)
add_test(NAME quartz_tests COMMAND quartz_tests)

# 20260902 ZJH 把 Qt6Core 的 DLL 拷到 exe 旁边：双击、ctest、脚本都不依赖 PATH
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Core>
        $<TARGET_FILE_DIR:quartz_tests>)
```

`src/tests/TestMain.cpp`：
```cpp
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include <QCoreApplication>

// 20260902 ZJH 先起一个不跑事件循环的 QCoreApplication：Paths 要用 applicationDirPath()，
// 后面 S0-b 的 WorkerHost 测试要用信号槽队列投递
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    doctest::Context context(argc, argv);
    return context.run();
}
```

`src/tests/TestSmoke.cpp`：
```cpp
#include <doctest/doctest.h>
#include "Foundation.h"
#include <cstring>

TEST_CASE("Smoke: 测试框架与底座库能链接") {
    CHECK(quartz::foundation::kVersionMajor == 0);
    CHECK(std::strcmp(quartz::foundation::versionString(), "0.1") == 0);
}
```

- [ ] **Step 5: 配置并编译**

Run:
```powershell
cd E:\DevelopmentTools\Quartz
cmake --preset vs2026
cmake --build --preset debug --target quartz_tests
```
Expected: 配置期打印 `Found Qt6`，无 `HALCON` 字样；编译零警告零错误；产物 `build\Debug\quartz_tests.exe` 与 `build\Debug\Qt6Cored.dll` 存在。

- [ ] **Step 6: 跑测试**

Run: `build\Debug\quartz_tests.exe`
Expected: `[doctest] test cases: 1 | 1 passed | 0 failed | 0 skipped`

- [ ] **Step 7: 提交**

```powershell
git add CMakeLists.txt CMakePresets.json "src/00工程底座/CMakeLists.txt" "src/00工程底座/Foundation.h" "src/00工程底座/Foundation.cpp" src/tests/CMakeLists.txt src/tests/TestMain.cpp src/tests/TestSmoke.cpp
git commit -m "build: CMake 骨架、quartz_foundation 静态库与 doctest 测试框架

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 2: Clock 与 Paths

**Files:**
- Create: `src/00工程底座/Clock.h`
- Create: `src/00工程底座/Paths.h`
- Create: `src/00工程底座/Paths.cpp`
- Modify: `src/00工程底座/CMakeLists.txt`（源文件列表加三行）
- Modify: `src/tests/CMakeLists.txt`（加 `TestClockPaths.cpp`）
- Test: `src/tests/TestClockPaths.cpp`

**Interfaces:**
- Produces: `qint64 quartz::foundation::nowUs()`；`class Paths` 静态方法 `setRoot(QString)`、`root()`、`config()`、`logs()`、`recipes()`、`pluginsTools()`、`pluginsCameras()`、`bool ensureDir(const QString&, QString*)`。

- [ ] **Step 1: 写失败测试 TestClockPaths.cpp**

```cpp
#include <doctest/doctest.h>
#include "Clock.h"
#include "Paths.h"
#include <QDir>
#include <QThread>
#include <QUuid>

using namespace quartz::foundation;

TEST_CASE("Clock: 单调不倒退，sleep 10ms 至少走 9000us") {
    const qint64 nA = nowUs();
    QThread::msleep(10);
    const qint64 nB = nowUs();
    CHECK(nB >= nA);
    CHECK(nB - nA >= 9000);
}

TEST_CASE("Paths: 子目录从根派生，ensureDir 真的建目录") {
    // 20260902 ZJH 用随机子目录，测试之间互不干扰，跑完删掉
    const QString strRoot = QDir::tempPath() + "/quartz_test_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    Paths::setRoot(strRoot);
    CHECK(Paths::root() == strRoot);
    CHECK(Paths::logs() == strRoot + "/logs");
    CHECK(Paths::config() == strRoot + "/config");
    CHECK(Paths::recipes() == strRoot + "/recipes");
    CHECK(Paths::pluginsTools() == strRoot + "/plugins/tools");
    CHECK(Paths::pluginsCameras() == strRoot + "/plugins/cameras");

    QString strErr;
    CHECK(Paths::ensureDir(Paths::pluginsTools(), &strErr));
    CHECK(strErr.isEmpty());
    CHECK(QDir(Paths::pluginsTools()).exists());
    QDir(strRoot).removeRecursively();
}
```

- [ ] **Step 2: 加进 tests/CMakeLists.txt，编译确认失败**

在 `add_executable(quartz_tests ...)` 列表末尾加 `TestClockPaths.cpp`。
Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译失败，`Clock.h` / `Paths.h` 找不到。

- [ ] **Step 3: 写 Clock.h**

```cpp
#pragma once
#include <QtGlobal>
#include <chrono>

namespace quartz::foundation {
// 20260902 ZJH 单调时钟，微秒。绝不用系统时间：现场 NTP 校时会让系统时间倒走，
// 帧龄会算成负数，队列的过期清除会整批误杀
inline qint64 nowUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
}
```

- [ ] **Step 4: 写 Paths.h / Paths.cpp**

`Paths.h`：
```cpp
#pragma once
#include <QString>

namespace quartz::foundation {
// 20260902 ZJH 所有运行期目录从一个根派生，根默认是 exe 所在目录；测试改根隔离
class Paths {
public:
    static void    setRoot(const QString& strRoot);   // 传空串恢复默认
    static QString root();
    static QString config();          // <root>/config
    static QString logs();            // <root>/logs
    static QString recipes();         // <root>/recipes
    static QString pluginsTools();    // <root>/plugins/tools
    static QString pluginsCameras();  // <root>/plugins/cameras
    static bool    ensureDir(const QString& strDir, QString* pErr);
private:
    static QString s_strRoot;   // 空串表示未覆盖，用 applicationDirPath()
};
}
```

`Paths.cpp`：
```cpp
#include "Paths.h"
#include <QCoreApplication>
#include <QDir>

namespace quartz::foundation {
QString Paths::s_strRoot;

void Paths::setRoot(const QString& strRoot) { s_strRoot = strRoot; }

QString Paths::root() {
    // 20260902 ZJH 没覆盖就取 exe 目录；用 QDir::cleanPath 统一成正斜杠、去掉尾部斜杠
    return s_strRoot.isEmpty() ? QDir::cleanPath(QCoreApplication::applicationDirPath())
                               : QDir::cleanPath(s_strRoot);
}
QString Paths::config()         { return root() + "/config"; }
QString Paths::logs()           { return root() + "/logs"; }
QString Paths::recipes()        { return root() + "/recipes"; }
QString Paths::pluginsTools()   { return root() + "/plugins/tools"; }
QString Paths::pluginsCameras() { return root() + "/plugins/cameras"; }

bool Paths::ensureDir(const QString& strDir, QString* pErr) {
    // 20260902 ZJH mkpath 已存在返回 true，失败时把路径写进错误文本，调用方直接能看
    if (QDir().mkpath(strDir)) return true;
    if (pErr) *pErr = QStringLiteral("cannot create directory: %1").arg(strDir);
    return false;
}
}
```

- [ ] **Step 5: 加进 foundation/CMakeLists.txt，编译并跑**

在 `add_library(quartz_foundation STATIC ...)` 列表加 `Clock.h`、`Paths.h`、`Paths.cpp`。
Run: `cmake --build --preset debug --target quartz_tests` 然后 `build\Debug\quartz_tests.exe`
Expected: `test cases: 3 | 3 passed | 0 failed`

- [ ] **Step 6: 提交**

```powershell
git add "src/00工程底座/CMakeLists.txt" "src/00工程底座/Clock.h" "src/00工程底座/Paths.h" "src/00工程底座/Paths.cpp" src/tests/CMakeLists.txt src/tests/TestClockPaths.cpp
git commit -m "feat(foundation): 单调时钟与运行期路径

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 3: SpscRingQueue 无锁环形队列（课时 4）

**Files:**
- Create: `src/00工程底座/SpscRingQueue.h`
- Modify: `src/00工程底座/CMakeLists.txt`
- Modify: `src/tests/CMakeLists.txt`
- Test: `src/tests/TestSpscRingQueue.cpp`

**Interfaces:**
- Produces: `template <typename T> class SpscRingQueue`：`explicit SpscRingQueue(size_t nCapacity)`、`bool push(T item)`、`bool pop(T& out)`、`size_t capacity() const`、`size_t size() const`、`quint64 droppedCount() const`；`size_t roundUpPow2(size_t)`。
- 约束：**恰好一个线程 push，恰好一个线程 pop**，容量向上取整为 2 的幂，全部槽位可用。

- [ ] **Step 1: 写失败测试 TestSpscRingQueue.cpp**

```cpp
#include <doctest/doctest.h>
#include "SpscRingQueue.h"
#include <QtGlobal>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>

using namespace quartz::foundation;

TEST_CASE("SpscRingQueue: 容量向上取整为 2 的幂，最小 2") {
    CHECK(roundUpPow2(5) == 8);
    CHECK(roundUpPow2(8) == 8);
    CHECK(roundUpPow2(1) == 1);
    CHECK(SpscRingQueue<int>(5).capacity() == 8);
    CHECK(SpscRingQueue<int>(1).capacity() == 2);
}

TEST_CASE("SpscRingQueue: 先进先出，全部槽位可用，满了 push 返回 false 并计数") {
    SpscRingQueue<int> q(4);
    CHECK(q.push(1)); CHECK(q.push(2)); CHECK(q.push(3)); CHECK(q.push(4));
    CHECK(q.size() == 4);
    CHECK_FALSE(q.push(5));            // 满
    CHECK(q.droppedCount() == 1);
    int n = 0;
    CHECK(q.pop(n)); CHECK(n == 1);
    CHECK(q.pop(n)); CHECK(n == 2);
    CHECK(q.push(5));                  // 腾出位置后能进
    CHECK(q.pop(n)); CHECK(n == 3);
    CHECK(q.pop(n)); CHECK(n == 4);
    CHECK(q.pop(n)); CHECK(n == 5);
    CHECK_FALSE(q.pop(n));             // 空
    CHECK(q.size() == 0);
}

TEST_CASE("SpscRingQueue: pop 后槽位释放持有的资源") {
    SpscRingQueue<std::shared_ptr<int>> q(2);
    auto p = std::make_shared<int>(7);
    CHECK(q.push(p));
    CHECK(p.use_count() == 2);         // 队列里还有一份
    std::shared_ptr<int> out;
    CHECK(q.pop(out));
    out.reset();
    CHECK(p.use_count() == 1);         // 槽位已清空，不残留引用
}

TEST_CASE("SpscRingQueue: 一个生产者一个消费者传 100000 个数，顺序与数量都对，丢弃计数等于重试次数") {
    constexpr int kCount = 100000;
    SpscRingQueue<int> q(64);
    std::vector<int> vecGot;
    vecGot.reserve(kCount);
    quint64 nRetries = 0;   // 20260902 ZJH 生产者每次撞满队列都算一次重试；按契约每次失败的 push 都计一次丢弃，两者必须相等
    std::atomic<bool> bDone{false};
    std::atomic<int>  nSizeViolations{0};   // 20260902 ZJH 第三个线程并发读 size()，任何一次超过容量就是回绕
    std::thread producer([&] {
        for (int i = 0; i < kCount; ++i) {
            while (!q.push(i)) { ++nRetries; std::this_thread::yield(); }   // 满了让一让再试，数据一个不丢
        }
    });
    std::thread consumer([&] {
        int n = 0;
        while (static_cast<int>(vecGot.size()) < kCount) {
            if (q.pop(n)) vecGot.push_back(n); else std::this_thread::yield();
        }
    });
    std::thread monitor([&] {
        while (!bDone.load(std::memory_order_relaxed)) {
            if (q.size() > q.capacity()) nSizeViolations.fetch_add(1, std::memory_order_relaxed);
        }
    });
    producer.join();
    consumer.join();
    bDone.store(true, std::memory_order_relaxed);
    monitor.join();
    REQUIRE(static_cast<int>(vecGot.size()) == kCount);
    for (int i = 0; i < kCount; ++i) { if (vecGot[static_cast<size_t>(i)] != i) { FAIL("order broken at " << i); } }
    CHECK(q.droppedCount() == nRetries);   // 20260902 ZJH 计数器在并发下必须精确：既不多算也不漏算
    CHECK(nSizeViolations.load() == 0);    // 20260902 ZJH size() 在并发下绝不能回绕
}
```

- [ ] **Step 2: 加进 tests/CMakeLists.txt，编译确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译失败，`SpscRingQueue.h` 找不到。

- [ ] **Step 3: 写 SpscRingQueue.h**

```cpp
#pragma once
#include <QtGlobal>
#include <atomic>
#include <cstddef>
#include <utility>
#include <vector>

namespace quartz::foundation {

// 20260902 ZJH 向上取整到 2 的幂：让 index & mask 代替取模，每秒上万次 push/pop 时省一次除法
inline size_t roundUpPow2(size_t n) {
    size_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

// 20260902 ZJH 单生产者单消费者无锁环形队列（设计文档 §4.2）。
// 只用在相机 SDK 回调线程到采集线程这一跳：回调必须在微秒级返回，不能碰锁。
// 读写计数器单调递增，取索引时才 & mask，所以全部槽位可用（write - read == capacity 即满）。
template <typename T>
class SpscRingQueue {
public:
    explicit SpscRingQueue(size_t nCapacity)
        : m_nCapacity(roundUpPow2(nCapacity < 2 ? 2 : nCapacity))
        , m_nMask(m_nCapacity - 1)
        , m_vecBuffer(m_nCapacity) {}

    SpscRingQueue(const SpscRingQueue&) = delete;
    SpscRingQueue& operator=(const SpscRingQueue&) = delete;

    // 生产者线程专用。满返回 false 并计一次丢弃，绝不阻塞：采集不能被处理拖住
    bool push(T item) {
        const size_t nWrite = m_nWrite.load(std::memory_order_relaxed);   // 自己写的，relaxed 够
        const size_t nRead  = m_nRead.load(std::memory_order_acquire);    // 看消费者进度，要 acquire
        if (nWrite - nRead >= m_nCapacity) {
            m_nDropped.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        m_vecBuffer[nWrite & m_nMask] = std::move(item);
        m_nWrite.store(nWrite + 1, std::memory_order_release);            // 先写数据再发布索引
        return true;
    }

    // 消费者线程专用。空返回 false，绝不阻塞：等不等由上层决定
    bool pop(T& out) {
        const size_t nRead  = m_nRead.load(std::memory_order_relaxed);
        const size_t nWrite = m_nWrite.load(std::memory_order_acquire);   // 与生产者的 release 配对
        if (nRead == nWrite) return false;
        T& slot = m_vecBuffer[nRead & m_nMask];
        out = std::move(slot);
        slot = T{};                                                       // 清槽：shared_ptr 立即归零，不拖延释放
        m_nRead.store(nRead + 1, std::memory_order_release);
        return true;
    }

    size_t  capacity() const { return m_nCapacity; }
    // 20260902 ZJH 只供统计显示的近似值。两次原子读不是同一瞬间的快照：先读 read 再读 write 保证差值不为负
    //（写指针任何时刻不小于读指针且只增不减），但两次读之间若消费者取走又生产者补上，差值会超过容量，所以再钳到容量。
    // 想要精确值就得让两端共享一个计数器，那会把两条缓存行绑在一起，违背 SPSC 各跑各的初衷
    size_t  size() const {
        const size_t nRead  = m_nRead.load(std::memory_order_acquire);
        const size_t nWrite = m_nWrite.load(std::memory_order_acquire);
        const size_t nDiff  = nWrite - nRead;
        return nDiff > m_nCapacity ? m_nCapacity : nDiff;
    }
    quint64 droppedCount() const { return m_nDropped.load(std::memory_order_relaxed); }

private:
    const size_t   m_nCapacity;
    const size_t   m_nMask;
    std::vector<T> m_vecBuffer;
    // 20260902 ZJH 三个原子量各占一条 64 字节缓存行：读写索引挨在一起会互相把对方的缓存行打失效（伪共享）
    alignas(64) std::atomic<size_t>  m_nWrite{0};
    alignas(64) std::atomic<size_t>  m_nRead{0};
    alignas(64) std::atomic<quint64> m_nDropped{0};
};

}
```

- [ ] **Step 4: 加进 foundation/CMakeLists.txt，编译并跑**

Run: `cmake --build --preset debug --target quartz_tests` 然后 `build\Debug\quartz_tests.exe -tc="*SpscRingQueue*"`
Expected: `test cases: 4 | 4 passed | 0 failed`；再跑一次不带过滤，总数 7 全绿。

- [ ] **Step 5: 提交**

```powershell
git add "src/00工程底座/CMakeLists.txt" "src/00工程底座/SpscRingQueue.h" src/tests/CMakeLists.txt src/tests/TestSpscRingQueue.cpp
git commit -m "feat(foundation): SPSC 无锁环形队列

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 4: BoundedQueue 有界阻塞队列（课时 6）

**Files:**
- Create: `src/00工程底座/BoundedQueue.h`
- Modify: `src/00工程底座/CMakeLists.txt`
- Modify: `src/tests/CMakeLists.txt`
- Test: `src/tests/TestBoundedQueue.cpp`

**Interfaces:**
- Produces: `enum class DropPolicy { DropOldest, DropNewest, Block }`；`struct QueueStats { quint64 nPushed, nPopped, nDropped, nExpired; int nPeak; qint64 nLastAgeUs; }`；`template <typename T> class BoundedQueue`：`BoundedQueue(int nCapacity, DropPolicy policy, qint64 nMaxAgeUs, AgeFn ageOf)`（`AgeFn = std::function<qint64(const T&)>`，返回该项年龄微秒，`nMaxAgeUs <= 0` 表示不过期）、`bool push(T item)`、`bool pop(T& out, int nTimeoutMs)`（负数表示无限等）、`void stop()`、`void restart()`、`void clear()`、`int size() const`、`QueueStats stats() const`。

- [ ] **Step 1: 写失败测试 TestBoundedQueue.cpp**

```cpp
#include <doctest/doctest.h>
#include "BoundedQueue.h"
#include <QThread>
#include <atomic>
#include <thread>

using namespace quartz::foundation;

// 20260902 ZJH 用「假时钟」控制年龄：元素值就是它的采集时刻，年龄 = g_nNow - 值
static qint64 g_nNow = 0;
static BoundedQueue<qint64>::AgeFn ageByFakeClock() { return [](const qint64& nTs) { return g_nNow - nTs; }; }

TEST_CASE("BoundedQueue: DropOldest 满了丢最旧，保最新") {
    BoundedQueue<qint64> q(2, DropPolicy::DropOldest, 0, ageByFakeClock());
    CHECK(q.push(1)); CHECK(q.push(2)); CHECK(q.push(3));
    qint64 n = 0;
    CHECK(q.pop(n, 0)); CHECK(n == 2);
    CHECK(q.pop(n, 0)); CHECK(n == 3);
    CHECK_FALSE(q.pop(n, 0));
    const QueueStats st = q.stats();
    CHECK(st.nPushed == 3); CHECK(st.nPopped == 2); CHECK(st.nDropped == 1); CHECK(st.nPeak == 2);
}

TEST_CASE("BoundedQueue: DropNewest 满了拒绝新来的") {
    BoundedQueue<qint64> q(2, DropPolicy::DropNewest, 0, ageByFakeClock());
    CHECK(q.push(1)); CHECK(q.push(2));
    CHECK_FALSE(q.push(3));
    qint64 n = 0;
    CHECK(q.pop(n, 0)); CHECK(n == 1);
    CHECK(q.pop(n, 0)); CHECK(n == 2);
    CHECK(q.stats().nDropped == 1);
}

TEST_CASE("BoundedQueue: Block 策略生产者等到有空位") {
    BoundedQueue<qint64> q(1, DropPolicy::Block, 0, ageByFakeClock());
    CHECK(q.push(1));
    std::atomic<bool> bSecondDone{false};
    std::thread producer([&] { q.push(2); bSecondDone = true; });   // 满，会阻塞
    QThread::msleep(50);
    CHECK_FALSE(bSecondDone.load());
    qint64 n = 0;
    CHECK(q.pop(n, 0)); CHECK(n == 1);
    producer.join();
    CHECK(bSecondDone.load());
    CHECK(q.pop(n, 0)); CHECK(n == 2);
}

TEST_CASE("BoundedQueue: 超过帧龄上限的项在 push 时被清除") {
    g_nNow = 0;
    BoundedQueue<qint64> q(4, DropPolicy::DropOldest, 500, ageByFakeClock());
    CHECK(q.push(0));            // 采集于 0
    g_nNow = 1000;               // 现在 1000，第一项年龄 1000 > 500
    CHECK(q.push(1000));
    qint64 n = 0;
    CHECK(q.pop(n, 0)); CHECK(n == 1000);
    CHECK_FALSE(q.pop(n, 0));
    CHECK(q.stats().nExpired == 1);
    CHECK(q.stats().nLastAgeUs == 0);   // 取出时 1000 - 1000
}

TEST_CASE("BoundedQueue: pop 超时返回 false，stop 唤醒无限等待的消费者") {
    BoundedQueue<qint64> q(4, DropPolicy::DropOldest, 0, ageByFakeClock());
    qint64 n = 0;
    CHECK_FALSE(q.pop(n, 20));   // 空队列等 20ms 超时
    std::atomic<bool> bReturned{false};
    std::atomic<bool> bResult{true};
    std::thread consumer([&] { bResult = q.pop(n, -1); bReturned = true; });   // 无限等
    QThread::msleep(30);
    CHECK_FALSE(bReturned.load());
    q.stop();
    consumer.join();
    CHECK(bReturned.load());
    CHECK_FALSE(bResult.load());
    q.restart();
    CHECK(q.push(9));
    CHECK(q.pop(n, 0)); CHECK(n == 9);
}

TEST_CASE("BoundedQueue: clear 清空但保留统计") {
    BoundedQueue<qint64> q(4, DropPolicy::DropOldest, 0, ageByFakeClock());
    q.push(1); q.push(2);
    q.clear();
    CHECK(q.size() == 0);
    CHECK(q.stats().nPushed == 2);
}
```

- [ ] **Step 2: 加进 tests/CMakeLists.txt，编译确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译失败，`BoundedQueue.h` 找不到。

- [ ] **Step 3: 写 BoundedQueue.h**

```cpp
#pragma once
#include <QtGlobal>
#include <QMutex>
#include <QWaitCondition>
#include <climits>
#include <deque>
#include <functional>
#include <utility>

namespace quartz::foundation {

// 20260902 ZJH 满队列的三种处置。产线默认 DropOldest：旧帧对产线没意义，产品早走了；
// Block 只给离线批处理，用在采集线程上会把相机卡住
enum class DropPolicy { DropOldest, DropNewest, Block };

// 20260902 ZJH 六个统计量都要上屏（设计文档原则 2），所以一次拷出整包
struct QueueStats {
    quint64 nPushed    = 0;   // 累计推入
    quint64 nPopped    = 0;   // 累计取出
    quint64 nDropped   = 0;   // 满队列按策略丢弃
    quint64 nExpired   = 0;   // 超过帧龄上限被清除
    int     nPeak      = 0;   // 历史最大深度
    qint64  nLastAgeUs = 0;   // 最近一次取出时该项的年龄
};

// 20260902 ZJH 有界阻塞队列（设计文档 §4.1）：工位的帧队列。QMutex + QWaitCondition，
// 唤醒一律在锁外做，避免被唤醒的线程立刻撞锁
template <typename T>
class BoundedQueue {
public:
    using AgeFn = std::function<qint64(const T&)>;

    BoundedQueue(int nCapacity, DropPolicy policy, qint64 nMaxAgeUs, AgeFn ageOf)
        : m_nCapacity(nCapacity < 1 ? 1 : nCapacity)
        , m_policy(policy)
        , m_nMaxAgeUs(nMaxAgeUs)
        , m_ageOf(std::move(ageOf)) {}

    BoundedQueue(const BoundedQueue&) = delete;
    BoundedQueue& operator=(const BoundedQueue&) = delete;

    bool push(T item) {
        QMutexLocker locker(&m_mutex);
        expireLocked();                                        // 先清过期，再看满不满
        while (static_cast<int>(m_deque.size()) >= m_nCapacity) {
            if (m_policy == DropPolicy::DropOldest) {
                m_deque.pop_front();
                ++m_stats.nDropped;
            } else if (m_policy == DropPolicy::DropNewest) {
                ++m_stats.nDropped;
                return false;
            } else {                                           // Block
                if (m_bStopped) return false;
                m_condNotFull.wait(&m_mutex);
                if (m_bStopped) return false;
            }
        }
        m_deque.push_back(std::move(item));
        ++m_stats.nPushed;
        const int nSize = static_cast<int>(m_deque.size());
        if (nSize > m_stats.nPeak) m_stats.nPeak = nSize;
        locker.unlock();
        m_condNotEmpty.wakeOne();                              // 锁外唤醒
        return true;
    }

    // nTimeoutMs < 0 无限等；超时或 stop 返回 false
    bool pop(T& out, int nTimeoutMs) {
        const unsigned long nWait = nTimeoutMs < 0 ? ULONG_MAX : static_cast<unsigned long>(nTimeoutMs);
        QMutexLocker locker(&m_mutex);
        while (m_deque.empty() && !m_bStopped) {
            if (!m_condNotEmpty.wait(&m_mutex, nWait)) return false;   // 超时
        }
        if (m_deque.empty()) return false;                     // 被 stop 唤醒且没东西
        out = std::move(m_deque.front());
        m_deque.pop_front();
        ++m_stats.nPopped;
        m_stats.nLastAgeUs = m_ageOf ? m_ageOf(out) : 0;
        locker.unlock();
        m_condNotFull.wakeOne();
        return true;
    }

    void stop() {
        { QMutexLocker locker(&m_mutex); m_bStopped = true; }
        m_condNotEmpty.wakeAll();
        m_condNotFull.wakeAll();
    }
    void restart() { QMutexLocker locker(&m_mutex); m_bStopped = false; }
    void clear()   { QMutexLocker locker(&m_mutex); m_deque.clear(); }
    int  size() const { QMutexLocker locker(&m_mutex); return static_cast<int>(m_deque.size()); }
    QueueStats stats() const { QMutexLocker locker(&m_mutex); return m_stats; }

private:
    // 20260902 ZJH 从队头开始清：队头最老，一旦队头没过期后面的更不会过期
    void expireLocked() {
        if (m_nMaxAgeUs <= 0 || !m_ageOf) return;
        while (!m_deque.empty() && m_ageOf(m_deque.front()) > m_nMaxAgeUs) {
            m_deque.pop_front();
            ++m_stats.nExpired;
        }
    }

    const int         m_nCapacity;
    const DropPolicy  m_policy;
    const qint64      m_nMaxAgeUs;
    AgeFn             m_ageOf;
    std::deque<T>     m_deque;
    mutable QMutex    m_mutex;
    QWaitCondition    m_condNotEmpty;
    QWaitCondition    m_condNotFull;
    bool              m_bStopped = false;
    QueueStats        m_stats;
};

}
```

- [ ] **Step 4: 加进 foundation/CMakeLists.txt，编译并跑**

Run: `cmake --build --preset debug --target quartz_tests` 然后 `build\Debug\quartz_tests.exe -tc="*BoundedQueue*"`
Expected: `test cases: 6 | 6 passed | 0 failed`；不带过滤总数 13 全绿。

- [ ] **Step 5: 提交**

```powershell
git add "src/00工程底座/CMakeLists.txt" "src/00工程底座/BoundedQueue.h" src/tests/CMakeLists.txt src/tests/TestBoundedQueue.cpp
git commit -m "feat(foundation): 有界阻塞队列，三种丢弃策略与帧龄过期

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 5: ObjectPool 对象池（课时 3）

**Files:**
- Create: `src/00工程底座/ObjectPool.h`
- Modify: `src/00工程底座/CMakeLists.txt`
- Modify: `src/tests/CMakeLists.txt`
- Test: `src/tests/TestObjectPool.cpp`

**Interfaces:**
- Produces: `template <typename T> class ObjectPool`：`using Factory = std::function<std::unique_ptr<T>()>`、`using ResetFn = std::function<void(T&)>`、`struct Stats { int nTotal, nFree, nUsed, nPeakUsed; quint64 nFailed; }`、`ObjectPool(int nMaxSize, Factory factory, ResetFn reset = nullptr)`、`T* acquire()`、`bool release(T* pObj)`、`int preheat(int nCount)`、`Stats stats() const`；`template <typename T> using PoolHandle = std::unique_ptr<T, PoolReleaser<T>>`；`template <typename T> PoolHandle<T> acquireHandle(ObjectPool<T>&)`。

- [ ] **Step 1: 写失败测试 TestObjectPool.cpp**

```cpp
#include <doctest/doctest.h>
#include "ObjectPool.h"
#include <atomic>
#include <memory>
#include <thread>
#include <vector>

using namespace quartz::foundation;

namespace {
struct Widget {
    int nResetCount = 0;
    int nValue = 0;
};
ObjectPool<Widget>::Factory widgetFactory() { return [] { return std::make_unique<Widget>(); }; }
ObjectPool<Widget>::ResetFn widgetReset()   { return [](Widget& w) { ++w.nResetCount; w.nValue = 0; }; }
}

TEST_CASE("ObjectPool: 后进先出，刚还回来的先被借走") {
    ObjectPool<Widget> pool(4, widgetFactory(), widgetReset());
    Widget* pA = pool.acquire();
    Widget* pB = pool.acquire();
    REQUIRE(pA); REQUIRE(pB); CHECK(pA != pB);
    CHECK(pool.release(pA));
    CHECK(pool.release(pB));
    CHECK(pool.acquire() == pB);     // B 最后归还，最先借出
    CHECK(pool.acquire() == pA);
}

TEST_CASE("ObjectPool: 到上限借不到返回空并计数") {
    ObjectPool<Widget> pool(2, widgetFactory());
    Widget* pA = pool.acquire();
    Widget* pB = pool.acquire();
    REQUIRE(pA); REQUIRE(pB);
    CHECK(pool.acquire() == nullptr);
    const auto st = pool.stats();
    CHECK(st.nTotal == 2); CHECK(st.nUsed == 2); CHECK(st.nFree == 0); CHECK(st.nPeakUsed == 2); CHECK(st.nFailed == 1);
}

TEST_CASE("ObjectPool: 归还时调 reset，脏状态不带给下一个使用者") {
    ObjectPool<Widget> pool(2, widgetFactory(), widgetReset());
    Widget* p = pool.acquire();
    p->nValue = 42;
    CHECK(pool.release(p));
    Widget* pAgain = pool.acquire();
    CHECK(pAgain == p);
    CHECK(pAgain->nValue == 0);
    CHECK(pAgain->nResetCount == 1);
}

TEST_CASE("ObjectPool: preheat 提前创建，外来指针与重复归还都被拒绝") {
    ObjectPool<Widget> pool(3, widgetFactory());
    CHECK(pool.preheat(2) == 2);
    CHECK(pool.stats().nTotal == 2);
    CHECK(pool.stats().nFree == 2);
    Widget stranger;
    CHECK_FALSE(pool.release(&stranger));
    Widget* p = pool.acquire();
    CHECK(pool.release(p));
    CHECK_FALSE(pool.release(p));    // 重复归还
    CHECK(pool.preheat(10) == 1);    // 只补到上限 3
}

TEST_CASE("ObjectPool: RAII 句柄离开作用域自动归还") {
    ObjectPool<Widget> pool(1, widgetFactory());
    {
        PoolHandle<Widget> h = acquireHandle(pool);
        REQUIRE(h);
        CHECK(pool.stats().nUsed == 1);
    }
    CHECK(pool.stats().nUsed == 0);
    CHECK(pool.stats().nFree == 1);
}

TEST_CASE("ObjectPool: 四个线程各借还 2000 次，最后全部在池里") {
    ObjectPool<Widget> pool(8, widgetFactory(), widgetReset());
    std::atomic<int> nFailures{0};
    std::vector<std::thread> vecThreads;
    for (int t = 0; t < 4; ++t) {
        vecThreads.emplace_back([&] {
            for (int i = 0; i < 2000; ++i) {
                Widget* p = pool.acquire();
                if (!p) { ++nFailures; continue; }
                p->nValue = i;
                pool.release(p);
            }
        });
    }
    for (auto& th : vecThreads) th.join();
    CHECK(nFailures.load() == 0);            // 8 个槽给 4 个线程，永远够
    const auto st = pool.stats();
    CHECK(st.nUsed == 0);
    CHECK(st.nFree == st.nTotal);
    CHECK(st.nTotal <= 8);
}
```

- [ ] **Step 2: 加进 tests/CMakeLists.txt，编译确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译失败，`ObjectPool.h` 找不到。

- [ ] **Step 3: 写 ObjectPool.h**

```cpp
#pragma once
#include <QtGlobal>
#include <QMutex>
#include <functional>
#include <memory>
#include <unordered_set>
#include <utility>
#include <vector>

namespace quartz::foundation {

// 20260902 ZJH 对象池（设计文档 §4.3）：贵的对象别反复创建。用于推理会话、预处理临时对象。
// 空闲栈后进先出：刚还回来的对象缓存还热着。不自动扩容：池空返回 nullptr，由调用方决定丢弃
template <typename T>
class ObjectPool {
public:
    using Factory = std::function<std::unique_ptr<T>()>;
    using ResetFn = std::function<void(T&)>;
    struct Stats {
        int     nTotal    = 0;   // 已创建
        int     nFree     = 0;   // 在池里
        int     nUsed     = 0;   // 借出中
        int     nPeakUsed = 0;   // 历史最大借出
        quint64 nFailed   = 0;   // 借不到的次数
    };

    ObjectPool(int nMaxSize, Factory factory, ResetFn reset = nullptr)
        : m_nMaxSize(nMaxSize < 1 ? 1 : nMaxSize)
        , m_factory(std::move(factory))
        , m_reset(std::move(reset)) {}

    ObjectPool(const ObjectPool&) = delete;
    ObjectPool& operator=(const ObjectPool&) = delete;

    T* acquire() {
        QMutexLocker locker(&m_mutex);
        T* pObj = nullptr;
        if (!m_vecFree.empty()) {
            pObj = m_vecFree.back();
            m_vecFree.pop_back();
        } else if (static_cast<int>(m_vecOwned.size()) < m_nMaxSize) {
            std::unique_ptr<T> pNew = m_factory();
            if (!pNew) { ++m_stats.nFailed; return nullptr; }
            pObj = pNew.get();
            m_vecOwned.push_back(std::move(pNew));
            m_stats.nTotal = static_cast<int>(m_vecOwned.size());
        } else {
            ++m_stats.nFailed;
            return nullptr;
        }
        m_setInUse.insert(pObj);
        m_stats.nUsed = static_cast<int>(m_setInUse.size());
        m_stats.nFree = static_cast<int>(m_vecFree.size());
        if (m_stats.nUsed > m_stats.nPeakUsed) m_stats.nPeakUsed = m_stats.nUsed;
        return pObj;
    }

    // 20260902 ZJH 只收自己人：外来指针与重复归还返回 false，绝不 push 进空闲栈（那会让两个人借到同一个对象）
    bool release(T* pObj) {
        if (!pObj) return false;
        {
            QMutexLocker locker(&m_mutex);
            if (m_setInUse.erase(pObj) == 0) return false;
        }
        if (m_reset) m_reset(*pObj);                       // reset 可能不便宜，放锁外
        QMutexLocker locker(&m_mutex);
        m_vecFree.push_back(pObj);
        m_stats.nUsed = static_cast<int>(m_setInUse.size());
        m_stats.nFree = static_cast<int>(m_vecFree.size());
        return true;
    }

    // 启动时提前创建，返回实际新建数；不超过上限
    int preheat(int nCount) {
        QMutexLocker locker(&m_mutex);
        int nCreated = 0;
        while (nCreated < nCount && static_cast<int>(m_vecOwned.size()) < m_nMaxSize) {
            std::unique_ptr<T> pNew = m_factory();
            if (!pNew) break;
            m_vecFree.push_back(pNew.get());
            m_vecOwned.push_back(std::move(pNew));
            ++nCreated;
        }
        m_stats.nTotal = static_cast<int>(m_vecOwned.size());
        m_stats.nFree  = static_cast<int>(m_vecFree.size());
        return nCreated;
    }

    Stats stats() const { QMutexLocker locker(&m_mutex); return m_stats; }

private:
    const int                       m_nMaxSize;
    Factory                         m_factory;
    ResetFn                         m_reset;
    std::vector<std::unique_ptr<T>> m_vecOwned;   // 所有权
    std::vector<T*>                 m_vecFree;    // 空闲栈，后进先出
    std::unordered_set<T*>          m_setInUse;   // 借出中，用来拒绝外来与重复归还
    mutable QMutex                  m_mutex;
    Stats                           m_stats;
};

// 20260902 ZJH RAII 句柄：离开作用域自动归还，算子里借了忘还这种事从语法上消灭
template <typename T>
struct PoolReleaser {
    ObjectPool<T>* pPool = nullptr;
    void operator()(T* pObj) const { if (pPool && pObj) pPool->release(pObj); }
};

template <typename T>
using PoolHandle = std::unique_ptr<T, PoolReleaser<T>>;

template <typename T>
PoolHandle<T> acquireHandle(ObjectPool<T>& pool) {
    return PoolHandle<T>(pool.acquire(), PoolReleaser<T>{&pool});
}

}
```

- [ ] **Step 4: 加进 foundation/CMakeLists.txt，编译并跑**

Run: `cmake --build --preset debug --target quartz_tests` 然后 `build\Debug\quartz_tests.exe -tc="*ObjectPool*"`
Expected: `test cases: 6 | 6 passed | 0 failed`；不带过滤总数 19 全绿。

- [ ] **Step 5: 提交**

```powershell
git add "src/00工程底座/CMakeLists.txt" "src/00工程底座/ObjectPool.h" src/tests/CMakeLists.txt src/tests/TestObjectPool.cpp
git commit -m "feat(foundation): 对象池与 RAII 句柄

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 6: ByteBlockPool 固定块内存池（课时 2）

**Files:**
- Create: `src/00工程底座/ByteBlockPool.h`
- Create: `src/00工程底座/ByteBlockPool.cpp`
- Modify: `src/00工程底座/CMakeLists.txt`
- Modify: `src/tests/CMakeLists.txt`
- Test: `src/tests/TestByteBlockPool.cpp`

**Interfaces:**
- Produces: `struct ByteBlock { quint8* pData; size_t nBytes; int nIndex; }`；`struct BlockPoolStats { int nTotal, nFree, nUsed, nPeakUsed; quint64 nFailed; size_t nBlockBytes; }`；`class ByteBlockPool`：`bool init(size_t nBlockBytes, int nBlockCount, QString* pErr)`、`ByteBlock* acquire()`、`bool release(ByteBlock* pBlock)`、`bool owns(const void* pData) const`、`BlockPoolStats stats() const`、`static constexpr size_t kAlign = 64`；`using ByteBlockGuard = std::unique_ptr<ByteBlock, ByteBlockReleaser>`；`ByteBlockGuard acquireGuard(ByteBlockPool&)`。
- S0-b 的采集线程用它：SDK 回调 `acquireGuard` 取块、`memcpy` 像素，`HImage` 以外部内存引用 `pData`，清理回调归还。

- [ ] **Step 1: 写失败测试 TestByteBlockPool.cpp**

```cpp
#include <doctest/doctest.h>
#include "ByteBlockPool.h"
#include <QString>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <set>
#include <thread>
#include <vector>

using namespace quartz::foundation;

TEST_CASE("ByteBlockPool: 参数校验，块大小向上取整到 64 的倍数，只能 init 一次") {
    ByteBlockPool pool;
    QString strErr;
    CHECK_FALSE(pool.init(0, 4, &strErr));  CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(pool.init(100, 0, &strErr));
    CHECK(pool.init(100, 4, &strErr));
    CHECK(strErr.isEmpty());
    CHECK(pool.stats().nBlockBytes == 128);
    CHECK(pool.stats().nTotal == 4);
    CHECK(pool.stats().nFree == 4);
    CHECK_FALSE(pool.init(100, 4, &strErr));   // 已初始化
}

TEST_CASE("ByteBlockPool: 借出的块互不重叠、64 字节对齐、都在池内") {
    ByteBlockPool pool;
    REQUIRE(pool.init(1000, 3, nullptr));
    std::set<quint8*> setPtrs;
    for (int i = 0; i < 3; ++i) {
        ByteBlock* p = pool.acquire();
        REQUIRE(p);
        CHECK(p->nBytes == 1024);
        CHECK(reinterpret_cast<std::uintptr_t>(p->pData) % 64 == 0);
        CHECK(pool.owns(p->pData));
        CHECK(setPtrs.insert(p->pData).second);       // 不重复
        std::memset(p->pData, 0xA5 + i, p->nBytes);   // 写满不越界（配合调试堆/ASan 才看得见，这里保证不崩）
    }
    CHECK(pool.acquire() == nullptr);                  // 池空
    CHECK(pool.stats().nFailed == 1);
    CHECK(pool.stats().nPeakUsed == 3);
    int nStack = 0;
    CHECK_FALSE(pool.owns(&nStack));
}

TEST_CASE("ByteBlockPool: 外来块与重复归还被拒绝，归还后可再借") {
    ByteBlockPool pool;
    REQUIRE(pool.init(64, 2, nullptr));
    ByteBlock stranger;
    CHECK_FALSE(pool.release(&stranger));
    CHECK_FALSE(pool.release(nullptr));
    ByteBlock* p = pool.acquire();
    REQUIRE(p);
    CHECK(pool.release(p));
    CHECK_FALSE(pool.release(p));
    CHECK(pool.stats().nUsed == 0);
    CHECK(pool.acquire() == p);                        // 后进先出
}

TEST_CASE("ByteBlockPool: RAII 守卫离开作用域自动归还") {
    ByteBlockPool pool;
    REQUIRE(pool.init(64, 1, nullptr));
    {
        ByteBlockGuard guard = acquireGuard(pool);
        REQUIRE(guard);
        CHECK(pool.stats().nUsed == 1);
        guard->pData[0] = 7;
    }
    CHECK(pool.stats().nUsed == 0);
}

TEST_CASE("ByteBlockPool: 四个线程并发借还 5000 次，块不串、最后全回池") {
    ByteBlockPool pool;
    REQUIRE(pool.init(256, 8, nullptr));
    std::atomic<int> nFailures{0};
    std::atomic<int> nCorrupt{0};
    std::vector<std::thread> vecThreads;
    for (int t = 0; t < 4; ++t) {
        vecThreads.emplace_back([&, t] {
            for (int i = 0; i < 5000; ++i) {
                ByteBlock* p = pool.acquire();
                if (!p) { ++nFailures; continue; }
                std::memset(p->pData, t, p->nBytes);              // 写上自己的线程号
                if (p->pData[0] != t || p->pData[p->nBytes - 1] != t) ++nCorrupt;   // 别人同时写了就串
                pool.release(p);
            }
        });
    }
    for (auto& th : vecThreads) th.join();
    CHECK(nFailures.load() == 0);
    CHECK(nCorrupt.load() == 0);
    CHECK(pool.stats().nUsed == 0);
    CHECK(pool.stats().nFree == 8);
}
```

- [ ] **Step 2: 加进 tests/CMakeLists.txt，编译确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译失败，`ByteBlockPool.h` 找不到。

- [ ] **Step 3: 写 ByteBlockPool.h**

```cpp
#pragma once
#include <QtGlobal>
#include <QMutex>
#include <QString>
#include <cstddef>
#include <memory>
#include <vector>

namespace quartz::foundation {

// 20260902 ZJH 一块固定大小的内存。pData 64 字节对齐，nIndex 是池内序号，归还时靠它做身份校验
struct ByteBlock {
    quint8* pData  = nullptr;
    size_t  nBytes = 0;
    int     nIndex = -1;
};

struct BlockPoolStats {
    int     nTotal      = 0;
    int     nFree       = 0;
    int     nUsed       = 0;
    int     nPeakUsed   = 0;
    quint64 nFailed     = 0;   // 借不到的次数，等于采集侧的丢帧数
    size_t  nBlockBytes = 0;   // 取整后的块大小
};

// 20260902 ZJH 固定块内存池（设计文档 §4.3）：启动时一次性分配一整块连续内存，运行期零分配零释放。
// 相机 SDK 回调把像素拷进块，HImage 以外部内存引用块，释放回调把块归还。
// 不自动扩容：扩容就是运行期 new，又回到碎片与抖动；块数在配置期估够（每相机 采集队列容量 + 工位队列容量 + 2）
class ByteBlockPool {
public:
    static constexpr size_t kAlign = 64;

    ByteBlockPool() = default;
    ~ByteBlockPool();
    ByteBlockPool(const ByteBlockPool&) = delete;
    ByteBlockPool& operator=(const ByteBlockPool&) = delete;

    // 只能调一次。块大小向上取整到 64 的倍数；整块内存清零，避免脏数据花屏
    bool init(size_t nBlockBytes, int nBlockCount, QString* pErr);

    ByteBlock* acquire();             // 池空返回 nullptr 并计 nFailed
    bool       release(ByteBlock* p); // 外来块、重复归还返回 false
    bool       owns(const void* pData) const;
    BlockPoolStats stats() const;

private:
    quint8*                 m_pArena      = nullptr;   // 一整块连续内存
    size_t                  m_nArenaBytes = 0;
    size_t                  m_nBlockBytes = 0;
    int                     m_nCount      = 0;
    std::vector<ByteBlock>  m_vecBlocks;               // 块描述，索引即 nIndex
    std::vector<int>        m_vecFree;                 // 空闲索引栈，后进先出
    std::vector<quint8>     m_vecInUse;                // 1 = 借出中
    mutable QMutex          m_mutex;
    BlockPoolStats          m_stats;
};

// 20260902 ZJH RAII 守卫：unique_ptr 的删除器改成归还。回调里用它，异常或提前 return 都不漏块
struct ByteBlockReleaser {
    ByteBlockPool* pPool = nullptr;
    void operator()(ByteBlock* p) const { if (pPool && p) pPool->release(p); }
};
using ByteBlockGuard = std::unique_ptr<ByteBlock, ByteBlockReleaser>;

inline ByteBlockGuard acquireGuard(ByteBlockPool& pool) {
    return ByteBlockGuard(pool.acquire(), ByteBlockReleaser{&pool});
}

}
```

- [ ] **Step 4: 写 ByteBlockPool.cpp**

```cpp
#include "ByteBlockPool.h"
#include <QDebug>
#include <cstring>
#include <malloc.h>   // _aligned_malloc / _aligned_free（MSVC）

namespace quartz::foundation {

ByteBlockPool::~ByteBlockPool() {
    // 20260902 ZJH 还有块在外面就释放整块内存，等于给使用者留了野指针。
    // 这里只能告警，不能阻止：进程退出时 HImage 的释放顺序不由我们控制
    if (m_stats.nUsed > 0) {
        qWarning("ByteBlockPool destroyed with %d blocks still in use", m_stats.nUsed);
    }
    if (m_pArena) {
        _aligned_free(m_pArena);
        m_pArena = nullptr;
    }
}

bool ByteBlockPool::init(size_t nBlockBytes, int nBlockCount, QString* pErr) {
    QMutexLocker locker(&m_mutex);
    if (m_pArena) {
        if (pErr) *pErr = QStringLiteral("ByteBlockPool already initialized");
        return false;
    }
    if (nBlockBytes == 0 || nBlockCount <= 0) {
        if (pErr) *pErr = QStringLiteral("ByteBlockPool: block bytes and count must be positive");
        return false;
    }
    // 20260902 ZJH 块大小取整到 64 的倍数：每块起点都落在缓存行边界，块与块之间不共享缓存行
    const size_t nRounded = (nBlockBytes + kAlign - 1) / kAlign * kAlign;
    const size_t nTotal   = nRounded * static_cast<size_t>(nBlockCount);
    quint8* pArena = static_cast<quint8*>(_aligned_malloc(nTotal, kAlign));
    if (!pArena) {
        if (pErr) *pErr = QStringLiteral("ByteBlockPool: cannot allocate %1 bytes").arg(static_cast<qulonglong>(nTotal));
        return false;
    }
    std::memset(pArena, 0, nTotal);   // 一次性清零：新内存里可能是上个程序留下的垃圾

    m_pArena      = pArena;
    m_nArenaBytes = nTotal;
    m_nBlockBytes = nRounded;
    m_nCount      = nBlockCount;
    m_vecBlocks.resize(static_cast<size_t>(nBlockCount));
    m_vecInUse.assign(static_cast<size_t>(nBlockCount), 0);
    m_vecFree.clear();
    m_vecFree.reserve(static_cast<size_t>(nBlockCount));
    for (int i = 0; i < nBlockCount; ++i) {
        m_vecBlocks[static_cast<size_t>(i)] = ByteBlock{ m_pArena + static_cast<size_t>(i) * nRounded, nRounded, i };
    }
    // 20260902 ZJH 倒序压栈：后进先出的栈顶是 0 号块，第一次 acquire 拿到的是区首，便于调试时肉眼核对
    for (int i = nBlockCount - 1; i >= 0; --i) m_vecFree.push_back(i);

    m_stats = BlockPoolStats{};
    m_stats.nTotal      = nBlockCount;
    m_stats.nFree       = nBlockCount;
    m_stats.nBlockBytes = nRounded;
    if (pErr) pErr->clear();
    return true;
}

ByteBlock* ByteBlockPool::acquire() {
    QMutexLocker locker(&m_mutex);
    if (m_vecFree.empty()) {
        ++m_stats.nFailed;
        return nullptr;
    }
    const int nIndex = m_vecFree.back();
    m_vecFree.pop_back();
    m_vecInUse[static_cast<size_t>(nIndex)] = 1;
    m_stats.nFree = static_cast<int>(m_vecFree.size());
    ++m_stats.nUsed;
    if (m_stats.nUsed > m_stats.nPeakUsed) m_stats.nPeakUsed = m_stats.nUsed;
    return &m_vecBlocks[static_cast<size_t>(nIndex)];
}

bool ByteBlockPool::release(ByteBlock* p) {
    if (!p) return false;
    QMutexLocker locker(&m_mutex);
    const int nIndex = p->nIndex;
    // 20260902 ZJH 三重校验：序号在范围内、地址就是本池那个描述符、当前确实借出中。任一不满足都是别人的块或重复归还
    if (nIndex < 0 || nIndex >= m_nCount) return false;
    if (p != &m_vecBlocks[static_cast<size_t>(nIndex)]) return false;
    if (!m_vecInUse[static_cast<size_t>(nIndex)]) return false;
    m_vecInUse[static_cast<size_t>(nIndex)] = 0;
    m_vecFree.push_back(nIndex);
    m_stats.nFree = static_cast<int>(m_vecFree.size());
    --m_stats.nUsed;
    return true;
}

bool ByteBlockPool::owns(const void* pData) const {
    QMutexLocker locker(&m_mutex);
    if (!m_pArena || !pData) return false;
    const quint8* p = static_cast<const quint8*>(pData);
    return p >= m_pArena && p < m_pArena + m_nArenaBytes;
}

BlockPoolStats ByteBlockPool::stats() const {
    QMutexLocker locker(&m_mutex);
    return m_stats;
}

}
```

- [ ] **Step 5: 加进 foundation/CMakeLists.txt，编译并跑**

在 `add_library(quartz_foundation STATIC ...)` 列表加 `ByteBlockPool.h`、`ByteBlockPool.cpp`。
Run: `cmake --build --preset debug --target quartz_tests` 然后 `build\Debug\quartz_tests.exe -tc="*ByteBlockPool*"`
Expected: `test cases: 5 | 5 passed | 0 failed`；不带过滤总数 24 全绿。

- [ ] **Step 6: 提交**

```powershell
git add "src/00工程底座/CMakeLists.txt" "src/00工程底座/ByteBlockPool.h" "src/00工程底座/ByteBlockPool.cpp" src/tests/CMakeLists.txt src/tests/TestByteBlockPool.cpp
git commit -m "feat(foundation): 固定块内存池与 RAII 守卫

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 7: 跑测试脚本、验收记录与文档收尾

**Files:**
- Create: `scripts/run_tests.ps1`
- Create: `docs/验收记录-S0a.md`
- Modify: `README.md`（当前状态一段）
- Modify: `DEVLOG.md`（新增条目）
- Modify: `HANDOFF.md`（已完成与下一步）

**Interfaces:**
- Produces: `scripts/run_tests.ps1 [-Config Debug|Release] [-Filter <doctest -tc 表达式>]`，打印 doctest 汇总行并以失败条数作为退出码。

- [ ] **Step 1: 写 scripts/run_tests.ps1**（纯 ASCII，避免 PowerShell 5.1 无 BOM 时按 ANSI 解析中文）

```powershell
param(
    [string]$Config = "Debug",
    [string]$Filter = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

& cmake --build --preset ($Config.ToLower()) --target quartz_tests
if ($LASTEXITCODE -ne 0) { Write-Host "BUILD FAILED"; exit 2 }

$exe = Join-Path $root "build\$Config\quartz_tests.exe"
$exeArgs = @()
if ($Filter -ne "") { $exeArgs += "-tc=$Filter" }
$output = & $exe @exeArgs
$output | ForEach-Object { Write-Host $_ }

# doctest summary line: "[doctest] test cases: N | N passed | M failed | K skipped"
$pattern = "test cases:\s+(\d+)\s+\|\s+(\d+)\s+passed\s+\|\s+(\d+)\s+failed"
$line = ($output | Where-Object { $_ -match $pattern } | Select-Object -First 1)
if (-not $line) { Write-Host "NO SUMMARY LINE - tests did not run"; exit 3 }
$null = ([string]$line) -match $pattern
$total = [int]$Matches[1]; $passed = [int]$Matches[2]; $failed = [int]$Matches[3]
Write-Host ("RESULT total={0} passed={1} failed={2}" -f $total, $passed, $failed)
exit $failed
```

- [ ] **Step 2: 跑脚本**

Run: `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1`
Expected: 末行 `RESULT total=24 passed=24 failed=0`，退出码 0。

- [ ] **Step 3: 写 docs/验收记录-S0a.md**

```markdown
# S0-a 验收记录：骨架、队列与池

> 记录时间：（填写实际时间）
> 对应计划：docs/superpowers/plans/2026-09-02-quartz-s0a-foundation-queues-pools.md
> 自动化基线：scripts/run_tests.ps1 → total=24 passed=24 failed=0

| # | 验收项 | 判定 | 证据 |
|---|---|---|---|
| 1 | 配置期不需要 HALCON 与 OpenCV，只找 Qt6::Core 与 doctest | 通过 | cmake --preset vs2026 输出 |
| 2 | 全部 target 带 HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN | 通过 | 顶层 add_compile_definitions |
| 3 | SPSC 队列 1 生产 1 消费 100000 项顺序不乱、零丢弃 | 通过 | TestSpscRingQueue |
| 4 | 有界队列 DropOldest 丢最旧、帧龄过期、stop 唤醒 | 通过 | TestBoundedQueue |
| 5 | 对象池后进先出、reset 归还、拒绝外来与重复归还 | 通过 | TestObjectPool |
| 6 | 固定块内存池 64 字节对齐、拒绝外来与重复归还、并发不串块 | 通过 | TestByteBlockPool |
| 7 | 池被析构时仍有块在外会告警 | 部分 | 只有 qWarning，无自动化断言；S0-b 接 Logger 后补 |
```

- [ ] **Step 4: 更新 README.md 当前状态段、DEVLOG.md、HANDOFF.md**

README 里把「当前状态：**设计阶段**……仓库里还没有任何代码」改为「当前状态：**S0-a 完成**（骨架、队列与池，24 项测试全绿），S0-b 进行中」，并在 ② 目录导览之后加一节「③ 怎么编与怎么跑测试」，内容为 Task 1 Step 5 与 Task 7 Step 2 的命令。
DEVLOG 按 CLAUDE.md 格式加一条：修改文件列出本计划创建的全部文件，修改类型「新增」，修改内容一句话「S0-a：CMake 骨架、doctest、时钟、路径、SPSC 队列、有界队列、对象池、固定块内存池」。
HANDOFF 的「已完成」加 S0-a，「下次会话」改为「按 S0-b 计划做 WorkerHost、Logger、Watchdog、CrashGuard」。

- [ ] **Step 5: 提交**

```powershell
git add scripts/run_tests.ps1 "docs/验收记录-S0a.md" README.md DEVLOG.md HANDOFF.md
git commit -m "docs: S0-a 验收记录、跑测试脚本与状态更新

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

## 自查

**规格覆盖**：设计文档 §4 表格里 10 个件，本计划覆盖课时 1 的 `FramePtr` 之外的 2、3、4、6 四个件（`FramePtr` 是 `Frame` 的别名，随 S0-b 的 `quartz_abi.dll` 一起做）与 Clock、Paths；WorkerHost、Logger、CrashGuard、Watchdog 明确归 S0-b。§4.1 的 `DropPolicy::Block` 与六项统计、§4.2 的 2 的幂与缓存行对齐、§4.3 的不自动扩容与块数估算注释都有对应任务。

**占位符扫描**：验收记录里「记录时间：（填写实际时间）」是执行时填写的运行期事实，不是设计占位；其余无 TBD。

**类型一致性**：`QueueStats` 六字段名在 Task 4 的头文件与测试一致；`BlockPoolStats::nBlockBytes` 在 Task 6 头文件、实现与测试一致；`PoolHandle`/`acquireHandle` 与 `ByteBlockGuard`/`acquireGuard` 命名对称；测试计数累加 1 → 3 → 7 → 13 → 19 → 24 与各任务 Expected 一致。
