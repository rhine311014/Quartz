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
constexpr std::size_t kBufferOutMax = 5000;  // 20261021 ZJH 输出的缓冲最多几个（同斑点列表的上限，取舍 A-b / A-j）
}

// 20261031 ZJH 本节点输出的字段：本次值、样本数、各统计量、缓冲，以及判定、检查项、叠加
QVector<abi::FieldDesc> DataHistoryTool::outputFields() const {
    // 20261031 ZJH 统计量都是浮点，没样本时为 NaN
    return {field("value", "本次值", QMetaType::Double), field("count", "样本数", QMetaType::Int),
            field("mean", "均值", QMetaType::Double), field("median", "中位数", QMetaType::Double),
            field("min", "最小值", QMetaType::Double), field("max", "最大值", QMetaType::Double),
            field("stddev", "标准差", QMetaType::Double), field("goodRatio", "良率", QMetaType::Double),
            field("badRatio", "不良率", QMetaType::Double),
            listField("buffer", "缓冲（最新的在前）", QMetaType::Double, "", ""),   // 20261021 ZJH 最多 5000 个；载荷数组，无轴
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 装参数：清空计数比见过的都大时清空缓冲
bool DataHistoryTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    if (!m_params.fromSet(params, pErr)) return false;   // 20261021 ZJH 拒绝 = 一个字都没改（缓冲也不动）
    const int nReset = m_params.resetRequest();          // 20261021 ZJH 这次的清空计数
    // 20261021 ZJH 比见过的都大：清空一次（取舍 A-i）。第一次设参数（装配）计数比 0 大也只是清一个空缓冲——新建的实例缓冲本来就空，
    //   不用另记「设过没有」（Q16a 评审 B §2：那个标志测不出来，删掉）
    if (nReset > m_nResetMax) m_buf.clear();
    m_nResetMax = std::max(m_nResetMax, nReset);  // 20261031 ZJH 记下见过的最大清空计数
    return true;   // 20261021 ZJH 不在这里截缓冲：临时改小 bufferSize 再恢复，样本还在（评审 A-A2）
}

// 20261031 ZJH 读盘：恢复参数，缓冲不动
void DataHistoryTool::load(const QJsonObject& o) {
    m_params.fromJson(o);   // 20261021 ZJH 读盘：缓冲不动（读盘是装配的一部分，实例新建时缓冲本来就空）
    m_nResetMax = std::max(m_nResetMax, m_params.resetRequest());   // 20261021 ZJH 记下读进来的计数（之后要更大才清）
}

// 20261031 ZJH 每帧运行：读上游一个数值入缓冲，对最新的若干个算统计，攒够样本后判均值、标准差、良率
abi::ToolStatus DataHistoryTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 没量到的数值统一写 NaN
    // 20261021 ZJH 每轮开头全部输出预清（评审 A-A6：BadInput 提前返回时不留上一轮的统计）
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    // 20261031 ZJH 本次值与七个统计量先置 NaN
    for (const char* szKey : {"value", "mean", "median", "min", "max", "stddev", "goodRatio", "badRatio"}) {
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});       // 20261031 ZJH 置 NaN
    }
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});           // 20261031 ZJH 样本数清零
    table.setScalar(ctx.strNode, QStringLiteral("buffer"), {});           // 20261031 ZJH 缓冲列表清空
    // 20261021 ZJH 读这一次的值：没接 / 格式不对 / 多值 / 文字 = 接线错误；上游缺字段（跳过了、出错了）或 NaN / Inf = 不算样本（取舍 A-g）
    const QString strRef = m_params.valueFrom();   // 20261021 ZJH 「节点.字段」
    const int nDot = static_cast<int>(strRef.lastIndexOf(QLatin1Char('.')));  // 20261031 ZJH 最后一个点的位置，左边是节点名
    // 20261031 ZJH 空、没有点、点在开头或末尾都算没写对
    if (strRef.isEmpty() || nDot <= 0 || nDot + 1 >= strRef.size()) {
        // 20261031 ZJH 报写法不对
        ctx.strError = QCoreApplication::translate("DataHistoryTool", "「统计哪个值」要写成 节点.字段：%1").arg(strRef);
        return abi::ToolStatus::BadInput;  // 20261031 ZJH 接线错误
    }
    double dValue = dNaN;   // 20261021 ZJH 这一次读到的
    QString strWhy;         // 20261021 ZJH 读不到的原因
    // 20261031 ZJH 读上游这个字段的单个数值
    const UpstreamRead eRead = readUpstreamNumber(table, strRef.left(nDot), strRef.mid(nDot + 1), &dValue, &strWhy);
    if (eRead == UpstreamRead::NotNumber || eRead == UpstreamRead::Multi) {   // 20261021 ZJH 接错了字段
        ctx.strError = strWhy;  // 20261031 ZJH 交出读不到的原因
        return abi::ToolStatus::BadInput;  // 20261031 ZJH 接线错误
    }
    if (eRead != UpstreamRead::Ok || !std::isfinite(dValue)) dValue = dNaN;   // 20261021 ZJH 缺字段 / NaN / Inf：这次没有样本（评审 A-A7：Inf 会毒掉整窗统计）
    // 20261021 ZJH 评审 A-A9：同一帧重跑（编辑器改参数即重跑、运行到此、单跑）不重复入样——帧号 + 采集时刻认同一帧；没有帧（离线喂数）每次都算
    bool bSameFrame = false;
    // 20261031 ZJH 有帧时按帧号与时刻判是不是同一帧
    if (const abi::Frame* pFrame = ctx.frame()) {
        // 20261031 ZJH 帧号与采集时刻都与上次入样的相同才算同一帧
        bSameFrame = m_bHasLastFrame && pFrame->nFrameId == m_nLastFrameId && pFrame->nTsUs == m_nLastFrameTs;
        if (!std::isnan(dValue) && !bSameFrame) {   // 20261021 ZJH 记下这一帧（只在真入样时记）
            m_nLastFrameId = pFrame->nFrameId;      // 20261031 ZJH 帧号
            m_nLastFrameTs = pFrame->nTsUs;         // 20261031 ZJH 采集时刻
            m_bHasLastFrame = true;                 // 20261031 ZJH 记过了
        }
    }
    if (!std::isnan(dValue) && !bSameFrame) {   // 20261021 ZJH 有效样本进缓冲（内部存到规格上限）
        m_buf.push_back(dValue);                // 20261031 ZJH 新样本追加在末尾
        while (m_buf.size() > kStoreMax) m_buf.pop_front();  // 20261031 ZJH 超过存储上限就丢最旧的
    }
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});        // 20261031 ZJH 写出本次值（没读到为 NaN）
    // 20261021 ZJH 统计窗口 = 最新的 bufferSize 个
    const std::size_t nWin = std::min(m_buf.size(), static_cast<std::size_t>(std::max(1, m_params.bufferSize())));
    const auto itBegin = m_buf.end() - static_cast<std::ptrdiff_t>(nWin);   // 20261021 ZJH 窗口起点
    // 20261031 ZJH 七个统计量，没样本时为 NaN
    double dMean = dNaN, dMedian = dNaN, dMin = dNaN, dMax = dNaN, dStd = dNaN, dGood = dNaN, dBad = dNaN;
    QVariantList lstBuf;   // 20261021 ZJH 输出的缓冲：最新的在前、最多 5000 个（开放结果只抄前 256 个——给的是最近的，评审 B-I7）
    // 20261031 ZJH 窗口里有样本才算
    if (nWin > 0) {
        double dSum = 0.0;          // 20261021 ZJH 和
        std::size_t nGood = 0;      // 20261021 ZJH 「好」的个数
        dMin = *itBegin;            // 20261031 ZJH 最小值初值取窗口首个
        dMax = *itBegin;            // 20261031 ZJH 最大值初值取窗口首个
        std::vector<double> vecWin(itBegin, m_buf.end());   // 20261021 ZJH 窗口副本（中位数要部分排序）
        // 20261031 ZJH 一遍累加和、最值与好样本数
        for (double d : vecWin) {
            dSum += d;              // 20261031 ZJH 累加样本值，求均值用
            dMin = std::min(dMin, d);                       // 20261031 ZJH 更新最小
            dMax = std::max(dMax, d);                       // 20261031 ZJH 更新最大
            if (d >= m_params.goodMin() && d <= m_params.goodMax()) ++nGood;  // 20261031 ZJH 落在良品区间里算好
        }
        dMean = dSum / static_cast<double>(nWin);           // 20261031 ZJH 均值
        if (nWin >= 2) {   // 20261021 ZJH 样本标准差（n−1）；一个样本时 NaN
            double dSq = 0.0;  // 20261031 ZJH 去均值后的平方和
            for (double d : vecWin) dSq += (d - dMean) * (d - dMean);  // 20261031 ZJH 逐个累加离均值的平方
            dStd = std::sqrt(dSq / static_cast<double>(nWin - 1));     // 20261031 ZJH 除以 n−1 再开方
        }
        dGood = static_cast<double>(nGood) / static_cast<double>(nWin);  // 20261031 ZJH 良率
        dBad = 1.0 - dGood;  // 20261031 ZJH 不良率
        const std::size_t nOut = std::min(nWin, kBufferOutMax);                  // 20261031 ZJH 输出个数封顶 5000
        lstBuf.reserve(static_cast<qsizetype>(nOut));                    // 20261031 ZJH 按要输出的个数一次预留
        for (std::size_t k = 0; k < nOut; ++k) lstBuf << vecWin[nWin - 1 - k];   // 20261021 ZJH 最新的在前
        // 20261021 ZJH 中位数：nth_element（评审 A-A3：不整排），偶数个取中间两个的均值
        const std::size_t nHalf = nWin / 2;
        // 20261031 ZJH 部分排序：中间位置放上它该有的值
        std::nth_element(vecWin.begin(), vecWin.begin() + static_cast<std::ptrdiff_t>(nHalf), vecWin.end());
        dMedian = vecWin[nHalf];  // 20261031 ZJH 奇数个时就是中位数
        // 20261031 ZJH 偶数个：再取前半段最大的，两者平均
        if (nWin % 2 == 0) dMedian = 0.5 * (dMedian + *std::max_element(vecWin.begin(), vecWin.begin() + static_cast<std::ptrdiff_t>(nHalf)));
    }
    table.setScalar(ctx.strNode, QStringLiteral("count"), {static_cast<int>(nWin)});  // 20261031 ZJH 写出样本数
    table.setScalar(ctx.strNode, QStringLiteral("mean"), {dMean});                    // 20261031 ZJH 写出均值
    table.setScalar(ctx.strNode, QStringLiteral("median"), {dMedian});                // 20261031 ZJH 写出中位数
    table.setScalar(ctx.strNode, QStringLiteral("min"), {dMin});                      // 20261031 ZJH 写出最小值
    table.setScalar(ctx.strNode, QStringLiteral("max"), {dMax});                      // 20261031 ZJH 写出最大值
    table.setScalar(ctx.strNode, QStringLiteral("stddev"), {dStd});                   // 20261031 ZJH 写出标准差
    table.setScalar(ctx.strNode, QStringLiteral("goodRatio"), {dGood});               // 20261031 ZJH 写出良率
    table.setScalar(ctx.strNode, QStringLiteral("badRatio"), {dBad});                 // 20261031 ZJH 写出不良率
    table.setScalar(ctx.strNode, QStringLiteral("buffer"), lstBuf);                   // 20261031 ZJH 写出缓冲
    // 20261021 ZJH 判定：攒够 min(minSamples, bufferSize) 个才判（评审 A-A8：门槛比缓冲还长就永远不判）；标准差至少 2 个样本才判（评审 B-M6）；
    // 没判的项判过并在备注里写为什么（评审 B-M5）
    const std::size_t nNeed = static_cast<std::size_t>(std::min(m_params.minSamples(), std::max(1, m_params.bufferSize())));
    const bool bJudge = nWin >= nNeed && nWin > 0;  // 20261031 ZJH 样本够了才判
    // 20261031 ZJH 没判时的备注：有几个样本、要攒够几个
    const QString strNotJudged = bJudge ? QString() : QCoreApplication::translate("DataHistoryTool", "未判：样本 %1 个，攒够 %2 个才判").arg(nWin).arg(nNeed);
    // 20261031 ZJH 不判时算通过，判时看均值在不在范围内
    const bool bMeanOk = !bJudge || abi::CheckItem::inRange(dMean, m_params.meanMin(), m_params.meanMax());
    const bool bStdJudge = bJudge && nWin >= 2;     // 20261031 ZJH 标准差还要至少 2 个样本
    const bool bStdOk = !bStdJudge || dStd <= m_params.stddevMax();  // 20261031 ZJH 不判时算通过，判时看是否不超上限
    const bool bGoodOk = !bJudge || dGood >= m_params.goodRatioMin();  // 20261031 ZJH 不判时算通过，判时看良率够不够
    abi::CheckItem itMean;  // 20261031 ZJH 「均值」检查项
    itMean.strName = QStringLiteral("均值");  // 20261031 ZJH 显示名
    itMean.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("mean"));  // 20261031 ZJH 来源字段：本节点的 mean
    itMean.dValue = dMean;                  // 20261031 ZJH 实测均值
    itMean.dMin = m_params.meanMin();       // 20261031 ZJH 下限
    itMean.dMax = m_params.meanMax();       // 20261031 ZJH 上限
    itMean.bOk = bMeanOk;                   // 20261031 ZJH 结论
    itMean.strNote = strNotJudged;          // 20261031 ZJH 没判时写原因
    abi::CheckItem itStd;                   // 20261031 ZJH 「标准差」检查项
    itStd.strName = QStringLiteral("标准差");  // 20261031 ZJH 显示名
    itStd.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("stddev"));  // 20261031 ZJH 来源字段：本节点的 stddev
    itStd.dValue = dStd;                    // 20261031 ZJH 实测标准差
    itStd.dMin = -1e9;                      // 20261031 ZJH 下限不限
    itStd.dMax = m_params.stddevMax();      // 20261031 ZJH 上限
    itStd.bOk = bStdOk;                     // 20261031 ZJH 结论
    // 20261031 ZJH 没判时写原因：样本数够门槛但不足 2 个，或还没攒够门槛
    itStd.strNote = bStdJudge ? QString() : (bJudge ? QCoreApplication::translate("DataHistoryTool", "未判：标准差至少要 2 个样本") : strNotJudged);
    abi::CheckItem itGood;                  // 20261031 ZJH 「良率」检查项
    itGood.strName = QStringLiteral("良率");  // 20261031 ZJH 显示名
    itGood.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("goodRatio"));  // 20261031 ZJH 来源字段：本节点的 goodRatio
    itGood.dValue = dGood;                  // 20261031 ZJH 实测良率
    itGood.dMin = m_params.goodRatioMin();  // 20261031 ZJH 下限
    itGood.dMax = 1e9;                      // 20261031 ZJH 上限不限
    itGood.bOk = bGoodOk;                   // 20261031 ZJH 结论
    itGood.strNote = strNotJudged;          // 20261031 ZJH 没判时写原因
    // 20261031 ZJH 写出三条检查项
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itMean, itStd, itGood}));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bMeanOk && bStdOk && bGoodOk});  // 20261031 ZJH 三条都过才合格
    return abi::ToolStatus::Ok;   // 20261021 ZJH 这次没读到值不算失败（取舍 A-g）
}

}
