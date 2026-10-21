// 20261021 ZJH Q16a-P4（设计 R4，取舍 A-f / A-g / A-i / A-j）：数据历史——每次运行读一个上游数值进环形缓冲，
// 出均值 / 中位 / 最值 / 样本标准差 / 良率与缓冲（最新的在前，最多 5000 个）；判定均值范围、标准差上限、良率下限（攒够 minSamples 个才判）
#include "DataHistoryTool.h"
#include "ToolHelpers.h"   // 20260928 ZJH readUpstreamNumber / field / listField
#include "CheckItem.h"
#include "Frame.h"
#include <QMetaType>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace quartz::tools {

namespace {
constexpr std::size_t kStoreMax = 100000;   // 20261021 ZJH 内部最多存几个样本（= bufferSize 的规格上限；统计取最新的 bufferSize 个）
constexpr std::size_t kBufferOutMax = 5000; // 20261021 ZJH 输出的缓冲最多几个（同斑点列表的上限，取舍 A-b / A-j）
}

QVector<abi::FieldDesc> DataHistoryTool::outputFields() const {
    return {field("value", "本次值", QMetaType::Double), field("count", "样本数", QMetaType::Int),
            field("mean", "均值", QMetaType::Double), field("median", "中位数", QMetaType::Double),
            field("min", "最小值", QMetaType::Double), field("max", "最大值", QMetaType::Double),
            field("stddev", "标准差", QMetaType::Double), field("goodRatio", "良率", QMetaType::Double),
            field("badRatio", "不良率", QMetaType::Double),
            listField("buffer", "缓冲（最新的在前）", QMetaType::Double, "", ""),   // 20261021 ZJH 最多 5000 个；载荷数组，无轴
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

bool DataHistoryTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    if (!m_params.fromSet(params, pErr)) return false;   // 20261021 ZJH 拒绝 = 一个字都没改（缓冲也不动）
    const int nReset = m_params.resetRequest();          // 20261021 ZJH 这次的清空计数
    // 20261021 ZJH 比见过的都大：清空一次（取舍 A-i）。第一次设参数（装配）计数比 0 大也只是清一个空缓冲——新建的实例缓冲本来就空，
    //   不用另记「设过没有」（Q16a 评审 B §2：那个标志测不出来，删掉）
    if (nReset > m_nResetMax) m_buf.clear();
    m_nResetMax = std::max(m_nResetMax, nReset);
    return true;   // 20261021 ZJH 不在这里截缓冲：临时改小 bufferSize 再恢复，样本还在（评审 A-A2）
}

void DataHistoryTool::load(const QJsonObject& o) {
    m_params.fromJson(o);   // 20261021 ZJH 读盘：缓冲不动（读盘是装配的一部分，实例新建时缓冲本来就空）
    m_nResetMax = std::max(m_nResetMax, m_params.resetRequest());   // 20261021 ZJH 记下读进来的计数（之后要更大才清）
}

abi::ToolStatus DataHistoryTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 20261021 ZJH 每轮开头全部输出预清（评审 A-A6：BadInput 提前返回时不留上一轮的统计）
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    for (const char* szKey : {"value", "mean", "median", "min", "max", "stddev", "goodRatio", "badRatio"}) {
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    }
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("buffer"), {});
    // 20261021 ZJH 读这一次的值：没接 / 格式不对 / 多值 / 文字 = 接线错误；上游缺字段（跳过了、出错了）或 NaN / Inf = 不算样本（取舍 A-g）
    const QString strRef = m_params.valueFrom();   // 20261021 ZJH 「节点.字段」
    const int nDot = static_cast<int>(strRef.lastIndexOf(QLatin1Char('.')));
    if (strRef.isEmpty() || nDot <= 0 || nDot + 1 >= strRef.size()) {
        ctx.strError = QCoreApplication::translate("DataHistoryTool", "「统计哪个值」要写成 节点.字段：%1").arg(strRef);
        return abi::ToolStatus::BadInput;
    }
    double dValue = dNaN;   // 20261021 ZJH 这一次读到的
    QString strWhy;         // 20261021 ZJH 读不到的原因
    const UpstreamRead eRead = readUpstreamNumber(table, strRef.left(nDot), strRef.mid(nDot + 1), &dValue, &strWhy);
    if (eRead == UpstreamRead::NotNumber || eRead == UpstreamRead::Multi) {   // 20261021 ZJH 接错了字段
        ctx.strError = strWhy;
        return abi::ToolStatus::BadInput;
    }
    if (eRead != UpstreamRead::Ok || !std::isfinite(dValue)) dValue = dNaN;   // 20261021 ZJH 缺字段 / NaN / Inf：这次没有样本（评审 A-A7：Inf 会毒掉整窗统计）
    // 20261021 ZJH 评审 A-A9：同一帧重跑（编辑器改参数即重跑、运行到此、单跑）不重复入样——帧号 + 采集时刻认同一帧；没有帧（离线喂数）每次都算
    bool bSameFrame = false;
    if (const abi::Frame* pFrame = ctx.frame()) {
        bSameFrame = m_bHasLastFrame && pFrame->nFrameId == m_nLastFrameId && pFrame->nTsUs == m_nLastFrameTs;
        if (!std::isnan(dValue) && !bSameFrame) {   // 20261021 ZJH 记下这一帧（只在真入样时记）
            m_nLastFrameId = pFrame->nFrameId;
            m_nLastFrameTs = pFrame->nTsUs;
            m_bHasLastFrame = true;
        }
    }
    if (!std::isnan(dValue) && !bSameFrame) {   // 20261021 ZJH 有效样本进缓冲（内部存到规格上限）
        m_buf.push_back(dValue);
        while (m_buf.size() > kStoreMax) m_buf.pop_front();
    }
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});
    // 20261021 ZJH 统计窗口 = 最新的 bufferSize 个
    const std::size_t nWin = std::min(m_buf.size(), static_cast<std::size_t>(std::max(1, m_params.bufferSize())));
    const auto itBegin = m_buf.end() - static_cast<std::ptrdiff_t>(nWin);   // 20261021 ZJH 窗口起点
    double dMean = dNaN, dMedian = dNaN, dMin = dNaN, dMax = dNaN, dStd = dNaN, dGood = dNaN, dBad = dNaN;
    QVariantList lstBuf;   // 20261021 ZJH 输出的缓冲：最新的在前、最多 5000 个（开放结果只抄前 256 个——给的是最近的，评审 B-I7）
    if (nWin > 0) {
        double dSum = 0.0;          // 20261021 ZJH 和
        std::size_t nGood = 0;      // 20261021 ZJH 「好」的个数
        dMin = *itBegin;
        dMax = *itBegin;
        std::vector<double> vecWin(itBegin, m_buf.end());   // 20261021 ZJH 窗口副本（中位数要部分排序）
        for (double d : vecWin) {
            dSum += d;
            dMin = std::min(dMin, d);
            dMax = std::max(dMax, d);
            if (d >= m_params.goodMin() && d <= m_params.goodMax()) ++nGood;
        }
        dMean = dSum / static_cast<double>(nWin);
        if (nWin >= 2) {   // 20261021 ZJH 样本标准差（n−1）；一个样本时 NaN
            double dSq = 0.0;
            for (double d : vecWin) dSq += (d - dMean) * (d - dMean);
            dStd = std::sqrt(dSq / static_cast<double>(nWin - 1));
        }
        dGood = static_cast<double>(nGood) / static_cast<double>(nWin);
        dBad = 1.0 - dGood;
        const std::size_t nOut = std::min(nWin, kBufferOutMax);
        lstBuf.reserve(static_cast<qsizetype>(nOut));
        for (std::size_t k = 0; k < nOut; ++k) lstBuf << vecWin[nWin - 1 - k];   // 20261021 ZJH 最新的在前
        // 20261021 ZJH 中位数：nth_element（评审 A-A3：不整排），偶数个取中间两个的均值
        const std::size_t nHalf = nWin / 2;
        std::nth_element(vecWin.begin(), vecWin.begin() + static_cast<std::ptrdiff_t>(nHalf), vecWin.end());
        dMedian = vecWin[nHalf];
        if (nWin % 2 == 0) dMedian = 0.5 * (dMedian + *std::max_element(vecWin.begin(), vecWin.begin() + static_cast<std::ptrdiff_t>(nHalf)));
    }
    table.setScalar(ctx.strNode, QStringLiteral("count"), {static_cast<int>(nWin)});
    table.setScalar(ctx.strNode, QStringLiteral("mean"), {dMean});
    table.setScalar(ctx.strNode, QStringLiteral("median"), {dMedian});
    table.setScalar(ctx.strNode, QStringLiteral("min"), {dMin});
    table.setScalar(ctx.strNode, QStringLiteral("max"), {dMax});
    table.setScalar(ctx.strNode, QStringLiteral("stddev"), {dStd});
    table.setScalar(ctx.strNode, QStringLiteral("goodRatio"), {dGood});
    table.setScalar(ctx.strNode, QStringLiteral("badRatio"), {dBad});
    table.setScalar(ctx.strNode, QStringLiteral("buffer"), lstBuf);
    // 20261021 ZJH 判定：攒够 min(minSamples, bufferSize) 个才判（评审 A-A8：门槛比缓冲还长就永远不判）；标准差至少 2 个样本才判（评审 B-M6）；
    // 没判的项判过并在备注里写为什么（评审 B-M5）
    const std::size_t nNeed = static_cast<std::size_t>(std::min(m_params.minSamples(), std::max(1, m_params.bufferSize())));
    const bool bJudge = nWin >= nNeed && nWin > 0;
    const QString strNotJudged = bJudge ? QString() : QCoreApplication::translate("DataHistoryTool", "未判：样本 %1 个，攒够 %2 个才判").arg(nWin).arg(nNeed);
    const bool bMeanOk = !bJudge || abi::CheckItem::inRange(dMean, m_params.meanMin(), m_params.meanMax());
    const bool bStdJudge = bJudge && nWin >= 2;
    const bool bStdOk = !bStdJudge || dStd <= m_params.stddevMax();
    const bool bGoodOk = !bJudge || dGood >= m_params.goodRatioMin();
    abi::CheckItem itMean;
    itMean.strName = QStringLiteral("均值");
    itMean.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("mean"));
    itMean.dValue = dMean;
    itMean.dMin = m_params.meanMin();
    itMean.dMax = m_params.meanMax();
    itMean.bOk = bMeanOk;
    itMean.strNote = strNotJudged;
    abi::CheckItem itStd;
    itStd.strName = QStringLiteral("标准差");
    itStd.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("stddev"));
    itStd.dValue = dStd;
    itStd.dMin = -1e9;
    itStd.dMax = m_params.stddevMax();
    itStd.bOk = bStdOk;
    itStd.strNote = bStdJudge ? QString() : (bJudge ? QCoreApplication::translate("DataHistoryTool", "未判：标准差至少要 2 个样本") : strNotJudged);
    abi::CheckItem itGood;
    itGood.strName = QStringLiteral("良率");
    itGood.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("goodRatio"));
    itGood.dValue = dGood;
    itGood.dMin = m_params.goodRatioMin();
    itGood.dMax = 1e9;
    itGood.bOk = bGoodOk;
    itGood.strNote = strNotJudged;
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itMean, itStd, itGood}));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bMeanOk && bStdOk && bGoodOk});
    return abi::ToolStatus::Ok;   // 20261021 ZJH 这次没读到值不算失败（取舍 A-g）
}

}
