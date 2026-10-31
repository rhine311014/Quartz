#pragma once
// 20260913 ZJH M4-P4 Task12：方案 comm 段解析。`Solution::comm` 此前是「原样存不解释」，
// 本文件给它定义结构。
//
// 【最要紧的一条】空段合法。绝大多数方案没有 comm 段（default.json 与 grid_demo.json 都没有），
// 它们**不能**因此装配失败。
//
// 【第二条】坏配置在**装配期**就报出具体原因，不留到运行时。文案要带通道名与出错的键——
// 现场同时接几台 PLC 时，只写「配置错误」没法定位。
//
// 段的形状：
// "comm": {
//   "channels": [
//     { "name": "plc1", "kind": "master",
//       "transport": { "type": "tcpClient", "host": "127.0.0.1", "port": 502, "connectTimeoutMs": 1000 },
//       "protocol":  { "type": "modbusTcp", "unitId": 1, "forceFc16": false },
//       "requestTimeoutMs": 1000, "addrPrefix": "" },
//     { "name": "plc2", "kind": "slave",
//       "transport": { "type": "tcpServer", "port": 5020 },
//       "protocol":  { "type": "modbusTcp", "unitId": 1 },
//       "registerSize": 512 },
//     // 20261005 ZJH BV 复刻 P1-2：基恩士上位链路 BV 口径（协议号 65；62 换 serial 传输并打开 openLinkOnE1）、
//     // 三菱 MC 3E 走 UDP（协议号 36）、固定 1500 ms 重连
//     { "name": "bv_ws0", "kind": "master",
//       "transport": { "type": "tcpClient", "host": "192.168.0.10", "port": 8501 },
//       "protocol":  { "type": "pcLinkBv", "terminator": "CR", "maxWords": 200, "openLinkOnE1": false },
//       "requestTimeoutMs": 800, "addrPrefix": "DM", "reconnectIntervalMs": 1500, "keepLinkOnTimeout": true },
//     { "name": "bv_ws1", "kind": "master",
//       "transport": { "type": "udp", "host": "192.168.0.20", "port": 5000 },
//       "protocol":  { "type": "mc3e" }, "addrPrefix": "D" },
//     // 20261012 ZJH Q9a：机械手控制器的通用 TCP 文本协议（一行一问一答 + 对端主动来的行）；只许主站形态、tcpClient / tcpServer
//     { "name": "arm1", "kind": "master",
//       "transport": { "type": "tcpClient", "host": "192.168.0.30", "port": 6000 },
//       "protocol":  { "type": "text", "terminator": "CRLF" } }
//   ]
// }
#include "SerialTransport.h"   // 20260913 ZJH SerialPortSettings 按值持有
#include "协议/AsciiTemplate.h"
#include "协议/KeyencePcLinkBv.h"   // 20261005 ZJH BV 复刻 P1-2：KeyencePcLinkBvOptions 按值持有
#include "TextTerminator.h"        // 20261012 ZJH Q9a：文本协议的结束符按值持有
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace quartz::comm {

// 20261031 ZJH 一条通道的强类型配置，对应 comm.channels 里的一项：名字、形态、传输、协议与通道级参数
struct ChannelConfig {
    QString              strName;  // 20261031 ZJH 通道名，算子按它寻址，全表唯一
    bool                 bSlave = false;                          // kind: "master" | "slave"
    // 20261005 ZJH BV 复刻 P1-2：多一种 "udp"（BV 协议号 35 / 36 强制走 UDP）
    QString              strTransport = QStringLiteral("tcpClient");   // "tcpClient" | "tcpServer" | "serial" | "udp"
    QString              strHost;  // 20261031 ZJH 对端主机，tcpClient 与 udp 必填
    quint16              nPort = 0;  // 20261031 ZJH TCP / UDP 端口，从站可为 0 让系统挑
    int                  nConnectTimeoutMs = 1000;                  // 20261031 ZJH 单次连接尝试的超时，解析时钳到 50 到 2000
    // 20261005 ZJH BV 复刻 P1-2：多一种 "pcLinkBv"（基恩士上位链路 BV 口径，协议号 62 / 65）
    // 20261012 ZJH Q9a：多一种 "text"（机械手控制器的通用 TCP 文本协议，走 TextChannel，不走协议对象）
    QString              strProtocol = QStringLiteral("modbusTcp");  // modbusTcp | modbusRtu | mc3e | pcLink | pcLinkBv | ascii | text
    int                  nRequestTimeoutMs = 1000;                  // 20261031 ZJH 一笔请求的超时，解析时钳到 50 到 2000
    QString              strAddrPrefix;  // 20261031 ZJH 地址前缀，整数地址补上它再交给协议
    quint8               nUnitId = 1;    // 20261031 ZJH Modbus 单元号（RTU 下就是从站地址）
    bool                 bForceFc16 = false;                        // 20261031 ZJH 单字写也走 FC16
    int                  nRegisterSize = 512;                       // 20261031 ZJH 从站寄存器映像的字数
    AsciiTemplateOptions ascii;          // 20261031 ZJH ASCII 模板协议的外壳选项
    // 20260913 ZJH 串口参数。transport.type 为 "serial" 时才有意义；TCP 通道这一份留缺省不用
    SerialPortSettings   serial;
    // 20261005 ZJH BV 复刻 P1-2：pcLinkBv 方言的三项（protocol 段的 terminator / maxWords / openLinkOnE1）。
    // protocol.type 为 "pcLinkBv" 时才有意义。必须是显式字段：protocol 子对象里的未知键 toJson 时会丢
    KeyencePcLinkBvOptions pcLinkBv;
    // 20261012 ZJH Q9a：文本协议的结束符（protocol 段的 terminator：CRLF / CR / LF）。protocol.type 为 "text" 时才有意义
    TextTerminator       eTextTerminator = TextTerminator::CrLf;
    // 20261005 ZJH BV 复刻 S-FRM-05：通道级键 reconnectIntervalMs。0 = 退避表 1/2/4/8/10 s；正数钳到 [100, 10000]，
    // 导入 BV 配置时填 1500（BV 心跳周期）
    int                  nReconnectIntervalMs = 0;
    // 20261005 ZJH BV 复刻 S-FRM-05（评审 R1/R2）：通道级键 keepLinkOnTimeout。false（缺省）= 超时即断链重连（原行为）；
    // true = 超时只作废本笔、链路保持（BV 口径，导入 BV 配置时置真）。见 MasterChannelOptions::bKeepLinkOnTimeout
    bool                 bKeepLinkOnTimeout = false;
    // 20260913 ZJH 未知键原样保留，与方案其余部分的前向兼容规则一致：
    // 老版本软件打开新版本方案不该丢配置
    QJsonObject          extra;
};

// 20261031 ZJH 方案 comm 段：通道表，空段合法
struct CommConfig {
    QVector<ChannelConfig> channels;  // 20261031 ZJH 通道表，按配置里的顺序

    static bool fromJson(const QJsonObject& o, CommConfig* pOut, QString* pErr);  // 20261031 ZJH 解析 comm 段，坏配置返回假并写明通道与键
    QJsonObject toJson() const;       // 20261031 ZJH 写回 comm 段，未知键原样带回
};

}   // namespace quartz::comm
