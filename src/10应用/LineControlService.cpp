// 20261015 ZJH Q13a-T4 产线控制服务（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §4.1）
#include "LineControlService.h"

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
    if (pErr) *pErr = strWhy;
    return false;
}

}   // namespace

QString lineControlConfigPath() {
    return foundation::Paths::config() + QStringLiteral("/line_control.json");   // 20261015 ZJH <root>/config/line_control.json
}

bool parseLineControlConfig(const QJsonObject& o, LineControlConfig* pOut, QString* pErr) {
    if (!pOut) return false;
    *pOut = LineControlConfig{};
    // 20261015 ZJH Q13a 评审 B-M3：认不得的键（多半是拼错）照常读其余的，但要说出来
    static const QSet<QString> s_setKnown = {QStringLiteral("enabled"), QStringLiteral("channel"), QStringLiteral("base"),
                                             QStringLiteral("pollMs"), QStringLiteral("heartbeatMs")};
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (!s_setKnown.contains(it.key())) pOut->lstWarnings << QStringLiteral("认不得的键「%1」（拼错了？）：不理").arg(it.key());   // i18n: skip（日志）
    }
    // 20261015 ZJH enabled：缺省不启用；不启用时其余键不看（留着也不报错，方便现场临时关掉）
    const QJsonValue vEnabled = o.value(QStringLiteral("enabled"));
    if (vEnabled.isUndefined() && !o.isEmpty()) pOut->lstWarnings << QStringLiteral("没写 enabled：按不启用处理");   // i18n: skip（日志）
    if (!vEnabled.isUndefined() && !vEnabled.isBool()) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：enabled 要是 true / false"));
    pOut->bEnabled = vEnabled.toBool(false);
    if (!pOut->bEnabled) return true;
    // 20261015 ZJH channel：与方案 comm 段的通道同一个格式，交给 CommConfig 校验（坏配置它会点名键）
    const QJsonValue vChannel = o.value(QStringLiteral("channel"));
    if (!vChannel.isObject()) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：缺 channel（通道）"));
    comm::CommConfig cc;   // 20261015 ZJH 包成只有一条通道的 comm 段
    QString strCommErr;
    if (!comm::CommConfig::fromJson(QJsonObject{{QStringLiteral("channels"), QJsonArray{vChannel.toObject()}}}, &cc, &strCommErr)) {
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置的通道有误：%1").arg(strCommErr));
    }
    if (cc.channels.size() != 1) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：channel 读不出一条通道"));
    pOut->channel = cc.channels.first();
    // 20261015 ZJH 控制块要读写寄存器：文本协议、ASCII 模板协议只收发文本，不行
    const QString strProto = pOut->channel.strProtocol;
    if (strProto == QStringLiteral("text") || strProto == QStringLiteral("ascii")) {
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制的通道要能读写寄存器：协议「%1」不行").arg(strProto));
    }
    // 20261015 ZJH base：非负整数
    const QJsonValue vBase = o.value(QStringLiteral("base"));
    if (!vBase.isUndefined()) {
        if (!vBase.isDouble() || vBase.toDouble() < 0 || vBase.toDouble() != static_cast<double>(vBase.toInt())) {
            return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置：base 要是不小于 0 的整数"));
        }
        pOut->nBase = vBase.toInt();
    }
    // 20261015 ZJH pollMs / heartbeatMs：钳到合理范围（控制块构造时也会钳，这里先钳好让 tooltip 说真话）；
    // Q13a 评审 B-M3：类型不对用了缺省、被钳过的都说出来
    const auto readPeriod = [&o, pOut](const char* szKey, int nDefault, int nMin, int nMax) {
        const QString strKey = QString::fromLatin1(szKey);
        const QJsonValue v = o.value(strKey);
        if (v.isUndefined()) return nDefault;
        if (!v.isDouble()) {
            pOut->lstWarnings << QStringLiteral("%1 不是数：用缺省 %2 ms").arg(strKey).arg(nDefault);   // i18n: skip（日志）
            return nDefault;
        }
        const int nRaw = v.toInt();
        const int nClamped = std::clamp(nRaw, nMin, nMax);
        if (nClamped != nRaw) pOut->lstWarnings << QStringLiteral("%1 = %2 超出 [%3, %4]：按 %5 ms").arg(strKey).arg(nRaw).arg(nMin).arg(nMax).arg(nClamped);   // i18n: skip（日志）
        return nClamped;
    };
    pOut->nPollMs = readPeriod("pollMs", 20, 5, 1000);
    pOut->nHeartbeatMs = readPeriod("heartbeatMs", 500, 100, 10000);
    // 20261015 ZJH 心跳在每拍写状态时才走：比轮询还快时实际按轮询周期走（PLC 判掉线的时限要按这个算）
    if (pOut->nHeartbeatMs < pOut->nPollMs) {
        pOut->lstWarnings << QStringLiteral("heartbeatMs %1 比 pollMs %2 还短：心跳实际按 %2 ms 走").arg(pOut->nHeartbeatMs).arg(pOut->nPollMs);   // i18n: skip（日志）
    }
    return true;
}

bool loadLineControlConfig(const QString& strPath, LineControlConfig* pOut, QString* pErr) {
    if (!pOut) return false;
    *pOut = LineControlConfig{};
    QFile f(strPath);
    if (!f.exists()) return true;   // 20261015 ZJH 没有配置文件 = 不启用（今天的行为）
    if (!f.open(QIODevice::ReadOnly)) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置读不了：%1").arg(f.errorString()));
    QJsonParseError je;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &je);
    if (je.error != QJsonParseError::NoError || !doc.isObject()) {
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制配置不是合法的 JSON 对象：%1").arg(je.errorString()));
    }
    return parseLineControlConfig(doc.object(), pOut, pErr);
}

LineControlService::LineControlService(vision::LineRuntime* pRuntime, QObject* pParent) : QObject(pParent), m_pRuntime(pRuntime) {
    // 20261015 ZJH Q13a 评审 B-I6：断线监视（界面线程，500 ms 一拍；断开连续 3 s 才报，开机连上之前那一下不算）
    m_pLinkTimer = new QTimer(this);
    m_pLinkTimer->setInterval(500);
    connect(m_pLinkTimer, &QTimer::timeout, this, &LineControlService::onLinkTick);
}

LineControlService::~LineControlService() {
    stop();   // 20261015 ZJH 线程不能带着悬空的通道跑
}

bool LineControlService::start(const LineControlConfig& cfg, QString* pErr) {
    if (!cfg.bEnabled) return true;   // 20261015 ZJH 不启用：什么都不做
    if (m_pBlock) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制已经在跑"));
    if (!m_pRuntime) return fail(pErr, QStringLiteral("产线控制没接上产线运行时"));   // i18n: skip（组合根接线错）
    // 20261015 ZJH ① 自己的通道池（只有这一条）：建不出来 = 配置错
    comm::CommConfig cc;
    cc.channels = {cfg.channel};
    auto pPool = std::make_unique<comm::CommPool>();
    QString strErr;
    if (!pPool->build(cc, &strErr)) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制的通道建不出来：%1").arg(strErr));
    comm::ICommChannel* pCh = pPool->channel(cfg.channel.strName);
    if (!pCh) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制的通道建不出来：%1").arg(cfg.channel.strName));
    // 20261015 ZJH ② 单帧字数够不够：状态块一次写 12 个字
    if (pCh->maxWordsPerRequest() < vision::LineControlBlock::requestWords()) {
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制的通道一帧最多 %1 个字，控制块一次要写 %2 个")
                              .arg(pCh->maxWordsPerRequest()).arg(vision::LineControlBlock::requestWords()));
    }
    // 20261015 ZJH Q13a 评审 B-I5：地址范围——从站的寄存器镜像要装得下整个块（30 个字），Modbus 地址是 16 位（0..65535）。
    // 不核的话每拍越界读写失败，控制块永远起不来，运行时却已「受 PLC 控制」，按钮全灰、PLC 也收不到心跳
    if (cfg.channel.bSlave && cfg.nBase + vision::lcbmap::kSpan > cfg.channel.nRegisterSize) {
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制块放不下：从站寄存器镜像 %1 个字，基址 %2 起要 %3 个字")
                              .arg(cfg.channel.nRegisterSize).arg(cfg.nBase).arg(vision::lcbmap::kSpan));
    }
    const bool bModbus = cfg.channel.strProtocol == QStringLiteral("modbusTcp") || cfg.channel.strProtocol == QStringLiteral("modbusRtu");
    if (bModbus && cfg.nBase + vision::lcbmap::kSpan - 1 > 65535) {
        return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制块越界：Modbus 地址最大 65535，基址 %1 起要 %2 个字").arg(cfg.nBase).arg(vision::lcbmap::kSpan));
    }
    // 20261015 ZJH ③ 起通道（连不上 PLC 不算失败：后上电是常态，控制块按拍重试；从站监听失败才算）
    if (!pPool->startAll(&strErr)) return fail(pErr, QCoreApplication::translate("LineControlService", "产线控制的通道起不来：%1").arg(strErr));
    auto pIo = std::make_unique<BvChannelWordIo>(cfg.channel.strName);
    pIo->bind(pCh);
    // 20261015 ZJH ④ 控制块：命令投回界面线程交给运行时。轮询线程上只投递、不碰运行时（Q13a 评审 A-M12：QPointer 不防跨线程析构）——
    // 投到本服务（界面线程的对象；轮询线程由 stop() 先收掉，本服务析构时它早已不在），到了界面线程再判运行时还在不在。
    // 本服务先没了：Qt 丢掉排着的调用，控制块停在「在忙」直到退出——只在退出时发生
    auto fnExecute = [this](vision::LineCommand eCmd, const vision::LineArgs& args, vision::LineControlBlock::DoneFn fnDone) {
        QMetaObject::invokeMethod(this, [this, eCmd, args, fnDone] {
            if (!m_pRuntime) {
                fnDone(vision::LineResult{false, vision::linecode::kBusy, QStringLiteral("产线运行时已不在")});   // i18n: skip（退出途中）
                return;
            }
            m_pRuntime->submit(eCmd, vision::LineCaller{vision::LineSource::Plc, QString()}, args, fnDone);
        }, Qt::QueuedConnection);
    };
    auto pBlock = std::make_unique<vision::LineControlBlock>(pIo.get(), cfg.nBase, cfg.nPollMs, cfg.nHeartbeatMs, fnExecute);
    m_pPool = std::move(pPool);
    m_pIo = std::move(pIo);
    m_pBlock = std::move(pBlock);
    pushStatus();   // 20261015 ZJH 第一拍就报对状态
    // 20261015 ZJH ⑤ 状态推送与自发错误
    connect(m_pRuntime, &vision::LineRuntime::stateChanged, this, &LineControlService::pushStatus);
    connect(m_pRuntime, &vision::LineRuntime::errorRaised, this, [this](const QString&, quint32 nCode, vision::LineSource eSource) {
        if (!m_pBlock) return;
        // 20261015 ZJH 照 MERLIC：只报本控制块下的命令引起的错误（那些随命令结果报、带原因命令码）与自发错误；
        // PLC 自己的命令在这里跳过免得报两遍，界面 / IO 下的命令引起的不报（状态字里看得到出错）
        if (eSource == vision::LineSource::Plc || eSource == vision::LineSource::Ui || eSource == vision::LineSource::Io) return;
        m_pBlock->raiseError(nCode);
    });
    if (!m_pBlock->start(&strErr)) {
        stop();
        return fail(pErr, strErr);
    }
    m_pRuntime->setRemoteControlled(true);   // 20261015 ZJH 受 PLC 控制：界面启停换型要先接管
    m_cfg = cfg;                             // 20261015 ZJH 记下配置（核通道冲突用）
    m_downClock.invalidate();                // 20261015 ZJH 当通着算（开机连上之前那一下由 3 s 门槛吸收）
    m_bLostReported = false;
    m_pLinkTimer->start();                   // 20261015 ZJH Q13a 评审 B-I6：断线监视
    // 20261015 ZJH 一句话：通道、地址、基址（界面 tooltip 与日志）
    const comm::ChannelConfig& ch = cfg.channel;
    const QString strWhere = ch.strTransport == QStringLiteral("serial") ? ch.serial.strPort
                           : (ch.bSlave ? QStringLiteral(":%1").arg(ch.nPort) : QStringLiteral("%1:%2").arg(ch.strHost).arg(ch.nPort));
    m_strSummary = QCoreApplication::translate("LineControlService", "PLC 字块：%1（%2 %3 · %4）· 基址 %5")
                       .arg(ch.strName, ch.bSlave ? QCoreApplication::translate("LineControlService", "从站") : QCoreApplication::translate("LineControlService", "主站"),
                            strWhere, ch.strProtocol)
                       .arg(cfg.nBase);
    QZ_LOGI("产线控制", QStringLiteral("产线控制块已起：%1，轮询 %2 ms、心跳 %3 ms").arg(m_strSummary).arg(cfg.nPollMs).arg(cfg.nHeartbeatMs));
    return true;
}

void LineControlService::stop() {
    if (m_pRuntime) disconnect(m_pRuntime, nullptr, this, nullptr);   // 20261015 ZJH 不再推状态
    if (m_pLinkTimer) m_pLinkTimer->stop();                           // 20261015 ZJH 不再监视断线
    const bool bWasActive = m_pBlock != nullptr;
    if (m_pBlock) {
        m_pBlock->stop();    // 20261015 ZJH 写停机状态、停线程（借着适配器与通道：先拆它）
        m_pBlock.reset();
    }
    if (m_pIo) {
        m_pIo->bind(nullptr);
        m_pIo.reset();
    }
    if (m_pPool) {
        m_pPool->stopAll();
        m_pPool.reset();
    }
    if (bWasActive && m_pRuntime) m_pRuntime->setRemoteControlled(false);   // 20261015 ZJH 没有 PLC 了：本机直接控制
    if (bWasActive) QZ_LOGI("产线控制", QStringLiteral("产线控制块已停"));
}

bool LineControlService::linkOk() const {
    return m_pBlock && m_pBlock->linkOk();   // 20261015 ZJH 没起 = 不通
}

QString LineControlService::linkError() const {
    return m_pBlock ? m_pBlock->linkError() : QString();
}

bool LineControlService::checkCommConflict(const QJsonObject& solutionComm, QString* pErr) const {
    if (!m_pBlock) return true;   // 20261015 ZJH 没启用：不核
    comm::CommConfig cc;          // 20261015 ZJH 方案的 comm 段（坏的由装配器自己报，这里不重复）
    if (!comm::CommConfig::fromJson(solutionComm, &cc, nullptr)) return true;
    const comm::ChannelConfig& mine = m_cfg.channel;   // 20261015 ZJH 控制块的通道
    for (const comm::ChannelConfig& ch : cc.channels) {
        // 20261015 ZJH 同一个串口：两边都只会静默重连
        if (mine.strTransport == QStringLiteral("serial") && ch.strTransport == QStringLiteral("serial")
            && mine.serial.strPort.compare(ch.serial.strPort, Qt::CaseInsensitive) == 0) {
            if (pErr) *pErr = QCoreApplication::translate("LineControlService", "方案的通道「%1」与产线控制块抢同一个串口 %2").arg(ch.strName, ch.serial.strPort);
            return false;
        }
        // 20261015 ZJH 同一个监听端口（从站 / TCP 服务端）：后起的那个监听失败
        const bool bMineListens = mine.strTransport == QStringLiteral("tcpServer") || (mine.bSlave && mine.strTransport == QStringLiteral("udp"));
        const bool bTheirsListens = ch.strTransport == QStringLiteral("tcpServer") || (ch.bSlave && ch.strTransport == QStringLiteral("udp"));
        if (bMineListens && bTheirsListens && mine.strTransport == ch.strTransport && mine.nPort == ch.nPort) {
            if (pErr) *pErr = QCoreApplication::translate("LineControlService", "方案的通道「%1」与产线控制块抢同一个监听端口 %2").arg(ch.strName).arg(ch.nPort);
            return false;
        }
    }
    return true;
}

void LineControlService::onLinkTick() {
    if (!m_pBlock) return;
    if (m_pBlock->linkOk()) {
        m_downClock.invalidate();   // 20261015 ZJH 通着
        if (m_bLostReported) {
            m_bLostReported = false;
            QZ_LOGI("产线控制", QStringLiteral("PLC 读写恢复"));
            emit linkRestored();
        }
        return;
    }
    if (!m_downClock.isValid()) m_downClock.start();   // 20261015 ZJH 开始断（单调钟：改系统时间不影响）
    if (!m_bLostReported && m_downClock.elapsed() >= 3000) {
        m_bLostReported = true;
        emit linkLost(m_pBlock->linkError());
    }
}

void LineControlService::pushStatus() {
    if (!m_pBlock || !m_pRuntime) return;
    vision::LineStatusSnapshot st;                          // 20261015 ZJH 此刻的产线状态
    st.nStateCode = m_pRuntime->stateCode();                // 20261015 ZJH MERLIC 状态码（接管时 264）
    st.nBits = m_pRuntime->statusBits();                    // 20261015 ZJH 状态位
    st.nRecipeNo = m_fnRecipeNo ? m_fnRecipeNo() : 0;      // 20261015 ZJH 当前配方号
    st.nRecipeCount = m_fnRecipeCount ? m_fnRecipeCount() : 0;   // 20261015 ZJH Q13b-T1：方案库里的配方数
    m_pBlock->setStatus(st);
}

}   // namespace quartz::app
