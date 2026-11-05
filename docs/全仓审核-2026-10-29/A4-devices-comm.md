# 审核报告 A4-devices-comm（相机 / 通信 / 适配层 / 权限 / 宿主 / 通讯插件 / 工程底座）

> 审核对象：工作树 `E:\DevelopmentTools\Quartz\.claude\worktrees\p3-visual`，分支 p3-visual-system，提交 d533c496。
> 方法：只读（Read / Grep / Glob，未构建、未跑用例、未改任何源文件）；每条都顺着调用方与 `src/tests` 核过，核过的位置写在「依据」里。

---

## 正文

### 1. Modbus 从站「新连接顶旧连接」时对空指针调 deleteLater：进程崩溃（旧 socket 也永不释放）
- 严重度：严重（崩溃）
- 把握：确定
- 位置：`src/04通信/SlaveChannel.cpp:99-104`、`src/04通信/SlaveChannel.cpp:108-113`
- 触发：从站通道已有一条处于 Connected 的连接（典型现场：PLC 掉电 / 拔网线后旧 TCP 半开、PLC 重启后重连；或两台主站同时来连）→ 第二条连接到达 → `onNewConnection` 走「新踢旧」分支 → `m_pSock->abort()` → Qt 在 `abort()→close()→disconnectFromHost()` 里对原先 Connected 的 socket **同步** emit `disconnected()` → 第 109 行接在旧 socket 上的 lambda（同线程直连）立刻执行 `m_pSock = nullptr` → 回到第 103 行 `m_pSock->deleteLater()` 对空指针调用。Qt 6.7 起 `QObject::deleteLater()` 先读 `d_func()->deleteLaterCalled`，本项目用 Qt 6.10.1（`CMakePresets.json:12`），空 `this` 必然访问违例，通道线程崩、整个 Quartz 退出。即使在旧版 Qt（只打 "Unexpected null receiver" 警告）上，旧 socket 也从此没人删。
- 依据：
  ```cpp
  if (m_pSock) {
      m_pSock->abort();          // 同步发 disconnected → lambda 把 m_pSock 置空
      m_pSock->deleteLater();    // 此时 m_pSock == nullptr
  }
  ...
  QObject::connect(m_pSock, &QTcpSocket::disconnected, m_pSock, [this] {
      m_pState->store(LinkState::Offline, ...); m_pSock = nullptr; m_rx.clear(); });
  ```
  同一语义的 `TcpServerTransport::acceptPending`（`src/04通信/TcpServerTransport.cpp:57-65`）没有接 disconnected，所以那边没事；从站这边是独有的。`src/tests/TestSlaveChannel.cpp` 全部用例都是「一个主站连、停、再起新从站」，没有一条覆盖「第二条连接顶掉第一条」（grep「顶掉 / 新踢旧」在从站用例里为零）。
  另：disconnected lambda 只置空、不 `deleteLater`，正常断开的连接对象挂在 `m_pServer` 名下直到通道停——对每次轮询都重连的 HMI / PLC，7×24 下逐条累积。
- 建议修法：踢旧时先取局部量并断开信号（`QTcpSocket* pOld = m_pSock; m_pSock = nullptr; pOld->disconnect(this); pOld->abort(); pOld->deleteLater();`），disconnected lambda 里改为 `sender()->deleteLater()` 且只在 `m_pSock` 仍等于该 socket 时置空；补一条「两条连接先后到达」用例。

### 2. 「超时不断链」口径下，上一笔的迟到应答会被当成下一笔的应答（读数错位一拍），Modbus TCP 不核事务号
- 严重度：重要（读到别的请求的值 → 对位偏差 / 判定读错；可能升级为设备误动作）
- 把握：可能（需 `keepLinkOnTimeout: true` 且 PLC 应答慢到超时之后才到）
- 位置：`src/04通信/MasterChannel.cpp:167-178`、`src/04通信/MasterChannel.cpp:240-256`、`src/04通信/协议/ModbusTcp.cpp:114-161`、`src/04通信/协议/ModbusTcp.cpp:185-210`
- 触发：通道配 `keepLinkOnTimeout: true`（CommConfig 对任何协议都放行，`src/04通信/CommConfig.cpp:302`）。第 N 笔读超时 → `onExchangeTimeout` 只清应用层缓冲、链路保持 → 第 N+1 笔：`discardInput()` 只能丢「发送之前已经到达」的字节，随后发请求、清 `m_rxBuf`、开始收 → PLC 对第 N 笔的迟到应答恰好在「N+1 已发出、N+1 的应答未到」这段窗口里到达（PLC 慢正是第 N 笔超时的原因，这个窗口最常见）→ `frameLength` 凑出一帧 → `decodeReadWords` 只核功能码与字节数，字数相同就当成 N+1 的结果交回。写方向同理：`decodeWriteAck` 不核起址 / 数量，迟到的写应答会冒充本笔写成功。
- 依据：`ModbusTcp::decodeReadWords` 调 `parseMbap(frame, nullptr, nullptr, &pdu, pErr)`，事务号与单元号都丢弃不比；`encodeReadWords` 每笔 `++m_nTransId` 却从不回核。README 04 写的是「迟到应答交给下一笔的 discardInput」（`src/04通信/README.md` keepLinkOnTimeout 那一条），但 discardInput 覆盖不到「发出之后才到」的那一段。对应用例 `src/tests/TestMasterChannelBv.cpp:451-473` 在两笔之间 `msleep(400)`，让迟到帧在下一笔发送**之前**就到，没有覆盖这个窗口。
- 建议修法：Modbus TCP 在应答解码时核对事务号（与最近一次请求的 `m_nTransId` 相等，不等就丢弃该帧继续收、直到时限）；PC-Link 这类没有序号的 ASCII 协议在 keepLink 口径下说明这一残余风险，或超时后的下一笔先做一次「空等丢弃」再发。

### 3. 主站调用方的等待预算不含排队时间、弃置标志不是原子抢占：调用方报「请求超时」时这笔写可能已经发到 PLC 并被执行
- 严重度：重要（报失败但 PLC 已动作：上层若补写 / 报警处置会与 PLC 实际状态不一致）
- 把握：可能（需两个以上调用方共用一个主站通道，或一笔交换的写阶段明显耗时）
- 位置：`src/04通信/MasterChannel.cpp:344-345`、`src/04通信/MasterChannel.cpp:551-568`
- 触发：工位 A、B 共用一个主站通道（同一台 PLC 的常见配置）。A 的交换占满约 `requestTimeoutMs`（例如 keepLink 口径下 PLC 一时不回）→ B 的交换在队列里等了约 T 才轮到 → 通道线程在 `service()` 开头读到 `bAbandoned == false`，开始发 B 的写 → B 的调用方从**投递时刻**起只等 `T + 250 ms`，此刻到点，置 `bAbandoned` 后补一次 `tryAcquire(0)` 失败，返回「通道线程未在时限内回话」→ 通道线程照样把写发完、PLC 执行。调用方拿到的是「没写成」，实际已写。
- 依据：
  ```cpp
  void MasterChannel::Worker::service(...) {
      if (pEx->bAbandoned.load(std::memory_order_relaxed)) return;   // 只在开头看一眼
      ...  // 之后整笔写读都不再看
  ```
  ```cpp
  if (!pEx->done.tryAcquire(1, m_opts.nRequestTimeoutMs + 250)) {   // 从投递算起，含排队
      pEx->bAbandoned.store(true, ...);
  ```
  同模块的 `TextChannel` 已经为同一问题做了「CAS 抢占：调用方抢到弃置 = 一定没发；通道线程抢到在做 = 调用方接着等真结论」（`src/04通信/TextChannel.cpp:33-41`、`99-108`、`362-374`，注释原话「对运动命令，『可能发了也可能没发』比明确的失败难处置得多」），主站没有跟进。
- 建议修法：照 TextChannel 改成三态 CAS（0 等着 / 1 在做 / 2 弃置）：调用方超时先 CAS(0→2)，抢不到就再等通道线程给真结论；或把调用方的预算改成「开始执行时刻 + T + 余量」。

### 4. 宿主 SDK 取原图（qz_image_copy RAW）在结果队列锁里整幅拷像素，挡住工位线程的结果发布
- 严重度：重要（工位节拍抖动：工位线程在发布回调里等这把锁）
- 把握：确定
- 位置：`src/11宿主/HostApi.cpp:375-388`、`src/11宿主/HostResultQueue.h:42-49`、`src/11宿主/HostResultQueue.cpp:12-13`
- 触发：上位机每件调一次 `qz_image_copy(h, id, QZ_IMAGE_RAW, …)`（C# 示例的常规用法）→ `withEntry` 持 `m_mutex` 期间执行 `describeImage`（HALCON AccessChannel / GetImagePointer1Rect）与 `copyImage`（12 MP 单通道约 12 MB 逐行 memcpy；三通道是逐像素交错 36 MB）→ 同一时刻工位线程跑完下一件，`SolutionAssembler` 的发布回调 `queue.push(rec)` 要同一把锁，被挡几毫秒到几十毫秒。
- 依据：同文件 `ensureDisplay` 的注释写明「**烧图必须在队列锁之外做**：入队是工位线程干的，而队列的锁是同一把。在锁内烧一张 12 MP 的图会把工位线程挡住几十毫秒——产线节拍就是被它决定的」，并为显示图做了「持锁取 shared_ptr → 放锁 → 处理」三步；`HostResultQueue.h:32-33` 也写「绝不烧图、绝不拷像素——那会拖慢工位线程」。RAW 分支没照这条做：
  ```cpp
  h->core.queue().withEntry(run_id, [&](Entry& e) {
      ... describeImage(e.record.pFrame->hoImage, &view, &strErr) ...
      nRc = quartz::host::copyImage(view, buf, cap, &strErr) ? view.bytes() : QZ_ERR_FAILED;   // 锁内拷整幅
  });
  ```
  `qz_image_info(RAW)` 也在锁内调 HALCON，量小但同一问题。
- 建议修法：与 `ensureDisplay` 同法：锁内只取出 `FramePtr` 拷贝，放锁后再 describe / copy。

### 5. Modbus 从站对 FC03 / FC16 的数量不按规范设上限：应答字节计数被截断成畸形帧
- 严重度：次要
- 把握：确定
- 位置：`src/04通信/SlaveChannel.cpp:161-171`、`src/04通信/SlaveChannel.cpp:178-191`
- 触发：从站映像缺省 512 字（`src/04通信/CommConfig.cpp:297`）。对端 FC03 读 128 字以上（在映像范围内就放行）→ `p.append(static_cast<char>(nQty * 2))` 把 256 以上的字节数截成一个字节（读 200 字写成 144），后面却跟 400 字节数据，主站按字节数解就错位；读到 32 768 字以上时 MBAP 长度字段 `1 + pdu.size()` 也溢出 16 位。FC16 不核 `pdu[5]`（字节计数）与 nQty 是否相符，也不限 123。
- 依据：Modbus 规范 FC03 数量 1–125、FC16 数量 1–123，超出应回异常码 3；本函数只交给 `RegisterImage::read/write` 核映像边界（`src/04通信/RegisterImage.cpp:16`、`31`）。`TestSlaveChannel.cpp` 只测了 14+4>16 越界回异常 2，没测超规范数量。
- 建议修法：FC03 `nQty` 不在 1–125、FC16 不在 1–123 或 `pdu[5] != 2*nQty` 时回异常码 3。

### 6. TCP 文本插件：缺省监听全部网卡、无认证即可远程启停产线，且满员拒绝没有上限与日志汇总
- 严重度：次要（安全面；只在授予了「控制」的实例上成立）
- 把握：确定
- 位置：`src/12通讯插件/插件/TCP文本/TcpTextProtocol.h:333`、`347`、`382`、`396-441`；`src/12通讯插件/插件/TCP文本/TcpText.cpp:312-327`
- 触发：① 新建 TCP 文本实例并授予控制 → 缺省 `bind = 0.0.0.0`，同网段任何主机连上发 `START` / `ABORT` / `RESET` / `HALT` 即执行，校验页不出任何提醒。REST 与 OPC UA 两个插件缺省 `127.0.0.1`，改成对外地址时校验给黄色「没有认证、不加密」提示（`RestApi.h:98-101`、`OpcUaModel.h:115-117`），本插件没有。② 连接洪泛时每拒一个都 `push_back` 进 `vecClosing`（没有上限，REST 是 `kMaxClosing = 64`）并各记一条 Warn（REST 评审 A-I2 已改成 10 s 汇总一条，`Rest.cpp:440-445`）；且没有空闲踢除（REST 有 `evictIdle`），16 个只连不发的客户端即可长期占满名额，真 PLC 再连只收到 `ERR - 0 too many clients`。
- 依据：`acceptAll` 拒绝分支 `p->vecClosing.push_back(...)`、`logWarn(... "拒了" ...)` 每次都执行；`flushAndReap` 只关 `bDead` 与半关发完的连接，没有空闲时限。
- 建议修法：缺省改 `127.0.0.1`（或保留 0.0.0.0 但校验给黄色提醒）；拒绝路径照 REST 加 `kMaxClosing` 与 10 s 汇总；满员时踢最久空闲的连接。

### 7. TCP 文本插件的参数提示写「推一行 ERROR <码> <原因>」，实际协议推的是 FAULT
- 严重度：次要
- 把握：确定
- 位置：`src/12通讯插件/插件/TCP文本/TcpTextProtocol.h:392`
- 触发：现场按设备窗口里「推错误」的提示去写对端解析程序，等 `ERROR` 前缀，永远等不到。
- 依据：`faultLine()`（同文件 204-206 行）输出 `FAULT <码> <原因>`，评审 B-M9 已从 ERROR 改名；对接文档 `docs/通讯插件-TCP文本.md:69` 也写 FAULT，只有参数声明里的 hint 没跟上。
- 建议修法：hint 改成「产线出错时推一行 FAULT <码> <原因>」。

### 8. 用户表的迭代次数无上下限、口令哈希非常量时间比较（方案口令那边已做）
- 严重度：次要
- 把握：确定
- 位置：`src/08权限/UserStore.cpp:112-120`、`src/08权限/UserStore.cpp:182`
- 触发：`config/users.json` 被改坏 / 被篡改，某用户 `iterations` 写成 2 000 000 000 → 登录框里一按「登录」就在界面线程跑二十亿次 HMAC，界面卡死（停止按钮也按不下）；写成 0 或负数则退化成单次 HMAC。比较用 `QString !=`，非常量时间。
- 依据：同模块 `SolutionLock.cpp:17-22` 与 `47-55` 对方案口令的同一个 PBKDF2 做了 `kMinIter = 1000 / kMaxIter = 1e7` 钳位（注释「一份改坏的文件不能把校验拖成几分钟」）与 `constantTimeEquals`，用户表没跟进。`fromJson` 对 iterations 只做 `toInt(10000)`。
- 建议修法：`fromJson` 里 iterations 不在 1000–1e7 就按坏表处理（走 bootstrap 的备份恢复）；`verify` 改用 `constantTimeEquals`。

### 9. 主站单笔交换的写、读各给满一个请求时限，最坏可达 2×requestTimeoutMs，越过停机预算
- 严重度：次要（停机时通道线程被强杀并置毒，需重启进程）
- 把握：可能（写阶段要真的阻塞：串口硬件流控 CTS 拉低、或 TCP 对端零窗口）
- 位置：`src/04通信/MasterChannel.cpp:245`、`src/04通信/MasterChannel.cpp:258-270`、`src/04通信/SerialTransport.cpp:133`
- 触发：`writeAll(request, nRequestTimeoutMs)` 可等满 T；读阶段的计时器在写完之后才 `t.start()`，再给满 `nTimeoutMs = T`。T = 2000 ms 时一笔最坏 4000 ms；这时 `stop()` 用 `nStopTimeoutMs = 3000` 等通道线程（`MasterChannel.h:41-42`）→ TerminateThread → `m_bPoisoned`。
- 依据：README 04「`requestTimeoutMs` 上限 2000 ms，必须小于 WorkerHost::stop 的 3000 ms 缺省，否则一次卡住的请求能把停机拖成强制终止」——这条约束的前提是一笔交换总耗时 ≤ T；开链路补发（`openLinkIfAsked`）已经按「整次投递不超过一个请求时限」收紧（评审 F2），写+读这两段没有。
- 建议修法：`exchangeFrame` 的计时从 service 开始算（写与读共用一个截止），或写阶段只给剩余预算。

---

## 违反模块规定

| 规定原文（出处） | 违反位置 | 说明 |
|---|---|---|
| 「`TcpServerTransport.h/.cpp` 监听。**单活动连接、新踢旧并记 Warn**」，从站「单活动连接、新踢旧，与 TcpServerTransport 同款语义（架构设计 §7.2 明文）」（`src/04通信/README.md`、`SlaveChannel.cpp:100` 注释） | `src/04通信/SlaveChannel.cpp:99-104` | 新踢旧这条路径本身会崩（第 1 条） |
| 「通道级 `keepLinkOnTimeout: true` … 只作废这一笔、链路保持，**迟到应答交给下一笔的 `discardInput`**」（`src/04通信/README.md`） | `src/04通信/MasterChannel.cpp:240-256`、`协议/ModbusTcp.cpp:114-161` | discardInput 覆盖不到「下一笔发出后才到」的迟到应答，文档给的保证不成立（第 2 条） |
| 「**`requestTimeoutMs` 上限 2000 ms**，必须小于 `WorkerHost::stop` 的 3000 ms 缺省，否则一次卡住的请求能把停机拖成强制终止」（`src/04通信/README.md`） | `src/04通信/MasterChannel.cpp:245`、`258-270` | 写、读各给满 T，单笔最坏 2T（第 9 条） |
| 「在工位线程上调用… **只做入队，绝不烧图、绝不拷像素**——那会拖慢工位线程」（`src/11宿主/HostResultQueue.h:32-33`）；「**烧图必须在队列锁之外做**」（`src/11宿主/HostApi.cpp:256-264`） | `src/11宿主/HostApi.cpp:375-388` | RAW 拷图在队列锁内（第 4 条） |

未发现违反 03 / 08 / 12 / 00 README 明文的地方：相机与 IO / 运动插件宿主均未调 `FreeLibrary`；海康三个坑（枚举后不卸载、定长数组按 sizeof 取、曝光 / 增益写前关 Auto）在 `HikCamera.cpp` 都已照做；用户表只存盐与 PBKDF2 哈希、原子写、两份都坏不建缺省账户；12 目录只含标准库 / Win32 / open62541。

---

## 覆盖范围

**逐行读完：**
- 12通讯插件：`CommPluginKit.h`、`插件/REST/RestHttp.h`、`Rest.cpp`、`RestApi.h`、`RestStore.h`、`RestAssets.h`；`插件/MQTT/MqttCodec.h`、`Mqtt.cpp`、`MqttProtocol.h`；`插件/TCP文本/TcpText.cpp`、`TcpTextProtocol.h`；`插件/存结果/SaveResultsCsv.h`、`SaveResults.cpp`；`插件/OPCUA/OpcUa.cpp`（全文）；`CommAbi.h` 两个字符串助手。
- 04通信：`MasterChannel.cpp`、`TextChannel.cpp`、`SlaveChannel.cpp`、`RegisterImage.cpp`、`TcpClientTransport.cpp`、`TcpServerTransport.cpp`、`协议/ModbusTcp.cpp`、`协议/MitsubishiMc3e.cpp`、`协议/KeyencePcLinkBv.cpp`；`协议/ModbusRtu.cpp`（1-120 行）、`SerialTransport.cpp`（60-184 行）、`CommConfig.cpp`（只 grep 时限 / 端口 / keepLink 解析）。
- 03相机：`插件/海康/HikCamera.cpp`、`PluginCamera.cpp`、`PluginDllLoader.cpp`、`CameraPluginHost.cpp`、`CameraSupervisor.cpp`、`FrameBuilder.cpp`、`AcquisitionWorker.cpp`、`MotionDevice.cpp`、`FrameQueue.h`；`HalconAcqCamera.cpp`（480-691 行 + grep）。
- 08权限：全部 `.cpp` / 主要 `.h`（UserStore、PermGuard、Capability、IdleLogout、PasswordPolicy、SolutionLock、ScopedAuditActor）。
- 11宿主：`HostApi.cpp`、`HostCore.cpp`、`HostImage.cpp`、`HostResultQueue.h/.cpp`。
- 00工程底座：`SpscRingQueue.h`、`BoundedQueue.h`、`WorkerHost.cpp`、`ByteBlockPool.cpp`、`AtomicFile.cpp`；`Logger.cpp`（只 grep 滚动 / 线程部分）。
- 07适配层：`TrialComm.cpp`、`SignalBridge.cpp`、`DisplayWorker.cpp`；`PrecisionCheckJob.cpp`（480-760 行）；其余只 grep 文件写入与除法。
- 为核实调用方读过（范围外）：`src/10应用/CommPluginHost.cpp`（插件 start/stop/destroy 次序，确认每次 start 都是新句柄）、`src/10应用/CommPluginModel.cpp`（参数按声明钳 min/max）、`src/01视觉内核/装配/AsmPluginMotion.cpp`、`src/10应用/DeviceMotionHooks.cpp`（运动目标核有限数）；用例 `TestSlaveChannel.cpp`、`TestMasterChannelBv.cpp`、`TestBoundedQueue.cpp`。

**没读（证据不覆盖这些文件）：**
- 12：`插件/OPCUA/OpcUaModel.h`、`OpcUaSpace.h`（只 grep 监听地址）、`插件/事件记录/EventLogger.cpp`（只 grep 路径）。
- 04：`CommPool.cpp`、`CommDryRun.cpp`、`UdpTransport.cpp`、`CommMonitor.cpp`、`协议/KeyencePcLink.cpp`、`协议/AsciiTemplate.cpp`、各头文件。
- 03：`IoDevice.cpp`、`IoPluginHost.cpp`、`MotionPluginHost.cpp`、`TowerLight.cpp`、`CameraSpec.cpp`、`SimCamera.cpp`、`插件/假相机|假IO|假运动`。
- 00：`CrashGuard.cpp`、`Watchdog.cpp`、`AsyncSink.h`、`ResponsiveWait.cpp`、`LatencyProbe.cpp`、`ObjectPool.h`、`simd/*`、`ProcessQos.cpp`、`ProcMemory.cpp`、`Audit.cpp`、`Paths.cpp`。
- 07：`LocalFlowRunner.cpp`、`AlignBridge.cpp`、`AlarmCenter.cpp`、`AlarmJournal.cpp`、`TrainJob.cpp`、`BatchRunner.cpp`、`TemplateEval.cpp`、`SampleLibrary.cpp`、`BacktestJudge.cpp`、`ImageSet*.cpp`、`DiagBundle.cpp`、`AppSettings.cpp`、`I18n.cpp` 等。
- 11：`OverlayPainter.cpp`、`probe/main.cpp`、`csharp/`。

**看过、判断为无问题或已在注释里写明取舍、因而不报的：** REST 的请求行 / 头 / Content-Length（12 位上限、重复值不等即拒、Transfer-Encoding 回 501）、慢连接 408、发送停滞 30 s、连接上限与空闲踢除、Host 头防 DNS 重绑定、application/json + Sec-Fetch-Site 防跨站、内置网页全用 textContent；MQTT 剩余长度最多 4 字节、入包体 1 MiB 上限、QoS 0 积压软上限；存结果 CSV 的公式前缀加 `'`、文件名只含配方号；OPC UA 入参按声明核类型与 UTF-8、库侧异步超时提前 2 s；海康回调先计数后检查、停流有界自旋；SPSC 内存序；WorkerHost 的 postEvent / 退出竞态；HostCore 启动超时弃置线程的生命期。
