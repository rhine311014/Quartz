// 20261102 ZJH 第 3 刀 P3 老方案通信段里基恩士上位链路的 BV 口径通道换成普通上位链路（见头文件）
#include "LegacyComm.h"
#include "Audit.h"    // 20261102 ZJH 换了就记审计（照旧中文）
#include "Logger.h"   // 20261102 ZJH 换了记一条日志（现场追查）

#include <QCoreApplication>   // translate：告警文字过翻译
#include <QJsonArray>
#include <QJsonValue>
#include <algorithm>          // std::clamp

namespace quartz::vision {

namespace {

// 20261102 ZJH 普通上位链路一帧最多几个字（04通信/协议/KeyencePcLink 的 maxWordsPerRequest，固定值）
constexpr int kPcLinkMaxWords = 64;
// 20261102 ZJH BV 口径没写 maxWords 时的缺省（原 KeyencePcLinkBvOptions：200）
constexpr int kBvDefaultMaxWords = 200;
// 20261102 ZJH BV 口径 maxWords 的硬上限（原 CommConfig 解析时钳到 1–1000）
constexpr int kBvMaxWordsHardLimit = 1000;

// 20261102 ZJH protocol 段里 BV 口径独有、普通上位链路不认的三个键
const QStringList& legacyOnlyProtocolKeys() {
    static const QStringList s_lst = {QStringLiteral("terminator"), QStringLiteral("maxWords"), QStringLiteral("openLinkOnE1")};   // 20261102 ZJH 结束符、一帧字数、E1 开链路
    return s_lst;   // 20261102 ZJH 交回
}

}  // namespace

// 20261102 ZJH 这一条通道是不是 BV 口径（见头文件）
bool isLegacyPcLinkBvChannel(const QJsonObject& channel) {
    // 20261102 ZJH protocol 不是对象时 toObject 得空对象、type 取空串：不是 BV 口径（坏段留给 CommConfig 报）
    return channel.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString() == QLatin1String(kLegacyPcLinkBvType);
}

// 20261102 ZJH 一条通道换成普通上位链路（见头文件）
QJsonObject legacyPcLinkBvChannelToPcLink(const QJsonObject& channel, QStringList* pLost) {
    if (!isLegacyPcLinkBvChannel(channel)) return channel;   // 20261102 ZJH 不是 BV 口径：原样交回
    QJsonObject proto = channel.value(QStringLiteral("protocol")).toObject();   // 20261102 ZJH 改的是 protocol 段
    // 20261102 ZJH 没带过去的设置：按 BV 口径当时真正生效的值（缺省与钳位同原解析）比普通上位链路的固定行为，不一样才点名
    if (pLost) {   // 20261102 ZJH 调用方要清单才算
        // 20261102 ZJH 结束符：缺省 CR、大小写不论；普通上位链路固定 CR
        const QString strTerm = proto.value(QStringLiteral("terminator")).toString(QStringLiteral("CR")).trimmed().toUpper();
        if (strTerm != QLatin1String("CR")) {   // 20261102 ZJH 原来不是 CR（CRLF，或者手改坏的写法）
            *pLost << QCoreApplication::translate("LegacyComm", "结束符 %1").arg(strTerm.isEmpty() ? QStringLiteral("\"\"") : strTerm);   // 20261102 ZJH 空串写成 ""，免得像漏了字
        }
        // 20261102 ZJH 一帧字数：缺省 200、钳到 1–1000；普通上位链路固定 64
        const int nMaxWords = std::clamp(proto.value(QStringLiteral("maxWords")).toInt(kBvDefaultMaxWords), 1, kBvMaxWordsHardLimit);
        if (nMaxWords != kPcLinkMaxWords) *pLost << QCoreApplication::translate("LegacyComm", "一帧 %1 个字").arg(nMaxWords);   // 20261102 ZJH 不是 64 才点名
        // 20261102 ZJH E1 开链路：缺省关；普通上位链路不补发
        if (proto.value(QStringLiteral("openLinkOnE1")).toBool(false)) *pLost << QCoreApplication::translate("LegacyComm", "收到 E1 时补发开链路");
    }
    for (const QString& strKey : legacyOnlyProtocolKeys()) proto.remove(strKey);   // 20261102 ZJH 三个 BV 独有的键一律拿掉
    proto.insert(QStringLiteral("type"), QLatin1String(kPcLinkType));             // 20261102 ZJH 协议换成普通上位链路（unitId 这类通用键不动）
    QJsonObject out = channel;                                                    // 20261102 ZJH 通道级的键原样
    out.insert(QStringLiteral("protocol"), proto);                                // 20261102 ZJH 换上改好的 protocol 段
    return out;   // 20261102 ZJH 交回
}

// 20261102 ZJH 整份方案就地换（见头文件）
int upgradeLegacyPcLinkBv(Solution* pSol, QStringList* pWarn) {
    if (!pSol) return 0;   // 20261102 ZJH 防御
    const QJsonValue vChannels = pSol->comm.value(QStringLiteral("channels"));   // 20261102 ZJH 通道表
    if (!vChannels.isArray()) return 0;   // 20261102 ZJH 没有 comm 段 / 没有通道 / 不是数组：不动（坏段由装配期的 CommConfig 报）
    QJsonArray arr = vChannels.toArray();   // 20261102 ZJH 改的是副本，换了再写回
    QStringList lstNames;   // 20261102 ZJH 换了的通道名
    QStringList lstLost;    // 20261102 ZJH 「通道（没带过去的设置）」，每条通道一项
    for (qsizetype i = 0; i < arr.size(); ++i) {   // 20261102 ZJH 逐条通道（不是对象的 toObject 得空对象，不算 BV 口径）
        const QJsonObject ch = arr.at(i).toObject();      // 20261102 ZJH 这一条
        if (!isLegacyPcLinkBvChannel(ch)) continue;       // 20261102 ZJH 不是 BV 口径：别的协议原样不动
        QString strName = ch.value(QStringLiteral("name")).toString().trimmed();   // 20261102 ZJH 通道名（告警点名用）
        if (strName.isEmpty()) strName = QStringLiteral("comm.channels[%1]").arg(i);   // 20261102 ZJH 没名字（CommConfig 装配期会拒）：按位置点名
        QStringList lstChLost;   // 20261102 ZJH 这一条没带过去的设置
        arr.replace(i, legacyPcLinkBvChannelToPcLink(ch, &lstChLost));   // 20261102 ZJH 就地换
        lstNames << strName;     // 20261102 ZJH 记下
        if (!lstChLost.isEmpty()) {   // 20261102 ZJH 有没带过去的：按通道点名
            lstLost << QCoreApplication::translate("LegacyComm", "%1（%2）").arg(strName, lstChLost.join(QCoreApplication::translate("LegacyComm", "、")));
        }
    }
    if (lstNames.isEmpty()) return 0;   // 20261102 ZJH 没有要换的：不置脏、不告警
    pSol->comm.insert(QStringLiteral("channels"), arr);   // 20261102 ZJH 写回通道表（别的键不动）
    pSol->markDirty();                                     // 20261102 ZJH 置脏：存盘把 pcLink 写回去
    // 20261102 ZJH 调用方不要告警 = 只为比对读盘：不记审计、不写日志（同 upgradeLegacyLocateNodes）
    if (!pWarn) return static_cast<int>(lstNames.size());
    const QString strList = lstNames.join(QStringLiteral("、"));   // 20261102 ZJH 点名（审计照旧中文）  // i18n: skip
    foundation::Audit::record(QStringLiteral("基恩士上位链路 BV 口径换普通口径"), strList + QStringLiteral("：pcLinkBv"), QStringLiteral("pcLink"));   // i18n: skip（审计照旧中文）
    QZ_LOGW("配方", QStringLiteral("通道 %1 的基恩士上位链路 BV 口径（pcLinkBv）换成了普通上位链路（pcLink）%2")
                        .arg(strList, lstLost.isEmpty() ? QString() : QStringLiteral("；没带过去：") + lstLost.join(QStringLiteral("；"))));   // i18n: skip（日志）
    // 20261102 ZJH 告警只一句：点名通道、说普通上位链路怎么收发；有没带过去的设置再按通道点名
    const QString strNames = lstNames.join(QCoreApplication::translate("LegacyComm", "、"));   // 20261102 ZJH 界面语言的分隔
    if (lstLost.isEmpty()) {   // 20261102 ZJH 设置全对得上（结束符 CR、一帧 64 字、没开 E1 开链路）
        *pWarn << QCoreApplication::translate("LegacyComm", "基恩士上位链路的 BV 口径已删：通道 %1 改成了普通上位链路（十进制收发、结束符 CR、一帧最多 64 个字）").arg(strNames);
    } else {                   // 20261102 ZJH 有设置没带过去
        *pWarn << QCoreApplication::translate("LegacyComm", "基恩士上位链路的 BV 口径已删：通道 %1 改成了普通上位链路（十进制收发、结束符 CR、一帧最多 64 个字）；没带过去的设置：%2")
                      .arg(strNames, lstLost.join(QCoreApplication::translate("LegacyComm", "；")));
    }
    return static_cast<int>(lstNames.size());   // 20261102 ZJH 交回换了几条
}

}  // namespace quartz::vision
