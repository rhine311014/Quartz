// 20261101 ZJH P2 PLC 读 / 写在工具面板上的纯逻辑（见头文件）
#include "PlcEdit.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonValue>
#include <QSet>

namespace quartz::ui {

// 20261101 ZJH 是不是 PLC 读 / 写
bool isPlcTool(const QString& strType) {
    return strType == QLatin1String(kPlcWriteType) || strType == QLatin1String(kPlcReadType);   // 20261101 ZJH 两个类型名之一
}

// 20261101 ZJH P2 追加：是不是发送结果
bool isSendTool(const QString& strType) {
    return strType == QLatin1String(kSendResultType);   // 20261101 ZJH 类型名
}

// 20261101 ZJH P2 追加：「发送结果」能发报文的通道（ASCII 模板 / 文本协议；只读名字与协议类型两个键，同 plcWordChannels）
QStringList sendChannels(const QJsonObject& comm) {
    QStringList lst;   // 20261101 ZJH 交回
    // 20261101 ZJH 逐条看协议
    for (const QJsonValue& v : comm.value(QStringLiteral("channels")).toArray()) {
        const QJsonObject o = v.toObject();                                                  // 20261101 ZJH 一条通道
        const QString strName = o.value(QStringLiteral("name")).toString().trimmed();        // 20261101 ZJH 通道名（去首尾空白）
        if (strName.isEmpty()) continue;                                                     // 20261101 ZJH 空名跳过
        // 20261101 ZJH 协议类型，缺省同 CommConfig（modbusTcp：不算）
        const QString strType = o.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString(QStringLiteral("modbusTcp"));
        if (strType == QLatin1String("ascii") || strType == QLatin1String("text")) lst << strName;   // 20261101 ZJH 只收发报文的两种（这两种只许主站，从站已在装配期拒）
    }
    return lst;   // 20261101 ZJH 交回
}

// 20261101 ZJH 方案 comm 段里能读写寄存器的通道名（口径同 10应用 asmWordChannels）
QStringList plcWordChannels(const QJsonObject& comm) {
    QStringList lst;   // 20261101 ZJH 交回
    // 20261101 ZJH comm 段的形状由 04通信/CommConfig 定（{"channels":[{"name", "protocol":{"type"}}]}）；09 只读这两个键，逐条看协议
    for (const QJsonValue& v : comm.value(QStringLiteral("channels")).toArray()) {
        const QJsonObject o = v.toObject();                                                  // 20261101 ZJH 一条通道
        const QString strName = o.value(QStringLiteral("name")).toString().trimmed();        // 20261101 ZJH 通道名（CommConfig 同样去首尾空白）
        if (strName.isEmpty()) continue;                                                     // 20261101 ZJH 空名跳过
        // 20261101 ZJH 协议类型，缺省同 CommConfig（modbusTcp）
        const QString strType = o.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString(QStringLiteral("modbusTcp"));
        if (strType == QLatin1String("ascii") || strType == QLatin1String("text")) continue;   // 20261101 ZJH ASCII 模板 / 文本协议只收发文本，不能读写寄存器
        lst << strName;   // 20261101 ZJH 收进候选
    }
    return lst;   // 20261101 ZJH 交回通道名表
}

// 20261101 ZJH 通道格上写的字
QString plcChannelShown(const QString& strValue, const QStringList& lstChannels) {
    if (strValue.trimmed().isEmpty()) return QCoreApplication::translate("quartz::ui::PlcEdit", "点这里选");   // 20261101 ZJH 没选：直说怎么做
    if (lstChannels.contains(strValue.trimmed())) return strValue.trimmed();                                   // 20261101 ZJH 方案里有：写名字
    // 20261101 ZJH 老方案手填的、方案里没有：照样写名字并标出来（运行会报「不在方案里」）
    return QCoreApplication::translate("quartz::ui::PlcEdit", "%1（方案里没有这个通道）").arg(strValue.trimmed());
}

// 20261101 ZJH 一段地址的写法
QString plcAddrText(int nStart, int nWords) {
    if (nWords <= 1) return QCoreApplication::translate("quartz::ui::PlcEdit", "D%1").arg(nStart);   // 20261101 ZJH 一个字：只写起点
    return QCoreApplication::translate("quartz::ui::PlcEdit", "D%1–D%2").arg(nStart).arg(nStart + nWords - 1);   // 20261101 ZJH 多个字：起–止
}

// 20261101 ZJH 分配表摘要（工作区那一格、「+」菜单右列都用它，界面上不露 JSON）
QString plcRowsSummary(const QString& strRowsJson, int nStart) {
    QVector<abi::PlcRowSpec> vecRows;   // 20261101 ZJH 读出来的表
    // 20261101 ZJH 读不了（手改坏了）：不露原文，说点这里重选
    if (!abi::plcRowsFromJson(strRowsJson, &vecRows)) return QCoreApplication::translate("quartz::ui::PlcEdit", "分配表读不了：点这里重新选要写的结果");
    if (vecRows.isEmpty()) return QCoreApplication::translate("quartz::ui::PlcEdit", "点这里选要写的结果");   // 20261101 ZJH 空表：说怎么做
    // 20261101 ZJH 有内容：几项、从哪个地址到哪个地址
    return QCoreApplication::translate("quartz::ui::PlcEdit", "%1 项 · %2").arg(vecRows.size()).arg(plcAddrText(nStart, abi::plcRowsWordCount(vecRows)));
}

// 20261101 ZJH 格式的取值（表格下拉的顺序）
QStringList plcFormats() {
    // 20261101 ZJH 先 16 位后 32 位，有符号在前（现场最常用的是 32 位整数）
    return {QStringLiteral("s16"), QStringLiteral("u16"), QStringLiteral("s32"), QStringLiteral("u32"), QStringLiteral("f32")};
}

// 20261101 ZJH 格式的中文说明
QString plcFormatText(const QString& strFormat) {
    if (strFormat == QLatin1String("u16")) return QCoreApplication::translate("quartz::ui::PlcEdit", "16 位无符号整数");   // 20261101 ZJH 一个字、不带符号
    if (strFormat == QLatin1String("s16")) return QCoreApplication::translate("quartz::ui::PlcEdit", "16 位整数");         // 20261101 ZJH 一个字、带符号
    if (strFormat == QLatin1String("u32")) return QCoreApplication::translate("quartz::ui::PlcEdit", "32 位无符号整数");   // 20261101 ZJH 两个字、不带符号
    if (strFormat == QLatin1String("s32")) return QCoreApplication::translate("quartz::ui::PlcEdit", "32 位整数");         // 20261101 ZJH 两个字、带符号
    if (strFormat == QLatin1String("f32")) return QCoreApplication::translate("quartz::ui::PlcEdit", "32 位小数");         // 20261101 ZJH 两个字、IEEE 754 单精度
    return QCoreApplication::translate("quartz::ui::PlcEdit", "不认识的格式：%1").arg(strFormat);                           // 20261101 ZJH 手改坏的：照写原文（运行期会拒）
}

// 20261101 ZJH 字序的中文说明
QString plcOrderText(const QString& strOrder) {
    if (strOrder == QLatin1String("highFirst")) return QCoreApplication::translate("quartz::ui::PlcEdit", "高位字在前");   // 20261101 ZJH 高位字在低地址
    if (strOrder == QLatin1String("lowFirst")) return QCoreApplication::translate("quartz::ui::PlcEdit", "低位字在前");    // 20261101 ZJH 低位字在低地址
    return QCoreApplication::translate("quartz::ui::PlcEdit", "不认识的字序：%1").arg(strOrder);                            // 20261101 ZJH 手改坏的：照写原文
}

// 20261102 ZJH 能选的协议：CommConfig 支持、能读写寄存器、主站能主动去连的。ascii / text（只收发文本）不列
QVector<PlcProtocolInfo> plcProtocols() {
    QVector<PlcProtocolInfo> vec;   // 20261101 ZJH 交回
    // 20261101 ZJH Modbus TCP：标准端口 502，有单元号
    vec.push_back({QStringLiteral("modbusTcp"), QCoreApplication::translate("quartz::ui::PlcEdit", "Modbus TCP"), false, 502, true});
    // 20261101 ZJH 三菱 MC 3E（以太网）：端口在 PLC 侧以太网设置里开，常用 5000；无前缀地址按 D
    vec.push_back({QStringLiteral("mc3e"), QCoreApplication::translate("quartz::ui::PlcEdit", "三菱 MC 3E"), false, 5000, false});
    // 20261101 ZJH 基恩士上位链路（KV）：上位链路端口 8501；无前缀地址按 DM
    vec.push_back({QStringLiteral("pcLink"), QCoreApplication::translate("quartz::ui::PlcEdit", "基恩士上位链路"), false, 8501, false});
    // 20261101 ZJH Modbus RTU：走串口，站号即从站地址
    vec.push_back({QStringLiteral("modbusRtu"), QCoreApplication::translate("quartz::ui::PlcEdit", "Modbus RTU（串口）"), true, 0, true});
    // 20261110 ZJH 三菱 CC-Link IE 控制网板卡：不走网口也不走串口，给通道号、网络号、站号；无前缀地址按 D
    vec.push_back({QStringLiteral("melsecBoard"), QCoreApplication::translate("quartz::ui::PlcEdit", "三菱 CC-Link IE 板卡"), false, 0, false, true});
    return vec;   // 20261101 ZJH 交回
}

// 20261101 ZJH 按类型取一种协议（不认识 = 第一种）
PlcProtocolInfo plcProtocolOf(const QString& strType) {
    const QVector<PlcProtocolInfo> vec = plcProtocols();   // 20261101 ZJH 全部
    // 20261101 ZJH 逐个比类型
    for (const PlcProtocolInfo& info : vec) {
        if (info.strType == strType) return info;   // 20261101 ZJH 找到
    }
    return vec.first();   // 20261101 ZJH 不认识：按第一种（表永远非空）
}

namespace {
// 20261101 ZJH comm 段里全部通道名（不分协议；查重用）
QStringList allChannelNames(const QJsonObject& comm) {
    QStringList lst;   // 20261101 ZJH 交回
    // 20261101 ZJH 逐条取名字
    for (const QJsonValue& v : comm.value(QStringLiteral("channels")).toArray()) {
        const QString strName = v.toObject().value(QStringLiteral("name")).toString().trimmed();   // 20261101 ZJH 去首尾空白（同 CommConfig）
        if (!strName.isEmpty()) lst << strName;   // 20261101 ZJH 空名跳过
    }
    return lst;   // 20261101 ZJH 交回
}
}   // namespace

// 20261101 ZJH 缺省名字：PLC1 起自增，跟方案里任何通道都不撞名（不分大小写：plc1 与 PLC1 在现场看来是同一个名字）
QString nextPlcChannelName(const QJsonObject& comm) {
    QSet<QString> setUsed;   // 20261101 ZJH 已用的名字（小写）
    for (const QString& s : allChannelNames(comm)) setUsed.insert(s.toLower());   // 20261101 ZJH 收齐
    // 20261101 ZJH 从 1 往上找第一个没用过的（通道不会成千上万，上限只是防死循环）
    for (int n = 1; n < 100000; ++n) {
        const QString strName = QStringLiteral("PLC%1").arg(n);   // 20261101 ZJH 候选名字
        if (!setUsed.contains(strName.toLower())) return strName;  // 20261101 ZJH 没用过：就它
    }
    return QStringLiteral("PLC");   // 20261101 ZJH 不可达的兜底
}

// 20261101 ZJH 表单 → comm.channels 里的一条（形状照 CommConfig::toJson：往返一次一字不差）
QJsonObject plcChannelJson(const PlcChannelForm& form) {
    const PlcProtocolInfo info = plcProtocolOf(form.strProtocol);   // 20261101 ZJH 这种协议走网口还是串口、有没有站号
    QJsonObject oTr;   // 20261101 ZJH transport 子对象
    if (info.bSerial) {   // 20261101 ZJH 串口：串口名、波特率，其余通信参数取 CommConfig 的缺省（8N1、无流控）
        oTr.insert(QStringLiteral("type"), QStringLiteral("serial"));                // 20261101 ZJH 传输类型
        oTr.insert(QStringLiteral("port"), form.strSerialPort.trimmed());            // 20261101 ZJH 串口名（同 CommConfig 的键 port）
        oTr.insert(QStringLiteral("baudRate"), form.nBaud);                         // 20261101 ZJH 波特率
        oTr.insert(QStringLiteral("dataBits"), 8);                                  // 20261101 ZJH 数据位
        oTr.insert(QStringLiteral("parity"), QStringLiteral("none"));               // 20261101 ZJH 校验位
        oTr.insert(QStringLiteral("stopBits"), QStringLiteral("1"));                // 20261101 ZJH 停止位
        oTr.insert(QStringLiteral("flowControl"), QStringLiteral("none"));          // 20261101 ZJH 流控
    } else if (info.bBoard) {   // 20261110 ZJH 三菱板卡：通道号、网络号、站号（键同 CommConfig）
        oTr.insert(QStringLiteral("type"), QStringLiteral("melsecBoard"));          // 20261110 ZJH 传输类型
        oTr.insert(QStringLiteral("channel"), form.nBoardChannel);                  // 20261110 ZJH 通道号
        oTr.insert(QStringLiteral("network"), form.nBoardNetwork);                  // 20261110 ZJH 网络号
        oTr.insert(QStringLiteral("station"), form.nBoardStation);                  // 20261110 ZJH 站号
    } else {   // 20261101 ZJH 网口：我方主动连 PLC（tcpClient）
        oTr.insert(QStringLiteral("type"), QStringLiteral("tcpClient"));            // 20261101 ZJH 传输类型
        oTr.insert(QStringLiteral("host"), form.strHost.trimmed());                 // 20261101 ZJH PLC 的 IP
        oTr.insert(QStringLiteral("port"), form.nPort);                             // 20261101 ZJH 端口
        oTr.insert(QStringLiteral("connectTimeoutMs"), 1000);                       // 20261101 ZJH 连接超时（CommConfig 缺省）
    }
    QJsonObject oPr;   // 20261101 ZJH protocol 子对象
    // 20261110 ZJH 协议类型：板卡这一种的表单键是 melsecBoard，写进 comm 段的协议是 mc3e（板卡传输桥接 MC 3E 帧）
    oPr.insert(QStringLiteral("type"), info.bBoard ? QStringLiteral("mc3e") : form.strProtocol);
    oPr.insert(QStringLiteral("unitId"), info.bUnit ? form.nUnitId : 1);              // 20261101 ZJH 站号（没有站号的协议写缺省 1，toJson 总写这个键）
    QJsonObject o;   // 20261101 ZJH 这一条通道
    o.insert(QStringLiteral("name"), form.strName.trimmed());                         // 20261101 ZJH 通道名
    o.insert(QStringLiteral("kind"), QStringLiteral("master"));                       // 20261101 ZJH 主站（我方发起读写）
    o.insert(QStringLiteral("transport"), oTr);                                       // 20261101 ZJH 传输
    o.insert(QStringLiteral("protocol"), oPr);                                        // 20261101 ZJH 协议
    o.insert(QStringLiteral("requestTimeoutMs"), 1000);                               // 20261101 ZJH 请求超时（CommConfig 缺省）
    return o;   // 20261101 ZJH 交回
}

// 20261101 ZJH comm 段末尾加一条通道（别的键原样）
QJsonObject commWithChannel(const QJsonObject& comm, const QJsonObject& channel) {
    QJsonObject out = comm;                                                        // 20261101 ZJH 从原段起
    QJsonArray arr = comm.value(QStringLiteral("channels")).toArray();             // 20261101 ZJH 原有的通道
    arr.append(channel);                                                           // 20261101 ZJH 新的接在后面
    out.insert(QStringLiteral("channels"), arr);                                   // 20261101 ZJH 换上
    return out;   // 20261101 ZJH 交回
}

// 20261101 ZJH 一句话说这条通道（顶栏提示用）
QString plcChannelSummary(const PlcChannelForm& form) {
    const PlcProtocolInfo info = plcProtocolOf(form.strProtocol);   // 20261101 ZJH 协议
    // 20261101 ZJH 串口：协议 + 串口名 + 波特率；网口：协议 + IP:端口
    if (info.bSerial) return QCoreApplication::translate("quartz::ui::PlcEdit", "%1 %2，%3 波特").arg(info.strText, form.strSerialPort.trimmed()).arg(form.nBaud);
    // 20261110 ZJH 板卡：协议 + 通道号 + 网络号 + 站号
    if (info.bBoard) return QCoreApplication::translate("quartz::ui::PlcEdit", "%1 通道 %2，网络 %3 站 %4").arg(info.strText).arg(form.nBoardChannel).arg(form.nBoardNetwork).arg(form.nBoardStation);
    return QCoreApplication::translate("quartz::ui::PlcEdit", "%1 %2:%3").arg(info.strText, form.strHost.trimmed()).arg(form.nPort);
}

// 20261101 ZJH 新建前的校验（见头文件）
QString plcChannelProblem(const PlcChannelForm& form, const QJsonObject& comm, const CommCheckFn& fnCheck, QString* pField) {
    if (pField) pField->clear();   // 20261101 ZJH 先当没有哪一项错
    // 20261101 ZJH 没接校验：不能建（不拿没校验过的配置去改方案）
    if (!fnCheck) return QCoreApplication::translate("quartz::ui::PlcEdit", "没接通信校验（组合根还没接上）：现在不能新建通道");
    QString strErr;   // 20261101 ZJH 校验原文
    if (fnCheck(commWithChannel(comm, plcChannelJson(form)), &strErr)) return QString();   // 20261101 ZJH 先过 CommConfig::fromJson：过了就能建
    // 20261101 ZJH 不过：按表单自己核是哪一项（不解析校验原文——原文随界面语言变），话说给人听
    const auto fnField = [pField](const char* szField) { if (pField) *pField = QString::fromLatin1(szField); };   // 20261101 ZJH 记下哪一项
    const PlcProtocolInfo info = plcProtocolOf(form.strProtocol);   // 20261101 ZJH 网口还是串口
    const QString strName = form.strName.trimmed();                 // 20261101 ZJH 名字
    if (strName.isEmpty()) {   // 20261101 ZJH 没写名字
        fnField("name");       // 20261101 ZJH 名称这一项
        return QCoreApplication::translate("quartz::ui::PlcEdit", "「名称」不能空");
    }
    // 20261101 ZJH 撞名（工具按名字寻址，两条同名会让「写到哪一台」变成运气）
    if (allChannelNames(comm).contains(strName)) {
        fnField("name");   // 20261101 ZJH 名称这一项
        return QCoreApplication::translate("quartz::ui::PlcEdit", "「名称」%1 方案里已经有了，换一个").arg(strName);
    }
    if (info.bSerial) {   // 20261101 ZJH 串口：串口名与波特率
        if (form.strSerialPort.trimmed().isEmpty()) {   // 20261101 ZJH 没写串口名
            fnField("serial");                          // 20261101 ZJH 串口这一项
            return QCoreApplication::translate("quartz::ui::PlcEdit", "「串口」不能空（例如 COM3）");
        }
        if (form.nBaud <= 0) {   // 20261101 ZJH 波特率不对
            fnField("baud");     // 20261101 ZJH 波特率这一项
            return QCoreApplication::translate("quartz::ui::PlcEdit", "「波特率」要大于 0");
        }
    } else if (info.bBoard) {   // 20261110 ZJH 板卡：通道号、网络号、站号（范围同 CommConfig）
        if (form.nBoardChannel < 1 || form.nBoardChannel > 32767) {   // 20261110 ZJH 通道号越界
            fnField("boardChannel");                                  // 20261110 ZJH 通道号这一项
            return QCoreApplication::translate("quartz::ui::PlcEdit", "「板卡通道号」要在 1–32767 之间（CC-Link IE 控制网第 1 块板卡是 151）");
        }
        if (form.nBoardNetwork < 0 || form.nBoardNetwork > 239) {     // 20261110 ZJH 网络号越界
            fnField("boardNetwork");                                  // 20261110 ZJH 网络号这一项
            return QCoreApplication::translate("quartz::ui::PlcEdit", "「网络号」要在 0–239 之间");
        }
        if (form.nBoardStation < 0 || form.nBoardStation > 255) {     // 20261110 ZJH 站号越界
            fnField("boardStation");                                  // 20261110 ZJH 站号这一项
            return QCoreApplication::translate("quartz::ui::PlcEdit", "「PLC 站号」要在 0–255 之间");
        }
    } else {   // 20261101 ZJH 网口：IP 与端口
        if (form.strHost.trimmed().isEmpty()) {   // 20261101 ZJH 没写 IP
            fnField("host");                      // 20261101 ZJH IP 这一项
            return QCoreApplication::translate("quartz::ui::PlcEdit", "「IP 地址」不能空");
        }
        if (form.nPort < 1 || form.nPort > 65535) {   // 20261101 ZJH 端口越界
            fnField("port");                          // 20261101 ZJH 端口这一项
            return QCoreApplication::translate("quartz::ui::PlcEdit", "「端口」要在 1–65535 之间");
        }
    }
    if (info.bUnit && (form.nUnitId < 0 || form.nUnitId > 255)) {   // 20261101 ZJH 站号越界
        fnField("unit");                                            // 20261101 ZJH 站号这一项
        return QCoreApplication::translate("quartz::ui::PlcEdit", "「站号」要在 0–255 之间");
    }
    QString strOld;   // 20261101 ZJH 方案原有 comm 段的校验原文
    // 20261101 ZJH 表单都对、加上去还是不过：方案原有的通信配置本身就坏了（不是这一条的问题）
    if (!fnCheck(comm, &strOld)) return QCoreApplication::translate("quartz::ui::PlcEdit", "方案里原有的通信配置读不了：%1").arg(strOld);
    return QCoreApplication::translate("quartz::ui::PlcEdit", "这条通道配不起来：%1").arg(strErr);   // 20261101 ZJH 认不出是哪一项：带校验原文
}

}  // namespace quartz::ui
