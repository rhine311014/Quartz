#pragma once
// ============================================================================
// 20261019 ZJH Q14f-T2：交互类补齐的三种参数控件（设计 docs/superpowers/specs/2026-10-19-quartz-q14f-interact-design.md R4–R6，照 MERLIC）：
//   ParamSliderWidget —— 滑动条：量程取参数规格；拖动中只动句柄、松手才交；键盘 / 有焦点时的滚轮停 400 ms 再交；没焦点不吃滚轮
//   ParamRadioWidget  —— 单选按钮组：值清单（自定义优先 / 参数选项）一项一行；点了就交；放不下的项藏起、悬停说
//   ParamTextWidget   —— 文本框：显示方案值（数字按小数位）、回车 / 离开时交（没改不交）；编辑时用活动底色；正在打字时刷新不冲掉
// 状态一律由运行画面按纯函数 exposeParamStateOf 算好交进来（同 Q14c 的三种）；改了发 valueEdited（运行画面排队接 onExposeEdited）
// 运行画面与设计页预览用同一个类
// ============================================================================
#include "ExposeBinding.h"   // 20261019 ZJH ExposeWidgetState（状态由运行画面算好交进来）

#include <QString>
#include <QVariant>
#include <QVariantMap>
#include <QVector>
#include <QWidget>

class QButtonGroup;  // 20261031 ZJH 前置声明：单选按钮的互斥组
class QLineEdit;     // 20261031 ZJH 前置声明：文本框
class QRadioButton;  // 20261031 ZJH 前置声明：单选按钮
class QSlider;       // 20261031 ZJH 前置声明：滑动条
class QTimer;        // 20261031 ZJH 前置声明：停下再交用的计时器

namespace quartz::ui {

// 20261019 ZJH 滑动条
class ParamSliderWidget : public QWidget {
    Q_OBJECT
public:
    explicit ParamSliderWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建滑动条（初始灰）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH expose / background / handleColor
    void setExposeState(const ExposeWidgetState& st);   // 20261019 ZJH 交此刻的状态（没在拖 / 没在等交时回显）
    QString exposeName() const { return m_strExpose; }   // 20261019 ZJH 连的开放项名
    const QVariantMap& props() const { return m_mapProps; }   // 20261019 ZJH 属性（运行画面算状态用）
    QSlider* slider() const { return m_pSlider; }   // 20261019 ZJH 里面的滑动条（用例拖它）
    double shownValue() const;   // 20261019 ZJH 句柄此刻代表的值（用例核对）
    static constexpr int kRealSteps = 1000;   // 20261019 ZJH 小数参数按多少格（整数参数一步 1）

signals:
    void valueEdited(const QString& strName, const QVariant& value);   // 20261019 ZJH 用户改了：开放项名 + 新值（整数参数 int、小数 double）

private:
    void applyLook();   // 20261019 ZJH 按状态设格数、可改、悬停
    void syncValue();   // 20261019 ZJH 把状态里的值放成句柄位置（不发信号）
    void updateTip();   // 20261019 ZJH Q14f 评审 B-D4：悬停（此刻的值与量程；句柄挪了还没交时说「将改为」）
    void commitNow();   // 20261019 ZJH 交（与方案值一样不交）
    int  stepsOf() const;   // 20261019 ZJH 此刻的格数

    QSlider*          m_pSlider = nullptr;   // 20261019 ZJH 滑动条
    QTimer*           m_pSettle = nullptr;   // 20261019 ZJH 键盘 / 滚轮停下的计时（400 ms）
    QString           m_strExpose;           // 20261019 ZJH 开放项名
    QVariantMap       m_mapProps;            // 20261019 ZJH 属性
    ExposeWidgetState m_state;               // 20261019 ZJH 此刻的状态
    int               m_nShown = 0;          // 20261019 ZJH 上一次放的句柄位置（不等 = 用户在动）
    bool              m_bResync = false;     // 20261019 ZJH 交过之后下一次状态必须回显
};

// 20261019 ZJH 单选按钮组
class ParamRadioWidget : public QWidget {
    Q_OBJECT
public:
    explicit ParamRadioWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建按钮组（初始一项「—」灰）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH expose / items / fontPt / color / rowPx / gapPx / align
    void setExposeState(const ExposeWidgetState& st);   // 20261019 ZJH 交此刻的状态（清单变了才重建，选中项每次回显）
    QString exposeName() const { return m_strExpose; }   // 20261019 ZJH 连的开放项名
    const QVariantMap& props() const { return m_mapProps; }   // 20261019 ZJH 属性
    QVector<QRadioButton*> buttons() const { return m_vecButtons; }   // 20261019 ZJH 此刻的按钮（用例点它）
    int hiddenCount() const;   // 20261019 ZJH 放不下藏起来的项数（用例核对）
    int checkedIndex() const;   // 20261019 ZJH 选中的是第几项（没有 -1）

signals:
    void valueEdited(const QString& strName, const QVariant& value);   // 20261019 ZJH 用户点了：开放项名 + 那一项的值

protected:
    void resizeEvent(QResizeEvent* pEvent) override;   // 20261019 ZJH 改尺寸：重排（放不下的藏起）

private:
    void rebuild();   // 20261019 ZJH 按状态重建按钮（没连上时一项「—」）
    void relayout();   // 20261019 ZJH 按行高 / 间隔摆按钮、藏放不下的、写悬停
    void syncChecked();   // 20261019 ZJH 选中与方案值一样的那一项（不发信号；不在清单里都不选）

    QButtonGroup*          m_pGroup = nullptr;   // 20261019 ZJH 互斥组
    QVector<QRadioButton*> m_vecButtons;         // 20261019 ZJH 按钮（与 m_state.vecItems 一一对应）
    QString                m_strExpose;          // 20261019 ZJH 开放项名
    QVariantMap            m_mapProps;           // 20261019 ZJH 属性
    ExposeWidgetState      m_state;              // 20261019 ZJH 此刻的状态
    int                    m_nRowPx = 30;        // 20261019 ZJH 行高
    int                    m_nGapPx = 10;        // 20261019 ZJH 行间隔
    QString                m_strLook;            // 20261019 ZJH Q14f 评审 A-M8：建按钮时的字号 / 颜色 / 开放项（没变不重建）
};

// 20261019 ZJH 文本框
class ParamTextWidget : public QWidget {
    Q_OBJECT
public:
    explicit ParamTextWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建文字框（初始「—」灰）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH expose / decimals / fontPt / color / background / activeBackground / align
    void setExposeState(const ExposeWidgetState& st);   // 20261019 ZJH 交此刻的状态（没在打字时回显）
    QString exposeName() const { return m_strExpose; }   // 20261019 ZJH 连的开放项名
    const QVariantMap& props() const { return m_mapProps; }   // 20261019 ZJH 属性
    QLineEdit* edit() const { return m_pEdit; }   // 20261019 ZJH 里面的文字框（用例打字）
    QString shownText() const;   // 20261019 ZJH 框里此刻的字
    bool activeLook() const { return m_bActive; }   // 20261019 ZJH 此刻是活动底色（用例核对）
    static QString valueText(const QVariant& value, int nDecimals);   // 20261019 ZJH 方案值写成框里的字（小数按位数、整数原样、文字原样）

signals:
    void valueEdited(const QString& strName, const QVariant& value);   // 20261019 ZJH 用户改了：开放项名 + 打的字（QString，运行画面按参数类型换）

protected:
    bool eventFilter(QObject* pWatched, QEvent* pEvent) override;   // 20261019 ZJH 文字框进 / 出焦点：换底色

private:
    void applyLook();   // 20261019 ZJH 按状态与焦点设可改、悬停、底色
    void syncValue();   // 20261019 ZJH 把状态里的值放进框（不发信号）
    void commitNow();   // 20261019 ZJH 回车 / 离开：交（没改不交）

    QLineEdit*        m_pEdit = nullptr;     // 20261019 ZJH 文字框
    QString           m_strExpose;           // 20261019 ZJH 开放项名
    QVariantMap       m_mapProps;            // 20261019 ZJH 属性
    ExposeWidgetState m_state;               // 20261019 ZJH 此刻的状态
    QString           m_strShown;            // 20261019 ZJH 上一次放进框 / 交出去的字（不等 = 用户在改）
    bool              m_bActive = false;     // 20261019 ZJH 此刻是活动底色（有焦点）
    bool              m_bLeaveNoCommit = false;   // 20261019 ZJH Q14f 评审 A-M9：这一次失焦是窗口失活 / 弹出菜单（随后的 editingFinished 不交）
};

}  // namespace quartz::ui
