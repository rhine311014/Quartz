#pragma once
// 20261014 ZJH Q10c-T4 设备窗口「采集序列」页的纯逻辑（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §6、裁定 Q10c-R11）：
// 从方案取列表行（名字、通道数、图像名、问题）、导入 MERLIC 的 .seq 文件（名字取文件名，重名要调用方确认才覆盖）。
// 同 MERLIC：序列只能改文件 / 导入，界面不编辑；有问题的序列照样导入、列出来点名，装配引用它时装配期拒。不碰任何部件，单测覆盖（TestAcqSequence 系列）
#include "Solution.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::ui {   // 20261014 ZJH 界面层（纯逻辑）

// 20261014 ZJH 列表的一行（一条序列）
struct AcqSequenceRow {
    QString     strName;        // 序列名
    int         nLanes = 0;     // 通道数（读不进时 0）
    QStringList lstImages;      // 图像名（按通道、动作顺序；基本那张空名不会出现在序列里）
    QStringList lstProblems;    // 问题（空 = 可用；读不进也算一条）
};

// 20261014 ZJH 方案里的全部序列（按名字升序）。mapIoLights = 装配好的 IO 设备的光源路数（评审 B-I4：给了才核光源通道上限）
QVector<AcqSequenceRow> acqSequenceRows(const vision::Solution& sol, const QMap<QString, int>& mapIoLights = {});
// 20261014 ZJH 评审 B-I3：现有拍照阶段里引用着这条序列的装配工位（按方案里的顺序）
QStringList acqSequenceUsers(const vision::Solution& sol, const QString& strName);

// 20261014 ZJH 导入的结局
enum class AcqImportResult {
    Ok,       // 写进方案了（置脏、记审计）
    Unchanged,   // 20261014 ZJH 评审 B-I3c：与方案里那份一模一样——不置脏、不记审计（调用方也不必重装）
    Exists,   // 同名已有、没让覆盖：方案不动（调用方问过用户再带 bOverwrite 重来）
    Bad,      // 不是 JSON 对象 / 结构读不进 / 名字空：方案不动，*pErr 点名
};

// 20261014 ZJH 从文件路径取序列名：文件名去掉 .seq / .json（大小写不论）扩展名（评审 B-m7：对话框收 .json，原来名字带着扩展名）
QString acqSequenceNameOfFile(const QString& strPath);

// 20261014 ZJH 导入一份序列文件的内容（原样存进方案 acquisition.sequences.<名字>；读写往返不变样）。
// 结构要读得进（acqSequenceFromJson）；规则问题（设备不在方案等）不拦，导入后照常列出、点名
// 20261014 ZJH 评审 B-m10：strSource = 来源（文件路径），进审计；审计改前 / 改后写通道数与图像名的摘要
AcqImportResult importAcqSequence(vision::Solution* pSol, const QString& strName, const QByteArray& baJson, bool bOverwrite, QString* pErr,
                                  const QString& strSource = QString());   // 20261014 ZJH 来源文件（只进审计；空 = 不写来源）

// 20261014 ZJH 评审 B-I3a：这份文件按 strName 导入之后会有的问题（不动方案、不记审计；被装配工位引用着的序列导入前先核）。
// 读不进（名字空 / 不是 JSON 对象 / 结构读不进）返回假并写 *pErr（与 importAcqSequence 同一句）；读得进返回真，*pProblems = 问题（空 = 可用）
bool acqImportProblems(const vision::Solution& sol, const QString& strName, const QByteArray& baJson, const QMap<QString, int>& mapIoLights,
                       QStringList* pProblems, QString* pErr);   // 20261014 ZJH 问题 / 读不进的原因

}   // namespace quartz::ui
