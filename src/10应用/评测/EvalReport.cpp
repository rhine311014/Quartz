// 20260907 ZJH EvalReport 实现：误差量、汇总统计、CSV/Markdown/JSON 报告、门槛判定，全是纯函数
#include "EvalReport.h"
#include <algorithm>
#include <cmath>

namespace quartz::app::eval {

namespace {

// 20260907 ZJH 总体均值；空集合返回 0（summarize 对空误差样本集就是这个口径：没有可比数据时报 0，不报 NaN，
// 让门槛判定/报表展示不用额外判 NaN）
double meanOf(const QVector<double>& v) {
    if (v.isEmpty()) return 0.0;  // 20261031 ZJH 空集合按约定报 0
    double dSum = 0.0;            // 20261031 ZJH 累加和
    for (double d : v) dSum += d;  // 20261031 ZJH 逐个累加
    return dSum / static_cast<double>(v.size());  // 20261031 ZJH 返回算术平均
}

// 20260907 ZJH 总体标准差（分母是 n，不是 n-1）；空集合返回 0，与 meanOf 同口径
double popStdDevOf(const QVector<double>& v, double dMean) {
    if (v.isEmpty()) return 0.0;  // 20261031 ZJH 空集合按约定报 0
    double dSumSq = 0.0;          // 20261031 ZJH 离差平方和
    for (double d : v) dSumSq += (d - dMean) * (d - dMean);  // 20261031 ZJH 逐个累加与均值之差的平方
    return std::sqrt(dSumSq / static_cast<double>(v.size()));  // 20261031 ZJH 平方和除以 n 再开方
}

// 20261031 ZJH 最大值，空集合返回 0（误差都非负，0 就是下界）
double maxOf(const QVector<double>& v) {
    double dMax = 0.0;  // 20261031 ZJH 从 0 起比
    for (double d : v) if (d > dMax) dMax = d;  // 20261031 ZJH 逐个比出最大值
    return dMax;        // 20261031 ZJH 返回最大值
}

// 20260907 ZJH 最近秩百分位：排序后取第 ceil(p·n) 个（1 起计数）；n==0 返回 0
double nearestRankPercentile(QVector<double> v, double p) {
    if (v.isEmpty()) return 0.0;    // 20261031 ZJH 空集合返回 0
    std::sort(v.begin(), v.end());  // 20261031 ZJH v 是值传入的副本，排序不影响调用方
    const qsizetype n = v.size();   // 20260929 ZJH 样本数；与容器同型
    qsizetype nIdx = static_cast<qsizetype>(std::ceil(p * static_cast<double>(n)));   // 1 起计数的秩
    if (nIdx < 1) nIdx = 1;         // 20261031 ZJH 秩至少为 1
    if (nIdx > n) nIdx = n;         // 20261031 ZJH 秩至多为 n
    return v[nIdx - 1];             // 20261031 ZJH 秩从 1 起，下标要减 1
}

// 20260907 ZJH NaN 写空字符串；否则用固定 6 位有效数字，兼顾像素级坐标与角度/得分等小数值
QString fmtNum(double d) {
    if (std::isnan(d)) return QString();  // 20261031 ZJH NaN 写空单元格
    return QString::number(d, 'g', 10);   // 20261031 ZJH 最多 10 位有效数字
}

// 20261031 ZJH 比值格式化成百分数，保留两位小数
QString fmtPercent(double dRatio) {
    return QString::number(dRatio * 100.0, 'f', 2) + QStringLiteral("%");  // 20261031 ZJH 乘 100 后加百分号
}

// 20261031 ZJH 保留三位小数，用于误差类数值
QString fmt3(double d) {
    return QString::number(d, 'f', 3);  // 20261031 ZJH 定点三位小数
}

// 20261031 ZJH 保留两位小数，用于耗时
QString fmt2(double d) {
    return QString::number(d, 'f', 2);  // 20261031 ZJH 定点两位小数
}

// 20260908 ZJH SM 后续波 W2-0：随「不劣于经典」的比较一起从 EvalRunner.cpp 搬过来（原文照抄，行为不变）。
// 20260908 ZJH SM 后续波 W1-1：门槛未过的文案里要把「实测值 / 基线值 / 容差」三个数并排摆出来，用固定 4 位
// 小数——检出率这类比值差一个样本往往只差千分之几，默认的 'g' 格式会写成 0.444444444 这种一长串，三个数排在
// 一行里根本看不出差多少
QString num4(double d) {
    return QString::number(d, 'f', 4);  // 20261031 ZJH 定点四位小数
}

}   // namespace

// 20261031 ZJH 位置误差：实测点到真值点的欧氏距离（像素）
double EvalRow::errPos() const {
    return std::hypot(dRow - dTruthRow, dCol - dTruthCol);  // 20261031 ZJH 行列差的斜边长
}

// 20261031 ZJH 角度误差：实测与真值之差折到正负 180 度内取绝对值
double EvalRow::errAngleDeg() const {
    double d = dAngle - dTruthAngle;  // 20261031 ZJH 原始角度差（度）
    // 20260907 ZJH 折到 [-180,180]：角度差可能因为 0/360 边界跨圈，循环折算比 fmod 更直白、不用处理负数取模的符号坑
    while (d > 180.0) d -= 360.0;
    while (d < -180.0) d += 360.0;    // 20261031 ZJH 小于负 180 就加一圈
    return std::fabs(d);              // 20261031 ZJH 取绝对值
}

// 20261031 ZJH 缩放误差：行向实测缩放与真值缩放之差的绝对值
double EvalRow::errScale() const {
    return std::fabs(dScaleRow - dTruthScale);  // 20261031 ZJH 只用行向
}

// 20261031 ZJH 汇总一个用例在一条引擎下的全部行：计数、检出率、误差统计、耗时统计
EvalSummary summarize(const QString& strCase, const QString& strEngine, const QVector<EvalRow>& rows) {
    EvalSummary s;  // 20261031 ZJH 汇总结果
    s.strCase = strCase;  // 20261031 ZJH 用例名
    s.strEngine = strEngine;  // 20261031 ZJH 引擎名

    QVector<double> vecPos, vecAng, vecScale, vecTime;  // 20261031 ZJH 位置、角度、缩放误差与耗时的样本集
    // 20261031 ZJH 逐行累计
    for (const EvalRow& r : rows) {
        // 20260907 ZJH 正样本 = 不是 negative 的行（natural + synthetic）；negative 是"图里没有目标，
        // 找到了就是误检"，不计入检出率的分母
        const bool bNegative = r.strKind == QStringLiteral("negative");
        // 20261031 ZJH 负样本：只看有没有误检
        if (bNegative) {
            ++s.nNegatives;  // 20261031 ZJH 负样本数加一
            if (r.bFound) ++s.nFalsePos;  // 20261031 ZJH 负样本上找到了就是误检
        } else {             // 20261031 ZJH 正样本（自然与合成）：看有没有检出
            ++s.nPositives;               // 20261031 ZJH 正样本数加一
            if (r.bFound) ++s.nFound;     // 20261031 ZJH 找到了就计检出
        }
        // 20260907 ZJH 误差类统计只看 synthetic 且 found：只有合成样本有解析真值，没找到的行没有 dRow/dCol
        // 可比（很可能是 NaN 或缺省 0，硬算误差会污染统计）
        if (r.strKind == QStringLiteral("synthetic") && r.bFound) {
            vecPos << r.errPos();  // 20261031 ZJH 位置误差
            vecAng << r.errAngleDeg();  // 20261031 ZJH 角度误差
            vecScale << r.errScale();   // 20261031 ZJH 缩放误差
        }
        // 20260907 ZJH 耗时不筛选，覆盖全部行（含未找到/负样本，耗时同样是评测关心的成本）
        // 20260908 ZJH SM 后续波 W1-4：唯一的例外是 find() 报错的那些行——它们的 dTimeMs 是异常路径提前返回的
        // 时间（EvalRunner 干脆记 0），既不是一次完整查找的成本，也不是"更快"，混进来只会把 mean/P95 拉低，
        // 让"评测显示更快了"和"真的更快了"分不开。剔除的行数记进 nErrors，报表上看得见剔了几个
        if (r.bError) ++s.nErrors;
        else vecTime << r.dTimeMs;  // 20261031 ZJH 没报错的行才计入耗时
    }

    // 20261031 ZJH 检出率 = 找到数除以正样本数，没有正样本时为 0
    s.dDetectRate = s.nPositives > 0 ? static_cast<double>(s.nFound) / static_cast<double>(s.nPositives) : 0.0;
    // 20261031 ZJH 误检率 = 误检数除以负样本数，没有负样本时为 0
    s.dFalsePosRate = s.nNegatives > 0 ? static_cast<double>(s.nFalsePos) / static_cast<double>(s.nNegatives) : 0.0;

    const double dPosMean = meanOf(vecPos);  // 20261031 ZJH 位置误差均值
    s.dPosMean = dPosMean;                   // 20261031 ZJH 写入汇总
    s.dPos3Sigma = 3.0 * popStdDevOf(vecPos, dPosMean);  // 20261031 ZJH 3σ = 3 倍总体标准差
    s.dPosMax = maxOf(vecPos);               // 20261031 ZJH 位置误差最大值

    const double dAngMean = meanOf(vecAng);  // 20261031 ZJH 角度误差均值
    s.dAngMean = dAngMean;                   // 20261031 ZJH 写入汇总
    s.dAng3Sigma = 3.0 * popStdDevOf(vecAng, dAngMean);  // 20261031 ZJH 3σ = 3 倍总体标准差
    s.dAngMax = maxOf(vecAng);               // 20261031 ZJH 角度误差最大值

    const double dScaleMean = meanOf(vecScale);          // 20261031 ZJH 缩放误差均值
    s.dScaleMean = dScaleMean;               // 20261031 ZJH 写入汇总
    s.dScale3Sigma = 3.0 * popStdDevOf(vecScale, dScaleMean);  // 20261031 ZJH 3σ = 3 倍总体标准差

    s.dTimeMean = meanOf(vecTime);           // 20261031 ZJH 耗时均值（已剔除出错行）
    s.dTimeP95 = nearestRankPercentile(vecTime, 0.95);         // 20261031 ZJH 耗时 P95，最近秩法
    return s;  // 20261031 ZJH 返回汇总
}

// 20261031 ZJH 逐行 CSV 的表头，列序与 csvLine 一一对应
QString csvHeader() {
    // 20260908 ZJH 终审 M2：末尾补 errScale——spec §7.3 明列 `…, errPos, errAngle, errScale` 三列，
    // EvalRow::errScale() 早就实现且参与 summarize 的尺度统计，只有 CSV 这一层漏了，逐行数据没法复核尺度误差
    // 20260908 ZJH SM 后续波 W1-4：末尾再补 error（0/1）——耗时统计已经把出错行剔掉了，逐行数据里必须能看出
    // 哪几行被剔了，否则拿 CSV 自己算一遍 mean 会与 summary 对不上，还以为是统计写错了
    return QStringLiteral("case,engine,image,kind,truthRow,truthCol,truthAngle,truthScale,row,col,angle,scaleRow,scaleCol,score,clutterScore,count,found,timeMs,errPos,errAngle,errScale,error");
}

// 20261031 ZJH 一行记录转成一行 CSV，NaN 写空单元格
QString csvLine(const EvalRow& r) {
    QStringList f;  // 20261031 ZJH 各列文字
    // 20261031 ZJH 前四列：用例、引擎、图、样本种类，后面依次是真值、实测、分数与杂波分、计数、是否找到、耗时、三项误差、出错标志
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
    return f.join(QLatin1Char(','));  // 20261031 ZJH 用逗号连成一行
}

// 20261031 ZJH 汇总表转 Markdown：表头、分隔行、每个汇总一行，最后追加门槛行
QString summaryMarkdown(const QVector<EvalSummary>& vec, const QStringList& lstGateLines) {
    QStringList lines;  // 20261031 ZJH Markdown 的各行
    // 20260908 ZJH SM 后续波 W1-4：末尾加「出错」列——耗时那两个数是**剔掉出错行之后**算的，不把剔了几行
    // 摆在同一行里，读表的人会把一个偏乐观的耗时当成全量成本
    lines << QStringLiteral("| case | engine | 检出率 | 误检率 | 位置 mean/3σ/max | 角度 mean/3σ/max | 尺度 mean/3σ | 耗时 mean/P95 | 出错 |");
    lines << QStringLiteral("|---|---|---|---|---|---|---|---|---|");  // 20261031 ZJH Markdown 表格的分隔行
    // 20261031 ZJH 每个汇总一行
    for (const EvalSummary& s : vec) {
        // 20261031 ZJH 依次填用例、引擎、检出率、误检率、位置、角度、尺度、耗时、出错数
        lines << QStringLiteral("| %1 | %2 | %3 | %4 | %5/%6/%7 | %8/%9/%10 | %11/%12 | %13/%14 | %15 |")
                     .arg(s.strCase, s.strEngine, fmtPercent(s.dDetectRate), fmtPercent(s.dFalsePosRate))
                     .arg(fmt3(s.dPosMean), fmt3(s.dPos3Sigma), fmt3(s.dPosMax))
                     .arg(fmt3(s.dAngMean), fmt3(s.dAng3Sigma), fmt3(s.dAngMax))
                     .arg(fmt3(s.dScaleMean), fmt3(s.dScale3Sigma))
                     .arg(fmt2(s.dTimeMean), fmt2(s.dTimeP95))
                     .arg(s.nErrors);   // %15：出错行数；0 是常态，非 0 才需要顺着 CSV 的 error 列去查
    }
    // 20261031 ZJH 有门槛行才追加
    if (!lstGateLines.isEmpty()) {
        lines << QString();   // 表格与门槛行之间空一行，Markdown 渲染不会把门槛行当成表格的一部分
        lines << lstGateLines;  // 20261031 ZJH 门槛行原样追加
    }
    return lines.join(QLatin1Char('\n'));  // 20261031 ZJH 用换行连成整篇
}

// 20261031 ZJH 一份汇总转 JSON 对象，键名与汇总字段一一对应
QJsonObject summaryJson(const EvalSummary& s) {
    QJsonObject o;  // 20261031 ZJH 输出对象
    o.insert("case", s.strCase);  // 20261031 ZJH 用例名
    o.insert("engine", s.strEngine);  // 20261031 ZJH 引擎名
    o.insert("positives", s.nPositives);  // 20261031 ZJH 正样本数
    o.insert("found", s.nFound);          // 20261031 ZJH 找到数
    o.insert("negatives", s.nNegatives);  // 20261031 ZJH 负样本数
    o.insert("falsePos", s.nFalsePos);    // 20261031 ZJH 误检数
    o.insert("detectRate", s.dDetectRate);  // 20261031 ZJH 检出率
    o.insert("falsePosRate", s.dFalsePosRate);  // 20261031 ZJH 误检率
    o.insert("posMean", s.dPosMean);            // 20261031 ZJH 位置误差均值
    o.insert("pos3Sigma", s.dPos3Sigma);        // 20261031 ZJH 位置误差 3σ
    o.insert("posMax", s.dPosMax);              // 20261031 ZJH 位置误差最大值
    o.insert("angMean", s.dAngMean);            // 20261031 ZJH 角度误差均值
    o.insert("ang3Sigma", s.dAng3Sigma);        // 20261031 ZJH 角度误差 3σ
    o.insert("angMax", s.dAngMax);              // 20261031 ZJH 角度误差最大值
    o.insert("scaleMean", s.dScaleMean);        // 20261031 ZJH 缩放误差均值
    o.insert("scale3Sigma", s.dScale3Sigma);    // 20261031 ZJH 缩放误差 3σ
    o.insert("timeMean", s.dTimeMean);          // 20261031 ZJH 耗时均值
    o.insert("timeP95", s.dTimeP95);            // 20261031 ZJH 耗时 P95
    o.insert("errors", s.nErrors);   // 20260908 ZJH SM 后续波 W1-4：与 summary.md 的「出错」列同源，机器可读侧也要拿得到
    return o;                        // 20261031 ZJH 交回 JSON 对象
}

// 20261031 ZJH 按门槛逐条判一份汇总，未过项写进 pFailures，全部通过返回真
bool gatePass(const EvalSummary& s, const EvalGates& g, QStringList* pFailures) {
    if (pFailures) pFailures->clear();  // 20261031 ZJH 先清空未过项列表
    if (!g.bSet) return true;   // 配置未写 gates 段：恒真放行，评测可以先跑数据、后补门槛
    bool bOk = true;            // 20261031 ZJH 先假定全部通过
    // 20261031 ZJH 检出率低于下限
    if (s.dDetectRate < g.dDetectRateMin) {
        bOk = false;            // 20261031 ZJH 记为不通过
        // 20261031 ZJH 写明实测与门槛
        if (pFailures) *pFailures << QStringLiteral("检出率 %1 低于门槛 %2").arg(fmtPercent(s.dDetectRate), fmtPercent(g.dDetectRateMin));
    }
    // 20261031 ZJH 误检率高于上限
    if (s.dFalsePosRate > g.dFalsePosRateMax) {
        bOk = false;  // 20261031 ZJH 记为不通过
        // 20261031 ZJH 写明实测与门槛
        if (pFailures) *pFailures << QStringLiteral("误检率 %1 高于门槛 %2").arg(fmtPercent(s.dFalsePosRate), fmtPercent(g.dFalsePosRateMax));
    }
    // 20261031 ZJH 位置误差 3σ 高于上限
    if (s.dPos3Sigma > g.dPosErr3SigmaMax) {
        bOk = false;  // 20261031 ZJH 记为不通过
        // 20261031 ZJH 写明实测与门槛
        if (pFailures) *pFailures << QStringLiteral("位置误差 3σ=%1 高于门槛 %2").arg(fmt3(s.dPos3Sigma), fmt3(g.dPosErr3SigmaMax));
    }
    // 20261031 ZJH 角度误差 3σ 高于上限
    if (s.dAng3Sigma > g.dAngleErr3SigmaMax) {
        bOk = false;  // 20261031 ZJH 记为不通过
        // 20261031 ZJH 写明实测与门槛
        if (pFailures) *pFailures << QStringLiteral("角度误差 3σ=%1 高于门槛 %2").arg(fmt3(s.dAng3Sigma), fmt3(g.dAngleErr3SigmaMax));
    }
    return bOk;       // 20261031 ZJH 全部通过才为真
}

// 20260908 ZJH SM 后续波 W2-0：实现整段搬自 EvalRunner::run（W1-1 写下的那一版），三条判据、容差公式与文案
// **逐字不变**，只做两处纯搬迁必需的调整：① 文案不再自带用例名前缀（改由调用方拼，与 gatePass 一致）；
// ② 三个 nExit = 2 换成累计 bOk = false，由调用方决定退出码。原注释一并搬来，不在搬迁中丢失判断依据
bool compareToClassic(const EvalSummary& generic, const EvalSummary& classic, QStringList* pFailures) {
    if (pFailures) pFailures->clear();  // 20261031 ZJH 先清空未过项列表
    bool bOk = true;                    // 20261031 ZJH 先假定全部通过
    // 20260907 ZJH 无条件门槛（spec §7.3）：通用不劣于经典。浮点噪声给 5% + 0.01 px 的余量，检出率/误检率不给余量——
    // 这两个是计数比值，同一批样本上两条引擎理应给出完全确定的对比，没有"噪声"这一说
    // 20260908 ZJH SM 后续波 W1-1（上一句的订正，裁定见 docs/验收记录-SM.md §3）：检出率/误检率**也**要给容差，
    // 容差就是「1 个样本」（1/正样本数、1/负样本数）。理由是实测出来的：两条引擎在同一批合成图上仍会有个别样本
    // 一个找到、一个没找到（亚像素细化与金字塔层数的实现差异，落在 minScore 门槛线附近的那一两张图上），把它当
    // 「通用劣于经典」拦下来，拦的是噪声不是回归。容差只放到 1 个样本：差 2 个就一定报——真回归不会只差一个。
    // 代价写明白：1 个样本以内的真实差距会被这条容差藏住；对冲手段是 W1-2 的 seedRounds——样本量翻倍，容差自己减半
    // 20260908 ZJH 容差用经典侧的样本数算：两条引擎跑的是同一批图（合成图在引擎循环之上一次性建好），
    // nPositives/nNegatives 必然相等，取哪一侧都一样，取基线侧是为了读起来就是「相对基线放一个样本」。
    // 分母为 0 时容差取 0：没有样本就没有「一个样本的余量」可言（检出率此时两侧都是 0，本来也不会触发）
    const double dTolDetect = classic.nPositives > 0 ? 1.0 / static_cast<double>(classic.nPositives) : 0.0;
    // 20261031 ZJH 通用检出率比经典低出一个样本以上
    if (generic.dDetectRate < classic.dDetectRate - dTolDetect) {
        bOk = false;  // 20261031 ZJH 记为不通过
        // 20261031 ZJH 写明通用、经典与容差三个数
        if (pFailures) *pFailures << QStringLiteral("通用检出率 %1 低于经典 %2 超出 1 个样本的容差 %3")
                                         .arg(num4(generic.dDetectRate), num4(classic.dDetectRate), num4(dTolDetect));
    }
    // 20260908 ZJH 负样本为 0 时这一条整个不比：误检率两侧都是 summarize 给的 0.0（分母为 0 的约定值），
    // 比出来的「都是 0、没劣化」是个没有信息的恒真判断，还会让人误以为这个用例真的验过误检
    if (classic.nNegatives > 0) {
        // 20261031 ZJH 误检率容差：一个负样本
        const double dTolFalse = 1.0 / static_cast<double>(classic.nNegatives);
        // 20261031 ZJH 通用误检率比经典高出一个样本以上
        if (generic.dFalsePosRate > classic.dFalsePosRate + dTolFalse) {
            bOk = false;  // 20261031 ZJH 记为不通过
            // 20261031 ZJH 写明通用、经典与容差三个数
            if (pFailures) *pFailures << QStringLiteral("通用误检率 %1 高于经典 %2 超出 1 个样本的容差 %3")
                                             .arg(num4(generic.dFalsePosRate), num4(classic.dFalsePosRate), num4(dTolFalse));
        }
    }
    // 20260908 ZJH 原来判的是 !isnan，改成 isfinite：dPos3Sigma 走的是标准差公式，理论上不会是 inf，但
    // 「非 NaN」并不排除 inf，而 inf 参与 ×1.05+0.01 之后的比较会得到一条没法解读的门槛行。要比就两边都得是有限数
    const double dTolPos = classic.dPos3Sigma * 1.05 + 0.01;   // 相对 5% + 绝对 0.01 px：亚像素细化的实现差异量级
    // 20261031 ZJH 两侧都是有限数且通用超出容差上限
    if (std::isfinite(classic.dPos3Sigma) && std::isfinite(generic.dPos3Sigma) && generic.dPos3Sigma > dTolPos) {
        bOk = false;  // 20261031 ZJH 记为不通过
        // 20261031 ZJH 写明通用、经典与容差上限
        if (pFailures) *pFailures << QStringLiteral("通用位置 3σ %1 劣于经典 %2 超出 ×1.05+0.01 的容差上限 %3")
                                         .arg(num4(generic.dPos3Sigma), num4(classic.dPos3Sigma), num4(dTolPos));
    }
    return bOk;  // 20261031 ZJH 三条都没劣化才为真
}

}   // namespace quartz::app::eval
