#pragma once
// 20260928 ZJH ⑤b P6b（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R11）：
// 节点设置窗口的「穴位」页——固定穴位的示教、编号、增删、容差、核对。只三个匹配有（规格里有 cavities 键），别的节点整页藏起来。
//
// 分层与区域页一致：判据全在 CavityTeach（纯函数，有用例）；本类只摆与转发——不认识 Solution，也不跑执行器。
//   · 要跑一轮的动作（示教 / 补新穴 / 按新模型重新归位 / 核对）只发信号，窗口派工，回来写回方案再重喂本页；
//   · 只改穴位列表的动作（删、手填加、重新编号、改坐标、清空）在页里算好新列表，经 cavitiesEdited 交给窗口写
//     （窗口把模型指纹与查找个数一并写上，见 CavityTeach 的 cavityWritePlan）。
// 与窗口其余各页同一个约定：改了立即生效，关窗「取消」按快照回滚（窗口的 ParamSnapshots 管，本页不管）。
//
// 图上点空处加穴 / 点选删除本期不做（Ruling ⑤b-ai）：表格增删 + 「补上这次找到的新件」覆盖常见情形
#include "CavityTeach.h"

#include <QString>
#include <QVector>
#include <QWidget>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTableWidget;
class QWidget;

namespace quartz::ui {

// 20260928 ZJH 页面内容：窗口换节点、写回、试跑回来都重喂一份
struct CavityView {
    QVector<CavityPt> vecCavities;   // 当前穴位（参考系；数组顺序就是穴位号）
    double  dTol = 0.0;              // cavityTol 现值（0 = 自动）
    bool    bStale = false;          // 存的模型指纹与现在的对不上（模型改过，穴位按旧模型示教的）
    bool    bHasRefImage = false;    // 有参考图（refImage 非空）——「在参考图上示教」才可点
    QString strVerify;               // 最近一次核对（这一轮不是穴位模式 / 还没跑为空）
};

class CavityPage : public QWidget {
    Q_OBJECT
public:
    explicit CavityPage(QWidget* pParent = nullptr);

    // 20260928 ZJH 全量刷新页面内容（表格、容差、过期提醒、核对）；最近一次动作的结果文字不动
    void setView(const CavityView& view);
    // 20260928 ZJH 执行器忙 / 图上编辑会话进行中：要跑一轮的按钮与改列表的按钮一并置灰（跑的那一轮回来要按派工时的列表写）
    void setBusy(bool bBusy);
    // 20260928 ZJH 最近一次动作的结果（示教了几个 / 为什么没写 / 补了几个）；bError 真时用不合格色
    void setMessage(const QString& strText, bool bError);
    // 20260928 ZJH 当前选的编号方式（示教回来按它编号）
    CavityOrder  order() const;
    CavityCorner corner() const;

signals:
    // 20260928 ZJH 示教：bOnReference 真 = 在参考图上（临时流程，找到的就是参考系坐标）、假 = 在当前工作图上（真流程跑到本节点，按输入基准反投影）
    void teachRequested(bool bOnReference);
    // 20260928 ZJH 补上这次找到的新件：在当前工作图上找全部，离已有穴够远的接在末尾（已有编号不动）
    void mergeRequested();
    // 20260928 ZJH 按新模型重新归位：在当前工作图上找全部，每个穴换成离它最近的件（编号不动）
    void relocateRequested();
    // 20260928 ZJH 核对：在当前工作图上运行到本节点（穴位模式），回来重喂 strVerify
    void verifyRequested();
    // 20260928 ZJH 列表在页里改好了（删 / 手填加 / 重新编号 / 改坐标 / 清空）。strWhat = 给提示行的一句（「删了 3 号穴」）
    void cavitiesEdited(const QVector<quartz::ui::CavityPt>& vec, const QString& strWhat);
    // 20260928 ZJH 容差改了（0 = 自动）
    void toleranceEdited(double dTol);

private:
    void rebuildTable();                        // 按 m_view 重摆表格（程序设值，不回发改坐标）
    void onCellChanged(int nRow, int nCol);     // 用户改了某格的行 / 列
    void onDeleteSelected();
    void onClear();
    void onAddByHand();
    void onRenumber();
    void onTolChanged(double dValue);
    void refreshEnabled();                      // 按忙 / 有没有穴 / 有没有参考图算各按钮可用性

    CavityView      m_view;
    bool            m_bBusy = false;
    bool            m_bFilling = false;          // 程序正在填表：cellChanged 不当用户改
    QPushButton*    m_pTeachRef = nullptr;       // 在参考图上示教
    QPushButton*    m_pTeachWork = nullptr;      // 在当前工作图上示教
    QWidget*        m_pStaleRow = nullptr;       // 模型改过的提醒 + 「按新模型重新归位」（不过期时整行藏）
    QPushButton*    m_pRelocate = nullptr;
    QComboBox*      m_pOrder = nullptr;          // 先行后列 / 先列后行
    QComboBox*      m_pCorner = nullptr;         // 从哪个角数起
    QPushButton*    m_pRenumber = nullptr;
    QTableWidget*   m_pTable = nullptr;          // 号 / 行 / 列（行、列可改）
    QPushButton*    m_pDelete = nullptr;
    QPushButton*    m_pClear = nullptr;
    QPushButton*    m_pMerge = nullptr;
    QDoubleSpinBox* m_pAddRow = nullptr;         // 手填加穴的行
    QDoubleSpinBox* m_pAddCol = nullptr;         // ……与列
    QPushButton*    m_pAdd = nullptr;
    QDoubleSpinBox* m_pTol = nullptr;            // 容差（0 = 自动）
    QLabel*         m_pTolHint = nullptr;        // 自动值 / 超半间距提醒
    QLabel*         m_pVerify = nullptr;         // 核对结果
    QPushButton*    m_pVerifyBtn = nullptr;
    QLabel*         m_pMessage = nullptr;        // 最近一次动作的结果
};

}   // namespace quartz::ui
