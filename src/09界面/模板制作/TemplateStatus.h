#pragma once
// ============================================================================
// 20261011 ZJH Q3-T2 模板状态（设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §1.2；纯函数，见 TestTemplateStatus.cpp）。
// A 面「模板状态」面板与装配看板「当前品种的模板」共用一份：清单照模板制作页的列法（templateEntries），
// 版本号照模板制作页的口径（读版本库 + 当前建模键 → onlineVersion），最近一次回测取版本库里的 lastBacktest。
// 连续定位失败由 TemplateFailTracker 按每件记录数（只数模板条目里的节点），页面把它的数合进行里。
// ============================================================================
#include "DisplayPack.h"   // vision::NodeBrief

#include <QHash>
#include <QSet>
#include <QString>
#include <QVector>

namespace quartz::vision {
class Solution;
class ToolRegistry;
}

namespace quartz::ui {

// 20261011 ZJH 一行模板状态
struct TemplateStatusRow {
    QString strStation;             // 节点所在工位（检测工位 / 位置工位 / 记录工位）
    QString strNode;                // 节点名
    QString strGroupKey;            // 分组键（检测工位自己 / 装配工位）
    QString strGroup;               // 分组标题
    QString strLabel;               // 显示文字（同模板制作页清单）
    QString strVersion;             // 「v3」「未登记」「未训练」「没有模板」「训练集」「交付包」「版本库读不出：…」
    QString strBacktest;            // 最近一次回测一句（没回测过为空）
    int nOnline = 0;                // 线上版本号（0 = 没登记 / 不适用）
    bool bBacktestFailed = false;   // 最近一次回测没过（线上仍是旧版本）
    bool bProblem = false;          // 要人看一眼：版本库读不出、没有模板、未训练
    int nFailStreak = 0;            // 连续定位失败件数（页面合并 TemplateFailTracker 的数）
};

// 20261011 ZJH 全方案的模板状态行（顺序同模板制作页清单）。nProduct = 按品种条目按哪个品种列（-1 = 跟产线当前品种）
QVector<TemplateStatusRow> templateStatusRows(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir, int nProduct);

// 20261011 ZJH 连续定位失败计数：只数关注的节点（模板条目的「工位/节点」）；没成功 +1、成功清零、跳过不动
class TemplateFailTracker {
public:
    static constexpr int kAlarmStreak = 3;   // 门限：连续 3 件（同报警中心「连续 NG 3 件」口径）
    static QString keyOf(const QString& strStation, const QString& strNode);
    void setWatched(const QSet<QString>& setKeys);   // 换关注集：不再关注的计数丢掉
    // 一件记录的节点简报。返回真 = 关注节点的计数变了（20261011 ZJH Q3-T5：宿主据此决定要不要叫面板重涂，产线一直好时不被每件叫醒）
    bool onNodes(const QString& strStation, const QVector<vision::NodeBrief>& vecNodes);
    int streak(const QString& strStation, const QString& strNode) const;
    void clear();   // 全清（换型）

private:
    QSet<QString> m_setWatched;       // 关注的节点
    QHash<QString, int> m_mapStreak;  // 节点 → 连续失败件数
};

}  // namespace quartz::ui
