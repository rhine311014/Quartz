# Quartz M4 通信层设计：TCP 传输、四种协议、Modbus 主从、PLC 读写与结果发送

> 日期：2026-09-13　基线：`main` @ `8bdcc3b`（M6a 结项）
> 角色：底层控制与超低延迟通讯线（Driver & Protocol Engineer）
> 上游：`docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md` §M4-T1/T2/T3
> 契约来源：`docs/superpowers/specs/2026-09-02-quartz-architecture-design.md` §7.2（`ITransport` / `IProtocol` / `CommChannel` / `CommPool` 的既定签名与语义）
> 用户 09-13 决策：交付到「传输 + 协议 + 算子内核」；协议四种全做；本切片只做 TCP；Modbus 主站与从站都做

**Goal:** 让「视觉算出来的数」能进 PLC，「PLC 说的话」能进视觉。本切片结束后，用本机 TCP 回环加假 PLC 夹具，能完整演示：找圆量出直径 → 按缩放打包成寄存器 → 写进 PLC；以及 PLC 主动来读 Quartz 维护的寄存器映像。

**Non-Goal:** 不做串口与 Modbus RTU，不做通信触发与件号绑定，不做通信换型，不做界面，不做欧姆龙 FINS 与西门子 S7。

---

## 1. 学基恩士的具体点

| 基恩士做法 | 本切片的落法 |
|---|---|
| **K10 输出分配表**：一张表把结果字段映射到 PLC 地址与报文字段序，不写代码 | `PlcWrite` 与 `SendResult` 的映射行是节点参数（JSON 文本键 `rows` / `template`），界面按节点聚合出总表。见 §9.4 的偏离说明 |
| **通信 & I/O 监视窗**：收发报文逐条可见，看得见谁没回 | `CommMonitor` 环形缓冲，每条记方向、字节、耗时、结果、错误原因；界面消费留给 UI 线 |
| **通信参数与程序分离**：换型不换通信配置 | 通道定义在方案 `comm` 段，节点只引用通道名；换方案不重建通道（换型逻辑在 M4-T5，本切片只保证通道不绑定单个流程） |

**不学的**：基恩士把通信配置藏在向导深处。Quartz 的 `comm` 段是可读 JSON，坏配置在装配期就报出具体原因，不留到运行时。

---

## 2. 架构：两根正交的轴，两种通道

沿用架构文档 §7.2 的分法。`ITransport` 管字节怎么送，`IProtocol` 管字节长什么样。一个通道 = 一个传输 × 一个协议。

本切片相对架构文档增加一层：通道分**主站**与**从站**两种形态，共用 `ICommChannel` 面。

```
                    算子（PLC读 / PLC写 / 发送结果）
                              │  只认通道名，不认形态
                    ┌─────────▼──────────┐
                    │  abi::ICommAccess  │   ← CommPool 实现，注入 RunContext::pComm
                    └─────────┬──────────┘
                    ┌─────────▼──────────┐
                    │      CommPool      │   挂在 Solution 上，不是全局单例
                    └────┬──────────┬────┘
             名字→通道   │          │
              ┌──────────▼───┐  ┌───▼──────────────┐
              │ MasterChannel│  │   SlaveChannel   │
              │ 独占线程     │  │ 监听 + 寄存器映像 │
              │ 请求-应答    │  │ 事件驱动应答      │
              └──┬────────┬──┘  └───┬──────────┬───┘
        ITransport│        │IProtocol │RegisterImage│IProtocol
```

**主站通道**：Quartz 主动连 PLC。算子调 `readWords` 时编码请求、发出、等应答、解码。走一次网络往返。

**从站通道**：Quartz 监听端口，维护一份寄存器映像。PLC 主动连上来读写。算子调 `writeWords` 只是加锁写一段内存，**不进网络、不换线程**。

第二种是低延迟路径。视觉算完偏移量写进映像是亚微秒级操作，PLC 在自己的扫描周期取走，视觉线程一次都不阻塞。这条对后续飞拍与运动同步那条线是地基。

---

## 3. 接口定义

### 3.1 ITransport

照架构文档 §7.2 原样，只加一个 `state()`（重连状态要上屏，`CommMonitor` 与设备页都要问它）。

```cpp
// src/04通信/ITransport.h
namespace quartz::comm {

enum class LinkState { Offline, Connecting, Connected };
const char* linkStateName(LinkState s);

class ITransport {
public:
    virtual ~ITransport() = default;
    virtual bool      open(QString* pErr) = 0;
    virtual void      close() = 0;
    virtual bool      isOpen() const = 0;
    virtual LinkState state() const = 0;
    virtual bool      writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) = 0;
    // 20260913 ZJH 追加读到 pBuf 尾部，不清空——分帧要靠累积缓冲，清空就永远拼不出半包
    virtual bool      readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) = 0;
};

}
```

两个实现：

- `TcpClientTransport`：主动连。`open` 走 `waitForConnected`；断线由通道线程的退避定时器重连，退避 1 / 2 / 4 / 8 / 10 秒封顶（沿用 `CameraSupervisor` 的既有策略，不另发明）。
- `TcpServerTransport`：监听，**只保留一个活动连接**。新连接踢旧连接并记 Warn（架构文档明文要求）。用于自定义 ASCII 的服务端模式。

两者的 socket 都活在通道线程，绝不跨线程访问。

### 3.2 IProtocol

照架构文档 §7.2，加一个 `name()` 用于日志与监视窗。

```cpp
// src/04通信/IProtocol.h
class IProtocol {
public:
    struct Pending { enum class Kind { Read, Write } kind; int nWordCount; };
    virtual ~IProtocol() = default;
    virtual QString name() const = 0;
    // 20260913 ZJH 分帧支点：缓冲里够不够一整帧。返回 -1 = 还不够；返回 >0 = 这一帧的总字节数
    virtual int  frameLength(const QByteArray& buf, const Pending& req) const = 0;
    virtual QByteArray encodeReadWords(const QString& strAddr, int nCount) const = 0;
    virtual bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const = 0;
    virtual QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const = 0;
    virtual bool decodeWriteAck(const QByteArray& frame, QString* pErr) const = 0;
    // 20260913 ZJH 一次请求最多几个字。读写上限不同的协议（Modbus 读 125 写 123）一律返回**较小**的那个：
    // 这个值是给调用方拆分长请求用的，取小才对两个方向都安全
    virtual int  maxWordsPerRequest() const = 0;
};
```

`frameLength` 是整个设计的支点。三菱 MC 3E 靠长度前缀分帧，基恩士 PC-Link 靠行尾分帧，Modbus TCP 靠 MBAP 的长度字段。分帧规则由协议回答，不写死在 socket 层。

**地址是字符串**。`"D100"` / `"M200"` / `"400001"` 各协议自己解析，通道层不认识软元件。`ICommAccess` 那一层的地址是 `int`，由通道按协议缺省软元件前缀补全（Modbus 直接用数值，MC 3E 缺省 `D`，PC-Link 缺省 `DM`），方案里可覆盖前缀。

### 3.3 ICommChannel

```cpp
// src/04通信/ICommChannel.h
class ICommChannel {
public:
    virtual ~ICommChannel() = default;
    virtual QString   name() const = 0;
    virtual LinkState state() const = 0;
    virtual bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr) = 0;
    virtual bool writeWords(int nAddr, const QVector<quint16>& words, QString* pErr) = 0;
    // 20260913 ZJH 字节通道：SendResult 用。从站通道返回 false 并给「从站通道不发字节」
    virtual bool sendBytes(const QByteArray& data, QString* pErr) = 0;
};
```

### 3.4 abi::ICommAccess 的扩展

现有两个虚函数保持不动，**尾部追加一个**：

```cpp
virtual bool sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) = 0;
```

`kAbiVersion` 保持 2。依据：`ICommAccess.h` 头注原文「新虚函数只准追加在末尾」，且标定线在 `ICalibView.h:22` 已就同一问题立过先例。追加只改 vtable 尾部，算子是**调用方**不是实现方，旧算子的调用点偏移不变。架构线若判定要升版，改一个常量即可，本线无异议。

---

## 4. 线程模型与延迟

`WorkerHost` 跑的是 Qt 事件循环，`stop()` 靠向 worker 队列投递 `onStopping` 与 `quit`。所以通道线程**不得**用死循环占住事件循环，否则 `stop()` 超时会走 terminate 并记 Fatal。

### 4.1 主站通道的一次交换

1. 工位线程建 `std::shared_ptr<Exchange>`，填请求，`WorkerHost::invoke` 投到通道线程。
2. 工位线程在 `Exchange::sem` 上等，超时上限 `requestTimeoutMs`。
3. 通道线程被事件循环唤醒，跑 `service(ex)`：编码 → `writeAll` → 循环 `readAvailable` 直到 `frameLength` 满足 → 解码 → 填结果 → `sem.release()`。
4. 超时：工位线程置 `ex->bAbandoned`，通道线程回来发现已弃置就只丢弃、不写结果（`shared_ptr` 保证对象还活着，不会写已释放内存）。

用 `invoke` 而不是定时器轮询，是为了**没有轮询延迟**：请求一到事件循环立刻醒。

### 4.2 三条硬约束

- **`requestTimeoutMs` 上限 2000**，必须小于 `WorkerHost::stop` 的 3000 缺省。否则一次卡住的请求会把停机拖成强制终止。
- **超时只断连加退避重连，绝不重发**（架构文档明文）。重发会让 PLC 侧的写操作重复执行。
- **同一通道的请求串行**。多工位共用一个通道时天然排队，这是 PLC 侧的要求，不是实现偷懒。

### 4.3 从站通道

没有请求队列。两条路径互不干扰：

- **算子侧**：`writeWords` / `readWords` 在**调用者线程**直接加锁读写 `RegisterImage`，不换线程、不进网络。
- **网络侧**：`QTcpServer::newConnection` 与 socket 的 `readyRead` 在通道线程由事件循环驱动，解出请求后从同一份映像取数应答。

`RegisterImage` 用 `QReadWriteLock`。读多写少，且写是短临界区的 `memcpy` 语义。

### 4.4 延迟基准（本线职责）

`CommMonitor` 每条记录带一个 `nElapsedUs`。另做一次性基准程序（放 `.tmp_test/`，跑完删）测本机回环的往返延迟 P50 / P99。

两条已知坑必须照做，来源是项目规约第 10、11 条：

- **必须预热**。Windows winsock 首次建连走慢路径，不预热的话 P99 永远是冷启动那一次。主循环前空跑十次丢弃。
- **读应答按帧长读满就停**。绝不用「死等对端断连」的读法，那会让连接与句柄累积泄漏。

---

## 5. 四种协议

每种至少 20 条编解码往返用例，报文逐字节对照手册。

### 5.1 Modbus TCP

MBAP 头 7 字节：事务号 2、协议号 2（恒 0）、长度 2、单元号 1。长度字段计的是**单元号加 PDU**的字节数。

| 功能 | 请求 PDU | 应答 PDU | 上限 |
|---|---|---|---|
| FC03 读保持寄存器 | `03` + 起址 2 + 数量 2 | `03` + 字节数 1 + 数据 | 125 字 |
| FC06 写单个寄存器 | `06` + 地址 2 + 值 2 | 原样回显 | 1 字 |
| FC16 写多个寄存器 | `10` + 起址 2 + 数量 2 + 字节数 1 + 数据 | `10` + 起址 2 + 数量 2 | 123 字 |

异常应答：功能码最高位置 1，后跟一字节异常码。异常码 1/2/3/4 各一条用例，错误文案要带异常码原值。

`frameLength`：不足 6 字节返回 -1；够 6 字节后读长度字段，总长 = 6 + 长度。所有多字节字段大端。

`maxWordsPerRequest()` 返回 123，取的是读 125 与写 123 里较小的那个。

写单个字用 FC06 还是 FC16：**一个字用 FC06，多个字用 FC16**。有些老 PLC 只认其中一种，协议段给一个布尔键 `forceFc16` 强制一律用 FC16，缺省 `false`。

### 5.2 三菱 MC 3E（二进制）

请求头 9 字节：副头 `50 00`、网络号 1、PC 号 `FF`、请求目标模块 IO 号 2（`FF 03`）、请求目标模块站号 1、请求数据长 2、CPU 监视定时器 2。副头之后的多字节字段一律**小端**。

- 成批读字：指令 `0401`、子指令 `0000`、首软元件 3 字节小端、软元件代码 1 字节、点数 2 字节。
- 成批写字：指令 `1401`、子指令 `0000`，其余同上再跟数据。
- 应答：副头 `D0 00`、五字节路由、应答数据长 2、结束代码 2。结束代码非零即错误，文案要带原值。

软元件代码表只做常用的：`D`=`A8`、`W`=`B4`、`R`=`AF`、`M`=`90`、`ZR`=`B0`。

`frameLength`：不足 9 字节返回 -1；够则总长 = 9 + 应答数据长。上限一次 960 字。

### 5.3 基恩士 PC-Link（KV 上位链路 ASCII）

行尾 `\r` 分帧。

| 操作 | 请求 | 正常应答 |
|---|---|---|
| 读单点 | `RD DM100\r` | `00123\r` |
| 成批读 | `RDS DM100 2\r` | `00123 00456\r` |
| 写单点 | `WR DM100 123\r` | `OK\r` |
| 成批写 | `WRS DM100 2 1 2\r` | `OK\r` |

错误应答形如 `E0\r` / `E1\r` / `E4\r`，各一条用例。数值是**十进制定宽五位**，不是十六进制，这是最容易写错的一处，用例专门照它。

`frameLength`：找 `\r`，找到返回其下标加一，没找到返回 -1。

`maxWordsPerRequest()` 返回 64。这是本实现自定的保守上限，不是协议硬限：KV 各机型的成批点数上限不一致，手册也按机型分表，取一个各型都容得下的值，需要更大再按机型放宽。

### 5.4 自定义 ASCII 模板

给非 PLC 的上位机与读码枪用，也给 `SendResult` 打报文。

参数：起始符、结束符、字段分隔符、字段序、校验方式（无 / BCC 异或 / CRC16-Modbus）、校验位置（结束符前）。

它不实现 `encodeReadWords`（返回空并报「本协议不支持字读写」），只走 `sendBytes` 路径。这是有意的：模板协议描述的是报文形状，不是寄存器语义。

---

## 6. 从站寄存器映像

```cpp
// src/04通信/RegisterImage.h
class RegisterImage {
public:
    explicit RegisterImage(int nSize);
    int  size() const;
    bool read(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr) const;
    bool write(int nAddr, const QVector<quint16>& words, QString* pErr);
private:
    mutable QReadWriteLock m_lock;
    QVector<quint16>       m_words;
};
```

v1 只做保持寄存器一种区，大小由方案配置。越界一律拒绝并给出「地址 X 数量 N 超出映像大小 M」，绝不夹紧后照写。

**并发不撕裂**：一次 `write` 的 N 个字在一把写锁内完成，PLC 侧读到的要么全是旧值要么全是新值。这条要有用例：一条线程反复写两个字为 `{k, k}`，另一条线程反复读，读到的两个字必须永远相等。

---

## 7. 方案 comm 段与装配注入

`Solution::comm` 现在是「原样存不解释」。本切片给它定义结构，由新增的 `CommConfig` 解析成强类型。

```json
"comm": {
  "channels": [
    { "name": "plc1", "kind": "master",
      "transport": { "type": "tcpClient", "host": "127.0.0.1", "port": 502, "connectTimeoutMs": 1000 },
      "protocol":  { "type": "modbusTcp", "unitId": 1 },
      "requestTimeoutMs": 1000, "addrPrefix": "" },
    { "name": "plc2", "kind": "slave",
      "transport": { "type": "tcpServer", "port": 5020 },
      "protocol":  { "type": "modbusTcp", "unitId": 1 },
      "registerSize": 512 }
  ]
}
```

未知键原样保留，与方案其余部分的前向兼容规则一致。重名通道、缺 name、端口越界、协议名不认识，一律装配期失败并给具体原因。

**注入链**（跨到架构线地盘的两处改动，签名先发对端）：

1. `StationRunner` 加 `void setCommAccess(abi::ICommAccess* pComm)`，在 `runOne` 组 `RunContext` 时填 `rc.pComm`。与既有的 `setPublisher` / `setTriggerFn` 同款，锁内拷贝。
2. `SolutionAssembler::build` 按 `Solution::comm` 建 `CommPool`，对每个本地工位调 `setCommAccess`。`startAll` 起通道，`stopAll` 先停通道再停工位。

方案没有 `comm` 段时 `CommPool` 为空，`pComm` 保持 `nullptr`，一切照旧。这保证 `default.json` 与 `grid_demo.json` 的无头闸门一个字节不受影响。

---

## 8. 三个算子

`ITool::category()` 都返回 `通信`。都不发判定，`Judge` 那一层不参与。

**界面分类要补一档**。`ui::ToolCategory` 现在只有采集 / 定位 / 测量 / 读码识别 / 判定 / 模板 / 其它七档，没有通信。而 `TestToolCatalog` 断言「每个已登记类型都要归类」，即分类不得是「其它」。所以要给枚举加一个 `Comm`，并在 `categoryName` 里给出「通信」。

配色**不动** `ThemeTokens`：`Comm` 映射到已有的 `colorNodeOther`。这照的是模板类别的先例，`ToolCatalog.cpp:78` 原注写明「只留了 6 个节点色，模板类别映射到其它色」。这样 UI 线地盘只碰 `ToolCatalog.h/.cpp` 两个文件，主题令牌一个字节不动。

### 8.1 PLC 读（`src/06检测工具/07PLC读/`）

| 参数 | 类型 | 说明 |
|---|---|---|
| `channel` | String | 通道名 |
| `address` | Int | 起始地址 |
| `count` | Int | 读多少个**值**。32 位格式一个值占两个字，所以字数 = `count` 或 `count × 2`，超过协议的 `maxWordsPerRequest()` 时由通道拆成多次请求 |
| `format` | Enum | `u16` / `s16` / `u32` / `s32` / `f32` |
| `wordOrder` | Enum | `highFirst` / `lowFirst`，32 位才有意义 |
| `scale` | Double | 读到的整数除以它得到工程值 |

输出字段：`values`（标量表）。通道不存在、离线、地址越界，一律 `Failed` 并写 `ctx.strError`。

### 8.2 PLC 写（`src/06检测工具/08PLC写/`）

| 参数 | 类型 | 说明 |
|---|---|---|
| `channel` | String | 通道名 |
| `address` | Int | 起始地址 |
| `rows` | String（JSON 文本） | 映射行 |

一行形如 `{"key":"找圆1.diameter","format":"s32","wordOrder":"highFirst","scale":100}`。按行顺序依次占用寄存器，`u16`/`s16` 占一个字，`u32`/`s32`/`f32` 占两个。缺键的行按 `onMissing` 策略处理：`fail` 或 `zero`，缺省 `fail`。

输出字段：`wordCount`（实际写了几个字）。

### 8.3 发送结果（`src/06检测工具/20发送结果/`）

| 参数 | 类型 | 说明 |
|---|---|---|
| `channel` | String | 通道名 |
| `template` | String | 报文模板，占位符 `{节点.字段}`，另有 `{station}` `{result}` `{partNo}` `{seq}` |
| `terminator` | Enum | `none` / `CR` / `LF` / `CRLF` |
| `checksum` | Enum | `none` / `BCC` / `CRC16` |
| `numberFormat` | String | 数值占位符的格式串，缺省 `%.3f` |

输出字段：`text`（实际发出的报文，去掉校验与结束符）、`bytes`（发出字节数）。

### 8.4 一处偏离：映射行放节点上，不做方案级独立表

总体计划写的是「`OutputMap`（方案级 JSON）」。本设计把映射行放在 `PlcWrite` 与 `SendResult` 的节点参数上。

理由三条：

1. **只有一处真相**。方案级表加节点参数是两份配置，迟早对不上。
2. **多工位天然分表**。每个工位有自己的 PLC 写节点，方案级一张表反而要额外的工位列。
3. **界面照样能出总表**。UI 线遍历全部 `PlcWrite` 节点的 `rows` 聚合即可，K10 的「一张表」体验不丢。

代价是「换一个 PLC 地址布局」要逐节点改。若现场证明这个代价真实存在，再加方案级覆盖层不迟，那是纯增量。

---

## 9. 无硬件验证方式

全部验证用本机 TCP 回环加 `src/tests/FakePlc`，不需要任何硬件。

`FakePlc` 是测试夹具，能应答 Modbus TCP / MC 3E / PC-Link 三种协议，并能**主动注入故障**：

| 注入项 | 用途 |
|---|---|
| `dropNow()` | 断线重连：验证退避与自动恢复 |
| `setSplitFrames(true)` | 半包：应答分两次发，中间隔 20 ms，验证分帧累积 |
| `setCoalesceFrames(true)` | 粘包：两帧一次发出，验证 `frameLength` 切分不吃掉下一帧 |
| `setSilent(true)` | 不应答：验证请求超时与「只断连不重发」 |
| `setExceptionCode(n)` | 错误应答：验证错误文案带原始错误码 |

核心判据：

| # | 判据 | 归属 |
|---|---|---|
| 1a | 回环十万次**字节**收发零丢零错（P1 没有协议，用回声服务端与定长报文照传输层） | P1 |
| 1b | 回环十万条**协议报文**零丢零错（Modbus TCP 打头） | P2 |
| 2 | `FakePlc` 主动断线后 30 秒内自动恢复 | P1 |
| 3 | 每协议至少 20 条编解码往返，报文逐字节对照手册 | P2 |
| 4 | 半包 / 粘包 / 静默 / 异常码 四种注入各有用例 | P2 |
| 5 | 假 PLC 当客户端读走我方寄存器，值正确 | P3 |
| 6 | 映像并发读写不撕裂 | P3 |
| 7 | 坏配置装配失败并给具体原因；通道全生命周期无泄漏 | P4 |
| 8 | 找圆直径经缩放写进保持寄存器，假 PLC 侧读数正确 | P5 |
| 9 | 全量用例只增不减、零警告、无头 `pass=20`、GUI 冒烟零错误 | P6 |

---

## 10. 错误处理与失败语义

| 情形 | 处置 |
|---|---|
| 通道名不存在 | 算子 `Failed`，`ctx.strError` = 「通道 X 未在方案 comm 段定义」 |
| 通道离线 | 算子 `Failed`，带当前重连状态与已重试次数 |
| 请求超时 | 关连接、进退避重连、算子 `Failed`。**绝不重发** |
| 协议异常应答 | 算子 `Failed`，文案带协议原始错误码 |
| 地址越界 | 算子 `Failed`，给出请求范围与允许范围。绝不夹紧后照写 |
| 结果键缺失 | 按 `onMissing` 决定 `Failed` 或补零 |
| 半包 | 继续累积直到 `frameLength` 满足或超时 |
| 粘包 | 按 `frameLength` 切出本帧，余下留在缓冲给下一次 |

算子内所有异常都在算子边界内转成 `Failed`，绝不向引擎抛。这与既有算子的契约一致。

---

## 11. 不在本阶段

- 串口传输与 Modbus RTU（下一切片；`Qt6::SerialPort` 本机已确认存在）
- 通信触发与件号绑定（M4-T4）
- 通信换型（M4-T5）
- 界面：通道列表、通信监视窗、报文测试发送框、输出分配表表格（UI 线）
- 欧姆龙 FINS、西门子 S7（用户决策：按现场需求追加）
- 运动控制卡与飞拍同步（本线另一条工作线，尚未立项）
- Modbus 的线圈与离散量区、输入寄存器区（v1 只做保持寄存器）

---

## 12. 与其他会话的边界

并行会话共用 `main`。本切片要碰的共享文件与处置：

| 文件 | 谁在改 | 我的处置 |
|---|---|---|
| 根 `CMakeLists.txt` | 无 | 加 `Qt6::Network` 到 `find_package` |
| `src/06检测工具/CMakeLists.txt` | 算法线有未提交改动 | 只加三行 `add_subdirectory`，只暂存自己的 hunk |
| `src/tests/CMakeLists.txt` | 算法线有未提交改动 | 只加自己的用例文件行，只暂存自己的 hunk |
| `src/09界面/主题/ToolCatalog.h` | UI 线地盘 | 枚举加 `Comm` 一档。不动 `ThemeTokens` |
| `src/09界面/主题/ToolCatalog.cpp` | 算法线有未提交改动 | 加三个算子目录项、`categoryName` 的通信档、`categoryColor` 映射到 `colorNodeOther`。只暂存自己的 hunk |
| `src/tests/TestToolCatalog.cpp` | 无 | 补一条通信档的名称与配色断言 |
| `src/01视觉内核/StationRunner.h/.cpp` | 架构线地盘 | 签名先发对端再落 |
| `src/10应用/SolutionAssembler.h/.cpp` | 架构线地盘 | 签名先发对端再落 |
| `src/01视觉内核/abi/ICommAccess.h` | 架构线裁定 ABI | 尾部追加，`kAbiVersion` 不动，照 `ICalibView` 先例 |

提交纪律：`git add` 一律列具体路径，提交一律 `git commit -- <路径>`，绝不 `-A` 或 `.`。同一文件里有对端未提交改动时，用 `git diff -U0` 摘自己的 hunk 再 `git apply --cached`。

---

## 13. 分期

一期一提交，六期连续执行。

| 期 | 内容 | 主要文件 |
|---|---|---|
| **P1** | 传输层、通道线程模型、收发监视、假 PLC 骨架 | `ITransport.h`、`TcpClientTransport`、`TcpServerTransport`、`ICommChannel.h`、`MasterChannel`、`CommMonitor`、`tests/FakePlc` |
| **P2** | 四种协议编解码与分帧 | `IProtocol.h`、`协议/ModbusTcp`、`协议/MitsubishiMc3e`、`协议/KeyencePcLink`、`协议/AsciiTemplate` |
| **P3** | Modbus 从站与寄存器映像 | `RegisterImage`、`SlaveChannel` |
| **P4** | 通道池、`ICommAccess` 扩展、方案段解析与装配注入 | `CommConfig`、`CommPool`、`abi/ICommAccess.h`、`StationRunner`、`SolutionAssembler` |
| **P5** | 三个算子 DLL 与工具目录登记 | `07PLC读/`、`08PLC写/`、`20发送结果/`、`ToolCatalog.cpp` |
| **P6** | 闸门、延迟基准、文档与验收记录 | `04通信/README.md`、`DEVLOG.md`、`docs/验收记录-M4.md` |
