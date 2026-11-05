#pragma once
// ============================================================================
// 20261019 ZJH Q14d-T3：视图选择的两种控件与对话框窗口（设计 docs/superpowers/specs/2026-10-19-quartz-q14d-views-design.md R5 / R6 / R8，照 MERLIC）：
//   DialogButtonWidget —— 对话框按钮：只管画与发 clicked；目标、可点、悬停由运行画面按纯函数 uiDialogTargetOf 算好交进来
//   TabViewWidget      —— 选项卡视图：页签条 + 每页一个宿主（运行画面往宿主里摆那个视图的控件）；页由运行画面按角色过滤后交进来
//   ViewDialog         —— 对话框窗口：标题 = 视图名、内容 = 一个宿主（工作区尺寸，屏幕放不下按比例缩）、自带关闭叉、可模态
// 运行画面与设计页预览用同一个类（预览只交示意：按钮可点的样子、页签名 + 空白页）
// ============================================================================
#include "UiDoc.h"

#include <QDialog>
#include <QPair>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <QWidget>

class QComboBox;  // 20261031 ZJH 前向声明：语言下拉
class QPushButton;  // 20261031 ZJH 前向声明：对话框按钮
class QStackedWidget;  // 20261031 ZJH 前向声明：选项卡视图的页栈
class QTabBar;         // 20261031 ZJH 前向声明：选项卡视图的页签条

namespace quartz::ui {

// 20261019 ZJH 对话框按钮
class DialogButtonWidget : public QWidget {
    Q_OBJECT
public:
    explicit DialogButtonWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建按钮（缺省灰：还没交状态）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH text / target / modal / fontPt / color / background
    QString target() const { return m_strTarget; }   // 20261019 ZJH 目标视图编号（空 = 关闭本对话框）
    bool modal() const { return m_bModal; }   // 20261019 ZJH 模态
    QString text() const;   // 20261019 ZJH 按钮上的字（用例核对）
    void setTargetState(const UiDialogTarget& st);   // 20261019 ZJH 交此刻的可点与悬停（没变不重设）
    const UiDialogTarget& targetState() const { return m_state; }   // 20261019 ZJH 此刻的状态（用例核对）
    QPushButton* button() const { return m_pButton; }   // 20261019 ZJH 里面的按钮（用例点它）

signals:
    void clicked();   // 20261019 ZJH 用户点了（可点时）

private:
    QPushButton*   m_pButton = nullptr;   // 20261019 ZJH 按钮
    QString        m_strTarget;           // 20261019 ZJH 目标视图编号
    bool           m_bModal = true;       // 20261019 ZJH 模态
    UiDialogTarget m_state;               // 20261019 ZJH 此刻的状态
};

// 20261019 ZJH 选项卡视图
class TabViewWidget : public QWidget {
    Q_OBJECT
public:
    explicit TabViewWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建页签条 + 页面堆
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH views / fontPt / activeColor
    QStringList selectedViews() const { return m_lstSelected; }   // 20261019 ZJH 属性里选定的视图（没按角色过滤）
    // 20261019 ZJH 交此刻的页（编号 + 页签名，已按角色过滤）。页一样就不动（当前页留着）；变了整批重建页宿主，当前页尽量留在原来那个视图上。
    // 返回真 = 页变了（调用方重摆页里的控件）
    bool setPages(const QVector<QPair<QString, QString>>& vecPages);
    QStringList pageIds() const;   // 20261019 ZJH 此刻的页（编号，按先后）
    QWidget* pageHost(const QString& strViewId) const;   // 20261019 ZJH 那一页的宿主（没有这一页返回空）
    QString currentViewId() const;   // 20261019 ZJH 当前页的视图编号（没有页时空）
    bool setCurrentViewId(const QString& strViewId);   // 20261019 ZJH 切到那一页（没有这一页返回假）
    QTabBar* tabBar() const { return m_pBar; }   // 20261019 ZJH 页签条（用例点它）

signals:
    void currentPageChanged(const QString& strViewId);   // 20261019 ZJH 用户切了页

private:
    void applyStyle();   // 20261019 ZJH 按属性设页签字号与活动色

    QTabBar*        m_pBar = nullptr;     // 20261019 ZJH 页签条
    QStackedWidget* m_pStack = nullptr;   // 20261019 ZJH 页面堆（每页一个宿主）
    QVector<QPair<QString, QString>> m_vecPages;   // 20261019 ZJH 此刻的页（编号、页签名）
    QStringList     m_lstSelected;        // 20261019 ZJH 属性里选定的视图
    int             m_nFontPt = 12;       // 20261019 ZJH 页签字号
    QString         m_strActiveColor;     // 20261019 ZJH 活动页签色（空 = 主题主色）
};

// 20261019 ZJH 对话框窗口：标题 = 视图名、内容 = 宿主（工作区尺寸；比屏幕可用区域的 90% 大时按比例缩）
class ViewDialog : public QDialog {
    Q_OBJECT
public:
    ViewDialog(const QString& strViewId, const QString& strTitle, const QSize& szContent, bool bModal, QWidget* pParent);   // 20261019 ZJH 视图编号、标题（视图名）、内容尺寸、模态、父窗口
    QString viewId() const { return m_strViewId; }   // 20261019 ZJH 显示的视图
    QWidget* host() const { return m_pHost; }   // 20261019 ZJH 摆控件的宿主
    void setKeyPrefix(const QString& str) { m_strKeyPrefix = str; }   // 20261019 ZJH 评审 A-M2：运行画面记下这个窗口里实例的键前缀（「dlg:<视图>#<序号>」）
    QString keyPrefix() const { return m_strKeyPrefix; }   // 20261019 ZJH 同上（关闭按钮核对是不是自己所在的那一个）
    // 20261019 ZJH 内容尺寸：工作区尺寸，比可用区域的 90% 大时按比例缩（宽高同一个比例）——纯函数，用例直接核
    static QSize fitContent(const QSize& szView, const QSize& szAvailable);

private:
    QString  m_strViewId;          // 20261019 ZJH 视图编号
    QWidget* m_pHost = nullptr;    // 20261019 ZJH 宿主
    QString  m_strKeyPrefix;       // 20261019 ZJH 实例键前缀（运行画面设）
};

// 20261019 ZJH Q14g（设计 docs/superpowers/specs/2026-10-19-quartz-q14g-translate-zoom-design.md R6，照 MERLIC「语言选择」）：
// 一个下拉列程序认得的语言（「本族语名 (代码)」）；用户选了发 languageChosen（程序设当前项不发）。不要能力（MERLIC 操作员就能切）
class LanguageSelectWidget : public QWidget {
    Q_OBJECT
public:
    explicit LanguageSelectWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建下拉（列 i18n::languageCodes()）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH fontPt / color / background
    void setCurrentLanguage(const QString& strCode);   // 20261019 ZJH 设当前项（不发信号；认不出的代码回落第一项）
    QString currentLanguage() const;   // 20261019 ZJH 当前项的代码
    QComboBox* comboBox() const { return m_pCombo; }   // 20261019 ZJH 里面的下拉（用例点）

signals:
    void languageChosen(const QString& strCode);   // 20261019 ZJH 用户选了一种语言（代码）

private:
    QComboBox* m_pCombo = nullptr;   // 20261019 ZJH 下拉
};

}  // namespace quartz::ui
