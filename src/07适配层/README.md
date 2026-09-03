# 07适配层（quartz_ui）

内核到界面的唯一通道。

| 文件 | 放什么 |
|---|---|
| `SignalBridge.h/.cpp` | 把 RunRecord、队列统计、报警的回调转成 Qt 信号，queued 跨线程（已落地，S0-b3） |
| `RecordView.h` | 跨线程记录视图：标量 + FramePtr + DisplayPack 指针（已落地，S1-a） |
| `ImageConvert.h/.cpp` | 不做（实时显示走 HALCON HWindow） |
| `DisplayThrottle.h/.cpp` | 帧显示按定时器降频，每工位留最新一条，避免刷屏撑爆事件循环（已落地，S1-a） |
