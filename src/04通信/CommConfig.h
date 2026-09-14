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
//       "registerSize": 512 }
//   ]
// }
#include "SerialTransport.h"   // 20260913 ZJH SerialPortSettings 按值持有
#include "协议/AsciiTemplate.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace quartz::comm {

struct ChannelConfig {
    QString              strName;
    bool                 bSlave = false;                          // kind: "master" | "slave"
    QString              strTransport = QStringLiteral("tcpClient");   // "tcpClient" | "tcpServer"
    QString              strHost;
    quint16              nPort = 0;
    int                  nConnectTimeoutMs = 1000;
    QString              strProtocol = QStringLiteral("modbusTcp"); // modbusTcp | modbusRtu | mc3e | pcLink | ascii
    int                  nRequestTimeoutMs = 1000;
    QString              strAddrPrefix;
    quint8               nUnitId = 1;
    bool                 bForceFc16 = false;
    int                  nRegisterSize = 512;
    AsciiTemplateOptions ascii;
    // 20260913 ZJH 串口参数。transport.type 为 "serial" 时才有意义；TCP 通道这一份留缺省不用
    SerialPortSettings   serial;
    // 20260913 ZJH 未知键原样保留，与方案其余部分的前向兼容规则一致：
    // 老版本软件打开新版本方案不该丢配置
    QJsonObject          extra;
};

struct CommConfig {
    QVector<ChannelConfig> channels;

    static bool fromJson(const QJsonObject& o, CommConfig* pOut, QString* pErr);
    QJsonObject toJson() const;
};

}   // namespace quartz::comm
