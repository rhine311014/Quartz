# 00工程底座（quartz_foundation，静态库）

纯 C++20 加 QtCore，**不认识 HALCON、OpenCV、QtGui、QtWidgets**。对应博主课时 1 到 8 的基础件。

| 文件 | 放什么 |
|---|---|
| `BoundedQueue.h` | 有界阻塞队列模板：容量、DropOldest/DropNewest/Block、帧龄上限、六项统计 |
| `SpscRingQueue.h` | 单生产者单消费者无锁环形队列：2 的幂容量、缓存行对齐、acquire/release |
| `ObjectPool.h` | 对象池模板：工厂、预热、后进先出、reset 钩子、峰值统计 |
| `ByteBlockPool.h/.cpp` | 固定大小字节块池，相机 SDK 回调拷像素用 |
| `WorkerHost.h/.cpp` | Worker 加 moveToThread 的固定套路，启停协议 |
| `Logger.h/.cpp` | 分级分模块日志，滚动文件、界面环形缓冲、审计三个 sink |
| `CrashGuard.h/.cpp` | 未处理异常过滤器、terminate 处理、minidump、最后 200 行 |
| `Watchdog.h/.cpp` | 线程心跳登记与巡检 |
| `Clock.h` | 单调时钟微秒 |
| `Paths.h/.cpp` | 配置、日志、方案、模型目录 |
