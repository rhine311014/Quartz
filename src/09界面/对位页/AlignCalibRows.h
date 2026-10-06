#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-6a：对位窗口「标定」页要显示的行（纯逻辑，不含 QWidget，测试进程里直接跑）。
//
// 规格：08 章 UI-31 / 10 章 S-UI-07（标定结果查看：H、基准、轴位、质量提示）、02 章 §2.3.13（评价表 9 项 + 4 项显示、诊断 5 条）。
// 一个标定槽（c = i + N·e）分四节：参数（步长、求精、图像尺寸）、结果（H 九元、旋转中心 B、基准像点 m、标定轴位 Q、φ、求精增量）、
// 评价（文件里存的；导入的 BV 结果没有就用 12 个存档像点现算）、诊断（现算）。逐条给判定 OK / NG。
// 非有限数（NaN / Inf：评价里算不出的比值、坏数据里的 H）一律显示「—」，不显示 nan，判定按数学库的口径（算不出 = NG）。
// ============================================================================
#include "AlignHooks.h"         // AlignTone：判定语气
#include <QString>              // 行文字
#include <QVector>              // 行表

namespace quartz::align {
struct AlignCalibRecord;   // 20261005 ZJH 一个品种的标定（calib/NNN.json）
struct CalibInfo;          // 20261005 ZJH 一个槽的标定结果
}

namespace quartz::ui {

// 20261005 ZJH 标定页 / 运行页信息表的一行
struct AlignInfoRow {
    QString strItem;                      // 20261005 ZJH 项名（已翻译）
    QString strValue;                     // 20261005 ZJH 值（数字已按位数格式化；非有限数为「—」）
    QString strVerdict;                   // 20261005 ZJH 判定文字（OK / NG；空 = 这一行不判定）
    AlignTone eTone = AlignTone::Normal;  // 20261005 ZJH 判定语气（OK 绿 / NG 红 / 次要灰）
    bool bSection = false;                // 20261005 ZJH 是不是分节标题行（加粗、不带值）
};

// 20261005 ZJH 数字文本：有限数按 nDecimals 位小数，NaN / Inf 显示「—」
QString alignNumberText(double dValue, int nDecimals);
// 20261005 ZJH 槽的标题（位置号从 1 起显示，与 BV 界面一致）：「位置 k」；有扩展时「位置 k（扩展 e）」
QString alignCalibSlotTitle(int nSlot, int nPosNum);
// 20261005 ZJH 一个品种的标定摘要（如「已标定 2 / 2 个槽」；没有文件 / 一个都没标定时说清楚）
QString alignCalibSummary(const quartz::align::AlignCalibRecord* pRec);
// 20261005 ZJH 一个槽的全部行（参数 / 结果 / 评价 / 诊断四节）。槽号越界只返回一行说明
QVector<AlignInfoRow> alignCalibRows(const quartz::align::AlignCalibRecord& rec, int nSlot, int nPosNum);
// 20261005 ZJH 12 个走位像点（P0..P11：u、v，像素 3 位小数）
QVector<AlignInfoRow> alignCalibPointRows(const quartz::align::CalibInfo& info);

}  // namespace quartz::ui
