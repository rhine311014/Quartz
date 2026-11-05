#pragma once
#include "DisplayPack.h"
#include "RecordView.h"
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QListWidget;  // 20261031 ZJH 前置声明：工位列表与节点列表的控件
class QListWidgetItem;  // 20261031 ZJH 前置声明：列表里的一行

namespace quartz::ui {

class RegionHeader;   // 20261028 ZJH P3-i：区块标题条

// 20260925 ZJH A5b：节点栏一行的文字。跳过的节点写「已停用」/「未运行」，不写一个假的「0.0 ms」。
// 自由函数而不是成员：setNodes 与换主题重绘两处共用，而且能在测试进程里直接调（不必建部件）
QString railNodeText(const vision::NodeBrief& node);

// 20260904 ZJH 左侧窄栏（设计 §6.1 的 B2）：上段每个工位一个圆点，下段是当前工位的节点圆点。
// 颜色：灰=未跑 / 绿=通过 / 红=不通过或 Failed / 黄=超时或中止。节点用 NodeBrief::bOk 而不是只看 status——
// 「跑通了但判 NG」的 status 也是 Ok，只有 bOk 能区分（终审 I3 就是为这个加的字段）
class RailBar : public QWidget {
    Q_OBJECT
public:
    explicit RailBar(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建上下两段列表并订阅主题变化
    void setStations(const QStringList& lstStations);  // 20261031 ZJH 换一批工位，重建工位列表
    void setStationState(const QString& strStation, const StationCounters& counters, bool bLastOk);  // 20261031 ZJH 按某工位最新计数与判定给它的圆点上色
    void setNodes(const QString& strStation, const QVector<vision::NodeBrief>& vecNodes);            // 20261031 ZJH 按一次记录的节点简报刷新当前工位的节点行
    // 20260904 ZJH 工位刚被选中、还没有任何记录时，用方案里的完整节点表把链条先摆出来（全灰「未跑」）。
    // 没有它就只能靠 setNodes 的「缺席置灰」side effect 变相播种，那是取巧：读代码的人无法从签名看出意图
    void setNodeNames(const QString& strStation, const QStringList& lstNodes);
    QString currentStation() const { return m_strStation; }  // 20261031 ZJH 当前选中的工位名，未选中为空
    QString currentNode() const { return m_strNode; }        // 20261031 ZJH 当前选中的节点名，未选中为空
    // 20260907 ZJH U1-c Task 3：程序化选中某个工位行——**不发** stationSelected。运行画面点网格里的格子时，
    // 选中态要从格子同步回本栏；若这里再发一次 stationSelected，RunWindow::onStationSelected 会被同一次点击
    // 触发两遍（点格那条路已经直接调过它一次），第二遍还会把刚建好的状态再推倒重来一次。同 setStations 内部
    // 那条"程序化操作全程 QSignalBlocker、需要时由调用方自己补发"的既有纪律，只是这里连补发都不要。
    // 内部状态与用户点击那条路径保持一致（记下新工位名、清空节点选中与节点列表，等调用方 setNodeNames 重播种）；
    // 找不到这个工位名（空串，或该行已不在表里）时**什么都不做**——宁可保持原样，也不要把选中态清成"没有选中"
    // 20260907 ZJH 终审 F7：本函数同样**尊重 setSelectionLocked**——锁上时直接返回、一件事不做（也不发
    // selectionRefused，理由见实现处）。否则"点网格里的另一格"会成为绕过 ROI 编辑锁的后门
    void selectStation(const QString& strStation);
    // 20260907 ZJH 终审 F2：把"当前选中节点"清成无——流程被整段替换之后，原来选中的那个节点很可能已经不在
    // 新拓扑里了，m_strNode 若还留着它，窄栏的选中态与右栏的过滤器都会卡在一个不存在的名字上。不发
    // nodeSelected 信号：调用方（RunWindow::onFlowChanged）自己紧接着就在清右栏四处，再收一条自己触发的
    // 信号只会绕一圈做同样的事
    void clearCurrentNode();
    // 20260904 ZJH 终审 C3(b)：锁住选中态。ROI 在图上编辑期间，用户点窄栏另一行会让「确定」把框提交到别的
    // 节点（同名键场景下还能通过校验，静默毁配方）；锁上之后本类把选中行原地退回去、不改 m_strStation/
    // m_strNode、不发 stationSelected/nodeSelected，只发一条 selectionRefused 让窗口去解释原因
    // 20260909 ZJH U1-d 后编辑器不再进入 ROI 编辑，当前无生产调用方；保留给将来的锁定场景与用例
    void setSelectionLocked(bool bLocked) { m_bSelectionLocked = bLocked; }
    // 20260905 ZJH S2-b Task 4：工位告警标红。空串 strText 清除告警；非空则该工位在窄栏里画红底白字「!」，
    // tooltip 给出原因（沿用 QListWidgetItem::setToolTip 这套 RailBar 现成的提示机制，不必另外接 event()）。
    // 优先级高于 bLastOk 那套判定颜色——不管这一条记录本身是不是"通过"，只要工位挂着告警（相机离线/看门狗
    // 静默），窄栏就该继续显示红底感叹号，不能被下一条正常记录悄悄盖掉（setStationState 内部会检查这个表）
    void setStationAlarm(const QString& strStation, const QString& strText);
    RegionHeader* stationHeader() const { return m_pStationHeader; }   // 20261028 ZJH P3-i：「工位」区块标题条（用例看）
    RegionHeader* nodeHeader() const { return m_pNodeHeader; }         // 20261028 ZJH P3-i：「节点」区块标题条（用例看）

signals:
    void stationSelected(const QString& strStation);                          // 20260904 ZJH 点工位：叠加显示全部节点
    void nodeSelected(const QString& strStation, const QString& strNode);     // 20260904 ZJH 点节点：属性抽屉换节点、叠加只显示它
    // 20260930 ZJH 调机界面改版 P2：双击节点行（或选中后按回车，QListWidget::itemActivated 的平台语义）——
    // 运行画面据此直接开这个节点的模板设置。双击的第一下已经走过 nodeSelected（选中在先），这一条只表达"我要改它"
    void nodeActivated(const QString& strStation, const QString& strNode);
    // 20260909 ZJH U1-d 后编辑器不再进入 ROI 编辑，当前无生产调用方；保留给将来的锁定场景与用例
    void selectionRefused();                                                  // 20260904 ZJH 锁定期间用户点了另一行：这一次切换被拒绝

private:
    QListWidget* m_pStations = nullptr;         // 20261031 ZJH 上段：工位列表
    RegionHeader* m_pStationHeader = nullptr;   // 20261028 ZJH P3-i：「工位」区块标题条
    RegionHeader* m_pNodeHeader = nullptr;      // 20261028 ZJH P3-i：「节点」区块标题条
    QListWidget* m_pNodes = nullptr;            // 20261031 ZJH 下段：当前工位的节点列表
    QString      m_strStation, m_strNode;       // 20261031 ZJH 当前选中的工位名与节点名
    // 20260904 ZJH 简报头文件缺口（同 Task 2 Ruling 7 的 m_ptPressPos 那类缺口，不是对 public 接口的偏离）：
    // setStationState 的黄色判据要求「nTimeouts 或 nAborted 是不是刚涨的」，但 StationCounters 只是单次累计快照，
    // 没有历史；不跟"上一次收到的快照"比对增量，这条着色规则根本算不出来。补一个私有成员记住每工位最近一次的快照
    QMap<QString, StationCounters> m_mapPrevCounters;
    bool         m_bSelectionLocked = false;   // 20260904 ZJH 真 = 正在图上编辑 ROI，拒绝一切用户发起的选中变化
    // 20260905 ZJH S2-b Task 4：告警文本缓存。键不存在或值空串 = 该工位当前无告警。相机离线时这个工位往往
    // 根本没有新记录进来（帧流本身就断了），setStationAlarm 解除告警必须能立刻复原正常配色，不能靠"等下一条
    // onFlushed"——那一条可能永远不来
    QMap<QString, QString> m_mapAlarm;
    // 20260905 ZJH 配合上面：setStationState 每次都把这一轮的 bLastOk 存一份，供 setStationAlarm 解除告警时
    // 复原灰/绿/红三档配色用；不追求连"刚超时/中止"的黄色瞬时态也一并复原——那本是"最近发生过一次"的提示，
    // 告警解除时（往往是重连成功之后好一会儿）多半早已时过境迁，复原成更晚近的绿/红反而更准确，没必要为这个
    // 次要细节再多存一份历史快照
    QMap<QString, bool>    m_mapLastOk;
    // 20260907 ZJH U1-a Task 4 主题接线：当前选中工位最近一次 setNodes() 收到的原始数据，供 repaintTheme()
    // 在没有新数据到达时也能按新令牌重新算一遍节点圆点颜色（否则深浅切换那一刻节点列表会停在旧配色上，
    // 直到下一条 onFlushed 才会自然纠正——RailBar 本身不缓存 vecNodes，之前也没这个需要）
    QVector<vision::NodeBrief> m_vecLastNodes;
    // 20260907 ZJH Theme::changed 订阅的重画入口：工位列表按 m_mapPrevCounters/m_mapLastOk/m_mapAlarm 重算，
    // 节点列表按 m_vecLastNodes 重算；不产生新数据，只换皮肤。琥珀（刚超时/中止）这个瞬时态天生只活一次
    // setStationState 调用，主题刷新时退化成不琥珀（按 bLastOk 走绿/红），这本就是原设计里转瞬即逝的提示，
    // 不因为一次纯换色重绘而补发，报告里写了这处取舍
    void repaintTheme();
};

}
