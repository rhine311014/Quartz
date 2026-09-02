# 03相机（quartz_vision 加插件 DLL）

| 文件 | 放什么 |
|---|---|
| `ICamera.h` | 相机接口：枚举、开关、字符串参数、取流、软触发 |
| `CameraAbi.h` | C-ABI 导出函数表与单个 `uint32_t` 版本号 |
| `CameraPluginHost.h/.cpp` | 加载插件 DLL、置运行时目录、**绝不 FreeLibrary** |
| `CameraPool.h/.cpp` | 方案级相机集合，按名字取相机 |
| `FrameQueue.h` | 有界环形队列改进版：DropOldest 丢最旧、峰值记录、帧龄过期（§16 第 2 条） |
| `FrameBuilder.h/.cpp` | 块池集成：块变 HImage、释放回调、池登记表、交指针前核对块够不够大 |
| `AcquisitionWorker.h/.cpp` | 采集线程：从 SPSC 取块、构 HImage、组 Frame、推工位队列（S2） |
| `SimCamera.h/.cpp` | 内建模拟相机：合成图案（行渐变加移动竖条）按帧率产帧（S0-b2 已落地）；文件夹回放推迟到 S1（Ruling 12） |
| `插件/海康/` | `quartz_cam_hik.dll`，链 MvCameraControl，产物在 `plugins/cameras/` |

相机插件是 C-ABI，不认识 Qt 与 HALCON，主版本号相同就加载。改一个相机插件只编译它自己，重启主程序即生效。
