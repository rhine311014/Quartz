# 03相机（quartz_vision 加插件 DLL）

| 文件 | 放什么 |
|---|---|
| `ICamera.h` | 相机接口：枚举、开关、字符串参数、取流、软触发 |
| `CameraAbi.h` | C-ABI 导出函数表与单个 `uint32_t` 版本号 |
| `CameraPluginHost.h/.cpp` | 加载插件 DLL、置运行时目录、**绝不 FreeLibrary** |
| `CameraPool.h/.cpp` | 方案级相机集合，按名字取相机 |
| `AcquisitionWorker.h/.cpp` | 采集线程：从 SPSC 取块、构 HImage、组 Frame、推工位队列 |
| `SimCamera.h/.cpp` | 内建模拟相机，文件夹按帧率产帧 |
| `插件/海康/` | `quartz_cam_hik.dll`，链 MvCameraControl，产物在 `plugins/cameras/` |

相机插件是 C-ABI，不认识 Qt 与 HALCON，主版本号相同就加载。改一个相机插件只编译它自己，重启主程序即生效。
