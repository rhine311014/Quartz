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

// 20261031 ZJH JSON 字符串按 Latin-1 转成字节，不是字符串时用缺省值
QByteArray byteArrayFromJson(const QJsonValue& v, const QByteArray& fallback) {
    if (!v.isString()) return fallback;  // 20261031 ZJH 缺键或类型不对，用缺省值
    // 20260913 ZJH JSON 里写 "\r" 这类控制符要靠 JSON 自己的转义，这里按 Latin-1 取字节即可。
    // 起止符与结束符都是单字节控制码，不涉及多字节编码
    return v.toString().toLatin1();
}

QString byteArrayToJson(const QByteArray& b) { return QString::fromLatin1(b); }  // 20261031 ZJH 字节按 Latin-1 转回 JSON 字符串，与上面的读法对称

// 20261031 ZJH 解析 ASCII 模板的 protocol 段：起止符、分隔符与校验种类，校验认不出返回假
bool parseAscii(const QJsonObject& proto, AsciiTemplateOptions* pOut, QString* pErr, const QString& strName) {
    pOut->strStart = byteArrayFromJson(proto.value(QStringLiteral("start")), QByteArray());  // 20261031 ZJH 起始符，缺省空
    // 20261031 ZJH 结束符，缺省 CR
    pOut->strEnd   = byteArrayFromJson(proto.value(QStringLiteral("end")), QByteArrayLiteral("\r"));
    // 20261031 ZJH 分隔符，缺省逗号
    pOut->strSep   = byteArrayFromJson(proto.value(QStringLiteral("sep")), QByteArrayLiteral(","));
    // 20261031 ZJH 校验种类，缺省 none，大小写不论
    const QString strSum = proto.value(QStringLiteral("checksum")).toString(QStringLiteral("none")).toLower();
    if (strSum == QLatin1String("none")) {  // 20261031 ZJH 不加校验
        pOut->checksum = AsciiTemplateOptions::Checksum::None;  // 20261031 ZJH 记为不加校验
    } else if (strSum == QLatin1String("bcc")) {                // 20261031 ZJH BCC 异或校验
        pOut->checksum = AsciiTemplateOptions::Checksum::Bcc;   // 20261031 ZJH 记为 BCC
    } else if (strSum == QLatin1String("crc16")) {              // 20261031 ZJH CRC16 校验
        pOut->checksum = AsciiTemplateOptions::Checksum::Crc16;  // 20261031 ZJH 记为 CRC16
    } else {  // 20261031 ZJH 认不出的写法
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报校验种类不认识，带通道名与原写法
            *pErr = QCoreApplication::translate("CommConfig", "通道 %1：protocol.checksum 不认识「%2」，只接受 none / bcc / crc16")
                        .arg(strName, strSum);
        }
        return false;  // 20261031 ZJH 配置错
    }
    return true;       // 20261031 ZJH 解析成功
}

// 20261005 ZJH BV 复刻 P1-2：pcLinkBv 方言的 protocol 段。键：
//   terminator   "CR" | "CRLF"（大小写不论；BV 配置就是这两个字面量），缺省 "CR"
//   maxWords     单帧最多几个字，缺省 200，钳到 [1, 1000]
//   openLinkOnE1 读应答 E1 时先发 CR 开链路，缺省 false（只有串口 62 打开）
bool parsePcLinkBv(const QJsonObject& proto, KeyencePcLinkBvOptions* pOut, QString* pErr, const QString& strName) {
    const QString strTerm = proto.value(QStringLiteral("terminator")).toString(QStringLiteral("CR")).trimmed().toUpper();   // 结束符字面量
    if (strTerm == QLatin1String("CR")) {          // 只有回车
        pOut->bCrLf = false;                       // 20261031 ZJH 记为只有回车
    } else if (strTerm == QLatin1String("CRLF")) {  // 回车换行
        pOut->bCrLf = true;                        // 20261031 ZJH 记为回车换行
    } else {                                       // 20261005 ZJH 别的写法在装配期就拒：结束符错的现场表现是一直超时，比一句配置错难查
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报结束符不认识，带通道名与原写法
            *pErr = QCoreApplication::translate("CommConfig", "通道 %1：protocol.terminator 不认识「%2」，只接受 CR / CRLF")
                        .arg(strName, strTerm);
        }
        return false;  // 20261031 ZJH 配置错
    }
    // 20261005 ZJH 上限钳位而不是拒绝：BV 自己也只是 max(值, 2)，导入的数超过 KV 硬上限 1000 时取 1000
    pOut->nMaxWordsPerRequest = std::clamp(proto.value(QStringLiteral("maxWords")).toInt(200), 1, KeyencePcLinkBv::kMaxWordsHardLimit);
    pOut->bOpenLinkOnE1 = proto.value(QStringLiteral("openLinkOnE1")).toBool(false);   // 开链路开关
    return true;   // 解析成功
}

// 20261012 ZJH Q9a：文本协议的 protocol 段。键：terminator "CRLF" | "CR" | "LF"（大小写不论），缺省 "CRLF"。
// 传输只许 tcpClient / tcpServer：UDP 上一包未必一行、串口要另定字符超时，本切片不做——配了就在装配期点名拒，不留到现场一直超时
bool parseText(const QJsonObject& proto, const QString& strTransport, TextTerminator* pOut, QString* pErr, const QString& strName) {
    if (strTransport != QLatin1String("tcpClient") && strTransport != QLatin1String("tcpServer")) {  // 20261031 ZJH 文本协议只许 TCP 两种传输
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报传输类型不对，带通道名与收到的传输
            *pErr = QCoreApplication::translate("CommConfig", "通道 %1：文本协议（text）只走 tcpClient / tcpServer 传输，收到「%2」")
                        .arg(strName, strTransport);
        }
        return false;   // 20261012 ZJH 传输不对
    }
    const QString strTerm = proto.value(QStringLiteral("terminator")).toString(QStringLiteral("CRLF")).trimmed().toUpper();   // 20261012 ZJH 结束符字面量
    if (strTerm == QLatin1String("CRLF")) {        // 20261012 ZJH 回车换行（缺省）
        *pOut = TextTerminator::CrLf;              // 20261031 ZJH 记为回车换行
    } else if (strTerm == QLatin1String("CR")) {   // 20261012 ZJH 只有回车
        *pOut = TextTerminator::Cr;                // 20261031 ZJH 记为只有回车
    } else if (strTerm == QLatin1String("LF")) {   // 20261012 ZJH 只有换行
        *pOut = TextTerminator::Lf;                // 20261031 ZJH 记为只有换行
    } else {   // 20261012 ZJH 别的写法在装配期就拒：结束符错的现场表现是一直超时
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报结束符不认识，带通道名与原写法
            *pErr = QCoreApplication::translate("CommConfig", "通道 %1：protocol.terminator 不认识「%2」，文本协议只接受 CRLF / CR / LF")
                        .arg(strName, strTerm);
        }
        return false;  // 20261031 ZJH 配置错
    }
    return true;   // 20261012 ZJH 解析成功
}

}   // namespace

// 20261031 ZJH 解析方案 comm 段：逐条校验通道并填进 pOut，任一条坏就返回假并写明原因
bool CommConfig::fromJson(const QJsonObject& o, CommConfig* pOut, QString* pErr) {
    if (!pOut) return false;  // 20261031 ZJH 没有输出位置，不解析
    pOut->channels.clear();   // 20261031 ZJH 先清空，再逐条填

    // 20260913 ZJH 空段合法且通道表为空。这一条最要紧：绝大多数方案没有 comm 段，
    // 它们不能因此装配失败
    if (o.isEmpty()) return true;

    const QJsonValue vChannels = o.value(QStringLiteral("channels"));  // 20261031 ZJH 取通道数组
    if (vChannels.isUndefined() || vChannels.isNull()) return true;    // 20261031 ZJH 没有 channels 键或为 null：空表，合法
    if (!vChannels.isArray()) {  // 20261031 ZJH channels 不是数组
        // 20261031 ZJH 报 channels 必须是数组
        if (pErr) *pErr = QCoreApplication::translate("CommConfig", "comm.channels 必须是数组");
        return false;            // 20261031 ZJH 配置错
    }

    QSet<QString> seen;          // 20261031 ZJH 已出现过的通道名，查重用
    const QJsonArray arr = vChannels.toArray();  // 20261031 ZJH 通道数组
    for (int i = 0; i < arr.size(); ++i) {       // 20261031 ZJH 逐条解析通道
        if (!arr[i].isObject()) {                // 20261031 ZJH 数组元素不是对象
            // 20261031 ZJH 报第 i 项必须是对象
            if (pErr) *pErr = QCoreApplication::translate("CommConfig", "comm.channels[%1] 必须是对象").arg(i);
            return false;                        // 20261031 ZJH 配置错
        }
        const QJsonObject c = arr[i].toObject();  // 20261031 ZJH 这一条通道的 JSON 对象
        ChannelConfig cc;                        // 20261031 ZJH 这一条通道的强类型结果

        cc.strName = c.value(QStringLiteral("name")).toString().trimmed();  // 20261031 ZJH 通道名，去首尾空白
        if (cc.strName.isEmpty()) {              // 20261031 ZJH 缺名字
            // 20261031 ZJH 报第 i 项缺少 name
            if (pErr) *pErr = QCoreApplication::translate("CommConfig", "comm.channels[%1] 缺少 name").arg(i);
            return false;                        // 20261031 ZJH 配置错
        }
        if (seen.contains(cc.strName)) {         // 20261031 ZJH 名字与前面的重复
            // 20260913 ZJH 重名必须拦：算子按名字寻址，两条同名通道会让「写到哪一台」变成运气
            if (pErr) *pErr = QCoreApplication::translate("CommConfig", "通道 %1：名字重复").arg(cc.strName);
            return false;                        // 20261031 ZJH 配置错
        }
        seen.insert(cc.strName);                 // 20261031 ZJH 记下这个名字

        // 20261031 ZJH 形态，缺省 master，大小写不论
        const QString strKind = c.value(QStringLiteral("kind")).toString(QStringLiteral("master")).toLower();
        if (strKind == QLatin1String("master")) {  // 20261031 ZJH 主站
            cc.bSlave = false;                     // 20261031 ZJH 记为主站
        } else if (strKind == QLatin1String("slave")) {  // 20261031 ZJH 从站
            cc.bSlave = true;                      // 20261031 ZJH 记为从站
        } else {  // 20261031 ZJH 认不出的形态
            if (pErr) {  // 20261031 ZJH 调用方要原因时才写
                // 20261031 ZJH 报形态不认识，带通道名与原写法
                *pErr = QCoreApplication::translate("CommConfig", "通道 %1：kind 不认识「%2」，只接受 master / slave").arg(cc.strName, strKind);
            }
            return false;  // 20261031 ZJH 配置错
        }

        // ---- transport ----
        const QJsonObject tr = c.value(QStringLiteral("transport")).toObject();
        // 20261031 ZJH 传输类型，缺省按形态取：从站 tcpServer，主站 tcpClient
        cc.strTransport = tr.value(QStringLiteral("type"))
                              .toString(cc.bSlave ? QStringLiteral("tcpServer") : QStringLiteral("tcpClient"));
        // 20261005 ZJH BV 复刻 P1-2：白名单加 udp（BV 协议号 35 / 36）
        if (cc.strTransport != QLatin1String("tcpClient") && cc.strTransport != QLatin1String("tcpServer")
            && cc.strTransport != QLatin1String("serial") && cc.strTransport != QLatin1String("udp")) {
            if (pErr) {  // 20261031 ZJH 调用方要原因时才写
                // 20261031 ZJH 报传输类型不认识，列出可接受的四种
                *pErr = QCoreApplication::translate("CommConfig", "通道 %1：transport.type 不认识「%2」，只接受 "
                                       "tcpClient / tcpServer / serial / udp").arg(cc.strName, cc.strTransport);
            }
            return false;  // 20261031 ZJH 配置错
        }
        if (cc.bSlave && cc.strTransport != QLatin1String("tcpServer")) {  // 20261031 ZJH 从站只许监听式传输
            // 20260913 ZJH 从站是被动应答，必须监听。配成 tcpClient 或 serial 是概念错，不是可容忍的偏好
            if (pErr) {
                // 20261031 ZJH 报从站传输不对，带通道名与收到的传输
                *pErr = QCoreApplication::translate("CommConfig", "通道 %1：从站必须用 tcpServer 传输，收到「%2」")
                            .arg(cc.strName, cc.strTransport);
            }
            return false;  // 20261031 ZJH 配置错
        }

        // 20260913 ZJH 串口分支：参数与 TCP 完全不同（没有 host/port，换成端口名与八个通信参数），
        // 所以整段单独走，不与 TCP 混在一处判
        if (cc.strTransport == QLatin1String("serial")) {
            cc.serial.strPort = tr.value(QStringLiteral("port")).toString().trimmed();  // 20261031 ZJH 串口名，去首尾空白
            if (cc.serial.strPort.isEmpty()) {  // 20261031 ZJH 没填串口名
                if (pErr) {                     // 20261031 ZJH 调用方要原因时才写
                    // 20261031 ZJH 报串口名为空，提示要填串口名而不是数字端口
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：serial 传输的 transport.port 要填串口名（如 COM3），不是数字端口")
                                .arg(cc.strName);
                }
                return false;  // 20261031 ZJH 配置错
            }
            cc.serial.nBaudRate = tr.value(QStringLiteral("baudRate")).toInt(9600);  // 20261031 ZJH 波特率，缺省 9600
            if (cc.serial.nBaudRate <= 0) {  // 20261031 ZJH 波特率必须为正
                // 20261031 ZJH 报波特率非法，带通道名与原值
                if (pErr) *pErr = QCoreApplication::translate("CommConfig", "通道 %1：波特率 %2 非法").arg(cc.strName).arg(cc.serial.nBaudRate);
                return false;                // 20261031 ZJH 配置错
            }
            cc.serial.nDataBits = tr.value(QStringLiteral("dataBits")).toInt(8);  // 20261031 ZJH 数据位，缺省 8
            if (cc.serial.nDataBits < 5 || cc.serial.nDataBits > 8) {             // 20261031 ZJH 数据位只接受 5 到 8
                if (pErr) {  // 20261031 ZJH 调用方要原因时才写
                    // 20261031 ZJH 报数据位越界，带通道名与原值
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：数据位 %2 越界，只接受 5–8").arg(cc.strName).arg(cc.serial.nDataBits);
                }
                return false;  // 20261031 ZJH 配置错
            }
            // 20261031 ZJH 校验位文本，缺省 none
            cc.serial.strParity      = tr.value(QStringLiteral("parity")).toString(QStringLiteral("none"));
            // 20261031 ZJH 停止位文本，缺省 1
            cc.serial.strStopBits    = tr.value(QStringLiteral("stopBits")).toString(QStringLiteral("1"));
            // 20261031 ZJH 流控文本，缺省 none
            cc.serial.strFlowControl = tr.value(QStringLiteral("flowControl")).toString(QStringLiteral("none"));
            // 20260913 ZJH 三个字符串枚举在**装配期**就校验，不留到 open() 才发现。
            // 串口参数配错的现场表现是收到一堆乱码，比一句明确的配置错难查得多
            QSerialPort::Parity      parity{};
            QSerialPort::StopBits    stopBits{};  // 20261031 ZJH 停止位枚举，只用来校验写法
            QSerialPort::FlowControl flow{};      // 20261031 ZJH 流控枚举，只用来校验写法
            if (!SerialTransport::parityFromText(cc.serial.strParity, &parity)) {  // 20261031 ZJH 校验位写法认不出就拒
                if (pErr) {                       // 20261031 ZJH 调用方要原因时才写
                    // 20261031 ZJH 报校验位不认识，带通道名与原写法
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：校验位「%2」不认识，只接受 none / even / odd")
                                .arg(cc.strName, cc.serial.strParity);
                }
                return false;  // 20261031 ZJH 配置错
            }
            if (!SerialTransport::stopBitsFromText(cc.serial.strStopBits, &stopBits)) {  // 20261031 ZJH 停止位写法认不出就拒
                if (pErr) {    // 20261031 ZJH 调用方要原因时才写
                    // 20261031 ZJH 报停止位不认识，带通道名与原写法
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：停止位「%2」不认识，只接受 1 / 1.5 / 2")
                                .arg(cc.strName, cc.serial.strStopBits);
                }
                return false;  // 20261031 ZJH 配置错
            }
            if (!SerialTransport::flowControlFromText(cc.serial.strFlowControl, &flow)) {  // 20261031 ZJH 流控写法认不出就拒
                if (pErr) {    // 20261031 ZJH 调用方要原因时才写
                    // 20261031 ZJH 报流控不认识，带通道名与原写法
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：流控「%2」不认识，只接受 none / hardware / software")
                                .arg(cc.strName, cc.serial.strFlowControl);
                }
                return false;  // 20261031 ZJH 配置错
            }
        } else {               // 20261031 ZJH TCP 两种与 UDP：取主机与端口
            cc.strHost = tr.value(QStringLiteral("host")).toString().trimmed();  // 20261031 ZJH 对端主机，去首尾空白
            if (cc.strTransport == QLatin1String("tcpClient") && cc.strHost.isEmpty()) {  // 20261031 ZJH tcpClient 必须给出主机
                // 20261031 ZJH 报 tcpClient 缺少主机
                if (pErr) *pErr = QCoreApplication::translate("CommConfig", "通道 %1：tcpClient 传输缺少 transport.host").arg(cc.strName);
                return false;  // 20261031 ZJH 配置错
            }
            // 20261005 ZJH BV 复刻 P1-2：udp 与 tcpClient 一样是我方主动发往 PLC，必须给出对端主机
            if (cc.strTransport == QLatin1String("udp") && cc.strHost.isEmpty()) {
                // 20261031 ZJH 报 udp 缺少主机
                if (pErr) *pErr = QCoreApplication::translate("CommConfig", "通道 %1：udp 传输缺少 transport.host").arg(cc.strName);
                return false;  // 20261031 ZJH 配置错
            }
            const int nPort = tr.value(QStringLiteral("port")).toInt(-1);  // 20261031 ZJH 端口，缺键记 -1 以便下面拒掉
            // 20260913 ZJH 从站允许 0（让 OS 挑端口，用例要用）；主站必须给出真实端口
            const int nPortMin = cc.bSlave ? 0 : 1;
            if (nPort < nPortMin || nPort > 65535) {                       // 20261031 ZJH 端口越界
                if (pErr) {  // 20261031 ZJH 调用方要原因时才写
                    // 20261031 ZJH 报端口越界，带通道名、原值与下限
                    *pErr = QCoreApplication::translate("CommConfig", "通道 %1：transport.port 为 %2，应在 %3–65535")
                                .arg(cc.strName).arg(nPort).arg(nPortMin);
                }
                return false;  // 20261031 ZJH 配置错
            }
            cc.nPort = static_cast<quint16>(nPort);  // 20261031 ZJH 已确认在 16 位范围内
        }
        // 20260929 ZJH ③ 修复（P0-1）：上限 10000 → 2000，与请求超时、试跑自有池同口径——首连卡在 open 里的通道线程处理不了停机投递，
        // 超过 WorkerHost::stop 的 3000 就被强杀（旧句柄泄漏、同一台 PLC 双开，见 MasterChannel::stop 的置毒）
        cc.nConnectTimeoutMs = std::clamp(tr.value(QStringLiteral("connectTimeoutMs")).toInt(1000), 50, 2000);

        // ---- protocol ----
        const QJsonObject pr = c.value(QStringLiteral("protocol")).toObject();
        // 20261031 ZJH 协议类型，缺省 modbusTcp
        cc.strProtocol = pr.value(QStringLiteral("type")).toString(QStringLiteral("modbusTcp"));
        // 20261005 ZJH BV 复刻 P1-2：白名单加 pcLinkBv（基恩士上位链路 BV 口径）
        if (cc.strProtocol != QLatin1String("modbusTcp") && cc.strProtocol != QLatin1String("modbusRtu")
            && cc.strProtocol != QLatin1String("mc3e")
            && cc.strProtocol != QLatin1String("pcLink") && cc.strProtocol != QLatin1String("pcLinkBv")
            && cc.strProtocol != QLatin1String("ascii") && cc.strProtocol != QLatin1String("text")) {
            if (pErr) {  // 20261031 ZJH 调用方要原因时才写
                // 20261031 ZJH 报协议类型不认识，列出可接受的七种
                *pErr = QCoreApplication::translate("CommConfig", "通道 %1：protocol.type 不认识「%2」，只接受 "
                                       "modbusTcp / modbusRtu / mc3e / pcLink / pcLinkBv / ascii / text").arg(cc.strName, cc.strProtocol);
            }
            return false;  // 20261031 ZJH 配置错
        }
        if (cc.bSlave && cc.strProtocol != QLatin1String("modbusTcp")) {  // 20261031 ZJH 从站只支持 Modbus TCP
            // 20260913 ZJH 从站形态本切片只实现了 Modbus。明说比让它跑起来后不应答强
            if (pErr) {
                // 20261031 ZJH 报从站协议不对，带通道名与收到的协议
                *pErr = QCoreApplication::translate("CommConfig", "通道 %1：从站本切片只支持 modbusTcp 协议，收到「%2」")
                            .arg(cc.strName, cc.strProtocol);
            }
            return false;  // 20261031 ZJH 配置错
        }
        const int nUnit = pr.value(QStringLiteral("unitId")).toInt(1);  // 20261031 ZJH 单元号，缺省 1
        if (nUnit < 0 || nUnit > 255) {  // 20261031 ZJH 单元号只接受 0 到 255
            // 20261031 ZJH 报单元号越界，带通道名与原值
            if (pErr) *pErr = QCoreApplication::translate("CommConfig", "通道 %1：protocol.unitId 为 %2，应在 0–255").arg(cc.strName).arg(nUnit);
            return false;                // 20261031 ZJH 配置错
        }
        cc.nUnitId = static_cast<quint8>(nUnit);  // 20261031 ZJH 已确认在 8 位范围内
        cc.bForceFc16 = pr.value(QStringLiteral("forceFc16")).toBool(false);  // 20261031 ZJH 单字写是否也走 FC16，缺省否
        // 20261031 ZJH ASCII 模板协议：解析外壳选项，失败时 pErr 已写好
        if (cc.strProtocol == QLatin1String("ascii") && !parseAscii(pr, &cc.ascii, pErr, cc.strName)) {
            return false;  // 20261031 ZJH 配置错
        }
        // 20261005 ZJH BV 复刻 P1-2：pcLinkBv 的三个显式键（结束符、单帧上限、E1 开链路）
        if (cc.strProtocol == QLatin1String("pcLinkBv") && !parsePcLinkBv(pr, &cc.pcLinkBv, pErr, cc.strName)) {
            return false;  // 20261031 ZJH 配置错
        }
        // 20261012 ZJH Q9a：文本协议的传输与结束符（从站形态上面已经拒了：从站只支持 modbusTcp）
        if (cc.strProtocol == QLatin1String("text") && !parseText(pr, cc.strTransport, &cc.eTextTerminator, pErr, cc.strName)) {
            return false;  // 20261031 ZJH 配置错
        }

        // ---- 通道级 ----
        // 20260913 ZJH 上限 2000：必须小于 WorkerHost::stop 的 3000 缺省，
        // 否则一次卡住的请求能把停机拖成强制终止（MasterChannel 里也钳一次，两处都钳是有意的冗余）
        cc.nRequestTimeoutMs = std::clamp(c.value(QStringLiteral("requestTimeoutMs")).toInt(1000), 50, 2000);
        cc.strAddrPrefix = c.value(QStringLiteral("addrPrefix")).toString();              // 20261031 ZJH 地址前缀，缺省空
        // 20261031 ZJH 从站映像字数，缺省 512，钳到 1 到 65536
        cc.nRegisterSize = std::clamp(c.value(QStringLiteral("registerSize")).toInt(512), 1, 65536);
        // 20261005 ZJH BV 复刻 S-FRM-05：固定重连间隔。缺省 / 0 / 负数 = 用退避表（记 0）；正数钳到 [100, 10000]
        const int nReconnect = c.value(QStringLiteral("reconnectIntervalMs")).toInt(0);   // 配置原值
        cc.nReconnectIntervalMs = nReconnect > 0 ? std::clamp(nReconnect, 100, 10000) : 0;  // 20261031 ZJH 正数钳到 100 到 10000，其余记 0 用退避表
        // 20261005 ZJH BV 复刻 S-FRM-05（评审 R1/R2）：超时不断链。缺省 false = 原行为（超时即断链重连）
        cc.bKeepLinkOnTimeout = c.value(QStringLiteral("keepLinkOnTimeout")).toBool(false);

        // ---- 未知键留档 ----
        for (auto it = c.begin(); it != c.end(); ++it) {
            bool bConsumed = false;  // 20261031 ZJH 这个键是否已被上面显式消费
            for (const char* szKey : kConsumedTop) {  // 20261031 ZJH 与显式消费的键逐个比对
                if (it.key() == QLatin1String(szKey)) { bConsumed = true; break; }  // 20261031 ZJH 命中就标记并停止比对
            }
            if (!bConsumed) cc.extra.insert(it.key(), it.value());                  // 20261031 ZJH 没被消费的键原样留进 extra
        }

        pOut->channels.append(cc);  // 20261031 ZJH 这一条通道校验通过，收进通道表
    }
    return true;                    // 20261031 ZJH 全部通道解析成功
}

// 20261031 ZJH 写回 comm 段：先铺未知键，再按本结构写出已知键
QJsonObject CommConfig::toJson() const {
    QJsonArray arr;                // 20261031 ZJH 通道数组
    for (const ChannelConfig& c : channels) {  // 20261031 ZJH 逐条通道写出
        QJsonObject o = c.extra;   // 20260913 ZJH 先铺未知键，再用已知键覆盖，保证已知键以本结构为准

        QJsonObject tr;            // 20261031 ZJH transport 子对象
        tr.insert(QStringLiteral("type"), c.strTransport);  // 20261031 ZJH 传输类型
        if (c.strTransport == QLatin1String("serial")) {    // 20261031 ZJH 串口：写串口名与五个通信参数
            // 20260913 ZJH 串口的 port 是**串口名**（COM3），不是数字端口——与 TCP 复用同一个键名，
            // 类型不同。这是有意的：现场看配置时「port 填哪个口」是同一个心智概念
            tr.insert(QStringLiteral("port"), c.serial.strPort);
            tr.insert(QStringLiteral("baudRate"), c.serial.nBaudRate);  // 20261031 ZJH 波特率
            tr.insert(QStringLiteral("dataBits"), c.serial.nDataBits);  // 20261031 ZJH 数据位
            tr.insert(QStringLiteral("parity"), c.serial.strParity);    // 20261031 ZJH 校验位
            tr.insert(QStringLiteral("stopBits"), c.serial.strStopBits);  // 20261031 ZJH 停止位
            tr.insert(QStringLiteral("flowControl"), c.serial.strFlowControl);  // 20261031 ZJH 流控
        } else {  // 20261031 ZJH TCP 与 UDP：主机、端口、连接超时
            if (!c.strHost.isEmpty()) tr.insert(QStringLiteral("host"), c.strHost);  // 20261031 ZJH 主机为空（如从站）就不写
            tr.insert(QStringLiteral("port"), static_cast<int>(c.nPort));            // 20261031 ZJH 端口
            tr.insert(QStringLiteral("connectTimeoutMs"), c.nConnectTimeoutMs);      // 20261031 ZJH 连接超时
        }

        QJsonObject pr;  // 20261031 ZJH protocol 子对象
        pr.insert(QStringLiteral("type"), c.strProtocol);  // 20261031 ZJH 协议类型
        pr.insert(QStringLiteral("unitId"), static_cast<int>(c.nUnitId));  // 20261031 ZJH 单元号
        if (c.bForceFc16) pr.insert(QStringLiteral("forceFc16"), true);    // 20261031 ZJH 只在打开时写出
        if (c.strProtocol == QLatin1String("ascii")) {                     // 20261031 ZJH ASCII 模板：写外壳选项
            pr.insert(QStringLiteral("start"), byteArrayToJson(c.ascii.strStart));  // 20261031 ZJH 起始符
            pr.insert(QStringLiteral("end"),   byteArrayToJson(c.ascii.strEnd));    // 20261031 ZJH 结束符
            pr.insert(QStringLiteral("sep"),   byteArrayToJson(c.ascii.strSep));    // 20261031 ZJH 分隔符
            // 20261031 ZJH 校验种类枚举转回配置写法
            const char* szSum = c.ascii.checksum == AsciiTemplateOptions::Checksum::Bcc   ? "bcc"
                              : c.ascii.checksum == AsciiTemplateOptions::Checksum::Crc16 ? "crc16"
                                                                                          : "none";
            pr.insert(QStringLiteral("checksum"), QLatin1String(szSum));  // 20261031 ZJH 校验种类
        }
        if (c.strProtocol == QLatin1String("pcLinkBv")) {                 // 20261031 ZJH BV 口径基恩士：写三项方言选项
            // 20261005 ZJH BV 复刻 P1-2：三个键都写出（与 fromJson 的缺省值无关，读的人一眼看得见实际生效值）
            pr.insert(QStringLiteral("terminator"), c.pcLinkBv.bCrLf ? QStringLiteral("CRLF") : QStringLiteral("CR"));
            pr.insert(QStringLiteral("maxWords"), c.pcLinkBv.nMaxWordsPerRequest);  // 20261031 ZJH 单帧上限
            pr.insert(QStringLiteral("openLinkOnE1"), c.pcLinkBv.bOpenLinkOnE1);    // 20261031 ZJH E1 开链路开关
        }
        if (c.strProtocol == QLatin1String("text")) {  // 20261031 ZJH 文本协议：写结束符
            // 20261012 ZJH Q9a：结束符总写出（读的人一眼看得见实际生效值）
            const char* szTerm = c.eTextTerminator == TextTerminator::Cr   ? "CR"
                               : c.eTextTerminator == TextTerminator::Lf   ? "LF"
                                                                         : "CRLF";
            pr.insert(QStringLiteral("terminator"), QLatin1String(szTerm));  // 20261031 ZJH 结束符字面量
        }

        o.insert(QStringLiteral("name"), c.strName);  // 20261031 ZJH 通道名
        // 20261031 ZJH 形态：slave 或 master
        o.insert(QStringLiteral("kind"), c.bSlave ? QStringLiteral("slave") : QStringLiteral("master"));
        o.insert(QStringLiteral("transport"), tr);    // 20261031 ZJH 传输子对象
        o.insert(QStringLiteral("protocol"), pr);     // 20261031 ZJH 协议子对象
        o.insert(QStringLiteral("requestTimeoutMs"), c.nRequestTimeoutMs);  // 20261031 ZJH 请求超时
        if (!c.strAddrPrefix.isEmpty()) o.insert(QStringLiteral("addrPrefix"), c.strAddrPrefix);  // 20261031 ZJH 地址前缀为空就不写
        if (c.bSlave) o.insert(QStringLiteral("registerSize"), c.nRegisterSize);                  // 20261031 ZJH 只有从站写映像字数
        // 20261005 ZJH BV 复刻 S-FRM-05：只在配了固定间隔时写出——没配的老方案往返一次，输出与原来一字不差
        if (c.nReconnectIntervalMs > 0) o.insert(QStringLiteral("reconnectIntervalMs"), c.nReconnectIntervalMs);
        // 20261005 ZJH 评审 R1/R2：只在打开时写出——老方案往返一次，输出一字不差
        if (c.bKeepLinkOnTimeout) o.insert(QStringLiteral("keepLinkOnTimeout"), true);
        arr.append(o);  // 20261031 ZJH 这一条通道写完，收进数组
    }
    QJsonObject out;    // 20261031 ZJH 整个 comm 段
    out.insert(QStringLiteral("channels"), arr);  // 20261031 ZJH 通道数组
    return out;         // 20261031 ZJH 返回 comm 段
}

}   // namespace quartz::comm
