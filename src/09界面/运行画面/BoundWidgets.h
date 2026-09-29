#pragma once
// 20260915 ZJH M8-T3 第三刀（缺口存档 U-01「控件库」）：可多实例、绑到结果键的三种小控件。
// 数值：一个检查项的当前值放大显示（超差变红）；指示灯：整个工位或某一项的 OK/NG 大灯；按钮：顶栏里本来就有的
// 动作（启停 / 下一帧 / 确认报警）放大摆到画面里给戴手套的操作员。三个都只吃 RecordView，不认识 Solution；
// 绑到哪由布局文件里的 config 说（工位 / 来源键 / 动作），RunWindow 按记录的工位名分发（feedBound）。
// 「单工位画面」控件不在这里：它就是一个 StationTile，RunWindow 直接建
#include "RecordView.h"

#include <QString>
#include <QVariantMap>
#include <QWidget>

class QLabel;
class QPushButton;

namespace quartz::ui {

class NumericPanel : public QWidget {
    Q_OBJECT
public:
    explicit NumericPanel(QWidget* pParent = nullptr);
    void configure(const QVariantMap& cfg);   // station / source / label
    QString station() const { return m_strStation; }
    void feed(const RecordView& v);           // 不是我这个工位的记录直接忽略

private:
    void refreshColors();

    QString m_strStation, m_strSource;
    QString m_strTitleBase;   // 20260928 ZJH ⑤b P3c：配置出来的标题；逐个检测时每帧后面补「 · 最差 #3」
    QLabel* m_pTitle = nullptr;
    QLabel* m_pValue = nullptr;
    bool    m_bOk = true;
    bool    m_bWarn = false;   // 20260929 ZJH P5d：显示的那一项是提示（琥珀字）
    bool    m_bHas = false;
};

class IndicatorPanel : public QWidget {
    Q_OBJECT
public:
    enum class State { None, Ok, Ng, Warn };   // 20260929 ZJH P5d：Warn = 提示（琥珀灯）
    explicit IndicatorPanel(QWidget* pParent = nullptr);
    void configure(const QVariantMap& cfg);   // station / source（空 = 整个工位的判定）/ label
    QString station() const { return m_strStation; }
    void feed(const RecordView& v);
    State state() const { return m_state; }

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 大圆灯 + 下方文字

private:
    QString m_strStation, m_strSource, m_strLabel;
    QString m_strCount;   // 20260928 ZJH ⑤b P3c：灯下小字「5/6 个」（逐个检测时才有）
    State   m_state = State::None;
};

class ButtonPanel : public QWidget {
    Q_OBJECT
public:
    explicit ButtonPanel(QWidget* pParent = nullptr);
    void configure(const QVariantMap& cfg);   // action / label
    QString actionKey() const { return m_strAction; }

signals:
    void actionRequested(const QString& strActionKey);   // 被按了：带动作键，RunWindow 去做

private:
    QString      m_strAction;
    QPushButton* m_pButton = nullptr;
};

}
