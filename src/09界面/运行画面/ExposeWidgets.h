#pragma once
// ============================================================================
// 20261019 ZJH Q14c-T3：改开放参数的三种控件（设计 docs/superpowers/specs/2026-10-19-quartz-q14c-expose-widgets-design.md R5 / R7 / R9 / R10）——
// 数字调整框、复选框、组合框（照 MERLIC 同名控件）。控件只管画与发信号：此刻的值、范围、可改、悬停由运行画面按纯函数 exposeParamStateOf 算好交进来，
// 用户改了只发 valueEdited(开放项名, 值)，写不写、怎么写由运行画面决定（被拒时运行画面再交一次方案里的值，控件回显）。
// 运行画面与设计页预览用同一个类（预览交示意状态，不收鼠标）
// ============================================================================
#include "ExposeBinding.h"

#include <QString>
#include <QVariant>
#include <QVariantMap>
#include <QWidget>

class QCheckBox;  // 20261031 ZJH 前置声明：复选框控件只用指针
class QComboBox;  // 20261031 ZJH 前置声明：组合框控件只用指针
class QDoubleSpinBox;  // 20261031 ZJH 前置声明：数字调整框只用指针
class QTimer;          // 20261031 ZJH 前置声明：箭头停手后延时交值的计时器

namespace quartz::ui {

// 20261019 ZJH 数字调整框：回车 / 失焦立刻交；点箭头 / 键盘上下停 400 ms 再交（按住箭头不逐步交）。
// 用户正在改（框里的字不是上次放进去的）时运行画面的刷新不覆盖；变灰时一律回显方案值（没交的作废）
class ParamSpinWidget : public QWidget {
    Q_OBJECT
public:
    explicit ParamSpinWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建调整框（缺省「—」、灰）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH expose / decimals / fontPt / color / background
    void setExposeState(const ExposeWidgetState& st);   // 20261019 ZJH 交此刻的状态（没在输入时回显值）
    QString exposeName() const { return m_strExpose; }   // 20261019 ZJH 连的开放项名（属性原样）
    QVariantMap props() const { return m_mapProps; }   // 20261019 ZJH 配置时的属性（运行画面算状态要用）
    const ExposeWidgetState& state() const { return m_state; }   // 20261019 ZJH 此刻的状态（用例核对）
    QDoubleSpinBox* spinBox() const { return m_pSpin; }   // 20261019 ZJH 里面的调整框（用例点箭头、打字）
    QString shownText() const;   // 20261019 ZJH 此刻框里的字（不含单位；用例核对「—」与回显）

signals:
    // 20261019 ZJH 用户改了值（回车 / 失焦 / 箭头停下）：开放项名 + 新值（double；整数参数由运行画面四舍五入）
    void valueEdited(const QString& strName, const QVariant& value);

private:
    void commitNow();   // 20261019 ZJH 立刻交（与方案值一样就不交）
    void applyLook();   // 20261019 ZJH 按状态设范围、小数、单位、可改、悬停
    void syncValue();   // 20261019 ZJH 把状态里的值放进框（不发信号）

    QDoubleSpinBox*   m_pSpin = nullptr;      // 20261019 ZJH 调整框
    QTimer*           m_pSettle = nullptr;    // 20261019 ZJH 箭头停下的计时（400 ms）
    QString           m_strExpose;            // 20261019 ZJH 开放项名
    QVariantMap       m_mapProps;             // 20261019 ZJH 属性
    ExposeWidgetState m_state;                // 20261019 ZJH 此刻的状态
    QString           m_strShown;             // 20261019 ZJH 上一次放进框的字（框里的字不等于它 = 用户正在改）
    bool              m_bResync = false;      // 20261019 ZJH 交过之后下一次状态必须回显（被拒 / 钳位时恢复）
    double            m_dPending = 0.0;       // 20261019 ZJH 评审 A-1：交过、还没回显的那个值（同一个值不再交）
};

// 20261019 ZJH 复选框：点了立刻交（勾上 = true）。勾选跟着运行画面交的状态（被拒时弹回）
class ParamCheckWidget : public QWidget {
    Q_OBJECT
public:
    explicit ParamCheckWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建复选框（缺省灰）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH expose / text / fontPt / color
    void setExposeState(const ExposeWidgetState& st);   // 20261019 ZJH 交此刻的状态（勾选回显）
    QString exposeName() const { return m_strExpose; }   // 20261019 ZJH 连的开放项名
    QVariantMap props() const { return m_mapProps; }   // 20261019 ZJH 配置时的属性
    const ExposeWidgetState& state() const { return m_state; }   // 20261019 ZJH 此刻的状态（用例核对）
    QCheckBox* checkBox() const { return m_pCheck; }   // 20261019 ZJH 里面的复选框（用例点它）

signals:
    void valueEdited(const QString& strName, const QVariant& value);   // 20261019 ZJH 用户点了：开放项名 + 勾上没有（bool）

private:
    QCheckBox*        m_pCheck = nullptr;   // 20261019 ZJH 复选框
    QString           m_strExpose;          // 20261019 ZJH 开放项名
    QVariantMap       m_mapProps;           // 20261019 ZJH 属性
    ExposeWidgetState m_state;              // 20261019 ZJH 此刻的状态
};

// 20261019 ZJH 组合框：选了立刻交（交的是值清单里那一项的值）。选中项跟着运行画面交的状态
class ParamComboWidget : public QWidget {
    Q_OBJECT
public:
    explicit ParamComboWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建组合框（缺省「—」、灰）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH expose / items / readOnly / fontPt
    void setExposeState(const ExposeWidgetState& st);   // 20261019 ZJH 交此刻的状态（清单变了才重填，选中项回显）
    QString exposeName() const { return m_strExpose; }   // 20261019 ZJH 连的开放项名
    QVariantMap props() const { return m_mapProps; }   // 20261019 ZJH 配置时的属性
    const ExposeWidgetState& state() const { return m_state; }   // 20261019 ZJH 此刻的状态（用例核对）
    QComboBox* comboBox() const { return m_pCombo; }   // 20261019 ZJH 里面的组合框（用例选项）

signals:
    void valueEdited(const QString& strName, const QVariant& value);   // 20261019 ZJH 用户选了：开放项名 + 那一项的值

private:
    void refill();   // 20261019 ZJH 按状态重填清单（没连上时一项「—」）
    void syncCurrent();   // 20261019 ZJH 选中与方案值一样的那一项（不发信号；不在清单里时空白）

    QComboBox*        m_pCombo = nullptr;   // 20261019 ZJH 组合框
    QString           m_strExpose;          // 20261019 ZJH 开放项名
    QVariantMap       m_mapProps;           // 20261019 ZJH 属性
    ExposeWidgetState m_state;              // 20261019 ZJH 此刻的状态
};

}  // namespace quartz::ui
