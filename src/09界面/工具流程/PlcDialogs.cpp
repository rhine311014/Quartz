// 20261101 ZJH P2 PLC 读 / 写的两个一级小对话框（见头文件）
#include "PlcDialogs.h"

#include "IconNames.h"       // 20261101 ZJH 按钮图标名（加 / 删 / 上下移）
#include "Icons.h"           // 20261101 ZJH themedIcon：图标按主题着色
#include "ThemedWidgets.h"   // 20261101 ZJH InlineBanner：框里的红字 / 提示
#include "UiMetrics.h"       // 20261101 ZJH 间隔取刻度令牌

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>   // 20261101 ZJH std::min：删行后选中挪到哪

namespace quartz::ui {

// ============================================================================
// 20261101 ZJH 「新建 PLC 通道」
// ============================================================================

// 20261101 ZJH 建表单：名称、协议、IP、端口、站号、串口、波特率；底下红字与「新建 / 取消」
PlcChannelDialog::PlcChannelDialog(const QJsonObject& comm, const QString& strDefaultName, CommCheckFn fnCheck, QWidget* pParent)
    : QDialog(pParent), m_comm(comm), m_fnCheck(std::move(fnCheck)) {
    setWindowTitle(tr("新建 PLC 通道"));                      // 20261101 ZJH 标题
    auto* pV = new QVBoxLayout(this);                          // 20261101 ZJH 竖排：表单、红字、按钮
    pV->setSpacing(uiTokens().nSpace2);                        // 20261101 ZJH 段与段之间 8
    m_pForm = new QFormLayout();                               // 20261101 ZJH 表单
    m_pName = new QLineEdit(strDefaultName, this);             // 20261101 ZJH 名称，缺省 PLC1 起自增
    m_pName->setObjectName(QStringLiteral("plcChName"));       // 20261101 ZJH 用例 / 样式按名字找
    m_pForm->addRow(tr("名称"), m_pName);                      // 20261101 ZJH 第一行
    m_pProto = new QComboBox(this);                            // 20261101 ZJH 协议
    // 20261101 ZJH 只列能读写寄存器、主站能主动去连的协议（显示名 + 类型）
    for (const PlcProtocolInfo& info : plcProtocols()) m_pProto->addItem(info.strText, info.strType);
    m_pForm->addRow(tr("协议"), m_pProto);                     // 20261101 ZJH 第二行
    m_pHost = new QLineEdit(this);                             // 20261101 ZJH 网口：IP
    m_pHost->setPlaceholderText(tr("例如 192.168.0.10"));      // 20261101 ZJH 空着时给个样子
    m_pForm->addRow(tr("IP 地址"), m_pHost);                   // 20261101 ZJH 网口才露
    m_pPort = new QSpinBox(this);                              // 20261101 ZJH 网口：端口
    m_pPort->setRange(1, 65535);                               // 20261101 ZJH 主站端口范围（同 CommConfig）
    m_pPort->setToolTip(tr("缺省按协议给；以 PLC 侧以太网设置为准"));   // 20261101 ZJH 悬停
    m_pForm->addRow(tr("端口"), m_pPort);                      // 20261101 ZJH 网口才露
    m_pUnit = new QSpinBox(this);                              // 20261101 ZJH Modbus：站号
    m_pUnit->setRange(0, 255);                                 // 20261101 ZJH 单元号范围（同 CommConfig）
    m_pUnit->setValue(1);                                      // 20261101 ZJH 缺省 1
    m_pUnit->setToolTip(tr("Modbus 的站号 / 单元号；串口时就是从站地址"));   // 20261101 ZJH 悬停
    m_pForm->addRow(tr("站号"), m_pUnit);                      // 20261101 ZJH Modbus 才露
    m_pSerial = new QLineEdit(this);                           // 20261101 ZJH 串口：串口名
    m_pSerial->setPlaceholderText(tr("例如 COM3"));            // 20261101 ZJH 空着时给个样子
    m_pForm->addRow(tr("串口"), m_pSerial);                    // 20261101 ZJH 串口才露
    m_pBaud = new QComboBox(this);                             // 20261101 ZJH 串口：波特率（常用档 + 可手输）
    m_pBaud->setEditable(true);                                // 20261101 ZJH 不在列表里的可以手输
    m_pBaud->addItems({QStringLiteral("9600"), QStringLiteral("19200"), QStringLiteral("38400"), QStringLiteral("57600"), QStringLiteral("115200")});   // 20261101 ZJH 常用档
    m_pBaud->setValidator(new QIntValidator(1, 10000000, m_pBaud));   // 20261101 ZJH 只收正整数
    m_pForm->addRow(tr("波特率"), m_pBaud);                    // 20261101 ZJH 串口才露
    m_pBoardChannel = new QSpinBox(this);                      // 20261110 ZJH 板卡：通道号
    m_pBoardChannel->setRange(1, 32767);                       // 20261110 ZJH 驱动的通道号范围（同 CommConfig）
    m_pBoardChannel->setValue(151);                            // 20261110 ZJH 缺省 151
    m_pBoardChannel->setToolTip(tr("CC-Link IE 控制网板卡第 1 块是 151，第 2 块 152，依此类推"));   // 20261110 ZJH 悬停
    m_pForm->addRow(tr("板卡通道号"), m_pBoardChannel);        // 20261110 ZJH 板卡才露
    m_pBoardNetwork = new QSpinBox(this);                      // 20261110 ZJH 板卡：网络号
    m_pBoardNetwork->setRange(0, 239);                         // 20261110 ZJH 网络号范围（同 CommConfig）
    m_pBoardNetwork->setValue(1);                              // 20261110 ZJH 缺省 1
    m_pBoardNetwork->setToolTip(tr("PLC 所在的网络号，以 PLC 网络参数为准"));   // 20261110 ZJH 悬停
    m_pForm->addRow(tr("网络号"), m_pBoardNetwork);            // 20261110 ZJH 板卡才露
    m_pBoardStation = new QSpinBox(this);                      // 20261110 ZJH 板卡：PLC 站号
    m_pBoardStation->setRange(0, 255);                         // 20261110 ZJH 站号范围（同 CommConfig）
    m_pBoardStation->setValue(1);                              // 20261110 ZJH 缺省 1
    m_pBoardStation->setToolTip(tr("PLC 在这个网络里的站号，以 PLC 网络参数为准"));   // 20261110 ZJH 悬停
    m_pForm->addRow(tr("PLC 站号"), m_pBoardStation);          // 20261110 ZJH 板卡才露
    pV->addLayout(m_pForm);                                    // 20261101 ZJH 表单入布局
    m_pError = new InlineBanner(this);                         // 20261101 ZJH 红字（缺省藏）
    m_pError->setObjectName(QStringLiteral("plcChError"));     // 20261101 ZJH 用例按名字找
    pV->addWidget(m_pError);                                   // 20261101 ZJH 表单下面
    auto* pBtns = new QDialogButtonBox(this);                  // 20261101 ZJH 按钮行
    QPushButton* pOk = pBtns->addButton(tr("新建"), QDialogButtonBox::AcceptRole);        // 20261101 ZJH 新建（过了校验才关框）
    QPushButton* pCancel = pBtns->addButton(tr("取消"), QDialogButtonBox::RejectRole);    // 20261101 ZJH 取消
    pOk->setDefault(true);                                     // 20261101 ZJH 回车 = 新建
    // 20261101 ZJH 点「新建」走校验（不接按钮框的 accepted：那会不经校验直接关框）
    connect(pOk, &QPushButton::clicked, this, [this] { tryAccept(); });
    connect(pCancel, &QPushButton::clicked, this, &QDialog::reject);   // 20261101 ZJH 取消关框、什么都不建
    pV->addWidget(pBtns);                                      // 20261101 ZJH 按钮行在最下
    // 20261101 ZJH 换协议：露 / 藏对应几项；端口没被人改过就换成这种协议的缺省
    connect(m_pProto, &QComboBox::currentIndexChanged, this, [this] { applyProtocol(!m_bPortTouched); });
    // 20261101 ZJH 人改了端口：之后换协议不再覆盖
    connect(m_pPort, &QSpinBox::valueChanged, this, [this] { if (!m_bSetting) m_bPortTouched = true; });
    applyProtocol(true);                                       // 20261101 ZJH 按第一种协议摆一次
}

// 20261101 ZJH 按协议露 / 藏几项
void PlcChannelDialog::applyProtocol(bool bResetPort) {
    const PlcProtocolInfo info = plcProtocolOf(m_pProto->currentData().toString());   // 20261101 ZJH 选中的协议
    const bool bNet = !info.bSerial && !info.bBoard;    // 20261110 ZJH 走网口（不是串口也不是板卡）
    m_pForm->setRowVisible(m_pHost, bNet);              // 20261101 ZJH 网口才有 IP
    m_pForm->setRowVisible(m_pPort, bNet);              // 20261101 ZJH 网口才有端口
    m_pForm->setRowVisible(m_pUnit, info.bUnit);        // 20261101 ZJH Modbus 才有站号
    m_pForm->setRowVisible(m_pSerial, info.bSerial);    // 20261101 ZJH 串口才有串口名
    m_pForm->setRowVisible(m_pBaud, info.bSerial);      // 20261101 ZJH 串口才有波特率
    m_pForm->setRowVisible(m_pBoardChannel, info.bBoard);   // 20261110 ZJH 板卡才有通道号
    m_pForm->setRowVisible(m_pBoardNetwork, info.bBoard);   // 20261110 ZJH 板卡才有网络号
    m_pForm->setRowVisible(m_pBoardStation, info.bBoard);   // 20261110 ZJH 板卡才有 PLC 站号
    // 20261101 ZJH 网口协议、端口没被人改过：换成这种协议的缺省端口
    if (bResetPort && bNet) {
        m_bSetting = true;                    // 20261101 ZJH 程序在填（不算人改）
        m_pPort->setValue(info.nDefaultPort); // 20261101 ZJH 缺省端口
        m_bSetting = false;                   // 20261101 ZJH 填完
    }
    m_pError->setMessage(InlineBanner::Level::Error, QString());   // 20261101 ZJH 换了协议：上一次的红字作废
    m_strErrField.clear();                                         // 20261101 ZJH 错的那一项也清掉
}

// 20261101 ZJH 此刻表单里的值
PlcChannelForm PlcChannelDialog::form() const {
    PlcChannelForm f;                                       // 20261101 ZJH 交回
    f.strName = m_pName->text().trimmed();                  // 20261101 ZJH 名称
    f.strProtocol = m_pProto->currentData().toString();     // 20261101 ZJH 协议类型
    f.strHost = m_pHost->text().trimmed();                  // 20261101 ZJH IP
    f.nPort = m_pPort->value();                             // 20261101 ZJH 端口
    f.nUnitId = m_pUnit->value();                           // 20261101 ZJH 站号
    f.strSerialPort = m_pSerial->text().trimmed();          // 20261101 ZJH 串口名
    f.nBaud = m_pBaud->currentText().trimmed().toInt();     // 20261101 ZJH 波特率（手输的也认；读不出 = 0，校验会拦）
    f.nBoardChannel = m_pBoardChannel->value();             // 20261110 ZJH 板卡通道号
    f.nBoardNetwork = m_pBoardNetwork->value();             // 20261110 ZJH 网络号
    f.nBoardStation = m_pBoardStation->value();             // 20261110 ZJH PLC 站号
    return f;   // 20261101 ZJH 交回
}

// 20261101 ZJH 用例口：填表（与人手填同一组控件）
void PlcChannelDialog::setForm(const PlcChannelForm& f) {
    m_pName->setText(f.strName);                        // 20261101 ZJH 名称
    chooseProtocol(f.strProtocol);                      // 20261101 ZJH 协议（会按协议露藏）
    m_pHost->setText(f.strHost);                        // 20261101 ZJH IP
    m_pPort->setValue(f.nPort);                         // 20261101 ZJH 端口（算人改过）
    m_pUnit->setValue(f.nUnitId);                       // 20261101 ZJH 站号
    m_pSerial->setText(f.strSerialPort);                // 20261101 ZJH 串口名
    m_pBaud->setEditText(QString::number(f.nBaud));     // 20261101 ZJH 波特率
    m_pBoardChannel->setValue(f.nBoardChannel);         // 20261110 ZJH 板卡通道号
    m_pBoardNetwork->setValue(f.nBoardNetwork);         // 20261110 ZJH 网络号
    m_pBoardStation->setValue(f.nBoardStation);         // 20261110 ZJH PLC 站号
}

// 20261101 ZJH 用例口：协议下拉选一项
void PlcChannelDialog::chooseProtocol(const QString& strType) {
    const int nIdx = m_pProto->findData(strType);   // 20261101 ZJH 第几项
    if (nIdx >= 0) m_pProto->setCurrentIndex(nIdx);  // 20261101 ZJH 选上（变了会发信号重摆）
}

// 20261101 ZJH 点「新建」：先过校验（CommConfig::fromJson），不过就红字说哪一项、焦点放过去、不关框
bool PlcChannelDialog::tryAccept() {
    QString strField;   // 20261101 ZJH 错的是哪一项
    const QString strProblem = plcChannelProblem(form(), m_comm, m_fnCheck, &strField);   // 20261101 ZJH 校验
    m_strErrField = strField;   // 20261101 ZJH 记下（用例看）
    // 20261101 ZJH 不过：红字、焦点放到错的那一项，不关框
    if (!strProblem.isEmpty()) {
        m_pError->setMessage(InlineBanner::Level::Error, strProblem);   // 20261101 ZJH 红字
        if (QWidget* pField = fieldWidget(strField)) pField->setFocus(Qt::OtherFocusReason);   // 20261101 ZJH 焦点放过去
        return false;   // 20261101 ZJH 不关
    }
    m_pError->setMessage(InlineBanner::Level::Error, QString());   // 20261101 ZJH 清掉红字
    accept();       // 20261101 ZJH 关框（exec 交回 Accepted）
    return true;    // 20261101 ZJH 过了
}

// 20261101 ZJH 用例看：红字
QString PlcChannelDialog::errorText() const { return m_pError->isHidden() ? QString() : m_pError->text(); }

// 20261101 ZJH 用例看：协议下拉的显示名
QStringList PlcChannelDialog::protocolTexts() const {
    QStringList lst;   // 20261101 ZJH 交回
    for (int i = 0; i < m_pProto->count(); ++i) lst << m_pProto->itemText(i);   // 20261101 ZJH 逐项
    return lst;   // 20261101 ZJH 交回
}

// 20261101 ZJH 某一项的输入控件
QWidget* PlcChannelDialog::fieldWidget(const QString& strField) const {
    if (strField == QLatin1String("name")) return m_pName;       // 20261101 ZJH 名称
    if (strField == QLatin1String("host")) return m_pHost;       // 20261101 ZJH IP
    if (strField == QLatin1String("port")) return m_pPort;       // 20261101 ZJH 端口
    if (strField == QLatin1String("unit")) return m_pUnit;       // 20261101 ZJH 站号
    if (strField == QLatin1String("serial")) return m_pSerial;   // 20261101 ZJH 串口
    if (strField == QLatin1String("baud")) return m_pBaud;       // 20261101 ZJH 波特率
    if (strField == QLatin1String("boardChannel")) return m_pBoardChannel;   // 20261110 ZJH 板卡通道号
    if (strField == QLatin1String("boardNetwork")) return m_pBoardNetwork;   // 20261110 ZJH 网络号
    if (strField == QLatin1String("boardStation")) return m_pBoardStation;   // 20261110 ZJH PLC 站号
    return nullptr;   // 20261101 ZJH 不认识
}

// 20261101 ZJH 用例看：某一项露着没有（看它自己的藏起标志：框没上屏也算）
bool PlcChannelDialog::fieldShown(const QString& strField) const {
    const QWidget* pField = fieldWidget(strField);   // 20261101 ZJH 那一项
    return pField && !pField->isHidden();            // 20261101 ZJH 没藏 = 露着
}

// ============================================================================
// 20261101 ZJH 「输出分配表」
// ============================================================================

// 20261101 ZJH 表头一句、五列的表、提示、按钮行（加一行 / 删除 / 上移 / 下移 / 关闭）
PlcRowsDialog::PlcRowsDialog(const QString& strTitle, int nStart, const QVector<abi::PlcRowSpec>& vecRows, QWidget* pParent)
    : QDialog(pParent), m_nStart(nStart), m_vecRows(vecRows) {
    setWindowTitle(strTitle);                 // 20261101 ZJH 标题（宿主给：哪个工具的分配表）
    auto* pV = new QVBoxLayout(this);         // 20261101 ZJH 竖排
    pV->setSpacing(uiTokens().nSpace2);       // 20261101 ZJH 段与段之间 8
    // 20261101 ZJH 表头一句：从哪个地址起、怎么占
    m_pStart = new QLabel(tr("从 %1 起按顺序占寄存器：16 位格式占 1 个字，32 位占 2 个").arg(plcAddrText(nStart, 1)), this);
    pV->addWidget(m_pStart);                  // 20261101 ZJH 最上
    m_pTable = new QTableWidget(0, 5, this);  // 20261101 ZJH 五列：结果 / 格式 / 倍率 / 字序 / 地址
    m_pTable->setObjectName(QStringLiteral("plcRowsTable"));   // 20261101 ZJH 用例 / 样式按名字找
    m_pTable->setHorizontalHeaderLabels({tr("结果"), tr("格式"), tr("倍率"), tr("字序"), tr("地址")});   // 20261101 ZJH 列名
    // 20261101 ZJH 倍率列头的悬停：现场最常问的那一句
    if (QTableWidgetItem* pHead = m_pTable->horizontalHeaderItem(2)) pHead->setToolTip(tr("PLC 只收整数时，×100 可保留两位小数"));
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);          // 20261101 ZJH 整行选（删 / 上下移按选中行）
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);         // 20261101 ZJH 一次一行
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);           // 20261101 ZJH 格子本身不编辑（都用格里的控件）
    m_pTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);   // 20261101 ZJH 结果列占满剩余宽度（不用按内容算宽：逐格算宽会卡）
    m_pTable->setMinimumSize(640, 240);       // 20261101 ZJH 留够五列与几行
    pV->addWidget(m_pTable, 1);               // 20261101 ZJH 表占满中间
    m_pMsg = new InlineBanner(this);          // 20261101 ZJH 提示（缺省藏）
    m_pMsg->setObjectName(QStringLiteral("plcRowsMsg"));   // 20261101 ZJH 用例按名字找
    pV->addWidget(m_pMsg);                    // 20261101 ZJH 表下面
    auto* pH = new QHBoxLayout();             // 20261101 ZJH 按钮行
    pH->setSpacing(uiTokens().nSpace2);       // 20261101 ZJH 按钮之间 8
    // 20261101 ZJH 一颗带图标的按钮
    const auto fnBtn = [this, pH](const char* szIcon, const QString& strText) {
        auto* pBtn = new QPushButton(themedIcon(QString::fromLatin1(szIcon)), strText, this);   // 20261101 ZJH 图标 + 字
        pBtn->setAutoDefault(false);   // 20261101 ZJH 回车不点它（表里按回车是交值）
        pH->addWidget(pBtn);           // 20261101 ZJH 排进按钮行
        return pBtn;                   // 20261101 ZJH 交回
    };
    QPushButton* pAdd = fnBtn(icons::kAdd, tr("加一行"));            // 20261101 ZJH 加一行（先挑结果字段）
    QPushButton* pDel = fnBtn(icons::kDelete, tr("删除这一行"));     // 20261101 ZJH 删选中行
    QPushButton* pUp = fnBtn(icons::kChevronUp, tr("上移"));        // 20261101 ZJH 选中行上移
    QPushButton* pDown = fnBtn(icons::kChevronDown, tr("下移"));    // 20261101 ZJH 选中行下移
    pH->addStretch(1);                                              // 20261101 ZJH 关闭推到最右
    auto* pClose = new QPushButton(tr("关闭"), this);               // 20261101 ZJH 关闭（改了的早已写回，没有「应用」）
    pClose->setAutoDefault(false);                                  // 20261101 ZJH 回车不关框
    pH->addWidget(pClose);                                          // 20261101 ZJH 最右
    pV->addLayout(pH);                                              // 20261101 ZJH 按钮行在最下
    connect(pAdd, &QPushButton::clicked, this, [this] { addRow(); });                                     // 20261101 ZJH 加一行
    connect(pDel, &QPushButton::clicked, this, [this] { removeRow(m_pTable->currentRow()); });            // 20261101 ZJH 删选中行
    connect(pUp, &QPushButton::clicked, this, [this] { moveRow(m_pTable->currentRow(), -1); });           // 20261101 ZJH 上移
    connect(pDown, &QPushButton::clicked, this, [this] { moveRow(m_pTable->currentRow(), 1); });          // 20261101 ZJH 下移
    connect(pClose, &QPushButton::clicked, this, &QDialog::accept);                                      // 20261101 ZJH 关框
    rebuildTable();   // 20261101 ZJH 按此刻的表摆一次
}

// 20261101 ZJH 宿主给字段显示名：给了就把结果列重摆一次
void PlcRowsDialog::setFieldTextFn(FieldTextFn fn) {
    m_fnFieldText = std::move(fn);   // 20261101 ZJH 记下
    rebuildTable();                  // 20261101 ZJH 结果列换成显示名
}

// 20261101 ZJH 按 m_vecRows 重摆整张表（格里的控件按行号接到下面的用例口上）
void PlcRowsDialog::rebuildTable() {
    m_bBuilding = true;                               // 20261101 ZJH 摆的过程中控件发的信号不当成人改
    m_pTable->setRowCount(0);                         // 20261101 ZJH 旧行连格里的控件一起去掉
    m_pTable->setRowCount(static_cast<int>(m_vecRows.size()));   // 20261101 ZJH 新的行数
    // 20261101 ZJH 逐行摆五格
    for (int i = 0; i < m_vecRows.size(); ++i) {
        const abi::PlcRowSpec& row = m_vecRows[i];   // 20261101 ZJH 这一行
        auto* pField = new QToolButton(m_pTable);    // 20261101 ZJH 结果字段：点了重挑
        pField->setText(m_fnFieldText ? m_fnFieldText(row.strKey) : row.strKey);   // 20261101 ZJH 「工具名.字段名」
        pField->setToolTip(tr("点一下重新选（%1）").arg(row.strKey));              // 20261101 ZJH 悬停带原键
        pField->setAutoRaise(true);                                                 // 20261101 ZJH 扁平外观
        connect(pField, &QToolButton::clicked, this, [this, i] { pickField(i); });  // 20261101 ZJH 重挑这一行
        m_pTable->setCellWidget(i, 0, pField);       // 20261101 ZJH 第一列
        auto* pFmt = new QComboBox(m_pTable);        // 20261101 ZJH 格式下拉（中文说明）
        for (const QString& strF : plcFormats()) pFmt->addItem(plcFormatText(strF), strF);   // 20261101 ZJH 五种格式
        int nFmt = pFmt->findData(row.strFormat);    // 20261101 ZJH 这一行的格式在第几项
        // 20261101 ZJH 手改坏的格式：照原文多挂一项（不悄悄改成别的，改不改由人定）
        if (nFmt < 0) {
            pFmt->addItem(plcFormatText(row.strFormat), row.strFormat);   // 20261101 ZJH 「不认识的格式：…」
            nFmt = pFmt->count() - 1;                                     // 20261101 ZJH 就是它
        }
        pFmt->setCurrentIndex(nFmt);                 // 20261101 ZJH 选上
        // 20261101 ZJH 人选了一种：写进这一行
        connect(pFmt, &QComboBox::currentIndexChanged, this, [this, i, pFmt] { if (!m_bBuilding) setFormat(i, pFmt->currentData().toString()); });
        m_pTable->setCellWidget(i, 1, pFmt);         // 20261101 ZJH 第二列
        auto* pScale = new QDoubleSpinBox(m_pTable); // 20261101 ZJH 倍率
        pScale->setRange(-1e9, 1e9);                 // 20261101 ZJH 宽范围（负数可用来翻符号）
        pScale->setDecimals(4);                      // 20261101 ZJH 四位小数
        pScale->setKeyboardTracking(false);          // 20261101 ZJH 打字过程中不交值（回车 / 失焦 / 点箭头才交）
        pScale->setValue(row.dScale);                // 20261101 ZJH 此刻的倍率
        pScale->setToolTip(tr("PLC 只收整数时，×100 可保留两位小数"));   // 20261101 ZJH 悬停
        // 20261101 ZJH 人交了值：写进这一行
        connect(pScale, &QDoubleSpinBox::valueChanged, this, [this, i](double d) { if (!m_bBuilding) setScale(i, d); });
        m_pTable->setCellWidget(i, 2, pScale);       // 20261101 ZJH 第三列
        auto* pOrder = new QComboBox(m_pTable);      // 20261101 ZJH 字序下拉（32 位才可选）
        pOrder->addItem(plcOrderText(QStringLiteral("highFirst")), QStringLiteral("highFirst"));   // 20261101 ZJH 高位字在前
        pOrder->addItem(plcOrderText(QStringLiteral("lowFirst")), QStringLiteral("lowFirst"));     // 20261101 ZJH 低位字在前
        int nOrd = pOrder->findData(row.strOrder);   // 20261101 ZJH 这一行的字序在第几项
        // 20261101 ZJH 手改坏的字序：照原文多挂一项
        if (nOrd < 0) {
            pOrder->addItem(plcOrderText(row.strOrder), row.strOrder);   // 20261101 ZJH 「不认识的字序：…」
            nOrd = pOrder->count() - 1;                                  // 20261101 ZJH 就是它
        }
        pOrder->setCurrentIndex(nOrd);               // 20261101 ZJH 选上
        // 20261101 ZJH 人选了一种：写进这一行
        connect(pOrder, &QComboBox::currentIndexChanged, this, [this, i, pOrder] { if (!m_bBuilding) setOrder(i, pOrder->currentData().toString()); });
        m_pTable->setCellWidget(i, 3, pOrder);       // 20261101 ZJH 第四列
        m_pTable->setItem(i, 4, new QTableWidgetItem());   // 20261101 ZJH 第五列：占的地址（refreshAddrs 填字）
    }
    m_bBuilding = false;   // 20261101 ZJH 摆完
    refreshAddrs();        // 20261101 ZJH 填地址、定字序可不可选
}

// 20261101 ZJH 只重算每行占的地址与字序可选（地址跨度与运行期同口径：abi/PlcRows.h）
void PlcRowsDialog::refreshAddrs() {
    const QVector<int> vecStarts = abi::plcRowStarts(m_nStart, m_vecRows);   // 20261101 ZJH 各行起点
    // 20261101 ZJH 逐行
    for (int i = 0; i < m_vecRows.size() && i < m_pTable->rowCount(); ++i) {
        const int nWords = abi::plcFormatWords(m_vecRows[i].strFormat);   // 20261101 ZJH 这一行占几个字
        if (QTableWidgetItem* pAddr = m_pTable->item(i, 4)) pAddr->setText(plcAddrText(vecStarts[i], nWords));   // 20261101 ZJH 「D100」/「D101–D102」
        // 20261101 ZJH 字序只对 32 位格式有意义：16 位灰着并说为什么
        if (auto* pOrder = qobject_cast<QComboBox*>(m_pTable->cellWidget(i, 3))) {
            pOrder->setEnabled(nWords == 2);   // 20261101 ZJH 32 位才可选
            pOrder->setToolTip(nWords == 2 ? tr("两个字谁在低地址，要与 PLC 程序的读法一致") : tr("16 位格式只占一个字，不分字序"));   // 20261101 ZJH 悬停
        }
    }
}

// 20261101 ZJH 交值：整张表写回（宿主经参数写入口写 rows：撤销、审计、热更新同其它参数）
void PlcRowsDialog::commit() {
    if (m_fnCommit) m_fnCommit(m_vecRows);   // 20261101 ZJH 没接宿主（单看）就只改框里的
}

// 20261101 ZJH 「加一行」：先挑结果字段，挑了才加（新行 32 位整数、×1、高位字在前）
bool PlcRowsDialog::addRow() {
    QString strKey;   // 20261101 ZJH 挑到的「节点.字段」
    if (!m_fnPick || !m_fnPick(QString(), &strKey) || strKey.trimmed().isEmpty()) return false;   // 20261101 ZJH 没挑：不加（不留一行空的进 PLC 表）
    abi::PlcRowSpec row;                         // 20261101 ZJH 新的一行
    row.strKey = strKey.trimmed();               // 20261101 ZJH 结果字段
    row.strFormat = QStringLiteral("s32");       // 20261101 ZJH 缺省 32 位整数（现场最常用）
    m_vecRows.append(row);                       // 20261101 ZJH 接在最后
    rebuildTable();                              // 20261101 ZJH 重摆
    m_pTable->selectRow(static_cast<int>(m_vecRows.size()) - 1);   // 20261101 ZJH 选中新行
    m_pMsg->setMessage(InlineBanner::Level::Info, QString());       // 20261101 ZJH 上一句提示作废
    commit();       // 20261101 ZJH 写回
    return true;    // 20261101 ZJH 加了
}

// 20261101 ZJH 点这一行的结果字段：重挑
bool PlcRowsDialog::pickField(int nRow) {
    if (nRow < 0 || nRow >= m_vecRows.size()) return false;   // 20261101 ZJH 越界
    QString strKey;   // 20261101 ZJH 挑到的
    if (!m_fnPick || !m_fnPick(m_vecRows[nRow].strKey, &strKey) || strKey.trimmed().isEmpty()) return false;   // 20261101 ZJH 取消：不动
    if (strKey.trimmed() == m_vecRows[nRow].strKey) return true;   // 20261101 ZJH 没换：不写
    m_vecRows[nRow].strKey = strKey.trimmed();                     // 20261101 ZJH 换上
    // 20261101 ZJH 只改这一格的字（不重摆：不在它自己的点击里删它）
    if (auto* pField = qobject_cast<QToolButton*>(m_pTable->cellWidget(nRow, 0))) {
        pField->setText(m_fnFieldText ? m_fnFieldText(m_vecRows[nRow].strKey) : m_vecRows[nRow].strKey);   // 20261101 ZJH 显示名
        pField->setToolTip(tr("点一下重新选（%1）").arg(m_vecRows[nRow].strKey));                        // 20261101 ZJH 悬停带原键
    }
    commit();       // 20261101 ZJH 写回
    return true;    // 20261101 ZJH 换了
}

// 20261101 ZJH 格式选一项（只收五种之一）
bool PlcRowsDialog::setFormat(int nRow, const QString& strFormat) {
    if (nRow < 0 || nRow >= m_vecRows.size() || !plcFormats().contains(strFormat)) return false;   // 20261101 ZJH 越界 / 不认识
    if (m_vecRows[nRow].strFormat == strFormat) return true;   // 20261101 ZJH 没变：不写
    m_vecRows[nRow].strFormat = strFormat;                     // 20261101 ZJH 换上
    // 20261101 ZJH 用例口直接调时让下拉跟上（人选的已经是它）
    if (auto* pFmt = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, 1)); pFmt && pFmt->currentData().toString() != strFormat) {
        m_bBuilding = true;                                    // 20261101 ZJH 程序在改，不回调
        pFmt->setCurrentIndex(pFmt->findData(strFormat));      // 20261101 ZJH 选上
        m_bBuilding = false;                                   // 20261101 ZJH 改完
    }
    refreshAddrs();   // 20261101 ZJH 后面各行的地址跟着挪、字序可不可选跟着变
    commit();         // 20261101 ZJH 写回
    return true;      // 20261101 ZJH 改了
}

// 20261101 ZJH 倍率交值：0 / 非有限拒绝（会把每个值都压成 0 写进 PLC——看着成功的错）
bool PlcRowsDialog::setScale(int nRow, double dScale) {
    if (nRow < 0 || nRow >= m_vecRows.size()) return false;   // 20261101 ZJH 越界
    auto* pScale = qobject_cast<QDoubleSpinBox*>(m_pTable->cellWidget(nRow, 2));   // 20261101 ZJH 这一行的倍率框
    // 20261101 ZJH 不能用：说一句、框里退回原值
    if (!abi::plcScaleUsable(dScale)) {
        m_pMsg->setMessage(InlineBanner::Level::Warn, tr("倍率不能是 0：PLC 会收到一串 0"));   // 20261101 ZJH 说原因
        // 20261101 ZJH 退回原值（程序在改，不回调）
        if (pScale) {
            m_bBuilding = true;                          // 20261101 ZJH 程序在改
            pScale->setValue(m_vecRows[nRow].dScale);    // 20261101 ZJH 原值
            m_bBuilding = false;                         // 20261101 ZJH 改完
        }
        return false;   // 20261101 ZJH 不写
    }
    m_pMsg->setMessage(InlineBanner::Level::Info, QString());   // 20261101 ZJH 上一句提示作废
    if (m_vecRows[nRow].dScale == dScale) return true;          // 20261101 ZJH 没变：不写
    m_vecRows[nRow].dScale = dScale;                            // 20261101 ZJH 换上
    // 20261101 ZJH 用例口直接调时让框跟上
    if (pScale && pScale->value() != dScale) {
        m_bBuilding = true;          // 20261101 ZJH 程序在改
        pScale->setValue(dScale);    // 20261101 ZJH 新值
        m_bBuilding = false;         // 20261101 ZJH 改完
    }
    commit();       // 20261101 ZJH 写回
    return true;    // 20261101 ZJH 改了
}

// 20261101 ZJH 字序选一项（只有 32 位格式可选）
bool PlcRowsDialog::setOrder(int nRow, const QString& strOrder) {
    if (nRow < 0 || nRow >= m_vecRows.size()) return false;   // 20261101 ZJH 越界
    if (abi::plcFormatWords(m_vecRows[nRow].strFormat) != 2 || !abi::plcOrderKnown(strOrder)) return false;   // 20261101 ZJH 16 位不分字序 / 不认识
    if (m_vecRows[nRow].strOrder == strOrder) return true;    // 20261101 ZJH 没变：不写
    m_vecRows[nRow].strOrder = strOrder;                      // 20261101 ZJH 换上
    // 20261101 ZJH 用例口直接调时让下拉跟上
    if (auto* pOrder = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, 3)); pOrder && pOrder->currentData().toString() != strOrder) {
        m_bBuilding = true;                                   // 20261101 ZJH 程序在改
        pOrder->setCurrentIndex(pOrder->findData(strOrder));  // 20261101 ZJH 选上
        m_bBuilding = false;                                  // 20261101 ZJH 改完
    }
    commit();       // 20261101 ZJH 写回
    return true;    // 20261101 ZJH 改了
}

// 20261101 ZJH 删这一行
bool PlcRowsDialog::removeRow(int nRow) {
    if (nRow < 0 || nRow >= m_vecRows.size()) return false;   // 20261101 ZJH 越界（没选行）
    m_vecRows.removeAt(nRow);   // 20261101 ZJH 删
    rebuildTable();             // 20261101 ZJH 重摆（后面各行的地址前移）
    // 20261101 ZJH 选中挪到原位置（删的是最后一行就选新的最后一行）
    if (!m_vecRows.isEmpty()) m_pTable->selectRow(std::min(nRow, static_cast<int>(m_vecRows.size()) - 1));
    commit();       // 20261101 ZJH 写回
    return true;    // 20261101 ZJH 删了
}

// 20261101 ZJH 上移（-1）/ 下移（+1）
bool PlcRowsDialog::moveRow(int nRow, int nDir) {
    const int nTo = nRow + nDir;   // 20261101 ZJH 挪到哪
    if (nRow < 0 || nRow >= m_vecRows.size() || nTo < 0 || nTo >= m_vecRows.size()) return false;   // 20261101 ZJH 越界 / 到头了
    m_vecRows.swapItemsAt(nRow, nTo);   // 20261101 ZJH 换位置
    rebuildTable();                     // 20261101 ZJH 重摆（两行的地址互换）
    m_pTable->selectRow(nTo);           // 20261101 ZJH 选中跟着走（连按几次接着挪）
    commit();       // 20261101 ZJH 写回
    return true;    // 20261101 ZJH 挪了
}

// 20261101 ZJH 用例看：这一行占的地址
QString PlcRowsDialog::addrText(int nRow) const {
    const QTableWidgetItem* pAddr = (nRow >= 0 && nRow < m_pTable->rowCount()) ? m_pTable->item(nRow, 4) : nullptr;   // 20261101 ZJH 地址格
    return pAddr ? pAddr->text() : QString();   // 20261101 ZJH 越界 = 空
}

// 20261101 ZJH 用例看：这一行结果字段格上的字
QString PlcRowsDialog::fieldText(int nRow) const {
    const auto* pField = qobject_cast<QToolButton*>(m_pTable->cellWidget(nRow, 0));   // 20261101 ZJH 结果格
    return pField ? pField->text() : QString();   // 20261101 ZJH 越界 = 空
}

// 20261101 ZJH 用例看：这一行格式格上的字
QString PlcRowsDialog::formatText(int nRow) const {
    const auto* pFmt = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, 1));   // 20261101 ZJH 格式格
    return pFmt ? pFmt->currentText() : QString();   // 20261101 ZJH 越界 = 空
}

// 20261101 ZJH 用例看：这一行的字序可不可选
bool PlcRowsDialog::orderEnabled(int nRow) const {
    const auto* pOrder = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, 3));   // 20261101 ZJH 字序格
    return pOrder && pOrder->isEnabled();   // 20261101 ZJH 越界 = 不可选
}

// 20261101 ZJH 用例看：框里那句提示
QString PlcRowsDialog::messageText() const { return m_pMsg->isHidden() ? QString() : m_pMsg->text(); }

// 20261101 ZJH 用例看：表头那句
QString PlcRowsDialog::startText() const { return m_pStart->text(); }

}  // namespace quartz::ui
