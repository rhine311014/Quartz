// 20260915 ZJH M8-T2：见 LimitEditDialog.h 头注
#include "LimitEditDialog.h"
#include "CheckItem.h"
#include "CheckItemRows.h"   // formatRange

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>

namespace quartz::ui {

namespace {
// 20260915 ZJH 造一个数字框：范围放到 ±1e9，让"不限"的哨兵值也能原样进出；不合法的组合由 accept() 拦
QDoubleSpinBox* makeSpin(QWidget* pParent, double dValue, int nDecimals, const QString& strUnit, bool bEnabled) {
    auto* pSpin = new QDoubleSpinBox(pParent);
    pSpin->setRange(-1e9, 1e9);
    pSpin->setDecimals(nDecimals);
    pSpin->setValue(dValue);
    if (!strUnit.isEmpty()) pSpin->setSuffix(QStringLiteral(" ") + strUnit);
    pSpin->setEnabled(bEnabled);
    pSpin->setKeyboardTracking(false);
    return pSpin;
}
}   // namespace

LimitEditDialog::LimitEditDialog(const Setup& setup, QWidget* pParent) : QDialog(pParent), m_setup(setup) {
    setWindowTitle(QStringLiteral("改上下限：%1").arg(setup.strItem));
    setModal(true);
    auto* pForm = new QFormLayout(this);
    // 20260915 ZJH 当前实测放最上面：用户改限值就是在拿它当参照
    auto* pValue = new QLabel(QStringLiteral("%1%2").arg(QString::number(setup.dValue, 'g', 6),
                                                          setup.strUnit.isEmpty() ? QString() : QStringLiteral(" ") + setup.strUnit), this);
    pForm->addRow(QStringLiteral("当前实测"), pValue);
    pForm->addRow(QStringLiteral("现在的范围"), new QLabel(formatRange(setup.dMin, setup.dMax, setup.strUnit), this));
    // 20260915 ZJH 原来"不限"的一边（哨兵 ±1e9）预填当前实测值而不是显示一个 -1000000000：用户双击进来就是要给它
    // 设个数，从当前值起改比从一个天文数字起改快；提示行明说这是预填，不是现在生效的值
    const bool bMinWasOpen = abi::CheckItem::unlimited(setup.dMin);
    const bool bMaxWasOpen = abi::CheckItem::unlimited(setup.dMax);
    const bool bHasMin = !setup.keys.strMinKey.isEmpty();
    const bool bHasMax = !setup.keys.strMaxKey.isEmpty();
    m_pMin = makeSpin(this, bMinWasOpen ? setup.dValue : setup.dMin, setup.nDecimals, setup.strUnit, bHasMin);
    m_pMax = makeSpin(this, bMaxWasOpen ? setup.dValue : setup.dMax, setup.nDecimals, setup.strUnit, bHasMax);
    pForm->addRow(QStringLiteral("下限"), m_pMin);
    pForm->addRow(QStringLiteral("上限"), m_pMax);
    m_pHint = new QLabel(this);
    m_pHint->setWordWrap(true);
    QStringList lstNotes;
    if (!bHasMin) lstNotes << QStringLiteral("这一项只有上限（单边限），下限栏不可改");
    if (!bHasMax) lstNotes << QStringLiteral("这一项只有下限（单边限），上限栏不可改");
    if (bHasMin && bMinWasOpen) lstNotes << QStringLiteral("下限原来不限，已按当前实测预填");
    if (bHasMax && bMaxWasOpen) lstNotes << QStringLiteral("上限原来不限，已按当前实测预填");
    lstNotes << QStringLiteral("写入后下一件起生效，并记入审计");
    m_pHint->setText(lstNotes.join(QStringLiteral("；")));
    pForm->addRow(m_pHint);
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    pButtons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("写入"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(pButtons, &QDialogButtonBox::accepted, this, &LimitEditDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, this, &LimitEditDialog::reject);
    pForm->addRow(pButtons);
}

double LimitEditDialog::minValue() const { return m_pMin->value(); }
double LimitEditDialog::maxValue() const { return m_pMax->value(); }

void LimitEditDialog::accept() {
    // 20260915 ZJH 不合法就把原因写在提示行、留在窗里——弹第二个框打断用户，不如就地说清
    const QString strWhy = limitEditError(m_setup.keys, m_pMin->value(), m_pMax->value());
    if (!strWhy.isEmpty()) {
        m_pHint->setText(strWhy);
        return;
    }
    QDialog::accept();
}

}
