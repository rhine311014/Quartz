// 20261027 ZJH A2-a2a 找顶点的 AI 边缘来源（见头文件）
#include "FindCornerAiEdge.h"
#include "PathExpand.h"   // abi::expandEnv：${HALCONROOT}
#include <QCoreApplication>   // QCoreApplication::translate
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <vector>

namespace quartz::tools {

namespace {

// 20261027 ZJH HALCON 异常的一句话（算子名 + 原文）
QString halconText(const HalconCpp::HException& e) {
    return QStringLiteral("%1（%2）").arg(QString::fromUtf8(e.ErrorMessage().Text()), QString::fromUtf8(e.ProcName().Text()));   // i18n: skip（原文拼接）
}

// 20261027 ZJH 一个框（rect2）的四个角（行、列）
void boxCorners(const AiEdgeBox& b, double* pRows, double* pCols) {
    const double dS = std::sin(b.dPhi), dC = std::cos(b.dPhi);   // 20261027 ZJH 主轴方向 (−sinφ, cosφ)，法向 (cosφ, sinφ)
    int k = 0;
    for (int a : {-1, 1}) {
        for (int n : {-1, 1}) {
            pRows[k] = b.dRow + a * b.dLen1 * (-dS) + n * b.dLen2 * dC;
            pCols[k] = b.dCol + a * b.dLen1 * dC + n * b.dLen2 * dS;
            ++k;
        }
    }
}

// 20261027 ZJH 一维：覆盖 [v0, v1)、长度补到 16 的倍数、放进 [0, nSize)；交回起点与长度（长度 0 = 放不下）
void fitAxis(double dV0, double dV1, int nSize, int* pStart, int* pLen) {
    const int nFloor16 = (nSize / 16) * 16;              // 20261027 ZJH 图里放得下的最大 16 倍数
    int n0 = static_cast<int>(std::floor(dV0));
    int n1 = static_cast<int>(std::ceil(dV1));
    n0 = std::clamp(n0, 0, nSize);
    n1 = std::clamp(n1, 0, nSize);
    int nLen = std::max(16, ((n1 - n0 + 15) / 16) * 16);  // 20261027 ZJH 补到 16 的倍数
    nLen = std::min(nLen, nFloor16);                      // 20261027 ZJH 不超过图
    int nStart = n0 - (nLen - (n1 - n0)) / 2;             // 20261027 ZJH 居中扩
    nStart = std::clamp(nStart, 0, std::max(0, nSize - nLen));
    *pStart = nStart;
    *pLen = nLen;
}

}   // namespace

bool aiEdgeCropRect(const AiEdgeBox& a, const AiEdgeBox& b, int nImageW, int nImageH, int nPad, int nMaxSide, int* pRow0, int* pCol0, int* pW, int* pH, QString* pWhy) {
    if (nImageW < 16 || nImageH < 16) {
        if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "图太小（%1 × %2）：AI 边缘要至少 16 × 16").arg(nImageW).arg(nImageH);
        return false;
    }
    double arrR[8], arrC[8];   // 20261027 ZJH 两个框的八个角
    boxCorners(a, arrR, arrC);
    boxCorners(b, arrR + 4, arrC + 4);
    const double dR0 = *std::min_element(arrR, arrR + 8) - nPad, dR1 = *std::max_element(arrR, arrR + 8) + nPad;
    const double dC0 = *std::min_element(arrC, arrC + 8) - nPad, dC1 = *std::max_element(arrC, arrC + 8) + nPad;
    int nRow0 = 0, nH = 0, nCol0 = 0, nW = 0;
    fitAxis(dR0, dR1, nImageH, &nRow0, &nH);
    fitAxis(dC0, dC1, nImageW, &nCol0, &nW);
    if (nW > nMaxSide || nH > nMaxSide) {
        if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "两个搜索框罩住的区域太大（%1 × %2，上限 %3）：把框缩小、靠近顶点").arg(nW).arg(nH).arg(nMaxSide);
        return false;
    }
    *pRow0 = nRow0;
    *pCol0 = nCol0;
    *pW = nW;
    *pH = nH;
    return true;
}

AiEdgeLine aiEdgeFitLine(const HalconCpp::HRegion& hoEdges, const AiEdgeBox& box, int nMinPoints) {
    using namespace HalconCpp;
    AiEdgeLine line;   // 20261027 ZJH 交回
    try {
        HRegion hoBox;
        hoBox.GenRectangle2(box.dRow, box.dCol, box.dPhi, box.dLen1, box.dLen2);   // 20261027 ZJH 这个框
        const HRegion hoSkel = hoEdges.Intersection(hoBox).Skeleton();             // 20261027 ZJH 框里的边、细化成一像素宽
        // 20261027 ZJH A2 评审重要 6：只留大段（≥ 最大一段的 1/4）——框里的小碎边（污点、毛刺、反光点）不进拟合；断成几截的同一条边都留着
        const HRegion hoParts = hoSkel.Connection();
        HTuple htPartRow, htPartCol;
        const HTuple htArea = hoParts.AreaCenter(&htPartRow, &htPartCol);
        HRegion hoIn = hoSkel;
        if (htArea.Length() > 1) {
            const double dMaxArea = htArea.TupleMax().D();
            hoIn = hoParts.SelectShape("area", "and", std::max(1.0, 0.25 * dMaxArea), 1e12).Union1();
        }
        HTuple htRows, htCols;
        hoIn.GetRegionPoints(&htRows, &htCols);
        const Hlong nN = htRows.Length();
        if (nN < nMinPoints) {
            line.nPoints = static_cast<int>(nN);
            return line;   // 20261027 ZJH 点太少：没拟合出来
        }
        // 20261027 ZJH 按框的主轴方向投影排序（轮廓要有序；投影的最小 / 最大就是线段两端）
        const double dDr = -std::sin(box.dPhi), dDc = std::cos(box.dPhi);
        std::vector<std::pair<double, Hlong>> vec;
        vec.reserve(static_cast<std::size_t>(nN));
        for (Hlong i = 0; i < nN; ++i) vec.emplace_back((htRows[i].D() - box.dRow) * dDr + (htCols[i].D() - box.dCol) * dDc, i);
        std::sort(vec.begin(), vec.end());
        HTuple htR, htC;
        for (const auto& pr : vec) {
            htR.Append(htRows[pr.second]);
            htC.Append(htCols[pr.second]);
        }
        HXLDCont hoCont;
        hoCont.GenContourPolygonXld(htR, htC);
        HTuple htRb, htCb, htRe, htCe, htNr, htNc, htDist;
        hoCont.FitLineContourXld("tukey", -1, 0, 5, 2.0, &htRb, &htCb, &htRe, &htCe, &htNr, &htNc, &htDist);
        if (htRb.Length() < 1) return line;
        line.dR1 = htRb[0].D();
        line.dC1 = htCb[0].D();
        line.dR2 = htRe[0].D();
        line.dC2 = htCe[0].D();
        line.nPoints = static_cast<int>(nN);
        line.bOk = std::isfinite(line.dR1) && std::isfinite(line.dC1) && std::isfinite(line.dR2) && std::isfinite(line.dC2)
                   && std::hypot(line.dR2 - line.dR1, line.dC2 - line.dC1) > 1e-6;
    } catch (const HException&) {
        line.bOk = false;   // 20261027 ZJH 拟合不出：按没拟合出来
    }
    return line;
}

AiEdgeLine aiEdgeRefineLine(const HalconCpp::HImage& hoGray, const AiEdgeLine& coarse, double dBand, double dWidth, double dSigma, int nSamples,
                            int nMinPoints, const QString& strInterpolation) {
    using namespace HalconCpp;
    AiEdgeLine line;   // 20261027 ZJH 交回
    if (!coarse.bOk || nSamples < 1) return line;
    const double dDr = coarse.dR2 - coarse.dR1, dDc = coarse.dC2 - coarse.dC1;   // 20261027 ZJH 粗线方向
    if (!(std::hypot(dDr, dDc) > 1.0)) return line;
    // 20261027 ZJH 剖面方向 = 线的法向。HMeasure 的扫描方向是 (−sinφ, cosφ)：线自己的 φ = atan2(−Δ行, Δ列)，转 90° 是法向
    const double dPhiProfile = std::atan2(-dDr, dDc) + 1.57079632679489661923;
    try {
        Hlong nW = 0, nH = 0;
        hoGray.GetImageSize(&nW, &nH);
        const std::string strInterp = strInterpolation.toStdString();
        HTuple htR, htC;   // 20261027 ZJH 各剖面上最强的那条边
        for (int k = 0; k < nSamples; ++k) {
            const double t = (k + 0.5) / nSamples;   // 20261027 ZJH 沿粗线均匀取（不贴两端）
            try {
                HMeasure m(coarse.dR1 + t * dDr, coarse.dC1 + t * dDc, dPhiProfile, dBand, dWidth, nW, nH, strInterp.c_str());
                HTuple htEr, htEc, htAmp, htDist;
                m.MeasurePos(hoGray, dSigma, 1.0, "all", "all", &htEr, &htEc, &htAmp, &htDist);
                if (htAmp.Length() == 0) continue;   // 20261027 ZJH 这个剖面没有跳变
                Hlong nPick = 0;   // 20261027 ZJH 最强（并列留先出现的，同卡尺的约定）
                for (Hlong j = 1; j < htAmp.Length(); ++j) {
                    if (std::abs(htAmp[j].D()) > std::abs(htAmp[nPick].D())) nPick = j;
                }
                htR.Append(htEr[nPick]);
                htC.Append(htEc[nPick]);
            } catch (const HException&) {
                continue;   // 20261027 ZJH 剖面落到图外等：跳过这一个
            }
        }
        if (htR.Length() < nMinPoints) return line;   // 20261027 ZJH 有边的剖面太少：精修不成
        HXLDCont hoCont;
        hoCont.GenContourPolygonXld(htR, htC);   // 20261027 ZJH 剖面本来就沿线有序
        HTuple htRb, htCb, htRe, htCe, htNr, htNc, htDist;
        hoCont.FitLineContourXld("tukey", -1, 0, 5, 2.0, &htRb, &htCb, &htRe, &htCe, &htNr, &htNc, &htDist);
        if (htRb.Length() < 1) return line;
        line.dR1 = htRb[0].D();
        line.dC1 = htCb[0].D();
        line.dR2 = htRe[0].D();
        line.dC2 = htCe[0].D();
        line.nPoints = static_cast<int>(htR.Length());
        line.bOk = std::isfinite(line.dR1) && std::isfinite(line.dC1) && std::isfinite(line.dR2) && std::isfinite(line.dC2)
                   && std::hypot(line.dR2 - line.dR1, line.dC2 - line.dC1) > 1e-6;
    } catch (const HException&) {
        line.bOk = false;   // 20261027 ZJH 精修不成：调用方用粗线
    }
    return line;
}

bool AiEdgeExtractor::ensure(const QString& strDevice, int nW, int nH, QString* pWhy) {
    using namespace HalconCpp;
    if (m_hvModel.Length() > 0 && strDevice == m_strDevice && nW == m_nW && nH == m_nH) return true;   // 20261027 ZJH 都没变
    try {
        if (m_hvModel.Length() == 0 || strDevice != m_strDevice) {   // 20261027 ZJH 没读过 / 换设备：重读
            const QString strPath = abi::expandEnv(QStringLiteral("${HALCONROOT}/dl/pretrained_dl_edge_extractor.hdl"));
            if (!QFileInfo::exists(strPath)) {
                if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "找不到 HALCON 自带的边缘模型 %1（HALCON 26.05 装全了没有？）").arg(strPath);
                return false;
            }
            HTuple hvDevice;   // 20261027 ZJH 设备
            HTuple hvGpus;
            QueryAvailableDlDevices(HTuple("runtime"), HTuple("gpu"), &hvGpus);
            const bool bGpu = strDevice == QLatin1String("gpu") || (strDevice != QLatin1String("cpu") && hvGpus.Length() > 0);   // 20261027 ZJH 自动：有 GPU 用 GPU
            if (bGpu && hvGpus.Length() == 0) {
                if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "选了 GPU，但本机没有可用的 GPU");
                return false;
            }
            if (bGpu) {
                hvDevice = hvGpus[0];
            } else {
                HTuple hvCpus;
                QueryAvailableDlDevices(HTuple("runtime"), HTuple("cpu"), &hvCpus);
                if (hvCpus.Length() == 0) {
                    if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "本机的深度学习运行时认不到 CPU 设备");
                    return false;
                }
                hvDevice = hvCpus[0];
            }
            HTuple hvModel;
            ReadDlModel(HTuple(strPath.toUtf8().constData()), &hvModel);
            SetDlModelParam(hvModel, HTuple("batch_size"), HTuple(1));
            bool bOnGpu = bGpu;   // 20261027 ZJH 实际用上的是不是 GPU
            try {
                SetDlModelParam(hvModel, HTuple("device"), hvDevice);
            } catch (const HException&) {
                // 20261027 ZJH 评审次要 9：自动选了 GPU 但用不了（驱动 / 显存 / 运行时不对）——退回 CPU；明确选了 GPU 的照报错
                if (!bGpu || strDevice == QLatin1String("gpu")) throw;
                HTuple hvCpus;
                QueryAvailableDlDevices(HTuple("runtime"), HTuple("cpu"), &hvCpus);
                if (hvCpus.Length() == 0) throw;
                hvDevice = hvCpus[0];
                SetDlModelParam(hvModel, HTuple("device"), hvDevice);
                bOnGpu = false;
            }
            HTuple htMin, htMax, htName;
            GetDlModelParam(hvModel, HTuple("image_range_min"), &htMin);
            GetDlModelParam(hvModel, HTuple("image_range_max"), &htMax);
            GetDlDeviceParam(hvDevice, HTuple("name"), &htName);
            m_dRangeMin = htMin.D();
            m_dRangeMax = htMax.D();
            m_strDeviceText = (bOnGpu ? QStringLiteral("GPU: ") : QStringLiteral("CPU: ")) + QString::fromUtf8(htName.S().Text());
            m_hvModel = hvModel;
            m_strDevice = strDevice;
            m_nW = 0;
            m_nH = 0;
        }
        HTuple htDims;   // 20261027 ZJH 推理尺寸 [宽, 高, 1]（被 16 整除）
        htDims.Append(static_cast<Hlong>(nW));
        htDims.Append(static_cast<Hlong>(nH));
        htDims.Append(1);
        SetDlModelParam(m_hvModel, HTuple("image_dimensions"), htDims);
        m_nW = nW;
        m_nH = nH;
        return true;
    } catch (const HException& e) {
        m_hvModel = HTuple();
        if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "边缘模型载入失败：%1").arg(halconText(e));
        return false;
    }
}

bool AiEdgeExtractor::extract(const HalconCpp::HImage& hoImage, int nRow0, int nCol0, int nW, int nH, double dMinConfidence, const QString& strDevice,
                              HalconCpp::HRegion* pEdges, QString* pWhy) {
    using namespace HalconCpp;
    if (!ensure(strDevice, nW, nH, pWhy)) return false;
    try {
        HImage hoCrop = hoImage.CropPart(nRow0, nCol0, nW, nH);   // 20261027 ZJH 推理区域
        if (hoCrop.CountChannels().I() >= 3) hoCrop = hoCrop.Rgb1ToGray();   // 20261027 ZJH 模型只收单通道
        else if (hoCrop.CountChannels().I() == 2) hoCrop = hoCrop.AccessChannel(1);
        // 20261027 ZJH 预处理（同 preprocess_dl_samples 的 'none'）：转实数、0–255 线性映射到模型的灰度范围
        const bool bByte = QString::fromUtf8(hoCrop.GetImageType().S().Text()) == QLatin1String("byte");
        HImage hoReal = hoCrop.ConvertImageType("real");
        if (!bByte) {
            // 20261027 ZJH 评审次要 10：uint2（10 / 12 位）等不是 0–255 的：先按这块区域的最小 / 最大拉到 0–255（不然映射完全饱和）
            double dMin = 0.0, dMax = 0.0, dRange = 0.0;
            hoReal.MinMaxGray(hoReal.GetDomain(), 0.0, &dMin, &dMax, &dRange);
            const double dSpan = dMax - dMin;
            if (dSpan > 0.0) hoReal = hoReal.ScaleImage(255.0 / dSpan, -dMin * 255.0 / dSpan);
        }
        hoReal = hoReal.ScaleImage((m_dRangeMax - m_dRangeMin) / 255.0, m_dRangeMin);
        HTuple hvSample;
        CreateDict(&hvSample);
        SetDictObject(hoReal, hvSample, HTuple("image"));
        HTuple hvResults;
        ApplyDlModel(m_hvModel, hvSample, HTuple(), &hvResults);
        if (hvResults.Length() < 1) {
            if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "边缘模型没有结果");
            return false;
        }
        const HTuple hvResult = hvResults[0];
        HObject hoSeg, hoConf;
        GetDictObject(&hoSeg, hvResult, HTuple("segmentation_image"));
        GetDictObject(&hoConf, hvResult, HTuple("segmentation_confidence"));
        const HRegion hoEdge = HImage(hoSeg).Threshold(1, 255);                 // 20261027 ZJH 判成边的
        const HRegion hoSure = HImage(hoConf).Threshold(dMinConfidence, 1e9);   // 20261027 ZJH 置信的
        *pEdges = hoEdge.Intersection(hoSure).MoveRegion(nRow0, nCol0);        // 20261027 ZJH 回整图坐标
        return true;
    } catch (const HException& e) {
        if (pWhy) *pWhy = QCoreApplication::translate("FindCornerAiEdge", "边缘模型推理失败：%1").arg(halconText(e));
        return false;
    }
}

}   // namespace quartz::tools
