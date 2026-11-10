#pragma once
// ============================================================================
// 20261101 ZJH P2（用户 11-01 现场走查「输出在界面上能配完」）：PLC 读 / 写的两个一级小对话框（一个功能最多两级窗口：工具面板 → 这个框）。
//   · PlcChannelDialog「新建 PLC 通道」：名称（缺省 PLC1 起自增）、协议（只列能读写寄存器的）、网口给 IP / 端口 / 站号、串口给串口名 / 波特率；
//     点「新建」先过组合根注入的 CommConfig::fromJson，不过就在框里红字说哪一项错、不关框；
//   · PlcRowsDialog「输出分配表」：每行 结果字段（从上游输出里挑，显示「工具名.字段名」）/ 格式 / 倍率 / 字序（32 位才可选）/ 占的地址；
//     行可加、删、上下移。**不要「应用」按钮**：每交一次值就经宿主给的函数写回 rows（撤销、审计、热更新同其它参数），关框即完。
// 两个框都给了用例口（与点 / 选 / 输入同一条路），用例不 exec、不真弹
// ============================================================================
#include "PlcEdit.h"   // 20261101 ZJH 表单、协议表、校验、地址写法

#include <QDialog>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTableWidget;
class QToolButton;

namespace quartz::ui {

class InlineBanner;   // 20261101 ZJH 框里的红字（主题部件）

// 20261101 ZJH 「新建 PLC 通道」对话框
class PlcChannelDialog : public QDialog {
    Q_OBJECT
public:
    // 20261101 ZJH comm = 方案此刻的 comm 段（查重、校验用）；strDefaultName = 缺省名字；fnCheck = 组合根注入的 CommConfig::fromJson
    PlcChannelDialog(const QJsonObject& comm, const QString& strDefaultName, CommCheckFn fnCheck, QWidget* pParent = nullptr);
    PlcChannelForm form() const;                    // 20261101 ZJH 此刻表单里的值
    void setForm(const PlcChannelForm& form);       // 20261101 ZJH 用例口：填表（与人手填同一组控件）
    void chooseProtocol(const QString& strType);    // 20261101 ZJH 用例口：协议下拉选一项（端口没改过就换成这种协议的缺省端口）
    bool tryAccept();                               // 20261101 ZJH 点「新建」：校验过了关框交回真；不过红字说哪一项、不关框、交回假
    QString errorText() const;                      // 20261101 ZJH 用例看：红字（没有 = 空）
    QString errorField() const { return m_strErrField; }   // 20261101 ZJH 用例看：错的是哪一项（name / host / port / unit / serial / baud；没有 = 空）
    QStringList protocolTexts() const;              // 20261101 ZJH 用例看：协议下拉的显示名（顺序）
    bool fieldShown(const QString& strField) const; // 20261101 ZJH 用例看：某一项露着没有（host / port / unit / serial / baud）

private:
    void applyProtocol(bool bResetPort);   // 20261101 ZJH 按协议露 / 藏几项；bResetPort = 端口换成这种协议的缺省
    QWidget* fieldWidget(const QString& strField) const;   // 20261101 ZJH 某一项的输入控件

    QJsonObject m_comm;            // 20261101 ZJH 方案此刻的 comm 段
    CommCheckFn m_fnCheck;         // 20261101 ZJH 校验
    QFormLayout* m_pForm = nullptr;     // 20261101 ZJH 表单布局（按协议藏行）
    QLineEdit* m_pName = nullptr;       // 20261101 ZJH 名称
    QComboBox* m_pProto = nullptr;      // 20261101 ZJH 协议
    QLineEdit* m_pHost = nullptr;       // 20261101 ZJH IP 地址
    QSpinBox* m_pPort = nullptr;        // 20261101 ZJH 端口
    QSpinBox* m_pUnit = nullptr;        // 20261101 ZJH 站号
    QLineEdit* m_pSerial = nullptr;     // 20261101 ZJH 串口名
    QComboBox* m_pBaud = nullptr;       // 20261101 ZJH 波特率（可手输）
    QSpinBox* m_pBoardChannel = nullptr;   // 20261110 ZJH 三菱板卡：通道号
    QSpinBox* m_pBoardNetwork = nullptr;   // 20261110 ZJH 三菱板卡：网络号
    QSpinBox* m_pBoardStation = nullptr;   // 20261110 ZJH 三菱板卡：PLC 站号
    InlineBanner* m_pError = nullptr;   // 20261101 ZJH 红字
    QString m_strErrField;              // 20261101 ZJH 错的是哪一项
    bool m_bPortTouched = false;        // 20261101 ZJH 人改过端口：换协议不再覆盖
    bool m_bSetting = false;            // 20261101 ZJH 程序在填端口（不算人改）
};

// 20261101 ZJH 「输出分配表」对话框
class PlcRowsDialog : public QDialog {
    Q_OBJECT
public:
    using PickFn = std::function<bool(const QString& strCurrent, QString* pOut)>;          // 20261101 ZJH 挑一个结果字段（取消 = 假）
    using FieldTextFn = std::function<QString(const QString& strKey)>;                      // 20261101 ZJH 「节点.字段」→ 显示「工具名.字段名」
    using CommitFn = std::function<void(const QVector<abi::PlcRowSpec>& vecRows)>;         // 20261101 ZJH 交值：整张表写回 rows
    // 20261101 ZJH strTitle = 窗口标题；nStart = 起始地址（算每行占的地址）；vecRows = 此刻的表
    PlcRowsDialog(const QString& strTitle, int nStart, const QVector<abi::PlcRowSpec>& vecRows, QWidget* pParent = nullptr);
    void setPickFn(PickFn fn) { m_fnPick = std::move(fn); }                 // 20261101 ZJH 宿主给：弹字段选择窗（用例换成直接交回）
    void setFieldTextFn(FieldTextFn fn);                                    // 20261101 ZJH 宿主给：字段显示名（给了就重摆一次）
    void setCommitFn(CommitFn fn) { m_fnCommit = std::move(fn); }           // 20261101 ZJH 宿主给：写回 rows
    const QVector<abi::PlcRowSpec>& rows() const { return m_vecRows; }      // 20261101 ZJH 此刻的表
    // ---- 20261101 ZJH 用例口（与点按钮 / 下拉 / 输入同一条路）----
    bool addRow();                                           // 「加一行」：先挑字段，挑了才加（32 位整数、×1、高位字在前）
    bool pickField(int nRow);                                // 点这一行的结果字段：重挑
    bool setFormat(int nRow, const QString& strFormat);      // 格式下拉选一项
    bool setScale(int nRow, double dScale);                  // 倍率交值（0 / 非有限拒绝、说一句）
    bool setOrder(int nRow, const QString& strOrder);        // 字序下拉选一项（只有 32 位格式可选）
    bool removeRow(int nRow);                                // 删这一行
    bool moveRow(int nRow, int nDir);                        // 上移（-1）/ 下移（+1）
    QString addrText(int nRow) const;                        // 用例看：这一行占的地址（D100、D101–D102）
    QString fieldText(int nRow) const;                       // 用例看：这一行结果字段格上的字
    QString formatText(int nRow) const;                      // 用例看：这一行格式格上的字
    bool orderEnabled(int nRow) const;                       // 用例看：这一行的字序可不可选
    QString messageText() const;                             // 用例看：框里那句提示（没有 = 空）
    QString startText() const;                               // 用例看：表头那句「从 D100 起按顺序占」

private:
    void rebuildTable();   // 20261101 ZJH 按 m_vecRows 重摆整张表（加 / 删 / 挪之后）
    void refreshAddrs();   // 20261101 ZJH 只重算每行占的地址与字序可选（改了格式之后）
    void commit();         // 20261101 ZJH 交值：整张表写回

    int m_nStart = 0;                        // 20261101 ZJH 起始地址
    QVector<abi::PlcRowSpec> m_vecRows;      // 20261101 ZJH 此刻的表
    PickFn m_fnPick;                         // 20261101 ZJH 挑字段
    FieldTextFn m_fnFieldText;               // 20261101 ZJH 字段显示名
    CommitFn m_fnCommit;                     // 20261101 ZJH 写回
    QLabel* m_pStart = nullptr;              // 20261101 ZJH 表头那句
    QTableWidget* m_pTable = nullptr;        // 20261101 ZJH 表
    InlineBanner* m_pMsg = nullptr;          // 20261101 ZJH 提示（倍率不能是 0 之类）
    bool m_bBuilding = false;                // 20261101 ZJH 正在重摆（控件的信号不当成人改）
};

}  // namespace quartz::ui
