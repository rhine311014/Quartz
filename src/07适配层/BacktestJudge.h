#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T7：回测判据（设计 §6.3，纯函数）。
//
// 为什么不是《机器视觉探索》原文的「20 张全部不低于最小分数」：缺省存图策略只存 NG（StorageConfig.h），NG 图里常常本来就没有
// Mark / 工件，按原文永远通过不了。判据改成同一意图（保护产线）在真实样本上的可执行版本：
//   ① 候选在训练图上必须找得到（不然原因按序：框太小 / 掩模盖住中心 / 掩模几乎盖满 / 框里没东西）；
//   ② 不许退步：线上版本找得到的样本，候选也得找得到；
//   ③ 其余都算通过，摘要如实写「新版本找到 a、旧版本 b」，首次训练、没有样本、被停止各有各的话。
// 读坏的图、线上版本自己跑出错的图不计入（跳过），候选在线上找得到的图上跑出错算退步。
// ============================================================================
#include "RecordView.h"   // RecordView（评估那一轮的显示数据）

#include <HalconCpp.h>
#include <QJsonObject>
#include <limits>   // 20261026 ZJH P2-t2：角度缺省 NaN
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

// 20261011 ZJH 一次评估的结果
struct EvalOutcome {
    bool       bRan = false;     // 跑成了（目标节点没报错）
    bool       bFound = false;   // 分数 ≥ 门限
    double     dScore = 0.0;     // 分数（多实例取最高）
    double     dAngleDeg = std::numeric_limits<double>::quiet_NaN();   // 20261026 ZJH P2-t2：这一件的角度（度；找到第一个的；没有为 NaN）
    int        nCount = 0;       // 20261026 ZJH P2-t2：找到几个
    qint64     nUs = 0;          // 20261026 ZJH P2-t2：目标节点这一跑的耗时（微秒；评估时下限放宽过，比产线慢）
    double     dThreshold = 0.0; // 20261026 ZJH P2-t2 评审 I4：这次判「找到」用的门限（最低分数与相似度取大的那个）
    QString    strError;         // 没跑成的原因
    RecordView view;             // 那一轮的显示数据（叠加、检查项）
};

// 20261011 ZJH 一张样本在线上 / 候选两个版本下的结果
struct BacktestSample {
    QString strPath;              // 样本图（绝对路径）
    bool    bOldRan = false;      // 线上版本跑成了
    bool    bOldFound = false;    // 线上版本找到了
    double  dOld = 0.0;           // 线上版本分数
    bool    bNewRan = false;      // 候选跑成了
    bool    bNewFound = false;    // 候选找到了
    double  dNew = 0.0;           // 候选分数
    QString strError;             // 读图失败 / 跑出错的原因
};

// 20261011 ZJH 判据的输入（回测作业收集好交回）
struct BacktestInputs {
    bool                    bHasOnline = false;   // 有没有线上版本
    double                  dThreshold = 0.0;     // 门限
    EvalOutcome             train;                // 候选跑训练图
    QString                 strTrainLabel;        // 训练图来源
    QVector<BacktestSample> samples;              // 样本
    QVariantMap             roi;                  // 候选模型框
    bool                    bHasMask = false;     // 候选有掩模
    HalconCpp::HRegion      hoMask;               // 候选掩模
    QString                 strWhat;              // 找的是什么（Mark / 工件）
    bool                    bStopped = false;     // 被停止了
    QString                 strSampleNote;        // 20261011 ZJH Q2c 评审 F13：样本的来历（没取到为什么 / 有几张回放图）；说明里照写
};

// 20261011 ZJH 判据的输出
struct BacktestResult {
    bool        bPass = false;      // 通过
    bool        bStopped = false;   // 被停止
    QString     strReason;          // 没通过的原因（一句人话）
    QString     strSummary;         // 摘要（通过与否都有）
    int         nSamples = 0;       // 计入的样本数（跳过的不算）
    int         nSkipped = 0;       // 跳过的样本数
    int         nNewFound = 0;      // 候选找到几张
    int         nOldFound = 0;      // 线上版本找到几张
    double      dMin = 0.0;         // 候选找到的那些里的最低分（没找到任何一张 = 训练图分数）
    double      dMean = 0.0;        // 平均分（同上口径）
    double      dTrainScore = 0.0;  // 候选在训练图上的分数
    QStringList lstRegressed;       // 退步的样本（文件名）
    QJsonObject toJson() const;     // 20261011 ZJH 写进版本清单的摘要
};

// 20261011 ZJH 判
BacktestResult judgeBacktest(const BacktestInputs& in);
// 20261011 ZJH 训练图上都找不到时的原因（按序：框太小 / 掩模盖住中心 / 掩模几乎盖满 / 框里没东西）
QString explainTrainFailure(const QVariantMap& roi, bool bHasMask, const HalconCpp::HRegion& hoMask, const QString& strWhat);

}   // namespace quartz::ui
