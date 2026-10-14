#pragma once
// 20261014 ZJH Q10c-T4 设备窗口「采集序列」页的纯逻辑（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §6、裁定 Q10c-R11）：
// 从方案取列表行（名字、通道数、图像名、问题）、导入 MERLIC 的 .seq 文件（名字取文件名，重名要调用方确认才覆盖）。
// 同 MERLIC：序列只能改文件 / 导入，界面不编辑；有问题的序列照样导入、列出来点名，装配引用它时装配期拒。不碰任何部件，单测覆盖（TestAcqSequence 系列）
#include "Solution.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::ui {

// 20261014 ZJH 列表的一行（一条序列）
struct AcqSequenceRow {
    QString     strName;        // 序列名
    int         nLanes = 0;     // 通道数（读不进时 0）
    QStringList lstImages;      // 图像名（按通道、动作顺序；基本那张空名不会出现在序列里）
    QStringList lstProblems;    // 问题（空 = 可用；读不进也算一条）
};

// 20261014 ZJH 方案里的全部序列（按名字升序）
QVector<AcqSequenceRow> acqSequenceRows(const vision::Solution& sol);

// 20261014 ZJH 导入的结局
enum class AcqImportResult {
    Ok,       // 写进方案了（置脏、记审计）
    Exists,   // 同名已有、没让覆盖：方案不动（调用方问过用户再带 bOverwrite 重来）
    Bad,      // 不是 JSON 对象 / 结构读不进 / 名字空：方案不动，*pErr 点名
};

// 20261014 ZJH 从文件路径取序列名：文件名去掉 .seq（大小写不论）扩展名
QString acqSequenceNameOfFile(const QString& strPath);

// 20261014 ZJH 导入一份序列文件的内容（原样存进方案 acquisition.sequences.<名字>；读写往返不变样）。
// 结构要读得进（acqSequenceFromJson）；规则问题（设备不在方案等）不拦，导入后照常列出、点名
AcqImportResult importAcqSequence(vision::Solution* pSol, const QString& strName, const QByteArray& baJson, bool bOverwrite, QString* pErr);

}   // namespace quartz::ui
