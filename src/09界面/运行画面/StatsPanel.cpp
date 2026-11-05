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

// 20261031 ZJH 构造：竖排放一棵两列统计树，建好轮询定时器（显示时才起）
StatsPanel::StatsPanel(QWidget* pParent) : QWidget(pParent) {
    // 20260907 ZJH U1-a Task 4：不再是悬浮面板——原构造函数这里的固定宽度 360 + 不透明 QPalette 背景三行
    // （悬浮在 HalconView 这个原生窗口前面必须自己画满背景，否则透出花屏）随浮层写法一起删除。本类现在摆进
    // 运行画面右栏「统计」页签，多宽多高由 QTabWidget 跟着页签走，背景色交给 QSS 的 QWidget 基底规则统一上色
    auto* pLayout = new QVBoxLayout(this);
    m_pTree = new QTreeWidget(this);          // 20261031 ZJH 两列统计树，父对象是本面板
    m_pTree->setHeaderLabels({tr("项"), tr("值")});  // 20261031 ZJH 表头：项 / 值
    m_pTree->setColumnWidth(0, 160);          // 20261031 ZJH 第一列给指标名留足宽度
    m_pTree->setAlternatingRowColors(true);   // 20260904 ZJH 同旧版属性抽屉：隔行底色，行数一多更容易对齐看清
    pLayout->addWidget(m_pTree);              // 20261031 ZJH 树占满整块面板

    // 20260905 ZJH 1 秒轮询定时器：showEvent 起、hideEvent 停（brief 原文"不显示时零开销"）。不是单次触发——
    // 面板打开期间要一直刷，不是刷一次就完事，与底栏 StatusFooter 那个提示消息的单次定时器用途不同
    m_pTimer = new QTimer(this);
    connect(m_pTimer, &QTimer::timeout, this, &StatsPanel::refresh);  // 20261031 ZJH 每次到点刷新一次
}

// 20261031 ZJH 换统计源，面板开着就立刻刷
void StatsPanel::setProvider(ProviderFn fn) {
    m_fnProvider = std::move(fn);  // 20261031 ZJH 记下新的统计源
    if (isVisible()) refresh();   // 20260905 ZJH 面板已经开着时换绑 provider：立刻用新源刷一次，不干等下一次 1 秒 tick
}

// 20261031 ZJH 面板露面：先刷一次，再每秒轮询
void StatsPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);  // 20261031 ZJH 基类照常处理显示事件
    refresh();             // 20260905 ZJH 立刻刷一次：用户点开就该看到当前数据，不是空树等一秒
    m_pTimer->start(1000);       // 20261031 ZJH 每 1000 ms 轮询一次
}

// 20261031 ZJH 面板藏起：停轮询
void StatsPanel::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);  // 20261031 ZJH 基类照常处理隐藏事件
    m_pTimer->stop();      // 20260905 ZJH 不显示时零开销：没人看，不用每秒调 provider
}

// 20261031 ZJH 定时器槽：取一份快照，按四组刷新
void StatsPanel::refresh() {
    if (!m_fnProvider) {  // 20261031 ZJH 没接统计源：只摆一行占位
        // 20260905 ZJH 决议：provider 为空时只显示这一行占位文字。只在"还不是这个占位态"时才重建一次，
        // 避免每秒空转 clear()/new（虽然便宜，但没必要）
        if (m_pCatCameras || m_pTree->topLevelItemCount() == 0) {
            m_pTree->clear();  // 20261031 ZJH 清掉整树（含分组）
            m_pCatCameras = m_pCatQueues = m_pCatStations = m_pCatWorkers = nullptr;  // 20261031 ZJH 分组指针随整树清掉一起作废
            new QTreeWidgetItem(m_pTree, QStringList{tr("未接统计源"), QString()});        // 20261031 ZJH 唯一的占位行
        }
        return;  // 20261031 ZJH 没有数据可刷
    }
    ensureCategories();  // 20261031 ZJH 确保四个顶层分组都在
    // 20260905 ZJH 决议：collectStats() 内部只拿 m_statsMutex 与各统计源自带的锁，不会被重连卡住（T1 设计），
    // 主线程定时器里直接调没有阻塞风险
    const vision::RuntimeStats stats = m_fnProvider();
    refreshCameras(stats.cameras);  // 20261031 ZJH 相机组
    refreshQueues(stats.queues);    // 20261031 ZJH 队列组
    refreshStations(stats.stations);  // 20261031 ZJH 工位组
    refreshWorkers(stats.workers);    // 20261031 ZJH 看门狗组
}

// 20261031 ZJH 懒建四个顶层分组，只建一次
void StatsPanel::ensureCategories() {
    if (m_pCatCameras) return;   // 20260905 ZJH 已经建过：绝不重复 clear() 整树——这是"保留展开状态"的关键
    m_pTree->clear();            // 20260905 ZJH 这里才可能清掉上面 no-provider 分支留下的占位行
    m_pCatCameras  = new QTreeWidgetItem(m_pTree, QStringList{tr("相机"), QString()});  // 20261031 ZJH 相机分组
    m_pCatQueues   = new QTreeWidgetItem(m_pTree, QStringList{tr("队列"), QString()});  // 20261031 ZJH 队列分组
    m_pCatStations = new QTreeWidgetItem(m_pTree, QStringList{tr("工位"), QString()});  // 20261031 ZJH 工位分组
    m_pCatWorkers  = new QTreeWidgetItem(m_pTree, QStringList{tr("看门狗"), QString()});  // 20261031 ZJH 看门狗分组
    m_pTree->expandAll();   // 20260905 ZJH 缺省全部展开（brief 原文）；后续新增的实例/指标行各自在创建时单独展开（findOrCreateChild）
}

// 20261031 ZJH 按第一列文字找已有子项，找不到就新建并追加
QTreeWidgetItem* StatsPanel::findOrCreateChild(QTreeWidgetItem* pParent, const QString& strLabel) {
    for (int i = 0; i < pParent->childCount(); ++i) {  // 20261031 ZJH 逐个子项比名字
        if (pParent->child(i)->text(0) == strLabel) return pParent->child(i);   // 按名字找到已有行：原地更新，不重建
    }
    auto* pChild = new QTreeWidgetItem(pParent, QStringList{strLabel, QString()});  // 20261031 ZJH 没找到：新建一行追加到末尾
    pChild->setExpanded(true);   // 20260905 ZJH 新建子树默认展开；已存在的行后续刷新绝不再碰这个属性——
                                  // 用户手动折叠过的子树不会被下一秒的刷新强制弹开，这是"保留展开状态"的另一半
    return pChild;
}

// 20261031 ZJH 一行的告警着色：两列一起改字色
void StatsPanel::setRowAlarm(QTreeWidgetItem* pItem, bool bAlarm) {
    // 20260907 ZJH T5 终审 m2：红改令牌 colorNg，但 colorNg 是给大块底色用的饱和色，深色面板下直接当文字色
    // 只有约 2.1:1 对比度——填充色令牌不能直接当文字色用，这是本次改动要记住的教训。深色主题下 .lighter(170)
    // 提亮到可读；浅色主题背景本就浅，colorNg 原值当文字色对比度已经足够，不必再提亮。本方法每秒被 refresh()
    // 重新调用一次（面板可见时），主题切换后最多 1 秒内颜色自然跟上，不必像 RailBar/CheckItemTable 那样
    // 额外订阅 Theme::changed
    const ThemeTokens& t = Theme::instance().tokens();
    const QColor colorAlarm = t.colorNgText;   // 20260925 ZJH A5a：原先这里是 lighter(170) 的局部补丁，现在有了正式的文字色
    for (int nCol = 0; nCol < 2; ++nCol) {     // 20261031 ZJH 两列都要改
        if (bAlarm) pItem->setForeground(nCol, QBrush(colorAlarm));         // 20261031 ZJH 告警：字色换成 NG 文字色
        else        pItem->setData(nCol, Qt::ForegroundRole, QVariant());   // 清掉可能残留的红字，落回默认色（跟随主题/交替行底色，不是硬编码黑）
    }
}

// 20261031 ZJH 在某组下写一行「指标 | 值」并按告警着色
void StatsPanel::setLeaf(QTreeWidgetItem* pParent, const QString& strLabel, const QString& strValue, bool bAlarm) {
    QTreeWidgetItem* pLeaf = findOrCreateChild(pParent, strLabel);  // 20261031 ZJH 找到或新建这一行
    pLeaf->setText(1, strValue);  // 20261031 ZJH 第二列写值
    setRowAlarm(pLeaf, bAlarm);   // 20261031 ZJH 按告警与否改字色
}

// 20261031 ZJH 删掉不在这一轮数据里的旧子项
void StatsPanel::pruneStale(QTreeWidgetItem* pParent, const QSet<QString>& setKeep) {
    // 20260905 ZJH 倒序删：QTreeWidgetItem::takeChild 会让后面项的下标整体前移，正序删会跳过下一个
    for (int i = pParent->childCount() - 1; i >= 0; --i) {
        if (!setKeep.contains(pParent->child(i)->text(0))) delete pParent->takeChild(i);  // 20261031 ZJH 这一轮没出现的名字：摘下并删除
    }
}

// 20261031 ZJH 刷新相机组：每台相机一棵子树，离线整行标红
void StatsPanel::refreshCameras(const QVector<vision::CameraStats>& vecCameras) {
    QSet<QString> setSeen;  // 20261031 ZJH 这一轮出现过的相机名，最后用来删旧行
    for (const vision::CameraStats& cam : vecCameras) {  // 20261031 ZJH 逐台相机
        setSeen.insert(cam.strName);                     // 20261031 ZJH 记下这台还在
        QTreeWidgetItem* pInst = findOrCreateChild(m_pCatCameras, cam.strName);  // 20261031 ZJH 这台相机的实例行
        const bool bOffline = cam.strState != QStringLiteral("Connected");       // 20261031 ZJH 状态不是已连接就算离线
        // 20260906 ZJH 修复轮 2（M6）：Offline（监视器线程没能起来，从未进入过重试循环，见
        // SolutionAssembler::attachSupervisor() 的 start() 失败分支）与 Reconnecting（正常掉线重试中）文案
        // 分开——继续统一显示"重连中，第 N 次"会在监视器根本没跑的场景下撒谎：nAttempt 恒为 0（M3 的
        // std::max(1,...) 只是把"第 0 次"这种不通顺的数字兜成"第 1 次"，并没有说清楚真相是"根本没有监视器
        // 在重试"），操作员看着"重连中"却永远等不到恢复提示。Reconnecting 分支仍保留 std::max(1, ...) 兜底：
        // 正常重试路径 nAttempt 本就从 1 起数，这里只是防御性保留，不影响正常显示
        const QString strOfflineText = cam.strState == QStringLiteral("Offline")
            ? tr("离线（监视器未运行）")
            : tr("离线（重连中，第 %1 次）").arg(std::max(1, cam.nAttempt));

        // 20260905 ZJH brief 明文：相机顶层行（这台相机的实例行）与"状态"叶子行都要红字，并显示这句离线文案——
        // 折叠子树时也能一眼看出这台相机有问题，不用展开才看得到
        pInst->setText(1, bOffline ? strOfflineText : QString());
        setRowAlarm(pInst, bOffline);  // 20261031 ZJH 实例行跟着离线标红

        setLeaf(pInst, tr("状态"), bOffline ? strOfflineText : cam.strState, bOffline);  // 20261031 ZJH 状态
        setLeaf(pInst, tr("型号"), cam.strModel, false);  // 20261031 ZJH 型号
        setLeaf(pInst, tr("序列号"), cam.strSerial, false);  // 20261031 ZJH 序列号
        setLeaf(pInst, tr("帧数"), QString::number(cam.nFrames), false);                 // 20261031 ZJH 累计帧数
        setLeaf(pInst, QStringLiteral("fps"), QString::number(cam.dFps, 'f', 1), false);  // 20261031 ZJH 帧率，保留一位小数
        setLeaf(pInst, tr("丢包"), QString::number(cam.nLostPacket), false);                // 20261031 ZJH 丢包数
        setLeaf(pInst, tr("池饿"), QString::number(cam.nPoolStarved), false);               // 20261031 ZJH 帧池借不到块的次数
        setLeaf(pInst, tr("SPSC 丢"), QString::number(cam.nSpscDropped), false);           // 20261031 ZJH 插件相机的宿主单生产单消费队列满了丢掉的帧数
        setLeaf(pInst, tr("重连次数"), QString::number(cam.nReconnects), false);              // 20261031 ZJH 重连次数
        setLeaf(pInst, tr("池 总"), QString::number(cam.pool.nTotal), false);               // 20261031 ZJH 帧池总块数
        setLeaf(pInst, tr("在用"), QString::number(cam.pool.nUsed), false);                 // 20261031 ZJH 帧池此刻在用的块数
        setLeaf(pInst, tr("峰值"), QString::number(cam.pool.nPeakUsed), false);             // 20261031 ZJH 帧池在用块数的峰值
        setLeaf(pInst, tr("借不到"), QString::number(cam.pool.nFailed), false);              // 20261031 ZJH 帧池借块失败的次数
        // 20260905 ZJH nBlockBytes 是 size_t：MSVC x64 上与 qulonglong 同宽，但显式 cast 一下不依赖这个平台巧合
        // （同 CLAUDE.md 记录的 std::min(int,qsizetype) 歧义教训，能显式就不赌隐式转换）
        setLeaf(pInst, tr("块字节"), QString::number(static_cast<qulonglong>(cam.pool.nBlockBytes)), false);
    }
    pruneStale(m_pCatCameras, setSeen);  // 20261031 ZJH 删掉这一轮不在的相机
}

// 20261031 ZJH 刷新队列组：每条队列一棵子树
void StatsPanel::refreshQueues(const QVector<QPair<QString, foundation::QueueStats>>& vecQueues) {
    QSet<QString> setSeen;  // 20261031 ZJH 这一轮出现过的队列名
    for (const auto& pr : vecQueues) {  // 20261031 ZJH 逐条队列
        setSeen.insert(pr.first);       // 20261031 ZJH 记下这条还在
        QTreeWidgetItem* pInst = findOrCreateChild(m_pCatQueues, pr.first);  // 20261031 ZJH 这条队列的实例行
        const foundation::QueueStats& q = pr.second;  // 20261031 ZJH 这条队列的统计
        setLeaf(pInst, tr("推入"), QString::number(q.nPushed), false);         // 20261031 ZJH 累计推入
        setLeaf(pInst, tr("取出"), QString::number(q.nPopped), false);         // 20261031 ZJH 累计取出
        setLeaf(pInst, tr("丢弃"), QString::number(q.nDropped), false);        // 20261031 ZJH 满了被丢掉的
        setLeaf(pInst, tr("过期"), QString::number(q.nExpired), false);        // 20261031 ZJH 等太久过期的
        setLeaf(pInst, tr("峰值"), QString::number(q.nPeak), false);           // 20261031 ZJH 队列长度峰值
        setLeaf(pInst, tr("最近帧龄 ms"), QString::number(q.nLastAgeUs / 1000.0, 'f', 1), false);  // 20261031 ZJH 最近一帧在队列里待了多久，微秒换毫秒
    }
    pruneStale(m_pCatQueues, setSeen);  // 20261031 ZJH 删掉这一轮不在的队列
}

// 20261031 ZJH 刷新工位组：每个工位一棵子树
void StatsPanel::refreshStations(const QVector<QPair<QString, vision::StationStats>>& vecStations) {
    QSet<QString> setSeen;  // 20261031 ZJH 这一轮出现过的工位名
    for (const auto& pr : vecStations) {  // 20261031 ZJH 逐个工位
        setSeen.insert(pr.first);         // 20261031 ZJH 记下这个还在
        QTreeWidgetItem* pInst = findOrCreateChild(m_pCatStations, pr.first);  // 20261031 ZJH 这个工位的实例行
        const vision::StationStats& s = pr.second;  // 20261031 ZJH 这个工位的统计
        setLeaf(pInst, QStringLiteral("runs"), QString::number(s.nRuns), false);  // 20261031 ZJH 累计运行次数
        setLeaf(pInst, QStringLiteral("pass"), QString::number(s.nPass), false);  // 20261031 ZJH 合格次数
        setLeaf(pInst, QStringLiteral("notOk"), QString::number(s.nNotOk), false);  // 20261031 ZJH 不合格次数
        setLeaf(pInst, QStringLiteral("aborted"), QString::number(s.nAborted), false);  // 20261031 ZJH 中途中止的次数
        setLeaf(pInst, QStringLiteral("timeouts"), QString::number(s.nTimeouts), false);  // 20261031 ZJH 超时次数
        setLeaf(pInst, tr("平均 ms"), QString::number(s.nAvgUs / 1000.0, 'f', 1), false);   // 20261031 ZJH 平均耗时，微秒换毫秒
        // 20260925 ZJH A8：长尾三项。StationRunner 在 HC1 就算好了（与计数同一瞬间的快照），这里原先只摆了平均——
        // 而 7x24「不降速」的判据恰恰是 P99 与最大：绝大多数帧 5 ms、偶尔一帧 300 ms 时，平均几乎不动
        setLeaf(pInst, QStringLiteral("P95 ms"), QString::number(s.nP95Us / 1000.0, 'f', 1), false);
        setLeaf(pInst, QStringLiteral("P99 ms"), QString::number(s.nP99Us / 1000.0, 'f', 1), false);  // 20261031 ZJH 第 99 百分位耗时
        setLeaf(pInst, tr("最大 ms"), QString::number(s.nMaxUs / 1000.0, 'f', 1), false);               // 20261031 ZJH 最大耗时
    }
    pruneStale(m_pCatStations, setSeen);  // 20261031 ZJH 删掉这一轮不在的工位
}

// 20261031 ZJH 刷新看门狗组：每个 worker 一棵子树，状态不正常整行标红
void StatsPanel::refreshWorkers(const QVector<foundation::Watchdog::WorkerStatus>& vecWorkers) {
    QSet<QString> setSeen;  // 20261031 ZJH 这一轮出现过的 worker 名
    for (const foundation::Watchdog::WorkerStatus& w : vecWorkers) {  // 20261031 ZJH 逐个 worker
        setSeen.insert(w.strName);    // 20261031 ZJH 记下这个还在
        QTreeWidgetItem* pInst = findOrCreateChild(m_pCatWorkers, w.strName);  // 20261031 ZJH 这个 worker 的实例行
        const bool bAlarm = w.state != foundation::Watchdog::State::Ok;        // 20261031 ZJH 状态不是正常就算告警
        setRowAlarm(pInst, bAlarm);   // 20260905 ZJH 同相机的顶层行处理：折叠状态下也能一眼看出这个 worker 有问题
        setLeaf(pInst, tr("周期"), QStringLiteral("%1 ms").arg(w.nPeriodMs), false);  // 20261031 ZJH 心跳周期
        setLeaf(pInst, tr("状态"), QString::fromLatin1(foundation::Watchdog::stateName(w.state)), bAlarm);  // 20261031 ZJH 状态名，告警时标红
    }
    pruneStale(m_pCatWorkers, setSeen);  // 20261031 ZJH 删掉这一轮不在的 worker
}

}
