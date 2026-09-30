# 11宿主（quartz_host.dll）

<!-- 20260929 ZJH 规范审查 P2-a：本目录原来没有 README（顶层 README 要求每个源码目录一份）；按目录现状补上 -->

给上位机（C# / C++）加载的 **纯 C 接口 DLL**：在上位机进程里装配一套 Quartz 内核，按方案采图、跑流程、取结果与图像。
对外契约全部在 `quartz_host.h`，面向客户的说明在 `docs/SDK.md`。本 DLL 与 Quartz 图形界面是两个独立实例，不能共用同一台相机。

| 文件 | 放什么 |
|---|---|
| `quartz_host.h` | 对外头文件，**纯 C**（不 include 任何 Qt / HALCON / C++ 头）：错误码、图像种类、全部导出函数。三条约定：负数是错误码；字符串 UTF-8、输出函数恒返回所需字节数；图像一律拷进调用方缓冲、绝不交出内部指针 |
| `HostApi.cpp` | 导出函数的实现：参数校验后把调用编组到宿主线程同步等结果；每个导出函数都有 `catch (...)` 兜底（`extern "C"` 在 `/EHsc` 下假定不抛，漏出去是未定义行为），原因写进错误串并记错误日志 |
| `HostCore.h/.cpp` | 宿主核心：DLL 自己起一条线程、在上面建 Qt 应用实例与整套内核（内核靠事件循环）；启动超时后线程与实例共同持有状态、自行收尾；平台参数经命令行传入，不改上位机进程的环境变量 |
| `HostImage.h/.cpp` | 从 HALCON 图取裸像素：按行间距逐行拷、平面转逐像素交错 |
| `HostResultQueue.h/.cpp` | 定长结果队列：每条持一份记录的值拷贝（会钉住帧池块，所以定长、满了丢最旧） |
| `OverlayPainter.h/.cpp` | 把叠加图元烧进显示图；不 include HALCON，纯逻辑可在测试目标里直接跑 |
| `probe/main.cpp` | `quartz_host_probe`：C++ 示例，同时是 `TestHostApi` 的自动化载体（每个动作打一行 `KEY=VALUE`）；有意不碰任何 Qt 对象，模拟不知道 Qt 存在的上位机 |
| `csharp/QuartzHost.cs`、`csharp/Sample/` | C# 封装与示例工程 |

## 环境变量

| 变量 | 作用 |
|---|---|
| `QZ_HOST_START_TIMEOUT_MS` | 启动（HALCON 初始化 + 装配）等多久算超时，缺省 30000 |
| `QZ_HOST_TEST_START_DELAY_MS` | **只在 Debug 构建生效**：初始化前一次性睡这么久，供用例造「启动超时」 |
