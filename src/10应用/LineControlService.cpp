// 20261015 ZJH Q13a-T4 产线控制服务（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §4.1）
#include "LineControlService.h"

#include "SolutionInterface.h"   // 20261015 ZJH Q13d-T6：类型名（exposeTypeName / exposeTypeFromName）
#include "LegacyComm.h"          // 20261102 ZJH 第 3 刀 P3（D2）：通道还写着基恩士上位链路 BV 口径（pcLinkBv）时换成普通上位链路

#include "Logger.h"   // 20261015 ZJH QZ_LOGx
#include "Paths.h"    // 20261015 ZJH 配置目录

#include <QCoreApplication>
#include <QFile>
#include <QSet>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

namespace quartz::app {

namespace {

// 20261015 ZJH 「键 xx：原因」（坏配置点名键）
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;  // 20261031 ZJH 调用方要原因才写
    return false;              // 20261031 ZJH 统一返回失败，调用处一行收尾
}

}   // namespace

// 20261031 ZJH 产线控制配置文件的完整路径
QString lineControlConfigPath() {
    return foundation::Paths::config() + QStringLiteral("/line_control.json");   // 20261015 ZJH <root>/config/line_control.json
}

// 20261031 ZJH 组一句话告诉人 PLC 怎么按号换到一份配方，按启用与起没起来分三种说法
QString recipeSwitchHowText(bool bConfigured, bool bStarted, int nBase, const QString& strConfigPath, const QString& strProblem) {
    if (!bConfigured) {   // 20261024 ZJH 没启用：指出去哪启用（数字 I/O 控制线也能准备配方：照它的接线）
        return QCoreApplication::translate("LineControlService", "产线控制块没启用（%1）：PLC 要按号换型得先启用它（用数字 I/O 控制线的照它的「准备配方」线）；都不用时在顶栏配方下拉里换")  // 20261031 ZJH 带上配置文件路径
            .arg(strConfigPath);
    }
    if (!bStarted) {   // 20261024 ZJH 配了但没起来：说原因（这时 PLC 按号换不了）
        return QCoreApplication::translate("LineControlService", "产线控制块配置了但没起来（%1）：现在 PLC 按号换不了型").arg(strProblem);  // 20261031 ZJH 带上没起来的原因
    }
    // 20261024 ZJH 起来了：照地址表说（准备配方在运行中、出错、停机时会被拒——先停线）
    return QCoreApplication::translate("LineControlService", "产线停着时，PLC 往控制块配方号（字地址 %1–%2）写这份的号、配方号有效（%3）写 1、命令码（%4）写 2「准备配方」，就换到它")
        .arg(nBase + vision::lcbmap::kRecipeId).arg(nBase + vision::lcbmap::kRecipeId + 1)
        .arg(nBase + vision::lcbmap::kRecipeInUse).arg(nBase + vision::lcbmap::kReq);
}

// 20261031 ZJH 解析 line_control.json 的对象：坏配置点名拒，可容忍的问题记进 lstWarnings
bool parseLineControlConfig(const QJsonObject& o, LineControlConfig* pOut, QString* pErr) {
    if (!pOut) return false;  // 20261031 ZJH 没给输出位置，无从解析
    *pOut = LineControlConfig{};  // 20261031 ZJH 先清成缺省，避免残留上一次的值
    // 20261015 ZJH Q13a 评审 B-M3：认不得的键（多半是拼错）照常读其余的，但要说出来
    static const QSet<QString> s_setKnown = {QStringLiteral("enabled"), QStringLiteral("channel"), QStringLiteral("base"),
                                             QStringLiteral("pollMs"), QStringLiteral("heartbeatMs"),   // 20261015 ZJH Q13a 起就有的键
                                             QStringLiteral("singleJobTimeoutMs"), QStringLiteral("results"), QStringLiteral("iterParams")};   // 20261015 ZJH Q13d-T6
    // 20261031 ZJH 逐个键核是不是认得
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (!s_setKnown.contains(it.key())) pOut->lstWarnings << QStringLiteral("认不得的键「%1」（拼错了？）：不理").arg(it.key());   // i18n: skip（日志）
    }
    // 20261015 ZJH enabled：缺省不启用；不启用时其余键不看（留着也不报错，方便现场临时关掉）
    const QJsonValue vEnabled = o.value(QStringLiteral("enabled"));  // 20261031 ZJH 启用开关
    if (vEnabled.isUndefined() && !o.isEmpty()) pOut->lstWarnings << QStringLiteral("没写 enabled：按不启用处理");   // i18n: skip（日志）
    if (!vEnabled.isUndefined() && !vEnabled.isBool()) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：enabled 要是 true / false"));  // 20261031 ZJH 写了却不是布尔：坏配置
    pOut->bEnabled = vEnabled.toBool(false);  // 20261031 ZJH 缺省不启用
    // 20261015 ZJH Q13d-T6：singleJobTimeoutMs 不启用时也读（界面「运行一次」同样按它）；不是数用缺省、超范围钳
    {
        const QJsonValue v = o.value(QStringLiteral("singleJobTimeoutMs"));   // 20261015 ZJH 单次运行超时
        if (!v.isUndefined()) {   // 20261015 ZJH 写了才读，没写保持缺省 10000
            if (!v.isDouble()) {   // 20261015 ZJH 不是数：留缺省、记一条警告
                pOut->lstWarnings << QStringLiteral("singleJobTimeoutMs 不是数：用缺省 10000 ms");   // i18n: skip（日志）
            } else {   // 20261015 ZJH 是数：钳到范围，被钳了就说
                const int nRaw = v.toInt();   // 20261015 ZJH 原值
                pOut->nSingleJobTimeoutMs = std::clamp(nRaw, 1000, 600000);   // 20261015 ZJH 1 s – 10 min
                if (pOut->nSingleJobTimeoutMs != nRaw) pOut->lstWarnings << QStringLiteral("singleJobTimeoutMs = %1 超出 [1000, 600000]：按 %2 ms").arg(nRaw).arg(pOut->nSingleJobTimeoutMs);   // i18n: skip（日志）
            }
        }
    }
    if (!pOut->bEnabled) return true;  // 20261031 ZJH 不启用：其余键不再看
    // 20261015 ZJH channel：与方案 comm 段的通道同一个格式，交给 CommConfig 校验（坏配置它会点名键）
    const QJsonValue vChannel = o.value(QStringLiteral("channel"));
    if (!vChannel.isObject()) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：缺 channel（通道）"));  // 20261031 ZJH 启用了却没通道：坏配置
    // 20261102 ZJH 第 3 刀 P3（D2）：基恩士上位链路的 BV 口径（pcLinkBv）随 BV 删了。方案里的通道装载时由 loadSolutionFile 换成 pcLink，
    // 这份机器级配置不走那里——在这里当场换（不是 BV 口径的原样交回），不然 CommConfig 不认协议、整份拒、PLC 控制块起不来。
    // 盘上的文件不改写（本函数只读配置，从不写它）：每次开机进一条告警（组合根写日志），点名没带过去的设置，说怎么改掉
    QStringList lstLost;   // 20261102 ZJH 没带过去、且和普通上位链路不一样的设置（界面语言）
    const QJsonObject channelObj = vision::legacyPcLinkBvChannelToPcLink(vChannel.toObject(), &lstLost);   // 20261102 ZJH 换过（或原样）的通道
    if (channelObj != vChannel.toObject()) {   // 20261102 ZJH 换了 = 原来是 BV 口径
        // 20261102 ZJH 没带过去的设置拼成一段（没有就空）
        const QString strLost = lstLost.isEmpty() ? QString() : QStringLiteral("，没带过去的设置：") + lstLost.join(QStringLiteral("、"));   // i18n: skip（日志）
        pOut->lstWarnings << QStringLiteral("channel 的协议 pcLinkBv（基恩士上位链路 BV 口径）已删，按普通上位链路 pcLink 读（十进制收发、结束符 CR、一帧最多 64 个字）%1；"   // i18n: skip（日志）
                                            "配置文件没改写，把 channel.protocol.type 改成 pcLink 就不再提醒").arg(strLost);   // i18n: skip（日志）
    }
    comm::CommConfig cc;   // 20261015 ZJH 包成只有一条通道的 comm 段
    QString strCommErr;    // 20261031 ZJH 通道校验失败的原因
    // 20261031 ZJH 包成只含这一条通道的 comm 段，交给 CommConfig 校验
    if (!comm::CommConfig::fromJson(QJsonObject{{QStringLiteral("channels"), QJsonArray{channelObj}}}, &cc, &strCommErr)) {
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置的通道有误：%1").arg(strCommErr));  // 20261031 ZJH 带上通道校验的原因
    }
    if (cc.channels.size() != 1) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：channel 读不出一条通道"));  // 20261031 ZJH 必须恰好读出一条
    pOut->channel = cc.channels.first();  // 20261031 ZJH 收下这条通道配置
    // 20261015 ZJH 控制块要读写寄存器：文本协议、ASCII 模板协议只收发文本，不行
    const QString strProto = pOut->channel.strProtocol;  // 20261031 ZJH 通道协议名
    if (strProto == QStringLiteral("text") || strProto == QStringLiteral("ascii")) {  // 20261031 ZJH 文本类协议读写不了寄存器
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制的通道要能读写寄存器：协议「%1」不行").arg(strProto));  // 20261031 ZJH 点名协议
    }
    // 20261015 ZJH base：非负整数
    const QJsonValue vBase = o.value(QStringLiteral("base"));  // 20261031 ZJH 控制块在寄存器里的起始字地址
    if (!vBase.isUndefined()) {  // 20261031 ZJH 写了才读，没写用缺省
        if (!vBase.isDouble() || vBase.toDouble() < 0 || vBase.toDouble() != static_cast<double>(vBase.toInt())) {  // 20261031 ZJH 不是数、负数或带小数都不行
            return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：base 要是不小于 0 的整数"));        // 20261031 ZJH 坏配置
        }
        pOut->nBase = vBase.toInt();  // 20261031 ZJH 收下基址
    }
    // 20261015 ZJH pollMs / heartbeatMs：钳到合理范围（控制块构造时也会钳，这里先钳好让 tooltip 说真话）；
    // Q13a 评审 B-M3：类型不对用了缺省、被钳过的都说出来
    // 20261031 ZJH 读一个周期键：没写用缺省，不是数用缺省并提醒，超范围钳并提醒
    const auto readPeriod = [&o, pOut](const char* szKey, int nDefault, int nMin, int nMax) {
        const QString strKey = QString::fromLatin1(szKey);  // 20261031 ZJH 键名转成 QString
        const QJsonValue v = o.value(strKey);               // 20261031 ZJH 取值
        if (v.isUndefined()) return nDefault;               // 20261031 ZJH 没写：缺省
        if (!v.isDouble()) {  // 20261031 ZJH 不是数：缺省并提醒
            pOut->lstWarnings << QStringLiteral("%1 不是数：用缺省 %2 ms").arg(strKey).arg(nDefault);   // i18n: skip（日志）
            return nDefault;  // 20261031 ZJH 交回缺省
        }
        const int nRaw = v.toInt();  // 20261031 ZJH 原值
        const int nClamped = std::clamp(nRaw, nMin, nMax);  // 20261031 ZJH 钳到范围
        if (nClamped != nRaw) pOut->lstWarnings << QStringLiteral("%1 = %2 超出 [%3, %4]：按 %5 ms").arg(strKey).arg(nRaw).arg(nMin).arg(nMax).arg(nClamped);   // i18n: skip（日志）
        return nClamped;             // 20261031 ZJH 交回钳过的值
    };
    pOut->nPollMs = readPeriod("pollMs", 20, 5, 1000);  // 20261031 ZJH 轮询周期：缺省 20 ms，5 到 1000
    pOut->nHeartbeatMs = readPeriod("heartbeatMs", 500, 100, 10000);     // 20261031 ZJH 心跳周期：缺省 500 ms，100 到 10000
    // 20261015 ZJH Q13d-T6：每类型预留几个（BOOL / INT / DINT / REAL / STRING，0–256；不是整数拒、超范围钳并说）
    const auto readCounts = [pOut, pErr](const QJsonObject& obj, const QString& strSection, vision::LineTypeCounts* pCounts, const QSet<QString>& setExtra) {
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {   // 20261015 ZJH 认不得的键说出来
            vision::ExposeType e = vision::ExposeType::Real;   // 20261015 ZJH 只作 exposeTypeFromName 的输出槽，值不用
            // 20261015 ZJH 既不是类型名、也不是本段允许的别的键（如 results 的 mode）：记警告、不理
            if (!vision::exposeTypeFromName(it.key(), &e) && !setExtra.contains(it.key())) pOut->lstWarnings << QStringLiteral("%1 里认不得的键「%2」：不理").arg(strSection, it.key());   // i18n: skip（日志）
        }
        // 20261015 ZJH 五种类型逐个读预留个数
        for (const vision::ExposeType e : {vision::ExposeType::Bool, vision::ExposeType::Int, vision::ExposeType::DInt, vision::ExposeType::Real, vision::ExposeType::String}) {
            const QJsonValue v = obj.value(vision::exposeTypeName(e));   // 20261015 ZJH 按大写类型名取
            if (v.isUndefined()) continue;   // 20261015 ZJH 没写 = 0
            if (!v.isDouble() || v.toDouble() != static_cast<double>(v.toInt())) {   // 20261015 ZJH 不是数，或带小数 / 超出 int：不是整数
                if (pErr) *pErr = QCoreApplication::translate("LineControlService", "产线控制配置：%1.%2 要是整数").arg(strSection, vision::exposeTypeName(e));   // 20261015 ZJH 点名段与类型
                return false;   // 20261015 ZJH 坏配置：整份拒
            }
            const int nRaw = v.toInt();   // 20261015 ZJH 原值
            pCounts->set(e, nRaw);        // 20261015 ZJH 钳到 [0, 256]
            // 20261015 ZJH 钳后与原值不同 = 被钳过：记警告
            if (pCounts->of(e) != nRaw) pOut->lstWarnings << QStringLiteral("%1.%2 = %3 超出 [0, %4]：按 %5").arg(strSection, vision::exposeTypeName(e)).arg(nRaw).arg(vision::kLcbMaxPerType).arg(pCounts->of(e));   // i18n: skip（日志）
        }
        return true;   // 20261015 ZJH 这一段读完没毛病
    };
    vision::LineTypeCounts resCounts;    // 20261015 ZJH 结果区预留
    vision::LineTypeCounts iterCounts;   // 20261015 ZJH 迭代参数区预留
    const QJsonValue vRes = o.value(QStringLiteral("results"));   // 20261015 ZJH 结果区
    if (!vRes.isUndefined()) {   // 20261015 ZJH 写了 results 段才读；没写全按缺省（预留全 0）
        if (!vRes.isObject()) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：results 要是对象"));   // 20261015 ZJH 类型不对：整份拒
        const QJsonObject r = vRes.toObject();   // 20261015 ZJH results 段对象
        const QString strMode = r.value(QStringLiteral("mode")).toString(QStringLiteral("dequeue"));   // 20261015 ZJH 结果模式
        if (strMode != QStringLiteral("dequeue") && strMode != QStringLiteral("freeRun")) {   // 20261015 ZJH 只认两种模式
            return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：results.mode 只能是 dequeue / freeRun（写的是「%1」）").arg(strMode));   // 20261015 ZJH 点名写错的值
        }
        pOut->results.bDequeue = strMode == QStringLiteral("dequeue");   // 20261015 ZJH 出队模式为真，freeRun 为假
        const auto readInt = [&r, pOut](const char* szKey, int nDefault, int nMin, int nMax) {   // 20261015 ZJH 读一个整数键（钳范围）
            const QString strKey = QString::fromLatin1(szKey);   // 20261015 ZJH 键名转成 QString（取值、写警告都用）
            const QJsonValue v = r.value(strKey);   // 20261015 ZJH 取值
            if (v.isUndefined()) return nDefault;   // 20261015 ZJH 没写：用缺省
            if (!v.isDouble()) {   // 20261015 ZJH 不是数：用缺省并记警告
                pOut->lstWarnings << QStringLiteral("results.%1 不是数：用缺省 %2").arg(strKey).arg(nDefault);   // i18n: skip（日志）
                return nDefault;   // 20261015 ZJH 交回缺省
            }
            const int nClamped = std::clamp(v.toInt(), nMin, nMax);   // 20261015 ZJH 钳到 [nMin, nMax]
            if (nClamped != v.toInt()) pOut->lstWarnings << QStringLiteral("results.%1 = %2 超出 [%3, %4]：按 %5").arg(strKey).arg(v.toInt()).arg(nMin).arg(nMax).arg(nClamped);   // i18n: skip（日志）
            return nClamped;   // 20261015 ZJH 交回钳过的值
        };
        pOut->results.nCapacity = readInt("capacity", 10, 1, 1000);   // 20261015 ZJH 出队容量：缺省 10，1–1000
        pOut->results.nDequeueTimeoutMs = readInt("dequeueTimeoutMs", 1000, 10, 60000);   // 20261015 ZJH 出队超时：缺省 1000 ms，10 ms–60 s
        // 20261015 ZJH 读结果区各类型预留；mode / capacity / dequeueTimeoutMs 是本段合法的非类型键，不当认不得报
        if (!readCounts(r, QStringLiteral("results"), &resCounts, {QStringLiteral("mode"), QStringLiteral("capacity"), QStringLiteral("dequeueTimeoutMs")})) return false;
    }
    const QJsonValue vIter = o.value(QStringLiteral("iterParams"));   // 20261015 ZJH 迭代参数区
    if (!vIter.isUndefined()) {   // 20261015 ZJH 写了 iterParams 段才读
        if (!vIter.isObject()) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：iterParams 要是对象"));   // 20261015 ZJH 类型不对：整份拒
        if (!readCounts(vIter.toObject(), QStringLiteral("iterParams"), &iterCounts, {})) return false;   // 20261015 ZJH 读各类型预留；本段除类型名外没有别的键
    }
    pOut->results.layout = vision::LineControlLayout(resCounts, iterCounts);   // 20261015 ZJH 按两区预留排出整块地址布局
    // 20261015 ZJH 心跳在每拍写状态时才走：比轮询还快时实际按轮询周期走（PLC 判掉线的时限要按这个算）
    if (pOut->nHeartbeatMs < pOut->nPollMs) {
        pOut->lstWarnings << QStringLiteral("heartbeatMs %1 比 pollMs %2 还短：心跳实际按 %2 ms 走").arg(pOut->nHeartbeatMs).arg(pOut->nPollMs);   // i18n: skip（日志）
    }
    return true;  // 20261031 ZJH 读完，可能带警告
}

// 20261031 ZJH 读产线控制配置文件：没有文件按不启用，读不了或不是 JSON 就拒
bool loadLineControlConfig(const QString& strPath, LineControlConfig* pOut, QString* pErr) {
    if (!pOut) return false;        // 20261031 ZJH 没给输出位置，无从读
    *pOut = LineControlConfig{};    // 20261031 ZJH 先清成缺省
    QFile f(strPath);               // 20261031 ZJH 配置文件
    if (!f.exists()) return true;   // 20261015 ZJH 没有配置文件 = 不启用（今天的行为）
    if (!f.open(QIODevice::ReadOnly)) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置读不了：%1").arg(f.errorString()));  // 20261031 ZJH 打不开：带上系统原因
    QJsonParseError je;             // 20261031 ZJH JSON 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &je);  // 20261031 ZJH 整份读进来解析
    if (je.error != QJsonParseError::NoError || !doc.isObject()) {        // 20261031 ZJH 解析失败或顶层不是对象
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置不是合法的 JSON 对象：%1").arg(je.errorString()));  // 20261031 ZJH 带上解析错误
    }
    return parseLineControlConfig(doc.object(), pOut, pErr);              // 20261031 ZJH 交给解析函数逐键核
}

// 20261031 ZJH 只建断线监视定时器，不开通道，start 才真起来
LineControlService::LineControlService(vision::LineRuntime* pRuntime, QObject* pParent) : QObject(pParent), m_pRuntime(pRuntime) {
    // 20261015 ZJH Q13a 评审 B-I6：断线监视（界面线程，500 ms 一拍；断开连续 3 s 才报，开机连上之前那一下不算）
    m_pLinkTimer = new QTimer(this);  // 20261031 ZJH 归本服务所有，随它析构
    m_pLinkTimer->setInterval(500);   // 20261031 ZJH 每 500 ms 看一次读写通不通
    connect(m_pLinkTimer, &QTimer::timeout, this, &LineControlService::onLinkTick);  // 20261031 ZJH 每拍走 onLinkTick
}

// 20261031 ZJH 析构先停，保证线程不再碰通道
LineControlService::~LineControlService() {
    stop();   // 20261015 ZJH 线程不能带着悬空的通道跑
}

// 20261031 ZJH 按配置起控制块：建通道池、核地址范围、起通道与控制块线程、接状态推送
bool LineControlService::start(const LineControlConfig& cfg, QString* pErr) {
    if (!cfg.bEnabled) return true;   // 20261015 ZJH 不启用：什么都不做
    if (m_pBlock) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制已经在跑"));  // 20261031 ZJH 不许重复起
    if (!m_pRuntime) return fail(pErr, QStringLiteral("产线控制没接上产线运行时"));   // i18n: skip（组合根接线错）
    // 20261015 ZJH ① 自己的通道池（只有这一条）：建不出来 = 配置错
    comm::CommConfig cc;
    cc.channels = {cfg.channel};  // 20261031 ZJH 只放控制块这一条通道
    auto pPool = std::make_unique<comm::CommPool>();  // 20261031 ZJH 本服务专用的通道池
    QString strErr;               // 20261031 ZJH 下面几步共用的失败原因
    if (!pPool->build(cc, &strErr)) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制的通道建不出来：%1").arg(strErr));  // 20261031 ZJH 建通道失败：带上原因
    comm::ICommChannel* pCh = pPool->channel(cfg.channel.strName);  // 20261031 ZJH 按名字取出刚建的通道
    if (!pCh) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制的通道建不出来：%1").arg(cfg.channel.strName));           // 20261031 ZJH 取不到：点名通道
    // 20261015 ZJH ② 单帧字数够不够：状态块一次写 20 个字（Q13d 起 B+10..29；20261015 ZJH Q13d 评审 A-M10 改）
    if (pCh->maxWordsPerRequest() < vision::LineControlBlock::requestWords()) {
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制的通道一帧最多 %1 个字，控制块一次要写 %2 个")  // 20261031 ZJH 一帧装不下整块状态：点名两个字数
                              .arg(pCh->maxWordsPerRequest()).arg(vision::LineControlBlock::requestWords()));
    }
    // 20261015 ZJH Q13a 评审 B-I5：地址范围——从站的寄存器镜像要装得下整个块（30 个字），Modbus 地址是 16 位（0..65535）。
    // 不核的话每拍越界读写失败，控制块永远起不来，运行时却已「受 PLC 控制」，按钮全灰、PLC 也收不到心跳
    // 20261015 ZJH Q13d-T6：跨度按配置算（固定块 30 + 结果区 + 迭代参数区）
    const int nSpan = cfg.results.layout.span();   // 20261015 ZJH 整个控制块占几个字
    if (cfg.channel.bSlave && cfg.nBase + nSpan > cfg.channel.nRegisterSize) {   // 20261015 ZJH 从站：基址 + 跨度超出寄存器镜像大小，装不下
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制块放不下：从站寄存器镜像 %1 个字，基址 %2 起要 %3 个字")
                              .arg(cfg.channel.nRegisterSize).arg(cfg.nBase).arg(nSpan));   // 20261015 ZJH 点名镜像大小、基址与跨度
    }
    const bool bModbus = cfg.channel.strProtocol == QStringLiteral("modbusTcp") || cfg.channel.strProtocol == QStringLiteral("modbusRtu");            // 20261031 ZJH Modbus TCP 与 RTU 的寄存器地址都是 16 位
    if (bModbus && cfg.nBase + nSpan - 1 > 65535) {   // 20261015 ZJH Modbus：块最后一个字的地址超出 16 位
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制块越界：Modbus 地址最大 65535，基址 %1 起要 %2 个字").arg(cfg.nBase).arg(nSpan));   // 20261015 ZJH 点名基址与跨度
    }
    // 20261015 ZJH ③ 起通道（连不上 PLC 不算失败：后上电是常态，控制块按拍重试；从站监听失败才算）
    if (!pPool->startAll(&strErr)) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制的通道起不来：%1").arg(strErr));
    auto pIo = std::make_unique<ChannelWordIo>(cfg.channel.strName);  // 20261031 ZJH 字读写适配器，控制块经它读写寄存器
    pIo->bind(pCh);  // 20261031 ZJH 适配器绑到这条通道
    // 20261015 ZJH ④ 控制块：命令投回界面线程交给运行时。轮询线程上只投递、不碰运行时（Q13a 评审 A-M12：QPointer 不防跨线程析构）——
    // 投到本服务（界面线程的对象；轮询线程由 stop() 先收掉，本服务析构时它早已不在），到了界面线程再判运行时还在不在。
    // 本服务先没了：Qt 丢掉排着的调用，控制块停在「在忙」直到退出——只在退出时发生
    auto fnExecute = [this](vision::LineCommand eCmd, const vision::LineArgs& args, vision::LineControlBlock::DoneFn fnDone) {
        // 20261031 ZJH 排队到界面线程执行，轮询线程不等
        QMetaObject::invokeMethod(this, [this, eCmd, args, fnDone] {
            if (!m_pRuntime) {  // 20261031 ZJH 运行时已析构，按忙回给 PLC
                fnDone(vision::LineResult{false, vision::linecode::kBusy, QStringLiteral("产线运行时已不在")});   // i18n: skip（退出途中）
                return;         // 20261031 ZJH 不再下发
            }
            m_pRuntime->submit(eCmd, vision::LineCaller{vision::LineSource::Plc, QString()}, args, fnDone);  // 20261031 ZJH 以 PLC 的名义提交命令，完成后回调 fnDone
        }, Qt::QueuedConnection);
    };
    // 20261031 ZJH 建控制块：适配器、基址、轮询与心跳周期、命令执行函数
    auto pBlock = std::make_unique<vision::LineControlBlock>(pIo.get(), cfg.nBase, cfg.nPollMs, cfg.nHeartbeatMs, fnExecute);
    {   // 20261015 ZJH 局部块：opt 只在这里用
        vision::LineResultOptions opt = cfg.results;          // 20261015 ZJH Q13d-T6：结果区配置
        opt.nMaxWordsPerRequest = pCh->maxWordsPerRequest();  // 20261015 ZJH 结果区、迭代参数区按通道单帧上限分笔
        pBlock->setResultOptions(opt);   // 20261015 ZJH 交给控制块
    }
    m_pPool = std::move(pPool);          // 20261031 ZJH 通道池交给成员保管
    m_pIo = std::move(pIo);              // 20261031 ZJH 适配器交给成员保管
    m_pBlock = std::move(pBlock);        // 20261031 ZJH 控制块交给成员保管
    pushStatus();   // 20261015 ZJH 第一拍就报对状态
    // 20261015 ZJH Q13d-T6：收件箱挂到汇集器（共享所有权：控制块先没了，晚到的结果只进箱子）；清单变了重核预留
    if (m_pHub) {   // 20261015 ZJH 接了汇集器才挂
        m_pHub->addInbox(m_pBlock->resultInbox());   // 20261015 ZJH 控制块的结果收件箱挂到汇集器
        m_pHub->setLayoutListener([this] { checkResultReserve(); });   // 20261015 ZJH 界面线程上调（stop 时摘掉）
    }
    // 20261015 ZJH ⑤ 状态推送与自发错误
    // 20261031 ZJH 产线状态一变就推给控制块
    connect(m_pRuntime, &vision::LineRuntime::stateChanged, this, &LineControlService::pushStatus);
    // 20261031 ZJH 运行时报错时决定要不要写进控制块的错误区
    connect(m_pRuntime, &vision::LineRuntime::errorRaised, this, [this](const QString&, quint32 nCode, vision::LineSource eSource) {
        if (!m_pBlock) return;  // 20261031 ZJH 已停，不报
        // 20261015 ZJH 照 MERLIC：只报本控制块下的命令引起的错误（那些随命令结果报、带原因命令码）与自发错误；
        // PLC 自己的命令在这里跳过免得报两遍，界面 / IO 下的命令引起的不报（状态字里看得到出错）
        // 20261020 ZJH Q15a：通讯插件下的命令同理（插件自己收 Error / ActionDone 事件）
        if (eSource == vision::LineSource::Plc || eSource == vision::LineSource::Ui || eSource == vision::LineSource::Io || eSource == vision::LineSource::Plugin) return;
        m_pBlock->raiseError(nCode);  // 20261031 ZJH 自发错误写进控制块
    });
    // 20261031 ZJH 起控制块线程，起不来就整个撤掉
    if (!m_pBlock->start(&strErr)) {
        stop();                       // 20261031 ZJH 拆掉已建的控制块、适配器与通道池
        return fail(pErr, strErr);    // 20261031 ZJH 交回控制块的原因
    }
    m_pRuntime->setRemoteControlled(vision::LineSource::Plc, true);   // 20261015 ZJH 受 PLC 控制：界面启停换型要先接管（Q13e：只报 PLC 那一份）
    m_cfg = cfg;                             // 20261015 ZJH 记下配置（核通道冲突用）
    m_downClock.invalidate();                // 20261015 ZJH 当通着算（开机连上之前那一下由 3 s 门槛吸收）
    m_bLostReported = false;                 // 20261031 ZJH 还没报过断线
    m_pLinkTimer->start();                   // 20261015 ZJH Q13a 评审 B-I6：断线监视
    m_strShortReported.clear();              // 20261015 ZJH Q13d-T6：重新起来，重核一遍
    checkResultReserve();                    // 20261015 ZJH 按此刻的清单核结果区预留
    // 20261015 ZJH 一句话：通道、地址、基址（界面 tooltip 与日志）
    const comm::ChannelConfig& ch = cfg.channel;
    const QString strWhere = ch.strTransport == QStringLiteral("serial") ? ch.serial.strPort  // 20261031 ZJH 串口报端口名，从站报监听端口，主站报主机与端口
                           // 20261110 ZJH MELSEC 板卡报通道号与目标网络 / 站号（没有主机与端口）
                           : ch.strTransport == QStringLiteral("melsecBoard") ? QCoreApplication::translate("LineControlService", "板卡通道 %1 网络 %2 站 %3").arg(ch.nBoardChannel).arg(ch.nBoardNetwork).arg(ch.nBoardStation)
                           : (ch.bSlave ? QStringLiteral(":%1").arg(ch.nPort) : QStringLiteral("%1:%2").arg(ch.strHost).arg(ch.nPort));
    m_strSummary = QCoreApplication::translate("LineControlService", "PLC 字块：%1（%2 %3 · %4）· 基址 %5")
                       .arg(ch.strName, ch.bSlave ? QCoreApplication::translate("LineControlService", "从站") : QCoreApplication::translate("LineControlService", "主站"),
                            strWhere, ch.strProtocol)
                       .arg(cfg.nBase);
    QZ_LOGI("产线控制", QStringLiteral("产线控制块已起：%1，轮询 %2 ms、心跳 %3 ms").arg(m_strSummary).arg(cfg.nPollMs).arg(cfg.nHeartbeatMs));  // 20261031 ZJH 起好后记一条日志
    return true;  // 20261031 ZJH 起来了
}

// 20261031 ZJH 停控制块：先断推送与监听，再按控制块、适配器、通道池的顺序拆
void LineControlService::stop() {
    if (m_pRuntime) disconnect(m_pRuntime, nullptr, this, nullptr);   // 20261015 ZJH 不再推状态
    if (m_pHub && m_pBlock) m_pHub->setLayoutListener({});            // 20261015 ZJH Q13d-T6：摘掉清单监听（它捕着本服务）
    if (m_pLinkTimer) m_pLinkTimer->stop();                           // 20261015 ZJH 不再监视断线
    const bool bWasActive = m_pBlock != nullptr;                      // 20261031 ZJH 记下原来在不在跑，决定要不要撤受控与记日志
    if (m_pBlock) {          // 20261031 ZJH 在跑才停
        m_pBlock->stop();    // 20261015 ZJH 写停机状态、停线程（借着适配器与通道：先拆它）
        m_pBlock.reset();    // 20261031 ZJH 释放控制块
    }
    if (m_pIo) {             // 20261031 ZJH 有适配器才解绑
        m_pIo->bind(nullptr);  // 20261031 ZJH 先解绑通道，避免悬空
        m_pIo.reset();         // 20261031 ZJH 释放适配器
    }
    if (m_pPool) {             // 20261031 ZJH 有通道池才停
        m_pPool->stopAll();    // 20261031 ZJH 停全部通道
        m_pPool.reset();       // 20261031 ZJH 释放通道池
    }
    // 20261015 ZJH 没有 PLC 了：本机直接控制。Q13e-T1：只撤 PLC 那一份（IO 控制线还在就照旧受控、接管照旧）
    if (bWasActive && m_pRuntime) m_pRuntime->setRemoteControlled(vision::LineSource::Plc, false);
    if (bWasActive) QZ_LOGI("产线控制", QStringLiteral("产线控制块已停"));  // 20261031 ZJH 原来在跑才记日志
}

// 20261031 ZJH 最近一拍读写成没成
bool LineControlService::linkOk() const {
    return m_pBlock && m_pBlock->linkOk();   // 20261015 ZJH 没起 = 不通
}

// 20261031 ZJH 最近一次读写失败的原文，没起时为空
QString LineControlService::linkError() const {
    return m_pBlock ? m_pBlock->linkError() : QString();  // 20261031 ZJH 没起交空串
}

// 20261031 ZJH 核方案的 comm 段会不会与控制块抢同一个串口或监听端口
bool LineControlService::checkCommConflict(const QJsonObject& solutionComm, QString* pErr) const {
    if (!m_pBlock) return true;   // 20261015 ZJH 没启用：不核
    comm::CommConfig cc;          // 20261015 ZJH 方案的 comm 段（坏的由装配器自己报，这里不重复）
    if (!comm::CommConfig::fromJson(solutionComm, &cc, nullptr)) return true;  // 20261031 ZJH 方案 comm 段解析不了就不核，由装配器报
    const comm::ChannelConfig& mine = m_cfg.channel;   // 20261015 ZJH 控制块的通道
    for (const comm::ChannelConfig& ch : cc.channels) {                        // 20261031 ZJH 逐条比方案里的通道
        // 20261015 ZJH 同一个串口：两边都只会静默重连
        if (mine.strTransport == QStringLiteral("serial") && ch.strTransport == QStringLiteral("serial")
            && mine.serial.strPort.compare(ch.serial.strPort, Qt::CaseInsensitive) == 0) {
            if (pErr) *pErr = QCoreApplication::translate("LineControlService", "方案的通道「%1」与产线控制块抢同一个串口 %2").arg(ch.strName, ch.serial.strPort);  // 20261031 ZJH 点名方案通道与串口
            return false;  // 20261031 ZJH 冲突
        }
        // 20261015 ZJH 同一个监听端口（从站 / TCP 服务端）：后起的那个监听失败
        const bool bMineListens = mine.strTransport == QStringLiteral("tcpServer") || (mine.bSlave && mine.strTransport == QStringLiteral("udp"));  // 20261031 ZJH 控制块的通道是不是在监听
        const bool bTheirsListens = ch.strTransport == QStringLiteral("tcpServer") || (ch.bSlave && ch.strTransport == QStringLiteral("udp"));      // 20261031 ZJH 方案这条通道是不是在监听
        if (bMineListens && bTheirsListens && mine.strTransport == ch.strTransport && mine.nPort == ch.nPort) {  // 20261031 ZJH 同一种监听方式、同一个端口才算抢
            if (pErr) *pErr = QCoreApplication::translate("LineControlService", "方案的通道「%1」与产线控制块抢同一个监听端口 %2").arg(ch.strName).arg(ch.nPort);        // 20261031 ZJH 点名方案通道与端口
            return false;  // 20261031 ZJH 冲突
        }
    }
    return true;           // 20261031 ZJH 没有冲突
}

// 20261031 ZJH 断线监视的一拍：断开连续 3 s 发 linkLost，恢复时发 linkRestored
void LineControlService::onLinkTick() {
    if (!m_pBlock) return;          // 20261031 ZJH 没起，不监视
    if (m_pBlock->linkOk()) {       // 20261031 ZJH 这一拍通着
        m_downClock.invalidate();   // 20261015 ZJH 通着
        if (m_bLostReported) {      // 20261031 ZJH 之前报过断线，要撤
            m_bLostReported = false;  // 20261031 ZJH 记成没报过
            QZ_LOGI("产线控制", QStringLiteral("PLC 读写恢复"));  // 20261031 ZJH 恢复留日志
            emit linkRestored();      // 20261031 ZJH 组合根撤掉那条报警
        }
        return;                       // 20261031 ZJH 通着，不往下看
    }
    if (!m_downClock.isValid()) m_downClock.start();   // 20261015 ZJH 开始断（单调钟：改系统时间不影响）
    if (!m_bLostReported && m_downClock.elapsed() >= 3000) {  // 20261031 ZJH 没报过且断够 3 s 才报
        m_bLostReported = true;                        // 20261031 ZJH 同一次断线只报一次
        emit linkLost(m_pBlock->linkError());          // 20261031 ZJH 带上最近一次读写错误
    }
}

// 20261031 ZJH 把运行时此刻的状态写进控制块的状态区
void LineControlService::pushStatus() {
    if (!m_pBlock || !m_pRuntime) return;                   // 20261031 ZJH 没起或运行时已不在，不推
    vision::LineStatusSnapshot st;                          // 20261015 ZJH 此刻的产线状态
    st.nStateCode = m_pRuntime->stateCode();                // 20261015 ZJH MERLIC 状态码（接管时 264）
    st.nBits = m_pRuntime->statusBits();                    // 20261015 ZJH 状态位
    st.nRecipeNo = m_fnRecipeNo ? m_fnRecipeNo() : 0;      // 20261015 ZJH 当前配方号
    st.nRecipeCount = m_fnRecipeCount ? m_fnRecipeCount() : 0;   // 20261015 ZJH Q13b-T1：方案库里的配方数
    st.nRunningJobId = m_pRuntime->runningJobId();         // 20261015 ZJH Q13d-T6：运行中作业号
    m_pBlock->setStatus(st);  // 20261031 ZJH 交给控制块，下一拍写给 PLC
}

// 20261015 ZJH 核结果区 / 迭代参数区预留够不够：不够就记警告并发 resultAreaShort（同一份只报一次）
void LineControlService::checkResultReserve() {
    if (!m_pBlock || !m_pHub) return;   // 20261015 ZJH 没起 / 没接汇集器
    const QStringList lst = m_pBlock->resultOptions().layout.overReserved(m_pHub->layout(), true);   // 20261015 ZJH 位号超出结果区预留的开放结果
    // 20261015 ZJH 没超就空串，超了拼成一句点名
    QString strWhy = lst.isEmpty() ? QString()
        : QCoreApplication::translate("LineControlService", "这些开放结果的位号超出 PLC 结果区的预留，PLC 读不到（改 line_control.json 的 results 后重启）：%1").arg(lst.join(QCoreApplication::translate("LineControlService", "；")));
    // 20261015 ZJH Q13d 评审 B-I2 / A-M6：开放参数的位号超出迭代参数区预留——PLC 永远写不到它（设计 R8 也要点名）
    if (m_fnExposes) {   // 20261015 ZJH 组合根给了取开放项的函数才核
        QVector<vision::ExposeItem> vecParams;   // 20261015 ZJH 只要参数
        for (const vision::ExposeItem& it : m_fnExposes()) {   // 20261015 ZJH 遍历全方案开放项
            if (it.eKind == vision::ExposeKind::Param) vecParams.push_back(it);   // 20261015 ZJH 只收参数，结果不要
        }
        const QStringList lstIter = m_pBlock->resultOptions().layout.overReserved(vecParams, false);   // 20261015 ZJH 按迭代参数区预留核
        if (!lstIter.isEmpty()) {   // 20261015 ZJH 有超出的：拼一句点名
            // 20261015 ZJH 迭代参数区那一句：点名 PLC 写不到的开放参数
            const QString strIter = QCoreApplication::translate("LineControlService", "这些开放参数的位号超出 PLC 迭代参数区的预留，PLC 写不到（改 line_control.json 的 iterParams 后重启）：%1")
                                        .arg(lstIter.join(QCoreApplication::translate("LineControlService", "；")));   // 20261015 ZJH 超出的项用「；」连起来
            strWhy = strWhy.isEmpty() ? strIter : strWhy + QCoreApplication::translate("LineControlService", "；") + strIter;   // 20261015 ZJH 两句并成一条报
        }
    }
    if (strWhy == m_strShortReported) return;   // 20261015 ZJH 同一份不重报
    m_strShortReported = strWhy;                 // 20261015 ZJH 记下
    if (strWhy.isEmpty()) return;                // 20261015 ZJH 够了
    QZ_LOGW("产线控制", strWhy);   // 20261015 ZJH 记警告日志
    emit resultAreaShort(strWhy);                // 20261015 ZJH 组合根进报警台账
}

}   // namespace quartz::app
