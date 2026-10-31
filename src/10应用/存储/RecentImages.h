#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T6：记录库里「最近 N 张生产图」（设计 §6.3 的回测样本、§7 的「最近一张 NG 图」）。
//
// 记录库 runs 表每一轮一行，image 列是相对数据根的存图路径，image_state = 1 是写成了（后续被拒 / 写失败 / 清理会改成别的值）。
// 照 RecordExport 的写法：独立的**只读**连接（不跟写库线程抢写锁），连接名唯一，用完 removeDatabase。
// 只认「这个工位、这个配方、没中止、有图、图还在盘上」的行，新到旧；文件被清盘删了的跳过、不占名额。
// 界面层看不见 10应用 的头文件——组合根把它包成钩子注入模板制作页。
// ============================================================================
#include <QString>
#include <QVector>

namespace quartz::app {

// 20261011 ZJH 一张生产图
struct RecentImage {
    QString strPath;     // 绝对路径
    bool    bOk = false;  // 那一轮的判定
    qint64  nTsMs = 0;   // 那一轮的时刻
    QString strOrigin;   // 来源（camera / sim / file）
};

// 20261011 ZJH 列最近的生产图：strRecipe 空 = 不按配方筛；bNgOnly = 只要 NG。库不在 / 打不开返回空并在 *pErr 说原因
QVector<RecentImage> listRecentImages(const QString& strDbPath, const QString& strDataRoot, const QString& strStation, const QString& strRecipe,
                                      int nMax, bool bNgOnly, QString* pErr);

}   // namespace quartz::app
