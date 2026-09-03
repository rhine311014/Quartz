# 07适配层（quartz_ui）

内核到界面的唯一通道。

| 文件 | 放什么 |
|---|---|
| `SignalBridge.h/.cpp` | 把 RunRecord、队列统计、报警的回调转成 Qt 信号，queued 跨线程（已落地，S0-b3） |
| `RecordView.h` | 跨线程记录视图：标量 + FramePtr + DisplayPack 指针（已落地，S1-a） |
| `ImageConvert.h/.cpp` | 不做（实时显示走 HALCON HWindow） |
| `DisplayThrottle.h/.cpp` | 帧显示按定时器降频，每工位留最新一条，避免刷屏撑爆事件循环（已落地，S1-a） |

## 谁持帧、各持几份（终审 I4）

一块相机池块被谁扣着，直接决定采集侧会不会丢帧。最坏路径上的持有方只有这几个，都必须是**有界**的：

| 持有方 | 份数 | 何时释放 |
|---|---|---|
| 工位队列 | ≤ 队列容量 | 出队即释放（DropOldest 满了会主动丢最旧） |
| 正在跑的那一轮 | 1 | 本轮发布完 |
| `DisplayThrottle` 每工位的最新记录 | 消费该相机的工位数 × 1 | 被下一条记录覆盖时 |
| 桥已投递未消费的事件 | ≤ `SignalBridge::kMaxInFlight` | 主线程消费该事件时 |
| （S1-b）窗口「冻结」的那一条 | 1 | 解冻时；实现成**只持一份 `RecordView`**，不要再另存一份帧 |

装配器的池块公式据此定：`(方案显式 poolBlocks，否则 队列容量×2 + 4) + 消费该相机的工位数`（`SolutionAssembler::build`，spec §5.1）。

**桥的在途上限**：`SignalBridge` 记一个原子在途计数，超过 `kMaxInFlight` 时投递的视图**不带 `pFrame`**（计数、`bOk`、显示包照常）。
因此界面侧的契约是：**`bHasFrame` 为真也可能 `pFrame` 为空** —— 那一轮本来有帧，只是主线程堵着、这一条没给像素，只更新计数不画图即可。
`pFrame` 为空且 `bHasFrame` 为假才是「软触发超时、根本没帧」。
