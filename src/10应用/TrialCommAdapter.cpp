// 20260927 ZJH ③ P2：试跑通信的组合根接线（见头文件）
#include "TrialCommAdapter.h"

#include "CommConfig.h"
#include "CommDryRun.h"
#include "ICommChannel.h"

#include <QStringList>

#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::app {

namespace {

// 20260927 ZJH 把 04通信 的校验件包成 07适配层 的接口：只转发，不加任何判断（判断都在 CommDryRun 里，有它自己的用例）
class CommDryRunAdapter final : public ui::ICommDryRun {
public:
    comm::CommDryRun dry;   // 真正干活的校验件
    bool hasChannel(const QString& strChannel, QString* pErr) const override { return dry.hasChannel(strChannel, pErr); }
    bool liveCapable(const QString& strChannel, QString* pWhyNot) const override { return dry.liveCapable(strChannel, pWhyNot); }
    bool checkWrite(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) override {
        return dry.checkWrite(strChannel, nAddress, words, pErr);
    }
    bool checkSend(const QString& strChannel, const QByteArray& data, QByteArray* pWire, QString* pErr) override {
        return dry.checkSend(strChannel, data, pWire, pErr);
    }
    bool checkRead(const QString& strChannel, int nAddress, int nCount, QString* pErr) override {
        return dry.checkRead(strChannel, nAddress, nCount, pErr);
    }
};

}   // namespace

std::shared_ptr<ui::ICommDryRun> makeCommDryRun(const QJsonObject& commSection) {
    auto pAdapter = std::make_shared<CommDryRunAdapter>();
    comm::CommConfig cfg;   // 空段合法：零条通道
    QString strErr;
    if (!comm::CommConfig::fromJson(commSection, &cfg, &strErr)) pAdapter->dry.setConfigError(strErr);   // 与装配期同一个原因
    else pAdapter->dry.build(cfg);
    return pAdapter;
}

std::shared_ptr<comm::CommPool> openTrialLivePool(const QJsonObject& commSection, QString* pErr) {
    comm::CommConfig cfg;
    QString strErr;
    if (!comm::CommConfig::fromJson(commSection, &cfg, &strErr)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::TrialCommAdapter", "方案 comm 段有误：%1").arg(strErr);
        return nullptr;
    }
    comm::CommConfig live;   // 只收能主动去连的主站
    for (comm::ChannelConfig c : cfg.channels) {
        if (c.bSlave || c.strTransport == QLatin1String("tcpServer")) continue;   // 从站 / 监听型主站：试跑不开监听
        if (c.strProtocol == QLatin1String("text")) continue;   // 20261012 ZJH Q9a：文本通道的对端是机械手，试跑不连（往它发一行可能让它动）
        c.nConnectTimeoutMs = std::clamp(c.nConnectTimeoutMs, 50, 2000);        // 钳位理由见头文件
        live.channels.push_back(c);
    }
    if (live.channels.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::TrialCommAdapter", "本方案没有能主动去连的主站通道（从站与监听型主站在试跑里只拦截，不真发）");
        return nullptr;
    }
    auto pPool = std::make_shared<comm::CommPool>();
    if (!pPool->build(live, pErr)) return nullptr;     // 建不出来（配置层面的问题）
    if (!pPool->startAll(pErr)) return nullptr;        // 主站首连失败不算失败（start 仍返回真，状态里看得见）；只有起不了线程才到这里
    return pPool;
}

QString trialLivePoolStatus(const comm::CommPool& pool, bool* pbAllConnected, bool bForAudit) {
    const QStringList lstNames = pool.channelNames();
    QStringList lstDown;   // 还没连上的
    for (const QString& strName : lstNames) {
        const comm::ICommChannel* pCh = pool.channel(strName);
        if (!pCh || pCh->state() != comm::LinkState::Connected) lstDown << strName;
    }
    if (pbAllConnected) *pbAllConnected = lstDown.isEmpty();
    if (bForAudit) {   // 20260930 ZJH P6f：审计那一份照旧中文
        QString strAudit = QStringLiteral("主站 %1 条 / 已连 %2 条").arg(lstNames.size()).arg(lstNames.size() - lstDown.size());   // i18n: skip
        if (!lstDown.isEmpty()) strAudit += QStringLiteral("（未连：%1）").arg(lstDown.join(QStringLiteral("、")));   // 点名（i18n: skip）
        return strAudit;
    }
    QString str = QCoreApplication::translate("quartz::app::TrialCommAdapter", "主站 %1 条 / 已连 %2 条").arg(lstNames.size()).arg(lstNames.size() - lstDown.size());
    if (!lstDown.isEmpty()) str += QCoreApplication::translate("quartz::app::TrialCommAdapter", "（未连：%1）").arg(lstDown.join(QCoreApplication::translate("quartz::app::TrialCommAdapter", "、")));   // 点名，别让人以为全通了
    return str;
}

}   // namespace quartz::app
