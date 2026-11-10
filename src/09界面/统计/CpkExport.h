#pragma once
// ============================================================================
// 20261109 ZJH CPK 统计 P4（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5「导出（P4）」「P4 定」）：统计页导出两份 CSV 的**纯函数**层。
//   · 数据 = 统计页点「导出 CSV…」那一刻的快照（CpkExportData，按值拷进后台线程）：汇总表的行（统计项 + 规格 + 表上那一次 computeCpk 的结果，原样拷来，
//     不另算）、读回来按班次筛过的件、与件里各值平行的查询统计项、截断标志——不重查库，表上的数与文件里的数同源；
//   · 汇总（*_cpk汇总.csv）：每项一行（= 表上一行），带工位 / 配方 / 起止 / 班次、能力数字、规格、门槛、超规格数、状态、备注（截断、从几点起才有数据）；
//   · 明细（*_cpk明细.csv）：每件一行（宽表），时间、件号、序号、工位、配方、工位判定，再每个统计项一列——分穴的项按这段数据里一件最多几个值展开成「项名#1、项名#2…」；
//   · 数一律 QString::number(d, 'g', 10)（与区域设置无关，点作小数点；页上 Cpk 两位小数、均值 6 位有效都能原样复现）；没有的值留空，不写 nan / inf；
//   · 表头、状态词、「全部配方 / 全部班次」、备注一律中文（裁定 P6-g：导出给下游解析，不随界面语言变）；转义只用 foundation::csvField，UTF-8 带 BOM、CRLF 行尾（同记录导出）；
//   · 写盘用 QSaveFile：明细先提交、再提交汇总；任何一步失败 / 被取消都不留半截文件（明细没提交成时汇总也不动）。
// 本文件不碰部件；用例 TestCpk.cpp（「CPK4 」开头）
// ============================================================================
#include "CpkShifts.h"   // 20261109 ZJH 一班（CpkShift）、一件与能力计算（经 CpkStats.h）

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>
#include <atomic>

namespace quartz::ui {

// 20261109 ZJH 汇总的一行 = 统计页汇总表的一行（与表同一次 computeCpk）
struct CpkExportRow {
    vision::CpkItem item;   // 20261109 ZJH 统计项（名字 / 单位按点按钮那一刻的方案）
    vision::CpkSpec spec;   // 20261109 ZJH 本配方的规格（没填 = 两侧不限、门槛缺省）
    CpkResult result;       // 20261109 ZJH 表上那一行算出的能力数字与状态（原样拷来，不另算）
};

// 20261109 ZJH 一次导出的快照（点按钮那一刻；按值拷进后台线程，之后页面换筛选、被关都不影响它）
struct CpkExportData {
    QString strStation;                        // 20261109 ZJH 工位
    QString strRecipe;                         // 20261109 ZJH 配方筛（空 = 全部配方）
    qint64 nFromMs = 0;                        // 20261109 ZJH 起（含，墙钟毫秒；= 读库请求的起）
    qint64 nToMs = 0;                          // 20261109 ZJH 止（含；= 读库请求的止）
    bool bShift = false;                       // 20261109 ZJH 按班筛了（时间段「本班」或选了某一班）
    CpkShift shift;                            // 20261109 ZJH 筛的那一班（bShift 为真才有意义）
    QVector<CpkExportRow> vecRows;             // 20261109 ZJH 汇总表的行（也是明细里统计项各列的先后）
    QVector<vision::CpkItem> vecQueryItems;    // 20261109 ZJH 与每件 vecValues 平行的统计项（查询那一刻的；按 id 对到汇总的行）
    QVector<CpkPart> vecParts;                 // 20261109 ZJH 读回来、按班次筛过的件（时间升序）
    bool bTruncated = false;                   // 20261109 ZJH 读库超了上限、只留了最近的那些
    qint64 nTruncFromMs = 0;                   // 20261109 ZJH 截断时留下的最早一件的时刻
};

// 20261109 ZJH 明细的列布局：汇总每一行（统计项）在件里取第几个平行值、占几列
struct CpkDetailLayout {
    QVector<int> vecSource;   // 20261109 ZJH 第 i 条在 vecQueryItems 里的下标（-1 = 查询时还没有这一条：整列空）
    QVector<int> vecWidth;    // 20261109 ZJH 第 i 条占几列（这段数据里一件最多几个值；至少 1）
};

QString cpkExportStatusText(CpkStatus eStatus);   // 20261109 ZJH 状态词（中文固定，P6-g；与页签 cpkStatusText 的原文一字不差）
QString cpkExportNumber(double d);                // 20261109 ZJH 一个数：'g' 10、点作小数点；非有限数 = 空
QString cpkExportFileNamePart(const QString& s);  // 20261109 ZJH 文件名的一段：Windows 不许的字符（< > : " / \ | ? * 与控制字符）换成 _、去首尾空白与句点；空 = _
// 20261109 ZJH 汇总的缺省文件名：<工位>[_<配方>]_<起 yyyyMMdd-HHmm>-<止 yyyyMMdd-HHmm>_<班次名 | 全部班次>_cpk汇总.csv（配方筛了才带；各段过 cpkExportFileNamePart）
QString cpkExportDefaultName(const CpkExportData& d);
// 20261109 ZJH 明细的路径：同一目录、同名把（最后一处）「cpk汇总」换成「cpk明细」；文件名里没有「cpk汇总」（用户改过名）就在扩展名前加「_cpk明细」
QString cpkExportDetailPath(const QString& strSummaryPath);

QStringList cpkSummaryHeader();                                            // 20261109 ZJH 汇总的表头
QStringList cpkSummaryRow(const CpkExportData& d, const CpkExportRow& row);   // 20261109 ZJH 汇总的一行（与表头逐列对应）
CpkDetailLayout cpkDetailLayoutOf(const CpkExportData& d);                 // 20261109 ZJH 明细的列布局（分穴展开）
QStringList cpkDetailHeader(const CpkExportData& d, const CpkDetailLayout& lay);   // 20261109 ZJH 明细的表头（项名带「#k」与单位）
QStringList cpkDetailRow(const CpkExportData& d, const CpkDetailLayout& lay, const CpkPart& p);   // 20261109 ZJH 明细的一行（一件）
QByteArray cpkCsvLine(const QStringList& lstCells);                        // 20261109 ZJH 一行：每格过 csvField、逗号连、CRLF 结尾、UTF-8

// 20261109 ZJH 写两份文件（后台线程上调）：成了交回真；失败 / bCancel 置位交回假、*pErr 写人话原因（界面语言），两份都不留半截
bool cpkWriteExport(const CpkExportData& d, const QString& strSummaryPath, const QString& strDetailPath, const std::atomic_bool& bCancel, QString* pErr);

}   // namespace quartz::ui
