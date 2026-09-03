#include "MainWindow.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include <QDockWidget>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QStatusBar>
#include <QTableWidget>

namespace quartz::ui {

MainWindow::MainWindow(const QVector<vision::PluginRecord>& records, const QStringList& toolTypes, const QStringList& stations, QWidget* pParent)
    : QMainWindow(pParent) {
    setWindowTitle(QStringLiteral("Quartz"));
    resize(1280, 800);

    // 20260903 ZJH 中央：S1 起放判定大字与检查项清单，现在只说明它是什么
    auto* pCenter = new QLabel(QStringLiteral("运行画面\nS1 起在这里显示判定与检查项清单"), this);
    pCenter->setAlignment(Qt::AlignCenter);
    setCentralWidget(pCenter);

    // 20260903 ZJH 左侧：工位列表，方案里每个工位一行，实时显示运行/通过/未通过/停止/超时/丢帧/上轮耗时（S0-b3 起接 SignalBridge 是真数据）
    auto* pStationDock = new QDockWidget(QStringLiteral("工位"), this);
    auto* pStations = new QListWidget(pStationDock);
    m_pStations = pStations;
    if (stations.isEmpty()) {
        // 20260903 ZJH 空方案：没有工位可列，放一行占位并禁用，跟 S0-b2 空画面保持一样的视觉语言
        pStations->addItem(QStringLiteral("（空方案）"));
        pStations->setEnabled(false);
    } else {
        for (const QString& strStation : stations) {
            // 20260903 ZJH 先插入拿到行号存进 m_mapRow，再调 refreshRow 用默认构造的 Counter（全零）填出初始文本，
            // 这样窗口一显示就有正确格式的一行，不用等第一条记录到达
            auto* pItem = new QListWidgetItem(strStation, pStations);
            m_mapRow[strStation] = pStations->row(pItem);
            refreshRow(strStation);
        }
    }
    pStationDock->setWidget(pStations);
    addDockWidget(Qt::LeftDockWidgetArea, pStationDock);

    // 20260903 ZJH 底部：插件面板，指纹不符的插件在这里写明原因（spec §5.7 加载流程第 3 步）
    auto* pPluginDock = new QDockWidget(QStringLiteral("插件"), this);
    auto* pTable = new QTableWidget(static_cast<int>(records.size()), 5, pPluginDock);
    pTable->setHorizontalHeaderLabels({QStringLiteral("文件"), QStringLiteral("名称"), QStringLiteral("版本"), QStringLiteral("状态"), QStringLiteral("原因")});
    pTable->horizontalHeader()->setStretchLastSection(true);
    pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    int nLoaded = 0;
    for (int i = 0; i < records.size(); ++i) {
        const vision::PluginRecord& rec = records[i];
        if (rec.bLoaded) ++nLoaded;
        pTable->setItem(i, 0, new QTableWidgetItem(rec.strFile));
        pTable->setItem(i, 1, new QTableWidgetItem(rec.strName));
        pTable->setItem(i, 2, new QTableWidgetItem(rec.strVersion));
        pTable->setItem(i, 3, new QTableWidgetItem(rec.bLoaded ? QStringLiteral("已加载") : QStringLiteral("已跳过")));
        pTable->setItem(i, 4, new QTableWidgetItem(rec.strReason));
    }
    pPluginDock->setWidget(pTable);
    addDockWidget(Qt::BottomDockWidgetArea, pPluginDock);

    // 20260903 ZJH 状态栏前半（版本/HALCON/插件统计/算子清单）存进成员 m_strStatusBase：onRecord 每次到达只在后面
    // 追加「| 记录 N」，不用每次都重新拼这一大串固定不变的部分
    m_strStatusBase = QStringLiteral("Quartz %1 | HALCON %2 | 插件 已加载 %3 跳过 %4 | 算子 %5")
                                 .arg(QLatin1String(foundation::versionString()), vision::HalconEngine::versionString())
                                 .arg(nLoaded).arg(records.size() - nLoaded)
                                 .arg(toolTypes.isEmpty() ? QStringLiteral("（无）") : toolTypes.join(QLatin1Char(',')));
    statusBar()->showMessage(m_strStatusBase);
}

void MainWindow::onRecord(const QString& strStation, quint64 nRunSeq, bool bOk, bool bAborted, bool bHasFrame, qint64 nTotalUs, quint64 nQueueDropped) {
    Q_UNUSED(nRunSeq);   // 20260903 ZJH 序号只用于测试/调试观察，界面计数不需要按序号做任何事
    Counter& c = m_mapCounter[strStation];
    ++c.nRuns;
    // 20260903 ZJH 四个互斥分支：没帧（软触发超时）优先于协作中止，中止优先于 bOk/notOk——一条记录只能落进一个桶，
    // 与 refreshRow 打印的「运行/通过/未通过/停止/超时」一一对应
    if (!bHasFrame) ++c.nTimeouts;
    else if (bAborted) ++c.nAborted;
    else if (bOk) ++c.nOk;
    else ++c.nNotOk;
    c.nDropped = nQueueDropped;   // 20260903 ZJH 丢帧是队列的累计值不是增量，直接覆盖即为最新
    c.nLastUs = nTotalUs;
    ++m_nTotal;
    refreshRow(strStation);
    statusBar()->showMessage(m_strStatusBase + QStringLiteral(" | 记录 %1").arg(m_nTotal));   // m_strStatusBase 在构造时保存
}

void MainWindow::refreshRow(const QString& strStation) {
    // 20260903 ZJH 空方案时 m_pStations 存在但 m_mapRow 是空的（占位行没登记），防御式跳过；
    // 正常路径这两个条件在构造函数里已经保证成立
    // 20260903 ZJH 终审 M10：两张表都用 constFind 查，不用非 const 的 operator[]——后者在键不存在时会**静默插入**
    // 一条空计数，本方案里根本没有的工位名（S3 的 Comm 记录、S4 从机汇总）会悄悄在表里长出来，越积越多且没人显示
    if (!m_pStations) return;
    const auto itRow = m_mapRow.constFind(strStation);
    if (itRow == m_mapRow.constEnd()) return;   // 不是本方案里的工位：不显示也不登记
    // 20260903 ZJH 构造函数里先建行再刷一次，那时计数还没建；用一个局部零值代替插入，行文本照样是正确的初始格式
    const Counter cZero;
    const auto itCounter = m_mapCounter.constFind(strStation);
    const Counter& c = itCounter == m_mapCounter.constEnd() ? cZero : itCounter.value();
    m_pStations->item(itRow.value())->setText(QStringLiteral("%1  运行 %2 | 通过 %3 | 未通过 %4 | 停止 %5 | 超时 %6 | 丢帧 %7 | 上轮 %8 ms")
        .arg(strStation).arg(c.nRuns).arg(c.nOk).arg(c.nNotOk).arg(c.nAborted).arg(c.nTimeouts).arg(c.nDropped).arg(c.nLastUs / 1000));
    // 20260903 ZJH 终审 M10 的另一半（每条记录一次全量刷新 + 状态栏重绘）留给 S1 的 DisplayThrottle 一并做：
    // 内存里累加、定时器每 100–200 ms 刷一次 UI，别在 30–60 fps × N 工位时把主线程事件循环占满
}

}
