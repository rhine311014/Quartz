// 20260915 ZJH M8-T2：见 LimitEditDialog.h 头注
#include "LimitEditDialog.h"
#include "CheckItem.h"
#include "CheckItemRows.h"   // formatRange
#include "Theme.h"           // 20260925 ZJH A7：依据行按严重程度着色
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：说明收进 ⓘ（withInfoTip）

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>   // 20260925 ZJH P1 复查 R6：数字框内部输入行的 textEdited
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
    // 20260928 ZJH ⑤b P3c：逐个检测时标题点明「N 个共用」——改的是这一项在每一个上的限，不只是被点的那一个
    // 20261029 ZJH 审核 S9：带上工位名（「改上下限：工位 · 项」）——登录框期间当前工位可能被 PLC 换掉，标题让人看得出改的是哪个工位
    if (!setup.strStation.isEmpty()) {   // 20261029 ZJH 调用方给了工位
        setWindowTitle(setup.nShared > 1 ? tr("改上下限：%1 · %2（%3 个共用）").arg(setup.strStation, setup.strItem).arg(setup.nShared)   // 20261029 ZJH 逐个检测
                                         : tr("改上下限：%1 · %2").arg(setup.strStation, setup.strItem));                              // 20261029 ZJH 普通
    } else {   // 20261029 ZJH 没给工位：老标题
        setWindowTitle(setup.nShared > 1 ? tr("改上下限：%1（%2 个共用）").arg(setup.strItem).arg(setup.nShared)
                                         : tr("改上下限：%1").arg(setup.strItem));
    }
    setModal(true);
    auto* pForm = new QFormLayout(this);
    // 20260915 ZJH 当前实测放最上面：用户改限值就是在拿它当参照
    const QString strUnitSuffix = setup.strUnit.isEmpty() ? QString() : QStringLiteral(" ") + setup.strUnit;
    QString strValue = QStringLiteral("%1%2").arg(QString::number(setup.dValue, 'g', 6), strUnitSuffix);
    // 20260928 ZJH ⑤b P3c：逐个检测时补上被点的是第几个、本件各个的实测范围（R12）
    if (setup.nShared > 1) {
        const QString strRange = setup.nSetValid <= 0 ? tr("都没量到")
                               : setup.dSetLo == setup.dSetHi ? QString::number(setup.dSetLo, 'g', 6) + strUnitSuffix
                               : QStringLiteral("%1 ~ %2%3").arg(QString::number(setup.dSetLo, 'g', 6), QString::number(setup.dSetHi, 'g', 6), strUnitSuffix);
        strValue += tr("（%1；本件 %2 个 %3）").arg(setup.strInstTag).arg(setup.nShared).arg(strRange);
    }
    auto* pValue = new QLabel(strValue, this);
    pForm->addRow(tr("当前实测"), pValue);
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：「现在的范围」后面挂 ⓘ，单边限 / 原来不限 / 写入后怎样这几条说明收进它（原来是两个数字框下面一段常驻折行字，原字原样）；
    // 说明在下面拼好后填进来（要先知道哪一边有参数键、哪一边原来不限）
    InfoTip* pRangeTip = nullptr;   // 20261028 ZJH withInfoTip 交回的 ⓘ
    pForm->addRow(withInfoTip(new QLabel(tr("现在的范围"), this), QString(), this, &pRangeTip),
                  new QLabel(formatRange(setup.dMin, setup.dMax, setup.strUnit), this));   // 20261028 ZJH 值：现在的上下限（字段名后的 ⓘ 说明在下面拼好再填）
    // 20260915 ZJH 原来"不限"的一边（哨兵 ±1e9）预填当前实测值而不是显示一个 -1000000000：用户双击进来就是要给它
    // 设个数，从当前值起改比从一个天文数字起改快；提示行明说这是预填，不是现在生效的值
    const bool bMinWasOpen = abi::CheckItem::unlimited(setup.dMin);
    const bool bMaxWasOpen = abi::CheckItem::unlimited(setup.dMax);
    m_bMinWasOpen = bMinWasOpen;   // 20260925 ZJH A7：记下来，写回时靠它判断预填值算不算用户的意图
    m_bMaxWasOpen = bMaxWasOpen;
    const bool bHasMin = !setup.keys.strMinKey.isEmpty();
    const bool bHasMax = !setup.keys.strMaxKey.isEmpty();
    m_pMin = makeSpin(this, bMinWasOpen ? setup.dValue : setup.dMin, setup.nDecimals, setup.strUnit, bHasMin);
    m_pMax = makeSpin(this, bMaxWasOpen ? setup.dValue : setup.dMax, setup.nDecimals, setup.strUnit, bHasMax);
    pForm->addRow(tr("下限"), m_pMin);
    pForm->addRow(tr("上限"), m_pMax);
    m_pHint = new QLabel(this);   // 20261028 ZJH P3-h：只剩写不进时的原因行（accept 里填；起始空着，不再常驻说明）
    m_pHint->setWordWrap(true);   // 20261028 ZJH 原因可能长：折行
    m_pHint->hide();              // 20261028 ZJH P3-h 评审：起始没有原因——藏起不占一格行距（写不进时 accept 里露）
    QStringList lstNotes;
    if (!bHasMin) lstNotes << tr("这一项只有上限（单边限），下限栏不可改");
    if (!bHasMax) lstNotes << tr("这一项只有下限（单边限），上限栏不可改");
    // 20260925 ZJH A7：措辞改成说清楚"不动就保持不限"——原先只说"已预填"，而写回时预填值会被当成新限值写进去
    if (bHasMin && bMinWasOpen) lstNotes << tr("下限原来不限：不动它就保持不限，框里预填的实测值只作参照");
    if (bHasMax && bMaxWasOpen) lstNotes << tr("上限原来不限：不动它就保持不限，框里预填的实测值只作参照");
    lstNotes << tr("写入后下一件起生效，并记入审计；这一项的 SPC 会从零重新积累");
    pRangeTip->setTip(lstNotes.join(tr("；")));   // 20261028 ZJH P3-h：说明写进「现在的范围」后面的 ⓘ（原来 setText 到常驻提示行）
    pForm->addRow(m_pHint);
    // 20260925 ZJH A7：依据行。改限最缺的就是"改完会怎样"——最近这些件在新限值下会多几件 NG，
    // 写入之前就看得到，而不是写完等一批 NG 冒出来才知道。跟着两个数字框实时重算
    m_pImpact = new QLabel(this);
    m_pImpact->setWordWrap(true);
    pForm->addRow(m_pImpact);
    // 20260925 ZJH 连接放在初值设好之后：构造时 setValue 发的那一次 valueChanged 不能算"用户动过"
    connect(m_pMin, &QDoubleSpinBox::valueChanged, this, [this](double) { m_bMinTouched = true; refreshImpact(); });
    connect(m_pMax, &QDoubleSpinBox::valueChanged, this, [this](double) { m_bMaxTouched = true; refreshImpact(); });
    // 20260925 ZJH P1 复查 R6：**一路敲下来值始终没变过时，valueChanged 一次都不发**。
    // 例：预填的当前实测是 5，用户全选后敲「5」想把下限定在 5——原先这一下被当成"没动过"，写回时保持不限，意图静默丢了。
    // （逐字敲多位数一般会经过别的中间值、会发 valueChanged；探针实测过，漏的就是这种一步落在原值上的输入。）
    // 数字框内部那个输入行只要被用户敲过就算动过：textEdited 只由用户输入触发，构造时的 setValue 不发（同一探针实测）。
    // lineEdit() 是受保护成员，只能按子对象找
    if (auto* pEditMin = m_pMin->findChild<QLineEdit*>()) {
        connect(pEditMin, &QLineEdit::textEdited, this, [this](const QString&) { m_bMinTouched = true; refreshImpact(); });
    }
    if (auto* pEditMax = m_pMax->findChild<QLineEdit*>()) {
        connect(pEditMax, &QLineEdit::textEdited, this, [this](const QString&) { m_bMaxTouched = true; refreshImpact(); });
    }
    refreshImpact();
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    pButtons->button(QDialogButtonBox::Ok)->setText(tr("写入"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    connect(pButtons, &QDialogButtonBox::accepted, this, &LimitEditDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, this, &LimitEditDialog::reject);
    pForm->addRow(pButtons);
}

double LimitEditDialog::minValue() const { return effectiveLimit(m_bMinWasOpen, m_bMinTouched, m_pMin->value(), m_setup.dMin); }
double LimitEditDialog::maxValue() const { return effectiveLimit(m_bMaxWasOpen, m_bMaxTouched, m_pMax->value(), m_setup.dMax); }

void LimitEditDialog::refreshImpact() {
    // 20260925 ZJH 试算的限值按**实际要写回的**算：没有参数键的那一边一律当不限（与窗口写回、底栏提示同一口径）
    const double dMinNew = m_setup.keys.strMinKey.isEmpty() ? -1e9 : minValue();
    const double dMaxNew = m_setup.keys.strMaxKey.isEmpty() ? 1e9 : maxValue();
    // 20260928 ZJH ⑤b P3d：逐个检测的项一件 N 个样本，依据行写「次」不写「件」（最后一个参数）
    // 20260928 ZJH ⑤b P7c：逐个检测的项补件数（记录号只在这时给），固定穴位补「N 个穴位合计」
    const bool bPerInstance = m_setup.nShared > 1;
    const LimitImpactLine line = limitImpactLine(m_setup.vecRecent, m_setup.nInvalid, m_setup.strSince,
                                                 m_setup.dMin, m_setup.dMax, dMinNew, dMaxNew,
                                                 bPerInstance ? tr("次") : tr("件"),
                                                 bPerInstance ? m_setup.vecRecentRecords : QVector<quint64>{}, m_setup.nCavities);
    m_pImpact->setText(line.strText);
    const ThemeTokens& t = Theme::instance().tokens();
    // 标黄 = 样本少仅供参考；标红 = 新增 NG 多（多半是误操作，例如把一边改得太紧）
    const QString strColor = line.nLevel == 2 ? t.colorNgText.name() : line.nLevel == 1 ? t.colorWarnText.name() : QString();
    m_pImpact->setStyleSheet(strColor.isEmpty() ? QString() : QStringLiteral("color: %1;").arg(strColor));
}

void LimitEditDialog::accept() {
    // 20260915 ZJH 不合法就把原因写在提示行、留在窗里——弹第二个框打断用户，不如就地说清
    // 20260925 ZJH A7：用**实际要写回的值**查合法性。原先直接读框里的数——原本不限、没动过的那一边
    // 框里是预填的实测值，用户把上限改到实测以下时会被误判"下限大于上限"而写不进去
    const QString strWhy = limitEditError(m_setup.keys, minValue(), maxValue());
    if (!strWhy.isEmpty()) {
        m_pHint->setText(strWhy);
        m_pHint->show();   // 20261028 ZJH P3-h 评审：有原因才露这一行
        return;
    }
    QDialog::accept();
}

}
