#include "StatsPanel.h"
#include "Theme.h"   // 20260907 ZJH T5 终审 m2：setRowAlarm 改从令牌取告警色，见该函数实现
#include <QBrush>
#include <QHideEvent>
#include <QShowEvent>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QVariant>
#include <algorithm>   // 20260905 ZJH S2-b 终审修复波（M3）：std::max 兜底 nAttempt 显示，见 refreshCameras() 离线文案

namespace quartz::ui {

StatsPanel::StatsPanel(QWidget* pParent) : QWidget(pParent) {
    // 20260907 ZJH U1-a Task 4：不再是悬浮面板——原构造函数这里的固定宽度 360 + 不透明 QPalette 背景三行
    // （悬浮在 HalconView 这个原生窗口前面必须自己画满背景，否则透出花屏）随浮层写法一起删除。本类现在摆进
    // 运行画面右栏「统计」页签，多宽多高由 QTabWidget 跟着页签走，背景色交给 QSS 的 QWidget 基底规则统一上色
    auto* pLayout = new QVBoxLayout(this);
    m_pTree = new QTreeWidget(this);
    m_pTree->setHeaderLabels({QStringLiteral("项"), QStringLiteral("值")});
    m_pTree->setColumnWidth(0, 160);
    m_pTree->setAlternatingRowColors(true);   // 20260904 ZJH 同旧版属性抽屉：隔行底色，行数一多更容易对齐看清
    pLayout->addWidget(m_pTree);

    // 20260905 ZJH 1 秒轮询定时器：showEvent 起、hideEvent 停（brief 原文"不显示时零开销"）。不是单次触发——
    // 面板打开期间要一直刷，不是刷一次就完事，与底栏 StatusFooter 那个提示消息的单次定时器用途不同
    m_pTimer = new QTimer(this);
    connect(m_pTimer, &QTimer::timeout, this, &StatsPanel::refresh);
}

void StatsPanel::setProvider(ProviderFn fn) {
    m_fnProvider = std::move(fn);
    if (isVisible()) refresh();   // 20260905 ZJH 面板已经开着时换绑 provider：立刻用新源刷一次，不干等下一次 1 秒 tick
}

void StatsPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);
    refresh();             // 20260905 ZJH 立刻刷一次：用户点开就该看到当前数据，不是空树等一秒
    m_pTimer->start(1000);
}

void StatsPanel::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);
    m_pTimer->stop();      // 20260905 ZJH 不显示时零开销：没人看，不用每秒调 provider
}

void StatsPanel::refresh() {
    if (!m_fnProvider) {
        // 20260905 ZJH 决议：provider 为空时只显示这一行占位文字。只在"还不是这个占位态"时才重建一次，
        // 避免每秒空转 clear()/new（虽然便宜，但没必要）
        if (m_pCatCameras || m_pTree->topLevelItemCount() == 0) {
            m_pTree->clear();
            m_pCatCameras = m_pCatQueues = m_pCatStations = m_pCatWorkers = nullptr;
            new QTreeWidgetItem(m_pTree, QStringList{QStringLiteral("未接统计源"), QString()});
        }
        return;
    }
    ensureCategories();
    // 20260905 ZJH 决议：collectStats() 内部只拿 m_statsMutex 与各统计源自带的锁，不会被重连卡住（T1 设计），
    // 主线程定时器里直接调没有阻塞风险
    const vision::RuntimeStats stats = m_fnProvider();
    refreshCameras(stats.cameras);
    refreshQueues(stats.queues);
    refreshStations(stats.stations);
    refreshWorkers(stats.workers);
}

void StatsPanel::ensureCategories() {
    if (m_pCatCameras) return;   // 20260905 ZJH 已经建过：绝不重复 clear() 整树——这是"保留展开状态"的关键
    m_pTree->clear();            // 20260905 ZJH 这里才可能清掉上面 no-provider 分支留下的占位行
    m_pCatCameras  = new QTreeWidgetItem(m_pTree, QStringList{QStringLiteral("相机"), QString()});
    m_pCatQueues   = new QTreeWidgetItem(m_pTree, QStringList{QStringLiteral("队列"), QString()});
    m_pCatStations = new QTreeWidgetItem(m_pTree, QStringList{QStringLiteral("工位"), QString()});
    m_pCatWorkers  = new QTreeWidgetItem(m_pTree, QStringList{QStringLiteral("看门狗"), QString()});
    m_pTree->expandAll();   // 20260905 ZJH 缺省全部展开（brief 原文）；后续新增的实例/指标行各自在创建时单独展开（findOrCreateChild）
}

QTreeWidgetItem* StatsPanel::findOrCreateChild(QTreeWidgetItem* pParent, const QString& strLabel) {
    for (int i = 0; i < pParent->childCount(); ++i) {
        if (pParent->child(i)->text(0) == strLabel) return pParent->child(i);   // 按名字找到已有行：原地更新，不重建
    }
    auto* pChild = new QTreeWidgetItem(pParent, QStringList{strLabel, QString()});
    pChild->setExpanded(true);   // 20260905 ZJH 新建子树默认展开；已存在的行后续刷新绝不再碰这个属性——
                                  // 用户手动折叠过的子树不会被下一秒的刷新强制弹开，这是"保留展开状态"的另一半
    return pChild;
}

void StatsPanel::setRowAlarm(QTreeWidgetItem* pItem, bool bAlarm) {
    // 20260907 ZJH T5 终审 m2：红改令牌 colorNg，但 colorNg 是给大块底色用的饱和色，深色面板下直接当文字色
    // 只有约 2.1:1 对比度——填充色令牌不能直接当文字色用，这是本次改动要记住的教训。深色主题下 .lighter(170)
    // 提亮到可读；浅色主题背景本就浅，colorNg 原值当文字色对比度已经足够，不必再提亮。本方法每秒被 refresh()
    // 重新调用一次（面板可见时），主题切换后最多 1 秒内颜色自然跟上，不必像 RailBar/CheckItemTable 那样
    // 额外订阅 Theme::changed
    const ThemeTokens& t = Theme::instance().tokens();
    const QColor colorAlarm = t.colorNgText;   // 20260925 ZJH A5a：原先这里是 lighter(170) 的局部补丁，现在有了正式的文字色
    for (int nCol = 0; nCol < 2; ++nCol) {
        if (bAlarm) pItem->setForeground(nCol, QBrush(colorAlarm));
        else        pItem->setData(nCol, Qt::ForegroundRole, QVariant());   // 清掉可能残留的红字，落回默认色（跟随主题/交替行底色，不是硬编码黑）
    }
}

void StatsPanel::setLeaf(QTreeWidgetItem* pParent, const QString& strLabel, const QString& strValue, bool bAlarm) {
    QTreeWidgetItem* pLeaf = findOrCreateChild(pParent, strLabel);
    pLeaf->setText(1, strValue);
    setRowAlarm(pLeaf, bAlarm);
}

void StatsPanel::pruneStale(QTreeWidgetItem* pParent, const QSet<QString>& setKeep) {
    // 20260905 ZJH 倒序删：QTreeWidgetItem::takeChild 会让后面项的下标整体前移，正序删会跳过下一个
    for (int i = pParent->childCount() - 1; i >= 0; --i) {
        if (!setKeep.contains(pParent->child(i)->text(0))) delete pParent->takeChild(i);
    }
}

void StatsPanel::refreshCameras(const QVector<vision::CameraStats>& vecCameras) {
    QSet<QString> setSeen;
    for (const vision::CameraStats& cam : vecCameras) {
        setSeen.insert(cam.strName);
        QTreeWidgetItem* pInst = findOrCreateChild(m_pCatCameras, cam.strName);
        const bool bOffline = cam.strState != QStringLiteral("Connected");
        // 20260906 ZJH 修复轮 2（M6）：Offline（监视器线程没能起来，从未进入过重试循环，见
        // SolutionAssembler::attachSupervisor() 的 start() 失败分支）与 Reconnecting（正常掉线重试中）文案
        // 分开——继续统一显示"重连中，第 N 次"会在监视器根本没跑的场景下撒谎：nAttempt 恒为 0（M3 的
        // std::max(1,...) 只是把"第 0 次"这种不通顺的数字兜成"第 1 次"，并没有说清楚真相是"根本没有监视器
        // 在重试"），操作员看着"重连中"却永远等不到恢复提示。Reconnecting 分支仍保留 std::max(1, ...) 兜底：
        // 正常重试路径 nAttempt 本就从 1 起数，这里只是防御性保留，不影响正常显示
        const QString strOfflineText = cam.strState == QStringLiteral("Offline")
            ? QStringLiteral("离线（监视器未运行）")
            : QStringLiteral("离线（重连中，第 %1 次）").arg(std::max(1, cam.nAttempt));

        // 20260905 ZJH brief 明文：相机顶层行（这台相机的实例行）与"状态"叶子行都要红字，并显示这句离线文案——
        // 折叠子树时也能一眼看出这台相机有问题，不用展开才看得到
        pInst->setText(1, bOffline ? strOfflineText : QString());
        setRowAlarm(pInst, bOffline);

        setLeaf(pInst, QStringLiteral("状态"), bOffline ? strOfflineText : cam.strState, bOffline);
        setLeaf(pInst, QStringLiteral("型号"), cam.strModel, false);
        setLeaf(pInst, QStringLiteral("序列号"), cam.strSerial, false);
        setLeaf(pInst, QStringLiteral("帧数"), QString::number(cam.nFrames), false);
        setLeaf(pInst, QStringLiteral("fps"), QString::number(cam.dFps, 'f', 1), false);
        setLeaf(pInst, QStringLiteral("丢包"), QString::number(cam.nLostPacket), false);
        setLeaf(pInst, QStringLiteral("池饿"), QString::number(cam.nPoolStarved), false);
        setLeaf(pInst, QStringLiteral("SPSC 丢"), QString::number(cam.nSpscDropped), false);
        setLeaf(pInst, QStringLiteral("重连次数"), QString::number(cam.nReconnects), false);
        setLeaf(pInst, QStringLiteral("池 总"), QString::number(cam.pool.nTotal), false);
        setLeaf(pInst, QStringLiteral("在用"), QString::number(cam.pool.nUsed), false);
        setLeaf(pInst, QStringLiteral("峰值"), QString::number(cam.pool.nPeakUsed), false);
        setLeaf(pInst, QStringLiteral("借不到"), QString::number(cam.pool.nFailed), false);
        // 20260905 ZJH nBlockBytes 是 size_t：MSVC x64 上与 qulonglong 同宽，但显式 cast 一下不依赖这个平台巧合
        // （同 CLAUDE.md 记录的 std::min(int,qsizetype) 歧义教训，能显式就不赌隐式转换）
        setLeaf(pInst, QStringLiteral("块字节"), QString::number(static_cast<qulonglong>(cam.pool.nBlockBytes)), false);
    }
    pruneStale(m_pCatCameras, setSeen);
}

void StatsPanel::refreshQueues(const QVector<QPair<QString, foundation::QueueStats>>& vecQueues) {
    QSet<QString> setSeen;
    for (const auto& pr : vecQueues) {
        setSeen.insert(pr.first);
        QTreeWidgetItem* pInst = findOrCreateChild(m_pCatQueues, pr.first);
        const foundation::QueueStats& q = pr.second;
        setLeaf(pInst, QStringLiteral("推入"), QString::number(q.nPushed), false);
        setLeaf(pInst, QStringLiteral("取出"), QString::number(q.nPopped), false);
        setLeaf(pInst, QStringLiteral("丢弃"), QString::number(q.nDropped), false);
        setLeaf(pInst, QStringLiteral("过期"), QString::number(q.nExpired), false);
        setLeaf(pInst, QStringLiteral("峰值"), QString::number(q.nPeak), false);
        setLeaf(pInst, QStringLiteral("最近帧龄 ms"), QString::number(q.nLastAgeUs / 1000.0, 'f', 1), false);
    }
    pruneStale(m_pCatQueues, setSeen);
}

void StatsPanel::refreshStations(const QVector<QPair<QString, vision::StationStats>>& vecStations) {
    QSet<QString> setSeen;
    for (const auto& pr : vecStations) {
        setSeen.insert(pr.first);
        QTreeWidgetItem* pInst = findOrCreateChild(m_pCatStations, pr.first);
        const vision::StationStats& s = pr.second;
        setLeaf(pInst, QStringLiteral("runs"), QString::number(s.nRuns), false);
        setLeaf(pInst, QStringLiteral("pass"), QString::number(s.nPass), false);
        setLeaf(pInst, QStringLiteral("notOk"), QString::number(s.nNotOk), false);
        setLeaf(pInst, QStringLiteral("aborted"), QString::number(s.nAborted), false);
        setLeaf(pInst, QStringLiteral("timeouts"), QString::number(s.nTimeouts), false);
        setLeaf(pInst, QStringLiteral("平均 ms"), QString::number(s.nAvgUs / 1000.0, 'f', 1), false);
        // 20260925 ZJH A8：长尾三项。StationRunner 在 HC1 就算好了（与计数同一瞬间的快照），这里原先只摆了平均——
        // 而 7x24「不降速」的判据恰恰是 P99 与最大：绝大多数帧 5 ms、偶尔一帧 300 ms 时，平均几乎不动
        setLeaf(pInst, QStringLiteral("P95 ms"), QString::number(s.nP95Us / 1000.0, 'f', 1), false);
        setLeaf(pInst, QStringLiteral("P99 ms"), QString::number(s.nP99Us / 1000.0, 'f', 1), false);
        setLeaf(pInst, QStringLiteral("最大 ms"), QString::number(s.nMaxUs / 1000.0, 'f', 1), false);
    }
    pruneStale(m_pCatStations, setSeen);
}

void StatsPanel::refreshWorkers(const QVector<foundation::Watchdog::WorkerStatus>& vecWorkers) {
    QSet<QString> setSeen;
    for (const foundation::Watchdog::WorkerStatus& w : vecWorkers) {
        setSeen.insert(w.strName);
        QTreeWidgetItem* pInst = findOrCreateChild(m_pCatWorkers, w.strName);
        const bool bAlarm = w.state != foundation::Watchdog::State::Ok;
        setRowAlarm(pInst, bAlarm);   // 20260905 ZJH 同相机的顶层行处理：折叠状态下也能一眼看出这个 worker 有问题
        setLeaf(pInst, QStringLiteral("周期"), QStringLiteral("%1 ms").arg(w.nPeriodMs), false);
        setLeaf(pInst, QStringLiteral("状态"), QString::fromLatin1(foundation::Watchdog::stateName(w.state)), bAlarm);
    }
    pruneStale(m_pCatWorkers, setSeen);
}

}
