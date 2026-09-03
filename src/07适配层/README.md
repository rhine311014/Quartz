# 07适配层（quartz_ui）

内核到界面的唯一通道。

| 文件 | 放什么 |
|---|---|
| `SignalBridge.h/.cpp` | 把 RunRecord、队列统计、报警的回调转成 Qt 信号，queued 跨线程（已落地，S0-b3） |
| `ImageConvert.h/.cpp` | HImage 转 QImage，显式拷贝一次，只在此处（S1） |
| `DisplayThrottle.h/.cpp` | 帧显示按定时器降频，避免每帧刷屏撑爆事件循环（S1） |
