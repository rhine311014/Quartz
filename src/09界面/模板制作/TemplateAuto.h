#pragma once
// ============================================================================
// 20261026 ZJH P2-t3（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md 裁定 P2t-3 / P2t-4）：
// 查找期两个「自动」（最低分数、角度范围）按实拍定值，加上模板页的告警带建议。
//
// 实拍 = 回测那一批最近生产图（不用标注、不进训练）。最低分数 = 最弱的真实实例 − 0.05，钳 [0.30, 0.80]——「真实实例」认线上或候选
// 在当前门限下找到过的那几张（缺省存图只存 NG，NG 图里可能根本没有件，候选在空图上的低分误匹配不算进来）；只有训练图时按训练图分数。
// 角度 = 对称：半宽 = max(10°, 实拍最大 |角| + 5°)（Q9：原缺省 0 起、范围 5 只查正方向）。
// 纯逻辑；标志存节点附加键 tplAuto（不进规格），写法由控制器做
// ============================================================================
#include "BacktestJudge.h"   // BacktestInputs（回测收集的训练图与样本结果）

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace quartz::ui {

inline constexpr double kAutoScoreMargin = 0.05;   // 20261026 ZJH 最弱实例往下留的余量
inline constexpr double kAutoScoreFloor = 0.30;    // 20261026 ZJH 自动最低分数的托底
inline constexpr double kAutoScoreCeil = 0.80;     // 20261026 ZJH 自动最低分数的封顶
inline constexpr double kAutoAngleMarginDeg = 5.0;  // 20261026 ZJH 实拍最大角往外留的余量（度）
inline constexpr double kAutoAngleMinHalfDeg = 10.0;   // 20261026 ZJH 角度半宽至少（单图 ±10°）

// 20261026 ZJH 节点附加键里的自动标志名
inline constexpr const char* kTplAutoKey = "tplAuto";
inline constexpr const char* kTplAutoScore = "minScore";  // 20261031 ZJH 附加键里「最低分数按实拍定」的标志名
inline constexpr const char* kTplAutoAngle = "angle";     // 20261031 ZJH 附加键里「角度范围按实拍定」的标志名（起始角与范围共用一个）

// 20261026 ZJH 按实拍定出的值
struct TemplateAutoValues {
    bool    bScore = false;        // 定出了最低分数（训练图跑成了）
    double  dMinScore = 0.0;       // 最低分数
    QString strScoreBasis;         // 依据（「最弱 0.71（12 张）− 0.05」）
    bool    bAngle = false;        // 定出了角度范围
    double  dAngleStart = 0.0;     // 起始角（度）
    double  dAngleExtent = 0.0;    // 角度范围（度）
    QString strAngleBasis;         // 依据（「实拍最大 3.2°，留 5°」）
};

// 20261026 ZJH 查找期键 → 它归哪个自动标志（minScore → kTplAutoScore；angleStart / angleExtent → kTplAutoAngle；别的空串）
QString tplAutoFlagOf(const QString& strLiveKey);

// 20261026 ZJH 从回测输入里定（候选在训练图与样本上的分数 / 角度）
TemplateAutoValues templateAutoValues(const BacktestInputs& in);

// 20261026 ZJH 告警带建议（D-o）：单图、金字塔比自动少、对比度偏高（点太少）、角度只查正方向。model 是建模键（线上 + 草稿）、live 查找期键、
// modelJson 训练摘要、nRecent 最近生产图张数（0 = 只有训练图）
QStringList templateWarnings(const QString& strToolType, const QVariantMap& model, const QVariantMap& live, const QJsonObject& modelJson, int nRecent);

// 20261026 ZJH 金字塔层数的「自动」公式（同 ShapeMatchTool：clamp(floor(log2(短边 / 16)), 3, 6)）；框不对交回 0
int autoPyramidLevels(const QVariantMap& modelRoi);

}   // namespace quartz::ui
