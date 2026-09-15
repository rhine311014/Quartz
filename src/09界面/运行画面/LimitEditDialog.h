#pragma once
// 20260915 ZJH M8-T2（缺口存档 U-17，运行画面参数直改）：改一条检查项上下限的小窗。工程师在生产态看到某一项老在
// 边上跳 NG，不必进调机、开节点设置窗口、翻到判定页——在运行画面双击那一行就改。只放判定档（ParamTier::Judge）
// 的两个键，算法参数一律不从这里走：那是"调机"的事，改错了整台设备都不出结果。
// 本类不认识 Solution：拿两个初值与"哪一边可改"进来，交两个数出去；权限、写回与审计都在窗口。
// 合法性（写反 / 不是数）在「写入」时用 JudgeMath::limitEditError 查，不合法留在窗里改，不关窗
#include "JudgeMath.h"

#include <QDialog>
#include <QString>

class QDoubleSpinBox;
class QLabel;

namespace quartz::ui {

class LimitEditDialog : public QDialog {
    Q_OBJECT
public:
    struct Setup {
        QString strItem;                          // 检查项显示名（标题用）
        QString strUnit;                          // 单位（做数字框后缀）
        LimitKeys keys;                           // 哪一边有参数可改（单边限只开一边）
        double  dMin = 0.0, dMax = 0.0;           // 初值：现在生效的那两个数（±1e9 哨兵 = 原来不限）
        double  dValue = 0.0;                     // 当前实测值（只显示，帮用户判断改到哪）
        int     nDecimals = 2;                    // 按参数规格的小数位
    };
    explicit LimitEditDialog(const Setup& setup, QWidget* pParent = nullptr);
    double minValue() const;
    double maxValue() const;

protected:
    void accept() override;   // 「写入」：先过 limitEditError，不合法就留在窗里

private:
    Setup            m_setup;
    QDoubleSpinBox*  m_pMin = nullptr;
    QDoubleSpinBox*  m_pMax = nullptr;
    QLabel*          m_pHint = nullptr;
};

}
