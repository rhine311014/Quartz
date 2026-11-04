#include "JudgeMath.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include <QSet>          // 20260928 ZJH ⑤b P7c：按记录号去重数件
#include <QStringList>
#include "CheckItem.h"   // 20260925 ZJH A7：inRange——与运行时判定同一个函数
#include "CalcRulesTable.h"   // 20260929 ZJH P5e-4：setRuleLimits（按检查项名改那一条规则的上下限）

#include <cmath>
#include <limits>   // 20260928 ZJH ⑤b P3d：没有值时「±」的基准是 NaN
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260914 ZJH 按小数位四舍五入。用 std::round 而不是 QString::number 再转回：后者绕一圈字符串，
// 而且 'g' 格式在大数上会切成科学计数
double roundTo(double d, int nDecimals) {
    if (nDecimals <= 0) return std::round(d);  // 20261031 ZJH 不要小数位就直接取整
    const double dScale = std::pow(10.0, nDecimals);  // 20261031 ZJH 放大倍数：10 的小数位次方
    return std::round(d * dScale) / dScale;           // 20261031 ZJH 放大后取整再缩回，得到按位四舍五入的值
}
}   // namespace

// 20261031 ZJH 「±公差」换成上下限：百分比按当前值绝对值算幅度，结果按小数位取整
ToleranceRange toleranceRange(double dValue, double dTol, bool bPercent, int nDecimals) {
    // 20260914 ZJH 负公差按绝对值：±(-2) 没有意义，写它的人想表达的就是 ±2。不在这里报错——
    // 这是个纯算术函数，报错该在界面收输入的那一刻做
    const double dAbsTol = std::fabs(dTol);
    // 20260914 ZJH 百分比按**当前值的绝对值**算幅度：当前值是负数时（位置偏移可以为负），
    // ±2% 的幅度仍然是正的，否则 min/max 会翻过来
    const double dDelta = bPercent ? std::fabs(dValue) * dAbsTol / 100.0 : dAbsTol;
    ToleranceRange r;  // 20261031 ZJH 结果
    r.dMin = roundTo(dValue - dDelta, nDecimals);  // 20261031 ZJH 下限 = 当前值减幅度，按小数位取整
    r.dMax = roundTo(dValue + dDelta, nDecimals);  // 20261031 ZJH 上限 = 当前值加幅度，按小数位取整
    return r;          // 20261031 ZJH 返回算好的上下限
}

// 20261031 ZJH 从检查项来源里取字段名（最后一个点号后面那段）
QString fieldOfSource(const QString& strSource) {
    const qsizetype nDot = strSource.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点的位置，-1 = 没有点
    // 20260914 ZJH 取**最后一个**点号之后：节点名本身可能带点（用户起的名字，"工位1.找圆"这种见过）
    return nDot < 0 ? strSource : strSource.mid(nDot + 1);
}

// 20261031 ZJH 在判定档规格里找这一项上下限的键：先精确找字段名加 Min 或 Max，找不到再回落到裸 min 或 max
LimitKeys limitKeysFor(const QVector<abi::ParamSpec>& vecSpecs, const QString& strField) {
    LimitKeys keys;  // 20261031 ZJH 结果，缺省两边都没有
    if (strField.isEmpty()) return keys;  // 20261031 ZJH 没有字段名就无从找
    // 20260914 ZJH 只认 tier==Judge 的规格：Field/Expert 里也有叫 xxxMin 的（比如搜索范围 scaleRowMin），
    // 那些是算法参数不是判定限，改了会把算子搞坏。先精确找 `<字段>Min/Max`
    const QString strMin = strField + QStringLiteral("Min");
    const QString strMax = strField + QStringLiteral("Max");  // 20261031 ZJH 精确的上限键名
    bool bHasBareMin = false, bHasBareMax = false;            // 20261031 ZJH 判定档里有没有裸的 min、max
    for (const abi::ParamSpec& spec : vecSpecs) {             // 20261031 ZJH 逐条看规格
        if (spec.tier != abi::ParamTier::Judge) continue;     // 20261031 ZJH 只认判定档，别的档跳过
        if (spec.strKey == strMin) keys.strMinKey = spec.strKey;  // 20261031 ZJH 精确的下限键
        else if (spec.strKey == strMax) keys.strMaxKey = spec.strKey;  // 20261031 ZJH 精确的上限键
        else if (spec.strKey == QLatin1String("min")) bHasBareMin = true;  // 20261031 ZJH 记下有裸 min
        else if (spec.strKey == QLatin1String("max")) bHasBareMax = true;  // 20261031 ZJH 记下有裸 max
    }
    if (keys.found()) return keys;  // 20261031 ZJH 精确名找到任一边就不再回落
    // 20260914 ZJH 回落到裸的 min/max（卡尺、浓淡）。**只在精确名一个都没找到时**才回落——
    // 一个算子同时有 diameterMin 与 min 时，min 管的必定是别的项，不能拿来改直径
    if (bHasBareMin) keys.strMinKey = QStringLiteral("min");
    if (bHasBareMax) keys.strMaxKey = QStringLiteral("max");  // 20261031 ZJH 回落：上限用裸 max
    return keys;  // 20261031 ZJH 返回找到的键（可能两边都空）
}

// 20261031 ZJH 一项检查项的上下限在哪：计算节点在规则原文那一条，别的算子按判定档的键
LimitKeys limitKeysOf(const QString& strType, const QVector<abi::ParamSpec>& vecSpecs, const QString& strSource, const QString& strItemName) {
    if (strType == QLatin1String("Calc")) {   // 计算节点：上下限在 rules 原文那一条（两个键都是 rules，两边都能改）
        LimitKeys keys;                       // 20261031 ZJH 计算节点的结果
        keys.strMinKey = QStringLiteral("rules");  // 20261031 ZJH 下限键是规则原文
        keys.strMaxKey = QStringLiteral("rules");  // 20261031 ZJH 上限键也是规则原文
        keys.strRuleItem = strItemName;            // 20261031 ZJH 按检查项名找规则里那一条
        return keys;  // 20261031 ZJH 返回计算节点的键
    }
    // 20261104 ZJH P3 评审第 11 条：判定节点（类型 Judge）的检查项来源是「节点.ruleNValue」，上下限在 ruleNMin / ruleNMax——
    // 不合 `<字段>Min/Max` 惯例（会去找 rule1ValueMin），也没有裸 min/max：单独认。只认判定档里真有的那一边
    if (strType == QLatin1String("Judge")) {
        const QString strField = fieldOfSource(strSource);   // 20261104 ZJH 「rule2Value」
        // 20261104 ZJH 形如 rule<数字>Value 才是规则值（别的字段 ok / items 不是判定限）
        if (strField.startsWith(QLatin1String("rule")) && strField.endsWith(QLatin1String("Value")) && strField.size() > 9) {
            const QString strSlot = strField.mid(4, strField.size() - 9);   // 20261104 ZJH 中间的槽号（「2」）
            bool bNum = false;                                             // 20261104 ZJH 槽号是不是数
            strSlot.toInt(&bNum);                                          // 20261104 ZJH 只验是不是数
            if (bNum) {   // 20261104 ZJH 是规则值
                LimitKeys keys;                                                         // 20261104 ZJH 判定节点的结果
                const QString strMin = QStringLiteral("rule") + strSlot + QStringLiteral("Min");   // 20261104 ZJH 这一槽的下限键
                const QString strMax = QStringLiteral("rule") + strSlot + QStringLiteral("Max");   // 20261104 ZJH 这一槽的上限键
                for (const abi::ParamSpec& spec : vecSpecs) {   // 20261104 ZJH 只在判定档里找（同 limitKeysFor 的立场）
                    if (spec.tier != abi::ParamTier::Judge) continue;          // 20261104 ZJH 别的档跳过
                    if (spec.strKey == strMin) keys.strMinKey = spec.strKey;   // 20261104 ZJH 下限键
                    else if (spec.strKey == strMax) keys.strMaxKey = spec.strKey;   // 20261104 ZJH 上限键
                }
                return keys;   // 20261104 ZJH 交回（规格里没有这一槽 = 两边都空，不列）
            }
        }
    }
    return limitKeysFor(vecSpecs, fieldOfSource(strSource));   // 别的算子：判定档的键
}

// 20261031 ZJH 改限落成要写的参数：计算节点只写一次规则原文，别的改哪边写哪边、先下后上
bool limitWrites(const LimitKeys& keys, const QString& strRulesNow, double dMin, double dMax, bool bMinChanged, bool bMaxChanged,
                 QVector<QPair<QString, QVariant>>* pOut, QString* pErr) {
    pOut->clear();         // 20261031 ZJH 先清空输出列表
    if (keys.isRule()) {   // 计算节点：两边一起落进那一条，只写一次 rules
        if (!bMinChanged && !bMaxChanged) return true;   // 没改：不写（不记一条「从 A 到 A」的审计）
        QString strJson;   // 20261031 ZJH 改过那一条之后的新规则原文
        if (!setRuleLimits(strRulesNow, keys.strRuleItem, dMin, dMax, &strJson, pErr)) return false;   // 原文坏了 / 没有这一条
        pOut->append(qMakePair(QStringLiteral("rules"), QVariant(strJson)));  // 20261031 ZJH 只写一次规则原文
        return true;       // 20261031 ZJH 计算节点的写回清单已备好
    }
    // 普通的：改了哪边写哪边，先下后上（第一个写失败就停，由调用方照这个顺序写）
    if (bMinChanged && !keys.strMinKey.isEmpty()) pOut->append(qMakePair(keys.strMinKey, QVariant(dMin)));
    if (bMaxChanged && !keys.strMaxKey.isEmpty()) pOut->append(qMakePair(keys.strMaxKey, QVariant(dMax)));  // 20261031 ZJH 上限改了且有上限键就写上限
    return true;  // 20261031 ZJH 普通算子的写回清单已备好
}

// 20261031 ZJH 直改上下限前的合法性检查：返回空串可写，否则返回给用户看的原因
QString limitEditError(const LimitKeys& keys, double dMin, double dMax) {
    const bool bMin = !keys.strMinKey.isEmpty();   // 这一项有下限参数
    const bool bMax = !keys.strMaxKey.isEmpty();   // 这一项有上限参数
    if (!bMin && !bMax) return QCoreApplication::translate("quartz::ui::JudgeMath", "这一项没有可改的上下限参数");  // 20261031 ZJH 两边都没有键：这一项没有可改的参数
    if (bMin && !std::isfinite(dMin)) return QCoreApplication::translate("quartz::ui::JudgeMath", "下限不是一个数");  // 20261031 ZJH 有下限键但下限不是有限数
    if (bMax && !std::isfinite(dMax)) return QCoreApplication::translate("quartz::ui::JudgeMath", "上限不是一个数");  // 20261031 ZJH 有上限键但上限不是有限数
    // 20260915 ZJH 相等允许（点公差），只拦「下限大于上限」
    if (bMin && bMax && dMin > dMax) {
        // 20261031 ZJH 下限大于上限：写反了，每一件都会判 NG
        return QCoreApplication::translate("quartz::ui::JudgeMath", "下限 %1 大于上限 %2——写反了每一件都会判 NG").arg(QString::number(dMin, 'g', 6), QString::number(dMax, 'g', 6));
    }
    return QString();   // 合法
}

// 20261031 ZJH 写回时用的限值：原本不限又没动过就保持哨兵，否则用框里的值
double effectiveLimit(bool bWasOpen, bool bTouched, double dShown, double dOriginal) {
    // 20260925 ZJH 原本不限、又没动过：保持原值（哨兵），写回那边比较「≠ 原值」时自然判"没改"
    if (bWasOpen && !bTouched) return dOriginal;
    return dShown;  // 20261031 ZJH 原本有限值或用户动过：用框里显示的值
}

// 20261031 ZJH 按一段实测值数在给定上下限下有几件 NG，并给出最小、最大、均值与涉及件数
LimitImpact limitImpact(const QVector<double>& vecValues, double dMin, double dMax, const QVector<quint64>& vecRecords) {
    LimitImpact r;  // 20261031 ZJH 结果
    double dSum = 0.0;                        // 20261031 ZJH 有效样本之和，算均值用
    const bool bRecords = !vecRecords.isEmpty() && vecRecords.size() == vecValues.size();   // 20260928 ZJH ⑤b P7c：记录号齐全才数件
    QSet<quint64> setRecords, setNgRecords;   // 20260928 ZJH ⑤b P7c：同一件的样本同号，按号去重
    for (int i = 0; i < vecValues.size(); ++i) {  // 20261031 ZJH 逐个样本统计
        const double d = vecValues[i];     // 20261031 ZJH 这一个样本的值
        if (!std::isfinite(d)) continue;   // 防御：调用方本不该传 NaN 进来
        if (r.n == 0) { r.dMin = d; r.dMax = d; }  // 20261031 ZJH 第一个有效样本：最小最大都从它起
        r.dMin = std::min(r.dMin, d);              // 20261031 ZJH 更新最小值
        r.dMax = std::max(r.dMax, d);              // 20261031 ZJH 更新最大值
        dSum += d;  // 20261031 ZJH 累加求和
        ++r.n;      // 20261031 ZJH 有效样本数加一
        const bool bNg = !abi::CheckItem::inRange(d, dMin, dMax);  // 20261031 ZJH 用与运行时同一个函数判这一个是否 NG
        if (bNg) ++r.nNg;  // 20261031 ZJH NG 计数
        if (bRecords) {    // 20261031 ZJH 有记录号时按号去重数件
            setRecords.insert(vecRecords[i]);                      // 20261031 ZJH 记下这个样本所属的件
            if (bNg) setNgRecords.insert(vecRecords[i]);           // 20261031 ZJH NG 的样本另记一份件号
        }
    }
    if (r.n > 0) r.dMean = dSum / r.n;  // 20261031 ZJH 有样本才算均值
    r.nRecords = static_cast<int>(setRecords.size());  // 20261031 ZJH 参与统计的件数
    r.nNgRecords = static_cast<int>(setNgRecords.size());  // 20261031 ZJH 涉及 NG 的件数
    return r;  // 20261031 ZJH 返回统计结果
}

// 20261031 ZJH 改限小窗里那一行依据文字与严重程度：比现限值与新限值各判出几件 NG
LimitImpactLine limitImpactLine(const QVector<double>& vecValues, int nInvalid, const QString& strSince,
                                double dMinNow, double dMaxNow, double dMinNew, double dMaxNew, const QString& strWord,
                                const QVector<quint64>& vecRecords, int nCavities) {
    LimitImpactLine line;  // 20261031 ZJH 结果
    const LimitImpact now = limitImpact(vecValues, dMinNow, dMaxNow, vecRecords);  // 20261031 ZJH 按现限值统计
    if (now.n == 0) {      // 20261031 ZJH 一个有效样本都没有
        // 20260925 ZJH 没有数据就明说没有，不给一个"0 件 NG"——那读起来像是"改了也没影响"
        line.strText = QCoreApplication::translate("quartz::ui::JudgeMath", "还没有这一项的实测记录（改限或换型后会从零开始攒），没法预估影响");
        line.nLevel = 1;   // 20261031 ZJH 样本为零按「样本少」标黄
        return line;       // 20261031 ZJH 返回没有数据的说明
    }
    const LimitImpact next = limitImpact(vecValues, dMinNew, dMaxNew);  // 20261031 ZJH 按新限值再数一遍 NG
    const int nDelta = next.nNg - now.nNg;  // 20261031 ZJH 改限后 NG 多了几个（负数是少了）
    // 20260928 ZJH ⑤b P3d：量词由调用方给（逐个检测的样本写「次」），各处数字后面统一跟它
    QString strDelta = nDelta > 0 ? QCoreApplication::translate("quartz::ui::JudgeMath", "多 %1 %2").arg(nDelta).arg(strWord)
                     : nDelta < 0 ? QCoreApplication::translate("quartz::ui::JudgeMath", "少 %1 %2").arg(-nDelta).arg(strWord)
                                  : QCoreApplication::translate("quartz::ui::JudgeMath", "不变");
    // 20260928 ZJH ⑤b P7c（R12）：给了记录号（逐个检测的项）——变的那些样本涉及几件（现限值与新限值判法不同的样本，按记录号去重）
    const bool bRecords = !vecRecords.isEmpty() && vecRecords.size() == vecValues.size();
    if (bRecords && nDelta != 0) {  // 20261031 ZJH 有记录号且 NG 数有变化时，补「涉及几件」
        QSet<quint64> setFlip;      // 20261031 ZJH 判法变了的样本所属的件号
        for (int i = 0; i < vecValues.size(); ++i) {  // 20261031 ZJH 逐个样本比两套限值的判法
            const double d = vecValues[i];            // 20261031 ZJH 这一个样本的值
            if (!std::isfinite(d)) continue;          // 20261031 ZJH 不是有限数的跳过
            // 20261031 ZJH 现限值与新限值判法不同的样本，记下它的件号
            if (abi::CheckItem::inRange(d, dMinNow, dMaxNow) != abi::CheckItem::inRange(d, dMinNew, dMaxNew)) setFlip.insert(vecRecords[i]);
        }
        strDelta += QCoreApplication::translate("quartz::ui::JudgeMath", "，涉及 %1 件").arg(setFlip.size());  // 20261031 ZJH 补上涉及的件数
    }
    // 20260928 ZJH ⑤b P7c：「最近 N」后面括号里的补充——件数（逐个的项）、几个穴位合计、从几点起
    QStringList lstParts;
    if (bRecords) lstParts << QCoreApplication::translate("quartz::ui::JudgeMath", "%1 件").arg(now.nRecords);  // 20261031 ZJH 逐个检测的项补件数
    if (nCavities > 1) lstParts << QCoreApplication::translate("quartz::ui::JudgeMath", "%1 个穴位合计").arg(nCavities);  // 20261031 ZJH 多穴位时补「几个穴位合计」
    if (!strSince.isEmpty()) lstParts << QCoreApplication::translate("quartz::ui::JudgeMath", "自 %1 起").arg(strSince);  // 20261031 ZJH 给了起始时刻时补「自几点起」
    auto num = [](double d) { return QString::number(d, 'g', 6); };  // 20261031 ZJH 数字统一按 6 位有效数字显示
    // 20261031 ZJH 拼主句：样本数、最小最大均值、现限值与新限值各判几件 NG 及增减
    line.strText = QCoreApplication::translate("quartz::ui::JudgeMath", "最近 %1 %9%2：最小 %3 / 最大 %4 / 均值 %5；现限值 NG %6 %9 → 新限值 NG %7 %9（%8）")
                       .arg(now.n)
                       .arg(lstParts.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::JudgeMath", "（%1）").arg(lstParts.join(QCoreApplication::translate("quartz::ui::JudgeMath", "，"))))
                       .arg(num(now.dMin), num(now.dMax), num(now.dMean))
                       .arg(now.nNg).arg(next.nNg).arg(strDelta, strWord);
    // 20260925 ZJH P1 复查 R6：口径说清楚。上面「最近 n 件」是缓冲里最近那一段，而 nInvalid 是**从开始记录算起**的累计
    //（SpcStore 只在改限、换型时清零，缓冲滚动时不减）。原先接在后面写「另有 k 件没量到」，读起来像是同一段时间里的——
    // 缓冲滚过几轮之后 k 可以比 n 还大，看着像数据错了
    if (nInvalid > 0) line.strText += QCoreApplication::translate("quartz::ui::JudgeMath", "；从开始记录算起另有 %1 %2没量到").arg(nInvalid).arg(strWord);
    if (now.n < 30) {  // 20261031 ZJH 样本不到 30 个
        line.strText += QCoreApplication::translate("quartz::ui::JudgeMath", "（样本太少，仅供参考）");  // 20261031 ZJH 补一句仅供参考
        line.nLevel = 1;  // 20261031 ZJH 样本少标黄
    }
    if (nDelta > 0 && nDelta >= std::max(1, now.n / 10)) line.nLevel = 2;                     // 20261031 ZJH 新增 NG 达到样本数一成（至少 1 个）就标红
    return line;          // 20261031 ZJH 返回依据文字与严重程度
}

// 20261031 ZJH 判定页一行的显示：不是逐个的照单项显示，逐个检测的合成一行写本件范围
JudgeRowView judgeRowView(const QVector<abi::CheckItem>& vecItems, const CheckItemGroup& g) {
    JudgeRowView v;                       // 20261031 ZJH 结果
    if (g.vecIndex.isEmpty()) return v;   // 空组（不该有）：给一行空的
    const abi::CheckItem& first = vecItems[g.vecIndex.first()];   // 组里第一项：名字、单位、限值（各个共用）
    const QString strUnit = first.strUnit.isEmpty() ? QString() : QStringLiteral(" ") + trTool(first.strUnit);   // 20260930 ZJH P6g：上屏译
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 没有值时公差基准用 NaN
    if (!g.bPerInstance) {   // 不是逐个的：与原来判定页逐字一样
        v.strName = trTool(first.strName);   // 20260930 ZJH P6g：上屏名（取键用 CheckItem 原文）
        v.bMissing = std::isnan(first.dValue);                     // 20261031 ZJH 值是 NaN 就是缺值
        v.strValue = v.bMissing ? QStringLiteral("—") : QString::number(first.dValue, 'g', 6) + strUnit;  // 20261031 ZJH 缺值显示「—」，否则写数值加单位
        v.bOk = first.bOk && !v.bMissing;   // 缺值一律 NG
        // 20260929 ZJH P5d（裁定 P5-o）：提示项（合格且标了提示）——结论合格、判定写「提示」；算不出的（NaN）也是：它不改结论
        if (first.bOk && first.bWarn) {
            v.bOk = true;                   // 20261031 ZJH 提示项结论仍算合格
            v.bWarn = true;                 // 20261031 ZJH 判定列写「提示」
        }
        v.dTolBase = v.bMissing ? dNaN : first.dValue;  // 20261031 ZJH 公差基准：有值用当前值，缺值给 NaN
        return v;  // 20261031 ZJH 单项的显示已备好
    }
    // 逐个的：本件范围、全部合格才 OK、「±」按中位数
    const ItemSpread s = itemSpread(vecItems, first);
    // 20261031 ZJH 名字后面带个数，例如「宽度（6 个）」
    v.strName = QCoreApplication::translate("quartz::ui::JudgeMath", "%1（%2 个）").arg(trTool(first.strName)).arg(s.n);
    v.bMissing = s.nValid == 0;  // 20261031 ZJH 一个有效值都没有就是缺值
    if (v.bMissing) {            // 20261031 ZJH 全组都没量到
        v.strValue = QCoreApplication::translate("quartz::ui::JudgeMath", "%1 个：都没量到").arg(s.n);  // 20261031 ZJH 写「N 个：都没量到」
    } else if (s.dLo == s.dHi) {  // 20261031 ZJH 本件所有值都一样
        // 20261031 ZJH 只写一个值
        v.strValue = QCoreApplication::translate("quartz::ui::JudgeMath", "%1 个：%2%3").arg(s.n).arg(QString::number(s.dLo, 'g', 6), strUnit);
    } else {  // 20261031 ZJH 本件值有高有低
        // 20261031 ZJH 写本件范围「低 ~ 高」
        v.strValue = QCoreApplication::translate("quartz::ui::JudgeMath", "%1 个：%2 ~ %3%4").arg(s.n).arg(QString::number(s.dLo, 'g', 6), QString::number(s.dHi, 'g', 6), strUnit);
    }
    v.bOk = g.nOk == g.vecIndex.size();  // 20261031 ZJH 全组每一个都合格才算 OK
    v.bWarn = v.bOk && g.nWarn > 0;   // 20260929 ZJH P5d：全组合格且有提示（提示也算合格，见 groupCheckItems）
    v.dTolBase = v.bMissing ? dNaN : s.dMedian;  // 20261031 ZJH 公差基准取本件中位数，缺值给 NaN
    v.strTolNote = QCoreApplication::translate("quartz::ui::JudgeMath", "本件 %1 个的中位数").arg(s.n);  // 20261031 ZJH 对话框里写明基准是本件中位数
    return v;  // 20261031 ZJH 逐个检测的一行已备好
}

}
