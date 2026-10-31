#pragma once
// 20261019 ZJH Q14b 产线控制控件（设计 docs/superpowers/specs/2026-10-19-quartz-q14b-line-control-design.md R2–R4 / R9）：
// 执行控制（两颗圆按钮：单次运行、连续运行 / 停止 / 复位）、执行状态（圆角字块）、接管开关（拨动开关 + 锁）。
// 运行画面与设计页预览用同一个类（预览不接产线，画一份示意状态 lineWidgetStatePreview）。
// 控件只管画与发信号，不认识产线运行时：此刻的状态由 RunWindow 按 lineWidgetStateOf 算好交进来（setLineState），
// 点了发信号，由 RunWindow 走与顶栏 / 运行态菜单同一条路（启停复位、运行一次、接管 / 交还）。
// 自画不用 QPushButton：Fusion 下按钮有 80 px 下限，小控件会被撑开（Q14a 的种类最小尺寸取部件下限）
#include "LineStateView.h"   // 20261019 ZJH LineWidgetState（控件要的状态）

#include <QColor>
#include <QFont>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QVariantMap>
#include <QWidget>

class QHideEvent;
class QMouseEvent;
class QPaintEvent;

namespace quartz::ui {

// ============================================================================ 执行控制
class RunControlWidget : public QWidget {
    Q_OBJECT
public:
    explicit RunControlWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建控件（接主题重画）
    void configure(const QVariantMap& mapProps);    // 20261019 ZJH 按属性重配：layout / showSingle / background
    void setLineState(const LineWidgetState& stLine);    // 20261019 ZJH 换上此刻的产线状态并重画
    // 20261019 ZJH 用例核对：两颗按钮的圆所在矩形（不显示时空）、此刻的命令与可按、某一点上的悬停字
    QRect singleRect() const;   // 20261019 ZJH 「单次」那颗的圆（不显示时空）
    QRect runRect() const;   // 20261019 ZJH 「连续」那颗的圆
    bool singleShown() const { return m_bShowSingle; }   // 20261019 ZJH 显不显示「单次」那颗
    vision::LineCommand runCommand() const { return m_state.eRunCmd; }   // 20261019 ZJH 「连续」那颗此刻按下去发什么
    bool runEnabled() const { return m_state.bRunEnabled; }   // 20261019 ZJH 「连续」那颗可不可按
    bool singleEnabled() const { return m_state.bSingleEnabled; }   // 20261019 ZJH 「单次」那颗可不可按
    QString tipAt(const QPoint& pt) const;   // 20261019 ZJH 在哪颗上给哪颗的提示；两颗都不在给空串
    QColor shownBackground() const;          // 20261019 ZJH Q14b 评审 B-T6：此刻的背景色（配了用配的，空 = 主题面板色；画与用例同一个）

signals:
    // 20261019 ZJH 「连续」那颗被按了。nSeenCmd = 点的那一刻按钮上画的命令（vision::LineCommand 的数值；排队连接传 int 不用登记元类型）——
    // 评审 A-I1：RunWindow 执行前与此刻的规则比，不同（状态在松开与执行之间变了）就不做、底栏说一句，不发出与人看到的相反的命令
    void runClicked(int nSeenCmd);
    // 20261019 ZJH 「单次」那颗被按了（RunWindow 发运行一次）
    void singleClicked();

protected:
    void paintEvent(QPaintEvent* pEvent) override;         // 20261019 ZJH 背景 + 两颗圆按钮 + 图标
    void mousePressEvent(QMouseEvent* pEvent) override;    // 20261019 ZJH 按在哪颗上（灰的不算）
    void mouseReleaseEvent(QMouseEvent* pEvent) override;  // 20261019 ZJH 在同一颗上松开才算点了
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;   // 20261019 ZJH 评审 A-I2：双击不算第二次按下（停了又起 / 起了又停）
    void hideEvent(QHideEvent* pEvent) override;           // 20261019 ZJH 评审 A-M4：藏起来时清掉按下（收不到松开，再露面会一直画成压暗）
    bool event(QEvent* pEvent) override;                   // 20261019 ZJH 悬停提示按鼠标在哪颗上给

private:
    int hitButton(const QPoint& pt) const;   // 20261019 ZJH 点在哪颗上：1 单次、2 连续、0 都不在

    bool    m_bVertical = false;     // 20261019 ZJH 竖排（缺省横排）
    bool    m_bShowSingle = true;    // 20261019 ZJH 显示「单次」那颗
    QString m_strBg;                 // 20261019 ZJH 背景色（空 = 主题面板色）
    LineWidgetState m_state = lineWidgetStateWithoutLine();   // 20261019 ZJH 此刻的产线状态（建好还没交状态时：全灰）
    int     m_nPressed = 0;          // 20261019 ZJH 按下时在哪颗上（同 hitButton 的编号）
};

// ============================================================================ 执行状态
class LineStateWidget : public QWidget {
    Q_OBJECT
public:
    explicit LineStateWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建控件（接主题重画）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH textRunning / textStopped / bgRunning / bgStopped / color / fontPt / bold / align / valign
    void setLineState(const LineWidgetState& stLine);   // 20261019 ZJH 换上此刻的产线状态并重画
    QString shownText() const;                     // 20261019 ZJH 此刻画的字（用例核对）
    QColor shownBackground() const;                // 20261019 ZJH 此刻的底色
    QColor shownTextColor() const;                 // 20261019 ZJH 此刻的字色
    QFont shownFont() const;                       // 20261019 ZJH Q14b 评审 B-T6：此刻的字体（主题字体 + 字号 + 加粗；画与用例同一个）
    Qt::Alignment shownAlignment() const { return m_eAlign; }   // 20261019 ZJH Q14b 评审 B-T6：此刻的对齐（水平 + 垂直）

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 20261019 ZJH 圆角底 + 按宽省略的字

private:
    QString m_strTextRunning;    // 20261019 ZJH 运行那套的字（空 = 状态字）
    QString m_strTextStopped;    // 20261019 ZJH 停止那套的字（空 = 状态字）
    QString m_strBgRunning;      // 20261019 ZJH 运行那套的底色（空 = 主题 OK 色）
    QString m_strBgStopped;      // 20261019 ZJH 停止那套的底色（空 = 主题面板色）
    QString m_strColor;          // 20261019 ZJH 运行 / 停止两套的字色（空 = 跟底色）
    int     m_nFontPt = 20;      // 20261019 ZJH 字号
    bool    m_bBold = false;     // 20261019 ZJH 加粗
    Qt::Alignment m_eAlign = Qt::AlignCenter;   // 20261019 ZJH 水平 + 垂直对齐（评审 B-C10：枚举标志按 e 前缀）
    LineWidgetState m_state = lineWidgetStateWithoutLine();   // 20261019 ZJH 此刻的产线状态
};

// ============================================================================ 接管开关
class TakeOverWidget : public QWidget {
    Q_OBJECT
public:
    explicit TakeOverWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建控件（接主题重画）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH bgOn / bgOff / handle
    void setLineState(const LineWidgetState& stLine);   // 20261019 ZJH 换上此刻的产线状态（开合跟着运行时，不跟着鼠标）
    bool isOn() const { return m_state.bTakeOverOn; }               // 20261019 ZJH 开 = 已接管
    bool switchEnabled() const { return m_state.bTakeOverEnabled; }  // 20261019 ZJH 能不能拨
    QRect trackRect() const;                                        // 20261019 ZJH 开关轨道所在矩形（用例点它）
    QColor trackColor() const;                                      // 20261019 ZJH 此刻轨道的颜色（用例核对开合）
    QRectF handleRect() const;                                      // 20261019 ZJH Q14b 评审 B-T6：句柄的圆（关在左、开在右；画与用例同一个）
    QColor handleColor() const;                                     // 20261019 ZJH Q14b 评审 B-T6：句柄色（配了用配的，空 = 主色上的字色）

signals:
    // 20261019 ZJH 拨了：想要接管（真）/ 交还（假）。开合不在这里变——等运行时接管 / 交还成了、状态交回来再变（被拒就不动）
    void toggleRequested(bool bWantOn);

protected:
    void paintEvent(QPaintEvent* pEvent) override;         // 20261019 ZJH 轨道 + 句柄 + 锁
    void mousePressEvent(QMouseEvent* pEvent) override;    // 20261019 ZJH 按在轨道上（灰的不算）
    void mouseReleaseEvent(QMouseEvent* pEvent) override;  // 20261019 ZJH 在轨道上松开才算拨了
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;   // 20261019 ZJH 评审 A-I2：双击不算第二次拨（接管又交还、记两条审计）
    void hideEvent(QHideEvent* pEvent) override;           // 20261019 ZJH 评审 A-M4：藏起来时清掉按下

private:
    QString m_strBgOn;      // 20261019 ZJH 开的底色（空 = 主题 OK 色）
    QString m_strBgOff;     // 20261019 ZJH 关的底色（空 = 主题暗字色）
    QString m_strHandle;    // 20261019 ZJH 句柄色（空 = 主色上的字色）
    LineWidgetState m_state = lineWidgetStateWithoutLine();   // 20261019 ZJH 此刻的产线状态
    bool    m_bPressed = false;   // 20261019 ZJH 按下时在轨道上
};

}
