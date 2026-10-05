#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-6a：对位工位运行状态的表格文字（纯逻辑，不含 QWidget，测试进程里直接跑）。
//
// 两处共用同一份文字（别各写一套、迟早分叉）：对位窗口「运行」页的完整表、运行画面的对位面板（PanelId::kAlign）的简表。
// 格式按 08 章 UI-17 / 10 章 S-UI-05：耗时 1 位小数 ms；偏差、运动量、轴位 4 位小数；结果 OK 绿 / NG 红。
// 通信「正在连」不能写成失败（退避重试中，正确处置是等，同主从状态条的口径）。
// ============================================================================
#include "AlignHooks.h"   // AlignStationStatus、AlignTone、AlignLinkState
#include <QString>        // 文字
#include <QStringList>    // 表头
#include <QVector>        // 行表

namespace quartz::ui {

// 20261005 ZJH 一格
struct AlignStatusCell {
    QString strText;                      // 20261005 ZJH 显示文字
    AlignTone eTone = AlignTone::Normal;  // 20261005 ZJH 语气（取主题文字色）
};

// 20261005 ZJH 一行（一个 BV 工位）
struct AlignStatusRow {
    QVector<AlignStatusCell> vecCells;   // 20261005 ZJH 各列（与表头一一对应）
    QString strToolTip;                  // 20261005 ZJH 整行的悬停说明（内部错误描述、通信细节、指令时间）
};

// 20261005 ZJH 表头。bCompact：运行画面面板用的简表（工位 / 指令 / 结果 / 产品偏差 P / 轮次 / 通信）
QStringList alignStatusHeaders(bool bCompact);
// 20261005 ZJH 状态 → 行（顺序与输入一致）
QVector<AlignStatusRow> alignStatusRows(const QVector<AlignStationStatus>& vecStatus, bool bCompact);
// 20261005 ZJH 通信状态的文字（在线 / 正在连 / 断开 / 未知）与语气
AlignStatusCell alignLinkCell(AlignLinkState eLink);
// 20261005 ZJH 三个量的文字（X / Y / D 各 4 位小数）
QString alignTripleText(const AlignAxisTriple& v);

}  // namespace quartz::ui
