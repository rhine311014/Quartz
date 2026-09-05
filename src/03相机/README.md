# 03相机（quartz_vision 加插件 DLL）

| 文件 | 放什么 | 状态 |
|---|---|---|
| `ICamera.h` | 相机接口：枚举、开关、字符串参数、取流、软触发 | S1 定义，S2-a 扩展对齐插件 C-ABI |
| `CameraAbi.h` | C-ABI 导出函数表与单个 `uint32_t` 版本号 | S2-a 已落地 |
| `CameraPluginHost.h/.cpp` | 加载插件 DLL、置运行时目录、**绝不 FreeLibrary** | S2-a 已落地 |
| `CameraSpec.h/.cpp` | 方案 `cameras` 段解析成强类型相机规格，`isSim()` 判走模拟相机还是插件相机 | S2-a 已落地 |
| `PluginCamera.h/.cpp` | 包一层 `ICamera`，把调用转发到插件 C-ABI 函数表 | S2-a 已落地 |
| `CameraPool.h/.cpp` | 方案级相机集合，按名字取相机 | 未做，S3 前评估是否需要 |
| `FrameQueue.h` | 有界环形队列改进版：DropOldest 丢最旧、峰值记录、帧龄过期（§16 第 2 条，决策正文见本文件注释块） | S1 已落地 |
| `FrameBuilder.h/.cpp` | 块池集成：块变 HImage、释放回调、池登记表、交指针前核对块够不够大 | S1 已落地 |
| `AcquisitionWorker.h/.cpp` | 采集线程：从 SPSC 取块、构 HImage、组 Frame、推工位队列 | S2-a 已落地 |
| `CameraSupervisor.h/.cpp` | 掉线自动重连（isConnected()/无帧双判据，Continuous 模式静默上限 max(3×周期,3s)；指数退避 1/2/4/8/10s 封顶）、独立巡检线程（默认 500 ms）、状态回调（Connected/Reconnecting）转发给装配层 | S2-b 已落地 |
| `SimCamera.h/.cpp` | 内建模拟相机：合成图案（行渐变加移动竖条）按帧率产帧（S0-b2 已落地）；文件夹回放（S1-a 已落地） | S0-b2 / S1-a 已落地 |
| `插件/假相机/` | `quartz_cam_fake.dll`，纯 C 假相机，支持 `setFeature("FailNext","1")`/`"Disconnect","1"` 造故障，供无真机的机器跑自动化用例 | S2-a 已落地 |
| `插件/海康/` | `quartz_cam_hik.dll`，链 MvCameraControl，产物在 `plugins/cameras/` | S2-a 已落地 |

相机插件是 C-ABI，不认识 Qt 与 HALCON，主版本号相同就加载。改一个相机插件只编译它自己，重启主程序即生效。
`CameraSupervisor` 是 S2-b（监视与长跑）的落点，已随 `SolutionAssembler::attachSupervisor()` 接入装配层——
`startAll()` 成功后自动建、`stopAll()` 先停它再停相机（死锁审计见 `SolutionAssembler.cpp` 注释）。`CameraPool`
S2-b 期间评估后判定当前不需要（`SolutionAssembler` 的 `m_mapCameras` 已经承担了"按名字取相机"这件事），
留在表里占位，S3 前再看通信层落地时是否真的要一个独立的相机集合类型。
