#pragma once
#include "DisplayPack.h"
#include "RecordView.h"
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QListWidget;
class QListWidgetItem;

namespace quartz::ui {

// 20260904 ZJH 左侧窄栏（设计 §6.1 的 B2）：上段每个工位一个圆点，下段是当前工位的节点圆点。
// 颜色：灰=未跑 / 绿=通过 / 红=不通过或 Failed / 黄=超时或中止。节点用 NodeBrief::bOk 而不是只看 status——
// 「跑通了但判 NG」的 status 也是 Ok，只有 bOk 能区分（终审 I3 就是为这个加的字段）
class RailBar : public QWidget {
    Q_OBJECT
public:
    explicit RailBar(QWidget* pParent = nullptr);
    void setStations(const QStringList& lstStations);
    void setStationState(const QString& strStation, const StationCounters& counters, bool bLastOk);
    void setNodes(const QString& strStation, const QVector<vision::NodeBrief>& vecNodes);
    // 20260904 ZJH 工位刚被选中、还没有任何记录时，用方案里的完整节点表把链条先摆出来（全灰「未跑」）。
    // 没有它就只能靠 setNodes 的「缺席置灰」side effect 变相播种，那是取巧：读代码的人无法从签名看出意图
    void setNodeNames(const QString& strStation, const QStringList& lstNodes);
    QString currentStation() const { return m_strStation; }
    QString currentNode() const { return m_strNode; }

signals:
    void stationSelected(const QString& strStation);                          // 20260904 ZJH 点工位：叠加显示全部节点
    void nodeSelected(const QString& strStation, const QString& strNode);     // 20260904 ZJH 点节点：属性抽屉换节点、叠加只显示它

private:
    QListWidget* m_pStations = nullptr;
    QListWidget* m_pNodes = nullptr;
    QString      m_strStation, m_strNode;
    // 20260904 ZJH 简报头文件缺口（同 Task 2 Ruling 7 的 m_ptPressPos 那类缺口，不是对 public 接口的偏离）：
    // setStationState 的黄色判据要求「nTimeouts 或 nAborted 是不是刚涨的」，但 StationCounters 只是单次累计快照，
    // 没有历史；不跟"上一次收到的快照"比对增量，这条着色规则根本算不出来。补一个私有成员记住每工位最近一次的快照
    QMap<QString, StationCounters> m_mapPrevCounters;
};

}
