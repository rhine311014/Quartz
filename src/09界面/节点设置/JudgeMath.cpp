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
    if (nDecimals <= 0) return std::round(d);
    const double dScale = std::pow(10.0, nDecimals);
    return std::round(d * dScale) / dScale;
}
}   // namespace

ToleranceRange toleranceRange(double dValue, double dTol, bool bPercent, int nDecimals) {
    // 20260914 ZJH 负公差按绝对值：±(-2) 没有意义，写它的人想表达的就是 ±2。不在这里报错——
    // 这是个纯算术函数，报错该在界面收输入的那一刻做
    const double dAbsTol = std::fabs(dTol);
    // 20260914 ZJH 百分比按**当前值的绝对值**算幅度：当前值是负数时（位置偏移可以为负），
    // ±2% 的幅度仍然是正的，否则 min/max 会翻过来
    const double dDelta = bPercent ? std::fabs(dValue) * dAbsTol / 100.0 : dAbsTol;
    ToleranceRange r;
    r.dMin = roundTo(dValue - dDelta, nDecimals);
    r.dMax = roundTo(dValue + dDelta, nDecimals);
    return r;
}

QString fieldOfSource(const QString& strSource) {
    const qsizetype nDot = strSource.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点的位置，-1 = 没有点
    // 20260914 ZJH 取**最后一个**点号之后：节点名本身可能带点（用户起的名字，"工位1.找圆"这种见过）
    return nDot < 0 ? strSource : strSource.mid(nDot + 1);
}

LimitKeys limitKeysFor(const QVector<abi::ParamSpec>& vecSpecs, const QString& strField) {
    LimitKeys keys;
    if (strField.isEmpty()) return keys;
    // 20260914 ZJH 只认 tier==Judge 的规格：Field/Expert 里也有叫 xxxMin 的（比如搜索范围 scaleRowMin），
    // 那些是算法参数不是判定限，改了会把算子搞坏。先精确找 `<字段>Min/Max`
    const QString strMin = strField + QStringLiteral("Min");
    const QString strMax = strField + QStringLiteral("Max");
    bool bHasBareMin = false, bHasBareMax = false;
    for (const abi::ParamSpec& spec : vecSpecs) {
        if (spec.tier != abi::ParamTier::Judge) continue;
        if (spec.strKey == strMin) keys.strMinKey = spec.strKey;
        else if (spec.strKey == strMax) keys.strMaxKey = spec.strKey;
        else if (spec.strKey == QLatin1String("min")) bHasBareMin = true;
        else if (spec.strKey == QLatin1String("max")) bHasBareMax = true;
    }
    if (keys.found()) return keys;
    // 20260914 ZJH 回落到裸的 min/max（卡尺、浓淡）。**只在精确名一个都没找到时**才回落——
    // 一个算子同时有 diameterMin 与 min 时，min 管的必定是别的项，不能拿来改直径
    if (bHasBareMin) keys.strMinKey = QStringLiteral("min");
    if (bHasBareMax) keys.strMaxKey = QStringLiteral("max");
    return keys;
}

LimitKeys limitKeysOf(const QString& strType, const QVector<abi::ParamSpec>& vecSpecs, const QString& strSource, const QString& strItemName) {
    if (strType == QLatin1String("Calc")) {   // 计算节点：上下限在 rules 原文那一条（两个键都是 rules，两边都能改）
        LimitKeys keys;
        keys.strMinKey = QStringLiteral("rules");
        keys.strMaxKey = QStringLiteral("rules");
        keys.strRuleItem = strItemName;
        return keys;
    }
    return limitKeysFor(vecSpecs, fieldOfSource(strSource));   // 别的算子：判定档的键
}

bool limitWrites(const LimitKeys& keys, const QString& strRulesNow, double dMin, double dMax, bool bMinChanged, bool bMaxChanged,
                 QVector<QPair<QString, QVariant>>* pOut, QString* pErr) {
    pOut->clear();
    if (keys.isRule()) {   // 计算节点：两边一起落进那一条，只写一次 rules
        if (!bMinChanged && !bMaxChanged) return true;   // 没改：不写（不记一条「从 A 到 A」的审计）
        QString strJson;
        if (!setRuleLimits(strRulesNow, keys.strRuleItem, dMin, dMax, &strJson, pErr)) return false;   // 原文坏了 / 没有这一条
        pOut->append(qMakePair(QStringLiteral("rules"), QVariant(strJson)));
        return true;
    }
    // 普通的：改了哪边写哪边，先下后上（第一个写失败就停，由调用方照这个顺序写）
    if (bMinChanged && !keys.strMinKey.isEmpty()) pOut->append(qMakePair(keys.strMinKey, QVariant(dMin)));
    if (bMaxChanged && !keys.strMaxKey.isEmpty()) pOut->append(qMakePair(keys.strMaxKey, QVariant(dMax)));
    return true;
}

QString limitEditError(const LimitKeys& keys, double dMin, double dMax) {
    const bool bMin = !keys.strMinKey.isEmpty();   // 这一项有下限参数
    const bool bMax = !keys.strMaxKey.isEmpty();   // 这一项有上限参数
    if (!bMin && !bMax) return QCoreApplication::translate("quartz::ui::JudgeMath", "这一项没有可改的上下限参数");
    if (bMin && !std::isfinite(dMin)) return QCoreApplication::translate("quartz::ui::JudgeMath", "下限不是一个数");
    if (bMax && !std::isfinite(dMax)) return QCoreApplication::translate("quartz::ui::JudgeMath", "上限不是一个数");
    // 20260915 ZJH 相等允许（点公差），只拦「下限大于上限」
    if (bMin && bMax && dMin > dMax) {
        return QCoreApplication::translate("quartz::ui::JudgeMath", "下限 %1 大于上限 %2——写反了每一件都会判 NG").arg(QString::number(dMin, 'g', 6), QString::number(dMax, 'g', 6));
    }
    return QString();   // 合法
}

double effectiveLimit(bool bWasOpen, bool bTouched, double dShown, double dOriginal) {
    // 20260925 ZJH 原本不限、又没动过：保持原值（哨兵），写回那边比较「≠ 原值」时自然判"没改"
    if (bWasOpen && !bTouched) return dOriginal;
    return dShown;
}

LimitImpact limitImpact(const QVector<double>& vecValues, double dMin, double dMax, const QVector<quint64>& vecRecords) {
    LimitImpact r;
    double dSum = 0.0;
    const bool bRecords = !vecRecords.isEmpty() && vecRecords.size() == vecValues.size();   // 20260928 ZJH ⑤b P7c：记录号齐全才数件
    QSet<quint64> setRecords, setNgRecords;   // 20260928 ZJH ⑤b P7c：同一件的样本同号，按号去重
    for (int i = 0; i < vecValues.size(); ++i) {
        const double d = vecValues[i];
        if (!std::isfinite(d)) continue;   // 防御：调用方本不该传 NaN 进来
        if (r.n == 0) { r.dMin = d; r.dMax = d; }
        r.dMin = std::min(r.dMin, d);
        r.dMax = std::max(r.dMax, d);
        dSum += d;
        ++r.n;
        const bool bNg = !abi::CheckItem::inRange(d, dMin, dMax);
        if (bNg) ++r.nNg;
        if (bRecords) {
            setRecords.insert(vecRecords[i]);
            if (bNg) setNgRecords.insert(vecRecords[i]);
        }
    }
    if (r.n > 0) r.dMean = dSum / r.n;
    r.nRecords = static_cast<int>(setRecords.size());
    r.nNgRecords = static_cast<int>(setNgRecords.size());
    return r;
}

LimitImpactLine limitImpactLine(const QVector<double>& vecValues, int nInvalid, const QString& strSince,
                                double dMinNow, double dMaxNow, double dMinNew, double dMaxNew, const QString& strWord,
                                const QVector<quint64>& vecRecords, int nCavities) {
    LimitImpactLine line;
    const LimitImpact now = limitImpact(vecValues, dMinNow, dMaxNow, vecRecords);
    if (now.n == 0) {
        // 20260925 ZJH 没有数据就明说没有，不给一个"0 件 NG"——那读起来像是"改了也没影响"
        line.strText = QCoreApplication::translate("quartz::ui::JudgeMath", "还没有这一项的实测记录（改限或换型后会从零开始攒），没法预估影响");
        line.nLevel = 1;
        return line;
    }
    const LimitImpact next = limitImpact(vecValues, dMinNew, dMaxNew);
    const int nDelta = next.nNg - now.nNg;
    // 20260928 ZJH ⑤b P3d：量词由调用方给（逐个检测的样本写「次」），各处数字后面统一跟它
    QString strDelta = nDelta > 0 ? QCoreApplication::translate("quartz::ui::JudgeMath", "多 %1 %2").arg(nDelta).arg(strWord)
                     : nDelta < 0 ? QCoreApplication::translate("quartz::ui::JudgeMath", "少 %1 %2").arg(-nDelta).arg(strWord)
                                  : QCoreApplication::translate("quartz::ui::JudgeMath", "不变");
    // 20260928 ZJH ⑤b P7c（R12）：给了记录号（逐个检测的项）——变的那些样本涉及几件（现限值与新限值判法不同的样本，按记录号去重）
    const bool bRecords = !vecRecords.isEmpty() && vecRecords.size() == vecValues.size();
    if (bRecords && nDelta != 0) {
        QSet<quint64> setFlip;
        for (int i = 0; i < vecValues.size(); ++i) {
            const double d = vecValues[i];
            if (!std::isfinite(d)) continue;
            if (abi::CheckItem::inRange(d, dMinNow, dMaxNow) != abi::CheckItem::inRange(d, dMinNew, dMaxNew)) setFlip.insert(vecRecords[i]);
        }
        strDelta += QCoreApplication::translate("quartz::ui::JudgeMath", "，涉及 %1 件").arg(setFlip.size());
    }
    // 20260928 ZJH ⑤b P7c：「最近 N」后面括号里的补充——件数（逐个的项）、几个穴位合计、从几点起
    QStringList lstParts;
    if (bRecords) lstParts << QCoreApplication::translate("quartz::ui::JudgeMath", "%1 件").arg(now.nRecords);
    if (nCavities > 1) lstParts << QCoreApplication::translate("quartz::ui::JudgeMath", "%1 个穴位合计").arg(nCavities);
    if (!strSince.isEmpty()) lstParts << QCoreApplication::translate("quartz::ui::JudgeMath", "自 %1 起").arg(strSince);
    auto num = [](double d) { return QString::number(d, 'g', 6); };
    line.strText = QCoreApplication::translate("quartz::ui::JudgeMath", "最近 %1 %9%2：最小 %3 / 最大 %4 / 均值 %5；现限值 NG %6 %9 → 新限值 NG %7 %9（%8）")
                       .arg(now.n)
                       .arg(lstParts.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::JudgeMath", "（%1）").arg(lstParts.join(QCoreApplication::translate("quartz::ui::JudgeMath", "，"))))
                       .arg(num(now.dMin), num(now.dMax), num(now.dMean))
                       .arg(now.nNg).arg(next.nNg).arg(strDelta, strWord);
    // 20260925 ZJH P1 复查 R6：口径说清楚。上面「最近 n 件」是缓冲里最近那一段，而 nInvalid 是**从开始记录算起**的累计
    //（SpcStore 只在改限、换型时清零，缓冲滚动时不减）。原先接在后面写「另有 k 件没量到」，读起来像是同一段时间里的——
    // 缓冲滚过几轮之后 k 可以比 n 还大，看着像数据错了
    if (nInvalid > 0) line.strText += QCoreApplication::translate("quartz::ui::JudgeMath", "；从开始记录算起另有 %1 %2没量到").arg(nInvalid).arg(strWord);
    if (now.n < 30) {
        line.strText += QCoreApplication::translate("quartz::ui::JudgeMath", "（样本太少，仅供参考）");
        line.nLevel = 1;
    }
    if (nDelta > 0 && nDelta >= std::max(1, now.n / 10)) line.nLevel = 2;
    return line;
}

JudgeRowView judgeRowView(const QVector<abi::CheckItem>& vecItems, const CheckItemGroup& g) {
    JudgeRowView v;
    if (g.vecIndex.isEmpty()) return v;   // 空组（不该有）：给一行空的
    const abi::CheckItem& first = vecItems[g.vecIndex.first()];   // 组里第一项：名字、单位、限值（各个共用）
    const QString strUnit = first.strUnit.isEmpty() ? QString() : QStringLiteral(" ") + trTool(first.strUnit);   // 20260930 ZJH P6g：上屏译
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    if (!g.bPerInstance) {   // 不是逐个的：与原来判定页逐字一样
        v.strName = trTool(first.strName);   // 20260930 ZJH P6g：上屏名（取键用 CheckItem 原文）
        v.bMissing = std::isnan(first.dValue);
        v.strValue = v.bMissing ? QStringLiteral("—") : QString::number(first.dValue, 'g', 6) + strUnit;
        v.bOk = first.bOk && !v.bMissing;   // 缺值一律 NG
        // 20260929 ZJH P5d（裁定 P5-o）：提示项（合格且标了提示）——结论合格、判定写「提示」；算不出的（NaN）也是：它不改结论
        if (first.bOk && first.bWarn) {
            v.bOk = true;
            v.bWarn = true;
        }
        v.dTolBase = v.bMissing ? dNaN : first.dValue;
        return v;
    }
    // 逐个的：本件范围、全部合格才 OK、「±」按中位数
    const ItemSpread s = itemSpread(vecItems, first);
    v.strName = QCoreApplication::translate("quartz::ui::JudgeMath", "%1（%2 个）").arg(trTool(first.strName)).arg(s.n);
    v.bMissing = s.nValid == 0;
    if (v.bMissing) {
        v.strValue = QCoreApplication::translate("quartz::ui::JudgeMath", "%1 个：都没量到").arg(s.n);
    } else if (s.dLo == s.dHi) {
        v.strValue = QCoreApplication::translate("quartz::ui::JudgeMath", "%1 个：%2%3").arg(s.n).arg(QString::number(s.dLo, 'g', 6), strUnit);
    } else {
        v.strValue = QCoreApplication::translate("quartz::ui::JudgeMath", "%1 个：%2 ~ %3%4").arg(s.n).arg(QString::number(s.dLo, 'g', 6), QString::number(s.dHi, 'g', 6), strUnit);
    }
    v.bOk = g.nOk == g.vecIndex.size();
    v.bWarn = v.bOk && g.nWarn > 0;   // 20260929 ZJH P5d：全组合格且有提示（提示也算合格，见 groupCheckItems）
    v.dTolBase = v.bMissing ? dNaN : s.dMedian;
    v.strTolNote = QCoreApplication::translate("quartz::ui::JudgeMath", "本件 %1 个的中位数").arg(s.n);
    return v;
}

}
