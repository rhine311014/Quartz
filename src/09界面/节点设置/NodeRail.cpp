// 20260921 ZJH 左侧节点栏——缺陷与设计理由见 NodeRail.h 的头注
#include "NodeRail.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 构造：上面一行标题、下面一个节点列表，点选时发信号
NodeRail::NodeRail(QWidget* pParent) : QWidget(pParent) {
    auto* pLay = new QVBoxLayout(this);                      // 20261031 ZJH 竖排：标题在上、列表在下
    pLay->setContentsMargins(0, uiTokens().nSpace2, 0, 0);   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(0, 6, 0, 0)
    pLay->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)

    auto* pHd = new QLabel(tr("本工位节点"), this);                   // 20261031 ZJH 栏标题
    pHd->setContentsMargins(hvMargins(uiTokens().nSpace3, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(10, 0, 10, 0)
    // 20260921 ZJH 标题按纯文本摆：工位名来自方案 JSON、由用户自己起名（同 TopBar 三处 chip 的既有防御）
    pHd->setTextFormat(Qt::PlainText);
    pLay->addWidget(pHd);  // 20261031 ZJH 标题放最上面

    m_pList = new QListWidget(this);  // 20261031 ZJH 节点列表，一行一个节点
    // 20260921 ZJH 节点名同样来自方案，交给 QListWidget 自己按纯文本渲染；
    // 名字长了省略中段而不是把整条栏撑宽——这一栏的宽度要稳定，用户靠位置记住哪个是哪个
    m_pList->setTextElideMode(Qt::ElideMiddle);
    m_pList->setAlternatingRowColors(false);  // 20261031 ZJH 关掉隔行交替底色，各行同一底色
    m_pList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);  // 20261031 ZJH 名字已按中段省略，不需要横向滚动
    pLay->addWidget(m_pList, 1);              // 20261031 ZJH 列表占满剩余高度

    // 20261031 ZJH 用户换了选中行就把该行的节点名发给宿主
    connect(m_pList, &QListWidget::currentRowChanged, this, [this](int nRow) {
        if (m_bFilling || nRow < 0) return;   // 重摆期间那一串信号不是用户点的
        const QListWidgetItem* pIt = m_pList->item(nRow);  // 20261031 ZJH 取被选中的那一行
        if (!pIt) return;                     // 20261031 ZJH 行不存在就不发
        emit nodePicked(pIt->data(Qt::UserRole).toString());  // 20261031 ZJH 发出节点名，宿主据此换设置目标
    });
}

// 20261031 ZJH 重摆节点列表并选中当前节点，内容没变时只动选中项
void NodeRail::setNodes(const QStringList& lstNodes, const QStringList& lstTypes, const QString& strCurrent) {
    // 20260921 ZJH 内容没变就只动选中项，不重摆。重摆会丢掉滚动位置与键盘焦点，
    // 而本函数在每次换目标、每次参数变动之后都会被调到
    bool bSame = m_pList->count() == lstNodes.size();
    for (int i = 0; bSame && i < lstNodes.size(); ++i) {  // 20261031 ZJH 逐行比对节点名，有一处不同就要重摆
        const QListWidgetItem* pIt = m_pList->item(i);    // 20261031 ZJH 列表现有的第 i 行
        if (!pIt || pIt->data(Qt::UserRole).toString() != lstNodes.at(i)) bSame = false;  // 20261031 ZJH 行缺失或名字不同，标记为要重摆
    }

    m_bFilling = true;  // 20261031 ZJH 挡住下面重摆和选中引发的选中变化信号
    if (!bSame) {       // 20261031 ZJH 内容变了才清空重摆
        m_pList->clear();  // 20261031 ZJH 先清空旧行
        for (int i = 0; i < lstNodes.size(); ++i) {  // 20261031 ZJH 按顺序给每个节点建一行
            // 20260921 ZJH 显示「节点名」，类型放进 tooltip：一条窄栏里两截文字会把名字挤没，
            // 而用户找的是自己起的那个名字，类型只在"这两个名字很像"时才需要确认
            auto* pItem = new QListWidgetItem(lstNodes.at(i), m_pList);
            pItem->setData(Qt::UserRole, lstNodes.at(i));  // 20261031 ZJH 节点名另存在数据角色里，点选时按它取名
            if (i < lstTypes.size()) pItem->setToolTip(lstTypes.at(i));  // 20261031 ZJH 有对应类型就挂成悬停提示
        }
    }
    // 选中当前目标。找不到（节点刚被删/改名）时**不清选中**——宁可停在原样，
    // 也不要把选中态清成"没有选中"，那会让下一次键盘操作从头开始
    for (int i = 0; i < m_pList->count(); ++i) {
        if (m_pList->item(i)->data(Qt::UserRole).toString() != strCurrent) continue;  // 20261031 ZJH 不是当前节点就看下一行
        m_pList->setCurrentRow(i);  // 20261031 ZJH 选中当前节点那一行
        break;
    }
    m_bFilling = false;             // 20261031 ZJH 重摆结束，恢复响应用户点选
}

// 20261031 ZJH 会话进行中时禁用整条栏并给出悬停说明
void NodeRail::setBusy(bool bBusy) {
    // 20260921 ZJH 禁用整条栏而不是逐项：此刻换节点会把区域会话正占用的 drawing object
    // 连同用户没画完的区域一起丢掉。整条灰掉，用户一眼看出"现在不能切"
    m_pList->setEnabled(!bBusy);
    setToolTip(bBusy ? tr("正在图上编辑区域：请先「确定」或「取消」，再切换节点") : QString());  // 20261031 ZJH 忙时悬停说明为什么不能切，空闲时清掉
}

}   // namespace quartz::ui
