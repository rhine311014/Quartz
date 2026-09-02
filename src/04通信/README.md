# 04通信（quartz_vision）

两根正交的轴：传输管字节怎么送，协议管字节长什么样。

| 文件 | 放什么 |
|---|---|
| `ITransport.h` | 传输接口 |
| `TcpClientTransport.h/.cpp` | 主动连 PLC |
| `TcpServerTransport.h/.cpp` | 监听等 PLC 连，只保留一个活动连接 |
| `IProtocol.h` | 协议接口，`frameLength` 是分帧支点 |
| `CommChannel.h/.cpp` | 一个传输加一个协议，独占线程，同步读写字 |
| `CommPool.h/.cpp` | 方案级通道集合 |
| `CommTrigger.h/.cpp` | 边沿轮询触发，漏触发计数 |
| `协议/MitsubishiMc3e.h/.cpp` | 三菱 MC 3E 二进制，长度前缀分帧 |
| `协议/KeyencePcLink.h/.cpp` | 基恩士 KV 上位链路 ASCII，行尾分帧 |
