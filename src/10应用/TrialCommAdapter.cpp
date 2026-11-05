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
    bool hasChannel(const QString& strChannel, QString* pErr) const override { return dry.hasChannel(strChannel, pErr); }  // 20261031 ZJH 有没有这条通道，原样转发
    bool liveCapable(const QString& strChannel, QString* pWhyNot) const override { return dry.liveCapable(strChannel, pWhyNot); }  // 20261031 ZJH 这条通道能不能真发，原样转发
    // 20261031 ZJH 写字校验，原样转发
    bool checkWrite(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) override {
        return dry.checkWrite(strChannel, nAddress, words, pErr);  // 20261031 ZJH 交回校验件的结论
    }
    // 20261031 ZJH 发送校验，原样转发，pWire 回填实际上线的字节
    bool checkSend(const QString& strChannel, const QByteArray& data, QByteArray* pWire, QString* pErr) override {
        return dry.checkSend(strChannel, data, pWire, pErr);       // 20261031 ZJH 交回校验件的结论
    }
    // 20261031 ZJH 读字校验，原样转发
    bool checkRead(const QString& strChannel, int nAddress, int nCount, QString* pErr) override {
        return dry.checkRead(strChannel, nAddress, nCount, pErr);  // 20261031 ZJH 交回校验件的结论
    }
};

}   // namespace

// 20261031 ZJH 按 comm 段造一份试跑校验件
std::shared_ptr<ui::ICommDryRun> makeCommDryRun(const QJsonObject& commSection) {
    auto pAdapter = std::make_shared<CommDryRunAdapter>();  // 20261031 ZJH 每次新建一份，不复用
    comm::CommConfig cfg;   // 空段合法：零条通道
    QString strErr;         // 20261031 ZJH comm 段解析失败的原因
    if (!comm::CommConfig::fromJson(commSection, &cfg, &strErr)) pAdapter->dry.setConfigError(strErr);   // 与装配期同一个原因
    else pAdapter->dry.build(cfg);  // 20261031 ZJH 解析成功：按配置建校验表
    return pAdapter;                // 20261031 ZJH 交回校验件（解析失败的也交回，调用时报原因）
}

// 20261031 ZJH 建试跑自有的真通道池并起线程
std::shared_ptr<comm::CommPool> openTrialLivePool(const QJsonObject& commSection, QString* pErr) {
    comm::CommConfig cfg;  // 20261031 ZJH comm 段解析结果
    QString strErr;        // 20261031 ZJH 解析失败的原因
    if (!comm::CommConfig::fromJson(commSection, &cfg, &strErr)) {  // 20261031 ZJH comm 段解析失败
        // 20261031 ZJH 把解析原因带给调用方
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::TrialCommAdapter", "方案 comm 段有误：%1").arg(strErr);
        return nullptr;      // 20261031 ZJH 解析失败不建池
    }
    comm::CommConfig live;   // 只收能主动去连的主站
    // 20261031 ZJH 逐条挑出能主动去连的主站（按值拷，下面要改超时）
    for (comm::ChannelConfig c : cfg.channels) {
        if (c.bSlave || c.strTransport == QLatin1String("tcpServer")) continue;   // 从站 / 监听型主站：试跑不开监听
        if (c.strProtocol == QLatin1String("text")) continue;   // 20261012 ZJH Q9a：文本通道的对端是机械手，试跑不连（往它发一行可能让它动）
        c.nConnectTimeoutMs = std::clamp(c.nConnectTimeoutMs, 50, 2000);        // 钳位理由见头文件
        live.channels.push_back(c);  // 20261031 ZJH 收进试跑池的配置
    }
    if (live.channels.isEmpty()) {   // 20261031 ZJH 一条能主动去连的主站都没有
        // 20261031 ZJH 告诉调用方为什么没有可连的通道
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::TrialCommAdapter", "本方案没有能主动去连的主站通道（从站与监听型主站在试跑里只拦截，不真发）");
        return nullptr;              // 20261031 ZJH 没东西可建
    }
    auto pPool = std::make_shared<comm::CommPool>();   // 20261031 ZJH 试跑自有池，与产线池无关
    if (!pPool->build(live, pErr)) return nullptr;     // 建不出来（配置层面的问题）
    if (!pPool->startAll(pErr)) return nullptr;        // 主站首连失败不算失败（start 仍返回真，状态里看得见）；只有起不了线程才到这里
    return pPool;  // 20261031 ZJH 交回已起好的池
}

// 20261031 ZJH 试跑池状态一句话：总条数、已连条数、没连上的点名
QString trialLivePoolStatus(const comm::CommPool& pool, bool* pbAllConnected, bool bForAudit) {
    const QStringList lstNames = pool.channelNames();  // 20261031 ZJH 池里全部通道名
    QStringList lstDown;   // 还没连上的
    // 20261031 ZJH 逐条查连接状态
    for (const QString& strName : lstNames) {
        const comm::ICommChannel* pCh = pool.channel(strName);  // 20261031 ZJH 按名取通道
        if (!pCh || pCh->state() != comm::LinkState::Connected) lstDown << strName;  // 20261031 ZJH 取不到或没连上都算未连
    }
    if (pbAllConnected) *pbAllConnected = lstDown.isEmpty();    // 20261031 ZJH 回填是否全连上
    if (bForAudit) {   // 20260930 ZJH P6f：审计那一份照旧中文
        QString strAudit = QStringLiteral("主站 %1 条 / 已连 %2 条").arg(lstNames.size()).arg(lstNames.size() - lstDown.size());   // i18n: skip
        if (!lstDown.isEmpty()) strAudit += QStringLiteral("（未连：%1）").arg(lstDown.join(QStringLiteral("、")));   // 点名（i18n: skip）
        return strAudit;  // 20261031 ZJH 交回审计用的中文原文
    }
    // 20261031 ZJH 界面那一份按当前语言翻译
    QString str = QCoreApplication::translate("quartz::app::TrialCommAdapter", "主站 %1 条 / 已连 %2 条").arg(lstNames.size()).arg(lstNames.size() - lstDown.size());
    if (!lstDown.isEmpty()) str += QCoreApplication::translate("quartz::app::TrialCommAdapter", "（未连：%1）").arg(lstDown.join(QCoreApplication::translate("quartz::app::TrialCommAdapter", "、")));   // 点名，别让人以为全通了
    return str;  // 20261031 ZJH 交回界面用的状态文字
}

}   // namespace quartz::app
