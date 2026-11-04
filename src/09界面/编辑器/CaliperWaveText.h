#pragma once
// ============================================================================
// 20261104 ZJH P3c（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「卡尺」，原型 drawWave 的标题与 caliperReads）：
// 卡尺工具页上两处文字的拼法——纯函数（QCoreApplication 里测，见 TestCaliperWaveText.cpp），部件与编辑器只拿它去摆：
//   ① 波形顶上一行标题：「工具名 · 找边方法 · 平滑 σ（自动档换成信噪比门槛）· 阈值（阈值档才有）· 量到的值（带单位；没量到写原因第一行）」，
//      参数取此刻的有效值（改了当场变，不等重算）、量到的值取最近一次试跑；
//   ② 图下读数末尾的两项说明：可选的边几条（波形上能选的峰）、位置跟着谁走（「跟随：X」，同标题条那一句的口径）
// ============================================================================
#include "ParamSet.h"
#include "ToolWorkspaceRows.h"   // WsReadoutNote

#include <QString>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

// 20261104 ZJH 标题行的输入
struct CaliperTitleIn {
    QString strNode;        // 20261104 ZJH 工具名（草稿名）
    int nInst = -1;         // 20261104 ZJH 逐个检测里画的是第几个（0 起；-1 = 不是逐个的）
    abi::ParamSet params;   // 20261104 ZJH 此刻的有效参数（规格缺省已补齐）：method / sigma / threshold / minSnr / mode
    QString strValue;       // 20261104 ZJH 量到的值（与图下读数同一个写法 scalarPreview；没量到 = 「—」或空）
    QString strUnit;        // 20261104 ZJH 量测值的单位（字段描述原样，卡尺是 px；空 = 不写单位）
    QString strWhy;         // 20261104 ZJH 这一轮没量到的原因（节点这一轮的错误串，取第一行；空 = 只写「没量到」）
};

// 20261104 ZJH ① 波形顶上一行标题（口径见文件头）
QString caliperWaveTitle(const CaliperTitleIn& in);

// 20261104 ZJH 波形上能选的峰有几个（峰表里 sel 为真的个数：自动档 = 能选中、阈值档 = 过阈值且极性对）；没有波形（空 / 只有一句提示）= -1
int caliperSelectableEdges(const QVariantMap& mapWave);

// 20261104 ZJH ② 图下读数末尾的两项说明：edges（可选的边几条；nSelectable < 0 写「—」）、follow（strFollowBase 非空「跟随：X」，空「不跟随」）
QVector<WsReadoutNote> caliperReadoutNotes(int nSelectable, const QString& strFollowBase);

}  // namespace quartz::ui
