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
    auto* pSpin = new QDoubleSpinBox(pParent);  // 20261031 ZJH 新数字框，父对象管释放
    pSpin->setRange(-1e9, 1e9);                 // 20261031 ZJH 范围放到正负 1e9，哨兵也能进出
    pSpin->setDecimals(nDecimals);              // 20261031 ZJH 按参数规格的小数位
    pSpin->setValue(dValue);                    // 20261031 ZJH 初值
    if (!strUnit.isEmpty()) pSpin->setSuffix(QStringLiteral(" ") + strUnit);  // 20261031 ZJH 有单位就做后缀
    pSpin->setEnabled(bEnabled);                // 20261031 ZJH 没有这一边的参数键时禁用
    pSpin->setKeyboardTracking(false);          // 20261031 ZJH 敲完才发值变化，不逐字发
    return pSpin;  // 20261031 ZJH 交回造好的数字框
}
}   // namespace

// 20261031 ZJH 建小窗：当前实测、现在的范围、上下限两个框、依据行与写入取消按钮
LimitEditDialog::LimitEditDialog(const Setup& setup, QWidget* pParent) : QDialog(pParent), m_setup(setup) {
    // 20260928 ZJH ⑤b P3c：逐个检测时标题点明「N 个共用」——改的是这一项在每一个上的限，不只是被点的那一个
    // 20261029 ZJH 审核 S9：带上工位名（「改上下限：工位 · 项」）——登录框期间当前工位可能被 PLC 换掉，标题让人看得出改的是哪个工位
    if (!setup.strStation.isEmpty()) {   // 20261029 ZJH 调用方给了工位
        setWindowTitle(setup.nShared > 1 ? tr("改上下限：%1 · %2（%3 个共用）").arg(setup.strStation, setup.strItem).arg(setup.nShared)   // 20261029 ZJH 逐个检测
                                         : tr("改上下限：%1 · %2").arg(setup.strStation, setup.strItem));                              // 20261029 ZJH 普通
    } else {   // 20261029 ZJH 没给工位：老标题
        setWindowTitle(setup.nShared > 1 ? tr("改上下限：%1（%2 个共用）").arg(setup.strItem).arg(setup.nShared)  // 20261031 ZJH 逐个检测写「N 个共用」，否则只写项名
                                         : tr("改上下限：%1").arg(setup.strItem));
    }
    setModal(true);  // 20261031 ZJH 模态：改完才回运行画面
    auto* pForm = new QFormLayout(this);  // 20261031 ZJH 表单布局：左标签右值
    // 20260915 ZJH 当前实测放最上面：用户改限值就是在拿它当参照
    const QString strUnitSuffix = setup.strUnit.isEmpty() ? QString() : QStringLiteral(" ") + setup.strUnit;
    QString strValue = QStringLiteral("%1%2").arg(QString::number(setup.dValue, 'g', 6), strUnitSuffix);  // 20261031 ZJH 当前实测的值，6 位有效数字加单位
    // 20260928 ZJH ⑤b P3c：逐个检测时补上被点的是第几个、本件各个的实测范围（R12）
    if (setup.nShared > 1) {  // 20261031 ZJH 逐个检测：补被点的是哪一个、本件各个的实测范围
        const QString strRange = setup.nSetValid <= 0 ? tr("都没量到")  // 20261031 ZJH 一个都没量到 / 最小等于最大写一个数 / 写成区间
                               : setup.dSetLo == setup.dSetHi ? QString::number(setup.dSetLo, 'g', 6) + strUnitSuffix
                               : QStringLiteral("%1 ~ %2%3").arg(QString::number(setup.dSetLo, 'g', 6), QString::number(setup.dSetHi, 'g', 6), strUnitSuffix);
        strValue += tr("（%1；本件 %2 个 %3）").arg(setup.strInstTag).arg(setup.nShared).arg(strRange);  // 20261031 ZJH 括号里补序号、个数与本件范围
    }
    auto* pValue = new QLabel(strValue, this);  // 20261031 ZJH 当前实测一行
    pForm->addRow(tr("当前实测"), pValue);          // 20261031 ZJH 放在表单最上面
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：「现在的范围」后面挂 ⓘ，单边限 / 原来不限 / 写入后怎样这几条说明收进它（原来是两个数字框下面一段常驻折行字，原字原样）；
    // 说明在下面拼好后填进来（要先知道哪一边有参数键、哪一边原来不限）
    InfoTip* pRangeTip = nullptr;   // 20261028 ZJH withInfoTip 交回的 ⓘ
    // 20261031 ZJH 「现在的范围」一行：标签后挂 ⓘ，值写现在生效的上下限
    pForm->addRow(withInfoTip(new QLabel(tr("现在的范围"), this), QString(), this, &pRangeTip),
                  new QLabel(formatRange(setup.dMin, setup.dMax, setup.strUnit), this));   // 20261028 ZJH 值：现在的上下限（字段名后的 ⓘ 说明在下面拼好再填）
    // 20260915 ZJH 原来"不限"的一边（哨兵 ±1e9）预填当前实测值而不是显示一个 -1000000000：用户双击进来就是要给它
    // 设个数，从当前值起改比从一个天文数字起改快；提示行明说这是预填，不是现在生效的值
    const bool bMinWasOpen = abi::CheckItem::unlimited(setup.dMin);
    const bool bMaxWasOpen = abi::CheckItem::unlimited(setup.dMax);  // 20261031 ZJH 上限原来是不是不限（哨兵）
    m_bMinWasOpen = bMinWasOpen;   // 20260925 ZJH A7：记下来，写回时靠它判断预填值算不算用户的意图
    m_bMaxWasOpen = bMaxWasOpen;   // 20261031 ZJH 记下上限原来不限，写回时据此判断
    const bool bHasMin = !setup.keys.strMinKey.isEmpty();            // 20261031 ZJH 有没有下限参数键
    const bool bHasMax = !setup.keys.strMaxKey.isEmpty();            // 20261031 ZJH 有没有上限参数键
    m_pMin = makeSpin(this, bMinWasOpen ? setup.dValue : setup.dMin, setup.nDecimals, setup.strUnit, bHasMin);  // 20261031 ZJH 下限框：原来不限预填实测值，否则填现限
    m_pMax = makeSpin(this, bMaxWasOpen ? setup.dValue : setup.dMax, setup.nDecimals, setup.strUnit, bHasMax);  // 20261031 ZJH 上限框：同上
    pForm->addRow(tr("下限"), m_pMin);  // 20261031 ZJH 下限一行
    pForm->addRow(tr("上限"), m_pMax);  // 20261031 ZJH 上限一行
    m_pHint = new QLabel(this);   // 20261028 ZJH P3-h：只剩写不进时的原因行（accept 里填；起始空着，不再常驻说明）
    m_pHint->setWordWrap(true);   // 20261028 ZJH 原因可能长：折行
    m_pHint->hide();              // 20261028 ZJH P3-h 评审：起始没有原因——藏起不占一格行距（写不进时 accept 里露）
    QStringList lstNotes;         // 20261031 ZJH 「现在的范围」ⓘ 里的几条说明
    if (!bHasMin) lstNotes << tr("这一项只有上限（单边限），下限栏不可改");  // 20261031 ZJH 没有下限键：说明是单边限
    if (!bHasMax) lstNotes << tr("这一项只有下限（单边限），上限栏不可改");  // 20261031 ZJH 没有上限键：说明是单边限
    // 20260925 ZJH A7：措辞改成说清楚"不动就保持不限"——原先只说"已预填"，而写回时预填值会被当成新限值写进去
    if (bHasMin && bMinWasOpen) lstNotes << tr("下限原来不限：不动它就保持不限，框里预填的实测值只作参照");
    if (bHasMax && bMaxWasOpen) lstNotes << tr("上限原来不限：不动它就保持不限，框里预填的实测值只作参照");  // 20261031 ZJH 上限原来不限：说明不动就保持不限
    lstNotes << tr("写入后下一件起生效，并记入审计；这一项的 SPC 会从零重新积累");  // 20261031 ZJH 写入后几时生效、记审计、SPC 重算
    pRangeTip->setTip(lstNotes.join(tr("；")));   // 20261028 ZJH P3-h：说明写进「现在的范围」后面的 ⓘ（原来 setText 到常驻提示行）
    pForm->addRow(m_pHint);                      // 20261031 ZJH 原因行（起始藏着）
    // 20260925 ZJH A7：依据行。改限最缺的就是"改完会怎样"——最近这些件在新限值下会多几件 NG，
    // 写入之前就看得到，而不是写完等一批 NG 冒出来才知道。跟着两个数字框实时重算
    m_pImpact = new QLabel(this);                // 20261031 ZJH 依据行：最近这些件在新限值下会怎样
    m_pImpact->setWordWrap(true);                // 20261031 ZJH 依据行可能较长，允许折行
    pForm->addRow(m_pImpact);                    // 20261031 ZJH 依据行放在原因行下面
    // 20260925 ZJH 连接放在初值设好之后：构造时 setValue 发的那一次 valueChanged 不能算"用户动过"
    connect(m_pMin, &QDoubleSpinBox::valueChanged, this, [this](double) { m_bMinTouched = true; refreshImpact(); });  // 20261031 ZJH 下限框值变：记为动过并重算依据
    connect(m_pMax, &QDoubleSpinBox::valueChanged, this, [this](double) { m_bMaxTouched = true; refreshImpact(); });  // 20261031 ZJH 上限框值变：记为动过并重算依据
    // 20260925 ZJH P1 复查 R6：**一路敲下来值始终没变过时，valueChanged 一次都不发**。
    // 例：预填的当前实测是 5，用户全选后敲「5」想把下限定在 5——原先这一下被当成"没动过"，写回时保持不限，意图静默丢了。
    // （逐字敲多位数一般会经过别的中间值、会发 valueChanged；探针实测过，漏的就是这种一步落在原值上的输入。）
    // 数字框内部那个输入行只要被用户敲过就算动过：textEdited 只由用户输入触发，构造时的 setValue 不发（同一探针实测）。
    // lineEdit() 是受保护成员，只能按子对象找
    if (auto* pEditMin = m_pMin->findChild<QLineEdit*>()) {  // 20261031 ZJH 找到下限框内部的输入行
        connect(pEditMin, &QLineEdit::textEdited, this, [this](const QString&) { m_bMinTouched = true; refreshImpact(); });  // 20261031 ZJH 用户在里面敲过字就算动过
    }
    if (auto* pEditMax = m_pMax->findChild<QLineEdit*>()) {  // 20261031 ZJH 找到上限框内部的输入行
        connect(pEditMax, &QLineEdit::textEdited, this, [this](const QString&) { m_bMaxTouched = true; refreshImpact(); });  // 20261031 ZJH 用户在里面敲过字就算动过
    }
    refreshImpact();  // 20261031 ZJH 按初值先算一次依据行
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);  // 20261031 ZJH 「写入」「取消」两颗按钮
    pButtons->button(QDialogButtonBox::Ok)->setText(tr("写入"));  // 20261031 ZJH 确定按钮改叫「写入」
    pButtons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));  // 20261031 ZJH 取消按钮
    connect(pButtons, &QDialogButtonBox::accepted, this, &LimitEditDialog::accept);                // 20261031 ZJH 写入：走 accept 先查合法性
    connect(pButtons, &QDialogButtonBox::rejected, this, &LimitEditDialog::reject);                // 20261031 ZJH 取消：关窗不写
    pForm->addRow(pButtons);  // 20261031 ZJH 按钮放在最下面
}

double LimitEditDialog::minValue() const { return effectiveLimit(m_bMinWasOpen, m_bMinTouched, m_pMin->value(), m_setup.dMin); }  // 20261031 ZJH 实际要写回的下限：原来不限且没动过时仍返回哨兵
double LimitEditDialog::maxValue() const { return effectiveLimit(m_bMaxWasOpen, m_bMaxTouched, m_pMax->value(), m_setup.dMax); }  // 20261031 ZJH 实际要写回的上限，规则同下限

// 20261031 ZJH 按两个框的值重算依据行：最近这些件改限后多几件 NG，并按严重程度着色
void LimitEditDialog::refreshImpact() {
    // 20260925 ZJH 试算的限值按**实际要写回的**算：没有参数键的那一边一律当不限（与窗口写回、底栏提示同一口径）
    const double dMinNew = m_setup.keys.strMinKey.isEmpty() ? -1e9 : minValue();  // 20261031 ZJH 没有下限键时按不限算，否则取实际要写回的值
    const double dMaxNew = m_setup.keys.strMaxKey.isEmpty() ? 1e9 : maxValue();   // 20261031 ZJH 没有上限键时按不限算，否则取实际要写回的值
    // 20260928 ZJH ⑤b P3d：逐个检测的项一件 N 个样本，依据行写「次」不写「件」（最后一个参数）
    // 20260928 ZJH ⑤b P7c：逐个检测的项补件数（记录号只在这时给），固定穴位补「N 个穴位合计」
    const bool bPerInstance = m_setup.nShared > 1;  // 20261031 ZJH 共用多于一个就是逐个检测
    // 20261031 ZJH 按最近实测、现限与新限算出依据行的文字与级别
    const LimitImpactLine line = limitImpactLine(m_setup.vecRecent, m_setup.nInvalid, m_setup.strSince,
                                                 m_setup.dMin, m_setup.dMax, dMinNew, dMaxNew,
                                                 bPerInstance ? tr("次") : tr("件"),
                                                 bPerInstance ? m_setup.vecRecentRecords : QVector<quint64>{}, m_setup.nCavities);
    m_pImpact->setText(line.strText);  // 20261031 ZJH 写上依据行
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 主题色：标红标黄用
    // 标黄 = 样本少仅供参考；标红 = 新增 NG 多（多半是误操作，例如把一边改得太紧）
    const QString strColor = line.nLevel == 2 ? t.colorNgText.name() : line.nLevel == 1 ? t.colorWarnText.name() : QString();  // 20261031 ZJH 级别 2 用 NG 色、1 用警告色、0 不着色
    m_pImpact->setStyleSheet(strColor.isEmpty() ? QString() : QStringLiteral("color: %1;").arg(strColor));                     // 20261031 ZJH 有颜色就设字色，没有清掉样式
}

// 20261031 ZJH 「写入」：先查上下限合法，不合法留在窗里写原因
void LimitEditDialog::accept() {
    // 20260915 ZJH 不合法就把原因写在提示行、留在窗里——弹第二个框打断用户，不如就地说清
    // 20260925 ZJH A7：用**实际要写回的值**查合法性。原先直接读框里的数——原本不限、没动过的那一边
    // 框里是预填的实测值，用户把上限改到实测以下时会被误判"下限大于上限"而写不进去
    const QString strWhy = limitEditError(m_setup.keys, minValue(), maxValue());  // 20261031 ZJH 按实际要写回的值查，空 = 合法
    if (!strWhy.isEmpty()) {  // 20261031 ZJH 不合法
        m_pHint->setText(strWhy);  // 20261031 ZJH 把原因写进原因行
        m_pHint->show();   // 20261028 ZJH P3-h 评审：有原因才露这一行
        return;            // 20261031 ZJH 留在窗里改，不关窗
    }
    QDialog::accept();     // 20261031 ZJH 合法：照常关窗交回
}

}
