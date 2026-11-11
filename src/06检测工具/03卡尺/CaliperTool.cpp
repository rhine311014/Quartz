#include "CaliperTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QVariantList>
#include <cmath>
#include <limits>
#include <string>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#include "EdgeScan.h"         // 20261103 ZJH 自动找边（多尺度 + 信噪比，照用户 DEMO）
#include <QByteArray>         // 20261103 ZJH 波形的区域图
#include <algorithm>          // 20261103 ZJH std::min / std::max
#include <vector>             // 20261103 ZJH 采样与边
#include <functional>         // 20261103 ZJH 框上位置 → 参考图点
#include <QPointF>            // 20261103 ZJH 参考图点
namespace quartz::tools {
namespace {
// 20260904 ZJH 终审 I2：量测框被基准系推出图外时，判「业务 NG」而不是交给 HALCON 抛异常。
// 终审实测（HALCON 26.05，200×200 图）：矩形中心在图内、哪怕框已经探出图边，measure_pairs 都正常返回 0 对边；
// 中心一旦落到图外（如 (100,400)、(-500,-500)）就抛 #3022 "Wrong size of filter for Gauss"。
// 所以判据只要「中心是否出图」这一条，交给公共助手 abi 侧的 centerOutsideImage。
// 20260913 ZJH A4-T1（Ruling 7b 收口）：这里原先在中心检查之后还算了一遍四角包围盒与 [0,H)×[0,W) 的相交，
// 注释说它「盖住框整个飞走」——那段是**死代码**，可以直接证明：中心检查放行后 dRow ∈ [0,H)，于是
// dR2 = dRow+|ay|+|by| ≥ dRow ≥ 0 恒真（`dR2 < 0` 恒假）、dR1 = dRow−|ay|−|by| ≤ dRow < H 恒真
// （`dR1 >= H` 恒假），列同理，四个比较全假。「框整个飞走但中心还在图内」这种情形不存在
// （矩形必然包含自己的中心）。拟合直线/斑点/浓淡三处早就只留中心检查并写明了这条推导，卡尺这份是最后一处。
// 20261031 ZJH 画一条边的标记：过边点、垂直于量测方向、全长 2×len2 的短线，颜色由调用方按判定给
abi::OverlayItem edgeOverlay(double dRow, double dCol, double dPhi, double dLen2, abi::OverlayColor color) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Polyline; it.color = color;  // 20261031 ZJH 折线叠加，颜色按参数
    const double bx = dLen2 * std::sin(dPhi), by = dLen2 * std::cos(dPhi);        // 20261031 ZJH 垂直于量测方向的半段（列、行分量）
    it.pts = {QPointF(dCol - bx, dRow - by), QPointF(dCol + bx, dRow + by)};      // 20261031 ZJH 两端点（x 为列、y 为行），横跨整个框宽
    return it;  // 20261031 ZJH 交出这条边标记
}
// 20261103 ZJH 尺度归一化响应 → 灰度台阶的估计（阶跃边峰值 ≈ 台阶 / √(2π)）：自动档的「边幅值」按它给，现场读得懂
constexpr double kStepFromResponse = 2.5066282746310002;
// 20261103 ZJH 自动找边的采样结果：剖面（两端各外延 padSamples 个样本）+ 拉直区域图（波形图背景）
struct Sampled {
    edgescan::Profile prof;   // 20261103 ZJH 剖面
    QByteArray baStrip;       // 20261103 ZJH 区域图灰度 8 位（行优先，第 0 行 = +n 侧 = 上）
    int nRows = 0;            // 20261103 ZJH 区域图行数 = 2 × 半宽 + 1
    int nCols = 0;            // 20261103 ZJH 区域图列数 = 剖面样本数
};

// 20261103 ZJH 沿量测框（图像坐标，已过基准系）逐像素采样：主轴 u = (−sinφ, cosφ)（行、列），起点 = 中心 − len1·u；
// 横向 n = (−cosφ, −sinφ)（沿 u 从左往右看，n 在左手边 = 区域图上方，同 DEMO）；垂直方向 2×半宽+1 条线。
// nPad = 两端外延样本数；bStrip 真 = 顺带出区域图。图外的点不采；量测范围内超过两成样本没有一个点在图内 → 交回假、*pErr 写原因
bool sampleBox(const HalconCpp::HImage& img, double dRow, double dCol, double dPhi, double dLen1, double dLen2, int nPad, bool bStrip,
               Sampled* pOut, QString* pErr) {
    const double dUr = -std::sin(dPhi), dUc = std::cos(dPhi);    // 20261103 ZJH 主轴（行、列）
    const double dNr = -std::cos(dPhi), dNc = -std::sin(dPhi);   // 20261103 ZJH 横向（左手边）
    const double dR0 = dRow - dLen1 * dUr, dC0 = dCol - dLen1 * dUc;   // 20261103 ZJH 起点
    const double dLength = 2.0 * dLen1;                                // 20261103 ZJH 量测长度
    const int nHalf = static_cast<int>(std::lround(std::min(std::max(dLen2, 0.0), 200.0)));   // 20261103 ZJH 横向半宽（上限 200：防误操作采样点爆炸）
    const int nLines = 2 * nHalf + 1;                                              // 20261103 ZJH 横向条数
    const int nSamples = static_cast<int>(std::ceil(dLength)) + 1 + 2 * nPad;      // 20261103 ZJH 沿线样本数（步长 1 像素）
    // 20261103 ZJH 评审 Minor：采样点数设上限（框拉得极长极宽时一次分配几百 MB）
    if (static_cast<double>(nSamples) * nLines > 4.0e6) {
        if (pErr) *pErr = QCoreApplication::translate("CaliperTool", "量测框太大（采样点超过 400 万）：缩短或收窄");
        return false;
    }
    const double dMaxRow = static_cast<double>(img.Height()) - 1.0;   // 20261103 ZJH 行上限（双线性要右下邻点）
    const double dMaxCol = static_cast<double>(img.Width()) - 1.0;    // 20261103 ZJH 列上限
    // 20261103 ZJH 评审（性能）：彩图只把框附近那块裁出来转灰度（原来每帧整图 Rgb1ToGray，20 MP 图一次十几毫秒）；单通道不拷
    HalconCpp::HImage gray = img;   // 20261103 ZJH 灰度图（单通道就是原图）
    double dOffRow = 0.0, dOffCol = 0.0;   // 20261103 ZJH 裁出来那块在原图里的左上角（插值坐标要减掉）
    const Hlong nChannels = img.CountChannels();     // 20261103 ZJH 通道数
    if (nChannels > 1) {
        double dMinR = 1e300, dMaxR = -1e300, dMinC = 1e300, dMaxC = -1e300;   // 20261103 ZJH 采样范围的外接矩形
        for (const double dT : {-static_cast<double>(nPad), dLength + nPad}) {
            for (const double dW : {-static_cast<double>(nHalf), static_cast<double>(nHalf)}) {
                const double r = dR0 + dT * dUr + dW * dNr, c = dC0 + dT * dUc + dW * dNc;   // 20261103 ZJH 四个角
                dMinR = std::min(dMinR, r); dMaxR = std::max(dMaxR, r); dMinC = std::min(dMinC, c); dMaxC = std::max(dMaxC, c);
            }
        }
        const Hlong nR1 = static_cast<Hlong>(std::max(0.0, std::floor(dMinR) - 2.0)), nC1 = static_cast<Hlong>(std::max(0.0, std::floor(dMinC) - 2.0));   // 20261103 ZJH 多留 2 像素（双线性要邻点）
        const Hlong nR2 = static_cast<Hlong>(std::min(dMaxRow, std::ceil(dMaxR) + 2.0)), nC2 = static_cast<Hlong>(std::min(dMaxCol, std::ceil(dMaxC) + 2.0));
        if (nR1 <= nR2 && nC1 <= nC2) {   // 20261103 ZJH 外接矩形与图有交：只裁这一块（没交下面一个点都采不到，照常报整个在图外）
            const HalconCpp::HImage crop = img.CropRectangle1(nR1, nC1, nR2, nC2);   // 20261103 ZJH 裁
            gray = nChannels == 3 ? crop.Rgb1ToGray() : crop.AccessChannel(1);       // 20261103 ZJH 彩色转灰度 / 其它多通道取第 1 通道
            dOffRow = static_cast<double>(nR1);
            dOffCol = static_cast<double>(nC1);
        }
    }
    std::vector<double> vecRows, vecCols;   // 20261103 ZJH 图内采样点
    std::vector<int> vecOwner, vecLane;     // 20261103 ZJH 所属样本、横向序号（−半宽 … +半宽）
    vecRows.reserve(static_cast<size_t>(nSamples) * nLines);
    vecCols.reserve(vecRows.capacity());
    vecOwner.reserve(vecRows.capacity());
    vecLane.reserve(vecRows.capacity());
    for (int k = 0; k < nSamples; ++k) {   // 20261103 ZJH 逐样本
        const double dT = k - nPad;        // 20261103 ZJH 线上位置
        for (int w = -nHalf; w <= nHalf; ++w) {   // 20261103 ZJH 逐条横线
            const double r = dR0 + dT * dUr + w * dNr, c = dC0 + dT * dUc + w * dNc;   // 20261103 ZJH 图像坐标
            if (r < 0.0 || c < 0.0 || r > dMaxRow || c > dMaxCol) continue;   // 20261103 ZJH 图外不采（插值对图外点报错）
            vecRows.push_back(r - dOffRow); vecCols.push_back(c - dOffCol); vecOwner.push_back(k); vecLane.push_back(w);   // 20261103 ZJH 插值坐标按裁出来那块
        }
    }
    if (vecRows.empty()) {   // 20261103 ZJH 一个点都不在图内
        if (pErr) *pErr = QCoreApplication::translate("CaliperTool", "量测框整个在图外");
        return false;
    }
    const HalconCpp::HTuple htRows(vecRows.data(), static_cast<Hlong>(vecRows.size()));   // 20261103 ZJH 一次批量插值
    const HalconCpp::HTuple htCols(vecCols.data(), static_cast<Hlong>(vecCols.size()));
    HalconCpp::HTuple htValues;   // 20261103 ZJH 插值灰度
    HalconCpp::GetGrayvalInterpolated(gray, htRows, htCols, "bilinear", &htValues);   // 20261103 ZJH 双线性（全局算子形：成员重载对 HTuple 有歧义）
    std::vector<double> vecSum(static_cast<size_t>(nSamples), 0.0), vecRough(static_cast<size_t>(nSamples), 0.0);   // 20261103 ZJH 灰度和、粗糙度和
    std::vector<int> vecCount(static_cast<size_t>(nSamples), 0), vecRoughCount(static_cast<size_t>(nSamples), 0);   // 20261103 ZJH 点数、相邻对数
    std::vector<double> vecStrip;   // 20261103 ZJH 区域图（行 = 横向序号 + 半宽，图外 NaN）
    if (bStrip) vecStrip.assign(static_cast<size_t>(nLines) * nSamples, std::numeric_limits<double>::quiet_NaN());
    for (size_t i = 0; i < vecOwner.size(); ++i) {   // 20261103 ZJH 按样本累加
        const size_t nK = static_cast<size_t>(vecOwner[i]);   // 20261103 ZJH 所属样本
        const double dV = htValues[static_cast<Hlong>(i)].D();   // 20261103 ZJH 灰度
        vecSum[nK] += dV; ++vecCount[nK];
        if (bStrip) vecStrip[static_cast<size_t>(vecLane[i] + nHalf) * nSamples + nK] = dV;   // 20261103 ZJH 记进区域图
        if (i > 0 && vecOwner[i - 1] == vecOwner[i] && vecLane[i - 1] + 1 == vecLane[i]) {   // 20261103 ZJH 横向相邻：纹理通道累计灰度差
            vecRough[nK] += std::abs(dV - htValues[static_cast<Hlong>(i - 1)].D()); ++vecRoughCount[nK];
        }
    }
    int nEmpty = 0;   // 20261103 ZJH 量测范围内没有有效点的样本数
    for (int k = nPad; k < nSamples - nPad; ++k) nEmpty += vecCount[static_cast<size_t>(k)] == 0 ? 1 : 0;
    if (nEmpty > 0.2 * (nSamples - 2 * nPad)) {   // 20261103 ZJH 两成以上在图外：剖面不可信
        if (pErr) *pErr = QCoreApplication::translate("CaliperTool", "量测框大半在图外");
        return false;
    }
    // 20261103 ZJH 平均；没有有效点的样本用最近的有效样本填（只在两端外延或框边上少量位置）
    const auto fnAverage = [nSamples](const std::vector<double>& vecS, const std::vector<int>& vecN, std::vector<double>* pAvg) {
        pAvg->assign(static_cast<size_t>(nSamples), 0.0);
        int nLast = -1;   // 20261103 ZJH 上一个有效样本
        for (int k = 0; k < nSamples; ++k) {
            if (vecN[static_cast<size_t>(k)] > 0) {
                (*pAvg)[static_cast<size_t>(k)] = vecS[static_cast<size_t>(k)] / vecN[static_cast<size_t>(k)];
                if (nLast < 0) for (int f = 0; f < k; ++f) (*pAvg)[static_cast<size_t>(f)] = (*pAvg)[static_cast<size_t>(k)];   // 20261103 ZJH 回填开头
                nLast = k;
            } else if (nLast >= 0) {
                (*pAvg)[static_cast<size_t>(k)] = (*pAvg)[static_cast<size_t>(nLast)];   // 20261103 ZJH 沿用前一个
            }
        }
    };
    fnAverage(vecSum, vecCount, &pOut->prof.vecValues);
    fnAverage(vecRough, vecRoughCount, &pOut->prof.vecRoughness);   // 20261103 ZJH 半宽为 0 时全 0：纹理通道自然找不到边
    pOut->prof.nPad = nPad;
    pOut->prof.dLength = dLength;
    if (bStrip) {   // 20261103 ZJH 区域图 → 8 位：0–255 内原样，别的（16 位图）按最小 / 最大拉伸；图外灰 30；第 0 行 = +半宽（上）
        double dMin = 1e300, dMax = -1e300;   // 20261103 ZJH 灰度范围
        for (double d : vecStrip) if (std::isfinite(d)) { dMin = std::min(dMin, d); dMax = std::max(dMax, d); }
        const bool bByte = dMin >= 0.0 && dMax <= 255.0;                       // 20261103 ZJH 在 byte 范围内
        const double dLow = bByte ? 0.0 : dMin, dSpan = bByte ? 255.0 : std::max(1e-6, dMax - dMin);   // 20261103 ZJH 映射
        pOut->baStrip.resize(static_cast<qsizetype>(nLines) * nSamples);
        for (int r = 0; r < nLines; ++r) {   // 20261103 ZJH 显示行 r ↔ 横向序号 +半宽 − r
            const size_t nSrcRow = static_cast<size_t>(nLines - 1 - r);
            for (int k = 0; k < nSamples; ++k) {
                const double d = vecStrip[nSrcRow * nSamples + static_cast<size_t>(k)];
                pOut->baStrip[static_cast<qsizetype>(r) * nSamples + k] =
                    static_cast<char>(std::isfinite(d) ? static_cast<int>(std::min(255.0, std::max(0.0, std::round((d - dLow) / dSpan * 255.0)))) : 30);
            }
        }
        pOut->nRows = nLines;
        pOut->nCols = nSamples;
    }
    return true;   // 20261103 ZJH 采到了
}

// 20261103 ZJH 自动档一次量测的结果（单边 1 条边；边对按对展开：第一条、第二条、第一条、第二条…）
struct AutoResult {
    std::vector<edgescan::Edge> vecEdges;   // 20261103 ZJH 量到的边（可靠的才放）
    QString strWhy;                         // 20261103 ZJH 没量到 / 不可靠的原因（量到了为空）
    int nChannel = 0;                       // 20261103 ZJH 波形画哪个通道
    double dSigma = 2.0;                    // 20261103 ZJH 波形用哪个尺度（选不到边时按 2）
    double dEdgeSnr = 0.0;                  // 20261103 ZJH 量到的（第一条）边的信噪比
    double dShowT = -1.0;                   // 20261103 ZJH 找到了但不可靠：波形上画橙线的位置（< 0 = 没有）
    std::vector<edgescan::Edge> vecCandidates;   // 20261103 ZJH 边对：站得住的全部边（波形上标哪些峰可选）
};

// 20261103 ZJH 边极性参数 → 极性（all / *_strongest 的 all = 0；positive = +1；negative = −1）
int polarityOf(const QString& strTransition) {
    if (strTransition.startsWith(QStringLiteral("positive"))) return 1;    // 20261103 ZJH 暗→亮
    if (strTransition.startsWith(QStringLiteral("negative"))) return -1;   // 20261103 ZJH 亮→暗
    return 0;   // 20261103 ZJH 两种都要
}

// 20261103 ZJH 通道参数 → 通道模式（−1 自动 / 0 灰度 / 1 纹理）
int channelModeOf(const QString& strChannel) {
    if (strChannel == QStringLiteral("gray")) return 0;      // 20261103 ZJH 灰度
    if (strChannel == QStringLiteral("texture")) return 1;   // 20261103 ZJH 纹理
    return -1;   // 20261103 ZJH 自动
}

// 20261103 ZJH 极性的说法（报文用）
QString polarityText(int nPolarity) {
    return nPolarity > 0 ? QCoreApplication::translate("CaliperTool", "暗→亮") : QCoreApplication::translate("CaliperTool", "亮→暗");
}

// 20261103 ZJH 选边失败的原因（pickEdge 的 nFail）
QString pickFailText(const edgescan::Pick& p, int nPolarityMode) {
    switch (p.nFail) {
    case 1: return QCoreApplication::translate("CaliperTool", "框里没有清楚的边：最强的边信噪比只有 %1（要 ≥ 5）——框要跨过边，或边太弱").arg(p.dMaxSnr, 0, 'f', 1);
    case 2: return QCoreApplication::translate("CaliperTool", "框里没有站得住的边：信噪比够的峰都是孤立的（噪声或纹理，在相邻尺度上找不到）");
    case 3: return QCoreApplication::translate("CaliperTool", "框里没有%1的边（边极性限定了）：改边极性，或把框挪到那条边上").arg(polarityText(nPolarityMode));
    case 4: return QCoreApplication::translate("CaliperTool", "要量的边离旁边的边太近、分不开：把框缩短，只留这一条边");
    default: return QCoreApplication::translate("CaliperTool", "指定尺度上没有这条边");
    }
}

// 20261103 ZJH 自动档单边：锁定了按锁定量（同极性 + 位置先验 + 对比度相似），没锁按取边规则选（两个通道），信噪比不够判不可靠
// dLockT = 锁定的边此刻在框上的位置（< 0 且不是锁定 = 没锁；运行时由参考图坐标经基准算出）；dTolScale = 基准沿量测方向的尺度（位置容差跟着缩放）；
// nChannelForce ≥ 0 = 强制通道（纹理边加宽后重选用）
AutoResult autoPos(const edgescan::Profile& prof, const CaliperParams& params, double dLockT, double dTolScale, int nChannelForce = -2) {
    AutoResult res;   // 20261103 ZJH 结果
    const int nPol = polarityOf(params.transition());       // 20261103 ZJH 边极性
    const int nChMode = nChannelForce >= -1 ? nChannelForce : channelModeOf(params.channel());    // 20261103 ZJH 通道
    const QString strSel = params.edgeSelect();             // 20261103 ZJH 取边
    const bool bPosition = strSel == QStringLiteral("position") && params.lockPolarity() != 0;   // 20261103 ZJH 指定了位置（锁过）
    const double dLearnSnr = std::min(edgescan::kMinLearnSnr, params.minSnr());   // 20261103 ZJH 评审：选边门槛跟着信噪比门槛降（DEMO 的 5 只在学习时）
    if (bPosition && (dLockT < -0.5 || dLockT > prof.dLength + 0.5)) {   // 20261103 ZJH 锁定的边投到此刻的框上落在框外：框挪开了 / 缩短了
        res.strWhy = QCoreApplication::translate("CaliperTool", "锁定的那条边不在框里了（离框起点 %1 px，框长 %2 px）：把框挪回去，或在波形上重新单击锁定")
                         .arg(dLockT, 0, 'f', 1).arg(prof.dLength, 0, 'f', 1);
        return res;
    }
    if (bPosition && params.lockSigma() > 0.0) {   // 20261103 ZJH 锁定了（波形上单击过）
        edgescan::Lock lock;                                // 20261103 ZJH 锁定参数
        lock.nChannel = nChMode < 0 ? 0 : nChMode;
        lock.nPolarity = params.lockPolarity();
        lock.dSigma = params.lockSigma();
        lock.dPosition = dLockT;                         // 20261103 ZJH 此刻在框上的位置
        lock.dContrast = params.lockContrast();
        lock.dPosTol = params.lockTol() * dTolScale;     // 20261103 ZJH 基准带尺度时容差跟着缩放
        lock.dMinContrastRatio = params.lockContrast() > 0.0 ? edgescan::kLockContrastRatio : 0.0;   // 20261103 ZJH 记着对比度才查
        res.nChannel = lock.nChannel;
        res.dSigma = lock.dSigma;
        const edgescan::Measured m = edgescan::measureLocked(prof, lock, params.minSnr());   // 20261103 ZJH 量
        if (!m.bFound) {   // 20261103 ZJH 同极性的边一条都没有
            res.strWhy = QCoreApplication::translate("CaliperTool", "锁定的那条边不见了（框里一条%1的边都没有）：缺料、遮挡或打光变了").arg(polarityText(lock.nPolarity));
            return res;
        }
        res.dShowT = m.dPosition;   // 20261103 ZJH 找到了：不可靠也在波形上画出来
        if (m.nFail == 2) res.strWhy = QCoreApplication::translate("CaliperTool", "边太弱：信噪比 %1 < 门槛 %2").arg(m.dSnr, 0, 'f', 1).arg(params.minSnr(), 0, 'f', 1);
        else if (m.nFail == 3) res.strWhy = QCoreApplication::translate("CaliperTool", "锁定的边对比度只剩锁定时的 %1%：多半抓到了旁边较弱的边").arg(100.0 * m.dContrast / std::max(1e-6, lock.dContrast), 0, 'f', 0);
        else if (m.nFail == 4) res.strWhy = QCoreApplication::translate("CaliperTool", "有两条差不多的边（另一条在框起点 %1 px 处）：在波形上单击要量的那条").arg(m.dOther, 0, 'f', 1);
        if (!m.bReliable) return res;   // 20261103 ZJH 不可靠：不给数
        res.vecEdges.push_back(edgescan::Edge{m.dPosition, lock.nPolarity, m.dSnr, lock.dSigma, lock.nChannel, m.dContrast});
        res.dEdgeSnr = m.dSnr;
        return res;
    }
    // 20261103 ZJH 没锁：按规则选（首边 / 末边 / 最强 / 离框中心最近；指定了位置但没锁全 = 离那个位置最近）
    edgescan::EdgeRule rule = edgescan::EdgeRule::Center;   // 20261103 ZJH 缺省离中心最近
    double dRef = 0.5 * prof.dLength;                        // 20261103 ZJH 参考点 = 框中心
    if (strSel == QStringLiteral("first")) rule = edgescan::EdgeRule::First;
    else if (strSel == QStringLiteral("last")) rule = edgescan::EdgeRule::Last;
    else if (strSel == QStringLiteral("strongest")) rule = edgescan::EdgeRule::Strongest;
    else if (bPosition) { rule = edgescan::EdgeRule::Position; dRef = dLockT; }
    const int nPolUse = bPosition ? params.lockPolarity() : nPol;   // 20261103 ZJH 记着极性就用它
    const edgescan::ChannelPick cp = edgescan::pickBothChannels(prof, nChMode, nPolUse, 0.0, rule, dRef, dLearnSnr);   // 20261103 ZJH 选
    res.nChannel = cp.nChannel;
    if (!cp.pick.bOk) { res.strWhy = pickFailText(cp.pick, nPolUse); return res; }   // 20261103 ZJH 选不到
    res.dSigma = cp.pick.dSigma;
    res.dShowT = cp.pick.dPosition;
    if (cp.pick.dSnr < params.minSnr()) {   // 20261103 ZJH 信噪比不够：不可靠
        res.strWhy = QCoreApplication::translate("CaliperTool", "边太弱：信噪比 %1 < 门槛 %2").arg(cp.pick.dSnr, 0, 'f', 1).arg(params.minSnr(), 0, 'f', 1);
        return res;
    }
    res.vecEdges.push_back(edgescan::Edge{cp.pick.dPosition, cp.pick.nPolarity, cp.pick.dSnr, cp.pick.dSigma, cp.nChannel, cp.pick.dContrast});
    res.dEdgeSnr = cp.pick.dSnr;
    return res;
}

// 20261103 ZJH 自动档边对：灰度通道上全部站得住的边按位置排好，相邻反极性配对（同 measure_pairs）；首对 / 末对只出一对，最宽 / 全部出全部
AutoResult autoPairs(const edgescan::Profile& prof, const CaliperParams& params) {
    AutoResult res;   // 20261103 ZJH 结果
    std::vector<edgescan::Edge> vecAll = edgescan::listEdges(prof, 0, std::min(edgescan::kMinLearnSnr, params.minSnr()));   // 20261103 ZJH 全部边（选边门槛跟着信噪比门槛降）
    std::vector<edgescan::Edge> vecOk;   // 20261103 ZJH 过信噪比门槛的
    for (const edgescan::Edge& e : vecAll) if (e.dSnr >= params.minSnr()) vecOk.push_back(e);
    res.vecCandidates = vecOk;   // 20261103 ZJH 波形标可选用
    std::vector<edgescan::EdgePair> vecPairs = edgescan::pairEdges(vecOk, polarityOf(params.transition()));   // 20261103 ZJH 配对
    if (vecPairs.empty()) {   // 20261103 ZJH 凑不成：说清框里有几条、各什么极性
        int nUp = 0, nDown = 0;   // 20261103 ZJH 两种极性各几条
        for (const edgescan::Edge& e : vecOk) (e.nPolarity > 0 ? nUp : nDown) += 1;
        if (vecOk.empty()) res.strWhy = QCoreApplication::translate("CaliperTool", "量不到边对：框里没有清楚的边（信噪比都不到 %1）——框要跨过两条边").arg(params.minSnr(), 0, 'f', 1);
        else res.strWhy = QCoreApplication::translate("CaliperTool", "量不到边对：框里只找到 %1 条边（暗→亮 %2 条、亮→暗 %3 条），边对要一条暗→亮加一条亮→暗"
                                                                     "（边极性定了先哪一种）——把框拉长跨过两条边，或改成「单边找位」")
                              .arg(static_cast<int>(vecOk.size())).arg(nUp).arg(nDown);
        if (!vecOk.empty()) res.dSigma = vecOk.front().dSigma;   // 20261103 ZJH 波形按第一条边的尺度画
        return res;
    }
    if (params.pairSelect() == QStringLiteral("first")) vecPairs.resize(1);   // 20261103 ZJH 首对
    else if (params.pairSelect() == QStringLiteral("last")) vecPairs.erase(vecPairs.begin(), vecPairs.end() - 1);   // 20261103 ZJH 末对
    for (const edgescan::EdgePair& pr : vecPairs) { res.vecEdges.push_back(pr.first); res.vecEdges.push_back(pr.second); }   // 20261103 ZJH 展开
    res.dSigma = vecPairs.front().first.dSigma;   // 20261103 ZJH 波形按第一对的尺度画
    res.dEdgeSnr = std::min(vecPairs.front().first.dSnr, vecPairs.front().second.dSnr);   // 20261103 ZJH 第一对里弱的那条
    return res;
}

// 20261103 ZJH 一列 double → 结果表的列表
QVariantList listOf(const std::vector<double>& vec) {
    QVariantList lst;            // 20261103 ZJH 结果
    lst.reserve(static_cast<qsizetype>(vec.size()));
    for (double d : vec) lst.push_back(d);   // 20261103 ZJH 逐个搬
    return lst;
}

// 20261103 ZJH 波形公共部分：区域图、外延、长度
QVariantMap waveBase(const Sampled& smp) {
    QVariantMap m;   // 20261103 ZJH 波形
    m.insert(QStringLiteral("pad"), smp.prof.nPad);
    m.insert(QStringLiteral("length"), smp.prof.dLength);
    m.insert(QStringLiteral("rows"), smp.nRows);
    m.insert(QStringLiteral("cols"), smp.nCols);
    m.insert(QStringLiteral("strip64"), QString::fromLatin1(smp.baStrip.toBase64()));   // 20261103 ZJH base64：结果表进 JSON 也不坏
    return m;
}

// 20261103 ZJH 自动档的波形（同 DEMO caliperWaveform）：投影 = 选中通道，滤波 = 选中尺度的尺度归一化导数，门槛 = 信噪比门槛 × 局部噪声；
// 每个峰按「指定位置 = 它」试选一次，选中的就是它才算可选，并带上单击锁定要写的那几个值（ls 尺度、lc 对比度、lt 位置容差、lm 信噪比门槛）
// fnRef(t) = 框上位置 t 的点在参考图上的坐标（锁边写 lockRow / lockCol 用）；dLockT = 锁定的边此刻在框上的位置（< 0 = 没锁）
QVariantMap waveAuto(const Sampled& smp, const AutoResult& res, const CaliperParams& params, bool bPos, const std::vector<edgescan::Edge>& vecPairEdges,
                     const std::function<QPointF(double)>& fnRef, double dLockT) {
    const edgescan::Profile& prof = smp.prof;                                     // 20261103 ZJH 剖面
    const std::vector<double>& vecVals = prof.channel(res.nChannel);              // 20261103 ZJH 投影
    const std::vector<double> vecFilt = edgescan::scaleNormalizedDerivative(vecVals, res.dSigma);   // 20261103 ZJH 滤波
    const std::vector<double> vecNoise = edgescan::localNoise(vecFilt, res.dSigma);   // 20261103 ZJH 局部噪声
    std::vector<double> vecEnv(vecNoise.size());   // 20261103 ZJH 门槛包络
    for (size_t k = 0; k < vecNoise.size(); ++k) vecEnv[k] = params.minSnr() * vecNoise[k];
    const std::vector<edgescan::Candidate> vecCands = edgescan::findCandidates(vecFilt, prof, 0, vecNoise);   // 20261103 ZJH 两种极性都列
    const edgescan::ScaleBank bank = edgescan::analyzeScales(vecVals, prof);   // 20261103 ZJH 评审（性能）：各尺度只算一遍，每个峰试选共用
    QVariantList lstPeaks;   // 20261103 ZJH 峰
    for (const edgescan::Candidate& c : vecCands) {
        QVariantMap mp{{QStringLiteral("t"), c.dPosition}, {QStringLiteral("r"), c.dResponse}, {QStringLiteral("snr"), c.dSnr}};   // 20261103 ZJH 一个峰
        bool bSel = false;   // 20261103 ZJH 能不能选
        if (bPos) {   // 20261103 ZJH 单边：按「点了这里」锁一次（评审：与锁边同一个函数 lockAt——尺度、容差、门槛的算法只有一份），锁到的就是它才算可选
            edgescan::Lock lk;      // 20261103 ZJH 锁定值
            double dLockSnr = 0.0;  // 20261103 ZJH 信噪比门槛
            bSel = edgescan::lockAt(prof, res.nChannel, c.polarity(), c.dPosition, &lk, &dLockSnr, &bank)
                   && std::abs(lk.dPosition - c.dPosition) <= std::max(edgescan::kSameEdgeTol, lk.dSigma);
            if (bSel) {   // 20261103 ZJH 单击锁定要写的值
                const QPointF ptRef = fnRef(lk.dPosition);   // 20261103 ZJH 那条边在参考图上的点
                mp.insert(QStringLiteral("ls"), lk.dSigma);
                mp.insert(QStringLiteral("lc"), lk.dContrast);
                mp.insert(QStringLiteral("lt"), lk.dPosTol);
                mp.insert(QStringLiteral("lm"), dLockSnr);
                mp.insert(QStringLiteral("lp"), lk.dPosition);
                mp.insert(QStringLiteral("lr"), ptRef.y());   // 20261103 ZJH 参考图行
                mp.insert(QStringLiteral("lk"), ptRef.x());   // 20261103 ZJH 参考图列
            }
        } else {   // 20261103 ZJH 边对：是不是站得住的边之一
            for (const edgescan::Edge& e : vecPairEdges) bSel = bSel || (e.nPolarity == c.polarity() && std::abs(e.dPosition - c.dPosition) <= edgescan::kSameEdgeTol);
        }
        mp.insert(QStringLiteral("sel"), bSel);
        lstPeaks.push_back(mp);
    }
    QVariantMap m = waveBase(smp);   // 20261103 ZJH 公共部分
    m.insert(QStringLiteral("method"), QStringLiteral("auto"));
    m.insert(QStringLiteral("channel"), res.nChannel);
    m.insert(QStringLiteral("sigma"), res.dSigma);
    m.insert(QStringLiteral("gate"), params.minSnr());
    m.insert(QStringLiteral("proj"), listOf(vecVals));
    m.insert(QStringLiteral("filt"), listOf(vecFilt));
    m.insert(QStringLiteral("env"), listOf(vecEnv));
    m.insert(QStringLiteral("peaks"), lstPeaks);
    std::vector<double> vecEdgeT;   // 20261103 ZJH 量到的边
    for (const edgescan::Edge& e : res.vecEdges) vecEdgeT.push_back(e.dPosition);
    if (vecEdgeT.empty() && res.dShowT >= 0.0) vecEdgeT.push_back(res.dShowT);   // 20261103 ZJH 不可靠也画（橙色）
    m.insert(QStringLiteral("edges"), listOf(vecEdgeT));
    m.insert(QStringLiteral("reliable"), !res.vecEdges.empty());
    m.insert(QStringLiteral("edgeSnr"), res.dEdgeSnr);
    m.insert(QStringLiteral("locked"), dLockT);
    m.insert(QStringLiteral("clickable"), bPos);
    return m;
}

// 20261103 ZJH 阈值档的波形：投影 = 采样剖面，滤波 = σ 参数上的高斯一阶导（同 HALCON measure 的幅值），门槛 = 幅值阈值一条直线；
// 峰 = 幅值 ≥ 1 的局部极值（过阈值且极性对的实心）；量到的边按 HALCON 结果给（vecEdgeT）
QVariantMap waveThreshold(const Sampled& smp, const CaliperParams& params, bool bPos, const std::vector<double>& vecEdgeT,
                          const std::function<QPointF(double)>& fnRef, double dLockT) {
    const edgescan::Profile& prof = smp.prof;   // 20261103 ZJH 剖面
    const double dSigma = params.sigma();       // 20261103 ZJH HALCON 的 σ
    std::vector<double> vecFilt = edgescan::scaleNormalizedDerivative(prof.vecValues, dSigma);   // 20261103 ZJH σ·导数
    for (double& d : vecFilt) d /= dSigma;      // 20261103 ZJH 去掉 σ：= 平滑后剖面的导数（HALCON 幅值的口径）
    // 20261103 ZJH 「噪声」= 0.5：候选门（信噪比 ≥ 2）落在幅值 ≥ 1 上——同 HALCON 阈值的下限（评审：原来 = 1，幅值 1–2 的峰列不出来）
    const std::vector<double> vecOne(vecFilt.size(), 0.5);
    const int nPol = polarityOf(params.transition());        // 20261103 ZJH 边极性
    QVariantList lstPeaks;   // 20261103 ZJH 峰
    for (const edgescan::Candidate& c : edgescan::findCandidates(vecFilt, prof, 0, vecOne)) {
        const bool bSel = std::abs(c.dResponse) >= params.threshold() && (nPol == 0 || c.polarity() == nPol);   // 20261103 ZJH 过阈值且极性对
        const QPointF ptRef = fnRef(c.dPosition);   // 20261103 ZJH 这个峰在参考图上的点（单击锁定写它）
        lstPeaks.push_back(QVariantMap{{QStringLiteral("t"), c.dPosition}, {QStringLiteral("r"), c.dResponse}, {QStringLiteral("snr"), std::abs(c.dResponse)},
                                       {QStringLiteral("sel"), bSel}, {QStringLiteral("lr"), ptRef.y()}, {QStringLiteral("lk"), ptRef.x()}});
    }
    QVariantMap m = waveBase(smp);   // 20261103 ZJH 公共部分
    m.insert(QStringLiteral("method"), QStringLiteral("threshold"));
    m.insert(QStringLiteral("channel"), 0);
    m.insert(QStringLiteral("sigma"), dSigma);
    m.insert(QStringLiteral("gate"), params.threshold());
    m.insert(QStringLiteral("proj"), listOf(prof.vecValues));
    m.insert(QStringLiteral("filt"), listOf(vecFilt));
    m.insert(QStringLiteral("env"), listOf(std::vector<double>(vecFilt.size(), params.threshold())));   // 20261103 ZJH 一条直线
    m.insert(QStringLiteral("peaks"), lstPeaks);
    m.insert(QStringLiteral("edges"), listOf(vecEdgeT));
    m.insert(QStringLiteral("reliable"), !vecEdgeT.empty());
    m.insert(QStringLiteral("edgeSnr"), 0.0);
    m.insert(QStringLiteral("locked"), dLockT);
    m.insert(QStringLiteral("clickable"), bPos);
    return m;
}

// 20261103 ZJH 阈值档没量到时的诊断：同一句柄按阈值 1 取回全部边，数过阈值的各极性几条、最强多少，说清该改什么
QString thresholdDiag(const HalconCpp::HMeasure& measure, const HalconCpp::HImage& img, const CaliperParams& params, bool bPairs) {
    HalconCpp::HTuple r, c, a, d;   // 20261103 ZJH 全部边
    measure.MeasurePos(img, params.sigma(), 1.0, "all", "all", &r, &c, &a, &d);
    double dMax = 0.0;            // 20261103 ZJH 最强幅值
    int nUp = 0, nDown = 0;       // 20261103 ZJH 过阈值的两种极性各几条
    for (Hlong i = 0; i < a.Length(); ++i) {
        const double dAmp = a[i].D();   // 20261103 ZJH 带符号幅值
        dMax = std::max(dMax, std::abs(dAmp));
        if (std::abs(dAmp) >= params.threshold()) (dAmp > 0.0 ? nUp : nDown) += 1;
    }
    if (a.Length() == 0) return QCoreApplication::translate("CaliperTool", "框里一条边都没有（幅值都不到 1）——框要跨过边");
    if (nUp + nDown == 0) return QCoreApplication::translate("CaliperTool", "框里最强的边幅值 %1，低于阈值——阈值调低，或改用「自动」找边").arg(dMax, 0, 'f', 1);
    if (!bPairs) {   // 20261103 ZJH 单边：过阈值的边有，只是极性不对
        return QCoreApplication::translate("CaliperTool", "过阈值的边有 %1 条（暗→亮 %2、亮→暗 %3），没有%4的——改边极性")
            .arg(nUp + nDown).arg(nUp).arg(nDown).arg(polarityText(polarityOf(params.transition())));
    }
    return QCoreApplication::translate("CaliperTool", "过阈值的边只有 %1 条（暗→亮 %2、亮→暗 %3），边对要一条暗→亮加一条亮→暗——把框拉长跨过两条边、阈值调低，或改成「单边找位」")
        .arg(nUp + nDown).arg(nUp).arg(nDown);
}
}
// 20261031 ZJH 声明本节点写进结果表的全部输出字段：名字、显示名、类型、单位与列表的轴
QVector<abi::FieldDesc> CaliperTool::outputFields() const {
    // 20260910 ZJH T2 P1：value 在边对模式是宽度、在单边模式是「边相对框中心的有符号位置」，所以显示名取中性的「量测值」；
    // amplitude 只有单边模式写，count/distances 只有边对模式写——下游（判定、清单、外发）按键名取，取不到的按缺字段处理
    // 20260910 ZJH 终审修复波 Minor：distances 一次量测可能有多对边、bMultiRow=true，nType 应为 QVariantList
    // 才与 texts/types/items 等其它多行字段一致；原先写成 Double 是笔误
    return {field("value", "量测值", QMetaType::Double, "px"), field("edge1Row", "边1行", QMetaType::Double, "px"), field("edge1Col", "边1列", QMetaType::Double, "px"),
            field("edge2Row", "边2行", QMetaType::Double, "px"), field("edge2Col", "边2列", QMetaType::Double, "px"),
            // 20261110 ZJH 边线方向：几何运算把卡尺当「线」用时，边点加这个方向（垂直于量测方向的单位向量）与半长就是那条边的线段
            field("edgeDirRow", "边线方向行分量", QMetaType::Double), field("edgeDirCol", "边线方向列分量", QMetaType::Double),
            field("edgeHalfLen", "边线半长", QMetaType::Double, "px"),
            field("amplitude", "边幅值", QMetaType::Double), field("count", "边对数", QMetaType::Int), listField("distances", "全部边对宽度", QMetaType::Double, "px", "pair"),
            // 20260913 ZJH M6b / U-06 调参辅助：三个列表只在「输出幅值曲线」打开时才写，缺省是空表。
            // x 轴口径统一成**剖面下标**——候选位置与剖面用同一套坐标，界面才能把阈值线、剖面曲线、
            // 候选点画在同一张图上；若候选给的是图像坐标，界面还得自己换算一遍，换算口径一分岔就对不齐
            listField("profile", "灰度剖面", QMetaType::Double, "", ""),
            listField("edgePos", "边候选位置", QMetaType::Double, "", ""),
            listField("edgeAmp", "边候选幅值", QMetaType::Double, "", ""),
            // 20261021 ZJH Q16a-P2（设计 R2，MERLIC Measure Row Spacing）：一排等距物的间隙宽与中心距，同轴 gap（比边对少一个）；
            // 拿到两对以上（取对 = 最宽 / 全部）才有，否则空表与 NaN
            listField("gaps", "间隙宽", QMetaType::Double, "px", "gap"),
            listField("pitches", "中心距", QMetaType::Double, "px", "gap"),
            field("pitchMean", "平均节距", QMetaType::Double, "px"), field("pitchMin", "最小节距", QMetaType::Double, "px"),
            field("pitchMax", "最大节距", QMetaType::Double, "px"),
            // 20261103 ZJH 卡尺波形（用户 11-03 照 DEMO）：试跑出幅值曲线时才写，一个 map——区域图 / 投影 / 滤波 / 门槛 / 峰 / 量到的边，键见 waveAuto / waveThreshold
            listField("wave", "波形", QMetaType::QVariantMap),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
// 20261031 ZJH 跑一帧卡尺：先把输出清成缺省，再量边、判上下限、写结果与叠加。量不到边是业务 NG（状态 Ok），HALCON 异常才记 Failed
abi::ToolStatus CaliperTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的数值占位
    // 20261031 ZJH 每轮开头先把全部输出写成缺省，早退时下游读不到上一帧的值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 判定先记不通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dNaN});        // 20261031 ZJH 量测值先记 NaN
    // 20260910 ZJH T2 P1 在场性：count/distances/amplitude 每轮先写成「没量到」的样子再让分支去覆盖。
    // 不先写的话，上一帧或上一次换模式留下的旧值会一直挂在结果表里被下游当成本帧的数——这类串帧最难查
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("distances"), {});  // 20261031 ZJH 全部边对宽度清空
    // 20260913 ZJH U-06 三个列表同样预写成空表：关掉这个开关时下游读到的就是"没有"，
    // 而不是上一帧调参时留下的那一条曲线
    for (const char* szKey : {"profile", "edgePos", "edgeAmp"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    table.setScalar(ctx.strNode, QStringLiteral("wave"), {});   // 20261103 ZJH 波形同样预写成空表
    table.setScalar(ctx.strNode, QStringLiteral("amplitude"), {dNaN});  // 20261031 ZJH 单边幅值先记 NaN
    // 20260910 ZJH 修复轮 1 在场性对称：四个边坐标也一起预写 NaN。原来它们只在量到边时才写，于是
    // 「边对模式量到 → 切单边模式（不写 edge2*）」或「上一帧量到、这一帧量不到」时，旧坐标会一直留在
    // 结果表里被下游当成本帧的边——比 value 残留更隐蔽，因为 value/ok 看着都对，只有边坐标是上一帧的
    table.setScalar(ctx.strNode, QStringLiteral("edge1Row"), {dNaN}); table.setScalar(ctx.strNode, QStringLiteral("edge1Col"), {dNaN});
    // 20261031 ZJH 第二条边的行列也先记 NaN
    table.setScalar(ctx.strNode, QStringLiteral("edge2Row"), {dNaN}); table.setScalar(ctx.strNode, QStringLiteral("edge2Col"), {dNaN});
    // 20261110 ZJH 边线方向与半长同样先记 NaN，早退（没有输入图、HALCON 异常）时下游读不到上一帧的方向
    for (const char* szKey : {"edgeDirRow", "edgeDirCol", "edgeHalfLen"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20261021 ZJH Q16a-P2：行间距每轮开头同样预写成「没有」（空表 / NaN），不留上一帧的节距
    table.setScalar(ctx.strNode, QStringLiteral("gaps"), {});
    table.setScalar(ctx.strNode, QStringLiteral("pitches"), {});  // 20261031 ZJH 中心距清空
    // 20261031 ZJH 平均 / 最小 / 最大节距先记 NaN
    for (const char* szKey : {"pitchMean", "pitchMin", "pitchMax"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    const bool bPos = m_params.mode() == QStringLiteral("pos");   // 20260910 ZJH 单边找位（measure_pos）还是边对量宽（measure_pairs）
    // 20261031 ZJH 表里没有输入图：接线错误，报 BadInput 并点名是哪个键
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("CaliperTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {  // 20261031 ZJH HALCON 调用全包在里面，异常转成 Failed
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取本帧输入图
        const Rect2 roi = m_params.roi();  // 20261031 ZJH 参考图坐标下的量测矩形
        // 20260903 ZJH ROI 定义在参考图坐标：中心经基准系变换，方向角加上基准系旋转
        // 20260909 ZJH T2 P1：ROI 中心过基准系统一走**像素口径**（abi::transformBasePoint），与形状匹配叠加轮廓
        // 用的 AffineTransContourXld 同口径；旧代码这里用 AffineTransPoint2d，基准系一带旋转就差整 1 px。
        // 口径判定与 HALCON 两个重载的形态说明见 abi/BaseTransform.h 与 src/tests/TestBaseTransform.cpp
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        const double dRow = ptBase.dRow;  // 20261031 ZJH 本帧量测框中心行
        const double dCol = ptBase.dCol;  // 20261031 ZJH 本帧量测框中心列
        const double dPhi = roi.dPhi + abi::rotationOfBase(ctx.hoBase);  // 20261031 ZJH 方向角加上基准系的旋转
        // 20260912 ZJH A1-T4：量测框的两个半长也要跟着基准系的**尺度**走。此前只有中心过了基准系
        //（transformBasePoint 套的是整个矩阵，含尺度，所以中心一直是对的）、方向角加了基准系旋转，
        // 半长原样不动——基准系一旦带尺度（形状匹配 scaleMode=iso/aniso 时 hom_mat_2d 里就有），
        // 零件大了一圈而量测框还是原来那么大，边可能整个落到框外，现场看到的是「定位明明对着，却量不到边」。
        // lengthScaleOfBase 传的是**参考图坐标里的** roi.dPhi（不是上面已经加过基准系旋转的 dPhi）：
        // 助手要的是「参考系里这两个方向」，旋转由它内部的矩阵自己带。刚体基准系下两个倍数恒为 1，
        // 既有的纯平移/纯旋转方案一个数都不变（判据见 TestBaseTransform.cpp 的 A1 用例第 ① 段）
        const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(ctx.hoBase, roi.dPhi);
        const double dLen1 = roi.dLen1 * scBase.dAlongLen1;  // 20261031 ZJH 沿量测方向的半长按基准系尺度缩放
        const double dLen2 = roi.dLen2 * scBase.dAlongLen2;  // 20261031 ZJH 垂直方向的半长同样缩放
        // 20260904 ZJH 终审 I2：量测框先做出图预检。零件缺失、来料偏位、形状匹配定位到别处，都会让变换后的框飞出图外——
        // 这是**正常业务情形**，不是设备故障。原来这条路径直接撞进 HALCON 的 #3022，被下面的 catch 记成 Failed：
        // 现场看到的是一串英文错误码而不是「框超出图像」，S1-b 的 RailBar 会画成故障色而不是 NG 色，notOk 统计也串味。
        // 预检不成立时按业务 NG 走：value=NaN、ok=false、状态 Ok，并**照常画出量测框**——现场一眼看得见框飞哪去了
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const bool bOutside = centerOutsideImage(dRow, dCol, dWidth, dHeight);  // 20261031 ZJH 中心出图即框被推出图外，按业务 NG 走
        QVector<abi::OverlayItem> ov{rectOverlay(dRow, dCol, dPhi, dLen1, dLen2)};  // 20261031 ZJH 叠加先放量测框本身，出图时也照画
        // 20261110 ZJH 边线方向：量测主轴是 (行 -sinφ, 列 cosφ)，边垂直于它，单位方向就是 (行 cosφ, 列 sinφ)（与 edgeOverlay 画的短线同向）；半长取量测框垂直方向的半长
        table.setScalar(ctx.strNode, QStringLiteral("edgeDirRow"), {std::cos(dPhi)});   // 20261110 ZJH 边线方向的行分量
        table.setScalar(ctx.strNode, QStringLiteral("edgeDirCol"), {std::sin(dPhi)});   // 20261110 ZJH 边线方向的列分量
        table.setScalar(ctx.strNode, QStringLiteral("edgeHalfLen"), {dLen2});             // 20261110 ZJH 边线半长（像素）
        // 20260910 ZJH r1/c1/a1 两个模式共用（单边＝那条边，边对＝第一条边）；r2/c2/a2/intra/inter 只有边对模式写，
        // posDist 是 measure_pos 的 Distance 出参（相邻边间距），本算子不用它，但 HALCON 要求给个接收处
        HalconCpp::HTuple r1, c1, a1, r2, c2, a2, intra, inter, posDist;
        double dValue = dNaN;                        // 20261031 ZJH 本帧量测值，没量到保持 NaN
        const bool bAuto = m_params.method() == QStringLiteral("auto");   // 20261103 ZJH 自动找边（多尺度 + 信噪比）还是阈值（HALCON）
        AutoResult autoRes;   // 20261103 ZJH 自动档结果（没量到时报它的原因）
        QString strDiag;      // 20261103 ZJH 阈值档没量到时的诊断（框里有几条边、各什么极性、最强多少）
        double dPitchMin = dNaN, dPitchMax = dNaN;   // 20261021 ZJH Q16a-P2：节距最小 / 最大（不足两对 NaN）
        Hlong nPick = -1;  // 20261031 ZJH 选中的边或边对的下标，-1 = 没量到
        if (!bOutside) {   // 20261031 ZJH 框中心在图内才量，出图时跳过量测直接判 NG
            // 20260910 ZJH T2 P1：插值档位改成参数（原来写死 nearest_neighbor）。量测框一带旋转角，取样点就落在
            // 像素之间，最近邻会把亚像素信息抹平；bilinear/bicubic 更准但更慢，交给现场按精度需求选
            // 20260912 ZJH A2-T2：句柄**缓存复用**，只在框的形状/图幅/插值档变了时才重建；中心随基准系
            // 每帧漂移这一维交给 translate_measure。耗时对比见 CaliperTool.h 的表——换成双线性之后
            // 建句柄要 65 μs 而量测本身只要 6 μs，不复用的话 A2-T3 换缺省值等于把节拍拖慢一个数量级。
            // translate_measure 的边界行为已由官方文档确认（translate_measure.html）：
            //「若平移后的量测对象仍完整落在图像内就高效平移，**否则按建句柄时的参数在新参考点重新生成**」，
            // 也就是说探出图边时它自己会退化成重建，不会抛异常，我们不需要为此另写分支。
            // 20261103 ZJH 自动档与波形用的采样（自动档两端各外延一个最大核半径；阈值档只为画波形，不外延）
            Sampled smp;            // 20261103 ZJH 采样结果
            QString strSampleErr;   // 20261103 ZJH 采不成的原因
            const bool bSampled = (bAuto || m_params.outputProfile())
                                  && sampleBox(img, dRow, dCol, dPhi, dLen1, dLen2, bAuto ? edgescan::padSamples() : 0, m_params.outputProfile(), &smp, &strSampleErr);
            const double dUr = -std::sin(dPhi), dUc = std::cos(dPhi);          // 20261103 ZJH 量测主轴（行、列）
            const double dR0 = dRow - dLen1 * dUr, dC0 = dCol - dLen1 * dUc;   // 20261103 ZJH 量测起点（t = 0）
            // 20261103 ZJH 图像点 → 线上位置 t（框起点起算，沿主轴投影）
            const auto fnT = [&](double r, double c) { return (r - dR0) * dUr + (c - dC0) * dUc; };
            // 20261103 ZJH 锁定的边：参考图上的点经基准变到当前图、投到此刻的框上（挪框 / 改框长 / 基准带尺度都跟得上）；没锁 −1
            double dLockT = -1.0;
            if (m_params.edgeSelect() == QStringLiteral("position") && m_params.lockPolarity() != 0) {
                const abi::BasePoint ptLock = abi::transformBasePoint(ctx.hoBase, m_params.lockRow(), m_params.lockCol());   // 20261103 ZJH 当前图上
                dLockT = fnT(ptLock.dRow, ptLock.dCol);   // 20261103 ZJH 框上位置
            }
            // 20261103 ZJH 框上位置 t → 参考图上的点（波形里每个峰带上，单击锁定写进 lockRow / lockCol）：当前图点经基准的逆变回参考图
            const HalconCpp::HHomMat2D hoInv = ctx.hoBase.HomMat2dInvert();   // 20261103 ZJH 基准的逆
            const std::function<QPointF(double)> fnRef = [&](double dT) {
                const abi::BasePoint pt = abi::transformBasePoint(hoInv, dR0 + dT * dUr, dC0 + dT * dUc);   // 20261103 ZJH 同一套像素口径
                return QPointF(pt.dCol, pt.dRow);   // 20261103 ZJH x = 列、y = 行
            };
            // 20261103 ZJH 自动档的前提：采到了、框不太短（DEMO：< 6 px 判不了边）
            const auto fnAutoReady = [&]() {
                if (!bSampled) { autoRes.strWhy = strSampleErr; return false; }
                if (smp.prof.dLength < 6.0) { autoRes.strWhy = QCoreApplication::translate("CaliperTool", "量测框太短（< 6 px）：拉长到跨过边"); return false; }
                return true;
            };
            if (!bAuto) {   // 20261103 ZJH 阈值档才要 HALCON 量测句柄
                const QString strInterpQ = m_params.interpolation();
                const Hlong nImgW = img.Width(), nImgH = img.Height();  // 20261031 ZJH 图幅，句柄按它裁边界
                // 20261031 ZJH 能复用 = 已建好且框形状、图幅、插值档逐位相同（中心不比）
                const bool bShapeSame = m_cache.bReady && m_cache.dPhi == dPhi && m_cache.dLen1 == dLen1 && m_cache.dLen2 == dLen2
                                        && m_cache.nWidth == nImgW && m_cache.nHeight == nImgH && m_cache.strInterp == strInterpQ;
                if (!bShapeSame) {  // 20261031 ZJH 有一项变了：按当前几何重建句柄
                    const std::string strInterp = strInterpQ.toStdString();  // 20261031 ZJH HALCON 要 C 字符串
                    // 20261031 ZJH 即 gen_measure_rectangle2：按框中心、角度、两个半长、图幅与插值档建句柄
                    m_measure = HalconCpp::HMeasure(dRow, dCol, dPhi, dLen1, dLen2, nImgW, nImgH, strInterp.c_str());
                    m_cache.bReady = true;  // 20261031 ZJH 记下缓存已就绪
                    m_cache.dPhi = dPhi; m_cache.dLen1 = dLen1; m_cache.dLen2 = dLen2;  // 20261031 ZJH 记下框形状
                    m_cache.dRow = dRow; m_cache.dCol = dCol;  // 20261031 ZJH 记下句柄当前的参考点
                    m_cache.nWidth = nImgW; m_cache.nHeight = nImgH;                    // 20261031 ZJH 记下图幅
                    m_cache.strInterp = strInterpQ;            // 20261031 ZJH 记下插值档
                } else if (m_cache.dRow != dRow || m_cache.dCol != dCol) {              // 20261031 ZJH 形状没变、只是中心挪了：平移句柄即可
                    m_measure.TranslateMeasure(dRow, dCol);    // 20261031 ZJH translate_measure：句柄平移到新中心
                    m_cache.dRow = dRow; m_cache.dCol = dCol;  // 20261031 ZJH 记下新的参考点
                }
            }
            // 20260912 ZJH A2-T2：下面沿用 measure 这个名字指向缓存的句柄，避免把同一段量测代码改两遍；
            // HMeasure 是引用计数句柄，这里是**引用**不是拷贝像素，代价可忽略
            const HalconCpp::HMeasure& measure = m_measure;
            const std::string strTransition = m_params.transition().toStdString();  // 20261031 ZJH 边极性，转成 HALCON 要的 C 字符串
            if (bPos) {  // 20261031 ZJH 单边找位模式
                // 20260910 ZJH 单边找位：只有「一条边」，量的是它相对量测框中心的有符号位置。
                // 「最强」HALCON 的 Select 里没有这一档，所以先用 all 把全部边取回来，再按 |Amplitude| 自己挑
                const bool bStrongest = m_params.edgeSelect() == QStringLiteral("strongest");
                // 20261103 ZJH 离框中心最近 / 指定位置：HALCON 的 Select 也没有，同最强档先取全部再挑
                const bool bNearest = m_params.edgeSelect() == QStringLiteral("center") || m_params.edgeSelect() == QStringLiteral("position");
                // 20261031 ZJH 传给 HALCON 的 Select：最强档先取全部，其余照参数取首边或末边
                const char* szSelect = (bStrongest || bNearest) ? "all" : (m_params.edgeSelect() == QStringLiteral("last") ? "last" : "first");
                if (bAuto) {   // 20261103 ZJH 自动：多尺度 + 信噪比选一条，可靠才给（不可靠的原因留着报）
                    if (fnAutoReady()) autoRes = autoPos(smp.prof, m_params, dLockT, scBase.dAlongLen1);
                    // 20261103 ZJH 评审：DEMO 的纹理边自动加宽——选到 / 锁的是纹理边、框半宽不到 15 时按半宽 15 再采一次（粗糙度要在足够长的一段边上统计才稳；
                    // DEMO 实测半宽 5–10 时 68 张里 8–19 张判不可靠、≥ 15 为 0）。没锁：同一条边、信噪比不降才用；锁了：一律按加宽的量（锁的时候就是加宽量的）
                    const bool bLockedTexture = m_params.edgeSelect() == QStringLiteral("position") && m_params.lockPolarity() != 0 && m_params.lockSigma() > 0.0
                                                && m_params.channel() == QStringLiteral("texture");
                    if (fnAutoReady() && dLen2 < 15.0 && (bLockedTexture || (autoRes.nChannel == 1 && !autoRes.vecEdges.empty()))) {
                        Sampled smpW;          // 20261103 ZJH 加宽后的采样
                        QString strWideErr;    // 20261103 ZJH 采不成就保持原宽度
                        if (sampleBox(img, dRow, dCol, dPhi, dLen1, 15.0, edgescan::padSamples(), m_params.outputProfile(), &smpW, &strWideErr)) {
                            const AutoResult resW = autoPos(smpW.prof, m_params, dLockT, scBase.dAlongLen1, 1);   // 20261103 ZJH 纹理通道重选
                            const bool bSame = !resW.vecEdges.empty() && !autoRes.vecEdges.empty() && resW.vecEdges.front().nPolarity == autoRes.vecEdges.front().nPolarity
                                               && std::abs(resW.vecEdges.front().dPosition - autoRes.vecEdges.front().dPosition) <= std::max(edgescan::kSameEdgeTol, autoRes.vecEdges.front().dSigma)
                                               && resW.vecEdges.front().dSnr >= autoRes.vecEdges.front().dSnr;   // 20261103 ZJH 同一条边、信噪比不降
                            if (bLockedTexture || bSame) { autoRes = resW; smp = smpW; }   // 20261103 ZJH 用加宽的（波形也画加宽的）
                        }
                    }
                    for (const edgescan::Edge& e : autoRes.vecEdges) {   // 20261103 ZJH 量到的那一条换成图像坐标与边幅值
                        r1.Append(HalconCpp::HTuple(dR0 + e.dPosition * dUr)); c1.Append(HalconCpp::HTuple(dC0 + e.dPosition * dUc));
                        a1.Append(HalconCpp::HTuple(e.nPolarity * e.dContrast * kStepFromResponse));   // 20261103 ZJH 带符号的灰度台阶估计
                    }
                } else {
                    // 20261031 ZJH measure_pos：沿量测方向找边，出边点行列、幅值与相邻边间距
                    measure.MeasurePos(img, m_params.sigma(), m_params.threshold(), strTransition.c_str(), szSelect, &r1, &c1, &a1, &posDist);
                }
                if (a1.Length() > 0) {  // 20261031 ZJH 至少找到一条边
                    nPick = 0;          // 20261031 ZJH 先取第一条（首边 / 末边档 HALCON 只回一条；自动档只给一条）
                    // 20260910 ZJH 严格大于：并列时保留先出现的那条（HALCON 沿量测方向出边，先出现＝更靠近框起点）
                    if (bStrongest) { for (Hlong i = 1; i < a1.Length(); ++i) if (std::abs(a1[i].D()) > std::abs(a1[nPick].D())) nPick = i; }
                    if (bNearest && !bAuto) {   // 20261103 ZJH 阈值档离中心 / 指定位置最近：按线上位置挑（并列留先出现的）
                        const double dRef = dLockT >= 0.0 ? dLockT : dLen1;   // 20261103 ZJH 参考点：锁定的边此刻在框上的位置，没锁取框中心
                        for (Hlong i = 1; i < a1.Length(); ++i) {
                            if (std::abs(fnT(r1[i].D(), c1[i].D()) - dRef) < std::abs(fnT(r1[nPick].D(), c1[nPick].D()) - dRef)) nPick = i;
                        }
                    }
                    // 20260910 ZJH 有符号位置：把「框中心→边」这个向量投影到量测方向（dPhi 已含基准系旋转）。
                    // 正号＝沿量测方向在框中心之后，负号＝之前；只取投影而不取欧氏距离，才分得出前后、才好设上下限。
                    // 20260913 ZJH M6b 修复：行分量的符号原来写成 `+sin`，**反了**。
                    // rect2 的主轴方向是 (−sinφ, cosφ)——gen_rectangle2 的角点就是这么算的，扫描也从
                    // t=−Length1 走到 +Length1——所以投影是 Δcol·cosφ **−** Δrow·sinφ。
                    // 为什么一直没被照出来：既有的有符号用例只有一条，用的是 φ=0 的水平框，那时 sinφ=0、
                    // 行分量根本不参与，两种写法给出完全相同的数。写卡尺阵列（A-15）推导量测方向时才发现。
                    // 回归保护见 TestCaliper.cpp「单边找位在带角度的框上符号正确」那条用例（φ=90°，行分量是全部）
                    dValue = (c1[nPick].D() - dCol) * std::cos(dPhi) - (r1[nPick].D() - dRow) * std::sin(dPhi);
                } else if (!bAuto) {   // 20261103 ZJH 阈值档没量到：数一下框里的边，说清为什么
                    strDiag = thresholdDiag(measure, img, m_params, false);
                }
            } else {  // 20261031 ZJH 边对量宽模式
                // 20261031 ZJH 传给 HALCON 的 Select：首对 / 末对照传，最宽与全部都取回全部边对
                const char* szSelect = m_params.pairSelect() == QStringLiteral("first") ? "first" : m_params.pairSelect() == QStringLiteral("last") ? "last" : "all";
                if (bAuto) {   // 20261103 ZJH 自动：站得住的边相邻反极性配对，展开成与 measure_pairs 同样的几列
                    if (fnAutoReady()) autoRes = autoPairs(smp.prof, m_params);
                    for (size_t i = 0; i + 1 < autoRes.vecEdges.size(); i += 2) {   // 20261103 ZJH 每对两条
                        const edgescan::Edge& e1 = autoRes.vecEdges[i];
                        const edgescan::Edge& e2 = autoRes.vecEdges[i + 1];
                        r1.Append(HalconCpp::HTuple(dR0 + e1.dPosition * dUr)); c1.Append(HalconCpp::HTuple(dC0 + e1.dPosition * dUc));
                        a1.Append(HalconCpp::HTuple(e1.nPolarity * e1.dContrast * kStepFromResponse));
                        r2.Append(HalconCpp::HTuple(dR0 + e2.dPosition * dUr)); c2.Append(HalconCpp::HTuple(dC0 + e2.dPosition * dUc));
                        a2.Append(HalconCpp::HTuple(e2.nPolarity * e2.dContrast * kStepFromResponse));
                        intra.Append(HalconCpp::HTuple(e2.dPosition - e1.dPosition));   // 20261103 ZJH 对内宽度
                        if (i >= 2) inter.Append(HalconCpp::HTuple(e1.dPosition - autoRes.vecEdges[i - 1].dPosition));   // 20261103 ZJH 与上一对的间隙
                    }
                } else {
                    // 20261031 ZJH measure_pairs：出每对两条边的行列与幅值、对内宽度 intra、相邻对间隙 inter
                    measure.MeasurePairs(img, m_params.sigma(), m_params.threshold(), strTransition.c_str(), szSelect, &r1, &c1, &a1, &r2, &c2, &a2, &intra, &inter);
                    if (intra.Length() == 0) strDiag = thresholdDiag(measure, img, m_params, true);   // 20261103 ZJH 没量到：说清为什么
                }
                // 20260910 ZJH T2 P1 全部边对输出：value 只报选中的那一对，count/distances 把 HALCON 原样返回的
                // 全部边对交出去（顺序即 HALCON 顺序，沿量测方向）。栅格/齿距这类「一次量一排」的活靠它，不必开 N 个卡尺
                QVariantList lstDistances;
                for (Hlong i = 0; i < intra.Length(); ++i) lstDistances.push_back(intra[i].D());  // 20261031 ZJH 全部边对的宽度原样收集
                // 20261031 ZJH 边对数写进结果表
                table.setScalar(ctx.strNode, QStringLiteral("count"), {static_cast<int>(intra.Length())});
                table.setScalar(ctx.strNode, QStringLiteral("distances"), lstDistances);          // 20261031 ZJH 全部边对宽度写进结果表
                if (intra.Length() > 0) {  // 20261031 ZJH 至少量到一对边
                    nPick = 0;             // 20261031 ZJH 先选第一对（首对 / 末对档只回一对）
                    if (m_params.pairSelect() == QStringLiteral("widest")) { for (Hlong i = 1; i < intra.Length(); ++i) if (intra[i].D() > intra[nPick].D()) nPick = i; }   // 20260903 ZJH 「最宽」HALCON 没有，从 all 里挑
                    dValue = intra[nPick].D();  // 20261031 ZJH 量测值 = 选中那一对的宽度
                    if (m_params.pairSelect() == QStringLiteral("all")) {   // 20261021 ZJH Q16a-P2（取舍 A-d）：「全部」的量测值 = 全部宽度的均值（边坐标仍报第一对）
                        double dSum = 0.0;      // 20261031 ZJH 全部宽度之和
                        for (Hlong i = 0; i < intra.Length(); ++i) dSum += intra[i].D();  // 20261031 ZJH 累加每一对的宽度
                        dValue = dSum / static_cast<double>(intra.Length());              // 20261031 ZJH 取均值作量测值
                    }
                }
                // 20261021 ZJH Q16a-P2（设计 R2）：两对以上出行间距——间隙宽 = HALCON 的 InterDistance（第 i 对第二条边到第 i+1 对第一条边），
                // 中心距 = 相邻两对中点沿量测方向的投影差（与单边找位同一条投影公式：Δcol·cosφ − Δrow·sinφ）
                if (intra.Length() >= 2) {
                    QVariantList lstGaps, lstPitches;   // 20261021 ZJH 同轴 gap，比边对少一个
                    double dSum = 0.0;                  // 20261021 ZJH 节距之和（求均值）
                    for (Hlong i = 0; i + 1 < intra.Length(); ++i) {               // 20261031 ZJH 逐个相邻对：第 i 对与第 i+1 对
                        if (i < inter.Length()) lstGaps.push_back(inter[i].D());   // 20261021 ZJH HALCON 给的就是 N−1 个
                        const double dRowA = 0.5 * (r1[i].D() + r2[i].D()), dColA = 0.5 * (c1[i].D() + c2[i].D());           // 20261021 ZJH 第 i 对中点
                        const double dRowB = 0.5 * (r1[i + 1].D() + r2[i + 1].D()), dColB = 0.5 * (c1[i + 1].D() + c2[i + 1].D());   // 20261021 ZJH 第 i+1 对中点
                        const double dPitch = (dColB - dColA) * std::cos(dPhi) - (dRowB - dRowA) * std::sin(dPhi);   // 20261021 ZJH 沿量测方向（HALCON 按量测方向出对，为正）
                        lstPitches.push_back(dPitch);  // 20261031 ZJH 收进中心距列表
                        dSum += dPitch;                // 20261031 ZJH 累加，后面求均值
                        dPitchMin = std::isnan(dPitchMin) ? dPitch : std::min(dPitchMin, dPitch);                    // 20261031 ZJH 更新最小节距，第一个直接取
                        dPitchMax = std::isnan(dPitchMax) ? dPitch : std::max(dPitchMax, dPitch);                    // 20261031 ZJH 更新最大节距，第一个直接取
                    }
                    table.setScalar(ctx.strNode, QStringLiteral("gaps"), lstGaps);  // 20261031 ZJH 间隙宽写进结果表
                    table.setScalar(ctx.strNode, QStringLiteral("pitches"), lstPitches);  // 20261031 ZJH 中心距写进结果表
                    // 20261031 ZJH 平均节距 = 节距之和除以个数
                    table.setScalar(ctx.strNode, QStringLiteral("pitchMean"), {dSum / static_cast<double>(lstPitches.size())});
                    table.setScalar(ctx.strNode, QStringLiteral("pitchMin"), {dPitchMin});  // 20261031 ZJH 最小节距
                    table.setScalar(ctx.strNode, QStringLiteral("pitchMax"), {dPitchMax});  // 20261031 ZJH 最大节距
                }
            }
            // 20260913 ZJH M6b / U-06 调参辅助：灰度剖面 + 全部边候选。只在开关打开时算——
            // measure_projection 要把整个量测框重采样一遍（与一次量测同量级的开销），
            // 候选列表还要再跑一次 measure_pos，产线上白花这份钱没有意义
            if (m_params.outputProfile() && !bAuto) {   // 20261103 ZJH 阈值档：照旧（自动档在下面按自己的采样出）
                const HalconCpp::HTuple htProfile = measure.MeasureProjection(img);  // 20261031 ZJH measure_projection：沿量测方向的灰度剖面
                const Hlong nProf = htProfile.Length();  // 20261031 ZJH 剖面采样数
                QVariantList lstProfile;                 // 20261031 ZJH 剖面搬成列表进结果表
                lstProfile.reserve(static_cast<int>(nProf));  // 20261031 ZJH 预留容量，免得逐个扩容
                for (Hlong i = 0; i < nProf; ++i) lstProfile.push_back(htProfile[i].D());  // 20261031 ZJH 逐点搬过去
                table.setScalar(ctx.strNode, QStringLiteral("profile"), lstProfile);       // 20261031 ZJH 写进结果表
                // 候选按**极低阈值**取（1.0，不是用户设的 threshold）：界面拖阈值线时靠这张全量表
                // 即时重画，不必每拖一格重跑算子。极性也固定用 all——阈值线两侧都要看得见
                HalconCpp::HTuple pr, pc, pa, pd;
                // 20261031 ZJH 同一句柄再跑一次 measure_pos：阈值 1.0、两种极性、全部边
                measure.MeasurePos(img, m_params.sigma(), 1.0, "all", "all", &pr, &pc, &pa, &pd);
                QVariantList lstPos, lstAmp;  // 20261031 ZJH 候选位置（剖面下标）与幅值
                lstPos.reserve(static_cast<int>(pa.Length()));  // 20261031 ZJH 按候选个数预留，免得边加边扩容
                lstAmp.reserve(static_cast<int>(pa.Length()));  // 20261031 ZJH 幅值列表同样按候选个数预留
                // 位置换算成**剖面下标**，与曲线共用一套 x 轴。做法与量测方向的投影同一条公式：
                // t = Δcol·cosφ − Δrow·sinφ ∈ [−Length1, +Length1]，再线性映到 [0, N−1]。
                // 用 N−1 而不是 N 做分母，是因为剖面的首末两个采样正好落在框的两端，
                // 不必去猜 HALCON 究竟取了 2·Length1 个还是 2·Length1+1 个采样
                const double dSpan = (nProf > 1) ? (2.0 * dLen1) : 0.0;
                for (Hlong i = 0; i < pa.Length(); ++i) {  // 20261031 ZJH 逐个边候选
                    // 20261031 ZJH 边点相对框中心沿量测方向的有符号位置
                    const double t = (pc[i].D() - dCol) * std::cos(dPhi) - (pr[i].D() - dRow) * std::sin(dPhi);
                    // 20261031 ZJH 映到剖面下标，剖面不足两个采样时一律记 0
                    lstPos.push_back(dSpan > 0.0 ? (t + dLen1) / dSpan * static_cast<double>(nProf - 1) : 0.0);
                    lstAmp.push_back(pa[i].D());           // 20261031 ZJH 幅值带符号原样收
                }
                table.setScalar(ctx.strNode, QStringLiteral("edgePos"), lstPos);  // 20261031 ZJH 候选位置写进结果表
                table.setScalar(ctx.strNode, QStringLiteral("edgeAmp"), lstAmp);  // 20261031 ZJH 候选幅值写进结果表
            }
            // 20261103 ZJH 自动档也出老的三列（剖面 = 量测范围内的灰度，候选 = 灰度通道 σ=2 上的峰）：老的幅值曲线与读它的地方照旧能用
            if (m_params.outputProfile() && bAuto && bSampled) {
                const edgescan::Profile& prof = smp.prof;   // 20261103 ZJH 剖面
                const int nIn = static_cast<int>(std::ceil(prof.dLength)) + 1;   // 20261103 ZJH 量测范围内的样本数
                std::vector<double> vecIn(prof.vecValues.begin() + prof.nPad, prof.vecValues.begin() + prof.nPad + nIn);   // 20261103 ZJH 去掉外延
                const std::vector<double> vecResp = edgescan::scaleNormalizedDerivative(prof.vecValues, 2.0);   // 20261103 ZJH σ=2
                QVariantList lstPos, lstAmp;   // 20261103 ZJH 候选（下标 = 线上位置）
                for (const edgescan::Candidate& c : edgescan::findCandidates(vecResp, prof, 0, edgescan::localNoise(vecResp, 2.0))) {
                    lstPos.push_back(c.dPosition);
                    lstAmp.push_back(c.dResponse * kStepFromResponse);
                }
                table.setScalar(ctx.strNode, QStringLiteral("profile"), listOf(vecIn));
                table.setScalar(ctx.strNode, QStringLiteral("edgePos"), lstPos);
                table.setScalar(ctx.strNode, QStringLiteral("edgeAmp"), lstAmp);
            }
            // 20261103 ZJH 卡尺波形（新波形图）：自动档按选中的通道与尺度、阈值档按 HALCON 的 σ 与阈值；量到的边换成线上位置
            if (m_params.outputProfile()) {
                QVariantMap mapWave;   // 20261103 ZJH 波形
                if (!bSampled) {
                    mapWave.insert(QStringLiteral("hint"), strSampleErr);   // 20261103 ZJH 采不成：波形图上说原因
                } else if (bAuto) {
                    mapWave = waveAuto(smp, autoRes, m_params, bPos, bPos ? autoRes.vecEdges : autoRes.vecCandidates, fnRef, dLockT);
                } else {
                    std::vector<double> vecEdgeT;   // 20261103 ZJH HALCON 量到的边
                    if (nPick >= 0) {
                        const bool bAllPairs = !bPos && m_params.pairSelect() == QStringLiteral("all");   // 20261103 ZJH 全部档：每对都画
                        for (Hlong i = bAllPairs ? 0 : nPick; i < (bAllPairs ? intra.Length() : nPick + 1); ++i) {
                            vecEdgeT.push_back(fnT(r1[i].D(), c1[i].D()));
                            if (!bPos) vecEdgeT.push_back(fnT(r2[i].D(), c2[i].D()));
                        }
                    }
                    mapWave = waveThreshold(smp, m_params, bPos, vecEdgeT, fnRef, dLockT);
                }
                table.setScalar(ctx.strNode, QStringLiteral("wave"), {QVariant(mapWave)});
            }
        }
        const bool bValueOk = abi::CheckItem::inRange(dValue, m_params.min(), m_params.max());   // 20261021 ZJH 量测值那一项
        // 20261021 ZJH Q16a-P2（取舍 A-c）：节距两项——没有节距（不足两对）时缺省范围判过、设了范围才判不过
        const bool bLowOk = std::isnan(dPitchMin) ? m_params.pitchMinMin() <= -1e9 : dPitchMin >= m_params.pitchMinMin();
        // 20261031 ZJH 最大节距一侧，口径与下限一侧相同
        const bool bHighOk = std::isnan(dPitchMax) ? m_params.pitchMaxMax() >= 1e9 : dPitchMax <= m_params.pitchMaxMax();
        // 20261021 ZJH Q16a 评审 A-A12 / B-M3：首对 / 末对只拿一对、没有节距，节距两个参数在这两档藏起来了——藏起来就不判
        //   （原先照样判：在「全部」档设了节距限再切「首对」，每帧 NG、参数却看不见）
        const bool bPitchJudged = !bPos && (m_params.pairSelect() == QStringLiteral("widest") || m_params.pairSelect() == QStringLiteral("all"));
        const bool bOk = bValueOk && (!bPitchJudged || (bLowOk && bHighOk));   // 20261021 ZJH 单边模式、首对 / 末对没有节距
        if (nPick >= 0) {  // 20261031 ZJH 量到了边或边对：写边坐标、画边标记
            const abi::OverlayColor color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 边标记按判定上色
            // 20261031 ZJH 第一条边（单边模式就是那条边）的行列
            table.setScalar(ctx.strNode, QStringLiteral("edge1Row"), {r1[nPick].D()}); table.setScalar(ctx.strNode, QStringLiteral("edge1Col"), {c1[nPick].D()});
            ov.push_back(edgeOverlay(r1[nPick].D(), c1[nPick].D(), dPhi, dLen2, color));          // 20261031 ZJH 画第一条边
            if (bPos) {  // 20261031 ZJH 单边模式
                // 20260910 ZJH 单边模式只有一条边：写它的幅值，edge2* 一个字都不写（写了下游会以为还有第二条边）。
                // 幅值带符号——正＝暗到亮，负＝亮到暗，现场据此确认量到的是不是自己想要的那条边
                table.setScalar(ctx.strNode, QStringLiteral("amplitude"), {a1[nPick].D()});
            } else {  // 20261031 ZJH 边对模式：再写第二条边
                // 20261031 ZJH 第二条边的行列
                table.setScalar(ctx.strNode, QStringLiteral("edge2Row"), {r2[nPick].D()}); table.setScalar(ctx.strNode, QStringLiteral("edge2Col"), {c2[nPick].D()});
                ov.push_back(edgeOverlay(r2[nPick].D(), c2[nPick].D(), dPhi, dLen2, color));  // 20261031 ZJH 画第二条边
                // 20261021 ZJH Q16a 评审 A-A12 / B-M4：「全部」档测的是一排——其余各对的边也画出来（最多 200 对），节距判 NG 时一眼看出是哪两对；
                //「最宽」档照旧只画选中的那一对（老配方的叠加不变）
                if (m_params.pairSelect() == QStringLiteral("all")) {
                    for (Hlong i = 1; i < intra.Length() && i < 200; ++i) {   // 20261021 ZJH 第 0 对上面画过了
                        ov.push_back(edgeOverlay(r1[i].D(), c1[i].D(), dPhi, dLen2, color));  // 20261031 ZJH 第 i 对的第一条边
                        ov.push_back(edgeOverlay(r2[i].D(), c2[i].D(), dPhi, dLen2, color));  // 20261031 ZJH 第 i 对的第二条边
                    }
                }
            }
        } else if (bOutside) {  // 20261031 ZJH 没量到且框出图：报出图
            // 20261103 ZJH 评审 Minor：波形图上也说一句（原来什么都不写，图悄悄收起）
            if (m_params.outputProfile()) table.setScalar(ctx.strNode, QStringLiteral("wave"), {QVariant(QVariantMap{{QStringLiteral("hint"), QCoreApplication::translate("CaliperTool", "量测框中心出了图像（定位是否失败？）")}})});
            // 20260904 ZJH 报文点名中心坐标与图幅：现场据此判断是「零件没来」还是「定位跑飞了」，不用再去翻日志里的错误码
            ctx.strError = QCoreApplication::translate("CaliperTool", "量测框超出图像（定位是否失败？）中心 (%1, %2)，图 %3×%4")
                               .arg(dRow, 0, 'f', 1).arg(dCol, 0, 'f', 1).arg(static_cast<qlonglong>(img.Width())).arg(static_cast<qlonglong>(img.Height()));
        } else if (bAuto) {   // 20261103 ZJH 自动档：报它自己的原因（没有清楚的边 / 边太弱 / 有歧义 / 只找到一条凑不成对…）
            ctx.strError = autoRes.strWhy.isEmpty() ? QCoreApplication::translate("CaliperTool", "量不到边") : autoRes.strWhy;
            if (bPos && !ctx.strError.startsWith(QStringLiteral("量不到边"))) ctx.strError = QCoreApplication::translate("CaliperTool", "量不到边：%1").arg(ctx.strError);   // 20261103 ZJH 前缀同阈值档（现场与清单按它认）
            // 20261103 ZJH 评审：边对档采样失败 / 框太短时也带「量不到边对」前缀
            if (!bPos && !ctx.strError.startsWith(QStringLiteral("量不到边对"))) ctx.strError = QCoreApplication::translate("CaliperTool", "量不到边对：%1").arg(ctx.strError);
        } else {  // 20261031 ZJH 框在图内却量不到边
            // 20260910 ZJH 报文分模式：单边模式下说「边对」会让现场以为参数配错了模式，白排查一轮
            ctx.strError = bPos ? QCoreApplication::translate("CaliperTool", "量不到边（threshold=%1）").arg(m_params.threshold())
                                : QCoreApplication::translate("CaliperTool", "量不到边对（threshold=%1）").arg(m_params.threshold());
            if (!strDiag.isEmpty()) ctx.strError += QCoreApplication::translate("CaliperTool", "：%1").arg(strDiag);   // 20261103 ZJH 接上为什么
        }
        table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});  // 20261031 ZJH 量测值写进结果表（没量到是 NaN）
        abi::CheckItem item;  // 20261031 ZJH 量测值那一条检查项
        // 20260910 ZJH 检查项名跟着模式走：单边量的是位置不是宽度，清单/报表上必须一眼看出量的是哪一种
        item.strName = bPos ? QStringLiteral("边位置") : QStringLiteral("宽度"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
        // 20261031 ZJH 量测值、上下限、单位与这一项的判定
        item.dValue = dValue; item.dMin = m_params.min(); item.dMax = m_params.max(); item.strUnit = QStringLiteral("px"); item.bOk = bValueOk;
        QVector<abi::CheckItem> vecItems{item};   // 20261021 ZJH 检查项
        // 20261021 ZJH Q16a-P2（取舍 A-c）：边对模式且设了节距范围才追加这两条（追加在「宽度」之后）——老配方的检查清单一行不变，
        // 设了的配方行数与顺序也稳定（范围是配方参数）
        if (bPitchJudged && (m_params.pitchMinMin() > -1e9 || m_params.pitchMaxMax() < 1e9)) {
            abi::CheckItem itLow;  // 20261031 ZJH 最小节距那一项
            // 20261031 ZJH 名称与来源字段
            itLow.strName = QStringLiteral("最小节距"); itLow.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("pitchMin"));
            // 20261031 ZJH 只设下限，上限放开
            itLow.dValue = dPitchMin; itLow.dMin = m_params.pitchMinMin(); itLow.dMax = 1e9; itLow.strUnit = QStringLiteral("px"); itLow.bOk = bLowOk;
            abi::CheckItem itHigh;  // 20261031 ZJH 最大节距那一项
            // 20261031 ZJH 名称与来源字段
            itHigh.strName = QStringLiteral("最大节距"); itHigh.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("pitchMax"));
            // 20261031 ZJH 只设上限，下限放开
            itHigh.dValue = dPitchMax; itHigh.dMin = -1e9; itHigh.dMax = m_params.pitchMaxMax(); itHigh.strUnit = QStringLiteral("px"); itHigh.bOk = bHighOk;
            // 20261021 ZJH Q16a 评审 B-M5：不足两对时节距是 NaN——判过（这一侧没设限）也写清是「未判」，免得界面上「红值 + 通过」看不懂
            for (abi::CheckItem* pIt : {&itLow, &itHigh}) {
                if (!std::isnan(pIt->dValue)) continue;  // 20261031 ZJH 有节距的不用补说明
                // 20261031 ZJH 补说明：判过的写「未判」，判不过的写不足两对
                pIt->strNote = pIt->bOk ? QCoreApplication::translate("CaliperTool", "未判：不足两对，没有节距（这一侧没设限）")
                                        : QCoreApplication::translate("CaliperTool", "不足两对，没有节距");
            }
            vecItems << itLow << itHigh;  // 20261031 ZJH 追加在量测值那一项之后
        }
        // 20261031 ZJH 检查项写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(vecItems));
        // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 本节点判定
        return abi::ToolStatus::Ok;   // 20260903 ZJH 量不到是业务结果：ok=false、value=NaN、状态 Ok
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 抛异常：记 Failed
        // 20260912 ZJH A2-T2：句柄状态不明就作废缓存，下一轮重建（与找圆/拟合直线 catch 里
        // `m_bModelReady = false` 同一条纪律）。异常可能恰好发生在 translate_measure 改写句柄的中途，
        // 继续拿它当"形状还是原来那个"来复用是不安全的
        m_cache.bReady = false;
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 状态记故障，原因已写进错误串
    }
}
}
