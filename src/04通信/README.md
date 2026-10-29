# 04通信

两根正交的轴：**传输**管字节怎么送，**协议**管字节长什么样。一个通道 = 一个传输 × 一个协议。

M4（2026-09-13）落地。验收记录 `docs/验收记录-M4.md`，设计
`docs/superpowers/specs/2026-09-13-quartz-m4-comm-tcp-modbus-plc-design.md`。

## 文件

| 文件 | 放什么 | 状态 |
|---|---|---|
| `ITransport.h` `.cpp` | 传输接口与链路状态。`readAvailable` 是**追加**语义不清空——分帧靠累积 | ✅ M4 |
| `TcpClientTransport.h/.cpp` | 主动连 PLC。不自己重连（退避归通道管），只回答「现在通不通」 | ✅ M4 |
| `TcpServerTransport.h/.cpp` | 监听。**单活动连接、新踢旧并记 Warn** | ✅ M4 |
| `IProtocol.h` | 协议接口。`frameLength` 是分帧支点；`wrapPayload` 给单向发字节套外壳 | ✅ M4 |
| `协议/ModbusTcp.h/.cpp` | FC03 / FC06 / FC16 + 异常应答。`buildMbap`/`parseMbap` 供从站与夹具共用 | ✅ M4 |
| `协议/MitsubishiMc3e.h/.cpp` | 3E 二进制，长度前缀分帧。副头之后一律**小端** | ✅ M4 |
| `协议/KeyencePcLink.h/.cpp` | KV 上位链路 ASCII，行尾分帧。数值是**十进制定宽五位** | ✅ M4 |
| `协议/AsciiTemplate.h/.cpp` | 自定义 ASCII：起止符、分隔符、BCC / CRC16。**不支持字读写**（有意） | ✅ M4 |
| `ICommChannel.h` | 通道共同面。主站与从站共用，算子只认通道名不认形态 | ✅ M4 |
| `MasterChannel.h/.cpp` | 传输 × 协议，独占线程，请求应答。退避 1/2/4/8/10 s。09-27：给了重启工厂的通道停后能再起（通道池 build 时给）；地址拼法与三句编码报错文案抽成静态函数，与 `CommDryRun` 共用 | ✅ M4 |
| `RegisterImage.h/.cpp` | 从站保持寄存器映像。读写锁；一次写的 N 个字对读方**原子** | ✅ M4 |
| `SlaveChannel.h/.cpp` | Modbus 从站：监听 + 事件驱动应答。算子侧读写**不进网络** | ✅ M4 |
| `CommMonitor.h/.cpp` | 收发流水环形缓冲，带每次往返耗时。环满丢最旧 | ✅ M4（界面消费者未做） |
| `CommConfig.h/.cpp` | 方案 `comm` 段解析成强类型。**空段合法** | ✅ M4 |
| `CommPool.h/.cpp` | 通道池，挂在方案上不是全局单例；实现 `abi::ICommAccess`。09-27：`makeProtocol` / `slaveOptionsOf` / `lookupErrorText` 升为自由函数，与 `CommDryRun` 同一张映射表、同一句话 | ✅ M4 |
| `CommDryRun.h/.cpp` | **本地试跑用的「只校验、不发送」通道表**（猫头鹰对照 ③）：从站持一个**不启动**的 `SlaveChannel`（只建映像，不起线程不开端口），主站持同一张表造的协议对象；写 / 读按协议编一次报文、发字节按协议套壳得到上线字节，报错与真通道逐字一致（`TestCommDryRun` 拿真通道 / 假 PLC / 真服务端逐字对照）。组合根（`10应用/TrialCommAdapter`）把它包成 07适配层 的 `ICommDryRun` | ✅ 09-27 |
| `SerialTransport.h/.cpp` | 串口传输 | ❌ 下一切片 |
| `协议/KeyencePcLinkBv.h/.cpp` | **BetterVision 口径**的 KV 上位链路（`pcLinkBv`，BV 协议号 62 / 65）：`RDS DM00100.H 0014` / `WRS … 4 位大写十六进制`，字数 1 也走 RDS / WRS；结束符 CR / CRLF、单帧上限（缺省 200）、串口 62 的 E1 开链路三项可配。原 `pcLink` 方言一字未改 | ✅ 10-05（BV 复刻 P1-2） |
| `UdpTransport.h/.cpp` | UDP 传输（`transport.type="udp"`，BV 协议号 35 / 36）。`open` 不发报文、一次写一个数据报、没有「对端断开」 | ✅ 10-05（BV 复刻 P1-2） |
| `CommErrorKind.h` | 读写失败分类 `None / LinkDown / Timeout / PlcNak / Encode / Decode`，`ICommChannel` 读写的可选出参（不动 `abi::ICommAccess`）；协议靠 `IProtocol::isRejectFrame` 区分 PLC 拒绝与格式错 | ✅ 10-05（BV 复刻 P1-2） |
| `CommTrigger.h/.cpp` | 报文转软触发、件号提取 | ❌ M4-T4 |

## 两种通道形态，延迟差两个数量级

| 形态 | 算子调 `readWords`/`writeWords` 时发生什么 | 实测 P50 |
|---|---|---|
| **主站** | 请求经 `WorkerHost::invoke` 投到通道线程，走一次网络往返 | 95 µs |
| **从站** | 在**调用者线程**直接加锁读写寄存器映像，不进网络、不换线程 | 0.7 µs |

高速产线上「视觉算完立刻要给运动轴」的场合应当用**从站**形态：PLC 在自己的扫描周期里来取，
视觉线程一次都不阻塞。数据与方法见验收记录 §5。

## 几条不许改的约束

- **超时的唯一处置是断连加退避重连，绝不重发。** 重发会让 PLC 侧的写操作重复执行——
  同一条「进给 5 mm」发两次就是走了 10 mm。用例用「服务端只收到一次请求」钉住。
- **`requestTimeoutMs` 上限 2000 ms**，必须小于 `WorkerHost::stop` 的 3000 ms 缺省，
  否则一次卡住的请求能把停机拖成强制终止（会记 Fatal）。构造时与配置解析时各钳一次。
  这条约束的前提是一笔交换总耗时不超过一个时限：10-29（全仓审核 A4-9）起**写与读共用一个截止**，从通道线程开始做这一笔算起
  （原来写给满一个时限、读再给满一个，写阶段卡住时最坏 2 倍）。
- **调用方等不及时不说「没发」除非真没发**（10-29 全仓审核 A4-3）：调用方从投递起等 `requestTimeoutMs + 250 ms`，到点先抢弃置——
  抢到说明通道线程还没轮到这一笔，以后也不会发，报「没有发出」；抢不到说明这一笔已经在发，接着等通道线程给真结论
  （照 `TextChannel` 的三态 CAS）。原来到点就报超时，排队久的那一笔可能已经写进 PLC。
- **通道线程里不得跑死循环。** `WorkerHost::stop()` 靠向 worker 队列投递收尾任务。
- **每次请求前清累积缓冲。** 串行一问一答里，残留只可能是上次超时后迟到的陈旧应答，
  拿它凑帧会让两次请求的结果**错位**——读数看着像对的，只是晚了一拍。
  10-05（BV 复刻 S-FRM-05）起**发送之前**还要调 `ITransport::discardInput()` 把 socket / 串口驱动里
  已到的字节一并丢掉（只清应用层缓冲清不到上一笔完成之后才到的迟到帧；`TestMasterChannelBv` 用迟到重复帧钉住）。
- **超时的处置有两种口径**（10-05 BV 复刻评审 R1/R2）：缺省超时即断链重连；通道级 `keepLinkOnTimeout: true`
  （`MasterChannelOptions::bKeepLinkOnTimeout`，BV 口径通道打开）只作废这一笔、链路保持，迟到应答交给下一笔的 `discardInput`，
  「超时后一直没恢复」由调用方在心跳时调 `ICommChannel::reopenIfFaulted()` 关掉重开（BV 的 ReOpenComm）。
  BV 的 MMVA 等到位依赖这一点：超时即断链的话，下一笔读必然撞上「链路未连接」而让 MMVA 失败。
  10-29（全仓审核 A4-2）补：`discardInput` 只清得到下一笔**发送之前**已到的迟到应答；PLC 慢正是上一笔超时的原因，
  迟到应答最常落在「下一笔已发出、它自己的应答还没到」这段窗口里。有序号的协议在分帧后核序号——
  `IProtocol::answersLastRequest`，Modbus TCP 核 MBAP 事务号，对不上的那一帧丢掉、在本笔剩下的时限里接着收；
  Modbus TCP 的写应答还要回显本笔的功能码、起址与数量 / 值。**这两项核对只在 `keepLinkOnTimeout: true` 下做**
  （通道经 `IProtocol::setLateReplyGuard` 打开）：**keepLink 口径要求从站回显事务号**，不回显（如恒回 0）的网关在这个口径下每笔都会超时。
  缺省口径超时即断链、迟到应答到不了新连接，照旧不核，这类网关照常通。**没有序号的协议（基恩士上位链路 PC-Link、三菱 MC 3E、
  Modbus RTU、ASCII 模板）认不出迟到帧，这是 keepLink 口径的残余风险**：迟到应答若落在上述窗口里且长度格式恰好合乎本笔，
  会被当成本笔的结果（读数错位一拍、迟到的 OK 冒充本笔写成功）。不加「超时后空等丢弃」：等多久都只是缩小窗口、不能消除，
  还把每次超时后的下一笔白白拖慢。对这类协议，要读数绝不错位的通道别开 `keepLinkOnTimeout`（缺省超时即断链，旧链路上的
  迟到应答随连接一起作废）；BV 口径要开时，靠心跳 `reopenIfFaulted` 尽早把「超时后一直没恢复」的链路关掉重开。
- **串口 62 的 E1 开链路只在允许的读上做**：`readWords` 被拒时按协议补发 `CR`；`readWordsNoLinkOpen` 不补
  （BV 只在轮询读指令块时补）。补发那一问一答只用读交换剩下的时限，整次投递不超过一个请求时限。
- **启停顺序**：`startAll` 里通道先于工位起；`stopAll` 里通道最后停。与既有的
  「先停相机源、后停工位」是同一条依赖的两端：帧源在消费者之前停，结果出口在消费者之后停。
- **算子看不见本库。** 三个通信算子（`07PLC读` / `08PLC写` / `20发送结果`）只经
  `abi::ICommAccess` 访问通信，不链 `quartz_comm` 也不链 `Qt6::Network`。

## 无硬件怎么验

`src/tests/FakePlc.h/.cpp` 是本机 TCP 假 PLC，能按 Modbus TCP / MC 3E / PC-Link 三种方言应答，
并能主动注入**断线、半包、粘包、静默、异常码**五种故障。它自己维护一片寄存器，
所以「写进去再读回来」是真往返而不是回声。
10-05（BV 复刻 P1-2）扩展：PC-Link 按 `.H` 后缀回十六进制、应答结束符可配、链路未开回 E1 / 收到 CR 回 CC、
请求与应答原文记录、写入钩子与延时改寄存器（脚本 PLC）、应答延时、迟到重复帧、第 N 笔失败、回放模式、UDP 形态（`listenUdp`）。

从站那一侧用**自家的主站通道**当客户端去连：两边都是自家实现，能互通才说明主从对同一份
报文规格理解一致；若从站另写一套解析器，两边一起错也照样「通过」。
