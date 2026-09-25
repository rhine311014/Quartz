#pragma once
// 20260925 ZJH B8：调机态左栏「④ 判定」这一步的面板——判定上下限总表（逻辑在 LimitSheet.h）。
//
// 语义（Ruling B8，与节点设置窗口「确定不存盘」全局口径一致）：改一格就写回方案（Solution::setParam：热更新、置脏、
// 逐键记审计），**不单独落盘**——落盘走编辑器的「保存」/ Ctrl+S 或退出时的「脏则存」。
// 「撤回本页改动」按每个键**第一次**被本页改之前的值逐键写回（照节点设置窗口「取消」的做法），审计照样逐键记。
// 从机工位只读（这里改的只是主机这份方案，不会下发到从机——A7 同一条理由）；没有「改参数」权限也只读。
// 写回方案由宿主注入（本类不认识 Solution），宿主写完负责刷新别的窗口
#include "LimitSheet.h"

#include <QHash>
#include <QString>
#include <QWidget>
#include <functional>

class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTableWidget;

namespace quartz::ui {

class LimitSheetPanel : public QWidget {
    Q_OBJECT
public:
    explicit LimitSheetPanel(QWidget* pParent = nullptr);

    // 20260925 ZJH 写一个限值键：返回真 = 写进去了；假时 pErr 是给人看的原因（钳位 / 规格拒绝）
    using WriteFn = std::function<bool(const QString& strStation, const QString& strNode, const QString& strKey, double dValue, QString* pErr)>;
    void setWriteFn(WriteFn fn) { m_fnWrite = std::move(fn); }

    // 20260925 ZJH 换一批行（进入这一步、换了工位、图集跑完、方案换了）。strNote 非空时整表只读并把原因写在表头。
    // 换了工位时撤回记录作废：那些键属于另一个工位，按钮不能拿它们去写这个工位
    void setRows(const QString& strStation, const QVector<LimitSheetRow>& vecRows, const QString& strReadOnlyNote);

signals:
    // 20260925 ZJH 写成功一个键之后发（宿主据此刷新参数页签、别的窗口）；strHint 是给底栏的一句话
    void limitWritten(const QString& strStation, const QString& strNode, const QString& strKey);
    void hintRequested(const QString& strText, int nMs);

private:
    void refill();                                   // 按 m_vecRows 重铺表格
    void onCellChanged(int nRow, int nCol);          // 用户改了限值格
    bool writeLimit(int nRow, bool bLower, double dValue, QString* pErr);   // 写一边并记撤回；成功后更新 m_vecRows
    void onApplyImageSet();                          // 「全部按图集」：有图集统计的行按极值 ± 边距定限
    void onRevert();                                 // 「撤回本页改动」
    void refreshRevertButton();                      // 按撤回记录的条数改按钮文字与可用性

    QString                 m_strStation;
    QVector<LimitSheetRow>  m_vecRows;
    bool                    m_bReadOnly = false;
    bool                    m_bFilling = false;      // 程序填表期间 cellChanged 不当用户输入
    WriteFn                 m_fnWrite;
    // 20260925 ZJH 撤回记录：「节点|键」→ 本页第一次改它之前的值。同一个键改了几次，撤回的是最早那个
    QHash<QString, double>  m_mapOriginal;

    QLabel*         m_pHead = nullptr;               // 表头：工位 + 数据来源 + 只读原因
    QTableWidget*   m_pTable = nullptr;              // 检查项 | 下限 | 实测 | 上限
    QDoubleSpinBox* m_pMargin = nullptr;             // 「按图集」的边距 %
    QPushButton*    m_pBtnImageSet = nullptr;
    QPushButton*    m_pBtnRevert = nullptr;
};

}
