#pragma once
// 20260915 ZJH M8-T3 第三刀（缺口存档 U-01「控件库」）：可多实例、绑到结果键的三种小控件。
// 数值：一个检查项的当前值放大显示（超差变红）；指示灯：整个工位或某一项的 OK/NG 大灯；按钮：顶栏里本来就有的
// 动作（启停 / 下一帧 / 确认报警）放大摆到画面里给戴手套的操作员。三个都只吃 RecordView，不认识 Solution；
// 绑到哪由布局文件里的 config 说（工位 / 来源键 / 动作），RunWindow 按记录的工位名分发（feedBound）。
// 「单工位画面」控件不在这里：它就是一个 StationTile，RunWindow 直接建
#include "RecordView.h"
#include "LineStateView.h"   // 20261019 ZJH Q14b：ActionButtonState（动态按钮的可点 / 字 / 悬停）

#include <QString>
#include <QVariantMap>
#include <QWidget>

class QLabel;  // 20261031 ZJH 前置声明：标题与数值标签
class QPushButton;  // 20261031 ZJH 前置声明：按钮面板里的按钮

namespace quartz::ui {

// 20261031 ZJH 数值面板：放大显示一个检查项的当前值，超差变色
class NumericPanel : public QWidget {
    Q_OBJECT
public:
    explicit NumericPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 建标题与大字两行，接主题重画
    void configure(const QVariantMap& cfg);   // station / source / label
    QString station() const { return m_strStation; }    // 20261031 ZJH 绑的工位名，运行画面按它分发记录
    void feed(const RecordView& v);           // 不是我这个工位的记录直接忽略

private:
    void refreshColors();     // 20261031 ZJH 按合格、提示、有无值重设大字颜色

    QString m_strStation, m_strSource;  // 20261031 ZJH 绑的工位与来源键
    QString m_strTitleBase;   // 20260928 ZJH ⑤b P3c：配置出来的标题；逐个检测时每帧后面补「 · 最差 #3」
    QLabel* m_pTitle = nullptr;         // 20261031 ZJH 标题行
    QLabel* m_pValue = nullptr;         // 20261031 ZJH 数值大字
    bool    m_bOk = true;      // 20261031 ZJH 显示的那一项是否合格
    bool    m_bWarn = false;   // 20260929 ZJH P5d：显示的那一项是提示（琥珀字）
    bool    m_bHas = false;    // 20261031 ZJH 最近一条记录里有没有取到这一项（没有显示破折号）
};

// 20261031 ZJH 指示灯面板：整个工位或某一项的 OK / NG 大圆灯
class IndicatorPanel : public QWidget {
    Q_OBJECT
public:
    enum class State { None, Ok, Ng, Warn };   // 20260929 ZJH P5d：Warn = 提示（琥珀灯）
    explicit IndicatorPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 建灯，接主题重画
    void configure(const QVariantMap& cfg);   // station / source（空 = 整个工位的判定）/ label；20261019 ZJH Q14c：expose（非空时盖过工位 / 结果键）
    QString station() const { return m_strStation; }      // 20261031 ZJH 绑的工位名，运行画面按它分发记录
    void feed(const RecordView& v);   // 20261019 ZJH 按工位 / 结果键（连了开放项的灯运行画面不调它，改由 setExposeLight 交）
    State state() const { return m_state; }              // 20261031 ZJH 此刻灯的状态（用例核对）
    QString exposeName() const { return m_strExpose; }   // 20261019 ZJH Q14c：连的开放项名（空 = 按工位 / 结果键）
    void setExposeLight(State s, const QString& strTip);   // 20261019 ZJH Q14c：交此刻的灯与悬停（没变不重画）

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 大圆灯 + 下方文字

private:
    QString m_strStation, m_strSource, m_strLabel;   // 20261031 ZJH 绑的工位、来源键（空 = 整个工位）与灯下标签
    QString m_strCount;   // 20260928 ZJH ⑤b P3c：灯下小字「5/6 个」（逐个检测时才有）
    State   m_state = State::None;                   // 20261031 ZJH 此刻灯的状态，没收到记录时为 None
    QString m_strExpose;   // 20261019 ZJH Q14c：连的开放项名
};

// 20261031 ZJH 按钮面板：把顶栏动作放大摆到画面上，按下发出动作键
class ButtonPanel : public QWidget {
    Q_OBJECT
public:
    explicit ButtonPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 建按钮，点击时发出动作请求
    void configure(const QVariantMap& cfg);   // action / label / station（20261019 ZJH Q14b：金标巡检巡哪个工位）
    QString actionKey() const { return m_strAction; }  // 20261031 ZJH 绑的动作键（存进布局的那个）
    QString station() const { return m_strStation; }   // 20261019 ZJH Q14b：巡检工位（只有金标巡检用；空 = 精度体检的第一个工位）
    // 20261019 ZJH Q14b（设计 R5 / R6）：动态按钮（启停、金标巡检）按产线此刻的状态换字、可点、悬停。
    // 字空 = 不换字；用户填了标题时只换可点与悬停，除非 bOverrideLabel（巡检中变「中止巡检」）。动作键认不出时永远灰
    void setActionState(const ActionButtonState& st);
    QString text() const;          // 20261019 ZJH Q14b：此刻按钮上的字（用例核对）
    bool buttonEnabled() const;    // 20261019 ZJH Q14b：此刻可不可点
    QString tip() const;           // 20261019 ZJH Q14b：此刻的悬停

signals:
    // 被按了：带动作键，RunWindow 去做。20261019 ZJH Q14b：再带巡检工位（金标巡检巡哪个；别的动作不看它）
    void actionRequested(const QString& strActionKey, const QString& strStation);

private:
    QString      m_strAction;           // 20261031 ZJH 绑的动作键
    QString      m_strStation;          // 20261019 ZJH Q14b：巡检工位
    QString      m_strBaseText;         // 20261019 ZJH Q14b：不换字时显示的字（用户的标题，没填 = 动作名）
    bool         m_bUserLabel = false;  // 20261019 ZJH Q14b：用户填了标题（动态按钮只换可点、不换字）
    ActionButtonState m_stLast;         // 20261019 ZJH Q14b 评审 A-M3：上一次收到的动态状态（一样就不重设）
    bool         m_bHasState = false;   // 20261019 ZJH 收到过动态状态（configure 之后清：属性变了要重设）
    QPushButton* m_pButton = nullptr;   // 20261031 ZJH 实际的按钮控件
};

}
