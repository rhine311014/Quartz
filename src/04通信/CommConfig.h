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
//     // 20261102 ZJH 第 3 刀 P3（D2）：基恩士上位链路（pcLink）、固定 1500 ms 重连；三菱 MC 3E 走 UDP。
//     // 基恩士上位链路的 BV 口径（pcLinkBv）随 BV 删了，老方案打开时换成 pcLink（01视觉内核/LegacyComm.h）。
//     // 通道级键 keepLinkOnTimeout（超时不断链）也随 BV 删了：老文件里还写着的当未知键留进 extra，不起作用、不报错
//     { "name": "kv1", "kind": "master",
//       "transport": { "type": "tcpClient", "host": "192.168.0.10", "port": 8501 },
//       "protocol":  { "type": "pcLink" },
//       "requestTimeoutMs": 800, "addrPrefix": "DM", "reconnectIntervalMs": 1500 },
//     { "name": "mc_udp", "kind": "master",
//       "transport": { "type": "udp", "host": "192.168.0.20", "port": 5000 },
//       "protocol":  { "type": "mc3e" }, "addrPrefix": "D" },
//     // 20261110 ZJH 三菱 CC-Link IE 控制网板卡：经 MdFunc32.dll 访问网络 1 站 1 的 PLC，协议只许 mc3e（桥接，见 MdFuncTransport.h）
//     { "name": "ccl1", "kind": "master",
//       "transport": { "type": "melsecBoard", "channel": 151, "network": 1, "station": 1 },
//       "protocol":  { "type": "mc3e" }, "addrPrefix": "D" },
//     // 20261012 ZJH Q9a：机械手控制器的通用 TCP 文本协议（一行一问一答 + 对端主动来的行）；只许主站形态、tcpClient / tcpServer
//     { "name": "arm1", "kind": "master",
//       "transport": { "type": "tcpClient", "host": "192.168.0.30", "port": 6000 },
//       "protocol":  { "type": "text", "terminator": "CRLF" } }
//   ]
// }
#include "SerialTransport.h"   // 20260913 ZJH SerialPortSettings 按值持有
#include "协议/AsciiTemplate.h"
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
    // 20261110 ZJH 多一种 "melsecBoard"（三菱 CC-Link IE 控制网 / MELSECNET/H 板卡，经 MdFunc32.dll；只配 mc3e 协议）
    QString              strTransport = QStringLiteral("tcpClient");   // "tcpClient" | "tcpServer" | "serial" | "udp" | "melsecBoard"
    QString              strHost;  // 20261031 ZJH 对端主机，tcpClient 与 udp 必填
    quint16              nPort = 0;  // 20261031 ZJH TCP / UDP 端口，从站可为 0 让系统挑
    int                  nConnectTimeoutMs = 1000;                  // 20261031 ZJH 单次连接尝试的超时，解析时钳到 50 到 2000
    // 20261012 ZJH Q9a：多一种 "text"（机械手控制器的通用 TCP 文本协议，走 TextChannel，不走协议对象）
    // 20261102 ZJH 第 3 刀 P3（D2）：基恩士上位链路的 BV 口径 "pcLinkBv" 随 BV 删了（老方案打开时换成 "pcLink"）
    QString              strProtocol = QStringLiteral("modbusTcp");  // modbusTcp | modbusRtu | mc3e | pcLink | ascii | text
    int                  nRequestTimeoutMs = 1000;                  // 20261031 ZJH 一笔请求的超时，解析时钳到 50 到 2000
    QString              strAddrPrefix;  // 20261031 ZJH 地址前缀，整数地址补上它再交给协议
    quint8               nUnitId = 1;    // 20261031 ZJH Modbus 单元号（RTU 下就是从站地址）
    bool                 bForceFc16 = false;                        // 20261031 ZJH 单字写也走 FC16
    int                  nRegisterSize = 512;                       // 20261031 ZJH 从站寄存器映像的字数
    AsciiTemplateOptions ascii;          // 20261031 ZJH ASCII 模板协议的外壳选项
    // 20260913 ZJH 串口参数。transport.type 为 "serial" 时才有意义；TCP 通道这一份留缺省不用
    SerialPortSettings   serial;
    // 20261110 ZJH MELSEC 板卡参数。transport.type 为 "melsecBoard" 时才有意义：通道号（151 = CC-Link IE 控制网第 1 块板卡）、
    // 目标站的网络号与站号（0 / 255 = 板卡本站）
    int                  nBoardChannel = 151;
    int                  nBoardNetwork = 1;
    int                  nBoardStation = 1;
    // 20261012 ZJH Q9a：文本协议的结束符（protocol 段的 terminator：CRLF / CR / LF）。protocol.type 为 "text" 时才有意义
    TextTerminator       eTextTerminator = TextTerminator::CrLf;
    // 20261005 ZJH BV 复刻 S-FRM-05：通道级键 reconnectIntervalMs。0 = 退避表 1/2/4/8/10 s；正数钳到 [100, 10000]，
    // 导入 BV 配置时填 1500（BV 心跳周期）
    int                  nReconnectIntervalMs = 0;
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
