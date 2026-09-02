# 05主从（quartz_vision，命名空间 quartz::link）

单机是主从的特例：单机路径里没有一行网络代码。

| 文件 | 放什么 |
|---|---|
| `LinkFrame.h/.cpp` | 定长头加长度前缀帧：magic、版本、类型、序号、长度、CRC |
| `LinkMessage.h/.cpp` | 消息集编解码：Hello、PushFlow、SetParam、Trigger、Control、RequestImage、TimeSync、Heartbeat、RunRecord、Alarm、ImageChunk、Ack |
| `LinkSession.h/.cpp` | 一条连接：握手、心跳、退避重连 |
| `IStationExecutor.h` | 执行器接口：推方案、改参数、触发、收结果 |
| `LocalExecutor.h/.cpp` | 直接驱动本机 StationRunner |
| `RemoteExecutor.h/.cpp` | 把四个动作编成消息发给从机 |
| `SlaveAgent.h/.cpp` | 从机端：收方案缓存、跑本机工位、上送结果、失联缓冲补发 |
| `PartAggregator.h/.cpp` | 主机端按件号汇总各工位，超时出全线判定 |
| `TimeSync.h/.cpp` | 四时间戳往返法估偏移 |
