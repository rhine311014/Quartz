#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2-5a：调机态右栏「参数」页签顶上的「BV 模板」条——选中 BV 粗定位节点时露面。
//
// 用户的话（09-30 / 10-04 两条界面规矩）：主界面就地做、不弹窗；改了就生效、没有「应用」按钮。所以这里没有对话框、没有确定 / 取消：
//   · 「品种」「模板槽」两个下拉选编辑哪一份（缺省 = 对位当前品种的模板 0）；选中即把那一份载进下面属性面板的模板参数——
//     框选（训练框 / 搜索框）、训练、掩模都用主界面现成的那一套，改了即写回该品种的模板；
//   · 「新建 ▾」：这一份还没有模板时建它（拷当前这份 / BV 新建缺省）；「清掉 ▾」：清候补 / 删本品种模板（就地点两次确认，不弹框）；
//   · 「预览卡尺」：本地运行到这个节点，大图上画出卡尺随粗定位结果搬过去之后的位置；
//   · 精定位参数（工具类型 102 / 103 / 104 / 105 / 302 才有）在下面的表里逐格改，改一格校验一格，越界点名、不写。
// 本类只摆控件、转发意图；判断与写回都在 FlowEditController + BvTemplateEditor（逻辑层有用例）。
// 20261007 ZJH P2-5a 评审订正：精定位一格的改动**排队**发出（C2：同步发会在 itemChanged 回调里被宿主重摆删掉正在改的项）；
// 精定位表形状不变就原地改值（m7）；不分品种的节点「新建」就地二次确认并点名要生成模板的品种（M4）；删最后一个品种如实说后果（m6）。
// ============================================================================
#include "BvTemplateEdit.h"   // BvSlotRef、BvFineRow、BvTemplateEditor::ProductChoice

#include <QJsonValue>
#include <QString>
#include <QVector>
#include <QWidget>
#include <array>
#include <functional>   // 二次确认的动作

class QComboBox;        // 20261031 ZJH 前向声明：品种与模板槽下拉
class QLabel;           // 20261031 ZJH 前向声明：文字标签（本头文件里没有直接用到）
class QMenu;            // 20261031 ZJH 前向声明：「新建」「清掉」按钮挂的菜单
class QPushButton;      // 20261031 ZJH 前向声明：「预览卡尺」按钮
class QTimer;           // 20261031 ZJH 前向声明：二次确认时窗的定时器
class QToolButton;      // 20261031 ZJH 前向声明：带下拉菜单的工具按钮
class QTreeWidget;      // 20261031 ZJH 前向声明：精定位表
class QTreeWidgetItem;  // 20261031 ZJH 前向声明：精定位表的一行

namespace quartz::ui {

class ElidedChip;  // 20261031 ZJH 前向声明：会让路的文字标签

// 20261007 ZJH 条上要摆的全部事实（宿主按方案现算一份交进来，本类不读方案）
struct BvBarState {
    bool bShow = false;                                       // 20261007 ZJH 面板上是 BV 粗定位节点（否则整条藏起来）
    bool bEditable = false;                                   // 20261007 ZJH 能改（面板可写、有权限、钩子接上）
    bool bPerProduct = false;                                 // 20261007 ZJH 按品种（品种模板非空）
    QVector<BvTemplateEditor::ProductChoice> vecProducts;     // 20261007 ZJH 品种下拉
    BvSlotRef current;                                        // 20261007 ZJH 正在编辑的那一份
    std::array<bool, 5> arrSlotConfigured{};                  // 20261007 ZJH 当前品种的模板 0..候补 4 有没有模板
    QString strStatus;                                        // 20261007 ZJH 状态行
    bool bStatusWarn = false;                                 // 20261007 ZJH 状态行用琥珀色（取图变换提醒等）
    bool bStatusError = false;                                // 20261007 ZJH P2-5a 评审 m1：状态行用红色（改完模板缺对位方式要的辅助点：照写，但标红）
    bool bFine = false;                                       // 20261007 ZJH 有精定位段（工具类型不是 101）
    QVector<BvFineRow> vecFineRows;                           // 20261007 ZJH 精定位表
    QString strFineError;                                     // 20261007 ZJH 精定位读不出来的原因（显示在表的位置）
    // 20261007 ZJH P2-5a 评审 M4：不分品种的节点点「新建」会转成按品种，为这些品种生成模板（就地二次确认点名；按品种的节点为空）
    QVector<int> vecConvertProducts;
    // 20261007 ZJH P2-5a 复审 Minor 7：转按品种时点名建的那个品种（对位当前品种，不知道 = 0）；选「BV 缺省」时确认话点名它会报未训练
    int nConvertRequested = -1;
};

// 20261031 ZJH 「BV 模板」条：只摆控件、转发意图，判断与写回在宿主那边
class BvTemplateBar : public QWidget {
    Q_OBJECT
public:
    explicit BvTemplateBar(QWidget* pParent = nullptr);     // 20261031 ZJH 构造：建两个下拉、按钮、状态行与精定位表
    void setState(const BvBarState& state);                 // 20261007 ZJH 按事实重摆（下拉 / 按钮 / 表），不发任何信号
    void showMessage(const QString& strText, bool bError);  // 20261007 ZJH 状态行临时说一句（下一次 setState 之前一直在）
    // 20261007 ZJH 用户选了一份还没有模板的：下拉停在它上面（槽下拉按那个品种的配置重填）、说怎么建，缓冲不动——「新建」建的就是它
    void setPending(int nProduct, int nSlot, const std::array<bool, 5>& arrConfigured, const QString& strText);
    BvSlotRef chosenTarget() const;                         // 20261007 ZJH 两个下拉此刻选的（可能是还没有模板的那一份）
    // ---- 20261007 ZJH 离屏驱动程序用（与用户点下拉 / 改一格走同一条路；合成鼠标事件在本项目会挂死，见 qt-ui-smoke-harness-pitfalls）----
    void chooseTarget(int nProduct, int nSlot);             // 20261007 ZJH 等于用户在两个下拉里选了它
    bool editFineCell(const QString& strPath, const QString& strText);   // 20261007 ZJH 等于用户在这一格敲了字回车；没有这一格返回假
    int fineRowCount() const;                               // 20261007 ZJH 表里的行数（组 + 叶子）
    QString statusText() const;                             // 20261007 ZJH 状态行全文
    QTreeWidgetItem* fineItem(const QString& strPath) const;   // 20261007 ZJH P2-5a 评审 m7：路径对应的那一行（驱动程序核「原地更新、不重建」用；没有空指针）
    QTreeWidget* fineTree() const { return m_pFine; }       // 20261007 ZJH P2-5a 评审 m7：精定位表本身（驱动程序核滚动位置用）
    // 20261007 ZJH P2-5a 评审 M4 / m6：等于用户点了「新建 ▾」里的一项 / 「清掉 ▾」里的「删除本品种模板」（就地二次确认同一条路）
    void triggerCreate(bool bCopy);
    void triggerRemoveProduct();  // 20261031 ZJH 等于点了「清掉」菜单里的「删除本品种模板」

signals:
    void targetChosen(int nProduct, int nSlot);             // 20261007 ZJH 用户换了编辑目标（宿主判有没有模板）
    void createRequested(int nProduct, int nSlot, bool bCopy);   // 20261007 ZJH 新建这一份：bCopy 真 = 拷当前这份，假 = BV 新建缺省
    void clearSlotRequested(int nProduct, int nSlot);       // 20261007 ZJH 清掉这个候补（已就地二次确认）
    void removeProductRequested(int nProduct);              // 20261007 ZJH 删这个品种在这里的整套模板（已就地二次确认）
    void fineValueEdited(const QString& strPath, const QJsonValue& value);   // 20261007 ZJH 精定位一格改了（已按原类型解析）
    void previewRequested();                                // 20261007 ZJH 「预览卡尺」：本地运行到这个节点

private:
    void onComboActivated();                                // 20261007 ZJH 用户亲手换了品种或槽
    void onCreateClicked(bool bCopy);                       // 20261007 ZJH 「新建 ▾」的一项（不分品种转按品种时就地二次确认，评审 M4）
    void onClearSlotClicked();                              // 20261007 ZJH 「清掉这个候补」（就地二次确认）
    void onRemoveProductClicked();                          // 20261007 ZJH 「删除本品种模板」（就地二次确认；最后一个如实说后果，评审 m6）
    void onFineItemChanged(QTreeWidgetItem* pItem, int nColumn);   // 20261007 ZJH 表里一格改了
    void armOrFire(const QString& strKey, const QString& strAsk, const std::function<void()>& fnFire);   // 20261007 ZJH 就地二次确认
    void refillSlotCombo(int nSlot);                        // 20261007 ZJH 按当前品种的配置重填槽下拉
    void applyStatusColor();                                // 20261007 ZJH 状态行上色（主题令牌）
    // 20261007 ZJH P2-5a 评审 m7：精定位表——行的「形状」（路径 / 组 / 值类型 / 能不能改）没变就原地改值；变了才重建（重建也留住展开 / 滚动 / 当前格）
    bool fineShapeSame(const BvBarState& state) const;
    void updateFineValues(const BvBarState& state);         // 20261007 ZJH 原地改值（不删不建任何一项）
    void rebuildFine(const BvBarState& state);              // 20261007 ZJH 整表重建（保留展开 / 滚动 / 当前格）

    QComboBox*   m_pProduct = nullptr;     // 20261007 ZJH 品种下拉（data = 品种下标；不分品种时只有「顶层」一项）
    QComboBox*   m_pSlot = nullptr;        // 20261007 ZJH 模板槽下拉（data = 0..4）
    QToolButton* m_pBtnNew = nullptr;      // 20261007 ZJH 新建 ▾
    QToolButton* m_pBtnClear = nullptr;    // 20261007 ZJH 清掉 ▾
    QPushButton* m_pBtnPreview = nullptr;  // 20261007 ZJH 预览卡尺
    ElidedChip*  m_pStatus = nullptr;      // 20261007 ZJH 状态行（省略号让路，不撑宽右栏）
    ElidedChip*  m_pFineTitle = nullptr;   // 20261007 ZJH 「精定位参数」标题（20261007 ZJH 评审 m10：长标题换省略标签，不撑宽右栏）
    QTreeWidget* m_pFine = nullptr;        // 20261007 ZJH 精定位表（名称 | 值）
    QTimer*      m_pArmTimer = nullptr;    // 20261007 ZJH 二次确认的时窗（3 s）
    QString      m_strArmed;               // 20261007 ZJH 已按过一次、等确认的动作（空 = 没有）
    BvBarState   m_state;                  // 20261007 ZJH 上一次摆的事实
    QVector<BvFineRow> m_vecShownRows;     // 20261007 ZJH 评审 m7：精定位表此刻摆着的行（判形状变没变）
    bool         m_bShownEditable = false;  // 20261007 ZJH 评审 m7：摆的时候能不能改（变了要重建：格子的可编辑标志跟着变）
    QString      m_strShownFineError;      // 20261007 ZJH 评审 m7：摆的时候「读不出」那一行的原因
    bool         m_bFilling = false;       // 20261007 ZJH 程序化重摆中（控件信号不算用户动作）
    bool         m_bStatusError = false;   // 20261007 ZJH 状态行此刻是不是错误（红）
    bool         m_bStatusWarn = false;    // 20261007 ZJH 状态行此刻是不是提醒（琥珀）
};

}  // namespace quartz::ui
