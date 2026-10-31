#pragma once
// 20260925 ZJH B8（阿丘「判定参数管理」pdcsgl3/4.png：一张表 下限 | 当前最小 | 当前最大 | 上限）：判定上下限总表的**纯逻辑**。
//
// 新尺寸上线要设十几二十项上下限，原先只有两条路：生产态检查项表双击一次改一项，或进节点设置窗口的判定页一个节点
// 一个节点地改。调机态左栏「④ 判定」那一步一直只有一句占位文字——这张表就填在那里（窗口收敛：不另开窗）。
//
// 行从哪来（审查意见）：**不从 ParamSpec 反推**——卡尺、浓淡的限值键是裸 min/max，反推不出字段，也拿不到中文名与单位；
// 行取最近一条记录的检查项，并上图集统计里出现过的项，再经 fieldOfSource + limitKeysFor 找到判定档的键。
// 找不到判定档键的项不列（这张表只管能改的限值）。
// 实测优先取图集统计（新型号上线时只有它；与节点设置窗口判定页「按图集」同一套数），没有才取产线近期实测（SPC 序列）。
// **不用 -1 或 ±1e9 这种哨兵给人看**：没有这一边的键写「—」，有键但不限写「不限」，没有数据写「未运行」。
// 纯函数，TestLimitSheet.cpp
#include "CheckItem.h"
#include "Flow.h"
#include "ImageSetStats.h"
#include "JudgeMath.h"
#include "ToolRegistry.h"

#include <QString>
#include <QVector>
#include <functional>

namespace quartz::ui {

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
    enum class Seen { None, ImageSet, Line };
    Seen      seen = Seen::None;   // 数据来自哪里：没有 / 图集 / 产线近期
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
};

// 20260925 ZJH P3 复查 R8：按行里现在的限值（dMin/dMax）重算实测那几项：图集优先（只有极值，重算越限标记），
// 没有图集按 vecLine 用 limitImpact 重算样本数、极值与超限件数；两样都没有 = 未运行。建表、改限、撤回之后都调它
void recomputeSeen(LimitSheetRow& row);

// 20260928 ZJH ⑤b P7c：产线近期实测的一份——值、与值平行的记录号（数件）、几个穴位合计（固定穴位每穴一条序列，这里已并起来）。
// 能从 QVector<double> 隐式构造（只有值、不数件）：老的只给值的写法照用
struct LineValues {
    QVector<double>  vecValues;  // 20261031 ZJH 产线近期的值
    QVector<quint64> vecRecords;  // 20261031 ZJH 与值平行的记录号，用来数件
    int              nCavities = 0;  // 20261031 ZJH 几个穴位合计，0 = 不是固定穴位
    LineValues() = default;          // 20261031 ZJH 空的一份：没有产线数据
    LineValues(QVector<double> vec) : vecValues(std::move(vec)) {}   // NOLINT：有意隐式
};
// 20260925 ZJH 产线近期实测：给 (节点, 检查项名) 返回这一项最近的值（与 SpcStore 的键口径一致），没有返回空
using LineValuesFn = std::function<LineValues(const QString& strNode, const QString& strItem)>;

// 20260925 ZJH 建表。flow 取节点类型与参数现值；vecLatest 是这个工位最近一条记录的检查项；vecImageSet 是这个工位的图集统计
QVector<LimitSheetRow> buildLimitSheet(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                       const QVector<abi::CheckItem>& vecLatest, const QVector<ItemStats>& vecImageSet,
                                       const LineValuesFn& fnLineValues);

// 20260925 ZJH 限值格子的文字：没有这一边的键 →「—」；哨兵 →「不限」；否则按小数位写数
QString limitCellText(double dValue, bool bHasKey, int nDecimals);

// 20260925 ZJH 用户在限值格子里敲的字 → 值。空或「不限」→ 哨兵（下限 -1e9 / 上限 1e9）；数 → 数；
// 其它（字母、「—」之外的符号）→ 返回假，调用方把格子退回原值并说原因
bool parseLimitCell(const QString& strText, bool bLower, double* pOut);

// 20260925 ZJH 实测那一格的文字：「396~404 · 图集 20 张」「12.1~12.9 · 产线近 50 件，3 件超限」「未运行」
QString seenCellText(const LimitSheetRow& row);

}
