// 20261005 ZJH BetterVision 对位复刻 P1-6a：对位工位运行状态的表格文字（说明见 AlignStatusRows.h）
#include "AlignStatusRows.h"

#include "AlignCalibRows.h"   // alignNumberText：非有限数显示「—」
#include <QCoreApplication>   // QCoreApplication::translate：表头与状态文字的翻译

namespace quartz::ui {

namespace {

// 20261005 ZJH 造一格
AlignStatusCell cell(const QString& strText, AlignTone eTone = AlignTone::Normal) {
    AlignStatusCell c;      // 20261005 ZJH 结果
    c.strText = strText;    // 20261005 ZJH 文字
    c.eTone = eTone;        // 20261005 ZJH 语气
    return c;               // 20261005 ZJH 返回
}

// 20261005 ZJH 工位列：「WS0 预对位」（没有显示名只写工位名）
QString stationText(const AlignStationStatus& s) {
    if (s.strDisplayName.isEmpty()) {   // 20261005 ZJH 没有显示名
        return s.strWorkstation;        // 20261005 ZJH 只写工位名
    }
    return QStringLiteral("%1 %2").arg(s.strWorkstation, s.strDisplayName);   // 20261005 ZJH 返回 工位名 + 显示名
}

// 20261005 ZJH 指令列：还没收到指令写「—」
AlignStatusCell commandCell(const AlignStationStatus& s) {
    if (s.strLastCommand.isEmpty()) {                      // 20261005 ZJH 开机后还没收到
        return cell(QStringLiteral("—"), AlignTone::Dim);  // 20261005 ZJH 灰色占位
    }
    return cell(s.strLastCommand);   // 20261005 ZJH 指令码原样（FACO 这类是协议码，不翻译）
}

// 20261005 ZJH 结果列：OK / NG + 结果码；没回复结果码写「不回复」
AlignStatusCell resultCell(const AlignStationStatus& s) {
    if (s.strLastCommand.isEmpty()) {                      // 20261005 ZJH 还没有指令
        return cell(QStringLiteral("—"), AlignTone::Dim);  // 20261005 ZJH 灰色占位
    }
    if (!s.bHasResult) {                                   // 20261005 ZJH 未知指令、设计内不回复
        return cell(QCoreApplication::translate("quartz::ui::AlignStatusRows", "不回复"), AlignTone::Warn);   // 20261005 ZJH 琥珀：不回复
    }
    const QString strVerdict = s.bResultOk ? QStringLiteral("OK") : QStringLiteral("NG");   // 20261005 ZJH 判定
    return cell(QStringLiteral("%1 (%2)").arg(strVerdict).arg(s.nResultCode), s.bResultOk ? AlignTone::Ok : AlignTone::Ng);   // 20261005 ZJH 返回 OK (码)
}

// 20261005 ZJH 偏差列：没算出偏差写「—」
AlignStatusCell tripleCell(bool bHas, const AlignAxisTriple& v) {
    if (!bHas) {                                           // 20261005 ZJH 没有偏差
        return cell(QStringLiteral("—"), AlignTone::Dim);  // 20261005 ZJH 灰色占位
    }
    return cell(alignTripleText(v));   // 20261005 ZJH X / Y / D
}

// 20261005 ZJH 整行悬停说明：内部错误、通信细节、指令时间与耗时
QString toolTipOf(const AlignStationStatus& s) {
    QStringList lst;   // 20261005 ZJH 各条
    if (!s.strError.isEmpty()) {   // 20261005 ZJH 内部错误（S-HSK-11：PLC 只拿到成功 / 失败，详细原因在这里）
        lst << QCoreApplication::translate("quartz::ui::AlignStatusRows", "错误：%1").arg(s.strError);   // 20261005 ZJH 收一条
    }
    // 20261007 ZJH P2 收口 M3：装配期告警（配置能装、但某个位置拍照会回失败）逐条列出
    for (const QString& strWarn : s.lstConfigWarnings) {
        lst << QCoreApplication::translate("quartz::ui::AlignStatusRows", "配置告警：%1").arg(strWarn);   // 20261007 ZJH 收一条
    }
    if (!s.strLinkText.isEmpty()) {   // 20261005 ZJH 通信细节
        lst << QCoreApplication::translate("quartz::ui::AlignStatusRows", "通信：%1").arg(s.strLinkText);   // 20261005 ZJH 收一条
    }
    if (s.dtLastCommand.isValid()) {   // 20261005 ZJH 指令时间（时:分:秒.毫秒）
        lst << QCoreApplication::translate("quartz::ui::AlignStatusRows", "指令时间：%1").arg(s.dtLastCommand.toString(QStringLiteral("HH:mm:ss.zzz")));   // 20261005 ZJH 收一条
    }
    return lst.join(QLatin1Char('\n'));   // 20261005 ZJH 返回多行说明
}

}  // namespace

// 20261031 ZJH 偏差三元组排成「X / Y / D」，各保留 4 位小数，非有限数显示「—」
QString alignTripleText(const AlignAxisTriple& v) {
    return QStringLiteral("%1 / %2 / %3").arg(alignNumberText(v.dX, 4), alignNumberText(v.dY, 4), alignNumberText(v.dD, 4));   // 20261005 ZJH 返回 X / Y / D
}

// 20261031 ZJH PLC 通信状态这一格：文字与语气
AlignStatusCell alignLinkCell(AlignLinkState eLink) {
    switch (eLink) {   // 20261005 ZJH 四种状态各自的文字与语气
        case AlignLinkState::Online: return cell(QCoreApplication::translate("quartz::ui::AlignStatusRows", "在线"), AlignTone::Ok);           // 20261005 ZJH 绿
        case AlignLinkState::Connecting: return cell(QCoreApplication::translate("quartz::ui::AlignStatusRows", "正在连"), AlignTone::Warn);   // 20261005 ZJH 琥珀：在重试，不是失败
        case AlignLinkState::Offline: return cell(QCoreApplication::translate("quartz::ui::AlignStatusRows", "断开"), AlignTone::Ng);           // 20261005 ZJH 红
        case AlignLinkState::Unknown: break;                                                                                                  // 20261005 ZJH 落到下面
    }
    return cell(QCoreApplication::translate("quartz::ui::AlignStatusRows", "未知"), AlignTone::Dim);   // 20261005 ZJH 灰
}

// 20261031 ZJH 表头：简表（运行画面面板）六列，完整表（对位窗口运行页）十三列
QStringList alignStatusHeaders(bool bCompact) {
    if (bCompact) {   // 20261005 ZJH 运行画面面板：六列
        // 20261031 ZJH 返回简表六列的表头，列序与下面逐行填格一致
        return {QCoreApplication::translate("quartz::ui::AlignStatusRows", "工位"), QCoreApplication::translate("quartz::ui::AlignStatusRows", "指令"),
                QCoreApplication::translate("quartz::ui::AlignStatusRows", "结果"),
                QCoreApplication::translate("quartz::ui::AlignStatusRows", "产品偏差 P（X / Y / θ）"),
                QCoreApplication::translate("quartz::ui::AlignStatusRows", "轮次"), QCoreApplication::translate("quartz::ui::AlignStatusRows", "通信")};
    }
    // 20261031 ZJH 返回完整表十三列的表头，列序与下面逐行填格一致
    return {QCoreApplication::translate("quartz::ui::AlignStatusRows", "工位"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "引擎"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "品种"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "最近指令"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "结果"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "耗时 ms"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "产品偏差 P"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "平台偏差 C"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "运动量 O"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "目标轴位 A"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "轮次"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "平台位"),
            QCoreApplication::translate("quartz::ui::AlignStatusRows", "通信")};   // 20261005 ZJH 完整表：十三列
}

// 20261031 ZJH 每个工位一行：简表与完整表各按自己的列序填格
QVector<AlignStatusRow> alignStatusRows(const QVector<AlignStationStatus>& vecStatus, bool bCompact) {
    QVector<AlignStatusRow> vecRows;   // 20261005 ZJH 结果
    for (const AlignStationStatus& s : vecStatus) {   // 20261005 ZJH 逐个工位，边界 = 工位数
        AlignStatusRow r;                              // 20261005 ZJH 这一行
        r.strToolTip = toolTipOf(s);                   // 20261005 ZJH 悬停说明
        r.vecCells.push_back(cell(stationText(s)));    // 20261005 ZJH 工位
        if (bCompact) {                                // 20261005 ZJH 简表
            r.vecCells.push_back(commandCell(s));                          // 20261005 ZJH 指令
            r.vecCells.push_back(resultCell(s));                           // 20261005 ZJH 结果
            r.vecCells.push_back(tripleCell(s.bHasOutputs, s.product));    // 20261005 ZJH 产品偏差
            r.vecCells.push_back(cell(QString::number(s.nRound)));         // 20261005 ZJH 轮次
            r.vecCells.push_back(alignLinkCell(s.eLink));                  // 20261005 ZJH 通信
            vecRows.push_back(r);                                          // 20261005 ZJH 收下
            continue;                                                      // 20261005 ZJH 下一个工位
        }
        // 20261031 ZJH 引擎列：在跑绿字「运行」，停着灰字「停止」
        r.vecCells.push_back(s.bEngineRunning ? cell(QCoreApplication::translate("quartz::ui::AlignStatusRows", "运行"), AlignTone::Ok)
                                              : cell(QCoreApplication::translate("quartz::ui::AlignStatusRows", "停止"), AlignTone::Dim));   // 20261005 ZJH 引擎
        // 20261031 ZJH 品种列：内部从 0 编号，显示时加 1 并补成三位，没有品种写灰色「—」
        r.vecCells.push_back(s.nProduct >= 0 ? cell(QStringLiteral("%1").arg(s.nProduct + 1, 3, 10, QLatin1Char('0')))
                                             : cell(QStringLiteral("—"), AlignTone::Dim));   // 20261005 ZJH 品种（NNN，与 BV 目录同口径）
        r.vecCells.push_back(commandCell(s));                                                // 20261005 ZJH 最近指令
        r.vecCells.push_back(resultCell(s));                                                 // 20261005 ZJH 结果
        r.vecCells.push_back(s.dElapsedMs >= 0.0 ? cell(alignNumberText(s.dElapsedMs, 1)) : cell(QStringLiteral("—"), AlignTone::Dim));   // 20261005 ZJH 耗时 1 位小数
        r.vecCells.push_back(tripleCell(s.bHasOutputs, s.product));                          // 20261005 ZJH P
        r.vecCells.push_back(tripleCell(s.bHasOutputs, s.platformDisplay));                  // 20261005 ZJH C
        r.vecCells.push_back(tripleCell(s.bHasOutputs, s.platformMotion));                   // 20261005 ZJH O
        r.vecCells.push_back(tripleCell(s.bHasOutputs, s.axisAbsolute));                    // 20261005 ZJH A
        r.vecCells.push_back(cell(QString::number(s.nRound)));                               // 20261005 ZJH 轮次
        r.vecCells.push_back(tripleCell(s.bHasPlatformPos, s.platformPos));                  // 20261005 ZJH 平台位
        r.vecCells.push_back(alignLinkCell(s.eLink));                                        // 20261005 ZJH 通信
        vecRows.push_back(r);                                                                // 20261005 ZJH 收下
    }
    return vecRows;   // 20261005 ZJH 返回全部行
}

}  // namespace quartz::ui
