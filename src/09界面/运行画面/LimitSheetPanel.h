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

class QDoubleSpinBox;  // 20261031 ZJH 前置声明：「按图集」的边距框
class QLabel;          // 20261031 ZJH 前置声明：表头说明
class QPushButton;     // 20261031 ZJH 前置声明：「按图集」「撤回」两颗按钮
class QTableWidget;    // 20261031 ZJH 前置声明：限值总表

namespace quartz::ui {

class EmptyState;   // 20261028 ZJH P3-g：空状态

// 20261031 ZJH 调机态「④ 判定」的上下限总表面板：改一格就写回方案，不单独落盘
class LimitSheetPanel : public QWidget {
    Q_OBJECT
public:
    explicit LimitSheetPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 建表头、表格与底下按钮，父对象管释放

    // 20260925 ZJH 写一个限值键：返回真 = 写进去了；假时 pErr 是给人看的原因（规格拒绝）。
    // 20260925 ZJH P3 复查 R8：pWritten 回填**真正写进方案的值**——setParam 会按规格钳位（形状匹配分数下限 [0,1]，
    // 敲 85 实际写 1），原先表上与底栏照样显示 85
    using WriteFn = std::function<bool(const QString& strStation, const QString& strNode, const QString& strKey, double dValue,
                                       double* pWritten, QString* pErr)>;
    void setWriteFn(WriteFn fn) { m_fnWrite = std::move(fn); }  // 20261031 ZJH 宿主注入写回方案的函数

    // 20260925 ZJH 换一批行（进入这一步、换了工位、图集跑完、方案换了）。strNote 非空时整表只读并把原因写在表头。
    // 换了工位时撤回记录作废：那些键属于另一个工位，按钮不能拿它们去写这个工位
    void setRows(const QString& strStation, const QVector<LimitSheetRow>& vecRows, const QString& strReadOnlyNote);
    // 20260925 ZJH P3 复查 R8：换了配方，撤回记录作废。工位名多半没变，setRows 按工位判不出来——
    // 不清的话「撤回本页改动」会把旧配方的原值写进新配方的同名节点（节点设置窗口换型作废快照是同一条理由）
    void resetUndo();

    // ---- 20261102 ZJH P3-3 / P3-4（用户 11-01 现场走查第 10、11 条）----
    bool hasRowsFor(const QString& strNode) const;   // 表里有没有这个工具的判定项（说明行不算）
    // 选中这个工具这一项并直接进下限格的编辑（没有下限键 / 只读就退到上限格；两边都改不了只选中）。strSource = 「节点.字段」
    //（右键的那个结果；表里没有这一项就选这个工具的第一项）。表里没有这个工具 = 假
    bool focusLimit(const QString& strNode, const QString& strSource);
    bool editing() const;                            // 有格子正开着输入框（宿主据此推迟刷新：别把正在敲的格子冲掉）
    // ---- 用例口 ----
    int currentRow() const;                          // 选中的行（没有 = -1）
    int currentColumn() const;                       // 选中的列（0 检查项、1 下限、2 实测、3 上限；没有 = -1）
    QString rowText(int nRow) const;                 // 这一行检查项格的字（越界 = 空）
    QString cellText(int nRow, int nCol) const;      // 这一格的字（越界 = 空）
    int fillCount() const { return m_nFills; }       // setRows 换过几回（数刷新次数）
    QString editHintText() const;                    // 表头下那行「怎么改」的小字（没露 = 空）

signals:
    // 20260925 ZJH 写成功一个键之后发（宿主据此刷新参数页签、别的窗口）；strHint 是给底栏的一句话
    void limitWritten(const QString& strStation, const QString& strNode, const QString& strKey);
    void hintRequested(const QString& strText, int nMs);  // 20261031 ZJH 要底栏显示一句话：文字与停留毫秒

private:
    void refill();                                   // 按 m_vecRows 重铺表格
    void onCellChanged(int nRow, int nCol);          // 用户改了限值格
    // 写一边并记撤回；成功后按**真正写进去的值**更新 m_vecRows 并重算实测（pWritten 回填那个值）
    bool writeLimit(int nRow, bool bLower, double dValue, double* pWritten, QString* pErr);
    void onApplyImageSet();                          // 「全部按图集」：有图集统计的行按极值 ± 边距定限
    void onRevert();                                 // 「撤回本页改动」
    void refreshRevertButton();                      // 按撤回记录的条数改按钮文字与可用性

    QString                 m_strStation;            // 20261031 ZJH 这张表属于哪个工位
    QVector<LimitSheetRow>  m_vecRows;               // 20261031 ZJH 表里的行，与表格逐行对应
    bool                    m_bReadOnly = false;     // 20261031 ZJH 只读：给了只读原因时为真（从机工位、没有改参数权限、方案里没这个工位）
    bool                    m_bFilling = false;      // 程序填表期间 cellChanged 不当用户输入
    WriteFn                 m_fnWrite;               // 20261031 ZJH 注入的写回函数，空 = 不能写
    // 20260925 ZJH 撤回记录：「节点|键」→ 本页第一次改它之前的值。同一个键改了几次，撤回的是最早那个
    QHash<QString, double>  m_mapOriginal;

    int             m_nFills = 0;                    // 20261102 ZJH P3-4：setRows 换过几回（用例数刷新次数）
    QLabel*         m_pEditHint = nullptr;           // 20261102 ZJH P3-3：表头下一行小字「双击下限 / 上限格子输入，回车生效」（有行且可改才露）
    QLabel*         m_pHead = nullptr;               // 表头：工位 + 数据来源 + 只读原因
    QTableWidget*   m_pTable = nullptr;              // 检查项 | 下限 | 实测 | 上限
    EmptyState*     m_pEmpty = nullptr;              // 20261028 ZJH P3-g：没有可改的判定项时代替表格
    QDoubleSpinBox* m_pMargin = nullptr;             // 「按图集」的边距 %
    QPushButton*    m_pBtnImageSet = nullptr;        // 20261031 ZJH 「全部按图集」按钮
    QPushButton*    m_pBtnRevert = nullptr;          // 20261031 ZJH 「撤回本页改动」按钮
};

}
