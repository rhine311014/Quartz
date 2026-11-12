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
#include <QHash>   // 20261111 ZJH S2 修：EvalOutcome::mapCavity
#include <QJsonObject>
#include <cmath>    // 20261112 ZJH P1b：autoAngleDeg 的 std::isfinite / std::abs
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
    // 20261112 ZJH 这一件的角度（度）：评估器按多实例分数列表认出分数最高的那个实例，位置与角度都取它（同一个实例）；认不出就是节点标量里的第一个；没有为 NaN
    double     dAngleDeg = std::numeric_limits<double>::quiet_NaN();
    // 20261112 ZJH 这张图上所有找到的实例里最大的 |角|（度；穴位模式只含归了穴的实例；没有逐实例角度列 = NaN，取 autoAngleDeg() 回退到 |dAngleDeg|）。
    // 回测写进产线的自动角度范围用它：多实例 / 穴位时件有正有反，范围必须盖住全部，不能只看显示用的那一个实例
    double     dMaxAbsAngleDeg = std::numeric_limits<double>::quiet_NaN();
    // 20261112 ZJH 多找那一次（看别处还有没有同款件）发不出：不知道别处有没有——模板页的红框不跟着找到的位置平移
    bool       bMultiFailed = false;
    // 20261112 ZJH 回测写自动角度范围用的「这张图上的角」：有逐实例角度列就是所有实例里最大的 |角|，没有就退回显示用那一个的 |角|；都没有 NaN
    double autoAngleDeg() const {
        if (std::isfinite(dMaxAbsAngleDeg)) return dMaxAbsAngleDeg;                        // 有逐实例角度列
        return std::isfinite(dAngleDeg) ? std::abs(dAngleDeg) : std::numeric_limits<double>::quiet_NaN();   // 退回显示用的那一个
    }
    int        nCount = 0;       // 20261026 ZJH P2-t2：找到几个
    qint64     nUs = 0;          // 20261026 ZJH P2-t2：目标节点这一跑的耗时（微秒；评估时下限放宽过，比产线慢）
    double     dThreshold = 0.0;  // 20261026 ZJH P2-t2 评审 I4：这次判「找到」用的门限（最低分数与相似度取大的那个）
    // 20261102 ZJH 第 1 刀 A5：线上那一次没找到时，模板页在后台把角度窗放到整圈再找一次（只为说清「是不是转到查找范围外了」）
    bool       bWidePending = false;   // 20261102 ZJH 全角度那一次已发出、还没回来
    bool       bWideRan = false;       // 20261102 ZJH 全角度那一次跑成了
    bool       bWideFound = false;     // 20261102 ZJH 全角度那一次找到了（同一个门限）
    double     dWideAngleDeg = std::numeric_limits<double>::quiet_NaN();   // 20261102 ZJH 全角度那一次找到的角度（度；没有为 NaN）
    QString    strError;         // 没跑成的原因
    // 20261106 ZJH 现场简化 P1b（AlignSim 双目标：两个一模一样的方框，整图只报一个、报哪个随机）：一个实例的位置与分数
    struct Instance {
        double dRow = 0.0;     // 行（像素）
        double dCol = 0.0;     // 列（像素）
        double dScore = 0.0;   // 分数
    };
    QVector<Instance> vecInstances;   // 这一次找到的各实例，按分数从高到低（EvalTarget::nCollectInstances > 0 才收）
    QVector<Instance> vecOthers;      // 除最高那个以外也过门限的实例（多找的那一次回来后写进线上那次的结果）
    // 20261111 ZJH 用户 11-11：节点的查找个数 ≠ 1（要的就是多个）时，这一次过门限的实例（含最高那个，按分数从高到低）——是「预期内的多个结果」，
    // 与 vecOthers（只找 1 个时「别处也能匹配」的警告）语义不同；查找个数 = 1 时为空
    QVector<Instance> vecFound;
    bool       bMultiPending = false; // 多找的那一次已发出、还没回来
    RecordView view;             // 那一轮的显示数据（叠加、检查项）
    // 20261105 ZJH P6-2 几何定位读到的位置（像素：x = 列、y = 行；没读到为 NaN）
    double     dX = std::numeric_limits<double>::quiet_NaN();
    double     dY = std::numeric_limits<double>::quiet_NaN();
    // 20261110 ZJH Mark 工具链走查：目标节点这一跑看到的输入基准（位姿六元组；上游没定到 = 六个 NaN；没记 = 空）——
    // 模板页据此把跟基准走的链上工具的框在参考系与这一帧之间换算
    QVariantList lstInputBase;
    // 20261110 ZJH 用户 11-10「没有卡尺曲线图，检测工位是有的」：目标节点这一跑的曲线数据（没有 = 空）——
    // wave（卡尺波形，一张表）/ profile、profileLen、edgePos、edgeAmp（拟合直线等的幅值曲线，各一列数），键同结果表字段
    QVariantMap mapChart;
    // 20261111 ZJH S2 修（评审重要 1）：目标节点这一跑的穴位结果（键同结果表字段：cavityFilled = 各穴有料、outside = 穴位外的件数；不是穴位模式 = 空）——
    // 模板页的「穴位」区据此出核对结论（文案仍出自 cavityVerifyText），大图上的穴位圈本来就在 view 的叠加里
    QHash<QString, QVariantList> mapCavity;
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
    double  dNewAngleDeg = std::numeric_limits<double>::quiet_NaN();   // 20261026 ZJH P2-t3：候选在这张上的角度（实拍定角度范围用）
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
    // 20261026 ZJH P2-t3（裁定 P2t-5）：变差 = 线上找到、候选没找到（退步），或线上找到的那些上候选最低分比线上掉超过 0.1。
    // bPass 是严格判（不变差才过：生产态的门）；bApplicable = 模型本身成立（训练图上找得到、没被停）——调机态变差也照用、标红
    bool        bWorse = false;       // 比线上差
    bool        bApplicable = false;  // 能用（调机态照用的条件）
    QString     strWorse;             // 差在哪（「最低分 0.82 → 0.69」「少找到 2 张」）
    double      dOldMin = 0.0;        // 线上找到的那些里线上的最低分
    double      dNewMinOnOld = 0.0;   // 同一批里候选的最低分
    QJsonObject toJson() const;     // 20261011 ZJH 写进版本清单的摘要
};

// 20261026 ZJH P2-t3：最低分允许掉多少（超过算变差）
inline constexpr double kBacktestMinDrop = 0.10;
// 20261011 ZJH 判
BacktestResult judgeBacktest(const BacktestInputs& in);
// 20261011 ZJH 训练图上都找不到时的原因（按序：框太小 / 掩模盖住中心 / 掩模几乎盖满 / 框里没东西）
QString explainTrainFailure(const QVariantMap& roi, bool bHasMask, const HalconCpp::HRegion& hoMask, const QString& strWhat);

}   // namespace quartz::ui
