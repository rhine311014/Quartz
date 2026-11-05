#pragma once
// ============================================================================
// 20261026 ZJH P2-t1（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md 裁定 P2t-1 / P2t-2）：
// 模板页右栏「建模参数」的行表——一行 = 名称 | 值 | ☑自动 | 自动值（依据）。
//
// 「0 = 自动」的键（金字塔层数、对比度三个、平滑、最小段长、最短轮廓、幅值和…）原来只显示原始的 0，现场看不到自动成了多少。
// 训练时算子把实际用的值写进 `<stem>.model.json`（P2t-2 补了最短轮廓 / 幅值和 / 角步 / 点数 / 耗时），本层把它读回来配到行上：
// 勾着自动 = 方案里写 0（口径不变、老方案逐字节不变）；取消勾 = 写算法这次实际用的值（没训练过写规格缺省）。
//
// 纯逻辑，不依赖任何 QWidget（单元测试进程只有 QCoreApplication）；编辑器怎么摆由 TemplatePage 按行的规格决定
// ============================================================================
#include "ParamSpec.h"   // abi::ParamSpec（行的编辑器按类型摆）

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

// 20261026 ZJH 一行建模参数
struct TplParamRow {
    QString        strKey;               // 参数键
    abi::ParamSpec spec;                 // 规格（名称、类型、上下界、档位）
    QVariant       varValue;             // 此刻的值（草稿里改过的优先，否则线上）
    bool           bAutoCapable = false;  // 有「0 = 自动」这一档
    bool           bAuto = false;        // 此刻是自动（值为 0）
    QString        strAutoValue;         // 自动成了多少（线上是自动、这份模型读得回时才有；手填训出来的值不是「自动值」）
    QString        strBasis;             // 自动值的依据（人话）
    QVariant       varManual;            // 取消勾时写的值（线上手填 = 线上值；线上自动 = 读回的实际值；读不回 / 读回 0 用规格缺省或保底值）
    bool           bAdvanced = false;    // 专家 / 隐藏档：缺省折叠在「高级」里
    bool           bDrafted = false;     // 草稿里改过（还没训练）
};

// 20261026 ZJH 行表：lstKeys 是右栏要列的建模键（TemplatePageController::modelSummaryKeys），online 线上值、drafted 草稿值、
// modelJson 是这份模型的训练摘要（空对象 = 没训练过 / 读不到）。评审 I2：依赖键（只在某模式下起作用：从轮廓的几项、缩放范围）按有效值过滤，
// 负区域的两项只在线上有负区域文件时列
QVector<TplParamRow> templateParamRows(const QString& strToolType, const QVector<abi::ParamSpec>& specs, const QStringList& lstKeys,
                                       const QVariantMap& online, const QVariantMap& drafted, const QJsonObject& modelJson);

// 20261026 ZJH 勾上 / 取消勾「自动」时要写的值：勾上写 0；取消勾写 row.varManual
QVariant autoToggleValue(const TplParamRow& row, bool bAuto);

// 20261026 ZJH 场景（P2t-9）：「纹理模板」「从轮廓」「常规」——按读回的 textureMode 与建模来源；没训练过空串
QString templateSceneText(const QVariantMap& model, const QJsonObject& modelJson);

}   // namespace quartz::ui
