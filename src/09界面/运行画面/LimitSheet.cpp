#include "LimitSheet.h"
#include "CalcRulesTable.h"   // 20261104 ZJH P3 评审第 11 条：计算节点的限值在 rules 原文里（rowsFromJson / ruleItemName）
#include "ToolCatalog.h"   // 20261027 ZJH A1-a1c：认 AI 类节点
#include <QHash>           // 20261104 ZJH P3 评审第 6 条：建表时同一条序列只取一次

#include <QSet>

#include <algorithm>    // 20261104 ZJH P3d：std::sort / min / max
#include <cmath>
#include <functional>   // 20261104 ZJH P3d：std::greater
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260925 ZJH 数字按小数位写，去掉无意义的尾零（「12.50」写成「12.5」，整数不带小数点）
QString numberText(double d, int nDecimals) {
    QString s = QString::number(d, 'f', qBound(0, nDecimals, 10));  // 20261031 ZJH 先按小数位写（位数夹在 0 到 10）
    if (s.contains(QLatin1Char('.'))) {  // 20261031 ZJH 带小数点才去尾零
        while (s.endsWith(QLatin1Char('0'))) s.chop(1);             // 20261031 ZJH 一个个去掉末尾的 0
        if (s.endsWith(QLatin1Char('.'))) s.chop(1);                // 20261031 ZJH 全去光了连小数点也去掉
    }
    return s;  // 20261031 ZJH 交回写好的数
}

// 20260925 ZJH 一项的节点名：打包时填的 strNode 优先；没填（老算子 / 回放）就从「节点.字段」里取点号前那段（与改限小窗同一口径）
QString nodeOf(const QString& strNode, const QString& strSource) {
    return strNode.isEmpty() ? strSource.section(QLatin1Char('.'), 0, -2) : strNode;  // 20261031 ZJH 有节点名用它，否则取最后一个点号前那段
}

// 20260925 ZJH 从检查项起一行：找判定档的键、读方案里的现值。找不到键返回假（不列）
bool makeRow(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNodeIn,
             const QString& strItem, const QString& strSource, const QString& strUnit, LimitSheetRow* pRow) {
    const QString strNode = nodeOf(strNodeIn, strSource);  // 20261031 ZJH 定出这一项属于哪个节点
    const vision::FlowNode* pNode = flow.node(strNode);    // 20261031 ZJH 在流程里找这个节点
    if (!pNode) return false;   // 流程里已经没有这个节点了（记录是改流程之前的）
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 这个节点算子的参数规格
    // 20261104 ZJH P3 评审第 11 条：改走 limitKeysOf（同改限小窗、判定页）——判定节点的 ruleNValue ↔ ruleNMin / ruleNMax、计算节点的 rules 原文都认得
    const LimitKeys keys = limitKeysOf(pNode->strType, vecSpecs, strSource, strItem);
    if (!keys.found()) return false;   // 不是判定参数（只能在流程里改），这张表不列
    LimitSheetRow row;                 // 20261031 ZJH 要交回的行
    row.strNode = strNode;             // 20261031 ZJH 节点名
    row.strItem = strItem;             // 20261031 ZJH 检查项显示名
    row.strSource = strSource;         // 20261031 ZJH 节点.字段
    row.strUnit = strUnit;             // 20261031 ZJH 单位
    row.keys = keys;                   // 20261031 ZJH 限值存在哪两个键
    if (keys.isRule()) {   // 20261104 ZJH 计算节点：现值从 rules 原文里「这一条」取（没写的一边 = 不限），4 位小数（同改限小窗）
        QVector<RuleRow> vecRules;   // 20261104 ZJH 原文解析出的各条
        QString strErr;              // 20261104 ZJH 原文坏了的原因（不列：这张表改不了坏原文）
        if (!rowsFromJson(pNode->params.value(QStringLiteral("rules")).toString(), &vecRules, &strErr)) return false;
        bool bFound = false;   // 20261104 ZJH 找到这一条没有
        // 20261104 ZJH 按检查项名找（没名字的叫「规则k」，与计算节点起的名同一写法）
        for (int i = 0; i < vecRules.size() && !bFound; ++i) {
            if (ruleItemName(vecRules.at(i), i) != keys.strRuleItem) continue;   // 20261104 ZJH 不是这一条
            bFound = true;                                                       // 20261104 ZJH 就是它
            bool bNum = false;                                                   // 20261104 ZJH 写的是不是数
            const double dMinRule = vecRules.at(i).strMin.trimmed().toDouble(&bNum);   // 20261104 ZJH 下限原文
            row.dMin = bNum ? dMinRule : -1e9;                                         // 20261104 ZJH 空 / 不是数 = 不限
            const double dMaxRule = vecRules.at(i).strMax.trimmed().toDouble(&bNum);   // 20261104 ZJH 上限原文
            row.dMax = bNum ? dMaxRule : 1e9;                                          // 20261104 ZJH 空 / 不是数 = 不限
        }
        if (!bFound) return false;   // 20261104 ZJH 原文里已经没有这一条（改了名 / 删了）：不列
        row.nDecimals = 4;           // 20261104 ZJH 规则的上下限没有规格小数位（同改限小窗取 4 位）
        *pRow = row;                 // 20261104 ZJH 交出建好的行
        return true;                 // 20261104 ZJH 这一项能列
    }
    for (const abi::ParamSpec& spec : vecSpecs) {  // 20261031 ZJH 在规格里找这两个键，读现值与小数位
        // 现值：方案里写了用写的，没写按规格缺省（参数可以是稀疏的）；小数位跟规格
        if (spec.strKey == keys.strMinKey) {
            row.dMin = pNode->params.value(spec.strKey, spec.varDefault).toDouble();  // 20261031 ZJH 下限现值
            row.nDecimals = spec.nDecimals;  // 20261031 ZJH 小数位跟下限键的规格
        } else if (spec.strKey == keys.strMaxKey) {  // 20261031 ZJH 是上限键
            row.dMax = pNode->params.value(spec.strKey, spec.varDefault).toDouble();  // 20261031 ZJH 上限现值
            row.nDecimals = spec.nDecimals;  // 20261031 ZJH 小数位跟上限键的规格
        }
    }
    *pRow = row;  // 20261031 ZJH 交出建好的行
    return true;  // 20261031 ZJH 这一项能列
}

// 20261027 ZJH A1-a1c：这个节点是不是「判定在工具里」的 AI 工具（阈值是工具参数，这张表不套上下限）：深度学习三个；
// OCR 只在深度引擎下算（评审重要 2：传统字体的字符数 / 置信度照旧在表里改、按图集定限）
bool isAiNode(const vision::Flow& flow, const QString& strNode) {
    const vision::FlowNode* pNode = flow.node(strNode);  // 20261031 ZJH 在流程里找这个节点
    if (!pNode || ToolCatalog::info(pNode->strType).category != ToolCategory::Ai) return false;  // 20261031 ZJH 找不到或不是 AI 类工具：不算
    if (pNode->strType == QLatin1String("Ocr")) return pNode->params.value(QStringLiteral("engine")).toString() == QLatin1String("deep");  // 20261031 ZJH OCR 只在深度引擎下才算
    return true;  // 20261031 ZJH 深度学习类：算
}

// 20261027 ZJH A1-a1c：AI 节点的那一行说明
LimitSheetRow selfJudgedRow(const QString& strNode) {
    LimitSheetRow row;  // 20261031 ZJH 说明行
    row.strNode = strNode;  // 20261031 ZJH 只写节点名
    row.strItem = QCoreApplication::translate("quartz::ui::LimitSheet", "自带判定（阈值在工具里）");  // 20261031 ZJH 检查项一格写「自带判定」
    row.bSelfJudged = true;  // 20261031 ZJH 标成说明行：不可改、不配实测
    return row;              // 20261031 ZJH 交回说明行
}

// 20260925 ZJH 实测极值是否越出当前限值（不限的一边不算）
bool outside(double dSeenMin, double dSeenMax, double dMin, double dMax) {
    if (!abi::CheckItem::unlimited(dMin) && dSeenMin < dMin) return true;  // 20261031 ZJH 下限有限且实测最小低于它：越限
    if (!abi::CheckItem::unlimited(dMax) && dSeenMax > dMax) return true;  // 20261031 ZJH 上限有限且实测最大高于它：越限
    return false;  // 20261031 ZJH 两边都没越
}

}   // namespace

// 20261031 ZJH 建判定上下限总表：先最近记录、再图集补漏，最后给每行配实测
QVector<LimitSheetRow> buildLimitSheet(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                       const QVector<abi::CheckItem>& vecLatest, const QVector<ItemStats>& vecImageSet,
                                       const LineValuesFn& fnLineValues, const LatestMeta& meta) {
    QVector<LimitSheetRow> vecRows;  // 20261031 ZJH 要交回的行
    QSet<QString> setSeen;   // 「节点|来源|名称」：同一项只出一行（最近一条记录与图集里都有它）
    // 20260928 ZJH ⑤b P3d：键加名称（R12）——逐个检测的 N 条同名同源照样并成一行；读码的「码文比对」「码文正则」来源同为 .text，只按来源会并错
    auto keyOf = [](const QString& strNode, const QString& strSource, const QString& strItem) {
        return strNode + QLatin1Char('|') + strSource + QLatin1Char('|') + strItem;  // 20261031 ZJH 拼「节点|来源|名称」
    };
    QSet<QString> setAiNodes;   // 20261027 ZJH A1-a1c：已出过说明行的 AI 节点
    // 20261027 ZJH A1-a1c：AI 节点的项一律不列，节点第一次出现的地方放一行说明（不管有没有判定档的键：「类别」这种找不到键的项也算）
    auto fnAi = [&](const QString& strNodeIn, const QString& strSource) {
        const QString strNode = nodeOf(strNodeIn, strSource);  // 20261031 ZJH 定出这一项的节点名
        if (!isAiNode(flow, strNode)) return false;            // 20261031 ZJH 不是 AI 节点：交给后面照常建行
        if (!setAiNodes.contains(strNode)) {                   // 20261031 ZJH 这个 AI 节点还没出过说明行
            setAiNodes.insert(strNode);                        // 20261031 ZJH 记下已出过
            vecRows.push_back(selfJudgedRow(strNode));         // 20261031 ZJH 在它第一次出现的位置放一行说明
        }
        return true;  // 20261031 ZJH 是 AI 节点：调用方跳过这一项
    };
    // 20260925 ZJH ① 最近一条记录里的检查项（顺序就是它们在记录里的顺序，大致是流程顺序）
    for (const abi::CheckItem& ci : vecLatest) {
        if (fnAi(ci.strNode, ci.strSource)) continue;   // 20261027 ZJH A1-a1c
        LimitSheetRow row;  // 20261031 ZJH 这一项的行
        if (!makeRow(flow, registry, ci.strNode, ci.strName, ci.strSource, ci.strUnit, &row)) continue;  // 20261031 ZJH 找不到判定档键的项不列
        if (setSeen.contains(keyOf(row.strNode, row.strSource, row.strItem))) continue;                  // 20261031 ZJH 已经有这一项：不重复
        setSeen.insert(keyOf(row.strNode, row.strSource, row.strItem));  // 20261031 ZJH 记下已列
        row.bPerInstance = ci.nInstance >= 0;   // 20260928 ZJH ⑤b P3d：逐个检测的项
        vecRows.push_back(row);                 // 20261031 ZJH 列进表
    }
    // 20260925 ZJH ② 图集里出现过、最近一条记录里没有的项（比如产线还没跑、只对图集模拟运行过）
    for (const ItemStats& st : vecImageSet) {
        if (fnAi(st.strNode, st.strSource)) continue;   // 20261027 ZJH A1-a1c
        LimitSheetRow row;  // 20261031 ZJH 这一项的行
        if (!makeRow(flow, registry, st.strNode, st.strName, st.strSource, st.strUnit, &row)) continue;  // 20261031 ZJH 找不到判定档键的项不列
        if (setSeen.contains(keyOf(row.strNode, row.strSource, row.strItem))) continue;                  // 20261031 ZJH 最近记录里已经有：不重复
        setSeen.insert(keyOf(row.strNode, row.strSource, row.strItem));  // 20261031 ZJH 记下已列
        vecRows.push_back(row);   // 20260928 ZJH ⑤b P3d：是不是逐个的由下面 ③ 配图集时一并定（图集统计的项至少有一个样本，必配得上）
    }
    // 20261104 ZJH P3 评审第 6 条：同一条产线序列（节点 + 项名）只取一次——几行同节点同名（来源不同）时不重复拷、不重复数
    QHash<QString, LineValues> mapLine;
    // 20260925 ZJH ③ 给每行配实测：图集优先，没有才用产线近期（逐件值留在行里，改限后重算要用）
    for (LimitSheetRow& row : vecRows) {
        if (row.bSelfJudged) {           // 20261027 ZJH A1-a1c 说明行不配实测
            row.latest = LatestVerdict::None;   // 20261104 ZJH P3d：说明行也不判
            continue;
        }
        // 20261104 ZJH P3d：判定列——最近一次这一项过没过（与步骤条「判定」那一步同一份检查项）
        row.latest = latestVerdictOf(row.strNode, row.strSource, row.strItem, vecLatest, &row.dLatest, &row.dTolBase, &row.nTolCount, &row.dLatestMin, &row.dLatestMax);   // 20261111 ZJH S4a：同时取「±公差」的基准（中位数）；20261112 ZJH 评审 I3：再取最小 / 最大
        row.eLatestSrc = meta.eSource;                                  // 20261112 ZJH 评审 I4：这份「最近一次」来自试跑还是产线最近一件
        row.bNoValue = meta.setNoValueNodes.contains(row.strNode);      // 20261112 ZJH 评审 B1：这个节点的值是作废的缺值（上游改过 / 这轮没量出）
        for (const ItemStats& st : vecImageSet) {  // 20261031 ZJH 在图集统计里找同节点、同来源、同名、有样本的那份
            if (nodeOf(st.strNode, st.strSource) != row.strNode || st.strSource != row.strSource || st.strName != row.strItem || st.n <= 0) continue;  // 20261031 ZJH 不是这一项或没样本：看下一份
            row.bHasImageSet = true;                        // 20261031 ZJH 有图集统计
            row.imageSet = st;                     // 20261031 ZJH 留下这份统计，「按图集定限」要用
            if (st.bPerInstance) row.bPerInstance = true;   // 20260928 ZJH ⑤b P3d：图集里是逐个的也算
            break;
        }
        // 20261104 ZJH P3d：有图集的行也取产线近期实测（实测格照旧按图集写，recomputeSeen 图集优先）——「按最近 20 件定上下限」要用产线这一份
        row.nRecentPieces = 0;   // 20261104 ZJH P3 评审第 6 条：没有产线数据 = 0 件（建表时定下，「按最近 20 件」按钮不再逐行重数）
        if (fnLineValues) {  // 20261031 ZJH 注入了产线数据：取产线近期实测
            const QString strLineKey = row.strNode + QLatin1Char('|') + row.strItem;   // 20261104 ZJH 序列的键（同 fnLineValues 的口径）
            auto itLine = mapLine.find(strLineKey);                                     // 20261104 ZJH 这一轮取过没有
            if (itLine == mapLine.end()) {                                              // 20261104 ZJH 没取过：取一次
                LineValues lvNew = fnLineValues(row.strNode, row.strItem);              // 20261031 ZJH 按节点与项名取最近的值
                // 20261104 ZJH 宿主快照里没数过件数：这里数一次（O(n)，不排序）
                if (lvNew.nRecentPieces < 0) lvNew.nRecentPieces = recentPieceCount(lvNew.vecValues, lvNew.vecRecords, kRecentPieces);
                itLine = mapLine.insert(strLineKey, lvNew);                             // 20261104 ZJH 记下（同名的下一行直接用）
            }
            const LineValues& lv = itLine.value();   // 20261104 ZJH 这一条序列
            row.vecLine = lv.vecValues;           // 20261031 ZJH 逐件值留在行里，改限后重算要用
            row.vecLineRecords = lv.vecRecords;   // 20260928 ZJH ⑤b P7c：数件用
            row.nCavities = lv.nCavities;         // 20261031 ZJH 几个穴位合计
            row.nRecentPieces = lv.nRecentPieces;   // 20261104 ZJH 最近几件（建表 / 取快照时数的那一次）
        }
        recomputeSeen(row);                       // 20261031 ZJH 按现限值算实测那几格
    }
    return vecRows;  // 20261031 ZJH 交回整张表
}

// 20261031 ZJH 按行里现在的限值重算实测：图集优先，其次产线近期，都没有是未运行
void recomputeSeen(LimitSheetRow& row) {
    if (row.bHasImageSet) {  // 20261031 ZJH 有图集统计
        // 图集：只有汇总（极值 / 均值 / σ），越限按极值判
        row.seen = LimitSheetRow::Seen::ImageSet;
        row.n = row.imageSet.n;  // 20261031 ZJH 样本数
        row.dSeenMin = row.imageSet.dMin;  // 20261031 ZJH 图集里的最小值
        row.dSeenMax = row.imageSet.dMax;  // 20261031 ZJH 图集里的最大值
        row.dMean = row.imageSet.dMean;    // 20261031 ZJH 图集均值
        row.dSigma = row.imageSet.dSigma;  // 20261031 ZJH 图集标准差
        row.nNg = -1;                      // 20261031 ZJH 图集只知道极值，不数超限件数
        row.bOutside = outside(row.dSeenMin, row.dSeenMax, row.dMin, row.dMax);  // 20261031 ZJH 极值越出现限值就标越限
        return;  // 20261031 ZJH 图集算完，不再看产线
    }
    // 20260928 ZJH ⑤b P7c：逐个检测的项才数件（记录号只在这时给）
    const LimitImpact impact = limitImpact(row.vecLine, row.dMin, row.dMax, row.bPerInstance ? row.vecLineRecords : QVector<quint64>{});   // 与运行时判定同一个 inRange
    if (impact.n <= 0) {   // 一个有效值都没有：没有图集、没有产线——看最近一次试跑有没有值
        // 20261112 ZJH 走查修复二项 2：刚试跑完、没有图集也没有产线记录时，判定列与「± 公差」对话框都有这一项的值（dTolBase = 最近一次有限实测的中位数），
        // 实测列却写「未运行」——自相矛盾。退到最近一次的值：带来源字样（试跑 / 产线最近一件，评审 I4）；试跑也没有值才是「未运行」。
        // 评审 I3：逐个检测的多值项写最小~最大区间、按区间判越限（与判定列「任一个不合格就 NG」一致），不只看中位数
        if (std::isfinite(row.dTolBase) && !row.bNoValue) {
            row.seen = row.eLatestSrc == LimitSheetRow::LatestSrc::Line ? LimitSheetRow::Seen::LastPiece : LimitSheetRow::Seen::Trial;   // 20261112 ZJH 来源：产线最近一件 / 最近一次试跑（没说按试跑）
            row.n = row.nTolCount;                   // 20261112 ZJH 样本数：取自几个有限实测值（单个 = 1）
            row.dSeenMin = std::isfinite(row.dLatestMin) ? row.dLatestMin : row.dTolBase;   // 20261112 ZJH 区间下端（没给最小就退回基准）
            row.dSeenMax = std::isfinite(row.dLatestMax) ? row.dLatestMax : row.dTolBase;   // 20261112 ZJH 区间上端
            row.dMean = row.dTolBase;                // 20261112 ZJH 悬停里的「基准」（中位数）
            row.nNg = -1;                            // 20261112 ZJH 这一份不数超限件数
            row.bOutside = outside(row.dSeenMin, row.dSeenMax, row.dMin, row.dMax);   // 20261112 ZJH 区间越出现限值就标越限（改限后重算也走这里）
            return;                                  // 20261112 ZJH 算完，到此为止
        }
        row.seen = LimitSheetRow::Seen::None;  // 20261031 ZJH 来源：没有
        row.n = 0;         // 20261031 ZJH 样本数 0
        row.nNg = -1;      // 20261031 ZJH 不数超限
        row.bOutside = false;                  // 20261031 ZJH 不标越限
        return;            // 20261031 ZJH 未运行，到此为止
    }
    row.seen = LimitSheetRow::Seen::Line;      // 20261031 ZJH 来源：产线近期
    row.n = impact.n;      // 20261031 ZJH 有效样本数
    row.dSeenMin = impact.dMin;                // 20261031 ZJH 实测最小
    row.dSeenMax = impact.dMax;                // 20261031 ZJH 实测最大
    row.dMean = impact.dMean;                  // 20261031 ZJH 实测均值
    row.nNg = impact.nNg;                      // 20261031 ZJH 按现限值超限的个数
    row.bOutside = impact.nNg > 0;        // 20261031 ZJH 有超限就标越限
    row.nRecords = impact.nRecords;       // 20260928 ZJH ⑤b P7c
    row.nNgRecords = impact.nNgRecords;   // 20261031 ZJH 超限涉及几件
}

// 20261031 ZJH 限值格子的文字：没这一边的键写横线，哨兵写「不限」，否则写数
QString limitCellText(double dValue, bool bHasKey, int nDecimals) {
    if (!bHasKey) return QStringLiteral("—");                                  // 这一项没有这一边的限（单边限）
    if (abi::CheckItem::unlimited(dValue)) return QCoreApplication::translate("quartz::ui::LimitSheet", "不限");      // 有键、值是哨兵
    return numberText(dValue, nDecimals);  // 20261031 ZJH 按小数位写数，去尾零
}

// 20261031 ZJH 把用户在限值格里敲的字换成值，敲的不是数返回假
bool parseLimitCell(const QString& strText, bool bLower, double* pOut) {
    const QString s = strText.trimmed();  // 20261031 ZJH 去掉首尾空白
    // 20260930 ZJH P6b：格子里显示的是当前界面语言的「不限」——两种写法都认（中文原文照认；英文不分大小写）
    const QString strUnlimited = QCoreApplication::translate("quartz::ui::LimitSheet", "不限");
    if (s.isEmpty() || s == QStringLiteral("不限") || s.compare(strUnlimited, Qt::CaseInsensitive) == 0) {   // 清空或写「不限」= 放开这一边（i18n: skip）
        *pOut = bLower ? -1e9 : 1e9;  // 20261031 ZJH 下限放开写负哨兵、上限写正哨兵
        return true;                  // 20261031 ZJH 收下
    }
    bool bOk = false;                 // 20261031 ZJH 能不能转成数
    const double d = s.toDouble(&bOk);             // 20261031 ZJH 按数解析
    if (!bOk || !std::isfinite(d)) return false;   // 字母、「—」、NaN、inf 都不收
    *pOut = d;                        // 20261031 ZJH 交出敲的数
    return true;                      // 20261031 ZJH 收下
}

// 20261031 ZJH 实测一格的文字：区间加来源，超限补件数
QString seenCellText(const LimitSheetRow& row) {
    if (row.bSelfJudged) return QStringLiteral("—");   // 20261027 ZJH A1-a1c 说明行：不是「未运行」
    const QString strRange = QStringLiteral("%1~%2").arg(numberText(row.dSeenMin, row.nDecimals), numberText(row.dSeenMax, row.nDecimals));  // 20261031 ZJH 实测区间「最小~最大」
    // 20260928 ZJH ⑤b P3d（R12）：逐个检测的项一件 N 个样本——图集写「20 张 · 测量 120 次」，产线写「次」不写「件」
    const QString strWord = row.bPerInstance ? QCoreApplication::translate("quartz::ui::LimitSheet", "次") : QCoreApplication::translate("quartz::ui::LimitSheet", "件");
    switch (row.seen) {  // 20261031 ZJH 按数据来源写
    case LimitSheetRow::Seen::ImageSet:  // 20261031 ZJH 来自图集
        if (row.bPerInstance) {          // 20261031 ZJH 逐个检测：张数与测量次数分开写
            return QCoreApplication::translate("quartz::ui::LimitSheet", "%1 · 图集 %2 张 · 测量 %3 次%4").arg(strRange).arg(row.imageSet.nImages).arg(row.n)  // 20261031 ZJH 区间、图集张数、测量次数，越限补一句
                .arg(row.bOutside ? QCoreApplication::translate("quartz::ui::LimitSheet", "，越限") : QString());
        }
        return QCoreApplication::translate("quartz::ui::LimitSheet", "%1 · 图集 %2 张%3").arg(strRange).arg(row.n).arg(row.bOutside ? QCoreApplication::translate("quartz::ui::LimitSheet", "，越限") : QString());  // 20261031 ZJH 普通项：区间、图集张数，越限补一句
    case LimitSheetRow::Seen::Line: {  // 20261031 ZJH 来自产线近期
        // 20260928 ZJH ⑤b P7c（R12 / R13）：括号里补件数（逐个的项）与几个穴位合计；超限补涉及几件
        QStringList lstParts;
        if (row.bPerInstance && row.nRecords > 0) lstParts << QCoreApplication::translate("quartz::ui::LimitSheet", "%1 件").arg(row.nRecords);  // 20261031 ZJH 逐个检测且数过件：补件数
        if (row.nCavities > 1) lstParts << QCoreApplication::translate("quartz::ui::LimitSheet", "%1 个穴位合计").arg(row.nCavities);                // 20261031 ZJH 多个穴位合计：补穴位数
        QString strNg;  // 20261031 ZJH 超限那半句，没超限为空
        if (row.nNg > 0) {  // 20261031 ZJH 有超限
            strNg = QCoreApplication::translate("quartz::ui::LimitSheet", "，%1 %2超限").arg(row.nNg).arg(strWord);  // 20261031 ZJH 写超限几件（或几次）
            if (row.bPerInstance && row.nNgRecords > 0) strNg += QCoreApplication::translate("quartz::ui::LimitSheet", "（涉及 %1 件）").arg(row.nNgRecords);  // 20261031 ZJH 逐个检测且数过件：补涉及几件
        }
        // 20261031 ZJH 区间、样本数、括号里的补充、超限那半句
        return QCoreApplication::translate("quartz::ui::LimitSheet", "%1 · 产线近 %2 %3%4%5").arg(strRange).arg(row.n).arg(strWord)
            .arg(lstParts.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::LimitSheet", "（%1）").arg(lstParts.join(QStringLiteral(" · "))), strNg);
    }
    case LimitSheetRow::Seen::Trial:      // 20261112 ZJH 走查修复二项 2：来自最近一次试跑（没有图集和产线时）
    case LimitSheetRow::Seen::LastPiece: {  // 20261112 ZJH 评审 I4：来自产线最近一件（同样没有图集和产线序列时）
        // 20261112 ZJH 评审 I3：单个值写数；多个值（逐个检测）写最小~最大，与别的来源同一写法（numberText 按这一项的小数位）
        const bool bRange = row.dSeenMin != row.dSeenMax;   // 20261112 ZJH 有区间
        const QString strVal = bRange ? QStringLiteral("%1~%2").arg(numberText(row.dSeenMin, row.nDecimals), numberText(row.dSeenMax, row.nDecimals)) : numberText(row.dSeenMin, row.nDecimals);
        const bool bPiece = row.seen == LimitSheetRow::Seen::LastPiece;   // 20261112 ZJH 来源是不是产线最近一件
        const bool bMulti = row.nTolCount > 1;   // 20261112 ZJH 一件有几个值（逐个检测）：说明一句个数
        QString strHow;   // 20261112 ZJH 「值 · 来源」那半句
        if (bPiece) strHow = bMulti ? QCoreApplication::translate("quartz::ui::LimitSheet", "%1 · 产线最近一件（本件 %2 个）").arg(strVal).arg(row.nTolCount) : QCoreApplication::translate("quartz::ui::LimitSheet", "%1 · 产线最近一件").arg(strVal);
        else        strHow = bMulti ? QCoreApplication::translate("quartz::ui::LimitSheet", "%1 · 试跑（本件 %2 个）").arg(strVal).arg(row.nTolCount) : QCoreApplication::translate("quartz::ui::LimitSheet", "%1 · 试跑").arg(strVal);
        return strHow + (row.bOutside ? QCoreApplication::translate("quartz::ui::LimitSheet", "，越限") : QString());   // 20261112 ZJH 区间、来源、越限
    }
    default:  // 20261031 ZJH 没有数据
        if (row.bNoValue) return QCoreApplication::translate("quartz::ui::LimitSheet", "需重跑");   // 20261112 ZJH 评审 B1：不是没跑过，是旧值作废了（上游改过 / 这轮没量出）——写「需重跑」
        return QCoreApplication::translate("quartz::ui::LimitSheet", "未运行");  // 20261031 ZJH 写「未运行」
    }
}

// ---- 20261104 ZJH P3d 判定列 ----

// 20261104 ZJH 这一项在最近一次里过没过：量到的有一个不合格 = NG；没有不合格、但有没量到的（或根本没有这一项）= 缺值；都量到且合格 = OK
LatestVerdict latestVerdictOf(const QString& strNode, const QString& strSource, const QString& strItem,
                              const QVector<abi::CheckItem>& vecLatest, double* pValue, double* pMedian, int* pCount, double* pMin, double* pMax) {
    if (pMin) *pMin = std::numeric_limits<double>::quiet_NaN();   // 20261112 ZJH 评审 I3：最小 / 最大先当没有
    if (pMax) *pMax = std::numeric_limits<double>::quiet_NaN();
    if (pCount) *pCount = 0;   // 20261111 ZJH S4 评审 S2：先当没有有限值
    if (pValue) *pValue = std::numeric_limits<double>::quiet_NaN();   // 20261104 ZJH 先当没有实测
    if (pMedian) *pMedian = std::numeric_limits<double>::quiet_NaN();  // 20261111 ZJH S4a：中位数也先当没有
    QVector<double> vecFinite;   // 20261111 ZJH S4a：这一项全部有限实测（求中位数）
    bool bSeen = false;     // 20261104 ZJH 最近一次里有这一项
    bool bAnyNg = false;    // 20261104 ZJH 量到了、不合格的
    bool bAnyMiss = false;  // 20261104 ZJH 没量到的（值不是有限数）
    // 20261104 ZJH 逐项找这一项（逐个检测的同一项有好几条）
    for (const abi::CheckItem& ci : vecLatest) {
        // 20261104 ZJH 节点按建表同一个口径认（算子留空时从来源拆）、来源与名称都对上才是这一项
        if (nodeOf(ci.strNode, ci.strSource) != strNode || ci.strSource != strSource || ci.strName != strItem) continue;
        bSeen = true;                                      // 20261104 ZJH 有这一项
        if (!std::isfinite(ci.dValue)) {                   // 20261104 ZJH 没量出来（NaN / 无穷）
            bAnyMiss = true;                               // 20261104 ZJH 记缺值
            continue;                                      // 20261104 ZJH 不看它的合不合格（NaN 一律判不合格，那是「没量到」不是「量到超差」）
        }
        if (pValue && std::isnan(*pValue)) *pValue = ci.dValue;   // 20261104 ZJH 第一个有限值留给悬停
        vecFinite << ci.dValue;                            // 20261111 ZJH S4a：收进求中位数的表
        if (!ci.bOk) bAnyNg = true;                        // 20261104 ZJH 量到了、不合格
    }
    if (pCount) *pCount = static_cast<int>(vecFinite.size());   // 20261111 ZJH S4 评审 S2：基准取自几个有限值
    if (!vecFinite.isEmpty()) {   // 20261112 ZJH 评审 I3：全部有限值的最小 / 最大（逐个检测的多值项实测列写区间用）
        if (pMin) *pMin = *std::min_element(vecFinite.cbegin(), vecFinite.cend());
        if (pMax) *pMax = *std::max_element(vecFinite.cbegin(), vecFinite.cend());
    }
    if (pMedian && !vecFinite.isEmpty()) {                 // 20261111 ZJH S4a：有有限实测才有中位数（口径同 itemSpread：奇数取正中、偶数取中间两个的平均）
        std::sort(vecFinite.begin(), vecFinite.end());     // 20261111 ZJH 升序排
        const qsizetype nMid = vecFinite.size() / 2;       // 20261111 ZJH 中间位置
        *pMedian = (vecFinite.size() % 2 == 1) ? vecFinite.at(nMid) : (vecFinite.at(nMid - 1) + vecFinite.at(nMid)) / 2.0;   // 20261111 ZJH 中位数
    }
    if (bAnyNg) return LatestVerdict::Ng;                  // 20261104 ZJH 量到的有一个不过：NG（压过缺值——人先看超差的）
    if (!bSeen || bAnyMiss) return LatestVerdict::Missing; // 20261104 ZJH 这一轮没有这一项 / 有没量出来的：缺值
    return LatestVerdict::Ok;                              // 20261104 ZJH 都量到、都合格
}

// 20261104 ZJH 判定格的字（OK / NG 不分语言：与「最近一次」页、判定块同一个词）
QString latestVerdictText(LatestVerdict verdict) {
    switch (verdict) {   // 20261104 ZJH 逐种
    case LatestVerdict::Ok:      return QStringLiteral("OK");   // 20261104 ZJH 合格
    case LatestVerdict::Ng:      return QStringLiteral("NG");   // 20261104 ZJH 不合格
    case LatestVerdict::Missing: return QCoreApplication::translate("quartz::ui::LimitSheet", "缺值");   // 20261104 ZJH 这一轮没有实测
    case LatestVerdict::None:    break;                         // 20261104 ZJH 不判：落到下面
    }
    return QStringLiteral("—");   // 20261104 ZJH AI 说明行：不判
}

// ---- 20261111 ZJH S4a ±公差 ----

// 20261111 ZJH 这一行「±公差」不能用的原因（空 = 能用）
QString toleranceUnavailableWhy(const LimitSheetRow& row) {
    if (row.bSelfJudged || !row.keys.found()) {   // 20261111 ZJH 说明行 / 没有限值键：没有可改的上下限
        return QCoreApplication::translate("quartz::ui::LimitSheet", "这一项没有可改的判定限参数");   // 20261111 ZJH 同窗口判定页「±」按钮的说法
    }
    if (row.bNoValue) {   // 20261112 ZJH 走查修复二评审 B1：旧值作废了（上游改过 / 这轮没量出）——没有可信的基准，别拿旧数定公差
        return QCoreApplication::translate("quartz::ui::LimitSheet", "上游改过（或这个工具这次没量出值），旧值已作废：重跑一遍（点「试跑一帧」）后才有值、才能定公差");
    }
    if (std::isnan(row.dTolBase)) {               // 20261111 ZJH 最近一次没有这一项的有限实测：没有基准值
        return QCoreApplication::translate("quartz::ui::LimitSheet", "这一项最近一次没有实测值，没有基准可算公差：先点「试跑一帧」或开线跑一轮");   // 20261111 ZJH 说原因与怎么办
    }
    return QString();   // 20261111 ZJH 能用
}

// 20261111 ZJH 按「±公差」给一行算要写的上下限（口径见头文件）
bool toleranceLimitsFor(const LimitSheetRow& row, double dTol, bool bPercent, double* pMin, double* pMax, QString* pWhy) {
    if (!toleranceUnavailableWhy(row).isEmpty()) {   // 20261111 ZJH 定不了：不算
        if (pWhy) *pWhy = toleranceUnavailableWhy(row);   // 20261111 ZJH 交回原因
        return false;
    }
    // 20261111 ZJH S4 评审 S6：百分比且基准接近 0——带宽 = 基准 × 百分比 ≈ 0，上下限都落在 0（点公差）：拒绝，提示改用绝对值
    if (bPercent && std::abs(dTol) > 0.0 && std::abs(row.dTolBase) < 1e-9) {
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::LimitSheet", "基准值接近 0，按百分比算不出带宽：请改用「绝对值」公差");
        return false;
    }
    const ToleranceRange r = toleranceRange(row.dTolBase, dTol, bPercent, row.nDecimals);   // 20261111 ZJH 与窗口同一个换算函数（四舍五入、负公差取绝对值）
    // 20261111 ZJH S4 评审 S6：两边都有键、公差 > 0，取整后上下限却相等（小数位把带宽压没了）：拒绝并说明，别悄悄写成点公差（公差 0 是用户要的点公差，放行）
    if (!row.keys.strMinKey.isEmpty() && !row.keys.strMaxKey.isEmpty() && std::abs(dTol) > 0.0 && r.dMin == r.dMax) {
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::LimitSheet", "公差按 %1 位小数取整后上下限相等：请加大公差或改用绝对值").arg(row.nDecimals);
        return false;
    }
    if (pMin) *pMin = row.keys.strMinKey.isEmpty() ? row.dMin : r.dMin;   // 20261111 ZJH 没有下限键的保留原值（不写）
    if (pMax) *pMax = row.keys.strMaxKey.isEmpty() ? row.dMax : r.dMax;   // 20261111 ZJH 没有上限键的保留原值（不写）
    return true;   // 20261111 ZJH 算出来了
}

// ---- 20261104 ZJH P3d 按最近 N 件 ----

// 20261104 ZJH 产线快照里最近 nPieces 件的统计（口径见头文件）
ItemStats recentLineStats(const LimitSheetRow& row, int nPieces, int* pnPieces) {
    QVector<double> vecPick;   // 20261104 ZJH 取到的值
    int nGot = 0;              // 20261104 ZJH 取到几件
    const bool bByRecord = !row.vecLineRecords.isEmpty() && row.vecLineRecords.size() == row.vecLine.size();   // 20261104 ZJH 记录号与值平行：按件数
    if (nPieces > 0 && bByRecord) {   // 20261104 ZJH 按记录号数件（穴位合并的序列各穴首尾相接，最后几个值不是最近几件）
        QSet<quint64> setAll;         // 20261104 ZJH 有有限值的记录号（去重：SPC 一条序列最多 2000 点、几个穴接起来，用集合不逐个比）
        // 20261104 ZJH 收有有限值的记录号
        for (int i = 0; i < row.vecLine.size(); ++i) {
            if (std::isfinite(row.vecLine.at(i))) setAll.insert(row.vecLineRecords.at(i));   // 20261104 ZJH 没量到的不算
        }
        QVector<quint64> vecRecs(setAll.cbegin(), setAll.cend());             // 20261104 ZJH 摊成数组好排序
        std::sort(vecRecs.begin(), vecRecs.end(), std::greater<quint64>());   // 20261104 ZJH 记录号从新到旧（号只增不减）
        if (vecRecs.size() > nPieces) vecRecs.resize(nPieces);              // 20261104 ZJH 只留最近 nPieces 件
        nGot = static_cast<int>(vecRecs.size());                            // 20261104 ZJH 实际几件
        const QSet<quint64> setRecs(vecRecs.cbegin(), vecRecs.cend());      // 20261104 ZJH 查表用
        // 20261104 ZJH 这几件的全部有限值（一件几个穴 / 几个个都算进去：限值是它们共用的）
        for (int i = 0; i < row.vecLine.size(); ++i) {
            if (std::isfinite(row.vecLine.at(i)) && setRecs.contains(row.vecLineRecords.at(i))) vecPick.push_back(row.vecLine.at(i));
        }
    } else if (nPieces > 0) {   // 20261104 ZJH 没给记录号：一个值一件，从尾往前取 nPieces 个有限值
        for (int i = static_cast<int>(row.vecLine.size()) - 1; i >= 0 && nGot < nPieces; --i) {
            if (!std::isfinite(row.vecLine.at(i))) continue;   // 20261104 ZJH 没量到的不算
            vecPick.push_back(row.vecLine.at(i));              // 20261104 ZJH 收下
            ++nGot;                                            // 20261104 ZJH 一件
        }
    }
    if (pnPieces) *pnPieces = nGot;   // 20261104 ZJH 交回几件
    ItemStats st;                     // 20261104 ZJH 交回的统计（与图集统计同一个结构，交给 proposeLimits）
    st.strNode = row.strNode;         // 20261104 ZJH 节点
    st.strName = row.strItem;         // 20261104 ZJH 检查项名
    st.strSource = row.strSource;     // 20261104 ZJH 来源
    st.strUnit = row.strUnit;         // 20261104 ZJH 单位
    st.n = static_cast<int>(vecPick.size());   // 20261104 ZJH 样本数
    st.nImages = nGot;                // 20261104 ZJH 「张数」= 件数
    st.bPerInstance = row.bPerInstance;   // 20261104 ZJH 逐个检测照抄
    if (st.n == 0) return st;         // 20261104 ZJH 一个值都没有：全零
    double dSum = 0.0;                // 20261104 ZJH 和
    st.dMin = vecPick.first();        // 20261104 ZJH 最小从第一个起
    st.dMax = vecPick.first();        // 20261104 ZJH 最大从第一个起
    // 20261104 ZJH 累加并更新最小、最大
    for (double d : vecPick) {
        dSum += d;                    // 20261104 ZJH 累加
        st.dMin = std::min(st.dMin, d);   // 20261104 ZJH 最小
        st.dMax = std::max(st.dMax, d);   // 20261104 ZJH 最大
    }
    st.dMean = dSum / st.n;           // 20261104 ZJH 均值
    double dSq = 0.0;                 // 20261104 ZJH 离差平方和
    for (double d : vecPick) dSq += (d - st.dMean) * (d - st.dMean);   // 20261104 ZJH 累加离差平方
    st.dSigma = std::sqrt(dSq / st.n);   // 20261104 ZJH 总体标准差（同 imageSetStats）
    return st;                        // 20261104 ZJH 交回
}

// 20261104 ZJH 页上那一句（口径见头文件）
QString recentPiecesNote(int nMinPieces, int nMaxPieces, int nWant) {
    if (nMaxPieces <= 0 || nMinPieces >= nWant) return QString();   // 20261104 ZJH 没有实测（按钮灰着、悬停说）/ 都够：不说
    if (nMinPieces == nMaxPieces)                                   // 20261104 ZJH 各项一样多
        return QCoreApplication::translate("quartz::ui::LimitSheet", "只有 %1 件，按这 %1 件算").arg(nMinPieces);
    return QCoreApplication::translate("quartz::ui::LimitSheet", "有的项只有 %1 件，按各自有的算").arg(nMinPieces);   // 20261104 ZJH 有的项少
}

// 20261104 ZJH P3 评审第 6 条：最近 nPieces 件有几件（口径见头文件；与 recentLineStats 交回的件数一致，只是不排序）
int recentPieceCount(const QVector<double>& vecValues, const QVector<quint64>& vecRecords, int nPieces) {
    if (nPieces <= 0) return 0;   // 20261104 ZJH 不要件：0
    const bool bByRecord = !vecRecords.isEmpty() && vecRecords.size() == vecValues.size();   // 20261104 ZJH 记录号与值平行：按件数
    if (bByRecord) {   // 20261104 ZJH 按不同记录号数（一件几个穴 / 几个个只算一件）
        QSet<quint64> setRecs;   // 20261104 ZJH 有有限值的记录号
        // 20261104 ZJH 收有有限值的记录号（没量到的不算）
        for (qsizetype i = 0; i < vecValues.size(); ++i) {
            if (std::isfinite(vecValues.at(i))) setRecs.insert(vecRecords.at(i));
        }
        return std::min(static_cast<int>(setRecs.size()), nPieces);   // 20261104 ZJH 封顶 nPieces
    }
    int nGot = 0;   // 20261104 ZJH 一个有限值一件
    // 20261104 ZJH 数有限值，够数就停
    for (double d : vecValues) {
        if (!std::isfinite(d)) continue;   // 20261104 ZJH 没量到的不算
        if (++nGot >= nPieces) break;      // 20261104 ZJH 够了
    }
    return nGot;   // 20261104 ZJH 交回件数
}

// 20261104 ZJH P3 评审第 4 条：总表几项、几项没过（判定列 NG）、几项缺值——与判定列同一个判据（latestVerdictOf）
void limitSheetCounts(const QVector<LimitSheetRow>& vecRows, int* pnRows, int* pnFails, int* pnMissing) {
    int nRows = 0;      // 20261104 ZJH 项数
    int nFails = 0;     // 20261104 ZJH NG 的项数
    int nMissing = 0;   // 20261104 ZJH 缺值的项数
    // 20261104 ZJH 逐行数（说明行没有限值可改：不算一项）
    for (const LimitSheetRow& r : vecRows) {
        if (r.bSelfJudged) continue;                            // 20261104 ZJH AI 说明行
        ++nRows;                                                // 20261104 ZJH 一项
        if (r.latest == LatestVerdict::Ng) ++nFails;            // 20261104 ZJH 量到了、没过
        else if (r.latest == LatestVerdict::Missing) ++nMissing;   // 20261104 ZJH 最近一次没量到 / 没有这一项（不算没过）
    }
    if (pnRows) *pnRows = nRows;            // 20261104 ZJH 交回项数
    if (pnFails) *pnFails = nFails;         // 20261104 ZJH 交回没过的项数
    if (pnMissing) *pnMissing = nMissing;   // 20261104 ZJH 交回缺值的项数
}

}
