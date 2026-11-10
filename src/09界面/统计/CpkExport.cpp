// 20261109 ZJH CPK 统计 P4：统计页导出两份 CSV（见头文件）
#include "CpkExport.h"
#include "CsvField.h"   // 20261109 ZJH CSV 转义只此一份（00工程底座，记录导出也用它）

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <algorithm>
#include <cmath>   // 20261109 ZJH std::isfinite

namespace quartz::ui {

namespace {
constexpr int kCancelCheckEvery = 1024;              // 20261109 ZJH 明细每写这么多件看一次取消标志（20 万件约 200 次，几乎不占时间）
constexpr char kUtf8Bom[] = "\xEF\xBB\xBF";          // 20261109 ZJH UTF-8 BOM：Excel 认了才不把中文当 GBK 读乱（同记录导出）
constexpr qint64 kUtf8BomLen = 3;                    // 20261109 ZJH BOM 的字节数

// 20261109 ZJH 文件名里的「汇总」「明细」两个标记（缺省名与推明细路径共用：两处写法必须一致）
QString summaryTag() { return QStringLiteral("cpk汇总"); }   // 20261109 ZJH 汇总文件的标记（文件名是数据，不随界面语言变；i18n: skip）
QString detailTag() { return QStringLiteral("cpk明细"); }    // 20261109 ZJH 明细文件的标记（i18n: skip）
// 20261109 ZJH 汇总里的起止、备注里的时刻：本地 年-月-日 时:分:秒（起止两端都含）
QString timeText(qint64 nMs) { return QDateTime::fromMSecsSinceEpoch(nMs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")); }
// 20261109 ZJH 文件名里的时刻：年月日-时分（文件名里不能有冒号）
QString fileTimeText(qint64 nMs) { return QDateTime::fromMSecsSinceEpoch(nMs).toString(QStringLiteral("yyyyMMdd-HHmm")); }
}   // namespace

// 20261109 ZJH 状态词：中文固定（P6-g），与 CpkStats.cpp 的 cpkStatusText 原文一字不差（用例在没装译文时逐个比）
QString cpkExportStatusText(CpkStatus eStatus) {
    switch (eStatus) {   // 20261109 ZJH 按状态
    case CpkStatus::NoData:      return QStringLiteral("没有数据");   // 20261109 ZJH 这段时间里一个值都没有（i18n: skip）
    case CpkStatus::NoSpec:      return QStringLiteral("未填规格");   // 20261109 ZJH 配方里没填 USL / LSL（i18n: skip）
    case CpkStatus::BadSpec:     return QStringLiteral("规格无效");   // 20261109 ZJH LSL ≥ USL（i18n: skip）
    case CpkStatus::FewSamples:  return QStringLiteral("样本少");     // 20261109 ZJH 不到 30 个值（i18n: skip）
    case CpkStatus::BelowTarget: return QStringLiteral("低于门槛");   // 20261109 ZJH Cpk 小于门槛（i18n: skip）
    case CpkStatus::Ok:          return QStringLiteral("达标");       // 20261109 ZJH 达标（i18n: skip）
    }
    return QString();   // 20261109 ZJH 枚举外的值（不会发生）
}

// 20261109 ZJH 一个数：10 位有效、点作小数点（QString::number 与区域设置无关）；NaN / 无穷留空
QString cpkExportNumber(double d) { return std::isfinite(d) ? QString::number(d, 'g', 10) : QString(); }

// 20261109 ZJH 文件名的一段：Windows 文件名不许的字符换成 _，去首尾空白与末尾句点（Windows 会静默吃掉末尾的点 / 空格）
QString cpkExportFileNamePart(const QString& s) {
    static const QString s_strBad = QStringLiteral("<>:\"/\\|?*");   // 20261109 ZJH 不许的字符（另加 0x00–0x1F 控制字符）
    QString t;                                                        // 20261109 ZJH 结果
    t.reserve(s.size());                                              // 20261109 ZJH 预留
    for (const QChar c : s) {                                         // 20261109 ZJH 逐个字符
        const bool bBad = c.unicode() < 0x20 || s_strBad.contains(c); // 20261109 ZJH 控制字符或不许的
        t += bBad ? QChar(QLatin1Char('_')) : c;                      // 20261109 ZJH 换成 _ / 原样
    }
    t = t.trimmed();                                                  // 20261109 ZJH 去首尾空白
    while (t.endsWith(QLatin1Char('.')) || t.endsWith(QLatin1Char(' '))) t.chop(1);   // 20261109 ZJH 末尾的点与空格
    return t.isEmpty() ? QStringLiteral("_") : t;                     // 20261109 ZJH 全被去光了：占一个 _（各段之间的分隔不乱）
}

// 20261109 ZJH 汇总的缺省文件名
QString cpkExportDefaultName(const CpkExportData& d) {
    QStringList lst;                                                       // 20261109 ZJH 各段（下划线连）
    lst << cpkExportFileNamePart(d.strStation);                            // 20261109 ZJH 工位
    if (!d.strRecipe.isEmpty()) lst << cpkExportFileNamePart(d.strRecipe);   // 20261109 ZJH 筛了配方才带
    lst << fileTimeText(d.nFromMs) + QLatin1Char('-') + fileTimeText(d.nToMs);   // 20261109 ZJH 起-止（都含，到分钟）
    lst << (d.bShift ? cpkExportFileNamePart(d.shift.strName) : QStringLiteral("全部班次"));   // 20261109 ZJH 班次名（i18n: skip）
    lst << summaryTag();                                                   // 20261109 ZJH 「cpk汇总」
    return lst.join(QLatin1Char('_')) + QStringLiteral(".csv");           // 20261109 ZJH 交回
}

// 20261109 ZJH 明细的路径：同目录、文件名里最后一处「cpk汇总」换成「cpk明细」；没有就在扩展名前加「_cpk明细」。目录部分原样（分隔符不改写）
QString cpkExportDetailPath(const QString& strSummaryPath) {
    const qsizetype nSlash = std::max(strSummaryPath.lastIndexOf(QLatin1Char('/')), strSummaryPath.lastIndexOf(QLatin1Char('\\')));   // 20261109 ZJH 最后一个分隔符（-1 = 没有目录）
    const QString strDir = strSummaryPath.left(nSlash + 1);   // 20261109 ZJH 目录（含末尾分隔符）
    QString strName = strSummaryPath.mid(nSlash + 1);         // 20261109 ZJH 文件名
    const qsizetype nTag = strName.lastIndexOf(summaryTag()); // 20261109 ZJH 「cpk汇总」在哪
    if (nTag >= 0) {                                          // 20261109 ZJH 有：换成「cpk明细」
        strName.replace(nTag, summaryTag().size(), detailTag());
    } else {                                                  // 20261109 ZJH 没有（用户改过名）：扩展名前加「_cpk明细」
        const qsizetype nDot = strName.lastIndexOf(QLatin1Char('.'));   // 20261109 ZJH 扩展名的点（0 = 整个名字就是扩展名，不算）
        if (nDot > 0) strName.insert(nDot, QLatin1Char('_') + detailTag());   // 20261109 ZJH report.csv → report_cpk明细.csv
        else strName += QLatin1Char('_') + detailTag();                       // 20261109 ZJH 没有扩展名：接在后面
    }
    return strDir + strName;   // 20261109 ZJH 交回
}

// 20261109 ZJH 汇总的表头（与 cpkSummaryRow 逐列对应；中文固定，P6-g）
QStringList cpkSummaryHeader() {
    return {QStringLiteral("统计项"),     // 20261109 ZJH 显示名（i18n: skip）
            QStringLiteral("单位"),       // 20261109 ZJH （i18n: skip）
            QStringLiteral("工位"),       // 20261109 ZJH （i18n: skip）
            QStringLiteral("配方"),       // 20261109 ZJH 筛的口径：全部配方 / 某配方（i18n: skip）
            QStringLiteral("起"),         // 20261109 ZJH 含（i18n: skip）
            QStringLiteral("止"),         // 20261109 ZJH 含（i18n: skip）
            QStringLiteral("班次"),       // 20261109 ZJH 全部班次 / 「白班 08:00–20:00」（i18n: skip）
            QStringLiteral("n"),          // 20261109 ZJH 值的个数
            QStringLiteral("均值"),       // 20261109 ZJH （i18n: skip）
            QStringLiteral("σ组内"),      // 20261109 ZJH MR̄/d₂（Cp / Cpk 用它；同页上表头）（i18n: skip）
            QStringLiteral("σ整体"),      // 20261109 ZJH 样本标准差 n−1（Pp / Ppk 用它）（i18n: skip）
            QStringLiteral("Cp"),
            QStringLiteral("Cpk"),
            QStringLiteral("Pp"),
            QStringLiteral("Ppk"),
            QStringLiteral("最小"),       // 20261109 ZJH （i18n: skip）
            QStringLiteral("最大"),       // 20261109 ZJH （i18n: skip）
            QStringLiteral("LSL"),
            QStringLiteral("USL"),
            QStringLiteral("Cpk门槛"),    // 20261109 ZJH （i18n: skip）
            QStringLiteral("超规格数"),   // 20261109 ZJH 等于限值不算超（i18n: skip）
            QStringLiteral("状态"),       // 20261109 ZJH 同页签：达标 / 低于门槛 / 样本少 / 未填规格 / 规格无效 / 没有数据（i18n: skip）
            QStringLiteral("备注")};      // 20261109 ZJH 截断、从几点起才有数据（i18n: skip）
}

// 20261109 ZJH 汇总的一行：数全取表上那一次 computeCpk 的结果；该空的格留空（没有值、σ 不够两个值、指数不显示、规格不限的一侧）
QStringList cpkSummaryRow(const CpkExportData& d, const CpkExportRow& row) {
    const CpkResult& r = row.result;     // 20261109 ZJH 表上那一份
    const bool bHasData = r.n > 0;       // 20261109 ZJH 有值：均值 / 最小 / 最大才有
    const bool bHasSigma = r.n >= 2;     // 20261109 ZJH 两个值起才有 σ（同页上「—」的口径）
    QStringList lstNote;                 // 20261109 ZJH 备注（一行可能几句）
    if (d.bTruncated) {                  // 20261109 ZJH 截断：每一行都写（排序、筛选之后也看得到；同页上提示行的说法）
        lstNote << QStringLiteral("超过 %1 件：只统计了最近的 %1 件（从 %2 起）").arg(kCpkMaxRows).arg(timeText(d.nTruncFromMs));   // 20261109 ZJH （i18n: skip）
    }
    // 20261109 ZJH 工具字段从选进统计项那一刻才存：这一段的起点在它之前（同页上提示行的判据）
    if (row.item.eKind == vision::CpkKind::ToolField && row.item.nSinceMs > 0 && row.item.nSinceMs > d.nFromMs) {
        lstNote << QStringLiteral("从 %1 起才有数据（工具字段只存选进统计项之后的件）").arg(timeText(row.item.nSinceMs));   // 20261109 ZJH （i18n: skip）
    }
    return {row.item.displayName(),                                                          // 20261109 ZJH 统计项
            row.item.strUnit,                                                                // 20261109 ZJH 单位
            d.strStation,                                                                    // 20261109 ZJH 工位
            d.strRecipe.isEmpty() ? QStringLiteral("全部配方") : d.strRecipe,                // 20261109 ZJH 配方筛（i18n: skip）
            timeText(d.nFromMs),                                                             // 20261109 ZJH 起
            timeText(d.nToMs),                                                               // 20261109 ZJH 止
            d.bShift ? cpkShiftText(d.shift) : QStringLiteral("全部班次"),                   // 20261109 ZJH 班次（i18n: skip）
            QString::number(r.n),                                                            // 20261109 ZJH n
            bHasData ? cpkExportNumber(r.dMean) : QString(),                                 // 20261109 ZJH 均值
            bHasSigma ? cpkExportNumber(r.dSigmaWithin) : QString(),                         // 20261109 ZJH σ组内
            bHasSigma ? cpkExportNumber(r.dSigmaOverall) : QString(),                        // 20261109 ZJH σ整体
            r.bHasCp ? cpkExportNumber(r.dCp) : QString(),                                   // 20261109 ZJH Cp（两侧规格、σ > 0 才有）
            r.bHasCpk ? cpkExportNumber(r.dCpk) : QString(),                                 // 20261109 ZJH Cpk
            r.bHasPp ? cpkExportNumber(r.dPp) : QString(),                                   // 20261109 ZJH Pp
            r.bHasPpk ? cpkExportNumber(r.dPpk) : QString(),                                 // 20261109 ZJH Ppk
            bHasData ? cpkExportNumber(r.dMin) : QString(),                                  // 20261109 ZJH 最小
            bHasData ? cpkExportNumber(r.dMax) : QString(),                                  // 20261109 ZJH 最大
            row.spec.hasLsl() ? cpkExportNumber(row.spec.dLsl) : QString(),                  // 20261109 ZJH LSL（不限 = 空）
            row.spec.hasUsl() ? cpkExportNumber(row.spec.dUsl) : QString(),                  // 20261109 ZJH USL（不限 = 空）
            cpkExportNumber(row.spec.dTarget),                                               // 20261109 ZJH Cpk 门槛
            QString::number(r.nOutOfSpec),                                                   // 20261109 ZJH 超规格数
            cpkExportStatusText(r.eStatus),                                                  // 20261109 ZJH 状态
            lstNote.join(QStringLiteral("；"))};                                             // 20261109 ZJH 备注（i18n: skip）
}

// 20261109 ZJH 明细的列布局：按 id 对到查询那一刻的统计项；分穴的项按这段数据里一件最多几个值展开
CpkDetailLayout cpkDetailLayoutOf(const CpkExportData& d) {
    CpkDetailLayout lay;                                             // 20261109 ZJH 结果
    for (const CpkExportRow& row : d.vecRows) {                      // 20261109 ZJH 逐条（= 汇总的行）
        int nSource = -1;                                            // 20261109 ZJH 查询里第几条（-1 = 没有）
        for (int k = 0; k < d.vecQueryItems.size(); ++k) {           // 20261109 ZJH 按 id 找
            if (d.vecQueryItems.at(k).strId == row.item.strId) {     // 20261109 ZJH 对上了
                nSource = k;                                         // 20261109 ZJH 记下
                break;
            }
        }
        int nWidth = 1;                                              // 20261109 ZJH 至少一列（没有值也留一列空的）
        if (nSource >= 0) {                                          // 20261109 ZJH 查询里有它：看一件最多几个值
            for (const CpkPart& p : d.vecParts) {                    // 20261109 ZJH 逐件
                if (nSource < p.vecValues.size()) nWidth = std::max(nWidth, static_cast<int>(p.vecValues.at(nSource).size()));   // 20261109 ZJH 分穴：几个值几列
            }
        }
        lay.vecSource.push_back(nSource);                            // 20261109 ZJH 取第几条
        lay.vecWidth.push_back(nWidth);                              // 20261109 ZJH 占几列
    }
    return lay;   // 20261109 ZJH 交回
}

// 20261109 ZJH 明细的表头：时间、件号、序号、工位、配方、工位判定，再各统计项（展开的带「#k」，有单位的带「 (单位)」）
QStringList cpkDetailHeader(const CpkExportData& d, const CpkDetailLayout& lay) {
    QStringList lst{QStringLiteral("时间"),       // 20261109 ZJH 本地 yyyy-MM-dd HH:mm:ss.zzz（i18n: skip）
                    QStringLiteral("件号"),       // 20261109 ZJH 库里 part_no（0 = 没有，留空；同记录导出）（i18n: skip）
                    QStringLiteral("序号"),       // 20261109 ZJH 库里 run_seq（真相机件号恒 0 时靠它认件；同记录导出）（i18n: skip）
                    QStringLiteral("工位"),       // 20261109 ZJH （i18n: skip）
                    QStringLiteral("配方"),       // 20261109 ZJH 这一件装配时的配方名（i18n: skip）
                    QStringLiteral("工位判定")};  // 20261109 ZJH OK / NG——工位对这一件的判定，不是某一项对规格的判定（i18n: skip）
    for (int i = 0; i < d.vecRows.size() && i < lay.vecWidth.size(); ++i) {   // 20261109 ZJH 逐条统计项
        const vision::CpkItem& it = d.vecRows.at(i).item;                      // 20261109 ZJH 这一条
        const int nWidth = lay.vecWidth.at(i);                                 // 20261109 ZJH 占几列
        for (int k = 0; k < nWidth; ++k) {                                     // 20261109 ZJH 逐列
            QString s = it.displayName();                                      // 20261109 ZJH 项名
            if (nWidth > 1) s += QLatin1Char('#') + QString::number(k + 1);    // 20261109 ZJH 展开的：#1、#2…
            if (!it.strUnit.isEmpty()) s += QStringLiteral(" (") + it.strUnit + QLatin1Char(')');   // 20261109 ZJH 有单位才带（同页上表的写法）
            lst << s;                                                          // 20261109 ZJH 一列
        }
    }
    return lst;   // 20261109 ZJH 交回
}

// 20261109 ZJH 明细的一行：这一件没有某一项的值（工具字段从某时刻起才有、分穴少几个、查询后才加的项）留空
QStringList cpkDetailRow(const CpkExportData& d, const CpkDetailLayout& lay, const CpkPart& p) {
    QStringList lst{QDateTime::fromMSecsSinceEpoch(p.nTsMs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")),   // 20261109 ZJH 时间（同记录导出）
                    p.nPartNo == 0 ? QString() : QString::number(p.nPartNo),   // 20261109 ZJH 件号（0 = 没有）
                    QString::number(p.nRunSeq),                                // 20261109 ZJH 序号
                    d.strStation,                                              // 20261109 ZJH 工位
                    p.strRecipe,                                               // 20261109 ZJH 配方
                    p.bOk ? QStringLiteral("OK") : QStringLiteral("NG")};      // 20261109 ZJH 工位判定
    static const QVector<double> s_vecNone;                                    // 20261109 ZJH 没有值时的空表
    for (int i = 0; i < lay.vecSource.size() && i < lay.vecWidth.size(); ++i) {   // 20261109 ZJH 逐条统计项
        const int nSource = lay.vecSource.at(i);                               // 20261109 ZJH 取第几条
        const QVector<double>& vec = nSource >= 0 && nSource < p.vecValues.size() ? p.vecValues.at(nSource) : s_vecNone;   // 20261109 ZJH 这一件里它的值
        for (int k = 0; k < lay.vecWidth.at(i); ++k) lst << (k < vec.size() ? cpkExportNumber(vec.at(k)) : QString());   // 20261109 ZJH 逐列：有就写、没有留空
    }
    return lst;   // 20261109 ZJH 交回
}

// 20261109 ZJH 一行 CSV：每格过 csvField（引号 / 逗号 / 换行 / 公式注入），逗号连，CRLF 结尾（同记录导出）
QByteArray cpkCsvLine(const QStringList& lstCells) {
    QStringList lst;                                                    // 20261109 ZJH 转义后的格
    lst.reserve(lstCells.size());                                       // 20261109 ZJH 预留
    for (const QString& s : lstCells) lst << foundation::csvField(s);   // 20261109 ZJH 逐格转义（只此一份）
    return (lst.join(QLatin1Char(',')) + QStringLiteral("\r\n")).toUtf8();   // 20261109 ZJH UTF-8
}

// 20261109 ZJH 写两份：两个 QSaveFile 先写满，明细先提交（大、更可能失败），成了再提交汇总——明细没成时汇总也不动，任何时候都不留半截文件
bool cpkWriteExport(const CpkExportData& d, const QString& strSummaryPath, const QString& strDetailPath, const std::atomic_bool& bCancel, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };   // 20261109 ZJH 失败收尾：写原因、交回假
    // 20261109 ZJH 两份路径要不同（同一个文件写两遍会互相覆盖）
    if (strSummaryPath.isEmpty() || strDetailPath.isEmpty() || QFileInfo(strSummaryPath).absoluteFilePath() == QFileInfo(strDetailPath).absoluteFilePath()) {
        return fail(QCoreApplication::translate("quartz::ui::CpkExport", "汇总与明细的文件路径不对"));   // 20261109 ZJH 报错原因上提示行（界面语言；文件内容才固定中文）
    }
    QSaveFile fSum(strSummaryPath);   // 20261109 ZJH 汇总（先写临时文件，提交时才替换目标）
    if (!fSum.open(QIODevice::WriteOnly)) {   // 20261109 ZJH 目录不在 / 没权限
        return fail(QCoreApplication::translate("quartz::ui::CpkExport", "写不了 %1：%2").arg(QDir::toNativeSeparators(strSummaryPath), fSum.errorString()));
    }
    QSaveFile fDet(strDetailPath);    // 20261109 ZJH 明细
    if (!fDet.open(QIODevice::WriteOnly)) {   // 20261109 ZJH 打不开：汇总也作废
        fSum.cancelWriting();                 // 20261109 ZJH 不提交
        return fail(QCoreApplication::translate("quartz::ui::CpkExport", "写不了 %1：%2").arg(QDir::toNativeSeparators(strDetailPath), fDet.errorString()));
    }
    // ---- 汇总：BOM + 表头 + 每项一行 ----
    fSum.write(kUtf8Bom, kUtf8BomLen);                    // 20261109 ZJH BOM
    fSum.write(cpkCsvLine(cpkSummaryHeader()));           // 20261109 ZJH 表头
    for (const CpkExportRow& row : d.vecRows) fSum.write(cpkCsvLine(cpkSummaryRow(d, row)));   // 20261109 ZJH 逐行
    // ---- 明细：BOM + 表头 + 每件一行 ----
    const CpkDetailLayout lay = cpkDetailLayoutOf(d);     // 20261109 ZJH 列布局（分穴展开）
    fDet.write(kUtf8Bom, kUtf8BomLen);                    // 20261109 ZJH BOM
    fDet.write(cpkCsvLine(cpkDetailHeader(d, lay)));      // 20261109 ZJH 表头
    for (int i = 0; i < d.vecParts.size(); ++i) {         // 20261109 ZJH 逐件
        if (i % kCancelCheckEvery == 0 && bCancel.load()) {   // 20261109 ZJH 程序在退出：两份都不提交
            fDet.cancelWriting();                         // 20261109 ZJH 作废
            fSum.cancelWriting();                         // 20261109 ZJH 作废
            return fail(QCoreApplication::translate("quartz::ui::CpkExport", "导出被中断（程序在退出）：没有写任何文件"));
        }
        fDet.write(cpkCsvLine(cpkDetailRow(d, lay, d.vecParts.at(i))));   // 20261109 ZJH 一件
    }
    if (bCancel.load()) {                                 // 20261109 ZJH 写完那一刻才看到取消（件少时循环里没看过）：同样不提交
        fDet.cancelWriting();                             // 20261109 ZJH 作废
        fSum.cancelWriting();                             // 20261109 ZJH 作废
        return fail(QCoreApplication::translate("quartz::ui::CpkExport", "导出被中断（程序在退出）：没有写任何文件"));
    }
    if (!fDet.commit()) {                                 // 20261109 ZJH 明细落不了盘（磁盘满、被占用）：汇总也不落
        const QString strWhy = fDet.errorString();        // 20261109 ZJH 原因
        fSum.cancelWriting();                             // 20261109 ZJH 汇总作废
        return fail(QCoreApplication::translate("quartz::ui::CpkExport", "写 %1 失败：%2（两份都没写）").arg(QDir::toNativeSeparators(strDetailPath), strWhy));
    }
    if (!fSum.commit()) {                                 // 20261109 ZJH 明细已落、汇总落不了（少见）：说清楚哪份成了
        return fail(QCoreApplication::translate("quartz::ui::CpkExport", "明细已写成（%1），汇总没写成：%2").arg(QDir::toNativeSeparators(strDetailPath), fSum.errorString()));
    }
    return true;   // 20261109 ZJH 两份都成了
}

}   // namespace quartz::ui
