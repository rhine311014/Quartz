// 20261024 ZJH P2-a3 「加工位」小框（见头文件）
#include "AddStationDialog.h"

#include "Theme.h"   // 红字、次要色
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：说明收进 ⓘ（withInfoTip）

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace quartz::ui {

AddStationDialog::AddStationDialog(const QJsonObject& oCameraCatalog, const QStringList& lstTakenNames, const QStringList& lstTakenCameras, CreateFn fnCreate,
                                   QWidget* pParent)
    : QDialog(pParent), m_lstKnownCameras(oCameraCatalog.keys()), m_lstTakenNames(lstTakenNames), m_lstTakenCameras(lstTakenCameras), m_fnCreate(std::move(fnCreate)) {
    setWindowTitle(tr("加工位"));                          // 20261024 ZJH 标题
    const ThemeTokens& t = Theme::instance().tokens();     // 20261024 ZJH 红字、次要色
    auto* pOuter = new QVBoxLayout(this);                  // 20261024 ZJH 自上而下：表单 → 说明 → 红字 → 按钮
    auto* pForm = new QFormLayout();                       // 20261024 ZJH 表单
    m_pKind = new QComboBox(this);                         // 20261024 ZJH 类型
    m_pKind->addItems({tr("检测工位"), tr("对位工位")});    // 20261024 ZJH 0 检测 / 1 对位
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：两种工位各生成什么的说明收进字段名「类型」后面的 ⓘ（原来是表单下面一段常驻小字，原字原样）
    pForm->addRow(withInfoTip(buddyLabel(tr("类型"), m_pKind, this),   // 20261028 ZJH P3-h 评审 3：字段名带伙伴（同原来 addRow(字串, 字段)）
                              tr("新检测工位每台相机带一个「图像源」（连续采集），工具在工具流程里加；对位工位的主干、位置工位一起生成。"
                                 "方案里没有的相机名先记成模拟相机。"), this),
                  m_pKind);
    m_strAutoName = nextFreeName(tr("工位"), m_lstTakenNames);   // 20261024 ZJH 缺省名：工位N 里没被占的
    m_pName = new QLineEdit(m_strAutoName, this);                // 20261024 ZJH 名字
    pForm->addRow(tr("名字"), m_pName);
    m_pCameraLabel = new QLabel(tr("相机"), this);         // 20261024 ZJH 检测：相机
    m_pCamera = new QComboBox(this);
    m_pCamera->setEditable(true);                          // 20261024 ZJH 可以直接输新名字（落成模拟相机）
    m_pCamera->setInsertPolicy(QComboBox::NoInsert);       // 20261024 ZJH 键入的名字回车不塞进列表
    m_pCamera->addItems(m_lstKnownCameras);                // 20261024 ZJH 可选的 = 方案里的相机
    QString strCam;                                        // 20261024 ZJH 缺省相机：方案里还没被用着的第一台，没有就起个新名字
    for (const QString& strKnown : m_lstKnownCameras) {    // 20261024 ZJH 按目录顺序找
        if (!m_lstTakenCameras.contains(strKnown)) { strCam = strKnown; break; }   // 20261024 ZJH 空着的：就它
    }
    if (strCam.isEmpty()) strCam = nextFreeName(tr("相机"), m_lstTakenCameras + m_lstKnownCameras);   // 20261024 ZJH 都占了：新名字
    m_pCamera->setCurrentText(strCam);
    m_pCamera->setToolTip(tr("这个检测工位用的相机；多台相机用顿号、逗号或分号隔开（例：相机1、相机2，一次触发每台各拍一张）；方案里没有的名字先记成模拟相机"));   // 20261026 ZJH P2-c4
    pForm->addRow(m_pCameraLabel, m_pCamera);
    m_pPosLabel = new QLabel(tr("拍照位置"), this);         // 20261024 ZJH 对位：拍照位置数
    m_pPositions = new QSpinBox(this);
    m_pPositions->setRange(1, 16);   // 20261027 ZJH P2-g4：1 = 上料定位（一行目标+对象）                         // 20261024 ZJH 2–16（奇数能键入，「加工位」时红字拒）
    m_pPositions->setSingleStep(2);                        // 20261024 ZJH 一个点 = 目标 + 对象
    m_pPositions->setValue(4);                             // 20261024 ZJH 缺省两个点
    m_pPositions->setSuffix(tr(" 个拍照位置"));
    m_pPositions->setToolTip(tr("1 = 上料定位（固定相机一次拍、目标是设好的基准）；2–16 的偶数 = 每个点目标 + 对象两个位置"));
    // 20261027 ZJH P2-g4：步进 2 从 1 往上会到 3（奇数）——落到奇数（1 以外）时往离开的方向补齐成偶数
    connect(m_pPositions, qOverload<int>(&QSpinBox::valueChanged), this, [this](int n) {
        const int nPrev = m_pPositions->property("prev").toInt();   // 20261027 ZJH 上一次的值
        m_pPositions->setProperty("prev", n);
        if (n > 1 && n % 2 != 0) m_pPositions->setValue(n > nPrev ? n - 1 : n + 1);
    });
    m_pPositions->setProperty("prev", m_pPositions->value());
    pForm->addRow(m_pPosLabel, m_pPositions);
    m_pAlignCams = new QLabel(this);                       // 20261024 ZJH 对位：按点分到的相机
    m_pAlignCams->setTextFormat(Qt::PlainText);
    m_pAlignCams->setWordWrap(true);
    pForm->addRow(QString(), m_pAlignCams);
    pOuter->addLayout(pForm);
    // 20261024 ZJH 说明（20261026 ZJH P2-c4：多相机每台一个图像源）——20261028 ZJH P3-h：挪进上面「类型」后面的 ⓘ
    m_pError = new QLabel(this);                           // 20261024 ZJH 拒绝原因
    m_pError->setTextFormat(Qt::PlainText);
    m_pError->setWordWrap(true);
    m_pError->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorNgText.name()));   // i18n: skip（样式）
    m_pError->hide();                                      // 20261024 ZJH 拒了才露
    pOuter->addWidget(m_pError);
    auto* pButtons = new QHBoxLayout();                    // 20261024 ZJH 按钮行（靠右；不设默认按钮：回车不等于「加工位」）
    pButtons->addStretch(1);
    m_pCancel = new QPushButton(tr("取消"), this);
    m_pCancel->setAutoDefault(false);
    connect(m_pCancel, &QPushButton::clicked, this, &QDialog::reject);   // 20261024 ZJH 取消：什么都不改
    pButtons->addWidget(m_pCancel);
    m_pCreate = new QPushButton(tr("加工位"), this);
    m_pCreate->setAutoDefault(false);
    connect(m_pCreate, &QPushButton::clicked, this, [this] { onCreate(); });   // 20261024 ZJH 加
    pButtons->addWidget(m_pCreate);
    pOuter->addLayout(pButtons);
    connect(m_pKind, &QComboBox::currentIndexChanged, this, [this] { onKindChanged(); });   // 20261024 ZJH 换类型
    connect(m_pPositions, &QSpinBox::valueChanged, this, [this] { syncAlign(); });          // 20261024 ZJH 位置数变了：重分相机
    onKindChanged();   // 20261024 ZJH 起始：检测（藏对位那几格）
}

void AddStationDialog::onKindChanged() {
    const bool bAlign = m_pKind->currentIndex() == 1;   // 20261024 ZJH 对位
    if (m_pName->text() == m_strAutoName) {             // 20261024 ZJH 名字没改过：换成新类型的缺省名
        m_strAutoName = nextFreeName(bAlign ? tr("对位") : tr("工位"), m_lstTakenNames);
        m_pName->setText(m_strAutoName);
    }
    m_pCameraLabel->setVisible(!bAlign);   // 20261024 ZJH 检测：相机
    m_pCamera->setVisible(!bAlign);
    m_pPosLabel->setVisible(bAlign);       // 20261024 ZJH 对位：拍照位置与分到的相机
    m_pPositions->setVisible(bAlign);
    m_pAlignCams->setVisible(bAlign);
    syncAlign();
}

QStringList AddStationDialog::alignCameras() const {
    // 20261024 ZJH 一个点一台（先挑空着的）；20261027 ZJH P2-g4：1 个位置（上料定位）也要一台
    return autoAlignCameras(std::max(1, m_pPositions->value() / 2), m_lstKnownCameras, m_lstTakenCameras, tr("相机"));
}

void AddStationDialog::syncAlign() {
    m_pAlignCams->setText(tr("相机按点分：%1（建好后在拍照位置表里逐行改）").arg(alignCameras().join(tr("、"))));   // 20261024 ZJH 分隔符也译
}

void AddStationDialog::onCreate() {
    NewStationRow row;                                  // 20261024 ZJH 交出去的一行
    row.bAlign = m_pKind->currentIndex() == 1;          // 20261024 ZJH 对位？
    row.strName = m_pName->text();                      // 20261024 ZJH 名字（方案去空白、查重名）
    row.nPositions = m_pPositions->value();             // 20261024 ZJH 拍照位置数（检测行不看）
    row.lstCameras = row.bAlign ? alignCameras() : splitCameraNames(m_pCamera->currentText(), m_lstKnownCameras);   // 20261024 ZJH 相机（20261026 ZJH P2-c4：一格可填多台；目录名不切）
    QString strErr;                                     // 20261024 ZJH 拒绝原因 / 告警
    if (!m_fnCreate || !m_fnCreate(row, &strErr)) {     // 20261024 ZJH 拒了（没给落盘的也算拒）：写红字、框不关
        m_pError->setText(strErr.isEmpty() ? tr("加不了这个工位") : strErr);
        m_pError->show();
        return;
    }
    m_strWarning = strErr;   // 20261024 ZJH 加成了：告警（重装没成）交给开框的人
    accept();                // 20261024 ZJH 关框
}

}  // namespace quartz::ui
