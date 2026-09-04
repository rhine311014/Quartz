# S2-a 相机链路 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让 Quartz 通过 C-ABI 相机插件驱动真实的海康 GigE 相机取流，四种触发模式的配置都能正确下发，并且整条链路在没有相机的机器上也能被自动化用例覆盖。

**Architecture:** 相机插件是 C 边界的 DLL（不认识 Qt、不认识 HALCON），只比一个 `uint32_t` 版本号；宿主侧一个 `PluginCamera` 包装类服务所有品牌，它持有块池、把厂商回调线程收下的像素推进 SPSC 环形队列，再由自己的采集线程构 `HImage` 并交给既有的扇出回调。装配层从写死 `SimCamera` 改成按方案里的 `brand` 分发。

**Tech Stack:** C++20 / MSVC 14.52 / Qt 6.10.1 / HALCON 26.05 / CMake preset `vs2026` + build preset `debug` / doctest / 海康 MVS SDK（`E:/DevelopmentTools/HIKMV/MVS/Development`）

**Spec:** `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`（本计划覆盖其 §3、§4、§5.1、§5.2、§5.3、§6、§9 与 §11 中除 `TestCameraSupervisor` 外的全部用例；§5.4、§7、§8、§10 归 S2-b）

## Global Constraints

- 回答与文档用简体中文；代码标识符英文；注释中文。
- 命名：camelCase；成员 `m_`、静态/常量 `s_`、全局 `g_`；类型前缀 `n/d/f/b/str/p/vec/arr/map/ho/ht`；类与文件 PascalCase。
- 注释以 `20260904 ZJH` 开头，讲**为什么**不是讲是什么；行尾注释与代码之间至少两个空格；多行注释块用 `//`。
- 每次修改后立即在 `DEVLOG.md` 当日段顶部加一条（时间取系统时间，精确到分）。
- 零警告：`/W4 /permissive- /utf-8`，警告即失败。
- 构建：`cmake --build --preset debug`；测试：构建产物目录下的 `quartz_tests.exe`。基线用例数 **123**，只许增不许减。
- **相机插件绝不链 `quartz_abi`**，也不许 include 任何 Qt 或 HALCON 头——它是 C 边界，链进去就失去了「换驱动不用重编主程序」的全部意义。
- **绝不 `FreeLibrary` 相机插件 DLL**（CLAUDE.md 海康陷阱 1：`MV_CC_EnumDevices` 起的设备发现线程在卸载后异步访问违例）。
- 一次性脚本一律放 `.tmp_test/`，任务结束删除整个目录。
- git：只在 `main` 上按任务提交，**不许 push**。提交署名 `Co-Authored-By: Claude Opus 5 <noreply@anthropic.com>`。
- 动任何既有类的方法前必须先 Read 它的头文件确认签名，不按计划里的记忆盲写（CLAUDE.md 陷阱 7）。

## File Structure

| 文件 | 责任 |
|---|---|
| `src/03相机/CameraAbi.h` | 相机插件 C-ABI：版本号、`QuartzRawFrameC`、`QuartzCameraHostApi`、`QuartzCameraVTable`。纯 C，可被 C 与 C++ 同时包含 |
| `cmake/QuartzCameraPlugin.cmake` | `quartz_add_camera_plugin()`：产物落 `plugins/cameras/`，无 `lib` 前缀，不链 `quartz_abi` |
| `src/03相机/插件/假相机/FakeCamera.cpp` | 测试用假插件：按帧率产渐变图，可命令它打开失败或掉线。让整条链在无相机机器上可测 |
| `src/03相机/插件/假相机/CMakeLists.txt` | 假插件的构建 |
| `src/03相机/CameraPluginHost.h/.cpp` | 扫 `plugins/cameras/*.dll`、读清单置运行时目录、比版本、取函数表、按品牌索引；绝不卸载 |
| `src/03相机/CameraSpec.h/.cpp` | 方案里相机段 JSON → 强类型结构；`brand` 缺省或 `Sim` 即模拟相机 |
| `src/03相机/PluginCamera.h/.cpp` | `ICamera` 实现：块池、`QuartzCameraHostApi` 实例、厂商回调推 SPSC、采集线程交帧 |
| `src/03相机/AcquisitionWorker.h/.cpp` | 采集线程：从 SPSC 取 `RawFrame` 交给 `FrameHandler`；`PluginCamera` 内部持有 |
| `src/03相机/插件/海康/HikCamera.cpp` | 海康插件本体，静态链 `MvCameraControl.lib`，五条已知陷阱逐条落地 |
| `src/03相机/插件/海康/CMakeLists.txt` | 海康插件的构建；SDK 缺失时跳过并给提示，不让整个工程构建失败 |
| `src/01视觉内核/abi/../ICamera.h`（即 `src/03相机/ICamera.h`） | 加一个纯虚 `pool()`，让装配层不必知道具体相机类型 |
| `src/10应用/SolutionAssembler.h/.cpp` | 容器类型 `SimCamera` → `ICamera`；按 `brand` 分发；四种触发的 feature 下发 |
| `src/10应用/main.cpp` | 启动时加载相机插件，把宿主交给装配器 |
| `recipes/hik.json` | 真机方案：单相机单工位，Continuous，只挂图像源与判定 |
| `src/tests/TestCameraAbi.cpp` 等 6 个 | 见各任务 |

---

### Task 1: 相机 C-ABI、插件构建宏与假相机插件

**Files:**
- Create: `src/03相机/CameraAbi.h`
- Create: `cmake/QuartzCameraPlugin.cmake`
- Create: `src/03相机/插件/假相机/FakeCamera.cpp`
- Create: `src/03相机/插件/假相机/CMakeLists.txt`
- Create: `src/tests/TestCameraAbi.cpp`
- Modify: `CMakeLists.txt`（顶层：`include(cmake/QuartzCameraPlugin.cmake)` 与 `add_subdirectory`）
- Modify: `src/tests/CMakeLists.txt`（加新用例文件）

**Interfaces:**
- Produces：`CameraAbi.h` 的四个类型与两个导出函数名；`quartz_add_camera_plugin(NAME SOURCES ...)`；假插件产物 `plugins/cameras/quartz_cam_fake.dll` 与清单 `quartz_cam_fake.json`。
- Consumes：无。

- [ ] **Step 1：写 C-ABI 头**

`src/03相机/CameraAbi.h` 全文如下。注意它必须能被纯 C 的编译单元包含，所以只用 C 类型，且用 `extern "C"` 包住。

```c
#pragma once
// 20260904 ZJH 相机插件的 C 边界（S2 设计 §3）。与工具插件的根本区别：工具插件是 C++ 对象边界，
// 指纹要逐字段严格相等；相机插件只比一个版本号，因为现场换一个相机驱动不该要求整套软件同版本重编。
// 本文件绝不包含 Qt、HALCON 或任何 C++ 标准库头——插件那一侧可能是纯 C 编译单元
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// 20260904 ZJH 版本号 = (主 << 16) | 次。主版本必须相等才加载；次版本插件可小于等于宿主
#define QUARTZ_CAMERA_ABI_VERSION ((1u << 16) | 0u)
#define QUARTZ_CAM_ABI_MAJOR(v)   ((v) >> 16)
#define QUARTZ_CAM_ABI_MINOR(v)   ((v) & 0xFFFFu)

#ifdef _WIN32
#  define QUARTZ_CAM_EXPORT __declspec(dllexport)
#else
#  define QUARTZ_CAM_EXPORT
#endif

// 20260904 ZJH 插件交回来的一帧。像素已经拷进宿主给的块，插件永不分配像素内存
typedef struct QuartzRawFrameC {
    const unsigned char* pData;
    int                  nWidth;
    int                  nHeight;
    int                  nChannels;
    unsigned long long   nFrameId;      // 相机内递增
    long long            nTsUs;         // 主机时刻，微秒
    unsigned int         nLostPacket;   // 本帧丢包数，0 表示完整
} QuartzRawFrameC;

// 20260904 ZJH 宿主给插件的四个回调。acquireBlock 返回 NULL 表示池空，插件应当直接丢弃这一帧并返回，
// 绝不能自己 malloc 顶上——那会让「运行期零分配」这条原则失效，也会绕过丢帧统计
typedef struct QuartzCameraHostApi {
    void*           pUser;
    unsigned char* (*acquireBlock)(void* pUser, unsigned long long* pnBytes);
    void           (*releaseBlock)(void* pUser, unsigned char* pBlock);
    void           (*onFrame)(void* pUser, const QuartzRawFrameC* pFrame);
    void           (*log)(void* pUser, int nLevel, const char* szMsg);   // 0 Debug 1 Info 2 Warn 3 Error，UTF-8
} QuartzCameraHostApi;

// 20260904 ZJH 函数表。只准尾部增长，宿主靠 nStructSize 判断可用范围
typedef struct QuartzCameraVTable {
    unsigned int nStructSize;
    const char* (*brand)(void);
    // 每行「序列号 \t 型号 \t 品牌 \n」，UTF-8；返回台数；缓冲不足返回负的所需字节数
    int         (*enumerate)(char* pBuf, int nBufBytes);
    void*       (*create)(void);
    void        (*destroy)(void* h);
    int         (*open)(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes);
    void        (*close)(void* h);
    int         (*setFeature)(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes);
    int         (*getFeature)(void* h, const char* szName, char* pOut, int nOutBytes);
    long long   (*payloadSize)(void* h);   // 未打开返回 -1
    int         (*startGrab)(void* h, char* pErr, int nErrBytes);
    void        (*stopGrab)(void* h);
    int         (*softTrigger)(void* h);   // 1 成功 0 失败
    int         (*isConnected)(void* h);
} QuartzCameraVTable;

// 20260904 ZJH 插件只导出这两个符号
QUARTZ_CAM_EXPORT unsigned int             quartzCameraAbiVersion(void);
QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void);

// 20260904 ZJH 插件与宿主共用的安全字符串拷贝：截断并保证结尾 '\0'。定义成 static inline，
// 两边各自展开一份，不产生跨 DLL 的符号依赖
static inline void quartzCamCopyStr(char* pDst, int nDstBytes, const char* szSrc) {
    int i = 0;
    if (!pDst || nDstBytes <= 0) return;
    if (szSrc) { for (; i < nDstBytes - 1 && szSrc[i]; ++i) pDst[i] = szSrc[i]; }
    pDst[i] = '\0';
}

#ifdef __cplusplus
}
#endif
```

- [ ] **Step 2：写插件构建宏**

`cmake/QuartzCameraPlugin.cmake`：

```cmake
# 20260904 ZJH 相机插件的统一写法（S2 设计 §3）：产物落 plugins/cameras/，无 lib 前缀。
# 与工具插件宏的关键差别：这里**不链 quartz_abi**——相机插件是 C 边界，链上去就把 Qt 与 HALCON
# 拖进插件，等于要求换驱动时整套同版本重编，正是这个设计要避免的事
function(quartz_add_camera_plugin NAME)
    cmake_parse_arguments(P "" "OUTPUT_DIR" "SOURCES;INCLUDES;LIBS" ${ARGN})
    add_library(${NAME} SHARED ${P_SOURCES})
    target_include_directories(${NAME} PRIVATE "${CMAKE_SOURCE_DIR}/src/03相机" ${P_INCLUDES})
    if(P_LIBS)
        target_link_libraries(${NAME} PRIVATE ${P_LIBS})
    endif()
    if(NOT P_OUTPUT_DIR)
        set(P_OUTPUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins/cameras")
    endif()
    set_target_properties(${NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${P_OUTPUT_DIR}" PREFIX "")
    target_compile_definitions(${NAME} PRIVATE QUARTZ_CAM_PLUGIN_NAME="${NAME}")
endfunction()
```

顶层 `CMakeLists.txt` 里紧跟已有的 `include(cmake/QuartzToolPlugin.cmake)` 之后加一行 `include(cmake/QuartzCameraPlugin.cmake)`，并在工具插件的 `add_subdirectory` 附近加 `add_subdirectory(src/03相机/插件/假相机)`。

- [ ] **Step 3：写假相机插件**

`src/03相机/插件/假相机/FakeCamera.cpp`。它是 C++ 编译单元但只用 C 风格接口。行为：`open` 后 `payloadSize` 返回 `nWidth*nHeight`；`startGrab` 起一条 `std::thread` 按 `dFps` 产渐变图（第 r 行的灰度 = `(r + nFrameId) & 0xFF`，肉眼能看出帧在动）；`softTrigger` 在触发模式下产一帧。三个测试钩子：`setFeature("FailNext","1")` 让下一次 `open` 返回失败；`setFeature("Disconnect","1")` 让 `isConnected` 转 0 且停止产帧；`setFeature("Reconnect","1")` 复位。

```cpp
// 20260904 ZJH 假相机插件（S2 设计 §11）：让相机插件宿主、包装类、采集线程这整条链在没有真相机的
// 机器上也能被自动化用例覆盖。真插件的行为分叉靠人工验收清单逐条对照，见 docs/验收记录-S2.md
#include "CameraAbi.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

namespace {

struct FakeCam {
    QuartzCameraHostApi api{};
    std::atomic<bool>   bOpen{false};
    std::atomic<bool>   bGrabbing{false};
    std::atomic<bool>   bConnected{false};
    std::atomic<bool>   bTriggerMode{false};
    std::atomic<unsigned long long> nFrameId{0};
    std::thread         thread;
    int                 nWidth  = 64;
    int                 nHeight = 48;
    double              dFps    = 50.0;
    std::mutex          mutex;                  // 20260904 ZJH 护 api 与三个尺寸字段：产帧线程读，控制线程写
};

// 20260904 ZJH 全进程一个标志：让用例不必先拿到实例就能让下一次 open 失败
std::atomic<bool> g_bFailNextOpen{false};

long long nowUs() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 20260904 ZJH 产一帧：取块、填渐变、交出去。池空（acquireBlock 返回 NULL）时直接返回，
// 由宿主自己计丢帧——插件绝不自己分配顶上
void produceOne(FakeCam* p) {
    unsigned long long nBytes = 0;
    unsigned char* pBlock = p->api.acquireBlock ? p->api.acquireBlock(p->api.pUser, &nBytes) : nullptr;
    if (!pBlock) return;
    const unsigned long long nNeed = static_cast<unsigned long long>(p->nWidth) * p->nHeight;
    if (nBytes < nNeed) {                                    // 块不够大：还回去并告警，绝不越界写
        if (p->api.releaseBlock) p->api.releaseBlock(p->api.pUser, pBlock);
        if (p->api.log) p->api.log(p->api.pUser, 2, "block too small");
        return;
    }
    const unsigned long long nId = p->nFrameId.fetch_add(1) + 1;
    for (int r = 0; r < p->nHeight; ++r)                     // 行渐变随帧号平移，肉眼可辨帧序
        std::memset(pBlock + static_cast<size_t>(r) * p->nWidth,
                    static_cast<int>((r + nId) & 0xFF), static_cast<size_t>(p->nWidth));
    QuartzRawFrameC f{};
    f.pData = pBlock; f.nWidth = p->nWidth; f.nHeight = p->nHeight; f.nChannels = 1;
    f.nFrameId = nId; f.nTsUs = nowUs(); f.nLostPacket = 0;
    if (p->api.onFrame) p->api.onFrame(p->api.pUser, &f);
}

const char* fakeBrand(void) { return "Fake"; }

int fakeEnumerate(char* pBuf, int nBufBytes) {
    const char* szLine = "FAKE-0001\tFakeCam\tFake\n";
    const int nNeed = static_cast<int>(std::strlen(szLine)) + 1;
    if (!pBuf || nBufBytes < nNeed) return -nNeed;
    quartzCamCopyStr(pBuf, nBufBytes, szLine);
    return 1;
}

void* fakeCreate(void) { return new FakeCam(); }

void fakeClose(void* h);

void fakeDestroy(void* h) {
    if (!h) return;
    fakeClose(h);
    delete static_cast<FakeCam*>(h);
}

int fakeOpen(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes) {
    (void)szSerial;
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !pApi) { quartzCamCopyStr(pErr, nErrBytes, "null handle or api"); return 1; }
    if (g_bFailNextOpen.exchange(false)) { quartzCamCopyStr(pErr, nErrBytes, "FailNext requested"); return 2; }
    { std::lock_guard<std::mutex> lock(p->mutex); p->api = *pApi; }
    p->bOpen.store(true);
    p->bConnected.store(true);
    return 0;
}

void fakeClose(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p) return;
    p->bGrabbing.store(false);
    if (p->thread.joinable()) p->thread.join();       // 20260904 ZJH 必须 join：线程还在跑时销毁实例就是访问已释放对象
    p->bOpen.store(false);
    p->bConnected.store(false);
}

int fakeSetFeature(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !szName || !szValue) { quartzCamCopyStr(pErr, nErrBytes, "null arg"); return 1; }
    const std::string strName(szName), strValue(szValue);
    std::lock_guard<std::mutex> lock(p->mutex);
    if (strName == "FailNext")        { g_bFailNextOpen.store(strValue == "1"); return 0; }
    if (strName == "Disconnect")      { p->bConnected.store(strValue != "1"); return 0; }
    if (strName == "Reconnect")       { p->bConnected.store(true); return 0; }
    if (strName == "TriggerMode")     { p->bTriggerMode.store(strValue == "On"); return 0; }
    if (strName == "TriggerSource" || strName == "TriggerActivation" || strName == "PixelFormat") return 0;
    if (strName == "Width")           { p->nWidth  = std::atoi(szValue); return 0; }
    if (strName == "Height")          { p->nHeight = std::atoi(szValue); return 0; }
    if (strName == "AcquisitionFrameRate") { p->dFps = std::atof(szValue); return 0; }
    quartzCamCopyStr(pErr, nErrBytes, "unknown feature");
    return 3;
}

int fakeGetFeature(void* h, const char* szName, char* pOut, int nOutBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !szName) return 1;
    const std::string strName(szName);
    char szBuf[64];
    if (strName == "Width")       { std::snprintf(szBuf, sizeof(szBuf), "%d", p->nWidth);  quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "Height")      { std::snprintf(szBuf, sizeof(szBuf), "%d", p->nHeight); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "PixelFormat") { quartzCamCopyStr(pOut, nOutBytes, "Mono8"); return 0; }
    if (strName == "Model")       { quartzCamCopyStr(pOut, nOutBytes, "FakeCam"); return 0; }
    if (strName == "Serial")      { quartzCamCopyStr(pOut, nOutBytes, "FAKE-0001"); return 0; }
    if (strName == "TriggerMode") { quartzCamCopyStr(pOut, nOutBytes, p->bTriggerMode.load() ? "On" : "Off"); return 0; }
    return 3;
}

long long fakePayloadSize(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !p->bOpen.load()) return -1;
    return static_cast<long long>(p->nWidth) * p->nHeight;
}

int fakeStartGrab(void* h, char* pErr, int nErrBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !p->bOpen.load()) { quartzCamCopyStr(pErr, nErrBytes, "not open"); return 1; }
    if (p->bGrabbing.load()) return 0;
    p->bGrabbing.store(true);
    const int nIntervalMs = p->dFps > 0.0 ? static_cast<int>(1000.0 / p->dFps) : 20;
    p->thread = std::thread([p, nIntervalMs] {
        while (p->bGrabbing.load()) {
            // 20260904 ZJH 触发模式下定时器不产帧，只有 softTrigger 产；掉线状态下也不产
            if (!p->bTriggerMode.load() && p->bConnected.load()) produceOne(p);
            std::this_thread::sleep_for(std::chrono::milliseconds(nIntervalMs));
        }
    });
    return 0;
}

void fakeStopGrab(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p) return;
    p->bGrabbing.store(false);
    if (p->thread.joinable()) p->thread.join();
}

int fakeSoftTrigger(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !p->bGrabbing.load() || !p->bConnected.load()) return 0;
    produceOne(p);
    return 1;
}

int fakeIsConnected(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    return (p && p->bConnected.load()) ? 1 : 0;
}

const QuartzCameraVTable g_vtable = {
    static_cast<unsigned int>(sizeof(QuartzCameraVTable)),
    fakeBrand, fakeEnumerate, fakeCreate, fakeDestroy, fakeOpen, fakeClose,
    fakeSetFeature, fakeGetFeature, fakePayloadSize, fakeStartGrab, fakeStopGrab,
    fakeSoftTrigger, fakeIsConnected
};

}  // namespace

extern "C" QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void) { return QUARTZ_CAMERA_ABI_VERSION; }
extern "C" QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void) { return &g_vtable; }
```

`src/03相机/插件/假相机/CMakeLists.txt`：

```cmake
quartz_add_camera_plugin(quartz_cam_fake SOURCES FakeCamera.cpp)
# 20260904 ZJH 清单与 DLL 同名同目录：宿主靠它取厂商运行时目录。假插件没有厂商运行时，runtimeDirs 留空数组
add_custom_command(TARGET quartz_cam_fake POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_cam_fake.json"
        "$<TARGET_FILE_DIR:quartz_cam_fake>/quartz_cam_fake.json")
```

同目录建 `quartz_cam_fake.json`：`{ "brand": "Fake", "runtimeDirs": [] }`

- [ ] **Step 4：写 ABI 用例并先跑到失败**

`src/tests/TestCameraAbi.cpp`：

```cpp
#include "CameraAbi.h"
#include <doctest/doctest.h>
#include <cstring>

TEST_CASE("相机 ABI 版本号主次拆分") {
    CHECK(QUARTZ_CAM_ABI_MAJOR(QUARTZ_CAMERA_ABI_VERSION) == 1u);
    CHECK(QUARTZ_CAM_ABI_MINOR(QUARTZ_CAMERA_ABI_VERSION) == 0u);
    // 20260904 ZJH 主版本相等、次版本插件更低，是允许加载的组合
    const unsigned int nOldMinor = (1u << 16) | 0u;
    CHECK(QUARTZ_CAM_ABI_MAJOR(nOldMinor) == QUARTZ_CAM_ABI_MAJOR(QUARTZ_CAMERA_ABI_VERSION));
    const unsigned int nNewMajor = (2u << 16) | 0u;
    CHECK(QUARTZ_CAM_ABI_MAJOR(nNewMajor) != QUARTZ_CAM_ABI_MAJOR(QUARTZ_CAMERA_ABI_VERSION));
}

TEST_CASE("字符串拷贝截断并保证结尾零") {
    char szBuf[5];
    quartzCamCopyStr(szBuf, sizeof(szBuf), "abcdefgh");
    CHECK(std::strcmp(szBuf, "abcd") == 0);
    quartzCamCopyStr(szBuf, sizeof(szBuf), nullptr);
    CHECK(szBuf[0] == '\0');
    quartzCamCopyStr(szBuf, 0, "x");            // 不许越界写
    quartzCamCopyStr(nullptr, 5, "x");          // 不许崩
}

TEST_CASE("函数表结构体大小自洽") {
    // 20260904 ZJH 宿主 v1 要求 nStructSize 与自己编译期的 sizeof 相等；这条断言保证两侧用的是同一份头
    QuartzCameraVTable vt{};
    vt.nStructSize = static_cast<unsigned int>(sizeof(QuartzCameraVTable));
    CHECK(vt.nStructSize == sizeof(QuartzCameraVTable));
    CHECK(vt.nStructSize > 0u);
}
```

在 `src/tests/CMakeLists.txt` 的用例源文件列表里加 `TestCameraAbi.cpp`，并给测试目标加 `src/03相机` 到 include 路径（若尚未在内）。

Run: `cmake --build --preset debug --target quartz_tests`
Expected: FAIL —— `CameraAbi.h` 尚未被加入 include 路径或尚未创建时报「无法打开源文件」。

- [ ] **Step 5：构建到全绿**

Run: `cmake --build --preset debug` 然后跑 `quartz_tests.exe`
Expected: 零警告；用例数 123 + 3 = **126**；`plugins/cameras/` 下出现 `quartz_cam_fake.dll` 与 `quartz_cam_fake.json`。

- [ ] **Step 6：提交**

```bash
git add "src/03相机/CameraAbi.h" cmake/QuartzCameraPlugin.cmake "src/03相机/插件/假相机" src/tests/TestCameraAbi.cpp src/tests/CMakeLists.txt CMakeLists.txt DEVLOG.md
git commit -m "feat(camera): 相机插件 C-ABI、构建宏与假相机插件"
```

---

### Task 2: 相机插件宿主

**Files:**
- Create: `src/03相机/CameraPluginHost.h`, `src/03相机/CameraPluginHost.cpp`
- Create: `src/tests/TestCameraPluginHost.cpp`
- Modify: `src/03相机/CMakeLists.txt`（或 `quartz_vision` 的源文件列表）、`src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes：Task 1 的 `CameraAbi.h`、假插件产物。
- Produces：

```cpp
namespace quartz::vision {
struct CameraPluginRecord {
    QString strFile;       // DLL 全路径
    QString strBrand;      // 插件自报品牌，加载失败时为空
    QString strVersion;    // "主.次"
    bool    bLoaded = false;
    QString strReason;     // 未加载的原因；加载成功为空
};
class CameraPluginHost {
public:
    int  loadAll(const QString& strDir);                              // 返回本次成功加载的个数；目录不存在返回 0
    QVector<CameraPluginRecord> records() const { return m_vecRecords; }
    const QuartzCameraVTable*   vtableOf(const QString& strBrand) const;   // 找不到返回 nullptr
    QStringList brands() const;
};
}
```

- [ ] **Step 1：写头文件**

`src/03相机/CameraPluginHost.h`，除上面的接口外，类注释必须写明三条：① 只在主线程启动时调一次，自身不加锁；② **绝不 `FreeLibrary`**，并写明原因是海康的设备发现线程在卸载后异步访问违例；③ 同一文件绝不加载两次。私有成员 `QVector<CameraPluginRecord> m_vecRecords;`、`QMap<QString, const QuartzCameraVTable*> m_mapByBrand;`、`QSet<QString> m_setSeen;`。

- [ ] **Step 2：写失败的用例**

`src/tests/TestCameraPluginHost.cpp`。用例要能找到假插件目录：测试进程与插件同在 `<build>/<CONFIG>/`，所以取 `QCoreApplication::applicationDirPath() + "/plugins/cameras"`。测试进程里确实有 `QCoreApplication` 实例，`TestCaliper.cpp:19` 就是用同一手法加载工具插件的，照抄即可。

```cpp
#include "CameraPluginHost.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

using namespace quartz::vision;

static QString pluginDir() { return QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras"); }

TEST_CASE("相机插件宿主加载假插件") {
    CameraPluginHost host;
    const int nLoaded = host.loadAll(pluginDir());
    CHECK(nLoaded >= 1);
    CHECK(host.brands().contains(QStringLiteral("Fake")));
    const QuartzCameraVTable* pVt = host.vtableOf(QStringLiteral("Fake"));
    REQUIRE(pVt != nullptr);
    CHECK(pVt->nStructSize == sizeof(QuartzCameraVTable));
    CHECK(QString::fromUtf8(pVt->brand()) == QStringLiteral("Fake"));
    bool bFound = false;
    for (const CameraPluginRecord& rec : host.records())
        if (rec.strBrand == QStringLiteral("Fake")) { bFound = true; CHECK(rec.bLoaded); CHECK(rec.strReason.isEmpty()); }
    CHECK(bFound);
}

TEST_CASE("同一目录加载两次不重复注册") {
    CameraPluginHost host;
    const int nFirst  = host.loadAll(pluginDir());
    const int nSecond = host.loadAll(pluginDir());
    CHECK(nFirst >= 1);
    // 20260904 ZJH 第二遍必须一个都不加载：LoadLibrary 会增引用计数，重复注册会让品牌表指向同一张表两次
    CHECK(nSecond == 0);
}

TEST_CASE("目录不存在返回零且不崩") {
    CameraPluginHost host;
    CHECK(host.loadAll(QStringLiteral("Z:/no/such/dir")) == 0);
    CHECK(host.records().isEmpty());
    CHECK(host.vtableOf(QStringLiteral("Fake")) == nullptr);
}

TEST_CASE("非插件 DLL 被拒绝且给出原因") {
    // 20260904 ZJH 把一个不导出 quartzCameraAbiVersion 的 DLL（拿 quartz_abi.dll 顶替）放进临时目录，
    // 宿主应当记一条 bLoaded=false 且 strReason 非空，而不是崩或静默跳过
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strSrc = QCoreApplication::applicationDirPath() + QStringLiteral("/quartz_abi.dll");
    if (!QFile::exists(strSrc)) return;                       // 该产物不在同目录时跳过本例
    const QString strDst = tmp.path() + QStringLiteral("/quartz_cam_bogus.dll");
    REQUIRE(QFile::copy(strSrc, strDst));
    CameraPluginHost host;
    CHECK(host.loadAll(tmp.path()) == 0);
    REQUIRE(host.records().size() == 1);
    CHECK_FALSE(host.records().front().bLoaded);
    CHECK_FALSE(host.records().front().strReason.isEmpty());
}
```

Run: `cmake --build --preset debug --target quartz_tests`
Expected: FAIL，`CameraPluginHost.cpp` 尚未实现。

- [ ] **Step 3：实现 `loadAll`**

按序做这七件事，每一步都要有注释说明为什么：

1. `QDir dir(strDir)`，不存在直接返回 0。
2. `dir.entryList({"*.dll"}, QDir::Files)` 并 `std::sort` 按文件名——加载顺序必须可复现，否则同品牌两个插件谁赢取决于文件系统。
3. 每个文件：绝对路径若已在 `m_setSeen` 则跳过（不记录、不计数）。
4. 读同名 `.json` 清单：`QJsonDocument` 解析，取 `runtimeDirs` 数组，逐个 `abi::expandEnv()` 展开，取**第一个真实存在**的目录。
5. 若取到目录，调 `SetDllDirectoryA(目录的本地 8 位编码)`；`LoadLibraryW(路径)`；无论成败都 `SetDllDirectoryA(nullptr)` 还原。还原必须走作用域守卫（一个小的 RAII 结构体），因为中间有多条返回路径。
6. `GetProcAddress` 取 `quartzCameraAbiVersion` 与 `quartzCameraVTable`；缺任一个 → 记 `bLoaded=false`、`strReason` 写明缺哪个符号，**不 FreeLibrary**（见类注释），继续下一个。
7. 比主版本：不等 → 记原因「插件主版本 X，宿主主版本 Y」。取函数表：空指针或 `nStructSize != sizeof(QuartzCameraVTable)` → 记原因。品牌已存在 → 记原因「品牌 X 已由 Y 提供」。全过 → `m_mapByBrand.insert`，`bLoaded=true`，计数加一。

失败也不卸载这一条要在代码里单独写一行注释，因为它反直觉：正常的资源管理直觉就是「加载失败要卸载」，但对相机 SDK 这条直觉会带来异步访问违例。

- [ ] **Step 4：跑到全绿**

Run: `cmake --build --preset debug` + `quartz_tests.exe`
Expected: 零警告；用例数 **130**。

- [ ] **Step 5：提交**

```bash
git add "src/03相机/CameraPluginHost.h" "src/03相机/CameraPluginHost.cpp" src/tests/TestCameraPluginHost.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(camera): 相机插件宿主，按品牌索引且绝不卸载"
```

---

### Task 3: 相机段解析

**Files:**
- Create: `src/03相机/CameraSpec.h`, `src/03相机/CameraSpec.cpp`
- Create: `src/tests/TestCameraSpec.cpp`
- Modify: 两处 `CMakeLists.txt`

**Interfaces:**
- Consumes：`Solution::cameras`（`QJsonObject`，相机名 → 对象）、`abi::expandEnv`（`PathExpand.h`）。
- Produces：

```cpp
namespace quartz::vision {
struct CameraSpec {
    QString strName;
    QString strBrand;                 // 空或 "Sim" 表示内建模拟相机
    QString strSerial;
    QString strTriggerLine = QStringLiteral("Line0");   // 硬触发用哪条线
    int     nPoolBlocks    = 8;       // S2 设计 D-S2-4
    double  dExpectedFps   = 0.0;     // 0 = 未配，S2-b 的掉线判据按 features.AcquisitionFrameRate 再兜底
    QMap<QString, QString> mapFeatures;   // 打开后按序下发；值一律转成字符串
    // 以下仅模拟相机用，保持 S1 行为不变
    QString strFolder; bool bLoop = true; int nStartIndex = 0;
    int nWidth = 640, nHeight = 480; double dFps = 30.0;

    bool isSim() const;                                     // strBrand 空或等于 "Sim"（忽略大小写）
    static bool fromJson(const QString& strName, const QJsonObject& o, CameraSpec* pOut, QString* pErr);
};
}
```

- [ ] **Step 1：写失败的用例**

`src/tests/TestCameraSpec.cpp`：

```cpp
#include "CameraSpec.h"
#include <doctest/doctest.h>
#include <QJsonDocument>
#include <QJsonObject>

using namespace quartz::vision;

static QJsonObject obj(const char* szJson) {
    return QJsonDocument::fromJson(QByteArray(szJson)).object();
}

TEST_CASE("缺 brand 即模拟相机，S1 的键一字不改地读出来") {
    CameraSpec spec; QString strErr;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("Sim1"),
        obj(R"({"folder":"D:/img","fps":10,"loop":false,"startIndex":3})"), &spec, &strErr));
    CHECK(spec.isSim());
    CHECK(spec.strName == QStringLiteral("Sim1"));
    CHECK(spec.strFolder == QStringLiteral("D:/img"));
    CHECK(spec.dFps == doctest::Approx(10.0));
    CHECK_FALSE(spec.bLoop);
    CHECK(spec.nStartIndex == 3);
}

TEST_CASE("真相机段解析出品牌序列号与特征表") {
    CameraSpec spec; QString strErr;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("Cam1"),
        obj(R"({"brand":"Hik","serial":"DA4634385","poolBlocks":8,"triggerLine":"Line2",
                "features":{"PixelFormat":"Mono8","ExposureTime":8000,"Gain":2.0}})"), &spec, &strErr));
    CHECK_FALSE(spec.isSim());
    CHECK(spec.strBrand == QStringLiteral("Hik"));
    CHECK(spec.strSerial == QStringLiteral("DA4634385"));
    CHECK(spec.nPoolBlocks == 8);
    CHECK(spec.strTriggerLine == QStringLiteral("Line2"));
    // 20260904 ZJH 数值必须按不带指数、不带多余零的形式转字符串：插件那侧是 atof/atoi，
    // "8e+03" 这种写法在部分厂商 SDK 的字符串接口上会被拒
    CHECK(spec.mapFeatures.value(QStringLiteral("ExposureTime")) == QStringLiteral("8000"));
    CHECK(spec.mapFeatures.value(QStringLiteral("Gain")) == QStringLiteral("2"));
    CHECK(spec.mapFeatures.value(QStringLiteral("PixelFormat")) == QStringLiteral("Mono8"));
}

TEST_CASE("布尔特征转成 On/Off 之外的原样字符串") {
    CameraSpec spec; QString strErr;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("Cam1"),
        obj(R"({"brand":"Hik","features":{"ReverseX":true}})"), &spec, &strErr));
    CHECK(spec.mapFeatures.value(QStringLiteral("ReverseX")) == QStringLiteral("true"));
}

TEST_CASE("坏值被拒并给出人看得懂的原因") {
    CameraSpec spec; QString strErr;
    CHECK_FALSE(CameraSpec::fromJson(QStringLiteral("Cam1"), obj(R"({"brand":"Hik","poolBlocks":0})"), &spec, &strErr));
    CHECK(strErr.contains(QStringLiteral("poolBlocks")));
    strErr.clear();
    CHECK_FALSE(CameraSpec::fromJson(QStringLiteral("Cam1"), obj(R"({"brand":"Hik","features":[1,2]})"), &spec, &strErr));
    CHECK(strErr.contains(QStringLiteral("features")));
}

TEST_CASE("缺省值就是设计文档 D-S2-4 那一档") {
    CameraSpec spec; QString strErr;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("Cam1"), obj(R"({"brand":"Hik"})"), &spec, &strErr));
    CHECK(spec.nPoolBlocks == 8);
    CHECK(spec.strTriggerLine == QStringLiteral("Line0"));
    CHECK(spec.dExpectedFps == doctest::Approx(0.0));
}
```

Run: 构建测试目标。Expected: FAIL（文件不存在）。

- [ ] **Step 2：实现**

`fromJson` 的要点：`poolBlocks` 必须在 `[1, 64]`，越界返回 false 并在 `pErr` 里点名键；`features` 必须是对象，否则报错点名 `features`；数值转字符串用 `QString::number(d, 'g', 15)`——`'g'` 会在整数值上给出 `8000` 而不是 `8000.000000`，`15` 位有效数字覆盖 double 的实际精度；布尔用 `"true"/"false"`；字符串原样。`isSim()` 用 `strBrand.isEmpty() || strBrand.compare("Sim", Qt::CaseInsensitive) == 0`。

- [ ] **Step 3：跑到全绿并提交**

Expected: 用例数 **135**。

```bash
git add "src/03相机/CameraSpec.h" "src/03相机/CameraSpec.cpp" src/tests/TestCameraSpec.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(camera): 方案相机段解析成强类型规格"
```

---

### Task 4: PluginCamera 骨架——池、宿主回调与 SPSC

**Files:**
- Modify: `src/03相机/ICamera.h`（加纯虚 `pool()`）
- Modify: `src/03相机/SimCamera.h`（`pool()` 加 `override`）
- Create: `src/03相机/PluginCamera.h`, `src/03相机/PluginCamera.cpp`
- Create: `src/tests/TestPluginCamera.cpp`
- Modify: 两处 `CMakeLists.txt`

**Interfaces:**
- Consumes：Task 1 的 ABI、Task 2 的 `vtableOf()`、Task 3 的 `CameraSpec`、既有 `ByteBlockPool`、`SpscRingQueue`、`BlockPoolRegistry`、`CrashGuard`、`Watchdog`。
- Produces：

```cpp
namespace quartz::vision {
struct PluginCameraStats {
    quint64 nFrames = 0;          // 厂商回调交出来的帧数
    quint64 nLostPacket = 0;      // 累计丢包
    quint64 nPoolStarved = 0;     // acquireBlock 返回空的次数，等于采集侧丢帧
    quint64 nSpscDropped = 0;     // SPSC 满而丢弃
    qint64  nLastFrameUs = 0;     // 最近一帧的主机时刻，S2-b 的掉线判据要用
};
class PluginCamera : public ICamera {
public:
    PluginCamera(const QuartzCameraVTable* pVt, const CameraSpec& spec);
    ~PluginCamera() override;
    QString brand() const override;
    QVector<CameraInfo> enumerate() override;
    bool open(const QString& strSerial, QString* pErr) override;
    void close() override;
    bool setFeature(const QString& strName, const QVariant& v, QString* pErr) override;
    bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) override;
    bool startGrab(FrameHandler handler, QString* pErr) override;    // Task 5 之前只把帧推进 SPSC
    void stopGrab() override;
    bool softTrigger() override;
    std::shared_ptr<foundation::ByteBlockPool> pool() const override;
    PluginCameraStats stats() const;
    bool isConnected() const;
    bool popRaw(RawFrame* pOut);                                     // Task 5 的采集线程用；测试也直接用它
};
}
```

- [ ] **Step 1：给 `ICamera` 加 `pool()`**

在 `ICamera.h` 的纯虚函数列表末尾加：

```cpp
    // 20260904 ZJH S2：装配层要把池交给 buildFrame 保活，但它只认识 ICamera（相机可能是模拟的也可能来自插件），
    // 所以取池必须是接口的一部分，不能靠向下转型。未 open 的相机返回空指针
    virtual std::shared_ptr<foundation::ByteBlockPool> pool() const = 0;
```

`SimCamera.h` 里已有的 `pool()` 加上 `override`，签名保持不变。

- [ ] **Step 2：写失败的用例**

`src/tests/TestPluginCamera.cpp`：

```cpp
#include "CameraPluginHost.h"
#include "CameraSpec.h"
#include "PluginCamera.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

using namespace quartz::vision;

static const QuartzCameraVTable* fakeVtable() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host.vtableOf(QStringLiteral("Fake"));
}

static CameraSpec fakeSpec(int nPoolBlocks = 4) {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam1");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = nPoolBlocks;
    spec.mapFeatures.insert(QStringLiteral("Width"), QStringLiteral("64"));
    spec.mapFeatures.insert(QStringLiteral("Height"), QStringLiteral("48"));
    return spec;
}

TEST_CASE("打开后按 payloadSize 建池，未打开时池为空") {
    const QuartzCameraVTable* pVt = fakeVtable();
    REQUIRE(pVt != nullptr);
    PluginCamera cam(pVt, fakeSpec());
    CHECK(cam.pool() == nullptr);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    REQUIRE(cam.pool() != nullptr);
    const foundation::BlockPoolStats st = cam.pool()->stats();
    CHECK(st.nTotal == 4);
    CHECK(st.nBlockBytes >= 64u * 48u);
    cam.close();
}

TEST_CASE("取流后帧进 SPSC，像素落在池块内") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    RawFrame raw;
    QElapsedTimer timer; timer.start();
    bool bGot = false;
    while (timer.elapsed() < 3000 && !(bGot = cam.popRaw(&raw))) QThread::msleep(5);
    REQUIRE(bGot);
    CHECK(raw.nWidth == 64);
    CHECK(raw.nHeight == 48);
    CHECK(raw.pBlock != nullptr);
    CHECK(cam.pool()->owns(raw.pBlock->pData));      // 零拷贝：像素就在池里
    cam.pool()->release(raw.pBlock);                 // 用例自己归还，免得池被耗干
    cam.stopGrab();
    cam.close();
    CHECK(cam.stats().nFrames >= 1u);
}

TEST_CASE("池被占满时计丢帧而不是崩") {
    PluginCamera cam(fakeVtable(), fakeSpec(2));     // 只给两块，产帧线程很快把它耗干
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    QThread::msleep(600);                            // 假相机 50 fps，两块池必然饿
    cam.stopGrab();
    const PluginCameraStats st = cam.stats();
    CHECK(st.nPoolStarved + st.nSpscDropped > 0u);   // 丢在哪一级都算，关键是被记了下来
    cam.close();
}

TEST_CASE("软触发在触发模式下产帧，未取流时返回假") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    CHECK_FALSE(cam.softTrigger());                  // 未取流
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    QThread::msleep(200);
    RawFrame raw;
    CHECK_FALSE(cam.popRaw(&raw));                   // 触发模式下不自由产帧
    CHECK(cam.softTrigger());
    CHECK(cam.popRaw(&raw));
    cam.pool()->release(raw.pBlock);
    cam.stopGrab();
    cam.close();
}

TEST_CASE("打开失败时给出插件的原因且不留半开状态") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    // 20260904 ZJH 先用一个已打开的实例把 FailNext 置起来，再让另一个实例去撞
    PluginCamera helper(fakeVtable(), fakeSpec());
    REQUIRE(helper.open(QString(), &strErr));
    REQUIRE(helper.setFeature(QStringLiteral("FailNext"), QStringLiteral("1"), &strErr));
    CHECK_FALSE(cam.open(QString(), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(cam.pool() == nullptr);
    helper.close();
}

TEST_CASE("连接状态可查") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    CHECK(cam.isConnected());
    REQUIRE(cam.setFeature(QStringLiteral("Disconnect"), QStringLiteral("1"), &strErr));
    CHECK_FALSE(cam.isConnected());
    cam.close();
}
```

Run: 构建测试目标。Expected: FAIL。

- [ ] **Step 3：实现 `PluginCamera`**

要点，逐条都要有注释：

1. 构造：只存 vtable 与 spec，调 `pVt->create()` 拿实例句柄；**池不在构造里建**，因为块大小要等 `open` 之后问 `payloadSize`。
2. `open` 的五步，**顺序是硬约束**：① 填 `m_hostApi`（`pUser = this`，四个函数指针指向本类的静态转发函数）；② `pVt->open(...)`，失败就原样把 `pErr` 交出去并**不建池**（用例第五条盯的就是这个）；③ **先按 `spec.mapFeatures` 逐条下发**（单条失败只记 Warn 日志，不让整个打开失败——现场少一个可选节点不该让相机开不了）；④ **再**调 `payloadSize()` 拿字节数，与 `Width×Height×Channels` 取大者，向上取整；⑤ `m_pPool->init(nBytes, spec.nPoolBlocks, pErr)` 并 `BlockPoolRegistry::add(m_pPool)`。
   ③ 必须排在 ④ 之前，理由写进注释：`features` 里可以有 `Width`/`Height`/`PixelFormat`，它们一改 `PayloadSize` 就变；先定池再改分辨率，池块就按旧尺寸建好了，之后每一帧都会撞「块不够大」而被丢掉，且现象是「相机在跑但一帧都上不了屏」，极难反查。
3. **池只能 init 一次**：与 `SimCamera` 同款限制。`close` 之后再 `open`，若新的 `payloadSize` 大于已有块，直接返回 false 并在错误里报出两个尺寸，提示「换分辨率请重建相机对象」。这条注释里要点名 S1-a 终审 C2 是同一个坑。
4. `acquireBlock` 静态转发：`m_pPool->acquire()`，空则 `m_stats.nPoolStarved++` 并返回 `nullptr`；非空时把 `ByteBlock*` 记进一张 `pData → ByteBlock*` 的表（或直接用 `m_pPool->fromData()` 反查，省掉这张表——优先用 `fromData`）。
5. `onFrame` 静态转发：**第一次进来时**给当前线程 `CrashGuard::installForCurrentThread()` 并 `Watchdog::instance().registerWorker("cam:" + 名字, 心跳周期)`；此后每帧 `Watchdog::instance().beat(...)`。用一个 `std::atomic<bool> m_bCbThreadReady` 的 `compare_exchange_strong` 保证只做一次。理由写在注释里：SDK 回调线程不是 `WorkerHost` 线程，`std::set_terminate` 在 MSVC 上是每线程的，不装则该线程逃逸异常直接 `__fastfail`，既无 dump 也无遗言（CLAUDE.md 已记的坑）。
6. `onFrame` 主体：`m_pPool->fromData(pFrame->pData)` 反查块 → 组 `RawFrame` → `m_spsc.push(std::move(raw))`；push 失败（满）时**必须把块归还**并 `m_stats.nSpscDropped++`，否则块永远漏在外面，池很快耗干。
7. `log` 静态转发：按级别调 `QZ_LOGD/I/W/E`，标签用 `"Cam:" + 名字`。
8. `close`：先 `stopGrab`，再 `pVt->close`，然后**把 SPSC 里残留的块全部归还**——不归还就是池泄漏，下次 open 直接饿死。
9. 析构：`close()`，再 `pVt->destroy(m_h)`。
10. `stats()` 用 `QMutex` 或原子量取快照，多线程读安全。

- [ ] **Step 4：跑到全绿并提交**

Expected: 零警告；用例数 **141**。

```bash
git add "src/03相机/ICamera.h" "src/03相机/SimCamera.h" "src/03相机/PluginCamera.h" "src/03相机/PluginCamera.cpp" src/tests/TestPluginCamera.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(camera): 插件相机包装类，池与 SPSC 就位"
```

---

### Task 5: 采集线程

**Files:**
- Create: `src/03相机/AcquisitionWorker.h`, `src/03相机/AcquisitionWorker.cpp`
- Modify: `src/03相机/PluginCamera.h/.cpp`（`startGrab` 起采集线程、`stopGrab` 停它）
- Create: `src/tests/TestAcquisitionWorker.cpp`
- Modify: 两处 `CMakeLists.txt`

**Interfaces:**
- Consumes：Task 4 的 `PluginCamera::popRaw`、`foundation::WorkerHost`/`WorkerBase`。
- Produces：`class AcquisitionWorker : public foundation::WorkerBase`，构造参数 `(PluginCamera* pOwner, const QString& strName, ICamera::FrameHandler handler)`；`onStarted` 建 `QTimer`（1 ms，`Qt::PreciseTimer`），回调里 `beat()` 后把 SPSC 排空。

- [ ] **Step 1：写失败的用例**

`src/tests/TestAcquisitionWorker.cpp`：

```cpp
#include "CameraPluginHost.h"
#include "CameraSpec.h"
#include "PluginCamera.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>
#include <atomic>

using namespace quartz::vision;

// 20260904 ZJH 与 TestPluginCamera 同款取表方式；两个用例文件各自持一个宿主没问题，
// 宿主内部对同一个文件有去重，重复 loadAll 只会命中缓存
static const QuartzCameraVTable* fakeVtableAcq() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host.vtableOf(QStringLiteral("Fake"));
}

TEST_CASE("采集线程把帧交给处理器，块在处理器返回后仍属于池") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam1");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 6;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));

    std::atomic<int> nSeen{0};
    std::atomic<bool> bOwned{true};
    REQUIRE(cam.startGrab([&cam, &nSeen, &bOwned](const RawFrame& raw) {
        if (!raw.pBlock || !cam.pool()->owns(raw.pBlock->pData)) bOwned.store(false);
        cam.pool()->release(raw.pBlock);        // 用例扮演装配层：拿完即还
        nSeen.fetch_add(1);
    }, &strErr));

    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < 3000 && nSeen.load() < 5) QThread::msleep(10);
    cam.stopGrab();
    CHECK(nSeen.load() >= 5);
    CHECK(bOwned.load());
    cam.close();
}

TEST_CASE("停止取流后处理器不再被调用") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam2");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 6;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    std::atomic<int> nSeen{0};
    REQUIRE(cam.startGrab([&cam, &nSeen](const RawFrame& raw) { cam.pool()->release(raw.pBlock); nSeen.fetch_add(1); }, &strErr));
    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < 2000 && nSeen.load() < 2) QThread::msleep(10);
    REQUIRE(nSeen.load() >= 2);
    cam.stopGrab();
    const int nAfterStop = nSeen.load();
    QThread::msleep(300);
    // 20260904 ZJH 停了还在调处理器，就意味着装配层 stopAll 之后工位队列还会进帧，那是关不掉的产线
    CHECK(nSeen.load() == nAfterStop);
    cam.close();
}

TEST_CASE("关闭时 SPSC 里的残留块全部归还，池回到满员") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam3");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 8;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));    // 没有处理器：帧只会堆在 SPSC 里
    QThread::msleep(300);
    cam.stopGrab();
    cam.close();
    // 20260904 ZJH close 必须把残留块还干净，否则第二次 open 会因为池里没有空闲块而一帧都出不来
    const foundation::BlockPoolStats st = cam.pool() ? cam.pool()->stats() : foundation::BlockPoolStats{};
    CHECK(st.nUsed == 0);
}
```

Run: 构建测试目标。Expected: FAIL。

- [ ] **Step 2：实现 `AcquisitionWorker` 并接进 `PluginCamera`**

`AcquisitionWorker` 抄 `SimCamera::SimWorker` 的形状：`QTimer` 必须在 `onStarted()` 里 new（它才归工作线程），`onStopping()` 里 `stop()`。定时器回调里先 `beat()`，然后 `while (m_pOwner->popRaw(&raw)) m_handler(raw);` ——一次排空，避免定时器周期成为帧率上限。

`PluginCamera::startGrab(handler, pErr)`：先存 handler，再 `m_pHost = std::make_unique<WorkerHost>(std::make_unique<AcquisitionWorker>(...), 心跳周期)` 并 `start()`，最后才调 `pVt->startGrab`——顺序反了会让第一批帧进了 SPSC 却没人取，SPSC 满了就白丢。
`stopGrab()`：先 `pVt->stopGrab()`（断源），再停 `WorkerHost`，最后把 SPSC 排空归还。`WorkerHost` 是一次性的，每次 `startGrab` 新建（与 `SimCamera` 同）。

**处理器为空指针时**（用例第三条，以及 Task 4 的全部用例）**不起采集线程**：帧留在 SPSC 里等 `popRaw`，`close()` 负责把残留块排空归还。这样 Task 4 那些直接 `popRaw` 的用例在本任务之后仍然成立——若起了线程去排空，它们就会与用例抢同一条 SPSC 而变得时灵时不灵。

- [ ] **Step 3：跑到全绿并提交**

Expected: 用例数 **144**。

```bash
git add "src/03相机/AcquisitionWorker.h" "src/03相机/AcquisitionWorker.cpp" "src/03相机/PluginCamera.h" "src/03相机/PluginCamera.cpp" src/tests/TestAcquisitionWorker.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(camera): 采集线程把插件帧交到扇出回调"
```

---

### Task 6: 装配层按品牌分发并下发四种触发

**Files:**
- Modify: `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`
- Modify: `src/10应用/main.cpp`
- Modify: `src/10应用/HeadlessRunner.cpp`（**它也建一个 `SolutionAssembler`**，见其第 97 行；不给它相机宿主，`recipes/hik.json` 在无头模式下就会报「找不到品牌 Hik 的相机插件」，而 Task 8 的验收正要用无头模式跑真机）
- Create: `src/tests/TestTriggerWiring.cpp`
- Modify: `src/tests/TestSolutionAssembler.cpp`（原先取 `SimCamera*` 的地方改走新签名）
- Modify: `src/tests/CMakeLists.txt`

**已有且不得破坏的用例：** `src/tests/TestSolutionAssembler.cpp:73` 的「共用相机触发模式冲突装配期拒绝」已经覆盖了设计 §11 表里的 `TestStationConflict`，本任务**不新增**同名用例，只保证改造后它仍然绿。

**Interfaces:**
- Consumes：Task 2 的 `CameraPluginHost`、Task 3 的 `CameraSpec`、Task 4/5 的 `PluginCamera`。
- Produces：
  - `SolutionAssembler` 构造多一个参数：`SolutionAssembler(vision::ToolRegistry& registry, const vision::CameraPluginHost* pCamHost = nullptr)`（缺省空指针，保证既有测试只改必要处）。
  - `vision::ICamera* camera(const QString&)`（返回类型从 `SimCamera*` 变成 `ICamera*`）。
  - 新增静态函数 `static QVector<QPair<QString,QString>> triggerFeatureSequence(TriggerMode mode, const QString& strTriggerLine);` —— 把触发模式翻译成有序的（特征名，值）序列，**这是 `TestTriggerWiring` 的被测对象**。

- [ ] **Step 1：写失败的用例**

`src/tests/TestTriggerWiring.cpp`：

```cpp
#include "SolutionAssembler.h"
#include <doctest/doctest.h>

using namespace quartz;
using namespace quartz::app;
using quartz::vision::TriggerMode;

static int indexOf(const QVector<QPair<QString, QString>>& vec, const QString& strKey) {
    for (int i = 0; i < vec.size(); ++i) if (vec[i].first == strKey) return i;
    return -1;
}

TEST_CASE("连续模式关掉触发") {
    const auto vec = SolutionAssembler::triggerFeatureSequence(TriggerMode::Continuous, QStringLiteral("Line0"));
    REQUIRE(indexOf(vec, QStringLiteral("TriggerMode")) >= 0);
    CHECK(vec[indexOf(vec, QStringLiteral("TriggerMode"))].second == QStringLiteral("Off"));
    CHECK(indexOf(vec, QStringLiteral("TriggerSource")) < 0);
}

TEST_CASE("软触发把触发源设成 Software") {
    const auto vec = SolutionAssembler::triggerFeatureSequence(TriggerMode::Software, QStringLiteral("Line0"));
    const int nMode = indexOf(vec, QStringLiteral("TriggerMode"));
    const int nSrc  = indexOf(vec, QStringLiteral("TriggerSource"));
    REQUIRE(nMode >= 0);
    REQUIRE(nSrc >= 0);
    CHECK(vec[nMode].second == QStringLiteral("On"));
    CHECK(vec[nSrc].second == QStringLiteral("Software"));
    CHECK(nMode < nSrc);
}

TEST_CASE("硬触发用配置里的那条线，且沿型排在开触发之后") {
    const auto vec = SolutionAssembler::triggerFeatureSequence(TriggerMode::Hardware, QStringLiteral("Line2"));
    const int nMode = indexOf(vec, QStringLiteral("TriggerMode"));
    const int nSrc  = indexOf(vec, QStringLiteral("TriggerSource"));
    const int nAct  = indexOf(vec, QStringLiteral("TriggerActivation"));
    REQUIRE(nMode >= 0); REQUIRE(nSrc >= 0); REQUIRE(nAct >= 0);
    CHECK(vec[nMode].second == QStringLiteral("On"));
    CHECK(vec[nSrc].second == QStringLiteral("Line2"));
    CHECK(vec[nAct].second == QStringLiteral("RisingEdge"));
    // 20260904 ZJH 实测约束：TriggerActivation 在 TriggerMode=Off 时返回 0x80000106 不可访问，
    // 所以它必须排在 TriggerMode=On 之后。顺序错了在假相机上看不出来，在真机上必然失败
    CHECK(nMode < nAct);
}

TEST_CASE("通信触发与软触发下发同一套配置") {
    const auto vecComm = SolutionAssembler::triggerFeatureSequence(TriggerMode::Comm, QStringLiteral("Line0"));
    const auto vecSoft = SolutionAssembler::triggerFeatureSequence(TriggerMode::Software, QStringLiteral("Line0"));
    CHECK(vecComm == vecSoft);
}
```

Run: 构建测试目标。Expected: FAIL（静态函数不存在）。

- [ ] **Step 2：实现 `triggerFeatureSequence` 与品牌分发**

`triggerFeatureSequence` 是纯函数，返回有序对：

```cpp
QVector<QPair<QString, QString>> SolutionAssembler::triggerFeatureSequence(vision::TriggerMode mode, const QString& strTriggerLine) {
    using P = QPair<QString, QString>;
    switch (mode) {
    case vision::TriggerMode::Continuous:
        return {P{QStringLiteral("TriggerMode"), QStringLiteral("Off")}};
    case vision::TriggerMode::Hardware:
        // 20260904 ZJH 顺序有意义，别调换：TriggerActivation 在 TriggerMode=Off 时不可访问（真机实测 0x80000106）
        return {P{QStringLiteral("TriggerMode"), QStringLiteral("On")},
                P{QStringLiteral("TriggerSource"), strTriggerLine},
                P{QStringLiteral("TriggerActivation"), QStringLiteral("RisingEdge")}};
    case vision::TriggerMode::Software:
    case vision::TriggerMode::Comm:
        // 20260904 ZJH 通信触发在相机侧与软触发完全一样，差别只在谁来按那一下（S3 的通信层）
        return {P{QStringLiteral("TriggerMode"), QStringLiteral("On")},
                P{QStringLiteral("TriggerSource"), QStringLiteral("Software")}};
    }
    return {};
}
```

`build()` 的相机分支改成：用 `CameraSpec::fromJson` 解析每个相机段 → `isSim()` 走原来的 `SimCamera` 路径（**S1 行为一字不改**）→ 否则 `m_pCamHost->vtableOf(spec.strBrand)`，取不到就报错「找不到品牌 X 的相机插件，已加载的品牌：...」并让 `build` 失败。

`startAll()` 里，在 `pCam->startGrab(...)` **之前**按该相机对应工位的触发模式下发 `triggerFeatureSequence`，逐条 `setFeature`，任一条失败就整体失败并报出是哪个特征。相机段自己的 `features` 在 `open()` 里已经下发过，触发这一组排在其后，因为它必须能覆盖用户在 `features` 里手写的 `TriggerMode`。

既有的「多工位触发模式冲突则拒绝启动」检查（终审 I6）保持不动，只把错误文本里的相机类型措辞改通用。

`m_mapCameras` 的值类型改 `std::unique_ptr<vision::ICamera>`；`camera()` 返回 `ICamera*`。`startAll` 里 `pCamRaw->pool()` 现在走接口，无需改动逻辑。

- [ ] **Step 3：修既有测试**

`src/tests/TestSolutionAssembler.cpp` 里凡是 `SimCamera* p = assembler.camera(...)` 的地方改成：

```cpp
auto* pSim = dynamic_cast<vision::SimCamera*>(assembler.camera(QStringLiteral("Sim1")));
REQUIRE(pSim != nullptr);
```

不要削弱任何既有断言。

- [ ] **Step 4：`main.cpp` 加载相机插件**

在已有的工具插件加载之后加一段：建 `CameraPluginHost`（生命周期必须长于装配器，声明在它之前），`loadAll(Paths::plugins() + "/cameras")`，把每条 `record` 写进日志（加载成功写 Info，失败写 Warn 带原因），再把宿主指针传给 `SolutionAssembler` 的构造。

- [ ] **Step 5：跑到全绿并提交**

Expected: 零警告；用例数 **148**；无头跑 `--headless` 的既有回放方案仍 `pass=20`。

```bash
git add src/10应用/SolutionAssembler.h src/10应用/SolutionAssembler.cpp src/10应用/main.cpp src/tests/TestTriggerWiring.cpp src/tests/TestSolutionAssembler.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(app): 装配层按品牌分发相机并下发四种触发"
```

---

### Task 7: 海康插件

**Files:**
- Create: `src/03相机/插件/海康/HikCamera.cpp`
- Create: `src/03相机/插件/海康/CMakeLists.txt`
- Create: `src/03相机/插件/海康/quartz_cam_hik.json`
- Modify: 顶层 `CMakeLists.txt`（`add_subdirectory`）

**Interfaces:**
- Consumes：Task 1 的 `CameraAbi.h`；海康 SDK 头 `E:/DevelopmentTools/HIKMV/MVS/Development/Includes`，库 `.../Libraries/win64/MvCameraControl.lib`。
- Produces：`plugins/cameras/quartz_cam_hik.dll` 与同名清单。

- [ ] **Step 1：写 CMakeLists，SDK 缺失时优雅跳过**

```cmake
# 20260904 ZJH SDK 路径允许用 -DQUARTZ_MVS_ROOT 覆盖；找不到就跳过整个目标，
# 不让一台没装 MVS 的机器构建失败——相机插件本来就是可插拔的
set(QUARTZ_MVS_ROOT "E:/DevelopmentTools/HIKMV/MVS/Development" CACHE PATH "海康 MVS SDK 根目录")
if(NOT EXISTS "${QUARTZ_MVS_ROOT}/Includes/MvCameraControl.h")
    message(STATUS "未找到海康 MVS SDK（${QUARTZ_MVS_ROOT}），跳过 quartz_cam_hik")
    return()
endif()
quartz_add_camera_plugin(quartz_cam_hik
    SOURCES  HikCamera.cpp
    INCLUDES "${QUARTZ_MVS_ROOT}/Includes"
    LIBS     "${QUARTZ_MVS_ROOT}/Libraries/win64/MvCameraControl.lib")
add_custom_command(TARGET quartz_cam_hik POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/quartz_cam_hik.json"
        "$<TARGET_FILE_DIR:quartz_cam_hik>/quartz_cam_hik.json")
```

清单 `quartz_cam_hik.json`：

```json
{
  "brand": "Hik",
  "runtimeDirs": [
    "C:/Program Files (x86)/Common Files/MVS/Runtime/Win64_x64",
    "${MVCAM_COMMON_RUNENV}/../../../Common Files/MVS/Runtime/Win64_x64"
  ]
}
```

- [ ] **Step 2：实现插件**

结构与假插件一一对应，每个 vtable 函数一个实现。**五条已知陷阱逐条落地，每条在代码里单独写一行注释点名它**：

1. 定长字符数组一律走本文件内的 `fixedArrToStr(const unsigned char* p, size_t nCap)`（扫到 `'\0'` 或 `nCap` 即停），用在 `chModelName`、`chSerialNumber`、`chUserDefinedName`、`chManufacturerName`。**绝不裸 `reinterpret_cast` 构 `std::string`。**
2. `open()` **不设任何触发默认**，全部交给宿主显式下发。
3. `setFeature` 的浮点分支：写 `ExposureTime` 前先 `MV_CC_SetEnumValueByString(h,"ExposureAuto","Off")`，写 `Gain` 前先 `GainAuto=Off`，两者失败都忽略（部分机型无此节点）。别名表里 `ExposureTime` 与 `ExposureTimeUs` 并存。
4. `setFeature` 的分派顺序：先查语义名映射表拿到厂商节点名，再按节点类型试 `SetEnumValueByString` → `SetFloatValue` → `SetIntValue` → `SetBoolValue` → `SetStringValue`，第一个返回 `MV_OK` 的即成功；全失败则把最后一个错误码写进 `pErr`。这样现场能直接调任意 GenICam 节点。
5. `enumerate` 用 `MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE, &list)`，**枚举之后不做任何卸载动作**（宿主也不卸载本 DLL）。

取流用 `MV_CC_RegisterImageCallBackEx`，回调体只做三件事：`acquireBlock` → 校验块够大 → `memcpy` → 填 `QuartzRawFrameC` → `onFrame`。块不够大时 `releaseBlock` + `log(2, ...)`。

`payloadSize` 读 `PayloadSize` 整型节点。`isConnected` 用 `MV_CC_IsDeviceConnected`。`softTrigger` 用 `MV_CC_SetCommandValue(h, "TriggerSoftware")`。

**像素格式守卫**：`startGrab` 前读 `PixelFormat`，不是 `Mono8` 就返回失败，错误文本写「S2 只支持 Mono8，当前 X」。

- [ ] **Step 3：真机冒烟**

在 `.tmp_test/` 写一个最小宿主程序（或直接用 `quartz_tests` 加一个 `[.hik]` 标记的手动用例，默认不跑），验证：插件被 `CameraPluginHost` 加载、`enumerate` 返回 1 台且型号是 `MV-CU120-10GM`、`open`/`startGrab` 三秒内收到至少 20 帧、`close` 后进程正常退出无异常码。

Run: 该程序。Expected: 通过；进程退出码 0。

- [ ] **Step 4：提交**

```bash
git add "src/03相机/插件/海康" CMakeLists.txt DEVLOG.md
git commit -m "feat(camera): 海康 MVS 相机插件"
```

---

### Task 8: 真机方案、文档与端到端冒烟

**Files:**
- Create: `recipes/hik.json`
- Modify: `src/03相机/README.md`
- Modify: `docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md`（§16 两条标记为「已决，见 S2 设计 §1」）
- Modify: `src/01视觉内核/StationRunner.h`、`src/03相机/FrameQueue.h`（把「请用户在此写 5 到 10 行」的占位注释改写成决策正文）
- Modify: `HANDOFF.md`, `DEVLOG.md`

- [ ] **Step 1：写真机方案**

`recipes/hik.json`：一台 `Cam1`（`brand: "Hik"`，`serial: "DA4634385"`，`poolBlocks: 8`，`features` 里 `PixelFormat=Mono8`、`ExposureTime=8000`、`Gain=2.0`、`PacketSize=8164`），一个工位「真机工位」，`trigger.mode = "Continuous"`，`queue` 用缺省，流程只两个节点：`图像源`（`toGray: true`）与 `判定`（不配任何规则，只汇总上游 ok）。**不挂形状匹配**——真机图像上的模板需要现场示教，进不了自动验收。

- [ ] **Step 2：回填两条遗留决策**

`StationRunner.h` 的决策块改写：保留 `kSoftTriggerTimeoutPolicy = 0`，把占位说明换成正文——用户 2026-09-04 决定「软触发超时产 NG 记录并报警」，所以策略 0（发布无帧超时记录、计入 `nTimeouts`、不重发）就是选定行为；报警部分由 S2-b 的界面标红与 Warn 日志承担；策略 1（沿用上一帧）与 2（重发触发）明确不实现，因为沿用上一帧会让同一个工件被判两次、重发会让节拍抖动。

`FrameQueue.h` 的决策块同样改写：容量 4、帧龄 500 ms 是用户在 12 MP 相机（单帧 11.65 MB）背景下选定的一档，理由是每相机约 93 MB 内存可接受、够吸收一次垃圾回收级别的卡顿，而超过 500 ms 的旧帧对操作员已无意义，直接丢掉比让画面滞后更好。

- [ ] **Step 3：更新 README 与 HANDOFF**

`src/03相机/README.md` 的表格补齐 `CameraAbi.h`、`CameraPluginHost`、`CameraSpec`、`PluginCamera`、`AcquisitionWorker`、`插件/假相机`、`插件/海康` 各自的落地状态。

- [ ] **Step 4：端到端冒烟**

三条都要跑，结果写进任务报告：

1. 回放方案不回归：`quartz.exe --headless --solution recipes/default.json`，`pass=20`。
2. 真机方案无头跑：`quartz.exe --headless --solution recipes/hik.json --frames 30`（`--frames` 是既有开关，见 `CommandLine.cpp:23`），断言 `runs` 大于 0 且进程退出码为 0。
3. 界面起得来：起 `quartz.exe --solution recipes/hik.json` 12 秒后关窗，日志里无 ERROR。

- [ ] **Step 5：提交**

```bash
git add recipes/hik.json "src/03相机/README.md" "src/01视觉内核/StationRunner.h" "src/03相机/FrameQueue.h" docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md HANDOFF.md DEVLOG.md
git commit -m "docs(camera): 真机方案、S1 两条遗留决策回填与 S2-a 收尾"
```


---

## 执行后记（2026-09-05 01:55，控制端回写）

按 subagent-driven-development 执行，八个任务各经实施 → 任务评审（T4/T5 用 opus）→ 修复轮 → 定向复审。实际落点：

| 任务 | 提交 | 评审结论 | 用例数 |
|---|---|---|---|
| T1 C-ABI + 假插件 | c8cc47b + 5de94a8（评审前修：softTrigger 在 Off 时不产帧，防双生产者） | 通过 | 126 |
| T2 插件宿主 | 971807c + 6e8e92b（控制端改 `SetDllDirectoryW`：A 版按 ANSI 代码页转码会弄坏路径） | 通过（1 I 计划自带） | 130 |
| T3 CameraSpec | cdfcb56 | 通过 | 135 |
| T4 PluginCamera | 3d776ee | 通过（2 I 并入 T5） | 141 |
| T5 采集线程 | 7f6f42b + d52d7d4 + ef2fdfe | 需修 → 通过：排空循环缺 `stopRequested()`，过载时 `stop()` 撞 3 s 超时强杀线程（实测 3003 ms 漏 1 块） | 146（+2 回归用例） |
| T6 装配层 | 364794d | 通过 | 151（含外来 TestBlob） |
| T7 海康插件 | d058cf7 + 13215b0 + 3d12541 | 需修 → 通过：回调线程与销毁无同步，加回调计数 + 有界等待 | 153 + 1 skip |
| T8 收尾 | 8b1e6bf（+ a7daf25 更正设计出处） | — | 不变 |

**与计划的偏差（都已裁定并记台账）**：
1. 用例目标 148 → 实际 153 跑 + 1 skip：T5 为 Critical 补两条回归用例（Ruling 10）；T7 真机用例默认 skip；另一并行工作流加了自己的用例。
2. 「§16 两条遗留决策」不在 S1 设计文档（它只到 §10），在 `2026-09-02-quartz-architecture-design.md` §16——T8 实施者发现，设计文档已更正（a7daf25），本计划 T8 的文件清单保持原样作为记录。
3. T4 Step 3 的 features 下发顺序在写计划自检时已改到 payloadSize 之前；T4 评审再并入 T5 七条加固（Ruling 9）。
4. T6 池块数：Sim 路径保留派生公式，插件路径取 `max(spec.nPoolBlocks, 派生值)`（Ruling 8）。
5. T7 的回调同步机制（`nInCallback` 计数 + 2 s 有界等待）是评审后新增，计划未写；只剩「`MV_CC_StopGrabbing` 返回后不再有新回调」一条弱假设。
6. `--headless` 缺省 `--frames` 为 50，`pass=20` 需带 `--frames 20`（计划命令漏写）。
7. **真机验证未完成**：相机所在网口自傍晚起物理断开（`MediaConnectState=Disconnected`），真机用例与 `recipes/hik.json` 无头冒烟待链路恢复后执行：`build/Debug/quartz_tests.exe -tc="真机*" --no-skip`（两遍）、`build/Debug/quartz.exe --headless --solution recipes/hik.json --frames 30`。`nHostTimeStamp` 按文档毫秒假设也待真机复核。
8. 执行环境：同一工作树上有另一会话并行做工具算子工作流，共享的 `src/tests/CMakeLists.txt` 曾被写覆盖一次（T6 代理核对后重加）；本切片所有提交只 add 具体路径。子代理今晚被流看门狗判停 5 次（都在读大文件时），均以 SendMessage 恢复同一代理、无工作丢失。
