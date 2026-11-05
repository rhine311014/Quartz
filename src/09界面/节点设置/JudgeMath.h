#pragma once
// 20260914 ZJH M1-T5（学基恩士 K5「判定页」）的**纯逻辑层**：两件事，都不碰部件、不碰 Solution。
//
// ① 「±公差」→ 上下限。操作员看着当前值 80.3，说"±2%"，得到 78.7 / 81.9 写回 diameterMin/Max。
//    这比手填两个数快得多，也不容易把上下限填反（填反之后每一件都判 NG，现场会以为相机坏了）。
// ② 一条检查项的上下限**存在哪两个参数键里**。这层对应关系算子没有统一声明：找圆是 diameterMin/Max
//    （`<字段>Min/Max` 惯例），卡尺与浓淡是裸的 min/max，圆度只有 roundnessMax（单边）。判定页要改的
//    正是这两个键，猜错了会把公差写进一个不存在的参数——setParam 会拒，但用户看到的只是"改不了"。
//    所以按算子的 ParamSpec 表来解析：只认 tier==Judge 的规格（那正是"判定用参数"的标签），
//    先找 `<字段>Min/Max`，找不到再回落到 min/max；两边各自可缺（单边限）。
#include "ParamSpec.h"
#include "CheckItem.h"       // 20260928 ZJH ⑤b P3d：判定页一行的显示（judgeRowView）
#include "CheckItemRows.h"   // 20260928 ZJH ⑤b P3d：分组（CheckItemGroup）与本件范围（itemSpread）

#include <QPair>      // 20260929 ZJH P5e-4：limitWrites 的（键, 值）
#include <QString>
#include <QVariant>
#include <QVector>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 一组上下限，由「±公差」现算得到
struct ToleranceRange {
    double dMin = 0.0;  // 20261031 ZJH 下限
    double dMax = 0.0;  // 20261031 ZJH 上限
};

// 20260914 ZJH dTol：绝对公差（单位同 dValue）或百分比（bPercent 时 2 表示 ±2%）。
// 结果按 nDecimals 四舍五入——写回参数的数要与参数规格的小数位一致，否则界面显示 78.694 而参数表里
// 是 78.69，用户会以为改没生效。负公差按绝对值处理：±(-2) 没有意义，写它的人想表达的就是 ±2
ToleranceRange toleranceRange(double dValue, double dTol, bool bPercent, int nDecimals);

// 20261031 ZJH 一条检查项的上下限存在哪两个参数键里
struct LimitKeys {
    QString strMinKey;   // 空 = 这一项没有下限参数（单边）
    QString strMaxKey;   // 空 = 没有上限参数
    bool found() const { return !strMinKey.isEmpty() || !strMaxKey.isEmpty(); }  // 20261031 ZJH 至少有一边的键就算找到了
    // 20260929 ZJH P5e-4（表达式判定）：非空 = 计算节点的检查项——上下限在它的 rules 原文里「这一条」（按检查项名找）；
    // 这时两个键都是 rules（改限窗两边都给改），写回走 limitWrites（只写一次 rules）
    QString strRuleItem;
    bool isRule() const { return !strRuleItem.isEmpty(); }  // 20261031 ZJH 是不是计算节点的规则项（上下限在规则原文里）
};

// 20260914 ZJH strField 是 CheckItem::strSource 里点号后面那一段（「找圆.diameter」→ "diameter"）。
// 只在 tier==Judge 的规格里找——Field/Expert 里也可能有叫 xxxMin 的（比如搜索范围 scaleRowMin），
// 那些是算法参数不是判定限，改了会把算子搞坏
LimitKeys limitKeysFor(const QVector<abi::ParamSpec>& vecSpecs, const QString& strField);

// 20260914 ZJH 「找圆.diameter」→ "diameter"。没有点号时原样返回（strSource 理论上总有点号，但界面不赌上游）
QString fieldOfSource(const QString& strSource);

// 20260929 ZJH P5e-4：一项检查项的上下限在哪——计算节点（类型 Calc）的在 rules 原文那一条（按检查项名）；别的算子按判定档的键（limitKeysFor）。
// 判定页、运行画面改限都走这一条，不各自判类型
// 20261104 ZJH P3 评审第 11 条：判定节点（类型 Judge）的项来源是「节点.ruleNValue」——限值在判定档的 ruleNMin / ruleNMax（同一槽）；
// 上下限总表也改走这一条（原来用 limitKeysFor：判定 / 计算节点的项都不列）
LimitKeys limitKeysOf(const QString& strType, const QVector<abi::ParamSpec>& vecSpecs, const QString& strSource, const QString& strItemName);
// 20260929 ZJH P5e-4：改限落成要写的参数（键 → 值，按顺序写，第一个失败就停）。普通的：改了哪边写哪边（先下后上，没有那一边的键不写）；
// 计算节点的：只写一次 rules（值 = 改过那一条的新原文；strRulesNow 是方案里现在的原文）。两边都没改给空表。原文坏了 / 没有这一条返回假、*pErr 说明
bool limitWrites(const LimitKeys& keys, const QString& strRulesNow, double dMin, double dMax, bool bMinChanged, bool bMaxChanged,
                 QVector<QPair<QString, QVariant>>* pOut, QString* pErr);

// 20260915 ZJH M8-T2（U-17）：运行画面直改上下限前的合法性检查。返回空串 = 可以写；否则是给用户看的原因。
// 只查两条：不是数（NaN / inf）不能写；两边都有限值时下限不能大于上限——写反之后每一件都判 NG，现场会以为
// 相机坏了。单边限（keys 只有一边）只查那一边，另一栏填什么都不看；两边都没有键说明这一项根本没有可改的参数
QString limitEditError(const LimitKeys& keys, double dMin, double dMax);

// 20260925 ZJH A7 ①（阿丘对照时挖出、已核代码坐实的缺陷）：**原本不限的一边，用户没动它就保持不限**。
// 陷阱原貌：改限小窗把原来不限（哨兵 ±1e9）的那一边**预填成当前实测值**，方便用户从这个数起改；
// 而写回时只比「新值 ≠ 原值」——预填值当然 ≠ 哨兵，于是**只想改上限、直接点写入的人，
// 顺手把下限写成了当前实测值**，此后大约一半的件在这一项上判 NG。
// 规则：原本不限（bWasOpen）且用户没碰过它的数字框（!bTouched）→ 返回原值（哨兵），写回时自然判"没改"；
// 其余情形（原本有限值、或用户动过）→ 返回框里显示的值
double effectiveLimit(bool bWasOpen, bool bTouched, double dShown, double dOriginal);

// 20260925 ZJH A7 ②：按最近一段实测，某一组上下限会判出几件 NG。判定用 abi::CheckItem::inRange——
// 与运行时判定**同一个函数**，不另写一套比较（单边限、±1e9 哨兵的口径才不会走岔）
struct LimitImpact {
    int    n = 0;                      // 参与统计的件数（NaN 由调用方另计，不在 vecValues 里）
    int    nNg = 0;                    // 在给定上下限下判 NG 的件数
    double dMin = 0.0, dMax = 0.0, dMean = 0.0;  // 20261031 ZJH 样本的最小、最大与平均值
    // 20260928 ZJH ⑤b P7c（Ruling ⑤b-aa）：给了记录号时——这些样本来自几件、NG 的样本涉及几件（同号算一件）。**尾部追加**
    int    nRecords = 0;
    int    nNgRecords = 0;                       // 20261031 ZJH 涉及 NG 的件数（同一记录号算一件）
};
// 20260928 ZJH ⑤b P7c：vecRecords 与 vecValues 平行（每个样本来自第几条记录）；空或长度对不上 = 不数件（nRecords / nNgRecords 为 0）
LimitImpact limitImpact(const QVector<double>& vecValues, double dMin, double dMax, const QVector<quint64>& vecRecords = {});

// 20260925 ZJH A7 ②：小窗里那一行依据文字 + 严重程度（0 普通 / 1 样本少，标黄 / 2 新增 NG 多，标红）。
// 标红的门槛是「新增 NG ≥ max(1, n/10)」——专门用来拦住上面那种"预填的一边被连带写入"：
// 那种误操作的表现正是一下子多出一大片 NG
struct LimitImpactLine {
    QString strText;  // 20261031 ZJH 给用户看的依据文字
    int     nLevel = 0;  // 20261031 ZJH 严重程度：0 普通，1 样本少标黄，2 新增 NG 多标红
};
// 20260928 ZJH ⑤b P3d：strWord = 样本的量词。逐个检测的项一件有 N 个样本，写「次」（「最近 300 次」「多 12 次」）；缺省「件」与原来逐字相同
// 20260928 ZJH ⑤b P7c（R12 / R13）：vecRecords 非空（逐个检测的项才给）时括号里补件数「最近 300 次（50 件）」、改限增减补「多 12 次，涉及 3 件」；
// nCavities > 1 时补「6 个穴位合计」（固定穴位每穴一条序列，改限按全部穴并起来算）。都不给时与原来逐字相同
LimitImpactLine limitImpactLine(const QVector<double>& vecValues, int nInvalid, const QString& strSince,
                                double dMinNow, double dMaxNow, double dMinNew, double dMaxNew,
                                const QString& strWord = QCoreApplication::translate("quartz::ui::JudgeMath", "件"),
                                const QVector<quint64>& vecRecords = {}, int nCavities = 0);

// 20260928 ZJH ⑤b P3d（设计修订 v2 R12）：判定页一行（一组）的显示。逐个检测的同一项 N 个合成一行——名字「宽度（6 个）」，
// 当前值写本件范围「6 个：11.9 ~ 12.8 mm」，任一个不合格判 NG，「±」的基准取本件中位数（对话框写明）。不是逐个的与原来逐字一样
struct JudgeRowView {
    QString strName;       // 「宽度（6 个）」/「宽度」
    QString strValue;      // 「6 个：11.9 ~ 12.8 mm」/「12.3 mm」/「—」
    bool    bOk = false;   // 全部合格（逐个的：每一个都合格）
    bool    bMissing = false;   // 一个值都没有
    bool    bWarn = false;      // 20260929 ZJH P5d：提示（结论合格、判定写「提示」）——单项：合格且标了提示（算不出的也是）；逐个的：全组合格且有提示
    double  dTolBase = 0.0;     // 「±」的基准：逐个 = 本件有值的中位数；不是逐个的 = 这一项的值；没有值 = NaN（不给定公差）
    QString strTolNote;    // 「±」对话框写明基准：「本件 6 个的中位数」；不是逐个的空
};
JudgeRowView judgeRowView(const QVector<abi::CheckItem>& vecItems, const CheckItemGroup& g);  // 20261031 ZJH 把一组检查项合成判定页的一行显示

}
