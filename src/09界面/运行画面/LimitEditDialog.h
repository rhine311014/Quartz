#pragma once
// 20260915 ZJH M8-T2（缺口存档 U-17，运行画面参数直改）：改一条检查项上下限的小窗。工程师在生产态看到某一项老在
// 边上跳 NG，不必进调机、开节点设置窗口、翻到判定页——在运行画面双击那一行就改。只放判定档（ParamTier::Judge）
// 的两个键，算法参数一律不从这里走：那是"调机"的事，改错了整台设备都不出结果。
// 本类不认识 Solution：拿两个初值与"哪一边可改"进来，交两个数出去；权限、写回与审计都在窗口。
// 合法性（写反 / 不是数）在「写入」时用 JudgeMath::limitEditError 查，不合法留在窗里改，不关窗
#include "JudgeMath.h"

#include <QDialog>
#include <QString>
#include <QVector>

class QDoubleSpinBox;  // 20261031 ZJH 前置声明：上下限两个数字框
class QLabel;          // 20261031 ZJH 前置声明：提示与依据行

namespace quartz::ui {

// 20261031 ZJH 改一条检查项上下限的小窗：只交两个数出去，权限、写回与审计在窗口
class LimitEditDialog : public QDialog {
    Q_OBJECT
public:
    // 20261031 ZJH 打开小窗要的全部初值，由窗口一次填好交进来
    struct Setup {
        QString strItem;                          // 检查项显示名（标题用）
        QString strUnit;                          // 单位（做数字框后缀）
        LimitKeys keys;                           // 哪一边有参数可改（单边限只开一边）
        double  dMin = 0.0, dMax = 0.0;           // 初值：现在生效的那两个数（±1e9 哨兵 = 原来不限）
        double  dValue = 0.0;                     // 当前实测值（只显示，帮用户判断改到哪）
        int     nDecimals = 2;                    // 按参数规格的小数位
        // 20260925 ZJH A7：这一项最近的实测（来自 SpcStore，已拷贝，不持有它的指针），用来试算改限的影响
        QVector<double> vecRecent;
        int     nInvalid = 0;                     // 最近这段里没量到（NaN）的件数
        QString strSince;                         // 第一件的时刻「HH:mm」（墙钟），空 = 不写
        // 20260928 ZJH ⑤b P3c（R12）：逐个检测时这对限值本件有 N 个共用。nShared > 1 时标题写「宽度（6 个共用）」、
        // 当前实测后面补「#3；本件 6 个 11.9 ~ 12.8」——改的是全部 N 个的限，不只是被点的那一个
        int     nShared = 1;                      // 共用这对限值的个数（本件）；1 = 不是逐个的
        QString strInstTag;                       // 被点的那一个的序号（「#3」）
        int     nSetValid = 0;                    // 本件其中有值的个数
        double  dSetLo = 0.0, dSetHi = 0.0;       // 本件有值的最小 / 最大
        // 20260928 ZJH ⑤b P7c（R13 / Ruling ⑤b-aa）：与 vecRecent 平行的记录号（数「涉及几件」）；固定穴位时几个穴位合计。**尾部追加**
        QVector<quint64> vecRecentRecords;
        int     nCavities = 0;                    // 20261031 ZJH 几个穴位合计（固定穴位时）
        // 20261029 ZJH 审核 S9：改的是哪个工位（标题点名；同构工位节点同名，光看项名分不出来）。空 = 不写（老标题）。**尾部追加**
        QString strStation;
    };
    explicit LimitEditDialog(const Setup& setup, QWidget* pParent = nullptr);  // 20261031 ZJH 按初值建两个数字框与依据行，父对象管释放
    // 20260925 ZJH A7：返回**实际要写回的值**——原本不限、用户没动过的那一边返回原来的哨兵，
    // 不是框里预填的实测值（见 JudgeMath::effectiveLimit 的陷阱说明）
    double minValue() const;
    double maxValue() const;  // 20261031 ZJH 实际要写回的上限（规则同 minValue）

protected:
    void accept() override;   // 「写入」：先过 limitEditError，不合法就留在窗里

private:
    void refreshImpact();   // 20260925 ZJH A7：按当前两个框的值重算依据行

    Setup            m_setup;  // 20261031 ZJH 打开时交进来的初值
    QDoubleSpinBox*  m_pMin = nullptr;             // 20261031 ZJH 下限数字框（这一边没键时禁用）
    QDoubleSpinBox*  m_pMax = nullptr;             // 20261031 ZJH 上限数字框（这一边没键时禁用）
    QLabel*          m_pHint = nullptr;            // 20261031 ZJH 不合法时的原因提示行
    QLabel*          m_pImpact = nullptr;          // 20260925 ZJH A7：「最近 n 件…现限值 NG x → 新限值 NG y」
    bool             m_bMinWasOpen = false, m_bMaxWasOpen = false;   // 打开时这一边是不是不限
    bool             m_bMinTouched = false, m_bMaxTouched = false;   // 用户动没动过这一边的数字框
};

}
