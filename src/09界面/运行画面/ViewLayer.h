#pragma once
// 20261027 ZJH P2-h6（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：生产画面「对话框按钮」打开的视图——主窗口里的一层。
// 原来每点一次开一个 ViewDialog（顶层窗口，对话框里再点又叠一个窗口，层数不封顶）；现在开在主窗口里：盖住生产画面，顶上「‹ 返回 · 视图名」，
// 下面是这个视图的宿主（按设计尺寸居中摆；比这块地方大就等比缩小）。对话框里再点 = 再压一层，「‹ 返回」退一层。
// 接口照 ViewDialog 的样子（视图编号、宿主、实例键前缀），运行画面按前缀找实例、判只读的那几个函数不用改
#include <QSize>
#include <QString>
#include <QWidget>

class QLabel;  // 20261031 ZJH 前向声明：标题行的视图名
class QPushButton;  // 20261031 ZJH 前向声明：「返回」按钮

namespace quartz::ui {

// 20261031 ZJH 生产画面里打开的一层视图：顶上「返回 · 视图名」，下面是居中摆的宿主
class ViewLayer : public QWidget {
    Q_OBJECT
public:
    ViewLayer(const QString& strViewId, const QString& strTitle, const QSize& szView, QWidget* pParent);   // 视图编号、标题（视图名）、设计尺寸
    QString viewId() const { return m_strViewId; }  // 20261031 ZJH 这一层的视图编号
    QString title() const;                      // 20261031 ZJH 这一层的标题（视图名）
    QWidget* host() const { return m_pHost; }   // 摆控件的宿主（对象名 dialogHost:<视图>，同原来对话框）
    QPushButton* backButton() const { return m_pBtnBack; }            // 20261031 ZJH 用例入口：「返回」按钮
    void setKeyPrefix(const QString& str) { m_strKeyPrefix = str; }   // 运行画面记下这一层实例的键前缀（「dlg:<视图>#<序号>」）
    QString keyPrefix() const { return m_strKeyPrefix; }              // 20261031 ZJH 这一层实例的键前缀
    // 设计尺寸放进一块地方：放得下原样（设计像素 1:1），放不下同一个比例缩——纯函数，用例直接核
    static QSize fitInto(const QSize& szView, const QSize& szArea);

signals:
    void backRequested();   // 点了「‹ 返回」（运行画面退一层）

private:
    void placeHost();                   // 20261031 ZJH 把宿主按设计尺寸放进标题行下面那块，居中
    QString      m_strViewId;           // 20261031 ZJH 视图编号
    QSize        m_szView;              // 设计尺寸
    QString      m_strKeyPrefix;        // 20261031 ZJH 这一层实例的键前缀（运行画面按它找实例）
    QPushButton* m_pBtnBack = nullptr;  // 20261031 ZJH 「返回」按钮
    QLabel*      m_pTitle = nullptr;    // 20261031 ZJH 标题行上的视图名
    QWidget*     m_pBody = nullptr;     // 标题行下面那块
    QWidget*     m_pHost = nullptr;     // 宿主（m_pBody 的子部件，手动摆位置）
};

}
