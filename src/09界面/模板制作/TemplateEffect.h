#pragma once
// ============================================================================
// 20261026 ZJH P2-t2（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md §1 t2，D-p「效果画在图上」）：
// 模板页图下沿那一条「效果条」的内容——分数条（黄线 = 最低分数）、角度刻度（蓝带 = 查找范围、针 = 这一件）、一行信息（版本 / 点数 / 金字塔 / 耗时）
// 与一句结论（找到 · 分数 x ≥ 最低 y / 没找到：最高 x < 最低 y / 没跑成：原因）。
//
// 纯逻辑：评估结果 + 查找期参数 + 训练摘要 → 要画的数；画由 TemplateEffectBar 做（它只照这里的数摆位置）
// ============================================================================
#include "BacktestJudge.h"   // EvalOutcome（线上版本在这张图上的结果）

#include <QJsonObject>
#include <QString>

namespace quartz::ui {

// 20261026 ZJH 效果条要画的东西
struct TemplateEffect {
    bool    bShown = false;        // 有东西可画（评估跑过；没跑成也画，写原因）
    bool    bRan = false;          // 跑成了
    bool    bFound = false;        // 找到了（评估自己的结论：分数 ≥ 判定线）
    double  dScore = 0.0;          // 分数（0..1）
    double  dMinScore = 0.0;       // 判定线（黄线）：评估时判「找到」的门限 = 最低分数与相似度取大的那个（评审 I4）
    bool    bHasAngle = false;     // 有这一件的角度（找到了才有）
    double  dAngleDeg = 0.0;       // 这一件的角度（针）
    bool    bAngleOutside = false;  // 20261102 ZJH 第 1 刀 A5：针是全角度再找一次找到的、落在蓝带外（画红针，结论点名角度与查找范围）
    double  dBandLowDeg = 0.0;     // 查找范围下沿（蓝带）
    double  dBandHighDeg = 0.0;    // 查找范围上沿
    bool    bHasBand = false;      // 20261102 ZJH 有查找范围（没有角度窗：不画蓝带）
    double  dScaleHalfDeg = 10.0;  // 刻度半宽（刻度画 −半宽..+半宽，盖住蓝带与针、至少 ±10°）
    QString strVerdict;            // 一句结论
    QString strInfo;               // 版本 / 点数 / 金字塔 / 耗时
    bool    bWorse = false;        // 20261026 ZJH P2-t3：线上这一版是「变差也照用」换上的（标红）
    QString strWorse;              // 20261026 ZJH P2-t3：差在哪（结论后面接着写）
    bool    bMultiMatch = false;   // 20261106 ZJH 现场简化 P1b：图上还有别处也过门限（结论接一句提醒、标警告色）
};

// 20261026 ZJH 算效果条。dMinScore 是评估结果没带门限时的后备；dAngleStartDeg / dAngleExtentDeg 是查找期角度窗（度；NaN = 没有角度窗）；
// nVersion 线上版本（0 = 未登记）；modelJson 训练摘要（空 = 没有）
TemplateEffect templateEffectOf(const EvalOutcome& eval, double dMinScore, double dAngleStartDeg, double dAngleExtentDeg, int nVersion,
                                const QJsonObject& modelJson);

// 20261026 ZJH P2-t3：线上这一版是变差也照用换上的——标红、结论后接「比调之前差：…」（strWorse 空 = 不差）
void markEffectWorse(TemplateEffect* pE, const QString& strWorse);
// 20261106 ZJH 现场简化 P1b：图上还有别处也过门限（vecScores 是那几处的分数；空 = 没有）——标 bMultiMatch、结论后接一句提醒
void markEffectMulti(TemplateEffect* pE, const QVector<double>& vecScores);
// 20261111 ZJH 用户 11-11：节点要找多个（查找个数 ≠ 1）时，结论后接「找到 N 个（查找个数 M / 全部）」；nFound = 过门限的个数，nWanted = 节点的查找个数（0 = 全部）；
// 没有找到的实例（nFound ≤ 0）不接
void markEffectFound(TemplateEffect* pE, int nFound, int nWanted);

// 20261026 ZJH 角度在刻度上的位置（0 = 左端 −半宽，1 = 右端 +半宽；钳进 [0, 1]）
double effectAngleFrac(const TemplateEffect& e, double dDeg);

}   // namespace quartz::ui
