#include "SideTabsPanel.h"

#include <QTabWidget>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 构造：页签占满整块，用户点页签时记下想看的页
SideTabsPanel::SideTabsPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);      // 20261022 ZJH 页签占满整块
    pLayout->setContentsMargins(0, 0, 0, 0);    // 20261022 ZJH 不留边：边距由布局里的设计矩形决定
    m_pTabs = new QTabWidget(this);             // 20261031 ZJH 页签本体，父对象是本面板
    m_pTabs->setDocumentMode(true);             // 20261022 ZJH 扁平页签（没有外框），与右栏其它面板一样平
    m_pTabs->setUsesScrollButtons(false);       // 20261022 ZJH 三页放得下，不要左右滚动箭头
    pLayout->addWidget(m_pTabs);                // 20261031 ZJH 页签放进布局
    // 20261022 ZJH 用户点页签：记下当前页（收 / 交还页的途中 Qt 自己换当前页，不算用户的选择）
    connect(m_pTabs, &QTabWidget::currentChanged, this, [this](int nIndex) {
        if (m_bAdopting) return;                                                   // 20261022 ZJH 收 / 交还途中：不记
        if (nIndex < 0 || nIndex >= m_vecPages.size()) return;                    // 20261022 ZJH 越界：不记
        m_strCurrent = m_vecPages.at(nIndex).strId;                               // 20261022 ZJH 此刻显示的
        m_strWanted = m_strCurrent;                                               // 20261022 ZJH 用户自己点的：记成想看的那一页
    });
}

// 20261031 ZJH 收下这几页：挂进页签、回到用户想看的那页、套后缀
void SideTabsPanel::adopt(const QVector<Page>& vecPages) {
    m_bAdopting = true;                          // 20261022 ZJH 收页途中不记当前页
    for (const Page& pg : vecPages) {            // 20261022 ZJH 逐页收下（先后即页签先后）
        if (!pg.pWidget) continue;               // 20261022 ZJH 部件没了：跳过
        m_vecPages << pg;                        // 20261022 ZJH 记下
        m_pTabs->addTab(pg.pWidget, pg.strTitle);   // 20261022 ZJH 换父到页签的页栈里（QTabWidget 接管显隐）
    }
    // 20261022 ZJH 回到用户最后自己选的那一页（还在的话）；这次布局里没有它就先显示第一页，但**不忘**它（下次有它时回到它）
    int nCurrent = 0;                            // 20261022 ZJH 缺省第一页
    // 20261031 ZJH 找用户想看的那一页在第几个
    for (int i = 0; i < m_vecPages.size(); ++i) {
        if (m_vecPages.at(i).strId == m_strWanted) nCurrent = i;   // 20261022 ZJH 想看的那一页在
    }
    // 20261031 ZJH 有页才切当前页
    if (!m_vecPages.isEmpty()) {
        m_pTabs->setCurrentIndex(nCurrent);      // 20261022 ZJH 切过去
        m_strCurrent = m_vecPages.at(nCurrent).strId;   // 20261022 ZJH 记下
        // 20261022 ZJH 面板收进来之前被 applyPanels 显式藏过（hide），页栈切到它也不会自己再显示：这里显式亮出当前页
        if (QWidget* pCur = m_pTabs->currentWidget()) pCur->show();
    }
    m_bAdopting = false;  // 20261031 ZJH 收页结束，之后用户切页照常记
    retitle();                                   // 20261022 ZJH 套上后缀（报警条数）
}

// 20261031 ZJH 全部交还：逐页摘下、换父回中央区并藏起
void SideTabsPanel::releaseAll(QWidget* pHome) {
    m_bAdopting = true;                          // 20261022 ZJH 交还途中不记当前页（留着下次收页时回到它）
    while (m_pTabs->count() > 0) {               // 20261022 ZJH 从最后一页往前摘（摘第 0 页会让 Qt 逐个换当前页，白白多发信号）
        QWidget* pPage = m_pTabs->widget(m_pTabs->count() - 1);   // 20261022 ZJH 最后一页的部件
        m_pTabs->removeTab(m_pTabs->count() - 1);                 // 20261022 ZJH 摘下（removeTab 不删部件，部件仍挂在页栈下）
        if (pPage) {  // 20261031 ZJH 部件还在才换父
            pPage->setParent(pHome);             // 20261022 ZJH 换父回中央区（布局要它单独摆时，按中央区的坐标摆）
            pPage->hide();                       // 20261022 ZJH 藏起（换父本来就会藏；显式写出来，与 applyPanels 的纪律一致）
        }
    }
    m_vecPages.clear();                          // 20261022 ZJH 一页都不收着了
    m_bAdopting = false;  // 20261031 ZJH 交还结束
}

// 20261031 ZJH 有没有收着这一页
bool SideTabsPanel::hasPage(const QString& strId) const {
    for (const Page& pg : m_vecPages) {          // 20261031 ZJH 逐页比编号
        if (pg.strId == strId) return true;      // 20261022 ZJH 收着这一页
    }
    return false;                                // 20261022 ZJH 没有
}

// 20261031 ZJH 切到这一页：切到了返回真，没有这一页返回假
bool SideTabsPanel::showPage(const QString& strId) {
    for (int i = 0; i < m_vecPages.size(); ++i) {        // 20261031 ZJH 逐页找编号相同的那一页
        if (m_vecPages.at(i).strId != strId) continue;   // 20261022 ZJH 不是这一页
        m_pTabs->setCurrentIndex(i);             // 20261022 ZJH 切过去（currentChanged 记下当前页）
        m_strCurrent = strId;                    // 20261022 ZJH 同一页再切不发信号：这里也记一下
        m_strWanted = strId;                     // 20261022 ZJH 程序替用户切的（点报警徽标）也算用户想看的
        return true;                             // 20261022 ZJH 切到了
    }
    return false;                                // 20261022 ZJH 没有这一页
}

// 20261031 ZJH 记下某一页的页签名后缀，变了才重写页签
void SideTabsPanel::setPageSuffix(const QString& strId, const QString& strSuffix) {
    if (m_mapSuffix.value(strId) == strSuffix) return;   // 20261022 ZJH 没变：不重写页签
    m_mapSuffix.insert(strId, strSuffix);        // 20261022 ZJH 记下（没有这一页也记，收下时套上）
    retitle();  // 20261031 ZJH 按新后缀重写各页签文字
}

// 20261031 ZJH 按「页签名 + 后缀」重写每一页的页签文字
void SideTabsPanel::retitle() {
    for (int i = 0; i < m_vecPages.size() && i < m_pTabs->count(); ++i) {   // 20261022 ZJH 每一页
        const QString strSuffix = m_mapSuffix.value(m_vecPages.at(i).strId);   // 20261022 ZJH 这一页的后缀
        // 20261031 ZJH 有后缀就接在页签名后面，中间空一格
        m_pTabs->setTabText(i, strSuffix.isEmpty() ? m_vecPages.at(i).strTitle
                                                   : m_vecPages.at(i).strTitle + QLatin1Char(' ') + strSuffix);   // 20261022 ZJH 「报警 3」
    }
}

}  // namespace quartz::ui
