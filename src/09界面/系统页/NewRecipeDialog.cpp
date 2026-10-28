// 20261024 ZJH P2-a4「新建配方」小框（见头文件）
#include "NewRecipeDialog.h"

#include "NewSolution.h"   // nextFreeName：缺省名
#include "Theme.h"         // 红字、次要色
#include "ThemedWidgets.h"  // 20261028 ZJH P3-h：说明收进 ⓘ（withInfoTip）

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {

// 20261024 ZJH 一行文字：纯文本、折行、给了颜色就上色
QLabel* makeText(const QString& strText, const QColor& color, QWidget* pParent) {
    auto* pLabel = new QLabel(strText, pParent);   // 20261024 ZJH 标签
    pLabel->setTextFormat(Qt::PlainText);          // 20261024 ZJH 名字来自用户输入：不当富文本
    pLabel->setWordWrap(true);                     // 20261024 ZJH 长句折行
    if (color.isValid()) pLabel->setStyleSheet(QStringLiteral("color: %1;").arg(color.name()));   // i18n: skip（样式）
    return pLabel;   // 20261024 ZJH 交回
}

}  // namespace

NewRecipeDialog::NewRecipeDialog(const QString& strCurrentRecipe, const QStringList& lstTakenNames, int nStations, const QString& strPlcHow, CreateFn fnCreate,
                                 QWidget* pParent)
    : QDialog(pParent), m_fnCreate(std::move(fnCreate)) {
    setWindowTitle(tr("新建配方"));                       // 20261024 ZJH 标题
    const ThemeTokens& t = Theme::instance().tokens();    // 20261024 ZJH 红字、次要色
    auto* pOuter = new QVBoxLayout(this);                 // 20261024 ZJH 自上而下：表单 → 说明 → 红字 → 按钮
    auto* pForm = new QFormLayout();                      // 20261024 ZJH 表单
    m_pName = new QLineEdit(nextFreeName(tr("配方"), lstTakenNames), this);   // 20261024 ZJH 名字：配方N 里没被占的
    m_pName->setToolTip(tr("一个产品尺寸一份配方；名字就是配方文件名"));
    pForm->addRow(tr("名字"), m_pName);
    pForm->addRow(tr("配方号"), makeText(tr("建好时自动分、写死在文件里（以后增删改名都不变）"), QColor(), this));   // 20261024 ZJH 号由方案库扫描时写死（ADR 0028）
    if (!strPlcHow.isEmpty()) {   // 20261024 ZJH 组合根给了 PLC 那句话：摆出来
        m_pPlc = makeText(strPlcHow, t.colorTextDim, this);
        pForm->addRow(tr("PLC 换型"), m_pPlc);
    }
    auto* pStart = new QVBoxLayout();   // 20261024 ZJH 起点二选一
    m_pCopy = new QRadioButton(tr("照抄当前配方「%1」的参数、模板、测量框，再改不同的").arg(strCurrentRecipe), this);
    m_pCopy->setChecked(true);          // 20261024 ZJH 缺省照抄（来新尺寸多半只改几处）
    // 20261024 ZJH P2-a4 评审：全缺省时开着那份没存的改动不跟过来，切过去前先存回它——框里说清
    m_pDefaults = new QRadioButton(tr("全部用缺省（各工具标「本配方尚未设定」；当前配方没存的改动先存回它）"), this);
    pStart->addWidget(m_pCopy);
    pStart->addWidget(m_pDefaults);
    // 20261024 ZJH 两层说清——20261028 ZJH P3-h（设计 §8，审核 V13）：「配方不动方案那一层」的说明收进字段名「起点」后面的 ⓘ（原来是表单下面一段常驻小字，原字原样）
    pForm->addRow(withInfoTip(new QLabel(tr("起点"), this),
                              tr("不用动：%1 个工位、工具流程、相机、标定、PLC 地址——它们属于方案，所有配方共用。").arg(nStations), this),
                  pStart);
    pOuter->addLayout(pForm);
    m_pError = makeText(QString(), t.colorNgText, this);   // 20261024 ZJH 拒绝原因
    m_pError->hide();                                      // 20261024 ZJH 拒了才露
    pOuter->addWidget(m_pError);
    auto* pButtons = new QHBoxLayout();                    // 20261024 ZJH 按钮行（不设默认按钮：回车不等于建好并换过去）
    pButtons->addStretch(1);
    m_pCancel = new QPushButton(tr("取消"), this);
    m_pCancel->setAutoDefault(false);
    connect(m_pCancel, &QPushButton::clicked, this, &QDialog::reject);   // 20261024 ZJH 取消：什么都不写
    pButtons->addWidget(m_pCancel);
    m_pCreate = new QPushButton(tr("建好并换过去"), this);
    m_pCreate->setAutoDefault(false);
    connect(m_pCreate, &QPushButton::clicked, this, [this] { onCreate(); });   // 20261024 ZJH 建
    pButtons->addWidget(m_pCreate);
    pOuter->addLayout(pButtons);
}

NewRecipeDialog::RecipeStart NewRecipeDialog::start() const {
    return m_pDefaults->isChecked() ? RecipeStart::AllDefaults : RecipeStart::CopyCurrent;   // 20261024 ZJH 选的起点
}

void NewRecipeDialog::onCreate() {
    QString strPath;   // 20261024 ZJH 新配方文件
    QString strErr;    // 20261024 ZJH 拒绝原因 / 告警
    if (!m_fnCreate || !m_fnCreate(m_pName->text(), start(), &strPath, &strErr)) {   // 20261024 ZJH 拒了：写红字、框不关
        m_pError->setText(strErr.isEmpty() ? tr("建不了这份配方") : strErr);
        m_pError->show();
        return;
    }
    m_strPath = strPath;      // 20261024 ZJH 交给开框的人切过去
    m_strWarning = strErr;    // 20261024 ZJH 附带告警
    accept();                 // 20261024 ZJH 关框
}

}  // namespace quartz::ui
