# Quartz M4 通信层实施计划：TCP、四协议、Modbus 主从、PLC 读写与结果发送

> **For agentic workers:** REQUIRED SUB-SKILL: 用 superpowers:subagent-driven-development（推荐）或 superpowers:executing-plans 逐任务执行。步骤用 `- [ ]` 复选框跟踪。

**Goal:** 让视觉算出来的数能进 PLC，PLC 说的话能进视觉；全部用本机 TCP 回环加假 PLC 夹具验证，不需要任何硬件。

**Architecture:** 两根正交的轴。`ITransport` 管字节怎么送，`IProtocol` 管字节长什么样，一个通道等于一个传输叠一个协议。通道分主站与从站两种形态，共用 `ICommChannel` 面：主站独占线程做请求应答，从站监听端口维护寄存器映像、算子写它不进网络。`CommPool` 挂在方案上实现 `abi::ICommAccess`，注入 `RunContext::pComm`，三个算子按通道名寻址。

**Tech Stack:** C++20 / MSVC（VS 2026）/ CMake ≥ 3.25 / Qt 6.10.1（本计划新增 **Network**）/ doctest。

**Spec:** `docs/superpowers/specs/2026-09-13-quartz-m4-comm-tcp-modbus-plc-design.md`

## Global Constraints

- 编译器 Visual Studio 2026（MSVC x64），生成器 `Visual Studio 18 2026`；C++20；CMake ≥ 3.25。
- Qt 6.10.1 msvc2022_64 `E:/DevelopmentTools/QT/6.10.1/msvc2022_64`。`Qt6::Network` 已确认存在于该安装。
- 每个 target 都必须带 `HC_LARGE_IMAGES`、`NOMINMAX`、`WIN32_LEAN_AND_MEAN`，算子 DLL 也在内。
- 算子只能链接 `quartz_abi.dll`、`quartz_foundation`、QtCore、HALCON、OpenCV；**不得链接 `quartz_vision`，不得出现 QtWidgets**。本计划的三个算子**也不得链接 `Qt6::Network`**：它们只通过 `abi::ICommAccess` 访问通信，看不见 socket。
- 源文件在 `CMakeLists.txt` 显式列举，不用 GLOB；新增算子子目录后必须手动重新 `cmake --preset vs2026`。
- 测试通过判据是脚本末行 `RESULT total=N passed=N failed=0` 的**条数**，不是退出码；用例只增不减；零警告。
- 阶段闸门：全量用例、无头 `recipes/default.json --frames 20 --fps 20` → `pass=20`、`quartz.exe` 12 s GUI 冒烟 `ExitCode=0` 且 0 条 `[ERROR]`；`recipes/default.json` 与 `recipes/grid_demo.json` **不许改**。
- 变量 camelCase；成员 `m_` 加类型前缀；注释以 `20260913 ZJH` 开头，中文，行尾注释与代码间至少两个空格。
- **提交纪律**：并行会话共用 `main`。`git add` 一律列具体路径，提交一律 `git commit -- <路径…>`，绝不 `-A` 或 `.`。同一文件里有对端未提交改动时，用 `git diff -U0` 摘自己的 hunk 再 `git apply --cached`。**不推送**。
- **`requestTimeoutMs` 上限 2000 ms**，必须小于 `WorkerHost::stop` 的 3000 ms 缺省，否则卡住的请求会把停机拖成强制终止。
- **超时只断连加退避重连，绝不重发。** 重发会让 PLC 侧的写操作重复执行。
- 一次性验证脚本一律放 `.tmp_test/`，任务结束删除；每次代码修改后更新 `DEVLOG.md`。

---

## 文件结构

**新建**

| 文件 | 职责 |
|---|---|
| `src/04通信/CMakeLists.txt` | `quartz_comm` 静态库；链 `Qt6::Network` |
| `src/04通信/ITransport.h` | 传输接口 + `LinkState` + `linkStateName` |
| `src/04通信/TcpClientTransport.h/.cpp` | 主动连，退避重连 |
| `src/04通信/TcpServerTransport.h/.cpp` | 监听，单活动连接，新踢旧 |
| `src/04通信/IProtocol.h` | 协议接口，`frameLength` 是分帧支点 |
| `src/04通信/协议/ModbusTcp.h/.cpp` | FC03 / FC06 / FC16 + 异常应答 |
| `src/04通信/协议/MitsubishiMc3e.h/.cpp` | 3E 二进制，长度前缀分帧 |
| `src/04通信/协议/KeyencePcLink.h/.cpp` | KV 上位链路 ASCII，行尾分帧 |
| `src/04通信/协议/AsciiTemplate.h/.cpp` | 自定义 ASCII 模板，BCC / CRC16 |
| `src/04通信/ICommChannel.h` | 通道共同面（主站与从站） |
| `src/04通信/MasterChannel.h/.cpp` | 传输 × 协议，独占线程，请求应答 |
| `src/04通信/RegisterImage.h/.cpp` | 从站寄存器映像，读写锁 |
| `src/04通信/SlaveChannel.h/.cpp` | 监听 + 事件驱动应答 |
| `src/04通信/CommMonitor.h/.cpp` | 收发流水环形缓冲，带每次往返耗时 |
| `src/04通信/CommConfig.h/.cpp` | 方案 `comm` 段解析成强类型 |
| `src/04通信/CommPool.h/.cpp` | 通道池，实现 `abi::ICommAccess` |
| `src/06检测工具/07PLC读/` | `PlcReadTool` / `PlcReadParams` / `Plugin.cpp` |
| `src/06检测工具/08PLC写/` | `PlcWriteTool` / `PlcWriteParams` / `Plugin.cpp` |
| `src/06检测工具/20发送结果/` | `SendResultTool` / `SendResultParams` / `Plugin.cpp` |
| `src/tests/FakePlc.h/.cpp` | 假 PLC 夹具，三协议应答 + 故障注入 |
| `src/tests/TestTransport.cpp` 等 9 个 | 见各任务 |
| `docs/验收记录-M4.md` | 验收记录 |

**修改**

| 文件 | 改什么 | 冲突风险 |
|---|---|---|
| `CMakeLists.txt` | `find_package` 加 `Network`；`add_subdirectory(src/04通信)` | 无 |
| `src/01视觉内核/abi/ICommAccess.h` | 尾部追加 `sendBytes` | 架构线裁定 ABI |
| `src/01视觉内核/StationRunner.h/.cpp` | 加 `setCommAccess`；`runOne` 填 `rc.pComm` | 架构线地盘 |
| `src/10应用/SolutionAssembler.h/.cpp` | 建 `CommPool`、注入、启停 | 架构线地盘 |
| `src/06检测工具/CMakeLists.txt` | 三行 `add_subdirectory` | **算法线有未提交改动** |
| `src/tests/CMakeLists.txt` | 加用例文件与 `FakePlc.cpp`；链 `quartz_comm` | **算法线有未提交改动** |
| `src/09界面/主题/ToolCatalog.h/.cpp` | 枚举加 `Comm`；三条目录项 | **算法线有未提交改动** |
| `src/tests/TestToolCatalog.cpp` | 补通信档断言 | 无 |
| `src/04通信/README.md` | 回填实际落地 | 无 |

---

# P1 传输层与通道骨架

## Task 1：`quartz_comm` 库骨架与 TCP 客户端传输

**Files:**
- Create: `src/04通信/CMakeLists.txt`、`src/04通信/ITransport.h`、`src/04通信/TcpClientTransport.h`、`src/04通信/TcpClientTransport.cpp`
- Create: `src/tests/TestTransport.cpp`
- Modify: `CMakeLists.txt`（根，第 24 行 `find_package` 与第 52 行附近 `add_subdirectory`）、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `quartz::comm::LinkState{Offline, Connecting, Connected}`、`quartz::comm::linkStateName(LinkState) -> const char*`、`quartz::comm::ITransport`（`open`/`close`/`isOpen`/`state`/`writeAll`/`readAvailable`）、`quartz::comm::TcpClientTransport(QString strHost, quint16 nPort, int nConnectTimeoutMs)`

- [ ] **Step 1：先确认 Qt Network 能被 CMake 找到**

```powershell
cmake --preset vs2026 -LA 2>&1 | Select-String "Qt6Network"
```

找不到就停下报告，不要自己改 Qt 路径。

- [ ] **Step 2：写失败用例**

`src/tests/TestTransport.cpp`：

```cpp
// 20260913 ZJH M4-P1 Task1：TCP 客户端传输。用例自带一个最小回声服务端（QTcpServer），
// 不依赖 FakePlc——FakePlc 要到 Task 4 才有骨架，传输层不该等它
#include <doctest/doctest.h>
#include "ITransport.h"
#include "TcpClientTransport.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QCoreApplication>

using namespace quartz::comm;

namespace {
// 20260913 ZJH 回声服务端：收到什么原样送回。只保留最后一个连接，够用例用
class EchoServer {
public:
    bool listen() {
        // 20260913 ZJH 绑回环并让 OS 挑端口（0）：CI 上写死端口会撞占用
        if (!m_server.listen(QHostAddress::LocalHost, 0)) return false;
        QObject::connect(&m_server, &QTcpServer::newConnection, [this] {
            m_pSock = m_server.nextPendingConnection();
            QObject::connect(m_pSock, &QTcpSocket::readyRead, [this] { m_pSock->write(m_pSock->readAll()); });
        });
        return true;
    }
    quint16 port() const { return m_server.serverPort(); }
    void dropNow() { if (m_pSock) { m_pSock->abort(); m_pSock = nullptr; } }
private:
    QTcpServer  m_server;
    QTcpSocket* m_pSock = nullptr;
};
}   // namespace

TEST_CASE("TCP 客户端传输：连上、发出、读回") {
    EchoServer srv;
    REQUIRE(srv.listen());

    TcpClientTransport tr(QStringLiteral("127.0.0.1"), srv.port(), 1000);
    CHECK(tr.state() == LinkState::Offline);

    QString strErr;
    REQUIRE_MESSAGE(tr.open(&strErr), strErr.toStdString());
    CHECK(tr.isOpen());
    CHECK(tr.state() == LinkState::Connected);

    const QByteArray payload = QByteArrayLiteral("\x01\x02\x03\x04");
    REQUIRE(tr.writeAll(payload, 1000, &strErr));

    QByteArray buf;
    // 20260913 ZJH readAvailable 追加到 buf 尾部而不清空：分帧靠累积，清空就永远拼不出半包
    REQUIRE(tr.readAvailable(&buf, 1000, &strErr));
    CHECK(buf == payload);

    tr.close();
    CHECK_FALSE(tr.isOpen());
}

TEST_CASE("TCP 客户端传输：连不上的端口给出原因，不崩") {
    // 20260913 ZJH 端口 1 在回环上几乎必然无人监听；即使有，open 失败仍是本例期望
    TcpClientTransport tr(QStringLiteral("127.0.0.1"), 1, 300);
    QString strErr;
    CHECK_FALSE(tr.open(&strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(tr.state() == LinkState::Offline);
}
```

- [ ] **Step 3：跑用例确认失败**

```powershell
.\scripts\run_tests.ps1 -SourceFilter "*TestTransport.cpp"
```

期望：编译失败，找不到 `ITransport.h`。

- [ ] **Step 4：写 `ITransport.h`**

```cpp
#pragma once
// 20260913 ZJH M4 通信层的传输接口（架构设计 §7.2）。两根正交的轴之一：本文件管「字节怎么送」，
// 协议管「字节长什么样」。实现类的 socket 一律活在通道线程，绝不跨线程访问
#include <QByteArray>
#include <QString>

namespace quartz::comm {

// 20260913 ZJH 链路状态。Connecting 是「正在退避重连中」，不是「首次连接进行中」——
// 首次 open 是同步的，要么 Connected 要么 Offline
enum class LinkState { Offline, Connecting, Connected };
const char* linkStateName(LinkState state);

class ITransport {
public:
    virtual ~ITransport() = default;
    virtual bool      open(QString* pErr) = 0;      // 20260913 ZJH 同步连；失败必须写 pErr
    virtual void      close() = 0;                  // 20260913 ZJH 幂等
    virtual bool      isOpen() const = 0;
    virtual LinkState state() const = 0;
    virtual bool      writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) = 0;
    // 20260913 ZJH **追加**到 pBuf 尾部，不清空。分帧靠累积缓冲，清空就永远拼不出半包。
    // 返回 false = 出错或超时且一个字节都没读到；读到任意字节即返回 true
    virtual bool      readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) = 0;
};

}   // namespace quartz::comm
```

- [ ] **Step 5：写 `TcpClientTransport.h/.cpp`**

头文件：

```cpp
#pragma once
#include "ITransport.h"
#include <QTcpSocket>
#include <memory>

namespace quartz::comm {

// 20260913 ZJH 主动连 PLC 的传输。socket 在首次 open 时于**调用线程**创建，之后只许该线程用它
// （生产上那就是通道线程）。不自己重连——重连的退避节奏归 MasterChannel 管，传输只回答「现在通不通」
class TcpClientTransport final : public ITransport {
public:
    TcpClientTransport(QString strHost, quint16 nPort, int nConnectTimeoutMs);
    ~TcpClientTransport() override;
    bool      open(QString* pErr) override;
    void      close() override;
    bool      isOpen() const override;
    LinkState state() const override;
    bool      writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) override;
    bool      readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) override;
private:
    const QString                m_strHost;
    const quint16                m_nPort;
    const int                    m_nConnectTimeoutMs;
    std::unique_ptr<QTcpSocket>  m_pSock;
};

}   // namespace quartz::comm
```

实现要点，逐条都要照做：

1. `open`：已开着直接返回 true（幂等）。新建 `QTcpSocket`，`connectToHost` 后 `waitForConnected(m_nConnectTimeoutMs)`。失败写 `pErr` 为 `socket->errorString()` 并**销毁 socket**，不留半开对象。
2. `writeAll`：循环 `write` 直到写完，每轮 `waitForBytesWritten(nTimeoutMs)`。socket 未连返回 false 并写「链路未连接」。
3. `readAvailable`：`waitForReadyRead(nTimeoutMs)`；返回 true 就 `pBuf->append(readAll())` 并返回 true；返回 false 时**要分两种**：`socket->state() != ConnectedState` 是对端断开（写 pErr「对端已断开」并返回 false），否则是超时（写 pErr「读超时」并返回 false）。
4. `state`：socket 为空或未连返回 `Offline`，连上返回 `Connected`。本类不产 `Connecting`。
5. 析构：调 `close()`。

- [ ] **Step 6：写 `src/04通信/CMakeLists.txt`**

```cmake
# 20260913 ZJH M4 通信层（架构设计 §7.2）。静态库，链 Qt6::Network。
# 算子看不见本库——它们只经 abi::ICommAccess 访问通信
add_library(quartz_comm STATIC
    ITransport.h
    ITransport.cpp
    TcpClientTransport.h
    TcpClientTransport.cpp
)
target_include_directories(quartz_comm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(quartz_comm PUBLIC quartz_abi quartz_foundation Qt6::Core Qt6::Network)
```

`ITransport.cpp` 只放 `linkStateName` 的实现。

- [ ] **Step 7：接进根 `CMakeLists.txt`**

第 24 行改成：

```cmake
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)
```

在 `add_subdirectory(src/01视觉内核)` 之后加一行：

```cmake
# 20260913 ZJH M4：通信层。放在视觉内核之后、检测工具之前——装配层要用它，算子不用
add_subdirectory(src/04通信)
```

- [ ] **Step 8：接进 `src/tests/CMakeLists.txt`**

在源文件表末尾加 `TestTransport.cpp`，并给 `quartz_tests` 的 `target_link_libraries` 加 `quartz_comm`。**只改这两处，不碰算法线正在改的行。**

- [ ] **Step 9：重新 configure 并跑用例**

```powershell
cmake --preset vs2026
.\scripts\run_tests.ps1 -SourceFilter "*TestTransport.cpp"
```

期望：末行 `RESULT total=2 passed=2 failed=0`。

- [ ] **Step 10：提交**

```bash
git add src/04通信/CMakeLists.txt src/04通信/ITransport.h src/04通信/ITransport.cpp src/04通信/TcpClientTransport.h src/04通信/TcpClientTransport.cpp src/tests/TestTransport.cpp
git commit -m "feat(comm): M4-P1 传输接口与 TCP 客户端传输" -- src/04通信 src/tests/TestTransport.cpp CMakeLists.txt src/tests/CMakeLists.txt
```

根 `CMakeLists.txt` 与 `src/tests/CMakeLists.txt` 若有对端未提交改动，先 `git diff -U0 -- <文件>` 确认只有自己的 hunk 再暂存。

---

## Task 2：TCP 服务端传输（单活动连接）

**Files:**
- Create: `src/04通信/TcpServerTransport.h`、`src/04通信/TcpServerTransport.cpp`
- Modify: `src/04通信/CMakeLists.txt`、`src/tests/TestTransport.cpp`

**Interfaces:**
- Consumes: Task 1 的 `ITransport`、`LinkState`
- Produces: `quartz::comm::TcpServerTransport(quint16 nPort)`；额外方法 `quint16 boundPort() const`（端口传 0 时用例要问 OS 实际挑了哪个）

- [ ] **Step 1：写失败用例**

追加到 `src/tests/TestTransport.cpp`：

```cpp
TEST_CASE("TCP 服务端传输：单活动连接，新连接踢旧") {
    TcpServerTransport srv(0);          // 20260913 ZJH 0 = 让 OS 挑端口
    QString strErr;
    REQUIRE_MESSAGE(srv.open(&strErr), strErr.toStdString());
    const quint16 nPort = srv.boundPort();
    REQUIRE(nPort != 0);
    CHECK(srv.state() == LinkState::Offline);   // 20260913 ZJH 监听着但没人连 = Offline

    QTcpSocket cliA;
    cliA.connectToHost(QHostAddress::LocalHost, nPort);
    REQUIRE(cliA.waitForConnected(1000));
    cliA.write(QByteArrayLiteral("A"));
    REQUIRE(cliA.waitForBytesWritten(1000));

    QByteArray buf;
    REQUIRE(srv.readAvailable(&buf, 1000, &strErr));
    CHECK(buf == QByteArrayLiteral("A"));
    CHECK(srv.state() == LinkState::Connected);

    // 20260913 ZJH 第二个客户端连上来：旧连接必须被踢掉，服务端此后只跟新的说话
    QTcpSocket cliB;
    cliB.connectToHost(QHostAddress::LocalHost, nPort);
    REQUIRE(cliB.waitForConnected(1000));
    cliB.write(QByteArrayLiteral("B"));
    REQUIRE(cliB.waitForBytesWritten(1000));

    buf.clear();
    REQUIRE(srv.readAvailable(&buf, 1000, &strErr));
    CHECK(buf == QByteArrayLiteral("B"));
    // 20260913 ZJH 旧连接被服务端主动断开
    CHECK(cliA.waitForDisconnected(1000));

    srv.close();
}
```

- [ ] **Step 2：跑用例确认失败**

```powershell
.\scripts\run_tests.ps1 -SourceFilter "*TestTransport.cpp"
```

期望：编译失败，找不到 `TcpServerTransport.h`。

- [ ] **Step 3：实现**

要点：

1. 成员 `QTcpServer m_server` 与 `QTcpSocket* m_pActive = nullptr`。
2. `open`：`m_server.listen(QHostAddress::Any, m_nPort)`。**注意**：本类监听 `Any` 而不是 `LocalHost`，因为生产上 PLC 从别的网段连进来；用例连 `127.0.0.1` 同样能命中。失败写 `pErr`。
3. `boundPort()` 返回 `m_server.serverPort()`。
4. 接受新连接：在 `readAvailable` 与 `writeAll` 的入口各调一次私有的 `acceptPending()`——`while (m_server.hasPendingConnections())` 取出新连接，**若已有活动连接则先 `m_pActive->abort()` 并 `deleteLater()`，记一条 Warn 日志**「通道 X：新连接 <peer> 顶掉旧连接 <peer>」，再把新的设为活动。这是架构文档明文要求的「新连接踢旧连接并记日志」。
5. `readAvailable`：先 `acceptPending()`；无活动连接就 `m_server.waitForNewConnection(nTimeoutMs)` 再 `acceptPending()`；仍无则写 pErr「无客户端连接」返回 false。有活动连接后同 Task 1 的读法。
6. `state()`：有活动连接返回 `Connected`，监听中无连接返回 `Offline`。
7. `close()`：断开活动连接、`m_server.close()`，幂等。
8. 析构调 `close()`。

- [ ] **Step 4：加进 `src/04通信/CMakeLists.txt` 的源文件表**

- [ ] **Step 5：跑用例确认通过**

```powershell
cmake --preset vs2026
.\scripts\run_tests.ps1 -SourceFilter "*TestTransport.cpp"
```

期望：`RESULT total=3 passed=3 failed=0`。

- [ ] **Step 6：提交**

```bash
git add src/04通信/TcpServerTransport.h src/04通信/TcpServerTransport.cpp src/04通信/CMakeLists.txt src/tests/TestTransport.cpp
git commit -m "feat(comm): M4-P1 TCP 服务端传输，单活动连接新踢旧" -- src/04通信 src/tests/TestTransport.cpp
```

---

## Task 3：收发监视 `CommMonitor`

**Files:**
- Create: `src/04通信/CommMonitor.h`、`src/04通信/CommMonitor.cpp`、`src/tests/TestCommMonitor.cpp`
- Modify: `src/04通信/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `quartz::comm::CommExchangeLog{ nTsUs, strChannel, bTx, data, nElapsedUs, bOk, strErr }`、`CommMonitor(int nCapacity = 200)`、`void record(const CommExchangeLog&)`、`QVector<CommExchangeLog> snapshot() const`、`quint64 totalCount() const`、`quint64 errorCount() const`

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P1 Task3：收发流水。两条判据——环满之后丢最旧而不是丢最新
// （现场排障看的永远是最近发生了什么），以及计数器统计的是**全部**记录而不只是环里还留着的那些
#include <doctest/doctest.h>
#include "CommMonitor.h"
#include <QThread>
#include <QVector>

using namespace quartz::comm;

namespace {
CommExchangeLog mk(int nSeq, bool bOk) {
    CommExchangeLog e;
    e.strChannel   = QStringLiteral("plc1");
    e.bTx          = (nSeq % 2 == 0);
    e.data         = QByteArray::number(nSeq);
    e.nElapsedUs   = nSeq;
    e.bOk          = bOk;
    if (!bOk) e.strErr = QStringLiteral("boom");
    return e;
}
}   // namespace

TEST_CASE("收发流水：环满丢最旧，快照按时间正序") {
    CommMonitor mon(4);
    for (int i = 0; i < 6; ++i) mon.record(mk(i, true));

    const QVector<CommExchangeLog> snap = mon.snapshot();
    REQUIRE(snap.size() == 4);
    // 20260913 ZJH 留下的必须是最近四条 2,3,4,5——丢最旧
    CHECK(snap[0].data == QByteArrayLiteral("2"));
    CHECK(snap[3].data == QByteArrayLiteral("5"));
    // 20260913 ZJH 计数器统计全部，不受环容量影响
    CHECK(mon.totalCount() == 6);
    CHECK(mon.errorCount() == 0);
}

TEST_CASE("收发流水：错误单独计数，时间戳单调不减") {
    CommMonitor mon(8);
    mon.record(mk(0, true));
    mon.record(mk(1, false));
    mon.record(mk(2, false));
    CHECK(mon.totalCount() == 3);
    CHECK(mon.errorCount() == 2);

    const QVector<CommExchangeLog> snap = mon.snapshot();
    REQUIRE(snap.size() == 3);
    for (int i = 1; i < snap.size(); ++i) CHECK(snap[i].nTsUs >= snap[i - 1].nTsUs);
}
```

- [ ] **Step 2：跑用例确认失败**

```powershell
.\scripts\run_tests.ps1 -SourceFilter "*TestCommMonitor.cpp"
```

- [ ] **Step 3：实现**

要点：

1. `record()` 若 `nTsUs == 0` 就用 `foundation::nowUs()` 补上。调用方一般不填。
2. 环用 `QVector` 加写下标，满了覆盖最旧。`snapshot()` 按时间正序重排后返回拷贝。
3. **必须加锁**（`QMutex`）：`record` 在通道线程调，`snapshot` 在界面线程调。
4. `totalCount` / `errorCount` 是独立累加器，不随环覆盖回退。

- [ ] **Step 4：跑用例确认通过**

期望：`RESULT total=2 passed=2 failed=0`。

- [ ] **Step 5：提交**

```bash
git add src/04通信/CommMonitor.h src/04通信/CommMonitor.cpp src/tests/TestCommMonitor.cpp src/04通信/CMakeLists.txt
git commit -m "feat(comm): M4-P1 收发流水监视，环满丢最旧" -- src/04通信 src/tests/TestCommMonitor.cpp src/tests/CMakeLists.txt
```

---

## Task 4：协议接口、通道面与主站通道

这是 P1 的重头。主站通道要立线程模型、请求编组、退避重连三件事。

**Files:**
- Create: `src/04通信/IProtocol.h`、`src/04通信/ICommChannel.h`、`src/04通信/MasterChannel.h`、`src/04通信/MasterChannel.cpp`、`src/tests/TestMasterChannel.cpp`
- Modify: `src/04通信/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1 的 `ITransport`、Task 3 的 `CommMonitor`
- Produces: `quartz::comm::IProtocol`（见下）、`quartz::comm::ICommChannel`、`MasterChannel(QString strName, std::unique_ptr<ITransport>, std::unique_ptr<IProtocol>, MasterChannelOptions)`、`bool start(QString* pErr)`、`void stop()`

- [ ] **Step 1：写 `IProtocol.h`**

```cpp
#pragma once
// 20260913 ZJH M4 通信层的协议接口（架构设计 §7.2）。两根正交的轴之二：本文件管「字节长什么样」。
// frameLength 是整个设计的支点——MC 3E 靠长度前缀分帧、PC-Link 靠行尾分帧、Modbus 靠 MBAP 长度字段，
// 分帧规则由协议回答，绝不写死在 socket 层
#include <QByteArray>
#include <QString>
#include <QVector>

namespace quartz::comm {

class IProtocol {
public:
    // 20260913 ZJH 当前正在等的是哪种应答。分帧有时要靠它——比如某些协议读写应答长度规则不同
    struct Pending {
        enum class Kind { Read, Write } kind = Kind::Read;
        int nWordCount = 0;
    };

    virtual ~IProtocol() = default;
    virtual QString name() const = 0;
    // 20260913 ZJH 缓冲里够不够一整帧。返回 -1 = 还不够，继续读；返回 >0 = 这一帧的总字节数。
    // 绝不返回 0：那会让调用方的循环空转
    virtual int  frameLength(const QByteArray& buf, const Pending& req) const = 0;
    virtual QByteArray encodeReadWords(const QString& strAddr, int nCount) const = 0;
    virtual bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const = 0;
    virtual QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const = 0;
    virtual bool decodeWriteAck(const QByteArray& frame, QString* pErr) const = 0;
    // 20260913 ZJH 一次请求最多几个字。读写上限不同的协议（Modbus 读 125 写 123）一律返回**较小**的，
    // 这个值是给调用方拆分长请求用的，取小才对两个方向都安全
    virtual int  maxWordsPerRequest() const = 0;
};

}   // namespace quartz::comm
```

- [ ] **Step 2：写 `ICommChannel.h`**

```cpp
#pragma once
#include "ITransport.h"
#include <QString>
#include <QVector>

namespace quartz::comm {

// 20260913 ZJH 通道的共同面。主站与从站两种形态共用它，算子只认通道名，不认形态。
// 三个方法都可能在**任意线程**调用（工位线程、界面线程），实现必须自己保证线程安全
class ICommChannel {
public:
    virtual ~ICommChannel() = default;
    virtual QString   name() const = 0;
    virtual LinkState state() const = 0;
    virtual bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr) = 0;
    virtual bool writeWords(int nAddr, const QVector<quint16>& words, QString* pErr) = 0;
    // 20260913 ZJH 字节通道：发送结果算子用。从站通道一律返回 false 并写「从站通道不发字节」
    virtual bool sendBytes(const QByteArray& data, QString* pErr) = 0;
};

}   // namespace quartz::comm
```

- [ ] **Step 3：写失败用例**

`src/tests/TestMasterChannel.cpp`。用例自带一个**测试替身协议**，把通道逻辑与真协议解耦——真协议要到 P2 才有。

```cpp
// 20260913 ZJH M4-P1 Task4：主站通道。用例照的是通道自己的三件事——请求编组过线程、
// 超时只断连不重发、断线后退避重连能自愈。协议用测试替身，真协议在 P2，通道不该等它。
// 替身协议的报文形状：请求 "R<addr>,<count>\n" / "W<addr>,<v1>,<v2>...\n"，应答 "<v1>,<v2>...\n" / "OK\n"，
// 行尾分帧——刻意选行尾而不是长度前缀，因为它最容易暴露「粘包时多吃了下一帧」这类错误
#include <doctest/doctest.h>
#include "MasterChannel.h"
#include "TcpClientTransport.h"
#include "IProtocol.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <atomic>

using namespace quartz::comm;

namespace {

class LineProtocol final : public IProtocol {
public:
    QString name() const override { return QStringLiteral("line"); }
    int frameLength(const QByteArray& buf, const Pending&) const override {
        const int nIdx = buf.indexOf('\n');
        return nIdx < 0 ? -1 : nIdx + 1;      // 20260913 ZJH 含换行本身
    }
    QByteArray encodeReadWords(const QString& strAddr, int nCount) const override {
        return QStringLiteral("R%1,%2\n").arg(strAddr).arg(nCount).toLatin1();
    }
    bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const override {
        const QList<QByteArray> parts = frame.trimmed().split(',');
        if (parts.size() != nCount) { if (pErr) *pErr = QStringLiteral("字数不符"); return false; }
        pOut->clear();
        for (const QByteArray& p : parts) pOut->append(static_cast<quint16>(p.toUInt()));
        return true;
    }
    QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const override {
        QString s = QStringLiteral("W%1").arg(strAddr);
        for (quint16 w : data) s += QStringLiteral(",%1").arg(w);
        return (s + QStringLiteral("\n")).toLatin1();
    }
    bool decodeWriteAck(const QByteArray& frame, QString* pErr) const override {
        if (frame.trimmed() == QByteArrayLiteral("OK")) return true;
        if (pErr) *pErr = QStringLiteral("应答不是 OK：%1").arg(QString::fromLatin1(frame.trimmed()));
        return false;
    }
    int maxWordsPerRequest() const override { return 8; }
};

// 20260913 ZJH 配套的最小服务端。三个开关分别造「不应答」「半包」「粘包」
class LineServer {
public:
    bool listen() {
        if (!m_server.listen(QHostAddress::LocalHost, 0)) return false;
        QObject::connect(&m_server, &QTcpServer::newConnection, [this] {
            m_pSock = m_server.nextPendingConnection();
            QObject::connect(m_pSock, &QTcpSocket::readyRead, [this] { onData(); });
        });
        return true;
    }
    quint16 port() const { return m_server.serverPort(); }
    void dropNow() { if (m_pSock) { m_pSock->abort(); m_pSock = nullptr; } }
    std::atomic_bool bSilent{false};
    std::atomic_bool bSplit{false};
    std::atomic_int  nRequests{0};
private:
    void onData();
    QTcpServer  m_server;
    QTcpSocket* m_pSock = nullptr;
};

void LineServer::onData() {
    m_buf += m_pSock->readAll();
    int nIdx;
    while ((nIdx = m_buf.indexOf('\n')) >= 0) {
        const QByteArray req = m_buf.left(nIdx + 1);
        m_buf.remove(0, nIdx + 1);
        ++nRequests;
        if (bSilent.load()) continue;                      // 20260913 ZJH 造超时
        QByteArray resp;
        if (req.startsWith('R')) {
            const int nCount = req.trimmed().split(',').last().toInt();
            QStringList vals;
            for (int i = 0; i < nCount; ++i) vals << QString::number(1000 + i);
            resp = (vals.join(QStringLiteral(",")) + QStringLiteral("\n")).toLatin1();
        } else {
            resp = QByteArrayLiteral("OK\n");
        }
        if (bSplit.load() && resp.size() > 1) {            // 20260913 ZJH 造半包：拆两半，中间隔一拍
            m_pSock->write(resp.left(1));
            m_pSock->flush();
            QThread::msleep(20);
            m_pSock->write(resp.mid(1));
        } else {
            m_pSock->write(resp);
        }
        m_pSock->flush();
    }
}

MasterChannelOptions opts(int nTimeoutMs = 1000) {
    MasterChannelOptions o;
    o.nRequestTimeoutMs = nTimeoutMs;
    return o;
}

}   // namespace

TEST_CASE("主站通道：读字与写字过线程往返") {
    LineServer srv;
    REQUIRE(srv.listen());
    MasterChannel ch(QStringLiteral("plc1"),
                     std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), srv.port(), 1000),
                     std::make_unique<LineProtocol>(), opts());
    QString strErr;
    REQUIRE_MESSAGE(ch.start(&strErr), strErr.toStdString());

    QVector<quint16> out;
    REQUIRE_MESSAGE(ch.readWords(100, 3, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 3);
    CHECK(out[0] == 1000);
    CHECK(out[2] == 1002);

    REQUIRE(ch.writeWords(200, {7, 8}, &strErr));
    ch.stop();
}

TEST_CASE("主站通道：半包能拼齐") {
    LineServer srv;
    REQUIRE(srv.listen());
    srv.bSplit = true;
    MasterChannel ch(QStringLiteral("plc1"),
                     std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), srv.port(), 1000),
                     std::make_unique<LineProtocol>(), opts());
    QString strErr;
    REQUIRE(ch.start(&strErr));
    QVector<quint16> out;
    REQUIRE_MESSAGE(ch.readWords(100, 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[1] == 1001);
    ch.stop();
}

TEST_CASE("主站通道：超时只断连不重发") {
    LineServer srv;
    REQUIRE(srv.listen());
    srv.bSilent = true;
    MasterChannel ch(QStringLiteral("plc1"),
                     std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), srv.port(), 1000),
                     std::make_unique<LineProtocol>(), opts(300));
    QString strErr;
    REQUIRE(ch.start(&strErr));

    QVector<quint16> out;
    CHECK_FALSE(ch.readWords(100, 2, &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    // 20260913 ZJH 关键判据：服务端只该收到**一次**请求。重发会让 PLC 侧的写重复执行
    CHECK(srv.nRequests.load() == 1);
    ch.stop();
}

TEST_CASE("主站通道：断线后自愈") {
    LineServer srv;
    REQUIRE(srv.listen());
    MasterChannel ch(QStringLiteral("plc1"),
                     std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), srv.port(), 1000),
                     std::make_unique<LineProtocol>(), opts());
    QString strErr;
    REQUIRE(ch.start(&strErr));
    QVector<quint16> out;
    REQUIRE(ch.readWords(100, 1, &out, &strErr));

    srv.dropNow();
    // 20260913 ZJH 断线后第一次请求必然失败；退避第一档是 1 s，给足 8 s 让它自己爬回来
    ch.readWords(100, 1, &out, &strErr);
    bool bRecovered = false;
    for (int i = 0; i < 40 && !bRecovered; ++i) {
        QThread::msleep(200);
        bRecovered = ch.readWords(100, 1, &out, &strErr);
    }
    CHECK(bRecovered);
    ch.stop();
}
```

- [ ] **Step 4：跑用例确认失败**

```powershell
.\scripts\run_tests.ps1 -SourceFilter "*TestMasterChannel.cpp"
```

- [ ] **Step 5：写 `MasterChannel.h`**

```cpp
#pragma once
#include "ICommChannel.h"
#include "IProtocol.h"
#include "ITransport.h"
#include "CommMonitor.h"
#include "WorkerHost.h"
#include <QMutex>
#include <QSemaphore>
#include <memory>

namespace quartz::comm {

struct MasterChannelOptions {
    // 20260913 ZJH 上限 2000：必须小于 WorkerHost::stop 的 3000 缺省，否则一次卡住的请求
    // 会把停机拖成强制终止（那会记 Fatal）。构造时钳制，不信任调用方
    int     nRequestTimeoutMs = 1000;
    int     nConnectTimeoutMs = 1000;
    QString strAddrPrefix;                  // 20260913 ZJH 数值地址转协议地址时补的软元件前缀，如 "D"
    int     nMonitorCapacity  = 200;
};

// 20260913 ZJH 主站通道：Quartz 主动连 PLC，请求应答走一次网络往返。
// 线程模型：独占一条 WorkerHost 线程，socket 只活在那条线程上。工位线程调 readWords 时，
// 把请求经 WorkerHost::invoke 投过去再在信号量上等——用 invoke 而不是定时器轮询，是为了没有轮询延迟。
// **不得**在通道线程里跑死循环：WorkerHost 靠向 worker 队列投递 onStopping 与 quit 来收尾，
// 占住事件循环会让 stop() 超时走 terminate
class MasterChannel final : public ICommChannel {
public:
    MasterChannel(QString strName, std::unique_ptr<ITransport> pTransport,
                  std::unique_ptr<IProtocol> pProtocol, MasterChannelOptions opts);
    ~MasterChannel() override;
    bool start(QString* pErr);
    void stop();
    QString   name() const override;
    LinkState state() const override;
    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr) override;
    bool writeWords(int nAddr, const QVector<quint16>& words, QString* pErr) override;
    bool sendBytes(const QByteArray& data, QString* pErr) override;
    const CommMonitor& monitor() const;
private:
    class Worker;                                  // 20260913 ZJH 活在通道线程里的那一半
    struct Exchange;
    bool submit(const std::shared_ptr<Exchange>& pEx, QString* pErr);
    QString                                m_strName;
    MasterChannelOptions                   m_opts;
    std::unique_ptr<foundation::WorkerHost> m_pHost;
    Worker*                                m_pWorker = nullptr;   // 20260913 ZJH 归 WorkerHost 所有，本类只观察
    mutable CommMonitor                    m_monitor;
};

}   // namespace quartz::comm
```

- [ ] **Step 6：实现 `MasterChannel.cpp`**

逐条照做：

1. **`Exchange`**：

```cpp
struct MasterChannel::Exchange {
    enum class Kind { ReadWords, WriteWords, SendBytes } kind = Kind::ReadWords;
    int               nAddr = 0;
    int               nCount = 0;
    QVector<quint16>  in;
    QByteArray        bytes;
    // 出参
    QVector<quint16>  out;
    bool              bOk = false;
    QString           strErr;
    QSemaphore        done{0};
    std::atomic_bool  bAbandoned{false};   // 20260913 ZJH 调用方超时放弃后置真
};
```

2. **`submit`**：建 `shared_ptr<Exchange>`，`m_pHost->invoke([pWorker, pEx]{ pWorker->service(pEx); })`。`invoke` 返回 false（通道没起或正在停）就写 pErr「通道 X 未运行」返回 false。然后 `pEx->done.tryAcquire(1, m_opts.nRequestTimeoutMs)`。**超时分支**：`pEx->bAbandoned = true`，写 pErr「请求超时」，返回 false。`shared_ptr` 让通道线程回来时对象仍活着，只是发现已弃置就丢弃结果、不 release 信号量。

3. **`Worker::service(pEx)`**（跑在通道线程）：
   - 若 `pEx->bAbandoned` 直接返回。
   - 链路没开就先 `tryReconnect()`；仍没开则填错「链路未连接（重连中，已重试 N 次）」，走 4 收尾。
   - 编码：`ReadWords` 用 `encodeReadWords(addrOf(nAddr), nCount)`；`addrOf` 是 `m_opts.strAddrPrefix + QString::number(nAddr)`。
   - `writeAll` 失败 → 记错、`onLinkBroken()`。
   - 读循环：清空本次累积缓冲 `m_rxBuf`（**每次请求前清**，上一次的残留只可能是垃圾），循环 `readAvailable(&m_rxBuf, 剩余超时)` 直到 `frameLength(m_rxBuf, pending) > 0` 或超时。剩余超时按 `nRequestTimeoutMs` 减去已耗时算，**不是每轮都给满超时**，否则总耗时会失控。
   - 取出 `frame = m_rxBuf.left(nLen)`，`m_rxBuf.remove(0, nLen)`。**余下的字节留着不丢**，那是粘包里下一帧的开头。
   - 解码 → 填 `pEx->out` / `pEx->bOk` / `pEx->strErr`。
   - 收尾：`m_pMonitor->record(...)` 记方向、字节、耗时、结果；若 `!pEx->bAbandoned` 才 `pEx->done.release()`。
   - **超时的处置**：`onLinkBroken()` = `close()` 传输、状态置 `Connecting`、启动退避定时器。**绝不重发**。

4. **退避重连**：`Worker::onStarted()` 里建一个 `QTimer`（属通道线程），单次触发，间隔按 1000 / 2000 / 4000 / 8000 / 10000 ms 递进并在 10000 封顶，成功后归零。定时器回调调 `tryReconnect()`。这与 `CameraSupervisor` 的既有退避节奏一致，不另发明。

5. **`sendBytes`**：`Kind::SendBytes`，只 `writeAll` 不等应答，成功即 `bOk`。

6. **`start`**：建 `Worker`，塞进 `WorkerHost`，`start()`。首次连接**允许失败**——失败只记 Warn 并进退避，`start` 仍返回 true。理由：PLC 后上电是常态，装配期连不上不该让整个方案起不来。只有「配置本身错」才让 `start` 返回 false。

7. **`stop`**：`m_pHost->stop()`，`Worker` 的 `onStopping` 里关传输、停定时器。

8. **`state()`**：转发 Worker 的原子状态量，任意线程可读。

- [ ] **Step 7：跑用例确认通过**

```powershell
cmake --preset vs2026
.\scripts\run_tests.ps1 -SourceFilter "*TestMasterChannel.cpp"
```

期望：`RESULT total=4 passed=4 failed=0`。「断线后自愈」那条最慢，约 2 秒。

- [ ] **Step 8：提交**

```bash
git add src/04通信/IProtocol.h src/04通信/ICommChannel.h src/04通信/MasterChannel.h src/04通信/MasterChannel.cpp src/tests/TestMasterChannel.cpp src/04通信/CMakeLists.txt
git commit -m "feat(comm): M4-P1 协议接口、通道面与主站通道线程模型" -- src/04通信 src/tests/TestMasterChannel.cpp src/tests/CMakeLists.txt
```

---

# P2 协议层

四种协议。每种至少 20 条编解码断言，报文逐字节对照手册。

**共同约定**（四个任务都适用，不再重复）：

- 协议对象**无状态**（Modbus 的事务号除外，见 Task 5），可被通道线程反复调用。
- `frameLength` 绝不返回 0。不够返回 -1，够了返回本帧总字节数。
- 解码失败必须写 `pErr`，且**文案要带协议给出的原始错误码**，不许只写「失败」。
- 地址是字符串。`"D100"` / `"DM100"` / `"100"` 由各协议自己解析，解析不了返回空报文。

## Task 5：Modbus TCP 协议

**Files:**
- Create: `src/04通信/协议/ModbusTcp.h`、`src/04通信/协议/ModbusTcp.cpp`、`src/tests/TestModbusTcp.cpp`
- Modify: `src/04通信/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 4 的 `IProtocol`
- Produces: `quartz::comm::ModbusTcp(quint8 nUnitId = 1, bool bForceFc16 = false)`；另导出两个静态工具供从站与用例复用：`static QByteArray buildMbap(quint16 nTransId, quint8 nUnitId, const QByteArray& pdu)`、`static bool parseMbap(const QByteArray& frame, quint16* pTransId, quint8* pUnitId, QByteArray* pPdu, QString* pErr)`

### 报文布局（本任务的规格，用例逐字节照它）

MBAP 头 7 字节，全部**大端**：事务号 2、协议号 2（恒 `0000`）、长度 2、单元号 1。
**长度字段计的是「单元号 + PDU」的字节数**，即 `1 + pdu.size()`。

| # | 场景 | 报文（十六进制，空格只为可读） |
|---|---|---|
| 1 | FC03 读地址 100（`0x0064`）2 个字，事务号 1，单元 1 | `0001 0000 0006 01 03 0064 0002` |
| 2 | 上条的应答，值 `0x1234` `0x5678` | `0001 0000 0007 01 03 04 1234 5678` |
| 3 | FC06 写地址 100 值 `0x00FF` | `0001 0000 0006 01 06 0064 00FF` |
| 4 | FC06 应答 = 请求原样回显 | `0001 0000 0006 01 06 0064 00FF` |
| 5 | FC16 写地址 100 两个字 `0x1234` `0x5678` | `0001 0000 000B 01 10 0064 0002 04 1234 5678` |
| 6 | FC16 应答 | `0001 0000 0006 01 10 0064 0002` |
| 7 | FC03 异常应答，异常码 2（非法数据地址） | `0001 0000 0003 01 83 02` |

长度字段自检：第 1 条 PDU 是 `03 0064 0002` 共 5 字节，加单元号 1 得 6 = `0x0006`。第 5 条 PDU 是 `10 0064 0002 04 1234 5678` 共 10 字节，加 1 得 11 = `0x000B`。第 7 条 PDU 是 `83 02` 共 2 字节，加 1 得 3。

其余规则：

- `frameLength`：`buf.size() < 6` 返回 -1；否则读 `buf[4..5]` 大端为 `nLen`，返回 `6 + nLen`。**注意是 6 不是 7**：长度字段自己不计入，它之前有 6 个字节。
- 异常判定：PDU 首字节最高位置 1（`fc & 0x80`），次字节是异常码。文案表：1 非法功能码、2 非法数据地址、3 非法数据值、4 从站设备故障，其余「未知异常码 N」。
- 写单个字用 FC06，多个字用 FC16；`bForceFc16` 为真时一律 FC16。
- `maxWordsPerRequest()` 返回 123（读 125 与写 123 取小）。
- 事务号：`mutable quint16 m_nTransId`，每次编码自增并回绕。**这是本协议唯一的状态**，接口签名保持 `const` 不变。解码时**不校验**事务号是否匹配：通道是严格串行的一问一答，校验只会在半包恢复后制造假失败。

- [ ] **Step 1：写失败用例**

`src/tests/TestModbusTcp.cpp`。十六进制串一律用 `QByteArray::fromHex`，它会忽略空格，可以留空格提高可读性。

```cpp
// 20260913 ZJH M4-P2 Task5：Modbus TCP。用例分三组——① 上表七条报文逐字节（编码方向）；
// ② 分帧：不足、刚好、粘包、半包；③ 解码：正常、异常码、字节数不符
#include <doctest/doctest.h>
#include "协议/ModbusTcp.h"

using namespace quartz::comm;
namespace { QByteArray hx(const char* sz) { return QByteArray::fromHex(sz); } }

TEST_CASE("Modbus TCP：FC03 读请求逐字节") {
    ModbusTcp p(1);
    CHECK(p.encodeReadWords(QStringLiteral("100"), 2) == hx("0001 0000 0006 01 03 0064 0002"));
}

TEST_CASE("Modbus TCP：FC06 与 FC16 按字数分流") {
    ModbusTcp p(1);
    CHECK(p.encodeWriteWords(QStringLiteral("100"), {0x00FF}) == hx("0001 0000 0006 01 06 0064 00FF"));
    ModbusTcp q(1);
    CHECK(q.encodeWriteWords(QStringLiteral("100"), {0x1234, 0x5678}) == hx("0001 0000 000B 01 10 0064 0002 04 1234 5678"));
}

TEST_CASE("Modbus TCP：forceFc16 让单字也走 FC16") {
    ModbusTcp p(1, /*bForceFc16=*/true);
    const QByteArray f = p.encodeWriteWords(QStringLiteral("100"), {0x00FF});
    REQUIRE(f.size() >= 8);
    CHECK(static_cast<quint8>(f[7]) == 0x10);
}

TEST_CASE("Modbus TCP：事务号逐次自增") {
    ModbusTcp p(1);
    const QByteArray a = p.encodeReadWords(QStringLiteral("1"), 1);
    const QByteArray b = p.encodeReadWords(QStringLiteral("1"), 1);
    REQUIRE(a.size() >= 2);
    REQUIRE(b.size() >= 2);
    const quint16 nA = (static_cast<quint8>(a[0]) << 8) | static_cast<quint8>(a[1]);
    const quint16 nB = (static_cast<quint8>(b[0]) << 8) | static_cast<quint8>(b[1]);
    CHECK(nB == static_cast<quint16>(nA + 1));
}

TEST_CASE("Modbus TCP：分帧") {
    ModbusTcp p(1);
    const IProtocol::Pending pend{IProtocol::Pending::Kind::Read, 2};
    CHECK(p.frameLength(hx("0001 0000"), pend) == -1);                   // 不足 6 字节
    const QByteArray resp = hx("0001 0000 0007 01 03 04 1234 5678");
    CHECK(p.frameLength(resp, pend) == resp.size());                     // 刚好一帧
    CHECK(p.frameLength(resp + resp, pend) == resp.size());              // 粘包只切出第一帧
    CHECK(p.frameLength(resp.left(resp.size() - 1), pend) == -1);        // 半包
}

TEST_CASE("Modbus TCP：读应答解码") {
    ModbusTcp p(1);
    QVector<quint16> out; QString strErr;
    REQUIRE_MESSAGE(p.decodeReadWords(hx("0001 0000 0007 01 03 04 1234 5678"), 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 0x1234);
    CHECK(out[1] == 0x5678);
}

TEST_CASE("Modbus TCP：异常应答的文案带原始异常码") {
    ModbusTcp p(1);
    QVector<quint16> out; QString strErr;
    CHECK_FALSE(p.decodeReadWords(hx("0001 0000 0003 01 83 02"), 2, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("2")));
    CHECK(strErr.contains(QStringLiteral("非法数据地址")));
}

TEST_CASE("Modbus TCP：字节数与请求字数不符要拒绝") {
    ModbusTcp p(1);
    QVector<quint16> out; QString strErr;
    // 20260913 ZJH 应答只带 1 个字，却是按 2 个字问的：必须报错，不许悄悄返回 1 个
    CHECK_FALSE(p.decodeReadWords(hx("0001 0000 0005 01 03 02 1234"), 2, &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

TEST_CASE("Modbus TCP：写应答与上限") {
    ModbusTcp p(1);
    QString strErr;
    CHECK(p.decodeWriteAck(hx("0001 0000 0006 01 10 0064 0002"), &strErr));
    CHECK_FALSE(p.decodeWriteAck(hx("0001 0000 0003 01 90 02"), &strErr));   // 0x90 = 0x10|0x80
    CHECK(p.maxWordsPerRequest() == 123);
}
```

- [ ] **Step 2：跑用例确认失败**

```powershell
.\scripts\run_tests.ps1 -SourceFilter "*TestModbusTcp.cpp"
```

- [ ] **Step 3：实现，逐字节照上表**

- [ ] **Step 4：跑用例确认通过**，期望 9 条 `TEST_CASE` 全过。

- [ ] **Step 5：提交**

```bash
git add src/04通信/协议/ModbusTcp.h src/04通信/协议/ModbusTcp.cpp src/tests/TestModbusTcp.cpp src/04通信/CMakeLists.txt
git commit -m "feat(comm): M4-P2 Modbus TCP 协议，FC03/06/16 与异常应答" -- src/04通信 src/tests/TestModbusTcp.cpp src/tests/CMakeLists.txt
```

---

## Task 6：三菱 MC 3E 协议（二进制）

**Files:**
- Create: `src/04通信/协议/MitsubishiMc3e.h`、`src/04通信/协议/MitsubishiMc3e.cpp`、`src/tests/TestMitsubishiMc3e.cpp`
- Modify: `src/04通信/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `quartz::comm::MitsubishiMc3e(quint8 nNetwork = 0, quint8 nPcNo = 0xFF, quint16 nMonitorTimer = 0x0010)`

### 报文布局

请求头 9 字节：副头 `50 00`、网络号 1、PC 号 1、请求目标模块 IO 号 2、请求目标模块站号 1、请求数据长 2。
**副头之后的多字节字段一律小端。** 请求目标模块 IO 号缺省 `0x03FF`，小端上线即 `FF 03`。

请求数据长 = 它之后所有字节数 = 监视定时器 2 + 指令 2 + 子指令 2 + 首软元件 3 + 软元件代码 1 + 点数 2 = 12（读）。

读 `D100` 2 点，监视定时器 `0x0010`：

```
50 00 | 00 | FF | FF 03 | 00 | 0C 00 | 10 00 | 01 04 | 00 00 | 64 00 00 | A8 | 02 00
副头   网络  PC   IO      站   数据长  定时器  指令    子指令  首软元件   代码 点数
```

共 21 字节。成批读字指令 `0x0401` 小端上线即 `01 04`；成批写字 `0x1401` 即 `01 14`。首软元件 100 = `0x000064`，三字节小端即 `64 00 00`。

应答头 9 字节：副头 `D0 00`、网络 1、PC 1、IO 2、站 1、应答数据长 2。应答数据长 = 结束代码 2 + 数据。

上条的应答，值 `0x1234` `0x5678`：

```
D0 00 | 00 | FF | FF 03 | 00 | 06 00 | 00 00 | 34 12 | 78 56
副头   网络  PC   IO      站   数据长  结束码  值1     值2
```

共 15 字节。数据长 6 = 结束码 2 + 数据 4。

软元件代码表（只做常用五个）：`D` = `0xA8`、`W` = `0xB4`、`R` = `0xAF`、`M` = `0x90`、`ZR` = `0xB0`。

其余规则：

- `frameLength`：`buf.size() < 9` 返回 -1；否则读 `buf[7..8]` **小端**为 `nLen`，返回 `9 + nLen`。
- 结束代码非零即错误，文案形如「MC 3E 结束代码 0xC059」。线上是小端，文案要还原成人读的顺序。
- `maxWordsPerRequest()` 返回 960。
- 地址解析：`"D100"` 切成字母前缀与数字。纯数字按 `D` 处理。前缀不在表里返回空报文。

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P2 Task6：三菱 MC 3E 二进制。这个协议最容易错的两处，用例专门照：
// ① 副头之后一律**小端**（最容易照 Modbus 的习惯写成大端）；
// ② 请求数据长算的是「它自己之后」的字节数，不含头 9 字节
#include <doctest/doctest.h>
#include "协议/MitsubishiMc3e.h"

using namespace quartz::comm;
namespace { QByteArray hx(const char* sz) { return QByteArray::fromHex(sz); } }

TEST_CASE("MC 3E：读 D100 两点的请求逐字节") {
    MitsubishiMc3e p;
    CHECK(p.encodeReadWords(QStringLiteral("D100"), 2) == hx("5000 00 FF FF03 00 0C00 1000 0104 0000 640000 A8 0200"));
}

TEST_CASE("MC 3E：请求数据长是它之后的字节数") {
    MitsubishiMc3e p;
    const QByteArray f = p.encodeReadWords(QStringLiteral("D100"), 2);
    REQUIRE(f.size() == 21);
    const int nLen = static_cast<quint8>(f[7]) | (static_cast<quint8>(f[8]) << 8);
    CHECK(nLen == 12);
    CHECK(f.size() == 9 + nLen);
}

TEST_CASE("MC 3E：软元件代码表") {
    MitsubishiMc3e p;
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("D1"),  1).at(18)) == 0xA8);
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("W1"),  1).at(18)) == 0xB4);
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("R1"),  1).at(18)) == 0xAF);
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("M1"),  1).at(18)) == 0x90);
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("ZR1"), 1).at(18)) == 0xB0);
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("1"),   1).at(18)) == 0xA8);   // 纯数字按 D
    CHECK(p.encodeReadWords(QStringLiteral("QQ1"), 1).isEmpty());                             // 不认识就空，绝不猜
}

TEST_CASE("MC 3E：写字指令是 0x1401，数据小端") {
    MitsubishiMc3e p;
    const QByteArray f = p.encodeWriteWords(QStringLiteral("D100"), {0x1234});
    REQUIRE(f.size() > 14);
    CHECK(static_cast<quint8>(f[13]) == 0x01);
    CHECK(static_cast<quint8>(f[14]) == 0x14);
    CHECK(static_cast<quint8>(f[f.size() - 2]) == 0x34);
    CHECK(static_cast<quint8>(f[f.size() - 1]) == 0x12);
}

TEST_CASE("MC 3E：分帧靠长度前缀") {
    MitsubishiMc3e p;
    const IProtocol::Pending pend{IProtocol::Pending::Kind::Read, 2};
    const QByteArray resp = hx("D000 00 FF FF03 00 0600 0000 3412 7856");
    CHECK(p.frameLength(resp.left(8), pend) == -1);
    CHECK(p.frameLength(resp, pend) == resp.size());
    CHECK(p.frameLength(resp + resp, pend) == resp.size());
}

TEST_CASE("MC 3E：读应答解码，值是小端") {
    MitsubishiMc3e p;
    QVector<quint16> out; QString strErr;
    REQUIRE(p.decodeReadWords(hx("D000 00 FF FF03 00 0600 0000 3412 7856"), 2, &out, &strErr));
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 0x1234);
    CHECK(out[1] == 0x5678);
}

TEST_CASE("MC 3E：结束代码非零，文案带原值") {
    MitsubishiMc3e p;
    QVector<quint16> out; QString strErr;
    CHECK_FALSE(p.decodeReadWords(hx("D000 00 FF FF03 00 0200 59C0"), 2, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("C059")));     // 线上小端 59 C0，文案还原成 0xC059
    QString strErr2;
    CHECK(p.decodeWriteAck(hx("D000 00 FF FF03 00 0200 0000"), &strErr2));
    CHECK_FALSE(p.decodeWriteAck(hx("D000 00 FF FF03 00 0200 3140"), &strErr2));
    CHECK(strErr2.contains(QStringLiteral("4031")));
}

TEST_CASE("MC 3E：上限") {
    MitsubishiMc3e p;
    CHECK(p.maxWordsPerRequest() == 960);
}
```

- [ ] **Step 2：跑用例确认失败** → **Step 3：实现** → **Step 4：确认通过**

- [ ] **Step 5：提交**

```bash
git add src/04通信/协议/MitsubishiMc3e.h src/04通信/协议/MitsubishiMc3e.cpp src/tests/TestMitsubishiMc3e.cpp src/04通信/CMakeLists.txt
git commit -m "feat(comm): M4-P2 三菱 MC 3E 二进制协议，长度前缀分帧" -- src/04通信 src/tests/TestMitsubishiMc3e.cpp src/tests/CMakeLists.txt
```

---

## Task 7：基恩士 PC-Link 协议（ASCII）

**Files:**
- Create: `src/04通信/协议/KeyencePcLink.h`、`src/04通信/协议/KeyencePcLink.cpp`、`src/tests/TestKeyencePcLink.cpp`
- Modify: `src/04通信/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `quartz::comm::KeyencePcLink()`

### 报文布局

行尾 `\r` 分帧。应答数值一律**十进制定宽五位、前补零**，不是十六进制。这是本协议最容易写错的地方。

| 操作 | 请求 | 正常应答 |
|---|---|---|
| 读单点 | `RD DM100\r` | `00123\r` |
| 成批读 2 点 | `RDS DM100 2\r` | `00123 00456\r` |
| 写单点 | `WR DM100 123\r` | `OK\r` |
| 成批写 2 点 | `WRS DM100 2 1 2\r` | `OK\r` |

- 请求按字数分流：1 个字用 `RD` / `WR`，多个字用 `RDS` / `WRS`。
- 错误应答形如 `E0\r`（软元件号错）、`E1\r`（指令错）、`E4\r`（写保护）。文案要带原始 `E` 码。
- 地址无前缀时补 `DM`。
- `maxWordsPerRequest()` 返回 64。这是本实现自定的保守上限，不是协议硬限：KV 各机型的成批点数上限按机型分表，取一个各型都容得下的值。

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P2 Task7：基恩士 PC-Link。核心判据是「应答数值是十进制定宽五位」——
// 当成十六进制解会读到完全不同的数，而只做往返自洽的用例照不出来，所以逐字符钉住报文字面量
#include <doctest/doctest.h>
#include "协议/KeyencePcLink.h"

using namespace quartz::comm;

TEST_CASE("PC-Link：读请求按字数分流 RD 与 RDS") {
    KeyencePcLink p;
    CHECK(p.encodeReadWords(QStringLiteral("DM100"), 1) == QByteArrayLiteral("RD DM100\r"));
    CHECK(p.encodeReadWords(QStringLiteral("DM100"), 2) == QByteArrayLiteral("RDS DM100 2\r"));
    CHECK(p.encodeReadWords(QStringLiteral("100"), 1) == QByteArrayLiteral("RD DM100\r"));   // 无前缀补 DM
}

TEST_CASE("PC-Link：写请求按字数分流 WR 与 WRS") {
    KeyencePcLink p;
    CHECK(p.encodeWriteWords(QStringLiteral("DM100"), {123}) == QByteArrayLiteral("WR DM100 123\r"));
    CHECK(p.encodeWriteWords(QStringLiteral("DM100"), {1, 2}) == QByteArrayLiteral("WRS DM100 2 1 2\r"));
}

TEST_CASE("PC-Link：应答数值是十进制不是十六进制") {
    KeyencePcLink p;
    QVector<quint16> out; QString strErr;
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("00123\r"), 1, &out, &strErr));
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 123);            // 20260913 ZJH 十进制 123，不是 0x123 = 291
    out.clear();
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("00123 00456\r"), 2, &out, &strErr));
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 123);
    CHECK(out[1] == 456);
}

TEST_CASE("PC-Link：满量程与零值") {
    KeyencePcLink p;
    QVector<quint16> out; QString strErr;
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("65535\r"), 1, &out, &strErr));
    CHECK(out[0] == 65535);
    out.clear();
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("00000\r"), 1, &out, &strErr));
    CHECK(out[0] == 0);
    CHECK(p.encodeWriteWords(QStringLiteral("DM1"), {0}) == QByteArrayLiteral("WR DM1 0\r"));
}

TEST_CASE("PC-Link：分帧靠行尾") {
    KeyencePcLink p;
    const IProtocol::Pending pend{IProtocol::Pending::Kind::Read, 1};
    CHECK(p.frameLength(QByteArrayLiteral("0012"), pend) == -1);
    CHECK(p.frameLength(QByteArrayLiteral("00123\r"), pend) == 6);
    CHECK(p.frameLength(QByteArrayLiteral("00123\r00456\r"), pend) == 6);   // 粘包只切第一帧
}

TEST_CASE("PC-Link：写应答与错误码") {
    KeyencePcLink p;
    QString strErr;
    CHECK(p.decodeWriteAck(QByteArrayLiteral("OK\r"), &strErr));
    CHECK_FALSE(p.decodeWriteAck(QByteArrayLiteral("E1\r"), &strErr));
    CHECK(strErr.contains(QStringLiteral("E1")));
    QVector<quint16> out;
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("E0\r"), 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("E0")));
}

TEST_CASE("PC-Link：应答点数与请求不符要拒绝") {
    KeyencePcLink p;
    QVector<quint16> out; QString strErr;
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("00123\r"), 2, &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(p.maxWordsPerRequest() == 64);
}
```

- [ ] **Step 2：跑用例确认失败** → **Step 3：实现** → **Step 4：确认通过**

- [ ] **Step 5：提交**

```bash
git add src/04通信/协议/KeyencePcLink.h src/04通信/协议/KeyencePcLink.cpp src/tests/TestKeyencePcLink.cpp src/04通信/CMakeLists.txt
git commit -m "feat(comm): M4-P2 基恩士 PC-Link ASCII 协议，行尾分帧" -- src/04通信 src/tests/TestKeyencePcLink.cpp src/tests/CMakeLists.txt
```

---

## Task 8：自定义 ASCII 模板协议

**Files:**
- Create: `src/04通信/协议/AsciiTemplate.h`、`src/04通信/协议/AsciiTemplate.cpp`、`src/tests/TestAsciiTemplate.cpp`
- Modify: `src/04通信/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces:

```cpp
struct AsciiTemplateOptions {
    QByteArray strStart;                                   // 起始符，可空
    QByteArray strEnd = QByteArrayLiteral("\r");           // 结束符，分帧靠它
    QByteArray strSep = QByteArrayLiteral(",");            // 字段分隔符
    enum class Checksum { None, Bcc, Crc16 } checksum = Checksum::None;
};

class AsciiTemplate final : public IProtocol {
public:
    explicit AsciiTemplate(AsciiTemplateOptions opts);
    QByteArray wrap(const QByteArray& payload) const;      // 20260913 ZJH IProtocol 之外多出的公开方法
    // ... IProtocol 的六个方法
};

// 20260913 ZJH 两个校验算法做成自由函数：从站、发送结果算子与用例都要用
quint8  bccOf(const QByteArray& data);          // 逐字节异或
quint16 crc16ModbusOf(const QByteArray& data);  // 多项式 0xA001 右移，初值 0xFFFF
```

本协议**不支持字读写**：`encodeReadWords` / `encodeWriteWords` 返回空，两个 decode 返回 false 并写「本协议不支持字读写，请用发送结果节点」。这是有意的，模板描述的是报文形状，不是寄存器语义。它的价值在 `frameLength`、`wrap` 与两个校验函数。

### 校验算法

- **BCC**：起始符**之后**到结束符**之前**的全部字节逐字节异或，结果以两位大写十六进制 ASCII 附在结束符前。
- **CRC16-Modbus**：初值 `0xFFFF`，多项式 `0xA001`，逐字节异或进低位后右移八次。结果以四位大写十六进制 ASCII 附在结束符前，**高位在前**。

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P2 Task8：自定义 ASCII 模板。两个校验算法用公认测试向量钉住——
// 自洽的往返用例照不出「实现和别人不一样」，而校验一旦和对方算得不同就完全不通
#include <doctest/doctest.h>
#include "协议/AsciiTemplate.h"

using namespace quartz::comm;

TEST_CASE("CRC16-Modbus 对公认测试向量") {
    // 20260913 ZJH "123456789" 的 CRC-16/MODBUS 是 0x4B37，这是 CRC 目录里的标准检查值
    CHECK(crc16ModbusOf(QByteArrayLiteral("123456789")) == 0x4B37);
    CHECK(crc16ModbusOf(QByteArray()) == 0xFFFF);            // 空输入返回初值
}

TEST_CASE("BCC 是逐字节异或") {
    CHECK(bccOf(QByteArrayLiteral("\x01\x02")) == 0x03);
    CHECK(bccOf(QByteArrayLiteral("ABC")) == (0x41 ^ 0x42 ^ 0x43));
    CHECK(bccOf(QByteArray()) == 0x00);
}

TEST_CASE("ASCII 模板：分帧靠结束符") {
    AsciiTemplateOptions o;
    o.strEnd = QByteArrayLiteral("\r\n");
    AsciiTemplate p(o);
    const IProtocol::Pending pend{};
    CHECK(p.frameLength(QByteArrayLiteral("AB\r"), pend) == -1);
    CHECK(p.frameLength(QByteArrayLiteral("AB\r\n"), pend) == 4);
    CHECK(p.frameLength(QByteArrayLiteral("AB\r\nCD\r\n"), pend) == 4);
}

TEST_CASE("ASCII 模板：打包加起止符与 BCC") {
    AsciiTemplateOptions o;
    o.strStart = QByteArrayLiteral("\x02");
    o.strEnd   = QByteArrayLiteral("\x03");
    o.checksum = AsciiTemplateOptions::Checksum::Bcc;
    AsciiTemplate p(o);
    // 20260913 ZJH 载荷 "AB" 的 BCC = 0x41^0x42 = 0x03，两位大写十六进制即 "03"
    CHECK(p.wrap(QByteArrayLiteral("AB")) == QByteArrayLiteral("\x02" "AB" "03" "\x03"));
}

TEST_CASE("ASCII 模板：打包加 CRC16，高位在前") {
    AsciiTemplateOptions o;
    o.strEnd   = QByteArrayLiteral("\r");
    o.checksum = AsciiTemplateOptions::Checksum::Crc16;
    AsciiTemplate p(o);
    const quint16 nCrc = crc16ModbusOf(QByteArrayLiteral("OK"));
    const QByteArray expect = QByteArrayLiteral("OK")
        + QStringLiteral("%1").arg(nCrc, 4, 16, QLatin1Char('0')).toUpper().toLatin1()
        + QByteArrayLiteral("\r");
    CHECK(p.wrap(QByteArrayLiteral("OK")) == expect);
}

TEST_CASE("ASCII 模板：无校验时 wrap 只加起止符") {
    AsciiTemplateOptions o;
    o.strEnd = QByteArrayLiteral("\r\n");
    AsciiTemplate p(o);
    CHECK(p.wrap(QByteArrayLiteral("1,2,3")) == QByteArrayLiteral("1,2,3\r\n"));
}

TEST_CASE("ASCII 模板：明确拒绝字读写") {
    AsciiTemplate p({});
    QVector<quint16> out; QString strErr;
    CHECK(p.encodeReadWords(QStringLiteral("D1"), 1).isEmpty());
    CHECK(p.encodeWriteWords(QStringLiteral("D1"), {1}).isEmpty());
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("x"), 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("不支持字读写")));
}
```

- [ ] **Step 2：跑用例确认失败** → **Step 3：实现** → **Step 4：确认通过**

- [ ] **Step 5：提交**

```bash
git add src/04通信/协议/AsciiTemplate.h src/04通信/协议/AsciiTemplate.cpp src/tests/TestAsciiTemplate.cpp src/04通信/CMakeLists.txt
git commit -m "feat(comm): M4-P2 自定义 ASCII 模板协议与 BCC/CRC16 校验" -- src/04通信 src/tests/TestAsciiTemplate.cpp src/tests/CMakeLists.txt
```

---

## Task 9：假 PLC 夹具与端到端回环

**Files:**
- Create: `src/tests/FakePlc.h`、`src/tests/FakePlc.cpp`、`src/tests/TestFakePlcLoop.cpp`
- Modify: `src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 5/6/7 的三个协议、Task 4 的 `MasterChannel`
- Produces:

```cpp
namespace quartz::test {
// 20260913 ZJH 假 PLC：本机 TCP 服务端，按三种协议应答，并能主动注入故障。
// 它自己维护一小片寄存器，读写都落到那片上，所以「写进去再读回来」是真往返而不是回声。
// 内部起自己的 QThread 跑事件循环，socket 活在那条线程；对外方法全部加锁，可从用例线程调
class FakePlc {
public:
    enum class Dialect { ModbusTcp, Mc3e, PcLink };
    explicit FakePlc(Dialect dialect, int nRegisters = 1024);
    ~FakePlc();
    bool    listen(QString* pErr);          // 端口由 OS 挑
    quint16 port() const;
    void    stop();
    void dropNow();                         // 主动断开当前连接
    void setSilent(bool b);                 // 收到请求不应答
    void setSplitFrames(bool b);            // 应答拆两半发，中间隔 20 ms
    void setCoalesceFrames(bool b);         // 攒两帧一次发出
    void setExceptionCode(int n);           // 非 0 时一律回异常应答
    int              requestCount() const;
    QVector<quint16> peek(int nAddr, int nCount) const;
    void             poke(int nAddr, const QVector<quint16>& words);
};
}   // namespace quartz::test
```

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P2 Task9：假 PLC 端到端。这是 P2 的收口——前四个任务各自证明了「报文长得对」，
// 这里证明「三种协议接上真通道能一来一回」，外加四种故障注入与十万条回环
#include <doctest/doctest.h>
#include "FakePlc.h"
#include "MasterChannel.h"
#include "TcpClientTransport.h"
#include "协议/ModbusTcp.h"
#include "协议/MitsubishiMc3e.h"
#include "协议/KeyencePcLink.h"

using namespace quartz::comm;
using quartz::test::FakePlc;

namespace {
std::unique_ptr<MasterChannel> connectTo(FakePlc& plc, FakePlc::Dialect d, int nTimeoutMs = 1000) {
    std::unique_ptr<IProtocol> pProto;
    MasterChannelOptions o;
    o.nRequestTimeoutMs = nTimeoutMs;
    switch (d) {
        case FakePlc::Dialect::ModbusTcp: pProto = std::make_unique<ModbusTcp>(1); break;
        case FakePlc::Dialect::Mc3e:      pProto = std::make_unique<MitsubishiMc3e>(); o.strAddrPrefix = QStringLiteral("D");  break;
        case FakePlc::Dialect::PcLink:    pProto = std::make_unique<KeyencePcLink>();  o.strAddrPrefix = QStringLiteral("DM"); break;
    }
    return std::make_unique<MasterChannel>(
        QStringLiteral("plc"),
        std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000),
        std::move(pProto), o);
}
}   // namespace

TEST_CASE("假 PLC：三种协议各自写进去再读回来") {
    for (FakePlc::Dialect d : {FakePlc::Dialect::ModbusTcp, FakePlc::Dialect::Mc3e, FakePlc::Dialect::PcLink}) {
        FakePlc plc(d);
        QString strErr;
        REQUIRE(plc.listen(&strErr));
        auto pCh = connectTo(plc, d);
        REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());

        REQUIRE_MESSAGE(pCh->writeWords(100, {111, 222}, &strErr), strErr.toStdString());
        QVector<quint16> out;
        REQUIRE_MESSAGE(pCh->readWords(100, 2, &out, &strErr), strErr.toStdString());
        REQUIRE(out.size() == 2);
        CHECK(out[0] == 111);
        CHECK(out[1] == 222);
        // 20260913 ZJH 从假 PLC 那一侧看，值也确实落进了寄存器
        const QVector<quint16> inner = plc.peek(100, 2);
        REQUIRE(inner.size() == 2);
        CHECK(inner[0] == 111);
        pCh->stop();
    }
}

TEST_CASE("假 PLC：半包、粘包、静默、异常码四种注入") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = connectTo(plc, FakePlc::Dialect::ModbusTcp, 400);
    REQUIRE(pCh->start(&strErr));
    plc.poke(50, {7, 8});
    QVector<quint16> out;

    SUBCASE("半包") {
        plc.setSplitFrames(true);
        REQUIRE_MESSAGE(pCh->readWords(50, 2, &out, &strErr), strErr.toStdString());
        CHECK(out[0] == 7);
    }
    SUBCASE("粘包") {
        plc.setCoalesceFrames(true);
        REQUIRE(pCh->readWords(50, 2, &out, &strErr));
        CHECK(out[1] == 8);
        out.clear();
        // 20260913 ZJH 第二次读必须仍然对：上一帧的余量不能污染这一次
        REQUIRE(pCh->readWords(50, 2, &out, &strErr));
        CHECK(out[0] == 7);
    }
    SUBCASE("静默") {
        plc.setSilent(true);
        CHECK_FALSE(pCh->readWords(50, 2, &out, &strErr));
        CHECK(strErr.contains(QStringLiteral("超时")));
    }
    SUBCASE("异常码") {
        plc.setExceptionCode(2);
        CHECK_FALSE(pCh->readWords(50, 2, &out, &strErr));
        CHECK(strErr.contains(QStringLiteral("非法数据地址")));
    }
    pCh->stop();
}

TEST_CASE("假 PLC：十万条协议报文回环零丢零错" * doctest::timeout(180)) {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = connectTo(plc, FakePlc::Dialect::ModbusTcp);
    REQUIRE(pCh->start(&strErr));

    constexpr int kRounds = 100000;
    int nBad = 0;
    QVector<quint16> out;
    for (int i = 0; i < kRounds; ++i) {
        const quint16 v = static_cast<quint16>(i & 0xFFFF);
        if (!pCh->writeWords(10, {v}, &strErr)) { ++nBad; break; }
        out.clear();
        if (!pCh->readWords(10, 1, &out, &strErr)) { ++nBad; break; }
        if (out.size() != 1 || out[0] != v) { ++nBad; break; }
    }
    CHECK(nBad == 0);
    CHECK(plc.requestCount() == kRounds * 2);
    pCh->stop();
}
```

十万条那条若在本机跑超过 180 秒，**不许把判据改小**。先查是不是每轮都在重连、或每轮都吃满了某个超时，那是真缺陷。

- [ ] **Step 2：跑用例确认失败** → **Step 3：实现 `FakePlc`** → **Step 4：确认通过**

- [ ] **Step 5：跑一次全量，确认没有踩到别人**

```powershell
.\scripts\run_tests.ps1
```

- [ ] **Step 6：提交**

```bash
git add src/tests/FakePlc.h src/tests/FakePlc.cpp src/tests/TestFakePlcLoop.cpp
git commit -m "feat(comm): M4-P2 假 PLC 夹具，三协议应答与四种故障注入" -- src/tests/FakePlc.h src/tests/FakePlc.cpp src/tests/TestFakePlcLoop.cpp src/tests/CMakeLists.txt
```

---

# P3 Modbus 从站与寄存器映像

从站是本切片的低延迟路径：算子写结果只是加锁拷一段内存，不进网络、不换线程。

## Task 10：寄存器映像 `RegisterImage`

**Files:**
- Create: `src/04通信/RegisterImage.h`、`src/04通信/RegisterImage.cpp`、`src/tests/TestRegisterImage.cpp`
- Modify: `src/04通信/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces:

```cpp
namespace quartz::comm {
// 20260913 ZJH 从站的保持寄存器映像。v1 只做保持寄存器一种区。
// 两条线程会碰它：算子线程写（经 SlaveChannel::writeWords，在**调用者线程**直接执行），
// 通道线程读（应答 PLC 的 FC03）。用读写锁：读多写少，写是短临界区的 memcpy 语义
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
}
```

越界一律拒绝并给出「地址 X 数量 N 超出映像大小 M」，**绝不夹紧后照写**。夹紧会让 PLC 读到一半新一半旧的数，比直接报错危险得多。

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P3 Task10：寄存器映像。两条核心判据——越界拒绝而不是夹紧，
// 以及一次 write 的 N 个字对读方是原子的（PLC 要么看到全旧要么看到全新，绝不看到半新半旧）
#include <doctest/doctest.h>
#include "RegisterImage.h"
#include <QThread>
#include <atomic>

using namespace quartz::comm;

TEST_CASE("寄存器映像：写进去读回来") {
    RegisterImage img(64);
    CHECK(img.size() == 64);
    QString strErr;
    REQUIRE(img.write(10, {1, 2, 3}, &strErr));
    QVector<quint16> out;
    REQUIRE(img.read(10, 3, &out, &strErr));
    REQUIRE(out.size() == 3);
    CHECK(out[0] == 1);
    CHECK(out[2] == 3);
    // 20260913 ZJH 未写过的区域是零
    out.clear();
    REQUIRE(img.read(0, 2, &out, &strErr));
    CHECK(out[0] == 0);
}

TEST_CASE("寄存器映像：越界拒绝，不夹紧") {
    RegisterImage img(16);
    QString strErr;
    QVector<quint16> out;
    CHECK_FALSE(img.read(14, 4, &out, &strErr));      // 14+4 > 16
    CHECK(strErr.contains(QStringLiteral("16")));     // 文案带映像大小
    CHECK(out.isEmpty());                             // 20260913 ZJH 失败时不许留半份数据
    CHECK_FALSE(img.write(15, {1, 2}, &strErr));
    CHECK_FALSE(img.read(-1, 1, &out, &strErr));
    CHECK_FALSE(img.read(0, 0, &out, &strErr));       // 数量必须为正
    // 20260913 ZJH 被拒绝的写不许留下任何痕迹
    QVector<quint16> chk;
    REQUIRE(img.read(15, 1, &chk, &strErr));
    CHECK(chk[0] == 0);
}

TEST_CASE("寄存器映像：并发读写不撕裂" * doctest::timeout(30)) {
    RegisterImage img(8);
    std::atomic_bool bStop{false};
    std::atomic_int  nTorn{0};

    // 20260913 ZJH 写线程反复把两个字写成同一个值；读线程反复读这两个字。
    // 只要 write 的整段在一把写锁内完成，读到的两个字就必然相等。不等即撕裂
    QThread* pWriter = QThread::create([&] {
        QString strErr;
        for (quint16 k = 1; !bStop.load(); ++k) img.write(2, {k, k}, &strErr);
    });
    QThread* pReader = QThread::create([&] {
        QString strErr;
        QVector<quint16> out;
        while (!bStop.load()) {
            out.clear();
            if (img.read(2, 2, &out, &strErr) && out.size() == 2 && out[0] != out[1]) ++nTorn;
        }
    });
    pWriter->start();
    pReader->start();
    QThread::msleep(500);
    bStop = true;
    pWriter->wait();
    pReader->wait();
    delete pWriter;
    delete pReader;
    CHECK(nTorn.load() == 0);
}
```

- [ ] **Step 2：跑用例确认失败**

```powershell
.\scripts\run_tests.ps1 -SourceFilter "*TestRegisterImage.cpp"
```

- [ ] **Step 3：实现** → **Step 4：确认通过**

- [ ] **Step 5：提交**

```bash
git add src/04通信/RegisterImage.h src/04通信/RegisterImage.cpp src/tests/TestRegisterImage.cpp src/04通信/CMakeLists.txt
git commit -m "feat(comm): M4-P3 从站寄存器映像，越界拒绝与并发不撕裂" -- src/04通信 src/tests/TestRegisterImage.cpp src/tests/CMakeLists.txt
```

---

## Task 11：从站通道 `SlaveChannel`

**Files:**
- Create: `src/04通信/SlaveChannel.h`、`src/04通信/SlaveChannel.cpp`、`src/tests/TestSlaveChannel.cpp`
- Modify: `src/04通信/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 10 的 `RegisterImage`、Task 5 的 `ModbusTcp::buildMbap` / `parseMbap`、Task 4 的 `ICommChannel`
- Produces: `quartz::comm::SlaveChannel(QString strName, SlaveChannelOptions opts)`；`bool start(QString* pErr)`、`void stop()`、`quint16 boundPort() const`

```cpp
struct SlaveChannelOptions {
    quint16 nPort = 502;
    quint8  nUnitId = 1;
    int     nRegisterSize = 512;
    int     nMonitorCapacity = 200;
};
```

### 两条互不干扰的路径

- **算子侧**：`readWords` / `writeWords` 在**调用者线程**直接读写 `RegisterImage`，不换线程、不进网络。这是低延迟路径。
- **网络侧**：`QTcpServer::newConnection` 与 socket 的 `readyRead` 在通道线程由事件循环驱动，解出请求后从同一份映像取数应答。**不阻塞**，纯事件驱动。

`sendBytes` 一律返回 false 并写「从站通道不发字节」。

`state()`：有客户端连着返回 `Connected`，监听中无连接返回 `Offline`。

从站要应答的三个功能码与主站编码的是同一批报文，直接复用 `ModbusTcp` 的 MBAP 工具函数，**不要另写一份 MBAP 解析**。

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P3 Task11：从站通道。用例用一条**主站通道当客户端**去连它——
// 两边都是自己写的，能互通才说明主从两侧对同一份报文规格的理解一致；
// 若各写各的解析器，两边一起错也照样"通过"
#include <doctest/doctest.h>
#include "SlaveChannel.h"
#include "MasterChannel.h"
#include "TcpClientTransport.h"
#include "协议/ModbusTcp.h"
#include <QElapsedTimer>

using namespace quartz::comm;

namespace {
std::unique_ptr<MasterChannel> masterTo(quint16 nPort) {
    MasterChannelOptions o;
    o.nRequestTimeoutMs = 1000;
    return std::make_unique<MasterChannel>(
        QStringLiteral("m"),
        std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), nPort, 1000),
        std::make_unique<ModbusTcp>(1), o);
}
}   // namespace

TEST_CASE("从站通道：算子写映像，PLC 侧读得到") {
    SlaveChannelOptions o;
    o.nPort = 0;                     // 20260913 ZJH 让 OS 挑端口
    o.nRegisterSize = 128;
    SlaveChannel slave(QStringLiteral("s"), o);
    QString strErr;
    REQUIRE_MESSAGE(slave.start(&strErr), strErr.toStdString());
    CHECK(slave.state() == LinkState::Offline);        // 监听着但没人连

    // 20260913 ZJH 算子侧：直接写映像
    REQUIRE(slave.writeWords(20, {0x1234, 0x5678}, &strErr));

    auto pM = masterTo(slave.boundPort());
    REQUIRE(pM->start(&strErr));
    QVector<quint16> out;
    REQUIRE_MESSAGE(pM->readWords(20, 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 0x1234);
    CHECK(out[1] == 0x5678);
    CHECK(slave.state() == LinkState::Connected);
    pM->stop();
    slave.stop();
}

TEST_CASE("从站通道：PLC 侧写进来，算子读得到（FC06 与 FC16 都要）") {
    SlaveChannelOptions o;
    o.nPort = 0;
    SlaveChannel slave(QStringLiteral("s"), o);
    QString strErr;
    REQUIRE(slave.start(&strErr));
    auto pM = masterTo(slave.boundPort());
    REQUIRE(pM->start(&strErr));

    REQUIRE(pM->writeWords(5, {99}, &strErr));            // 单字走 FC06
    QVector<quint16> out;
    REQUIRE(slave.readWords(5, 1, &out, &strErr));
    CHECK(out[0] == 99);

    REQUIRE(pM->writeWords(30, {7, 8, 9}, &strErr));      // 多字走 FC16
    out.clear();
    REQUIRE(slave.readWords(30, 3, &out, &strErr));
    REQUIRE(out.size() == 3);
    CHECK(out[2] == 9);

    pM->stop();
    slave.stop();
}

TEST_CASE("从站通道：越界请求回异常码 2") {
    SlaveChannelOptions o;
    o.nPort = 0;
    o.nRegisterSize = 16;
    SlaveChannel slave(QStringLiteral("s"), o);
    QString strErr;
    REQUIRE(slave.start(&strErr));
    auto pM = masterTo(slave.boundPort());
    REQUIRE(pM->start(&strErr));

    QVector<quint16> out;
    CHECK_FALSE(pM->readWords(14, 4, &out, &strErr));     // 14+4 > 16
    CHECK(strErr.contains(QStringLiteral("非法数据地址")));
    // 20260913 ZJH 关键：报了异常之后连接必须还活着，下一条正常请求要能通
    out.clear();
    CHECK(pM->readWords(0, 2, &out, &strErr));

    pM->stop();
    slave.stop();
}

TEST_CASE("从站通道：算子写不进网络，耗时应当极短") {
    SlaveChannelOptions o;
    o.nPort = 0;
    SlaveChannel slave(QStringLiteral("s"), o);
    QString strErr;
    REQUIRE(slave.start(&strErr));

    // 20260913 ZJH 一千次写只碰内存与一把锁。门槛给 50 ms 是留足余量的粗判据，
    // 它要照的是「没有偷偷走网络或换线程」这件事——真走网络的话一千次至少几百毫秒
    QElapsedTimer t;
    t.start();
    for (int i = 0; i < 1000; ++i) REQUIRE(slave.writeWords(0, {static_cast<quint16>(i)}, &strErr));
    CHECK(t.elapsed() < 50);
    slave.stop();
}

TEST_CASE("从站通道：不发字节") {
    SlaveChannelOptions o;
    o.nPort = 0;
    SlaveChannel slave(QStringLiteral("s"), o);
    QString strErr;
    REQUIRE(slave.start(&strErr));
    CHECK_FALSE(slave.sendBytes(QByteArrayLiteral("x"), &strErr));
    CHECK(strErr.contains(QStringLiteral("从站通道不发字节")));
    slave.stop();
}
```

- [ ] **Step 2：跑用例确认失败** → **Step 3：实现** → **Step 4：确认通过**

- [ ] **Step 5：提交**

```bash
git add src/04通信/SlaveChannel.h src/04通信/SlaveChannel.cpp src/tests/TestSlaveChannel.cpp src/04通信/CMakeLists.txt
git commit -m "feat(comm): M4-P3 Modbus 从站通道，算子写映像不进网络" -- src/04通信 src/tests/TestSlaveChannel.cpp src/tests/CMakeLists.txt
```

---

# P4 通道池、ABI 扩展与装配注入

## Task 12：方案 `comm` 段解析 `CommConfig`

**Files:**
- Create: `src/04通信/CommConfig.h`、`src/04通信/CommConfig.cpp`、`src/tests/TestCommConfig.cpp`
- Modify: `src/04通信/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces:

```cpp
namespace quartz::comm {
struct ChannelConfig {
    QString                 strName;
    bool                    bSlave = false;         // kind: "master" | "slave"
    QString                 strTransport;           // "tcpClient" | "tcpServer"
    QString                 strHost;
    quint16                 nPort = 0;
    int                     nConnectTimeoutMs = 1000;
    QString                 strProtocol;            // "modbusTcp" | "mc3e" | "pcLink" | "ascii"
    int                     nRequestTimeoutMs = 1000;
    QString                 strAddrPrefix;
    quint8                  nUnitId = 1;
    bool                    bForceFc16 = false;
    int                     nRegisterSize = 512;
    AsciiTemplateOptions    ascii;
    QJsonObject             extra;                  // 20260913 ZJH 未知键原样保留，与方案其余部分的前向兼容规则一致
};

struct CommConfig {
    QVector<ChannelConfig> channels;
    // 20260913 ZJH 解析失败必须给出**具体**原因，含通道名与出错的键
    static bool fromJson(const QJsonObject& o, CommConfig* pOut, QString* pErr);
    QJsonObject toJson() const;
};
}
```

### 方案段形状

```json
"comm": {
  "channels": [
    { "name": "plc1", "kind": "master",
      "transport": { "type": "tcpClient", "host": "127.0.0.1", "port": 502, "connectTimeoutMs": 1000 },
      "protocol":  { "type": "modbusTcp", "unitId": 1, "forceFc16": false },
      "requestTimeoutMs": 1000, "addrPrefix": "" },
    { "name": "plc2", "kind": "slave",
      "transport": { "type": "tcpServer", "port": 5020 },
      "protocol":  { "type": "modbusTcp", "unitId": 1 },
      "registerSize": 512 }
  ]
}
```

校验规则，每条都要有用例：名字非空且不重名；`kind` 只认两个值；从站的传输必须是 `tcpServer`；主站的 `tcpClient` 必须有 `host`；端口 1 到 65535（从站允许 0，表示让 OS 挑，用例要用）；协议名必须在表里；`requestTimeoutMs` 钳到 1 到 2000；`registerSize` 钳到 1 到 65536。

`fromJson(空对象)` 返回 true 且通道表为空。**这是必须成立的**：绝大多数方案没有 `comm` 段，它们不能因此装配失败。

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P4 Task12：方案 comm 段解析。最要紧的一条是「空段合法」——
// default.json 与 grid_demo.json 都没有 comm 段，它们的无头闸门一个字节都不能受影响
#include <doctest/doctest.h>
#include "CommConfig.h"
#include <QJsonDocument>

using namespace quartz::comm;

namespace {
QJsonObject obj(const char* szJson) {
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray(szJson), &err);
    REQUIRE(err.error == QJsonParseError::NoError);
    return doc.object();
}
}   // namespace

TEST_CASE("comm 段：空段合法且通道表为空") {
    CommConfig cfg; QString strErr;
    REQUIRE(CommConfig::fromJson(QJsonObject(), &cfg, &strErr));
    CHECK(cfg.channels.isEmpty());
    REQUIRE(CommConfig::fromJson(obj(R"({"channels":[]})"), &cfg, &strErr));
    CHECK(cfg.channels.isEmpty());
}

TEST_CASE("comm 段：主站与从站各解析一条") {
    CommConfig cfg; QString strErr;
    REQUIRE_MESSAGE(CommConfig::fromJson(obj(R"({"channels":[
        {"name":"plc1","kind":"master",
         "transport":{"type":"tcpClient","host":"127.0.0.1","port":502},
         "protocol":{"type":"modbusTcp","unitId":3},
         "requestTimeoutMs":800,"addrPrefix":"D"},
        {"name":"plc2","kind":"slave",
         "transport":{"type":"tcpServer","port":5020},
         "protocol":{"type":"modbusTcp"},"registerSize":256}
    ]})"), &cfg, &strErr), strErr.toStdString());
    REQUIRE(cfg.channels.size() == 2);
    CHECK(cfg.channels[0].strName == QStringLiteral("plc1"));
    CHECK_FALSE(cfg.channels[0].bSlave);
    CHECK(cfg.channels[0].nUnitId == 3);
    CHECK(cfg.channels[0].nRequestTimeoutMs == 800);
    CHECK(cfg.channels[0].strAddrPrefix == QStringLiteral("D"));
    CHECK(cfg.channels[1].bSlave);
    CHECK(cfg.channels[1].nPort == 5020);
    CHECK(cfg.channels[1].nRegisterSize == 256);
}

TEST_CASE("comm 段：坏配置逐条拒绝，文案要带通道名") {
    CommConfig cfg; QString strErr;
    auto bad = [&](const char* szJson) {
        strErr.clear();
        const bool bOk = CommConfig::fromJson(obj(szJson), &cfg, &strErr);
        CHECK_FALSE(bOk);
        CHECK_FALSE(strErr.isEmpty());
    };
    bad(R"({"channels":[{"kind":"master"}]})");                                            // 缺 name
    bad(R"({"channels":[{"name":"a","kind":"???"}]})");                                    // kind 不认识
    bad(R"({"channels":[{"name":"a","kind":"master"},{"name":"a","kind":"master"}]})");    // 重名
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"tcpClient","port":502}}]})");        // 主站缺 host
    bad(R"({"channels":[{"name":"a","kind":"slave","transport":{"type":"tcpClient","host":"h","port":1}}]})"); // 从站不许 tcpClient
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"tcpClient","host":"h","port":99999},"protocol":{"type":"modbusTcp"}}]})"); // 端口越界
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"tcpClient","host":"h","port":1},"protocol":{"type":"nope"}}]})");          // 协议不认识
    CHECK(strErr.contains(QStringLiteral("a")));                                            // 文案带通道名
}

TEST_CASE("comm 段：超时与映像大小被钳制") {
    CommConfig cfg; QString strErr;
    REQUIRE(CommConfig::fromJson(obj(R"({"channels":[
        {"name":"a","kind":"master","transport":{"type":"tcpClient","host":"h","port":1},
         "protocol":{"type":"modbusTcp"},"requestTimeoutMs":999999}
    ]})"), &cfg, &strErr));
    // 20260913 ZJH 上限 2000：必须小于 WorkerHost::stop 的 3000 缺省
    CHECK(cfg.channels[0].nRequestTimeoutMs == 2000);
}

TEST_CASE("comm 段：未知键原样保留，往返不丢") {
    CommConfig cfg; QString strErr;
    REQUIRE(CommConfig::fromJson(obj(R"({"channels":[
        {"name":"a","kind":"master","transport":{"type":"tcpClient","host":"h","port":1},
         "protocol":{"type":"modbusTcp"},"futureKey":42}
    ]})"), &cfg, &strErr));
    CHECK(cfg.channels[0].extra.value(QStringLiteral("futureKey")).toInt() == 42);
    CommConfig back; QString e2;
    REQUIRE(CommConfig::fromJson(cfg.toJson(), &back, &e2));
    CHECK(back.channels[0].extra.value(QStringLiteral("futureKey")).toInt() == 42);
}
```

- [ ] **Step 2：跑用例确认失败** → **Step 3：实现** → **Step 4：确认通过**

- [ ] **Step 5：提交**

```bash
git add src/04通信/CommConfig.h src/04通信/CommConfig.cpp src/tests/TestCommConfig.cpp src/04通信/CMakeLists.txt
git commit -m "feat(comm): M4-P4 方案 comm 段解析，空段合法与坏配置具名报错" -- src/04通信 src/tests/TestCommConfig.cpp src/tests/CMakeLists.txt
```

---

## Task 13：通道池 `CommPool` 与 `ICommAccess` 扩展

**Files:**
- Create: `src/04通信/CommPool.h`、`src/04通信/CommPool.cpp`、`src/tests/TestCommPool.cpp`
- Modify: `src/01视觉内核/abi/ICommAccess.h`、`src/04通信/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 11 的 `SlaveChannel`、Task 4 的 `MasterChannel`、Task 12 的 `CommConfig`
- Produces:

```cpp
namespace quartz::comm {
// 20260913 ZJH 通道池：挂在 Solution 上，不是全局单例（架构设计 §7.2 明文）。
// 实现 abi::ICommAccess，注入 RunContext::pComm；算子按通道名寻址，看不见通道是主站还是从站
class CommPool final : public abi::ICommAccess {
public:
    CommPool();
    ~CommPool() override;
    // 20260913 ZJH 按配置建全部通道。**建不出来才返回 false**（配置本身错）；
    // 建出来但连不上 PLC 不算失败——PLC 后上电是常态，不该让整个方案起不来
    bool build(const CommConfig& cfg, QString* pErr);
    bool startAll(QString* pErr);
    void stopAll();
    ICommChannel*       channel(const QString& strName);
    QStringList         channelNames() const;
    // abi::ICommAccess
    bool readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) override;
    bool writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) override;
    bool sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) override;
};
}
```

### `ICommAccess` 的改动

在 `src/01视觉内核/abi/ICommAccess.h` 的 `writeWords` **之后**追加一个纯虚函数，其余一字不动：

```cpp
    // 20260913 ZJH M4-T3：字节通道（发送结果算子用）。按 ABI 规则**追加在末尾**，kAbiVersion 保持 2——
    // 算子是本接口的**调用方**不是实现方，尾部追加不改变既有两个方法的 vtable 偏移。
    // 同款先例见 ICalibView.h:22（标定线）。架构线若判定要升版，改一个常量即可
    virtual bool sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) = 0;
```

改完**立刻**跑一次全量用例。若 `TestAbi` 或任何插件加载用例红了，停下报告，不要自行升版本号——那是架构线的裁定权。

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P4 Task13：通道池。三条判据——按名寻址、未知通道给出具名错误、
// 池析构时通道全部停干净（否则 socket 与线程会漏，长跑必炸）
#include <doctest/doctest.h>
#include "CommPool.h"
#include "CommConfig.h"
#include <QJsonDocument>

using namespace quartz::comm;

namespace {
CommConfig slaveOnlyCfg(int nRegisterSize = 64) {
    CommConfig cfg;
    ChannelConfig c;
    c.strName        = QStringLiteral("s1");
    c.bSlave         = true;
    c.strTransport   = QStringLiteral("tcpServer");
    c.nPort          = 0;                       // 20260913 ZJH OS 挑端口，用例不撞占用
    c.strProtocol    = QStringLiteral("modbusTcp");
    c.nRegisterSize  = nRegisterSize;
    cfg.channels.append(c);
    return cfg;
}
}   // namespace

TEST_CASE("通道池：按名寻址，读写落到从站映像") {
    CommPool pool;
    QString strErr;
    REQUIRE_MESSAGE(pool.build(slaveOnlyCfg(), &strErr), strErr.toStdString());
    REQUIRE(pool.startAll(&strErr));
    CHECK(pool.channelNames() == QStringList{QStringLiteral("s1")});
    REQUIRE(pool.channel(QStringLiteral("s1")) != nullptr);

    REQUIRE(pool.writeWords(QStringLiteral("s1"), 4, {42}, &strErr));
    QVector<quint16> out;
    REQUIRE(pool.readWords(QStringLiteral("s1"), 4, 1, &out, &strErr));
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 42);
    pool.stopAll();
}

TEST_CASE("通道池：未知通道名给出具名错误") {
    CommPool pool;
    QString strErr;
    REQUIRE(pool.build(slaveOnlyCfg(), &strErr));
    REQUIRE(pool.startAll(&strErr));
    QVector<quint16> out;
    CHECK_FALSE(pool.readWords(QStringLiteral("nope"), 0, 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("nope")));
    CHECK_FALSE(pool.writeWords(QStringLiteral("nope"), 0, {1}, &strErr));
    CHECK_FALSE(pool.sendBytes(QStringLiteral("nope"), QByteArrayLiteral("x"), &strErr));
    CHECK(pool.channel(QStringLiteral("nope")) == nullptr);
    pool.stopAll();
}

TEST_CASE("通道池：空配置合法，池为空") {
    CommPool pool;
    QString strErr;
    REQUIRE(pool.build(CommConfig(), &strErr));
    REQUIRE(pool.startAll(&strErr));
    CHECK(pool.channelNames().isEmpty());
    QVector<quint16> out;
    CHECK_FALSE(pool.readWords(QStringLiteral("any"), 0, 1, &out, &strErr));
    pool.stopAll();
}

TEST_CASE("通道池：反复建停不泄漏" * doctest::timeout(60)) {
    // 20260913 ZJH 二十轮建停。漏 socket 或漏线程的话，Debug 版 Qt 会在这里抱怨或直接卡住
    for (int i = 0; i < 20; ++i) {
        CommPool pool;
        QString strErr;
        REQUIRE(pool.build(slaveOnlyCfg(), &strErr));
        REQUIRE(pool.startAll(&strErr));
        REQUIRE(pool.writeWords(QStringLiteral("s1"), 0, {static_cast<quint16>(i)}, &strErr));
        pool.stopAll();
    }
    CHECK(true);
}

TEST_CASE("通道池：不 stopAll 直接析构也要干净") {
    // 20260913 ZJH 异常路径下没人调 stopAll，析构必须自己收尾
    CommPool pool;
    QString strErr;
    REQUIRE(pool.build(slaveOnlyCfg(), &strErr));
    REQUIRE(pool.startAll(&strErr));
    CHECK(true);
}
```

- [ ] **Step 2：跑用例确认失败** → **Step 3：改 `ICommAccess.h`** → **Step 4：实现 `CommPool`**

- [ ] **Step 5：跑全量，确认 ABI 追加没伤到任何算子**

```powershell
.\scripts\run_tests.ps1
```

期望：条数只增不减。若 `TestAbi` 红了，**停下报告**。

- [ ] **Step 6：提交**

```bash
git add src/04通信/CommPool.h src/04通信/CommPool.cpp src/01视觉内核/abi/ICommAccess.h src/tests/TestCommPool.cpp src/04通信/CMakeLists.txt
git commit -m "feat(comm,abi): M4-P4 通道池实现 ICommAccess，接口尾部追加 sendBytes" -- src/04通信 src/01视觉内核/abi/ICommAccess.h src/tests/TestCommPool.cpp src/tests/CMakeLists.txt
```

---

## Task 14：装配层注入

**这个任务动的是架构线地盘。** 开工前把 `StationRunner::setCommAccess` 与 `SolutionAssembler` 的改动签名发给架构线会话，等回应再落。若无法联络，仍按下述签名实现，并在提交信息里注明「签名待架构线追认」。

**Files:**
- Modify: `src/01视觉内核/StationRunner.h`、`src/01视觉内核/StationRunner.cpp`、`src/10应用/SolutionAssembler.h`、`src/10应用/SolutionAssembler.cpp`、`src/01视觉内核/CMakeLists.txt`（不需要，通信库只被应用层用）
- Create: `src/tests/TestCommInjection.cpp`
- Modify: `src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 13 的 `CommPool`
- Produces: `void StationRunner::setCommAccess(abi::ICommAccess* pComm)`（任意时刻可换，锁内拷贝，与既有 `setPublisher` 同款）；`comm::CommPool& SolutionAssembler::commPool()`

### 改动清单

1. `StationRunner.h`：在 `setTriggerFn` 之后加 `void setCommAccess(abi::ICommAccess* pComm);`，私有成员加 `abi::ICommAccess* m_pComm = nullptr;`。
2. `StationRunner.cpp`：仿照第 112 行 `setTriggerFn` 的写法加实现（`if (m_bPoisoned.load()) return;` 加 `QMutexLocker`）。在第 185 行 `abi::RunContext rc;` 之后填 `rc.pComm = <锁内取到的 m_pComm>;`。
3. `SolutionAssembler.h`：成员加 `comm::CommPool m_commPool;`，公开 `comm::CommPool& commPool();`。
4. `SolutionAssembler.cpp`：
   - `build()` 里，在建工位之前解析 `solution.comm` 并 `m_commPool.build(cfg, pErr)`。**失败就整个 build 失败**并给原因（配置错该拦在装配期）。
   - 每个本地工位建好后调 `pRunner->setCommAccess(&m_commPool)`。
   - `startAll()` 里**先** `m_commPool.startAll()` 再起工位：工位一开跑就可能调通信。
   - `stopAll()` 里**先停工位再** `m_commPool.stopAll()`：反过来会让还在跑的工位拿到已停的通道。这个顺序与既有的「先停 supervisor 再停相机」是同一类约束。
   - `resetContainers()` 里加 `m_commPool.stopAll()`，保证 build 中途失败时通道不残留。

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P4 Task14：装配注入。三条判据——没有 comm 段的方案照旧能跑（这条最要紧，
// default.json 与 grid_demo.json 都属这类）、有 comm 段时算子拿得到 pComm、坏配置装配期就拦下
#include <doctest/doctest.h>
#include "SolutionAssembler.h"
#include "Solution.h"
#include <QJsonDocument>

using namespace quartz::vision;
using namespace quartz::app;

namespace {
QJsonObject commSectionSlave() {
    const char* szJson = R"({"channels":[
        {"name":"s1","kind":"slave","transport":{"type":"tcpServer","port":0},
         "protocol":{"type":"modbusTcp"},"registerSize":64}]})";
    return QJsonDocument::fromJson(QByteArray(szJson)).object();
}
}   // namespace

TEST_CASE("装配注入：没有 comm 段的方案照旧装配成功") {
    Solution sol = Solution::makeDefault();
    CHECK(sol.comm.isEmpty());
    SolutionAssembler asm1;
    QString strErr;
    REQUIRE_MESSAGE(asm1.build(sol, &strErr), strErr.toStdString());
    CHECK(asm1.commPool().channelNames().isEmpty());
}

TEST_CASE("装配注入：有 comm 段时通道建起来了") {
    Solution sol = Solution::makeDefault();
    sol.comm = commSectionSlave();
    SolutionAssembler asm1;
    QString strErr;
    REQUIRE_MESSAGE(asm1.build(sol, &strErr), strErr.toStdString());
    CHECK(asm1.commPool().channelNames() == QStringList{QStringLiteral("s1")});
}

TEST_CASE("装配注入：坏 comm 段装配期就失败") {
    Solution sol = Solution::makeDefault();
    sol.comm = QJsonDocument::fromJson(QByteArray(R"({"channels":[{"kind":"master"}]})")).object();
    SolutionAssembler asm1;
    QString strErr;
    CHECK_FALSE(asm1.build(sol, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}
```

- [ ] **Step 2：跑用例确认失败** → **Step 3：按改动清单逐条实现** → **Step 4：确认通过**

- [ ] **Step 5：跑闸门，确认没伤到既有链路**

```powershell
.\scripts\run_tests.ps1
.\build\Debug\quartz.exe --headless --recipe recipes\default.json --frames 20 --fps 20
```

期望：用例条数只增不减；无头输出 `pass=20 result=ok`。

- [ ] **Step 6：提交**

```bash
git add src/01视觉内核/StationRunner.h src/01视觉内核/StationRunner.cpp src/10应用/SolutionAssembler.h src/10应用/SolutionAssembler.cpp src/tests/TestCommInjection.cpp
git commit -m "feat(kernel,app): M4-P4 通道池注入 RunContext::pComm，装配期建停通道" -- src/01视觉内核/StationRunner.h src/01视觉内核/StationRunner.cpp src/10应用/SolutionAssembler.h src/10应用/SolutionAssembler.cpp src/tests/TestCommInjection.cpp src/tests/CMakeLists.txt
```

---

# P5 三个算子

三个算子都用既有骨架：`XxxParams.h/.cpp` 加 `XxxTool.h/.cpp` 加 `Plugin.cpp`，`CMakeLists.txt` 只有一行 `quartz_add_tool_plugin`。`Plugin.cpp` 逐字照 `src/06检测工具/06判定/Plugin.cpp`，只换类名与头文件名。

**三个算子都不得链接 `Qt6::Network`**，也看不见 `quartz_comm`。它们只经 `ctx.pRun->pComm` 访问通信。

**统一的失败前置检查**（三个算子各写一份，不共享，因为算子间不许互相 include）：

```cpp
// 20260913 ZJH 通信不可用是运行期常态（方案没配 comm 段、通道名写错），不是编程错误。
// 一律转成 Failed 加 strError，绝不断言、绝不抛
if (!ctx.pRun->pComm) {
    ctx.strError = QStringLiteral("本方案未配置通信（comm 段为空），无法使用通信节点");
    return abi::ToolStatus::Failed;
}
```

## Task 15：PLC 读算子

**Files:**
- Create: `src/06检测工具/07PLC读/CMakeLists.txt`、`PlcReadParams.h`、`PlcReadParams.cpp`、`PlcReadTool.h`、`PlcReadTool.cpp`、`Plugin.cpp`
- Create: `src/tests/TestPlcTools.cpp`
- Modify: `src/06检测工具/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `quartz::tools::PlcReadTool`，`staticTypeName()` 返回 `"PlcRead"`

### 参数

| 键 | 类型 | 缺省 | 说明 |
|---|---|---|---|
| `channel` | String | 空 | 通道名 |
| `address` | Int | 0 | 起始地址，0 到 65535 |
| `count` | Int | 1 | 读多少个**值**，1 到 64 |
| `format` | Enum | `u16` | `u16` / `s16` / `u32` / `s32` / `f32` |
| `wordOrder` | Enum | `highFirst` | `highFirst` / `lowFirst`，仅 32 位格式有意义 |
| `scale` | Double | 1.0 | 读到的整数**除以**它得到工程值；0 视为 1 |

### 输出字段

`values`（标量表，`double`）。

### 位宽与字序

`u16` / `s16` 一个值占一个字；`u32` / `s32` / `f32` 一个值占两个字。`highFirst` 表示高位字在低地址。`f32` 按 IEEE 754 位模式重解释，**不是**整数转浮点。

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P5 Task15/16：PLC 读写算子。用 CommPool 接一条从站通道当被测对象——
// 从站的映像是同步可查的，比接主站少一层网络时序，判据更硬。
// 最要紧的两条：32 位字序（highFirst/lowFirst 弄反在真机上是天文数字级的错值）、
// f32 是位模式重解释而不是整数转浮点
#include <doctest/doctest.h>
#include "PlcReadTool.h"
#include "PlcWriteTool.h"
#include "CommPool.h"
#include "CommConfig.h"
#include "RunContext.h"
#include "ResultTable.h"
#include <QJsonObject>

using namespace quartz::comm;
using namespace quartz::tools;
namespace abi = quartz::abi;

namespace {
CommConfig slaveCfg() {
    CommConfig cfg;
    ChannelConfig c;
    c.strName       = QStringLiteral("s1");
    c.bSlave        = true;
    c.strTransport  = QStringLiteral("tcpServer");
    c.nPort         = 0;
    c.strProtocol   = QStringLiteral("modbusTcp");
    c.nRegisterSize = 256;
    cfg.channels.append(c);
    return cfg;
}

// 20260913 ZJH 造一个只有通信与结果表的最小上下文。帧为空是合法的——通信节点不看图
struct Harness {
    CommPool         pool;
    abi::ResultTable table;
    std::atomic_bool bStop{false};
    abi::RunContext  rc;
    Harness() {
        QString strErr;
        REQUIRE(pool.build(slaveCfg(), &strErr));
        REQUIRE(pool.startAll(&strErr));
        rc.pTable = &table;
        rc.pStop  = &bStop;
        rc.pComm  = &pool;
        rc.strStation = QStringLiteral("工位1");
    }
    ~Harness() { pool.stopAll(); }
};

void setParams(abi::ITool& tool, const QVariantMap& kv) {
    abi::ParamSet ps;
    for (auto it = kv.begin(); it != kv.end(); ++it) ps.set(it.key(), it.value());
    QString strErr;
    REQUIRE_MESSAGE(tool.applyParams(ps, &strErr), strErr.toStdString());
}
}   // namespace

TEST_CASE("PLC 读：u16 直读，按 scale 折算") {
    Harness h;
    QString strErr;
    REQUIRE(h.pool.writeWords(QStringLiteral("s1"), 10, {1234}, &strErr));

    PlcReadTool tool;
    setParams(tool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                     {QStringLiteral("address"), 10},
                     {QStringLiteral("count"),   1},
                     {QStringLiteral("format"),  QStringLiteral("u16")},
                     {QStringLiteral("scale"),   100.0}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("读1");
    REQUIRE(tool.run(ctx) == abi::ToolStatus::Ok);
    const QVariantList vals = h.table.scalar(QStringLiteral("读1.values"));
    REQUIRE(vals.size() == 1);
    CHECK(vals[0].toDouble() == doctest::Approx(12.34));
}

TEST_CASE("PLC 读：s16 负数") {
    Harness h;
    QString strErr;
    REQUIRE(h.pool.writeWords(QStringLiteral("s1"), 0, {0xFFFF}, &strErr));   // -1
    PlcReadTool tool;
    setParams(tool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                     {QStringLiteral("format"),  QStringLiteral("s16")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("读1");
    REQUIRE(tool.run(ctx) == abi::ToolStatus::Ok);
    CHECK(h.table.scalar(QStringLiteral("读1.values"))[0].toDouble() == doctest::Approx(-1.0));
}

TEST_CASE("PLC 读：s32 字序两档结果必须不同") {
    Harness h;
    QString strErr;
    // 20260913 ZJH 0x00010002：highFirst 读作 65538，lowFirst 读作 0x00020001 = 131073
    REQUIRE(h.pool.writeWords(QStringLiteral("s1"), 20, {0x0001, 0x0002}, &strErr));

    PlcReadTool hi;
    setParams(hi, {{QStringLiteral("channel"),  QStringLiteral("s1")},
                   {QStringLiteral("address"),  20},
                   {QStringLiteral("format"),   QStringLiteral("s32")},
                   {QStringLiteral("wordOrder"), QStringLiteral("highFirst")}});
    abi::ToolContext c1(h.rc);
    c1.strNode = QStringLiteral("hi");
    REQUIRE(hi.run(c1) == abi::ToolStatus::Ok);
    CHECK(h.table.scalar(QStringLiteral("hi.values"))[0].toDouble() == doctest::Approx(65538.0));

    PlcReadTool lo;
    setParams(lo, {{QStringLiteral("channel"),  QStringLiteral("s1")},
                   {QStringLiteral("address"),  20},
                   {QStringLiteral("format"),   QStringLiteral("s32")},
                   {QStringLiteral("wordOrder"), QStringLiteral("lowFirst")}});
    abi::ToolContext c2(h.rc);
    c2.strNode = QStringLiteral("lo");
    REQUIRE(lo.run(c2) == abi::ToolStatus::Ok);
    CHECK(h.table.scalar(QStringLiteral("lo.values"))[0].toDouble() == doctest::Approx(131073.0));
}

TEST_CASE("PLC 读：f32 是位模式重解释") {
    Harness h;
    QString strErr;
    // 20260913 ZJH 1.5f 的 IEEE 754 位模式是 0x3FC00000
    REQUIRE(h.pool.writeWords(QStringLiteral("s1"), 30, {0x3FC0, 0x0000}, &strErr));
    PlcReadTool tool;
    setParams(tool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                     {QStringLiteral("address"), 30},
                     {QStringLiteral("format"),  QStringLiteral("f32")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("读1");
    REQUIRE(tool.run(ctx) == abi::ToolStatus::Ok);
    CHECK(h.table.scalar(QStringLiteral("读1.values"))[0].toDouble() == doctest::Approx(1.5));
}

TEST_CASE("PLC 读：没有通信、通道名错、地址越界都转 Failed") {
    PlcReadTool tool;
    setParams(tool, {{QStringLiteral("channel"), QStringLiteral("s1")}});

    SUBCASE("方案没配通信") {
        abi::ResultTable table;
        std::atomic_bool bStop{false};
        abi::RunContext rc;
        rc.pTable = &table;
        rc.pStop  = &bStop;
        rc.pComm  = nullptr;                       // 20260913 ZJH 这是常态，不是编程错误
        abi::ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("读1");
        CHECK(tool.run(ctx) == abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QStringLiteral("未配置通信")));
    }
    SUBCASE("通道名错") {
        Harness h;
        PlcReadTool t2;
        setParams(t2, {{QStringLiteral("channel"), QStringLiteral("nope")}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("读1");
        CHECK(t2.run(ctx) == abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QStringLiteral("nope")));
    }
    SUBCASE("地址越界") {
        Harness h;
        PlcReadTool t3;
        setParams(t3, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("address"), 250},
                       {QStringLiteral("count"),   16}});     // 250+16 > 256
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("读1");
        CHECK(t3.run(ctx) == abi::ToolStatus::Failed);
        CHECK_FALSE(ctx.strError.isEmpty());
    }
}
```

`setParams` 里 `abi::ParamSet` 的具体写法以 `src/01视觉内核/abi/ParamSet.h` 的实际签名为准，**写之前先 Read 那个头**。这是项目规约第 7 条：计划里假设的 API 名经常与实际不符。

- [ ] **Step 1b：先 Read 三个头确认签名**

`src/01视觉内核/abi/ParamSet.h`、`src/01视觉内核/abi/ParamSpec.h`、`src/01视觉内核/abi/FieldDesc.h`。照 `src/06检测工具/06判定/JudgeParams.cpp` 的既有写法建参数规格，不要凭空发明。

- [ ] **Step 2：跑用例确认失败**

```powershell
.\scripts\run_tests.ps1 -SourceFilter "*TestPlcTools.cpp"
```

- [ ] **Step 3：实现算子四个文件与 CMakeLists**

- [ ] **Step 4：接进 `src/06检测工具/CMakeLists.txt`**

在末尾加：

```cmake
# 20260913 ZJH M4-P5：PLC 读 / PLC 写 / 发送结果（O-02 通信层的算子出口）。
# 三者都只经 abi::ICommAccess 访问通信，不链 quartz_comm，也不链 Qt6::Network
add_subdirectory(07PLC读)
```

**只加这一行**，不碰算法线正在改的行。

- [ ] **Step 5：重新 configure 并跑用例确认通过**

```powershell
cmake --preset vs2026
.\scripts\run_tests.ps1 -SourceFilter "*TestPlcTools.cpp"
```

- [ ] **Step 6：提交**

```bash
git add src/06检测工具/07PLC读 src/tests/TestPlcTools.cpp
git commit -m "feat(tools): M4-P5 PLC 读算子，五种格式与两种字序" -- src/06检测工具/07PLC读 src/tests/TestPlcTools.cpp src/06检测工具/CMakeLists.txt src/tests/CMakeLists.txt
```

---

## Task 16：PLC 写算子

**Files:**
- Create: `src/06检测工具/08PLC写/CMakeLists.txt`、`PlcWriteParams.h/.cpp`、`PlcWriteTool.h/.cpp`、`Plugin.cpp`
- Modify: `src/06检测工具/CMakeLists.txt`、`src/tests/TestPlcTools.cpp`

**Interfaces:**
- Produces: `quartz::tools::PlcWriteTool`，`staticTypeName()` 返回 `"PlcWrite"`

### 参数

| 键 | 类型 | 缺省 | 说明 |
|---|---|---|---|
| `channel` | String | 空 | 通道名 |
| `address` | Int | 0 | 起始地址 |
| `rows` | String | `[]` | 映射行，JSON 文本 |
| `onMissing` | Enum | `fail` | `fail` / `zero`，结果键缺失时的处置 |

一行形如：

```json
{"key":"找圆1.diameter","format":"s32","wordOrder":"highFirst","scale":100}
```

按行顺序依次占用寄存器。`u16`/`s16` 占一个字，`u32`/`s32`/`f32` 占两个。`scale` 是**乘数**（与读算子的除数相反）：工程值乘 `scale` 再取整成寄存器值。

### 输出字段

`wordCount`（实际写了几个字）。

### 一处偏离（已在设计文档 §8.4 记录）

映射行放在节点参数上，不做方案级独立表。理由：只有一处真相；多工位天然分表；界面照样能遍历全部 PLC 写节点聚合出总表。

- [ ] **Step 1：追加失败用例到 `TestPlcTools.cpp`**

```cpp
TEST_CASE("PLC 写：按行打包，读回来对得上") {
    Harness h;
    // 20260913 ZJH 上游结果：直径 12.34，角度 -1
    h.table.setScalar(QStringLiteral("找圆1"), QStringLiteral("diameter"), {12.34});
    h.table.setScalar(QStringLiteral("拟合1"), QStringLiteral("angle"),    {-1.0});

    PlcWriteTool tool;
    setParams(tool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                     {QStringLiteral("address"), 40},
                     {QStringLiteral("rows"), QStringLiteral(
                        R"([{"key":"找圆1.diameter","format":"s32","wordOrder":"highFirst","scale":100},)"
                        R"( {"key":"拟合1.angle","format":"s16","scale":1}])")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("写1");
    REQUIRE(tool.run(ctx) == abi::ToolStatus::Ok);
    CHECK(h.table.scalar(QStringLiteral("写1.wordCount"))[0].toInt() == 3);

    QString strErr;
    QVector<quint16> out;
    REQUIRE(h.pool.readWords(QStringLiteral("s1"), 40, 3, &out, &strErr));
    REQUIRE(out.size() == 3);
    // 20260913 ZJH 12.34 × 100 = 1234 = 0x000004D2，highFirst 即高字在低地址
    CHECK(out[0] == 0x0000);
    CHECK(out[1] == 0x04D2);
    CHECK(out[2] == 0xFFFF);                       // -1 的 s16 位模式
}

TEST_CASE("PLC 写：结果键缺失时按 onMissing 处置") {
    Harness h;
    const QString strRows = QStringLiteral(R"([{"key":"没有的.键","format":"u16","scale":1}])");

    SUBCASE("fail 缺省") {
        PlcWriteTool tool;
        setParams(tool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                         {QStringLiteral("rows"), strRows}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("写1");
        CHECK(tool.run(ctx) == abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QStringLiteral("没有的.键")));
    }
    SUBCASE("zero 补零") {
        PlcWriteTool tool;
        setParams(tool, {{QStringLiteral("channel"),   QStringLiteral("s1")},
                         {QStringLiteral("address"),   60},
                         {QStringLiteral("rows"),      strRows},
                         {QStringLiteral("onMissing"), QStringLiteral("zero")}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("写1");
        REQUIRE(tool.run(ctx) == abi::ToolStatus::Ok);
        QString strErr;
        QVector<quint16> out;
        REQUIRE(h.pool.readWords(QStringLiteral("s1"), 60, 1, &out, &strErr));
        CHECK(out[0] == 0);
    }
}

TEST_CASE("PLC 写：rows 不是合法 JSON 要拒绝且不写出任何字") {
    Harness h;
    PlcWriteTool tool;
    setParams(tool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                     {QStringLiteral("address"), 70},
                     {QStringLiteral("rows"),    QStringLiteral("{这不是数组")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("写1");
    CHECK(tool.run(ctx) == abi::ToolStatus::Failed);
    QString strErr;
    QVector<quint16> out;
    REQUIRE(h.pool.readWords(QStringLiteral("s1"), 70, 1, &out, &strErr));
    CHECK(out[0] == 0);                            // 20260913 ZJH 失败不许写出半份数据
}

TEST_CASE("PLC 写：空 rows 是合法的，写零个字") {
    Harness h;
    PlcWriteTool tool;
    setParams(tool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                     {QStringLiteral("rows"),    QStringLiteral("[]")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("写1");
    REQUIRE(tool.run(ctx) == abi::ToolStatus::Ok);
    CHECK(h.table.scalar(QStringLiteral("写1.wordCount"))[0].toInt() == 0);
}
```

「失败不许写出半份数据」要靠**先把全部行打包成一个 `QVector<quint16>`，全部成功后才调一次 `writeWords`** 来保证。绝不逐行边算边写。

- [ ] **Step 2：跑用例确认失败** → **Step 3：实现** → **Step 4：接进 `06检测工具/CMakeLists.txt`** → **Step 5：确认通过**

- [ ] **Step 6：提交**

```bash
git add src/06检测工具/08PLC写 src/tests/TestPlcTools.cpp
git commit -m "feat(tools): M4-P5 PLC 写算子，映射行整批打包后一次写出" -- src/06检测工具/08PLC写 src/tests/TestPlcTools.cpp src/06检测工具/CMakeLists.txt
```

---

## Task 17：发送结果算子

**Files:**
- Create: `src/06检测工具/20发送结果/CMakeLists.txt`、`SendResultParams.h/.cpp`、`SendResultTool.h/.cpp`、`Plugin.cpp`
- Create: `src/tests/TestSendResult.cpp`
- Modify: `src/06检测工具/CMakeLists.txt`、`src/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `quartz::tools::SendResultTool`，`staticTypeName()` 返回 `"SendResult"`

### 参数

| 键 | 类型 | 缺省 | 说明 |
|---|---|---|---|
| `channel` | String | 空 | 通道名 |
| `template` | String | 空 | 报文模板 |
| `terminator` | Enum | `CR` | `none` / `CR` / `LF` / `CRLF` |
| `numberFormat` | String | `%.3f` | 数值占位符的格式串 |
| `onMissing` | Enum | `fail` | `fail` / `empty` |

### 占位符

`{节点.字段}` 取结果表标量的**第一个**值。另有四个内建：`{station}` 工位名、`{seq}` 运行序号、`{partNo}` 件号、`{result}` 固定为 `OK` 或 `NG`。

`{result}` 的取值来源：本切片**没有**工位级判定结果可读（那是 `RunRecord::bOk`，在算子之后才定），所以按「结果表里有没有任何 `Judge` 节点发布的 `ok` 字段为假」判定。查不到任何判定字段时取 `OK`。这条限制要写进算子头注与 README。

校验与起止符**不在本算子**，它们属通道的 ASCII 模板协议，由通道在 `sendBytes` 里 `wrap()` 上去。本算子只产载荷加结束符。

### 输出字段

`text`（实际发出的载荷，不含通道加的起止符与校验）、`bytes`（发出字节数）。

- [ ] **Step 1：写失败用例**

```cpp
// 20260913 ZJH M4-P5 Task17：发送结果。校验与起止符归通道的 ASCII 模板协议管，
// 本算子只产载荷——所以用例用一条**主站 ASCII 通道**接一个收报文的服务端，
// 从服务端那一侧收到什么就断言什么，这样连"谁负责加什么"这条分工也一并钉住了
#include <doctest/doctest.h>
#include "SendResultTool.h"
#include "CommPool.h"
#include "CommConfig.h"
#include "RunContext.h"
#include "ResultTable.h"
#include <QTcpServer>
#include <QTcpSocket>

using namespace quartz::comm;
using namespace quartz::tools;
namespace abi = quartz::abi;

TEST_CASE("发送结果：占位符替换与结束符") {
    // 20260913 ZJH 收报文的服务端；通道配自定义 ASCII，加 CRC16 与 \r
    QTcpServer srv;
    REQUIRE(srv.listen(QHostAddress::LocalHost, 0));
    QByteArray received;
    QTcpSocket* pPeer = nullptr;
    QObject::connect(&srv, &QTcpServer::newConnection, [&] {
        pPeer = srv.nextPendingConnection();
        QObject::connect(pPeer, &QTcpSocket::readyRead, [&] { received += pPeer->readAll(); });
    });

    CommConfig cfg;
    ChannelConfig c;
    c.strName      = QStringLiteral("up");
    c.strTransport = QStringLiteral("tcpClient");
    c.strHost      = QStringLiteral("127.0.0.1");
    c.nPort        = srv.serverPort();
    c.strProtocol  = QStringLiteral("ascii");
    c.ascii.strEnd = QByteArrayLiteral("\r");
    cfg.channels.append(c);

    CommPool pool;
    QString strErr;
    REQUIRE(pool.build(cfg, &strErr));
    REQUIRE(pool.startAll(&strErr));

    abi::ResultTable table;
    std::atomic_bool bStop{false};
    abi::RunContext rc;
    rc.pTable     = &table;
    rc.pStop      = &bStop;
    rc.pComm      = &pool;
    rc.strStation = QStringLiteral("工位1");
    rc.nRunSeq    = 7;
    table.setScalar(QStringLiteral("找圆1"), QStringLiteral("diameter"), {80.345});

    SendResultTool tool;
    abi::ParamSet ps;
    ps.set(QStringLiteral("channel"),  QStringLiteral("up"));
    ps.set(QStringLiteral("template"), QStringLiteral("R,{station},{seq},{找圆1.diameter}"));
    REQUIRE(tool.applyParams(ps, &strErr));

    abi::ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("发送1");
    REQUIRE(tool.run(ctx) == abi::ToolStatus::Ok);

    // 20260913 ZJH 算子只产载荷：numberFormat 缺省 %.3f
    CHECK(table.scalar(QStringLiteral("发送1.text"))[0].toString() == QStringLiteral("R,工位1,7,80.345"));

    // 20260913 ZJH 服务端收到的还带着通道加的结束符（本例无起始符、无校验）
    for (int i = 0; i < 50 && received.isEmpty(); ++i) QCoreApplication::processEvents();
    CHECK(received.endsWith(QByteArrayLiteral("\r")));
    CHECK(received.contains(QByteArrayLiteral("R,")));
    pool.stopAll();
}

TEST_CASE("发送结果：缺失键按 onMissing 处置") {
    // 20260913 ZJH 与 PLC 写同款语义：fail 整条失败，empty 该占位符替成空串
}

TEST_CASE("发送结果：没有通信转 Failed") {
    SendResultTool tool;
    QString strErr;
    abi::ParamSet ps;
    ps.set(QStringLiteral("channel"),  QStringLiteral("up"));
    ps.set(QStringLiteral("template"), QStringLiteral("x"));
    REQUIRE(tool.applyParams(ps, &strErr));
    abi::ResultTable table;
    std::atomic_bool bStop{false};
    abi::RunContext rc;
    rc.pTable = &table;
    rc.pStop  = &bStop;
    rc.pComm  = nullptr;
    abi::ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("发送1");
    CHECK(tool.run(ctx) == abi::ToolStatus::Failed);
    CHECK(ctx.strError.contains(QStringLiteral("未配置通信")));
}
```

第二条用例的空壳**必须在实现时补全**，不许留空跑过。

- [ ] **Step 2：跑用例确认失败** → **Step 3：实现** → **Step 4：接进 `06检测工具/CMakeLists.txt`** → **Step 5：确认通过**

- [ ] **Step 6：提交**

```bash
git add src/06检测工具/20发送结果 src/tests/TestSendResult.cpp
git commit -m "feat(tools): M4-P5 发送结果算子，模板占位符与结束符" -- src/06检测工具/20发送结果 src/tests/TestSendResult.cpp src/06检测工具/CMakeLists.txt src/tests/CMakeLists.txt
```

---

## Task 18：工具目录补通信档

**Files:**
- Modify: `src/09界面/主题/ToolCatalog.h`、`src/09界面/主题/ToolCatalog.cpp`、`src/tests/TestToolCatalog.cpp`

**这个任务动的是 UI 线地盘**，但改动很小且不动 `ThemeTokens`。

### 改动清单

1. `ToolCatalog.h` 第 10 行的枚举加一档：`enum class ToolCategory { Acquire, Locate, Measure, Code, Judge, Comm, Template, Other };`。加在 `Judge` 之后、`Template` 之前，让工具箱里通信节点排在判定之后、模板之前。
2. `categoryName` 加 `case ToolCategory::Comm: return QStringLiteral("通信");`。
3. `categoryColor` 加 `case ToolCategory::Comm: return t.colorNodeOther;`，并照第 78 行既有注释的口径写一句「`ThemeTokens` 只留了 6 个节点色，通信类别与模板一样映射到其它色」。**不动 `ThemeTokens`。**
4. 目录表在 `Judge` 那一行之后加三条：

```cpp
        // 20260913 ZJH M4-P5：三个通信节点。排在判定之后——它们是「把判定结果送出去」的一环
        { QStringLiteral("PlcRead"),    QStringLiteral("PLC读"),   ToolCategory::Comm, false },
        { QStringLiteral("PlcWrite"),   QStringLiteral("PLC写"),   ToolCategory::Comm, false },
        { QStringLiteral("SendResult"), QStringLiteral("发送结果"), ToolCategory::Comm, false },
```

5. 表头注释里的「16 条」与「4 个子目录——像素转物理/PLC读/PLC写/存图——不实现 `ITool`」两句**已经过时**，要改：PLC 读与 PLC 写现在实现了 `ITool`，剩下不实现的只有像素转物理与存图。

- [ ] **Step 1：写失败用例**

追加到 `src/tests/TestToolCatalog.cpp`：

```cpp
TEST_CASE("工具目录：通信档") {
    CHECK(ToolCatalog::categoryName(ToolCategory::Comm) == QStringLiteral("通信"));
    // 20260913 ZJH ThemeTokens 没有通信专属色，与模板一样映射到其它色
    CHECK(ToolCatalog::categoryColor(ToolCategory::Comm, darkTokens()) == darkTokens().colorNodeOther);
    for (const QString& strType : {QStringLiteral("PlcRead"), QStringLiteral("PlcWrite"), QStringLiteral("SendResult")}) {
        const ToolInfo ti = ToolCatalog::info(strType);
        CHECK_MESSAGE(ti.category == ToolCategory::Comm, strType.toStdString());
        CHECK_FALSE(ti.bHiddenByDefault);
        CHECK(ti.strDisplay != strType);          // 有中文名，不是回退值
    }
}
```

既有的「每个已登记类型都要归类」那条用例会自动覆盖三个新算子，**不要改它的判据**。

- [ ] **Step 2：跑用例确认失败** → **Step 3：按改动清单实现** → **Step 4：确认通过**

```powershell
.\scripts\run_tests.ps1 -SourceFilter "*TestToolCatalog.cpp"
```

- [ ] **Step 5：提交**

```bash
git add src/09界面/主题/ToolCatalog.h src/09界面/主题/ToolCatalog.cpp src/tests/TestToolCatalog.cpp
git commit -m "feat(ui): M4-P5 工具目录补通信档与三个通信节点" -- src/09界面/主题/ToolCatalog.h src/09界面/主题/ToolCatalog.cpp src/tests/TestToolCatalog.cpp
```

`ToolCatalog.cpp` 有算法线未提交的改动，暂存前先 `git diff -U0 -- src/09界面/主题/ToolCatalog.cpp` 核对，只取自己那几个 hunk。

---

# P6 闸门、延迟基准与收尾

## Task 19：回环延迟基准

**Files:**
- Create: `.tmp_test/comm_bench/`（一次性，**任务结束整目录删除**）

这是本线的专属职责，不进版本管理。目的是给出本机回环的往返延迟 P50 与 P99，作为后续运动同步那条线的基线。

### 两条必须照做的坑

来源是项目规约第 10、11 条，都是本仓库踩过的：

1. **必须预热。** Windows winsock 首次建连走慢路径，第一次往返约 7 ms，之后亚毫秒。不预热的话 P99 永远是冷启动那一次。主循环前空跑十次丢弃。
2. **读应答按帧长读满就停。** 绝不用「死等对端断连」的读法，那会让连接与句柄累积泄漏，跑着跑着越来越慢直到挂死。

- [ ] **Step 1：写基准程序**

在 `.tmp_test/comm_bench/` 建一个最小的控制台程序，链 `quartz_comm` 与 `quartz_tests` 里的 `FakePlc`。流程：

1. 起 `FakePlc`（Modbus TCP 方言）。
2. 建 `MasterChannel` 接上去，`start()`。
3. **预热十次** `readWords`，结果丢弃。
4. 主循环一万次 `readWords(0, 1, ...)`，每次用 `QElapsedTimer::nsecsElapsed()` 记耗时。
5. 排序后打印 P50 / P90 / P99 / 最大值，单位微秒。
6. 另跑一万次 `SlaveChannel::writeWords`（算子侧路径，不进网络），同样统计。

- [ ] **Step 2：跑一次，把数记下来**

- [ ] **Step 3：把结果写进 `docs/验收记录-M4.md` §5**

要写四个数：主站往返 P50、主站往返 P99、从站写入 P50、从站写入 P99。并写一句结论：从站路径比主站路径快多少个数量级。

- [ ] **Step 4：删除整个 `.tmp_test/` 目录**

```powershell
Remove-Item -Recurse -Force .tmp_test
```

**无论基准结果好坏都要删。** 这是项目规约的临时文件清理规则。

---

## Task 20：闸门、文档与验收记录

**Files:**
- Modify: `src/04通信/README.md`、`DEVLOG.md`、`HANDOFF.md`
- Create: `docs/验收记录-M4.md`

- [ ] **Step 1：跑全部四道闸门**

```powershell
cmake --build --preset debug 2>&1 | Select-String -Pattern "warning|error"
```

期望：零条。

```powershell
.\scripts\run_tests.ps1
```

期望：末行 `RESULT total=N passed=N failed=0`，且 N **大于**开工前的基线。开工前的基线要在 P1 Task 1 之前先跑一次记下来。

```powershell
.\build\Debug\quartz.exe --headless --recipe recipes\default.json --frames 20 --fps 20
```

期望：`pass=20 result=ok`。`default.json` 没有 `comm` 段，这条证明本切片没有伤到既有链路。

GUI 冒烟 12 秒，期望 `ExitCode=0`、0 条 `[ERROR]`、插件数从 20 增至 **23**。

- [ ] **Step 2：回填 `src/04通信/README.md`**

现有 README 是 S3 期的预告表，把「放什么」改成实际落地的文件与状态，并补上本切片新增的三样：从站通道与寄存器映像、`CommConfig`、`CommMonitor`。**明确写出没做的**：串口与 Modbus RTU、通信触发、通信换型、FINS 与 S7。

- [ ] **Step 3：写 `docs/验收记录-M4.md`**

照既有验收记录的结构，六节：

1. **结果一览**：四道闸门的实测数、二十个任务与提交 SHA 的对照表。
2. **裁定**：执行期偏离计划的每一处，各一条，带理由。
3. **评审链**：每任务的评审结论。
4. **人工验收清单**：用户要复测的条目。至少含「起一个带 `comm` 段的方案，用 Modbus 从站模式，看假 PLC 侧能不能读到找圆直径」这一条端到端。
5. **延迟基准**：Task 19 的四个数与结论。
6. **遗留**：本切片没做的与发现但没修的。

- [ ] **Step 4：更新 `DEVLOG.md`**

按项目规约的格式，日期倒序、时间倒序。**注意 `DEVLOG.md` 有对端会话未提交的 hunk**，暂存时只取自己那一段。

- [ ] **Step 5：更新 `HANDOFF.md`**

覆盖而非追加。写清本切片结项状态、待用户验收项、下一切片（串口与 Modbus RTU，或 M4-T4 通信触发）。

- [ ] **Step 6：提交**

```bash
git add src/04通信/README.md docs/验收记录-M4.md
git commit -m "docs: M4 通信层验收记录与 README 回填" -- src/04通信/README.md docs/验收记录-M4.md
```

`DEVLOG.md` 与 `HANDOFF.md` 各自单独提交，只暂存自己的 hunk。

---

## 自审记录

**规格覆盖核对**（设计文档每一节对应到任务）：

| 设计文档节 | 落在 |
|---|---|
| §1 学基恩士（K10 输出分配表） | Task 16 的 `rows` 参数 + §8.4 偏离说明 |
| §1 学基恩士（通信监视窗） | Task 3 `CommMonitor` |
| §1 学基恩士（通信参数与程序分离） | Task 12 `CommConfig` |
| §2 两根轴与两种通道 | Task 1/2/4（主站）、Task 10/11（从站） |
| §3.1 `ITransport` | Task 1 |
| §3.2 `IProtocol` | Task 4 |
| §3.3 `ICommChannel` | Task 4 |
| §3.4 `ICommAccess` 扩展 | Task 13 |
| §4 线程模型与延迟 | Task 4（模型）、Task 19（基准） |
| §5.1 Modbus TCP | Task 5 |
| §5.2 MC 3E | Task 6 |
| §5.3 PC-Link | Task 7 |
| §5.4 ASCII 模板 | Task 8 |
| §6 寄存器映像 | Task 10 |
| §7 方案段与注入链 | Task 12（段）、Task 14（注入） |
| §8.1 PLC 读 | Task 15 |
| §8.2 PLC 写 | Task 16 |
| §8.3 发送结果 | Task 17 |
| §8「界面分类要补一档」 | Task 18 |
| §9 无硬件验证（九条判据） | 1a→Task 1、1b/3/4→Task 5-9、2→Task 4、5/6→Task 10/11、7→Task 12/13、8→Task 15/16、9→Task 20 |
| §10 错误处理与失败语义 | 各任务的错误路径用例 |
| §11 不在本阶段 | Task 20 Step 2 写进 README |
| §12 与其他会话的边界 | 各任务的提交步骤 |

无遗漏。

**类型一致性核对**：`LinkState` 三值全局一致；`IProtocol::Pending` 在 Task 4 定义、Task 5-8 使用；`MasterChannelOptions` 在 Task 4 定义、Task 9/11 使用；`ChannelConfig` 在 Task 12 定义、Task 13 使用；`FakePlc::Dialect` 在 Task 9 定义、仅 Task 9 使用；`AsciiTemplateOptions` 在 Task 8 定义、Task 12 的 `ChannelConfig::ascii` 引用；`CommPool` 在 Task 13 定义、Task 14/15/16/17 使用。三个算子的 `staticTypeName()` 与 Task 18 目录表的类型名逐字相同。

**已知的计划外风险**（执行时若撞上，停下报告，不要自行绕开）：

1. `abi::ParamSet` / `ParamSpec` / `FieldDesc` 的实际签名可能与 Task 15 用例里的写法不符。Task 15 Step 1b 已要求先 Read 头文件。这是项目规约第 7 条钉住的坑。
2. `SolutionAssembler` 与 `StationRunner` 是架构线地盘，同期可能有未提交改动。
3. `Qt6Network.dll` 需要随 `quartz.exe` 部署。若 GUI 冒烟报找不到该 DLL，照项目规约第 9 条的写法在 CMake 里加 `POST_BUILD` 拷贝，不要手工往 `bin` 里丢文件。
