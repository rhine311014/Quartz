#pragma once
#include "PluginHost.h"
#include "RecordView.h"
#include <QMainWindow>
#include <QMap>
#include <QStringList>
#include <QVector>

class QListWidget;

namespace quartz::ui {

// 20260903 ZJH 空运行画面 + 工位列表（spec §14 S0/S1 之间的过渡）：左侧列出方案里的工位与实时计数（运行/通过/未通过/停止/超时/丢帧），
// 中央判定区 S1 填，底部插件面板不变。判据只有一份：这里显示的「通过」是工位结果 bOk（判定算子或各节点 AND）
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QVector<vision::PluginRecord>& records, const QStringList& toolTypes, const QStringList& stations, QWidget* pParent = nullptr);
public slots:
    // 20260903 ZJH S1：接 DisplayThrottle::flushed（主线程，≤ 10 次/秒/工位）；一次刷新拿到的是计数快照与最新记录，
    // 记录里的帧与显示包本任务不用（HalconView/检查项面板在 S1-b 接），只更新工位行与状态栏
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);
private:
    void refreshRow(const QString& strStation);
    QListWidget*                          m_pStations = nullptr;
    QMap<QString, int>                    m_mapRow;       // 工位名 → 列表行
    QMap<QString, quartz::ui::StationCounters> m_mapCounter;
    quint64                               m_nTotal = 0;
    QString                               m_strStatusBase;   // 20260903 ZJH 状态栏前半（版本/HALCON/插件/算子），onFlushed 只在后面追加 "| 记录 N"
};

}
