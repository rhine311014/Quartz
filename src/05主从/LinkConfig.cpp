#include "LinkConfig.h"
#include "LinkFrame.h"   // 20260914 ZJH HC10：crc32Of，流程指纹复用帧格式那一份实现
#include <QMap>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::link {

namespace {

// 20260914 ZJH 取一个正整数配置项。缺就用缺省、类型不对或非正就报错——
// 「心跳周期 0」「缓冲 -1」这种值静默放过去的话，故障要到现场才显形
// 20260914 ZJH szKey 直接进报文，所以调用方传的是**相对键名**；报文里统一写成 link.<键>。
// 件号源那几个键也走这里，报出来是 link.pollMs 而不是 link.partSource.pollMs——
// 略有出入但仍然唯一，不值得为它再开一个带前缀的重载
bool takeIntPositive(const QJsonObject& o, const char* szKey, int* pOut, QString* pErr) {
    const QJsonValue v = o.value(QLatin1String(szKey));  // 20261031 ZJH 按键名取值
    if (v.isUndefined() || v.isNull()) return true;      // 20261031 ZJH 缺这个键或为 null，保留缺省值
    if (!v.isDouble()) { if (pErr) *pErr = QCoreApplication::translate("LinkConfig", "link.%1 应为数字").arg(QLatin1String(szKey)); return false; }  // 20261031 ZJH 不是数字，报错并点名键
    const int n = v.toInt();  // 20261031 ZJH 取整数值
    if (n <= 0) { if (pErr) *pErr = QCoreApplication::translate("LinkConfig", "link.%1 必须为正数，当前 %2").arg(QLatin1String(szKey)).arg(n); return false; }  // 20261031 ZJH 不是正数，报错并带上当前值
    *pOut = n;                // 20261031 ZJH 合法，写回输出
    return true;              // 20261031 ZJH 取到合法值
}

// 20260914 ZJH strWhere 收 QString 而不是 const char*：调用方传进来的是**从机名**，
// 而从机名会是中文。走 QLatin1String 的话每个字节被当成一个 Latin-1 字符，
// 报出来的是一串乱码——现场照着那句话根本找不到是哪一台。用例里钉住了这一条
bool takePort(const QJsonValue& v, const QString& strWhere, quint16* pOut, QString* pErr) {
    if (v.isUndefined() || v.isNull()) return true;          // 用缺省 7300
    if (!v.isDouble()) { if (pErr) *pErr = QCoreApplication::translate("LinkConfig", "%1 的端口应为数字").arg(strWhere); return false; }  // 20261031 ZJH 不是数字，报错并点名哪一处
    const int n = v.toInt();  // 20261031 ZJH 取整数值
    if (n < 1 || n > 65535) { if (pErr) *pErr = QCoreApplication::translate("LinkConfig", "%1 的端口越界：%2（应在 1..65535）").arg(strWhere).arg(n); return false; }  // 20261031 ZJH 端口越界，报错并带上当前值
    *pOut = static_cast<quint16>(n);  // 20261031 ZJH 合法，写回输出
    return true;                      // 20261031 ZJH 取到了
}

}

// 20261031 ZJH 身份枚举转成方案里写的英文名
const char* linkRoleName(LinkRole role) {
    switch (role) {  // 20261031 ZJH 按身份分支
        case LinkRole::Master: return "master";  // 20261031 ZJH 主机
        case LinkRole::Slave:  return "slave";   // 20261031 ZJH 从机
        case LinkRole::Standalone: break;        // 20261031 ZJH 单机落到函数末尾
    }
    return "standalone";  // 20261031 ZJH 单机与兜底都写 standalone
}

// 20261031 ZJH 解析方案的 link 段，失败返回 false 并在 pErr 里给原因，绝不静默回落
bool LinkConfig::fromJson(const QJsonObject& o, LinkConfig* pOut, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };  // 20261031 ZJH 写原因并返回 false 的小工具
    if (!pOut) return fail(QCoreApplication::translate("LinkConfig", "输出指针为空"));        // 20261031 ZJH 没给输出位置
    LinkConfig c;  // 20261031 ZJH 先在局部对象上解析，全部通过才写回
    // 20260914 ZJH 空段 = 单机。既有方案一个字不改就走这条路
    if (o.isEmpty()) { *pOut = c; return true; }

    const QJsonValue vRole = o.value(QStringLiteral("role"));  // 20261031 ZJH 身份键
    if (!vRole.isUndefined() && !vRole.isNull()) {             // 20261031 ZJH 写了身份才解析，不写就是单机
        if (!vRole.isString()) return fail(QCoreApplication::translate("LinkConfig", "link.role 应为字符串"));  // 20261031 ZJH 不是字符串，报错
        const QString strRole = vRole.toString();              // 20261031 ZJH 身份字符串
        if (strRole == QStringLiteral("standalone")) c.role = LinkRole::Standalone;                        // 20261031 ZJH 单机
        else if (strRole == QStringLiteral("master")) c.role = LinkRole::Master;  // 20261031 ZJH 主机
        else if (strRole == QStringLiteral("slave")) c.role = LinkRole::Slave;    // 20261031 ZJH 从机
        // 20260914 ZJH 不认识的 role **报错而不是回落**，理由见头文件那段注释
        else return fail(QCoreApplication::translate("LinkConfig", "link.role 只认 standalone / master / slave，当前是「%1」").arg(strRole));
    }

    const QJsonValue vPw = o.value(QStringLiteral("password"));  // 20261031 ZJH 口令键
    if (!vPw.isUndefined() && !vPw.isNull()) {                   // 20261031 ZJH 写了口令才解析
        if (!vPw.isString()) return fail(QCoreApplication::translate("LinkConfig", "link.password 应为字符串"));  // 20261031 ZJH 不是字符串，报错
        c.strPassword = vPw.toString();  // 20261031 ZJH 记下口令
    }

    if (!takePort(o.value(QStringLiteral("listenPort")), QStringLiteral("link.listenPort"), &c.nListenPort, pErr)) return false;  // 20261031 ZJH 从机侧监听端口，缺省 7300

    const QJsonValue vSlaves = o.value(QStringLiteral("slaves"));  // 20261031 ZJH 从机列表键
    if (!vSlaves.isUndefined() && !vSlaves.isNull()) {             // 20261031 ZJH 写了从机列表才解析
        if (!vSlaves.isArray()) return fail(QCoreApplication::translate("LinkConfig", "link.slaves 应为数组"));  // 20261031 ZJH 不是数组，报错
        const QJsonArray arr = vSlaves.toArray();                  // 20261031 ZJH 从机数组
        QSet<QString> setNames;  // 20261031 ZJH 已出现过的从机名，用于查重
        for (int i = 0; i < arr.size(); ++i) {                     // 20261031 ZJH 逐台解析从机
            if (!arr.at(i).isObject()) return fail(QCoreApplication::translate("LinkConfig", "link.slaves[%1] 应为对象").arg(i));  // 20261031 ZJH 某一项不是对象，报错并点出下标
            const QJsonObject so = arr.at(i).toObject();           // 20261031 ZJH 这一台的配置对象
            SlaveEndpoint ep;  // 20261031 ZJH 这一台的端点
            ep.strName = so.value(QStringLiteral("name")).toString();  // 20261031 ZJH 从机名
            ep.strHost = so.value(QStringLiteral("host")).toString();  // 20261031 ZJH 从机地址
            if (ep.strName.isEmpty()) return fail(QCoreApplication::translate("LinkConfig", "link.slaves[%1] 缺 name").arg(i));  // 20261031 ZJH 缺名字，报错并点出下标
            // 20260914 ZJH 名字重复要拦：`executor: "slave:X"` 会指到哪一台完全取决于遍历顺序，
            // 而那正是「同样的方案在两台机上表现不同」这类幽灵故障的来源
            if (setNames.contains(ep.strName)) return fail(QCoreApplication::translate("LinkConfig", "link.slaves 里从机名重复：%1").arg(ep.strName));
            setNames.insert(ep.strName);  // 20261031 ZJH 记下这个名字
            if (ep.strHost.isEmpty()) return fail(QCoreApplication::translate("LinkConfig", "从机 %1 缺 host").arg(ep.strName));  // 20261031 ZJH 缺地址，报错并点名从机
            if (!takePort(so.value(QStringLiteral("port")), QCoreApplication::translate("LinkConfig", "从机 %1").arg(ep.strName), &ep.nPort, pErr)) return false;  // 20261031 ZJH 端口，越界或类型不对时报错并点名从机
            c.vecSlaves.push_back(ep);    // 20261031 ZJH 这一台解析完，加入列表
        }
    }

    const QJsonValue vPs = o.value(QStringLiteral("partSource"));  // 20261031 ZJH 件号源键
    if (!vPs.isUndefined() && !vPs.isNull()) {                     // 20261031 ZJH 写了件号源才解析
        if (!vPs.isObject()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource 应为对象"));  // 20261031 ZJH 不是对象，报错
        const QJsonObject po = vPs.toObject();                     // 20261031 ZJH 件号源配置对象
        const QString strKind = po.value(QStringLiteral("type")).toString(QStringLiteral("none"));            // 20261031 ZJH 件号源类型，缺省 none
        if (strKind == QStringLiteral("none")) {                   // 20261031 ZJH 不要件号源
            c.partSource.kind = PartSourceKind::None;              // 20261031 ZJH 记为没有件号源
        } else if (strKind == QStringLiteral("plc")) {             // 20261031 ZJH 走 PLC 件号寄存器
            c.partSource.kind = PartSourceKind::Plc;               // 20261031 ZJH 记为 PLC 件号源
        } else if (strKind == QStringLiteral("counter")) {         // 20261031 ZJH 主机自己计数，有意不实现
            // 20260914 ZJH 认得出名字但明确拒绝。主机自己数的件号断电重启后与 PLC 对不上，
            // 硬触发时还会与从机的触发计数漂移；用户 2026-09-14 选的是寄存器那条路。
            // 报出来好过悄悄回落成另一种行为——那会让方案写的与实际跑的不是一回事
            return fail(QCoreApplication::translate("LinkConfig", "link.partSource.type=counter 尚未实现（用户 2026-09-14 选定 PLC 件号寄存器）"));
        } else {  // 20261031 ZJH 其它类型一律报错
            return fail(QCoreApplication::translate("LinkConfig", "link.partSource.type 只认 none / plc，当前是「%1」").arg(strKind));  // 20261031 ZJH 报错并带上写的是什么
        }
        if (c.partSource.kind == PartSourceKind::Plc) {  // 20261031 ZJH PLC 件号源要通道和地址
            c.partSource.strChannel = po.value(QStringLiteral("channel")).toString();  // 20261031 ZJH 通道名
            if (c.partSource.strChannel.isEmpty()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource 缺 channel"));  // 20261031 ZJH 缺通道，报错
            const QJsonValue vAddr = po.value(QStringLiteral("address"));              // 20261031 ZJH 寄存器地址键
            if (!vAddr.isDouble()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource 缺 address（或不是数字）"));           // 20261031 ZJH 缺地址或不是数字，报错
            c.partSource.nAddress = vAddr.toInt();  // 20261031 ZJH 记下地址
            if (c.partSource.nAddress < 0) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.address 不能为负"));       // 20261031 ZJH 地址为负，报错
            const QJsonValue vWords = po.value(QStringLiteral("words"));  // 20261031 ZJH 字数键
            if (!vWords.isUndefined() && !vWords.isNull()) {              // 20261031 ZJH 写了字数才解析
                if (!vWords.isDouble()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.words 应为数字"));            // 20261031 ZJH 不是数字，报错
                const int n = vWords.toInt();  // 20261031 ZJH 字数
                // 20260914 ZJH 只认 1 与 2。别的值夹一夹会让配错的方案读出一个看着合理的数
                if (n != 1 && n != 2) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.words 只认 1（16 位）或 2（32 位），当前 %1").arg(n));
                c.partSource.nWords = n;       // 20261031 ZJH 记下字数
            }
            const QJsonValue vOrder = po.value(QStringLiteral("highWordFirst"));  // 20261031 ZJH 字序键
            if (!vOrder.isUndefined() && !vOrder.isNull()) {                      // 20261031 ZJH 写了字序才解析
                if (!vOrder.isBool()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.highWordFirst 应为布尔"));  // 20261031 ZJH 不是布尔，报错
                c.partSource.bHighWordFirst = vOrder.toBool();                    // 20261031 ZJH 记下字序
            }
            if (!takeIntPositive(po, "pollMs", &c.partSource.nPollMs, pErr)) return false;  // 20261031 ZJH 轮询周期，必须为正
            const QJsonValue vIdle = po.value(QStringLiteral("idleValue"));                 // 20261031 ZJH 空闲值键
            if (!vIdle.isUndefined() && !vIdle.isNull()) {  // 20261031 ZJH 写了空闲值才解析
                if (!vIdle.isDouble()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.idleValue 应为数字"));  // 20261031 ZJH 不是数字，报错
                const double d = vIdle.toDouble();          // 20261031 ZJH 按浮点取，件号可能超出 int 范围
                if (d < 0) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.idleValue 不能为负"));              // 20261031 ZJH 为负，报错
                c.partSource.nIdleValue = static_cast<quint64>(d);  // 20261031 ZJH 记下空闲值
            }
        }
    }

    if (!takeIntPositive(o, "heartbeatMs", &c.nHeartbeatMs, pErr)) return false;  // 20261031 ZJH 心跳周期
    if (!takeIntPositive(o, "missesToLose", &c.nMissesToLose, pErr)) return false;  // 20261031 ZJH 连续漏几次判失联
    if (!takeIntPositive(o, "backoffStartMs", &c.nBackoffStartMs, pErr)) return false;  // 20261031 ZJH 退避起点
    if (!takeIntPositive(o, "backoffMaxMs", &c.nBackoffMaxMs, pErr)) return false;      // 20261031 ZJH 退避封顶
    if (!takeIntPositive(o, "timeSyncMs", &c.nTimeSyncMs, pErr)) return false;          // 20261031 ZJH 对时周期
    if (!takeIntPositive(o, "uplinkBufferRecords", &c.nUplinkBufferRecords, pErr)) return false;  // 20261031 ZJH 失联缓冲上限
    if (!takeIntPositive(o, "aggregateWindowMs", &c.nAggregateWindowMs, pErr)) return false;      // 20261031 ZJH 汇总窗口
    if (!takeIntPositive(o, "aggregateMaxPending", &c.nAggregateMaxPending, pErr)) return false;  // 20261031 ZJH 待汇总上界
    // 20261031 ZJH 封顶小于起点时报错，带上两个值
    if (c.nBackoffMaxMs < c.nBackoffStartMs)
        return fail(QCoreApplication::translate("LinkConfig", "link.backoffMaxMs（%1）小于 backoffStartMs（%2）")
                        .arg(c.nBackoffMaxMs).arg(c.nBackoffStartMs));

    const QJsonValue vMissing = o.value(QStringLiteral("missingIsNg"));  // 20261031 ZJH 缺席判定键
    if (!vMissing.isUndefined() && !vMissing.isNull()) {                 // 20261031 ZJH 写了才解析
        if (!vMissing.isBool()) return fail(QCoreApplication::translate("LinkConfig", "link.missingIsNg 应为布尔"));  // 20261031 ZJH 不是布尔，报错
        c.missing = vMissing.toBool() ? MissingPolicy::MissingIsNg : MissingPolicy::MissingIsIgnored;             // 20261031 ZJH 真为缺席判不合格，假为忽略缺席
    }

    // 20260914 ZJH HC12：停线闸开关与 PLC 停线输出
    const QJsonValue vStop = o.value(QStringLiteral("stopLineOnError"));  // 20261031 ZJH 停线闸开关键
    if (!vStop.isUndefined() && !vStop.isNull()) {                        // 20261031 ZJH 写了才解析
        if (!vStop.isBool()) return fail(QCoreApplication::translate("LinkConfig", "link.stopLineOnError 应为布尔"));  // 20261031 ZJH 不是布尔，报错
        c.bStopLineOnError = vStop.toBool();  // 20261031 ZJH 记下开关
    }
    const QJsonValue vHold = o.value(QStringLiteral("holdOutput"));  // 20261031 ZJH 停线输出键
    if (!vHold.isUndefined() && !vHold.isNull()) {                   // 20261031 ZJH 写了才解析
        if (!vHold.isObject()) return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput 应为对象"));  // 20261031 ZJH 不是对象，报错
        const QJsonObject ho = vHold.toObject();                     // 20261031 ZJH 停线输出配置对象
        c.holdOutput.strChannel = ho.value(QStringLiteral("channel")).toString();  // 20261031 ZJH 通道名
        if (c.holdOutput.strChannel.isEmpty()) return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput 缺 channel"));  // 20261031 ZJH 缺通道，报错
        const QJsonValue vAddr = ho.value(QStringLiteral("address"));              // 20261031 ZJH 地址键
        if (!vAddr.isDouble()) return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput 缺 address（或不是数字）"));           // 20261031 ZJH 缺地址或不是数字，报错
        c.holdOutput.nAddress = vAddr.toInt();  // 20261031 ZJH 记下地址
        if (c.holdOutput.nAddress < 0) return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput.address 不能为负"));       // 20261031 ZJH 地址为负，报错
        // 20260914 ZJH 两个值都是一个 16 位字，越界当场拒——写 65536 进 PLC 会静默截成 0，
        // 那正好是「放行」，与本意相反
        // 20261031 ZJH 取一个 16 位字的配置项，缺则保留缺省，越界或类型不对报错
        const auto takeWord = [&](const char* szKey, int* pOut) -> bool {
            const QJsonValue v = ho.value(QLatin1String(szKey));  // 20261031 ZJH 按键名取值
            if (v.isUndefined() || v.isNull()) return true;       // 20261031 ZJH 缺就保留缺省
            if (!v.isDouble()) return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput.%1 应为数字").arg(QLatin1String(szKey)));  // 20261031 ZJH 不是数字，报错并点名键
            const int n = v.toInt();  // 20261031 ZJH 取整数值
            // 20261031 ZJH 不在 16 位无符号范围内，报错并带上当前值
            if (n < 0 || n > 65535)
                return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput.%1 要在 0..65535 之间，当前 %2").arg(QLatin1String(szKey)).arg(n));
            *pOut = n;                // 20261031 ZJH 合法，写回
            return true;              // 20261031 ZJH 取到合法值
        };
        if (!takeWord("holdValue", &c.holdOutput.nHoldValue)) return false;  // 20261031 ZJH 停线时写的值
        if (!takeWord("runValue", &c.holdOutput.nRunValue)) return false;    // 20261031 ZJH 复位放行时写的值
        // 20261031 ZJH 两个值相同时 PLC 分不出停与行，报错
        if (c.holdOutput.nHoldValue == c.holdOutput.nRunValue)
            return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput 的 holdValue 与 runValue 相同（%1），PLC 分不出停与行").arg(c.holdOutput.nHoldValue));
    }

    // 20260914 ZJH 多出来的键一律忽略（滚动升级的前提，与 LinkMessage 同一条规矩）
    *pOut = c;  // 20261031 ZJH 全部通过，写回输出
    return true;  // 20261031 ZJH 解析成功
}

// 20261031 ZJH 把配置写回方案 link 段的格式，空口令与没配的段不写
QJsonObject LinkConfig::toJson() const {
    QJsonObject o;  // 20261031 ZJH 输出对象
    o.insert(QStringLiteral("role"), QString::fromLatin1(linkRoleName(role)));  // 20261031 ZJH 身份写英文名
    if (!strPassword.isEmpty()) o.insert(QStringLiteral("password"), strPassword);  // 20261031 ZJH 有口令才写
    o.insert(QStringLiteral("listenPort"), static_cast<int>(nListenPort));          // 20261031 ZJH 监听端口
    if (!vecSlaves.isEmpty()) {  // 20261031 ZJH 有从机才写从机列表
        QJsonArray arr;          // 20261031 ZJH 从机数组
        for (const SlaveEndpoint& ep : vecSlaves) {  // 20261031 ZJH 逐台写
            QJsonObject so;      // 20261031 ZJH 这一台的对象
            so.insert(QStringLiteral("name"), ep.strName);  // 20261031 ZJH 从机名
            so.insert(QStringLiteral("host"), ep.strHost);  // 20261031 ZJH 地址
            so.insert(QStringLiteral("port"), static_cast<int>(ep.nPort));  // 20261031 ZJH 端口
            arr.push_back(so);  // 20261031 ZJH 加入数组
        }
        o.insert(QStringLiteral("slaves"), arr);  // 20261031 ZJH 写入从机列表
    }
    o.insert(QStringLiteral("heartbeatMs"), nHeartbeatMs);  // 20261031 ZJH 心跳周期
    o.insert(QStringLiteral("missesToLose"), nMissesToLose);  // 20261031 ZJH 失联门限
    o.insert(QStringLiteral("backoffStartMs"), nBackoffStartMs);  // 20261031 ZJH 退避起点
    o.insert(QStringLiteral("backoffMaxMs"), nBackoffMaxMs);      // 20261031 ZJH 退避封顶
    o.insert(QStringLiteral("timeSyncMs"), nTimeSyncMs);          // 20261031 ZJH 对时周期
    o.insert(QStringLiteral("uplinkBufferRecords"), nUplinkBufferRecords);  // 20261031 ZJH 失联缓冲上限
    o.insert(QStringLiteral("aggregateWindowMs"), nAggregateWindowMs);      // 20261031 ZJH 汇总窗口
    o.insert(QStringLiteral("aggregateMaxPending"), nAggregateMaxPending);  // 20261031 ZJH 待汇总上界
    o.insert(QStringLiteral("missingIsNg"), missing == MissingPolicy::MissingIsNg);  // 20261031 ZJH 缺席是否判不合格
    o.insert(QStringLiteral("stopLineOnError"), bStopLineOnError);                   // 20261031 ZJH 停线闸开关
    if (holdOutput.configured()) {  // 20261031 ZJH 配了停线输出才写
        QJsonObject ho;             // 20261031 ZJH 停线输出对象
        ho.insert(QStringLiteral("channel"), holdOutput.strChannel);                 // 20261031 ZJH 通道
        ho.insert(QStringLiteral("address"), holdOutput.nAddress);                   // 20261031 ZJH 地址
        ho.insert(QStringLiteral("holdValue"), holdOutput.nHoldValue);               // 20261031 ZJH 停线值
        ho.insert(QStringLiteral("runValue"), holdOutput.nRunValue);                 // 20261031 ZJH 放行值
        o.insert(QStringLiteral("holdOutput"), ho);  // 20261031 ZJH 写入停线输出段
    }
    if (partSource.kind == PartSourceKind::Plc) {    // 20261031 ZJH PLC 件号源才写件号源段
        QJsonObject po;  // 20261031 ZJH 件号源对象
        po.insert(QStringLiteral("type"), QStringLiteral("plc"));  // 20261031 ZJH 类型固定为 plc
        po.insert(QStringLiteral("channel"), partSource.strChannel);  // 20261031 ZJH 通道
        po.insert(QStringLiteral("address"), partSource.nAddress);    // 20261031 ZJH 地址
        po.insert(QStringLiteral("words"), partSource.nWords);        // 20261031 ZJH 字数
        po.insert(QStringLiteral("highWordFirst"), partSource.bHighWordFirst);  // 20261031 ZJH 字序
        po.insert(QStringLiteral("pollMs"), partSource.nPollMs);                // 20261031 ZJH 轮询周期
        po.insert(QStringLiteral("idleValue"), static_cast<double>(partSource.nIdleValue));  // 20261031 ZJH 空闲值按浮点写，与 fromJson 按浮点读对称
        o.insert(QStringLiteral("partSource"), po);  // 20261031 ZJH 写入件号源段
    }
    return o;  // 20261031 ZJH 返回写好的对象
}

// 20261031 ZJH 按名字在从机列表里找端点
const SlaveEndpoint* LinkConfig::slave(const QString& strName) const {
    for (const SlaveEndpoint& ep : vecSlaves) if (ep.strName == strName) return &ep;  // 20261031 ZJH 名字对上就返回它的地址
    return nullptr;  // 20261031 ZJH 没有这台从机
}

// 20261031 ZJH 从执行器串里取从机名，不是 slave 开头或冒号后为空都返回空
QString slaveNameOf(const QString& strExecutor) {
    static const QString s_strPrefix = QStringLiteral("slave:");  // 20261031 ZJH 从机执行器的前缀
    if (!strExecutor.startsWith(s_strPrefix)) return QString();   // 20261031 ZJH 不是从机执行器
    // 20260914 ZJH 冒号后面什么都没有时返回空，由调用方按「非法执行器」处理。
    // 返回一个空名字去查从机表会查不到，报出来的话是「本机没有从机 ""」——看不懂
    return strExecutor.mid(s_strPrefix.size()).trimmed();
}

// 20261031 ZJH 判断算子类型是不是只许主机用
bool isMasterOnlyTool(const QString& strToolType) {
    // 20260914 ZJH 三个通信类算子。写死一张表而不是按「名字里带 Plc」猜——
    // 猜法会在将来某个叫 `PlcSimulator` 的算子上误伤，而误伤的表现是「方案推不动」，
    // 没人会想到是名字匹配干的
    // 20261011 ZJH Q2d：「触发工位」也只在主站跑——它触发的是本机工位，从机上跑会去触发从机自己的工位（跨机触发还没有做）
    static const QStringList s_lst = {QStringLiteral("PlcRead"), QStringLiteral("PlcWrite"),
                                      QStringLiteral("SendResult"), QStringLiteral("TriggerStation")};
    return s_lst.contains(strToolType);  // 20261031 ZJH 在表里就是只许主机用
}

// 20261031 ZJH 算流程指纹：规范化节点与边后取 CRC-32，算不出返回 0
quint32 flowFingerprint(const QByteArray& flowJson) {
    QJsonParseError err{};  // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(flowJson, &err);        // 20261031 ZJH 解析流程 JSON
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return 0;   // 0 = 算不出/未知
    const QJsonObject o = doc.object();  // 20261031 ZJH 流程对象

    // 20260914 ZJH 节点按名字排序（理由见头文件）。用 QMap 顺手排——名字在方案里唯一
    // （`Solution::fromJson` 拦重名），所以不会吃掉节点
    QMap<QString, QJsonObject> mapNodes;
    for (const QJsonValue& v : o.value(QStringLiteral("nodes")).toArray()) {  // 20261031 ZJH 逐个节点挑出参与指纹的字段
        const QJsonObject n = v.toObject();  // 20261031 ZJH 这个节点的对象
        QJsonObject keep;                    // 20261031 ZJH 只留参与指纹的字段
        keep.insert(QStringLiteral("name"), n.value(QStringLiteral("name")));  // 20261031 ZJH 节点名
        keep.insert(QStringLiteral("type"), n.value(QStringLiteral("type")));  // 20261031 ZJH 算子类型
        // 20260914 ZJH 只留 name/type/params。**pos 不进**（画布坐标是纯装饰），
        // extra 也不进（它装的是本版本不认识的键，两端版本不同时必然不一样，
        // 而那件事该由参数指纹去管，不该让流程指纹也跟着响）
        keep.insert(QStringLiteral("params"), n.value(QStringLiteral("params")));
        // 20260927 ZJH ④（用户 09-27「跳过状态必须纳入主从指纹」）：停用状态进指纹——主机停用、从机启用时原先指纹一致，查不出来。
        // **只在停用时写键**，与 Flow::toJson 只在为假时写 "enabled" 同口径（缺键读成真，Flow.cpp 的 toBool(true)）：
        // 全启用的老方案规范串一个字节不变，指纹逐位相同（TestLinkConfig ⑬ 用改前算法独立算出的金值钉住）。
        // 代价：含停用节点的方案指纹会变，主从两端要同版本升级，否则 HC10 / HC12 会判方案不一致而停线
        if (!n.value(QStringLiteral("enabled")).toBool(true)) keep.insert(QStringLiteral("enabled"), false);
        mapNodes.insert(n.value(QStringLiteral("name")).toString(), keep);  // 20261031 ZJH 按名字放进有序表，顺带排序
    }
    QJsonArray arrNodes;  // 20261031 ZJH 排好序的节点数组
    for (auto it = mapNodes.constBegin(); it != mapNodes.constEnd(); ++it) arrNodes.push_back(it.value());  // 20261031 ZJH 按名字顺序放入

    // 20260914 ZJH 边**保持原序**：前驱顺序是有语义的，排序会把真的改动藏起来
    QJsonArray arrEdges;
    for (const QJsonValue& v : o.value(QStringLiteral("edges")).toArray()) {  // 20261031 ZJH 逐条边挑出参与指纹的字段
        const QJsonObject e = v.toObject();  // 20261031 ZJH 这条边的对象
        QJsonObject keep;                    // 20261031 ZJH 只留参与指纹的字段
        keep.insert(QStringLiteral("from"), e.value(QStringLiteral("from")));  // 20261031 ZJH 起点节点
        keep.insert(QStringLiteral("to"), e.value(QStringLiteral("to")));      // 20261031 ZJH 终点节点
        // 20261011 ZJH Q2d：默认支进指纹——**只在非空时写键**（与 Flow::toJson 同口径），没有默认支的老方案规范串一个字节不变
        //（⑬ 的金值照旧钉住）。主从一端有默认支、一端没有（或老从机读不懂丢了它）时指纹不同，方案不一致停线闸照常响
        const QString strBranch = e.value(QStringLiteral("branch")).toString();
        if (!strBranch.isEmpty()) keep.insert(QStringLiteral("branch"), strBranch);  // 20261031 ZJH 有分支名才写
        arrEdges.push_back(keep);  // 20261031 ZJH 按原顺序加入
    }

    QJsonObject canonical;         // 20261031 ZJH 规范化后的流程
    canonical.insert(QStringLiteral("nodes"), arrNodes);  // 20261031 ZJH 排过序的节点
    canonical.insert(QStringLiteral("edges"), arrEdges);  // 20261031 ZJH 保持原序的边
    // 20260914 ZJH QJsonObject 的键本身有序，Compact 又不含空白，所以同一个流程
    // 无论原文怎么排版、键怎么排，到这里都是同一串字节。CRC-32 复用帧格式那一份实现
    const quint32 n = crc32Of(QJsonDocument(canonical).toJson(QJsonDocument::Compact));
    // 20260914 ZJH 0 留给「算不出」。CRC 恰好算成 0 的概率是 2^-32，把它挪到 1 上与
    // 「恰好撞上 1」是同一个量级的事，但**保住了 0 = 未知这条不变量**——比对方靠它决定要不要判
    return n == 0 ? 1u : n;
}

// 20261031 ZJH 列出流程里用到的算子类型，解不开时返回空集
QSet<QString> toolTypesOf(const QByteArray& flowJson) {
    QSet<QString> set;  // 20261031 ZJH 结果集合
    QJsonParseError err{};  // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(flowJson, &err);  // 20261031 ZJH 解析流程 JSON
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return set;  // 20261031 ZJH 解不开或不是对象，返回空集
    for (const QJsonValue& v : doc.object().value(QStringLiteral("nodes")).toArray()) {  // 20261031 ZJH 逐个节点取算子类型
        const QString strType = v.toObject().value(QStringLiteral("type")).toString();   // 20261031 ZJH 这个节点的算子类型
        if (!strType.isEmpty()) set.insert(strType);  // 20261031 ZJH 非空才收
    }
    return set;  // 20261031 ZJH 返回算子类型集合
}

// 20261031 ZJH 比对两端算子参数规格，只看本方案用到的算子，不一致时在 pWhy 里点名算子与键
bool toolSpecsCompatible(const ToolSpecMap& local, const ToolSpecMap& remote, const QSet<QString>& setTools,
                         QString* pWhy, QStringList* pUnverifiable) {
    if (remote.isEmpty()) return true;   // 20260914 ZJH 老版本从机没报：未知不算错
    QStringList lstTools = setTools.values();  // 20261031 ZJH 本方案用到的算子
    lstTools.sort();                     // 报文顺序稳定，同一个错每次报出来一个字不差
    QStringList lstProblems;             // 20261031 ZJH 收集各算子的不一致描述
    for (const QString& strTool : lstTools) {  // 20261031 ZJH 逐个算子比对
        const auto itL = local.constFind(strTool);  // 20261031 ZJH 主机侧这个算子的规格
        if (itL == local.constEnd()) { if (pUnverifiable) *pUnverifiable << strTool; continue; }  // 20261031 ZJH 主机自己没有，记为两端都没法校验
        const auto itR = remote.constFind(strTool);  // 20261031 ZJH 从机侧这个算子的规格
        if (itR == remote.constEnd()) { lstProblems << QCoreApplication::translate("LinkConfig", "算子 %1：从机没有装").arg(strTool); continue; }  // 20261031 ZJH 从机没装，记一条问题
        const QMap<QString, QString>& l = itL.value();  // 20261031 ZJH 主机侧的键到签名
        const QMap<QString, QString>& r = itR.value();  // 20261031 ZJH 从机侧的键到签名
        QStringList lstKeys;  // 20261031 ZJH 这个算子不一致的键
        for (auto it = l.constBegin(); it != l.constEnd(); ++it) {  // 20261031 ZJH 逐个主机侧的键找从机侧
            const auto jt = r.constFind(it.key());                  // 20261031 ZJH 从机侧同名键
            if (jt == r.constEnd())  // 20261031 ZJH 从机没有这个键
                lstKeys << QCoreApplication::translate("LinkConfig", "键 %1 只有主机有").arg(it.key());
            else if (jt.value() != it.value())                      // 20261031 ZJH 两边都有但签名不同
                lstKeys << QCoreApplication::translate("LinkConfig", "键 %1 主机 %2、从机 %3").arg(it.key(), it.value(), jt.value());
        }
        for (auto it = r.constBegin(); it != r.constEnd(); ++it)    // 20261031 ZJH 再找只有从机有的键
            if (!l.contains(it.key())) lstKeys << QCoreApplication::translate("LinkConfig", "键 %1 只有从机有").arg(it.key());
        if (!lstKeys.isEmpty()) lstProblems << QCoreApplication::translate("LinkConfig", "算子 %1：%2").arg(strTool, lstKeys.join(QCoreApplication::translate("LinkConfig", "；")));  // 20261031 ZJH 有不一致的键就记一条问题
    }
    if (lstProblems.isEmpty()) return true;  // 20261031 ZJH 没有问题，规格兼容
    if (pWhy) *pWhy = lstProblems.join(QCoreApplication::translate("LinkConfig", "。"));  // 20261031 ZJH 问题之间用句号连起来写进 pWhy
    return false;  // 20261031 ZJH 规格不兼容
}

// 20261031 ZJH 检查流程里有没有只许主机用的算子，有就点名工位、节点与算子类型
bool flowAllowedOnSlave(const QString& strStation, const QByteArray& flowJson, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };  // 20261031 ZJH 写原因并返回 false 的小工具
    QJsonParseError err{};  // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(flowJson, &err);                  // 20261031 ZJH 解析流程 JSON
    // 20261031 ZJH 解不开或不是对象，报错并带上解析错误
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return fail(QCoreApplication::translate("LinkConfig", "工位 %1 的流程 JSON 解不开：%2").arg(strStation, err.errorString()));
    const QJsonArray arr = doc.object().value(QStringLiteral("nodes")).toArray();       // 20261031 ZJH 流程的节点数组
    for (const QJsonValue& v : arr) {  // 20261031 ZJH 逐个节点检查
        const QJsonObject node = v.toObject();  // 20261031 ZJH 这个节点的对象
        const QString strType = node.value(QStringLiteral("type")).toString();          // 20261031 ZJH 这个节点的算子类型
        if (!isMasterOnlyTool(strType)) continue;  // 20261031 ZJH 不是只许主机用的就看下一个
        // 20260914 ZJH 报文里工位、节点、算子类型三样都要有：现场拿着这句话能直接去方案里找到那一行
        return fail(QCoreApplication::translate("LinkConfig", "工位 %1 的节点「%2」用了算子 %3，而它只许主机用"
                                   "（架构文档 §8.2：PLC 是主机全线唯一出口，从机不碰 PLC）")
                        .arg(strStation, node.value(QStringLiteral("name")).toString(), strType));
    }
    return true;  // 20261031 ZJH 没有只许主机用的算子
}

// 20261031 ZJH 判断执行器串是不是指本机
bool isLocalExecutor(const QString& strExecutor) {
    // 20260914 ZJH 空也算本机：`StationDef::strExecutor` 的缺省就是 "local"，
    // 但手写的方案里可能把这个键整个省掉
    return strExecutor.isEmpty() || strExecutor == QStringLiteral("local");
}

}
