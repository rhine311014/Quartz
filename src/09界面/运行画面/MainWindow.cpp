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

MainWindow::MainWindow(const QVector<vision::PluginRecord>& records, const QStringList& toolTypes, QWidget* pParent)
    : QMainWindow(pParent) {
    setWindowTitle(QStringLiteral("Quartz"));
    resize(1280, 800);

    // 20260903 ZJH 中央：S1 起放判定大字与检查项清单，现在只说明它是什么
    auto* pCenter = new QLabel(QStringLiteral("运行画面\nS1 起在这里显示判定与检查项清单"), this);
    pCenter->setAlignment(Qt::AlignCenter);
    setCentralWidget(pCenter);

    // 20260903 ZJH 左侧：工位列表，S0-b3 读方案后填
    auto* pStationDock = new QDockWidget(QStringLiteral("工位"), this);
    auto* pStations = new QListWidget(pStationDock);
    pStations->addItem(QStringLiteral("（空方案，S0-b3 起显示工位）"));
    pStations->setEnabled(false);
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

    statusBar()->showMessage(QStringLiteral("Quartz %1 | HALCON %2 | 插件 已加载 %3 跳过 %4 | 算子 %5")
                                 .arg(QLatin1String(foundation::versionString()), vision::HalconEngine::versionString())
                                 .arg(nLoaded).arg(records.size() - nLoaded)
                                 .arg(toolTypes.isEmpty() ? QStringLiteral("（无）") : toolTypes.join(QLatin1Char(','))));
}

}
