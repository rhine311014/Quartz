// 20260907 ZJH SM Task 10：评测结果落地——单帧记录、按用例/引擎汇总统计、CSV/Markdown/JSON 三种报告输出、门槛判定
#pragma once
#include "EvalConfig.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <limits>

namespace quartz::app::eval {

// 20260907 ZJH 一次匹配的完整记录：一行 = 一张图在一个引擎下跑一次的结果 + 真值。双精度成员缺省 NaN
// （dScore/dTimeMs 例外缺省 0——它们不是"真值 vs 实测"这类误差量，NaN 没有意义，未采到就是 0）
struct EvalRow {
    QString strCase, strEngine, strImage, strKind;   // strKind: natural | synthetic | negative
    double  dTruthRow = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 真值行坐标（只有合成样本有）
    double  dTruthCol = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 真值列坐标
    double  dTruthAngle = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 真值角度（度）
    double  dTruthScale = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 真值缩放
    double  dRow = std::numeric_limits<double>::quiet_NaN();         // 20261031 ZJH 实测行坐标
    double  dCol = std::numeric_limits<double>::quiet_NaN();         // 20261031 ZJH 实测列坐标
    double  dAngle = std::numeric_limits<double>::quiet_NaN();       // 20261031 ZJH 实测角度（度）
    double  dScaleRow = std::numeric_limits<double>::quiet_NaN();    // 20261031 ZJH 实测行向缩放
    double  dScaleCol = std::numeric_limits<double>::quiet_NaN();    // 20261031 ZJH 实测列向缩放
    double  dScore = 0;      // 20261031 ZJH 匹配分数，未命中为 0
    double  dClutter = std::numeric_limits<double>::quiet_NaN();   // 匹配到的杂波圆重叠得分（无杂波场景无意义，缺省 NaN）
    int     nCount = 0;      // 该次匹配返回的候选数（多目标场景）
    bool    bFound = false;  // 20261031 ZJH 真 = 找到了目标
    double  dTimeMs = 0;     // 20261031 ZJH 这一次查找的耗时（毫秒）
    // 20260908 ZJH SM 后续波 W1-4：这一次 find() 本身报错了（引擎返回 false，不是「跑通了但没找到」）。
    // 出错那一次的 dTimeMs 不代表真实查找耗时——多半是异常处理提前返回的一个极小值，混进 mean/P95 会把
    // 耗时统计整体拉低、看上去"更快了"。summarize 因此**只统计 !bError 的行的耗时**；检出率的分母不变：
    // 出错仍然算「这个正样本没找到」，报错次数另有 EvalSummary::nErrors 单独计
    bool    bError = false;

    double errPos() const;       // hypot(dRow-dTruthRow, dCol-dTruthCol)
    double errAngleDeg() const;  // 角度差折到 [-180,180] 后取绝对值
    double errScale() const;     // |dScaleRow - dTruthScale|（各向同性时 dScaleRow==dScaleCol；只用行向避免另一侧未填时被 NaN 污染）
};

// 20260907 ZJH 一个 (case, engine) 组合的汇总统计。误差类统计只看 kind=="synthetic" 且 bFound 的行——
// 只有合成样本才有解析真值，natural/negative 没有真值可比；耗时统计不筛选，覆盖全部行
// 20260908 ZJH SM 后续波 W1-4（上一句的订正）：耗时统计现在筛掉 bError 的行——出错那一次的耗时不是查找耗时。
// 其余口径不变：正/负样本计数、检出率/误检率的分母都仍然覆盖全部行（含出错的）
struct EvalSummary {
    QString strCase, strEngine;  // 20261031 ZJH 这份汇总属于哪个用例、哪条引擎
    int     nPositives = 0, nFound = 0, nNegatives = 0, nFalsePos = 0;  // 20261031 ZJH 正样本数、其中找到的数、负样本数、误检数
    int     nErrors = 0;   // 20260908 ZJH SM 后续波 W1-4：bError 的行数（耗时统计已把它们剔除，报表要能看见剔了几个）
    double  dDetectRate = 0, dFalsePosRate = 0;  // 20261031 ZJH 检出率与误检率
    double  dPosMean = 0, dPos3Sigma = 0, dPosMax = 0;                  // 20261031 ZJH 位置误差的均值、3σ、最大值（像素）
    double  dAngMean = 0, dAng3Sigma = 0, dAngMax = 0;                  // 20261031 ZJH 角度误差的均值、3σ、最大值（度）
    double  dScaleMean = 0, dScale3Sigma = 0;    // 20261031 ZJH 缩放误差的均值与 3σ
    double  dTimeMean = 0, dTimeP95 = 0;         // 20261031 ZJH 耗时的均值与 P95（毫秒）
};

// 20260907 ZJH 纯函数：给定同一 (case, engine) 的全部行，算出一份汇总。3σ = 3×总体标准差（分母 n，不是 n-1）；
// P95 = 最近秩（排序后取第 ceil(0.95·n) 个，1 起计数）
EvalSummary summarize(const QString& strCase, const QString& strEngine, const QVector<EvalRow>& rows);

// 20260907 ZJH CSV：20 列，逗号分隔；NaN 一律写空字符串（不是字面 "nan"，避免下游表格软件按文本处理列）
// 20260908 ZJH 列数订正：终审 M2 补 errScale 后是 21 列，SM 后续波 W1-4 再补末列 error（0/1）后是 22 列
QString csvHeader();
QString csvLine(const EvalRow& r);  // 20261031 ZJH 一行记录转成一行 CSV（不带换行）

// 20260907 ZJH 一张 Markdown 表（每个 EvalSummary 一行）+ 门槛行（lstGateLines 原样逐行追加，由调用方决定文案）
QString summaryMarkdown(const QVector<EvalSummary>& vec, const QStringList& lstGateLines);

// 20260907 ZJH 单个汇总转 JSON 对象，供 Task 12 的 CLI 落 eval_out/summary.json
QJsonObject summaryJson(const EvalSummary& s);

// 20260907 ZJH g.bSet 为假表示配置未写门槛，恒真放行；为真时逐条比较，失败项（含实测值与门槛值）追加进 *pFailures
bool gatePass(const EvalSummary& s, const EvalGates& g, QStringList* pFailures);

// 20260908 ZJH SM 后续波 W2-0（W1 评审的 Important）：「通用不劣于经典」的三条比较（spec §7.3 的无条件门槛）
// 从 EvalRunner::run 的主循环里抽到这里，与 gatePass 并列成为纯函数——原先内联在主循环中，只有跑完整份评测
// 才走得到，边界（恰好差 1 个样本、3σ 恰好落在 ×1.05+0.01 上）根本没法单测。三条判据与容差口径（裁定 W1-1）：
//   ① 检出率：generic < classic − 1/classic.nPositives 才算劣（分母 0 时容差取 0）
//   ② 误检率：generic > classic + 1/classic.nNegatives 才算劣；classic.nNegatives == 0 时**整条跳过**
//   ③ 位置 3σ：generic > classic × 1.05 + 0.01 才算劣；任一侧非有限（inf/NaN）时**整条跳过**
// 容差一律用**经典侧**的样本数算（两条引擎跑同一批图，样本数必然相等，取基线侧读起来就是「相对基线放一个样本」）。
// 未过项的文案含「实测 / 基线 / 容差」三个数（4 位小数）追加进 *pFailures，**不带用例名前缀**——与 gatePass 同款，
// 由调用方统一加，这个函数不需要知道自己在给哪个用例做比较。全部通过返回 true；pFailures 可为 nullptr
bool compareToClassic(const EvalSummary& generic, const EvalSummary& classic, QStringList* pFailures);

}   // namespace quartz::app::eval
