#pragma once
// 20260921 ZJH 节点设置窗口的**左侧节点栏**（用户 09-21：「每次绘制 ROI 都要单开一个界面，
// 并且参数是折叠的，导致做起来很麻烦」）。
//
// 它要解决的是那句话的前半。本窗口原先没有任何切节点的入口——顶栏只有一个静态的
// 「工位 · 节点 · 类型」标签，于是现场的回路是被强制打断的：
//   编辑器点节点 A → 弹本窗口 → 调完 A → 要调 B **只能关掉窗口**回编辑器点 B → 再弹一次。
// 即使只调一个节点，中途想回编辑器看一眼，回来又是一次「单开」。
// 参考软件里没有这道坎：创科的属性页内嵌在主窗口、工具列表就在旁边；奥普特按页签拆，
// 也不需要开关窗口。加上这一栏之后，一次开窗把整条流程的节点调完。
//
// 本类只摆与转发，不做任何判断：摆哪些节点、点了之后换到哪个目标，全由宿主
// （NodeSetupWindow::switchTarget / refreshForTarget）决定——与本目录其余部件同一条分层纪律。
#include <QStringList>
#include <QWidget>

class QListWidget;  // 20261031 ZJH 前置声明，头文件里只用到指针

namespace quartz::ui {

// 20261031 ZJH 节点设置窗口左侧的节点栏，只摆节点与转发点选
class NodeRail : public QWidget {
    Q_OBJECT
public:
    explicit NodeRail(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建标题与列表并接好点选信号

    // 20260921 ZJH 重摆整条链。strCurrent 是此刻在调的那个节点（选中它）。
    // 重摆期间内部会挡住 currentRowChanged：不挡的话，一次刷新会被当成"用户点了一下"，
    // 而那一下会触发一次换目标——换目标又会调回本函数，成环。
    // （同 ModelPage::setTemplates 里那面 m_bTplFilling 旗的理由，逐字同款）
    void setNodes(const QStringList& lstNodes, const QStringList& lstTypes, const QString& strCurrent);

    // 20260921 ZJH 会话/区域编辑进行中时整条栏禁用：此刻换节点会把正占用的
    // drawing object 连同用户没画完的区域一起丢掉。禁用而不是隐藏——隐藏会让人以为这栏没了
    void setBusy(bool bBusy);

signals:
    void nodePicked(const QString& strNode);   // 用户点了某个节点；重摆期间不发

private:
    QListWidget* m_pList   = nullptr;  // 20261031 ZJH 节点列表控件，由本部件持有
    bool         m_bFilling = false;   // 重摆期间置位，currentRowChanged 一律早退
};

}   // namespace quartz::ui
