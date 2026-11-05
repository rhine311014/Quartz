#pragma once
// ============================================================================
// 20261010 ZJH Q1-14 拍照位置表（设计 §6）：阶段板下方可折叠的一张表——位置名 / 相机 / 用途 / 点号 / 安装 / 位置工位（只读）。
//
// 增删行（1–16，到边界按钮灰）；随动不可选（随动安装在 Q10）。20261013 ZJH Q9c-T6 有拾取段时用途多一个「料」（点号 = Mark 序号 1–2）。
// 20261014 ZJH Q10b 更正：安装三项（固定 / 随动 / 眼在手上）都能选，改一行同一台相机的别的行跟着换；单元格控件不吃没焦点的滚轮。
// 改了就生效（不要「应用」按钮，用户 10-04）：
// 停手 0.8 s 校验，合法就经 fnApply 重生成主干、增删位置工位（组合根随后全量重装，改表本身记审计）；
// 不合法标红说原因、等接着改——中间态必然不合法（加了一行目标、它的对象还没配上）。
// 表格回调里一律不重摆自己（P2-5a C2 的老坑：在 itemChanged 里删掉正在改的那一项 = 释放后使用），读回与应用、重摆都在定时器里做。
// ============================================================================
#include "AssemblyDef.h"   // assembly::AssemblyDef / AsmPosition

#include <QStringList>   // 相机候选
#include <QWidget>       // 表
#include <functional>    // 应用回调

class QPushButton;       // 20261031 ZJH 加一行 / 删这一行
class QTableWidget;      // 20261031 ZJH 位置表本体
class QTimer;            // 20261031 ZJH 停手定时器与删除待确认的倒计时
class QToolButton;       // 20261031 ZJH 折叠头（带摘要）

namespace quartz::ui {

class ElidedChip;  // 20261031 ZJH 状态行（会让路）

// 20261031 ZJH 拍照位置表：增删改行，停手 0.8 秒校验后经钩子应用进方案
class AsmPositionTable : public QWidget {
    Q_OBJECT
public:
    // 20261010 ZJH 列
    // 20261026 ZJH P2-g3 加「看哪个 Mark」（文字，空 = 按相机）与「目标从哪来」（只目标行：拍一次留着 / 每次拍）
    // 20261027 ZJH A2-a2b 加「定位方式」（Mark 模板 / 找顶点）
    enum Column { ColName = 0, ColCamera, ColRole, ColPoint, ColMount, ColLookAt, ColFrom, ColLocator, ColStation, ColCount };
    // 20261010 ZJH 应用一份新表：返回真 = 表已进方案（*pErr 非空时是附带的告警，例如重装没成）；返回假 = 没改成、方案原样
    using ApplyFn = std::function<bool(const assembly::AssemblyDef& def, QString* pErr)>;

    explicit AsmPositionTable(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：搭折叠头、表、按钮与定时器
    void setApplyFn(ApplyFn fn);                       // 20261010 ZJH 阶段板接到组合根的 fnApplyTable
    // 20261011 ZJH Q2a-T11（Q1 M10）中枢此刻忙不忙：应用被拒时问它——忙就把改动留着、停手定时器重启，动作一结束自己生效
    void setBusyFn(std::function<bool()> fn);
    void setCameras(const QStringList& lstCameras);    // 20261010 ZJH 相机下拉的候选（方案 cameras 段的名字）
    // 20261010 ZJH 换工位 / 方案里的定义变了：换了工位丢掉没应用的改动；同一工位正在改时只记下方案那一份、不覆盖用户的改动
    void setDef(const QString& strStation, const assembly::AssemblyDef& def);

    // ---- 20261010 ZJH 用例与截图夹具（与用户点控件同一条路）----
    int rowCount() const;                              // 行数
    bool canAddRow() const;                            // 「加一行」能不能按（< 16）
    bool canRemoveRow() const;                         // 「删这一行」能不能按（> 1）
    bool addRow();                                     // 按「加一行」
    bool removeRow(int nRow);                          // 选中第 nRow 行再连按两下「删这一行」（20261011 ZJH Q2a-T11：删要再点一次确认）
    bool pressRemove(int nRow);                        // 20261011 ZJH Q2a-T11（Q1 M10）选中第 nRow 行按一下「删这一行」：第一下待确认（按钮变字变色 3 s），同一行 3 s 内再按才删
    bool removeArmed() const;                          // 20261011 ZJH 「删这一行」正待确认
    QString removeButtonText() const;                  // 20261011 ZJH 「删这一行」按钮上此刻的字
    int rebuildCount() const { return m_nRebuilds; }   // 20261011 ZJH Q2a 评审：整表重摆了几次（用例核「等忙期间不重摆」）
    bool setName(int nRow, const QString& strName);    // 改位置名
    bool setCamera(int nRow, const QString& strCam);   // 选相机
    bool setRole(int nRow, assembly::AsmRole eRole);   // 选用途
    bool setPoint(int nRow, int nPoint);               // 改点号
    bool pointEditable(int nRow) const;                // 20261012 ZJH Q9b-T3 点号框能不能改（标定点灰掉）
    int pointOf(int nRow) const;                       // 20261012 ZJH Q9b-T3 点号框里的数（没有这一行 = -1）
    QString summaryText() const;                       // 20261012 ZJH Q9b-T3 折叠头的摘要（位置数 · 点数 · 相机数）
    assembly::AsmRole roleOf(int nRow) const;          // 20261012 ZJH Q9b-T3 用途下拉选的（没有这一行 = 目标）
    bool followSelectable(int nRow) const;             // 安装下拉里「随动」能不能选（20261014 ZJH Q10b-T6 起恒真）
    bool setMount(int nRow, assembly::AsmMount eMount);   // 20261014 ZJH Q10b-T6 选安装方式（按相机联动）
    assembly::AsmMount mountOf(int nRow) const;           // 20261014 ZJH Q10b-T6 安装下拉此刻选的（没有这一行 = 固定）
    bool setLookAt(int nRow, const QString& strLookAt);   // 20261026 ZJH P2-g3 填「看哪个 Mark」
    QString lookAtOf(int nRow) const;                     // 20261026 ZJH P2-g3 「看哪个 Mark」格此刻的字
    bool setTargetEvery(int nRow, bool bEvery);           // 20261026 ZJH P2-g3 选「目标从哪来」（只目标行能选）
    bool fromEditable(int nRow) const;                    // 20261026 ZJH P2-g3 「目标从哪来」能不能选（目标行）
    bool setLocator(int nRow, const QString& strLocator);  // 20261027 ZJH A2-a2b 选定位方式（定位方式键 assembly::kAsmLocator*，空 = 形状匹配；下拉里没有 = 假）
    QWidget* cellWidgetForTest(int nRow, int nCol) const;  // 20261014 ZJH Q10b 评审 B-I3 用例口子：某一格的控件（发合成滚轮）
    QString followTip(int nRow) const;                 // 「随动」的悬停说明
    QString stationOf(int nRow) const;                 // 位置工位列的文字
    bool applyNow();                                   // 停手定时器到点同一条路：校验 → 应用
    bool pending() const { return m_bPending; }        // 有没应用的改动
    QString statusText() const;                        // 状态行全文
    bool expanded() const;                             // 展开着
    void setExpanded(bool bOn);                        // 展开 / 收起

signals:
    void applied();   // 20261010 ZJH 一份新表进了方案

private:
    void rebuildRows();                                // 20261010 ZJH 按 m_vecRows 重摆（只在 setDef / 定时器 / 增删行里调，不在单元格回调里调）
    void onCellEdited();                               // 20261010 ZJH 某一格改了：读回 m_vecRows、起停手定时器
    void readBack();                                   // 20261010 ZJH 表格 → m_vecRows（新行的位置工位名跟着位置名走）
    void linkMount(int nRow);                          // 20261014 ZJH Q10b-T6 第 nRow 行改了安装：同一台相机的别的行跟着换
    void adoptMount(int nRow);                         // 20261014 ZJH Q10b-T6 第 nRow 行换了相机：跟那台相机已有行的安装方式
    void adoptLookAt(int nRow);                        // 20261026 ZJH P2-g3 第 nRow 行换了相机、「看哪个 Mark」空着：跟那台相机已在看的那一处
    QString lookAtClash() const;                       // 20261026 ZJH P2-g3 两台不同相机看同一处：说法（没有 = 空）
    void notePending();                                // 20261010 ZJH 与方案那一份比：不同才算有改动，有改动就起停手定时器
    void refreshButtons();                             // 20261010 ZJH 增删按钮的可用性与折叠头的摘要
    void setStatus(const QString& strText, bool bError);   // 20261010 ZJH 状态行
    QString newRowName() const;                        // 20261010 ZJH 新行的位置名（不重名）
    bool isNewRow(int nRow) const;                     // 20261010 ZJH 这一行是方案里还没有的（位置工位名按位置名起）
    void onRemoveClicked();                            // 20261011 ZJH Q2a-T11 按了「删这一行」：待确认 / 删
    void doRemoveRow(int nRow);                        // 20261011 ZJH Q2a-T11 真删一行
    void setRemoveArmed(int nRow);                     // 20261011 ZJH Q2a-T11 待确认第 nRow 行（−1 = 不待确认，按钮复原）

    QString m_strStation;                         // 20261010 ZJH 当前装配工位
    QVector<assembly::AsmPosition> m_vecRows;     // 20261010 ZJH 表上这一份（含没应用的改动）——只有位置行，别的字段一律取方案那一份
    assembly::AssemblyDef m_defApplied;           // 20261010 ZJH 方案里那一份（应用时把上面的行套在它上面：品种等字段不会被写回旧值）
    QStringList m_lstCameras;              // 20261010 ZJH 相机候选
    ApplyFn m_fnApply;                     // 20261010 ZJH 应用回调
    bool m_bPending = false;               // 20261010 ZJH 有没应用的改动
    bool m_bFilling = false;               // 20261010 ZJH 程序化填表（不当成编辑）
    QToolButton* m_pToggle = nullptr;      // 20261010 ZJH 折叠头（带摘要）
    QWidget* m_pBody = nullptr;            // 20261010 ZJH 表 + 按钮 + 状态行
    QTableWidget* m_pTable = nullptr;      // 20261010 ZJH 表
    QPushButton* m_pAdd = nullptr;         // 20261010 ZJH 加一行
    QPushButton* m_pRemove = nullptr;      // 20261010 ZJH 删这一行
    ElidedChip* m_pStatus = nullptr;       // 20261010 ZJH 状态行（会让路）
    QTimer* m_pDebounce = nullptr;         // 20261010 ZJH 停手定时器
    std::function<bool()> m_fnBusy;        // 20261011 ZJH Q2a-T11 中枢忙不忙
    int m_nArmedRow = -1;                  // 20261011 ZJH Q2a-T11 「删这一行」待确认的行（−1 = 没有）
    int m_nRebuilds = 0;                   // 20261011 ZJH Q2a 评审：整表重摆计数
    QTimer* m_pArm = nullptr;              // 20261011 ZJH Q2a-T11 待确认 3 s 自清
};

}  // namespace quartz::ui
