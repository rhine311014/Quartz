#pragma once
// 20260925 ZJH B8（阿丘「判定参数管理」pdcsgl3/4.png：一张表 下限 | 当前最小 | 当前最大 | 上限）：判定上下限总表的**纯逻辑**。
//
// 新尺寸上线要设十几二十项上下限，原先只有两条路：生产态检查项表双击一次改一项，或进节点设置窗口的判定页一个节点
// 一个节点地改。调机态左栏「④ 判定」那一步一直只有一句占位文字——这张表就填在那里（窗口收敛：不另开窗）。
//
// 行从哪来（审查意见）：**不从 ParamSpec 反推**——卡尺、浓淡的限值键是裸 min/max，反推不出字段，也拿不到中文名与单位；
// 行取最近一条记录的检查项，并上图集统计里出现过的项，再经 fieldOfSource + limitKeysFor 找到判定档的键。
// 20261104 ZJH P3 评审第 11 条：改经 limitKeysOf——判定节点（ruleNValue ↔ ruleNMin / ruleNMax）、计算节点（rules 原文那一条，键是 rules）的项也列。
// 找不到判定档键的项不列（这张表只管能改的限值）。
// 实测优先取图集统计（新型号上线时只有它；与节点设置窗口判定页「按图集」同一套数），没有才取产线近期实测（SPC 序列）。
// 20261112 ZJH 走查修复二项 2：图集与产线都没有时退到最近一次试跑的值（Seen::Trial，与判定列、「± 公差」对话框同一个数，格子里带「试跑」二字）；试跑也没有才写「未运行」。
// 20261104 ZJH P3d：产线近期那一份每行都取（有图集的行也留着 vecLine）——实测格照旧图集优先，「按最近 20 件定上下限」用产线这一份。
// **不用 -1 或 ±1e9 这种哨兵给人看**：没有这一边的键写「—」，有键但不限写「不限」，没有数据写「未运行」。
// 纯函数，TestLimitSheet.cpp
#include "CheckItem.h"
#include "Flow.h"
#include "ImageSetStats.h"
#include "JudgeMath.h"
#include "ToolRegistry.h"

#include <QSet>      // 20261112 ZJH 走查修复二评审：LatestMeta 里缺值节点集合
#include <QString>
#include <QVector>
#include <functional>
#include <limits>   // 20261104 ZJH P3d：判定列的实测缺省 NaN

namespace quartz::ui {

// 20261104 ZJH P3d（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「判定」：表加「判定」列）：
// 这一项在最近一次（试跑 / 产线，与步骤条「判定」那一步同一份检查项 RunWindow::latestCheckItems）里过没过。
//   Ok      = 有实测、都合格；
//   Ng      = 有实测、有一个不合格（逐个检测的同一项只要一个没过就算）；
//   Missing = 缺值：这一轮没有这一项的实测（检查项里没有它，或有但值不是有限数——没跑到 / 没量出来）；
//   None    = 不判（AI 工具自带判定的说明行）
enum class LatestVerdict { None, Ok, Ng, Missing };

// 20260925 ZJH 一行 = 一个检查项的一对限值
struct LimitSheetRow {
    QString   strNode;             // 节点名
    QString   strItem;             // 检查项显示名（「直径」）
    QString   strSource;           // 节点.字段（「找圆.diameter」）
    QString   strUnit;             // 单位
    LimitKeys keys;                // 限值存在哪两个参数键；一边可缺（单边限）
    int       nDecimals = 2;       // 写回时取整的小数位（跟参数规格）
    double    dMin = -1e9;         // 方案里的**现值**（不是那一件跑时的）；没有这一边的键时是哨兵
    double    dMax = 1e9;          // 20261031 ZJH 方案里上限的现值；没有这一边的键时是哨兵

    // ---- 实测 ----
    // 20261112 ZJH 走查修复二项 2：追加 Trial = 最近一次试跑的值（没有图集和产线时）；评审 I4：LastPiece = 同样的「最近一次」但取自产线最近一件（RunWindow::latestCheckItems 走产线分支）——不能标成「试跑」
    enum class Seen { None, ImageSet, Line, Trial, LastPiece };
    Seen      seen = Seen::None;   // 数据来自哪里：没有 / 图集 / 产线近期 / 最近一次试跑 / 产线最近一件
    int       n = 0;               // 样本数
    double    dSeenMin = 0.0, dSeenMax = 0.0, dMean = 0.0, dSigma = 0.0;  // 20261031 ZJH 实测的最小、最大、均值、标准差
    int       nNg = -1;            // 产线数据：按**当前**限值会判 NG 几件；图集只知道极值，为 -1
    bool      bOutside = false;    // 实测极值越出了当前限值（图集、产线两种都算）
    bool      bHasImageSet = false;  // 20261031 ZJH 有没有这一项的图集统计
    ItemStats imageSet;            // 图集那份统计（「按图集定限」要用）
    // 20260925 ZJH P3 复查 R8：产线近期的逐件值（开表那一刻的快照）。限值一改，超限件数要按它重算——
    // 原先只按极值估（max(1, 旧值)），收紧到 20 件超限还写「1 件超限」
    QVector<double> vecLine;
    // 20260928 ZJH ⑤b P3d（R12）：逐个检测的项——一件有 N 个样本，实测格写「产线近 300 次」「图集 20 张 · 测量 120 次」而不是「件」。**尾部追加**
    bool      bPerInstance = false;
    // 20260928 ZJH ⑤b P7c（R13 / Ruling ⑤b-aa）：与 vecLine 平行的记录号、几个穴位合计；样本来自几件、超限的涉及几件（逐个的项才数）。**尾部追加**
    QVector<quint64> vecLineRecords;
    int       nCavities = 0;  // 20261031 ZJH 产线数据由几个穴位合计
    int       nRecords = 0;   // 20261031 ZJH 样本来自几件（逐个的项才数）
    int       nNgRecords = 0;  // 20261031 ZJH 按当前限值超限的涉及几件
    // 20261027 ZJH A1-a1c（裁定 A1-8）：AI 类节点（深度学习分类 / 异常 / 分割、OCR）的一行说明「自带判定（阈值在工具里）」——没有键、不可改、不配实测。**尾部追加**
    bool      bSelfJudged = false;
    // 20261104 ZJH P3d：「判定」列——最近一次这一项过没过（建表时按 vecLatest 定，见 latestVerdictOf）。**尾部追加**
    LatestVerdict latest = LatestVerdict::Missing;
    double    dLatest = std::numeric_limits<double>::quiet_NaN();   // 20261104 ZJH P3d：最近一次这一项的实测（第一个有限值；没有 = NaN，悬停用）
    // 20261104 ZJH P3 评审第 6 条：产线快照里最近几件（封顶 kRecentPieces；建表时数一次存在这里，「按最近 20 件」按钮每次刷新不再逐行重数）。
    // -1 = 没数过（手拼的行）：用的地方现数。**尾部追加**
    int       nRecentPieces = -1;
    // 20261111 ZJH S4a：「±公差」的基准——最近一次这一项有限实测值的中位数（单个 = 那个值；逐个检测 = 本件各个值的中位数，同节点设置窗口判定页）；
    // 没有有限实测 = NaN（不给定公差）。建表时按 vecLatest 定。**尾部追加**
    double    dTolBase = std::numeric_limits<double>::quiet_NaN();
    int       nTolCount = 0;   // 20261111 ZJH S4 评审 S2：基准取自几个有限实测值（逐个检测的项 > 1，对话框写「N 个的中位数」；0 = 没有）。**尾部追加**
    // 20261112 ZJH 走查修复二评审 I3：最近一次这一项全部有限实测的最小 / 最大（逐个检测的多值项实测列写区间、按区间判越限；没有 = NaN）。**尾部追加**
    double    dLatestMin = std::numeric_limits<double>::quiet_NaN();
    double    dLatestMax = std::numeric_limits<double>::quiet_NaN();
    // 20261112 ZJH 评审 I4：「最近一次」检查项的来源（建表时由 LatestMeta 给；没说 = Unknown，按试跑写）。**尾部追加**
    enum class LatestSrc { Unknown, Trial, Line };
    LatestSrc eLatestSrc = LatestSrc::Unknown;
    // 20261112 ZJH 评审 B1：这一行的值是「没有这一轮的值」的缺值（上游改过 / 换过图 / 这轮跑了没出项，旧值已作废，行留着）——总表写原因、「± 公差」置灰。**尾部追加**
    bool      bNoValue = false;
};

// 20261112 ZJH 走查修复二评审 I4 / B1：建表时「最近一次」检查项的说明——来源（试跑 / 产线最近一件）与缺值节点（方案名）。RunWindow 按 latestCheckItems 实际走的分支给
struct LatestMeta {
    LimitSheetRow::LatestSrc eSource = LimitSheetRow::LatestSrc::Unknown;   // 20261112 ZJH 检查项来源
    QSet<QString> setNoValueNodes;                                        // 20261112 ZJH 缺值节点（FlowEditController::trialNoValueNodes）
};

// 20261111 ZJH S4a（节点设置窗口退役：判定页每行「±」搬进总表）：按「±公差」给一行算要写的上下限。
// 语义同窗口 onTolerance：基准 = row.dTolBase，bPercent 时 dTol 是百分数（2 = ±2%），结果按 row.nDecimals 取整（toleranceRange），负公差取绝对值；
// 单边限的行（只有一边的键）另一边保留行里的现值（不写）。返回假 = 这一行定不了（说明行 / 没有键 / 没有基准）
// 20261111 ZJH S4 评审 S6：百分比且基准≈0（算出来是点公差）/ 算出的上下限取整后相等而公差 > 0（带宽被小数位压没）——返回假、*pWhy 说明（提示改用绝对值）
bool toleranceLimitsFor(const LimitSheetRow& row, double dTol, bool bPercent, double* pMin, double* pMax, QString* pWhy = nullptr);
// 20261111 ZJH S4a：这一行「±公差」不能用的原因（空 = 能用）：说明行 / 没有键 / 最近一次没有实测值（没有基准）。只读由面板另判
QString toleranceUnavailableWhy(const LimitSheetRow& row);

// 20260925 ZJH P3 复查 R8：按行里现在的限值（dMin/dMax）重算实测那几项：图集优先（只有极值，重算越限标记），
// 没有图集按 vecLine 用 limitImpact 重算样本数、极值与超限件数；两样都没有 = 未运行。建表、改限、撤回之后都调它
void recomputeSeen(LimitSheetRow& row);

// 20260928 ZJH ⑤b P7c：产线近期实测的一份——值、与值平行的记录号（数件）、几个穴位合计（固定穴位每穴一条序列，这里已并起来）。
// 能从 QVector<double> 隐式构造（只有值、不数件）：老的只给值的写法照用
struct LineValues {
    QVector<double>  vecValues;  // 20261031 ZJH 产线近期的值
    QVector<quint64> vecRecords;  // 20261031 ZJH 与值平行的记录号，用来数件
    int              nCavities = 0;  // 20261031 ZJH 几个穴位合计，0 = 不是固定穴位
    int              nRecentPieces = -1;   // 20261104 ZJH P3 评审第 6 条：取快照时数好的最近几件（-1 = 没数：建表时数）——宿主的快照记着它，每秒重建不重数
    LineValues() = default;          // 20261031 ZJH 空的一份：没有产线数据
    LineValues(QVector<double> vec) : vecValues(std::move(vec)) {}   // NOLINT：有意隐式
};
// 20260925 ZJH 产线近期实测：给 (节点, 检查项名) 返回这一项最近的值（与 SpcStore 的键口径一致），没有返回空
using LineValuesFn = std::function<LineValues(const QString& strNode, const QString& strItem)>;

// 20260925 ZJH 建表。flow 取节点类型与参数现值；vecLatest 是这个工位最近一条记录的检查项；vecImageSet 是这个工位的图集统计
QVector<LimitSheetRow> buildLimitSheet(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                       const QVector<abi::CheckItem>& vecLatest, const QVector<ItemStats>& vecImageSet,
                                       const LineValuesFn& fnLineValues, const LatestMeta& meta = LatestMeta());

// 20260925 ZJH 限值格子的文字：没有这一边的键 →「—」；哨兵 →「不限」；否则按小数位写数
QString limitCellText(double dValue, bool bHasKey, int nDecimals);

// 20260925 ZJH 用户在限值格子里敲的字 → 值。空或「不限」→ 哨兵（下限 -1e9 / 上限 1e9）；数 → 数；
// 其它（字母、「—」之外的符号）→ 返回假，调用方把格子退回原值并说原因
bool parseLimitCell(const QString& strText, bool bLower, double* pOut);

// 20260925 ZJH 实测那一格的文字：「396~404 · 图集 20 张」「12.1~12.9 · 产线近 50 件，3 件超限」「未运行」
QString seenCellText(const LimitSheetRow& row);

// ---- 20261104 ZJH P3d 判定列 ----
// 这一项（节点、来源「节点.字段」、检查项名）在 vecLatest 里过没过（口径见 LatestVerdict）。节点名按 nodeOf 的口径认（算子留空时从来源拆）。
// pValue 非空时回填第一个有限实测（没有 = NaN）；20261111 ZJH S4a：pMedian 非空时回填全部有限实测的中位数（「±公差」的基准；没有 = NaN）
LatestVerdict latestVerdictOf(const QString& strNode, const QString& strSource, const QString& strItem,
                              const QVector<abi::CheckItem>& vecLatest, double* pValue = nullptr, double* pMedian = nullptr, int* pCount = nullptr,
                              double* pMin = nullptr, double* pMax = nullptr);   // 20261112 ZJH 评审 I3：pMin / pMax 回填全部有限实测的最小 / 最大（没有 = NaN）
QString latestVerdictText(LatestVerdict verdict);   // 20261104 ZJH 判定格的字：OK / NG / 缺值 / —

// ---- 20261104 ZJH P3d「按最近 20 件定上下限」（设计 §4 P3「判定」：数据取产线近期实测（SPC 序列），不够 20 件时按有的算并说明）----
constexpr int kRecentPieces = 20;   // 20261104 ZJH 按最近几件定限
// 行里产线近期实测（开表那一刻的快照 vecLine / vecLineRecords）里最近 nPieces 件的统计：
// 记录号与值平行时按记录号数件（一件可能有几个穴 / 几个个的值——取最近 nPieces 个不同记录号的全部值），否则一个值算一件、取最后 nPieces 个；
// 非有限值不算。交回的 n / min / max / 均值 / σ（总体）与图集统计同一口径（交给 proposeLimits，算法同「全部按图集」）；
// *pnPieces = 实际取到几件（不够 nPieces 按有的算；0 = 一件都没有）
ItemStats recentLineStats(const LimitSheetRow& row, int nPieces, int* pnPieces);
// 页上那一句：nMinPieces / nMaxPieces = 有实测的那些项里最少 / 最多几件。没有实测（nMax ≤ 0）或都够 nWant = 空；
// 都只有 N 件 =「只有 N 件，按这 N 件算」；有的项不够 =「有的项只有 N 件，按各自有的算」
QString recentPiecesNote(int nMinPieces, int nMaxPieces, int nWant);
// 20261104 ZJH P3 评审第 6 条：产线序列里最近 nPieces 件有几件（同 recentLineStats 交回的件数：记录号与值平行时按不同记录号数、否则一个有限值一件；
// 非有限值不算；封顶 nPieces）。只数不排序（O(n)）：建表 / 取快照时数一次
int recentPieceCount(const QVector<double>& vecValues, const QVector<quint64>& vecRecords, int nPieces);

// ---- 20261104 ZJH P3 评审第 4 条：步骤条「判定」那一步与总表判定列同一个口径 ----
// 总表有几项（AI 说明行不算）、判定列 NG 几项、缺值几项（缺值不算没过，另计）。指针可空
void limitSheetCounts(const QVector<LimitSheetRow>& vecRows, int* pnRows, int* pnFails, int* pnMissing);

}
