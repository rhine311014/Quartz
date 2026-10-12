// 20260913 ZJH M4-P4 Task12：方案 comm 段解析实现
#include "CommConfig.h"
#include <QJsonArray>
#include <QSet>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {

// 20260913 ZJH 这些键在 fromJson 里被显式消费；toJson 会重新写出它们，
// 所以存进 extra 的只该是**它们之外**的键，否则往返一次会出现重复
// 20261005 ZJH BV 复刻 P1-2：加 reconnectIntervalMs、keepLinkOnTimeout（通道级）
const char* const kConsumedTop[] = {"name", "kind", "transport", "protocol",
                                    "requestTimeoutMs", "addrPrefix", "registerSize", "reconnectIntervalMs",
                                    "keepLinkOnTimeout"};

QByteArray byteArrayFromJson(const QJsonValue& v, const QByteArray& fallback) {
    if (!v.isString()) return fallback;
    // 20260913 ZJH JSON 里写 "\r" 这类控制符要靠 JSON 自己的转义，这里按 Latin-1 取字节即可。
    // 起止符与结束符都是单字节控制码，不涉及多字节编码
    return v.toString().toLatin1();
}

QString byteArrayToJson(const QByteArray& b) { return QString::fromLatin1(b); }

bool parseAscii(const QJsonObject& proto, AsciiTemplateOptions* pOut, QString* pErr, const QString& strName) {
    pOut->strStart = byteArrayFromJson(proto.value(QStringLiteral("start")), QByteArray());
    pOut->strEnd   = byteArrayFromJson(proto.value(QStringLiteral("end")), QByteArrayLiteral("\r"));
    pOut->strSep   = byteArrayFromJson(proto.value(QStringLiteral("sep")), QByteArrayLiteral(","));
    const QString strSum = proto.value(QStringLiteral("checksum")).toString(QStringLiteral("none")).toLower();
    if (strSum == QLatin1String("none")) {
        pOut->checksum = AsciiTemplateOptions::Checksum::None;
    } else if (strSum == QLatin1String("bcc")) {
        pOut->checksum = AsciiTemplateOptions::Checksum::Bcc;
    } else if (strSum == QLatin1String("crc16")) {
        pOut->checksum = AsciiTemplateOptions::Checksum::Crc16;
    } else {
        if (pErr) {
            *pErr = QCoreApplication::translate("CommConfig", "通道 %1：protocol.checksum 不认识「%2」，只接受 none / bcc / crc16")
                        .arg(strName, strSum);
        }
        return false;
    }
    return true;
}

// 20261005 ZJH BV 复刻 P1-2：pcLinkBv 方言的 protocol 段。键：
//   terminator   "CR" | "CRLF"（大小写不论；BV 配置就是这两个字面量），缺省 "CR"
//   maxWords     单帧最多几个字，缺省 200，钳到 [1, 1000]
//   openLinkOnE1 读应答 E1 时先发 CR 开链路，缺省 false（只有串口 62 打开）
bool parsePcLinkBv(const QJsonObject& proto, KeyencePcLinkBvOptions* pOut, QString* pErr, const QString& strName) {
    const QString strTerm = proto.value(QStringLiteral("terminator")).toString(QStringLiteral("CR")).trimmed().toUpper();   // 结束符字面量
    if (strTerm == QLatin1String("CR")) {          // 只有回车
        pOut->bCrLf = false;
    } else if (strTerm == QLatin1String("CRLF")) { // 回车换行
        pOut->bCrLf = true;
    } else {                                       // 20261005 ZJH 别的写法在装配期就拒：结束符错的现场表现是一直超时，比一句配置错难查
        if (pErr) {
            *pErr = QCoreApplication::translate("CommConfig", "通道 %1：protocol.terminator 不认识「%2」，只接受 CR / CRLF")
                        .arg(strName, strTerm);
        }
        return false;
    }
    // 20261005 ZJH 上限钳位而不是拒绝：BV 自己也只是 max(值, 2)，导入的数超过 KV 硬上限 1000 时取 1000
    pOut->nMaxWordsPerRequest = std::clamp(proto.value(QStringLiteral("maxWords")).toInt(200), 1, KeyencePcLinkBv::kMaxWordsHardLimit);
    pOut->bOpenLinkOnE1 = proto.value(QStringLiteral("openLinkOnE1")).toBool(false);   // 开链路开关
    return true;   // 解析成功
}

// 20261012 ZJH Q9a：文本协议的 protocol 段。键：terminator "CRLF" | "CR" | "LF"（大小写不论），缺省 "CRLF"。
// 传输只许 tcpClient / tcpServer：UDP 上一包未必一行、串口要另定字符超时，本切片不做——配了就在装配期点名拒，不留到现场一直超时
bool parseText(const QJsonObject& proto, const QString& strTransport, TextTerminator* pOut, QString* pErr, const QString& strName) {
    if (strTransport != QLatin1String("tcpClient") && strTransport != QLatin1String("tcpServer")) {
        if (pErr) {
            *pErr = QCoreApplication::translate("CommConfig", "通道 %1：文本协议（text）只走 tcpClient / tcpServer 传输，收到「%2」")
                        .arg(strName, strTransport);
        }
        return false;   // 20261012 ZJH 传输不对
    }
    const QString strTerm = proto.value(QStringLiteral("terminator")).toString(QStringLiteral("CRLF")).trimmed().toUpper();   // 20261012 ZJH 结束符字面量
    if (strTerm == QLatin1String("CRLF")) {        // 20261012 ZJH 回车换行（缺省）
        *pOut = TextTerminator::CrLf;
    } else if (strTerm == QLatin1String("CR")) {   // 20261012 ZJH 只有回车
        *pOut = TextTerminator::Cr;
    } else if (strTerm == QLatin1String("LF")) {   // 20261012 ZJH 只有换行
        *pOut = TextTerminator::Lf;
    } else {   // 20261012 ZJH 别的写法在装配期就拒：结束符错的现场表现是一直超时
        if (pErr) {
            *pErr = QCoreApplication::translate("CommConfig", "通道 %1：protocol.terminator 不认识「%2」，文本协议只接受 CRLF / CR / LF")
                        .arg(strName, strTerm);
        }
        return false;
    }
    return true;   // 20261012 ZJH 解析成功
}

}   // namespace

bool CommConfig::fromJson(const QJsonObject& o, CommConfig* pOut, QString* pErr) {
    if (!pOut) return false;
    pOut->channels.clear();

    // 20260913 ZJH 空段合法且通道表为空。这一条最要紧：绝大多数方案没有 comm 段，
    // 它们不能因此装配失败
    if (o.isEmpty()) return true;

    const QJsonValue vChannels = o.value(QStringLiteral("channels"));
    if (vChannels.isUndefined() || vChannels.isNull()) return true;
    if (!vChannels.isArray()) {
        if (pErr) *pErr = QCoreApplication::translate("CommConfig", "comm.channels 必须是数组");
        return false;
    }

    QSet<QString> seen;
    const QJsonArray arr = vChannels.toArray();
    for (int i = 0; i < arr.size(); ++i) {
        if (!arr[i].isObject()) {
            if (pErr) *pErr = QCoreApplication::translate("CommConfig", "comm.channels[%1] 必须是对象").arg(i);
            return false;
        }
        const QJsonObject c = arr[i].toObject();
        ChannelConfig cc;

        cc.strName = c.value(QStringLiteral("name")).toString().trimmed();
        if (cc.strName.isEmpty()) {
            if (pErr) *pErr = QCoreApplication::translate("CommConfig", "comm.channels[%1] 缺少 name").arg(i);
            return false;
        }
        if (seen.contains(cc.strName)) {
            // 20260913 ZJH 重名必须拦：算子按名字寻址，两条同名通道会让「写到哪一台」变成运气
            if (pErr) *pErr = QCoreApplication::translate("CommConfig", "通道 %1：名字重复").arg(cc.strName);
            return false;
        }
        seen.insert(cc.strName);

        const QString strKind = c.value(QStringLiteral("kind")).toString(QStringLiteral("master")).toLower();
        if (strKind == QLatin1String("master")) {
            cc.bSlave = false;
        } else if (strKind == QLatin1String("slave")) {
            cc.bSlave = true;
        } else {
            if (pErr) {
                *pErr = QCoreApplication::translate("CommConfig", "通道 %1：kind 不认识「%2」，只接受 master / slave").arg(cc.strName, strKind);
            }
            return false;
        }

        // ---- transport ----
        const QJsonObject tr = c.value(QStringLiteral("transport")).toObject();
        cc.strTransport = tr.value(QStringLiteral("type"))
                              .toString(cc.bSlave ? QStringLiteral("tcpServer") : QStringLiteral("tcpClient"));
        // 20261005 ZJH BV 复刻 P1-2：白名单加 udp（BV 协议号 35 / 36）
        if (cc.strTransport != QLatin1String("tcpClient") && cc.strTransport != QLatin1String("tcpServer")
            && cc.strTransport != QLatin1String("serial") && cc.strTransport != QLatin1String("udp")) {
            if (pErr) {
                *pErr = QCoreApplication::translate("CommConfig", "通道 %1：transport.type 不认识「%2」，只接受 "
                                       "tcpClient / tcpServer / serial / udp").arg(cc.strName, cc.strTransport);
            }
            return false;
        }
        if (cc.bSlave && cc.strTransport != QLatin1String("tcpServer")) {
            // 20260913 ZJH 从站是被动应答，必须监听。配成 tcpClient 或 serial 是概念错，不是可容忍的偏好
            if (pErr) {
                *pErr = QCoreApplication::translate("CommConfig", "通道 %1：从站必须用 tcpServer 传输，收到「%2」")
                            .arg(cc.strName, cc.strTransport);
            }
            return false;
        }

        // 20260913 ZJH 串口分支：参数与 TCP 完全不同（没有 host/port，换成端口名与八个通信参数），
        // 所以整段单独走，不与 TCP 混在一处判
        if (cc.strTransport == QLatin1String("serial")) {
            cc.serial.strPort = tr.value(QStringLiteral("port")).toString().trimmed();
            if (cc.serial.strPort.isEmpty()) {
                if (pErr) {
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：serial 传输的 transport.port 要填串口名（如 COM3），不是数字端口")
                                .arg(cc.strName);
                }
                return false;
            }
            cc.serial.nBaudRate = tr.value(QStringLiteral("baudRate")).toInt(9600);
            if (cc.serial.nBaudRate <= 0) {
                if (pErr) *pErr = QCoreApplication::translate("CommConfig", "通道 %1：波特率 %2 非法").arg(cc.strName).arg(cc.serial.nBaudRate);
                return false;
            }
            cc.serial.nDataBits = tr.value(QStringLiteral("dataBits")).toInt(8);
            if (cc.serial.nDataBits < 5 || cc.serial.nDataBits > 8) {
                if (pErr) {
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：数据位 %2 越界，只接受 5–8").arg(cc.strName).arg(cc.serial.nDataBits);
                }
                return false;
            }
            cc.serial.strParity      = tr.value(QStringLiteral("parity")).toString(QStringLiteral("none"));
            cc.serial.strStopBits    = tr.value(QStringLiteral("stopBits")).toString(QStringLiteral("1"));
            cc.serial.strFlowControl = tr.value(QStringLiteral("flowControl")).toString(QStringLiteral("none"));
            // 20260913 ZJH 三个字符串枚举在**装配期**就校验，不留到 open() 才发现。
            // 串口参数配错的现场表现是收到一堆乱码，比一句明确的配置错难查得多
            QSerialPort::Parity      parity{};
            QSerialPort::StopBits    stopBits{};
            QSerialPort::FlowControl flow{};
            if (!SerialTransport::parityFromText(cc.serial.strParity, &parity)) {
                if (pErr) {
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：校验位「%2」不认识，只接受 none / even / odd")
                                .arg(cc.strName, cc.serial.strParity);
                }
                return false;
            }
            if (!SerialTransport::stopBitsFromText(cc.serial.strStopBits, &stopBits)) {
                if (pErr) {
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：停止位「%2」不认识，只接受 1 / 1.5 / 2")
                                .arg(cc.strName, cc.serial.strStopBits);
                }
                return false;
            }
            if (!SerialTransport::flowControlFromText(cc.serial.strFlowControl, &flow)) {
                if (pErr) {
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：流控「%2」不认识，只接受 none / hardware / software")
                                .arg(cc.strName, cc.serial.strFlowControl);
                }
                return false;
            }
        } else {
            cc.strHost = tr.value(QStringLiteral("host")).toString().trimmed();
            if (cc.strTransport == QLatin1String("tcpClient") && cc.strHost.isEmpty()) {
                if (pErr) *pErr = QCoreApplication::translate("CommConfig", "通道 %1：tcpClient 传输缺少 transport.host").arg(cc.strName);
                return false;
            }
            // 20261005 ZJH BV 复刻 P1-2：udp 与 tcpClient 一样是我方主动发往 PLC，必须给出对端主机
            if (cc.strTransport == QLatin1String("udp") && cc.strHost.isEmpty()) {
                if (pErr) *pErr = QCoreApplication::translate("CommConfig", "通道 %1：udp 传输缺少 transport.host").arg(cc.strName);
                return false;
            }
            const int nPort = tr.value(QStringLiteral("port")).toInt(-1);
            // 20260913 ZJH 从站允许 0（让 OS 挑端口，用例要用）；主站必须给出真实端口
            const int nPortMin = cc.bSlave ? 0 : 1;
            if (nPort < nPortMin || nPort > 65535) {
                if (pErr) {
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：transport.port 为 %2，应在 %3–65535")
                                .arg(cc.strName).arg(nPort).arg(nPortMin);
                }
                return false;
            }
            cc.nPort = static_cast<quint16>(nPort);
        }
        // 20260929 ZJH ③ 修复（P0-1）：上限 10000 → 2000，与请求超时、试跑自有池同口径——首连卡在 open 里的通道线程处理不了停机投递，
        // 超过 WorkerHost::stop 的 3000 就被强杀（旧句柄泄漏、同一台 PLC 双开，见 MasterChannel::stop 的置毒）
        cc.nConnectTimeoutMs = std::clamp(tr.value(QStringLiteral("connectTimeoutMs")).toInt(1000), 50, 2000);

        // ---- protocol ----
        const QJsonObject pr = c.value(QStringLiteral("protocol")).toObject();
        cc.strProtocol = pr.value(QStringLiteral("type")).toString(QStringLiteral("modbusTcp"));
        // 20261005 ZJH BV 复刻 P1-2：白名单加 pcLinkBv（基恩士上位链路 BV 口径）
        if (cc.strProtocol != QLatin1String("modbusTcp") && cc.strProtocol != QLatin1String("modbusRtu")
            && cc.strProtocol != QLatin1String("mc3e")
            && cc.strProtocol != QLatin1String("pcLink") && cc.strProtocol != QLatin1String("pcLinkBv")
            && cc.strProtocol != QLatin1String("ascii") && cc.strProtocol != QLatin1String("text")) {
            if (pErr) {
                *pErr = QCoreApplication::translate("CommConfig", "通道 %1：protocol.type 不认识「%2」，只接受 "
                                       "modbusTcp / modbusRtu / mc3e / pcLink / pcLinkBv / ascii / text").arg(cc.strName, cc.strProtocol);
            }
            return false;
        }
        if (cc.bSlave && cc.strProtocol != QLatin1String("modbusTcp")) {
            // 20260913 ZJH 从站形态本切片只实现了 Modbus。明说比让它跑起来后不应答强
            if (pErr) {
                *pErr = QCoreApplication::translate("CommConfig", "通道 %1：从站本切片只支持 modbusTcp 协议，收到「%2」")
                            .arg(cc.strName, cc.strProtocol);
            }
            return false;
        }
        const int nUnit = pr.value(QStringLiteral("unitId")).toInt(1);
        if (nUnit < 0 || nUnit > 255) {
            if (pErr) *pErr = QCoreApplication::translate("CommConfig", "通道 %1：protocol.unitId 为 %2，应在 0–255").arg(cc.strName).arg(nUnit);
            return false;
        }
        cc.nUnitId = static_cast<quint8>(nUnit);
        cc.bForceFc16 = pr.value(QStringLiteral("forceFc16")).toBool(false);
        if (cc.strProtocol == QLatin1String("ascii") && !parseAscii(pr, &cc.ascii, pErr, cc.strName)) {
            return false;
        }
        // 20261005 ZJH BV 复刻 P1-2：pcLinkBv 的三个显式键（结束符、单帧上限、E1 开链路）
        if (cc.strProtocol == QLatin1String("pcLinkBv") && !parsePcLinkBv(pr, &cc.pcLinkBv, pErr, cc.strName)) {
            return false;
        }
        // 20261012 ZJH Q9a：文本协议的传输与结束符（从站形态上面已经拒了：从站只支持 modbusTcp）
        if (cc.strProtocol == QLatin1String("text") && !parseText(pr, cc.strTransport, &cc.eTextTerminator, pErr, cc.strName)) {
            return false;
        }

        // ---- 通道级 ----
        // 20260913 ZJH 上限 2000：必须小于 WorkerHost::stop 的 3000 缺省，
        // 否则一次卡住的请求能把停机拖成强制终止（MasterChannel 里也钳一次，两处都钳是有意的冗余）
        cc.nRequestTimeoutMs = std::clamp(c.value(QStringLiteral("requestTimeoutMs")).toInt(1000), 50, 2000);
        cc.strAddrPrefix = c.value(QStringLiteral("addrPrefix")).toString();
        cc.nRegisterSize = std::clamp(c.value(QStringLiteral("registerSize")).toInt(512), 1, 65536);
        // 20261005 ZJH BV 复刻 S-FRM-05：固定重连间隔。缺省 / 0 / 负数 = 用退避表（记 0）；正数钳到 [100, 10000]
        const int nReconnect = c.value(QStringLiteral("reconnectIntervalMs")).toInt(0);   // 配置原值
        cc.nReconnectIntervalMs = nReconnect > 0 ? std::clamp(nReconnect, 100, 10000) : 0;
        // 20261005 ZJH BV 复刻 S-FRM-05（评审 R1/R2）：超时不断链。缺省 false = 原行为（超时即断链重连）
        cc.bKeepLinkOnTimeout = c.value(QStringLiteral("keepLinkOnTimeout")).toBool(false);

        // ---- 未知键留档 ----
        for (auto it = c.begin(); it != c.end(); ++it) {
            bool bConsumed = false;
            for (const char* szKey : kConsumedTop) {
                if (it.key() == QLatin1String(szKey)) { bConsumed = true; break; }
            }
            if (!bConsumed) cc.extra.insert(it.key(), it.value());
        }

        pOut->channels.append(cc);
    }
    return true;
}

QJsonObject CommConfig::toJson() const {
    QJsonArray arr;
    for (const ChannelConfig& c : channels) {
        QJsonObject o = c.extra;   // 20260913 ZJH 先铺未知键，再用已知键覆盖，保证已知键以本结构为准

        QJsonObject tr;
        tr.insert(QStringLiteral("type"), c.strTransport);
        if (c.strTransport == QLatin1String("serial")) {
            // 20260913 ZJH 串口的 port 是**串口名**（COM3），不是数字端口——与 TCP 复用同一个键名，
            // 类型不同。这是有意的：现场看配置时「port 填哪个口」是同一个心智概念
            tr.insert(QStringLiteral("port"), c.serial.strPort);
            tr.insert(QStringLiteral("baudRate"), c.serial.nBaudRate);
            tr.insert(QStringLiteral("dataBits"), c.serial.nDataBits);
            tr.insert(QStringLiteral("parity"), c.serial.strParity);
            tr.insert(QStringLiteral("stopBits"), c.serial.strStopBits);
            tr.insert(QStringLiteral("flowControl"), c.serial.strFlowControl);
        } else {
            if (!c.strHost.isEmpty()) tr.insert(QStringLiteral("host"), c.strHost);
            tr.insert(QStringLiteral("port"), static_cast<int>(c.nPort));
            tr.insert(QStringLiteral("connectTimeoutMs"), c.nConnectTimeoutMs);
        }

        QJsonObject pr;
        pr.insert(QStringLiteral("type"), c.strProtocol);
        pr.insert(QStringLiteral("unitId"), static_cast<int>(c.nUnitId));
        if (c.bForceFc16) pr.insert(QStringLiteral("forceFc16"), true);
        if (c.strProtocol == QLatin1String("ascii")) {
            pr.insert(QStringLiteral("start"), byteArrayToJson(c.ascii.strStart));
            pr.insert(QStringLiteral("end"),   byteArrayToJson(c.ascii.strEnd));
            pr.insert(QStringLiteral("sep"),   byteArrayToJson(c.ascii.strSep));
            const char* szSum = c.ascii.checksum == AsciiTemplateOptions::Checksum::Bcc   ? "bcc"
                              : c.ascii.checksum == AsciiTemplateOptions::Checksum::Crc16 ? "crc16"
                                                                                          : "none";
            pr.insert(QStringLiteral("checksum"), QLatin1String(szSum));
        }
        if (c.strProtocol == QLatin1String("pcLinkBv")) {
            // 20261005 ZJH BV 复刻 P1-2：三个键都写出（与 fromJson 的缺省值无关，读的人一眼看得见实际生效值）
            pr.insert(QStringLiteral("terminator"), c.pcLinkBv.bCrLf ? QStringLiteral("CRLF") : QStringLiteral("CR"));
            pr.insert(QStringLiteral("maxWords"), c.pcLinkBv.nMaxWordsPerRequest);
            pr.insert(QStringLiteral("openLinkOnE1"), c.pcLinkBv.bOpenLinkOnE1);
        }
        if (c.strProtocol == QLatin1String("text")) {
            // 20261012 ZJH Q9a：结束符总写出（读的人一眼看得见实际生效值）
            const char* szTerm = c.eTextTerminator == TextTerminator::Cr   ? "CR"
                               : c.eTextTerminator == TextTerminator::Lf   ? "LF"
                                                                         : "CRLF";
            pr.insert(QStringLiteral("terminator"), QLatin1String(szTerm));
        }

        o.insert(QStringLiteral("name"), c.strName);
        o.insert(QStringLiteral("kind"), c.bSlave ? QStringLiteral("slave") : QStringLiteral("master"));
        o.insert(QStringLiteral("transport"), tr);
        o.insert(QStringLiteral("protocol"), pr);
        o.insert(QStringLiteral("requestTimeoutMs"), c.nRequestTimeoutMs);
        if (!c.strAddrPrefix.isEmpty()) o.insert(QStringLiteral("addrPrefix"), c.strAddrPrefix);
        if (c.bSlave) o.insert(QStringLiteral("registerSize"), c.nRegisterSize);
        // 20261005 ZJH BV 复刻 S-FRM-05：只在配了固定间隔时写出——没配的老方案往返一次，输出与原来一字不差
        if (c.nReconnectIntervalMs > 0) o.insert(QStringLiteral("reconnectIntervalMs"), c.nReconnectIntervalMs);
        // 20261005 ZJH 评审 R1/R2：只在打开时写出——老方案往返一次，输出一字不差
        if (c.bKeepLinkOnTimeout) o.insert(QStringLiteral("keepLinkOnTimeout"), true);
        arr.append(o);
    }
    QJsonObject out;
    out.insert(QStringLiteral("channels"), arr);
    return out;
}

}   // namespace quartz::comm
