#pragma once
// 20261022 ZJH 界面 P1-b（docs/界面审核-2026-10-22.md）：右栏页签——内建面板「sideTabs」。
// 把模板状态 / 历史 / 报警三块内建面板里**这个视图没单独摆**的几块收成页签（哪几块由 uiSideTabsPages 算）。
// 原来出厂只摆模板状态，报警与历史都不上屏：操作员确认不了报警、看不到 NG。用户 10-22 选「顶栏报警徽标 + 右栏页签」。
// 面板是运行窗口的那一个实例（单例）：收进来时换父到页签里，applyPanels 摆之前用 releaseAll 换回中央区——同一块面板同一时刻只在一处
#include <QMap>
#include <QString>
#include <QVector>
#include <QWidget>

class QTabWidget;  // 20261031 ZJH 前向声明：页签本体

namespace quartz::ui {

// 20261031 ZJH 右栏页签容器：把视图里没单独摆的内建面板收成页签
class SideTabsPanel : public QWidget {
    Q_OBJECT
public:
    // 20261022 ZJH 一页：面板编号（PanelId）、面板部件、页签名
    struct Page {
        QString  strId;               // 20261022 ZJH 面板编号（tplStatus / history / alarm；20261102 ZJH 第 1 刀 A9 起还有 checks）
        QWidget* pWidget = nullptr;   // 20261022 ZJH 面板部件（运行窗口的单例）
        QString  strTitle;            // 20261022 ZJH 页签名（不含后缀）
    };

    explicit SideTabsPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建页签本体，并记下用户自己点的页

    // 20261022 ZJH 收下这几页（先后即页签先后）。原来的当前页还在就留在它上面（换视图 / 回生产态不跳页）；调用前先 releaseAll
    void adopt(const QVector<Page>& vecPages);
    // 20261022 ZJH 全部交还：每页从页签里摘下、换父回 pHome、藏起（applyPanels 摆之前调，之后由布局决定它们摆哪）
    void releaseAll(QWidget* pHome);
    bool hasPage(const QString& strId) const;     // 20261022 ZJH 有没有这一页
    bool showPage(const QString& strId);          // 20261022 ZJH 切到这一页；没有返回假
    QString currentPageId() const { return m_strCurrent; }   // 20261022 ZJH 当前页编号（空 = 没有页）
    // 20261022 ZJH 页签名后缀（报警页「 3」= 未确认条数；空 = 去掉）。没有这一页也记下，收下时套上
    void setPageSuffix(const QString& strId, const QString& strSuffix);

private:
    void retitle();   // 20261022 ZJH 按「页签名 + 后缀」重写各页签文字

    QTabWidget* m_pTabs = nullptr;            // 20261022 ZJH 页签本体（样式随主题 QSS 的 QTabWidget 段）
    QVector<Page> m_vecPages;                 // 20261022 ZJH 此刻收着的页（先后 = 页签先后）
    QMap<QString, QString> m_mapSuffix;       // 20261022 ZJH 各页的页签名后缀
    QString m_strCurrent;                     // 20261022 ZJH 此刻显示的那一页编号
    QString m_strWanted;                      // 20261022 ZJH 用户最后一次自己选的那一页（点页签 / 点报警徽标）；某次布局里暂时没有它也不忘，回来时回到它
    bool m_bAdopting = false;                 // 20261022 ZJH 正在收 / 交还页：此间 currentChanged 不改 m_strCurrent
};

}  // namespace quartz::ui
