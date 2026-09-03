#pragma once
#include "PluginHost.h"
#include <QMainWindow>
#include <QMap>
#include <QStringList>
#include <QVector>

class QListWidget;

namespace quartz::ui {

// 20260903 ZJH 空运行画面 + 工位列表（spec §14 S0/S1 之间的过渡）：左侧列出方案里的工位与实时计数（运行/通过/未通过/停止/超时/丢帧），
// 中央判定区 S1 填，底部插件面板不变。判据只有一份：这里显示的「通过」是引擎的 bOk 汇总，S1 换成判定算子的结果
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QVector<vision::PluginRecord>& records, const QStringList& toolTypes, const QStringList& stations, QWidget* pParent = nullptr);
public slots:
    // 20260903 ZJH SignalBridge::recordPublished 接的槽：每条工位记录到达（queued，已在本窗口所在线程）就累计一次计数并刷新该工位那一行
    void onRecord(const QString& strStation, quint64 nRunSeq, bool bOk, bool bAborted, bool bHasFrame, qint64 nTotalUs, quint64 nQueueDropped);
private:
    struct Counter { quint64 nRuns = 0, nOk = 0, nNotOk = 0, nAborted = 0, nTimeouts = 0, nDropped = 0; qint64 nLastUs = 0; };
    void refreshRow(const QString& strStation);
    QListWidget*             m_pStations = nullptr;
    QMap<QString, int>       m_mapRow;       // 工位名 → 列表行
    QMap<QString, Counter>   m_mapCounter;
    quint64                  m_nTotal = 0;
    QString                  m_strStatusBase;   // 20260903 ZJH 状态栏前半（版本/HALCON/插件/算子），onRecord 只在后面追加 "| 记录 N"
};

}
