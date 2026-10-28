// 20260921 ZJH 左侧节点栏——缺陷与设计理由见 NodeRail.h 的头注
#include "NodeRail.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>

namespace quartz::ui {

NodeRail::NodeRail(QWidget* pParent) : QWidget(pParent) {
    auto* pLay = new QVBoxLayout(this);
    pLay->setContentsMargins(0, uiTokens().nSpace2, 0, 0);   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(0, 6, 0, 0)
    pLay->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)

    auto* pHd = new QLabel(tr("本工位节点"), this);
    pHd->setContentsMargins(hvMargins(uiTokens().nSpace3, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(10, 0, 10, 0)
    // 20260921 ZJH 标题按纯文本摆：工位名来自方案 JSON、由用户自己起名（同 TopBar 三处 chip 的既有防御）
    pHd->setTextFormat(Qt::PlainText);
    pLay->addWidget(pHd);

    m_pList = new QListWidget(this);
    // 20260921 ZJH 节点名同样来自方案，交给 QListWidget 自己按纯文本渲染；
    // 名字长了省略中段而不是把整条栏撑宽——这一栏的宽度要稳定，用户靠位置记住哪个是哪个
    m_pList->setTextElideMode(Qt::ElideMiddle);
    m_pList->setAlternatingRowColors(false);
    m_pList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pLay->addWidget(m_pList, 1);

    connect(m_pList, &QListWidget::currentRowChanged, this, [this](int nRow) {
        if (m_bFilling || nRow < 0) return;   // 重摆期间那一串信号不是用户点的
        const QListWidgetItem* pIt = m_pList->item(nRow);
        if (!pIt) return;
        emit nodePicked(pIt->data(Qt::UserRole).toString());
    });
}

void NodeRail::setNodes(const QStringList& lstNodes, const QStringList& lstTypes, const QString& strCurrent) {
    // 20260921 ZJH 内容没变就只动选中项，不重摆。重摆会丢掉滚动位置与键盘焦点，
    // 而本函数在每次换目标、每次参数变动之后都会被调到
    bool bSame = m_pList->count() == lstNodes.size();
    for (int i = 0; bSame && i < lstNodes.size(); ++i) {
        const QListWidgetItem* pIt = m_pList->item(i);
        if (!pIt || pIt->data(Qt::UserRole).toString() != lstNodes.at(i)) bSame = false;
    }

    m_bFilling = true;
    if (!bSame) {
        m_pList->clear();
        for (int i = 0; i < lstNodes.size(); ++i) {
            // 20260921 ZJH 显示「节点名」，类型放进 tooltip：一条窄栏里两截文字会把名字挤没，
            // 而用户找的是自己起的那个名字，类型只在"这两个名字很像"时才需要确认
            auto* pItem = new QListWidgetItem(lstNodes.at(i), m_pList);
            pItem->setData(Qt::UserRole, lstNodes.at(i));
            if (i < lstTypes.size()) pItem->setToolTip(lstTypes.at(i));
        }
    }
    // 选中当前目标。找不到（节点刚被删/改名）时**不清选中**——宁可停在原样，
    // 也不要把选中态清成"没有选中"，那会让下一次键盘操作从头开始
    for (int i = 0; i < m_pList->count(); ++i) {
        if (m_pList->item(i)->data(Qt::UserRole).toString() != strCurrent) continue;
        m_pList->setCurrentRow(i);
        break;
    }
    m_bFilling = false;
}

void NodeRail::setBusy(bool bBusy) {
    // 20260921 ZJH 禁用整条栏而不是逐项：此刻换节点会把区域会话正占用的 drawing object
    // 连同用户没画完的区域一起丢掉。整条灰掉，用户一眼看出"现在不能切"
    m_pList->setEnabled(!bBusy);
    setToolTip(bBusy ? tr("正在图上编辑区域：请先「确定」或「取消」，再切换节点") : QString());
}

}   // namespace quartz::ui
