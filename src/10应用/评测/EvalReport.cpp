// 20260907 ZJH EvalReport 实现：误差量、汇总统计、CSV/Markdown/JSON 报告、门槛判定，全是纯函数
#include "EvalReport.h"
#include <algorithm>
#include <cmath>

namespace quartz::app::eval {

namespace {

// 20260907 ZJH 总体均值；空集合返回 0（summarize 对空误差样本集就是这个口径：没有可比数据时报 0，不报 NaN，
// 让门槛判定/报表展示不用额外判 NaN）
double meanOf(const QVector<double>& v) {
    if (v.isEmpty()) return 0.0;
    double dSum = 0.0;
    for (double d : v) dSum += d;
    return dSum / static_cast<double>(v.size());
}

// 20260907 ZJH 总体标准差（分母是 n，不是 n-1）；空集合返回 0，与 meanOf 同口径
double popStdDevOf(const QVector<double>& v, double dMean) {
    if (v.isEmpty()) return 0.0;
    double dSumSq = 0.0;
    for (double d : v) dSumSq += (d - dMean) * (d - dMean);
    return std::sqrt(dSumSq / static_cast<double>(v.size()));
}

double maxOf(const QVector<double>& v) {
    double dMax = 0.0;
    for (double d : v) if (d > dMax) dMax = d;
    return dMax;
}

// 20260907 ZJH 最近秩百分位：排序后取第 ceil(p·n) 个（1 起计数）；n==0 返回 0
double nearestRankPercentile(QVector<double> v, double p) {
    if (v.isEmpty()) return 0.0;
    std::sort(v.begin(), v.end());
    const int n = v.size();
    int nIdx = static_cast<int>(std::ceil(p * static_cast<double>(n)));   // 1 起计数的秩
    if (nIdx < 1) nIdx = 1;
    if (nIdx > n) nIdx = n;
    return v[nIdx - 1];
}

// 20260907 ZJH NaN 写空字符串；否则用固定 6 位有效数字，兼顾像素级坐标与角度/得分等小数值
QString fmtNum(double d) {
    if (std::isnan(d)) return QString();
    return QString::number(d, 'g', 10);
}

QString fmtPercent(double dRatio) {
    return QString::number(dRatio * 100.0, 'f', 2) + QStringLiteral("%");
}

QString fmt3(double d) {
    return QString::number(d, 'f', 3);
}

QString fmt2(double d) {
    return QString::number(d, 'f', 2);
}

}   // namespace

double EvalRow::errPos() const {
    return std::hypot(dRow - dTruthRow, dCol - dTruthCol);
}

double EvalRow::errAngleDeg() const {
    double d = dAngle - dTruthAngle;
    // 20260907 ZJH 折到 [-180,180]：角度差可能因为 0/360 边界跨圈，循环折算比 fmod 更直白、不用处理负数取模的符号坑
    while (d > 180.0) d -= 360.0;
    while (d < -180.0) d += 360.0;
    return std::fabs(d);
}

double EvalRow::errScale() const {
    return std::fabs(dScaleRow - dTruthScale);
}

EvalSummary summarize(const QString& strCase, const QString& strEngine, const QVector<EvalRow>& rows) {
    EvalSummary s;
    s.strCase = strCase;
    s.strEngine = strEngine;

    QVector<double> vecPos, vecAng, vecScale, vecTime;
    for (const EvalRow& r : rows) {
        // 20260907 ZJH 正样本 = 不是 negative 的行（natural + synthetic）；negative 是"图里没有目标，
        // 找到了就是误检"，不计入检出率的分母
        const bool bNegative = r.strKind == QStringLiteral("negative");
        if (bNegative) {
            ++s.nNegatives;
            if (r.bFound) ++s.nFalsePos;
        } else {
            ++s.nPositives;
            if (r.bFound) ++s.nFound;
        }
        // 20260907 ZJH 误差类统计只看 synthetic 且 found：只有合成样本有解析真值，没找到的行没有 dRow/dCol
        // 可比（很可能是 NaN 或缺省 0，硬算误差会污染统计）
        if (r.strKind == QStringLiteral("synthetic") && r.bFound) {
            vecPos << r.errPos();
            vecAng << r.errAngleDeg();
            vecScale << r.errScale();
        }
        // 20260907 ZJH 耗时不筛选，覆盖全部行（含未找到/负样本，耗时同样是评测关心的成本）
        // 20260908 ZJH SM 后续波 W1-4：唯一的例外是 find() 报错的那些行——它们的 dTimeMs 是异常路径提前返回的
        // 时间（EvalRunner 干脆记 0），既不是一次完整查找的成本，也不是"更快"，混进来只会把 mean/P95 拉低，
        // 让"评测显示更快了"和"真的更快了"分不开。剔除的行数记进 nErrors，报表上看得见剔了几个
        if (r.bError) ++s.nErrors;
        else vecTime << r.dTimeMs;
    }

    s.dDetectRate = s.nPositives > 0 ? static_cast<double>(s.nFound) / static_cast<double>(s.nPositives) : 0.0;
    s.dFalsePosRate = s.nNegatives > 0 ? static_cast<double>(s.nFalsePos) / static_cast<double>(s.nNegatives) : 0.0;

    const double dPosMean = meanOf(vecPos);
    s.dPosMean = dPosMean;
    s.dPos3Sigma = 3.0 * popStdDevOf(vecPos, dPosMean);
    s.dPosMax = maxOf(vecPos);

    const double dAngMean = meanOf(vecAng);
    s.dAngMean = dAngMean;
    s.dAng3Sigma = 3.0 * popStdDevOf(vecAng, dAngMean);
    s.dAngMax = maxOf(vecAng);

    const double dScaleMean = meanOf(vecScale);
    s.dScaleMean = dScaleMean;
    s.dScale3Sigma = 3.0 * popStdDevOf(vecScale, dScaleMean);

    s.dTimeMean = meanOf(vecTime);
    s.dTimeP95 = nearestRankPercentile(vecTime, 0.95);
    return s;
}

QString csvHeader() {
    // 20260908 ZJH 终审 M2：末尾补 errScale——spec §7.3 明列 `…, errPos, errAngle, errScale` 三列，
    // EvalRow::errScale() 早就实现且参与 summarize 的尺度统计，只有 CSV 这一层漏了，逐行数据没法复核尺度误差
    // 20260908 ZJH SM 后续波 W1-4：末尾再补 error（0/1）——耗时统计已经把出错行剔掉了，逐行数据里必须能看出
    // 哪几行被剔了，否则拿 CSV 自己算一遍 mean 会与 summary 对不上，还以为是统计写错了
    return QStringLiteral("case,engine,image,kind,truthRow,truthCol,truthAngle,truthScale,row,col,angle,scaleRow,scaleCol,score,clutterScore,count,found,timeMs,errPos,errAngle,errScale,error");
}

QString csvLine(const EvalRow& r) {
    QStringList f;
    f << r.strCase << r.strEngine << r.strImage << r.strKind
      << fmtNum(r.dTruthRow) << fmtNum(r.dTruthCol) << fmtNum(r.dTruthAngle) << fmtNum(r.dTruthScale)
      << fmtNum(r.dRow) << fmtNum(r.dCol) << fmtNum(r.dAngle) << fmtNum(r.dScaleRow) << fmtNum(r.dScaleCol)
      << fmtNum(r.dScore) << fmtNum(r.dClutter)
      << QString::number(r.nCount) << (r.bFound ? QStringLiteral("1") : QStringLiteral("0")) << fmtNum(r.dTimeMs)
      // 20260908 ZJH 终审 M2：errScale 与前两列同款走 fmtNum——未命中行的 dScaleRow 是 NaN，errScale() 也是 NaN，写成空单元格
      << fmtNum(r.errPos()) << fmtNum(r.errAngleDeg()) << fmtNum(r.errScale())
      // 20260908 ZJH SM 后续波 W1-4：error 与 found 同款写 0/1 而不是 true/false——表格软件会把 0/1 当数字，
      // 一列求和就是这一批的报错次数
      << (r.bError ? QStringLiteral("1") : QStringLiteral("0"));
    return f.join(QLatin1Char(','));
}

QString summaryMarkdown(const QVector<EvalSummary>& vec, const QStringList& lstGateLines) {
    QStringList lines;
    // 20260908 ZJH SM 后续波 W1-4：末尾加「出错」列——耗时那两个数是**剔掉出错行之后**算的，不把剔了几行
    // 摆在同一行里，读表的人会把一个偏乐观的耗时当成全量成本
    lines << QStringLiteral("| case | engine | 检出率 | 误检率 | 位置 mean/3σ/max | 角度 mean/3σ/max | 尺度 mean/3σ | 耗时 mean/P95 | 出错 |");
    lines << QStringLiteral("|---|---|---|---|---|---|---|---|---|");
    for (const EvalSummary& s : vec) {
        lines << QStringLiteral("| %1 | %2 | %3 | %4 | %5/%6/%7 | %8/%9/%10 | %11/%12 | %13/%14 | %15 |")
                     .arg(s.strCase, s.strEngine, fmtPercent(s.dDetectRate), fmtPercent(s.dFalsePosRate))
                     .arg(fmt3(s.dPosMean), fmt3(s.dPos3Sigma), fmt3(s.dPosMax))
                     .arg(fmt3(s.dAngMean), fmt3(s.dAng3Sigma), fmt3(s.dAngMax))
                     .arg(fmt3(s.dScaleMean), fmt3(s.dScale3Sigma))
                     .arg(fmt2(s.dTimeMean), fmt2(s.dTimeP95))
                     .arg(s.nErrors);   // %15：出错行数；0 是常态，非 0 才需要顺着 CSV 的 error 列去查
    }
    if (!lstGateLines.isEmpty()) {
        lines << QString();   // 表格与门槛行之间空一行，Markdown 渲染不会把门槛行当成表格的一部分
        lines << lstGateLines;
    }
    return lines.join(QLatin1Char('\n'));
}

QJsonObject summaryJson(const EvalSummary& s) {
    QJsonObject o;
    o.insert("case", s.strCase);
    o.insert("engine", s.strEngine);
    o.insert("positives", s.nPositives);
    o.insert("found", s.nFound);
    o.insert("negatives", s.nNegatives);
    o.insert("falsePos", s.nFalsePos);
    o.insert("detectRate", s.dDetectRate);
    o.insert("falsePosRate", s.dFalsePosRate);
    o.insert("posMean", s.dPosMean);
    o.insert("pos3Sigma", s.dPos3Sigma);
    o.insert("posMax", s.dPosMax);
    o.insert("angMean", s.dAngMean);
    o.insert("ang3Sigma", s.dAng3Sigma);
    o.insert("angMax", s.dAngMax);
    o.insert("scaleMean", s.dScaleMean);
    o.insert("scale3Sigma", s.dScale3Sigma);
    o.insert("timeMean", s.dTimeMean);
    o.insert("timeP95", s.dTimeP95);
    o.insert("errors", s.nErrors);   // 20260908 ZJH SM 后续波 W1-4：与 summary.md 的「出错」列同源，机器可读侧也要拿得到
    return o;
}

bool gatePass(const EvalSummary& s, const EvalGates& g, QStringList* pFailures) {
    if (pFailures) pFailures->clear();
    if (!g.bSet) return true;   // 配置未写 gates 段：恒真放行，评测可以先跑数据、后补门槛
    bool bOk = true;
    if (s.dDetectRate < g.dDetectRateMin) {
        bOk = false;
        if (pFailures) *pFailures << QStringLiteral("检出率 %1 低于门槛 %2").arg(fmtPercent(s.dDetectRate), fmtPercent(g.dDetectRateMin));
    }
    if (s.dFalsePosRate > g.dFalsePosRateMax) {
        bOk = false;
        if (pFailures) *pFailures << QStringLiteral("误检率 %1 高于门槛 %2").arg(fmtPercent(s.dFalsePosRate), fmtPercent(g.dFalsePosRateMax));
    }
    if (s.dPos3Sigma > g.dPosErr3SigmaMax) {
        bOk = false;
        if (pFailures) *pFailures << QStringLiteral("位置误差 3σ=%1 高于门槛 %2").arg(fmt3(s.dPos3Sigma), fmt3(g.dPosErr3SigmaMax));
    }
    if (s.dAng3Sigma > g.dAngleErr3SigmaMax) {
        bOk = false;
        if (pFailures) *pFailures << QStringLiteral("角度误差 3σ=%1 高于门槛 %2").arg(fmt3(s.dAng3Sigma), fmt3(g.dAngleErr3SigmaMax));
    }
    return bOk;
}

}   // namespace quartz::app::eval
