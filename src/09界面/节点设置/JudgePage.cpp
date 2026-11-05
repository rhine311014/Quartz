#include "JudgePage.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）

#include "CheckItemRows.h"   // 20260914 ZJH formatRange：上下限的显示与运行画面检查项表同一套写法
#include "JudgeMath.h"
#include "Theme.h"

#include <algorithm>   // 20260930 ZJH P6 验收：std::clamp（名字列定宽）
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <cmath>   // std::isnan

namespace quartz::ui {

namespace {
constexpr int kColName = 0, kColValue = 1, kColMin = 2, kColMax = 3, kColVerdict = 4, kColTol = 5, kColSet = 6, kColSetBtn = 7;  // 20261031 ZJH 表格各列的列号
}

// 20261031 ZJH 构造：上面一张判定表，下面一行提示
JudgePage::JudgePage(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);  // 20261031 ZJH 竖排：表格在上，提示在下
    pLayout->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 贴边，不留外边距

    m_pTable = new QTableWidget(0, 8, this);  // 20261031 ZJH 八列：检查项到「按图集」按钮
    // 20261031 ZJH 列头文字，最后一列放「按图集」按钮不写字
    m_pTable->setHorizontalHeaderLabels({tr("检查项"), tr("当前值"), tr("下限"),
                                         tr("上限"), tr("判定"), tr("公差"),
                                         tr("图集"), QString()});   // 20260915 ZJH M3-T3：图集统计 + 「按图集」
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 上下限不在表格里直接编：走「±」，或去设定页
    m_pTable->setSelectionMode(QAbstractItemView::NoSelection);      // 同 CheckItemTable：选中高亮会盖掉行底色
    m_pTable->setFocusPolicy(Qt::NoFocus);                        // 20261031 ZJH 表格不抢焦点
    m_pTable->verticalHeader()->setVisible(false);                // 20261031 ZJH 隐藏行号
    m_pTable->verticalHeader()->setDefaultSectionSize(28);        // 20261031 ZJH 行高固定 28
    QHeaderView* pHeader = m_pTable->horizontalHeader();          // 20261031 ZJH 取列头，下面统一设列宽模式
    pHeader->setStretchLastSection(false);                        // 20261031 ZJH 最后一列不拉伸
    // 20260915 ZJH 列宽 Interactive、rebuild 填完量一次（QTableWidget ResizeToContents 逐项 setItem 是 O(n²)，见 HistoryPanel 的教训）
    // 20260930 ZJH P6 验收（英文界面实测）：名字列原来 Stretch——节点设置右栏只有 ~330 px，英文列头与「From Image Set」按钮比中文宽，
    // 名字列被挤到几个像素（表头剩「k」、项名剩「…」）。改成与其它列一样 Interactive，rebuild 里按内容定宽（夹在 110 ~ 260），放不下就出横向滚动条
    for (int c : {kColName, kColValue, kColMin, kColMax, kColVerdict, kColTol, kColSet, kColSetBtn}) pHeader->setSectionResizeMode(c, QHeaderView::Interactive);
    pLayout->addWidget(m_pTable, 1);  // 20261031 ZJH 表格占满剩余高度

    m_pHint = new QLabel(tr("按「±」按当前值定公差；上下限也可在「设定」页手填"), this);  // 20261031 ZJH 提示行，缺省说怎么定公差
    m_pHint->setWordWrap(true);       // 20261031 ZJH 长句自动折行
    m_pHint->setTextFormat(Qt::PlainText);                        // 20261031 ZJH 纯文本显示，不解析富文本
    pLayout->addWidget(m_pHint);      // 20261031 ZJH 提示行放在表格下面

    // 20260914 ZJH 行底色手算（与 CheckItemTable 同款），切主题要重上色
    connect(&Theme::instance(), &Theme::changed, this, [this] { rebuild(); });
}

// 20261031 ZJH 换节点时喂规格，判定限键名从这里解析
void JudgePage::setSpecs(const QVector<abi::ParamSpec>& vecSpecs) {
    m_vecSpecs = vecSpecs;  // 20261031 ZJH 记下规格
    rebuild();              // 20261031 ZJH 重建整张表
}

// 20261031 ZJH 喂这一轮本节点的检查项
void JudgePage::setItems(const QVector<abi::CheckItem>& vecItems) {
    m_vecItems = vecItems;  // 20261031 ZJH 记下检查项快照
    rebuild();              // 20261031 ZJH 重建整张表
}

// 20261031 ZJH 喂图集批跑的统计
void JudgePage::setImageSetStats(const QVector<ItemStats>& vecStats) {
    m_vecStats = vecStats;  // 20261031 ZJH 记下统计
    rebuild();              // 20261031 ZJH 重建整张表（图集列与按钮跟着变）
}

// 20261031 ZJH 在图集统计里找这一项：来源与名称都要对上，节点名有一边空就不比
const ItemStats* JudgePage::statsFor(const abi::CheckItem& ci) const {
    for (const ItemStats& s : m_vecStats) {  // 20261031 ZJH 逐条比对图集统计
        // 20260928 ZJH ⑤b P3d：再比名称——图集统计的键加了名称（读码的「码文比对」「码文正则」来源同为 .text）
        if (s.strSource == ci.strSource && s.strName == ci.strName && (s.strNode.isEmpty() || ci.strNode.isEmpty() || s.strNode == ci.strNode)) return &s;
    }
    return nullptr;  // 20261031 ZJH 没有这一项的统计
}

// 20261031 ZJH 重建判定表：按组一行，填文字、上底色、挂两颗按钮
void JudgePage::rebuild() {
    const ThemeTokens& t = Theme::instance().tokens();          // 20261031 ZJH 取当前主题的颜色令牌
    const int nAlpha = (t.kind == ThemeKind::Dark) ? 90 : 60;   // 同 CheckItemTable 的淡化口径
    QColor colorNgBg = t.colorNg;      colorNgBg.setAlpha(nAlpha);        // 20261031 ZJH NG 行底色，按主题淡化
    QColor colorMissBg = t.colorMissing; colorMissBg.setAlpha(nAlpha);    // 20261031 ZJH 缺值行底色，按主题淡化
    QColor colorWarnBg = t.colorWarnFill; colorWarnBg.setAlpha(nAlpha);   // 20260929 ZJH P5d：提示行琥珀底

    m_pTable->setUpdatesEnabled(false);  // 20261031 ZJH 填表期间先停刷新，填完一次画
    // 20260928 ZJH ⑤b P3d（R12）：一行一组——逐个检测的同一项 N 条合成一行，当前值写本件范围、任一个 NG 行就红、「±」按中位数
    m_vecGroups = groupCheckItems(m_vecItems, QString());
    m_pTable->setRowCount(static_cast<int>(m_vecGroups.size()));                  // 20261031 ZJH 行数等于组数
    for (int i = 0; i < m_vecGroups.size(); ++i) {  // 20261031 ZJH 逐组填一行
        const abi::CheckItem& ci = m_vecItems[m_vecGroups[i].vecIndex.first()];   // 组里第一项：限值、单位、来源各个共用
        const JudgeRowView view = judgeRowView(m_vecItems, m_vecGroups[i]);       // 20261031 ZJH 这一组的显示文字与判定
        const bool bMissing = view.bMissing;             // 20261031 ZJH 这一组一个值都没有
        const LimitKeys keys = limitKeysOf(m_strType, m_vecSpecs, ci.strSource, ci.strName);   // 20260929 ZJH P5e-4：计算节点的在规则原文里
        QBrush brushBg;  // 20261031 ZJH 行底色，缺省不上色
        if (view.bWarn) brushBg = QBrush(colorWarnBg);   // 20260929 ZJH P5d：提示压过缺值底色（算不出的提示也是提示）
        else if (bMissing) brushBg = QBrush(colorMissBg);  // 20261031 ZJH 缺值行用缺值底色
        else if (!view.bOk) brushBg = QBrush(colorNgBg);   // 20261031 ZJH 不合格行用 NG 底色

        // 20261031 ZJH 填一格：文字、底色、前景色一起设
        auto setCell = [this, &t, &brushBg](int nRow, int nCol, const QString& strText) {
            auto* pCell = new QTableWidgetItem(strText);   // 20261031 ZJH 新建单元格
            pCell->setBackground(brushBg);                 // 20261031 ZJH 上行底色
            pCell->setForeground(QBrush(t.colorText));     // 20261031 ZJH 前景用主题正文色
            m_pTable->setItem(nRow, nCol, pCell);          // 20261031 ZJH 放进表格
        };
        setCell(i, kColName, view.strName);    // 20260928 ZJH ⑤b P3d：逐个的写「宽度（6 个）」
        setCell(i, kColValue, view.strValue);  // 20260928 ZJH ⑤b P3d：逐个的写本件范围「6 个：11.9 ~ 12.8 mm」；不是逐个的与原来一样
        // 20260914 ZJH 单边限：没有那一边的键就显示「—」而不是 ±1e9 那个哨兵数
        setCell(i, kColMin, abi::CheckItem::unlimited(ci.dMin) ? QStringLiteral("—") : QString::number(ci.dMin, 'g', 6));
        setCell(i, kColMax, abi::CheckItem::unlimited(ci.dMax) ? QStringLiteral("—") : QString::number(ci.dMax, 'g', 6));  // 20261031 ZJH 上限同理，不限显示「—」
        setCell(i, kColVerdict, view.bWarn ? tr("提示") : (view.bOk ? QStringLiteral("OK") : QStringLiteral("NG")));   // 20260929 ZJH P5d
        m_pTable->item(i, kColVerdict)->setTextAlignment(Qt::AlignCenter);  // 20261031 ZJH 判定列居中

        // 20260914 ZJH 「±」按钮：这一项找得到判定限的键才给；找不到（比如「个数」这种只有 countMin/Max
        // 而 source 叫 count 的会找到，真找不到的是算子没声明 Judge 档）就不给按钮、只显示只读
        auto* pBtn = new QPushButton(QStringLiteral("±"), m_pTable);
        pBtn->setEnabled(keys.found() && !std::isnan(view.dTolBase) && m_fnSetParam != nullptr);   // 20260928 ZJH ⑤b P3d：没有基准值不给
        // 20261031 ZJH 悬停说明：能改说怎么改，不能改说原因
        pBtn->setToolTip(keys.found() ? tr("按当前值 ± 公差生成上下限")
                                      : tr("这一项没有可改的判定限参数"));
        connect(pBtn, &QPushButton::clicked, this, [this, i] { onTolerance(i); });                 // 20261031 ZJH 点「±」弹公差对话框，带上行号
        m_pTable->setCellWidget(i, kColTol, pBtn);  // 20261031 ZJH 放进公差列

        // 20260915 ZJH M3-T3：图集列——有这一项的统计就显示 "n=20 396~404"，并给「按图集」按钮
        const ItemStats* pStats = statsFor(ci);
        // 20260928 ZJH ⑤b P3d：逐个检测的项一张图 N 个样本——写「20 张 120 次」，不把测量次数当张数
        const QString strSetCount = !pStats ? QString()
                                  : pStats->bPerInstance ? tr("%1 张 %2 次").arg(pStats->nImages).arg(pStats->n)
                                                         : QStringLiteral("n=%1").arg(pStats->n);
        setCell(i, kColSet, pStats ? QStringLiteral("%1 %2~%3").arg(strSetCount, QString::number(pStats->dMin, 'g', 6), QString::number(pStats->dMax, 'g', 6))  // 20261031 ZJH 图集列：样本数加最小到最大，没有统计显示「—」
                                   : QStringLiteral("—"));
        if (pStats) m_pTable->item(i, kColSet)->setToolTip(tr("均值 %1，σ %2").arg(QString::number(pStats->dMean, 'g', 6), QString::number(pStats->dSigma, 'g', 4)));  // 20261031 ZJH 有统计时悬停看均值与标准差
        auto* pSetBtn = new QPushButton(tr("按图集"), m_pTable);  // 20261031 ZJH 「按图集」按钮
        pSetBtn->setEnabled(pStats != nullptr && keys.found() && m_fnSetParam != nullptr);  // 20261031 ZJH 有统计、找得到键、有写回回调才可用
        // 20261031 ZJH 悬停说明：有统计说怎么算，没有说先去模拟运行（20261103 ZJH S1a：图集在选中图像源时的中间下方，不再是页签）
        pSetBtn->setToolTip(pStats ? tr("按图集里这一项的极值 ± 边距 生成上下限")
                                   : tr("先在调机态选中「图像源」，对中间下方的图集「模拟运行」，才有统计可用"));
        connect(pSetBtn, &QPushButton::clicked, this, [this, i] { onFromImageSet(i); });    // 20261031 ZJH 点了按图集定限，带上行号
        m_pTable->setCellWidget(i, kColSetBtn, pSetBtn);  // 20261031 ZJH 放进最后一列
    }
    m_pTable->resizeColumnsToContents();                  // 20261031 ZJH 各列按内容量一次宽度
    // 20260930 ZJH P6 验收：名字列按内容定宽（至少 110 让表头与短名字看得全，至多 260 免得一个长名字把数值列推出视野），不再 Stretch 被挤没
    m_pTable->setColumnWidth(kColName, std::clamp(m_pTable->columnWidth(kColName), 110, 260));
    m_pTable->setUpdatesEnabled(true);                    // 20261031 ZJH 恢复刷新，整张表画一次
}

// 20261031 ZJH 「按图集」：问边距百分比，按图集极值放宽后写回上下限
void JudgePage::onFromImageSet(int nRow) {
    // 20260928 ZJH ⑤b P3d：第 nRow 行是第 nRow 组，取组里第一项（限值、来源各个共用）
    if (nRow < 0 || nRow >= m_vecGroups.size() || !m_fnSetParam) return;
    const abi::CheckItem ci = m_vecItems[m_vecGroups[nRow].vecIndex.first()];              // 20261031 ZJH 组里第一项，限值与来源各项共用
    const LimitKeys keys = limitKeysOf(m_strType, m_vecSpecs, ci.strSource, ci.strName);   // 20260929 ZJH P5e-4：计算节点的在规则原文里
    const ItemStats* pStats = statsFor(ci);  // 20261031 ZJH 这一项的图集统计
    if (!keys.found() || !pStats) return;    // 20261031 ZJH 没有可改的键或没有统计就不弹
    const ItemStats stats = *pStats;   // 拷一份：对话框 exec 期间 m_vecStats 可能被重喂

    QDialog dlg(this);                 // 20261031 ZJH 模态小窗，以本页为父
    dlg.setWindowTitle(tr("按图集定限：%1").arg(trTool(ci.strName)));   // 20260930 ZJH P6g：上屏名
    auto* pRoot = new QVBoxLayout(&dlg);  // 20261031 ZJH 竖排：说明、边距框、按钮
    // 20260928 ZJH ⑤b P3d：逐个检测的项写「图集 20 张 · 测量 120 次」——张数与样本数分开（R12）
    const QString strCount = stats.bPerInstance ? tr("图集 %1 张 · 测量 %2 次").arg(stats.nImages).arg(stats.n)
                                                : tr("图集 %1 张").arg(stats.n);
    // 20261031 ZJH 一行说明：样本数与最小、最大、均值、标准差
    pRoot->addWidget(new QLabel(tr("%1：最小 %2，最大 %3，均值 %4，σ %5")
                                    .arg(strCount, QString::number(stats.dMin, 'g', 6), QString::number(stats.dMax, 'g', 6),
                                         QString::number(stats.dMean, 'g', 6), QString::number(stats.dSigma, 'g', 4)), &dlg));
    auto* pSpin = new QDoubleSpinBox(&dlg);  // 20261031 ZJH 边距百分比输入框
    pSpin->setRange(0.0, 1000.0);            // 20261031 ZJH 边距范围 0 到 1000 百分比
    pSpin->setDecimals(1);   // 20261031 ZJH 一位小数
    pSpin->setValue(10.0);   // 缺省 10%：极值再放宽一成，图集之外的正常波动也进得来
    pSpin->setPrefix(tr("边距 "));             // 20261031 ZJH 前缀「边距」
    pSpin->setSuffix(tr(" %（按极差）"));         // 20261031 ZJH 后缀说明按极差算
    pRoot->addWidget(pSpin);                 // 20261031 ZJH 放进对话框
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);  // 20261031 ZJH 写入与取消两颗按钮
    pButtons->button(QDialogButtonBox::Ok)->setText(tr("写入"));  // 20261031 ZJH 确定键改叫「写入」
    pButtons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));  // 20261031 ZJH 取消键文字
    connect(pButtons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);                        // 20261031 ZJH 点写入关窗并返回接受
    connect(pButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);                        // 20261031 ZJH 点取消关窗并返回拒绝
    pRoot->addWidget(pButtons);  // 20261031 ZJH 按钮放在最下面
    if (dlg.exec() != QDialog::Accepted) return;  // 20261031 ZJH 用户取消就什么都不写

    int nDecimals = 2;           // 20261031 ZJH 小数位缺省 2 位
    for (const abi::ParamSpec& s : m_vecSpecs) {  // 20261031 ZJH 在规格里找上下限键的小数位
        if (s.strKey == keys.strMinKey || s.strKey == keys.strMaxKey) { nDecimals = s.nDecimals; break; }  // 20261031 ZJH 找到任一边的键就用它的小数位
    }
    if (keys.isRule()) nDecimals = 4;   // 20260929 ZJH P5e-4：规则的上下限没有规格小数位，取 4 位
    const LimitProposal lp = proposeLimits(stats, pSpin->value(), nDecimals);  // 20261031 ZJH 按极值与边距算出建议的上下限
    writeLimits(ci, keys, lp.dMin, lp.dMax);  // 20261031 ZJH 走与「±」同一条写回路
}

// 20261031 ZJH 把一组上下限写回参数：按顺序写，第一个失败就停，成功后提示并发信号
bool JudgePage::writeLimits(const abi::CheckItem& ci, const LimitKeys& keys, double dMin, double dMax) {
    // 20260914 ZJH 两个键各写各的，单边限只写有的那一边。第一个写失败就停，不写第二个——
    // 只写进一半会造出 min>max 或者"上限改了下限没改"这种比不改更糟的状态
    // 20260929 ZJH P5e-4：落成要写的参数改由 limitWrites 给——计算节点的项只写一次 rules（改过那一条的新原文），别的照旧先下后上
    QString strErr;
    QVector<QPair<QString, QVariant>> vecWrites;  // 20261031 ZJH 要写的（键，值）列表
    const QString strRulesNow = (keys.isRule() && m_fnParamValue) ? m_fnParamValue(QStringLiteral("rules")).toString() : QString();  // 20261031 ZJH 计算节点要拿规则原文，其余给空串
    if (!limitWrites(keys, strRulesNow, dMin, dMax, true, true, &vecWrites, &strErr)) {  // 20261031 ZJH 落成要写的参数，规则原文坏了或没有这一条就失败
        m_pHint->setText(tr("上下限没写进去：%1").arg(strErr));  // 20261031 ZJH 说明没写进去的原因
        return false;  // 20261031 ZJH 一个都没写
    }
    for (const QPair<QString, QVariant>& w : vecWrites) {  // 20261031 ZJH 按顺序逐个写
        if (!m_fnSetParam(w.first, w.second, &strErr)) {   // 20261031 ZJH 写不进去就停，不写后面的
            const QString strWhat = keys.isRule() ? tr("上下限") : (w.first == keys.strMinKey ? tr("下限") : tr("上限"));  // 20261031 ZJH 说清是哪一边没写进去
            m_pHint->setText(tr("%1没写进去：%2").arg(strWhat, strErr));  // 20261031 ZJH 提示失败原因
            return false;  // 20261031 ZJH 写到一半失败
        }
    }
    m_pHint->setText(tr("「%1」已写入 %2").arg(trTool(ci.strName), formatRange(   // 20260930 ZJH P6g：上屏名（formatRange 里单位已译）
        keys.strMinKey.isEmpty() ? -1e9 : dMin, keys.strMaxKey.isEmpty() ? 1e9 : dMax, ci.strUnit)));
    emit limitChanged(keys.strMaxKey.isEmpty() ? keys.strMinKey : keys.strMaxKey);  // 20261031 ZJH 通知窗口重跑本地并刷新设定页，带上改过的键
    return true;  // 20261031 ZJH 全部写成功
}

// 20261031 ZJH 「±」：问公差数值与绝对或百分比，按基准值算出上下限写回
void JudgePage::onTolerance(int nRow) {
    // 20260928 ZJH ⑤b P3d：第 nRow 行是第 nRow 组；基准值取 judgeRowView 给的（逐个 = 本件中位数），exec 之前拷好
    if (nRow < 0 || nRow >= m_vecGroups.size() || !m_fnSetParam) return;
    const abi::CheckItem ci = m_vecItems[m_vecGroups[nRow].vecIndex.first()];              // 20261031 ZJH 组里第一项，限值、单位、来源各项共用
    const JudgeRowView view = judgeRowView(m_vecItems, m_vecGroups[nRow]);                 // 20261031 ZJH 这一组的显示，拿基准值与基准说明
    const LimitKeys keys = limitKeysOf(m_strType, m_vecSpecs, ci.strSource, ci.strName);   // 20260929 ZJH P5e-4：计算节点的在规则原文里
    if (!keys.found() || std::isnan(view.dTolBase)) return;  // 20261031 ZJH 没有可改的键或没有基准值就不弹

    // 20260914 ZJH 弹一个小窗：公差数值 + 绝对/百分比。用自建对话框而不是 QInputDialog：
    // 后者给不了那个二选一，而"2 是 2 px 还是 2%"正是最容易填错的地方
    QDialog dlg(this);
    dlg.setWindowTitle(tr("定公差：%1").arg(trTool(ci.strName)));   // 20260930 ZJH P6g
    auto* pRoot = new QVBoxLayout(&dlg);                        // 20261031 ZJH 竖排：说明、公差框、两个单选、按钮
    // 20260928 ZJH ⑤b P3d：逐个检测的项写明基准是本件中位数（「当前值 12.3 mm（本件 6 个的中位数）」）
    const QString strBase = QString::number(view.dTolBase, 'g', 6) + (ci.strUnit.isEmpty() ? QString() : QStringLiteral(" ") + trTool(ci.strUnit));
    // 20261031 ZJH 说明当前值，逐个检测的还写明基准取法
    pRoot->addWidget(new QLabel(view.strTolNote.isEmpty() ? tr("当前值 %1").arg(strBase)
                                                          : tr("当前值 %1（%2）").arg(strBase, view.strTolNote), &dlg));
    auto* pSpin = new QDoubleSpinBox(&dlg);  // 20261031 ZJH 公差输入框
    pSpin->setRange(0.0, 1e9);               // 20261031 ZJH 公差范围只限非负
    pSpin->setDecimals(3);                   // 20261031 ZJH 三位小数
    pSpin->setValue(2.0);                    // 20261031 ZJH 缺省 ±2
    pSpin->setPrefix(QStringLiteral("± "));  // 20261031 ZJH 前缀显示「±」
    pRoot->addWidget(pSpin);                 // 20261031 ZJH 放进对话框
    auto* pAbs = new QRadioButton(tr("绝对值（%1）").arg(ci.strUnit.isEmpty() ? tr("同当前值单位") : trTool(ci.strUnit)), &dlg);  // 20261031 ZJH 「绝对值」单选，括号里写单位
    auto* pPct = new QRadioButton(tr("百分比（%）"), &dlg);  // 20261031 ZJH 「百分比」单选
    pPct->setChecked(true);   // 缺省百分比：现场定公差多按比例，且与当前值量级无关不容易填错量级
    pRoot->addWidget(pAbs);   // 20261031 ZJH 绝对值单选放进对话框
    pRoot->addWidget(pPct);   // 20261031 ZJH 百分比单选放进对话框
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);  // 20261031 ZJH 写入与取消两颗按钮
    pButtons->button(QDialogButtonBox::Ok)->setText(tr("写入"));  // 20261031 ZJH 确定键改叫「写入」
    pButtons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));  // 20261031 ZJH 取消键文字
    connect(pButtons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);                        // 20261031 ZJH 点写入关窗并返回接受
    connect(pButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);                        // 20261031 ZJH 点取消关窗并返回拒绝
    pRoot->addWidget(pButtons);  // 20261031 ZJH 按钮放在最下面
    if (dlg.exec() != QDialog::Accepted) return;  // 20261031 ZJH 用户取消就什么都不写

    // 20260914 ZJH 小数位取自参数规格（两个键里任一个），没有就 2——写回的数要与参数表显示的一致
    int nDecimals = 2;
    for (const abi::ParamSpec& s : m_vecSpecs) {  // 20261031 ZJH 在规格里找上下限键的小数位
        if (s.strKey == keys.strMinKey || s.strKey == keys.strMaxKey) { nDecimals = s.nDecimals; break; }   // 20261031 ZJH 找到任一边的键就用它的小数位
    }
    if (keys.isRule()) nDecimals = 4;   // 20260929 ZJH P5e-4：规则的上下限没有规格小数位，取 4 位
    const ToleranceRange r = toleranceRange(view.dTolBase, pSpin->value(), pPct->isChecked(), nDecimals);   // 20260928 ZJH ⑤b P3d：按基准值（逐个 = 中位数）
    writeLimits(ci, keys, r.dMin, r.dMax);   // 20260915 ZJH 与「按图集」共用同一条写回路
}

}
