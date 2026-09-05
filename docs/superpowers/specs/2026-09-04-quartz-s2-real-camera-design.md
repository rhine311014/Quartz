# Quartz S2 设计：真海康相机、四种触发、池与队列统计、看门狗与连跑

> 2026-09-04 ZJH。上游：`2026-09-02-quartz-architecture-design.md`（§7.1 相机插件、§14 切片表）、
> `2026-09-02-quartz-architecture-design.md` §16「留给用户写的四处决策」的第 1、2 条在此回填（2026-09-05 更正：此前误写成 S1 设计文档，S1 设计只到 §10）。
> 切片目标（架构 §14）：真海康相机、四种触发、池与队列统计、日志与崩溃守卫、看门狗；验收「连跑 1 小时看丢帧与帧龄」。

## 1. 用户决策（2026-09-04 当面确认）

| # | 问题 | 决策 | 对设计的约束 |
|---|---|---|---|
| D-S2-1 | Line0 有无真实触发信号 | **没接，只能软触发/连续** | 硬触发验收降级为「配置下发成功 + 无信号确实不出帧 + 切回连续立刻出帧」，真实脉冲延迟留到现场 |
| D-S2-2 | 软触发超时怎么办（§16 第 1 条） | **产 NG 记录并报警** | `kSoftTriggerTimeoutPolicy = 0` 不变（已实现无帧记录 + nTimeouts），补「报警」：记录判 NG、工位标红、Warn 日志 |
| D-S2-3 | 相机掉线怎么办 | **自动重连 + 界面标红** | 新建 `CameraSupervisor`，指数退避无限重试；看门狗只报警不处置，处置归它 |
| D-S2-4 | 池与队列默认档（§16 第 2 条） | **池 8 块 / 队列 4 / 帧龄 500 ms** | 现有默认值正好是 4/500，只补理由；池块数从相机段 `poolBlocks` 读，缺省 8 |

## 2. 真机实测基线

2026-09-04 用一次性探测程序实测（`.tmp_test/probe_hik.cpp`，跑完即删）：

| 项 | 值 |
|---|---|
| 型号 / 序列号 | MV-CU120-10GM / DA4634385，Hikrobot，固件 V4.0.7 |
| 分辨率 / 像素格式 | 4024 × 3036，Mono8（另支持 Mono10/10Packed/12/12Packed） |
| 单帧字节 | PayloadSize = 12 216 864 B ≈ 11.65 MB |
| 链路 | GigE 1000 Mb/s，最优包长 8164（巨帧已开），GevSCPD = 400 |
| 实测连续帧率 | 3 秒取 28 帧 = 9.17 fps，丢包 0（链路带宽打满，非相机上限） |
| 触发源 | Software / Line0 / Line2 / Counter0 / Anyway；TriggerMode Off/On；TriggerSelector 只有 FrameBurstStart |
| 曝光 / 增益 | ExposureTime 34 … 1 999 433 µs（当前 80 800）；Gain 0 … 19.996 dB；两者的 Auto 均支持 Off/Once/Continuous |
| 读不到的节点 | `TriggerActivation`（TriggerMode=Off 时不可访问）、`AcquisitionFrameRateEnable`、`TriggerDelay`、`DeviceTemperature` |

三条直接改变设计的数：单帧 **11.65 MB**（模拟相机的四十倍，池的字节数从 MB 级跳到百 MB 级）；
帧率 **9 fps**（一帧 109 ms，远宽于任何锁竞争，不必为吞吐做无锁改造）；
`TriggerActivation` **只在 TriggerMode=On 时可访问**（配置顺序必须先开触发模式再配沿型，否则必失败）。

## 3. 相机插件 C-ABI（`src/03相机/CameraAbi.h`）

与工具插件的根本区别（架构 §7.1）：**工具插件是 C++ 对象边界，指纹必须逐字段严格相等；相机插件是 C 边界，只比一个版本号。**
理由是现场换一个相机驱动不该要求整套软件同版本重编。插件里**不出现 Qt、不出现 HALCON、不出现跨边界的 std 容器**。

```c
// 版本号 = (主 << 16) | 次。主版本必须相等；次版本插件可低于宿主（结构体只准尾部增长，靠 nStructSize 判断）
#define QUARTZ_CAMERA_ABI_VERSION ((1u << 16) | 0u)

typedef struct QuartzRawFrameC {
    const unsigned char* pData;        // 像素，已由插件拷进宿主给的块
    int                  nWidth, nHeight, nChannels;
    unsigned long long   nFrameId;     // 相机内递增
    long long            nTsUs;        // 主机时刻，微秒
    unsigned int         nLostPacket;  // 本帧丢包数，0 = 完整
} QuartzRawFrameC;

// 宿主给插件的四个回调。池在宿主侧，插件永远不分配像素内存
typedef struct QuartzCameraHostApi {
    void*           pUser;
    unsigned char* (*acquireBlock)(void* pUser, unsigned long long* pnBytes);  // 池空返回 NULL（宿主自己计丢帧）
    void           (*releaseBlock)(void* pUser, unsigned char* pBlock);        // 拿了又不用时归还
    void           (*onFrame)(void* pUser, const QuartzRawFrameC* pFrame);     // 块所有权移交宿主
    void           (*log)(void* pUser, int nLevel, const char* szMsg);         // 0 Debug 1 Info 2 Warn 3 Error，UTF-8
} QuartzCameraHostApi;

typedef struct QuartzCameraVTable {
    unsigned int nStructSize;
    const char* (*brand)(void);
    // 每行「序列号 \t 型号 \t 品牌 \n」，UTF-8；返回台数；缓冲不足返回负的所需字节数
    int   (*enumerate)(char* pBuf, int nBufBytes);
    void* (*create)(void);
    void  (*destroy)(void* h);
    int   (*open)(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes);
    void  (*close)(void* h);
    int   (*setFeature)(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes);
    int   (*getFeature)(void* h, const char* szName, char* pOut, int nOutBytes);
    long long (*payloadSize)(void* h);   // 宿主据此定块大小；未打开返回 -1
    int   (*startGrab)(void* h, char* pErr, int nErrBytes);
    void  (*stopGrab)(void* h);
    int   (*softTrigger)(void* h);       // 1 成功 0 失败
    int   (*isConnected)(void* h);       // 看门狗与重连判据
} QuartzCameraVTable;

// 插件只导出这两个
QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void);
QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void);
```

**返回码约定**：0 成功，非 0 失败且 `pErr` 里有 UTF-8 说明。所有字符串 UTF-8，宿主给缓冲，插件截断并保证结尾的 `\0`。

**版本与结构体大小的判定规则**（不留解释空间）：宿主取 `quartzCameraAbiVersion()`，
高 16 位与宿主的主版本**必须相等**，否则拒绝加载并写明双方版本；
低 16 位（次版本）插件可小于等于宿主。v1 宿主再要求 `nStructSize == sizeof(QuartzCameraVTable)`，
即函数表必须齐备；将来次版本在尾部加字段时，这条改为「大于等于宿主实际调用的最后一个字段的偏移加长度」。

**特征名协议**（宿主用语义名，插件负责映射到厂商节点；映射不到就按原名直接透传，现场因此能调任意 GenICam 节点）：

| 语义名 | 类型 | 海康节点 |
|---|---|---|
| `ExposureTime` | double，微秒 | `ExposureTime`（别名 `ExposureTimeUs`），写前先 `ExposureAuto=Off` |
| `Gain` | double，dB | `Gain`，写前先 `GainAuto=Off` |
| `TriggerMode` | `Off` / `On` | 同名 |
| `TriggerSource` | `Software` / `Line0` / `Line2` | 同名 |
| `TriggerActivation` | `RisingEdge` / `FallingEdge` | 同名，**必须在 TriggerMode=On 之后写** |
| `PixelFormat` | `Mono8` | 同名 |
| `Width` / `Height` / `OffsetX` / `OffsetY` | int | 同名 |
| `AcquisitionFrameRate` | double | 同名 |
| `PacketSize` / `PacketDelay` | int | `GevSCPSPacketSize` / `GevSCPD` |

## 4. 海康插件 `quartz_cam_hik.dll`（`src/03相机/插件/海康/`）

静态导入 `MvCameraControl.lib`，产物落 `plugins/cameras/`，旁边放一份同名清单 `quartz_cam_hik.json`：

```json
{ "brand": "Hik",
  "runtimeDirs": ["C:/Program Files (x86)/Common Files/MVS/Runtime/Win64_x64",
                  "${MVCAM_COMMON_RUNENV}/../../../Common Files/MVS/Runtime/Win64_x64"] }
```

宿主加载前把第一个存在的目录 `SetDllDirectoryA` 进去，加载后 `SetDllDirectoryA(nullptr)` 还原
（CLAUDE.md 海康陷阱 5：系统 PATH 上 Win32_i86 排在 Win64_x64 之前，x64 进程隐式加载会撞 ERROR_BAD_EXE_FORMAT）。

**五条海康陷阱逐条落地，代码里逐条标注**：

1. **绝不 FreeLibrary**：`CameraPluginHost` 用 map 缓存 HMODULE，进程内常驻。首次 `MV_CC_EnumDevices` 起的设备发现线程在卸载后会异步访问违例。
2. **open 后必须显式配触发**：插件 `open()` 不做任何触发默认，由宿主按工位触发模式显式下发（见 §6）。上电默认往往是硬触发，不显式下发就一帧不出。
3. **定长数组按 sizeof 上界转换**：`chModelName` / `chSerialNumber` / `chUserDefinedName` 用 `fixedArrToStr(p, sizeof(field))`，绝不裸 `reinterpret_cast` 构 `std::string`。
4. **曝光增益的别名与自动模式**：`ExposureTime` 与 `ExposureTimeUs` 并存；写曝光前 `ExposureAuto=Off`、写增益前 `GainAuto=Off`，失败忽略（部分机型无此节点）。
5. **运行时目录置前**：见上。

采集回调用 `MV_CC_RegisterImageCallBackEx`。回调里只做三件事：`acquireBlock` → `memcpy` → `onFrame`。
块不够大（相机中途改了分辨率）时 `releaseBlock` 并 `log(Warn)`，不 memcpy。

**S2 只支持 Mono8**：其它像素格式在 `startGrab` 前被宿主拒绝，报「S2 只支持 Mono8，当前 X」。Mono10/12 需要 HALCON uint2 图，留到后续切片。

## 5. 宿主侧四个新类

### 5.1 `CameraPluginHost`（`src/03相机/CameraPluginHost.h/.cpp`）

仿 `PluginHost`：按文件名排序扫 `plugins/cameras/*.dll`，读同名 `.json` 清单取运行时目录，`SetDllDirectory` → `LoadLibrary` → 还原，
取 `quartzCameraAbiVersion()` 比主版本，取 `quartzCameraVTable()` 并核 `nStructSize`。同一文件绝不加载两次。**绝不 FreeLibrary。**
产出 `QVector<CameraPluginRecord>{strFile, strBrand, strVersion, bLoaded, strReason}` 供界面显示。
线程契约同 `PluginHost`：只在主线程启动时调一次。

### 5.2 `PluginCamera : ICamera`（`src/03相机/PluginCamera.h/.cpp`）

**一个包装类服务所有品牌**，品牌差异全在 DLL 里。它持有 vtable 指针、插件实例句柄、块池、`QuartzCameraHostApi` 实例。

- `open()`：`vtable->open` → `payloadSize()` → 按 `max(payload, width×height×channels)` 向上取整建池（`poolBlocks` 块）→ 池登记进 `BlockPoolRegistry`。
  池**只能 init 一次**，与 `SimCamera` 同样的限制：换分辨率要重建相机对象，不是 close/open（S1-a 终审 C2 的同款约束，注释里写明）。
- 回调侧：`onFrame` 的静态转发函数里**第一次**调用时给当前线程装 `CrashGuard::installForCurrentThread()`
  （SDK 回调线程不是 `WorkerHost` 线程，不装则该线程逃逸异常直接 `__fastfail`，既无 dump 也无遗言），
  并向看门狗登记 `cam:<名字>`；此后每帧 `beat`。
- 回调里**不构 HImage**：把 `RawFrame` 推 `SpscRingQueue`，交采集线程（§5.3）。理由：`GenImage1Extern` 会进 HALCON 的全局锁，
  在厂商回调线程里阻塞会直接变成丢包。
- 统计：`framesProduced`、`nLostPacketTotal`、`nPoolStarved`（`acquireBlock` 返回 NULL 的次数，等于采集侧丢帧）、`nLastFrameUs`。

### 5.3 `AcquisitionWorker`（`src/03相机/AcquisitionWorker.h/.cpp`）

每台相机一条 `WorkerHost` 线程（自动登记看门狗、自动装崩溃守卫）：
从 SPSC 取 `RawFrame` → `buildFrame`（`GenImage1Extern` 引用池块，零拷贝）→ 扇出到所有消费该相机的工位队列。
SPSC 满时丢最旧并计数。这一级的丢弃与工位队列的丢弃**分开统计**，才能看出瓶颈在采集还是在检测。

### 5.4 `CameraSupervisor`（`src/03相机/CameraSupervisor.h/.cpp`）

一条 500 ms 巡检的 `WorkerHost` 线程，管所有相机。**看门狗只报警不处置（其类注释明文），处置在这里。**

**掉线判据**（两条取或）：

- `vtable->isConnected()` 为假；
- **仅当触发模式是 Continuous**：取流中且 `nowUs - nLastFrameUs > max(3 × 帧周期, 3000 ms)`。
  硬触发与软触发下**不能用无帧判掉线**——产线两班之间没有工件就是没有帧，那不是故障。

**帧周期的来源**（按序取第一个有值的）：相机段可选键 `expectedFps`；相机段 `features.AcquisitionFrameRate`；
兜底 5 fps。三者都取不到时兜底按 5 fps 计算（与 S2-a 给看门狗定的周期同源），并在启动时写一条 Info 日志说明用了兜底。

**处置**：`stopGrab` → `close` → 退避重开 1 s → 2 s → 4 s → 8 s → 10 s 封顶，无限重试；
重开成功后按快照重放全部 feature，再 `startGrab`，写一条 Info 日志。
状态机 `Connected → Reconnecting → Connected`，状态变化回调给界面。

## 6. 四种触发的落地

工位的 `trigger.mode`（`vision::TriggerMode`，四个值已在 S0-b3 定型）决定相机怎么配：

| 工位模式 | 相机配置 | 工位行为 |
|---|---|---|
| `Continuous` | `TriggerMode=Off` | 帧到即跑 |
| `Software` | `TriggerMode=On`，`TriggerSource=Software` | 调 `softTrigger()` 后带 `timeoutMs` 等帧；超时产 NG 记录（D-S2-2） |
| `Hardware` | `TriggerMode=On`，`TriggerSource=` 相机段 `triggerLine`（缺省 `Line0`），随后 `TriggerActivation=RisingEdge` | 只等帧，不主动触发 |
| `Comm` | 同 `Software` | S3 的通信层把报文转成软触发；S2 只保证配置合法、帧上的 `source` 标签是 `Comm` |

**配置顺序是硬约束**：先 `TriggerMode=On`，再写 `TriggerSource` 与 `TriggerActivation`——实测 `TriggerActivation` 在 `TriggerMode=Off` 时返回 0x80000106 不可访问。

**多工位共用一台相机的冲突规则**：相机的触发配置由消费它的工位决定；若多个工位给同一台相机配了不同触发模式，
**装配时报错拒绝启动**，错误文本点名相机与两个冲突工位。不做「取第一个」这种静默行为。

## 7. 池与队列统计

数已经都有（`BlockPoolStats`、`QueueStats`、`StationStats`、`Watchdog::snapshot`），S2 做的是汇聚与呈现。

新增聚合结构 `RuntimeStats`（`src/01视觉内核/RuntimeStats.h`）：

```cpp
struct CameraStats { QString strName, strBrand, strModel, strSerial, strState;   // Connected/Reconnecting/Offline
                     quint64 nFrames, nLostPacket, nPoolStarved, nSpscDropped;
                     double dFps;                                   // 最近 10 秒滑动窗口内的实测帧率
                     foundation::BlockPoolStats pool; };
struct RuntimeStats { QVector<CameraStats> cameras;
                      QVector<QPair<QString, foundation::QueueStats>> queues;    // 工位名 → 队列
                      QVector<QPair<QString, StationStats>>           stations;
                      QVector<foundation::Watchdog::WorkerStatus>     workers; };
```

`SolutionAssembler::collectStats()` 汇聚。界面新增浮动 `StatsPanel`（与属性抽屉同款浮层，1 秒刷新，默认收起）。
**分层不破**：界面拿的是 `std::function<RuntimeStats()>`，由 `main.cpp` 注入，`MainWindow` 依旧不认识装配器（S1-b 启停按钮的同一手法）。

相机离线时，`RailBar` 上该工位的相机点标红，`StatsPanel` 的状态列写「离线（重连中，第 N 次）」——这是 D-S2-3 要的界面标红。

## 8. 日志、崩溃守卫、看门狗的补齐

底座三件在 `main.cpp` 已装好（`CrashGuard::install`、`Logger::start`、`Watchdog::start(500)`），`WorkerHost` 线程自动登记心跳。S2 补三处缺口：

1. **厂商回调线程**：不是 `WorkerHost` 线程 → `PluginCamera` 首帧时 `installForCurrentThread()` 并登记看门狗（见 §5.2）。
2. **看门狗告警没有出口**：`Watchdog::setCallback` 在 `main.cpp` 接上，Alarm 写 Error 日志并推给 `StatsPanel` 标红。
3. **日志节流**：相机侧的高频错误（丢包、块池空）走已有 `LogThrottle`，同类每秒最多一条，条目里带累计次数。

## 9. 方案文件与装配层的改动

相机段扩展（键都可选，缺省即现有行为）：

```json
"cameras": {
  "Cam1": { "brand": "Hik", "serial": "DA4634385", "poolBlocks": 8, "triggerLine": "Line0",
            "features": { "PixelFormat": "Mono8", "ExposureTime": 8000, "Gain": 2.0, "PacketSize": 8164 } },
  "Sim1": { "folder": "${HALCONEXAMPLES}/images/brake_disk", "fps": 10, "loop": true }
}
```

`brand` 缺省或为 `Sim` → 建 `SimCamera`（S1 行为一字不改）；否则按品牌找插件建 `PluginCamera`。
`SolutionAssembler` 的容器类型从 `SimCamera` 改成 `ICamera`，`camera()` 返回 `ICamera*`；
需要 `SimCamera` 专有方法的现有测试改走 `dynamic_cast`。

新增 `recipes/hik.json`：单相机单工位，Continuous，只挂图像源与判定两个节点（真机图像上跑形状匹配需要现场先示教，不进自动验收）。

## 10. 一小时连跑验收

新增无头开关 `quartz.exe --headless --soak <分钟> [--solution <方案>]`：
按方案起相机与工位，每 10 秒打一行统计（帧数、fps、丢包、池在用/峰值/借不到、队列深度/峰值/丢弃/过期、最大帧龄、进程 RSS），
到时停机打总表并按判据给退出码。

**通过判据**：

| 项 | 判据 |
|---|---|
| 崩溃 | `logs/crash/` 无新增目录 |
| 池 | `nFailed`（借不到）占总帧数不到千分之一 |
| 队列 | `nDropped + nExpired` 打印出来即可（DropOldest 是设计行为），但**后半小时的增量不得超过前半小时增量的 1.5 倍**——加速增长说明有东西在越拖越慢 |
| 帧龄 | `nLastAgeUs` 峰值小于帧龄上限 500 ms |
| 内存 | 末次 RSS 相对第 5 分钟增长不到百分之五 |
| 看门狗 | 无 Alarm |

## 11. 测试

**不需要真机（进自动化套件）**：新建**假相机插件** `quartz_cam_fake.dll`（`src/03相机/插件/假相机/`），
纯 C，按固定帧率产渐变图，支持 `setFeature("FailNext","1")` 制造打开失败、`setFeature("Disconnect","1")` 制造掉线。
它让整条插件链在没有相机的机器上也能测。

| 用例 | 断言 |
|---|---|
| `TestCameraAbi` | 版本号主次拆分、`nStructSize` 兼容判断、字符串截断保结尾 `\0` |
| `TestCameraPluginHost` | 加载假插件成功；主版本不符拒绝并给原因；同文件不重复加载；清单缺失时按系统默认搜索顺序加载，Debug 日志说明 |
| `TestPluginCamera` | 开、取流、收帧、关；池空时计 `nPoolStarved` 不崩；块不够大时拒绝并告警 |
| `TestAcquisitionWorker` | RawFrame 到 Frame 零拷贝（像素指针落在池块内）；扇出到两个工位队列拿到同一个 `FramePtr` |
| `TestCameraSupervisor` | 假插件报掉线 → 进 Reconnecting → 退避重试 → 重连成功后 feature 被重放 |
| `TestTriggerWiring` | 四种模式各自下发的 feature 序列正确，且 `TriggerActivation` 排在 `TriggerMode=On` 之后 |
| `TestStationConflict` | 两个工位给同一相机配不同触发模式 → 装配报错并点名 |

**需要真机（人工验收清单，写进 `docs/验收记录-S2a.md`）**：枚举到 MV-CU120-10GM；连续取流出图；软触发一次出一帧；
软触发超时产 NG 且界面标红；硬触发配置下发成功且三十秒不出帧、切回连续立刻出帧（D-S2-1 的降级验收）；
拔网线后界面标红重连中、插回自动恢复；连跑 1 小时判据全绿。

## 12. 明确不在 S2

通信触发的真实报文（S3）；Mono10/12 与彩色；多相机的真机验收（设计支持，只跑一台）；标定（S5）；
相机参数的界面编辑（S2 只在方案文件里配，界面只读显示）。

## 13. 风险

| 风险 | 处置 |
|---|---|
| 千兆网带宽打满，长跑可能出丢包 | 统计里单列 `nLostPacket`；验收判据不要求为 0，但要求不随时间加速 |
| 11.65 MB × 8 块 = 93 MB 每相机，多相机时内存可观；加消费工位数，单工位实际 9 块 ≈ 105 MB | `poolBlocks` 可配；`StatsPanel` 直接显示池字节数 |
| 厂商回调线程里的异常 | `installForCurrentThread()`；回调体内不抛，全部错误走 `log` 回调 |
| 假插件与真插件行为分叉，测试绿而现场红 | 人工验收清单里每条都点名对应的自动用例，两边对照 |
| HALCON 在 4024×3036 上的算子耗时未知 | S2 的真机方案只挂图像源与判定；形状匹配的真机调参留给现场示教 |

## 14. 切片划分：S2-a 与 S2-b

本设计的实施量与 S1 相当，按 S1-a/S1-b 的同样理由一分为二：前半在**没有界面**的前提下就能拿真机验证，
后半才动界面与长跑。两个计划各自独立成活、各自有可跑的验收。

| 切片 | 覆盖本文档的 | 交付后能做什么 |
|---|---|---|
| **S2-a 相机链路** | §3 C-ABI、§4 海康插件、§5.1 插件宿主、§5.2 包装类、§5.3 采集线程、§6 四种触发下发、§9 方案与装配层、§11 除 `TestCameraSupervisor` 外的全部用例 | 无头模式下用真机连续取流出图、软触发一次出一帧、硬触发配置下发后确实不出帧 |
| **S2-b 监视与长跑** | §5.4 掉线重连、§7 统计与 `StatsPanel`、§8 看门狗告警出口与日志节流、§10 `--soak`、§11 的 `TestCameraSupervisor`、§12 验收记录 | 界面看得到池与队列六个数、拔网线自动重连标红、连跑 1 小时出判据表 |

## 15. 与架构设计 §16 的关系

本文件 §1 的 D-S2-2 回填 §16 第 1 条（落点 `StationRunner.h` 的 `kSoftTriggerTimeoutPolicy` 注释块），
D-S2-4 回填 §16 第 2 条（落点 `FrameQueue.h` 的默认值注释块）。两处「请用户在此写 5 到 10 行」的占位注释在 S2 实施时改写为决策正文。
