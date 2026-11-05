#pragma once
// 20260928 ZJH ⑤b P7b（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R13）：
// SPC 面板的两级选择（检查项 + 穴位）与「各穴对比」表的纯逻辑——不含部件，用例进程（只有 QCoreApplication）直接跑。
//
// 口径：固定穴位模式每穴一条序列（SpcKey.nCavity ≥ 0），其余不分穴（nCavity = -1）。面板第一级按「工位 · 节点 · 项」分组，
// 第二级列这一项的各穴；各穴对比表每穴一行：穴位 | n | 均值 | σ | Cpk | 判异，Cpk 最低的那一穴标红（有 Cpk 的穴不到两个不标）
#include "SpcStore.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260928 ZJH 一个检查项（第一级下拉的一项）
struct SpcItemGroup {
    QString      strStation;    // 20261031 ZJH 工位名，分组键之一
    QString      strNode;       // 20261031 ZJH 节点名，分组键之一
    QString      strItem;       // 20261031 ZJH 检查项名，原文，分组键之一
    QVector<int> vecCavities;   // 这一项有的序列的穴位号，升序；不分穴的那条记 -1（排在最前）
    bool isCavity() const { return !vecCavities.isEmpty() && vecCavities.last() >= 0; }   // 有分穴的序列
};

// 20260928 ZJH 按「工位 · 节点 · 项」分组，组的顺序 = 第一次出现的顺序（与 keys() 的加入顺序一致，下拉不乱跳）
QVector<SpcItemGroup> spcItemGroups(const QVector<SpcKey>& vecKeys);
// 20260928 ZJH 第一级的字：「节点 · 项」，分穴的加「（6 穴）」
QString spcItemText(const SpcItemGroup& g);
// 20260928 ZJH 第二级的字：「3 号穴」；不分穴的那条写「不分穴」（同一项换过模式时两种都有）
QString spcCavityText(int nCavity);
// 20260928 ZJH 判异规则位写成「②、⑤」（空 = 「—」）
QString spcRulesText(quint32 nRules);

// 20260928 ZJH 各穴对比表的一行
struct SpcCavityRow {
    int     nCavity = -1;          // 20261031 ZJH 穴位号，-1 表示不分穴
    int     n = 0;                 // 缓冲里的点数
    double  dMean = 0.0;           // 当前整体均值（n = 0 时无意义）
    bool    bHasSigma = false;     // 基线冻结后才有组内 σ
    double  dSigma = 0.0;          // 20261031 ZJH 组内 σ̂，bHasSigma 为假时不显示
    bool    bHasCpk = false;       // 20261031 ZJH 能算出 Cpk 才为真
    double  dCpk = 0.0;            // 20261031 ZJH Cpk 值，bHasCpk 为假时不显示
    quint32 nActiveRules = 0;      // 眼下成立的判异规则
    bool    bWorst = false;        // Cpk 最低的那一穴
    bool    bFlatBaseline = false;  // 20261029 ZJH 审核 P3b2：点数够了但全同值（σ̂ = 0，不冻结、接着攒）——对比表在判异列写明「基线没有波动，暂不判异」
};
// 20260928 ZJH 算各穴对比表（按 g.vecCavities 的顺序，每条序列一行；取不到的序列跳过）
QVector<SpcCavityRow> spcCavityRows(const SpcStore& store, const SpcItemGroup& g);

}   // namespace quartz::ui
