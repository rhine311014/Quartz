#pragma once
// 20260925 ZJH B8：调机态左栏「④ 判定」这一步的面板——判定上下限总表（逻辑在 LimitSheet.h）。
//
// 语义（Ruling B8，与节点设置窗口「确定不存盘」全局口径一致）：改一格就写回方案（Solution::setParam：热更新、置脏、
// 逐键记审计），**不单独落盘**——落盘走编辑器的「保存」/ Ctrl+S 或退出时的「脏则存」。
// 「撤回本页改动」按每个键**第一次**被本页改之前的值逐键写回（照节点设置窗口「取消」的做法），审计照样逐键记。
// 从机工位只读（这里改的只是主机这份方案，不会下发到从机——A7 同一条理由）；没有「改参数」权限也只读。
// 写回方案由宿主注入（本类不认识 Solution），宿主写完负责刷新别的窗口
// 20261104 ZJH P3d（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「判定」）：表加第五列「判定」（最近一次 OK / NG / 缺值，
// 颜色同「最近一次」页）；底下加「按最近 20 件定上下限」（产线 SPC 序列，算法同「全部按图集」，不够 20 件按有的算并说明，0 件灰掉、悬停说原因）；
// 两颗批量按钮整批登记成一步撤销（limitsBatchWritten）；选中判定工具开这一页时那个工具的项排前、加粗（setFocusNode）
#include "LimitSheet.h"

#include <QColor>     // 20261104 ZJH P3d：判定格字色（用例口）
#include <QHash>
#include <QPair>      // 20261104 ZJH P3 评审第 11 条：规则撤回记录的（下限, 上限）
#include <QString>
#include <QStringList>   // 20261104 ZJH P3d：一批写入没写成的项
#include <QWidget>
#include <functional>
#include <limits>   // 20261111 ZJH S4 评审 S3：applyTolerance 的基准缺省 NaN

class QDoubleSpinBox;  // 20261031 ZJH 前置声明：「按图集」的边距框
class QLabel;          // 20261031 ZJH 前置声明：表头说明
class QMenu;           // 20261111 ZJH S4a：行右键菜单
class QPoint;          // 20261111 ZJH S4a：右键位置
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
    // 20261104 ZJH P3 评审第 11 条：写计算节点一条规则的上下限（行的键是 rules：宿主取方案里此刻的原文、按检查项名改那一条、整段写回 rules）。
    // 两边一起给（没改的那一边给现值）；±1e9 = 不限。返回真 = 写进去了；假时 pErr 是原因
    using WriteRuleFn = std::function<bool(const QString& strStation, const QString& strNode, const QString& strRuleItem, double dMin, double dMax, QString* pErr)>;
    void setWriteRuleFn(WriteRuleFn fn) { m_fnWriteRule = std::move(fn); }   // 20261104 ZJH 宿主注入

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
    // ---- 20261104 ZJH P3d（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「判定」）----
    // 选中判定工具开的这一页：这个工具的项排在最前、检查项格加粗（空 = 不突出；setRows 换行之后照样按它排）
    void setFocusNode(const QString& strNode);
    QString focusNode() const { return m_strFocusNode; }   // 20261104 ZJH 此刻突出的工具（没有 = 空）
    // 一批限值正在写（「全部按图集」「按最近 20 件」）：宿主收到逐键的 limitWritten 时不各登记一步，整批写完收 limitsBatchWritten 登记一步
    bool batching() const { return m_bBatch; }
    // ---- 用例口 ----
    int currentRow() const;                          // 选中的行（没有 = -1）
    int currentColumn() const;                       // 选中的列（0 检查项、1 下限、2 实测、3 上限、4 判定；没有 = -1）
    QString rowText(int nRow) const;                 // 这一行检查项格的字（越界 = 空）
    QString cellText(int nRow, int nCol) const;      // 这一格的字（越界 = 空）
    int fillCount() const { return m_nFills; }       // setRows 换过几回（数刷新次数）
    QString editHintText() const;                    // 表头下那行「怎么改」的小字（没露 = 空）
    QString verdictText(int nRow) const;             // 20261104 ZJH P3d：这一行「判定」格的字（OK / NG / 缺值 / —；越界 = 空）
    QColor verdictColor(int nRow) const;             // 20261104 ZJH P3d：这一行「判定」格的字色（越界 = 无效色）
    bool rowEmphasized(int nRow) const;              // 20261104 ZJH P3d：这一行检查项格加粗了没有（突出的工具）
    QPushButton* recentButton() const { return m_pBtnRecent; }   // 20261104 ZJH P3d：「按最近 20 件定上下限」
    QString recentNoteText() const;                  // 20261104 ZJH P3d：按钮旁「只有 N 件」那一句（没露 = 空）
    // ---- 20261111 ZJH S4a（节点设置窗口退役：判定页每行「±」与「按图集」搬进总表）----
    // 按「±公差」定第 nRow 行的上下限（基准 = 最近一次该项实测的中位数；语义同窗口判定页）：两边一次写入、整批登记成一步撤销（limitsBatchWritten）。
    // 只读（从机 / 没有改参数权限 / 生产态）、没有基准值、说明行 = 拒绝（总表不变、底栏说原因、pWhy 填原因）。返回真 = 写进去了（值没变也算成功）
    // 20261111 ZJH S4 评审 S3：dBase 非 NaN = 用户在对话框里看到的基准——写入时这一行此刻的基准与它不一样（期间表刷新了）就拒绝并说原因
    bool applyTolerance(int nRow, double dTol, bool bPercent, QString* pWhy = nullptr, double dBase = std::numeric_limits<double>::quiet_NaN());
    // 只给第 nRow 行按图集定限（边距取表下那一格，缺省 10%，口径同「全部按图集」与窗口判定页「按图集」）；一步撤销；拒绝口径同上（没有图集统计也拒绝）
    bool applyImageSetToRow(int nRow, QString* pWhy = nullptr);
    QPushButton* toleranceButton() const { return m_pBtnTol; }   // 20261111 ZJH S4a：底部「± 公差…」按钮（作用在选中的那一行）
    QMenu* makeRowMenu(int nRow);                    // 20261111 ZJH S4a：第 nRow 行的右键菜单（调用方负责释放；空 = 越界）。动作 objectName：limitRowTolerance / limitRowImageSet

signals:
    // 20260925 ZJH 写成功一个键之后发（宿主据此刷新参数页签、别的窗口）；strHint 是给底栏的一句话
    // 20261104 ZJH P4 评审修复第 4 条：strRuleItem = 计算工具规则项的规则名（键是 rules 那一种；按键写的为空）——宿主的撤销合并键带上它，
    // 1 s 内改同一节点的两条规则是两步（只到 rules 会合成一步）
    void limitWritten(const QString& strStation, const QString& strNode, const QString& strKey, const QString& strRuleItem);
    void hintRequested(const QString& strText, int nMs);  // 20261031 ZJH 要底栏显示一句话：文字与停留毫秒
    // 20261104 ZJH P3d：一批限值写完（至少写成一个键才发）——宿主把整批登记成一步撤销（strText = 撤销栈里的说法）
    void limitsBatchWritten(const QString& strStation, const QString& strText);

private:
    void refill();                                   // 按 m_vecRows 重铺表格
    void onCellChanged(int nRow, int nCol);          // 用户改了限值格
    // 写一边并记撤回；成功后按**真正写进去的值**更新 m_vecRows 并重算实测（pWritten 回填那个值）
    bool writeLimit(int nRow, bool bLower, double dValue, double* pWritten, QString* pErr);
    void onApplyImageSet();                          // 「全部按图集」：有图集统计的行按极值 ± 边距定限
    void onApplyRecent();                            // 20261104 ZJH P3d：「按最近 20 件定上下限」：有产线实测的行按最近 20 件的极值 ± 边距定限（同一套算法）
    // 20261104 ZJH P3d：一批建议限值写进方案（按图集 / 按最近 N 件共用）。fnPropose(行, *建议) 交回真 = 这一行要改；逐行先下后上、
    // 只写有键且变了的一边、写反或出错的整行跳过（记进 *pFails）；写成至少一个键就发 limitsBatchWritten(strUndoText)。交回写成了几行
    int writeProposals(const std::function<bool(const LimitSheetRow&, LimitProposal*)>& fnPropose, const QString& strUndoText, QStringList* pFails);
    void applyFocusOrder();                          // 20261104 ZJH P3d：突出的工具的行挪到最前（同一工具内、别的工具之间保持原顺序）
    void refreshRecentButton();                      // 20261104 ZJH P3d：按各行产线实测的件数摆「按最近 20 件」的可用性、悬停与旁边那一句
    // 20261111 ZJH S4 评审：规则行两个限值一次交宿主（S8）、带工位的身份键与按身份键找行（S3 / S4 / S5）、写入前现问权限（S13）
    bool writeRuleBoth(int nRow, double dMin, double dMax, QString* pErr);
    QString identityOf(const LimitSheetRow& r) const;
    int rowOfIdentity(const QString& strIdentity) const;
    QString writeDeniedWhy() const;
    void onTolerance();                              // 20261111 ZJH S4a：「± 公差…」——弹小对话框问公差与绝对 / 百分比，确定后写选中行
    void refreshToleranceButton();                   // 20261111 ZJH S4a：按选中行与只读摆「± 公差…」的可用性与悬停（灰着说原因）
    void onRowContextMenu(const QPoint& pos);        // 20261111 ZJH S4a：表上右键：选中点到的行并弹行菜单
    void onRevert();                                 // 「撤回本页改动」
    void refreshRevertButton();                      // 按撤回记录的条数改按钮文字与可用性

    QString                 m_strStation;            // 20261031 ZJH 这张表属于哪个工位
    QVector<LimitSheetRow>  m_vecRows;               // 20261031 ZJH 表里的行，与表格逐行对应
    bool                    m_bReadOnly = false;     // 20261031 ZJH 只读：给了只读原因时为真（从机工位、没有改参数权限、方案里没这个工位）
    bool                    m_bFilling = false;      // 程序填表期间 cellChanged 不当用户输入
    WriteFn                 m_fnWrite;               // 20261031 ZJH 注入的写回函数，空 = 不能写
    // 20260925 ZJH 撤回记录：「节点|键」→ 本页第一次改它之前的值。同一个键改了几次，撤回的是最早那个
    QHash<QString, double>  m_mapOriginal;
    WriteRuleFn             m_fnWriteRule;           // 20261104 ZJH P3 评审第 11 条：注入的写规则限值函数（空 = 计算节点的行写不了）
    // 20261104 ZJH P3 评审第 11 条：计算节点规则的撤回记录「节点|规则名」→ 本页第一次改它之前的（下限, 上限）——键都是 rules，不能混进上面按键记的那一份
    QHash<QString, QPair<double, double>> m_mapRuleOriginal;

    int             m_nFills = 0;                    // 20261102 ZJH P3-4：setRows 换过几回（用例数刷新次数）
    QLabel*         m_pEditHint = nullptr;           // 20261102 ZJH P3-3：表头下一行小字「双击下限 / 上限格子输入，回车生效」（有行且可改才露）
    QLabel*         m_pHead = nullptr;               // 表头：工位 + 数据来源 + 只读原因
    QTableWidget*   m_pTable = nullptr;              // 检查项 | 下限 | 实测 | 上限
    EmptyState*     m_pEmpty = nullptr;              // 20261028 ZJH P3-g：没有可改的判定项时代替表格
    QDoubleSpinBox* m_pMargin = nullptr;             // 「按图集」的边距 %（20261104 ZJH P3d：「按最近 20 件」共用）
    QPushButton*    m_pBtnImageSet = nullptr;        // 20261031 ZJH 「全部按图集」按钮
    QPushButton*    m_pBtnRevert = nullptr;          // 20261031 ZJH 「撤回本页改动」按钮
    QPushButton*    m_pBtnRecent = nullptr;          // 20261104 ZJH P3d：「按最近 20 件定上下限」按钮
    QLabel*         m_pRecentNote = nullptr;         // 20261104 ZJH P3d：它旁边「只有 N 件，按这 N 件算」（都够 / 一件没有时藏）
    QPushButton*    m_pBtnTol = nullptr;             // 20261111 ZJH S4a：「± 公差…」按钮（作用在选中的行）
    QString         m_strReadOnlyNote;               // 20261111 ZJH S4a：setRows 给的只读原因（「± 公差…」灰着时悬停写它）
    QString         m_strFocusNode;                // 20261104 ZJH P3d：突出的工具（选中判定工具开的这一页；空 = 不突出）
    QHash<QString, int> m_mapOrder;                  // 20261104 ZJH P3d：setRows 给的原顺序（「节点|来源|名称」→ 第几；取消突出按它排回）
    bool            m_bBatch = false;                // 20261104 ZJH P3d：一批限值正在写（见 batching）
};

}
